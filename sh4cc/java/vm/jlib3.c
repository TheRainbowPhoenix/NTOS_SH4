/* jlib3.c - extra java.lang natives (bit ops, String constructors of boxes, Math extras, Thread names).
   #included by jlib.c after jfile.c; relies on helpers defined earlier in jlib.c. */

#define W_NFE(s) do { char m_[300]; sprintf(m_, "For input string: \"%.250s\"", s); free(s); vm_throw(vm, "java/lang/NumberFormatException", m_); return; } while (0)

static int bits_clz(unsigned v) { int n = 0; if (!v) return 32; if (!(v & 0xFFFF0000u)) { n += 16; v <<= 16; } if (!(v & 0xFF000000u)) { n += 8; v <<= 8; } if (!(v & 0xF0000000u)) { n += 4; v <<= 4; } if (!(v & 0xC0000000u)) { n += 2; v <<= 2; } if (!(v & 0x80000000u)) n++; return n; }
static int bits_ctz(unsigned v) { return v ? 31 - bits_clz(v & (0u - v)) : 32; }
static int bits_pop(unsigned v) { int n = 0; while (v) { v &= v - 1; n++; } return n; }
static unsigned bits_rev(unsigned v) { unsigned r = 0; int i; for (i = 0; i < 32; i++) { r = (r << 1) | (v & 1); v >>= 1; } return r; }

/* ---- Integer */
static void n_int_nlz(JVM *vm, int *a) { a[0] = bits_clz((unsigned)a[0]); }
static void n_int_ntz(JVM *vm, int *a) { a[0] = bits_ctz((unsigned)a[0]); }
static void n_int_high(JVM *vm, int *a) { a[0] = a[0] ? (int)(0x80000000u >> bits_clz((unsigned)a[0])) : 0; }
static void n_int_low(JVM *vm, int *a) { a[0] = a[0] & -a[0]; }
static void n_int_reverse(JVM *vm, int *a) { a[0] = (int)bits_rev((unsigned)a[0]); }
static void n_int_revbytes(JVM *vm, int *a) { unsigned v = (unsigned)a[0]; a[0] = (int)((v >> 24) | ((v >> 8) & 0xFF00u) | ((v << 8) & 0xFF0000u) | (v << 24)); }
static void n_int_rotl(JVM *vm, int *a) { unsigned v = (unsigned)a[0]; int n = a[1] & 31; a[0] = (int)(n ? (v << n) | (v >> (32 - n)) : v); }
static void n_int_rotr(JVM *vm, int *a) { unsigned v = (unsigned)a[0]; int n = a[1] & 31; a[0] = (int)(n ? (v >> n) | (v << (32 - n)) : v); }
static void n_int_hash_s(JVM *vm, int *a) { }
static void n_int_init_s(JVM *vm, int *a)
{
    int t[2], self = a[0];
    t[0] = a[1];
    n_int_parse(vm, t);
    if (vm->exc) return;
    OBJ(self)->d[0] = t[0];
}
static void n_int_ucompare(JVM *vm, int *a) { unsigned x = (unsigned)a[0], y = (unsigned)a[1]; a[0] = x < y ? -1 : x > y; }
static void n_int_toulong(JVM *vm, int *a) { a[1] = a[0]; a[0] = 0; }

