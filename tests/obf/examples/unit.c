#include "../harness/exw.h"
static void ck(char *n, unsigned g, unsigned w)
{
	puts_(n);
	puts_(g == w ? " OK " : " BAD ");
	puthex(g);
	puts_("/");
	puthex(w);
	puts_("\n");
}
int au(int a, int b)
{
	return a + b;
}
int su(int a, int b)
{
	return a - b;
}
int xu(int a, int b)
{
	return a ^ b;
}
int nu(int a)
{
	return ~a;
}
int main(void)
{
	scif_init();
	ck("add", au(0x11112222, 0x33334444), 0x44446666);
	ck("sub", su(100, 30), 70);
	ck("xor", xu(0x12345678, 0x0f0f0f0f), 0x1d3b5977);
	ck("not", nu(0x12345678), ~0x12345678u);
	puts_("DONE\n");
	return 0;
}
