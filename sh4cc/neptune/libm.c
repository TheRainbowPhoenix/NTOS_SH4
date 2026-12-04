/* math.h in single precision (float and double are the same 32-bit type in SH4CC) */
#include <math.h>
#include <errno.h>

#define PI 3.14159265f
#define HALF_PI 1.57079633f
#define LN2 0.69314718f

double fabs(double x)
{
    unsigned u = *(unsigned *)&x;
    u &= 0x7FFFFFFFu;
    return *(float *)&u;
}
double floor(double x)
{
    float f = x;
    int i;
    if (fabs(f) >= 8388608.0f)
        return f;
    i = (int)f;
    if ((float)i > f)
        i--;
    return (float)i;
}
double ceil(double x)
{
    float f = floor(x);
    return f < x ? f + 1 : f;
}
double fmod(double x, double y)
{
    float q;
    if (y == 0)
        return 0;
    q = x / y;
    q = q < 0 ? ceil(q) : floor(q);
    return x - q * y;
}
double sqrt(double x)
{
    float g;
    float f = x;
    int i;
    unsigned u;
    if (f <= 0) {
        errno = f < 0 ? EDOM : 0;
        return 0;
    }
    u = *(unsigned *)&f;
    u = (u >> 1) + 0x1FC00000u;
    g = *(float *)&u;
    for (i = 0; i < 5; i++)
        g = 0.5f * (g + f / g);
    return g;
}
double sqr(double x) { return x * x; }
double ldexp(double x, int n)
{
    float f = x;
    unsigned u = *(unsigned *)&f;
    int e = (u >> 23) & 255;
    if (!e || e == 255)
        return f;
    e += n;
    if (e <= 0)
        return 0;
    if (e >= 255)
        u = (u & 0x80000000u) | 0x7F800000u;
    else
        u = (u & 0x807FFFFFu) | ((unsigned)e << 23);
    return *(float *)&u;
}
double frexp(double x, int *e)
{
    float f = x;
    unsigned u = *(unsigned *)&f;
    int ex = (u >> 23) & 255;
    if (!ex) {
        *e = 0;
        return 0;
    }
    *e = ex - 126;
    u = (u & 0x807FFFFFu) | (126u << 23);
    return *(float *)&u;
}
double modf(double x, double *ip)
{
    float f = x;
    float i = f < 0 ? ceil(f) : floor(f);
    *ip = i;
    return f - i;
}
/* sin on [-pi/4, pi/4] and cos likewise, by their Taylor series */
static float sin_small(float x)
{
    float x2 = x * x;
    return x * (1 - x2 * (1.0f / 6 - x2 * (1.0f / 120 - x2 * (1.0f / 5040 - x2 * (1.0f / 362880)))));
}
static float cos_small(float x)
{
    float x2 = x * x;
    return 1 - x2 * (0.5f - x2 * (1.0f / 24 - x2 * (1.0f / 720 - x2 * (1.0f / 40320))));
}
static float trig(float x, int cosine)
{
    int q;
    float r;
    float s;
    q = (int)(x / HALF_PI + (x < 0 ? -0.5f : 0.5f));
    r = x - q * 1.57079637f + q * 4.3711388e-8f;
    r = r - 0;
    q = (q + (cosine ? 1 : 0)) & 3;
    s = (q & 1) ? cos_small(r) : sin_small(r);
    if (cosine && (q & 1) == 0)
        ;
    if (q & 2)
        s = -s;
    return s;
}
double sin(double x) { return trig(x, 0); }
double cos(double x) { return trig(x, 1); }
double tan(double x)
{
    float c = cos(x);
    return c == 0 ? HUGE_VAL : sin(x) / c;
}
double atan(double x)
{
    float f = x;
    float t;
    float r;
    float z;
    int inverted = 0;
    int negative = f < 0;
    if (negative)
        f = -f;
    if (f > 1) {
        f = 1 / f;
        inverted = 1;
    }
    /* reduce to [0, tan(pi/12)] */
    if (f > 0.26794919f) {
        t = (f - 0.57735027f) / (1 + f * 0.57735027f);
        z = t * t;
        r = t * (1 - z * (0.33333333f - z * (0.2f - z * (0.14285714f - z * 0.11111111f)))) + 0.52359878f;
    } else {
        z = f * f;
        r = f * (1 - z * (0.33333333f - z * (0.2f - z * (0.14285714f - z * 0.11111111f))));
    }
    if (inverted)
        r = HALF_PI - r;
    return negative ? -r : r;
}
double atan2(double y, double x)
{
    float a;
    if (x == 0) {
        if (y == 0)
            return 0;
        return y > 0 ? HALF_PI : -HALF_PI;
    }
    a = atan(y / x);
    if (x < 0)
        a += y >= 0 ? PI : -PI;
    return a;
}
double asin(double x)
{
    float f = x;
    if (f >= 1)
        return HALF_PI;
    if (f <= -1)
        return -HALF_PI;
    return atan(f / sqrt(1 - f * f));
}
double acos(double x) { return HALF_PI - asin(x); }
double exp(double x)
{
    float f = x;
    int n;
    float r;
    float p;
    if (f > 88.7f)
        return HUGE_VAL;
    if (f < -87.3f)
        return 0;
    n = (int)(f / LN2 + (f < 0 ? -0.5f : 0.5f));
    r = f - n * 0.693145751953125f - n * 1.42860677e-6f;
    p = 1 + r * (1 + r * (0.5f + r * (1.0f / 6 + r * (1.0f / 24 + r * (1.0f / 120 + r * (1.0f / 720))))));
    return ldexp(p, n);
}
double log(double x)
{
    float f = x;
    int e;
    float m;
    float s;
    float s2;
    if (f <= 0) {
        errno = EDOM;
        return -HUGE_VAL;
    }
    m = frexp(f, &e);
    if (m < 0.70710678f) {
        m *= 2;
        e--;
    }
    s = (m - 1) / (m + 1);
    s2 = s * s;
    return 2 * s * (1 + s2 * (0.33333333f + s2 * (0.2f + s2 * (0.14285714f + s2 * 0.11111111f)))) + e * LN2;
}
double log10(double x) { return log(x) * 0.43429448f; }
double pow(double x, double y)
{
    float b = x;
    float e = y;
    int n = (int)e;
    float r = 1;
    int negative;
    if (e == 0)
        return 1;
    if (b == 0)
        return 0;
    if ((float)n == e && n > -64 && n < 64) {
        negative = n < 0;
        if (negative)
            n = -n;
        while (n) {
            if (n & 1)
                r *= b;
            b *= b;
            n >>= 1;
        }
        return negative ? 1 / r : r;
    }
    if (b < 0) {
        errno = EDOM;
        return 0;
    }
    return exp(e * log(b));
}
double sinh(double x) { float f = x; return (exp(f) - exp(-f)) * 0.5f; }
double cosh(double x) { float f = x; return (exp(f) + exp(-f)) * 0.5f; }
double tanh(double x)
{
    float f = x;
    float a;
    float b;
    if (f > 9)
        return 1;
    if (f < -9)
        return -1;
    a = exp(f);
    b = exp(-f);
    return (a - b) / (a + b);
}
double hypot(double x, double y) { return sqrt(x * x + y * y); }
double poly(double x, int n, double c[])
{
    float r = c[n];
    int i;
    for (i = n - 1; i >= 0; i--)
        r = r * x + c[i];
    return r;
}

double pow10(int p)
{
    double r = 1.0, b = 10.0;
    int neg = p < 0;
    if (neg) p = -p;
    while (p) {
        if (p & 1) r = r * b;
        b = b * b;
        p >>= 1;
    }
    return neg ? 1.0 / r : r;
}
