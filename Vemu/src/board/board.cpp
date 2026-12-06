#include "board.h"

#include <random>

#include <algorithm>
#include <cstdarg>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>

namespace vemu {

namespace {

constexpr uint32_t TMU_BASE = 0xFFD80000u, INTC_BASE = 0xFFD00000u;
constexpr uint32_t PDTRA = 0xFF800030u, LCD_DATA_PHYS = 0x13800000u;
// the effects chip's audio routing, as in Machine (tests/esp_route.cpp): bus slot k is read at 0x21 + 2k, the main
// outputs are at 0xA1 and 0xA3
constexpr uint8_t ESP_IN[8] = { 0x21, 0x23, 0x25, 0x27, 0x29, 0x2B, 0x2D, 0x2F }, ESP_OUT[2] = { 0xA1, 0xA3 };
constexpr int ESP_IN_SHIFT = 11, ESP_OUT_SHIFT = 8;
// the analog input (L, R) arrives at 0x11 / 0x13; the chip's return to the CPU (input DMA channel 0, slot k of a frame) is
// taken from 0x91 + 2k, as the outputs: an assumption from the routing of Roland's base programs (VC-2 copies the analog
// input to 0x91-0x9B), not checked on the unit
constexpr uint8_t ESP_ADC[2] = { 0x11, 0x13 }, ESP_RET[8] = { 0x91, 0x93, 0x95, 0x97, 0x99, 0x9B, 0x9D, 0x9F };
constexpr uint32_t DMA0_SAR = 0xFFA00000u, DMA0_DAR = 0xFFA00004u, DMA0_TCR = 0xFFA00008u;
constexpr uint32_t DMA1_SAR = 0xFFA00010u, DMA1_DAR = 0xFFA00014u, DMA1_TCR = 0xFFA00018u, DMA1_CHCR = 0xFFA0001Cu,
    DMA0_CHCR = 0xFFA0000Cu, DMAOR = 0xFFA00040u, AUDIO_CTL0 = 0x08020000u;

bool slurp(const std::string &path, std::vector<uint8_t> &out)
{
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), {});
    return true;
}

const char *area(uint32_t a)
{
    if (a >= 0xFE000000u) return "on-chip";
    if (a >= 0xE0000000u) return "p4";
    switch ((a & 0x1FFFFFFFu) >> 26) {
    case 0: return "area0 flash";
    case 1: return "area1 asic";
    case 2: return "area2 audio";
    case 3: return "area3";
    case 4: return "area4 esp/lcd";
    case 5: return "area5";
    case 6: return "area6 card";
    default: return "area7";
    }
}

} // namespace

// IPR: 0 = IPRA ... 3 = IPRD (0xFFD00004 + 4n)
const Board::Source Board::SOURCES[] = {
    { "WDT", 0x560, 1, 12, 0, Board::S_WDT, 0 }, { "REF-RCMI", 0x580, 1, 8, 0, Board::S_RCMI, 0 }, { "REF-ROVI", 0x5A0, 1, 8, 0, Board::S_ROVI, 0 },
    { "TMU0", 0x400, 0, 12, 0, Board::S_TMU, 0 }, { "TMU1", 0x420, 0, 8, 0, Board::S_TMU, 1 }, { "TMU2", 0x440, 0, 4, 0, Board::S_TMU, 2 },
    { "DMTE0", 0x640, 2, 8, 0, Board::S_DMTE, 0 }, { "DMTE1", 0x660, 2, 8, 0, Board::S_DMTE, 1 }, { "DMTE2", 0x680, 2, 8, 0, Board::S_DMTE, 2 }, { "DMTE3", 0x6A0, 2, 8, 0, Board::S_DMTE, 3 },
    { "SCIF-ERI", 0x700, 2, 4, 0, Board::S_NONE, 0 }, { "SCIF-RXI", 0x720, 2, 4, 0, Board::S_SCIF_RX, 0 }, { "SCIF-TXI", 0x760, 2, 4, 0, Board::S_SCIF_TX, 0 },
    { "SCI-RXI", 0x500, 1, 4, 0, Board::S_NONE, 0 }, { "SCI-TXI", 0x520, 1, 4, 0, Board::S_SCI_TX, 0 },
    { "IRL0", 0x240, 3, 12, 0, Board::S_IRL0, 0 }, { "IRL1", 0x2A0, 3, 8, 0, Board::S_IRL, 1 }, { "IRL2", 0x300, 3, 4, 0, Board::S_IRL2, 0 }, { "IRL3", 0x360, 3, 0, 0, Board::S_IRL, 3 },
};
const unsigned Board::SOURCE_COUNT = sizeof SOURCES / sizeof *SOURCES;

Board::Board() : memory_(new uint8_t[RAM_SIZE]()), cpu_(*this) { ram = memory_.get(); }
Board::~Board() { chipIdle(); if (ioLog_) std::fclose(ioLog_); }

void Board::fail(const std::string &what)
{
    if (failure_.empty()) failure_ = what;
}

