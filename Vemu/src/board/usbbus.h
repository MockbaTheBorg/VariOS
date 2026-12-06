// The bus between the M66291 and a host that lives on another thread (the USB/IP server): the host posts transfers, the board's
// thread carries them out one transaction at a time while the SH-4 runs, as a host controller would.
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <vector>

#include "m66291.h"

namespace vemu {

class UsbBus {
public:
    struct Request {
        bool control = false;
        unsigned ep = 0;
        bool in = false;
        uint8_t setup[8] = {};
        unsigned length = 0;                        // IN: most the host takes; OUT: data.size()
        std::vector<uint8_t> data;                  // OUT: the payload; IN: what came
        int status = 0;                             // 0 done, -32 STALL, -19 no device, -104 cancelled
        bool done = false;
        // progress
        unsigned stage = 0;
        size_t pos = 0;
        bool cancelled = false;
    };

    explicit UsbBus(M66291 &chip) : chip_(chip) {}
    // ---- board thread ----
    void service(uint64_t now);                     // at most one transaction when it is time
    uint64_t next() const { return busy_ && !waitPullUp_ ? nextAt_ : 0; }   // waiting for the program to pull D+ up: no slice ends
    bool present() const { return present_; }       // the program has the device on the bus (D+ pulled up, Vbus on)
    // ---- host thread ----
    void transfer(Request &r);                      // blocks until it is done
    void cancel(Request &r);
    void attach(bool on);                           // plug / unplug: Vbus, bus reset (blocks until done)
    void shutdown();

private:
    M66291 &chip_;
    std::mutex m_;
    std::condition_variable cv_;
    std::deque<Request *> queue_;
    Request *current_ = nullptr;
    int attachCmd_ = -1;                            // 1 plug, 0 unplug, -1 none
    bool attachDone_ = true, stopping_ = false;
    std::atomic<bool> busy_{ false };
    bool waitPullUp_ = false;
    std::atomic<bool> present_{ false };
    uint64_t nextAt_ = 0;
    unsigned mps0_ = 8;
    static constexpr uint64_t GAP = 8000;           // CPU cycles between transactions (40 us)
    void step(Request &r);
};

} // namespace vemu
