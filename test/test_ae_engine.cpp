// Standalone desktop unit tests for AE_Engine (TinyJAMBU-128 style AEAD)
// Compile: g++ -std=c++14 -Wall -Wextra lib/Crypto/AE_Engine.cpp test/test_ae_engine.cpp -o test_ae_engine

#include "../lib/Crypto/AE_Engine.h"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>

namespace {

bool isAllZero(const uint8_t* buf, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        if (buf[i] != 0u) {
            return false;
        }
    }
    return true;
}

void fillPattern(uint8_t* buf, size_t len, uint8_t seed) {
    for (size_t i = 0; i < len; ++i) {
        buf[i] = static_cast<uint8_t>((seed + i * 37u) & 0xFFu);
    }
}

uint32_t refLoadLE32(const uint8_t b[4]) {
    return static_cast<uint32_t>(b[0]) |
           (static_cast<uint32_t>(b[1]) << 8) |
           (static_cast<uint32_t>(b[2]) << 16) |
           (static_cast<uint32_t>(b[3]) << 24);
}

void refStoreLE32(uint8_t b[4], uint32_t w) {
    b[0] = static_cast<uint8_t>(w & 0xFFu);
    b[1] = static_cast<uint8_t>((w >> 8) & 0xFFu);
    b[2] = static_cast<uint8_t>((w >> 16) & 0xFFu);
    b[3] = static_cast<uint8_t>((w >> 24) & 0xFFu);
}

// Independent 32-bit word-parallel TinyJAMBU-128 v2 reference update for cross-checking
void refTinyJambuUpdate32(uint32_t s[4], const uint8_t key[16], uint32_t rounds) {
    const uint32_t steps = rounds >> 5;
    for (uint32_t step = 0; step < steps; ++step) {
        const uint32_t t1 = (s[1] >> 15) | (s[2] << 17);
        const uint32_t t2 = (s[2] >> 6)  | (s[3] << 26);
        const uint32_t t3 = (s[2] >> 21) | (s[3] << 11);
        const uint32_t t4 = (s[2] >> 27) | (s[3] << 5);
        const uint32_t kw = refLoadLE32(key + ((step & 3u) * 4u));
        const uint32_t fb = s[0] ^ t1 ^ (~(t2 & t3)) ^ t4 ^ kw;
        s[0] = s[1];
        s[1] = s[2];
        s[2] = s[3];
        s[3] = fb;
    }
}

void refTinyJambuEncrypt(const uint8_t key[16],
                         const uint8_t nonce[12],
                         const uint8_t* ad,
                         size_t adLen,
                         const uint8_t* pt,
                         size_t len,
                         uint8_t* ct,
                         uint8_t tag[8]) {
    uint32_t s[4] = {0u, 0u, 0u, 0u};
    refTinyJambuUpdate32(s, key, 1024u);

    for (size_t i = 0; i < 3u; ++i) {
        s[1] ^= (1u << 4);
        refTinyJambuUpdate32(s, key, 640u);
        s[3] ^= refLoadLE32(nonce + i * 4u);
    }

    for (size_t i = 0; i < adLen / 4u; ++i) {
        s[1] ^= (3u << 4);
        refTinyJambuUpdate32(s, key, 640u);
        s[3] ^= refLoadLE32(ad + i * 4u);
    }
    if ((adLen & 3u) > 0u) {
        s[1] ^= (3u << 4);
        refTinyJambuUpdate32(s, key, 640u);
        for (size_t j = 0; j < (adLen & 3u); ++j) {
            s[3] ^= static_cast<uint32_t>(ad[(adLen & ~static_cast<size_t>(3u)) + j]) << (8u * j);
        }
        s[1] ^= static_cast<uint32_t>(adLen & 3u);
    }

    for (size_t i = 0; i < len / 4u; ++i) {
        s[1] ^= (5u << 4);
        refTinyJambuUpdate32(s, key, 1024u);
        const uint32_t mw = refLoadLE32(pt + i * 4u);
        s[3] ^= mw;
        refStoreLE32(ct + i * 4u, s[2] ^ mw);
    }
    if ((len & 3u) > 0u) {
        s[1] ^= (5u << 4);
        refTinyJambuUpdate32(s, key, 1024u);
        const size_t base = len & ~static_cast<size_t>(3u);
        for (size_t j = 0; j < (len & 3u); ++j) {
            const uint8_t mb = pt[base + j];
            s[3] ^= static_cast<uint32_t>(mb) << (8u * j);
            ct[base + j] = static_cast<uint8_t>(((s[2] >> (8u * j)) & 0xFFu) ^ mb);
        }
        s[1] ^= static_cast<uint32_t>(len & 3u);
    }

    s[1] ^= (7u << 4);
    refTinyJambuUpdate32(s, key, 1024u);
    refStoreLE32(tag, s[2]);

    s[1] ^= (7u << 4);
    refTinyJambuUpdate32(s, key, 640u);
    refStoreLE32(tag + 4u, s[2]);
}

