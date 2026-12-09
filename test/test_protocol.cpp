// Standalone desktop unit tests for SecureProtocol (Protocols A, B, and C)
// Compile: g++ -std=c++14 -Wall -Wextra lib/Crypto/AE_Engine.cpp lib/Comms/SecureProtocol.cpp test/test_protocol.cpp -o test_protocol

#include "../lib/Comms/IRadioLink.h"
#include "../lib/Comms/SecureProtocol.h"
#include "../lib/Crypto/AE_Engine.h"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <iostream>

namespace {

using PacketBuffer = std::array<uint8_t, IRadioLink::PACKET_SIZE>;

class MockRadioLink : public IRadioLink {
public:
    MockRadioLink()
        : peer_(nullptr),
          dropNext_(false),
          corruptNext_(false),
          corruptByteIdx_(0u),
          corruptBitMask_(0u),
          sentCount_(0u) {
        lastSent_.fill(0u);
    }

    void connectPeer(MockRadioLink* peer) {
        peer_ = peer;
    }

    void dropNextOutgoing() {
        dropNext_ = true;
    }

    void flipBitNextOutgoing(size_t byteIndex, uint8_t bitMask) {
        corruptNext_ = true;
        corruptByteIdx_ = byteIndex;
        corruptBitMask_ = bitMask;
    }

    void clearQueue() {
        rxQueue_.clear();
    }

    size_t sentCount() const {
        return sentCount_;
    }

    const PacketBuffer& lastSentPacket() const {
        return lastSent_;
    }

    bool sendPacket(const uint8_t* data, size_t len) override {
        if (peer_ == nullptr || data == nullptr || len == 0u || len > PACKET_SIZE) {
            return false;
        }

        PacketBuffer frame;
        frame.fill(0u);
        std::memcpy(frame.data(), data, len);

        if (corruptNext_) {
            corruptNext_ = false;
            if (corruptByteIdx_ < PACKET_SIZE) {
                frame[corruptByteIdx_] ^= corruptBitMask_;
            }
        }

        lastSent_ = frame;
        ++sentCount_;

        if (dropNext_) {
            dropNext_ = false;
            return true; // Simulated over-the-air packet loss
        }

        peer_->rxQueue_.push_back(frame);
        return true;
    }

    bool hasPacket() override {
        return !rxQueue_.empty();
    }

    size_t receivePacket(uint8_t* buffer, size_t maxLen) override {
        if (buffer == nullptr || maxLen == 0u || rxQueue_.empty()) {
            return 0u;
        }

        const PacketBuffer front = rxQueue_.front();
        rxQueue_.pop_front();

        const size_t copyLen = (maxLen < PACKET_SIZE) ? maxLen : PACKET_SIZE;
        std::memcpy(buffer, front.data(), copyLen);
        return copyLen;
    }

private:
    MockRadioLink* peer_;
    std::deque<PacketBuffer> rxQueue_;
    bool dropNext_;
    bool corruptNext_;
    size_t corruptByteIdx_;
    uint8_t corruptBitMask_;
    size_t sentCount_;
    PacketBuffer lastSent_;
};

struct MockRadioPair {
    MockRadioLink txRadio;
    MockRadioLink rxRadio;

    MockRadioPair() {
        txRadio.connectPeer(&rxRadio);
        rxRadio.connectPeer(&txRadio);
    }
};

struct RxPollContext {
    SecureProtocol* rx;
    DataMessage lastData;
    bool gotData;
};

void pumpReceiverHook(void* ctx) {
    RxPollContext* rxCtx = static_cast<RxPollContext*>(ctx);
    if (rxCtx != nullptr && rxCtx->rx != nullptr) {
        bool hasData = false;
        DataMessage msg{};
        rxCtx->rx->pollReceiver(&msg, &hasData);
        if (hasData) {
            rxCtx->lastData = msg;
            rxCtx->gotData = true;
        }
    }
}

bool isAllZero(const uint8_t* buf, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        if (buf[i] != 0u) {
            return false;
        }
    }
    return true;
}

