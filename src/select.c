/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* SH instructions for one function. Args in r4-r7, result in r0. Values in
   the frame pass through r0 and r1, which the allocator then leaves free. */

void emit_load(int size, int uns, int d, int base, int off)
{
	if (!fits_displacement(size, off)) {
		emit_load_const(d, off);
		emit_rr(0x300C, d, base);
		base = d;
		off = 0;
	}
	if (size == 4)
		emit16(0x5000 | (d << 8) | (base << 4) | (off >> 2));
	else {
		if (off) {
			emit16((size == 1 ? 0x8400 : 0x8500) | (base << 4) | (off >> (size - 1)));
			base = 0;
		} else {
			emit_rr(size == 1 ? 0x6000 : 0x6001, d, base);
			base = d;
		}
		if (uns)
			emit_rr(size == 1 ? 0x600C : 0x600D, d, base);
		else
			emit_mov(d, base);
	}
}

void emit_store(int size, int s, int base, int off)
{
	if (!fits_displacement(size, off)) {
		emit_load_const(1, off);
		emit_rr(0x300C, 1, base);
		base = 1;
		off = 0;
	}
	if (size == 4)
		emit16(0x1000 | (base << 8) | (s << 4) | (off >> 2));
	else if (off) {
		emit_mov(0, s);
		emit16((size == 1 ? 0x8000 : 0x8100) | (base << 4) | (off >> (size - 1)));
	} else
		emit_rr(size == 1 ? 0x2000 : 0x2001, base, s);
}

int locals_at;    /* the declared objects lie above the spilled values */
int arguments_at; /* the incoming ones */
int extra_at;     /* those for "..." from there */
int pushed;       /* registers that join them */

/* What IIMM, IADDRG and IADDRL compute, into r alone */
void emit_known(int r, struct Ins *x)
{
	int k;

	if (x->op == IIMM)
		emit_load_const(r, x->imm);
	else if (x->op == IADDRG)
		emit_load_literal(r, x->aux, x->imm, x->aux == REL_SYMBOL ? x->sym : 0);
	else {
		k = x->imm + locals_at;
		if (x->aux) /* the arguments for "..." */
			k = arguments_at + extra_at;
		if (k <= 254) {
			emit_mov(r, 15);
			for (; k > 0; k -= 127)
				emit_add_imm(r, k > 127 ? 127 : k);
		} else {
			emit_load_const(r, k);
			emit_rr(0x300C, r, 15);
		}
	}
}

int source_reg(int v, int scratch)
{
	if (reg_of[v] >= 0)
		return reg_of[v];
	if (spill_slot[v] < -1)
		emit_known(scratch, &ir[-2 - spill_slot[v]]);
	else
		emit_load(4, 0, scratch, 15, spill_slot[v]);
	return scratch;
}

/* A result for the frame goes to r0 first, store_dest() puts it there */
int dest_reg(int v)
{
	return reg_of[v] < 0 ? 0 : reg_of[v];
}

void store_dest(int v)
{
	if (reg_of[v] < 0)
		emit_store(4, 0, 15, spill_slot[v]);
}

/* Copy a register to r0, unless r0 still has it from the last time */
void emit_to_r0(int a)
{
	int at, regs, op;

	for (at = code_pos - 2; a && at >= label_barrier && at >= code_pos - 24;
	     at -= 2) {
		op = get16(at);
		if (op == (0x6003 | (a << 4)))
			return;
		regs = registers_of(op);
		if (!regs ? (op & 0xF900) != 0x8900 && op : regs >> 16 & (1 | 1 << a))
			break;
	}
	emit_mov(0, a);
}

/* T value for true */
int emit_compare(struct Ins *x)
{
	int a = source_reg(x->src1, 0);
	int c = x->aux;
	int b;

	if (x->src2 < 0) {
		if (c >= CTZ) {
			emit_to_r0(a);
			emit16(0xC800 | x->imm);
			return c == CTZ;
		}
		if (x->imm) {
			emit_to_r0(a);
			emit16(0x8800 | (x->imm & 255));
			return c == CEQ;
		}
		if (c == CEQ || c == CNE) {
			/* counting down to 0 is one instruction */
			if (code_pos - 2 >= delay_barrier &&
			    get16(code_pos - 2) == (0x70FF | (a << 8))) {
				code_pos -= 2;
				emit16(0x4010 | (a << 8));
			} else
				emit_rr(0x2008, a, a);
			return c == CEQ;
		}
		if (c == CGT || c == CLE) {
			emit16(0x4015 | (a << 8));
			return c == CGT;
		}
		emit16(0x4011 | (a << 8));
		return c == CGE;
	}
	b = source_reg(x->src2, 1);
	if (c >= CTZ) {
		emit_rr(0x2008, a, b);
		return c == CTZ;
	}
	if (c == CEQ || c == CNE) {
		emit_rr(0x3000, a, b);
		return c == CEQ;
	}
	if (c == CGE || c == CLT) {
		emit_rr(0x3003, a, b);
		return c == CGE;
	}
	if (c == CGT || c == CLE) {
		emit_rr(0x3007, a, b);
		return c == CGT;
	}
	if (c == CHS || c == CLO) {
		emit_rr(0x3002, a, b);
		return c == CHS;
	}
	emit_rr(0x3006, a, b);
	return c == CHI;
}

/* See shift_cost() for the shifts made of one or two instructions */
void emit_shift(int r, int n, int kind)
{
	int base = (kind ? 0x4001 : 0x4000) | (r << 8);
	int step;

	if (shift_cost(n, kind) == 3) {
		emit_mov_imm(1, kind ? -n : n);
		emit_rr(kind == 2 ? 0x400C : 0x400D, r, 1);
	} else if (n == 31) {
		/* the sign bit goes to T */
		emit16(0x4000 | (r << 8));
		if (kind == 2)
			emit_rr(0x300A, r, r);
		else
			emit16(0x0029 | (r << 8));
	} else if (kind == 2) {
		if (n == 16) {
			emit_rr(0x6009, r, r);
			emit_rr(0x600F, r, r);
		} else
			while (n--)
				emit16(0x4021 | (r << 8));
	} else
		while (n) {
			step = n >= 16 ? 16 : n >= 8 ? 8 : n >= 2 ? 2 : 1;
			emit16(base | (step == 16 ? 0x28 : step == 8 ? 0x18 : step == 2 ? 8 : 0));
			n -= step;
		}
}