// 1. Standard round-trip encryption and decryption (4, 16, 32-byte payloads with AD)
bool testAlignedRoundTrip() {
    AE_Engine engine;
    uint8_t key[AE_Engine::KEY_SIZE];
    uint8_t nonce[AE_Engine::NONCE_SIZE];
    uint8_t ad[16];
    fillPattern(key, sizeof(key), 0x10u);
    fillPattern(nonce, sizeof(nonce), 0x20u);
    fillPattern(ad, sizeof(ad), 0x30u);

    const size_t sizes[] = {4u, 16u, 32u};
    for (size_t idx = 0; idx < sizeof(sizes) / sizeof(sizes[0]); ++idx) {
        const size_t len = sizes[idx];
        uint8_t pt[32];
        uint8_t ct[32];
        uint8_t dec[32];
        uint8_t tag[AE_Engine::TAG_SIZE];

        fillPattern(pt, len, static_cast<uint8_t>(0x40u + len));
        std::memset(ct, 0, sizeof(ct));
        std::memset(dec, 0xAA, sizeof(dec));

        if (!engine.encrypt(key, nonce, ad, sizeof(ad), pt, len, ct, tag)) {
            return false;
        }
        if (std::memcmp(pt, ct, len) == 0) {
            return false;
        }
        if (!engine.decryptAndVerify(key, nonce, ad, sizeof(ad), ct, len, tag, dec)) {
            return false;
        }
        if (std::memcmp(pt, dec, len) != 0) {
            return false;
        }
    }
    return true;
}

// 2. Non-4-byte-aligned lengths (1, 2, 3, 5, 7, 13, 31, 249 bytes) for both AD and plaintext
bool testUnalignedRoundTrip() {
    AE_Engine engine;
    uint8_t key[AE_Engine::KEY_SIZE];
    uint8_t nonce[AE_Engine::NONCE_SIZE];
    fillPattern(key, sizeof(key), 0x55u);
    fillPattern(nonce, sizeof(nonce), 0x77u);

    const size_t lengths[] = {1u, 2u, 3u, 5u, 7u, 13u, 31u, 249u};
    const size_t count = sizeof(lengths) / sizeof(lengths[0]);

    uint8_t ad[AE_Engine::MAX_DATA_SIZE];
    uint8_t pt[AE_Engine::MAX_DATA_SIZE];
    uint8_t ct[AE_Engine::MAX_DATA_SIZE];
    uint8_t dec[AE_Engine::MAX_DATA_SIZE];
    uint8_t tag[AE_Engine::TAG_SIZE];

    for (size_t i = 0; i < count; ++i) {
        for (size_t j = 0; j < count; ++j) {
            const size_t adLen = lengths[i];
            const size_t ptLen = lengths[j];

            fillPattern(ad, adLen, static_cast<uint8_t>(adLen));
            fillPattern(pt, ptLen, static_cast<uint8_t>(ptLen ^ 0x99u));
            std::memset(ct, 0, ptLen);
            std::memset(dec, 0xFF, ptLen);

            if (!engine.encrypt(key, nonce, ad, adLen, pt, ptLen, ct, tag)) {
                return false;
            }
            if (!engine.decryptAndVerify(key, nonce, ad, adLen, ct, ptLen, tag, dec)) {
                return false;
            }
            if (std::memcmp(pt, dec, ptLen) != 0) {
                return false;
            }
        }
    }
    return true;
}

