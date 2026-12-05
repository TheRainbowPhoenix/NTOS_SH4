/* jcexpr.c: expression code generation: constants, conversions, names, calls, object creation */
#include "jc2.h"

const char *prim_name(char k)
{
    switch (k) { case 'Z': return "boolean"; case 'B': return "byte"; case 'C': return "char"; case 'S': return "short";
    case 'I': return "int"; case 'J': return "long"; case 'F': return "float"; default: return "double"; }
}
const char *box_class(char k)
{
    switch (k) { case 'Z': return "java/lang/Boolean"; case 'B': return "java/lang/Byte"; case 'C': return "java/lang/Character";
    case 'S': return "java/lang/Short"; case 'I': return "java/lang/Integer"; case 'J': return "java/lang/Long";
    case 'F': return "java/lang/Float"; default: return "java/lang/Double"; }
}
void gen_box(char k) { emit_invoke(184, box_class(k), "valueOf", jc_fmt("(%c)L%s;", k, box_class(k))); }
void gen_unbox(Type *bt)
{
    Type *u = ty_unboxed(bt);
    emit_invoke(182, bt->cls->name, jc_fmt("%sValue", prim_name(u->kind)), jc_fmt("()%c", u->kind));
}
static int cls_of(char k) { return (k == 'J') ? 1 : (k == 'F') ? 2 : (k == 'D') ? 3 : 0; }
static void prim_conv(char f, char t)
{
    int cf = cls_of(f), ct = cls_of(t);
    if (f == t || t == 'Z' || f == 'Z') return;
    if (ct == 0) {                                          /* to an int-like type */
        if (cf == 1) emit(136); else if (cf == 2) emit(139); else if (cf == 3) emit(142);
        if (t == 'B' && f != 'B') emit(145);
        else if (t == 'C' && f != 'C') emit(146);
        else if (t == 'S' && f != 'B' && f != 'S') emit(147);
        return;
    }
    if (cf == ct) return;
    switch (cf * 4 + ct) {
    case 0 * 4 + 1: emit(133); break;     /* i2l */
    case 0 * 4 + 2: emit(134); break;     /* i2f */
    case 0 * 4 + 3: emit(135); break;     /* i2d */
    case 1 * 4 + 2: emit(137); break;     /* l2f */
    case 1 * 4 + 3: emit(138); break;     /* l2d */
    case 2 * 4 + 1: emit(140); break;     /* f2l */
    case 2 * 4 + 3: emit(141); break;     /* f2d */
    case 3 * 4 + 1: emit(143); break;     /* d2l */
    case 3 * 4 + 2: emit(144); break;     /* d2f */
    }
}
void emit_checkcast(Type *t)
{
    t = ty_erase(t);
    if (t->kind == '[') emit_cp(192, oc_class(F->oc, ty_desc(t)));
    else if (t->kind == 'L') emit_cp(192, oc_class(F->oc, t->cls->name));
}
void gen_conv(Type *from, Type *to)
{
    if (to->kind == 'V' || from->kind == 'V') return;
    if (ty_isprim(from) && ty_isprim(to)) { prim_conv(from->kind, to->kind); return; }
    if (ty_isprim(from)) {
        Type *u = ty_unboxed(to);
        char k = from->kind;
        if (u && u->kind != k) { prim_conv(k, u->kind); k = u->kind; }
        gen_box(k);
        return;
    }
    if (ty_isprim(to)) {
        Type *u = ty_unboxed(from);
        if (!u) { Type *b = ty_boxed(to); emit_checkcast(b); from = b; u = to; }
        gen_unbox(from);
        prim_conv(u->kind, to->kind);
    }
}
void gen_cast_conv(Type *from, Type *to)               /* explicit-cast semantics: reference casts get a checkcast */
{
    if (ty_isprim(from) || ty_isprim(to)) { gen_conv(from, to); return; }
    if (from->kind == 'N') return;
    if (!ty_assignable(ty_erase(to), ty_erase(from)) && !(ty_erase(to)->kind == 'L' && ty_erase(to)->cls == cls_object())) emit_checkcast(to);
}
void gen_checkcast_if_needed(Type *declared, Type *actual)
{
    Type *d = ty_erase(declared), *a = ty_erase(actual);
    if (!ty_isref(d) || !ty_isref(a) || a->kind == 'N') return;
    if (!ty_assignable(a, d)) emit_checkcast(a);
}
void gen_const(Node *n)
{
    Type *t = n->ty;
    if (ty_isstring(t)) { emit_sconst(n->cstr ? n->cstr : ""); return; }
    switch (t->kind) {
    case 'J': emit_lconst(n->cv0, n->cv1); break;
    case 'F': emit_fconst(n->cv0); break;
    case 'D': emit_dconst(n->cv0, n->cv1); break;
    default: emit_iconst(n->cv0);
    }
}
void gen_expr_to(Node *n, Type *to)
{
    if (n->isconst && ty_isprim(n->ty) && ty_isprim(to) && n->ty->kind != 'Z' && to->kind != 'Z' && n->ty->kind != to->kind) {
        Node tmp = *n;
        const_convert(&tmp, to);
        gen_const(&tmp);
        return;
    }
    gen_expr(n);
    gen_conv(n->ty, to);
}
void emit_load_type(Type *t, int slot)
{
    switch (t->kind) { case 'J': emit_local(22, slot); break; case 'F': emit_local(23, slot); break; case 'D': emit_local(24, slot); break;
    case 'Z': case 'B': case 'C': case 'S': case 'I': emit_local(21, slot); break; default: emit_local(25, slot); }
}
void emit_store_type(Type *t, int slot)
{
    switch (t->kind) { case 'J': emit_local(55, slot); break; case 'F': emit_local(56, slot); break; case 'D': emit_local(57, slot); break;
    case 'Z': case 'B': case 'C': case 'S': case 'I': emit_local(54, slot); break; default: emit_local(58, slot); }
}
void gen_load_local(Local *lv) { emit_load_type(lv->type, lv->slot); }
void gen_store_local(Local *lv) { emit_store_type(lv->type, lv->slot); }
void emit_return_for(Type *t)
{
    switch (t->kind) { case 'V': emit(177); break; case 'J': emit(173); break; case 'F': emit(174); break; case 'D': emit(175); break;
    case 'Z': case 'B': case 'C': case 'S': case 'I': emit(172); break; default: emit(176); }
}
void pop_value(Type *t) { int s = ty_slots(t); if (s == 1) emit(87); else if (s == 2) emit(88); }
void emit_newarray(Type *e)
{
    if (ty_isprim(e)) {
        int code = e->kind == 'Z' ? 4 : e->kind == 'C' ? 5 : e->kind == 'F' ? 6 : e->kind == 'D' ? 7 : e->kind == 'B' ? 8 : e->kind == 'S' ? 9 : e->kind == 'I' ? 10 : 11;
        emit_b(188, code);
    } else {
        Type *x = ty_erase(e);
        emit_cp(189, oc_class(F->oc, x->kind == '[' ? ty_desc(x) : x->cls->name));
    }
}
void emit_xaload(Type *e)
{
    switch (e->kind) { case 'I': emit(46); break; case 'J': emit(47); break; case 'F': emit(48); break; case 'D': emit(49); break;
    case 'Z': case 'B': emit(51); break; case 'C': emit(52); break; case 'S': emit(53); break; default: emit(50); }
}
void emit_xastore(Type *e)
{
    switch (e->kind) { case 'I': emit(79); break; case 'J': emit(80); break; case 'F': emit(81); break; case 'D': emit(82); break;
    case 'Z': case 'B': emit(84); break; case 'C': emit(85); break; case 'S': emit(86); break; default: emit(83); }
}

