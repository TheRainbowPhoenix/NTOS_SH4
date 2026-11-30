# NTOSH EX-word — flat _CONTENT SH4BE PE loader

The native Exword add-in is **ntos_sh.d01**, a gint-exword 528×320
D01. Exword transfer installs only files adjacent to the D01; it
**does not upload nested directories**, and requires DOS **8.3 names**
(8-character stem, dot, 3-character extension, max 12 total).

## Reference build and installation

The `exword` branch is the reference EX-word source and build branch.
Open [EX-word Actions](https://github.com/TheRainbowPhoenix/NTOS_SH4/actions/workflows/exword-d01.yml?query=branch%3Aexword)
and select the latest successful run on `exword`. Download exactly one of
`NTOSH-EXWORD-JA` (Japanese) or `NTOSH-EXWORD-CN` (Chinese).
Extract the ZIP as the NTOSH install folder, retaining its locale-specific
metadata. Transfer the flat package using the EX-word installer.
The short-lived `_internal-exword-payloads` artifact is CI-only, not an installer.

## Installed files

Both [Exword CI](../.github/workflows/exword-d01.yml) locales now ship one
flat set of PE modules beside the D01 in NTOSH/_CONTENT:

    NTOSH/_CONTENT/
      ntos_sh.d01
      HELLO.EXE
      HELLOCOR.EXE   (the compiled HELLOCORE.EXE)
      COREDLL.DLL
      XAMLUI.DLL
      SH4CC.EXE
      SHLINK.EXE
      ASMSH.EXE
      NTRT.OBJ
      TRY.C
      SH4CC.ARG
      SHLINK.ARG
      VMTEST.EXE      (adapted from payload/vmtest.c for Exword)
      UIXMOBIL.DLL   (the compiled UIXMOBILE.DLL)
      ...other SH4BE EXEs and DLLs, all 8.3 names

No SYSROOT or Windows/System32 folder is installed or searched. The file
picker boots in _CONTENT, with LEFT/RIGHT switching native disks, UP/DOWN
selecting across 16-entry pages, EXE launching, EXIT returning at root and
ACON or MENU quitting.

On native filesystems the launcher searches, in order of preference:

- \`\\drv0\NTOSH\_CONTENT\` or \`\\drv0\CASIO\NTOSH\_CONTENT\`
- \`\\crd0\CASIO\NTOSH\_CONTENT\` or \`\\crd0\NTOSH\_CONTENT\`

All DLL imports resolve in the **running EXE's own directory**, i.e.
the same flat _CONTENT directory. Names within WinCE PEs are unchanged;
for example \`UIXMOBILE.DLL\` maps to the deterministic 8.3 filename
\`UIXMOBIL.DLL\` at lookup. The Python packager and native runtime use
the same uppercase FNV-1a suffix. CI rejects collisions and checks that
all deployed PE bytes match the shared HH3 build output.

## Build

With the separate Exword toolchain installed, \`make exword\` compiles the
ordinary NTOS \`ntx\`/phone binaries, compiles the special Exword VMTEST
from the same test source, builds the native D01 and copies all EXE/DLL/
CPL files into both locale install packages. CI uses two job containers:
the normal Hollyhock-3 SH4BE compiler for the common PEs, and
fxsdk-exword/gint-exword for the D01.

The payload files are *not embedded* in the D01's 128 KiB image.
Both packages are checked for the complete SH4CC toolchain. Deliberate CP400
fault fixtures are excluded. The normal EX-word regression probes remain included.

## Writing files and SH4CC

Guest EXEs may create, write and delete files (NtosApi 13 and 19; open flags
`2` write, `6` write and create, as on HH3). Only plain files directly in the
content folder, never `*.d01`, `*.htm` or `*.cji` (`exword/write_guard.h`).
One file is open at a time, as before. This also lets COREDLL's `CreateFileW`,
`WriteFile` and `DeleteFileW` work there. **Not yet tried on hardware.**

[SH4CC](../sh4cc/README.md) uses this to compile, link and run C on the device.

## Advanced tests / VM

An existing CP400-oriented VMTEST reads NtosApi metadata from an unmapped
P0 address \`0x08100000\`, causing a **fatal Exword TLB miss**. The special
Exword VMTEST build instead receives the NtosApi function table via its
entrypoint. The native host implements indices 23, 38, 41–46 and 51–53
(reserve, commit, protect, query, release and committed-page count)
with a bounded **P1-backed physical page arena**. These APIs simulate
page permissions in software; read-only pages are *not* hardware-enforced.

The loader rejects recognizable CP400-only API-window references in
the executable before running it. It does not install CP400 P0 TLB entries,
take the firmware VBR, or promise that arbitrary WinCE guest faults are
recoverable. Unsupported guest MMU/protection use still requires a
proper Exword-owned MMU lease and exception handling.

The executable memory arena remains restricted to firmware profiles
with known safe experimental P1 addresses (XD-A8500 ROM32A and
XD-D6600 CY436 ROM32A). A generic host-owned executable allocator is
required before other ROMs can be supported safely. Always retest on
backed-up hardware; successful CI is not a device execution proof.

## XD-A8500 ROM32A MMU analysis

Source: uploaded ROM32A.BIN (33,554,432 bytes, SHA-256
`224df7b13ea27666f8ea5d24ab3a096784fddd0ab57961c61cce2b3e445cb7fc`) 
and its decompilation ROM32A.BIN.c. The three signature bytes in
`exword/profile.cpp` match this ROM exactly.

The ROM's `MMU_InitializeAddinAddressSpace` writes `MMUCR=0x104`
(disable and invalidate), installs translation handlers, resets the
add-in mappings, then enables with `MMUCR=0x101`. The firmware's
`MMU_InstallTLBEntry` sets `PTEH`/`PTEL`, ORs `0x110`, and executes
`LDTLB`. `MMU_HandleTranslationFault` dispatches:

- VAs below `0x70000000`: direct 8 MiB physical alias
  `0x10000000 | (VA & 0x007ff000)`, final PTEL `0x17c`.
  The CP400 `0x08100000` API window would map to **0x10100000**,
  not to NTOSH's NtosApi table.
- `0x70000000..0x73ffffff`: configured add-in primary mapping,
  final PTEL `0x15c` (**read-only**).
- `0x74000000..0x77ffffff`: configured add-in API mapping,
  final PTEL `0x17c` (**read/write**).
- Outside the configured ranges: firmware's non-returning
  `MMU_HaltOnTLBError` loop.

The ROM routes events `0x40/0x60/0x80` to the translation handler,
`0xa0/0xc0` to protection errors, and `0xe0/0x100` to address errors.
`OS_InstallExceptionHandler` modifies a shared dispatch table at
`0xfd800000` and returns the previous handler. This is evidence
of firmware-owned exception state, **not** a guest-private MMU lease.
`MMU_ConfigureAddinMappings` changes global window addresses and
flushes the TLB; invoking it while gint/NTOSH runs would invalidate
the active add-in mappings.

The read-only model and regression are `exword/rom32a_mmu.hpp` and
`tests/exword_rom_mmu_test.cpp`. `ROMDIAG.EXE` prints the real
MMUCR, VBR and SR without changing any hardware registers, then
waits for a keypress. It is the next useful diagnostic on an XD-A8500.

New physical-P1-safe test variants:

- `MMTEST.EXE`: 96-page resident P1 stress (not a UTLB eviction test).
- `MMROTEST.EXE`: PE-section rights query (metadata only, no true RO trap).
- `NATIVEVM.EXE`: NtAllocate/Protect/Free with checked writable guest pointers.
- `MMREUSE.EXE`, `MMSTRESS.EXE`: P1 decommit/recommit/zeroing and 500 cycles.

The CPU hardware does **not** enforce guest P1 page permissions.
Therefore these EX-word results are not equivalent to Hollyhock's
P0 TLB invalidation, protected store, or thread-fault tests.
`MMGUARD`, `KEXCEPT`, user-mode `KTHREAD`, arbitrary P0 faults
and actual multi-thread preemption remain disabled until a validated
Exword-owned exception/TLB scheme exists. The ROM source alone
cannot establish safe ownership of those resources.

## XD-A8500 hardware feedback: Exword browser and UI fixes

After testing the 88-file build on the actual XD-A8500, the safe
NTOS VM/Ob/Ex probes passed, but the first picker showed only 16 entries,
mixed in DLLs, and WinCE windows painted then immediately returned.
This was caused by incomplete platform input integration, not an MMU
fault: `GetMessageW` requires native `NtosApi[15]`, which the
Exword PE loader had left null.

The native add-in now provides a blocking keyboard/pen event service at
slot 15. The GUI bridges EX-word physical QWERTY to WinCE key codes and
`WM_CHAR`; Exword COREDLL/GDI reports a **528x320** landscape screen,
while the HH3 variant stays **320x528**. The standalone calculator has
a separate Exword landscape compilation from the same source file.

The picker enumerates only directories and `.EXE` files. Its internal
16-entry pages continue until all installed EXEs have been reached;
`UP/DOWN` traverse individual files, `PgUp/PgDn` (also
History/Zoom) change pages, and footer pen buttons offer PREV/NEXT.
After any EXE exits, an on-screen result overlay preserves the final
frame and shows the entire `RETURN 0x...` or detailed load failure;
EXE/EXIT acknowledges it and returns to the picker.

The loader accepts `.CPL` as a WinCE dependency (for
`CONTROL.EXE -> DEMO.CPL`), allows 16 dependent images (enough for
the 12-DLL STRESS chain), and tries a native case-correct directory
lookup before declaring a guest file or child process missing. File
errors report the actual missing module instead of mentioning SYSROOT.
The Exword packaging step verifies each PE import resolves to an
8.3 file in the flat install directory, before transfer.

These are cross-compiled/CI-tested changes; **the updated GUI, paging,
CPL imports, IOTEST, and PROCTEST must still be exercised on hardware**
before calling them fixed in the field. Application-specific phone
assets and unimplemented WinCE subsystems may still limit some EXEs.

## XD-A8500 hardware feedback: 2026-11-22 Exword canary/input/pager

On physical XD-A8500, `CALC.EXE` now executes, demonstrating the
profile-gated P1 loader is operational. Two native GUI canaries failed
only their original **ClassPad portrait coordinate expectations**:

- `DLGCHK.EXE` returned `0xBADF9104`: its modal bounds check used
  `right <= 320, bottom <= 528`, but the Exword is 528x320.
- `GWESCHK.EXE` returned `0xBADF8102`: its initial full-window bounds
  check required `0,0,320,528`.

Exword now compiles separate canary PEs with native 528x320 geometry,
160-pixel horizontal halves and 264-pixel vertical halves, keeping all
original HH3 portrait tests byte-for-byte unchanged.

The Exword physical QWERTY previously created both `WM_KEYDOWN` with
uppercase text and a synthetic `WM_CHAR` with lowercase text for every
key, duplicating input (e.g., `Tt`, two Backspaces). The Exword message
adapter now emits **one** `WM_CHAR` for printable keys and Backspace
and leaves navigation/Enter/Escape in `WM_KEYDOWN`. The Exword
calculator accepts the character message; HH3 keeps its existing
`TranslateMessage` behavior. A host regression compiles the actual
Exword COREDLL code and verifies input counts and native screen size.

The previous Exword `PAGERTEST.EXE` imported the original CP400
`PAGERSTRESS.DLL`, which directly dereferenced a ClassPad-only
`0x08100000` P0 NtosApi window and was unsafe on Exword. The loader's
P0-signature guard now also checks **DLL images**, not just EXEs.
The packaged Exword-only `PAGERTEST.EXE` passes its host API table
to a separately compiled Exword `PAGERSTRESS.DLL`, scans 80 resident
4-KiB P1 pages and returns **`0xE0000CA8`** when checks pass.
The normal HH3 `PAGERTEST` and real UTLB-fault tests are unchanged.
**This Exword test does not prove UTLB eviction, a hardware protection
fault, or installed firmware page mappings.**

The hardware 0x040 TLB-miss report had `PC=7000DB1E`,
`TEA=00000008`: the exact previous debug ELF maps the PC into
gint's native `keydev_unqueue_event` routine. That may indicate
bad native event-driver state; it is not enough evidence to ascribe
the fault exclusively to the pager's old P0 literal. Real-device
retesting remains necessary. Do not run unported `FAULTTEST` as
a hardware VBR test through this add-in.
