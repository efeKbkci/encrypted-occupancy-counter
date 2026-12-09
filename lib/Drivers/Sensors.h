#ifndef SENSORS_H
#define SENSORS_H

#include "mbed.h"

// Through-beam sensor (E3F-5DP1) read through the optical isolator.
// Every time the beam is broken, one "person" event is counted.
class BeamSensor {
public:
    BeamSensor(PinName pin, bool activeLow, int debounceMs);

    void start();

    // Returns how many people passed since the last call (and clears it)
    int takeEvents();

    // true while something is blocking the beam
    bool isBlocked();

private:
    InterruptIn in_;
    bool activeLow_;
    int debounceMs_;
    Timer debounce_;
    volatile int pending_;

    void onTrigger();                   // runs in interrupt context
};

#endif // SENSORS_H
