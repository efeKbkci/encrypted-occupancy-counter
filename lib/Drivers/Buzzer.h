#ifndef BUZZER_H
#define BUZZER_H

#include "mbed.h"
#include "../Core/AudioConfig.h"

// Plays the enter/exit sounds on a PWM buzzer.
// Sounds play in their own thread, so the main loop never waits for them.
class AudioPlayer {
public:
    explicit AudioPlayer(PinName pin);

    void start();

    void play(SoundId id);                          // non-blocking
    void playStartupBeep();                         // non-blocking
    void setSound(SoundId id, const Sound& sound);  // e.g. from an AUDIO_CONFIG message

private:
    PwmOut pwm_;
    Sound sounds_[SOUND_COUNT];
    Mutex lock_;
    EventQueue queue_;
    Thread thread_;

    void playNow(int id);                           // runs in the audio thread
    void playTones(const Sound& s);
};

#endif // BUZZER_H
