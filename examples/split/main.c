/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

#include "console.h"
#include "count.h"

#ifndef LETTER
#define LETTER 97
#endif

int main(void)
{
	char result[2];

	result[0] = '0' + count("banana", LETTER);
	result[1] = 0;
	say_line(result);
	return 0;
}
