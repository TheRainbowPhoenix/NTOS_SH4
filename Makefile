CFLAGS = -O2 -fsigned-char -w
TOOLS = sh4cc$(EXE) asmsh_lite$(EXE) shlink$(EXE)
COMMON = rt/host.h rt/rsp.h asm/elf.c
all: $(TOOLS)

sh4cc$(EXE): sh4cc.c $(COMMON) asm/sh4enc.c rt/softfp.c $(wildcard src/*)
asmsh_lite$(EXE): asm/asmsh_lite.c $(COMMON) asm/sh4enc.c
shlink$(EXE): shlink.c $(COMMON)
$(TOOLS):
	$(CC) $(CFLAGS) $< $(LDFLAGS) -o $@

citron: all
	mkdir -p build
	$(RUN) ./asmsh_lite$(EXE) examples/citron/boot.src -object build/boot.o
	$(RUN) ./sh4cc$(EXE) examples/citron/citron.c -o build/citron.o
	$(RUN) ./shlink$(EXE) -f elf -base 0x8cfd0000 -e _start -o build/citron.elf build/boot.o build/citron.o

.PHONY: all citron
