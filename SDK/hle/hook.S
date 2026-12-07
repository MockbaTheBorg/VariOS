/* Entries from the firmware into instrument C code.
 *
 * The firmware runs with FPSCR = 0x40001 (single precision, round to zero, denormals to zero).
 * This GCC only supports -m4, whose code expects FPSCR.PR = 1 on entry. So C is always
 * entered through va_call_c, which masks interrupts (firmware ISRs must never see PR = 1;
 * Roland's own DSP nodes also run masked), sets PR = 1 and round-to-nearest, and restores
 * SR and FPSCR afterwards. C code must not call firmware functions directly. */
        .text
        .align  2

/* va_call_c: r4 = argument, r5 = C function. Preserves callee-saved registers per ABI.
 * Also usable from instrument assembly that runs in a firmware task. */
        .global va_call_c
va_call_c:
        sts.l   pr, @-r15
        stc.l   sr, @-r15
        sts.l   fpscr, @-r15
        stc     sr, r0
        or      #0xF0, r0               /* IMASK = 15 */
        ldc     r0, sr
        sts     fpscr, r1
        mov     #-4, r2                 /* RM = nearest */
        and     r2, r1
        mov.l   .L_pr, r2
        or      r2, r1                  /* PR = 1 */
        lds     r1, fpscr
        jsr     @r5
        nop
        lds.l   @r15+, fpscr
        ldc.l   @r15+, sr
        lds.l   @r15+, pr
        rts
        nop

/* Replaces the call to dsp_list_process(bus) in tgen_render_block (TGEN task, every 32 frames). */
        .global varios_render_hook
varios_render_hook:
        mov.l   r14, @-r15
        sts.l   pr, @-r15
        mov     r4, r14                 /* bus */
        mov.l   .L_fw_dsp, r0
        jsr     @r0                     /* Roland engine renders first */
        nop
        mov     r14, r4
        mov.l   .L_render_c, r5
        bsr     va_call_c
        nop
        tst     r0, r0                  /* va_render_c returns 1 when the status line is due */
        bt      1f
        mov.l   .L_splash_tcb, r4
        mov.l   .L_post, r0
        jsr     @r0                     /* task_post_events(splash task, 1): wakes varios_status_hook */
        mov     #1, r5
1:      lds.l   @r15+, pr
        rts
        mov.l   @r15+, r14

/* Replaces the MIDI queue read sub_8C15F810(queue, &msg, &port) in the RXMI task (pool slot 0x8C15F3DC,
 * shared by the handlers for event bits 2 and 4). Runs the firmware read, then passes every message to C
 * with the queue in va_midi_queue. Returns the firmware result: the RXMI loop continues while it is non-zero.
 * The instrument sees each message before the firmware's listeners do. If the instrument sets
 * va_midi_consume, the message is dropped (the firmware never sees it) and the next one is read. */
        .global varios_midi_hook
varios_midi_hook:
        mov.l   r11, @-r15
        mov.l   r12, @-r15
        mov.l   r13, @-r15
        mov.l   r14, @-r15
        sts.l   pr, @-r15
        mov     r4, r13                 /* queue */
        mov     r5, r14                 /* msg */
        mov     r6, r11                 /* port */
2:      mov     r13, r4
        mov     r14, r5
        mov     r11, r6
        mov.l   .L_fw_mq_read, r0
        jsr     @r0
        nop
        tst     r0, r0
        bt      1f                      /* queue empty: return 0 */
        mov     r0, r12
        mov.l   .L_midi_queue, r1
        mov.l   r13, @r1
        mov.l   .L_midi_consume, r1
        mov     #0, r2
        mov.l   r2, @r1
        mov.l   @r11, r2                /* extra word (SysEx: pointer to {u32 len; bytes}) */
        mov.l   .L_midi_ext, r1
        mov.l   r2, @r1
        mov     r14, r4
        mov.l   .L_midi_c, r5
        bsr     va_call_c
        nop
        mov.l   .L_tx_midi, r4
        bsr     va_usb_send             /* reply queued by C, if any (RXMI task context) */
        nop
        mov.l   .L_midi_consume, r1
        mov.l   @r1, r0
        tst     r0, r0
        bf      2b                      /* consumed: read the next message */
        mov     r12, r0
