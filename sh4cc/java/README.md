# Java on Neptune: SH4JVM (a JVM) and SH4JC (a Java compiler)

Two programs, both written in the C subset that SH4CC compiles, so both run on the PC, on Linux, and on the device.
**On the device the shipped `\TC\BIN\JAVA.EXE` and `\TC\BIN\SH4JC.EXE` are built by the host's cross gcc**
(`make -C sh4cc gcc-java`, `sh4cc/gcc-java.mk`; faster by 3-10x). The SH4CC-compiled builds are kept as
`SH4JVM.EXE` and `SH4JCC.EXE` (a test of SH4CC and its make subset on a bigger project; without a cross gcc they are
copied to the shipped names):

```
 Hello.java --sh4jc--> Hello.class --sh4jvm--> output
```

* **sh4jvm** (`java/vm`): a bytecode interpreter. Class files (version 45..52 without invokedynamic), handles and a
  mark-sweep collector, vtables with inline caches, exceptions, strings, arrays, `long`, `float`, `double` (a soft
  IEEE-754 binary64 implementation on the device, the CPU's on the PC), a small class library (`java.lang`,
  `java.util`, `java.io.PrintStream`) written partly in C (`jlib.c`) and partly in Java (`java/lib/src`).
* **sh4jc** (`java/jc`): a Java source compiler that writes class files directly (version 49; no StackMapTable).
  It links the VM in and asks it for library classes, so it needs no `.java` sources of the library.

Neither depends on the other being installed, and neither depends on Neptune: `make build/sh4jvm build/sh4jc`
builds both with the host `cc`. `sh4jc` can run inside other programs: `sh4jc_main(argc, argv)` is the whole compiler
(`SH4JC_NOMAIN` leaves out `main`).

## Using it

    sh4jc [-cp path] [-d outdir] [-E errfile] File.java ...        (@file takes arguments from a response file)
    sh4jvm [-cp path] [-Xmx<bytes>] Class [args ...]

* The library classes are looked up in `SH4JVM_LIB` (PC) or `\TC\JAVA\RT.PAK` (device; one archive made by `java/mkpak.py`, because the image keeps 56-byte names); `-cp` adds directories.
* Exit codes of sh4jc: 0 ok, 1 errors in the source (messages `File.java:12: error: ...`, no class file is written),
  2 usage or I/O problems. Bad input must never crash it; `tests/` has damaged-source cases.
* On the device: `cc -r HELLOJ.PRJ`, `cc -r Foo.java`, or open a `.java` file or a `.PRJ` listing `.java` files in TC,
  TC32 or JB32 and press F8. `\TC\EXAMPLES\JBUILDER` is the JB32 sample project (the cpjvm-rs examples).

## Library added in 0.3.2

`java.net` (InetAddress, URI, URL, Socket, ServerSocket, DatagramSocket, HttpURLConnection over plain HTTP,
URLEncoder/Decoder; HTTPS and channels throw `UnsupportedOperationException`), `java.nio` and `java.nio.file`,
`java.util.regex`, reflection, `ProcessBuilder`, `BigInteger`/`BigDecimal`. The socket natives are in `vm/jnet.c`
(class `java.net.Net`): on the PC they use the host's sockets, on the device `net.sys` (see the top README).
Blocking and timeouts are built in the VM over non-blocking back ends. The VM has one thread, so `write` blocks until
everything is queued: read and write alternately when both ends are in the same program. Tests: `tests2/T17Nio`,
`T18Net`, `T19Uri` and `nettest/HttpTest` (`java/net-test.sh`, a Python HTTP server).

## What sh4jc accepts (Java 1.3 .. 1.7 source)

Classes, interfaces (default methods too), enums (constant bodies, `values`, `valueOf`, `switch`), nested, inner,
local and anonymous classes (captured variables), generics (checked loosely: erased in the class file, `Signature`
attributes kept, bridge methods generated), varargs, boxing and unboxing, `for-each` over arrays and `Iterable`,
`switch` on int, String and enums, labeled `break`/`continue`, `try`/`catch`/`finally`, try-with-resources,
`synchronized`, string `+` (via `StringBuffer`), constant folding, compound assignment, `instanceof`, casts,
static imports, instance and static initializers. `assert` is accepted and does nothing.

Not supported, with a clean error: lambdas and method references, annotations with behaviour (they are skipped),
`invokedynamic` (so nothing needs a Java 8 runtime), local `var`, switch expressions, records. No definite
assignment analysis and no unreachable-code check yet (javac reports those, sh4jc does not).

## Tests

* `java/tests` (the cpjvm-rs examples) and `java/tests2` (feature programs): `tests2` programs are compiled with the
  real `javac` and with sh4jc, both run on a real JDK with the verifier on, then the sh4jc output runs on sh4jvm; all
  three outputs must be identical (`T09Math` allows 1 ulp: the PC's libm and Java's `StrictMath` differ).
* The library sources compile with sh4jc, and the tests pass with that library.
* On the device, `cc -r` builds and runs the same programs under QEMU. Not run on hardware.

## Math on the device

The device has no 64-bit double and no libm. `jsoftm.c` implements `sin cos tan asin acos atan atan2 exp log log10
pow cbrt rint hypot random` on the soft double (fdlibm kernels, series with argument reduction). Checked on the PC
(soft build against the JVM's `Math`, 227 values): 182 bit-identical, the rest within 6e-15 relative. `sin`/`cos`
return NaN for |x| >= 2^30.

## The BTU

The fx-CP400 has a Bytecode Translate Unit. Neptune does not use it yet: it is only a planned optional hook
(port of the exword-jvm `btu.c`) and nothing about it is validated.

## Layout

    vm/     sh4jvm: jcore.c (classes, GC) jexec.c (interpreter) jlib.c jlib2.c (natives) jmath.c jsoft.c jsoftm.c (soft double)
    jc/     sh4jc: jcutil.c (lexer, errors) jcparse.c jccls.c (class model) jcattr*.c (types) jcres.c (overloads, generics)
            jcexpr*.c jcstmt.c jccode.c (code) jcclass.c jcenum.c jcsig.c jcout.c (class files) jcmain.c
    lib/    src/ (Java library sources), classes/ (built with javac --release 8 by `make`)
    tests/  tests2/  expected outputs and the differential tests