int alu_opcode(int op)
{
	if (op == IADD)
		return 0x300C;
	if (op == ISUB)
		return 0x3008;
	if (op == IAND)
		return 0x2009;
	if (op == IOR)
		return 0x200B;
	if (op == IXOR)
		return 0x200A;
	if (op == ISAR)
		return 0x400C;
	return 0x400D;
}

/* Moves that happen at the same time. No register is written twice. */
int move_to[8], move_from[8], move_count;
void add_move(int to, int from)
{
	if (to != from) {
		move_to[move_count] = to;
		move_from[move_count++] = from;
	}
}

void emit_moves(void)
{
	int i, j, busy, r;

	while (move_count) {
		busy = 0;
		for (i = 0; i < move_count; i++)
			busy |= 1 << move_from[i];
		for (i = 0; i < move_count && (busy >> move_to[i] & 1); i++)
			;
		if (i == move_count) { /* a ring, break it */
			for (j = 0; j < move_count; j++)
				busy |= 1 << move_to[j];
			for (r = 0; busy >> r & 1; r++)
				;
			emit_mov(r, move_from[0]);
			j = move_from[0];
			for (i = 0; i < move_count; i++)
				if (move_from[i] == j)
					move_from[i] = r;
			continue;
		}
		emit_mov(move_to[i], move_from[i]);
		move_count--;
		move_to[i] = move_to[move_count];
		move_from[i] = move_from[move_count];
	}
}

int table_pos[TABLE_FIX_MAX];
int table_label[TABLE_FIX_MAX];
int table_base[TABLE_FIX_MAX]; /* where BRAF counts from */
int table_count;
int wide_tables; /* halfword entries, when some case is over 510 bytes away */
void emit_switch(struct Ins *x)
{
	int i, at, from;

	emit_mov(1, source_reg(x->src1, 1));
	if (x->imm) {
		if (x->imm >= -127 && x->imm <= 128)
			emit_add_imm(1, -x->imm);
		else {
			emit_load_const(0, -x->imm);
			emit_rr(0x300C, 1, 0);
		}
	}
	emit_load_const(0, x->aux - 1);
	emit_rr(0x3006, 1, 0); /* cmp/hi r0,r1 */
	emit_jump(1, x->label);
	if (wide_tables)
		emit16(0x4100); /* shll r1 */
	at = code_pos;
	emit16(0xC700); /* mova table,r0 */
	if (wide_tables)
		emit16(0x011D); /* mov.w @(r0,r1),r1 */
	else {
		emit16(0x011C); /* mov.b @(r0,r1),r1 */
		emit16(0x611C); /* extu.b r1,r1 */
		emit16(0x4100);
	}
	emit16(0x0123); /* braf r1 */
	emit_nop();
	from = code_pos;
	if (pool_distance() > 900 - 2 * x->aux)
		flush_literal_pool();
	if (code_pos & 2)
		emit_nop();
	put16(at, 0xC700 | ((code_pos - ((at & ~3) + 4)) >> 2));
	for (i = 0; i < x->aux; i++) {
		if (table_count >= TABLE_FIX_MAX)
			compile_error("switch tables too large");
		table_pos[table_count] = code_pos + (wide_tables ? 0 : i & 1);
		table_base[table_count] = from;
		table_label[table_count++] = switch_labels[x->depth + i];
		if (wide_tables || i & 1 || i == x->aux - 1) {
			emit16(0);
			mark_code(code_pos - 2, DATA_W);
		}
	}
	delay_barrier = code_pos;
}

/* Nonzero when some entry needs more room */
int fill_tables(void)
{
	int i, d;

	for (i = 0; i < table_count; i++) {
		d = label_pos[table_label[i]] - table_base[i];
		if (wide_tables)
			put16(table_pos[i], d);
		else {
			if (d < 0 || d > 510)
				return 1;
			code[table_pos[i]] = d >> 1;
		}
	}
	return 0;
}

int saved_mask, leaf, frame_size;
void emit_adjust_sp(int n);
void emit_epilogue(void)
{
	int i;

	emit_adjust_sp(frame_size);
	if (!leaf)
		emit16(0x4F26);
	for (i = 14; i >= 8; i--)
		if ((saved_mask >> i) & 1)
			emit_pop(i);
	emit_adjust_sp(4 * pushed);
}

void emit_return(void)
{
	int k;

	emit_epilogue();
	k = take_delay_slot(0, 0);
	emit16(0x000B);
	emit16(k);
	delay_barrier = code_pos;
}

/* bytes at the bottom of the frame that a call uses */
int call_area(struct Ins *x)
{
	int n = x->aux - (x->src2 >> 1);

	if (n < 4)
		n = 4;
	return x->src2 & 1 ? 4 * n : 4 * (n - 4); /* Microsoft leaves room for the four in registers */
}

/* jump over the literals if they would get too far away */
void break_pool(int limit)
{
	int k;

	if (pool_distance() <= limit)
		return;
	k = new_label();
	emit_jump(0, k);
	flush_literal_pool();
	label_pos[k] = code_pos;
}

void emit_arguments(struct Ins *x)
{
	int i, v, n = x->aux - (x->src2 >> 1), pass;

	for (i = 4; i < n; i++) {
		v = call_args[x->imm + i];
		if (i > 32)
			break_pool(940); /* structures by value: a long row of far places */
		if (v >= 0)
			emit_store(4, source_reg(v, 0), 15, 4 * (i - (x->src2 & 1 ? 0 : 4)));
	}
	for (pass = 0; pass < 2; pass++) {
		for (i = 0; i < x->aux; i++) {
			v = call_args[x->imm + i];
			if (v < 0 || (i >= 4 && i < n))
				continue;
			if (reg_of[v] >= 0 && !pass)
				add_move(i < n ? 4 + i : 2, reg_of[v]);
			else if (reg_of[v] < 0 && pass)
				source_reg(v, i < n ? 4 + i : 2);
		}
		if (!pass)
			emit_moves();
	}
}

