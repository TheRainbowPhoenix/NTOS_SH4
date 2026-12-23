/* sh4cpp - the C++ front end of SH4CC (second executable, like MSVC's cl + c1xx).
 *
 * It translates a small, Borland C++ 3/4-era subset of C++ into the C that sh4cc
 * compiles (a cfront-style lowering):
 *
 *   classes / structs with member functions, public/private/protected labels (not enforced),
 *   constructors with base and member initialisers, destructors, single inheritance,
 *   virtual functions (one vptr + one vtable per class), implicit this, Class::method,
 *   default arguments, references (lowered to pointers), new / new[] / delete / delete[],
 *   overloaded methods (name mangling by parameter types), static members, friend (ignored),
 *   const int constants (lowered to enums), bool / true / false, // comments,
 *   declarations after statements, and a tiny iostream (cout << ..., cin >> ...).
 *
 * Not supported (reported with an error): templates, exceptions, namespaces,
 * multiple/virtual inheritance, operator overloading, RTTI, global objects that need
 * constructors.
 *
 * Usage: sh4cpp [-Idir]... input.cpp [-o output.c]
 * The output is plain C; sh4cc then compiles it.  `sh4cxx` (script) runs both steps.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------- strings */
typedef struct { char *p; int n, cap; } Str;
static void sc(Str *s, int c)
{
    if (s->n + 2 > s->cap) {
        s->cap = s->cap ? s->cap * 2 : 256;
        s->p = realloc(s->p, s->cap);
    }
    s->p[s->n++] = (char)c;
    s->p[s->n] = 0;
}
static void sa(Str *s, const char *t)
{
    if (!s->p)
        sc(s, 0), s->n = 0;
    while (*t)
        sc(s, *t++);
}
static char *sdup(const char *t)
{
    char *r = malloc(strlen(t) + 1);
    strcpy(r, t);
    return r;
}
static char *sstr(Str *s) { return s->p ? s->p : ""; }

static void fatal(const char *m, const char *a);

/* ---------------------------------------------------------------- tokens */
enum { TID, TNUM, TSTR, TCHR, TPUN, TPP, TEOF };
typedef struct { int k; char *s; } Tok;
static Tok *T;
static int nt, capT, pos;
static char *include_dirs[16];
static int ninc;
static char *seen_files[128];
static int nseen;

