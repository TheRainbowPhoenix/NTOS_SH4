#ifndef _JRT_MATH_H
#define _JRT_MATH_H
#define HUGE_VAL (__builtin_huge_val())
#define INFINITY (__builtin_inff())
#define NAN (__builtin_nanf(""))
#define M_PI 3.14159265358979323846
#define M_E 2.7182818284590452354
#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
double sin(double), cos(double), tan(double), asin(double), acos(double), atan(double), atan2(double, double);
double sinh(double), cosh(double), tanh(double), exp(double), log(double), log10(double), pow(double, double);
double sqrt(double), cbrt(double), hypot(double, double), ceil(double), floor(double), fmod(double, double);
double rint(double), round(double), trunc(double), fabs(double), expm1(double), log1p(double), copysign(double, double);
double scalbn(double, int), frexp(double, int *), modf(double, double *), nextafter(double, double), exp2(double), log2(double);
double asinh(double), acosh(double), atanh(double), remainder(double, double);
int ilogb(double);
double logb(double);
#endif
