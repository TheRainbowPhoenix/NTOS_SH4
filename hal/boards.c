/* The only place that knows one machine from another by name. A new model is
 * a new row here, plus a Boards= tag in config/SYSTEM.
 *
 * All of them have 16 MiB of RAM at 0x8C000000-0x8CFFFFFF; the low end holds
 * boot markers and the filesystem area at 0x8E000000 is never touched.
 * OsBase/OsTop is only what a BARE boot may use. Under a running system
 * (hh3, d01) the loader passes the region that system can spare instead. */
#include <hal.h>

static const HAL_BOARD boards[] = {
    { BOARD_QEMU_SH4EB, "QEMU r2d (SH4 BE)", "qemu", 528, 320,
      0x8C000000, 64 << 20, 0x8D000000, 0x8E000000,
      LCD_NONE, KEYS_SERIAL, 0, 0xFFD80000, 15000000, 0xFFE80000, 0 },
    { BOARD_SIM, "Host simulator", "sim", 320, 528,
      0, 0, 0, 0, LCD_SIM, KEYS_SERIAL, 1, 0, 0, 0, 0 },
    { BOARD_CP400, "ClassPad fx-CP400", "cp400", 320, 528,
      0x8C000000, 16 << 20, 0x8C800000, 0x8CF00000,
      LCD_CP400, KEYS_CP400, 1, 0xA4490000, 14750000, 0, 0xA413FEC0 },
    { BOARD_EXWORD_A8500, "EX-word XD-A8500", "exword,a8500", 528, 320,
#if defined(EXQ_TEST_RAM_MIB) && EXQ_TEST_RAM_MIB == 8
      0x8C000000, 8 << 20, 0x8C200000, 0x8C700000,
#else
      0x8C000000, 16 << 20, 0x8C200000, 0x8CF00000,
#endif
      LCD_EXWORD, KEYS_EXWORD, 1, 0xA4490000, 14750000, 0, 0xA413FEC0 },
    { BOARD_EXWORD_D6600, "EX-word XD-D6600", "exword,d6600", 528, 320,
      0x8C000000, 16 << 20, 0x8C200000, 0x8CF00000,
      LCD_EXWORD, KEYS_EXWORD, 1, 0xA4490000, 14750000, 0, 0xA413FEC0 },
};
const HAL_BOARD *HalBoard = &boards[0];

const HAL_BOARD *HalQueryBoard(ULONG id)
{
    for (ULONG i = 0; i < ARRAYSIZE(boards); i++)
        if (boards[i].Id == id) return &boards[i];
    return 0;
}
