#include "../harness/exw.h"
int mix(int a, int b, int k); /* defined below, VM-ized by the compiler */
static int ref(int a, int b, int k)
{
	return ((a + b) ^ k) & 255;
}
int main(void)
{
	int a, b, k, bad = 0;
	scif_init();
	for (a = 0; a < 300; a += 37)
		for (b = 0; b < 300; b += 53)
			for (k = 0; k < 300; k += 41)
				if (mix(a, b, k) != ref(a, b, k))
					bad++;
	puts_("compiler-VM bad=");
	putdec(bad);
	puts_("\nDONE\n");
	return 0;
}
int mix(int a, int b, int k)
{
	return ((a + b) ^ k) & 255;
}
