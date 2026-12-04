#ifndef _MATH_H
#define _MATH_H
#define M_PI 3.14159265358979
#define M_PI_2 1.57079632679490
#define M_E 2.71828182845905
#define HUGE_VAL 3.4028234e38
double sin(double x); double cos(double x); double tan(double x);
double asin(double x); double acos(double x); double atan(double x); double atan2(double y, double x);
double sinh(double x); double cosh(double x); double tanh(double x);
double exp(double x); double log(double x); double log10(double x); double pow(double x, double y); double pow10(int p);
double sqrt(double x); double fabs(double x); double floor(double x); double ceil(double x);
double fmod(double x, double y); double ldexp(double x, int n); double frexp(double x, int *e);
double modf(double x, double *ip); double hypot(double x, double y); double poly(double x, int n, double c[]);
double sqr(double x);
struct exception { int type; char *name; double arg1, arg2, retval; };
#define DOMAIN 1
#define SING 2
#define OVERFLOW 3
#define UNDERFLOW 4
#define TLOSS 5
#define PLOSS 6
int matherr(struct exception *e);
#endif
