/* jcstmt.c: statement code generation */
#include "jc2.h"

static char *pend_label;                      /* label directly in front of the statement being generated */
static char *lc_name[128]; static Cls *lc_cls[128]; static int lc_n;
static Cls *local_class_hook(const char *name)
{
    int i;
    for (i = lc_n - 1; i >= 0; i--) if (!strcmp(lc_name[i], name)) return lc_cls[i];
    return 0;
}
void jc_stmt_init(void) { jc_local_class = local_class_hook; lc_n = 0; }

Local *declare_local(const char *name, Type *t)
{
    Local *l;
    for (l = F->locals; l; l = l->next) if (!strcmp(l->name, name)) { jc_error(F->line, "variable %s is already defined in method %s", name, F->mth ? F->mth->name : "<init>"); break; }
    return new_local(name, t);
}

/* ------------------------------------------------------------------ jump contexts, finally */
static Jctx *push_jctx(int kind)
{
    Jctx *j = (Jctx *)jc_alloc(sizeof(Jctx));
    j->kind = kind; j->up = F->jc; F->jc = j;
    return j;
}
static void add_gap_start(Jctx *j)
{
    if (j->ngaps * 2 + 2 > j->capgaps) {
        int nc = j->capgaps ? j->capgaps * 2 : 8, i;
        int *ng = (int *)jc_alloc(nc * (int)sizeof(int));
        for (i = 0; i < j->ngaps * 2; i++) ng[i] = j->gaps[i];
        j->gaps = ng; j->capgaps = nc;
    }
    j->gaps[j->ngaps * 2] = PC; j->gaps[j->ngaps * 2 + 1] = -1;
    j->ngaps++;
}
void gen_unwind(Jctx *to)
{
    Jctx *saved = F->jc, *j;
    for (j = saved; j && j != to; j = j->up) {
        if (j->kind == J_FIN) {
            add_gap_start(j);
            if (j->fin) { F->jc = j->up; gen_stmt(j->fin); F->jc = saved; }
        } else if (j->kind == J_SYNC) {
            add_gap_start(j);
            emit_local(25, j->slot);
            emit(195);
        }
    }
    F->jc = saved;
}
void gen_unwind_end(Jctx *to)
{
    Jctx *j;
    for (j = F->jc; j && j != to; j = j->up)
        if ((j->kind == J_FIN || j->kind == J_SYNC) && j->ngaps && j->gaps[j->ngaps * 2 - 1] < 0) j->gaps[j->ngaps * 2 - 1] = PC;
}
static void add_ranges(Jctx *j, int from, int to, int handler, int type)
{
    int pos = from, i;
    for (i = 0; i < j->ngaps; i++) {
        int gs = j->gaps[2 * i], ge = j->gaps[2 * i + 1];
        if (ge < 0) ge = to;
        if (ge <= pos || gs >= to) continue;
        if (gs > pos) add_catch(pos, gs < to ? gs : to, handler, type);
        if (ge > pos) pos = ge;
    }
    if (pos < to) add_catch(pos, to, handler, type);
}

