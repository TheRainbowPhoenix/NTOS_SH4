/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* Declarators, initializers, bit fields and other things real programs use. Prints one line for each
   check that fails, and nothing else but "ok". */
int write(int fd, char *text, int length);
int fails;
#define T(e) do { if (!(e)) { fails++; say("FAIL " #e); } } while (0)
void say(char *s) { int n = 0; while (s[n]) n++; write(1, s, n); write(1, "\n", 1); }
#define SUM(first, ...) (first + add2(__VA_ARGS__))
int add2(int a, int b) { return a + b; }
int sub2(int a, int b) { return a - b; }
int (*pick(int n))(int, int);
typedef int (*op)(int, int);
op pick(int n) { return n ? sub2 : add2; }
int (*tab[2][3])(int, int) = {{add2, sub2, add2}, {sub2, sub2, add2}};
int (*row)[4];
int grid[3][4] = {1, 2, 3, 4, {5, 6}, 7, 8, 9};
typedef int fn(int, int);
fn sub2;
int apply(fn f, int a) { return f(a, 1); }
int apply2(int f(int, int), int a) { return f(a, 1); }
int (paren)(int x) { return x + 1; }
int kr(a, p, c) int a; char *p, c; { return a + p[1] + c; }
struct pt { int x, y; };
struct pt pts[3] = {1, 2, {3}, 5, 6};
struct { char n[4]; struct pt p; int z; } deep = {"ab", 7, 8, 9};
struct outer { int k; union { int whole; short half[2]; }; struct { char c; int d; }; int last; } ou = {1, 2, 3, 4, 5};
struct bits { unsigned a : 3, b : 5; int s : 4; unsigned : 2; unsigned c : 18; unsigned d : 20; char tail; };
struct bits bi = {5, 17, -3, 100000, 0x54321, 7};
struct hd { unsigned char v : 4, h : 4; unsigned char tos; unsigned short fl : 3, off : 13; };
int off = (int)&((struct outer *)0)->last;
int des[5] = {[3] = 7, 8, [0] = 1};
char braced[] = {"0123"}; char braced5[5] = {"ab",}; struct { char s[4]; int k; } bs = { {"xy"}, 5 };
int calls;
int bump(void) { return ++calls; }
struct pt mk(int a) { struct pt p; p.x = a; p.y = -a; return p; }
int sw(int a) { switch (a) { case 'ab': return 1; case 2: return 2; } return 0; }
int (*hook)(int, int);
int call2(int a, int *p) { if ((unsigned)hook == 0xffffffffu) return 3; return hook(a, p[2]); }
#if 0
/*
#else
*/
broken "
#elif defined(T) /* a comment after the expression */ && \
	1 // and another
#define PICKED 1
#endif
int picked = PICKED \
	+ 0;
int main(void)
{
	struct pt a, b, c; struct bits l; struct hd h; int i = 4; unsigned char *q;
	int dyn[4] = {i, i * 2, bump()}; struct pt dp = {i + 1, bump()}; float ff[2] = {1.5, i};
	extern int late; int late2(int);
	T(pick(1)(5, 3) == 2 && pick(0)(5, 3) == 8); T((*tab[1][0])(9, 2) == 7); T(tab[1][2](9, 2) == 11);
	row = grid; T(row[1][1] == 6 && row[2][0] == 7 && row[2][3] == 0 && row[2][2] == 9); T(sizeof(*row) == 16);
	T(apply(sub2, 5) == 4 && apply2(&add2, 5) == 6 && paren(2) == 3); T(kr(1, "az", 'b') == 1 + 'z' + 'b');
	T(pts[1].x == 3 && pts[1].y == 0 && pts[2].y == 6); T(deep.n[1] == 'b' && deep.p.y == 8 && deep.z == 9);
	T(ou.whole == 2 && ou.c == 3 && ou.d == 4 && ou.last == 5 && off == 16 && sizeof(ou) == 20);
	T(bi.a == 5 && bi.b == 17 && bi.s == -3 && bi.c == 100000 && bi.d == 0x54321 && bi.tail == 7);
	T(sizeof(struct bits) == 8);
	l = bi; l.b = 40; T(l.b == 8 && l.a == 5 && l.s == -3); l.s++; l.s += 1; T(l.s == -1); l.c--; T(l.c == 99999); l.d |= 0xF0000; T(l.d == 0xF4321); T(l.tail == 7);
	q = (unsigned char *)&h; q[0] = q[1] = q[2] = q[3] = 0; h.v = 4; h.h = 5; h.fl = 2; h.off = 0x123; T(h.v == 4 && h.h == 5 && h.fl == 2 && h.off == 0x123);
#ifdef __SH4CC__
	T(q[0] == 0x45 && q[2] == 0x41 && q[3] == 0x23);
#endif
	a = b = mk(3); T(a.y == -3 && b.x == 3); c = i > 3 ? a : pts[0]; T(c.x == 3); c = i > 9 ? a : pts[0]; T(c.y == 2); T((a = pts[1]).x == 3); T((i ? pts[2] : a).y == 6);
	T(dyn[0] == 4 && dyn[1] == 8 && dyn[2] == 1 && dyn[3] == 0 && dp.x == 5 && dp.y == 2); T((int)(ff[1] * 10) == 40 && (int)(ff[0] * 10) == 15);
	T(SUM(1, 2, 3) == 6); T(sw(24930) == 1); T(des[3] == 7 && des[4] == 8 && des[0] == 1 && des[2] == 0);
	T(late == 77 && late2(1) == 2);
	{ struct pt { char q[9]; } z; enum { AA = 5, BB }; T(sizeof(z) == 9 && BB == 6); } T(sizeof(a) == 8);
	T(braced[3] == '3' && sizeof(braced) == 5 && braced5[1] == 'b' && braced5[4] == 0 && bs.s[1] == 'y' && bs.k == 5);
	hook = sub2; T(call2(9, dyn) == 8 && call2(1, dyn) == 0);
	if (!fails) say("ok");
	return fails;
}
int late = 77;
int late2(int a) { return a + 1; }