/* The incoming parameters, all at once. They come first in ir[]. */
void emit_parameters(void)
{
	struct Ins *x;
	int i, pass;

	for (pass = 0; pass < 3; pass++) {
		for (i = 0; i < ir_count && (ir[i].op == IPARAM || ir[i].op == INOP); i++) {
			x = &ir[i];
			if (x->op == INOP)
				continue;
			if (x->imm >= 4) {
				if (pass == 2) {
					if (x->imm > 32)
						break_pool(940);
					emit_load(4, 0, dest_reg(x->dest), 15,
					          arguments_at + 4 * (x->imm - (current_function->abi == ABI_MS ? 0 : 4)));
					store_dest(x->dest);
				}
			} else if (reg_of[x->dest] < 0) {
				if (!pass)
					emit_store(4, 4 + x->imm, 15, spill_slot[x->dest]);
			} else if (pass == 1)
				add_move(reg_of[x->dest], 4 + x->imm);
		}
		emit_moves();
	}
}

/* A return with its result in r0 already */
int is_ready(struct Ins *x)
{
	return x->op == IRET && !x->aux && (x->src1 < 0 || reg_of[x->src1] == 0);
}

/* The next instruction that leaves any code */
int next_code(int i)
{
	while (++i < ir_count && (ir[i].op == INOP || ir[i].op == ILABEL ||
	                          (ir[i].op == IMOV && reg_of[ir[i].dest] >= 0 &&
	                           reg_of[ir[i].dest] == reg_of[ir[i].src1])))
		;
	return i;
}

/* Does control get from i to the label without any code? */
int falls_to(int i, int label, int return_label)
{
	int end = next_code(i);

	if (label == return_label)
		return end == ir_count || is_ready(&ir[end]);
	while (++i < end)
		if (ir[i].op == ILABEL && ir[i].label == label)
			return 1;
	return 0;
}

int skipped; /* a jump that a branch before it took over */
void select_branch(struct Ins *x, int return_label)
{
	int i = x - ir;
	int k = emit_compare(x) ? 1 : 2;
	int j = next_code(i);

	if (falls_to(i, x->label, return_label))
		return;
	/* branch around a jump: turn it into one branch */
	if (j < ir_count && j == i + 1 &&
	    (ir[j].op == IJMP || (is_ready(&ir[j]) && (!leaf || saved_mask ||
	                                               frame_size || variadic >= 0))) &&
	    falls_to(j, x->label, return_label)) {
		skipped = j;
		emit_jump(3 - k, ir[j].op == IJMP ? ir[j].label : return_label);
	} else
		emit_jump(k, x->label);
}

#ifndef SH4CC_POCKET
/* DSP-mixed lowering of an integer ALU op: the datapath goes through the
 * SH4AL-DSP (X0/Y0/A0 and friends) instead of the plain core op, but the
 * result left in register d is bit-for-bit the same.  Verified against a
 * DSP-accurate ExQlem.  r0/r1 are free scratch here (caller-saved, and the
 * op's own result has not been produced yet).  See src/obfusc.c. */
void emit_dsp_lds(int reg, char *dsp) /* LDS Rn,dsp */
{
	int code = dsp[0] == 'A' ? 0x407A : dsp[0] == 'X' ? (dsp[1] == '0' ? 0x408A : 0x409A)
	                                                   : (dsp[1] == '0' ? 0x40AA : 0x40BA);
	emit16(code | (reg << 8));
}

void emit_dsp_sts(char *dsp, int reg) /* STS dsp,Rn */
{
	int code = dsp[0] == 'A' ? 0x007A : dsp[0] == 'X' ? (dsp[1] == '0' ? 0x008A : 0x009A)
	                                                   : (dsp[1] == '0' ? 0x00AA : 0x00BA);
	emit16(code | (reg << 8));
}

/* a P-operation with no X/Y memory transfer: 0xF800 prefix then the op word */
void emit_dsp_p(int opword)
{
	emit16(0xF800);
	emit16(opword);
	mark_code(code_pos - 4, DSP_PAIR);
}

/* P-op word for the three-operand ALU: sx in {X0=0,X1=1,A0=2,A1=3},
 * sy in {Y0=0,Y1=1,M0=2,M1=3}, dest is the raw DSP register number. */
#define PW(high, sx, sy, d) (((high) << 8) | ((sx) << 6) | ((sy) << 4) | (d))
#define DA0 7  /* A0: STS-able */
#define DX1 9  /* X1: STS-able, second scratch accumulator */
#define DY1 11 /* Y1: STS-able, rotated accumulator at dsp-level >= 2 */

int obf_dsp_rot; /* spreads DSP register / X-RAM slot use across ops */

/* dsp-level >= 3: bounce a value through the DSP's X RAM, so the datapath runs
 * through the X/Y memory (a scratch stack) and not just registers. Identity. */
void emit_dsp_xram(int d)
{
	int p;

	for (p = 0; p == d; p++)
		;
	emit_push(p);
	emit_load_const(p, 0xe5000000 + (obf_dsp_rot & 31) * 4); /* X RAM slot */
	emit16(0x2002 | (p << 8) | (d << 4)); /* mov.l d,@p  (store to X RAM) */
	emit16(0x6002 | (d << 8) | (p << 4)); /* mov.l @p,d  (reload)        */
	emit_pop(p);
}

#define SH_SHLL16(n) (0x4028 | ((n) << 8))
#define SH_SHLR16(n) (0x4029 | ((n) << 8))

