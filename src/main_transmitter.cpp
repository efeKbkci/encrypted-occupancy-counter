// =====================================================================
// TRANSMITTER node (exit door) - NUCLEO-F411RE
// ---------------------------------------------------------------------
// - Counts people going OUT with its own beam sensor
// - Protocol A: authenticates with the receiver
// - Protocol C: agrees on a private key Kr
// - Protocol B: sends the timestamped, encrypted exit total
// - Blue user button: sends new buzzer sounds (encrypted) to the receiver
// =====================================================================
#include "app_config.h"
#include "hal/pinmap.h"
#include <cstring>
#include "../lib/Comms/NrfRadioLink.h"
#include "../lib/Comms/SecureProtocol.h"
#include "../lib/Core/AudioConfig.h"
#include "../lib/Drivers/Display7Seg.h"
#include "../lib/Drivers/Sensors.h"
#include "../lib/Drivers/Buzzer.h"

namespace {

// Called while waiting for a reply: 1 poll = 1 ms
void waitHook(void*) {
    ThisThread::sleep_for(1ms);
}

uint32_t nowMs() {
    return static_cast<uint32_t>(Kernel::Clock::now().time_since_epoch().count());
}

// Timestamps must always increase (the receiver rejects old ones)
uint32_t nextTimestamp() {
    static uint32_t last = 0;
    uint32_t t = nowMs();
    if (t <= last) t = last + 1;
    last = t;
    return t;
}

uint32_t makeChallenge() {
    static uint32_t seed = 0x6D2B79F5u;
    seed ^= nowMs();
    seed = seed * 1664525u + 1013904223u;
    return seed;
}

#if HAS_USER_BUTTON
volatile bool buttonPressed = false;
Timer buttonDebounce;
void onButton() {
    if (buttonDebounce.elapsed_time() > 300ms) {
        buttonPressed = true;
        buttonDebounce.reset();
    }
}
#endif

void updateTransmitterDisplay(Display7Seg& display, int exitTotal,
                              Timer& idle, Timer& arrowTimer, int& frame) {
    const long idleMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                            idle.elapsed_time()).count();
    if (idleMs > IDLE_ARROWS_MS) {
        if ((idleMs / 1000) % 5 < 3) {
            display.showNumber(exitTotal);
        } else if (arrowTimer.elapsed_time() > 150ms) {
            frame = (frame + 1) % 6;
            display.showArrow(frame, false);         // exit door: right -> left
            arrowTimer.reset();
        }
    } else {
        display.showNumber(exitTotal);
    }
}

} // namespace

