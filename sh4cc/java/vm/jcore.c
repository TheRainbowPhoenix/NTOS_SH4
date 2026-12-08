/* jcore.c: heap, class loading and linking */
#include "jvm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ memory */
static void *xalloc(int n)
{
    void *p = malloc(n > 0 ? n : 1);
    if (p) memset(p, 0, n);
    return p;
}
char *jstrdup(const char *s)
{
    int n = (int)strlen(s);
    char *p = (char *)xalloc(n + 1);
    if (p) memcpy(p, s, n + 1);
    return p;
}

JVM *vm_new(long heapbytes)
{
    JVM *vm = (JVM *)xalloc((int)sizeof(JVM));
    if (!vm) return 0;
    vm->hcap = 4096;
    vm->heap = (Obj **)xalloc(vm->hcap * (int)sizeof(Obj *));
    vm->nstack = J_DEFSTACK;
    vm->stack = (int *)xalloc(vm->nstack * 4);
    vm->maxframes = J_MAXFRAMES;
    vm->frames = (Frame *)xalloc(vm->maxframes * (int)sizeof(Frame));
    vm->limit = heapbytes > 0 ? heapbytes : 4L * 1024 * 1024;
    vm->classpath = jstrdup(".");
    if (!vm->heap || !vm->stack || !vm->frames) return 0;
    vm->sp = vm->stack;
    vm_register_natives(vm);
    return vm;
}
void vm_free(JVM *vm)
{
    int i;
    if (!vm) return;
    for (i = 1; i < vm->hcap; i++) if (vm->heap[i]) free(vm->heap[i]);
    free(vm->heap);
    free(vm->stack);
    free(vm);
}

Obj *H(JVM *vm, int h)
{
#ifdef J_BTU
    return (Obj *)h;
#else
    if (h <= 0 || h >= vm->hcap) return 0;
    return vm->heap[h];
#endif
}

int vm_obj_live(JVM *vm, int v)
{
#ifdef J_BTU
    Obj *o;
    int ix;
    if ((v & 3) || (unsigned)v < vm->lo || (unsigned)v >= vm->hi) return 0;
    o = (Obj *)v;
    ix = OIDX(o);
    return ix > 0 && ix < vm->hcap && vm->heap[ix] == o;
#else
    return v > 0 && v < vm->hcap && vm->heap[v];
#endif
}

static int alloc_handle(JVM *vm, Obj *o)
{
    int i, n;
    for (n = 0; n < 2; n++) {
        for (i = vm->hhint; i < vm->hcap; i++) {
            if (i > 0 && !vm->heap[i]) {
#ifdef J_BTU
                OIDX(o) = i;
#endif
                vm->heap[i] = o; vm->hhint = i + 1; vm->hused++;
#ifdef J_BTU
                return (int)o;
#else
                return i;
#endif
            }
        }
        vm->hhint = 1;
        if (n == 0) {                           /* table full: grow it (GC runs at safepoints, not here) */
            int ncap = vm->hcap * 2;
            Obj **nh = (Obj **)xalloc(ncap * (int)sizeof(Obj *));
            if (!nh) return 0;
            memcpy(nh, vm->heap, vm->hcap * (int)sizeof(Obj *));
            free(vm->heap);
            vm->heap = nh;
            i = vm->hcap;
            vm->hcap = ncap;
            vm->hhint = i;
        }
    }
    return 0;
}

static int alloc_obj(JVM *vm, JClass *c, int len, int bytes)
{
    Obj *o;
    int h;
    if (bytes < 0 || vm->total + bytes > vm->limit * 4 || (vm->bytes + bytes > vm->limit && vm->total > vm->limit)) {
        vm_throw(vm, "java/lang/OutOfMemoryError", "Java heap space");
        return 0;
    }
#ifdef J_BTU
    {
        char *raw = (char *)malloc(OHDR + 8 + bytes + 8);
        if (!raw) { vm_throw(vm, "java/lang/OutOfMemoryError", "malloc"); return 0; }
        memset(raw, 0, OHDR + 8 + bytes + 8);
        o = (Obj *)(raw + OHDR);
        if ((unsigned)raw < vm->lo || !vm->lo) vm->lo = (unsigned)raw;
        if ((unsigned)raw + OHDR + 8 + bytes + 8 > vm->hi) vm->hi = (unsigned)raw + OHDR + 8 + bytes + 8;
    }
#else
    o = (Obj *)malloc((int)sizeof(Obj) + bytes + 8);
    if (!o) { vm_throw(vm, "java/lang/OutOfMemoryError", "malloc"); return 0; }
    memset(o, 0, (int)sizeof(Obj) + bytes + 8);
#endif
    o->cls = c;
    o->len = len;
    OSIZE(o) = bytes;
#ifndef J_BTU
    {
        char *p = (char *)(o + 1);
        o->d = (int *)p;
    }
#endif
    h = alloc_handle(vm, o);
    if (!h) { vm_throw(vm, "java/lang/OutOfMemoryError", "handles"); return 0; }
    vm->bytes += bytes + (int)sizeof(Obj);
    vm->total += bytes + (int)sizeof(Obj);
    if (vm->bytes > vm->limit / 2) vm->gc_pending = 1;
    return h;
}

