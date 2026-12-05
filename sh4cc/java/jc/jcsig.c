/* jcsig.c: generic Signature attributes for the classes sh4jc writes */
#include "jc2.h"

static void tsig(Type *t, char *out)
{
    int i;
    switch (t->kind) {
    case 'L':
        if (t->wild == '?') { strcat(out, "*"); return; }
        if (t->wild == '+') strcat(out, "+"); else if (t->wild == '-') strcat(out, "-");
        strcat(out, "L"); strcat(out, t->cls->name);
        if (t->nargs) { strcat(out, "<"); for (i = 0; i < t->nargs; i++) tsig(t->args[i], out); strcat(out, ">"); }
        strcat(out, ";");
        return;
    case '[': strcat(out, "["); tsig(t->elem, out); return;
    case 'T': strcat(out, "T"); strcat(out, t->tvar); strcat(out, ";"); return;
    default: { int n = (int)strlen(out); out[n] = t->kind; out[n + 1] = 0; }
    }
}
static int generic(Type *t)
{
    if (t->kind == 'T') return 1;
    if (t->kind == '[') return generic(t->elem);
    if (t->kind == 'L') return t->nargs > 0;
    return 0;
}
static void tparams_sig(char **names, Type **bounds, int n, char *out)
{
    int i;
    if (!n) return;
    strcat(out, "<");
    for (i = 0; i < n; i++) {
        Type *b = bounds && bounds[i] ? bounds[i] : ty_object();
        strcat(out, names[i]);
        strcat(out, (b->kind == 'L' && (b->cls->flags & M_INTERFACE)) ? "::" : ":");
        tsig(b, out);
    }
    strcat(out, ">");
}
char *sig_of_class(Cls *c)
{
    char buf[1500];
    int i, need = c->ntparams > 0;
    if (c->supertype && generic(c->supertype)) need = 1;
    for (i = 0; i < c->niface; i++) if (c->iftypes[i] && generic(c->iftypes[i])) need = 1;
    if (!need) return 0;
    buf[0] = 0;
    tparams_sig(c->tparams, c->tbounds, c->ntparams, buf);
    tsig(c->supertype ? c->supertype : ty_object(), buf);
    for (i = 0; i < c->niface; i++) tsig(c->iftypes[i], buf);
    return jc_strdup(buf);
}
char *sig_of_method(Mth *m)
{
    char buf[1500];
    int i, need = m->ntparams > 0 || generic(m->ret);
    for (i = 0; i < m->nparams; i++) if (generic(m->ptypes[i])) need = 1;
    if (!need) return 0;
    buf[0] = 0;
    tparams_sig(m->tparams, m->tbounds, m->ntparams, buf);
    strcat(buf, "(");
    for (i = 0; i < m->nparams; i++) tsig(m->ptypes[i], buf);
    strcat(buf, ")");
    tsig(m->ret, buf);
    return jc_strdup(buf);
}
char *sig_of_field(Fld *f)
{
    char buf[800];
    if (!generic(f->type)) return 0;
    buf[0] = 0;
    tsig(f->type, buf);
    return jc_strdup(buf);
}
