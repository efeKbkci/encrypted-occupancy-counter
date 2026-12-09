#include "SecureProtocol.h"

#include <cstring>

constexpr uint16_t SecureProtocol::AUTH_CODE_AUTHENTICATION;
constexpr uint16_t SecureProtocol::AUTH_CODE_ENCRYPTED_DATA;
constexpr uint16_t SecureProtocol::AUTH_CODE_KEY_EXCHANGE;
constexpr size_t SecureProtocol::PACKET_SIZE;
constexpr size_t SecureProtocol::HEADER_SIZE;
constexpr size_t SecureProtocol::MAX_PAYLOAD_SIZE;
constexpr size_t SecureProtocol::TAG_SIZE;
constexpr size_t SecureProtocol::PAYLOAD_OFFSET;
constexpr size_t SecureProtocol::TAG_OFFSET;
constexpr uint32_t SecureProtocol::DEFAULT_MAX_POLL_ATTEMPTS;

namespace {

constexpr uint8_t kPacketNoncePrefix[8] = {
    'O', 'C', 'C', 'P', 'R', 'O', 'T', '1'
};

constexpr uint8_t kKeyGenNoncePrefix[8] = {
    'O', 'C', 'C', 'K', 'G', 'E', 'N', '1'
};

} // namespace

SecureProtocol::SecureProtocol(IRadioLink& radio,
                               const uint8_t k1[AE_Engine::KEY_SIZE],
                               const uint8_t kTx[AE_Engine::KEY_SIZE])
    : radio_(radio),
      engine_(),
      authenticated_(false),
      hasPrivateKey_(false),
      hasConfiguredNextKr_(false),
      usePrivateKeyForData_(false),
      nonceCounter_(0u),
      keyGenCounter_(0u),
      awaitingAuthResponse_(false),
      pendingChallenge_(0u),
      awaitingDataAck_(false),
      txKeyExchangeExpectedStep_(0u),
      rxKeyExchangeWaitingStep3_(false) {
    if (k1 != nullptr) {
        std::memcpy(k1_, k1, AE_Engine::KEY_SIZE);
    } else {
        std::memset(k1_, 0, AE_Engine::KEY_SIZE);
    }

    if (kTx != nullptr) {
        std::memcpy(kTx_, kTx, AE_Engine::KEY_SIZE);
    } else {
        std::memset(kTx_, 0, AE_Engine::KEY_SIZE);
    }

    std::memset(kr_, 0, AE_Engine::KEY_SIZE);
    std::memset(pendingKr_, 0, AE_Engine::KEY_SIZE);
    std::memset(configuredNextKr_, 0, AE_Engine::KEY_SIZE);
}

SecureProtocol::~SecureProtocol() {
    secureZero(k1_, sizeof(k1_));
    secureZero(kTx_, sizeof(kTx_));
    secureZero(kr_, sizeof(kr_));
    secureZero(pendingKr_, sizeof(pendingKr_));
    secureZero(configuredNextKr_, sizeof(configuredNextKr_));
}

void SecureProtocol::resetAuthentication() {
    authenticated_ = false;
    awaitingAuthResponse_ = false;
    pendingChallenge_ = 0u;
}

bool SecureProtocol::copyPrivateKey(uint8_t outKr[AE_Engine::KEY_SIZE]) const {
    if (outKr == nullptr) {
        return false;
    }
    if (!hasPrivateKey_) {
        std::memset(outKr, 0, AE_Engine::KEY_SIZE);
        return false;
    }
    std::memcpy(outKr, kr_, AE_Engine::KEY_SIZE);
    return true;
}

void SecureProtocol::setNextPrivateKey(const uint8_t kr[AE_Engine::KEY_SIZE]) {
    if (kr == nullptr) {
        hasConfiguredNextKr_ = false;
        secureZero(configuredNextKr_, sizeof(configuredNextKr_));
        return;
    }
    std::memcpy(configuredNextKr_, kr, AE_Engine::KEY_SIZE);
    hasConfiguredNextKr_ = true;
}

uint32_t SecureProtocol::nextNonceCounter() {
    ++nonceCounter_;
    return nonceCounter_;
}

const uint8_t* SecureProtocol::activeDataKey() const {
    return (usePrivateKeyForData_ && hasPrivateKey_) ? kr_ : k1_;
}

