#include "esp4.h"
#include "esp.h"

#include <cstdio>
#include <cstdlib>

namespace vemu {

// 17: the VariOS's delay RAM is 128 K words (docs/effects.md: Roland's factory ERAM test wraps at 0x20000, and no
// VariOS-8 effect program uses an offset above 0x1FFFF). The ESP itself forms 19-bit addresses.
// The dispatcher compiles the program to host code in the background and interprets it until that is ready
// (VEMU_ESP_INTERPRET=1: interpret only; both give the same output).
#ifndef VEMU_ERAM_BITS
#define VEMU_ERAM_BITS 17
#endif
struct Esp4::Chip { esp::Dispatcher<VEMU_ERAM_BITS> core; };

Esp4::Esp4() : chip_(new Chip), log_(std::getenv("VEMU_ESPLOG") != nullptr)
{
    chip_->core.setExternalClockPresent(true);      // the DSP clock comes from the board
    if (std::getenv("VEMU_ESP_INTERPRET")) chip_->core.setEngine(esp::Engine::Interpreter);
}

Esp4::~Esp4()
{
    if (std::getenv("VEMU_ESP_STATS")) {
        const auto &st = chip_->core.statistics();
        std::fprintf(stderr, "esp: native %llu, interpreted %llu, compiles %llu, adopted %llu, failed %llu\n",
                     (unsigned long long)st.native, (unsigned long long)st.interpreted, (unsigned long long)st.compiles,
                     (unsigned long long)st.adopted, (unsigned long long)st.failed);
    }
}

void Esp4::write(uint32_t offset, uint8_t value)
{
    offset &= 0x3FFF;
    if (offset < 0x2000 && value) programmed_ = true;
    if (log_ && offset >= 0x2000 && offset < 0x2008)    // configuration registers: "espreg R V"
        std::fprintf(stderr, "espreg %u %02X\n", offset - 0x2000, value);
    if (offset < 0x2000) {
        staged_[offset & 3] = value;
        if (log_ && (offset & 3) == 3)              // one host transaction: mode, word address, data
            std::fprintf(stderr, "esp %02X %03X %02X%02X%02X%02X\n", chip_->core.config(3), offset >> 2, staged_[3],
                         staged_[2], staged_[1], staged_[0]);
    }
    chip_->core.hostWrite(offset, value);
}

uint8_t Esp4::read(uint32_t offset) const
{
    offset &= 0x3FFF;
    if (offset >= 0x2000) return 0;                 // 0x2003 bit 7 = busy
    return chip_->core.hostRead(offset);
}

// Register 0x2002 bit 7 is the chip's clock enable (VariOS-8 leaves it set); the interpreter looks at it itself.
bool Esp4::running() const { return programmed_; }

void Esp4::frame(const int32_t *in, const uint8_t *inSlot, unsigned nin, int32_t *out, const uint8_t *outSlot,
                 unsigned nout)
{
    auto &core = chip_->core;
    auto &rt = core.runtime();
    for (unsigned i = 0; i < nin; i++) rt.writeGram(in[i], inSlot[i]);
    core.runProgram();
    core.sync();
    core.drainDintEdges();
    for (unsigned i = 0; i < nout; i++) out[i] = rt.readGram(outSlot[i]);
}

int32_t Esp4::gram(unsigned slot) const { return chip_->core.runtime().readGram(slot & 255); }

uint8_t Esp4::config(unsigned n) const { return chip_->core.config(n); }

uint32_t Esp4::program(unsigned word) const { return chip_->core.interpreter().wordAt(word & 0x7FF); }

} // namespace vemu
