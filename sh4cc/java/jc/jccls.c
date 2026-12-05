/* jccls.c: types, classes (loaded through the VM or declared in source), name resolution, generics (Signature) */
#include "jc.h"

JVM *jc_vm;
Cls *(*jc_local_class)(const char *name);
char **jc_cur_tvars; Type **jc_cur_tbounds; int jc_cur_ntvars;
#define HT 512
static Cls *htab[HT];
static Type prim_types[128];
static Type null_type;

static unsigned hashs(const char *s) { unsigned h = 0; while (*s) h = h * 31 + (unsigned char)*s++; return h % HT; }
Cls *cls_lookup_loaded(const char *n)
{
    Cls *c;
    for (c = htab[hashs(n)]; c; c = c->hashnext) if (!strcmp(c->name, n)) return c;
    return 0;
}
static Cls *reg(const char *name)
{
    Cls *c = (Cls *)jc_alloc(sizeof(Cls));
    unsigned h = hashs(name);
    char *p;
    c->name = jc_strdup(name);
    p = strrchr(c->name, '/');
    p = p ? p + 1 : c->name;
    if (strrchr(p, '$')) p = strrchr(p, '$') + 1;
    c->simple = p;
    c->hashnext = htab[h];
    htab[h] = c;
    return c;
}
void cls_init(JVM *vm)
{
    int i;
    jc_vm = vm;
    vm->keepsig = 1;
    for (i = 0; i < 128; i++) prim_types[i].kind = 0;
    {
        const char *pk = "VZBCSIJFD";
        for (i = 0; pk[i]; i++) { prim_types[(int)pk[i]].kind = pk[i]; prim_types[(int)pk[i]].desc = jc_fmt("%c", pk[i]); }
    }
    null_type.kind = 'N';
    null_type.desc = "Ljava/lang/Object;";
}
Type *ty_prim(char k) { return &prim_types[(int)k]; }
Type *ty_null(void) { return &null_type; }
Type *ty_class(Cls *c)
{
    if (!c->rawtype) {
        Type *t = (Type *)jc_alloc(sizeof(Type));
        t->kind = 'L';
        t->cls = c;
        c->rawtype = t;
    }
    return c->rawtype;
}
Type *ty_array(Type *e)
{
    if (!e->arrof) {
        Type *t = (Type *)jc_alloc(sizeof(Type));
        t->kind = '[';
        t->elem = e;
        e->arrof = t;
    }
    return e->arrof;
}
Cls *cls_object(void) { static Cls *c; if (!c) c = cls_find("java/lang/Object"); return c; }
Cls *cls_string(void) { static Cls *c; if (!c) c = cls_find("java/lang/String"); return c; }
Type *ty_object(void) { return ty_class(cls_object()); }
Type *ty_string(void) { return ty_class(cls_string()); }
int ty_isstring(Type *t) { return t && t->kind == 'L' && t->cls == cls_string(); }
int ty_isprim(Type *t) { return t->kind != 'L' && t->kind != '[' && t->kind != 'N' && t->kind != 'T' && t->kind != 'V'; }
int ty_isnumeric(Type *t) { return ty_isprim(t) && t->kind != 'Z'; }
int ty_isintegral(Type *t) { return t->kind == 'B' || t->kind == 'S' || t->kind == 'C' || t->kind == 'I' || t->kind == 'J'; }
int ty_isref(Type *t) { return t->kind == 'L' || t->kind == '[' || t->kind == 'N' || t->kind == 'T'; }
int ty_slots(Type *t) { return t->kind == 'V' ? 0 : (t->kind == 'J' || t->kind == 'D') ? 2 : 1; }
Type *ty_erase_tvar(Type *t)
{
    if (t->kind == 'T') return t->bound ? ty_erase_tvar(t->bound) : ty_object();
    return t;
}
char *ty_desc(Type *t)
{
    char buf[400];
    if (t->desc) return t->desc;
    switch (t->kind) {
    case 'L': sprintf(buf, "L%s;", t->cls->name); break;
    case '[': sprintf(buf, "[%s", ty_desc(t->elem)); break;
    case 'T': return ty_desc(ty_erase_tvar(t));
    default: buf[0] = t->kind; buf[1] = 0;
    }
    t->desc = jc_strdup(buf);
    return t->desc;
}
char *ty_str(Type *t)
{
    char buf[400];
    int i;
    switch (t->kind) {
    case 'L':
        strcpy(buf, t->cls->name);
        for (i = 0; buf[i]; i++) if (buf[i] == '/' || buf[i] == '$') buf[i] = '.';
        if (t->nargs) {
            strcat(buf, "<");
            for (i = 0; i < t->nargs; i++) { if (i) strcat(buf, ","); strncat(buf, ty_str(t->args[i]), 100); }
            strcat(buf, ">");
        }
        return jc_strdup(buf);
    case '[': return jc_fmt("%s[]", ty_str(t->elem));
    case 'T': return t->tvar;
    case 'N': return "<null>";
    case 'V': return "void";
    case 'Z': return "boolean"; case 'B': return "byte"; case 'C': return "char"; case 'S': return "short"; case 'I': return "int";
    case 'J': return "long"; case 'F': return "float"; case 'D': return "double";
    }
    return "?";
}
int ty_same(Type *a, Type *b)
{
    if (a == b) return 1;
    if (a->kind != b->kind) return 0;
    if (a->kind == 'L') return a->cls == b->cls;
    if (a->kind == '[') return ty_same(a->elem, b->elem);
    return 1;
}
Type *ty_from_desc(const char *d, const char **end)
{
    switch (*d) {
    case 'L': {
        const char *e = strchr(d, ';');
        char buf[300];
        Cls *c;
        int n = (int)(e - d - 1);
        if (n > 290) n = 290;
        memcpy(buf, d + 1, n); buf[n] = 0;
        *end = e + 1;
        c = cls_find(buf);
        if (!c) { jc_error(0, "class file for %s not found", buf); c = cls_object(); }
        return ty_class(c);
    }
    case '[': { Type *e = ty_from_desc(d + 1, end); return ty_array(e); }
    default: *end = d + 1; return ty_prim(*d);
    }
}

