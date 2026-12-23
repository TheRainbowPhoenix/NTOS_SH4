/* 64-bit integers: `make check` compares the output with the PC compiler's */
int printf(char *f, ...);
typedef long long ll; typedef unsigned long long ull;
int fails;
#define T(e) do { if (!(e)) { fails++; printf("FAIL %d %s\n", __LINE__, #e); } } while (0)
#define P(v) printf("%08x%08x\n", (int)((v) >> 32), (int)(v))
ll g = 5, h = -7LL, big = 0x123456789abcdefLL; ull ug = 0xffffffffffffffffULL; ll tab[3] = { 1, 1LL << 40, -1 }; unsigned short w[] = L"wide\n"; unsigned short *pw = L"xyz";
struct S { char c; ll v; int k; } s = { 1, -2, 3 };
ll add(ll a, ll b) { return a + b; } int low(ll a) { return a; } ll wid(int a) { return a; } ull uwid(unsigned a) { return a; }
ll mix(int a, ll b, int c, ll d) { return a * b - c * d; } float tof(ll a) { return a; } ll fromf(float f) { return f; }
int cmp(ll a, ll b) { return (a < b) | (a <= b) << 1 | (a > b) << 2 | (a >= b) << 3 | (a == b) << 4 | (a != b) << 5; }
int ucmp(ull a, ull b) { return (a < b) | (a <= b) << 1 | (a > b) << 2 | (a >= b) << 3; }
ll fact(int n) { return n ? n * fact(n - 1) : 1; }
ll a[] = { 0, 1, -1, 5, 0x7fffffffffffffffLL, 0x8000000000000000ULL, 0x100000000LL, -0x100000001LL, 123456789012LL, -987654321098765LL }; int i, j, k; ll x, *p; ull u; unsigned short *q;
int rest(void);
int main(void)
{
	for (i = 0; i < 10; i++) for (j = 0; j < 10; j++) {
		P(a[i] + a[j]); P(a[i] - a[j]); P(a[i] * a[j]); P(a[i] & a[j]); P(a[i] | a[j]); P(a[i] ^ a[j]); printf("%d %d %d\n", cmp(a[i], a[j]), ucmp(a[i], a[j]), !a[i]);
		if (a[j] && !(i == 5 && j == 2)) { P(a[i] / a[j]); P(a[i] % a[j]); } if (a[j]) { P((ull)a[i] / (ull)a[j]); P((ull)a[i] % (ull)a[j]); } }
	for (i = 0; i < 10; i++) for (k = 0; k < 64; k += 7) { P(a[i] << k); P(a[i] >> k); P((ull)a[i] >> k); }
	for (i = 0; i < 10; i++) { P(a[i] << 1); P(a[i] >> 1); P(a[i] << 32); P((ull)a[i] >> 33); P(a[i] >> 40); P(-a[i]); P(~a[i]); printf("%d\n", (int)(tof(a[i]) / 1048576.0f / 1048576.0f / 1048576.0f)); }
	rest(); return 0;
}
int rest(void)
{
	P(g); P(h); P(big); P(ug); P(tab[1]); P(add(g, h)); P(wid(-3)); P(uwid(-3)); P(mix(3, big, -2, g)); P(fromf(-5e9f)); P(fromf(1.5f)); P(fact(20)); P(s.v);
	T(low(big) == (int)0x89abcdef); T(sizeof(ll) == 8 && sizeof(a) == 80);
	x = 10; x++; ++x; x--; T(x == 11); T(x++ == 11 && x == 12); x += 5; x *= x; x -= g; x <<= 3; x |= 1; x %= 1000; P(x); x /= 7; P(x); p = tab; T(*p++ == 1); *p += 3; P(*p); s.v++; s.v *= 100000; P(s.v);
	i = 7; i += g; T(i == 12); i = big; T(i == (int)0x89abcdef); u = i; P(u); u = (unsigned)i; P(u); x = i ? g : 0; P(x); T(g ? 1 : 0); T(!(ll)0); if (g && h) printf("yes\n"); while (g) g--; P(g);
	x = g == 0 ? big : 1; P(x); i = 3; T(tab[(ll)1] == ((1LL << 40) + 3)); switch ((int)tab[0]) { case 1: printf("one\n"); }
	T(sizeof(w) == 12 && w[1] == 'i' && pw[2] == 'z' && L'a' == 97); for (q = pw; *q; q++) printf("%c", *q); printf("\n");
#ifdef __SH4CC__ /* a cast on the left, as Borland had it */
	{ unsigned char *b = (unsigned char *)"abcd"; T(*((unsigned short *)b)++ != 0); T(*b == 'c'); }
#endif
	printf("ll %d failures\n", fails); return 0;
}
