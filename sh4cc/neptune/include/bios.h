#ifndef _BIOS_H
#define _BIOS_H
/* bioskey: 0 reads a key (an extended key is its scan code << 8), 1 tests for one */
int bioskey(int cmd);
#endif
