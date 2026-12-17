# make            SH4 big-endian build: build/qemu.bin and build/UPDADN2.BIN
# make run        boot it in qemu-system-sh4eb
# make sim        host simulator (no cross compiler needed): build/neptune-sim
# make shots      simulator screenshots in build/shots/
CROSS   ?= sh4-linux-gnu-
CC       = $(CROSS)gcc
LD       = $(CROSS)ld
OBJCOPY  = $(CROSS)objcopy
NM       = $(CROSS)nm
PYTHON  ?= python3
B        = build

INC      = -Isdk/include -Intoskrnl/inc
CFLAGS   = -mb -m4a-nofpu -ffreestanding -fno-builtin -O2 -fno-pic -fno-pie \
           -fno-stack-protector -fno-asynchronous-unwind-tables -fshort-wchar \
           -Wall -Wextra -Wno-unused-parameter $(INC)
# make DIAG=1: EX-word boot stages are shown as numbers on the panel
ifeq ($(DIAG),1)
CFLAGS  += -DNEPTUNE_DIAG
endif
# Test-only arenas; never use these layouts with stock firmware.
ifeq ($(EXQ_PROFILE_RAM),8)
CFLAGS += -DEXQ_TEST_MAILBOX=0xAC7F0000u -DEXQ_ARENA_START=0x8C300000u -DEXQ_ARENA_END=0x8C600000u -DEXQ_STAGE_BASE=0x8C700000u -DEXQ_TEST_BOARD=BOARD_EXWORD_A8500 -DEXQ_TEST_RAM_MIB=8
EXQ_PROFILE_LOAD = 0x8C100000
EXQ_PROFILE_LIMIT = 0x8C300000
ifeq ($(EXQ_FALLBACK),1)
# Reproduce the real A8500's 2 MiB primary arena.
CFLAGS += -DEXQ_FALLBACK_TEST=1
endif
else ifeq ($(EXQ_PROFILE_RAM),16)
CFLAGS += -DEXQ_TEST_MAILBOX=0xACFF0000u -DEXQ_ARENA_START=0x8C800000u -DEXQ_ARENA_END=0x8CB00000u -DEXQ_TEST_BOARD=BOARD_EXWORD_D6600 -DEXQ_TEST_RAM_MIB=16
EXQ_PROFILE_LOAD = 0x8CB00000
EXQ_PROFILE_LIMIT = 0x8CF00000
endif
LINKPE   = $(LD) -EB --emit-relocs -z noexecstack --no-warn-rwx-segments -T config/linker.ld
ULINKPE  = $(LD) -EB --emit-relocs -z noexecstack --no-warn-rwx-segments -z max-page-size=4096 -T config/user.ld
PE       = $(PYTHON) tools/elf2ntx.py

DRIVERS  = hostfs ramfs condrv null lcd serial keypad touch osk flash fugue accel win32k net
KSRC     = ntoskrnl/init/init.c ntoskrnl/ke/sched.c ntoskrnl/ke/syscall.c ntoskrnl/ke/bugcheck.c \
           ntoskrnl/mm/pfn.c ntoskrnl/mm/virtual.c ntoskrnl/mm/pager.c ntoskrnl/ex/pool.c ntoskrnl/ex/event.c \
           ntoskrnl/ob/ob.c ntoskrnl/io/io.c ntoskrnl/ldr/ldr.c ntoskrnl/ps/ps.c ntoskrnl/cm/cm.c \
           ntoskrnl/se/se.c ntoskrnl/alpc/port.c lib/rtl.c lib/peload.c lib/hive.c \
           hal/boards.c hal/sh/io.c hal/sh/cpu.c hal/bootvid/bootvid.c
KASM     = hal/sh/vectors.S lib/sh_math.S
LSRC     = boot/ntldr/ntldr.c boot/ntldr/menu.c lib/rtl.c lib/peload.c lib/hive.c \
           hal/boards.c hal/sh/io.c hal/bootvid/bootvid.c

