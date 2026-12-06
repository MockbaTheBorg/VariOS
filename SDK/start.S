/* Own start-up. The card loader enters at 0xAC001000 (uncached) with r4 = boot parameter, r5 = button code.
 * Order follows VariOS-8 `start` (0x8C001000): caches, audio control word, stack, VBR, SR, FPSCR. */

    .section .start, "ax"
    .global _start
_start:
    mov     r4, r8              /* r0-r7 are banked: move the arguments out before touching SR */
    mov     r5, r9
    stc     sr, r10
    mov.l   k_sr_blocked, r0
    ldc     r0, sr

    mov.l   k_boot_state, r1    /* uncached address: written before the cache is reset */
    mov.l   r8, @(0,r1)         /* r4 */
    mov.l   r9, @(4,r1)         /* r5 */
    mov.l   r10, @(8,r1)        /* SR */
    mov.l   r15, @(12,r1)
    stc     vbr, r0
    mov.l   r0, @(16,r1)
    sts     fpscr, r0
    mov.l   r0, @(20,r1)
    sts     pr, r0
    mov.l   r0, @(24,r1)
    mov.l   k_ccr, r2
    mov.l   @r2, r0
    mov.l   r0, @(28,r1)
    mov.l   k_expevt, r3
    mov.l   @r3, r0
    mov.l   r0, @(32,r1)

    mov.l   k_ccr_reset, r0     /* invalidate both caches, then enable (must run uncached) */
    mov.l   r0, @r2
    mov.l   k_ccr_on, r0
    mov.l   r0, @r2
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    nop

    mov.l   k_audio_ctl, r1
    mov.l   k_audio_val, r0
    mov.l   r0, @r1
    mov.l   k_stack, r15
    mov.l   k_vbr, r0
    ldc     r0, vbr
    mov.l   k_fpscr, r0
    lds     r0, fpscr
    mov.l   k_cached, r0
    jmp     @r0
    nop

    .align 2
k_sr_blocked:   .long 0x700000F0
k_boot_state:   .long boot_state + 0x20000000
k_ccr:          .long 0xFF00001C
k_expevt:       .long 0xFF000024
k_ccr_reset:    .long 0x00000808
k_ccr_on:       .long 0x80000105
k_audio_ctl:    .long 0xA8020000
k_audio_val:    .long 0x000C0200
k_stack:        .long 0x8FFFFFFC
k_vbr:          .long 0x8C000000
k_fpscr:        .long 0x000C0000      /* DN, PR = 1, round to nearest: GCC -m4 code toggles PR with xor and expects PR = 1 on entry (as sdk/hook.S
                                      * va_call_c sets it). Roland's 0x40001 (PR = 0, round to zero) made the synths' float code run in the wrong mode. */
k_cached:       .long cached

    .text
cached:
    mov.l   k_data_load, r3     /* copy the initial values of the initialised variables */
    mov.l   k_data_start, r1
    mov.l   k_data_end, r2
4:  cmp/hs  r2, r1
    bt      5f
    mov.l   @r3+, r0
    mov.l   r0, @r1
    bra     4b
    add     #4, r1
5:  mov.l   k_bss_start, r1
    mov.l   k_bss_end, r2
    mov     #0, r0
1:  cmp/hs  r2, r1
    bt      2f
    mov.l   r0, @r1
    bra     1b
    add     #4, r1
2:  mov.l   k_sr_run, r0        /* exceptions on, all interrupts masked, register bank 0 */
    ldc     r0, sr
    mov.l   k_main, r0
    jsr     @r0
    nop
3:  bra     3b
    nop

    .align 2
k_data_load:    .long __data_load
k_data_start:   .long __data_start
k_data_end:     .long __data_end
k_bss_start:    .long __bss_start
k_bss_end:      .long __bss_end
k_sr_run:       .long 0x400000F0
k_main:         .long main

/* Exception vectors (VBR = 0x8C000000). Any exception ends on the LCD through fatal(code, pc). */
    .macro  vector event
    mov.l   1f, r15
    mov.l   2f, r0
    mov.l   @r0, r4
    stc     spc, r5
    mov.l   3f, r0
    jmp     @r0
    nop
    .align 2
1:  .long   fault_stack_top
2:  .long   \event
3:  .long   fatal
    .endm

    .section .vectors, "ax"
    .org    0x100
    vector  0xFF000024          /* general exception: EXPEVT */
    .org    0x400
    vector  0xFF000024          /* TLB miss: EXPEVT */
    .org    0x600
