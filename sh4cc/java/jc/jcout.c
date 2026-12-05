/* jcout.c: byte buffers, constant pool, class file serialization */
#include "jc2.h"

static void buf_grow(Buf *b, int n)
{
    if (b->len + n > b->cap) {
        int nc = b->cap ? b->cap * 2 : 256;
        unsigned char *nb;
        while (nc < b->len + n) nc *= 2;
        nb = (unsigned char *)malloc(nc);
        if (!nb) { fprintf(jc_err, "out of memory\n"); exit(2); }
        if (b->len) memcpy(nb, b->b, b->len);
        if (b->b) free(b->b);
        b->b = nb; b->cap = nc;
    }
}
void buf_u1(Buf *b, int v) { buf_grow(b, 1); b->b[b->len++] = (unsigned char)v; }
void buf_u2(Buf *b, int v) { buf_grow(b, 2); b->b[b->len++] = (unsigned char)(v >> 8); b->b[b->len++] = (unsigned char)v; }
void buf_u4(Buf *b, int v) { buf_u2(b, (v >> 16) & 0xffff); buf_u2(b, v & 0xffff); }
void buf_bytes(Buf *b, const void *p, int n) { buf_grow(b, n); if (n) memcpy(b->b + b->len, p, n); b->len += n; }
void buf_set2(Buf *b, int at, int v) { b->b[at] = (unsigned char)(v >> 8); b->b[at + 1] = (unsigned char)v; }
void buf_set4(Buf *b, int at, int v) { buf_set2(b, at, (v >> 16) & 0xffff); buf_set2(b, at + 2, v & 0xffff); }

/* UTF-8 (as the lexer produced it) to the class file's modified UTF-8 */
char *mutf8(const char *s, int *len)
{
    int n = (int)strlen(s), i = 0, o = 0;
    unsigned char *out = (unsigned char *)jc_alloc(n * 2 + 8);
    while (i < n) {
        unsigned c = (unsigned char)s[i];
        if (c == 0) { out[o++] = 0xC0; out[o++] = 0x80; i++; }
        else if (c >= 0xF0 && i + 3 < n) {
            unsigned cp = ((c & 7) << 18) | (((unsigned char)s[i + 1] & 63) << 12) | (((unsigned char)s[i + 2] & 63) << 6) | ((unsigned char)s[i + 3] & 63);
            unsigned hi, lo;
            int k;
            cp -= 0x10000;
            hi = 0xD800 | (cp >> 10); lo = 0xDC00 | (cp & 0x3ff);
            for (k = 0; k < 2; k++) {
                unsigned u = k ? lo : hi;
                out[o++] = (unsigned char)(0xE0 | (u >> 12)); out[o++] = (unsigned char)(0x80 | ((u >> 6) & 63)); out[o++] = (unsigned char)(0x80 | (u & 63));
            }
            i += 4;
        } else out[o++] = (unsigned char)s[i++];
    }
    out[o] = 0;
    *len = o;
    return (char *)out;
}

