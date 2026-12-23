extern "C" int printf(const char*,...);
struct FB { const void *f; FB(const void*c,const void*F,int n):f(F){} };
template<class P1> struct V2 : FB { typedef void (*TT)(const FB&, P1); V2(const TT& t,const void*c,const void*f,int s):FB(c,f,s),T(t){} void operator()(P1 p){T(*this,p);} TT T; };
template<class P1,class F> struct FT : V2<P1> { FT(F f):V2<P1>(Thunk,0,(void*)f,0){} static void Thunk(const FB& b,P1 p){ (F(b.f))(p); } };
void show(int x){ printf("show %d\n",x); }
typedef struct I { int k; } *PI;
extern "C" PI  mk( void );
extern "C" PI  mk( void ) { static I i={9}; return &i; }
int main(){ FT<int, void(*)(int)> f(show); f(5); PI p = mk(); int *q; (void*&)q = p; printf("%d\n", *q); return 0; }