int vm_new_object(JVM *vm, JClass *c)
{
    return alloc_obj(vm, c, -1, c->nslots * 4);
}
static int elem_size(int et)
{
    switch (et) {
    case 'B': case 'Z': return 1;
    case 'C': case 'S': return 2;
    case 'J': case 'D': return 8;
    default: return 4;
    }
}
int vm_new_array(JVM *vm, JClass *ac, int len)
{
    if (len < 0) { char nm_[16]; sprintf(nm_, "%d", len); vm_throw(vm, "java/lang/NegativeArraySizeException", nm_); return 0; }
    if (len > 0x1000000) { vm_throw(vm, "java/lang/OutOfMemoryError", "Java heap space"); return 0; }
    return alloc_obj(vm, ac, len, ((len * elem_size(ac->etype)) + 3) & ~3);
}

/* ------------------------------------------------------------------ pins and collection */
int vm_pin(JVM *vm, int h)
{
    if (vm->npins >= vm->cappins) {
        int nc = vm->cappins ? vm->cappins * 2 : 64;
        int *np = (int *)xalloc(nc * 4);
        if (!np) return 0;
        if (vm->pins) { memcpy(np, vm->pins, vm->npins * 4); free(vm->pins); }
        vm->pins = np;
        vm->cappins = nc;
    }
    vm->pins[vm->npins++] = h;
    return h;
}
void vm_unpin(JVM *vm, int n) { vm->npins -= n; if (vm->npins < 0) vm->npins = 0; }

static void mark(JVM *vm, int h)
{
    int *work;
    int nw = 0, cap = 256;
    work = (int *)xalloc(cap * 4);
    if (!work) return;
    work[nw++] = h;
    while (nw) {
        Obj *o;
        h = work[--nw];
        o = H(vm, h);
        if (!o || OMARK(o)) continue;
        OMARK(o) = 1;
        if (o->len >= 0) {
            if (o->cls->etype == 'L' || o->cls->etype == '[') {
                int i;
                for (i = 0; i < o->len; i++) {
                    int c = o->d[i];
                    if (vm_obj_live(vm, c) && !OMARK(H(vm, c))) {
                        if (nw >= cap) {
                            int *nwk = (int *)xalloc(cap * 8);
                            memcpy(nwk, work, nw * 4);
                            free(work);
                            work = nwk;
                            cap *= 2;
                        }
                        work[nw++] = c;
                    }
                }
            }
        } else {
            JClass *c = o->cls;
            int i;
            for (i = 0; i < c->nslots; i++) {
                if (c->slotref && c->slotref[i]) {
                    int r = o->d[i];
                    if (vm_obj_live(vm, r) && !OMARK(H(vm, r))) {
                        if (nw >= cap) {
                            int *nwk = (int *)xalloc(cap * 8);
                            memcpy(nwk, work, nw * 4);
                            free(work);
                            work = nwk;
                            cap *= 2;
                        }
                        work[nw++] = r;
                    }
                }
            }
        }
    }
    free(work);
}

