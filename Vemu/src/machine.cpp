#include "machine.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <fstream>

namespace vemu {

namespace {

// firmware entries of "VPD-01 for VariOS" 1.20 that are emulated (sdk/hook.S, panel.c, fs.h, fx.c)
constexpr uint32_t FW_DSP_LIST = 0x8C168070, FW_MIDI_READ = 0x8C15F810, FW_POST_EVENTS = 0x8C1AE3C0,
    FW_WAIT_EVENTS = 0x8C1AE210, FW_POST_FROM_TASK = 0x8C1AE2F0, FW_USB_SEND = 0x8C1CE4C0, FW_LCD_PUTS = 0x8C1C6070, FW_LCD_CORE = 0x8C1C56E0,
    FW_LCD_CURSOR = 0x8C1C51E0, FW_DECODER = 0x8C1D8AC0, FW_OPEN = 0x8C001840, FW_CREATE = 0x8C001A50,
    FW_CLOSE = 0x8C001A60, FW_READ = 0x8C001B50, FW_WRITE = 0x8C001C40, FW_SEEK = 0x8C001CF0,
    FW_OPENDIR = 0x8C001350, FW_CLOSEDIR = 0x8C001410, FW_READDIR = 0x8C0014A0, FW_DELETE = 0x8C001E80,
    FW_MKDIR = 0x8C001DB0, FW_RMDIR = 0x8C001F30, FW_MALLOC = 0x8C1C66F0;
constexpr uint32_t SPLASH_TCB = 0x8CA2EE60, EFFECTS_TCB = 0x8CA2EDA0,
    FW_TICK_MS = 0x8CA2E9DC, MIDI_QUEUE_USB = 0x8CA6DB98;
// the effects task (docs/re/re_effects.md): brings the effects chip up, then waits for events and handles them.
// Instruments take over its unused handler of event 1 through the literal at FW_EFFECTS_SLOT (sdk/instrument.mk).
constexpr uint32_t FW_EFFECTS_TASK = 0x8C027360, FW_ESP_UP = 0x8C33BF49, FW_EFFECTS_SLOT = 0x8C02743C,
    FW_EFFECTS_SLOT_WAS = 0x8C026B00,
    // the boot barrier of the firmware's tasks: register, then wait until every task has arrived
    FW_SET_TIMER = 0x8C1AE420, FW_BOOT_REGISTER = 0x8C1C69F0, FW_BOOT_WAIT = 0x8C1C6A40;
// area 4: the effects chip
constexpr uint32_t ESP_PHYS = 0x10000000, ESP_SPAN = 0x4000;
// audio through the chip's shared memory (tests/esp_route.cpp): bus slot k is read at 0x21 + 2k, the main outputs
// are at 0xA1 / 0xA3. The program's own dry gain is 8, so unity needs inputs 3 bits below its 24-bit full scale;
// the absolute level is not yet checked against the unit.
constexpr uint8_t ESP_IN[8] = { 0x21, 0x23, 0x25, 0x27, 0x29, 0x2B, 0x2D, 0x2F }, ESP_OUT[2] = { 0xA1, 0xA3 };
constexpr int ESP_IN_SHIFT = 11, ESP_OUT_SHIFT = 8;

// SDRAM the emulator uses for itself and for the sample memory of va_fw_malloc
constexpr uint32_t HEAP_FIRST = 0x8D000000, HEAP_END = 0x8FC00000;     // 44 MB, as the unit's wave memory; above it the synth (SDK/hle/link.ld)
constexpr uint32_t SCRATCH = 0x8FF80000;
constexpr uint32_t SYSEX_IN = SCRATCH, SYSEX_MAX = 0x8000;
constexpr uint32_t MSG_WORD = SCRATCH + 0x9000, PORT_WORD = MSG_WORD + 4, DIR_ENTRY = SCRATCH + 0xA000,
    PANEL_Q = SCRATCH + 0xB000, PANEL_EVENT = SCRATCH + 0xC000, BUS = SCRATCH + 0xD000, RETURN = SCRATCH + 0xE000;
constexpr uint32_t RING_FIRST = 0x0C, RING_RD = 0x40C;

uint32_t le32(const uint8_t *p) { uint32_t v; std::memcpy(&v, p, 4); return v; }
uint16_t le16(const uint8_t *p) { uint16_t v; std::memcpy(&v, p, 2); return v; }

bool slurp(const std::string &path, std::vector<uint8_t> &out)
{
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), {});
    return true;
}

} // namespace