void SecureProtocol::generatePrivateKey(uint8_t outKr[AE_Engine::KEY_SIZE]) {
    ++keyGenCounter_;
    uint8_t nonce[AE_Engine::NONCE_SIZE];
    expandKeyGenNonce(keyGenCounter_ ^ nonceCounter_, nonce);

    uint8_t seed[AE_Engine::KEY_SIZE];
    for (size_t i = 0; i < AE_Engine::KEY_SIZE; ++i) {
        seed[i] = static_cast<uint8_t>(
            kTx_[i] ^ k1_[AE_Engine::KEY_SIZE - 1u - i] ^
            static_cast<uint8_t>((keyGenCounter_ + i * 29u) & 0xFFu));
    }

    uint8_t tag[AE_Engine::TAG_SIZE];
    engine_.encrypt(k1_,
                    nonce,
                    kTx_,
                    AE_Engine::KEY_SIZE,
                    seed,
                    AE_Engine::KEY_SIZE,
                    outKr,
                    tag);

    // Guarantee generated private key is never all-zero
    bool allZero = true;
    for (size_t i = 0; i < AE_Engine::KEY_SIZE; ++i) {
        if (outKr[i] != 0u) {
            allZero = false;
            break;
        }
    }
    if (allZero) {
        outKr[0] = static_cast<uint8_t>(tag[0] | 0x01u);
    }

    secureZero(nonce, sizeof(nonce));
    secureZero(seed, sizeof(seed));
    secureZero(tag, sizeof(tag));
}

void SecureProtocol::abortKeyExchangeTx() {
    txKeyExchangeExpectedStep_ = 0u;
    secureZero(pendingKr_, sizeof(pendingKr_));
}

void SecureProtocol::abortKeyExchangeRx() {
    rxKeyExchangeWaitingStep3_ = false;
    secureZero(pendingKr_, sizeof(pendingKr_));
}

bool SecureProtocol::sendAuthenticatedEmptyPacket(uint16_t authCode,
                                                  uint8_t step,
                                                  const uint8_t key[AE_Engine::KEY_SIZE]) {
    uint8_t packet[PACKET_SIZE];
    std::memset(packet, 0, sizeof(packet));

    const uint32_t counter = nextNonceCounter();
    buildHeader(packet, authCode, step, 0u, counter);

    uint8_t nonce[AE_Engine::NONCE_SIZE];
    expandNonce(counter, nonce);

    const bool encOk = engine_.encrypt(key,
                                       nonce,
                                       packet,
                                       HEADER_SIZE,
                                       nullptr,
                                       0u,
                                       nullptr,
                                       packet + TAG_OFFSET);
    secureZero(nonce, sizeof(nonce));
    if (!encOk) {
        return false;
    }

    return radio_.sendPacket(packet, PACKET_SIZE);
}

// =========================================================
// Protocol A: Authentication (0xAAAA)
// =========================================================

bool SecureProtocol::sendAuthRequest(uint32_t challenge) {
    authenticated_ = false;
    pendingChallenge_ = challenge;
    awaitingAuthResponse_ = false;

    uint8_t pt[4];
    storeLE32(pt, challenge);

    uint8_t packet[PACKET_SIZE];
    std::memset(packet, 0, sizeof(packet));

    const uint32_t counter = nextNonceCounter();
    buildHeader(packet, AUTH_CODE_AUTHENTICATION, 1u, 4u, counter);

    uint8_t nonce[AE_Engine::NONCE_SIZE];
    expandNonce(counter, nonce);

    const bool encOk = engine_.encrypt(k1_,
                                       nonce,
                                       packet,
                                       HEADER_SIZE,
                                       pt,
                                       sizeof(pt),
                                       packet + PAYLOAD_OFFSET,
                                       packet + TAG_OFFSET);
    secureZero(pt, sizeof(pt));
    secureZero(nonce, sizeof(nonce));

    if (!encOk) {
        return false;
    }

    if (!radio_.sendPacket(packet, PACKET_SIZE)) {
        return false;
    }

    awaitingAuthResponse_ = true;
    return true;
}

