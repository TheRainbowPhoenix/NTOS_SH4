# Two sizes of one compiler (src/common.h): built by a PC's compiler it is the desk model, built by
# itself the pocket model. `make pocket` makes the pocket image; `make fit` checks that it fits.
CFLAGS = -O2 -fsigned-char -w
TOOLS = sh4cc$(EXE) asmsh_lite$(EXE) shlink$(EXE) sh4cpp$(EXE)
COMMON = rt/host.h rt/rsp.h asm/elf.c
all: $(TOOLS)

sh4cc$(EXE): sh4cc.c $(COMMON) asm/sh4enc.c rt/softfp.c $(wildcard src/*)
asmsh_lite$(EXE): asm/asmsh_lite.c $(COMMON) asm/sh4enc.c
shlink$(EXE): shlink.c $(COMMON)
sh4cpp$(EXE): cpp/sh4cpp.c $(wildcard cpp/src/*) rt/host.h rt/rsp.h
$(TOOLS):
	$(CC) $(CFLAGS) $< $(LDFLAGS) -o $@

citron: all
	mkdir -p build
	$(RUN) ./asmsh_lite$(EXE) examples/citron/boot.src -object build/boot.o
	$(RUN) ./sh4cc$(EXE) examples/citron/citron.c -o build/citron.o
	$(RUN) ./shlink$(EXE) -f elf -base 0x8cfd0000 -e _start -o build/citron.elf build/boot.o build/citron.o

.PHONY: all citron

# SH4 simulator and its TRAPA 34 runtime
SIM = build/sh4sim
SIMLINK = ./shlink -f bin -e _sim_start
$(SIM): test/sh4sim.c rt/host.h
	mkdir -p build
	$(CC) -O2 -w $< -o $@

# The compiler built by itself must make the same objects as the PC build
.PHONY: bootstrap
bootstrap: citron $(SIM)
	./sh4cc test/simrt.c -o build/simrt.o
	./sh4cc sh4cc.c -o build/stage1.o
	$(SIMLINK) -o build/stage1.bin build/simrt.o build/stage1.o
	set -e; for src in sh4cc.c shlink.c asm/asmsh_lite.c; do \
		tool=$${src##*/}; tool=build/$${tool%.c}; \
		./sh4cc $$src -o $$tool.host.o; \
		$(SIM) build/stage1.bin $$src -o $$tool.sh.o; \
		cmp $$tool.host.o $$tool.sh.o; \
		$(SIMLINK) -o $$tool.bin build/simrt.o $$tool.sh.o; \
		echo "PASS $$src"; \
	done
	$(SIM) build/sh4cc.bin sh4cc.c -o build/stage3.o
	cmp build/stage1.o build/stage3.o
	$(SIM) build/sh4cc.bin examples/citron/citron.c -o build/kernel.sh.o
	$(SIM) build/asmsh_lite.bin examples/citron/boot.src -object build/boot.sh.o
	$(SIM) build/shlink.bin -f elf -base 0x8cfd0000 -e _start -o build/citron.sh.elf build/boot.sh.o build/kernel.sh.o
	cmp build/citron.elf build/citron.sh.elf
	python3 test/listing.py

# The pocket model as an SH4 program, and as a PC program with the same small tables
.PHONY: pocket fit
POCKET = 966656
pocket: all $(SIM)
	$(CC) $(CFLAGS) -DSH4CC_POCKET sh4cc.c -o build/sh4cc-pocket$(EXE)
	./sh4cc$(EXE) test/simrt.c -o build/simrt.o
	./sh4cc$(EXE) sh4cc.c -map -o build/pocket.o 2> build/pocket.txt > build/pocket.map
	cat build/pocket.txt
	$(SIMLINK) -o build/pocket.bin build/simrt.o build/pocket.o
fit: pocket
	build/sh4cc-pocket$(EXE) sh4cc.c -o build/pocket2.o
	cmp build/pocket.o build/pocket2.o
	python3 test/fit.py $(POCKET) build/pocket.bin $(SIM) build/pocket.bin sh4cc.c -o build/pocket3.o
	cmp build/pocket.o build/pocket3.o

