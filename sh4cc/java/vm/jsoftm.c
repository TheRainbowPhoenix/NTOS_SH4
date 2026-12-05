/* jsoftm.c: Math.sin/cos/tan/asin/acos/atan/atan2/exp/log/log10/pow/cbrt/rint/hypot/random on the soft double
 * (included by jmath.c when J_NOMATH is set: the device has no 64-bit double and no libm).
 * Every function works in place on a slot pair a[0..1] (high word first); a second argument sits at a[2..3].
 * The kernels follow fdlibm (sin/cos), a series with argument reduction (atan, exp, log).  Results are within a
 * few ulp of the PC's libm, not always bit-identical. */
static int MK_PIO2_1[2] = { 0x3FF921FB, 0x54400000 };
static int MK_PIO2_2[2] = { 0x3DD0B461, 0x1A600000 };
static int MK_PIO2_3[2] = { 0x3BA3198A, 0x2E000000 };
static int MK_PIO2_3T[2] = { 0x397B839A, 0x252049C1 };
static int MK_INVPIO2[2] = { 0x3FE45F30, 0x6DC9C883 };
static int MK_S1[2] = { 0xBFC55555, 0x55555549 };
static int MK_S2[2] = { 0x3F811111, 0x1110F8A6 };
static int MK_S3[2] = { 0xBF2A01A0, 0x19C161D5 };
static int MK_S4[2] = { 0x3EC71DE3, 0x57B1FE7D };
static int MK_S5[2] = { 0xBE5AE5E6, 0x8A2B9CEB };
static int MK_S6[2] = { 0x3DE5D93A, 0x5ACFD57C };
static int MK_C1[2] = { 0x3FA55555, 0x5555554C };
static int MK_C2[2] = { 0xBF56C16C, 0x16C15177 };
static int MK_C3[2] = { 0x3EFA01A0, 0x19CB1590 };
static int MK_C4[2] = { 0xBE927E4F, 0x809C52AD };
static int MK_C5[2] = { 0x3E21EE9E, 0xBDB4B1C4 };
static int MK_C6[2] = { 0xBDA8FAE9, 0xBE8838D4 };
static int MK_PI[2] = { 0x400921FB, 0x54442D18 };
static int MK_PIO2[2] = { 0x3FF921FB, 0x54442D18 };
static int MK_PIO4[2] = { 0x3FE921FB, 0x54442D18 };
static int MK_PIO6[2] = { 0x3FE0C152, 0x382D7366 };
static int MK_SQRT3[2] = { 0x3FFBB67A, 0xE8584CAA };
static int MK_TAN15[2] = { 0x3FD12614, 0x5E9ECD56 };
static int MK_LN2_HI[2] = { 0x3FE62E42, 0xFEE00000 };
static int MK_LN2_LO[2] = { 0x3DEA39EF, 0x35793C76 };
static int MK_INVLN2[2] = { 0x3FF71547, 0x652B82FE };
static int MK_INVLN10[2] = { 0x3FDBCB7B, 0x1526E50E };
static int MK_SQRT2[2] = { 0x3FF6A09E, 0x667F3BCD };
static int MK_HALF[2] = { 0x3FE00000, 0x00000000 };
static int MK_ONE[2] = { 0x3FF00000, 0x00000000 };
static int MK_TWO[2] = { 0x40000000, 0x00000000 };
static int MK_THREE[2] = { 0x40080000, 0x00000000 };
static int MK_ZERO[2] = { 0x00000000, 0x00000000 };
static int MK_TWO30[2] = { 0x41D00000, 0x00000000 };
static int MK_TWO54[2] = { 0x43500000, 0x00000000 };
static int MK_T709[2] = { 0x40862E42, 0xFEFA39EF };
static int MK_TM745[2] = { 0xC0874999, 0x9999999A };
static int ATAN_C[30] = {
    0x3FF00000, 0x00000000,
    0xBFD55555, 0x55555555,
    0x3FC99999, 0x9999999A,
    0xBFC24924, 0x92492492,
    0x3FBC71C7, 0x1C71C71C,
    0xBFB745D1, 0x745D1746,
    0x3FB3B13B, 0x13B13B14,
    0xBFB11111, 0x11111111,
    0x3FAE1E1E, 0x1E1E1E1E,
    0xBFAAF286, 0xBCA1AF28,
    0x3FA86186, 0x18618618,
    0xBFA642C8, 0x590B2164,
    0x3FA47AE1, 0x47AE147B,
    0xBFA2F684, 0xBDA12F68,
    0x3FA1A7B9, 0x611A7B96
};
static int EXP_C[28] = {
    0x3FF00000, 0x00000000,
    0x3FF00000, 0x00000000,
    0x3FE00000, 0x00000000,
    0x3FC55555, 0x55555555,
    0x3FA55555, 0x55555555,
    0x3F811111, 0x11111111,
    0x3F56C16C, 0x16C16C17,
    0x3F2A01A0, 0x1A01A01A,
    0x3EFA01A0, 0x1A01A01A,
    0x3EC71DE3, 0xA556C734,
    0x3E927E4F, 0xB7789F5C,
    0x3E5AE645, 0x67F544E4,
    0x3E21EED8, 0xEFF8D898,
    0x3DE61246, 0x13A86D09
};
static int LOG_C[24] = {
    0x3FF00000, 0x00000000,
    0x3FD55555, 0x55555555,
    0x3FC99999, 0x9999999A,
    0x3FC24924, 0x92492492,
    0x3FBC71C7, 0x1C71C71C,
    0x3FB745D1, 0x745D1746,
    0x3FB3B13B, 0x13B13B14,
    0x3FB11111, 0x11111111,
    0x3FAE1E1E, 0x1E1E1E1E,
    0x3FAAF286, 0xBCA1AF28,
    0x3FA86186, 0x18618618,
    0x3FA642C8, 0x590B2164
};

