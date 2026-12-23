#include <typeinfo>
extern "C" { int printf(const char *f, ...); int strcmp(const char *, const char *); }
struct T { int n; T(int k) : n(k) {} T(const T &o) : n(o.n) {} ~T() { printf("~T%d ", n); } };
struct Err { int code; Err(int c) : code(c) {} virtual const char *what() { return "err"; } virtual ~Err() {} }; struct Big : Err { Big() : Err(99) {} const char *what() { return "big"; } };
struct P { int p; }; struct PQ : P, Err { PQ() : Err(5) { p = 1; } };
int f(int n) { T a(n); if (n == 0) throw 42; if (n == 1) throw "text"; if (n == 2) throw Big(); if (n == 3) throw Err(7); if (n == 4) throw 2.5; if (n == 5) { PQ *q = new PQ; throw (Err *)q; } if (n == 6) throw PQ(); return n; }
int g(int n) { T b(n + 100); int state = 1; try { state = 2; f(n); state = 3; } catch (Big &e) { printf("[Big %s %d s%d] ", e.what(), e.code, state); return -1; } catch (Err e) { printf("[Err %d] ", e.code); } catch (int i) { printf("[int %d] ", i); throw; } return state; }
struct Base { virtual ~Base() {} int b; }; struct Mid { virtual void m() {} int k; }; struct Der : Base, Mid { int d; }; struct Oth : Base {}; struct VV : virtual Base { int q; };
int main() {
	for (int n = 0; n < 8; n++) { try { int r = g(n); printf("ret %d\n", r); } catch (const char *s) { printf("[%s]\n", s); } catch (Err *e) { printf("[ptr %d]\n", e->code); } catch (int i) { printf("[again %d]\n", i); } catch (...) { printf("[...]\n"); } }
	try { try { throw Err(1); } catch (Err &e) { throw Err(e.code + 1); } } catch (Err &e) { printf("nested %d\n", e.code); }
	Der d; Base *b = &d; Mid *m = dynamic_cast<Mid *>(b); printf("%d %d %d %d\n", m == (Mid *)&d, dynamic_cast<Oth *>(b) == 0, dynamic_cast<Der *>(m) == &d, dynamic_cast<void *>(m) == (void *)&d);
	VV v; Base *vb = &v; printf("%d\n", dynamic_cast<VV *>(vb) == &v); printf("%d %d %d\n", typeid(*b) == typeid(Der), typeid(*b) == typeid(Base), typeid(int) == typeid(int));
	return 0;
}
