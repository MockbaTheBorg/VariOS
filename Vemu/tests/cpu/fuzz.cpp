// Differential test: random SH-4 instruction sequences on the interpreter and on the translator, same state in,
// same state out (registers, FPU, flags, memory, pc, instruction count), also with small budgets.
// usage: fuzz [PROGRAMS] [SEED]
#include "sh4.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <random>
#include <string>
#include <vector>

using namespace vemu;

struct Plain : Bus {
    uint32_t ioRead(uint32_t, unsigned) override { return 0; }
    void ioWrite(uint32_t, uint32_t, unsigned) override {}
};

static std::mt19937 rng;
static unsigned rnd(unsigned n) { return rng() % n; }

// n: destination register 1-7; b: pointer register 8-14; m: any; i: any nibble/byte
static const char *const ALU[] = {
    "6nm3", "7nii", "Enii", "3nmC", "3nm8", "3nm0", "3nm2", "3nm3", "3nm6", "3nm7", "2nm8", "2nm9", "2nmA", "2nmB",
    "2nmD", "6nm7", "6nm8", "6nm9", "6nmA", "6nmB", "6nmC", "6nmD", "6nmE", "6nmF", "3nmA", "3nmE", "3nmB", "3nmF",
    "2nmE", "2nmF", "0nm7", "3nm5", "3nmD", "2nm7", "3nm4", "4n00", "4n01", "4n04", "4n05", "4n10", "4n11", "4n15",
    "4n20", "4n21", "4n24", "4n25", "4n08", "4n18", "4n28", "4n09", "4n19", "4n29", "4nmC", "4nmD", "0n29", "0008",
    "0018", "0048", "0058", "4n0A", "4n1A", "4n5A", "4n2A", "0n0A", "0n1A", "0n5A", "0n2A", "88ii", "C8ii", "C9ii",
    "CAii", "CBii", "C7ii", "9nii", "Dnii", "2nmC", "0028", "0019", "4nmF", "3nm4", "3nm4", "3nm4", "0n6A", "0n02", "0n12", "4n0E", "FnED"
};
static const char *const MEM[] = {
    "2bm0", "2bm1", "2bm2", "6nb0", "6nb1", "6nb2", "6nb4", "6nb5", "6nb6", "2bm4", "2bm5", "2bm6", "1bmi", "5nbi",
    "80bi", "81bi", "84bi", "85bi", "C0ii", "C1ii", "C2ii", "C4ii", "C5ii", "C6ii", "4b22", "4b26", "4b02", "4b12",
    "4b52", "4b06", "4b16", "4b56", "4b62", "0b93", "0bA3", "0nb4", "0nb5", "0nb6", "0nbC", "0nbD", "0nbE", "0bm4"
};
static const char *const FPU[] = {
    "Fnm0", "Fnm1", "Fnm2", "Fnm3", "Fnm4", "Fnm5", "FnmC", "FnmE", "Fn0D", "Fn1D", "Fn2D", "Fn3D", "Fn4D", "Fn5D",
    "Fn6D", "Fn8D", "Fn9D", "Fn7D", "FnED", "FnFD", "F3FD", "FBFD", "Fn2D", "Fn3D", "Fn3D", "Fn4D"
};
static const char *const FMEM[] = { "Fnb8", "Fnb9", "FbmA", "FbmB", "Fnb6", "Fbm7", "Fnb8", "FbmA", "Fnb9", "FbmB" };
static const char *const BR[] = { "890d", "8B0d", "8D0d", "8F0d", "A00d", "A00d" };      // forward only

static uint16_t make(const char *t)
{
    unsigned v = 0;
    for (int i = 0; i < 4; i++) {
        const char c = t[i];
        unsigned d;
        if (c == 'n') d = 1 + rnd(7);
        else if (c == 'b') d = 8 + rnd(7);
        else if (c == 'm') d = rnd(16);
        else if (c == 'i') d = rnd(16);
        else if (c == 'd') d = rnd(3);
        else d = (unsigned)(c <= '9' ? c - '0' : c - 'A' + 10);
        v = v << 4 | d;
    }
    return (uint16_t)v;
}