void vm_gc(JVM *vm, int *sp)
{
    int i, k;
    for (i = 1; i < vm->hcap; i++) if (vm->heap[i]) OMARK(vm->heap[i]) = 0;
    /* roots: the whole thread stack (conservative), statics, interned strings, pins, class mirrors, the pending exception */
    for (i = 0; sp && vm->stack + i < sp; i++) {
        int v = vm->stack[i];
        if (vm_obj_live(vm, v)) mark(vm, v);
    }
    for (k = 0; k < vm->nclasses; k++) {
        JClass *c = vm->classes[k];
        for (i = 0; i < c->nstatics; i++) {
            int v = c->statics[i];
            if (c->staticref && c->staticref[i] && vm_obj_live(vm, v)) mark(vm, v);
        }
        if (c->mirror) mark(vm, c->mirror);
    }
    for (i = 0; i < 1024; i++) if (vm->strings[i]) mark(vm, vm->strings[i]);
    for (i = 0; i < vm->npins; i++) mark(vm, vm->pins[i]);
    if (vm->exc) mark(vm, vm->exc);
    vm->hused = 0;
    for (i = 1; i < vm->hcap; i++) {
        Obj *o = vm->heap[i];
        if (!o) continue;
        if (!OMARK(o)) {
            vm->total -= OSIZE(o) + (int)sizeof(Obj);
#ifdef J_BTU
            free((char *)o - OHDR);
#else
            free(o);
#endif
            vm->heap[i] = 0;
        } else vm->hused++;
    }
    vm->bytes = 0;
    vm->hhint = 1;
    vm->gc_pending = 0;
    vm->ncollect++;
}

/* ------------------------------------------------------------------ strings */
int vm_new_string_chars(JVM *vm, const unsigned short *chars, int n)
{
    int arr, s;
    JClass *ac = vm_array_class(vm, "[C");
    Obj *o;
    if (!ac) return 0;
    arr = vm_new_array(vm, ac, n);
    if (!arr) return 0;
    vm_pin(vm, arr);
    if (n) memcpy((char *)H(vm, arr)->d, chars, n * 2);
    s = vm_new_object(vm, vm->c_string);
    vm_unpin(vm, 1);
    if (!s) return 0;
    o = H(vm, s);
    o->d[0] = arr;
    return s;
}
int vm_new_string(JVM *vm, const char *u)          /* UTF-8 (or modified UTF-8) to UTF-16 */
{
    int n = (int)strlen(u), i = 0, k = 0, s;
    unsigned short *buf = (unsigned short *)xalloc((n + 1) * 2);
    if (!buf) return 0;
    while (i < n) {
        unsigned c = (unsigned char)u[i++];
        if (c < 0x80) buf[k++] = (unsigned short)c;
        else if ((c & 0xE0) == 0xC0 && i < n) { buf[k++] = (unsigned short)(((c & 31) << 6) | (u[i] & 63)); i++; }
        else if ((c & 0xF0) == 0xE0 && i + 1 < n) { buf[k++] = (unsigned short)(((c & 15) << 12) | ((u[i] & 63) << 6) | (u[i + 1] & 63)); i += 2; }
        else if ((c & 0xF8) == 0xF0 && i + 2 < n) {
            unsigned cp = ((c & 7) << 18) | ((u[i] & 63) << 12) | ((u[i + 1] & 63) << 6) | (u[i + 2] & 63);
            i += 3;
            cp -= 0x10000;
            buf[k++] = (unsigned short)(0xD800 + (cp >> 10));
            buf[k++] = (unsigned short)(0xDC00 + (cp & 0x3FF));
        } else buf[k++] = (unsigned short)c;
    }
    s = vm_new_string_chars(vm, buf, k);
    free(buf);
    return s;
}
int vm_string_len(JVM *vm, int h)
{
    Obj *o = H(vm, h), *a;
    if (!o) return 0;
    a = H(vm, o->d[0]);
    return a ? a->len : 0;
}
unsigned short *vm_string_chars(JVM *vm, int h)
{
    Obj *o = H(vm, h), *a;
    static unsigned short empty[2];
    if (!o) return empty;
    a = H(vm, o->d[0]);
    return a ? (unsigned short *)a->d : empty;
}
int vm_string_utf8(JVM *vm, int h, char *out, int max)
{
    int n = vm_string_len(vm, h), i, k = 0;
    unsigned short *c = vm_string_chars(vm, h);
    for (i = 0; i < n; i++) {
        unsigned v = c[i];
        if (v >= 0xD800 && v < 0xDC00 && i + 1 < n && c[i + 1] >= 0xDC00 && c[i + 1] < 0xE000) {
            v = 0x10000 + ((v - 0xD800) << 10) + (c[i + 1] - 0xDC00);
            i++;
        }
        if (v < 0x80) { if (k + 1 >= max) break; out[k++] = (char)v; }
        else if (v < 0x800) { if (k + 2 >= max) break; out[k++] = (char)(0xC0 | (v >> 6)); out[k++] = (char)(0x80 | (v & 63)); }
        else if (v < 0x10000) { if (k + 3 >= max) break; out[k++] = (char)(0xE0 | (v >> 12)); out[k++] = (char)(0x80 | ((v >> 6) & 63)); out[k++] = (char)(0x80 | (v & 63)); }
        else { if (k + 4 >= max) break; out[k++] = (char)(0xF0 | (v >> 18)); out[k++] = (char)(0x80 | ((v >> 12) & 63)); out[k++] = (char)(0x80 | ((v >> 6) & 63)); out[k++] = (char)(0x80 | (v & 63)); }
    }
    out[k] = 0;
    return k;
}
static int str_hash(JVM *vm, int h)
{
    int n = vm_string_len(vm, h), i, x = 0;
    unsigned short *c = vm_string_chars(vm, h);
    for (i = 0; i < n; i++) x = 31 * x + c[i];
    return x;
}
static int str_equal(JVM *vm, int a, int b)
{
    int n = vm_string_len(vm, a);
    if (n != vm_string_len(vm, b)) return 0;
    return memcmp(vm_string_chars(vm, a), vm_string_chars(vm, b), n * 2) == 0;
}
int vm_intern(JVM *vm, int s)
{
    unsigned i = (unsigned)str_hash(vm, s) & 1023;
    int n;
    for (n = 0; n < 1024; n++, i = (i + 1) & 1023) {
        if (!vm->strings[i]) { vm->strings[i] = s; vm->nstrings++; return s; }
        if (str_equal(vm, vm->strings[i], s)) return vm->strings[i];
    }
    return s;                                    /* table full: not interned */
}

