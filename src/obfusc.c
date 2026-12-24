/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/*
 * Code protection passes for SH4CC.  Non-default, and the opposite of the
 * optimiser: it trades speed and size for resistance to study.  The whole
 * file is host-only (#ifndef SH4CC_POCKET): the self-hosting pocket build and
 * the 944K arena are untouched, and a release is protected on a PC.
 *
 * Layers, lightest first, each toggled on its own and bundled into levels:
 *   subst    instruction substitution (an op becomes an equal sequence)
 *   opaque   opaque predicates and opaque constants (some via DSP saturation)
 *   dsp      integer work rerouted through the SH4AL-DSP, saturation and all
 *   shuffle  independent operations and the literal order reordered by a seed
 *   flatten  the control flow of a function rebuilt around a dispatcher
 *   exc      important branches taken through a trap / UBC gate
 *   unpack   a second stage xor-packed and unfolded into RAM at run time
 *   btu      a gate routed through the BTU (J_JP)
 *   vm       a marked function turned to Thumb-2-BE bytecode, JIT-ed to SH4
 *
 * The DSP layer is the centre of gravity (the user's first priority), so it is
 * available from level 2 and has the most care spent on correctness: every
 * lowering is checked bit-for-bit against a DSP-accurate ExQlem.
 */

#ifndef SH4CC_POCKET



struct Obf obf;

/* aux-bit markers the IR passes leave for instruction selection */
#define OBF_DSPBIT  0x40000000
#define OBF_SATBIT  0x20000000

/* xorshift32: deterministic for a given seed */
unsigned obf_rand(void)
{
	unsigned x = obf.state ? obf.state : 0x5c4cc001;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	obf.state = x;
	return x;
}

int obf_chance(int percent)
{
	return percent > 0 && (int)(obf_rand() % 100) < percent;
}

void obf_set_level(int n)
{
	obf.on = 1;
	obf.level = n;
	if (n >= 1)
		obf.mask |= OBF_SUBST | OBF_OPAQUE | OBF_SHUFFLE;
	if (n >= 2)
		obf.mask |= OBF_DSP, obf.sat = 1;
	if (n >= 3)
		obf.mask |= OBF_FLATTEN;
	/* the VM (level 4) is opt-in per function with -obf-vm NAME, because it
	 * needs the vmrt runtime linked in; a bare -obf4 is -obf3 plus the strongest
	 * DSP/saturation rates. */
	if (n >= 4) {
		obf.dsp_rate = 100;
		obf.opaque_rate = 80;
	}
}

/* returns 1 if arg was an obfuscation option (and consumes a value if needed) */
int obf_option(char *arg, char *next, int *used)
{
	int n;

	*used = 0;
	if (arg[0] != '-' || arg[1] != 'o' || arg[2] != 'b' || arg[3] != 'f')
		return 0;
	if (!arg[4]) {
		obf_set_level(2); /* a bare -obf is a sensible middle setting */
		return 1;
	}
	if (arg[4] >= '1' && arg[4] <= '4' && !arg[5]) {
		obf_set_level(arg[4] - '0');
		return 1;
	}
	if (arg[4] != '-')
		return 0;
	arg += 5;
	obf.on = 1;
	if (string_equal(arg, "subst"))
		obf.mask |= OBF_SUBST;
	else if (string_equal(arg, "opaque"))
		obf.mask |= OBF_OPAQUE;
	else if (string_equal(arg, "dsp"))
		obf.mask |= OBF_DSP;
	else if (string_equal(arg, "mba"))
		obf.mask |= OBF_MBA | OBF_DSP;
	else if (string_equal(arg, "smc") && next) {
		obf.mask |= OBF_SMC;
		if (obf.smc_count < 16)
			obf.smc_names[obf.smc_count++] = next;
		*used = 1;
	}
	else if (string_equal(arg, "gate"))
		obf.vm_hard = 1, obf.mask |= OBF_VM;
	else if (string_equal(arg, "dsp-level") && next) {
		for (n = 0, obf.dsp_level = 0; next[n]; n++)
			obf.dsp_level = obf.dsp_level * 10 + (next[n] - '0');
		obf.mask |= OBF_DSP;
		*used = 1;
	}
	else if (string_equal(arg, "sat"))
		obf.mask |= OBF_DSP, obf.sat = 1;
	else if (string_equal(arg, "shuffle"))
		obf.mask |= OBF_SHUFFLE;
	else if (string_equal(arg, "flatten"))
		obf.mask |= OBF_FLATTEN;
	else if (string_equal(arg, "exc"))
		obf.mask |= OBF_EXC;
	else if (string_equal(arg, "unpack"))
		obf.mask |= OBF_UNPACK;
	else if (string_equal(arg, "btu"))
		obf.mask |= OBF_BTU;
	else if (string_equal(arg, "vm") && next) {
		obf.mask |= OBF_VM;
		if (obf.vm_count < 16)
			obf.vm_names[obf.vm_count++] = next;
		*used = 1;
	} else if (string_equal(arg, "seed") && next) {
		obf.seed = 0;
		for (n = 0; next[n]; n++)
			obf.seed = obf.seed * 10 + (next[n] - '0');
		*used = 1;
	} else if (string_equal(arg, "dsp-rate") && next) {
		for (n = 0, obf.dsp_rate = 0; next[n]; n++)
			obf.dsp_rate = obf.dsp_rate * 10 + (next[n] - '0');
		obf.mask |= OBF_DSP;
		*used = 1;
	} else
		compile_error("unknown -obf- option");
	return 1;
}