static float special()
{
    switch (rnd(12)) {
    case 0: return 0.0f;
    case 1: return -0.0f;
    case 2: return INFINITY;
    case 3: return NAN;
    case 4: return 1e-40f;
    case 5: return 3.0e9f;
    case 6: return -3.0e9f;
    case 7: return 2147483648.0f;
    case 8: return -2147483648.0f;
    default: return (float)((int)rnd(2001) - 1000) / (float)(1 + rnd(50));
    }
}

// NaNs are equal whatever their sign and payload: which operand's NaN survives depends on the host's instruction order
static bool same(uint32_t a, uint32_t b)
{
    auto nan = [](uint32_t v) { return (v & 0x7F800000u) == 0x7F800000u && (v & 0x7FFFFFu); };
    return a == b || (nan(a) && nan(b));
}

struct World {
    std::unique_ptr<uint8_t[]> mem = std::make_unique<uint8_t[]>(Bus::RAM_SIZE);
    Plain bus;
    std::unique_ptr<Sh4> cpu;
    World(bool jit) { bus.ram = mem.get(); cpu = std::make_unique<Sh4>(bus); cpu->enableJit(jit); }
};

int main(int argc, char **argv)
{
    const int programs = argc > 1 ? std::atoi(argv[1]) : 2000;
    rng.seed(argc > 2 ? (unsigned)std::atoi(argv[2]) : 1);
    World a(false), b(true);
    if (!b.cpu->jitEnabled()) { std::puts("no translator on this host"); return 0; }
    const uint32_t CODE = 0x8C100000, SCRATCH = 0x8C200000;
    int bad = 0;
    for (int p = 0; p < programs && bad < 5; p++) {
        // the program
        std::vector<uint16_t> code;
        const unsigned len = 4 + rnd(40);
        while (code.size() < len) {
            const unsigned k = rnd(100);
            if (k < 45) code.push_back(make(ALU[rnd(sizeof ALU / sizeof *ALU)]));
            else if (k < 65) code.push_back(make(MEM[rnd(sizeof MEM / sizeof *MEM)]));
            else if (k < 85) code.push_back(make(rnd(4) ? FPU[rnd(sizeof FPU / sizeof *FPU)] : FMEM[rnd(sizeof FMEM / sizeof *FMEM)]));
            else if (k < 88 && !rnd(4)) { code.push_back(0x406A | (uint16_t)((1 + rnd(7)) << 8)); }    // LDS Rn,FPSCR
            else {
                code.push_back(make(BR[rnd(sizeof BR / sizeof *BR)]));
                code.push_back(make(ALU[rnd(60)]));      // a plain slot
            }
        }
        code.resize(code.size() + 8, 0x0009);           // room for forward branches
        code.push_back(TRAP_OPCODE);
        uint32_t regs[16], fps[32], fpscr, gbr;
        for (int i = 0; i < 16; i++) regs[i] = i == 0 ? 0x10 * rnd(4) : i < 8 ? (rnd(3) ? rng() : rnd(40)) : SCRATCH + 0x8000 + i * 0x100;
        regs[15] = SCRATCH + 0xF000;
        for (int i = 0; i < 32; i++) { const float f = special(); std::memcpy(&fps[i], &f, 4); }
        static const uint32_t modes[] = { 0x00040001, 0x00000000, 0x00040000, 0x000C0000, 0x00140001, 0x00240001, 0x00100000 };
        fpscr = modes[rnd(sizeof modes / sizeof *modes)];
        gbr = SCRATCH + 0x4000;
        std::vector<uint8_t> data(0x10000);
        for (auto &x : data) x = (uint8_t)rng();
        const unsigned budget = rnd(3) ? 100000 : 1 + rnd(30);

        World *w[2] = { &a, &b };
        auto setup = [&](unsigned budget) {
          for (World *x : w) {
            std::memset(x->bus.ramPtr(CODE), 0, 0x1000);
            std::memcpy(x->bus.ramPtr(CODE), code.data(), code.size() * 2);
            std::memcpy(x->bus.ramPtr(SCRATCH), data.data(), data.size());
            Sh4 &c = *x->cpu;
            static_cast<Sh4State &>(c) = Sh4State();
            c.fault = nullptr;
            c.instructions = 1000;
            c.flushCode();
            for (int i = 0; i < 16; i++) c.r[i] = regs[i];
            std::memcpy(c.fp, fps, sizeof fps);
            c.fpscr = fpscr;
            c.gbr = gbr;
            c.pc = CODE;
            c.pr = 0x8C000100;
            c.srRest = 0x40000000u;
            c.run(budget);
          }
        };
        setup(budget);
        if (std::memcmp(a.bus.ramPtr(CODE), code.data(), code.size() * 2)) continue;    // self-modifying: not translated exactly
        const Sh4 &x = *a.cpu, &y = *b.cpu;
        const bool faulted = x.fault || y.fault;       // a faulting instruction leaves partial results: not compared
        std::string why;
        auto chk = [&](bool ok, const char *what) { if (!ok && why.empty()) why = what; };
        auto st = [&](bool ok, const char *what) { chk(ok || faulted, what); };
        for (int i = 0; i < 16 && !faulted; i++) { chk(x.r[i] == y.r[i], "r"); if (x.r[i] != y.r[i]) std::printf("  r%d %08X vs %08X\n", i, x.r[i], y.r[i]); }
        for (int i = 0; i < 8 && !faulted; i++) chk(x.rbank[i] == y.rbank[i], "rbank");
        for (int i = 0; i < 32 && !faulted; i++) { chk(same(x.fp[i / 16][i % 16], y.fp[i / 16][i % 16]), "fp"); if (!same(x.fp[i / 16][i % 16], y.fp[i / 16][i % 16])) std::printf("  fp%d %08X vs %08X\n", i, x.fp[i / 16][i % 16], y.fp[i / 16][i % 16]); }
        chk(x.pc == y.pc, "pc"); st(x.pr == y.pr, "pr"); st(x.t == y.t, "t"); st(x.s == y.s, "s");
        st(x.q == y.q, "q"); st(x.m == y.m, "m"); st(x.mach == y.mach, "mach"); st(x.macl == y.macl, "macl");
        st(same(x.fpul, y.fpul), "fpul"); st(x.fpscr == y.fpscr, "fpscr"); chk(x.instructions == y.instructions, "instructions");
        chk((x.fault != nullptr) == (y.fault != nullptr), "fault");
        for (uint32_t o = 0; o < 0x10000 && !faulted; o += 4) {
            uint32_t u, v;
            std::memcpy(&u, a.bus.ramPtr(SCRATCH + o), 4); std::memcpy(&v, b.bus.ramPtr(SCRATCH + o), 4);
            chk(same(u, v), "memory");
        }
        if (!why.empty()) {
            bad++;
            std::printf("program %d differs (%s), fpscr %08X, budget %u, instructions %llu vs %llu, pc %08X vs %08X\n", p, why.c_str(),
                        fpscr, budget, (unsigned long long)x.instructions, (unsigned long long)y.instructions, x.pc, y.pc);
            for (unsigned k = 1; k < 80; k++) {
                setup(k);
                bool diff = a.cpu->pc != b.cpu->pc || a.cpu->instructions != b.cpu->instructions || a.cpu->t != b.cpu->t;
                for (int i = 0; i < 16; i++) diff |= a.cpu->r[i] != b.cpu->r[i];
                for (int i = 0; i < 32; i++) diff |= !a.cpu->fault && !same(a.cpu->fp[i / 16][i % 16], b.cpu->fp[i / 16][i % 16]);
                if (diff) {
                    std::printf("  first difference with budget %u: pc %08X vs %08X, instructions %llu vs %llu\n", k, a.cpu->pc, b.cpu->pc,
                                (unsigned long long)a.cpu->instructions, (unsigned long long)b.cpu->instructions);
                    break;
                }
            }
            for (size_t i = 0; i < code.size(); i++) std::printf(" %04X", code[i]);
            std::printf("\n");
        }
    }
    std::printf("%s: %d programs\n", bad ? "FAIL" : "ok", programs);
    return bad != 0;
}