/* ---- Long (words: [0]=high, [1]=low) */
static void n_long_bitcount(JVM *vm, int *a) { a[0] = bits_pop((unsigned)a[0]) + bits_pop((unsigned)a[1]); }
static void n_long_signum(JVM *vm, int *a) { a[0] = a[0] < 0 ? -1 : (a[0] || a[1]) ? 1 : 0; }
static void n_long_nlz(JVM *vm, int *a) { a[0] = a[0] ? bits_clz((unsigned)a[0]) : 32 + bits_clz((unsigned)a[1]); }
static void n_long_ntz(JVM *vm, int *a) { a[0] = a[1] ? bits_ctz((unsigned)a[1]) : 32 + bits_ctz((unsigned)a[0]); }
static void n_long_radix_str(JVM *vm, int *a, int shift)
{
    char b[80];
    unsigned hi = (unsigned)a[0], lo = (unsigned)a[1];
    int mask = (1 << shift) - 1, n = 0, i;
    char t[80];
    if (!hi && !lo) { ret_str(vm, a, "0"); return; }
    while (hi || lo) {
        t[n++] = "0123456789abcdef"[lo & mask];
        lo = (lo >> shift) | (hi << (32 - shift));
        hi >>= shift;
    }
    for (i = 0; i < n; i++) b[i] = t[n - 1 - i];
    b[n] = 0;
    ret_str(vm, a, b);
}
static void n_long_tobin(JVM *vm, int *a) { n_long_radix_str(vm, a, 1); }
static void n_long_tooct(JVM *vm, int *a) { n_long_radix_str(vm, a, 3); }
static void n_long_compareto(JVM *vm, int *a) { Obj *x = OBJ(a[0]), *y = OBJ(a[1]); int p[2], q[2]; p[0] = x->d[0]; p[1] = x->d[1]; q[0] = y->d[0]; q[1] = y->d[1]; a[0] = l_cmp(p, q); }
static void n_long_tofloat(JVM *vm, int *a) { Obj *x = OBJ(a[0]); int p[2]; p[0] = x->d[0]; p[1] = x->d[1]; f_fromlong(p, a); }
static void n_long_tofloat_j(JVM *vm, int *a) { int out; f_fromlong(a, &out); a[0] = out; }
static void n_long_hash_j(JVM *vm, int *a) { a[0] = a[0] ^ a[1]; }
static void n_long_init_s(JVM *vm, int *a)
{
    int self = a[0], t[2];
    t[0] = a[1];
    n_long_parse(vm, t);
    if (vm->exc) return;
    OBJ(self)->d[0] = t[0]; OBJ(self)->d[1] = t[1];
}
static void n_long_valueof_s(JVM *vm, int *a)
{
    n_long_parse(vm, a);
    if (vm->exc) return;
    n_long_valueof(vm, a);
}
static void n_long_parse_r(JVM *vm, int *a)
{
    char *s;
    int sign = 0, i = 0, radix = a[1], hi = 0, lo = 0, any = 0;
    if (!OBJ(a[0])) { vm_throw(vm, "java/lang/NumberFormatException", "null"); return; }
    s = jstr(vm, a[0]);
    if (s[0] == '-') { sign = 1; i++; } else if (s[0] == '+') i++;
    for (; s[i]; i++) {
        int d, k;
        unsigned long long_dummy = 0; (void)long_dummy;
        d = s[i] >= '0' && s[i] <= '9' ? s[i] - '0' : s[i] >= 'a' && s[i] <= 'z' ? s[i] - 'a' + 10 : s[i] >= 'A' && s[i] <= 'Z' ? s[i] - 'A' + 10 : 99;
        if (d >= radix) W_NFE(s);
        { /* (hi:lo) = (hi:lo) * radix + d, 16-bit limbs */
            unsigned p0 = (unsigned)(lo & 0xFFFF) * radix + d, p1 = ((unsigned)lo >> 16) * radix + (p0 >> 16);
            unsigned p2 = (unsigned)(hi & 0xFFFF) * radix + (p1 >> 16), p3 = ((unsigned)hi >> 16) * radix + (p2 >> 16);
            if (p3 >> 16) W_NFE(s);
            lo = (int)((p1 << 16) | (p0 & 0xFFFF));
            hi = (int)((p3 << 16) | (p2 & 0xFFFF));
            k = 0; (void)k;
        }
        any = 1;
    }
    if (!any) W_NFE(s);
    if (sign) { lo = -lo; hi = ~hi + (lo == 0); }
    else if (hi < 0) W_NFE(s);
    free(s);
    a[0] = hi; a[1] = lo;
}