#define MCP(r, a) ((r)[0] = (a)[0], (r)[1] = (a)[1])
static void mmul(int *r, int *a, int *b) { MCP(r, a); d_mul(r, b); }
static void madd(int *r, int *a, int *b) { MCP(r, a); d_add(r, b); }
static void msub(int *r, int *a, int *b) { MCP(r, a); d_sub(r, b); }
static void mdiv(int *r, int *a, int *b) { MCP(r, a); d_div(r, b); }
static int mlt(int *a, int *b) { return d_cmp(a, b, 2) == -1; }       /* NaN: not less */
static int mgt(int *a, int *b) { return d_cmp(a, b, -2) == 1; }
static int misnan(int *a) { return (((unsigned)a[0] >> 20) & 0x7ff) == 0x7ff && (((unsigned)a[0] & 0xfffff) | (unsigned)a[1]) != 0; }
static int misinf(int *a) { return (((unsigned)a[0] >> 20) & 0x7ff) == 0x7ff && (((unsigned)a[0] & 0xfffff) | (unsigned)a[1]) == 0; }
static int misneg(int *a) { return a[0] < 0; }
static int mzero(int *a) { return (((unsigned)a[0] & 0x7fffffff) | (unsigned)a[1]) == 0; }
static void mset(int *r, int *k) { r[0] = k[0]; r[1] = k[1]; }
int rand(void);
static void mnan(int *r) { r[0] = 0x7ff80000; r[1] = 0; }
static void minf(int *r, int neg) { r[0] = neg ? (int)0xfff00000 : 0x7ff00000; r[1] = 0; }
static void mabs(int *a) { a[0] &= 0x7fffffff; }
/* r = poly(x): c[0] x^n + ... + c[n] given high-degree first */
static void mpoly(int *r, int *x, int *c, int n)
{
    int i, t[2];
    mset(r, c);
    for (i = 1; i < n; i++) { mmul(t, r, x); madd(r, t, c + 2 * i); }
}
static void mpoly_up(int *r, int *x, int *c, int n)      /* c[0] + c[1] x + ... + c[n-1] x^(n-1) (Horner) */
{
    int i, t[2];
    mset(r, c + 2 * (n - 1));
    for (i = n - 2; i >= 0; i--) { mmul(t, r, x); madd(r, t, c + 2 * i); }
}
static void mpow2i(int *r, int k)                              /* r = 2^k for -1022 <= k <= 1023 */
{
    r[0] = (k + 1023) << 20; r[1] = 0;
}
static void mscale(int *a, int k)                              /* a = a * 2^k, any k */
{
    int p[2], h;
    while (k > 1000) { mpow2i(p, 1000); d_mul(a, p); k -= 1000; }
    while (k < -1000) { mpow2i(p, -1000); d_mul(a, p); k += 1000; }
    h = k / 2;
    mpow2i(p, h); d_mul(a, p);
    mpow2i(p, k - h); d_mul(a, p);
}