Machine::Machine() : memory_(new uint8_t[RAM_SIZE]()), cpu_(*this), heap_(HEAP_FIRST)
{
    ram = memory_.get();
    std::memset(lcd_.text, ' ', sizeof lcd_.text);
    struct { Task *t; const char *name; uint32_t top; } tasks[] = {
        { &midiTask_, "MIDI", 0x8FE40000 }, { &renderTask_, "render", 0x8FE80000 },
        { &panelTask_, "panel", 0x8FEC0000 }, { &statusTask_, "status", 0x8FF00000 },
        { &effectsTask_, "effects", 0x8FF40000 } };
    for (auto &e : tasks) { e.t->name = e.name; e.t->stackTop = e.top; }
}

Machine::~Machine() = default;

uint32_t Machine::symbol(const std::string &name) const
{
    auto it = symbols_.find(name);
    return it == symbols_.end() ? 0 : it->second;
}

uint32_t Machine::peek32(uint32_t a) { return cpu_.read32(a); }
void Machine::poke32(uint32_t a, uint32_t v) { cpu_.write32(a, v); }

bool Machine::loadElf(const std::string &path, std::string &error)
{
    std::vector<uint8_t> f;
    if (!slurp(path, f)) { error = "cannot read " + path; return false; }
    if (f.size() < 52 || std::memcmp(f.data(), "\177ELF\1\1", 6) || le16(&f[18]) != 42) {
        error = path + ": not a little-endian SH ELF";
        return false;
    }
    const uint32_t shoff = le32(&f[32]);
    const unsigned shentsize = le16(&f[46]), shnum = le16(&f[48]);
    if (shentsize < 40 || (uint64_t)shoff + (uint64_t)shentsize * shnum > f.size()) { error = path + ": bad sections"; return false; }
    for (unsigned i = 0; i < shnum; i++) {
        const uint8_t *s = &f[shoff + i * shentsize];
        const uint32_t type = le32(s + 4), flags = le32(s + 8), addr = le32(s + 12), off = le32(s + 16),
            size = le32(s + 20), link = le32(s + 24), entsize = le32(s + 36);
        if (type != 8 && (uint64_t)off + size > f.size()) { error = path + ": section outside the file"; return false; }
        if ((flags & 2) && size) {                          // SHF_ALLOC
            if (!isRam(addr) || !isRam(addr + size - 1)) { error = path + ": section outside SDRAM"; return false; }
            if (type == 8) std::memset(ramPtr(addr), 0, size);
            else std::memcpy(ramPtr(addr), &f[off], size);
            cpu_.flushCode();
        }
        if (type != 2 || entsize < 16 || link >= shnum) continue;       // SHT_SYMTAB
        const uint8_t *ls = &f[shoff + link * shentsize];
        const uint32_t strOff = le32(ls + 16), strSize = le32(ls + 20);
        if ((uint64_t)strOff + strSize > f.size()) continue;
        for (uint32_t k = 0; k + entsize <= size; k += entsize) {
            const uint8_t *e = &f[off + k];
            const uint32_t name = le32(e), value = le32(e + 4);
            if (!name || name >= strSize || !le16(e + 14)) continue;    // unnamed or undefined
            const char *n = (const char *)&f[strOff + name];
            symbols_[std::string(n, strnlen(n, strSize - name))] = value;
        }
    }
    if (!symbol("varios_render_hook")) { error = path + ": no varios_render_hook (an SDK instrument built with hooks is needed)"; return false; }
    return true;
}

