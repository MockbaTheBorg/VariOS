// The USB function controller of the unit's mass storage (Mitsubishi / Renesas M66291, area 1 at 0xA4000000, 16-bit, INT0 =
// IRL0). Register map and behaviour from the public data sheet (docs/manuals/web/ds/m66291.pdf); the firmware (updater 1.06,
// OS 1.07) does the USB protocol, the chip does the packets. The bus side is a few calls (setup / in / out) that a host
// simulator makes; the chip answers ACK, NAK or STALL as the data sheet says. The 3 KB buffer is kept as one byte vector a
// buffer for each endpoint (sizes from the configuration registers), not as shared blocks.
#pragma once

#include <cstdint>
#include <cstdio>
#include <vector>

namespace vemu {

class M66291 {
public:
    enum Res { ACK, NAK, STALL, NODEV };

    uint16_t read(unsigned offset);
    void write(unsigned offset, uint16_t value);
    bool interrupt() const;                         // INT0 is asserted

    // ---- the bus ----
    void setVbus(bool on);                          // a host is connected
    bool connected() const { return (enable_ & 1) && (enable_ >> 8 & 3) == 3 && vbus_; }   // D+ is pulled up: the host can see the device
    void busReset();
    unsigned address() const { return address_; }
    unsigned ep0Packet() const { return ep0Mxps_; }
    unsigned maxPacket(unsigned ep) const { return ep >= 1 && ep <= 6 && ep_[ep].maxPacket() ? ep_[ep].maxPacket() : 64; }
    Res busSetup(const uint8_t setup[8]);
    Res busOut(unsigned ep, const uint8_t *data, size_t length);
    Res busIn(unsigned ep, std::vector<uint8_t> &data);       // ACK: `data` holds the packet (maybe empty)
    bool trace = false;

private:
    struct Endpoint {
        uint16_t config0 = 0, config1 = 0x0040;
        bool in() const { return config0 >> 13 & 1; }
        bool bulk() const { return (config0 >> 14 & 3) == 1; }
        unsigned type() const { return config0 >> 14 & 3; }
        unsigned size() const { return ((config0 >> 8 & 15) + 1) * 64; }
        bool continuous() const { return config0 >> 6 & 1; }
        bool doubled() const { return config0 >> 7 & 1; }
        unsigned maxPacket() const { return config1 & 0x3FF; }
        unsigned pid() const { return config1 >> 14 & 3; }
        // OUT: `cpu` is read by the CPU; IN: `cpu` is written by the CPU. `sie` is the side of the bus.
        std::vector<uint8_t> cpu, sie;
        unsigned cpuPos = 0;                        // OUT: read position in cpu
        bool cpuReady = false;                      // OUT: data to read (IVAL); IN: writing complete (IVAL)
        bool sieFull = false;                       // OUT: sie holds a completed receive; IN: sie holds data to send
        unsigned sieSent = 0;
        bool toggleNull = false;
    };
    uint16_t enable_ = 0, wake_ = 0, address_ = 0, sofCtl_ = 0, polarity_ = 0, ie_[4] = {};
    uint16_t status0_ = 0;                          // interrupt bits 15..8, VALID (bit 3)
    unsigned dvsq_ = 0, ctsq_ = 0;
    uint16_t rdy_ = 0, nrdy_ = 0, emp_ = 0;         // endpoint status (bits 0..6)
    uint8_t request_[8] = {};
    uint16_t ctrlTransfer_ = 0, ep0Mxps_ = 8, autoResp_ = 0;
    bool vbus_ = false;
    // endpoint 0
    unsigned ep0Pid_ = 0;                           // 0 NAK, 1 BUF, 2/3 STALL
    bool ccpl_ = false;
    bool ep0Isel_ = false;                          // control read (IN) buffer selected
    uint16_t ep0Select_ = 0, ep0Ctrl_ = 0;
    std::vector<uint8_t> ep0Out_;                   // control write data received (reading side)
    unsigned ep0OutPos_ = 0;
    bool ep0OutReady_ = false;
    std::vector<uint8_t> ep0In_;                    // control read data written by the CPU
    bool ep0InReady_ = false;                       // IVAL: data set
    std::vector<uint8_t> ep0Sie_;
    unsigned ep0SieSent_ = 0;
    bool ep0SieFull_ = false;
    unsigned sendLen_ = 0;                          // EP0_SEND_LEN: continuous control read length
    bool ep0Zlp_ = false;                           // a zero-length packet follows the last full packet
    bool setupIsIn_ = false;
    unsigned setupLength_ = 0;
    bool autoPending_ = false;                      // automatic SET_ADDRESS / SET_CONFIGURATION: answered at the status stage
    uint8_t autoKind_ = 0;
    // endpoints 1..6
    Endpoint ep_[7];
    uint16_t cpuSelect_ = 0, cpuCtrl_ = 0;
    uint16_t dSelect_[2] = {}, dTrn_[2] = {};
    uint16_t portCtl_ = 0, portData_ = 0, drive_ = 0;
    uint16_t isoStatus_ = 0;
    uint16_t sequenceClear_ = 0;

    void setDvst(unsigned newState);
    void ctrt(unsigned stage, unsigned enableBit, bool alwaysInterrupt = false);
    void flagRdy(unsigned ep) { rdy_ |= 1u << ep; }
    uint16_t status0() const;
    uint16_t &portSelect(unsigned port);            // 0 CPU, 1 D0, 2 D1
    Endpoint *cpuEndpoint(unsigned port);
    unsigned cpuLength(unsigned port);
    uint16_t portRead(unsigned port, unsigned reg);
    void portWrite(unsigned port, unsigned reg, uint16_t v);
    uint16_t readFifo(Endpoint &e, bool octl);
    void writeFifo(Endpoint &e, uint16_t value, bool octl);
    void inValue(Endpoint &e, unsigned ep);
    void promote(unsigned ep);                      // move completed data between the CPU and bus sides
    void ep0Promote();
    void swReset();
    Res busSetup2(const uint8_t setup[8]);
    Res busIn2(unsigned ep, std::vector<uint8_t> &data);
    Res busOut2(unsigned ep, const uint8_t *data, size_t length);
    bool epEnabled(unsigned ep) const { return ep >= 1 && ep <= 6 && ep_[ep].type() != 0; }
    void log(const char *what, unsigned a, unsigned b = 0) const { if (trace) std::fprintf(stderr, "usbchip %s %04X %04X\n", what, a, b); }
};

} // namespace vemu
