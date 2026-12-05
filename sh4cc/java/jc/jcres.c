/* jcres.c: symbol lookup, overload resolution, generic inference, conversions */
#include "jc2.h"

int is_varargs(Mth *m) { return m->decl ? (m->flags & M_VARARGS) != 0 : (m->flags & 0x80) != 0; }
Type *ty_erase(Type *t)
{
    if (t->kind == 'T') return ty_erase(ty_erase_tvar(t));
    if (t->kind == 'L' && (t->nargs || t->wild)) return ty_class(t->cls);
    if (t->kind == '[') { Type *e = ty_erase(t->elem); return e == t->elem ? t : ty_array(e); }
    return t;
}
int needs_outer(Cls *c) { return c->hasouterthis; }

/* ------------------------------------------------------------------ variables */
Capture *get_capture(Cls *c, Local *lv, int create)
{
    Capture *k;
    int n = 0;
    for (k = c->captures; k; k = k->next) { if (k->lv == lv) return k; n++; }
    if (!create) return 0;
    k = (Capture *)jc_alloc(sizeof(Capture));
    k->lv = lv;
    k->fname = jc_fmt("val$%s", lv->name);
    { Capture *o; for (o = c->captures; o; o = o->next) if (!strcmp(o->fname, k->fname)) k->fname = jc_fmt("val$%s$%d", lv->name, n); }
    /* append, keeping declaration order stable for constructor arguments */
    if (!c->captures) c->captures = k;
    else { Capture *t = c->captures; while (t->next) t = t->next; t->next = k; }
    c->ncaptures++;
    return k;
}
int lookup_var(const char *name, VarRef *r)
{
    Local *l;
    Cls *c = F->cls;
    int level = 0;
    for (l = F->locals; l; l = l->next) if (!strcmp(l->name, name)) { r->kind = 1; r->lv = l; r->level = 0; return 1; }
    while (c) {
        Fld *f = cls_field(c, name);
        if (f) { r->kind = 2; r->f = f; r->level = level; r->at = c; return 1; }
        for (l = c->defscope; l; l = l->next) if (!strcmp(l->name, name)) {
            r->kind = 4; r->lv = l; r->level = level; r->at = c;
            get_capture(c, l, 1);
            return 1;
        }
        c = c->outer; level++;
    }
    return 0;
}
Cls *cls_at_level(int level)
{
    Cls *c = F->cls;
    while (level-- > 0 && c) c = c->outer;
    return c;
}
int outer_ok(int level)
{
    Cls *c = F->cls;
    int i;
    if (F->isstatic && level == 0) return 0;
    if (level == 0) return 1;
    if (F->isstatic) return 0;
    for (i = 0; i < level; i++) { if (!c || !needs_outer(c)) return 0; c = c->outer; }
    return 1;
}

/* ------------------------------------------------------------------ constants of fields */
CFrame *enter_frame(Cls *c, int isstatic)
{
    CFrame *old = F, *tmp = (CFrame *)jc_alloc(sizeof(CFrame));
    tmp->cls = c; tmp->isstatic = isstatic; tmp->nextslot = tmp->maxslot = 1; tmp->oc = c->out; tmp->code.reach = 1;
    F = tmp;
    return old;
}
Type *this_type(Cls *c)
{
    Type *t;
    int i;
    cls_load(c);
    if (!c->ntparams) return ty_class(c);
    t = (Type *)jc_alloc(sizeof(Type));
    t->kind = 'L'; t->cls = c; t->nargs = c->ntparams;
    t->args = (Type **)jc_alloc(c->ntparams * (int)sizeof(Type *) + 4);
    for (i = 0; i < c->ntparams; i++) {
        Type *v = (Type *)jc_alloc(sizeof(Type));
        v->kind = 'T'; v->tvar = c->tparams[i]; v->bound = c->tbounds ? c->tbounds[i] : 0;
        t->args[i] = v;
    }
    return t;
}
static int simple_const_expr(Node *n)
{
    switch (n->kind) {
    case N_LIT: case N_NAME: return 1;
    case N_FIELD: return simple_const_expr(n->a);
    case N_PAREN: return simple_const_expr(n->a);
    case N_UNARY: return n->op != TK_INC && n->op != TK_DEC && simple_const_expr(n->a);
    case N_BINARY: return simple_const_expr(n->a) && simple_const_expr(n->b);
    case N_COND: return simple_const_expr(n->a) && simple_const_expr(n->b) && simple_const_expr(n->c);
    case N_CAST: return simple_const_expr(n->b);
    }
    return 0;
}
Fld *field_const(Fld *f)
{
    CFrame *old;
    Node *e;
    if (f->constdone) return f;
    f->constdone = 1;
    if (!(f->flags & M_FINAL) || !f->init || !f->owner->fromsrc) return f;
    if (!(ty_isprim(f->type) || ty_isstring(f->type))) return f;
    e = f->init;
    if (!simple_const_expr(e)) return f;
    old = enter_frame(f->owner, (f->flags & M_STATIC) != 0);
    attr(e, f->type);
    F = old;
    if (e->isconst && assign_conv_ok(f->type, e->ty, e)) {
        if (ty_isprim(f->type) && !ty_same(f->type, e->ty)) const_convert(e, f->type);
        f->hasconst = 1; f->cv0 = e->cv0; f->cv1 = e->cv1; f->cstr = e->cstr;
    }
    return f;
}