OutClass *oc_new(Cls *c)
{
    OutClass *o = (OutClass *)jc_alloc(sizeof(OutClass));
    o->cls = c;
    o->cpcount = 1;
    return o;
}
static unsigned hk(const char *s) { unsigned h = 5381; while (*s) h = h * 33 + (unsigned char)*s++; return h & 511; }
static int lookup(OutClass *o, const char *key)
{
    CPEnt *e;
    for (e = o->hash[hk(key)]; e; e = e->next) if (!strcmp(e->key, key)) return e->idx;
    return 0;
}
static int enter(OutClass *o, char *key, int idx)
{
    CPEnt *e = (CPEnt *)jc_alloc(sizeof(CPEnt));
    unsigned h = hk(key);
    e->key = key; e->idx = idx; e->next = o->hash[h]; o->hash[h] = e;
    return idx;
}
static int cp_room(OutClass *o, int slots)
{
    int i = o->cpcount;
    o->cpcount += slots;
    if (o->cpcount > 65535) { jc_error(0, "too many constants in class %s", o->cls->name); o->cpcount = 65000; }
    return i;
}
int oc_utf8(OutClass *o, const char *s)
{
    int l, i;
    char *m;
    char *key = jc_fmt("U%s", s);
    i = lookup(o, key);
    if (i) return i;
    m = mutf8(s, &l);
    if (l > 65535) { jc_error(0, "string constant too long"); l = 65535; }
    i = cp_room(o, 1);
    buf_u1(&o->cp, 1); buf_u2(&o->cp, l); buf_bytes(&o->cp, m, l);
    return enter(o, key, i);
}
int oc_class(OutClass *o, const char *n)
{
    char *key = jc_fmt("C%s", n);
    int i = lookup(o, key), u;
    if (i) return i;
    u = oc_utf8(o, n);
    i = cp_room(o, 1);
    buf_u1(&o->cp, 7); buf_u2(&o->cp, u);
    return enter(o, key, i);
}
int oc_string(OutClass *o, const char *s)
{
    char *key = jc_fmt("S%s", s);
    int i = lookup(o, key), u;
    if (i) return i;
    u = oc_utf8(o, s);
    i = cp_room(o, 1);
    buf_u1(&o->cp, 8); buf_u2(&o->cp, u);
    return enter(o, key, i);
}
int oc_int(OutClass *o, int v)
{
    char *key = jc_fmt("I%d", v);
    int i = lookup(o, key);
    if (i) return i;
    i = cp_room(o, 1);
    buf_u1(&o->cp, 3); buf_u4(&o->cp, v);
    return enter(o, key, i);
}
int oc_float(OutClass *o, int bits)
{
    char *key = jc_fmt("F%d", bits);
    int i = lookup(o, key);
    if (i) return i;
    i = cp_room(o, 1);
    buf_u1(&o->cp, 4); buf_u4(&o->cp, bits);
    return enter(o, key, i);
}
int oc_long(OutClass *o, int hi, int lo)
{
    char *key = jc_fmt("J%d,%d", hi, lo);
    int i = lookup(o, key);
    if (i) return i;
    i = cp_room(o, 2);
    buf_u1(&o->cp, 5); buf_u4(&o->cp, hi); buf_u4(&o->cp, lo);
    return enter(o, key, i);
}
int oc_double(OutClass *o, int hi, int lo)
{
    char *key = jc_fmt("D%d,%d", hi, lo);
    int i = lookup(o, key);
    if (i) return i;
    i = cp_room(o, 2);
    buf_u1(&o->cp, 6); buf_u4(&o->cp, hi); buf_u4(&o->cp, lo);
    return enter(o, key, i);
}
static int oc_nat(OutClass *o, const char *name, const char *desc)
{
    char *key = jc_fmt("N%s:%s", name, desc);
    int i = lookup(o, key), a, b;
    if (i) return i;
    a = oc_utf8(o, name); b = oc_utf8(o, desc);
    i = cp_room(o, 1);
    buf_u1(&o->cp, 12); buf_u2(&o->cp, a); buf_u2(&o->cp, b);
    return enter(o, key, i);
}
static int oc_ref(OutClass *o, int tag, const char *owner, const char *name, const char *desc)
{
    char *key = jc_fmt("R%d%s.%s:%s", tag, owner, name, desc);
    int i = lookup(o, key), a, b;
    if (i) return i;
    a = oc_class(o, owner); b = oc_nat(o, name, desc);
    i = cp_room(o, 1);
    buf_u1(&o->cp, tag); buf_u2(&o->cp, a); buf_u2(&o->cp, b);
    return enter(o, key, i);
}
int oc_field(OutClass *o, const char *owner, const char *name, const char *desc) { return oc_ref(o, 9, owner, name, desc); }
int oc_method(OutClass *o, const char *owner, const char *name, const char *desc, int iface) { return oc_ref(o, iface ? 11 : 10, owner, name, desc); }

void oc_write(OutClass *o, Buf *out, Cls *c)
{
    int i, this_i, super_i, nattr = 0;
    int ifs[80];
    Buf at;
    at.b = 0; at.len = at.cap = 0;
    this_i = oc_class(o, c->name);
    super_i = c->super ? oc_class(o, c->super->name) : (c->flags & M_INTERFACE) ? oc_class(o, "java/lang/Object") : 0;
    for (i = 0; i < c->niface && i < 80; i++) ifs[i] = oc_class(o, c->ifaces[i]->name);
    if (o->srcfile) {
        buf_u2(&at, oc_utf8(o, "SourceFile")); buf_u4(&at, 2); buf_u2(&at, oc_utf8(o, o->srcfile)); nattr++;
    }
    if (c->sig) { buf_u2(&at, oc_utf8(o, "Signature")); buf_u4(&at, 2); buf_u2(&at, oc_utf8(o, c->sig)); nattr++; }
    buf_u4(out, 0xCAFEBABE); buf_u2(out, 0); buf_u2(out, o->version ? o->version : 49);
    buf_u2(out, o->cpcount);
    buf_bytes(out, o->cp.b, o->cp.len);
    buf_u2(out, o->access); buf_u2(out, this_i); buf_u2(out, super_i);
    buf_u2(out, c->niface);
    for (i = 0; i < c->niface && i < 80; i++) buf_u2(out, ifs[i]);
    buf_u2(out, o->nfields); buf_bytes(out, o->fields.b, o->fields.len);
    buf_u2(out, o->nmethods); buf_bytes(out, o->methods.b, o->methods.len);
    buf_u2(out, nattr); buf_bytes(out, at.b, at.len);
}
