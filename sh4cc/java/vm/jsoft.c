/* jsoft.c: IEEE-754 double (and the float<->long/double conversions) in pure integer arithmetic, for compilers whose own
 * double is only 32 bits (sh4cc).  Everything goes through an exact big-integer intermediate and one rounding step
 * (round-to-nearest-even), so results equal real hardware.  16-bit limbs keep every product inside 32 bits and need no
 * 64-bit type.  Included from jmath.c in the non-native build. */

#define BNL 280                          /* limbs of 16 bits: 4480 bits */
typedef struct Bn { unsigned w[BNL]; int n; } Bn;

static void bn_zero(Bn *b) { b->n = 0; }
static void bn_trim(Bn *b) { while (b->n > 0 && b->w[b->n - 1] == 0) b->n--; }
static void bn_u32(Bn *b, unsigned v) { b->w[0] = v & 0xffff; b->w[1] = v >> 16; b->n = 2; bn_trim(b); }
static void bn_u64(Bn *b, unsigned hi, unsigned lo)
{
    b->w[0] = lo & 0xffff; b->w[1] = lo >> 16; b->w[2] = hi & 0xffff; b->w[3] = hi >> 16; b->n = 4; bn_trim(b);
}
static int bn_bitlen(Bn *b)
{
    int n;
    unsigned t;
    if (b->n == 0) return 0;
    n = (b->n - 1) * 16;
    t = b->w[b->n - 1];
    while (t) { n++; t >>= 1; }
    return n;
}
static int bn_bit(Bn *b, int i)
{
    int l = i >> 4;
    if (i < 0 || l >= b->n) return 0;
    return (b->w[l] >> (i & 15)) & 1;
}
static int bn_lowbits(Bn *b, int cnt)                 /* any bit set among bits [0, cnt) */
{
    int i, full = cnt >> 4;
    for (i = 0; i < full && i < b->n; i++) if (b->w[i]) return 1;
    if ((cnt & 15) && full < b->n && (b->w[full] & ((1u << (cnt & 15)) - 1))) return 1;
    return 0;
}
static void bn_mulsmall(Bn *b, unsigned m)            /* m <= 0xffff */
{
    unsigned c = 0;
    int i;
    for (i = 0; i < b->n; i++) { unsigned t = b->w[i] * m + c; b->w[i] = t & 0xffff; c = t >> 16; }
    if (c && b->n < BNL) b->w[b->n++] = c;
}
static unsigned bn_divsmall(Bn *b, unsigned d)         /* d <= 0xffff: b /= d, returns the remainder */
{
    unsigned r = 0;
    int i;
    for (i = b->n - 1; i >= 0; i--) { unsigned t = (r << 16) | b->w[i]; b->w[i] = t / d; r = t % d; }
    bn_trim(b);
    return r;
}
static void bn_addsmall(Bn *b, unsigned v)
{
    int i = 0;
    unsigned c = v;
    while (c) {
        if (i >= b->n) { if (b->n >= BNL) return; b->w[b->n++] = 0; }
        c += b->w[i]; b->w[i] = c & 0xffff; c >>= 16; i++;
    }
}
static void bn_shl(Bn *b, int k)
{
    int ls = k >> 4, bs = k & 15, i;
    if (b->n == 0 || k <= 0) return;
    if (b->n + ls + 1 > BNL) { b->n = 0; return; }       /* cannot happen for our sizes */
    if (bs) {
        unsigned c = 0;
        for (i = 0; i < b->n; i++) { unsigned t = (b->w[i] << bs) | c; b->w[i] = t & 0xffff; c = t >> 16; }
        if (c) b->w[b->n++] = c;
    }
    if (ls) {
        for (i = b->n - 1; i >= 0; i--) b->w[i + ls] = b->w[i];
        for (i = 0; i < ls; i++) b->w[i] = 0;
        b->n += ls;
    }
}
static int bn_shr(Bn *b, int k)                        /* returns nonzero if any 1 bit was shifted out */
{
    int ls = k >> 4, bs = k & 15, i, lost;
    if (k <= 0) return 0;
    lost = bn_lowbits(b, k);
    if (ls >= b->n) { b->n = 0; return lost; }
    if (ls) { for (i = 0; i + ls < b->n; i++) b->w[i] = b->w[i + ls]; b->n -= ls; }
    if (bs) {
        for (i = 0; i < b->n; i++) b->w[i] = ((b->w[i] >> bs) | (i + 1 < b->n ? (b->w[i + 1] << (16 - bs)) : 0)) & 0xffff;
    }
    bn_trim(b);
    return lost;
}
static int bn_cmp(Bn *a, Bn *b)
{
    int i;
    if (a->n != b->n) return a->n < b->n ? -1 : 1;
    for (i = a->n - 1; i >= 0; i--) if (a->w[i] != b->w[i]) return a->w[i] < b->w[i] ? -1 : 1;
    return 0;
}
static void bn_add(Bn *a, Bn *b)
{
    int i, n = a->n > b->n ? a->n : b->n;
    unsigned c = 0;
    for (i = 0; i < n; i++) {
        unsigned t = (i < a->n ? a->w[i] : 0) + (i < b->n ? b->w[i] : 0) + c;
        a->w[i] = t & 0xffff; c = t >> 16;
    }
    a->n = n;
    if (c && n < BNL) a->w[a->n++] = c;
}
static void bn_sub(Bn *a, Bn *b)                       /* a -= b, requires a >= b */
{
    int i;
    unsigned br = 0;
    for (i = 0; i < a->n; i++) {
        unsigned bv = (i < b->n ? b->w[i] : 0) + br;
        if (a->w[i] >= bv) { a->w[i] -= bv; br = 0; } else { a->w[i] = a->w[i] + 0x10000 - bv; br = 1; }
    }
    bn_trim(a);
}
static void bn_mul(Bn *r, Bn *a, Bn *b)                /* r = a * b; r must not alias */
{
    int i, j;
    if (a->n == 0 || b->n == 0 || a->n + b->n > BNL) { r->n = 0; return; }
    for (i = 0; i < a->n + b->n; i++) r->w[i] = 0;
    for (i = 0; i < a->n; i++) {
        unsigned c = 0;
        for (j = 0; j < b->n; j++) {
            unsigned t = r->w[i + j] + a->w[i] * b->w[j] + c;
            r->w[i + j] = t & 0xffff; c = t >> 16;
        }
        r->w[i + b->n] = c;
    }
    r->n = a->n + b->n;
    bn_trim(r);
}
static void bn_copy(Bn *d, Bn *s) { int i; for (i = 0; i < s->n; i++) d->w[i] = s->w[i]; d->n = s->n; }
static void bn_setbit(Bn *b, int i)
{
    int l = i >> 4;
    while (b->n <= l) b->w[b->n++] = 0;
    b->w[l] |= 1u << (i & 15);
}
static void bn_lo64(Bn *b, unsigned *hi, unsigned *lo)
{
    *lo = (b->n > 0 ? b->w[0] : 0) | ((b->n > 1 ? b->w[1] : 0) << 16);
    *hi = (b->n > 2 ? b->w[2] : 0) | ((b->n > 3 ? b->w[3] : 0) << 16);
}