void emit_dsp_alu(int op, int d, int a, int b)
{
	int hi, s, acc;
	char *accn;

	obf_dsp_rot++;
	/* dsp-level >= 2: rotate the result accumulator so the DSP register file
	 * is used broadly (A0 and Y1), not one fixed accumulator. */
	if (obf.dsp_level >= 2 && (obf_dsp_rot & 1)) {
		acc = DY1;
		accn = "Y1";
	} else {
		acc = DA0;
		accn = "A0";
	}
	if (op == INEG || op == INOT) {
		emit_dsp_lds(a, "X0");
		emit_dsp_p(PW(0xC9, 0, 0, acc)); /* PNEG X0,acc -> -a */
		emit_dsp_sts(accn, d);
		if (op == INOT)
			emit_add_imm(d, -1); /* ~a = -a - 1 */
		if (obf.dsp_level >= 3)
			emit_dsp_xram(d);
		return;
	}
	if (op == IADD || op == ISUB) {
		emit_dsp_lds(a, "X0");
		emit_dsp_lds(b, "Y0");
		emit_dsp_p(PW(op == IADD ? 0xB1 : 0xA1, 0, 0, acc)); /* PADD/PSUB */
		emit_dsp_sts(accn, d);
		if (obf.dsp_level >= 3)
			emit_dsp_xram(d);
		return;
	}
	/* IAND/IOR/IXOR: the DSP logic ops touch the upper word only, so each
	 * half is done on its own and the two are stitched back together.  One
	 * scratch register (any one that is not the destination) is borrowed on
	 * the stack; the source registers are never written. */
	hi = op == IAND ? 0x95 : op == IOR ? 0xB5 : 0xA5;
	for (s = 0; s == d || s == a || s == b; s++) /* a scratch distinct from all */
		;
	emit_push(s);
	emit_dsp_lds(a, "X0"); /* high half straight from a, b */
	emit_dsp_lds(b, "Y0");
	emit_dsp_p(PW(hi, 0, 0, DA0)); /* A0 = (a OP b) in bits 16..31 */
	emit_mov(s, a);
	emit16(SH_SHLL16(s));
	emit_dsp_lds(s, "X0"); /* X0 = a << 16 */
	emit_mov(s, b);
	emit16(SH_SHLL16(s));
	emit_dsp_lds(s, "Y0");          /* Y0 = b << 16 */
	emit_dsp_p(PW(hi, 0, 0, DX1));  /* X1 = (a_lo OP b_lo) in bits 16..31 */
	emit_dsp_sts("X1", s);
	emit16(SH_SHLR16(s));  /* s = low half in bits 0..15 (logical) */
	emit_dsp_sts("A0", d); /* d = high half; d != s */
	emit_rr(0x200B, d, s); /* OR s into d */
	emit_pop(s);
	if (obf.dsp_level >= 3)
		emit_dsp_xram(d);
}
#endif

#ifndef SH4CC_POCKET
/* An opaque constant built through a real SH4AL-DSP saturation.  With SR.S
 * set, 0x40000000 + 0x40000000 overflows and the DSP clamps it to 0x7fffffff
 * (the device-validated behaviour); the wanted value is then reached by an
 * exact subtraction.  So the literal never appears in the pool and the code
 * carries a genuine integer-overflow saturation.  SR.S is 0 in ordinary
 * sh4cc output, so setting then clearing it restores the state. */
void emit_sat_const(int d, int val)
{
	int s1, s2;

	for (s1 = 0; s1 == d; s1++)
		;
	for (s2 = 0; s2 == d || s2 == s1; s2++)
		;
	emit_push(s1);
	emit_push(s2);
	emit16(0x0002 | (s1 << 8));           /* stc sr,s1 */
	emit_mov_imm(s2, 2);
	emit_rr(0x200B, s1, s2);              /* or s2,s1  (set S) */
	emit16(0x400E | (s1 << 8));           /* ldc s1,sr */
	emit_load_const(d, 0x40000000);
	emit_dsp_lds(d, "X0");
	emit_dsp_lds(d, "Y0");
	emit_dsp_p(PW(0xB1, 0, 0, DA0));      /* PADD -> saturates to 0x7fffffff */
	emit16(0x0002 | (s1 << 8));           /* stc sr,s1 */
	emit_mov_imm(s2, -3);                 /* ~2 */
	emit_rr(0x2009, s1, s2);              /* and s2,s1 (clear S) */
	emit16(0x400E | (s1 << 8));           /* ldc s1,sr */
	emit_dsp_sts("A0", d);                /* d = 0x7fffffff */
	emit_load_const(s1, 0x7fffffff - val);
	emit_rr(0x3008, d, s1);               /* d = d - (0x7fffffff - val) = val */
	emit_pop(s2);
	emit_pop(s1);
}
#endif

