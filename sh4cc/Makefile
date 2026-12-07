CC = gcc
CFLAGS = -O2 -w -fsigned-char
# export RUK=/path/to/RuK (ewxord branch) to include the emulated-device tests
SOURCES = sh4cc.c asm/sh4enc.c asm/elf.c rt/host.h $(wildcard src/*)
SIM = ./shlink -f bin -e _sim_start

all: sh4cc sh4cpp shlink asmsh_lite sh4sim
sh4cc: $(SOURCES)
	$(CC) $(CFLAGS) sh4cc.c -o $@
# the C++ front end: C++ subset -> C, then sh4cc (see cpp/README.md)
sh4cpp: cpp/sh4cpp.c
	$(CC) $(CFLAGS) cpp/sh4cpp.c -o $@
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
	@for b in basic branches features more opt floats lang2 structval fordecl escapes; do cc=./sh4cc; [ $$b = branches ] && cc=./sh4cc-big; \
	  sed 's/^int write(.*$$/#include <unistd.h>/' tests/$$b.c > build/$$b.host.c; \
	  $(CC) $(CFLAGS) -Dfar= -Dnear= -iquote tests build/$$b.host.c -o build/$$b.host && ./build/$$b.host > build/$$b.expected; \
	  $$cc -I tests tests/$$b.c -o build/$$b.obj && $(SIM) -o build/$$b.bin build/simrt.obj build/softfp.obj build/$$b.obj && \
	  ./sh4sim build/$$b.bin > build/$$b.out && cmp -s build/$$b.out build/$$b.expected && echo "PASS tests/$$b.c" || { echo "FAIL tests/$$b.c"; exit 1; }; done
	@g++ -w -o build/cxx1.host tests/cxx1.cpp && ./build/cxx1.host > build/cxx1.expected && ./sh4cpp -I tests tests/cxx1.cpp -o build/cxx1.c && ./sh4cc -I neptune/include build/cxx1.c -o build/cxx1.obj && ./sh4cc tests/malloc_stub.c -o build/mstub.obj && $(SIM) -o build/cxx1.bin build/simrt.obj build/softfp.obj build/mstub.obj build/cxx1.obj && ./sh4sim build/cxx1.bin > build/cxx1.out && cmp -s build/cxx1.out build/cxx1.expected && echo "PASS tests/cxx1.cpp (sh4cpp, == g++)" || { echo "FAIL tests/cxx1.cpp"; exit 1; }
	@S=build/win; mkdir -p $$S; R="$$(for m in crt_nt nsys libc_str libc_fmt libc_io libm dos_emul conio; do echo build/nt/$$m.obj; done) rt/softfp.c"; [ -f build/nt/crt_nt.obj ] && sh ./cpp/sh4cxx $(W32I) neptune/examples/borland/WHELLO/WHELLO.CPP -o $$S/whello.obj && ./shlink -f exe -e _ntos_entry -o $$S/WHELLO.EXE $$(for m in crt_nt nsys libc_str libc_fmt libc_io libm dos_emul conio softfp user32 gdi32 ctl menu res w32call crt_win; do echo build/nt/$$m.obj; done) $$S/whello.obj && echo "PASS Borland WHELLO.CPP (Windows 3.1 C++ sample): sh4cxx + user32/gdi32 link" || echo "SKIP WHELLO (run make neptune-tools first)"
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
	rm -rf build sh4cc sh4cc-big shlink asmsh_lite sh4sim sh4cpp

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
include gcc-java.mk
NTLINK = ./shlink -f exe -e _ntos_entry
# the Windows client libraries (lib/w32: user32, gdi32, controls, menus) and the WinMain startup
W32RT = user32 gdi32 ctl menu res filedlg w32call crt_win
W32I = -I neptune/include -I ../sdk/include -I ../lib/w32
build/rc: neptune/tc/RC.C
	@mkdir -p build
	$(CC) -x c -O1 -o $@ $<
# ---- SH4JVM: the Java virtual machine (java/vm) ----
JVMSRC = java/vm/jmath.c java/vm/jcore.c java/vm/jexec.c java/vm/jlib.c java/vm/sh4jvm.c java/vm/jfile.c java/vm/jlib3.c java/vm/jlib4.c java/vm/jnet.c java/vm/jlib2.c
build/sh4jvm: $(JVMSRC) java/vm/jvm.h java/vm/jsoft.c java/vm/jsoftm.c java/vm/jlib2.c
	@mkdir -p build
	$(CC) $(CFLAGS) -fno-strict-aliasing -DSH4JVM_SINGLE -o $@ java/vm/sh4jvm.c -lm
JCSRC = $(wildcard java/jc/*.c)
build/sh4jc: $(JCSRC) $(JVMSRC) java/vm/jvm.h java/vm/jsoft.c java/vm/jlib2.c java/jc/jc.h java/jc/jc2.h
	@mkdir -p build
	$(CC) $(CFLAGS) -fno-strict-aliasing -DSH4JVM_SINGLE -DSH4JVM_NOMAIN -o $@ java/vm/sh4jvm.c $(JCSRC) -lm
java-test: build/sh4jvm build/sh4jc java/lib/classes/java/lang/Iterable.class
	bash java/run-tests.sh
	bash java/net-test.sh
build/sh4jvm-soft: $(JVMSRC) java/vm/jvm.h java/vm/jsoft.c java/vm/jsoftm.c java/vm/jlib2.c
	@mkdir -p build
	$(CC) $(CFLAGS) -fno-strict-aliasing -DSH4JVM_SINGLE -DJ_SOFT64 -DJ_NOMATH -o $@ java/vm/sh4jvm.c
# Discover the inputs in Make once, using the same list for dependencies and javac.
# A shell substitution in a recipe would need $, not $.
JAVA_LIB_SRC := $(sort $(wildcard java/lib/src/java/*/*.java java/lib/src/java/*/*/*.java java/lib/src/java/*/*/*/*.java java/lib/src/neptune/*/*.java))
JAVAC ?= javac
java/lib/classes/java/lang/Iterable.class: $(JAVA_LIB_SRC)
	@test -n "$(JAVA_LIB_SRC)" || { echo "ERROR: Java class library sources missing" >&2; exit 1; }
	rm -rf java/lib/classes
	mkdir -p java/lib/classes
	$(JAVAC) --release 8 -nowarn -d java/lib/classes $(JAVA_LIB_SRC)
	test -s java/lib/classes/java/lang/Iterable.class
	test -s java/lib/classes/java/io/File.class