/* ---- unpack / pack ---- */
#define K_FINITE 0
#define K_ZERO 1
#define K_INF 2
#define K_NAN 3
/* value = (-1)^neg * m * 2^e2, m normalised to exactly 53 (24) bits for finite nonzero */
static int unpack(unsigned hi, unsigned lo, int isfloat, int *neg, int *e2, Bn *m)
{
    unsigned e, mh, ml;
    int L, mb = isfloat ? 24 : 53;
    *neg = (int)(hi >> 31);
    if (isfloat) { e = (hi >> 23) & 0xff; mh = 0; ml = hi & 0x7fffff; if (e == 255) return ml ? K_NAN : K_INF; }
    else { e = (hi >> 20) & 0x7ff; mh = hi & 0xfffff; ml = lo; if (e == 2047) return (mh | ml) ? K_NAN : K_INF; }
    if (e == 0) {
        if (mh == 0 && ml == 0) return K_ZERO;
        *e2 = isfloat ? -149 : -1074;
    } else {
        if (isfloat) ml |= 0x800000; else mh |= 0x100000;
        *e2 = (int)e - (isfloat ? 150 : 1075);
    }
    bn_u64(m, mh, ml);
    L = bn_bitlen(m);
    if (L < mb) { bn_shl(m, mb - L); *e2 -= mb - L; }
    return K_FINITE;
}
/* round v * 2^e2 (+ sticky) to nearest even and encode; out[0], out[1] for a double, out[0] for a float */
static void round_pack(int neg, Bn *v, int e2, int sticky, int isfloat, int *out)
{
    int mb = isfloat ? 24 : 53, emin = isfloat ? -149 : -1074, bias = isfloat ? 127 : 1023, emaxb = isfloat ? 255 : 2047;
    int L, pos, biased;
    unsigned mh, ml, sg = neg ? 0x80000000u : 0;
    L = bn_bitlen(v);
    if (L == 0) { out[0] = (int)sg; out[1] = 0; return; }
    pos = L - mb;
    if (e2 + pos < emin) pos = emin - e2;
    if (pos > 0) {
        int half = bn_bit(v, pos - 1), low = bn_lowbits(v, pos - 1) || sticky;
        bn_shr(v, pos);
        bn_lo64(v, &mh, &ml);
        if (half && (low || (ml & 1))) {
            Bn one;
            bn_u32(&one, 1);
            bn_add(v, &one);
            bn_lo64(v, &mh, &ml);
        }
        if (bn_bitlen(v) > mb) { bn_shr(v, 1); pos++; bn_lo64(v, &mh, &ml); }
    } else {
        if (pos < 0) bn_shl(v, -pos);
        bn_lo64(v, &mh, &ml);
    }
    if (bn_bitlen(v) < mb) biased = 0;                    /* subnormal: the exponent is pinned at emin */
    else biased = e2 + pos + (mb - 1) + bias;
    if (biased >= emaxb) { if (isfloat) { out[0] = (int)(sg | 0x7f800000u); out[1] = 0; } else { out[0] = (int)(sg | 0x7ff00000u); out[1] = 0; } return; }
    if (isfloat) { out[0] = (int)(sg | ((unsigned)biased << 23) | (ml & 0x7fffff)); out[1] = 0; }
    else { out[0] = (int)(sg | ((unsigned)biased << 20) | (mh & 0xfffff)); out[1] = (int)ml; }
}
#define D_NAN_HI 0x7ff80000
static void set_nan(int *a) { a[0] = D_NAN_HI; a[1] = 0; }
static void set_inf(int *a, int neg) { a[0] = (int)((neg ? 0x80000000u : 0) | 0x7ff00000u); a[1] = 0; }

