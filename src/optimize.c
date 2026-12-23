/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* Value numbering on three-address code. A value is known by the place that
   computed it and the register it went to, (place << 13) | register. The
   register still holds the value while value_id[] agrees. */

#define ID_BITS  13
#define ID_MASK  8191
#define LOOKBACK 160
int value_id[MAXV];
/* Work space borrowed from the register allocator, which runs later */
int *id1,
    *id2;    /* operand values of each instruction. id1 of a label: its dominator */
int *old_id; /* what the result register held before */
int *first_jump, *last_jump; /* to each label */
int *use_count;
int region_start;

void set_operand(struct Ins *i, int k, int v)
{
	int old = operand(i, k);

	if (old >= 0)
		use_count[old]--;
	if (v >= 0)
		use_count[v]++;
	if (i->op == ICALL) {
		if (k == i->aux)
			i->src1 = v;
		else
			call_args[i->imm + k] = v;
	} else if (k == 2)
		i->imm = v;
	else if (k)
		i->src2 = v;
	else
		i->src1 = v;
}

void drop(struct Ins *x)
{
	set_operand(x, 0, -1);
	set_operand(x, 1, -1);
	x->op = INOP;
	x->dest = -1;
}

int value_of(int v)
{
	if (value_id[v] >> ID_BITS < region_start)
		value_id[v] = (region_start << ID_BITS) | v;
	return value_id[v];
}

/* a register that still holds the value, or -1 */
int holder(int id)
{
	int v = id & ID_MASK;

	return value_of(v) == id ? v : -1;
}

/* the instruction that computed the value, or a harmless one */
struct Ins *definition(int id)
{
	static struct Ins unknown;

	if (id >= 0 && ir[id >> ID_BITS].dest == (id & ID_MASK))
		return &ir[id >> ID_BITS];
	unknown.op = INOP;
	return &unknown;
}

/* The object an address points into, when that is plain to see */
struct Ins *address_root(int id)
{
	struct Ins *x, *y;
	int n;

	for (n = 0; n < 8; n++) {
		x = definition(id);
		if (x->op == IADDRG || x->op == IADDRL)
			return x;
		if (x->op == IADD) {
			y = address_root(id2[x - ir]);
			if (y)
				return y;
		} else if (x->op != IADDI)
			return 0;
		id = id1[x - ir];
	}
	return 0;
}

/* First byte and end of what x, addressed from root r, can touch in its
   section. An anchor has no symbol, but then the place is exact. */
void section_range(struct Ins *x, struct Ins *r, int *lo, int *hi)
{
	if (r->sym) {
		*lo = r->sym->offset;
		*hi = r->sym->offset + r->sym->type->size;
	} else {
		*lo = r->imm + x->imm;
		*hi = r->imm + x->imm + x->aux;
	}
}

/* Can the store at s change what the load at l reads? */
int may_alias(int s, int l)
{
	struct Ins *x = &ir[s];
	struct Ins *y = &ir[l];
	struct Ins *a, *b;
	int x1, x2, y1, y2;

	if (id1[s] == id1[l])
		return x->imm < y->imm + y->aux && y->imm < x->imm + x->aux;
	a = address_root(id1[s]);
	b = address_root(id1[l]);
	if (id1[s] < 0 && b)
		return b->op == IADDRL;
	if (id1[l] < 0 && a)
		return a->op == IADDRL;
	if (!a || !b || (a->op == IADDRL && b->op == IADDRL))
		return 1;
	if (a->op != b->op || a->aux != b->aux)
		return 0;
	if (a->aux != REL_DATA && a->aux != REL_BSS)
		return a->sym == b->sym;
	section_range(x, a, &x1, &x2);
	section_range(y, b, &y1, &y2);
	return x1 < y2 && y1 < x2;
}

int is_commutative(int op)
{
	return op == IADD || op == IMUL || op == IMULH || op == IAND || op == IOR ||
	       op == IXOR;
}

/* An earlier instruction on every path here that computed the same value,
   or a store that left it in memory. Calls would need a saved register to
   carry the value, so stop there. */
