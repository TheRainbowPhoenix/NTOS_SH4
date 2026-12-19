/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

#include "console.h"

#define SCIF_CTL (*(volatile unsigned short *)0xa4410008)
#define SCIF_TX  (*(volatile unsigned char *)0xa441000c)
#define SCIF_CNT (*(volatile unsigned short *)0xa441001c)

static void put(int c)
{
	while ((SCIF_CNT >> 8) >= 16)
		;
	SCIF_TX = c;
}

void say_line(const char *s)
{
	SCIF_CTL = 0x20;
	while (*s)
		put(*s++);
	put('\n');
}
