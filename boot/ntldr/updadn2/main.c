/* stage0 for EX-word UPDADN2.BIN: a bare boot, no firmware underneath, so no
 * file bridge and the larger memory region. RAM ONLY: it writes no flash.
 * Not yet run on hardware. */
#include "../ntldr.h"
extern const UCHAR boot_image[], boot_image_end[];

#ifndef EXWORD_BOARD
#define EXWORD_BOARD BOARD_EXWORD_A8500
#endif

void stage_main(void)
{
    BOOT_REQUEST r = { EXWORD_BOARD, boot_image, (ULONG)(boot_image_end - boot_image), 0, 0, 0 };
    NtldrBoot(&r);
}