obj      = $(patsubst %,$(B)/sh/%.o,$(1))
KOBJ     = $(call obj,$(KSRC) $(KASM))
HEADERS  = $(wildcard sdk/include/* ntoskrnl/inc/* ntoskrnl/mm/*.h boot/ntldr/*.h hal/sh/*.h hal/bootvid/*.h host/*.h boot/ntldr/hh3/*.h boot/ntldr/exword/*.h drivers/*.h)
# stage side of the host file bridge
HOSTSRC  = host/gate.c host/world.c host/world.S host/stage.c

all: $(B)/qemu.bin $(B)/UPDADN2.BIN $(B)/neptune.hh3 $(B)/neptune.d01 $(B)/exword/NEPTUNE.IMG xfiles $(B)/hh3/NEPTUNE.IMG

$(B)/sh/%.c.o: %.c $(HEADERS)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@
$(B)/sh/%.S.o: %.S $(HEADERS)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

# ---- kernel ----
$(B)/pe/ntoskrnl.exe: $(KOBJ) config/linker.ld sdk/include/kernel_exports.def
	@mkdir -p $(@D)
	$(LINKPE) -e KiSystemStartup $(addprefix -u ,$(shell cat sdk/include/kernel_exports.def)) -o $(B)/sh/ntoskrnl.elf $(KOBJ)
	$(PE) $(B)/sh/ntoskrnl.elf -o $@ --entry KiSystemStartup --exports-file sdk/include/kernel_exports.def --dll-name ntoskrnl.exe

# Slim kernel (NT_SLIM): no debugger/UBC; used by the UPDADN2 image.
KOBJS    = $(patsubst $(B)/sh/hal/sh/cpu.c.o,$(B)/slim/cpu.c.o,$(KOBJ))
$(B)/slim/cpu.c.o: hal/sh/cpu.c $(HEADERS)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -DNT_SLIM -c $< -o $@
$(B)/notc/ntoskrnl.exe: $(KOBJS) config/linker.ld sdk/include/kernel_exports.def
	@mkdir -p $(@D)
	$(LINKPE) -e KiSystemStartup $(addprefix -u ,$(shell cat sdk/include/kernel_exports.def)) -o $(B)/notc/ntoskrnl.elf $(KOBJS)
	$(PE) $(B)/notc/ntoskrnl.elf -o $@ --entry KiSystemStartup --exports-file sdk/include/kernel_exports.def --dll-name ntoskrnl.exe

# ---- drivers ----
$(B)/pe/%.sys: $(B)/sh/drivers/%.c.o $(call obj,lib/sh_math.S) config/linker.ld tools/mkimports.py
	@mkdir -p $(@D)
	$(PYTHON) tools/mkimports.py $(NM) $(B)/sh/drivers/$*.imp.S sdk/include/kernel_exports.def $< > $(B)/sh/drivers/$*.nimp
	$(CC) $(CFLAGS) -c $(B)/sh/drivers/$*.imp.S -o $(B)/sh/drivers/$*.imp.o
	$(LINKPE) -e DriverEntry -o $(B)/sh/drivers/$*.elf $< $(B)/sh/drivers/$*.imp.o $(call obj,lib/sh_math.S)
	$(PE) $(B)/sh/drivers/$*.elf -o $@ --entry DriverEntry --dll \
	  $$(grep -qx 0 $(B)/sh/drivers/$*.nimp || echo --import-module ntoskrnl.exe)

# ---- ntdll and programs ----
NTDLLOBJ = $(call obj,dll/ntdll/syscall.S dll/ntdll/rtlproc.c dll/ntdll/rtlheap.c dll/ntdll/rtlstr.c dll/ntdll/ldrdll.c lib/peload.c lib/rtl.c lib/sh_math.S)
$(B)/pe/ntdll.exports: sdk/include/syscalls.def Makefile
	@mkdir -p $(@D)
	{ sed -n 's/^SYSCALL(\([A-Za-z]*\),.*/\1/p' $<; \
	  printf '%s\n' LdrInitializeThunk RtlCreateUserProcess RtlInitUnicodeString RtlCompareUnicodeString \
	  RtlCreateProcessParametersEx RtlDestroyProcessParameters RtlCreateHeap RtlAllocateHeap RtlFreeHeap \
	  RtlDestroyHeap RtlInitAnsiString RtlAnsiStringToUnicodeString RtlUnicodeStringToAnsiString \
	  RtlFreeAnsiString RtlFreeUnicodeString RtlMoveMemory RtlCopyMemory RtlZeroMemory \
	  RtlTimeToTimeFields RtlTimeFieldsToTime LdrLoadDll LdrGetProcedureAddress LdrUnloadDll \
	  RtlEqualUnicodeString rtl_wide_to_ansi rtl_ansi_to_wide rtl_snprintf rtl_vsnprintf rtl_strcpy rtl_stricmp \
	  memcpy memmove memset memcmp strlen strcmp wcslen; } > $@
$(B)/pe/ntdll.dll: $(NTDLLOBJ) $(B)/pe/ntdll.exports config/linker.ld
	$(LINKPE) -e LdrInitializeThunk -o $(B)/sh/ntdll.elf $(NTDLLOBJ)
	$(PE) $(B)/sh/ntdll.elf -o $@ --entry LdrInitializeThunk --dll --dll-name ntdll.dll --exports-file $(B)/pe/ntdll.exports

$(B)/pe/%.exe: $(B)/sh/base/%.imp.o $(call obj,lib/sh_math.S) config/user.ld
	$(ULINKPE) -e NtProcessStartup -o $(B)/sh/base/$*.elf $(call obj,base/$*/$*.c) $< $(call obj,lib/sh_math.S)
	$(PE) $(B)/sh/base/$*.elf -o $@ --entry NtProcessStartup --import-module ntdll.dll
$(B)/sh/base/%.imp.o: $(B)/pe/ntdll.exports tools/mkimports.py $(HEADERS) base/smss/smss.c base/cmd/cmd.c base/nttest/nttest.c
	@mkdir -p $(@D) $(B)/sh/base/$*
	$(MAKE) --no-print-directory $(call obj,base/$*/$*.c)
	$(PYTHON) tools/mkimports.py $(NM) $(B)/sh/base/$*.imp.S $(B)/pe/ntdll.exports $(call obj,base/$*/$*.c) > /dev/null
	$(CC) $(CFLAGS) -c $(B)/sh/base/$*.imp.S -o $@

# ---- test programs: unmodified NTOS_SH4 payloads behind tests/ntos/shim.c ----
NTOSTESTS = mmtest mmrotest vmtest nativevm mmreuse mmstress obtest evtest pooltest iotest \
            proctest procnext procfinal
OWNTESTS  = rofault gonefault
TESTEXES  = $(patsubst %,$(B)/pe/tests/%.exe,$(NTOSTESTS) $(OWNTESTS))

define LINKTEST
	@mkdir -p $(@D) $(B)/sh/tests
	$(PYTHON) tools/mkimports.py $(NM) $(B)/sh/tests/$*.imp.S $(B)/pe/ntdll.exports $^ > /dev/null
	$(CC) $(CFLAGS) -c $(B)/sh/tests/$*.imp.S -o $(B)/sh/tests/$*.imp.o
	$(ULINKPE) -e NtProcessStartup -o $(B)/sh/tests/$*.elf $^ $(B)/sh/tests/$*.imp.o $(call obj,lib/sh_math.S)
	$(PE) $(B)/sh/tests/$*.elf -o $@ --entry NtProcessStartup --import-module ntdll.dll
endef
$(B)/sh/ntos/%.o: tests/ntos/%.c tests/ntos/ntapi_caps.h $(HEADERS)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -Dmain=NtosMain -c $< -o $@
$(patsubst %,$(B)/pe/tests/%.exe,$(NTOSTESTS)): $(B)/pe/tests/%.exe: $(B)/sh/ntos/%.o $(B)/sh/tests/ntos/shim.c.o | $(B)/pe/ntdll.exports $(call obj,lib/sh_math.S)
	$(LINKTEST)
$(patsubst %,$(B)/pe/tests/%.exe,$(OWNTESTS)): $(B)/pe/tests/%.exe: $(B)/sh/tests/ntos/%.c.o | $(B)/pe/ntdll.exports $(call obj,lib/sh_math.S)
	$(LINKTEST)

# ---- a test DLL for LdrLoadDll ----
$(B)/pe/testdll.dll: tests/dll/testdll.c $(B)/pe/ntdll.exports config/user.ld tools/mkimports.py $(HEADERS) $(call obj,lib/sh_math.S)
	@mkdir -p $(B)/sh/tests/dll
	$(CC) $(CFLAGS) -c $< -o $(B)/sh/tests/dll/testdll.o
	$(PYTHON) tools/mkimports.py $(NM) $(B)/sh/tests/dll/testdll.imp.S $(B)/pe/ntdll.exports $(B)/sh/tests/dll/testdll.o > /dev/null
	$(CC) $(CFLAGS) -c $(B)/sh/tests/dll/testdll.imp.S -o $(B)/sh/tests/dll/testdll.imp.o
	$(ULINKPE) -e DllEntry -u TestAdd -u TestNameLength -o $(B)/sh/tests/dll/testdll.elf $(B)/sh/tests/dll/testdll.o $(B)/sh/tests/dll/testdll.imp.o $(call obj,lib/sh_math.S)
	$(PE) $(B)/sh/tests/dll/testdll.elf -o $@ --entry DllEntry --dll --dll-name testdll.dll --exports TestAdd,TestNameLength --import-module ntdll.dll

# ---- conio programs (tools/bcc.py builds the same sources with SH4CC) ----
CONIO = lib/conio/conio.c lib/conio/sys_ntdll.c
APPS  = tvdemo ansitest
APPEXES = $(APPS:%=$(B)/pe/apps/%.exe)
$(B)/sh/conio/%.o: lib/conio/%.c lib/conio/sys.h sdk/conio/conio.h $(HEADERS)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -Isdk/conio -c $< -o $@
$(B)/sh/apps/%.o: apps/%.c sdk/conio/conio.h
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -Isdk/conio -c $< -o $@
$(B)/pe/apps/tvdemo.exe: $(B)/sh/apps/tvdemo/tvdemo.o $(CONIO:lib/conio/%.c=$(B)/sh/conio/%.o) $(B)/pe/ntdll.exports config/user.ld $(call obj,lib/sh_math.S)
$(B)/pe/apps/ansitest.exe: $(B)/sh/apps/ansitest/ansitest.o $(CONIO:lib/conio/%.c=$(B)/sh/conio/%.o) $(B)/pe/ntdll.exports config/user.ld $(call obj,lib/sh_math.S)
$(APPEXES):
	@mkdir -p $(@D) $(B)/sh/apps
	$(PYTHON) tools/mkimports.py $(NM) $(B)/sh/apps/$(@F).imp.S $(B)/pe/ntdll.exports $(filter %.o,$(filter-out %/sh_math.S.o,$^)) > /dev/null
	$(CC) $(CFLAGS) -c $(B)/sh/apps/$(@F).imp.S -o $(B)/sh/apps/$(@F).imp.o
	$(ULINKPE) -e NtProcessStartup -o $(B)/sh/apps/$(@F).elf $(filter %.o,$(filter-out %/sh_math.S.o,$^)) $(B)/sh/apps/$(@F).imp.o $(call obj,lib/sh_math.S)
	$(PE) $(B)/sh/apps/$(@F).elf -o $@ --entry NtProcessStartup --import-module ntdll.dll

# ---- boot image ----
PEFILES = $(B)/pe/ntoskrnl.exe $(B)/pe/ntdll.dll $(B)/pe/smss.exe $(B)/pe/cmd.exe $(B)/pe/nttest.exe $(DRIVERS:%=$(B)/pe/%.sys)
IMAGEBASE = '\Windows\System32\ntoskrnl.exe=$(B)/pe/ntoskrnl.exe' \
   '\Windows\System32\ntdll.dll=$(B)/pe/ntdll.dll' \
   '\Windows\System32\smss.exe=$(B)/pe/smss.exe' \
   '\Windows\System32\cmd.exe=$(B)/pe/cmd.exe' \
   '\Windows\System32\config\SYSTEM=config/SYSTEM' \
   $(foreach d,$(DRIVERS),'\Windows\System32\drivers\$(d).sys=$(B)/pe/$(d).sys') \
   $(EXTRA_IMAGE) \
   '\readme.txt=config/readme.txt' \
   '\Windows\System32\testdll.dll=$(B)/pe/testdll.dll' \
   $(foreach a,$(APPS),'\Windows\System32\$(a).exe=$(B)/pe/apps/$(a).exe') \
   '\Windows\System32\nttest.exe=$(B)/pe/nttest.exe'
IMAGEMAP = $(IMAGEBASE) $(IMAGETESTS)
IMAGETESTS = '\Tests\hello.exe=$(B)/pe/tests/obtest.exe' \
   $(foreach t,$(NTOSTESTS) $(OWNTESTS),'\Tests\$(t).exe=$(B)/pe/tests/$(t).exe')
# The EX-word keeps the whole image in a 1 MiB arena, so its image leaves out
# drivers it never loads.
XDRIVERS = hostfs ramfs condrv null lcd keypad serial touch osk win32k
XIMAGEMAP = '\Windows\System32\ntoskrnl.exe=$(B)/pe/ntoskrnl.exe' \
   '\Windows\System32\ntdll.dll=$(B)/pe/ntdll.dll' \
   '\Windows\System32\smss.exe=$(B)/pe/smss.exe' \
   '\Windows\System32\cmd.exe=$(B)/pe/cmd.exe' \
   '\Windows\System32\config\SYSTEM=config/SYSTEM' \
   $(foreach d,$(XDRIVERS),'\Windows\System32\drivers\$(d).sys=$(B)/pe/$(d).sys') \
   '\readme.txt=config/readme.txt' \
   '\Windows\System32\testdll.dll=$(B)/pe/testdll.dll' \
   $(foreach a,$(APPS),'\Windows\System32\$(a).exe=$(B)/pe/apps/$(a).exe') \
   '\Windows\System32\nttest.exe=$(B)/pe/nttest.exe' \
   '\Tests\hello.exe=$(B)/pe/tests/obtest.exe'
# The test programs do not fit beside the screen buffer in 1 MiB, so they ship
# as ordinary files to copy next to NEPTUNE.IMG (drive H:, where NTTEST looks).
XFILES = $(patsubst %,$(B)/exword/%.exe,$(NTOSTESTS) $(OWNTESTS))
$(XFILES): $(B)/exword/%.exe: $(B)/pe/tests/%.exe
	@mkdir -p $(@D)
	cp $< $@
# The C toolchain on the EX-word (A8500/D6600, 3 MiB arena): the console tools without the GUI libraries, the Java
# tools and the examples that need them.  XTOOLS=0 leaves it out (the 1 MiB image of the first releases).
XTOOLS ?= 1
XTC = $(B)/exword/tc
$(XTC).stamp: $(B)/tc.stamp
	rm -rf $(XTC) && mkdir -p $(XTC)/BIN $(XTC)/LIB $(XTC)/INCLUDE $(XTC)/EXAMPLES
	for f in CC SH4CC SH4CPP SHLINK ASMSH TC NET ECHO RC OBJDUMP; do cp $(TCDIR)/BIN/$$f.EXE $(XTC)/BIN/; done
	cp $(TCDIR)/INCLUDE/* $(XTC)/INCLUDE/ 2>/dev/null || true
	for f in $(TCDIR)/LIB/*; do case `basename $$f` in user32*|gdi32*|ctl*|commctl*|menu*|res*|filedlg*|w32call*|crt_win*) ;; *) cp $$f $(XTC)/LIB/;; esac; done
	cp $(TCDIR)/EXAMPLES/*.C $(TCDIR)/EXAMPLES/README.TXT $(XTC)/EXAMPLES/
	rm -f $(XTC)/EXAMPLES/WINDOWS.C $(XTC)/EXAMPLES/MENU.C
	cp -r $(TCDIR)/EXAMPLES/borland $(TCDIR)/EXAMPLES/CPP $(XTC)/EXAMPLES/ && rm -rf $(XTC)/EXAMPLES/borland/WHELLO $(XTC)/EXAMPLES/borland/WIN32   # the Win32 samples need the GUI libraries, which this tree leaves out
	touch $@
$(B)/exword/TCPACK.IMG: $(XTC).stamp tools/pack_tc_storage.py
	$(PYTHON) tools/pack_tc_storage.py $(XTC) $(B)/exword $(B)/exword/exq_storage.inc
$(B)/exword/NEPTUNE.IMG: $(PEFILES) $(TESTEXES) $(B)/pe/testdll.dll $(APPEXES) config/SYSTEM config/readme.txt tools/mkimage.py $(if $(filter 1,$(XTOOLS)),$(B)/exword/TCPACK.IMG)
	@mkdir -p $(@D)
	$(PYTHON) tools/mkimage.py $@ $(XIMAGEMAP)
	$(PYTHON) tools/check_drivers.py $@ config/SYSTEM exword,a8500 exword,d6600
$(B)/sh/image_exword.o: boot/ntldr/image.S $(B)/exword/NEPTUNE.IMG
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -Wa,-I,$(B)/exword -c $< -o $@

# The on-device C toolchain (sh4cc/): SH4CC, SHLINK, ASMSH, TC (editor), CC, headers, runtime and
# examples under \TC.  It is built by its own Makefile and only goes into the CP400/QEMU image
# (the EX-word image stays lean).  TOOLCHAIN=0 leaves it out.
TOOLCHAIN ?= 1
TCDIR = sh4cc/build/tc
$(B)/tc.stamp: $(wildcard sh4cc/*.c sh4cc/src/*.c sh4cc/src/*.h sh4cc/rt/* sh4cc/asm/*.c sh4cc/neptune/*.c sh4cc/neptune/*.py sh4cc/neptune/*.h sh4cc/neptune/tc/* sh4cc/neptune/include/* sh4cc/neptune/examples/* sh4cc/neptune/examples/borland/* lib/w32/* apps/winhello/* apps/tc32/* apps/conhost/* apps/guidemo/* apps/jb32/* apps/progman/* apps/notepad/* apps/paint/* apps/taskman/* apps/winver/* apps/logon/* apps/ccdemo/* apps/fileman/* sdk/res/* apps/tc32/tools.bmp sh4cc/java/vm/* sh4cc/java/jc/* sh4cc/java/tests2/* sh4cc/java/mkpak.py $(wildcard sh4cc/java/lib/src/java/*/*.java sh4cc/java/lib/src/java/*/*/*.java sh4cc/java/lib/src/java/*/*/*/*.java) sdk/include/windows.h sdk/include/winconst.h sdk/include/w32k.h sdk/include/commctrl.h sdk/include/windowsx.h sdk/include/neptres.h sdk/include/prsht.h sdk/include/winext.h) sh4cc/neptune/examples/JNI/* sh4cc/neptune/examples/BTU/* $(wildcard sh4cc/java/lib/src/neptune/*/*.java) sh4cc/Makefile
	$(MAKE) -C sh4cc neptune-tools
	@mkdir -p $(@D) && touch $@
