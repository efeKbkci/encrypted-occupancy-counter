// Desktop test for the AUDIO_CONFIG message packing and its encrypted transport.
// Compile: g++ -std=c++14 -Wall -Wextra lib/Crypto/AE_Engine.cpp lib/Comms/SecureProtocol.cpp test/test_audio_config.cpp -o test_audio_config
#include "../lib/Core/AudioConfig.h"
#include "../lib/Comms/SecureProtocol.h"
#include <cassert>
#include <deque>
#include <array>
#include <iostream>

namespace {
class LoopRadio : public IRadioLink {
public:
    LoopRadio* peer = nullptr;
    std::deque<std::array<uint8_t, 32>> q;
    bool sendPacket(const uint8_t* d, size_t n) override {
        std::array<uint8_t, 32> p{}; std::memcpy(p.data(), d, n); peer->q.push_back(p); return true;
    }
    bool hasPacket() override { return !q.empty(); }
    size_t receivePacket(uint8_t* b, size_t m) override {
        if (q.empty()) return 0;
        std::memcpy(b, q.front().data(), m < 32 ? m : 32);
        q.pop_front();
        return m < 32 ? m : 32;
    }
};
// Lets the receiver answer while the transmitter waits
SecureProtocol* gRx = nullptr;
void rxHook(void*) { DataMessage m; bool h; gRx->pollReceiver(&m, &h); }
}

int main() {
    int passed = 0;

    // 1. encode -> decode round trip for every preset
    for (int i = 0; i < AudioConfig::PRESET_COUNT; i++) {
        Sound en, ex; AudioConfig::preset(i, en, ex);
        const Sound* list[2] = { &en, &ex };
        for (int k = 0; k < 2; k++) {
            DataMessage m; assert(AudioConfig::encode(static_cast<SoundId>(k), *list[k], 1234u + i, m));
            uint8_t buf[SecureProtocol::MAX_PAYLOAD_SIZE]; size_t len = 0;
            assert(SecureProtocol::serializeDataMessage(m, buf, len));
            assert(len <= SecureProtocol::MAX_PAYLOAD_SIZE);
            DataMessage back; assert(SecureProtocol::deserializeDataMessage(buf, len, back));
            SoundId id; Sound s; assert(AudioConfig::decode(back, id, s));
            assert(id == k && s.count == list[k]->count);
            for (int t = 0; t < s.count; t++) {
                assert(s.tones[t].freqHz / 20 == list[k]->tones[t].freqHz / 20);
            }
        }
    }
    std::cout << "[PASS] audio presets encode/decode round trip\n"; passed++;

    // 2. bad messages are rejected
    DataMessage bad; std::memset(&bad, 0, sizeof(bad));
    bad.type = DataType::AUDIO_CONFIG; bad.value = 5; bad.extra[0] = 1; bad.extraLen = 3;
    SoundId id; Sound s;
    assert(!AudioConfig::decode(bad, id, s));
    bad.value = 0; bad.extra[0] = 4; bad.extraLen = 9;
    assert(!AudioConfig::decode(bad, id, s));
    std::cout << "[PASS] invalid sound messages rejected\n"; passed++;

    // 3. full flow: auth -> key exchange -> encrypted sound with Kr -> ACK
    uint8_t k1[16], ktx[16];
    for (int i = 0; i < 16; i++) { k1[i] = (uint8_t)(i * 7 + 1); ktx[i] = (uint8_t)(i * 13 + 5); }
    LoopRadio a, b; a.peer = &b; b.peer = &a;
    SecureProtocol tx(a, k1, ktx), rx(b, k1, ktx);
    gRx = &rx;
    tx.setUsePrivateKeyForData(true); rx.setUsePrivateKeyForData(true);
    assert(tx.runAuthentication(0xCAFEBABEu, 10, rxHook, nullptr));
    assert(rx.isAuthenticated());
    assert(tx.runKeyExchange(10, rxHook, nullptr));
    assert(tx.hasPrivateKey() && rx.hasPrivateKey());
    Sound en, ex; AudioConfig::preset(1, en, ex);
    DataMessage m; assert(AudioConfig::encode(SOUND_EXIT, ex, 42u, m));
    assert(tx.sendEncryptedData(m));
    DataMessage got; bool has = false;
    rx.pollReceiver(&got, &has);
    assert(has);
    assert(tx.handleDataAck());
    assert(AudioConfig::decode(got, id, s) && id == SOUND_EXIT && s.count == ex.count && got.timestamp == 42u);
    std::cout << "[PASS] encrypted sound update with private key Kr + ACK\n"; passed++;

    std::cout << "Summary: " << passed << "/3 tests passed.\n";
    return 0;
}
