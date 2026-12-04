# SH4CC: mini C toolchain for SH4AL-DSP (no FPU) that runs under Edelweiss and NTOS

Three tools, each usable on the PC and as an `.edl` payload on the device:

| tool | does | RAM used on device (code + data + bss) |
|---|---|---|
| `sh4cc` | C subset to SH ELF object | 890 KB of the 960 KB arena |
| `asmsh_lite` (`asmsh.edl`) | SH4AL-DSP assembler to ELF object or flat image | 28 KB |
| `shlink` | objects to `.edl`, NTOS `.EXE` or flat image | 800 KB |

**Tested in emulation only (RuK `ewxord`, Edelweiss's loader code compiled on the PC, and the
included simulator). Nothing has run on real hardware.**

## Build and test (Linux; needs gcc, make, python3)
    make              # PC versions
    make edl          # build/{sh4cc,shlink,asmsh}.edl and build/edlrt.obj
    make test         # add RUK=/path/to/RuK (ewxord branch) to include the emulated device
    make bootstrap    # the compiler rebuilds itself on the simulator, byte-identical

## NTOS (EX-word and HH3)
`make ntos` builds `SH4CC.EXE`, `SHLINK.EXE`, `ASMSH.EXE` and `NTRT.OBJ` in `build/ntos/`
(`make ntos-dist` stages them in `ntos/`; these generated files are not tracked). They are SH4 big-endian PE
programs compiled by sh4cc itself. `make ntos-test` runs them on the simulator.

Put these and your sources in the NTOS folder (flat, 8.3 names). NTOS passes no command line,
so each program reads `<NAME>.ARG`; `-then X.EXE` starts the next program after success:

    SH4CC.ARG    TRY.C -o TRY.OBJ -then SHLINK.EXE
    SHLINK.ARG   -f exe -o TRY.EXE NTRT.OBJ TRY.OBJ -then TRY.EXE

Start `SH4CC.EXE`: it compiles `TRY.C`, links `TRY.EXE` and runs it. Programs you build link
`NTRT.OBJ` and have `int main(int argc, char **argv)`.

| program | image size in memory | EX-word |
|---|---|---|
| `SH4CC.EXE` | 895 KB | fits the 944 KB left in the arena |
| `SHLINK.EXE` | 803 KB | fits |
| `ASMSH.EXE` | 32 KB | fits |

* **EX-word** needs a loader with file write and delete (NtosApi 13 and 19, open flags 2 and 6).
* **HH3** (NTOS `main` branch) already has those calls. `SH4CC.EXE` and `SHLINK.EXE` are far
  past its 55 eagerly mapped pages, so they depend on its experimental demand pager (enabled in
  the default build). This combination has not been tried.
* Checked on the simulator with a stand-in host (`tests/ntos_host.c`) and with NTOS's own PE
  parser and relocator compiled on a PC. **Not run under the real NTOS or on hardware.**
  Unknown until then: that EX-word files grow on write and can be reopened and sought for
  appending, and that your transfer tool uploads `.OBJ`, `.C` and `.ARG` files.
* `shlink -f exe` output has no imports, exports or resources; entry is `ntos_entry` or `main`.

## Pipeline
    sh4cc  [-I dir] main.c -o main.obj
    asmsh_lite part.src -object part.obj
    shlink -o prog.edl edlrt.obj main.obj part.obj      (or: -f exe -o PROG.EXE NTRT.OBJ ...)

Link `edlrt.obj` into programs that have `int main(int argc, char **argv)`. A program that
defines `edl_main(const struct edl_api *)` itself is linked without it. The entry is
`edl_entry` if present, else `edl_main` (or `-e name`).

## On the device
Copy `sh4cc.edl`, `asmsh.edl`, `shlink.edl`, `edlrt.obj` and your sources into one folder.
- From the Toybox shell, arguments are passed through the shell services.
- From the Edelweiss menu, each tool reads them from a text file next to it:
  `sh4cc.arg` containing `main.c -o main.obj`. Messages are drawn on screen; press a key to leave.
- Relative paths are relative to the payload's folder (menu) or the shell's directory.

`edlrt.obj` provides only `open`, `read`, `write`, `close`, `unlink` and `exit` (declare them
yourself; there is no libc). `write(1, ...)` goes to the console or screen. A non-zero status
from `main` is reported to Edelweiss as -1.

Unverified on hardware: the native file calls (0x34/0x35/0x37/0x38/0x3c/0x3d, used as in
Edelweiss `sdk/gint_fs.c`; RuK itself has no writes, `tools/ruk_edl.py` adds them), the screen
text spacing, and the shell argument convention (`argv[0]` is taken as the program name).

Run a payload in RuK: `RUK=/path/to/RuK python3 tools/ruk_edl.py [--menu] build/x.edl args...`