/* ------------------------------------------------------------------ class files */
static int rd1(JClass *c, int off) { return c->data[off]; }
static int rd2(JClass *c, int off) { return (c->data[off] << 8) | c->data[off + 1]; }
static int rd4(JClass *c, int off) { return (c->data[off] << 24) | (c->data[off + 1] << 16) | (c->data[off + 2] << 8) | c->data[off + 3]; }
int cp_tag(JClass *c, int i) { return (i > 0 && i < c->ncp && c->cpoff[i]) ? rd1(c, c->cpoff[i]) : 0; }
int cp_u2(JClass *c, int i, int k) { return rd2(c, c->cpoff[i] + 1 + 2 * k); }
int cp_i4(JClass *c, int i) { return rd4(c, c->cpoff[i] + 1); }
char *cp_utf8(JClass *c, int i, char *buf, int max)
{
    int off, n;
    if (cp_tag(c, i) != CP_UTF8) { buf[0] = 0; return buf; }
    off = c->cpoff[i];
    n = rd2(c, off + 1);
    if (n >= max) n = max - 1;
    memcpy(buf, c->data + off + 3, n);
    buf[n] = 0;
    return buf;
}
static char *cp_dup(JClass *c, int i)
{
    int off = c->cpoff[i], n = rd2(c, off + 1);
    char *p = (char *)xalloc(n + 1);
    memcpy(p, c->data + off + 3, n);
    return p;
}
char *cp_class_name(JClass *c, int i, char *buf, int max)
{
    return cp_utf8(c, cp_u2(c, i, 0), buf, max);
}

void vm_desc_counts(const char *d, int *nargs, int *nret)
{
    int n = 0;
    d++;
    while (*d != ')') {
        if (*d == 'J' || *d == 'D') { n += 2; d++; }
        else if (*d == 'L') { n++; while (*d != ';') d++; d++; }
        else if (*d == '[') { n++; while (*d == '[') d++; if (*d == 'L') while (*d != ';') d++; d++; }
        else { n++; d++; }
    }
    d++;
    *nargs = n;
    *nret = *d == 'V' ? 0 : (*d == 'J' || *d == 'D') ? 2 : 1;
}

JClass *vm_new_class(JVM *vm, const char *name)
{
    JClass *c;
    if (vm->nclasses >= J_MAXCLASSES) return 0;
    c = (JClass *)xalloc((int)sizeof(JClass));
    c->name = jstrdup(name);
    vm->classes[vm->nclasses++] = c;
    return c;
}

JClass *vm_loaded(JVM *vm, const char *name)
{
    int i;
    for (i = 0; i < vm->nclasses; i++) if (!strcmp(vm->classes[i]->name, name)) return vm->classes[i];
    return 0;
}

