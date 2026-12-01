# Origins

| What | From | Terms |
|---|---|---|
| `hal/bootvid/font8x16.h` | [Spleen 8x16](https://github.com/fcambus/spleen), Frederic Cambus, converted by `tools/mkfont.py` | BSD 2-Clause, `third_party/SPLEEN-LICENSE` |
| `tools/elf2ntx.py` (plus `--entry`) | NTOS_SH4 | Unlicense |
| touch keyboard layout in `drivers/osk.c` | NTOS_SH4 `payload/wince/nt_touchkb.h` | Unlicense |
| UPDADN2 header, EX-word LCD sequence and key positions | the EX-word UPDADN2 key tester | same owner |
| ClassPad register addresses, key positions, panel notes; hh3 entry sequence, metadata and OS symbol resolution | [wince-classpad](https://github.com/KaraRyougi/wince-classpad) | reuse permitted by the owner of this project |
| `tests/ntos/*.c` (13 test programs, unmodified) and `ntapi_caps.h`, `tools/check_hh3.py` | NTOS_SH4 | Unlicense |
| EX-word ROM fingerprints, memory arenas, install layout | NTOS_SH4 `exword` branch, after Edelweiss | same owner / see that repo |
| EX-word system-call ABI and add-in layout | gint-exword, fxsdk-exword | facts; the header bytes match `elf2d01`'s output format |

No ReactOS, NeptuneOS or FreeDOS code is included. NT API names are used for
compatibility of shape.
| `drivers/keyfont.h` (keyboard key caps) and `third_party/Px437_IBM_XGA-AI_12x20.ttf` | "IBM XGA-AI 12x20" from [The Ultimate Oldschool PC Font Pack](https://int10h.org/oldschool-pc-fonts/) v2.2 by VileR, converted by `tools/mkkeyfont.py` | CC BY-SA 4.0, `third_party/INT10H-LICENSE.TXT`: keep this attribution; the converted header stays under the same licence |

## Fonts supplied by the project owner

| What | From | Terms |
|---|---|---|
| `hal/bootvid/confont.h` (console, 8x12 / 8x10 / 8x8) | `VGAOEM.FON`, `oem10.fon`, `oem08.fon`, converted by `tools/mkconfont.py` | Microsoft/Bitstream designs. User-supplied, **not freely redistributable**. Replace before publishing a build or this header. |
| `drivers/uifont.h` (touch keyboard word labels) | the regular face in `neptune_ui_data.inc` (neptune_pixel_ui v4), converted by `tools/mkuifont.py` | Screenshot-derived glyphs with fallbacks adapted from lou's FontStruction MS Sans Serif faces (via [98.css](https://github.com/jdan/98.css)), CC BY-SA 3.0: keep this attribution. See also the pack's own notes. |

`font8x16.h` (Spleen) is still used for the EX-word `.d01` loader's own messages.

The flash cluster notes in `drivers/fugue.c` come from the `fygue` add-in's
source; no code was copied. `tools/bcc.py` calls SH4CC, which is not included.
`sdk/conio/conio.h` follows the names of Borland's API; the code is new.
