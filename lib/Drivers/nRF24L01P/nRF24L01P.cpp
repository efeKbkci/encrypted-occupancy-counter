#include "nRF24L01P.h"

#include <cstdint>

// SPI limits and commands (nRF24L01+ Product Specification v1.0)
#define _NRF24L01P_SPI_MAX_DATA_RATE            10000000

#define _NRF24L01P_SPI_CMD_RD_REG               0x00
#define _NRF24L01P_SPI_CMD_WR_REG               0x20
#define _NRF24L01P_SPI_CMD_RD_RX_PAYLOAD        0x61
#define _NRF24L01P_SPI_CMD_WR_TX_PAYLOAD        0xA0
#define _NRF24L01P_SPI_CMD_FLUSH_TX             0xE1
#define _NRF24L01P_SPI_CMD_FLUSH_RX             0xE2
#define _NRF24L01P_SPI_CMD_REUSE_TX_PL          0xE3
#define _NRF24L01P_SPI_CMD_R_RX_PL_WID          0x60
#define _NRF24L01P_SPI_CMD_W_ACK_PAYLOAD        0xA8
#define _NRF24L01P_SPI_CMD_W_TX_PYLD_NO_ACK     0xB0
#define _NRF24L01P_SPI_CMD_NOP                  0xFF

// Register map
#define _NRF24L01P_REG_CONFIG                   0x00
#define _NRF24L01P_REG_EN_AA                    0x01
#define _NRF24L01P_REG_EN_RXADDR                0x02
#define _NRF24L01P_REG_SETUP_AW                 0x03
#define _NRF24L01P_REG_SETUP_RETR               0x04
#define _NRF24L01P_REG_RF_CH                    0x05
#define _NRF24L01P_REG_RF_SETUP                 0x06
#define _NRF24L01P_REG_STATUS                   0x07
#define _NRF24L01P_REG_OBSERVE_TX               0x08
#define _NRF24L01P_REG_RPD                      0x09
#define _NRF24L01P_REG_RX_ADDR_P0               0x0A
#define _NRF24L01P_REG_RX_ADDR_P1               0x0B
#define _NRF24L01P_REG_RX_ADDR_P2               0x0C
#define _NRF24L01P_REG_RX_ADDR_P3               0x0D
#define _NRF24L01P_REG_RX_ADDR_P4               0x0E
#define _NRF24L01P_REG_RX_ADDR_P5               0x0F
#define _NRF24L01P_REG_TX_ADDR                  0x10
#define _NRF24L01P_REG_RX_PW_P0                 0x11
#define _NRF24L01P_REG_RX_PW_P1                 0x12
#define _NRF24L01P_REG_RX_PW_P2                 0x13
#define _NRF24L01P_REG_RX_PW_P3                 0x14
#define _NRF24L01P_REG_RX_PW_P4                 0x15
#define _NRF24L01P_REG_RX_PW_P5                 0x16
#define _NRF24L01P_REG_FIFO_STATUS              0x17
#define _NRF24L01P_REG_DYNPD                    0x1C
#define _NRF24L01P_REG_FEATURE                  0x1D

#define _NRF24L01P_REG_ADDRESS_MASK             0x1F

// CONFIG register bits
#define _NRF24L01P_CONFIG_PRIM_RX               (1 << 0)
#define _NRF24L01P_CONFIG_PWR_UP                (1 << 1)
#define _NRF24L01P_CONFIG_CRC0                  (1 << 2)
#define _NRF24L01P_CONFIG_EN_CRC                (1 << 3)
#define _NRF24L01P_CONFIG_MASK_MAX_RT           (1 << 4)
#define _NRF24L01P_CONFIG_MASK_TX_DS            (1 << 5)
#define _NRF24L01P_CONFIG_MASK_RX_DR            (1 << 6)
#define _NRF24L01P_CONFIG_CRC_MASK              (_NRF24L01P_CONFIG_EN_CRC | _NRF24L01P_CONFIG_CRC0)
#define _NRF24L01P_CONFIG_CRC_NONE              (0)
#define _NRF24L01P_CONFIG_CRC_8BIT              (_NRF24L01P_CONFIG_EN_CRC)
#define _NRF24L01P_CONFIG_CRC_16BIT             (_NRF24L01P_CONFIG_EN_CRC | _NRF24L01P_CONFIG_CRC0)

