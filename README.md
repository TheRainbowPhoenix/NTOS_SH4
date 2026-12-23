# SH-Compiler Toolchain

(C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights.

C subset compiler, assembler and linker from NTOS_SH4/neptune (1477c90).
The target is big-endian SH4AL-DSP. No target GCC or libc is needed.

Under Actions, open a sh4cc run and download the archive for your host.
Unzip it. On Linux and Termux, unpack the inner archive in your home
directory with `tar xzf sh4cc.tar.gz` to preserve execute permissions.
Android shared storage normally disallows execution. The Termux tools
are static Android arm64 binaries built with the NDK for API 24 and up.

## Manuals and examples

* [README.TXT](README.TXT) - what is new, what to expect; [INSTALL.TXT](INSTALL.TXT)
* [Error messages](doc/ERRORS.TXT), [porting Borland C](doc/PORTING.TXT), [C++](doc/CPP.TXT)
* [User manual](doc/MANUAL.TXT) - installation, commands and error messages
* [Sample programs](doc/SAMPLES.TXT) - serial output, C modules, inline
  assembly, a separate assembler routine and the cITRON kernel
* [Inside sh4cc](doc/INTERNAL.TXT) - design notes and a walk through a call
* [Size and speed](doc/BENCH.TXT) - compared with the previous version and GCC

From source, run `make samples` and `python3 examples/test.py qemu-system-sh4eb`
for the four introductory programs. The manuals also give the individual
commands for use with the binary packages.

## Try cITRON

Run these commands from the unpacked directory. In Windows PowerShell
use ./sh4cc.exe, ./asmsh_lite.exe and ./shlink.exe.

```sh
./sh4cc examples/citron/citron.c -o citron.o
./asmsh_lite examples/citron/boot.src -object boot.o
./shlink -f elf -base 0x8cfd0000 -e _start -o citron.elf boot.o citron.o
```

The example comes from pythonextra-nativetest/citron-bare (21b324a).
The assembler uses Renesas syntax. Sleep and interrupt enable are small
assembly routines. The ELF loader clears BSS. The boot stack grows down
from 0x8cfe0000. Link boot.o first to keep the exception vectors at
offsets 0x100, 0x400 and 0x600 from VBR.

With ClassPad ExQlem installed, run

```sh
qemu-system-sh4eb -M classpad -kernel citron.elf -display none -serial mon:stdio
```

Expect cITRON, ABABABA and PASS. Press Ctrl-A then X to quit.

## Build from source

Run `make citron` to build the tools and build/citron.elf.
Run `python3 examples/citron/test.py qemu-system-sh4eb` to check the
serial transcript and at least nine TMU0 interrupts.

## Self build

Run `make bootstrap` on Linux. The simulated SH4 compiler rebuilds all
three tools and then itself. Compare each object byte for byte with the
host build, then run the SH4 tools to make a second copy of citron.elf
and compare the two images.

`make fit` runs the pocket model on its own source and checks that it stays inside 944K.

`make check` compares compiled programs with the PC compiler's builds,
first test/regress.c and then random programs. Set RANDOM_COUNT for more.
