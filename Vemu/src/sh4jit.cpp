// SH-4 to x86-64 translator, see sh4jit.h.
//
// A block is a run of guest instructions up to a branch (with its delay slot), the end of what is known to be safe,
// or 64 instructions. Block entry checks that the instruction budget covers the whole block (otherwise the
// interpreter steps, so the instruction count is exactly the interpreter's), then subtracts the block's length.
// Guest state lives in the Sh4 object, reached through rbx; r12 is the SDRAM base, r13 the code-page flags.
// Blocks are keyed by (pc, FPSCR.PR/SZ/FR): the translation of FPU instructions depends on those three bits.
#include "sh4jit.h"

#include <asmjit/x86.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <functional>
#include <unordered_map>
#include <vector>

namespace vemu {

namespace {

using namespace asmjit;
namespace X = asmjit::x86;

enum Reason : uint32_t { R_NORMAL = 0, R_LINK, R_INTERP, R_FAULT };

constexpr unsigned TABLE_BITS = 14, TABLE_SIZE = 1u << TABLE_BITS;
constexpr unsigned MAX_UNITS = 64;
constexpr unsigned PAGE_SHIFT = 10;
constexpr uint32_t RAM_P1 = 0x8C000000u;

struct Entry { uint32_t pc; uint32_t pad; void *code; };

struct Block {
    void *fn = nullptr;                     // null: cannot be translated, the interpreter runs it
};

// ---- helpers called from translated code -------------------------------------------------------------------------

inline void when(Sh4 *s, uint32_t ahead) { s->instructions = s->jitEnd_ - (uint64_t)s->jitRem_ - ahead; }

uint32_t hRead8(Sh4 *s, uint32_t a, uint32_t ahead) { when(s, ahead); return s->read8(a); }
uint32_t hRead16(Sh4 *s, uint32_t a, uint32_t ahead) { when(s, ahead); return s->read16(a); }
uint32_t hRead32(Sh4 *s, uint32_t a, uint32_t ahead) { when(s, ahead); return s->read32(a); }
void hWrite8(Sh4 *s, uint32_t a, uint32_t v, uint32_t ahead) { when(s, ahead); s->write8(a, v); }
void hWrite16(Sh4 *s, uint32_t a, uint32_t v, uint32_t ahead) { when(s, ahead); s->write16(a, v); }
void hWrite32(Sh4 *s, uint32_t a, uint32_t v, uint32_t ahead) { when(s, ahead); s->write32(a, v); }

void hApplyFpscr(Sh4 *s) { s->applyFpscr(); }
void hSetSr(Sh4 *s, uint32_t v) { s->setSr(v); }
void hFipr(Sh4 *s, uint32_t n) { s->fipr(n); }

uint64_t g_fallbacks[65536];
bool g_count = false;

// one instruction through the interpreter; true when it faulted
uint32_t hStep(Sh4 *s, uint32_t pc, uint32_t op, uint32_t ahead)
{
    when(s, ahead);
    if (g_count) g_fallbacks[op]++;
    s->pc = pc;
    s->execute((uint16_t)op);         // (still inside the block: inJit_ stays set, its budget is jitRem_)
    return s->fault != nullptr;
}

// ---- instruction classes ----------------------------------------------------------------------------------------

bool isDelayed(uint16_t op)
{
    const unsigned g = op >> 12;
    if (g == 0xA || g == 0xB) return true;
    if (op == 0x000B) return true;                                  // RTS
    switch (op & 0xF0FF) { case 0x0003: case 0x0023: case 0x400B: case 0x402B: return true; }
    return (op & 0xFF00) == 0x8D00 || (op & 0xFF00) == 0x8F00;      // BT/S BF/S
}
bool isCond(uint16_t op) { return (op & 0xFF00) == 0x8900 || (op & 0xFF00) == 0x8B00; }
bool isCondDelayed(uint16_t op) { return (op & 0xFF00) == 0x8D00 || (op & 0xFF00) == 0x8F00; }
// instructions the translator never includes: the interpreter handles them
// (PREF goes to the interpreter: the board may stop the CPU on it, see Board::IDLE_HINT)
bool isUnsupported(uint16_t op) { return op == TRAP_OPCODE || op == 0x002B || op == 0x001B || (op & 0xFF00) == 0xC300 || (op & 0xF0FF) == 0x0083; }
bool endsBlockAfter(uint16_t op) { return (op & 0xF0FF) == 0x406A || (op & 0xF0FF) == 0x4066; }   // LDS (.L) to FPSCR

// ---- the translator ---------------------------------------------------------------------------------------------

class Impl final : public Jit {
public:
    explicit Impl(Sh4 &cpu) : cpu_(cpu)
    {
        g_count = std::getenv("VEMU_JIT_STATS") != nullptr;
        table_.reset(new Entry[8 * TABLE_SIZE]);
        flags_.reset(new uint8_t[Bus::RAM_SIZE >> PAGE_SHIFT]());
        lo_.reset(new uint16_t[Bus::RAM_SIZE >> PAGE_SHIFT]());
        hi_.reset(new uint16_t[Bus::RAM_SIZE >> PAGE_SHIFT]());
        clearTable();
        auto off = [&](const void *p) { return (int32_t)((const char *)p - (const char *)&cpu_); };
        offR_ = off(&cpu_.r[0]); offFp_ = off(&cpu_.fp[0][0]);
        offPc_ = off(&cpu_.pc); offPr_ = off(&cpu_.pr); offT_ = off(&cpu_.t); offGbr_ = off(&cpu_.gbr);
        offMach_ = off(&cpu_.mach); offMacl_ = off(&cpu_.macl); offFpul_ = off(&cpu_.fpul);
        offFpscr_ = off(&cpu_.fpscr); offFault_ = off(&cpu_.fault); offRem_ = off(&cpu_.jitRem_);
        offSlot_ = off(&cpu_.jitSlot_);
        offQ_ = off(&cpu_.q); offM_ = off(&cpu_.m); offHost_ = off(&cpu_.hostMode_);
        offS_ = off(&cpu_.s); offSrRest_ = off(&cpu_.srRest); offTmp_ = off(&cpu_.jitTmp_);
        makeTrampoline();
    }
    ~Impl() override
    {
        if (g_count) {
            std::fprintf(stderr, "translated %u blocks in %.1f ms\n", translated_, translateSeconds_ * 1000);
        }
        if (g_count) {                                  // VEMU_JIT_STATS=1: what still runs through the interpreter
            std::vector<std::pair<uint64_t, unsigned>> v;
            for (unsigned i = 0; i < 65536; i++) if (g_fallbacks[i]) v.push_back({ g_fallbacks[i], i });
            std::sort(v.rbegin(), v.rend());
            for (size_t i = 0; i < v.size() && i < 25; i++) std::fprintf(stderr, "fallback %04X: %llu\n", v[i].second, (unsigned long long)v[i].first);
        }
        hardFlush(); if (enter_) runtime_.release(enter_); }

    bool ok() const { return enter_ != nullptr; }