// EN_AA & EN_RXADDR & DYNPD
#define _NRF24L01P_EN_AA_NONE                   0x00
#define _NRF24L01P_EN_RXADDR_NONE               0x00
#define _NRF24L01P_DYNPD_NONE                   0x00

// SETUP_AW register bits
#define _NRF24L01P_SETUP_AW_AW_MASK             (0x3 << 0)
#define _NRF24L01P_SETUP_AW_AW_3BYTE            (0x1 << 0)
#define _NRF24L01P_SETUP_AW_AW_4BYTE            (0x2 << 0)
#define _NRF24L01P_SETUP_AW_AW_5BYTE            (0x3 << 0)

// SETUP_RETR register
#define _NRF24L01P_SETUP_RETR_NONE              0x00

// RF_SETUP register bits
#define _NRF24L01P_RF_SETUP_RF_PWR_MASK         (0x3 << 1)
#define _NRF24L01P_RF_SETUP_RF_PWR_0DBM         (0x3 << 1)
#define _NRF24L01P_RF_SETUP_RF_PWR_MINUS_6DBM   (0x2 << 1)
#define _NRF24L01P_RF_SETUP_RF_PWR_MINUS_12DBM  (0x1 << 1)
#define _NRF24L01P_RF_SETUP_RF_PWR_MINUS_18DBM  (0x0 << 1)

#define _NRF24L01P_RF_SETUP_RF_DR_HIGH_BIT      (1 << 3)
#define _NRF24L01P_RF_SETUP_RF_DR_LOW_BIT       (1 << 5)
#define _NRF24L01P_RF_SETUP_RF_DR_MASK          (_NRF24L01P_RF_SETUP_RF_DR_LOW_BIT | _NRF24L01P_RF_SETUP_RF_DR_HIGH_BIT)
#define _NRF24L01P_RF_SETUP_RF_DR_250KBPS       (_NRF24L01P_RF_SETUP_RF_DR_LOW_BIT)
#define _NRF24L01P_RF_SETUP_RF_DR_1MBPS         (0)
#define _NRF24L01P_RF_SETUP_RF_DR_2MBPS         (_NRF24L01P_RF_SETUP_RF_DR_HIGH_BIT)

// STATUS register bits
#define _NRF24L01P_STATUS_TX_FULL               (1 << 0)
#define _NRF24L01P_STATUS_RX_P_NO               (0x7 << 1)
#define _NRF24L01P_STATUS_MAX_RT                (1 << 4)
#define _NRF24L01P_STATUS_TX_DS                 (1 << 5)
#define _NRF24L01P_STATUS_RX_DR                 (1 << 6)

// RPD register bits
#define _NRF24L01P_RPD_RPD                      (1 << 0)

// RX_PW_Px mask and FIFO size
#define _NRF24L01P_RX_PW_Px_MASK                0x3F
#define _NRF24L01P_FIFO_SIZE                    32

// FEATURE register bits
#define _NRF24L01P_FEATURE_EN_DYN_ACK           (1 << 0)
#define _NRF24L01P_FEATURE_EN_ACK_PAY           (1 << 1)
#define _NRF24L01P_FEATURE_EN_DPL               (1 << 2)

// Timing constants (microseconds)
#define _NRF24L01P_TIMING_Tpor_us               100000
#define _NRF24L01P_TIMING_Tpd2stby_us             4500
#define _NRF24L01P_TIMING_Tstby2a_us               130
#define _NRF24L01P_TIMING_Thce_us                   10
#define _NRF24L01P_TIMING_Tpece2csn_us               4
#define _NRF24L01P_TX_POLL_STEP_us                   5
#define _NRF24L01P_TX_MAX_POLLS                   5000

// Driver operating modes
enum {
    _NRF24L01P_MODE_UNKNOWN = 0,
    _NRF24L01P_MODE_POWER_DOWN,
    _NRF24L01P_MODE_STANDBY,
    _NRF24L01P_MODE_RX,
    _NRF24L01P_MODE_TX
};

nRF24L01P::nRF24L01P(PinName mosi,
                     PinName miso,
                     PinName sck,
                     PinName csn,
                     PinName ce,
                     PinName irq)
    : spi_(mosi, miso, sck),
      nCS_(csn, 1),
      ce_(ce, 0),
      nIRQ_(irq),
      mode_(_NRF24L01P_MODE_UNKNOWN) {
    init();
}

