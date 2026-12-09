# Wiring and Test Guide

## Roles
| Board | Role | Door |
|---|---|---|
| mbed LPC1768 | RECEIVER | Entry (+1), shows people inside |
| NUCLEO-F411RE | TRANSMITTER | Exit (sends exit total, encrypted) |

The role is chosen automatically from the build target (see `include/app_config.h`).

## Pins
| Part | LPC1768 (receiver) | NUCLEO-F411RE (transmitter) |
|---|---|---|
| nRF VCC / GND | VOUT (3.3 V) / GND | AMS1117 OUT / GND (see Power) |
| nRF MOSI, MISO, SCK | p5, p6, p7 | D11, D12, D13 |
| nRF CSN, CE, IRQ | p8, p9, p10 | D2, D4, D7 |
| Sensor (isolator output) | p11 | D3 |
| Buzzer + | p21 | D9 |
| Segments A..G, DP (with resistor) | p22..p29 | D5, D6, D8, D10, D14, D15, A0, A1 |
| Digits D1..D4 | p12..p15 | A2, A3, A4, A5 |
| User button | - | blue button (B1) |

All pins are set in `include/app_config.h`. If you change the wiring, change
the matching line there.

## Power
- Both boards are powered from USB.
- **Nucleo nRF is powered from the AMS1117 3.3 V module**, not from the 3V3 pin.
  From 3V3 the nRF reset while sending (supply dip on the long jumper wires).

  | AMS1117 module | Connect to |
  |---|---|
  | VIN | Nucleo **5V** |
  | GND | Nucleo GND |
  | OUT | nRF VCC |

  Never give the nRF 5 V directly and never connect AMS1117 OUT to the
  Nucleo 3V3 pin. Check the module's pin labels before wiring.
- LPC1768 nRF is powered from VOUT (3.3 V). If the link keeps dropping,
  this nRF needs the same fix (regulator or a 10-100 uF capacitor across
  VCC/GND, close to the module).
- The firmware checks the nRF every 500 ms and reconfigures it if it lost
  its settings (`[RADIO] nRF had lost its settings - reconfigured`).

## nRF24L01+ module pins
Find pin 1 (GND) by its **square solder pad**:
```
Row 1:  GND   CE    SCK   MISO
Row 2:  VCC   CSN   MOSI  IRQ
```
Common mistakes: MISO and IRQ swapped, VCC and GND swapped.

## NUCLEO-F411RE board setup
- **JP5** (U5V / E5V) must have its jumper on **U5V**. Without it the MCU has no
  power: red LED **LD3** stays off and the `NOD_F411RE` drive shows `FAIL.TXT`
  ("The device has no embedded flash or failed to be identified").
  A female-female jumper wire works if the cap is missing.
- **JP6 (IDD)** and both **CN2** jumpers must be on (factory default).
- Use the inner black female (Arduino) headers D0-D15 / A0-A5, not the outer
  male ST morpho pins. D0/D1 are the USB serial port, do not use them.
- Windows: install the ST-LINK USB driver (**STSW-LINK009**) and update the
  ST-LINK firmware (**STSW-LINK007**). With old firmware the drive is only
  28-32 KB and drag-and-drop of the ~60 KB `.bin` fails with "not enough space".
- In Mbed Studio, if the board is not detected, add a custom target:
  build target `NUCLEO_F411RE`, deploy/debug target `STM32F411RE`.
- The `.bin` file disappears from the drive after copying: this is normal,
  the drive is virtual and the file is written into the MCU flash.
- Serial port: "STMicroelectronics STLink Virtual COM Port", 9600 baud.

## LPC1768 notes
- On our PC the LPC1768 has **no USB serial port** (old interface firmware,
  mass storage only), so the receiver shows its state on the on-board LEDs:

  | LED | Meaning |
  |---|---|
  | LED1 on | radio init OK |
  | LED2 toggles | a packet was received |
  | LED3 on | transmitter authenticated |
  | LED4 on | private key exchanged (link up) |

- After copying the `.bin` to the `MBED` drive, **press reset**, otherwise
  the old program keeps running.

## Sensor (E3F-5DP1, PNP) through the optical isolator
- 9 V battery + : emitter brown, receiver brown
- 9 V battery - : emitter blue, receiver blue, isolator LED cathode
- Receiver black -> 1 kOhm -> isolator LED anode
- Isolator transistor: one leg -> sensor pin (p11 / D3), other leg -> board GND
- Do NOT connect battery - to board GND.

## What you should see
1. Power on: all segments light up (8.8.8.8.) and a short beep (self-test).
2. Receiver shows `0`; transmitter shows `----` until the radio link is up.
3. Link up: the last decimal point lights on both displays.
4. Break the exit beam: transmitter count +1, short low beep on both doors,
   receiver occupancy -1.
5. Break the entry beam: receiver occupancy +1, two short high beeps.
6. 5 s with no people: number and moving arrows alternate.
7. Occupancy reaches `RECEIVER_FULL_CAPACITY` (10): `FULL`.
8. Press the blue button on the Nucleo: new sounds are sent encrypted;
   the receiver plays the new sound.

## Serial log (9600 baud)
`[AUTH]`, `[KEY ]`, `[DATA]`, `[IN ]`, `[OUT]`, `[AUDIO]`, `[FIX]` lines show each step.
`[RADIO]` and `[SENS]` lines are diagnostics (see Troubleshooting).

Open the terminal before pressing reset, otherwise the first lines are missed.
Only one program can use a COM port at a time.

## Troubleshooting

| Serial output | Meaning / what to check |
|---|---|
| `[RADIO] read back addr hi=0 lo=0` | nRF has no power (VCC/GND) |
| `[RADIO] read back addr hi=FF lo=FFFFFFFF` | MISO or CSN wire not connected |
| `[RADIO] read back addr` other values | SCK / MOSI / CSN wrong, or a bad jumper wire |
| `radio tx ok=0 fail=N` (growing) | nRF cannot send: power (see Power) or CE wire |
| `last tx fail: CONFIG=0 FIFO=0` | nRF reset while sending: power |
| `ok` grows but `[AUTH] no valid answer` | receiver does not hear: check LPC1768 LEDs |
| `[SENS] pin ACTIVE` never changes | sensor receiver does not see the emitter: emitter battery, alignment |
| `[SENS]` changes without a person | loose D3 / GND wire |

**Check the jumper wires first.** In our first test a jumper wire that was
broken inside blocked the radio link for a long time, although the wiring
looked correct. Replace suspicious wires and tape the nRF wires before the demo.

## Desktop tests
```
g++ -std=c++14 lib/Crypto/AE_Engine.cpp test/test_ae_engine.cpp -o t1 && ./t1
g++ -std=c++14 lib/Crypto/AE_Engine.cpp lib/Comms/SecureProtocol.cpp test/test_protocol.cpp -o t2 && ./t2
g++ -std=c++14 lib/Crypto/AE_Engine.cpp lib/Comms/SecureProtocol.cpp test/test_audio_config.cpp -o t3 && ./t3
```
