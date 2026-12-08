/* jbtu.c: SH7305 bytecode translation unit (BTU) glue for the SH4JVM (J_BTU build only).
 * The unit runs the JVM instructions it implements (constants, loads and stores, int and long ALU, branches, word arrays ...) straight from the
 * class file code; for any other opcode it jumps to table[op] with R11 at that opcode, R13 = next free stack word, R14 = locals.  The interpreter
 * executes that one instruction and enters the unit again.  Needs the object model of jvm.h (J_BTU: reference = address, length at +4, payload at +8).
 * The asm functions are at the end of the file: the entry of a program is its first function. */
#include "jvm.h"
#include <stdio.h>
#include <string.h>
#undef malloc
#undef free
#undef realloc

#define BTU      0xFF280000UL
#define MSTPCR2  0xA4150038UL
#define W(a) (*(volatile unsigned long *)(a))

/* ctx: 0 entry, 4 locals, 8 sp, 12 table, 16 r10, 20 out r0, 24 out r11, 28 out r13, 32 kind (0 trap, 1 event, 2 fell through) */
static unsigned long ctx[9], table_s[257], *table = table_s;
static unsigned long saved[10];
static int btu_up;
unsigned char btu_skip[256];
/* The arena: kernel pages answered as P1 addresses.  The MMU of NTOS refills its TLB in software, the unit cannot take a miss (the run restarts from its
 * entry with half the effects done), and P1 never goes through the TLB.  First fit, 8 byte header (size, used). */
extern int NtQuerySystemInformation(unsigned long cls, void *buf, unsigned long len, unsigned long *ret);
static unsigned char *ar_base;
static unsigned long ar_size, ar_pages;
int btu_arena(long bytes)
{
    unsigned long u[2];
    long b;
    for (b = bytes; b >= 262144L; b -= b / 4) {
        u[0] = (unsigned long)((b + 4095) / 4096); u[1] = 0;
        NtQuerySystemInformation(102, u, 8, 0);
        if (u[1]) {
            ar_base = (unsigned char *)u[1]; ar_pages = u[0]; ar_size = u[0] * 4096UL;
            *(unsigned long *)ar_base = ar_size; *(unsigned long *)(ar_base + 4) = 0;
            return 1;
        }
    }
    return 0;
}
void *btu_alloc(int n)
{
    unsigned long need = ((unsigned long)(n > 0 ? n : 1) + 7 + 8) & ~7UL;
    unsigned char *p;
    if (!ar_base) return malloc(n > 0 ? n : 1);
    for (p = ar_base; p < ar_base + ar_size; p += *(unsigned long *)p) {
        unsigned long sz = *(unsigned long *)p;
        if (*(unsigned long *)(p + 4)) continue;
        while (p + sz < ar_base + ar_size && !*(unsigned long *)(p + sz + 4)) sz += *(unsigned long *)(p + sz);
        *(unsigned long *)p = sz;
        if (sz >= need) {
            if (sz - need >= 16) { *(unsigned long *)(p + need) = sz - need; *(unsigned long *)(p + need + 4) = 0; *(unsigned long *)p = need; }
            *(unsigned long *)(p + 4) = 1;
            return p + 8;
        }
    }
    return malloc(n > 0 ? n : 1);
}
void btu_free(void *q)
{
    if (!q) return;
    if (ar_base && (unsigned char *)q > ar_base && (unsigned char *)q < ar_base + ar_size) *(unsigned long *)((unsigned char *)q - 4) = 0;
    else free(q);
}
void *btu_realloc(void *q, int n)
{
    unsigned char *c = (unsigned char *)q, *r;
    unsigned long old;
    if (!q) return btu_alloc(n);
    if (!(ar_base && c > ar_base && c < ar_base + ar_size)) return realloc(q, n);
    old = *(unsigned long *)(c - 8) - 8;
    if ((unsigned long)n <= old) return q;
    r = (unsigned char *)btu_alloc(n);
    if (r) { memcpy(r, c, old); btu_free(q); }
    return r;
}
int btu_arena_up(void) { return ar_base != 0; }
int btu_noskip, btu_check, btu_touch = 1;
unsigned long btu_cd = 200000UL;
void btu_set_cd(int n) { btu_cd = (unsigned long)n; }
void btu_set_touch(int n) { btu_touch = n; }
/* The MMU of NTOS is software refilled and the unit cannot take a TLB miss (the access is lost and the unit leaves with a half-done opcode).
 * So before every entry the arrays the frame refers to - and, for reference arrays, the arrays they hold - are read once per page. */