$(B)/NEPTUNE.IMG: $(PEFILES) $(TESTEXES) $(B)/pe/testdll.dll $(APPEXES) config/SYSTEM config/readme.txt tools/mkimage.py $(if $(filter 1,$(TOOLCHAIN)),$(B)/tc.stamp)
	$(PYTHON) tools/mkimage.py $@ $(IMAGEMAP) $(if $(filter 1,$(TOOLCHAIN)),--tree '\TC=$(TCDIR)')
	$(PYTHON) tools/check_drivers.py $@ config/SYSTEM cp400 qemu

# UPDADN2 is an EX-word update image with a 1 MB-class OS region: it carries the image without \TC.
$(B)/notc/NEPTUNE.IMG: $(B)/notc/ntoskrnl.exe $(PEFILES) $(TESTEXES) $(B)/pe/testdll.dll $(APPEXES) config/SYSTEM config/readme.txt tools/mkimage.py
	@mkdir -p $(@D)
	$(PYTHON) tools/mkimage.py $@ $(subst $(B)/pe/ntoskrnl.exe,$(B)/notc/ntoskrnl.exe,$(IMAGEBASE) '\Tests\hello.exe=$(B)/pe/tests/obtest.exe')
$(B)/sh/image_notc.o: boot/ntldr/image.S $(B)/notc/NEPTUNE.IMG
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -Wa,-I,$(B)/notc -c $< -o $@


