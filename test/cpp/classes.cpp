extern "C" int printf(const char *f, ...);
struct Shape { virtual ~Shape() { printf("~Shape\n"); } virtual int area() const = 0; virtual const char *name() { return "shape"; } int id; Shape(int i) : id(i) {} };
class Rect : public Shape { int w, h; public: Rect(int a, int b = 2) : Shape(a * b), w(a), h(b) {} ~Rect() { printf("~Rect %d\n", w); } int area() const { return w * h; } const char *name() { return "rect"; } };
class Sq : public Rect { public: Sq(int a) : Rect(a, a) {} const char *name(); };
const char *Sq::name() { return "square"; }
template<class T> T maxi(T a, T b) { return a > b ? a : b; }
template<class T, int N> class Stack { T v[N]; int n; public: Stack() : n(0) {} void push(const T &x) { v[n++] = x; } T pop(); int size() const { return n; } };
template<class T, int N> T Stack<T, N>::pop() { return v[--n]; }
struct Cx { int r, i; Cx(int a = 0, int b = 0) : r(a), i(b) {} Cx operator+(const Cx &o) const { return Cx(r + o.r, i + o.i); } friend Cx operator*(const Cx &a, int k) { return Cx(a.r * k, a.i * k); } bool operator==(const Cx &o) const { return r == o.r && i == o.i; } };
int total(Shape *s[], int n) { int t = 0; for (int i = 0; i < n; i++) t += s[i]->area(); return t; }
int main() {
	Shape *s[3]; s[0] = new Rect(3); s[1] = new Sq(5); s[2] = new Rect(4, 6);
	printf("%d %s %s\n", total(s, 3), s[0]->name(), s[1]->name());
	for (int i = 0; i < 3; i++) delete s[i];
	Stack<int, 10> st; st.push(4); st.push(7); int pp = st.pop(); printf("%d %d %d\n", pp, st.size(), maxi(3, 9));
	Stack<Cx, 4> sc; sc.push(Cx(1, 2)); sc.push(Cx(3, 4)); Cx y1 = sc.pop(); Cx z = y1 + sc.pop() * 3; printf("%d %d %d\n", z.r, z.i, z == Cx(6, 10));
	return 0;
}
