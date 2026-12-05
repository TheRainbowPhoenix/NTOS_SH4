/* jcclass.c: per-class compilation: fields, methods, constructors, initializers, class file assembly */
#include "jc2.h"

OutClass *jc_outs, *jc_outs_tail;
int jc_target;
void jc_stmt_init(void);
void gen_enum_clinit(Cls *c);                  /* jcenum.c */
void gen_enum_methods(Cls *c);
void gen_bridges(Cls *c);                      /* jcenum.c */
char *sig_of_class(Cls *c);                    /* jcsig.c */
char *sig_of_method(Mth *m);
char *sig_of_field(Fld *f);

void jc_write_method(Cls *c, Mth *m, const char *name, const char *desc, int access, int code);
#define ACC_ACCESSED 0x100000
#define ACC_SYNTH 0x1000

static void protect(void (*fn)(Cls *, Mth *), Cls *c, Mth *m)
{
    jmp_buf jb;
    jmp_buf *saved = jc_stmt_jmp;
    CFrame *sf = F;
    jc_stmt_jmp = &jb;
    if (setjmp(jb) == 0) fn(c, m); else F = sf;
    jc_stmt_jmp = saved;
}
static void unmemo(Node *n)
{
    Node *k;
    if (!n) return;
    if (n->kind == N_LOCALCLASS) return;
    if (n->kind == N_NEW && n->c && n->aux == 1 && n->done) {
        for (k = n->b; k; k = k->next) unmemo(k);
        unmemo(n->d);
        return;
    }
    n->done = 0;
    for (k = n->a; k; k = k->next) unmemo(k);
    for (k = n->b; k; k = k->next) unmemo(k);
    for (k = n->c; k; k = k->next) unmemo(k);
    for (k = n->d; k; k = k->next) unmemo(k);
}

