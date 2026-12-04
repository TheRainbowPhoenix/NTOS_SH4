/* Runtime for sh4cpp's iostream lowering (cout/cin on stdout/stdin). */
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include "iostream.h"

int __cout_str(const char *s) { fputs(s ? s : "(null)", stdout); return 0; }
int __cout_chr(int c) { putchar(c); return 0; }
int __cout_int(int v) { printf("%d", v); return 0; }
int __cout_uns(unsigned v) { printf("%u", v); return 0; }
int __cout_lng(long v) { printf("%ld", v); return 0; }
int __cout_ulng(unsigned long v) { printf("%lu", v); return 0; }
int __cout_dbl(double v) { printf("%g", v); return 0; }
int __cout_ptr(const void *p) { printf("%p", p); return 0; }
int __cout_flush(void) { fflush(stdout); return 0; }

static int word(char *buf, int max)
{
    int c, n = 0;
    do
        c = getchar();
    while (c != -1 && isspace(c));
    while (c != -1 && !isspace(c)) {
        if (n < max - 1)
            buf[n++] = (char)c;
        c = getchar();
    }
    buf[n] = 0;
    return n;
}
int __cin_str(char *s) { return word(s, 256) ? 0 : -1; }
int __cin_int(int *v) { char b[40]; if (!word(b, 40)) return -1; sscanf(b, "%d", v); return 0; }
int __cin_uns(unsigned *v) { char b[40]; if (!word(b, 40)) return -1; sscanf(b, "%u", v); return 0; }
int __cin_lng(long *v) { char b[40]; if (!word(b, 40)) return -1; sscanf(b, "%ld", v); return 0; }
int __cin_dbl(double *v) { char b[40]; if (!word(b, 40)) return -1; sscanf(b, "%lf", v); return 0; }
int __cin_chr(char *c)
{
    int ch;
    do
        ch = getchar();
    while (ch != -1 && isspace(ch));
    if (ch == -1)
        return -1;
    *c = (char)ch;
    return 0;
}
