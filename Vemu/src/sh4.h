// SH-4 interpreter: the user-mode integer and FPU instruction set, enough for the code the VariOS runs.
// No MMU, caches or exceptions. Firmware services are reached through a trap opcode (see machine.h).
#pragma once

#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>

namespace vemu {

constexpr uint16_t TRAP_OPCODE = 0xFFFD;            // undefined on SH-4: planted at emulated firmware entries

// Memory seen by the CPU. SDRAM (area 3, any mirror) is accessed directly; everything else goes to io().
class Bus {
public:
    static constexpr uint32_t RAM_BASE = 0x0C000000u, RAM_SIZE = 0x04000000u;
    uint8_t *ram = nullptr;

    virtual ~Bus() = default;
    virtual uint32_t ioRead(uint32_t address, unsigned size) = 0;
    virtual void ioWrite(uint32_t address, uint32_t value, unsigned size) = 0;
    virtual void prefetch(uint32_t address) { (void)address; }

    static bool isRam(uint32_t a) { return a < 0xE0000000u && (a & 0x1FFFFFFFu) - RAM_BASE < RAM_SIZE; }
    // instructions may also come from the boot flash (area 0, any mirror): `rom`, `romSize` bytes, read only here
    const uint8_t *rom = nullptr;
    uint32_t romSize = 0;
    static bool isRomPc(uint32_t a) { return a < 0xE0000000u && (a & 0x1FFFFFFFu) < 0x04000000u; }
    const uint8_t *codePtr(uint32_t a) const {
        if (isRam(a)) return ram + ((a & 0x1FFFFFFFu) - RAM_BASE);
        const uint32_t p = a & 0x1FFFFFFFu;
        return rom && p + 1 < romSize ? rom + p : nullptr;
    }
    uint8_t *ramPtr(uint32_t a) { return ram + ((a & 0x1FFFFFFFu) - RAM_BASE); }
};

struct Sh4State {
    uint32_t r[16] = {}, rbank[8] = {};
    uint32_t pc = 0, pr = 0, gbr = 0, vbr = 0, ssr = 0, spc = 0, sgr = 0, dbr = 0, mach = 0, macl = 0;
    uint32_t t = 0, s = 0, q = 0, m = 0, srRest = 0x700000F0u;      // SR without T, S, Q, M
    uint32_t fpscr = 0x00040001u, fpul = 0;
    uint32_t fp[2][16] = {};                                        // [bank][n]; bank FPSCR.FR is FRn
};

class Jit;

class Sh4 : public Sh4State {
public:
    enum Stop { BUDGET, TRAP, FAULT, SLEEP };

    explicit Sh4(Bus &bus);
    ~Sh4();

    // Translate SH-4 code to x86-64 blocks (src/sh4jit.cpp). The interpreter stays as the reference and the fallback;
    // both give identical state and instruction counts. On by default unless VEMU_JIT=0.
    void enableJit(bool on);
    bool jitEnabled() const { return jit_ != nullptr; }
    // Call after SDRAM is changed behind the CPU's back (program loads, planted traps).
    void flushCode();

    // Executes until a trap opcode (pc then points at it), a fault, or at least `budget` instructions.
    Stop run(uint64_t budget);

    uint64_t instructions = 0;
    const char *fault = nullptr;
    uint32_t faultAddress = 0;
    // What the fault is as a SH-4 exception: EXPEVT code (0x180 illegal instruction, 0x0E0 / 0x100 address error
    // on read / write, 0x160 TRAPA with faultAddress = imm * 4). A board turns a FAULT stop into the exception.
    uint32_t faultCode = 0x180;
    std::function<void(Sh4 &)> onStep;          // interpreter only (VEMU_JIT=0): called before every instruction
    bool sleeping = false;                      // SLEEP executed: run() stops with SLEEP, pc after the instruction

    // Exception or interrupt entry: the state goes to SPC, SSR and SGR, SR gets MD, RB and BL, execution continues at
    // VBR + offset (0x100 general, 0x600 interrupt). The caller sets EXPEVT or INTEVT.
    void enter(uint32_t offset, uint32_t returnPc);
    bool interruptsOpen(unsigned level) const { return !(srRest & 0x10000000u) && level > (srRest >> 4 & 15); }
    uint64_t jitEnd_ = 0;                       // the instruction count run() stops at (also used by the translated code)
    // Moves the clock `n` instructions ahead inside run(), as if they had executed: for a wait loop the bus has proven to change
    // nothing (Board::spin). The caller keeps runEnd() in view.
    // How far: in translated code the rest of the block is paid for already, so no further than the budget left (jitRem_);
    // in the interpreter (the instruction being executed is counted after it) to one before the end.
    uint64_t skipRoom() const
    {
        if (inJit_) return jitRem_ > 0 ? (uint64_t)jitRem_ : 0;
        return jitEnd_ > instructions + 1 ? jitEnd_ - instructions - 1 : 0;
    }
    void skip(uint64_t n) { instructions += n; jitRem_ -= (int64_t)n; }
    bool inJit_ = false;                        // translated code is running (set around it by the translator)
    int64_t jitRem_ = 0;
    void *jitSlot_ = nullptr;
    uint32_t jitTmp_ = 0;                       // scratch for translated code (the address of a 64-bit FMOV)

    uint32_t sr() const { return srRest | t | s << 1 | q << 8 | m << 9; }
    void setSr(uint32_t v);

    uint8_t read8(uint32_t a);
    uint16_t read16(uint32_t a);
    uint32_t read32(uint32_t a);
    void write8(uint32_t a, uint32_t v);
    void write16(uint32_t a, uint32_t v);
    void write32(uint32_t a, uint32_t v);

    Bus &bus_;
    uint32_t hostMode_ = ~0u;                   // FPSCR RM/DN bits the host MXCSR is set for
    void applyFpscr();                          // host rounding and denormal mode from FPSCR
    void fipr(unsigned n);                      // FIPR FVm,FVn (n: bits 8-11 of the opcode); the translator calls it too
    void execute(uint16_t op);
    bool step(Stop &stop);                      // one instruction (a branch with its slot); true when run must stop

private:
    std::unique_ptr<Jit> jit_;
    Stop runInterpreted(uint64_t end);
    void group0(uint16_t op);
    void group4(uint16_t op);
    void fpu(uint16_t op);
    void delaySlot();
    void branch(uint32_t target);               // delayed branch: runs the slot, then jumps
    void raise(const char *what, uint32_t address, uint32_t code = 0x180);
    bool inSlot_ = false;

    float fr(unsigned n) const { float f; std::memcpy(&f, &fp[fpscr >> 21 & 1][n], 4); return f; }
    void setFr(unsigned n, float f) { std::memcpy(&fp[fpscr >> 21 & 1][n], &f, 4); }
    double dr(unsigned n) const;
    void setDr(unsigned n, double d);
    uint32_t &pairReg(unsigned n, unsigned word);       // FMOV with SZ=1: DRn or XDn
    void fload(unsigned n, uint32_t address);
    void fstore(unsigned n, uint32_t address);
};

} // namespace vemu
