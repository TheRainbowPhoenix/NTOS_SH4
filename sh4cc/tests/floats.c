/* float, goto, long, far/near, macros with arguments and #if: the Borland-compatibility features */
int write(int f, char *b, int n);
#define SQUARE(x) ((x) * (x))
#define MAXV(a, b) ((a) > (b) ? (a) : (b))
#define STR(x) #x
#define CAT(a, b) a##b
#if defined(SQUARE) && !defined(NOPE) && (2 + 2 == 4)
#define MODE 1
#elif 1
#define MODE 2
#else
#define MODE 3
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
void putbits(float f)
{
    unsigned u = *(unsigned *)&f;
    char b[10];
    int i;
    for (i = 0; i < 8; i++)
        b[i] = "0123456789abcdef"[(u >> (28 - 4 * i)) & 15];
    b[8] = '\n';
    write(1, b, 9);
}
float half(float x) { return x / 2; }
float scale(float x, int k);
float scale(float x, int k) { return x * k; }
int far wide(int near a, long b) { return a + b; }
float total, rate = 0.065;
float table[4] = {1.5, 2, 0.25e1, -3};
int main()
{
    float a = 3;
    float b = 0.1;
    double c = 1e10;
    int i;
    int n = 0;
    putbits(a);
    putbits(b);
    putbits(c);
    putbits(a * b + 2.5);
    putbits(half(7));
    putbits(scale(2, 3));
    putbits(scale(0.5, 7));
    putbits(rate);
    for (i = 0; i < 4; i++)
        total += table[i];
    putbits(total);
    putn((int)(a * 100));
    putn((int)-2.9);
    putn(a > b);
    putn(b > a);
    putn(a == 3);
    putn(!a);
    putn(!(a - 3));
    if (a)
        putn(111);
    if (a - 3)
        putn(222);
    a += 1;
    a *= 2;
    a -= 0.5;
    a++;
    putbits(a);
    putn(a >= 8.5 ? 1 : 0);
    putn(SQUARE(5) + MAXV(3, SQUARE(2)));
    putn(MODE);
    putn(wide(1, 2));
    i = 0;
loop:
    i++;
    if (i < 5)
        goto loop;
    putn(i);
    for (i = 0; i < 10; i++) {
        if (i == 3)
            goto done;
    }
done:
    putn(i);
    putn(CAT(1, 2) + 1);
    return 0;
}