## Limits of the device build
Per function: 3600 syntax nodes, 2000 IR instructions, 1100 values, 400 basic blocks, and a
register-interference table (values x values/32 <= 32768). Per object: 64 KB of code,
1100 live symbols, 24 KB of names, 600 macros, 2800 code relocations. Initialized data and
strings have no fixed limit: they pass through temporary files (`out.obj.td/.ts/.tr`, removed
on success, left behind after an error). Included files are read through 8 KB windows
(a single token or directive must fit in about 4 KB).
shlink: 768 KB of input objects, 32 objects, 2048 global symbols; image at most 960 KB.
The PC `sh4cc` has the same limits; `make sh4cc-big` lifts them for stress tests.
Payload stack is 32 KB; measured use compiling itself is under 4 KB (deeper nesting uses more).

## Object and link formats
Big-endian ELF32 SH relocatables, C names prefixed `_`, `R_SH_DIR32` with the addend stored in
place. GNU `ld` accepts them and `shlink` accepts simple GNU `as` objects (DIR32/REL32 only).
`.edl` output is a static ELF executable with `.edl.reloc`, relocation sections and a minimal
symbol table, so it is also the "ELF" output. No HH3 or COFF output (PE for NTOS: see above).
`__attribute__` is ignored, so `.edl.meta` (menu title and icon) and shell manifest sections
are not produced.

## asmsh_lite
    asmsh_lite [-list] [-base addr] file.src [-o file.bin | -object file.obj]
Object mode: up to 4 `.SECTION`s, `.IMPORT`, `.EXPORT`, `.DATA.L label[+n]` relocations,
`.RES`, `.ALIGN`. Branches and PC-relative loads must stay inside their section.
Flat mode ignores sections. Limits: 256 labels (3 KB of names), 127-character lines, no
expressions or macros, no PSHA/PSHL #imm, MOVY only as `@Ry`.

`make vectors VECTORS=<dir with vectors.h>`: **18477 of 18479** asmsh.exe vectors match.
The other two record `MOV.W/.L @(label,PC),R14` as two words (second `0009`), while R0-R13 and
R15 record one. Without asmsh.exe it cannot be told whether that is its behaviour or a capture
artefact, so it is not special-cased. `python tools/probe_r14.py <path to asmsh.exe>` settles it.
All 2875 `DSP_OPERATION_WORDS` entries matched in an earlier check (table not included).

## __asm__ functions
    __asm__ int dot(const int *x, const int *y, int n) {
      "        mov     #0,r0"
      "loop:   ..."
      "        rts"
      "        nop"
    }
One string per line, local labels, `.data.w/.data.l number`, `.data.l _c_symbol`, `.align`.
No prologue or epilogue; arguments in r4-r7, result in r0; save r8-r15 and pr yourself.
The simulator does not execute DSP instructions (encoding is tested, behaviour is not).

## asmsh_c.c (your assembler)
It compiles with SH4CC (604 KB image, links to a loadable `.edl`):

    ./sh4cc asmsh_c.c -I <headers: dsp_tables.h vectors.h shell_api.h> -I <edl.h shell_format.h shell_keys.h> -o a.obj
    ./shlink -o asmshc.edl a.obj

The attached version reads past `MN[3]` in `dis_decode` (the gcc build crashes too). With those
tables widened, its self-test prints the same result from the SH4CC and gcc builds:
assemble ok=16890 bad=1589, roundtrip ok=2902 bad=13988. Those failures are in that source
(for example the disassembler prints `RR0`), not in `asm/sh4enc.c` used by this toolchain.
`examples/asmsh_harness.c` runs it on the simulator.

## Language
Integers, pointers, arrays, structs (including assignment), enum, typedef, function pointers,
static locals, `__asm__` functions, constant and designated initializers, switch, `#include`,
object-like `#define`, `#ifdef/#ifndef/#else`.
Not supported: float, long long, union, bitfields, goto, varargs, struct pass/return by value,
function-like macros, `#if/#elif`, declarations inside `for()`, and structs or enums declared
inside a function. Type checking is weak.

## Layout
`sh4cc.c` + `src/` (compiler; `output.c` writes objects), `shlink.c`, `asm/` (encoder,
assembler, shared ELF writer), `rt/` (`edlrt.c` device runtime, `simrt.c` simulator runtime),
`tools/`, `tests/`, `sh4sim.c`.

## Standalone PC build

The host tools can be built independently of NTOS and the device SDK using
CMake 3.13 or newer, a C compiler, and Python 3 for the tests. On Linux, MinGW on Windows,
or an equivalent GCC/Clang environment:

    cmake -S . -B build/pc -DCMAKE_BUILD_TYPE=Release
    cmake --build build/pc
    ctest --test-dir build/pc --output-on-failure
    cmake --install build/pc --prefix dist

The `ctest --test-dir` and `cmake --install` commands above require CMake 3.20
and 3.15 respectively; on older CMake, run `ctest` and `make install` from
the build directory after setting `CMAKE_INSTALL_PREFIX`.

