extern "C" int printf(const char *f, ...);
template<class T> struct Traits { typedef T value; enum { is_ptr = 0 }; }; template<class T> struct Traits<T *> { typedef T value; enum { is_ptr = 1 }; }; template<> struct Traits<char> { typedef int value; enum { is_ptr = 7 }; };
template<class T> class List { struct Node { T v; Node *next; Node(const T &x, Node *n) : v(x), next(n) {} }; Node *head; int n; static int made; public:
	class iterator { Node *p; public: iterator(Node *q = 0) : p(q) {} T &operator*() const { return p->v; } T *operator->() const { return &p->v; } iterator &operator++() { p = p->next; return *this; } bool operator!=(const iterator &o) const { return p != o.p; } };
	List() : head(0), n(0) { made++; } ~List(); void add(const T &x) { head = new Node(x, head); n++; } iterator begin() { return iterator(head); } iterator end() { return iterator(); } int size() const; static int count() { return made; } template<class U> void addall(U *p, int k) { while (k--) add(*p++); } };
template<class T> int List<T>::made = 0; template<class T> List<T>::~List() { while (head) { Node *t = head; head = head->next; delete t; } } template<class T> int List<T>::size() const { return n; }
template<class It, class F> F each(It a, It b, F f) { for (; a != b; ++a) f(*a); return f; }
template<class A, class B> struct Pair { A first; B second; Pair() : first(), second() {} Pair(const A &a, const B &b) : first(a), second(b) {} }; template<class A, class B> Pair<A, B> mk(A a, B b) { return Pair<A, B>(a, b); }
struct Sum { int s; Sum() : s(0) {} void operator()(int x) { s += x; } }; void show(int &x) { printf("%d ", x); }
template<class T, int N> int count(T (&a)[N]) { return N; } template<int N> struct Fact { enum { v = N * Fact<N - 1>::v }; }; template<> struct Fact<0> { enum { v = 1 }; };
template<class T> void sw(T &a, T &b) { T t = a; a = b; b = t; } template<class T> T *sw(T *a) { return a; } template<class T> const char *kind(T) { return "any"; } template<class T> const char *kind(T *) { return "ptr"; } const char *kind(int) { return "int"; }
template<class T, class C = List<T> > struct Stack { C c; void push(const T &t) { c.add(t); } int size() { return c.size(); } }; template<class T> struct Derv : List<T> { int twice() { return this->size() * 2; } };
template<template<class> class X> struct Hold { X<int> x; }; template<class T> struct Rec { Rec<T> *next; T v; static T zero() { return T(); } };
template<class T> typename Traits<T>::value first(T p) { return *p; }
int main() {
	List<int> l; l.add(1); l.add(2); l.add(3); int more[] = {4, 5}; l.addall(more, 2); for (List<int>::iterator i = l.begin(); i != l.end(); ++i) printf("%d ", *i); printf("| %d\n", l.size());
	Sum s = each(l.begin(), l.end(), Sum()); printf("%d ", s.s); each(l.begin(), l.end(), show); printf("\n");
	Pair<int, const char *> p = mk(3, "x"); List<Pair<int, char> > lp; lp.add(mk(1, 'q')); printf("%d %s %c %d\n", p.first, p.second, lp.begin()->second, List<int>::count() + List<Pair<int, char> >::count());
	printf("%d %d %d %d %d\n", Traits<int>::is_ptr, Traits<int *>::is_ptr, Traits<char>::is_ptr, count(more), (int)Fact<5>::v); int a = 1, b = 2; sw(a, b); printf("%d %d %s %s %s %s\n", a, b, kind(1.5), kind(&a), kind(3), kind('c'));
	Stack<int> st; st.push(4); Derv<char> dv; dv.add('c'); Hold<List> h; h.x.add(3); printf("%d %d %d %d %d\n", st.size(), dv.twice(), h.x.size(), Rec<int>::zero(), first(&a)); return 0;
}