const uint8_t kSharedK1[AE_Engine::KEY_SIZE] = {
    0x10, 0x21, 0x32, 0x43, 0x54, 0x65, 0x76, 0x87,
    0x98, 0xA9, 0xBA, 0xCB, 0xDC, 0xED, 0xFE, 0x0F
};

const uint8_t kSharedKTx[AE_Engine::KEY_SIZE] = {
    0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0xF6, 0x07, 0x18,
    0x29, 0x3A, 0x4B, 0x5C, 0x6D, 0x7E, 0x8F, 0x90
};

// 1. Wire Packet Layout & Monotonic Nonce Verification
bool testWirePacketLayoutAndNonces() {
    MockRadioPair link;
    SecureProtocol tx(link.txRadio, kSharedK1, kSharedKTx);

    if (!tx.sendAuthRequest(0xCAFEBABEu)) {
        return false;
    }

    const PacketBuffer pkt1 = link.txRadio.lastSentPacket();
    // Bytes 0..1: Big-endian AUTH_CODE_AUTHENTICATION (0xAAAA)
    if (pkt1[0] != 0xAAu || pkt1[1] != 0xAAu) {
        return false;
    }
    // Byte 2: step = 1, Byte 3: payloadLen = 4
    if (pkt1[2] != 1u || pkt1[3] != 4u) {
        return false;
    }
    // Bytes 4..7: little-endian nonceCounter = 1
    if (pkt1[4] != 1u || pkt1[5] != 0u || pkt1[6] != 0u || pkt1[7] != 0u) {
        return false;
    }
    // Unused payload bytes 12..23 must be zero-padded
    if (!isAllZero(pkt1.data() + 12u, 12u)) {
        return false;
    }

    // Sending identical challenge again must increment nonceCounter and change ciphertext + tag
    link.rxRadio.clearQueue();
    if (!tx.sendAuthRequest(0xCAFEBABEu)) {
        return false;
    }
    const PacketBuffer pkt2 = link.txRadio.lastSentPacket();
    if (pkt2[4] != 2u || pkt2[5] != 0u || pkt2[6] != 0u || pkt2[7] != 0u) {
        return false;
    }
    if (std::memcmp(pkt1.data() + 8u, pkt2.data() + 8u, 4u) == 0) {
        return false;
    }
    if (std::memcmp(pkt1.data() + 24u, pkt2.data() + 24u, 8u) == 0) {
        return false;
    }

    return true;
}

// 2. Protocol A (0xAAAA): Successful TX <-> RX Authentication
bool testProtocolAAuthSuccess() {
    MockRadioPair link;
    SecureProtocol tx(link.txRadio, kSharedK1, kSharedKTx);
    SecureProtocol rx(link.rxRadio, kSharedK1, kSharedKTx);

    if (tx.isAuthenticated() || rx.isAuthenticated()) {
        return false;
    }

    // Step-by-step non-blocking verification
    const uint32_t challenge1 = 0x89ABCDEFu;
    if (!tx.sendAuthRequest(challenge1)) {
        return false;
    }

    bool hasData = true;
    if (!rx.pollReceiver(nullptr, &hasData) || hasData) {
        return false;
    }
    if (!rx.isAuthenticated()) {
        return false;
    }

    // Verify RX step=2 packet carries 0xAAAA, step=2, payloadLen=4, and plaintext challenge
    const PacketBuffer step2Pkt = link.rxRadio.lastSentPacket();
    if (step2Pkt[0] != 0xAAu || step2Pkt[1] != 0xAAu ||
        step2Pkt[2] != 2u || step2Pkt[3] != 4u) {
        return false;
    }
    const uint32_t wireChallenge =
        static_cast<uint32_t>(step2Pkt[8]) |
        (static_cast<uint32_t>(step2Pkt[9]) << 8) |
        (static_cast<uint32_t>(step2Pkt[10]) << 16) |
        (static_cast<uint32_t>(step2Pkt[11]) << 24);
    if (wireChallenge != challenge1) {
        return false;
    }

    if (!tx.handleAuthResponse() || !tx.isAuthenticated()) {
        return false;
    }

    // Also test helper runAuthentication()
    tx.resetAuthentication();
    rx.resetAuthentication();
    RxPollContext ctx{&rx, DataMessage{}, false};
    if (!tx.runAuthentication(0x13572468u, 5u, pumpReceiverHook, &ctx)) {
        return false;
    }
    if (!tx.isAuthenticated() || !rx.isAuthenticated()) {
        return false;
    }

    return true;
}

