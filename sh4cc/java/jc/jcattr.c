/* jcattr.c: expression attribution: names, fields, calls, object creation */
#include "jc2.h"

enum { AK_EXPR = 1, AK_TYPE, AK_PKG };
Type *attr_misc(Node *n, Type *expect);          /* jcattr2.c: operators, assignment, casts, arrays */
static Type *attr_expr_node(Node *n, Type *expect);

static Type *field_type(Fld *f, Type *recv)
{
    Type *t = f->type;
    if (recv && recv->kind == 'L' && recv->nargs && f->owner->ntparams) {
        Type *as = ty_supertype_as(recv, f->owner);
        if (as && as->nargs) t = ty_subst(t, f->owner, as);
    }
    return t;
}
static void set_const_from_fld(Node *n, Fld *f)
{
    field_const(f);
    if (f->hasconst) {
        n->isconst = 1; n->cv0 = f->cv0; n->cv1 = f->cv1; n->cstr = f->cstr;
    }
}
static char *dotted(Node *n)
{
    if (n->kind == N_NAME) return n->name;
    if (n->kind == N_FIELD) return jc_fmt("%s.%s", dotted(n->a), n->name);
    return "?";
}
static void mark_type(Node *n, Cls *c) { n->aux = 3; n->sym = c; n->ty = ty_class(c); }

/* static imports: the class that supplies a static method or field called name */
Cls *jc_import_class(const char *dotted)
{
    char buf[400], t[400];
    Cls *c;
    int i, k;
    strncpy(buf, dotted, 390); buf[390] = 0;
    for (i = 0; buf[i]; i++) if (buf[i] == '.') buf[i] = '/';
    c = cls_lookup_loaded(buf);
    if (c) return c;
    strcpy(t, buf);
    for (k = (int)strlen(t) - 1; k >= 0 && !c; k--) if (t[k] == '/') { t[k] = '$'; c = cls_find(t); }
    return c ? c : cls_find(buf);
}
static Cls *static_import_source(const char *name, int method)
{
    Node *im, *u = F->cls ? (Node *)F->cls->unit : 0;
    if (!u) return 0;
    for (im = u->a; im; im = im->next) {
        Cls *c;
        char buf[400];
        if (!im->flags) continue;
        if (im->op) c = jc_import_class(im->name);
        else {
            char *dot = strrchr(im->name, '.');
            int n;
            if (!dot || strcmp(dot + 1, name)) continue;
            n = (int)(dot - im->name);
            if (n > 390) continue;
            memcpy(buf, im->name, n); buf[n] = 0;
            c = jc_import_class(buf);
        }
        if (!c) continue;
        cls_load(c);
        if (method) { Mth *tmp[2]; int k = 0; cls_all_methods(c, name, tmp, &k, 1); if (k) return c; }
        else { Fld *f = cls_field(c, name); if (f && (f->flags & M_STATIC)) return c; }
    }
    return 0;
}

