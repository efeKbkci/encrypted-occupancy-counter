// =====================================================================
// RECEIVER node (entry door) - mbed LPC1768
// ---------------------------------------------------------------------
// - Counts people coming IN with its own beam sensor (+1)
// - Receives the encrypted EXIT total from the transmitter (-1 each)
// - Shows the number of people inside, "FULL", or moving arrows
// - Plays the enter/exit sounds; sounds can be changed over the air
// - Answers the 3 protocols: authentication, encrypted data, key exchange
// =====================================================================
#include "app_config.h"
#include "hal/pinmap.h"
#include "../lib/Comms/NrfRadioLink.h"
#include "../lib/Comms/SecureProtocol.h"
#include "../lib/Core/OccupancyLogic.h"
#include "../lib/Core/AudioConfig.h"
#include "../lib/Drivers/Display7Seg.h"
#include "../lib/Drivers/Sensors.h"
#include "../lib/Drivers/Buzzer.h"

namespace {

#if defined(TARGET_LPC1768)
// On-board status LEDs (this board has no working serial port here):
//   LED1 = radio init OK, LED2 = toggles on every packet received,
//   LED3 = transmitter authenticated, LED4 = private key exchanged
DigitalOut ledRadioOk(LED1, 0);
DigitalOut ledPacket(LED2, 0);
DigitalOut ledAuth(LED3, 0);
DigitalOut ledKey(LED4, 0);
#define STATUS_LED(led, v) ((led) = (v))
#else
#define STATUS_LED(led, v) ((void)0)
#endif

void updateReceiverDisplay(Display7Seg& display, const OccupancyLogic& logic,
                           Timer& idle, Timer& arrowTimer, int& frame) {
    if (logic.isFull()) {
        display.showFull();
        return;
    }
    const long idleMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                            idle.elapsed_time()).count();
    if (idleMs > IDLE_ARROWS_MS) {
        // idle: 3 s number, 2 s arrows, repeat
        if ((idleMs / 1000) % 5 < 3) {
            display.showNumber(logic.getCount());
        } else if (arrowTimer.elapsed_time() > 150ms) {
            frame = (frame + 1) % 6;
            display.showArrow(frame, true);          // entry door: left -> right
            arrowTimer.reset();
        }
    } else {
        display.showNumber(logic.getCount());
    }
}

} // namespace