/* ------------------------------------------------------------------ output of members */
static void rec_field(OutClass *o, int at, Fld *f)
{
    if (o->nfp + 1 > o->capfp) {
        int nc = o->capfp ? o->capfp * 2 : 16, i;
        int *np = (int *)jc_alloc(nc * (int)sizeof(int));
        Fld **ns = (Fld **)jc_alloc(nc * (int)sizeof(Fld *));
        for (i = 0; i < o->nfp; i++) { np[i] = o->fpos[i]; ns[i] = o->fsym[i]; }
        o->fpos = np; o->fsym = ns; o->capfp = nc;
    }
    o->fpos[o->nfp] = at; o->fsym[o->nfp++] = f;
}
static void rec_method(OutClass *o, int at, Mth *m)
{
    if (o->nmp + 1 > o->capmp) {
        int nc = o->capmp ? o->capmp * 2 : 16, i;
        int *np = (int *)jc_alloc(nc * (int)sizeof(int));
        Mth **ns = (Mth **)jc_alloc(nc * (int)sizeof(Mth *));
        for (i = 0; i < o->nmp; i++) { np[i] = o->mpos[i]; ns[i] = o->msym[i]; }
        o->mpos = np; o->msym = ns; o->capmp = nc;
    }
    o->mpos[o->nmp] = at; o->msym[o->nmp++] = m;
}
static void write_field(Cls *c, Fld *f, int access)
{
    OutClass *o = c->out;
    Buf *b = &o->fields;
    int natt = 0;
    char *sg = (f->owner == c && !(access & 0x1000)) ? sig_of_field(f) : 0;
    rec_field(o, b->len, f);
    buf_u2(b, access);
    buf_u2(b, oc_utf8(o, f->name));
    buf_u2(b, oc_utf8(o, ty_desc(f->type)));
    if (f->hasconst && (f->flags & M_STATIC) && (f->flags & M_FINAL)) natt++;
    if (sg) natt++;
    buf_u2(b, natt);
    if (sg) { buf_u2(b, oc_utf8(o, "Signature")); buf_u4(b, 2); buf_u2(b, oc_utf8(o, sg)); }
    if (f->hasconst && (f->flags & M_STATIC) && (f->flags & M_FINAL)) {
        int ci;
        Type *t = f->type;
        if (ty_isstring(t)) ci = oc_string(o, f->cstr ? f->cstr : "");
        else if (t->kind == 'J') ci = oc_long(o, f->cv0, f->cv1);
        else if (t->kind == 'D') ci = oc_double(o, f->cv0, f->cv1);
        else if (t->kind == 'F') ci = oc_float(o, f->cv0);
        else ci = oc_int(o, f->cv0);
        buf_u2(b, oc_utf8(o, "ConstantValue")); buf_u4(b, 2); buf_u2(b, ci);
    }
    o->nfields++;
}
static void write_synth_field(Cls *c, const char *name, Type *t, int access)
{
    Fld *f = (Fld *)jc_alloc(sizeof(Fld));
    f->name = (char *)name; f->type = t; f->flags = access; f->owner = c;
    write_field(c, f, access);
}
static int method_access(Cls *c, Mth *m)
{
    int a = m->flags & (M_PUBLIC | M_PRIVATE | M_PROTECTED | M_STATIC | M_FINAL | M_SYNCHRONIZED | M_NATIVE | M_ABSTRACT | M_STRICT);
    if (m->flags & M_VARARGS) a |= 0x80;
    if (c->flags & M_INTERFACE) { a |= M_PUBLIC; }
    return a;
}
/* writes the method_info for the frame just generated (code == 1) or an abstract/native method */
void jc_write_method(Cls *c, Mth *m, const char *name, const char *desc, int access, int code)
{
    OutClass *o = c->out;
    Buf *b = &o->methods;
    char *sg = (m && m->decl) ? sig_of_method(m) : 0;
    int natt = (code ? 1 : 0) + (sg ? 1 : 0);
    rec_method(o, b->len, m);
    buf_u2(b, access);
    buf_u2(b, oc_utf8(o, name));
    buf_u2(b, oc_utf8(o, desc));
    buf_u2(b, natt);
    if (code) {
        Code *cd = &F->code;
        int cl = cd->b.len, lnlen = cd->nln ? 8 + 4 * cd->nln : 0;
        if (cl > 65535) { jc_error(0, "code too large in %s.%s", c->name, name); cl = 0; }
        buf_u2(b, oc_utf8(o, "Code"));
        buf_u4(b, 2 + 2 + 4 + cl + 2 + 8 * cd->nexc + 2 + lnlen);
        buf_u2(b, cd->maxdepth + 2);
        buf_u2(b, F->maxslot);
        buf_u4(b, cl);
        buf_bytes(b, cd->b.b, cl);
        buf_u2(b, cd->nexc);
        buf_bytes(b, cd->exc.b, cd->exc.len);
        if (cd->nln) {
            buf_u2(b, 1);
            buf_u2(b, oc_utf8(o, "LineNumberTable"));
            buf_u4(b, 2 + 4 * cd->nln);
            buf_u2(b, cd->nln);
            buf_bytes(b, cd->ln.b, cd->ln.len);
        } else buf_u2(b, 0);
    }
    if (sg) { buf_u2(b, oc_utf8(o, "Signature")); buf_u4(b, 2); buf_u2(b, oc_utf8(o, sg)); }
    o->nmethods++;
}

