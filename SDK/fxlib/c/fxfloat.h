#ifndef FXFLOAT_H
#define FXFLOAT_H
/* Roland's float code runs with the SH-4 FPU rounding toward zero (FPSCR RM = 1, as VariOS sets it). Code that must
 * round the same way switches with round_zero / round_back. Build without contraction (fxcode.c and fxeq.c turn it
 * off themselves; on the PC add -frounding-math) and keep results volatile until round_back (GCC moves float
 * arithmetic past the switch otherwise). */
#if defined(__SH4__) || defined(__SH4_SINGLE__) || defined(__SH4_SINGLE_ONLY__)
/* only the RM bits (1-0) change: GCC's -m4 code flips PR (single / double) inside functions, and restoring a whole
 * saved FPSCR would leave the FPU in the wrong precision for the instructions after it (an illegal instruction trap) */
static inline unsigned round_zero(void)
{
    unsigned now;
    __asm__ volatile("sts fpscr, %0" : "=r"(now));
    __asm__ volatile("lds %0, fpscr" : : "r"((now & ~3u) | 1u));
    return now & 3u;
}
static inline void round_back(unsigned old)
{
    unsigned now;
    __asm__ volatile("sts fpscr, %0" : "=r"(now));
    __asm__ volatile("lds %0, fpscr" : : "r"((now & ~3u) | (old & 3u)));
}
#else
#include <fenv.h>
static inline unsigned round_zero(void) { unsigned old = (unsigned)fegetround(); fesetround(FE_TOWARDZERO); return old; }
static inline void round_back(unsigned old) { fesetround((int)old); }
#endif
#endif