/* a simple name: variable, type or (when allowed) package prefix */
static int attr_name(Node *n, int allow_other)
{
    VarRef r;
    Cls *c;
    if (lookup_var(n->name, &r)) {
        switch (r.kind) {
        case 1:
            n->aux = 1; n->sym = r.lv; n->ty = r.lv->type;
            if (r.lv->hasconst) { n->isconst = 1; n->cv0 = r.lv->cv0; n->cv1 = r.lv->cv1; n->cstr = r.lv->cstr; }
            break;
        case 4:
            n->aux = 4; n->sym = r.lv; n->aux2 = r.level; n->ty = r.lv->type;
            if (r.lv->hasconst) { n->isconst = 1; n->cv0 = r.lv->cv0; n->cv1 = r.lv->cv1; n->cstr = r.lv->cstr; }
            if (!outer_ok(r.level) && r.level > 0) jc_error(n->line, "cannot access %s from this static context", n->name);
            break;
        default:
            n->aux = 2; n->sym = r.f; n->aux2 = r.level;
            if (!(r.f->flags & M_STATIC) && !outer_ok(r.level)) jc_error(n->line, "non-static variable %s cannot be referenced from a static context", n->name);
            n->ty = field_type(r.f, this_type(r.at));
            if (r.f->flags & M_FINAL) set_const_from_fld(n, r.f);
            break;
        }
        return AK_EXPR;
    }
    c = static_import_source(n->name, 0);
    if (c) {
        Fld *f = cls_field(c, n->name);
        n->aux = 2; n->sym = f; n->aux2 = 0;
        n->ty = field_type(f, ty_class(c));
        if (f->flags & M_FINAL) set_const_from_fld(n, f);
        return AK_EXPR;
    }
    c = resolve_cname(n->name, F->cls, n->line, 1);
    if (c) { mark_type(n, c); return AK_TYPE; }
    if (allow_other) { n->aux = 5; n->ty = ty_object(); return AK_PKG; }
    jc_error(n->line, "cannot find symbol: variable %s", n->name);
    return AK_EXPR;
}
int attr_field(Node *n, int allow_other);
static int attr_target(Node *n)
{
    if (n->kind == N_NAME) return attr_name(n, 1);
    if (n->kind == N_FIELD) {
        return attr_field(n, 1);
    }
    attr(n, 0);
    return AK_EXPR;
}
int attr_field(Node *n, int allow_other)
{
    int tk;
    char *nm = n->name;
    if (n->done) return n->aux == 3 ? AK_TYPE : n->aux == 5 ? AK_PKG : AK_EXPR;
    n->done = 1;
    tk = attr_target(n->a);
    if (tk == AK_PKG) {
        char *full = dotted(n), buf[400];
        int i;
        Cls *c;
        strncpy(buf, full, 390); buf[390] = 0;
        for (i = 0; buf[i]; i++) if (buf[i] == '.') buf[i] = '/';
        c = cls_find(buf);
        if (c) { mark_type(n, c); return AK_TYPE; }
        if (allow_other) { n->aux = 5; n->ty = ty_object(); return AK_PKG; }
        jc_error(n->line, "cannot find symbol: %s", full);
        return AK_EXPR;
    }
    if (tk == AK_TYPE) {
        Cls *c = (Cls *)n->a->sym;
        Fld *f = cls_field(c, nm);
        Cls *m;
        if (f) {
            if (!(f->flags & M_STATIC)) jc_error(n->line, "non-static variable %s cannot be referenced from a static context", nm);
            n->aux = 1; n->sym = f; n->flags = 1; n->ty = f->type;
            if (f->flags & M_FINAL) set_const_from_fld(n, f);
            return AK_EXPR;
        }
        m = cls_member(c, nm);
        if (m) { mark_type(n, m); return AK_TYPE; }
        jc_error(n->line, "cannot find symbol: %s in %s", nm, ty_str(ty_class(c)));
        return AK_EXPR;
    }
    {
        Type *t = n->a->ty;
        Fld *f;
        if (t->kind == 'T') t = ty_erase_tvar(t);
        if (t->kind == '[') {
            if (strcmp(nm, "length")) jc_error(n->line, "cannot find symbol: %s", nm);
            n->aux = 6; n->ty = ty_prim('I');
            return AK_EXPR;
        }
        if (t->kind != 'L') { jc_error(n->line, "%s cannot be dereferenced", ty_str(t)); return AK_EXPR; }
        f = cls_field(t->cls, nm);
        if (!f) { jc_error(n->line, "cannot find symbol: variable %s in %s", nm, ty_str(t)); return AK_EXPR; }
        n->aux = 1; n->sym = f; n->ty = field_type(f, t);
        if (f->flags & M_STATIC) n->flags = 2;
        if (f->flags & M_FINAL) set_const_from_fld(n, f);
        if (n->a->kind == N_SUPER) n->flags = 3;
    }
    return AK_EXPR;
}

