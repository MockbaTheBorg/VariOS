/* Image: file offset 0 = 0x8C000000, entry at +0x1000. Everything after the stub runs at 0x8DF80000: above the
 * loader (0x8DD00000), its data and heap (0x8DE00000-0x8DE192D4) and its stack (below 0x8DF00000). */
OUTPUT_FORMAT("elf32-sh-linux")
OUTPUT_ARCH(sh4)
ENTRY(_start)

SECTIONS
{
    .base 0x8C000000 : { KEEP(*(.base)) }
    .stub 0x8C001000 : { KEEP(*(.stub)) . = ALIGN(4); }
    __blob_load = ADDR(.stub) + SIZEOF(.stub);
    .blob 0x8DF80000 : AT(__blob_load) {
        __blob_start = .;
        *(.text .text.*) *(.rodata .rodata.*)
        . = ALIGN(4);
        __blob_end = .;
    }
    /* The stub copies code and constants only. */
    .data : { *(.data .data.* .bss .bss.* COMMON) }
    ASSERT(SIZEOF(.data) == 0, "static variables are not allowed")
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.debug*) }
}
