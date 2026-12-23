/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* Tree to three-address code. Still virtual registers here. */

enum {
	INOP,
	IIMM,
	IADDRL,
	IADDRG,
	IMOV,
	IADD,
	ISUB,
	IMUL,
	IMULH,
	IAND,
	IOR,
	IXOR,
	ISHL,
	ISHR,
	ISAR,
	IADDI,
	ISHI,
	INEG,
	INOT,
	IEXT,
	ILOAD,
	ILOADX,
	ISTORE,
	ISTOREX, /* src1 + src2 is the address, imm the register to store */
	IDIV,
	ISET,
	ILOADP, /* load and step the pointer */
	IBR,
	IJMP,
	ILABEL,
	ICALL,
	IPARAM,
	IRET,
	ISWITCH,
	ISTPAIR /* r0 and r1, right behind a call, to the address src1 */
};
#define TABLE_MAX 1024
int switch_labels[SWITCH_MAX];
int switch_label_count;
enum {
	CEQ,
	CNE,
	CGE,
	CLT,
	CGT,
	CLE,
	CHS,
	CLO,
	CHI,
	CLS,
	CTZ,
	CTNZ
}; /* inverse of c is c^1 */
struct Ins {
	int op, dest, src1, src2, imm;
	int aux;
	short label, depth;
	struct Sym *sym;
};
struct Ins ir[MAXIR];
int ir_count;
int call_args[MAXARG];
int call_arg_count, vreg_count;
char is_variable[MAXV];
int loop_depth, break_label, continue_label, address_offset;

int new_vreg(void)
{
	if (vreg_count >= MAXV)
		compile_error("function too big (values)");
	is_variable[vreg_count] = 0;
	return vreg_count++;
}

struct Ins *ir_add(int op, int d, int a, int b)
{
	struct Ins *i;

	if (ir_count >= MAXIR)
		compile_error("function too big (IR)");
	i = &ir[ir_count++];
	i->op = op;
	i->dest = d;
	i->src1 = a;
	i->src2 = b;
	i->imm = 0;
	i->aux = 0;
	i->label = -1;
	i->depth = loop_depth;
	i->sym = 0;
	return i;
}

int ir_unary(int op, int a)
{
	int d = new_vreg();

	ir_add(op, d, a, -1);
	return d;
}

int ir_binary(int op, int a, int b)
{
	int d = new_vreg();

	ir_add(op, d, a, b);
	return d;
}

int ir_with_imm(int op, int a, int imm)
{
	int d = new_vreg();
	struct Ins *i = ir_add(op, d, a, -1);

	i->imm = imm;
	return d;
}

int ir_const(int v)
{
	return ir_with_imm(IIMM, -1, v);
}

void ir_label(int l)
{
	struct Ins *i = ir_add(ILABEL, -1, -1, -1);

	i->label = l;
}

void ir_jump(int l)
{
	struct Ins *i = ir_add(IJMP, -1, -1, -1);

	i->label = l;
}

void ir_branch(int cc, int a, int b, int imm, int l)
{
	struct Ins *i = ir_add(IBR, -1, a, b);

	i->aux = cc;
	i->imm = imm;
	i->label = l;
}

int ir_add_const(int v, int c)
{
	if (!c)
		return v;
	if (c >= -128 && c <= 127)
		return ir_with_imm(IADDI, v, c);
	return ir_binary(IADD, v, ir_const(c));
}

int ir_shift(int v, int n, int kind)
{
	int d;
	struct Ins *i;

	if (!n)
		return v;
	d = new_vreg();
	i = ir_add(ISHI, d, v, -1);
	i->imm = n;
	i->aux = kind;
	return d;
}

void assign_to(int var, int v)
{
	if (v == var)
		return;
	if (ir_count && ir[ir_count - 1].dest == v && !is_variable[v] &&
	    ir[ir_count - 1].op != IPARAM)
		ir[ir_count - 1].dest = var;
	else
		ir_add(IMOV, var, v, -1);
}