// 3. Protocol A (0xAAAA) Failure: Tampered ciphertext/tag or mismatched K1 rejected
bool testProtocolAAuthFailure() {
    // Case A: Mismatched K1
    {
        uint8_t wrongK1[AE_Engine::KEY_SIZE];
        std::memcpy(wrongK1, kSharedK1, sizeof(wrongK1));
        wrongK1[3] ^= 0x01u;

        MockRadioPair link;
        SecureProtocol tx(link.txRadio, wrongK1, kSharedKTx);
        SecureProtocol rx(link.rxRadio, kSharedK1, kSharedKTx);

        RxPollContext ctx{&rx, DataMessage{}, false};
        if (tx.runAuthentication(0xDEADBEEFu, 5u, pumpReceiverHook, &ctx)) {
            return false;
        }
        if (tx.isAuthenticated() || rx.isAuthenticated()) {
            return false;
        }
    }

    // Case B: Flip 1 bit in every byte (0..31) of step=1 request
    for (size_t byteIdx = 0; byteIdx < IRadioLink::PACKET_SIZE; ++byteIdx) {
        MockRadioPair link;
        SecureProtocol tx(link.txRadio, kSharedK1, kSharedKTx);
        SecureProtocol rx(link.rxRadio, kSharedK1, kSharedKTx);

        link.txRadio.flipBitNextOutgoing(byteIdx, 0x01u);
        if (!tx.sendAuthRequest(0x44332211u)) {
            return false;
        }
        if (rx.pollReceiver()) {
            return false;
        }
        if (rx.isAuthenticated() || link.txRadio.hasPacket()) {
            return false;
        }
    }

    // Case C: Tampered challenge or tag in step=2 response from RX -> TX
    const size_t step2TamperBytes[] = {0u, 2u, 4u, 8u, 11u, 15u, 24u, 31u};
    for (size_t i = 0; i < sizeof(step2TamperBytes) / sizeof(step2TamperBytes[0]); ++i) {
        MockRadioPair link;
        SecureProtocol tx(link.txRadio, kSharedK1, kSharedKTx);
        SecureProtocol rx(link.rxRadio, kSharedK1, kSharedKTx);

        if (!tx.sendAuthRequest(0x99887766u)) {
            return false;
        }
        link.rxRadio.flipBitNextOutgoing(step2TamperBytes[i], 0x80u);
        if (!rx.pollReceiver()) {
            return false;
        }
        if (tx.handleAuthResponse() || tx.isAuthenticated()) {
            return false;
        }
    }

    // Case D: Dropped response packet times out cleanly
    {
        MockRadioPair link;
        SecureProtocol tx(link.txRadio, kSharedK1, kSharedKTx);
        SecureProtocol rx(link.rxRadio, kSharedK1, kSharedKTx);

        link.rxRadio.dropNextOutgoing();
        RxPollContext ctx{&rx, DataMessage{}, false};
        if (tx.runAuthentication(0x5555AAAAu, 4u, pumpReceiverHook, &ctx)) {
            return false;
        }
        if (tx.isAuthenticated()) {
            return false;
        }
    }

    return true;
}