static int read_file(const char *path, unsigned char **out, int *len)
{
    FILE *f = fopen(path, "rb");
    int n, got;
    unsigned char *b;
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    n = (int)ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n <= 0 || n > 4000000) { fclose(f); return 0; }
    b = (unsigned char *)malloc(n);
    if (!b) { fclose(f); return 0; }
    got = (int)fread(b, 1, n, f);
    fclose(f);
    if (got != n) { free(b); return 0; }
    *out = b;
    *len = n;
    return 1;
}

/* A class archive (java/mkpak.py): the index is read once, a class is then one seek. */
static struct { char path[200]; unsigned char *idx; int n, size; } pak_cache;
static unsigned pak_u32(const unsigned char *p) { return (unsigned)p[0] << 24 | (unsigned)p[1] << 16 | (unsigned)p[2] << 8 | p[3]; }
static int pak_find(const char *path, const char *name, unsigned char **out, int *len)
{
    FILE *f;
    int nl = (int)strlen(name), i, pos = 0;
    if (strcmp(pak_cache.path, path)) {
        unsigned char h[12];
        if (pak_cache.idx) { free(pak_cache.idx); pak_cache.idx = 0; }
        pak_cache.path[0] = 0; pak_cache.n = 0;
        f = fopen(path, "rb");
        if (!f) return 0;
        if (fread(h, 1, 12, f) != 12 || memcmp(h, "JPK1", 4) || pak_u32(h + 8) > 200000) { fclose(f); return 0; }
        pak_cache.n = (int)pak_u32(h + 4);
        pak_cache.size = (int)pak_u32(h + 8);
        pak_cache.idx = (unsigned char *)malloc(pak_cache.size + 1);
        if (!pak_cache.idx || fread(pak_cache.idx, 1, pak_cache.size, f) != (size_t)pak_cache.size) { fclose(f); return 0; }
        fclose(f);
        strncpy(pak_cache.path, path, sizeof pak_cache.path - 1);
    }
    for (i = 0; i < pak_cache.n && pos < pak_cache.size; i++) {
        int l = pak_cache.idx[pos];
        const unsigned char *e = pak_cache.idx + pos + 1;
        if (l == nl && !memcmp(e, name, nl)) {
            unsigned off = pak_u32(e + l), size = pak_u32(e + l + 4);
            unsigned char *b;
            f = fopen(path, "rb");
            if (!f) return 0;
            b = (unsigned char *)malloc(size + 1);
            if (!b || fseek(f, (long)off, SEEK_SET) || fread(b, 1, size, f) != size) { if (b) free(b); fclose(f); return 0; }
            fclose(f);
            *out = b; *len = (int)size;
            return 1;
        }
        pos += 1 + l + 8;
    }
    return 0;
}
static int is_pak(const char *d, int n)
{
    return n > 4 && d[n - 4] == '.' && (d[n - 3] | 32) == 'p' && (d[n - 2] | 32) == 'a' && (d[n - 1] | 32) == 'k';
}

static int find_in_path(JVM *vm, const char *name, unsigned char **out, int *len)
{
    char path[300], dir[200];
    const char *p = vm->classpath;
    while (p && *p) {
        int n = 0;
        while (*p && *p != ';' && !(*p == ':' && p[1] != '\\' && p[1] != '/')) { if (n < 190) dir[n++] = *p; p++; }
        dir[n] = 0;
        if (*p) p++;
        if (!n) continue;
        if (is_pak(dir, n)) { if (pak_find(dir, name, out, len)) return 1; continue; }
        if (n + (int)strlen(name) + 8 > 295) continue;
        strcpy(path, dir);
        if (path[n - 1] != '/' && path[n - 1] != '\\') strcat(path, "/");
        strcat(path, name);
        strcat(path, ".class");
        if (read_file(path, out, len)) return 1;
    }
    return 0;
}

void vm_link(JVM *vm, JClass *c);
#define link_class vm_link

