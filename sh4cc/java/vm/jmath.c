/* jmath.c: long, float and double on slot pairs.  With gcc the 64-bit types are used directly; with sh4cc (no long long,
 * and a 32-bit double) long is done by hand and double by the soft routines at the end of this file. */
#include "jvm.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#if defined(__GNUC__) && !defined(J_SOFT64)
#define NATIVE64 1
#endif

#ifdef NATIVE64
typedef long long i64;
typedef unsigned long long u64;
static i64 gl(int *a) { return (i64)(((u64)(unsigned)a[0] << 32) | (unsigned)a[1]); }
static void sl(int *a, i64 v) { a[0] = (int)((u64)v >> 32); a[1] = (int)(unsigned)(u64)v; }
void l_add(int *a, int *b) { sl(a, (i64)((u64)gl(a) + (u64)gl(b))); }
void l_sub(int *a, int *b) { sl(a, (i64)((u64)gl(a) - (u64)gl(b))); }
void l_mul(int *a, int *b) { sl(a, (i64)((u64)gl(a) * (u64)gl(b))); }
int l_div(int *a, int *b)
{
    i64 x = gl(a), y = gl(b);
    if (y == 0) return 1;
    if (y == -1) sl(a, (i64)(0 - (u64)x)); else sl(a, x / y);
    return 0;
}
int l_rem(int *a, int *b)
{
    i64 x = gl(a), y = gl(b);
    if (y == 0) return 1;
    if (y == -1) sl(a, 0); else sl(a, x % y);
    return 0;
}
void l_neg(int *a) { sl(a, (i64)(0 - (u64)gl(a))); }
void l_and(int *a, int *b) { sl(a, gl(a) & gl(b)); }
void l_or(int *a, int *b) { sl(a, gl(a) | gl(b)); }
void l_xor(int *a, int *b) { sl(a, gl(a) ^ gl(b)); }
void l_shl(int *a, int n) { sl(a, (i64)((u64)gl(a) << (n & 63))); }
void l_shr(int *a, int n) { sl(a, gl(a) >> (n & 63)); }
void l_ushr(int *a, int n) { sl(a, (i64)((u64)gl(a) >> (n & 63))); }
int l_cmp(int *a, int *b) { i64 x = gl(a), y = gl(b); return x < y ? -1 : x > y; }
void l_fromint(int *a, int v) { sl(a, (i64)v); }

static double gd(int *a) { u64 u = (u64)gl(a); double d; memcpy(&d, &u, 8); return d; }
static void sd(int *a, double d) { u64 u; memcpy(&u, &d, 8); sl(a, (i64)u); }
void d_add(int *a, int *b) { sd(a, gd(a) + gd(b)); }
void d_sub(int *a, int *b) { sd(a, gd(a) - gd(b)); }
void d_mul(int *a, int *b) { sd(a, gd(a) * gd(b)); }
void d_div(int *a, int *b) { sd(a, gd(a) / gd(b)); }
void d_rem(int *a, int *b)
{
    double x = gd(a), y = gd(b);
    extern double fmod(double, double);
    if (y == 0 || x != x || y != y || x - x != 0) sd(a, 0.0 / 0.0 * 1.0 + (x == x ? 0 : x) * 0);
    else if (y - y != 0) sd(a, x);
    else sd(a, fmod(x, y));
}
void d_neg(int *a) { a[0] ^= (int)0x80000000; }
int d_cmp(int *a, int *b, int nanres)
{
    double x = gd(a), y = gd(b);
    if (x != x || y != y) return nanres;
    return x < y ? -1 : x > y;
}
void d_fromint(int *a, int v) { sd(a, (double)v); }
void d_fromlong(int *a, int *l) { sd(a, (double)gl(l)); }
void d_fromfloat(int *a, int fb) { sd(a, (double)int2f(fb)); }
int d_toint(int *a)
{
    double d = gd(a);
    if (d != d) return 0;
    if (d >= 2147483647.0) return 2147483647;
    if (d <= -2147483648.0) return (int)0x80000000;
    return (int)d;
}
void d_tolong(int *a, int *out)
{
    double d = gd(a);
    if (d != d) sl(out, 0);
    else if (d >= 9223372036854775807.0) sl(out, (i64)0x7fffffffffffffffLL);
    else if (d <= -9223372036854775808.0) sl(out, (i64)(-0x7fffffffffffffffLL - 1));
    else sl(out, (i64)d);
}
int d_tofloat(int *a) { return f_bits((float)gd(a)); }
void f_fromlong(int *l, int *out) { out[0] = f_bits((float)gl(l)); }
void f_tolong(int a, int *out)
{
    float f = int2f(a);
    if (f != f) sl(out, 0);
    else if (f >= 9223372036854775807.0f) sl(out, (i64)0x7fffffffffffffffLL);
    else if (f <= -9223372036854775808.0f) sl(out, (i64)(-0x7fffffffffffffffLL - 1));
    else sl(out, (i64)f);
}
/* exact decimal <-> binary conversion (shortest digits, correctly rounded parsing): the big-integer routines of jsoft.c;
 * its own arithmetic entry points are renamed out of the way because this build has the hardware (or soft-fp) double. */
