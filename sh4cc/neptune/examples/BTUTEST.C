/* BTUTEST [real]: does the SH7305 bytecode translation unit (BTU) work?  Runs a few JVM bytecodes in the hardware. */
#include <stdio.h>

static unsigned long BTU = 0xFF280000UL;      /* the SH7305 BTU */
#define HAS44(b) ((b) == 0xFF280000UL)
#define MSTPCR2  0xA4150038UL
#define W(a) (*(volatile unsigned long *)(a))

extern void btu_run(void *ctx);
extern void ocb_line(void *p);
/* the unit reads code and handler table from memory: write the operand cache back and invalidate the I-cache lines (as cpjvm-rs sync_code) */
static void sync_code(void *p, int n)
{
    unsigned long a = (unsigned long)p & ~31UL, e = (unsigned long)p + n;
    for (; a < e; a += 32) ocb_line((void *)a);
}
extern void btu_trap(void);
extern void btu_event(void);
static unsigned long ctx[9], table[257], stack[16], locals[4];
static unsigned char code[16];
static void btu_go(void *c) { sync_code(code, sizeof code); sync_code(table, sizeof table); btu_run(c); }

int main(int argc, char **argv)
{
    int i;
    printf("start\n"); fflush(stdout);
    unsigned long ctl;
    int stage = argc > 1 ? argv[1][0] - '0' : 9;   /* "btutest 1": registers only; 2: + enable; 9: run */
    printf("BTU at %08lx\n", BTU); fflush(stdout);
    printf("MSTPCR2 = %08lx\n", W(MSTPCR2)); fflush(stdout);
    W(MSTPCR2) = W(MSTPCR2) & ~0x80000000UL;
    if (stage < 1) return 0;
    W(BTU + 0x00) = 0;
    W(BTU + 0x04) = 0x000EDCBAUL;
    W(BTU + 0x08) = 0x7198UL;
    W(BTU + 0x0C) = 2;
    W(BTU + 0x10) = 1;
    W(BTU + 0x14) = 0;
    if (HAS44(BTU)) { W(BTU + 0x44) = 0x0000FFCCUL; W(BTU + 0x48) = 0xCFCDCECBUL; }
    W(BTU + 0x18) = 200000UL;
    W(BTU + 0x00) = 0xC0000040UL;
    printf("regs written\n"); fflush(stdout);
    ctl = W(BTU);
    printf("control %08lx cfg %08lx\n", ctl, W(BTU + 4)); fflush(stdout);
    if (ctl != 0xC0000040UL) { printf("BTU not present\n"); return 1; }
    for (i = 0; i < 257; i++) table[i] = (unsigned long)btu_trap;
    table[0] = (unsigned long)btu_event;
    /* iconst_2, iconst_3, iadd, bipush 7, imul, then invokevirtual (software) */
    code[0] = 0x05; code[1] = 0x06; code[2] = 0x60; code[3] = 0x10; code[4] = 7; code[5] = 0x68;
    code[6] = 0xB6; code[7] = 0; code[8] = 9;
    ctx[0] = (unsigned long)code;
    ctx[1] = (unsigned long)locals;
    ctx[2] = (unsigned long)stack;
    ctx[3] = (unsigned long)&table[1];
    ctx[4] = 0;
    ctx[8] = 2;
    if (stage < 3) return 0;
    printf("running\n"); fflush(stdout);
    btu_go(ctx);
    printf("kind %lu  r0 %08lx  pc %08lx (code+%ld)  sp %08lx (+%ld words)\n", ctx[8], ctx[5], ctx[6],
           (long)(ctx[6] - (unsigned long)code), ctx[7], (long)((ctx[7] - (unsigned long)stack) / 4));
    printf("stack[0] = %ld  (expect 35 = (2+3)*7)\n", (long)stack[0]); fflush(stdout);
    W(BTU) = 0;
    return 0;
}

/* ctx: 0 entry, 4 locals, 8 sp, 12 table, 16 r10, 20 out r0, 24 out r11, 28 out r13, 32 kind (0 trap, 1 event, 2 fell through) */
__asm__ void btu_run(void *ctx)
{
    "        mov.l r8,@-r15"
    "        mov.l r9,@-r15"
    "        mov.l r10,@-r15"
    "        mov.l r11,@-r15"
    "        mov.l r12,@-r15"
    "        mov.l r13,@-r15"
    "        mov.l r14,@-r15"
    "        sts.l pr,@-r15"
    "        stc.l gbr,@-r15"
    "        stc sr,r0"
    "        mov.l r0,@-r15"
    "        ldc r4,gbr"
    "        or #0xF0,r0"
    "        mov #1,r1"
    "        shll8 r1"
    "        shll2 r1"
    "        shll2 r1"
    "        or r1,r0"
    "        ldc r0,sr"
    "        mov.l @(4,r4),r14"
    "        mov.l @(8,r4),r13"
    "        mov.l @(12,r4),r12"
    "        mov.l @(16,r4),r10"
    "        mov.l @r4,r1"
    "        .data.w 0x413B"
    "        nop"
    "        mov #2,r0"
    "        mov.l r0,@(32,gbr)"
    "        mov.l @r15+,r0"
    "        ldc r0,sr"
    "        ldc.l @r15+,gbr"
    "        lds.l @r15+,pr"
    "        mov.l @r15+,r14"
    "        mov.l @r15+,r13"
    "        mov.l @r15+,r12"
    "        mov.l @r15+,r11"
    "        mov.l @r15+,r10"
    "        mov.l @r15+,r9"
    "        mov.l @r15+,r8"
    "        rts"
    "        nop"
}
__asm__ void btu_trap(void)
{
    "        mov.l r0,@(20,gbr)"
    "        mov r11,r0"
    "        mov.l r0,@(24,gbr)"
    "        mov r13,r0"
    "        mov.l r0,@(28,gbr)"
    "        mov #0,r0"
    "        mov.l r0,@(32,gbr)"
    "        mov.l @r15+,r0"
    "        ldc r0,sr"
    "        ldc.l @r15+,gbr"
    "        lds.l @r15+,pr"
    "        mov.l @r15+,r14"
    "        mov.l @r15+,r13"
    "        mov.l @r15+,r12"
    "        mov.l @r15+,r11"
    "        mov.l @r15+,r10"
    "        mov.l @r15+,r9"
    "        mov.l @r15+,r8"
    "        rts"
    "        nop"
}
__asm__ void btu_event(void)
{
    "        mov.l r0,@(20,gbr)"
    "        mov r11,r0"
    "        mov.l r0,@(24,gbr)"
    "        mov r13,r0"
    "        mov.l r0,@(28,gbr)"
    "        mov #1,r0"
    "        mov.l r0,@(32,gbr)"
    "        mov.l @r15+,r0"
    "        ldc r0,sr"
    "        ldc.l @r15+,gbr"
    "        lds.l @r15+,pr"
    "        mov.l @r15+,r14"
    "        mov.l @r15+,r13"
    "        mov.l @r15+,r12"
    "        mov.l @r15+,r11"
    "        mov.l @r15+,r10"
    "        mov.l @r15+,r9"
    "        mov.l @r15+,r8"
    "        rts"
    "        nop"
}


__asm__ void ocb_line(void *p)
{
    "        ocbwb @r4"
    "        icbi @r4"
    "        rts"
    "        nop"
}
