# EX-word storage-backed compiler

NEPTUNE.IMG contains the OS, boot drivers and small built-in applications, not
the compiler tree. The CN and JP transfer packages place TCPACK.IMG and the
native compiler/editor binaries beside NEPTUNE.IMG in the flat add-in folder.
Run H:\SH4CC.EXE or H:\TC.EXE directly, or use the existing C:\TC\BIN paths.
The C:\TC tree is a virtual directory over H:, with SDK headers, linker objects
and examples read in small chunks from TCPACK.IMG. No whole pack is read at boot.
Files modified through C:\TC are copied on write to the RAM filesystem;
those changes are temporary. Keep the pack and its binaries together.
TCPACK.IMG cannot be changed through the firmware bridge.

The synthetic ExQlem harness embeds the external files outside the guest
OS arena (simulated firmware storage). The same RAM filesystem and PE loader
are used as on the physical firmware path. This tests memory consumption
inside the OS arena; it is not a stock D01 launch.

Disk-backed executable demand faults or swap are not enabled: firmware calls
restore the host's interrupt vectors, MMU and stack, which is not safe inside
the current UTLB refill exception handler. The existing demand-zero BSS
remains enabled. A future fault worker must run in a schedulable context.

## PE image streaming

The kernel reads a single 4 KiB header page, reserves the image's virtual range,
commits file-filled pages, then reads each section to its final destination.
The header page is freed and the file object closed before the child executes.
This eliminates the whole-EXE scratch allocation, including for nested CC →
SH4CC/SHLINK launches. BSS remains demand-zero. This is section streaming,
not storage-backed fault-time paging or a swap file.

## Transfer filename compatibility

The EX-word host bridge resolves flat read paths case-insensitively when an
exact open fails, including TCPACK.IMG. TC and CC's shared native runtime
retries H: for both missing-file and missing-directory statuses; real load
errors are preserved. Copy the complete matching JP/CN package, including
TCPACK.IMG: executable fallback alone cannot supply headers and runtime objects.

The adaptive D01 uses ROM fingerprints to select physical SDRAM limits:
8 MiB for A8500 and 16 MiB for D6600. The boot screen shows the chosen OS
arena; 2 MiB fallback can boot with less working RAM than the full 3 MiB.
The stock-firmware A8500 candidate is experimental until confirmed on
hardware; no larger span is assumed merely from the physical capacity.