void d_neg(int *a) { a[0] ^= (int)0x80000000; }
static void addsub(int *a, int *b, int subtract)
{
    int na, nb, ea, eb, ka, kb, s, diff, sticky = 0, rn;
    Bn ma, mb, v;
    int r[2];
    ka = unpack((unsigned)a[0], (unsigned)a[1], 0, &na, &ea, &ma);
    kb = unpack((unsigned)b[0], (unsigned)b[1], 0, &nb, &eb, &mb);
    if (subtract) nb = !nb;
    if (ka == K_NAN || kb == K_NAN) { set_nan(a); return; }
    if (ka == K_INF) { if (kb == K_INF && na != nb) set_nan(a); return; }
    if (kb == K_INF) { set_inf(a, nb); return; }
    if (kb == K_ZERO) { if (ka == K_ZERO && na != nb) { a[0] = 0; a[1] = 0; } return; }
    if (ka == K_ZERO) {
        a[0] = b[0]; a[1] = b[1];
        if (subtract) a[0] ^= (int)0x80000000;
        return;
    }
    if (ea < eb) {                                        /* make a the one with the larger exponent */
        Bn t; int ti;
        bn_copy(&t, &ma); bn_copy(&ma, &mb); bn_copy(&mb, &t);
        ti = ea; ea = eb; eb = ti; ti = na; na = nb; nb = ti;
    }
    diff = ea - eb;
    s = diff < 66 ? diff : 66;
    bn_shl(&ma, s);
    ea -= s;
    if (diff - s > 0) { sticky = 1; bn_zero(&mb); }       /* the smaller operand lies far below: only a sticky bit remains */
    bn_shl(&ma, 2); bn_shl(&mb, 2); ea -= 2;
    if (sticky) bn_addsmall(&mb, 1);
    bn_copy(&v, &ma);
    if (na == nb) { bn_add(&v, &mb); rn = na; }
    else if (bn_cmp(&ma, &mb) >= 0) { bn_sub(&v, &mb); rn = na; }
    else { bn_copy(&v, &mb); bn_sub(&v, &ma); rn = nb; }
    if (v.n == 0) { a[0] = 0; a[1] = 0; return; }
    round_pack(rn, &v, ea, 0, 0, r);
    a[0] = r[0]; a[1] = r[1];
}
void d_add(int *a, int *b) { addsub(a, b, 0); }
void d_sub(int *a, int *b) { addsub(a, b, 1); }
void d_mul(int *a, int *b)
{
    int na, nb, ea, eb, ka, kb, r[2];
    Bn ma, mb, v;
    ka = unpack((unsigned)a[0], (unsigned)a[1], 0, &na, &ea, &ma);
    kb = unpack((unsigned)b[0], (unsigned)b[1], 0, &nb, &eb, &mb);
    if (ka == K_NAN || kb == K_NAN || (ka == K_INF && kb == K_ZERO) || (ka == K_ZERO && kb == K_INF)) { set_nan(a); return; }
    if (ka == K_INF || kb == K_INF) { set_inf(a, na != nb); return; }
    if (ka == K_ZERO || kb == K_ZERO) { a[0] = (na != nb) ? (int)0x80000000 : 0; a[1] = 0; return; }
    bn_mul(&v, &ma, &mb);
    round_pack(na != nb, &v, ea + eb, 0, 0, r);
    a[0] = r[0]; a[1] = r[1];
}
void d_div(int *a, int *b)
{
    int na, nb, ea, eb, ka, kb, r[2], j, sticky;
    Bn ma, mb, q, t;
    ka = unpack((unsigned)a[0], (unsigned)a[1], 0, &na, &ea, &ma);
    kb = unpack((unsigned)b[0], (unsigned)b[1], 0, &nb, &eb, &mb);
    if (ka == K_NAN || kb == K_NAN || (ka == K_INF && kb == K_INF) || (ka == K_ZERO && kb == K_ZERO)) { set_nan(a); return; }
    if (ka == K_INF || kb == K_ZERO) { set_inf(a, na != nb); return; }
    if (kb == K_INF || ka == K_ZERO) { a[0] = (na != nb) ? (int)0x80000000 : 0; a[1] = 0; return; }
    bn_shl(&ma, 56);
    bn_zero(&q);
    bn_copy(&t, &mb);
    bn_shl(&t, 57);
    for (j = 57; j >= 0; j--) {
        if (bn_cmp(&ma, &t) >= 0) { bn_sub(&ma, &t); bn_setbit(&q, j); }
        bn_shr(&t, 1);
    }
    sticky = ma.n != 0;
    round_pack(na != nb, &q, ea - eb - 56, sticky, 0, r);
    a[0] = r[0]; a[1] = r[1];
}
void d_rem(int *a, int *b)
{
    int na, nb, ea, eb, ka, kb, r[2], i, diff;
    Bn ma, mb;
    ka = unpack((unsigned)a[0], (unsigned)a[1], 0, &na, &ea, &ma);
    kb = unpack((unsigned)b[0], (unsigned)b[1], 0, &nb, &eb, &mb);
    if (ka == K_NAN || kb == K_NAN || ka == K_INF || kb == K_ZERO) { set_nan(a); return; }
    if (kb == K_INF || ka == K_ZERO) return;
    if (ea < eb || (ea == eb && bn_cmp(&ma, &mb) < 0)) return;       /* |a| < |b| */
    diff = ea - eb;
    if (bn_cmp(&ma, &mb) >= 0) bn_sub(&ma, &mb);
    for (i = 0; i < diff; i++) {
        bn_shl(&ma, 1);
        if (bn_cmp(&ma, &mb) >= 0) bn_sub(&ma, &mb);
    }
    round_pack(na, &ma, eb, 0, 0, r);
    a[0] = r[0]; a[1] = r[1];
}
int d_cmp(int *a, int *b, int nanres)
{
    unsigned ah = (unsigned)a[0], bh = (unsigned)b[0];
    unsigned am = ah & 0x7fffffff, bm = bh & 0x7fffffff;
    int an, bn;
    if (am > 0x7ff00000 || (am == 0x7ff00000 && a[1])) return nanres;
    if (bm > 0x7ff00000 || (bm == 0x7ff00000 && b[1])) return nanres;
    if (am == 0 && a[1] == 0 && bm == 0 && b[1] == 0) return 0;
    an = (int)(ah >> 31); bn = (int)(bh >> 31);
    if (an != bn) return an ? -1 : 1;
    {
        int c;
        if (am != bm) c = am < bm ? -1 : 1;
        else if ((unsigned)a[1] != (unsigned)b[1]) c = (unsigned)a[1] < (unsigned)b[1] ? -1 : 1;
        else c = 0;
        return an ? -c : c;
    }
}
static void pack_int(int neg, unsigned hi, unsigned lo, int isfloat, int *out)      /* |value| as hi:lo */
{
    Bn v;
    bn_u64(&v, hi, lo);
    round_pack(neg, &v, 0, 0, isfloat, out);
}
void d_fromint(int *a, int v)
{
    int r[2];
    pack_int(v < 0, 0, v < 0 ? 0u - (unsigned)v : (unsigned)v, 0, r);
    a[0] = r[0]; a[1] = r[1];
}
void d_fromlong(int *a, int *l)
{
    int r[2], t[2];
    t[0] = l[0]; t[1] = l[1];
    if (t[0] < 0) l_neg(t);
    pack_int(l[0] < 0, (unsigned)t[0], (unsigned)t[1], 0, r);
    a[0] = r[0]; a[1] = r[1];
}
void f_fromlong(int *l, int *out)
{
    int r[2], t[2];
    t[0] = l[0]; t[1] = l[1];
    if (t[0] < 0) l_neg(t);
    pack_int(l[0] < 0, (unsigned)t[0], (unsigned)t[1], 1, r);
    out[0] = r[0];
}
void d_fromfloat(int *a, int fb)
{
    int neg, e2, k, r[2];
    Bn m;
    k = unpack((unsigned)fb, 0, 1, &neg, &e2, &m);
    if (k == K_NAN) { set_nan(a); return; }
    if (k == K_INF) { set_inf(a, neg); return; }
    if (k == K_ZERO) { a[0] = neg ? (int)0x80000000 : 0; a[1] = 0; return; }
    round_pack(neg, &m, e2, 0, 0, r);
    a[0] = r[0]; a[1] = r[1];
}
int d_tofloat(int *a)
{
    int neg, e2, k, r[2];
    Bn m;
    k = unpack((unsigned)a[0], (unsigned)a[1], 0, &neg, &e2, &m);
    if (k == K_NAN) return 0x7fc00000;
    if (k == K_INF) return (int)((neg ? 0x80000000u : 0) | 0x7f800000u);
    if (k == K_ZERO) return neg ? (int)0x80000000 : 0;
    round_pack(neg, &m, e2, 0, 1, r);
    return r[0];
}
/* truncate toward zero into a signed integer of `bits` bits (32 or 64), saturating; out is hi:lo */
static void to_integer(unsigned hi, unsigned lo, int isfloat, int bits, int *out)
{
    int neg, e2, k, L;
    Bn m;
    unsigned mh, ml;
    k = unpack(hi, lo, isfloat, &neg, &e2, &m);
    out[0] = out[1] = 0;
    if (k == K_NAN || k == K_ZERO) return;
    if (k == K_INF) goto sat;
    if (e2 < 0) bn_shr(&m, -e2); else bn_shl(&m, e2 > 70 ? 70 : e2);
    L = bn_bitlen(&m);
    if (L > bits - 1) {
        if (!(neg && L == bits && bn_lowbits(&m, bits - 1) == 0)) goto sat;      /* exactly -2^(bits-1) is representable */
    }
    bn_lo64(&m, &mh, &ml);
    if (bits == 32) { out[1] = neg ? (int)(0u - ml) : (int)ml; out[0] = out[1] < 0 ? -1 : 0; return; }
    out[0] = (int)mh; out[1] = (int)ml;
    if (neg) l_neg(out);
    return;
sat:
    if (bits == 32) { out[1] = neg ? (int)0x80000000 : 0x7fffffff; out[0] = neg ? -1 : 0; }
    else { out[0] = neg ? (int)0x80000000 : 0x7fffffff; out[1] = neg ? 0 : -1; }
}
int d_toint(int *a) { int o[2]; to_integer((unsigned)a[0], (unsigned)a[1], 0, 32, o); return o[1]; }
void d_tolong(int *a, int *out) { int o[2]; to_integer((unsigned)a[0], (unsigned)a[1], 0, 64, o); out[0] = o[0]; out[1] = o[1]; }
void f_tolong(int a, int *out) { int o[2]; to_integer((unsigned)a, 0, 1, 64, o); out[0] = o[0]; out[1] = o[1]; }