    Sh4::Stop run(uint64_t end) override;
    void flush() override { if (running_) pending_ = true; else hardFlush(); }
    void written(uint32_t a) override
    {
        if (a >= 0xE0000000u) return;
        const uint32_t off = (a & 0x1FFFFFFFu) - Bus::RAM_BASE;
        if (off < Bus::RAM_SIZE && flags_[off >> PAGE_SHIFT]) {
            // a write elsewhere on the page than where the translated code and its literals are (a stack, a variable) changes nothing
            const unsigned page = off >> PAGE_SHIFT, at = off & ((1u << PAGE_SHIFT) - 1);
            if (at + 4 <= lo_[page] || at >= hi_[page]) return;
            static unsigned shown = 0; static const bool dbg = std::getenv("VEMU_JIT_FLUSHLOG") != nullptr;
            if (dbg && shown++ < 12) std::fprintf(stderr, "jit flush: write at %08X, pc %08X\n", a, cpu_.pc);
            softFlush();
        }
    }

private:
    Sh4 &cpu_;
    JitRuntime runtime_;
    using EnterFn = uint32_t (*)(Sh4 *, void *, uint8_t *, uint8_t *);
    EnterFn enter_ = nullptr;
    void *exit_ = nullptr;
    std::unique_ptr<Entry[]> table_;
    std::unique_ptr<uint8_t[]> flags_;
    std::unique_ptr<uint16_t[]> lo_, hi_;           // per flagged page: the byte range [lo, hi) that holds translated code or its literals
    void markRange(uint32_t at, uint32_t to)         // guest addresses [at, to)
    {
        for (uint32_t a = at; a < to && a < 0xE0000000u;) {
            const uint32_t off = (a & 0x1FFFFFFFu) - Bus::RAM_BASE;
            const uint32_t pageEnd = (a | ((1u << PAGE_SHIFT) - 1)) + 1, stop = to < pageEnd ? to : pageEnd;
            if (off < Bus::RAM_SIZE) {
                const unsigned page = off >> PAGE_SHIFT, from = off & ((1u << PAGE_SHIFT) - 1), upto = from + (stop - a);
                if (!flags_[page]) { flags_[page] = 1; lo_[page] = (uint16_t)from; hi_[page] = (uint16_t)upto; }
                else { lo_[page] = (uint16_t)std::min<unsigned>(lo_[page], from); hi_[page] = (uint16_t)std::max<unsigned>(hi_[page], upto); }
            }
            a = stop;
        }
    }
    std::unordered_map<uint64_t, Block *> blocks_;
    std::vector<void *> fns_;
    std::deque<uint64_t> slots_;
    std::vector<std::pair<uint64_t *, uint64_t>> slotStubs_;
    bool running_ = false, pending_ = false;
    double translateSeconds_ = 0;
    unsigned translated_ = 0;
    int32_t offR_, offFp_, offPc_, offPr_, offT_, offGbr_, offMach_, offMacl_, offFpul_, offFpscr_, offFault_,
        offRem_, offSlot_, offQ_, offM_, offHost_, offS_, offSrRest_, offTmp_;

    Entry *tableFor(unsigned mode) { return &table_[mode * TABLE_SIZE]; }
    static unsigned hash(uint32_t pc) { return ((pc >> 1) ^ (pc >> 15)) & (TABLE_SIZE - 1); }

    void clearTable()
    {
        for (unsigned i = 0; i < 8 * TABLE_SIZE; i++) table_[i] = Entry{ 1, 0, nullptr };
    }

    void softFlush()
    {
        // translated code may still be running: cut every link so that it leaves at its next branch
        clearTable();
        for (auto &s : slotStubs_) *s.first = s.second;
        pending_ = true;
    }

    void hardFlush()
    {
        clearTable();
        for (auto &b : blocks_) delete b.second;
        blocks_.clear();
        for (void *f : fns_) runtime_.release(f);
        fns_.clear();
        slots_.clear();
        slotStubs_.clear();
        std::memset(flags_.get(), 0, Bus::RAM_SIZE >> PAGE_SHIFT);       // lo_ and hi_ are set again when a page is flagged
        pending_ = false;
    }

    void makeTrampoline()
    {
        CodeHolder code;
        code.init(runtime_.environment(), runtime_.cpuFeatures());
        X::Assembler a(&code);
        Label exitL = a.newLabel();
        a.push(X::rbx); a.push(X::r12); a.push(X::r13); a.push(X::r14); a.push(X::r15); a.push(X::rbp);
        a.sub(X::rsp, 8);                               // calls from translated code need rsp 16-aligned
        a.mov(X::rbx, X::rdi);
        a.mov(X::r12, X::rdx);
        a.mov(X::r13, X::rcx);
        a.jmp(X::rsi);
        a.bind(exitL);
        a.add(X::rsp, 8);
        a.pop(X::rbp); a.pop(X::r15); a.pop(X::r14); a.pop(X::r13); a.pop(X::r12); a.pop(X::rbx);
        a.ret();
        void *fn = nullptr;
        if (runtime_.add(&fn, &code) != kErrorOk) return;
        enter_ = (EnterFn)fn;
        exit_ = (char *)fn + code.labelOffsetFromBase(exitL);
    }

    // the translated code for (pc, mode); null when the interpreter has to run it
    void *code(uint32_t pc, unsigned mode)
    {
        Entry &e = tableFor(mode)[hash(pc)];
        if (e.pc == pc) return e.code;
        const uint64_t key = (uint64_t)mode << 32 | pc;
        auto it = blocks_.find(key);
        Block *b;
        if (it != blocks_.end()) b = it->second;
        else {
            const auto t0 = g_count ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point();
            b = translate(pc, mode);
            blocks_[key] = b;
            if (g_count) {
                translateSeconds_ += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                translated_++;
            }
        }
        if (b->fn) tableFor(mode)[hash(pc)] = Entry{ pc, 0, b->fn };
        return b->fn;
    }

