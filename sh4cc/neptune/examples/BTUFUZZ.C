/* BTUFUZZ (from BTUTEST): checks the int and long ALU opcodes of the BTU against C arithmetic [real]: does the SH7305 bytecode translation unit (BTU) work?  Runs a few JVM bytecodes in the hardware. */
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
static unsigned long fake[1200];
static long vals[24] = {0, 1, -1, 2, -2, 3, 7, 31, 32, 33, 255, 256, 65535, 65536, 100000, -100000, 0x7FFFFFFF, 0x80000000, 0x12345678, 0x9ABCDEF0, 40, 64, 39, 2560};

static int run1(int op, long a, long b, int nargs, long *res)
{
    int i;
    code[0] = op; code[1] = 0xB1; code[2] = 0xB1;
    for (i = 0; i < 16; i++) stack[i] = 0xDEAD0000UL + i;
    if (nargs == 1) { stack[0] = a; } else { stack[0] = a; stack[1] = b; }
    for (i = 0; i < 8; i++) locals[i] = i;
    ctx[0] = (unsigned long)code; ctx[1] = (unsigned long)locals; ctx[2] = (unsigned long)&stack[nargs];
    ctx[3] = (unsigned long)&table[1]; ctx[4] = 0; ctx[5] = ctx[6] = ctx[7] = 0; ctx[8] = 2;
    W(BTU + 0x18) = 200000UL;
    btu_go(ctx);
    if (ctx[8] == 1) return 2;                                    /* event */
    if (ctx[8] != 0 || ctx[6] != (unsigned long)code + 1 || ctx[7] != (unsigned long)&stack[1]) return 1;
    *res = (long)stack[0];
    return 0;
}

static int bad[256], tested[256];
static void check(int op, const char *name, long a, long b, long want, int nargs)
{
    long got = 0;
    int r = run1(op, a, b, nargs, &got);
    tested[op]++;
    if (r || got != want) {
        if (bad[op]++ < 2) printf("%s(%ld,%ld): want %ld got %ld%s\n", name, a, b, want, got, r == 1 ? " (trap)" : r == 2 ? " (event)" : "");
    }
}