/* ------------------------------------------------------------------ this / outer instances / captured variables */
void gen_this_hops(int level)
{
    Cls *cur = F->cls;
    if (F->noThis) {
        if (!needs_outer(cur)) { jc_error(F->line, "cannot reference this before supertype constructor has been called"); return; }
        emit_local(25, 1);
        cur = cur->outer; level--;
    } else emit(42);
    while (level-- > 0) {
        if (!cur->outer) { jc_error(F->line, "no enclosing instance"); return; }
        emit_field(180, cur, "this$0", ty_class(cur->outer));
        cur = cur->outer;
    }
}
void gen_this_of(Cls *target)
{
    Cls *cur = F->cls;
    int lvl = 0;
    while (cur && cur != target && !cls_subclass(cur, target)) { cur = cur->outer; lvl++; }
    if (!cur) { jc_error(F->line, "no enclosing instance of type %s is in scope", target->simple); return; }
    gen_this_hops(lvl);
}
void gen_load_captured(Local *lv)                      /* a local variable of an enclosing method, from inside a local/anonymous class */
{
    Cls *c;
    Local *l;
    int level = 0;
    for (l = F->locals; l; l = l->next) if (l == lv) { gen_load_local(lv); return; }
    for (c = F->cls; c; c = c->outer, level++)
        for (l = c->defscope; l; l = l->next) if (l == lv) {
            Capture *k = get_capture(c, lv, 1);
            gen_this_hops(level);
            emit_field(180, c, k->fname, lv->type);
            return;
        }
    jc_error(F->line, "internal error: captured variable %s not found", lv->name);
}