/* ---- Double / Float */
static void n_dbl_init_s(JVM *vm, int *a)
{
    int self = a[0], v[2];
    char *s;
    if (!OBJ(a[1])) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    s = jstr(vm, a[1]);
    if (!parse_double(s, v)) W_NFE(s);
    free(s);
    OBJ(self)->d[0] = v[0]; OBJ(self)->d[1] = v[1];
}
static int dbl_is_inf(int hi, int lo) { return ((unsigned)hi & 0x7FFFFFFFu) == 0x7FF00000u && lo == 0; }
static void n_dbl_isinf_d(JVM *vm, int *a) { a[0] = dbl_is_inf(a[0], a[1]); }
static void n_dbl_isinf(JVM *vm, int *a) { Obj *o = OBJ(a[0]); a[0] = dbl_is_inf(o->d[0], o->d[1]); }
static void n_dbl_isfinite(JVM *vm, int *a) { a[0] = (((unsigned)a[0] >> 20) & 0x7FF) != 0x7FF; }
static void n_dbl_compareto(JVM *vm, int *a) { Obj *x = OBJ(a[0]), *y = OBJ(a[1]); int p[2], q[2]; p[0] = x->d[0]; p[1] = x->d[1]; q[0] = y->d[0]; q[1] = y->d[1]; a[0] = d_cmp(p, q, 1); }
static void n_dbl_tofloat(JVM *vm, int *a) { Obj *x = OBJ(a[0]); int p[2]; p[0] = x->d[0]; p[1] = x->d[1]; a[0] = d_tofloat(p); }
static void n_dbl_tolong(JVM *vm, int *a) { Obj *x = OBJ(a[0]); int p[2], out[2]; p[0] = x->d[0]; p[1] = x->d[1]; d_tolong(p, out); a[0] = out[0]; a[1] = out[1]; }
static void n_dbl_tolong_d(JVM *vm, int *a) { int out[2]; d_tolong(a, out); a[0] = out[0]; a[1] = out[1]; }
static void n_dbl_toshort(JVM *vm, int *a) { Obj *x = OBJ(a[0]); int p[2]; p[0] = x->d[0]; p[1] = x->d[1]; a[0] = (short)d_toint(p); }
static void n_dbl_tobyte(JVM *vm, int *a) { Obj *x = OBJ(a[0]); int p[2]; p[0] = x->d[0]; p[1] = x->d[1]; a[0] = (signed char)d_toint(p); }
static void n_dbl_hash_d(JVM *vm, int *a) { a[0] = a[0] ^ a[1]; }

static void n_flt_init_f(JVM *vm, int *a) { OBJ(a[0])->d[0] = a[1]; }
static void n_flt_init_d(JVM *vm, int *a) { int p[2]; p[0] = a[1]; p[1] = a[2]; OBJ(a[0])->d[0] = d_tofloat(p); }
static void n_flt_init_s(JVM *vm, int *a)
{
    int self = a[0], v[2];
    char *s;
    if (!OBJ(a[1])) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    s = jstr(vm, a[1]);
    if (!parse_double(s, v)) W_NFE(s);
    free(s);
    OBJ(self)->d[0] = d_tofloat(v);
}
static void n_flt_isinf_f(JVM *vm, int *a) { a[0] = ((unsigned)a[0] & 0x7FFFFFFFu) == 0x7F800000u; }
static void n_flt_isinf(JVM *vm, int *a) { a[0] = ((unsigned)OBJ(a[0])->d[0] & 0x7FFFFFFFu) == 0x7F800000u; }
static void n_flt_isnan_obj(JVM *vm, int *a) { int f = OBJ(a[0])->d[0]; a[0] = f_cmp(f, f, 2) == 2; }
static void n_flt_compareto(JVM *vm, int *a) { a[0] = f_cmp(OBJ(a[0])->d[0], OBJ(a[1])->d[0], 1); }
static void n_flt_value(JVM *vm, int *a) { a[0] = OBJ(a[0])->d[0]; }
static void n_flt_bits(JVM *vm, int *a) { }
static void n_flt_tolong(JVM *vm, int *a) { int out[2]; f_tolong(OBJ(a[0])->d[0], out); a[0] = out[0]; a[1] = out[1]; }
static void n_flt_hash(JVM *vm, int *a) { a[0] = OBJ(a[0])->d[0]; }
static void n_flt_hash_f(JVM *vm, int *a) { }

