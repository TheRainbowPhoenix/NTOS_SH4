int write(int f, char *b, int n);
typedef struct Node Node;
struct Node {
    int v;
    Node *next;
};
Node pool[50];
int big[3000];
short sh[4] = {-1, 2, 300, -300};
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
int many(int x)
{
    int a = x + 1, b = a * 2, c = b * 4, d = c / 3, e = d % 7, f = e * 1024, g = f - a, h = g ^ b;
    int loc[100];
    loc[99] = h;
    loc[0] = a;
    return a + b + c + d + e + f + g + loc[99] + loc[0] + h;
}
int main(void)
{
    Node *p = 0;
    int i;
    int s = 0;
    unsigned u = 4000000000u;
    int n = -100;
    for (i = 0; i < 50; i++) {
        pool[i].v = i;
        pool[i].next = p;
        p = &pool[i];
    }
    for (; p; p = p->next)
        s += p->v;
    putn(s);
    putn(many(5));
    putn(u / 16);
    putn(u % 32);
    putn(u * 8);
    putn(n / 4);
    putn(n % 4);
    putn(n * 16);
    for (i = 0; i < 3000; i++)
        big[i] = i;
    s = 0;
    for (i = 0; i < 3000; i++)
        s += big[i];
    putn(s);
    putn(sh[0] + sh[1] + sh[2] * 2 + sh[3] * 3);
    putn(s > 0 ? sizeof(big) : 0);
    putn(!s || (s && n < 0));
    return 0;
}
