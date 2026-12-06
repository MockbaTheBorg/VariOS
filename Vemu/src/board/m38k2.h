// The USB MIDI chip (Mitsubishi M38K2 "Tiny-UIPC with Hub"), as the SH-4 sees it at 0xB1000000-02 plus the ready
// line PDTRA bit 11 and the interrupt IRL2. Written from the driver (VariOS-8 0x8C1C7C00-0x8C1C9AC0, docs/bare/usb.md),
// not from a data sheet: one transfer is a header byte at +1 (channel in bits 7-6, length in the rest) and the data
// bytes at +0, each byte paced by the ready line. Time is the board's cycle count (200 MHz).
#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <vector>

namespace vemu {

class M38k2 {
public:
    M38k2();

    uint8_t read(unsigned reg, uint64_t now);
    void write(unsigned reg, uint8_t value, uint64_t now);
    bool attention(uint64_t now) const;             // the line the SH-4 sees low (PDTRA bit 11 = 0) and as IRL2
    uint64_t nextChange(uint64_t now) const;        // when attention will change, ~0 when it will not

    // USB-MIDI event packets (4 bytes each, cable in the high nibble of byte 0) for the SH-4; a program writes its own
    // through the callback
    void toUnit(const uint8_t *packets, unsigned bytes, uint64_t now);
    std::function<void(const uint8_t *packets, unsigned bytes)> fromUnit;
    bool connected() const { return connected_; }
    // Whether a USB host is on the bus. With none, the program is not told that the bus is configured (so it keeps its USB LED
    // off); a host that arrives gets SET_CONFIGURATION, one that leaves gets a bus reset (docs/bare/usb.md). Default: present.
    void setHost(bool present, uint64_t now);
    // bytes the chip still holds for the SH-4: the host (a PC) may send a new USB packet only when its small buffer has room
    unsigned pendingBytes() const
    {
        unsigned n = 0;
        for (const auto &p : queue_) n += (unsigned)p.data.size();
        if (state_ == TX_HEADER || state_ == TX_DATA) n += (unsigned)tx_.data.size() - (state_ == TX_DATA && txAt_ < tx_.data.size() ? (unsigned)txAt_ : 0u);
        return n;
    }
    uint64_t transfers = 0;                         // packets that went either way

private:
    struct Packet { uint8_t header; std::vector<uint8_t> data; };
    enum State { IDLE, TX_HEADER, TX_DATA, RX_DATA } state_ = IDLE;
    std::vector<uint8_t> memory_;
    std::deque<Packet> queue_;                      // to the SH-4
    Packet tx_;                                     // the one in transit
    size_t txAt_ = 0;
    uint8_t rxHeader_ = 0;
    std::vector<uint8_t> rx_;
    size_t rxLength_ = 0;
    bool low_ = false;                              // attention asserted
    uint64_t lowAt_ = 0;                            // when it is asserted next
    bool pendingLow_ = false;
    uint8_t status_ = 0;
    bool connected_ = false;
    bool host_ = true;
    bool hostHeaderPending_ = false;                // the SH-4 wrote its header while the chip was sending its own
    uint8_t hostHeader_ = 0;
    void acceptHeader(uint8_t v, uint64_t now);

    void raise(uint64_t now, unsigned delayCycles);
    void release();
    void finishReceive(uint64_t now);
    void execute(const std::vector<uint8_t> &data, uint8_t header, uint64_t now);
    void startNext(uint64_t now);
    static constexpr unsigned BUS_STATE = 0x0058;   // chip memory: 04 configured, FF gone (read by OS 1.07)
    void configured();                              // the host configured the device: the events the programs take
    void enqueue(uint8_t channel, const std::vector<uint8_t> &data);
};

} // namespace vemu
