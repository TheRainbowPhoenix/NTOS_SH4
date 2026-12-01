/* First instructions of every stage0: known SR, run from cached P1, stack,
 * clear BSS, call stage_main(). */
#include "../../hal/sh/asm.h"
        .section .text.start, "ax"
        .global SYM(_start)
SYM(_start):
        mov.l   .Lsr, r0                /* privileged, bank 0, interrupts off */
        ldc     r0, sr
        mov.l   .Lhigh, r0              /* we may have been entered through P2 */
        jmp     @r0
        nop
.Lcontinue:
        mov.l   .Lstack, r15
        mov.l   .Lbss, r0
        mov.l   .Lend, r1
        mov     #0, r2
1:      cmp/hs  r1, r0
        bt      2f
        mov.l   r2, @r0
        bra     1b
        add     #4, r0
2:      mov.l   .Lmain, r0
        jsr     @r0
        nop
3:      bra     3b
        nop
        .balign 4
.Lsr:    .long 0x400000F0
.Lhigh:  .long .Lcontinue
.Lstack: .long SYM(__stack)
.Lbss:   .long SYM(__bss_start)
.Lend:   .long SYM(__bss_end)
.Lmain:  .long SYM(stage_main)
