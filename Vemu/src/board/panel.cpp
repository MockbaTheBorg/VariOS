#include "panel.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace vemu {

void H8Panel::queue(const uint8_t p[4], uint64_t now)
{
    uint64_t t = std::max(now, tail_);
    for (int i = 0; i < 4; i++) {
        t += byteCycles_;
        out_.push_back({ t, p[i] });
    }
    tail_ = t;
}

void H8Panel::send(const uint8_t p[4], uint64_t now)
{
    if (p[0] == 0x94 && (p[1] == 0x10 || p[1] == 0x18 || p[1] == 0x20)) knob((p[1] >> 3) - 2, p[2], p[3], now);
    else queue(p, now);
}

// Analog inputs 5, 6, 7 are C1, C2, C3; 0x0D/0x15, 0x0E/0x16, 0x0F/0x17 are the same knobs' other two channels (captured on the
// unit under VariOS-8: three packets with the same value, about 5 ms apart). The program says with F4 which ids it wants.
void H8Panel::knob(unsigned index, uint8_t lo, uint8_t hi, uint64_t now)
{
    bool any = false;
    for (unsigned sub = 0; sub < 3; sub++) {
        const int id = inputId_[5 + index + 8 * sub];
        if (id < 0) continue;
        const uint8_t p[4] = { 0x94, (uint8_t)id, lo, hi };
        queue(p, any ? now + 1000000 * sub : now);
        any = true;
    }
    if (!any) {                                     // no F4 seen yet: the VariOS-8 id
        const uint8_t p[4] = { 0x94, (uint8_t)((index + 2) << 3), lo, hi };
        queue(p, now);
    }
}

void H8Panel::powerUp(uint64_t now, const std::vector<uint8_t> &held)
{
    // what the H8 sends by itself (boot traffic captured in RAM.BIN): its firmware version and build date
    static const uint8_t hello[][4] = { { 0xB0, 0x02, 0x01, 0x00 }, { 0xB1, 0x02, 0x09, 0x1B } };
    // Held keys come first and early: the loader reads its key bitmap about 18 ms after power-on.
    tail_ = now + (held.empty() ? 2000000 : 1000000);   // 10 ms (5 ms with keys held) after power-on
    for (uint8_t k : held) press(k >> 4, k & 15, true, now);
    for (const auto &p : hello) queue(p, now);
    announced_ = true;
}

void H8Panel::fromHost(uint8_t byte, uint64_t now)
{
    if (byte >= 0x90 && have_ != 0) have_ = 0;      // a command byte starts a packet
    if (have_ == 0 && byte < 0x90) return;          // stray byte
    packet_[have_++] = byte;
    if (have_ < 4) return;
    have_ = 0;
    packetsFromHost++;
    const uint8_t c = packet_[0];
    static const bool trace = std::getenv("VEMU_PANEL") != nullptr;
    if (trace) std::fprintf(stderr, "h8 <- %02X %02X %02X %02X  t %.3f\n", c, packet_[1], packet_[2], packet_[3], (double)now / 200e6);
    if (c == 0xFC) {                                // "switch to 208,333 baud": the SH-4 sets its own BRR next
        announced_ = true;
    } else if (c == 0xF4 && packet_[1] < 64) {      // F4 raw id: the id this input is reported with
        inputId_[packet_[1]] = packet_[2];
    } else if (c == 0x97) {
        leds.push_back({ packet_[1], packet_[2], packet_[3] });
        uint8_t &v = ledValue[(packet_[1] & 15) << 4 | (packet_[2] & 15)];
        if (v != packet_[3]) ledChanges[(packet_[1] & 15) << 4 | (packet_[2] & 15)]++;
        v = packet_[3];
        static const bool dbg = std::getenv("VEMU_LEDS") != nullptr;
        if (dbg) std::fprintf(stderr, "led %02X %02X %02X  t %.3f\n", packet_[1], packet_[2], packet_[3], (double)now / 200e6);
        if (leds.size() > 256) leds.erase(leds.begin(), leds.begin() + 128);
    } else if (c == 0xF0 && packet_[1] == 0x00) {   // the last init packet: the H8 starts reporting
        configured = true;
        static const uint8_t status[][4] = { { 0xB2, 0x00, 0x0F, 0x0F }, { 0xB2, 0x01, 0x0F, 0x0F } };
        for (const auto &p : status) queue(p, now);
        static const uint8_t knobs[] = { 0x06, 0x08, 0x07, 0x09, 0x0A };
        for (uint8_t ch : knobs) {
            const uint8_t p[4] = { 0x94, ch, 0x3F, 0x07 };      // mid position
            queue(p, now);
        }
    }
}

bool H8Panel::toHost(uint64_t now, uint8_t &byte)
{
    if (out_.empty() || out_.front().at > now) return false;
    byte = out_.front().byte;
    static const bool trace = std::getenv("VEMU_PANEL") != nullptr;
    if (trace) std::fprintf(stderr, "h8 -> %02X  t %.4f\n", byte, (double)now / 200e6);
    out_.pop_front();
    return true;
}

unsigned H8Panel::ready(uint64_t now) const
{
    unsigned n = 0;
    for (const auto &t : out_) { if (t.at > now) break; n++; }
    return n;
}

uint64_t H8Panel::nextByte() const { return out_.empty() ? ~0ull : out_.front().at; }

void H8Panel::press(uint8_t a, uint8_t b, bool down, uint64_t now)
{
    const uint8_t p[4] = { (uint8_t)(down ? 0x91 : 0x90), a, b, 0 };
    queue(p, now);
}

} // namespace vemu