/* ---- decimal <-> binary ---- */
/* digs[0..nd) is the decimal significand, its first digit sits at 10^dexp.  Returns the encoded value in out. */
static void digits_to_bits(const char *digs, int nd, int dexp, int neg, int isfloat, int *out)
{
    Bn d, v;
    int i, k, Ld, Lden, s, j, sticky;
    unsigned chunk, scale;
    while (nd > 0 && digs[0] == '0') { digs++; nd--; dexp--; }
    if (nd == 0) { out[0] = neg ? (int)0x80000000 : 0; out[1] = 0; return; }
    if (dexp > (isfloat ? 40 : 310)) { if (isfloat) { out[0] = (int)((neg ? 0x80000000u : 0) | 0x7f800000u); out[1] = 0; } else set_inf(out, neg); return; }
    if (dexp < (isfloat ? -50 : -330)) { out[0] = neg ? (int)0x80000000 : 0; out[1] = 0; return; }
    bn_zero(&d);
    {
        int cut = nd > 780 ? 780 : nd, extra = nd > 780;
        for (i = 0; i < cut; ) {
            chunk = 0; scale = 1;
            for (j = 0; j < 4 && i < cut; j++, i++) { chunk = chunk * 10 + (unsigned)(digs[i] - '0'); scale *= 10; }
            bn_mulsmall(&d, scale);
            bn_addsmall(&d, chunk);
        }
        if (extra) {                                       /* dropped digits only matter as a sticky 1 */
            int z = 0;
            for (i = 780; i < nd; i++) if (digs[i] != '0') z = 1;
            bn_mulsmall(&d, 10);
            bn_addsmall(&d, z ? 1u : 0u);
            k = dexp + 1 - 781;
        } else k = dexp + 1 - cut;
    }
    if (k >= 0) {
        for (i = 0; i < k; ) {
            int step = k - i > 4 ? 4 : k - i;
            scale = 1;
            for (j = 0; j < step; j++) scale *= 10;
            bn_mulsmall(&d, scale);
            i += step;
            if (bn_bitlen(&d) > 1100) { if (isfloat) out[0] = (int)((neg ? 0x80000000u : 0) | 0x7f800000u); else set_inf(out, neg); return; }
        }
        round_pack(neg, &d, 0, 0, isfloat, out);
        return;
    }
    bn_zero(&v);
    bn_u32(&v, 1);
    for (i = 0; i < -k; ) {
        int step = -k - i > 4 ? 4 : -k - i;
        scale = 1;
        for (j = 0; j < step; j++) scale *= 10;
        bn_mulsmall(&v, scale);
        i += step;
    }
    Ld = bn_bitlen(&d);
    Lden = bn_bitlen(&v);
    s = 58 + Lden - Ld;
    if (s < 0) s = 0;
    bn_shl(&d, s);
    {
        Bn q, t;
        int jmax = Ld + s - Lden + 1;
        bn_zero(&q);
        bn_copy(&t, &v);
        bn_shl(&t, jmax);
        for (j = jmax; j >= 0; j--) {
            if (bn_cmp(&d, &t) >= 0) { bn_sub(&d, &t); bn_setbit(&q, j); }
            bn_shr(&t, 1);
        }
        sticky = d.n != 0;
        round_pack(neg, &q, -s, sticky, isfloat, out);
    }
}
int parse_double(const char *s, int *out)
{
    char digs[1100];
    int nd = 0, nint = 0, seen_pt = 0, anyd = 0, neg = 0, ex = 0, exneg = 0;
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') s++;
    if (*s == '+' || *s == '-') { neg = *s == '-'; s++; }
    if (!strncmp(s, "NaN", 3)) { s += 3; while (*s == ' ') s++; if (*s) return 0; set_nan(out); return 1; }
    if (!strncmp(s, "Infinity", 8)) { s += 8; while (*s == ' ') s++; if (*s) return 0; set_inf(out, neg); return 1; }
    for (;; s++) {
        if (*s >= '0' && *s <= '9') {
            anyd = 1;
            if (!seen_pt) nint++;
            if (nd < 1090) digs[nd++] = *s;
        } else if (*s == '.' && !seen_pt) seen_pt = 1;
        else break;
    }
    if (!anyd) return 0;
    if (*s == 'e' || *s == 'E') {
        s++;
        if (*s == '+' || *s == '-') { exneg = *s == '-'; s++; }
        if (!(*s >= '0' && *s <= '9')) return 0;
        while (*s >= '0' && *s <= '9') { if (ex < 100000) ex = ex * 10 + (*s - '0'); s++; }
    }
    if (*s == 'f' || *s == 'F' || *s == 'd' || *s == 'D') s++;
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') s++;
    if (*s) return 0;
    if (nint > nd) nint = nd;
    digits_to_bits(digs, nd, nint - 1 + (exneg ? -ex : ex), neg, 0, out);
    return 1;
}
/* shortest round-trip digits: exact decimal expansion, then the shortest correctly rounded prefix that reads back identically */
int dbl_digits(int *a, int isfloat, char *digs, int *dexp)
{
    int neg, e2, i, L, nd, p, maxp = isfloat ? 9 : 17, k;
    Bn m, t;
    static char full[1000];
    unsigned orig0 = (unsigned)a[0], orig1 = isfloat ? 0 : (unsigned)a[1];
    unpack(orig0 & 0x7fffffffu, orig1, isfloat, &neg, &e2, &m);
    if (e2 >= 0) bn_shl(&m, e2);
    else for (i = 0; i < -e2; ) { int step = -e2 - i > 6 ? 6 : -e2 - i, f = 1, j; for (j = 0; j < step; j++) f *= 5; bn_mulsmall(&m, f); i += step; }
    /* decimal string of m */
    L = 0;
    while (m.n) { unsigned r = bn_divsmall(&m, 10000); for (i = 0; i < 4; i++) { full[L++] = (char)('0' + r % 10); r /= 10; } }
    while (L > 1 && full[L - 1] == '0') L--;               /* high zero padding */
    for (i = 0; i < L / 2; i++) { char c = full[i]; full[i] = full[L - 1 - i]; full[L - 1 - i] = c; }
    full[L] = 0;
    /* value = full * 10^(e2) when e2<0 (5^-e2 scaling), or full * 1 when e2>=0 */
    k = (e2 < 0 ? e2 : 0);
    *dexp = L - 1 + k;
    nd = L;
    while (nd > 1 && full[nd - 1] == '0') nd--;
    (void)t;
    for (p = 1; p <= maxp; p++) {
        char cand[24];
        int cd = p, de = *dexp, up = 0, o[2];
        if (p >= nd) { memcpy(cand, full, nd); cd = nd; }
        else {
            memcpy(cand, full, p);
            if (full[p] > '5') up = 1;
            else if (full[p] == '5') {
                int rest = 0;
                for (i = p + 1; i < nd; i++) if (full[i] != '0') rest = 1;
                up = rest || ((cand[p - 1] - '0') & 1);
            }
            if (up) {
                for (i = p - 1; i >= 0; i--) { if (cand[i] == '9') cand[i] = '0'; else { cand[i]++; break; } }
                if (i < 0) { memmove(cand + 1, cand, p - 1); cand[0] = '1'; de++; }
            }
        }
        digits_to_bits(cand, cd, de, neg, isfloat, o);
        if ((unsigned)o[0] == (orig0 | (neg ? 0x80000000u : 0)) * 0 + (unsigned)((neg ? 0x80000000u : 0) | (orig0 & 0x7fffffffu)) && (isfloat || (unsigned)o[1] == orig1)) {
            memcpy(digs, cand, cd);
            nd = cd;
            while (nd > 1 && digs[nd - 1] == '0') nd--;
            digs[nd] = 0;
            *dexp = de;
            return nd;
        }
        if (p >= nd) break;
    }
    memcpy(digs, full, nd > 20 ? 20 : nd);
    nd = nd > 17 ? 17 : nd;
    digs[nd] = 0;
    return nd;
}

