/* Stack and register side of the world switch.
 * host_sp is the host stack as it was when Neptune was entered; everything
 * below it is free while Neptune runs on its own stacks. */
        .text
        .balign 4
        .global HostWorldEnter, HostWorldLeave, HostOnStack

/* void HostWorldEnter(void (*main)(void *), void *argument, void *stack) */
HostWorldEnter:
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
        mov.l   .Lsp, r0
        mov.l   r15, @r0
        /* r0-r7 are banked: park the arguments before touching SR */
        mov     r4, r8
        mov     r5, r9
        mov     r6, r10
        mov.l   .Lsr, r0
        ldc     r0, sr                  /* privileged, bank 0, interrupts off */
        mov     r10, r15
        jsr     @r8
        mov     r9, r4
        /* main returned: same as leaving */

HostWorldLeave:
        mov.l   .Lrestore, r0
        jsr     @r0                     /* host MMU and vectors, still masked */
        nop                             /* returns the host's SR in r0 */
        mov.l   .Lsp, r1
        mov.l   @r1, r15                /* back on the host stack */
        ldc     r0, sr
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
        rts
        mov.l   @r15+, r8

/* long HostOnStack(long (*fn)(void *), void *argument): fn on the host stack */
HostOnStack:
        mov.l   r8, @-r15
        sts.l   pr, @-r15
        mov     r15, r8
        mov.l   .Lsp, r0
        mov.l   @r0, r15
        add     #-64, r15
        jsr     @r4
        mov     r5, r4
        mov     r8, r15
        lds.l   @r15+, pr
        rts
        mov.l   @r15+, r8

        .balign 4
.Lsp:      .long host_sp
.Lsr:      .long 0x400000F0
.Lrestore: .long HostRestoreMachine
        .section .bss
        .balign 4
        .global host_sp
host_sp:
        .long 0
