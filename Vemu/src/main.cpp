#include "board/usbhost.h"
#include "live.h"
#include "machine.h"
#include "panelkeys.h"
#include "unit.h"
#include "board/board.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <sstream>
#include <strings.h>

namespace fs = std::filesystem;
using vemu::Config;
using vemu::Machine;

namespace {

const char USAGE[] =
    "usage: vemu run [SYNTH] [options]               switch the unit on: front panel window, sound, MIDI\n"
    "       vemu render [SYNTH] OUT.wav [options] < events\n"
    "       vemu board [options]                     the hardware without a front end (tests, USB host, dumps)\n"
    "  SYNTH           nothing: the unit itself, the emulated hardware booting from its NOR chip, as the real one does;\n"
    "                  a name in Vemu/build/synths (make synths) or a path to an instrument.elf: that build of our\n"
    "                  own, started directly on the HLE machine\n"
    "  --blocks N      render: length in 32-frame blocks (1378 = 1 s); default: last event + 1 s\n"
    "  --bits 16|32    render: WAV sample size (default 16)\n"
    "run:\n"
    "  --on            the unit starts switched on (scripts). Without it the unit starts off: the window marks keys to\n"
    "                  hold at power-on, POWER switches on (terminal: type power); render always starts on\n"
    "  --audio DEV     ALSA device (default 'default'); 'none' = silent, paced by the clock\n"
    "  --port NAME     MIDI port name (default 'VariOS MIDI (sim)', which gui/ looks for)\n"
    "  --latency N     audio buffer in frames (default 768)\n"
    "  --volume X      output gain (default 1)\n"
    "  --no-window     front panel on the terminal only (automatic without a display)\n"
    "  --screenshot F  save the window as a PNG and end; --after S: after S seconds (default 3)\n"
    "events, one per line, '#' starts a comment:\n"
    "  <block> <status hex> <data1> <data2>      MIDI message\n"
    "  <block> sx F0 .. F7                       SysEx (hex bytes)\n"
    "  <block> panel <hex>                       raw front-panel packet\n"
    "  <block> key <name> | enc <n> | knob <k> <v>   front-panel control (key down <name> / up <name>: held keys)\n"
    "  <block> poke <where> <hex bytes>          write the synth's memory (SYNTH only); where: SYMBOL[+N] or 0xADDRESS\n"
    "  <block> peek <where> <count>              print memory (SYNTH only)\n"
    "board events (no SYNTH): 'ms status d1 d2' (d1 d2 decimal), 'sx ms F0 .. F7', 'lcd ms', 'leds ms', 'dump ms FILE',\n"
    "  'host ms on|off', 'usbw ms IMG' (a host writes IMG to the unit's USB disk)\n"
    "the unit (no SYNTH):\n"
    "  --card FILE.img the PC card (default state/roland/card.img, see tools/mkcard.py); beside it the chips' files:\n"
    "                  nor.bin (boot code, made from dumps/sysdump/FLASH.BIN), nand.img, eeprom.bin\n"
    "  --no-card       power on with no PC card in the slot (the unit boots from its internal flash)\n"
    "  --hold KEYS     keys held down at power-on, e.g. menu+left (menu exit enter volume left right); first boot only\n"
    "  --nousbip       run: do not plug the unit's USB into this PC. By default, whenever the program enables its USB disk\n"
    "                  (OS 1.07's VARIOS_DRV, MENU+<CURSOR+VOLUME/ENTER boots), the PC sees it as the real unit's (vhci-hcd,\n"
    "                  set up by tools/usbip-host.sh with sudo and SUDO_PASS of ~/.env). 'board' never plugs it in\n"
    "common options:\n"
    "  --root DIR      the VariOS research folder (default: the folder that holds Vemu/)\n"
    "  --state DIR     SYNTH: where the unit's file changes go; for 'run' it also protects the card and ignores the\n"
    "                  saved settings\n"
    "  --card DIR      SYNTH: the PC card folder (default: ROOT/MyCard); 'run' writes into it as the unit writes its\n"
    "                  card; 'render' never does\n"
    "  --protect-card  SYNTH, run: leave the card folder unchanged, changes go to the state folder\n"
    "  --ram FILE      SYNTH: SDRAM dump to start from (default: ROOT/dumps/sysdump/RAM.BIN if present); 'none'\n"
    "  --cpi X         SYNTH: CPU cycles per instruction behind the load the synth measures (default 0.9,\n"
    "                  from tests/calibrate.py)\n"
    "  --card-speed N  SYNTH: card read speed in MB/s (default 0 = instant)\n"
    "  --no-effects    SYNTH: dry sound: do not run the effects routines and the effects chip\n"
    "  --effects-thread  SYNTH render: run the effects chip on a second thread (live mode always does)\n"
    "  --verbose       SYNTH: report accesses to hardware that is not emulated\n";

enum Kind { MIDI, PANEL, POKE, PEEK };
struct Event { long block; Kind kind; std::vector<uint8_t> bytes; uint32_t raw; std::string where; };

bool parseEvents(std::istream &in, std::vector<Event> &out)
{
    std::string line;
    for (int n = 1; std::getline(in, line); n++) {
        line = line.substr(0, line.find('#'));
        std::istringstream s(line);
        Event e{ 0, MIDI, {}, 0, "" };
        std::string what;
        if (!(s >> e.block)) { if (line.find_first_not_of(" \t\r") == std::string::npos) continue; }
        else if (s >> what) {
            unsigned v;
            if (what == "sx") {
                while (s >> std::hex >> v) e.bytes.push_back((uint8_t)v);
            } else if (what == "panel") {
                e.kind = PANEL;
                if (s >> std::hex >> e.raw) { out.push_back(e); continue; }
            } else if (what == "key" || what == "enc" || what == "knob") {
                std::string rest;
                std::getline(s, rest);
                std::vector<uint32_t> packets;
                if (vemu::panelCommand(what == "key" ? rest : what + rest, packets)) {
                    e.kind = PANEL;
                    for (uint32_t p : packets) { e.raw = p; out.push_back(e); }
                    continue;
                }
            } else if (what == "poke") {
                e.kind = POKE;
                if (s >> e.where) while (s >> std::hex >> v) e.bytes.push_back((uint8_t)v);
            } else if (what == "peek") {
                e.kind = PEEK;
                if (s >> e.where >> e.raw && e.raw >= 1 && e.raw <= 256) { out.push_back(e); continue; }
            } else {
                const unsigned status = (unsigned)std::strtoul(what.c_str(), nullptr, 16);
                if (status >= 0x80 && status <= 0xFF) {
                    e.bytes.push_back((uint8_t)status);
                    while (e.bytes.size() < 3 && s >> v) e.bytes.push_back((uint8_t)v);
                }
            }
            if (!e.bytes.empty()) { out.push_back(e); continue; }
        }
        std::fprintf(stderr, "vemu: event line %d not understood\n", n);
        return false;
    }
    return true;
}

// SYMBOL, SYMBOL+N or 0xADDRESS; 0 = unknown or outside SDRAM
uint32_t address(const Machine &m, const std::string &where, size_t size)
{
    const size_t plus = where.find('+');
    const std::string name = where.substr(0, plus);
    uint32_t a = name.rfind("0x", 0) == 0 ? (uint32_t)std::strtoul(name.c_str(), nullptr, 16) : m.symbol(name);
    if (a && plus != std::string::npos) a += (uint32_t)std::strtoul(where.c_str() + plus + 1, nullptr, 0);
    return a && vemu::Bus::isRam(a) && vemu::Bus::isRam(a + (uint32_t)size - 1) ? a : 0;
}

void wavHeader(FILE *f, uint32_t frames, int bits)
{
    const uint32_t frameBytes = 2 * bits / 8, data = frames * frameBytes;
    const uint32_t h[11] = { 0x46464952, 36 + data, 0x45564157, 0x20746d66, 16, 0x00020001, vemu::SAMPLE_RATE,
                             vemu::SAMPLE_RATE * frameBytes, frameBytes | (uint32_t)bits << 16, 0x61746164, data };
    std::fwrite(h, 4, 11, f);
}

} // namespace