/* run code[] with the given stack; returns the exit pc offset, -1 on anything but a trap; ndone words left on the stack */
static int runc(long *st, int nst, int *nleft)
{
    int i;
    for (i = 0; i < 16; i++) stack[i] = 0xDEAD0000UL + i;
    for (i = 0; i < nst; i++) stack[i] = st[i];
    for (i = 0; i < 8; i++) locals[i] = 100 + i;
    ctx[0] = (unsigned long)code; ctx[1] = (unsigned long)locals; ctx[2] = (unsigned long)&stack[nst];
    ctx[3] = (unsigned long)&table[1]; ctx[4] = 0; ctx[5] = ctx[6] = ctx[7] = 0; ctx[8] = 2;
    W(BTU + 0x18) = 200000UL;
    btu_go(ctx);
    if (ctx[8] != 0) return -1;
    *nleft = (int)((ctx[7] - (unsigned long)stack) / 4);
    return (int)(ctx[6] - (unsigned long)code);
}
static void fuzz2(void)
{
    int bad2 = 0, n2 = 0, i, j, op, k;
    long st[4];
    for (i = 0; i < 24; i++) for (j = 0; j < 24; j++) {
        long a = vals[i], b = vals[j];
        for (op = 153; op <= 166; op++) {
            int taken, want, left, got, two = op >= 159 && op <= 164;
            code[0] = op; code[1] = 0; code[2] = 5; code[3] = 0xB1; code[4] = 0; code[5] = 0xB1;
            if (op >= 165) continue;                                  /* if_acmp: same thing, skipped */
            if (two) { st[0] = a; st[1] = b; } else st[0] = a;
            switch (op) {
            case 153: taken = a == 0; break;  case 154: taken = a != 0; break;  case 155: taken = a < 0; break;
            case 156: taken = a >= 0; break;  case 157: taken = a > 0; break;   case 158: taken = a <= 0; break;
            case 159: taken = a == b; break;  case 160: taken = a != b; break;  case 161: taken = a < b; break;
            case 162: taken = a >= b; break;  case 163: taken = a > b; break;   default: taken = a <= b; break;
            }
            want = taken ? 5 : 3;
            got = runc(st, two ? 2 : 1, &left);
            n2++;
            if (got != want || left != 0) { if (bad2++ < 6) printf("if %d (%ld,%ld): want pc %d got %d left %d\n", op, a, b, want, got, left); }
        }
    }
    for (k = 0; k < 8; k++) for (i = -3; i < 4; i++) {
        long st0[1];
        int left, got;
        code[0] = 132; code[1] = k; code[2] = (unsigned char)i; code[3] = 0xB1;
        got = runc(st0, 0, &left); n2++;
        if (got != 3 || locals[k] != (unsigned long)(100 + k + i)) { if (bad2++ < 6) printf("iinc %d %d: got pc %d val %ld\n", k, i, got, (long)locals[k]); }
    }
    for (k = 0; k < 8; k++) {
        long st0[1];
        int left, got;
        code[0] = 21; code[1] = k; code[2] = 0xB1;                    /* iload k */
        got = runc(st0, 0, &left); n2++;
        if (got != 2 || left != 1 || stack[0] != (unsigned long)(100 + k)) { if (bad2++ < 6) printf("iload %d: pc %d left %d v %ld\n", k, got, left, (long)stack[0]); }
        code[0] = 54; code[1] = k; code[2] = 0xB1;                    /* istore k */
        st0[0] = 777;
        got = runc(st0, 1, &left); n2++;
        if (got != 2 || left != 0 || locals[k] != 777) { if (bad2++ < 6) printf("istore %d: pc %d left %d v %ld\n", k, got, left, (long)locals[k]); }
        if (k < 4) {
            code[0] = 26 + k; code[1] = 0xB1;                         /* iload_k */
            got = runc(st0, 0, &left); n2++;
            if (got != 1 || left != 1 || stack[0] != (unsigned long)(100 + k)) { if (bad2++ < 6) printf("iload_%d: pc %d left %d v %ld\n", k, got, left, (long)stack[0]); }
            code[0] = 59 + k; code[1] = 0xB1;                         /* istore_k */
            st0[0] = 555;
            got = runc(st0, 1, &left); n2++;
            if (got != 1 || left != 0 || locals[k] != 555) { if (bad2++ < 6) printf("istore_%d: pc %d left %d v %ld\n", k, got, left, (long)locals[k]); }
        }
    }
    {   /* constants: iconst_m1..5 (2..8), bipush (16), sipush (17) */
        long st0[1];
        int left, got, v;
        for (op = 2; op <= 8; op++) {
            code[0] = op; code[1] = 0xB1;
            got = runc(st0, 0, &left); n2++;
            if (got != 1 || left != 1 || (long)stack[0] != op - 3) { if (bad2++ < 6) printf("iconst op %d: pc %d left %d v %ld\n", op, got, left, (long)stack[0]); }
        }
        for (v = -128; v < 128; v += 51) {
            code[0] = 16; code[1] = (unsigned char)v; code[2] = 0xB1;
            got = runc(st0, 0, &left); n2++;
            if (got != 2 || left != 1 || (long)stack[0] != v) { if (bad2++ < 6) printf("bipush %d: pc %d left %d v %ld\n", v, got, left, (long)stack[0]); }
            code[0] = 17; code[1] = (unsigned char)(v >> 8); code[2] = (unsigned char)v; code[3] = 0xB1;
            got = runc(st0, 0, &left); n2++;
            if (got != 3 || left != 1) { if (bad2++ < 6) printf("sipush %d: pc %d left %d v %ld\n", v, got, left, (long)stack[0]); }
        }
    }
    {   /* every opcode the unit hands back: the stack must be as it was (3 words) and the exit at the opcode itself */
        long st3[3];
        int left, got, o2, nb = 0;
        fake[0] = 0; fake[1] = 16;                 /* the words are valid references: on silicon the unit may run opcodes the model hands back (getfield, instanceof ...) and would read 33 as an address */
        st3[0] = (long)fake; st3[1] = (long)fake; st3[2] = (long)fake;
        printf("handed back with a changed stack:");
        for (o2 = 0; o2 < 256; o2++) {
            if (o2 == 0xB1 || (o2 >= 0xAA && o2 <= 0xB0) || o2 == 0xC4 || o2 == 0xBA || o2 == 0xBE || (o2 >= 0x2e && o2 <= 0x35) || (o2 >= 0x4f && o2 <= 0x56)) continue;
            code[0] = o2; code[1] = 0; code[2] = 0; code[3] = 0xB1;
            got = runc(st3, 3, &left);
            {
                long sv[2];
                int l2, g2;
                unsigned char sc[4];
                sv[0] = 11; sv[1] = 22;
                sc[0] = code[0]; sc[1] = code[1]; sc[2] = code[2]; sc[3] = code[3];
                code[0] = 89; code[1] = 0xB1;
                g2 = runc(sv, 2, &l2);
                code[0] = sc[0]; code[1] = sc[1]; code[2] = sc[2]; code[3] = sc[3];
                if (g2 != 1 || l2 != 3) { printf(" [after op %d the unit stopped running dup]", o2); break; }
            }
            if (got == 0 && left != 3) { printf(" %d(%d)", o2, left); nb++; }
        }
        printf("  [%d]\n", nb);
    }
    {   /* stack ops: dup, dup_x1, swap, pop, pop2, dup2 on [A B] */
        long st2[2];
        int left, got;
        st2[0] = 11; st2[1] = 22;
        code[0] = 89; code[1] = 0xB1; got = runc(st2, 2, &left); n2++;
        if (got != 1 || left != 3 || stack[0] != 11 || stack[1] != 22 || stack[2] != 22) { if (bad2++ < 6) printf("dup: left %d %ld %ld %ld\n", left, (long)stack[0], (long)stack[1], (long)stack[2]); }
        code[0] = 90; got = runc(st2, 2, &left); n2++;
        if (got != 1 || left != 3 || stack[0] != 22 || stack[1] != 11 || stack[2] != 22) { if (bad2++ < 6) printf("dup_x1: left %d %ld %ld %ld\n", left, (long)stack[0], (long)stack[1], (long)stack[2]); }
        code[0] = 95; got = runc(st2, 2, &left); n2++;
        if (got != 1 || left != 2 || stack[0] != 22 || stack[1] != 11) { if (bad2++ < 6) printf("swap: left %d %ld %ld\n", left, (long)stack[0], (long)stack[1]); }
        code[0] = 87; got = runc(st2, 2, &left); n2++;
        if (got != 1 || left != 1 || stack[0] != 11) { if (bad2++ < 6) printf("pop: left %d\n", left); }
        code[0] = 92; got = runc(st2, 2, &left); n2++;
        if (got != 1 || left != 4 || stack[2] != 11 || stack[3] != 22) { if (bad2++ < 6) printf("dup2: left %d\n", left); }
    }
    {   /* arrays: iaload / iastore in range, and the exits for index == length, -1 and a null array */
        static unsigned long arr[40];
        long st3[3];
        int left, got, ix;
        arr[0] = 0; arr[1] = 10;                                      /* class, length 10; payload at +8 */
        for (ix = 0; ix < 10; ix++) arr[2 + ix] = 1000 + ix;
        for (ix = 0; ix < 10; ix++) {
            code[0] = 46; code[1] = 0xB1;
            st3[0] = (long)arr; st3[1] = ix;
            got = runc(st3, 2, &left); n2++;
            if (got != 1 || left != 1 || stack[0] != (unsigned long)(1000 + ix)) { if (bad2++ < 6) printf("iaload [%d]: pc %d left %d v %ld\n", ix, got, left, (long)stack[0]); }
            code[0] = 79;
            st3[0] = (long)arr; st3[1] = ix; st3[2] = 5000 + ix;
            got = runc(st3, 3, &left); n2++;
            if (got != 1 || left != 0 || arr[2 + ix] != (unsigned long)(5000 + ix)) { if (bad2++ < 6) printf("iastore [%d]: pc %d left %d v %ld\n", ix, got, left, (long)arr[2 + ix]); }
            arr[2 + ix] = 1000 + ix;
        }
        arr[12] = 0x77777777UL; arr[13] = 0x77777777UL;
        for (ix = 0; ix < 3; ix++) {
            int idx = ix == 0 ? 10 : ix == 1 ? -1 : 1000;
            code[0] = 79;
            st3[0] = (long)arr; st3[1] = idx; st3[2] = 1;
            got = runc(st3, 3, &left); n2++;
            if (got != 0 || arr[12] != 0x77777777UL || arr[13] != 0x77777777UL) { if (bad2++ < 6) printf("iastore OOB [%d]: pc %d (want trap at 0), arr[12]=%lx\n", idx, got, arr[12]); }
        }
    }
    {   /* sequences that end in an opcode the unit hands back: what is in the stack below? (found by -btucheck2: a word below the top was zeroed) */
        static unsigned char seqs[][8] = {
            {29, 46, 0xB1}, {29, 29, 96, 46, 0xB1}, {29, 21, 5, 96, 46, 0xB1}, {29, 21, 5, 96, 180, 0, 0, 0xB1},
            {21, 3, 21, 5, 96, 46, 0xB1}, {16, 7, 29, 96, 46, 0xB1}, {26, 27, 96, 46, 0xB1}, {26, 27, 96, 180, 0, 0, 0xB1}, {26, 27, 100, 46, 0xB1}, {26, 27, 116, 46, 0xB1}
        };
        long st3[3];
        int left, got, q, k, bad3 = 0;
        for (q = 0; q < (int)(sizeof(seqs) / sizeof(seqs[0])); q++) {
            for (k = 0; k < 8; k++) code[k] = seqs[q][k];
            fake[0] = 0; fake[1] = 1000; st3[0] = 0x11111111; st3[1] = 0x22222222; st3[2] = (long)fake;
            got = runc(st3, 3, &left);
            printf("seq %d (op0 %d): exit pc %d left %d [fake %lx] stack %lx %lx %lx %lx %lx\n", q, seqs[q][0], got, left, (unsigned long)fake, stack[0], stack[1], stack[2], stack[3], stack[4]);
        }
    }
    {   /* locals contiguous with the stack and max_locals 0 (R14 == stack base), as in a static method without locals */
        long z[1];
        int left, got, k;
        for (k = 0; k < 4; k++) {
            code[0] = 154; code[1] = 0; code[2] = 5; code[3] = 18; code[4] = 0; code[5] = 0xB1;
            z[0] = k & 1;
            runc(z, 1, &left);
            { int i; for (i = 0; i < 16; i++) stack[i] = 0xDEAD0000UL + i; stack[0] = z[0]; }
            ctx[0] = (unsigned long)code; ctx[1] = (unsigned long)stack; ctx[2] = (unsigned long)&stack[1];
            ctx[3] = (unsigned long)&table[1]; ctx[4] = 0; ctx[5] = ctx[6] = ctx[7] = 0; ctx[8] = 2;
            W(BTU + 0x18) = 200000UL;
            btu_go(ctx);
            printf("ifne contiguous v=%ld: kind %lu pc +%ld sp %ld (want %s)\n", z[0], ctx[8], (long)(ctx[6] - (unsigned long)code), (long)((ctx[7] - (unsigned long)stack) / 4), z[0] ? "+5 sp 0" : "+3 sp 0");
        }
    }
    printf("flow, locals, stack, arrays: %d checks, %d bad\n", n2, bad2);
}