bool SecureProtocol::handleAuthResponse() {
    if (!awaitingAuthResponse_ || !radio_.hasPacket()) {
        return false;
    }

    uint8_t packet[PACKET_SIZE];
    std::memset(packet, 0, sizeof(packet));
    if (radio_.receivePacket(packet, sizeof(packet)) != PACKET_SIZE) {
        awaitingAuthResponse_ = false;
        return false;
    }

    const uint16_t authCode = loadBE16(packet);
    const uint8_t step = packet[2];
    const uint8_t payloadLen = packet[3];
    const uint32_t counter = loadLE32(packet + 4);

    if (authCode != AUTH_CODE_AUTHENTICATION ||
        step != 2u ||
        payloadLen != 4u ||
        !hasZeroPadding(packet, payloadLen)) {
        awaitingAuthResponse_ = false;
        return false;
    }

    uint8_t nonce[AE_Engine::NONCE_SIZE];
    expandNonce(counter, nonce);

    // Step 2 carries plaintext Challenge in payload[0..3]; AD = header (8B) + challenge (4B) = 12B
    const bool tagOk = engine_.decryptAndVerify(k1_,
                                                nonce,
                                                packet,
                                                HEADER_SIZE + 4u,
                                                nullptr,
                                                0u,
                                                packet + TAG_OFFSET,
                                                nullptr);
    secureZero(nonce, sizeof(nonce));

    if (!tagOk) {
        awaitingAuthResponse_ = false;
        return false;
    }

    const uint32_t receivedChallenge = loadLE32(packet + PAYLOAD_OFFSET);
    awaitingAuthResponse_ = false;

    if (receivedChallenge != pendingChallenge_) {
        return false;
    }

    authenticated_ = true;
    return true;
}

bool SecureProtocol::runAuthentication(uint32_t challenge,
                                       uint32_t maxPollAttempts,
                                       PollHook pollHook,
                                       void* hookContext) {
    if (maxPollAttempts == 0u) {
        maxPollAttempts = 1u;
    }
    if (!sendAuthRequest(challenge)) {
        return false;
    }

    for (uint32_t attempt = 0u; attempt < maxPollAttempts; ++attempt) {
        if (pollHook != nullptr) {
            pollHook(hookContext);
        }
        if (!radio_.hasPacket()) {
            continue;
        }
        if (handleAuthResponse()) {
            return true;
        }
        if (!awaitingAuthResponse_) {
            return false;
        }
    }

    awaitingAuthResponse_ = false;
    return false;
}

// =========================================================
// Protocol B: Encrypted Data Exchange (0xD5AB)
// =========================================================

bool SecureProtocol::serializeDataMessage(const DataMessage& msg,
                                          uint8_t outBuf[MAX_PAYLOAD_SIZE],
                                          size_t& outLen) {
    outLen = 0u;
    if (outBuf == nullptr) {
        return false;
    }
    if (msg.type != DataType::OCCUPANCY_EVENT && msg.type != DataType::AUDIO_CONFIG) {
        return false;
    }
    if (msg.extraLen > 7u) {
        return false;
    }

    std::memset(outBuf, 0, MAX_PAYLOAD_SIZE);
    outBuf[0] = static_cast<uint8_t>(msg.type);
    storeLE32(outBuf + 1u, msg.timestamp);
    storeLE32(outBuf + 5u, static_cast<uint32_t>(msg.value));
    if (msg.extraLen > 0u) {
        std::memcpy(outBuf + 9u, msg.extra, msg.extraLen);
    }

    outLen = 9u + static_cast<size_t>(msg.extraLen);
    return true;
}

bool SecureProtocol::deserializeDataMessage(const uint8_t* buf,
                                            size_t len,
                                            DataMessage& outMsg) {
    if (buf == nullptr || len < 9u || len > MAX_PAYLOAD_SIZE) {
        return false;
    }

    const uint8_t rawType = buf[0];
    if (rawType != static_cast<uint8_t>(DataType::OCCUPANCY_EVENT) &&
        rawType != static_cast<uint8_t>(DataType::AUDIO_CONFIG)) {
        return false;
    }

    outMsg.type = static_cast<DataType>(rawType);
    outMsg.timestamp = loadLE32(buf + 1u);
    outMsg.value = static_cast<int32_t>(loadLE32(buf + 5u));
    outMsg.extraLen = static_cast<uint8_t>(len - 9u);
    std::memset(outMsg.extra, 0, sizeof(outMsg.extra));
    if (outMsg.extraLen > 0u) {
        std::memcpy(outMsg.extra, buf + 9u, outMsg.extraLen);
    }

    return true;
}