# ---- the lean ClassPad image ----
# The HH3 loader reads NEPTUNE.IMG into half of its 6 MiB region and the OS runs in the other half, so the image has to stay near 3 MiB.
# The full image (build/NEPTUNE.IMG, QEMU and development) carries everything; this one leaves out the prebuilt demos, the duplicate
# sh4cc-built Java tools, the BTU Java build, OBJDUMP, the Java compiler (SH4JC) and its IDE (JB32), and the example trees.  They are written to build/hh3/Neptune/ instead: copy that
# folder's content next to NEPTUNE.IMG and they are found on H: (cmd and Program Manager look there).
HH3 = $(B)/hh3
HH3OUT = BIN/GUIDEMO.EXE BIN/CCDEMO.EXE BIN/SH4JVM.EXE BIN/SH4JCC.EXE BIN/JAVAB.EXE BIN/OBJDUMP.EXE BIN/SH4JC.EXE BIN/JB32.EXE BIN/ECHO.EXE
$(HH3).stamp: $(B)/tc.stamp
	rm -rf $(HH3) && mkdir -p $(HH3)/tc $(HH3)/Neptune
	cp -r $(TCDIR)/. $(HH3)/tc/
	for f in $(HH3OUT); do mv $(HH3)/tc/$$f $(HH3)/Neptune/; done
	mv $(HH3)/tc/EXAMPLES $(HH3)/Neptune/EXAMPLES && mkdir $(HH3)/tc/EXAMPLES
	cp $(HH3)/Neptune/EXAMPLES/README.TXT $(HH3)/Neptune/EXAMPLES/HELLO.RSP $(HH3)/Neptune/EXAMPLES/PRIMES.C $(HH3)/Neptune/EXAMPLES/BOUNCE.C $(HH3)/tc/EXAMPLES/ 2>/dev/null || true
	cp $(HH3)/Neptune/EXAMPLES/WIN/WINHELLO.EXE $(HH3)/Neptune/ 2>/dev/null || true
	touch $@
