/* what the gcc-built Neptune programs need besides neptune/libc_*.c: a real 64-bit strtod */
#include <stddef.h>
static double p10(int n)
{
    double r = 1.0, b = 10.0;
    while (n) { if (n & 1) r *= b; b *= b; n >>= 1; }
    return r;
}
double strtod(const char *s, char **end)
{
    const char *p = s;
    int neg = 0, nd = 0, dexp = 0, any = 0, e = 0, eneg = 0;
    unsigned long long m = 0;
    double v;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    if (*p == '-') { neg = 1; p++; } else if (*p == '+') p++;
    for (; *p >= '0' && *p <= '9'; p++) {
        any = 1;
        if (nd < 19) { m = m * 10 + (*p - '0'); if (m) nd++; } else dexp++;
    }
    if (*p == '.') {
        p++;
        for (; *p >= '0' && *p <= '9'; p++) {
            any = 1;
            if (nd < 19) { m = m * 10 + (*p - '0'); if (m) nd++; dexp--; }
        }
    }
    if (!any) { if (end) *end = (char *)s; return 0.0; }
    if (*p == 'e' || *p == 'E') {
        const char *q = p + 1;
        if (*q == '-') { eneg = 1; q++; } else if (*q == '+') q++;
        if (*q >= '0' && *q <= '9') {
            for (; *q >= '0' && *q <= '9'; q++) if (e < 10000) e = e * 10 + (*q - '0');
            p = q;
            dexp += eneg ? -e : e;
        }
    }
    if (end) *end = (char *)p;
    v = (double)m;
    if (m) {
        if (dexp > 0) { if (dexp > 400) v = 1e308 * 10.0; else if (dexp > 22) { v *= p10(dexp - 22); v *= 1e22; } else v *= p10(dexp); }
        else if (dexp < 0) {
            if (dexp < -400) v = 0.0;
            else if (dexp < -22) { v /= 1e22; v /= p10(-dexp - 22); }
            else v /= p10(-dexp);
        }
    }
    return neg ? -v : v;
}
double atof(const char *s) { return strtod(s, 0); }
/* k_exp.c (OpenLibm) refers to these from code the programs never run */
double creal(double _Complex z) { return __real__ z; }
double cimag(double _Complex z) { return __imag__ z; }
