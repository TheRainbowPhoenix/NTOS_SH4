#ifndef _JRT_STDIO_H
#define _JRT_STDIO_H
#include <stdarg.h>
#include <stddef.h>
/* the Neptune header declares the v... forms for SH4CC's "pointer to argument words"; gcc has a real va_list */
#define vprintf _neptune_vprintf
#define vfprintf _neptune_vfprintf
#define vsprintf _neptune_vsprintf
#define vsnprintf _neptune_vsnprintf
#define vsscanf _neptune_vsscanf
#include_next <stdio.h>
#undef vprintf
#undef vfprintf
#undef vsprintf
#undef vsnprintf
#undef vsscanf
int vprintf(const char *f, va_list ap);
int vfprintf(FILE *fp, const char *f, va_list ap);
int vsprintf(char *b, const char *f, va_list ap);
int vsnprintf(char *b, size_t n, const char *f, va_list ap);
#endif