// 4. Protocol B (0xD5AB): Encrypted Occupancy Event (+1 / -1) and AUDIO_CONFIG Transfer
bool testProtocolBEncryptedDataSuccess() {
    MockRadioPair link;
    SecureProtocol tx(link.txRadio, kSharedK1, kSharedKTx);
    SecureProtocol rx(link.rxRadio, kSharedK1, kSharedKTx);
    RxPollContext ctx{&rx, DataMessage{}, false};

    // A) Occupancy Entry (+1) with timestamp
    DataMessage entryMsg{};
    entryMsg.type = DataType::OCCUPANCY_EVENT;
    entryMsg.timestamp = 1700001234u;
    entryMsg.value = 1;
    entryMsg.extraLen = 0u;

    if (!tx.sendDataWithAck(entryMsg, 5u, pumpReceiverHook, &ctx)) {
        return false;
    }

    // Verify wire auth code 0xD5AB on both TX request and RX ACK
    if (link.txRadio.lastSentPacket()[0] != 0xD5u ||
        link.txRadio.lastSentPacket()[1] != 0xABu) {
        return false;
    }
    if (link.rxRadio.lastSentPacket()[0] != 0xD5u ||
        link.rxRadio.lastSentPacket()[1] != 0xABu ||
        link.rxRadio.lastSentPacket()[2] != 2u) {
        return false;
    }

    if (!ctx.gotData ||
        ctx.lastData.type != DataType::OCCUPANCY_EVENT ||
        ctx.lastData.timestamp != 1700001234u ||
        ctx.lastData.value != 1 ||
        ctx.lastData.extraLen != 0u) {
        return false;
    }

    // B) Occupancy Exit (-1) with updated timestamp
    ctx.gotData = false;
    DataMessage exitMsg{};
    exitMsg.type = DataType::OCCUPANCY_EVENT;
    exitMsg.timestamp = 1700001299u;
    exitMsg.value = -1;
    exitMsg.extraLen = 0u;

    if (!tx.sendDataWithAck(exitMsg, 5u, pumpReceiverHook, &ctx)) {
        return false;
    }
    if (!ctx.gotData ||
        ctx.lastData.type != DataType::OCCUPANCY_EVENT ||
        ctx.lastData.timestamp != 1700001299u ||
        ctx.lastData.value != -1 ||
        ctx.lastData.extraLen != 0u) {
        return false;
    }

    // C) OTA AUDIO_CONFIG with full 7-byte extra payload (16-byte max plaintext)
    ctx.gotData = false;
    DataMessage audioMsg{};
    audioMsg.type = DataType::AUDIO_CONFIG;
    audioMsg.timestamp = 1700002000u;
    audioMsg.value = 880; // e.g. base frequency in Hz
    audioMsg.extraLen = 7u;
    const uint8_t audioParams[7] = {0x04, 0xB0, 0x96, 0x50, 0x02, 0x01, 0x7F};
    std::memcpy(audioMsg.extra, audioParams, sizeof(audioParams));

    if (!tx.sendDataWithAck(audioMsg, 5u, pumpReceiverHook, &ctx)) {
        return false;
    }
    if (!ctx.gotData ||
        ctx.lastData.type != DataType::AUDIO_CONFIG ||
        ctx.lastData.timestamp != 1700002000u ||
        ctx.lastData.value != 880 ||
        ctx.lastData.extraLen != 7u ||
        std::memcmp(ctx.lastData.extra, audioParams, sizeof(audioParams)) != 0) {
        return false;
    }

    return true;
}