static JClass *define_class(JVM *vm, unsigned char *data, int len, const char *expect)
{
    JClass *c;
    int i, off, count, nf, nm, na, k, super_idx, this_idx, ni;
    char nb[256];
    c = (JClass *)xalloc((int)sizeof(JClass));
    c->data = data;
    c->datalen = len;
    if (len < 24 || rd4(c, 0) != (int)0xCAFEBABE) { free(c); vm_throw(vm, "java/lang/ClassFormatError", "bad magic"); return 0; }
    c->ncp = rd2(c, 8);
    c->cpoff = (int *)xalloc(c->ncp * 4 + 4);
    off = 10;
    for (i = 1; i < c->ncp; i++) {
        int tag;
        if (off >= len) goto bad;
        c->cpoff[i] = off;
        tag = data[off];
        switch (tag) {
        case CP_UTF8: off += 3 + rd2(c, off + 1); break;
        case CP_INT: case CP_FLOAT: case CP_FIELD: case CP_METHOD: case CP_IMETHOD: case CP_NAMETYPE: off += 5; break;
        case CP_LONG: case CP_DOUBLE: off += 9; i++; break;
        case CP_CLASS: case CP_STRING: off += 3; break;
        case 15: off += 4; break;
        case 16: off += 3; break;
        case 18: off += 5; break;
        default: goto bad;
        }
    }
    if (off + 8 > len) goto bad;
    c->cpres = (void **)xalloc(c->ncp * (int)sizeof(void *) + 8);
    c->cpres2 = (void **)xalloc(c->ncp * (int)sizeof(void *) + 8);
    c->flags = rd2(c, off);
    this_idx = rd2(c, off + 2);
    super_idx = rd2(c, off + 4);
    ni = rd2(c, off + 6);
    cp_class_name(c, this_idx, nb, sizeof nb);
    if (expect && strcmp(expect, nb)) { vm_throw(vm, "java/lang/NoClassDefFoundError", expect); return 0; }
    c->name = jstrdup(nb);
    {
        int ioff = off + 8;
        c->ifaces = (JClass **)xalloc((ni + 1) * (int)sizeof(JClass *));
        c->niface = ni;
        for (i = 0; i < ni; i++) {
            JClass *ic;
            cp_class_name(c, rd2(c, ioff + 2 * i), nb, sizeof nb);
            ic = vm_find_class(vm, nb);
            if (!ic) return 0;
            c->ifaces[i] = ic;
        }
        off = ioff + 2 * ni;
    }
    if (super_idx) {
        cp_class_name(c, super_idx, nb, sizeof nb);
        c->super = vm_find_class(vm, nb);
        if (!c->super) return 0;
    }
    nf = rd2(c, off); off += 2;
    c->fields = (JField *)xalloc((nf + 1) * (int)sizeof(JField));
    c->nfields = nf;
    for (i = 0; i < nf; i++) {
        JField *f = &c->fields[i];
        f->flags = rd2(c, off);
        f->name = cp_dup(c, rd2(c, off + 2));
        f->desc = cp_dup(c, rd2(c, off + 4));
        f->owner = c;
        f->wide = f->desc[0] == 'J' || f->desc[0] == 'D';
        f->isref = f->desc[0] == 'L' || f->desc[0] == '[';
        na = rd2(c, off + 6);
        off += 8;
        for (k = 0; k < na; k++) {
            int an = rd2(c, off), al = rd4(c, off + 2);
            cp_utf8(c, an, nb, sizeof nb);
            if (!strcmp(nb, "ConstantValue")) f->cvalue = rd2(c, off + 6);
            else if (vm->keepsig && !strcmp(nb, "Signature")) f->sig = cp_dup(c, rd2(c, off + 6));
            off += 6 + al;
        }
    }
    nm = rd2(c, off); off += 2;
    c->methods = (JMethod *)xalloc((nm + 1) * (int)sizeof(JMethod));
    c->nmethods = nm;
    for (i = 0; i < nm; i++) {
        JMethod *m = &c->methods[i];
        int na2;
        m->flags = rd2(c, off);
        m->name = cp_dup(c, rd2(c, off + 2));
        m->desc = cp_dup(c, rd2(c, off + 4));
        m->owner = c;
        m->vindex = -1;
        vm_desc_counts(m->desc, &m->nargs, &m->nret);
        if (!(m->flags & ACC_STATIC)) m->nargs++;
        if (m->flags & ACC_NATIVE) {
            m->native = vm_lookup_native(c->name, m->name, m->desc);
            if (!m->native) m->native = vm_jni_trampoline;
        }
        na2 = rd2(c, off + 6);
        off += 8;
        for (k = 0; k < na2; k++) {
            int an = rd2(c, off), al = rd4(c, off + 2), ao = off + 6;
            cp_utf8(c, an, nb, sizeof nb);
            if (vm->keepsig && !strcmp(nb, "Signature")) m->sig = cp_dup(c, rd2(c, ao));
            if (!strcmp(nb, "Code")) {
                int cl = rd4(c, ao + 4), ne, j, sub, sa;
                m->max_stack = rd2(c, ao);
                m->max_locals = rd2(c, ao + 2);
                m->code_len = cl;
                m->code = c->data + ao + 8;
#ifdef J_BTU
                if (vm->btu) { btu_sync(m->code, cl); m->nobtu = !btu_method_ok(m->code, cl); }
#endif
                ne = rd2(c, ao + 8 + cl);
                m->nexc = ne;
                m->exc = (int *)xalloc(ne * 16 + 4);
                for (j = 0; j < ne; j++) {
                    int eo = ao + 10 + cl + j * 8;
                    m->exc[j * 4] = rd2(c, eo);
                    m->exc[j * 4 + 1] = rd2(c, eo + 2);
                    m->exc[j * 4 + 2] = rd2(c, eo + 4);
                    m->exc[j * 4 + 3] = rd2(c, eo + 6);
                }
                sub = ao + 10 + cl + ne * 8;
                sa = rd2(c, sub);
                sub += 2;
                for (j = 0; j < sa; j++) {
                    int sn = rd2(c, sub), sl = rd4(c, sub + 2);
                    cp_utf8(c, sn, nb, sizeof nb);
                    if (!strcmp(nb, "LineNumberTable")) {
                        int cnt = rd2(c, sub + 6), q;
                        m->lines = (unsigned char *)xalloc(cnt * 8 + 4);
                        m->nlines = cnt;
                        for (q = 0; q < cnt; q++) {
                            int pc = rd2(c, sub + 8 + 4 * q), ln = rd2(c, sub + 10 + 4 * q);
                            ((int *)m->lines)[2 * q] = pc;
                            ((int *)m->lines)[2 * q + 1] = ln;
                        }
                    }
                    sub += 6 + sl;
                }
            }
            off += 6 + al;
        }
    }
    na = rd2(c, off); off += 2;
    for (k = 0; k < na; k++) {
        int an = rd2(c, off), al = rd4(c, off + 2);
        cp_utf8(c, an, nb, sizeof nb);
        if (!strcmp(nb, "SourceFile")) { cp_utf8(c, rd2(c, off + 6), nb, sizeof nb); c->srcfile = jstrdup(nb); }
        else if (vm->keepsig && !strcmp(nb, "Signature")) c->sig = cp_dup(c, rd2(c, off + 6));
        off += 6 + al;
    }
    if (vm->nclasses >= J_MAXCLASSES) { vm_throw(vm, "java/lang/OutOfMemoryError", "too many classes"); return 0; }
    vm->classes[vm->nclasses++] = c;
    link_class(vm, c);
    return c;
bad:
    vm_throw(vm, "java/lang/ClassFormatError", "truncated or unsupported class file");
    return 0;
}