static void touch_obj(JVM *vm, int r, int depth)
{
    volatile char *p;
    Obj *o;
    int sz, off, i;
    if (!r || !vm_obj_live(vm, r)) return;
    o = (Obj *)r;
    sz = OSIZE(o);
    if (sz <= 0) return;
    p = (volatile char *)r;
    for (off = 0; off < sz; off += 4096) p[off] = p[off];       /* a write, so the entry is dirty: the unit cannot take an initial-page-write either */
    p[sz - 1] = p[sz - 1];
    if (depth > 0 && o->len > 0 && o->cls && (o->cls->etype == 'L' || o->cls->etype == '['))
        for (i = 0; i < o->len && i < 512; i++) touch_obj(vm, o->d[i], depth - 1);
}
void btu_touch_range(const void *p, int bytes, int wr)
{
    volatile const char *q = (volatile const char *)p;
    int off;
    for (off = 0; off < bytes; off += 4096) { if (wr) ((volatile char *)q)[off] = q[off]; else (void)q[off]; }
    if (wr) ((volatile char *)q)[bytes - 1] = q[bytes - 1]; else (void)q[bytes - 1];
    (void)*(volatile unsigned long *)&table[0];
    (void)*(volatile unsigned long *)&table[256];
}
void btu_touch_frame(JVM *vm, int *loc, int *sp)
{
    int *q;
    for (q = loc; q < sp; q++) if (*q) touch_obj(vm, *q, 1);
}
void btu_set_check(int n) { btu_check = n; }
void btu_set_noskip(int n) { btu_noskip = n; }
static int btu_trace, btu_trace_on;
static unsigned long ring[32][6];
static int rpos;
void btu_dump(void)
{
    int i;
    if (!btu_trace_on) return;
    for (i = rpos - 9; i < rpos; i++) if (i >= 0) printf("  ent pc %08lx exit %+ld op %lu sp %+ld r0 %lx\n", ring[i & 31][0], (long)ring[i & 31][4], ring[i & 31][2], (long)ring[i & 31][3], ring[i & 31][5]);
}
void btu_set_trace(int n) { if (n < 0) { btu_trace_on = 1; n = 0; } btu_trace = n; }
unsigned long btu_nenter, btu_nevent, btu_cnt, btu_nmiss;
int btu_missed;
static unsigned long tlb_count(void)
{
    unsigned long n = 0;
    NtQuerySystemInformation(100, &n, 4, 0);
    return n;
}
unsigned long btu_trapops[256];
extern void btu_enter(void *c);
/* The unit reads bytecode and the handler table from memory, not through the CPU caches: write the operand cache back and invalidate the I-cache lines (cpjvm-rs sync_code). */
extern void btu_ocb(void *p);
void btu_sync(const void *p, int len)
{
    unsigned long a = (unsigned long)p & ~31UL, end = (unsigned long)p + len;
    for (; a < end; a += 32) btu_ocb((void *)a);
}
/* Opcodes the unit gets wrong on silicon (floating point, jsr/ret): cpjvm-rs default_force_sw.  A method that has one never enters the unit. */
static const unsigned char force_sw[] = { 0x62,0x63,0x66,0x67,0x6A,0x6B,0x6E,0x6F,0x72,0x73,0x76,0x77,0x86,0x87,0x89,0x8A,0x8B,0x8C,0x8D,0x8E,0x8F,0x90,0x95,0x96,0x97,0x98,0xA8,0xA9,0xC9 };
static int op_len(const unsigned char *c, int pc)
{
    int op = c[pc], a;
    if (op == 0x10 || op == 0x12 || (op >= 0x15 && op <= 0x19) || (op >= 0x36 && op <= 0x3A) || op == 0xA9 || op == 0xBC) return 2;
    if (op == 0x11 || op == 0x13 || op == 0x14 || op == 0x84 || (op >= 0x99 && op <= 0xA8) || (op >= 0xB2 && op <= 0xB8) || op == 0xBB || op == 0xBD || op == 0xC0 || op == 0xC1 || op == 0xC6 || op == 0xC7) return 3;
    if (op == 0xB9 || op == 0xBA || op == 0xC8 || op == 0xC9) return 5;
    if (op == 0xC5) return 4;
    if (op == 0xC4) return c[pc + 1] == 0x84 ? 6 : 4;
    if (op == 0xAA) { a = (pc + 4) & ~3; return a + 12 + 4 * ((((long)c[a+8]<<24|c[a+9]<<16|c[a+10]<<8|c[a+11]) - ((long)c[a+4]<<24|c[a+5]<<16|c[a+6]<<8|c[a+7])) + 1) - pc; }
    if (op == 0xAB) { a = (pc + 4) & ~3; return a + 8 + 8 * (long)((long)c[a+4]<<24|c[a+5]<<16|c[a+6]<<8|c[a+7]) - pc; }
    return 1;
}
int btu_method_ok(const unsigned char *c, int len)
{
    int pc = 0, i;
    while (pc < len) {
        for (i = 0; i < (int)sizeof force_sw; i++) if (c[pc] == force_sw[i]) return 0;
        pc += op_len(c, pc);
    }
    return 1;
}
extern void btu_trap(void);
extern void btu_event(void);