/* ------------------------------------------------------------------ initializers */
static void gen_field_init(Fld *f, Node *init, int isstatic)
{
    jmp_buf jb;
    jmp_buf *saved = jc_stmt_jmp;
    CFrame *sf = F;
    int depth = F->code.depth;
    jc_stmt_jmp = &jb;
    if (setjmp(jb) == 0) {
        set_line(init->line);
        unmemo(init);
        if (!isstatic) emit(42);
        if (init->kind == N_ARRAYLIT) { attr(init, f->type); gen_array_lit(init, f->type); }
        else {
            attr(init, f->type);
            if (init->ty->kind == 'V') jc_error(init->line, "'void' type not allowed here");
            check_assign(init, f->type, init->line);
            gen_expr_to(init, f->type);
        }
        emit_field(isstatic ? 179 : 181, f->owner, f->name, f->type);
    } else { F = sf; F->code.depth = depth; }
    jc_stmt_jmp = saved;
}
static Fld *fld_for(Cls *c, Node *v)
{
    Fld *f;
    for (f = c->fields; f; f = f->next) if (f->init == v->a && !strcmp(f->name, v->name)) return f;
    return 0;
}
static void gen_inits(Cls *c, int isstatic)
{
    Node *m, *v;
    for (m = c->decl->c; m; m = m->next) {
        if (m->kind == N_FIELDDECL && (((m->flags & M_STATIC) != 0) || (c->flags & M_INTERFACE)) == isstatic) {
            for (v = m->b; v; v = v->next) {
                Fld *f;
                if (!v->a) continue;
                f = fld_for(c, v);
                if (!f) continue;
                if (isstatic && (f->flags & M_FINAL)) { field_const(f); if (f->hasconst) continue; }
                gen_field_init(f, v->a, isstatic);
            }
        } else if (m->kind == N_INIT && ((m->flags & M_STATIC) != 0) == isstatic) {
            Local *sl = F->locals; int sn = F->nextslot;
            unmemo(m->a);
            gen_stmt(m->a);
            F->locals = sl; F->nextslot = sn;
        }
    }
}
static int has_static_code(Cls *c)
{
    Node *m, *v;
    if (cls_is_enum(c)) return 1;
    for (m = c->decl->c; m; m = m->next) {
        if (m->kind == N_INIT && (m->flags & M_STATIC)) return 1;
        if (m->kind == N_FIELDDECL && ((m->flags & M_STATIC) || (c->flags & M_INTERFACE)))
            for (v = m->b; v; v = v->next) if (v->a) {
                Fld *f = fld_for(c, v);
                if (f && (f->flags & M_FINAL)) { field_const(f); if (f->hasconst) continue; }
                return 1;
            }
    }
    return 0;
}
static void compile_clinit(Cls *c, Mth *unused)
{
    CFrame *old = F;
    (void)unused;
    F = (CFrame *)jc_alloc(sizeof(CFrame));
    frame_begin(c, 0, 1);
    F->ret = ty_prim('V');
    if (cls_is_enum(c)) gen_enum_clinit(c);
    gen_inits(c, 1);
    if (F->code.reach) emit(177);
    jc_write_method(c, 0, "<clinit>", "()V", M_STATIC, 1);
    F = old;
}

/* ------------------------------------------------------------------ methods */
static void declare_params(Mth *m)
{
    Node *p;
    int i = 0;
    for (p = m->decl->b; p; p = p->next, i++) {
        Local *l;
        if (i >= m->nparams) break;
        l = declare_local(p->name, m->ptypes[i]);
        (void)l;
    }
}
static void compile_method(Cls *c, Mth *m)
{
    CFrame *old = F;
    Node *d = m->decl;
    int access = method_access(c, m);
    if (!d) return;
    if (m->flags & (M_ABSTRACT | M_NATIVE)) {
        if (d->c && (m->flags & M_ABSTRACT)) jc_error(d->line, "abstract methods cannot have a body");
        jc_write_method(c, m, m->name, m->desc, access, 0);
        return;
    }
    if (!d->c) { jc_error(d->line, "missing method body, or declare abstract"); return; }
    F = (CFrame *)jc_alloc(sizeof(CFrame));
    frame_begin(c, m, (m->flags & M_STATIC) != 0);
    F->ret = m->ret;
    F->line = d->line;
    declare_params(m);
    set_line(d->line);
    {
        int errs = jc_errors();
        gen_block_stmts(d->c->a);
        if (F->code.reach) {
            if (m->ret->kind == 'V') emit(177);
            else if (jc_errors() == errs) jc_error(F->line, "missing return statement in method %s", m->name);
        }
    }
    jc_write_method(c, m, m->name, m->desc, access, 1);
    F = old;
}

