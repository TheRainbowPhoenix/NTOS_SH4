Prebuilt from this source tree. NEVER RUN ON REAL HARDWARE. Back up first.
Install steps: ../README.md    What is proven: ../docs/STATUS.md

neptune.hh3 + hh3/NEPTUNE.IMG        fx-CP400 (the lean 3 MB image goes in \fls0\Neptune; hh3/Neptune/* are optional extras, copy beside it, found on H:)
NEPTUNE.IMG                          the full image (QEMU, development; too big for the ClassPad loader)
ntos_sh.d01 + exword/NEPTUNE.IMG     EX-word, replacing an installed NTOSH add-in
neptune.d01 + exword/NEPTUNE.IMG     EX-word, as an add-in of its own (no metadata)
exword/*.exe                         test programs: copy beside NEPTUNE.IMG for nttest
UPDADN2.BIN                          EX-word bare boot, system image built in
qemu.bin                             qemu-system-sh4eb -M r2d -cpu sh7785
                                     -kernel qemu.bin -display none -monitor none
                                     -serial null -serial stdio
launcher-allow-gnu-stack.patch        optional change to the custom launcher; not needed by this build

exword/NEPTUNE.IMG is the lean image (no \TC). The C toolchain is only in the fx-CP400 and QEMU images.
