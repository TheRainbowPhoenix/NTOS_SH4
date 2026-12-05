/* jcenum.c: enum lowering and bridge methods */
#include "jc2.h"

extern int jc_last_phase;
void jc_write_method(Cls *c, Mth *m, const char *name, const char *desc, int access, int code);   /* jcclass.c */

static Mth *find_src_method(Cls *c, const char *name)
{
    Mth *m;
    for (m = c->methods; m; m = m->next) if (!m->decl && !m->isctor && !strcmp(m->name, name)) return m;
    return 0;
}
int enum_has_bodies(Cls *c)
{
    Node *k;
    for (k = c->decl->d; k; k = k->next) if (k->b) return 1;
    return 0;
}
/* the subclass of enum c for a constant with a class body; its constructor mirrors m */
static Cls *enum_body_class(Cls *c, Node *k, Mth *m)
{
    Cls *sub;
    Node *decl = jc_node(N_CLASS, k->line);
    Mth *ac;
    int i;
    decl->op = 1;
    decl->c = k->b->c;
    sub = cls_new_source(jc_fmt("%s$%d", c->name, ++c->nanon), decl, c);
    sub->anon = 1; sub->islocal = 1; sub->simple = "";
    sub->defscope = F->locals;
    sub->hasouterthis = 0; sub->isinner = 0;
    sub->flags &= ~M_STATIC;
    sub->unit = c->unit; sub->pkg = c->pkg;
    sub->enumbody = 1;
    cls_declare(sub);
    sub->super = c; sub->supertype = ty_class(c);
    for (ac = sub->methods; ac && !ac->isctor; ac = ac->next) ;
    if (ac && m) {
        ac->ptypes = (Type **)jc_alloc((m->nparams + 1) * (int)sizeof(Type *));
        for (i = 0; i < m->nparams; i++) ac->ptypes[i] = m->ptypes[i];
        ac->nparams = m->nparams; ac->desc = m->desc; ac->superctor = m;
        ac->flags = m->flags & 0x80;
    }
    return sub;
}
void gen_enum_clinit(Cls *c)
{
    Node *k, *a;
    int ord = 0, n = 0;
    Type *self = ty_class(c);
    for (k = c->decl->d; k; k = k->next, ord++) {
        Mth *m;
        jmp_buf jb;
        jmp_buf *saved = jc_stmt_jmp;
        CFrame *sf = F;
        int depth = F->code.depth;
        jc_stmt_jmp = &jb;
        if (setjmp(jb) == 0) {
            for (a = k->a; a; a = a->next) attr(a, 0);
            m = resolve_ctor(c, self, k->a, k->line, 0);
            set_line(k->line);
            {
                Cls *oc = c;
                Mth *cm = m;
                int phase3 = jc_last_phase == 3;
                if (k->b) {
                    oc = enum_body_class(c, k, m);
                    for (cm = oc->methods; cm && !cm->isctor; cm = cm->next) ;
                    compile_class(oc);
                }
                emit_cp(187, oc_class(F->oc, oc->name));
                emit(89);
                emit_sconst(k->name);
                emit_iconst(ord);
                gen_args(m, self, k->a, phase3);
                emit_invoke(183, oc->name, "<init>", ctor_full_desc(oc, cm));
            }
            emit_field(179, c, k->name, self);
        } else { F = sf; F->code.depth = depth; }
        jc_stmt_jmp = saved;
        n++;
    }
    emit_iconst(n);
    emit_cp(189, oc_class(F->oc, c->name));
    ord = 0;
    for (k = c->decl->d; k; k = k->next, ord++) {
        emit(89); emit_iconst(ord);
        emit_field(178, c, k->name, self);
        emit(83);
    }
    emit_field(179, c, "$VALUES", ty_array(self));
}
void gen_enum_methods(Cls *c)
{
    Mth *v = find_src_method(c, "values"), *vo = find_src_method(c, "valueOf");
    Type *self = ty_class(c), *arr = ty_array(self);
    CFrame *old = F;
    if (v) {
        F = (CFrame *)jc_alloc(sizeof(CFrame));
        frame_begin(c, v, 1);
        F->ret = arr;
        emit_field(178, c, "$VALUES", arr);
        emit_invoke(182, ty_desc(arr), "clone", "()Ljava/lang/Object;");
        emit_cp(192, oc_class(F->oc, ty_desc(arr)));
        emit(176);
        jc_write_method(c, v, "values", v->desc, M_PUBLIC | M_STATIC, 1);
        F = old;
    }
    if (vo) {
        Node *k;
        char *canon = jc_strdup(c->name);
        int i;
        for (i = 0; canon[i]; i++) if (canon[i] == '/' || canon[i] == '$') canon[i] = '.';
        F = (CFrame *)jc_alloc(sizeof(CFrame));
        frame_begin(c, vo, 1);
        F->ret = self;
        alloc_slots(1);
        for (k = c->decl->d; k; k = k->next) {
            Label *next = new_label();
            emit(42);
            emit_sconst(k->name);
            emit_invoke(182, "java/lang/String", "equals", "(Ljava/lang/Object;)Z");
            emit_jump(153, next);
            emit_field(178, c, k->name, self);
            emit(176);
            place(next);
        }
        emit_cp(187, oc_class(F->oc, "java/lang/IllegalArgumentException"));
        emit(89);
        emit_cp(187, oc_class(F->oc, "java/lang/StringBuffer"));
        emit(89);
        emit_invoke(183, "java/lang/StringBuffer", "<init>", "()V");
        emit_sconst(jc_fmt("No enum constant %s.", canon));
        emit_invoke(182, "java/lang/StringBuffer", "append", "(Ljava/lang/String;)Ljava/lang/StringBuffer;");
        emit(42);
        emit_invoke(182, "java/lang/StringBuffer", "append", "(Ljava/lang/String;)Ljava/lang/StringBuffer;");
        emit_invoke(182, "java/lang/StringBuffer", "toString", "()Ljava/lang/String;");
        emit_invoke(183, "java/lang/IllegalArgumentException", "<init>", "(Ljava/lang/String;)V");
        emit(191);
        jc_write_method(c, vo, "valueOf", vo->desc, M_PUBLIC | M_STATIC, 1);
        F = old;
    }
}

