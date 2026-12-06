#include "m66291.h"

#include <algorithm>
#include <cstring>

namespace vemu {

namespace {
enum { INTR = 0x0100, INTN = 0x0200, BEMP = 0x0400, CTRT = 0x0800, DVST = 0x1000, SOFR = 0x2000, RESM = 0x4000, VBUS = 0x8000, VALID = 0x0008 };
}

// ---- interrupt status ------------------------------------------------------------------------------------------------

uint16_t M66291::status0() const
{
    uint16_t v = status0_ & 0xF800 & ~0x0000;
    if (rdy_ & ie_[1] & 0x7F) v |= INTR;
    if (nrdy_ & ie_[2] & 0x7F) v |= INTN;
    if (emp_ & ie_[3] & 0x7F) v |= BEMP;
    v |= (status0_ & VALID);
    v |= (vbus_ ? 0x80 : 0) | (dvsq_ & 7) << 4 | (ctsq_ & 7);
    return v;
}

bool M66291::interrupt() const
{
    const uint16_t st = status0() & 0xFF00;
    return (st & ie_[0] & 0xFF00 & ~(polarity_ & 0xFF00)) != 0;
}

void M66291::setDvst(unsigned newState)
{
    const unsigned old = dvsq_;
    dvsq_ = newState;
    if (old == newState) return;
    const unsigned bit = newState == 1 ? 0x80 : newState == 2 ? 0x40 : newState == 3 ? 0x20 : newState >= 4 ? 0x10 : 0;
    if (ie_[0] & bit) status0_ |= DVST;
}

void M66291::ctrt(unsigned stage, unsigned enableBit, bool always)
{
    ctsq_ = stage;
    if (always || (ie_[0] & enableBit)) status0_ |= CTRT;
}

void M66291::setVbus(bool on)
{
    if (vbus_ == on) return;
    vbus_ = on;
    status0_ |= VBUS;
    if (!on) { dvsq_ = 0; ctsq_ = 0; address_ = 0; }
}

void M66291::busReset()
{
    if (!connected()) return;
    address_ = 0;
    ctsq_ = 0;
    ep0Pid_ = 0; ccpl_ = false;
    setDvst(1);
    if (ie_[0] & 0x80) status0_ |= DVST;
    dvsq_ = 1;
}

void M66291::swReset()
{
    for (auto &e : ie_) e = 0;
    status0_ = 0;
    rdy_ = nrdy_ = emp_ = 0;
    dvsq_ = ctsq_ = 0;
    address_ = 0;
    ep0Pid_ = 0; ccpl_ = false;
    sofCtl_ = 0; polarity_ = 0; wake_ = 0; autoResp_ = 0;
}

// ---- registers -------------------------------------------------------------------------------------------------------

// The three FIFO ports (CPU, D0, D1; the D ports by the CPU, no DMA) work alike: a select register (endpoint in bits 0-3,
// 8-bit 0x40, byte swap 0x80, count down 0x8000), a control register and a data register.
uint16_t &M66291::portSelect(unsigned port) { return port ? dSelect_[port - 1] : cpuSelect_; }

M66291::Endpoint *M66291::cpuEndpoint(unsigned port)
{
    const unsigned ep = portSelect(port) & 15;
    return ep >= 1 && ep <= 6 ? &ep_[ep] : nullptr;
}

unsigned M66291::cpuLength(unsigned port)
{
    Endpoint *e = cpuEndpoint(port);
    if (!e || e->in()) return 0;
    return e->cpuReady ? (unsigned)e->cpu.size() - ((portSelect(port) & 0x8000) ? e->cpuPos : 0) : 0;
}

uint16_t M66291::portRead(unsigned port, unsigned reg)
{
    const uint16_t sel = portSelect(port);
    Endpoint *e = cpuEndpoint(port);
    if (reg == 0) return sel;
    if (reg == 2) return (uint16_t)((e && e->cpuReady ? 0x2000 : 0) | (cpuLength(port) & 0x7FF));
    uint16_t v = 0;
    if (e && !e->in()) {
        v = readFifo(*e, (sel & 0x40) || (e->config1 & 0x400));
        if (sel & 0x80) v = (uint16_t)(v << 8 | v >> 8);
        if (e->cpuReady && e->cpuPos >= e->cpu.size()) { e->cpuReady = false; e->cpu.clear(); e->cpuPos = 0; rdy_ &= ~(1u << (sel & 15)); promote(sel & 15); }
    }
    return v;
}

void M66291::portWrite(unsigned port, unsigned reg, uint16_t v)
{
    uint16_t &sel = portSelect(port);
    if (reg == 0) {
        sel = v & ~0x1000u;
        if (v & 0x1000) {                           // RWND: rewind
            Endpoint *e = cpuEndpoint(port);
            if (e) { if (e->in()) { if (!e->cpuReady) e->cpu.clear(); } else e->cpuPos = 0; }
        }
        return;
    }
    Endpoint *e = cpuEndpoint(port);
    const unsigned ep = sel & 15;
    if (!e) return;
    if (reg == 2) {
        if (e->in()) {
            if ((v & 0x2000) && !e->cpuReady && (!e->sieFull || e->doubled())) { e->cpuReady = true; promote(ep); }   // forced completion
            if ((v & 0x1000) && !e->cpuReady) e->cpu.clear();
        } else if ((v & 0x1000) && e->cpuReady) {
            e->cpuReady = false; e->cpu.clear(); e->cpuPos = 0; rdy_ &= ~(1u << ep); promote(ep);
        }
        return;
    }
    if (e->in()) {
        if (sel & 0x80) v = (uint16_t)(v << 8 | v >> 8);
        writeFifo(*e, v, (sel & 0x40) || (e->config1 & 0x400));
        const unsigned limit = e->continuous() ? e->size() : e->maxPacket();
        if (e->cpu.size() >= limit && !e->cpuReady) { e->cpuReady = true; promote(ep); }
    }
}

uint16_t M66291::readFifo(Endpoint &e, bool octl)
{
    if (!e.cpuReady) return 0;
    uint16_t v = 0;
    if (e.cpuPos < e.cpu.size()) v = e.cpu[e.cpuPos++];
    if (!octl && e.cpuPos < e.cpu.size()) v |= (uint16_t)e.cpu[e.cpuPos++] << 8;
    else if (!octl && e.cpuPos == e.cpu.size()) e.cpuPos++;            // an odd length: the pad byte
    return v;
}

void M66291::writeFifo(Endpoint &e, uint16_t value, bool octl)
{
    const unsigned limit = e.continuous() ? e.size() : e.maxPacket();
    if (e.cpuReady || (!e.doubled() && e.sieFull)) { if (trace) std::fprintf(stderr, "usbchip DROP write %04X (cpuReady %d sieFull %d)\n", value, e.cpuReady, e.sieFull); return; }
    if (e.cpu.size() >= limit && trace) std::fprintf(stderr, "usbchip DROP over limit %04X\n", value);
    if (e.cpu.size() < limit) e.cpu.push_back((uint8_t)value);
    if (!octl && e.cpu.size() < limit) e.cpu.push_back((uint8_t)(value >> 8));
}

void M66291::promote(unsigned ep)
{
    Endpoint &e = ep_[ep];
    if (e.in()) {
        if (e.cpuReady) rdy_ &= ~(1u << ep);                            // the CPU side is full: not writable
        if (e.cpuReady && !e.sieFull) {                                 // written: now the bus side's
            e.sie.swap(e.cpu);
            e.cpu.clear();
            e.sieSent = 0;
            e.sieFull = true;
            e.cpuReady = false;
            if (e.doubled()) flagRdy(ep);                               // the CPU side is free to be written again
        }
    } else {
        if (!e.cpuReady && e.sieFull) {                                 // the bus side's data becomes readable
            e.cpu.swap(e.sie);
            e.sie.clear();
            e.cpuPos = 0;
            e.cpuReady = true;
            e.sieFull = false;
            flagRdy(ep);
        }
    }
}

uint16_t M66291::read(unsigned off)
{
    off &= 0x7E;
    uint16_t v = 0;
    switch (off) {
    case 0x00: v = enable_; break;
    case 0x02: v = wake_; break;
    case 0x04: v = 0; break;
    case 0x08: v = address_; break;
    case 0x0A: v = isoStatus_; break;
    case 0x0C: v = sofCtl_; break;
    case 0x0E: v = polarity_; break;
    case 0x10: case 0x12: case 0x14: case 0x16: v = ie_[(off - 0x10) / 2]; break;
    case 0x18: v = status0(); break;
    case 0x1A: v = rdy_ & 0x7F; break;
    case 0x1C: v = nrdy_ & 0x7F; break;
    case 0x1E: v = emp_ & 0x7F; break;
    case 0x20: v = (uint16_t)(request_[0] | request_[1] << 8); break;
    case 0x22: v = (uint16_t)(request_[2] | request_[3] << 8); break;
    case 0x24: v = (uint16_t)(request_[4] | request_[5] << 8); break;
    case 0x26: v = (uint16_t)(request_[6] | request_[7] << 8); break;
    case 0x28: v = ctrlTransfer_; break;
    case 0x2A: v = ep0Mxps_; break;
    case 0x2C: v = autoResp_; break;
    case 0x30: v = ep0Select_; break;
    case 0x32: {
        const unsigned odln = ep0OutReady_ ? (unsigned)ep0Out_.size() - ((ep0Select_ & 0x8000) ? ep0OutPos_ : 0) : 0;
        v = (uint16_t)(ep0Pid_ << 14 | ((ep0Isel_ ? ep0InReady_ : ep0OutReady_) ? 0x2000 : 0) | (ep0Isel_ ? 0 : 0) | (ccpl_ ? 0x400 : 0) | (odln & 0x1FF));
        break;
    }
    case 0x34: {
        const bool octl = ep0Select_ & 0x400;
        if (!ep0Isel_ && ep0OutReady_) {
            v = ep0OutPos_ < ep0Out_.size() ? ep0Out_[ep0OutPos_++] : 0;
            if (!octl) v |= (uint16_t)(ep0OutPos_ < ep0Out_.size() ? ep0Out_[ep0OutPos_] : 0) << 8;
            if (!octl && ep0OutPos_ < ep0Out_.size()) ep0OutPos_++;
            if (ep0OutPos_ >= ep0Out_.size()) { ep0OutReady_ = false; ep0Out_.clear(); ep0OutPos_ = 0; rdy_ &= ~1u; }
        }
        break;
    }
    case 0x36: v = 0; break;
    case 0x40: case 0x42: case 0x44: v = portRead(0, off - 0x40); break;
    case 0x48: case 0x4A: case 0x4C: v = portRead(1, off - 0x48); break;
    case 0x50: case 0x52: case 0x54: v = portRead(2, off - 0x50); break;
    case 0x46: {
        Endpoint *e = cpuEndpoint(0);
        v = e ? (uint16_t)(e->in() ? 0 : e->sie.size() & 0x7FF) : 0;
        break;
    }
    case 0x4E: case 0x56: v = dTrn_[(off - 0x4E) / 8]; break;
    case 0x58: {
        for (unsigned ep = 0; ep < 7; ep++) {
            bool ok = false;
            if (ep == 0) ok = ep0Isel_ ? (!ep0InReady_ && !ep0SieFull_) : ep0OutReady_;
            else if (epEnabled(ep)) { const Endpoint &e = ep_[ep]; ok = e.in() ? (!e.cpuReady && (e.doubled() || !e.sieFull)) : e.cpuReady; }
            if (ok) v |= 1u << ep;
        }
        break;
    }
    case 0x5A: v = portCtl_; break;
    case 0x5C: v = portData_; break;
    case 0x5E: v = drive_; break;
    default:
        if (off >= 0x60 && off <= 0x76) {
            const Endpoint &e = ep_[(off - 0x60) / 4 + 1];
            v = (off & 2) ? e.config1 : e.config0;
        }
        break;
    }
    log("R", off, v);
    return v;
}

void M66291::write(unsigned off, uint16_t v)
{
    off &= 0x7E;
    log("W", off, v);
    switch (off) {
    case 0x00:
        if ((enable_ & 1) && !(v & 1)) swReset();
        enable_ = v;
        break;
    case 0x02: wake_ = 0; break;
    case 0x04: break;
    case 0x0A: isoStatus_ = (isoStatus_ & 0x7FF) | (v & 0x800); break;
    case 0x0C: sofCtl_ = v & 0xC000; break;
    case 0x0E: polarity_ = v; break;
    case 0x10: case 0x12: case 0x14: case 0x16: ie_[(off - 0x10) / 2] = v; break;
    case 0x18: {                                    // 0 clears the interrupt bits 15..11 and VALID; 1 is ignored
        status0_ &= (uint16_t)(v | ~0xF800u);
        if (!(v & VALID)) {
            status0_ &= ~VALID;
        }
        break;
    }
    case 0x1A: if (polarity_ & 4) rdy_ &= v; break;           // RDYM: 0 clears
    case 0x1C: nrdy_ &= v; break;
    case 0x1E: emp_ &= v; break;
    case 0x28: ctrlTransfer_ = v; break;
    case 0x2A: ep0Mxps_ = v & 0x7F ? v & 0x7F : 8; break;
    case 0x2C: autoResp_ = v & 3; break;
    case 0x30: ep0Select_ = v; ep0Isel_ = v & 1; break;
    case 0x32: {
        const bool protectedNow = status0_ & VALID;
        if (!protectedNow) {
            ep0Pid_ = v >> 14 & 3;
            ccpl_ = v & 0x400;
        }
        if (v & 0x1000) {                           // BCLR
            if (ep0Isel_) { ep0In_.clear(); ep0InReady_ = false; }
            else { ep0Out_.clear(); ep0OutPos_ = 0; ep0OutReady_ = false; rdy_ &= ~1u; }
        }
        if ((v & 0x2000) && ep0Isel_) {             // IVAL: the data written is complete (a short packet if less than a full one)
            ep0InReady_ = true;
            rdy_ &= ~1u;
            ep0Promote();
        }
        break;
    }
    case 0x34: {
        if (ep0Isel_ && !ep0InReady_ && !ep0SieFull_) {
            const bool octl = ep0Select_ & 0x400;
            const unsigned limit = (ctrlTransfer_ & 0x8000) ? std::max(sendLen_, 1u) : ep0Mxps_;
            if (ep0In_.size() < limit) ep0In_.push_back((uint8_t)v);
            if (!octl && ep0In_.size() < limit) ep0In_.push_back((uint8_t)(v >> 8));
            if (ep0In_.size() >= limit) { ep0InReady_ = true; ep0Promote(); }
        }
        break;
    }
    case 0x36: sendLen_ = v & 0x1FF; break;
    case 0x40: case 0x42: case 0x44: portWrite(0, off - 0x40, v); break;
    case 0x48: case 0x4A: case 0x4C: portWrite(1, off - 0x48, v); break;
    case 0x50: case 0x52: case 0x54: portWrite(2, off - 0x50, v); break;
    case 0x46: {
        Endpoint *e = cpuEndpoint(0);
        const unsigned ep = cpuSelect_ & 15;
        if (e && !e->in() && (v & 0x2000)) {        // TGL: toggle the receiving buffer to the reading side now
            if (!e->cpuReady && !e->sie.empty()) { e->sieFull = true; promote(ep); }
        }
        if (e && e->in() && (v & 0x1000)) { e->sie.clear(); e->sieFull = false; e->sieSent = 0; }
        break;
    }
    case 0x4E: case 0x56: dTrn_[(off - 0x4E) / 8] = v; break;
    case 0x5A: portCtl_ = v; break;
    case 0x5C: portData_ = v; break;
    case 0x5E: drive_ = v; break;
    default:
        if (off >= 0x60 && off <= 0x76) {
            const unsigned ep = (off - 0x60) / 4 + 1;
            Endpoint &e = ep_[ep];
            if (!(off & 2)) {
                e.config0 = v;
                e.cpu.clear(); e.sie.clear(); e.cpuPos = 0; e.cpuReady = e.sieFull = false; e.sieSent = 0;
            } else {
                const unsigned old = e.pid();
                e.config1 = v;
                if (v & 0x0800) { e.cpu.clear(); e.sie.clear(); e.cpuPos = 0; e.cpuReady = e.sieFull = false; e.sieSent = 0; rdy_ &= ~(1u << ep); }   // ACLR
                if (e.in() && e.pid() == 1 && old != 1 && !e.cpuReady && !(v & 0x0800) && epEnabled(ep)) flagRdy(ep);       // an empty IN buffer is ready to be written
            }
        }
        break;
    }
}

// ---- endpoint 0 ------------------------------------------------------------------------------------------------------

void M66291::ep0Promote()
{
    if (ep0InReady_ && !ep0SieFull_) {
        ep0Sie_.swap(ep0In_);
        ep0In_.clear();
        ep0SieSent_ = 0;
        ep0SieFull_ = true;
        ep0InReady_ = false;
    }
}

M66291::Res M66291::busSetup(const uint8_t s[8])
{
    const Res r = busSetup2(s);
    if (trace) std::fprintf(stderr, "usbchip BUS SETUP %02X %02X %02X%02X %02X%02X %02X%02X -> %d\n", s[0], s[1], s[3], s[2], s[5], s[4], s[7], s[6], (int)r);
    return r;
}

M66291::Res M66291::busSetup2(const uint8_t s[8])
{
    if (!connected() || dvsq_ == 0) return NODEV;
    std::memcpy(request_, s, 8);
    ep0Pid_ = 0;
    ccpl_ = false;
    status0_ |= VALID;
    ep0In_.clear(); ep0Sie_.clear(); ep0Out_.clear();
    ep0InReady_ = ep0SieFull_ = ep0OutReady_ = false;
    ep0OutPos_ = ep0SieSent_ = 0;
    rdy_ &= ~1u;
    const bool in = s[0] & 0x80;
    const unsigned length = (unsigned)(s[6] | s[7] << 8);
    setupIsIn_ = in;
    setupLength_ = length;
    autoPending_ = false;
    const unsigned type = s[0] & 0x7F, request = s[1], value = (unsigned)(s[2] | s[3] << 8);
    if ((autoResp_ & 1) && type == 0 && request == 5 && dvsq_ == 1 && !length) { autoPending_ = true; autoKind_ = 1; ctsq_ = 5; return ACK; }
    if ((autoResp_ & 2) && type == 0 && request == 9 && !length && ((value && dvsq_ == 2) || (!value && dvsq_ == 3))) { autoPending_ = true; autoKind_ = 2; ctsq_ = 5; return ACK; }
    ctrt(length ? (in ? 1 : 3) : 5, 0, true);       // the setup stage is complete: always an interrupt
    return ACK;
}

M66291::Res M66291::busIn(unsigned ep, std::vector<uint8_t> &data)
{
    const Res r = busIn2(ep, data);
    if (trace && (r != NAK || ep)) std::fprintf(stderr, "usbchip BUS IN ep%u -> %d (%zu bytes)\n", ep, (int)r, data.size());
    return r;
}

M66291::Res M66291::busIn2(unsigned ep, std::vector<uint8_t> &data)
{
    data.clear();
    if (!connected() || dvsq_ == 0) return NODEV;
    if (ep == 0) {
        if (ctsq_ == 1 || (ctsq_ == 3 && false)) {          // control read data stage
            if (ep0Pid_ >= 2) return STALL;
            if (ep0Pid_ == 1) { ep0Promote(); }
            if (ep0Pid_ == 1 && ep0SieFull_) {
                const unsigned n = std::min<unsigned>(ep0Mxps_, (unsigned)ep0Sie_.size() - ep0SieSent_);
                data.assign(ep0Sie_.begin() + ep0SieSent_, ep0Sie_.begin() + ep0SieSent_ + n);
                ep0SieSent_ += n;
                if (ep0SieSent_ >= ep0Sie_.size()) {
                    ep0Zlp_ = (ctrlTransfer_ & 0x8000) && n == ep0Mxps_ && sendLen_ < 256 && sendLen_ && sendLen_ % ep0Mxps_ == 0 && ep0Sie_.size() == sendLen_;
                    ep0Sie_.clear(); ep0SieSent_ = 0;
                    if (ep0Zlp_) { ep0SieFull_ = true; ep0Zlp_ = false; }      // the next IN gets the empty packet
                    else { ep0SieFull_ = false; flagRdy(0); }
                }
                return ACK;
            }
            if (ep0Pid_ == 1) nrdy_ |= 1;
            return NAK;
        }
        if (ctsq_ == 3 || ctsq_ == 4) {                     // control write: the status stage
            if (ctsq_ == 3) ctrt(4, 8);
            if (ep0Pid_ >= 2) return STALL;
            if (ccpl_ && ep0Pid_ == 1) { ctrt(0, 2); return ACK; }
            if (ep0Pid_ == 1) nrdy_ |= 1;
            return NAK;
        }
        if (ctsq_ == 5) {                                   // no data
            if (autoPending_) {
                autoPending_ = false;
                status0_ &= ~VALID;
                if (autoKind_ == 1) { address_ = (uint16_t)(request_[2] & 0x7F); if (address_) setDvst(2); }
                else setDvst(request_[2] ? 3 : 2);
                ctsq_ = 0;
                return ACK;
            }
            if (ep0Pid_ >= 2) return STALL;
            if (ccpl_ && ep0Pid_ == 1) {                        // the software completed the request: SET_ADDRESS and SET_CONFIGURATION change the device state
                if (!(request_[0] & 0x7F) && request_[1] == 5) { address_ = (uint16_t)(request_[2] & 0x7F); setDvst(address_ ? 2 : 1); }
                else if (!(request_[0] & 0x7F) && request_[1] == 9) { if (request_[2] && dvsq_ == 2) setDvst(3); else if (!request_[2] && dvsq_ == 3) setDvst(2); }
                ctrt(0, 2);
                return ACK;
            }
            if (ep0Pid_ == 1) nrdy_ |= 1;
            return NAK;
        }
        return NAK;
    }
    if (!epEnabled(ep)) return NAK;
    Endpoint &e = ep_[ep];
    if (e.pid() == 0) return NAK;
    if (e.pid() >= 2) return STALL;
    if (!e.in()) return NAK;
    promote(ep);
    if (e.sieFull && !(e.config1 & 0x0800)) {
        const unsigned n = std::min<unsigned>(e.maxPacket(), (unsigned)e.sie.size() - e.sieSent);
        data.assign(e.sie.begin() + e.sieSent, e.sie.begin() + e.sieSent + n);
        e.sieSent += n;
        if (e.sieSent >= e.sie.size()) {
            e.sie.clear(); e.sieFull = false; e.sieSent = 0;
            promote(ep);
            if (!e.sieFull) emp_ |= 1u << ep;                       // everything is sent
            if (!e.doubled()) flagRdy(ep);                          // the single buffer can be written again
        }
        return ACK;
    }
    nrdy_ |= 1u << ep;
    return NAK;
}

M66291::Res M66291::busOut(unsigned ep, const uint8_t *d, size_t n)
{
    const Res r = busOut2(ep, d, n);
    if (trace) std::fprintf(stderr, "usbchip BUS OUT ep%u %zu bytes -> %d\n", ep, n, (int)r);
    return r;
}

M66291::Res M66291::busOut2(unsigned ep, const uint8_t *d, size_t n)
{
    if (!connected() || dvsq_ == 0) return NODEV;
    if (ep == 0) {
        if (ctsq_ == 3) {                                   // control write data stage
            if (ep0Pid_ >= 2) return STALL;
            if (ep0Pid_ != 1) return NAK;
            if (ep0OutReady_) { nrdy_ |= 1; return NAK; }
            ep0Out_.insert(ep0Out_.end(), d, d + n);
            const bool cont = ctrlTransfer_ & 0x80;
            if (n < ep0Mxps_ || !cont) { ep0OutReady_ = true; ep0OutPos_ = 0; flagRdy(0); }
            return ACK;
        }
        if (ctsq_ == 1 || ctsq_ == 2) {                     // control read: the status stage (a zero-length packet)
            if (ctsq_ == 1) ctrt(2, 4);
            if (ep0Pid_ >= 2) return STALL;
            if (ccpl_ && ep0Pid_ == 1) { ctrt(0, 2); return ACK; }
            if (ep0Pid_ == 1) nrdy_ |= 1;
            return NAK;
        }
        return NAK;
    }
    if (!epEnabled(ep)) return NAK;
    Endpoint &e = ep_[ep];
    if (e.pid() == 0) return NAK;
    if (e.pid() >= 2) return STALL;
    if (e.in()) return STALL;
    if (n > e.maxPacket()) { emp_ |= 1u << ep; e.config1 = (e.config1 & 0x3FFF) | 0x8000; return STALL; }       // size over: the endpoint stalls itself
    if (e.config1 & 0x0800) return ACK;                     // automatic clear: ACK and drop
    if (e.sieFull) { nrdy_ |= 1u << ep; return NAK; }
    if (!e.doubled() && e.cpuReady) { nrdy_ |= 1u << ep; return NAK; }
    e.sie.insert(e.sie.end(), d, d + n);
    const bool full = e.sie.size() + e.maxPacket() > e.size();
    if (!e.continuous() || n < e.maxPacket() || full) {      // receive complete
        e.sieFull = true;
        promote(ep);
    }
    return ACK;
}

} // namespace vemu