bool Machine::load(const Config &config, std::string &error)
{
    config_ = config;
    std::vector<uint8_t> image;
    if (!config.ramDump.empty() && slurp(config.ramDump, image)) {
        if (image.size() != RAM_SIZE) { error = config.ramDump + ": not a 64 MB SDRAM dump"; return false; }
    } else if (!slurp(config.firmware, image)) {
        error = "cannot read " + config.firmware;
        return false;
    }
    std::memcpy(ram, image.data(), std::min<size_t>(image.size(), RAM_SIZE));
    cpu_.flushCode();
    if (!vfs_.drive[0].open(config.flashBase, config.flashOverlay, error, 1) ||
        !vfs_.drive[1].open(config.cardBase, config.cardOverlay, error)) return false;
    if (!loadElf(config.elf, error)) return false;
    // Roland's routines need the state a running VariOS-8 built up, so effects need the SDRAM dump
    effects_ = config.effects && image.size() == RAM_SIZE;
    installTraps();
    if (effects_ && config.effectsThread) chipThread_ = std::make_unique<Worker>([this] { runChip(); });

    if (effects_) {
        trap(FW_BOOT_REGISTER, [] {});              // no other firmware task starts here
        trap(FW_BOOT_WAIT, [] {});
        *ramPtr(FW_ESP_UP) = 0;                     // the dump is of a unit whose chip was already up
        booting_ = true;
        if (symbol("va_fx_service")) {
            const uint32_t there = cpu_.read32(FW_EFFECTS_SLOT);    // a card image has it in place already
            if (there != FW_EFFECTS_SLOT_WAS && there != symbol("va_fx_service")) {
                error = "the SDRAM dump is not of VariOS-8 1.20";
                return false;
            }
            cpu_.write32(FW_EFFECTS_SLOT, symbol("va_fx_service"));
        }
        begin(effectsTask_, FW_EFFECTS_TASK, {});
    }

    // the boot screen the splash task shows (sdk/hook.c)
    if (symbol("splash_line1")) {
        auto put = [&](int col, int row, uint32_t at) {
            std::string s = guestString(at, 16 - col);
            std::memcpy(lcd_.text[row] + col, s.data(), s.size());
        };
        put(0, 0, symbol("splash_line1"));
        put(8, 1, symbol("splash_label"));
        put(12, 1, symbol("splash_version"));
        lcd_.generation++;
    }
    return true;
}

std::string Machine::guestString(uint32_t a, size_t max)
{
    std::string s;
    while (s.size() < max && isRam(a)) {
        const char c = (char)*ramPtr(a++);
        if (!c) break;
        s += c;
    }
    return s;
}

void Machine::fail(const std::string &what)
{
    if (failure_.empty()) failure_ = what;
}

void Machine::report(uint32_t key, const char *format, uint32_t a, uint32_t b)
{
    if (!config_.verbose || !reported_.insert(key).second) return;
    std::fprintf(stderr, "vemu: ");
    std::fprintf(stderr, format, a, b);
    std::fprintf(stderr, "\n");
}

void Machine::lcdWrite(int col, int row, int len, uint32_t text)
{
    if (row < 0 || row > 1 || col < 0) return;
    for (int i = 0; i < len && col + i < 16 && isRam(text + i); i++) lcd_.text[row][col + i] = (char)*ramPtr(text + i);
    lcd_.generation++;
}

void Machine::trap(uint32_t address, Handler h)
{
    const uint16_t op = TRAP_OPCODE;
    std::memcpy(ramPtr(address), &op, 2);
    cpu_.flushCode();                               // translated code may include the address
    traps_[address] = std::move(h);
}