bool SecureProtocol::sendEncryptedData(const DataMessage& msg) {
    awaitingDataAck_ = false;

    uint8_t pt[MAX_PAYLOAD_SIZE];
    size_t ptLen = 0u;
    if (!serializeDataMessage(msg, pt, ptLen)) {
        return false;
    }

    uint8_t packet[PACKET_SIZE];
    std::memset(packet, 0, sizeof(packet));

    const uint32_t counter = nextNonceCounter();
    buildHeader(packet,
                AUTH_CODE_ENCRYPTED_DATA,
                1u,
                static_cast<uint8_t>(ptLen),
                counter);

    uint8_t nonce[AE_Engine::NONCE_SIZE];
    expandNonce(counter, nonce);

    const bool encOk = engine_.encrypt(activeDataKey(),
                                       nonce,
                                       packet,
                                       HEADER_SIZE,
                                       pt,
                                       ptLen,
                                       packet + PAYLOAD_OFFSET,
                                       packet + TAG_OFFSET);
    secureZero(pt, sizeof(pt));
    secureZero(nonce, sizeof(nonce));

    if (!encOk) {
        return false;
    }

    if (!radio_.sendPacket(packet, PACKET_SIZE)) {
        return false;
    }

    awaitingDataAck_ = true;
    return true;
}

bool SecureProtocol::handleDataAck() {
    if (!awaitingDataAck_ || !radio_.hasPacket()) {
        return false;
    }

    uint8_t packet[PACKET_SIZE];
    std::memset(packet, 0, sizeof(packet));
    if (radio_.receivePacket(packet, sizeof(packet)) != PACKET_SIZE) {
        awaitingDataAck_ = false;
        return false;
    }

    const uint16_t authCode = loadBE16(packet);
    const uint8_t step = packet[2];
    const uint8_t payloadLen = packet[3];
    const uint32_t counter = loadLE32(packet + 4);

    if (authCode != AUTH_CODE_ENCRYPTED_DATA ||
        step != 2u ||
        payloadLen != 0u ||
        !hasZeroPadding(packet, payloadLen)) {
        awaitingDataAck_ = false;
        return false;
    }

    uint8_t nonce[AE_Engine::NONCE_SIZE];
    expandNonce(counter, nonce);

    const bool ackOk = engine_.decryptAndVerify(activeDataKey(),
                                                nonce,
                                                packet,
                                                HEADER_SIZE,
                                                nullptr,
                                                0u,
                                                packet + TAG_OFFSET,
                                                nullptr);
    secureZero(nonce, sizeof(nonce));
    awaitingDataAck_ = false;
    return ackOk;
}

bool SecureProtocol::sendDataWithAck(const DataMessage& msg,
                                     uint32_t maxPollAttempts,
                                     PollHook pollHook,
                                     void* hookContext) {
    if (maxPollAttempts == 0u) {
        maxPollAttempts = 1u;
    }
    if (!sendEncryptedData(msg)) {
        return false;
    }

    for (uint32_t attempt = 0u; attempt < maxPollAttempts; ++attempt) {
        if (pollHook != nullptr) {
            pollHook(hookContext);
        }
        if (!radio_.hasPacket()) {
            continue;
        }
        if (handleDataAck()) {
            return true;
        }
        if (!awaitingDataAck_) {
            return false;
        }
    }

    awaitingDataAck_ = false;
    return false;
}

// =========================================================
// Protocol C: Private Key Exchange (0xBDEF)
// =========================================================

bool SecureProtocol::sendKeyExchangeRequest() {
    abortKeyExchangeTx();
    hasPrivateKey_ = false;
    secureZero(kr_, sizeof(kr_));

    if (!sendAuthenticatedEmptyPacket(AUTH_CODE_KEY_EXCHANGE, 1u, k1_)) {
        return false;
    }

    txKeyExchangeExpectedStep_ = 2u;
    return true;
}

