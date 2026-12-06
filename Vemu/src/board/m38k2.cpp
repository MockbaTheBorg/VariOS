#include "m38k2.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace vemu {

namespace {
constexpr unsigned BYTE_GAP = 400;          // cycles (2 us) before the next byte is ready
constexpr unsigned FIRST = 200;             // cycles (1 us) from a header to the first request
}

M38k2::M38k2() : memory_(0x10000, 0)
{
    static const char version[] = "1.00 M38K2 Tiny-UIPC with Hub.";
    std::memcpy(&memory_[0xFEE0], version, sizeof version - 1);
    auto pointer = [&](unsigned at, unsigned value) { memory_[at] = (uint8_t)value; memory_[at + 1] = (uint8_t)(value >> 8); };
    pointer(0x00C8, 0x0100);                // where the hub VID/PID, the interface data and the device descriptor go
    pointer(0x00CA, 0x0120);
    pointer(0x00C0, 0x0140);
    pointer(0x00CC, 0x0160);                // read by VC-1 after the interface data (what it holds is not known)
}

bool M38k2::attention(uint64_t now) const { return low_ || (pendingLow_ && now >= lowAt_); }

uint64_t M38k2::nextChange(uint64_t now) const
{
    return pendingLow_ && lowAt_ > now ? lowAt_ : ~0ull;
}

void M38k2::raise(uint64_t now, unsigned delay)
{
    pendingLow_ = true;
    lowAt_ = now + delay;
    low_ = false;
}

void M38k2::release()
{
    low_ = false;
    pendingLow_ = false;
}

void M38k2::enqueue(uint8_t channel, const std::vector<uint8_t> &data)
{
    Packet p;
    // the header the SH-4 reads: channel in bits 7-6, length - 1 below (a short channel 0 event has none of the upper bits)
    p.header = (uint8_t)(channel << 6 | ((data.size() - 1) & (channel == 2 ? 0x3F : 0x1F)));
    if (channel == 0) p.header = (uint8_t)((data.size() - 1) & 0x1F);
    p.data = data;
    queue_.push_back(std::move(p));
}

static const bool dbg0 = std::getenv("VEMU_M38") != nullptr;
#undef LOGF
#define LOGF(...) do { if (dbg0) { std::fprintf(stderr, "m38 %.4f ", (double)now / 200e6); std::fprintf(stderr, __VA_ARGS__); } } while (0)
void M38k2::toUnit(const uint8_t *packets, unsigned bytes, uint64_t now)
{
    while (bytes) {
        const unsigned n = std::min(bytes, 64u);
        enqueue(2, std::vector<uint8_t>(packets, packets + n));
        packets += n;
        bytes -= n;
    }
    LOGF("toUnit %u bytes state %d low %d pendingLow %d queue %zu hostPending %d\n", bytes, (int)state_, (int)low_, (int)pendingLow_, queue_.size(), (int)hostHeaderPending_);
    if (state_ == IDLE && !pendingLow_ && !low_) startNext(now);
}

// The host has configured the device. VariOS-8 and our bare driver take the SET_CONFIGURATION request (8 bytes, 00 09 ...).
// OS 1.07 takes any such event as a cue to read 2 bytes of chip memory at 0x0058 (command 00 58 00 02, its USB task
// 0x8C03FEA0) and acts on the first: 04 = connected (USB LED on), 05 or FF = gone (off). That byte is kept here as the bus
// state; its value on the real chip after a cable pull (05 or FF) is not known.
void M38k2::configured()
{
    memory_[BUS_STATE] = 0x04;
    enqueue(0, std::vector<uint8_t>{ 0x00, 0x09, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00 });          // SET_CONFIGURATION 1
}

void M38k2::setHost(bool present, uint64_t now)
{
    if (present == host_) return;
    host_ = present;
    if (!connected_) return;                // the program has not connected yet: the connect command decides
    if (present) configured();
    else {                                  // cable pulled: bus reset event, bus state "gone"
        memory_[BUS_STATE] = 0xFF;
        enqueue(0, std::vector<uint8_t>{ 0x05, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 });
    }
    if (state_ == IDLE && !pendingLow_ && !low_) startNext(now);
}

void M38k2::startNext(uint64_t now)
{
    if (queue_.empty() || state_ != IDLE) return;
    tx_ = std::move(queue_.front());
    queue_.pop_front();
    txAt_ = 0;
    state_ = TX_HEADER;
    status_ = 0;                            // bit 1 clear: the header at +1 is the chip's
    raise(now, FIRST);
}

static const bool dbg = std::getenv("VEMU_M38") != nullptr;