#define d_neg jsoft_d_neg
#define d_add jsoft_d_add
#define d_sub jsoft_d_sub
#define d_mul jsoft_d_mul
#define d_div jsoft_d_div
#define d_rem jsoft_d_rem
#define d_cmp jsoft_d_cmp
#define d_fromint jsoft_d_fromint
#define d_fromlong jsoft_d_fromlong
#define f_fromlong jsoft_f_fromlong
#define d_fromfloat jsoft_d_fromfloat
#define d_tofloat jsoft_d_tofloat
#define d_toint jsoft_d_toint
#define d_tolong jsoft_d_tolong
#define f_tolong jsoft_f_tolong
#define d_sqrt jsoft_d_sqrt
#define d_floor jsoft_d_floor
#define d_ceil jsoft_d_ceil
#include "jsoft.c"
#undef d_neg
#undef d_add
#undef d_sub
#undef d_mul
#undef d_div
#undef d_rem
#undef d_cmp
#undef d_fromint
#undef d_fromlong
#undef f_fromlong
#undef d_fromfloat
#undef d_tofloat
#undef d_toint
#undef d_tolong
#undef f_tolong
#undef d_sqrt
#undef d_floor
#undef d_ceil
#else   /* ---- 64-bit by hand: two unsigned halves ---- */
void l_fromint(int *a, int v) { a[0] = v < 0 ? -1 : 0; a[1] = v; }
void l_add(int *a, int *b)
{
    unsigned lo = (unsigned)a[1] + (unsigned)b[1];
    a[0] = a[0] + b[0] + (lo < (unsigned)a[1]);
    a[1] = (int)lo;
}
void l_neg(int *a)
{
    unsigned lo = ~(unsigned)a[1] + 1u;
    a[0] = ~a[0] + (lo == 0);
    a[1] = (int)lo;
}
void l_sub(int *a, int *b)
{
    int t[2];
    t[0] = b[0]; t[1] = b[1];
    l_neg(t);
    l_add(a, t);
}
void l_mul(int *a, int *b)
{
    /* 16-bit limbs: a = a3 a2 a1 a0, product mod 2^64 */
    unsigned x[4], y[4], r[4];
    unsigned long_carry;
    int i, j;
    unsigned acc[8];
    x[0] = (unsigned)a[1] & 0xffff; x[1] = (unsigned)a[1] >> 16; x[2] = (unsigned)a[0] & 0xffff; x[3] = (unsigned)a[0] >> 16;
    y[0] = (unsigned)b[1] & 0xffff; y[1] = (unsigned)b[1] >> 16; y[2] = (unsigned)b[0] & 0xffff; y[3] = (unsigned)b[0] >> 16;
    for (i = 0; i < 8; i++) acc[i] = 0;
    for (i = 0; i < 4; i++) {
        long_carry = 0;
        for (j = 0; j + i < 4; j++) {
            unsigned t = x[i] * y[j] + acc[i + j] + long_carry;
            acc[i + j] = t & 0xffff;
            long_carry = t >> 16;
        }
    }
    for (i = 0; i < 4; i++) r[i] = acc[i];
    a[1] = (int)(r[0] | (r[1] << 16));
    a[0] = (int)(r[2] | (r[3] << 16));
}
void l_and(int *a, int *b) { a[0] &= b[0]; a[1] &= b[1]; }
void l_or(int *a, int *b) { a[0] |= b[0]; a[1] |= b[1]; }
void l_xor(int *a, int *b) { a[0] ^= b[0]; a[1] ^= b[1]; }
void l_shl(int *a, int n)
{
    n &= 63;
    if (n == 0) return;
    if (n >= 32) { a[0] = (int)((unsigned)a[1] << (n - 32)); a[1] = 0; return; }
    a[0] = (int)(((unsigned)a[0] << n) | ((unsigned)a[1] >> (32 - n)));
    a[1] = (int)((unsigned)a[1] << n);
}
void l_ushr(int *a, int n)
{
    n &= 63;
    if (n == 0) return;
    if (n >= 32) { a[1] = (int)((unsigned)a[0] >> (n - 32)); a[0] = 0; return; }
    a[1] = (int)(((unsigned)a[1] >> n) | ((unsigned)a[0] << (32 - n)));
    a[0] = (int)((unsigned)a[0] >> n);
}
void l_shr(int *a, int n)
{
    n &= 63;
    if (n == 0) return;
    if (n >= 32) { a[1] = a[0] >> (n - 32); a[0] = a[0] < 0 ? -1 : 0; return; }
    a[1] = (int)(((unsigned)a[1] >> n) | ((unsigned)a[0] << (32 - n)));
    a[0] = a[0] >> n;
}
int l_cmp(int *a, int *b)
{
    if (a[0] != b[0]) return a[0] < b[0] ? -1 : 1;
    if ((unsigned)a[1] != (unsigned)b[1]) return (unsigned)a[1] < (unsigned)b[1] ? -1 : 1;
    return 0;
}
/* unsigned 64-bit divide: shift-subtract */
static void udivmod(int *a, int *b, int *q, int *r)
{
    int i;
    q[0] = q[1] = 0; r[0] = r[1] = 0;
    for (i = 63; i >= 0; i--) {
        int bit = i >= 32 ? ((unsigned)a[0] >> (i - 32)) & 1 : ((unsigned)a[1] >> i) & 1;
        unsigned c = (unsigned)r[1] >> 31;
        r[0] = (int)(((unsigned)r[0] << 1) | c);
        r[1] = (int)(((unsigned)r[1] << 1) | (unsigned)bit);
        if ((unsigned)r[0] > (unsigned)b[0] || ((unsigned)r[0] == (unsigned)b[0] && (unsigned)r[1] >= (unsigned)b[1])) {
            unsigned lo = (unsigned)r[1] - (unsigned)b[1];
            r[0] = r[0] - b[0] - ((unsigned)r[1] < (unsigned)b[1]);
            r[1] = (int)lo;
            if (i >= 32) q[0] |= 1 << (i - 32); else q[1] |= 1 << i;
        }
    }
}
static int divmod(int *a, int *b, int wantrem)
{
    int x[2], y[2], q[2], r[2], na, nb;
    if (b[0] == 0 && b[1] == 0) return 1;
    x[0] = a[0]; x[1] = a[1]; y[0] = b[0]; y[1] = b[1];
    na = x[0] < 0; nb = y[0] < 0;
    if (na) l_neg(x);
    if (nb) l_neg(y);
    udivmod(x, y, q, r);
    if (wantrem) { if (na) l_neg(r); a[0] = r[0]; a[1] = r[1]; }
    else { if (na != nb) l_neg(q); a[0] = q[0]; a[1] = q[1]; }
    return 0;
}
int l_div(int *a, int *b) { return divmod(a, b, 0); }
int l_rem(int *a, int *b) { return divmod(a, b, 1); }
/* double: the soft routines live in jsoft.c (included when sh4cc builds this) */
#include "jsoft.c"
#include "jsoftm.c"
#endif


