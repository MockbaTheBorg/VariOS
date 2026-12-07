/* Above the RAM OS 1.07 clears at boot (to 0x8CFB0000) and below its heap, which build.py starts at 0x8CFB9000. */
OUTPUT_FORMAT("elf32-sh-linux")
OUTPUT_ARCH(sh4)
ENTRY(remote_usb0)
MEMORY { FREE (rwx) : ORIGIN = 0x8CFB1000, LENGTH = 0x8000 }
SECTIONS
{
    .blob : {
        *(.text .text.*)
        *(.rodata .rodata.*)
        . = ALIGN(4);
        *(.data .data.*)
        *(.bss .bss.* COMMON)
        . = ALIGN(4);
    } > FREE
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.debug*) }
}
