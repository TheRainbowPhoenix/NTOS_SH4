# sh4cpp - the C++ front end

`sh4cpp` is the second executable of SH4CC (the MSVC `cl` + `c1xx` arrangement the project
asked for). It lowers a Borland C++ 3/4-era subset of C++ to C, and `sh4cc` compiles the
result. `sh4cxx` runs both: `sh4cxx -I dir file.cpp -o file.obj`.

Supported: classes and structs with member functions (inline or `Class::method`),
public/private/protected (parsed, not enforced), constructors with base and member
initialiser lists, destructors (run at scope exit, `return`, `delete`), single inheritance,
virtual functions (one vptr per object, one vtable per class), implicit `this`,
`Base::method()` calls, default arguments, references (lowered to pointers), `new`/`new[]`/
`delete`/`delete[]`, overloaded methods (mangled by parameter types), static data members and
methods, `friend` (ignored), `const int` constants (lowered to enums), `bool`/`true`/`false`
(unless the program declares them itself), declarations after statements and in `for(...)`,
and `cout << ...` / `cin >> ...` on the small runtime in `neptune/iostream.c`.

Not supported (an error is reported): templates, exceptions, namespaces, multiple/virtual
inheritance, operator overloading, RTTI, global objects that need constructors, temporaries
of class type. Overloaded free functions are not mangled. `#include "x.h"` files are expanded
by sh4cpp itself (so classes in headers are seen); `<...>` includes go through to sh4cc, but sh4cpp also reads
their `typedef` names (windows.h: `HWND`, `LPRECT`) so they parse as types. Nested classes are hoisted to file scope.
`PASCAL FAR NEAR CALLBACK WINAPI _export` and the other calling-convention words are ignored; a leading `::` is dropped.

The generated C is readable: `Point::Show` becomes `Point__Show(Point *this)`, a base class is
the first member `__b`, the vptr is `__vptr`. Struct arguments use sh4cc's by-value ABI.

Tested by `make test` (tests/cxx1.cpp, output compared with g++ on the host) and by compiling
the BC45 DOS C++ samples (VPOINT, VCIRC, LIST2, DEF2, MYMAIN, MYFUNCS).
Also compiled and linked: Borland's Windows 3.1 `WHELLO.CPP` (classes, virtual, static members, nested struct
with constructor, `LineDDA` callback). Not run on a device.