void runReceiver() {
    printf("\r\n=== RECEIVER (ENTRY DOOR) ===\r\n");

    static Display7Seg display(SEG_A_PIN, SEG_B_PIN, SEG_C_PIN, SEG_D_PIN,
                               SEG_E_PIN, SEG_F_PIN, SEG_G_PIN, SEG_DP_PIN,
                               DIG_1_PIN, DIG_2_PIN, DIG_3_PIN, DIG_4_PIN,
                               DISPLAY_COMMON_CATHODE != 0);
    static AudioPlayer audio(BUZZER_PIN);
    static BeamSensor sensor(SENSOR_PIN, SENSOR_ACTIVE_LOW != 0, SENSOR_DEBOUNCE_MS);
    static NrfRadioLink radio(NRF_MOSI_PIN, NRF_MISO_PIN, NRF_SCK_PIN,
                              NRF_CSN_PIN, NRF_CE_PIN, NRF_IRQ_PIN);
    static SecureProtocol proto(radio, PRESHARED_K1, PRESHARED_KTX);
    static OccupancyLogic logic(RECEIVER_FULL_CAPACITY);

    // ---- self-test: all segments on + beep ----
    display.start();
    audio.start();
    display.showAll();
    audio.playStartupBeep();
    ThisThread::sleep_for(1s);

    // ---- radio ----
    const bool radioOk = radio.init(RADIO_ADDRESS, RADIO_ADDRESS);
    printf("[RADIO] init %s\r\n", radioOk ? "OK" : "FAILED (check nRF wiring)");
    STATUS_LED(ledRadioOk, radioOk ? 1 : 0);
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
    if (!radioOk) {
        display.showDashes();
        ThisThread::sleep_for(2s);
    }

    sensor.start();
    proto.setUsePrivateKeyForData(true);   // use Kr after the key exchange

    bool linkActive = false;      // a transmitter authenticated since boot
    bool heardOnce = false;
    bool hadKey = false;
    bool hasBaseline = false;     // first exit total received?
    int32_t lastExitTotal = 0;
    uint32_t lastTimestamp = 0;

    Timer lastHeard;  lastHeard.start();
    Timer idle;       idle.start();
    Timer arrowTimer; arrowTimer.start();
    int frame = 0;

    display.showNumber(0);

    Timer radioCheck; radioCheck.start();

    while (true) {
        // ---------- 0. radio health check (nRF may reset on a supply dip) ----------
        if (radioOk && radioCheck.elapsed_time() > 500ms) {
            radioCheck.reset();
            if (radio.checkAndRecover()) {
                printf("[RADIO] nRF had lost its settings - reconfigured (%u)\r\n",
                       radio.recoveries());
            }
        }

        // ---------- 1. people entering (local sensor) ----------
        const int entered = sensor.takeEvents();
        if (entered > 0) {
            for (int i = 0; i < entered; i++) {
                logic.personEntered();
            }
            audio.play(SOUND_ENTER);
            idle.reset();
            printf("[IN ] +%d  occupancy=%d\r\n", entered, logic.getCount());
        }

        // ---------- 2. radio packets ----------
        for (int k = 0; k < 3 && radio.hasPacket(); k++) {
            DataMessage msg;
            bool hasData = false;
#if defined(TARGET_LPC1768)
            ledPacket = !ledPacket;
#endif
            proto.pollReceiver(&msg, &hasData);

            // Protocol A finished: a transmitter proved it knows K1
            if (proto.isAuthenticated()) {
                proto.resetAuthentication();    // so we notice the next one too
                linkActive = true;
                lastTimestamp = 0;              // new session, new clock
                heardOnce = true;
                lastHeard.reset();
                STATUS_LED(ledAuth, 1);
                printf("[AUTH] transmitter authenticated\r\n");
            }

            // Protocol C finished: private key Kr is ready
            if (proto.hasPrivateKey() != hadKey) {
                hadKey = proto.hasPrivateKey();
                STATUS_LED(ledKey, hadKey ? 1 : 0);
                printf("[KEY ] private key %s\r\n", hadKey ? "exchanged" : "cleared");
            }

            if (!hasData) {
                continue;
            }

            // Protocol B: decrypted + tag-verified data
            if (!linkActive) {
                printf("[DATA] ignored: transmitter not authenticated\r\n");
                continue;
            }
            if (lastTimestamp != 0 && msg.timestamp <= lastTimestamp) {
                printf("[DATA] rejected: old timestamp (replay)\r\n");
                continue;
            }
            lastTimestamp = msg.timestamp;
            heardOnce = true;
            lastHeard.reset();

            if (msg.type == DataType::OCCUPANCY_EVENT) {
                const int32_t total = msg.value;     // total exits since TX start
                if (total < 0) {
                    continue;
                }
                int32_t delta = 0;
                if (!hasBaseline) {
                    hasBaseline = true;              // first sync: just remember it
                } else if (total < lastExitTotal) {
                    delta = total;                   // transmitter was restarted
                } else {
                    delta = total - lastExitTotal;
                }
                lastExitTotal = total;

                for (int32_t i = 0; i < delta; i++) {
                    if (logic.isEmpty()) {
                        // dynamic correction: never go below zero
                        printf("[FIX] exit seen while empty, count kept at 0\r\n");
                    }
                    logic.personExited();
                }
                if (delta > 0) {
                    audio.play(SOUND_EXIT);
                    idle.reset();
                }
                printf("[OUT] t=%lu exitTotal=%ld (-%ld)  occupancy=%d\r\n",
                       (unsigned long)msg.timestamp, (long)total, (long)delta,
                       logic.getCount());

            } else if (msg.type == DataType::AUDIO_CONFIG) {
                SoundId id;
                Sound sound;
                if (AudioConfig::decode(msg, id, sound)) {
                    audio.setSound(id, sound);
                    audio.play(id);                  // preview the new sound
                    printf("[AUDIO] new %s sound received (%d tones)\r\n",
                           id == SOUND_ENTER ? "ENTER" : "EXIT", sound.count);
                } else {
                    printf("[AUDIO] bad sound message\r\n");
                }
            }
        }

        // ---------- 3. display ----------
        const bool alive = heardOnce &&
            lastHeard.elapsed_time() < std::chrono::milliseconds(LINK_ALIVE_MS);
        display.setStatusDot(alive);
        updateReceiverDisplay(display, logic, idle, arrowTimer, frame);

        ThisThread::sleep_for(1ms);
    }
}