int ir_extend(struct Type *t, int v)
{
	struct Ins *i;
	int d;

	if ((t->kind != TCHAR && t->kind != TSHORT))
		return v;
	if (ir_count && ir[ir_count - 1].op == IEXT && ir[ir_count - 1].dest == v &&
	    ir[ir_count - 1].aux == t->uns && ir[ir_count - 1].imm <= t->size &&
	    (t->uns || ir[ir_count - 1].imm == t->size))
		return v; /* already extended */
	d = new_vreg();
	i = ir_add(IEXT, d, v, -1);
	i->imm = t->size;
	i->aux = t->uns;
	return d;
}

int is_register_var(struct Node *n)
{
	return n->op == NVAR && n->sym->kind == SLOCAL && n->sym->vreg;
}

int ir_address(int kind, int offset, struct Sym *s)
{
	int d = new_vreg();
	struct Ins *i = ir_add(IADDRG, d, -1, -1);

	i->imm = offset;
	i->aux = kind;
	i->sym = s;
	return d;
}

int gen_value(struct Node *n);
void gen_stmt(struct Node *n);
void gen_branch(struct Node *n, int when, int lab);
/* Base (-1 for SP), displacement in aoff */
int gen_address(struct Node *n)
{
	int b;

	if (n->op == NCOMMA) {
		gen_value(n->lhs);
		return gen_address(n->rhs);
	}
	if (n->op == NVAR) {
		if (n->sym->kind == SLOCAL) {
			address_offset = n->sym->offset;
			return -1;
		}
		if (n->sym->kind != SGLOBAL)
			compile_error("not an lvalue");
		n->sym->uses = 1;
		address_offset = 0;
		if (n->sym->section == REL_SYMBOL && (!n->sym->defined || n->sym->weak))
			return ir_address(REL_SYMBOL, 0, n->sym);
		return ir_address(n->sym->section == REL_BSS ? REL_BSS : REL_DATA,
		                  n->sym->offset, n->sym);
	}
	if (n->op == NSTR) {
		address_offset = 0;
		return ir_address(REL_STRING, n->value, 0);
	}
	if (n->op == NDEREF) {
		if (n->lhs->op == NADD && n->lhs->rhs->op == NNUM) {
			b = gen_value(n->lhs->lhs);
			address_offset = n->lhs->rhs->value;
			return b;
		}
		b = gen_value(n->lhs);
		address_offset = 0;
		return b;
	}
	if (n->op == NMEMBER) {
		b = gen_address(n->lhs);
		address_offset += n->value;
		return b;
	}
	if (n->op == NCOPY) { /* a = b = c, (a = b).member */
		b = gen_value(n);
		address_offset = 0;
		return b;
	}
	compile_error("not an lvalue");
	return 0;
}

/* The address of a word to load or store. One constant serves 64 bytes of
   this module's data, the displacement picks the word. */
int gen_place(struct Node *n)
{
	int b = gen_address(n);
	struct Ins *i;
	int at;

	if (b < 0 || !ir_count)
		return b;
	i = &ir[ir_count - 1];
	if (i->op == IADDRG && i->dest == b && n->type->size == 4 &&
	    (i->aux == REL_DATA || i->aux == REL_BSS) && !is_aggregate(n->type)) {
		at = i->imm + address_offset;
		i->imm = at & ~63;
		i->sym = 0;
		address_offset = at & 63;
	}
	return b;
}

int gen_address_value(int base, int off)
{
	if (base < 0)
		return ir_with_imm(IADDRL, -1, off);
	return ir_add_const(base, off);
}

/* mov.b, mov.w and mov.l have a 4-bit displacement in units of the size */
int fits_displacement(int size, int off)
{
	return off >= 0 && off < 16 * size && !(off & (size - 1));
}

/* Base register for an access. A place in the frame gets an address of its
   own (aux 2) until the layout is known, see place_locals(). */
int gen_base(int size, int base, int off)
{
	if (base < 0) {
		base = ir_with_imm(IADDRL, -1, off);
		ir[ir_count - 1].aux = 2;
		address_offset = 0;
	} else if (!fits_displacement(size, off)) {
		base = ir_add_const(base, off);
		address_offset = 0;
	} else
		address_offset = off;
	return base;
}

int gen_load(struct Type *t, int base, int off)
{
	int d;
	struct Ins *i;

	if (is_aggregate(t))
		return gen_address_value(base, off);
	base = gen_base(t->size, base, off);
	d = new_vreg();
	i = ir_add(ILOAD, d, base, -1);
	i->imm = address_offset;
	i->aux = t->size;
	i->label = (t->uns != 0) + 2 * t->vol;
	return d;
}

