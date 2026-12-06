/* Runtime for the encoder port on x86-64 (port64.c). The code keeps pointers and code addresses in 32-bit ints, as
 * the original did: everything it touches lives below 2 GB here. The DLL's data image, the heap and the stack the
 * encoder runs on are MAP_32BIT memory; our functions are reached through thunks in low memory. FP: x87 at 53-bit
 * precision (built with -mfpmath=387), the transcendental functions as x87 instructions, as the MSVC runtime did.
 * One encode at a time. */
#define _GNU_SOURCE
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
#include "vpenc.h"

char *vp_dll;
extern const unsigned vp_img_lo, vp_img_hi, vp_img_end, vp_img_nrel, vp_img_rel[][2];
extern const unsigned char vp_img_raw[];
struct port_fn { unsigned rva; void *fn; const char *name; };
extern struct port_fn port_tab[];

/* ---- math as the x87 does it */
double sqrt(double x) { long double r; __asm__("fsqrt" : "=t"(r) : "0"((long double)x)); return (double)r; }
double atan2(double y, double x) { long double r; __asm__("fpatan" : "=t"(r) : "0"((long double)x), "u"((long double)y) : "st(1)"); return (double)r; }
double __FYL2X__(double x, double y)
{
    long double r;
    if (y == 0.6931471805599453094) __asm__("fldln2; fldl %1; fyl2x" : "=t"(r) : "m"(x));
    else __asm__("fldl %2; fldl %1; fyl2x" : "=t"(r) : "m"(x), "m"(y));
    return (double)r;
}
void *memset32(void *d, unsigned v, size_t n) { unsigned *p = d; while (n--) *p++ = v; return d; }

/* ---- low memory */
static char *low_base, *low_cur, *low_end;
static size_t low_size;
size_t vpenc_used;                                              /* the last run's memory, for tests */
static void *low(size_t n)
{
    n = (n + 15) & ~(size_t)15;
    if ((size_t)(low_end - low_cur) < n) return 0;
    void *r = low_cur; low_cur += n;
    return r;                                                  /* fresh pages are zero; nothing is reused in a run */
}

/* ---- thunks: movabs rax, fn; jmp rax */
static unsigned char *thunks; static int nthunks;
static void *thunk_fn[600]; static unsigned char *thunk_at[600];
#define LOWFN(f) vp_lowfn((void *)(f))
void *vp_lowfn(void *f)
{
    for (int i = 0; i < nthunks; i++) if (thunk_fn[i] == f) return thunk_at[i];
    return 0;
}
static int make_thunks(void *const *extra, int nextra)
{
    int n = 0; while (port_tab[n].fn) n++;
    if (n + nextra > 600) return -1;
    size_t size = (size_t)(n + nextra) * 16;
    thunks = mmap(0, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_32BIT, -1, 0);
    if (thunks == MAP_FAILED) return -1;
    nthunks = 0;
    for (int i = 0; i < n + nextra; i++) {
        void *f = i < n ? port_tab[i].fn : extra[i - n];
        unsigned char *t = thunks + 16 * i;
        t[0] = 0x48; t[1] = 0xB8; memcpy(t + 2, &f, 8); t[10] = 0xFF; t[11] = 0xE0;
        thunk_fn[nthunks] = f; thunk_at[nthunks++] = t;
    }
    if (mprotect(thunks, size, PROT_READ | PROT_EXEC)) return -1;
    return 0;
}

/* ---- running on a low stack: rdi = top, rsi = fn, rdx = arg */
void vp_on_stack(void *top, void (*fn)(void *), void *arg);
__asm__(".text\n.globl vp_on_stack\n.type vp_on_stack,@function\nvp_on_stack:\n"
        "\tpush %rbp\n\tmov %rsp, %rbp\n\tmov %rdi, %rsp\n\tmov %rdx, %rdi\n\tcall *%rsi\n\tmov %rbp, %rsp\n\tpop %rbp\n\tret\n");

/* ---- the encoder's API (as the port declares it, all ints) */
int ENCInitEncode(), ENCStartEncode(), ENCEndEncode(), ENCCanEncode(), ENCGetEvent(), ENCGetStatus(), ENCSetParam(),
    ENCGetChunkInfo(), ENCSetChunkInfo(), ENCGetMaxSize(), ENCSetMemAllocator(), ENCSetChunkAllocator(),
    ENCSetProgressor(), ENCModifyPhraseLoop(), ENCCreateHeaderChunk(), ENCCreateCpu1Chunk(), ENCCreateCpu3Chunk();

static int cb_alloc(unsigned n) { return (int)(uintptr_t)low(n ? n : 1); }
static int cb_calloc(unsigned a, unsigned b) { return (int)(uintptr_t)low(a * b ? a * b : 1); }
static void cb_free(int p) { (void)p; }
static int cb_chunk_alloc(int id, int x, unsigned n) { (void)id; (void)x; return (int)(uintptr_t)low(n ? n : 1); }
static int cb_chunk_realloc(int id, int x, unsigned n) { (void)id; (void)x; return (int)(uintptr_t)low(n ? n : 1); }
static void cb_chunk_free(int id) { (void)id; }
static struct vpenc_job *cur;
static void cb_progress(int v) { if (cur->progress) cur->progress(v, cur->user); }

