// The unit's USB mass storage plugged into this PC through the kernel's vhci-hcd (a socket pair, no network): the PC sees the
// drive as the real unit's. Needs vhci-hcd and write access to vhci_hcd.0/attach: start() runs tools/usbip-host.sh for that. The host side of every transfer is UsbBus.
#pragma once

#include <atomic>
#include <thread>

#include "usbbus.h"

namespace vemu {

class UsbIp {
public:
    explicit UsbIp(UsbBus &bus) : bus_(bus) {}
    ~UsbIp() { stop(); }
    bool start(std::string &error);                 // plug the unit into this PC (vhci-hcd)
    void stop();

private:
    UsbBus &bus_;
    std::atomic<int> fd_{ -1 };
    std::atomic<bool> stop_{ false };
    std::thread thread_;
    void serve();
    bool plug(bool &announced);                     // one plug-in, served until the program or Vemu ends it
    void client(int fd);
};

} // namespace vemu
