/* jlib.c: the built-in class library: java.lang core, boxing, strings, System.out.  Everything here is native C; the
 * rest of the class library (collections, java.io readers) is Java source compiled to .class files (java/lib). */
#include "jvm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef J_NOMATH
#include <math.h>
#endif
#include <time.h>
#ifndef J_NOMATH
#endif

#define NS 1          /* native flag: static */
#define NA 2          /* native flag: abstract (interface method, no code) */
#define NVA 4         /* native flag: varargs (ACC_VARARGS) */

typedef struct NatDef { const char *cls, *name, *desc; NativeFn fn; int flags; } NatDef;
typedef struct ClsDef {
    const char *name, *super, *ifaces;
    int extra;                    /* instance slots added to the superclass's */
    const char *refs;             /* which of those slots hold references, e.g. "10" */
    int flags;
    const char *statics;          /* "name:desc,name:desc" */
} ClsDef;

#define SLEN(h) vm_string_len(vm, h)
#define SCH(h) vm_string_chars(vm, h)
#define OBJ(h) H(vm, h)

static char *jstr(JVM *vm, int h)                     /* malloc'd UTF-8 copy of a String; caller frees */
{
    int n = vm_string_len(vm, h) * 3 + 8;
    char *b = (char *)malloc(n);
    if (b) vm_string_utf8(vm, h, b, n);
    return b;
}
static JClass *K(JVM *vm, const char *n) { return vm_find_class(vm, n); }

/* ---------------------------------------------------------------- number formatting */
static int fmt_int(char *out, int v)
{
    char t[16];
    int n = 0, k = 0;
    unsigned u = v < 0 ? 0u - (unsigned)v : (unsigned)v;
    if (v < 0) out[k++] = '-';
    do { t[n++] = (char)('0' + u % 10); u /= 10; } while (u);
    while (n) out[k++] = t[--n];
    out[k] = 0;
    return k;
}
static int fmt_long(char *out, int *v)
{
    int x[2], ten[2], q[2], r[2], k = 0, n = 0, neg = v[0] < 0;
    char t[24];
    x[0] = v[0]; x[1] = v[1];
    ten[0] = 0; ten[1] = 10;
    if (neg) { out[k++] = '-'; if (x[0] == (int)0x80000000 && x[1] == 0) { strcpy(out + k, "9223372036854775808"); return k + 19; } l_neg(x); }
    if (x[0] == 0 && x[1] == 0) { out[k++] = '0'; out[k] = 0; return k; }
    while (x[0] != 0 || x[1] != 0) {
        q[0] = x[0]; q[1] = x[1]; r[0] = x[0]; r[1] = x[1];
        l_div(q, ten);
        l_rem(r, ten);
        t[n++] = (char)('0' + r[1]);
        x[0] = q[0]; x[1] = q[1];
    }
    while (n) out[k++] = t[--n];
    out[k] = 0;
    return k;
}
static int fmt_radix(char *out, unsigned v, int shift)       /* hex / octal / binary of the unsigned value */
{
    char t[40];
    int n = 0, k = 0, mask = (1 << shift) - 1;
    do { t[n++] = "0123456789abcdef"[v & mask]; v >>= shift; } while (v);
    while (n) out[k++] = t[--n];
    out[k] = 0;
    return k;
}
static int ret_str(JVM *vm, int *a, const char *s) { int h = vm_new_string(vm, s); a[0] = h; return h; }

/* ---------------------------------------------------------------- Object, Class */
static void n_nop(JVM *vm, int *a) { }
static void n_obj_init(JVM *vm, int *a) { }
static void n_obj_hash(JVM *vm, int *a) { a[0] = (int)((unsigned)a[0] * 0x9E3779B1u >> 1); }
static void n_obj_equals(JVM *vm, int *a) { a[0] = a[0] == a[1]; }
static void class_name_dots(JClass *c, char *out)
{
    int i;
    if (c->name[0] == '[') {
        strcpy(out, c->name);
    } else strcpy(out, c->name);
    for (i = 0; out[i]; i++) if (out[i] == '/') out[i] = '.';
}
int vm_class_mirror(JVM *vm, JClass *c)
{
    int h, i;
    if (c->mirror) return c->mirror;
    h = vm_new_object(vm, vm->c_class);
    if (!h) return 0;
    for (i = 0; i < vm->nclasses; i++) if (vm->classes[i] == c) break;
    H(vm, h)->d[0] = i + 1;
    c->mirror = h;
    return h;
}
static JClass *mirror_class(JVM *vm, int h)
{
    Obj *o = H(vm, h);
    int i;
    if (!o) return 0;
    i = o->d[0] - 1;
    return (i >= 0 && i < vm->nclasses) ? vm->classes[i] : 0;
}
static void n_obj_getclass(JVM *vm, int *a)
{
    Obj *o = OBJ(a[0]);
    a[0] = vm_class_mirror(vm, o->cls);
}
static void n_obj_tostring(JVM *vm, int *a)
{
    char b[300], n[260];
    Obj *o = OBJ(a[0]);
    class_name_dots(o->cls, n);
    sprintf(b, "%s@%x", n, (unsigned)((unsigned)a[0] * 0x9E3779B1u >> 1));
    ret_str(vm, a, b);
}
static void n_obj_clone(JVM *vm, int *a)
{
    Obj *o = OBJ(a[0]), *c;
    int h;
    if (o->len < 0 && !vm_is_subclass(o->cls, K(vm, "java/lang/Cloneable"))) {
        vm_throw(vm, "java/lang/CloneNotSupportedException", o->cls->name);
        return;
    }
    h = o->len >= 0 ? vm_new_array(vm, o->cls, o->len) : vm_new_object(vm, o->cls);
    if (!h) return;
    o = OBJ(a[0]);
    c = OBJ(h);
    memcpy(c->d, o->d, OSIZE(o));
    a[0] = h;
}
static void n_cls_getname(JVM *vm, int *a)
{
    char n[300];
    JClass *c = mirror_class(vm, a[0]);
    class_name_dots(c, n);
    ret_str(vm, a, n);
}
static void n_cls_tostring(JVM *vm, int *a)
{
    char n[300], b[320];
    JClass *c = mirror_class(vm, a[0]);
    class_name_dots(c, n);
    if (!c->super && !c->data && (c->flags & ACC_ABSTRACT) && c->etype && c->name[0] != '[') strcpy(b, n);
    else sprintf(b, "%s %s", (c->flags & ACC_INTERFACE) ? "interface" : "class", n);
    ret_str(vm, a, b);
}
static void n_cls_simplename(JVM *vm, int *a)
{
    char n[300], out[320];
    char *p;
    int dims = 0, i;
    JClass *c = mirror_class(vm, a[0]);
    class_name_dots(c, n);
    if (c->name[0] == '[') {
        const char *q = c->name;
        while (*q == '[') { dims++; q++; }
        if (*q == 'L') { strncpy(n, q + 1, sizeof n - 1); n[sizeof n - 1] = 0; n[strlen(n) - 1] = 0; for (i = 0; n[i]; i++) if (n[i] == '/') n[i] = '.'; }
        else { static const char *pn[] = { "B", "byte", "C", "char", "D", "double", "F", "float", "I", "int", "J", "long", "S", "short", "Z", "boolean", 0 }; n[0] = 0; for (i = 0; pn[i]; i += 2) if (pn[i][0] == *q) strcpy(n, pn[i + 1]); }
    }
    p = strrchr(n, '.');
    p = p ? p + 1 : n;
    {
        char *d = strrchr(p, '$');
        if (d) p = d + 1;
    }
    strcpy(out, p);
    while (dims--) strcat(out, "[]");
    ret_str(vm, a, out);
}
static void n_cls_assert(JVM *vm, int *a) { a[0] = 0; }
static void n_cls_isinterface(JVM *vm, int *a) { a[0] = (mirror_class(vm, a[0])->flags & ACC_INTERFACE) != 0; }
static void n_cls_isarray(JVM *vm, int *a) { a[0] = mirror_class(vm, a[0])->name[0] == '['; }
static void n_cls_isinstance(JVM *vm, int *a)
{
    JClass *c = mirror_class(vm, a[0]);
    Obj *o = OBJ(a[1]);
    a[0] = o && vm_is_subclass(o->cls, c);
}
static void n_cls_getsuper(JVM *vm, int *a)
{
    JClass *c = mirror_class(vm, a[0]);
    a[0] = c->super ? vm_class_mirror(vm, c->super) : 0;
}
static void n_cls_forname(JVM *vm, int *a)
{
    char *n = jstr(vm, a[0]);
    JClass *c;
    int i;
    for (i = 0; n[i]; i++) if (n[i] == '.') n[i] = '/';
    c = vm_find_class(vm, n);
    if (!c) { free(n); if (vm->exc) { Obj *e = OBJ(vm->exc); (void)e; } vm->exc = 0; vm_throw(vm, "java/lang/ClassNotFoundException", n); return; }
    free(n);
    if (!vm_ensure_init(vm, c)) return;
    a[0] = vm_class_mirror(vm, c);
}
static void n_cls_newinstance(JVM *vm, int *a)
{
    JClass *c = mirror_class(vm, a[0]);
    JMethod *m = vm_find_declared(c, "<init>", "()V");
    int h, args[2];
    if (!m) { vm_throw(vm, "java/lang/InstantiationException", c->name); return; }
    if (!vm_ensure_init(vm, c)) return;
    h = vm_new_object(vm, c);
    if (!h) return;
    vm_pin(vm, h);
    args[0] = h;
    if (!vm_call(vm, m, args, 1)) { vm_unpin(vm, 1); return; }
    vm_unpin(vm, 1);
    a[0] = h;
}

/* ---------------------------------------------------------------- Strings */
static int new_chars(JVM *vm, const unsigned short *c, int n) { return vm_new_string_chars(vm, c, n); }
static void n_str_init(JVM *vm, int *a)             /* ()V */
{
    JClass *ac = vm_array_class(vm, "[C");
    int arr = vm_new_array(vm, ac, 0);
    if (arr) OBJ(a[0])->d[0] = arr;
}
static void copy_into(JVM *vm, int self, const unsigned short *c, int n)
{
    JClass *ac = vm_array_class(vm, "[C");
    int arr = vm_new_array(vm, ac, n);
    if (!arr) return;
    if (n) memcpy(OBJ(arr)->d, c, n * 2);
    OBJ(self)->d[0] = arr;
}
static void n_str_init_str(JVM *vm, int *a)
{
    if (!OBJ(a[1])) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    copy_into(vm, a[0], SCH(a[1]), SLEN(a[1]));
}
static void n_str_init_chars(JVM *vm, int *a)
{
    Obj *c = OBJ(a[1]);
    if (!c) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    copy_into(vm, a[0], (unsigned short *)c->d, c->len);
}
static void n_str_init_chars3(JVM *vm, int *a)
{
    Obj *c = OBJ(a[1]);
    if (!c) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    if (a[2] < 0 || a[3] < 0 || a[2] + a[3] > c->len) { vm_throw(vm, "java/lang/StringIndexOutOfBoundsException", "offset/count out of range"); return; }
    copy_into(vm, a[0], (unsigned short *)c->d + a[2], a[3]);
}
static void bytes_to_str(JVM *vm, int self, Obj *b, int off, int n)
{
    unsigned short *t = (unsigned short *)malloc(n * 2 + 2);
    int i, k = 0;
    const unsigned char *p = (const unsigned char *)b->d + off;
    if (!t) return;
    for (i = 0; i < n; ) {                                  /* UTF-8 decode, bad bytes pass through as Latin-1 */
        unsigned c = p[i++];
        if (c < 0x80) t[k++] = (unsigned short)c;
        else if ((c & 0xE0) == 0xC0 && i < n && (p[i] & 0xC0) == 0x80) { t[k++] = (unsigned short)(((c & 31) << 6) | (p[i] & 63)); i++; }
        else if ((c & 0xF0) == 0xE0 && i + 1 < n && (p[i] & 0xC0) == 0x80 && (p[i + 1] & 0xC0) == 0x80) { t[k++] = (unsigned short)(((c & 15) << 12) | ((p[i] & 63) << 6) | (p[i + 1] & 63)); i += 2; }
        else t[k++] = (unsigned short)c;
    }
    copy_into(vm, self, t, k);
    free(t);
}
static void n_str_init_bytes(JVM *vm, int *a)
{
    Obj *b = OBJ(a[1]);
    if (!b) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    bytes_to_str(vm, a[0], b, 0, b->len);
}
static void n_str_init_bytes3(JVM *vm, int *a)
{
    Obj *b = OBJ(a[1]);
    if (!b) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    if (a[2] < 0 || a[3] < 0 || a[2] + a[3] > b->len) { vm_throw(vm, "java/lang/StringIndexOutOfBoundsException", "offset/length out of range"); return; }
    bytes_to_str(vm, a[0], b, a[2], a[3]);
}
static void n_str_length(JVM *vm, int *a) { a[0] = SLEN(a[0]); }
static void n_str_isempty(JVM *vm, int *a) { a[0] = SLEN(a[0]) == 0; }
static void n_str_charat(JVM *vm, int *a)
{
    int n = SLEN(a[0]);
    if ((unsigned)a[1] >= (unsigned)n) {
        char m[80];
        sprintf(m, "Index %d out of bounds for length %d", a[1], n);
        vm_throw(vm, "java/lang/StringIndexOutOfBoundsException", m);
        return;
    }
    a[0] = SCH(a[0])[a[1]];
}
static void sub_range(JVM *vm, int *a, int b, int e)
{
    int n = SLEN(a[0]);
    if (b < 0 || e > n || b > e) {
        char m[100];
        sprintf(m, "begin %d, end %d, length %d", b, e, n);
        vm_throw(vm, "java/lang/StringIndexOutOfBoundsException", m);
        return;
    }
    if (b == 0 && e == n) return;
    a[0] = new_chars(vm, SCH(a[0]) + b, e - b);
}
static void n_str_substring1(JVM *vm, int *a) { sub_range(vm, a, a[1], SLEN(a[0])); }
static void n_str_substring2(JVM *vm, int *a) { sub_range(vm, a, a[1], a[2]); }
static int index_of(JVM *vm, int s, int ch, int from)
{
    int n = SLEN(s), i;
    unsigned short *c = SCH(s);
    if (from < 0) from = 0;
    for (i = from; i < n; i++) if (c[i] == ch) return i;
    return -1;
}
static int index_of_str(JVM *vm, int s, int t, int from)
{
    int n = SLEN(s), m = SLEN(t), i;
    unsigned short *c = SCH(s), *d = SCH(t);
    if (from < 0) from = 0;
    for (i = from; i + m <= n; i++) if (memcmp(c + i, d, m * 2) == 0) return i;
    return -1;
}
static void n_str_indexof_c(JVM *vm, int *a) { a[0] = index_of(vm, a[0], a[1], 0); }
static void n_str_indexof_c2(JVM *vm, int *a) { a[0] = index_of(vm, a[0], a[1], a[2]); }
static void n_str_indexof_s(JVM *vm, int *a)
{
    if (!OBJ(a[1])) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    a[0] = index_of_str(vm, a[0], a[1], 0);
}
static void n_str_indexof_s2(JVM *vm, int *a)
{
    if (!OBJ(a[1])) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    a[0] = index_of_str(vm, a[0], a[1], a[2]);
}
static void n_str_lastindexof_c(JVM *vm, int *a)
{
    int n = SLEN(a[0]), i;
    unsigned short *c = SCH(a[0]);
    for (i = n - 1; i >= 0; i--) if (c[i] == a[1]) break;
    a[0] = i;
}
static void n_str_lastindexof_s(JVM *vm, int *a)
{
    int n = SLEN(a[0]), m = SLEN(a[1]), i;
    unsigned short *c = SCH(a[0]), *d = SCH(a[1]);
    for (i = n - m; i >= 0; i--) if (memcmp(c + i, d, m * 2) == 0) break;
    a[0] = i;
}
static int str_eq(JVM *vm, int x, int y)
{
    int n = SLEN(x);
    if (n != SLEN(y)) return 0;
    return memcmp(SCH(x), SCH(y), n * 2) == 0;
}
static int is_string(JVM *vm, int h) { Obj *o = OBJ(h); return o && o->cls == vm->c_string; }
static void n_str_equals(JVM *vm, int *a)
{
    if (a[0] == a[1]) { a[0] = 1; return; }
    if (!is_string(vm, a[1])) { a[0] = 0; return; }
    a[0] = str_eq(vm, a[0], a[1]);
}
static unsigned short upc(unsigned short c) { return (c >= 'a' && c <= 'z') ? (unsigned short)(c - 32) : (c >= 0xE0 && c <= 0xFE && c != 0xF7) ? (unsigned short)(c - 32) : c; }
static unsigned short lwc(unsigned short c) { return (c >= 'A' && c <= 'Z') ? (unsigned short)(c + 32) : (c >= 0xC0 && c <= 0xDE && c != 0xD7) ? (unsigned short)(c + 32) : c; }
static void n_str_equalsic(JVM *vm, int *a)
{
    int n, i;
    unsigned short *x, *y;
    if (!OBJ(a[1])) { a[0] = 0; return; }
    n = SLEN(a[0]);
    if (n != SLEN(a[1])) { a[0] = 0; return; }
    x = SCH(a[0]); y = SCH(a[1]);
    for (i = 0; i < n; i++) if (lwc(upc(x[i])) != lwc(upc(y[i]))) { a[0] = 0; return; }
    a[0] = 1;
}
static void n_str_hash(JVM *vm, int *a)
{
    int n = SLEN(a[0]), i, x = 0;
    unsigned short *c = SCH(a[0]);
    for (i = 0; i < n; i++) x = 31 * x + c[i];
    a[0] = x;
}
static int str_cmp(JVM *vm, int x, int y, int ic)
{
    int n = SLEN(x), m = SLEN(y), i, l = n < m ? n : m;
    unsigned short *p = SCH(x), *q = SCH(y);
    for (i = 0; i < l; i++) {
        int c1 = p[i], c2 = q[i];
        if (ic) { c1 = lwc(upc((unsigned short)c1)); c2 = lwc(upc((unsigned short)c2)); }
        if (c1 != c2) return c1 - c2;
    }
    return n - m;
}
static void n_str_compareto(JVM *vm, int *a)
{
    if (!OBJ(a[1])) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    a[0] = str_cmp(vm, a[0], a[1], 0);
}
static void n_str_compareto_obj(JVM *vm, int *a)
{
    if (!OBJ(a[1])) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    if (!is_string(vm, a[1])) { vm_throw(vm, "java/lang/ClassCastException", "not a String"); return; }
    a[0] = str_cmp(vm, a[0], a[1], 0);
}
static void n_str_comparetoic(JVM *vm, int *a) { a[0] = str_cmp(vm, a[0], a[1], 1); }
static int starts_at(JVM *vm, int s, int p, int at)
{
    int n = SLEN(s), m = SLEN(p);
    if (at < 0 || at + m > n) return 0;
    return memcmp(SCH(s) + at, SCH(p), m * 2) == 0;
}
static void n_str_startswith(JVM *vm, int *a)
{
    if (!OBJ(a[1])) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    a[0] = starts_at(vm, a[0], a[1], 0);
}
static void n_str_startswith2(JVM *vm, int *a) { a[0] = starts_at(vm, a[0], a[1], a[2]); }
static void n_str_endswith(JVM *vm, int *a)
{
    if (!OBJ(a[1])) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    a[0] = starts_at(vm, a[0], a[1], SLEN(a[0]) - SLEN(a[1]));
}
/* a CharSequence argument: a String or a StringBuilder/StringBuffer; returns chars and length */
static int cs_chars(JVM *vm, int h, unsigned short **c, int *n)
{
    Obj *o = OBJ(h);
    if (!o) return 0;
    if (o->cls == vm->c_string) { *c = SCH(h); *n = SLEN(h); return 1; }
    if (o->cls->nslots >= 2 && (!strcmp(o->cls->name, "java/lang/StringBuilder") || !strcmp(o->cls->name, "java/lang/StringBuffer"))) {
        Obj *arr = OBJ(o->d[0]);
        *c = arr ? (unsigned short *)arr->d : (unsigned short *)"";
        *n = o->d[1];
        return 1;
    }
    return 0;
}
static void n_str_contains(JVM *vm, int *a)
{
    unsigned short *c; int n, i, m;
    unsigned short *s = SCH(a[0]);
    int sn = SLEN(a[0]);
    if (!cs_chars(vm, a[1], &c, &n)) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    for (i = 0; i + n <= sn; i++) if (memcmp(s + i, c, n * 2) == 0) { a[0] = 1; return; }
    (void)m;
    a[0] = 0;
}
static void n_str_replace_c(JVM *vm, int *a)
{
    int n = SLEN(a[0]), i, changed = 0;
    unsigned short *t, *s = SCH(a[0]);
    t = (unsigned short *)malloc(n * 2 + 2);
    for (i = 0; i < n; i++) { t[i] = s[i] == a[1] ? (unsigned short)a[2] : s[i]; if (s[i] == a[1]) changed = 1; }
    if (changed) a[0] = new_chars(vm, t, n);
    free(t);
}
static void n_str_replace_s(JVM *vm, int *a)
{
    unsigned short *f, *r, *s = SCH(a[0]), *out;
    int fn, rn, n = SLEN(a[0]), i, k = 0, cap;
    if (!cs_chars(vm, a[1], &f, &fn) || !cs_chars(vm, a[2], &r, &rn)) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    cap = n * (rn > 0 && fn > 0 ? (rn / (fn ? fn : 1) + 2) : 2) + rn * (n + 1) + 16;
    out = (unsigned short *)malloc(cap * 2);
    if (!out) return;
    if (fn == 0) {
        for (i = 0; i < n; i++) { memcpy(out + k, r, rn * 2); k += rn; out[k++] = s[i]; }
        memcpy(out + k, r, rn * 2); k += rn;
    } else {
        for (i = 0; i < n; ) {
            if (i + fn <= n && memcmp(s + i, f, fn * 2) == 0) { memcpy(out + k, r, rn * 2); k += rn; i += fn; }
            else out[k++] = s[i++];
        }
    }
    a[0] = new_chars(vm, out, k);
    free(out);
}
static void n_str_toupper(JVM *vm, int *a)
{
    int n = SLEN(a[0]), i;
    unsigned short *t, *s = SCH(a[0]);
    t = (unsigned short *)malloc(n * 2 + 2);
    for (i = 0; i < n; i++) t[i] = upc(s[i]);
    a[0] = new_chars(vm, t, n);
    free(t);
}
static void n_str_tolower(JVM *vm, int *a)
{
    int n = SLEN(a[0]), i;
    unsigned short *t, *s = SCH(a[0]);
    t = (unsigned short *)malloc(n * 2 + 2);
    for (i = 0; i < n; i++) t[i] = lwc(s[i]);
    a[0] = new_chars(vm, t, n);
    free(t);
}
static void n_str_trim(JVM *vm, int *a)
{
    int n = SLEN(a[0]), b = 0, e = n;
    unsigned short *s = SCH(a[0]);
    while (b < e && s[b] <= ' ') b++;
    while (e > b && s[e - 1] <= ' ') e--;
    if (b == 0 && e == n) return;
    a[0] = new_chars(vm, s + b, e - b);
}
static void n_str_concat(JVM *vm, int *a)
{
    int n = SLEN(a[0]), m, h;
    unsigned short *t;
    if (!OBJ(a[1])) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    m = SLEN(a[1]);
    if (m == 0) return;
    t = (unsigned short *)malloc((n + m) * 2 + 2);
    memcpy(t, SCH(a[0]), n * 2);
    memcpy(t + n, SCH(a[1]), m * 2);
    h = new_chars(vm, t, n + m);
    free(t);
    a[0] = h;
}
static void n_str_tochars(JVM *vm, int *a)
{
    int n = SLEN(a[0]), arr;
    arr = vm_new_array(vm, vm_array_class(vm, "[C"), n);
    if (!arr) return;
    if (n) memcpy(OBJ(arr)->d, SCH(a[0]), n * 2);
    a[0] = arr;
}
static void n_str_getbytes(JVM *vm, int *a)
{
    int n = SLEN(a[0]) * 3 + 4, len, arr;
    char *b = (char *)malloc(n);
    len = vm_string_utf8(vm, a[0], b, n);
    arr = vm_new_array(vm, vm_array_class(vm, "[B"), len);
    if (arr) { memcpy(OBJ(arr)->d, b, len); a[0] = arr; }
    free(b);
}
static void n_str_getchars(JVM *vm, int *a)            /* getChars(II[CI)V */
{
    Obj *d = OBJ(a[3]);
    int n = SLEN(a[0]);
    if (!d) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    if (a[1] < 0 || a[2] > n || a[1] > a[2] || a[4] < 0 || a[4] + (a[2] - a[1]) > d->len) { vm_throw(vm, "java/lang/StringIndexOutOfBoundsException", "getChars"); return; }
    memcpy((unsigned short *)d->d + a[4], SCH(a[0]) + a[1], (a[2] - a[1]) * 2);
}
static void n_str_intern(JVM *vm, int *a) { a[0] = vm_intern(vm, a[0]); if (a[0] == 0) return; vm_pin(vm, a[0]); }
static void n_str_tostring(JVM *vm, int *a) { }
static void n_str_subseq(JVM *vm, int *a) { sub_range(vm, a, a[1], a[2]); }
static void n_str_matches(JVM *vm, int *a);
static void n_str_split(JVM *vm, int *a);
static void n_str_format(JVM *vm, int *a);

