// C++ subset test: classes, ctors/dtors order, inheritance, virtual, references, defaults, new/delete, overloads, statics
#ifdef __cplusplus
#include <stdlib.h>
#include <unistd.h>
#else
int write(int f, char *b, int n);
void *malloc(unsigned n);
void free(void *p);
#endif
void putn(int v)
{
    char b[14];
    int i = 13;
    unsigned u = v < 0 ? -v : v;
    b[13] = '\n';
    if (!u) { i--; b[i] = '0'; }
    while (u) { i--; b[i] = '0' + u % 10; u = u / 10; }
    if (v < 0) { i--; b[i] = '-'; }
    write(1, b + i, 14 - i);
}
int trace = 0;
void note(int v) { trace = trace * 10 + v; }

const int Size = 4;

class Shape {
protected:
    int id;
public:
    static int count;
    Shape(int i = 7) { id = i; count++; note(1); }
    virtual ~Shape() { note(2); count--; }
    virtual int area() { return 0; }
    virtual int sides(int extra) { return extra; }
    int getid() { return id; }
    int twice() { return area() * 2; }
};
int Shape::count = 0;

class Rect : public Shape {
    int w, h;
public:
    Rect(int ww, int hh) : Shape(ww + hh), w(ww), h(hh) { note(3); }
    ~Rect() { note(4); }
    int area() { return w * h; }
    int sides(int extra) { return 4 + extra; }
    void grow(int& v, int by = 2) { v += by; w += by; }
};

class Square : public Rect {
public:
    Square(int s) : Rect(s, s) { note(5); }
    ~Square() { note(6); }
    int sides(int extra) { return Rect::sides(extra) + 100; }
};

class Acc {
    int total;
    int arr[Size];
public:
    Acc() { total = 0; for (int i = 0; i < Size; i++) arr[i] = i; }
    void add(int v) { total += v; }
    void add(int a, int b) { total += a * b; }
    void add(char *s) { while (*s++) total += 1000; }
    int get() { return total + arr[Size - 1]; }
};

class Holder {
    Acc a;
public:
    Holder() { a.add(5); }
    int get() { return a.get(); }
};

int bump(int& x, int d = 1) { x += d; return x; }
int sumto(int n, int step = 1, int base = 0) { int s = base; for (int i = 0; i < n; i += step) s += i; return s; }

int main()
{
    {
        Rect r(3, 4);
        putn(r.area());
        putn(r.getid());
        putn(r.twice());
        putn(Shape::count);
        Shape *p = new Square(5);
        putn(p->area());
        putn(p->sides(1));
        putn(p->twice());
        putn(Shape::count);
        delete p;
        putn(Shape::count);
        int v = 10;
        r.grow(v);
        putn(v);
        putn(r.area());
        r.grow(v, 5);
        putn(v);
    }
    putn(trace);
    putn(Shape::count);
    Acc a;
    a.add(2);
    a.add(3, 4);
    a.add("ab");
    putn(a.get());
    Holder h;
    putn(h.get());
    int z = 1;
    putn(bump(z));
    putn(bump(z, 10));
    putn(z);
    putn(sumto(5));
    putn(sumto(10, 3));
    putn(sumto(4, 2, 100));
    int *arr = new int[6];
    for (int i = 0; i < 6; i++) arr[i] = i * i;
    putn(arr[5]);
    delete[] arr;
    Shape *s[2];
    s[0] = new Shape;
    s[1] = new Rect(2, 3);
    putn(s[0]->area() + s[1]->area());
    putn(s[0]->getid() + s[1]->getid());
    delete s[0];
    delete s[1];
    putn(Shape::count);
    return 0;
}
