#include "Buzzer.h"

namespace {
const int STARTUP_ID = 99;
}

AudioPlayer::AudioPlayer(PinName pin)
    : pwm_(pin),
      queue_(8 * EVENTS_EVENT_SIZE),
      thread_(osPriorityNormal, 1024, nullptr, "audio") {
    sounds_[SOUND_ENTER] = AudioConfig::defaultSound(SOUND_ENTER);
    sounds_[SOUND_EXIT]  = AudioConfig::defaultSound(SOUND_EXIT);
    pwm_.write(0.0f);
}

void AudioPlayer::start() {
    thread_.start(callback(&queue_, &EventQueue::dispatch_forever));
}

void AudioPlayer::play(SoundId id) {
    queue_.call(callback(this, &AudioPlayer::playNow), static_cast<int>(id));
}

void AudioPlayer::playStartupBeep() {
    queue_.call(callback(this, &AudioPlayer::playNow), STARTUP_ID);
}

void AudioPlayer::setSound(SoundId id, const Sound& sound) {
    if (id >= SOUND_COUNT) return;
    lock_.lock();
    sounds_[id] = sound;
    lock_.unlock();
}

void AudioPlayer::playNow(int id) {
    Sound s;
    if (id == STARTUP_ID) {
        s = Sound{ { {1500, 80}, {0, 0}, {0, 0} }, 1 };
    } else if (id >= 0 && id < SOUND_COUNT) {
        lock_.lock();
        s = sounds_[id];
        lock_.unlock();
    } else {
        return;
    }
    playTones(s);
}

void AudioPlayer::playTones(const Sound& s) {
    for (uint8_t i = 0; i < s.count && i < Sound::MAX_TONES; i++) {
        const Tone& t = s.tones[i];
        if (t.durationMs == 0) continue;
        if (t.freqHz == 0) {
            pwm_.write(0.0f);
        } else {
            pwm_.period_us(1000000 / t.freqHz);
            pwm_.write(0.5f);
        }
        ThisThread::sleep_for(std::chrono::milliseconds(t.durationMs));
    }
    pwm_.write(0.0f);
}
