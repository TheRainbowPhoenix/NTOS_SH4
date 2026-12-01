/* Programs: page-aligned sections, so that the pager can protect them. */
SECTIONS
{
    . = 0x00401000;
    .text : { *(.text.start) *(.text .text.*) }
    . = ALIGN(0x1000);
    .rodata : { *(.rodata .rodata.*) }
    . = ALIGN(0x1000);
    .data : { *(.data .data.*) *(.got .got.*) }
    . = ALIGN(0x1000);
    .idata : { *(.idata) }
    . = ALIGN(0x1000);
    .bss : { *(.bss .bss.*) *(COMMON) }
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
