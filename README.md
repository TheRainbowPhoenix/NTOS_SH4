# NTOS

NT loader for SH4 big-endian PE executables on Hollyhock-3 (fx-CP400).

An HH3 launcher app that loads and runs real Windows-PE-style executables for
the big-endian SuperH CPU (machine `0x01A8` : SH4 BE) with standard PE32
headers (MZ/`PE\x00\x00`, little-endian fields, so `pefile`, `dumpbin` and
Ghidra's PE loader all parse the output directly). Basically a mini
WinCE nk.exe: it finds `*.EXE`/`*.DLL` files on `\fls0\`


## Install on fx-CP400 (one download)

Open [GitHub Actions → Build · copy to calculator](https://github.com/TheRainbowPhoenix/NTOS_SH4/actions/workflows/c-cpp.yml)
and download the **NTOS-CP400** artifact from the latest successful run.

1. Extract the ZIP.
2. Copy **the contents** directly to the calculator's storage root, retaining
   `Apps/` and `Windows/`. Install `NTOS.hh3` as your add-in.
3. On updates, preserve personal `home.dat` and `nav.dat` where present.

This is the **only automatic CP400 build artifact**. It contains SH4CC.EXE,
SHLINK.EXE, ASMSH.EXE, NTRT.OBJ, TRY.C and the argument files (start SH4CC.EXE
to compile/link/run the example), as well as the single shared
`COREDLL.DLL`, launchable EXEs, runtime DLL dependencies, 24 phone apps,
and `Windows/demo.cpl`. It does **not** contain development tests,
alternative ABI profiles, `dist_pager*`, developer ELF objects, or build maps.
NTRT.OBJ is the device compiler's required runtime object.

Build locally with `make -j4 && python3 tools/package_device.py`; copy the
contents of `install/`, not the unfiltered development `dist/` directory.

The device package includes the full Calculator, Edge, File Explorer and
Cortana ports at `Apps/<name>/<name>.exe`, compiled for big-endian SH4 without
an FPU. Their compiled markup is installed at the storage root and shared
runtime DLLs are installed under `Windows/System32`. Swipe down from the
status bar for notifications and quick settings; the system navigation bar
provides Back, Home and Search.

## Native command boot (experimental)

When `CMD.EXE` is installed at the storage root, NTOS boots the **native
command prompt** first. The original EXE picker remains available when CMD is
absent, and typing `EXIT` returns to that picker. `RUN app.exe` or a bare EXE
name launches a PE through NTOS's existing serial foreground handoff. When
the child exits, a fresh CMD session starts (command history is not yet saved
across launch).

The command prompt uses real native COREDLL/GDI calls and provides `DIR`,
`CLS`, `HELP`, `SPLIT`, `FULL`, `SWAP`, `ROTATE` and `KB`. Touching
the prompt opens a small keyboard; the split layout supports half-height and
half-width views with caption handles. The extra pane is currently internal
to CMD, **not** a concurrent EXE or full GWES/DWM compositor.

`GDILAB.EXE` offers six interactive raster/clip/font/window-layout test
pages. The implementations avoid floating point, antialiasing, and large
framebuffer allocations. See
[Native CMD / tiling / GDI design notes](docs/NATIVE_CMD_TILING_GDI_20261122.md)
for known limitations and CP400 hardware-test requirements.

## Native common controls and TouchKB integration

The native SH4BE GUI now has bounded child HWNDs for `BUTTON`, `STATIC`,
`EDIT`, `LISTBOX`, `COMBOBOX`, checkboxes and `msctls_progress32`.
They accept a subset of standard WinCE `SendMessageW` control messages
and send `WM_COMMAND` notifications. Additional `EDIT` windows receive
system TouchKB `WM_CHAR` input according to focus. A real native
`COMMCTRL.DLL` implements supported `InitCommonControls(Ex)` imports,
and the `CTRLDEMO.EXE` test app is included in the device package.

The new PID-owned RGB565 two-pane compositor *model* is host-tested but is
**not yet wired to a running second guest process**; NTOS still uses serial
EXE foreground handoff. See
[native controls and compositor limitations](docs/NATIVE_GWES_CONTROLS_PROCESS_COMPOSITION.md).

## Windows Edge demo

The same [Build workflow](https://github.com/TheRainbowPhoenix/NTOS_SH4/actions/workflows/c-cpp.yml)
can also build **NTOS-Windows-Edge** when manually dispatched with
`windows_demo` enabled; normal pushes only produce NTOS-CP400.
Download and extract that artifact, then double-click `run-edge.bat`.
Keep the executable, five DLLs and `fs/` directory together.

This is a native x86-64 Windows host built from shared UI sources, not an
SH4 emulator. CI uses Zig 0.14.0 to build the executable and DLLs and package
the demo assets; visual regression tests are not required for this job.

CI is intentionally split:
[Build](https://github.com/TheRainbowPhoenix/NTOS_SH4/actions/workflows/c-cpp.yml)
provides the calculator package (optional Windows demo on manual dispatch),
[Tests](https://github.com/TheRainbowPhoenix/NTOS_SH4/actions/workflows/tests.yml)
checks correctness without uploading test binaries, and
[Experiments](https://github.com/TheRainbowPhoenix/NTOS_SH4/actions/workflows/experiments.yml)
is manual-only for ABI and pager research. Native linker experiments and
formatting are also manual. Historical one-off workflows are kept under
`docs/ci-archive/`, outside GitHub Actions. CodeQL remains independent.

For EX-word, use the reference [`exword` branch](https://github.com/TheRainbowPhoenix/NTOS_SH4/tree/exword)
and its [EX-word build workflow](https://github.com/TheRainbowPhoenix/NTOS_SH4/actions/workflows/exword-d01.yml?query=branch%3Aexword),
not the CP400 HH3 artifact.

**Caution:** The default loader uses experimental exception-driven UTLB
paging. It has emulator coverage but is not certified for physical CP400 use.

## Light-theme UI refinements

Start tiles use 24 distinct pastel watercolor colors, with stronger blue
focus outlines and app-list selection highlights. Settings and System >
Display use dark SVF icon ink, readable higher-contrast flat buttons and
a darker pressed state. Touch-dragging the brightness and scale sliders
skips redundant repaints and updates in 5% steps (at most 21 value
changes per full sweep). File Explorer uses dark title text, compact
folder icons, and a visible selected-row highlight.

The host Settings regression under `Tests · no release artifacts` checks
icon tinting, button press/release colors and slider redraw suppression.
Runtime responsiveness still needs confirmation in the CP400 emulator.

## Building your own payloads

The repo builds payloads with the *same GCC toolchain as the launcher* :

1. Compile freestanding: `sh4a_nofpueb-elf-gcc -c -ffreestanding -fno-builtin
   -O2 hello.c`
2. Static-link at the payload base with retained relocations (sections
   0x200-aligned so PE RVAs stay spec-clean):
   `sh4a_nofpueb-elf-ld --emit-relocs -e main -T payload/payload.ld -o
   hello.elf hello.o`
3. Pack: `python3 tools/elf2ntx.py hello.elf -o HELLO.EXE`

`tools/elf2ntx.py` converts the big-endian ELF32 into a standard PE32
image: MZ + `PE`, little-endian headers, WinCE subsystem, PE
`.reloc`. Extra switches:

* `--exports sym1,sym2 --dll-name COREDLL.DLL --dll` : synthesize a PE
  export directory (for COREDLL-style modules)
* `--import-module COREDLL.DLL` : build a PE import directory + IAT from the
  ELF's `__imp_*` symbols (see `payload/ntimport.h`)


## Notes 
The `NtosApi` syscall table (field order == table order):

| # | Field | Meaning |
|---|-------|---------|
| 0 | `puts(s)` | write a line to the NTOS console |
| 1 | `printf(x, y, invert, 0, fmt, ...)` | `Debug_Printf` passthrough |
| 2 | `refresh()` | `LCD_Refresh` |
| 3 | `malloc(n)` | HH3 heap (`Mem_Malloc`, 12 MiB at `0x8C280000`) |
| 4 | `free(p)` | `Mem_Free` |
| 5 | `get_key()` | blocking key read, packed `(key1<<8)\|(key2&0xFF)` |

The return value is displayed after the payload exits.
