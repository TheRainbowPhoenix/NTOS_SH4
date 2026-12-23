struct Q { static int s; void m(); }; struct S { virtual ~S(); int a; }; struct T : S, virtual Q { T(); };
struct T2 : virtual Q { char c; }; struct Em{}; struct D1: Em { int i; }; struct D2 : Em { Em e; int i; }; struct D3 : D1, Em { char c; };
struct VV { virtual void f(); }; struct M : virtual VV { virtual void f(); int m; }; struct M2 : M, virtual S { double d; virtual void g(); }; struct A3 { char c; }; struct B3 : A3 { char d; int e; }; struct B4 : S { char c; }; struct B5 : B4 { char d; };
struct P1 { int a; virtual void x(); }; struct P2 { int b; }; struct P3 : P2, P1 { int c; }; struct P4 : P2 { virtual void y(); }; struct BF { int a:3; int b:30; char c:2; short d:9; unsigned e:1; };
#define Z(x) extern char size_##x[sizeof(x)]; char size_##x[sizeof(x)];
Z(T) Z(T2) Z(D1) Z(D2) Z(D3) Z(M) Z(M2) Z(B3) Z(B4) Z(B5) Z(P3) Z(P4) Z(BF)
struct BG { short a; int b:16; short c; }; struct BH { char x; short b:3; short c:9; char d; char e:4; char f:5; int g:1; }; Z(BG) Z(BH)
