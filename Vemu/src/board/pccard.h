// The PC card slot (area 5 or 6, PCMCIA): a card whose CIS says "CompactFlash ATA", and the card's ATA task file, backed
// by an image file (tools/mkcard.py builds one from a folder). Memory mapped mode: the task file at offset 0-15 of the
// common memory window, the data port also at 0x400-0x7FF.
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace vemu {

class PcCard {
public:
    ~PcCard();
    bool open(const std::string &imagePath, std::string &error);
    bool present() const { return file_ != nullptr; }
    uint32_t read(uint32_t space, uint32_t offset, unsigned size);
    void write(uint32_t space, uint32_t offset, uint32_t value, unsigned size);
    enum { ATTRIBUTE = 0, COMMON = 1, IO = 2 };

    uint64_t sectorsRead = 0, sectorsWritten = 0;
    bool trace = false;

private:
    FILE *file_ = nullptr;
    uint64_t sectors_ = 0;
    std::vector<uint8_t> cis_;
    uint8_t cor_ = 0;                       // configuration option register (attribute 0x200)
    uint8_t features_ = 0, count_ = 0, lba_[4] = {}, status_ = 0x50, error_ = 0, control_ = 0;
    uint8_t buffer_[512 * 256] = {};        // up to 256 sectors in one command
    unsigned position_ = 0, length_ = 0;    // bytes of the buffer handed over / expected
    uint32_t writeAt_ = 0;
    uint8_t command_ = 0;
    unsigned remaining_ = 0;                // sectors still to go in a multi-sector command
    unsigned block_ = 1;                    // sectors per block (SET MULTIPLE)

    void execute(uint8_t command);
    uint64_t lba() const { return lba_[0] | lba_[1] << 8 | lba_[2] << 16 | (uint64_t)(lba_[3] & 15) << 24; }
    void startRead();
    void identify();
    uint32_t dataRead(unsigned size);
    void dataWrite(uint32_t value, unsigned size);
};

} // namespace vemu
