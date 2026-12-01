/* neptune.hh3: the launcher copies the ELF to its addresses and calls _start
 * as a subroutine, privileged, on its own stack, with argc/argv/envp in r4-r6.
 * Save what the C ABI preserves, clear .bss, run hh3_main, return.
 * (Entry sequence and metadata after wince-classpad's dbt/hhk/start.S.) */
        .section .text.start, "ax"
        .global _start
_start:
        mov.l   r8, @-r15
        mov.l   r9, @-r15
        mov.l   r10, @-r15
        mov.l   r11, @-r15
        mov.l   r12, @-r15
        mov.l   r13, @-r15
        mov.l   r14, @-r15
        sts.l   pr, @-r15
        mov.l   .Lbss_s, r0
        mov.l   .Lbss_e, r1
        mov     #0, r2
1:      cmp/hs  r1, r0
        bt      2f
        mov.l   r2, @r0
        bra     1b
        add     #4, r0
2:      mov.l   .Lmain, r0
        jsr     @r0                     /* r4-r6 still hold argc/argv/envp */
        nop
        lds.l   @r15+, pr
        mov.l   @r15+, r14
        mov.l   @r15+, r13
        mov.l   @r15+, r12
        mov.l   @r15+, r11
        mov.l   @r15+, r10
        mov.l   @r15+, r9
        rts
        mov.l   @r15+, r8
        .balign 4
.Lbss_s: .long __bss_start
.Lbss_e: .long __bss_end
.Lmain:  .long hh3_main

/* HollyHock 3 reads ELF notes; HollyHock 2 reads these sections */
        .macro  HHNOTE type, str
        .section .note.hollyhock,"a",@note
        .balign 4
        .long   9f-8f, 7f-6f, 1
8:      .asciz  "\type"
9:      .balign 4
6:      .asciz  "\str"
7:      .balign 4
        .endm
        .macro  HHSECT name, str
        .section \name,"",@progbits
        .asciz  "\str"
        .endm
        HHNOTE  NAME, "Neptune OS"
        HHNOTE  DESCRIPTION, "Starts Neptune from fls0/Neptune/NEPTUNE.IMG"
        HHNOTE  AUTHOR, "Phoebe"
        HHNOTE  VERSION, "0.2.2"
        HHSECT  .hollyhock_name, "Neptune OS"
        HHSECT  .hollyhock_description, "Starts Neptune from fls0/Neptune/NEPTUNE.IMG"
        HHSECT  .hollyhock_author, "Phoebe"
        HHSECT  .hollyhock_version, "0.2.2"