// vemu board [IMAGE] [--seconds S] [--trace]: boots a Roland program on the emulated hardware and reports what it did
static int boardMain(int argc, char **argv)
{
    vemu::Board::Options o;
    double seconds = 1;
    std::string wavPath;
    bool withEvents = false, noHost = false, usbTest = false;
    std::string usbDump, usbWrite, usbFiles;
    double usbAfter = 0, usbAudio = 0;
    std::vector<std::string> usbPress;
    std::vector<uint32_t> peeks;
    std::string ramOut;
    std::error_code ec;
    const std::filesystem::path root = std::filesystem::read_symlink("/proc/self/exe", ec).parent_path().parent_path().parent_path();
    o.norFactory = (root / "dumps/sysdump/FLASH.BIN").string();
    o.card = (root / "Vemu/state/roland/card.img").string();
    o.eeprom = (root / "Vemu/state/roland/eeprom.bin").string();
    o.nand = (root / "Vemu/state/roland/nand.img").string();
    o.nor = (root / "Vemu/state/roland/nor.bin").string();
    for (int i = 2; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "--seconds" && i + 1 < argc) seconds = std::atof(argv[++i]);
        else if (a == "--trace") o.trace = true;
        else if (a == "--usb-test") usbTest = true;                  // after --seconds: a host enumerates the mass storage and reads sector 0..
        else if (a == "--usb-write" && i + 1 < argc) usbWrite = argv[++i];   // write that image to the disk, then run --usb-after more seconds
        else if (a == "--usb-press" && i + 1 < argc) usbPress.push_back(argv[++i]);   // after the write: press that key (wait 1 s between)
        else if (a == "--usb-after" && i + 1 < argc) usbAfter = std::atof(argv[++i]);
        else if (a == "--usb-audio" && i + 1 < argc) usbAudio = std::atof(argv[++i]);
        else if (a == "--usb-files" && i + 1 < argc) usbFiles = argv[++i];     // after --seconds: send each line of that file (hex SysEx) to Proxy's bulk file service   // after --seconds: a host plays a 1 kHz sine (-6 dBFS) to USBAudio for that long
        else if (a == "--usb-dump" && i + 1 < argc) usbDump = argv[++i];
        else if (a == "--fast") o.profile = false;
        else if (a == "--no-thread") o.chipThread = false;
        else if (a == "--no-host") noHost = true;
        else if (a == "--wav" && i + 1 < argc) wavPath = argv[++i];
        else if (a == "--events") withEvents = true;
        else if (a == "--card" && i + 1 < argc) o.card = argv[++i];
        else if (a == "--eeprom" && i + 1 < argc) o.eeprom = argv[++i];
        else if (a == "--no-card") o.card.clear();
        else if (a == "--no-nand") o.nand.clear();
        else if (a == "--nor" && i + 1 < argc) o.nor = argv[++i];
        else if (a == "--nand" && i + 1 < argc) o.nand = argv[++i];
        else if (a == "--hold" && i + 1 < argc) { if (!vemu::heldKeys(argv[++i], o.heldKeys)) { std::fprintf(stderr, "vemu: unknown key in --hold\n"); return 2; } }
        else if (a == "--blank-eeprom") o.eeprom.clear();
        else if (a == "--dump-ram" && i + 1 < argc) ramOut = argv[++i];
        else if (a == "--peek" && i + 1 < argc) peeks.push_back((uint32_t)std::strtoul(argv[++i], nullptr, 16));
        else if (a == "--trace-limit" && i + 1 < argc) o.traceLimit = (unsigned)std::atoi(argv[++i]);
        else { std::fputs(USAGE, stderr); return 2; }
    }
    vemu::Board board;
    std::string error;
    if (!board.load(o, error)) { std::fprintf(stderr, "vemu: %s\n", error.c_str()); return 1; }
    if (noHost) board.usb().setHost(false, 0);
    // MIDI from stdin, one message per line: "ms status(hex) data1 data2" (data in decimal), e.g. "3000 90 60 100"
    struct Ev { double ms; uint8_t m[3]; unsigned n; std::vector<uint8_t> sysex; std::vector<uint32_t> panel; bool leds = false; bool lcd = false; int host = -1; std::string dump = std::string(); std::string usbImage = std::string(); };
    std::vector<Ev> events;
    if (!wavPath.empty() || withEvents) {
        static char line[16384];                   // a SysEx line can be long (Proxy's WRITE: about 1.4 KB of hex)
        while (std::fgets(line, sizeof line, stdin)) {
            double ms; unsigned st, a = 0, b = 0;
            if (!std::strncmp(line, "key ", 4)) {                 // "key ms enter": a panel control (menu exit enter left right preview, enc N, knob N V)
                char *e; ms = std::strtod(line + 4, &e);
                std::vector<uint32_t> packets;
                if (vemu::panelCommand(e, packets)) {
                    if (packets.size() == 2) {          // a key: press, then release 120 ms later (some programs need the gap)
                        events.push_back({ ms, {}, 0, {}, { packets[0] } });
                        events.push_back({ ms + 120, {}, 0, {}, { packets[1] } });
                    } else events.push_back({ ms, {}, 0, {}, packets });
                }
                continue;
            }
            if (!std::strncmp(line, "leds ", 5)) {                // "leds ms": print the front-panel LEDs at that time
                Ev e{ std::strtod(line + 5, nullptr), {}, 0, {}, {} };
                e.leds = true;
                events.push_back(e);
                continue;
            }
            if (!std::strncmp(line, "lcd ", 4)) {                  // "lcd ms": print the LCD at that time
                Ev e{ std::strtod(line + 4, nullptr), {}, 0, {}, {} };
                e.lcd = true;
                events.push_back(e);
                continue;
            }
            if (!std::strncmp(line, "dump ", 5)) {                // "dump ms FILE": write the 64 MB SDRAM to FILE at that time
                char *e;
                Ev ev{ std::strtod(line + 5, &e), {}, 0, {}, {} };
                while (*e == ' ') e++;
                ev.dump = e;
                while (!ev.dump.empty() && (ev.dump.back() == '\n' || ev.dump.back() == '\r' || ev.dump.back() == ' ')) ev.dump.pop_back();
                events.push_back(ev);
                continue;
            }
            if (!std::strncmp(line, "usbw ", 5)) {                // "usbw ms IMG": a host writes IMG to the unit's USB disk (as a PC copying files)
                char *e;
                Ev ev{ std::strtod(line + 5, &e), {}, 0, {}, {} };
                while (*e == ' ') e++;
                ev.usbImage = e;
                while (!ev.usbImage.empty() && (ev.usbImage.back() == '\n' || ev.usbImage.back() == '\r' || ev.usbImage.back() == ' ')) ev.usbImage.pop_back();
                events.push_back(ev);
                continue;
            }
            if (!std::strncmp(line, "host ", 5)) {                // "host ms on|off": plug / pull the USB cable (a host on the bus)
                char *e;
                Ev ev{ std::strtod(line + 5, &e), {}, 0, {}, {} };
                while (*e == ' ') e++;
                ev.host = !std::strncmp(e, "on", 2) ? 1 : 0;
                events.push_back(ev);
                continue;
            }
            if (!std::strncmp(line, "pk ", 3)) {                  // "pk ms CC A B C": a raw panel packet (hex bytes)
                char *e; ms = std::strtod(line + 3, &e);
                unsigned c[4] = {};
                if (std::sscanf(e, "%x %x %x %x", &c[0], &c[1], &c[2], &c[3]) >= 3) events.push_back({ ms, {}, 0, {}, { c[0] | c[1] << 8 | c[2] << 16 | c[3] << 24 } });
                continue;
            }
            if (!std::strncmp(line, "sx ", 3)) {                  // "sx ms F0 41 ... F7": a whole System Exclusive message (hex)
                char *e; ms = std::strtod(line + 3, &e);
                std::vector<uint8_t> v;
                for (char *p = e; *p;) { char *q; const long x = std::strtol(p, &q, 16); if (q == p) break; v.push_back((uint8_t)x); p = q; }
                events.push_back({ ms, {}, 0, v, {} });
                continue;
            }
            const int got = std::sscanf(line, "%lf %x %u %u", &ms, &st, &a, &b);
            if (got >= 3) events.push_back({ ms, { (uint8_t)st, (uint8_t)a, (uint8_t)b }, (st & 0xF0) == 0xC0 || (st & 0xF0) == 0xD0 ? 2u : 3u, {}, {} });
        }
    }
    std::stable_sort(events.begin(), events.end(), [](const Ev &a, const Ev &b) { return a.ms < b.ms; });
    std::vector<int16_t> pcm;
    unsigned replies = 0;
    std::vector<uint8_t> assembling;
    board.usb().fromUnit = [&](const uint8_t *p, unsigned n) {           // put System Exclusive replies together
        for (unsigned i = 0; i + 4 <= n; i += 4) {
            const unsigned cin = p[i] & 15;
            const unsigned len = cin == 4 || cin == 7 ? 3 : cin == 6 ? 2 : cin == 5 ? 1 : 0;
            if (!len) continue;
            assembling.insert(assembling.end(), p + i + 1, p + i + 1 + len);
            if (cin != 4) {
                replies++;
                if (std::getenv("VEMU_REPLIES") && (assembling.size() > 10 || std::getenv("VEMU_REPLIES")[0] == 'f')) {
                    std::printf("reply:");
                    const size_t shown = std::getenv("VEMU_REPLIES")[0] == 'f' ? assembling.size() : 12;      // VEMU_REPLIES=full: whole messages
                    for (size_t k = 0; k < shown && k < assembling.size(); k++) std::printf(" %02X", assembling[k]);
                    std::printf("\n");
                }
                assembling.clear();
            }
        }
    };
    board.audioOut = [&](const int32_t *blk) { for (unsigned i = 0; i < vemu::BOARD_BLOCK_FRAMES * 2; i++) pcm.push_back((int16_t)(blk[i] >> 16)); };
    const auto t0 = std::chrono::steady_clock::now();
    {
        const uint64_t total = (uint64_t)(seconds * vemu::BOARD_CPU_HZ);
        size_t next = 0;
        for (uint64_t done = 0; done < total && !board.failed(); done += 200000) {      // 1 ms steps
            while (next < events.size() && events[next].ms * 1e-3 * vemu::BOARD_CPU_HZ <= (double)done) {
                if (!events[next].usbImage.empty()) {
                    vemu::UsbHost host(board.usbDisk(), [&](uint64_t c) { board.run(c); });
                    std::string err;
                    uint32_t last = 0, bs = 0;
                    std::vector<uint8_t> img;
                    if (FILE *f = std::fopen(events[next].usbImage.c_str(), "rb")) { uint8_t b[4096]; size_t n; while ((n = std::fread(b, 1, sizeof b, f)) > 0) img.insert(img.end(), b, b + n); std::fclose(f); }
                    if (!host.connect(err) || !host.capacity(last, bs, err)) std::printf("usbw %.0f ms: %s\n", events[next].ms, err.c_str());
                    else {
                        for (uint32_t at = 0; at < last && (size_t)at * 512 < img.size(); at += 64) {
                            const uint32_t n = std::min<uint32_t>(64, last - at);
                            std::vector<uint8_t> part(img.begin() + at * 512, img.begin() + std::min<size_t>(img.size(), ((size_t)at + n) * 512));
                            part.resize((size_t)n * 512);
                            if (!host.writeSectors(at, part, err)) { std::printf("usbw %.0f ms: write %u: %s\n", events[next].ms, at, err.c_str()); break; }
                        }
                        std::printf("usbw %.0f ms: wrote %zu bytes\n", events[next].ms, img.size());
                    }
                } else if (!events[next].dump.empty()) {
                    if (FILE *f = std::fopen(events[next].dump.c_str(), "wb")) { std::fwrite(board.ramPtr(0x8C000000u), 1, vemu::Bus::RAM_SIZE, f); std::fclose(f); }
                } else if (events[next].host >= 0) board.usb().setHost(events[next].host == 1, board.now());
                else if (events[next].lcd)
                    std::printf("lcd %.0f ms: [%s] [%s]\n", events[next].ms, board.lcdRaw(0).c_str(), board.lcdRaw(1).c_str());
                else if (events[next].leds) {
                    uint8_t v[vemu::LED_COUNT];
                    for (unsigned i = 0; i < vemu::LED_COUNT; i++) v[i] = board.panel().led(vemu::LED_ROW[i], vemu::LED_COLUMN[i]);
                    std::printf("leds %.0f ms: %s\n", events[next].ms, vemu::ledText(v).c_str());
                } else if (!events[next].panel.empty()) {
                    for (uint32_t w : events[next].panel) { const uint8_t pk[4] = { (uint8_t)w, (uint8_t)(w >> 8), (uint8_t)(w >> 16), (uint8_t)(w >> 24) }; board.panel().send(pk, board.now()); }
                } else if (!events[next].sysex.empty()) board.midiIn(events[next].sysex.data(), (unsigned)events[next].sysex.size());
                else board.midiIn(events[next].m, events[next].n);
                next++;
            }
            board.run(std::min<uint64_t>(200000, total - done));
        }
    }
    if (usbAudio > 0 && !board.failed()) {          // USB Audio Class playback into the M66291 (bare/uac.c): iso OUT on EP1, feedback on EP2
        vemu::M66291 &chip = board.usbDisk();
        vemu::UsbHost host(chip, [&](uint64_t c) { board.run(c); });
        std::string err;
        const bool ok = host.connect(err) || err == "no bulk endpoints in the configuration";
        std::vector<uint8_t> none;
        const uint8_t alt1[8] = { 0x01, 11, 1, 0, 1, 0, 0, 0 };            // SET_INTERFACE 1, alt 1
        if (!ok) std::printf("usb audio: %s\n", err.c_str());
        else if (!host.control(alt1, none, err)) std::printf("usb audio: SET_INTERFACE: %s\n", err.c_str());
        else {
            std::printf("usb audio: device %04X:%04X, config %zu bytes\n", host.device[8] | host.device[9] << 8, host.device[10] | host.device[11] << 8, host.config.size());
            const uint64_t ms = vemu::BOARD_CPU_HZ / 1000;
            unsigned sent = 0, naks = 0, fbs = 0, acc = 0;
            uint32_t fb = 0;
            double phase = 0;
            for (unsigned t = 0; t < (unsigned)(usbAudio * 1000) && !board.failed(); t++) {
                acc += 441;
                const unsigned frames = acc / 10;
                acc %= 10;
                std::vector<uint8_t> pk;
                for (unsigned f = 0; f < frames; f++) {
                    const int16_t v = (int16_t)(16384 * std::sin(phase));
                    phase += 2 * M_PI * 1000 / 44100;
                    for (int c = 0; c < 2; c++) { pk.push_back((uint8_t)v); pk.push_back((uint8_t)(v >> 8)); }
                }
                if (chip.busOut(1, pk.data(), pk.size()) == vemu::M66291::ACK) sent++; else naks++;
                std::vector<uint8_t> f;
                if (chip.busIn(2, f) == vemu::M66291::ACK && f.size() == 3) { fbs++; fb = (uint32_t)(f[0] | f[1] << 8 | f[2] << 16); }
                board.run(ms);
            }
            std::printf("usb audio: %u packets taken, %u refused, %u feedback (last %.3f kHz)\n", sent, naks, fbs, fb / 16384.0);
        }
    }
    if (!usbFiles.empty() && !board.failed()) {     // Proxy's file service on the M66291 (bare/usbfiles.c): bulk EP 4 OUT, EP 5 IN
        vemu::UsbHost host(board.usbDisk(), [&](uint64_t c) { board.run(c); });
        std::string err;
        if (!host.connect(err)) std::printf("usb files: %s\n", err.c_str());
        else {
            std::printf("usb files: device %04X:%04X\n", host.device[8] | host.device[9] << 8, host.device[10] | host.device[11] << 8);
            std::ifstream in(usbFiles);
            for (std::string line; std::getline(in, line);) {
                std::vector<uint8_t> rq, rp;
                std::istringstream hex(line);
                for (std::string b; hex >> b;) rq.push_back((uint8_t)std::stoul(b, nullptr, 16));
                if (rq.empty()) continue;
                if (!host.fileRequest(rq, rp, err)) { std::printf("usb files: %s\n", err.c_str()); break; }
                std::printf("usb files reply:");
                for (uint8_t b : rp) std::printf(" %02X", b);
                std::printf("\n");
            }
        }
    }
    if (usbTest && !board.failed()) {
        vemu::UsbHost host(board.usbDisk(), [&](uint64_t c) { board.run(c); });
        std::string err;
        if (!host.connect(err)) { std::printf("usb: %s\n", err.c_str()); }
        else {
            std::printf("usb: device %04X:%04X class %02X\n", host.device[8] | host.device[9] << 8, host.device[10] | host.device[11] << 8, host.device[4]);
            uint32_t last = 0, bs = 0;
            if (!host.capacity(last, bs, err)) std::printf("usb: capacity: %s\n", err.c_str());
            else {
                std::printf("usb: %u blocks of %u bytes\n", last + 1, bs);
                std::vector<uint8_t> s;
                if (host.readSectors(0, 1, s, err)) { for (int i = 0; i < 64; i++) std::printf("%02X%s", s[i], i % 16 == 15 ? "\n" : " "); }
                else std::printf("usb: read: %s\n", err.c_str());
                if (!usbWrite.empty()) {
                    FILE *f = std::fopen(usbWrite.c_str(), "rb");
                    std::vector<uint8_t> img;
                    if (f) { uint8_t b[4096]; size_t n; while ((n = std::fread(b, 1, sizeof b, f)) > 0) img.insert(img.end(), b, b + n); std::fclose(f); }
                    for (uint32_t at = 0; at < last && at * 512 < img.size(); at += 64) {
                        const uint32_t n = std::min<uint32_t>(64, last - at);
                        std::vector<uint8_t> part(img.begin() + at * 512, img.begin() + std::min<size_t>(img.size(), (at + n) * 512));
                        part.resize((size_t)n * 512);
                        if (!host.writeSectors(at, part, err)) { std::printf("usb: write %u: %s\n", at, err.c_str()); break; }
                    }
                    std::printf("usb: wrote %zu bytes\n", img.size());
                    board.run((uint64_t)(usbAfter * vemu::BOARD_CPU_HZ));
                    for (const std::string &k : usbPress) {
                        std::vector<uint32_t> packets;
                        if (!vemu::panelCommand((" " + k).c_str(), packets)) continue;
                        for (size_t i = 0; i < packets.size(); i++) {
                            const uint32_t w = packets[i];
                            const uint8_t pk[4] = { (uint8_t)w, (uint8_t)(w >> 8), (uint8_t)(w >> 16), (uint8_t)(w >> 24) };
                            board.panel().send(pk, board.now());
                            board.run(vemu::BOARD_CPU_HZ / 8);
                        }
                        board.run(vemu::BOARD_CPU_HZ * 2);
                        std::printf("after %s: %s | %s\n", k.c_str(), board.lcdRaw(0).c_str(), board.lcdRaw(1).c_str());
                    }
                }
                if (!usbDump.empty()) {
                    FILE *f = std::fopen(usbDump.c_str(), "wb");
                    for (uint32_t lbaNext = 0; f && lbaNext <= last; lbaNext += 64) {
                        const unsigned n = std::min<uint32_t>(64, last + 1 - lbaNext);
                        if (!host.readSectors(lbaNext, n, s, err)) { std::printf("usb: read %u: %s\n", lbaNext, err.c_str()); break; }
                        std::fwrite(s.data(), 1, s.size(), f);
                    }
                    if (f) std::fclose(f);
                }
            }
        }
    }
    const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    if (!ramOut.empty()) if (FILE *f = std::fopen(ramOut.c_str(), "wb")) { std::fwrite(board.ramPtr(0x8C000000u), 1, vemu::Bus::RAM_SIZE, f); std::fclose(f); }
    board.report(stdout);
    for (uint32_t a : peeks) {
        std::printf("peek %08X:", a);
        for (int i = 0; i < 16; i++) { uint32_t v; std::memcpy(&v, board.ramPtr(a + 4 * (uint32_t)i), 4); std::printf(" %08X", v); }
        std::printf("\n");
    }
    std::printf("%.2f s of unit time in %.2f s; audio blocks %llu, underruns %llu\n", seconds, took,
                (unsigned long long)board.blocks(), (unsigned long long)board.underruns());
    if (withEvents) std::printf("SysEx replies completed: %u\n", replies);
    if (!wavPath.empty()) {
        FILE *f = std::fopen(wavPath.c_str(), "wb");
        if (f) {
            const uint32_t bytes = (uint32_t)(pcm.size() * 2), rate = vemu::BOARD_SAMPLE_RATE;
            auto w32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
            auto w16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
            std::fwrite("RIFF", 1, 4, f); w32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f);
            w32(16); w16(1); w16(2); w32(rate); w32(rate * 4); w16(4); w16(16);
            std::fwrite("data", 1, 4, f); w32(bytes);
            std::fwrite(pcm.data(), 2, pcm.size(), f);
            std::fclose(f);
            int peak = 0; for (int16_t v : pcm) peak = std::max(peak, std::abs((int)v));
            std::printf("wrote %s: %.2f s, peak %d\n", wavPath.c_str(), (double)pcm.size() / 2 / rate, peak);
        }
    }
    return board.failed() ? 1 : 0;
}