static void layout_slots(JClass *c)
{
    int i, base = c->super ? c->super->nslots : 0, ns = 0, total;
    char *sr;
    for (i = 0; i < c->nfields; i++) {
        JField *f = &c->fields[i];
        if (!(f->flags & ACC_STATIC)) base += f->wide ? 2 : 1;
        else ns += f->wide ? 2 : 1;
    }
    total = base;
    sr = (char *)xalloc(total + 1);
    if (c->super && c->super->slotref) memcpy(sr, c->super->slotref, c->super->nslots);
    base = c->super ? c->super->nslots : 0;
    c->nstatics = ns;
    c->statics = (int *)xalloc(ns * 4 + 4);
    c->staticref = (char *)xalloc(ns + 1);
    ns = 0;
    for (i = 0; i < c->nfields; i++) {
        JField *f = &c->fields[i];
        if (!(f->flags & ACC_STATIC)) { f->slot = base; if (f->isref) sr[base] = 1; base += f->wide ? 2 : 1; }
        else { f->slot = ns; if (f->isref) c->staticref[ns] = 1; ns += f->wide ? 2 : 1; }
    }
    c->nslots = total;
    c->slotref = sr;
}

void vm_build_vtable(JClass *c)
{
    int n = c->super ? c->super->nvtable : 0, i, j;
    JMethod **vt;
    vt = (JMethod **)xalloc((n + c->nmethods + 1) * (int)sizeof(JMethod *));
    if (c->super && n) memcpy(vt, c->super->vtable, n * (int)sizeof(JMethod *));
    for (i = 0; i < c->nmethods; i++) {
        JMethod *m = &c->methods[i];
        if ((m->flags & (ACC_STATIC | ACC_PRIVATE)) || m->name[0] == '<') continue;
        for (j = 0; j < n; j++) {
            if (!strcmp(vt[j]->name, m->name) && !strcmp(vt[j]->desc, m->desc)) { vt[j] = m; m->vindex = j; break; }
        }
        if (m->vindex < 0) { vt[n] = m; m->vindex = n; n++; }
    }
    c->vtable = vt;
    c->nvtable = n;
}

