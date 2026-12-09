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

    bool sendPacket(const uint8_t* data, size_t len) override;
    bool hasPacket() override;
    size_t receivePacket(uint8_t* buffer, size_t maxLen) override;

    nRF24L01P& driver() { return radio_; }
    const nRF24L01P& driver() const { return radio_; }

private:
    nRF24L01P radio_;
};

#endif // NRF_RADIO_LINK_H
