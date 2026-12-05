/* jcattr2.c: expression attribution: operators, assignments, casts, arrays */
#include "jc2.h"

static Type *unbox(Type *t) { Type *u = ty_isprim(t) ? 0 : ty_unboxed(t); return u ? u : t; }
static int numeric(Type *t) { return ty_isprim(t) && t->kind != 'Z' && t->kind != 'V'; }
static int integral(Type *t) { return ty_isintegral(t); }
static Type *unary_promote(Type *t)
{
    if (t->kind == 'B' || t->kind == 'S' || t->kind == 'C') return ty_prim('I');
    return t;
}
static Type *binary_promote(Type *a, Type *b)
{
    if (a->kind == 'D' || b->kind == 'D') return ty_prim('D');
    if (a->kind == 'F' || b->kind == 'F') return ty_prim('F');
    if (a->kind == 'J' || b->kind == 'J') return ty_prim('J');
    return ty_prim('I');
}
static void bad_binary(Node *n, const char *op, Type *a, Type *b)
{
    jc_error(n->line, "bad operand types for binary operator '%s': %s and %s", op, ty_str(a), ty_str(b));
}
static const char *opname(int op)
{
    switch (op) {
    case TK_EQ: return "=="; case TK_NE: return "!="; case TK_LE: return "<="; case TK_GE: return ">="; case TK_ANDAND: return "&&";
    case TK_OROR: return "||"; case TK_SHL: return "<<"; case OP_SHR: return ">>"; case OP_USHR: return ">>>";
    default: { static char b[2]; b[0] = (char)op; b[1] = 0; return b; }
    }
}
/* the arithmetic/bitwise/shift typing shared by binary operators and compound assignment: returns result type, sets *opty */
static Type *binop_type(Node *n, int op, Type *ta, Type *tb, Type **opty)
{
    Type *ua = unbox(ta), *ub = unbox(tb);
    *opty = 0;
    switch (op) {
    case '+': case '-': case '*': case '/': case '%':
        if (numeric(ua) && numeric(ub)) { *opty = binary_promote(ua, ub); return *opty; }
        break;
    case TK_SHL: case OP_SHR: case OP_USHR:
        if (integral(ua) && integral(ub)) { *opty = unary_promote(ua); return *opty; }
        break;
    case '<': case '>': case TK_LE: case TK_GE:
        if (numeric(ua) && numeric(ub)) { *opty = binary_promote(ua, ub); return ty_prim('Z'); }
        break;
    case '&': case '|': case '^':
        if (ua->kind == 'Z' && ub->kind == 'Z') { *opty = ty_prim('Z'); return *opty; }
        if (integral(ua) && integral(ub)) { *opty = binary_promote(ua, ub); return *opty; }
        break;
    case TK_ANDAND: case TK_OROR:
        if (ua->kind == 'Z' && ub->kind == 'Z') { *opty = ty_prim('Z'); return *opty; }
        break;
    case TK_EQ: case TK_NE:
        if ((ty_isprim(ta) || ty_isprim(tb)) && numeric(ua) && numeric(ub)) { *opty = binary_promote(ua, ub); return ty_prim('Z'); }
        if ((ty_isprim(ta) || ty_isprim(tb)) && ua->kind == 'Z' && ub->kind == 'Z') { *opty = ty_prim('Z'); return ty_prim('Z'); }
        if (!ty_isprim(ta) && !ty_isprim(tb) && ta->kind != 'V' && tb->kind != 'V') {
            if (is_castable(ta, tb) || is_castable(tb, ta)) return ty_prim('Z');
            jc_error(n->line, "incomparable types: %s and %s", ty_str(ta), ty_str(tb));
        }
        break;
    }
    bad_binary(n, opname(op), ta, tb);
    return ty_prim('I');
}
static Type *attr_binary(Node *n)
{
    Type *ta = attr(n->a, 0), *tb = attr(n->b, 0), *pt, *r;
    if (ta->kind == 'V' || tb->kind == 'V') { jc_error(n->line, "'void' type not allowed here"); return ty_prim('I'); }
    if (n->op == '+' && (ty_isstring(ta) || ty_isstring(tb))) {
        n->aux = 1;
        fold_binary(n);
        return ty_string();
    }
    r = binop_type(n, n->op, ta, tb, &pt);
    n->sym = pt;
    fold_binary(n);
    if (n->isconst) n->ty = r;
    return r;
}
static int is_lvalue(Node *e)
{
    switch (e->kind) {
    case N_PAREN: return is_lvalue(e->a);
    case N_NAME: return e->aux == 1 || e->aux == 2;
    case N_FIELD: return e->aux == 1;
    case N_INDEX: return 1;
    }
    return 0;
}
static void check_final_assign(Node *e)
{
    Fld *f = 0;
    if (e->kind == N_PAREN) { check_final_assign(e->a); return; }
    if ((e->kind == N_NAME && e->aux == 2) || (e->kind == N_FIELD && e->aux == 1)) f = (Fld *)e->sym;
    if (!f || !(f->flags & M_FINAL)) return;
    if (f->owner == F->cls && (((F->mth == 0 || F->mth->isctor || !strcmp(F->mth->name, "<clinit>")) )) && (e->kind == N_NAME || (e->a && e->a->kind == N_THIS))) return;
    jc_error(e->line, "cannot assign a value to final variable %s", f->name);
}
static Type *attr_unary(Node *n)
{
    Type *t = attr(n->a, 0), *u = unbox(t);
    int op = n->op;
    if (t->kind == 'V') { jc_error(n->line, "'void' type not allowed here"); return ty_prim('I'); }
    if (op == TK_INC || op == TK_DEC) {
        if (!is_lvalue(n->a)) { jc_error(n->line, "unexpected type: required variable, found value"); return t; }
        check_final_assign(n->a);
        if (!numeric(u)) { jc_error(n->line, "bad operand type %s for unary operator '%s'", ty_str(t), op == TK_INC ? "++" : "--"); return t; }
        n->sym = u;
        return t;
    }
    if (op == '!') {
        if (u->kind != 'Z') jc_error(n->line, "bad operand type %s for unary operator '!'", ty_str(t));
        n->sym = ty_prim('Z');
        fold_unary(n);
        return ty_prim('Z');
    }
    if (op == '~' ? !integral(u) : !numeric(u)) { jc_error(n->line, "bad operand type %s for unary operator '%c'", ty_str(t), op); return ty_prim('I'); }
    u = unary_promote(u);
    n->sym = u;
    fold_unary(n);
    return u;
}
static Type *attr_postfix(Node *n)
{
    Type *t = attr(n->a, 0), *u = unbox(t);
    if (!is_lvalue(n->a)) { jc_error(n->line, "unexpected type: required variable, found value"); return t; }
    check_final_assign(n->a);
    if (!numeric(u)) { jc_error(n->line, "bad operand type %s for unary operator '%s'", ty_str(t), n->op == TK_INC ? "++" : "--"); return t; }
    n->sym = u;
    return t;
}
static void conv_error(int line, Type *to, Type *from, Node *e)
{
    if (ty_isprim(to) && ty_isprim(from) && to->kind != 'Z' && from->kind != 'Z')
        jc_error(line, "incompatible types: possible lossy conversion from %s to %s", ty_str(from), ty_str(to));
    else jc_error(line, "incompatible types: %s cannot be converted to %s", ty_str(from), ty_str(to));
    (void)e;
}
void check_assign(Node *e, Type *to, int line)
{
    if (!assign_conv_ok(to, e->ty, e)) conv_error(line, to, e->ty, e);
}
static int compound_op(int k)
{
    switch (k) {
    case TK_ADDEQ: return '+'; case TK_SUBEQ: return '-'; case TK_MULEQ: return '*'; case TK_DIVEQ: return '/'; case TK_MODEQ: return '%';
    case TK_ANDEQ: return '&'; case TK_OREQ: return '|'; case TK_XOREQ: return '^'; case TK_SHLEQ: return TK_SHL;
    case OP_SHREQ: return OP_SHR; case OP_USHREQ: return OP_USHR;
    }
    return 0;
}
static Type *attr_assign(Node *n)
{
    Type *tl = attr(n->a, 0), *tr;
    if (!is_lvalue(n->a)) {
        if (n->a->kind == N_NAME && n->a->aux == 4) jc_error(n->line, "local variables referenced from an inner class must be final or effectively final");
        else jc_error(n->line, "unexpected type: required variable, found value");
        attr(n->b, 0);
        return tl;
    }
    check_final_assign(n->a);
    if (n->op == '=') {
        if (n->b->kind == N_ARRAYLIT) { jc_error(n->line, "illegal start of expression"); return tl; }
        tr = attr(n->b, tl);
        if (tr->kind == 'V') { jc_error(n->line, "'void' type not allowed here"); return tl; }
        check_assign(n->b, tl, n->line);
        return tl;
    }
    {
        int op = compound_op(n->op);
        Type *pt;
        tr = attr(n->b, 0);
        n->aux = op;
        if (tr->kind == 'V') { jc_error(n->line, "'void' type not allowed here"); return tl; }
        if (op == '+' && ty_isstring(tl)) { n->aux2 = 1; return tl; }
        binop_type(n, op, tl, tr, &pt);
        n->sym = pt;
        if (pt && !ty_isprim(tl) && !ty_unboxed(tl)) jc_error(n->line, "bad operand types for binary operator '%s'", opname(op));
        return tl;
    }
}
static Type *attr_cond_expr(Node *n, Type *expect)
{
    Type *tb, *tc, *ub, *uc;
    attr_cond(n->a);
    tb = attr(n->b, expect); tc = attr(n->c, expect);
    if (tb->kind == 'V' || tc->kind == 'V') { jc_error(n->line, "'void' type not allowed here"); return ty_object(); }
    if (ty_same(tb, tc) && !(tb->kind == 'N')) goto done;
    ub = unbox(tb); uc = unbox(tc);
    if (ub->kind == 'Z' && uc->kind == 'Z') { tb = ty_prim('Z'); goto done; }
    if (numeric(ub) && numeric(uc)) {
        char x = ub->kind, y = uc->kind;
        if ((x == 'B' && y == 'S') || (x == 'S' && y == 'B')) tb = ty_prim('S');
        else if ((x == 'B' || x == 'S' || x == 'C') && y == 'I' && n->c->isconst && n->c->ty->kind == 'I' && assign_conv_ok(ub, n->c->ty, n->c)) tb = ub;
        else if ((y == 'B' || y == 'S' || y == 'C') && x == 'I' && n->b->isconst && n->b->ty->kind == 'I' && assign_conv_ok(uc, n->b->ty, n->b)) tb = uc;
        else tb = binary_promote(ub, uc);
        goto done;
    }
    if (ty_isprim(tb)) tb = ty_boxed(tb);
    if (ty_isprim(tc)) tc = ty_boxed(tc);
    tb = ty_lub(tb, tc);
done:
    if (n->a->isconst && n->b->isconst && n->c->isconst && ty_isprim(tb) && ty_isprim(n->b->ty) && ty_isprim(n->c->ty)) {
        Node *pick = n->a->cv0 ? n->b : n->c;
        n->isconst = 1; n->cv0 = pick->cv0; n->cv1 = pick->cv1; n->cstr = pick->cstr;
        if (pick->ty->kind != tb->kind) { n->ty = pick->ty; const_convert(n, tb); }
    } else if (n->a->isconst && n->b->isconst && n->c->isconst && ty_isstring(tb)) {
        Node *pick = n->a->cv0 ? n->b : n->c;
        n->isconst = 1; n->cstr = pick->cstr;
    }
    return tb;
}
static Type *attr_cast(Node *n)
{
    Type *to = resolve_type(n->a, F->cls, F->mth), *from = attr(n->b, 0);
    if (from->kind == 'V') { jc_error(n->line, "'void' type not allowed here"); return to; }
    if (!is_castable(to, from)) jc_error(n->line, "incompatible types: %s cannot be converted to %s", ty_str(from), ty_str(to));
    fold_cast(n, to);
    return to;
}
static Type *attr_index(Node *n)
{
    Type *ta = attr(n->a, 0), *ti = attr(n->b, 0), *ui = unbox(ti);
    if (ta->kind != '[') { jc_error(n->line, "array required, but %s found", ty_str(ta)); return ty_object(); }
    if (!(integral(ui) && ui->kind != 'J')) { conv_error(n->line, ty_prim('I'), ti, n->b); }
    return ta->elem;
}
static Type *attr_arraylit(Node *n, Type *expect)
{
    Node *e;
    if (!expect || expect->kind != '[') { jc_error(n->line, "illegal initializer for %s", expect ? ty_str(expect) : "?"); return ty_object(); }
    for (e = n->a; e; e = e->next) {
        Type *t = attr(e, expect->elem);
        if (e->kind != N_ARRAYLIT) { if (t->kind == 'V') jc_error(e->line, "'void' type not allowed here"); else check_assign(e, expect->elem, e->line); }
    }
    return expect;
}
static Type *attr_newarray(Node *n)
{
    Type *et = resolve_type(n->a, F->cls, F->mth), *t;
    Node *d;
    int nd = jc_list_len(n->b), i;
    t = et;
    for (i = 0; i < nd + n->ival; i++) t = ty_array(t);
    for (d = n->b; d; d = d->next) {
        Type *dt = attr(d, 0), *u = unbox(dt);
        if (!(integral(u) && u->kind != 'J')) conv_error(d->line, ty_prim('I'), dt, d);
    }
    if (n->c) attr(n->c, t);
    return t;
}
Type *attr_misc(Node *n, Type *expect)
{
    switch (n->kind) {
    case N_BINARY: return attr_binary(n);
    case N_UNARY: return attr_unary(n);
    case N_POSTFIX: return attr_postfix(n);
    case N_ASSIGN: return attr_assign(n);
    case N_COND: return attr_cond_expr(n, expect);
    case N_CAST: return attr_cast(n);
    case N_INDEX: return attr_index(n);
    case N_ARRAYLIT: return attr_arraylit(n, expect);
    case N_NEWARRAY: return attr_newarray(n);
    case N_INSTANCEOF: {
        Type *from = attr(n->a, 0), *to = resolve_type(n->b, F->cls, F->mth);
        if (ty_isprim(from) || ty_isprim(to)) jc_error(n->line, "unexpected type: required reference, found %s", ty_str(ty_isprim(from) ? from : to));
        else if (!is_castable(to, from)) jc_error(n->line, "incompatible types: %s cannot be converted to %s", ty_str(from), ty_str(to));
        n->sym = to;
        return ty_prim('Z');
    }
    case N_CLASSLIT: {
        Type *t = resolve_type(n->a, F->cls, F->mth);
        n->sym = t;
        return ty_class(cls_find("java/lang/Class"));
    }
    case N_LAMBDA:
        jc_error(n->line, "lambda expressions are not supported (sh4jc compiles Java 1.3-1.7 source level plus generics/enums/varargs)");
        return ty_object();
    }
    jc_error(n->line, "unsupported expression");
    return ty_object();
}