// 5. Protocol B (0xD5AB) Failure: Bit Flip in Transit Rejected (No ACK, No Data Accepted)
bool testProtocolBEncryptedDataFailure() {
    // Flip 1 bit in every byte (0..31) of the 32-byte encrypted data frame
    for (size_t byteIdx = 0; byteIdx < IRadioLink::PACKET_SIZE; ++byteIdx) {
        MockRadioPair link;
        SecureProtocol tx(link.txRadio, kSharedK1, kSharedKTx);
        SecureProtocol rx(link.rxRadio, kSharedK1, kSharedKTx);

        DataMessage msg{};
        msg.type = DataType::OCCUPANCY_EVENT;
        msg.timestamp = 5000u + static_cast<uint32_t>(byteIdx);
        msg.value = 1;
        msg.extraLen = 0u;

        link.txRadio.flipBitNextOutgoing(byteIdx, 0x04u);

        DataMessage rxOut{};
        rxOut.timestamp = 0xFFFFFFFFu;
        rxOut.value = 9999;
        bool hasData = true;

        if (!tx.sendEncryptedData(msg)) {
            return false;
        }
        if (rx.pollReceiver(&rxOut, &hasData)) {
            return false;
        }
        // RX must reject data, leave outHasData false, and send NO ACK packet
        if (hasData || link.rxRadio.sentCount() != 0u || link.txRadio.hasPacket()) {
            return false;
        }
        if (rxOut.timestamp != 0xFFFFFFFFu || rxOut.value != 9999) {
            return false;
        }
        if (tx.handleDataAck()) {
            return false;
        }
    }

    // Bit flip in step=2 ACK must be rejected by TX
    {
        MockRadioPair link;
        SecureProtocol tx(link.txRadio, kSharedK1, kSharedKTx);
        SecureProtocol rx(link.rxRadio, kSharedK1, kSharedKTx);

        DataMessage msg{};
        msg.type = DataType::OCCUPANCY_EVENT;
        msg.timestamp = 9000u;
        msg.value = -1;
        msg.extraLen = 0u;

        link.rxRadio.flipBitNextOutgoing(26u, 0x01u); // Corrupt ACK tag
        RxPollContext ctx{&rx, DataMessage{}, false};
        if (tx.sendDataWithAck(msg, 5u, pumpReceiverHook, &ctx)) {
            return false;
        }
    }

    // Invalid extraLen (> 7) must be rejected cleanly
    {
        MockRadioPair link;
        SecureProtocol tx(link.txRadio, kSharedK1, kSharedKTx);

        DataMessage invalidMsg{};
        invalidMsg.type = DataType::AUDIO_CONFIG;
        invalidMsg.extraLen = 8u;
        if (tx.sendEncryptedData(invalidMsg)) {
            return false;
        }
    }

    return true;
}