// 3. Empty AD and empty plaintext (authentication-only and completely empty) cases
bool testEmptyInputs() {
    AE_Engine engine;
    uint8_t key[AE_Engine::KEY_SIZE];
    uint8_t nonce[AE_Engine::NONCE_SIZE];
    fillPattern(key, sizeof(key), 0x11u);
    fillPattern(nonce, sizeof(nonce), 0x22u);

    // Case A: Empty AD (nullptr, 0), non-empty plaintext
    uint8_t pt[13];
    uint8_t ct[13];
    uint8_t dec[13];
    uint8_t tag[AE_Engine::TAG_SIZE];
    fillPattern(pt, sizeof(pt), 0x33u);

    if (!engine.encrypt(key, nonce, nullptr, 0u, pt, sizeof(pt), ct, tag)) {
        return false;
    }
    if (!engine.decryptAndVerify(key, nonce, nullptr, 0u, ct, sizeof(pt), tag, dec)) {
        return false;
    }
    if (std::memcmp(pt, dec, sizeof(pt)) != 0) {
        return false;
    }

    // Case B: Non-empty AD, empty plaintext (authentication-only mode with nullptr buffers)
    uint8_t ad[9];
    fillPattern(ad, sizeof(ad), 0x44u);
    if (!engine.encrypt(key, nonce, ad, sizeof(ad), nullptr, 0u, nullptr, tag)) {
        return false;
    }
    if (!engine.decryptAndVerify(key, nonce, ad, sizeof(ad), nullptr, 0u, tag, nullptr)) {
        return false;
    }

    // Tampering AD in auth-only mode must fail verification
    ad[4] ^= 0x01u;
    if (engine.decryptAndVerify(key, nonce, ad, sizeof(ad), nullptr, 0u, tag, nullptr)) {
        return false;
    }

    // Case C: Both AD and plaintext empty
    if (!engine.encrypt(key, nonce, nullptr, 0u, nullptr, 0u, nullptr, tag)) {
        return false;
    }
    if (!engine.decryptAndVerify(key, nonce, nullptr, 0u, nullptr, 0u, tag, nullptr)) {
        return false;
    }

    return true;
}