void Machine::installTraps()
{
    Sh4 &c = cpu_;
    auto ret = [&c](uint32_t v) { c.r[0] = v; };
    auto path = [this](uint32_t a) { return guestString(a); };
    auto buffer = [this](uint32_t a, int32_t n) -> uint8_t * {
        if (n < 0 || !isRam(a) || (n && !isRam(a + n - 1))) { fail("file transfer outside SDRAM"); return nullptr; }
        return ramPtr(a);
    };
    auto cardTime = [this](int bytes) {
        if (config_.cardMBps > 0 && bytes > 0 && current_)
            current_->stall += (int64_t)(bytes / (config_.cardMBps * 1e6) * CPU_HZ);
    };

    trap(RETURN, [this] { endTask_ = true; });
    // sets the calling task's timer: event 1 in r4 ms (0 cancels). The firmware sleeps with it.
    trap(FW_SET_TIMER, [this, &c] {
        if (!current_) return;
        current_->timer = c.r[4] ? now_ + c.r[4] : 0;
    });
    // the splash task's wait ends the status hook (a sleep apart); the effects task really waits
    trap(FW_WAIT_EVENTS, [this, &c, ret] {
        if (current_ != &effectsTask_) {
            if (!current_->timer) { endTask_ = true; return; }
            const uint64_t ms = current_->timer > now_ ? current_->timer - now_ : 0;
            current_->stall += (int64_t)(ms * (CPU_HZ / 1000));
            current_->timer = 0;
            ret(1);
            return;
        }
        const uint32_t bits = effectsEvents_ & c.r[4];
        if (bits) {
            effectsEvents_ &= ~bits;
            ret(bits);
        } else {
            booting_ = false;
            waitMask_ = c.r[4];
            wait_ = true;
        }
    });
    trap(FW_DSP_LIST, [] {});                       // the Roland engine: silent
    auto post = [this, &c] {
        if (c.r[4] == SPLASH_TCB) statusTask_.pending = true;
        else if (c.r[4] == EFFECTS_TCB) effectsEvents_ |= c.r[5];
        else report(c.r[4], "events %08X posted to unknown task %08X", c.r[5], c.r[4]);
    };
    trap(FW_POST_EVENTS, post);
    trap(FW_POST_FROM_TASK, post);
    trap(FW_MIDI_READ, [this, &c, ret] {
        if (midiQueue_.empty()) { ret(0); return; }
        const std::vector<uint8_t> m = std::move(midiQueue_.front().bytes);
        midiQueue_.pop_front();
        uint32_t word = 0, extra = 0;
        if (m[0] == 0xF0) {
            word = 1;                               // status 1 = SysEx; the port word points at { len, bytes }
            const uint32_t n = (uint32_t)std::min<size_t>(m.size(), SYSEX_MAX);
            c.write32(SYSEX_IN, n);
            std::memcpy(ramPtr(SYSEX_IN + 4), m.data(), n);
            extra = SYSEX_IN;
        } else {
            for (size_t i = 0; i < m.size() && i < 3; i++) word |= (uint32_t)m[i] << (8 * i);
        }
        c.write32(c.r[5], word);
        c.write32(c.r[6], extra);
        ret(1);
    });
    trap(FW_USB_SEND, [this, &c] {
        const uint32_t p = c.read32(c.r[6]);
        if (!isRam(p)) return;
        const uint32_t n = c.read32(p);
        if (n == 0 || n > 0x10000 || !isRam(p + 4 + n - 1)) return;
        if (midiOut) midiOut(std::vector<uint8_t>(ramPtr(p + 4), ramPtr(p + 4) + n), (int)(c.r[7] >> 4));
    });
    trap(FW_LCD_CORE, [this, &c, ret] { lcdWrite((int)c.r[4], (int)c.r[5], (int)c.r[6], c.r[7]); ret(0); });
    trap(FW_LCD_CURSOR, [this, &c] {
        lcd_.cursorMode = (int)c.r[4]; lcd_.cursorCol = (int)c.r[5]; lcd_.cursorRow = (int)c.r[6];
        lcd_.generation++;
    });
    trap(FW_LCD_PUTS, [this, &c] {
        const int row = (int)c.r[4], col = (int)c.r[5];
        const uint32_t text = c.r[6];
        const int len = (int)guestString(text, 16).size();
        const uint32_t gate = symbol("va_lcd_gate");        // drops firmware text while the instrument owns the LCD
        if (!gate) { lcdWrite(col, row, len, text); return; }
        c.r[4] = (uint32_t)col; c.r[5] = (uint32_t)row; c.r[6] = (uint32_t)len; c.r[7] = text;
        c.pc = gate;                                        // tail call
    });
    trap(FW_DECODER, [this, &c, ret] {
        const uint32_t q = c.r[4];
        if (panelQueue_.empty()) { ret(0); return; }
        uint32_t rd = c.read32(q + RING_RD) + 4;
        if (rd >= q + RING_RD) rd = q + RING_FIRST;
        c.write32(rd, panelQueue_.front());
        panelQueue_.pop_front();
        c.write32(q + RING_RD, rd);
        ret(1);
    });
    trap(FW_OPEN, [this, &c, ret, path] { ret((uint32_t)vfs_.open(path(c.r[4]))); });
    trap(FW_CREATE, [this, &c, ret, path] { ret((uint32_t)vfs_.create(path(c.r[4]))); });
    trap(FW_CLOSE, [this, &c, ret] { ret((uint32_t)vfs_.close((int)c.r[4])); });
    trap(FW_READ, [this, &c, ret, buffer, cardTime] {
        uint8_t *p = buffer(c.r[5], (int32_t)c.r[6]);
        const int n = p ? vfs_.read((int)c.r[4], p, (int)c.r[6]) : -1;
        cardTime(n);
        ret((uint32_t)n);
    });
    trap(FW_WRITE, [this, &c, ret, buffer, cardTime] {
        uint8_t *p = buffer(c.r[5], (int32_t)c.r[6]);
        const int n = p ? vfs_.write((int)c.r[4], p, (int)c.r[6]) : -1;
        cardTime(n);
        ret((uint32_t)n);
    });
    trap(FW_SEEK, [this, &c, ret] { ret((uint32_t)vfs_.seek((int)c.r[4], (int)c.r[5], (int)c.r[6])); });
    trap(FW_OPENDIR, [this, &c, ret, path] { ret((uint32_t)vfs_.openDir(path(c.r[4]))); });
    trap(FW_CLOSEDIR, [this, &c] { vfs_.closeDir((int)c.r[4]); });
    trap(FW_READDIR, [this, &c, ret] {
        const char *name = vfs_.readDir((int)c.r[4]);
        if (!name) { ret(0); return; }
        // layout seen on hardware: sdk/fs.h
        uint8_t *e = ramPtr(DIR_ENTRY);
        std::memset(e, 0, 0x120);
        const size_t n = std::min<size_t>(std::strlen(name), 255);
        e[8] = (uint8_t)n;
        std::memcpy(e + 10, name, n);
        e[0x117] = 3;
        ret(DIR_ENTRY);
    });
    trap(FW_DELETE, [this, &c, ret, path] { ret((uint32_t)vfs_.remove(path(c.r[4]))); });
    trap(FW_MKDIR, [this, &c, ret, path] { ret((uint32_t)vfs_.makeDir(path(c.r[4]))); });
    trap(FW_RMDIR, [this, &c, ret, path] { ret((uint32_t)vfs_.removeDir(path(c.r[4]))); });
    trap(FW_MALLOC, [this, &c, ret] {
        const uint64_t n = ((uint64_t)c.r[4] + 31) & ~31ull;
        if (n > HEAP_END - heap_) { ret(0); return; }
        ret(heap_);
        heap_ += (uint32_t)n;
    });
}