void nRF24L01P::init(void) {
    mode_ = _NRF24L01P_MODE_UNKNOWN;

    disable();
    nCS_ = 1;

    // 500 kHz: slow enough for long breadboard jumper wires
    spi_.frequency(_NRF24L01P_SPI_MAX_DATA_RATE / 20);
    spi_.format(8, 0);

    wait_us(_NRF24L01P_TIMING_Tpor_us);

    setRegister(_NRF24L01P_REG_CONFIG, 0);
    setRegister(_NRF24L01P_REG_STATUS,
                _NRF24L01P_STATUS_MAX_RT |
                _NRF24L01P_STATUS_TX_DS |
                _NRF24L01P_STATUS_RX_DR);

    disableAllRxPipes();
    disableAutoAcknowledge();
    disableAutoRetransmit();
    disableDynamicPayload();

    setRfFrequency();
    setRfOutputPower();
    setAirDataRate();
    setCrcWidth();
    setTxAddress();
    setRxAddress();
    setTransferSize();

    flushRx();
    flushTx();

    mode_ = _NRF24L01P_MODE_POWER_DOWN;
}

void nRF24L01P::powerUp(void) {
    int config = getRegister(_NRF24L01P_REG_CONFIG);
    config |= _NRF24L01P_CONFIG_PWR_UP;
    setRegister(_NRF24L01P_REG_CONFIG, config);

    wait_us(_NRF24L01P_TIMING_Tpd2stby_us);
    mode_ = _NRF24L01P_MODE_STANDBY;
}

void nRF24L01P::powerDown(void) {
    disable();

    int config = getRegister(_NRF24L01P_REG_CONFIG);
    config &= ~_NRF24L01P_CONFIG_PWR_UP;
    setRegister(_NRF24L01P_REG_CONFIG, config);

    mode_ = _NRF24L01P_MODE_POWER_DOWN;
}

void nRF24L01P::setReceiveMode(void) {
    if (mode_ == _NRF24L01P_MODE_POWER_DOWN) {
        powerUp();
    }

    int config = getRegister(_NRF24L01P_REG_CONFIG);
    config |= _NRF24L01P_CONFIG_PRIM_RX;
    setRegister(_NRF24L01P_REG_CONFIG, config);

    mode_ = _NRF24L01P_MODE_RX;
}

void nRF24L01P::setTransmitMode(void) {
    if (mode_ == _NRF24L01P_MODE_POWER_DOWN) {
        powerUp();
    }

    int config = getRegister(_NRF24L01P_REG_CONFIG);
    config &= ~_NRF24L01P_CONFIG_PRIM_RX;
    setRegister(_NRF24L01P_REG_CONFIG, config);

    mode_ = _NRF24L01P_MODE_TX;
}

void nRF24L01P::enable(void) {
    ce_ = 1;
    wait_us(_NRF24L01P_TIMING_Tpece2csn_us);
}

void nRF24L01P::disable(void) {
    ce_ = 0;
}

void nRF24L01P::setRfFrequency(int frequency) {
    if ((frequency < NRF24L01P_MIN_RF_FREQUENCY) ||
        (frequency > NRF24L01P_MAX_RF_FREQUENCY)) {
        return;
    }

    int channel = (frequency - NRF24L01P_MIN_RF_FREQUENCY) & 0x7F;
    setRegister(_NRF24L01P_REG_RF_CH, channel);
}

int nRF24L01P::getRfFrequency(void) {
    int channel = getRegister(_NRF24L01P_REG_RF_CH) & 0x7F;
    return channel + NRF24L01P_MIN_RF_FREQUENCY;
}

void nRF24L01P::setRfOutputPower(int power) {
    int rfSetup = getRegister(_NRF24L01P_REG_RF_SETUP) & ~_NRF24L01P_RF_SETUP_RF_PWR_MASK;

    switch (power) {
        case NRF24L01P_TX_PWR_ZERO_DB:
            rfSetup |= _NRF24L01P_RF_SETUP_RF_PWR_0DBM;
            break;
        case NRF24L01P_TX_PWR_MINUS_6_DB:
            rfSetup |= _NRF24L01P_RF_SETUP_RF_PWR_MINUS_6DBM;
            break;
        case NRF24L01P_TX_PWR_MINUS_12_DB:
            rfSetup |= _NRF24L01P_RF_SETUP_RF_PWR_MINUS_12DBM;
            break;
        case NRF24L01P_TX_PWR_MINUS_18_DB:
            rfSetup |= _NRF24L01P_RF_SETUP_RF_PWR_MINUS_18DBM;
            break;
        default:
            return;
    }

    setRegister(_NRF24L01P_REG_RF_SETUP, rfSetup);
}