void select_instruction(struct Ins *x, int return_label, int last)
{
	int d, a, b, i, k;

	switch (x->op) {
	case IIMM:
	case IADDRG:
	case IADDRL:
		if (spill_slot[x->dest] < -1)
			break; /* every use loads it again */
#ifndef SH4CC_POCKET
		if (x->op == IIMM && (x->aux & OBF_SATBIT) && !x->sym) {
			emit_sat_const(dest_reg(x->dest), x->imm);
			store_dest(x->dest);
			break;
		}
#endif
		emit_known(dest_reg(x->dest), x);
		store_dest(x->dest);
		break;
	case ISWITCH:
		emit_switch(x);
		break;
	case IMOV:
		if (reg_of[x->dest] < 0)
			emit_store(4, source_reg(x->src1, 0), 15, spill_slot[x->dest]);
		else
			emit_mov(reg_of[x->dest], source_reg(x->src1, reg_of[x->dest]));
		break;
	case IMUL:
	case IMULH:
		a = source_reg(x->src1, 0);
		b = source_reg(x->src2, 1);
		emit_rr(x->op == IMUL ? 0x0007 : x->aux ? 0x3005 : 0x300D, a, b);
		emit16((x->op == IMUL ? 0x001A : 0x000A) | (dest_reg(x->dest) << 8));
		store_dest(x->dest);
		break;
	case IADD:
	case ISUB:
	case IAND:
	case IOR:
	case IXOR:
	case ISHL:
	case ISHR:
	case ISAR:
		d = dest_reg(x->dest);
		a = source_reg(x->src1, 0);
		b = source_reg(x->src2, 1);
#ifndef SH4CC_POCKET
		if ((x->aux & OBF_DSPBIT) && obf_dsp_can(x->op)) {
			emit_dsp_alu(x->op, d, a, b);
			store_dest(x->dest);
			break;
		}
#endif
		if (d == b && d != a) {
			if (x->op == ISUB) {
				emit_rr(0x600B, d, d);
				emit_rr(0x300C, d, a);
			} else
				emit_rr(alu_opcode(x->op), d, a);
		} else {
			emit_mov(d, a);
			emit_rr(alu_opcode(x->op), d, b);
		}
		store_dest(x->dest);
		break;
	case IADDI:
	case ISHI:
		d = dest_reg(x->dest);
		emit_mov(d, source_reg(x->src1, 0));
		if (x->op == IADDI)
			emit_add_imm(d, x->imm);
		else
			emit_shift(d, x->imm, x->aux);
		store_dest(x->dest);
		break;
	case INEG:
	case INOT:
		d = dest_reg(x->dest);
		a = source_reg(x->src1, 0);
#ifndef SH4CC_POCKET
		if (x->aux & OBF_DSPBIT) {
			emit_dsp_alu(x->op, d, a, 0);
			store_dest(x->dest);
			break;
		}
#endif
		emit_rr(x->op == INEG ? 0x600B : 0x6007, d, a);
		store_dest(x->dest);
		break;
	case IEXT:
		emit_rr((x->aux ? 0x600C : 0x600E) + (x->imm == 2), dest_reg(x->dest),
		        source_reg(x->src1, 0));
		store_dest(x->dest);
		break;
	case ILOAD:
		emit_load(x->aux, x->label & 1, dest_reg(x->dest),
		          x->src1 < 0 ? 15 : source_reg(x->src1, 0),
		          x->src1 < 0 ? x->imm + locals_at : x->imm);
		store_dest(x->dest);
		break;
	case ILOADX:
		d = dest_reg(x->dest);
		emit_mov(0, source_reg(x->src1, 0));
		b = source_reg(x->src2, 1);
		emit_rr(x->aux == 4 ? 0x000E : x->aux == 1 ? 0x000C : 0x000D, d, b);
		if (x->aux < 4 && x->label & 1)
			emit_rr(x->aux == 1 ? 0x600C : 0x600D, d, d);
		store_dest(x->dest);
		break;
	case ISTOREX:
		emit_mov(0, source_reg(x->src1, 0));
		b = source_reg(x->src2, 1);
		if (reg_of[x->imm] < 0) { /* one register too few */
			emit_rr(0x300C, 0, b);
			b = source_reg(x->imm, 1);
			emit_rr(x->aux == 4 ? 0x2002 : x->aux == 1 ? 0x2000 : 0x2001, 0, b);
			break;
		}
		emit_rr(x->aux == 4   ? 0x0006
		        : x->aux == 1 ? 0x0004
		                      : 0x0005,
		        b, reg_of[x->imm]);
		break;
	case ILOADP:
		d = dest_reg(x->dest);
		a = source_reg(x->src1, 1);
		emit_rr(x->aux == 4 ? 0x6006 : x->aux == 1 ? 0x6004 : 0x6005, d, a);
		if (x->aux < 4 && x->label & 1)
			emit_rr(x->aux == 1 ? 0x600C : 0x600D, d, d);
		store_dest(x->dest);
		if (reg_of[x->src1] < 0) {
			a = source_reg(x->src1, 0);
			emit_add_imm(0, x->aux);
			emit_store(4, 0, 15, spill_slot[x->src1]);
		}
		break;
	case ISTORE:
		b = source_reg(x->src2, 0);
		if (x->src1 < 0)
			emit_store(x->aux, b, 15, x->imm + locals_at);
		else
			emit_store(x->aux, b, source_reg(x->src1, 1), x->imm);
		break;
	case IDIV:
		if (reg_of[x->src1] >= 0)
			add_move(4, reg_of[x->src1]);
		if (reg_of[x->src2] >= 0)
			add_move(5, reg_of[x->src2]);
		emit_moves();
		if (reg_of[x->src1] < 0)
			source_reg(x->src1, 4);
		if (reg_of[x->src2] < 0)
			source_reg(x->src2, 5);
		emit_call((x->aux & 1) ? unsigned_div : signed_div, 0);
		emit_mov(dest_reg(x->dest), x->aux & 2);
		store_dest(x->dest);
		break;
	case ISET:
		k = emit_compare(x);
		d = dest_reg(x->dest);
		if (k)
			emit16(0x0029 | (d << 8));
		else { /* 1 - T */
			emit_mov_imm(d, -1);
			emit_rr(0x600A, d, d);
		}
		store_dest(x->dest);
		break;
	case IBR:
		select_branch(x, return_label);
		break;
	case IJMP:
		if (x - ir != skipped && !falls_to(x - ir, x->label, return_label))
			emit_jump(0, x->label);
		break;
	case ILABEL:
		label_pos[x->label] = code_pos;
		label_barrier = delay_barrier = code_pos;
		break;
	case ICALL:
		emit_arguments(x);
		a = -1;
		if (x->src1 >= 0)
			a = source_reg(x->src1, 1);
		if (x->label > 0) { /* nothing left to do here but return */
			if (a >= 8) {
				emit_mov(0, a);
				a = 0;
			}
			emit_epilogue();
		}
		if (a < 0)
			emit_call(x->sym, x->label > 0);
		else {
			i = take_delay_slot(1 << a, 0);
			emit16((x->label > 0 ? 0x402B : 0x400B) | (a << 8));
			emit16(i);
			delay_barrier = code_pos;
		}
		if (x->dest >= 0 && x->label <= 0) {
			emit_mov(dest_reg(x->dest), 0);
			store_dest(x->dest);
		}
		break;
	case ISTPAIR:
		a = source_reg(x->src1, 3);
		emit_store(4, 0, a, 0);
		emit_store(4, 1, a, 4);
		break;
	case IRET:
		if (x->src1 >= 0 && x->aux) {
			a = source_reg(x->src1, 0);
			emit_load(4, 0, 1, a, 4);
			emit_load(4, 0, 0, a, 0);
		} else if (x->src1 >= 0)
			emit_mov(0, source_reg(x->src1, 0));
		if (last || x - ir == skipped || falls_to(x - ir, return_label, return_label))
			break;
		k = 0; /* instructions in the epilogue */
		for (i = saved_mask; i; i &= i - 1)
			k++;
		k += !leaf + 2 * (frame_size != 0);
		if (variadic < 0 && (!k || (k == 1 && !can_fill_slot())))
			emit_return();
		else
			emit_jump(0, return_label);
		break;
	}
}