/* ---- Math.sqrt / floor / ceil without a libm ---- */
void d_sqrt(int *a)
{
    int neg, e2, k, r[2], j, sticky;
    Bn m, root, cand, sq;
    k = unpack((unsigned)a[0], (unsigned)a[1], 0, &neg, &e2, &m);
    if (k == K_NAN) { set_nan(a); return; }
    if (k == K_ZERO) return;
    if (neg) { set_nan(a); return; }
    if (k == K_INF) return;
    if (e2 & 1) { bn_shl(&m, 1); e2--; }
    bn_shl(&m, 60);
    bn_zero(&root);
    for (j = 58; j >= 0; j--) {
        bn_copy(&cand, &root);
        bn_setbit(&cand, j);
        bn_mul(&sq, &cand, &cand);
        if (bn_cmp(&sq, &m) <= 0) bn_copy(&root, &cand);
    }
    bn_mul(&sq, &root, &root);
    sticky = bn_cmp(&sq, &m) != 0;
    round_pack(0, &root, (e2 - 60) / 2, sticky, 0, r);
    a[0] = r[0]; a[1] = r[1];
}
static void floorceil(int *a, int ceil)
{
    int neg, e2, k, r[2], frac;
    Bn m, one;
    k = unpack((unsigned)a[0], (unsigned)a[1], 0, &neg, &e2, &m);
    if (k != K_FINITE || e2 >= 0) return;
    frac = bn_shr(&m, -e2);
    if (frac && (ceil ? !neg : neg)) { bn_u32(&one, 1); bn_add(&m, &one); }
    round_pack(neg, &m, 0, 0, 0, r);
    a[0] = r[0]; a[1] = r[1];
}
void d_floor(int *a) { floorceil(a, 0); }
void d_ceil(int *a) { floorceil(a, 1); }