int find_value(int i)
{
	struct Ins *x = &ir[i];
	struct Ins *y;
	int k = i - 1;
	int must = i; /* only instructions up to here are on every path */
	int n;

	for (n = 0; k >= region_start && n < LOOKBACK; n++, k--) {
		y = &ir[k];
		if (y->op == ILABEL) {
			if (id2[k] == 1 && k <= must)
				k = id1[k]; /* the code between leads elsewhere */
			else if (id1[k] < must)
				must = id1[k];
			continue;
		}
		if (y->op == ICALL || y->op == IDIV)
			return -1;
		if (y->op == ISTORE && x->op == ILOAD && may_alias(k, i)) {
			if (k <= must && id1[k] == id1[i] && y->imm == x->imm &&
			    y->aux == x->aux && y->label < 2 && holder(id2[k]) >= 0)
				return k;
			return -1;
		}
		if (k > must || y->op != x->op || y->imm != x->imm || y->aux != x->aux ||
		    y->sym != x->sym || y->label != x->label)
			continue;
		if (!(id1[k] == id1[i] && id2[k] == id2[i]) &&
		    !(is_commutative(x->op) && id1[k] == id2[i] && id2[k] == id1[i]))
			continue;
		if (value_of(y->dest) == ((k << ID_BITS) | y->dest))
			return k;
	}
	return -1;
}

/* The jump that every way to this label passes, or -1. What was known
   there is still known unless something in between changed it. */
int dominator(int at)
{
	int e = first_jump[ir[at].label];
	int k, l;

	if (last_jump[ir[at].label] > at)
		return -1;
	for (k = at - 1; k > e; k--) {
		if (e < region_start || at - e > 400)
			return -1;
		if (ir[k].op == ILABEL) {
			l = ir[k].label;
			if (last_jump[l] > at)
				return -1;
			if (first_jump[l] >= 0 && first_jump[l] < e)
				e = first_jump[l];
		}
	}
	return e < region_start ? -1 : e;
}

int is_constant(int id)
{
	return id >= 0 && definition(id)->op == IIMM;
}

void make_constant(struct Ins *x, int v)
{
	int d = x->dest;

	drop(x);
	id1[x - ir] = id2[x - ir] = -1;
	x->op = IIMM;
	x->dest = d;
	x->imm = v;
	x->aux = 0;
}

void make_move(struct Ins *x, int v)
{
	int d = x->dest;

	drop(x);
	x->op = IMOV;
	x->dest = d;
	set_operand(x, 0, v);
	x->imm = 0;
	x->aux = 0;
}

int fold_alu(int op, int a, int b)
{
	if (op == IADD)
		return a + b;
	if (op == ISUB)
		return a - b;
	if (op == IMUL)
		return a * b;
	if (op == IAND)
		return a & b;
	if (op == IOR)
		return a | b;
	return a ^ b;
}

int fold_shift(int v, int n, int kind)
{
	unsigned u = v;

	return kind == 0 ? v << n : kind == 1 ? u >> n : v >> n;
}

int fold_extend(int v, int size, int uns)
{
	int n = size == 1 ? 24 : 16;

	return fold_shift(v << n, n, uns ? 1 : 2);
}

/* Is an extension of this value to size bytes already done? */
int is_extended(struct Ins *y, int size, int uns)
{
	if (y->op == ISET)
		return 1;
	if (y->op == ISHI)
		return uns && y->aux == 1 && y->imm >= 32 - 8 * size;
	if (y->op == ILOAD || y->op == ILOADP)
		return y->aux == size ? (y->label & 1) == uns
		                      : y->aux < size && (!uns || y->label & 1);
	if (y->op == IEXT)
		return y->imm == size ? y->aux == uns : y->imm < size && (!uns || y->aux);
	return 0;
}

/* The load or store at i takes its address from y. An address computed
   earlier may be close enough to reach the place with a displacement. */
