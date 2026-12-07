/* Runs first at boot (build.py points the boot jump literal 0x8C00102C here, right after OS 1.07's image): copies the code
 * appended after it to its place, through uncached P2 (the caches are on in copy-back mode by now, and the instruction fetch
 * must find the code in memory), then starts the OS at 0x8C001050 as before. The 4 words at the end are filled by build.py. */
        .text
        .align  2
        mov.l   src, r1
        mov.l   dst, r2
        mov.l   words, r3
1:      mov.l   @r1+, r0
        mov.l   r0, @r2
        dt      r3
        bf.s    1b
        add     #4, r2
        mov.l   go, r0
        jmp     @r0
        nop
        .align  2
src:    .long   0
dst:    .long   0
words:  .long   0
go:     .long   0x8C001050
