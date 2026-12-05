/* jcconst.c: compile-time constant folding (Java semantics, via the VM long/float/double helpers) */
#include "jc2.h"

static int is_intlike(char k) { return k == 'Z' || k == 'B' || k == 'C' || k == 'S' || k == 'I'; }
static void getv(Node *n, int *v) { v[0] = n->cv0; v[1] = n->cv1; }
static void setv(Node *n, Type *t, int *v)
{
    n->isconst = 1; n->ty = t; n->cv0 = v[0]; n->cv1 = (t->kind == 'J' || t->kind == 'D') ? v[1] : 0;
}
static void seti(Node *n, Type *t, int v) { n->isconst = 1; n->ty = t; n->cv0 = v; n->cv1 = 0; }

void const_from_lit(Node *n)
{
    n->isconst = 1;
    switch (n->op) {
    case L_INT: n->ty = ty_prim('I'); n->cv0 = n->ival; break;
    case L_LONG: n->ty = ty_prim('J'); n->cv0 = n->ival; n->cv1 = n->ival2; break;
    case L_FLOAT: n->ty = ty_prim('F'); n->cv0 = n->ival; break;
    case L_DOUBLE: n->ty = ty_prim('D'); n->cv0 = n->ival; n->cv1 = n->ival2; break;
    case L_CHAR: n->ty = ty_prim('C'); n->cv0 = n->ival; break;
    case L_BOOL: n->ty = ty_prim('Z'); n->cv0 = n->ival; break;
    case L_STRING: n->ty = ty_string(); n->cstr = n->name ? n->name : ""; break;
    default: n->isconst = 0; n->ty = ty_null();
    }
}
/* convert constant value v of type from to type to (both primitive) */
static void convert(int *v, char from, char to)
{
    int out[2];
    if (from == to) return;
    if (is_intlike(from)) {
        int i = v[0];
        switch (to) {
        case 'B': v[0] = (signed char)i; return;
        case 'S': v[0] = (short)i; return;
        case 'C': v[0] = i & 0xffff; return;
        case 'I': v[0] = i; return;
        case 'J': l_fromint(out, i); break;
        case 'F': out[0] = f_fromint(i); out[1] = 0; break;
        case 'D': d_fromint(out, i); break;
        default: return;
        }
    } else if (from == 'J') {
        switch (to) {
        case 'B': v[0] = (signed char)v[1]; return;
        case 'S': v[0] = (short)v[1]; return;
        case 'C': v[0] = v[1] & 0xffff; return;
        case 'I': v[0] = v[1]; return;
        case 'F': f_fromlong(v, out); out[1] = 0; break;
        case 'D': d_fromlong(out, v); break;
        default: return;
        }
    } else if (from == 'F') {
        int fb = v[0];
        switch (to) {
        case 'B': v[0] = (signed char)f_toint(fb); return;
        case 'S': v[0] = (short)f_toint(fb); return;
        case 'C': v[0] = f_toint(fb) & 0xffff; return;
        case 'I': v[0] = f_toint(fb); return;
        case 'J': f_tolong(fb, out); break;
        case 'D': d_fromfloat(out, fb); break;
        default: return;
        }
    } else {                                                 /* D */
        switch (to) {
        case 'B': v[0] = (signed char)d_toint(v); return;
        case 'S': v[0] = (short)d_toint(v); return;
        case 'C': v[0] = d_toint(v) & 0xffff; return;
        case 'I': v[0] = d_toint(v); return;
        case 'J': d_tolong(v, out); break;
        case 'F': out[0] = d_tofloat(v); out[1] = 0; break;
        default: return;
        }
    }
    v[0] = out[0]; v[1] = out[1];
}
void const_convert(Node *n, Type *to)
{
    int v[2];
    getv(n, v);
    convert(v, n->ty->kind, to->kind);
    setv(n, to, v);
}
void fold_cast(Node *n, Type *to)                  /* n = N_CAST with constant operand b */
{
    Node *e = n->b;
    if (!e->isconst) return;
    if (ty_isstring(to) && ty_isstring(e->ty)) { n->isconst = 1; n->ty = to; n->cstr = e->cstr; return; }
    if (!ty_isprim(to) || !ty_isprim(e->ty)) return;
    if ((to->kind == 'Z') != (e->ty->kind == 'Z')) return;
    n->cv0 = e->cv0; n->cv1 = e->cv1; n->ty = e->ty;
    if (to->kind != 'Z') const_convert(n, to);
    n->isconst = 1; n->ty = to;
}
static char *ltoa_s(int *l)
{
    char buf[40];
    int i = 39, neg = 0, t[2], ten[2], z[2];
    buf[i] = 0;
    t[0] = l[0]; t[1] = l[1];
    z[0] = 0; z[1] = 0;
    l_fromint(ten, 10);
    if (l_cmp(t, z) == 0) return "0";
    if (l_cmp(t, z) < 0) {
        neg = 1;
        if (t[0] == (int)0x80000000 && t[1] == 0) return "-9223372036854775808";
        l_neg(t);
    }
    while (l_cmp(t, z) > 0) {
        int r[2];
        r[0] = t[0]; r[1] = t[1];
        l_rem(r, ten);
        buf[--i] = (char)('0' + r[1]);
        l_div(t, ten);
    }
    if (neg) buf[--i] = '-';
    return jc_strdup(buf + i);
}
static char *const_str(Node *n)
{
    char buf[400];
    Type *t = n->ty;
    if (ty_isstring(t)) return n->cstr;
    switch (t->kind) {
    case 'Z': return n->cv0 ? "true" : "false";
    case 'C': {
        int c = n->cv0, k = 0;
        if (c < 0x80) buf[k++] = (char)c;
        else if (c < 0x800) { buf[k++] = (char)(0xC0 | (c >> 6)); buf[k++] = (char)(0x80 | (c & 63)); }
        else { buf[k++] = (char)(0xE0 | (c >> 12)); buf[k++] = (char)(0x80 | ((c >> 6) & 63)); buf[k++] = (char)(0x80 | (c & 63)); }
        buf[k] = 0;
        if (c == 0) return "\xC0\x80";
        return jc_strdup(buf);
    }
    case 'J': { int v[2]; getv(n, v); return ltoa_s(v); }
    case 'F': fmt_float(n->cv0, buf); return jc_strdup(buf);
    case 'D': { int v[2]; getv(n, v); fmt_double(v, buf); return jc_strdup(buf); }
    default: sprintf(buf, "%d", n->cv0); return jc_strdup(buf);
    }
}
static Type *promote2(Type *a, Type *b)
{
    char x = a->kind, y = b->kind;
    if (x == 'D' || y == 'D') return ty_prim('D');
    if (x == 'F' || y == 'F') return ty_prim('F');
    if (x == 'J' || y == 'J') return ty_prim('J');
    return ty_prim('I');
}
static int fold_cmp(Node *n, Type *pt, int *x, int *y)         /* returns 1 if folded as boolean */
{
    int r, op = n->op;
    if (pt->kind == 'I') r = x[0] < y[0] ? -1 : x[0] > y[0];
    else if (pt->kind == 'J') r = l_cmp(x, y);
    else if (pt->kind == 'F') r = f_cmp(x[0], y[0], 2);
    else r = d_cmp(x, y, 2);
    switch (op) {
    case '<': seti(n, ty_prim('Z'), r == -1); break;
    case '>': seti(n, ty_prim('Z'), r == 1); break;
    case TK_LE: seti(n, ty_prim('Z'), r == -1 || r == 0); break;
    case TK_GE: seti(n, ty_prim('Z'), r == 1 || r == 0); break;
    case TK_EQ: seti(n, ty_prim('Z'), r == 0); break;
    case TK_NE: seti(n, ty_prim('Z'), r != 0); break;
    default: return 0;
    }
    return 1;
}
static void fold_arith(Node *n, Type *pt, int *x, int *y)
{
    int op = n->op, r[2], sh;
    char k = pt->kind;
    r[0] = x[0]; r[1] = x[1];
    if (k == 'I') {
        int a = x[0], b = y[0];
        switch (op) {
        case '+': a = (int)((unsigned)a + (unsigned)b); break;
        case '-': a = (int)((unsigned)a - (unsigned)b); break;
        case '*': a = (int)((unsigned)a * (unsigned)b); break;
        case '/': if (b == 0) return; a = (b == -1) ? (int)(0u - (unsigned)a) : a / b; break;
        case '%': if (b == 0) return; a = (b == -1) ? 0 : a % b; break;
        case '&': a &= b; break;
        case '|': a |= b; break;
        case '^': a ^= b; break;
        default: return;
        }
        seti(n, pt, a);
        return;
    }
    if (k == 'J') {
        switch (op) {
        case '+': l_add(r, y); break;
        case '-': l_sub(r, y); break;
        case '*': l_mul(r, y); break;
        case '/': if (l_div(r, y)) return; break;
        case '%': if (l_rem(r, y)) return; break;
        case '&': l_and(r, y); break;
        case '|': l_or(r, y); break;
        case '^': l_xor(r, y); break;
        default: return;
        }
        setv(n, pt, r);
        return;
    }
    (void)sh;
    if (k == 'F') {
        if (op != '+' && op != '-' && op != '*' && op != '/' && op != '%') return;
        r[0] = f_arith(op, x[0], y[0]); r[1] = 0;
        setv(n, pt, r);
        return;
    }
    switch (op) {
    case '+': d_add(r, y); break;
    case '-': d_sub(r, y); break;
    case '*': d_mul(r, y); break;
    case '/': d_div(r, y); break;
    case '%': d_rem(r, y); break;
    default: return;
    }
    setv(n, pt, r);
}
static void fold_shift(Node *n)
{
    Node *a = n->a, *b = n->b;
    int cnt = (b->ty->kind == 'J') ? b->cv1 : b->cv0;
    Type *lt = a->ty->kind == 'J' ? ty_prim('J') : ty_prim('I');
    if (lt->kind == 'I') {
        int v = a->cv0;
        cnt &= 31;
        if (n->op == TK_SHL) v = (int)((unsigned)v << cnt);
        else if (n->op == OP_SHR) v = v >> cnt;
        else v = (int)((unsigned)v >> cnt);
        seti(n, lt, v);
    } else {
        int r[2];
        getv(a, r);
        cnt &= 63;
        if (n->op == TK_SHL) l_shl(r, cnt); else if (n->op == OP_SHR) l_shr(r, cnt); else l_ushr(r, cnt);
        setv(n, lt, r);
    }
}
void fold_binary(Node *n)
{
    Node *a = n->a, *b = n->b;
    Type *pt;
    int x[2], y[2];
    n->isconst = 0;
    if (!a->isconst || !b->isconst) return;
    if (n->op == '+' && (ty_isstring(a->ty) || ty_isstring(b->ty))) {
        char *sa = const_str(a), *sb = const_str(b);
        n->isconst = 1; n->ty = ty_string();
        n->cstr = jc_fmt("%s%s", sa, sb);
        return;
    }
    if (ty_isstring(a->ty) && ty_isstring(b->ty)) return;     /* == on strings: not folded (interning differences) */
    if (!ty_isprim(a->ty) || !ty_isprim(b->ty)) return;
    if (n->op == TK_ANDAND || n->op == TK_OROR) {
        if (a->ty->kind != 'Z' || b->ty->kind != 'Z') return;
        seti(n, ty_prim('Z'), n->op == TK_ANDAND ? (a->cv0 && b->cv0) : (a->cv0 || b->cv0));
        return;
    }
    if (a->ty->kind == 'Z' || b->ty->kind == 'Z') {
        if (a->ty->kind != 'Z' || b->ty->kind != 'Z') return;
        switch (n->op) {
        case '&': seti(n, ty_prim('Z'), a->cv0 & b->cv0); break;
        case '|': seti(n, ty_prim('Z'), a->cv0 | b->cv0); break;
        case '^': case TK_NE: seti(n, ty_prim('Z'), a->cv0 ^ b->cv0); break;
        case TK_EQ: seti(n, ty_prim('Z'), a->cv0 == b->cv0); break;
        }
        return;
    }
    if (n->op == TK_SHL || n->op == OP_SHR || n->op == OP_USHR) { fold_shift(n); return; }
    pt = promote2(a->ty, b->ty);
    getv(a, x); getv(b, y);
    convert(x, a->ty->kind, pt->kind);
    convert(y, b->ty->kind, pt->kind);
    if (fold_cmp(n, pt, x, y)) return;
    fold_arith(n, pt, x, y);
}
void fold_unary(Node *n)
{
    Node *a = n->a;
    Type *t;
    int v[2];
    n->isconst = 0;
    if (!a->isconst || !ty_isprim(a->ty)) return;
    if (n->op == '!') { if (a->ty->kind == 'Z') seti(n, a->ty, !a->cv0); return; }
    if (a->ty->kind == 'Z') return;
    t = a->ty->kind == 'J' || a->ty->kind == 'F' || a->ty->kind == 'D' ? a->ty : ty_prim('I');
    getv(a, v);
    convert(v, a->ty->kind, t->kind);
    if (n->op == '+') { setv(n, t, v); return; }
    if (n->op == '-') {
        if (t->kind == 'I') v[0] = (int)(0u - (unsigned)v[0]);
        else if (t->kind == 'J') l_neg(v);
        else if (t->kind == 'F') v[0] ^= (int)0x80000000;
        else d_neg(v);
        setv(n, t, v);
        return;
    }
    if (n->op == '~') {
        if (t->kind == 'I') v[0] = ~v[0];
        else if (t->kind == 'J') { v[0] = ~v[0]; v[1] = ~v[1]; }
        else return;
        setv(n, t, v);
    }
}
