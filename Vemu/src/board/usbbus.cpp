#include "usbbus.h"

#include <algorithm>

namespace vemu {

void UsbBus::transfer(Request &r)
{
    std::unique_lock<std::mutex> lock(m_);
    if (stopping_) { r.status = -19; r.done = true; return; }
    queue_.push_back(&r);
    busy_ = true;
    cv_.wait(lock, [&] { return r.done || stopping_; });
    if (!r.done) { r.status = -19; r.done = true; }
}

void UsbBus::cancel(Request &r)
{
    std::lock_guard<std::mutex> lock(m_);
    if (r.done) return;
    r.cancelled = true;
    const auto it = std::find(queue_.begin(), queue_.end(), &r);
    if (it != queue_.end()) { queue_.erase(it); r.status = -104; r.done = true; cv_.notify_all(); }
}

void UsbBus::attach(bool on)
{
    std::unique_lock<std::mutex> lock(m_);
    if (stopping_) return;
    attachCmd_ = on ? 1 : 0;
    attachDone_ = false;
    busy_ = true;
    cv_.wait(lock, [&] { return attachDone_ || stopping_; });
}

void UsbBus::shutdown()
{
    std::lock_guard<std::mutex> lock(m_);
    stopping_ = true;
    cv_.notify_all();
}

void UsbBus::service(uint64_t now)
{
    present_ = chip_.connected();
    if (!busy_.load(std::memory_order_acquire)) return;          // nothing posted: no lock on every slice
    std::lock_guard<std::mutex> lock(m_);
    if (!busy_ || now < nextAt_) return;
    nextAt_ = now + GAP;
    if (attachCmd_ >= 0) {
        waitPullUp_ = false;
        if (attachCmd_) {
            chip_.setVbus(true);
            if (chip_.connected()) { chip_.busReset(); mps0_ = 8; attachCmd_ = -1; attachDone_ = true; cv_.notify_all(); }
            else waitPullUp_ = true;                // until the program enables the chip; checked once per slice
        }
        else { chip_.setVbus(false); attachCmd_ = -1; attachDone_ = true; cv_.notify_all(); }
        return;
    }
    if (!current_) {
        if (queue_.empty()) { busy_ = false; return; }
        current_ = queue_.front();
        queue_.pop_front();
    }
    Request &r = *current_;
    if (r.cancelled) { r.status = -104; r.done = true; }
    else step(r);
    if (r.done) { current_ = nullptr; nextAt_ = now + 400000;      // 2 ms before the next URB: a host is never faster, and the firmware's interrupt handler needs it
        cv_.notify_all(); if (queue_.empty()) busy_ = false; }
}

void UsbBus::step(Request &r)
{
    using Res = M66291::Res;
    auto fail = [&](Res x) { r.status = x == Res::STALL ? -32 : -19; r.done = true; };
    std::vector<uint8_t> p;
    if (!r.control) {
        const unsigned mps = chip_.maxPacket(r.ep);
        if (r.in) {
            const Res x = chip_.busIn(r.ep, p);
            if (x == Res::NAK) return;
            if (x != Res::ACK) return fail(x);
            r.data.insert(r.data.end(), p.begin(), p.end());
            if (p.size() < mps || r.data.size() >= r.length) { r.data.resize(std::min<size_t>(r.data.size(), r.length)); r.done = true; }
        } else {
            const size_t n = std::min<size_t>(mps, r.data.size() - r.pos);
            const Res x = chip_.busOut(r.ep, r.data.data() + r.pos, n);
            if (x == Res::NAK) return;
            if (x != Res::ACK) return fail(x);
            r.pos += n;
            if (r.pos >= r.data.size()) r.done = true;
        }
        return;
    }
    const bool in = r.setup[0] & 0x80;
    const unsigned length = (unsigned)(r.setup[6] | r.setup[7] << 8);
    mps0_ = chip_.ep0Packet();
    switch (r.stage) {
    case 0: {                                       // setup
        const Res x = chip_.busSetup(r.setup);
        if (x == Res::NAK) return;
        if (x != Res::ACK) return fail(x);
        r.stage = !length ? 3 : in ? 1 : 2;
        r.data.resize(in ? 0 : r.data.size());
        return;
    }
    case 1: {                                       // data in
        const Res x = chip_.busIn(0, p);
        if (x == Res::NAK) return;
        if (x != Res::ACK) return fail(x);
        r.data.insert(r.data.end(), p.begin(), p.end());
        if (p.size() < mps0_ || r.data.size() >= length) { r.data.resize(std::min<size_t>(r.data.size(), length)); r.stage = 3; }
        return;
    }
    case 2: {                                       // data out
        const size_t n = std::min<size_t>(mps0_, r.data.size() - r.pos);
        const Res x = chip_.busOut(0, r.data.data() + r.pos, n);
        if (x == Res::NAK) return;
        if (x != Res::ACK) return fail(x);
        r.pos += n;
        if (r.pos >= r.data.size()) r.stage = 3;
        return;
    }
    default: {                                      // status: the other way, no data
        const Res x = in && length ? chip_.busOut(0, nullptr, 0) : chip_.busIn(0, p);
        if (x == Res::NAK) return;
        if (x != Res::ACK) return fail(x);
        r.done = true;
        return;
    }
    }
}

} // namespace vemu