bool Board::load(const Options &options, std::string &error)
{
    options_ = options;
    if (!options.eeprom.empty()) {                      // the unit keeps its settings and serial number in this chip
        std::vector<uint8_t> saved;
        if (slurp(options.eeprom, saved) && saved.size() == sizeof eeprom_.mem) std::memcpy(eeprom_.mem, saved.data(), saved.size());
        const std::string file = options.eeprom;
        eeprom_.changed = [this, file] {
            if (FILE *f = std::fopen(file.c_str(), "wb")) { std::fwrite(eeprom_.mem, 1, sizeof eeprom_.mem, f); std::fclose(f); }
        };
    }
    // The serial number (EEPROM 0x20-0x26, 7 characters: OS 1.07 names its RAM disk's file "VariOS-<serial>" after it). A blank
    // chip (0xFF) gets 7 random digits, kept in the EEPROM file, so each emulated unit has its own.
    if (std::all_of(eeprom_.mem + 0x20, eeprom_.mem + 0x27, [](uint8_t b) { return b == 0xFF; })) {
        std::random_device rd;
        for (int i = 0; i < 7; i++) eeprom_.mem[0x20 + i] = (uint8_t)('0' + rd() % 10);
        if (eeprom_.changed) eeprom_.changed();
    }
    if (options.nor.empty()) { error = "no NOR file: the unit boots from it"; return false; }
    {
        const std::string &ref = options.norFactory;                                     // the first content of a new NOR file
        if (ref.empty()) { error = "no factory NOR image"; return false; }
        if (!nor_.open(options.nor, ref, error)) return false;
        nor_.trace = std::getenv("VEMU_NOR") != nullptr;
        disk_.trace = std::getenv("VEMU_USBCHIP") != nullptr;
        rom = nor_.bytes();
        romSize = Nor::SIZE;
        if (options.usbip) { usbip_ = std::make_unique<UsbIp>(bus_); std::string e2; usbip_->start(e2); }
    }

    pdtra_ = 0x79FC;
    tmu_[0].tcr = 0x100;
    cpu_.setSr(0x700000F0u);                        // power-on reset: the SH-4 starts in the boot flash
    cpu_.fpscr = 0x00040001;
    cpu_.pc = 0xA0000000;
    expevt_ = 0;
    cpu_.flushCode();
    watching_ = std::getenv("VEMU_WATCH") != nullptr;
    if (const char *l = std::getenv("VEMU_IOLOG")) {
        std::string path = l;
        if (path.size() > 2 && path.compare(path.size() - 2, 2, ":r") == 0) { ioLogReads_ = true; path.resize(path.size() - 2); }
        ioLog_ = std::fopen(path.c_str(), "w");
        if (const char *w = std::getenv("VEMU_IOLOG_WINDOW")) std::sscanf(w, "%lf,%lf", &ioFrom_, &ioTo_);     // seconds: t0,t1
    }
    panel_.powerUp(0, options.heldKeys);
    if (options.chipThread && std::thread::hardware_concurrency() > 1) chip_ = std::make_unique<Worker>([this] { runChip(); });
    if (!options.card.empty()) {
        if (!card_.open(options.card, error)) return false;
        card_.trace = std::getenv("VEMU_CARD_TRACE") != nullptr;
    }
    if (!options.nand.empty()) {
        if (!nand_.open(options.nand, error)) return false;
        nand_.trace = std::getenv("VEMU_NAND") != nullptr;
    }
    if (const char *w = std::getenv("VEMU_PCLOG")) {               // t0,t1: the pc of every first visit in this window (needs VEMU_JIT=0)
        const double t0 = std::atof(w), t1 = std::strchr(w, ',') ? std::atof(std::strchr(w, ',') + 1) : t0 + 0.01;
        cpu_.onStep = [this, t0, t1](Sh4 &c) {
            static std::map<uint32_t, bool> seen;
            const double t = (double)now() / BOARD_CPU_HZ;
            if (t >= t0 && t < t1 && std::getenv("VEMU_PCCALLS")) {          // jsr targets and returned values, in order
                const uint16_t op = c.read16(c.pc);
                if ((op & 0xF0FF) == 0x400B) std::fprintf(stderr, "call %08X -> %08X (r4 %08X) %.5f\n", c.pc, c.r[(op >> 8) & 15], c.r[4], t);
                if (op == 0x000B) std::fprintf(stderr, "ret  %08X r0 %08X\n", c.pc, c.r[0]);
            }
            if (t >= t0 && t < t1 && !seen[c.pc]) { seen[c.pc] = true; std::fprintf(stderr, "pcvisit %08X %.5f\n", c.pc, t); }
        };
    }
    if (const char *b = std::getenv("VEMU_BREAKS")) {            // address,address: log registers when the pc gets there (needs VEMU_JIT=0)
        std::vector<uint32_t> at;
        for (const char *p = b; *p;) { at.push_back((uint32_t)std::strtoul(p, (char **)&p, 16)); if (*p == ',') p++; }
        const uint32_t filter = std::getenv("VEMU_BREAK_R4") ? (uint32_t)std::strtoul(std::getenv("VEMU_BREAK_R4"), nullptr, 16) : 0;
        const double after = std::getenv("VEMU_BREAK_AFTER") ? std::atof(std::getenv("VEMU_BREAK_AFTER")) : 0.0;
        cpu_.onStep = [this, at, filter, after](Sh4 &c) {
            static unsigned shown = 0;
            for (uint32_t a : at)
                if (c.pc == a && (!filter || c.r[4] == filter) && (double)now() / BOARD_CPU_HZ >= after && shown++ < 400000)
                    std::fprintf(stderr, "pc %08X t %.4f r3=%08X r0=%08X r4=%08X r5=%08X pr=%08X state=%08X flags=%02X task=%08X str=%s\n", a, (double)now() / BOARD_CPU_HZ, c.r[3], c.r[0], c.r[4], c.r[5], c.pr, peek32(0x8CA6AC3C), (unsigned)(peek32(0x8CA6AC40) >> 8 & 255),
                                 [&] { uint32_t v; std::memcpy(&v, ramPtr(0x8CA2E9D8), 4); return v; }(), [&] { static char t[40]; t[0] = 0; if (Bus::isRam(c.r[5])) { for (int n = 0; n < 39; n++) { char ch = (char)*ramPtr(c.r[5] + (uint32_t)n); if (ch < 32 || ch > 126) { t[n] = 0; break; } t[n] = ch; t[n + 1] = 0; } } return (const char *)t; }());
        };
    }
    return true;
}

// ---- time and interrupts -------------------------------------------------------------------------------------

uint32_t Board::tmuDivider(const Tmu &t)
{
    static const uint32_t div[8] = { 1, 4, 16, 64, 256, 1, 1, 1 };       // of Pphi/4
    return div[t.tcr & 7];
}

void Board::tmuSettle(int n)
{
    Tmu &t = tmu_[n];
    if (!t.running) return;
    const uint64_t steps = tmuSteps(t);
    uint64_t elapsed = steps - t.last;
    t.last = steps;
    if (elapsed <= t.tcnt) { t.tcnt -= (uint32_t)elapsed; return; }
    elapsed -= (uint64_t)t.tcnt + 1;                    // the first underflow
    const uint64_t period = (uint64_t)t.tcor + 1;
    t.tcnt = (uint32_t)(t.tcor - elapsed % period);
    t.tcr |= 0x100;
}

uint64_t Board::tmuNextUnderflow(int n) const
{
    const Tmu &t = tmu_[n];
    if (!t.running || !(t.tcr & 0x20) || (t.tcr & 0x100)) return ~0ull;
    return (t.last + t.tcnt + 1) * tmuDivider(t) * 12;
}

uint32_t Board::level(const Source &s)
{
    if (s.ipr < 0) return (uint32_t)s.fixed;
    return ipr_[s.ipr] >> s.shift & 15;
}

bool Board::asserted(unsigned i)
{
    const Source &src = SOURCES[i];
    switch (src.kind) {
    case S_TMU: tmuSettle(src.unit); return (tmu_[src.unit].tcr & 0x100) && (tmu_[src.unit].tcr & 0x20);
    case S_RCMI: rtcSettle(); return (rtcsr_ & 0x40) && (rtcsr_ & 0x80);
    case S_ROVI: rtcSettle(); return (rtcsr_ & 0x02) && (rtcsr_ & 0x04);
    case S_WDT: wdtSettle(); return (wtcsr_ & 0x08) && !(wtcsr_ & 0x40);
    case S_DMTE: { const uint32_t chcr = dmac(0xFFA0000Cu + 0x10u * src.unit); return (chcr & 2) && (chcr & 4); }     // TE set and interrupt enabled
    case S_SCI_TX: return (sciScr_ & 0x80) && now() >= sciBusyUntil_;
    case S_SCIF_RX: { static const unsigned rtrg[4] = { 1, 4, 8, 14 }; return (scscr_ & 0x40) && scifRxCount() >= rtrg[scfcr_ >> 6 & 3]; }
    case S_SCIF_TX: { static const unsigned ttrg[4] = { 8, 4, 2, 0 }; return (scscr_ & 0x80) && scifTxPending() <= ttrg[scfcr_ >> 4 & 3]; }
    case S_IRL0: return irl_[0] || disk_.interrupt();
    case S_IRL2: return usb_.attention(now());
    case S_IRL: return irl_[src.unit];
    default: return false;
    }
}

int Board::pendingInterrupt()
{
    int best = -1;
    uint32_t bestLevel = 0;
    for (unsigned i = 0; i < SOURCE_COUNT; i++) {
        const uint32_t l = level(SOURCES[i]);
        if (l > bestLevel && cpu_.interruptsOpen(l) && asserted(i)) { best = (int)i; bestLevel = l; }
    }
    return best;
}

void Board::takeException(uint32_t code)
{
    if (cpu_.srRest & 0x10000000u) { fail("exception while exceptions are blocked (manual reset)"); return; }
    char name[96];
    std::snprintf(name, sizeof name, "exception %03X at %08X", code, cpu_.pc);
    {
        uint16_t op = 0;
        if (Bus::isRam(cpu_.pc)) std::memcpy(&op, ramPtr(cpu_.pc), 2);
        std::snprintf(lastException_, sizeof lastException_, "exception %03X at pc %08X (opcode %04X, address %08X, pr %08X)", code, cpu_.pc, op,
                      cpu_.faultAddress, cpu_.pr);
    }
    exceptions_[name]++;
    expevt_ = code;
    if (code == 0x160) { tra_ = cpu_.faultAddress; cpu_.enter(0x100, cpu_.pc + 2); }
    else cpu_.enter(0x100, cpu_.pc);
}