/* ------------------------------------------------------------------ calls and creation */
void gen_args(Mth *m, Type *recv, Node *args, int pack)
{
    int fixed = pack ? m->nparams - 1 : m->nparams, i;
    Node *a = args;
    for (i = 0; i < fixed && a; i++, a = a->next) gen_expr_to(a, method_param(m, recv, i));
    if (pack) {
        Type *last = method_param(m, recv, m->nparams - 1), *el = last->elem;
        int k = jc_list_len(a), j;
        emit_iconst(k);
        emit_newarray(el);
        for (j = 0; j < k; j++, a = a->next) {
            emit(89); emit_iconst(j);
            gen_expr_to(a, el);
            emit_xastore(ty_erase(el));
        }
    }
}
static int is_type_node(Node *n) { return (n->kind == N_NAME || n->kind == N_FIELD) && n->aux == 3; }
char *ctor_full_desc(Cls *c, Mth *m)
{
    char buf[1200];
    const char *p;
    Capture *k;
    if (!c->fromsrc) return m->desc;
    buf[0] = '('; buf[1] = 0;
    if (cls_is_enum(c) || c->enumbody) strcat(buf, "Ljava/lang/String;I");
    if (needs_outer(c) && c->outer) strcat(buf, jc_fmt("L%s;", c->outer->name));
    p = m->desc + 1;
    strncat(buf, p, (int)(strchr(p, ')') - p));
    for (k = c->captures; k; k = k->next) strcat(buf, ty_desc(k->lv->type));
    strcat(buf, ")V");
    return jc_strdup(buf);
}
static void gen_ctor_call(Node *n)
{
    Mth *m = (Mth *)n->sym;
    Cls *c = n->op == 2 ? F->cls : F->cls->super;
    emit(42);
    if (cls_is_enum(F->cls)) { emit_local(25, 1); emit_local(21, 2); }
    else if (c->fromsrc && needs_outer(c)) {
        if (n->op == 2) emit_local(25, 1); else { int old = F->noThis; F->noThis = 1; gen_this_of(c->outer); F->noThis = old; }
    }
    { int old = F->noThis; F->noThis = 1; gen_args(m, 0, n->b, n->ival2); F->noThis = old; }
    if (n->op == 2) {
        Capture *k;
        int slot = F->mth ? F->mth->nparams : 0, i = 0, base = 1 + (cls_is_enum(F->cls) ? 2 : 0) + (needs_outer(F->cls) ? 1 : 0);
        for (i = 0; i < F->mth->nparams; i++) base += ty_slots(F->mth->ptypes[i]);
        (void)slot;
        for (k = F->cls->captures; k; k = k->next) { emit_load_type(k->lv->type, base); base += ty_slots(k->lv->type); }
    } else if (c->fromsrc && c->ncaptures) jc_error(n->line, "unsupported: superclass %s captures local variables", c->simple);
    emit_invoke(183, c->name, "<init>", ctor_full_desc(c, m));
}
void gen_new_object(Node *n)
{
    Cls *c = n->ty->cls;
    Mth *m = (Mth *)n->sym;
    Capture *k;
    emit_cp(187, oc_class(F->oc, c->name));
    emit(89);
    if (c->fromsrc && needs_outer(c)) {
        if (n->d) gen_expr(n->d); else gen_this_of(c->outer);
    }
    gen_args(m, n->ty, n->b, n->ival2);
    if (c->fromsrc) for (k = c->captures; k; k = k->next) gen_load_captured(k->lv);
    if ((m->flags & M_PRIVATE) && m->owner != F->cls) m->flags |= 0x100000;
    emit_invoke(183, c->name, "<init>", ctor_full_desc(c, m));
}
static void gen_invoke(Node *n, Mth *m, Cls *qual, Type *qualty)
{
    int op;
    const char *owner = qual->name;
    if (qualty && qualty->kind == '[') owner = !strcmp(m->name, "clone") ? ty_desc(qualty) : "java/lang/Object";
    if (m->flags & M_STATIC) op = 184;
    else if (n->op == 1) { op = 183; owner = F->cls->super->name; }
    else if (m->flags & M_PRIVATE) {
        if (m->owner == F->cls) op = 183; else { m->flags |= 0x100000; op = 182; }
        owner = m->owner->name;
    } else if ((qual->flags & M_INTERFACE) && m->owner != cls_object()) op = 185;
    else { op = 182; if (m->owner == cls_object() && (qual->flags & M_INTERFACE)) owner = "java/lang/Object"; }
    emit_invoke(op, owner, m->name, m->desc);
}
void gen_call(Node *n)
{
    Mth *m = (Mth *)n->sym;
    Cls *qual;
    Type *recv = 0;
    if (n->op == 2 || n->op == 3) { gen_ctor_call(n); return; }
    if (!n->a) {
        qual = cls_at_level(n->aux2);
        recv = this_type(qual);
        if (!(m->flags & M_STATIC)) gen_this_hops(n->aux2);
    } else if (n->a->kind == N_SUPER) {
        recv = n->a->ty; qual = F->cls->super;
        emit(42);
    } else {
        recv = n->a->ty;
        if (recv->kind == 'T') recv = ty_erase(recv);
        qual = recv->kind == 'L' ? recv->cls : cls_object();
        if (is_type_node(n->a)) { if (!(m->flags & M_STATIC)) jc_error(n->line, "non-static method %s cannot be referenced from a static context", m->name); }
        else { gen_expr(n->a); if (m->flags & M_STATIC) pop_value(n->a->ty); }
    }
    gen_args(m, recv, n->b, n->ival2);
    gen_invoke(n, m, qual, recv && recv->kind == '[' ? recv : 0);
    if (n->ty->kind != 'V') gen_checkcast_if_needed(m->ret, n->ty);
}