bool SecureProtocol::handleKeyExchangeResponse() {
    if (txKeyExchangeExpectedStep_ == 0u || !radio_.hasPacket()) {
        return false;
    }

    uint8_t packet[PACKET_SIZE];
    std::memset(packet, 0, sizeof(packet));
    if (radio_.receivePacket(packet, sizeof(packet)) != PACKET_SIZE) {
        abortKeyExchangeTx();
        return false;
    }

    const uint16_t authCode = loadBE16(packet);
    const uint8_t step = packet[2];
    const uint8_t payloadLen = packet[3];
    const uint32_t counter = loadLE32(packet + 4);

    if (authCode != AUTH_CODE_KEY_EXCHANGE || !hasZeroPadding(packet, payloadLen)) {
        abortKeyExchangeTx();
        return false;
    }

    if (txKeyExchangeExpectedStep_ == 2u) {
        if (step != 2u || payloadLen != AE_Engine::KEY_SIZE) {
            abortKeyExchangeTx();
            return false;
        }

        uint8_t rxNonce[AE_Engine::NONCE_SIZE];
        expandNonce(counter, rxNonce);

        // Decrypt Kr = DAE(C, KTx)
        const bool decOk = engine_.decryptAndVerify(kTx_,
                                                    rxNonce,
                                                    packet,
                                                    HEADER_SIZE,
                                                    packet + PAYLOAD_OFFSET,
                                                    AE_Engine::KEY_SIZE,
                                                    packet + TAG_OFFSET,
                                                    pendingKr_);
        secureZero(rxNonce, sizeof(rxNonce));

        if (!decOk) {
            abortKeyExchangeTx();
            return false;
        }

        // Re-encrypt Ct = EAE(Kr, K1) and transmit step 3
        uint8_t step3Packet[PACKET_SIZE];
        std::memset(step3Packet, 0, sizeof(step3Packet));

        const uint32_t txCounter = nextNonceCounter();
        buildHeader(step3Packet,
                    AUTH_CODE_KEY_EXCHANGE,
                    3u,
                    static_cast<uint8_t>(AE_Engine::KEY_SIZE),
                    txCounter);

        uint8_t txNonce[AE_Engine::NONCE_SIZE];
        expandNonce(txCounter, txNonce);

        const bool encOk = engine_.encrypt(k1_,
                                           txNonce,
                                           step3Packet,
                                           HEADER_SIZE,
                                           pendingKr_,
                                           AE_Engine::KEY_SIZE,
                                           step3Packet + PAYLOAD_OFFSET,
                                           step3Packet + TAG_OFFSET);
        secureZero(txNonce, sizeof(txNonce));

        if (!encOk || !radio_.sendPacket(step3Packet, PACKET_SIZE)) {
            abortKeyExchangeTx();
            return false;
        }

        txKeyExchangeExpectedStep_ = 4u;
        return true;
    }

    if (txKeyExchangeExpectedStep_ == 4u) {
        if (step != 4u || payloadLen != 0u) {
            abortKeyExchangeTx();
            return false;
        }

        uint8_t rxNonce[AE_Engine::NONCE_SIZE];
        expandNonce(counter, rxNonce);

        const bool ackOk = engine_.decryptAndVerify(k1_,
                                                    rxNonce,
                                                    packet,
                                                    HEADER_SIZE,
                                                    nullptr,
                                                    0u,
                                                    packet + TAG_OFFSET,
                                                    nullptr);
        secureZero(rxNonce, sizeof(rxNonce));

        if (!ackOk) {
            abortKeyExchangeTx();
            return false;
        }

        std::memcpy(kr_, pendingKr_, AE_Engine::KEY_SIZE);
        hasPrivateKey_ = true;
        abortKeyExchangeTx();
        return true;
    }

    abortKeyExchangeTx();
    return false;
}

