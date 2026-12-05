/* jcexpr2.c: operators, assignment, conditions, arrays, casts, string concatenation */
#include "jc2.h"

static int tidx(char k) { return k == 'J' ? 1 : k == 'F' ? 2 : k == 'D' ? 3 : 0; }
static void gen_arith(int op, Type *pt)
{
    int i = tidx(pt->kind);
    switch (op) {
    case '+': emit(96 + i); break;
    case '-': emit(100 + i); break;
    case '*': emit(104 + i); break;
    case '/': emit(108 + i); break;
    case '%': emit(112 + i); break;
    case TK_SHL: emit(120 + i); break;
    case OP_SHR: emit(122 + i); break;
    case OP_USHR: emit(124 + i); break;
    case '&': emit(126 + i); break;
    case '|': emit(128 + i); break;
    case '^': emit(130 + i); break;
    }
}
static int is_shift(int op) { return op == TK_SHL || op == OP_SHR || op == OP_USHR; }

/* ------------------------------------------------------------------ lvalues */
typedef struct LV { int kind; Local *lv; Fld *f; Type *vt; int aslots; } LV;
static void lv_prepare(Node *e, LV *l)
{
    while (e->kind == N_PAREN) e = e->a;
    memset(l, 0, sizeof *l);
    if (e->kind == N_NAME && e->aux == 1) { l->kind = 1; l->lv = (Local *)e->sym; l->vt = l->lv->type; return; }
    if ((e->kind == N_NAME && e->aux == 2) || (e->kind == N_FIELD && e->aux == 1)) {
        Fld *f = (Fld *)e->sym;
        if ((f->flags & M_PRIVATE) && f->owner != F->cls) f->flags |= 0x100000;
        l->f = f; l->vt = f->type;
        if (f->flags & M_STATIC) {
            l->kind = 2;
            if (e->kind == N_FIELD && e->flags == 2) { gen_expr(e->a); pop_value(e->a->ty); }
        } else {
            l->kind = 3; l->aslots = 1;
            if (e->kind == N_NAME) gen_this_hops(e->aux2);
            else if (e->a->kind == N_SUPER) emit(42);
            else gen_expr(e->a);
        }
        return;
    }
    if (e->kind == N_INDEX) {
        gen_expr(e->a);
        gen_expr_to(e->b, ty_prim('I'));
        l->kind = 4; l->aslots = 2; l->vt = ty_erase(e->a->ty->elem);
        return;
    }
    jc_error(e->line, "unexpected type: required variable, found value");
}
static void lv_load(LV *l)
{
    switch (l->kind) {
    case 1: gen_load_local(l->lv); break;
    case 2: emit_field(178, l->f->owner, l->f->name, l->f->type); break;
    case 3: emit_field(180, l->f->owner, l->f->name, l->f->type); break;
    case 4: emit_xaload(l->vt); break;
    }
}
static void lv_store(LV *l)
{
    switch (l->kind) {
    case 1: gen_store_local(l->lv); break;
    case 2: emit_field(179, l->f->owner, l->f->name, l->f->type); break;
    case 3: emit_field(181, l->f->owner, l->f->name, l->f->type); break;
    case 4: emit_xastore(l->vt); break;
    }
}
static void lv_dupaddr(LV *l) { if (l->aslots == 1) emit(89); else if (l->aslots == 2) emit(92); }
static void lv_dupvalue(LV *l, Type *t)                /* duplicate the value on top, under the address slots */
{
    int w = ty_slots(t);
    if (w == 1) emit(l->aslots == 0 ? 89 : l->aslots == 1 ? 90 : 91);
    else emit(l->aslots == 0 ? 92 : l->aslots == 1 ? 93 : 94);
}