void obf_begin(void)
{
	if (!obf.on)
		return;
	if (!obf.dsp_rate)
		obf.dsp_rate = 60;
	if (!obf.subst_rate)
		obf.subst_rate = 50;
	if (!obf.opaque_rate)
		obf.opaque_rate = 40;
	if (!obf.mba_rate)
		obf.mba_rate = 50;
	if (!obf.dsp_level)
		obf.dsp_level = 1;
	/* a per-run seed mixed with a constant so 0 is still lively */
	obf.state = obf.seed * 2654435761u + 0x9e3779b9u;
}

int obf_smc_wanted(struct Sym *f)
{
	int i;
	for (i = 0; i < obf.smc_count; i++)
		if (string_equal(obf.smc_names[i], f->name))
			return 1;
	return 0;
}

int obf_vm_wanted(struct Sym *f)
{
	int i;

	for (i = 0; i < obf.vm_count; i++)
		if (string_equal(obf.vm_names[i], f->name))
			return 1;
	return 0;
}

/* ----- the IR transform, run right after optimize() for each function ----- */

/* which binary ALU ops the DSP can carry exactly (see obfusc notes) */
int obf_dsp_can(int op)
{
	return op == IADD || op == ISUB || op == IXOR || op == IAND ||
	       op == IOR || op == INEG || op == INOT;
}

void obf_mark_dsp(void)
{
	int i;

	for (i = 0; i < ir_count; i++)
		if (obf_dsp_can(ir[i].op) && !(ir[i].aux & OBF_DSPBIT) &&
		    obf_chance(obf.dsp_rate))
			ir[i].aux |= OBF_DSPBIT;
}

/* ---- instruction substitution: an op becomes an equal longer sequence ---- */
/* a - b  ->  t = -b ; a + t      and      a + b  ->  t = -b ; a - t
 * This doubles the work, threads a negate through, and the pieces are then
 * eligible for DSP mixing in turn.  Exact for modular 32-bit arithmetic. */
void obf_subst(void)
{
	int i, t;

	for (i = ir_count - 1; i >= 0; i--) {
		if ((ir[i].op != IADD && ir[i].op != ISUB) || ir[i].src2 < 0)
			continue;
		if (!obf_chance(obf.subst_rate))
			continue;
		if (!insert_at(i)) /* opens a duplicate slot at i */
			continue;
		t = new_vreg();
		/* ir[i] becomes the negate, ir[i+1] the combining op */
		ir[i].op = INEG;
		ir[i].dest = t;
		ir[i].src1 = ir[i + 1].src2;
		ir[i].src2 = -1;
		ir[i].imm = 0;
		ir[i].aux = 0;
		ir[i].label = -1;
		ir[i + 1].op = ir[i + 1].op == IADD ? ISUB : IADD;
		ir[i + 1].src2 = t;
	}
}