/* ---------------------------------------------------------------- generic signatures */
typedef struct SigCtx { char **names; Type **bounds; int n; Cls *cls; Mth *m; } SigCtx;
static Type *sig_type(const char **p, SigCtx *x);
static Type *tvar_lookup(SigCtx *x, const char *name)
{
    int i;
    for (i = 0; i < x->n; i++) if (!strcmp(x->names[i], name)) {
        Type *t = (Type *)jc_alloc(sizeof(Type));
        t->kind = 'T'; t->tvar = x->names[i]; t->bound = x->bounds[i];
        return t;
    }
    return 0;
}
static Type *sig_type(const char **p, SigCtx *x)
{
    const char *s = *p;
    Type *t;
    if (*s == 'L') {
        char buf[300];
        int n = 0;
        Cls *c;
        Type **args = 0;
        int nargs = 0;
        s++;
        while (*s != ';' && *s != '<') {
            if (*s == '.') buf[n++] = '$'; else buf[n++] = *s;
            s++;
            if (n > 290) break;
        }
        buf[n] = 0;
        if (*s == '<') {
            Type *tmp[16];
            s++;
            while (*s != '>') {
                if (*s == '*') { Type *w = (Type *)jc_alloc(sizeof(Type)); w->kind = 'L'; w->cls = cls_object(); w->wild = '?'; tmp[nargs++] = w; s++; }
                else if (*s == '+' || *s == '-') {
                    char w = *s++;
                    Type *b = sig_type(&s, x), *wt = (Type *)jc_alloc(sizeof(Type));
                    *wt = *b;
                    wt->wild = w;
                    wt->desc = 0; wt->arrof = 0;
                    tmp[nargs++] = wt;
                } else tmp[nargs++] = sig_type(&s, x);
                if (nargs >= 15) break;
            }
            s++;
            args = (Type **)jc_alloc(nargs * (int)sizeof(Type *) + 4);
            memcpy(args, tmp, nargs * sizeof(Type *));
            while (*s == '.') {                                   /* Outer<A>.Inner<B>: keep the inner arguments only */
                int k = 0;
                s++;
                buf[n++] = '$';
                while (*s != ';' && *s != '<' && *s != '.') buf[n++] = *s++;
                buf[n] = 0;
                (void)k;
                if (*s == '<') { int d = 1; s++; while (d) { if (*s == '<') d++; else if (*s == '>') d--; s++; } }
            }
        }
        if (*s == ';') s++;
        c = cls_find(buf);
        if (!c) { jc_error(0, "class file for %s not found", buf); c = cls_object(); }
        if (nargs) {
            t = (Type *)jc_alloc(sizeof(Type));
            t->kind = 'L'; t->cls = c; t->args = args; t->nargs = nargs;
        } else t = ty_class(c);
        *p = s;
        return t;
    }
    if (*s == 'T') {
        char nm[80];
        int n = 0;
        s++;
        while (*s != ';' && n < 78) nm[n++] = *s++;
        nm[n] = 0;
        s++;
        *p = s;
        t = tvar_lookup(x, nm);
        if (!t) { t = (Type *)jc_alloc(sizeof(Type)); t->kind = 'T'; t->tvar = jc_strdup(nm); }
        return t;
    }
    if (*s == '[') { Type *e; s++; e = sig_type(&s, x); *p = s; return ty_array(e); }
    *p = s + 1;
    return ty_prim(*s);
}
/* <T:Lbound;U::Liface;> : fills names/bounds */
static void sig_tparams(const char **p, SigCtx *x, char ***names, Type ***bounds, int *n)
{
    const char *s = *p;
    char *nm[16];
    const char *bpos[16];
    int cnt = 0, i;
    if (*s != '<') { *n = 0; return; }
    s++;
    while (*s != '>' && cnt < 15) {
        char buf[80];
        int k = 0;
        while (*s != ':' && k < 78) buf[k++] = *s++;
        buf[k] = 0;
        nm[cnt] = jc_strdup(buf);
        bpos[cnt] = s;
        /* skip bounds: ':' [class-bound] (':' iface-bound)* */
        while (*s == ':') {
            s++;
            if (*s == ':') continue;
            {
                int d = 0;
                if (*s == 'T') { while (*s != ';') s++; s++; }
                else if (*s == '[') { s++; if (*s == 'L') { while (*s != ';') { if (*s == '<') d++; if (*s == '>') d--; s++; if (d == 0 && *s == ';') break; } s++; } else s++; }
                else {
                    while (*s) { if (*s == '<') d++; else if (*s == '>') d--; else if (*s == ';' && d == 0) break; s++; }
                    s++;
                }
            }
        }
        cnt++;
    }
    s++;
    *names = (char **)jc_alloc((cnt + 1) * (int)sizeof(char *));
    *bounds = (Type **)jc_alloc((cnt + 1) * (int)sizeof(Type *));
    for (i = 0; i < cnt; i++) (*names)[i] = nm[i];
    /* the names must be visible while parsing bounds (F-bounded types), so install them first with Object bounds */
    for (i = 0; i < cnt; i++) (*bounds)[i] = ty_object();
    {
        SigCtx y;
        int nn = x->n + cnt, j;
        y = *x;
        y.names = (char **)jc_alloc((nn + 1) * (int)sizeof(char *));
        y.bounds = (Type **)jc_alloc((nn + 1) * (int)sizeof(Type *));
        for (j = 0; j < x->n; j++) { y.names[j] = x->names[j]; y.bounds[j] = x->bounds[j]; }
        for (j = 0; j < cnt; j++) { y.names[x->n + j] = (*names)[j]; y.bounds[x->n + j] = (*bounds)[j]; }
        y.n = nn;
        for (i = 0; i < cnt; i++) {
            const char *b = bpos[i];
            while (*b == ':') b++;
            if (*b == 'L' || *b == 'T' || *b == '[') {
                const char *q = b;
                Type *bt = sig_type(&q, &y);
                (*bounds)[i] = bt;
                y.bounds[x->n + i] = bt;
            }
        }
    }
    *n = cnt;
    *p = s;
}

