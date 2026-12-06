// The unit running in real time on its own thread: ALSA audio out and an ALSA sequencer port for MIDI.
// Front ends (terminal, window) talk to it only through these thread-safe calls.
#pragma once

#include "unit.h"

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <thread>

namespace vemu {

struct LiveOptions {
    std::string audio = "default";          // ALSA PCM name; "none" = no sound, paced by the clock
    std::string port = "VariOS MIDI (sim)"; // the name the PC program (gui/) looks for
    unsigned latencyFrames = 768;           // audio buffer
    double volume = 1.0;                    // the unit's VOLUME knob is analog: applied on the PC
};

struct Snapshot {
    Lcd lcd{};
    Load load;                              // since the instrument had started (about 1 s)
    uint64_t blocks = 0, underruns = 0, slow = 0, midiIn = 0, sysexIn = 0;
    uint8_t leds[LED_COUNT] = {};           // Unit::panelLeds()
    bool ledsDriven = false;                // the program drives them (board); false: HLE machine, no H8
    int subscribers = 0;                    // programs connected to read the MIDI port
    std::string port;                       // the MIDI port's name, empty while there is none
    std::string program;                    // what the unit runs
    bool running = false;
    std::string failure;
};

class Runner {
public:
    Runner();
    ~Runner();
    bool start(const Config &config, const LiveOptions &options, std::string &error);      // power on
    void stop();                                                                          // power off
    void panel(uint32_t raw);
    void midi(const std::vector<uint8_t> &message);      // as if it came in over MIDI
    void setVolume(double v) { volume_ = v; }
    Snapshot snapshot();

private:
    class Midi;
    std::unique_ptr<Unit> unit_;
    std::unique_ptr<Midi> midi_;
    void *pcm_ = nullptr;
    std::thread thread_;
    std::atomic<bool> stop_{ false };
    std::atomic<double> volume_{ 1.0 };
    std::mutex mutex_;                      // snapshot_ and panel_
    Snapshot snapshot_;
    std::vector<uint32_t> panel_;
    std::vector<std::vector<uint8_t>> typed_;
    std::string wantedPort_, portName_;
    // when the port last went away: it stays away long enough for programs to notice, as a USB device would
    std::chrono::steady_clock::time_point closed_{};
    void closePort();
    void run();
};

} // namespace vemu
