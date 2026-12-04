/* unions, definitions with "...", constant ! in initializers, nested anonymous aggregates */
int write(int f, char *b, int n);
#ifdef __SH4CC__
typedef char *va_list;
#define va_start(ap, last) ((ap) = __va_next)
#define va_arg(ap, type) (*(type *)(((ap) += 4) - 4))
#define va_end(ap) ((void)0)
#else
#include <stdarg.h>
#endif
void putn(int v)
{
    char b[14];
    int i = 12;
    unsigned u = v;
    if (v < 0) {
        write(1, "-", 1);
        u = -v;
    }
    b[i] = '\n';
    do {
        b[--i] = '0' + u % 10;
        u /= 10;
    } while (u);
    write(1, b + i, 13 - i);
}
union Word {
    int i;
    char c[4];
};
struct Cell {
    char attrib;
    union {
        char text[10];
        int value;
        struct {
            int first;
            char second[6];
        } f;
    } v;
};
#define NO !(1)
int sum(int n, ...)
{
    va_list ap;
    int i, t = 0;
    va_start(ap, n);
    for (i = 0; i < n; i++)
        t += va_arg(ap, int);
    va_end(ap);
    return t;
}
int weighted(int w, int n, int a, int b, ...)
{
    va_list ap;
    int t = a * w + b * w, i;
    va_start(ap, b);
    for (i = 2; i < n; i++)
        t += va_arg(ap, int) * w;
    va_end(ap);
    return t;
}
int counter(void)
{
    static int calls = NO;
    return ++calls;
}
int main(void)
{
    union Word w;
    struct Cell c;
    w.i = 0;
    w.c[0] = 1;
    putn(sizeof(union Word));
    putn(sizeof(struct Cell) >= 18);
    c.v.value = 77;
    putn(c.v.value);
    c.v.f.first = 5;
    c.v.f.second[0] = 'x';
    putn(c.v.f.first + (c.v.f.second[0] == 'x'));
    putn(sum(0));
    putn(sum(3, 10, 20, 30));
    putn(sum(7, 1, 2, 3, 4, 5, 6, 7));
    putn(weighted(2, 6, 1, 2, 3, 4, 5, 6));
    putn(counter() + counter());
    return 0;
}