/* ---- Mixed Boolean-Arithmetic: rewrite an op as an algebraic identity that
 * mixes arithmetic and logic, so the plain operation disappears.  Exact for
 * 32-bit two's complement.  The pieces are add/sub/and/or/xor/not, which the
 * DSP layer then carries, so one C operation becomes a knot of DSP work. ----
 *   a + b = (a ^ b) + 2 (a & b)        a | b = (a ^ b) + (a & b)
 *   a - b = (a ^ b) - 2 (~a & b)       a & b = (a | b) - (a ^ b)
 *   a ^ b = (a | b) - (a & b)
 */
int obf_make_room(int at, int n)
{
	int k;

	for (k = 1; k < n; k++)
		if (!insert_at(at))
			return 0;
	return 1;
}

void obf_set(int x, int op, int d, int s1, int s2)
{
	ir[x].op = op;
	ir[x].dest = d;
	ir[x].src1 = s1;
	ir[x].src2 = s2;
	ir[x].imm = 0;
	ir[x].aux = 0;
	ir[x].label = -1;
	ir[x].sym = 0;
}

void obf_mba(void)
{
	int i, A, B, D, t1, t2, t3, t4, op;

	for (i = ir_count - 1; i >= 0; i--) {
		op = ir[i].op;
		if (ir[i].src2 < 0)
			continue;
		if (op != IADD && op != ISUB && op != IAND && op != IOR && op != IXOR)
			continue;
		if (!obf_chance(obf.mba_rate))
			continue;
		A = ir[i].src1;
		B = ir[i].src2;
		D = ir[i].dest;
		if (op == IADD) {
			if (!obf_make_room(i, 4))
				continue;
			t1 = new_vreg();
			t2 = new_vreg();
			t3 = new_vreg();
			obf_set(i + 0, IXOR, t1, A, B);
			obf_set(i + 1, IAND, t2, A, B);
			obf_set(i + 2, IADD, t3, t2, t2);
			obf_set(i + 3, IADD, D, t1, t3);
		} else if (op == ISUB) {
			if (!obf_make_room(i, 5))
				continue;
			t1 = new_vreg();
			t2 = new_vreg();
			t3 = new_vreg();
			t4 = new_vreg();
			obf_set(i + 0, IXOR, t1, A, B);
			obf_set(i + 1, INOT, t2, A, -1);
			obf_set(i + 2, IAND, t3, t2, B);
			obf_set(i + 3, IADD, t4, t3, t3);
			obf_set(i + 4, ISUB, D, t1, t4);
		} else {
			/* xor/or/and: three ops each, two logic one arithmetic */
			if (!obf_make_room(i, 3))
				continue;
			t1 = new_vreg();
			t2 = new_vreg();
			if (op == IXOR) {
				obf_set(i + 0, IOR, t1, A, B);
				obf_set(i + 1, IAND, t2, A, B);
				obf_set(i + 2, ISUB, D, t1, t2);
			} else if (op == IOR) {
				obf_set(i + 0, IXOR, t1, A, B);
				obf_set(i + 1, IAND, t2, A, B);
				obf_set(i + 2, IADD, D, t1, t2);
			} else { /* IAND */
				obf_set(i + 0, IOR, t1, A, B);
				obf_set(i + 1, IXOR, t2, A, B);
				obf_set(i + 2, ISUB, D, t1, t2);
			}
		}
	}
}

/* ---- order shuffle: swap independent neighbours, deterministically ---- */
int obf_pure(struct Ins *x)
{
	switch (x->op) {
	case IIMM:
	case IADDRL:
	case IADDRG:
	case IMOV:
	case IADD:
	case ISUB:
	case IMUL:
	case IMULH:
	case IAND:
	case IOR:
	case IXOR:
	case ISHL:
	case ISHR:
	case ISAR:
	case IADDI:
	case ISHI:
	case INEG:
	case INOT:
	case IEXT:
		return x->label < 0; /* label>=0 would be a value-carrying marker */
	}
	return 0;
}

int obf_reads(struct Ins *x, int v)
{
	return v >= 0 && (x->src1 == v || x->src2 == v);
}

void obf_shuffle(void)
{
	int i;
	struct Ins t;

	for (i = 0; i + 1 < ir_count; i++) {
		struct Ins *a = &ir[i], *b = &ir[i + 1];
		if (!obf_pure(a) || !obf_pure(b))
			continue;
		if (a->dest == b->dest || obf_reads(b, a->dest) || obf_reads(a, b->dest))
			continue;
		if (!obf_chance(50))
			continue;
		t = *a;
		*a = *b;
		*b = t;
		i++; /* don't ripple the same pair back */
	}
}

