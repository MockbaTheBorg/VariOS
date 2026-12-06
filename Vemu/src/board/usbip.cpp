#include "usbip.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <list>
#include <memory>
#include <mutex>

namespace vemu {

namespace {

bool readAll(int fd, void *p, size_t n)
{
    uint8_t *b = (uint8_t *)p;
    while (n) {
        const ssize_t k = ::recv(fd, b, n, 0);
        if (k <= 0) return false;
        b += k; n -= (size_t)k;
    }
    return true;
}

bool writeAll(int fd, const void *p, size_t n)
{
    const uint8_t *b = (const uint8_t *)p;
    while (n) {
        const ssize_t k = ::send(fd, b, n, MSG_NOSIGNAL);
        if (k <= 0) return false;
        b += k; n -= (size_t)k;
    }
    return true;
}

void put32(std::vector<uint8_t> &v, uint32_t x) { for (int i = 3; i >= 0; i--) v.push_back((uint8_t)(x >> (8 * i))); }
uint32_t get32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

struct Device {
    uint16_t vid = 0x0582, pid = 0x0032;
    uint8_t config = 1;
};

struct Job {
    uint32_t seq, dir, ep;
    UsbBus::Request req;
    bool replied = false;
};

} // namespace

namespace {

const char *const ATTACH = "/sys/devices/platform/vhci_hcd.0/attach";

// The PC side once per Vemu start: vhci-hcd loaded and its attach file writable (tools/usbip-host.sh, sudo with SUDO_PASS of ~/.env).
bool hostReady()
{
    if (::access(ATTACH, W_OK) == 0) return true;
    std::error_code ec;
    const std::filesystem::path script = std::filesystem::read_symlink("/proc/self/exe", ec).parent_path().parent_path() / "tools/usbip-host.sh";
    if (!ec && std::filesystem::exists(script)) {
        const std::string cmd = "'" + script.string() + "' >&2";
        if (std::system(cmd.c_str()) != 0) {}
    }
    return ::access(ATTACH, W_OK) == 0;
}

} // namespace

bool UsbIp::start(std::string &error)
{
    if (!hostReady()) {
        error = "usbip: the unit's USB is not shown on this PC: run tools/usbip-host.sh (needs sudo; SUDO_PASS in ~/.env)";
        std::fprintf(stderr, "%s\n", error.c_str());
        return false;
    }
    thread_ = std::thread([this] { serve(); });
    return true;
}

void UsbIp::stop()
{
    if (stop_.exchange(true)) return;
    bus_.shutdown();
    if (fd_ >= 0) ::shutdown(fd_, SHUT_RDWR);
    if (thread_.joinable()) thread_.join();
}

// Vbus is on from power-on, as with a PC on the cable. Each time the program pulls D+ up (OS 1.07's VARIOS_DRV, the
// MENU+<CURSOR+VOLUME/ENTER boots, a synth's own USB device), the device is plugged into this PC; when it lets D+ go
// (reset, another program), it is unplugged.
void UsbIp::serve()
{
    bool announced = false;
    while (!stop_) {
        bus_.attach(true);                                  // returns once the program has pulled D+ up
        if (stop_) break;
        if (!plug(announced)) break;
        while (!stop_ && bus_.present()) std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}

// No network: the kernel's vhci-hcd takes one end of a socket pair through sysfs, and speaks the USB/IP URB protocol on it.
// False: give up (no vhci-hcd).
bool UsbIp::plug(bool &announced)
{
    Device dev;
    auto control = [&](uint8_t t, uint8_t r, uint16_t v, uint16_t i, uint16_t l, std::vector<uint8_t> &data) {
        UsbBus::Request q;
        q.control = true;
        q.setup[0] = t; q.setup[1] = r; q.setup[2] = (uint8_t)v; q.setup[3] = (uint8_t)(v >> 8); q.setup[4] = (uint8_t)i; q.setup[5] = (uint8_t)(i >> 8);
        q.setup[6] = (uint8_t)l; q.setup[7] = (uint8_t)(l >> 8);
        q.length = l;
        bus_.transfer(q);
        data = q.data;
        return q.status == 0;
    };
    std::vector<uint8_t> d, none, cfg;
    if (!control(0x80, 6, 0x0100, 0, 8, d) || !control(0x80, 6, 0x0100, 0, 18, d) || d.size() < 18) {
        if (!stop_) std::fprintf(stderr, "usbip: the unit's USB did not answer\n");
        return true;                                        // try again when the program pulls D+ up the next time
    }
    dev.vid = (uint16_t)(d[8] | d[9] << 8); dev.pid = (uint16_t)(d[10] | d[11] << 8);
    control(0x00, 5, 2, 0, 0, none);                        // SET_ADDRESS (the PC's own is answered by vhci itself)
    if (control(0x80, 6, 0x0200, 0, 9, cfg) && cfg.size() >= 9) dev.config = cfg[5];
    int sv[2];
    if (::socketpair(AF_UNIX, SOCK_STREAM, 0, sv) < 0) return false;
    // vhci attach: "port sockfd devid speed"; full speed devices sit on the first (high speed) hub, ports 0-7
    int attached = -1;
    for (int port = 0; port < 8 && attached < 0; port++) {
        FILE *f = std::fopen(ATTACH, "w");
        if (!f) break;
        std::fprintf(f, "%d %d %d %d", port, sv[1], 0x10002, 2);
        if (std::fclose(f) == 0) attached = port;
    }
    ::close(sv[1]);                                         // the kernel keeps its own reference
    if (attached < 0) {
        ::close(sv[0]);
        std::fprintf(stderr, "usbip: vhci-hcd refused the unit's USB (no free port, or %s not writable)\n", ATTACH);
        return false;
    }
    if (!announced) std::fprintf(stderr, "usbip: the unit's USB (%04X:%04X) is plugged into this PC (vhci port %d)\n", dev.vid, dev.pid, attached);
    announced = true;
    fd_ = sv[0];
    std::atomic<bool> done{ false };
    std::thread watch([&] {                                 // the program let D+ go: pull the cable (vhci detaches on EOF)
        while (!done && !stop_ && bus_.present()) std::this_thread::sleep_for(std::chrono::milliseconds(50));
        if (!done) ::shutdown(sv[0], SHUT_RDWR);
    });
    client(sv[0]);
    done = true;
    watch.join();
    fd_ = -1;
    ::close(sv[0]);
    return true;
}

void UsbIp::client(int fd)
{
    // the URB phase: a reader here, one worker that sends the transfers to the bus in order
    std::mutex m;
    std::condition_variable cv;
    std::list<std::shared_ptr<Job>> jobs;                   // waiting or running
    std::mutex sendLock;
    bool closing = false;
    auto replySubmit = [&](Job &j) {
        std::vector<uint8_t> o;
        put32(o, 3); put32(o, j.seq); put32(o, 0); put32(o, 0); put32(o, 0);
        const bool in = j.dir == 1;
        put32(o, (uint32_t)j.req.status);
        put32(o, (uint32_t)(in ? j.req.data.size() : j.req.pos));
        put32(o, 0); put32(o, 0); put32(o, 0);
        for (int i = 0; i < 8; i++) o.push_back(0);
        if (in && j.req.status == 0) o.insert(o.end(), j.req.data.begin(), j.req.data.end());
        std::lock_guard<std::mutex> l(sendLock);
        writeAll(fd, o.data(), o.size());
    };
    std::thread worker([&] {
        for (;;) {
            std::shared_ptr<Job> job;
            {
                std::unique_lock<std::mutex> lock(m);
                for (;;) {
                    jobs.remove_if([](const std::shared_ptr<Job> &j) { return j->replied; });
                    for (auto &j : jobs) if (!j->req.done) { job = j; break; }
                    if (job || closing) break;
                    cv.wait(lock);
                }
                if (!job) return;
            }
            bus_.transfer(job->req);
            std::lock_guard<std::mutex> lock(m);
            if (!job->req.cancelled) replySubmit(*job);
            job->replied = true;
            cv.notify_all();
        }
    });
    for (;;) {
        uint8_t h[48];
        if (!readAll(fd, h, 48)) break;
        const uint32_t cmd = get32(h), seq = get32(h + 4), dir = get32(h + 12), ep = get32(h + 16);
        if (cmd == 1) {                                     // CMD_SUBMIT
            auto j = std::make_shared<Job>();
            j->seq = seq; j->dir = dir; j->ep = ep;
            const uint32_t len = get32(h + 24);
            j->req.ep = ep;
            j->req.in = dir == 1;
            j->req.length = len;
            std::memcpy(j->req.setup, h + 40, 8);
            j->req.control = ep == 0;
            if (dir == 0 && len) {
                j->req.data.resize(len);
                if (!readAll(fd, j->req.data.data(), len)) break;
            }
            if (j->req.control && !j->req.in) { /* data carried in req.data */ }
            std::lock_guard<std::mutex> lock(m);
            jobs.push_back(std::move(j));
            cv.notify_all();
        } else if (cmd == 2) {                              // CMD_UNLINK
            const uint32_t target = get32(h + 20);
            int status = 0;
            {
                std::lock_guard<std::mutex> lock(m);
                for (auto &j : jobs) if (j->seq == target && !j->replied) { bus_.cancel(j->req); j->req.cancelled = true; status = -104; j->replied = true; }
            }
            std::vector<uint8_t> o;
            put32(o, 4); put32(o, seq); put32(o, 0); put32(o, 0); put32(o, 0);
            put32(o, (uint32_t)status);
            for (int i = 0; i < 24; i++) o.push_back(0);
            std::lock_guard<std::mutex> l(sendLock);
            writeAll(fd, o.data(), o.size());
        } else break;
    }
    {
        std::lock_guard<std::mutex> lock(m);
        closing = true;
        for (auto &j : jobs) { bus_.cancel(j->req); }
        cv.notify_all();
    }
    worker.join();
}

} // namespace vemu
