# Neptune GUI base (0.2.8)

A Windows 3.1-looking user interface on the NT-like kernel, split the way NT splits it, but small. Everything
here compiles for the SH4 and for the host simulator; **only the host simulator was looked at** (screenshots
in `docs/screenshots/`). QEMU's r2d board has no display for our HAL, so there the programs ran but nothing could
be seen. Not run on a ClassPad or an EX-word.

## Layers

```
 program (WinMain, windows.h)             apps/winhello, BC45 WHELLO.CPP
   user32 / gdi32  (lib/w32, user mode)   window procedures, DefWindowProc, controls, menus, MessageBox
        | one IOCTL, \??\WIN32K  (lib/w32/w32call.c; sdk/include/w32k.h = the "shadow service table")
   win32k.sys  (drivers/win32k.c + win32k/*.c, kernel mode)
        gdi.c   device contexts, regions/clipping, pens/brushes/fonts, text, lines, shapes, bitmaps
        user.c  windows, classes, message queues, timers, input routing, focus/capture, paint (update regions)
        wm.c    window-manager policy: where the caption/frame/menu/scroll areas of a window are
   HalGetBoard() / InbvFrameBuffer()  (the boot video RGB565 buffer; win32k owns it while a window exists)
```

* **Why one IOCTL:** NT has a second system-call table (`NtUser*`, `NtGdi*`) for win32k. Neptune has one trap, so the
  service number travels as data: `W32_CALL { Service, Result, Arg[8] }`. Adding a service is one enum entry and one
  `case`. Services are `W32_*` in `sdk/include/w32k.h`; 100 are defined.
* **Where code runs:** window procedures run in the program (user32). The kernel keeps their addresses and queues
  messages; `SendMessage` to a window of the same thread is a direct call, to another thread it is posted (no
  synchronous cross-thread reply yet).
* **Non-client area:** win32k only computes the rectangles (`W32_GetWindowInfo`: caption, system box, min/max boxes,
  menu bar, scroll bars, client); user32 draws them (`w32_nc_paint`) so a different look is a library change.
* **Menus** live in user32 (`menu.c`); win32k only knows that a top-level window has a menu (its id is non-zero) and
  reserves the bar.
* **Screen size varies** (EX-word landscape 528x320, ClassPad portrait 320x528): nothing is hard-coded; programs ask
  `GetSystemMetrics`. `MessageBox` sizes itself from the text and the screen.

## Window-manager policy (`win32k/wm.c`)

`WmPolicy` is a table of functions (metrics, placement, client area, layout, hit test, zoom, arrange).

* `wm_win31` (active): overlapped windows with a thick frame, caption, system box, minimise/maximise boxes, menu
  bar; windows can be moved and sized by dragging (user32 tracks the drag with mouse capture).
* `wm_phone` (**stub, selectable with `SetWindowPolicy(W32_POLICY_PHONE)`, not exercised**): the stricter later policy
  from the plan: every top-level window fills the screen or half of it, no dragging, dialogs small and fixed.

## What is real and what is a stub

| Part | State |
|---|---|
| GDI: DCs, clipping, solid/hollow brushes, pens, stock objects, fixed font text, lines, rectangles, round rects, ellipse, polygon, bitmaps, ROP2 | implemented, drawn in the simulator |
| Windows, classes, z-order, focus, capture, timers, update regions, `WM_PAINT` coalescing | implemented |
| BUTTON (push, default, check, radio, group), STATIC | implemented |
| EDIT, LISTBOX, SCROLLBAR, COMBOBOX | **stubs**: they draw a white box and take focus |
| Menu bar + one drop-down level, `WM_COMMAND`, keyboard Up/Down/Enter/Esc in a popup | implemented (no accelerators, no sub-sub-menus, no `TrackPopupMenu`) |
| `MessageBox` (OK, OK/Cancel, Yes/No, Yes/No/Cancel) | implemented, modal loop |
| Dialog boxes from resources (`DialogBox`), common dialogs, resources/icons/cursors | **not started** |
| Minimise | button drawn, does nothing (no icons or task bar) |
| `SetTextAlign`, `LineDDA` | `LineDDA` works; text alignment is stored but `TextOut` ignores it |
| Real fonts | one built-in fixed font |
| Cross-thread `SendMessage` reply, multiple processes sharing one desktop | not done |
| Cursor drawing | none |

## Mapping to the 1604 (Redstone) layout

Redstone splits the Windows subsystem into `win32kbase` (common), `win32kfull` (desktop) and `win32kmin` (the
OneCore/phone subset) behind `win32k.sys`. Here the same split is a convention inside one driver:
`gdi.c` + the generic part of `user.c` are "base", `wm_win31` is "full", `wm_phone` is "min". Nothing forces the split
yet; it keeps the later removal of dragging and overlapping windows to a policy swap.

## Try it

* Host: `make sim && build/neptune-sim build/sim/NEPTUNE.IMG sim/demo-win.txt out/ && python3 tools/ppm2png.py out/*.ppm`
* On a device image (CP400/QEMU): `\TC\EXAMPLES\WIN\WINHELLO.EXE` (built by sh4cc from `apps/winhello`).
* Your own program: `#include <windows.h>`, `WinMain`; link `\TC\LIB\WINRT.RSP` objects.
