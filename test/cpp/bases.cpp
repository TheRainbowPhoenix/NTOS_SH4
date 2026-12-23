extern "C" { int printf(const char *f, ...); int strcmp(const char *a, const char *b); void *malloc(unsigned long); }
int live;
struct T { int n; T(int k) : n(k) { live++; printf("+%d ", n); } T(const T &o) : n(o.n + 100) { live++; printf("c%d ", n); } ~T() { live--; printf("-%d ", n); } T &operator=(const T &o) { n = o.n; printf("=%d ", n); return *this; } };
T give(int n) { return T(n); }
int take(T a, const T &b) { return a.n + b.n; }
/* several bases */
struct A { int a; A() : a(1) {} virtual int fa() { return a; } virtual ~A() { printf("~A "); } };
struct B { int b; B() : b(2) {} virtual int fb() { return b; } virtual int both() { return 5; } virtual ~B() { printf("~B "); } };
struct C : A, B { int c; C() : c(3) {} int fb() { return b * 10 + c; } int both() { return a + b + c; } ~C() { printf("~C "); } };
/* virtual bases */
struct V { int v; V(int n = 9) : v(n) {} virtual int who() { return v; } };
struct L : virtual V { int l; L() : V(1), l(11) {} int who() { return l + v; } };
struct R : virtual V { int r; R() : V(2), r(22) {} };
struct D : L, R { int d; D() : V(7), d(44) {} };
/* conversions */
class Str { char s[20]; int n; public: Str(const char *p) : n(0) { while ((s[n] = p[n])) n++; } operator const char *() const { return s; } int operator[](int i) const { return s[i]; } Str &operator+=(char c) { s[n++] = c; s[n] = 0; return *this; } Str &operator<<(int k) { return *this += (char)('0' + k); } int length() const { return n; } };
struct Num { long v; Num(long x) : v(x) {} operator long() const { return v; } Num &operator++() { ++v; return *this; } Num operator++(int) { Num t = *this; v++; return t; } bool operator<(const Num &o) const { return v < o.v; } };
int len(const Str &s) { return s.length(); }
int over(int) { return 1; } int over(long) { return 2; } int over(const char *) { return 3; } int over(double) { return 4; } int over(void *) { return 5; } int over(char) { return 6; } int over(...) { return 7; } int over(const Str &) { return 8; }
namespace N { int x = 5; struct Q { int q; }; int f(Q a) { return a.q + x; } namespace M { int f() { return 77; } } enum E { one = 1, two }; }
using N::M::f; namespace NM = N::M;
struct Outer { enum { K = 4 }; struct In { int z[K]; static int count; In() { count++; } }; In in[2]; static const int lim = 6; typedef In I2; };
int Outer::In::count = 0;
static T global(500); T *made = new T(600);
int counter() { static int n = 10; return n++; } T &once() { static T t(700); return t; }
int apply(int (*g)(int), int x) { return g(x); }
struct Fn { int k; int operator()(int x) const { return x * k; } int twice(int x) { return 2 * x * k; } virtual int vf(int x) { return x + k; } }; struct Fn2 : Fn { int vf(int x) { return x - k; } };
int sum(int n, ...) { return n; }
int main() {
	{ T a(1); T b = a; T c = give(2); a = c; { T t3(3); int k3 = take(b, t3); printf("| %d ", k3); } printf("live %d\n", live); } printf("live %d\n", live);
	for (int i = 0; i < 3; i++) { T t(i); if (i == 1) continue; if (i == 2) break; printf("i%d ", i); } printf("\n");
	C *c = new C; A *a = c; B *b = c; printf("%d %d %d %d %d\n", a->fa(), b->fb(), b->both(), (char *)b != (char *)a, (C *)b == c); delete b; printf("\n");
	D d; V *v = &d; L *l = &d; R *r = &d; printf("%d %d %d %d %d %d\n", v->who(), l->who(), r->who(), d.v, r->v, l->v); D e(d); printf("%d %d\n", e.v, ((V *)&e)->who());
	Str s("abc"); s += 'd'; s << 1 << 2; printf("%s %d %c %d %d\n", (const char *)s, len("hello"), s[1], strcmp(s, "abcd12"), len(s));
	Num n(5); Num m = n++; ++n; printf("%ld %ld %d %ld\n", (long)n, (long)m, m < n, n + 1);
	printf("%d %d %d %d %d %d %d %d %d\n", over(1), over(1L), over("x"), over(1.5f), over((void *)0), over('c'), over(s), over((short)1), over(true));
	N::Q q = {8}; printf("%d %d %d %d\n", N::f(q), f(q), f(), NM::f() + N::two);
	Outer o; printf("%d %d %d\n", Outer::In::count, (int)sizeof(o), Outer::lim);
	counter(); printf("%d %d %d\n", counter(), once().n, once().n); Fn g; g.k = 3; Fn2 g2; g2.k = 1; int (Fn::*pm)(int) = &Fn::twice; int (Fn::*pv)(int) = &Fn::vf; int Fn::*pd = &Fn::k; Fn *pg = &g2;
	printf("%d %d %d %d %d\n", g(7), (g.*pm)(5), (pg->*pv)(10), g.*pd, (g.*pv)(10)); printf("%d\n", apply(over, 3));
	T *arr = (T *)new char[sizeof(T) * 2]; int k = 1; T &ref = k ? global : *made; ref.n++; printf("%d %d\n", global.n, k ? give(4).n : 0); delete made; printf("%d\n", live); (void)arr;
	const char *p = k ? "yes" : 0; int x = 3, &y = x; y += 2; int *z = &(x = 9); *z += 1; (x += 1) += 1; printf("%s %d %d\n", p, x, y); switch (x) { case 12: { T t(50); break; } default: printf("no"); } printf("\n"); do { T w(60); } while (0); printf("\n");
	return 0;
}