/* ---------------------------------------------------------------- String.valueOf and friends */
static int obj_to_string(JVM *vm, int h)             /* String.valueOf(Object): 0 with an exception pending */
{
    Obj *o = OBJ(h);
    JMethod *m;
    int args[2];
    if (!o) return vm_intern(vm, vm_new_string(vm, "null"));
    if (o->cls == vm->c_string) return h;
    m = vm_find_method(o->cls, "toString", "()Ljava/lang/String;");
    if (!m) return 0;
    args[0] = h;
    if (!vm_call(vm, m, args, 1)) return 0;
    if (!args[0]) return vm_new_string(vm, "null");
    return args[0];
}
static void n_str_valueof_obj(JVM *vm, int *a) { int s = obj_to_string(vm, a[0]); if (s) a[0] = s; }
static void n_str_valueof_i(JVM *vm, int *a) { char b[16]; fmt_int(b, a[0]); ret_str(vm, a, b); }
static void n_str_valueof_j(JVM *vm, int *a) { char b[32]; fmt_long(b, a); ret_str(vm, a, b); }
static void n_str_valueof_c(JVM *vm, int *a) { unsigned short c = (unsigned short)a[0]; a[0] = new_chars(vm, &c, 1); }
static void n_str_valueof_z(JVM *vm, int *a) { ret_str(vm, a, a[0] ? "true" : "false"); }
static void n_str_valueof_f(JVM *vm, int *a) { char b[40]; fmt_float(a[0], b); ret_str(vm, a, b); }
static void n_str_valueof_d(JVM *vm, int *a) { char b[40]; fmt_double(a, b); ret_str(vm, a, b); }
static void n_str_valueof_chars(JVM *vm, int *a)
{
    Obj *c = OBJ(a[0]);
    if (!c) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    a[0] = new_chars(vm, (unsigned short *)c->d, c->len);
}
static void n_str_valueof_chars3(JVM *vm, int *a)
{
    Obj *c = OBJ(a[0]);
    if (!c) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    if (a[1] < 0 || a[2] < 0 || a[1] + a[2] > c->len) { vm_throw(vm, "java/lang/StringIndexOutOfBoundsException", "offset/count out of range"); return; }
    a[0] = new_chars(vm, (unsigned short *)c->d + a[1], a[2]);
}

/* ---------------------------------------------------------------- StringBuilder / StringBuffer: slots [chars, count] */
static int sb_reserve(JVM *vm, int sb, int extra)
{
    Obj *o = OBJ(sb), *arr = OBJ(o->d[0]);
    int need = o->d[1] + extra, cap = arr ? arr->len : 0;
    if (need <= cap) return 1;
    {
        int nc = cap * 2 + 2, na;
        if (nc < need) nc = need;
        na = vm_new_array(vm, vm_array_class(vm, "[C"), nc);
        if (!na) return 0;
        o = OBJ(sb);
        arr = OBJ(o->d[0]);
        if (arr && o->d[1]) memcpy(OBJ(na)->d, arr->d, o->d[1] * 2);
        o->d[0] = na;
    }
    return 1;
}
static void sb_put(JVM *vm, int sb, const unsigned short *c, int n)
{
    Obj *o;
    if (!sb_reserve(vm, sb, n)) return;
    o = OBJ(sb);
    memcpy((unsigned short *)OBJ(o->d[0])->d + o->d[1], c, n * 2);
    o->d[1] += n;
}
static void sb_puts(JVM *vm, int sb, const char *s)
{
    int n = (int)strlen(s), i;
    unsigned short *t = (unsigned short *)malloc(n * 2 + 2);
    for (i = 0; i < n; i++) t[i] = (unsigned char)s[i];
    sb_put(vm, sb, t, n);
    free(t);
}
static void n_sb_init(JVM *vm, int *a) { OBJ(a[0])->d[0] = vm_new_array(vm, vm_array_class(vm, "[C"), 16); }
static void n_sb_init_i(JVM *vm, int *a)
{
    if (a[1] < 0) { vm_throw(vm, "java/lang/NegativeArraySizeException", 0); return; }
    OBJ(a[0])->d[0] = vm_new_array(vm, vm_array_class(vm, "[C"), a[1]);
}
static void n_sb_init_s(JVM *vm, int *a)
{
    unsigned short *c; int n;
    if (!cs_chars(vm, a[1], &c, &n)) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    OBJ(a[0])->d[0] = vm_new_array(vm, vm_array_class(vm, "[C"), n + 16);
    sb_put(vm, a[0], c, n);
}
static void n_sb_append_s(JVM *vm, int *a)
{
    int self = a[0];
    if (!OBJ(a[1])) { sb_puts(vm, self, "null"); return; }
    sb_put(vm, self, SCH(a[1]), SLEN(a[1]));
}
static void n_sb_append_obj(JVM *vm, int *a)
{
    int self = a[0], s = obj_to_string(vm, a[1]);
    if (!s) return;
    sb_put(vm, self, SCH(s), SLEN(s));
    a[0] = self;
}
static void n_sb_append_cs(JVM *vm, int *a)
{
    unsigned short *c; int n;
    int self = a[0];
    if (!cs_chars(vm, a[1], &c, &n)) { sb_puts(vm, self, "null"); return; }
    sb_put(vm, self, c, n);
}
static void n_sb_append_i(JVM *vm, int *a) { char b[16]; int self = a[0]; fmt_int(b, a[1]); sb_puts(vm, self, b); a[0] = self; }
static void n_sb_append_j(JVM *vm, int *a) { char b[32]; int self = a[0]; fmt_long(b, a + 1); sb_puts(vm, self, b); a[0] = self; }
static void n_sb_append_c(JVM *vm, int *a) { unsigned short c = (unsigned short)a[1]; sb_put(vm, a[0], &c, 1); }
static void n_sb_append_z(JVM *vm, int *a) { sb_puts(vm, a[0], a[1] ? "true" : "false"); }
static void n_sb_append_f(JVM *vm, int *a) { char b[40]; fmt_float(a[1], b); sb_puts(vm, a[0], b); }
static void n_sb_append_d(JVM *vm, int *a) { char b[40]; fmt_double(a + 1, b); sb_puts(vm, a[0], b); }
static void n_sb_append_chars(JVM *vm, int *a)
{
    Obj *c = OBJ(a[1]);
    if (!c) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    sb_put(vm, a[0], (unsigned short *)c->d, c->len);
}
static void n_sb_append_chars3(JVM *vm, int *a)
{
    Obj *c = OBJ(a[1]);
    if (!c) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    if (a[2] < 0 || a[3] < 0 || a[2] + a[3] > c->len) { vm_throw(vm, "java/lang/IndexOutOfBoundsException", "offset/len"); return; }
    sb_put(vm, a[0], (unsigned short *)c->d + a[2], a[3]);
}
static void n_sb_tostring(JVM *vm, int *a)
{
    Obj *o = OBJ(a[0]);
    int n = o->d[1];
    a[0] = new_chars(vm, o->d[0] ? (unsigned short *)OBJ(o->d[0])->d : (unsigned short *)"", n);
}
static void n_sb_length(JVM *vm, int *a) { a[0] = OBJ(a[0])->d[1]; }
static void n_sb_capacity(JVM *vm, int *a) { Obj *arr = OBJ(OBJ(a[0])->d[0]); a[0] = arr ? arr->len : 0; }
static void n_sb_charat(JVM *vm, int *a)
{
    Obj *o = OBJ(a[0]);
    if ((unsigned)a[1] >= (unsigned)o->d[1]) {
        char m[80];
        sprintf(m, "index %d,length %d", a[1], o->d[1]);
        vm_throw(vm, "java/lang/StringIndexOutOfBoundsException", m);
        return;
    }
    a[0] = ((unsigned short *)OBJ(o->d[0])->d)[a[1]];
}
static void n_sb_setcharat(JVM *vm, int *a)
{
    Obj *o = OBJ(a[0]);
    if ((unsigned)a[1] >= (unsigned)o->d[1]) { vm_throw(vm, "java/lang/StringIndexOutOfBoundsException", "index out of range"); return; }
    ((unsigned short *)OBJ(o->d[0])->d)[a[1]] = (unsigned short)a[2];
}
static void n_sb_setlength(JVM *vm, int *a)
{
    Obj *o = OBJ(a[0]);
    int n = a[1], old = o->d[1];
    if (n < 0) { vm_throw(vm, "java/lang/StringIndexOutOfBoundsException", "length < 0"); return; }
    if (n > old) {
        if (!sb_reserve(vm, a[0], n - old)) return;
        o = OBJ(a[0]);
        memset((unsigned short *)OBJ(o->d[0])->d + old, 0, (n - old) * 2);
    }
    o->d[1] = n;
}
static void n_sb_reverse(JVM *vm, int *a)
{
    Obj *o = OBJ(a[0]);
    int n = o->d[1], i;
    unsigned short *c = (unsigned short *)OBJ(o->d[0])->d;
    for (i = 0; i < n / 2; i++) { unsigned short t = c[i]; c[i] = c[n - 1 - i]; c[n - 1 - i] = t; }
}
static void sb_splice(JVM *vm, int sb, int at, int del, const unsigned short *ins, int n)
{
    Obj *o;
    int cnt, tail;
    unsigned short *c;
    if (!sb_reserve(vm, sb, n)) return;
    o = OBJ(sb);
    cnt = o->d[1];
    c = (unsigned short *)OBJ(o->d[0])->d;
    tail = cnt - at - del;
    memmove(c + at + n, c + at + del, tail * 2);
    if (n) memcpy(c + at, ins, n * 2);
    o->d[1] = cnt - del + n;
}
static void n_sb_insert_s(JVM *vm, int *a)
{
    Obj *o = OBJ(a[0]);
    unsigned short *c = (unsigned short *)"n\0u\0l\0l\0"; int n = 4;
    if (a[1] < 0 || a[1] > o->d[1]) { vm_throw(vm, "java/lang/StringIndexOutOfBoundsException", "offset out of range"); return; }
    if (OBJ(a[2])) { c = SCH(a[2]); n = SLEN(a[2]); }
    sb_splice(vm, a[0], a[1], 0, c, n);
}
static void n_sb_insert_obj(JVM *vm, int *a)
{
    int self = a[0], s = obj_to_string(vm, a[2]);
    if (!s) return;
    if (a[1] < 0 || a[1] > OBJ(self)->d[1]) { vm_throw(vm, "java/lang/StringIndexOutOfBoundsException", "offset out of range"); return; }
    sb_splice(vm, self, a[1], 0, SCH(s), SLEN(s));
    a[0] = self;
}
static void n_sb_insert_c(JVM *vm, int *a)
{
    unsigned short c = (unsigned short)a[2];
    if (a[1] < 0 || a[1] > OBJ(a[0])->d[1]) { vm_throw(vm, "java/lang/StringIndexOutOfBoundsException", "offset out of range"); return; }
    sb_splice(vm, a[0], a[1], 0, &c, 1);
}
static void n_sb_insert_i(JVM *vm, int *a)
{
    char b[16];
    unsigned short t[16];
    int n = fmt_int(b, a[2]), i;
    if (a[1] < 0 || a[1] > OBJ(a[0])->d[1]) { vm_throw(vm, "java/lang/StringIndexOutOfBoundsException", "offset out of range"); return; }
    for (i = 0; i < n; i++) t[i] = (unsigned char)b[i];
    sb_splice(vm, a[0], a[1], 0, t, n);
}
static void n_sb_insert_z(JVM *vm, int *a)
{
    unsigned short t[8];
    const char *s = a[2] ? "true" : "false";
    int i, n = (int)strlen(s);
    for (i = 0; i < n; i++) t[i] = (unsigned char)s[i];
    sb_splice(vm, a[0], a[1], 0, t, n);
}
static void n_sb_delete(JVM *vm, int *a)
{
    Obj *o = OBJ(a[0]);
    int n = o->d[1], s = a[1], e = a[2];
    if (e > n) e = n;
    if (s < 0 || s > e) { vm_throw(vm, "java/lang/StringIndexOutOfBoundsException", "delete range"); return; }
    sb_splice(vm, a[0], s, e - s, 0, 0);
}
static void n_sb_deletecharat(JVM *vm, int *a)
{
    Obj *o = OBJ(a[0]);
    if ((unsigned)a[1] >= (unsigned)o->d[1]) { vm_throw(vm, "java/lang/StringIndexOutOfBoundsException", "index out of range"); return; }
    sb_splice(vm, a[0], a[1], 1, 0, 0);
}
static void n_sb_replace(JVM *vm, int *a)
{
    Obj *o = OBJ(a[0]);
    int n = o->d[1], s = a[1], e = a[2];
    if (e > n) e = n;
    if (s < 0 || s > n || s > e) { vm_throw(vm, "java/lang/StringIndexOutOfBoundsException", "replace range"); return; }
    sb_splice(vm, a[0], s, e - s, SCH(a[3]), SLEN(a[3]));
}
static void n_sb_indexof(JVM *vm, int *a)
{
    Obj *o = OBJ(a[0]);
    int n = o->d[1], m = SLEN(a[1]), i;
    unsigned short *c = (unsigned short *)OBJ(o->d[0])->d, *d = SCH(a[1]);
    for (i = 0; i + m <= n; i++) if (memcmp(c + i, d, m * 2) == 0) { a[0] = i; return; }
    a[0] = -1;
}
static void n_sb_substring1(JVM *vm, int *a)
{
    Obj *o = OBJ(a[0]);
    int n = o->d[1];
    if (a[1] < 0 || a[1] > n) { vm_throw(vm, "java/lang/StringIndexOutOfBoundsException", "start out of range"); return; }
    a[0] = new_chars(vm, (unsigned short *)OBJ(o->d[0])->d + a[1], n - a[1]);
}
static void n_sb_substring2(JVM *vm, int *a)
{
    Obj *o = OBJ(a[0]);
    int n = o->d[1];
    if (a[1] < 0 || a[2] > n || a[1] > a[2]) { vm_throw(vm, "java/lang/StringIndexOutOfBoundsException", "range out of bounds"); return; }
    a[0] = new_chars(vm, (unsigned short *)OBJ(o->d[0])->d + a[1], a[2] - a[1]);
}
static void n_sb_ensure(JVM *vm, int *a) { }