uint64_t Machine::cycles() const
{
    return cycleBase_ + (uint64_t)((double)(cpu_.instructions - blockStartInstructions_) * config_.cpi);
}

uint32_t Machine::ioRead(uint32_t a, unsigned size)
{
    if (a < 0xE0000000u && (a & 0x1FFFFFFFu) - ESP_PHYS < ESP_SPAN) {
        uint32_t v = 0;
        for (unsigned i = 0; i < size; i++) v |= (uint32_t)esp_.read((a & 0x1FFFFFFFu) - ESP_PHYS + i) << (8 * i);
        return v;
    }
    if (a == 0xFFD8000Cu) return 0xFFFFFFFFu - (uint32_t)(cycles() / 12u);    // TMU0 TCNT: 16.67 MHz, counts down, free-running as the bare runtime sets it
    if (a >= 0x7C000000u && a < 0x80000000u) {                                    // operand cache used as RAM
        uint32_t v = 0;
        std::memcpy(&v, &ocRam_[a & 0x1FFF & ~(size - 1)], size);
        return v;
    }
    if (a >= 0xE0000000u) {
        auto it = registers_.find(a);
        return it == registers_.end() ? 0 : it->second;
    }
    report(a, "read of unemulated address %08X (pc %08X)", a, cpu_.pc);
    return 0;
}