/* ------------------------------------------------------------------ blocks */
static void scope_begin(Local **sl, int *sn, int *slc) { *sl = F->locals; *sn = F->nextslot; *slc = lc_n; }
static void scope_end(Local *sl, int sn, int slc) { F->locals = sl; F->nextslot = sn; lc_n = slc; }
void gen_block_stmts(Node *list)
{
    Node *s;
    for (s = list; s; s = s->next) gen_stmt(s);
}
static void gen_block(Node *n)
{
    Local *sl; int sn, slc;
    scope_begin(&sl, &sn, &slc);
    gen_block_stmts(n->a);
    scope_end(sl, sn, slc);
}
static void gen_localvar(Node *n)
{
    Type *bt = resolve_type(n->a, F->cls, F->mth);
    Node *v;
    for (v = n->b; v; v = v->next) {
        Type *t = bt;
        Local *lv;
        int k;
        for (k = 0; k < v->ival; k++) t = ty_array(t);
        if (t->kind == 'V') jc_error(n->line, "illegal start of expression");
        lv = declare_local(v->name, t);
        if (!v->a) continue;
        set_line(v->line ? v->line : n->line);
        if (v->a->kind == N_ARRAYLIT) { attr(v->a, t); gen_array_lit(v->a, t); gen_store_local(lv); continue; }
        attr(v->a, t);
        if (v->a->ty->kind == 'V') jc_error(n->line, "'void' type not allowed here");
        check_assign(v->a, t, n->line);
        gen_expr_to(v->a, t);
        gen_store_local(lv);
        if ((n->flags & M_FINAL) && v->a->isconst && (ty_isprim(t) || ty_isstring(t)) && ty_isprim(v->a->ty) == ty_isprim(t)) {
            Node tmp = *v->a;
            if (ty_isprim(t) && t->kind != 'Z' && tmp.ty->kind != t->kind) const_convert(&tmp, t);
            lv->hasconst = 1; lv->cv0 = tmp.cv0; lv->cv1 = tmp.cv1; lv->cstr = tmp.cstr;
        }
    }
}
static void gen_localclass(Node *n)
{
    Node *cd = n->a;
    Cls *outer = F->cls, *c;
    if (n->done) { if (lc_n < 128) { lc_name[lc_n] = cd->name; lc_cls[lc_n++] = (Cls *)n->sym; } return; }
    n->done = 1;
    c = cls_new_source(jc_fmt("%s$%d%s", outer->name, ++outer->nanon, cd->name), cd, outer);
    c->islocal = 1;
    c->defscope = F->locals;
    c->hasouterthis = !F->isstatic && cd->op == 1;
    c->isinner = 0;
    if (cd->op == 1) c->flags &= ~M_STATIC;
    c->unit = outer->unit; c->pkg = outer->pkg;
    n->sym = c;
    if (lc_n < 128) { lc_name[lc_n] = cd->name; lc_cls[lc_n++] = c; }
    cls_declare(c);
    compile_class(c);
}