    Block *translate(uint32_t pc, unsigned mode);
};

struct Unit { uint32_t pc; uint16_t op, slot; bool hasSlot; };

class ErrorCatcher : public ErrorHandler {
public:
    bool failed = false;
    void handleError(Error, const char *, BaseEmitter *) override { failed = true; }
};

Block *Impl::translate(uint32_t startPc, unsigned startMode)
{
    Block *block = new Block();
    auto fetch = [&](uint32_t pc, uint16_t &op) {
        if ((pc & 1) || !Bus::isRam(pc)) return false;
        std::memcpy(&op, cpu_.bus_.ramPtr(pc), 2);
        return true;
    };

    // pass 1: the instructions of the block
    std::vector<Unit> units;
    unsigned N = 0;
    bool conditionalSlot = false;
    uint32_t pc = startPc;
    while (units.size() < MAX_UNITS) {
        uint16_t op;
        if (!fetch(pc, op) || isUnsupported(op)) break;
        Unit u{ pc, op, 0, false };
        if (isDelayed(op)) {
            uint16_t slot;
            if (!fetch(pc + 2, slot) || isDelayed(slot) || isCond(slot) || isUnsupported(slot)) break;
            u.slot = slot;
            u.hasSlot = true;
            units.push_back(u);
            N += 2;
            conditionalSlot = isCondDelayed(op);
            pc += 4;
            break;
        }
        units.push_back(u);
        N += 1;
        pc += 2;
        if (isCond(op) || endsBlockAfter(op)) break;
    }
    if (units.empty()) return block;
    const unsigned lastSize = units.back().hasSlot ? 2 : 1;
    const int64_t need = (int64_t)N - lastSize + 1 + (conditionalSlot ? 1 : 0);   // budget the whole block needs
    const uint32_t endPc = pc;                                                   // after the last unit

    CodeHolder code;
    code.init(runtime_.environment(), runtime_.cpuFeatures());
    ErrorCatcher errors;
    code.setErrorHandler(&errors);
    X::Assembler a(&code);

    unsigned mode = startMode;
    std::vector<std::function<void()>> cold;
    struct PendingSlot { uint64_t *slot; Label stub; uint32_t target; unsigned mode; };
    std::vector<PendingSlot> pendingSlots;
    std::vector<std::pair<unsigned, Label>> faultLabels;
    std::vector<uint32_t> literals;                 // addresses whose contents were folded into the code

    // ---- guest registers in host registers ----
    // Within a block, guest general registers live in six host registers (r8d-r11d, edi, ebp), loaded on first use and written
    // back when evicted, before every exit, before a call to the interpreter, and around the calls of the slow memory paths (they
    // clobber them). Only mov instructions are emitted for this, so the host flags are never disturbed.
    auto memR = [&](unsigned n) { return X::dword_ptr(X::rbx, offR_ + 4 * (int)n); };
    static const X::Gp HOST[6] = { X::r8d, X::r9d, X::r10d, X::r11d, X::edi, X::ebp };
    struct Slot { int g = -1; bool dirty = false; unsigned age = 0; };
    struct Cache { Slot s[6]; };
    Cache cache;
    unsigned clock = 0;
    auto get = [&](unsigned n, bool load, bool dirty) -> X::Gp {
        int at = -1;
        for (int i = 0; i < 6; i++) if (cache.s[i].g == (int)n) at = i;
        if (at < 0) {
            for (int i = 0; i < 6 && at < 0; i++) if (cache.s[i].g < 0) at = i;
            if (at < 0) {
                at = 0;
                for (int i = 1; i < 6; i++) if (cache.s[i].age < cache.s[at].age) at = i;
                if (cache.s[at].dirty) a.mov(memR((unsigned)cache.s[at].g), HOST[at]);
            }
            if (load) a.mov(HOST[at], memR(n));
            cache.s[at] = Slot{ (int)n, false, 0 };
        }
        if (dirty) cache.s[at].dirty = true;
        cache.s[at].age = ++clock;
        return HOST[at];
    };
    auto R = [&](unsigned n) { return get(n, true, false); };            // read
    auto W = [&](unsigned n) { return get(n, false, true); };            // whole register written
    auto RW = [&](unsigned n) { return get(n, true, true); };            // read and written
    auto spill = [&](const Cache &c) { for (int i = 0; i < 6; i++) if (c.s[i].g >= 0 && c.s[i].dirty) a.mov(memR((unsigned)c.s[i].g), HOST[i]); };
    auto reload = [&](const Cache &c) { for (int i = 0; i < 6; i++) if (c.s[i].g >= 0) a.mov(HOST[i], memR((unsigned)c.s[i].g)); };
    auto writeBack = [&] { spill(cache); };                               // before an exit: the state stays as it is
    auto forget = [&] { spill(cache); cache = Cache(); };                 // before a call that reads or changes guest registers
    auto F = [&](unsigned n) { return X::dword_ptr(X::rbx, offFp_ + (((mode >> 2) & 1) * 16 + (int)n) * 4); };
    auto M32 = [&](int32_t off) { return X::dword_ptr(X::rbx, off); };
    auto call = [&](const void *fn) { a.mov(X::rax, (uint64_t)fn); a.call(X::rax); };
    auto exitWith = [&](Reason r) { a.mov(X::eax, (uint32_t)r); a.mov(X::rcx, (uint64_t)exit_); a.jmp(X::rcx); };

    auto faultLabel = [&](unsigned ku) {
        for (auto &f : faultLabels) if (f.first == ku) return f.second;
        Label l = a.newLabel();
        faultLabels.push_back({ ku, l });
        return l;
    };

    // fixed exit: the next block through a slot that starts out pointing at a stub returning to the dispatcher
    auto staticExit = [&](uint32_t target, unsigned m) {
        slots_.push_back(0);
        uint64_t *slot = &slots_.back();
        Label stub = a.newLabel();
        pendingSlots.push_back({ slot, stub, target, m });
        a.mov(X::rax, (uint64_t)slot);
        a.jmp(X::qword_ptr(X::rax));
        cold.push_back([&, slot, stub, target] {
            a.bind(stub);
            a.mov(M32(offPc_), target);
            a.mov(X::rax, (uint64_t)slot);
            a.mov(X::qword_ptr(X::rbx, offSlot_), X::rax);
            exitWith(R_LINK);
        });
    };

    // computed exit (guest pc in r14d): the table of blocks, else back to the dispatcher
    auto dynamicExit = [&](unsigned m) {
        Label miss = a.newLabel();
        a.mov(X::eax, X::r14d);
        a.mov(X::ecx, X::eax); a.shr(X::ecx, 1);
        a.mov(X::edx, X::ecx); a.shr(X::edx, 14);
        a.xor_(X::ecx, X::edx);
        a.and_(X::ecx, TABLE_SIZE - 1);
        a.shl(X::ecx, 4);
        a.mov(X::rdx, (uint64_t)tableFor(m));
        a.cmp(X::dword_ptr(X::rdx, X::rcx), X::eax);
        a.jne(miss);
        a.jmp(X::qword_ptr(X::rdx, X::rcx, 0, 8));
        a.bind(miss);
        a.mov(M32(offPc_), X::eax);
        exitWith(R_NORMAL);
    };

    const unsigned total = N;

    // ---- memory ----
    // address in eax; result in eax (zero-extended)
    auto load = [&](unsigned size, unsigned ku) {
        Label slow = a.newLabel(), done = a.newLabel();
        a.mov(X::ecx, X::eax);
        a.sub(X::ecx, RAM_P1);
        a.cmp(X::ecx, Bus::RAM_SIZE);
        a.jae(slow);
        if (size > 1) { a.test(X::cl, (int)size - 1); a.jnz(slow); }
        if (size == 1) a.movzx(X::eax, X::byte_ptr(X::r12, X::rcx));
        else if (size == 2) a.movzx(X::eax, X::word_ptr(X::r12, X::rcx));
        else a.mov(X::eax, X::dword_ptr(X::r12, X::rcx));
        a.bind(done);
        const Label fl = faultLabel(ku);
        cold.push_back([&, slow, done, size, ku, fl, snap = cache] {
            a.bind(slow);
            spill(snap);
            a.mov(X::rdi, X::rbx);
            a.mov(X::esi, X::eax);
            a.mov(X::edx, total - ku);
            call(size == 1 ? (const void *)hRead8 : size == 2 ? (const void *)hRead16 : (const void *)hRead32);
            a.cmp(X::qword_ptr(X::rbx, offFault_), 0);
            a.jne(fl);
            reload(snap);
            a.jmp(done);
        });
    };
    // address in eax, value in edx
    auto store = [&](unsigned size, unsigned ku) {
        Label slow = a.newLabel(), done = a.newLabel();
        a.mov(X::ecx, X::eax);
        a.sub(X::ecx, RAM_P1);
        a.cmp(X::ecx, Bus::RAM_SIZE);
        a.jae(slow);
        if (size > 1) { a.test(X::cl, (int)size - 1); a.jnz(slow); }
        a.mov(X::esi, X::ecx);
        a.shr(X::esi, PAGE_SHIFT);
        a.cmp(X::byte_ptr(X::r13, X::rsi), 0);
        a.jne(slow);
        if (size == 1) a.mov(X::byte_ptr(X::r12, X::rcx), X::dl);
        else if (size == 2) a.mov(X::word_ptr(X::r12, X::rcx), X::dx);
        else a.mov(X::dword_ptr(X::r12, X::rcx), X::edx);
        a.bind(done);
        const Label fl = faultLabel(ku);
        cold.push_back([&, slow, done, size, ku, fl, snap = cache] {
            a.bind(slow);
            spill(snap);
            a.mov(X::rdi, X::rbx);
            a.mov(X::esi, X::eax);
            a.mov(X::ecx, total - ku);
            call(size == 1 ? (const void *)hWrite8 : size == 2 ? (const void *)hWrite16 : (const void *)hWrite32);
            a.cmp(X::qword_ptr(X::rbx, offFault_), 0);
            a.jne(fl);
            reload(snap);
            a.jmp(done);
        });
    };

    // one instruction through the interpreter
    auto fallback = [&](uint16_t op, uint32_t at, unsigned ku) {
        forget();
        a.mov(X::rdi, X::rbx);
        a.mov(X::esi, at);
        a.mov(X::edx, (uint32_t)op);
        a.mov(X::ecx, total - ku);
        call((const void *)hStep);
        a.test(X::eax, X::eax);
        a.jnz(faultLabel(ku));
    };

    auto setT = [&](X::Gp lowByte) {            // lowByte is al/cl: t = 0/1
        a.movzx(X::eax, lowByte);
        a.mov(M32(offT_), X::eax);
    };

    // FPSCR from eax (masked here); the host's rounding mode follows when RM or DN change (Sh4::applyFpscr)
    auto setFpscr = [&] {
        Label same = a.newLabel();
        forget();
        a.and_(X::eax, 0x003FFFFFu);
        a.mov(M32(offFpscr_), X::eax);
        a.and_(X::eax, 0x40003u);
        a.cmp(X::eax, M32(offHost_));
        a.je(same);
        a.mov(X::rdi, X::rbx);
        call((const void *)hApplyFpscr);
        a.bind(same);
    };

    auto signExt8 = [&] { a.movsx(X::eax, X::al); };
    auto signExt16 = [&] { a.movsx(X::eax, X::ax); };

    // ---- the FPU ----
    auto fpu = [&](uint16_t op) -> bool {
        const unsigned n = (op >> 8) & 15, m = (op >> 4) & 15;
        const bool pr = mode & 1, sz = mode & 2;
        switch (op & 15) {
        case 0: case 1: case 2: case 3: {
            if (pr) return false;
            a.movss(X::xmm0, F(n));
            switch (op & 15) {
            case 0: a.addss(X::xmm0, F(m)); break;
            case 1: a.subss(X::xmm0, F(m)); break;
            case 2: a.mulss(X::xmm0, F(m)); break;
            default: a.divss(X::xmm0, F(m)); break;
            }
            a.movss(F(n), X::xmm0);
            return true;
        }
        case 4:
            if (pr) return false;
            a.movss(X::xmm0, F(n));
            a.ucomiss(X::xmm0, F(m));
            a.sete(X::al);
            a.setnp(X::cl);
            a.and_(X::al, X::cl);
            setT(X::al);
            return true;
        case 5:
            if (pr) return false;
            a.movss(X::xmm0, F(n));
            a.ucomiss(X::xmm0, F(m));
            a.seta(X::al);
            setT(X::al);
            return true;
        case 0xC:
            if (sz) return false;
            a.mov(X::eax, F(m));
            a.mov(F(n), X::eax);
            return true;
        case 0xE:
            a.movss(X::xmm1, F(0));
            a.movss(X::xmm2, F(n));
            a.vfmadd231ss(X::xmm2, X::xmm1, F(m));
            a.movss(F(n), X::xmm2);
            return true;
        case 0xD:
            switch (m) {
            case 0: a.mov(X::eax, M32(offFpul_)); a.mov(F(n), X::eax); return true;            // FSTS
            case 1: a.mov(X::eax, F(n)); a.mov(M32(offFpul_), X::eax); return true;            // FLDS
            case 2:
                if (pr) return false;
                a.cvtsi2ss(X::xmm0, M32(offFpul_));
                a.movss(F(n), X::xmm0);
                return true;
            case 3: {                                   // FTRC: saturating, NaN gives the negative limit
                if (pr) return false;
                Label done = a.newLabel();
                a.movss(X::xmm0, F(n));
                a.cvttss2si(X::eax, X::xmm0);
                a.cmp(X::eax, 0x80000000u);
                a.jne(done);
                a.xorps(X::xmm1, X::xmm1);
                a.ucomiss(X::xmm0, X::xmm1);
                a.jbe(done);                            // not above zero (negative or NaN): keep 0x80000000
                a.mov(X::eax, 0x7FFFFFFFu);
                a.bind(done);
                a.mov(M32(offFpul_), X::eax);
                return true;
            }
            case 4: a.xor_(F(n), 0x80000000u); return true;
            case 5: a.and_(F(n), 0x7FFFFFFFu); return true;
            case 6:
                if (pr) return false;
                a.sqrtss(X::xmm0, F(n));
                a.movss(F(n), X::xmm0);
                return true;
            case 8: a.mov(F(n), 0u); return true;
            case 9: a.mov(F(n), 0x3F800000u); return true;
            case 0xF:
                if (op == 0xF3FD) { a.xor_(M32(offFpscr_), 0x100000u); mode ^= 2; return true; }
                if (op == 0xFBFD) { a.xor_(M32(offFpscr_), 0x200000u); mode ^= 4; return true; }
                return false;
            }
            return false;
        case 6: case 7: case 8: case 9: case 0xA: case 0xB: {
            if (sz) return false;
            // address in eax
            switch (op & 15) {
            case 6: a.mov(X::eax, R(0)); a.add(X::eax, R(m)); break;
            case 7: a.mov(X::eax, R(0)); a.add(X::eax, R(n)); break;
            case 8: case 9: a.mov(X::eax, R(m)); break;
            case 0xA: a.mov(X::eax, R(n)); break;
            case 0xB: a.mov(X::eax, R(n)); a.sub(X::eax, 4); break;
            }
            return true;                                // caller finishes the access
        }
        }
        return false;
    };

    // ---- one non-branch instruction; `at` is its address, ku the index of the unit it belongs to ----
    auto emit = [&](uint16_t op, uint32_t at, unsigned ku) {
        const unsigned n = (op >> 8) & 15, m = (op >> 4) & 15, d4 = op & 15, imm = op & 255;
        const int32_t simm = (int32_t)(int8_t)imm;
        auto fb = [&] { fallback(op, at, ku); };
        auto rmw = [&](auto fn) { a.mov(X::eax, R(n)); fn(); a.mov(W(n), X::eax); };
        switch (op >> 12) {
        case 0x0:
            switch (op & 15) {
            case 0x4: case 0x5: case 0x6: {
                a.mov(X::eax, R(0)); a.add(X::eax, R(n)); a.mov(X::edx, R(m));
                store((op & 15) == 4 ? 1 : (op & 15) == 5 ? 2 : 4, ku);
                return;
            }
            case 0x7: a.mov(X::eax, R(n)); a.imul(X::eax, R(m)); a.mov(M32(offMacl_), X::eax); return;
            case 0xC: case 0xD: case 0xE: {
                a.mov(X::eax, R(0)); a.add(X::eax, R(m));
                const unsigned sz = (op & 15) == 0xC ? 1 : (op & 15) == 0xD ? 2 : 4;
                load(sz, ku);
                if (sz == 1) signExt8(); else if (sz == 2) signExt16();
                a.mov(W(n), X::eax);
                return;
            }
            }
            switch (op & 0xFF) {
            case 0x29: a.mov(X::eax, M32(offT_)); a.mov(W(n), X::eax); return;
            case 0x0A: a.mov(X::eax, M32(offMach_)); a.mov(W(n), X::eax); return;
            case 0x1A: a.mov(X::eax, M32(offMacl_)); a.mov(W(n), X::eax); return;
            case 0x2A: a.mov(X::eax, M32(offPr_)); a.mov(W(n), X::eax); return;
            case 0x5A: a.mov(X::eax, M32(offFpul_)); a.mov(W(n), X::eax); return;
            case 0x6A: a.mov(X::eax, M32(offFpscr_)); a.mov(W(n), X::eax); return;
            case 0x12: a.mov(X::eax, M32(offGbr_)); a.mov(W(n), X::eax); return;               // STC GBR,Rn
            case 0x02:                                                                          // STC SR,Rn (Sh4::sr)
                a.mov(X::eax, M32(offSrRest_)); a.or_(X::eax, M32(offT_));
                a.mov(X::ecx, M32(offS_)); a.shl(X::ecx, 1); a.or_(X::eax, X::ecx);
                a.mov(X::ecx, M32(offQ_)); a.shl(X::ecx, 8); a.or_(X::eax, X::ecx);
                a.mov(X::ecx, M32(offM_)); a.shl(X::ecx, 9); a.or_(X::eax, X::ecx);
                a.mov(W(n), X::eax);
                return;
            case 0x93: case 0xA3: case 0xB3: return;                                            // OCBI OCBP OCBWB: no cache here
            }
            switch (op) {
            case 0x0008: a.mov(M32(offT_), 0u); return;
            case 0x0018: a.mov(M32(offT_), 1u); return;
            case 0x0009: return;
            case 0x0019: a.mov(M32(offQ_), 0u); a.mov(M32(offM_), 0u); a.mov(M32(offT_), 0u); return;     // DIV0U
            }
            fb();
            return;
        case 0x1:
            a.mov(X::eax, R(n)); a.add(X::eax, d4 * 4); a.mov(X::edx, R(m));
            store(4, ku);
            return;
        case 0x2:
            switch (d4) {
            case 0x0: case 0x1: case 0x2:
                a.mov(X::eax, R(n)); a.mov(X::edx, R(m));
                store(d4 == 0 ? 1 : d4 == 1 ? 2 : 4, ku);
                return;
            case 0x4: case 0x5: case 0x6: {
                const unsigned sz = d4 == 4 ? 1 : d4 == 5 ? 2 : 4;
                a.mov(X::eax, R(n)); a.sub(X::eax, sz); a.mov(X::edx, R(m));
                store(sz, ku);
                a.sub(RW(n), sz);
                return;
            }
            case 0x7:                                   // DIV0S
                a.mov(X::eax, R(n)); a.shr(X::eax, 31); a.mov(M32(offQ_), X::eax);
                a.mov(X::ecx, R(m)); a.shr(X::ecx, 31); a.mov(M32(offM_), X::ecx);
                a.xor_(X::eax, X::ecx); a.mov(M32(offT_), X::eax);
                return;
            case 0x8: a.mov(X::eax, R(n)); a.test(R(m), X::eax); a.sete(X::al); setT(X::al); return;
            case 0x9: a.mov(X::eax, R(m)); a.and_(RW(n), X::eax); return;
            case 0xA: a.mov(X::eax, R(m)); a.xor_(RW(n), X::eax); return;
            case 0xB: a.mov(X::eax, R(m)); a.or_(RW(n), X::eax); return;
            case 0xD:
                a.mov(X::eax, R(m)); a.shl(X::eax, 16); a.mov(X::ecx, R(n)); a.shr(X::ecx, 16); a.or_(X::eax, X::ecx);
                a.mov(W(n), X::eax);
                return;
            case 0xE:
                a.mov(X::eax, R(n)); a.movzx(X::eax, X::ax); a.mov(X::ecx, R(m)); a.movzx(X::ecx, X::cx);
                a.imul(X::eax, X::ecx); a.mov(M32(offMacl_), X::eax);
                return;
            case 0xF:
                a.mov(X::eax, R(n)); a.movsx(X::eax, X::ax); a.mov(X::ecx, R(m)); a.movsx(X::ecx, X::cx);
                a.imul(X::eax, X::ecx); a.mov(M32(offMacl_), X::eax);
                return;
            }
            fb();
            return;
        case 0x3:
            switch (d4) {
            case 0x0: a.mov(X::eax, R(n)); a.cmp(X::eax, R(m)); a.sete(X::al); setT(X::al); return;
            case 0x2: a.mov(X::eax, R(n)); a.cmp(X::eax, R(m)); a.setae(X::al); setT(X::al); return;
            case 0x3: a.mov(X::eax, R(n)); a.cmp(X::eax, R(m)); a.setge(X::al); setT(X::al); return;
            case 0x6: a.mov(X::eax, R(n)); a.cmp(X::eax, R(m)); a.seta(X::al); setT(X::al); return;
            case 0x7: a.mov(X::eax, R(n)); a.cmp(X::eax, R(m)); a.setg(X::al); setT(X::al); return;
            case 0x8: a.mov(X::eax, R(m)); a.sub(RW(n), X::eax); return;
            case 0xC: a.mov(X::eax, R(m)); a.add(RW(n), X::eax); return;
            case 0x4: {                                 // DIV1: one step of the non-restoring division, as Sh4::execute
                Label add = a.newLabel(), done = a.newLabel();
                const X::Gp rm = R(m);                  // fetched once: both paths below use it (no cache action inside them)
                a.mov(X::eax, R(n));
                a.mov(X::ecx, X::eax); a.shr(X::ecx, 31);           // the old top bit
                a.add(X::eax, X::eax); a.or_(X::eax, M32(offT_));   // shifted left, T in
                a.mov(X::edx, M32(offQ_));
                a.cmp(X::edx, M32(offM_));
                a.jne(add);
                a.sub(X::eax, rm); a.setb(X::dl); a.jmp(done);
                a.bind(add);
                a.add(X::eax, rm); a.setb(X::dl);
                a.bind(done);
                a.mov(W(n), X::eax);
                a.movzx(X::edx, X::dl);
                a.xor_(X::ecx, X::edx); a.xor_(X::ecx, M32(offM_));
                a.mov(M32(offQ_), X::ecx);
                a.cmp(X::ecx, M32(offM_)); a.sete(X::al); setT(X::al);
                return;
            }
            case 0x5: a.mov(X::eax, R(n)); a.mul(R(m)); a.mov(M32(offMacl_), X::eax); a.mov(M32(offMach_), X::edx); return;
            case 0xD: a.mov(X::eax, R(n)); a.imul(R(m)); a.mov(M32(offMacl_), X::eax); a.mov(M32(offMach_), X::edx); return;
            case 0xA:                                   // SUBC
                a.mov(X::eax, R(n)); a.sub(X::eax, R(m)); a.setb(X::cl); a.sub(X::eax, M32(offT_)); a.setb(X::dl);
                a.or_(X::cl, X::dl); a.mov(W(n), X::eax); a.movzx(X::ecx, X::cl); a.mov(M32(offT_), X::ecx);
                return;
            case 0xE:                                   // ADDC
                a.mov(X::eax, R(n)); a.add(X::eax, R(m)); a.setb(X::cl); a.add(X::eax, M32(offT_)); a.setb(X::dl);
                a.or_(X::cl, X::dl); a.mov(W(n), X::eax); a.movzx(X::ecx, X::cl); a.mov(M32(offT_), X::ecx);
                return;
            }
            fb();
            return;
        case 0x4:
            switch (op & 0xFF) {
            case 0x00: case 0x20:                       // SHLL SHAL
                a.mov(X::eax, R(n)); a.mov(X::ecx, X::eax); a.shr(X::ecx, 31); a.mov(M32(offT_), X::ecx);
                a.add(X::eax, X::eax); a.mov(W(n), X::eax);
                return;
            case 0x01: a.mov(X::eax, R(n)); a.mov(X::ecx, X::eax); a.and_(X::ecx, 1); a.mov(M32(offT_), X::ecx);
                a.shr(X::eax, 1); a.mov(W(n), X::eax); return;
            case 0x21: a.mov(X::eax, R(n)); a.mov(X::ecx, X::eax); a.and_(X::ecx, 1); a.mov(M32(offT_), X::ecx);
                a.sar(X::eax, 1); a.mov(W(n), X::eax); return;
            case 0x04: a.mov(X::eax, R(n)); a.rol(X::eax, 1); a.mov(W(n), X::eax); a.and_(X::eax, 1); a.mov(M32(offT_), X::eax); return;
            case 0x05: a.mov(X::eax, R(n)); a.ror(X::eax, 1); a.mov(W(n), X::eax); a.shr(X::eax, 31); a.mov(M32(offT_), X::eax); return;
            case 0x24:
                a.mov(X::eax, R(n)); a.mov(X::ecx, X::eax); a.shr(X::ecx, 31); a.mov(X::edx, M32(offT_));
                a.lea(X::eax, X::ptr(X::rdx, X::rax, 1, 0)); a.mov(W(n), X::eax); a.mov(M32(offT_), X::ecx);
                return;
            case 0x25:
                a.mov(X::eax, R(n)); a.mov(X::ecx, X::eax); a.and_(X::ecx, 1); a.shr(X::eax, 1);
                a.mov(X::edx, M32(offT_)); a.shl(X::edx, 31); a.or_(X::eax, X::edx); a.mov(W(n), X::eax);
                a.mov(M32(offT_), X::ecx);
                return;
            case 0x10: a.mov(X::eax, R(n)); a.sub(X::eax, 1); a.mov(W(n), X::eax); a.sete(X::cl); a.movzx(X::ecx, X::cl); a.mov(M32(offT_), X::ecx); return;
            case 0x11: a.mov(X::eax, R(n)); a.test(X::eax, X::eax); a.setns(X::al); setT(X::al); return;
            case 0x15: a.mov(X::eax, R(n)); a.test(X::eax, X::eax); a.setg(X::al); setT(X::al); return;
            case 0x08: a.shl(RW(n), 2); return;
            case 0x18: a.shl(RW(n), 8); return;
            case 0x28: a.shl(RW(n), 16); return;
            case 0x09: a.shr(RW(n), 2); return;
            case 0x19: a.shr(RW(n), 8); return;
            case 0x29: a.shr(RW(n), 16); return;
            case 0x0A: a.mov(X::eax, R(n)); a.mov(M32(offMach_), X::eax); return;
            case 0x1A: a.mov(X::eax, R(n)); a.mov(M32(offMacl_), X::eax); return;
            case 0x2A: a.mov(X::eax, R(n)); a.mov(M32(offPr_), X::eax); return;
            case 0x5A: a.mov(X::eax, R(n)); a.mov(M32(offFpul_), X::eax); return;
            case 0x6A: a.mov(X::eax, R(n)); setFpscr(); return;               // LDS Rm,FPSCR (ends the block)
            case 0x1E: a.mov(X::eax, R(n)); a.mov(M32(offGbr_), X::eax); return;                // LDC Rm,GBR
            case 0x0E: {                                                        // LDC Rm,SR (Sh4::setSr): a bank switch through the helper
                Label swap = a.newLabel(), done = a.newLabel();
                a.mov(X::eax, R(n));
                a.mov(X::ecx, X::eax); a.and_(X::ecx, 0x60000000u); a.cmp(X::ecx, 0x60000000u); a.sete(X::cl);
                a.mov(X::edx, M32(offSrRest_)); a.and_(X::edx, 0x60000000u); a.cmp(X::edx, 0x60000000u); a.sete(X::dl);
                a.cmp(X::cl, X::dl);
                a.jne(swap);
                a.mov(X::ecx, X::eax); a.and_(X::ecx, 0x700080F0u); a.mov(M32(offSrRest_), X::ecx);
                a.mov(X::ecx, X::eax); a.and_(X::ecx, 1); a.mov(M32(offT_), X::ecx);
                a.mov(X::ecx, X::eax); a.shr(X::ecx, 1); a.and_(X::ecx, 1); a.mov(M32(offS_), X::ecx);
                a.mov(X::ecx, X::eax); a.shr(X::ecx, 8); a.and_(X::ecx, 1); a.mov(M32(offQ_), X::ecx);
                a.shr(X::eax, 9); a.and_(X::eax, 1); a.mov(M32(offM_), X::eax);
                a.bind(done);
                cold.push_back([&, swap, done, snap = cache] {
                    a.bind(swap);
                    spill(snap);                                // r0-r7 change places with the other bank: written back, read again
                    a.mov(X::rdi, X::rbx);
                    a.mov(X::esi, X::eax);
                    call((const void *)hSetSr);
                    reload(snap);
                    a.jmp(done);
                });
                return;
            }
            case 0x66:                                                        // LDS.L @Rm+,FPSCR (ends the block)
                a.mov(X::eax, R(n));
                load(4, ku);
                a.add(RW(n), 4);
                setFpscr();
                return;
            case 0x22: case 0x02: case 0x12: case 0x52: case 0x62: {       // STS.L X,@-Rn
                const int32_t from = (op & 0xFF) == 0x22 ? offPr_ : (op & 0xFF) == 0x02 ? offMach_ : (op & 0xFF) == 0x12 ? offMacl_ : (op & 0xFF) == 0x62 ? offFpscr_ : offFpul_;
                a.mov(X::eax, R(n)); a.sub(X::eax, 4); a.mov(X::edx, M32(from));
                store(4, ku);
                a.sub(RW(n), 4);
                return;
            }
            case 0x26: case 0x06: case 0x16: case 0x56: {       // LDS.L @Rm+,X
                const int32_t to = (op & 0xFF) == 0x26 ? offPr_ : (op & 0xFF) == 0x06 ? offMach_ : (op & 0xFF) == 0x16 ? offMacl_ : offFpul_;
                a.mov(X::eax, R(n));
                load(4, ku);
                a.add(RW(n), 4);
                a.mov(M32(to), X::eax);
                return;
            }
            }
            if (d4 == 0xC || d4 == 0xD) {               // SHAD SHLD
                const bool arith = d4 == 0xC;
                Label neg = a.newLabel(), done = a.newLabel(), zero = a.newLabel();
                a.mov(X::ecx, R(m));
                a.mov(X::eax, R(n));
                a.test(X::ecx, X::ecx);
                a.js(neg);
                a.shl(X::eax, X::cl);                   // cl & 31 by hardware
                a.jmp(done);
                a.bind(neg);
                a.test(X::cl, 31);
                a.jz(zero);
                a.neg(X::ecx);                          // 32 - (b & 31) == (-b) & 31
                if (arith) a.sar(X::eax, X::cl); else a.shr(X::eax, X::cl);
                a.jmp(done);
                a.bind(zero);
                if (arith) a.sar(X::eax, 31); else a.xor_(X::eax, X::eax);
                a.bind(done);
                a.mov(W(n), X::eax);
                return;
            }
            fb();
            return;
        case 0x5:
            a.mov(X::eax, R(m)); a.add(X::eax, d4 * 4);
            load(4, ku);
            a.mov(W(n), X::eax);
            return;
        case 0x6:
            switch (d4) {
            case 0x0: case 0x1: case 0x2: {
                const unsigned sz = d4 == 0 ? 1 : d4 == 1 ? 2 : 4;
                a.mov(X::eax, R(m));
                load(sz, ku);
                if (sz == 1) signExt8(); else if (sz == 2) signExt16();
                a.mov(W(n), X::eax);
                return;
            }
            case 0x3: a.mov(X::eax, R(m)); a.mov(W(n), X::eax); return;
            case 0x4: case 0x5: case 0x6: {
                const unsigned sz = d4 == 4 ? 1 : d4 == 5 ? 2 : 4;
                a.mov(X::eax, R(m));
                load(sz, ku);
                if (sz == 1) signExt8(); else if (sz == 2) signExt16();
                a.add(RW(m), sz);
                a.mov(W(n), X::eax);
                return;
            }
            case 0x7: a.mov(X::eax, R(m)); a.not_(X::eax); a.mov(W(n), X::eax); return;
            case 0x8: {
                a.mov(X::eax, R(m)); a.mov(X::ecx, X::eax); a.and_(X::eax, 0xFFFF0000u); a.rol(X::cx, 8);
                a.movzx(X::ecx, X::cx); a.or_(X::eax, X::ecx); a.mov(W(n), X::eax);
                return;
            }
            case 0x9: a.mov(X::eax, R(m)); a.rol(X::eax, 16); a.mov(W(n), X::eax); return;
            case 0xA:                                   // NEGC
                a.xor_(X::eax, X::eax); a.sub(X::eax, R(m)); a.setb(X::cl); a.sub(X::eax, M32(offT_)); a.setb(X::dl);
                a.or_(X::cl, X::dl); a.mov(W(n), X::eax); a.movzx(X::ecx, X::cl); a.mov(M32(offT_), X::ecx);
                return;
            case 0xB: a.mov(X::eax, R(m)); a.neg(X::eax); a.mov(W(n), X::eax); return;
            case 0xC: a.mov(X::eax, R(m)); a.movzx(X::eax, X::al); a.mov(W(n), X::eax); return;
            case 0xD: a.mov(X::eax, R(m)); a.movzx(X::eax, X::ax); a.mov(W(n), X::eax); return;
            case 0xE: a.mov(X::eax, R(m)); a.movsx(X::eax, X::al); a.mov(W(n), X::eax); return;
            case 0xF: a.mov(X::eax, R(m)); a.movsx(X::eax, X::ax); a.mov(W(n), X::eax); return;
            }
            fb();
            return;
        case 0x7: a.add(RW(n), simm); return;
        case 0x8:
            switch (n) {
            case 0x0: case 0x1:
                a.mov(X::eax, R(m)); a.add(X::eax, n == 0 ? d4 : d4 * 2); a.mov(X::edx, R(0));
                store(n == 0 ? 1 : 2, ku);
                return;
            case 0x4: case 0x5:
                a.mov(X::eax, R(m)); a.add(X::eax, n == 4 ? d4 : d4 * 2);
                load(n == 4 ? 1 : 2, ku);
                if (n == 4) signExt8(); else signExt16();
                a.mov(W(0), X::eax);
                return;
            case 0x8: a.mov(X::eax, R(0)); a.cmp(X::eax, simm); a.sete(X::al); setT(X::al); return;
            }
            fb();
            return;
        case 0x9: {
            const uint32_t addr = at + 4 + imm * 2;
            if (!Bus::isRam(addr)) { fb(); return; }
            literals.push_back(addr);
            uint16_t v; std::memcpy(&v, cpu_.bus_.ramPtr(addr), 2);
            a.mov(W(n), (uint32_t)(int32_t)(int16_t)v);
            return;
        }
        case 0xC:
            switch (n) {
            case 0x0: case 0x1: case 0x2:
                a.mov(X::eax, M32(offGbr_)); a.add(X::eax, n == 0 ? imm : n == 1 ? imm * 2 : imm * 4); a.mov(X::edx, R(0));
                store(n == 0 ? 1 : n == 1 ? 2 : 4, ku);
                return;
            case 0x4: case 0x5: case 0x6: {
                const unsigned sz = n == 4 ? 1 : n == 5 ? 2 : 4;
                a.mov(X::eax, M32(offGbr_)); a.add(X::eax, imm * sz);
                load(sz, ku);
                if (sz == 1) signExt8(); else if (sz == 2) signExt16();
                a.mov(W(0), X::eax);
                return;
            }
            case 0x7: a.mov(W(0), (at & ~3u) + 4 + imm * 4); return;
            case 0x8: a.mov(X::eax, R(0)); a.test(X::eax, imm); a.sete(X::al); setT(X::al); return;
            case 0x9: a.and_(RW(0), imm); return;
            case 0xA: a.xor_(RW(0), imm); return;
            case 0xB: a.or_(RW(0), imm); return;
            }
            fb();
            return;
        case 0xD: {
            const uint32_t addr = (at & ~3u) + 4 + imm * 4;
            if (!Bus::isRam(addr)) { fb(); return; }
            literals.push_back(addr);
            uint32_t v; std::memcpy(&v, cpu_.bus_.ramPtr(addr), 4);
            a.mov(W(n), v);
            return;
        }
        case 0xE: a.mov(W(n), (uint32_t)simm); return;
        case 0xF: {
            const unsigned fop = op & 15;
            const bool memory = fop >= 6 && fop <= 0xB;
            // FPSCR.SZ = 1: FMOV moves register pairs (Sh4::pairReg: odd numbers name the other bank), two 32-bit accesses
            auto P = [&](unsigned r, unsigned w) { return X::dword_ptr(X::rbx, offFp_ + (int)((((mode >> 2) & 1) ^ (r & 1)) * 16 + (r & 14) + w) * 4); };
            if ((mode & 2) && fop == 0xC) {
                a.mov(X::eax, P(m, 0)); a.mov(X::ecx, P(m, 1)); a.mov(P(n, 0), X::eax); a.mov(P(n, 1), X::ecx);
                return;
            }
            if ((mode & 2) && memory) {
                switch (fop) {
                case 6: a.mov(X::eax, R(0)); a.add(X::eax, R(m)); break;
                case 7: a.mov(X::eax, R(0)); a.add(X::eax, R(n)); break;
                case 8: case 9: a.mov(X::eax, R(m)); break;
                case 0xA: a.mov(X::eax, R(n)); break;
                case 0xB: a.mov(X::eax, R(n)); a.sub(X::eax, 8); break;
                }
                a.mov(M32(offTmp_), X::eax);
                if (fop == 6 || fop == 8 || fop == 9) {
                    load(4, ku); a.mov(P(n, 0), X::eax);
                    a.mov(X::eax, M32(offTmp_)); a.add(X::eax, 4);
                    load(4, ku); a.mov(P(n, 1), X::eax);
                    if (fop == 9) a.add(RW(m), 8);
                } else {
                    a.mov(X::edx, P(m, 0)); store(4, ku);
                    a.mov(X::eax, M32(offTmp_)); a.add(X::eax, 4);
                    a.mov(X::edx, P(m, 1)); store(4, ku);
                    if (fop == 0xB) a.sub(RW(n), 8);
                }
                return;
            }
            if ((op & 0xFF) == 0xED) {                  // FIPR FVm,FVn: Sh4::fipr itself (NaN payloads as the interpreter's)
                spill(cache);
                a.mov(X::rdi, X::rbx);
                a.mov(X::esi, n);
                call((const void *)hFipr);
                reload(cache);
                return;
            }
            if (!fpu(op)) { fb(); return; }
            if (!memory) return;
            // the access, with the address in eax
            switch (fop) {
            case 6: case 8: load(4, ku); a.mov(F(n), X::eax); break;
            case 9: load(4, ku); a.add(RW(m), 4); a.mov(F(n), X::eax); break;
            case 7: case 0xA: a.mov(X::edx, F(m)); store(4, ku); break;
            case 0xB: a.mov(X::edx, F(m)); store(4, ku); a.sub(RW(n), 4); break;
            }
            return;
        }
        }
        fb();
    };

    // ---- block entry ----
    Label budget = a.newLabel();
    a.cmp(X::qword_ptr(X::rbx, offRem_), (int32_t)need);
    a.jl(budget);
    a.sub(X::qword_ptr(X::rbx, offRem_), (int32_t)N);
    cold.push_back([&] {
        a.bind(budget);
        a.mov(M32(offPc_), startPc);
        exitWith(R_INTERP);
    });

    // ---- body ----
    unsigned ku = 0;
    bool ended = false;
    for (size_t i = 0; i < units.size(); i++) {
        const Unit &u = units[i];
        const uint16_t op = u.op;
        const unsigned n = (op >> 8) & 15;
        if (!u.hasSlot && !isCond(op)) {
            emit(op, u.pc, ku);
            ku += 1;
            if (endsBlockAfter(op)) { writeBack(); a.mov(M32(offPc_), u.pc + 2); exitWith(R_NORMAL); ended = true; }
            continue;
        }
        if (isCond(op)) {                               // BT BF: no delay slot
            const uint32_t target = u.pc + 4 + (uint32_t)((int32_t)(int8_t)(op & 255) * 2);
            Label taken = a.newLabel();
            writeBack();
            a.cmp(M32(offT_), 0);
            if ((op & 0xFF00) == 0x8900) a.jne(taken); else a.je(taken);
            staticExit(u.pc + 2, mode);
            a.bind(taken);
            staticExit(target, mode);
            ended = true;
            ku += 1;
            continue;
        }
        // delayed branch: the target and the condition are fixed before the slot runs
        const unsigned bu = ku;
        enum { STATIC, DYNAMIC } kind = DYNAMIC;
        uint32_t target = 0;
        bool conditional = false, branchIfSet = false;
        auto setDynamic = [&](auto emitTarget) { emitTarget(); a.mov(X::r14d, X::eax); kind = DYNAMIC; };
        const unsigned g = op >> 12;
        if (g == 0xA || g == 0xB) {
            int32_t dd = (int32_t)(op & 0xFFF);
            if (dd & 0x800) dd -= 0x1000;
            target = u.pc + 4 + (uint32_t)(dd * 2);
            kind = STATIC;
            if (g == 0xB) a.mov(M32(offPr_), u.pc + 4);
        } else if (op == 0x000B) {
            setDynamic([&] { a.mov(X::eax, M32(offPr_)); });
        } else if ((op & 0xF0FF) == 0x400B) {           // JSR
            setDynamic([&] { a.mov(X::eax, R(n)); });
            a.mov(M32(offPr_), u.pc + 4);
        } else if ((op & 0xF0FF) == 0x402B) {           // JMP
            setDynamic([&] { a.mov(X::eax, R(n)); });
        } else if ((op & 0xF0FF) == 0x0003 || (op & 0xF0FF) == 0x0023) {   // BSRF BRAF
            setDynamic([&] { a.mov(X::eax, R(n)); a.add(X::eax, u.pc + 4); });
            if ((op & 0xF0FF) == 0x0003) a.mov(M32(offPr_), u.pc + 4);
        } else {                                        // BT/S BF/S
            target = u.pc + 4 + (uint32_t)((int32_t)(int8_t)(op & 255) * 2);
            kind = STATIC;
            conditional = true;
            branchIfSet = (op & 0xFF00) == 0x8D00;
            a.mov(X::r15d, M32(offT_));
        }
        emit(u.slot, u.pc + 2, bu);
        ku += 2;
        writeBack();
        if (conditional) {
            Label taken = a.newLabel();
            a.test(X::r15d, X::r15d);
            if (branchIfSet) a.jnz(taken); else a.jz(taken);
            staticExit(u.pc + 4, mode);
            a.bind(taken);
            staticExit(target, mode);
        } else if (kind == STATIC) {
            staticExit(target, mode);
        } else {
            dynamicExit(mode);
        }
        ended = true;
    }
    if (!ended) { writeBack(); staticExit(endPc, mode); }

    // ---- cold code ----
    for (size_t i = 0; i < cold.size(); i++) cold[i]();
    for (auto &f : faultLabels) {
        a.bind(f.second);
        // the unit that faulted did not complete: pc of the unit, instructions after the units before it
        const Unit *which = nullptr;
        unsigned at = 0;
        for (const Unit &u : units) {
            if (at == f.first) { which = &u; break; }
            at += u.hasSlot ? 2 : 1;
        }
        a.mov(M32(offPc_), which ? which->pc : startPc);
        a.add(X::qword_ptr(X::rbx, offRem_), (int32_t)(total - f.first));
        exitWith(R_FAULT);
    }

    if (errors.failed) return block;
    void *fn = nullptr;
    if (runtime_.add(&fn, &code) != kErrorOk) return block;
    block->fn = fn;
    fns_.push_back(fn);
    for (auto &p : pendingSlots) {
        uint64_t stubAddr = (uint64_t)((char *)fn + code.labelOffsetFromBase(p.stub));
        slotStubs_.push_back({ p.slot, stubAddr });
        *p.slot = stubAddr;
        Entry &e = tableFor(p.mode)[hash(p.target)];
        if (e.pc == p.target && e.code) *p.slot = (uint64_t)e.code;
    }
    for (uint32_t addr : literals) markRange(addr, addr + 4);
    // the bytes these instructions are on: a write to them flushes the translated code
    markRange(startPc, endPc + 2);
    return block;
}

Sh4::Stop Impl::run(uint64_t end)
{
    Sh4 &s = cpu_;
    uint8_t *ram = s.bus_.ram;
    s.jitEnd_ = end;
    running_ = true;
    Sh4::Stop stop = Sh4::BUDGET;
    while (s.instructions < end) {
        if (pending_) hardFlush();
        const uint32_t pc = s.pc;
        if ((pc & 1) || !Bus::isRam(pc)) { if (s.step(stop)) break; continue; }
        uint16_t op; std::memcpy(&op, s.bus_.ramPtr(pc), 2);
        if (op == TRAP_OPCODE) { stop = Sh4::TRAP; break; }
        const unsigned mode = s.fpscr >> 19 & 7;
        void *fn = code(pc, mode);
        if (!fn) { if (s.step(stop)) break; continue; }
        s.jitRem_ = (int64_t)(end - s.instructions);
        s.inJit_ = true;
        const uint32_t reason = enter_(&s, fn, ram, flags_.get());
        s.inJit_ = false;
        s.instructions = end - (uint64_t)s.jitRem_;
        switch (reason) {
        case R_FAULT: stop = Sh4::FAULT; goto out;
        case R_LINK: {
            void *t = (s.pc & 1) || !Bus::isRam(s.pc) || pending_ ? nullptr : code(s.pc, s.fpscr >> 19 & 7);
            if (t && !pending_) *(uint64_t *)s.jitSlot_ = (uint64_t)t;
            break;
        }
        case R_INTERP: if (s.step(stop)) goto out; break;
        default: break;
        }
    }
out:
    running_ = false;
    return stop;
}

} // namespace

std::unique_ptr<Jit> Jit::create(Sh4 &cpu)
{
    if (!CpuInfo::host().features().x86().hasFMA()) return nullptr;
    auto impl = std::make_unique<Impl>(cpu);
    if (!impl->ok()) return nullptr;
    return impl;
}

} // namespace vemu
