/* The cross compiler ships a little-endian libgcc only, so the helpers GCC
 * emits for division live here. __*divsi3_i4i: r4 / r5 -> r0. These keep
 * every other register, which is stricter than the compiler requires. */
#define GLUE2(a,b) a##b
#define GLUE(a,b) GLUE2(a,b)
#define SYM(x) GLUE(__USER_LABEL_PREFIX__, x)

    .text
    .align 2
    .global SYM(__udivsi3_i4i)
    .global SYM(__udivsi3)
SYM(__udivsi3_i4i):
SYM(__udivsi3):
    mov.l   r1, @-r15
    mov.l   r2, @-r15
    mov.l   r3, @-r15
    mov     r4, r0          ! quotient shifts in here
    mov     #0, r1          ! remainder
    mov     #32, r2
1:  shll    r0              ! T = next dividend bit
    rotcl   r1
    cmp/hs  r5, r1
    bf      2f
    sub     r5, r1
    or      #1, r0
2:  dt      r2
    bf      1b
    mov.l   @r15+, r3
    mov.l   @r15+, r2
    rts
     mov.l  @r15+, r1

    .align 2
    .global SYM(__sdivsi3_i4i)
    .global SYM(__sdivsi3)
SYM(__sdivsi3_i4i):
SYM(__sdivsi3):
    sts.l   pr, @-r15
    mov.l   r4, @-r15
    mov.l   r5, @-r15
    mov.l   r6, @-r15
    mov     r4, r6
    xor     r5, r6          ! sign of the result
    cmp/pz  r4
    bt      3f
    neg     r4, r4
3:  cmp/pz  r5
    bt      4f
    neg     r5, r5
4:  bsr     SYM(__udivsi3_i4i)
     nop
    cmp/pz  r6
    bt      5f
    neg     r0, r0
5:  mov.l   @r15+, r6
    mov.l   @r15+, r5
    mov.l   @r15+, r4
    lds.l   @r15+, pr
    rts
     nop
