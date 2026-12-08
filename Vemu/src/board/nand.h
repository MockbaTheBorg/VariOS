// The internal flash: a 32 MB SmartMedia-type NAND chip (512-byte pages with 16 spare bytes, 32 pages a block, 2048
// blocks in two zones) wired to the SH-4 as in the loader's driver: data port 0xB2000000 (area 4), control latch
// 0xB3000000 (bit 2 = CLE, bit 0 = ALE), ready / busy on PDTRA bit 14. The only file is the logical image of the drive
// (64,000 sectors, state/roland/nand.img): the chip's pages (CIS, spare areas, ECC) are made from it as they are read, and
// a program writes its data back into it, found through the block address field the firmware puts in the spare area.
// Erasing a block only unmaps it, so a block moved by the firmware's translation layer comes back at its old place after
// a power-off, with the newest data.
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace vemu {

class Nand {
public:
    bool open(const std::string &logicalImage, std::string &error);
    ~Nand();
    bool present() const { return file_ != nullptr; }
    void control(uint8_t value);                    // write to the control latch
    void write(uint8_t byte);                       // write to the data port
    uint8_t read();                                 // read from the data port
    bool trace = false;

    static constexpr unsigned PAGE = 512, SPARE = 16, PAGES = 32, BLOCKS = 2048;

private:
    FILE *file_ = nullptr;
    void store(uint32_t page, const uint8_t *data);
    uint8_t ctl_ = 0;
    enum Mode { IDLE, READ, ID, STATUS, PROGRAM, ERASE } mode_ = IDLE;
    uint8_t command_ = 0;
    uint8_t address_[4] = {};
    unsigned addressBytes_ = 0;
    uint32_t page_ = 0;                             // the page the address selects
    unsigned column_ = 0;                           // next byte in the 528-byte page
    unsigned area_ = 0;                             // 0: first half, 1: second half, 2: spare (the command's start of the column)
    uint8_t buffer_[PAGE + SPARE] = {};
    uint8_t status_ = 0xC0;
    unsigned idPosition_ = 0;
    void load(uint32_t page);
    std::vector<uint8_t> logical_;
    int lba_[BLOCKS];                               // logical block (zone * 1000 + n) of a physical block, -1: erased or none
    uint32_t valid_[BLOCKS];                        // pages of the block programmed since it was mapped
    void build(uint32_t page, uint8_t *out) const;
    void startAddress();
    void finishAddress();
};

} // namespace vemu