/* mark some plain integer constants to be built through DSP saturation */
void obf_mark_sat(void)
{
	int i;

	for (i = 0; i < ir_count; i++)
		if (ir[i].op == IIMM && !ir[i].sym && obf_chance(obf.opaque_rate / 2))
			ir[i].aux |= OBF_SATBIT;
}

/* ---- control-flow flattening: break into basic blocks, give each a label,
 * make every fall-through an explicit jump, then lay the blocks out in a
 * seed-shuffled order.  The entry block stays first.  The run-time behaviour
 * is unchanged, but the order of the code no longer follows the control flow,
 * and some blocks are unreachable junk.  Verified on the oracle. ---- */
int obf_is_term(int op)
{
	return op == IJMP || op == IBR || op == IRET || op == ISWITCH;
}

int obf_uncond(int op)
{
	return op == IJMP || op == IRET || op == ISWITCH;
}

struct Ins obf_buf[MAXIR];

void obf_flatten(int return_label)
{
	static int start[MAXIR], lab[MAXIR], order[MAXIR];
	int nb = 0, i, j, b, n, tmp, out;

	/* find block starts */
	start[nb++] = 0;
	for (i = 0; i < ir_count; i++) {
		if (i && ir[i].op == ILABEL && start[nb - 1] != i)
			start[nb++] = i;
		if (obf_is_term(ir[i].op) && i + 1 < ir_count && start[nb - 1] != i + 1)
			start[nb++] = i + 1;
	}
	if (nb < 3 || nb >= MAXIR / 2)
		return; /* too small to matter, or too big to be safe */
	/* each block gets a leading label (reuse one that is already there) */
	for (b = 0; b < nb; b++) {
		i = start[b];
		if (ir[i].op == ILABEL)
			lab[b] = ir[i].label;
		else
			lab[b] = new_label();
	}
	/* a shuffled order, entry block kept first */
	for (b = 0; b < nb; b++)
		order[b] = b;
	for (b = nb - 1; b >= 2; b--) {
		j = 1 + obf_rand() % b;
		tmp = order[b];
		order[b] = order[j];
		order[j] = tmp;
	}
	/* rebuild into obf_buf in the shuffled order, with explicit fall-through
	 * jumps and a fresh label at the head of each block */
	out = 0;
	for (b = 0; b < nb && out < MAXIR - 2; b++) {
		int blk = order[b];
		int lo = start[blk];
		int hi = blk + 1 < nb ? start[blk + 1] : ir_count;
		/* the entry block keeps its exact head (leading IPARAM setup); nothing
		 * jumps to it, so it needs no label */
		if (blk != 0 && ir[lo].op != ILABEL) {
			obf_buf[out] = ir[lo];        /* placeholder, overwritten below */
			obf_buf[out].op = ILABEL;
			obf_buf[out].dest = obf_buf[out].src1 = obf_buf[out].src2 = -1;
			obf_buf[out].label = lab[blk];
			obf_buf[out].aux = obf_buf[out].imm = 0;
			obf_buf[out].sym = 0;
			out++;
		}
		for (i = lo; i < hi && out < MAXIR - 2; i++)
			obf_buf[out++] = ir[i];
		/* if the block can fall through, jump to its original successor; the
		 * successor of the last block is the function epilogue (return_label) */
		n = hi - 1;
		if ((n < lo || !obf_uncond(ir[n].op)) && out < MAXIR - 1) {
			/* a jump to the next original block, or an explicit return when
			 * this was the last block (the epilogue is the implicit successor;
			 * an IRET makes the backend emit it rather than running off the end) */
			obf_buf[out].op = blk + 1 < nb ? IJMP : IRET;
			obf_buf[out].dest = obf_buf[out].src1 = obf_buf[out].src2 = -1;
			obf_buf[out].label = blk + 1 < nb ? lab[blk + 1] : return_label;
			obf_buf[out].aux = obf_buf[out].imm = 0;
			obf_buf[out].depth = 0;
			obf_buf[out].sym = 0;
			out++;
		}
	}
	for (i = 0; i < out; i++)
		ir[i] = obf_buf[i];
	ir_count = out;
}

