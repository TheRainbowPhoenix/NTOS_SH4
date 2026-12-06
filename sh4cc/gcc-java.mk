# JAVA.EXE (the VM) and SH4JC.EXE (the Java compiler) built by the cross gcc: native 64-bit long/double (soft-fp from
# compiler-rt, libm from OpenLibm) and -O2, so they are much faster than the sh4cc builds, which stay as test targets
# (SH4JVM.EXE, SH4JCC.EXE).  The libc is neptune/libc_*.c + crt_nt.c compiled by gcc (lib/jrt has the rest).
XCC      ?= sh4-linux-gnu-gcc
XLD      ?= sh4-linux-gnu-ld
XAR      ?= sh4-linux-gnu-ar
GJ        = build/gj
JRT       = ../lib/jrt
XINC      = $(shell $(XCC) -print-file-name=include)
XFLAGS    = -mb -m4a-nofpu -O2 -ffreestanding -fno-builtin -fno-pic -fno-pie -fno-stack-protector -fno-asynchronous-unwind-tables -fno-strict-aliasing -w -nostdinc -isystem $(XINC) -I$(JRT)/include -Ineptune/include -Ineptune
XLDF      = -EB --emit-relocs -z noexecstack --no-warn-rwx-segments -z max-page-size=4096 -T ../config/user.ld -e ntos_entry
OLMSRC    = e_acos e_acosh e_asin e_atan2 e_atanh e_cosh e_exp e_fmod e_hypot e_log e_log10 e_log2 e_pow e_remainder e_rem_pio2 e_sinh e_sqrt k_cos k_exp k_rem_pio2 k_sin k_tan s_asinh s_atan s_cbrt s_ceil s_copysign s_cos s_exp2 s_expm1 s_fabs s_floor s_fpclassify s_frexp s_ilogb s_isinf s_isfinite s_isnormal s_isnan s_log1p s_logb s_modf s_nextafter s_rint s_round s_scalbn s_signbit s_sin s_tan s_tanh s_trunc common
OLMFLAGS  = -std=gnu99 -I$(JRT)/openlibm/include -I$(JRT)/openlibm/src -I$(JRT)/openlibm/bsdsrc -DASSEMBLER -D__BSD_VISIBLE '-D__weak_reference(sym,alias)=__asm__(".weak " \#alias); __asm__(".equ " \#alias ", " \#sym)'
CRTSRC    = $(notdir $(wildcard $(JRT)/crt/*.c))
RTOBJ     = $(addprefix $(GJ)/,crt_nt.o libc_str.o libc_io.o libc_fmt.o jrt_fmt.o jrt_misc.o jrt_sys.o sh_math.o) $(GJ)/libm.a $(GJ)/libcrt.a
JVMDEF    = -DSH4JVM_DEFLIB='"\\TC\\JAVA\\RT.PAK"'

$(GJ)/.dir:
	mkdir -p $(GJ)/olm $(GJ)/crt $(GJ)/jc && touch $@
$(GJ)/libm.a: $(GJ)/.dir $(wildcard $(JRT)/openlibm/src/*) $(JRT)/openlibm/bsdsrc/b_exp.c
	for f in $(OLMSRC); do $(XCC) $(XFLAGS) $(OLMFLAGS) -c $(JRT)/openlibm/src/$$f.c -o $(GJ)/olm/$$f.o || exit 1; done
	for f in b_exp b_log; do $(XCC) $(XFLAGS) $(OLMFLAGS) -c $(JRT)/openlibm/bsdsrc/$$f.c -o $(GJ)/olm/$$f.o || exit 1; done
	rm -f $@ && $(XAR) rcs $@ $(GJ)/olm/*.o
$(GJ)/libcrt.a: $(GJ)/.dir $(wildcard $(JRT)/crt/*)
	for f in $(CRTSRC); do $(XCC) $(XFLAGS) -I$(JRT)/crt -c $(JRT)/crt/$$f -o $(GJ)/crt/$${f%.c}.o || exit 1; done
	rm -f $@ && $(XAR) rcs $@ $(GJ)/crt/*.o
$(GJ)/crt_nt.o: neptune/crt_nt.c $(GJ)/.dir
	$(XCC) $(XFLAGS) -c $< -o $@
$(GJ)/libc_str.o: neptune/libc_str.c $(GJ)/.dir
	$(XCC) $(XFLAGS) -c $< -o $@
$(GJ)/libc_io.o: neptune/libc_io.c $(GJ)/.dir
	$(XCC) $(XFLAGS) -c $< -o $@
$(GJ)/libc_fmt.o: neptune/libc_fmt.c $(GJ)/.dir
	$(XCC) $(XFLAGS) -c $< -o $@
$(GJ)/jrt_fmt.o: $(JRT)/jrt_fmt.c $(GJ)/.dir
	$(XCC) $(XFLAGS) -c $< -o $@
$(GJ)/jrt_misc.o: $(JRT)/jrt_misc.c $(GJ)/.dir
	$(XCC) $(XFLAGS) -c $< -o $@
$(GJ)/jrt_sys.S: $(JRT)/gen_jrt_s.py neptune/syscalls.def $(GJ)/.dir
	python3 $(JRT)/gen_jrt_s.py neptune/syscalls.def $@
$(GJ)/jrt_sys.o: $(GJ)/jrt_sys.S
	$(XCC) -mb -m4a-nofpu -c $< -o $@
$(GJ)/sh_math.o: ../lib/sh_math.S $(GJ)/.dir
	$(XCC) -mb -m4a-nofpu -c $< -o $@
$(GJ)/vm.o: gcc-java.mk java/vm/*.c java/vm/jvm.h $(GJ)/.dir
	$(XCC) $(XFLAGS) -Ijava/vm -DSH4JVM_SINGLE $(JVMDEF) -c java/vm/sh4jvm.c -o $@
$(GJ)/vm_nm.o: gcc-java.mk java/vm/*.c java/vm/jvm.h $(GJ)/.dir
	$(XCC) $(XFLAGS) -Ijava/vm -DSH4JVM_SINGLE -DSH4JVM_NOMAIN $(JVMDEF) -c java/vm/sh4jvm.c -o $@
$(GJ)/jc/%.o: java/jc/%.c java/jc/jc.h java/jc/jc2.h java/vm/jvm.h $(GJ)/.dir gcc-java.mk
	$(XCC) $(XFLAGS) -Ijava/vm -Ijava/jc $(JVMDEF) -c $< -o $@
$(GJ)/JAVA.EXE: $(GJ)/vm.o $(RTOBJ) ../tools/elf2ntx.py
	$(XLD) $(XLDF) -o $(GJ)/java.elf $(GJ)/vm.o $(RTOBJ)
	python3 ../tools/elf2ntx.py $(GJ)/java.elf -o $@ --entry ntos_entry
$(GJ)/SH4JC.EXE: $(GJ)/vm_nm.o $(patsubst java/jc/%.c,$(GJ)/jc/%.o,$(wildcard java/jc/*.c)) $(RTOBJ) ../tools/elf2ntx.py
	$(XLD) $(XLDF) -o $(GJ)/sh4jc.elf $(GJ)/vm_nm.o $(patsubst java/jc/%.c,$(GJ)/jc/%.o,$(wildcard java/jc/*.c)) $(RTOBJ)
	python3 ../tools/elf2ntx.py $(GJ)/sh4jc.elf -o $@ --entry ntos_entry
gcc-java: $(GJ)/JAVA.EXE $(GJ)/SH4JC.EXE
.PHONY: gcc-java