void gen_store(struct Type *t, int base, int off, int v)
{
	struct Ins *i;

	base = gen_base(t->size, base, off);
	i = ir_add(ISTORE, -1, base, v);
	i->imm = address_offset;
	i->aux = t->size;
	i->label = 2 * t->vol;
}

int exact_log2(int v)
{
	int i;

	for (i = 1; i < 31; i++)
		if (v == 1 << i)
			return i;
	return 0;
}

/* instructions for a shift by a constant, 3 when it needs a count in r1 */
int shift_cost(int n, int kind)
{
	if (!n)
		return 0;
	if (kind == 2)
		return n < 2 ? n : n == 2 || n == 16 || n == 31 ? 2 : 3;
	if (n == 1 || n == 2 || n == 8 || n == 16)
		return 1;
	if (n == 3 || n == 4 || n == 9 || n == 10 || n == 17 || n == 18 || n == 24 ||
	    (n == 31 && kind))
		return 2;
	return 3;
}

/* a * c: shift, add or subtract, shift when that beats mul.l */
int ir_multiply(int a, int c)
{
	int limit = c >= -128 && c <= 127 ? 1 : 2; /* a wide factor costs a literal */
	int low = 0;
	int k, t;

	if (!c)
		return ir_const(0);
	while (!(c & 1)) {
		c = (c >> 1) & 0x7FFFFFFF;
		low++;
	}
	if (c != 1) {
		k = exact_log2(c - 1);
		t = exact_log2(c + 1);
		if (k && shift_cost(k, 0) + shift_cost(low, 0) <= limit)
			a = ir_binary(IADD, ir_shift(a, k, 0), a);
		else if (t && shift_cost(t, 0) + shift_cost(low, 0) <= limit)
			a = ir_binary(ISUB, ir_shift(a, t, 0), a);
		else {
			a = ir_binary(IMUL, a, ir_const(c << low));
			low = 0;
		}
	}
	return ir_shift(a, low, 0);
}

int ir_multiply_high(int a, int c, int u)
{
	int d = ir_binary(IMULH, a, ir_const(c));

	ir[ir_count - 1].aux = u;
	return d;
}

/* a / c for c > 2, not a power of two: multiply by a scaled reciprocal
   (Granlund and Montgomery). u: unsigned */
int ir_divide(int a, int c, int u)
{
	unsigned d = c;
	unsigned q, r, q1, r1, limit, delta;
	int p = 31;
	int extra = 0;
	int t;

	if (u) {
		limit = 0xFFFFFFFF - (0 - d) % d;
		q = 0x7FFFFFFF / d;
		r = 0x7FFFFFFF % d;
		q1 = 0x80000000 / limit;
		r1 = 0x80000000 % limit;
	} else {
		limit = 0x7FFFFFFF - 0x80000000 % d;
		q = 0x80000000 / d;
		r = 0x80000000 % d;
		q1 = 0x80000000 / limit;
		r1 = 0x80000000 % limit;
	}
	do {
		p++;
		q1 *= 2;
		if (r1 >= limit - r1) {
			q1++;
			r1 -= limit - r1;
		} else
			r1 *= 2;
		if (u) {
			if (r + 1 >= d - r) {
				if (q >= 0x7FFFFFFF)
					extra = 1;
				q = 2 * q + 1;
				r = 2 * r + 1 - d;
			} else {
				if (q >= 0x80000000)
					extra = 1;
				q = 2 * q;
				r = 2 * r + 1;
			}
			delta = d - 1 - r;
		} else {
			q *= 2;
			r *= 2;
			if (r >= d) {
				q++;
				r -= d;
			}
			delta = d - r;
		}
	} while (p < (u ? 64 : 63) && (q1 < delta || (q1 == delta && !r1)));
	q++;
	t = ir_multiply_high(a, q, u);
	if (u) {
		if (!extra)
			return ir_shift(t, p - 32, 1);
		/* the multiplier has 33 bits */
		a = ir_shift(ir_binary(ISUB, a, t), 1, 1);
		return ir_shift(ir_binary(IADD, a, t), p - 33, 1);
	}
	if (q >> 31)
		t = ir_binary(IADD, t, a);
	t = ir_shift(t, p - 32, 2);
	return ir_binary(ISUB, t, ir_shift(a, 31, 2));
}

