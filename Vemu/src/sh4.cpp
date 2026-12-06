// Build this file with -frounding-math -ffp-contract=off: guest rounding follows FPSCR through MXCSR.
#include "sh4.h"

#include "sh4jit.h"

#include <cmath>
#include <cstdlib>
#include <immintrin.h>

namespace vemu {

Sh4::Sh4(Bus &bus) : bus_(bus)
{
    const char *e = std::getenv("VEMU_JIT");
    if (!e || std::strcmp(e, "0") != 0) enableJit(true);
}

Sh4::~Sh4() = default;

void Sh4::enableJit(bool on)
{
    if (on && !jit_) jit_ = Jit::create(*this);         // null when the host cannot run it
    else if (!on) jit_.reset();
}

void Sh4::flushCode()
{
    if (jit_) jit_->flush();
}

void Sh4::raise(const char *what, uint32_t address, uint32_t code)
{
    if (!fault) { fault = what; faultAddress = address; faultCode = code; }
}

void Sh4::enter(uint32_t offset, uint32_t returnPc)
{
    spc = returnPc;
    ssr = sr();
    sgr = r[15];
    setSr(sr() | 0x70000000u);
    pc = vbr + offset;
}

uint8_t Sh4::read8(uint32_t a)
{
    if (Bus::isRam(a)) return *bus_.ramPtr(a);
    return (uint8_t)bus_.ioRead(a, 1);
}

uint16_t Sh4::read16(uint32_t a)
{
    if (a & 1) { raise("unaligned 16-bit read", a, 0x0E0); return 0; }
    if (Bus::isRam(a)) { uint16_t v; std::memcpy(&v, bus_.ramPtr(a), 2); return v; }
    return (uint16_t)bus_.ioRead(a, 2);
}

uint32_t Sh4::read32(uint32_t a)
{
    if (a & 3) { raise("unaligned 32-bit read", a, 0x0E0); return 0; }
    if (Bus::isRam(a)) { uint32_t v; std::memcpy(&v, bus_.ramPtr(a), 4); return v; }
    return bus_.ioRead(a, 4);
}

void Sh4::write8(uint32_t a, uint32_t v)
{
    if (jit_) jit_->written(a);
    if (Bus::isRam(a)) *bus_.ramPtr(a) = (uint8_t)v;
    else bus_.ioWrite(a, v & 0xFF, 1);
}

void Sh4::write16(uint32_t a, uint32_t v)
{
    if (a & 1) { raise("unaligned 16-bit write", a, 0x100); return; }
    if (jit_) jit_->written(a);
    if (Bus::isRam(a)) { uint16_t w = (uint16_t)v; std::memcpy(bus_.ramPtr(a), &w, 2); }
    else bus_.ioWrite(a, v & 0xFFFF, 2);
}

void Sh4::write32(uint32_t a, uint32_t v)
{
    if (a & 3) { raise("unaligned 32-bit write", a, 0x100); return; }
    if (jit_) jit_->written(a);
    if (Bus::isRam(a)) std::memcpy(bus_.ramPtr(a), &v, 4);
    else bus_.ioWrite(a, v, 4);
}

void Sh4::setSr(uint32_t v)
{
    // register bank 1 is active when MD and RB are both set
    auto bank = [](uint32_t x) { return (x & 0x60000000u) == 0x60000000u; };
    if (bank(v) != bank(srRest))
        for (int i = 0; i < 8; i++) { uint32_t x = r[i]; r[i] = rbank[i]; rbank[i] = x; }
    t = v & 1; s = v >> 1 & 1; q = v >> 8 & 1; m = v >> 9 & 1;
    srRest = v & 0x700080F0u;
}

void Sh4::applyFpscr()
{
    // compiled code writes FPSCR all the time to switch PR and SZ: touch MXCSR only when RM or DN change
    const uint32_t mode = fpscr & 0x40003u;
    if (mode == hostMode_) return;
    hostMode_ = mode;
    unsigned csr = _mm_getcsr() & ~(_MM_ROUND_MASK | 0x8000u | 0x0040u);
    csr |= (fpscr & 3) == 1 ? _MM_ROUND_TOWARD_ZERO : _MM_ROUND_NEAREST;
    if (fpscr & 0x40000u) csr |= 0x8000u | 0x0040u;     // DN: flush to zero, denormals are zero
    _mm_setcsr(csr);
}

double Sh4::dr(unsigned n) const
{
    unsigned bank = fpscr >> 21 & 1;
    uint64_t v = (uint64_t)fp[bank][n & 14] << 32 | fp[bank][(n & 14) + 1];
    double d; std::memcpy(&d, &v, 8); return d;
}

void Sh4::setDr(unsigned n, double d)
{
    unsigned bank = fpscr >> 21 & 1;
    uint64_t v; std::memcpy(&v, &d, 8);
    fp[bank][n & 14] = (uint32_t)(v >> 32);
    fp[bank][(n & 14) + 1] = (uint32_t)v;
}

uint32_t &Sh4::pairReg(unsigned n, unsigned word)
{
    unsigned bank = (fpscr >> 21 & 1) ^ (n & 1);        // odd register numbers name the other bank (XDn)
    return fp[bank][(n & 14) + word];
}

// one out-of-line function for the interpreter (whose loop is flattened) and the translated code: the same machine code, so
// even NaN payloads agree
__attribute__((noinline)) void Sh4::fipr(unsigned n)
{
    const unsigned vn = n & 12, vm = (n & 3) << 2;
    float sum = 0.0f;
    for (int i = 0; i < 4; i++) sum += fr(vm + i) * fr(vn + i);
    setFr(vn + 3, sum);
}

void Sh4::fload(unsigned n, uint32_t a)
{
    if (fpscr & 0x100000u) { pairReg(n, 0) = read32(a); pairReg(n, 1) = read32(a + 4); }
    else fp[fpscr >> 21 & 1][n] = read32(a);
}

void Sh4::fstore(unsigned n, uint32_t a)
{
    if (fpscr & 0x100000u) { write32(a, pairReg(n, 0)); write32(a + 4, pairReg(n, 1)); }
    else write32(a, fp[fpscr >> 21 & 1][n]);
}

void Sh4::delaySlot()
{
    uint32_t at = pc + 2;
    const uint8_t *slot = bus_.codePtr(at);
    if (!slot) { raise("fetch outside SDRAM", at); return; }
    uint16_t op; std::memcpy(&op, slot, 2);
    uint32_t branchPc = pc;
    pc = at;
    inSlot_ = true;
    execute(op);
    inSlot_ = false;
    pc = branchPc;
    instructions++;
}

void Sh4::branch(uint32_t target)
{
    if (inSlot_) { raise("branch in a delay slot", pc); return; }
    delaySlot();
    pc = target - 2;                                    // execute()'s caller adds 2
}

bool Sh4::step(Stop &stop)
{
    const uint8_t *code = (pc & 1) ? nullptr : bus_.codePtr(pc);
    if (!code) { raise("fetch outside SDRAM", pc); stop = FAULT; return true; }
    uint16_t op; std::memcpy(&op, code, 2);
    if (op == TRAP_OPCODE) { stop = TRAP; return true; }
    const uint32_t at = pc;
    if (onStep) onStep(*this);
    execute(op);
    if (fault) { pc = at; stop = FAULT; return true; }
    pc += 2;
    instructions++;
    if (sleeping) { sleeping = false; stop = SLEEP; return true; }
    return false;
}

__attribute__((flatten)) Sh4::Stop Sh4::runInterpreted(uint64_t end)
{
    Stop stop = BUDGET;
    while (instructions < end)
        if (step(stop)) break;
    return stop;
}

Sh4::Stop Sh4::run(uint64_t budget)
{
    const unsigned hostCsr = _mm_getcsr();
    hostMode_ = ~0u;
    applyFpscr();
    const uint64_t end = instructions + budget;
    jitEnd_ = end;
    const Stop stop = jit_ ? jit_->run(end) : runInterpreted(end);
    _mm_setcsr(hostCsr);
    return stop;
}

#define N ((op >> 8) & 15)
#define M ((op >> 4) & 15)
#define D4 (op & 15)
#define IMM8 (op & 255)
#define SIMM8 ((int32_t)(int8_t)(op & 255))

void Sh4::execute(uint16_t op)
{
    switch (op >> 12) {
    case 0x0: group0(op); break;
    case 0x1: write32(r[N] + D4 * 4, r[M]); break;
    case 0x2:
        switch (op & 15) {
        case 0x0: write8(r[N], r[M]); break;
        case 0x1: write16(r[N], r[M]); break;
        case 0x2: write32(r[N], r[M]); break;
        case 0x4: { uint32_t v = r[M]; write8(r[N] - 1, v); r[N] -= 1; break; }
        case 0x5: { uint32_t v = r[M]; write16(r[N] - 2, v); r[N] -= 2; break; }
        case 0x6: { uint32_t v = r[M]; write32(r[N] - 4, v); r[N] -= 4; break; }
        case 0x7: q = r[N] >> 31; m = r[M] >> 31; t = q ^ m; break;
        case 0x8: t = (r[N] & r[M]) == 0; break;
        case 0x9: r[N] &= r[M]; break;
        case 0xA: r[N] ^= r[M]; break;
        case 0xB: r[N] |= r[M]; break;
        case 0xC: { uint32_t x = r[N] ^ r[M];
                    t = !(x & 0xFF000000u) || !(x & 0xFF0000u) || !(x & 0xFF00u) || !(x & 0xFFu); break; }
        case 0xD: r[N] = r[M] << 16 | r[N] >> 16; break;
        case 0xE: macl = (r[N] & 0xFFFF) * (r[M] & 0xFFFF); break;
        case 0xF: macl = (uint32_t)((int32_t)(int16_t)r[N] * (int32_t)(int16_t)r[M]); break;
        default: raise("illegal instruction", pc);
        }
        break;
    case 0x3: {
        const uint32_t a = r[N], b = r[M];
        switch (op & 15) {
        case 0x0: t = a == b; break;
        case 0x2: t = a >= b; break;
        case 0x3: t = (int32_t)a >= (int32_t)b; break;
        case 0x4: {                                     // DIV1
            const uint32_t oldQ = q;
            q = a >> 31;
            uint32_t x = a << 1 | t, before = x, carry;
            if (oldQ == m) { x -= b; carry = x > before; }
            else { x += b; carry = x < before; }
            q = q ^ m ^ carry;
            t = q == m;
            r[N] = x;
            break;
        }
        case 0x5: { uint64_t p = (uint64_t)a * b; mach = (uint32_t)(p >> 32); macl = (uint32_t)p; break; }
        case 0x6: t = a > b; break;
        case 0x7: t = (int32_t)a > (int32_t)b; break;
        case 0x8: r[N] = a - b; break;
        case 0xA: { uint64_t x = (uint64_t)a - b - t; r[N] = (uint32_t)x; t = (x >> 32) != 0; break; }
        case 0xB: { uint32_t x = a - b; t = ((a ^ b) & (a ^ x)) >> 31; r[N] = x; break; }
        case 0xC: r[N] = a + b; break;
        case 0xD: { int64_t p = (int64_t)(int32_t)a * (int32_t)b;
                    mach = (uint32_t)((uint64_t)p >> 32); macl = (uint32_t)p; break; }
        case 0xE: { uint64_t x = (uint64_t)a + b + t; r[N] = (uint32_t)x; t = (uint32_t)(x >> 32); break; }
        case 0xF: { uint32_t x = a + b; t = (~(a ^ b) & (a ^ x)) >> 31; r[N] = x; break; }
        default: raise("illegal instruction", pc);
        }
        break;
    }
    case 0x4: group4(op); break;
    case 0x5: r[N] = read32(r[M] + D4 * 4); break;
    case 0x6:
        switch (op & 15) {
        case 0x0: r[N] = (uint32_t)(int32_t)(int8_t)read8(r[M]); break;
        case 0x1: r[N] = (uint32_t)(int32_t)(int16_t)read16(r[M]); break;
        case 0x2: r[N] = read32(r[M]); break;
        case 0x3: r[N] = r[M]; break;
        case 0x4: { uint32_t v = (uint32_t)(int32_t)(int8_t)read8(r[M]); r[M] += 1; r[N] = v; break; }
        case 0x5: { uint32_t v = (uint32_t)(int32_t)(int16_t)read16(r[M]); r[M] += 2; r[N] = v; break; }
        case 0x6: { uint32_t v = read32(r[M]); r[M] += 4; r[N] = v; break; }
        case 0x7: r[N] = ~r[M]; break;
        case 0x8: r[N] = (r[M] & 0xFFFF0000u) | (r[M] & 0xFF) << 8 | (r[M] >> 8 & 0xFF); break;
        case 0x9: r[N] = r[M] << 16 | r[M] >> 16; break;
        case 0xA: { uint64_t x = (uint64_t)0 - r[M] - t; r[N] = (uint32_t)x; t = (x >> 32) != 0; break; }
        case 0xB: r[N] = 0u - r[M]; break;
        case 0xC: r[N] = r[M] & 0xFF; break;
        case 0xD: r[N] = r[M] & 0xFFFF; break;
        case 0xE: r[N] = (uint32_t)(int32_t)(int8_t)r[M]; break;
        case 0xF: r[N] = (uint32_t)(int32_t)(int16_t)r[M]; break;
        }
        break;
    case 0x7: r[N] += (uint32_t)SIMM8; break;
    case 0x8: {
        const uint32_t target = pc + 4 + (uint32_t)(SIMM8 * 2);
        switch (N) {
        case 0x0: write8(r[M] + D4, r[0]); break;
        case 0x1: write16(r[M] + D4 * 2, r[0]); break;
        case 0x4: r[0] = (uint32_t)(int32_t)(int8_t)read8(r[M] + D4); break;
        case 0x5: r[0] = (uint32_t)(int32_t)(int16_t)read16(r[M] + D4 * 2); break;
        case 0x8: t = r[0] == (uint32_t)SIMM8; break;
        case 0x9: if (t) pc = target - 2; break;
        case 0xB: if (!t) pc = target - 2; break;
        case 0xD: if (t) branch(target); break;         // not taken: the slot simply runs next
        case 0xF: if (!t) branch(target); break;
        default: raise("illegal instruction", pc);
        }
        break;
    }
    case 0x9: r[N] = (uint32_t)(int32_t)(int16_t)read16(pc + 4 + IMM8 * 2); break;
    case 0xA: case 0xB: {
        int32_t d = (int32_t)(op & 0xFFF);
        if (d & 0x800) d -= 0x1000;
        const uint32_t target = pc + 4 + (uint32_t)(d * 2);
        if ((op >> 12) == 0xB) pr = pc + 4;
        branch(target);
        break;
    }
    case 0xC:
        switch (N) {
        case 0x0: write8(gbr + IMM8, r[0]); break;
        case 0x1: write16(gbr + IMM8 * 2, r[0]); break;
        case 0x2: write32(gbr + IMM8 * 4, r[0]); break;
        case 0x4: r[0] = (uint32_t)(int32_t)(int8_t)read8(gbr + IMM8); break;
        case 0x5: r[0] = (uint32_t)(int32_t)(int16_t)read16(gbr + IMM8 * 2); break;
        case 0x6: r[0] = read32(gbr + IMM8 * 4); break;
        case 0x7: r[0] = (pc & ~3u) + 4 + IMM8 * 4; break;
        case 0x8: t = (r[0] & IMM8) == 0; break;
        case 0x9: r[0] &= IMM8; break;
        case 0xA: r[0] ^= IMM8; break;
        case 0xB: r[0] |= IMM8; break;
        case 0xC: t = (read8(r[0] + gbr) & IMM8) == 0; break;
        case 0xD: write8(r[0] + gbr, read8(r[0] + gbr) & IMM8); break;
        case 0xE: write8(r[0] + gbr, read8(r[0] + gbr) ^ IMM8); break;
        case 0xF: write8(r[0] + gbr, read8(r[0] + gbr) | IMM8); break;
        default: raise("TRAPA", (op & 255) * 4u, 0x160);
        }
        break;
    case 0xD: r[N] = read32((pc & ~3u) + 4 + IMM8 * 4); break;
    case 0xE: r[N] = (uint32_t)SIMM8; break;
    case 0xF: fpu(op); break;
    }
}

void Sh4::group0(uint16_t op)
{
    switch (op & 15) {
    case 0x4: write8(r[0] + r[N], r[M]); return;
    case 0x5: write16(r[0] + r[N], r[M]); return;
    case 0x6: write32(r[0] + r[N], r[M]); return;
    case 0x7: macl = r[N] * r[M]; return;
    case 0xC: r[N] = (uint32_t)(int32_t)(int8_t)read8(r[0] + r[M]); return;
    case 0xD: r[N] = (uint32_t)(int32_t)(int16_t)read16(r[0] + r[M]); return;
    case 0xE: r[N] = read32(r[0] + r[M]); return;
    case 0xF: {                                         // MAC.L
        int32_t a = (int32_t)read32(r[N]); r[N] += 4;
        int32_t b = (int32_t)read32(r[M]); r[M] += 4;
        uint64_t sum = ((uint64_t)mach << 32 | macl) + (uint64_t)((int64_t)a * b);
        if (s) {
            int64_t v = (int64_t)sum;
            if (v > 0x00007FFFFFFFFFFFll) sum = 0x00007FFFFFFFFFFFull;
            if (v < -0x0000800000000000ll) sum = 0xFFFF800000000000ull;
        }
        mach = (uint32_t)(sum >> 32); macl = (uint32_t)sum;
        return;
    }
    }
    switch (op & 0xFF) {
    case 0x02: r[N] = sr(); return;
    case 0x12: r[N] = gbr; return;
    case 0x22: r[N] = vbr; return;
    case 0x32: r[N] = ssr; return;
    case 0x42: r[N] = spc; return;
    case 0x03: { uint32_t target = pc + 4 + r[N]; pr = pc + 4; branch(target); return; }
    case 0x23: branch(pc + 4 + r[N]); return;
    case 0xE3: return;                                  // ICBI
    case 0x38: return;                                  // LDTLB: no MMU
    case 0x83: bus_.prefetch(r[N]); return;
    case 0x93: case 0xA3: case 0xB3: return;            // cache block operations
    case 0xC3: write32(r[N], r[0]); return;             // MOVCA.L
    case 0x29: r[N] = t; return;
    case 0x0A: r[N] = mach; return;
    case 0x1A: r[N] = macl; return;
    case 0x2A: r[N] = pr; return;
    case 0x3A: r[N] = sgr; return;
    case 0x5A: r[N] = fpul; return;
    case 0x6A: r[N] = fpscr; return;
    case 0xFA: r[N] = dbr; return;
    }
    if ((op & 0x8F) == 0x82) { r[N] = rbank[M & 7]; return; }
    switch (op) {
    case 0x0008: t = 0; return;
    case 0x0018: t = 1; return;
    case 0x0028: mach = macl = 0; return;
    case 0x0048: s = 0; return;
    case 0x0058: s = 1; return;
    case 0x0009: return;
    case 0x0019: q = m = t = 0; return;
    case 0x000B: branch(pr); return;
    case 0x001B: sleeping = true; return;               // SLEEP
    case 0x002B: { uint32_t target = spc; setSr(ssr); branch(target); return; }
    }
    raise("illegal instruction", pc);
}

void Sh4::group4(uint16_t op)
{
    uint32_t &rn = r[N];
    switch (op & 15) {
    case 0xC: {                                         // SHAD
        int32_t b = (int32_t)r[M];
        if (b >= 0) rn <<= b & 31;
        else if (!(b & 31)) rn = (uint32_t)((int32_t)rn >> 31);
        else rn = (uint32_t)((int32_t)rn >> (32 - (b & 31)));
        return;
    }
    case 0xD: {                                         // SHLD
        int32_t b = (int32_t)r[M];
        if (b >= 0) rn <<= b & 31;
        else if (!(b & 31)) rn = 0;
        else rn >>= 32 - (b & 31);
        return;
    }
    case 0xF: {                                         // MAC.W
        int16_t a = (int16_t)read16(rn); rn += 2;
        int16_t b = (int16_t)read16(r[M]); r[M] += 2;
        int32_t p = (int32_t)a * b;
        if (s) {
            int64_t v = (int64_t)(int32_t)macl + p;
            if (v > INT32_MAX) { v = INT32_MAX; mach |= 1; }
            if (v < INT32_MIN) { v = INT32_MIN; mach |= 1; }
            macl = (uint32_t)v;
        } else {
            uint64_t sum = ((uint64_t)mach << 32 | macl) + (uint64_t)(int64_t)p;
            mach = (uint32_t)(sum >> 32); macl = (uint32_t)sum;
        }
        return;
    }
    }
    auto push = [&](uint32_t v) { write32(rn - 4, v); rn -= 4; };
    auto pop = [&]() { uint32_t v = read32(rn); rn += 4; return v; };
    switch (op & 0xFF) {
    case 0x00: case 0x20: t = rn >> 31; rn <<= 1; return;
    case 0x10: rn -= 1; t = rn == 0; return;
    case 0x01: t = rn & 1; rn >>= 1; return;
    case 0x11: t = (int32_t)rn >= 0; return;
    case 0x21: t = rn & 1; rn = (uint32_t)((int32_t)rn >> 1); return;
    case 0x04: t = rn >> 31; rn = rn << 1 | t; return;
    case 0x24: { uint32_t c = rn >> 31; rn = rn << 1 | t; t = c; return; }
    case 0x05: t = rn & 1; rn = rn >> 1 | t << 31; return;
    case 0x15: t = (int32_t)rn > 0; return;
    case 0x25: { uint32_t c = rn & 1; rn = rn >> 1 | t << 31; t = c; return; }
    case 0x02: push(mach); return;
    case 0x12: push(macl); return;
    case 0x22: push(pr); return;
    case 0x32: push(sgr); return;
    case 0x52: push(fpul); return;
    case 0x62: push(fpscr); return;
    case 0xF2: push(dbr); return;
    case 0x03: push(sr()); return;
    case 0x13: push(gbr); return;
    case 0x23: push(vbr); return;
    case 0x33: push(ssr); return;
    case 0x43: push(spc); return;
    case 0x06: mach = pop(); return;
    case 0x16: macl = pop(); return;
    case 0x26: pr = pop(); return;
    case 0x56: fpul = pop(); return;
    case 0x66: fpscr = pop() & 0x003FFFFFu; applyFpscr(); return;
    case 0xF6: dbr = pop(); return;
    case 0x07: { uint32_t v = pop(); setSr(v); return; }
    case 0x17: gbr = pop(); return;
    case 0x27: vbr = pop(); return;
    case 0x37: ssr = pop(); return;
    case 0x47: spc = pop(); return;
    case 0x08: rn <<= 2; return;
    case 0x18: rn <<= 8; return;
    case 0x28: rn <<= 16; return;
    case 0x09: rn >>= 2; return;
    case 0x19: rn >>= 8; return;
    case 0x29: rn >>= 16; return;
    case 0x0A: mach = rn; return;
    case 0x1A: macl = rn; return;
    case 0x2A: pr = rn; return;
    case 0x5A: fpul = rn; return;
    case 0x6A: fpscr = rn & 0x003FFFFFu; applyFpscr(); return;
    case 0xFA: dbr = rn; return;
    case 0x0B: { uint32_t target = rn; pr = pc + 4; branch(target); return; }
    case 0x1B: { uint8_t v = read8(rn); t = v == 0; write8(rn, v | 0x80u); return; }
    case 0x2B: branch(rn); return;
    case 0x0E: setSr(rn); return;
    case 0x1E: gbr = rn; return;
    case 0x2E: vbr = rn; return;
    case 0x3E: ssr = rn; return;
    case 0x4E: spc = rn; return;
    }
    switch (op & 0x8F) {
    case 0x83: push(rbank[M & 7]); return;
    case 0x87: rbank[M & 7] = pop(); return;
    case 0x8E: rbank[M & 7] = rn; return;
    }
    raise("illegal instruction", pc);
}

void Sh4::fpu(uint16_t op)
{
    const unsigned n = N, mm = M, bank = fpscr >> 21 & 1;
    const bool dbl = fpscr & 0x80000u;
    auto toInt = [](double v) -> uint32_t {             // FTRC saturates; NaN gives the negative limit
        if (std::isnan(v)) return 0x80000000u;
        if (v >= 2147483648.0) return 0x7FFFFFFFu;
        if (v <= -2147483649.0) return 0x80000000u;
        return (uint32_t)(int32_t)v;
    };
    switch (op & 15) {
    case 0x0: if (dbl) setDr(n, dr(n) + dr(mm)); else setFr(n, fr(n) + fr(mm)); return;
    case 0x1: if (dbl) setDr(n, dr(n) - dr(mm)); else setFr(n, fr(n) - fr(mm)); return;
    case 0x2: if (dbl) setDr(n, dr(n) * dr(mm)); else setFr(n, fr(n) * fr(mm)); return;
    case 0x3: if (dbl) setDr(n, dr(n) / dr(mm)); else setFr(n, fr(n) / fr(mm)); return;
    case 0x4: t = dbl ? dr(n) == dr(mm) : fr(n) == fr(mm); return;
    case 0x5: t = dbl ? dr(n) > dr(mm) : fr(n) > fr(mm); return;
    case 0x6: fload(n, r[0] + r[mm]); return;
    case 0x7: fstore(mm, r[0] + r[n]); return;
    case 0x8: fload(n, r[mm]); return;
    case 0x9: fload(n, r[mm]); r[mm] += fpscr & 0x100000u ? 8 : 4; return;
    case 0xA: fstore(mm, r[n]); return;
    case 0xB: { uint32_t size = fpscr & 0x100000u ? 8 : 4; fstore(mm, r[n] - size); r[n] -= size; return; }
    case 0xC:
        if (fpscr & 0x100000u) { uint32_t a = pairReg(mm, 0), b = pairReg(mm, 1); pairReg(n, 0) = a; pairReg(n, 1) = b; }
        else fp[bank][n] = fp[bank][mm];
        return;
    case 0xE: setFr(n, __builtin_fmaf(fr(0), fr(mm), fr(n))); return;
    case 0xD: break;
    default: raise("illegal FPU instruction", pc); return;
    }
    switch (mm) {
    case 0x0: fp[bank][n] = fpul; return;               // FSTS
    case 0x1: fpul = fp[bank][n]; return;               // FLDS
    case 0x2: if (dbl) setDr(n, (double)(int32_t)fpul); else setFr(n, (float)(int32_t)fpul); return;
    case 0x3: fpul = toInt(dbl ? dr(n) : (double)fr(n)); return;
    case 0x4: fp[bank][n] ^= 0x80000000u; return;        // FNEG and FABS act on FRn whatever PR says
    case 0x5: fp[bank][n] &= 0x7FFFFFFFu; return;
    case 0x6: if (dbl) setDr(n, std::sqrt(dr(n))); else setFr(n, std::sqrt(fr(n))); return;
    case 0x7: setFr(n, 1.0f / std::sqrt(fr(n))); return;    // FSRRA: the chip's is approximate
    case 0x8: setFr(n, 0.0f); return;
    case 0x9: setFr(n, 1.0f); return;
    case 0xA: { float f; std::memcpy(&f, &fpul, 4); setDr(n, f); return; }
    case 0xB: { float f = (float)dr(n); std::memcpy(&fpul, &f, 4); return; }
    case 0xE: fipr(n); return;
    case 0xF:
        if (op == 0xF3FD) { fpscr ^= 0x100000u; return; }
        if (op == 0xFBFD) { fpscr ^= 0x200000u; return; }
        if (!(n & 1)) {                                 // FSCA FPUL,DRn: the chip's is approximate
            double angle = (double)(fpul & 0xFFFF) * (6.283185307179586476925 / 65536.0);
            setFr(n, (float)std::sin(angle));
            setFr(n + 1, (float)std::cos(angle));
            return;
        }
        if ((n & 3) == 1) {                             // FTRV XMTRX,FVn
            const unsigned vn = n & 12;
            float v[4], out[4];
            for (int i = 0; i < 4; i++) v[i] = fr(vn + i);
            for (int i = 0; i < 4; i++) {
                out[i] = 0.0f;
                for (int j = 0; j < 4; j++) {
                    float x; std::memcpy(&x, &fp[bank ^ 1][i + 4 * j], 4);
                    out[i] += x * v[j];
                }
            }
            for (int i = 0; i < 4; i++) setFr(vn + i, out[i]);
            return;
        }
        break;
    }
    raise("illegal FPU instruction", pc);
}

} // namespace vemu