$(HH3)/NEPTUNE.IMG: $(PEFILES) $(TESTEXES) $(B)/pe/testdll.dll $(APPEXES) config/SYSTEM config/readme.txt tools/mkimage.py $(HH3).stamp
	$(PYTHON) tools/mkimage.py $@ $(IMAGEBASE) '\Tests\hello.exe=$(B)/pe/tests/obtest.exe' --tree '\TC=$(HH3)/tc'
	$(PYTHON) tools/check_drivers.py $@ config/SYSTEM cp400 qemu
	@ls -l $@ | awk '{print "HH3 image: " $$5 " bytes"}'
.SECONDARY: $(HH3).stamp
hh3: $(B)/neptune.hh3 $(HH3)/NEPTUNE.IMG

# ---- stage0s ----
$(B)/sh/image.o: boot/ntldr/image.S $(B)/NEPTUNE.IMG
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -Wa,-I,$(B) -c $< -o $@
$(B)/qemu.elf: $(call obj,boot/ntldr/start.S boot/ntldr/qemu/main.c $(HOSTSRC) host/testhost.c $(LSRC) lib/sh_math.S) $(B)/sh/image.o boot/ntldr/stage.ld
	$(LD) -EB -z noexecstack --no-warn-rwx-segments -T boot/ntldr/stage.ld --defsym LOAD=0x8C800000 --defsym LIMIT=0x8D000000 -o $@ $(filter %.o,$^)
