# Neptune: plan

*Written for 0.1. For what exists today read `STATUS.md`; paths and the
system-call gate have changed since (`\Windows\System32`, `ntoskrnl.exe`).*

Neptune is a small NT-style operating system for SH7305 calculators and
dictionaries (big-endian SH4AL-DSP, no FPU). One kernel binary, one board
table, drivers loaded as separate files.

## 1. Where we start from (NTOS_SH4, main 3046cae)

| Keep (port into Neptune)          | How it is used here                          |
|-----------------------------------|----------------------------------------------|
| `tools/elf2ntx.py`                | Builds every PE: kernel, drivers, DLL, EXEs  |
| Touch keyboard (`nt_touchkb.h`)   | `drivers/osk/osk.c`, scaled to any screen    |
| `src/nt/*` (Ob, Ex, Io, VM ideas) | Design reference; rewritten as one kernel    |
| `src/fault_vectors.S`, `mmu.hpp`  | Reference for milestone M4 (MMU)             |
| `exword/profile.cpp`, probe repo  | EX-word memory and LCD/key facts             |
| SH4CC                             | Later: native compiler on the device (M7)    |

Left behind for now: uXAML, Calculator, Edge, Files, Cortana, Settings, phone
shell, CE dialogs and common controls, probe EXEs. They stay in NTOS_SH4.

What changes: NTOS_SH4 is a loader inside an add-in that borrows the host OS.
Neptune takes the machine over. After the jump no host function is called.

## 2. Shape

```
stage0 (one per host)        qemu | updadn2 | hh3 | d01
   |  provides: read medium, show text, read a key, RAM range
ntldr (common)               boot menu, PE load, relocate, imports, boot block
   |  LOADER_PARAMETER_BLOCK
NTKRNL.BIN (one binary)      Ke Mm Ob Ps Io Ex Cm Se Alpc Ldr Rtl
   |  HAL: board table picked at run time (screen, keys, clocks, RAM)
*.sys drivers                chosen per board by config\SYSTEM
ntdll.dll                    TRAPA stubs + Rtl
smss.exe -> cmd.exe
```

* **One core.** Boards differ in data (the table in `hal/boards.c`) and in
  which drivers `SYSTEM` loads. The kernel has no `#ifdef BOARD`.
* **Drivers are PE files** importing from `NTKRNL.BIN`, with `DriverEntry`,
  `DRIVER_OBJECT`, `DEVICE_OBJECT` and IRP major functions.
* **System calls are real traps** (`TRAPA #0x2E`) from the first version.
* **Boot medium is a RAM disk** (`NEPTUNE.IMG`). No storage driver is needed
  to reach CMD.

Layout on the image:

```
\Neptune\System32\{ntkrnl.bin, ntdll.dll, smss.exe, cmd.exe}
\Neptune\System32\config\SYSTEM
\Neptune\System32\drivers\*.sys
```

The HAL is linked into the kernel for now. Split it into `hal.dll` when a
second SoC appears; until then a separate file only costs RAM.

## 3. Milestones

| # | Goal | Done when |
|---|------|-----------|
| M0 | Structured prototype (this drop) | Boots to CMD in a host simulator and in `qemu-system-sh4eb` |
| M1 | First takeover on a calculator | CP400: `ntldr.hh3` jumps to the kernel, banner shows, timer ticks, reset returns to stock OS |
| M2 | Input on hardware | Keypad and touch keyboard drive CMD on CP400 |
| M3 | EX-word bring-up | UPDADN2 RAM boot reaches CMD on one named model; then `d01` stage0 |
| M4 | Protection | Per-process address spaces, user mode (SR.MD=0), pointer probing, process faults do not stop the system |
| M5 | Storage, read-only | `flash.sys` + `fugue.sys` list and read real volumes; SD card on EX-word |
| M6 | Storage, writes | Only on a volume Neptune owns, with full-dump backup tooling first |
| M7 | Self-hosting tools | SH4CC runs as a Neptune native program |
| M8 | Install media | `UPDADN2.BIN` installer. Vendor boot block and recovery stay untouched |
| later | Win32 | kernel32, then csrss/user32/gdi32 |

M1 comes before anything else: nearly every open risk is in the takeover.

## 4. Core elements, in dependency order

1. **Boot block** (`sdk/include/loader.h`): the only contract between stage0 and kernel.
2. **HAL** (`hal/`): vectors, context switch, interrupt controller, timer, screen.
3. **Mm**: physical pages, then pool, then virtual memory and sections.
4. **Ke**: threads, dispatcher, waits, timer tick, system service table.
5. **Ob**: names, directories, symbolic links, handles. Everything else uses it.
6. **Io**: drivers, devices, IRPs, files, driver loading.
7. **Ps + Ldr**: processes, threads, PE images.
8. **ntdll, smss, cmd.**
9. Cm, Se, Alpc: thin at first, with real object types so they can grow.

## 5. References and what to take from each

| Source | Use it for | Licence note |
|--------|------------|--------------|
| [wince-classpad](https://github.com/KaraRyougi/wince-classpad) `docs/01-hardware.md`, `dbt/hhk/takeover.S`, `bsp/classpad50/SRC/{INC,DRIVERS,OAL}` | CP400 registers, takeover sequence, LCD panel variants, KEYSC, IIC touch, NOR map | Reuse permitted by the project owner |
| [NeptuneOS](https://github.com/cl91/NeptuneOS) `private/ntos/src/{ob,io,ps,cm,ke}`, `base/{smss,ntcmd}` | NT structure, naming, minimal smss/shell behaviour | GPLv3: read, do not paste |
| [ReactOS](https://github.com/reactos/reactos) `ntoskrnl/*`, `sdk/lib/rtl`, `boot/freeldr`, `base/system/smss` | Exact API semantics and status codes | GPL: read, do not paste |
| [gint / gint-exword](https://github.com/TheRainbowPhoenix/gint-exword) | EX-word touch, keys, USB, clocks | Check per file |
| [FreeDOS FreeCOM](https://github.com/FDOS/freecom) | Command behaviour for DIR, COPY, DEL | GPL: reusing code makes cmd.exe GPL |
| [Spleen](https://github.com/fcambus/spleen) | 8x16 console font | BSD-2, included |

Where code came from is listed in `../THIRD-PARTY.md`. This plan is the round-1 plan;
`STATUS.md` says what exists now.

## 6. Decisions and risks

* **Name.** Neptune OS (NepTune: NT, "Nepu~Tsune").
* **Font.** The Windows boot and console fonts belong to Microsoft, so they are
  not included. Spleen 8x16 gives the same crisp 1-bit look.
  `tools/mkfont.py` accepts any 8x16 BDF.
* **EX-word is a family, not a board.** RAM size, keys, touch panels, second
  screen and accelerometer differ. Each model gets its own table row and
  driver list, added only once someone has measured it.
* **`UPDADN2.BIN`.** The loader on the device may write flash before running
  the file. Back up first. M3 only runs from RAM.
* **No MMU isolation until M4.** In M0 every process shares one address space
  and runs privileged. A bad program takes the system down.
* **DSP registers** are not saved on context switch yet. Build everything
  without DSP instructions until `switch.S` handles them.
* **cg-emu** can run `.hh3` files through its PWN1 chain, so it is the natural
  M1 test bed. It needs `ntldr.hh3` built with the Hollyhock SDK first.
