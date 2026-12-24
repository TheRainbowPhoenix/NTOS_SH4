#include "../harness/exw.h"
int __vm_run(unsigned char *, int, int, int, int);
/* Thumb-2 BE: adds r0,r0,r1 ; eors r0,r2 ; movs r3,#255 ; ands r0,r3 ; bx lr */
static unsigned char prog[] = {0x18, 0x40, 0x40, 0x50, 0x23,
                               0xff, 0x40, 0x18, 0x47, 0x70};
static int mix(int a, int b, int k)
{
	return ((a + b) ^ k) & 0xff;
}
int main(void)
{
	int a, b, k, bad = 0;
	scif_init();
	for (a = 0; a < 300; a += 37)
		for (b = 0; b < 300; b += 53)
			for (k = 0; k < 300; k += 41) {
				int want = mix(a, b, k);
				int got = __vm_run(prog, sizeof(prog), a, b, k);
				if (got != want) {
					bad++;
					if (bad < 4) {
						puts_("MISMATCH a=");
						puthex(a);
						puts_(" got=");
						puthex(got);
						puts_(" want=");
						puthex(want);
						puts_("\n");
					}
				}
			}
	puts_("VM JIT bad=");
	putdec(bad);
	puts_("\nDONE\n");
	return 0;
}
