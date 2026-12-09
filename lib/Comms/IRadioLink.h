#ifndef IRADIO_LINK_H
#define IRADIO_LINK_H

#include <cstddef>
#include <cstdint>

class IRadioLink {
public:
    static constexpr size_t PACKET_SIZE = 32;

    virtual ~IRadioLink() = default;

    virtual bool sendPacket(const uint8_t* data, size_t len) = 0;
    virtual bool hasPacket() = 0;
    virtual size_t receivePacket(uint8_t* buffer, size_t maxLen) = 0;
};

#endif // IRADIO_LINK_H