/* ------------------------------------------------------------------ this / super / class literals */
static Type *attr_this(Node *n)
{
    if (n->a) {
        Cls *t = resolve_cname(n->a->name, F->cls, n->line, 0);
        Cls *c = F->cls;
        int lvl = 0;
        while (c && c != t && !cls_subclass(c, t)) { c = c->outer; lvl++; }
        if (!c || !outer_ok(lvl)) { jc_error(n->line, "not an enclosing class: %s", t ? t->simple : "?"); return ty_object(); }
        n->aux2 = lvl;
        return this_type(c);
    }
    if (F->isstatic) jc_error(n->line, "non-static variable this cannot be referenced from a static context");
    return this_type(F->cls);
}
static Type *attr_super(Node *n)
{
    (void)n;
    if (F->isstatic) jc_error(n->line, "non-static variable super cannot be referenced from a static context");
    cls_load(F->cls);
    return F->cls->supertype ? F->cls->supertype : ty_object();
}

/* ------------------------------------------------------------------ method calls */
static Cls *class_of_recv(Type *t, int line)
{
    if (t->kind == 'T') t = ty_erase_tvar(t);
    if (t->kind == '[') return cls_object();
    if (t->kind == 'L') return t->cls;
    jc_error(line, "%s cannot be dereferenced", ty_str(t));
    return cls_object();
}
static void attr_args(Node *args)
{
    Node *a;
    for (a = args; a; a = a->next) {
        attr(a, 0);
        if (a->ty->kind == 'V') jc_error(a->line, "'void' type not allowed here");
    }
}
static Type *attr_ctor_call(Node *n)
{
    Cls *c;
    Mth *m;
    if (!F->mth || !F->mth->isctor) jc_error(n->line, "call to %s must be the first statement in a constructor", n->name);
    c = n->op == 2 ? F->cls : F->cls->super;
    if (!c) { jc_error(n->line, "no superclass"); return ty_prim('V'); }
    F->noThis = 1;
    attr_args(n->b);
    F->noThis = 0;
    m = resolve_ctor(c, n->op == 2 ? this_type(c) : F->cls->supertype, n->b, n->line, 0);
    n->sym = m;
    n->ival2 = jc_last_phase == 3;
    n->aux2 = -1;
    return ty_prim('V');
}
static Type *attr_call(Node *n, Type *expect)
{
    Mth *m;
    Type *ret = 0, *recv = 0;
    Cls *c = 0;
    int level = -1, tk = AK_EXPR, isstatic_ctx = 0;
    if (n->op == 2 || n->op == 3) return attr_ctor_call(n);
    attr_args(n->b);
    if (!n->a) {                                        /* not in any enclosing class: a static import? */
        Mth *tm[2];
        int kk = 0;
        Cls *e;
        for (e = F->cls; e && !kk; e = e->outer) cls_all_methods(e, n->name, tm, &kk, 1);
        if (!kk) {
            Cls *ic = static_import_source(n->name, 1);
            if (ic) {
                Node *tn = jc_node(N_NAME, n->line);
                tn->name = ic->simple && ic->simple[0] ? ic->simple : ic->name;
                mark_type(tn, ic);
                tn->done = 1;
                n->a = tn;
            }
        }
    }
    if (!n->a) {
        int k;
        Mth *tmp[2];
        level = 0;
        for (c = F->cls; c; c = c->outer, level++) { k = 0; cls_all_methods(c, n->name, tmp, &k, 1); if (k) break; }
        if (!c) { jc_error(n->line, "cannot find symbol: method %s", n->name); return ty_object(); }
        recv = this_type(c);
        m = resolve_method(c, recv, n->name, n->b, n->line, 0, &ret, 0);
        if (!(m->flags & M_STATIC) && !outer_ok(level)) jc_error(n->line, "non-static method %s(%s) cannot be referenced from a static context", n->name, "");
        n->aux2 = level;
    } else {
        if (n->a->kind == N_SUPER) {
            recv = attr_super(n->a); n->a->ty = recv;
            c = class_of_recv(recv, n->line);
            n->op = 1;
        } else {
            tk = (n->a->kind == N_NAME && n->a->aux == 3 && n->a->done) ? AK_TYPE : attr_target(n->a);
            if (tk == AK_PKG) { jc_error(n->line, "cannot find symbol: %s", dotted(n->a)); return ty_object(); }
            recv = n->a->ty;
            if (tk == AK_EXPR && ty_isprim(recv)) { jc_error(n->line, "%s cannot be dereferenced", ty_str(recv)); return ty_object(); }
            if (recv->kind == 'V') { jc_error(n->line, "void cannot be dereferenced"); return ty_object(); }
            c = class_of_recv(recv, n->line);
            isstatic_ctx = tk == AK_TYPE;
        }
        m = resolve_method(c, recv, n->name, n->b, n->line, 0, &ret, 0);
        if (m && isstatic_ctx && !(m->flags & M_STATIC)) jc_error(n->line, "non-static method %s cannot be referenced from a static context", n->name);
        if (m && recv->kind == '[' && !strcmp(n->name, "clone") && m->nparams == 0) ret = recv;
        n->aux2 = -1;
    }
    if (!m) return ty_object();
    n->sym = m;
    n->ival2 = jc_last_phase == 3;
    if (expect && m->ntparams) ret = method_ret(m, recv, n->b, expect);
    if (!strcmp(n->name, "getClass") && m->nparams == 0) ret = ty_class(cls_find("java/lang/Class"));
    return ret ? ret : m->ret;
}

