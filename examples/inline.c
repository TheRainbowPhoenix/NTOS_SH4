/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

#include "console.h"

__asm__ unsigned swap(unsigned value)
{
	"swap.b r4,r0"
	"rts"
	"nop"
}

int main(void)
{
	say_line(swap(0x1234) == 0x3412 ? "3412" : "Bad swap");
	return 0;
}