int btu_run(const unsigned char *pc, int *loc, int *sp, const unsigned char **npc, int **nsp, int *info)
{
    ctx[0] = (unsigned long)pc;
    ctx[1] = (unsigned long)loc;
    ctx[2] = (unsigned long)sp;
    ctx[3] = (unsigned long)&table[1];
    ctx[4] = 0;
    ctx[8] = 2;
    W(BTU + 0x18) = btu_cd;                         /* reload the countdown: once it runs out the unit leaves at every instruction */
    btu_enter(ctx);
    btu_cnt = btu_cd - W(BTU + 0x1C);
    btu_nenter++;
    *npc = (const unsigned char *)ctx[6];
    *nsp = (int *)ctx[7];
    *info = (int)ctx[5];
    ring[rpos & 31][0] = (unsigned long)pc; ring[rpos & 31][1] = ctx[6]; ring[rpos & 31][2] = ctx[8] == 2 ? 255 : *(const unsigned char *)ctx[6];
    ring[rpos & 31][3] = (unsigned long)((int *)ctx[7] - sp); ring[rpos & 31][4] = (unsigned long)((const unsigned char *)ctx[6] - pc); ring[rpos & 31][5] = ctx[5];
    rpos++;
    if (btu_trace > 0) { btu_trace--; printf("BTU enter n=%lu -> kind %d at +%d op %d r0=%lx sp %+d\n", btu_cnt, (int)ctx[8], (int)((const unsigned char *)ctx[6] - pc), ctx[8] == 2 ? -1 : *(const unsigned char *)ctx[6], ctx[5], (int)(((int *)ctx[7]) - sp)); }
    if (ctx[8] == 0) btu_trapops[**npc]++;
    else if (ctx[8] == 1) btu_nevent++;
    return (int)ctx[8];
}

int btu_init(void)
{
    static unsigned char test[8];
    static unsigned long stk[8], loc[2];
    int i;
    const unsigned char *np;
    int *nsp, info, k;
    saved[0] = W(MSTPCR2);
    W(MSTPCR2) = saved[0] & ~0x80000000UL;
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
    if (W(BTU) != 0xC0000040UL || W(BTU + 4) != 0x000EDCBAUL) { W(BTU) = 0; W(MSTPCR2) = saved[0]; return 0; }
    if (ar_base) { table = (unsigned long *)btu_alloc(257 * 4); btu_touch = 0; }
    for (i = 0; i < 257; i++) table[i] = (unsigned long)btu_trap;
    table[0] = (unsigned long)btu_event;
    test[0] = 0x05; test[1] = 0x06; test[2] = 0x60; test[3] = 0xB1;       /* iconst_2 iconst_3 iadd return */
    btu_up = 1;
    btu_sync(test, sizeof test); btu_sync(table, 257 * 4);
    k = btu_run(test, (int *)loc, (int *)stk, &np, &nsp, &info);
    if (k != 0 || np != test + 3 || nsp != (int *)stk + 1 || stk[0] != 5) { btu_shutdown(); return 0; }
    btu_nenter = 0;
    return 1;
}

unsigned long btu_stat(int i) { return i == 0 ? btu_nenter : i == 1 ? btu_nevent : i == 1000 ? btu_nmiss : btu_trapops[i & 255]; }

void btu_shutdown(void)
{
    /* the arena is kept: the VM may still be using it; the kernel takes the pages back when the process ends */
    W(BTU) = 0;
    W(MSTPCR2) = saved[0];
    btu_up = 0;
}

__asm__ void btu_ocb(void *p)
{
    "        ocbwb @r4"
    "        icbi @r4"
    "        rts"
    "        nop"
}
__asm__ void btu_enter(void *c)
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