int nRF24L01P::getRfOutputPower(void) {
    int rfPwr = getRegister(_NRF24L01P_REG_RF_SETUP) & _NRF24L01P_RF_SETUP_RF_PWR_MASK;

    switch (rfPwr) {
        case _NRF24L01P_RF_SETUP_RF_PWR_0DBM:
            return NRF24L01P_TX_PWR_ZERO_DB;
        case _NRF24L01P_RF_SETUP_RF_PWR_MINUS_6DBM:
            return NRF24L01P_TX_PWR_MINUS_6_DB;
        case _NRF24L01P_RF_SETUP_RF_PWR_MINUS_12DBM:
            return NRF24L01P_TX_PWR_MINUS_12_DB;
        case _NRF24L01P_RF_SETUP_RF_PWR_MINUS_18DBM:
            return NRF24L01P_TX_PWR_MINUS_18_DB;
        default:
            return 0;
    }
}

void nRF24L01P::setAirDataRate(int rate) {
    int rfSetup = getRegister(_NRF24L01P_REG_RF_SETUP) & ~_NRF24L01P_RF_SETUP_RF_DR_MASK;

    switch (rate) {
        case NRF24L01P_DATARATE_250_KBPS:
            rfSetup |= _NRF24L01P_RF_SETUP_RF_DR_250KBPS;
            break;
        case NRF24L01P_DATARATE_1_MBPS:
            rfSetup |= _NRF24L01P_RF_SETUP_RF_DR_1MBPS;
            break;
        case NRF24L01P_DATARATE_2_MBPS:
            rfSetup |= _NRF24L01P_RF_SETUP_RF_DR_2MBPS;
            break;
        default:
            return;
    }

    setRegister(_NRF24L01P_REG_RF_SETUP, rfSetup);
}

int nRF24L01P::getAirDataRate(void) {
    int rfDataRate = getRegister(_NRF24L01P_REG_RF_SETUP) & _NRF24L01P_RF_SETUP_RF_DR_MASK;

    switch (rfDataRate) {
        case _NRF24L01P_RF_SETUP_RF_DR_250KBPS:
            return NRF24L01P_DATARATE_250_KBPS;
        case _NRF24L01P_RF_SETUP_RF_DR_1MBPS:
            return NRF24L01P_DATARATE_1_MBPS;
        case _NRF24L01P_RF_SETUP_RF_DR_2MBPS:
            return NRF24L01P_DATARATE_2_MBPS;
        default:
            return 0;
    }
}

void nRF24L01P::setCrcWidth(int width) {
    int config = getRegister(_NRF24L01P_REG_CONFIG) & ~_NRF24L01P_CONFIG_CRC_MASK;

    switch (width) {
        case NRF24L01P_CRC_NONE:
            config |= _NRF24L01P_CONFIG_CRC_NONE;
            break;
        case NRF24L01P_CRC_8_BIT:
            config |= _NRF24L01P_CONFIG_CRC_8BIT;
            break;
        case NRF24L01P_CRC_16_BIT:
            config |= _NRF24L01P_CONFIG_CRC_16BIT;
            break;
        default:
            return;
    }

    setRegister(_NRF24L01P_REG_CONFIG, config);
}

int nRF24L01P::getCrcWidth(void) {
    int crcWidth = getRegister(_NRF24L01P_REG_CONFIG) & _NRF24L01P_CONFIG_CRC_MASK;

    switch (crcWidth) {
        case _NRF24L01P_CONFIG_CRC_NONE:
            return NRF24L01P_CRC_NONE;
        case _NRF24L01P_CONFIG_CRC_8BIT:
            return NRF24L01P_CRC_8_BIT;
        case _NRF24L01P_CONFIG_CRC_16BIT:
            return NRF24L01P_CRC_16_BIT;
        default:
            return 0;
    }
}

void nRF24L01P::setTxAddress(unsigned long long address, int width) {
    int msb = static_cast<int>((address >> 32) & 0xFFFFULL);
    int lsb = static_cast<int>(address & 0xFFFFFFFFULL);
    setTxAddress(msb, lsb, width);
}