/* ---- number formatting shared by both builds, on top of dbl_digits() ---- */
static int fmt_java(int neg, const char *digits, int nd, int ex, char *out)
{
    int n = 0, i;
    if (neg) out[n++] = '-';
    if (ex >= -3 && ex < 7) {
        if (ex >= 0) {
            for (i = 0; i <= ex; i++) out[n++] = i < nd ? digits[i] : '0';
            out[n++] = '.';
            if (nd > ex + 1) { for (i = ex + 1; i < nd; i++) out[n++] = digits[i]; } else out[n++] = '0';
        } else {
            out[n++] = '0'; out[n++] = '.';
            for (i = 0; i < -ex - 1; i++) out[n++] = '0';
            for (i = 0; i < nd; i++) out[n++] = digits[i];
        }
    } else {
        out[n++] = digits[0]; out[n++] = '.';
        if (nd > 1) { for (i = 1; i < nd; i++) out[n++] = digits[i]; } else out[n++] = '0';
        n += sprintf(out + n, "E%d", ex);
    }
    out[n] = 0;
    return n;
}
static int fmt_special(int hi, int lo, int isfloat, char *out)      /* NaN, Infinity, zero; 0 if an ordinary number */
{
    unsigned e, m;
    if (isfloat) { e = ((unsigned)hi >> 23) & 0xff; m = (unsigned)hi & 0x7fffff; }
    else { e = ((unsigned)hi >> 20) & 0x7ff; m = ((unsigned)hi & 0xfffff) | (unsigned)lo; }
    if (e == (isfloat ? 0xffu : 0x7ffu)) {
        if (m) strcpy(out, "NaN"); else strcpy(out, hi < 0 ? "-Infinity" : "Infinity");
        return (int)strlen(out);
    }
    if (e == 0 && m == 0) { strcpy(out, hi < 0 ? "-0.0" : "0.0"); return (int)strlen(out); }
    return 0;
}
int fmt_double(int *a, char *out)
{
    char digs[40];
    int ex, nd, n = fmt_special(a[0], a[1], 0, out);
    if (n) return n;
    nd = dbl_digits(a, 0, digs, &ex);
    return fmt_java(a[0] < 0, digs, nd, ex, out);
}
int fmt_float(int bits, char *out)
{
    char digs[40];
    int ex, nd, a[2], n = fmt_special(bits, 0, 1, out);
    if (n) return n;
    a[0] = bits; a[1] = 0;
    nd = dbl_digits(a, 1, digs, &ex);
    return fmt_java(bits < 0, digs, nd, ex, out);
}
/* round the digit string to keep digits [0, keep) half-up (Java's Formatter rounds the shortest digits, HALF_UP); may bump ex */
static int round_digits(char *digs, int nd, int keep, int *ex)
{
    int i;
    if (keep >= nd) return nd;
    if (keep < 0) { digs[0] = '0'; digs[1] = 0; return 1; }
    {
        int up = digs[keep] >= '5';
        nd = keep;
        if (up) {
            for (i = keep - 1; i >= 0; i--) { if (digs[i] == '9') digs[i] = '0'; else { digs[i]++; up = 0; break; } }
            if (up) {                                       /* 99.9 -> 100: shift */
                for (i = nd; i > 0; i--) digs[i] = digs[i - 1];
                digs[0] = '1';
                nd++;
                (*ex)++;
            }
        }
    }
    digs[nd] = 0;
    return nd;
}
/* %.<prec>f of a double (the dv slot pair) or a float (isfloat) */
int fmt_fixed(int *dv, int isfloat, int prec, char *out)
{
    char digs[48];
    int ex, nd, n = 0, i, neg, zero = 0;
    if (fmt_special(dv[0], dv[1], isfloat, out)) {
        if (!strcmp(out, "0.0") || !strcmp(out, "-0.0")) zero = 1;
        else return (int)strlen(out);
    }
    neg = dv[0] < 0;
    if (zero) { digs[0] = '0'; digs[1] = 0; nd = 1; ex = 0; }
    else {
        nd = dbl_digits(dv, isfloat, digs, &ex);
        if (ex + 1 + prec < 0) { digs[0] = '0'; digs[1] = 0; nd = 1; ex = 0; }
        else {
            int keep = ex + 1 + prec;
            if (keep < nd) {
                if (keep == 0) { int up = digs[0] >= '5'; digs[0] = up ? '1' : '0'; digs[1] = 0; nd = 1; ex = up ? ex + 1 : 0; if (!up) { ex = 0; } }
                else nd = round_digits(digs, nd, keep, &ex);
            }
        }
    }
    if (neg) out[n++] = '-';
    if (ex >= 0) { for (i = 0; i <= ex; i++) out[n++] = i < nd ? digs[i] : '0'; }
    else out[n++] = '0';
    if (prec > 0) {
        out[n++] = '.';
        for (i = 0; i < prec; i++) {
            int k = ex + 1 + i;                             /* digit index */
            out[n++] = (k >= 0 && k < nd && !(zero)) ? digs[k] : '0';
        }
    }
    out[n] = 0;
    return n;
}
/* %.<prec>e : d.ddde+XX */
int fmt_sci(int *dv, int isfloat, int prec, int upper, char *out)
{
    char digs[48];
    int ex, nd, n = 0, i, neg, zero = 0;
    if (fmt_special(dv[0], dv[1], isfloat, out)) {
        if (!strcmp(out, "0.0") || !strcmp(out, "-0.0")) zero = 1;
        else return (int)strlen(out);
    }
    neg = dv[0] < 0;
    if (zero) { digs[0] = '0'; digs[1] = 0; nd = 1; ex = 0; }
    else {
        nd = dbl_digits(dv, isfloat, digs, &ex);
        if (prec + 1 < nd) nd = round_digits(digs, nd, prec + 1, &ex);
    }
    if (neg) out[n++] = '-';
    out[n++] = digs[0];
    if (prec > 0) { out[n++] = '.'; for (i = 1; i <= prec; i++) out[n++] = i < nd ? digs[i] : '0'; }
    n += sprintf(out + n, "%c%c%02d", upper ? 'E' : 'e', ex < 0 ? '-' : '+', ex < 0 ? -ex : ex);
    return n;
}

