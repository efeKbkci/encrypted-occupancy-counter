#include "Sensors.h"

BeamSensor::BeamSensor(PinName pin, bool activeLow, int debounceMs)
    : in_(pin), activeLow_(activeLow), debounceMs_(debounceMs), pending_(0) {}

void BeamSensor::start() {
    // active-low: the isolator pulls the pin to GND, so we need a pull-up
    in_.mode(activeLow_ ? PullUp : PullDown);
    debounce_.start();
    if (activeLow_) {
        in_.fall(callback(this, &BeamSensor::onTrigger));
    } else {
        in_.rise(callback(this, &BeamSensor::onTrigger));
    }
}

void BeamSensor::onTrigger() {
    if (debounce_.elapsed_time() > std::chrono::milliseconds(debounceMs_)) {
        pending_ = pending_ + 1;
        debounce_.reset();
    }
}

int BeamSensor::takeEvents() {
    core_util_critical_section_enter();
    int n = pending_;
    pending_ = 0;
    core_util_critical_section_exit();
    return n;
}

bool BeamSensor::isBlocked() {
    int level = in_.read();
    return activeLow_ ? (level == 0) : (level == 1);
}