void use_anchor(int i, struct Ins *y)
{
	struct Ins *x = &ir[i];
	struct Ins *z;
	int k, n, off;
	int must = i;

	if (y->op != IADDI && y->op != IADDRG && y->op != IADDRL && y->op != IADD)
		return;
	for (n = 0, k = i - 1; k >= region_start && n < 60; n++, k--) {
		z = &ir[k];
		if (z->op == ICALL || z->op == IDIV)
			return;
		if (z->op == ILABEL) {
			if (id2[k] == 1 && k <= must)
				k = id1[k];
			else if (id1[k] < must)
				must = id1[k];
			continue;
		}
		if (k > must || z->op != y->op || z == y || z->aux != y->aux ||
		    z->sym != y->sym || id1[k] != id1[y - ir])
			continue;
		off = z->imm;
		n = y->imm;
		if (y->op == IADD) {
			if (!is_constant(id2[k]) || !is_constant(id2[y - ir]))
				continue;
			off = definition(id2[k])->imm;
			n = definition(id2[y - ir])->imm;
		}
		off = n - off;
		n = 0;
		if (!fits_displacement(x->aux, off) ||
		    value_of(z->dest) != ((k << ID_BITS) | z->dest))
			continue;
		set_operand(x, 0, z->dest);
		id1[i] = value_of(z->dest);
		x->imm = off;
		return;
	}
}

/* Rewrite x, whose operand values are in id1 and id2 */
void simplify(int i)
{
	struct Ins *x = &ir[i];
	struct Ins *y = definition(id1[i]);
	struct Ins *z = definition(id2[i]);
	int p = y - ir; /* only meaningful when y is known */
	int q = z - ir;
	int a, b, c, size;

	switch (x->op) {
	case IADD:
	case ISUB:
	case IMUL:
	case IAND:
	case IOR:
	case IXOR:
		if (y->op == IIMM && z->op == IIMM) {
			make_constant(x, fold_alu(x->op, y->imm, z->imm));
			break;
		}
		if (y->op == IIMM && x->op != ISUB) {
			a = x->src1;
			x->src1 = x->src2;
			x->src2 = a;
			a = id1[i];
			id1[i] = id2[i];
			id2[i] = a;
			y = z;
			z = definition(id2[i]);
			p = q;
		}
		if (z->op != IIMM)
			break;
		c = x->op == ISUB ? -z->imm : z->imm;
		if (x->op == IADD || x->op == ISUB) {
			if (y->op == IADDRG) {
				a = x->dest;
				b = x->depth;
				drop(x);
				*x = *y;
				x->dest = a;
				x->depth = b;
				x->imm += c;
				id1[i] = id2[i] = -1;
			} else if (c >= -128 && c <= 127) {
				set_operand(x, 1, -1);
				id2[i] = -1;
				x->op = IADDI;
				x->imm = c;
				simplify(i);
			}
		} else if (x->op == IAND && (c == 255 || c == 65535)) {
			set_operand(x, 1, -1);
			id2[i] = -1;
			x->op = IEXT;
			x->imm = c == 255 ? 1 : 2;
			x->aux = 1;
			simplify(i);
		}
		break;
	case IADDI:
		if (y->op == IIMM)
			make_constant(x, y->imm + x->imm);
		else if (y->op == IADDI && x->imm + y->imm >= -128 &&
		         x->imm + y->imm <= 127) {
			a = holder(id1[p]);
			if (a >= 0) {
				id1[i] = id1[p];
				set_operand(x, 0, a);
				x->imm += y->imm;
				if (!x->imm)
					make_move(x, a);
			}
		}
		break;
	case INEG:
		if (y->op == IIMM)
			make_constant(x, -y->imm);
		break;
	case ISHI:
		if (y->op == IIMM)
			make_constant(x, fold_shift(y->imm, x->imm, x->aux));
		break;
	case IEXT:
		size = x->imm;
		if (y->op == IIMM) {
			make_constant(x, fold_extend(y->imm, size, x->aux));
			break;
		}
		if (is_extended(y, size, x->aux)) {
			make_move(x, x->src1);
			break;
		}
		if (y->op == IEXT && y->imm >= size) {
			a = holder(id1[p]);
			if (a >= 0) {
				id1[i] = id1[p];
				set_operand(x, 0, a);
			}
		} else if (y->op == ISHI && y->aux == 2 && y->imm <= 32 - 8 * size &&
		           use_count[y->dest] == 1)
			y->aux = 1; /* the copied sign bits are cut off again */
		break;
	case ILOAD:
	case ISTORE:
		c = 0;
		a = -1;
		if (y->op == IADDRL && !y->aux)
			c = y->imm;
		else if (y->op == IADDI) {
			c = y->imm;
			a = holder(id1[p]);
			if (a < 0)
				c = -1;
		} else
			c = -1;
		if (c >= 0 && fits_displacement(x->aux, x->imm + c)) {
			x->imm += c;
			set_operand(x, 0, a);
			id1[i] = a < 0 ? -1 : id1[p];
		} else if (!x->imm)
			use_anchor(i, y);
		if (x->op == ISTORE && z->op == IEXT && x->aux <= z->imm) {
			a = holder(id1[q]);
			if (a >= 0) {
				id2[i] = id1[q];
				set_operand(x, 1, a);
			}
		}
		break;
	case ISET:
	case IBR:
		if (x->aux == CTZ || x->aux == CTNZ)
			break;
		if (z->op == IIMM) {
			c = z->imm;
			a = x->aux;
			if (simplify_compare(&a, &c)) {
				x->aux = a;
				x->imm = c;
				set_operand(x, 1, -1);
				id2[i] = -1;
			}
		}
		if (x->src2 >= 0 || x->imm || x->aux > CNE)
			break;
		if (y->op == ISET) { /* branch on the comparison itself */
			a = y->src1 >= 0 ? holder(id1[p]) : -1;
			b = y->src2 >= 0 ? holder(id2[p]) : -1;
			if (a < 0 || (y->src2 >= 0 && b < 0))
				break;
			x->aux = y->aux ^ (x->aux == CEQ);
			x->imm = y->imm;
			set_operand(x, 0, a);
			set_operand(x, 1, b);
			id1[i] = id1[p];
			id2[i] = id2[p];
		} else if (y->op == IAND && use_count[y->dest] == 1) {
			a = holder(id1[p]);
			b = holder(id2[p]);
			if (a < 0 || b < 0)
				break;
			x->aux += CTZ;
			set_operand(x, 0, a);
			id1[i] = id1[p];
			z = definition(id2[p]);
			if (z->op == IIMM && z->imm >= 0 && z->imm < 256)
				x->imm = z->imm;
			else {
				set_operand(x, 1, b);
				id2[i] = id2[p];
			}
		}
		break;
	}
}

