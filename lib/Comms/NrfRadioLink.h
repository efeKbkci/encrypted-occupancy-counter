#ifndef NRF_RADIO_LINK_H
#define NRF_RADIO_LINK_H

#include "mbed.h"
#include "IRadioLink.h"
#include "../Drivers/nRF24L01P/nRF24L01P.h"

#include <cstddef>
#include <cstdint>

class NrfRadioLink : public IRadioLink {
public:
    NrfRadioLink(PinName mosi,
                 PinName miso,
                 PinName sck,
                 PinName csn,
                 PinName ce,
                 PinName irq = NC);

    bool init(uint64_t txAddr, uint64_t rxAddr);

    // Checks that the nRF still has our settings. If it was reset (for
    // example by a supply dip while sending) it is configured again.
    // Returns true if a recovery was needed.
    bool checkAndRecover();
    unsigned recoveries() const { return recoveries_; }

    bool sendPacket(const uint8_t* data, size_t len) override;
    bool hasPacket() override;
    size_t receivePacket(uint8_t* buffer, size_t maxLen) override;

    // diagnostics: how many packets left the radio / failed to leave
    unsigned txOk() const { return txOk_; }
    unsigned txFail() const { return txFail_; }

    nRF24L01P& driver() { return radio_; }
    const nRF24L01P& driver() const { return radio_; }

private:
    nRF24L01P radio_;
    unsigned txOk_ = 0;
    unsigned txFail_ = 0;
    unsigned recoveries_ = 0;
    uint64_t txAddr_ = 0;
    uint64_t rxAddr_ = 0;
    bool configured_ = false;
};

#endif // NRF_RADIO_LINK_H
