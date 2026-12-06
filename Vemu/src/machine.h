// A VariOS as one instrument sees it: SDRAM, the CPU, the firmware services the instrument uses (emulated
// here) and the tasks that call into it. The instrument ELF is the one that goes onto the card.
#pragma once

#include "esp4.h"
#include "sh4.h"
#include "vfs.h"
#include "worker.h"

#include <array>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace vemu {

constexpr unsigned BLOCK_FRAMES = 32, SAMPLE_RATE = 44100;
constexpr uint32_t CPU_HZ = 200000000u;                                         // inferred (sdk/README.md)
constexpr uint32_t BLOCK_CYCLES = (uint32_t)((uint64_t)CPU_HZ * BLOCK_FRAMES / SAMPLE_RATE);

struct Config {
    bool board = false;                     // the unit itself: the emulated hardware boots from its NOR chip (src/board)
    std::vector<uint8_t> heldKeys;          // board: keys held down at power-on (panelkeys.h heldKeys)
    bool noCard = false;                    // board: power on with no PC card in the slot
    bool usbip = false;                     // board: plug the unit's USB mass storage into this PC (vhci-hcd)
    std::string cardImage;                  // the PC card image for the board (tools/mkcard.py)
    std::string elf;                        // instrument.elf; empty = boot from the card:
    std::string firmware;                   // re/vpd01.bin: VariOS-8 1.20, unpacked
    std::string ramDump;                    // optional 64 MB SDRAM dump of a running VariOS-8
    std::string cardBase, cardOverlay;      // B:
    std::string flashBase, flashOverlay;    // A:
    double cpi = 0.9;                       // CPU cycles per instruction, for the load the instrument measures
    double cardMBps = 0;                    // card read speed; 0 = instant (the unit reads about 1 MB/s)
    bool effects = true;                    // run Roland's effect routines and the effects chip (needs ramDump)
    // run the effects chip on a second thread beside the CPU: faster, one block (0.7 ms) more latency
    bool effectsThread = false;
    bool verbose = false;
};

struct Lcd {
    char text[2][16];
    int cursorMode = 0, cursorCol = 0, cursorRow = 0;
    uint32_t generation = 0;
    uint8_t glyph[8][8] = {};               // the user characters (codes 0-7 and 8-15)
};

struct Load {
    double last = 0, average = 0, peak = 0;     // render cycles, as a fraction of one block
    uint64_t overruns = 0;
};

class Machine : public Bus {
public:
    Machine();
    ~Machine() override;
    bool load(const Config &config, std::string &error);

    // One 32-frame block: MIDI task, render, panel task, then the preemptible tasks in the time left.
    // out: int32 interleaved L/R, 2^31 = full scale.
    void block(int32_t out[BLOCK_FRAMES * 2]);

    // Live mode: runs the MIDI task for the messages that wait, between two blocks and without advancing audio time,
    // so that a request is answered when it arrives instead of at the next 0.7 ms block. Not used by `render`.
    void midiNow();

    void midi(const std::vector<uint8_t> &message);             // one complete MIDI message or SysEx
    void panel(uint32_t raw);                                   // one raw H8 panel packet
    std::function<void(const std::vector<uint8_t> &, int cable)> midiOut;

    const Lcd &lcd() const { return lcd_; }
    const Load &load() const { return load_; }
    void resetLoad() { load_ = Load(); }
    bool failed() const { return !failure_.empty(); }
    const std::string &failure() const { return failure_; }
    bool busy() const;                                          // a task still has work or messages wait


    uint32_t symbol(const std::string &name) const;
    uint32_t peek32(uint32_t address);
    void poke32(uint32_t address, uint32_t value);
    Sh4 &cpu() { return cpu_; }
    Esp4 *esp() { return effects_ ? &esp_ : nullptr; }
    bool effectsBooting() const { return booting_; }
    void postEffects(uint32_t events) { effectsEvents_ |= events; }     // as the firmware posts to its task
    const std::string &effectsFailure() const { return effectsFailure_; }

    uint32_t ioRead(uint32_t address, unsigned size) override;
    void ioWrite(uint32_t address, uint32_t value, unsigned size) override;
    void prefetch(uint32_t address) override;

private:
    struct Task {
        const char *name = "";
        Sh4State state;
        bool active = false, pending = false;
        uint32_t stackTop = 0;
        int64_t stall = 0;                  // cycles the task still waits for the card
        uint32_t entry = 0;
        uint64_t timer = 0;                 // ms at which the task's timer ends; 0 = off
    };
    using Handler = std::function<void()>;

    std::unique_ptr<uint8_t[]> memory_;
    Sh4 cpu_;
    Config config_;
    Vfs vfs_;
    std::map<std::string, uint32_t> symbols_;
    std::map<uint32_t, Handler> traps_;
    std::map<uint32_t, uint32_t> registers_;    // on-chip registers: last value written
    std::set<uint32_t> reported_;
    uint8_t ocRam_[0x2000] = {};
    uint32_t storeQueue_[2][8] = {};

    Task midiTask_, renderTask_, panelTask_, statusTask_, effectsTask_;
    Task *current_ = nullptr;
    bool endTask_ = false;
    bool wait_ = false, waiting_ = false;       // the task being run waits; the effects task is waiting
    uint32_t effectsEvents_ = 0, waitMask_ = 0;
    uint64_t now_ = 0;                          // firmware tick, ms

    struct Message { std::vector<uint8_t> bytes; };
    std::deque<Message> midiQueue_;
    std::deque<uint32_t> panelQueue_;

    Esp4 esp_;
    struct ChipBlock { int32_t in[BLOCK_FRAMES][8]; int32_t out[BLOCK_FRAMES * 2]; bool wet = false; } chip_ = {};
    void runChip();                             // chip_.in to chip_.out
    std::unique_ptr<Worker> chipThread_;        // after what it works on
    bool effects_ = false, booting_ = false;
    std::string effectsFailure_;
    Lcd lcd_;
    Load load_;
    std::string failure_;
    uint64_t blocks_ = 0, cycleBase_ = 0, blockStartInstructions_ = 0;
    uint32_t heap_;

    bool loadElf(const std::string &path, std::string &error);
    void installTraps();
    void trap(uint32_t address, Handler h);
    void begin(Task &task, uint32_t function, std::initializer_list<uint32_t> args);
    int64_t resume(Task &task, int64_t cycles);                 // returns the cycles used
    void fail(const std::string &what);
    uint64_t cycles() const;
    std::string guestString(uint32_t address, size_t max = 512);
    void lcdWrite(int col, int row, int len, uint32_t text);
    void report(uint32_t key, const char *format, uint32_t a, uint32_t b);
};

} // namespace vemu