/* the inverse of odd c modulo 2^32 */
int inverse_of(int c)
{
	int x = c;
	int i;

	for (i = 0; i < 4; i++)
		x *= 2 - c * x;
	return x;
}

/* a (op) b where b is an expression; u = unsigned operation */
int gen_binary(int op, int a, struct Node *b, int u)
{
	int k, c, t, d;
	struct Ins *i;

	if (b->op == NNUM) {
		c = b->value;
		k = exact_log2(c);
		if (op == NDIV && u == 2) {
			for (k = 0; !(c & 1); k++)
				c >>= 1;
			a = ir_shift(a, k, 2);
			return c == 1 ? a : ir_binary(IMUL, a, ir_const(inverse_of(c)));
		}
		if (op == NADD)
			return ir_add_const(a, c);
		if (op == NSUB)
			return ir_add_const(a, -c);
		if (op == NSHL)
			return ir_shift(a, c & 31, 0);
		if (op == NSHR)
			return ir_shift(a, c & 31, u ? 1 : 2);
		if (op == NMUL)
			return ir_multiply(a, c);
		if (op == NAND && (c == 255 || c == 65535)) { /* a mask is a zero extension */
			d = new_vreg();
			i = ir_add(IEXT, d, a, -1);
			i->imm = c == 255 ? 1 : 2;
			i->aux = 1;
			return d;
		}
		if (op == NDIV && k && u)
			return ir_shift(a, k, 1);
		if (op == NMOD && k && u)
			return ir_binary(IAND, a, ir_const(c - 1));
		if (op == NDIV && k) {
			t = ir_shift(ir_shift(a, 31, 2), 32 - k, 1);
			return ir_shift(ir_binary(IADD, a, t), k, 2);
		}
		if (op == NMOD && k) {
			t = ir_shift(ir_shift(a, 31, 2), 32 - k, 1);
			d = ir_binary(IADD, a, t);
			d = ir_binary(IAND, d, ir_const(c - 1));
			return ir_binary(ISUB, d, t);
		}
		if ((op == NDIV || op == NMOD) && c > 2) {
			d = ir_divide(a, c, u);
			if (op == NDIV)
				return d;
			return ir_binary(ISUB, a, ir_multiply(d, c));
		}
	}
	t = gen_value(b);
	if (op == NADD)
		return ir_binary(IADD, a, t);
	if (op == NSUB)
		return ir_binary(ISUB, a, t);
	if (op == NMUL)
		return ir_binary(IMUL, a, t);
	if (op == NAND)
		return ir_binary(IAND, a, t);
	if (op == NOR)
		return ir_binary(IOR, a, t);
	if (op == NXOR)
		return ir_binary(IXOR, a, t);
	if (op == NSHL)
		return ir_binary(ISHL, a, t);
	if (op == NSHR)
		return ir_binary(u ? ISHR : ISAR, a, ir_unary(INEG, t));
	d = new_vreg();
	i = ir_add(IDIV, d, a, t);
	i->aux = (u ? 1 : 0) + (op == NMOD ? 2 : 0);
	return d;
}

int condition_of(int op, int u)
{
	if (op == NEQ)
		return CEQ;
	if (op == NNE)
		return CNE;
	if (op == NLT)
		return u ? CLO : CLT;
	return u ? CLS : CLE;
}

int mirror_condition(int c)
{
	if (c == CLT)
		return CGT;
	if (c == CLE)
		return CGE;
	if (c == CLO)
		return CHI;
	if (c == CLS)
		return CHS;
	return c;
}

/* Prefer the comparisons with 0 and the smaller constants. Nonzero when
   the constant can stay in the instruction. */
