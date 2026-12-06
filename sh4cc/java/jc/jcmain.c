/* jcmain.c: the sh4jc driver.   sh4jc [-cp path] [-d dir] [-version] File.java ...  */
#include "jc2.h"
#ifdef __SH4CC__
#include <dir.h>
#define MKDIR(p) mkdir(p)
#elif defined(_WIN32)
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#include <sys/stat.h>
#include <sys/types.h>
#define MKDIR(p) mkdir(p, 0777)
#endif

void jc_finish_class(OutClass *o);
extern const char *jc_file;
extern int jc_bail;

#define MAXSRC 600
static Cls *src_classes[MAXSRC];
static int nsrc;

/* file names may be upper-case only (Neptune volumes are case-folding): compare the .java name ignoring case */
static int same_name(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) {
        int x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x += 32;
        if (y >= 'A' && y <= 'Z') y += 32;
        if (x != y) return 0;
    }
    return *a == *b;
}

static char *read_source(const char *path, int *len)
{
    FILE *f = fopen(path, "rb");
    int n, got, off = 0;
    char *b;
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    n = (int)ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 0) { fclose(f); return 0; }
    b = (char *)malloc(n + 2);
    if (!b) { fclose(f); return 0; }
    got = (int)fread(b, 1, n, f);
    fclose(f);
    b[got] = 0;
    if (got > 0 && memchr(b, 0, got)) { free(b); fprintf(jc_err, "%s: error: file contains NUL bytes\n", path); return 0; }
    if (got >= 3 && (unsigned char)b[0] == 0xEF && (unsigned char)b[1] == 0xBB && (unsigned char)b[2] == 0xBF) off = 3;
    *len = got - off;
    if (off) memmove(b, b + off, got - off + 1);
    return b;
}
static char *base_of(const char *p)
{
    const char *s = strrchr(p, '/'), *b = strrchr(p, '\\');
    if (b && (!s || b > s)) s = b;
    return (char *)(s ? s + 1 : p);
}
Cls *jc_import_class(const char *dotted);
static void fix_unit(Cls *c, Node *u, const char *pkg)
{
    Cls *m;
    c->unit = u; c->pkg = (char *)pkg;
    for (m = c->members; m; m = m->nextmember) fix_unit(m, u, pkg);
}
static void check_imports(Node *u)
{
    Node *im;
    for (im = u->a; im; im = im->next) {
        char buf[400];
        int i;
        if (im->flags) {                                          /* import static a.b.C.m  /  a.b.C.* */
            char sb[400];
            char *dot;
            strncpy(sb, im->name, 390); sb[390] = 0;
            if (!im->op && (dot = strrchr(sb, '.'))) *dot = 0;
            if (!jc_import_class(sb)) jc_error(im->line, "cannot find symbol: class %s (static import)", sb);
            continue;
        }
        if (im->op) continue;
        strncpy(buf, im->name, 390); buf[390] = 0;
        for (i = 0; buf[i]; i++) if (buf[i] == '.') buf[i] = '/';
        {
            Cls *c = cls_lookup_loaded(buf);
            if (!c) {                                           /* nested: a/b/C/D -> a/b/C$D */
                int k;
                char t[400];
                strcpy(t, buf);
                for (k = (int)strlen(t) - 1; k >= 0 && !c; k--) if (t[k] == '/') { t[k] = '$'; c = cls_find(t); }
                if (!c) c = cls_find(buf);
            }
            if (!c) jc_error(im->line, "cannot find symbol: class %s (import)", im->name);
        }
    }
}
static int register_unit(Node *u, const char *fname)
{
    Node *d;
    char *pkg = u->name ? jc_strdup(u->name) : jc_strdup("");
    int i;
    for (i = 0; pkg[i]; i++) if (pkg[i] == '.') pkg[i] = '/';
    u->cstr = (char *)fname;
    for (d = u->b; d; d = d->next) {
        char *internal = pkg[0] ? jc_fmt("%s/%s", pkg, d->name) : d->name;
        Cls *c;
        if (cls_lookup_loaded(internal) && cls_lookup_loaded(internal)->fromsrc) { jc_error(d->line, "duplicate class: %s", internal); continue; }
        if ((d->flags & M_PUBLIC)) {
            char want[300];
            sprintf(want, "%s.java", d->name);
            if (!same_name(base_of(fname), want)) jc_error(d->line, "class %s is public, should be declared in a file named %s", d->name, want);
        }
        c = cls_new_source(internal, d, 0);
        fix_unit(c, u, pkg);
        if (nsrc < MAXSRC) src_classes[nsrc++] = c; else jc_error(0, "too many classes");
    }
    return 1;
}
static void ensure_dirs(const char *path)
{
    char buf[400];
    int i;
    strncpy(buf, path, 390); buf[390] = 0;
    for (i = 1; buf[i]; i++) if (buf[i] == '/' || buf[i] == '\\') { char c = buf[i]; buf[i] = 0; MKDIR(buf); buf[i] = c; }
}
static int write_outputs(const char *outdir)
{
    OutClass *o;
    int nw = 0;
    for (o = jc_outs; o; o = o->next) {
        Buf b;
        char path[500];
        FILE *f;
        jc_finish_class(o);
        b.b = 0; b.len = b.cap = 0;
        oc_write(o, &b, o->cls);
        if (jc_errors()) return 0;
        sprintf(path, "%s%s%s.class", outdir, outdir[0] && outdir[strlen(outdir) - 1] != '/' && outdir[strlen(outdir) - 1] != '\\' ? "/" : "", o->cls->name);
        ensure_dirs(path);
        f = fopen(path, "wb");
        if (!f) { fprintf(jc_err, "sh4jc: cannot write %s\n", path); return 0; }
        fwrite(b.b, 1, b.len, f);
        fclose(f);
        free(b.b);
        nw++;
    }
    return 1;
}


