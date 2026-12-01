/* UPDADN2.BIN: header at 0x8c18ff80, code at 0x8c190000. Everything here
 * must stay below the OS region (0x8c200000, hal/boards.c). */
OUTPUT_ARCH(sh)
ENTRY(_start)
SECTIONS
{
    . = 0x8c18ff80;
    .header : { KEEP(*(.header)) }
    . = 0x8c190000;
    .text : { KEEP(*(.text.start)) *(.text*) }
    .rodata : { *(.rodata*) }
    .data : { *(.data*) *(.got*) }
    .bootimg ALIGN(32) : { KEEP(*(.bootimg)) }
    .bss ALIGN(32) (NOLOAD) : { __bss_start = .; *(.bss*) *(COMMON) . = ALIGN(4); __bss_end = .; }
    .stack ALIGN(32) (NOLOAD) : { . += 0x2000; __stack = .; }
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
    ASSERT(_start == 0x8c190000, "Unexpected entry address")
    ASSERT(__stack <= 0x8c200000, "UPDADN2 image overlaps the OS region")
}
