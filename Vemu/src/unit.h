// A unit that is switched on: the emulated hardware booting from its chips, or one of our synths started directly.
#pragma once

#include "board/board.h"
#include "machine.h"

#include <array>
#include <deque>
#include <memory>

namespace vemu {


class Unit {
public:
    // config.board: the hardware. Otherwise config.elf: that synth.
    bool start(const Config &config, std::string &error);
    void block(int32_t out[BLOCK_FRAMES * 2]);
    void midi(const std::vector<uint8_t> &message)
    {
        if (board_) { board_->midiIn(message.data(), (unsigned)message.size()); return; }
        if (machine_) machine_->midi(message);
    }
    void usbHost(bool present) { if (board_) board_->usb().setHost(present, board_->now()); }   // a USB host is on the bus (board only)
    void midiNow() { if (machine_) machine_->midiNow(); }      // answer what waits now (live mode)
    void panel(uint32_t raw);
    std::function<void(const std::vector<uint8_t> &, int cable)> midiOut;

    const Lcd &lcd() const { return board_ ? boardLcd_ : machine_->lcd(); }
    Load load() const { return machine_ ? machine_->load() : Load(); }
    void resetLoad() { if (machine_) machine_->resetLoad(); }
    std::string failure() const { return board_ ? board_->failure() : machine_ ? machine_->failure() : ""; }
    // the USB MIDI device exists while a synth runs (the boot code and the loader have none)
    bool usb() const { return board_ ? board_->usb().connected() : machine_ && machine_->failure().empty(); }
    const std::string &program() const { return program_; }
    unsigned starts() const { return starts_; }         // counts programs started: each one is a new USB device
    Machine *machine() { return machine_.get(); }       // 0 while a message is shown or a board runs
    Board *board() { return board_.get(); }
    // The front panel's five LEDs as the program set them with H8 packets "97 row column value" (docs/re/re_panel_lcd.md
    // section 8), in the order of LED_NAMES: value 0 off, 1 on, 2 and 3 blinking (the H8 blinks them by itself).
    // False when there is no H8: the HLE machine (run SYNTH) sends no LED packets.
    bool panelLeds(uint8_t value[LED_COUNT]) const
    {
        if (!board_) { for (unsigned i = 0; i < LED_COUNT; i++) value[i] = 0; return false; }
        for (unsigned i = 0; i < LED_COUNT; i++) value[i] = board_->panel().led(LED_ROW[i], LED_COLUMN[i]);
        return true;
    }

private:
    Config config_;
    std::unique_ptr<Machine> machine_;
    std::unique_ptr<Board> board_;                      // a Roland program on the emulated hardware
    Lcd boardLcd_;
    std::deque<std::array<int32_t, BLOCK_FRAMES * 2>> boardBlocks_;
    std::vector<uint8_t> sysex_[3];                     // USB-MIDI packets from the program, per cable, put together
    void boardLcd();
    std::string program_;
    unsigned starts_ = 0;
    bool boot(std::string &error);
};

} // namespace vemu
