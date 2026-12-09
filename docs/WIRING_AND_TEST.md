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
| nRF VCC / GND | VOUT (3.3 V) / GND | 3V3 / GND |
| nRF MOSI, MISO, SCK | p5, p6, p7 | D11, D12, D13 |
| nRF CSN, CE, IRQ | p8, p9, p10 | D2, D4, D7 |
| Sensor (isolator output) | p11 | D3 |
| Buzzer + | p21 | D9 |
| Segments A..G, DP (with resistor) | p22..p29 | D5, D6, D8, D10, D14, D15, A0, A1 |
| Digits D1..D4 | p12..p15 | A2, A3, A4, A5 |
| User button | - | blue button (B1) |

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

## Desktop tests
```
g++ -std=c++14 lib/Crypto/AE_Engine.cpp test/test_ae_engine.cpp -o t1 && ./t1
g++ -std=c++14 lib/Crypto/AE_Engine.cpp lib/Comms/SecureProtocol.cpp test/test_protocol.cpp -o t2 && ./t2
g++ -std=c++14 lib/Crypto/AE_Engine.cpp lib/Comms/SecureProtocol.cpp test/test_audio_config.cpp -o t3 && ./t3
```
