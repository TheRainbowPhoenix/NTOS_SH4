/* SMC runtime: unmask a function body in place once, then flush caches. */
typedef unsigned char u8;
typedef unsigned int u32;
void vm_icbi(u32 start, u32 end); /* OCBWB + ICBI (vmrt_asm.src) */
void __smc_unmask(u8 *p, int n, int key, int *once)
{
	int i;
	if (*once)
		return; /* already unmasked */
	for (i = 0; i < n; i++)
		p[i] ^= (u8)(key + i * 0x6d);
	vm_icbi((u32)p, (u32)p + n);
	*once = 1;
}
