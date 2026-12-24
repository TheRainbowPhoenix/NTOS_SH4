/* Tiny VM runtime for SH4CC's -obf-vm layer.
 *
 * A protected function is shipped as ARM Thumb-2 (big-endian) bytecode instead
 * of SH4 code.  At run time __vm_run() decodes the bytecode and JITs it to SH4
 * in a scratch buffer (gpSP / vxGOS style), flushes the I-cache and runs it.
 * A static SH4 disassembler sees only the JIT and an opaque blob; the real
 * logic is 16-bit Thumb, which looks tantalisingly close to SuperH but is not.
 *
 * Supported Thumb-16 subset (enough for keyed integer transforms):
 *   MOVS rd,#imm8      2000      LSLS rd,rn,#imm   0000 (imm!=0)
 *   ADDS rd,#imm8      3000      LSRS rd,rn,#imm   0800
 *   SUBS rd,#imm8      3800      ANDS rd,rm        4000
 *   ADDS rd,rn,rm      1800      EORS rd,rm        4040
 *   SUBS rd,rn,rm      1a00      ORRS rd,rm        4300
 *   BX LR              4770  (returns, result in r0)
 * VM registers r0..r7 map 1:1 onto SH4 r0..r7; inputs arrive in r0,r1,r2.
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

#ifndef VM_BUF
#define VM_BUF 0xe5200000u /* IL RAM: fast instruction-local "pram" */
#endif

void vm_icbi(u32 start, u32 end); /* writeback + invalidate (vmrt_asm.src) */

static u16 *vm_put(u16 *p, int w)
{
	*p = (u16)w;
	return p + 1;
}

/* translate Thumb-16 BE bytecode [code,code+n) into SH4 at out; returns end */
u16 *vm_jit(u16 *out, u8 *code, int n)
{
	int k, b, s;
	/* prologue: SH4 ABI args r4,r5,r6 -> VM regs r0,r1,r2 */
	out = vm_put(out, 0x6043); /* mov r4,r0 */
	out = vm_put(out, 0x6153); /* mov r5,r1 */
	out = vm_put(out, 0x6263); /* mov r6,r2 */
	for (k = 0; k + 1 < n; k += 2) {
		unsigned t = (code[k] << 8) | code[k + 1]; /* big-endian Thumb */
		int rd = t & 7, rn = (t >> 3) & 7, rm = (t >> 6) & 7, imm = t & 0xff;
		int rdi = (t >> 8) & 7;       /* rd field of the immediate-format ops */
		if ((t & 0xf800) == 0x2000) { /* MOVS rd,#imm8 (zero-extended) */
			out = vm_put(out, 0xe000 | (rdi << 8) | imm);
			if (imm & 0x80) /* SH4 mov sign-extends; Thumb does not */
				out = vm_put(out, 0x600c | (rdi << 8) | (rdi << 4)); /* extu.b */
		} else if ((t & 0xf800) == 0x3000) /* ADDS rd,#imm8 */
			out = vm_put(out, 0x7000 | (rdi << 8) | imm);
		else if ((t & 0xf800) == 0x3800) /* SUBS rd,#imm8 */
			out = vm_put(out, 0x7000 | (rdi << 8) | ((-imm) & 0xff));
		else if ((t & 0xfe00) == 0x1800) { /* ADDS rd,rn,rm */
			if (rd != rn)
				out = vm_put(out, 0x6003 | (rd << 8) | (rn << 4));
			out = vm_put(out, 0x300c | (rd << 8) | (rm << 4));
		} else if ((t & 0xfe00) == 0x1a00) { /* SUBS rd,rn,rm */
			if (rd != rn)
				out = vm_put(out, 0x6003 | (rd << 8) | (rn << 4));
			out = vm_put(out, 0x3008 | (rd << 8) | (rm << 4));
		} else if ((t & 0xffc0) == 0x4000) /* ANDS rd,rm (rm in bits5:3) */
			out = vm_put(out, 0x2009 | (rd << 8) | (rn << 4));
		else if ((t & 0xffc0) == 0x4040) /* EORS rd,rm */
			out = vm_put(out, 0x200a | (rd << 8) | (rn << 4));
		else if ((t & 0xffc0) == 0x4300) /* ORRS rd,rm */
			out = vm_put(out, 0x200b | (rd << 8) | (rn << 4));
		else if ((t & 0xf800) == 0x0000 && ((t >> 6) & 31)) { /* LSLS rd,rn,#imm */
			if (rd != rn)
				out = vm_put(out, 0x6003 | (rd << 8) | (rn << 4));
			s = (t >> 6) & 31;
			for (b = 0; b < s; b++)
				out = vm_put(out, 0x4000 | (rd << 8)); /* shll */
		} else if ((t & 0xf800) == 0x0800) {           /* LSRS rd,rn,#imm */
			if (rd != rn)
				out = vm_put(out, 0x6003 | (rd << 8) | (rn << 4));
			s = (t >> 6) & 31;
			if (!s)
				s = 32;
			for (b = 0; b < s; b++)
				out = vm_put(out, 0x4001 | (rd << 8)); /* shlr */
		} else if ((t & 0xff00) == 0x4600)             /* MOV rd,rm (low regs) */
			out = vm_put(out, 0x6003 | ((t & 7) << 8) | (((t >> 3) & 7) << 4));
		else if (t == 0x4770) { /* BX LR -> rts;nop */
			out = vm_put(out, 0x000b);
			out = vm_put(out, 0x0009);
		}
		/* anything else is skipped (compiler emits only the above) */
	}
	out = vm_put(out, 0x000b); /* safety rts;nop */
	out = vm_put(out, 0x0009);
	return out;
}

/* JIT then run: inputs a,b,c arrive as SH4 args in r0,r1,r2 of the JITed code
 * (which is exactly VM r0,r1,r2); result is VM r0 = SH4 r0. */
int __vm_run(u8 *code, int n, int a, int b, int c)
{
	u16 *buf = (u16 *)VM_BUF;
	u16 *end = vm_jit(buf, code, n);
	int (*fn)(int, int, int) = (int (*)(int, int, int))buf;

	vm_icbi((u32)buf, (u32)end);
	return fn(a, b, c);
}