/* ---------------------------------------------------------------- loading from the VM */
static void load_from_vm(Cls *c)
{
    JClass *jc = c->jc;
    int i;
    SigCtx x;
    Mth *mt = 0, *mtail = 0;
    Fld *ft = 0;
    x.names = 0; x.bounds = 0; x.n = 0; x.cls = c; x.m = 0;
    c->loaded = 1;
    if (jc->builtin) { vm_ensure_init(jc_vm, jc); jc_vm->exc = 0; }
    c->flags = jc->flags;
    if (c->sig) {
        const char *p = c->sig;
        sig_tparams(&p, &x, &c->tparams, &c->tbounds, &c->ntparams);
        x.names = c->tparams; x.bounds = c->tbounds; x.n = c->ntparams;
        c->supertype = sig_type(&p, &x);
        c->super = c->supertype->cls;
        c->iftypes = (Type **)jc_alloc((jc->niface + 2) * (int)sizeof(Type *));
        c->ifaces = (Cls **)jc_alloc((jc->niface + 2) * (int)sizeof(Cls *));
        for (i = 0; *p && i < jc->niface; i++) { c->iftypes[i] = sig_type(&p, &x); c->ifaces[i] = c->iftypes[i]->cls; }
        c->niface = i;
    } else {
        if (jc->super) { c->super = cls_find(jc->super->name); c->supertype = c->super ? ty_class(c->super) : 0; }
        c->iftypes = (Type **)jc_alloc((jc->niface + 2) * (int)sizeof(Type *));
        c->ifaces = (Cls **)jc_alloc((jc->niface + 2) * (int)sizeof(Cls *));
        for (i = 0; i < jc->niface; i++) {
            Cls *ic = cls_find(jc->ifaces[i]->name);
            c->ifaces[i] = ic;
            c->iftypes[i] = ty_class(ic);
        }
        c->niface = jc->niface;
        if (!strcmp(c->name, "java/lang/Comparable")) {                 /* the native class has no Signature: give it its generic shape */
            c->tparams = (char **)jc_alloc(2 * sizeof(char *)); c->tbounds = (Type **)jc_alloc(2 * sizeof(Type *));
            c->tparams[0] = "T"; c->tbounds[0] = ty_object(); c->ntparams = 1;
        }
    }
    x.names = c->tparams; x.bounds = c->tbounds; x.n = c->ntparams;
    for (i = 0; i < jc->nfields; i++) {
        JField *jf = &jc->fields[i];
        Fld *f = (Fld *)jc_alloc(sizeof(Fld));
        const char *e;
        f->name = jf->name; f->flags = jf->flags; f->owner = c; f->sig = jf->sig;
        if (jf->sig) { const char *p = jf->sig; f->type = sig_type(&p, &x); }
        else f->type = ty_from_desc(jf->desc, &e);
        f->init = 0;
        if (jf->cvalue && (jf->flags & ACC_FINAL) && (jf->flags & ACC_STATIC)) {
            int tag = cp_tag(jc, jf->cvalue);
            f->hasconst = 1; f->constdone = 1;
            if (tag == CP_INT || tag == CP_FLOAT) f->cv0 = cp_i4(jc, jf->cvalue);
            else if (tag == CP_LONG || tag == CP_DOUBLE) { int o = jc->cpoff[jf->cvalue] + 1; f->cv0 = ((int)(jc->data[o] << 24 | jc->data[o+1] << 16 | jc->data[o+2] << 8 | jc->data[o+3])); f->cv1 = ((int)(jc->data[o+4] << 24 | jc->data[o+5] << 16 | jc->data[o+6] << 8 | jc->data[o+7])); }
            else if (tag == CP_STRING) { char buf[2000]; cp_utf8(jc, cp_u2(jc, jf->cvalue, 0), buf, sizeof buf); f->cstr = jc_strdup(buf); }
            else f->hasconst = 0;
        }
        if (jc->builtin && f->flags == (ACC_PUBLIC | ACC_STATIC | ACC_FINAL) && !f->hasconst) {      /* numeric constants of native classes */
            const char *d = jf->desc;
            if (!strcmp(c->name, "java/lang/Integer") || !strcmp(c->name, "java/lang/Long") || !strcmp(c->name, "java/lang/Short") ||
                !strcmp(c->name, "java/lang/Byte") || !strcmp(c->name, "java/lang/Character") || !strcmp(c->name, "java/lang/Float") ||
                !strcmp(c->name, "java/lang/Double") || !strcmp(c->name, "java/lang/Math")) {
                f->hasconst = (d[0] != 'L'); f->constdone = 1;
                f->cv0 = jc->statics[jf->slot]; if (jf->wide) f->cv1 = jc->statics[jf->slot + 1];
            }
        }
        f->next = 0;
        if (!c->fields) c->fields = f; else ft->next = f;
        ft = f;
    }
    for (i = 0; i < jc->nmethods; i++) {
        JMethod *jm = &jc->methods[i];
        Mth *m = (Mth *)jc_alloc(sizeof(Mth));
        const char *d = jm->desc, *e;
        Type *pt[64];
        int np = 0;
        m->name = jm->name; m->desc = jm->desc; m->flags = jm->flags; m->owner = c; m->sig = jm->sig;
        m->isctor = !strcmp(jm->name, "<init>");
        if (m->isctor || !strcmp(jm->name, "<clinit>")) { if (!m->isctor) continue; }
        if (jm->flags & 0x1000) continue;                                         /* synthetic (bridge) */
        if (jm->sig) {
            const char *p = jm->sig;
            SigCtx y;
            int j;
            sig_tparams(&p, &x, &m->tparams, &m->tbounds, &m->ntparams);
            y = x;
            if (m->ntparams) {
                y.names = (char **)jc_alloc((x.n + m->ntparams + 1) * (int)sizeof(char *));
                y.bounds = (Type **)jc_alloc((x.n + m->ntparams + 1) * (int)sizeof(Type *));
                for (j = 0; j < x.n; j++) { y.names[j] = x.names[j]; y.bounds[j] = x.bounds[j]; }
                for (j = 0; j < m->ntparams; j++) { y.names[x.n + j] = m->tparams[j]; y.bounds[x.n + j] = m->tbounds[j]; }
                y.n = x.n + m->ntparams;
            }
            p++;                                                                   /* '(' */
            while (*p != ')' && np < 60) pt[np++] = sig_type(&p, &y);
            p++;
            m->ret = sig_type(&p, &y);
            /* a signature omits the synthetic leading parameters that the descriptor has (enum ctors, inner ctors) */
            {
                int dn = 0;
                const char *q = d + 1;
                while (*q != ')') { ty_from_desc(q, &e); q = e; dn++; }
                if (dn != np) { m->sig = 0; np = 0; goto from_desc; }
            }
        } else {
        from_desc:
            d++;
            while (*d != ')' && np < 60) { pt[np++] = ty_from_desc(d, &e); d = e; }
            d++;
            m->ret = ty_from_desc(d, &e);
        }
        if (np == 1 && !strcmp(c->name, "java/lang/Comparable") && !strcmp(m->name, "compareTo")) {       /* native class without a Signature */
            Type *tv = (Type *)jc_alloc(sizeof(Type));
            tv->kind = 'T'; tv->tvar = "T"; tv->bound = ty_object();
            pt[0] = tv;
        }
        m->nparams = np;
        m->ptypes = (Type **)jc_alloc((np + 1) * (int)sizeof(Type *));
        memcpy(m->ptypes, pt, np * sizeof(Type *));
        m->next = 0;
        if (!c->methods) c->methods = m; else mtail->next = m;
        mtail = m;
    }
    (void)mt;
    if (jc->builtin && c->super && !strcmp(c->super->name, "java/lang/Object") == 0) {          /* builtin exceptions inherit Throwable's constructors in the VM */
        int has = 0;
        Mth *q, *sm;
        for (q = c->methods; q; q = q->next) if (q->isctor) has = 1;
        cls_load(c->super);
        if (!has && cls_subclass(c, cls_find("java/lang/Throwable")) && c != cls_find("java/lang/Throwable")) {
            for (sm = c->super->methods; sm; sm = sm->next) if (sm->isctor) {
                Mth *n = (Mth *)jc_alloc(sizeof(Mth));
                *n = *sm; n->owner = c; n->next = 0;
                if (!c->methods) c->methods = n; else mtail->next = n;
                mtail = n;
            }
        }
    }
}
Cls *cls_find(const char *name)
{
    Cls *c = cls_lookup_loaded(name);
    JClass *jc;
    if (c) return c;
    if (!jc_vm) return 0;
    if (name[0] == '[') return 0;
    jc = vm_find_class(jc_vm, name);
    if (!jc) { jc_vm->exc = 0; return 0; }
    c = cls_lookup_loaded(name);
    if (c) return c;
    c = reg(name);
    c->jc = jc;
    c->sig = jc->sig;
    c->flags = jc->flags;
    {
        char *dollar = strchr(c->simple, '$');
        (void)dollar;
    }
    return c;
}
void cls_load(Cls *c)
{
    if (c->loaded) return;
    if (c->jc) { load_from_vm(c); return; }
    if (c->decl) cls_declare(c);
}
int cls_is_enum(Cls *c) { return (c->flags & M_ENUM) != 0; }
int cls_subclass(Cls *c, Cls *base)
{
    int i;
    if (c == base) return 1;
    if (!c) return 0;
    cls_load(c);
    if (c->super && cls_subclass(c->super, base)) return 1;
    for (i = 0; i < c->niface; i++) if (c->ifaces[i] && cls_subclass(c->ifaces[i], base)) return 1;
    return base == cls_object();
}
Fld *cls_field(Cls *c, const char *name)
{
    Fld *f;
    int i;
    if (!c) return 0;
    cls_load(c);
    for (f = c->fields; f; f = f->next) if (!strcmp(f->name, name)) return f;
    for (i = 0; i < c->niface; i++) { f = cls_field(c->ifaces[i], name); if (f) return f; }
    if (c->super) return cls_field(c->super, name);
    return 0;
}
Mth *cls_find_declared(Cls *c, const char *name, const char *desc)
{
    Mth *m;
    cls_load(c);
    for (m = c->methods; m; m = m->next) if (!strcmp(m->name, name) && !strcmp(m->desc, desc)) return m;
    return 0;
}
static int have(Mth **out, int n, Mth *m)                  /* already collected, or overridden by an earlier (more derived) one */
{
    int i;
    for (i = 0; i < n; i++) if (!strcmp(out[i]->desc, m->desc) || (out[i]->nparams == m->nparams && !strcmp(out[i]->name, m->name) && out[i]->owner != m->owner &&
        0)) return 1;
    return 0;
}
void cls_all_methods(Cls *c, const char *name, Mth **out, int *n, int max)
{
    Mth *m;
    int i;
    if (!c) return;
    cls_load(c);
    for (m = c->methods; m; m = m->next) {
        if (strcmp(m->name, name)) continue;
        if (have(out, *n, m)) continue;
        if (*n < max) out[(*n)++] = m;
    }
    if (c->super) cls_all_methods(c->super, name, out, n, max);
    for (i = 0; i < c->niface; i++) cls_all_methods(c->ifaces[i], name, out, n, max);
    if (c->flags & M_INTERFACE) cls_all_methods(cls_object(), name, out, n, max);
}