void nRF24L01P::setTxAddress(int msb_address, int lsb_address, int width) {
    int setupAw = getRegister(_NRF24L01P_REG_SETUP_AW) & ~_NRF24L01P_SETUP_AW_AW_MASK;

    switch (width) {
        case 3:
            setupAw |= _NRF24L01P_SETUP_AW_AW_3BYTE;
            break;
        case 4:
            setupAw |= _NRF24L01P_SETUP_AW_AW_4BYTE;
            break;
        case 5:
            setupAw |= _NRF24L01P_SETUP_AW_AW_5BYTE;
            break;
        default:
            return;
    }

    setRegister(_NRF24L01P_REG_SETUP_AW, setupAw);

    uint32_t uLsb = static_cast<uint32_t>(lsb_address);
    uint32_t uMsb = static_cast<uint32_t>(msb_address);

    int cmd = _NRF24L01P_SPI_CMD_WR_REG | (_NRF24L01P_REG_TX_ADDR & _NRF24L01P_REG_ADDRESS_MASK);
    nCS_ = 0;
    spi_.write(cmd);
    while (width > 0) {
        spi_.write(static_cast<int>(uLsb & 0xFFu));
        uLsb = (uLsb >> 8) | ((uMsb & 0xFFu) << 24);
        uMsb >>= 8;
        --width;
    }
    nCS_ = 1;
}

void nRF24L01P::setRxAddress(unsigned long long address, int width, int pipe) {
    int msb = static_cast<int>((address >> 32) & 0xFFFFULL);
    int lsb = static_cast<int>(address & 0xFFFFFFFFULL);
    setRxAddress(msb, lsb, width, pipe);
}

void nRF24L01P::setRxAddress(int msb_address, int lsb_address, int width, int pipe) {
    if ((pipe < NRF24L01P_PIPE_P0) || (pipe > NRF24L01P_PIPE_P5)) {
        return;
    }

    int setupAw = getRegister(_NRF24L01P_REG_SETUP_AW) & ~_NRF24L01P_SETUP_AW_AW_MASK;
    switch (width) {
        case 3:
            setupAw |= _NRF24L01P_SETUP_AW_AW_3BYTE;
            break;
        case 4:
            setupAw |= _NRF24L01P_SETUP_AW_AW_4BYTE;
            break;
        case 5:
            setupAw |= _NRF24L01P_SETUP_AW_AW_5BYTE;
            break;
        default:
            return;
    }
    setRegister(_NRF24L01P_REG_SETUP_AW, setupAw);

    int rxAddrReg = _NRF24L01P_REG_RX_ADDR_P0 + (pipe - NRF24L01P_PIPE_P0);
    int bytesToWrite = ((pipe == NRF24L01P_PIPE_P0) || (pipe == NRF24L01P_PIPE_P1)) ? width : 1;

    uint32_t uLsb = static_cast<uint32_t>(lsb_address);
    uint32_t uMsb = static_cast<uint32_t>(msb_address);

    int cmd = _NRF24L01P_SPI_CMD_WR_REG | (rxAddrReg & _NRF24L01P_REG_ADDRESS_MASK);
    nCS_ = 0;
    spi_.write(cmd);
    while (bytesToWrite > 0) {
        spi_.write(static_cast<int>(uLsb & 0xFFu));
        uLsb = (uLsb >> 8) | ((uMsb & 0xFFu) << 24);
        uMsb >>= 8;
        --bytesToWrite;
    }
    nCS_ = 1;

    int enRxAddr = getRegister(_NRF24L01P_REG_EN_RXADDR);
    enRxAddr |= (1 << (pipe - NRF24L01P_PIPE_P0));
    setRegister(_NRF24L01P_REG_EN_RXADDR, enRxAddr);
}

unsigned long long nRF24L01P::getTxAddress(void) {
    int width = getTxAddressWidth();
    if (width <= 0) {
        return 0ULL;
    }

    int cmd = _NRF24L01P_SPI_CMD_RD_REG | (_NRF24L01P_REG_TX_ADDR & _NRF24L01P_REG_ADDRESS_MASK);
    unsigned long long address = 0ULL;

    nCS_ = 0;
    spi_.write(cmd);
    for (int i = 0; i < width; ++i) {
        unsigned long long b = static_cast<unsigned long long>(spi_.write(_NRF24L01P_SPI_CMD_NOP) & 0xFF);
        address |= (b << (i * 8));
    }
    nCS_ = 1;

    return address;
}

