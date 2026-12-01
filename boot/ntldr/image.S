/* NEPTUNE.IMG linked into the stage0 file */
#include "../../hal/sh/asm.h"
        .section .bootimg, "a"
        .balign 32
        .global SYM(boot_image)
        .global SYM(boot_image_end)
SYM(boot_image):
        .incbin "NEPTUNE.IMG"
SYM(boot_image_end):
