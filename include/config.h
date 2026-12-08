#ifndef CONFIG_H
#define CONFIG_H

#include "mbed.h"

// ==========================================
// 0. Firmware Role Selection
// ==========================================
// Comment out this line to build the Receiver firmware instead of the Transmitter.
#define ROLE_TRANSMITTER

// Note: These are default NXP LPC1768 pin mappings and should be aligned
// with the final hardware wiring.

// ==========================================
// 1. nRF24L01+ Radio Module Pins
// ==========================================
#define NRF_MOSI_PIN p5
#define NRF_MISO_PIN p6
#define NRF_SCK_PIN  p7
#define NRF_CSN_PIN  p8
#define NRF_CE_PIN   p9
#define NRF_IRQ_PIN  p10

// ==========================================
// 2. Sensor and Buzzer Pins (Transmitter / Receiver)
// ==========================================
// Sensor inputs for entry/exit detection on the transmitter device (Logic 1/0)
#define SENSOR_ENTRY_PIN p11
#define SENSOR_EXIT_PIN  p12

// Buzzer output for audio signals (PWM or Digital Out)
#define BUZZER_PIN p21

// ==========================================
// 3. 7-Segment Display Pins (Receiver Device)
// ==========================================
// Clock and Data pins for the 4-digit display module
#define DISPLAY_CLK_PIN p27
#define DISPLAY_DIO_PIN p28

// ==========================================
// 4. System Constants
// ==========================================
#define MAX_BUILDING_CAPACITY 9999

#endif // CONFIG_H