/* ------------------------------------------------------------------ conversions */
static int fits(Node *e, char to)
{
    int v = e->cv0;
    if (to == 'B') return v >= -128 && v <= 127;
    if (to == 'S') return v >= -32768 && v <= 32767;
    if (to == 'C') return v >= 0 && v <= 65535;
    return 0;
}
static int intlike(char k) { return k == 'B' || k == 'S' || k == 'C' || k == 'I'; }
int assign_conv_ok(Type *to, Type *from, Node *e)
{
    Type *u;
    if (to->kind == 'V' || from->kind == 'V') return 0;
    if (ty_assignable(to, from)) return 1;
    if (ty_isprim(to) && ty_isprim(from)) return e && e->isconst && intlike(from->kind) && intlike(to->kind) && to->kind != 'I' && fits(e, to->kind);
    if (ty_isprim(to)) { u = ty_unboxed(from); return u && ty_assignable(to, u); }
    if (ty_isprim(from)) {
        if (ty_assignable(to, ty_boxed(from))) return 1;
        if (e && e->isconst && intlike(from->kind) && to->kind == 'L') {
            const char *n = to->cls->name;
            if (!strcmp(n, "java/lang/Byte")) return fits(e, 'B');
            if (!strcmp(n, "java/lang/Short")) return fits(e, 'S');
            if (!strcmp(n, "java/lang/Character")) return fits(e, 'C');
        }
    }
    return 0;
}
int is_castable(Type *to, Type *from)
{
    Type *u;
    if (to->kind == 'T') to = ty_erase_tvar(to);
    if (from->kind == 'T') from = ty_erase_tvar(from);
    if (ty_isprim(to) && ty_isprim(from)) return (to->kind == 'Z') == (from->kind == 'Z');
    if (ty_isprim(to)) { u = ty_unboxed(from); if (u) return ty_assignable(to, u); return from->kind == 'L' && (from->cls == cls_object() || !strcmp(from->cls->name, "java/lang/Number") || !strcmp(from->cls->name, "java/lang/Comparable")); }
    if (ty_isprim(from)) return ty_assignable(to, ty_boxed(from));
    if (from->kind == 'N') return 1;
    if (to->kind == 'L' && from->kind == 'L') {
        cls_load(to->cls); cls_load(from->cls);
        if (cls_subclass(to->cls, from->cls) || cls_subclass(from->cls, to->cls)) return 1;
        if ((to->cls->flags & M_INTERFACE) && !(from->cls->flags & M_FINAL)) return 1;
        if ((from->cls->flags & M_INTERFACE) && !(to->cls->flags & M_FINAL)) return 1;
        return 0;
    }
    if (to->kind == '[' && from->kind == '[') {
        if (ty_isprim(to->elem) || ty_isprim(from->elem)) return ty_same(to->elem, from->elem);
        return is_castable(to->elem, from->elem);
    }
    if (from->kind == 'L') return ty_assignable(from, to);
    return ty_assignable(to, from);
}

