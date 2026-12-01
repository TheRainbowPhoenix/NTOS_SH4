/* First bytes of the stage1 blob, called as a C function by the .d01. */
        .section .text.start, "ax"
        .global _start
_start:
        mov.l   .Lbss_s, r0
        mov.l   .Lbss_e, r1
        mov     #0, r2
1:      cmp/hs  r1, r0
        bt      2f
        mov.l   r2, @r0
        bra     1b
        add     #4, r0
2:      mov.l   .Lmain, r0
        jmp     @r0                     /* r4 and pr are the caller's */
        nop
        .balign 4
.Lbss_s: .long __bss_start
.Lbss_e: .long __bss_end
.Lmain:  .long stage1_main

/* The firmware's file calls: the entry point is read from the add-in's data
 * area, so they only work while the firmware's mapping is in force. */
        .macro  SYSCALL name, number
        .global \name
        .balign 4
\name:  mov.l   9f, r2
        mov.l   @r2, r2
        mov.l   8f, r0
        jmp     @r2
        nop
        .balign 4
8:      .long   \number
9:      .long   0x74000000
        .endm
        .text
        SYSCALL fw_create, 0x34
        SYSCALL fw_delete, 0x35
        SYSCALL fw_open, 0x37
        SYSCALL fw_close, 0x38
        SYSCALL fw_filesize, 0x3a
        SYSCALL fw_seek, 0x3b
        SYSCALL fw_read, 0x3c
        SYSCALL fw_write, 0x3d
        SYSCALL fw_findfirst, 0x3f
        SYSCALL fw_findnext, 0x40
        SYSCALL fw_findclose, 0x41