// 6. Protocol C (0xBDEF): Full 4-Step Private Key Exchange Success
bool testProtocolCKeyExchangeSuccess() {
    MockRadioPair link;
    SecureProtocol tx(link.txRadio, kSharedK1, kSharedKTx);
    SecureProtocol rx(link.rxRadio, kSharedK1, kSharedKTx);

    if (tx.hasPrivateKey() || rx.hasPrivateKey()) {
        return false;
    }

    // Verify all 4 protocol steps explicitly
    // Step 1: TX -> RX (0xBDEF, step=1)
    if (!tx.sendKeyExchangeRequest()) {
        return false;
    }
    if (link.txRadio.lastSentPacket()[0] != 0xBDu ||
        link.txRadio.lastSentPacket()[1] != 0xEFu ||
        link.txRadio.lastSentPacket()[2] != 1u) {
        return false;
    }

    // Step 2: RX -> TX (0xBDEF, step=2, C = EAE(Kr, KTx))
    if (!rx.pollReceiver() || rx.hasPrivateKey()) {
        return false; // RX must not mark complete before verifying step 3
    }
    if (link.rxRadio.lastSentPacket()[0] != 0xBDu ||
        link.rxRadio.lastSentPacket()[1] != 0xEFu ||
        link.rxRadio.lastSentPacket()[2] != 2u ||
        link.rxRadio.lastSentPacket()[3] != 16u) {
        return false;
    }

    // Step 3: TX -> RX (0xBDEF, step=3, Ct = EAE(Kr, K1))
    if (!tx.handleKeyExchangeResponse() || tx.hasPrivateKey()) {
        return false; // TX must not store Kr before verifying step 4 ACK
    }
    if (link.txRadio.lastSentPacket()[2] != 3u ||
        link.txRadio.lastSentPacket()[3] != 16u) {
        return false;
    }

    // Step 4: RX -> TX (0xBDEF, step=4 authenticated ACK)
    if (!rx.pollReceiver() || !rx.hasPrivateKey()) {
        return false;
    }
    if (link.rxRadio.lastSentPacket()[2] != 4u ||
        link.rxRadio.lastSentPacket()[3] != 0u) {
        return false;
    }

    // TX processes step 4 ACK and commits Kr
    if (!tx.handleKeyExchangeResponse() || !tx.hasPrivateKey()) {
        return false;
    }

    uint8_t txKr1[AE_Engine::KEY_SIZE];
    uint8_t rxKr1[AE_Engine::KEY_SIZE];
    if (!tx.copyPrivateKey(txKr1) || !rx.copyPrivateKey(rxKr1)) {
        return false;
    }
    if (isAllZero(txKr1, sizeof(txKr1))) {
        return false;
    }
    if (std::memcmp(txKr1, rxKr1, AE_Engine::KEY_SIZE) != 0) {
        return false;
    }

    // Run a second key exchange via runKeyExchange() with an explicit RX key
    const uint8_t customKr[AE_Engine::KEY_SIZE] = {
        0xFE, 0xDC, 0xBA, 0x98, 0x76, 0x54, 0x32, 0x10,
        0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF
    };
    rx.setNextPrivateKey(customKr);

    RxPollContext ctx{&rx, DataMessage{}, false};
    if (!tx.runKeyExchange(5u, pumpReceiverHook, &ctx)) {
        return false;
    }
    if (!tx.hasPrivateKey() || !rx.hasPrivateKey()) {
        return false;
    }
    if (std::memcmp(tx.getPrivateKey(), customKr, AE_Engine::KEY_SIZE) != 0 ||
        std::memcmp(rx.getPrivateKey(), customKr, AE_Engine::KEY_SIZE) != 0) {
        return false;
    }

    // Verify encrypted data exchange also works when configured to use exchanged Kr
    tx.setUsePrivateKeyForData(true);
    rx.setUsePrivateKeyForData(true);
    DataMessage sessionMsg{};
    sessionMsg.type = DataType::OCCUPANCY_EVENT;
    sessionMsg.timestamp = 424242u;
    sessionMsg.value = 1;
    sessionMsg.extraLen = 0u;
    if (!tx.sendDataWithAck(sessionMsg, 5u, pumpReceiverHook, &ctx) ||
        !ctx.gotData || ctx.lastData.timestamp != 424242u) {
        return false;
    }

    return true;
}

