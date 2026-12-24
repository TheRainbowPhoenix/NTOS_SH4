#include "../harness/exw.h"
#ifndef FLAG
#define FLAG "CTF{bench}"
#endif
static unsigned char S[256];
static int slen(char *s)
{
	int n = 0;
	while (s[n])
		n++;
	return n;
}
static void ksa(unsigned char *key, int kl)
{
	int i, j;
	unsigned char t;
	for (i = 0; i < 256; i++)
		S[i] = i;
	for (i = 0, j = 0; i < 256; i++) {
		j = (j + S[i] + key[i % kl]) & 255;
		t = S[i];
		S[i] = S[j];
		S[j] = t;
	}
}
static void prga(unsigned char *b, int n)
{
	int i = 0, j = 0, k;
	unsigned char t;
	for (k = 0; k < n; k++) {
		i = (i + 1) & 255;
		j = (j + S[i]) & 255;
		t = S[i];
		S[i] = S[j];
		S[j] = t;
		b[k] ^= S[(S[i] + S[j]) & 255];
	}
}
int main(void)
{
	unsigned char buf[64];
	char *k = FLAG;
	int i, r;
	unsigned chk = 0;
	scif_init();
	perf_start(EV_CYCLES);
	for (r = 0; r < 200; r++) {
		ksa((unsigned char *)k, slen(k));
		for (i = 0; i < 64; i++)
			buf[i] = (unsigned char)(i * 7 + r);
		prga(buf, 64);
		for (i = 0; i < 64; i++)
			chk = chk * 31 + buf[i];
	}
	puts_("cycles=");
	putdec(perf_read());
	puts_("\nCHK=");
	puthex(chk);
	puts_("\nDONE\n");
	return 0;
}