1:      lds.l   @r15+, pr
        mov.l   @r15+, r14
        mov.l   @r15+, r13
        mov.l   @r15+, r12
        rts
        mov.l   @r15+, r11

/* Replaces wait_events(3) in the splash task loop (pool slot 0x8C1D2548). Patched only when the
 * instrument defines instrument_status(). Each wake-up asks C for a status line and writes it to
 * LCD row 1, then waits again. va_render_c wakes this task every VA_STATUS_BLOCKS blocks. */
        .global varios_status_hook
varios_status_hook:
        mov.l   r4, @-r15
        sts.l   pr, @-r15
        mov.l   .L_status_c, r5
        bsr     va_call_c
        nop
        tst     r0, r0
        bt      1f
        mov     #1, r4
        mov     #0, r5
        mov.l   .L_status_line, r6
        mov.l   .L_lcd_puts, r0
        jsr     @r0                     /* lcd_puts(1, 0, line) */
        nop
1:      mov.l   .L_tx_status, r4
        bsr     va_usb_send             /* message queued by instrument_status, if any */
        nop
        mov.l   .L_service, r0
        tst     r0, r0
        bt      3f
        jsr     @r0                     /* va_service(): optional integer C, may call the firmware */
        nop
        mov.l   .L_tx_status, r4
        bsr     va_usb_send             /* and what it queued (sdk/files.c replies) */
        nop
3:
        lds.l   @r15+, pr
        mov.l   @r15+, r4
        mov.l   .L_wait, r0
        jmp     @r0                     /* tail call: wait_events(mask) */
        nop

/* va_usb_send(struct va_tx *t): if t->pending, send t->sysex ({u32 len; bytes F0..F7}) to the USB host
 * on cable t->cable (0 = "VariOS MIDI", 1 = "External MIDI", 2 = "Sync") with the firmware's
 * USB-MIDI sender sub_8C1CE4C0(usb_in, &msg, &ext, cable << 4); msg[0] = 1 marks SysEx. Task context only
 * (the sender takes a lock): called from the MIDI and status hooks after C returns. */
        .global va_usb_send
va_usb_send:
        mov.l   @r4, r0
        tst     r0, r0
        bt      9f
        sts.l   pr, @-r15
        mov     #0, r1
        mov.l   r1, @r4                 /* pending = 0 */
        add     #-4, r15
        mov     #1, r1
        mov.l   r1, @r15                /* msg word: status 1 = SysEx */
        mov.l   @(4, r4), r7
        shll2   r7
        shll2   r7                      /* cable << 4 */
        mov     r4, r6
        add     #8, r6                  /* &t->sysex */
        mov     r15, r5
        mov.l   .L_usb_in, r4
        mov.l   .L_usb_send, r0
        jsr     @r0
        nop
        add     #4, r15
        lds.l   @r15+, pr
9:      rts
        nop

        .align  2
        .weak   va_service
.L_service:     .long   va_service
.L_usb_in:      .long   0x8CA7213C
.L_usb_send:    .long   0x8C1CE4C0
.L_tx_midi:     .long   va_tx_midi
.L_tx_status:   .long   va_tx_status
.L_midi_ext:    .long   va_midi_ext
.L_status_c:    .long   va_status_c
.L_status_line: .long   va_status_line
.L_lcd_puts:    .long   0x8C1C6070
.L_wait:        .long   0x8C1AE210
.L_splash_tcb:  .long   0x8CA2EE60
.L_post:        .long   0x8C1AE3C0
.L_pr:          .long   0x00080000
.L_fw_dsp:      .long   fw_dsp_list_process
.L_render_c:    .long   va_render_c
.L_fw_mq_read:  .long   fw_midi_queue_read
.L_midi_queue:  .long   va_midi_queue
.L_midi_c:      .long   va_midi_c
.L_midi_consume: .long  va_midi_consume