int simplify_compare(int *cc, int *imm)
{
	int c = *cc;
	int v = *imm;

	if ((c == CGE || c == CLT) && v > 0 && constant_cost(v) >= constant_cost(v - 1)) {
		c = c == CGE ? CGT : CLE; /* >= v is > v - 1 */
		v--;
	} else if ((c == CGT || c == CLE) && v > 0 && v < 0x7FFFFFFF &&
	           constant_cost(v) > constant_cost(v + 1)) {
		c = c == CGT ? CGE : CLT;
		v++;
	} else if ((c == CGT || c == CLE) && v == -1) {
		c = c == CGT ? CGE : CLT;
		v = 0;
	} else if ((c == CHS || c == CLO) && v == 1) {
		c = c == CHS ? CNE : CEQ;
		v = 0;
	} else if ((c == CHI || c == CLS) && !v)
		c = c == CHI ? CNE : CEQ;
	*cc = c;
	*imm = v;
	return (!v && c < CHS) || (c <= CNE && v >= -128 && v <= 127);
}

/* x % 8 == 0 whenever x & 7 is, whatever the sign */
void mask_remainder(struct Node *n)
{
	if (n->op == NMOD && n->rhs->op == NNUM && exact_log2(n->rhs->value)) {
		n->op = NAND;
		n->rhs = new_number(n->rhs->value - 1);
	}
}

/* evaluate the operands of comparison n; returns the condition code */
int gen_compare_operands(struct Node *n, int *a, int *b, int *imm)
{
	struct Node *l = n->lhs;
	struct Node *r = n->rhs;
	int cc = condition_of(n->op, n->value);

	if (l->op == NNUM && r->op != NNUM) {
		l = n->rhs;
		r = n->lhs;
		cc = mirror_condition(cc);
	}
	if (cc <= CNE && r->op == NNUM && !r->value)
		mask_remainder(l);
	*a = gen_value(l);
	*b = -1;
	*imm = 0;
	if (r->op == NNUM) {
		*imm = r->value;
		if (!simplify_compare(&cc, imm))
			*b = ir_const(*imm);
	} else
		*b = gen_value(r);
	return cc;
}

/* copy size bytes in units of the type's alignment */
void gen_block_copy(int dst, int src, int size, int unit)
{
	int to, from, left, t, top, off;
	struct Ins *x;

	if (unit > 4)
		unit = 4;
	if (size <= 4 * unit) {
		for (off = 0; off < size; off += unit) {
			t = new_vreg();
			x = ir_add(ILOAD, t, src, -1);
			x->aux = unit;
			x->imm = off;
			x->label = 0;
			x = ir_add(ISTORE, -1, dst, t);
			x->aux = unit;
			x->imm = off;
			x->label = 0;
		}
		return;
	}
	to = ir_unary(IMOV, dst);
	from = ir_unary(IMOV, src);
	left = ir_const(size / unit);
	is_variable[to] = is_variable[from] = is_variable[left] = 1;
	top = new_label();
	ir_label(top);
	t = new_vreg();
	x = ir_add(ILOADP, t, from, -1);
	x->aux = unit;
	x->label = 0;
	x = ir_add(ISTORE, -1, to, t);
	x->aux = unit;
	x->label = 0;
	x = ir_add(IADDI, to, to, -1);
	x->imm = unit;
	x = ir_add(IADDI, left, left, -1);
	x->imm = -1; /* last, to become DT */
	ir_branch(CNE, left, -1, 0, top);
}

int gen_call(struct Node *n)
{
	int av[ARGS_MAX];
	int callee = -1;
	int c = 0, r = 0, s = 4;
	int i, d, abi, hidden = -1, pair = -1;
	struct Node *a;
	struct Ins *x;

	abi = n->sym ? n->sym->abi : n->rhs->type->base->abi;
	for (i = 0; i < 4; i++)
		av[i] = -1;
	for (a = n->lhs; a; a = a->next) {
		d = gen_value(a->lhs);
		if (abi == ABI_GCC && a->value == 2) {
			hidden = d;
			continue;
		}
		i = abi != ABI_SHC ? c++ : a->value || r == 4 ? s++ : r++;
		if (i >= ARGS_MAX - 1)
			compile_error("too many args");
		av[i] = d;
	}
	if (abi == ABI_SHC)
		c = s > 4 ? s : r;
	if (hidden >= 0)
		av[c++] = hidden;
	if (n->third)
		pair = gen_value(n->third);
	if (call_arg_count + c >= MAXARG)
		compile_error("too many args");
	if (!n->sym)
		callee = gen_value(n->rhs);
	d = n->type == type_void ? -1 : new_vreg();
	x = ir_add(ICALL, d, callee, -1);
	x->imm = call_arg_count;
	x->aux = c;
	x->sym = n->sym;
	x->src2 = (abi == ABI_MS) | (hidden >= 0) << 1;
	for (i = 0; i < c; i++)
		call_args[call_arg_count++] = av[i];
	if (pair >= 0)
		ir_add(ISTPAIR, -1, pair, -1);
	return d;
}