/* ---------------------------------------------------------------- generics: substitution */
Type *ty_subst(Type *t, Cls *decl, Type *recv)
{
    int i;
    if (!t) return t;
    if (t->kind == 'T') {
        if (decl) for (i = 0; i < decl->ntparams; i++) if (!strcmp(decl->tparams[i], t->tvar)) {
            if (recv && recv->nargs > i && recv->args) {
                Type *a = recv->args[i];
                if (a->wild == '-' || a->wild == '?') return t->bound ? t->bound : ty_object();
                return a;
            }
            return t->bound ? ty_subst(t->bound, 0, 0) : ty_object();
        }
        return t;
    }
    if (t->kind == '[') { Type *e = ty_subst(t->elem, decl, recv); return e == t->elem ? t : ty_array(e); }
    if (t->kind == 'L' && t->nargs) {
        Type *n = (Type *)jc_alloc(sizeof(Type));
        int ch = 0;
        *n = *t;
        n->desc = 0; n->arrof = 0;
        n->args = (Type **)jc_alloc(t->nargs * (int)sizeof(Type *) + 4);
        for (i = 0; i < t->nargs; i++) { n->args[i] = ty_subst(t->args[i], decl, recv); if (n->args[i] != t->args[i]) ch = 1; }
        return ch ? n : t;
    }
    return t;
}
Type *ty_supertype_as(Type *t, Cls *target)
{
    int i;
    Cls *c;
    if (t->kind != 'L') return 0;
    c = t->cls;
    if (c == target) return t;
    cls_load(c);
    if (c->supertype) {
        Type *s = ty_subst(c->supertype, c, t);
        if (t->nargs == 0 && c->ntparams) s = ty_subst(c->supertype, c, 0);
        s = ty_supertype_as(s, target);
        if (s) return s;
    }
    for (i = 0; i < c->niface; i++) {
        Type *s = c->iftypes[i];
        if (!s) continue;
        s = ty_subst(s, c, t->nargs ? t : 0);
        s = ty_supertype_as(s, target);
        if (s) return s;
    }
    return 0;
}

