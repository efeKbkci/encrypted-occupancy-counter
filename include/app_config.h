#ifndef APP_CONFIG_H
#define APP_CONFIG_H

#include "mbed.h"
#include <cstdint>

// =====================================================================
// 0. Firmware role
// =====================================================================
// The role is chosen from the board you build for:
//   - mbed LPC1768      -> RECEIVER    (entry door, shows the occupancy)
//   - NUCLEO-F411RE     -> TRANSMITTER (exit door, sends exit events)
// To force a role, uncomment ONE of these lines:
// #define FORCE_ROLE_TRANSMITTER
// #define FORCE_ROLE_RECEIVER

#if defined(FORCE_ROLE_TRANSMITTER)
  #define ROLE_TRANSMITTER
#elif defined(FORCE_ROLE_RECEIVER)
  // receiver: ROLE_TRANSMITTER stays undefined
#elif defined(TARGET_NUCLEO_F411RE)
  #define ROLE_TRANSMITTER
#endif

// =====================================================================
// 1. Pin mapping (must match the real wiring)
// =====================================================================
#if defined(TARGET_LPC1768)
  // ---- nRF24L01+ ----
  #define NRF_MOSI_PIN p5
  #define NRF_MISO_PIN p6
  #define NRF_SCK_PIN  p7
  #define NRF_CSN_PIN  p8
  #define NRF_CE_PIN   p9
  #define NRF_IRQ_PIN  p10
  // ---- beam sensor (through the optical isolator) ----
  #define SENSOR_PIN   p11
  // ---- buzzer (PWM) ----
  #define BUZZER_PIN   p21
  // ---- 4-digit 7-segment display ----
  #define SEG_A_PIN  p22
  #define SEG_B_PIN  p23
  #define SEG_C_PIN  p24
  #define SEG_D_PIN  p25
  #define SEG_E_PIN  p26
  #define SEG_F_PIN  p27
  #define SEG_G_PIN  p28
  #define SEG_DP_PIN p29
  #define DIG_1_PIN  p12
  #define DIG_2_PIN  p13
  #define DIG_3_PIN  p14
  #define DIG_4_PIN  p15
  // ---- no user button on this board ----
  #define HAS_USER_BUTTON 0

#elif defined(TARGET_NUCLEO_F411RE)
  // ---- nRF24L01+ (Arduino header) ----
  #define NRF_MOSI_PIN D11
  #define NRF_MISO_PIN D12
  #define NRF_SCK_PIN  D13
  #define NRF_CSN_PIN  D2
  #define NRF_CE_PIN   D4
  #define NRF_IRQ_PIN  D7
  // ---- beam sensor (through the optical isolator) ----
  #define SENSOR_PIN   D3
  // ---- buzzer (PWM) ----
  #define BUZZER_PIN   D9
  // ---- 4-digit 7-segment display ----
  #define SEG_A_PIN  D5
  #define SEG_B_PIN  D6
  #define SEG_C_PIN  D8
  #define SEG_D_PIN  D10
  #define SEG_E_PIN  D14
  #define SEG_F_PIN  D15
  #define SEG_G_PIN  A0
  #define SEG_DP_PIN A1
  #define DIG_1_PIN  A2
  #define DIG_2_PIN  A3
  #define DIG_3_PIN  A4
  #define DIG_4_PIN  A5
  // ---- blue user button: sends a new (encrypted) buzzer sound ----
  #define HAS_USER_BUTTON 1
  #define USER_BUTTON_PIN BUTTON1

#else
  #error "Unsupported board: add a pin section for it in app_config.h"
#endif

// =====================================================================
// 2. Hardware options
// =====================================================================
// 1 = common cathode display (digit pin LOW turns a digit on)
// 0 = common anode display
#define DISPLAY_COMMON_CATHODE 1

// 1 = the sensor pin goes LOW when the beam is broken
//     (this is the case with the optical isolator)
// 0 = the sensor pin goes HIGH when the beam is broken
#define SENSOR_ACTIVE_LOW 1

// Ignore new triggers for this long after one person (ms)
#define SENSOR_DEBOUNCE_MS 500

// =====================================================================
// 3. System constants
// =====================================================================
// Upper limit of the transmitter's exit counter (and of any shown number)
#define MAX_BUILDING_CAPACITY 9999

// Receiver (LPC1768) shows "FULL" when this many people are inside
#define RECEIVER_FULL_CAPACITY 10

// Show moving arrows after this many ms with no people
#define IDLE_ARROWS_MS 5000

// Radio address shared by both nodes
#define RADIO_ADDRESS 0x1F22676D90ULL

// Transmitter timing (ms)
#define LINK_RETRY_MS        1000   // wait between handshake attempts
#define HEARTBEAT_MS         5000   // resend the exit total this often
#define REPLY_TIMEOUT_POLLS  300    // 1 poll = 1 ms -> 300 ms timeout
#define MAX_SEND_FAILURES    3      // after this, redo the handshake

// The receiver treats the link as "up" if it heard from the
// transmitter within this time (shown with the last decimal point)
#define LINK_ALIVE_MS 12000

// =====================================================================
// 4. Pre-shared keys (must be the same on both nodes)
// =====================================================================
// K1  : used for authentication and key exchange
// KTX : used to protect the private key Kr during key exchange
static const uint8_t PRESHARED_K1[16] = {
    0x3A, 0x91, 0x5C, 0x07, 0xE4, 0x2B, 0x88, 0xD1,
    0x6F, 0x13, 0xA9, 0x40, 0xBC, 0x75, 0x1E, 0xF2
};
static const uint8_t PRESHARED_KTX[16] = {
    0xC4, 0x08, 0x7B, 0x9E, 0x21, 0xD6, 0x53, 0xAF,
    0x90, 0x3D, 0xE8, 0x16, 0x4A, 0xB7, 0x62, 0x05
};

#endif // APP_CONFIG_H