void emit_adjust_sp(int n)
{
	if (!n)
		return;
	if (n >= -128 && n <= 127)
		emit_add_imm(15, n);
	else if (n >= -256 && n <= 254) {
		emit_add_imm(15, n < 0 ? -128 : 127);
		emit_add_imm(15, n < 0 ? n + 128 : n - 127);
	} else {
		emit_load_const(3, n); /* r1 may hold half of the result */
		emit_rr(0x300C, 15, 3);
	}
}

/* Invert branch over jump, drop jump to next instruction */
void simplify_branches(int return_label)
{
	int appended = 0;
	int i, j, k, n;

	/* code after a jump, return or switch that no label reaches */
	for (i = 0; i < ir_count; i++)
		if (ir[i].op == IJMP || ir[i].op == IRET || ir[i].op == ISWITCH)
			for (j = i + 1; j < ir_count && ir[j].op != ILABEL; j++) {
				ir[j].op = INOP;
				ir[j].dest = ir[j].src1 = ir[j].src2 = -1;
			}
	for (i = 0; i < ir_count; i++) {
		if (ir[i].op == IBR) {
			for (j = i + 1; j < ir_count && ir[j].op == INOP; j++)
				;
			/* Invert and branch to epilogue */
			if (j < ir_count && ir[j].op == IRET && ir[j].src1 < 0 &&
			    ir_count < MAXIR - 1)
				for (k = j + 1;
				     k < ir_count && (ir[k].op == INOP || ir[k].op == ILABEL); k++)
					if (ir[k].op == ILABEL && ir[k].label == ir[i].label) {
						if (!appended) {
							ir_label(return_label);
							appended = 1;
						}
						ir[i].aux ^= 1;
						ir[i].label = return_label;
						ir[j].op = INOP;
						break;
					}
			if (j < ir_count && ir[j].op == IJMP) {
				for (k = j + 1;
				     k < ir_count && (ir[k].op == INOP || ir[k].op == ILABEL); k++)
					if (ir[k].op == ILABEL && ir[k].label == ir[i].label) {
						ir[i].aux ^= 1;
						ir[i].label = ir[j].label;
						ir[j].op = INOP;
						break;
					}
			}
		}
		if (ir[i].op == IJMP)
			for (j = i + 1; j < ir_count && (ir[j].op == INOP || ir[j].op == ILABEL);
			     j++)
				if (ir[j].op == ILABEL && ir[j].label == ir[i].label) {
					ir[i].op = INOP;
					break;
				}
	}
}

/* Inline assembler */
#define ASM_LABEL_MAX 64
char *asm_label_name[ASM_LABEL_MAX];
int asm_label_pos[ASM_LABEL_MAX];
int asm_label_count, asm_pass;
int sh4_label(char *name)
{
	int i, value;

	for (i = 0; i < asm_label_count; i++)
		if (string_equal(asm_label_name[i], name))
			return asm_label_pos[i];
	if (asm_pass == 1 && !sh4_number(name, &value))
		return code_pos + 4;
	return -1;
}

void asm_error(char *text)
{
	error_detail(current_function->name);
	error_detail(": ");
	error_detail(text);
	error_detail(": ");
	compile_error("bad assembly");
}

/* .data.l _name: the address of a C object or function */
void asm_symbol_address(char *name, char *source)
{
	struct Sym *s = find_global(name);

	if (code_pos & 3)
		asm_error(source);
	if (!s) {
		s = add_global(name, SGLOBAL, type_int);
		s->value = 1;
	}
	s->uses = 1;
	if (asm_pass == 2) {
		if (fixup_count >= FIXUP_MAX)
			compile_error("too many relocations");
		fixup_pos[fixup_count] = code_pos;
		fixup_kind[fixup_count] = REL_SYMBOL;
		fixup_value[fixup_count] = 0;
		fixup_symbol[fixup_count++] = s;
	}
	emit16(0);
	emit16(0);
	mark_code(code_pos - 4, DATA_L);
}

void gen_asm_line(char *source)
{
	char text[128];
	char *s = text;
	char *p;
	int words[2];
	int n, i, value, size;

	for (i = 0; source[i] && source[i] != ';' && source[i] != '!' && i < 127; i++)
		text[i] = source[i];
	text[i] = 0;
	sh4_squeeze(s);
	for (p = s; *p && *p != ':' && *p != ' '; p++)
		;
	if (*p == ':') {
		*p = 0;
		if (asm_pass == 1) {
			if (asm_label_count >= ASM_LABEL_MAX)
				asm_error("too many labels");
			asm_label_name[asm_label_count] = intern_string(s, p - s);
			asm_label_pos[asm_label_count++] = code_pos;
		}
		s = p + 1;
		if (*s == ' ')
			s++;
	}
	if (!*s)
		return;
	if (*s == '.') {
		for (p = s; *p && *p != ' '; p++)
			*p = sh4_upper(*p);
		if (*p)
			*p++ = 0;
		size = string_equal(s, ".DATA.L") ? 4 : string_equal(s, ".DATA.W") ? 2 : 0;
		if (size == 4 && p[0] == '_') {
			asm_symbol_address(p + 1, source);
			return;
		}
		if (!sh4_number(p, &value))
			asm_error(source);
		if (size == 4) {
			emit16((value >> 16) & 65535);
			emit16(value & 65535);
			mark_code(code_pos - 4, DATA_L);
		} else if (size == 2) {
			emit16(value & 65535);
			mark_code(code_pos - 2, DATA_W);
		} else if (string_equal(s, ".ALIGN") && value >= 2) {
			while (code_pos & (value - 1))
				emit_nop();
		} else
			asm_error(source);
		return;
	}
	n = sh4_encode(s, code_pos, words);
	if (n < 0)
		asm_error(source);
	for (i = 0; i < n; i++)
		emit16(words[i]);
	if (n == 2)
		mark_code(code_pos - 4, DSP_PAIR);
}

