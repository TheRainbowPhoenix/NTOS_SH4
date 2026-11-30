# SH4CC PC versus GCC, SHC and SHCL

All nine sources are in `cases/`. The Windows x64 SH4CC, GCC, SHC and SHCL were run against the same source hashes; outputs were executed in RUK and the externally read `observed[]` array was checked against independent Python known answers. PC SH4CC passed 9/9, GCC passed 90/90, SHC passed 9/9, and SHCL passed 7/9, produced a wrong CRC value and could not execute division because its runtime imports were unavailable. SHCL was tested little-endian; the other targets are big-endian.

GCC is Debian 8.3.0-2 cross GCC, `-mb -m4a-nofpu -ffreestanding -fno-builtin -fwrapv -fno-pie -no-pie -nostdlib -static`. LTO is full link-time `-flto` on each single translation unit; `observed` is kept live via linker `-u observed`. GCC division uses the GCC 8.3 `lib1funcs.S` `L_div_table` runtime compiled in big-endian mode. Program entry is `main` and no C library is linked. RUK `cpu.step()` dispatches are not hardware cycles; delay-slot instructions can be counted in the same step.

Code sizes are executable bytes: PC SH4CC and vendors use object executable sections; GCC uses linked executable sections including needed runtime helpers, as LTO code is finalized at link. Vendor objects include literal pools and padding; SHC division grows from 168 bytes in the object to 656 bytes when its runtime is linked. The GCC division helper contributes substantially to its linked size (unless the compiler optimizes the calls away). These differing boundaries limit comparisons, especially for division.

## Code bytes

| Case | SH4CC | GCC O0 | GCC O1 | GCC O2 | GCC O3 | GCC Os | GCC O2 LTO | SHC O1 | SHCL O1 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| arc4 | 468 | 792 | 304 | 308 | 624 | 292 | 308 | 280 | 328 |
| crc32 | 96 | 244 | 72 | 68 | 140 | 64 | 68 | 80 | 84 wrong |
| division | 436 | 1380 | 1204 | 1216 | 168 | 1208 | 1216 | 168* | 200 unverified |
| matrix | 296 | 684 | 224 | 252 | 1008 | 220 | 252 | 228 | 260 |
| md5 | 1728 | 2384 | 1284 | 1232 | 1244 | 1148 | 1124 | 1204 | 1192 |
| prng_mix | 132 | 328 | 112 | 140 | 140 | 124 | 84 | 108 | 116 |
| quicksort | 360 | 728 | 280 | 312 | 436 | 232 | 312 | 240 | 280 |
| sha256 | 1592 | 2052 | 1036 | 1028 | 1228 | 1020 | 956 | 1052 | 1060 |
| sieve | 144 | 324 | 124 | 128 | 128 | 108 | 128 | 148 | 118 |

* SHC division object excludes its helper. GCC division numbers include the linked helper. GCC O3 constant-folds the division test; its output is validated for these fixed inputs but is not evidence of general division throughput.

## RUK steps

| Case | SH4CC | GCC O0 | GCC O1 | GCC O2 | GCC O3 | GCC Os | GCC O2 LTO | SHC O1 | SHCL O1 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| arc4 | 14415 | 28872 | 6798 | 6805 | 6738 | 6816 | 6805 | 6049 | 9734 |
| crc32 | 974 | 2530 | 522 | 531 | 432 | 522 | 531 | 606 | wrong result |
| division | 1818 | 1166 | 377 | 379 | 59 | 379 | 379 | 787 | execution error |
| matrix | 16708 | 35771 | 5265 | 5345 | 2089 | 5326 | 5345 | 3566 | 13988 |
| md5 | 9177 | 23453 | 5983 | 5672 | 5616 | 5545 | 5660 | 7305 | 7120 |
| prng_mix | 29981 | 77836 | 17630 | 16507 | 16507 | 18734 | 16507 | 20777 | 28908 |
| quicksort | 56556 | 122926 | 28243 | 31355 | 29475 | 30033 | 31355 | 35779 | 43667 |
| sha256 | 16733 | 39729 | 6450 | 6586 | 6502 | 6636 | 6575 | 9941 | 11915 |
| sieve | 4834 | 11218 | 2226 | 2175 | 2175 | 2376 | 2175 | 2652 | 4587 |

## Shared passing subset

For the seven cases all four compilers passed (exclude CRC and division), aggregate code bytes / RuK steps are GCC O2+LTO **3,164 / 74,422**, SHC **3,260 / 86,069**, SHCL **3,354 / 119,919**, GCC O2 **3,400 / 74,445**, and SH4CC PC **4,720 / 148,404**. These are descriptive sums, not a weighted benchmark score; GCC LTO can remove or inline functions across the translation unit while vendor figures are relocatable-object sections.

## Full GCC matrix

O0/O1/O2/O3/Os with and without LTO all passed all nine. `results/gcc.json` records every result, commands, diagnostics, code sizes, steps and observed values; `results/sh4cc.json` and `results/vendor.json` contain the other runs. Source hashes are recorded for all cases.

The C sources were subsequently formatted with clang-format 13. The benchmark was rerun on the formatted inputs: all measurements and correctness statuses in this report were unchanged. All nine SH4CC objects and all 90 GCC executables were byte-identical to their pre-format counterparts; the result JSON files contain the formatted source hashes.

## Reproduction

Build the standalone tools with CMake. `gcc_build.py` requires a SuperH GCC and its binutils; pass `--gcc`, `--binutils-prefix-dir`, `--division-lib` (a big-endian GCC runtime archive) and `--out`. Use `run_results.py --ruk PATH --bin-dir PATH --gcc-results PATH --out PATH` with the RuK ewxord revision `64994e99e96bc6cca59f28d30eddc800f3b51d5e`. Run `python benchmarks/vendor_compare.py --workspace PATH` for the vendor comparison; it uses the local proprietary toolchains and existing RuK harness, which are not redistributed. The cross toolchain is not bundled.
