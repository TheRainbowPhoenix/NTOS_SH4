# Neptune OS 0.2.3: what is proven and what is not

## Checked, in emulation only

| Target | `NTTEST` | Notes |
|---|---|---|
| QEMU `r2d` / `sh7785` | 20/20 | RTC check skipped: no RTC there |
| hh3 harness (fake Casio OS, in QEMU) | 20/20 | same limit |
| EX-word harness (fake firmware, 1 MiB arena) | 18/20 | test programs on `H:`; `mmtest`, `pooltest` need more memory than is free (192 KiB after boot, less on a device, which loads more drivers) |

Also: `make test` (225 injected host failures, no handle left open); the host
simulator for the touch demo, keyboard and fonts; `ansitest` built by SH4CC
ran under QEMU. `tvdemo` built by SH4CC has not been run.

## Fixed in 0.2.3

* EX-word did not boot: the image lacked `touch.sys`, which SYSTEM asks for.
  The build now checks every image against SYSTEM (`tools/check_drivers.py`).
* ClassPad touch ignored: the I2C transfer never cleared WAIT and the pins were
  not set up. Rewritten after gint; **not run on hardware or an emulator**.

## Fixed in 0.2.2

* hh3: Casio paths had two leading backslashes (`ENOVOLUME`); now one. The
  test harness now rejects the wrong form.
* EX-word: programs on `H:` failed (`0xC000007B`): listings carry no sizes.
* conio: a keyboard shown or hidden from outside left programs drawing nothing.
* EX-word black screen on a real device: **cause not proven**. Changed: waits
  for key release are bounded (they happened before anything was drawn),
  external interrupt pins are masked as gint does, progress steps are shown.

The EX-word mini keyboard was seen in the simulator with a 528x320 screen; the
AUDIO key, the key map and the touch panel code have run nowhere.

## NOT checked

* **Anything under clemu, cgemu or on real hardware** in this version.
* Casio OS symbol resolution, the EX-word `.d01` first half, firmware calls.
* RTC on a real SH7305 (register layout follows clemu's model).
* ClassPad LCD, keys, touch, TMU, interrupt controller, MMU restore.
* `flash.sys`, `fugue.sys`: never run against real flash.
* `UPDADN2.BIN`: built only.

## Against the requested tree

| Item | State |
|---|---|
| `ntldr.bin` | No separate file. `boot/ntldr` is linked into each stage0. |
| `ntoskrnl.exe` | Yes |
| `hal.dll` | No. The HAL is linked into `ntoskrnl.exe`. |
| `ntdll.dll`, `smss.exe`, `cmd.exe` | Yes |
| `config\SYSTEM` | Yes, a text file, not a registry hive |
| `condrv.sys`, `null.sys` | Yes |
| `lcd.sys` | Info and rectangle blit; the panel code is in the HAL |
| `touch.sys` | Reads the HAL's touch state; never run on a panel |
| `keypad.sys` | EX-word: letters, ALPHA digits, arrows, F-keys. ClassPad: characters only |
| `flash.sys` | Read only, ClassPad only |
| `fugue.sys` | Survey of FAT boot sectors only. **Cannot read files**: the remap table is not decoded. |

## Against the 0.1 scope

| Subsystem | Done | Missing |
|---|---|---|
| Ke | single core, round robin, 10 ms tick, timed waits | priorities; kernel is not preemptible |
| Mm | virtual memory, pages, protection, sections, pager | separate address spaces |
| Ps | processes, threads, termination | |
| Ob | named objects, directories, links, handles | |
| Io | synchronous I/O, drivers, device objects | asynchronous I/O |
| Ex | pool, events | **no lock objects** (mutex, spinlock); relies on the non-preemptible kernel |
| Cm | boot config read; keys writable in memory | persistence |
| Se | user id, admin flag, owner/mode, tokens; file deny bits | **no kernel/user separation**: all code runs privileged |
| Ldr | PE32 load, imports by name, relocations | |

## ntdll

Every function in the requested list is exported. Limits:

* The Rtl heap has no lock.
* `RtlAnsiStringToUnicodeString` with allocation takes whole pages.
* `LdrLoadDll` loads a private copy each time: no reference count, no
  `DllMain`, the DLL may import only from `ntdll`, lookup by name only.
* File ACLs: `ICACLS` knows only `Everyone`, on the RAM disk, enforced when
  the operation happens.

## Known defects and limits

* The console has no foreground owner: two readers split the keystrokes.
* A thread killed inside a system call leaks the references it held.
* System calls do not check user pointers.
* DSP registers are not saved across thread switches.
* `DATE` and `TIME` cannot set the clock.
* EX-word directory listings show size 0 (opening a file reports the real size); installer metadata is not generated.
* NTOS's DLL tests (`STRESSEXEC`, `PAGERTEST`, `CHAINTEST`) are not ported.
* The NTOS tests run through `tests/ntos/shim.c`.
* No watchdog handling. After a bugcheck on a device, reset it.

## First things to try under clemu or on a device

1. `ver`, `mem`, `nttest`, `date /t`, `color 1f`, then `color`.
2. `ansitest`, then `tvdemo`: tap a menu, a calculator key, drag a title bar,
   close with Alt-X or the status line.
3. `shutdown`: the launcher and the host OS must still behave.
4. `dir H:\`, `type` a small file, `shutdown`, check the files from the OS.
5. Only then writes: `copy` to a new name on `H:`.

Send back the first screen that differs, and any trap line the emulator prints.

## 0.2.4
- CP400 touch: the 16th byte is read only after the stop has gone out (0.2.3
  started a 17th transfer, which panics clemu). Not re-run in an emulator.
- EX-word: synco after panel parameter writes; SH7305 takeover clears STBCR and
  restarts TMU0/KEYSC (both restored on return). None of these is a proven
  cause of the D6600 black screen.
- `make DIAG=1`: EX-word boot stage numbers on the panel (dist/exword-diag).
