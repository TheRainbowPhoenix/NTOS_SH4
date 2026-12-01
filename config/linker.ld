/* PE modules (kernel, drivers, ntdll, programs): sections 0x200-aligned so
 * tools/elf2ntx.py can map them 1:1. */
SECTIONS
{
    . = 0x00400200;
    .text : { *(.text.start) *(.text .text.*) }
    . = ALIGN(0x200);
    .rodata : { *(.rodata .rodata.*) }
    . = ALIGN(0x200);
    .data : { *(.data .data.*) *(.got .got.*) }
    . = ALIGN(0x200);
    .idata : { *(.idata) }
    . = ALIGN(0x200);
    .bss : { *(.bss .bss.*) *(COMMON) }
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
