#ifndef DISPLAY_7SEG_H
#define DISPLAY_7SEG_H

#include "mbed.h"
#include <cstdint>

// Driver for a bare 4-digit multiplexed 7-segment display.
// Segment pins A..G, DP go through resistors; digit pins D1..D4 are direct.
// A Ticker refreshes one digit every 2 ms (all 4 digits = 125 Hz).
class Display7Seg {
public:
    Display7Seg(PinName a, PinName b, PinName c, PinName d,
                PinName e, PinName f, PinName g, PinName dp,
                PinName d1, PinName d2, PinName d3, PinName d4,
                bool commonCathode);
    ~Display7Seg();

    void start();                       // start multiplexing

    void showNumber(int value);         // 0..9999, leading zeros hidden
    void showFull();                    // "FULL"
    void showDashes();                  // "----"
    void showAll();                     // "8.8.8.8." (self-test)
    void clear();
    void showArrow(int frame, bool leftToRight);   // frame 0..5

    // Turns the decimal point of the last digit on/off (used as a link LED)
    void setStatusDot(bool on);

private:
    static const uint8_t DIGITS[10];

    DigitalOut* seg_[8];
    DigitalOut* dig_[4];
    bool commonCathode_;

    volatile uint8_t buf_[4];
    volatile bool statusDot_;
    volatile int current_;
    Ticker ticker_;

    void setBuffer(const uint8_t pattern[4]);
    void digitOn(int i, bool on);
    void refresh();                     // runs in the Ticker interrupt
};

#endif // DISPLAY_7SEG_H