// 4. Tamper detection: flipping 1 bit in ciphertext, AD, or tag must fail and zero output buffer
bool testTamperDetection() {
    AE_Engine engine;
    uint8_t key[AE_Engine::KEY_SIZE];
    uint8_t nonce[AE_Engine::NONCE_SIZE];
    uint8_t ad[13];
    uint8_t pt[19];
    uint8_t ct[19];
    uint8_t dec[19];
    uint8_t tag[AE_Engine::TAG_SIZE];

    fillPattern(key, sizeof(key), 0xA1u);
    fillPattern(nonce, sizeof(nonce), 0xB2u);
    fillPattern(ad, sizeof(ad), 0xC3u);
    fillPattern(pt, sizeof(pt), 0xD4u);

    if (!engine.encrypt(key, nonce, ad, sizeof(ad), pt, sizeof(pt), ct, tag)) {
        return false;
    }

    // Flip 1 bit in each byte of ciphertext
    for (size_t i = 0; i < sizeof(ct); ++i) {
        uint8_t tamperedCt[sizeof(ct)];
        std::memcpy(tamperedCt, ct, sizeof(ct));
        tamperedCt[i] ^= static_cast<uint8_t>(1u << (i & 7u));

        std::memset(dec, 0xAA, sizeof(dec));
        if (engine.decryptAndVerify(key, nonce, ad, sizeof(ad), tamperedCt, sizeof(ct), tag, dec)) {
            return false;
        }
        if (!isAllZero(dec, sizeof(dec))) {
            return false;
        }
    }

    // Flip 1 bit in each byte of AD
    for (size_t i = 0; i < sizeof(ad); ++i) {
        uint8_t tamperedAd[sizeof(ad)];
        std::memcpy(tamperedAd, ad, sizeof(ad));
        tamperedAd[i] ^= static_cast<uint8_t>(1u << (i & 7u));

        std::memset(dec, 0xBB, sizeof(dec));
        if (engine.decryptAndVerify(key, nonce, tamperedAd, sizeof(ad), ct, sizeof(ct), tag, dec)) {
            return false;
        }
        if (!isAllZero(dec, sizeof(dec))) {
            return false;
        }
    }

    // Flip 1 bit in each byte of tag
    for (size_t i = 0; i < AE_Engine::TAG_SIZE; ++i) {
        uint8_t tamperedTag[AE_Engine::TAG_SIZE];
        std::memcpy(tamperedTag, tag, AE_Engine::TAG_SIZE);
        tamperedTag[i] ^= static_cast<uint8_t>(1u << (i & 7u));

        std::memset(dec, 0xCC, sizeof(dec));
        if (engine.decryptAndVerify(key, nonce, ad, sizeof(ad), ct, sizeof(ct), tamperedTag, dec)) {
            return false;
        }
        if (!isAllZero(dec, sizeof(dec))) {
            return false;
        }
    }

    return true;
}

// 5. Wrong key or wrong nonce must fail verification and zero output buffer
bool testWrongKeyOrNonce() {
    AE_Engine engine;
    uint8_t key[AE_Engine::KEY_SIZE];
    uint8_t nonce[AE_Engine::NONCE_SIZE];
    uint8_t ad[8];
    uint8_t pt[16];
    uint8_t ct[16];
    uint8_t dec[16];
    uint8_t tag[AE_Engine::TAG_SIZE];

    fillPattern(key, sizeof(key), 0x01u);
    fillPattern(nonce, sizeof(nonce), 0x02u);
    fillPattern(ad, sizeof(ad), 0x03u);
    fillPattern(pt, sizeof(pt), 0x04u);

    if (!engine.encrypt(key, nonce, ad, sizeof(ad), pt, sizeof(pt), ct, tag)) {
        return false;
    }

    // Wrong key (1 bit flipped)
    uint8_t wrongKey[AE_Engine::KEY_SIZE];
    std::memcpy(wrongKey, key, sizeof(key));
    wrongKey[7] ^= 0x01u;
    std::memset(dec, 0xEE, sizeof(dec));
    if (engine.decryptAndVerify(wrongKey, nonce, ad, sizeof(ad), ct, sizeof(ct), tag, dec)) {
        return false;
    }
    if (!isAllZero(dec, sizeof(dec))) {
        return false;
    }

    // Wrong nonce (1 bit flipped)
    uint8_t wrongNonce[AE_Engine::NONCE_SIZE];
    std::memcpy(wrongNonce, nonce, sizeof(nonce));
    wrongNonce[11] ^= 0x80u;
    std::memset(dec, 0xEE, sizeof(dec));
    if (engine.decryptAndVerify(key, wrongNonce, ad, sizeof(ad), ct, sizeof(ct), tag, dec)) {
        return false;
    }
    if (!isAllZero(dec, sizeof(dec))) {
        return false;
    }

    return true;
}