int gen_value(struct Node *n)
{
	int a, b, d, off, l1;
	int l2, old;
	struct Type *ty;
	struct Ins *x;

	switch (n->op) {
	case NNUM:
		return ir_const(n->value);
	case NSTR:
		return ir_address(REL_STRING, n->value, 0);
	case NFUNCADDR:
		n->sym->uses = 1;
		return ir_address(REL_SYMBOL, 0, n->sym);
	case NVARARGS:
		d = ir_with_imm(IADDRL, -1, 0);
		ir[ir_count - 1].aux = 1; /* counted from the incoming arguments */
		return d;
	case NBITS:
		return gen_value(n->rhs);
	case NCOPY:
		a = gen_address(n->lhs);
		a = gen_address_value(a, address_offset);
		b = gen_address(n->rhs);
		b = gen_address_value(b, address_offset);
		gen_block_copy(a, b, n->value, n->third->value);
		return a;
	case NVAR:
		if (is_register_var(n))
			return n->sym->vreg - 1;
	case NDEREF:
	case NMEMBER:
		a = gen_place(n);
		return gen_load(n->type, a, address_offset);
	case NADDR:
		a = gen_address(n->lhs);
		return gen_address_value(a, address_offset);
	case NCAST:
		return ir_extend(n->type, gen_value(n->lhs));
	case NCOMMA:
		gen_value(n->lhs);
		return gen_value(n->rhs);
	case NSTMTS:
		gen_stmt(n->lhs);
		return gen_value(n->rhs);
	case NNEG:
		return ir_unary(INEG, gen_value(n->lhs));
	case NBNOT:
		return ir_unary(INOT, gen_value(n->lhs));
	case NNOT:
		a = gen_value(n->lhs);
		d = new_vreg();
		x = ir_add(ISET, d, a, -1);
		x->aux = CEQ;
		return d;
	case NEQ:
	case NNE:
	case NLT:
	case NLE:
		l1 = gen_compare_operands(n, &a, &b, &off);
		d = new_vreg();
		x = ir_add(ISET, d, a, b);
		x->aux = l1;
		x->imm = off;
		return d;
	case NASSIGN:
		if (is_register_var(n->lhs)) {
			d = n->lhs->sym->vreg - 1;
			assign_to(d, ir_extend(n->type, gen_value(n->rhs)));
			return d;
		}
		a = gen_place(n->lhs);
		off = address_offset;
		b = gen_value(n->rhs);
		gen_store(n->type, a, off, b);
		return ir_extend(n->type, b);
	case NOPASSIGN:
		ty = n->lhs->type;
		if (is_register_var(n->lhs)) {
			d = n->lhs->sym->vreg - 1;
			b = gen_binary(n->value, d, n->rhs,
			               is_unsigned_type(ty) ||
			                   (is_unsigned_type(n->rhs->type) && n->value != NSHR));
			assign_to(d, ir_extend(ty, b));
			return d;
		}
		a = gen_place(n->lhs);
		off = address_offset;
		old = gen_load(ty, a, off);
		b = gen_binary(n->value, old, n->rhs,
		               is_unsigned_type(ty) ||
		                   (is_unsigned_type(n->rhs->type) && n->value != NSHR));
		gen_store(ty, a, off, b);
		return ir_extend(ty, b);
	case NPOSTINC:
		ty = n->lhs->type;
		if (is_register_var(n->lhs)) {
			d = n->lhs->sym->vreg - 1;
			old = ir_unary(IMOV, d);
			assign_to(d, ir_extend(ty, ir_add_const(d, n->value)));
			return old;
		}
		a = gen_place(n->lhs);
		off = address_offset;
		old = gen_load(ty, a, off);
		gen_store(ty, a, off, ir_add_const(old, n->value));
		return old;
	case NCALL:
		return gen_call(n);
	case NCOND:
		l1 = new_label();
		l2 = new_label();
		d = new_vreg();
		is_variable[d] = 1;
		gen_branch(n->lhs, 0, l1);
		a = gen_value(n->rhs);
		if (a >= 0)
			assign_to(d, a);
		ir_jump(l2);
		ir_label(l1);
		a = gen_value(n->third);
		if (a >= 0)
			assign_to(d, a);
		ir_label(l2);
		return d;
	case NLAND:
	case NLOR:
		l1 = new_label();
		l2 = new_label();
		d = new_vreg();
		is_variable[d] = 1;
		gen_branch(n, 0, l1);
		x = ir_add(IIMM, d, -1, -1);
		x->imm = 1;
		ir_jump(l2);
		ir_label(l1);
		x = ir_add(IIMM, d, -1, -1);
		x->imm = 0;
		ir_label(l2);
		return d;
	default:
		a = gen_value(n->lhs);
		return gen_binary(n->op, a, n->rhs,
		                  n->value ? n->value
		                           : (n->type->kind == TPTR && n->op == NSHR));
	}
	return 0;
}

