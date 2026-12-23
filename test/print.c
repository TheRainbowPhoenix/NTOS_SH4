/* A printf for the tests: %d %u %x %c %s with a width and leading zeros */
int write(int fd, char *b, int n);
int printf(char *f, ...)
{
	int *a = (int *)__va_next;
	char d[12], *s;
	int n, width, zero, minus;
	unsigned u, radix;

	for (; *f; f++) {
		if (*f != '%') {
			write(1, f, 1);
			continue;
		}
		zero = *++f == '0';
		for (width = 0; *f >= '0' && *f <= '9'; f++)
			width = width * 10 + *f - '0';
		if (*f == 'l')
			f++;
		if (*f == 's') {
			for (s = (char *)*a++; *s; s++)
				write(1, s, 1);
			continue;
		}
		u = *a++;
		if (*f == 'c') {
			d[0] = u;
			write(1, d, 1);
			continue;
		}
		radix = *f == 'x' ? 16 : 10;
		minus = *f == 'd' && (int)u < 0;
		if (minus)
			u = -u;
		n = 12;
		do
			d[--n] = "0123456789abcdef"[u % radix];
		while (u /= radix);
		while (12 - n < width)
			d[--n] = zero ? '0' : ' ';
		if (minus)
			d[--n] = '-';
		write(1, d + n, 12 - n);
	}
	return 0;
}