void note_jump(int label, int at)
{
	if (first_jump[label] < 0)
		first_jump[label] = at;
	last_jump[label] = at;
}

void find_jumps(void)
{
	struct Ins *x;
	int i, k;

	for (i = 0; i < label_count; i++)
		first_jump[i] = last_jump[i] = -1;
	for (i = 0; i < ir_count; i++) {
		x = &ir[i];
		if (x->op == ILABEL)
			label_pos[x->label] = i;
		if (x->op == IBR || x->op == IJMP || x->op == ISWITCH)
			note_jump(x->label, i);
		if (x->op == ISWITCH)
			for (k = 0; k < x->aux; k++)
				note_jump(switch_labels[x->depth + k], i);
	}
}

void number_values(void)
{
	struct Ins *x;
	int i, k, v, id, h;

	id1 = (int *)interference;
	id2 = id1 + MAXIR;
	first_jump = id2 + MAXIR;
	last_jump = first_jump + JUMP_MAX;
	use_count = last_jump + JUMP_MAX;
	old_id = use_count + MAXV;
	find_jumps();
	/* a label nobody jumps to only gets in the way. The first is the end. */
	for (i = 0; i < ir_count; i++)
		if (ir[i].op == ILABEL && ir[i].label && first_jump[ir[i].label] < 0)
			ir[i].op = INOP;
	for (v = 0; v < vreg_count; v++) {
		use_count[v] = 0;
		value_id[v] = v;
	}
	for (i = 0; i < ir_count; i++) {
		x = &ir[i];
		for (k = 0; k < operand_count(x); k++)
			if (operand(x, k) >= 0)
				use_count[operand(x, k)]++;
	}
	region_start = 0;
	for (i = 0; i < ir_count; i++) {
		x = &ir[i];
		if (x->op == ILABEL) {
			id2[i] = 0;
			id1[i] = first_jump[x->label] < 0 ? -1 : dominator(i);
			if (id1[i] >= 0 && id1[i] == last_jump[x->label] && leaves(&ir[i - 1])) {
				/* only that jump comes here: undo the code between */
				id2[i] = 1;
				for (k = i - 1; k > id1[i]; k--) {
					if (ir[k].dest >= 0)
						value_id[ir[k].dest] = old_id[k];
					if (ir[k].op == ILOADP)
						value_id[ir[k].src1] = id2[k];
				}
			} else if (id1[i] >= 0)
				for (k = id1[i] + 1; k < i; k++) {
					v = ir[k].dest;
					if (v >= 0)
						value_id[v] = (i << ID_BITS) | v;
					if (ir[k].op == ILOADP)
						value_id[ir[k].src1] = (i << ID_BITS) | ir[k].src1;
				}
			else
				region_start = i;
			continue;
		}
		if (x->op == INOP)
			continue;
		id1[i] = id2[i] = -1;
		for (k = 0; k < operand_count(x); k++) {
			v = operand(x, k);
			if (v < 0)
				continue;
			id = value_of(v);
			h = holder(id);
			if (h >= 0 && h != v && (is_variable[h] || !is_variable[v]) &&
			    x->op != ILOADP)
				set_operand(x, k, h);
			if (x->op != ICALL) {
				if (k)
					id2[i] = id;
				else
					id1[i] = id;
			}
		}
		simplify(i);
		v = x->dest;
		if (v < 0)
			continue;
		old_id[i] = value_id[v];
		if (x->op == ILOADP) {
			id2[i] = value_id[x->src1];
			value_id[x->src1] = (i << ID_BITS) | x->src1;
		}
		if (x->op != IMOV && x->op != IDIV && is_pure(x) && x->op != IPARAM) {
			k = find_value(i);
			/* loading a small constant is as good as a move */
			if (k >= 0 && !(x->op == IIMM && is_variable[v] && x->imm >= -128 &&
			                x->imm <= 127)) {
				if (ir[k].op == ISTORE) {
					id = id2[k];
					if (x->aux == 4)
						make_move(x, holder(id));
					else {
						k = x->aux;
						h = x->label & 1;
						make_move(x, holder(id));
						x->op = IEXT;
						x->imm = k;
						x->aux = h;
						id1[i] = id;
						id2[i] = -1;
						simplify(i);
					}
				} else
					make_move(x, ir[k].dest);
			}
		}
		if (x->op == IMOV) {
			id = value_of(x->src1);
			if (value_of(v) == id) {
				drop(x);
				continue;
			}
			if (is_variable[v] && is_constant(id) && definition(id)->imm >= -128 &&
			    definition(id)->imm <= 127)
				make_constant(x, definition(id)->imm);
			else {
				value_id[v] = id;
				continue;
			}
		}
		value_id[v] = (i << ID_BITS) | v;
	}
}