/* ---- float helpers common to both ---- */
int f_bits(float f) { int i; i = *(int *)&f; return i; }
float int2f(int i) { float f; f = *(float *)&i; return f; }
int f2int(float f) { return f_bits(f); }
int f_arith(int op, int a, int b)
{
    float x = int2f(a), y = int2f(b), r;
    if (op == '+') r = x + y;
    else if (op == '-') r = x - y;
    else if (op == '*') r = x * y;
    else if (op == '/') r = x / y;
    else {                                  /* fmod */
        if (y == 0 || x != x || y != y || x - x != 0) { int nan = 0x7fc00000; return nan; }
        if (y - y != 0) return a;
        r = x;
        {
            float q = x / y;
            int qi = f_toint(f_bits(q));
            if (qi != 2147483647 && qi != -2147483647 - 1) r = x - (float)qi * y;
            else { r = x; while (r >= y || -r >= y) { r = r - y * (r > 0 ? 1.0f : -1.0f); } }
            if (r != 0 && (r < 0) != (x < 0)) r = -r;
        }
    }
    return f_bits(r);
}
int f_cmp(int a, int b, int nanres)
{
    float x = int2f(a), y = int2f(b);
    if (x != x || y != y) return nanres;
    return x < y ? -1 : x > y;
}
int f_toint(int a)
{
    float f = int2f(a);
    if (f != f) return 0;
    if (f >= 2147483648.0f) return 2147483647;
    if (f <= -2147483648.0f) return (int)0x80000000;
    return (int)f;
}
int f_fromint(int v) { return f_bits((float)v); }