/* ------------------------------------------------------------------ generics */
Type *method_param(Mth *m, Type *recv, int i)
{
    Type *p = m->ptypes[i];
    Type *as;
    if (recv && recv->kind == 'L' && recv->nargs && m->owner->ntparams) {
        as = ty_supertype_as(recv, m->owner);
        if (as) p = ty_subst(p, m->owner, as);
    }
    return p;
}
static int arg_ok(Type *formal, Type *actual, int phase)
{
    Type *u;
    if (formal->kind == 'T') formal = ty_erase_tvar(formal);
    if (actual->kind == 'V') return 0;
    if (ty_isprim(formal)) {
        if (ty_isprim(actual)) return ty_assignable(formal, actual);
        if (phase < 2) return 0;
        u = ty_unboxed(actual);
        return u && ty_assignable(formal, u);
    }
    if (ty_isprim(actual)) return phase >= 2 && ty_assignable(formal, ty_boxed(actual));
    return ty_assignable(formal, actual);
}
int method_applicable(Mth *m, Type *recv, Node *args, int phase, Type ***unused, int *nout)
{
    int na = jc_list_len(args), i;
    Node *a;
    (void)unused; (void)nout;
    if (phase < 3) {
        if (na != m->nparams) return 0;
        for (a = args, i = 0; a; a = a->next, i++) if (!arg_ok(method_param(m, recv, i), a->ty, phase)) return 0;
        return 1;
    }
    if (!is_varargs(m) || m->nparams == 0 || na < m->nparams - 1) return 0;
    for (a = args, i = 0; a; a = a->next, i++) {
        if (i < m->nparams - 1) { if (!arg_ok(method_param(m, recv, i), a->ty, 2)) return 0; }
        else {
            Type *last = method_param(m, recv, m->nparams - 1);
            if (last->kind != '[') return 0;
            if (!arg_ok(last->elem, a->ty, 2)) return 0;
        }
    }
    return 1;
}
static int more_specific(Mth *a, Mth *b, int nargs, int phase)
{
    int i, n = nargs;
    for (i = 0; i < n; i++) {
        Type *pa, *pb;
        int ia = i < a->nparams ? i : a->nparams - 1, ib = i < b->nparams ? i : b->nparams - 1;
        pa = ty_erase(a->ptypes[ia]); pb = ty_erase(b->ptypes[ib]);
        if (phase == 3) {
            if (i >= a->nparams - 1 && pa->kind == '[') pa = pa->elem;
            if (i >= b->nparams - 1 && pb->kind == '[') pb = pb->elem;
        }
        if (!arg_ok(pb, pa, 1)) return 0;
    }
    return 1;
}
static char *args_str(Node *args)
{
    char buf[300];
    Node *a;
    buf[0] = 0;
    for (a = args; a; a = a->next) { if (buf[0]) strcat(buf, ","); strncat(buf, ty_str(a->ty), 60); }
    return jc_strdup(buf);
}
static Mth *choose(Mth **cand, int n, Type *recv, Node *args, const char *name, int line, int quiet, int *phase_out, int *varg_out)
{
    int phase, i, j, na = jc_list_len(args);
    Mth *app[40];
    for (phase = 1; phase <= 3; phase++) {
        int k = 0;
        for (i = 0; i < n; i++) if (method_applicable(cand[i], recv, args, phase, 0, 0) && k < 40) app[k++] = cand[i];
        if (!k) continue;
        if (k > 1) {                                               /* most specific */
            Mth *best = 0;
            for (i = 0; i < k; i++) {
                int ok = 1;
                for (j = 0; j < k; j++) if (i != j && !more_specific(app[i], app[j], na, phase)) { ok = 0; break; }
                if (ok) { if (!best) best = app[i]; else if (!strcmp(best->desc ? best->desc : "", app[i]->desc ? app[i]->desc : "x") && best->owner != app[i]->owner && cls_subclass(app[i]->owner, best->owner)) best = app[i]; }
            }
            if (!best) {                                           /* ties: same signature from several supertypes, or genuinely ambiguous */
                int same = 1;
                for (i = 1; i < k; i++) if (strcmp(app[i]->desc, app[0]->desc)) same = 0;
                if (same) best = app[0];
                else {
                    for (i = 0; i < k && !best; i++) if (!(app[i]->flags & M_ABSTRACT)) best = app[i];
                    if (!quiet) jc_error(line, "reference to %s is ambiguous (%s)", name, args_str(args));
                    if (!best) best = app[0];
                }
            }
            *phase_out = phase; *varg_out = phase == 3;
            return best;
        }
        *phase_out = phase; *varg_out = phase == 3;
        return app[0];
    }
    return 0;
}
static void bind_tvars(Type *formal, Type *actual, Mth *m, Type **bind, int depth)
{
    int i;
    if (depth > 6 || !formal || !actual) return;
    if (formal->kind == 'T') {
        for (i = 0; i < m->ntparams; i++) if (!strcmp(m->tparams[i], formal->tvar)) {
            if (!bind[i] && actual->kind != 'N' && actual->kind != 'V') bind[i] = ty_isprim(actual) ? ty_boxed(actual) : actual;
            return;
        }
        return;
    }
    if (formal->kind == '[' && actual->kind == '[') { bind_tvars(formal->elem, actual->elem, m, bind, depth + 1); return; }
    if (formal->kind == 'L' && formal->nargs && actual->kind == 'L') {
        Type *as = ty_supertype_as(actual, formal->cls);
        if (as && as->nargs == formal->nargs) for (i = 0; i < formal->nargs; i++) bind_tvars(formal->args[i], as->args[i], m, bind, depth + 1);
    }
}
static Type *subst_m(Type *t, Mth *m, Type **bind)
{
    int i;
    if (t->kind == 'T') {
        for (i = 0; i < m->ntparams; i++) if (!strcmp(m->tparams[i], t->tvar)) return bind[i] ? bind[i] : (t->bound ? ty_erase(t->bound) : ty_object());
        return t;
    }
    if (t->kind == '[') { Type *e = subst_m(t->elem, m, bind); return e == t->elem ? t : ty_array(e); }
    if (t->kind == 'L' && t->nargs) {
        Type *r = (Type *)jc_alloc(sizeof(Type));
        *r = *t; r->desc = 0; r->arrof = 0;
        r->args = (Type **)jc_alloc(t->nargs * (int)sizeof(Type *) + 4);
        for (i = 0; i < t->nargs; i++) r->args[i] = subst_m(t->args[i], m, bind);
        return r;
    }
    return t;
}
Type *method_ret(Mth *m, Type *recv, Node *args, Type *expect)
{
    Type *r = m->ret, *as;
    Type *bind[10];
    int i;
    Node *a;
    memset(bind, 0, sizeof bind);
    if (recv && recv->kind == 'L' && m->owner->ntparams) {
        as = ty_supertype_as(recv, m->owner);
        if (as && as->nargs) r = ty_subst(r, m->owner, as);
        else if (!as || !as->nargs) r = ty_subst(r, m->owner, 0);
    }
    if (m->ntparams) {
        for (a = args, i = 0; a && i < 60; a = a->next, i++) {
            Type *f;
            if (m->nparams == 0) break;
            f = i < m->nparams ? m->ptypes[i] : m->ptypes[m->nparams - 1];
            if (is_varargs(m) && i >= m->nparams - 1 && f->kind == '[' && !(a->ty->kind == '[' && i == m->nparams - 1 && jc_list_len(args) == m->nparams)) f = f->elem;
            bind_tvars(f, a->ty, m, bind, 0);
        }
        if (expect && expect->kind == 'L' && r->kind == 'L' && r->nargs && expect->nargs && r->cls == expect->cls)
            for (i = 0; i < r->nargs && i < expect->nargs; i++) bind_tvars(r->args[i], expect->args[i], m, bind, 0);
        r = subst_m(r, m, bind);
    }
    return r;
}