/* The bound that n puts on a variable from below (up 0) or from above:
   v >= bound or v <= bound */
int is_bound(struct Node *n, int up, struct Node **v, int *bound)
{
	struct Node *l = n->lhs;
	struct Node *r = n->rhs;
	int strict = n->op == NLT;

	if ((n->op != NLT && n->op != NLE) || n->value)
		return 0;
	if (up) {
		*v = l;
		*bound = r->value - strict;
	} else {
		*v = r;
		*bound = l->value + strict;
		r = l;
	}
	return is_register_var(*v) && r->op == NNUM && r->value > -1000000 &&
	       r->value < 1000000;
}

/* lo <= v && v <= hi is one unsigned comparison, v - lo <= hi - lo */
int gen_range_branch(struct Node *n, int when, int lab)
{
	struct Node *v, *w;
	int lo, hi, a, i;

	for (i = 0; i < 2; i++)
		if (is_bound(i ? n->rhs : n->lhs, 0, &v, &lo) &&
		    is_bound(i ? n->lhs : n->rhs, 1, &w, &hi) && v->sym == w->sym &&
		    hi - lo > 0) {
			a = ir_add_const(gen_value(v), -lo);
			ir_branch(when ? CLS : CHI, a, ir_const(hi - lo), 0, lab);
			return 1;
		}
	return 0;
}

void gen_branch(struct Node *n, int when, int lab)
{
	int a, b, cc, skip;

	if (n->op >= NEQ && n->op <= NLE) {
		cc = gen_compare_operands(n, &a, &b, &skip);
		if (!when)
			cc ^= 1;
		ir_branch(cc, a, b, skip, lab);
		return;
	}
	if (n->op == NNOT) {
		gen_branch(n->lhs, !when, lab);
		return;
	}
	if (n->op == NLAND && gen_range_branch(n, when, lab))
		return;
	if (n->op == NLAND || n->op == NLOR) {
		if ((n->op == NLOR) == when) {
			gen_branch(n->lhs, when, lab);
			gen_branch(n->rhs, when, lab);
		} else {
			skip = new_label();
			gen_branch(n->lhs, !when, skip);
			gen_branch(n->rhs, when, lab);
			ir_label(skip);
		}
		return;
	}
	if (n->op == NNUM) {
		if ((n->value != 0) == when)
			ir_jump(lab);
		return;
	}
	mask_remainder(n);
	a = gen_value(n);
	ir_branch(when ? CNE : CEQ, a, -1, 0, lab);
}