void vm_link(JVM *vm, JClass *c)
{
    int i;
    layout_slots(c);
    vm_build_vtable(c);
    for (i = 0; i < c->nfields; i++) {
        JField *f = &c->fields[i];
        if ((f->flags & ACC_STATIC) && f->cvalue) {
            int t = cp_tag(c, f->cvalue);
            if (t == CP_INT || t == CP_FLOAT) c->statics[f->slot] = cp_i4(c, f->cvalue);
            else if (t == CP_LONG || t == CP_DOUBLE) {
                int o = c->cpoff[f->cvalue] + 1;
                c->statics[f->slot] = rd4(c, o);
                c->statics[f->slot + 1] = rd4(c, o + 4);
            }
            /* String constants are made when the field is first read (see exec: getstatic) */
        }
    }
    c->state = 1;
}

JClass *vm_array_class(JVM *vm, const char *name)
{
    JClass *c = vm_loaded(vm, name);
    if (c) return c;
    c = vm_new_class(vm, name);
    if (!c) return 0;
    c->super = vm->c_object;
    c->state = 3;
    c->etype = name[1];
    c->flags = ACC_PUBLIC | ACC_FINAL;
    if (name[1] == 'L') {
        char en[256];
        int n = (int)strlen(name) - 3;
        memcpy(en, name + 2, n);
        en[n] = 0;
        c->elem = vm_find_class(vm, en);
    } else if (name[1] == '[') {
        c->elem = vm_array_class(vm, name + 1);
    }
    c->vtable = vm->c_object ? vm->c_object->vtable : 0;
    c->nvtable = vm->c_object ? vm->c_object->nvtable : 0;
    c->slotref = (char *)xalloc(4);
    return c;
}

JClass *vm_find_class(JVM *vm, const char *name)
{
    JClass *c = vm_loaded(vm, name);
    unsigned char *data;
    int len;
    if (c) return c;
    if (name[0] == '[') return vm_array_class(vm, name);
    c = vm_define_builtin(vm, name);
    if (c) return c;
    if (!find_in_path(vm, name, &data, &len)) {
        vm_throw(vm, "java/lang/NoClassDefFoundError", name);
        return 0;
    }
    return define_class(vm, data, len, name);
}

JMethod *vm_find_declared(JClass *c, const char *name, const char *desc)
{
    int i;
    for (i = 0; i < c->nmethods; i++)
        if (!strcmp(c->methods[i].name, name) && (!desc || !strcmp(c->methods[i].desc, desc))) return &c->methods[i];
    return 0;
}
JMethod *vm_find_method(JClass *c, const char *name, const char *desc)
{
    JClass *k;
    JMethod *m;
    int i;
    for (k = c; k; k = k->super) {
        m = vm_find_declared(k, name, desc);
        if (m) return m;
        if (name[0] == '<') break;
    }
    for (k = c; k; k = k->super) {
        for (i = 0; i < k->niface; i++) {
            m = vm_find_method(k->ifaces[i], name, desc);
            if (m) return m;
        }
    }
    /* a builtin class inherits the constructors of its builtin superclass (the exception family) */
    if (name[0] == '<' && c->builtin && c->super) return vm_find_method(c->super, name, desc);
    return 0;
}

int vm_is_subclass(JClass *c, JClass *t)
{
    int i;
    if (c == t) return 1;
    if (!c) return 0;
    if (c->name[0] == '[') {
        if (t->name[0] != '[') return t == c->super || (t->name[0] != '[' && !strcmp(t->name, "java/lang/Cloneable")) || !strcmp(t->name, "java/io/Serializable");
        if (c->etype != t->etype) {
            if ((c->etype == 'L' || c->etype == '[') && (t->etype == 'L' || t->etype == '[')) {
                if (!c->elem || !t->elem) return 0;
                return vm_is_subclass(c->elem, t->elem);
            }
            return 0;
        }
        if (c->etype == 'L' || c->etype == '[') return c->elem && t->elem && vm_is_subclass(c->elem, t->elem);
        return 1;
    }
    if (vm_is_subclass(c->super, t)) return 1;
    for (i = 0; i < c->niface; i++) if (vm_is_subclass(c->ifaces[i], t)) return 1;
    return 0;
}