// 6. Same key + plaintext with different nonces must produce different ciphertexts and tags
bool testNonceUniqueness() {
    AE_Engine engine;
    uint8_t key[AE_Engine::KEY_SIZE];
    uint8_t nonce1[AE_Engine::NONCE_SIZE];
    uint8_t nonce2[AE_Engine::NONCE_SIZE];
    uint8_t ad[8];
    uint8_t pt[16];
    uint8_t ct1[16];
    uint8_t ct2[16];
    uint8_t ct1Repeat[16];
    uint8_t tag1[AE_Engine::TAG_SIZE];
    uint8_t tag2[AE_Engine::TAG_SIZE];
    uint8_t tag1Repeat[AE_Engine::TAG_SIZE];

    fillPattern(key, sizeof(key), 0x61u);
    fillPattern(nonce1, sizeof(nonce1), 0x71u);
    std::memcpy(nonce2, nonce1, sizeof(nonce1));
    nonce2[0] ^= 0x01u;

    fillPattern(ad, sizeof(ad), 0x81u);
    fillPattern(pt, sizeof(pt), 0x91u);

    if (!engine.encrypt(key, nonce1, ad, sizeof(ad), pt, sizeof(pt), ct1, tag1)) {
        return false;
    }
    if (!engine.encrypt(key, nonce2, ad, sizeof(ad), pt, sizeof(pt), ct2, tag2)) {
        return false;
    }
    if (!engine.encrypt(key, nonce1, ad, sizeof(ad), pt, sizeof(pt), ct1Repeat, tag1Repeat)) {
        return false;
    }

    // Different nonces -> different ciphertext and different tag
    if (std::memcmp(ct1, ct2, sizeof(pt)) == 0) {
        return false;
    }
    if (std::memcmp(tag1, tag2, AE_Engine::TAG_SIZE) == 0) {
        return false;
    }

    // Identical nonce -> deterministic output
    if (std::memcmp(ct1, ct1Repeat, sizeof(pt)) != 0) {
        return false;
    }
    if (std::memcmp(tag1, tag1Repeat, AE_Engine::TAG_SIZE) != 0) {
        return false;
    }

    return true;
}

// 7. Rejecting payloads or AD of length >= 250 bytes (and invalid null pointers)
bool testLengthBoundsAndInvalidInputs() {
    AE_Engine engine;
    uint8_t key[AE_Engine::KEY_SIZE] = {0};
    uint8_t nonce[AE_Engine::NONCE_SIZE] = {0};
    uint8_t buf[300] = {0};
    uint8_t out[300] = {0};
    uint8_t tag[AE_Engine::TAG_SIZE] = {0};

    // Maximum valid length (249 bytes) must succeed
    if (!engine.encrypt(key, nonce, buf, 249u, buf, 249u, out, tag)) {
        return false;
    }
    if (!engine.decryptAndVerify(key, nonce, buf, 249u, out, 249u, tag, buf)) {
        return false;
    }

    // Plaintext/ciphertext length >= 250 must be rejected
    if (engine.encrypt(key, nonce, buf, 10u, buf, 250u, out, tag)) {
        return false;
    }
    if (engine.encrypt(key, nonce, buf, 10u, buf, 300u, out, tag)) {
        return false;
    }
    if (engine.decryptAndVerify(key, nonce, buf, 10u, out, 250u, tag, buf)) {
        return false;
    }
    if (engine.decryptAndVerify(key, nonce, buf, 10u, out, 300u, tag, buf)) {
        return false;
    }

    // AD length >= 250 must be rejected
    if (engine.encrypt(key, nonce, buf, 250u, buf, 10u, out, tag)) {
        return false;
    }
    if (engine.encrypt(key, nonce, buf, 300u, buf, 10u, out, tag)) {
        return false;
    }
    if (engine.decryptAndVerify(key, nonce, buf, 250u, out, 10u, tag, buf)) {
        return false;
    }
    if (engine.decryptAndVerify(key, nonce, buf, 300u, out, 10u, tag, buf)) {
        return false;
    }

    // Null pointer with non-zero length must be rejected
    if (engine.encrypt(key, nonce, nullptr, 4u, buf, 4u, out, tag)) {
        return false;
    }
    if (engine.encrypt(key, nonce, buf, 4u, nullptr, 4u, out, tag)) {
        return false;
    }
    if (engine.encrypt(key, nonce, buf, 4u, buf, 4u, nullptr, tag)) {
        return false;
    }
    if (engine.decryptAndVerify(key, nonce, nullptr, 4u, out, 4u, tag, buf)) {
        return false;
    }
    if (engine.decryptAndVerify(key, nonce, buf, 4u, nullptr, 4u, tag, buf)) {
        return false;
    }
    if (engine.decryptAndVerify(key, nonce, buf, 4u, out, 4u, tag, nullptr)) {
        return false;
    }

    return true;
}