`dist/bin` contains `sh4cc`, `shlink`, `asmsh_lite`, and the test simulator;
`dist/share/sh4cc/rt` contains the target runtimes. Windows binaries are PC
executables, not the similarly named SH4 NTOS executables. They generate
big-endian SH4AL-DSP ELF objects and do not require a SuperH GCC at runtime.
The CI workflow publishes separate Windows x86, Windows x64, and Linux x64
artifacts. Use an x86 or x64 MinGW compiler respectively when configuring.
Optional `-DSH4CC_BIG=ON` lifts the compiler's host-side table limits.

Example (paths relative to this source directory):

    dist/bin/sh4cc examples/hello.c -o hello.obj
    dist/bin/shlink -f bin -e _main -o hello.bin hello.obj

The tools retain the C-subset and ABI limitations described above. The
assembler has its own syntax, and the simulator only supports the instruction
subset it documents.


## On Neptune OS: the \TC toolchain (0.2.6)

`make neptune-tools` builds, with sh4cc itself and linked by shlink, a Turbo C-style tree in `build/tc`
(the Neptune Makefile puts it on the CP400/QEMU image as `\TC`; the EX-word image has no room for it):

| File | What |
|---|---|
| `\TC\BIN\SH4CC.EXE` `SHLINK.EXE` `ASMSH.EXE` | the three tools (the compiler is the standard device-limit build, ~1 MB image) |
| `\TC\BIN\TC.EXE` | the editor: menus (File Edit Search Run Compile Help), blue window, message list, F-keys, touch |
| `\TC\BIN\CC.EXE` | `cc [-r] name` compiles, links, optionally runs |
| `\TC\INCLUDE`, `\TC\LIB` | headers; runtime objects and `NTRT.RSP` (the link recipe) |
| `\TC\EXAMPLES` | HELLO PRIMES WINDOWS BOUNCE MENU, and `BORLAND\` (unchanged Turbo C++ samples) |

Plain and conio programs use the same runtime: `conio.h` talks to the console, ordinary `printf` just writes
to it.  `sh4cc x.c -o x.obj` then `shlink @\TC\LIB\NTRT.RSP -o x.exe x.obj`.

New in the tools: `@file` response files (all three), `-E file` (diagnostics to a file; TC reads it), `-Dname[=v]`,
`-l object` in shlink (library object: a program's own definition of strupr, itoa... replaces it).

New in the language: `float`/`double` (both 32-bit IEEE, soft-float calls), `goto`, function-like macros, `#if/#elif`,
`unions`, definitions with `...` (`va_start`/`va_arg`; the compiler pads to 12 argument words and copies them
into one array), `far`/`near`/`cdecl` ignored, constant `!`, case-insensitive `#include`, Ctrl-Z ends a file.

Borland library surface (Neptune runtime, `neptune/`): stdio, string (+strupr, strlwr), stdlib, math, time, ctype,
io/fcntl/dos/dir/process, conio (windows, colours, gettext/puttext, cprintf, cgets, bioskey), `int86`, `geninterrupt`,
`_AX`..`_DL`, `gettextinfo`, and a BGI (`graphics.h`) drawn on the character console.

Not supported: C++, `long long`, bit-fields, struct by value (arguments or returns), `long double`, declarations in `for(`.
`float` and `double` are the same 32-bit type, so `double` code differs from Borland's 64-bit results.

The Neptune libc is tested on the simulator against the PC's libc (`make libc-test`, part of `make test`).

## 0.2.8: C++, struct by value, Windows programs

* **Struct by value** (arguments, returns, assignment) and **declarations in `for(...)`**; Borland TCALC now compiles
  and links (`neptune/examples/borland/TCALC`).
* **sh4cpp / sh4cxx**: the C++ front end, see `cpp/README.md`. It now also reads typedef names from `<...>` headers
  (so `HWND` and `LPRECT` are types), ignores calling-convention words (`PASCAL`, `FAR`, `CALLBACK`, `_export`),
  hoists nested classes, and accepts `::name`. `__FLAT__` and `__NEPTUNE__` are predefined. Borland's Windows 3.1
  `WHELLO.CPP` compiles and links (`neptune/examples/borland/WHELLO`).
* **Windows programs**: `make neptune-tools` also builds `user32`, `gdi32`, `ctl`, `menu`, `w32call`, `crt_win` into
  `\TC\LIB` and ships `windows.h`, `winconst.h`, `w32k.h` in `\TC\INCLUDE`; `WINRT.RSP` links a `WinMain` program.
* **Structure**: front ends (`lexer/decl/expr/types`, `cpp/sh4cpp.c`) -> IR (`irgen.c`) -> SH4 back end
  (`regalloc/select/encode/output`). `java/README.md` is a draft for a Java front end on the same footing.
