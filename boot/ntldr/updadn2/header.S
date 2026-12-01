/* The 128-byte add-in module header, from the UPDADN2 key tester. */
#include "../../../hal/sh/asm.h"
        .section .header, "a"
        .ascii "CASIO CY10x ADDIN MODULE FOR RELEASE ROM\0"
        .balign 16, 0
        .long 0x8c18ff80
        .long SYM(_start)
        .space 72
