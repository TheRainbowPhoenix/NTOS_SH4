/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* Host I/O and listing routines */

#ifndef SH4CC_HOST_H
#define SH4CC_HOST_H
#ifndef __SH4CC__
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
/* Binary mode, even on input (Ctrl-Z) */
#ifdef _WIN32
#include <io.h>
static int sh4cc_host_open(const char *path, int flags, int mode)
{
	return _open(path, flags | _O_BINARY, mode);
}
#define open sh4cc_host_open
#endif
#define OUTPUT_FLAGS (O_WRONLY | O_CREAT | O_TRUNC)
#else
#define OUTPUT_FLAGS 577
int unlink(char *path);
int open(char *path, int flags, int mode);
int read(int fd, char *buffer, int count);
int write(int fd, char *buffer, int count);
int close(int fd);
void exit(int status);
#endif
int string_length(char *s)
{
	int n = 0;

	while (s[n])
		n++;
	return n;
}

int string_equal(char *a, char *b)
{
	while (*a && *a == *b)
	{
		a++;
		b++;
	}
	return *a == *b;
}

void print_to(int fd, char *s)
{
	write(fd, s, string_length(s));
}

/* Zero fill for hex only */
void print_number(int fd, unsigned int value, int width, int radix)
{
	char text[16];
	int i = 15;
	int digit;

	text[15] = 0;
	do
	{
		digit = value % radix;
		text[--i] = digit < 10 ? '0' + digit : 'A' + digit - 10;
		value /= radix;
	} while (value);
	while (15 - i < width)
		text[--i] = radix == 16 ? '0' : ' ';
	print_to(fd, text + i);
}
#endif