/* Does x read or write register v? */
int touches(struct Ins *x, int v)
{
	int k;

	if (x->dest == v)
		return 1;
	for (k = 0; k < operand_count(x); k++)
		if (operand(x, k) == v)
			return 1;
	return 0;
}

int ends_block(int op)
{
	return op == ILABEL || op == IBR || op == IJMP || op == IRET || op == ISWITCH;
}

/* t = p; p += n; ... *t   becomes   ... *p; p += n   or a stepping load */
void step_pointer(int i)
{
	struct Ins *x = &ir[i];
	struct Ins *y, *step;
	int p = x->src1;
	int t = x->dest;
	int j = i + 1;
	int k;

	while (j < ir_count && ir[j].op == INOP)
		j++;
	step = &ir[j];
	if (x->op == ILOAD) {
		/* a load now, the step a little later */
		if (p < 0 || x->imm || t == p)
			return;
		while (j < ir_count && j < i + 12 && !ends_block(ir[j].op) &&
		       !touches(&ir[j], p))
			j++;
		step = &ir[j];
		if (j < ir_count && step->op == IADDI && step->dest == p && step->src1 == p &&
		    step->imm == x->aux) {
			drop(step);
			x->op = ILOADP;
		}
		return;
	}
	if (j >= ir_count || step->op != IADDI || step->dest != p || step->src1 != p ||
	    use_count[t] != 1 || is_variable[t])
		return;
	for (k = j + 1; k < ir_count; k++) {
		y = &ir[k];
		if (ends_block(y->op) || touches(y, p))
			return;
		if (!touches(y, t))
			continue;
		if (y->src1 != t || y->imm)
			return;
		if (y->op == ILOAD && y->aux == step->imm)
			y->op = ILOADP;
		else if (y->op != ISTORE && y->op != ILOAD)
			return;
		set_operand(y, 0, p);
		drop(x);
		if (y->op == ILOADP)
			drop(step);
		else {
			*x = *step;
			for (; j < k; j++)
				ir[j] = ir[j + 1];
			ir[k] = *x;
			x->op = INOP;
			x->dest = x->src1 = x->src2 = -1;
		}
		return;
	}
}

