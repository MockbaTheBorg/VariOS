// The 24C32-style I2C EEPROM (device address 0xA0, two address bytes) that the firmware bit-bangs on port B: SCL = PB0, SDA = PB1
// (docs/hardware.md). It holds the serial number and the USB driver mode (byte 0x38).
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>

namespace vemu {

class Eeprom {
public:
    uint8_t mem[4096];
    std::function<void()> changed;                          // called after a write transaction ends (the memory is stored then)
    Eeprom() { std::memset(mem, 0xFF, sizeof mem); mem[0x38] = 0; }

    // the lines as the master drives them (sda true = released or high)
    void lines(bool scl, bool sda)
    {
        if (scl && scl_ && sda != sda_) {                   // SDA moves while SCL is high
            if (debug_) std::fprintf(stderr, "eeprom %s\n", sda ? "STOP" : "START");
            if (!sda) { mode_ = ADDR; bits_ = 0; shift_ = 0; phase_ = false; out_ = true; }       // START
            else { if (dirty_ && changed) changed(); dirty_ = false; mode_ = IDLE; out_ = true; }                  // STOP
        } else if (scl && !scl_) {
            rising(sda);
        } else if (!scl && scl_) {
            falling();
        }
        scl_ = scl;
        sda_ = sda;
    }
    bool drive() const { return out_; }                     // false = the chip pulls SDA low

private:
    enum { IDLE, ADDR, WORDHI, WORDLO, WRITE, READ } mode_ = IDLE;
    bool dirty_ = false, scl_ = true, sda_ = true, out_ = true, phase_ = false, masterAck_ = false, first_ = false;
    unsigned bits_ = 0;
    bool debug_ = std::getenv("VEMU_EEPROM") != nullptr;
    uint8_t shift_ = 0, current_ = 0;
    uint16_t pointer_ = 0;

    void rising(bool sda)
    {
        if (mode_ == IDLE) return;
        if (!phase_) { if (mode_ != READ) { shift_ = (uint8_t)(shift_ << 1 | sda); bits_++; } }
        else if (mode_ == READ) masterAck_ = !sda;
    }
    void received(uint8_t b)
    {
        if (debug_) std::fprintf(stderr, "eeprom byte %02X (mode %d)\n", b, (int)mode_);
        switch (mode_) {
        case ADDR:
            if ((b >> 1) != 0x50) mode_ = IDLE;
            else if (b & 1) { mode_ = READ; first_ = true; }
            else mode_ = WORDHI;
            break;
        case WORDHI: pointer_ = (uint16_t)(b << 8); mode_ = WORDLO; break;
        case WORDLO: pointer_ = (uint16_t)((pointer_ & 0xFF00) | b); mode_ = WRITE; break;
        case WRITE: if (mem[pointer_ & 4095] != b) dirty_ = true; mem[pointer_ & 4095] = b; pointer_ = (uint16_t)((pointer_ & ~31) | ((pointer_ + 1) & 31)); break;
        default: break;
        }
    }
    void falling()
    {
        if (mode_ == IDLE) return;
        if (!phase_) {
            if (mode_ != READ && bits_ == 8) {
                received(shift_);
                if (mode_ != IDLE) { out_ = false; phase_ = true; }
                bits_ = 0;
                shift_ = 0;
            } else if (mode_ == READ) {
                if (bits_ < 8) { out_ = (current_ >> (7 - bits_)) & 1; bits_++; }
                else { out_ = true; phase_ = true; }
            }
        } else {
            out_ = true;
            phase_ = false;
            if (mode_ == READ) {
                if (first_ || masterAck_) {
                    first_ = false;
                    current_ = mem[pointer_++ & 4095];
                    out_ = current_ >> 7 & 1;
                    bits_ = 1;
                } else mode_ = IDLE;
            }
        }
    }
};

} // namespace vemu
