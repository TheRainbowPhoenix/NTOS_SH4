/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

#include "count.h"

unsigned count(const char *s, char ch)
{
	unsigned n = 0;

	while (*s)
		if (*s++ == ch)
			++n;
	return n;
}
