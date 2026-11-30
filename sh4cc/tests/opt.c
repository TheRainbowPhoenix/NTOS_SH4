int write(int f, char *b, int n);
struct S {
    char c;
    short h;
    int arr[20];
    unsigned char u;
    struct S *self;
};
struct S s;
int g;
int *gp[2];
char gs[40] = "global";
char *tab[3] = {"x", "yz", "w"};
int nums[5] = {5, -3, 100000, 7, 0};
unsigned bss[200];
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
int id(int x)
{
    return x;
}
int many(int a, int b, int c, int d, int e, int f, int g1, char h)
{
    return a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f + 7 * g1 + 8 * h;
}
int leaf6(int a, int b, int c, int d, int e, int f)
{
    return (a - b) * (c - d) * (e - f);
}
void swap(int *a, int *b)
{
    int t = *a;
    *a = *b;
    *b = t;
}
/* more live values across calls than there are registers: forces spills */
int pressure(int n)
{
    int a = id(n + 1), b = id(n + 2), c = id(n + 3), d = id(n + 4), e = id(n + 5), f = id(n + 6),
        g1 = id(n + 7), h = id(n + 8), i = id(n + 9), j = id(n + 10), k = id(n + 11),
        l = id(n + 12);
    int big[200];
    int m;
    int q = 0;
    for (m = 0; m < 200; m++)
        big[m] = m * a;
    for (m = 0; m < 10; m++) {
        q += a + b + c + d + e + f + g1 + h + i + j + k + l;
        a++;
        b += c;
        c ^= d;
        d = e / (f + 1);
        e = f % 7;
        f = g1 << 2;
        g1 = h >> 1;
        h = i - j;
        i = k * l;
        j++;
        k--;
        l += big[199];
        q += id(q & 15);
    }
    return q + a + b + c + d + e + f + g1 + h + i + j + k + l + big[3];
}
/* locals past the 60-byte displacement range, shifted further by outgoing stack arguments */
int far_frame(int n)
{
    int pad[14];
    int a = n;
    int b = n + 1;
    int *pa = &a;
    int *pb = &b;
    int i;
    for (i = 0; i < 14; i++)
        pad[i] = i + n;
    *pa += pad[13];
    *pb += many(a, b, pad[0], pad[1], pad[2], pad[3], pad[4], 3);
    return a * 1000 + b + pad[12];
}
int main(void)
{
    int i;
    int x = 3;
    int y = 9;
    char buf[8];
    short sh = 40000;
    unsigned u = 7;
    int n = -37;
    s.c = -1;
    s.h = -2;
    s.u = 250;
    s.self = &s;
    for (i = 0; i < 20; i++)
        s.self->arr[i] = i * i;
    s.arr[7] += 3;
    s.arr[8]++;
    --s.arr[9];
    putn(s.c + s.h + s.u + s.arr[7] + s.arr[8] + s.arr[9] + s.self->self->arr[19]);
    swap(&x, &y);
    putn(x * 100 + y);
    putn(many(1, 2, 3, 4, 5, 6, 7, -8));
    putn(leaf6(10, 1, 20, 2, 30, 3));
    putn(pressure(1));
    putn(pressure(-5));
    putn(sh);
    putn(n / 8);
    putn(n % 8);
    putn(n / 7);
    putn(n % 7);
    putn(u - 8 > 0);
    putn(5 < n);
    putn(0 >= n);
    putn(n > -38 && n < -36);
    for (i = 0; i < 5; i++)
        g += nums[i];
    putn(g);
    putn(tab[1][1]);
    putn(gs[0] + tab[2][0]);
    gp[1] = &g;
    *gp[1] += 1;
    putn(g);
    bss[199] += 5;
    putn(bss[199] + bss[0]);
    buf[0] = 'o';
    buf[1] = 'k';
    buf[2] = '\n';
    write(1, buf, 3);
    i = 0;
    x = i++ + 10;
    y = ++i;
    putn(x * 100 + y * 10 + i);
    putn(x > y ? x - y : y - x);
    putn(!x || y);
    putn((x, y));
    return 0;
}
