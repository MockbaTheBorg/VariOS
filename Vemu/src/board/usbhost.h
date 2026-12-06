// A USB host in the program, for testing the unit's mass storage: it enumerates the M66291 and talks SCSI bulk-only to it.
// It advances the unit's time itself while it waits for the firmware to answer.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "m66291.h"

namespace vemu {

class UsbHost {
public:
    UsbHost(M66291 &chip, std::function<void(uint64_t)> run) : chip_(chip), run_(std::move(run)) {}

    bool connect(std::string &error);                       // reset, address 1, configuration 1, endpoints found
    bool control(const uint8_t setup[8], std::vector<uint8_t> &data, std::string &error);   // data: in for a read, the payload for a write
    bool scsi(const uint8_t *cdb, unsigned cdbLength, std::vector<uint8_t> &data, bool in, std::string &error);
    bool readSectors(uint32_t lba, unsigned count, std::vector<uint8_t> &out, std::string &error);
    bool writeSectors(uint32_t lba, const std::vector<uint8_t> &data, std::string &error);
    bool capacity(uint32_t &last, uint32_t &blockSize, std::string &error);
    // Proxy's file service (bare/usbfiles.c): one SysEx request on the bulk OUT endpoint, its reply (F0 .. F7) from bulk IN
    bool fileRequest(const std::vector<uint8_t> &request, std::vector<uint8_t> &reply, std::string &error);
    std::vector<uint8_t> device, config;
    bool verbose = false;

private:
    M66291 &chip_;
    std::function<void(uint64_t)> run_;
    unsigned mps0_ = 8, epIn_ = 0, epOut_ = 0, mpsBulk_ = 64;
    uint32_t tag_ = 1;
    bool wait(const std::function<bool()> &done, std::string &error, double seconds = 40);
    bool bulkOut(const uint8_t *d, size_t n, std::string &error);
    bool bulkIn(std::vector<uint8_t> &d, size_t want, std::string &error);
};

} // namespace vemu
