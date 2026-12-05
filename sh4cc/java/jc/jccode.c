/* jccode.c: bytecode emission with stack-depth tracking, labels and fixups */
#include "jc2.h"

CFrame *F;
static signed char delta[256];
static int delta_ready;
static void dr(int a, int b, int d) { int i; for (i = a; i <= b; i++) delta[i] = (signed char)d; }
static void init_delta(void)
{
    if (delta_ready) return;
    delta_ready = 1;
    dr(1, 1, 1); dr(2, 8, 1); dr(9, 10, 2); dr(11, 13, 1); dr(14, 15, 2); dr(16, 19, 1); dr(20, 20, 2);
    dr(21, 21, 1); dr(22, 22, 2); dr(23, 23, 1); dr(24, 24, 2); dr(25, 25, 1);
    dr(26, 29, 1); dr(30, 33, 2); dr(34, 37, 1); dr(38, 41, 2); dr(42, 45, 1);
    dr(46, 46, -1); dr(47, 47, 0); dr(48, 48, -1); dr(49, 49, 0); dr(50, 53, -1);
    dr(54, 54, -1); dr(55, 55, -2); dr(56, 56, -1); dr(57, 57, -2); dr(58, 58, -1);
    dr(59, 62, -1); dr(63, 66, -2); dr(67, 70, -1); dr(71, 74, -2); dr(75, 78, -1);
    dr(79, 79, -3); dr(80, 80, -4); dr(81, 81, -3); dr(82, 82, -4); dr(83, 86, -3);
    dr(87, 87, -1); dr(88, 88, -2); dr(89, 91, 1); dr(92, 94, 2); dr(95, 95, 0);
    { int b; for (b = 96; b <= 115; b += 4) { dr(b, b, -1); dr(b + 1, b + 1, -2); dr(b + 2, b + 2, -1); dr(b + 3, b + 3, -2); } }
    dr(116, 119, 0); dr(120, 125, -1); dr(126, 126, -1); dr(127, 127, -2); dr(128, 128, -1); dr(129, 129, -2); dr(130, 130, -1); dr(131, 131, -2);
    dr(132, 132, 0);
    dr(133, 133, 1); dr(134, 134, 0); dr(135, 135, 1); dr(136, 136, -1); dr(137, 137, -1); dr(138, 138, 0);
    dr(139, 139, 0); dr(140, 140, 1); dr(141, 141, 1); dr(142, 142, -1); dr(143, 143, 0); dr(144, 144, -1);
    dr(145, 147, 0); dr(148, 148, -3); dr(149, 150, -1); dr(151, 152, -3);
    dr(153, 158, -1); dr(159, 166, -2); dr(167, 167, 0); dr(170, 171, -1);
    dr(172, 172, -1); dr(173, 173, -2); dr(174, 174, -1); dr(175, 175, -2); dr(176, 176, -1); dr(177, 177, 0);
    dr(187, 187, 1); dr(188, 190, 0); dr(191, 191, -1); dr(192, 193, 0); dr(194, 195, -1); dr(198, 199, -1);
}
void code_stack(int d)
{
    Code *c = &F->code;
    c->depth += d;
    if (c->depth > c->maxdepth) c->maxdepth = c->depth;
    if (c->depth < 0) c->depth = 0;      /* unreachable code can underflow in our bookkeeping */
}
static void bump(int op)
{
    init_delta();
    code_stack(delta[op]);
}
void emit(int op)
{
    buf_u1(&F->code.b, op);
    bump(op);
    if ((op >= 172 && op <= 177) || op == 191 || op == 167) F->code.reach = 0;
}
void emit_b(int op, int arg) { buf_u1(&F->code.b, op); buf_u1(&F->code.b, arg); bump(op); }
void emit_s(int op, int arg) { buf_u1(&F->code.b, op); buf_u2(&F->code.b, arg); bump(op); }
void emit_cp(int op, int idx)
{
    if (op == 18) {                       /* ldc: narrow or wide */
        if (idx < 256) emit_b(18, idx); else emit_s(19, idx);
    } else emit_s(op, idx);
}
void emit_local(int op, int slot)         /* op: 21..25 loads, 54..58 stores */
{
    int base = op >= 54 ? 54 : 21;
    int k = op - base;                    /* 0 i 1 l 2 f 3 d 4 a */
    int sb = base == 21 ? 26 : 59;
    if (slot < 4) { buf_u1(&F->code.b, sb + k * 4 + slot); bump(sb + k * 4 + slot); }
    else if (slot < 256) emit_b(op, slot);
    else { buf_u1(&F->code.b, 196); buf_u1(&F->code.b, op); buf_u2(&F->code.b, slot); bump(op); }
    if (slot + (k == 1 || k == 3 ? 2 : 1) > F->maxslot) F->maxslot = slot + (k == 1 || k == 3 ? 2 : 1);
}
void emit_iinc(int slot, int v)
{
    if (slot < 256 && v >= -128 && v <= 127) { buf_u1(&F->code.b, 132); buf_u1(&F->code.b, slot); buf_u1(&F->code.b, v); }
    else { buf_u1(&F->code.b, 196); buf_u1(&F->code.b, 132); buf_u2(&F->code.b, slot); buf_u2(&F->code.b, v); }
}
int desc_argslots(const char *d)
{
    int n = 0;
    d++;
    while (*d != ')') {
        if (*d == 'J' || *d == 'D') { n += 2; d++; }
        else if (*d == 'L') { n++; while (*d != ';') d++; d++; }
        else if (*d == '[') { n++; while (*d == '[') d++; if (*d == 'L') while (*d != ';') d++; d++; }
        else { n++; d++; }
    }
    return n;
}
int desc_retslots(const char *d)
{
    d = strchr(d, ')') + 1;
    return *d == 'V' ? 0 : (*d == 'J' || *d == 'D') ? 2 : 1;
}
void emit_field(int op, Cls *owner, const char *name, Type *t)
{
    int idx = oc_field(F->oc, owner->name, name, ty_desc(t));
    int sl = ty_slots(t);
    buf_u1(&F->code.b, op); buf_u2(&F->code.b, idx);
    if (op == 178) code_stack(sl);                 /* getstatic */
    else if (op == 179) code_stack(-sl);
    else if (op == 180) code_stack(sl - 1);
    else code_stack(-sl - 1);
}
void emit_invoke(int op, const char *owner, const char *name, const char *desc)
{
    int iface = (op == 185);
    int idx = oc_method(F->oc, owner, name, desc, iface);
    int as = desc_argslots(desc);
    buf_u1(&F->code.b, op); buf_u2(&F->code.b, idx);
    if (iface) { buf_u1(&F->code.b, as + 1); buf_u1(&F->code.b, 0); }
    code_stack(-as - (op == 184 ? 0 : 1));
    code_stack(desc_retslots(desc));
}
Label *new_label(void)
{
    Label *l = (Label *)jc_alloc(sizeof(Label));
    l->pos = -1;
    l->depth = -1;
    return l;
}
static void add_fix(Label *l, int from, int at, int size)
{
    if (l->nfix * 3 + 3 > l->capfix) {
        int nc = l->capfix ? l->capfix * 2 : 12, i;
        int *nf = (int *)jc_alloc(nc * (int)sizeof(int));
        for (i = 0; i < l->nfix * 3; i++) nf[i] = l->fix[i];
        l->fix = nf; l->capfix = nc;
    }
    l->fix[l->nfix * 3] = from; l->fix[l->nfix * 3 + 1] = at; l->fix[l->nfix * 3 + 2] = size;
    l->nfix++;
}
static void patch(Label *l, int from, int at, int size)
{
    int off = l->pos - from;
    if (size == 2) {
        if (off < -32768 || off > 32767) { jc_error(F->line, "method too large (branch distance)"); off = 0; }
        buf_set2(&F->code.b, at, off & 0xffff);
    } else buf_set4(&F->code.b, at, off);
}
void emit_jump(int op, Label *l)
{
    int from = PC;
    buf_u1(&F->code.b, op);
    bump(op);
    if (l->depth < 0 || F->code.reach) l->depth = F->code.depth;
    if (l->pos >= 0) { buf_u2(&F->code.b, 0); patch(l, from, from + 1, 2); }
    else { buf_u2(&F->code.b, 0); add_fix(l, from, from + 1, 2); }
    if (op == 167) F->code.reach = 0;
}
void place(Label *l)
{
    int i;
    l->pos = PC;
    for (i = 0; i < l->nfix; i++) patch(l, l->fix[i * 3], l->fix[i * 3 + 1], l->fix[i * 3 + 2]);
    if (!F->code.reach && l->nfix) { F->code.reach = 1; if (l->depth >= 0) F->code.depth = l->depth; }
    else if (F->code.reach && l->depth < 0) l->depth = F->code.depth;
}
void emit_iconst(int v)
{
    if (v >= -1 && v <= 5) emit(3 + v);
    else if (v >= -128 && v <= 127) emit_b(16, v);
    else if (v >= -32768 && v <= 32767) emit_s(17, v);
    else emit_cp(18, oc_int(F->oc, v));
}
void emit_lconst(int hi, int lo)
{
    if (hi == 0 && (lo == 0 || lo == 1)) emit(9 + lo);
    else { int i = oc_long(F->oc, hi, lo); emit_s(20, i); }
}
void emit_fconst(int bits)
{
    if (bits == 0) emit(11);
    else if (bits == 0x3f800000) emit(12);
    else if (bits == 0x40000000) emit(13);
    else emit_cp(18, oc_float(F->oc, bits));
}
void emit_dconst(int hi, int lo)
{
    if (hi == 0 && lo == 0) emit(14);
    else if (hi == 0x3ff00000 && lo == 0) emit(15);
    else emit_s(20, oc_double(F->oc, hi, lo));
}
void emit_sconst(const char *s) { emit_cp(18, oc_string(F->oc, s)); }
void set_line(int line)
{
    Code *c = &F->code;
    if (line <= 0 || line == c->lastline) return;
    c->lastline = line;
    buf_u2(&c->ln, PC); buf_u2(&c->ln, line); c->nln++;
    F->line = line;
}
void add_catch(int start, int end, int handler, int type)
{
    if (start >= end) return;
    buf_u2(&F->code.exc, start); buf_u2(&F->code.exc, end); buf_u2(&F->code.exc, handler); buf_u2(&F->code.exc, type);
    F->code.nexc++;
}
void emit_tableswitch(int lo, int hi, Label **t, Label *dflt)
{
    int from = PC, i;
    buf_u1(&F->code.b, 170); bump(170);
    while (PC & 3) buf_u1(&F->code.b, 0);
    if (dflt->depth < 0) dflt->depth = F->code.depth;
    add_fix(dflt, from, PC, 4); buf_u4(&F->code.b, 0);
    buf_u4(&F->code.b, lo); buf_u4(&F->code.b, hi);
    for (i = 0; i <= hi - lo; i++) { if (t[i]->depth < 0) t[i]->depth = F->code.depth; add_fix(t[i], from, PC, 4); buf_u4(&F->code.b, 0); }
    F->code.reach = 0;
}
void emit_lookupswitch(int n, int *keys, Label **t, Label *dflt)
{
    int from = PC, i;
    buf_u1(&F->code.b, 171); bump(171);
    while (PC & 3) buf_u1(&F->code.b, 0);
    if (dflt->depth < 0) dflt->depth = F->code.depth;
    add_fix(dflt, from, PC, 4); buf_u4(&F->code.b, 0);
    buf_u4(&F->code.b, n);
    for (i = 0; i < n; i++) { buf_u4(&F->code.b, keys[i]); if (t[i]->depth < 0) t[i]->depth = F->code.depth; add_fix(t[i], from, PC, 4); buf_u4(&F->code.b, 0); }
    F->code.reach = 0;
}
void frame_begin(Cls *c, Mth *m, int isstatic)
{
    memset(F, 0, sizeof(CFrame));
    F->cls = c; F->mth = m; F->isstatic = isstatic;
    F->oc = c->out;
    F->code.reach = 1;
    F->nextslot = isstatic ? 0 : 1;
    F->maxslot = F->nextslot;
}
int alloc_slots(int n)
{
    int s = F->nextslot;
    F->nextslot += n;
    if (F->nextslot > F->maxslot) F->maxslot = F->nextslot;
    return s;
}
Local *new_local(const char *name, Type *t)
{
    Local *l = (Local *)jc_alloc(sizeof(Local));
    l->name = (char *)name; l->type = t; l->frame = F;
    l->slot = alloc_slots(ty_slots(t));
    l->next = F->locals;
    F->locals = l;
    return l;
}