neptune-tools: all sh4cc-big build/rc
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
	./sh4cc $(NTI) cpp/sh4cpp.c -o build/nt/sh4cpp.obj
	./sh4cc $(NTI) neptune/iostream.c -o build/nt/iostream.obj
	./sh4cc $(NTI) neptune/tc/RC.C -o build/nt/rc.obj
	./sh4cc $(NTI) neptune/tc/NET.C -o build/nt/net.obj
	./sh4cc $(NTI) neptune/tc/ECHO.C -o build/nt/echo.obj
	./sh4cc $(NTI) neptune/tc/OBJDUMP.C -o build/nt/objdump.obj
	./sh4cc $(NTI) neptune/dbg.c -o build/nt/dbg.obj
	R="$(patsubst %,build/nt/%.obj,$(filter-out graphics,$(NTRT)))"; \
	$(NTLINK) -o build/tc/BIN/SH4CC.EXE $$(echo $$R | sed 's/build.nt.softfp.obj//') build/nt/sh4cc.obj && \
	$(NTLINK) -o build/tc/BIN/SHLINK.EXE $$R build/nt/shlink.obj && \
	$(NTLINK) -o build/tc/BIN/ASMSH.EXE $$R build/nt/asmsh.obj && \
	$(NTLINK) -o build/tc/BIN/TC.EXE $$R build/nt/tc.obj && \
	$(NTLINK) -o build/tc/BIN/CC.EXE $$R build/nt/cc.obj && \
	$(NTLINK) -o build/tc/BIN/SH4CPP.EXE $$R build/nt/sh4cpp.obj && \
	$(NTLINK) -o build/tc/BIN/RC.EXE $$R build/nt/rc.obj && \
	$(NTLINK) -o build/tc/BIN/NET.EXE $$R build/nt/net.obj && \
	$(NTLINK) -o build/tc/BIN/OBJDUMP.EXE $$R build/nt/objdump.obj && \
	$(NTLINK) -o build/tc/BIN/ECHO.EXE $$R build/nt/echo.obj
	for f in jmath jcore jexec jlib sh4jvm; do ./sh4cc-big $(NTI) -I java/vm -DSH4JVM_DEFLIB='"\\TC\\JAVA\\RT.PAK"' java/vm/$$f.c -o build/nt/j_$$f.obj || exit 1; done
	R="$(patsubst %,build/nt/%.obj,$(filter-out graphics,$(NTRT)))"; $(NTLINK) -o build/tc/BIN/SH4JVM.EXE $$R $(patsubst %,build/nt/j_%.obj,jmath jcore jexec jlib sh4jvm)
	for f in jmath jcore jexec jlib sh4jvm jbtu; do ./sh4cc-big $(NTI) -I java/vm -DJ_BTU -DSH4JVM_DEFLIB='"\\TC\\JAVA\\RT.PAK"' java/vm/$$f.c -o build/nt/jb_$$f.obj || exit 1; done
	R="$(patsubst %,build/nt/%.obj,$(filter-out graphics,$(NTRT)))"; $(NTLINK) -o build/tc/BIN/JAVAB.EXE $$R $(patsubst %,build/nt/jb_%.obj,jmath jcore jexec jlib sh4jvm jbtu)
	./sh4cc-big $(NTI) neptune/jmp.c -o build/nt/jmp.obj || exit 1
	mkdir -p build/nt/jc && ./sh4cc-big $(NTI) -I java/vm -DSH4JVM_NOMAIN -DSH4JVM_DEFLIB='"\\TC\\JAVA\\RT.PAK"' java/vm/sh4jvm.c -o build/nt/j_sh4jvm_nm.obj || exit 1
	for f in $(notdir $(basename $(JCSRC))); do ./sh4cc $(NTI) -I java/vm -I java/jc -DSH4JVM_DEFLIB='"\\TC\\JAVA\\RT.PAK"' java/jc/$$f.c -o build/nt/jc/$$f.obj || exit 1; done
	R="$(patsubst %,build/nt/%.obj,$(filter-out graphics,$(NTRT)))"; $(NTLINK) -o build/tc/BIN/SH4JC.EXE $$R build/nt/jmp.obj $(patsubst %,build/nt/j_%.obj,jmath jcore jexec jlib) build/nt/j_sh4jvm_nm.obj $(patsubst %,build/nt/jc/%.obj,$(notdir $(basename $(JCSRC))))
	mv build/tc/BIN/SH4JC.EXE build/tc/BIN/SH4JCC.EXE
	if command -v $(XCC) >/dev/null; then $(MAKE) gcc-java && cp $(GJ)/JAVA.EXE $(GJ)/SH4JC.EXE build/tc/BIN/; \
	else echo "no cross gcc: JAVA.EXE and SH4JC.EXE are the (slower) sh4cc builds"; cp build/tc/BIN/SH4JVM.EXE build/tc/BIN/JAVA.EXE; cp build/tc/BIN/SH4JCC.EXE build/tc/BIN/SH4JC.EXE; fi
	$(MAKE) java/lib/classes/java/lang/Iterable.class
	rm -rf build/tc/JAVA && mkdir -p build/tc/JAVA && python3 java/mkpak.py build/tc/JAVA/RT.PAK java/lib/classes
	mkdir -p build/tc/EXAMPLES/JAVA && cp java/tests/classes/*.class build/tc/EXAMPLES/JAVA/ && cp java/tests/*.java java/tests2/*.java build/tc/EXAMPLES/JAVA/
	for m in $(W32RT); do ./sh4cc $(W32I) ../lib/w32/$$m.c -o build/nt/$$m.obj || exit 1; done
	cp neptune/include/*.h build/tc/INCLUDE/
	cp ../sdk/include/windows.h ../sdk/include/winconst.h ../sdk/include/w32k.h ../sdk/include/commctrl.h ../sdk/include/windowsx.h ../sdk/include/commdlg.h ../sdk/include/shellapi.h ../sdk/include/neptres.h ../sdk/include/prsht.h ../sdk/include/winext.h build/tc/INCLUDE/
	./sh4cc $(W32I) ../lib/w32/commctl.c -o build/nt/commctl.obj && cp build/nt/commctl.obj build/tc/LIB/commctl.obj
	cp $(W32RT:%=build/nt/%.obj) build/tc/LIB/
	$(MAKE) --no-print-directory sh4cc-big
	./sh4cc-big $(W32I) ../lib/w32/compat.c -o build/nt/compat.obj && cp build/nt/compat.obj build/tc/LIB/COMPAT.OBJ
	./sh4cc-big $(W32I) ../lib/w32/psheet.c -o build/nt/psheet.obj && cp build/nt/psheet.obj build/tc/LIB/PSHEET.OBJ
	cp build/nt/dbg.obj build/tc/LIB/DBG.OBJ
	for a in hdump dragdrop cmdlg ffind expert; do U=$$(echo $$a | tr a-z A-Z); D=neptune/examples/borland/WIN32/$$U; X=; case $$a in expert) X="build/nt/commctl.obj build/nt/psheet.obj";; esac; \
	  ( cd $$D && ../../../../../build/rc $$a.rc -o ../../../../../build/nt/$${a}RC.c ) || exit 1; \
	  ./sh4cc $(W32I) -I $$D build/nt/$${a}RC.c -o build/nt/$${a}RC.obj || exit 1; \
	  ./sh4cc $(W32I) -I $$D $$D/$$a.c -o build/nt/$$a.obj || exit 1; \
	  $(NTLINK) -o build/nt/$$U.EXE $(patsubst %,build/nt/%.obj,$(filter-out graphics softfp,$(NTRT))) build/nt/softfp.obj $(W32RT:%=build/nt/%.obj) build/nt/compat.obj $$X build/nt/$$a.obj build/nt/$${a}RC.obj || exit 1; done
	python3 neptune/mkrsp.py build/tc/LIB/WINRT.RSP $(NTRT) $(W32RT)
	mkdir -p build/tc/EXAMPLES/WIN && cp ../apps/winhello/winhello.c ../apps/winhello/winhello.h ../apps/winhello/winhello.rc ../apps/winhello/winhello.ico build/tc/EXAMPLES/WIN/
	mkdir -p build/tc/EXAMPLES/WIN && cp ../apps/ccdemo/ccdemo.c ../apps/ccdemo/ccdemo.h ../apps/ccdemo/ccdemo.rc ../apps/ccdemo/ccdemo.ico ../apps/ccdemo/icons.bmp ../apps/fileman/fileman.c ../apps/fileman/fileman.h ../apps/fileman/fileman.rc ../apps/fileman/fileman.ico ../apps/fileman/fmicons.bmp ../apps/fileman/tools.bmp build/tc/EXAMPLES/WIN/
	( cd ../apps/winhello && ../../sh4cc/build/rc winhello.rc -o ../../sh4cc/build/nt/winhelloRC.c )
	./sh4cc $(W32I) -I ../apps/winhello build/nt/winhelloRC.c -o build/nt/winhelloRC.obj
	./sh4cc $(W32I) -I ../apps/winhello ../apps/winhello/winhello.c -o build/nt/winhello.obj && $(NTLINK) -o build/tc/EXAMPLES/WIN/WINHELLO.EXE $(patsubst %,build/nt/%.obj,$(filter-out graphics softfp,$(NTRT))) build/nt/softfp.obj $(W32RT:%=build/nt/%.obj) build/nt/winhello.obj build/nt/winhelloRC.obj
	for a in tc32 jb32 progman conhost guidemo notepad taskman winver paint logon ccdemo fileman; do \
	  RCO=; case $$a in ccdemo|fileman) RCO=build/nt/commctl.obj;; esac; if [ -f ../apps/$$a/$$a.rc ]; then \
	    ( cd ../apps/$$a && ../../sh4cc/build/rc $$a.rc -o ../../sh4cc/build/nt/$${a}RC.c ) || exit 1; \
	    ./sh4cc $(W32I) -I ../apps/$$a -I ../apps/tc32 build/nt/$${a}RC.c -o build/nt/$${a}RC.obj || exit 1; RCO="$$RCO build/nt/$${a}RC.obj"; fi; \
	  ./sh4cc $(W32I) -I ../apps/$$a -I ../apps/tc32 ../apps/$$a/$$a.c -o build/nt/$$a.obj || exit 1; \
	  U=$$(echo $$a | tr a-z A-Z); \
	  $(NTLINK) -o build/tc/BIN/$$U.EXE $(patsubst %,build/nt/%.obj,$(filter-out graphics softfp,$(NTRT))) build/nt/softfp.obj $(W32RT:%=build/nt/%.obj) build/nt/$$a.obj $$RCO || exit 1; \
	done
	mkdir -p build/tc/EXAMPLES/RC && cp ../apps/tc32/tc32.rc ../apps/tc32/tc32.h ../apps/tc32/tc32.ico ../apps/tc32/tools.bmp build/tc/EXAMPLES/RC/
	cp $(NTRT:%=build/nt/%.obj) build/tc/LIB/
	cp build/nt/iostream.obj build/tc/LIB/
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
