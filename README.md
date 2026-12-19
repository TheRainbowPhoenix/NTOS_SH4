# SH-Compiler Toolchain

(C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights.

C subset compiler, assembler and linker from NTOS_SH4/neptune (1477c90).
The target is big-endian SH4AL-DSP. No target GCC or libc is needed.

Under Actions, open a sh4cc run and download the archive for your host.
Unzip it. On Linux and Termux, unpack the inner archive in your home
directory with `tar xzf sh4cc.tar.gz` to preserve execute permissions.
Android shared storage normally disallows execution. The Termux tools
are static Android arm64 binaries built with the NDK for API 24 and up.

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

## Source notes

Start at `tool_main` in each program. The common entry in `rt/rsp.h`
expands @files before handing over the command line.

* `sh4cc.c` includes the passes in one translation unit. Follow
  `compile_unit` in `src/output.c` into `gen_function` in `src/select.c`.
  Each function gets its own tree, virtual registers and stack layout.
  Once the code is out, the next function reuses that space.
* `asm/asmsh_lite.c` reads the labels first, then scans the source again
  for each section. The inline assembler uses the same opcode tables
  in `asm/sh4enc.c`.
* `shlink.c` lays out sections, resolves names and patches references.
  For SH absolute addresses the addend lives in the word being patched.
  Both `-f elf` and `-f edl` select the ELF writer.

## Build from source

Run `make citron` to build the tools and build/citron.elf.
Run `python3 examples/citron/test.py qemu-system-sh4eb` to check the
serial transcript and at least nine TMU0 interrupts.

## Self build

With a checkout of the neptune branch alongside this tree, run
`make bootstrap NEPTUNE=../neptune` on Linux. Only sh4sim and its
runtime come from Neptune. The simulated SH4 compiler rebuilds all
three tools. Compare each object byte for byte with the host build,
then run the SH4 tools to make a second copy of citron.elf and compare
the two images.
