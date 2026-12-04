CC = gcc
CFLAGS = -O2 -w -fsigned-char
# export RUK=/path/to/RuK (ewxord branch) to include the emulated-device tests
SOURCES = sh4cc.c asm/sh4enc.c asm/elf.c rt/host.h $(wildcard src/*)
SIM = ./shlink -f bin -e _sim_start

all: sh4cc shlink asmsh_lite sh4sim
sh4cc: $(SOURCES)
	$(CC) $(CFLAGS) sh4cc.c -o $@
# larger tables, host only: for stress tests that would not fit the device
sh4cc-big: $(SOURCES)
	$(CC) $(CFLAGS) -DSH4CC_BIG sh4cc.c -o $@
shlink: shlink.c asm/elf.c rt/host.h
	$(CC) $(CFLAGS) shlink.c -o $@
asmsh_lite: asm/asmsh_lite.c asm/sh4enc.c asm/elf.c rt/host.h
	$(CC) $(CFLAGS) asm/asmsh_lite.c -o $@
sh4sim: sh4sim.c
	$(CC) $(CFLAGS) $< -o $@

build/%.obj: rt/%.c sh4cc
	@mkdir -p build
	./sh4cc $< -o $@
build/sh4cc.obj: $(SOURCES) sh4cc
	@mkdir -p build
	./sh4cc sh4cc.c -o $@
build/shlink.obj: shlink.c asm/elf.c rt/host.h sh4cc
	@mkdir -p build
	./sh4cc shlink.c -o $@
build/asmsh.obj: asm/asmsh_lite.c asm/sh4enc.c asm/elf.c rt/host.h sh4cc
	@mkdir -p build
	./sh4cc asm/asmsh_lite.c -o $@

# the on-device tools
edl: build/sh4cc.edl build/shlink.edl build/asmsh.edl build/edlrt.obj
build/%.edl: build/%.obj build/edlrt.obj shlink
	./shlink -o $@ build/edlrt.obj $<

# differential test: SH4 output must match the host compiler's
build/softfp.obj: rt/softfp.c sh4cc
	@mkdir -p build
	./sh4cc $< -o $@
test: all sh4cc-big build/simrt.obj build/softfp.obj
	@for b in basic branches features more opt floats lang2; do cc=./sh4cc; [ $$b = branches ] && cc=./sh4cc-big; \
	  sed 's/^int write(.*$$/#include <unistd.h>/' tests/$$b.c > build/$$b.host.c; \
	  $(CC) $(CFLAGS) -Dfar= -Dnear= -iquote tests build/$$b.host.c -o build/$$b.host && ./build/$$b.host > build/$$b.expected; \
	  $$cc -I tests tests/$$b.c -o build/$$b.obj && $(SIM) -o build/$$b.bin build/simrt.obj build/softfp.obj build/$$b.obj && \
	  ./sh4sim build/$$b.bin > build/$$b.out && cmp -s build/$$b.out build/$$b.expected && echo "PASS tests/$$b.c" || { echo "FAIL tests/$$b.c"; exit 1; }; done
	@./sh4cc tests/asm.c -o build/asm.obj && $(SIM) -o build/asm.bin build/simrt.obj build/asm.obj && ./sh4sim build/asm.bin | cmp - tests/asm.ref && echo "PASS tests/asm.c"
	@python3 tools/test_toolchain.py
	@$(MAKE) --no-print-directory libc-test

# the asmsh.exe sweep: VECTORS=directory with your vectors.h
vectors: tools/check_vectors.c asm/sh4enc.c
	@mkdir -p build
	$(CC) $(CFLAGS) -I $(VECTORS) $< -o build/check_vectors && ./build/check_vectors

# self-compile on the simulator: every stage must produce the same object
bootstrap: all build/simrt.obj build/sh4cc.obj
	$(SIM) -o build/stage1.bin build/simrt.obj build/sh4cc.obj
	SIMSTATS=1 ./sh4sim build/stage1.bin sh4cc.c -o build/stage2.obj
	$(SIM) -o build/stage2.bin build/simrt.obj build/stage2.obj
	./sh4sim build/stage2.bin sh4cc.c -o build/stage3.obj
	cmp build/sh4cc.obj build/stage2.obj && cmp build/stage2.obj build/stage3.obj && echo FIXPOINT

clean:
	rm -rf build sh4cc sh4cc-big shlink asmsh_lite sh4sim

# the NTOS tools (8.3 names), built by sh4cc and linked by shlink
ntos: build/ntos/SH4CC.EXE build/ntos/SHLINK.EXE build/ntos/ASMSH.EXE build/ntos/NTRT.OBJ
build/ntos/NTRT.OBJ: rt/ntrt.c sh4cc
	@mkdir -p build/ntos
	./sh4cc $< -o $@
build/ntos/SH4CC.EXE: build/sh4cc.obj build/ntos/NTRT.OBJ shlink
	./shlink -f exe -o $@ build/ntos/NTRT.OBJ $<
build/ntos/SHLINK.EXE: build/shlink.obj build/ntos/NTRT.OBJ shlink
	./shlink -f exe -o $@ build/ntos/NTRT.OBJ $<
build/ntos/ASMSH.EXE: build/asmsh.obj build/ntos/NTRT.OBJ shlink
	./shlink -f exe -o $@ build/ntos/NTRT.OBJ $<

# stage generated NTOS programs, and check them on the simulator:
# compile + link + run through a stand-in NTOS host, then the compiler rebuilding itself
ntos-dist: ntos
	cp build/ntos/SH4CC.EXE build/ntos/SHLINK.EXE build/ntos/ASMSH.EXE build/ntos/NTRT.OBJ ntos/
ntos-test: all ntos build/simrt.obj
	./sh4cc tests/ntos_host.c -o build/ntos_host.obj
	$(SIM) -o build/ntos_host.bin build/simrt.obj build/ntos_host.obj
	rm -rf build/ntos-run && mkdir -p build/ntos-run && cp -r build/ntos/* ntos/TRY.C ntos/*.ARG sh4cc.c shlink.c src asm rt build/ntos-run/
	cd build/ntos-run && ../../sh4sim ../ntos_host.bin SH4CC.EXE | grep -q "compiled and linked on the device" && echo "PASS ntos compile, link, run"
	cd build/ntos-run && echo 'sh4cc.c -o SELF.OBJ -then SHLINK.EXE' > SH4CC.ARG && echo '-f exe -o SH4CC2.EXE NTRT.OBJ SELF.OBJ' > SHLINK.ARG && \
	  ../../sh4sim ../ntos_host.bin SH4CC.EXE > /dev/null && echo 'sh4cc.c -o SELF2.OBJ' > SH4CC2.ARG && ../../sh4sim ../ntos_host.bin SH4CC2.EXE > /dev/null && \
	  cmp SELF.OBJ ../sh4cc.obj && cmp SELF2.OBJ SELF.OBJ && echo "PASS ntos self-compile"

# ---- Neptune OS: the on-device toolchain (\TC\BIN, \TC\INCLUDE, \TC\LIB) ----
# make neptune-tools builds SH4CC.EXE SHLINK.EXE ASMSH.EXE and the runtime objects
# into build/tc, laid out exactly as it appears on the Neptune volume.
NTI = -I neptune/include -I neptune
NTRT = crt_nt nsys libc_str libc_fmt libc_io libm dos_emul conio graphics softfp
NTLINK = ./shlink -f exe -e _ntos_entry
neptune-tools: all
	@mkdir -p build/nt build/tc/BIN build/tc/INCLUDE build/tc/LIB build/tc/EXAMPLES
	python3 neptune/gen_sys.py neptune/syscalls.def build/nt/nsys.c
	for m in crt_nt libc_str libc_fmt libc_io libm dos_emul conio graphics; do ./sh4cc $(NTI) neptune/$$m.c -o build/nt/$$m.obj || exit 1; done
	./sh4cc build/nt/nsys.c -o build/nt/nsys.obj
	./sh4cc rt/softfp.c -o build/nt/softfp.obj
	./sh4cc $(NTI) sh4cc.c -o build/nt/sh4cc.obj
	./sh4cc $(NTI) shlink.c -o build/nt/shlink.obj
	./sh4cc $(NTI) asm/asmsh_lite.c -o build/nt/asmsh.obj
	./sh4cc $(NTI) neptune/tc/TC.C -o build/nt/tc.obj
	./sh4cc $(NTI) neptune/tc/CC.C -o build/nt/cc.obj
	R="$(patsubst %,build/nt/%.obj,$(filter-out graphics,$(NTRT)))"; \
	$(NTLINK) -o build/tc/BIN/SH4CC.EXE $$(echo $$R | sed 's/build.nt.softfp.obj//') build/nt/sh4cc.obj && \
	$(NTLINK) -o build/tc/BIN/SHLINK.EXE $$R build/nt/shlink.obj && \
	$(NTLINK) -o build/tc/BIN/ASMSH.EXE $$R build/nt/asmsh.obj && \
	$(NTLINK) -o build/tc/BIN/TC.EXE $$R build/nt/tc.obj && \
	$(NTLINK) -o build/tc/BIN/CC.EXE $$R build/nt/cc.obj
	cp neptune/include/*.h build/tc/INCLUDE/
	cp $(NTRT:%=build/nt/%.obj) build/tc/LIB/
	python3 neptune/mkrsp.py build/tc/LIB/NTRT.RSP $(NTRT)
	cp -r neptune/examples/. build/tc/EXAMPLES/ 2>/dev/null || true
	@ls -l build/tc/BIN

# the Neptune C library, run on the simulator, must print what the PC's C library prints
libc-test: all build/softfp.obj
	@mkdir -p build/sim
	@for m in libc_str libc_fmt libc_io libm sys_sim sim_start; do ./sh4cc $(NTI) neptune/$$m.c -o build/sim/$$m.obj || exit 1; done
	@python3 neptune/gen_sys.py neptune/syscalls.def build/sim/vsim.c varargs
	@echo 'int cprintf_args(const int *a) { return 0; }' > build/sim/stubs.c
	@./sh4cc build/sim/vsim.c -o build/sim/vsim.obj && ./sh4cc build/sim/stubs.c -o build/sim/stubs.obj
	@./sh4cc $(NTI) tests/lib/libc_test.c -o build/sim/libc_test.obj
	@S=build/sim; ./shlink -f bin -e _sim_start -o $$S/libc_test.bin $$S/sim_start.obj $$S/sys_sim.obj $$S/libc_str.obj $$S/libc_fmt.obj $$S/libc_io.obj $$S/libm.obj build/softfp.obj $$S/stubs.obj $$S/vsim.obj $$S/libc_test.obj && ./sh4sim $$S/libc_test.bin > $$S/libc_test.out
	@$(CC) $(CFLAGS) -w tests/lib/libc_test.c -o build/sim/libc_test.host -lm && ./build/sim/libc_test.host > build/sim/libc_test.expected
	@cmp -s build/sim/libc_test.out build/sim/libc_test.expected && echo "PASS tests/lib/libc_test.c (Neptune libc on SH4 == PC libc)" || { echo "FAIL libc_test"; exit 1; }