bool Board::run(uint64_t cycles)
{
    const uint64_t end = now() + cycles;
    while (now() < end && !failed()) {
        if ((wtcsr_ & 0xC0) == 0xC0) {                  // watchdog mode
            wdtSettle();
            if (wtcsr_ & 0x10) wdtReset();                // WOVF
        }
        feedUsb();
        bus_.service(now());
        while (now() >= nextBlock_ && nextBlock_) { nextBlock_ += BOARD_BLOCK_CYCLES; audioBlock(); }
        const int irq = pendingInterrupt();
        if (irq >= 0) {
            sleeping_ = false;
            intevt_ = SOURCES[irq].evt;
            interrupts_[irq]++;
            cpu_.enter(0x600, cpu_.pc);
        }
        uint64_t next = end;
        auto soonest = [&](uint64_t t) { if (t > now() && t < next) next = t; };     // events already due need no slice end
        for (int n = 0; n < 3; n++) soonest(tmuNextUnderflow(n));
        soonest(wdtNextOverflow());
        soonest(rtcNext());
        soonest(nextBlock_);
        soonest(sciBusyUntil_);
        soonest(usb_.nextChange(now()));
        soonest(bus_.next());
        soonest(panel_.nextByte());
        if (!txDone_.empty()) soonest(txDone_.front());
        if (hinted_ && hintUntil_) soonest(hintUntil_);
        if (sleeping_) {
            const uint64_t skipped = std::max<uint64_t>(1, std::min(next, end) > now() ? std::min(next, end) - now() : 1);
            idle_ += skipped;
            if (hinted_) { sleeping_ = hinted_ = false; hintUntil_ = 0; hinted_cycles_ += skipped; }       // a hint ends at the next event, interrupt or not
            continue;
        }
        const uint64_t target = std::min(next, std::min(end, now() + 2000));
        const uint64_t budget = std::max<uint64_t>(1, (target > now() ? target - now() : 0) * 10 / 9);
        static const bool hostProf = std::getenv("VEMU_HOST_PROFILE") != nullptr;      // host time in the CPU, the audio block and the rest
        static double tCpu = 0; static uint64_t slices = 0; static auto t0 = std::chrono::steady_clock::now();
        const auto c0 = hostProf ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point();
        const Sh4::Stop stop = cpu_.run(budget);
        if (hostProf) {
            { static bool cleared = false; if (!cleared && now() > 22 * (uint64_t)BOARD_CPU_HZ) { samples_.clear(); cleared = true; } }       // the histogram then covers the program only
            tCpu += std::chrono::duration<double>(std::chrono::steady_clock::now() - c0).count(); slices++;
            if (slices % 200000 == 0) std::fprintf(stderr, "host: %.1f s, in cpu_.run %.1f s, slices %llu, unit %.1f s\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), tCpu, (unsigned long long)slices, (double)now() / BOARD_CPU_HZ);
        }
        if (options_.profile || hostProf) samples_[cpu_.pc & ~0xFu]++;
        if (stop == Sh4::SLEEP) sleeping_ = true;
        else if (stop == Sh4::TRAP) fail("planted trap opcode reached");
        else if (stop == Sh4::FAULT) {
            const char *what = cpu_.fault;
            const uint32_t code = cpu_.faultCode, at = cpu_.pc, address = cpu_.faultAddress;
            cpu_.fault = nullptr;
            if (code == 0x180 || !std::strcmp(what, "fetch outside SDRAM")) {
                char text[160];
                std::snprintf(text, sizeof text, "%s at pc %08X (%08X); the exception before: %s", what, at, address, lastException_);
                if (code == 0x180 && std::strncmp(what, "fetch", 5) != 0) takeException(code);
                else fail(text);
                if (failed()) failure_ = text;
            } else {
                takeException(code);
            }
        }
    }
    return !failed();
}

// ---- audio ---

void Board::runChip()
{
    if (!chipBlock_.wet) { std::memset(chipBlock_.out, 0, sizeof chipBlock_.out); return; }
    for (unsigned f = 0; f < BOARD_BLOCK_FRAMES; f++) {
        int32_t in[10], got[2];
        for (unsigned ch = 0; ch < 8; ch++) in[ch] = chipBlock_.bus[f][ch] >> ESP_IN_SHIFT;
        static const uint8_t slots[10] = { ESP_IN[0], ESP_IN[1], ESP_IN[2], ESP_IN[3], ESP_IN[4], ESP_IN[5], ESP_IN[6], ESP_IN[7], ESP_ADC[0], ESP_ADC[1] };
        in[8] = chipBlock_.adc[f][0];
        in[9] = chipBlock_.adc[f][1];
        esp_.frame(in, slots, 10, got, ESP_OUT, 2);
        for (unsigned k = 0; k < 8; k++) chipBlock_.ret[f][k] = esp_.gram(ESP_RET[k]);
        static const bool gramStats = std::getenv("VEMU_ESP_GRAM") != nullptr;     // peak of every GRAM slot, per second of unit time
        if (gramStats) {
            static int32_t peak[256]; static uint64_t last = 0;
            for (unsigned g = 0; g < 256; g++) { const int32_t v = esp_.gram(g); peak[g] = std::max(peak[g], v < 0 ? -v : v); }
            if (now() - last >= BOARD_CPU_HZ) {
                last = now();
                std::fprintf(stderr, "gram t %.1f:", (double)now() / BOARD_CPU_HZ);
                for (unsigned g = 0; g < 256; g++) { if (peak[g]) std::fprintf(stderr, " %02X=%d", g, peak[g]); peak[g] = 0; }
                std::fprintf(stderr, "\n");
            }
        }
        for (unsigned ch = 0; ch < 2; ch++) {
            const int64_t v = (int64_t)got[ch] * (1 << ESP_OUT_SHIFT);
            chipBlock_.out[f * 2 + ch] = (int32_t)std::max<int64_t>(INT32_MIN, std::min<int64_t>(INT32_MAX, v));
        }
    }
}

// ---- audio (the chip above) ---------------------------------------------------------------------------------

// The audio chip asks for data at the sample rate; the program keeps channel 1 armed and restarts it at every
// end-of-transfer interrupt. A block that finds the channel idle is an underrun (the output stays silent).
void Board::audioBlock()
{
    const bool dmaOn = dmac(DMAOR) & 1;
    uint32_t &chcr1 = dmac(DMA1_CHCR);
    const bool outEnabled = regs_[AUDIO_CTL0] >> 30 & 1;
    int32_t out[BOARD_BLOCK_FRAMES * 2] = {};
    if (dmaOn && (chcr1 & 1) && !(chcr1 & 2) && outEnabled) {
        const uint32_t from = dmac(DMA1_SAR);
        int32_t bus[BOARD_BLOCK_FRAMES][8];
        if (Bus::isRam(from) && Bus::isRam(from + sizeof bus - 1)) std::memcpy(bus, ramPtr(from), sizeof bus);
        else std::memset(bus, 0, sizeof bus);
        dmac(DMA1_SAR) = from + (uint32_t)sizeof bus;
        static const bool stats = std::getenv("VEMU_AUDIO_STATS") != nullptr;      // peak of each of the 8 bus channels per second of unit time
        if (stats) {
            static int32_t peak[8]; static uint64_t last = 0;
            for (auto &f : bus) for (int c = 0; c < 8; c++) peak[c] = std::max(peak[c], f[c] < 0 ? -f[c] : f[c]);
            if (now() - last >= BOARD_CPU_HZ) {
                last = now();
                std::fprintf(stderr, "bus t %.1f peak:", (double)now() / BOARD_CPU_HZ);
                for (int c = 0; c < 8; c++) { std::fprintf(stderr, " %d", peak[c]); peak[c] = 0; }
                std::fprintf(stderr, "\n");
            }
        }
        dmac(DMA1_TCR) = 0;
        chcr1 |= 2;                                         // TE: the interrupt (DMTE1) follows if IE is set
        if (chip_) {                                        // the previous block's result is this block's sound
            chipIdle();
            std::memcpy(out, chipBlock_.out, sizeof out);
            std::memcpy(ret_, chipBlock_.ret, sizeof ret_);
            inputBlock(chipBlock_.adc);
            std::memcpy(chipBlock_.bus, bus, sizeof bus);
            chipBlock_.wet = esp_.running();
            chipBusy_ = true;
            chip_->start();
        } else {
            std::memcpy(chipBlock_.bus, bus, sizeof bus);
            inputBlock(chipBlock_.adc);
            chipBlock_.wet = esp_.running();
            runChip();
            std::memcpy(out, chipBlock_.out, sizeof out);
            std::memcpy(ret_, chipBlock_.ret, sizeof ret_);
        }
        blocks_++;
    } else if (audioRunning_) {
        underruns_++;
    }
    // the input channel: the chip's return slots of the last block (silence unless VEMU_INPUT_WAV feeds the analog input)
    uint32_t &chcr0 = dmac(DMA0_CHCR);
    if (dmaOn && (chcr0 & 1) && !(chcr0 & 2) && (regs_[AUDIO_CTL0] >> 29 & 1)) {
        const uint32_t to = dmac(DMA0_DAR);
        int32_t blk[BOARD_BLOCK_FRAMES][8];
        for (unsigned f = 0; f < BOARD_BLOCK_FRAMES; f++)
            for (unsigned k = 0; k < 8; k++) {
                const int64_t v = (int64_t)ret_[f][k] * (1 << ESP_OUT_SHIFT);
                blk[f][k] = (int32_t)std::max<int64_t>(INT32_MIN, std::min<int64_t>(INT32_MAX, v));
            }
        if (!inputWav_.empty() && Bus::isRam(to) && Bus::isRam(to + sizeof blk - 1)) std::memcpy(ramPtr(to), blk, sizeof blk);
        dmac(DMA0_DAR) = to + (uint32_t)sizeof blk;
        dmac(DMA0_TCR) = 0;
        chcr0 |= 2;
    }
    if (outEnabled) audioRunning_ = true;
    // The unit's VOLUME is analog and the chip's absolute level is not known: Roland's programs come out at about -35 dBFS (VC-2: -41),
    // so the board adds a fixed gain (default 8, +18 dB; VEMU_BOARD_GAIN overrides) with clipping.
    static const double gain = std::getenv("VEMU_BOARD_GAIN") ? std::atof(std::getenv("VEMU_BOARD_GAIN")) : 8.0;
    for (int32_t &v : out) v = (int32_t)std::max(-2147483648.0, std::min(2147483647.0, v * gain));
    if (audioOut) audioOut(out);
}

// VEMU_INPUT_WAV=FILE (16-bit PCM, mono or stereo, 44.1 kHz) plays into the analog input, looped; VEMU_INPUT_GAIN scales
// it (default 1 = the WAV's full scale is the chip's)
void Board::inputBlock(int32_t (*adc)[2])
{
    static const char *path = std::getenv("VEMU_INPUT_WAV");
    static const double gain = std::getenv("VEMU_INPUT_GAIN") ? std::atof(std::getenv("VEMU_INPUT_GAIN")) : 1.0;
    if (path && !inputChannels_) {
        inputChannels_ = 1;
        std::vector<uint8_t> b;
        if (slurp(path, b)) {
            for (size_t p = 12; p + 8 <= b.size();) {
                const uint32_t size = b[p + 4] | b[p + 5] << 8 | b[p + 6] << 16 | (uint32_t)b[p + 7] << 24;
                if (!std::memcmp(&b[p], "fmt ", 4)) inputChannels_ = b[p + 10];
                if (!std::memcmp(&b[p], "data", 4)) {
                    inputWav_.resize(std::min<size_t>(size, b.size() - p - 8) / 2);
                    std::memcpy(inputWav_.data(), &b[p + 8], inputWav_.size() * 2);
                    break;
                }
                p += 8 + size + (size & 1);
            }
        }
        if (inputWav_.empty()) std::fprintf(stderr, "vemu: VEMU_INPUT_WAV: no 16-bit samples in %s\n", path);
    }
    for (unsigned f = 0; f < BOARD_BLOCK_FRAMES; f++) {
        if (inputWav_.size() < (size_t)inputChannels_ || !inputChannels_) { adc[f][0] = adc[f][1] = 0; continue; }
        if (inputPos_ + inputChannels_ > inputWav_.size()) inputPos_ = 0;
        adc[f][0] = (int32_t)(inputWav_[inputPos_] * 256 * gain);
        adc[f][1] = (int32_t)(inputWav_[inputPos_ + inputChannels_ - 1] * 256 * gain);
        inputPos_ += inputChannels_;
    }
}

// MIDI messages become USB-MIDI event packets (cable 0): code index = status nibble for channel messages, 4 / 5 / 6 / 7 for
// System Exclusive in three-byte pieces, 2 / 3 / 5 / 0xF for the other system messages
void Board::midiIn(const uint8_t *m, unsigned size)
{
    if (!size) return;
    if (hinted_) sleeping_ = hinted_ = false;          // the program looks at the port again at once
    std::vector<uint8_t> packets;
    auto put = [&](uint8_t cin, const uint8_t *d, unsigned n) {
        packets.push_back(cin);
        for (unsigned i = 0; i < 3; i++) packets.push_back(i < n ? d[i] : 0);
    };
    if (m[0] == 0xF0) {
        unsigned i = 0;
        for (; size - i > 3; i += 3) put(4, m + i, 3);
        put(size - i == 3 ? 7 : size - i == 2 ? 6 : 5, m + i, size - i);
    } else if (m[0] >= 0xF8) {
        put(0xF, m, 1);
    } else if (m[0] >= 0xF0) {
        put(size == 1 ? 5 : size == 2 ? 2 : 3, m, std::min(size, 3u));
    } else {
        put(m[0] >> 4, m, std::min(size, 3u));
    }
    // split into USB packets of 64 bytes; each goes to the chip when its buffer has room (feedUsb)
    for (size_t at = 0; at < packets.size(); at += 64)
        hostPackets_.emplace_back(packets.begin() + (long)at, packets.begin() + (long)std::min(packets.size(), at + 64));
    feedUsb();
}

void Board::feedUsb()
{
    while (!hostPackets_.empty() && usb_.pendingBytes() < 64) {
        const auto &p = hostPackets_.front();
        usb_.toUnit(p.data(), (unsigned)p.size(), now());
        hostPackets_.pop_front();
    }
}

// ---- watchdog ----------------------------------------------------------------------------------------------

uint32_t Board::wdtDivider() const
{
    return 3u * (32u << (wtcsr_ & 7));                  // Pphi / 32 ... 4096, 3 CPU clocks per Pphi clock
}

void Board::wdtSettle()
{
    if (!(wtcsr_ & 0x80)) return;
    const uint64_t counts = (now() - wdtLast_) / wdtDivider();
    wdtLast_ += counts * wdtDivider();
    if (wtcnt_ + counts >= 256) wtcsr_ |= (wtcsr_ & 0x40) ? 0x10 : 0x08;     // overflow: WOVF in watchdog mode, IOVF in interval mode
    wtcnt_ = (uint32_t)((wtcnt_ + counts) & 0xFF);
}

// A watchdog-mode overflow resets the SH-4 like the RESET pin (the unit's own reboot, .tmp/hw/reboot.c, came back
// through the boot ROM and the card loader on hardware). Only the chip's own modules restart; RAM and the board's
// other chips (USB, effects chip, LCD, panel) keep their state, as nothing resets them on the board.
void Board::wdtReset()
{
    exceptions_["watchdog reset"]++;
    if (std::getenv("VEMU_WDT_WIPE")) std::memset(ramPtr(0x8FFFFFF0u), 0, 16);  // test: RAM that did not keep the launcher's note
    wtcsr_ = 0;
    wtcnt_ = 0;
    for (auto &t : tmu_) t = Tmu();
    tmu_[0].tcr = 0x100;
    tstr_ = 0;
    for (uint32_t c = 0; c < 4; c++) dmac(0xFFA0000Cu + 0x10u * c) = 0;     // DMAC channels stopped
    dmac(0xFFA00040u) = 0;
    for (uint32_t n = 0; n < 4; n++) { ipr_[n] = 0; regs_[INTC_BASE + 4 + 4 * n] = 0; }
    sleeping_ = false;
    cpu_.setSr(0x700000F0u);
    cpu_.fpscr = 0x00040001;
    cpu_.pc = 0xA0000000;
    expevt_ = 0;
    cpu_.flushCode();
}

uint64_t Board::wdtNextOverflow() const
{
    if (!(wtcsr_ & 0x80) || (wtcsr_ & 0x08)) return ~0ull;
    return wdtLast_ + (uint64_t)(256 - wtcnt_) * wdtDivider();
}

// ---- refresh timer (RTCSR / RTCNT / RTCOR) ------------------------------------------------------------------
// OS 1.07's kernel switches tasks with it: it sets OVIE while OVF is already set, which raises ROVI at once.

uint32_t Board::rtcDivider() const
{
    static const uint32_t div[8] = { 0, 4, 16, 64, 256, 1024, 2048, 4096 };
    return 3u * div[rtcsr_ >> 3 & 7];                   // Bphi / n, 3 CPU clocks per Bphi clock
}

void Board::rtcSettle()
{
    const uint32_t d = rtcDivider();
    if (!d) { rtcLast_ = now(); return; }
    uint64_t counts = (now() - rtcLast_) / d;
    rtcLast_ += counts * d;
    if (rtcor_) {                                       // as the chip does: a compare match every RTCOR counts, RFCR counts the matches, OVF when it passes the limit
        const uint64_t total = rtcnt_ + counts, matches = total / rtcor_;
        rtcnt_ = (uint32_t)(total % rtcor_);
        if (matches) {
            const uint32_t limit = (rtcsr_ & 1) ? 512 : 1024;
            rtcsr_ |= 0x80;
            const uint64_t sum = rfcr_ + matches;
            if (sum > limit) rtcsr_ |= 0x04;
            rfcr_ = (uint32_t)(sum % (limit + 1));
        }
        return;
    }
    while (counts) {
        const uint32_t dist = rtcor_ > rtcnt_ ? rtcor_ - rtcnt_ : 256 - rtcnt_;
        if (counts < dist) { rtcnt_ += (uint32_t)counts; break; }
        counts -= dist;
        rtcsr_ |= rtcor_ > rtcnt_ ? 0x80 : 0x04;        // compare match (counter clears) or overflow
        rtcnt_ = 0;
    }
}

uint64_t Board::rtcNext() const
{
    const uint32_t d = rtcDivider();
    if (!d) return ~0ull;
    uint64_t best = ~0ull;
    if (rtcor_) {
        if ((rtcsr_ & 0x40) && !(rtcsr_ & 0x80)) best = rtcLast_ + (uint64_t)(rtcor_ - rtcnt_) * d;
        if ((rtcsr_ & 0x02) && !(rtcsr_ & 0x04)) {
            const uint32_t limit = (rtcsr_ & 1) ? 512 : 1024;
            const uint64_t need = limit + 1 - rfcr_;                      // matches until RFCR passes the limit
            best = std::min(best, rtcLast_ + ((need - 1) * rtcor_ + (rtcor_ - rtcnt_)) * d);
        }
        return best;
    }
    if ((rtcsr_ & 0x40) && !(rtcsr_ & 0x80) && rtcor_ > rtcnt_) best = rtcLast_ + (uint64_t)(rtcor_ - rtcnt_) * d;
    if ((rtcsr_ & 0x02) && !(rtcsr_ & 0x04) && rtcor_ <= rtcnt_) best = std::min(best, rtcLast_ + (uint64_t)(256 - rtcnt_) * d);
    return best;
}

// ---- LCD -----------------------------------------------------------------------------------------------------

void Board::lcdStrobe(bool command)
{
    const uint8_t b = lcdLatch_;
    if (command) {
        if (b == 0x01) { std::memset(ddram_, ' ', sizeof ddram_); lcdAddress_ = 0; lcdCg_ = false; lcdIncrement_ = 1; }
        else if (b == 0x02) { lcdAddress_ = 0; lcdCg_ = false; }
        else if (b >= 0x04 && b <= 0x07) lcdIncrement_ = b & 2 ? 1 : -1;
        else if (b >= 0x08 && b <= 0x0F) lcdDisplay_ = b & 7;        // display control: bit 2 display, bit 1 cursor, bit 0 blink
        else if (b >= 0x40 && b <= 0x7F) { lcdCg_ = true; lcdAddress_ = b & 0x3F; }
        else if (b >= 0x80) { lcdCg_ = false; lcdAddress_ = b & 0x7F; }
        return;
    }
    if (lcdCg_) { cgram_[lcdAddress_ & 63] = b; lcdAddress_ = (lcdAddress_ + lcdIncrement_) & 63; }
    else { ddram_[lcdAddress_ & 127] = b; lcdAddress_ = (lcdAddress_ + lcdIncrement_) & 127; }
}

// The cursor as the window shows it: 0 off, 1 underline, 2 blinking block. Where it is: the address counter, while that points into a
// visible cell. VC-1 makes its underline blink by switching the cursor bit on and off, so the window shows it steady.
int Board::lcdCursor(int &col, int &row) const
{
    col = lcdAddress_ & 0x3F; row = (lcdAddress_ & 0x7F) >= 0x40;
    if (lcdCg_ || col >= 16 || !(lcdDisplay_ & 4)) return 0;
    return lcdDisplay_ & 2 ? 1 : lcdDisplay_ & 1 ? 2 : 0;       // the program itself switches the cursor on and off to make it blink
}

std::string Board::lcdRaw(int row) const
{
    std::string s;
    for (int i = 0; i < 16; i++) { const uint8_t c = ddram_[(row ? 0x40 : 0) + i]; s += (char)c; }
    return s;
}

std::string Board::lcdText(int row) const
{
    std::string s;
    for (int i = 0; i < 16; i++) {
        const uint8_t c = ddram_[(row ? 0x40 : 0) + i];
        s += c >= 32 && c < 127 ? (char)c : c < 8 ? '#' : ' ';
    }
    return s;
}

// ---- SCI1 (DIN MIDI out) ---------------------------------------------------------------------------------------

uint32_t Board::sciRead(uint32_t reg)
{
    switch (reg) {
    case 0x00: return sciSmr_;
    case 0x04: return sciBrr_;
    case 0x08: return sciScr_;
    case 0x10: return now() >= sciBusyUntil_ ? 0x84u : 0x00u;          // TDRE and TEND once the shift register is free
    default: { auto it = regs_.find(0xFFE00000u + reg); return it == regs_.end() ? 0 : it->second; }
    }
}

void Board::sciWrite(uint32_t reg, uint32_t v)
{
    switch (reg) {
    case 0x00: sciSmr_ = v; break;
    case 0x04: sciBrr_ = v & 0xFF; break;
    case 0x08: sciScr_ = v; break;
    case 0x0C:                                      // a byte for the DIN port: sent at the baud rate, then dropped
        sciBusyUntil_ = std::max(now(), sciBusyUntil_) + sciByteCycles();
        sciBytes_++;
        break;
    default: regs_[0xFFE00000u + reg] = v;
    }
}

// ---- SCIF2 (panel link) --------------------------------------------------------------------------------------

unsigned Board::scifTxPending()
{
    while (!txDone_.empty() && txDone_.front() <= now()) txDone_.pop_front();
    return (unsigned)txDone_.size();
}

unsigned Board::scifRxCount() { return std::min(16u, panel_.ready(now())); }

uint32_t Board::scifRead(uint32_t reg)
{
    const unsigned tx = scifTxPending(), rx = scifRxCount();
    static const unsigned ttrg[4] = { 8, 4, 2, 0 }, rtrg[4] = { 1, 4, 8, 14 };
    switch (reg) {
    case 0x00: return scsmr_;
    case 0x04: return scbrr_;
    case 0x08: return scscr_;
    case 0x10: {
        const bool tdfe = tx <= ttrg[scfcr_ >> 4 & 3], rdf = rx >= rtrg[scfcr_ >> 6 & 3];
        return (tx == 0 ? 0x40u : 0) | (tdfe ? 0x20u : 0) | (rdf ? 2u : 0) | (rx && !rdf ? 1u : 0);
    }
    case 0x14: { uint8_t b = 0; panel_.toHost(now(), b); return b; }
    case 0x18: return scfcr_;
    case 0x1C: return tx << 8 | rx;
    default: { auto it = regs_.find(0xFFE80000u + reg); return it == regs_.end() ? 0 : it->second; }
    }
}

void Board::scifWrite(uint32_t reg, uint32_t v)
{
    switch (reg) {
    case 0x00: scsmr_ = v; break;
    case 0x04:
        scbrr_ = v & 0xFF;
        panel_.setByteCycles(960 * ((v & 0xFF) + 1));
        break;
    case 0x08: scscr_ = v; break;
    case 0x0C: {                                    // transmit FIFO
        scifTxPending();
        const uint64_t start = txDone_.empty() ? now() : txDone_.back();
        txDone_.push_back(start + 960ull * (scbrr_ + 1));
        panel_.fromHost((uint8_t)v, now());
        break;
    }
    case 0x18: scfcr_ = v; break;
    default: regs_[0xFFE80000u + reg] = v;
    }
}

// ---- registers -----------------------------------------------------------------------------------------------

// SCL = PB0, SDA = PB1; PCTRB bits 3-2 = 01 make PB1 an output, otherwise it floats high
void Board::eepromLines()
{
    const uint32_t pctrb = regs_[0xFF800040u];
    const bool scl = pdtrb_ & 1;
    const bool sdaMaster = (pctrb >> 2 & 3) == 1 ? (pdtrb_ >> 1 & 1) : true;
    eeprom_.lines(scl, sdaMaster);
}

void Board::prefetch(uint32_t a)
{
    if (a == IDLE_HINT || a == WAIT_HINT) {         // the program has nothing to do until something happens (see board.h)
        static const bool off = std::getenv("VEMU_NO_IDLE") != nullptr;
        if (off || !hostPackets_.empty() || bus_.next()) return;
        hintUntil_ = 0;
        if (a == WAIT_HINT) {                       // until TMU0 counts down to r0 (free running from 0xFFFFFFFF, as bare/board.c sets it)
            tmuSettle(0);
            const Tmu &t = tmu_[0];
            if (!t.running || t.tcor != 0xFFFFFFFFu) return;
            const uint32_t steps = t.tcnt - cpu_.r[0];
            hintUntil_ = (t.last + steps) * tmuDivider(t) * 12;
            if (!steps || hintUntil_ <= now()) return;
        }
        cpu_.sleeping = true;
        hinted_ = true;
        return;
    }
    if (a < 0xE0000000u || a >= 0xE4000000u) return;
    const unsigned q = a >> 5 & 1;
    const uint32_t qacr = regs_[q ? 0xFF00003Cu : 0xFF000038u];
    const uint32_t to = (a & 0x03FFFFE0u) | (qacr & 0x1Cu) << 24;
    for (int i = 0; i < 8; i++) cpu_.write32(to + 4 * i, storeQueue_[q][i]);
}

void Board::noteTouch(uint32_t a, unsigned size, bool write, uint32_t value)
{
    if (!options_.profile && !options_.trace && !watching_) return;
    static const char *watch = std::getenv("VEMU_WATCH");   // (a register watch needs the profile switch on)          // VEMU_WATCH=A4000000-A4000100: every access
    static uint32_t lo = 0, hi = 0;
    static unsigned shown = 0;
    if (watch && !hi) { lo = (uint32_t)std::strtoul(watch, nullptr, 16); const char *d = std::strchr(watch, '-'); hi = d ? (uint32_t)std::strtoul(d + 1, nullptr, 16) : lo + 1; }
    if (watch && a >= lo && a < hi && shown++ < 20000)
        std::fprintf(stderr, "%s %08X %s%u = %08X  pc %08X  t %.6f\n", write ? "W" : "R", a, write ? "w" : "r", size * 8, value, cpu_.pc,
                     (double)now() / BOARD_CPU_HZ);
    Touch &t = touched_[a];
    if (t.reads + t.writes == 0) {
        t.firstPc = cpu_.pc;
        if (options_.trace && traced_++ < options_.traceLimit)
            std::fprintf(stderr, "%-3s %08X (%s) %s%u = %08X  pc %08X\n", write ? "W" : "R", a, area(a), write ? "w" : "r", size * 8,
                         value, cpu_.pc);
    }
    (write ? t.writes : t.reads)++;
    t.last = value;
    t.size = size;
}

uint32_t Board::ioRead2(uint32_t a, unsigned size)
{
    uint32_t v = 0;
    if (a >= 0xE0000000u && a < 0xE4000000u) return storeQueue_[a >> 5 & 1][a >> 2 & 7];
    if (a >= 0x7C000000u && a < 0x80000000u) { std::memcpy(&v, &ocRam_[a & 0x1FFF & ~(size - 1)], size); return v; }
    if (a >= 0xFF000000u || (a >= 0xFE000000u)) {
        if (a >= TMU_BASE && a < TMU_BASE + 0x30) {
            const uint32_t off = a - TMU_BASE;
            if (off == 4) return tstr_;
            if (off >= 8) {
                const int c = (int)((off - 8) / 12);
                const uint32_t reg = (off - 8) % 12;
                if (c < 3) {
                    tmuSettle(c);
                    return reg == 0 ? tmu_[c].tcor : reg == 4 ? tmu_[c].tcnt : tmu_[c].tcr;
                }
            }
        } else if (a == 0xFF80001Cu) { rtcSettle(); v = rtcsr_;
        } else if (a == 0xFF800020u) { rtcSettle(); v = rtcnt_;
        } else if (a == 0xFF800024u) { v = rtcor_;
        } else if (a == 0xFF800028u) { rtcSettle(); v = rfcr_;
        } else if (a == 0xFFC00008u) { wdtSettle(); v = wtcnt_;
        } else if (a == 0xFFC0000Cu) { wdtSettle(); v = wtcsr_;
        } else if (a >= 0xFFE00000u && a < 0xFFE00020u) {
            v = sciRead(a - 0xFFE00000u);
        } else if (a >= 0xFFE80000u && a < 0xFFE80028u) {
            v = scifRead(a - 0xFFE80000u);
        } else if (a == 0xFF800044u) {
            const uint32_t pctrb = regs_[0xFF800040u];
            const bool master = (pctrb >> 2 & 3) == 1 ? (pdtrb_ >> 1 & 1) : true;
            v = (pdtrb_ & ~2u) | ((master && eeprom_.drive()) ? 2u : 0u);
        } else if (a == PDTRA) {
            v = (pdtra_ & ~0x0900u) | (usb_.attention(now()) ? 0 : 0x0800u) | (card_.present() ? 0 : 0x0200u) | (nand_.present() ? 0x4000u : 0) | (nor_.present() ? 0x0020u : 0);     // NAND ready (14), NOR ready (5); card present (9 = 0), USB MCU ready (11 low), LCD not busy (8)
        } else if (a == 0xFF000024u) v = expevt_;
        else if (a == 0xFF000028u) v = intevt_;
        else if (a == 0xFF000020u) v = tra_;
        else if (a == 0xFF000000u) v = 0x04050045u >> 0;       // placeholder: see PVR below
        else if (a == 0xFF000030u) v = 0x04050045u;            // PVR
        else if (a == 0xFF000044u) v = 0x20480000u;            // CVR
        else if (isDmac(a)) v = dmac(a);
        else { auto it = regs_.find(a); v = it == regs_.end() ? 0 : it->second; }
        if (size < 4) v &= (1u << (8 * size)) - 1;
        noteTouch(a, size, false, v);
        return v;
    }
    const uint32_t phys = a & 0x1FFFFFFFu;
    if (phys >= 0x14000000u && phys < 0x1C000000u && card_.present()) {                  // PC card, areas 5 and 6
        v = card_.read(phys >> 24 & 3, phys & 0xFFFFFF, size);
        noteTouch(a, size, false, v);
        return v;
    }
    if (phys == 0x12000000u && nand_.present()) {                          // the flash chip's data port (a long word is four reads)
        for (unsigned i = 0; i < size; i++) v |= (uint32_t)nand_.read() << (8 * i);
        noteTouch(a, size, false, v);
        return v;
    }
    if (phys >= 0x04000000u && phys < 0x04000080u) {                      // the USB mass storage chip (16-bit registers)
        v = disk_.read(phys & 0x7E);
        if (size == 1) v = (phys & 1) ? v >> 8 : v & 0xFF;
        noteTouch(a, size, false, v);
        return v;
    }
    if (phys >= 0x10000000u && phys < 0x10004000u) {                      // the effects chip's host port
        chipIdle();
        for (unsigned i = 0; i < size; i++) v |= (uint32_t)esp_.read(phys - 0x10000000u + i) << (8 * i);
        noteTouch(a, size, false, v);
        return v;
    }
    if (phys >= 0x11000000u && phys < 0x11000003u) {
        v = usb_.read(phys - 0x11000000u, now());
        noteTouch(a, size, false, v);
        return v;
    }
    if (phys < 0x01000000u && nor_.present() && nor_.read(phys, size, v)) {      // NOR flash reads
        noteTouch(a, size, false, v);
        return v;
    }
    auto it = regs_.find(a & 0x1FFFFFFFu);
    v = it == regs_.end() ? 0 : it->second;
    if (size < 4) v &= (1u << (8 * size)) - 1;
    noteTouch(a, size, false, v);
    return v;
}

// Register trace for the research notes (docs/bare/rolandboot.md): one line per access, "seconds pc W|R address size value".
// Store queue and on-chip RAM are memory, not registers, and are left out. Run with VEMU_JIT=0 for exact pcs.
uint64_t Board::stableUntil(uint32_t a)
{
    if (a == TMU_BASE + 0x10 || a == TMU_BASE + 0x1C || a == TMU_BASE + 0x28) {        // TCR0-2: UNF sets at the next underflow
        const Tmu &t = tmu_[(a - TMU_BASE - 0x10) / 12];
        if (!t.running || (t.tcr & 0x100)) return ~0ull;
        return (t.last + t.tcnt + 1) * tmuDivider(t) * 12;
    }
    return 0;
}

void Board::spin(uint32_t a, uint32_t v)
{
    static const bool off = std::getenv("VEMU_NO_SPIN") != nullptr;
    if (off) return;
    const uint64_t at = cpu_.instructions;
    Sh4State regs = cpu_;
    regs.pc = 0;                                    // the translated code keeps pc only at block exits
    const bool same = a == spin_.addr && v == spin_.value && ioWrites_ == spin_.writes && at > spin_.at;
    const uint64_t period = same ? at - spin_.at : 0;
    if (same && period == spin_.period && period <= 256 && !std::memcmp(&regs, &spin_.regs, sizeof regs)) {
        if (++spin_.count >= 8) {
            const uint64_t until = stableUntil(a);
            uint64_t turns = cpu_.skipRoom() / period;
            // the read after the skip must still see the same value: now() = instructions * 9 / 10 + idle_ < until
            while (turns && (at + turns * period) * 9 / 10 + idle_ >= until) {
                const uint64_t limit = until > idle_ ? (until - idle_) * 10 / 9 : 0;
                const uint64_t fit = limit > at ? (limit - at) / period : 0;
                turns = fit < turns ? fit : turns - 1;
            }
            if (turns) { cpu_.skip(turns * period); spunInstructions_ += turns * period; }
            spin_.at = at + turns * period;
            return;
        }
    } else {
        spin_.count = 0;
    }
    spin_.addr = a; spin_.value = v; spin_.writes = ioWrites_; spin_.period = period; spin_.at = at; spin_.regs = regs;
}

uint32_t Board::ioRead(uint32_t a, unsigned size)
{
    const uint32_t v = ioRead2(a, size);
    if (a >= TMU_BASE + 0x10 && a <= TMU_BASE + 0x28) spin(a, v);
    if (ioLog_ && ioLogReads_ && inIoWindow() && !(a >= 0xE0000000u && a < 0xE4000000u) && !(a >= 0x7C000000u && a < 0x80000000u))
        std::fprintf(ioLog_, "%.6f %08X R %08X %u %0*X\n", (double)now() / BOARD_CPU_HZ, cpu_.pc, a, size, (int)size * 2, v);
    return v;
}

void Board::ioWrite(uint32_t a, uint32_t v, unsigned size)
{
    ioWrites_++;
    if (ioLog_ && inIoWindow() && !(a >= 0xE0000000u && a < 0xE4000000u) && !(a >= 0x7C000000u && a < 0x80000000u))
        std::fprintf(ioLog_, "%.6f %08X W %08X %u %0*X\n", (double)now() / BOARD_CPU_HZ, cpu_.pc, a, size, (int)size * 2, v);
    ioWrite2(a, v, size);
}

void Board::ioWrite2(uint32_t a, uint32_t v, unsigned size)
{
    if (a >= 0xE0000000u && a < 0xE4000000u) { storeQueue_[a >> 5 & 1][a >> 2 & 7] = v; return; }
    if (a >= 0x7C000000u && a < 0x80000000u) { std::memcpy(&ocRam_[a & 0x1FFF & ~(size - 1)], &v, size); return; }
    noteTouch(a, size, true, v);
    if (a >= 0xFE000000u) {
        if (a >= TMU_BASE && a < TMU_BASE + 0x30) {
            const uint32_t off = a - TMU_BASE;
            if (off == 4) {
                for (int c = 0; c < 3; c++) tmuSettle(c);
                tstr_ = (uint8_t)v;
                for (int c = 0; c < 3; c++) {
                    const bool on = tstr_ >> c & 1;
                    if (on && !tmu_[c].running) tmu_[c].last = tmuSteps(tmu_[c]);
                    tmu_[c].running = on;
                }
                return;
            }
            if (off >= 8) {
                const int c = (int)((off - 8) / 12);
                const uint32_t reg = (off - 8) % 12;
                if (c < 3) {
                    tmuSettle(c);
                    Tmu &t = tmu_[c];
                    if (reg == 0) t.tcor = v;
                    else if (reg == 4) t.tcnt = v;
                    else if (reg == 8) {
                        const uint16_t old = t.tcr;
                        t.tcr = (uint16_t)((v & ~0x100u) | (old & v & 0x100u));
                        t.last = tmuSteps(t);
                    }
                    return;
                }
            }
        } else if (a == 0xFF800028u) {                                   // RFCR: 0xA4 in the high byte
            rtcSettle();
            if ((v >> 8 & 0xFF) == 0xA4) rfcr_ = v & 0x3FF;
            return;
        } else if (a == 0xFF80001Cu || a == 0xFF800020u || a == 0xFF800024u) {   // 0xA5 in the high byte: the write key
            rtcSettle();
            if ((v >> 8 & 0xFF) == 0xA5) {
                const uint32_t low = v & 0xFF;
                if (a == 0xFF80001Cu) {
                    const uint32_t oldDiv = rtcDivider();
                    rtcsr_ = (low & 0x3B) | (rtcsr_ & low & 0x84);   // CMF and OVF clear only by writing 0
                    if (!oldDiv && rtcDivider()) rtcLast_ = now();
                } else if (a == 0xFF800020u) rtcnt_ = low;
                else rtcor_ = low;
            }
            return;
        } else if (a == 0xFFC00008u || a == 0xFFC0000Cu) {               // 0x5A / 0xA5 in the high byte: the write key
            wdtSettle();
            const uint32_t key = v >> 8 & 0xFF, low = v & 0xFF;
            if (a == 0xFFC00008u && key == 0x5A) wtcnt_ = low;
            if (a == 0xFFC0000Cu && key == 0xA5) {
                const bool wasOn = wtcsr_ & 0x80;
                wtcsr_ = (low & 0xC7) | (wtcsr_ & 0x38 & low);   // bits 3-4 clear by writing 0
                if (!wasOn && (wtcsr_ & 0x80)) wdtLast_ = now();
            }
            return;
        } else if (a >= 0xFFE00000u && a < 0xFFE00020u) {
            sciWrite(a - 0xFFE00000u, v);
            return;
        } else if (a >= 0xFFE80000u && a < 0xFFE80028u) {
            scifWrite(a - 0xFFE80000u, v);
            return;
        } else if (a == 0xFF800044u) {
            pdtrb_ = v & 0xFFFF;
            regs_[a] = v;
            eepromLines();
            return;
        } else if (a == 0xFF800040u) {
            regs_[a] = v;
            eepromLines();
            return;
        } else if (a == PDTRA) {
            const uint32_t old = pdtra_;
            pdtra_ = v & (size == 1 ? 0xFF : 0xFFFF);
            if (size == 2 && (old & 0x1000) == 0 && (pdtra_ & 0x1000) && (pdtra_ & 0x8000)) lcdStrobe(pdtra_ >> 13 & 1);
            return;
        }
        if (isDmac(a)) { dmac(a) = v; return; }
        regs_[a] = v;
        if (a >= INTC_BASE + 4 && a <= INTC_BASE + 0x10 && !(a & 3)) ipr_[(a - INTC_BASE - 4) / 4] = v & 0xFFFF;
        return;
    }
    const uint32_t phys = a & 0x1FFFFFFFu;
    if (phys >= 0x04000000u && phys < 0x04000080u) { disk_.write(phys & 0x7E, (uint16_t)v); return; }
    if (phys >= 0x10000000u && phys < 0x10004000u) {
        chipIdle();
        for (unsigned i = 0; i < size; i++) esp_.write(phys - 0x10000000u + i, (uint8_t)(v >> (8 * i)));
        return;
    }
    if (phys >= 0x14000000u && phys < 0x1C000000u && card_.present()) { card_.write(phys >> 24 & 3, phys & 0xFFFFFF, v, size); return; }
    if (phys == AUDIO_CTL0) { regs_[phys] = v; if ((v >> 30 & 1) && !nextBlock_) nextBlock_ = now() + BOARD_BLOCK_CYCLES; return; }
    if (phys == LCD_DATA_PHYS) { lcdLatch_ = (uint8_t)v; return; }
    if (phys < Nor::SIZE && nor_.present()) { nor_.write(phys, v, size); return; }
    if (phys == 0x13000000u && nand_.present()) { nand_.control((uint8_t)v); return; }
    if (phys == 0x12000000u && nand_.present()) { for (unsigned i = 0; i < size; i++) nand_.write((uint8_t)(v >> (8 * i))); return; }
    if (phys >= 0x11000000u && phys < 0x11000003u) { usb_.write(phys - 0x11000000u, (uint8_t)v, now()); return; }
    regs_[phys] = v;
}

void Board::report(FILE *out)
{
    std::fprintf(out, "pc %08X, %llu instructions, %.3f s (%llu idle cycles, %llu of them idle hints)%s\n", cpu_.pc, (unsigned long long)cpu_.instructions,
                 (double)now() / BOARD_CPU_HZ, (unsigned long long)idle_, (unsigned long long)hinted_cycles_, sleeping_ ? ", asleep" : "");
    std::fprintf(out, "wait loops: %llu instructions skipped\n", (unsigned long long)spunInstructions_);
    std::fprintf(out, "pr %08X sp %08X sr %08X", cpu_.pr, cpu_.r[15], cpu_.sr());
    for (int i = 0; i < 16; i++) std::fprintf(out, "%s r%d=%08X", i % 6 ? "" : "\n  ", i, cpu_.r[i]);
    std::fprintf(out, "\n");
    if (failed()) std::fprintf(out, "stopped: %s\n", failure_.c_str());
    std::fprintf(out, "LCD |%s|\n    |%s|\n", lcdText(0).c_str(), lcdText(1).c_str());
    uint8_t leds[LED_COUNT];
    std::string changes;
    for (unsigned i = 0; i < LED_COUNT; i++) {
        leds[i] = panel_.led(LED_ROW[i], LED_COLUMN[i]);
        changes += std::string(i ? " " : "") + LED_NAMES[i] + "=" + std::to_string(panel_.ledChanged(LED_ROW[i], LED_COLUMN[i]));
    }
    std::fprintf(out, "LEDs %s\nLED changes %s\n", ledText(leds).c_str(), changes.c_str());
    std::fprintf(out, "RTOS tasks (task table 0x8C2C0A48: entry, tcb, name; tcb words):\n");
    for (uint32_t e = 0x8C2C0A48; e < 0x8C2C0A48 + 20 * 40; e += 20) {
        uint32_t w[5], tcb;
        std::memcpy(w, ramPtr(e), 20);
        if (!w[0]) break;
        std::string name;
        if (Bus::isRam(w[4])) for (const uint8_t *c = ramPtr(w[4]); *c && name.size() < 16; c++) name += (char)*c;
        tcb = w[1];
        std::fprintf(out, "  %08X %08X %-10s", w[0], tcb, name.c_str());
        if (Bus::isRam(tcb)) for (int i = 0; i < 8; i++) { uint32_t x; std::memcpy(&x, ramPtr(tcb + 4 * i), 4); std::fprintf(out, " %08X", x); }
        std::fprintf(out, "\n");
    }
    std::fprintf(out, "REF: RTCSR %02X RTCNT %02X RTCOR %02X; WDT: WTCSR %02X WTCNT %02X; interrupts asserted now:", rtcsr_, rtcnt_, rtcor_, wtcsr_, wtcnt_);
    for (unsigned i = 0; i < SOURCE_COUNT; i++) if (asserted(i)) std::fprintf(out, " %s(level %u)", SOURCES[i].name, level(SOURCES[i]));
    std::fprintf(out, "\n");
    std::fprintf(out, "events:\n");
    std::map<std::string, uint64_t> events = exceptions_;
    for (unsigned i = 0; i < SOURCE_COUNT; i++) if (interrupts_[i]) events[std::string("interrupt ") + SOURCES[i].name] += interrupts_[i];
    for (const auto &e : events) std::fprintf(out, "  %-40s %llu\n", e.first.c_str(), (unsigned long long)e.second);
    std::vector<std::pair<uint64_t, uint32_t>> top;
    for (const auto &e : samples_) top.push_back({ e.second, e.first });
    std::sort(top.rbegin(), top.rend());
    std::fprintf(out, "where the CPU was (16-byte buckets, share of slices):\n");
    uint64_t all = 0;
    for (const auto &e : samples_) all += e.second;
    for (size_t i = 0; i < top.size() && i < 8; i++) std::fprintf(out, "  %08X  %5.1f %%\n", top[i].second, 100.0 * (double)top[i].first / (double)all);
    std::fprintf(out, "registers touched (address, area, reads, writes, last value, first pc):\n");
    for (const auto &t : touched_)
        std::fprintf(out, "  %08X %-14s r %-8llu w %-8llu last %08X  pc %08X\n", t.first, area(t.first), (unsigned long long)t.second.reads,
                     (unsigned long long)t.second.writes, t.second.last, t.second.firstPc);
}

} // namespace vemu