/* ---------------------------------------------------------------- boxing */
static const char *boxnames[] = { "Z", "java/lang/Boolean", "B", "java/lang/Byte", "C", "java/lang/Character", "S", "java/lang/Short",
    "I", "java/lang/Integer", "J", "java/lang/Long", "F", "java/lang/Float", "D", "java/lang/Double", 0 };
Type *ty_boxed(Type *p)
{
    int i;
    for (i = 0; boxnames[i]; i += 2) if (boxnames[i][0] == p->kind) return ty_class(cls_find(boxnames[i + 1]));
    return 0;
}
Type *ty_unboxed(Type *t)
{
    int i;
    if (t->kind != 'L') return 0;
    for (i = 0; boxnames[i]; i += 2) if (!strcmp(boxnames[i + 1], t->cls->name)) return ty_prim(boxnames[i][0]);
    return 0;
}

/* ---------------------------------------------------------------- assignability */
static int prim_widen(char to, char from)
{
    if (to == from) return 1;
    switch (from) {
    case 'B': return to == 'S' || to == 'I' || to == 'J' || to == 'F' || to == 'D';
    case 'S': return to == 'I' || to == 'J' || to == 'F' || to == 'D';
    case 'C': return to == 'I' || to == 'J' || to == 'F' || to == 'D';
    case 'I': return to == 'J' || to == 'F' || to == 'D';
    case 'J': return to == 'F' || to == 'D';
    case 'F': return to == 'D';
    }
    return 0;
}
int ty_assignable(Type *to, Type *from)
{
    if (to->kind == 'T') to = ty_erase_tvar(to);
    if (from->kind == 'T') from = ty_erase_tvar(from);
    if (ty_isprim(to) || ty_isprim(from)) return ty_isprim(to) && ty_isprim(from) && prim_widen(to->kind, from->kind);
    if (from->kind == 'N') return 1;
    if (to->kind == 'L') {
        if (from->kind == 'L') return cls_subclass(from->cls, to->cls);
        if (from->kind == '[') return to->cls == cls_object() || !strcmp(to->cls->name, "java/lang/Cloneable") || !strcmp(to->cls->name, "java/io/Serializable");
        return 0;
    }
    if (to->kind == '[' && from->kind == '[') {
        if (ty_isprim(to->elem) || ty_isprim(from->elem)) return ty_same(to->elem, from->elem);
        return ty_assignable(to->elem, from->elem);
    }
    return 0;
}
Type *ty_lub(Type *a, Type *b)                       /* the type of c ? a : b for reference operands */
{
    Cls *c;
    if (a->kind == 'N') return b;
    if (b->kind == 'N') return a;
    if (ty_assignable(a, b)) return a;
    if (ty_assignable(b, a)) return b;
    if (a->kind == 'L' && b->kind == 'L') {
        for (c = a->cls; c; c = c->super) { cls_load(c); if (cls_subclass(b->cls, c) && c != cls_object()) return ty_class(c); }
    }
    return ty_object();
}

