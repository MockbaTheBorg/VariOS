#include "unit.h"

#include <cstdio>
#include <cstring>

namespace vemu {

bool Unit::start(const Config &config, std::string &error)
{
    config_ = config;
    if (config.board) {
        Board::Options o;
        o.card = config.noCard ? std::string() : config.cardImage;
        o.heldKeys = config.heldKeys;
        o.usbip = config.usbip;
        const std::string dir = config.cardImage.substr(0, config.cardImage.rfind('/') + 1);      // the chips' files lie beside the card image
        o.nor = dir + "nor.bin";
        o.nand = dir + "nand.img";
        o.eeprom = dir + "eeprom.bin";
        o.norFactory = config.firmware.substr(0, config.firmware.rfind('/') + 1) + "../dumps/sysdump/FLASH.BIN";   // firmware = root/re/..
        o.profile = false;
        board_ = std::make_unique<Board>();
        if (!board_->load(o, error)) return false;
        board_->audioOut = [this](const int32_t *b) {
            boardBlocks_.emplace_back();
            std::memcpy(boardBlocks_.back().data(), b, sizeof boardBlocks_.back());
        };
        board_->usb().fromUnit = [this](const uint8_t *p, unsigned bytes) {
            // USB-MIDI event packets: cable and code index in byte 0, then up to three MIDI bytes
            for (unsigned i = 0; i + 4 <= bytes; i += 4) {
                const unsigned cable = p[i] >> 4 & 3, cin = p[i] & 15;
                auto &sx = sysex_[cable % 3];
                const unsigned n = cin == 5 || cin == 0xF ? 1 : cin == 2 || cin == 6 || cin == 0xC || cin == 0xD ? 2 : 3;
                if (cin == 4) { sx.insert(sx.end(), p + i + 1, p + i + 4); continue; }
                if (cin == 5 || cin == 6 || cin == 7) {
                    if (!sx.empty() || p[i + 1] == 0xF0) {
                        sx.insert(sx.end(), p + i + 1, p + i + 1 + n);
                        if (midiOut) midiOut(sx, (int)cable);
                        sx.clear();
                        continue;
                    }
                }
                if (cin >= 8 && midiOut) midiOut(std::vector<uint8_t>(p + i + 1, p + i + 1 + n), (int)cable);
            }
        };
        program_ = "VariOS-8";
        starts_ = 1;
        boardLcd_ = Lcd();
        std::memset(boardLcd_.text, ' ', sizeof boardLcd_.text);
        return true;
    }
    return boot(error);
}

bool Unit::boot(std::string &error)
{
    auto next = std::make_unique<Machine>();
    if (!next->load(config_, error)) return false;
    next->midiOut = [this](const std::vector<uint8_t> &m, int cable) { if (midiOut) midiOut(m, cable); };
    machine_ = std::move(next);
    program_ = config_.elf;
    starts_++;
    return true;
}

void Unit::panel(uint32_t raw)
{
    if (board_) {
        const uint8_t p[4] = { (uint8_t)raw, (uint8_t)(raw >> 8), (uint8_t)(raw >> 16), (uint8_t)(raw >> 24) };
        board_->panel().send(p, board_->now());
        return;
    }
    if (machine_) machine_->panel(raw);
}

void Unit::boardLcd()
{
    bool changed = false;
    for (int row = 0; row < 2; row++) {
        const std::string t = board_->lcdRaw(row);
        for (int i = 0; i < 16; i++) {
            const char c = t[(size_t)i] ? t[(size_t)i] : 8;        // user character 0 (the window reads a 0 as blank; code 8 is the same glyph)
            if (boardLcd_.text[row][i] != c) { boardLcd_.text[row][i] = c; changed = true; }
        }
    }
    int col = 0, line = 0;
    const int mode = board_->lcdCursor(col, line);
    if (mode != boardLcd_.cursorMode || (mode && (col != boardLcd_.cursorCol || line != boardLcd_.cursorRow))) {
        boardLcd_.cursorMode = mode; boardLcd_.cursorCol = col; boardLcd_.cursorRow = line; changed = true;
    }
    if (std::memcmp(boardLcd_.glyph, board_->glyphs(), sizeof boardLcd_.glyph)) { std::memcpy(boardLcd_.glyph, board_->glyphs(), sizeof boardLcd_.glyph); changed = true; }
    if (changed) {
        boardLcd_.generation++;
        static const bool dbg = std::getenv("VEMU_LCD") != nullptr;      // every change of the board's LCD: character codes in hex, and the user glyphs
        if (dbg) {
            for (int row = 0; row < 2; row++) { std::fprintf(stderr, row ? "  / " : "lcd "); for (int i = 0; i < 16; i++) std::fprintf(stderr, "%02X ", (unsigned char)boardLcd_.text[row][i]); }
            std::fprintf(stderr, " cursor %d@%d,%d glyphs:", boardLcd_.cursorMode, boardLcd_.cursorRow, boardLcd_.cursorCol); for (int g = 0; g < 8; g++) { std::fprintf(stderr, " "); for (int r = 0; r < 8; r++) std::fprintf(stderr, "%02X", boardLcd_.glyph[g][r]); }
            std::fprintf(stderr, "\n");
        }
    }
}

void Unit::block(int32_t out[BLOCK_FRAMES * 2])
{
    if (board_) {                                   // run the hardware until the program has finished one audio block
        // Before the program starts its audio there are no blocks to wait for: advance exactly one block of unit time per call, so
        // that start-up (splash, menus, the launcher's countdown) runs at the unit's speed. Once audio runs, the audio device paces.
        if (!board_->audioRunning()) board_->run(BOARD_BLOCK_CYCLES);
        else for (int guard = 0; boardBlocks_.empty() && guard < 400 && !board_->failed(); guard++) board_->run(BOARD_CPU_HZ / 4000);
        if (boardBlocks_.empty()) { std::memset(out, 0, BLOCK_FRAMES * 2 * sizeof *out); }
        else { std::memcpy(out, boardBlocks_.front().data(), BLOCK_FRAMES * 2 * sizeof *out); boardBlocks_.pop_front(); }
        boardLcd();
        return;
    }
    if (!machine_) { std::memset(out, 0, BLOCK_FRAMES * 2 * sizeof *out); return; }
    machine_->block(out);
}

} // namespace vemu