/* ---- Math extras */
static const int K_PI[2] = { 0x400921FB, 0x54442D18 };
static void n_m_todeg(JVM *vm, int *a) { int k[2]; k[0] = 0x404CA5DC; k[1] = 0x1A63C1F8; d_mul(a, k); }
static void n_m_torad(JVM *vm, int *a) { int k[2]; k[0] = 0x3F91DF46; k[1] = 0xA2529D39; d_mul(a, k); }
static void n_m_signum(JVM *vm, int *a)
{
    int z[2], r;
    z[0] = z[1] = 0;
    r = d_cmp(a, z, 2);
    if (r == 2 || r == 0) return;                      /* NaN, +-0 stay */
    a[0] = r > 0 ? 0x3FF00000 : (int)0xBFF00000; a[1] = 0;
}
static void n_m_signum_f(JVM *vm, int *a)
{
    int r = f_cmp(a[0], 0, 2);
    if (r == 2 || r == 0) return;
    a[0] = r > 0 ? 0x3F800000 : (int)0xBF800000;
}
static void n_m_ulp(JVM *vm, int *a)
{
    int e = ((unsigned)a[0] >> 20) & 0x7FF, k = e - 52, hi, lo;
    if (e == 0x7FF) { if (a[1] || (a[0] & 0xFFFFF)) return; a[0] &= 0x7FFFFFFF; return; }
    if (k >= 1) { hi = k << 20; lo = 0; }
    else {
        int p = e > 1 ? e - 1 : 0;
        if (p < 32) { hi = 0; lo = 1 << p; } else { hi = 1 << (p - 32); lo = 0; }
    }
    a[0] = hi; a[1] = lo;
}
static void n_m_floordiv_i(JVM *vm, int *a)
{
    int x = a[0], y = a[1], q;
    if (!y) { vm_throw(vm, "java/lang/ArithmeticException", "/ by zero"); return; }
    if (y == -1) { a[0] = -x; return; }
    q = x / y;
    if ((x % y != 0) && ((x < 0) != (y < 0))) q--;
    a[0] = q;
}
static void n_m_floormod_i(JVM *vm, int *a)
{
    int x = a[0], y = a[1], r;
    if (!y) { vm_throw(vm, "java/lang/ArithmeticException", "/ by zero"); return; }
    if (y == -1) { a[0] = 0; return; }
    r = x % y;
    if (r != 0 && ((r < 0) != (y < 0))) r += y;
    a[0] = r;
}
static void n_m_floordiv_j(JVM *vm, int *a)
{
    int x[2], y[2], q[2], r[2];
    x[0] = a[0]; x[1] = a[1]; y[0] = a[2]; y[1] = a[3];
    q[0] = x[0]; q[1] = x[1]; r[0] = x[0]; r[1] = x[1];
    if (l_div(q, y)) { vm_throw(vm, "java/lang/ArithmeticException", "/ by zero"); return; }
    l_rem(r, y);
    if ((r[0] || r[1]) && ((x[0] < 0) != (y[0] < 0))) { int one[2]; one[0] = 0; one[1] = 1; l_sub(q, one); }
    a[0] = q[0]; a[1] = q[1];
}
static void n_m_floormod_j(JVM *vm, int *a)
{
    int x[2], y[2], r[2];
    x[0] = a[0]; x[1] = a[1]; y[0] = a[2]; y[1] = a[3];
    r[0] = x[0]; r[1] = x[1];
    if (l_rem(r, y)) { vm_throw(vm, "java/lang/ArithmeticException", "/ by zero"); return; }
    if ((r[0] || r[1]) && ((r[0] < 0) != (y[0] < 0))) l_add(r, y);
    a[0] = r[0]; a[1] = r[1];
}
#ifndef J_NOMATH
M1(n_m_sinh, sinh(x)) M1(n_m_cosh, cosh(x)) M1(n_m_tanh, tanh(x)) M1(n_m_expm1, expm1(x)) M1(n_m_log1p, log1p(x))
#else
static void dmk(int *o, unsigned hi) { o[0] = (int)hi; o[1] = 0; }
static void n_m_sinh(JVM *vm, int *a) { int p[2], n[2], h[2]; p[0] = a[0]; p[1] = a[1]; n[0] = a[0]; n[1] = a[1]; d_neg(n); m_exp(p); m_exp(n); d_sub(p, n); dmk(h, 0x3FE00000); d_mul(p, h); a[0] = p[0]; a[1] = p[1]; }
static void n_m_cosh(JVM *vm, int *a) { int p[2], n[2], h[2]; p[0] = a[0]; p[1] = a[1]; n[0] = a[0]; n[1] = a[1]; d_neg(n); m_exp(p); m_exp(n); d_add(p, n); dmk(h, 0x3FE00000); d_mul(p, h); a[0] = p[0]; a[1] = p[1]; }
static void n_m_tanh(JVM *vm, int *a) { int s[2], c[2]; s[0] = c[0] = a[0]; s[1] = c[1] = a[1]; n_m_sinh(vm, s); n_m_cosh(vm, c); d_div(s, c); a[0] = s[0]; a[1] = s[1]; }
static void n_m_expm1(JVM *vm, int *a) { int o[2]; dmk(o, 0x3FF00000); m_exp(a); d_sub(a, o); }
static void n_m_log1p(JVM *vm, int *a) { int o[2]; dmk(o, 0x3FF00000); d_add(a, o); m_log(a); }
#endif

