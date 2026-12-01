/* One stub per line of syscalls.def: number in r0, then the gate load (see
 * sdk/include/sysgate.h). The C ABI argument registers and stack are left
 * exactly as the caller set them; r1 is a scratch register. */
#include "../../hal/sh/asm.h"
#include "../../sdk/include/sysgate.h"
        .text
        .set    number, 0
#define SYSCALL(name, args)             \
        .balign 4 ;                     \
        .global SYM(name) ;             \
SYM(name): ;                            \
        mov.l   2f, r1 ;                \
        mov.w   1f, r0 ;                \
        mov.l   @r1, r1 ;               \
        rts ;                           \
        nop ;                           \
1:      .word   number ;                \
        .balign 4 ;                     \
2:      .long   NEPTUNE_SYSCALL_GATE ;  \
        .set    number, number + 1 ;
#include "../../sdk/include/syscalls.def"

        .global SYM(LdrInitializeThunk)
SYM(LdrInitializeThunk):
        rts
        nop