/* ---------------------------------------------------------------- boxing: Integer Long Short Byte Character Boolean Float Double */
static int pin_cache[16];
static int box(JVM *vm, const char *cls, int v0, int v1, int wide)
{
    JClass *c = K(vm, cls);
    int h;
    if (!c) return 0;
    h = vm_new_object(vm, c);
    if (!h) return 0;
    OBJ(h)->d[0] = v0;
    if (wide) OBJ(h)->d[1] = v1;
    return h;
}
static int cached_box(JVM *vm, int slot, const char *cls, int v)
{
    JClass *c = K(vm, cls);
    int h, idx = v + 128;
    if (!c) return 0;
    if (c->statics == 0 || idx < 0 || idx > 255) return 0;
    if (!pin_cache[slot]) {
        int arr = vm_new_array(vm, vm_array_class(vm, "[Ljava/lang/Object;"), 256);
        if (!arr) return 0;
        vm_pin(vm, arr);
        pin_cache[slot] = arr;
    }
    h = OBJ(pin_cache[slot])->d[idx];
    if (!h) {
        h = box(vm, cls, v, 0, 0);
        if (!h) return 0;
        OBJ(pin_cache[slot])->d[idx] = h;
    }
    return h;
}
static void n_int_valueof(JVM *vm, int *a)
{
    int h = cached_box(vm, 0, "java/lang/Integer", a[0]);
    if (!h) h = box(vm, "java/lang/Integer", a[0], 0, 0);
    a[0] = h;
}
static void n_int_init(JVM *vm, int *a) { OBJ(a[0])->d[0] = a[1]; }
static void n_int_value(JVM *vm, int *a) { a[0] = OBJ(a[0])->d[0]; }
static void n_int_tolong(JVM *vm, int *a) { int v = OBJ(a[0])->d[0]; l_fromint(a, v); }
static void n_int_todouble(JVM *vm, int *a) { int v = OBJ(a[0])->d[0]; d_fromint(a, v); }
static void n_int_tofloat(JVM *vm, int *a) { a[0] = f_fromint(OBJ(a[0])->d[0]); }
static void n_int_tostring_i(JVM *vm, int *a) { char b[16]; fmt_int(b, a[0]); ret_str(vm, a, b); }
static void n_int_tostring(JVM *vm, int *a) { char b[16]; fmt_int(b, OBJ(a[0])->d[0]); ret_str(vm, a, b); }
static void n_int_tostring_radix(JVM *vm, int *a)
{
    int v = a[0], r = a[1], n = 0, k = 0;
    char t[40], b[40];
    unsigned u;
    if (r < 2 || r > 36) r = 10;
    u = v < 0 ? 0u - (unsigned)v : (unsigned)v;
    if (v < 0) b[k++] = '-';
    do { t[n++] = "0123456789abcdefghijklmnopqrstuvwxyz"[u % r]; u /= r; } while (u);
    while (n) b[k++] = t[--n];
    b[k] = 0;
    ret_str(vm, a, b);
}
static void n_int_tohex(JVM *vm, int *a) { char b[40]; fmt_radix(b, (unsigned)a[0], 4); ret_str(vm, a, b); }
static void n_int_tooct(JVM *vm, int *a) { char b[40]; fmt_radix(b, (unsigned)a[0], 3); ret_str(vm, a, b); }
static void n_int_tobin(JVM *vm, int *a) { char b[40]; fmt_radix(b, (unsigned)a[0], 1); ret_str(vm, a, b); }
static int parse_int(JVM *vm, int sh, int radix, int *out, int islong, int *lout)
{
    char *s;
    int i = 0, neg = 0, d;
    unsigned acc = 0;
    int hi = 0;
    char msg[300];
    if (!OBJ(sh)) { vm_throw(vm, "java/lang/NumberFormatException", "Cannot parse null string"); return 0; }
    s = jstr(vm, sh);
    if (!s) return 0;
    if (s[0] == '-') { neg = 1; i = 1; } else if (s[0] == '+') i = 1;
    if (!s[i]) goto bad;
    {
        int ok = 1, h0 = 0;
        unsigned lo = 0;
        for (; s[i]; i++) {
            char c = s[i];
            d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'z' ? c - 'a' + 10 : c >= 'A' && c <= 'Z' ? c - 'A' + 10 : 99;
            if (d >= radix) { ok = 0; break; }
            if (!islong) {
                if (acc > (0x7fffffffu + (unsigned)neg - (unsigned)d) / (unsigned)radix) { ok = 0; break; }
                acc = acc * radix + d;
            } else {
                int t[2], r2[2], dd[2];
                /* value = value * radix + d in 64 bits, detecting overflow past 2^63 (+1 when negative) */
                t[0] = h0; t[1] = (int)lo; r2[0] = 0; r2[1] = radix; dd[0] = 0; dd[1] = d;
                if ((unsigned)h0 > 0x7fffffffu / (unsigned)radix + 1) { ok = 0; break; }
                l_mul(t, r2);
                l_add(t, dd);
                if (t[0] < 0 && !(neg && t[0] == (int)0x80000000 && t[1] == 0)) { ok = 0; break; }
                h0 = t[0]; lo = (unsigned)t[1];
            }
        }
        hi = h0;
        if (!ok) goto bad;
        if (islong) {
            int v[2];
            v[0] = hi; v[1] = (int)lo;
            if (neg) l_neg(v);
            lout[0] = v[0]; lout[1] = v[1];
        } else *out = neg ? (int)(0u - acc) : (int)acc;
    }
    free(s);
    return 1;
bad:
    if (radix == 10) sprintf(msg, "For input string: \"%.250s\"", s);
    else sprintf(msg, "For input string: \"%.250s\" under radix %d", s, radix);
    free(s);
    vm_throw(vm, "java/lang/NumberFormatException", msg);
    return 0;
}
static void n_int_parse(JVM *vm, int *a) { int v; if (parse_int(vm, a[0], 10, &v, 0, 0)) a[0] = v; }
static void n_int_parse_r(JVM *vm, int *a) { int v; if (parse_int(vm, a[0], a[1], &v, 0, 0)) a[0] = v; }
static void n_int_valueof_s(JVM *vm, int *a)
{
    int v;
    if (!parse_int(vm, a[0], 10, &v, 0, 0)) return;
    a[0] = v;
    n_int_valueof(vm, a);
}
static void n_int_compare(JVM *vm, int *a) { a[0] = a[0] < a[1] ? -1 : a[0] > a[1]; }
static void n_int_compareto(JVM *vm, int *a) { int x = OBJ(a[0])->d[0], y = OBJ(a[1])->d[0]; a[0] = x < y ? -1 : x > y; }
static void n_int_equals(JVM *vm, int *a)
{
    Obj *o = OBJ(a[1]), *s = OBJ(a[0]);
    a[0] = o && o->cls == s->cls && o->d[0] == s->d[0] && (s->cls->nslots < 2 || o->d[1] == s->d[1]);
}
static void n_int_hash(JVM *vm, int *a) { a[0] = OBJ(a[0])->d[0]; }
static void n_int_signum(JVM *vm, int *a) { a[0] = a[0] < 0 ? -1 : a[0] > 0; }
static void n_int_bitcount(JVM *vm, int *a) { unsigned u = (unsigned)a[0]; int n = 0; while (u) { n += u & 1; u >>= 1; } a[0] = n; }
static void n_int_max(JVM *vm, int *a) { if (a[1] > a[0]) a[0] = a[1]; }
static void n_int_min(JVM *vm, int *a) { if (a[1] < a[0]) a[0] = a[1]; }
static void n_int_sum(JVM *vm, int *a) { a[0] = a[0] + a[1]; }

/* Long: slots [hi, lo] */
static void n_long_valueof(JVM *vm, int *a)
{
    int hi = a[0], lo = a[1], h;
    if (hi == (lo >> 31) && lo >= -128 && lo <= 127) { h = cached_box(vm, 1, "java/lang/Long", lo); if (h) { OBJ(h)->d[1] = lo; OBJ(h)->d[0] = hi; a[0] = h; return; } }
    a[0] = box(vm, "java/lang/Long", hi, lo, 1);
}
static void n_long_init(JVM *vm, int *a) { Obj *o = OBJ(a[0]); o->d[0] = a[1]; o->d[1] = a[2]; }
static void n_long_value(JVM *vm, int *a) { Obj *o = OBJ(a[0]); int hi = o->d[0], lo = o->d[1]; a[0] = hi; a[1] = lo; }
static void n_long_toint(JVM *vm, int *a) { a[0] = OBJ(a[0])->d[1]; }
static void n_long_todouble(JVM *vm, int *a) { int l[2]; Obj *o = OBJ(a[0]); l[0] = o->d[0]; l[1] = o->d[1]; d_fromlong(a, l); }
static void n_long_tostring_j(JVM *vm, int *a) { char b[32]; fmt_long(b, a); ret_str(vm, a, b); }
static void n_long_tostring(JVM *vm, int *a) { int l[2]; char b[32]; Obj *o = OBJ(a[0]); l[0] = o->d[0]; l[1] = o->d[1]; fmt_long(b, l); ret_str(vm, a, b); }
static void n_long_parse(JVM *vm, int *a) { int v[2]; if (parse_int(vm, a[0], 10, 0, 1, v)) { a[0] = v[0]; a[1] = v[1]; } }
static void n_long_compare(JVM *vm, int *a) { a[0] = l_cmp(a, a + 2); }
static void n_long_hash(JVM *vm, int *a) { Obj *o = OBJ(a[0]); a[0] = o->d[0] ^ o->d[1]; }
static void n_long_tohex(JVM *vm, int *a)
{
    char b[40];
    if (a[0]) { int n = fmt_radix(b, (unsigned)a[0], 4); char lo[12]; fmt_radix(lo, (unsigned)a[1], 4); { int k = (int)strlen(lo); int p; for (p = 0; p < 8 - k; p++) b[n++] = '0'; strcpy(b + n, lo); } }
    else fmt_radix(b, (unsigned)a[1], 4);
    ret_str(vm, a, b);
}
static void n_long_max(JVM *vm, int *a) { if (l_cmp(a + 2, a) > 0) { a[0] = a[2]; a[1] = a[3]; } }
static void n_long_min(JVM *vm, int *a) { if (l_cmp(a + 2, a) < 0) { a[0] = a[2]; a[1] = a[3]; } }

/* Double: slots [hi, lo]; Float: [bits] */
static void n_dbl_valueof(JVM *vm, int *a) { int hi = a[0], lo = a[1]; a[0] = box(vm, "java/lang/Double", hi, lo, 1); }
static void n_dbl_valueof_s(JVM *vm, int *a)
{
    char *s;
    int v[2];
    if (!OBJ(a[0])) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    s = jstr(vm, a[0]);
    if (!parse_double(s, v)) {
        char m[300];
        sprintf(m, "For input string: \"%.250s\"", s);
        free(s);
        vm_throw(vm, "java/lang/NumberFormatException", m);
        return;
    }
    free(s);
    a[0] = box(vm, "java/lang/Double", v[0], v[1], 1);
}
static void n_dbl_parse(JVM *vm, int *a)
{
    char *s;
    int v[2];
    if (!OBJ(a[0])) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    s = jstr(vm, a[0]);
    if (!parse_double(s, v)) {
        char m[300];
        sprintf(m, "For input string: \"%.250s\"", s);
        free(s);
        vm_throw(vm, "java/lang/NumberFormatException", m);
        return;
    }
    free(s);
    a[0] = v[0]; a[1] = v[1];
}
static void n_dbl_init(JVM *vm, int *a) { Obj *o = OBJ(a[0]); o->d[0] = a[1]; o->d[1] = a[2]; }
static void n_dbl_value(JVM *vm, int *a) { Obj *o = OBJ(a[0]); int hi = o->d[0], lo = o->d[1]; a[0] = hi; a[1] = lo; }
static void n_dbl_toint(JVM *vm, int *a) { int t[2]; Obj *o = OBJ(a[0]); t[0] = o->d[0]; t[1] = o->d[1]; a[0] = d_toint(t); }
static void n_dbl_tostring_d(JVM *vm, int *a) { char b[40]; fmt_double(a, b); ret_str(vm, a, b); }
static void n_dbl_tostring(JVM *vm, int *a) { int t[2]; char b[40]; Obj *o = OBJ(a[0]); t[0] = o->d[0]; t[1] = o->d[1]; fmt_double(t, b); ret_str(vm, a, b); }
static void n_dbl_compare(JVM *vm, int *a) { a[0] = d_cmp(a, a + 2, 1); }
static void n_dbl_isnan(JVM *vm, int *a) { a[0] = d_cmp(a, a, 2) == 2; }
static void n_dbl_isnan_obj(JVM *vm, int *a) { int t[2]; Obj *o = OBJ(a[0]); t[0] = o->d[0]; t[1] = o->d[1]; a[0] = d_cmp(t, t, 2) == 2; }
static void n_dbl_hash(JVM *vm, int *a) { Obj *o = OBJ(a[0]); a[0] = o->d[0] ^ o->d[1]; }
static void n_dbl_tobits(JVM *vm, int *a) { }          /* the bits are already the value */
static void n_flt_valueof(JVM *vm, int *a) { a[0] = box(vm, "java/lang/Float", a[0], 0, 0); }
static void n_flt_valueof_s(JVM *vm, int *a)
{
    char *s;
    int v[2];
    if (!OBJ(a[0])) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    s = jstr(vm, a[0]);
    if (!parse_double(s, v)) { char m[300]; sprintf(m, "For input string: \"%.250s\"", s); free(s); vm_throw(vm, "java/lang/NumberFormatException", m); return; }
    free(s);
    a[0] = box(vm, "java/lang/Float", d_tofloat(v), 0, 0);
}
static void n_flt_parse(JVM *vm, int *a)
{
    char *s;
    int v[2];
    if (!OBJ(a[0])) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    s = jstr(vm, a[0]);
    if (!parse_double(s, v)) { char m[300]; sprintf(m, "For input string: \"%.250s\"", s); free(s); vm_throw(vm, "java/lang/NumberFormatException", m); return; }
    free(s);
    a[0] = d_tofloat(v);
}
static void n_flt_tostring_f(JVM *vm, int *a) { char b[40]; fmt_float(a[0], b); ret_str(vm, a, b); }
static void n_flt_tostring(JVM *vm, int *a) { char b[40]; fmt_float(OBJ(a[0])->d[0], b); ret_str(vm, a, b); }
static void n_flt_todouble(JVM *vm, int *a) { int fb = OBJ(a[0])->d[0]; d_fromfloat(a, fb); }
static void n_flt_toint(JVM *vm, int *a) { a[0] = f_toint(OBJ(a[0])->d[0]); }
static void n_flt_compare(JVM *vm, int *a) { a[0] = f_cmp(a[0], a[1], 1); }
static void n_flt_isnan(JVM *vm, int *a) { a[0] = f_cmp(a[0], a[0], 2) == 2; }