/* ------------------------------------------------------------------ loops */
static Jctx *loop_ctx(Label *brk, Label *cont)
{
    Jctx *j = push_jctx(J_LOOP);
    j->brk = brk; j->cont = cont;
    j->label = pend_label; pend_label = 0;
    return j;
}
static void gen_while(Node *n)
{
    Label *top = new_label(), *end = new_label();
    Jctx *j;
    attr_cond(n->a);
    j = loop_ctx(end, top);
    place(top);
    gen_cond(n->a, end, 0);
    gen_stmt(n->b);
    emit_jump(167, top);
    place(end);
    F->jc = j->up;
}
static void gen_do(Node *n)
{
    Label *top = new_label(), *cont = new_label(), *end = new_label();
    Jctx *j = loop_ctx(end, cont);
    place(top);
    gen_stmt(n->b);
    place(cont);
    attr_cond(n->a);
    gen_cond(n->a, top, 1);
    place(end);
    F->jc = j->up;
}
static void gen_for(Node *n)
{
    Label *top = new_label(), *cont = new_label(), *end = new_label();
    Jctx *j;
    Local *sl; int sn, slc;
    Node *s;
    char *lab = pend_label;
    pend_label = 0;
    scope_begin(&sl, &sn, &slc);
    for (s = n->a; s; s = s->next) { if (s->kind == N_LOCAL) gen_stmt(s); else { set_line(s->line); gen_discard(s->kind == N_EXPRSTMT ? s->a : s); } }
    pend_label = lab;
    j = loop_ctx(end, cont);
    place(top);
    if (n->b) { attr_cond(n->b); gen_cond(n->b, end, 0); }
    gen_stmt(n->d);
    place(cont);
    for (s = n->c; s; s = s->next) { set_line(s->line); gen_discard(s->kind == N_EXPRSTMT ? s->a : s); }
    emit_jump(167, top);
    place(end);
    F->jc = j->up;
    scope_end(sl, sn, slc);
}
static Type *iter_elem(Type *t)
{
    Type *as = t->kind == 'L' ? ty_supertype_as(t, cls_find("java/lang/Iterable")) : 0;
    if (as && as->nargs == 1) { Type *a = as->args[0]; if (a->wild == '-' || a->wild == '?') return ty_object(); return a; }
    return ty_object();
}
static void gen_foreach(Node *n)
{
    Type *vt = resolve_type(n->a, F->cls, F->mth), *it = attr(n->b, 0);
    Label *top = new_label(), *cont = new_label(), *end = new_label();
    Local *sl; int sn, slc;
    Jctx *j;
    char *lab = pend_label;
    pend_label = 0;
    scope_begin(&sl, &sn, &slc);
    if (it->kind == '[') {
        Local *arr = new_local("$arr", it), *len = new_local("$len", ty_prim('I')), *idx = new_local("$i", ty_prim('I')), *var;
        gen_expr(n->b); gen_store_local(arr);
        gen_load_local(arr); emit(190); gen_store_local(len);
        emit_iconst(0); gen_store_local(idx);
        var = declare_local(n->name, vt);
        pend_label = lab;
        j = loop_ctx(end, cont);
        place(top);
        gen_load_local(idx); gen_load_local(len);
        emit_jump(162, end);                                /* if_icmpge */
        gen_load_local(arr); gen_load_local(idx);
        emit_xaload(ty_erase(it->elem));
        if (!assign_conv_ok(vt, it->elem, 0)) jc_error(n->line, "incompatible types: %s cannot be converted to %s", ty_str(it->elem), ty_str(vt));
        gen_conv(it->elem, vt);
        gen_store_local(var);
        gen_stmt(n->c);
        place(cont);
        emit_iinc(idx->slot, 1);
        emit_jump(167, top);
        place(end);
        F->jc = j->up;
    } else {
        Local *iter, *var;
        Type *et = iter_elem(it);
        if (it->kind != 'L' || !cls_subclass(it->cls, cls_find("java/lang/Iterable"))) { jc_error(n->line, "for-each not applicable to expression type %s", ty_str(it)); return; }
        iter = new_local("$it", ty_class(cls_find("java/util/Iterator")));
        gen_expr(n->b);
        emit_invoke(185, "java/lang/Iterable", "iterator", "()Ljava/util/Iterator;");
        gen_store_local(iter);
        var = declare_local(n->name, vt);
        pend_label = lab;
        j = loop_ctx(end, cont);
        place(cont);
        gen_load_local(iter);
        emit_invoke(185, "java/util/Iterator", "hasNext", "()Z");
        emit_jump(153, end);
        gen_load_local(iter);
        emit_invoke(185, "java/util/Iterator", "next", "()Ljava/lang/Object;");
        if (ty_isprim(vt)) { Type *b = ty_unboxed(et) ? et : ty_boxed(vt); emit_checkcast(b); gen_conv(b, vt); }
        else if (!assign_conv_ok(vt, et, 0) && !is_castable(vt, et)) jc_error(n->line, "incompatible types: %s cannot be converted to %s", ty_str(et), ty_str(vt));
        else gen_cast_conv(ty_object(), vt);
        gen_store_local(var);
        gen_stmt(n->c);
        emit_jump(167, cont);
        place(end);
        F->jc = j->up;
    }
    scope_end(sl, sn, slc);
}

