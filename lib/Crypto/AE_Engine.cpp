#include "AE_Engine.h"

#include <cstring>

constexpr size_t AE_Engine::KEY_SIZE;
constexpr size_t AE_Engine::NONCE_SIZE;
constexpr size_t AE_Engine::TAG_SIZE;
constexpr size_t AE_Engine::MAX_DATA_SIZE;

uint32_t AE_Engine::loadLE32(const uint8_t bytes[4]) {
    return static_cast<uint32_t>(bytes[0]) |
           (static_cast<uint32_t>(bytes[1]) << 8) |
           (static_cast<uint32_t>(bytes[2]) << 16) |
           (static_cast<uint32_t>(bytes[3]) << 24);
}

void AE_Engine::storeLE32(uint8_t bytes[4], uint32_t word) {
    bytes[0] = static_cast<uint8_t>(word & 0xFFu);
    bytes[1] = static_cast<uint8_t>((word >> 8) & 0xFFu);
    bytes[2] = static_cast<uint8_t>((word >> 16) & 0xFFu);
    bytes[3] = static_cast<uint8_t>((word >> 24) & 0xFFu);
}

void AE_Engine::secureZero(void* ptr, size_t len) {
    if (ptr == nullptr || len == 0u) {
        return;
    }
    std::memset(ptr, 0, len);
    volatile uint8_t* vptr = static_cast<volatile uint8_t*>(ptr);
    for (size_t i = 0; i < len; ++i) {
        vptr[i] = 0u;
    }
}

void AE_Engine::permute(uint32_t state[4], const uint8_t key[KEY_SIZE], uint32_t rounds) {
    for (uint32_t i = 0; i < rounds; ++i) {
        const uint32_t s0  = (state[0] >> 0)  & 1u;
        const uint32_t s47 = (state[1] >> 15) & 1u;
        const uint32_t s70 = (state[2] >> 6)  & 1u;
        const uint32_t s85 = (state[2] >> 21) & 1u;
        const uint32_t s91 = (state[2] >> 27) & 1u;
        const uint32_t ki  = (static_cast<uint32_t>(key[(i & 127u) >> 3]) >> (i & 7u)) & 1u;

        const uint32_t feedback = (s0 ^ s47 ^ ((~(s70 & s85)) & 1u) ^ s91 ^ ki) & 1u;

        state[0] = (state[0] >> 1) | (state[1] << 31);
        state[1] = (state[1] >> 1) | (state[2] << 31);
        state[2] = (state[2] >> 1) | (state[3] << 31);
        state[3] = (state[3] >> 1) | (feedback << 31);
    }
}

void AE_Engine::xorFrameBits(uint32_t state[4], uint8_t frameBits) {
    state[1] ^= static_cast<uint32_t>(frameBits & 0x07u) << 4;
}

void AE_Engine::initialize(uint32_t state[4],
                           const uint8_t key[KEY_SIZE],
                           const uint8_t nonce[NONCE_SIZE]) {
    std::memset(state, 0, 4u * sizeof(uint32_t));
    permute(state, key, ROUNDS_LONG);

    for (size_t i = 0; i < 3u; ++i) {
        xorFrameBits(state, FRAME_NONCE);
        permute(state, key, ROUNDS_SHORT);
        state[3] ^= loadLE32(nonce + (i * 4u));
    }
}

void AE_Engine::processAD(uint32_t state[4],
                          const uint8_t key[KEY_SIZE],
                          const uint8_t* ad,
                          size_t adLen) {
    const size_t fullBlocks = adLen / 4u;
    for (size_t i = 0; i < fullBlocks; ++i) {
        xorFrameBits(state, FRAME_AD);
        permute(state, key, ROUNDS_SHORT);
        state[3] ^= loadLE32(ad + (i * 4u));
    }

    const size_t rem = adLen & 3u;
    if (rem > 0u) {
        xorFrameBits(state, FRAME_AD);
        permute(state, key, ROUNDS_SHORT);
        const size_t offset = fullBlocks * 4u;
        for (size_t j = 0; j < rem; ++j) {
            state[3] ^= static_cast<uint32_t>(ad[offset + j]) << (8u * j);
        }
        state[1] ^= static_cast<uint32_t>(rem);
    }
}

void AE_Engine::finalizeTag(uint32_t state[4],
                            const uint8_t key[KEY_SIZE],
                            uint8_t tag[TAG_SIZE]) {
    xorFrameBits(state, FRAME_TAG);
    permute(state, key, ROUNDS_LONG);
    storeLE32(tag, state[2]);

    xorFrameBits(state, FRAME_TAG);
    permute(state, key, ROUNDS_SHORT);
    storeLE32(tag + 4u, state[2]);
}