/* ------------------------------------------------------------------ names and fields */
static void gen_field_value(Node *n, Fld *f)
{
    if ((f->flags & M_PRIVATE) && f->owner != F->cls) f->flags |= 0x100000;
    if (f->flags & M_STATIC) {
        if (n->kind == N_FIELD && n->flags == 2) { gen_expr(n->a); pop_value(n->a->ty); }
        emit_field(178, f->owner, f->name, f->type);
    } else {
        if (n->kind == N_FIELD) { if (n->a->kind == N_SUPER) emit(42); else gen_expr(n->a); }
        else gen_this_hops(n->aux2);
        emit_field(180, f->owner, f->name, f->type);
    }
    gen_checkcast_if_needed(f->type, n->ty);
}
void gen_expr(Node *n)
{
    if (!n->done) attr(n, 0);
    if (n->line) set_line(n->line);
    if (n->isconst) { gen_const(n); return; }
    switch (n->kind) {
    case N_LIT: emit(1); return;                                    /* null */
    case N_PAREN: gen_expr(n->a); return;
    case N_NAME:
        switch (n->aux) {
        case 1: gen_load_local((Local *)n->sym); return;
        case 2: gen_field_value(n, (Fld *)n->sym); return;
        case 4: {
            Local *lv = (Local *)n->sym;
            Capture *k = get_capture(cls_at_level(n->aux2), lv, 1);
            gen_this_hops(n->aux2);
            emit_field(180, cls_at_level(n->aux2), k->fname, lv->type);
            return;
        }
        }
        jc_error(n->line, "cannot find symbol: variable %s", n->name);
        return;
    case N_FIELD:
        if (n->aux == 6) { gen_expr(n->a); emit(190); return; }
        if (n->aux == 1) { gen_field_value(n, (Fld *)n->sym); return; }
        jc_error(n->line, "cannot find symbol: %s", n->name);
        return;
    case N_THIS: gen_this_hops(n->aux2); return;
    case N_SUPER: emit(42); return;
    case N_CALL: gen_call(n); return;
    case N_NEW: gen_new_object(n); return;
    default: gen_misc(n);
    }
}
void gen_discard(Node *n)
{
    if (!n->done) attr(n, 0);
    if (n->line) set_line(n->line);
    if (n->kind == N_ASSIGN) { gen_assign(n, 0); return; }
    if ((n->kind == N_UNARY && (n->op == TK_INC || n->op == TK_DEC)) || n->kind == N_POSTFIX) { gen_incdec(n, 0); return; }
    if (n->kind == N_PAREN) { gen_discard(n->a); return; }
    if (!(n->kind == N_CALL || n->kind == N_NEW)) { jc_error(n->line, "not a statement"); return; }
    {
        Type *saved = n->ty;
        if (n->kind == N_CALL && n->sym && n->op < 2) n->ty = ((Mth *)n->sym)->ret;     /* no checkcast on a discarded value */
        gen_expr(n);
        if (n->ty->kind != 'V') pop_value(n->ty);
        n->ty = saved;
    }
}
