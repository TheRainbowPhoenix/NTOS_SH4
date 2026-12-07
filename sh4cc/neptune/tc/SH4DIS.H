/* SH4DIS.H: the SH4 instruction decoder shared by OBJDUMP and the on-device debugger (DBG).
 * The includer provides  static void fmtlabel(char *dst, u32 a)  (a branch or literal target as text) and the types u32. */
static void fmtlabel(char *dst, u32 a);
static const char *rn[16] = { "r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15" };
static char out[160];

static int sx8(u32 v) { return (int)(signed char)v; }
static long sx12(u32 v) { return (v & 0x800) ? (long)v - 0x1000 : (long)v; }

/* what the pc-relative operand of op at address a refers to: 0 none, else the target address and size */
static int pcrel(u32 op, u32 a, u32 *t, char *kind)
{
    u32 hi = op >> 12;
    if (hi == 0xD) { *t = ((a + 4) & ~3UL) + (op & 0xFF) * 4; *kind = 'l'; return 1; }
    if (hi == 0x9) { *t = a + 4 + (op & 0xFF) * 2; *kind = 'w'; return 1; }
    if (hi == 0xC && ((op >> 8) & 15) == 7) { *t = ((a + 4) & ~3UL) + (op & 0xFF) * 4; *kind = 'l'; return 1; }          /* mova */
    if (hi == 0xA || hi == 0xB) { *t = a + 4 + (u32)(sx12(op & 0xFFF) * 2); *kind = 'b'; return 1; }
    if (hi == 0x8) {
        u32 sub = (op >> 8) & 15;
        if (sub == 9 || sub == 11 || sub == 13 || sub == 15) { *t = a + 4 + (u32)(sx8(op & 0xFF) * 2); *kind = 'b'; return 1; }
    }
    return 0;
}
static void dis(u32 op, u32 a)
{
    u32 n = (op >> 8) & 15, m = (op >> 4) & 15, d = op & 15, i8 = op & 255;
    char lab[80];
    u32 t;
    char k;
    out[0] = 0;
    switch (op >> 12) {
    case 0x0:
        switch (op & 15) {
        case 2:
            if (m == 0) sprintf(out, "stc sr,%s", rn[n]); else if (m == 1) sprintf(out, "stc gbr,%s", rn[n]); else if (m == 2) sprintf(out, "stc vbr,%s", rn[n]);
            else if (m == 3) sprintf(out, "stc ssr,%s", rn[n]); else if (m == 4) sprintf(out, "stc spc,%s", rn[n]); else if (m & 8) sprintf(out, "stc r%lu_bank,%s", m & 7, rn[n]);
            else sprintf(out, ".word 0x%04lx", op);
            return;
        case 3:
            if (m == 0) sprintf(out, "bsrf %s", rn[n]); else if (m == 2) sprintf(out, "braf %s", rn[n]); else if (m == 8) sprintf(out, "pref @%s", rn[n]);
            else if (m == 9) sprintf(out, "ocbi @%s", rn[n]); else if (m == 10) sprintf(out, "ocbp @%s", rn[n]); else if (m == 11) sprintf(out, "ocbwb @%s", rn[n]);
            else if (m == 12) sprintf(out, "movca.l r0,@%s", rn[n]); else sprintf(out, ".word 0x%04lx", op);
            return;
        case 4: sprintf(out, "mov.b %s,@(r0,%s)", rn[m], rn[n]); return;
        case 5: sprintf(out, "mov.w %s,@(r0,%s)", rn[m], rn[n]); return;
        case 6: sprintf(out, "mov.l %s,@(r0,%s)", rn[m], rn[n]); return;
        case 7: sprintf(out, "mul.l %s,%s", rn[m], rn[n]); return;
        case 8:
            if (op == 0x0008) strcpy(out, "clrt"); else if (op == 0x0018) strcpy(out, "sett"); else if (op == 0x0028) strcpy(out, "clrmac");
            else if (op == 0x0038) strcpy(out, "ldtlb"); else if (op == 0x0048) strcpy(out, "clrs"); else if (op == 0x0058) strcpy(out, "sets"); else sprintf(out, ".word 0x%04lx", op);
            return;
        case 9:
            if (op == 0x0009) strcpy(out, "nop"); else if (op == 0x0019) strcpy(out, "div0u"); else if (m == 2) sprintf(out, "movt %s", rn[n]); else sprintf(out, ".word 0x%04lx", op);
            return;
        case 10:
            if (m == 0) sprintf(out, "sts mach,%s", rn[n]); else if (m == 1) sprintf(out, "sts macl,%s", rn[n]); else if (m == 2) sprintf(out, "sts pr,%s", rn[n]);
            else if (m == 5) sprintf(out, "sts fpul,%s", rn[n]); else if (m == 6) sprintf(out, "sts fpscr,%s", rn[n]); else sprintf(out, ".word 0x%04lx", op);
            return;
        case 11:
            if (op == 0x000B) strcpy(out, "rts"); else if (op == 0x001B) strcpy(out, "sleep"); else if (op == 0x002B) strcpy(out, "rte"); else sprintf(out, ".word 0x%04lx", op);
            return;
        case 12: sprintf(out, "mov.b @(r0,%s),%s", rn[m], rn[n]); return;
        case 13: sprintf(out, "mov.w @(r0,%s),%s", rn[m], rn[n]); return;
        case 14: sprintf(out, "mov.l @(r0,%s),%s", rn[m], rn[n]); return;
        case 15: sprintf(out, "mac.l @%s+,@%s+", rn[m], rn[n]); return;
        }
        sprintf(out, ".word 0x%04lx", op);
        return;
    case 0x1: sprintf(out, "mov.l %s,@(%lu,%s)", rn[m], d * 4, rn[n]); return;
    case 0x2: {
        static const char *f[16] = { "mov.b %s,@%s", "mov.w %s,@%s", "mov.l %s,@%s", 0, "mov.b %s,@-%s", "mov.w %s,@-%s", "mov.l %s,@-%s", "div0s %s,%s",
                                     "tst %s,%s", "and %s,%s", "xor %s,%s", "or %s,%s", "cmp/str %s,%s", "xtrct %s,%s", "mulu.w %s,%s", "muls.w %s,%s" };
        if (f[d]) sprintf(out, f[d], rn[m], rn[n]); else sprintf(out, ".word 0x%04lx", op);
        return;
    }
    case 0x3: {
        static const char *f[16] = { "cmp/eq", "?", "cmp/hs", "cmp/ge", "div1", "dmulu.l", "cmp/hi", "cmp/gt", "sub", "?", "subc", "subv", "add", "dmuls.l", "addc", "addv" };
        if (f[d][0] == '?') sprintf(out, ".word 0x%04lx", op); else sprintf(out, "%s %s,%s", f[d], rn[m], rn[n]);
        return;
    }
    case 0x4:
        switch (i8) {
        case 0x00: sprintf(out, "shll %s", rn[n]); return; case 0x01: sprintf(out, "shlr %s", rn[n]); return;
        case 0x02: sprintf(out, "sts.l mach,@-%s", rn[n]); return; case 0x03: sprintf(out, "stc.l sr,@-%s", rn[n]); return;
        case 0x04: sprintf(out, "rotl %s", rn[n]); return; case 0x05: sprintf(out, "rotr %s", rn[n]); return;
        case 0x06: sprintf(out, "lds.l @%s+,mach", rn[n]); return; case 0x07: sprintf(out, "ldc.l @%s+,sr", rn[n]); return;
        case 0x08: sprintf(out, "shll2 %s", rn[n]); return; case 0x09: sprintf(out, "shlr2 %s", rn[n]); return;
        case 0x0A: sprintf(out, "lds %s,mach", rn[n]); return; case 0x0B: sprintf(out, "jsr @%s", rn[n]); return;
        case 0x0E: sprintf(out, "ldc %s,sr", rn[n]); return;
        case 0x10: sprintf(out, "dt %s", rn[n]); return; case 0x11: sprintf(out, "cmp/pz %s", rn[n]); return;
        case 0x12: sprintf(out, "sts.l macl,@-%s", rn[n]); return; case 0x13: sprintf(out, "stc.l gbr,@-%s", rn[n]); return;
        case 0x15: sprintf(out, "cmp/pl %s", rn[n]); return;
        case 0x16: sprintf(out, "lds.l @%s+,macl", rn[n]); return; case 0x17: sprintf(out, "ldc.l @%s+,gbr", rn[n]); return;
        case 0x18: sprintf(out, "shll8 %s", rn[n]); return; case 0x19: sprintf(out, "shlr8 %s", rn[n]); return;
        case 0x1A: sprintf(out, "lds %s,macl", rn[n]); return; case 0x1B: sprintf(out, "tas.b @%s", rn[n]); return;
        case 0x1E: sprintf(out, "ldc %s,gbr", rn[n]); return;
        case 0x20: sprintf(out, "shal %s", rn[n]); return; case 0x21: sprintf(out, "shar %s", rn[n]); return;
        case 0x22: sprintf(out, "sts.l pr,@-%s", rn[n]); return; case 0x23: sprintf(out, "stc.l vbr,@-%s", rn[n]); return;
        case 0x24: sprintf(out, "rotcl %s", rn[n]); return; case 0x25: sprintf(out, "rotcr %s", rn[n]); return;
        case 0x26: sprintf(out, "lds.l @%s+,pr", rn[n]); return; case 0x27: sprintf(out, "ldc.l @%s+,vbr", rn[n]); return;
        case 0x28: sprintf(out, "shll16 %s", rn[n]); return; case 0x29: sprintf(out, "shlr16 %s", rn[n]); return;
        case 0x2A: sprintf(out, "lds %s,pr", rn[n]); return; case 0x2B: sprintf(out, "jmp @%s", rn[n]); return;
        case 0x2E: sprintf(out, "ldc %s,vbr", rn[n]); return;
        case 0x52: sprintf(out, "sts.l fpul,@-%s", rn[n]); return; case 0x56: sprintf(out, "lds.l @%s+,fpul", rn[n]); return;
        case 0x5A: sprintf(out, "lds %s,fpul", rn[n]); return;
        case 0x62: sprintf(out, "sts.l fpscr,@-%s", rn[n]); return; case 0x66: sprintf(out, "lds.l @%s+,fpscr", rn[n]); return;
        case 0x6A: sprintf(out, "lds %s,fpscr", rn[n]); return;
        }
        if (d == 0xC) sprintf(out, "shad %s,%s", rn[m], rn[n]);
        else if (d == 0xD) sprintf(out, "shld %s,%s", rn[m], rn[n]);
        else if (d == 0xF) sprintf(out, "mac.w @%s+,@%s+", rn[m], rn[n]);
        else sprintf(out, ".word 0x%04lx", op);
        return;
    case 0x5: sprintf(out, "mov.l @(%lu,%s),%s", d * 4, rn[m], rn[n]); return;
    case 0x6: {
        static const char *f[16] = { "mov.b @%s,%s", "mov.w @%s,%s", "mov.l @%s,%s", "mov %s,%s", "mov.b @%s+,%s", "mov.w @%s+,%s", "mov.l @%s+,%s", "not %s,%s",
                                     "swap.b %s,%s", "swap.w %s,%s", "negc %s,%s", "neg %s,%s", "extu.b %s,%s", "extu.w %s,%s", "exts.b %s,%s", "exts.w %s,%s" };
        sprintf(out, f[d], rn[m], rn[n]);
        return;
    }
    case 0x7: sprintf(out, "add #%d,%s", sx8(i8), rn[n]); return;
    case 0x8:
        switch (n) {
        case 0: sprintf(out, "mov.b r0,@(%lu,%s)", d, rn[m]); return;
        case 1: sprintf(out, "mov.w r0,@(%lu,%s)", d * 2, rn[m]); return;
        case 4: sprintf(out, "mov.b @(%lu,%s),r0", d, rn[m]); return;
        case 5: sprintf(out, "mov.w @(%lu,%s),r0", d * 2, rn[m]); return;
        case 8: sprintf(out, "cmp/eq #%d,r0", sx8(i8)); return;
        case 9: case 11: case 13: case 15:
            pcrel(op, a, &t, &k); fmtlabel(lab, t);
            sprintf(out, "%s %s", n == 9 ? "bt" : n == 11 ? "bf" : n == 13 ? "bt/s" : "bf/s", lab);
            return;
        }
        sprintf(out, ".word 0x%04lx", op);
        return;
    case 0x9: pcrel(op, a, &t, &k); sprintf(out, "mov.w @(0x%lx,pc),%s", (unsigned long)t, rn[n]); return;
    case 0xA: case 0xB: pcrel(op, a, &t, &k); fmtlabel(lab, t); sprintf(out, "%s %s", (op >> 12) == 0xA ? "bra" : "bsr", lab); return;
    case 0xC:
        switch (n) {
        case 0: sprintf(out, "mov.b r0,@(%lu,gbr)", i8); return; case 1: sprintf(out, "mov.w r0,@(%lu,gbr)", i8 * 2); return;
        case 2: sprintf(out, "mov.l r0,@(%lu,gbr)", i8 * 4); return; case 3: sprintf(out, "trapa #%lu", i8); return;
        case 4: sprintf(out, "mov.b @(%lu,gbr),r0", i8); return; case 5: sprintf(out, "mov.w @(%lu,gbr),r0", i8 * 2); return;
        case 6: sprintf(out, "mov.l @(%lu,gbr),r0", i8 * 4); return;
        case 7: pcrel(op, a, &t, &k); sprintf(out, "mova @(0x%lx,pc),r0", (unsigned long)t); return;
        case 8: sprintf(out, "tst #%lu,r0", i8); return; case 9: sprintf(out, "and #%lu,r0", i8); return;
        case 10: sprintf(out, "xor #%lu,r0", i8); return; case 11: sprintf(out, "or #%lu,r0", i8); return;
        case 12: sprintf(out, "tst.b #%lu,@(r0,gbr)", i8); return; case 13: sprintf(out, "and.b #%lu,@(r0,gbr)", i8); return;
        case 14: sprintf(out, "xor.b #%lu,@(r0,gbr)", i8); return; case 15: sprintf(out, "or.b #%lu,@(r0,gbr)", i8); return;
        }
        return;
    case 0xD: pcrel(op, a, &t, &k); sprintf(out, "mov.l @(0x%lx,pc),%s", (unsigned long)t, rn[n]); return;
    case 0xE: sprintf(out, "mov #%d,%s", sx8(i8), rn[n]); return;
    case 0xF: {
        static const char *f[16] = { "fadd", "fsub", "fmul", "fdiv", "fcmp/eq", "fcmp/gt" };
        if (d < 6) { sprintf(out, "%s fr%lu,fr%lu", f[d], m, n); return; }
        if (d == 6) { sprintf(out, "fmov.s @(r0,%s),fr%lu", rn[m], n); return; }
        if (d == 7) { sprintf(out, "fmov.s fr%lu,@(r0,%s)", m, rn[n]); return; }
        if (d == 8) { sprintf(out, "fmov.s @%s,fr%lu", rn[m], n); return; }
        if (d == 9) { sprintf(out, "fmov.s @%s+,fr%lu", rn[m], n); return; }
        if (d == 10) { sprintf(out, "fmov.s fr%lu,@%s", m, rn[n]); return; }
        if (d == 11) { sprintf(out, "fmov.s fr%lu,@-%s", m, rn[n]); return; }
        if (d == 12) { sprintf(out, "fmov fr%lu,fr%lu", m, n); return; }
        if (d == 14) { sprintf(out, "fmac fr0,fr%lu,fr%lu", m, n); return; }
        if (d == 13) {
            static const char *g[16] = { "fsts fpul,fr%lu", "flds fr%lu,fpul", "float fpul,fr%lu", "ftrc fr%lu,fpul", "fneg fr%lu", "fabs fr%lu", "fsqrt fr%lu", "fsrra fr%lu",
                                         "fldi0 fr%lu", "fldi1 fr%lu", "fcnvsd fpul,dr%lu", "fcnvds dr%lu,fpul", 0, 0, 0, 0 };
            if (g[m]) { sprintf(out, g[m], n); return; }
        }
        sprintf(out, ".word 0x%04lx", op);
        return;
    }
    }
}
static int is_branch(u32 op)
{
    u32 hi = op >> 12;
    if (hi == 0xA || hi == 0xB) return 1;
    if (hi == 0x8) { u32 s = (op >> 8) & 15; return s == 9 || s == 11 || s == 13 || s == 15; }
    if (hi == 0x4 && ((op & 0xF0FF) == 0x400B || (op & 0xF0FF) == 0x402B)) return 1;                  /* jsr, jmp */
    if (op == 0x000B || op == 0x002B) return 1;                                                       /* rts, rte */
    if (hi == 0x0 && ((op & 0xF0FF) == 0x0003 || (op & 0xF0FF) == 0x0023)) return 1;                  /* bsrf, braf */
    return 0;
}
static int has_delay(u32 op)
{
    u32 hi = op >> 12;
    if (hi == 0xA || hi == 0xB) return 1;
    if (hi == 0x8) { u32 s = (op >> 8) & 15; return s == 13 || s == 15; }
    if (hi == 0x4 && ((op & 0xF0FF) == 0x400B || (op & 0xF0FF) == 0x402B)) return 1;
    if (op == 0x000B || op == 0x002B) return 1;
    if (hi == 0x0 && ((op & 0xF0FF) == 0x0003 || (op & 0xF0FF) == 0x0023)) return 1;
    return 0;
}

