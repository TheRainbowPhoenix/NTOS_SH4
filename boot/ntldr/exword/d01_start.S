/* neptune.d01 entry. r4 points at the firmware's invocation block: mode 1 is
 * not an application launch (answer -1 and touch nothing); otherwise run and
 * answer -2, which returns to the dictionary. */
        .section .text.start, "ax"
        .global _start
_start:
        mov.l   @r4, r0
        mov     #1, r1
        cmp/eq  r1, r0
        bf      1f
        rts
        mov     #-1, r0
1:      mov.l   r8, @-r15
        mov.l   r9, @-r15
        mov.l   r10, @-r15
        mov.l   r11, @-r15
        mov.l   r12, @-r15
        mov.l   r13, @-r15
        mov.l   r14, @-r15
        sts.l   pr, @-r15
        stc.l   gbr, @-r15
        /* zero .bss, copy .data from ROM */
        mov.l   .Lbss_s, r0
        mov.l   .Lbss_e, r1
        mov     #0, r2
2:      cmp/hs  r1, r0
        bt      3f
        mov.l   r2, @r0
        bra     2b
        add     #4, r0
3:      mov.l   .Ldata_s, r0
        mov.l   .Ldata_e, r1
        mov.l   .Ldata_l, r2
4:      cmp/hs  r1, r0
        bt      5f
        mov.l   @r2+, r3
        mov.l   r3, @r0
        bra     4b
        add     #4, r0
5:      mov.l   .Lmain, r0
        jsr     @r0
        nop
        ldc.l   @r15+, gbr
        lds.l   @r15+, pr
        mov.l   @r15+, r14
        mov.l   @r15+, r13
        mov.l   @r15+, r12
        mov.l   @r15+, r11
        mov.l   @r15+, r10
        mov.l   @r15+, r9
        mov.l   @r15+, r8
        rts
        mov     #-2, r0
        .balign 4
.Lbss_s:  .long __bss_start
.Lbss_e:  .long __bss_end
.Ldata_s: .long __data_start
.Ldata_e: .long __data_end
.Ldata_l: .long __data_load
.Lmain:   .long d01_main

        .section .rodata.stage1, "a"
        .balign 32
        .global stage1_a8500, stage1_a8500_end, stage1_d6600, stage1_d6600_end
stage1_a8500:
        .incbin "stage1_a8500.bin"
stage1_a8500_end:
        .balign 32
stage1_d6600:
        .incbin "stage1_d6600.bin"
stage1_d6600_end:
