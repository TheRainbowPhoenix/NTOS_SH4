/* stage1 is linked at the start of its model's arena (--defsym BASE). It is
 * copied as a flat binary; .bss and the stacks follow it and must end before
 * NEPTUNE.IMG is loaded at BASE + 48 KiB. */
OUTPUT_ARCH(sh)
ENTRY(_start)
SECTIONS
{
    . = BASE;
    .text : { KEEP(*(.text.start)) *(.text .text.*) *(.rodata .rodata.*) *(.data .data.*) *(.got .got.*) . = ALIGN(4); }
    .bss ALIGN(32) (NOLOAD) : { __bss_start = .; *(.bss .bss.*) *(COMMON) . = ALIGN(4); __bss_end = .; }
    ASSERT(__bss_end <= BASE + 0xC000, "stage1 does not fit its 48 KiB")
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.gnu.attributes) }
}
