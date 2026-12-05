# Neptune GUI base (0.3.0)

An NT 3.5-looking user interface on the NT-like kernel, split the way NT splits it, but small. Everything here
compiles for the SH4 and for the host simulator; **only the host simulator was looked at** (screenshots in
`docs/screenshots/`). QEMU's r2d board has no display for our HAL: there the GUI programs link and the console flow
(`cc`, TC) was run, nothing was seen. Not run on a ClassPad or an EX-word.

## Layers

```
 program (WinMain, windows.h)             apps/winhello, apps/tc32, apps/progman
   user32 / gdi32 / ctl / menu / res / filedlg   (lib/w32, user mode)
        | one IOCTL, \??\WIN32K  (lib/w32/w32call.c; sdk/include/w32k.h = the "shadow service table")
   win32k.sys  (drivers/win32k.c + win32k/*.c, kernel mode)
        gdi.c   device contexts, clipping, pens/brushes, proportional NT 3.5 .FON fonts, text, shapes, bitmaps
        user.c  windows, classes, message queues, timers, input routing, paint, the tiling code
        wm.c    window-manager policy: wm_tile (default), wm_win31, wm_phone
   HalGetBoard() / InbvFrameBuffer()  (RGB565 boot video buffer; win32k owns it while a window exists)
```

## The screen, the keyboard and the console (0.2.10)

* **One keyboard.** The on-screen keyboard is the console's own (`osk.sys`, the one the DOS prompt uses). The 0.2.9
  OSK32 GUI keyboard is gone. It occupies the lower part of a portrait panel (about half of a ClassPad screen).
* **Work area.** `bootvid` knows how many pixels the keyboard takes (`InbvGetInfo().BottomReserve`). win32k's *work
  area* is the screen above it: drawing is clipped there (`w32_screen_h`), tiles and dialogs are laid out in it, and
  `GetSystemMetrics(SM_CXWORK/SM_CYWORK)` reports it. When the keyboard shows or hides (the AUDIO/LAYOUT key, or
  *Window > Keyboard* in TC32/PROGMAN = `TileCommand(TILE_KEYBOARD)`), `work_sync()` recomputes the metrics, re-tiles,
  moves popups that would be under the keyboard and repaints the strip that changed owner.
* **Input.** While win32k owns the screen it *grabs* the input queue (`IoGrabInput`): the console (cmd, TC) sleeps
  instead of stealing keys and touches from the GUI program. The grab is released with the last window.
* **Process exit.** `PsRegisterThreadExit`: win32k destroys the windows, timers and queue of a thread that ends
  (returns, crashes, is killed) and gives the screen back to the console. Before this a program that died with a
  window open left win32k owning the screen forever; that matches "the keyboard toggle still works but nothing else".

## Console window (0.3.1)

`CONHOST.EXE` (apps/conhost) is the "cmd.exe window". It creates a virtual console in `condrv.sys`
(`IOCTL_CONSOLE_HOST_CREATE`, a grid of character+attribute cells), starts a console program as its child, polls the
grid (`HOST_GET`, a version number says if it changed) and feeds keys (`HOST_KEY`). `condrv` routes by process: a
caller that is a descendant of a host writes to its grid, line-edits with the same editor as the real console,
reads its keys from the host and uses the same full-screen calls (`WRITE_CELLS`, `READ_EVENT`, cursor, colour), so
TC, conio programs and `cmd.exe` run unchanged. When the host process goes (closed, killed) the programs go too.
`WinExec` decides by the PE `Subsystem` field: 9 GUI (shlink and elf2ntx set it when the program has `WinMain`), 3 console.

## Tiled window manager (`wm_tile`, default)

Portrait: two cells, top and bottom. Landscape: left and right. A window may also be *full* (both cells) or in the
*background* (not shown, state kept). New window: splits; with both cells busy it replaces the active cell and the
replaced one goes to the background; closing brings the latest background window back. `TileCommand(TILE_SWAP)`
exchanges the cells, `TILE_RESIZE` toggles the active window between its cell and full. No dragging. Only dialogs
and message boxes (popups) leave the tiles: `DialogRect(&r, 25|35|55|60|75|95, DLG_TOP|CENTER|BOTTOM)` gives the
GUIDialog-style rectangle (screen height * pct / 100 - 6, full width) inside the work area.

## Controls, resources, dialogs

* BUTTON, STATIC, single-line EDIT are real. LISTBOX, SCROLLBAR and COMBOBOX are still stubs.
* **File browser** `FileDialog(owner, title, path, max, "*.c;*.h", save)` (lib/w32/filedlg.c): directory line, list of
  `..`, `[dirs]` and files (directories first), name field, OK/Cancel, ^ v paging; a tap selects, a tap on the
  selected row opens it. TC32's Open and Save as use it. Directory listing is `findfirst/findnext`.
* **Resources** are compiled by `RC.EXE` (menus, dialogs, strings, icons) into C tables that are linked into the
  program (not a PE `.rsrc` section); programs call `rc_init()`.
* Command lines are limited to 127 characters by the kernel. TC, TC32 pass tool arguments in a response file
  (`@file`), and `spawnv` fails with E2BIG instead of cutting an argument in two.

## What is real and what is a stub

| Part | State |
|---|---|
| GDI subset: DCs, clipping, pens/brushes, NT 3.5 proportional fonts, text, lines, rects, ellipse, polygon, bitmaps, ROP2 | implemented, drawn in the simulator |
| Windows, classes, z-order, focus, capture, timers, update regions, `WM_PAINT` coalescing, partial (dirty-rect) flush | implemented |
| Menu bar + one drop-down level, MessageBox, DialogBox from resources, FileDialog | implemented |
| LISTBOX / SCROLLBAR / COMBOBOX controls, accelerators, sub-menus, cursors | not done |
| Cross-thread `SendMessage` reply | not done |
| Anything on real hardware | **not run** |

## Try it

* Host: `make sim && build/neptune-sim build/sim/NEPTUNE.IMG sim/demo-ui.txt out/` (`tools/ppm2png.py` converts the shots).
* Device image: `\TC\BIN\PROGMAN.EXE`, `\TC\BIN\TC32.EXE`, `\TC\EXAMPLES\WIN\WINHELLO.EXE` (build it with `cc winhello`).
* Your own program: `#include <windows.h>`, `WinMain`, a `.rc` next to it; `cc name` or TC/TC32 *Make* does the rest.
