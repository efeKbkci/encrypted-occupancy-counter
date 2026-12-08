#ifndef AE_ENGINE_H
#define AE_ENGINE_H

#include <cstddef>
#include <cstdint>

class AE_Engine {
public:
    static constexpr size_t KEY_SIZE = 16;
    static constexpr size_t NONCE_SIZE = 12;
    static constexpr size_t TAG_SIZE = 8;
    static constexpr size_t MAX_DATA_SIZE = 249;

    AE_Engine() = default;

    bool encrypt(const uint8_t key[KEY_SIZE],
                 const uint8_t nonce[NONCE_SIZE],
                 const uint8_t* ad,
                 size_t adLen,
                 const uint8_t* plaintext,
                 size_t len,
                 uint8_t* ciphertext,
                 uint8_t tag[TAG_SIZE]) const;

    bool decryptAndVerify(const uint8_t key[KEY_SIZE],
                          const uint8_t nonce[NONCE_SIZE],
                          const uint8_t* ad,
                          size_t adLen,
                          const uint8_t* ciphertext,
                          size_t len,
                          const uint8_t tag[TAG_SIZE],
                          uint8_t* plaintext) const;

private:
    static constexpr uint32_t ROUNDS_SHORT = 640u;
    static constexpr uint32_t ROUNDS_LONG = 1024u;

    static constexpr uint8_t FRAME_NONCE = 1u;
    static constexpr uint8_t FRAME_AD = 3u;
    static constexpr uint8_t FRAME_PC = 5u;
    static constexpr uint8_t FRAME_TAG = 7u;

    static void permute(uint32_t state[4], const uint8_t key[KEY_SIZE], uint32_t rounds);
    static void xorFrameBits(uint32_t state[4], uint8_t frameBits);
    static void initialize(uint32_t state[4],
                           const uint8_t key[KEY_SIZE],
                           const uint8_t nonce[NONCE_SIZE]);
    static void processAD(uint32_t state[4],
                          const uint8_t key[KEY_SIZE],
                          const uint8_t* ad,
                          size_t adLen);
    static void finalizeTag(uint32_t state[4],
                            const uint8_t key[KEY_SIZE],
                            uint8_t tag[TAG_SIZE]);

    static uint32_t loadLE32(const uint8_t bytes[4]);
    static void storeLE32(uint8_t bytes[4], uint32_t word);
    static void secureZero(void* ptr, size_t len);
};

#endif // AE_ENGINE_H