/* ------------------------------------------------------------------ string concatenation */
static void append_call(Type *t)
{
    const char *d;
    if (ty_isstring(t)) d = "(Ljava/lang/String;)Ljava/lang/StringBuffer;";
    else switch (t->kind) {
    case 'Z': d = "(Z)Ljava/lang/StringBuffer;"; break;
    case 'C': d = "(C)Ljava/lang/StringBuffer;"; break;
    case 'B': case 'S': case 'I': d = "(I)Ljava/lang/StringBuffer;"; break;
    case 'J': d = "(J)Ljava/lang/StringBuffer;"; break;
    case 'F': d = "(F)Ljava/lang/StringBuffer;"; break;
    case 'D': d = "(D)Ljava/lang/StringBuffer;"; break;
    default: d = "(Ljava/lang/Object;)Ljava/lang/StringBuffer;";
    }
    emit_invoke(182, "java/lang/StringBuffer", "append", d);
}
static void concat_parts(Node *n, Node **list, int *cnt)
{
    if (n->kind == N_BINARY && n->op == '+' && n->aux == 1 && !n->isconst) { concat_parts(n->a, list, cnt); concat_parts(n->b, list, cnt); return; }
    if (n->kind == N_PAREN && n->a->kind == N_BINARY && n->a->aux == 1 && !n->a->isconst && 0) return;
    if (*cnt < 200) list[(*cnt)++] = n;
}
void gen_concat(Node *n)
{
    Node *parts[200];
    int cnt = 0, i;
    concat_parts(n->a, parts, &cnt);
    /* only the left spine flattens: (a + b) + c; a right operand like a + (b + c) is its own concat */
    if (!(n->a->kind == N_BINARY && n->a->aux == 1 && !n->a->isconst)) {}
    if (cnt == 0 || parts[0] != n->a) { /* n->a was a concat: its parts were collected; fine */ }
    if (cnt < 200) parts[cnt++] = n->b;
    emit_cp(187, oc_class(F->oc, "java/lang/StringBuffer"));
    emit(89);
    emit_invoke(183, "java/lang/StringBuffer", "<init>", "()V");
    for (i = 0; i < cnt; i++) {
        Node *p = parts[i];
        gen_expr(p);
        append_call(p->ty);
    }
    emit_invoke(182, "java/lang/StringBuffer", "toString", "()Ljava/lang/String;");
}

/* ------------------------------------------------------------------ assignment */
void gen_assign(Node *n, int used)
{
    LV l;
    Type *lt = n->a->ty;
    lv_prepare(n->a, &l);
    if (n->op == '=') {
        gen_expr_to(n->b, lt);
        if (used) lv_dupvalue(&l, lt);
        lv_store(&l);
        return;
    }
    {
        int op = n->aux;
        Type *pt = (Type *)n->sym;
        if (l.kind == 1 && lt->kind == 'I' && (op == '+' || op == '-') && n->b->isconst && n->b->ty->kind != 'J' && ty_isprim(n->b->ty) &&
            n->b->ty->kind != 'F' && n->b->ty->kind != 'D' && n->b->cv0 >= -32767 && n->b->cv0 <= 32767) {
            emit_iinc(l.lv->slot, op == '+' ? n->b->cv0 : -n->b->cv0);
            if (used) gen_load_local(l.lv);
            return;
        }
        lv_dupaddr(&l);
        lv_load(&l);
        gen_checkcast_if_needed(l.vt, lt);
        if (n->aux2 == 1) {                                      /* String += anything */
            emit_cp(187, oc_class(F->oc, "java/lang/StringBuffer"));
            emit(89);
            emit_invoke(183, "java/lang/StringBuffer", "<init>", "()V");
            emit(95);
            emit_invoke(184, "java/lang/String", "valueOf", "(Ljava/lang/Object;)Ljava/lang/String;");
            append_call(ty_string());
            gen_expr(n->b);
            append_call(n->b->ty);
            emit_invoke(182, "java/lang/StringBuffer", "toString", "()Ljava/lang/String;");
        } else {
            gen_conv(lt, pt);
            if (is_shift(op)) gen_expr_to(n->b, ty_prim('I')); else gen_expr_to(n->b, pt);
            gen_arith(op, pt);
            gen_conv(pt, lt);
        }
        if (used) lv_dupvalue(&l, lt);
        lv_store(&l);
    }
}
void gen_incdec(Node *n, int used)
{
    LV l;
    int post = n->kind == N_POSTFIX, dec = n->op == TK_DEC;
    Type *lt = n->a->ty, *pt = (Type *)n->sym, *ap = pt;
    lv_prepare(n->a, &l);
    if (l.kind == 1 && lt->kind == 'I') {
        if (post && used) gen_load_local(l.lv);
        emit_iinc(l.lv->slot, dec ? -1 : 1);
        if (!post && used) gen_load_local(l.lv);
        return;
    }
    if (pt->kind == 'B' || pt->kind == 'S' || pt->kind == 'C') ap = ty_prim('I');
    lv_dupaddr(&l);
    lv_load(&l);
    gen_checkcast_if_needed(l.vt, lt);
    if (post && used) lv_dupvalue(&l, lt);
    gen_conv(lt, ap);
    switch (ap->kind) {
    case 'J': emit_lconst(0, 1); break;
    case 'F': emit_fconst(0x3f800000); break;
    case 'D': emit_dconst(0x3ff00000, 0); break;
    default: emit_iconst(1);
    }
    gen_arith(dec ? '-' : '+', ap);
    gen_conv(ap, lt);
    if (!post && used) lv_dupvalue(&l, lt);
    lv_store(&l);
}

