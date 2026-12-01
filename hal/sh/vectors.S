/* Exception, TLB-miss and interrupt entry.
 * Frame, low to high: gbr, macl, mach, pr, ssr, spc, r0..r15
 * v0.1 runs everything privileged, so the frame goes on the interrupted
 * stack. M4 (user mode) must switch to the kernel stack when SSR.MD == 0. */
#include "asm.h"
        .text
        .balign 4
        .global SYM(KiVectorBase)
SYM(KiVectorBase):
        .org    SYM(KiVectorBase) + 0x100
        bra     KiEnter
        mov     #0, r4
        .org    SYM(KiVectorBase) + 0x400
        bra     KiEnter
        mov     #1, r4
        .org    SYM(KiVectorBase) + 0x600
        bra     KiEnter
        mov     #2, r4

/* here: SR.BL=1, RB=1, so r0..r7 are the bank 1 scratch registers */
KiEnter:
        stc     sgr, r0                 /* r15 as it was */
        mov     r0, r1
        mov.l   r0, @-r15
        mov.l   r14, @-r15
        mov.l   r13, @-r15
        mov.l   r12, @-r15
        mov.l   r11, @-r15
        mov.l   r10, @-r15
        mov.l   r9, @-r15
        mov.l   r8, @-r15
        stc.l   r7_bank, @-r15
        stc.l   r6_bank, @-r15
        stc.l   r5_bank, @-r15
        stc.l   r4_bank, @-r15
        stc.l   r3_bank, @-r15
        stc.l   r2_bank, @-r15
        stc.l   r1_bank, @-r15
        stc.l   r0_bank, @-r15
        stc.l   spc, @-r15
        stc.l   ssr, @-r15
        sts.l   pr, @-r15
        sts.l   mach, @-r15
        sts.l   macl, @-r15
        stc.l   gbr, @-r15
        mov     r15, r8                 /* frame */
        mov     r4, r9                  /* vector */
        stc     sr, r0
        mov.l   .Lopen, r1              /* clear BL and RB, mask interrupts */
        and     r1, r0
        or      #0xF0, r0
        ldc     r0, sr
        mov.l   .Ldispatch, r0
        mov     r8, r4                  /* bank 0 now */
        jsr     @r0
        mov     r9, r5
        /* return: close the window, switch to bank 1 */
        stc     sr, r0
        mov.l   .Lclose, r1
        or      r1, r0
        ldc     r0, sr
        mov     r8, r4
        ldc.l   @r4+, gbr
        lds.l   @r4+, macl
        lds.l   @r4+, mach
        lds.l   @r4+, pr
        ldc.l   @r4+, ssr
        ldc.l   @r4+, spc
        ldc.l   @r4+, r0_bank
        ldc.l   @r4+, r1_bank
        ldc.l   @r4+, r2_bank
        ldc.l   @r4+, r3_bank
        ldc.l   @r4+, r4_bank
        ldc.l   @r4+, r5_bank
        ldc.l   @r4+, r6_bank
        ldc.l   @r4+, r7_bank
        mov.l   @r4+, r8
        mov.l   @r4+, r9
        mov.l   @r4+, r10
        mov.l   @r4+, r11
        mov.l   @r4+, r12
        mov.l   @r4+, r13
        mov.l   @r4+, r14
        mov.l   @r4, r15
        rte
        nop
        .balign 4
.Lopen:     .long 0xCFFFFFFF            /* ~(BL | RB) */
.Lclose:    .long 0x30000000            /* BL | RB */
.Ldispatch: .long SYM(KiTrapDispatch)

/* void HalContextSwitch(KCONTEXT *from, KCONTEXT *to) */
        .global SYM(HalContextSwitch)
SYM(HalContextSwitch):
        mov.l   r8, @-r15
        mov.l   r9, @-r15
        mov.l   r10, @-r15
        mov.l   r11, @-r15
        mov.l   r12, @-r15
        mov.l   r13, @-r15
        mov.l   r14, @-r15
        sts.l   pr, @-r15
        sts.l   mach, @-r15
        sts.l   macl, @-r15
        stc.l   gbr, @-r15
        mov.l   r15, @r4
        mov.l   @r5, r15
        ldc.l   @r15+, gbr
        lds.l   @r15+, macl
        lds.l   @r15+, mach
        lds.l   @r15+, pr
        mov.l   @r15+, r14
        mov.l   @r15+, r13
        mov.l   @r15+, r12
        mov.l   @r15+, r11
        mov.l   @r15+, r10
        mov.l   @r15+, r9
        mov.l   @r15+, r8
        rts
        nop

/* first run of a thread: r8 = entry, r9 = a, r10 = b */
        .global SYM(KiThreadTrampoline)
SYM(KiThreadTrampoline):
        mov     r9, r4
        jsr     @r8
        mov     r10, r5
1:      bra     1b
        nop