/* ------------------------------------------------------------------ bridges */
static int overrides(Cls *c, Mth *m, Mth *sm)
{
    Type *sup;
    int i;
    if (sm->nparams != m->nparams) return 0;
    sup = ty_supertype_as(this_type(c), sm->owner);
    for (i = 0; i < m->nparams; i++) {
        Type *p = sm->ptypes[i];
        if (sup) p = ty_subst(p, sm->owner, sup);
        if (!ty_same(ty_erase(p), ty_erase(m->ptypes[i]))) return 0;
    }
    return 1;
}
static void emit_bridge(Cls *c, Mth *m, Mth *sm)
{
    CFrame *old = F;
    const char *d = sm->desc + 1, *e;
    int slot = 1, i = 0;
    F = (CFrame *)jc_alloc(sizeof(CFrame));
    frame_begin(c, m, 0);
    alloc_slots(sm->nparams ? 0 : 0);
    emit(42);
    while (*d != ')') {
        Type *pt = ty_from_desc(d, &e);
        d = e;
        emit_load_type(pt, slot);
        slot += ty_slots(pt);
        if (ty_isref(pt) && !ty_same(pt, ty_erase(m->ptypes[i]))) emit_checkcast(m->ptypes[i]);
        i++;
    }
    F->nextslot = slot; if (slot > F->maxslot) F->maxslot = slot;
    emit_invoke(182, c->name, m->name, m->desc);
    d = strchr(sm->desc, ')') + 1;
    { Type *rt = ty_from_desc(d, &e); if (*d == 'V') rt = ty_prim('V'); emit_return_for(rt); }
    jc_write_method(c, 0, m->name, sm->desc, (m->flags & (M_PUBLIC | M_PROTECTED)) | 0x1040, 1);
    F = old;
}
static void collect_supers(Cls *c, Cls **out, int *n)
{
    int i, j;
    Cls *s;
    cls_load(c);
    if (c->super) { s = c->super; for (j = 0; j < *n; j++) if (out[j] == s) break; if (j == *n && *n < 60) { out[(*n)++] = s; collect_supers(s, out, n); } }
    for (i = 0; i < c->niface; i++) { s = c->ifaces[i]; for (j = 0; j < *n; j++) if (out[j] == s) break; if (j == *n && *n < 60) { out[(*n)++] = s; collect_supers(s, out, n); } }
}
void gen_bridges(Cls *c)
{
    Cls *sups[64];
    int ns = 0, i;
    Mth *m;
    char *done[64];
    int nd = 0;
    if (c->flags & M_INTERFACE) return;
    collect_supers(c, sups, &ns);
    for (m = c->methods; m; m = m->next) {
        if (!m->decl || m->isctor || (m->flags & (M_STATIC | M_PRIVATE))) continue;
        for (i = 0; i < ns; i++) {
            Mth *sm;
            cls_load(sups[i]);
            for (sm = sups[i]->methods; sm; sm = sm->next) {
                int k, dup = 0;
                if (sm->isctor || (sm->flags & (M_STATIC | M_PRIVATE)) || strcmp(sm->name, m->name)) continue;
                if (!strcmp(sm->desc, m->desc)) continue;
                if (!overrides(c, m, sm)) continue;
                if (cls_find_declared(c, m->name, sm->desc)) continue;
                for (k = 0; k < nd; k++) if (!strcmp(done[k], jc_fmt("%s%s", m->name, sm->desc))) dup = 1;
                if (dup || nd >= 64) continue;
                done[nd++] = jc_fmt("%s%s", m->name, sm->desc);
                emit_bridge(c, m, sm);
            }
        }
    }
}
