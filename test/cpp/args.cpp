extern "C" int printf(const char*,...);
struct IID { int a; };
template<class I, const IID* P> class _CIP { public: I* p; int g(){ return P->a; } };
template<class I, const IID* P> class CIP : public _CIP<I,P> { public: int h(){ return this->g()+1; } };
extern const IID iid1; const IID iid1 = { 41 };
template<class T> class List { public: T v; List(T x):v(x){} T get(){return v;} };
template<class T> class L2 : public List<void*> { public: L2(): List<void*>((void*)0){} };
template<class T> class L3 : private L2<T> { public: typedef L2<T> Parent; int z(){ return Parent::get()==0; } };
struct Q { union { int k; union { char c; short s; }; struct { short x, y; }; }; };
int main(){ CIP<int,&iid1> c; L3<int> l; Q q; q.k=0x01020304; q.c; printf("%d %d %d\n", c.h(), l.z(), q.s==*(short*)&q); return 0; }