/* ------------------------------------------------------------------ object creation */
static Cls *local_super_chain_outer(Cls *c)
{
    Cls *o;
    for (o = F->cls; o; o = o->outer) if (cls_subclass(o, c->outer)) return o;
    return 0;
}
static void check_enclosing(Node *n, Cls *c)
{
    int lvl = 0;
    Cls *o;
    if (!needs_outer(c) || c->islocal) { if (c->islocal && needs_outer(c)) { n->aux2 = 0; } return; }
    if (n->d) { attr(n->d, 0); return; }
    if (!c->outer) return;
    for (o = F->cls; o; o = o->outer, lvl++) if (cls_subclass(o, c->outer)) break;
    if (!o || !outer_ok(lvl)) { jc_error(n->line, "an enclosing instance that contains %s is required", ty_str(ty_class(c))); return; }
    n->aux2 = lvl;
}
Cls *anon_class_for(Node *n, Type *base)
{
    Cls *outer = F->cls, *c;
    Node *decl = jc_node(N_CLASS, n->line);
    cls_load(base->cls);
    decl->op = 1;
    decl->c = n->c->c;
    if (base->cls->flags & M_INTERFACE) decl->b = n->a; else decl->a = n->a;
    c = cls_new_source(jc_fmt("%s$%d", outer->name, ++outer->nanon), decl, outer);
    c->anon = 1; c->islocal = 1; c->simple = "";
    c->defscope = F->locals;
    c->hasouterthis = !F->isstatic;
    c->isinner = 0;
    c->flags &= ~M_STATIC;
    c->unit = outer->unit; c->pkg = outer->pkg;
    return c;
}
static Type *attr_new_anon(Node *n, Type *t, Cls *base)
{
    Cls *c;
    Mth *sc = 0, *ac;
    if (base->flags & M_INTERFACE) {
        if (n->b) jc_error(n->line, "anonymous class implements interface; cannot have arguments");
    } else sc = resolve_ctor(base, t, n->b, n->line, 0);
    c = anon_class_for(n, t);
    cls_declare(c);
    ac = c->methods;                                    /* the default constructor made by cls_declare */
    while (ac && !ac->isctor) ac = ac->next;
    if (sc && ac) {
        int i;
        ac->ptypes = (Type **)jc_alloc((sc->nparams + 1) * (int)sizeof(Type *));
        for (i = 0; i < sc->nparams; i++) ac->ptypes[i] = sc->ptypes[i];
        ac->nparams = sc->nparams; ac->desc = sc->desc; ac->superctor = sc;
        ac->flags = (is_varargs(sc) ? 0x80 : 0);
    }
    n->sym = ac;
    n->ival2 = sc ? jc_last_phase == 3 : 0;
    n->ty = ty_class(c);
    n->aux = 1;                                         /* anonymous */
    compile_class(c);                                   /* now, so the capture list is final before the call is generated */
    return n->ty;
}
static Type *attr_new(Node *n, Type *expect)
{
    Type *t;
    if (n->d) {                                                 /* outer.new Inner(...): Inner is a member of outer's class */
        Type *ot = attr(n->d, 0);
        Cls *oc = ot->kind == 'L' ? cls_member(ot->cls, n->a->name) : 0;
        if (!oc) { jc_error(n->line, "cannot find symbol: class %s in %s", n->a->name, ty_str(ot)); return ty_object(); }
        t = ty_class(oc);
    } else t = resolve_type(n->a, F->cls, F->mth);
    Cls *c;
    Mth *m;
    if (t->kind != 'L') { jc_error(n->line, "cannot instantiate %s", ty_str(t)); return ty_object(); }
    c = t->cls;
    cls_load(c);
    if (n->a->a && !n->a->a->name && c->ntparams) {                       /* diamond */
        if (expect && expect->kind == 'L' && expect->nargs) {
            Type *as = (expect->cls == c) ? expect : 0;
            if (!as && c->ntparams == expect->nargs) as = expect;
            if (as && as->nargs == c->ntparams) { Type *r = (Type *)jc_alloc(sizeof(Type)); *r = *t; r->args = as->args; r->nargs = as->nargs; r->desc = 0; r->arrof = 0; t = r; }
        }
    }
    attr_args(n->b);
    if (n->c) return attr_new_anon(n, t, c);
    if (c->flags & (M_ABSTRACT | M_INTERFACE)) { jc_error(n->line, "%s is abstract; cannot be instantiated", ty_str(ty_class(c))); return t; }
    if (cls_is_enum(c)) { jc_error(n->line, "enum types may not be instantiated"); return t; }
    m = resolve_ctor(c, t, n->b, n->line, 0);
    n->sym = m;
    n->ival2 = jc_last_phase == 3;
    check_enclosing(n, c);
    return t;
}

