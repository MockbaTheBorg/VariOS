#include "nand.h"

#include <cstdio>
#include <cstring>

namespace vemu {

namespace {

// 512 bytes of the CIS (card information structure) of a SmartMedia card and the identify page after it: 500 cylinders,
// 4 heads, 32 sectors = 64,000 sectors.
void cisPage(uint8_t *p)
{
    static const uint8_t cis[] = { 0x01, 0x03, 0xD9, 0x01, 0xFF, 0x18, 0x02, 0xDF, 0x01, 0x20, 0x04, 0x00, 0x00, 0x00, 0x00, 0x21, 0x02,
        0x04, 0x01, 0x22, 0x02, 0x01, 0x01, 0x22, 0x03, 0x02, 0x04, 0x07, 0x1A, 0x05, 0x01, 0x03, 0x00, 0x02, 0x0F, 0x1B, 0x08, 0xC0,
        0xC0, 0xA1, 0x01, 0x55, 0x08, 0x00, 0x20, 0x1B, 0x0A, 0xC1, 0x41, 0x99, 0x01, 0x55, 0x64, 0xF0, 0xFF, 0xFF, 0x20, 0x1B, 0x0C,
        0x82, 0x41, 0x18, 0xEA, 0x61, 0xF0, 0x01, 0x07, 0xF6, 0x01, 0xEE, 0x1E, 0x00, 0x1C, 0x00 };
    std::memset(p, 0, 512);
    std::memcpy(p, cis, sizeof cis);
}

void identifyPage(uint8_t *p)
{
    std::memset(p, 0, 512);
    auto word = [p](unsigned n, unsigned v) { p[2 * n] = (uint8_t)v; p[2 * n + 1] = (uint8_t)(v >> 8); };
    word(0, 0x848A);                        // removable, CompactFlash-type ATA device
    word(1, 500);
    word(3, 4);
    word(6, 32);
    word(57, 64000 & 0xFFFF);
    word(58, 64000 >> 16);
    const char *model = "SmartMedia";
    for (unsigned i = 0; model[i]; i += 2) { p[2 * (27 + i / 2)] = (uint8_t)model[i + 1]; p[2 * (27 + i / 2) + 1] = (uint8_t)model[i]; }
}

const uint8_t ECC_TABLE[256] = { 0x00, 0x55, 0x56, 0x03, 0x59, 0x0C, 0x0F, 0x5A, 0x5A, 0x0F, 0x0C, 0x59, 0x03, 0x56, 0x55, 0x00, 0x65, 0x30, 0x33, 0x66, 0x3C, 0x69, 0x6A, 0x3F, 0x3F, 0x6A, 0x69, 0x3C, 0x66, 0x33, 0x30, 0x65, 0x66, 0x33, 0x30, 0x65, 0x3F, 0x6A, 0x69, 0x3C, 0x3C, 0x69, 0x6A, 0x3F, 0x65, 0x30, 0x33, 0x66, 0x03, 0x56, 0x55, 0x00, 0x5A, 0x0F, 0x0C, 0x59, 0x59, 0x0C, 0x0F, 0x5A, 0x00, 0x55, 0x56, 0x03, 0x69, 0x3C, 0x3F, 0x6A, 0x30, 0x65, 0x66, 0x33, 0x33, 0x66, 0x65, 0x30, 0x6A, 0x3F, 0x3C, 0x69, 0x0C, 0x59, 0x5A, 0x0F, 0x55, 0x00, 0x03, 0x56, 0x56, 0x03, 0x00, 0x55, 0x0F, 0x5A, 0x59, 0x0C, 0x0F, 0x5A, 0x59, 0x0C, 0x56, 0x03, 0x00, 0x55, 0x55, 0x00, 0x03, 0x56, 0x0C, 0x59, 0x5A, 0x0F, 0x6A, 0x3F, 0x3C, 0x69, 0x33, 0x66, 0x65, 0x30, 0x30, 0x65, 0x66, 0x33, 0x69, 0x3C, 0x3F, 0x6A, 0x6A, 0x3F, 0x3C, 0x69, 0x33, 0x66, 0x65, 0x30, 0x30, 0x65, 0x66, 0x33, 0x69, 0x3C, 0x3F, 0x6A, 0x0F, 0x5A, 0x59, 0x0C, 0x56, 0x03, 0x00, 0x55, 0x55, 0x00, 0x03, 0x56, 0x0C, 0x59, 0x5A, 0x0F, 0x0C, 0x59, 0x5A, 0x0F, 0x55, 0x00, 0x03, 0x56, 0x56, 0x03, 0x00, 0x55, 0x0F, 0x5A, 0x59, 0x0C, 0x69, 0x3C, 0x3F, 0x6A, 0x30, 0x65, 0x66, 0x33, 0x33, 0x66, 0x65, 0x30, 0x6A, 0x3F, 0x3C, 0x69, 0x03, 0x56, 0x55, 0x00, 0x5A, 0x0F, 0x0C, 0x59, 0x59, 0x0C, 0x0F, 0x5A, 0x00, 0x55, 0x56, 0x03, 0x66, 0x33, 0x30, 0x65, 0x3F, 0x6A, 0x69, 0x3C, 0x3C, 0x69, 0x6A, 0x3F, 0x65, 0x30, 0x33, 0x66, 0x65, 0x30, 0x33, 0x66, 0x3C, 0x69, 0x6A, 0x3F, 0x3F, 0x6A, 0x69, 0x3C, 0x66, 0x33, 0x30, 0x65, 0x00, 0x55, 0x56, 0x03, 0x59, 0x0C, 0x0F, 0x5A, 0x5A, 0x0F, 0x0C, 0x59, 0x03, 0x56, 0x55, 0x00 };

// the 3-byte error correction code of 256 bytes, as the firmware computes it (and as Linux's nand_ecc.c of the 2.6 days)
void ecc256(const uint8_t *data, uint8_t *code)
{
    uint8_t reg1 = 0, reg2 = 0, reg3 = 0;
    for (unsigned j = 0; j < 256; j++) {
        const uint8_t idx = ECC_TABLE[data[j]];
        reg1 ^= idx & 0x3F;
        if (idx & 0x40) { reg3 ^= (uint8_t)j; reg2 ^= (uint8_t)~j; }
    }
    uint8_t tmp1 = (reg3 & 0x80) | (reg2 & 0x80) >> 1 | (reg3 & 0x40) >> 1 | (reg2 & 0x40) >> 2 | (reg3 & 0x20) >> 2 |
                   (reg2 & 0x20) >> 3 | (reg3 & 0x10) >> 3 | (reg2 & 0x10) >> 4;
    uint8_t tmp2 = (reg3 & 0x08) << 4 | (reg2 & 0x08) << 3 | (reg3 & 0x04) << 3 | (reg2 & 0x04) << 2 | (reg3 & 0x02) << 2 |
                   (reg2 & 0x02) << 1 | (reg3 & 0x01) << 1 | (reg2 & 0x01);
    code[0] = (uint8_t)~tmp2;
    code[1] = (uint8_t)~tmp1;
    code[2] = (uint8_t)(((uint8_t)~reg1) << 2 | 0x03);
}

uint16_t addressField(unsigned lba)
{
    unsigned v = 0x1000 | lba << 1;
    unsigned ones = 0;
    for (unsigned x = v; x; x >>= 1) ones += x & 1;
    return (uint16_t)(v | (ones & 1));
}

} // namespace

Nand::~Nand() { if (file_) std::fclose(file_); }

bool Nand::open(const std::string &logicalImage, std::string &error)
{
    file_ = std::fopen(logicalImage.c_str(), "r+b");
    if (!file_) { error = "cannot open " + logicalImage; return false; }
    logical_.resize(2000ull * PAGES * PAGE);
    if (std::fread(logical_.data(), 1, logical_.size(), file_) != logical_.size()) {
        std::fclose(file_);
        file_ = nullptr;
        error = logicalImage + ": not 32,768,000 bytes";
        return false;
    }
    for (unsigned b = 0; b < BLOCKS; b++) {
        const unsigned zone = b / 1024;
        const int n = zone == 0 ? (int)b - 1 : (int)(b % 1024);      // zone 0 starts with the CIS block
        lba_[b] = (b == 0 || n < 0 || n >= 1000) ? -1 : (int)(zone * 1000) + n;
        valid_[b] = 0xFFFFFFFFu;
    }
    return true;
}

void Nand::build(uint32_t page, uint8_t *out) const
{
    std::memset(out, 0xFF, PAGE + SPARE);
    const unsigned block = page / PAGES, inBlock = page % PAGES;
    if (block == 0) {                                   // the card information block
        if (inBlock == 0) cisPage(out);
        else if (inBlock == 1) identifyPage(out);
        return;
    }
    const int lba = lba_[block];
    if (lba < 0 || !(valid_[block] >> inBlock & 1)) return;      // erased
    std::memcpy(out, &logical_[((size_t)lba * PAGES + inBlock) * PAGE], PAGE);
    const uint16_t field = addressField((unsigned)lba % 1000);
    uint8_t *spare = out + PAGE;
    spare[6] = spare[11] = (uint8_t)(field >> 8);
    spare[7] = spare[12] = (uint8_t)field;
    ecc256(out, spare + 13);                            // the first 256 bytes: bytes 13-15, the second: 8-10
    ecc256(out + 256, spare + 8);
}

void Nand::load(uint32_t page)
{
    if (page >= BLOCKS * PAGES) std::memset(buffer_, 0xFF, sizeof buffer_);
    else build(page, buffer_);
}

// a program: the data goes into the logical image at the block named by the address field of the spare area
void Nand::store(uint32_t page, const uint8_t *data)
{
    if (page >= BLOCKS * PAGES || page < PAGES) return;
    const unsigned block = page / PAGES, inBlock = page % PAGES, zone = block / 1024;
    const uint16_t field = (uint16_t)(data[PAGE + 6] << 8 | data[PAGE + 7]);
    if (field != 0xFFFF && (field & 0x1000)) lba_[block] = (int)(zone * 1000) + (int)((field >> 1) & 0x3FF) % 1000;
    if (lba_[block] < 0) return;
    uint8_t *to = &logical_[((size_t)lba_[block] * PAGES + inBlock) * PAGE];
    for (unsigned i = 0; i < PAGE; i++) to[i] &= data[i];
    if (!(valid_[block] >> inBlock & 1)) std::memcpy(to, data, PAGE);       // first program after an erase
    valid_[block] |= 1u << inBlock;
    std::fseek(file_, (long)((size_t)lba_[block] * PAGES + inBlock) * PAGE, SEEK_SET);
    std::fwrite(to, 1, PAGE, file_);
    std::fflush(file_);
}

void Nand::control(uint8_t value) { if (trace && value != ctl_) std::fprintf(stderr, "nand ctl %02X\n", value); ctl_ = value; }

void Nand::startAddress() { addressBytes_ = 0; std::memset(address_, 0, sizeof address_); }

// 3 address cycles for a 32 MB chip: column, page (block * 32 + page) low and high
void Nand::finishAddress()
{
    if (command_ == 0x00 || command_ == 0x01 || command_ == 0x50 || command_ == 0x80) {
        page_ = address_[1] | (uint32_t)address_[2] << 8;
        column_ = address_[0];
        area_ = command_ == 0x50 ? 2 : command_ == 0x01 ? 1 : 0;
        if (command_ != 0x80) { load(page_); mode_ = READ; }
        else { std::memset(buffer_, 0xFF, sizeof buffer_); mode_ = PROGRAM; }
        if (area_ == 1) column_ += 256;
        if (area_ == 2) column_ = PAGE + (address_[0] & 15);
    } else if (command_ == 0x60) {
        page_ = address_[0] | (uint32_t)address_[1] << 8;
        mode_ = ERASE;
    } else if (command_ == 0x90) {
        mode_ = ID;
        idPosition_ = 0;
    }
}

void Nand::write(uint8_t byte)
{
    const bool cle = ctl_ & 4, ale = ctl_ & 1;
    if (trace) std::fprintf(stderr, "nand %s %02X\n", cle ? "cmd" : ale ? "addr" : "data", byte);
    if (cle) {
        if (byte == 0x00 || byte == 0x01 || byte == 0x50 || byte == 0x80 || byte == 0x60 || byte == 0x90) {
            command_ = byte;
            startAddress();
            if (byte == 0x00 || byte == 0x01 || byte == 0x50) mode_ = IDLE;
        } else if (byte == 0xFF) {
            mode_ = IDLE;
            status_ = 0xC0;
        } else if (byte == 0x70) {
            mode_ = STATUS;
        } else if (byte == 0x10 && mode_ == PROGRAM) {                   // confirm: the page goes into the changes
            store(page_, buffer_);
            status_ = 0xC0;
            mode_ = IDLE;
        } else if (byte == 0xD0 && mode_ == ERASE) {                     // confirm: the block is erased
            const uint32_t first = page_ & ~(PAGES - 1);
            if (first >= PAGES && first < BLOCKS * PAGES) { lba_[first / PAGES] = -1; valid_[first / PAGES] = 0; }
            status_ = 0xC0;
            mode_ = IDLE;
        }
        return;
    }
    if (ale) {
        if (addressBytes_ < 4) address_[addressBytes_++] = byte;
        // reads and programs have three cycles, an erase two, the identification one
        const unsigned need = command_ == 0x60 ? 2 : command_ == 0x90 ? 1 : 3;
        if (addressBytes_ == need) {
            finishAddress();
        }
        return;
    }
    if (mode_ == PROGRAM && column_ < sizeof buffer_) buffer_[column_++] = byte;
}

uint8_t Nand::read()
{
    if (mode_ == STATUS) return status_;
    if (mode_ == ID) { static const uint8_t id[] = { 0x98, 0x75, 0xA5, 0xBA }; return id[idPosition_++ & 3]; }
    if (mode_ == READ) {
        if (column_ >= sizeof buffer_) { page_++; load(page_); column_ = 0; }       // the page after, as the chip does when the read goes on
        return buffer_[column_++];
    }
    return 0xFF;
}

} // namespace vemu