$(B)/updadn2.elf: $(call obj,boot/ntldr/updadn2/header.S boot/ntldr/start.S boot/ntldr/updadn2/main.c $(LSRC) lib/sh_math.S) $(B)/sh/image_notc.o boot/ntldr/updadn2/updadn2.ld
	$(LD) -EB -z noexecstack --no-warn-rwx-segments -T boot/ntldr/updadn2/updadn2.ld -o $@ $(filter %.o,$^)
$(B)/neptune.hh3: $(call obj,boot/ntldr/hh3/start.S boot/ntldr/hh3/main.c boot/ntldr/hh3/os.c $(HOSTSRC) $(LSRC) lib/sh_math.S) boot/ntldr/hh3/hh3.ld
	$(LD) -EB -n -z noexecstack --no-warn-rwx-segments --gc-sections -T boot/ntldr/hh3/hh3.ld -o $@ $(filter %.o,$^)
	$(OBJCOPY) --strip-debug --strip-unneeded $@
	$(PYTHON) tools/check_hh3.py $@
# EX-word: stage1 linked once per model, both carried inside the add-in
X = boot/ntldr/exword
STAGE1OBJ = $(call obj,$(X)/stage1_start.S $(X)/stage1.c $(HOSTSRC) $(LSRC) lib/sh_math.S)
$(B)/stage1_a8500.elf: BASE = 0x8c700000
$(B)/stage1_d6600.elf: BASE = 0x8c800000
$(B)/stage1_%.elf: $(STAGE1OBJ) $(X)/stage1.ld
	$(LD) -EB -z noexecstack --no-warn-rwx-segments --gc-sections --defsym BASE=$(BASE) -T $(X)/stage1.ld -o $@ $(filter %.o,$^)
