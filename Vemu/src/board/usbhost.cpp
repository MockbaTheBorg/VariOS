#include "usbhost.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace vemu {

namespace {
constexpr uint64_t MS = 200000;                             // CPU cycles of one millisecond
}

bool UsbHost::wait(const std::function<bool()> &done, std::string &error, double seconds)
{
    run_(MS / 20);                                           // a real bus gives the firmware time between transactions
    for (uint64_t t = 0; t < (uint64_t)(seconds * 1000); t++) {
        if (done()) return true;
        run_(MS / 4);
    }
    if (done()) return true;
    error = "timeout";
    return false;
}

bool UsbHost::control(const uint8_t setup[8], std::vector<uint8_t> &data, std::string &error)
{
    const bool in = setup[0] & 0x80;
    const unsigned length = (unsigned)(setup[6] | setup[7] << 8);
    M66291::Res r = M66291::NAK;
    if (!wait([&] { r = chip_.busSetup(setup); return r == M66291::ACK; }, error)) { error = "setup: no answer"; return false; }
    if (length && in) {
        std::vector<uint8_t> got;
        for (;;) {
            std::vector<uint8_t> p;
            M66291::Res x = M66291::NAK;
            if (!wait([&] { x = chip_.busIn(0, p); return x != M66291::NAK; }, error)) { error = "control read: NAK"; return false; }
            if (x == M66291::STALL) { error = "control read: STALL"; return false; }
            got.insert(got.end(), p.begin(), p.end());
            if (p.size() < mps0_ || got.size() >= length) break;
        }
        got.resize(std::min<size_t>(got.size(), length));
        data = got;
        M66291::Res x = M66291::NAK;
        if (!wait([&] { x = chip_.busOut(0, nullptr, 0); return x != M66291::NAK; }, error)) { error = "status: NAK"; return false; }
        if (x == M66291::STALL) { error = "status: STALL"; return false; }
        return true;
    }
    if (length) {
        for (size_t pos = 0; pos < data.size();) {
            const size_t n = std::min<size_t>(mps0_, data.size() - pos);
            M66291::Res x = M66291::NAK;
            if (!wait([&] { x = chip_.busOut(0, data.data() + pos, n); return x != M66291::NAK; }, error)) { error = "control write: NAK"; return false; }
            if (x == M66291::STALL) { error = "control write: STALL"; return false; }
            pos += n;
        }
    }
    std::vector<uint8_t> none;
    M66291::Res x = M66291::NAK;
    if (!wait([&] { x = chip_.busIn(0, none); return x != M66291::NAK; }, error)) { error = "status: NAK"; return false; }
    if (x == M66291::STALL) { error = "status: STALL"; return false; }
    return true;
}

bool UsbHost::connect(std::string &error)
{
    chip_.setVbus(true);
    if (!wait([&] { return chip_.connected(); }, error, 10)) { error = "the firmware never pulled D+ up"; return false; }
    run_(20 * MS);
    chip_.busReset();
    run_(20 * MS);
    std::vector<uint8_t> d;
    const uint8_t getDev8[8] = { 0x80, 6, 0, 1, 0, 0, 8, 0 };
    if (!control(getDev8, d, error)) { error = "GET_DESCRIPTOR(device, 8): " + error; return false; }
    if (d.size() >= 8) mps0_ = d[7];
    const uint8_t getDev[8] = { 0x80, 6, 0, 1, 0, 0, 18, 0 };
    d.clear();
    if (!control(getDev, d, error)) { error = "GET_DESCRIPTOR(device): " + error; return false; }
    device = d;
    const uint8_t setAddr[8] = { 0, 5, 1, 0, 0, 0, 0, 0 };
    d.clear();
    if (!control(setAddr, d, error)) { error = "SET_ADDRESS: " + error; return false; }
    run_(5 * MS);
    const uint8_t getCfg9[8] = { 0x80, 6, 0, 2, 0, 0, 9, 0 };
    d.clear();
    if (!control(getCfg9, d, error) || d.size() < 9) { error = "GET_DESCRIPTOR(config, 9): " + error; return false; }
    const unsigned total = (unsigned)(d[2] | d[3] << 8);
    uint8_t getCfg[8] = { 0x80, 6, 0, 2, 0, 0, (uint8_t)total, (uint8_t)(total >> 8) };
    d.clear();
    if (!control(getCfg, d, error)) { error = "GET_DESCRIPTOR(config): " + error; return false; }
    config = d;
    for (size_t i = 0; i + 7 <= config.size() && config[i];) {      // endpoint descriptors
        if (config[i + 1] == 5 && (config[i + 3] & 3) == 2) {
            if (config[i + 2] & 0x80) epIn_ = config[i + 2] & 15; else epOut_ = config[i + 2] & 15;
            mpsBulk_ = (unsigned)(config[i + 4] | config[i + 5] << 8);
        }
        i += config[i];
    }
    const uint8_t setCfg[8] = { 0, 9, config.size() > 5 ? config[5] : (uint8_t)1, 0, 0, 0, 0, 0 };
    d.clear();
    if (!control(setCfg, d, error)) { error = "SET_CONFIGURATION: " + error; return false; }
    if (!epIn_ || !epOut_) { error = "no bulk endpoints in the configuration"; return false; }
    return true;
}