/* a load or store through a sum used once can add for itself */
void index_access(int i)
{
	struct Ins *x = &ir[i];
	struct Ins *y;
	int k, t, a;

	t = x->src1;
	if (t < 0 || x->imm || use_count[t] != 1 || is_variable[t])
		return;
	for (k = i - 1; k >= 0 && !ends_block(ir[k].op) && ir[k].op != ICALL &&
	                ir[k].op != IDIV && ir[k].dest != t;
	     k--)
		;
	if (k < 0 || ir[k].op != IADD || ir[k].dest != t)
		return;
	y = &ir[k];
	for (k++; k < i; k++)
		if (ir[k].dest == y->src1 || ir[k].dest == y->src2 ||
		    (ir[k].op == ILOADP && (ir[k].src1 == y->src1 || ir[k].src1 == y->src2)))
			return;
	/* the operand in r0 is spoiled, so take the one not needed again */
	a = use_count[y->src2] == 1 && !is_variable[y->src2];
	if (x->op == ISTORE) {
		x->op = ISTOREX;
		x->imm = x->src2;
	} else
		x->op = ILOADX;
	x->src1 = a ? y->src2 : y->src1;
	x->src2 = a ? y->src1 : y->src2;
	y->op = INOP;
	y->dest = y->src1 = y->src2 = -1;
}

void rename_operands(struct Ins *x, int from, int to)
{
	int k;

	for (k = 0; k < operand_count(x); k++)
		if (operand(x, k) == from)
			set_operand(x, k, to);
}

int insert_at(int at)
{
	int i;

	if (ir_count >= MAXIR)
		return 0;
	for (i = ir_count++; i > at; i--)
		ir[i] = ir[i - 1];
	return 1;
}