$(B)/stage1_%.bin: $(B)/stage1_%.elf
	$(OBJCOPY) -O binary $< $@
$(B)/sh/d01_start.o: $(X)/d01_start.S $(B)/stage1_a8500.bin $(B)/stage1_d6600.bin
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -Wa,-I,$(B) -c $< -o $@
$(B)/neptune.d01: $(B)/sh/d01_start.o $(call obj,$(X)/d01.c lib/rtl.c lib/sh_math.S) $(X)/d01.ld tools/mkd01.py
	$(LD) -EB -z noexecstack --no-warn-rwx-segments --gc-sections -T $(X)/d01.ld -o $(B)/neptune-d01.elf $(filter %.o,$^)
	$(OBJCOPY) -O binary -j .text $(B)/neptune-d01.elf $(B)/d01.text
	$(OBJCOPY) -O binary -j .data $(B)/neptune-d01.elf $(B)/d01.data
	$(PYTHON) tools/mkd01.py $@ neptu $(B)/d01.text $(B)/d01.data
	@# same code under the NTOSH module name, to drop into an installed NTOS_SH4 add-in
	$(PYTHON) tools/mkd01.py $(B)/ntos_sh.d01 ntosh $(B)/d01.text $(B)/d01.data
# The hh3 and EX-word loader code itself, over fake hosts, bootable in QEMU
$(B)/sh/test_hh3_main.o: boot/ntldr/hh3/main.c $(HEADERS)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -DLOADER_BOARD=BOARD_QEMU_SH4EB -DLOADER_HW=0 -c $< -o $@
$(B)/sh/test_stage1.o: boot/ntldr/exword/stage1.c $(HEADERS)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -DLOADER_HW=0 -c $< -o $@
TESTSTAGE = $(call obj,boot/ntldr/start.S tests/loader/fakefs.c $(HOSTSRC) $(LSRC) lib/sh_math.S)
$(B)/sh/tests/loader/run_exword.c.o: tests/loader/run_exword.c $(XFILES) $(HEADERS)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -Wa,-I,$(B)/exword -c $< -o $@
$(B)/test-hh3.elf: $(B)/sh/test_hh3_main.o $(call obj,tests/loader/run_hh3.c) $(TESTSTAGE) $(B)/sh/image.o boot/ntldr/stage.ld
$(B)/test-exword.elf: $(B)/sh/test_stage1.o $(call obj,tests/loader/run_exword.c) $(TESTSTAGE) $(B)/sh/image_exword.o boot/ntldr/stage.ld
$(B)/test-%.elf:
	$(LD) -EB -z noexecstack --no-warn-rwx-segments -T boot/ntldr/stage.ld --defsym LOAD=0x8C800000 --defsym LIMIT=0x8D000000 -o $@ $(filter %.o,$^)
