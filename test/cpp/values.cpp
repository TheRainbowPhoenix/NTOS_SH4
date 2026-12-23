extern "C" int printf(const char*,...);
struct P { int x,y; P(int a=0,int b=0):x(a),y(b){} P operator+(P o) const { return P(x+o.x,y+o.y); } }; struct One { char c; }; struct R { int a,b,c; }; struct D : P { int z; };
extern "C" int sum(P p, One o, R r); extern "C" P mk(int a); extern "C" R big(int k); extern "C" One one(int k);
extern "C" int sum(P p, One o, R r){ p.x++; return p.x+p.y+o.c+r.a+r.b+r.c; } extern "C" P mk(int a){ if(a>5) return P(a); P q(a,1); return q; } R big(int k){ R r={k,k+1,k+2}; return r; } One one(int k){ One o; o.c=k; return o; }
struct V { virtual P get(P p){ return P(p.y,p.x); } static P st(P p){ return p+P(1,1);} }; struct W:V { P get(P p){ return p; } };
struct N { int v; N(int k):v(k){} N(const N&o):v(o.v+10){} ~N(){} }; int nn(N n){return n.v;} N rn(int k){ return N(k); }
int main(){ P a(1,2); One o={5}; R r={7,8,9}; D d; d.x=3; d.y=4; d.z=0; printf("%d %d %d %d %d %d\n", sum(a,o,r), a.x, mk(9).x, mk(2).y, big(4).c, one(65).c);
 int (*fp)(P,One,R)=sum; P (*fq)(int)=mk; V v; W w; V*q=&w; P t=q->get(P(8,9)); P u=v.get(P(8,9)); P (V::*pm)(P)=&V::get; P s=(q->*pm)(d);
 printf("%d %d %d %d %d %d %d %d %d\n", fp(d,one(1),big(1)), fq(3).x, t.x, u.x, V::st(a).y, (a+a+mk(1)).x, s.y, nn(N(1)), rn(4).v); const P&cr=mk(77); printf("%d\n", cr.x); return 0; }