void Machine::ioWrite(uint32_t a, uint32_t v, unsigned size)
{
    if (a < 0xE0000000u && (a & 0x1FFFFFFFu) - ESP_PHYS < ESP_SPAN) {
        for (unsigned i = 0; i < size; i++)
            esp_.write((a & 0x1FFFFFFFu) - ESP_PHYS + i, (uint8_t)(v >> (8 * i)));
        return;
    }
    if (a >= 0xE0000000u && a < 0xE4000000u) {                                    // store queues
        storeQueue_[a >> 5 & 1][a >> 2 & 7] = v;
        return;
    }
    if (a >= 0x7C000000u && a < 0x80000000u) {
        std::memcpy(&ocRam_[a & 0x1FFF & ~(size - 1)], &v, size);
        return;
    }
    if (a >= 0xE0000000u) { registers_[a] = v; return; }
    report(a, "write to unemulated address %08X (pc %08X)", a, cpu_.pc);
}

void Machine::prefetch(uint32_t a)
{
    if (a < 0xE0000000u || a >= 0xE4000000u) return;
    const unsigned q = a >> 5 & 1;
    const uint32_t qacr = registers_[q ? 0xFF00003Cu : 0xFF000038u];
    const uint32_t to = (a & 0x03FFFFE0u) | (qacr & 0x1Cu) << 24;
    for (int i = 0; i < 8; i++) cpu_.write32(to + 4 * i, storeQueue_[q][i]);
}

void Machine::begin(Task &task, uint32_t function, std::initializer_list<uint32_t> args)
{
    task.state = Sh4State();
    task.state.pc = task.entry = function;
    task.state.pr = RETURN;
    task.state.r[15] = task.stackTop;
    task.state.srRest = 0x40000000u;                // privileged, interrupts open, register bank 0
    task.state.fpscr = 0x00040001u;                 // as the firmware runs: round to zero, flush denormals
    int i = 4;
    for (uint32_t a : args) task.state.r[i++] = a;
    task.active = true;
    task.stall = 0;
}

int64_t Machine::resume(Task &task, int64_t budget)
{
    if (!task.active || budget <= 0 || failed()) return 0;
    int64_t used = 0;
    if (task.stall > 0) {
        const int64_t wait = std::min(task.stall, budget);
        task.stall -= wait;
        used += wait;
        if (task.stall > 0) return used;
    }
    current_ = &task;
    static_cast<Sh4State &>(cpu_) = task.state;
    endTask_ = false;
    while (used < budget && !endTask_ && !task.stall && !failed()) {
        const uint64_t before = cpu_.instructions;
        const uint64_t slice = (uint64_t)std::max(1.0, (double)(budget - used) / config_.cpi);
        const Sh4::Stop stop = cpu_.run(slice);
        used += (int64_t)((double)(cpu_.instructions - before) * config_.cpi);
        if (stop == Sh4::FAULT) {
            char s[200];
            std::snprintf(s, sizeof s, "%s task: %s at %08X, pc %08X, pr %08X", task.name, cpu_.fault,
                          cpu_.faultAddress, cpu_.pc, cpu_.pr);
            cpu_.fault = nullptr;
            if (&task == &effectsTask_) {               // Roland's code failed: the synth goes on without effects
                effectsFailure_ = s;
                effects_ = booting_ = false;
                endTask_ = true;
                std::fprintf(stderr, "vemu: effects off: %s\n", s);
            } else {
                fail(s);
            }
        } else if (stop == Sh4::TRAP) {
            const uint32_t at = cpu_.pc;
            auto it = traps_.find(at);
            if (it == traps_.end()) {
                char s[120];
                std::snprintf(s, sizeof s, "%s task: illegal instruction FFFD at %08X", task.name, at);
                fail(s);
                break;
            }
            const uint32_t back = cpu_.pr;
            wait_ = false;
            it->second();
            used += 1;
            if (wait_) break;                       // stays at the call and makes it again when events arrive
            if (cpu_.pc == at) cpu_.pc = back;      // unless the handler jumped elsewhere
        }
    }
    task.state = cpu_;
    if (endTask_) task.active = false;
    current_ = nullptr;
    return used;
}

