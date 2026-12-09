#include "Display7Seg.h"

// bit0 = A ... bit6 = G, bit7 = DP
const uint8_t Display7Seg::DIGITS[10] = {
    0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F
};

namespace {
const uint8_t CH_F       = 0x71;
const uint8_t CH_U       = 0x3E;
const uint8_t CH_L       = 0x38;
const uint8_t CH_DASH    = 0x40;
const uint8_t BLANK      = 0x00;
const uint8_t DP_BIT     = 0x80;
const uint8_t HEAD_RIGHT = 0x46;   // G + B + C  -> "-|"
const uint8_t HEAD_LEFT  = 0x70;   // G + E + F  -> "|-"
}

Display7Seg::Display7Seg(PinName a, PinName b, PinName c, PinName d,
                         PinName e, PinName f, PinName g, PinName dp,
                         PinName d1, PinName d2, PinName d3, PinName d4,
                         bool commonCathode)
    : commonCathode_(commonCathode), statusDot_(false), current_(0) {
    const PinName segPins[8] = { a, b, c, d, e, f, g, dp };
    const PinName digPins[4] = { d1, d2, d3, d4 };
    for (int i = 0; i < 8; i++) {
        seg_[i] = new DigitalOut(segPins[i]);
    }
    for (int i = 0; i < 4; i++) {
        dig_[i] = new DigitalOut(digPins[i]);
        buf_[i] = BLANK;
        digitOn(i, false);
    }
}

Display7Seg::~Display7Seg() {
    ticker_.detach();
    for (int i = 0; i < 8; i++) delete seg_[i];
    for (int i = 0; i < 4; i++) delete dig_[i];
}

void Display7Seg::start() {
    ticker_.attach(callback(this, &Display7Seg::refresh), 2ms);
}

void Display7Seg::digitOn(int i, bool on) {
    // common cathode: LOW = digit on; common anode: HIGH = digit on
    dig_[i]->write(commonCathode_ ? (on ? 0 : 1) : (on ? 1 : 0));
}

void Display7Seg::refresh() {
    digitOn(current_, false);
    current_ = (current_ + 1) % 4;

    uint8_t pattern = buf_[current_];
    if (current_ == 3 && statusDot_) {
        pattern |= DP_BIT;
    }
    for (int s = 0; s < 8; s++) {
        int bit = (pattern >> s) & 1;
        seg_[s]->write(commonCathode_ ? bit : !bit);
    }
    digitOn(current_, true);
}

void Display7Seg::setBuffer(const uint8_t pattern[4]) {
    // copy all 4 digits at once so the display never shows a half-updated value
    core_util_critical_section_enter();
    for (int i = 0; i < 4; i++) {
        buf_[i] = pattern[i];
    }
    core_util_critical_section_exit();
}

void Display7Seg::showNumber(int value) {
    if (value < 0) value = 0;
    if (value > 9999) value = 9999;

    uint8_t p[4];
    for (int i = 3; i >= 0; i--) {
        p[i] = DIGITS[value % 10];
        value /= 10;
    }
    for (int i = 0; i < 3 && p[i] == DIGITS[0]; i++) {
        p[i] = BLANK;                   // hide leading zeros
    }
    setBuffer(p);
}

void Display7Seg::showFull() {
    const uint8_t p[4] = { CH_F, CH_U, CH_L, CH_L };
    setBuffer(p);
}

void Display7Seg::showDashes() {
    const uint8_t p[4] = { CH_DASH, CH_DASH, CH_DASH, CH_DASH };
    setBuffer(p);
}

void Display7Seg::showAll() {
    const uint8_t p[4] = { 0xFF, 0xFF, 0xFF, 0xFF };
    setBuffer(p);
}

void Display7Seg::clear() {
    const uint8_t p[4] = { BLANK, BLANK, BLANK, BLANK };
    setBuffer(p);
}

void Display7Seg::showArrow(int frame, bool leftToRight) {
    uint8_t p[4] = { BLANK, BLANK, BLANK, BLANK };
    if (leftToRight) {
        int head = frame - 1;           // moves left -> right
        if (head >= 0 && head < 4)         p[head]     = HEAD_RIGHT;
        if (head - 1 >= 0 && head - 1 < 4) p[head - 1] = CH_DASH;
    } else {
        int head = 4 - frame;           // moves right -> left
        if (head >= 0 && head < 4)         p[head]     = HEAD_LEFT;
        if (head + 1 >= 0 && head + 1 < 4) p[head + 1] = CH_DASH;
    }
    setBuffer(p);
}

void Display7Seg::setStatusDot(bool on) {
    statusDot_ = on;
}