bool SecureProtocol::runKeyExchange(uint32_t maxPollAttempts,
                                    PollHook pollHook,
                                    void* hookContext) {
    if (maxPollAttempts == 0u) {
        maxPollAttempts = 1u;
    }
    if (!sendKeyExchangeRequest()) {
        return false;
    }

    // Wait for step 2 from RX and automatically reply with step 3
    bool step2Completed = false;
    for (uint32_t attempt = 0u; attempt < maxPollAttempts; ++attempt) {
        if (pollHook != nullptr) {
            pollHook(hookContext);
        }
        if (!radio_.hasPacket()) {
            continue;
        }
        if (handleKeyExchangeResponse() && txKeyExchangeExpectedStep_ == 4u) {
            step2Completed = true;
            break;
        }
        if (txKeyExchangeExpectedStep_ == 0u) {
            return false;
        }
    }

    if (!step2Completed) {
        abortKeyExchangeTx();
        return false;
    }

    // Wait for step 4 authenticated ACK from RX
    for (uint32_t attempt = 0u; attempt < maxPollAttempts; ++attempt) {
        if (pollHook != nullptr) {
            pollHook(hookContext);
        }
        if (!radio_.hasPacket()) {
            continue;
        }
        if (handleKeyExchangeResponse() && hasPrivateKey_ && txKeyExchangeExpectedStep_ == 0u) {
            return true;
        }
        if (txKeyExchangeExpectedStep_ == 0u) {
            return false;
        }
    }

    abortKeyExchangeTx();
    return false;
}

// =========================================================
// Receiver Non-Blocking Poll Handler
// =========================================================

