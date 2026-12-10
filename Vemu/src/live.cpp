#include "live.h"
#include "panelkeys.h"

#include <chrono>
#include <csignal>
#include <cstdio>
#include <poll.h>
#include <sstream>
#include <unistd.h>

namespace vemu {

namespace {

volatile std::sig_atomic_t quit = 0;
void onSignal(int) { quit = 1; }

} // namespace

void printLcd(const Snapshot &s, std::string &last)
{
    const std::string now(&s.lcd.text[0][0], 32);
    if (now == last) return;
    last = now;
    // user characters and the block graph character have no ASCII shape
    char row[2][17] = {};
    for (int r = 0; r < 2; r++)
        for (int i = 0; i < 16; i++) {
            const unsigned char ch = (unsigned char)s.lcd.text[r][i];
            row[r][i] = ch >= 32 && ch < 127 ? (char)ch : ch ? '#' : ' ';
        }
    std::printf("LCD |%s|\n    |%s|\n", row[0], row[1]);
    std::fflush(stdout);
}

void printLeds(const Snapshot &s, std::string &last)
{
    if (!s.ledsDriven) return;
    const std::string text = ledText(s.leds);
    if (text == last) return;
    last = text;
    std::printf("LEDs %s\n", text.c_str());
    std::fflush(stdout);
}

void printStatus(const Snapshot &s, std::string &program, std::string &port)
{
    if (!s.program.empty() && s.program != program) {
        program = s.program;
        std::printf("Vemu: running %s\n", program.c_str());
    }
    if (s.port != port) {
        port = s.port;
        if (port.empty()) std::printf("Vemu: MIDI port gone\n");
        else std::printf("Vemu: MIDI port \"%s\"\n", port.c_str());
        std::fflush(stdout);
    }
}

bool terminalCommand(Runner &runner, const std::string &line)
{
    std::istringstream s(line);
    std::string word;
    if (!(s >> word)) return true;
    if (word == "quit" || word == "q") return false;
    const Snapshot now = runner.snapshot();
    if (word == "leds") {
        if (now.ledsDriven) std::printf("LEDs %s\n", ledText(now.leds).c_str());
        else std::printf("LEDs: not driven by the program (run SYNTH has no front-panel processor)\n");
        return true;
    }
    if (word == "lcd") {
        std::string none;
        printLcd(now, none);
        return true;
    }
    if (word == "load") {
        std::printf("render: last %.0f %%, average %.0f %%, peak %.0f %%, %llu blocks over budget\n",
                    100 * now.load.last, 100 * now.load.average, 100 * now.load.peak,
                    (unsigned long long)now.load.overruns);
        std::fflush(stdout);
        return true;
    }
    // "note 60 [velocity]", "off 60", "cc 91 127", "pc 3" on MIDI channel 1
    int a = -1, b = -1;
    if (word == "note" || word == "off" || word == "cc" || word == "pc") {
        s >> a >> b;
        if (a >= 0 && a <= 127 && b <= 127) {
            if (word == "note") runner.midi({ 0x90, (uint8_t)a, (uint8_t)(b < 0 ? 100 : b) });
            else if (word == "off") runner.midi({ 0x80, (uint8_t)a, 0 });
            else if (word == "cc" && b >= 0) runner.midi({ 0xB0, (uint8_t)a, (uint8_t)b });
            else if (word == "pc") runner.midi({ 0xC0, (uint8_t)a });
            return true;
        }
    }
    std::vector<uint32_t> packets;
    if (panelCommand(line, packets)) {
        for (uint32_t p : packets) runner.panel(p);
        return true;
    }
    std::printf("commands: menu exit enter left right preview, enc <steps>, knob <1-3> <0-127>,\n"
                "          note <n> [vel], off <n>, cc <n> <v>, pc <n>, lcd, leds, load, power, quit\n");
    std::fflush(stdout);
    return true;
}

int runTerminal(Session &session)
{
    Runner runner;
    std::string error;
    if (!session.startOff && !runner.start(session.config(), session.options(), error)) {
        std::fprintf(stderr, "vemu: %s\n", error.c_str());
        return 1;
    }
    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);
    std::printf("Vemu: audio %s, card %s%s. Type help for panel commands, power [nocard] [keys] to switch off and on, quit to end.\n",
                session.settings.audio.c_str(), (session.boot.board ? session.boot.cardImage : session.config().cardBase).c_str(),
                session.settings.protectCard ? " (kept unchanged)" : "");
    std::fflush(stdout);

    bool input = true;
    std::string typed, last, ledsLast, running, port;
    static const bool echoLeds = std::getenv("VEMU_PRINT_LEDS") != nullptr;     // LED changes as text (blinks print often)
    while (!quit) {
        pollfd p{ input ? STDIN_FILENO : -1, POLLIN, 0 };
        if (poll(&p, 1, 100) > 0) {
            char c[256];
            const ssize_t n = read(STDIN_FILENO, c, sizeof c);
            if (n <= 0) input = false;
            else typed.append(c, (size_t)n);
            for (size_t nl; (nl = typed.find('\n')) != std::string::npos; typed.erase(0, nl + 1)) {
                if (typed.compare(0, 9, "power off") == 0 && nl == 9) {
                    runner.stop();
                } else if (typed.compare(0, 5, "power") == 0 && (nl == 5 || typed[5] == ' ')) {
                    if (!session.powerArguments(typed.substr(0, nl), error)) std::fprintf(stderr, "vemu: %s\n", error.c_str());
                    else if (!runner.start(session.config(), session.options(), error)) {
                        std::fprintf(stderr, "vemu: %s\n", error.c_str());
                        quit = 1;
                    }
                    session.holdOnce.clear();
                } else if (!terminalCommand(runner, typed.substr(0, nl))) {
                    quit = 1;
                }
            }
        }
        const Snapshot s = runner.snapshot();
        printStatus(s, running, port);
        printLcd(s, last);
        if (echoLeds) printLeds(s, ledsLast);
        if (!s.failure.empty()) break;
    }
    const Snapshot s = runner.snapshot();
    runner.stop();
    std::printf("ran %.1f s; audio underruns %llu, blocks the PC took longer than real time for %llu\n",
                (double)s.blocks * BLOCK_FRAMES / SAMPLE_RATE, (unsigned long long)s.underruns,
                (unsigned long long)s.slow);
    if (!s.failure.empty()) std::fprintf(stderr, "vemu: the unit stopped: %s\n", s.failure.c_str());
    return s.failure.empty() ? 0 : 1;
}

} // namespace vemu