/* ------------------------------------------------------------------ dispatcher */
Type *attr(Node *n, Type *expect)
{
    if (n->done) return n->ty;
    n->ty = attr_expr_node(n, expect);
    n->done = 1;
    return n->ty;
}
Type *attr_cond(Node *n)
{
    Type *t = attr(n, 0);
    if (t->kind != 'Z' && !(t->kind == 'L' && ty_unboxed(t) && ty_unboxed(t)->kind == 'Z')) jc_error(n->line, "incompatible types: %s cannot be converted to boolean", ty_str(t));
    return t;
}
static Type *attr_expr_node(Node *n, Type *expect)
{
    switch (n->kind) {
    case N_LIT: const_from_lit(n); return n->ty;
    case N_PAREN: {
        Type *t = attr(n->a, expect);
        n->isconst = n->a->isconst; n->cv0 = n->a->cv0; n->cv1 = n->a->cv1; n->cstr = n->a->cstr;
        return t;
    }
    case N_NAME: attr_name(n, 0); return n->ty;
    case N_FIELD: { int k; n->done = 0; k = attr_field(n, 0); if (k == AK_TYPE) jc_error(n->line, "cannot find symbol: variable %s", n->name); n->done = 1; return n->ty; }
    case N_THIS: return attr_this(n);
    case N_SUPER: return attr_super(n);
    case N_CALL: return attr_call(n, expect);
    case N_NEW: return attr_new(n, expect);
    default: return attr_misc(n, expect);
    }
}