// 8. Cross-verification against independent 32-bit word-parallel TinyJAMBU-128 v2 reference
bool testTinyJambuReferenceEquivalence() {
    AE_Engine engine;
    uint8_t key[16];
    uint8_t nonce[12];
    uint8_t ad[32];
    uint8_t pt[32];

    for (size_t i = 0; i < sizeof(key); ++i) key[i] = static_cast<uint8_t>(i);
    for (size_t i = 0; i < sizeof(nonce); ++i) nonce[i] = static_cast<uint8_t>(i);
    for (size_t i = 0; i < sizeof(ad); ++i) ad[i] = static_cast<uint8_t>(i);
    for (size_t i = 0; i < sizeof(pt); ++i) pt[i] = static_cast<uint8_t>(i);

    const size_t testLens[] = {0u, 1u, 2u, 3u, 4u, 5u, 8u, 13u, 16u, 31u, 32u};
    const size_t count = sizeof(testLens) / sizeof(testLens[0]);

    for (size_t i = 0; i < count; ++i) {
        for (size_t j = 0; j < count; ++j) {
            const size_t adLen = testLens[i];
            const size_t ptLen = testLens[j];

            uint8_t ctActual[32] = {0};
            uint8_t ctRef[32] = {0};
            uint8_t tagActual[8] = {0};
            uint8_t tagRef[8] = {0};

            if (!engine.encrypt(key, nonce, ad, adLen, pt, ptLen, ctActual, tagActual)) {
                return false;
            }
            refTinyJambuEncrypt(key, nonce, ad, adLen, pt, ptLen, ctRef, tagRef);

            if (ptLen > 0u && std::memcmp(ctActual, ctRef, ptLen) != 0) {
                return false;
            }
            if (std::memcmp(tagActual, tagRef, AE_Engine::TAG_SIZE) != 0) {
                return false;
            }
        }
    }
    return true;
}

struct TestCase {
    const char* name;
    bool (*fn)();
};

} // namespace

int main() {
    const TestCase tests[] = {
        {"Aligned round-trip (4, 16, 32-byte payloads with AD)", testAlignedRoundTrip},
        {"Unaligned round-trip (1, 2, 3, 5, 7, 13, 31, 249 bytes)", testUnalignedRoundTrip},
        {"Empty AD and empty plaintext (auth-only) cases", testEmptyInputs},
        {"Tamper detection (1-bit flip in ciphertext, AD, tag + zeroing)", testTamperDetection},
        {"Wrong key and wrong nonce rejection", testWrongKeyOrNonce},
        {"Nonce uniqueness and encryption determinism", testNonceUniqueness},
        {"Length bounds (< 250 bytes) and invalid input rejection", testLengthBoundsAndInvalidInputs},
        {"TinyJAMBU-128 v2 word-parallel reference cross-check", testTinyJambuReferenceEquivalence},
    };

    const size_t total = sizeof(tests) / sizeof(tests[0]);
    size_t passed = 0;

    std::cout << "=== AE_Engine Unit Tests ===\n";
    for (size_t i = 0; i < total; ++i) {
        const bool ok = tests[i].fn();
        std::cout << (ok ? "[PASS] " : "[FAIL] ") << tests[i].name << "\n";
        if (ok) {
            ++passed;
        }
    }

    std::cout << "----------------------------\n";
    std::cout << "Summary: " << passed << "/" << total << " tests passed.\n";

    assert(passed == total);
    return (passed == total) ? 0 : 1;
}