#ifndef IRQ_VECTOR
    vector  0xFF000028          /* interrupt (only NMI can arrive): INTEVT */
#else
/* Interrupt entry transcribed from VariOS-8 0x8C000600: saves the bank 1 registers and FPU registers a handler may change, picks the
 * handler and the priority level from two tables by INTEVT ((INTEVT - 0x1C0) >> 5), clears BL and sets the level in IMASK so that a higher
 * level can interrupt the handler (audio, level 7, interrupts the USB handler, level 6), calls it, sets BL again and returns. The tables are
 * irq_handlers and irq_levels in irq.c. */
    mov.l   r14,@-r15
    mov.l   r7,@-r15
    mov.l   r6,@-r15
    mov.l   r5,@-r15
    mov.l   r4,@-r15
    mov.l   r3,@-r15
    mov.l   r2,@-r15
    mov.l   r1,@-r15
    mov.l   r0,@-r15
    fmov.s  fr11,@-r15
    fmov.s  fr10,@-r15
    fmov.s  fr9,@-r15
    fmov.s  fr8,@-r15
    fmov.s  fr7,@-r15
    fmov.s  fr6,@-r15
    fmov.s  fr5,@-r15
    fmov.s  fr4,@-r15
    fmov.s  fr3,@-r15
    fmov.s  fr2,@-r15
    fmov.s  fr1,@-r15
    fmov.s  fr0,@-r15
    sts.l   pr,@-r15
    stc.l   spc,@-r15
    stc.l   ssr,@-r15
    sts.l   fpscr,@-r15
    sts.l   fpul,@-r15
    sts.l   mach,@-r15          /* not in Roland's entry: Roland's compiler keeps MACH / MACL across calls, GCC does not (delay_ns, */
    sts.l   macl,@-r15          /* called by the USB handler, uses dmulu.l), so an interrupt during a multiply corrupted the render */
    mov.l   k_intevt,r2
    mov.w   k_ev_base,r3
    mov.l   @r2,r14
    add     r3,r14
    mov.l   k_last,r1
    mov.l   r14,@r1
    mov.l   k_levels,r0
    shlr2   r14
    mov.l   k_sr_mask,r1
    shlr2   r14
    shlr    r14
    exts.w  r14,r4
    mov.b   @(r0,r4),r4
    stc     sr,r2
    exts.w  r4,r4
    shll2   r4
    shll2   r4
    and     r1,r2
    add     r4,r2
    ldc     r2,sr
    mov.l   k_handlers,r0
    exts.w  r14,r14
    shll2   r14
    mov.l   @(r0,r14),r3
    jsr     @r3
    nop
    stc     sr,r2
    mov.l   k_sr_bl,r3
    or      r3,r2
    ldc     r2,sr
    lds.l   @r15+,macl
    lds.l   @r15+,mach
    lds.l   @r15+,fpul
    lds.l   @r15+,fpscr
    ldc.l   @r15+,ssr
    ldc.l   @r15+,spc
    lds.l   @r15+,pr
    fmov.s  @r15+,fr0
    fmov.s  @r15+,fr1
    fmov.s  @r15+,fr2
    fmov.s  @r15+,fr3
    fmov.s  @r15+,fr4
    fmov.s  @r15+,fr5
    fmov.s  @r15+,fr6
    fmov.s  @r15+,fr7
    fmov.s  @r15+,fr8
    fmov.s  @r15+,fr9
    fmov.s  @r15+,fr10
    fmov.s  @r15+,fr11
    mov.l   @r15+,r0
    mov.l   @r15+,r1
    mov.l   @r15+,r2
    mov.l   @r15+,r3
    mov.l   @r15+,r4
    mov.l   @r15+,r5
    mov.l   @r15+,r6
    mov.l   @r15+,r7
    mov.l   @r15+,r14
    rte
    nop
k_ev_base:      .word   0xFE40          /* -0x1C0 */
    .align  2
k_intevt:       .long   0xFF000028
k_levels:       .long   irq_levels
k_last:         .long   irq_last
k_handlers:     .long   irq_handlers
k_sr_mask:      .long   0xEFFFFF0F      /* BL and IMASK off */
k_sr_bl:        .long   0x10000000
#endif

    .section .noinit, "aw", @nobits
    .align  2
    .global boot_state
boot_state:
    .space  36
    .space  4096
    .global fault_stack_top
fault_stack_top:
