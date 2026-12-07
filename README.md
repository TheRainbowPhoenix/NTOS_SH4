# Neptune OS 0.3.2

A small NT-shaped operating system prototype for SH4A calculators and
dictionaries: one `NTKRNL.BIN`, loadable `.sys` drivers, `ntdll.dll`,
`smss.exe` and `cmd.exe`, started by the Neptune Boot Manager.

It boots in QEMU and in a host simulator. The ClassPad and EX-word loaders
have been run in QEMU against fake host firmware.
**Nothing here has run on real hardware.** Read `docs/STATUS.md` first.

## Build

    apt install gcc-sh4-linux-gnu qemu-system-misc make python3
    make               # everything below, in build/
    make run           # QEMU; the console is this terminal
    make test          # file-handle gate with injected host failures (host cc)
    make loader-tests  # build/test-hh3.bin, build/test-exword.bin for QEMU
    make shots         # simulator screenshots in build/shots/

| Output | For |
|---|---|
| `neptune.hh3` + `NEPTUNE.IMG` | fx-CP400, HollyHock 3 custom launcher |
| `neptune.d01` (`ntos_sh.d01`) + `exword/NEPTUNE.IMG` | EX-word XD-A8500 / XD-D6600 add-in (the small image) |
| `UPDADN2.BIN` | EX-word, no firmware underneath, RAM only |
| `qemu.bin` | `qemu-system-sh4eb -M r2d -cpu sh7785` |

QEMU's serial FIFO holds 16 bytes: type, do not paste long lines.

## Install

**Back up the device first.** Keep a way to reset it: a bugcheck does not
return to the host.

### fx-CP400 (hh3)

Copy to the calculator's storage memory:

    \fls0\neptune.hh3            (where your launcher looks for programs)
    \fls0\Neptune\NEPTUNE.IMG   (build/hh3/NEPTUNE.IMG, the lean 3.0 MB image; the loader reads at most half of its 6 MiB region)
    \fls0\Neptune\*             (optional: the content of build/hh3/Neptune/, found on H:)

Start it from the launcher. `SHUTDOWN` returns to the launcher. Inside Neptune,
drive `H:` is `\fls0\Neptune`, subfolders included.
OS symbols come from HollyHock 3's environment; the fallback table is only for
OS 02.01.7002 (build 2023.0209.1500). On anything else it exits untouched.

### EX-word (d01)

Use the small image, `build/exword/NEPTUNE.IMG`: the full one does not leave
room for programs. It includes `tvdemo` and the touch mini keyboard, but not
the NTOS test programs: for `nttest`, copy the `.exe` files from
`build/exword/` next to `NEPTUNE.IMG` (they are found on `H:`).