/* ------------------------------------------------------------------ break / continue / return / throw */
static void gen_break_continue(Node *n)
{
    Jctx *j;
    int isbreak = n->kind == N_BREAK;
    for (j = F->jc; j; j = j->up) {
        if (n->name) { if (j->label && !strcmp(j->label, n->name)) break; }
        else if (j->kind == J_LOOP || (isbreak && j->kind == J_SWITCH)) break;
    }
    if (!j) { jc_error(n->line, n->name ? "undefined label: %s" : (isbreak ? "break outside switch or loop" : "continue outside of loop"), n->name); return; }
    if (!isbreak && j->kind != J_LOOP) { jc_error(n->line, "not a loop label: %s", n->name); return; }
    gen_unwind(j);
    emit_jump(167, isbreak ? j->brk : j->cont);
    gen_unwind_end(j);
}
static int has_unwind(void)
{
    Jctx *j;
    for (j = F->jc; j; j = j->up) if (j->kind == J_FIN || j->kind == J_SYNC) return 1;
    return 0;
}
static void gen_return(Node *n)
{
    Type *rt = F->ret;
    if (!n->a) {
        if (rt->kind != 'V') { jc_error(n->line, "incompatible types: missing return value"); return; }
        gen_unwind(0);
        emit(177);
        gen_unwind_end(0);
        return;
    }
    if (rt->kind == 'V') { attr(n->a, 0); jc_error(n->line, "incompatible types: unexpected return value"); return; }
    attr(n->a, rt);
    if (n->a->ty->kind == 'V') { jc_error(n->line, "'void' type not allowed here"); return; }
    check_assign(n->a, rt, n->line);
    gen_expr_to(n->a, rt);
    if (has_unwind()) {
        int slot = alloc_slots(ty_slots(rt));
        emit_store_type(rt, slot);
        gen_unwind(0);
        emit_load_type(rt, slot);
        emit_return_for(rt);
        gen_unwind_end(0);
    } else emit_return_for(rt);
}

/* ------------------------------------------------------------------ switch */
static int enum_ordinal(Cls *c, const char *name)
{
    Fld *f;
    int i = 0;
    cls_load(c);
    for (f = c->fields; f; f = f->next) if (f->flags & M_ENUM) { if (!strcmp(f->name, name)) return i; i++; }
    return -1;
}
typedef struct SwCase { int key; char *skey; Label *lab; } SwCase;
static void sort_cases(SwCase *a, int n)
{
    int i, j;
    for (i = 1; i < n; i++) {
        SwCase t = a[i];
        for (j = i - 1; j >= 0 && a[j].key > t.key; j--) a[j + 1] = a[j];
        a[j + 1] = t;
    }
}
static void emit_int_switch(SwCase *cs, int n, Label *dflt)
{
    int i;
    sort_cases(cs, n);
    for (i = 1; i < n; i++) if (cs[i].key == cs[i - 1].key) { jc_error(F->line, "duplicate case label"); return; }
    if (n == 0) { emit(87); emit_jump(167, dflt); return; }
    {
        int lo = cs[0].key, hi = cs[n - 1].key;
        double range = (double)hi - (double)lo + 1;
        if (4 + range + 9 <= 3 + 2 * n + 3 * n) {
            Label **t = (Label **)jc_alloc((int)range * (int)sizeof(Label *) + 4);
            int k = 0;
            for (i = 0; i < (int)range; i++) t[i] = (k < n && cs[k].key == lo + i) ? cs[k++].lab : dflt;
            emit_tableswitch(lo, hi, t, dflt);
        } else {
            int *keys = (int *)jc_alloc(n * (int)sizeof(int));
            Label **t = (Label **)jc_alloc(n * (int)sizeof(Label *));
            for (i = 0; i < n; i++) { keys[i] = cs[i].key; t[i] = cs[i].lab; }
            emit_lookupswitch(n, keys, t, dflt);
        }
    }
}
static void gen_switch(Node *n)
{
    Type *st = attr(n->a, 0), *ut = ty_isprim(st) ? st : (ty_unboxed(st) ? ty_unboxed(st) : st);
    Node *c, *l;
    int ncases = 0, mode;                       /* 1 int, 2 string, 3 enum */
    SwCase *cs;
    Label *end = new_label(), *dflt = end;
    Jctx *j;
    Local *sl; int sn, slc;
    Cls *ecls = 0;
    int total = 0;
    for (c = n->b; c; c = c->next) total += jc_list_len(c->a) + 1;
    cs = (SwCase *)jc_alloc((total + 1) * (int)sizeof(SwCase));
    if (ut->kind == 'B' || ut->kind == 'S' || ut->kind == 'C' || ut->kind == 'I') mode = 1;
    else if (ty_isstring(st)) mode = 2;
    else if (st->kind == 'L' && cls_is_enum(st->cls)) { mode = 3; ecls = st->cls; }
    else { jc_error(n->line, "incompatible types: %s cannot be converted to int", ty_str(st)); return; }
    scope_begin(&sl, &sn, &slc);
    for (c = n->b; c; c = c->next) {
        Label *lab = new_label();
        c->sym = lab;
        if (c->op == 1) { if (dflt != end) jc_error(c->line, "duplicate default label"); dflt = lab; }
        for (l = c->a; l; l = l->next) {
            SwCase *k = &cs[ncases++];
            k->lab = lab;
            if (mode == 3) {
                int o;
                if (l->kind != N_NAME) { jc_error(l->line, "an enum switch case label must be the unqualified name of an enumeration constant"); return; }
                o = enum_ordinal(ecls, l->name);
                if (o < 0) { jc_error(l->line, "an enum switch constant %s is not a member of %s", l->name, ecls->simple); return; }
                k->key = o;
            } else {
                attr(l, mode == 1 ? ty_prim('I') : ty_string());
                if (!l->isconst) { jc_error(l->line, "constant expression required"); return; }
                if (mode == 1) { if (!assign_conv_ok(ut, l->ty, l)) jc_error(l->line, "incompatible types: %s cannot be converted to %s", ty_str(l->ty), ty_str(ut)); k->key = l->cv0; }
                else { if (!ty_isstring(l->ty)) jc_error(l->line, "incompatible types: %s cannot be converted to String", ty_str(l->ty)); k->skey = l->cstr; }
            }
        }
    }
    j = push_jctx(J_SWITCH);
    j->brk = end;
    j->label = pend_label; pend_label = 0;
    if (mode == 2) {
        Local *tmp = new_local("$sw", ty_string());
        int i;
        gen_expr(n->a); gen_store_local(tmp);
        for (i = 0; i < ncases; i++) {
            gen_load_local(tmp);
            emit_sconst(cs[i].skey);
            emit_invoke(182, "java/lang/String", "equals", "(Ljava/lang/Object;)Z");
            emit_jump(154, cs[i].lab);
        }
        emit_jump(167, dflt);
    } else {
        if (mode == 3) { gen_expr(n->a); emit_invoke(182, ecls->name, "ordinal", "()I"); }
        else gen_expr_to(n->a, ty_prim('I'));
        emit_int_switch(cs, ncases, dflt);
    }
    for (c = n->b; c; c = c->next) {
        Label *lab = (Label *)c->sym;
        if (!lab->nfix && F->code.reach == 0 && lab->pos < 0) { /* label with no incoming jump */ }
        place(lab);
        F->code.reach = 1;
        gen_block_stmts(c->b);
    }
    place(end);
    F->jc = j->up;
    scope_end(sl, sn, slc);
}

