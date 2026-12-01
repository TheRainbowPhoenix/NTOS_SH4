/* The HollyHock program window, 0x8CFF0000..0x8D000000 (NTOS.hh3 and
 * wince.hh3 live there). Only the loader is here: NEPTUNE.IMG is a file and
 * the system runs in memory the Casio OS heap lends us. */
OUTPUT_ARCH(sh)
ENTRY(_start)
/* Exactly these two headers. The launchers refuse any type other than NULL,
 * LOAD, NOTE and PHDR ("Invalid program header type"), and ld would otherwise
 * add PT_GNU_STACK. */
PHDRS
{
    load PT_LOAD FLAGS(7);
    note PT_NOTE FLAGS(4);
}
SECTIONS
{
    . = 0x8CFF0000;
    .text : { KEEP(*(.text.start)) *(.text .text.*) } :load
    .rodata ALIGN(4) : { *(.rodata .rodata.*) } :load
    .note.hollyhock ALIGN(4) : { KEEP(*(.note.hollyhock)) } :load :note
    .data ALIGN(4) : { *(.data .data.*) *(.got .got.*) } :load
    .bss ALIGN(32) : { __bss_start = .; *(.bss .bss.*) *(COMMON) . = ALIGN(4); __bss_end = .; } :load
    .hollyhock_name        0 (INFO) : { KEEP(*(.hollyhock_name)) } :NONE
    .hollyhock_description 0 (INFO) : { KEEP(*(.hollyhock_description)) } :NONE
    .hollyhock_author      0 (INFO) : { KEEP(*(.hollyhock_author)) } :NONE
    .hollyhock_version     0 (INFO) : { KEEP(*(.hollyhock_version)) } :NONE
    /DISCARD/ : { *(.comment) *(.note.GNU-stack) *(.note.gnu*) *(.eh_frame*) }
    ASSERT(__bss_end <= 0x8CFFE000, "loader does not fit the HollyHock program window")
}
