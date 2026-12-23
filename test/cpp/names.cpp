typedef unsigned short WC;
enum E { e0 }; struct S; union U { int i; float f; }; class C; namespace N { struct Q { struct In {}; void m(In*, Q&) const; static int s; }; template<class T,int n> struct V { T a[n<0?1:n]; V(); ~V(); V& operator=(const V&); T& operator[](int); operator T*() const; static T z; }; int f(Q, Q::In); }
struct S { virtual ~S(); virtual int v(int) const; virtual void v(char*); S(); S(const S&); int operator()(int,int); S& operator+=(const S&); operator int() const; void* operator new(unsigned); void operator delete(void*); int a; static const int k; };
struct T : S, virtual N::Q { virtual void v(char*); T(); };
S::~S(){} int S::v(int) const{return 1;} void S::v(char*){} S::S(){} S::S(const S&){} int S::operator()(int,int){return 0;} S& S::operator+=(const S&){return *this;} S::operator int() const{return 0;} const int S::k=3; void* S::operator new(unsigned){return 0;} void S::operator delete(void*){}
void T::v(char*){} T::T(){}
int N::Q::s; void N::Q::m(In*, Q&) const{} int N::f(Q, Q::In){return 0;}
template<class X,int n> N::V<X,n>::V(){} template<class X,int n> N::V<X,n>::~V(){} template<class X,int n> N::V<X,n>& N::V<X,n>::operator=(const V&){return *this;} template<class X,int n> X& N::V<X,n>::operator[](int){return a[0];} template<class X,int n> N::V<X,n>::operator X*() const{return 0;} template<class X,int n> X N::V<X,n>::z;
template struct N::V<int,3>; template struct N::V<S*,-7>;
int g1; const char *g2; char g3[4]; S g4; int *const g5=0; extern const int g6; const int g6=1; static int st; int (*fp)(int, char*); int S::*mp; void (S::*mf)(int);
void f1(int,int,char*,char*,const char*const*,...){} void f2(int a[3], int (*p)[4], int (&r)[5]){} void f3(void(*)(int), int S::*, int (S::*)(int) const){} long f4(E,U*,S&,const S&,volatile int*){return 0;} S f5(S){return g4;} unsigned char f6(unsigned long, long long, unsigned long long, bool, signed char, float, double, long double, WC){return 0;}
void f7(N::Q::In*, N::Q::In*, N::V<int,3>*, N::V<int,3>&){} int operator+(const S&, E){return 0;} bool operator<(S&,S&){return 0;} static int hid(){return st;} int use(){return hid();}
template<class A> A tf(A a, A*b){return a;} int useit(){ int z; return tf(1,&z)+tf<char>('a',0); }
extern "C" int cfun(int){return 0;}
void f8(const S, S*const, char**, const void*, void*const*){}
