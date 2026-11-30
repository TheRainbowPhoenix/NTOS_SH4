struct P {
    char c;
    int x;
    short s;
    unsigned char u;
};
struct P ps[3];
int g[] = {1, 2, 3, 4};
char *names[] = {"a", "bb"};
char msg[] = "hi\n";
int zero;
enum { A, B = 5, C };
int write(int f, char *b, int n);
void putn(int v)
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
int six(int a, int b, int c, int d, int e, int f)
{
    return a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f;
}
int fib(int n)
{
    if (n < 2)
        return n;
    return fib(n - 1) + fib(n - 2);
}
int sw(int x)
{
    switch (x) {
        case 1:
            return 10;
        case 2:
        case 3:
            return 20;
        case C:
            x++;
            break;
        default:
            x = 99;
    }
    return x;
}
int main(void)
{
    int i;
    int s = 0;
    int a[10];
    int *p;
    unsigned h = 0x80000000;
    int m = -17;
    int k = 100000;
    char ch = 200;
    unsigned char uc = 200;
    for (i = 0; i < 10; i++)
        a[i] = i * i;
    for (p = a; p < a + 10; p++)
        s += *p;
    putn(s);
    putn(fib(18));
    putn(six(1, 2, 3, 4, 5, 6));
    putn(m / 5);
    putn(m % 5);
    putn(m >> 1);
    putn(h >> 28);
    putn(h / 3);
    putn(k * 3);
    putn(ch);
    putn(uc);
    putn(sw(1) + sw(3) * 100 + sw(6) * 10000 + sw(9) * 1000000);
    ps[2].x = 7;
    ps[2].s = -2;
    ps[2].u = 255;
    ps[2].x += 5;
    ps[2].x++;
    p = &ps[2].x;
    (*p)--;
    putn(ps[2].x + ps[2].s + ps[2].u);
    s = 0;
    i = 0;
    while (1) {
        i++;
        if (i > 20)
            break;
        if (i & 1)
            continue;
        s += i > 10 ? 2 : 1;
    }
    putn(s);
    putn(g[3] + names[1][1] + sizeof(g) + sizeof(struct P) + B + C + zero);
    s = 5;
    s <<= 4;
    s |= 3;
    s ^= 1;
    s /= 2;
    s %= 7;
    putn(s);
    write(1, msg, 3);
    return 0;
}
