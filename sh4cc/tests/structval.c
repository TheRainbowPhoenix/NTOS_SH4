/* struct by value: arguments, results, nested calls, assignment from a call, member of a call */
int write(int f, char *b, int n);
void putn(int v)
{
    char b[12];
    int i = 11;
    unsigned u = v;
    b[11] = '\n';
    if (!u) { i--; b[i] = '0'; }
    while (u) { i--; b[i] = '0' + u % 10; u = u / 10; }
    write(1, b + i, 12 - i);
}
typedef struct { int re, im; char tag; } cx;
typedef struct { int a[5]; } big;
cx make(int a, int b) { cx r; r.re = a; r.im = b; r.tag = 'q'; return r; }
cx add(cx a, cx b) { cx r; r.re = a.re + b.re; r.im = a.im + b.im; r.tag = a.tag; return r; }
int sum(cx c) { c.re = c.re + 1; return c.re + c.im; }
big mk5(int s) { big b; int i; for (i = 0; i < 5; i++) b.a[i] = s + i; return b; }
int pick(int k, big b, int m) { return b.a[k] * m; }
cx twice(cx c) { return add(c, c); }
int main(void)
{
    cx x = make(1, 2), y, z;
    big q;
    y = make(10, 20);
    z = add(x, y);
    putn(sum(z));
    putn(z.re);
    putn(z.im);
    putn(z.tag == 'q');
    putn(make(3, 4).im);
    q = mk5(7);
    putn(pick(3, q, 2));
    putn(pick(4, mk5(100), 3));
    putn(twice(add(x, y)).re);
    putn(x.re);
    return 0;
}
