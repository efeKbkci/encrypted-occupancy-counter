#include "NrfRadioLink.h"

#include <cstring>

NrfRadioLink::NrfRadioLink(PinName mosi,
                           PinName miso,
                           PinName sck,
                           PinName csn,
                           PinName ce,
                           PinName irq)
    : radio_(mosi, miso, sck, csn, ce, irq) {}

bool NrfRadioLink::init(uint64_t txAddr, uint64_t rxAddr) {
    txAddr_ = txAddr;
    rxAddr_ = rxAddr;
    configured_ = true;

    // Set every option explicitly, so this also works after the nRF has
    // been reset to its power-on defaults (auto-ack on, retries on, ...).
    radio_.disable();
    radio_.disableAllRxPipes();
    radio_.disableAutoAcknowledge();
    radio_.disableAutoRetransmit();
    radio_.disableDynamicPayload();
    radio_.setRfFrequency();
    radio_.setCrcWidth();
    radio_.powerUp();
    radio_.setRfOutputPower(NRF24L01P_TX_PWR_MINUS_6_DB);
    radio_.setAirDataRate(NRF24L01P_DATARATE_2_MBPS);
    radio_.setTxAddress(static_cast<unsigned long long>(txAddr),
                        DEFAULT_NRF24L01P_ADDRESS_WIDTH);
    radio_.setRxAddress(static_cast<unsigned long long>(rxAddr),
                        DEFAULT_NRF24L01P_ADDRESS_WIDTH,
                        NRF24L01P_PIPE_P0);
    radio_.setTransferSize(static_cast<int>(IRadioLink::PACKET_SIZE),
                           NRF24L01P_PIPE_P0);
    radio_.flushRx();
    radio_.flushTx();
    radio_.setReceiveMode();
    radio_.enable();

    return (radio_.getAirDataRate() == NRF24L01P_DATARATE_2_MBPS) &&
           (radio_.getTransferSize(NRF24L01P_PIPE_P0) ==
            static_cast<int>(IRadioLink::PACKET_SIZE));
}

bool NrfRadioLink::checkAndRecover() {
    if (!configured_) {
        return false;
    }
    const bool ok =
        (radio_.getAirDataRate() == NRF24L01P_DATARATE_2_MBPS) &&
        (radio_.getTransferSize(NRF24L01P_PIPE_P0) ==
         static_cast<int>(IRadioLink::PACKET_SIZE)) &&
        (radio_.getRxAddress(NRF24L01P_PIPE_P0) ==
         static_cast<unsigned long long>(rxAddr_));
    if (ok) {
        return false;
    }
    init(txAddr_, rxAddr_);
    ++recoveries_;
    return true;
}

bool NrfRadioLink::sendPacket(const uint8_t* data, size_t len) {
    if (data == nullptr || len == 0u || len > IRadioLink::PACKET_SIZE) {
        return false;
    }

    uint8_t frame[IRadioLink::PACKET_SIZE];
    std::memset(frame, 0, sizeof(frame));
    std::memcpy(frame, data, len);

    const int written = radio_.write(NRF24L01P_PIPE_P0,
                                     reinterpret_cast<const char*>(frame),
                                     static_cast<int>(IRadioLink::PACKET_SIZE));

    radio_.setReceiveMode();
    radio_.enable();

    const bool ok = (written == static_cast<int>(IRadioLink::PACKET_SIZE));
    if (ok) {
        ++txOk_;
    } else {
        ++txFail_;
    }
    return ok;
}

bool NrfRadioLink::hasPacket() {
    return radio_.readable(NRF24L01P_PIPE_P0);
}

size_t NrfRadioLink::receivePacket(uint8_t* buffer, size_t maxLen) {
    if (buffer == nullptr || maxLen == 0u) {
        return 0u;
    }

    if (!radio_.readable(NRF24L01P_PIPE_P0)) {
        return 0u;
    }

    uint8_t frame[IRadioLink::PACKET_SIZE];
    std::memset(frame, 0, sizeof(frame));

    const int bytesRead = radio_.read(NRF24L01P_PIPE_P0,
                                      reinterpret_cast<char*>(frame),
                                      static_cast<int>(IRadioLink::PACKET_SIZE));
    if (bytesRead <= 0) {
        return 0u;
    }

    const size_t available = static_cast<size_t>(bytesRead);
    const size_t copyLen = (available < maxLen) ? available : maxLen;
    std::memcpy(buffer, frame, copyLen);
    return copyLen;
}