unsigned long long nRF24L01P::getRxAddress(int pipe) {
    if ((pipe < NRF24L01P_PIPE_P0) || (pipe > NRF24L01P_PIPE_P5)) {
        return 0ULL;
    }

    int width = getRxAddressWidth(pipe);
    if (width <= 0) {
        return 0ULL;
    }

    int rxAddrReg = _NRF24L01P_REG_RX_ADDR_P0 + (pipe - NRF24L01P_PIPE_P0);
    int bytesToRead = ((pipe == NRF24L01P_PIPE_P0) || (pipe == NRF24L01P_PIPE_P1)) ? width : 1;

    int cmd = _NRF24L01P_SPI_CMD_RD_REG | (rxAddrReg & _NRF24L01P_REG_ADDRESS_MASK);
    unsigned long long address = 0ULL;

    nCS_ = 0;
    spi_.write(cmd);
    for (int i = 0; i < bytesToRead; ++i) {
        unsigned long long b = static_cast<unsigned long long>(spi_.write(_NRF24L01P_SPI_CMD_NOP) & 0xFF);
        address |= (b << (i * 8));
    }
    nCS_ = 1;

    if (!((pipe == NRF24L01P_PIPE_P0) || (pipe == NRF24L01P_PIPE_P1))) {
        address |= (getRxAddress(NRF24L01P_PIPE_P1) & ~0xFFULL);
    }

    return address;
}

int nRF24L01P::getTxAddressWidth(void) {
    int setupAw = getRegister(_NRF24L01P_REG_SETUP_AW) & _NRF24L01P_SETUP_AW_AW_MASK;
    switch (setupAw) {
        case _NRF24L01P_SETUP_AW_AW_3BYTE:
            return 3;
        case _NRF24L01P_SETUP_AW_AW_4BYTE:
            return 4;
        case _NRF24L01P_SETUP_AW_AW_5BYTE:
            return 5;
        default:
            return 0;
    }
}

int nRF24L01P::getRxAddressWidth(int pipe) {
    if ((pipe < NRF24L01P_PIPE_P0) || (pipe > NRF24L01P_PIPE_P5)) {
        return 0;
    }
    return getTxAddressWidth();
}

void nRF24L01P::setTransferSize(int size, int pipe) {
    if ((pipe < NRF24L01P_PIPE_P0) || (pipe > NRF24L01P_PIPE_P5)) {
        return;
    }
    if ((size < 0) || (size > _NRF24L01P_FIFO_SIZE)) {
        return;
    }

    int rxPwReg = _NRF24L01P_REG_RX_PW_P0 + (pipe - NRF24L01P_PIPE_P0);
    setRegister(rxPwReg, size & _NRF24L01P_RX_PW_Px_MASK);
}

int nRF24L01P::getTransferSize(int pipe) {
    if ((pipe < NRF24L01P_PIPE_P0) || (pipe > NRF24L01P_PIPE_P5)) {
        return 0;
    }

    int rxPwReg = _NRF24L01P_REG_RX_PW_P0 + (pipe - NRF24L01P_PIPE_P0);
    return getRegister(rxPwReg) & _NRF24L01P_RX_PW_Px_MASK;
}

void nRF24L01P::disableAllRxPipes(void) {
    setRegister(_NRF24L01P_REG_EN_RXADDR, _NRF24L01P_EN_RXADDR_NONE);
}

void nRF24L01P::disableAutoAcknowledge(void) {
    setRegister(_NRF24L01P_REG_EN_AA, _NRF24L01P_EN_AA_NONE);
}

void nRF24L01P::enableAutoAcknowledge(int pipe) {
    if ((pipe < NRF24L01P_PIPE_P0) || (pipe > NRF24L01P_PIPE_P5)) {
        return;
    }

    int enAa = getRegister(_NRF24L01P_REG_EN_AA);
    enAa |= (1 << (pipe - NRF24L01P_PIPE_P0));
    setRegister(_NRF24L01P_REG_EN_AA, enAa);
}

void nRF24L01P::disableAutoAcknowledge(int pipe) {
    if ((pipe < NRF24L01P_PIPE_P0) || (pipe > NRF24L01P_PIPE_P5)) {
        return;
    }

    int enAa = getRegister(_NRF24L01P_REG_EN_AA);
    enAa &= ~(1 << (pipe - NRF24L01P_PIPE_P0));
    setRegister(_NRF24L01P_REG_EN_AA, enAa);
}

