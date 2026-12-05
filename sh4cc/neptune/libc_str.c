/* string.h, ctype.h and most of stdlib.h */
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include "sys.h"

int errno;

/* ---- ctype ---- */
int isupper(int c) { return c >= 'A' && c <= 'Z'; }
int islower(int c) { return c >= 'a' && c <= 'z'; }
int isdigit(int c) { return c >= '0' && c <= '9'; }
int isalpha(int c) { return isupper(c) || islower(c); }
int isalnum(int c) { return isalpha(c) || isdigit(c); }
int isspace(int c) { return c == ' ' || (c >= 9 && c <= 13); }
int isprint(int c) { return c >= 32 && c < 127; }
int isgraph(int c) { return c > 32 && c < 127; }
int iscntrl(int c) { return (c >= 0 && c < 32) || c == 127; }
int ispunct(int c) { return isgraph(c) && !isalnum(c); }
int isxdigit(int c) { return isdigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
int isascii(int c) { return c >= 0 && c < 128; }
int toascii(int c) { return c & 127; }
int toupper(int c) { return islower(c) ? c - 32 : c; }
int tolower(int c) { return isupper(c) ? c + 32 : c; }

/* ---- memory and strings ---- */
size_t strlen(const char *s)
{
    const char *p = s;
    while (*p)
        p++;
    return p - s;
}
void *memcpy(void *d, const void *s, size_t n)
{
    char *a = d;
    const char *b = s;
    while (n--)
        *a++ = *b++;
    return d;
}
void *memmove(void *d, const void *s, size_t n)
{
    char *a = d;
    const char *b = s;
    if (a < b || a >= b + n) {
        while (n--)
            *a++ = *b++;
    } else {
        a += n;
        b += n;
        while (n--)
            *--a = *--b;
    }
    return d;
}
void *memset(void *d, int c, size_t n)
{
    char *a = d;
    while (n--)
        *a++ = c;
    return d;
}
int memcmp(const void *x, const void *y, size_t n)
{
    const unsigned char *a = x;
    const unsigned char *b = y;
    for (; n; n--, a++, b++)
        if (*a != *b)
            return *a - *b;
    return 0;
}
int memicmp(const void *x, const void *y, size_t n)
{
    const unsigned char *a = x;
    const unsigned char *b = y;
    for (; n; n--, a++, b++)
        if (tolower(*a) != tolower(*b))
            return tolower(*a) - tolower(*b);
    return 0;
}
void *memchr(const void *s, int c, size_t n)
{
    const unsigned char *p = s;
    for (; n; n--, p++)
        if (*p == (unsigned char)c)
            return (void *)p;
    return 0;
}
void movmem(const void *s, void *d, unsigned n) { memmove(d, s, n); }
void setmem(void *d, unsigned n, int c) { memset(d, c, n); }
char *strcpy(char *d, const char *s)
{
    char *r = d;
    while ((*d++ = *s++))
        ;
    return r;
}
char *strncpy(char *d, const char *s, size_t n)
{
    char *r = d;
    for (; n && *s; n--)
        *d++ = *s++;
    for (; n; n--)
        *d++ = 0;
    return r;
}
char *strcat(char *d, const char *s)
{
    strcpy(d + strlen(d), s);
    return d;
}
char *strncat(char *d, const char *s, size_t n)
{
    char *p = d + strlen(d);
    for (; n && *s; n--)
        *p++ = *s++;
    *p = 0;
    return d;
}
int strcmp(const char *a, const char *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return (unsigned char)*a - (unsigned char)*b;
}
int strncmp(const char *a, const char *b, size_t n)
{
    for (; n; n--, a++, b++) {
        if (*a != *b)
            return (unsigned char)*a - (unsigned char)*b;
        if (!*a)
            return 0;
    }
    return 0;
}
int stricmp(const char *a, const char *b)
{
    while (*a && tolower(*a) == tolower(*b)) {
        a++;
        b++;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}
int strcmpi(const char *a, const char *b) { return stricmp(a, b); }
int strnicmp(const char *a, const char *b, size_t n)
{
    for (; n; n--, a++, b++) {
        if (tolower(*a) != tolower(*b))
            return tolower((unsigned char)*a) - tolower((unsigned char)*b);
        if (!*a)
            return 0;
    }
    return 0;
}
char *strchr(const char *s, int c)
{
    for (;; s++) {
        if (*s == (char)c)
            return (char *)s;
        if (!*s)
            return 0;
    }
}
char *strrchr(const char *s, int c)
{
    const char *r = 0;
    for (;; s++) {
        if (*s == (char)c)
            r = s;
        if (!*s)
            return (char *)r;
    }
}
char *strstr(const char *s, const char *t)
{
    size_t n = strlen(t);
    if (!n)
        return (char *)s;
    for (; *s; s++)
        if (*s == *t && !strncmp(s, t, n))
            return (char *)s;
    return 0;
}
size_t strspn(const char *s, const char *set)
{
    size_t n = 0;
    while (s[n] && strchr(set, s[n]))
        n++;
    return n;
}
size_t strcspn(const char *s, const char *set)
{
    size_t n = 0;
    while (s[n] && !strchr(set, s[n]))
        n++;
    return n;
}
char *strpbrk(const char *s, const char *set)
{
    s += strcspn(s, set);
    return *s ? (char *)s : 0;
}
static char *token_next;
char *strtok(char *s, const char *delim)
{
    char *start;
    if (!s)
        s = token_next;
    if (!s)
        return 0;
    s += strspn(s, delim);
    if (!*s) {
        token_next = 0;
        return 0;
    }
    start = s;
    s += strcspn(s, delim);
    if (*s)
        *s++ = 0;
    token_next = s;
    return start;
}
char *strdup(const char *s)
{
    char *p = malloc(strlen(s) + 1);
    if (p)
        strcpy(p, s);
    return p;
}
char *strupr(char *s)
{
    char *p;
    for (p = s; *p; p++)
        *p = toupper(*p);
    return s;
}
char *strlwr(char *s)
{
    char *p;
    for (p = s; *p; p++)
        *p = tolower(*p);
    return s;
}
char *strrev(char *s)
{
    int i = 0;
    int j = strlen(s) - 1;
    char c;
    for (; i < j; i++, j--) {
        c = s[i];
        s[i] = s[j];
        s[j] = c;
    }
    return s;
}
char *strset(char *s, int c)
{
    char *p;
    for (p = s; *p; p++)
        *p = c;
    return s;
}
char *strerror(int e)
{
    if (e == ENOENT)
        return "No such file or directory";
    if (e == EACCES)
        return "Permission denied";
    if (e == ENOMEM)
        return "Not enough memory";
    if (e == EEXIST)
        return "File exists";
    if (e == EINVAL)
        return "Invalid argument";
    if (e == EDOM)
        return "Math argument";
    if (e == ERANGE)
        return "Result too large";
    if (e == EBADF)
        return "Bad file number";
    return "Error";
}

/* ---- numbers from text ---- */
unsigned long strtoul(const char *s, char **end, int base)
{
    unsigned long v = 0;
    int digit;
    int negative = 0;
    while (isspace(*s))
        s++;
    if (*s == '-' || *s == '+')
        negative = *s++ == '-';
    if ((base == 0 || base == 16) && s[0] == '0' && (s[1] == 'x' || s[1] == 'X') && isxdigit(s[2])) {
        s += 2;
        base = 16;
    } else if (base == 0)
        base = s[0] == '0' ? 8 : 10;
    for (;; s++) {
        digit = isdigit(*s) ? *s - '0' : isalpha(*s) ? tolower(*s) - 'a' + 10 : 99;
        if (digit >= base)
            break;
        v = v * base + digit;
    }
    if (end)
        *end = (char *)s;
    return negative ? 0 - v : v;
}
long strtol(const char *s, char **end, int base) { return (long)strtoul(s, end, base); }
int atoi(const char *s) { return (int)strtol(s, 0, 10); }
long atol(const char *s) { return strtol(s, 0, 10); }
#ifndef __GNUC__   /* gcc builds use the 64-bit strtod in lib/jrt/jrt_misc.c */
double strtod(const char *s, char **end)
{
    unsigned mantissa = 0;
    int digits = 0;
    int exponent = 0;
    int negative = 0;
    int seen = 0;
    int value;
    int e;
    unsigned scale;
    unsigned ten = 0x41200000u;
    unsigned divisor;
    while (isspace(*s))
        s++;
    if (*s == '-' || *s == '+')
        negative = *s++ == '-';
    while (isdigit(*s)) {
        seen = 1;
        if (digits < 9) {
            mantissa = mantissa * 10 + (*s - '0');
            if (mantissa)
                digits++;
        } else
            exponent++;
        s++;
    }
    if (*s == '.') {
        s++;
        while (isdigit(*s)) {
            seen = 1;
            if (digits < 9) {
                mantissa = mantissa * 10 + (*s - '0');
                if (mantissa)
                    digits++;
                exponent--;
            }
            s++;
        }
    }
    if (seen && (*s == 'e' || *s == 'E') && (isdigit(s[1]) || ((s[1] == '-' || s[1] == '+') && isdigit(s[2])))) {
        s++;
        e = *s == '-';
        if (*s == '-' || *s == '+')
            s++;
        value = 0;
        while (isdigit(*s))
            value = value * 10 + *s++ - '0';
        exponent += e ? -value : value;
    }
    if (end)
        *end = (char *)(seen ? s : (char *)0);
    scale = __utof(mantissa);
    if (exponent > 38)
        exponent = 38;
    while (exponent > 0) {
        scale = __fmul(scale, ten);
        exponent--;
    }
    if (exponent < 0) {
        divisor = 0x3F800000u;
        for (value = 0; value < -exponent && value < 45; value++)
            divisor = __fmul(divisor, ten);
        scale = __fdiv(scale, divisor);
    }
    scale |= negative ? 0x80000000u : 0;
    return *(float *)&scale;
}
double atof(const char *s) { return strtod(s, 0); }
#endif
int abs(int v) { return v < 0 ? -v : v; }
long labs(long v) { return v < 0 ? -v : v; }
static char *digits_text(unsigned long v, char *s, int radix, int negative)
{
    char t[34];
    int n = 0;
    int i = 0;
    do {
        t[n++] = "0123456789abcdefghijklmnopqrstuvwxyz"[v % radix];
        v /= radix;
    } while (v);
    if (negative)
        s[i++] = '-';
    while (n)
        s[i++] = t[--n];
    s[i] = 0;
    return s;
}
char *itoa(int v, char *s, int radix) { return digits_text(v < 0 && radix == 10 ? 0 - (unsigned)v : (unsigned)v, s, radix, v < 0 && radix == 10); }
char *ltoa(long v, char *s, int radix) { return itoa(v, s, radix); }
char *ultoa(unsigned long v, char *s, int radix) { return digits_text(v, s, radix, 0); }

/* ---- random numbers ---- */
static unsigned seed = 1;
int rand(void)
{
    seed = seed * 1103515245u + 12345u;
    return (seed >> 16) & 32767;
}
void srand(unsigned s) { seed = s; }
int random(int n) { return n ? rand() % n : 0; }
void randomize(void) { seed = sys_ms() * 2654435761u + sys_seconds(); }

/* ---- sorting ---- */
static void swap_items(char *a, char *b, size_t size)
{
    char t;
    for (; size; size--) {
        t = *a;
        *a++ = *b;
        *b++ = t;
    }
}
void qsort(void *base, size_t n, size_t size, int (*cmp)(const void *, const void *))
{
    char *b = base;
    size_t i;
    size_t last;
    if (n < 2)
        return;
    swap_items(b, b + (n / 2) * size, size);
    last = 0;
    for (i = 1; i < n; i++)
        if (cmp(b + i * size, b) < 0)
            swap_items(b + ++last * size, b + i * size, size);
    swap_items(b, b + last * size, size);
    qsort(b, last, size, cmp);
    qsort(b + (last + 1) * size, n - last - 1, size, cmp);
}
void *bsearch(const void *key, const void *base, size_t n, size_t size, int (*cmp)(const void *, const void *))
{
    const char *b = base;
    size_t lo = 0;
    size_t hi = n;
    size_t mid;
    int c;
    while (lo < hi) {
        mid = (lo + hi) / 2;
        c = cmp(key, b + mid * size);
        if (!c)
            return (void *)(b + mid * size);
        if (c < 0)
            hi = mid;
        else
            lo = mid + 1;
    }
    return 0;
}

/* ---- the heap: first fit over blocks with a size header, grown in 64 KB steps ---- */
struct block {
    int size;           /* payload bytes; the low bit is 1 while the block is in use */
    struct block *next; /* free blocks only; next in address order not assumed */
};
static struct block *free_list;
static int heap_total;
static void add_free(char *at, int bytes)
{
    struct block *b = (struct block *)at;
    b->size = bytes - 8;
    b->next = free_list;
    free_list = b;
}
void *malloc(size_t n)
{
    struct block *b;
    struct block **link;
    struct block *rest;
    char *region;
    int need = (n + 7) & ~7;
    int grow;
    if (!need)
        need = 8;
    for (;;) {
        for (link = &free_list; (b = *link); link = &b->next)
            if (b->size >= need) {
                if (b->size >= need + 16) {
                    rest = (struct block *)((char *)b + 8 + need);
                    rest->size = b->size - need - 8;
                    rest->next = b->next;
                    *link = rest;
                    b->size = need;
                } else
                    *link = b->next;
                b->size |= 1;
                return (char *)b + 8;
            }
        grow = need + 8 > 65536 ? (need + 8 + 4095) & ~4095 : 65536;
        region = sys_alloc(grow);
        if (!region) {
            errno = ENOMEM;
            return 0;
        }
        heap_total += grow;
        add_free(region, grow);
    }
}
void free(void *p)
{
    struct block *b;
    if (!p)
        return;
    b = (struct block *)((char *)p - 8);
    b->size &= ~1;
    b->next = free_list;
    free_list = b;
}
void *calloc(size_t n, size_t size)
{
    void *p = malloc(n * size);
    if (p)
        memset(p, 0, n * size);
    return p;
}
void *realloc(void *p, size_t n)
{
    struct block *b;
    void *q;
    int old;
    if (!p)
        return malloc(n);
    b = (struct block *)((char *)p - 8);
    old = b->size & ~1;
    if (n <= old)
        return p;
    q = malloc(n);
    if (q) {
        memcpy(q, p, old);
        free(p);
    }
    return q;
}
unsigned long coreleft(void)
{
    struct block *b;
    unsigned long total = 0;
    for (b = free_list; b; b = b->next)
        total += b->size;
    /* the heap grows on demand in 64 KB steps: what is not mapped yet counts as free, as DOS programs expect
     * (TCALC divides coreleft() among its cells and refused to start when the free list happened to be empty) */
    if (heap_total < 524288)
        total += 524288 - heap_total;
    return total;
}

/* ---- process ---- */
static void (*exit_functions[16])(void);
static int exit_count;
int atexit(void (*f)(void))
{
    if (exit_count >= 16)
        return -1;
    exit_functions[exit_count++] = f;
    return 0;
}
void _flush_all(void);
void exit(int status)
{
    while (exit_count)
        exit_functions[--exit_count]();
    _flush_all();
    sys_exit(status);
}
void abort(void)
{
    _flush_all();
    sys_exit(3);
}
char *getenv(const char *name) { return 0; }