void gen_asm_function(struct Sym *f)
{
	int i, start;

	current_function = f;
	while (code_pos & 3)
		emit_nop();
	f->offset = code_pos;
	start = code_pos;
	asm_label_count = 0;
	for (asm_pass = 1; asm_pass <= 2; asm_pass++) {
		code_pos = start;
		for (i = f->body->value; asm_lines[i]; i++)
			gen_asm_line(asm_lines[i]);
	}
	delay_barrier = code_pos;
}

/* A call right before the end becomes a jump, if the callee can't see
   this frame. The registers are restored first. */
void find_tail_calls(int frame)
{
	int i, j, skipped;

	for (i = 0; i < ir_count && !frame; i++) {
		if (ir[i].op != ICALL || (call_area(&ir[i]) && (ir[i].aux > 4 || current_function->abi != ABI_MS)))
			continue;
		skipped = 0;
		for (j = i + 1; j < ir_count && ir[j].op == ILABEL; j++)
			skipped = 1;
		if (j < ir_count &&
		    (ir[j].op != IRET || ir[j].aux || (ir[j].src1 >= 0 && ir[j].src1 != ir[i].dest)))
			continue;
		ir[i].label = 1;
		if (j < ir_count && !skipped) {
			ir[j].op = INOP;
			ir[j].src1 = -1;
		}
	}
}

/* Outgoing stack arguments live at the bottom of the frame, declared objects
   above. Distant words share an address with others in the same 64 bytes. */
int place_locals(void)
{
	struct Ins *x;
	int out = 0;
	int i, at, reach;
	int *access = value_id; /* the instruction that uses an address */

	for (i = 0; i < ir_count; i++)
		if (ir[i].op == ICALL && call_area(&ir[i]) > out)
			out = call_area(&ir[i]);
	for (i = ir_count - 1; i >= 0; i--) {
		x = &ir[i];
		if ((x->op == ILOAD || x->op == ISTORE) && x->src1 >= 0)
			access[x->src1] = i;
		if (x->op != IADDRL || x->aux == 1)
			continue;
		x->imm += out;
		if (x->aux == 2) {
			reach = 16 * ir[access[x->dest]].aux;
			at = x->imm & (reach - 1);
			if (x->imm >= reach) {
				x->imm -= at;
				ir[access[x->dest]].imm = at;
			}
		}
		x->aux = 0;
	}
	return out;
}

/* Registers for everything. The frame has the outgoing arguments, then
   spilled values, then the declared objects. */
void allocate(int out, int frame)
{
	int i, rounds;

	for (i = 0; i < vreg_count; i++)
		in_frame[i] = 0;
	spilled = 0;
	for (rounds = 1;; rounds++) {
		build_interference();
		locals_at = assign_registers(out) - out;
		frame_size = frame + locals_at;
		if (!again || scratch_reserved)
			return;
		if (rounds == 5)
			scratch_reserved = 1;
	}
}

