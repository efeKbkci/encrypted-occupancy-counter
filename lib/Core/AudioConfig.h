#ifndef AUDIO_CONFIG_H
#define AUDIO_CONFIG_H

// Buzzer sound definitions and their packing into an encrypted
// AUDIO_CONFIG DataMessage (no mbed dependency, can be unit tested on a PC).

#include "../Comms/SecureProtocol.h"

#include <cstdint>
#include <cstring>

enum SoundId : uint8_t {
    SOUND_ENTER = 0,
    SOUND_EXIT  = 1,
    SOUND_COUNT = 2
};

struct Tone {
    uint16_t freqHz;      // 0 = silence
    uint16_t durationMs;
};

struct Sound {
    static const uint8_t MAX_TONES = 3;
    Tone tones[MAX_TONES];
    uint8_t count;
};

namespace AudioConfig {

// Wire format inside DataMessage (all of it is encrypted):
//   value    = sound id (SOUND_ENTER / SOUND_EXIT)
//   extra[0] = number of tones (1..3)
//   extra[1 + 2*i] = frequency / 20  (0..255 -> 0..5100 Hz)
//   extra[2 + 2*i] = duration  / 10  (1..255 -> 10..2550 ms)
const uint16_t FREQ_STEP = 20;
const uint16_t TIME_STEP = 10;

inline bool encode(SoundId id, const Sound& s, uint32_t timestamp, DataMessage& out) {
    if (id >= SOUND_COUNT || s.count == 0 || s.count > Sound::MAX_TONES) {
        return false;
    }
    std::memset(&out, 0, sizeof(out));
    out.type = DataType::AUDIO_CONFIG;
    out.timestamp = timestamp;
    out.value = static_cast<int32_t>(id);
    out.extra[0] = s.count;
    for (uint8_t i = 0; i < s.count; i++) {
        uint32_t f = s.tones[i].freqHz / FREQ_STEP;
        uint32_t d = s.tones[i].durationMs / TIME_STEP;
        if (f > 255u) f = 255u;
        if (d > 255u) d = 255u;
        if (d == 0u)  d = 1u;
        out.extra[1 + 2 * i] = static_cast<uint8_t>(f);
        out.extra[2 + 2 * i] = static_cast<uint8_t>(d);
    }
    out.extraLen = static_cast<uint8_t>(1 + 2 * s.count);
    return true;
}

inline bool decode(const DataMessage& in, SoundId& id, Sound& out) {
    if (in.type != DataType::AUDIO_CONFIG) return false;
    if (in.value < 0 || in.value >= SOUND_COUNT) return false;
    const uint8_t n = in.extra[0];
    if (n == 0 || n > Sound::MAX_TONES || in.extraLen != 1 + 2 * n) return false;

    id = static_cast<SoundId>(in.value);
    out.count = n;
    for (uint8_t i = 0; i < n; i++) {
        out.tones[i].freqHz     = static_cast<uint16_t>(in.extra[1 + 2 * i] * FREQ_STEP);
        out.tones[i].durationMs = static_cast<uint16_t>(in.extra[2 + 2 * i] * TIME_STEP);
    }
    return true;
}

// Default sounds (short)
inline Sound defaultSound(SoundId id) {
    if (id == SOUND_ENTER) {
        return Sound{ { {2000, 40}, {0, 30}, {2500, 50} }, 3 };   // two short high beeps
    }
    return Sound{ { {900, 100}, {0, 0}, {0, 0} }, 1 };           // one short low beep
}

// Presets the transmitter can send over the air (button on the Nucleo)
const int PRESET_COUNT = 3;
inline void preset(int index, Sound& enter, Sound& exit) {
    switch (index % PRESET_COUNT) {
    case 0:     // default
        enter = defaultSound(SOUND_ENTER);
        exit  = defaultSound(SOUND_EXIT);
        break;
    case 1:     // rising / falling
        enter = Sound{ { {1500, 60}, {2000, 60}, {2600, 80} }, 3 };
        exit  = Sound{ { {2600, 60}, {2000, 60}, {1500, 80} }, 3 };
        break;
    default:    // single long tones
        enter = Sound{ { {3000, 200}, {0, 0}, {0, 0} }, 1 };
        exit  = Sound{ { {600, 200},  {0, 0}, {0, 0} }, 1 };
        break;
    }
}

} // namespace AudioConfig

#endif // AUDIO_CONFIG_H
