// Panel controls by name, as the raw packets of the unit's panel processor (sdk/panel.h).
#pragma once

#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

namespace vemu {

// Key names joined by + or , ("menu+left+volume"): the key codes held down at power-on. False = unknown name.
inline bool heldKeys(const std::string &text, std::vector<uint8_t> &out)
{
    static const struct { const char *name; uint8_t code; } keys[] = {
        { "menu", 0x00 }, { "exit", 0x01 }, { "enter", 0x03 }, { "volume", 0x04 }, { "preview", 0x04 }, { "left", 0x10 }, { "right", 0x11 } };
    out.clear();
    std::string word;
    for (size_t i = 0; i <= text.size(); i++) {
        if (i < text.size() && text[i] != '+' && text[i] != ',' && text[i] != ' ') { word += text[i]; continue; }
        if (word.empty()) continue;
        bool found = false;
        for (const auto &k : keys)
            if (word == k.name) { out.push_back(k.code); found = true; }
        if (!found) return false;
        word.clear();
    }
    return true;
}

// "menu", "exit", "enter", "left", "right", "preview", "enc -3", "knob 2 100". False = not a panel command.
inline bool panelCommand(const std::string &line, std::vector<uint32_t> &out)
{
    std::istringstream s(line);
    std::string word;
    s >> word;
    auto packet = [](unsigned cmd, unsigned a, unsigned b, unsigned c) { return cmd | a << 8 | b << 16 | c << 24; };
    const struct { const char *name; unsigned code; } keys[] = {
        { "menu", 0x00 }, { "exit", 0x01 }, { "enter", 0x03 }, { "preview", 0x04 }, { "left", 0x10 }, { "right", 0x11 } };
    // "down <key>" / "up <key>": press or release only (held keys, two buttons at once); "<key>": both
    int half = 0;
    if (word == "down" || word == "up") { half = word == "down" ? 1 : 2; if (!(s >> word)) return false; }
    for (const auto &k : keys)
        if (word == k.name) {
            if (half != 2) out.push_back(packet(0x91, k.code >> 4, k.code & 15, 0));
            if (half != 1) out.push_back(packet(0x90, k.code >> 4, k.code & 15, 0));
            return true;
        }
    if (half) return false;
    int a = 0, b = 0;
    if (word == "enc" && s >> a && a && a >= -64 && a <= 64) {
        out.push_back(packet(0x95, 0, (unsigned)a & 15, (unsigned)a >> 4 & 15));
        return true;
    }
    if (word == "knob" && s >> a >> b && a >= 1 && a <= 3 && b >= 0 && b <= 127) {
        out.push_back(packet(0x94, (unsigned)(a + 1) << 3, (unsigned)b & 63, (unsigned)b >> 6));
        return true;
    }
    return false;
}

} // namespace vemu
