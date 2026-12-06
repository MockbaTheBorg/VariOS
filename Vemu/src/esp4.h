// The effects chip: host port as the SH-4 sees it (0xB0000000, same layout as the ESP's own 14-bit byte bus)
// and one 44.1 kHz frame at a time. The chip itself is third_party/esp.
#pragma once

#include <cstdint>
#include <memory>

namespace vemu {

class Esp4 {
public:
    static constexpr unsigned GRAM = 256;
    Esp4();
    ~Esp4();
    void write(uint32_t offset, uint8_t value);     // offset in area 4
    uint8_t read(uint32_t offset) const;            // the busy flag is always clear
    bool running() const;                           // a program has been written
    // One sample: the inputs go to the given GRAM slots, the program runs, every slot in `out` is read.
    void frame(const int32_t *in, const uint8_t *inSlot, unsigned nin, int32_t *out, const uint8_t *outSlot, unsigned nout);
    int32_t gram(unsigned slot) const;              // a GRAM slot as the last frame left it (debug)
    uint32_t program(unsigned word) const;          // program RAM, for tests
    uint8_t config(unsigned n) const;               // register 0x2000 + n, for tests

private:
    struct Chip;
    std::unique_ptr<Chip> chip_;
    bool programmed_ = false;
    uint8_t staged_[4] = {};
    const bool log_;                                // VEMU_ESPLOG set: every host transaction on stderr
};

} // namespace vemu
