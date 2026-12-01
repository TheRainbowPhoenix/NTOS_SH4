/* Common stage0 layout. LOAD and LIMIT come from the Makefile (--defsym). */
OUTPUT_ARCH(sh)
ENTRY(_start)
SECTIONS
{
    . = LOAD;
    .text : { KEEP(*(.text.start)) *(.text*) }
    .rodata : { *(.rodata*) }
    .data : { *(.data*) *(.got*) }
    .bootimg ALIGN(32) : { KEEP(*(.bootimg)) }
    .bss ALIGN(32) (NOLOAD) : { __bss_start = .; *(.bss*) *(COMMON) . = ALIGN(4); __bss_end = .; }
    .stack ALIGN(32) (NOLOAD) : { . += 0x2000; __stack = .; }
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
    ASSERT(__stack <= LIMIT, "stage0 does not fit below its limit")
}