void gen_function(struct Sym *f)
{
	struct Sym *v;
	int i, k, np, frame, regs;
	int out, start, fs, saved;
	int return_label, firstlab, last, open_end;
	int old_literals, old_loads, redo;
	int pv[ARGS_MAX];
	struct Ins *x;

	if (f->body->op == SASM) {
		flush_literal_pool();
		gen_asm_function(f);
		return;
	}
	current_function = f;
#ifndef SH4CC_POCKET
	if (obf.on && (obf.mask & OBF_VM) && obf_vm_wanted(f) && obf_emit_vm(f))
		return;
#endif
	ir_count = 0;
	vreg_count = 0;
	call_arg_count = 0;
	label_count = 0;
	loop_depth = 0;
	switch_label_count = 0;
	/* locals: virtual registers when possible, otherwise stack slots */
	frame = 0;
	/* small objects first, for the short displacements */
	for (k = 0; k < 4; k++)
		for (v = k & 1 ? f->locals : f->params; v; v = v->next_local) {
			if ((v->type->size > 32) != k >> 1)
				continue;
			if (!v->address_taken && !is_aggregate(v->type)) {
				v->vreg = new_vreg() + 1;
				is_variable[v->vreg - 1] = 1;
			} else {
				v->vreg = 0;
				v->offset = frame;
				frame += align_up(v->type->size, 4);
			}
		}
	return_label = new_label();
	np = 0;
	regs = 0;
	k = 4;
	i = 0;
	for (v = f->params; v; v = v->next_local) {
		if (np >= ARGS_MAX)
			compile_error("too many parameters");
		pv[np] = v->vreg ? v->vreg - 1 : new_vreg();
		x = ir_add(IPARAM, pv[np], -1, -1);
		np++;
		if (f->abi == ABI_GCC && v->place == 2)
			x->imm = -2; /* r2 */
		else if (f->abi != ABI_SHC)
			x->imm = i++;
		else
			x->imm = v->place || regs == 4 ? k++ : regs++;
	}
	pushed = extra_at = 0;
	if (variadic >= 0) {
		if (f->abi == ABI_SHC)
			extra_at = 4 * (k - 4);
		else if (f->abi == ABI_MS)
			extra_at = 4 * i;
		else if (i > 4)
			extra_at = 4 * (i - 4);
		else
			pushed = 4 - i;
		variadic = i;
	}
	i = 0;
	for (v = f->params; v; v = v->next_local) {
		if (!v->vreg)
			gen_store(v->type, -1, v->offset, pv[i]);
		else if (v->type->kind == TCHAR || v->type->kind == TSHORT)
			ir_add(IMOV, pv[i], ir_extend(v->type, pv[i]), -1);
		i++;
	}
	gen_stmt(f->body);
	simplify_branches(return_label);
	out = place_locals();
	optimize();
#ifndef SH4CC_POCKET
	obf_transform(f, return_label);
#endif
	find_tail_calls(frame + variadic + 1);
	leaf = 1;
	for (i = 0; i < ir_count; i++)
		if ((ir[i].op == ICALL && ir[i].label <= 0) || ir[i].op == IDIV)
			leaf = 0;
	scratch_reserved = 0;
	frame += out;
	compact_values();
	compute_liveness();
	allocate(out, frame);
	last = ir_count - 1;
	while (last >= 0 && (ir[last].op == INOP || ir[last].op == ILABEL))
		last--;
	open_end = last < 0 || !leaves(&ir[last]) || ir[last].op == IRET;
	for (i = last + 1; i < ir_count; i++)
		if (ir[i].op == ILABEL)
			open_end = 1;
	/* Literals still waiting for a pool are shared with the last function.
	   Put them out here if they could end up too far away. */
	for (k = 0; k < ir_count && (ir[k].op == IPARAM || ir[k].op == INOP); k++)
		;
	if (pool_distance() + 4 * ir_count + 10 * k > 1000)
		flush_literal_pool();
	start = code_pos;
	fs = fixup_count;
	old_literals = pool_count;
	old_loads = pool_use_count;
	firstlab = label_count;
	wide_tables = 0;
	far_jumps = 0;
	for (i = 0; i < JUMP_MAX && i < 2 * ir_count + 9; i++)
		jump_size[i] = 0;
	do {
		redo = 0;
		if (far_jumps && !scratch_reserved) {
			scratch_reserved = 1;
			allocate(out, frame);
		}
		saved_mask = 0;
		saved = !leaf;
		for (i = 0; i < vreg_count; i++)
			if (reg_of[i] >= 8 && !(saved_mask >> reg_of[i] & 1)) {
				saved_mask |= 1 << reg_of[i];
				saved++;
			}
		code_pos = start;
		f->offset = start;
		fixup_count = fs;
		label_count = firstlab;
		jump_count = 0;
		pool_count = old_literals;
		pool_use_count = old_loads;
		label_barrier = delay_barrier = code_pos;
		skipped = -1;
		table_count = 0;
		/* registers passed for "..." join the stack arguments */
		for (i = 7; i > 7 - pushed; i--)
			emit_push(i);
		for (i = 8; i <= 14; i++)
			if ((saved_mask >> i) & 1)
				emit_push(i);
		if (!leaf)
			emit16(0x4F22);
		emit_adjust_sp(-frame_size);
		arguments_at = frame_size + 4 * saved;
		for (i = variadic; f->abi == ABI_MS && i >= 0 && i < 4; i++)
			emit_store(4, 4 + i, 15, arguments_at + 4 * i); /* their own places */
		emit_parameters();
		for (i = 0; i < ir_count; i++) {
			/* a call with structures by value can be long */
			if (pool_distance() + (ir[i].op == ICALL && ir[i].aux > 8 ? 10 * ir[i].aux : 0) > 880 &&
			    pool_use_count) {
				if (old_loads) {
					redo = 1;
					break;
				}
				break_pool(0);
			}
			k = code_pos;
			select_instruction(&ir[i], return_label, i == last);
			/* the way past a jump costs nothing */
			if (leaves(&ir[i]) && code_pos != k && delay_barrier == code_pos &&
			    !old_loads && pool_distance() > 500)
				flush_literal_pool();
		}
		if (redo) {
			pool_count = old_literals;
			pool_use_count = old_loads;
			fixup_count = fs;
			code_pos = start;
			flush_literal_pool();
			start = code_pos;
			fs = fixup_count;
			old_literals = old_loads = 0;
			continue;
		}
		label_pos[return_label] = code_pos;
		k = open_end;
		for (i = 0; i < jump_count; i++)
			if (jump_label[i] == return_label) {
				delay_barrier = code_pos;
				k = 1;
			}
		if (k)
			emit_return();
		redo = relax_jumps();
		if (!redo && fill_tables())
			redo = wide_tables = 1;
	} while (redo);
}

void emit_divide_helper(int u)
{
	/* r4 / r5 -> r0 = quotient, r2 = remainder; clobbers r1, r4-r7 */
	int i;

	if (!u) {
		emit_mov(6, 4);
		emit_rr(0x200A, 6, 5); /* r6 sign of q */
		emit_mov(7, 4);        /* r7 sign of r */
		emit16(0x4415);
		emit16(0x8900);
		emit16(0x644B); /* cmp/pl r4; bt +0; neg r4 */
		emit16(0x4515);
		emit16(0x8900);
		emit16(0x655B);
	}
	emit_mov(0, 4);
	emit_mov_imm(1, 0);
	emit_rr(0x600D, 2, 4);
	emit_rr(0x3000, 2, 4); /* 16 steps are enough for 16 bits */
	emit16(0x8F02);        /* bf/s to the first step */
	emit16(0x0019);        /* div0u */
	emit16(0xA020);        /* bra to the 17th */
	emit16(0x4028);        /* shll16 r0 */
	for (i = 0; i < 32; i++) {
		emit16(0x4024);
		emit_rr(0x3004, 1, 5);
	}
	emit16(0x4024);
	emit_rr(0x0007, 0, 5);
	emit16(0x021A);
	emit_mov(1, 4);
	emit_rr(0x3008, 1, 2);
	emit_mov(2, 1);
	if (!u) {
		emit16(0x4611);
		emit16(0x8900);
		emit16(0x600B); /* cmp/pz r6; bt; neg r0 */
		emit16(0x4711);
		emit16(0x8900);
		emit16(0x622B);
	}
	emit16(0x000B);
	emit_nop();
}