/* ---- sin / cos ---- */
static void ksin(int *r, int *x)                                /* |x| <= pi/4 */
{
    int z[2], p[2], t[2];
    static int S[12];
    mmul(z, x, x);
    S[0] = MK_S6[0]; S[1] = MK_S6[1]; S[2] = MK_S5[0]; S[3] = MK_S5[1];
    S[4] = MK_S4[0]; S[5] = MK_S4[1]; S[6] = MK_S3[0]; S[7] = MK_S3[1];
    S[8] = MK_S2[0]; S[9] = MK_S2[1]; S[10] = MK_S1[0]; S[11] = MK_S1[1];
    mpoly(p, z, S, 6);                                          /* S1 + z(S2 + ...) written high-degree first */
    mmul(t, p, z); mmul(p, t, x);                               /* x^3 * poly */
    madd(r, x, p);
}
static void kcos(int *r, int *x)
{
    int z[2], p[2], t[2], w[2];
    static int C[12];
    mmul(z, x, x);
    C[0] = MK_C6[0]; C[1] = MK_C6[1]; C[2] = MK_C5[0]; C[3] = MK_C5[1];
    C[4] = MK_C4[0]; C[5] = MK_C4[1]; C[6] = MK_C3[0]; C[7] = MK_C3[1];
    C[8] = MK_C2[0]; C[9] = MK_C2[1]; C[10] = MK_C1[0]; C[11] = MK_C1[1];
    mpoly(p, z, C, 6);
    mmul(t, z, z); mmul(w, t, p);                               /* z^2 * poly */
    mmul(t, z, MK_HALF);                                         /* z/2 */
    msub(p, MK_ONE, t);
    madd(r, p, w);
}
/* reduce x to r in [-pi/4, pi/4]; returns the quadrant (0..3) or -1 when |x| is too large */
static int reduce(int *r, int *x)
{
    int ax[2], t[2], kd[2], q[2], k;
    MCP(ax, x); mabs(ax);
    mset(t, MK_TWO30);
    if (!mlt(ax, t)) return -1;
    mmul(t, x, MK_INVPIO2);
    d_add(t, MK_HALF);
    d_floor(t);
    k = d_toint(t);
    d_fromint(kd, k);
    mmul(q, kd, MK_PIO2_1); msub(r, x, q);
    mmul(q, kd, MK_PIO2_2); MCP(t, r); msub(r, t, q);
    mmul(q, kd, MK_PIO2_3); MCP(t, r); msub(r, t, q);
    mmul(q, kd, MK_PIO2_3T); MCP(t, r); msub(r, t, q);
    return k & 3;
}
void m_sin(int *a)
{
    int r[2], v[2], n;
    if (misnan(a) || misinf(a)) { mnan(a); return; }
    n = reduce(r, a);
    if (n < 0) { mnan(a); return; }
    if (n == 0 || n == 2) ksin(v, r); else kcos(v, r);
    if (n >= 2) d_neg(v);
    MCP(a, v);
}
void m_cos(int *a)
{
    int r[2], v[2], n;
    if (misnan(a) || misinf(a)) { mnan(a); return; }
    n = reduce(r, a);
    if (n < 0) { mnan(a); return; }
    if (n == 0 || n == 2) kcos(v, r); else ksin(v, r);
    if (n == 1 || n == 2) d_neg(v);
    MCP(a, v);
}
void m_tan(int *a)
{
    int r[2], s[2], c[2], n;
    if (misnan(a) || misinf(a)) { mnan(a); return; }
    n = reduce(r, a);
    if (n < 0) { mnan(a); return; }
    ksin(s, r); kcos(c, r);
    if (n & 1) { MCP(r, c); d_neg(r); mdiv(a, r, s); }          /* tan = -cos/sin on odd quadrants */
    else mdiv(a, s, c);
}