// 7. Protocol C (0xBDEF) Failure: Wrong KTx or Tampered Ct Aborts Cleanly
bool testProtocolCKeyExchangeFailure() {
    // Case A: Wrong KTx on Transmitter
    {
        uint8_t wrongKTx[AE_Engine::KEY_SIZE];
        std::memcpy(wrongKTx, kSharedKTx, sizeof(wrongKTx));
        wrongKTx[9] ^= 0x20u;

        MockRadioPair link;
        SecureProtocol tx(link.txRadio, kSharedK1, wrongKTx);
        SecureProtocol rx(link.rxRadio, kSharedK1, kSharedKTx);

        RxPollContext ctx{&rx, DataMessage{}, false};
        if (tx.runKeyExchange(5u, pumpReceiverHook, &ctx)) {
            return false;
        }
        if (tx.hasPrivateKey() || rx.hasPrivateKey()) {
            return false;
        }
        if (!isAllZero(tx.getPrivateKey(), AE_Engine::KEY_SIZE) ||
            !isAllZero(rx.getPrivateKey(), AE_Engine::KEY_SIZE)) {
            return false;
        }
    }

    // Case B: Tampered Ct in step=3 (TX -> RX) aborts key exchange on both sides
    {
        MockRadioPair link;
        SecureProtocol tx(link.txRadio, kSharedK1, kSharedKTx);
        SecureProtocol rx(link.rxRadio, kSharedK1, kSharedKTx);

        if (!tx.sendKeyExchangeRequest()) {
            return false;
        }
        if (!rx.pollReceiver()) { // RX sends step 2
            return false;
        }

        // Inject 1-bit flip into Ct ciphertext of step 3 before TX sends it
        link.txRadio.flipBitNextOutgoing(14u, 0x08u);
        if (!tx.handleKeyExchangeResponse()) { // TX decrypts step 2 and sends tampered step 3
            return false;
        }

        // RX must detect tampered Ct, abort, keep hasPrivateKey() == false, and send NO step 4 ACK
        if (rx.pollReceiver()) {
            return false;
        }
        if (rx.hasPrivateKey() || tx.hasPrivateKey() || link.txRadio.hasPacket()) {
            return false;
        }

        // Subsequent clean key exchange on the same TX & RX instances must recover and succeed
        RxPollContext ctx{&rx, DataMessage{}, false};
        if (!tx.runKeyExchange(5u, pumpReceiverHook, &ctx)) {
            return false;
        }
        if (!tx.hasPrivateKey() || !rx.hasPrivateKey() ||
            std::memcmp(tx.getPrivateKey(), rx.getPrivateKey(), AE_Engine::KEY_SIZE) != 0) {
            return false;
        }
    }

    // Case C: Tampered step=4 ACK prevents TX from committing Kr
    {
        MockRadioPair link;
        SecureProtocol tx(link.txRadio, kSharedK1, kSharedKTx);
        SecureProtocol rx(link.rxRadio, kSharedK1, kSharedKTx);

        if (!tx.sendKeyExchangeRequest() ||
            !rx.pollReceiver() ||
            !tx.handleKeyExchangeResponse()) {
            return false;
        }

        // Corrupt step 4 ACK tag sent by RX
        link.rxRadio.flipBitNextOutgoing(28u, 0x10u);
        if (!rx.pollReceiver()) {
            return false;
        }
        if (tx.handleKeyExchangeResponse() || tx.hasPrivateKey() || tx.isKeyExchangePending()) {
            return false;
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
        {"32-byte wire layout & monotonic AE nonce uniqueness", testWirePacketLayoutAndNonces},
        {"Protocol A (0xAAAA): TX <-> RX challenge authentication", testProtocolAAuthSuccess},
        {"Protocol A (0xAAAA) failure: tampered packet & wrong K1 rejected", testProtocolAAuthFailure},
        {"Protocol B (0xD5AB): encrypted occupancy (+1/-1) & AUDIO_CONFIG", testProtocolBEncryptedDataSuccess},
        {"Protocol B (0xD5AB) failure: bit-flip in transit rejected without ACK", testProtocolBEncryptedDataFailure},
        {"Protocol C (0xBDEF): 4-step private key exchange & Kr agreement", testProtocolCKeyExchangeSuccess},
        {"Protocol C (0xBDEF) failure: wrong KTx & tampered Ct clean abort", testProtocolCKeyExchangeFailure},
    };

    const size_t total = sizeof(tests) / sizeof(tests[0]);
    size_t passed = 0u;

    std::cout << "=== SecureProtocol Unit Tests ===\n";
    for (size_t i = 0u; i < total; ++i) {
        const bool ok = tests[i].fn();
        std::cout << (ok ? "[PASS] " : "[FAIL] ") << tests[i].name << "\n";
        if (ok) {
            ++passed;
        }
    }

    std::cout << "---------------------------------\n";
    std::cout << "Summary: " << passed << "/" << total << " tests passed.\n";

    assert(passed == total);
    return (passed == total) ? 0 : 1;
}
