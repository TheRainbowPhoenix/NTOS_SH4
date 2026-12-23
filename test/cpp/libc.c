/* LIBC.C   The little that the C++ tests and rt/cxxrt.c want of a C library */
char pool[200000];
int pool_used;
void *malloc(unsigned n) { char *p = pool + pool_used; pool_used += n + 7 & ~7; return pool_used <= sizeof pool ? p : 0; }
void free(void *p) {}
int strcmp(char *a, char *b) { while (*a && *a == *b) a++, b++; return *a - *b; }