/* ---- atan family ---- */
static void katan(int *r, int *x)                               /* x >= 0 */
{
    int t[2], y[2], z[2], p[2], acc[2], num[2], den[2];
    int inv = 0, six = 0;
    MCP(y, x);
    if (mgt(y, MK_ONE)) { mdiv(t, MK_ONE, y); MCP(y, t); inv = 1; }
    if (mgt(y, MK_TAN15)) {
        mmul(num, y, MK_SQRT3); MCP(t, num); msub(num, t, MK_ONE);
        madd(den, MK_SQRT3, y);
        mdiv(y, num, den);
        six = 1;
    }
    mmul(z, y, y);
    mpoly_up(p, z, ATAN_C, 15);
    mmul(acc, p, y);
    if (six) { MCP(t, acc); madd(acc, t, MK_PIO6); }
    if (inv) { MCP(t, acc); msub(acc, MK_PIO2, t); }
    MCP(r, acc);
}
void m_atan(int *a)
{
    int neg = misneg(a), r[2];
    if (misnan(a)) return;
    mabs(a);
    if (misinf(a)) { MCP(r, MK_PIO2); }
    else katan(r, a);
    if (neg) d_neg(r);
    MCP(a, r);
}
static void atan2c(int *out, int *yy, int *xx)
{
    int y[2], x[2], r[2], q[2], yn, xn;
    MCP(y, yy); MCP(x, xx);
    if (misnan(y) || misnan(x)) { mnan(out); return; }
    yn = misneg(y); xn = misneg(x);
    if (mzero(y)) {
        if (xn) { MCP(out, MK_PI); } else { out[0] = 0; out[1] = 0; }
        if (yn) out[0] ^= (int)0x80000000;
        return;
    }
    if (mzero(x)) { MCP(out, MK_PIO2); if (yn) d_neg(out); return; }
    if (misinf(x)) {
        if (misinf(y)) { if (xn) { mmul(r, MK_PIO4, MK_THREE); } else { MCP(r, MK_PIO4); } }
        else if (xn) { MCP(r, MK_PI); } else { r[0] = 0; r[1] = 0; }
        if (yn) d_neg(r);
        MCP(out, r);
        return;
    }
    if (misinf(y)) { MCP(out, MK_PIO2); if (yn) d_neg(out); return; }
    mdiv(q, y, x);
    mabs(q);
    katan(r, q);
    if (xn) { MCP(q, r); msub(r, MK_PI, q); }
    if (yn) d_neg(r);
    MCP(out, r);
}
void m_atan2(int *a) { atan2c(a, a, a + 2); }
void m_asin(int *a)
{
    int x[2], t[2], u[2], v[2], w[2];
    if (misnan(a)) return;
    MCP(x, a);
    MCP(t, x); mabs(t);
    if (mgt(t, MK_ONE)) { mnan(a); return; }
    msub(u, MK_ONE, x); madd(v, MK_ONE, x); mmul(w, u, v); d_sqrt(w);
    atan2c(a, x, w);
}
void m_acos(int *a)
{
    int x[2], t[2], u[2], v[2], w[2];
    if (misnan(a)) return;
    MCP(x, a);
    MCP(t, x); mabs(t);
    if (mgt(t, MK_ONE)) { mnan(a); return; }
    msub(u, MK_ONE, x); madd(v, MK_ONE, x); mmul(w, u, v); d_sqrt(w);
    atan2c(a, w, x);
}

