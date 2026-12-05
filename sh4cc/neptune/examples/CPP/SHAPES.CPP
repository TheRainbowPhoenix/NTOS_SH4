// SHAPES.CPP: classes, virtual functions and cout on the device (SH4CPP.EXE + SH4CC.EXE).  cc -r shapes.cpp
#include <iostream.h>

class Shape {
public:
    Shape(int n) { id = n; }
    virtual int area() { return 0; }
    virtual const char *name() { return "shape"; }
    int id;
};
class Rect : public Shape {
public:
    Rect(int n, int w, int h) : Shape(n) { this->w = w; this->h = h; }
    virtual int area() { return w * h; }
    virtual const char *name() { return "rect"; }
    int w, h;
};
class Square : public Rect {
public:
    Square(int n, int s) : Rect(n, s, s) { }
    virtual const char *name() { return "square"; }
};

int main()
{
    Shape *list[3];
    int i, total = 0;
    list[0] = new Shape(1);
    list[1] = new Rect(2, 3, 4);
    list[2] = new Square(3, 5);
    for (i = 0; i < 3; i++) {
        cout << list[i]->id << " " << list[i]->name() << " area " << list[i]->area() << "\n";
        total += list[i]->area();
    }
    cout << "total " << total << "\n";
    for (i = 0; i < 3; i++)
        delete list[i];
    return 0;
}