/* Short, Byte, Character, Boolean */
static void n_short_valueof(JVM *vm, int *a) { int h = cached_box(vm, 2, "java/lang/Short", a[0]); a[0] = h ? h : box(vm, "java/lang/Short", a[0], 0, 0); }
static void n_byte_valueof(JVM *vm, int *a) { int h = cached_box(vm, 3, "java/lang/Byte", a[0]); a[0] = h ? h : box(vm, "java/lang/Byte", a[0], 0, 0); }
static void n_char_valueof(JVM *vm, int *a)
{
    int h = 0;
    if (a[0] >= 0 && a[0] < 128) h = cached_box(vm, 4, "java/lang/Character", a[0] - 128 + 128 - 0);
    if (a[0] >= 0 && a[0] < 128) {
        /* the cache is indexed by value + 128: store characters in the upper half */
        h = cached_box(vm, 4, "java/lang/Character", a[0]);
    }
    a[0] = h ? h : box(vm, "java/lang/Character", a[0], 0, 0);
}
static void n_bool_valueof(JVM *vm, int *a) { JClass *c = K(vm, "java/lang/Boolean"); a[0] = c->statics[a[0] ? 0 : 1]; }
static void n_bool_valueof_s(JVM *vm, int *a)
{
    JClass *c = K(vm, "java/lang/Boolean");
    char *s = OBJ(a[0]) ? jstr(vm, a[0]) : 0;
    int t = s && (!strcmp(s, "true") || !strcmp(s, "TRUE") || !strcmp(s, "True"));
    free(s);
    a[0] = c->statics[t ? 0 : 1];
}
static void n_bool_parse(JVM *vm, int *a)
{
    char *s = OBJ(a[0]) ? jstr(vm, a[0]) : 0;
    int t = s && (!strcmp(s, "true") || !strcmp(s, "TRUE") || !strcmp(s, "True"));
    free(s);
    a[0] = t;
}
static void n_bool_tostring(JVM *vm, int *a) { ret_str(vm, a, OBJ(a[0])->d[0] ? "true" : "false"); }
static void n_bool_tostring_z(JVM *vm, int *a) { ret_str(vm, a, a[0] ? "true" : "false"); }
static void n_bool_hash(JVM *vm, int *a) { a[0] = OBJ(a[0])->d[0] ? 1231 : 1237; }
static void n_char_tostring(JVM *vm, int *a) { unsigned short c = (unsigned short)OBJ(a[0])->d[0]; a[0] = new_chars(vm, &c, 1); }
static void n_char_tostring_c(JVM *vm, int *a) { unsigned short c = (unsigned short)a[0]; a[0] = new_chars(vm, &c, 1); }
static void n_char_isdigit(JVM *vm, int *a) { a[0] = a[0] >= '0' && a[0] <= '9'; }
static void n_char_isletter(JVM *vm, int *a) { int c = a[0]; a[0] = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= 0xC0 && c != 0xD7 && c != 0xF7 && c < 0x2000 && c > 0xBF) || c >= 0x3040; }
static void n_char_isletterordigit(JVM *vm, int *a) { n_char_isletter(vm, a); if (!a[0]) {} }
static void n_char_isalnum(JVM *vm, int *a) { int c = a[0]; int d = c >= '0' && c <= '9'; n_char_isletter(vm, a); a[0] = a[0] || d; }
static void n_char_iswhite(JVM *vm, int *a) { int c = a[0]; a[0] = c == ' ' || (c >= 9 && c <= 13) || (c >= 28 && c <= 31); }
static void n_char_isupper(JVM *vm, int *a) { int c = a[0]; a[0] = (c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7); }
static void n_char_islower(JVM *vm, int *a) { int c = a[0]; a[0] = (c >= 'a' && c <= 'z') || (c >= 0xDF && c <= 0xFF && c != 0xF7); }
static void n_char_toupper(JVM *vm, int *a) { a[0] = upc((unsigned short)a[0]); }
static void n_char_tolower(JVM *vm, int *a) { a[0] = lwc((unsigned short)a[0]); }
static void n_char_digit(JVM *vm, int *a)
{
    int c = a[0], r = a[1], d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'z' ? c - 'a' + 10 : c >= 'A' && c <= 'Z' ? c - 'A' + 10 : -1;
    a[0] = (d >= 0 && d < r) ? d : -1;
}
static void n_char_numval(JVM *vm, int *a)
{
    int c = a[0];
    a[0] = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'z' ? c - 'a' + 10 : c >= 'A' && c <= 'Z' ? c - 'A' + 10 : -1;
}
static void n_char_fordigit(JVM *vm, int *a) { a[0] = (a[0] >= 0 && a[0] < a[1]) ? "0123456789abcdefghijklmnopqrstuvwxyz"[a[0]] : 0; }
static void n_char_compare(JVM *vm, int *a) { a[0] = a[0] - a[1]; }
static void n_char_compareto(JVM *vm, int *a) { a[0] = OBJ(a[0])->d[0] - OBJ(a[1])->d[0]; }
static void n_num_init(JVM *vm, int *a) { }

/* ---------------------------------------------------------------- Math */
#ifndef J_NOMATH
static double jgd(int *a) { double d; unsigned long long u = ((unsigned long long)(unsigned)a[0] << 32) | (unsigned)a[1]; memcpy(&d, &u, 8); return d; }
static void jsd(int *a, double d) { unsigned long long u; memcpy(&u, &d, 8); a[0] = (int)(u >> 32); a[1] = (int)(unsigned)u; }
#endif
#ifndef J_NOMATH
#define M1(NAME, EXPR) static void NAME(JVM *vm, int *a) { double x = jgd(a); jsd(a, EXPR); }
M1(n_m_sqrt, sqrt(x)) M1(n_m_sin, sin(x)) M1(n_m_cos, cos(x)) M1(n_m_tan, tan(x)) M1(n_m_asin, asin(x)) M1(n_m_acos, acos(x)) M1(n_m_atan, atan(x))
M1(n_m_exp, exp(x)) M1(n_m_log, log(x)) M1(n_m_log10, log10(x)) M1(n_m_floor, floor(x)) M1(n_m_ceil, ceil(x)) M1(n_m_cbrt, cbrt(x))
M1(n_m_rint, rint(x))
static void n_m_pow(JVM *vm, int *a) { double x = jgd(a), y = jgd(a + 2); jsd(a, pow(x, y)); }
static void n_m_atan2(JVM *vm, int *a) { double x = jgd(a), y = jgd(a + 2); jsd(a, atan2(x, y)); }
static void n_m_hypot(JVM *vm, int *a) { double x = jgd(a), y = jgd(a + 2); jsd(a, hypot(x, y)); }
static void n_m_round_d(JVM *vm, int *a) { double x = floor(jgd(a) + 0.5); jsd(a, x); d_tolong(a, a); }
static void n_m_round_f(JVM *vm, int *a) { double x = floor((double)int2f(a[0]) + 0.5); int t[2]; jsd(t, x); a[0] = d_toint(t); }
static void n_m_random(JVM *vm, int *a) { jsd(a, (double)rand() / ((double)RAND_MAX + 1.0)); }
static void n_m_abs_d(JVM *vm, int *a) { a[0] &= 0x7fffffff; }
#endif
#ifdef J_NOMATH
void d_sqrt(int *a); void d_floor(int *a); void d_ceil(int *a);
void m_sin(int *a); void m_cos(int *a); void m_tan(int *a); void m_asin(int *a); void m_acos(int *a); void m_atan(int *a);
void m_exp(int *a); void m_log(int *a); void m_log10(int *a); void m_cbrt(int *a); void m_rint(int *a);
void m_pow(int *a); void m_atan2(int *a); void m_hypot(int *a); void m_random(int *a);
static void n_m_sin(JVM *vm, int *a) { m_sin(a); }
static void n_m_cos(JVM *vm, int *a) { m_cos(a); }
static void n_m_tan(JVM *vm, int *a) { m_tan(a); }
static void n_m_asin(JVM *vm, int *a) { m_asin(a); }
static void n_m_acos(JVM *vm, int *a) { m_acos(a); }
static void n_m_atan(JVM *vm, int *a) { m_atan(a); }
static void n_m_exp(JVM *vm, int *a) { m_exp(a); }
static void n_m_log(JVM *vm, int *a) { m_log(a); }
static void n_m_log10(JVM *vm, int *a) { m_log10(a); }
static void n_m_cbrt(JVM *vm, int *a) { m_cbrt(a); }
static void n_m_rint(JVM *vm, int *a) { m_rint(a); }
static void n_m_pow(JVM *vm, int *a) { m_pow(a); }
static void n_m_atan2(JVM *vm, int *a) { m_atan2(a); }
static void n_m_hypot(JVM *vm, int *a) { m_hypot(a); }
static void n_m_random(JVM *vm, int *a) { m_random(a); }
static void n_m_sqrt(JVM *vm, int *a) { d_sqrt(a); }
static void n_m_floor(JVM *vm, int *a) { d_floor(a); }
static void n_m_ceil(JVM *vm, int *a) { d_ceil(a); }
static void n_m_abs_d(JVM *vm, int *a) { a[0] &= 0x7fffffff; }
static void n_m_round_d(JVM *vm, int *a)
{
    int h[2], one[2];
    one[0] = 0x3fe00000; one[1] = 0;                  /* 0.5 */
    d_add(a, one);
    d_floor(a);
    d_tolong(a, h);
    a[0] = h[0]; a[1] = h[1];
}
static void n_m_round_f(JVM *vm, int *a)
{
    int d[2], one[2];
    d_fromfloat(d, a[0]);
    one[0] = 0x3fe00000; one[1] = 0;
    d_add(d, one);
    d_floor(d);
    a[0] = d_toint(d);
}
#endif
static void n_m_abs_i(JVM *vm, int *a) { if (a[0] < 0) a[0] = (int)(0u - (unsigned)a[0]); }
static void n_m_abs_j(JVM *vm, int *a) { if (a[0] < 0) l_neg(a); }
static void n_m_abs_f(JVM *vm, int *a) { a[0] &= 0x7fffffff; }
static void n_m_max_d(JVM *vm, int *a) { if (d_cmp(a, a + 2, 2) == 2) { return; } if (d_cmp(a + 2, a, 2) > 0) { a[0] = a[2]; a[1] = a[3]; } }
static void n_m_min_d(JVM *vm, int *a) { if (d_cmp(a, a + 2, 2) == 2) { return; } if (d_cmp(a + 2, a, 2) < 0) { a[0] = a[2]; a[1] = a[3]; } }
static void n_m_max_f(JVM *vm, int *a) { if (f_cmp(a[1], a[0], 2) > 0 && f_cmp(a[1], a[0], 2) != 2) a[0] = a[1]; }
static void n_m_min_f(JVM *vm, int *a) { if (f_cmp(a[1], a[0], 2) < 0) a[0] = a[1]; }

/* ---------------------------------------------------------------- System, PrintStream */
void vm_out(JVM *vm, int fd, const char *s, int n)
{
    if (fd == 2) { fflush(stdout); fwrite(s, 1, n, stderr); fflush(stderr); }
    else fwrite(s, 1, n, stdout);
}
void vm_flush(JVM *vm) { fflush(stdout); fflush(stderr); }
static int ps_fd(JVM *vm, int ps) { return OBJ(ps)->d[0]; }
static void ps_write_str(JVM *vm, int ps, int s)       /* s may be 0: "null" */
{
    int fd = ps_fd(vm, ps);
    if (!OBJ(s)) { vm_out(vm, fd, "null", 4); return; }
    {
        int n = SLEN(s) * 3 + 4;
        char *b = (char *)malloc(n);
        int k;
        if (!b) return;
        k = vm_string_utf8(vm, s, b, n);
        vm_out(vm, fd, b, k);
        free(b);
    }
}
static void ps_text(JVM *vm, int ps, const char *s) { vm_out(vm, ps_fd(vm, ps), s, (int)strlen(s)); }
static void ps_nl(JVM *vm, int ps) { vm_out(vm, ps_fd(vm, ps), "\n", 1); if (ps_fd(vm, ps) == 2) vm_flush(vm); }
static void n_ps_println(JVM *vm, int *a) { ps_nl(vm, a[0]); }
static void n_ps_println_s(JVM *vm, int *a) { ps_write_str(vm, a[0], a[1]); ps_nl(vm, a[0]); }
static void n_ps_print_s(JVM *vm, int *a) { ps_write_str(vm, a[0], a[1]); }
static void n_ps_println_obj(JVM *vm, int *a)
{
    int s = obj_to_string(vm, a[1]);
    if (!s) return;
    ps_write_str(vm, a[0], s); ps_nl(vm, a[0]);
}
static void n_ps_print_obj(JVM *vm, int *a)
{
    int s = obj_to_string(vm, a[1]);
    if (!s) return;
    ps_write_str(vm, a[0], s);
}
static void n_ps_print_i(JVM *vm, int *a) { char b[16]; fmt_int(b, a[1]); ps_text(vm, a[0], b); }
static void n_ps_println_i(JVM *vm, int *a) { n_ps_print_i(vm, a); ps_nl(vm, a[0]); }
static void n_ps_print_j(JVM *vm, int *a) { char b[32]; fmt_long(b, a + 1); ps_text(vm, a[0], b); }
static void n_ps_println_j(JVM *vm, int *a) { n_ps_print_j(vm, a); ps_nl(vm, a[0]); }
static void n_ps_print_c(JVM *vm, int *a) { unsigned short c = (unsigned short)a[1]; int s = new_chars(vm, &c, 1); ps_write_str(vm, a[0], s); }
static void n_ps_println_c(JVM *vm, int *a) { n_ps_print_c(vm, a); ps_nl(vm, a[0]); }
static void n_ps_print_z(JVM *vm, int *a) { ps_text(vm, a[0], a[1] ? "true" : "false"); }
static void n_ps_println_z(JVM *vm, int *a) { n_ps_print_z(vm, a); ps_nl(vm, a[0]); }
static void n_ps_print_f(JVM *vm, int *a) { char b[40]; fmt_float(a[1], b); ps_text(vm, a[0], b); }
static void n_ps_println_f(JVM *vm, int *a) { n_ps_print_f(vm, a); ps_nl(vm, a[0]); }
static void n_ps_print_d(JVM *vm, int *a) { char b[40]; fmt_double(a + 1, b); ps_text(vm, a[0], b); }
static void n_ps_println_d(JVM *vm, int *a) { n_ps_print_d(vm, a); ps_nl(vm, a[0]); }
static void n_ps_print_chars(JVM *vm, int *a)
{
    Obj *c = OBJ(a[1]);
    int s;
    if (!c) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    s = new_chars(vm, (unsigned short *)c->d, c->len);
    ps_write_str(vm, a[0], s);
}
static void n_ps_println_chars(JVM *vm, int *a) { n_ps_print_chars(vm, a); ps_nl(vm, a[0]); }
static void n_ps_flush(JVM *vm, int *a) { vm_flush(vm); }
static void n_ps_write(JVM *vm, int *a) { char c = (char)a[1]; vm_out(vm, ps_fd(vm, a[0]), &c, 1); }
static void n_ps_init(JVM *vm, int *a) { OBJ(a[0])->d[0] = 1; }

static void n_sys_newlike(JVM *vm, int *a)   /* System.newArrayLike(Object[] proto, int n): a new array of proto's class (toArray(T[])) */
{
    Obj *o = OBJ(a[0]);
    int h;
    if (!o) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    if (o->len < 0 || a[1] < 0) { vm_throw(vm, "java/lang/IllegalArgumentException", 0); return; }
    h = vm_new_array(vm, o->cls, a[1]);
    if (!h) return;
    a[0] = h;
}
static void n_sys_arraycopy(JVM *vm, int *a)
{
    Obj *s = OBJ(a[0]), *d = OBJ(a[2]);
    int sp = a[1], dp = a[3], n = a[4], es;
    if (!s || !d) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    if (s->len < 0 || d->len < 0) { vm_throw(vm, "java/lang/ArrayStoreException", "arraycopy: source type is not an array"); return; }
    if (s->cls->etype != d->cls->etype) { vm_throw(vm, "java/lang/ArrayStoreException", "arraycopy: type mismatch"); return; }
    if (sp < 0 || dp < 0 || n < 0 || sp + n > s->len || dp + n > d->len || sp + n < 0 || dp + n < 0) {
        char m[160];
        sprintf(m, "arraycopy: last source index %d out of bounds for length %d", sp + n, s->len);
        if (dp + n > d->len || dp < 0) sprintf(m, "arraycopy: last destination index %d out of bounds for length %d", dp + n, d->len);
        vm_throw(vm, "java/lang/ArrayIndexOutOfBoundsException", m);
        return;
    }
    es = s->cls->etype;
    es = (es == 'B' || es == 'Z') ? 1 : (es == 'C' || es == 'S') ? 2 : (es == 'J' || es == 'D') ? 8 : 4;
    if ((s->cls->etype == 'L' || s->cls->etype == '[') && s->cls != d->cls) {
        int i;
        for (i = 0; i < n; i++) {
            int v = s->d[sp + i];
            Obj *vo = OBJ(v);
            if (vo && d->cls->elem && !vm_is_subclass(vo->cls, d->cls->elem)) { vm_throw(vm, "java/lang/ArrayStoreException", vo->cls->name); return; }
            d->d[dp + i] = v;
        }
        return;
    }
    memmove((char *)d->d + dp * es, (char *)s->d + sp * es, n * es);
}
static void n_sys_millis(JVM *vm, int *a)
{
    int q[2], m1000[2];
    q[0] = 0; q[1] = (int)time(0);
    m1000[0] = 0; m1000[1] = 1000;
    l_mul(q, m1000);
    a[0] = q[0]; a[1] = q[1];
}
static void n_sys_nanos(JVM *vm, int *a)
{
    int q[2], m[2];
    q[0] = 0; q[1] = (int)clock();
    m[0] = 0; m[1] = 1000;
    l_mul(q, m);
    a[0] = q[0]; a[1] = q[1];
}
static void n_sys_exit(JVM *vm, int *a) { vm_flush(vm); exit(a[0]); }
static void n_sys_idhash(JVM *vm, int *a) { n_obj_hash(vm, a); if (a[0] == 0) a[0] = 0; }
static void n_sys_getprop(JVM *vm, int *a)
{
    char *k = OBJ(a[0]) ? jstr(vm, a[0]) : 0;
    const char *v = 0;
    if (k) {
        if (!strcmp(k, "line.separator")) v = "\n";
        else if (!strcmp(k, "file.separator")) v = "/";
        else if (!strcmp(k, "path.separator")) v = ";";
        else if (!strcmp(k, "java.version")) v = "1.8.0";
        else if (!strcmp(k, "java.vendor")) v = "SH4JVM";
        else if (!strcmp(k, "os.name")) v = "Neptune";
        else if (!strcmp(k, "user.dir")) v = ".";
        else if (!strcmp(k, "java.class.path")) v = vm->classpath;
    }
    free(k);
    a[0] = v ? vm_new_string(vm, v) : 0;
}
static void n_sys_getprop2(JVM *vm, int *a)
{
    int def = a[1];
    n_sys_getprop(vm, a);
    if (!a[0]) a[0] = def;
}
static void n_sys_lineseparator(JVM *vm, int *a) { ret_str(vm, a, "\n"); }
static void n_sys_gc(JVM *vm, int *a) { vm->gc_pending = 1; }
static void n_sys_getenv(JVM *vm, int *a) { a[0] = 0; }
static void n_rt_get(JVM *vm, int *a) { a[0] = vm_new_object(vm, K(vm, "java/lang/Runtime")); }
static void n_rt_free(JVM *vm, int *a) { long f = vm->limit - vm->total; if (f < 0) f = 0; l_fromint(a, 0); a[1] = (int)f; }
static void n_rt_total(JVM *vm, int *a) { l_fromint(a, 0); a[1] = (int)vm->limit; }
static void n_rt_exit(JVM *vm, int *a) { vm_flush(vm); exit(a[1]); }
static void n_rt_procs(JVM *vm, int *a) { a[0] = 1; }

