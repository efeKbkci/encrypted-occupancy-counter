#ifndef SECURE_PROTOCOL_H
#define SECURE_PROTOCOL_H

#include "IRadioLink.h"
#include "../Crypto/AE_Engine.h"

#include <cstddef>
#include <cstdint>

enum class DataType : uint8_t {
    OCCUPANCY_EVENT = 1,
    AUDIO_CONFIG    = 2
};

struct DataMessage {
    DataType type;
    uint32_t timestamp;
    int32_t value;
    uint8_t extra[7];
    uint8_t extraLen;
};

class SecureProtocol {
public:
    // 16-bit Authorization Codes from project specification
    static constexpr uint16_t AUTH_CODE_AUTHENTICATION = 0xAAAAu; // 1010101010101010
    static constexpr uint16_t AUTH_CODE_ENCRYPTED_DATA = 0xD5ABu; // 1101010110101011
    static constexpr uint16_t AUTH_CODE_KEY_EXCHANGE   = 0xBDEFu; // 1011110111101111

    // Fixed 32-byte wire frame constants
    static constexpr size_t PACKET_SIZE      = IRadioLink::PACKET_SIZE;
    static constexpr size_t HEADER_SIZE      = 8u;
    static constexpr size_t MAX_PAYLOAD_SIZE = 16u;
    static constexpr size_t TAG_SIZE         = AE_Engine::TAG_SIZE;
    static constexpr size_t PAYLOAD_OFFSET   = HEADER_SIZE;
    static constexpr size_t TAG_OFFSET       = HEADER_SIZE + MAX_PAYLOAD_SIZE;

    static constexpr uint32_t DEFAULT_MAX_POLL_ATTEMPTS = 1000u;

    using PollHook = void (*)(void* context);

    SecureProtocol(IRadioLink& radio,
                   const uint8_t k1[AE_Engine::KEY_SIZE],
                   const uint8_t kTx[AE_Engine::KEY_SIZE]);
    ~SecureProtocol();

    bool isAuthenticated() const { return authenticated_; }
    void resetAuthentication();

    bool hasPrivateKey() const { return hasPrivateKey_; }
    const uint8_t* getPrivateKey() const { return kr_; }
    bool copyPrivateKey(uint8_t outKr[AE_Engine::KEY_SIZE]) const;
    void setNextPrivateKey(const uint8_t kr[AE_Engine::KEY_SIZE]);

    void setUsePrivateKeyForData(bool enable) { usePrivateKeyForData_ = enable; }
    bool usesPrivateKeyForData() const { return usePrivateKeyForData_ && hasPrivateKey_; }

    uint32_t getNonceCounter() const { return nonceCounter_; }

    // Protocol A: Authentication (0xAAAA)
    bool sendAuthRequest(uint32_t challenge);
    bool handleAuthResponse();
    bool runAuthentication(uint32_t challenge,
                           uint32_t maxPollAttempts = DEFAULT_MAX_POLL_ATTEMPTS,
                           PollHook pollHook = nullptr,
                           void* hookContext = nullptr);

    // Protocol B: Encrypted Data Exchange (0xD5AB)
    bool sendEncryptedData(const DataMessage& msg);
    bool handleDataAck();
    bool sendDataWithAck(const DataMessage& msg,
                         uint32_t maxPollAttempts = DEFAULT_MAX_POLL_ATTEMPTS,
                         PollHook pollHook = nullptr,
                         void* hookContext = nullptr);

    // Protocol C: Private Key Exchange (0xBDEF)
    bool sendKeyExchangeRequest();
    bool handleKeyExchangeResponse();
    bool isKeyExchangePending() const { return txKeyExchangeExpectedStep_ != 0u; }
    bool runKeyExchange(uint32_t maxPollAttempts = DEFAULT_MAX_POLL_ATTEMPTS,
                        PollHook pollHook = nullptr,
                        void* hookContext = nullptr);

    // Non-blocking Receiver poll handler for Protocols A, B, and C
    bool pollReceiver(DataMessage* outMsg = nullptr, bool* outHasData = nullptr);

    // DataMessage wire serialization helpers (<= 16 bytes)
    static bool serializeDataMessage(const DataMessage& msg,
                                     uint8_t outBuf[MAX_PAYLOAD_SIZE],
                                     size_t& outLen);
    static bool deserializeDataMessage(const uint8_t* buf,
                                       size_t len,
                                       DataMessage& outMsg);

private:
    static_assert(PACKET_SIZE == 32u, "Wire packet size must be 32 bytes");
    static_assert(HEADER_SIZE + MAX_PAYLOAD_SIZE + TAG_SIZE == PACKET_SIZE,
                  "Header, payload, and tag must sum to 32 bytes");

    IRadioLink& radio_;
    AE_Engine engine_;

    uint8_t k1_[AE_Engine::KEY_SIZE];
    uint8_t kTx_[AE_Engine::KEY_SIZE];
    uint8_t kr_[AE_Engine::KEY_SIZE];
    uint8_t pendingKr_[AE_Engine::KEY_SIZE];
    uint8_t configuredNextKr_[AE_Engine::KEY_SIZE];

    bool authenticated_;
    bool hasPrivateKey_;
    bool hasConfiguredNextKr_;
    bool usePrivateKeyForData_;

    uint32_t nonceCounter_;
    uint32_t keyGenCounter_;

    // Pending TX handshake state
    bool awaitingAuthResponse_;
    uint32_t pendingChallenge_;
    bool awaitingDataAck_;
    uint8_t txKeyExchangeExpectedStep_;

    // Pending RX key-exchange state
    bool rxKeyExchangeWaitingStep3_;

    uint32_t nextNonceCounter();
    const uint8_t* activeDataKey() const;
    void generatePrivateKey(uint8_t outKr[AE_Engine::KEY_SIZE]);
    void abortKeyExchangeTx();
    void abortKeyExchangeRx();

    bool sendAuthenticatedEmptyPacket(uint16_t authCode,
                                      uint8_t step,
                                      const uint8_t key[AE_Engine::KEY_SIZE]);

    static void buildHeader(uint8_t header[HEADER_SIZE],
                            uint16_t authCode,
                            uint8_t step,
                            uint8_t payloadLen,
                            uint32_t counter);
    static void expandNonce(uint32_t counter, uint8_t nonce[AE_Engine::NONCE_SIZE]);
    static void expandKeyGenNonce(uint32_t counter, uint8_t nonce[AE_Engine::NONCE_SIZE]);
    static bool hasZeroPadding(const uint8_t packet[PACKET_SIZE], uint8_t payloadLen);

    static uint16_t loadBE16(const uint8_t bytes[2]);
    static void storeBE16(uint8_t bytes[2], uint16_t value);
    static uint32_t loadLE32(const uint8_t bytes[4]);
    static void storeLE32(uint8_t bytes[4], uint32_t value);
    static bool constantTimeEqual(const uint8_t* a, const uint8_t* b, size_t len);
    static void secureZero(void* ptr, size_t len);
};

#endif // SECURE_PROTOCOL_H