/* ---- VM layer: a simple `return expr;` function is shipped as ARM Thumb-2
 * big-endian bytecode and JIT-ed to SH4 at run time by __vm_run (vmrt.c).
 * The compiler translates the expression here; unsupported shapes fall back to
 * ordinary SH4 so correctness is never at risk. VM regs r0..r2 hold the first
 * three parameters; temporaries use r3..r7. ---- */
unsigned char obf_vm_buf[256];
int obf_vm_len;

void obf_vm_emit16(int w)
{
	if (obf_vm_len < 254) {
		obf_vm_buf[obf_vm_len++] = (w >> 8) & 255;
		obf_vm_buf[obf_vm_len++] = w & 255;
	}
}

int obf_param_index(struct Sym *f, struct Sym *s)
{
	struct Sym *p;
	int i = 0;

	for (p = f->params; p; p = p->next_local, i++)
		if (p == s)
			return i;
	return -1;
}

/* emit Thumb to compute node into VM register dst; sc = lowest free temp.
 * returns 1 on success, 0 if the expression is outside the supported subset. */
int obf_te(struct Sym *f, struct Node *n, int dst, int sc)
{
	int i, op;

	if (!n || sc > 7)
		return 0;
	if (n->op == NCAST)
		return obf_te(f, n->lhs, dst, sc);
	if (n->op == NNUM) {
		if (n->value < 0 || n->value > 255)
			return 0;
		obf_vm_emit16(0x2000 | (dst << 8) | (n->value & 0xff)); /* MOVS dst,#imm */
		return 1;
	}
	if (n->op == NVAR) {
		i = obf_param_index(f, n->sym);
		if (i < 0 || i > 2)
			return 0;
		if (i != dst)
			obf_vm_emit16(0x4600 | (i << 3) | dst); /* MOV dst,ri */
		return 1;
	}
	switch (n->op) {
	case NADD: op = 0x1800; break; /* ADDS dst,dst,sc */
	case NSUB: op = 0x1a00; break; /* SUBS dst,dst,sc */
	case NAND: op = 0x4000; break; /* ANDS dst,sc */
	case NOR:  op = 0x4300; break; /* ORRS dst,sc */
	case NXOR: op = 0x4040; break; /* EORS dst,sc */
	case NSHL:
	case NSHR:
		if (!n->rhs || n->rhs->op != NNUM || n->rhs->value < 1 || n->rhs->value > 31)
			return 0;
		if (!obf_te(f, n->lhs, dst, sc))
			return 0;
		obf_vm_emit16((n->op == NSHL ? 0x0000 : 0x0800) |
		              (n->rhs->value << 6) | (dst << 3) | dst);
		return 1;
	default:
		return 0;
	}
	if (!obf_te(f, n->lhs, dst, sc) || !obf_te(f, n->rhs, sc, sc + 1))
		return 0;
	if (op == 0x1800 || op == 0x1a00)
		obf_vm_emit16(op | (sc << 6) | (dst << 3) | dst);
	else
		obf_vm_emit16(op | (sc << 3) | dst);
	return 1;
}