# Compiled programs must print what the PC compiler's builds print
RANDOM_COUNT = 200
.PHONY: check
check: all $(SIM)
	./sh4cc test/simrt.c -o build/simrt.o
	./sh4cc rt/softfp.c -o build/softfp.o
	$(CC) -O0 -w -fwrapv -fsigned-char test/regress.c -o build/regress
	./build/regress > build/regress.ref
	./sh4cc test/regress.c -o build/regress.o
	$(SIMLINK) -o build/regress.bin build/simrt.o build/regress.o
	$(SIM) build/regress.bin | cmp - build/regress.ref
	@echo PASS regress
	./sh4cc test/lang.c -o build/lang.o
	$(SIMLINK) -o build/lang.bin build/simrt.o build/softfp.o build/lang.o
	$(SIM) build/lang.bin
	./sh4cc rt/int64.c -o build/rt64.o
	./sh4cc test/print.c -o build/print.o
	for t in int64 packed words; do \
		./sh4cc test/$$t.c -o build/$$t.o && \
		$(SIMLINK) -o build/$$t.bin build/simrt.o build/softfp.o build/rt64.o build/print.o build/$$t.o && \
		$(SIM) build/$$t.bin > build/$$t.txt && grep -q " 0 failures" build/$$t.txt || exit 1; done
	$(CC) -O0 -w -fwrapv -fsigned-char -fshort-wchar test/int64.c -o build/int64ref
	./build/int64ref | cmp - build/int64.txt
	@echo PASS int64 packed words
	$(CC) -O0 -w -fwrapv test/structs.c -o build/structsref
	./sh4cc test/structs.c -o build/structs.o
	$(SIMLINK) -o build/structs.bin build/simrt.o build/print.o build/structs.o
	./build/structsref > build/structs.ref
	$(SIM) build/structs.bin | cmp - build/structs.ref
	@echo PASS structs
	./sh4cc test/gnu.c -o build/gnu.o
	$(SIMLINK) -o build/gnu.bin build/simrt.o build/softfp.o build/rt64.o build/print.o build/gnu.o
	$(SIM) build/gnu.bin | cmp - test/gnu.txt
	! ./sh4cc test/gnubad1.c -o build/gnubad.o
	! ./sh4cc test/gnubad2.c -o build/gnubad.o
	@echo PASS gnu
	python3 test/abi.py 1 15
	python3 test/cpp/check.py
	./sh4cc cpp/sh4cpp.c -o build/sh4cpp.o
	$(SIMLINK) -o build/sh4cpp.bin build/simrt.o build/sh4cpp.o
	./sh4cc -P -D__cplusplus=1 -Iinclude test/cpp/bases.cpp -o build/bases.ii
	$(SIM) build/sh4cpp.bin -GX -GR build/bases.ii -o build/bases.sh.c
	./sh4cpp -GX -GR build/bases.ii -o build/bases.pc.c
	cmp build/bases.sh.c build/bases.pc.c
	@echo PASS sh4cpp built by sh4cc
	python3 test/random_c.py 1 $(RANDOM_COUNT) $(CC)

.PHONY: samples
samples: all
	mkdir -p build
	./asmsh_lite examples/start.src -object build/start.o
	./sh4cc -Iexamples examples/console.c -o build/console.o
	./sh4cc -Iexamples examples/hello.c -o build/hello.o
	./sh4cc -Iexamples examples/inline.c -o build/inline.o
	./sh4cc -Iexamples examples/mix/main.c -o build/mix.o
	./asmsh_lite examples/mix/dot.src -object build/dot.o
	./sh4cc -Iexamples -Iexamples/split examples/split/main.c -o build/main.o
	./sh4cc -Iexamples/split examples/split/count.c -o build/count.o
	cd build && ../shlink @../examples/split/link.rsp
	$(LINKSH) -o build/hello.elf build/hello.o
	$(LINKSH) -o build/inline.elf build/inline.o
	$(LINKSH) -o build/mix.elf build/mix.o build/dot.o

LINKSH = ./shlink -f elf -base 0x8cfd0000 -e _start build/start.o build/console.o