/* dense cases use a table of 32-bit addresses, sparse ones a compare chain */
void gen_switch(struct Node *n, int v)
{
	struct Node *s;
	struct Ins *x;
	int count = 0;
	int low = 0;
	int high = 0;
	int range, fallback, i, first;

	for (s = n->third; s; s = s->third) {
		s->body->value = new_label();
		if (!count || s->value < low)
			low = s->value;
		if (!count || s->value > high)
			high = s->value;
		count++;
	}
	fallback = break_label;
	if (n->rhs) {
		fallback = new_label();
		n->rhs->body->value = fallback;
	}
	range = high - low + 1;
	if (count >= 5 && range > 0 && range <= TABLE_MAX && range <= 3 * count &&
	    low > -8000000 && low < 8000000) {
		if (switch_label_count + range > SWITCH_MAX)
			compile_error("switch tables too large");
		first = switch_label_count;
		for (i = 0; i < range; i++)
			switch_labels[switch_label_count++] = fallback;
		for (s = n->third; s; s = s->third)
			switch_labels[first + s->value - low] = s->body->value;
		x = ir_add(ISWITCH, -1, v, -1);
		x->imm = low;
		x->aux = range;
		x->label = fallback;
		x->sym = 0;
		x->depth = first;
		return;
	}
	for (s = n->third; s; s = s->third)
		if (s->value >= -128 && s->value <= 127)
			ir_branch(CEQ, v, -1, s->value, s->body->value);
		else
			ir_branch(CEQ, v, ir_const(s->value), 0, s->body->value);
	ir_jump(fallback);
}

/* for (v = constant; v < constant; ...) needs no test before the first round */
int starts_true(struct Node *n)
{
	struct Node *a = n->lhs;
	struct Node *c = n->rhs;

	if (!a || a->op != SEXPR || c->op < NEQ || c->op > NLE)
		return 0;
	a = a->lhs;
	if (a->op != NASSIGN || a->lhs->op != NVAR || a->rhs->op != NNUM ||
	    a->type->size != 4)
		return 0;
	if (c->lhs->op == NVAR && c->lhs->sym == a->lhs->sym && c->rhs->op == NNUM)
		return fold_constant(c->op, a->rhs->value, c->rhs->value, c->value);
	if (c->rhs->op == NVAR && c->rhs->sym == a->lhs->sym && c->lhs->op == NNUM)
		return fold_constant(c->op, c->lhs->value, a->rhs->value, c->value);
	return 0;
}

void gen_stmt(struct Node *n)
{
	int l1, l2, l3, ob, oc;
	int v;
	struct Node *s;

	if (!n)
		return;
	switch (n->op) {
	case SEXPR:
		gen_value(n->lhs);
		break;
	case SBLOCK:
		for (s = n->lhs; s; s = s->next)
			gen_stmt(s);
		break;
	case SIF:
		l1 = new_label();
		gen_branch(n->lhs, 0, l1);
		gen_stmt(n->rhs);
		if (n->third) {
			l2 = new_label();
			ir_jump(l2);
			ir_label(l1);
			gen_stmt(n->third);
			ir_label(l2);
		} else
			ir_label(l1);
		break;
	case SFOR:
	case SDO:
		ob = break_label;
		oc = continue_label;
		l1 = new_label();
		break_label = new_label();
		continue_label = new_label();
		l3 = new_label();
		gen_stmt(n->lhs);
		if (n->op == SFOR && n->rhs && !starts_true(n))
			ir_jump(l3);
		loop_depth++;
		ir_label(l1);
		gen_stmt(n->body);
		ir_label(continue_label);
		gen_stmt(n->third);
		ir_label(l3);
		if (n->rhs)
			gen_branch(n->rhs, 1, l1);
		else
			ir_jump(l1);
		loop_depth--;
		ir_label(break_label);
		break_label = ob;
		continue_label = oc;
		break;
	case SSWITCH:
		ob = break_label;
		break_label = new_label();
		v = gen_value(n->lhs);
		gen_switch(n, v);
		gen_stmt(n->body);
		ir_label(break_label);
		break_label = ob;
		break;
	case SCASE:
	case SDEFAULT:
		ir_label(n->body->value);
		break;
	case SRET:
		v = -1;
		if (n->lhs)
			v = ir_extend(current_function->type,
			              gen_value(n->lhs)); /* Hidden first arg for struct return */
		ir_add(IRET, -1, v, -1)->aux = n->value;
		break;
	case SBREAK:
		ir_jump(break_label);
		break;
	case SCONT:
		ir_jump(continue_label);
		break;
	case SLABEL:
		if (goto_ir[n->value] < 0)
			goto_ir[n->value] = new_label();
		ir_label(goto_ir[n->value]);
		break;
	case SGOTO:
		if (goto_ir[n->value] < 0)
			goto_ir[n->value] = new_label();
		ir_jump(goto_ir[n->value]);
		break;
	}
}