/* ---- Thread: slots [target, name] */
static int thr_counter;
static void thr_setname(JVM *vm, int self, int name)
{
    if (name) { OBJ(self)->d[1] = name; return; }
    {
        char b[24];
        int t[2];
        sprintf(b, "Thread-%d", thr_counter++);
        ret_str(vm, t, b);
        if (t[0]) OBJ(self)->d[1] = t[0];
    }
}
static void n_thr_init3(JVM *vm, int *a) { thr_setname(vm, a[0], 0); }
static void n_thr_init3_r(JVM *vm, int *a) { OBJ(a[0])->d[0] = a[1]; thr_setname(vm, a[0], 0); }
static void n_thr_init3_s(JVM *vm, int *a) { thr_setname(vm, a[0], a[1]); }
static void n_thr_init3_rs(JVM *vm, int *a) { OBJ(a[0])->d[0] = a[1]; thr_setname(vm, a[0], a[2]); }
static void n_thr_getname3(JVM *vm, int *a)
{
    int n = OBJ(a[0])->d[1];
    if (n) { a[0] = n; return; }
    ret_str(vm, a, "main");
}
static void n_thr_setname3(JVM *vm, int *a) { OBJ(a[0])->d[1] = a[1]; }
static void n_thr_id(JVM *vm, int *a) { a[0] = 0; a[1] = 1; }
static void n_thr_prio(JVM *vm, int *a) { a[0] = 5; }
static void n_thr_setprio(JVM *vm, int *a) { }
static void n_thr_noop(JVM *vm, int *a) { }
static void n_thr_tostr(JVM *vm, int *a)
{
    char *s, b[200];
    int n = OBJ(a[0])->d[1];
    s = n ? jstr(vm, n) : strdup("main");
    sprintf(b, "Thread[%.150s,5,main]", s);
    free(s);
    ret_str(vm, a, b);
}

/* ---- Throwable.printStackTrace(PrintWriter) / Runtime.addShutdownHook */
static char *trace_text(JVM *vm, int e, int depth, char *acc)
{
    Obj *o = OBJ(e);
    JMethod *tm;
    int args[2];
    char *t;
    if (!o || depth > 8) return acc;
    tm = vm_find_method(o->cls, "toString", "()Ljava/lang/String;");
    args[0] = e;
    if (tm && vm_call(vm, tm, args, 1) && args[0]) {
        t = jstr(vm, args[0]);
        acc = (char *)realloc(acc, strlen(acc) + strlen(t) + 16);
        if (depth) strcat(acc, "Caused by: ");
        strcat(acc, t); strcat(acc, "\n");
        free(t);
    }
    o = OBJ(e);
    if (o->d[TH_TRACE]) {
        t = jstr(vm, o->d[TH_TRACE]);
        acc = (char *)realloc(acc, strlen(acc) + strlen(t) + 2);
        strcat(acc, t);
        free(t);
    }
    o = OBJ(e);
    if (o->d[TH_CAUSE] && o->d[TH_CAUSE] != e) acc = trace_text(vm, o->d[TH_CAUSE], depth + 1, acc);
    return acc;
}
static void n_th_print_pw(JVM *vm, int *a)
{
    char *txt = (char *)calloc(1, 4);
    int t[2], args[3];
    if (!OBJ(a[1])) { free(txt); vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    txt = trace_text(vm, a[0], 0, txt);
    ret_str(vm, t, txt);
    free(txt);
    if (!t[0]) return;
    args[1] = t[0];
    j_call_virtual(vm, a[1], "print", "(Ljava/lang/String;)V", args, 2);
}
static void n_rt_addhook(JVM *vm, int *a) { }
