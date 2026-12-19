/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

#include "console.h"

int dot(const short *a, const short *b, unsigned n);

static short a[] = {2, -3, 4};
static short b[] = {5, 6, 7};

int main(void)
{
	/* 10 - 18 + 28 */
	if (dot(a, b, 3) == 20 && dot(a, b, 0) == 0)
		say_line("dot = 20");
	else
		say_line("Bad dot product");
	return 0;
}