/* ---------------------------------------------------------------- Throwable */
static void th_init(JVM *vm, int *a, int msg, int cause)
{
    Obj *o = OBJ(a[0]);
    o->d[TH_MSG] = msg;
    o->d[TH_CAUSE] = cause;
    vm_fill_trace(vm, a[0], 1);
}
static void n_th_init(JVM *vm, int *a) { th_init(vm, a, 0, 0); }
static void n_th_init_s(JVM *vm, int *a) { th_init(vm, a, a[1], 0); }
static void n_th_init_sc(JVM *vm, int *a) { th_init(vm, a, a[1], a[2]); }
static void n_th_init_c(JVM *vm, int *a)
{
    int c = a[1], msg = 0;
    if (c) {
        int s = obj_to_string(vm, c);
        if (!s) return;
        msg = s;
    }
    th_init(vm, a, msg, c);
}
static void n_th_getmessage(JVM *vm, int *a) { a[0] = OBJ(a[0])->d[TH_MSG]; }
static void n_th_getcause(JVM *vm, int *a) { Obj *o = OBJ(a[0]); a[0] = o->d[TH_CAUSE] == a[0] ? 0 : o->d[TH_CAUSE]; }
static void n_th_initcause(JVM *vm, int *a) { OBJ(a[0])->d[TH_CAUSE] = a[1]; }
static void n_th_fill(JVM *vm, int *a) { vm_fill_trace(vm, a[0], 1); }
static void n_th_tostring(JVM *vm, int *a)
{
    Obj *o = OBJ(a[0]);
    char n[300];
    int msg, self = a[0];
    JMethod *gm;
    class_name_dots(o->cls, n);
    gm = vm_find_method(o->cls, "getLocalizedMessage", "()Ljava/lang/String;");
    msg = o->d[TH_MSG];
    if (gm && !gm->native) {
        int args[2];
        args[0] = self;
        if (!vm_call(vm, gm, args, 1)) return;
        msg = args[0];
    }
    if (msg) {
        int len = SLEN(msg) * 3 + 8 + (int)strlen(n) + 4;
        char *b = (char *)malloc(len);
        strcpy(b, n);
        strcat(b, ": ");
        vm_string_utf8(vm, msg, b + strlen(b), len - (int)strlen(b));
        ret_str(vm, a, b);
        free(b);
    } else ret_str(vm, a, n);
}
static void print_trace_to(JVM *vm, int e, int fd, int depth)
{
    Obj *o = OBJ(e);
    int s;
    JMethod *tm;
    int args[2];
    char *t;
    if (!o || depth > 8) return;
    tm = vm_find_method(o->cls, "toString", "()Ljava/lang/String;");
    args[0] = e;
    if (tm && vm_call(vm, tm, args, 1) && args[0]) {
        t = jstr(vm, args[0]);
        if (depth) vm_out(vm, fd, "Caused by: ", 11);
        vm_out(vm, fd, t, (int)strlen(t));
        vm_out(vm, fd, "\n", 1);
        free(t);
    }
    o = OBJ(e);
    s = o->d[TH_TRACE];
    if (s) {
        t = jstr(vm, s);
        vm_out(vm, fd, t, (int)strlen(t));
        free(t);
    }
    o = OBJ(e);
    if (o->d[TH_CAUSE] && o->d[TH_CAUSE] != e) print_trace_to(vm, o->d[TH_CAUSE], fd, depth + 1);
}
void vm_print_trace(JVM *vm, int e) { vm_flush(vm); print_trace_to(vm, e, 2, 0); vm_flush(vm); }
static void n_th_print(JVM *vm, int *a) { print_trace_to(vm, a[0], 2, 0); }
static void n_th_print_ps(JVM *vm, int *a) { print_trace_to(vm, a[0], OBJ(a[1]) ? ps_fd(vm, a[1]) : 2, 0); }
static void n_th_addsup(JVM *vm, int *a) { }
static void n_th_getsup(JVM *vm, int *a) { a[0] = vm_new_array(vm, vm_array_class(vm, "[Ljava/lang/Throwable;"), 0); }
static void n_th_getst(JVM *vm, int *a) { a[0] = vm_new_array(vm, vm_array_class(vm, "[Ljava/lang/StackTraceElement;"), 0); }

/* ---------------------------------------------------------------- Enum: slots [name, ordinal] */
static void n_enum_init(JVM *vm, int *a) { Obj *o = OBJ(a[0]); o->d[0] = a[1]; o->d[1] = a[2]; }
static void n_enum_name(JVM *vm, int *a) { a[0] = OBJ(a[0])->d[0]; }
static void n_enum_ordinal(JVM *vm, int *a) { a[0] = OBJ(a[0])->d[1]; }
static void n_enum_compareto(JVM *vm, int *a) { a[0] = OBJ(a[0])->d[1] - OBJ(a[1])->d[1]; }
static void n_enum_hash(JVM *vm, int *a) { n_obj_hash(vm, a); }
static void n_enum_valueof(JVM *vm, int *a)           /* valueOf(Class, String) */
{
    JClass *c = mirror_class(vm, a[0]);
    JMethod *vm_ = c ? vm_find_declared(c, "values", 0) : 0;
    int args[2], arr, i, name = a[1];
    char *s;
    if (!OBJ(name)) { vm_throw(vm, "java/lang/NullPointerException", "Name is null"); return; }
    if (!vm_ensure_init(vm, c)) return;
    {
        int k;
        vm_ = 0;
        for (k = 0; k < c->nmethods; k++) if (!strcmp(c->methods[k].name, "values") && (c->methods[k].flags & ACC_STATIC)) vm_ = &c->methods[k];
    }
    if (!vm_) { vm_throw(vm, "java/lang/IllegalArgumentException", "not an enum"); return; }
    if (!vm_call(vm, vm_, args, 0)) return;
    arr = args[0];
    for (i = 0; i < OBJ(arr)->len; i++) {
        int e = OBJ(arr)->d[i];
        if (str_eq(vm, OBJ(e)->d[0], name)) { a[0] = e; return; }
    }
    s = jstr(vm, name);
    {
        char m[400], cn[300];
        class_name_dots(c, cn);
        sprintf(m, "No enum constant %s.%.60s", cn, s);
        vm_throw(vm, "java/lang/IllegalArgumentException", m);
    }
    free(s);
}

/* ---------------------------------------------------------------- Thread (cooperative: start() runs the thread to completion) */
static void n_thr_init(JVM *vm, int *a) { }
static void n_thr_init_r(JVM *vm, int *a) { OBJ(a[0])->d[0] = a[1]; }
static void n_thr_run(JVM *vm, int *a)
{
    int t = OBJ(a[0])->d[0];
    if (t) {
        JMethod *m = vm_find_method(OBJ(t)->cls, "run", "()V");
        int args[2];
        args[0] = t;
        if (m) vm_call(vm, m, args, 1);
    }
}
static void n_thr_start(JVM *vm, int *a)
{
    JMethod *m = vm_find_method(OBJ(a[0])->cls, "run", "()V");
    int args[2];
    args[0] = a[0];
    if (m) vm_call(vm, m, args, 1);
    if (vm->exc) {                                   /* an uncaught exception ends only that thread */
        vm_print_trace(vm, vm->exc);
        vm->exc = 0;
    }
}
static void n_thr_current(JVM *vm, int *a)
{
    JClass *c = K(vm, "java/lang/Thread");
    if (!c->statics[0]) {
        int h = vm_new_object(vm, c);
        if (!h) return;
        c->statics[0] = h;
    }
    a[0] = c->statics[0];
}
static void n_thr_sleep(JVM *vm, int *a) { }
static void n_thr_getname(JVM *vm, int *a) { ret_str(vm, a, "main"); }
static void n_thr_join(JVM *vm, int *a) { }
static void n_thr_yield(JVM *vm, int *a) { }
static void n_thr_true(JVM *vm, int *a) { a[0] = 1; }
static void n_thr_false(JVM *vm, int *a) { a[0] = 0; }

/* ---------------------------------------------------------------- the tables */
#include "jfile.c"
#include "jlib3.c"
#include "jlib4.c"
#include "jni.c"
#define CD(n, s, i, e, r, f, st) { n, s, i, e, r, f, st }
static const ClsDef clsdefs[] = {
    CD("java/lang/Object", 0, 0, 0, "", ACC_PUBLIC, 0),
    CD("java/lang/Class", "java/lang/Object", 0, 1, "0", ACC_PUBLIC | ACC_FINAL, 0),
    CD("java/lang/Cloneable", "java/lang/Object", 0, 0, "", ACC_PUBLIC | ACC_INTERFACE | ACC_ABSTRACT, 0),
    CD("java/io/Serializable", "java/lang/Object", 0, 0, "", ACC_PUBLIC | ACC_INTERFACE | ACC_ABSTRACT, 0),
    CD("java/lang/Comparable", "java/lang/Object", 0, 0, "", ACC_PUBLIC | ACC_INTERFACE | ACC_ABSTRACT, 0),
    CD("java/lang/Runnable", "java/lang/Object", 0, 0, "", ACC_PUBLIC | ACC_INTERFACE | ACC_ABSTRACT, 0),
    CD("java/lang/AutoCloseable", "java/lang/Object", 0, 0, "", ACC_PUBLIC | ACC_INTERFACE | ACC_ABSTRACT, 0),
    CD("java/lang/CharSequence", "java/lang/Object", 0, 0, "", ACC_PUBLIC | ACC_INTERFACE | ACC_ABSTRACT, 0),
    CD("java/lang/String", "java/lang/Object", "java/lang/Comparable,java/lang/CharSequence,java/io/Serializable", 2, "10", ACC_PUBLIC | ACC_FINAL, 0),
    CD("java/lang/StringBuilder", "java/lang/Object", "java/lang/CharSequence,java/io/Serializable", 2, "10", ACC_PUBLIC | ACC_FINAL, 0),
    CD("java/lang/StringBuffer", "java/lang/Object", "java/lang/CharSequence,java/io/Serializable", 2, "10", ACC_PUBLIC | ACC_FINAL, 0),
    CD("java/lang/Number", "java/lang/Object", "java/io/Serializable", 0, "", ACC_PUBLIC | ACC_ABSTRACT, 0),
    CD("java/lang/Integer", "java/lang/Number", "java/lang/Comparable", 1, "0", ACC_PUBLIC | ACC_FINAL, "MAX_VALUE:I,MIN_VALUE:I,TYPE:Ljava/lang/Class;"),
    CD("java/lang/Long", "java/lang/Number", "java/lang/Comparable", 2, "00", ACC_PUBLIC | ACC_FINAL, "MAX_VALUE:J,MIN_VALUE:J,TYPE:Ljava/lang/Class;"),
    CD("java/lang/Short", "java/lang/Number", "java/lang/Comparable", 1, "0", ACC_PUBLIC | ACC_FINAL, "MAX_VALUE:S,MIN_VALUE:S,TYPE:Ljava/lang/Class;"),
    CD("java/lang/Byte", "java/lang/Number", "java/lang/Comparable", 1, "0", ACC_PUBLIC | ACC_FINAL, "MAX_VALUE:B,MIN_VALUE:B,TYPE:Ljava/lang/Class;"),
    CD("java/lang/Float", "java/lang/Number", "java/lang/Comparable", 1, "0", ACC_PUBLIC | ACC_FINAL, "MAX_VALUE:F,MIN_VALUE:F,NaN:F,POSITIVE_INFINITY:F,NEGATIVE_INFINITY:F,TYPE:Ljava/lang/Class;"),
    CD("java/lang/Double", "java/lang/Number", "java/lang/Comparable", 2, "00", ACC_PUBLIC | ACC_FINAL, "MAX_VALUE:D,MIN_VALUE:D,NaN:D,POSITIVE_INFINITY:D,NEGATIVE_INFINITY:D,TYPE:Ljava/lang/Class;"),
    CD("java/lang/Character", "java/lang/Object", "java/lang/Comparable,java/io/Serializable", 1, "0", ACC_PUBLIC | ACC_FINAL, "MAX_VALUE:C,MIN_VALUE:C,TYPE:Ljava/lang/Class;"),
    CD("java/lang/Boolean", "java/lang/Object", "java/lang/Comparable,java/io/Serializable", 1, "0", ACC_PUBLIC | ACC_FINAL, "TRUE:Ljava/lang/Boolean;,FALSE:Ljava/lang/Boolean;,TYPE:Ljava/lang/Class;"),
    CD("java/lang/Void", "java/lang/Object", 0, 0, "", ACC_PUBLIC | ACC_FINAL, "TYPE:Ljava/lang/Class;"),
    CD("java/lang/Math", "java/lang/Object", 0, 0, "", ACC_PUBLIC | ACC_FINAL, "PI:D,E:D"),
    CD("java/io/OutputStream", "java/lang/Object", 0, 0, "", ACC_PUBLIC | ACC_ABSTRACT, 0),
    CD("java/io/PrintStream", "java/io/OutputStream", 0, 1, "0", ACC_PUBLIC, 0),
    CD("java/lang/System", "java/lang/Object", 0, 0, "", ACC_PUBLIC | ACC_FINAL, "out:Ljava/io/PrintStream;,err:Ljava/io/PrintStream;,in:Ljava/io/InputStream;"),
    CD("java/io/InputStream", "java/lang/Object", 0, 0, "", ACC_PUBLIC | ACC_ABSTRACT, 0),
    CD("java/io/StdIn", "java/io/InputStream", 0, 0, "", ACC_PUBLIC, 0),
    CD("java/lang/Runtime", "java/lang/Object", 0, 0, "", ACC_PUBLIC, 0),
    CD("java/lang/Throwable", "java/lang/Object", "java/io/Serializable", 3, "111", ACC_PUBLIC, 0),
    CD("java/lang/Enum", "java/lang/Object", "java/lang/Comparable,java/io/Serializable", 2, "10", ACC_PUBLIC | ACC_ABSTRACT, 0),
    CD("java/lang/Thread", "java/lang/Object", "java/lang/Runnable", 2, "11", ACC_PUBLIC, "current:Ljava/lang/Thread;"),
    CD("java/lang/StackTraceElement", "java/lang/Object", 0, 0, "", ACC_PUBLIC, 0),
    { 0 }
};

/* the exception family: name, superclass */
static const char *excdefs[] = {
    "java/lang/Exception", "java/lang/Throwable",
    "java/lang/Error", "java/lang/Throwable",
    "java/lang/RuntimeException", "java/lang/Exception",
    "java/lang/IllegalArgumentException", "java/lang/RuntimeException",
    "java/lang/IllegalStateException", "java/lang/RuntimeException",
    "java/lang/NumberFormatException", "java/lang/IllegalArgumentException",
    "java/lang/ArithmeticException", "java/lang/RuntimeException",
    "java/lang/NullPointerException", "java/lang/RuntimeException",
    "java/lang/ClassCastException", "java/lang/RuntimeException",
    "java/lang/IndexOutOfBoundsException", "java/lang/RuntimeException",
    "java/lang/ArrayIndexOutOfBoundsException", "java/lang/IndexOutOfBoundsException",
    "java/lang/StringIndexOutOfBoundsException", "java/lang/IndexOutOfBoundsException",
    "java/lang/NegativeArraySizeException", "java/lang/RuntimeException",
    "java/lang/ArrayStoreException", "java/lang/RuntimeException",
    "java/lang/UnsupportedOperationException", "java/lang/RuntimeException",
    "java/lang/CloneNotSupportedException", "java/lang/Exception",
    "java/lang/InterruptedException", "java/lang/Exception",
    "java/lang/ClassNotFoundException", "java/lang/Exception",
    "java/lang/InstantiationException", "java/lang/Exception",
    "java/lang/IllegalAccessException", "java/lang/Exception",
    "java/lang/SecurityException", "java/lang/RuntimeException",
    "java/lang/IllegalMonitorStateException", "java/lang/RuntimeException",
    "java/io/IOException", "java/lang/Exception",
    "java/io/FileNotFoundException", "java/io/IOException",
    "java/io/EOFException", "java/io/IOException",
    "java/util/NoSuchElementException", "java/lang/RuntimeException",
    "java/util/ConcurrentModificationException", "java/lang/RuntimeException",
    "java/util/EmptyStackException", "java/lang/RuntimeException",
    "java/lang/LinkageError", "java/lang/Error",
    "java/lang/VirtualMachineError", "java/lang/Error",
    "java/lang/OutOfMemoryError", "java/lang/VirtualMachineError",
    "java/lang/StackOverflowError", "java/lang/VirtualMachineError",
    "java/lang/InternalError", "java/lang/VirtualMachineError",
    "java/lang/AssertionError", "java/lang/Error",
    "java/lang/NoClassDefFoundError", "java/lang/LinkageError",
    "java/lang/ClassFormatError", "java/lang/LinkageError",
    "java/lang/UnsatisfiedLinkError", "java/lang/LinkageError",
    "java/lang/IncompatibleClassChangeError", "java/lang/LinkageError",
    "java/lang/AbstractMethodError", "java/lang/IncompatibleClassChangeError",
    "java/lang/InstantiationError", "java/lang/IncompatibleClassChangeError",
    "java/lang/NoSuchFieldError", "java/lang/IncompatibleClassChangeError",
    "java/lang/NoSuchMethodError", "java/lang/IncompatibleClassChangeError",
    "java/lang/BootstrapMethodError", "java/lang/LinkageError",
    0
};

