int write(int f, char *b, int n);
#include "features.h"
#include "features.h"
static void putn(int v)
{
    char b[12];
    int i = 11;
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
    write(1, b + i, 12 - i);
}
static void puts_(const char *s)
{
    int n = 0;
    while (s[n])
        n++;
    write(1, (char *)s, n);
    write(1, "\n", 1);
}
static int twice(int x)
{
    return x * 2;
}
static int negate(int x)
{
    return -x;
}
static inline int square(int x)
{
    return x * x;
}
static const struct entry table[] = {
    {"twice", 0xF800, twice}, {"neg", 0x8B97u, negate}, {"sq", 7, square}};
static const char text[] = "ab\0cd\0"
                           "ef\012\x41";
static const unsigned int offsets[] = {0, 3, 6};
static const struct {
    char ch;
    const int *p;
    int n;
} buckets[] = {{'D', (const int *)offsets, 3}};
static const char *names[4] = {"n0", "n1"};
static int *first_offset = 0;
static int counter;
static int values[5] = {1, 2, 3};
static int *middle = &values[0];
struct pair gp = {.value = 42, .tag = 'z', .extra = {1, -2}};
int (*global_fn)(int) = negate;
/* dense switches become jump tables */
int dense(int x)
{
    switch (x) {
        case 0:
            return 100;
        case 1:
            return 101;
        case 2:
            return 102;
        case 3:
            return 103;
        case 5:
            return 105;
        case 6:
            x = 7;
        case 7:
            return x + 200;
        case 9:
            return 9;
        default:
            return -1;
    }
}
int offset_switch(int x)
{
    int r = 0;
    switch (x) {
        case -3:
            r = 1;
            break;
        case -2:
            r = 2;
            break;
        case -1:
            r = 3;
            break;
        case 0:
            r = 4;
            break;
        case 1:
            r = 5;
            break;
        case 2:
            r = 6;
            break;
    }
    return r;
}
int high_switch(int x)
{
    switch (x) {
        case 1000:
            return 1;
        case 1001:
            return 2;
        case 1002:
            return 3;
        case 1003:
            return 4;
        case 1004:
            return 5;
        case 1006:
            return 6;
    }
    return 0;
}
int sparse(unsigned w)
{
    switch (w & 0xFF00) {
        case 0xC900:
            return 1;
        case 0xCB00:
            return 2;
        case 0x8800:
            return 3;
        default:
            return 4;
    }
}
static int next_id(void)
{
    static int id = 10;
    static char seen[8];
    seen[id & 7]++;
    return id++ + seen[2];
}
static int apply(int (*f)(int), int x)
{
    return f(x);
}
static int six(int a, int b, int c, int d, int e, int f)
{
    return a + 10 * b + 100 * c + 1000 * d + 10000 * e + 100000 * f;
}
int main(void)
{
    int i;
    int sum = 0;
    struct pair a;
    struct pair b;
    int local[6] = {9, 8, 7};
    char word[] = "word";
    const char *two[2] = {"x", "y"};
    int (*fp)(int);
    int (*many)(int, int, int, int, int, int) = six;
    for (i = 0; i < (int)(sizeof(table) / sizeof(table[0])); i++) {
        puts_(table[i].name);
        putn(table[i].code);
        putn(table[i].run(i + 5));
    }
    for (i = 0; i < 3; i++)
        puts_(text + offsets[i]);
    putn(sizeof(text));
    putn(text[9]);
    putn(buckets[0].ch + buckets[0].p[2] + buckets[0].n);
    puts_(names[1]);
    putn(names[3] == NULL);
    for (i = -2; i < 12; i++)
        putn(dense(i));
    for (i = -5; i < 5; i++)
        putn(offset_switch(i));
    for (i = 998; i < 1009; i++)
        putn(high_switch(i));
    putn(sparse(0xC912) * 1000 + sparse(0xCB00) * 100 + sparse(0x88FF) * 10 + sparse(5));
    putn(next_id());
    putn(next_id());
    putn(next_id());
    fp = twice;
    putn(apply(fp, 21));
    fp = &negate;
    putn((*fp)(4));
    putn(apply(global_fn, 8));
    putn(many(1, 2, 3, 4, 5, 6));
    a.tag = 'a';
    a.value = 5;
    a.extra[0] = 1;
    a.extra[1] = 2;
    a.extra[2] = 3;
    b = a;
    b.value++;
    b.extra[2] = 9;
    putn(a.value + b.value * 10 + b.extra[2] * 100 + a.extra[2] * 1000 + b.tag);
    {
        struct pair c = b;
        c = gp;
        putn(c.tag + c.value + c.extra[0] + c.extra[1] + c.extra[2]);
    }
    for (i = 0; i < 6; i++)
        sum = sum * 10 + local[i];
    putn(sum);
    puts_(word);
    putn(sizeof(word));
    puts_(two[1]);
    middle[2] += 4;
    putn(values[2] + values[4]);
    (void)sum;
    (void)first_offset;
    counter += (int)sizeof(struct pair);
    putn(counter);
    return 0;
}
