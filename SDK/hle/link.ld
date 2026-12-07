/* Vemu only ("run SYNTH"): the synth lies over a running VariOS-8, in the 2 MB the HLE machine keeps free above its
 * wave memory (Vemu/src/machine.cpp HEAP_END). Everything, .bss too, is in the file, so loading it clears it. */
OUTPUT_FORMAT("elf32-sh-linux")
OUTPUT_ARCH(sh4)
ENTRY(varios_render_hook)

MEMORY { FREE (rwx) : ORIGIN = 0x8FC00000, LENGTH = 2M }

fw_dsp_list_process = 0x8C168070;
fw_midi_queue_read  = 0x8C15F810;

SECTIONS
{
    .blob : {
        *(.text .text.*)            /* includes .text.low (VA_LOW): plenty of room here */
        *(.rodata .rodata.* )
        . = ALIGN(4);
        *(.data .data.*)
        *(.bss .bss.* COMMON)   /* zeros inside the image */
        . = ALIGN(4);
        __bss_start = .;        /* nothing left for hook.c to clear */
        __bss_end = .;
    } > FREE
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.debug*) }
}
