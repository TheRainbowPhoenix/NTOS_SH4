# SH4JC: a Java front end for SH4CC (DRAFT)

0.2.9 adds `sh4jc.c`, a working lexer plus declaration scanner (classes, interfaces, fields, methods, constructors;
bodies skipped by brace matching). Build: `cc -o sh4jc java/sh4jc.c`, run: `sh4jc java/tests/Hello.java`. Nothing is
lowered to C yet and there is no JVM; the rest of this file is the plan.

## Where it plugs in

SH4CC already has two halves with an intermediate form between them:

```
 front ends                     IR              back end
 lexer.c decl.c expr.c types.c -> irgen.c ->    regalloc.c select.c encode.c output.c   (SH4 objects)
 cpp/sh4cpp.c  (C++ -> C text, then the C front end)
 java/sh4java  (Java -> C text, the same route as sh4cpp)            <- this draft
```

The cheapest, proven route is the one `sh4cpp` took: lower the language to the C subset and let SH4CC do the rest. A
second back end (JVM class files) would plug in at the IR; that is listed last because it needs the least
Neptune-specific work but is the least useful on the device.

## Target: JDK 1.1 language level

Classes, single inheritance, interfaces, static and instance members, constructors, `final`, arrays,
`String` (immutable, UTF-8/Latin-1 internally), `StringBuffer`, `Object`, `System.out.println`, `Integer`/`Math`
basics, exceptions as `setjmp`-style unwinding, inner classes without capturing local variables.
Left out of the first cut: threads, reflection, class loading, generics (not in 1.1 anyway), the AWT/Swing libraries,
`finalize`.

## Lowering (the same shape as sh4cpp)

| Java | C |
|---|---|
| `class A extends B` | `struct A { struct B __b; ... }` with a `__vptr` at the front of the root |
| instance method | `A__m(A *this, ...)`; virtual call through `__vt` |
| interface | table of function pointers looked up by interface id (`itable`), searched on cast/call |
| `new A(x)` | `A__new(x)`: allocate, set vptr, run constructor chain |
| `String` literals | static `JString` objects in the data section |
| arrays | `{ length, elements... }` with a bounds check emitted inline |
| `try/catch/finally` | a per-thread handler stack (`setjmp`); `throw` longjmps to the innermost matching handler |
| garbage collection | none at first (bump allocator, freed at exit); a conservative mark/sweep over the stack and data is the planned step |

## Runtime

`\TC\LIB\jrt.obj`: allocator, `java.lang.Object/String/StringBuffer/Integer/Math/System` written in C, exception
unwinder, array helpers. Small (target under 20 KB) so it fits beside the C library on a ClassPad.

## Risks

* GC on a device with a few hundred KB free: a conservative collector may be too slow or too big; the bump allocator
  may simply be enough for teaching-sized programs.
* Interface dispatch cost on the SH4 without a cache: use a per-class `itable` cache keyed by call site.
* A JVM bytecode back end would let the device run `.class` files but needs an interpreter in the kernel or a
  user-mode JVM; not planned.

## First steps when this is picked up

1. `jlex` (Java tokens) and a class/method parser that fills the same `Class`/`Func` tables sh4cpp uses.
2. Statement/expression lowering reusing sh4cpp's emitters for C-shaped code.
3. `jrt` with `Object`, `String`, `System.out`.
4. A `tests/java1.java` differential test against `javac` + `java` on the PC, as `cxx1.cpp` does against g++.
