// What the Settings tab sets, kept in Vemu/state/settings.ini.
#pragma once

#include <string>

namespace vemu {

struct Settings {
    std::string card;                       // the PC card folder; empty = MyCard of the research folder
    bool protectCard = false;               // true: the folder stays as it is, changes go to the state folder
    bool unitCardSpeed = false;             // read the card at the unit's 1 MB/s instead of instantly
    bool effects = true;
    std::string audio = "default";
    unsigned latency = 768;                 // audio buffer, frames
    std::string port = "VariOS MIDI (sim)";
    double cpi = 0.9;                       // CPU cycles per instruction
    double volume = 1.0;

    void load(const std::string &file);     // keeps the present values for what the file lacks
    bool save(const std::string &file) const;
};

} // namespace vemu