void nRF24L01P::disableAutoRetransmit(void) {
    setRegister(_NRF24L01P_REG_SETUP_RETR, _NRF24L01P_SETUP_RETR_NONE);
}

void nRF24L01P::enableAutoRetransmit(int delay, int count) {
    int ard = ((delay / 250) - 1);
    if (ard < 0) {
        ard = 0;
    } else if (ard > 15) {
        ard = 15;
    }
    int arc = count;
    if (arc < 0) {
        arc = 0;
    } else if (arc > 15) {
        arc = 15;
    }

    setRegister(_NRF24L01P_REG_SETUP_RETR, ((ard & 0x0F) << 4) | (arc & 0x0F));
}

void nRF24L01P::enableDynamicPayload(int pipe) {
    if ((pipe < NRF24L01P_PIPE_P0) || (pipe > NRF24L01P_PIPE_P5)) {
        return;
    }

    enableAutoAcknowledge(pipe);

    int feature = getRegister(_NRF24L01P_REG_FEATURE);
    feature |= _NRF24L01P_FEATURE_EN_DPL;
    setRegister(_NRF24L01P_REG_FEATURE, feature);

    int dynpd = getRegister(_NRF24L01P_REG_DYNPD);
    dynpd |= (1 << (pipe - NRF24L01P_PIPE_P0));
    setRegister(_NRF24L01P_REG_DYNPD, dynpd);
}

void nRF24L01P::disableDynamicPayload(void) {
    setRegister(_NRF24L01P_REG_DYNPD, _NRF24L01P_DYNPD_NONE);

    int feature = getRegister(_NRF24L01P_REG_FEATURE);
    feature &= ~_NRF24L01P_FEATURE_EN_DPL;
    setRegister(_NRF24L01P_REG_FEATURE, feature);
}

void nRF24L01P::disableDynamicPayload(int pipe) {
    if ((pipe < NRF24L01P_PIPE_P0) || (pipe > NRF24L01P_PIPE_P5)) {
        return;
    }

    int dynpd = getRegister(_NRF24L01P_REG_DYNPD);
    dynpd &= ~(1 << (pipe - NRF24L01P_PIPE_P0));
    setRegister(_NRF24L01P_REG_DYNPD, dynpd);

    if ((dynpd & 0x3F) == 0) {
        int feature = getRegister(_NRF24L01P_REG_FEATURE);
        feature &= ~_NRF24L01P_FEATURE_EN_DPL;
        setRegister(_NRF24L01P_REG_FEATURE, feature);
    }
}

bool nRF24L01P::getRPD(void) {
    return (getRegister(_NRF24L01P_REG_RPD) & _NRF24L01P_RPD_RPD) != 0;
}

bool nRF24L01P::readable(int pipe) {
    if ((pipe < NRF24L01P_PIPE_P0) || (pipe > NRF24L01P_PIPE_P5)) {
        return false;
    }

    int status = getStatusRegister();
    int rxPipeNumber = (status & _NRF24L01P_STATUS_RX_P_NO) >> 1;
    return rxPipeNumber == (pipe & 0x07);
}

int nRF24L01P::write(int pipe, const char* data, int count) {
    (void)pipe;

    if (data == nullptr || count <= 0) {
        return 0;
    }
    if (count > _NRF24L01P_FIFO_SIZE) {
        count = _NRF24L01P_FIFO_SIZE;
    }

    int originalCe = ce_;
    int originalMode = mode_;
    disable();

    // Clear stale TX_DS / MAX_RT status flags before loading payload
    setRegister(_NRF24L01P_REG_STATUS,
                _NRF24L01P_STATUS_TX_DS | _NRF24L01P_STATUS_MAX_RT);

    nCS_ = 0;
    spi_.write(_NRF24L01P_SPI_CMD_WR_TX_PAYLOAD);
    for (int i = 0; i < count; ++i) {
        spi_.write(static_cast<uint8_t>(data[i]));
    }
    nCS_ = 1;

    setTransmitMode();
    enable();
    wait_us(_NRF24L01P_TIMING_Thce_us);
    disable();

    bool sent = false;
    for (int poll = 0; poll < _NRF24L01P_TX_MAX_POLLS; ++poll) {
        int status = getStatusRegister();
        if (status & _NRF24L01P_STATUS_TX_DS) {
            setRegister(_NRF24L01P_REG_STATUS, _NRF24L01P_STATUS_TX_DS);
            sent = true;
            break;
        }
        if (status & _NRF24L01P_STATUS_MAX_RT) {
            setRegister(_NRF24L01P_REG_STATUS, _NRF24L01P_STATUS_MAX_RT);
            flushTx();
            break;
        }
        wait_us(_NRF24L01P_TX_POLL_STEP_us);
    }

    if (!sent) {
        // diagnostics, captured before the FIFO is flushed
        lastFailConfig_ = getRegister(_NRF24L01P_REG_CONFIG);
        lastFailFifo_ = getRegister(_NRF24L01P_REG_FIFO_STATUS);
        lastFailStatus_ = getStatusRegister();
        flushTx();
    }

    if (originalMode == _NRF24L01P_MODE_RX) {
        setReceiveMode();
    }
    ce_ = originalCe;
    wait_us(_NRF24L01P_TIMING_Tpece2csn_us);

    return sent ? count : -1;
}