/* ------------------------------------------------------------------ try / synchronized */
static Node *mk(int kind, int line) { return jc_node(kind, line); }
static Node *rewrite_resources(Node *t)
{
    /* try (R r = init; ...) body  ==>  { R r = init; try { <rest> } finally { if (r != null) r.close(); } } */
    Node *res = t->a, *blk, *inner, *fin, *cond, *call, *ifn, *nul, *nm, *body;
    if (!res) return t->b;
    if (res->kind != N_LOCAL) { jc_error(t->line, "unsupported resource in try-with-resources (must be a declaration)"); return t->b; }
    {
        Node rest = *t;
        rest.a = res->next;
        body = rewrite_resources(&rest);
    }
    blk = mk(N_BLOCK, t->line);
    {
        Node *decl = mk(N_LOCAL, res->line);
        *decl = *res; decl->next = 0;
        inner = mk(N_TRY, t->line);
        inner->b = body;
        fin = mk(N_BLOCK, t->line);
        ifn = mk(N_IF, t->line);
        cond = mk(N_BINARY, t->line); cond->op = TK_NE;
        nm = mk(N_NAME, t->line); nm->name = res->b->name;
        nul = mk(N_LIT, t->line); nul->op = L_NULL;
        cond->a = nm; cond->b = nul;
        call = mk(N_CALL, t->line); call->name = "close";
        { Node *nm2 = mk(N_NAME, t->line); nm2->name = res->b->name; call->a = nm2; }
        { Node *es = mk(N_EXPRSTMT, t->line); es->a = call; ifn->b = es; }
        ifn->a = cond;
        fin->a = ifn;
        inner->d = fin;
        decl->next = inner;
        blk->a = decl;
    }
    return blk;
}
static void normal_exit(Jctx *j, Node *fin, Label *end)
{
    if (fin) {
        Jctx *s = F->jc;
        add_gap_start(j);
        F->jc = j->up; gen_stmt(fin); F->jc = s;
    }
    if (F->code.reach) emit_jump(167, end);
    if (fin && j->ngaps) j->gaps[j->ngaps * 2 - 1] = PC;
}
static void gen_try(Node *n)
{
    Node *body, *c;
    Jctx *j;
    Label *end = new_label();
    int start, bodyend, hasfin = n->d != 0, handler_end_pc;
    int base = F->code.depth;
    Local *sl; int sn, slc;
    if (n->a) {
        Node *w = mk(N_TRY, n->line), *b2;
        b2 = rewrite_resources(n);
        if (!n->c && !n->d) { gen_stmt(b2); return; }
        w->b = b2; w->c = n->c; w->d = n->d;
        gen_try(w);
        return;
    }
    body = n->b;
    j = push_jctx(J_FIN);
    j->fin = n->d;
    start = PC;
    gen_stmt(body);
    bodyend = PC;
    if (F->code.reach) normal_exit(j, n->d, end);
    handler_end_pc = PC;
    F->jc = j;                                   /* catch blocks and the finally handler are still inside this try for gaps */
    for (c = n->c; c; c = c->next) {
        Node *t;
        int hpc = PC;
        Local *lv;
        Type *ct = 0;
        scope_begin(&sl, &sn, &slc);
        F->code.depth = base + 1; if (F->code.depth > F->code.maxdepth) F->code.maxdepth = F->code.depth;
        F->code.reach = 1;
        for (t = c->a; t; t = t->next) {
            Type *tt = resolve_type(t, F->cls, F->mth);
            if (tt->kind != 'L' || !cls_subclass(tt->cls, cls_find("java/lang/Throwable"))) { jc_error(c->line, "incompatible types: %s cannot be converted to Throwable", ty_str(tt)); continue; }
            if (!ct) ct = tt; else ct = ty_lub(ct, tt);
            add_ranges(j, start, bodyend, hpc, oc_class(F->oc, tt->cls->name));
        }
        if (!ct) ct = ty_class(cls_find("java/lang/Throwable"));
        lv = declare_local(c->name, ct);
        gen_store_local(lv);
        F->jc = j;
        gen_stmt(c->b);
        if (F->code.reach) normal_exit(j, n->d, end);
        scope_end(sl, sn, slc);
        handler_end_pc = PC;
    }
    if (hasfin) {
        int hpc = PC, slot;
        F->code.depth = base + 1; if (F->code.depth > F->code.maxdepth) F->code.maxdepth = F->code.depth;
        F->code.reach = 1;
        add_ranges(j, start, handler_end_pc, hpc, 0);
        slot = alloc_slots(1);
        emit_local(58, slot);
        { Jctx *s = F->jc; F->jc = j->up; gen_stmt(n->d); F->jc = s; }
        if (F->code.reach) { emit_local(25, slot); emit(191); }
    }
    F->jc = j->up;
    place(end);
    F->code.depth = base;
}
static void gen_sync(Node *n)
{
    Type *t = attr(n->a, 0);
    Jctx *j;
    int lock, start, bodyend, hpc, ex;
    Label *end = new_label();
    int base = F->code.depth;
    if (ty_isprim(t)) { jc_error(n->line, "unexpected type: required reference, found %s", ty_str(t)); return; }
    lock = alloc_slots(1);
    gen_expr(n->a);
    emit(89);
    emit_local(58, lock);
    emit(194);
    j = push_jctx(J_SYNC);
    j->slot = lock;
    start = PC;
    gen_stmt(n->b);
    bodyend = PC;
    if (F->code.reach) { emit_local(25, lock); emit(195); emit_jump(167, end); }
    hpc = PC;
    F->code.depth = base + 1; if (F->code.depth > F->code.maxdepth) F->code.maxdepth = F->code.depth;
    F->code.reach = 1;
    add_ranges(j, start, bodyend + 0, hpc, 0);
    ex = alloc_slots(1);
    emit_local(58, ex);
    emit_local(25, lock); emit(195);
    emit_local(25, ex); emit(191);
    F->jc = j->up;
    place(end);
    F->code.depth = base;
}

