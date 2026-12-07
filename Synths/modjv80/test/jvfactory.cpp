// Makes the battery RAM file of an emulated JV-880 by running its "factory preset" utility (Nuked-SC55 backend,
// no GUI). Without it the emulator stays silent. Built and run by jvref.py.
//   jvfactory <rom folder> <nvram file> [keys]
// keys: u utility, e enter, < > data wheel, l r cursor, . wait. The LCD is printed after every key.
#include <cstdio>
#include <string>

#include "emu.h"
#include "lcd.h"

// the emulator only keeps the LCD text when someone watches it
struct Watch : LCD_Backend {
    bool Start(const lcd_t&) override { return true; }
    void Stop() override {}
    void Render() override {}
};

static void run(Emulator& emu, double seconds)
{
    for (long i = (long)(seconds * 1e9 / 600); i > 0; i--) emu.Step();
}

static void show(Emulator& emu, char key)
{
    const lcd_t& lcd = emu.GetLCD();
    std::string a, b;
    for (int i = 0; i < 24; i++) {
        auto text = [](uint8_t c) { return c >= 32 && c < 127 ? (char)c : '.'; };
        a += text(lcd.LCD_Data[i]);
        b += text(lcd.LCD_Data[40 + i]);
    }
    printf("%c |%s| |%s|\n", key, a.c_str(), b.c_str());
}

static void press(Emulator& emu, int button)
{
    emu.GetMCU().button_pressed = 1u << button;
    run(emu, 0.15);
    emu.GetMCU().button_pressed = 0;
    run(emu, 0.35);
}

int main(int argc, char** argv)
{
    if (argc < 3) return 2;
    const std::string dir = argv[1];
    RomsetInfo info;
    info.rom_paths[(size_t)RomLocation::ROM1]     = dir + "/jv880_rom1.bin";
    info.rom_paths[(size_t)RomLocation::ROM2]     = dir + "/jv880_rom2_1.0.1.bin";
    info.rom_paths[(size_t)RomLocation::WAVEROM1] = dir + "/jv880_waverom1.bin";
    info.rom_paths[(size_t)RomLocation::WAVEROM2] = dir + "/jv880_waverom2.bin";
    if (!LoadRomset(info, nullptr)) { fprintf(stderr, "cannot read the ROMs\n"); return 1; }
    Watch    watch;
    Emulator emu;
    if (!emu.Init({.lcd_backend = &watch, .nvram_filename = argv[2]}) || !emu.LoadRoms(Romset::JV880, info)) return 1;
    emu.Reset();
    run(emu, 4.0);
    show(emu, ' ');
    for (const char* k = argc > 3 ? argv[3] : ""; *k; k++) {
        switch (*k) {
        case 'u': press(emu, MCU_BUTTON_UTILITY); break;
        case 'e': press(emu, MCU_BUTTON_ENTER); break;
        case 'l': press(emu, MCU_BUTTON_CURSOR_L); break;
        case 'r': press(emu, MCU_BUTTON_CURSOR_R); break;
        case '<': MCU_EncoderTrigger(emu.GetMCU(), 0); run(emu, 0.5); break;
        case '>': MCU_EncoderTrigger(emu.GetMCU(), 1); run(emu, 0.5); break;
        default: run(emu, 1.0); break;
        }
        show(emu, *k);
    }
    return 0;    // the emulator writes the battery RAM when it is destroyed
}
