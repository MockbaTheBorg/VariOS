/* Whole program is our own image: file offset 0 = 0x8C000000, entry (via the uncached alias) = +0x1000. */
OUTPUT_FORMAT("elf32-sh-linux")
OUTPUT_ARCH(sh4)
ENTRY(_start)

MEMORY { RAM (rwx) : ORIGIN = 0x8C000000, LENGTH = 8M }

SECTIONS
{
    .vectors 0x8C000000 : { KEEP(*(.vectors)) } > RAM
    .start   0x8C001000 : { KEEP(*(.start)) } > RAM
    .text : { *(.text .text.*) *(.rodata .rodata.*) } > RAM
    /* libgcc's 64-bit division is position independent code: it reads a table address through the GOT. The GOT symbol must be at the start of the table
       that holds the entries, or the read gives 0 (found with bare/divtest.c). */
    .got : { *(.got.plt) *(.got) } > RAM
    /* Initialised variables: the initial values sit in the image right after the code (their load address); start.S copies them to
       their run address on every start, because after a reset the loader does not reload the image. */
    __data_load = ALIGN(4);
    .data 0x8C400000 : AT(__data_load) { __data_start = .; *(.data .data.*) . = ALIGN(4); __data_end = .; } > RAM
    .bss (NOLOAD) : ALIGN(4) { __bss_start = .; *(.bss .bss.* COMMON) . = ALIGN(4); __bss_end = .; } > RAM
    .noinit (NOLOAD) : ALIGN(32) { *(.noinit) . = ALIGN(32); __image_end = .; } > RAM
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.debug*) }
}
