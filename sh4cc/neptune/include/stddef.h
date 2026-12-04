#ifndef _STDDEF_H
#define _STDDEF_H
#define NULL ((void *)0)
typedef unsigned int size_t;
typedef int ptrdiff_t;
typedef unsigned short wchar_t;
#define offsetof(t, m) ((size_t)&((t *)0)->m)
#endif
