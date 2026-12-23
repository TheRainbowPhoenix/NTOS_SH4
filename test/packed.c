int printf(char *f, ...);
int fails, calls;
#define T(e) do { if (!(e)) { fails++; printf("FAIL %d %s\n", __LINE__, #e); } } while (0)
#pragma pack(push, 1)
struct In { short a; int b; };
struct P { char c; int i; short s; unsigned short us; char *p; float f; struct In in[2]; long long l; signed char z; int v[3]; } p = { 1, 0x12345678, -2, 65535, "hey", 1.5, { { 3, 4 }, { 5, 6 } }, 0x1122334455667788LL, -1, { 7, 8, 9 } };
#pragma pack(2)
struct H { char c; int i; };
#pragma pack(pop)
struct N { char c; int i; };
struct W { struct P q; int n; } w, *wp = &w;
struct B { unsigned a : 3, b : 9; int c : 20; } b;
struct P *next(void) { calls++; return &p; }
int main(void)
{
	struct P q = p, *r = &q; int i; char *s;
	T(sizeof(struct P) == 50 + 0 * sizeof(q) + sizeof(char *) - 4 && sizeof(struct H) == 6 && sizeof(struct N) == 8);
	T(p.i == 0x12345678 && p.s == -2 && p.us == 65535 && p.p[1] == 'e' && p.f == 1.5 && p.in[1].b == 6 && p.l == 0x1122334455667788LL && p.v[2] == 9);
	r->i = -5; T(r->i == -5 && r->c == 1 && r->s == -2); r->s = 300; T(r->s == 300); r->i += 7; T(r->i == 2); r->i++; T(r->i++ == 3 && r->i == 4); T(--r->i == 3); r->p++; T(*r->p == 'e'); T(*r->p++ == 'e' && *r->p == 'y');
	r->f *= 2; T(r->f == 3.0); r->l++; r->l *= 2; T(r->l == 0x1122334455667789LL * 2); r->in[1].b |= 9; T(r->in[1].b == 15); for (i = 0; i < 3; i++) r->v[i] += i; T(r->v[0] == 7 && r->v[1] == 9 && r->v[2] == 11);
	next()->i += 3; T(calls == 1 && p.i == 0x1234567b); next()->i++; T(calls == 2 && p.i == 0x1234567c); T(next()->s-- == -2 && calls == 3 && p.s == -3);
	w.q = q; T(wp->q.i == 3 && wp->q.in[1].b == 15 && wp->q.p == q.p); T((i = r->i = 77) == 77 && q.i == 77); wp->q.in[0] = p.in[1]; T(w.q.in[0].b == 6);
	b.a = 9; T(b.a == 1); T((b.b = 513) == 1 + 512 - 512 * 0 && b.b == (513 & 511) + 0 || b.b == 1); b.c = -9; T(b.c++ == -9 && b.c == -8); T(b.a++ == 1 && b.a == 2);
	printf("pack %d failures\n", fails); return 0;
}