/* ------------------------------------------------------------------ constructors */
static void gen_implicit_super(Cls *c, Mth *m, int *pslots)
{
    Cls *sup = c->super;
    Mth *sc = m->superctor;
    int i;
    (void)pslots;
    emit(42);
    if (cls_is_enum(c)) { emit_local(25, 1); emit_local(21, 2); emit_invoke(183, "java/lang/Enum", "<init>", "(Ljava/lang/String;I)V"); return; }
    if (c->enumbody && sc) {                               /* enum constant body: forward (name, ordinal, args) to the enum's constructor */
        int slot = 3;
        emit_local(25, 1); emit_local(21, 2);
        for (i = 0; i < m->nparams; i++) { emit_load_type(m->ptypes[i], slot); slot += ty_slots(m->ptypes[i]); }
        emit_invoke(183, sup->name, "<init>", ctor_full_desc(sup, sc));
        return;
    }
    if (!sup || sup == cls_object()) { emit_invoke(183, "java/lang/Object", "<init>", "()V"); return; }
    if (sc) {                                              /* anonymous class: forward our parameters */
        int slot = 1 + (needs_outer(c) ? 1 : 0);
        if (sup->fromsrc && needs_outer(sup)) { int old = F->noThis; F->noThis = 1; gen_this_of(sup->outer); F->noThis = old; }
        for (i = 0; i < m->nparams; i++) { emit_load_type(m->ptypes[i], slot); slot += ty_slots(m->ptypes[i]); }
        emit_invoke(183, sup->name, "<init>", ctor_full_desc(sup, sc));
        return;
    }
    {
        Node *call = jc_node(N_CALL, F->line);
        call->op = 3; call->name = "super";
        attr(call, 0);
        gen_expr(call);
    }
}
static void gen_ctor_body(Cls *c, Mth *m)
{
    Node *d = m->decl, *first = 0, *s;
    Capture *k;
    int outerslot = 0, capslot, i;
    int *dummy = 0;
    F = (CFrame *)jc_alloc(sizeof(CFrame));
    frame_begin(c, m, 0);
    F->ret = ty_prim('V');
    F->isctor = 1;
    F->line = d ? d->line : c->decl->line;
    if (cls_is_enum(c) || c->enumbody) alloc_slots(2);
    if (needs_outer(c)) outerslot = alloc_slots(1);
    if (d) declare_params(m); else for (i = 0; i < m->nparams; i++) alloc_slots(ty_slots(m->ptypes[i]));
    capslot = F->nextslot;
    for (k = c->captures; k; k = k->next) alloc_slots(ty_slots(k->lv->type));
    set_line(F->line);
    if (needs_outer(c)) { emit(42); emit_local(25, outerslot); emit_field(181, c, "this$0", ty_class(c->outer)); }
    { int sl = capslot; for (k = c->captures; k; k = k->next) { emit(42); emit_load_type(k->lv->type, sl); emit_field(181, c, k->fname, k->lv->type); sl += ty_slots(k->lv->type); } }
    if (d && d->c && d->c->a && d->c->a->kind == N_EXPRSTMT && d->c->a->a->kind == N_CALL && (d->c->a->a->op == 2 || d->c->a->a->op == 3)) first = d->c->a;
    if (first) {
        unmemo(first);
        gen_stmt(first);
        if (first->a->op == 3) gen_inits(c, 0);
    } else {
        jmp_buf jb;
        jmp_buf *saved = jc_stmt_jmp;
        CFrame *sf = F;
        jc_stmt_jmp = &jb;
        if (setjmp(jb) == 0) gen_implicit_super(c, m, dummy); else F = sf;
        jc_stmt_jmp = saved;
        gen_inits(c, 0);
    }
    if (d && d->c) {
        Local *sl = F->locals; int sn = F->nextslot;
        for (s = d->c->a; s; s = s->next) { if (s == first) continue; unmemo(s); gen_stmt(s); }
        F->locals = sl; F->nextslot = sn;
    }
    if (F->code.reach) emit(177);
}
static void compile_ctor(Cls *c, Mth *m)
{
    CFrame *old = F;
    int access = m->flags & (M_PUBLIC | M_PRIVATE | M_PROTECTED);
    if (cls_is_enum(c)) access &= ~M_PRIVATE;               /* constant bodies are subclasses that call it */
    if (m->flags & M_VARARGS) access |= 0x80;
    gen_ctor_body(c, m);
    jc_write_method(c, m, "<init>", ctor_full_desc(c, m), access, 1);
    F = old;
}
static void dry_ctor(Cls *c, Mth *m)
{
    CFrame *old = F;
    gen_ctor_body(c, m);
    F = old;
}