bool SecureProtocol::pollReceiver(DataMessage* outMsg, bool* outHasData) {
    if (outHasData != nullptr) {
        *outHasData = false;
    }
    if (!radio_.hasPacket()) {
        return false;
    }

    uint8_t packet[PACKET_SIZE];
    std::memset(packet, 0, sizeof(packet));
    if (radio_.receivePacket(packet, sizeof(packet)) != PACKET_SIZE) {
        return false;
    }

    const uint16_t authCode = loadBE16(packet);
    const uint8_t step = packet[2];
    const uint8_t payloadLen = packet[3];
    const uint32_t counter = loadLE32(packet + 4);

    if (payloadLen > MAX_PAYLOAD_SIZE || !hasZeroPadding(packet, payloadLen)) {
        if (authCode == AUTH_CODE_KEY_EXCHANGE && step == 3u) {
            abortKeyExchangeRx();
        }
        return false;
    }

    uint8_t inNonce[AE_Engine::NONCE_SIZE];
    expandNonce(counter, inNonce);

    // ----- Protocol A: Authentication (0xAAAA) -----
    if (authCode == AUTH_CODE_AUTHENTICATION) {
        if (step != 1u || payloadLen != 4u) {
            secureZero(inNonce, sizeof(inNonce));
            return false;
        }

        uint8_t challengeBytes[4];
        const bool decOk = engine_.decryptAndVerify(k1_,
                                                    inNonce,
                                                    packet,
                                                    HEADER_SIZE,
                                                    packet + PAYLOAD_OFFSET,
                                                    4u,
                                                    packet + TAG_OFFSET,
                                                    challengeBytes);
        secureZero(inNonce, sizeof(inNonce));
        if (!decOk) {
            return false;
        }

        authenticated_ = true;

        // Reply with step 2: plaintext Challenge in payload, AE tag over (header || challenge)
        uint8_t reply[PACKET_SIZE];
        std::memset(reply, 0, sizeof(reply));

        const uint32_t replyCounter = nextNonceCounter();
        buildHeader(reply, AUTH_CODE_AUTHENTICATION, 2u, 4u, replyCounter);
        std::memcpy(reply + PAYLOAD_OFFSET, challengeBytes, 4u);
        secureZero(challengeBytes, sizeof(challengeBytes));

        uint8_t outNonce[AE_Engine::NONCE_SIZE];
        expandNonce(replyCounter, outNonce);

        const bool tagOk = engine_.encrypt(k1_,
                                           outNonce,
                                           reply,
                                           HEADER_SIZE + 4u,
                                           nullptr,
                                           0u,
                                           nullptr,
                                           reply + TAG_OFFSET);
        secureZero(outNonce, sizeof(outNonce));
        if (!tagOk) {
            return false;
        }

        return radio_.sendPacket(reply, PACKET_SIZE);
    }

    // ----- Protocol B: Encrypted Data Exchange (0xD5AB) -----
    if (authCode == AUTH_CODE_ENCRYPTED_DATA) {
        if (step != 1u || payloadLen < 9u) {
            secureZero(inNonce, sizeof(inNonce));
            return false;
        }

        const uint8_t* dataKey = activeDataKey();
        uint8_t pt[MAX_PAYLOAD_SIZE];
        std::memset(pt, 0, sizeof(pt));

        const bool decOk = engine_.decryptAndVerify(dataKey,
                                                    inNonce,
                                                    packet,
                                                    HEADER_SIZE,
                                                    packet + PAYLOAD_OFFSET,
                                                    payloadLen,
                                                    packet + TAG_OFFSET,
                                                    pt);
        secureZero(inNonce, sizeof(inNonce));
        if (!decOk) {
            return false;
        }

        DataMessage decoded;
        const bool parseOk = deserializeDataMessage(pt, payloadLen, decoded);
        secureZero(pt, sizeof(pt));
        if (!parseOk) {
            return false;
        }

        if (outMsg != nullptr) {
            *outMsg = decoded;
        }
        if (outHasData != nullptr) {
            *outHasData = true;
        }

        return sendAuthenticatedEmptyPacket(AUTH_CODE_ENCRYPTED_DATA, 2u, dataKey);
    }

    // ----- Protocol C: Private Key Exchange (0xBDEF) -----
    if (authCode == AUTH_CODE_KEY_EXCHANGE) {
        if (step == 1u) {
            if (payloadLen != 0u) {
                secureZero(inNonce, sizeof(inNonce));
                return false;
            }

            const bool reqOk = engine_.decryptAndVerify(k1_,
                                                        inNonce,
                                                        packet,
                                                        HEADER_SIZE,
                                                        nullptr,
                                                        0u,
                                                        packet + TAG_OFFSET,
                                                        nullptr);
            secureZero(inNonce, sizeof(inNonce));
            if (!reqOk) {
                return false;
            }

            abortKeyExchangeRx();
            hasPrivateKey_ = false;
            secureZero(kr_, sizeof(kr_));

            if (hasConfiguredNextKr_) {
                std::memcpy(pendingKr_, configuredNextKr_, AE_Engine::KEY_SIZE);
                hasConfiguredNextKr_ = false;
                secureZero(configuredNextKr_, sizeof(configuredNextKr_));
            } else {
                generatePrivateKey(pendingKr_);
            }

            // Reply with step 2: C = EAE(Kr, KTx) + tag
            uint8_t reply[PACKET_SIZE];
            std::memset(reply, 0, sizeof(reply));

            const uint32_t replyCounter = nextNonceCounter();
            buildHeader(reply,
                        AUTH_CODE_KEY_EXCHANGE,
                        2u,
                        static_cast<uint8_t>(AE_Engine::KEY_SIZE),
                        replyCounter);

            uint8_t outNonce[AE_Engine::NONCE_SIZE];
            expandNonce(replyCounter, outNonce);

            const bool encOk = engine_.encrypt(kTx_,
                                               outNonce,
                                               reply,
                                               HEADER_SIZE,
                                               pendingKr_,
                                               AE_Engine::KEY_SIZE,
                                               reply + PAYLOAD_OFFSET,
                                               reply + TAG_OFFSET);
            secureZero(outNonce, sizeof(outNonce));

            if (!encOk || !radio_.sendPacket(reply, PACKET_SIZE)) {
                abortKeyExchangeRx();
                return false;
            }

            rxKeyExchangeWaitingStep3_ = true;
            return true;
        }

        if (step == 3u) {
            if (!rxKeyExchangeWaitingStep3_ || payloadLen != AE_Engine::KEY_SIZE) {
                secureZero(inNonce, sizeof(inNonce));
                abortKeyExchangeRx();
                return false;
            }

            uint8_t verifiedKr[AE_Engine::KEY_SIZE];
            const bool decOk = engine_.decryptAndVerify(k1_,
                                                        inNonce,
                                                        packet,
                                                        HEADER_SIZE,
                                                        packet + PAYLOAD_OFFSET,
                                                        AE_Engine::KEY_SIZE,
                                                        packet + TAG_OFFSET,
                                                        verifiedKr);
            secureZero(inNonce, sizeof(inNonce));

            if (!decOk) {
                secureZero(verifiedKr, sizeof(verifiedKr));
                abortKeyExchangeRx();
                return false;
            }

            const bool match = constantTimeEqual(verifiedKr,
                                                 pendingKr_,
                                                 AE_Engine::KEY_SIZE);
            secureZero(verifiedKr, sizeof(verifiedKr));

            if (!match) {
                abortKeyExchangeRx();
                return false;
            }

            std::memcpy(kr_, pendingKr_, AE_Engine::KEY_SIZE);
            hasPrivateKey_ = true;
            abortKeyExchangeRx();

            return sendAuthenticatedEmptyPacket(AUTH_CODE_KEY_EXCHANGE, 4u, k1_);
        }

        secureZero(inNonce, sizeof(inNonce));
        abortKeyExchangeRx();
        return false;
    }

    secureZero(inNonce, sizeof(inNonce));
    return false;
}

