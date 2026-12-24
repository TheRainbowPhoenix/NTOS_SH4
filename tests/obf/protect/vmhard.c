/* Hardened VM runtime for SH4CC's -obf-gate layer (anti-copy / IP protection).
 *
 * A protected function is shipped as an ENCRYPTED Thumb-2-BE blob plus a small
 * header.  At run time __vm_hrun():
 *   1. hashes the encrypted blob (FNV-1a) and compares with the embedded
 *      expected hash -- any patch to the blob changes the hash;
 *   2. optionally measures its own run time with the performance counter and
 *      corrupts the result if execution is being single-stepped;
 *   3. optionally folds in a value produced by a UBC break handler (a hardware
 *      exception gate), so stealing / stepping the UBC breaks it;
 *   4. decrypts the blob into the DSP X RAM ("pram") with key XOR keystream XOR
 *      correction -- correction is 0 only when nothing was tampered;
 *   5. JITs the decrypted Thumb-2 into IL RAM and runs it.
 * A cracked, patched or debugged binary quietly computes garbage.
 *
 * The decrypt/JIT (and the UBC gate) run once per blob; the result stays in
 * IL RAM for subsequent calls.
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

u16 *vm_jit(u16 *out, u8 *code, int n); /* from vmrt.c */
void vm_icbi(u32 start, u32 end);       /* from vmrt_asm.src */
u32 ubc_gate(void);                     /* from vmhard_asm.src; 0 when healthy */

#define X_RAM  0xe5000000u /* decrypted blob (DSP X memory) */
#define IL_RAM 0xe5200000u /* JIT output (fast instruction-local RAM) */

#define VMH_UBC        1
#define VMH_TIMING     2
#define VMH_TIMING_MAX 2000000u /* generous; single-stepping is orders above */

#define CCBR0  (*(volatile u32 *)0xff200800)
#define PMCTR0 (*(volatile u32 *)0xfc100000)
#define PMCAT  (*(volatile u32 *)0xfc100008)

static u32 rd_be(u8 *p)
{
	return (p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3];
}

static u32 fnv(u8 *p, int n)
{
	u32 h = 2166136261u;
	int i;
	for (i = 0; i < n; i++) {
		h ^= p[i];
		h *= 16777619u;
	}
	return h;
}

/* header: len, flags, seed, cexp (big-endian u32 each), then len enc bytes */
int __vm_hrun(u8 *hdr, int a, int b, int c)
{
	int len = (int)rd_be(hdr);
	u32 flags = rd_be(hdr + 4), seed = rd_be(hdr + 8), cexp = rd_be(hdr + 12);
	u8 *enc = hdr + 16;
	u8 *plain = (u8 *)X_RAM;
	u16 *code = (u16 *)IL_RAM;
	u32 corr, t0 = 0;
	int i;
	int (*fn)(int, int, int) = (int (*)(int, int, int))IL_RAM;
	static u8 *cached_hdr;

	if (hdr == cached_hdr) /* already decrypted + JITed into IL RAM */
		return fn(a, b, c);

	if (flags & VMH_TIMING) {
		CCBR0 = (0x200u << 6) | 9;
		PMCAT = 2;
		t0 = PMCTR0;
	}
	corr = fnv(enc, len) ^ cexp; /* 0 unless the blob was patched */
	if (flags & VMH_UBC)
		corr ^= ubc_gate(); /* 0 unless the gate was stolen  */
	for (i = 0; i < len; i++)
		plain[i] = enc[i] ^ (u8)(seed + i * 0x6d) ^ (u8)(corr >> ((i & 3) * 8));
	if ((flags & VMH_TIMING) && PMCTR0 - t0 > VMH_TIMING_MAX)
		plain[0] ^= 0x5a; /* too slow (stepped): corrupt it */
	vm_icbi(X_RAM, X_RAM + len);
	vm_jit(code, plain, len);
	vm_icbi(IL_RAM, IL_RAM + 4 * len + 16);
	cached_hdr = hdr;
	return fn(a, b, c);
}