$(B)/test-%.bin: $(B)/test-%.elf
	$(OBJCOPY) -O binary $< $@
# ExQlem: the same loader, real EX-word hardware, the image the A8500 gets
# Link the synthetic external storage separately from NEPTUNE.IMG.
EXQ_STORAGE_FLAGS = -DEXQ_STORAGE_PACK -I$(B)/exword -Wa,-I,$(B)/exword
$(B)/sh/exq_storage_runner.o: tests/loader/run_exq.c $(HEADERS) $(if $(filter 1,$(XTOOLS)),$(B)/exword/TCPACK.IMG)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(if $(filter 1,$(XTOOLS)),$(EXQ_STORAGE_FLAGS)) -c $< -o $@
$(B)/exq.elf: $(call obj,$(X)/stage1.c) $(B)/sh/exq_storage_runner.o $(TESTSTAGE) $(B)/sh/image_exword.o boot/ntldr/stage.ld
	$(LD) -EB -z noexecstack --no-warn-rwx-segments -T boot/ntldr/stage.ld --defsym LOAD=0x8CB00000 --defsym LIMIT=0x8D000000 -o $@ $(filter %.o,$^)
$(B)/exqfull.elf: $(call obj,$(X)/stage1.c tests/loader/run_exqfull.c) $(TESTSTAGE) $(B)/sh/image.o boot/ntldr/stage.ld
	$(LD) -EB -z noexecstack --no-warn-rwx-segments -T boot/ntldr/stage.ld --defsym LOAD=0x8C100000 --defsym LIMIT=0x8C700000 -o $@ $(filter %.o,$^)
$(B)/exq-profile.elf: $(call obj,$(X)/stage1.c) $(B)/sh/exq_storage_runner.o $(TESTSTAGE) $(B)/sh/image_exword.o boot/ntldr/stage.ld
	@test -n "$(EXQ_PROFILE_LOAD)" || { echo "EXQ_PROFILE_RAM must be 8 or 16"; exit 1; }
	$(LD) -EB -z noexecstack --no-warn-rwx-segments -T boot/ntldr/stage.ld --defsym LOAD=$(EXQ_PROFILE_LOAD) --defsym LIMIT=$(EXQ_PROFILE_LIMIT) -o $@ $(filter %.o,$^)
loader-tests: $(B)/test-hh3.bin $(B)/test-exword.bin
$(B)/qemu.bin: $(B)/qemu.elf
	$(OBJCOPY) -O binary $< $@
$(B)/UPDADN2.BIN: $(B)/updadn2.elf
	$(OBJCOPY) -O binary $< $@

run: $(B)/qemu.bin
	qemu-system-sh4eb -M r2d -cpu sh7785 -kernel $< -display none -monitor none -serial null -serial stdio

xfiles: $(XFILES)
include sim/sim.mk

clean:
	rm -rf $(B)
.PHONY: all run clean sim shots xfiles hh3
.SECONDARY:

# host-side tests (run on the build machine)
.PHONY: test
test: tests/hostfs_test.c host/gate.c sdk/include/hostfs.h
	@mkdir -p $(B)
	cc -Wall -Wextra -Werror -fsanitize=address,undefined -g -idirafter sdk/include -o $(B)/hostfs_test tests/hostfs_test.c host/gate.c
	$(B)/hostfs_test
	cc -Wall -Wextra -Werror -g -idirafter sdk/include -o $(B)/pe_stream_test tests/pe_stream_test.c lib/peload.c
	$(B)/pe_stream_test
	c++ -std=c++14 -Wall -Wextra -Werror tests/exword_rom_mmu_test.cpp -o $(B)/exword_rom_mmu_test
	$(B)/exword_rom_mmu_test
	cc -std=c99 -Wall -Wextra -Werror -idirafter sdk/include -o $(B)/exword_arena_test tests/exword_arena_test.c
	$(B)/exword_arena_test
	cc -Wall -Wextra -Werror -Wno-unused-function -fsanitize=address,undefined -g -o $(B)/net_test tests/net_test.c
	$(B)/net_test
	python3 tools/mkfugue.py -o $(B)/fugue.img "a.txt=tests/data/a.txt" "Long File Name.txt=tests/data/a.txt" "Neptune/readme.txt=tests/data/a.txt" "big.bin=tests/data/big.bin" >/dev/null
	cc -Wall -Wextra -Werror -Wno-missing-field-initializers -fsanitize=address,undefined -g -idirafter sdk/include -o $(B)/fugue_test tests/fugue_test.c
	$(B)/fugue_test $(B)/fugue.img tests/data/big.bin
	$(MAKE) -C sh4cc test
