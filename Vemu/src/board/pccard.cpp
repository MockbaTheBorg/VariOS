#include "pccard.h"

#include <sys/file.h>
#include <algorithm>
#include <cstring>

namespace vemu {

namespace {
// A CompactFlash card's tuples: device, FUNCID fixed disk, FUNCE ATA interface, configuration, memory-mapped entries
void tuple(std::vector<uint8_t> &cis, uint8_t code, std::initializer_list<uint8_t> data)
{
    cis.push_back(code);
    cis.push_back((uint8_t)data.size());
    cis.insert(cis.end(), data.begin(), data.end());
}

std::vector<uint8_t> makeCis()
{
    std::vector<uint8_t> c;
    tuple(c, 0x01, { 0xDF, 0x4A, 0x01, 0xFF });                     // DEVICE: DTYPE_FUNCSPEC, 2K units
    tuple(c, 0x1C, { 0x03, 0xD9, 0x01, 0xFF });                     // DEVICE_OC
    tuple(c, 0x15, { 0x04, 0x01, 'V', 'a', 'r', 'i', 'o', 'S', ' ', 'C', 'a', 'r', 'd', 0x00, 'S', 'D', 0x00, 0x00, 0xFF });   // VERS_1
    tuple(c, 0x21, { 0x04, 0x01 });                                 // FUNCID: fixed disk
    tuple(c, 0x22, { 0x01, 0x01 });                                 // FUNCE: PC card ATA interface
    tuple(c, 0x22, { 0x02, 0x04, 0x5F });                           // FUNCE: single drive, 5 V
    tuple(c, 0x1A, { 0x01, 0x03, 0x00, 0x02, 0x0F });              // CONFIG: last entry 3, registers at 0x200, mask 0x0F
    tuple(c, 0x1B, { 0x00, 0x01, 0x21, 0xB5, 0x1E, 0x4D });        // CFTABLE_ENTRY 0
    tuple(c, 0x1B, { 0x01, 0x01, 0x21, 0xB5, 0x1E, 0x4D, 0x5D, 0x75, 0x08, 0x00, 0x21, 0x00 });
    tuple(c, 0x14, {});                                             // NO_LINK
    c.push_back(0xFF);                                              // END
    return c;
}
}

PcCard::~PcCard() { if (file_) std::fclose(file_); }

bool PcCard::open(const std::string &path, std::string &error)
{
    file_ = std::fopen(path.c_str(), "r+b");
    if (!file_) { error = "cannot open the card image " + path + " (make one: Tools/newcard)"; return false; }
    if (flock(fileno(file_), LOCK_EX | LOCK_NB)) {      // the card tools and the PC program lock it too
        error = path + " is in use by another program";
        std::fclose(file_);
        file_ = nullptr;
        return false;
    }
    std::fseek(file_, 0, SEEK_END);
    sectors_ = (uint64_t)std::ftell(file_) / 512;
    cis_ = makeCis();
    count_ = 1; lba_[0] = 1; error_ = 1; status_ = 0x50;                // the device signature after power-on, as after a reset
    cis_.resize(0x200, 0xFF);
    return true;
}

void PcCard::identify()
{
    std::memset(buffer_, 0, 512);
    auto word = [&](unsigned i, uint16_t v) { buffer_[2 * i] = (uint8_t)v; buffer_[2 * i + 1] = (uint8_t)(v >> 8); };
    auto text = [&](unsigned first, unsigned words, const char *s) {
        for (unsigned i = 0; i < words * 2; i++) buffer_[2 * first + (i ^ 1)] = i < std::strlen(s) ? (uint8_t)s[i] : ' ';
    };
    const uint32_t cylinders = (uint32_t)std::min<uint64_t>(sectors_ / (16 * 63), 16383);
    word(0, 0x848A);                        // removable CompactFlash
    word(1, (uint16_t)cylinders); word(3, 16); word(6, 63);
    text(10, 10, "0000000000000001");
    text(23, 4, "1.0");
    text(27, 20, "VariOS Emulated Card");
    word(47, 1);
    word(49, 0x0200);                       // LBA supported
    word(53, 1);
    word(54, (uint16_t)cylinders); word(55, 16); word(56, 63);
    const uint32_t chs = cylinders * 16 * 63;
    word(57, (uint16_t)chs); word(58, (uint16_t)(chs >> 16));
    const uint32_t total = (uint32_t)std::min<uint64_t>(sectors_, 0xFFFFFFFFu);
    word(60, (uint16_t)total); word(61, (uint16_t)(total >> 16));
    position_ = 0; length_ = 512;
}

void PcCard::startRead()
{
    const unsigned n = std::min<unsigned>(remaining_, std::max(1u, block_));
    const uint64_t at = lba();
    std::fseek(file_, (long)(at * 512), SEEK_SET);
    const size_t got = at < sectors_ ? std::fread(buffer_, 512, n, file_) : 0;
    if (got < n) std::memset(buffer_ + got * 512, 0, (n - got) * 512);
    sectorsRead += n;
    position_ = 0; length_ = n * 512;
    remaining_ -= n;
    const uint64_t next = at + n;
    lba_[0] = (uint8_t)next; lba_[1] = (uint8_t)(next >> 8); lba_[2] = (uint8_t)(next >> 16); lba_[3] = (uint8_t)((lba_[3] & 0xF0) | (next >> 24 & 15));
}

void PcCard::execute(uint8_t cmd)
{
    command_ = cmd;
    error_ = 0;
    status_ = 0x50;                         // ready, seek complete
    const unsigned n = count_ ? count_ : 256;
    switch (cmd) {
    case 0xEC: identify(); status_ = 0x58; break;                   // IDENTIFY DEVICE
    case 0x20: case 0x21: case 0xC4: remaining_ = n; startRead(); status_ = 0x58; break;
    case 0x30: case 0x31: case 0xC5: remaining_ = n; writeAt_ = 0; position_ = 0; length_ = std::min<unsigned>(n, std::max(1u, cmd == 0xC5 ? block_ : 1u)) * 512; status_ = 0x58; break;
    case 0xE5: case 0x98: count_ = 0xFF; break;                     // CHECK POWER MODE: active
    case 0xC6: block_ = std::max<unsigned>(1, count_); break;       // SET MULTIPLE MODE
    case 0x91: case 0xEF: case 0x10: case 0xE0: case 0xE1: case 0xE7: case 0xFA: break;
    case 0x40: case 0x41: break;
    default: status_ = 0x51; error_ = 0x04; break;                 // aborted
    }
}

uint32_t PcCard::dataRead(unsigned size)
{
    if (position_ >= length_) return 0;
    uint32_t v = buffer_[position_];
    if (size > 1 && position_ + 1 < length_) v |= (uint32_t)buffer_[position_ + 1] << 8;
    position_ += size > 1 ? 2 : 1;
    if (position_ >= length_) {
        if (remaining_) startRead();
        else status_ = 0x50;
        if (remaining_ == 0 && position_ >= length_) status_ = 0x50;
    }
    return v;
}

void PcCard::dataWrite(uint32_t v, unsigned size)
{
    if (position_ >= length_) return;
    buffer_[position_++] = (uint8_t)v;
    if (size > 1 && position_ < length_) buffer_[position_++] = (uint8_t)(v >> 8);
    if (position_ < length_) return;
    const unsigned n = length_ / 512;
    const uint64_t at = lba();
    std::fseek(file_, (long)(at * 512), SEEK_SET);
    if (at + n <= sectors_) { std::fwrite(buffer_, 512, n, file_); std::fflush(file_); }
    sectorsWritten += n;
    remaining_ = remaining_ > n ? remaining_ - n : 0;
    const uint64_t next = at + n;
    lba_[0] = (uint8_t)next; lba_[1] = (uint8_t)(next >> 8); lba_[2] = (uint8_t)(next >> 16); lba_[3] = (uint8_t)((lba_[3] & 0xF0) | (next >> 24 & 15));
    position_ = 0;
    if (remaining_) length_ = std::min<unsigned>(remaining_, command_ == 0xC5 ? std::max(1u, block_) : 1u) * 512;
    else { length_ = 0; status_ = 0x50; }
}

// This board puts the attribute memory (the CIS, the option register COR at 0x200) and the ATA task file in one window.
// What the driver does, from its accesses: 16-bit reads without a transfer going on read the CIS (even bytes of the
// attribute memory, one byte per word); with a sector waiting they are the data port; 8-bit accesses are the task file
// (offset & 15) and the option register (offset 0x200).
uint32_t PcCard::read(uint32_t, uint32_t offset, unsigned size)
{
    uint32_t v = 0;
    const bool transfer = position_ < length_;
    if (size >= 2) {
        if (transfer) v = dataRead(size);
        else {
            const uint32_t index = offset >> 1;
            v = (offset & 1) ? 0 : offset == 0x200 ? cor_ : index < cis_.size() ? cis_[index] : 0xFF;
        }
    } else if (offset == 0x200) {
        v = cor_;
    } else {
        const uint32_t reg = offset & 0xF;
        switch (reg) {
        case 0: case 8: case 9: v = dataRead(1); break;
        case 1: v = error_; break;
        case 2: v = count_; break;
        case 3: v = lba_[0]; break;
        case 4: v = lba_[1]; break;
        case 5: v = lba_[2]; break;
        case 6: v = lba_[3]; break;
        case 7: case 0xE: v = status_; break;
        default: v = 0;
        }
    }
    if (trace) std::fprintf(stderr, "card R off %05X size %u = %02X\n", offset, size, v);
    return v;
}

void PcCard::write(uint32_t, uint32_t offset, uint32_t v, unsigned size)
{
    if (trace) std::fprintf(stderr, "card W off %05X size %u = %02X\n", offset, size, v);
    if (size >= 2) { dataWrite(v, size); return; }
    if (offset == 0x200) {              // a write to the option register configures the card and resets the ATA registers to the device signature
        cor_ = (uint8_t)v;
        count_ = 1; lba_[0] = 1; lba_[1] = lba_[2] = lba_[3] = 0; error_ = 1; status_ = 0x50;
        position_ = length_ = 0; remaining_ = 0;
        return;
    }
    const uint32_t reg = offset & 0xF;
    switch (reg) {
    case 0: case 8: case 9: dataWrite(v, 1); break;
    case 1: features_ = (uint8_t)v; break;
    case 2: count_ = (uint8_t)v; break;
    case 3: lba_[0] = (uint8_t)v; break;
    case 4: lba_[1] = (uint8_t)v; break;
    case 5: lba_[2] = (uint8_t)v; break;
    case 6: lba_[3] = (uint8_t)v; break;
    case 7: execute((uint8_t)v); break;
    case 0xE:
        if ((control_ & 4) && !(v & 4)) {   // end of a soft reset: the device signature
            count_ = 1; lba_[0] = 1; lba_[1] = lba_[2] = lba_[3] = 0; error_ = 1; status_ = 0x50;
            position_ = length_ = 0;
        }
        control_ = (uint8_t)v;
        break;
    default: break;
    }
}

} // namespace vemu