bool AE_Engine::encrypt(const uint8_t key[KEY_SIZE],
                        const uint8_t nonce[NONCE_SIZE],
                        const uint8_t* ad,
                        size_t adLen,
                        const uint8_t* plaintext,
                        size_t len,
                        uint8_t* ciphertext,
                        uint8_t tag[TAG_SIZE]) const {
    if (key == nullptr || nonce == nullptr || tag == nullptr) {
        return false;
    }
    if (adLen > MAX_DATA_SIZE || len > MAX_DATA_SIZE) {
        return false;
    }
    if (adLen > 0u && ad == nullptr) {
        return false;
    }
    if (len > 0u && (plaintext == nullptr || ciphertext == nullptr)) {
        return false;
    }

    uint32_t state[4];
    initialize(state, key, nonce);
    processAD(state, key, ad, adLen);

    const size_t fullBlocks = len / 4u;
    for (size_t i = 0; i < fullBlocks; ++i) {
        xorFrameBits(state, FRAME_PC);
        permute(state, key, ROUNDS_LONG);
        const size_t offset = i * 4u;
        const uint32_t mWord = loadLE32(plaintext + offset);
        state[3] ^= mWord;
        const uint32_t cWord = state[2] ^ mWord;
        storeLE32(ciphertext + offset, cWord);
    }

    const size_t rem = len & 3u;
    if (rem > 0u) {
        xorFrameBits(state, FRAME_PC);
        permute(state, key, ROUNDS_LONG);
        const size_t offset = fullBlocks * 4u;
        for (size_t j = 0; j < rem; ++j) {
            const uint8_t mByte = plaintext[offset + j];
            const uint8_t s2Byte = static_cast<uint8_t>((state[2] >> (8u * j)) & 0xFFu);
            state[3] ^= static_cast<uint32_t>(mByte) << (8u * j);
            ciphertext[offset + j] = static_cast<uint8_t>(s2Byte ^ mByte);
        }
        state[1] ^= static_cast<uint32_t>(rem);
    }

    finalizeTag(state, key, tag);
    secureZero(state, sizeof(state));
    return true;
}

bool AE_Engine::decryptAndVerify(const uint8_t key[KEY_SIZE],
                                 const uint8_t nonce[NONCE_SIZE],
                                 const uint8_t* ad,
                                 size_t adLen,
                                 const uint8_t* ciphertext,
                                 size_t len,
                                 const uint8_t tag[TAG_SIZE],
                                 uint8_t* plaintext) const {
    if (adLen > MAX_DATA_SIZE || len > MAX_DATA_SIZE) {
        if (len <= MAX_DATA_SIZE && len > 0u && plaintext != nullptr) {
            secureZero(plaintext, len);
        }
        return false;
    }
    if (key == nullptr || nonce == nullptr || tag == nullptr ||
        (adLen > 0u && ad == nullptr) ||
        (len > 0u && (ciphertext == nullptr || plaintext == nullptr))) {
        if (len > 0u && plaintext != nullptr) {
            secureZero(plaintext, len);
        }
        return false;
    }

    uint32_t state[4];
    initialize(state, key, nonce);
    processAD(state, key, ad, adLen);

    const size_t fullBlocks = len / 4u;
    for (size_t i = 0; i < fullBlocks; ++i) {
        xorFrameBits(state, FRAME_PC);
        permute(state, key, ROUNDS_LONG);
        const size_t offset = i * 4u;
        const uint32_t cWord = loadLE32(ciphertext + offset);
        const uint32_t mWord = state[2] ^ cWord;
        state[3] ^= mWord;
        storeLE32(plaintext + offset, mWord);
    }

    const size_t rem = len & 3u;
    if (rem > 0u) {
        xorFrameBits(state, FRAME_PC);
        permute(state, key, ROUNDS_LONG);
        const size_t offset = fullBlocks * 4u;
        for (size_t j = 0; j < rem; ++j) {
            const uint8_t cByte = ciphertext[offset + j];
            const uint8_t s2Byte = static_cast<uint8_t>((state[2] >> (8u * j)) & 0xFFu);
            const uint8_t mByte = static_cast<uint8_t>(s2Byte ^ cByte);
            state[3] ^= static_cast<uint32_t>(mByte) << (8u * j);
            plaintext[offset + j] = mByte;
        }
        state[1] ^= static_cast<uint32_t>(rem);
    }

    uint8_t computedTag[TAG_SIZE];
    finalizeTag(state, key, computedTag);

    volatile uint8_t diff = 0u;
    for (size_t i = 0; i < TAG_SIZE; ++i) {
        diff = static_cast<uint8_t>(diff | (computedTag[i] ^ tag[i]));
    }

    secureZero(state, sizeof(state));
    secureZero(computedTag, sizeof(computedTag));

    if (diff != 0u) {
        if (plaintext != nullptr && len > 0u) {
            secureZero(plaintext, len);
        }
        return false;
    }

    return true;
}