uint8_t M38k2::read(unsigned reg, uint64_t now)
{
    if (reg == 2) { LOGF("R status %02X state %d att %d\n", status_, (int)state_, (int)attention(now)); return status_; }
    if (reg == 1) {
        const uint8_t h = state_ == TX_HEADER ? tx_.header : 0;
        LOGF("R header %02X state %d\n", h, (int)state_);
        if (state_ == TX_HEADER) {
            state_ = TX_DATA;
            status_ = 0x04;                 // data follows
            release();
            raise(now, FIRST);
        }
        return h;
    }
    // data byte
    if (state_ != TX_DATA) { LOGF("R data in state %d\n", (int)state_); return 0; }
    const uint8_t b = txAt_ < tx_.data.size() ? tx_.data[txAt_] : 0;
    LOGF("R data[%zu/%zu] = %02X\n", txAt_, tx_.data.size(), b);
    txAt_++;
    release();
    if (txAt_ < tx_.data.size()) raise(now, BYTE_GAP);
    else {
        state_ = IDLE;
        status_ = 0;
        transfers++;
        if (hostHeaderPending_) { hostHeaderPending_ = false; acceptHeader(hostHeader_, now); }
        else startNext(now);
    }
    return b;
}

void M38k2::acceptHeader(uint8_t v, uint64_t now)
{
    rxHeader_ = v;
    const unsigned channel = v >> 6;
    rxLength_ = channel == 2 ? (size_t)(v & 0x3F) + 1 : channel == 0 ? (size_t)(v == 0x21 ? 0 : (v & 0x3F) + 1) : (size_t)(v & 0x1F) + 1;
    rx_.clear();
    if (rxLength_ == 0) { finishReceive(now); return; }
    state_ = RX_DATA;
    status_ = 0x02;                         // bit 1: ready for the SH-4's data
    release();
    raise(now, FIRST);
}

void M38k2::write(unsigned reg, uint8_t v, uint64_t now)
{
    if (reg == 1) {
        LOGF("W header %02X state %d\n", v, (int)state_);
        if (state_ == TX_HEADER || state_ == TX_DATA) { hostHeader_ = v; hostHeaderPending_ = true; return; }   // served after the chip's own packet
        acceptHeader(v, now);
        return;
    }
    if (reg != 0 || state_ != RX_DATA) { LOGF("W data %02X ignored in state %d\n", v, (int)state_); return; }
    rx_.push_back(v);
    release();
    if (rx_.size() < rxLength_) raise(now, BYTE_GAP);
    else finishReceive(now);
}

void M38k2::finishReceive(uint64_t now)
{
    state_ = IDLE;
    status_ = 0;
    transfers++;
    if (dbg0) { std::fprintf(stderr, "m38 %.4f rx hdr %02X:", (double)now / 200e6, rxHeader_); for (uint8_t b : rx_) std::fprintf(stderr, " %02X", b); std::fprintf(stderr, "\n"); }
    execute(rx_, rxHeader_, now);
    if (hostHeaderPending_) { hostHeaderPending_ = false; acceptHeader(hostHeader_, now); }
    else startNext(now);
}

void M38k2::execute(const std::vector<uint8_t> &d, uint8_t header, uint64_t now)
{
    const unsigned channel = header >> 6;
    if (channel == 2) {                     // USB-MIDI packets from the program
        if (fromUnit) fromUnit(d.data(), (unsigned)d.size());
        return;
    }
    if (channel != 1 || d.empty()) return;
    if (d[0] == 0x00 && d.size() >= 4) {    // read memory
        const unsigned at = d[1] | d[2] << 8, n = std::min<unsigned>(d[3] ? d[3] : 1, 32);
        std::vector<uint8_t> reply(n);
        for (unsigned i = 0; i < n; i++) reply[i] = memory_[(at + i) & 0xFFFF];
        enqueue(1, reply);
    } else if (d[0] == 0x80 && d.size() >= 3) {     // write memory
        const unsigned at = d[1] | d[2] << 8;
        for (size_t i = 3; i < d.size(); i++) memory_[(at + i - 3) & 0xFFFF] = d[i];
    } else if (d[0] == 0x81) {              // run code
        if (dbg) { std::fprintf(stderr, "m38 %.4f run:", (double)now / 200e6); for (uint8_t b : d) std::fprintf(stderr, " %02X", b); std::fprintf(stderr, "\n"); }   // the connect command makes the host configure the device
        if (d.size() >= 5 && d[1] == 0x3C && d[2] == 0xF6 && d[3] == 0x10 && d[4] == 0x60) {
            // "LDM #$F6,$10; RTS" connects (the same with 00 disconnects)
            connected_ = true;
            if (host_) configured();
        }
    }
    (void)now;
}

} // namespace vemu