/* ------------------------------------------------------------------ conditions */
static int cmp_idx(int op)
{
    switch (op) { case TK_EQ: return 0; case TK_NE: return 1; case '<': return 2; case TK_GE: return 3; case '>': return 4; default: return 5; }
}
static void gen_compare(Node *n, Label *target, int jump_if)
{
    Type *pt = (Type *)n->sym;
    int idx = cmp_idx(n->op), op = n->op;
    Node *a = n->a, *b = n->b;
    while (a->kind == N_PAREN) a = a->a;
    while (b->kind == N_PAREN) b = b->a;
    if (!jump_if) idx ^= 1;
    if (!pt) {
        if (b->kind == N_LIT && b->op == L_NULL) { gen_expr(a); emit_jump(idx == 0 ? 198 : 199, target); return; }
        if (a->kind == N_LIT && a->op == L_NULL) { gen_expr(b); emit_jump(idx == 0 ? 198 : 199, target); return; }
        gen_expr(a); gen_expr(b);
        emit_jump(idx == 0 ? 165 : 166, target);
        return;
    }
    if (pt->kind == 'Z' || pt->kind == 'I') {
        if (n->b->isconst && n->b->cv0 == 0 && ty_isprim(n->b->ty)) { gen_expr_to(n->a, pt); emit_jump(153 + idx, target); return; }
        gen_expr_to(n->a, pt); gen_expr_to(n->b, pt);
        emit_jump(159 + idx, target);
        return;
    }
    gen_expr_to(n->a, pt); gen_expr_to(n->b, pt);
    if (pt->kind == 'J') emit(148);
    else {
        int g = (op == '<' || op == TK_LE);
        emit((pt->kind == 'F' ? 149 : 151) + (g ? 1 : 0));
    }
    emit_jump(153 + idx, target);
}
void gen_cond(Node *n, Label *target, int jump_if)
{
    while (n->kind == N_PAREN) n = n->a;
    if (n->isconst) { if ((n->cv0 != 0) == (jump_if != 0)) emit_jump(167, target); return; }
    if (n->kind == N_UNARY && n->op == '!') { gen_cond(n->a, target, !jump_if); return; }
    if (n->kind == N_BINARY) {
        int op = n->op;
        if (op == TK_ANDAND || op == TK_OROR) {
            int isand = op == TK_ANDAND;
            if (isand == (jump_if != 0)) {                      /* (a && b) jump-if-true, or (a || b) jump-if-false: both operands must agree */
                Label *skip = new_label();
                gen_cond(n->a, skip, !jump_if);
                gen_cond(n->b, target, jump_if);
                place(skip);
            } else {
                gen_cond(n->a, target, jump_if);
                gen_cond(n->b, target, jump_if);
            }
            return;
        }
        if (op == TK_EQ || op == TK_NE || op == '<' || op == '>' || op == TK_LE || op == TK_GE) { gen_compare(n, target, jump_if); return; }
    }
    gen_expr_to(n, ty_prim('Z'));
    emit_jump(jump_if ? 154 : 153, target);
}
void gen_bool_value(Node *n)
{
    Label *f = new_label(), *e = new_label();
    gen_cond(n, f, 0);
    emit_iconst(1);
    emit_jump(167, e);
    place(f);
    emit_iconst(0);
    place(e);
}

