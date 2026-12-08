/* BTUPROBE (from BTUTEST) [real]: does the SH7305 bytecode translation unit (BTU) work?  Runs a few JVM bytecodes in the hardware. */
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
static unsigned long ctx[9], table[257], stack[16], locals[8];
static unsigned char code[16];
static void btu_go(void *c) { sync_code(code, sizeof code); sync_code(table, sizeof table); btu_run(c); }
static unsigned long fake[24];

int main(void)
{
    int op, i, n = 0;
    W(MSTPCR2) = W(MSTPCR2) & ~0x80000000UL;
    W(BTU + 0x00) = 0;
    W(BTU + 0x04) = 0x000EDCBAUL;
    W(BTU + 0x08) = 0x7198UL;
    W(BTU + 0x0C) = 2;
    W(BTU + 0x10) = 1;
    W(BTU + 0x14) = 0;
    W(BTU + 0x44) = 0x0000FFCCUL;
    W(BTU + 0x48) = 0xCFCDCECBUL;
    W(BTU + 0x18) = 200000UL;
    W(BTU + 0x00) = 0xC0000040UL;
    for (i = 0; i < 257; i++) table[i] = (unsigned long)btu_trap;
    table[0] = (unsigned long)btu_event;
    printf("opcodes the BTU runs itself (probe):\n");
    for (op = 0; op < 256; op++) {
        int k, pass;
        if (op == 0xBE) continue;
        if (op == 0xB1 || (op >= 0xAA && op <= 0xB0) || op == 0xC4 || op == 0xBA) continue;
        code[0] = op; code[1] = 0; code[2] = 4; code[3] = 0; code[4] = 0xB1; code[5] = 0; code[6] = 0; code[7] = 0xB1;
        for (pass = (op >= 0x2e && op <= 0x35) ? 1 : 0; pass < ((op >= 0x2e && op <= 0x35) ? 2 : 1); pass++) {
            for (i = 0; i < 16; i++) stack[i] = 0x100 + i;
            fake[0] = 0; fake[1] = 16;
            if (pass == 0) { stack[1] = (unsigned long)fake; stack[2] = 1; stack[3] = 2; }
            else { stack[2] = (unsigned long)fake; stack[3] = 1; }
            for (i = 0; i < 8; i++) locals[i] = i;
            ctx[0] = (unsigned long)code; ctx[1] = (unsigned long)locals; ctx[2] = (unsigned long)&stack[4];
            ctx[3] = (unsigned long)&table[1]; ctx[4] = 0; ctx[5] = ctx[6] = ctx[7] = 0; ctx[8] = 2;
            btu_go(ctx);
            if (!(ctx[8] == 0 && ctx[6] == (unsigned long)code)) break;
        }
        k = (int)ctx[8];
        if (k == 0 && ctx[6] == (unsigned long)code) continue;       /* trapped at the opcode itself */
        printf("%d%s ", op, k == 1 ? "e" : k == 2 ? "f" : "");
        n++;
    }
    printf("\n%d opcodes\n", n);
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
