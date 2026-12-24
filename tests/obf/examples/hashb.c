#include "../harness/exw.h"
#ifndef K
#define K 0x9e3779b9
#endif
int main(void)
{
	unsigned h = 0x12345678, x = K;
	int i;
	scif_init();
	perf_start(EV_CYCLES);
	for (i = 0; i < 200000; i++) {
		h ^= x;
		h = h + (h << 4) - (h >> 3);
		x ^= (x << 7) ^ (x >> 5);
		h &= 0x0fffffff;
	}
	puts_("cycles=");
	putdec(perf_read());
	puts_("\nH=");
	puthex(h);
	puts_("\nDONE\n");
	return 0;
}