int main(int argc, char **argv)
{
    if (argc > 1 && std::string(argv[1]) == "--version") { std::printf("Vemu %s\n", VEMU_VERSION); return 0; }
    if (argc > 1 && std::string(argv[1]) == "board") return boardMain(argc, argv);
    std::vector<std::string> args;
    std::string root, card, state, ramFile;
    bool on = false;
    Config config;
    vemu::Session session;
    std::vector<std::function<void(vemu::Settings &)>> given;      // command line over saved settings
    bool window = std::getenv("DISPLAY") || std::getenv("WAYLAND_DISPLAY");
    long blocks = -1;
    int bits = 16;
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        auto value = [&]() -> std::string {
            if (i + 1 >= argc) { std::fprintf(stderr, "vemu: %s needs a value\n", a.c_str()); std::exit(2); }
            return argv[++i];
        };
        if (a == "--root") root = value();
        else if (a == "--on") on = true;
        else if (a == "--no-card") session.noCard = true;
        else if (a == "--nousbip") session.usbip = false;
        else if (a == "--hold") {
            if (!vemu::heldKeys(value(), session.holdOnce)) { std::fputs(USAGE, stderr); return 2; }
        }
        else if (a == "--card") { card = value(); given.push_back([&card](vemu::Settings &t) { t.card = card; }); }
        else if (a == "--protect-card") given.push_back([](vemu::Settings &t) { t.protectCard = true; });
        else if (a == "--state") state = value();
        else if (a == "--ram") ramFile = value();
        else if (a == "--cpi") {
            config.cpi = std::atof(value().c_str());
            given.push_back([&config](vemu::Settings &t) { t.cpi = config.cpi; });
        }
        else if (a == "--card-speed") {
            config.cardMBps = std::atof(value().c_str());
            given.push_back([&config](vemu::Settings &t) { t.unitCardSpeed = config.cardMBps > 0; });
        }
        else if (a == "--blocks") blocks = std::atol(value().c_str());
        else if (a == "--bits") bits = std::atoi(value().c_str());
        else if (a == "--audio") { const std::string v = value(); given.push_back([v](vemu::Settings &t) { t.audio = v; }); }
        else if (a == "--port") { const std::string v = value(); given.push_back([v](vemu::Settings &t) { t.port = v; }); }
        else if (a == "--latency") {
            const int v = std::atoi(value().c_str());
            if (v < 64) { std::fputs(USAGE, stderr); return 2; }
            given.push_back([v](vemu::Settings &t) { t.latency = (unsigned)v; });
        }
        else if (a == "--volume") {
            const double v = std::atof(value().c_str());
            given.push_back([v](vemu::Settings &t) { t.volume = v; });
        }
        else if (a == "--verbose") config.verbose = true;
        else if (a == "--no-effects") {
            config.effects = false;
            given.push_back([](vemu::Settings &t) { t.effects = false; });
        }
        else if (a == "--effects-thread") config.effectsThread = true;
        else if (a == "--no-window") window = false;
        else if (a == "--screenshot") session.screenshot = value();
        else if (a == "--screenshot-settings") session.screenshotSettings = true;
        else if (a == "--after") session.screenshotAfter = std::atof(value().c_str());
        else if (a.rfind("--", 0) == 0) { std::fputs(USAGE, stderr); return 2; }
        else args.push_back(a);
    }
    // run [SYNTH]; render [SYNTH] OUT.wav. No SYNTH: the unit itself.
    const bool running = (args.size() == 1 || args.size() == 2) && args[0] == "run";
    const bool rendering = (args.size() == 2 || args.size() == 3) && args[0] == "render";
    if ((!running && !rendering) || (bits != 16 && bits != 32) || config.cpi <= 0) {
        std::fputs(USAGE, stderr);
        return 2;
    }
    const std::string wavOut = rendering ? args.back() : "";
    const std::string synth = (running ? args.size() == 2 : args.size() == 3) ? args[1] : "";

    std::error_code ec;
    const fs::path vemuDir = fs::read_symlink("/proc/self/exe", ec).parent_path().parent_path();
    if (root.empty()) root = vemuDir.parent_path().string();
    std::string name = synth;
    if (synth.empty()) {                                // the unit: its chips' files lie beside the card image
        config.board = true;
        std::string image = (vemuDir / "state/roland/card.img").string();
        if (!card.empty()) {
            if (!fs::is_regular_file(card, ec)) { std::fprintf(stderr, "vemu: --card %s: the unit needs a card image (a FILE.img)\n", card.c_str()); return 1; }
            image = fs::absolute(card).string();
            card.clear();
        }
        config.cardImage = image;
        config.heldKeys = session.holdOnce;
        name = "board";
    } else if (fs::is_regular_file(synth, ec)) {        // an instrument.elf from anywhere
        config.elf = fs::absolute(synth).string();
        name = fs::path(synth).stem().string();
    } else {
        config.elf = (vemuDir / "build/synths" / synth / "instrument.elf").string();
        if (!fs::is_regular_file(config.elf, ec)) {
            std::fprintf(stderr, "vemu: no build of %s (make synth-%s), and no such file\n", synth.c_str(), synth.c_str());
            return 1;
        }
    }
    config.firmware = root + "/re/vpd01.bin";
    config.ramDump = ramFile.empty() ? root + "/dumps/sysdump/RAM.BIN" : ramFile == "none" ? "" : ramFile;
    config.flashBase = root + "/dumps/varioflash/files";
    if (running) {
        // The card is the folder itself, written as the unit writes it. --state keeps a run apart (tests): the
        // saved settings are not read and every change, the card's too, goes into that folder.
        const bool apart = !state.empty();
        session.state = apart ? state : (vemuDir / "state" / name).string();
        session.defaultCard = root + "/MyCard";
        if (!apart) {
            session.settingsFile = (vemuDir / "state/settings.ini").string();
            session.settings.load(session.settingsFile);
        } else {
            session.settings.protectCard = true;
        }
        for (const auto &set : given) set(session.settings);
        config.flashOverlay = session.state + "/flash";
        session.boot = config;
        session.startOff = config.board && !on;         // the unit starts off unless a script says --on
        return window ? vemu::runWindow(session) : vemu::runTerminal(session);
    }
    // a render never changes the card
    if (state.empty()) state = (vemuDir / "build/render-state" / name).string();
    config.cardBase = card.empty() ? root + "/MyCard" : card;
    config.cardOverlay = state + "/card";
    config.flashOverlay = state + "/flash";

    vemu::Unit unit;
    std::string error;
    if (!unit.start(config, error)) { std::fprintf(stderr, "vemu: %s\n", error.c_str()); return 1; }

    std::vector<Event> events;
    if (!parseEvents(std::cin, events)) return 1;
    if (blocks < 0) {
        blocks = 0;
        for (const Event &e : events) blocks = std::max(blocks, e.block + 1);
        blocks += vemu::SAMPLE_RATE / vemu::BLOCK_FRAMES;
    }
    FILE *f = std::fopen(wavOut.c_str(), "wb");
    if (!f) { std::perror(wavOut.c_str()); return 1; }
    wavHeader(f, (uint32_t)(blocks * vemu::BLOCK_FRAMES), bits);
    unit.midiOut = [](const std::vector<uint8_t> &m, int cable) {
        std::printf("midi out (cable %d):", cable);
        for (uint8_t b : m) std::printf(" %02X", b);
        std::printf("\n");
    };

    double peak = 0, sum2 = 0;
    const auto start = std::chrono::steady_clock::now();
    size_t next = 0;
    unsigned starts = unit.starts();
    std::stable_sort(events.begin(), events.end(), [](const Event &a, const Event &b) { return a.block < b.block; });
    for (long b = 0; b < blocks; b++) {
        for (; next < events.size() && events[next].block <= b; next++) {
            const Event &e = events[next];
            if (e.kind == PANEL) unit.panel(e.raw);
            else if (e.kind == MIDI) unit.midi(e.bytes);
            else {
                const size_t n = e.kind == POKE ? e.bytes.size() : e.raw;
                Machine *machine = unit.machine();
                const uint32_t a = n && machine ? address(*machine, e.where, n) : 0;
                if (!a) { std::fprintf(stderr, "vemu: no such memory: %s\n", e.where.c_str()); return 1; }
                if (e.kind == POKE) std::memcpy(machine->ramPtr(a), e.bytes.data(), n);
                else {
                    std::printf("peek %ld %s:", b, e.where.c_str());
                    for (size_t i = 0; i < n; i++) std::printf(" %02X", machine->ramPtr(a)[i]);
                    std::printf("\n");
                }
            }
        }
        int32_t out[vemu::BLOCK_FRAMES * 2];
        unit.block(out);
        if (unit.starts() != starts) {
            starts = unit.starts();
            std::printf("block %ld: running %s\n", b, unit.program().c_str());
        }
        if (!unit.failure().empty()) break;
        for (int32_t v : out) {
            const double x = v / 2147483648.0;
            peak = std::max(peak, std::fabs(x));
            sum2 += x * x;
            if (bits == 32) std::fwrite(&v, 4, 1, f);
            else { const int16_t s = (int16_t)std::lrint(x * 32767); std::fwrite(&s, 2, 1, f); }
        }
    }
    std::fclose(f);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    if (!unit.failure().empty()) { std::fprintf(stderr, "vemu: %s\n", unit.failure().c_str()); return 1; }
    const double audio = (double)blocks * vemu::BLOCK_FRAMES / vemu::SAMPLE_RATE;
    std::printf("peak %.1f dBFS, rms %.1f dBFS\n", 20 * std::log10(peak + 1e-12),
                10 * std::log10(sum2 / (2.0 * blocks * vemu::BLOCK_FRAMES) + 1e-24));
    std::printf("load (at %.2f cycles per instruction): average %.0f %%, peak %.0f %%, blocks over budget %llu\n",
                config.cpi, 100 * unit.load().average, 100 * unit.load().peak,
                (unsigned long long)unit.load().overruns);
    std::printf("emulated %.2f s in %.2f s (%.1f x real time, %.0f million instructions per second)\n", audio, seconds,
                audio / seconds, unit.machine() ? unit.machine()->cpu().instructions / seconds / 1e6 : 0.0);
    std::printf("LCD |%.16s|\n    |%.16s|\n", unit.lcd().text[0], unit.lcd().text[1]);
    return 0;
}