#define N(c, n, d, f, fl) { c, n, d, f, fl }
static const NatDef natives[] = {
    N("java/lang/Object", "<init>", "()V", n_obj_init, 0),
    N("java/lang/Object", "hashCode", "()I", n_obj_hash, 0),
    N("java/lang/Object", "equals", "(Ljava/lang/Object;)Z", n_obj_equals, 0),
    N("java/lang/Object", "toString", "()Ljava/lang/String;", n_obj_tostring, 0),
    N("java/lang/Object", "getClass", "()Ljava/lang/Class;", n_obj_getclass, 0),
    N("java/lang/Object", "clone", "()Ljava/lang/Object;", n_obj_clone, 0),
    N("java/lang/Object", "notify", "()V", n_nop, 0),
    N("java/lang/Object", "notifyAll", "()V", n_nop, 0),
    N("java/lang/Object", "wait", "()V", n_nop, 0),
    N("java/lang/Object", "wait", "(J)V", n_nop, 0),
    N("java/lang/Object", "finalize", "()V", n_nop, 0),
    N("java/lang/Class", "getName", "()Ljava/lang/String;", n_cls_getname, 0),
    N("java/lang/Class", "toString", "()Ljava/lang/String;", n_cls_tostring, 0),
    N("java/lang/Class", "getSimpleName", "()Ljava/lang/String;", n_cls_simplename, 0),
    N("java/lang/Class", "desiredAssertionStatus", "()Z", n_cls_assert, 0),
    N("java/lang/Class", "isInterface", "()Z", n_cls_isinterface, 0),
    N("java/lang/Class", "isArray", "()Z", n_cls_isarray, 0),
    N("java/lang/Class", "isInstance", "(Ljava/lang/Object;)Z", n_cls_isinstance, 0),
    N("java/lang/Class", "getSuperclass", "()Ljava/lang/Class;", n_cls_getsuper, 0),
    N("java/lang/Class", "forName", "(Ljava/lang/String;)Ljava/lang/Class;", n_cls_forname, NS),
    N("java/lang/Class", "newInstance", "()Ljava/lang/Object;", n_cls_newinstance, 0),
    N("java/lang/Comparable", "compareTo", "(Ljava/lang/Object;)I", 0, NA),
    N("java/lang/Number", "intValue", "()I", 0, NA),
    N("java/lang/Number", "longValue", "()J", 0, NA),
    N("java/lang/Number", "floatValue", "()F", 0, NA),
    N("java/lang/Number", "doubleValue", "()D", 0, NA),
    N("java/lang/Runnable", "run", "()V", 0, NA),
    N("java/lang/AutoCloseable", "close", "()V", 0, NA),
    N("java/lang/CharSequence", "length", "()I", 0, NA),
    N("java/lang/CharSequence", "charAt", "(I)C", 0, NA),
    N("java/lang/CharSequence", "toString", "()Ljava/lang/String;", 0, NA),
    N("java/lang/CharSequence", "subSequence", "(II)Ljava/lang/CharSequence;", 0, NA),
    /* String */
    N("java/lang/String", "<init>", "()V", n_str_init, 0),
    N("java/lang/String", "<init>", "(Ljava/lang/String;)V", n_str_init_str, 0),
    N("java/lang/String", "<init>", "([C)V", n_str_init_chars, 0),
    N("java/lang/String", "<init>", "([CII)V", n_str_init_chars3, 0),
    N("java/lang/String", "<init>", "([B)V", n_str_init_bytes, 0),
    N("java/lang/String", "<init>", "([BII)V", n_str_init_bytes3, 0),
    N("java/lang/String", "length", "()I", n_str_length, 0),
    N("java/lang/String", "isEmpty", "()Z", n_str_isempty, 0),
    N("java/lang/String", "charAt", "(I)C", n_str_charat, 0),
    N("java/lang/String", "substring", "(I)Ljava/lang/String;", n_str_substring1, 0),
    N("java/lang/String", "substring", "(II)Ljava/lang/String;", n_str_substring2, 0),
    N("java/lang/String", "subSequence", "(II)Ljava/lang/CharSequence;", n_str_subseq, 0),
    N("java/lang/String", "indexOf", "(I)I", n_str_indexof_c, 0),
    N("java/lang/String", "indexOf", "(II)I", n_str_indexof_c2, 0),
    N("java/lang/String", "indexOf", "(Ljava/lang/String;)I", n_str_indexof_s, 0),
    N("java/lang/String", "indexOf", "(Ljava/lang/String;I)I", n_str_indexof_s2, 0),
    N("java/lang/String", "lastIndexOf", "(I)I", n_str_lastindexof_c, 0),
    N("java/lang/String", "lastIndexOf", "(Ljava/lang/String;)I", n_str_lastindexof_s, 0),
    N("java/lang/String", "equals", "(Ljava/lang/Object;)Z", n_str_equals, 0),
    N("java/lang/String", "equalsIgnoreCase", "(Ljava/lang/String;)Z", n_str_equalsic, 0),
    N("java/lang/String", "hashCode", "()I", n_str_hash, 0),
    N("java/lang/String", "compareTo", "(Ljava/lang/String;)I", n_str_compareto, 0),
    N("java/lang/String", "compareTo", "(Ljava/lang/Object;)I", n_str_compareto_obj, 0),
    N("java/lang/String", "compareToIgnoreCase", "(Ljava/lang/String;)I", n_str_comparetoic, 0),
    N("java/lang/String", "startsWith", "(Ljava/lang/String;)Z", n_str_startswith, 0),
    N("java/lang/String", "startsWith", "(Ljava/lang/String;I)Z", n_str_startswith2, 0),
    N("java/lang/String", "endsWith", "(Ljava/lang/String;)Z", n_str_endswith, 0),
    N("java/lang/String", "contains", "(Ljava/lang/CharSequence;)Z", n_str_contains, 0),
    N("java/lang/String", "replace", "(CC)Ljava/lang/String;", n_str_replace_c, 0),
    N("java/lang/String", "replace", "(Ljava/lang/CharSequence;Ljava/lang/CharSequence;)Ljava/lang/String;", n_str_replace_s, 0),
    N("java/lang/String", "toUpperCase", "()Ljava/lang/String;", n_str_toupper, 0),
    N("java/lang/String", "toLowerCase", "()Ljava/lang/String;", n_str_tolower, 0),
    N("java/lang/String", "trim", "()Ljava/lang/String;", n_str_trim, 0),
    N("java/lang/String", "concat", "(Ljava/lang/String;)Ljava/lang/String;", n_str_concat, 0),
    N("java/lang/String", "toCharArray", "()[C", n_str_tochars, 0),
    N("java/lang/String", "getBytes", "()[B", n_str_getbytes, 0),
    N("java/lang/String", "getChars", "(II[CI)V", n_str_getchars, 0),
    N("java/lang/String", "intern", "()Ljava/lang/String;", n_str_intern, 0),
    N("java/lang/String", "toString", "()Ljava/lang/String;", n_str_tostring, 0),
    N("java/lang/String", "matches", "(Ljava/lang/String;)Z", n_str_matches_re, 0),
    N("java/lang/String", "split", "(Ljava/lang/String;)[Ljava/lang/String;", n_str_split_re, 0),
    N("java/lang/String", "format", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/lang/String;", n_str_format, NS | NVA),
    N("java/lang/String", "valueOf", "(Ljava/lang/Object;)Ljava/lang/String;", n_str_valueof_obj, NS),
    N("java/lang/String", "valueOf", "(I)Ljava/lang/String;", n_str_valueof_i, NS),
    N("java/lang/String", "valueOf", "(J)Ljava/lang/String;", n_str_valueof_j, NS),
    N("java/lang/String", "valueOf", "(C)Ljava/lang/String;", n_str_valueof_c, NS),
    N("java/lang/String", "valueOf", "(Z)Ljava/lang/String;", n_str_valueof_z, NS),
    N("java/lang/String", "valueOf", "(F)Ljava/lang/String;", n_str_valueof_f, NS),
    N("java/lang/String", "valueOf", "(D)Ljava/lang/String;", n_str_valueof_d, NS),
    N("java/lang/String", "valueOf", "([C)Ljava/lang/String;", n_str_valueof_chars, NS),
    N("java/lang/String", "valueOf", "([CII)Ljava/lang/String;", n_str_valueof_chars3, NS),
    N("java/lang/String", "copyValueOf", "([C)Ljava/lang/String;", n_str_valueof_chars, NS),
    /* Integer & co */
    N("java/lang/Number", "<init>", "()V", n_num_init, 0),
    N("java/lang/Integer", "<init>", "(I)V", n_int_init, 0),
    N("java/lang/Integer", "valueOf", "(I)Ljava/lang/Integer;", n_int_valueof, NS),
    N("java/lang/Integer", "valueOf", "(Ljava/lang/String;)Ljava/lang/Integer;", n_int_valueof_s, NS),
    N("java/lang/Integer", "intValue", "()I", n_int_value, 0),
    N("java/lang/Integer", "longValue", "()J", n_int_tolong, 0),
    N("java/lang/Integer", "doubleValue", "()D", n_int_todouble, 0),
    N("java/lang/Integer", "floatValue", "()F", n_int_tofloat, 0),
    N("java/lang/Integer", "shortValue", "()S", n_int_value, 0),
    N("java/lang/Integer", "byteValue", "()B", n_int_value, 0),
    N("java/lang/Integer", "toString", "(I)Ljava/lang/String;", n_int_tostring_i, NS),
    N("java/lang/Integer", "toString", "()Ljava/lang/String;", n_int_tostring, 0),
    N("java/lang/Integer", "toString", "(II)Ljava/lang/String;", n_int_tostring_radix, NS),
    N("java/lang/Integer", "toHexString", "(I)Ljava/lang/String;", n_int_tohex, NS),
    N("java/lang/Integer", "toOctalString", "(I)Ljava/lang/String;", n_int_tooct, NS),
    N("java/lang/Integer", "toBinaryString", "(I)Ljava/lang/String;", n_int_tobin, NS),
    N("java/lang/Integer", "parseInt", "(Ljava/lang/String;)I", n_int_parse, NS),
    N("java/lang/Integer", "parseInt", "(Ljava/lang/String;I)I", n_int_parse_r, NS),
    N("java/lang/Integer", "compare", "(II)I", n_int_compare, NS),
    N("java/lang/Integer", "compareTo", "(Ljava/lang/Integer;)I", n_int_compareto, 0),
    N("java/lang/Integer", "compareTo", "(Ljava/lang/Object;)I", n_int_compareto, 0),
    N("java/lang/Integer", "equals", "(Ljava/lang/Object;)Z", n_int_equals, 0),
    N("java/lang/Integer", "hashCode", "()I", n_int_hash, 0),
    N("java/lang/Integer", "signum", "(I)I", n_int_signum, NS),
    N("java/lang/Integer", "bitCount", "(I)I", n_int_bitcount, NS),
    N("java/lang/Integer", "max", "(II)I", n_int_max, NS),
    N("java/lang/Integer", "min", "(II)I", n_int_min, NS),
    N("java/lang/Integer", "sum", "(II)I", n_int_sum, NS),
    N("java/lang/Long", "<init>", "(J)V", n_long_init, 0),
    N("java/lang/Long", "valueOf", "(J)Ljava/lang/Long;", n_long_valueof, NS),
    N("java/lang/Long", "longValue", "()J", n_long_value, 0),
    N("java/lang/Long", "intValue", "()I", n_long_toint, 0),
    N("java/lang/Long", "doubleValue", "()D", n_long_todouble, 0),
    N("java/lang/Long", "toString", "(J)Ljava/lang/String;", n_long_tostring_j, NS),
    N("java/lang/Long", "toString", "()Ljava/lang/String;", n_long_tostring, 0),
    N("java/lang/Long", "toHexString", "(J)Ljava/lang/String;", n_long_tohex, NS),
    N("java/lang/Long", "parseLong", "(Ljava/lang/String;)J", n_long_parse, NS),
    N("java/lang/Long", "compare", "(JJ)I", n_long_compare, NS),
    N("java/lang/Long", "equals", "(Ljava/lang/Object;)Z", n_int_equals, 0),
    N("java/lang/Long", "hashCode", "()I", n_long_hash, 0),
    N("java/lang/Long", "max", "(JJ)J", n_long_max, NS),
    N("java/lang/Long", "min", "(JJ)J", n_long_min, NS),
    N("java/lang/Short", "valueOf", "(S)Ljava/lang/Short;", n_short_valueof, NS),
    N("java/lang/Short", "shortValue", "()S", n_int_value, 0),
    N("java/lang/Short", "intValue", "()I", n_int_value, 0),
    N("java/lang/Short", "toString", "()Ljava/lang/String;", n_int_tostring, 0),
    N("java/lang/Short", "equals", "(Ljava/lang/Object;)Z", n_int_equals, 0),
    N("java/lang/Short", "hashCode", "()I", n_int_hash, 0),
    N("java/lang/Byte", "valueOf", "(B)Ljava/lang/Byte;", n_byte_valueof, NS),
    N("java/lang/Byte", "byteValue", "()B", n_int_value, 0),
    N("java/lang/Byte", "intValue", "()I", n_int_value, 0),
    N("java/lang/Byte", "toString", "()Ljava/lang/String;", n_int_tostring, 0),
    N("java/lang/Byte", "equals", "(Ljava/lang/Object;)Z", n_int_equals, 0),
    N("java/lang/Byte", "hashCode", "()I", n_int_hash, 0),
    N("java/lang/Double", "<init>", "(D)V", n_dbl_init, 0),
    N("java/lang/Double", "valueOf", "(D)Ljava/lang/Double;", n_dbl_valueof, NS),
    N("java/lang/Double", "valueOf", "(Ljava/lang/String;)Ljava/lang/Double;", n_dbl_valueof_s, NS),
    N("java/lang/Double", "parseDouble", "(Ljava/lang/String;)D", n_dbl_parse, NS),
    N("java/lang/Double", "doubleValue", "()D", n_dbl_value, 0),
    N("java/lang/Double", "intValue", "()I", n_dbl_toint, 0),
    N("java/lang/Double", "toString", "(D)Ljava/lang/String;", n_dbl_tostring_d, NS),
    N("java/lang/Double", "toString", "()Ljava/lang/String;", n_dbl_tostring, 0),
    N("java/lang/Double", "compare", "(DD)I", n_dbl_compare, NS),
    N("java/lang/Double", "isNaN", "(D)Z", n_dbl_isnan, NS),
    N("java/lang/Double", "isNaN", "()Z", n_dbl_isnan_obj, 0),
    N("java/lang/Double", "equals", "(Ljava/lang/Object;)Z", n_int_equals, 0),
    N("java/lang/Double", "hashCode", "()I", n_dbl_hash, 0),
    N("java/lang/Double", "doubleToLongBits", "(D)J", n_dbl_tobits, NS),
    N("java/lang/Double", "longBitsToDouble", "(J)D", n_dbl_tobits, NS),
    N("java/lang/Float", "valueOf", "(F)Ljava/lang/Float;", n_flt_valueof, NS),
    N("java/lang/Float", "valueOf", "(Ljava/lang/String;)Ljava/lang/Float;", n_flt_valueof_s, NS),
    N("java/lang/Float", "parseFloat", "(Ljava/lang/String;)F", n_flt_parse, NS),
    N("java/lang/Float", "floatValue", "()F", n_int_value, 0),
    N("java/lang/Float", "doubleValue", "()D", n_flt_todouble, 0),
    N("java/lang/Float", "intValue", "()I", n_flt_toint, 0),
    N("java/lang/Float", "toString", "(F)Ljava/lang/String;", n_flt_tostring_f, NS),
    N("java/lang/Float", "toString", "()Ljava/lang/String;", n_flt_tostring, 0),
    N("java/lang/Float", "compare", "(FF)I", n_flt_compare, NS),
    N("java/lang/Float", "isNaN", "(F)Z", n_flt_isnan, NS),
    N("java/lang/Float", "equals", "(Ljava/lang/Object;)Z", n_int_equals, 0),
    N("java/lang/Float", "hashCode", "()I", n_int_hash, 0),
    N("java/lang/Float", "floatToIntBits", "(F)I", n_nop, NS),
    N("java/lang/Float", "intBitsToFloat", "(I)F", n_nop, NS),
    N("java/lang/Character", "valueOf", "(C)Ljava/lang/Character;", n_char_valueof, NS),
    N("java/lang/Character", "charValue", "()C", n_int_value, 0),
    N("java/lang/Character", "toString", "()Ljava/lang/String;", n_char_tostring, 0),
    N("java/lang/Character", "toString", "(C)Ljava/lang/String;", n_char_tostring_c, NS),
    N("java/lang/Character", "isDigit", "(C)Z", n_char_isdigit, NS),
    N("java/lang/Character", "isLetter", "(C)Z", n_char_isletter, NS),
    N("java/lang/Character", "isLetterOrDigit", "(C)Z", n_char_isalnum, NS),
    N("java/lang/Character", "isWhitespace", "(C)Z", n_char_iswhite, NS),
    N("java/lang/Character", "isSpaceChar", "(C)Z", n_char_iswhite, NS),
    N("java/lang/Character", "isUpperCase", "(C)Z", n_char_isupper, NS),
    N("java/lang/Character", "isLowerCase", "(C)Z", n_char_islower, NS),
    N("java/lang/Character", "toUpperCase", "(C)C", n_char_toupper, NS),
    N("java/lang/Character", "toLowerCase", "(C)C", n_char_tolower, NS),
    N("java/lang/Character", "digit", "(CI)I", n_char_digit, NS),
    N("java/lang/Character", "getNumericValue", "(C)I", n_char_numval, NS),
    N("java/lang/Character", "forDigit", "(II)C", n_char_fordigit, NS),
    N("java/lang/Character", "compare", "(CC)I", n_char_compare, NS),
    N("java/lang/Character", "compareTo", "(Ljava/lang/Character;)I", n_char_compareto, 0),
    N("java/lang/Character", "compareTo", "(Ljava/lang/Object;)I", n_char_compareto, 0),
    N("java/lang/Character", "equals", "(Ljava/lang/Object;)Z", n_int_equals, 0),
    N("java/lang/Character", "hashCode", "()I", n_int_hash, 0),
    N("java/lang/Boolean", "valueOf", "(Z)Ljava/lang/Boolean;", n_bool_valueof, NS),
    N("java/lang/Boolean", "valueOf", "(Ljava/lang/String;)Ljava/lang/Boolean;", n_bool_valueof_s, NS),
    N("java/lang/Boolean", "parseBoolean", "(Ljava/lang/String;)Z", n_bool_parse, NS),
    N("java/lang/Boolean", "booleanValue", "()Z", n_int_value, 0),
    N("java/lang/Boolean", "toString", "()Ljava/lang/String;", n_bool_tostring, 0),
    N("java/lang/Boolean", "toString", "(Z)Ljava/lang/String;", n_bool_tostring_z, NS),
    N("java/lang/Boolean", "equals", "(Ljava/lang/Object;)Z", n_int_equals, 0),
    N("java/lang/Boolean", "hashCode", "()I", n_bool_hash, 0),
    N("java/lang/Math", "abs", "(I)I", n_m_abs_i, NS),
    N("java/lang/Math", "abs", "(J)J", n_m_abs_j, NS),
    N("java/lang/Math", "abs", "(F)F", n_m_abs_f, NS),
    N("java/lang/Math", "max", "(II)I", n_int_max, NS),
    N("java/lang/Math", "min", "(II)I", n_int_min, NS),
    N("java/lang/Math", "max", "(JJ)J", n_long_max, NS),
    N("java/lang/Math", "min", "(JJ)J", n_long_min, NS),
    N("java/lang/Math", "max", "(FF)F", n_m_max_f, NS),
    N("java/lang/Math", "min", "(FF)F", n_m_min_f, NS),
    N("java/lang/Math", "max", "(DD)D", n_m_max_d, NS),
    N("java/lang/Math", "min", "(DD)D", n_m_min_d, NS),
    N("java/lang/Math", "abs", "(D)D", n_m_abs_d, NS),
    N("java/lang/Math", "sqrt", "(D)D", n_m_sqrt, NS),
    N("java/lang/Math", "floor", "(D)D", n_m_floor, NS),
    N("java/lang/Math", "ceil", "(D)D", n_m_ceil, NS),
    N("java/lang/Math", "round", "(D)J", n_m_round_d, NS),
    N("java/lang/Math", "round", "(F)I", n_m_round_f, NS),
    N("java/lang/Math", "sin", "(D)D", n_m_sin, NS),
    N("java/lang/Math", "cos", "(D)D", n_m_cos, NS),
    N("java/lang/Math", "tan", "(D)D", n_m_tan, NS),
    N("java/lang/Math", "asin", "(D)D", n_m_asin, NS),
    N("java/lang/Math", "acos", "(D)D", n_m_acos, NS),
    N("java/lang/Math", "atan", "(D)D", n_m_atan, NS),
    N("java/lang/Math", "exp", "(D)D", n_m_exp, NS),
    N("java/lang/Math", "log", "(D)D", n_m_log, NS),
    N("java/lang/Math", "log10", "(D)D", n_m_log10, NS),
    N("java/lang/Math", "cbrt", "(D)D", n_m_cbrt, NS),
    N("java/lang/Math", "rint", "(D)D", n_m_rint, NS),
    N("java/lang/Math", "pow", "(DD)D", n_m_pow, NS),
    N("java/lang/Math", "atan2", "(DD)D", n_m_atan2, NS),
    N("java/lang/Math", "hypot", "(DD)D", n_m_hypot, NS),
    N("java/lang/Math", "random", "()D", n_m_random, NS),
    N("java/io/OutputStream", "<init>", "()V", n_os_init, 0),
    N("java/io/OutputStream", "write", "(I)V", 0, NA),
    N("java/io/OutputStream", "write", "([B)V", n_os_write_b, 0),
    N("java/io/OutputStream", "write", "([BII)V", n_os_write_bii, 0),
    N("java/io/OutputStream", "flush", "()V", n_os_noop, 0),
    N("java/io/OutputStream", "close", "()V", n_os_noop, 0),
    N("java/io/PrintStream", "write", "([B)V", n_ps_write_b, 0),
    N("java/io/PrintStream", "write", "([BII)V", n_ps_write_bii, 0),
    N("java/io/InputStream", "<init>", "()V", n_os_init, 0),
    N("java/io/InputStream", "read", "()I", 0, NA),
    N("java/io/InputStream", "read", "([B)I", n_is_read_b, 0),
    N("java/io/InputStream", "read", "([BII)I", n_is_read_bii, 0),
    N("java/io/InputStream", "available", "()I", n_is_available, 0),
    N("java/io/InputStream", "skip", "(J)J", n_is_skip, 0),
    N("java/io/InputStream", "close", "()V", n_os_noop, 0),
    N("java/io/StdIn", "<init>", "()V", n_os_init, 0),
    N("java/io/StdIn", "read", "()I", n_stdin_read, 0),
    N("java/io/StdIn", "read", "([BII)I", n_stdin_read_bii, 0),
    N("java/io/PrintStream", "<init>", "()V", n_ps_init, 0),
    N("java/io/PrintStream", "println", "()V", n_ps_println, 0),
    N("java/io/PrintStream", "println", "(Ljava/lang/String;)V", n_ps_println_s, 0),
    N("java/io/PrintStream", "print", "(Ljava/lang/String;)V", n_ps_print_s, 0),
    N("java/io/PrintStream", "println", "(Ljava/lang/Object;)V", n_ps_println_obj, 0),
    N("java/io/PrintStream", "print", "(Ljava/lang/Object;)V", n_ps_print_obj, 0),
    N("java/io/PrintStream", "println", "(I)V", n_ps_println_i, 0),
    N("java/io/PrintStream", "print", "(I)V", n_ps_print_i, 0),
    N("java/io/PrintStream", "println", "(J)V", n_ps_println_j, 0),
    N("java/io/PrintStream", "print", "(J)V", n_ps_print_j, 0),
    N("java/io/PrintStream", "println", "(C)V", n_ps_println_c, 0),
    N("java/io/PrintStream", "print", "(C)V", n_ps_print_c, 0),
    N("java/io/PrintStream", "println", "(Z)V", n_ps_println_z, 0),
    N("java/io/PrintStream", "print", "(Z)V", n_ps_print_z, 0),
    N("java/io/PrintStream", "println", "(F)V", n_ps_println_f, 0),
    N("java/io/PrintStream", "print", "(F)V", n_ps_print_f, 0),
    N("java/io/PrintStream", "println", "(D)V", n_ps_println_d, 0),
    N("java/io/PrintStream", "print", "(D)V", n_ps_print_d, 0),
    N("java/io/PrintStream", "println", "([C)V", n_ps_println_chars, 0),
    N("java/io/PrintStream", "print", "([C)V", n_ps_print_chars, 0),
    N("java/io/PrintStream", "flush", "()V", n_ps_flush, 0),
    N("java/io/PrintStream", "write", "(I)V", n_ps_write, 0),
    N("java/lang/System", "arraycopy", "(Ljava/lang/Object;ILjava/lang/Object;II)V", n_sys_arraycopy, NS),
    N("java/lang/System", "currentTimeMillis", "()J", n_sys_millis, NS),
    N("java/lang/System", "nanoTime", "()J", n_sys_nanos, NS),
    N("java/lang/System", "exit", "(I)V", n_sys_exit, NS),
    N("java/lang/System", "identityHashCode", "(Ljava/lang/Object;)I", n_sys_idhash, NS),
    N("java/lang/System", "getProperty", "(Ljava/lang/String;)Ljava/lang/String;", n_sys_getprop, NS),
    N("java/lang/System", "getProperty", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;", n_sys_getprop2, NS),
    N("java/lang/System", "lineSeparator", "()Ljava/lang/String;", n_sys_lineseparator, NS),
    N("java/lang/System", "gc", "()V", n_sys_gc, NS),
    N("java/lang/System", "load", "(Ljava/lang/String;)V", n_sys_load, NS),
    N("java/lang/System", "loadLibrary", "(Ljava/lang/String;)V", n_sys_loadlib, NS),
    N("java/lang/System", "getenv", "(Ljava/lang/String;)Ljava/lang/String;", n_sys_getenv, NS),
    N("java/lang/Integer", "numberOfLeadingZeros", "(I)I", n_int_nlz, NS),
    N("java/lang/Integer", "numberOfTrailingZeros", "(I)I", n_int_ntz, NS),
    N("java/lang/Integer", "highestOneBit", "(I)I", n_int_high, NS),
    N("java/lang/Integer", "lowestOneBit", "(I)I", n_int_low, NS),
    N("java/lang/Integer", "reverse", "(I)I", n_int_reverse, NS),
    N("java/lang/Integer", "reverseBytes", "(I)I", n_int_revbytes, NS),
    N("java/lang/Integer", "rotateLeft", "(II)I", n_int_rotl, NS),
    N("java/lang/Integer", "rotateRight", "(II)I", n_int_rotr, NS),
    N("java/lang/Integer", "hashCode", "(I)I", n_int_hash_s, NS),
    N("java/lang/Integer", "<init>", "(Ljava/lang/String;)V", n_int_init_s, 0),
    N("java/lang/Integer", "compareUnsigned", "(II)I", n_int_ucompare, NS),
    N("java/lang/Integer", "toUnsignedLong", "(I)J", n_int_toulong, NS),
    N("java/lang/Long", "bitCount", "(J)I", n_long_bitcount, NS),
    N("java/lang/Long", "signum", "(J)I", n_long_signum, NS),
    N("java/lang/Long", "numberOfLeadingZeros", "(J)I", n_long_nlz, NS),
    N("java/lang/Long", "numberOfTrailingZeros", "(J)I", n_long_ntz, NS),
    N("java/lang/Long", "toBinaryString", "(J)Ljava/lang/String;", n_long_tobin, NS),
    N("java/lang/Long", "toOctalString", "(J)Ljava/lang/String;", n_long_tooct, NS),
    N("java/lang/Long", "compareTo", "(Ljava/lang/Long;)I", n_long_compareto, 0),
    N("java/lang/Long", "compareTo", "(Ljava/lang/Object;)I", n_long_compareto, 0),
    N("java/lang/Long", "floatValue", "()F", n_long_tofloat, 0),
    N("java/lang/Long", "hashCode", "(J)I", n_long_hash_j, NS),
    N("java/lang/Long", "<init>", "(Ljava/lang/String;)V", n_long_init_s, 0),
    N("java/lang/Long", "valueOf", "(Ljava/lang/String;)Ljava/lang/Long;", n_long_valueof_s, NS),
    N("java/lang/Long", "parseLong", "(Ljava/lang/String;I)J", n_long_parse_r, NS),
    N("java/lang/Double", "<init>", "(Ljava/lang/String;)V", n_dbl_init_s, 0),
    N("java/lang/Double", "isInfinite", "(D)Z", n_dbl_isinf_d, NS),
    N("java/lang/Double", "isInfinite", "()Z", n_dbl_isinf, 0),
    N("java/lang/Double", "isFinite", "(D)Z", n_dbl_isfinite, NS),
    N("java/lang/Double", "compareTo", "(Ljava/lang/Double;)I", n_dbl_compareto, 0),
    N("java/lang/Double", "compareTo", "(Ljava/lang/Object;)I", n_dbl_compareto, 0),
    N("java/lang/Double", "floatValue", "()F", n_dbl_tofloat, 0),
    N("java/lang/Double", "longValue", "()J", n_dbl_tolong, 0),
    N("java/lang/Double", "shortValue", "()S", n_dbl_toshort, 0),
    N("java/lang/Double", "byteValue", "()B", n_dbl_tobyte, 0),
    N("java/lang/Double", "doubleToRawLongBits", "(D)J", n_dbl_tobits, NS),
    N("java/lang/Double", "hashCode", "(D)I", n_dbl_hash_d, NS),
    N("java/lang/Float", "<init>", "(F)V", n_flt_init_f, 0),
    N("java/lang/Float", "<init>", "(D)V", n_flt_init_d, 0),
    N("java/lang/Float", "<init>", "(Ljava/lang/String;)V", n_flt_init_s, 0),
    N("java/lang/Float", "isInfinite", "(F)Z", n_flt_isinf_f, NS),
    N("java/lang/Float", "isInfinite", "()Z", n_flt_isinf, 0),
    N("java/lang/Float", "isNaN", "()Z", n_flt_isnan_obj, 0),
    N("java/lang/Float", "compareTo", "(Ljava/lang/Float;)I", n_flt_compareto, 0),
    N("java/lang/Float", "compareTo", "(Ljava/lang/Object;)I", n_flt_compareto, 0),
    N("java/lang/Float", "longValue", "()J", n_flt_tolong, 0),
    N("java/lang/Float", "floatToIntBits", "(F)I", n_flt_bits, NS),
    N("java/lang/Float", "floatToRawIntBits", "(F)I", n_flt_bits, NS),
    N("java/lang/Float", "intBitsToFloat", "(I)F", n_flt_bits, NS),
    N("java/lang/Float", "hashCode", "(F)I", n_flt_hash_f, NS),
    N("java/lang/Math", "toDegrees", "(D)D", n_m_todeg, NS),
    N("java/lang/Math", "toRadians", "(D)D", n_m_torad, NS),
    N("java/lang/Math", "signum", "(D)D", n_m_signum, NS),
    N("java/lang/Math", "signum", "(F)F", n_m_signum_f, NS),
    N("java/lang/Math", "ulp", "(D)D", n_m_ulp, NS),
    N("java/lang/Math", "floorDiv", "(II)I", n_m_floordiv_i, NS),
    N("java/lang/Math", "floorMod", "(II)I", n_m_floormod_i, NS),
    N("java/lang/Math", "floorDiv", "(JJ)J", n_m_floordiv_j, NS),
    N("java/lang/Math", "floorMod", "(JJ)J", n_m_floormod_j, NS),
    N("java/lang/Math", "sinh", "(D)D", n_m_sinh, NS),
    N("java/lang/Math", "cosh", "(D)D", n_m_cosh, NS),
    N("java/lang/Math", "tanh", "(D)D", n_m_tanh, NS),
    N("java/lang/Math", "expm1", "(D)D", n_m_expm1, NS),
    N("java/lang/Math", "log1p", "(D)D", n_m_log1p, NS),
    N("java/lang/Thread", "<init>", "(Ljava/lang/String;)V", n_thr_init3_s, 0),
    N("java/lang/Thread", "<init>", "(Ljava/lang/Runnable;Ljava/lang/String;)V", n_thr_init3_rs, 0),
    N("java/lang/Thread", "setName", "(Ljava/lang/String;)V", n_thr_setname3, 0),
    N("java/lang/Thread", "getId", "()J", n_thr_id, 0),
    N("java/lang/Thread", "getPriority", "()I", n_thr_prio, 0),
    N("java/lang/Thread", "setPriority", "(I)V", n_thr_setprio, 0),
    N("java/lang/Thread", "toString", "()Ljava/lang/String;", n_thr_tostr, 0),
    N("java/lang/Throwable", "printStackTrace", "(Ljava/io/PrintWriter;)V", n_th_print_pw, 0),
    N("java/lang/Runtime", "addShutdownHook", "(Ljava/lang/Thread;)V", n_rt_addhook, 0),
    N("java/lang/Class", "getDeclaredFields", "()[Ljava/lang/reflect/Field;", n_cls_declfields, 0),
    N("java/lang/Class", "getFields", "()[Ljava/lang/reflect/Field;", n_cls_fields, 0),
    N("java/lang/Class", "getDeclaredMethods", "()[Ljava/lang/reflect/Method;", n_cls_declmethods, 0),
    N("java/lang/Class", "getMethods", "()[Ljava/lang/reflect/Method;", n_cls_methods, 0),
    N("java/lang/Class", "getDeclaredConstructors", "()[Ljava/lang/reflect/Constructor;", n_cls_declctors, 0),
    N("java/lang/Class", "getConstructors", "()[Ljava/lang/reflect/Constructor;", n_cls_ctors, 0),
    N("java/lang/Class", "getDeclaredField", "(Ljava/lang/String;)Ljava/lang/reflect/Field;", n_cls_declfield, 0),
    N("java/lang/Class", "getField", "(Ljava/lang/String;)Ljava/lang/reflect/Field;", n_cls_field, 0),
    N("java/lang/Class", "getDeclaredMethod", "(Ljava/lang/String;[Ljava/lang/Class;)Ljava/lang/reflect/Method;", n_cls_declmethod, NVA),
    N("java/lang/Class", "getMethod", "(Ljava/lang/String;[Ljava/lang/Class;)Ljava/lang/reflect/Method;", n_cls_method, NVA),
    N("java/lang/Class", "getDeclaredConstructor", "([Ljava/lang/Class;)Ljava/lang/reflect/Constructor;", n_cls_declctor, NVA),
    N("java/lang/Class", "getConstructor", "([Ljava/lang/Class;)Ljava/lang/reflect/Constructor;", n_cls_ctor, NVA),
    N("java/lang/Class", "getModifiers", "()I", n_cls_modifiers, 0),
    N("java/lang/Class", "getInterfaces", "()[Ljava/lang/Class;", n_cls_interfaces, 0),
    N("java/lang/Class", "isPrimitive", "()Z", n_cls_isprim, 0),
    N("java/lang/Class", "getComponentType", "()Ljava/lang/Class;", n_cls_component, 0),
    N("java/lang/Class", "isAssignableFrom", "(Ljava/lang/Class;)Z", n_cls_assignable, 0),
    N("java/lang/Class", "isEnum", "()Z", n_cls_isenum, 0),
    N("java/lang/Class", "cast", "(Ljava/lang/Object;)Ljava/lang/Object;", n_cls_cast, 0),
    N("java/lang/Class", "getTypeName", "()Ljava/lang/String;", n_cls_gettypename, 0),
    N("java/lang/Class", "getCanonicalName", "()Ljava/lang/String;", n_cls_gettypename, 0),
    N("java/lang/String", "replaceAll", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;", n_str_replaceall, 0),
    N("java/lang/String", "replaceFirst", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;", n_str_replacefirst, 0),
    N("java/lang/String", "split", "(Ljava/lang/String;I)[Ljava/lang/String;", n_str_split2, 0),
    N("java/lang/String", "repeat", "(I)Ljava/lang/String;", n_str_repeat, 0),
    N("java/lang/String", "strip", "()Ljava/lang/String;", n_str_strip, 0),
    N("java/lang/String", "stripLeading", "()Ljava/lang/String;", n_str_stripl, 0),
    N("java/lang/String", "stripTrailing", "()Ljava/lang/String;", n_str_stript, 0),
    N("java/lang/String", "isBlank", "()Z", n_str_isblank, 0),
    N("java/lang/String", "regionMatches", "(ILjava/lang/String;II)Z", n_str_region, 0),
    N("java/lang/String", "regionMatches", "(ZILjava/lang/String;II)Z", n_str_region_ic, 0),
    N("java/lang/String", "codePointAt", "(I)I", n_str_codepoint, 0),
    N("java/lang/String", "getBytes", "(Ljava/lang/String;)[B", n_str_getbytes_name, 0),
    N("java/lang/String", "getBytes", "(Ljava/nio/charset/Charset;)[B", n_str_getbytes_cs, 0),
    N("java/lang/String", "<init>", "([BLjava/lang/String;)V", n_str_init_b_name, 0),
    N("java/lang/String", "<init>", "([BLjava/nio/charset/Charset;)V", n_str_init_b_cs, 0),
    N("java/lang/String", "<init>", "([BIILjava/lang/String;)V", n_str_init_b3_name, 0),
    N("java/lang/String", "<init>", "([BIILjava/nio/charset/Charset;)V", n_str_init_b3_cs, 0),
    N("java/lang/Short", "compare", "(SS)I", n_short_compare, NS),
    N("java/lang/Byte", "compare", "(BB)I", n_short_compare, NS),
    N("java/lang/Runtime", "getRuntime", "()Ljava/lang/Runtime;", n_rt_get, NS),
    N("java/lang/Runtime", "freeMemory", "()J", n_rt_free, 0),
    N("java/lang/Runtime", "totalMemory", "()J", n_rt_total, 0),
    N("java/lang/Runtime", "maxMemory", "()J", n_rt_total, 0),
    N("java/lang/Runtime", "gc", "()V", n_sys_gc, 0),
    N("java/lang/Runtime", "exit", "(I)V", n_rt_exit, 0),
    N("java/lang/Runtime", "exec", "(Ljava/lang/String;)Ljava/lang/Process;", n_rt_exec_s, 0),
    N("java/lang/Runtime", "exec", "([Ljava/lang/String;)Ljava/lang/Process;", n_rt_exec_a, 0),
    N("java/lang/Runtime", "availableProcessors", "()I", n_rt_procs, 0),
    N("java/lang/Throwable", "<init>", "()V", n_th_init, 0),
    N("java/lang/Throwable", "<init>", "(Ljava/lang/String;)V", n_th_init_s, 0),
    N("java/lang/Throwable", "<init>", "(Ljava/lang/String;Ljava/lang/Throwable;)V", n_th_init_sc, 0),
    N("java/lang/Throwable", "<init>", "(Ljava/lang/Throwable;)V", n_th_init_c, 0),
    N("java/lang/Throwable", "getMessage", "()Ljava/lang/String;", n_th_getmessage, 0),
    N("java/lang/Throwable", "getLocalizedMessage", "()Ljava/lang/String;", n_th_getmessage, 0),
    N("java/lang/Throwable", "getCause", "()Ljava/lang/Throwable;", n_th_getcause, 0),
    N("java/lang/Throwable", "initCause", "(Ljava/lang/Throwable;)Ljava/lang/Throwable;", n_th_initcause, 0),
    N("java/lang/Throwable", "fillInStackTrace", "()Ljava/lang/Throwable;", n_th_fill, 0),
    N("java/lang/Throwable", "toString", "()Ljava/lang/String;", n_th_tostring, 0),
    N("java/lang/Throwable", "printStackTrace", "()V", n_th_print, 0),
    N("java/lang/Throwable", "printStackTrace", "(Ljava/io/PrintStream;)V", n_th_print_ps, 0),
    N("java/lang/Throwable", "addSuppressed", "(Ljava/lang/Throwable;)V", n_th_addsup, 0),
    N("java/lang/Throwable", "getSuppressed", "()[Ljava/lang/Throwable;", n_th_getsup, 0),
    N("java/lang/Throwable", "getStackTrace", "()[Ljava/lang/StackTraceElement;", n_th_getst, 0),
    N("java/lang/Enum", "<init>", "(Ljava/lang/String;I)V", n_enum_init, 0),
    N("java/lang/Enum", "name", "()Ljava/lang/String;", n_enum_name, 0),
    N("java/lang/Enum", "toString", "()Ljava/lang/String;", n_enum_name, 0),
    N("java/lang/Enum", "ordinal", "()I", n_enum_ordinal, 0),
    N("java/lang/Enum", "compareTo", "(Ljava/lang/Object;)I", n_enum_compareto, 0),
    N("java/lang/Enum", "compareTo", "(Ljava/lang/Enum;)I", n_enum_compareto, 0),
    N("java/lang/Enum", "hashCode", "()I", n_enum_hash, 0),
    N("java/lang/Enum", "valueOf", "(Ljava/lang/Class;Ljava/lang/String;)Ljava/lang/Enum;", n_enum_valueof, NS),
    N("java/lang/Thread", "<init>", "()V", n_thr_init3, 0),
    N("java/lang/Thread", "<init>", "(Ljava/lang/Runnable;)V", n_thr_init3_r, 0),
    N("java/lang/Thread", "run", "()V", n_thr_run, 0),
    N("java/lang/Thread", "start", "()V", n_thr_start, 0),
    N("java/lang/Thread", "currentThread", "()Ljava/lang/Thread;", n_thr_current, NS),
    N("java/lang/Thread", "sleep", "(J)V", n_thr_sleep, NS),
    N("java/lang/Thread", "getName", "()Ljava/lang/String;", n_thr_getname3, 0),
    N("java/lang/Thread", "join", "()V", n_thr_join, 0),
    N("java/lang/Thread", "yield", "()V", n_thr_yield, NS),
    N("java/lang/Thread", "isAlive", "()Z", n_thr_false, 0),
    N("java/lang/Thread", "interrupt", "()V", n_thr_yield, 0),
    N("java/lang/Thread", "setDaemon", "(Z)V", n_thr_yield, 0),
    { 0 }
};

/* StringBuilder and StringBuffer share their natives; the descriptors that return the builder are built per class */
typedef struct SbDef { const char *name, *args; int ret; NativeFn fn; } SbDef;   /* ret: 1 returns the builder, 0 other */
static const SbDef sbdefs[] = {
    { "<init>", "()V", 0, n_sb_init },
    { "<init>", "(I)V", 0, n_sb_init_i },
    { "<init>", "(Ljava/lang/String;)V", 0, n_sb_init_s },
    { "append", "(Ljava/lang/String;)", 1, n_sb_append_s },
    { "append", "(Ljava/lang/Object;)", 1, n_sb_append_obj },
    { "append", "(Ljava/lang/CharSequence;)", 1, n_sb_append_cs },
    { "append", "(I)", 1, n_sb_append_i },
    { "append", "(J)", 1, n_sb_append_j },
    { "append", "(C)", 1, n_sb_append_c },
    { "append", "(Z)", 1, n_sb_append_z },
    { "append", "(F)", 1, n_sb_append_f },
    { "append", "(D)", 1, n_sb_append_d },
    { "append", "([C)", 1, n_sb_append_chars },
    { "append", "([CII)", 1, n_sb_append_chars3 },
    { "toString", "()Ljava/lang/String;", 0, n_sb_tostring },
    { "length", "()I", 0, n_sb_length },
    { "capacity", "()I", 0, n_sb_capacity },
    { "charAt", "(I)C", 0, n_sb_charat },
    { "setCharAt", "(IC)V", 0, n_sb_setcharat },
    { "setLength", "(I)V", 0, n_sb_setlength },
    { "reverse", "()", 1, n_sb_reverse },
    { "insert", "(ILjava/lang/String;)", 1, n_sb_insert_s },
    { "insert", "(ILjava/lang/Object;)", 1, n_sb_insert_obj },
    { "insert", "(IC)", 1, n_sb_insert_c },
    { "insert", "(II)", 1, n_sb_insert_i },
    { "insert", "(IZ)", 1, n_sb_insert_z },
    { "delete", "(II)", 1, n_sb_delete },
    { "deleteCharAt", "(I)", 1, n_sb_deletecharat },
    { "replace", "(IILjava/lang/String;)", 1, n_sb_replace },
    { "indexOf", "(Ljava/lang/String;)I", 0, n_sb_indexof },
    { "substring", "(I)Ljava/lang/String;", 0, n_sb_substring1 },
    { "substring", "(II)Ljava/lang/String;", 0, n_sb_substring2 },
    { "ensureCapacity", "(I)V", 0, n_sb_ensure },
    { 0 }
};

static const ClsDef *find_def(const char *name)
{
    int i;
    for (i = 0; clsdefs[i].name; i++) if (!strcmp(clsdefs[i].name, name)) return &clsdefs[i];
    return 0;
}

static void add_method(JMethod *m, JClass *c, const char *name, const char *desc, NativeFn fn, int flags)
{
    m->name = jstrdup(name);
    m->desc = jstrdup(desc);
    m->owner = c;
    m->vindex = -1;
    m->flags = ACC_PUBLIC | ((flags & NS) ? ACC_STATIC : 0) | ((flags & NA) ? ACC_ABSTRACT : ACC_NATIVE) | ((flags & NVA) ? 0x80 : 0);
    m->native = fn;
    vm_desc_counts(desc, &m->nargs, &m->nret);
    if (!(flags & NS)) m->nargs++;
}

static JClass *make_builtin(JVM *vm, const char *name, const char *super, const char *ifaces, int extra, const char *refs, int flags, const char *statics)
{
    JClass *c = vm_loaded(vm, name);
    int i, n, nm = 0, sb = 0, base;
    char buf[400];
    if (c) return c;
    c = vm_new_class(vm, name);
    if (!c) return 0;
    c->builtin = 1;
    c->flags = flags;
    if (!strcmp(name, "java/lang/Object")) vm->c_object = c;
    if (super) { c->super = vm_find_class(vm, super); if (!c->super) return 0; }
    if (ifaces) {
        const char *p = ifaces;
        int cnt = 1;
        for (i = 0; ifaces[i]; i++) if (ifaces[i] == ',') cnt++;
        c->ifaces = (JClass **)calloc(cnt + 1, sizeof(JClass *));
        for (i = 0; i < cnt; i++) {
            int k = 0;
            while (*p && *p != ',') buf[k++] = *p++;
            buf[k] = 0;
            if (*p == ',') p++;
            c->ifaces[i] = vm_find_class(vm, buf);
        }
        c->niface = cnt;
    }
    /* methods */
    for (i = 0; natives[i].cls; i++) if (!strcmp(natives[i].cls, name)) nm++;
    if (!strcmp(name, "java/lang/StringBuilder") || !strcmp(name, "java/lang/StringBuffer")) { sb = 1; for (i = 0; sbdefs[i].name; i++) nm++; }
    c->methods = (JMethod *)calloc(nm + 1, sizeof(JMethod));
    n = 0;
    for (i = 0; natives[i].cls; i++)
        if (!strcmp(natives[i].cls, name)) { add_method(&c->methods[n], c, natives[i].name, natives[i].desc, natives[i].fn, natives[i].flags); n++; }
    if (sb) {
        for (i = 0; sbdefs[i].name; i++) {
            char d[300];
            if (sbdefs[i].ret) sprintf(d, "%sL%s;", sbdefs[i].args, name); else strcpy(d, sbdefs[i].args);
            add_method(&c->methods[n], c, sbdefs[i].name, d, sbdefs[i].fn, 0);
            n++;
        }
    }
    c->nmethods = n;
    /* fields */
    base = c->super ? c->super->nslots : 0;
    c->nslots = base + extra;
    c->slotref = (char *)calloc(c->nslots + 1, 1);
    if (c->super && c->super->slotref) memcpy(c->slotref, c->super->slotref, base);
    for (i = 0; i < extra && refs && refs[i]; i++) if (refs[i] == '1') c->slotref[base + i] = 1;
    if (statics) {
        const char *p = statics;
        int cnt = 1, k;
        for (i = 0; statics[i]; i++) if (statics[i] == ',') cnt++;
        c->fields = (JField *)calloc(cnt + 1, sizeof(JField));
        c->statics = (int *)calloc(cnt * 2 + 2, 4);
        c->staticref = (char *)calloc(cnt * 2 + 2, 1);
        k = 0;
        for (i = 0; i < cnt; i++) {
            char fn[64], fd[64];
            int q = 0;
            JField *f = &c->fields[i];
            while (*p && *p != ':') fn[q++] = *p++;
            fn[q] = 0;
            p++;
            q = 0;
            while (*p && *p != ',') fd[q++] = *p++;
            fd[q] = 0;
            if (*p == ',') p++;
            f->name = jstrdup(fn); f->desc = jstrdup(fd); f->flags = ACC_PUBLIC | ACC_STATIC | ACC_FINAL; f->owner = c;
            f->wide = fd[0] == 'J' || fd[0] == 'D';
            f->isref = fd[0] == 'L' || fd[0] == '[';
            f->slot = k;
            if (f->isref) c->staticref[k] = 1;
            k += f->wide ? 2 : 1;
        }
        c->nfields = cnt;
        c->nstatics = k;
    }
    vm_build_vtable(c);
    c->state = 1;
    return c;
}

JClass *vm_define_builtin(JVM *vm, const char *name)
{
    const ClsDef *d = find_def(name);
    int i;
    JClass *c;
    if (d) {
        c = make_builtin(vm, d->name, d->super, d->ifaces, d->extra, d->refs, d->flags, d->statics);
        if (c) {
            if (!strcmp(name, "java/lang/String")) vm->c_string = c;
            else if (!strcmp(name, "java/lang/Class")) vm->c_class = c;
            else if (!strcmp(name, "java/lang/Throwable")) vm->c_throwable = c;
        }
        return c;
    }
    for (i = 0; excdefs[i]; i += 2) {
        if (!strcmp(excdefs[i], name)) return make_builtin(vm, name, excdefs[i + 1], 0, 0, 0, ACC_PUBLIC, 0);
    }
    return 0;
}

static void set_static_d(JClass *c, const char *name, unsigned hi, unsigned lo)
{
    int i;
    for (i = 0; i < c->nfields; i++) if (!strcmp(c->fields[i].name, name)) { c->statics[c->fields[i].slot] = (int)hi; if (c->fields[i].wide) c->statics[c->fields[i].slot + 1] = (int)lo; }
}

static void set_type_field(JVM *vm, JClass *c, int ch)
{
    int i;
    JClass *p = prim_class(vm, ch);
    if (!p) return;
    for (i = 0; i < c->nfields; i++) if (!strcmp(c->fields[i].name, "TYPE")) c->statics[c->fields[i].slot] = vm_class_mirror(vm, p);
}
typedef struct { const char *n; int ch; } PrimEnt;
int vm_builtin_init(JVM *vm, JClass *c)
{
    const char *n = c->name;
    if (!strncmp(n, "java/lang/", 10)) {
        static const PrimEnt pt[] = { { "Integer", 'I' }, { "Long", 'J' }, { "Short", 'S' }, { "Byte", 'B' }, { "Float", 'F' }, { "Double", 'D' }, { "Character", 'C' }, { "Boolean", 'Z' }, { "Void", 'V' }, { 0, 0 } };
        int k;
        for (k = 0; pt[k].n; k++) if (!strcmp(n + 10, pt[k].n)) set_type_field(vm, c, pt[k].ch);
    }
    if (!strcmp(n, "java/lang/Integer")) { set_static_d(c, "MAX_VALUE", 0x7fffffff, 0); set_static_d(c, "MIN_VALUE", 0x80000000u, 0); }
    else if (!strcmp(n, "java/lang/Long")) { set_static_d(c, "MAX_VALUE", 0x7fffffff, 0xffffffffu); set_static_d(c, "MIN_VALUE", 0x80000000u, 0); }
    else if (!strcmp(n, "java/lang/Short")) { set_static_d(c, "MAX_VALUE", 32767, 0); set_static_d(c, "MIN_VALUE", (unsigned)-32768, 0); }
    else if (!strcmp(n, "java/lang/Byte")) { set_static_d(c, "MAX_VALUE", 127, 0); set_static_d(c, "MIN_VALUE", (unsigned)-128, 0); }
    else if (!strcmp(n, "java/lang/Character")) { set_static_d(c, "MAX_VALUE", 0xffff, 0); set_static_d(c, "MIN_VALUE", 0, 0); }
    else if (!strcmp(n, "java/lang/Float")) {
        set_static_d(c, "MAX_VALUE", 0x7f7fffff, 0); set_static_d(c, "MIN_VALUE", 1, 0); set_static_d(c, "NaN", 0x7fc00000, 0);
        set_static_d(c, "POSITIVE_INFINITY", 0x7f800000, 0); set_static_d(c, "NEGATIVE_INFINITY", 0xff800000u, 0);
    } else if (!strcmp(n, "java/lang/Double")) {
        set_static_d(c, "MAX_VALUE", 0x7fefffff, 0xffffffffu); set_static_d(c, "MIN_VALUE", 0, 1); set_static_d(c, "NaN", 0x7ff80000, 0);
        set_static_d(c, "POSITIVE_INFINITY", 0x7ff00000, 0); set_static_d(c, "NEGATIVE_INFINITY", 0xfff00000u, 0);
    } else if (!strcmp(n, "java/lang/Math")) { set_static_d(c, "PI", 0x400921FB, 0x54442D18); set_static_d(c, "E", 0x4005BF0A, 0x8B145769); }
    else if (!strcmp(n, "java/lang/Boolean")) {
        int t = vm_new_object(vm, c), f;
        if (!t) return 0;
        OBJ(t)->d[0] = 1;
        f = vm_new_object(vm, c);
        if (!f) return 0;
        c->statics[0] = t; c->statics[1] = f;
    } else if (!strcmp(n, "java/lang/System")) {
        JClass *ps = K(vm, "java/io/PrintStream");
        int o, e;
        if (!ps) return 0;
        o = vm_new_object(vm, ps);
        e = vm_new_object(vm, ps);
        if (!o || !e) return 0;
        OBJ(o)->d[0] = 1; OBJ(e)->d[0] = 2;
        c->statics[0] = o; c->statics[1] = e;
        { JClass *si = K(vm, "java/io/StdIn"); int in; if (!si) return 0; in = vm_new_object(vm, si); if (!in) return 0; c->statics[2] = in; }
    }
    return 1;
}

void vm_register_natives(JVM *vm)
{
    vm_define_builtin(vm, "java/lang/Object");
    vm_define_builtin(vm, "java/lang/String");
    vm_define_builtin(vm, "java/lang/Class");
    vm_define_builtin(vm, "java/lang/Throwable");
}

#include "jlib2.c"
