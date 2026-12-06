// The front panel's processor (H8) as the SH-4 sees it on the serial link: 4-byte packets both ways
// (docs/re/re_panel_lcd.md). It announces itself after power-up, follows the baud switch, and takes keys and knobs.
#pragma once

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace vemu {

// the front panel's LEDs: where each one is in the H8's LED packets (row, column), measured on the unit
enum { LED_PC, LED_MIDI, LED_MENU, LED_USB, LED_TEMPO, LED_COUNT };
static const char *const LED_NAMES[LED_COUNT] = { "PC", "MIDI", "MENU", "USB", "TEMPO" };
static const uint8_t LED_ROW[LED_COUNT] = { 0, 0, 0, 1, 1 }, LED_COLUMN[LED_COUNT] = { 0, 1, 2, 0, 1 };
// "PC=1 MIDI=0 MENU=0 USB=1 TEMPO=0": the values as the program sent them (2, 3 = blinking)
inline std::string ledText(const uint8_t value[LED_COUNT])
{
    std::string t;
    for (unsigned i = 0; i < LED_COUNT; i++) t += std::string(i ? " " : "") + LED_NAMES[i] + "=" + std::to_string(value[i]);
    return t;
}

class H8Panel {
public:
    H8Panel() { for (auto &v : inputId_) v = -1; }
    // bytes the SH-4 sends; `now` in CPU cycles
    void fromHost(uint8_t byte, uint64_t now);
    // the bytes for the SH-4 that are ready at `now`
    bool toHost(uint64_t now, uint8_t &byte);
    unsigned ready(uint64_t now) const;             // how many bytes toHost() would give
    uint64_t nextByte() const;                      // when the next byte becomes ready, ~0 when none
    void setByteCycles(unsigned cycles) { byteCycles_ = cycles; }
    void press(uint8_t a, uint8_t b, bool down, uint64_t now);
    // A packet from the front-end. Knob packets (94, ids 0x10 / 0x18 / 0x20 for C1-C3, panelkeys.h) are turned into what the H8
    // sends: the id of each of the knob's analog inputs is whatever the program assigned with F4 (OS 1.07: 0, 1, 2;
    // VariOS-8: 0x10, 0x18, 0x20 and sub-channels), see knob().
    void send(const uint8_t packet[4], uint64_t now);
    void knob(unsigned index, uint8_t lo, uint8_t hi, uint64_t now);        // index 0-2

    struct Led { uint8_t row, column, value; };
    std::vector<Led> leds;                          // last LED packets (history)
    uint8_t ledValue[256] = {};                     // current state, index row << 4 | column
    uint32_t ledChanges[256] = {};                  // how often each LED's value changed
    uint8_t led(unsigned row, unsigned column) const { return ledValue[(row & 15) << 4 | (column & 15)]; }
    uint32_t ledChanged(unsigned row, unsigned column) const { return ledChanges[(row & 15) << 4 | (column & 15)]; }
    uint64_t packetsFromHost = 0;
    bool configured = false;

private:
    struct Timed { uint64_t at; uint8_t byte; };
    std::deque<Timed> out_;
    uint8_t packet_[4] = {};
    unsigned have_ = 0;
    unsigned byteCycles_ = 64320;                   // 31,250 baud (BRR 66): 10 bits of 32 x 67 Pphi clocks, 3 CPU clocks each
    bool announced_ = false;
    int16_t inputId_[64];                           // F4: id the H8 reports for each raw input, -1 = not assigned
    uint64_t tail_ = 0;                             // when the last queued byte is on the wire
    void queue(const uint8_t packet[4], uint64_t now);

public:
    // keys held down at power-on, as the H8 reports them: key codes (panelkeys.h)
    void powerUp(uint64_t now, const std::vector<uint8_t> &held = {});
};

} // namespace vemu
