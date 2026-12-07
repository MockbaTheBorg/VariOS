/* The 6 instructions of the LCD packet sender 0x8C0281D0 that build.py overwrites with a jump to remote_lcd, then the rest of it
 * (the same replay as sdk/os107/hook.S os107_lcd_enter). */
        .text
        .align  2
        .global remote_lcd_enter
remote_lcd_enter:
        mov.l   r14, @-r15
        mov.l   r13, @-r15
        mov     r5, r13
        mov.l   r12, @-r15
        sts.l   pr, @-r15
        mov.b   @(1, r13), r0
        mov.l   1f, r1
        jmp     @r1
        nop
        .align  2
1:      .long   0x8C0281DC