void Machine::midi(const std::vector<uint8_t> &m)
{
    if (!m.empty() && midiQueue_.size() < 4096) midiQueue_.push_back({ m });
}

void Machine::panel(uint32_t raw)
{
    if (panelQueue_.size() < 256) panelQueue_.push_back(raw);
}

bool Machine::busy() const
{
    return !midiQueue_.empty() || !panelQueue_.empty() || midiTask_.active || panelTask_.active ||
           statusTask_.active || statusTask_.pending || (effects_ && (!waiting_ || (effectsEvents_ & waitMask_)));
}

void Machine::runChip()
{
    for (unsigned f = 0; f < BLOCK_FRAMES; f++) {
        int32_t *out = &chip_.out[f * 2];
        if (!chip_.wet) {
            // no effects: the main outputs as they are (silent while the chip is still being set up)
            for (unsigned ch = 0; ch < 2; ch++) out[ch] = effects_ ? 0 : chip_.in[f][ch];
            continue;
        }
        int32_t in[8], got[2];
        for (unsigned ch = 0; ch < 8; ch++) in[ch] = chip_.in[f][ch] >> ESP_IN_SHIFT;
        esp_.frame(in, ESP_IN, 8, got, ESP_OUT, 2);
        for (unsigned ch = 0; ch < 2; ch++) {
            const int64_t v = (int64_t)got[ch] * (1 << ESP_OUT_SHIFT);
            out[ch] = (int32_t)std::max<int64_t>(INT32_MIN, std::min<int64_t>(INT32_MAX, v));
        }
    }
}

void Machine::midiNow()
{
    if (failed() || (!midiTask_.active && midiQueue_.empty())) return;
    constexpr int64_t RUNAWAY = (int64_t)BLOCK_CYCLES * 2000;
    // the timer the code reads counts from the start of the next block; the next block() sets all this again
    cycleBase_ = blocks_ * BLOCK_CYCLES;
    blockStartInstructions_ = cpu_.instructions;
    now_ = blocks_ * BLOCK_FRAMES * 1000u / SAMPLE_RATE;
    cpu_.write32(FW_TICK_MS, (uint32_t)now_);
    for (int n = 0; (midiTask_.active || !midiQueue_.empty()) && n < 256; n++) {
        if (!midiTask_.active)
            begin(midiTask_, symbol("varios_midi_hook"), { MIDI_QUEUE_USB, MSG_WORD, PORT_WORD });
        resume(midiTask_, RUNAWAY);
        if (midiTask_.active) { fail("MIDI task does not return"); return; }
    }
}