/* ------------------------------------------------------------------ arrays */
void gen_array_lit(Node *lit, Type *t)
{
    Node *e;
    int i = 0;
    emit_iconst(jc_list_len(lit->a));
    emit_newarray(t->elem);
    for (e = lit->a; e; e = e->next, i++) {
        emit(89); emit_iconst(i);
        if (e->kind == N_ARRAYLIT) gen_array_lit(e, t->elem); else gen_expr_to(e, t->elem);
        emit_xastore(ty_erase(t->elem));
    }
}
static void gen_newarray(Node *n)
{
    Node *d;
    int nd = jc_list_len(n->b);
    Type *t = n->ty;
    if (n->c) { gen_array_lit(n->c, t); return; }
    for (d = n->b; d; d = d->next) gen_expr_to(d, ty_prim('I'));
    if (nd == 1) emit_newarray(t->elem);
    else {
        emit_cp(197, oc_class(F->oc, ty_desc(t)));
        buf_u1(&F->code.b, nd);
        code_stack(1 - nd);
    }
}

/* ------------------------------------------------------------------ dispatcher for the rest */
void gen_misc(Node *n)
{
    switch (n->kind) {
    case N_BINARY: {
        int op = n->op;
        Type *pt = (Type *)n->sym;
        if (n->aux == 1) { gen_concat(n); return; }
        if (op == TK_ANDAND || op == TK_OROR || op == TK_EQ || op == TK_NE || op == '<' || op == '>' || op == TK_LE || op == TK_GE) { gen_bool_value(n); return; }
        gen_expr_to(n->a, pt);
        if (is_shift(op)) gen_expr_to(n->b, ty_prim('I')); else gen_expr_to(n->b, pt);
        gen_arith(op, pt);
        return;
    }
    case N_UNARY: {
        Type *pt = (Type *)n->sym;
        switch (n->op) {
        case TK_INC: case TK_DEC: gen_incdec(n, 1); return;
        case '!': gen_bool_value(n); return;
        case '+': gen_expr_to(n->a, pt); return;
        case '-': gen_expr_to(n->a, pt); emit(116 + tidx(pt->kind)); return;
        case '~':
            gen_expr_to(n->a, pt);
            if (pt->kind == 'J') { emit_lconst(-1, -1); emit(131); } else { emit_iconst(-1); emit(130); }
            return;
        }
        return;
    }
    case N_POSTFIX: gen_incdec(n, 1); return;
    case N_ASSIGN: gen_assign(n, 1); return;
    case N_COND: {
        Label *el = new_label(), *end = new_label();
        gen_cond(n->a, el, 0);
        gen_expr_to(n->b, n->ty);
        emit_jump(167, end);
        place(el);
        gen_expr_to(n->c, n->ty);
        place(end);
        return;
    }
    case N_CAST: gen_expr(n->b); gen_cast_conv(n->b->ty, n->ty); return;
    case N_INDEX:
        gen_expr(n->a);
        gen_expr_to(n->b, ty_prim('I'));
        emit_xaload(ty_erase(n->a->ty->elem));
        gen_checkcast_if_needed(n->a->ty->elem, n->ty);
        return;
    case N_ARRAYLIT: gen_array_lit(n, n->ty); return;
    case N_NEWARRAY: gen_newarray(n); return;
    case N_INSTANCEOF: {
        Type *t = ty_erase((Type *)n->sym);
        gen_expr(n->a);
        emit_cp(193, oc_class(F->oc, t->kind == '[' ? ty_desc(t) : t->cls->name));
        return;
    }
    case N_CLASSLIT: {
        Type *t = ty_erase((Type *)n->sym);
        if (ty_isprim(t) || t->kind == 'V') {
            emit_field(178, cls_find(t->kind == 'V' ? "java/lang/Void" : box_class(t->kind)), "TYPE", ty_class(cls_find("java/lang/Class")));
        } else emit_cp(18, oc_class(F->oc, t->kind == '[' ? ty_desc(t) : t->cls->name));
        return;
    }
    }
    jc_error(n->line, "unsupported expression");
}
