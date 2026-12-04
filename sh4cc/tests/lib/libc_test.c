/* the C library on the simulator and on the PC must print the same */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <math.h>
#ifndef __SH4CC__
/* Borland string extras the host C library lacks */
static char *strupr(char *s) { char *p; for (p = s; *p; p++) if (*p >= 'a' && *p <= 'z') *p -= 32; return s; }
static char *strlwr(char *s) { char *p; for (p = s; *p; p++) if (*p >= 'A' && *p <= 'Z') *p += 32; return s; }
#endif
static int cmp(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }
int main(int argc, char **argv)
{
    char buf[200];
    char word[40];
    int a;
    int b;
    unsigned u;
    float f;
    int i;
    int v[8] = {5, 3, 9, 1, 7, 2, 8, 4};
    char *p;
    printf("hello %s %d %5d|%-5d|%05d %x %X %o %c %%\n", "world", -42, 42, 42, 42, 255, 255, 8, 'z');
    printf("%u %ld %lu %+d % d %#x %#o %.3s|%8.3s|%-8s|\n", 4000000000u, -5L, 7UL, 5, 5, 255, 8, "abcdef", "abcdef", "ab");
    f = 3.14159f;
    printf("%f %.2f %.0f %10.3f|%-10.1f| %e %g\n", f, f, f, f, f, f, f);
    f = 0.065f;
    printf("%f %g %e\n", f, f, f);
    f = 1234567.0f;
    printf("%f %g %e %g\n", f, f, f, 0.0001f);
    f = -0.5f;
    printf("%f %g %.1f %.0f %.0f %.0f\n", f, f, 0.25f, 0.5f, 1.5f, 2.5f);
    f = 1e20f;
    printf("%f %g %e\n", f, f, f);
    f = 1e-10f;
    printf("%f %g %e %g\n", f, f, f, 100000.0f);
    printf("%g %g %g %g\n", 1000000.0f, 123456.0f, 0.5f, 100.0f);
    printf("%5.1f|%-7.2f|%+.1f|%07.2f\n", 2.25f, 2.25f, 2.25f, -2.25f);
    sprintf(buf, "%d-%s-%d", 1, "two", 3);
    puts(buf);
    snprintf(buf, 6, "%s", "truncated");
    puts(buf);
    sscanf("12 abc 3.5 0x1f", "%d %s %f %i", &a, word, &f, &b);
    printf("%d %s %f %d\n", a, word, f, b);
    sscanf("7,8", "%d,%d", &a, &b);
    printf("%d %d\n", a, b);
    i = sscanf("x", "%d", &a);
    printf("%d\n", i);
    sscanf("hello world", "%[a-z] %s", buf, word);
    printf("%s|%s\n", buf, word);
    qsort(v, 8, sizeof(int), cmp);
    for (i = 0; i < 8; i++)
        printf("%d ", v[i]);
    printf("\n");
    p = malloc(100);
    strcpy(p, "heap ok");
    printf("%s %d\n", p, (int)strlen(p));
    free(p);
    p = strdup("Hello, World");
    printf("%s ", strupr(p));
    printf("%s ", strlwr(p));
    printf("%s %d\n", strstr(p, "world"), strcmp("a", "b") < 0);
    printf("%d %d %d\n", atoi("123abc"), (int)strtol("-0x10", 0, 0), (int)atof("2.5e2"));
    printf("%d %d %d\n", !!isalpha('a'), !!isdigit('a'), toupper('q'));
    printf("%.4f %.4f %.4f %.4f\n", sqrt(2.0), sin(1.0), cos(1.0), atan(1.0));
    printf("%.3f %.3f %.3f %.3f\n", exp(1.0), log(10.0), pow(2.0, 10.0), floor(-2.5));
    printf("%.2f %.2f %.2f\n", fmod(10.0, 3.0), ceil(2.1), fabs(-3.5));
    return 0;
}
