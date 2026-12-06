#include "nor.h"

#include <cstdio>
#include <cstring>

namespace vemu {

Nor::~Nor() { if (file_) std::fclose(file_); }

bool Nor::open(const std::string &file, const std::string &factory, std::string &error)
{
    file_ = std::fopen(file.c_str(), "r+b");
    if (!file_) {
        FILE *f = std::fopen(factory.c_str(), "rb");
        if (!f) { error = "cannot read " + factory; return false; }
        data_.assign(SIZE, 0xFF);
        const size_t got = std::fread(data_.data(), 1, SIZE, f);
        std::fclose(f);
        if (got != SIZE) { error = factory + ": not 4 MB"; return false; }
        file_ = std::fopen(file.c_str(), "w+b");
        if (!file_) { error = "cannot write " + file; return false; }
        std::fwrite(data_.data(), 1, SIZE, file_);
        std::fflush(file_);
        return true;
    }
    data_.assign(SIZE, 0xFF);
    if (std::fread(data_.data(), 1, SIZE, file_) != SIZE) {
        std::fclose(file_);
        file_ = nullptr;
        error = file + ": not 4 MB";
        return false;
    }
    return true;
}

bool Nor::read(uint32_t offset, unsigned size, uint32_t &value) const
{
    if (offset >= SIZE) return false;
    value = 0;
    for (unsigned i = 0; i < size; i += 2) {
        const uint32_t a = (offset & ~(size - 1)) + i;
        uint16_t w;
        if (mode_ == STATUS) w = status_;
        else if (mode_ == ID) w = a == 0 ? 0x00B0 : a == 2 ? 0x00B5 : 0;      // Sharp; the device code is a guess (the updater checks only the maker)
        else w = (uint16_t)(data_[a] | data_[a + 1] << 8);
        value |= (uint32_t)w << (8 * i);
    }
    if (size == 1) value = mode_ == ARRAY ? data_[offset] : (offset & 1 ? 0 : (mode_ == STATUS ? status_ : offset == 0 ? 0xB0 : 0xB5));
    return true;
}

void Nor::flush(uint32_t from, uint32_t length)
{
    std::fseek(file_, (long)from, SEEK_SET);
    std::fwrite(&data_[from], 1, length, file_);
    std::fflush(file_);
}

void Nor::program(uint32_t offset, uint16_t value)
{
    const uint32_t a = offset & ~1u;
    const uint16_t old = (uint16_t)(data_[a] | data_[a + 1] << 8);
    if (value & ~old) status_ |= 0x10;                  // a bit cannot go from 0 to 1: program error
    const uint16_t now = old & value;
    data_[a] = (uint8_t)now;
    data_[a + 1] = (uint8_t)(now >> 8);
    flush(a, 2);
}

void Nor::erase(uint32_t offset)
{
    uint32_t first, length;
    if (offset < 0x10000) { first = offset & ~0x1FFFu; length = 0x2000; }
    else { first = offset & ~0xFFFFu; length = 0x10000; }
    std::memset(&data_[first], 0xFF, length);
    flush(first, length);
}

void Nor::command(uint32_t offset, uint8_t value)
{
    switch (value) {
    case 0xFF: mode_ = ARRAY; break;
    case 0x70: mode_ = STATUS; break;
    case 0x90: mode_ = ID; break;
    case 0x50: status_ = 0x80; break;
    case 0x40: case 0x10: mode_ = STATUS; next_ = PROGRAM; break;
    case 0x20: mode_ = STATUS; next_ = ERASE; break;
    case 0x60: mode_ = STATUS; next_ = LOCK; break;
    default: break;                                     // suspend / resume and the rest: nothing to do, operations are instant
    }
    (void)offset;
}

void Nor::write(uint32_t offset, uint32_t value, unsigned size)
{
    if (offset >= SIZE) return;
    for (unsigned i = 0; i < size; i += 2) {
        const uint32_t a = (offset & ~(size - 1)) + i;
        const uint16_t w = size == 1 ? (uint8_t)value : (uint16_t)(value >> (8 * i));
        if (trace) std::fprintf(stderr, "nor write %06X %04X\n", a, w);
        if (next_ == PROGRAM) { program(a, w); next_ = COMMAND; mode_ = STATUS; }
        else if (next_ == ERASE) {
            if ((w & 0xFF) == 0xD0) erase(a); else status_ |= 0x30;      // erase needs the confirm
            next_ = COMMAND;
            mode_ = STATUS;
        } else if (next_ == LOCK) { next_ = COMMAND; mode_ = STATUS; }  // 0xD0 unlock, 0x01 lock, 0x2F lock down: all blocks stay writable
        else command(a, (uint8_t)w);
    }
}

} // namespace vemu
