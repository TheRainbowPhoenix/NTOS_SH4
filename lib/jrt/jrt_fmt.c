/* printf and friends for gcc-built programs: the portable formatter in neptune/libc_fmt.c reads its arguments as an
 * array of 32-bit words, so the "..." and va_list forms gather the words and call it. */
#include <stdarg.h>
#include <stddef.h>
typedef struct _FILE FILE;
int printf_args(const int *a);
int fprintf_args(const int *a);
int sprintf_args(const int *a);
int snprintf_args(const int *a);
int _neptune_vprintf(const char *f, const int *w);
int _neptune_vfprintf(FILE *fp, const char *f, const int *w);
int _neptune_vsprintf(char *b, const char *f, const int *w);
int _neptune_vsnprintf(char *b, size_t n, const char *f, const int *w);
#define NW 14
#define GATHER(ap, w, first)                                  \
    do { int i_; for (i_ = first; i_ < NW; i_++) w[i_] = va_arg(ap, int); } while (0)
int printf(const char *f, ...)
{
    va_list ap; int w[NW + 1]; w[0] = (int)f;
    va_start(ap, f); GATHER(ap, w, 1); va_end(ap);
    return printf_args(w);
}
int fprintf(FILE *fp, const char *f, ...)
{
    va_list ap; int w[NW + 2]; w[0] = (int)fp; w[1] = (int)f;
    va_start(ap, f); GATHER(ap, w, 2); va_end(ap);
    return fprintf_args(w);
}
int sprintf(char *b, const char *f, ...)
{
    va_list ap; int w[NW + 2]; w[0] = (int)b; w[1] = (int)f;
    va_start(ap, f); GATHER(ap, w, 2); va_end(ap);
    return sprintf_args(w);
}
int snprintf(char *b, size_t n, const char *f, ...)
{
    va_list ap; int w[NW + 3]; w[0] = (int)b; w[1] = (int)n; w[2] = (int)f;
    va_start(ap, f); GATHER(ap, w, 3); va_end(ap);
    return snprintf_args(w);
}
int vprintf(const char *f, va_list ap)
{ int w[NW]; GATHER(ap, w, 0); return _neptune_vprintf(f, w); }
int vfprintf(FILE *fp, const char *f, va_list ap)
{ int w[NW]; GATHER(ap, w, 0); return _neptune_vfprintf(fp, f, w); }
int vsprintf(char *b, const char *f, va_list ap)
{ int w[NW]; GATHER(ap, w, 0); return _neptune_vsprintf(b, f, w); }
int vsnprintf(char *b, size_t n, const char *f, va_list ap)
{ int w[NW]; GATHER(ap, w, 0); return _neptune_vsnprintf(b, n, f, w); }