int main(void)
{
    int i, j, n = 24, op;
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
    for (i = 0; i < n; i++) {
        long a = vals[i];
        check(116, "ineg", a, 0, -a, 1);
        check(145, "i2b", a, 0, (long)(signed char)a, 1);
        check(146, "i2c", a, 0, (long)(unsigned short)a, 1);
        check(147, "i2s", a, 0, (long)(short)a, 1);
        for (j = 0; j < n; j++) {
            long b = vals[j];
            unsigned ua = (unsigned)a, ub = (unsigned)b;
            check(96, "iadd", a, b, (long)(ua + ub), 2);
            check(100, "isub", a, b, (long)(ua - ub), 2);
            check(104, "imul", a, b, (long)(ua * ub), 2);
            if (b != 0 && !(a == (long)0x80000000 && b == -1)) {
                check(108, "idiv", a, b, a / b, 2);
                check(112, "irem", a, b, a % b, 2);
            }
            check(120, "ishl", a, b, (long)(ua << (b & 31)), 2);
            check(122, "ishr", a, b, (long)((int)a >> (b & 31)), 2);
            check(124, "iushr", a, b, (long)(ua >> (b & 31)), 2);
            check(126, "iand", a, b, a & b, 2);
            check(128, "ior", a, b, a | b, 2);
            check(130, "ixor", a, b, a ^ b, 2);
        }
    }
    printf("int ALU against C: ");
    for (op = 0; op < 256; op++) if (tested[op]) printf("%d:%s ", op, bad[op] ? "BAD" : "ok");
    printf("\n");
    fuzz2();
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
