Obfuscation / protection tests and examples
===========================================
Layout (all paths here are relative; set SH4CC_DIR to override the toolchain
location, which defaults to the sh4cc root three levels up):
  protect/   runtime objects the VM / hardened-VM / SMC protections link with
             (vmrt, vmhard, smcrt + the asm gates).  What to link per -obf flag:
               -obf-vm func            : vmrt.o vmrt_asm.o
               -obf-vm func -obf-gate  : vmhard.o vmrt.o vmrt_asm.o vmhard_asm.o
               -obf-smc func           : smcrt.o vmrt_asm.o
             (-obf1..4, -obf-dsp/mba/sat/... need nothing extra.)
  harness/   bare-metal ClassPad test harness: boot.src, exw.h (SCIF + TMU/RTC/
             perf), run.py (feeds an ELF to qemu; set EX=path/to/qemu-system-sh4eb)
  examples/  small programs + build helpers (bw.sh, bench_all.sh).

Build & run an example (from this directory):
  SH4CC_DIR=../../.. make -C ../.. >/dev/null      # build the compiler first
  cd examples
  ./bw.sh arc4.elf arc4.c -obf3                     # protect + build
  EX=/path/to/qemu-system-sh4eb python3 ../harness/run.py arc4.elf
See ../../doc/OBFUSCATION.TXT for the full option and design reference.
