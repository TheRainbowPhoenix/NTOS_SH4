#include "../harness/exw.h"
/* ARC4 over a compiled-in message, keyed by the flag. Prints ciphertext hex
 * and a rolling checksum so a run can be checked against the plain build. */
#ifndef FLAG
#define FLAG "CTF{default_key}"
#endif
#ifndef MSG
#define MSG "The quick brown fox jumps over the lazy dog, 0123456789!"
#endif
static unsigned char S[256];
static void arc4_init(unsigned char *key, int klen)
{
	int i, j;
	unsigned char t;
	for (i = 0; i < 256; i++)
		S[i] = (unsigned char)i;
	for (i = 0, j = 0; i < 256; i++) {
		j = (j + S[i] + key[i % klen]) & 255;
		t = S[i];
		S[i] = S[j];
		S[j] = t;
	}
}
static void arc4(unsigned char *buf, int n)
{
	int i = 0, j = 0, k;
	unsigned char t;
	for (k = 0; k < n; k++) {
		i = (i + 1) & 255;
		j = (j + S[i]) & 255;
		t = S[i];
		S[i] = S[j];
		S[j] = t;
		buf[k] ^= S[(S[i] + S[j]) & 255];
	}
}
static int slen(char *s)
{
	int n = 0;
	while (s[n])
		n++;
	return n;
}
int main(void)
{
	unsigned char buf[80];
	char *m = MSG, *k = FLAG;
	int i, n = slen(m);
	unsigned chk = 0;
	scif_init();
	for (i = 0; i < n; i++)
		buf[i] = (unsigned char)m[i];
	arc4_init((unsigned char *)k, slen(k));
	arc4(buf, n);
	puts_("CT=");
	for (i = 0; i < n; i++) {
		putc_("0123456789abcdef"[buf[i] >> 4]);
		putc_("0123456789abcdef"[buf[i] & 15]);
		chk = chk * 31 + buf[i];
	}
	puts_("\nCHK=");
	puthex(chk);
	puts_("\nDONE\n");
	return 0;
}