void Machine::block(int32_t out[BLOCK_FRAMES * 2])
{
    std::memset(out, 0, BLOCK_FRAMES * 2 * sizeof *out);
    if (failed()) return;
    constexpr int64_t RUNAWAY = (int64_t)BLOCK_CYCLES * 2000;   // 1.45 s: a hung instrument
    cycleBase_ = blocks_ * BLOCK_CYCLES;
    blockStartInstructions_ = cpu_.instructions;
    now_ = blocks_ * BLOCK_FRAMES * 1000u / SAMPLE_RATE;
    cpu_.write32(FW_TICK_MS, (uint32_t)now_);
    if (effectsTask_.timer && now_ >= effectsTask_.timer) {
        effectsTask_.timer = 0;
        effectsEvents_ |= 1;
    }
    int64_t used = 0;

    // On its own thread the chip works on the previous block while the CPU renders this one. Neither the MIDI,
    // render nor panel code touches the chip; the tasks that do run after the wait.
    if (chipThread_) chipThread_->start();
    struct Join {
        Worker *w;
        ~Join() { if (w) w->wait(); }
    } join{ chipThread_.get() };

    // RXMI task: the firmware's loop reads again as long as the hook returns a message
    for (int n = 0; (midiTask_.active || !midiQueue_.empty()) && n < 256; n++) {
        if (!midiTask_.active)
            begin(midiTask_, symbol("varios_midi_hook"), { MIDI_QUEUE_USB, MSG_WORD, PORT_WORD });
        used += resume(midiTask_, RUNAWAY);
        if (midiTask_.active) { fail("MIDI task does not return"); return; }
    }

    // TGEN task: render, with nothing else running
    std::memset(ramPtr(BUS), 0, BLOCK_FRAMES * 8 * 4);
    begin(renderTask_, symbol("varios_render_hook"), { BUS });
    const int64_t render = resume(renderTask_, RUNAWAY);
    if (renderTask_.active) fail("render does not return");
    used += render;
    load_.last = (double)render / BLOCK_CYCLES;
    load_.average += (load_.last - load_.average) * 0.01;
    load_.peak = std::max(load_.peak, load_.last);
    if (render > (int64_t)BLOCK_CYCLES) load_.overruns++;

    // the firmware converts the bus with FTRC (saturating) and sends all 8 slots to the effects chip
    int32_t bus[BLOCK_FRAMES][8];
    for (unsigned f = 0; f < BLOCK_FRAMES; f++)
        for (unsigned ch = 0; ch < 8; ch++) {
            float v;
            std::memcpy(&v, ramPtr(BUS + (f * 8 + ch) * 4), 4);
            bus[f][ch] = std::isnan(v) || v <= -2147483648.0f ? INT32_MIN
                       : v >= 2147483648.0f ? INT32_MAX : (int32_t)v;
        }

    // KYBD task
    if (symbol("va_panel_hook") && (panelTask_.active || !panelQueue_.empty())) {
        if (!panelTask_.active) {
            cpu_.write32(PANEL_Q + RING_RD, PANEL_Q + RING_RD - 4);
            begin(panelTask_, symbol("va_panel_hook"), { PANEL_Q, PANEL_EVENT });
        }
        used += resume(panelTask_, RUNAWAY);
    } else {
        panelQueue_.clear();
    }

    if (chipThread_) {
        join.w->wait();
        join.w = nullptr;
        std::memcpy(out, chip_.out, sizeof chip_.out);
    }

    // The effects and splash tasks get what is left of the block; render preempts them. A small share is
    // theirs even in an overloaded block, so that nothing waits for ever.
    const int64_t left = std::max<int64_t>((int64_t)BLOCK_CYCLES - used, BLOCK_CYCLES / 50);
    int64_t spent = 0;
    if (effects_ && (!waiting_ || (effectsEvents_ & waitMask_))) {
        spent += resume(effectsTask_, left);
        waiting_ = wait_;
        wait_ = false;
    }
    if (!statusTask_.active && statusTask_.pending) {
        statusTask_.pending = false;
        if (symbol("instrument_status")) begin(statusTask_, symbol("varios_status_hook"), { 3 });
    }
    resume(statusTask_, left - spent);

    // The chip: what the tasks wrote to it takes effect from this block on.
    const bool wet = effects_ && !booting_ && esp_.running();
    if (!chipThread_) {
        std::memcpy(chip_.in, bus, sizeof bus);
        chip_.wet = wet;
        runChip();
        std::memcpy(out, chip_.out, sizeof chip_.out);
    } else {
        std::memcpy(chip_.in, bus, sizeof bus);
        chip_.wet = wet;
    }

    blocks_++;
}

} // namespace vemu
