/* The flash loader inflates us to 0xAC000000 and calls 0xAC001000. The program we load later goes to the same
 * place, so move the code to high RAM first. Runs uncached and position independent; the loader's stack, SR and
 * VBR stay as they are, because its routines are still in use. */

    .section .base, "a"         /* file offset 0 = 0x8C000000 */
    .long   0

    .section .stub, "ax"
    .global _start
_start:
    mova    k_src, r0
    mov.l   @r0, r1             /* uncached source */
    mov.l   k_dst, r2           /* uncached destination */
    mov.l   k_end, r3
1:  mov.l   @r1+, r0
    mov.l   r0, @r2
    add     #4, r2
    cmp/hs  r3, r2
    bf      1b
    mov.l   k_entry, r0
    jmp     @r0
    nop

    .align 2
k_src:      .long __blob_load + 0x20000000
k_dst:      .long __blob_start + 0x20000000
k_end:      .long __blob_end + 0x20000000
k_entry:    .long main