/* Load constants and addresses once, before a loop without calls */
int hoist_constants(int first, int last)
{
	struct Ins *x, *y;
	struct Ins one;
	int at = first;
	int count = 0;
	int i, j, k, l, wide;

	if (first && ir[first - 1].op == IJMP)
		at--; /* the jump to the test at the bottom */
	for (i = first; i <= last; i++) {
		if (ir[i].op == ICALL || ir[i].op == IDIV || ir[i].op == ISWITCH)
			return 0;
		if (ir[i].op == ILABEL) {
			l = ir[i].label;
			if (first_jump[l] >= 0 && (first_jump[l] < at || last_jump[l] > last))
				return 0;
		}
	}
	for (wide = 1; wide >= 0; wide--)
		for (i = first; i <= last; i++) {
			x = &ir[i];
			if ((x->op != IADDRG && x->op != IADDRL && x->op != IIMM) ||
			    is_variable[x->dest] ||
			    (x->op == IIMM && (constant_cost(x->imm) > 1) != wide))
				continue;
			if (count >= 4)
				break;
			/* the others like it can use the same register */
			for (j = i + 1; j <= last; j++) {
				y = &ir[j];
				if (y->op != x->op || y->imm != x->imm || y->aux != x->aux ||
				    y->sym != x->sym || is_variable[y->dest])
					continue;
				l = y->dest;
				for (k = j; k < ir_count; k++)
					rename_operands(&ir[k], l, x->dest);
				drop(y);
			}
			one = *x;
			one.depth = at ? ir[at - 1].depth : 0;
			for (k = i; k > at; k--)
				ir[k] = ir[k - 1];
			ir[at++] = one;
			first++;
			count++;
		}
	return count;
}

void hoist_loops(void)
{
	struct Ins *x;
	int i, k;

	find_jumps();
	for (i = 0; i < ir_count; i++) {
		x = &ir[i];
		if (x->op != IBR && x->op != IJMP)
			continue;
		k = label_pos[x->label];
		if (k < i && hoist_constants(k, i))
			find_jumps();
	}
}

/* d = 1 when the comparison holds */
void make_set(struct Ins *x, int d, int cc)
{
	x->op = ISET;
	x->dest = d;
	x->aux = cc;
	x->label = -1;
}

/*  if (c) d = A; else d = B;   A a constant or a register
    becomes  d = A; if (!c) d = B;  or  d = c  */
void flatten_choice(int i)
{
	struct Ins *x = &ir[i];
	struct Ins *a = x + 1;
	struct Ins *b;
	int d = a->dest;
	int k, l;

	if (i + 5 >= ir_count || (a->op != IIMM && a->op != IMOV && a->op != IADDRG) ||
	    a[1].op != IJMP || a[2].op != ILABEL || a[2].label != x->label ||
	    first_jump[x->label] != i || last_jump[x->label] != i)
		return;
	l = a[1].label;
	for (k = i + 4; k < ir_count && ir[k].op != ILABEL; k++)
		if (ends_block(ir[k].op) || ir[k].op == ICALL || ir[k].op == IDIV ||
		    (ir[k].dest == d ? 0 : touches(&ir[k], d)))
			return;
	if (k >= ir_count || ir[k].label != l || ir[k - 1].dest != d ||
	    operand(&ir[k - 1], 0) == d || operand(&ir[k - 1], 1) == d)
		return;
	b = &ir[k - 1];
	if (a->op == IIMM && b->op == IIMM && k == i + 5 && (a->imm | b->imm) == 1 &&
	    a->imm != b->imm) {
		make_set(x, d, a->imm ? x->aux ^ 1 : x->aux);
		a->op = a[1].op = b->op = INOP;
		a->dest = b->dest = -1;
		return;
	}
	if (d == x->src1 || d == x->src2 || (a->op == IMOV && a->src1 == d))
		return;
	a[2] = *x; /* room for the two to change places */
	*x = *a;
	*a = a[2];
	a->aux ^= 1;
	a->label = l;
	a[1].op = INOP;
	a[2].op = INOP;
	a[2].dest = a[2].src1 = a[2].src2 = -1;
}