void runTransmitter() {
    printf("\r\n=== TRANSMITTER (EXIT DOOR) ===\r\n");

    static Display7Seg display(SEG_A_PIN, SEG_B_PIN, SEG_C_PIN, SEG_D_PIN,
                               SEG_E_PIN, SEG_F_PIN, SEG_G_PIN, SEG_DP_PIN,
                               DIG_1_PIN, DIG_2_PIN, DIG_3_PIN, DIG_4_PIN,
                               DISPLAY_COMMON_CATHODE != 0);
    static AudioPlayer audio(BUZZER_PIN);
    static BeamSensor sensor(SENSOR_PIN, SENSOR_ACTIVE_LOW != 0, SENSOR_DEBOUNCE_MS);
    static NrfRadioLink radio(NRF_MOSI_PIN, NRF_MISO_PIN, NRF_SCK_PIN,
                              NRF_CSN_PIN, NRF_CE_PIN, NRF_IRQ_PIN);
    static SecureProtocol proto(radio, PRESHARED_K1, PRESHARED_KTX);
#if HAS_USER_BUTTON
    static InterruptIn button(USER_BUTTON_PIN);
#endif

    // ---- self-test: all segments on + beep ----
    display.start();
    audio.start();
    display.showAll();
    audio.playStartupBeep();
    ThisThread::sleep_for(1s);

    // ---- radio ----
    const bool radioOk = radio.init(RADIO_ADDRESS, RADIO_ADDRESS);
    printf("[RADIO] init %s\r\n", radioOk ? "OK" : "FAILED (check nRF wiring)");
    if (!radioOk) {
        // read back the TX address: all 0 -> no power / MISO stuck low,
        // all F -> MISO not connected, other value -> SCK/MOSI/CSN wrong
        const unsigned long long a = radio.driver().getTxAddress();
        printf("[RADIO] read back addr hi=%lX lo=%lX (expected hi=1F lo=22676D90)\r\n",
               (unsigned long)(a >> 32), (unsigned long)(a & 0xFFFFFFFFULL));
        // second read with a pull-up on MISO:
        //   all F -> MISO line is floating (MISO or CSN wire open)
        //   still 0 -> nRF has no power, or MISO is shorted to GND
        pin_mode(NRF_MISO_PIN, PullUp);
        const unsigned long long b = radio.driver().getTxAddress();
        printf("[RADIO] with MISO pull-up hi=%lX lo=%lX\r\n",
               (unsigned long)(b >> 32), (unsigned long)(b & 0xFFFFFFFFULL));
    }
    display.showDashes();

    sensor.start();
#if HAS_USER_BUTTON
    buttonDebounce.start();
    button.fall(&onButton);
#endif

    bool linkUp = false;
    bool needSync = false;
    int failures = 0;
    int32_t exitTotal = 0;
    int32_t ackedTotal = -1;
#if HAS_USER_BUTTON
    int presetIndex = 0;
#endif

    Timer retryTimer;     retryTimer.start();
    Timer heartbeatTimer; heartbeatTimer.start();
    Timer idle;           idle.start();
    Timer arrowTimer;     arrowTimer.start();
    int frame = 0;
    bool firstLinkDone = false;

    int lastPinLevel = -1;
    Timer radioCheck; radioCheck.start();

    while (true) {
        // radio health check (nRF may reset on a supply dip)
        if (radioOk && radioCheck.elapsed_time() > 500ms) {
            radioCheck.reset();
            if (radio.checkAndRecover()) {
                printf("[RADIO] nRF had lost its settings - reconfigured (%u)\r\n",
                       radio.recoveries());
            }
        }

        // diagnostics: print the raw sensor pin level whenever it changes
        const int pinLevel = sensor.isBlocked() ? 1 : 0;
        if (pinLevel != lastPinLevel) {
            printf("[SENS] pin %s\r\n", pinLevel ? "ACTIVE (beam broken)" : "idle");
            lastPinLevel = pinLevel;
        }

        // ---------- 1. people leaving (local sensor) ----------
        const int left = sensor.takeEvents();
        if (left > 0) {
            exitTotal += left;
            if (exitTotal > MAX_BUILDING_CAPACITY) exitTotal = MAX_BUILDING_CAPACITY;
            audio.play(SOUND_EXIT);
            idle.reset();
            printf("[OUT] +%d  exitTotal=%ld\r\n", left, (long)exitTotal);
        }

        // ---------- 2. handshake: Protocol A then Protocol C ----------
        if (!linkUp && retryTimer.elapsed_time() > std::chrono::milliseconds(LINK_RETRY_MS)) {
            retryTimer.reset();
            printf("[LINK] authenticating...\r\n");
            if (proto.runAuthentication(makeChallenge(), REPLY_TIMEOUT_POLLS, waitHook, nullptr)) {
                printf("[AUTH] OK\r\n");
                if (proto.runKeyExchange(REPLY_TIMEOUT_POLLS, waitHook, nullptr)) {
                    proto.setUsePrivateKeyForData(true);
                    linkUp = true;
                    needSync = true;
                    failures = 0;
                    firstLinkDone = true;
                    printf("[KEY ] private key exchanged - link is UP\r\n");
                } else {
                    printf("[KEY ] key exchange failed, retrying\r\n");
                }
            } else {
                printf("[AUTH] no valid answer, retrying  (radio tx ok=%u fail=%u)\r\n",
                       radio.txOk(), radio.txFail());
                if (radio.txFail() > 0) {
                    // CONFIG=08 -> nRF was reset (power dip while sending)
                    // FIFO bit4=0 (e.g. 01) -> packet never left: CE wire (D4)
                    printf("[RADIO] last tx fail: CONFIG=%X FIFO=%X STATUS=%X\r\n",
                           radio.driver().lastFailConfig(), radio.driver().lastFailFifo(),
                           radio.driver().lastFailStatus());
                }
            }
        }

        // ---------- 3. Protocol B: encrypted exit total ----------
        if (linkUp) {
            const bool heartbeatDue =
                heartbeatTimer.elapsed_time() > std::chrono::milliseconds(HEARTBEAT_MS);
            if (needSync || exitTotal != ackedTotal || heartbeatDue) {
                DataMessage msg;
                std::memset(&msg, 0, sizeof(msg));
                msg.type = DataType::OCCUPANCY_EVENT;
                msg.timestamp = nextTimestamp();
                msg.value = exitTotal;
                msg.extraLen = 0;

                if (proto.sendDataWithAck(msg, REPLY_TIMEOUT_POLLS, waitHook, nullptr)) {
                    ackedTotal = exitTotal;
                    needSync = false;
                    failures = 0;
                    heartbeatTimer.reset();
                    printf("[DATA] sent exitTotal=%ld t=%lu  ACK OK\r\n",
                           (long)exitTotal, (unsigned long)msg.timestamp);
                } else {
                    failures++;
                    printf("[DATA] no ACK (%d/%d)\r\n", failures, MAX_SEND_FAILURES);
                    if (failures >= MAX_SEND_FAILURES) {
                        linkUp = false;
                        printf("[LINK] DOWN - will authenticate again\r\n");
                    }
                }
            }
        }

#if HAS_USER_BUTTON
        // ---------- 4. button: send new sounds (encrypted) ----------
        if (buttonPressed) {
            buttonPressed = false;
            if (!linkUp) {
                printf("[AUDIO] link is down, cannot send sounds\r\n");
            } else {
                presetIndex = (presetIndex + 1) % AudioConfig::PRESET_COUNT;
                Sound enterSound, exitSound;
                AudioConfig::preset(presetIndex, enterSound, exitSound);

                DataMessage m1, m2;
                bool ok = AudioConfig::encode(SOUND_ENTER, enterSound, nextTimestamp(), m1) &&
                          proto.sendDataWithAck(m1, REPLY_TIMEOUT_POLLS, waitHook, nullptr);
                ok = ok &&
                     AudioConfig::encode(SOUND_EXIT, exitSound, nextTimestamp(), m2) &&
                     proto.sendDataWithAck(m2, REPLY_TIMEOUT_POLLS, waitHook, nullptr);

                if (ok) {
                    audio.setSound(SOUND_EXIT, exitSound);   // same sound on this door
                    audio.play(SOUND_EXIT);
                    printf("[AUDIO] sound preset %d sent  ACK OK\r\n", presetIndex);
                } else {
                    printf("[AUDIO] sending sounds failed\r\n");
                }
            }
        }
#endif

        // ---------- 5. display ----------
        display.setStatusDot(linkUp);
        if (firstLinkDone) {
            updateTransmitterDisplay(display, exitTotal, idle, arrowTimer, frame);
        } else if (exitTotal > 0) {
            display.showNumber(exitTotal);
        }   // else keep "----" until the first link

        ThisThread::sleep_for(2ms);
    }
}
