# EX-word native compiler RAM profiles

The production installer still detects the two exact ROM revisions and ships
the same lean TC image for CN and JP. The physical A8500 arena is not
established by these tests: the shipping D01 assumes 0x8c700000..0x8ca00000,
which crosses the 8 MiB boundary. Do not deploy a guessed replacement arena.
The older ExQlem machine hardcodes 16 MiB SDRAM; setting -m alone does not
restrict it. CI builds the known pythonextra emulator source with a one-line
mapping change and verifies the actual address range with info mtree.

The synthetic host test uses real SH7305 peripherals and native guest
execution, but a disposable in-memory fake firmware filesystem. Both use a
3 MiB OS arena for a controlled comparison. The A8500 test relocates the arena
to 0x8c400000..0x8c700000, the harness below it, and the input/evidence
mailbox to 0xac7f0000. The D6600 uses 0x8c800000..0x8cb00000 with its harness
above it. These are test-only placements, never used for production installers.

The image check verifies eight console tools as SH4BE PE and the C runtime
response file. The guest compiles a fresh source, links an EXE, runs it,
and writes an arithmetic result through H:. CC independently repeats the
pipeline with a distinct source and output. TC is launched with a source and
exited with Ctrl-X. Native exit codes, actual guest-written results, memory
map, managed memory and low-water mark, screenshots and logs are retained.

The separate ROM inventory checks both exact production signatures against
the pinned exword-yamero-win.zip fixture. It does not claim that a ROM is
bootable, that a stock D01 has executed, or that the synthetic arena is safe
on hardware. The CI-built emulator is a source-derived variant, not the
unmodified uploaded binary. The regional package format is unchanged.
