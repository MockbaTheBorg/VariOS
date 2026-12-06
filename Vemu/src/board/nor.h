// The boot flash: 4 MB of 16-bit NOR (Sharp-type command set, as the updater drives it: 0xFF read array, 0x70 status,
// 0x90 identifier, 0x50 clear status, 0x40 program a word, 0x20 + 0xD0 erase a block, 0x60 + 0xD0 / 0x01 unlock / lock).
// Blocks: eight of 8 KB, then 63 of 64 KB (the updater's CFlashBios table). The file (state/roland/nor.bin) is the chip;
// programs and erases go into it at once. Operations finish at once (status 0x80).
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace vemu {

class Nor {
public:
    ~Nor();
    bool open(const std::string &file, const std::string &factory, std::string &error);     // `factory`: copied when `file` does not exist
    bool present() const { return file_ != nullptr; }
    const uint8_t *bytes() const { return data_.data(); }          // the array, for instruction fetch (valid while the chip reads as an array)
    bool read(uint32_t offset, unsigned size, uint32_t &value) const;       // false: outside the chip
    void write(uint32_t offset, uint32_t value, unsigned size);
    bool trace = false;
    static constexpr uint32_t SIZE = 0x400000;

private:
    FILE *file_ = nullptr;
    std::vector<uint8_t> data_;
    enum Mode { ARRAY, STATUS, ID } mode_ = ARRAY;
    enum Next { COMMAND, PROGRAM, ERASE, LOCK } next_ = COMMAND;
    uint8_t status_ = 0x80;
    void command(uint32_t offset, uint8_t value);
    void program(uint32_t offset, uint16_t value);
    void erase(uint32_t offset);
    void flush(uint32_t from, uint32_t length);
};

} // namespace vemu