/* ------------------------------------------------------------------ method and constructor lookup */
Mth *resolve_method(Cls *c, Type *recv, const char *name, Node *args, int line, int quiet, Type **rettype, int staticonly)
{
    Mth *cand[80];
    int n = 0, phase, va;
    Mth *m;
    cls_all_methods(c, name, cand, &n, 80);
    if (n == 0) {
        if (!quiet) jc_error(line, "cannot find symbol: method %s(%s) in %s", name, args_str(args), ty_str(ty_class(c)));
        return 0;
    }
    m = choose(cand, n, recv, args, name, line, quiet, &phase, &va);
    if (!m) {
        if (!quiet) jc_error(line, "no suitable method found for %s(%s) in %s", name, args_str(args), ty_str(ty_class(c)));
        return 0;
    }
    (void)staticonly;
    if (rettype) *rettype = method_ret(m, recv, args, 0);
    jc_last_phase = phase;
    return m;
}
int ctor_candidates(Cls *c, Mth **out, int max)
{
    Mth *m;
    int n = 0;
    cls_load(c);
    for (m = c->methods; m; m = m->next) if (m->isctor && n < max) out[n++] = m;
    return n;
}
Mth *resolve_ctor(Cls *c, Type *ctype, Node *args, int line, Type **dummy)
{
    Mth *cand[60], *m;
    int n = ctor_candidates(c, cand, 60), phase, va;
    (void)dummy;
    m = choose(cand, n, ctype, args, "<init>", line, 0, &phase, &va);
    if (!m) { jc_error(line, "no suitable constructor found for %s(%s)", c->simple, args_str(args)); return 0; }
    jc_last_phase = phase;
    return m;
}
int jc_last_phase;
