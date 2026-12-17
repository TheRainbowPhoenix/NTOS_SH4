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