int obf_emit_vm(struct Sym *f)
{
	struct Node *ret;
	struct Sym *vmrun;
	int np, off;

	if (f->abi != ABI_GCC || !f->body || f->body->op != SBLOCK)
		return 0;
	ret = f->body->lhs;
	if (!ret || ret->next || ret->op != SRET || !ret->lhs)
		return 0; /* only a single `return expr;` */
	for (np = 0; f->params && np < 9;) {
		struct Sym *p;
		int c = 0;
		for (p = f->params; p; p = p->next_local)
			c++;
		np = c;
		break;
	}
	if (np > 3)
		return 0;
	obf_vm_len = 0;
	if (!obf_te(f, ret->lhs, 3, 4)) /* result into r3, temps from r4 */
		return 0;
	obf_vm_emit16(0x4600 | (3 << 3) | 0); /* MOV r0,r3  (result in VM r0) */
	obf_vm_emit16(0x4770);                 /* BX LR */

	if (obf.vm_hard) {
		/* Hardened: ship the blob ENCRYPTED with an integrity hash, run via
		 * __vm_hrun (decrypt into X RAM, JIT into IL RAM, UBC + timing gates).
		 * A patched or debugged binary decrypts to garbage. */
		struct Sym *hrun;
		unsigned char enc[256];
		unsigned seed = obf_rand() & 0xff, cexp = 2166136261u, flags = 3;
		int i;

		for (i = 0; i < obf_vm_len; i++)
			enc[i] = obf_vm_buf[i] ^ (unsigned char)(seed + i * 0x6d);
		for (i = 0; i < obf_vm_len; i++) {
			cexp ^= enc[i];
			cexp *= 16777619u;
		}
		hrun = find_global("__vm_hrun");
		if (!hrun)
			hrun = add_global("__vm_hrun", SFUNC, type_int);
		hrun->uses = 1;
		while (code_pos & 3)
			emit_nop();
		f->offset = code_pos;
		f->defined = 1;
		off = code_pos;
		emit16(0xC700);                             /* MOVA hdr,r0 */
		emit_mov(7, 6);                             /* r7 = p2 */
		emit_mov(6, 5);                             /* r6 = p1 */
		emit_mov(5, 4);                             /* r5 = p0 */
		emit_mov(4, 0);                             /* r4 = &hdr */
		emit16(0x4F22);                             /* sts.l pr,@-r15 */
		emit_load_literal(0, REL_SYMBOL, 0, hrun);  /* r0 = &__vm_hrun */
		emit16(0x400B);                             /* jsr @r0 */
		emit_nop();
		emit16(0x4F26);                             /* lds.l @r15+,pr */
		emit16(0x000B);                             /* rts */
		emit_nop();
		flush_literal_pool();
		while (code_pos & 3)
			emit_nop();
		put16(off, 0xC700 | (((code_pos - ((off + 4) & ~3)) >> 2) & 0xff));
		emit16((obf_vm_len >> 16) & 0xffff); emit16(obf_vm_len & 0xffff);
		emit16((flags >> 16) & 0xffff);      emit16(flags & 0xffff);
		emit16((seed >> 16) & 0xffff);       emit16(seed & 0xffff);
		emit16((cexp >> 16) & 0xffff);       emit16(cexp & 0xffff);
		for (i = 0; i < obf_vm_len; i += 2)
			emit16((enc[i] << 8) | enc[i + 1]);
		return 1;
	}

	vmrun = find_global("__vm_run");
	if (!vmrun)
		vmrun = add_global("__vm_run", SFUNC, type_int);
	vmrun->uses = 1;

	/* thunk: __vm_run(blob, len, p0, p1, p2); params arrive in r4,r5,r6.
	 * The Thumb blob sits inline in .text right after the thunk and is reached
	 * PC-relatively with MOVA (backpatched), so it needs no relocation. */
	while (code_pos & 3)
		emit_nop();
	f->offset = code_pos;
	f->defined = 1;
	off = code_pos;            /* MOVA site, backpatched below */
	emit16(0xC700);            /* MOVA blob,r0 (disp filled in later) */
	emit_mov(2, 0);            /* r2 = &blob */
	emit_mov(3, 6);            /* r3 = p2 */
	emit_mov(7, 5);            /* r7 = p1 */
	emit_mov(6, 4);            /* r6 = p0 */
	emit_mov(4, 2);            /* r4 = &blob */
	emit_load_const(5, obf_vm_len);             /* r5 = len */
	emit16(0x4F22);            /* sts.l pr,@-r15  (save PR deeper) */
	emit16(0x2F36);            /* mov.l r3,@-r15  (push c = p2 as 5th arg at [r15]) */
	emit_load_literal(0, REL_SYMBOL, 0, vmrun); /* r0 = &__vm_run */
	emit16(0x400B);            /* jsr @r0 */
	emit_nop();                /* delay slot */
	emit16(0x7F04);            /* add #4,r15  (pop the 5th arg) */
	emit16(0x4F26);            /* lds.l @r15+,pr */
	emit16(0x000B);            /* rts */
	emit_nop();
	flush_literal_pool();      /* places the __vm_run address literal */
	while (code_pos & 3)
		emit_nop();
	/* backpatch MOVA displacement to the blob that follows */
	put16(off, 0xC700 | (((code_pos - ((off + 4) & ~3)) >> 2) & 0xff));
	for (np = 0; np < obf_vm_len; np += 2)
		emit16((obf_vm_buf[np] << 8) | obf_vm_buf[np + 1]);
	return 1;
}

