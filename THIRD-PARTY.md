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

## 0.2.6 additions

* `drivers/fugue_map.h`, `tools/mkfugue.py`: the Fugue flash geometry and record format come from wince-classpad
  (read-only reimplementation; the user's supplied copy).
* `sh4cc/neptune/examples/borland/*`: Borland Turbo C++ 1.01 sample sources, unmodified, from the TurboCPP4Linux
  collection the user supplied. Borland's copyright; included only to demonstrate source compatibility.
  Remove the folder if redistribution is a concern: nothing else depends on it.
* IBM XGA-AI 12x20 key font: int10h Oldschool PC Font Pack v2.2, CC BY-SA 4.0 (as in 0.2.5).

## 0.2.9 / 0.2.10

* `win32k/winfont.h` is generated (`tools/mkwinfon.py`) from the Windows NT 3.5 `.FON` bitmap fonts in the NT 3.5
  source drop supplied by the project owner. Microsoft's, not freely redistributable: remove the generated header
  (the code falls back to the built-in console font) before publishing.
* The Windows NT 3.5 / BRC32 / BRCC32 / BRCWIN files were only read as references for the resource compiler
  (`sh4cc/neptune/tc/RC.C` is new code, not derived from them).

## 0.2.8

* `sh4cc/neptune/examples/borland/WHELLO/WHELLO.CPP` is Borland International's sample from Borland C++ 4.5, supplied
  by the project owner, unmodified; kept only to show that sh4cpp takes it as shipped. Borland's, not freely
  redistributable: remove before publishing.
* `sh4cc/neptune/examples/borland/TCALC/*` is Borland's Turbo C++ calculator sample (TurboCPP4Linux collection), same terms.
* `sdk/include/windows.h`, `winconst.h`: written for Neptune with Win16/Win32 names and values (facts about the API);
  no Microsoft headers were copied. `win32k/`, `lib/w32/` are new code. The Windows 3.1 look (colours, caption,
  3D button shading) follows the published appearance. WinCE, OpenNT, ReactOS and the seL4 NeptuneOS were consulted
  as references for structure only.

## lib/jrt (0.3.1: runtime for the gcc-built JAVA.EXE and SH4JC.EXE)

* `lib/jrt/crt/`: integer and soft-float builtins from LLVM compiler-rt (`llvm-project`, `compiler-rt/lib/builtins`),
  Apache License v2.0 with LLVM Exceptions (SPDX in each file header).
* `lib/jrt/openlibm/`: a subset of OpenLibm (fdlibm / FreeBSD msun derived code): MIT, BSD-2 and the original Sun
  fdlibm notice; see `lib/jrt/openlibm/LICENSE.md`. Supplied by the project owner.

## 0.3.2 additions

* `drivers/net/netstack.c`, `drivers/net.c`, `sh4cc/java/vm/jnet.c` and the `java.net`, `java.nio`, `java.util.regex`
  and reflection library sources are new code written for this project (the PPP/TCP/IP behaviour follows RFC 791,
  792, 768, 793, 1034, 1661, 1332, 1334 and 1662; wince-classpad was read for the link design only). The Java class
  and method names follow the public JDK API; no JDK source was copied.
