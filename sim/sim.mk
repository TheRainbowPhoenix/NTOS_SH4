# Host simulator: the same kernel, drivers and programs built for this PC.
HOSTCC ?= gcc
SIMFLAGS = -g -O1 -DNEPTUNE_SIM -fshort-wchar -fno-builtin -fno-tree-loop-distribute-patterns \
           -Wall -Wextra -Wno-unused-parameter -Wno-pointer-to-int-cast -Wno-int-to-pointer-cast \
           -Wno-cast-function-type -Isdk/include -Intoskrnl/inc -Isim
SIMSRC = $(filter-out hal/sh/% ntoskrnl/mm/virtual.c ntoskrnl/mm/pager.c,$(KSRC)) sim/mm_sim.c $(DRIVERS:%=drivers/%.c) dll/ntdll/rtlproc.c boot/ntldr/menu.c \
         sim/hal_sim.c sim/ldr_sim.c sim/main.c

$(B)/sim/smss.o: base/smss/smss.c $(HEADERS)
	@mkdir -p $(@D)
	$(HOSTCC) $(SIMFLAGS) -DNtProcessStartup=smss_main -c $< -o $@
$(B)/sim/cmd.o: base/cmd/cmd.c $(HEADERS)
	@mkdir -p $(@D)
	$(HOSTCC) $(SIMFLAGS) -DNtProcessStartup=cmd_main -c $< -o $@
# a conio program and its library in one object, with one visible symbol
$(B)/sim/%-app.o: lib/conio/conio.c lib/conio/sys_ntdll.c lib/conio/sys.h sdk/conio/conio.h $(HEADERS)
	@mkdir -p $(@D)/$*
	for f in apps/$*/$*.c lib/conio/conio.c lib/conio/sys_ntdll.c; do \
	  $(HOSTCC) $(SIMFLAGS) -Isdk/conio -c $$f -o $(@D)/$*/$$(basename $$f .c).o || exit 1; done
	ld -r -o $@ $(@D)/$*/*.o
	objcopy --redefine-sym NtProcessStartup=$*_main --keep-global-symbol $*_main $@
# a Windows-style program with the client libraries (user32/gdi32/controls/menus) in one object
W32LIB = lib/w32/user32.c lib/w32/gdi32.c lib/w32/ctl.c lib/w32/commctl.c lib/w32/menu.c lib/w32/w32call.c lib/w32/res.c lib/w32/filedlg.c sim/dirshim.c
$(B)/rc: sh4cc/neptune/tc/RC.C
	@mkdir -p $(@D)
	$(HOSTCC) -x c -O1 -o $@ $<
$(B)/sim/%-win.o: $(W32LIB) sim/winstart.c lib/w32/w32.h sdk/include/windows.h sdk/include/w32k.h $(B)/rc $(wildcard apps/%/*.rc apps/%/*.h)
	@mkdir -p $(@D)/$*w
	RCGEN=; if [ -f apps/$*/$*.rc ]; then (cd apps/$* && ../../$(B)/rc $*.rc -o ../../$(@D)/$*w/$*RC.c) || exit 1; RCGEN=$(@D)/$*w/$*RC.c; fi; \
	for f in apps/$*/$*.c $(W32LIB) sim/winstart.c $$RCGEN; do \
	  $(HOSTCC) $(SIMFLAGS) -Ilib/w32 -c $$f -o $(@D)/$*w/$$(basename $$f .c).o || exit 1; done
	ld -r -o $@ $(@D)/$*w/*.o
	objcopy --redefine-sym NtProcessStartup=$*_main --keep-global-symbol $*_main $@
SIMAPPS = $(B)/sim/tvdemo-app.o $(B)/sim/ansitest-app.o $(B)/sim/winhello-win.o $(B)/sim/wintile-win.o $(B)/sim/progman-win.o $(B)/sim/tc32-win.o
$(B)/sim/tc32-win.o: apps/tc32/tc32.c
$(B)/sim/progman-win.o: apps/progman/progman.c
$(B)/sim/wintile-win.o: apps/wintile/wintile.c
$(B)/sim/winhello-win.o: apps/winhello/winhello.c
$(B)/sim/tvdemo-app.o: apps/tvdemo/tvdemo.c
$(B)/sim/ansitest-app.o: apps/ansitest/ansitest.c
$(B)/neptune-sim: $(SIMSRC) $(B)/sim/smss.o $(B)/sim/cmd.o $(SIMAPPS) $(HEADERS) sim/sim.h
	@mkdir -p $(@D)
	$(HOSTCC) $(SIMFLAGS) -o $@ $(SIMSRC) $(B)/sim/smss.o $(B)/sim/cmd.o $(SIMAPPS)

# the simulator needs no SH binaries, only a host-endian image of the files
$(B)/sim/NEPTUNE.IMG: config/SYSTEM config/readme.txt tools/mkimage.py
	@mkdir -p $(@D)
	@echo placeholder > $(B)/sim/placeholder
	$(PYTHON) tools/mkimage.py --le $@ '\Windows\System32\smss.exe=$(B)/sim/placeholder' \
	  '\Windows\System32\cmd.exe=$(B)/sim/placeholder' \
	  '\Windows\System32\tvdemo.exe=$(B)/sim/placeholder' '\Windows\System32\ansitest.exe=$(B)/sim/placeholder' '\Windows\System32\winhello.exe=$(B)/sim/placeholder' '\Windows\System32\wintile.exe=$(B)/sim/placeholder' '\Windows\System32\progman.exe=$(B)/sim/placeholder' '\Windows\System32\tc32.exe=$(B)/sim/placeholder' '\Windows\System32\config\SYSTEM=config/SYSTEM' \
	  '\readme.txt=config/readme.txt'

sim: $(B)/neptune-sim $(B)/sim/NEPTUNE.IMG
shots: sim
	@mkdir -p $(B)/shots
	$(B)/neptune-sim $(B)/sim/NEPTUNE.IMG sim/demo.txt $(B)/shots > $(B)/shots/console.log
	$(PYTHON) tools/ppm2png.py $(B)/shots/*.ppm
	@mkdir -p $(B)/shots-win
	$(B)/neptune-sim $(B)/sim/NEPTUNE.IMG sim/demo-win.txt $(B)/shots-win > $(B)/shots-win/console.log
	$(PYTHON) tools/ppm2png.py $(B)/shots-win/*.ppm
	@mkdir -p $(B)/shots-ui
	$(B)/neptune-sim $(B)/sim/NEPTUNE.IMG sim/demo-ui.txt $(B)/shots-ui > $(B)/shots-ui/console.log
	$(PYTHON) tools/ppm2png.py $(B)/shots-ui/*.ppm
