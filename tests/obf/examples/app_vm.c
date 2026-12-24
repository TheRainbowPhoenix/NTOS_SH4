#include "../harness/exw.h"
int white(int c, int k); /* VM-ized: keyed byte whitening */
static int ref(int c, int k)
{
	return (((c ^ k) + (k << 1)) ^ (c >> 1)) & 255;
}
int main(void)
{
	int c, k, bad = 0;
	scif_init();
	for (c = 0; c < 256; c++)
		for (k = 0; k < 256; k += 7)
			if (white(c, k) != ref(c, k))
				bad++;
	puts_("VM whitening bad=");
	putdec(bad);
	puts_("\nDONE\n");
	return 0;
}
int white(int c, int k)
{
	return (((c ^ k) + (k << 1)) ^ (c >> 1)) & 255;
}