static void addtok(int k, const char *s, int n)
{
    char *d = malloc(n + 1);
    memcpy(d, s, n);
    d[n] = 0;
    if (nt + 1 >= capT) {
        capT = capT ? capT * 2 : 4096;
        T = realloc(T, capT * sizeof(Tok));
    }
    T[nt].k = k;
    T[nt].s = d;
    nt++;
}
static char *read_whole(const char *path)
{
    FILE *f = fopen(path, "rb");
    long n;
    char *b;
    if (!f)
        return 0;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    b = malloc(n + 2);
    n = (long)fread(b, 1, n, f);
    b[n] = 0;
    fclose(f);
    return b;
}
static const char *puncts[] = { "<<=", ">>=", "...", "->*", "::", "->", "<<", ">>", "<=", ">=", "==", "!=", "&&", "||", "++", "--", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", 0 };

static void lex_file(const char *path);
/* Borland/Microsoft calling-convention and segment keywords: ignored (windows.h defines them empty). */
static int noise_word(const char *p, int n)
{
    static const char *const words[] = { "PASCAL", "FAR", "NEAR", "CALLBACK", "WINAPI", "APIENTRY", "_export", "__export", "_far", "__far",
        "_near", "__near", "_pascal", "__pascal", "pascal", "far", "near", "huge", "_huge", "__huge", "cdecl", "_cdecl", "__cdecl",
        "_stdcall", "__stdcall", "_loadds", "__loadds", "_cs", "_ds", "_es", "_ss", "_fastcall", "__fastcall", 0 };
    int i;
    for (i = 0; words[i]; i++)
        if ((int)strlen(words[i]) == n && !strncmp(words[i], p, n))
            return 1;
    return 0;
}
static int try_include(const char *dir, const char *name)
{
    char full[600];
    char *src = 0;
    int i, v;
    for (v = 0; v < 3 && !src; v++) {
        char nm[300];
        int k;
        strncpy(nm, name, 299);
        nm[299] = 0;
        for (k = 0; nm[k]; k++)
            if (v == 1 && nm[k] >= 'A' && nm[k] <= 'Z')
                nm[k] += 32;
            else if (v == 2 && nm[k] >= 'a' && nm[k] <= 'z')
                nm[k] -= 32;
        if (dir && *dir)
            sprintf(full, "%s/%s", dir, nm);
        else
            sprintf(full, "%s", nm);
        src = read_whole(full);
    }
    if (!src)
        return 0;
    free(src);
    for (i = 0; i < nseen; i++)
        if (!strcmp(seen_files[i], full))
            return 1; /* include once */
    if (nseen < 128)
        seen_files[nseen++] = sdup(full);
    lex_file(full);
    return 1;
}
static char cur_dir[8][400];
static int dir_depth;

static char *scanned_hdrs[64];
static int nscanned;
static void add_typedef(const char *n);
/* Lex a header only to collect the names its typedefs declare (HWND, LPRECT ...), then drop the tokens. */
static void scan_header(const char *name)
{
    int i, k, save, found = 0, bdepth, pdepth;
    char full[600];
    char *cand;
    for (i = 0; i < nscanned; i++)
        if (!strcmp(scanned_hdrs[i], name))
            return;
    if (nscanned < 64)
        scanned_hdrs[nscanned++] = sdup(name);
    for (i = 0; i < ninc && !found; i++) {
        char *src;
        sprintf(full, "%s/%s", include_dirs[i], name);
        src = read_whole(full);
        if (src) {
            free(src);
            found = 1;
        }
    }
    if (!found)
        return;
    save = nt;
    lex_file(full);
    for (k = save; k < nt; k++) {
        if (T[k].k != TID || strcmp(T[k].s, "typedef"))
            continue;
        bdepth = pdepth = 0;
        cand = 0;
        for (i = k + 1; i < nt; i++) {
            const char *t = T[i].s;
            if (T[i].k == TPUN) {
                if (!strcmp(t, "{")) bdepth++;
                else if (!strcmp(t, "}")) bdepth--;
                else if (!strcmp(t, "(")) {
                    if (!bdepth && !pdepth && i + 2 < nt && !strcmp(T[i + 1].s, "*") && T[i + 2].k == TID)
                        cand = T[i + 2].s;
                    pdepth++;
                } else if (!strcmp(t, ")")) pdepth--;
                else if (!bdepth && !pdepth && (!strcmp(t, ",") || !strcmp(t, ";"))) {
                    if (cand)
                        add_typedef(cand);
                    cand = 0;
                    if (!strcmp(t, ";"))
                        break;
                }
            } else if (T[i].k == TID && !bdepth && !pdepth)
                cand = T[i].s;
        }
    }
    nt = save;
}
static void lex_file(const char *path)
{
    char *src = read_whole(path);
    char *p;
    int bol = 1;
    char *slash;
    if (!src)
        fatal("cannot open", path);
    slash = strrchr(path, '/');
    if (dir_depth < 8) {
        if (slash) {
            memcpy(cur_dir[dir_depth], path, slash - path);
            cur_dir[dir_depth][slash - path] = 0;
        } else
            cur_dir[dir_depth][0] = 0;
    }
    dir_depth++;
    p = src;
    while (*p) {
        char c = *p;
        if (c == '\n') {
            bol = 1;
            p++;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == 26) {
            p++;
            continue;
        }
        if (c == '/' && p[1] == '/') {
            while (*p && *p != '\n')
                p++;
            continue;
        }
        if (c == '/' && p[1] == '*') {
            p += 2;
            while (*p && !(p[0] == '*' && p[1] == '/'))
                p++;
            if (*p)
                p += 2;
            continue;
        }
        if (c == '#' && bol) {
            char *q = p;
            Str line = { 0, 0, 0 };
            while (*q && *q != '\n') {
                if (*q == '\\' && (q[1] == '\n' || (q[1] == '\r' && q[2] == '\n'))) {
                    q += (q[1] == '\n') ? 2 : 3;
                    sc(&line, ' ');
                    continue;
                }
                if (*q == '/' && q[1] == '*') {
                    q += 2;
                    while (*q && !(q[0] == '*' && q[1] == '/'))
                        q++;
                    if (*q)
                        q += 2;
                    sc(&line, ' ');
                    continue;
                }
                if (*q == '/' && q[1] == '/') {
                    while (*q && *q != '\n')
                        q++;
                    break;
                }
                if (*q != '\r')
                    sc(&line, *q);
                q++;
            }
            p = q;
            {
                char *l = sstr(&line);
                char *w = l + 1;
                while (*w == ' ' || *w == '\t')
                    w++;
                if (!strncmp(w, "include", 7)) {
                    char *a = w + 7;
                    while (*a == ' ' || *a == '\t')
                        a++;
                    if (*a == '<') {                 /* system header: keep the #include for sh4cc, but learn its typedef names */
                        char name[300];
                        int n = 0;
                        a++;
                        while (*a && *a != '>' && n < 299)
                            name[n++] = *a++;
                        name[n] = 0;
                        scan_header(name);
                    }
                    if (*a == '"') {
                        char name[300];
                        int n = 0;
                        int found = 0, i;
                        a++;
                        while (*a && *a != '"' && n < 299)
                            name[n++] = *a++;
                        name[n] = 0;
                        if (dir_depth > 0)
                            found = try_include(cur_dir[dir_depth - 1 < 8 ? dir_depth - 1 : 7], name);
                        for (i = 0; !found && i < ninc; i++)
                            found = try_include(include_dirs[i], name);
                        if (!found)
                            found = try_include("", name);
                        if (found)
                            continue;
                    }
                }
                addtok(TPP, l, (int)strlen(l));
            }
            continue;
        }
        bol = 0;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '$') {
            char *q = p;
            while ((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || *q == '_' || *q == '$' || (*q >= '0' && *q <= '9'))
                q++;
            if (!noise_word(p, (int)(q - p)))        /* calling conventions mean nothing on the SH4 */
                addtok(TID, p, (int)(q - p));
            p = q;
            continue;
        }
        if ((c >= '0' && c <= '9') || (c == '.' && p[1] >= '0' && p[1] <= '9')) {
            char *q = p;
            while ((*q >= '0' && *q <= '9') || (*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || *q == '.' || *q == '_' ||
                   ((*q == '+' || *q == '-') && (q[-1] == 'e' || q[-1] == 'E') && !(p[0] == '0' && (p[1] == 'x' || p[1] == 'X'))))
                q++;
            addtok(TNUM, p, (int)(q - p));
            p = q;
            continue;
        }
        if (c == '"' || c == '\'') {
            char *q = p + 1;
            while (*q && *q != c) {
                if (*q == '\\' && q[1])
                    q++;
                q++;
            }
            if (*q)
                q++;
            addtok(c == '"' ? TSTR : TCHR, p, (int)(q - p));
            p = q;
            continue;
        }
        {
            int i, hit = 0;
            for (i = 0; puncts[i]; i++) {
                int l = (int)strlen(puncts[i]);
                if (!strncmp(p, puncts[i], l)) {
                    addtok(TPUN, p, l);
                    p += l;
                    hit = 1;
                    break;
                }
            }
            if (!hit) {
                addtok(TPUN, p, 1);
                p++;
            }
        }
    }
    dir_depth--;
    free(src);
}

/* ---------------------------------------------------------------- model */
#define MAXP 12
#define MAXSLOT 64
typedef struct Ty { char base[48]; int ptr, ref; } Ty;
typedef struct Class Class;
typedef struct Func Func;
typedef struct Field Field;
struct Field {
    char name[48];
    Ty ty;
    char dims[48];
    int is_static;
    Field *next;
};
struct Func {
    char name[48];
    char mangled[110];
    Class *owner;
    Ty ret;
    int nparams;
    Ty pt[MAXP];
    char pn[MAXP][40];
    char *psuf[MAXP];
    char *praw[MAXP]; /* raw text for function-pointer parameters */
    int pdef[MAXP];   /* token index of the default expression, or -1 */
    int variadic;
    int virt, ctor, dtor, stat, pure, has_body, inline_body;
    int body_beg, init_beg, slot;
    int isfree, implicit_int, printed;
};
struct Class {
    char name[48];
    Class *base;
    Field *fields, *lastf;
    Func *methods[96];
    int nm;
    Func *slots[MAXSLOT];
    int nslots;
    int polymorphic;  /* has a vptr (own or inherited) */
    int own_vptr;
    int has_ctor_decl, has_dtor_decl;
    int need_ctor, need_dtor; /* computed (after the class is complete) */
    int complete;
};
static Class *classes[128];
static int ncls;
static Func *funcs[512];
static int nfuncs;
static char *typedefs[1024];
static int ntypedefs;
static char *enums[64];
static int nenums;
static int user_bool;
static int uses_alloc;
static Str pre;  /* the whole output */

static Class *find_class(const char *n)
{
    int i;
    for (i = 0; i < ncls; i++)
        if (!strcmp(classes[i]->name, n))
            return classes[i];
    return 0;
}
static int is_typedef(const char *n)
{
    int i;
    for (i = 0; i < ntypedefs; i++)
        if (!strcmp(typedefs[i], n))
            return 1;
    for (i = 0; i < nenums; i++)
        if (!strcmp(enums[i], n))
            return 1;
    return 0;
}
static void add_typedef(const char *n)
{
    if (!is_typedef(n) && ntypedefs < 1024)
        typedefs[ntypedefs++] = sdup(n);
}
static void fatal(const char *m, const char *a)
{
    fprintf(stderr, "sh4cpp: ");
    if (nt && pos < nt)
        fprintf(stderr, "near '%s': ", T[pos].s);
    fprintf(stderr, "%s%s%s\n", m, a ? " " : "", a ? a : "");
    exit(1);
}

/* token helpers */
static const char *tk(void) { return pos < nt ? T[pos].s : ""; }
static int tkk(void) { return pos < nt ? T[pos].k : TEOF; }
static const char *tkn(int n) { return pos + n < nt ? T[pos + n].s : ""; }
static int tkkn(int n) { return pos + n < nt ? T[pos + n].k : TEOF; }
static int is(const char *s) { return pos < nt && T[pos].k != TSTR && T[pos].k != TCHR && !strcmp(T[pos].s, s); }
static int isn(int n, const char *s) { return pos + n < nt && T[pos + n].k != TSTR && T[pos + n].k != TCHR && !strcmp(T[pos + n].s, s); }
static int accept(const char *s)
{
    if (is(s)) {
        pos++;
        return 1;
    }
    return 0;
}
static void expect(const char *s)
{
    if (!accept(s))
        fatal("expected", s);
}

static const char *builtin_words[] = { "void", "char", "short", "int", "long", "float", "double", "unsigned", "signed", 0 };
static const char *qual_words[] = { "const", "volatile", "register", "far", "near", "huge", "cdecl", "pascal", "_cdecl", "_pascal", "_far", "_near", "__far", "__near", "__cdecl", "__pascal", "auto", 0 };
static int in_list(const char **l, const char *s)
{
    int i;
    for (i = 0; l[i]; i++)
        if (!strcmp(l[i], s))
            return 1;
    return 0;
}
static int is_keyword(const char *s)
{
    static const char *kw[] = { "if", "else", "while", "for", "do", "return", "break", "continue", "switch", "case", "default", "goto", "sizeof", "struct", "union", "enum", "class", "typedef", "static", "extern", "new", "delete", "this", "virtual", "inline", "friend", "public", "private", "protected", "operator", "template", "namespace", "using", "try", "catch", "throw", 0 };
    return in_list(kw, s) || in_list(builtin_words, s) || in_list(qual_words, s);
}

/* ---------------------------------------------------------------- variables / scopes */
typedef struct { char name[48]; Ty ty; int dtor; Class *cls; char dims[48]; } Var;
static Var vars[600];
static int nvars;
static Class *cur_class;
static Func *cur_func;
static Ty cur_ret;
static int cur_ret_void;

static Var *find_var(const char *n)
{
    int i;
    for (i = nvars - 1; i >= 0; i--)
        if (!strcmp(vars[i].name, n))
            return &vars[i];
    return 0;
}
static Var *add_var(const char *n, Ty ty)
{
    Var *v;
    if (nvars >= 600)
        fatal("too many local variables", 0);
    v = &vars[nvars++];
    memset(v, 0, sizeof *v);
    strncpy(v->name, n, 47);
    v->ty = ty;
    return v;
}

/* ---------------------------------------------------------------- types */
static void ty_clear(Ty *t) { memset(t, 0, sizeof *t); }
static void ty_text(const Ty *t, Str *o, int ref_as_ptr)
{
    int i, n = t->ptr + (ref_as_ptr ? t->ref : 0);
    sa(o, t->base);
    if (n)
        sc(o, ' ');
    for (i = 0; i < n; i++)
        sc(o, '*');
}
static int is_builtin_base(const char *b)
{
    return strstr(b, "int") || strstr(b, "char") || strstr(b, "long") || strstr(b, "short") || strstr(b, "float") || strstr(b, "double") || strstr(b, "unsigned") || strstr(b, "signed") || !strcmp(b, "void");
}

/* looks like "[*&const]* ID <declarator end>" starting at token offset n */
static int declarator_follows(int n)
{
    while (isn(n, "*") || isn(n, "&") || isn(n, "const") || isn(n, "far") || isn(n, "near"))
        n++;
    if (tkkn(n) != TID || is_keyword(tkn(n)))
        return 0;
    {
        const char *a = tkn(n + 1);
        return !strcmp(a, "=") || !strcmp(a, ";") || !strcmp(a, ",") || !strcmp(a, "[") || !strcmp(a, "(") || !strcmp(a, ")") || !strcmp(a, "::");
    }
}

/* flags collected while reading a declaration specifier */
static int f_virtual, f_static, f_inline, f_friend, f_extern, f_const;

static int type_starts_here(void)
{
    int k = pos;
    const char *s;
    while (k < nt && T[k].k == TID && (in_list(qual_words, T[k].s) || !strcmp(T[k].s, "static") || !strcmp(T[k].s, "extern") || !strcmp(T[k].s, "inline") || !strcmp(T[k].s, "virtual") || !strcmp(T[k].s, "friend")))
        k++;
    if (k >= nt || T[k].k != TID)
        return 0;
    s = T[k].s;
    if (in_list(builtin_words, s) || !strcmp(s, "struct") || !strcmp(s, "union") || !strcmp(s, "enum") || !strcmp(s, "class"))
        return 1;
    if (find_class(s) || is_typedef(s))
        return 1;
    if (user_bool == 0 && !strcmp(s, "bool"))
        return 1;
    return 0;
}

/* Parse "specifiers type pointer-stars [&]" at pos.  Returns 0 if there is no type here. */
static int parse_type(Ty *t)
{
    int got = 0;
    ty_clear(t);
    f_virtual = f_static = f_inline = f_friend = f_extern = f_const = 0;
    for (;;) {
        if (tkk() != TID)
            break;
        if (!strcmp(tk(), "virtual")) f_virtual = 1;
        else if (!strcmp(tk(), "static")) f_static = 1;
        else if (!strcmp(tk(), "inline")) f_inline = 1;
        else if (!strcmp(tk(), "friend")) f_friend = 1;
        else if (!strcmp(tk(), "extern")) f_extern = 1;
        else if (!strcmp(tk(), "const")) f_const = 1;
        else if (!in_list(qual_words, tk()))
            break;
        pos++;
    }
    if (tkk() != TID)
        return 0;
    if (is("struct") || is("class") || is("union") || is("enum")) {
        int is_enum = is("enum");
        pos++;
        if (tkk() != TID)
            return 0;
        if (find_class(tk()) || (is_enum && is_typedef(tk())))
            strcpy(t->base, tk());
        else {
            strcpy(t->base, is_enum ? "enum " : "struct ");
            strcat(t->base, tk());
        }
        pos++;
        got = 1;
    } else if (in_list(builtin_words, tk())) {
        while (tkk() == TID && (in_list(builtin_words, tk()) || in_list(qual_words, tk()))) {
            if (in_list(builtin_words, tk())) {
                if (t->base[0])
                    strcat(t->base, " ");
                strcat(t->base, tk());
            }
            pos++;
        }
        got = 1;
    } else if (!user_bool && !strcmp(tk(), "bool")) {
        strcpy(t->base, "int");
        pos++;
        got = 1;
    } else if (find_class(tk()) || is_typedef(tk()) || declarator_follows(1)) {
        strcpy(t->base, tk());
        pos++;
        got = 1;
    }
    if (!got)
        return 0;
    for (;;) {
        if (is("const")) { f_const = 1; pos++; }
        else if (tkk() == TID && in_list(qual_words, tk())) pos++;
        else if (is("*")) { t->ptr++; pos++; }
        else if (is("&")) { t->ref = 1; pos++; }
        else break;
    }
    return 1;
}

/* ---------------------------------------------------------------- class helpers */
static Field *find_field_in(Class *c, const char *n, Str *path, Class **where)
{
    Class *k;
    Str pth = { 0, 0, 0 };
    for (k = c; k; k = k->base) {
        Field *f;
        for (f = k->fields; f; f = f->next)
            if (!strcmp(f->name, n)) {
                if (path)
                    sa(path, sstr(&pth));
                if (where)
                    *where = k;
                return f;
            }
        sa(&pth, "__b.");
    }
    return 0;
}
static Func *method_named(Class *c, const char *n, Class **where, int *count)
{
    Class *k;
    for (k = c; k; k = k->base) {
        int i, cnt = 0;
        Func *first = 0;
        for (i = 0; i < k->nm; i++)
            if (!k->methods[i]->ctor && !k->methods[i]->dtor && !strcmp(k->methods[i]->name, n)) {
                if (!first)
                    first = k->methods[i];
                cnt++;
            }
        if (first) {
            if (where)
                *where = k;
            if (count)
                *count = cnt;
            return first;
        }
    }
    return 0;
}
static int class_needs_ctor(Class *c);
static int class_needs_dtor(Class *c);
static int field_class_needs(Class *c, int dtor)
{
    Field *f;
    for (f = c->fields; f; f = f->next) {
        Class *fc = f->ty.ptr || f->ty.ref ? 0 : find_class(f->ty.base);
        if (fc && !f->is_static && (dtor ? class_needs_dtor(fc) : class_needs_ctor(fc)))
            return 1;
    }
    return 0;
}
static int class_needs_ctor(Class *c)
{
    if (c->has_ctor_decl || c->polymorphic)
        return 1;
    if (c->base && class_needs_ctor(c->base))
        return 1;
    return field_class_needs(c, 0);
}
static int class_needs_dtor(Class *c)
{
    if (c->has_dtor_decl)
        return 1;
    if (c->base && class_needs_dtor(c->base))
        return 1;
    return field_class_needs(c, 1);
}
static Func *find_ctor(Class *c, int idx) /* idx-th constructor */
{
    int i, n = 0;
    for (i = 0; i < c->nm; i++)
        if (c->methods[i]->ctor) {
            if (n == idx)
                return c->methods[i];
            n++;
        }
    return 0;
}

/* mangling for overloaded methods */
static void sig_text(Func *f, Str *o)
{
    int i;
    for (i = 0; i < f->nparams; i++) {
        const char *b = f->pt[i].base;
        char c = 'x';
        int k;
        if (f->pt[i].ptr)
            sa(o, "P");
        if (f->pt[i].ref)
            sa(o, "R");
        if (!strcmp(b, "char")) c = 'c';
        else if (!strcmp(b, "unsigned char")) c = 'b';
        else if (!strcmp(b, "short") || !strcmp(b, "unsigned short")) c = 's';
        else if (!strcmp(b, "int")) c = 'i';
        else if (!strcmp(b, "unsigned") || !strcmp(b, "unsigned int")) c = 'u';
        else if (!strcmp(b, "long") || !strcmp(b, "unsigned long")) c = 'l';
        else if (!strcmp(b, "float")) c = 'f';
        else if (!strcmp(b, "double")) c = 'd';
        else if (!strcmp(b, "void")) c = 'v';
        else {
            for (k = 0; b[k]; k++)
                if (b[k] != ' ')
                    sc(o, b[k]);
            sc(o, '_');
            continue;
        }
        sc(o, c);
    }
}
static void assign_names(Class *c)
{
    int i, j;
    for (i = 0; i < c->nm; i++) {
        Func *f = c->methods[i];
        int same = 0;
        Str m = { 0, 0, 0 };
        for (j = 0; j < c->nm; j++)
            if (c->methods[j]->ctor == f->ctor && c->methods[j]->dtor == f->dtor && !strcmp(c->methods[j]->name, f->name))
                same++;
        sa(&m, c->name);
        sa(&m, "__");
        sa(&m, f->ctor ? "ctor" : f->dtor ? "dtor" : f->name);
        if (same > 1) {
            sa(&m, "__");
            sig_text(f, &m);
        }
        strncpy(f->mangled, sstr(&m), 109);
    }
}

/* ---------------------------------------------------------------- expression translation */
typedef struct {
    Str s;
    Ty ty;
    int dyn;   /* object is reached through a pointer or reference (virtual calls dispatch) */
    int isptr; /* text denotes a pointer to the object, not the object */
    int isfloat;
    int any;
} Ex;
#define FL_COMMA 1
#define FL_NOSHIFT 2
#define FL_COLON 4

static Ex expr_until(int flags);
static void stmt(void);
static void emit_function_body(Func *f, int body_pos);

static void ex_init(Ex *e) { memset(e, 0, sizeof *e); }
static int balanced_ref(const char *s, char *name) /* "(*ident)" */
{
    int n = (int)strlen(s), i;
    if (n < 4 || s[0] != '(' || s[1] != '*' || s[n - 1] != ')')
        return 0;
    for (i = 2; i < n - 1; i++)
        if (!((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= 'A' && s[i] <= 'Z') || s[i] == '_' || (s[i] >= '0' && s[i] <= '9')))
            return 0;
    memcpy(name, s + 2, n - 3);
    name[n - 3] = 0;
    return 1;
}
/* pointer expression for an object expression */
static void addr_of(Ex *e, Str *o)
{
    char nm[64];
    if (e->isptr) {
        sa(o, sstr(&e->s));
        return;
    }
    if (balanced_ref(sstr(&e->s), nm)) {
        sa(o, nm);
        return;
    }
    sa(o, "&(");
    sa(o, sstr(&e->s));
    sa(o, ")");
}

static int arith_base(const Ty *t) { return !t->ptr && is_builtin_base(t->base) && strcmp(t->base, "void"); }
static int score_arg(const Ty *p, const Ty *a)
{
    if (!a->base[0])
        return 1;
    if (p->ptr != a->ptr + (a->base[0] && 0))
        return (p->ptr && a->ptr) ? 1 : 0;
    if (!strcmp(p->base, a->base))
        return 3;
    if (arith_base(p) && arith_base(a))
        return 2;
    if (p->ptr && a->ptr)
        return !strcmp(p->base, "void") || !strcmp(a->base, "void") ? 2 : 1;
    if (find_class(p->base) && find_class(a->base))
        return 1;
    return 0;
}
static int required_params(Func *f)
{
    int n = 0, i;
    for (i = 0; i < f->nparams; i++)
        if (f->pdef[i] < 0)
            n = i + 1;
    return n;
}
static Func *pick_overload(Class *where, Func *first, const char *name, int ctor, Ex *args, int nargs, int idx_of_ctor_only)
{
    Func *best = 0;
    int bestscore = -1, i;
    Func **list;
    int n;
    (void)first;
    (void)idx_of_ctor_only;
    list = where->methods;
    n = where->nm;
    for (i = 0; i < n; i++) {
        Func *f = list[i];
        int j, score = 0, ok = 1;
        if (f->ctor != ctor || f->dtor)
            continue;
        if (!ctor && strcmp(f->name, name))
            continue;
        if (nargs < required_params(f) || (nargs > f->nparams && !f->variadic))
            continue;
        for (j = 0; j < nargs && j < f->nparams; j++) {
            int s = score_arg(&f->pt[j], &args[j].ty);
            if (!s)
                ok = 0;
            score += s;
        }
        if (ok && score > bestscore) {
            best = f;
            bestscore = score;
        }
    }
    return best;
}

/* translate one default-argument expression */
static void default_text(Func *f, int i, Str *o)
{
    int save = pos;
    Ex e;
    pos = f->pdef[i];
    e = expr_until(FL_COMMA);
    sa(o, sstr(&e.s));
    pos = save;
}

/* parse "( args )" - pos is on '(' ; fills args */
static int parse_args(Ex *args, int max)
{
    int n = 0;
    expect("(");
    if (!is(")")) {
        for (;;) {
            if (n >= max)
                fatal("too many arguments", 0);
            args[n] = expr_until(FL_COMMA);
            n++;
            if (!accept(","))
                break;
        }
    }
    expect(")");
    return n;
}

/* compose the argument list text for function f given parsed args; handles refs, defaults */
static void compose_args(Func *f, Ex *args, int nargs, Str *o, int need_comma)
{
    int i, total = nargs;
    if (!f) {
        for (i = 0; i < nargs; i++) {
            if (need_comma || i)
                sa(o, ", ");
            sa(o, sstr(&args[i].s));
        }
        return;
    }
    if (total < f->nparams)
        total = f->nparams;
    for (i = 0; i < total; i++) {
        if (need_comma || i)
            sa(o, ", ");
        if (i < nargs) {
            if (i < f->nparams && f->pt[i].ref)
                addr_of(&args[i], o);
            else
                sa(o, sstr(&args[i].s));
        } else if (i < f->nparams && f->pdef[i] >= 0)
            default_text(f, i, o);
    }
    for (i = nargs; i > f->nparams; i--)
        ; /* variadic extras were already copied above */
}

/* the text of a method call; obj is the object expression (or null for implicit this) */
static Ex make_method_call(Func *f, Ex *obj, Class *objclass, Ex *args, int nargs, int force_static)
{
    Ex r;
    Str ptr = { 0, 0, 0 };
    Str o = { 0, 0, 0 };
    ex_init(&r);
    if (f->stat) {
        sa(&o, f->mangled);
        sa(&o, "(");
        compose_args(f, args, nargs, &o, 0);
        sa(&o, ")");
    } else {
        if (obj)
            addr_of(obj, &ptr);
        else
            sa(&ptr, "this");
        if (f->virt && !force_static && (!obj || obj->dyn || obj->isptr)) {
            /* ((ret (*)(Owner *, params))(PTR)->path__vptr[slot])((Owner *)(PTR), args) */
            Str path = { 0, 0, 0 };
            Str fty = { 0, 0, 0 };
            int i;
            Class *root = objclass;
            Field *vf = find_field_in(objclass, "__vptr", &path, 0);
            (void)root;
            if (!vf)
                fatal("internal: no vptr in class", objclass->name);
            ty_text(&f->ret, &fty, 0);
            if (f->ret.ref)
                sa(&fty, " *");
            sa(&o, "((");
            sa(&o, sstr(&fty));
            sa(&o, " (*)(");
            sa(&o, f->owner->name);
            sa(&o, " *");
            for (i = 0; i < f->nparams; i++) {
                sa(&o, ", ");
                if (f->praw[i])
                    sa(&o, "void *");
                else
                    ty_text(&f->pt[i], &o, 1);
            }
            sa(&o, "))((");
            sa(&o, objclass->name);
            sa(&o, " *)(");
            sa(&o, sstr(&ptr));
            sa(&o, "))->");
            sa(&o, sstr(&path));
            sa(&o, "__vptr[");
            {
                char b[16];
                sprintf(b, "%d", f->slot);
                sa(&o, b);
            }
            sa(&o, "])((");
            sa(&o, f->owner->name);
            sa(&o, " *)(");
            sa(&o, sstr(&ptr));
            sa(&o, ")");
            compose_args(f, args, nargs, &o, 1);
            sa(&o, ")");
        } else {
            sa(&o, f->mangled);
            sa(&o, "((");
            sa(&o, f->owner->name);
            sa(&o, " *)(");
            sa(&o, sstr(&ptr));
            sa(&o, ")");
            compose_args(f, args, nargs, &o, 1);
            sa(&o, ")");
        }
    }
    if (f->ret.ref) {
        Str w = { 0, 0, 0 };
        sa(&w, "(*");
        sa(&w, sstr(&o));
        sa(&w, ")");
        o = w;
    }
    r.s = o;
    r.ty = f->ret;
    r.ty.ref = 0;
    r.dyn = f->ret.ref ? 1 : 0;
    r.isptr = 0;
    if (!strcmp(f->ret.base, "double") || !strcmp(f->ret.base, "float"))
        r.isfloat = 1;
    r.any = 1;
    return r;
}

static Func *find_free(const char *n)
{
    int i;
    for (i = 0; i < nfuncs; i++)
        if (!strcmp(funcs[i]->name, n))
            return funcs[i];
    return 0;
}

static void emit_dtor_calls(int down_to); /* forward */

/* cout / cin lowering */
static const char *out_kind(const Ex *e)
{
    const Ty *t = &e->ty;
    if (t->ptr == 1 && (!strcmp(t->base, "char") || !strcmp(t->base, "unsigned char")))
        return "str";
    if (t->ptr)
        return "ptr";
    if (e->isfloat || !strcmp(t->base, "double") || !strcmp(t->base, "float"))
        return "dbl";
    if (!strcmp(t->base, "char"))
        return "chr";
    if (!strcmp(t->base, "long"))
        return "lng";
    if (!strcmp(t->base, "unsigned long"))
        return "ulng";
    if (!strcmp(t->base, "unsigned") || !strcmp(t->base, "unsigned int") || !strcmp(t->base, "unsigned short"))
        return "uns";
    return "int";
}

static Ex stream_chain(int is_cin)
{
    Ex r;
    int first = 1;
    ex_init(&r);
    sa(&r.s, "(");
    while (accept(is_cin ? ">>" : "<<")) {
        Ex a = expr_until(FL_NOSHIFT | (is_cin ? 0 : 0));
        const char *k;
        if (!first)
            sa(&r.s, ", ");
        first = 0;
        if (!strcmp(sstr(&a.s), "endl")) {
            sa(&r.s, "__cout_str(\"\\n\")");
            continue;
        }
        if (!strcmp(sstr(&a.s), "flush")) {
            sa(&r.s, "__cout_flush()");
            continue;
        }
        k = out_kind(&a);
        if (is_cin) {
            sa(&r.s, "__cin_");
            sa(&r.s, !strcmp(k, "str") ? "str" : k);
            sa(&r.s, "(");
            if (!strcmp(k, "str"))
                sa(&r.s, sstr(&a.s));
            else
                addr_of(&a, &r.s);
            sa(&r.s, ")");
        } else {
            sa(&r.s, "__cout_");
            sa(&r.s, k);
            sa(&r.s, "(");
            sa(&r.s, sstr(&a.s));
            sa(&r.s, ")");
        }
    }
    sa(&r.s, ")");
    r.any = 1;

    return r;
}

static int is_cast_ahead(void) /* pos is just after '(' */
{
    int k = pos;
    if (tkkn(0) != TID)
        return 0;
    if (!(in_list(builtin_words, tk()) || in_list(qual_words, tk()) || !strcmp(tk(), "struct") || !strcmp(tk(), "enum") || !strcmp(tk(), "union") || find_class(tk()) || is_typedef(tk()) || (!user_bool && !strcmp(tk(), "bool"))))
        return 0;
    if (find_var(tk()) && !in_list(builtin_words, tk()))
        return 0;
    while (k < nt && (T[k].k == TID || !strcmp(T[k].s, "*") || !strcmp(T[k].s, "&")))
        k++;
    return k < nt && !strcmp(T[k].s, ")");
}

/* resolve a member name used as a bare identifier inside a method; returns 1 if handled */
static int implicit_member(Ex *r, const char *name)
{
    Str path = { 0, 0, 0 };
    Class *where;
    Field *f;
    if (!cur_class)
        return 0;
    f = find_field_in(cur_class, name, &path, &where);
    if (!f)
        return 0;
    ex_init(r);
    if (f->is_static) {
        sa(&r->s, where->name);
        sa(&r->s, "__");
        sa(&r->s, f->name);
    } else {
        sa(&r->s, "this->");
        sa(&r->s, sstr(&path));
        sa(&r->s, f->name);
    }
    r->ty = f->ty;
    if (f->ty.ref) {
        Str w = { 0, 0, 0 };
        sa(&w, "(*");
        sa(&w, sstr(&r->s));
        sa(&w, ")");
        r->s = w;
        r->ty.ref = 0;
        r->dyn = 1;
    }
    r->dyn = r->dyn || f->ty.ptr;
    r->any = 1;
    if (!strcmp(f->ty.base, "double") || !strcmp(f->ty.base, "float"))
        r->isfloat = !f->ty.ptr;
    return 1;
}

static Ex new_expr(void)
{
    Ex r;
    Ty t;
    Class *c;
    ex_init(&r);
    uses_alloc = 1;
    pos++; /* new */
    if (!parse_type(&t))
        fatal("type expected after new", 0);
    c = t.ptr ? 0 : find_class(t.base);
    r.ty = t;
    r.ty.ptr++;
    r.dyn = 1;
    r.isptr = 0;
    r.any = 1;
    if (is("[")) {
        Ex n;
        pos++;
        n = expr_until(0);
        expect("]");
        if (c && class_needs_ctor(c)) {
            sa(&r.s, c->name);
            sa(&r.s, "__newarr(");
            sa(&r.s, sstr(&n.s));
            sa(&r.s, ")");
        } else {
            Str tt = { 0, 0, 0 };
            ty_text(&t, &tt, 0);
            sa(&r.s, "(");
            sa(&r.s, sstr(&tt));
            sa(&r.s, " *)malloc(sizeof(");
            sa(&r.s, sstr(&tt));
            sa(&r.s, ") * (");
            sa(&r.s, sstr(&n.s));
            sa(&r.s, "))");
        }
        return r;
    }
    {
        Ex args[MAXP];
        int n = 0;
        if (is("("))
            n = parse_args(args, MAXP);
        if (c && class_needs_ctor(c)) {
            Func *ctor = pick_overload(c, 0, c->name, 1, args, n, 0);
            int idx = 0, i;
            Str o = { 0, 0, 0 };
            if (ctor) {
                for (i = 0; i < c->nm; i++) {
                    if (c->methods[i]->ctor) {
                        if (c->methods[i] == ctor)
                            break;
                        idx++;
                    }
                }
                sa(&o, c->name);
                {
                    char b[24];
                    sprintf(b, "__new%d(", idx);
                    sa(&o, b);
                }
                compose_args(ctor, args, n, &o, 0);
                sa(&o, ")");
            } else {
                sa(&o, c->name);
                sa(&o, "__new_default()");
            }
            r.s = o;
        } else {
            Str tt = { 0, 0, 0 };
            ty_text(&t, &tt, 0);
            sa(&r.s, "(");
            sa(&r.s, sstr(&tt));
            sa(&r.s, " *)malloc(sizeof(");
            sa(&r.s, sstr(&tt));
            sa(&r.s, "))");
        }
    }
    return r;
}

static Ex delete_expr(void)
{
    Ex r, a;
    int arr = 0;
    Class *c;
    ex_init(&r);
    uses_alloc = 1;
    pos++; /* delete */
    if (is("[")) {
        pos++;
        expect("]");
        arr = 1;
    }
    a = expr_until(FL_COMMA);
    c = a.ty.ptr == 1 ? find_class(a.ty.base) : 0;
    if (c && !arr && (class_needs_dtor(c) || c->polymorphic)) {
        sa(&r.s, c->name);
        sa(&r.s, "__del(");
        sa(&r.s, sstr(&a.s));
        sa(&r.s, ")");
    } else {
        sa(&r.s, "free(");
        sa(&r.s, sstr(&a.s));
        sa(&r.s, ")");
    }
    r.any = 1;
    return r;
}

/* postfix chain after an operand */
static void postfix(Ex *cur)
{
    for (;;) {
        if (is(".") || is("->")) {
            int arrow = is("->");
            Class *c = find_class(cur->ty.base);
            char name[64];
            pos++;
            if (tkk() != TID)
                fatal("member name expected", 0);
            strncpy(name, tk(), 63);
            name[63] = 0;
            pos++;
            if (c && !cur->ty.ptr == !arrow ? 0 : 0) { /* placeholder to keep types tidy */ }
            if (c && ((arrow && cur->ty.ptr <= 1) || (!arrow && cur->ty.ptr == 0))) {
                if (is("(")) {
                    Class *where;
                    int cnt;
                    Func *first = method_named(c, name, &where, &cnt);
                    Ex args[MAXP];
                    int n = parse_args(args, MAXP);
                    if (!first)
                        fatal("no such member function", name);
                    {
                        Func *f = cnt > 1 ? pick_overload(where, first, name, 0, args, n, 0) : first;
                        Ex r;
                        if (!f)
                            fatal("no matching overload for", name);
                        cur->isptr = arrow ? 1 : cur->isptr;
                        if (arrow)
                            cur->dyn = 1;
                        r = make_method_call(f, cur, c, args, n, 0);
                        *cur = r;
                    }
                    continue;
                } else {
                    Str path = { 0, 0, 0 };
                    Class *where;
                    Field *f = find_field_in(c, name, &path, &where);
                    Str t = { 0, 0, 0 };
                    if (!f)
                        fatal("no such member", name);
                    if (f->is_static) {
                        sa(&t, where->name);
                        sa(&t, "__");
                        sa(&t, f->name);
                    } else {
                        sa(&t, sstr(&cur->s));
                        sa(&t, arrow ? "->" : ".");
                        sa(&t, sstr(&path));
                        sa(&t, f->name);
                    }
                    cur->s = t;
                    cur->ty = f->ty;
                    cur->isptr = 0;
                    cur->dyn = f->ty.ptr || f->ty.ref;
                    cur->isfloat = !f->ty.ptr && (!strcmp(f->ty.base, "double") || !strcmp(f->ty.base, "float"));
                    if (f->ty.ref) {
                        Str w = { 0, 0, 0 };
                        sa(&w, "(*");
                        sa(&w, sstr(&cur->s));
                        sa(&w, ")");
                        cur->s = w;
                        cur->ty.ref = 0;
                    }
                    continue;
                }
            }
            /* unknown / C struct: copy */
            sa(&cur->s, arrow ? "->" : ".");
            sa(&cur->s, name);
            ty_clear(&cur->ty);
            cur->isptr = 0;
            continue;
        }
        if (is("(")) {
            Ex args[MAXP];
            int n = parse_args(args, MAXP), i;
            Str t = { 0, 0, 0 };
            sa(&t, sstr(&cur->s));
            sa(&t, "(");
            for (i = 0; i < n; i++) {
                if (i)
                    sa(&t, ", ");
                sa(&t, sstr(&args[i].s));
            }
            sa(&t, ")");
            cur->s = t;
            continue;
        }
        if (is("[")) {
            Ex idx;
            pos++;
            idx = expr_until(0);
            expect("]");
            sa(&cur->s, "[");
            sa(&cur->s, sstr(&idx.s));
            sa(&cur->s, "]");
            if (cur->ty.ptr)
                cur->ty.ptr--;
            cur->dyn = 1;
            continue;
        }
        if (is("++") || is("--")) {
            sa(&cur->s, tk());
            pos++;
            continue;
        }
        break;
    }
}

static void note_type(Ex *e, const Ty *t, int isfloat)
{
    if (!e->any) {
        e->ty = *t;
        e->isfloat = isfloat;
        e->any = 1;
    } else if (isfloat)
        e->isfloat = 1;
}

/* operand starting at an identifier */
static int identifier_operand(Ex *op)
{
    const char *name = tk();
    Var *v;
    ex_init(op);
    if (!strcmp(name, "this") && cur_class) {
        pos++;
        sa(&op->s, "this");
        strcpy(op->ty.base, cur_class->name);
        op->ty.ptr = 1;
        op->isptr = 0;
        op->dyn = 1;
        op->any = 1;
        return 1;
    }
    if (!user_bool && (!strcmp(name, "true") || !strcmp(name, "false"))) {
        pos++;
        sa(&op->s, name[0] == 't' ? "1" : "0");
        strcpy(op->ty.base, "int");
        op->any = 1;
        return 1;
    }
    /* qualified: A::b  or ::b */
    if (isn(1, "::")) {
        Class *c = find_class(name);
        if (c && tkkn(2) == TID) {
            char member[64];
            Class *where;
            int cnt;
            Func *first;
            strncpy(member, tkn(2), 63);
            member[63] = 0;
            pos += 3;
            first = method_named(c, member, &where, &cnt);
            if (first && is("(")) {
                Ex args[MAXP];
                int n = parse_args(args, MAXP);
                Func *f = cnt > 1 ? pick_overload(where, first, member, 0, args, n, 0) : first;
                if (!f)
                    fatal("no matching overload for", member);
                if (f->stat)
                    *op = make_method_call(f, 0, c, args, n, 1);
                else
                    *op = make_method_call(f, 0, cur_class ? cur_class : c, args, n, 1);
                return 1;
            } else {
                Str path = { 0, 0, 0 };
                Field *fd = find_field_in(c, member, &path, &where);
                if (fd && fd->is_static) {
                    sa(&op->s, where->name);
                    sa(&op->s, "__");
                    sa(&op->s, fd->name);
                    op->ty = fd->ty;
                    op->any = 1;
                    return 1;
                }
                sa(&op->s, c->name);
                sa(&op->s, "__");
                sa(&op->s, member);
                op->any = 1;
                return 1;
            }
        }
    }
    v = find_var(name);
    if (v) {
        pos++;
        if (v->ty.ref) {
            sa(&op->s, "(*");
            sa(&op->s, name);
            sa(&op->s, ")");
            op->dyn = 1;
        } else {
            sa(&op->s, name);
            op->dyn = v->ty.ptr != 0;
        }
        op->ty = v->ty;
        op->ty.ref = 0;
        if (v->dims[0])
            op->ty.ptr++; /* arrays decay */
        op->isfloat = !v->ty.ptr && (!strcmp(v->ty.base, "double") || !strcmp(v->ty.base, "float"));
        op->any = 1;
        return 1;
    }
    if (isn(1, "(")) {
        /* implicit this->method(...) */
        if (cur_class) {
            Class *where;
            int cnt;
            Func *first = method_named(cur_class, name, &where, &cnt);
            if (first) {
                Ex args[MAXP];
                Func *f;
                int n;
                pos++;
                n = parse_args(args, MAXP);
                f = cnt > 1 ? pick_overload(where, first, name, 0, args, n, 0) : first;
                if (!f)
                    fatal("no matching overload for", name);
                *op = make_method_call(f, 0, cur_class, args, n, 0);
                return 1;
            }
        }
        {
            Func *f = find_free(name);
            if (f) {
                Ex args[MAXP];
                int n;
                Str t = { 0, 0, 0 };
                pos++;
                n = parse_args(args, MAXP);
                sa(&t, name);
                sa(&t, "(");
                compose_args(f, args, n, &t, 0);
                sa(&t, ")");
                if (f->ret.ref) {
                    Str w = { 0, 0, 0 };
                    sa(&w, "(*");
                    sa(&w, sstr(&t));
                    sa(&w, ")");
                    t = w;
                }
                op->s = t;
                op->ty = f->ret;
                op->ty.ref = 0;
                op->dyn = f->ret.ref;
                op->isfloat = !f->ret.ptr && (!strcmp(f->ret.base, "double") || !strcmp(f->ret.base, "float"));
                op->any = 1;
                return 1;
            }
        }
    }
    {
        Ex m;
        if (implicit_member(&m, name)) {
            pos++;
            *op = m;
            return 1;
        }
    }
    /* unknown identifier: copy */
    pos++;
    sa(&op->s, name);
    op->any = 1;
    strcpy(op->ty.base, "int");
    return 1;
}

static void merge_operand(Ex *e, Ex *op, int *first)
{
    Ty t = op->ty;
    if (*first) {
        e->ty = t;
        e->isfloat = op->isfloat;
        e->dyn = op->dyn;
        e->isptr = op->isptr;
        e->any = 1;
        *first = 0;
    } else if (op->isfloat)
        e->isfloat = 1;
}

static Ex expr_until(int flags)
{
    Ex e;
    int expect_operand = 1, first = 1, qdepth = 0;
    int prefix_deref = 0, prefix_addr = 0, prefix_first = 0;
    ex_init(&e);
    for (;;) {
        const char *t = tk();
        int k = tkk();
        if (k == TEOF)
            break;
        if (k == TPUN) {
            if (!strcmp(t, ")") || !strcmp(t, "]") || !strcmp(t, "}") || !strcmp(t, ";"))
                break;
            if (!strcmp(t, ",") && (flags & FL_COMMA))
                break;
            if (!strcmp(t, "<<") && (flags & FL_NOSHIFT))
                break;
            if (!strcmp(t, ">>") && (flags & FL_NOSHIFT))
                break;
            if (!strcmp(t, ":")) {
                if (qdepth > 0)
                    qdepth--;
                else if (flags & FL_COLON)
                    break;
            }
            if (!strcmp(t, "?"))
                qdepth++;
        }
        if (k == TPUN && !strcmp(t, "(")) {
            pos++;
            if (expect_operand && is_cast_ahead()) {
                Ty ct;
                Str tt = { 0, 0, 0 };
                parse_type(&ct);
                ty_text(&ct, &tt, 1);
                sa(&e.s, "(");
                sa(&e.s, sstr(&tt));
                sa(&e.s, ")");
                expect(")");
                if (first) {
                    e.ty = ct;
                    e.any = 1;
                    first = 0;
                    e.isfloat = !ct.ptr && (!strcmp(ct.base, "double") || !strcmp(ct.base, "float"));
                }
                continue;
            }
            {
                Ex in = expr_until(0), op;
                ex_init(&op);
                sa(&op.s, "(");
                sa(&op.s, sstr(&in.s));
                sa(&op.s, ")");
                op.ty = in.ty;
                op.dyn = in.dyn;
                op.isptr = 0;
                op.isfloat = in.isfloat;
                op.any = in.any;
                expect(")");
                postfix(&op);
                sa(&e.s, sstr(&op.s));
                merge_operand(&e, &op, &first);
            }
            expect_operand = 0;
            continue;
        }
        if (k == TNUM || k == TCHR || k == TSTR) {
            Ex op;
            ex_init(&op);
            sa(&op.s, t);
            op.any = 1;
            if (k == TSTR) {
                strcpy(op.ty.base, "char");
                op.ty.ptr = 1;
                pos++;
                while (tkk() == TSTR) { /* adjacent literals */
                    sa(&op.s, " ");
                    sa(&op.s, tk());
                    pos++;
                }
            } else {
                int isf = 0;
                if (k == TCHR)
                    strcpy(op.ty.base, "char");
                else {
                    const char *c;
                    strcpy(op.ty.base, "int");
                    if (!(t[0] == '0' && (t[1] == 'x' || t[1] == 'X')))
                        for (c = t; *c; c++)
                            if (*c == '.' || *c == 'e' || *c == 'E')
                                isf = 1;
                    if (isf)
                        strcpy(op.ty.base, "double");
                    op.isfloat = isf;
                }
                pos++;
            }
            sa(&e.s, sstr(&op.s));
            merge_operand(&e, &op, &first);
            expect_operand = 0;
            continue;
        }
        if (k == TID) {
            Ex op;
            if (!strcmp(t, "new") && expect_operand) {
                op = new_expr();
                postfix(&op);
                sa(&e.s, sstr(&op.s));
                merge_operand(&e, &op, &first);
                expect_operand = 0;
                continue;
            }
            if (!strcmp(t, "delete") && expect_operand) {
                op = delete_expr();
                sa(&e.s, sstr(&op.s));
                merge_operand(&e, &op, &first);
                expect_operand = 0;
                continue;
            }
            if (!strcmp(t, "sizeof")) {
                sa(&e.s, "sizeof");
                pos++;
                if (is("(")) {
                    int depth = 0;
                    do {
                        if (is("(")) depth++;
                        if (is(")")) depth--;
                        sa(&e.s, tk());
                        pos++;
                    } while (depth > 0 && tkk() != TEOF);
                    if (first) {
                        strcpy(e.ty.base, "unsigned");
                        e.any = 1;
                        first = 0;
                    }
                    expect_operand = 0;
                }
                continue;
            }
            if (!strcmp(t, "operator") || !strcmp(t, "template") || !strcmp(t, "throw") || !strcmp(t, "try") || !strcmp(t, "catch"))
                fatal("not supported by sh4cpp:", t);
            if ((!strcmp(t, "cout") || !strcmp(t, "cerr") || !strcmp(t, "clog")) && isn(1, "<<") && !find_var(t)) {
                pos++;
                op = stream_chain(0);
                sa(&e.s, sstr(&op.s));
                strcpy(e.ty.base, "int");
                e.any = 1;
                first = 0;
                expect_operand = 0;
                continue;
            }
            if (!strcmp(t, "cin") && isn(1, ">>") && !find_var(t)) {
                pos++;
                op = stream_chain(1);
                sa(&e.s, sstr(&op.s));
                strcpy(e.ty.base, "int");
                e.any = 1;
                first = 0;
                expect_operand = 0;
                continue;
            }
            if (!expect_operand && !strcmp(t, "endl")) {
                sa(&e.s, "endl");
                pos++;
                continue;
            }
            if (!identifier_operand(&op))
                fatal("bad expression", 0);
            postfix(&op);
            if (prefix_deref && op.ty.ptr)
                op.ty.ptr--;
            if (prefix_addr)
                op.ty.ptr++;
            prefix_deref = prefix_addr = 0;
            sa(&e.s, sstr(&op.s));
            merge_operand(&e, &op, &first);
            (void)prefix_first;
            expect_operand = 0;
            continue;
        }
        /* operators */
        if (k == TPUN && expect_operand) {
            if (!strcmp(t, "*"))
                prefix_deref = 1;
            else if (!strcmp(t, "&"))
                prefix_addr = 1;
        }
        if (k == TPUN && (!strcmp(t, "++") || !strcmp(t, "--") || !strcmp(t, "!") || !strcmp(t, "~"))) {
            sa(&e.s, t);
            pos++;
            continue;
        }
        if (k == TPUN && !strcmp(t, "{")) { /* aggregate initialiser: copy */
            int depth = 0;
            do {
                if (is("{")) depth++;
                if (is("}")) depth--;
                if (tkk() == TID) {
                    sa(&e.s, tk());
                } else
                    sa(&e.s, tk());
                sa(&e.s, " ");
                pos++;
            } while (depth > 0 && tkk() != TEOF);
            expect_operand = 0;
            continue;
        }
        sa(&e.s, t);
        sa(&e.s, " ");
        pos++;
        if (k == TPUN && !strcmp(t, "[")) { /* only after cast-like contexts; keep it simple */
            Ex in = expr_until(0);
            sa(&e.s, sstr(&in.s));
            expect("]");
            sa(&e.s, "]");
            expect_operand = 0;
            continue;
        }
        if (!strcmp(t, "?") || !strcmp(t, ":") || (k == TPUN && strcmp(t, ".") && strcmp(t, "->")))
            expect_operand = 1;
        if (k == TPUN && (!strcmp(t, "*") || !strcmp(t, "&")) && expect_operand) {
            /* prefix: ty adjust handled at operand */
        }
    }
    return e;
}

/* ---------------------------------------------------------------- code generation */
static void out(const char *s) { sa(&pre, s); }
static void outc(int c) { sc(&pre, c); }
static int scope_marks[64];
static int nscope;
static int func_scope_base;

static void dtor_call_text(Var *v, Str *o)
{
    if (v->dims[0]) {
        sa(o, "{ int __i; for (__i = (");
        sa(o, v->dims);
        sa(o, ") - 1; __i >= 0; __i--) ");
        sa(o, v->cls->name);
        sa(o, "__dtor(&");
        sa(o, v->name);
        sa(o, "[__i]); }\n");
    } else {
        sa(o, v->cls->name);
        sa(o, "__dtor(&");
        sa(o, v->name);
        sa(o, ");\n");
    }
}
static void emit_dtor_calls(int down_to)
{
    int i;
    for (i = nvars - 1; i >= down_to; i--)
        if (vars[i].dtor) {
            Str o = { 0, 0, 0 };
            dtor_call_text(&vars[i], &o);
            out(sstr(&o));
        }
}

/* one declarator list of a local declaration; pos is on the first declarator */
static void local_declaration(Ty *base, int in_for)
{
    for (;;) {
        Ty t = *base;
        char name[48];
        char dims[48] = "";
        Class *c;
        Var *v;
        Str decl = { 0, 0, 0 };
        while (is("*")) { t.ptr++; pos++; }
        if (accept("&"))
            t.ref = 1;
        if (tkk() != TID)
            fatal("declarator expected", 0);
        strncpy(name, tk(), 47);
        name[47] = 0;
        pos++;
        c = (t.ptr || t.ref) ? 0 : find_class(t.base);
        sa(&decl, "");
        ty_text(&t, &decl, 1);
        if (decl.n && decl.p[decl.n - 1] != '*')
            sa(&decl, " ");
        sa(&decl, name);
        while (is("[")) {
            int depth = 0;
            Str d = { 0, 0, 0 };
            do {
                if (is("[")) depth++;
                if (is("]")) depth--;
                if (depth > 0 && !is("[") && !(depth == 1 && 0))
                    sa(&d, tk());
                pos++;
            } while (depth > 0 && tkk() != TEOF);
            sa(&decl, "[");
            sa(&decl, sstr(&d));
            sa(&decl, "]");
            if (!dims[0] && d.n < 47)
                strcpy(dims, sstr(&d));
        }
        v = add_var(name, t);
        strncpy(v->dims, dims, 47);
        if (c && class_needs_ctor(c)) {
            Ex args[MAXP];
            int n = 0;
            Func *ctor = 0;
            if (is("("))
                n = parse_args(args, MAXP);
            else if (accept("=")) {
                /* T x = expr;  copy initialisation from a value */
                Ex in = expr_until(FL_COMMA);
                out(sstr(&decl));
                out(" = ");
                out(sstr(&in.s));
                out(";\n");
                v->cls = c;
                if (class_needs_dtor(c))
                    v->dtor = 1;
                goto next;
            }
            out(sstr(&decl));
            out(";\n");
            if (dims[0]) {
                ctor = find_ctor(c, 0) ? pick_overload(c, 0, c->name, 1, args, 0, 0) : 0;
                out("{ int __i; for (__i = 0; __i < (");
                out(dims);
                out("); __i++) ");
                out(c->name);
                out("__ctor(&");
                out(name);
                out("[__i]);");
                out(" }\n");
            } else {
                Str o = { 0, 0, 0 };
                ctor = pick_overload(c, 0, c->name, 1, args, n, 0);
                if (!ctor && c->has_ctor_decl)
                    fatal("no matching constructor for", c->name);
                sa(&o, c->name);
                sa(&o, "__ctor");
                if (ctor) {
                    { Str tmp0 = { 0, 0, 0 }; sa(&o, sstr(&tmp0)); }
                    o.n = 0;
                    o.p[0] = 0;
                    sa(&o, ctor->mangled);
                }
                else {
                    o.n = 0;
                    o.p[0] = 0;
                    sa(&o, c->name);
                    sa(&o, "__ctor");
                }
                sa(&o, "(&");
                sa(&o, name);
                if (ctor)
                    compose_args(ctor, args, n, &o, 1);
                sa(&o, ");\n");
                out(sstr(&o));
            }
            v->cls = c;
            if (class_needs_dtor(c))
                v->dtor = 1;
            if (in_for)
                fatal("objects with constructors cannot be declared in for(...)", 0);
        } else if (accept("=")) {
            Ex in = expr_until(FL_COMMA);
            out(sstr(&decl));
            out(" = ");
            if (t.ref)
                out("&(");
            out(sstr(&in.s));
            if (t.ref)
                out(")");
            if (!in_for)
                out(";\n");
            else
                out("");
            if (in_for)
                goto next_nosemi;
        } else {
            out(sstr(&decl));
            if (!in_for)
                out(";\n");
        }
    next:
        if (!in_for) {
            if (accept(","))
                continue;
            expect(";");
            return;
        }
    next_nosemi:
        if (accept(","))
            fatal("multiple declarators in for(...) not supported", 0);
        expect(";");
        return;
    }
}

static void push_scope(void) { scope_marks[nscope++] = nvars; }
static void pop_scope(int emit)
{
    int m = scope_marks[--nscope];
    if (emit)
        emit_dtor_calls(m);
    nvars = m;
}

static int statement_is_declaration(void)
{
    int save = pos;
    int r = 0;
    if (tkk() != TID)
        return 0;
    if (find_class(tk()) && isn(1, "::") && tkkn(2) == TID && !(tkkn(3) == TID || isn(3, "*") || isn(3, "&")))
        return 0;                      /* Class::member = ...;  a static member used as an expression */
    if (type_starts_here())
        return 1;
    if (find_var(tk()) || is_keyword(tk()))
        return 0;
    if (declarator_follows(1) && !isn(1, "(") ) {
        r = 1;
    } else if (isn(1, "*") || isn(1, "&")) {
        /* ID * ID ; or ID * ID = : treat as a declaration of an unknown type */
        int n = 1;
        while (isn(n, "*") || isn(n, "&"))
            n++;
        if (tkkn(n) == TID && !is_keyword(tkn(n)) && (isn(n + 1, ";") || isn(n + 1, "=") || isn(n + 1, ",") || isn(n + 1, "[")) && !find_var(tkn(n)))
            r = 1;
    } else if (tkk() == TID && tkkn(1) == TID && !is_keyword(tkn(1)) && (isn(2, "(") || isn(2, ";") || isn(2, "=") || isn(2, ",") || isn(2, "[")))
        r = 1;
    pos = save;
    return r;
}

static void stmt(void)
{
    const char *t = tk();
    int k = tkk();
    if (k == TPUN && !strcmp(t, "{")) {
        pos++;
        out("{\n");
        push_scope();
        while (!is("}")) {
            if (tkk() == TEOF)
                fatal("unexpected end of file", 0);
            stmt();
        }
        pos++;
        pop_scope(1);
        out("}\n");
        return;
    }
    if (k == TPUN && !strcmp(t, ";")) {
        pos++;
        out(";\n");
        return;
    }
    if (k == TPP) {
        out(t);
        out("\n");
        pos++;
        return;
    }
    if (k == TID) {
        if (!strcmp(t, "if") || !strcmp(t, "while") || !strcmp(t, "switch")) {
            Ex c;
            pos++;
            out(t);
            out(" (");
            expect("(");
            c = expr_until(0);
            out(sstr(&c.s));
            expect(")");
            out(")\n");
            stmt();
            if (!strcmp(t, "if") && is("else")) {
                pos++;
                out("else\n");
                stmt();
            }
            return;
        }
        if (!strcmp(t, "for")) {
            pos++;
            out("for (");
            expect("(");
            push_scope();
            if (!is(";")) {
                if (statement_is_declaration()) {
                    Ty bt;
                    if (!parse_type(&bt))
                        fatal("type expected", 0);
                    local_declaration(&bt, 1);
                    out(" ; ");
                } else {
                    Ex a = expr_until(0);
                    out(sstr(&a.s));
                    out("; ");
                    expect(";");
                }
            } else {
                pos++;
                out("; ");
            }
            if (!is(";")) {
                Ex a = expr_until(0);
                out(sstr(&a.s));
            }
            expect(";");
            out("; ");
            if (!is(")")) {
                Ex a = expr_until(0);
                out(sstr(&a.s));
            }
            expect(")");
            out(")\n");
            stmt();
            pop_scope(1);
            return;
        }
        if (!strcmp(t, "do")) {
            Ex c;
            pos++;
            out("do\n");
            stmt();
            expect("while");
            expect("(");
            c = expr_until(0);
            expect(")");
            expect(";");
            out("while (");
            out(sstr(&c.s));
            out(");\n");
            return;
        }
        if (!strcmp(t, "else")) {
            pos++;
            out("else\n");
            stmt();
            return;
        }
        if (!strcmp(t, "return")) {
            Ex v;
            int need = 0, i;
            pos++;
            for (i = 0; i < nvars; i++)
                if (vars[i].dtor)
                    need = 1;
            if (is(";")) {
                pos++;
                if (need) {
                    out("{\n");
                    emit_dtor_calls(0);
                    out("return;\n}\n");
                } else
                    out("return;\n");
                return;
            }
            v = expr_until(0);
            expect(";");
            if (need && !cur_ret_void) {
                Str tt = { 0, 0, 0 };
                ty_text(&cur_ret, &tt, 1);
                out("{ ");
                out(sstr(&tt));
                out(" __rv = ");
                out(sstr(&v.s));
                out(";\n");
                emit_dtor_calls(0);
                out("return __rv; }\n");
            } else if (need) {
                out("{ ");
                out(sstr(&v.s));
                out(";\n");
                emit_dtor_calls(0);
                out("return; }\n");
            } else {
                out("return ");
                out(sstr(&v.s));
                out(";\n");
            }
            return;
        }
        if (!strcmp(t, "break") || !strcmp(t, "continue")) {
            out(t);
            out(";\n");
            pos++;
            expect(";");
            return;
        }
        if (!strcmp(t, "goto")) {
            out("goto ");
            out(tkn(1));
            out(";\n");
            pos += 2;
            expect(";");
            return;
        }
        if (!strcmp(t, "case")) {
            Ex c;
            pos++;
            c = expr_until(FL_COLON);
            expect(":");
            out("case ");
            out(sstr(&c.s));
            out(":\n");
            return;
        }
        if (!strcmp(t, "default") && isn(1, ":")) {
            pos += 2;
            out("default:\n");
            return;
        }
        if (isn(1, ":") && !isn(1, "::") && !is_keyword(t) && !find_var(t)) {
            out(t);
            out(":\n");
            pos += 2;
            return;
        }
        if (!strcmp(t, "try") || !strcmp(t, "catch") || !strcmp(t, "throw") || !strcmp(t, "template") || !strcmp(t, "namespace"))
            fatal("not supported by sh4cpp:", t);
        if (!strcmp(t, "typedef")) {
            while (!is(";")) {
                out(tk());
                out(" ");
                pos++;
            }
            pos++;
            out(";\n");
            return;
        }
        if (!strcmp(t, "asm") || !strcmp(t, "__asm")) {
            while (!is(";") && !is("}")) {
                out(tk());
                out(" ");
                pos++;
            }
            accept(";");
            out(";\n");
            return;
        }
        if (statement_is_declaration()) {
            Ty bt;
            int st = 0, ex = 0;
            if (!parse_type(&bt))
                fatal("type expected", 0);
            st = f_static;
            ex = f_extern;
            if (st || ex) {
                /* static / extern locals: emit the declaration as it is */
                local_declaration(&bt, 0);
                (void)st;
                return;
            }
            local_declaration(&bt, 0);
            return;
        }
    }
    {
        Ex a = expr_until(0);
        out(sstr(&a.s));
        out(";\n");
        if (!accept(";")) {
            if (is(")") || is("]"))
                fatal("unbalanced bracket", 0);
            fatal("';' expected", 0);
        }
    }
}

/* ---------------------------------------------------------------- functions */
static void params_text(Func *f, Str *o, int with_this)
{
    int i;
    if (with_this) {
        sa(o, f->owner->name);
        sa(o, " *this");
    }
    for (i = 0; i < f->nparams; i++) {
        if (with_this || i)
            sa(o, ", ");
        if (f->praw[i]) {
            sa(o, f->praw[i]);
            continue;
        }
        ty_text(&f->pt[i], o, 1);
        if (o->n && o->p[o->n - 1] != '*')
            sa(o, " ");
        sa(o, f->pn[i]);
        if (f->psuf[i])
            sa(o, f->psuf[i]);
    }
    if (f->variadic) {
        if (with_this || f->nparams)
            sa(o, ", ");
        sa(o, "...");
    }
    if (!with_this && f->nparams == 0 && !f->variadic)
        sa(o, "void");
}
static void header_text(Func *f, Str *o)
{
    if (f->ctor || f->dtor)
        sa(o, "void ");
    else {
        ty_text(&f->ret, o, 1);
        if (o->n && o->p[o->n - 1] != '*')
            sa(o, " ");
    }
    sa(o, f->isfree ? f->name : f->mangled);
    sa(o, "(");
    params_text(f, o, !f->isfree && !f->stat);
    sa(o, ")");
}

/* parse a parameter list at pos == '(' and fill f. */
static void parse_params(Func *f)
{
    expect("(");
    f->nparams = 0;
    if (is(")")) {
        pos++;
        return;
    }
    if (is("void") && isn(1, ")")) {
        pos += 2;
        return;
    }
    for (;;) {
        int start = pos, depth = 0, i, eq = -1, endp;
        Ty t;
        if (is("...")) {
            pos++;
            f->variadic = 1;
            break;
        }
        /* find the end of this parameter */
        for (i = pos; i < nt; i++) {
            const char *s = T[i].s;
            if (T[i].k == TPUN) {
                if (!strcmp(s, "(") || !strcmp(s, "[")) depth++;
                else if (!strcmp(s, ")") || !strcmp(s, "]")) {
                    if (depth == 0) break;
                    depth--;
                } else if (!strcmp(s, ",") && depth == 0)
                    break;
                else if (!strcmp(s, "=") && depth == 0 && eq < 0)
                    eq = i;
            }
        }
        endp = i;
        {
            int tend = eq >= 0 ? eq : endp;
            int hasparen = 0, j;
            for (j = start; j < tend; j++)
                if (T[j].k == TPUN && !strcmp(T[j].s, "("))
                    hasparen = 1;
            if (f->nparams >= MAXP)
                fatal("too many parameters", 0);
            i = f->nparams;
            f->pdef[i] = -1;
            f->psuf[i] = 0;
            f->praw[i] = 0;
            if (hasparen) {
                Str raw = { 0, 0, 0 };
                char nm[40] = "fp";
                for (j = start; j < tend; j++) {
                    sa(&raw, T[j].s);
                    sa(&raw, " ");
                    if (j > start && !strcmp(T[j - 1].s, "*") && T[j].k == TID && j + 1 < tend && !strcmp(T[j + 1].s, ")"))
                        strncpy(nm, T[j].s, 39);
                }
                f->praw[i] = sdup(sstr(&raw));
                strcpy(f->pn[i], nm);
                strcpy(f->pt[i].base, "void");
                f->pt[i].ptr = 1;
                pos = tend;
            } else {
                int saved_end = tend;
                if (!parse_type(&t))
                    fatal("parameter type expected", 0);
                f->pt[i] = t;
                f->pn[i][0] = 0;
                if (pos < saved_end && tkk() == TID) {
                    strncpy(f->pn[i], tk(), 39);
                    pos++;
                }
                if (pos < saved_end && is("[")) {
                    Str sfx = { 0, 0, 0 };
                    while (pos < saved_end) {
                        sa(&sfx, tk());
                        pos++;
                    }
                    f->psuf[i] = sdup(sstr(&sfx));
                }
                if (!f->pn[i][0])
                    sprintf(f->pn[i], "__p%d", i);
            }
            if (eq >= 0)
                f->pdef[i] = eq + 1;
            f->nparams++;
            pos = endp;
        }
        if (!accept(","))
            break;
    }
    expect(")");
}

static void class_scope_params(Func *f)
{
    int i;
    for (i = 0; i < f->nparams; i++)
        add_var(f->pn[i], f->pt[i]);
}

/* write the function definition: header + (optional ctor prologue) + body; pos on '{' or ':' */
static void emit_function(Func *f)
{
    Str h = { 0, 0, 0 };
    Class *saved_class = cur_class;
    Func *saved_func = cur_func;
    Ty saved_ret = cur_ret;
    int saved_void = cur_ret_void, saved_nv = nvars, saved_ns = nscope;
    int init_pos = -1;
    cur_class = f->isfree ? 0 : f->owner;
    cur_func = f;
    cur_ret = f->ret;
    cur_ret_void = (f->ctor || f->dtor || (!strcmp(f->ret.base, "void") && !f->ret.ptr));
    if (f->ctor || f->dtor)
        ty_clear(&cur_ret);
    if (is(":")) {
        pos++;
        init_pos = pos;
        /* skip to the body */
        {
            int depth = 0;
            while (!(depth == 0 && is("{"))) {
                if (is("(")) depth++;
                if (is(")")) depth--;
                pos++;
                if (pos >= nt)
                    fatal("constructor body expected", 0);
            }
        }
    }
    header_text(f, &h);
    out("\n");
    out(sstr(&h));
    out("\n{\n");
    push_scope();
    class_scope_params(f);
    if (f->ctor) {
        Class *c = f->owner;
        Field *fl;
        int save = pos;
        int p = init_pos;
        /* base initialiser */
        if (c->base) {
            Ex args[MAXP];
            int n = 0, found = 0;
            Func *bc;
            if (p >= 0) {
                int q = p;
                while (q < save) {
                    if (T[q].k == TID && !strcmp(T[q].s, c->base->name) && q + 1 < save && !strcmp(T[q + 1].s, "(")) {
                        pos = q + 1;
                        n = parse_args(args, MAXP);
                        found = 1;
                        break;
                    }
                    q++;
                }
            }
            (void)found;
            bc = class_needs_ctor(c->base) ? pick_overload(c->base, 0, c->base->name, 1, args, n, 0) : 0;
            if (class_needs_ctor(c->base)) {
                Str o = { 0, 0, 0 };
                if (!bc && c->base->has_ctor_decl)
                    fatal("no matching base constructor for", c->base->name);
                sa(&o, bc ? bc->mangled : "");
                if (!bc) {
                    sa(&o, c->base->name);
                    sa(&o, "__ctor");
                }
                sa(&o, "(&this->__b");
                if (bc)
                    compose_args(bc, args, n, &o, 1);
                sa(&o, ");\n");
                out(sstr(&o));
            }
        }
        /* vptr */
        if (c->own_vptr) {
            out("this->__vptr = ");
            out(c->name);
            out("__vt;\n");
        } else if (c->polymorphic) {
            Str path = { 0, 0, 0 };
            find_field_in(c, "__vptr", &path, 0);
            out("this->");
            out(sstr(&path));
            out("__vptr = ");
            out(c->name);
            out("__vt;\n");
        }
        /* member initialisers and default construction of member objects */
        for (fl = c->fields; fl; fl = fl->next) {
            int q, hit = -1;
            Class *fc = (fl->ty.ptr || fl->ty.ref) ? 0 : find_class(fl->ty.base);
            if (fl->is_static)
                continue;
            if (p >= 0) {
                for (q = p; q < save; q++)
                    if (T[q].k == TID && !strcmp(T[q].s, fl->name) && q + 1 < save && !strcmp(T[q + 1].s, "(") && (q == p || !strcmp(T[q - 1].s, ",") || !strcmp(T[q - 1].s, ":"))) {
                        hit = q;
                        break;
                    }
            }
            if (hit >= 0) {
                Ex args[MAXP];
                int n;
                pos = hit + 1;
                n = parse_args(args, MAXP);
                if (fc && class_needs_ctor(fc)) {
                    Func *fcn = pick_overload(fc, 0, fc->name, 1, args, n, 0);
                    Str o = { 0, 0, 0 };
                    sa(&o, fcn ? fcn->mangled : "");
                    if (!fcn) {
                        sa(&o, fc->name);
                        sa(&o, "__ctor");
                    }
                    sa(&o, "(&this->");
                    sa(&o, fl->name);
                    if (fcn)
                        compose_args(fcn, args, n, &o, 1);
                    sa(&o, ");\n");
                    out(sstr(&o));
                } else if (n == 1) {
                    out("this->");
                    out(fl->name);
                    out(" = ");
                    if (fl->ty.ref) {
                        out("&(");
                        out(sstr(&args[0].s));
                        out(")");
                    } else
                        out(sstr(&args[0].s));
                    out(";\n");
                }
            } else if (fc && class_needs_ctor(fc)) {
                Func *fcn = pick_overload(fc, 0, fc->name, 1, 0, 0, 0);
                out(fcn ? fcn->mangled : "");
                if (!fcn) {
                    out(fc->name);
                    out("__ctor");
                }
                out("(&this->");
                out(fl->name);
                out(");\n");
            }
        }
        pos = save;
    }
    /* body */
    expect("{");
    while (!is("}")) {
        if (tkk() == TEOF)
            fatal("unexpected end of file in function body", f->name);
        stmt();
    }
    pos++;
    if (f->dtor) {
        Class *c = f->owner;
        Field *fl;
        Field *rev[64];
        int nr = 0, i;
        for (fl = c->fields; fl && nr < 64; fl = fl->next)
            rev[nr++] = fl;
        for (i = nr - 1; i >= 0; i--) {
            Class *fc = (rev[i]->ty.ptr || rev[i]->ty.ref || rev[i]->is_static) ? 0 : find_class(rev[i]->ty.base);
            if (fc && class_needs_dtor(fc)) {
                out(fc->name);
                out("__dtor(&this->");
                out(rev[i]->name);
                out(");\n");
            }
        }
        if (c->base && class_needs_dtor(c->base)) {
            out(c->base->name);
            out("__dtor(&this->__b);\n");
        }
    }
    pop_scope(1);
    out("}\n");
    nscope = saved_ns;
    nvars = saved_nv;
    cur_class = saved_class;
    cur_func = saved_func;
    cur_ret = saved_ret;
    cur_ret_void = saved_void;
}

/* synthesised constructor / destructor for classes that need one but declare none */
static void emit_implicit(Class *c, int dtor)
{
    Func f;
    Class *saved = cur_class;
    Field *fl;
    memset(&f, 0, sizeof f);
    strcpy(f.name, c->name);
    f.owner = c;
    f.ctor = !dtor;
    f.dtor = dtor;
    sprintf(f.mangled, "%s__%s", c->name, dtor ? "dtor" : "ctor");
    cur_class = c;
    out("\nvoid ");
    out(f.mangled);
    out("(");
    out(c->name);
    out(" *this)\n{\n");
    if (!dtor) {
        if (c->base && class_needs_ctor(c->base)) {
            out(c->base->name);
            out("__ctor(&this->__b);\n");
        }
        if (c->own_vptr) {
            out("this->__vptr = ");
            out(c->name);
            out("__vt;\n");
        } else if (c->polymorphic) {
            Str path = { 0, 0, 0 };
            find_field_in(c, "__vptr", &path, 0);
            out("this->");
            out(sstr(&path));
            out("__vptr = ");
            out(c->name);
            out("__vt;\n");
        }
        for (fl = c->fields; fl; fl = fl->next) {
            Class *fc = (fl->ty.ptr || fl->ty.ref || fl->is_static) ? 0 : find_class(fl->ty.base);
            if (fc && class_needs_ctor(fc)) {
                out(fc->name);
                out("__ctor(&this->");
                out(fl->name);
                out(");\n");
            }
        }
    } else {
        Field *rev[64];
        int nr = 0, i;
        for (fl = c->fields; fl && nr < 64; fl = fl->next)
            rev[nr++] = fl;
        for (i = nr - 1; i >= 0; i--) {
            Class *fc = (rev[i]->ty.ptr || rev[i]->ty.ref || rev[i]->is_static) ? 0 : find_class(rev[i]->ty.base);
            if (fc && class_needs_dtor(fc)) {
                out(fc->name);
                out("__dtor(&this->");
                out(rev[i]->name);
                out(");\n");
            }
        }
        if (c->base && class_needs_dtor(c->base)) {
            out(c->base->name);
            out("__dtor(&this->__b);\n");
        }
    }
    out("}\n");
    cur_class = saved;
}

static void emit_vtable_dtor_dispatch(Class *c)
{
    /* Class__del: virtual-aware delete */
    Func *dt = 0;
    int i;
    for (i = 0; i < c->nslots; i++)
        if (c->slots[i] && c->slots[i]->dtor)
            dt = c->slots[i];
    out("\nvoid ");
    out(c->name);
    out("__del(");
    out(c->name);
    out(" *p)\n{\n");
    out("if (!p) return;\n");
    if (dt && c->polymorphic) {
        Str path = { 0, 0, 0 };
        char b[24];
        find_field_in(c, "__vptr", &path, 0);
        sprintf(b, "%d", dt->slot);
        out("((void (*)(");
        out(dt->owner->name);
        out(" *))p->");
        out(sstr(&path));
        out("__vptr[");
        out(b);
        out("])((");
        out(dt->owner->name);
        out(" *)p);\n");
    } else if (class_needs_dtor(c)) {
        out(c->name);
        out("__dtor(p);\n");
    }
    out("free(p);\n}\n");
}

static void emit_class_support(Class *c)
{
    int i, idx = 0;
    if (class_needs_ctor(c) || class_needs_dtor(c) || c->polymorphic)
        uses_alloc = 1;
    /* new helpers */
    if (class_needs_ctor(c)) {
        int nct = 0;
        for (i = 0; i < c->nm; i++)
            if (c->methods[i]->ctor)
                nct++;
        for (i = 0; i < c->nm; i++) {
            Func *f = c->methods[i];
            Str o = { 0, 0, 0 };
            char b[32];
            int j;
            if (!f->ctor)
                continue;
            out("\n");
            out(c->name);
            out(" *");
            out(c->name);
            sprintf(b, "__new%d(", idx);
            out(b);
            params_text(f, &o, 0);
            if (f->nparams == 0 && !f->variadic) {
                o.n = 0;
                o.p[0] = 0;
                sa(&o, "void");
            }
            out(sstr(&o));
            out(")\n{\n");
            out(c->name);
            out(" *p = (");
            out(c->name);
            out(" *)malloc(sizeof(");
            out(c->name);
            out("));\nif (p) ");
            out(f->mangled);
            out("(p");
            for (j = 0; j < f->nparams; j++) {
                out(", ");
                out(f->pn[j]);
            }
            out(");\nreturn p;\n}\n");
            idx++;
        }
        if (nct == 0) {
            out("\n");
            out(c->name);
            out(" *");
            out(c->name);
            out("__new_default(void)\n{\n");
            out(c->name);
            out(" *p = (");
            out(c->name);
            out(" *)malloc(sizeof(");
            out(c->name);
            out("));\nif (p) ");
            out(c->name);
            out("__ctor(p);\nreturn p;\n}\n");
        }
        /* default-constructed arrays */
        {
            int has_default = nct == 0;
            for (i = 0; i < c->nm; i++)
                if (c->methods[i]->ctor && required_params(c->methods[i]) == 0)
                    has_default = 1;
            if (has_default) {
                Func *d = 0;
                for (i = 0; i < c->nm; i++)
                    if (c->methods[i]->ctor && required_params(c->methods[i]) == 0)
                        d = c->methods[i];
                out("\n");
                out(c->name);
                out(" *");
                out(c->name);
                out("__newarr(int n)\n{\nint i;\n");
                out(c->name);
                out(" *p = (");
                out(c->name);
                out(" *)malloc(sizeof(");
                out(c->name);
                out(") * n);\nif (p) for (i = 0; i < n; i++) ");
                out(d ? d->mangled : "");
                if (!d) {
                    out(c->name);
                    out("__ctor");
                }
                out("(&p[i]");
                if (d) {
                    for (i = 0; i < d->nparams; i++) {
                        out(", ");
                        if (d->pdef[i] >= 0) {
                            Str o = { 0, 0, 0 };
                            default_text(d, i, &o);
                            out(sstr(&o));
                        }
                    }
                }
                out(");\nreturn p;\n}\n");
            }
        }
    }
    if (class_needs_dtor(c) || c->polymorphic)
        emit_vtable_dtor_dispatch(c);
}

static void build_vtable(Class *c)
{
    int i;
    if (c->base) {
        for (i = 0; i < c->base->nslots; i++)
            c->slots[i] = c->base->slots[i];
        c->nslots = c->base->nslots;
        c->polymorphic = c->base->polymorphic;
    }
    for (i = 0; i < c->nm; i++) {
        Func *f = c->methods[i];
        int j, found = -1;
        if (f->ctor)
            continue;
        for (j = 0; j < c->nslots; j++) {
            Func *s = c->slots[j];
            if (!s)
                continue;
            if (f->dtor ? s->dtor : (!s->dtor && !strcmp(s->name, f->name) && s->nparams == f->nparams))
                found = j;
        }
        if (found >= 0)
            f->virt = 1; /* overrides stay virtual */
        if (f->virt) {
            if (found < 0) {
                if (c->nslots >= MAXSLOT)
                    fatal("too many virtual functions in", c->name);
                found = c->nslots++;
                if (!c->polymorphic) {
                    c->polymorphic = 1;
                    c->own_vptr = 1;
                }
            }
            f->slot = found;
            c->slots[found] = f;
        }
    }
    /* a derived virtual dtor slot is installed above; keep base dtor slot if the derived one is implicit */
}

static void emit_vtable(Class *c)
{
    int i;
    if (!c->polymorphic)
        return;
    out("\nvoid *");
    out(c->name);
    out("__vt[] = {\n");
    for (i = 0; i < c->nslots; i++) {
        Func *s = c->slots[i];
        if (i)
            out(",\n");
        if (!s || s->pure) {
            out("0");
            continue;
        }
        out("(void *)");
        out(s->mangled);
    }
    if (c->nslots == 0)
        out("0");
    out("\n};\n");
}

/* parse "class X [: [public] Base] { ... };" */
static void class_def(void)
{
    Class *c;
    char name[48];
    Str body = { 0, 0, 0 };
    Field *fl;
    int i;
    int inline_list[96], ninl = 0;
    int base_err = 0;
    pos++; /* class/struct/union */
    if (tkk() != TID)
        fatal("class name expected", 0);
    strncpy(name, tk(), 47);
    name[47] = 0;
    pos++;
    c = find_class(name);
    if (!c) {
        c = calloc(1, sizeof *c);
        strcpy(c->name, name);
        if (ncls >= 128)
            fatal("too many classes", 0);
        classes[ncls++] = c;
    }
    out("typedef struct ");
    out(name);
    out(" ");
    out(name);
    out(";\n");
    if (accept(";"))
        return; /* forward declaration */
    if (accept(":")) {
        for (;;) {
            Class *b;
            while (is("public") || is("private") || is("protected") || is("virtual"))
                pos++;
            if (tkk() != TID)
                fatal("base class name expected", 0);
            b = find_class(tk());
            if (!b)
                fatal("unknown base class", tk());
            if (c->base)
                fatal("multiple inheritance is not supported:", name);
            c->base = b;
            pos++;
            if (!accept(","))
                break;
        }
    }
    (void)base_err;
    expect("{");
    /* fields are collected into 'body'; methods into the class */
    while (!is("}")) {
        Ty t;
        if (tkk() == TEOF)
            fatal("unexpected end of file in class", name);
        if ((is("public") || is("private") || is("protected")) && isn(1, ":")) {
            pos += 2;
            continue;
        }
        if (is("friend")) {
            int depth = 0;
            while (tkk() != TEOF) {
                if (is("{")) depth++;
                if (is("}")) {
                    depth--;
                    if (depth == 0) { pos++; break; }
                }
                if (is(";") && depth == 0) { pos++; break; }
                pos++;
            }
            continue;
        }
        if (is("typedef")) {
            Str td = { 0, 0, 0 };
            const char *last = 0;
            while (!is(";")) {
                if (tkk() == TID && !isn(1, "("))
                    last = tk();
                sa(&td, tk());
                sa(&td, " ");
                pos++;
            }
            pos++;
            if (last)
                add_typedef(last);
            out(sstr(&td));
            out(";\n");
            continue;
        }
        if (is("enum") || is("struct") || is("class") || is("union")) {
            if (is("enum")) {
                /* nested enum: lift it out */
                Str e = { 0, 0, 0 };
                int depth = 0;
                while (tkk() != TEOF) {
                    if (is("{")) depth++;
                    if (is("}")) depth--;
                    sa(&e, tk());
                    sa(&e, " ");
                    pos++;
                    if (depth == 0 && is(";"))
                        break;
                }
                pos++;
                out(sstr(&e));
                out(";\n");
                continue;
            }
        }
        /* nested class/struct with a body: hoisted to file scope under its own name */
        if ((is("struct") || is("class") || is("union")) && tkkn(1) == TID && (isn(2, "{") || isn(2, ":"))) {
            class_def();
            continue;
        }
        /* const int NAME = value;  -> enum */
        if (is("const") && (isn(1, "int") || isn(1, "unsigned")) && tkkn(2) == TID && isn(3, "=")) {
            Ex v;
            pos += 2;
            {
                char nm[48];
                strncpy(nm, tk(), 47);
                nm[47] = 0;
                pos += 2;
                v = expr_until(0);
                expect(";");
                out("enum { ");
                out(nm);
                out(" = ");
                out(sstr(&v.s));
                out(" };\n");
            }
            continue;
        }
        if ((tkk() == TID && !strcmp(tk(), name) && isn(1, "(")) || is("~") || (is("virtual") && isn(1, "~")) || !parse_type(&t)) {
            /* constructor: ClassName ( */
            if (tkk() == TID && !strcmp(tk(), name) && isn(1, "(")) {
                Func *f = calloc(1, sizeof *f);
                strcpy(f->name, name);
                f->owner = c;
                f->ctor = 1;
                pos++;
                parse_params(f);
                c->has_ctor_decl = 1;
                if (is(":") || is("{")) {
                    f->has_body = 1;
                    f->body_beg = pos;
                    f->inline_body = 1;
                    /* skip */
                    {
                        int depth = 0;
                        while (!(depth == 0 && is("{")))
                            pos++;
                        do {
                            if (is("{")) depth++;
                            if (is("}")) depth--;
                            pos++;
                        } while (depth > 0 && tkk() != TEOF);
                    }
                    accept(";");
                } else
                    expect(";");
                if (c->nm >= 96)
                    fatal("too many methods in", name);
                c->methods[c->nm++] = f;
                continue;
            }
            if ((is("virtual") && isn(1, "~")) || is("~")) {
                Func *f = calloc(1, sizeof *f);
                if (is("virtual")) { f_virtual = 1; pos++; }
                expect("~");
                pos++; /* name */
                strcpy(f->name, "~");
                strcat(f->name, name);
                f->owner = c;
                f->dtor = 1;
                f->virt = f_virtual;
                c->has_dtor_decl = 1;
                parse_params(f);
                if (is("{")) {
                    int depth = 0;
                    f->has_body = 1;
                    f->body_beg = pos;
                    f->inline_body = 1;
                    do {
                        if (is("{")) depth++;
                        if (is("}")) depth--;
                        pos++;
                    } while (depth > 0 && tkk() != TEOF);
                    accept(";");
                } else {
                    if (accept("=")) { pos++; f->pure = 1; }
                    expect(";");
                }
                if (c->nm >= 96)
                    fatal("too many methods in", name);
                c->methods[c->nm++] = f;
                continue;
            }
            fatal("cannot parse class member in", name);
        }
        /* "virtual ~X()" handled above only when parse_type fails; a type was found */
        {
            int virt = f_virtual, stat = f_static;
            /* declarators */
            for (;;) {
                Ty dt = t;
                char mname[48];
                while (is("*")) { dt.ptr++; pos++; }
                if (accept("&"))
                    dt.ref = 1;
                if (tkk() != TID)
                    fatal("member name expected in", name);
                strncpy(mname, tk(), 47);
                mname[47] = 0;
                pos++;
                if (is("(")) {
                    Func *f = calloc(1, sizeof *f);
                    strcpy(f->name, mname);
                    f->owner = c;
                    f->ret = dt;
                    f->virt = virt;
                    f->stat = stat;
                    parse_params(f);
                    while (is("const"))
                        pos++;
                    if (is("{")) {
                        int depth = 0;
                        f->has_body = 1;
                        f->inline_body = 1;
                        f->body_beg = pos;
                        do {
                            if (is("{")) depth++;
                            if (is("}")) depth--;
                            pos++;
                        } while (depth > 0 && tkk() != TEOF);
                        accept(";");
                    } else {
                        if (accept("=")) {
                            pos++;
                            f->pure = 1;
                        }
                        expect(";");
                    }
                    if (c->nm >= 96)
                        fatal("too many methods in", name);
                    c->methods[c->nm++] = f;
                    break;
                } else {
                    Field *nf = calloc(1, sizeof *nf);
                    strcpy(nf->name, mname);
                    nf->ty = dt;
                    nf->is_static = stat;
                    if (is("[")) {
                        Str d = { 0, 0, 0 };
                        int depth = 0;
                        do {
                            if (is("[")) depth++;
                            if (is("]")) depth--;
                            sa(&d, tk());
                            pos++;
                        } while (depth > 0 && tkk() != TEOF);
                        strncpy(nf->dims, sstr(&d), 47);
                    }
                    if (c->lastf)
                        c->lastf->next = nf;
                    else
                        c->fields = nf;
                    c->lastf = nf;
                    if (accept(","))
                        continue;
                    expect(";");
                    break;
                }
            }
        }
    }
    pos++; /* } */
    accept(";");
    (void)ninl;
    (void)inline_list;
    /* build tables */
    for (i = 0; i < c->nm; i++)
        if (c->methods[i]->virt && !c->methods[i]->ctor) {
            /* ok */
        }
    assign_names(c);
    build_vtable(c);
    if (c->own_vptr) { /* the vptr is the first field, after any (non-polymorphic) base */
        Field *vf = calloc(1, sizeof *vf);
        strcpy(vf->name, "__vptr");
        strcpy(vf->ty.base, "void");
        vf->ty.ptr = 2;
        vf->next = c->fields;
        c->fields = vf;
        if (!c->lastf)
            c->lastf = vf;
    }
    /* the struct: vptr first (only for the root polymorphic class), base, then fields */
    out("struct ");
    out(name);
    out(" {\n");
    if (c->base) {
        out(c->base->name);
        out(" __b;\n");
    }
    {
        int any = 0;
        for (fl = c->fields; fl; fl = fl->next) {
            Str d = { 0, 0, 0 };
            if (fl->is_static)
                continue;
            ty_text(&fl->ty, &d, 1);
            if (d.n && d.p[d.n - 1] != '*')
                sa(&d, " ");
            sa(&d, fl->name);
            sa(&d, fl->dims);
            out(sstr(&d));
            out(";\n");
            any = 1;
        }
        if (!any && !c->base && !c->own_vptr)
            out("char __dummy;\n");
    }
    out("};\n");
    for (fl = c->fields; fl; fl = fl->next)
        if (fl->is_static) {
            Str d = { 0, 0, 0 };
            ty_text(&fl->ty, &d, 1);
            if (d.n && d.p[d.n - 1] != '*')
                sa(&d, " ");
            out("extern ");
            out(sstr(&d));
            out(c->name);
            out("__");
            out(fl->name);
            out(fl->dims);
            out(";\n");
        }
    c->complete = 1;
    /* prototypes */
    for (i = 0; i < c->nm; i++) {
        Str h = { 0, 0, 0 };
        header_text(c->methods[i], &h);
        out(sstr(&h));
        out(";\n");
    }
    if (class_needs_ctor(c) && !c->has_ctor_decl) {
        out("void ");
        out(c->name);
        out("__ctor(");
        out(c->name);
        out(" *this);\n");
    }
    if (class_needs_dtor(c) && !c->has_dtor_decl) {
        out("void ");
        out(c->name);
        out("__dtor(");
        out(c->name);
        out(" *this);\n");
    }
    if (c->polymorphic) {
        out("extern void *");
        out(c->name);
        out("__vt[];\n");
    }
    if (class_needs_ctor(c) || class_needs_dtor(c) || c->polymorphic) {
        /* forward declarations of the helpers are not needed; they are defined below */
    }
    /* implicit members */
    if (class_needs_ctor(c) && !c->has_ctor_decl)
        emit_implicit(c, 0);
    if (class_needs_dtor(c) && !c->has_dtor_decl)
        emit_implicit(c, 1);
    emit_vtable(c);
    /* inline bodies (the class is complete, so all members are visible) */
    for (i = 0; i < c->nm; i++) {
        Func *f = c->methods[i];
        if (f->has_body && f->inline_body && !f->printed) {
            int save = pos;
            pos = f->body_beg;
            emit_function(f);
            pos = save;
            f->printed = 1;
        }
    }
    emit_class_support(c);
}

/* ---------------------------------------------------------------- top level */
static Func *register_free(Func *nf)
{
    Func *old = find_free(nf->name);
    int i;
    if (old) {
        for (i = 0; i < nf->nparams && i < old->nparams; i++)
            if (nf->pdef[i] < 0 && old->pdef[i] >= 0)
                nf->pdef[i] = old->pdef[i];
        *old = *nf;
        return old;
    }
    if (nfuncs >= 512)
        fatal("too many functions", 0);
    funcs[nfuncs++] = nf;
    return nf;
}

static Func *find_method_def(Class *c, const char *name, int ctor, int dtor, Func *sig)
{
    int i;
    Func *by_count = 0;
    for (i = 0; i < c->nm; i++) {
        Func *f = c->methods[i];
        int j, same = 1;
        if (f->ctor != ctor || f->dtor != dtor)
            continue;
        if (!ctor && !dtor && strcmp(f->name, name))
            continue;
        if (f->nparams != sig->nparams)
            continue;
        for (j = 0; j < f->nparams; j++)
            if (strcmp(f->pt[j].base, sig->pt[j].base) || f->pt[j].ptr != sig->pt[j].ptr || f->pt[j].ref != sig->pt[j].ref)
                same = 0;
        if (same)
            return f;
        if (!by_count)
            by_count = f;
    }
    return by_count;
}

static void skip_balanced_to_semicolon(Str *dst)
{
    int depth = 0;
    while (tkk() != TEOF) {
        if (is("{") || is("(") || is("[")) depth++;
        if (is("}") || is(")") || is("]")) depth--;
        if (dst) {
            sa(dst, tk());
            sa(dst, " ");
        }
        if (is(";") && depth <= 0) {
            pos++;
            return;
        }
        pos++;
        if (depth == 0 && T[pos - 1].k == TPUN && !strcmp(T[pos - 1].s, "}") && dst == 0)
            return;
    }
}

static int extern_c_depth;
static int brace_depth;

static void top_declaration(void)
{
    Ty t;
    Func *f;
    char name[64];
    Class *oc = 0;
    int dtor = 0;
    int start = pos;
    int is_ctor_form = 0;

    /* implicit-int function: name ( ... ) { */
    if (tkk() == TID && isn(1, "(") && !find_class(tk()) && !is_keyword(tk())) {
        ty_clear(&t);
        strcpy(t.base, "int");
        f_virtual = f_static = f_inline = f_friend = f_extern = f_const = 0;
    } else if (tkk() == TID && isn(1, "::") && find_class(tk()) && ((tkkn(2) == TID && !strcmp(tkn(2), tk()) && isn(3, "(")) || (isn(2, "~")))) {
        /* constructor / destructor definition */
        ty_clear(&t);
        is_ctor_form = 1;
        f_virtual = f_static = f_inline = f_friend = f_extern = f_const = 0;
    } else if (!parse_type(&t)) {
        /* unknown: copy up to ; or a balanced block */
        Str junk = { 0, 0, 0 };
        pos = start;
        skip_balanced_to_semicolon(&junk);
        out(sstr(&junk));
        out("\n");
        return;
    }
    {
        int is_static = f_static, is_extern = f_extern, is_const = f_const;
        /* const int NAME = value; */
        if (is_const && !t.ptr && !t.ref && (!strcmp(t.base, "int") || !strcmp(t.base, "unsigned") || !strcmp(t.base, "unsigned int") || !strcmp(t.base, "long")) && tkk() == TID && isn(1, "=")) {
            Ex v;
            strncpy(name, tk(), 63);
            name[63] = 0;
            pos += 2;
            v = expr_until(0);
            if (accept(";")) {
                out("enum { ");
                out(name);
                out(" = ");
                out(sstr(&v.s));
                out(" };\n");
                return;
            }
            pos = start;
            fatal("unsupported const initialiser for", name);
        }
        if (is_ctor_form) {
            oc = find_class(tk());
            pos += 2;
            if (accept("~")) {
                dtor = 1;
                pos++;
                strcpy(name, "~");
            } else {
                strcpy(name, oc->name);
                pos++;
            }
        } else {
            if (tkk() != TID)
                fatal("declarator expected", 0);
            strncpy(name, tk(), 63);
            name[63] = 0;
            pos++;
            if (is("::")) { /* Class::method, Class::static_member */
                oc = find_class(name);
                if (!oc)
                    fatal("unknown class", name);
                pos++;
                if (accept("~")) {
                    dtor = 1;
                    pos++;
                    strcpy(name, "~");
                } else {
                    strncpy(name, tk(), 63);
                    name[63] = 0;
                    pos++;
                }
            }
        }
        if (is("(")) {
            Func *nf = calloc(1, sizeof *nf), *def = 0;
            strcpy(nf->name, name);
            nf->ret = t;
            nf->stat = is_static && !oc;
            nf->implicit_int = 0;
            parse_params(nf);
            while (is("const") || is("far") || is("near"))
                pos++;
            if (oc) {
                Func *m;
                int ctor = is_ctor_form && !dtor;
                m = find_method_def(oc, name, ctor, dtor, nf);
                if (!m)
                    fatal("no such member function declared in class", oc->name);
                /* take the definition's parameter names; keep the declaration's defaults */
                {
                    int i;
                    for (i = 0; i < m->nparams; i++) {
                        strcpy(m->pn[i], nf->pn[i]);
                        m->psuf[i] = nf->psuf[i];
                        if (m->praw[i] && nf->praw[i])
                            m->praw[i] = nf->praw[i];
                    }
                }
                m->has_body = 1;
                m->inline_body = 0;
                if (is("{") || is(":")) {
                    if (m->printed)
                        fatal("function defined twice:", name);
                    emit_function(m);
                    m->printed = 1;
                    accept(";");
                } else
                    expect(";");
                return;
            }
            nf->isfree = 1;
            def = register_free(nf);
            if (is("{")) {
                if (is_static)
                    out("static ");
                if (!strcmp(def->name, "main") && !def->ret.base[0])
                    strcpy(def->ret.base, "int");
                emit_function(def);
                def->printed = 1;
                accept(";");
            } else {
                Str h = { 0, 0, 0 };
                header_text(def, &h);
                if (is_extern)
                    out("extern ");
                if (is_static)
                    out("static ");
                out(sstr(&h));
                out(";\n");
                expect(";");
            }
            return;
        }
        /* variable(s) */
        pos = start;
        {
            Ty bt;
            Str d = { 0, 0, 0 };
            if (!parse_type(&bt))
                fatal("type expected", 0);
            if (f_extern)
                sa(&d, "extern ");
            if (f_static)
                sa(&d, "static ");
            for (;;) {
                Ty vt = bt;
                Class *c;
                char vn[64];
                char *vqual = 0;
                Str dd = { 0, 0, 0 };
                while (is("*")) { vt.ptr++; pos++; }
                if (accept("&"))
                    vt.ref = 1;
                strncpy(vn, tk(), 63);
                vn[63] = 0;
                pos++;
                if (is("::")) {
                    Class *qc = find_class(vn);
                    pos++;
                    if (!qc)
                        fatal("unknown class", vn);
                    vqual = qc->name;
                    strncpy(vn, tk(), 63);
                    pos++;
                }
                c = (vt.ptr || vt.ref) ? 0 : find_class(vt.base);
                if (c && class_needs_ctor(c))
                    fatal("global objects that need constructors are not supported:", vn);
                ty_text(&vt, &dd, 1);
                if (dd.n && dd.p[dd.n - 1] != '*')
                    sa(&dd, " ");
                if (vqual) {
                    sa(&dd, vqual);
                    sa(&dd, "__");
                }
                sa(&dd, vn);
                while (is("[")) {
                    int depth = 0;
                    do {
                        if (is("[")) depth++;
                        if (is("]")) depth--;
                        sa(&dd, tk());
                        pos++;
                    } while (depth > 0 && tkk() != TEOF);
                }
                sa(&d, sstr(&dd));
                if (accept("=")) {
                    Ex in = expr_until(FL_COMMA);
                    sa(&d, " = ");
                    sa(&d, sstr(&in.s));
                }
                if (accept(",")) {
                    sa(&d, ", ");
                    {
                        /* the C declarator list repeats the pointer stars per declarator */
                    }
                    continue;
                }
                expect(";");
                break;
            }
            out(sstr(&d));
            out(";\n");
        }
    }
}

static void top(void)
{
    while (pos < nt) {
        const char *t = tk();
        int k = tkk();
        if (k == TPP) {
            out(t);
            out("\n");
            pos++;
            continue;
        }
        if (k == TPUN && !strcmp(t, ";")) {
            pos++;
            continue;
        }
        if (k == TPUN && !strcmp(t, "}")) {
            if (extern_c_depth > 0 && brace_depth == 0) {
                extern_c_depth--;
                pos++;
                continue;
            }
            fatal("unexpected '}'", 0);
        }
        if (k == TID) {
            if (!strcmp(t, "extern") && tkkn(1) == TSTR && !strcmp(tkn(1), "\"C\"")) {
                pos += 2;
                if (accept("{"))
                    extern_c_depth++;
                continue;
            }
            if (!strcmp(t, "using")) {
                skip_balanced_to_semicolon(0);
                continue;
            }
            if (!strcmp(t, "template") || !strcmp(t, "namespace") || !strcmp(t, "operator"))
                fatal("not supported by sh4cpp:", t);
            if (!strcmp(t, "typedef")) {
                Str td = { 0, 0, 0 };
                const char *last = 0;
                int depth = 0, i;
                for (i = pos; i < nt && !(depth == 0 && !strcmp(T[i].s, ";") && T[i].k == TPUN); i++) {
                    if (T[i].k == TPUN && (!strcmp(T[i].s, "(") || !strcmp(T[i].s, "{"))) depth++;
                    if (T[i].k == TPUN && (!strcmp(T[i].s, ")") || !strcmp(T[i].s, "}"))) depth--;
                    if (T[i].k == TID && depth == 0)
                        last = T[i].s;
                    if (T[i].k == TID && depth == 1 && i > 0 && !strcmp(T[i - 1].s, "*") && i + 1 < nt && !strcmp(T[i + 1].s, ")"))
                        last = T[i].s;
                }
                for (i = pos; i < nt && !(T[i].k == TPUN && !strcmp(T[i].s, ";") && 0); i++) {
                    sa(&td, T[i].s);
                    sa(&td, " ");
                    if (T[i].k == TPUN && !strcmp(T[i].s, ";") && 1) {
                        int d2 = 0, j;
                        for (j = pos; j <= i; j++) {
                            if (T[j].k == TPUN && (!strcmp(T[j].s, "{") || !strcmp(T[j].s, "("))) d2++;
                            if (T[j].k == TPUN && (!strcmp(T[j].s, "}") || !strcmp(T[j].s, ")"))) d2--;
                        }
                        if (d2 == 0)
                            break;
                    }
                }
                pos = i + 1;
                if (last)
                    add_typedef(last);
                out(sstr(&td));
                out("\n");
                continue;
            }
            if (!strcmp(t, "enum")) {
                Str e = { 0, 0, 0 };
                char tag[48] = "";
                int has_body = 0;
                if (tkkn(1) == TID && !isn(1, "{")) {
                    strncpy(tag, tkn(1), 47);
                    tag[47] = 0;
                }
                if (isn(1, "{") || isn(2, "{"))
                    has_body = 1;
                if (has_body) {
                    int depth = 0;
                    while (tkk() != TEOF) {
                        if (is("{")) depth++;
                        if (is("}")) depth--;
                        sa(&e, tk());
                        sa(&e, " ");
                        pos++;
                        if (depth == 0 && is("}") == 0 && T[pos - 1].k == TPUN && !strcmp(T[pos - 1].s, "}"))
                            break;
                    }
                    if (tag[0]) {
                        if (nenums < 64)
                            enums[nenums++] = sdup(tag);
                    }
                    /* declarators after the closing brace are not supported; ';' follows */
                    if (accept(";")) {
                        out(sstr(&e));
                        out(";\n");
                        if (tag[0]) {
                            out("typedef enum ");
                            out(tag);
                            out(" ");
                            out(tag);
                            out(";\n");
                        }
                        continue;
                    }
                    out(sstr(&e));
                    continue;
                }
            }
            if ((!strcmp(t, "class") || !strcmp(t, "struct") || !strcmp(t, "union")) && tkkn(1) == TID && (isn(2, "{") || isn(2, ":") || isn(2, ";"))) {
                class_def();
                continue;
            }
        }
        top_declaration();
    }
}

/* Words that ask nothing of the SH4: line marks inside declarations, __declspec(...), exception lists */
static void drop_noise_tokens(void)
{
    int from, to = 0, depth;
    for (from = 0; from < nt; from++) {
        const char *w = T[from].s;
        if (T[from].k == TPP && !strncmp(w, "#line", 5))
            continue;
        if (T[from].k == TID && (!strcmp(w, "explicit") || !strcmp(w, "mutable") || !strcmp(w, "__import") || !strcmp(w, "_import") || !strcmp(w, "__rtti")))
            continue;
        if (T[from].k == TID && from + 1 < nt && T[from + 1].s[0] == '(' &&
            (!strcmp(w, "__declspec") || (!strcmp(w, "throw") && to && (!strcmp(T[to - 1].s, ")") || !strcmp(T[to - 1].s, "const"))))) {
            for (depth = 0, from++; from < nt; from++)
                if (T[from].s[0] == '(' && T[from].k == TPUN)
                    depth++;
                else if (T[from].s[0] == ')' && T[from].k == TPUN && !--depth)
                    break;
            continue;
        }
        T[to++] = T[from];
    }
    nt = to;
}
static void prescan(void)
{
    int i, j;
    /* a leading "::name" (global scope) means the same as "name" here: drop the bare ::, but keep "Class::name" */
    for (i = 0, j = 0; i < nt; i++) {
        if (T[i].k == TPUN && !strcmp(T[i].s, "::") && (i == 0 || T[i - 1].k != TID || !strcmp(T[i - 1].s, "return") || !strcmp(T[i - 1].s, "case")))
            continue;
        T[j++] = T[i];
    }
    nt = j;
    for (i = 1; i + 1 < nt; i++)
        if (T[i].k == TID && (!strcmp(T[i].s, "true") || !strcmp(T[i].s, "false")) && (!strcmp(T[i - 1].s, ",") || !strcmp(T[i - 1].s, "{")) && T[i - 1].k == TPUN && (!strcmp(T[i + 1].s, ",") || !strcmp(T[i + 1].s, "}") || !strcmp(T[i + 1].s, "=")))
            user_bool = 1;
    for (i = 0; i + 1 < nt; i++)
        if (T[i].k == TID && !strcmp(T[i].s, "bool") && i + 1 < nt && T[i + 1].k == TID) {
            /* a typedef'd bool is the user's business */
            if (i > 0 && !strcmp(T[i - 1].s, "typedef"))
                user_bool = 1;
        }
}

int main(int argc, char **argv)
{
    const char *in = 0, *outpath = 0;
    int i;
    FILE *f;
    char *rspv[64];
    if (argc == 2 && argv[1][0] == '@') {                  /* response file: one argument per line, quotes optional */
        char line[300];
        FILE *rf = fopen(argv[1] + 1, "rb");
        int n = 1;
        rspv[0] = argv[0];
        if (!rf) { fprintf(stderr, "sh4cpp: cannot open %s\n", argv[1] + 1); return 2; }
        while (n < 63 && fgets(line, sizeof line, rf)) {
            int l = (int)strlen(line);
            char *a = line;
            while (l > 0 && (line[l - 1] == '\n' || line[l - 1] == '\r' || line[l - 1] == ' ')) line[--l] = 0;
            if (l >= 2 && a[0] == '"' && a[l - 1] == '"') { a[l - 1] = 0; a++; }
            if (*a) rspv[n++] = sdup(a);
        }
        fclose(rf);
        rspv[n] = 0;
        argc = n;
        argv = rspv;
    }
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-E") && i + 1 < argc) {            /* diagnostics to a file (the IDEs show it) */
            if (!freopen(argv[i + 1], "w", stderr)) return 2;
            i++;
            continue;
        }
        if (!strncmp(argv[i], "-I", 2)) {
            if (argv[i][2])
                include_dirs[ninc++] = argv[i] + 2;
            else if (i + 1 < argc)
                include_dirs[ninc++] = argv[++i];
        } else if (!strcmp(argv[i], "-o") && i + 1 < argc)
            outpath = argv[++i];
        else
            in = argv[i];
    }
    if (!in) {
        fprintf(stderr, "usage: sh4cpp [-Idir] input.cpp [-o output.c]\n");
        return 2;
    }
    if (nseen < 128)
        seen_files[nseen++] = sdup(in);
    lex_file(in);
    addtok(TEOF, "", 0);
    nt--; /* the EOF token is a sentinel past the end */
    drop_noise_tokens();
    prescan();
    pos = 0;
    sa(&pre, "");
    top();
    f = outpath ? fopen(outpath, "w") : stdout;
    if (!f) {
        fprintf(stderr, "sh4cpp: cannot write %s\n", outpath);
        return 1;
    }
    fprintf(f, "/* generated by sh4cpp from %s */\n", in);
    if (uses_alloc)
        fprintf(f, "#include <stdlib.h>\n");
    fputs(sstr(&pre), f);
    if (outpath)
        fclose(f);
    return 0;
}
