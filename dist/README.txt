Generated from this source tree by make dist. NEVER RUN ON REAL HARDWARE. Back up first.
Install steps: ../README.md    What is proven: ../docs/STATUS.md

neptune.hh3 + NEPTUNE.IMG            fx-CP400 (NEPTUNE.IMG goes in \fls0\Neptune)
ntos_sh.d01 + exword/NEPTUNE.IMG     EX-word, replacing an installed NTOSH add-in
exword/jp/NEPTN/                    EX-word Japanese installer (transfer NEPTN folder)
exword/cn/NEPTN/                    EX-word Chinese installer (transfer NEPTN folder)
                                     Both contain D01, metadata, reduced image and tests.
exword/*.exe                         test programs: copy beside NEPTUNE.IMG for nttest
UPDADN2.BIN                          EX-word bare boot, system image built in
qemu.bin                             qemu-system-sh4eb -M r2d -cpu sh7785
                                     -kernel qemu.bin -display none -monitor none
                                     -serial null -serial stdio
launcher-allow-gnu-stack.patch        optional change to the custom launcher; not needed by this build