/* ------------------------------------------------------------------ class assembly */
int enum_has_bodies(Cls *c);
static int class_access(Cls *c)
{
    int a = c->flags & (M_PUBLIC | M_FINAL | M_ABSTRACT);
    if (c->flags & M_PROTECTED) a |= M_PUBLIC;
    if (c->flags & M_INTERFACE) a |= 0x200 | M_ABSTRACT; else a |= 0x20;
    if (cls_is_enum(c)) {
        a |= 0x4000;
        if (!enum_has_bodies(c)) a |= M_FINAL;
        else { Mth *am; a &= ~M_FINAL; for (am = c->methods; am; am = am->next) if (am->flags & M_ABSTRACT) a |= M_ABSTRACT; }
    }
    if (c->enumbody) a |= 0x4000 | M_FINAL;
    if (c->anon) a &= ~M_PUBLIC;
    return a;
}
static char *base_name(const char *p)
{
    const char *s = strrchr(p, '/'), *b = strrchr(p, '\\');
    if (b && (!s || b > s)) s = b;
    return jc_strdup(s ? s + 1 : p);
}
static void check_abstract_impl(Cls *c)
{
    Cls *k;
    int i;
    Mth *am[200];
    int n = 0, j;
    if (c->flags & (M_ABSTRACT | M_INTERFACE)) return;
    (void)i;
    for (k = c; k; k = k->super) {
        Mth *m;
        cls_load(k);
        for (m = k->methods; m; m = m->next)
            if ((m->flags & M_ABSTRACT) && !m->isctor && n < 200 && k != c) am[n++] = m;
    }
    {
        /* interface methods */
        Cls *stack[100];
        int sp = 0;
        for (k = c; k; k = k->super) { cls_load(k); for (i = 0; i < k->niface && sp < 99; i++) stack[sp++] = k->ifaces[i]; }
        while (sp > 0) {
            Mth *m;
            k = stack[--sp];
            cls_load(k);
            for (m = k->methods; m; m = m->next) if ((m->flags & M_ABSTRACT) && n < 200) am[n++] = m;
            for (i = 0; i < k->niface && sp < 99; i++) stack[sp++] = k->ifaces[i];
        }
    }
    for (j = 0; j < n; j++) {
        Mth *impl[40], *mm = am[j];
        int ni = 0, q, found = 0;
        cls_all_methods(c, mm->name, impl, &ni, 40);
        for (q = 0; q < ni; q++) {
            if (impl[q]->flags & M_ABSTRACT) continue;
            if (impl[q]->nparams != mm->nparams) continue;
            found = 1; break;
        }
        if (!found) { jc_error(c->decl->line, "%s is not abstract and does not override abstract method %s(...) in %s", c->simple[0] ? c->simple : c->name, mm->name, mm->owner->simple); return; }
    }
}
void compile_class(Cls *c)
{
    Mth *m;
    Fld *f;
    Capture *k;
    Cls *mc;
    OutClass *o;
    int iter;
    const char *savef = jc_file;
    if (c->out) return;
    if (c->unit && c->unit->cstr) jc_file = c->unit->cstr;
    cls_declare(c);
    o = oc_new(c);
    c->out = o;
    o->access = class_access(c);
    o->srcfile = c->unit && c->unit->cstr ? base_name(c->unit->cstr) : 0;
    if (c->decl->op == 2 || (c->flags & M_INTERFACE)) {
        for (m = c->methods; m; m = m->next) if (m->decl && m->decl->c && !(m->flags & M_STATIC)) o->version = 52;
    }
    c->sig = sig_of_class(c);
    for (f = c->fields; f; f = f->next) {
        int a = f->flags & (M_PUBLIC | M_PRIVATE | M_PROTECTED | M_STATIC | M_FINAL | M_VOLATILE | M_TRANSIENT);
        if (f->flags & M_ENUM) a |= 0x4000;
        if (c->flags & M_INTERFACE) a |= M_PUBLIC | M_STATIC | M_FINAL;
        if (!(f->flags & M_ENUM) && (f->flags & M_FINAL) && (f->flags & M_STATIC)) field_const(f);
        write_field(c, f, a);
    }
    if (cls_is_enum(c)) write_synth_field(c, "$VALUES", ty_array(ty_class(c)), 0x101A);
    if (c->flags & M_INTERFACE) {}
    else {
        Mth *am0;
        if (!(c->flags & M_ABSTRACT) && !cls_is_enum(c))
            for (am0 = c->methods; am0; am0 = am0->next)
                if ((am0->flags & M_ABSTRACT) && !am0->isctor && c->decl) {
                    jc_error(c->decl->line, "%s is not abstract and does not override abstract method %s(...)", c->simple[0] ? c->simple : c->name, am0->name);
                    break;
                }
        check_abstract_impl(c);
    }
    for (m = c->methods; m; m = m->next) if (!m->isctor && m->decl) protect(compile_method, c, m);
    if (cls_is_enum(c)) gen_enum_methods(c);
    if (has_static_code(c)) protect(compile_clinit, c, 0);
    if (!(c->flags & M_INTERFACE)) {
        if (c->islocal) {
            for (iter = 0; iter < 4; iter++) {
                int before = c->ncaptures, errs = jc_errors();
                for (m = c->methods; m; m = m->next) if (m->isctor) protect(dry_ctor, c, m);
                if (c->ncaptures == before || jc_errors() != errs) break;
            }
        }
        for (m = c->methods; m; m = m->next) if (m->isctor) protect(compile_ctor, c, m);
    }
    gen_bridges(c);
    if (needs_outer(c) && c->outer) write_synth_field(c, "this$0", ty_class(c->outer), 0x1010);
    for (k = c->captures; k; k = k->next) write_synth_field(c, k->fname, k->lv->type, 0x1010);
    if (jc_outs_tail) jc_outs_tail->next = o; else jc_outs = o;
    jc_outs_tail = o;
    for (mc = c->members; mc; mc = mc->nextmember) compile_class(mc);
    jc_file = savef;
}

/* private members used across nested classes lose ACC_PRIVATE in the output (there are no nest-mates in class version 49) */
void jc_finish_class(OutClass *o)
{
    int i;
    for (i = 0; i < o->nfp; i++) if (o->fsym[i]->flags & ACC_ACCESSED) {
        int a = (o->fields.b[o->fpos[i]] << 8) | o->fields.b[o->fpos[i] + 1];
        buf_set2(&o->fields, o->fpos[i], a & ~M_PRIVATE);
    }
    for (i = 0; i < o->nmp; i++) if (o->msym[i] && (o->msym[i]->flags & ACC_ACCESSED)) {
        int a = (o->methods.b[o->mpos[i]] << 8) | o->methods.b[o->mpos[i] + 1];
        buf_set2(&o->methods, o->mpos[i], a & ~M_PRIVATE);
    }
}
void compile_all(Cls **classes, int n)
{
    int i;
    jc_stmt_init();
    for (i = 0; i < n; i++) compile_class(classes[i]);
}