/*  if (c) return N;   branches to another return N nearby */
void share_return(int i)
{
	struct Ins *x = &ir[i];
	int k, n, l;

	if (i + 3 >= ir_count || x[1].op != IIMM || x[2].op != IRET ||
	    x[2].src1 != x[1].dest || x[3].op != ILABEL || x[3].label != x->label)
		return;
	for (n = 3; n < 50; n++)
		for (k = i + n; k >= i - n; k -= 2 * n)
			if (k > 0 && k < ir_count - 1 && ir[k].op == IIMM &&
			    ir[k].imm == x[1].imm && ir[k + 1].op == IRET &&
			    ir[k + 1].src1 == ir[k].dest) {
				x[1].op = x[2].op = INOP;
				x[1].dest = x[2].src1 = -1;
				x->aux ^= 1;
				if (ir[k - 1].op == ILABEL) {
					x->label = ir[k - 1].label;
					return;
				}
				/* close the gap to make room for a label */
				l = new_label();
				x->label = l;
				if (k > i) {
					for (n = i + 1; n < k - 1; n++)
						ir[n] = ir[n + 1];
				} else {
					for (n = i + 1; n > k; n--)
						ir[n] = ir[n - 1];
					k++;
				}
				x = &ir[k - 1];
				x->op = ILABEL;
				x->label = l;
				x->dest = x->src1 = x->src2 = -1;
				return;
			}
}

void squeeze(void)
{
	int i;
	int n;

	for (n = 0; n < ir_count && ir[n].op != INOP; n++)
		;
	for (i = n; i < ir_count; i++)
		if (ir[i].op != INOP) {
			if (i != n)
				ir[n] = ir[i];
			n++;
		}
	ir_count = n;
}

/* A routine called often from here is worth a register for its address.
   When none is left the address is loaded for each call as before. */
void share_callees(void)
{
	struct Sym *s;
	int i, k, v, first, pass;

	for (first = 0; first < ir_count && ir[first].op == IPARAM; first++)
		;
	for (pass = 0; pass < 2; pass++)
		for (i = first; i < ir_count; i++)
			if (ir[i].op == ICALL && ir[i].sym) /* count in s->index */
				ir[i].sym->index =
				    pass ? ir[i].sym->index + (ir[i].depth ? 2 : 1) : 0;
	for (i = first; i < ir_count; i++) {
		s = ir[i].sym;
		/* BSR reaches those compiled just before */
		if (ir[i].op != ICALL || !s || s->index < 5 ||
		    (s->defined && code_pos - s->offset < 3500) || !insert_at(first))
			continue;
		s->uses = 1;
		v = new_vreg();
		for (k = i + 1; k < ir_count; k++)
			if (ir[k].op == ICALL && ir[k].sym == s) {
				ir[k].sym = 0;
				ir[k].src1 = v;
			}
		ir[first].op = IADDRG;
		ir[first].dest = v;
		ir[first].src1 = ir[first].src2 = -1;
		ir[first].imm = 0;
		ir[first].aux = REL_SYMBOL;
		ir[first].label = -1;
		ir[first].depth = 0;
		ir[first].sym = s;
	}
}

void optimize(void)
{
	struct Ins *x;
	int i;

	number_values();
	for (i = ir_count - 1; i >= 0; i--) {
		x = &ir[i];
		if (x->dest >= 0 && !use_count[x->dest]) {
			if (is_pure(x))
				drop(x);
			else if (x->op == ICALL)
				x->dest = -1;
		}
	}
	for (i = 0; i < ir_count; i++)
		if (ir[i].op == IMOV || ir[i].op == ILOAD)
			step_pointer(i);
	for (i = 0; i < ir_count; i++)
		if (ir[i].op == ILOAD || (ir[i].op == ISTORE && ir[i].src1 != ir[i].src2))
			index_access(i);
	squeeze();
	hoist_loops();
	squeeze();
	find_jumps();
	for (i = 0; i < ir_count; i++)
		if (ir[i].op == IBR)
			flatten_choice(i);
	squeeze();
	for (i = 0; i < ir_count; i++)
		if (ir[i].op == IBR)
			share_return(i);
	squeeze();
	for (i = 0; i < ir_count; i++) {
		x = &ir[i];
		if (x->op >= ISHL && x->op <= ISAR && x->dest == x->src2) {
			/* v = a << v: the count must survive the copy of a */
			if (!insert_at(i))
				compile_error("function too big (IR)");
			x->op = IMOV;
			x->src1 = x->dest;
			x->src2 = -1;
			x->dest = new_vreg();
			ir[++i].src2 = x->dest;
		}
	}
	share_callees();
}
