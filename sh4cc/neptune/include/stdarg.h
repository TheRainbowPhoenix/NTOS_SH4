#ifndef _STDARG_H
#define _STDARG_H
/* SH4CC cannot define "..." functions: this is for code that walks an argument array
 * (what printf_args and friends receive). */
typedef char *va_list;
#define va_start(ap, last) ((ap) = __va_next)
#define va_arg(ap, type) (*(type *)(((ap) += 4) - 4))
#define va_end(ap) ((void)0)
#endif