/* ---- exp / log / pow ---- */
void m_exp(int *a)
{
    int x[2], kd[2], q[2], r[2], t[2], p[2], k;
    if (misnan(a)) return;
    if (misinf(a)) { if (misneg(a)) { a[0] = 0; a[1] = 0; } return; }
    if (mgt(a, MK_T709)) { minf(a, 0); return; }
    if (mlt(a, MK_TM745)) { a[0] = 0; a[1] = 0; return; }
    MCP(x, a);
    mmul(t, x, MK_INVLN2); d_add(t, MK_HALF); d_floor(t);
    k = d_toint(t);
    d_fromint(kd, k);
    mmul(q, kd, MK_LN2_HI); msub(r, x, q);
    mmul(q, kd, MK_LN2_LO); MCP(t, r); msub(r, t, q);
    mpoly_up(p, r, EXP_C, 14);
    mscale(p, k);
    MCP(a, p);
}
static void mlog(int *r, int *x)                                /* x > 0, finite */
{
    int m[2], s[2], z[2], p[2], t[2], u[2], kd[2], k = 0, e;
    MCP(m, x);
    e = ((unsigned)m[0] >> 20) & 0x7ff;
    if (e == 0) { mmul(t, m, MK_TWO54); MCP(m, t); k = -54; e = ((unsigned)m[0] >> 20) & 0x7ff; }
    k += e - 1023;
    m[0] = (m[0] & 0x000fffff) | 0x3ff00000;                    /* m in [1, 2) */
    if (mgt(m, MK_SQRT2)) { mmul(t, m, MK_HALF); MCP(m, t); k++; }
    msub(u, m, MK_ONE); madd(t, m, MK_ONE); mdiv(s, u, t);
    mmul(z, s, s);
    mpoly_up(p, z, LOG_C, 12);
    mmul(t, p, s); mmul(u, t, MK_TWO);                           /* log(m) = 2 s P(s^2) */
    d_fromint(kd, k);
    mmul(p, kd, MK_LN2_LO); madd(t, u, p);
    mmul(p, kd, MK_LN2_HI); madd(r, p, t);
}
void m_log(int *a)
{
    int r[2];
    if (misnan(a)) return;
    if (mzero(a)) { minf(a, 1); return; }
    if (misneg(a)) { mnan(a); return; }
    if (misinf(a)) return;
    mlog(r, a);
    MCP(a, r);
}
void m_log10(int *a)
{
    int r[2], t[2], n[2], p[2], i, k;
    if (misnan(a)) return;
    if (mzero(a)) { minf(a, 1); return; }
    if (misneg(a)) { mnan(a); return; }
    if (misinf(a)) return;
    mlog(t, a);
    mmul(r, t, MK_INVLN10);
    MCP(t, r); d_add(t, MK_HALF); d_floor(t);
    k = d_toint(t);
    if (k >= 0 && k <= 22) {                                    /* exact powers of ten */
        d_fromint(p, 1);
        d_fromint(n, 10);
        for (i = 0; i < k; i++) d_mul(p, n);
        if (d_cmp(p, a, 2) == 0) { d_fromint(a, k); return; }
    }
    MCP(a, r);
}
static void mintpow(int *r, int *x, int n)                       /* x^n, n >= 0 */
{
    int b[2], t[2];
    d_fromint(r, 1);
    MCP(b, x);
    while (n) {
        if (n & 1) { MCP(t, r); mmul(r, t, b); }
        n >>= 1;
        if (n) { MCP(t, b); mmul(b, t, t); }
    }
}
void m_pow(int *a)                                              /* a = x, a+2 = y */
{
    int x[2], y[2], r[2], t[2], f[2], big[2], n, yneg, odd = 0;
    MCP(x, a); MCP(y, a + 2);
    if (mzero(y)) { d_fromint(a, 1); return; }
    if (misnan(x) || misnan(y)) { mnan(a); return; }
    MCP(f, y); d_floor(f);
    mset(big, MK_TWO30);
    MCP(t, y); mabs(t);
    d_fromint(big, 64);
    if (d_cmp(f, y, 2) == 0 && !mlt(big, t)) {                  /* small integral exponent: repeated squaring (exact when the result is) */
        yneg = misneg(y);
        n = d_toint(t);
        odd = n & 1;
        MCP(t, x); mabs(t);
        mintpow(r, t, n);
        if (misneg(x) && odd) d_neg(r);
        if (yneg) { d_fromint(t, 1); mdiv(a, t, r); } else MCP(a, r);
        return;
    }
    if (mzero(x)) { if (misneg(y)) minf(a, 0); else { a[0] = 0; a[1] = 0; } return; }
    odd = 0;
    if (misneg(x)) {                                            /* negative base: only an integral exponent is defined */
        if (misinf(x)) { if (misneg(y)) { a[0] = 0; a[1] = 0; } else minf(a, 0); return; }
        if (d_cmp(f, y, 2) != 0 || misinf(y)) { mnan(a); return; }
        mmul(t, f, MK_HALF); d_floor(t); mmul(r, t, MK_TWO);     /* odd when 2 floor(y/2) != y */
        odd = d_cmp(r, f, 2) != 0;
        d_neg(x);
    }
    if (misinf(x)) { if (misneg(y)) { a[0] = 0; a[1] = 0; } else minf(a, 0); return; }
    if (misinf(y)) {
        MCP(t, x);
        if (d_cmp(t, MK_ONE, 2) == 0) { mnan(a); return; }
        if (mgt(t, MK_ONE) == (misneg(y) == 0)) minf(a, 0); else { a[0] = 0; a[1] = 0; }
        return;
    }
    if (d_cmp(y, MK_HALF, 2) == 0 && !odd) { MCP(a, x); d_sqrt(a); return; }       /* sqrt is exact */
    mlog(t, x);
    mmul(r, t, y);
    MCP(a, r);
    m_exp(a);
    if (odd) d_neg(a);
}
void m_cbrt(int *a)
{
    int x[2], g[2], t[2], u[2], v[2], neg, i, k;
    if (misnan(a) || misinf(a) || mzero(a)) return;
    neg = misneg(a);
    MCP(x, a); mabs(x);
    mlog(t, x); mdiv(u, t, MK_THREE);
    MCP(g, u); m_exp(g);
    for (i = 0; i < 2; i++) {                                   /* Newton: g = g - (g^3 - x) / (3 g^2) */
        mmul(t, g, g); mmul(u, t, g); msub(v, u, x);
        mmul(u, t, MK_THREE); mdiv(t, v, u);
        MCP(u, g); msub(g, u, t);
    }
    MCP(t, g); d_add(t, MK_HALF); d_floor(t); k = d_toint(t);    /* a perfect cube comes out exactly */
    d_fromint(t, k); mmul(u, t, t); mmul(v, u, t);
    if (d_cmp(v, x, 2) == 0) MCP(g, t);
    if (neg) d_neg(g);
    MCP(a, g);
}
void m_rint(int *a)
{
    int f[2], d[2], t[2], two[2], h[2];
    if (misnan(a) || misinf(a)) return;
    MCP(t, a); mabs(t);
    d_fromint(two, 1); two[0] = 0x43300000; two[1] = 0;            /* 2^52 */
    if (!mlt(t, two)) return;
    MCP(f, a); d_floor(f);
    msub(d, a, f);
    if (mlt(d, MK_HALF)) { MCP(a, f); }
    else if (mgt(d, MK_HALF)) { madd(a, f, MK_ONE); }
    else {                                                       /* tie: the even neighbour */
        mmul(h, f, MK_HALF); MCP(t, h); d_floor(t); mmul(h, t, MK_TWO);
        if (d_cmp(h, f, 2) == 0) { MCP(a, f); } else { madd(a, f, MK_ONE); }
    }
}
void m_hypot(int *a)
{
    int x[2], y[2], t[2];
    MCP(x, a); MCP(y, a + 2);
    if (misinf(x) || misinf(y)) { minf(a, 0); return; }
    mmul(t, x, x); mmul(a, y, y); MCP(x, t); madd(t, x, a);
    MCP(a, t);
    d_sqrt(a);
}
void m_random(int *a)
{
    int r = ((rand() & 0x7fff) << 15) | (rand() & 0x7fff);
    int d[2];
    d_fromint(a, r);
    mset(d, MK_TWO30);
    d_div(a, d);
}