/* @file: one argument per line (surrounding double quotes removed), as the other Neptune tools take them */
static char **expand_args(int *pargc, char **argv)
{
    int argc = *pargc, i, n = 0, cap = argc + 64;
    char **out = (char **)malloc(sizeof(char *) * cap);
    if (!out) return 0;
    for (i = 0; i < argc; i++) {
        if (i > 0 && argv[i][0] == '@' && argv[i][1]) {
            FILE *f = fopen(argv[i] + 1, "rb");
            char line[300];
            if (!f) { fprintf(jc_err, "sh4jc: cannot open response file %s\n", argv[i] + 1); free(out); return 0; }
            while (fgets(line, sizeof line, f)) {
                int l = (int)strlen(line);
                char *a;
                while (l > 0 && (line[l - 1] == '\n' || line[l - 1] == '\r' || line[l - 1] == ' ')) line[--l] = 0;
                a = line;
                if (l >= 2 && a[0] == '"' && a[l - 1] == '"') { a[l - 1] = 0; a++; }
                if (!*a) continue;
                if (n + 1 >= cap) { cap *= 2; out = (char **)realloc(out, sizeof(char *) * cap); if (!out) return 0; }
                out[n++] = jc_strdup(a);
            }
            fclose(f);
        } else {
            if (n + 1 >= cap) { cap *= 2; out = (char **)realloc(out, sizeof(char *) * cap); if (!out) return 0; }
            out[n++] = argv[i];
        }
    }
    out[n] = 0;
    *pargc = n;
    return out;
}
int sh4jc_main(int argc, char **argv)
{
    const char *cp = ".", *outdir = "";
    char *files[400];
    int nf = 0, i, nunits = 0;
    JVM *vm;
    Node *units[400];
    argv = expand_args(&argc, argv);
    if (!argv) return 2;
    for (i = 1; i < argc; i++) {
        char *a = argv[i];
        if (a[0] == '-') {
            if ((!strcmp(a, "-cp") || !strcmp(a, "-classpath") || !strcmp(a, "--class-path")) && i + 1 < argc) cp = argv[++i];
            else if (!strcmp(a, "-d") && i + 1 < argc) outdir = argv[++i];
            else if ((!strcmp(a, "-source") || !strcmp(a, "-target") || !strcmp(a, "-encoding") || !strcmp(a, "--release") || !strcmp(a, "-sourcepath")) && i + 1 < argc) i++;
            else if (!strcmp(a, "-E") && i + 1 < argc) { jc_errfp = fopen(argv[++i], "wb"); }
            else if (!strcmp(a, "-version") || !strcmp(a, "--version")) { printf("sh4jc 1.0 (Java 1.3-1.7 source, class file version 49)\n"); return 0; }
            else if (!strcmp(a, "-g") || !strcmp(a, "-nowarn") || !strcmp(a, "-verbose") || !strncmp(a, "-g:", 3) || !strncmp(a, "-X", 2) || !strcmp(a, "-deprecation")) ;
            else { fprintf(jc_err, "sh4jc: unknown option %s\n", a); return 2; }
        } else if (nf < 400) files[nf++] = a;
    }
    if (!nf) { fprintf(jc_err, "usage: sh4jc [-cp path] [-d outdir] File.java ...\n"); return 2; }
    vm = vm_new(0);
    if (!vm) { fprintf(jc_err, "sh4jc: out of memory\n"); return 2; }
    {
        const char *lib = getenv("SH4JVM_LIB");
#ifdef SH4JVM_DEFLIB
        if (!lib || !*lib) lib = SH4JVM_DEFLIB;
#endif
        char *p = (char *)malloc(strlen(cp) + (lib ? strlen(lib) : 0) + 4);
        strcpy(p, cp);
        if (lib && *lib) { strcat(p, ";"); strcat(p, lib); }
        vm->classpath = p;
    }
    cls_init(vm);
    for (i = 0; i < nf; i++) {
        int len, ntok;
        char *src = read_source(files[i], &len);
        Tok *toks;
        Node *u;
        jc_file = files[i];
        if (!src) { fprintf(jc_err, "sh4jc: cannot read %s\n", files[i]); return 2; }
        toks = jc_lex(src, len, &ntok);
        if (!toks) continue;
        u = jc_parse(toks, ntok, src);
        if (!u) continue;
        if (nunits < 400) units[nunits++] = u;
        register_unit(u, files[i]);
    }
    if (jc_errors()) goto fail;
    for (i = 0; i < nunits; i++) { jc_file = (const char *)units[i]->cstr; check_imports(units[i]); }
    compile_all(src_classes, nsrc);
    if (jc_errors()) goto fail;
    if (!write_outputs(outdir)) goto fail;
    if (jc_errfp) fclose(jc_errfp);
    return 0;
fail:
    fprintf(jc_err, "%d error%s\n", jc_errors(), jc_errors() == 1 ? "" : "s");
    if (jc_errfp) fclose(jc_errfp);
    return 1;
}
#ifndef SH4JC_NOMAIN
int main(int argc, char **argv) { return sh4jc_main(argc, argv); }
#endif