int nRF24L01P::read(int pipe, char* data, int count) {
    if ((pipe < NRF24L01P_PIPE_P0) || (pipe > NRF24L01P_PIPE_P5)) {
        return -1;
    }
    if (data == nullptr || count <= 0) {
        return 0;
    }
    if (count > _NRF24L01P_FIFO_SIZE) {
        count = _NRF24L01P_FIFO_SIZE;
    }

    if (!readable(pipe)) {
        return 0;
    }

    int rxPayloadWidth = _NRF24L01P_FIFO_SIZE;
    int dynpd = getRegister(_NRF24L01P_REG_DYNPD);
    if (dynpd & (1 << (pipe - NRF24L01P_PIPE_P0))) {
        nCS_ = 0;
        spi_.write(_NRF24L01P_SPI_CMD_R_RX_PL_WID);
        rxPayloadWidth = spi_.write(_NRF24L01P_SPI_CMD_NOP) & 0xFF;
        nCS_ = 1;

        if ((rxPayloadWidth < 0) || (rxPayloadWidth > _NRF24L01P_FIFO_SIZE)) {
            flushRx();
            setRegister(_NRF24L01P_REG_STATUS, _NRF24L01P_STATUS_RX_DR);
            return -1;
        }
    } else {
        rxPayloadWidth = getTransferSize(pipe);
    }

    if (count > rxPayloadWidth) {
        count = rxPayloadWidth;
    }

    nCS_ = 0;
    spi_.write(_NRF24L01P_SPI_CMD_RD_RX_PAYLOAD);
    for (int i = 0; i < count; ++i) {
        data[i] = static_cast<char>(spi_.write(_NRF24L01P_SPI_CMD_NOP));
    }
    // Drain any remaining bytes of this FIFO slot if caller asked for fewer bytes
    for (int i = count; i < rxPayloadWidth; ++i) {
        spi_.write(_NRF24L01P_SPI_CMD_NOP);
    }
    nCS_ = 1;

    setRegister(_NRF24L01P_REG_STATUS, _NRF24L01P_STATUS_RX_DR);
    return count;
}

void nRF24L01P::flushRx(void) {
    nCS_ = 0;
    spi_.write(_NRF24L01P_SPI_CMD_FLUSH_RX);
    nCS_ = 1;
}

void nRF24L01P::flushTx(void) {
    nCS_ = 0;
    spi_.write(_NRF24L01P_SPI_CMD_FLUSH_TX);
    nCS_ = 1;
}

int nRF24L01P::getRegister(int regAddress) {
    int cmd = _NRF24L01P_SPI_CMD_RD_REG | (regAddress & _NRF24L01P_REG_ADDRESS_MASK);
    nCS_ = 0;
    spi_.write(cmd);
    int data = spi_.write(_NRF24L01P_SPI_CMD_NOP) & 0xFF;
    nCS_ = 1;
    return data;
}

void nRF24L01P::setRegister(int regAddress, int regData) {
    int cmd = _NRF24L01P_SPI_CMD_WR_REG | (regAddress & _NRF24L01P_REG_ADDRESS_MASK);
    nCS_ = 0;
    spi_.write(cmd);
    spi_.write(regData & 0xFF);
    nCS_ = 1;
}

int nRF24L01P::getStatusRegister(void) {
    nCS_ = 0;
    int status = spi_.write(_NRF24L01P_SPI_CMD_NOP) & 0xFF;
    nCS_ = 1;
    return status;
}
