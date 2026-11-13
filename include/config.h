#ifndef CONFIG_H
#define CONFIG_H

#include "mbed.h"

// ==========================================
// 1. nRF24L01+ Radio Module Pins
// (Based on the sample code provided on Blackboard)
// ==========================================
#define NRF_MOSI_PIN D11
#define NRF_MISO_PIN D12
#define NRF_SCK_PIN  D13
#define NRF_CSN_PIN  D2
#define NRF_CE_PIN   D4
#define NRF_IRQ_PIN  D7

// ==========================================
// 2. Sensor and Buzzer Pins (Transmitter / Receiver)
// ==========================================
// Sensor inputs for entry/exit detection on the transmitter device (Logic 1/0)
#define SENSOR_ENTRY_PIN D5
#define SENSOR_EXIT_PIN  D6

// Buzzer output for audio signals (PWM or Digital Out)
#define BUZZER_PIN D8

// ==========================================
// 3. 7-Segment Display Pins (Receiver Device)
// ==========================================
// Clock and Data pins for the 4-digit display module
#define DISPLAY_CLK_PIN D9
#define DISPLAY_DIO_PIN D10

// ==========================================
// 4. System Constants
// ==========================================
#define MAX_BUILDING_CAPACITY 9999

#endif // CONFIG_H