bool UsbHost::bulkOut(const uint8_t *d, size_t n, std::string &error)
{
    size_t pos = 0;
    do {
        const size_t k = std::min<size_t>(mpsBulk_, n - pos);
        M66291::Res r = M66291::NAK;
        if (!wait([&] { r = chip_.busOut(epOut_, d + pos, k); return r != M66291::NAK; }, error)) { error = "bulk OUT: NAK"; return false; }
        if (r != M66291::ACK) { error = "bulk OUT: STALL"; return false; }
        pos += k;
    } while (pos < n);
    return true;
}

bool UsbHost::bulkIn(std::vector<uint8_t> &d, size_t want, std::string &error)
{
    d.clear();
    while (d.size() < want) {
        std::vector<uint8_t> p;
        M66291::Res r = M66291::NAK;
        if (!wait([&] { r = chip_.busIn(epIn_, p); return r != M66291::NAK; }, error)) { error = "bulk IN: NAK"; return false; }
        if (r != M66291::ACK) { error = "bulk IN: STALL"; return false; }
        d.insert(d.end(), p.begin(), p.end());
        if (p.size() < mpsBulk_) break;
    }
    return true;
}

bool UsbHost::fileRequest(const std::vector<uint8_t> &request, std::vector<uint8_t> &reply, std::string &error)
{
    std::vector<uint8_t> out = request;
    if (out.size() % mpsBulk_ == 0) out.push_back(0);       // end in a short packet, as gui/lib/vs_usb.c does
    if (!bulkOut(out.data(), out.size(), error)) return false;
    reply.clear();
    bool started = false;
    for (int guard = 0; guard < 4096; guard++) {             // the unit ends each buffer it sends in a short packet
        std::vector<uint8_t> part;
        if (!bulkIn(part, 1u << 16, error)) return false;
        for (uint8_t b : part) {
            if (b == 0xF0) { started = true; reply.clear(); }
            if (!started) continue;
            reply.push_back(b);
            if (b == 0xF7) return true;
        }
    }
    error = "no F7";
    return false;
}

bool UsbHost::scsi(const uint8_t *cdb, unsigned cdbLength, std::vector<uint8_t> &data, bool in, std::string &error)
{
    run_(2 * MS);                                           // a host takes a while between commands: the firmware finishes the last one first
    const uint32_t length = in ? 0 : (uint32_t)data.size();
    const uint32_t want = in ? (uint32_t)data.size() : length;      // for IN the caller sizes `data` to the expected length
    uint8_t cbw[31] = { 'U', 'S', 'B', 'C' };
    const uint32_t tag = tag_++;
    std::memcpy(cbw + 4, &tag, 4);
    std::memcpy(cbw + 8, &want, 4);
    cbw[12] = in ? 0x80 : 0;
    cbw[14] = (uint8_t)cdbLength;
    std::memcpy(cbw + 15, cdb, cdbLength);
    if (!bulkOut(cbw, 31, error)) { error = "CBW: " + error; return false; }
    if (want) {
        if (in) {
            std::vector<uint8_t> got;
            if (!bulkIn(got, want, error)) { error = "data: " + error; return false; }
            data = got;
        } else if (!bulkOut(data.data(), data.size(), error)) { error = "data: " + error; return false; }
    }
    std::vector<uint8_t> csw;
    if (!bulkIn(csw, 13, error)) { error = "CSW: " + error; return false; }
    if (csw.size() != 13 || std::memcmp(csw.data(), "USBS", 4)) { error = "bad CSW"; return false; }
    if (csw[12]) { error = "SCSI command failed, status " + std::to_string(csw[12]); return false; }
    return true;
}

bool UsbHost::capacity(uint32_t &last, uint32_t &block, std::string &error)
{
    const uint8_t cdb[10] = { 0x25 };
    std::vector<uint8_t> d(8);
    if (!scsi(cdb, 10, d, true, error)) return false;
    last = (uint32_t)d[0] << 24 | d[1] << 16 | d[2] << 8 | d[3];
    block = (uint32_t)d[4] << 24 | d[5] << 16 | d[6] << 8 | d[7];
    return true;
}

bool UsbHost::readSectors(uint32_t lba, unsigned count, std::vector<uint8_t> &out, std::string &error)
{
    const uint8_t cdb[10] = { 0x28, 0, (uint8_t)(lba >> 24), (uint8_t)(lba >> 16), (uint8_t)(lba >> 8), (uint8_t)lba, 0, (uint8_t)(count >> 8), (uint8_t)count, 0 };
    out.assign((size_t)count * 512, 0);
    return scsi(cdb, 10, out, true, error);
}

bool UsbHost::writeSectors(uint32_t lba, const std::vector<uint8_t> &data, std::string &error)
{
    const unsigned count = (unsigned)(data.size() / 512);
    const uint8_t cdb[10] = { 0x2A, 0, (uint8_t)(lba >> 24), (uint8_t)(lba >> 16), (uint8_t)(lba >> 8), (uint8_t)lba, 0, (uint8_t)(count >> 8), (uint8_t)count, 0 };
    std::vector<uint8_t> d = data;
    return scsi(cdb, 10, d, false, error);
}

} // namespace vemu