/* ------------------------------------------------------------------ dispatcher */
static void gen_stmt1(Node *n)
{
    set_line(n->line);
    switch (n->kind) {
    case N_BLOCK: gen_block(n); return;
    case N_LOCAL: gen_localvar(n); return;
    case N_EXPRSTMT: gen_discard(n->a); return;
    case N_IF: {
        Label *el = new_label(), *end;
        int reach0 = F->code.reach;
        attr_cond(n->a);
        gen_cond(n->a, el, 0);
        { Local *sl; int sn, slc; scope_begin(&sl, &sn, &slc); gen_stmt(n->b); scope_end(sl, sn, slc); }
        if (n->c) {
            end = new_label();
            if (F->code.reach) emit_jump(167, end);
            place(el);
            { Local *sl; int sn, slc; scope_begin(&sl, &sn, &slc); gen_stmt(n->c); scope_end(sl, sn, slc); }
            place(end);
        } else { place(el); if (reach0) F->code.reach = 1; }
        return;
    }
    case N_WHILE: gen_while(n); return;
    case N_DO: gen_do(n); return;
    case N_FOR: gen_for(n); return;
    case N_FOREACH: gen_foreach(n); return;
    case N_RETURN: gen_return(n); return;
    case N_BREAK: case N_CONTINUE: gen_break_continue(n); return;
    case N_THROW: {
        Type *t = attr(n->a, 0);
        if (t->kind != 'N' && !(t->kind == 'L' && cls_subclass(t->cls, cls_find("java/lang/Throwable")))) { jc_error(n->line, "incompatible types: %s cannot be converted to Throwable", ty_str(t)); return; }
        gen_expr(n->a);
        emit(191);
        return;
    }
    case N_TRY: gen_try(n); return;
    case N_SWITCH: gen_switch(n); return;
    case N_SYNC: gen_sync(n); return;
    case N_LABEL: {
        Node *s = n->a;
        if (s->kind == N_WHILE || s->kind == N_DO || s->kind == N_FOR || s->kind == N_FOREACH || s->kind == N_SWITCH) { pend_label = n->name; gen_stmt(s); pend_label = 0; }
        else {
            Jctx *j = push_jctx(J_LABEL);
            Label *end = new_label();
            j->label = n->name; j->brk = end;
            gen_stmt(s);
            place(end);
            F->jc = j->up;
        }
        return;
    }
    case N_EMPTY: return;
    case N_LOCALCLASS: gen_localclass(n); return;
    case N_ASSERT: return;                                   /* assertions are disabled at run time by default */
    }
    jc_error(n->line, "not a statement");
}
void gen_stmt(Node *n)
{
    jmp_buf jb;
    jmp_buf *saved = jc_stmt_jmp;
    CFrame *sf = F;
    Local *sl = F->locals;
    int sn = F->nextslot, sdepth = F->code.depth, slc = lc_n;
    Jctx *sj = F->jc;
    char *sp = pend_label;
    jc_stmt_jmp = &jb;
    if (setjmp(jb) == 0) gen_stmt1(n);
    else {
        F = sf;
        if (n->kind != N_LOCAL) { F->locals = sl; F->nextslot = sn; lc_n = slc; }
        F->jc = sj; F->code.depth = sdepth; F->code.reach = 1; pend_label = sp;
    }
    jc_stmt_jmp = saved;
}