static void run(void *arg)
{
    struct vpenc_job *j = arg;
    unsigned short cw = 0x027f, old;                           /* 53-bit precision, as Windows runs it */
    __asm__ volatile("fnstcw %0" : "=m"(old));
    __asm__ volatile("fldcw %0" : : "m"(cw));
    unsigned total = j->frames * j->channels;
    j->status = -1;
    ENCSetMemAllocator(LOWFN(cb_alloc), LOWFN(cb_calloc), LOWFN(cb_free));
    ENCSetChunkAllocator(LOWFN(cb_chunk_alloc), LOWFN(cb_chunk_realloc), LOWFN(cb_chunk_free));
    ENCSetProgressor(LOWFN(cb_progress));
    if (!ENCCanEncode(total)) { j->status = -2; goto out; }
    ENCInitEncode();
    int ls = j->loop_start, le = j->loop_end;
    ENCSetParam(0, 0); ENCSetParam(1, j->type); ENCSetParam(3, j->channels - 1); ENCSetParam(4, 44100);
    ENCSetParam(5, j->frames); ENCSetParam(6, 44000); ENCSetParam(7, j->key); ENCSetParam(8, 0);
    ENCSetParam(9, 4); ENCSetParam(10, 4); ENCSetParam(12, ls); ENCSetParam(13, le); ENCSetParam(14, 0);
    ENCSetParam(19, 0); ENCSetParam(20, 0); ENCSetParam(21, 480); ENCSetParam(22, j->tempo);
    ENCSetParam(24, ls); ENCSetParam(25, le - 1); ENCSetParam(26, le - 1); ENCSetParam(27, ls);
    ENCSetParam(28, 0); ENCSetParam(29, 0); ENCSetParam(30, 1); ENCSetParam(31, 1); ENCSetParam(32, 0);
    ENCModifyPhraseLoop(ls, le, 1);
    ENCSetChunkInfo(13, 0, 0);
    unsigned bytes = total * 2, max = ENCGetMaxSize(total, j->channels);
    char *buf = low(max > bytes ? max : bytes);
    if (!buf) { j->status = -3; goto out; }
    memcpy(buf, j->pcm, bytes);
    ENCSetChunkInfo(8, (int)(uintptr_t)buf, bytes);
    int *ev = (int *)(uintptr_t)(unsigned)ENCGetEvent(63);
    if (!ev) { j->status = -4; goto out; }
    j->events = ev;
    ENCStartEncode(j->type == 0 ? 3 : j->type);
    j->status = ENCGetStatus();
    ENCCreateCpu1Chunk(); ENCCreateCpu3Chunk(); ENCCreateHeaderChunk();
    unsigned *ci = (unsigned *)(uintptr_t)(unsigned)ENCGetChunkInfo();
    for (int i = 0; i < 9; i++) { j->chunk[i] = (const void *)(uintptr_t)ci[2 * i]; j->chunk_size[i] = ci[2 * i + 1]; }
    ENCEndEncode();
out:
    __asm__ volatile("fldcw %0" : : "m"(old));
}

int vpenc_run(struct vpenc_job *j)
{
    static void *const extra[] = { (void *)cb_alloc, (void *)cb_calloc, (void *)cb_free, (void *)cb_chunk_alloc,
                                   (void *)cb_chunk_realloc, (void *)cb_chunk_free, (void *)cb_progress };
    if (!thunks && make_thunks(extra, sizeof extra / sizeof *extra)) return -10;
    vpenc_release();
    unsigned bytes = j->frames * j->channels * 2;
    low_size = (size_t)bytes * 4 + (64u << 20);                  /* it uses about the PCM's size + 8 MB of stack */
    if (low_size > (1024ul << 20)) low_size = 1024ul << 20;      /* MAP_32BIT is the 1 GB at 0x40000000 */
    low_base = mmap(0, low_size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_32BIT | MAP_NORESERVE, -1, 0);
    if (low_base == MAP_FAILED) { low_base = 0; return -11; }
    low_cur = low_base; low_end = low_base + low_size;
    size_t stack = 8u << 20;
    char *stack_base = low(stack);
    vp_dll = low(vp_img_end + 16);                              /* the DLL's data, fresh for each run */
    if (!stack_base || !vp_dll) return -12;
    memcpy(vp_dll + vp_img_lo, vp_img_raw, vp_img_hi - vp_img_lo);
    for (unsigned i = 0; i < vp_img_nrel; i++) {
        unsigned at = vp_img_rel[i][0], t = vp_img_rel[i][1], v = 0;
        if (t >= vp_img_lo) v = (unsigned)(uintptr_t)(vp_dll + t);
        else for (struct port_fn *f = port_tab; f->fn; f++) if (f->rva == t) { v = (unsigned)(uintptr_t)vp_lowfn(f->fn); break; }
        memcpy(vp_dll + at, &v, 4);
    }
    cur = j;
    memset(j->chunk, 0, sizeof j->chunk); memset(j->chunk_size, 0, sizeof j->chunk_size); j->events = 0;
    vp_on_stack(stack_base + stack, run, j);
    cur = 0;
    vpenc_used = (size_t)(low_cur - low_base);
    return j->status;
}

void vpenc_release(void)
{
    if (low_base) munmap(low_base, low_size);
    low_base = low_cur = low_end = 0; vp_dll = 0;
}