// =========================================================
// Low-level Framing & Byte Utilities
// =========================================================

void SecureProtocol::buildHeader(uint8_t header[HEADER_SIZE],
                                 uint16_t authCode,
                                 uint8_t step,
                                 uint8_t payloadLen,
                                 uint32_t counter) {
    storeBE16(header, authCode);
    header[2] = step;
    header[3] = payloadLen;
    storeLE32(header + 4u, counter);
}

void SecureProtocol::expandNonce(uint32_t counter,
                                 uint8_t nonce[AE_Engine::NONCE_SIZE]) {
    std::memcpy(nonce, kPacketNoncePrefix, 8u);
    storeLE32(nonce + 8u, counter);
}

void SecureProtocol::expandKeyGenNonce(uint32_t counter,
                                       uint8_t nonce[AE_Engine::NONCE_SIZE]) {
    std::memcpy(nonce, kKeyGenNoncePrefix, 8u);
    storeLE32(nonce + 8u, counter);
}

bool SecureProtocol::hasZeroPadding(const uint8_t packet[PACKET_SIZE],
                                    uint8_t payloadLen) {
    if (payloadLen > MAX_PAYLOAD_SIZE) {
        return false;
    }
    uint8_t acc = 0u;
    for (size_t i = PAYLOAD_OFFSET + payloadLen; i < TAG_OFFSET; ++i) {
        acc = static_cast<uint8_t>(acc | packet[i]);
    }
    return acc == 0u;
}

uint16_t SecureProtocol::loadBE16(const uint8_t bytes[2]) {
    return static_cast<uint16_t>(
        (static_cast<uint16_t>(bytes[0]) << 8) |
         static_cast<uint16_t>(bytes[1]));
}

void SecureProtocol::storeBE16(uint8_t bytes[2], uint16_t value) {
    bytes[0] = static_cast<uint8_t>((value >> 8) & 0xFFu);
    bytes[1] = static_cast<uint8_t>(value & 0xFFu);
}

uint32_t SecureProtocol::loadLE32(const uint8_t bytes[4]) {
    return static_cast<uint32_t>(bytes[0]) |
           (static_cast<uint32_t>(bytes[1]) << 8) |
           (static_cast<uint32_t>(bytes[2]) << 16) |
           (static_cast<uint32_t>(bytes[3]) << 24);
}

void SecureProtocol::storeLE32(uint8_t bytes[4], uint32_t value) {
    bytes[0] = static_cast<uint8_t>(value & 0xFFu);
    bytes[1] = static_cast<uint8_t>((value >> 8) & 0xFFu);
    bytes[2] = static_cast<uint8_t>((value >> 16) & 0xFFu);
    bytes[3] = static_cast<uint8_t>((value >> 24) & 0xFFu);
}

bool SecureProtocol::constantTimeEqual(const uint8_t* a,
                                       const uint8_t* b,
                                       size_t len) {
    volatile uint8_t diff = 0u;
    for (size_t i = 0; i < len; ++i) {
        diff = static_cast<uint8_t>(diff | (a[i] ^ b[i]));
    }
    return diff == 0u;
}

void SecureProtocol::secureZero(void* ptr, size_t len) {
    if (ptr == nullptr || len == 0u) {
        return;
    }
    std::memset(ptr, 0, len);
    volatile uint8_t* vptr = static_cast<volatile uint8_t*>(ptr);
    for (size_t i = 0; i < len; ++i) {
        vptr[i] = 0u;
    }
}