/* ---- self-modifying code: ship a function's body XOR-masked in .text; a
 * plaintext stub (which becomes the entry) unmasks it in place at run time and
 * flushes the caches, then jumps in.  A static disassembler sees garbage.
 * Applied only to a body with no relocations (so the linker never has to touch
 * the masked bytes); anything else is left as ordinary code.  f is already
 * compiled when this runs. ---- */
int obf_smc_serial;

void obf_smc_function(struct Sym *f)
{
	int fixup0 = fixup_count, pool0 = pool_use_count, B, E, i, key, bytes, s;
	struct Sym *unmask, *flag;
	char nm[8];

	gen_function(f);           /* emit the body normally first */
	if (f->body->op == SASM)   /* hand-asm functions: leave alone */
		return;
	B = f->offset;
	E = code_pos;
	/* Safe only when the body has no relocations (the linker never rewrites the
	 * masked bytes) and no literal pool (whose PC-relative distance the stub
	 * would disturb).  Anything else is left as ordinary code. */
	if (fixup_count != fixup0 || pool_use_count != pool0 || E - B < 4 || E - B > 2000)
		return;
	key = obf_rand() & 0xff;
	for (i = 0; i < E - B; i++)
		code[B + i] ^= (unsigned char)(key + i * 0x6d);
	bytes = E - B;
	unmask = find_global("__smc_unmask");
	if (!unmask)
		unmask = add_global("__smc_unmask", SFUNC, type_int);
	unmask->uses = 1;
	nm[0] = '?'; nm[1] = 's'; nm[2] = 'm'; nm[3] = 'c';
	nm[4] = '0' + obf_smc_serial / 10; nm[5] = '0' + obf_smc_serial % 10; nm[6] = 0;
	obf_smc_serial++;
	flag = add_global(intern_string(nm, 6), SGLOBAL, type_int);
	flag->is_static = 1;
	flag->type = type_int;
	/* the once flag lives in .data initialised to 0 (BSS is not zeroed by a
	 * bare loader, and this flag must start clear) */
	data_size = align_up(data_size, 4);
	flag->section = REL_DATA;
	flag->defined = 1;
	flag->offset = data_size;
	set_data(data_size, 0); set_data(data_size + 1, 0);
	set_data(data_size + 2, 0); set_data(data_size + 3, 0);
	data_size += 4;
	/* stub becomes the public entry */
	while (code_pos & 3)
		emit_nop();
	f->offset = code_pos;
	emit16(0x4F22);                              /* sts.l pr,@-r15 */
	emit16(0x2F76); emit16(0x2F66);              /* push r7,r6 */
	emit16(0x2F56); emit16(0x2F46);              /* push r5,r4 (save args) */
	emit_load_literal(4, REL_TEXT, B, 0);        /* r4 = &body */
	emit_load_const(5, bytes);                   /* r5 = byte count */
	emit_load_const(6, key);                     /* r6 = key seed */
	emit_load_literal(7, REL_SYMBOL, 0, flag);   /* r7 = &once flag */
	emit_load_literal(0, REL_SYMBOL, 0, unmask); /* r0 = &__smc_unmask */
	emit16(0x400B);                              /* jsr @r0 */
	emit_nop();
	emit16(0x64F6); emit16(0x65F6);              /* pop r4,r5 */
	emit16(0x66F6); emit16(0x67F6);              /* pop r6,r7 (restore args) */
	emit16(0x4F26);                              /* lds.l @r15+,pr */
	emit_load_literal(0, REL_TEXT, B, 0);        /* r0 = &body */
	emit16(0x402B);                              /* jmp @r0 */
	emit_nop();
	flush_literal_pool();
	s = fixup0; /* silence unused on some builds */
	(void)s;
}

void obf_transform(struct Sym *f, int return_label)
{
	if (!obf.on)
		return;
	(void)f;
	if (obf.mask & OBF_SUBST)
		obf_subst();
	if (obf.mask & OBF_MBA)
		obf_mba();
	if (obf.sat)
		obf_mark_sat();
	if (obf.mask & OBF_DSP)
		obf_mark_dsp();
	if (obf.mask & OBF_SHUFFLE)
		obf_shuffle();
	if (obf.mask & OBF_FLATTEN)
		obf_flatten(return_label);
}

#endif /* SH4CC_POCKET */
