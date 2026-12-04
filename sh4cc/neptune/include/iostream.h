/* iostream.h - minimal Borland-style stream support for sh4cpp.
 * sh4cpp lowers `cout << a << b` and `cin >> x` to calls of these functions. */
#ifndef _IOSTREAM_H
#define _IOSTREAM_H
#include <stdio.h>
int __cout_str(const char *s);
int __cout_chr(int c);
int __cout_int(int v);
int __cout_uns(unsigned v);
int __cout_lng(long v);
int __cout_ulng(unsigned long v);
int __cout_dbl(double v);
int __cout_ptr(const void *p);
int __cout_flush(void);
int __cin_int(int *v);
int __cin_uns(unsigned *v);
int __cin_lng(long *v);
int __cin_dbl(double *v);
int __cin_chr(char *c);
int __cin_str(char *s);
#endif