All files flat, in the add-in's `_CONTENT` folder. The loader looks for
`NEPTUNE.IMG` in `\\drv0` and `\\crd0`, with and without `CASIO\`, under
`NEPTU\_CONTENT`, then `NTOSH\_CONTENT`.

This build does **not** generate the add-in's installer metadata. The shortest
route is to reuse an installed NTOS_SH4 add-in:

1. Keep a copy of its `ntos_sh.d01`.
2. Replace it with `build/ntos_sh.d01` (Neptune under the `ntosh` module name).
3. Put `NEPTUNE.IMG` beside it.

Only the two ROM revisions NTOS_SH4 fingerprints are accepted; any other one
gets a message and no changes. `SHUTDOWN` returns to the dictionary. Drive `H:`
is that `_CONTENT` folder, flat.

While loading, the screen shows numbered steps 1 to 6. If it stops, the last
number says where. A completely black screen with no text means the add-in's
own code never drew; please report either.

**Keys.** Letters, SHIFT, DEL, EXE (Enter), arrows, HISTORY (up), PAGE keys,
EXIT (Esc), ZOOM (space), JUMP (Tab), F1-F7, F8 (F10). ALPHA with Q-P gives
digits (with SHIFT, their symbols), ALPHA+A a dot (with SHIFT, a colon).
**AUDIO** (or LAYOUT) shows and hides the touch keyboard: two pages of digits
and symbols, Space, Tab, Esc, Del, Enter. There is no Alt key: leave `tvdemo`
through F8, File, Exit, or tap `Alt-X` on its status line.

### UPDADN2.BIN

A bare boot with no file bridge and no `H:`. Built for the A8500 by default
(`-DEXWORD_BOARD=...`). It writes no flash itself; the updater that loads it
might, so treat it as the riskiest of the three.

### Looking inside NEPTUNE.IMG

    python3 tools/lsimage.py NEPTUNE.IMG          list what is inside
    python3 tools/lsimage.py NEPTUNE.IMG folder   unpack it

Works on Windows too; no packages needed.

## At the prompt

    help  ver  mem  ps  drivers  dir  type  copy  del  selftest
    nttest          the NTOS test programs, with their expected results
    dir H:\         the host's files
    color fc        light red on bright white (color /? for the table)
    mode font=10    console font: 8, 10 or 12 pixels high
    date /t, time /t   from the SH7305 RTC (read only)
    icacls C:\f /deny Everyone:W     also /grant, /reset (RAM disk files)
    fsutil fsinfo   survey of the flash file system (ClassPad)
    tvdemo          text-mode desktop: menus, windows, touch
    ansitest        ANSI colours and code page 437
    shutdown        back to the host

## Console programs

`<conio.h>` (`sdk/conio/`) is Borland's text-mode API: `clrscr`, `gotoxy`,
`textcolor`, `textbackground`, `window`, `puttext`, `gettext`, `getch`,
`kbhit`, `cputs`, `cprintf`, plus `con_event` for touch/pointer events.
The console also takes ANSI escapes. Examples: `apps/tvdemo`, `apps/ansitest`.

Built by `make` with gcc, or with SH4CC through the BCC-style front end:

    SH4CC=/path/to/folder-with-sh4cc python3 tools/bcc.py -nout apps/tvdemo/tvdemo.c

SH4CC is a C subset: no float, unions, struct by value or function macros.

A tap is a click: the console reports pointer down, drag and up in character
cells. That works on the ClassPad panel and in the simulator; in QEMU use a
terminal with xterm mouse reporting. The EX-word panel code is a port of
gint's driver and has not run on a device.

On-screen keyboard: the top strip has Esc, Tab, Ctrl, Home, End and a switch
(`<I>` / `abc`) to text editing mode: arrows, Select, Select all, Copy, Paste,
delete, line start and end. Tab completes commands and file names.

## File handles

Neptune never holds a host file open. Every request is open, transfer, close
(`host/gate.c`). A close that fails stops all further host I/O. Add-ins,
`.hh3` files and `NEPTUNE.IMG` cannot be written through `H:`.

## Java (0.3.1)

`JAVA.EXE` (a bytecode interpreter with a Java class library) and `SH4JC.EXE` (a Java 1.3-1.7 source compiler that
writes class files) live in `sh4cc/java`. **They are built by the host's cross `gcc` (`sh4-linux-gnu-gcc`, big-endian),
not by SH4CC**, because speed matters more there: `make -C sh4cc gcc-java` (`sh4cc/gcc-java.mk`; the runtime pieces in
`lib/jrt`: compiler-rt integer and soft-double builtins, an OpenLibm subset, the freestanding headers and the
`printf` glue). They are 3-10x faster than the SH4CC builds, which are still produced as `SH4JVM.EXE` / `SH4JCC.EXE`
and serve as a large test program for SH4CC. Without a cross gcc `make neptune-tools` falls back to the SH4CC builds.
Both also build with the host `cc` (`make -C sh4cc build/sh4jvm build/sh4jc`, tests: `make -C sh4cc java-test`).
The class library (`java/lib/src`, compiled by `javac --release 8`) now has most of `java.util` (collections in
JDK iteration order, `Scanner`, `Random`, `Arrays`, `Collections` ...) and `java.io` (streams, readers, writers,
`File`, `PrintWriter`), checked against a real JDK. On the device `cc -r Foo.java` (or a `.PRJ`) compiles and runs; TC,
TC32 and **JB32** call `CC.EXE`. Lambdas, records and `var` are not supported (clean error). The fx-CP400's BTU is not
used. See `sh4cc/java/README.md` and `docs/STATUS.md`.

### java.net, java.nio, reflection, regex, processes, big numbers (0.3.2)

The library now has `java.nio` (buffers, `Charset`, `java.nio.file.Files/Path/Paths`), `java.util.regex`, reflection
(`Class`, `Method`, `Field`, `Constructor`), `ProcessBuilder`/`Process` (several programs at once through the kernel's
process manager), `BigInteger`/`BigDecimal` (pure Java) and **`java.net`**: `InetAddress`, `URI`, `URL`, `Socket`,
`ServerSocket`, `DatagramSocket`, `HttpURLConnection` (plain HTTP), `URLEncoder/URLDecoder`. HTTPS, `SocketChannel`
and `Proxy` are stubs that throw `UnsupportedOperationException`. The classes are one archive, `\TC\JAVA\RT.PAK`.

The sockets sit on the kernel: **`net.sys`** (`\??\NET`, `drivers/net.c`, stack in `drivers/net/netstack.c`: IPv4,
ICMP echo, UDP, TCP, DNS client, PPP with LCP and IPCP over a serial link (no authentication: run `pppd noauth`), HDLC framing, loopback). One IOCTL,
`IOCTL_NET_CALL` with a `NET_CALL` (`neptuneio.h`), non-blocking; the Java side builds timeouts on top. The link is a
second UART or a USB CDC-ACM serial port, as the ClassPad firmware's PPP and Telnet did, reached through
`HalLinkPresent/Putc/Getc`. **No board sets `LinkBase` yet, so on a device only loopback (127.x) works**; the PPP side
is tested against an in-process peer on the PC (`tests/net_test.c`) and the Windows direct-cable handshake
(CLIENT / CLIENTSERVER) is answered. `NET.EXE` (`\TC\BIN`): `net`, `net config IP PEER DNS`, `net resolve HOST`,
`net ping HOST`, `net get HOST/PATH`. The simulator can attach a real serial device with `NEPTUNE_LINK=/dev/...`.

## Console window (0.3.1)

A program with the console subsystem (PE header `Subsystem` 3; GUI programs, which have `WinMain`, are 9) no longer
takes the screen from the window system. `WinExec` (the Program Manager, TC32's Run) starts it inside
`\TC\BIN\CONHOST.EXE`, a GUI program that owns a *virtual console* of `condrv.sys` (a grid of character cells; every
console call of its descendants goes there) and draws it in a window with the on-screen keyboard as input. `CMD` in
the Program Manager is CONHOST with no program: the Command Prompt in a window. Closing the window, its Break menu
item, Ctrl+C, Shift+Clear and the soft reboot (Shift+EXE+Clear: ends everything, `smss` starts a fresh shell) all end
what runs inside. Only the pieces that run without a display (QEMU `VCTEST`, the driver) were seen working.

## GUI (0.3.0)

NT 3.5-style windows with proportional fonts, a tiled window manager (two cells, swap, full screen), resources
(`RC.EXE`), a file browser, TC32 (GDI editor) and PROGMAN (launcher). The GUI shares the console's on-screen keyboard:
windows and dialogs stay above it. Only the simulator was looked at; see `docs/GUI.md` and `docs/STATUS.md`.

## Windows 3.1-style GUI (0.2.8, the base the above grew from)

`win32k.sys` (GDI engine, window manager, message queues) plus `user32`/`gdi32` client libraries give programs a
`WinMain`/`windows.h` interface with captioned, framed windows, a menu bar, push buttons, check boxes, timers and
`MessageBox`. Run `\TC\EXAMPLES\WIN\WINHELLO.EXE` on the CP400/QEMU image; `make shots` writes simulator
screenshots to `build/shots-win/`. It is a base: EDIT/LISTBOX/SCROLLBAR/COMBOBOX are stubs and only the simulator
was ever looked at. `docs/GUI.md` has the layers and the stub list.

## Layout

| Path | Contents |
|---|---|
| `boot/ntldr/` | boot manager, PE loading, one directory per stage0 |
| `host/` | world switch (host MMU/vectors) and the file gate |
| `ntoskrnl/` | `ke mm ob io ps ex cm se alpc ldr init` |
| `hal/` | `boards.c` (all per-model facts), `sh/`, `bootvid/` |
| `drivers/` | one file per `.sys` |
| `apps/`, `lib/conio/`, `sdk/conio/` | console programs and conio |
| `dll/ntdll/`, `base/` | system-call stubs, `smss`, `cmd`, `nttest` |
| `tests/` | NTOS test programs, gate test, loader harnesses |
| `sdk/include/` | NT types, `ntapi.h`, `ddk.h`, `hostfs.h`, `syscalls.def` |
| `config/SYSTEM` | which drivers load on which board |
| `tools/` | image, PE and font builders, `bcc.py`, `lsimage.py` |
| `sim/` | host HAL, so the same kernel runs on a PC |

## Add a driver

1. `drivers/foo.c` with `DRIVER_ENTRY(foo)`; use only `sdk/include/ddk.h`.
2. Add `foo` to `DRIVERS` in the Makefile (and to `sim/main.c` to simulate it).
3. Add `[Services\foo]` with `Boards=` to `config/SYSTEM`.

A new kernel function for drivers goes in `sdk/include/kernel_exports.def`.
A new system call is one line at the end of `sdk/include/syscalls.def`.

## Add a board

A row in `hal/boards.c`, an id in `sdk/include/loader.h`, a tag in
`config/SYSTEM`, and a stage0 that fills a `BOOT_REQUEST` and calls
`NtldrBoot`, or `HostBoot` if a system stays resident underneath.

## Programming on the device (0.2.6+)

The CP400/QEMU image carries a C toolchain under `C:\TC`: `tc file.c` is a Turbo C-style editor (F10 menus, F9 make,
F8 run; touch works), `cc -r name` compiles, links and runs, and `sh4cc`, `shlink`, `asmsh` are on the command path.
Examples are in `\TC\EXAMPLES`. Details: `sh4cc/README.md`. The EX-word image does not carry it (no room).
