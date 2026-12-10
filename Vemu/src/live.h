// Front ends for the running unit: the terminal, and a window with the VariOS front panel.
#pragma once

#include "runner.h"
#include "settings.h"

#include "panelkeys.h"

#include <sstream>
#include <string>

namespace vemu {

struct Session {
    Config boot;                            // what a power cycle boots, without what the settings decide
    Settings settings;
    std::string settingsFile;               // empty: settings are not saved (--state)
    std::string defaultCard;                // ~/.varios/card.img
    std::vector<uint8_t> holdOnce;          // keys held at the next power-on only; cleared by whoever boots
    bool startOff = false;                  // --off: the unit starts switched off (window: the panel marks keys to hold, POWER switches on)
    bool noCard = false;                    // the next boots have no PC card in the slot
    bool usbip = true;                      // the unit's USB drive appears on this PC when the program enables it (--nousbip: never)
    std::string state;                      // the state folder of what runs
    std::string screenshot;                 // window: save a picture here and end
    double screenshotAfter = 3.0;           // seconds
    bool screenshotSettings = false;        // of the Settings tab

    Config config() const                   // boot, with the settings applied
    {
        Config c = boot;
        c.cardBase = settings.card.empty() ? defaultCard : settings.card;
        c.cardOverlay = settings.protectCard ? state + "/card" : c.cardBase;     // same folder: written directly
        c.flashOverlay = settings.protectCard ? state + "/flash" : c.flashBase;  // the flash as the card
        c.heldKeys = holdOnce;
        c.noCard = noCard;
        c.usbip = usbip;
        c.cardMBps = settings.unitCardSpeed ? 1.0 : 0.0;
        c.effects = settings.effects;
        c.cpi = settings.cpi;
        return c;
    }
    // "power [card|nocard] [keys]": what the next power-on has. False = not understood.
    bool powerArguments(const std::string &line, std::string &error)
    {
        holdOnce.clear();
        std::istringstream words(line);
        std::string word;
        words >> word;
        while (words >> word) {
            if (word == "nocard") noCard = true;
            else if (word == "card") noCard = false;
            else if (!heldKeys(word, holdOnce)) { error = "power: unknown key in '" + word + "' (menu exit enter volume left right, joined by +)"; return false; }
        }
        return true;
    }
    LiveOptions options() const { return { settings.audio, settings.port, settings.latency, settings.volume }; }
};

int runTerminal(Session &session);
int runWindow(Session &session);

// One line typed at the terminal (panel control, "lcd", "load"); false = quit. Both front ends read them.
bool terminalCommand(Runner &runner, const std::string &line);
// Prints the LCD when it differs from `last`, and the program and MIDI port when they change.
void printLcd(const Snapshot &snapshot, std::string &last);
// "LEDs PC=1 MIDI=0 MENU=0 USB=1 TEMPO=0" when they changed since `last` (board only: the HLE machine has no LED packets)
void printLeds(const Snapshot &snapshot, std::string &last);
void printStatus(const Snapshot &snapshot, std::string &program, std::string &port);

} // namespace vemu
