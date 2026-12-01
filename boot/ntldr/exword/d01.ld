/* Layout of an EX-word add-in (fxsdk-exword's sample link script). */
OUTPUT_ARCH(sh)
ENTRY(_start)
MEMORY
{
    rom (rx) : ORIGIN = 0x70000080, LENGTH = 0x1FF80
    ram (rw) : ORIGIN = 0x7400004c, LENGTH = 0x7FB4
}
SECTIONS
{
    .text : { KEEP(*(.text.start)) *(.text .text.*) *(.rodata .rodata.*) . = ALIGN(4); } > rom
    .bss (NOLOAD) : { . = ALIGN(4); __bss_start = .; *(.bss .bss.*) *(COMMON) . = ALIGN(4); __bss_end = .; } > ram
    .data : { __data_start = .; *(.data .data.*) *(.got .got.*) . = ALIGN(4); __data_end = .; } > ram AT> rom
    __data_load = LOADADDR(.data);
    ASSERT(__data_load == ADDR(.text) + SIZEOF(.text), "data must follow text in the file")
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.gnu.attributes) }
}