/* ---------------------------------------------------------------- source classes */
Cls *cls_new_source(const char *internal, Node *decl, Cls *outer)
{
    Cls *c = reg(internal);
    Node *m;
    c->decl = decl;
    c->fromsrc = 1;
    c->outer = outer;
    c->flags = decl->flags;
    if (decl->op == 2) c->flags |= M_INTERFACE | M_ABSTRACT;
    if (decl->op == 3) c->flags |= M_ENUM | M_FINAL;
    if (decl->op == 4) c->flags |= M_INTERFACE | M_ABSTRACT;
    if (outer) {
        c->unit = outer->unit; c->pkg = outer->pkg;
        if (outer->flags & M_INTERFACE) c->flags |= M_PUBLIC | M_STATIC;
        if (decl->op == 2 || decl->op == 3 || decl->op == 4) c->flags |= M_STATIC;
        c->isinner = !(c->flags & M_STATIC);
        c->hasouterthis = c->isinner;
    }
    c->simple = decl->name ? decl->name : c->simple;
    for (m = decl->c; m; m = m->next) {
        if (m->kind == N_CLASS) {
            Cls *mc = cls_new_source(jc_fmt("%s$%s", internal, m->name), m, c);
            mc->nextmember = c->members;
            c->members = mc;
        }
    }
    return c;
}
Cls *cls_member(Cls *c, const char *simple)
{
    Cls *m;
    int i;
    char buf[300];
    if (!c) return 0;
    for (m = c->members; m; m = m->nextmember) if (!strcmp(m->simple, simple)) return m;
    if (!c->fromsrc) {
        sprintf(buf, "%s$%s", c->name, simple);
        m = cls_find(buf);
        if (m) return m;
    }
    cls_load(c);
    if (c->super) { m = cls_member(c->super, simple); if (m) return m; }
    for (i = 0; i < c->niface; i++) { m = cls_member(c->ifaces[i], simple); if (m) return m; }
    return 0;
}
static Cls *find_nested_internal(const char *path)        /* "java/util/Map/Entry": try Map$Entry */
{
    char buf[400];
    int n = (int)strlen(path), i;
    strcpy(buf, path);
    for (i = n - 1; i >= 0; i--) {
        Cls *c = cls_find(buf);
        if (c) return c;
        while (i >= 0 && buf[i] != '/') i--;
        if (i < 0) break;
        buf[i] = '$';
    }
    return cls_find(buf);
}
static Cls *by_import(Cls *ctx, const char *first)
{
    Node *u = ctx ? ctx->unit : 0, *im;
    int l = (int)strlen(first);
    for (im = u ? u->a : 0; im; im = im->next) {
        if (im->op || im->flags) continue;
        {
            int n = (int)strlen(im->name);
            if (n > l && im->name[n - l - 1] == '.' && !strcmp(im->name + n - l, first)) {
                char buf[400];
                int i;
                strcpy(buf, im->name);
                for (i = 0; buf[i]; i++) if (buf[i] == '.') buf[i] = '/';
                { Cls *c = find_nested_internal(buf); if (c) return c; }
            }
        }
    }
    return 0;
}
static Cls *first_segment(const char *first, Cls *ctx)
{
    Cls *c, *o;
    Node *u, *im;
    char buf[400];
    if (jc_local_class) { c = jc_local_class(first); if (c) return c; }
    for (o = ctx; o; o = o->outer) {
        if (o->simple && !strcmp(o->simple, first) && !o->anon) return o;
        c = cls_member(o, first);
        if (c) return c;
    }
    c = by_import(ctx, first);
    if (c) return c;
    if (ctx && ctx->pkg) {
        sprintf(buf, ctx->pkg[0] ? "%s/%s" : "%s%s", ctx->pkg, first);
        c = cls_lookup_loaded(buf);
        if (!c && !strchr(first, '$')) c = cls_find(buf);
        if (c) return c;
    } else {
        c = cls_lookup_loaded(first);
        if (c) return c;
    }
    u = ctx ? ctx->unit : 0;
    for (im = u ? u->a : 0; im; im = im->next) {
        int i;
        if (!im->op || im->flags) continue;
        sprintf(buf, "%s", im->name);
        for (i = 0; buf[i]; i++) if (buf[i] == '.') buf[i] = '/';
        {
            Cls *oc = find_nested_internal(buf);
            if (oc && !(oc->flags & 0) && cls_lookup_loaded(buf)) { c = cls_member(oc, first); if (c) return c; }
        }
        strcat(buf, "/"); strcat(buf, first);
        c = cls_find(buf);
        if (c) return c;
    }
    sprintf(buf, "java/lang/%s", first);
    c = cls_find(buf);
    if (c) return c;
    return 0;
}
Cls *resolve_cname(const char *name, Cls *ctx, int line, int quiet)
{
    char first[200], rest[300];
    const char *dot = strchr(name, '.');
    Cls *c;
    int n = dot ? (int)(dot - name) : (int)strlen(name);
    if (n > 190) n = 190;
    memcpy(first, name, n); first[n] = 0;
    c = first_segment(first, ctx);
    if (!c && dot) {                                                    /* a package-qualified name */
        char buf[400];
        int i;
        strcpy(buf, name);
        for (i = 0; buf[i]; i++) if (buf[i] == '.') buf[i] = '/';
        c = find_nested_internal(buf);
        if (c) return c;
        if (!quiet) jc_error(line, "cannot find symbol: class %s", name);
        return 0;
    }
    if (!c) { if (!quiet) jc_error(line, "cannot find symbol: class %s", name); return 0; }
    if (dot) {
        strcpy(rest, dot + 1);
        while (rest[0]) {
            char seg[200];
            char *d2 = strchr(rest, '.');
            int k = d2 ? (int)(d2 - rest) : (int)strlen(rest);
            Cls *m;
            memcpy(seg, rest, k); seg[k] = 0;
            m = cls_member(c, seg);
            if (!m) { if (!quiet) jc_error(line, "cannot find symbol: class %s in %s", seg, c->name); return 0; }
            c = m;
            if (d2) memmove(rest, d2 + 1, strlen(d2 + 1) + 1); else rest[0] = 0;
        }
    }
    return c;
}
static Type *tvar_in_scope(const char *name, Cls *ctx, Mth *mctx)
{
    Cls *o;
    int i;
    if (mctx) for (i = 0; i < mctx->ntparams; i++) if (!strcmp(mctx->tparams[i], name)) {
        Type *t = (Type *)jc_alloc(sizeof(Type)); t->kind = 'T'; t->tvar = mctx->tparams[i]; t->bound = mctx->tbounds ? mctx->tbounds[i] : 0; return t;
    }
    for (i = 0; i < jc_cur_ntvars; i++) if (!strcmp(jc_cur_tvars[i], name)) {
        Type *t = (Type *)jc_alloc(sizeof(Type)); t->kind = 'T'; t->tvar = jc_cur_tvars[i]; t->bound = jc_cur_tbounds ? jc_cur_tbounds[i] : 0; return t;
    }
    for (o = ctx; o; o = o->outer)
        for (i = 0; i < o->ntparams; i++) if (!strcmp(o->tparams[i], name)) {
            Type *t = (Type *)jc_alloc(sizeof(Type)); t->kind = 'T'; t->tvar = o->tparams[i]; t->bound = o->tbounds ? o->tbounds[i] : 0; return t;
        }
    return 0;
}
Type *resolve_type(Node *tn, Cls *ctx, Mth *mctx)
{
    Type *t;
    const char *nm = tn->name;
    int i;
    if (!strcmp(nm, "void")) t = ty_prim('V');
    else if (!strcmp(nm, "boolean")) t = ty_prim('Z');
    else if (!strcmp(nm, "byte")) t = ty_prim('B');
    else if (!strcmp(nm, "char")) t = ty_prim('C');
    else if (!strcmp(nm, "short")) t = ty_prim('S');
    else if (!strcmp(nm, "int")) t = ty_prim('I');
    else if (!strcmp(nm, "long")) t = ty_prim('J');
    else if (!strcmp(nm, "float")) t = ty_prim('F');
    else if (!strcmp(nm, "double")) t = ty_prim('D');
    else if (nm[0] == '?') {
        if (tn->b) { t = resolve_type(tn->b, ctx, mctx); { Type *w = (Type *)jc_alloc(sizeof(Type)); *w = *t; w->desc = 0; w->arrof = 0; w->wild = tn->op ? '-' : '+'; t = w; } }
        else { Type *w = (Type *)jc_alloc(sizeof(Type)); w->kind = 'L'; w->cls = cls_object(); w->wild = '?'; t = w; }
        return t;
    } else {
        t = (!strchr(nm, '.')) ? tvar_in_scope(nm, ctx, mctx) : 0;
        if (!t) {
            Cls *c = resolve_cname(nm, ctx, tn->line, 0);
            if (!c) t = ty_object();
            else {
                t = ty_class(c);
                if (tn->a && tn->a->name) {
                    Node *an;
                    int na = jc_list_len(tn->a);
                    Type *r = (Type *)jc_alloc(sizeof(Type));
                    r->kind = 'L'; r->cls = c; r->nargs = na;
                    r->args = (Type **)jc_alloc((na + 1) * (int)sizeof(Type *));
                    for (an = tn->a, i = 0; an; an = an->next, i++) r->args[i] = resolve_type(an, ctx, mctx);
                    t = r;
                }
            }
        }
    }
    for (i = 0; i < tn->ival; i++) t = ty_array(t);
    return t;
}
static char *method_desc(Type **pt, int n, Type *ret)
{
    char buf[1000];
    int i;
    strcpy(buf, "(");
    for (i = 0; i < n; i++) strcat(buf, ty_desc(pt[i]));
    strcat(buf, ")");
    strcat(buf, ty_desc(ret));
    return jc_strdup(buf);
}
static void tparams_from_nodes(Node *tp, Cls *ctx, Mth *mctx, char ***names, Type ***bounds, int *n)
{
    int cnt = jc_list_len(tp), i = 0;
    Node *p;
    *names = (char **)jc_alloc((cnt + 1) * (int)sizeof(char *));
    *bounds = (Type **)jc_alloc((cnt + 1) * (int)sizeof(Type *));
    *n = cnt;
    for (p = tp; p; p = p->next, i++) { (*names)[i] = p->name; (*bounds)[i] = ty_object(); }
    if (mctx) { mctx->tparams = *names; mctx->tbounds = *bounds; mctx->ntparams = cnt; }
    else if (ctx) { ctx->tparams = *names; ctx->tbounds = *bounds; ctx->ntparams = cnt; }
    for (p = tp, i = 0; p; p = p->next, i++) if (p->a) (*bounds)[i] = resolve_type(p->a, ctx, mctx);
}
static void add_method(Cls *c, Mth *m)
{
    Mth *t;
    m->owner = c;
    if (!c->methods) { c->methods = m; return; }
    for (t = c->methods; t->next; t = t->next) ;
    t->next = m;
}
void cls_declare(Cls *c)
{
    Node *d = c->decl, *m;
    int hasctor = 0;
    Fld *ftail = 0;
    if (c->declared) return;
    c->declared = 1;
    c->loaded = 1;
    if (d->sym) { char **n; Type **b; int cnt; tparams_from_nodes((Node *)d->sym, c, 0, &n, &b, &cnt); }
    /* header: supertypes */
    if (d->op == 3) {
        Cls *e = cls_find("java/lang/Enum");
        c->super = e;
        c->supertype = e ? ty_class(e) : ty_object();
        if (e) { Type *r = (Type *)jc_alloc(sizeof(Type)); r->kind = 'L'; r->cls = e; r->nargs = 1; r->args = (Type **)jc_alloc(8); r->args[0] = ty_class(c); c->supertype = r; }
    } else if (d->a) { c->supertype = resolve_type(d->a, c, 0); c->super = c->supertype->kind == 'L' ? c->supertype->cls : cls_object(); }
    else if (!(c->flags & M_INTERFACE) && strcmp(c->name, "java/lang/Object")) { c->super = cls_object(); c->supertype = ty_object(); }
    {
        int n = jc_list_len(d->b), i = 0;
        Node *t;
        c->iftypes = (Type **)jc_alloc((n + 1) * (int)sizeof(Type *));
        c->ifaces = (Cls **)jc_alloc((n + 1) * (int)sizeof(Cls *));
        for (t = d->b; t; t = t->next) {
            Type *it = resolve_type(t, c, 0);
            if (it->kind == 'L') { c->iftypes[i] = it; c->ifaces[i] = it->cls; i++; }
        }
        c->niface = i;
    }
    /* enum constants are fields */
    if (d->op == 3) {
        Node *k;
        int ord = 0;
        for (k = d->d; k; k = k->next, ord++) {
            Fld *f = (Fld *)jc_alloc(sizeof(Fld));
            f->name = k->name; f->type = ty_class(c); f->flags = M_PUBLIC | M_STATIC | M_FINAL | M_ENUM; f->owner = c;
            f->cv0 = ord;                                    /* ordinal, for switch */
            if (!c->fields) c->fields = f; else ftail->next = f;
            ftail = f;
        }
        c->enumcount = ord;
    }
    for (m = d->c; m; m = m->next) {
        if (m->kind == N_FIELDDECL) {
            Node *v;
            Type *bt = resolve_type(m->a, c, 0);
            for (v = m->b; v; v = v->next) {
                Fld *f = (Fld *)jc_alloc(sizeof(Fld));
                int k;
                f->name = v->name; f->type = bt; f->flags = m->flags; f->owner = c; f->init = v->a;
                for (k = 0; k < v->ival; k++) f->type = ty_array(f->type);
                if (!c->fields) c->fields = f; else ftail->next = f;
                ftail = f;
            }
        } else if (m->kind == N_METHOD) {
            Mth *mt = (Mth *)jc_alloc(sizeof(Mth));
            Node *p;
            int i = 0, np = jc_list_len(m->b);
            mt->name = m->name; mt->flags = m->flags; mt->decl = m; mt->owner = c;
            mt->isctor = m->ival == 1;
            if (c->flags & M_INTERFACE) { mt->flags |= M_PUBLIC; if (!m->c) mt->flags |= M_ABSTRACT; }
            if (m->sym) { char **n; Type **b; int cnt; tparams_from_nodes((Node *)m->sym, c, mt, &n, &b, &cnt); }
            mt->ptypes = (Type **)jc_alloc((np + 1) * (int)sizeof(Type *));
            mt->nparams = np;
            for (p = m->b; p; p = p->next) mt->ptypes[i++] = resolve_type(p->a, c, mt);
            mt->ret = m->a ? resolve_type(m->a, c, mt) : ty_prim('V');
            if (mt->isctor) hasctor = 1;
            {
                int nt = jc_list_len(m->d);
                Node *th;
                mt->throws = (Type **)jc_alloc((nt + 1) * (int)sizeof(Type *));
                for (th = m->d; th; th = th->next) mt->throws[mt->nthrows++] = resolve_type(th, c, mt);
            }
            mt->desc = method_desc(mt->ptypes, np, mt->ret);
            add_method(c, mt);
        }
    }
    if (!hasctor && !(c->flags & M_INTERFACE)) {
        Mth *mt = (Mth *)jc_alloc(sizeof(Mth));
        mt->name = "<init>"; mt->isctor = 1; mt->owner = c; mt->ret = ty_prim('V');
        mt->flags = (d->op == 3) ? M_PRIVATE : (c->flags & (M_PUBLIC | M_PROTECTED | M_PRIVATE));
        mt->desc = "()V"; mt->ptypes = (Type **)jc_alloc(4);
        add_method(c, mt);
    }
    if (d->op == 3) {                                       /* values() and valueOf(String) */
        Mth *v = (Mth *)jc_alloc(sizeof(Mth)), *vo = (Mth *)jc_alloc(sizeof(Mth));
        v->name = "values"; v->flags = M_PUBLIC | M_STATIC; v->ret = ty_array(ty_class(c)); v->ptypes = (Type **)jc_alloc(4);
        v->desc = method_desc(0, 0, v->ret); v->owner = c;
        add_method(c, v);
        vo->name = "valueOf"; vo->flags = M_PUBLIC | M_STATIC; vo->ret = ty_class(c); vo->nparams = 1;
        vo->ptypes = (Type **)jc_alloc(8); vo->ptypes[0] = ty_string(); vo->desc = method_desc(vo->ptypes, 1, vo->ret); vo->owner = c;
        add_method(c, vo);
    }
}
