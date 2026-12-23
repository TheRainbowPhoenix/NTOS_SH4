/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* Live sets -> interference graph -> registers or stack slots */

#define AFFINE 3 /* partners remembered for each value */
int block_start[MAXB];
int block_count;
int label_block[JUMP_MAX];
/* Only values that live across blocks take part in the flow equations */
int set_words;
short flow_index[MAXV];
short flow_value[MAXV];
/* The matrix's row v holds the conflicts with registers 0..v, in whole words */
#ifdef SH4CC_HOST
unsigned interference[MATRIX];
unsigned live_in[SETS];
unsigned live_out[SETS];
unsigned block_use[SETS];
unsigned block_def[SETS];
#else
/* The tree is spent once the function is in ir[]: its nodes make room for the sets */
#define interference ((unsigned *)nodes)
#define live_in      (interference + MATRIX)
#define live_out     (live_in + SETS)
#define block_use    (live_out + SETS)
#define block_def    (block_use + SETS)
char sets_fit_in_nodes[sizeof(nodes) >= (MATRIX + 4 * SETS) * 4 ? 1 : -1];
#endif
short live_list[MAXV]; /* registers live at one instruction */
short live_slot[MAXV]; /* place in that list plus 1 */
int live_count;
int spill_weight[MAXV];
short forbidden[MAXV]; /* a bit per machine register */
short preferred[MAXV];
short affine[AFFINE * MAXV];
short origin[MAXV];       /* the constant load that is all a value ever is, plus 1 */
signed char reg_of[MAXV]; /* -1 when in the frame */
int spill_slot[MAXV];     /* or -2 - n: loaded again as instruction n does */
char in_frame[MAXV];      /* did not get a register in an earlier round */
int spilled, color_count;
int scratch_reserved; /* keep r0 and r1 free for spill code and far jumps */

int bit_test(unsigned *s, int v)
{
	return (s[v >> 5] >> (v & 31)) & 1;
}

void bit_set(unsigned *s, int v)
{
	s[v >> 5] |= 1 << (v & 31);
}

int operand_count(struct Ins *i)
{
	if (i->op == ICALL)
		return i->aux + 1;
	return i->op == ISTOREX ? 3 : 2;
}

int operand(struct Ins *i, int k)
{
	if (i->op == ICALL) {
		if (k == i->aux)
			return i->src1;
		return call_args[i->imm + k];
	}
	return k == 2 ? i->imm : k ? i->src2 : i->src1;
}

/* no effect besides the result */
int is_pure(struct Ins *x)
{
	int op = x->op;

	return (op >= IIMM && op <= IEXT) || op == IDIV || op == ISET || op == IPARAM ||
	       ((op == ILOAD || op == ILOADX) && x->label < 2);
}

int loop_weight(struct Ins *x)
{
	if (x->op == ISWITCH)
		return 1;
	return 1 << (3 * (x->depth > 4 ? 4 : x->depth));
}

/* control does not continue with the next instruction */
int leaves(struct Ins *x)
{
	return x->op == IJMP || x->op == IRET || x->op == ISWITCH ||
	       (x->op == ICALL && x->label > 0);
}

/* Optimization leaves gaps in the numbering. The conflict matrix grows with the
   square of the highest number, so close them. */
void compact_values(void)
{
	int i, k, v;
	int n = 0;
	struct Ins *x;

	for (v = 0; v < vreg_count; v++)
		flow_index[v] = -1;
	for (i = 0; i < ir_count; i++) {
		x = &ir[i];
		if (x->dest >= 0)
			flow_index[x->dest] = 0;
		for (k = operand_count(x) - 1; k >= 0; k--)
			if (operand(x, k) >= 0)
				flow_index[operand(x, k)] = 0;
	}
	for (v = 0; v < vreg_count; v++)
		if (flow_index[v] == 0) {
			is_variable[n] = is_variable[v];
			flow_index[v] = n++;
		}
	for (i = 0; i < ir_count; i++) {
		x = &ir[i];
		if (x->dest >= 0)
			x->dest = flow_index[x->dest];
		if (x->src1 >= 0)
			x->src1 = flow_index[x->src1];
		if (x->op == ISTOREX)
			x->imm = flow_index[x->imm];
		if (x->src2 >= 0 && x->op != ICALL)
			x->src2 = flow_index[x->src2];
	}
	for (i = 0; i < call_arg_count; i++) /* two calls can share a list */
		if (call_args[i] >= 0)
			call_args[i] = flow_index[call_args[i]];
	vreg_count = n;
}

int flow_count;
/* Seen in two blocks, or read before it is written? */
void note_flow(int v, int b, int writes)
{
	if (flow_index[v] == -2 - b || flow_index[v] >= 0)
		return;
	if (writes && flow_index[v] == -1)
		flow_index[v] = -2 - b;
	else {
		flow_index[v] = flow_count;
		flow_value[flow_count++] = v;
	}
}

void compute_liveness(void)
{
	int i, b, k, v, w;
	int changed, s1, s2, n;
	unsigned o;
	struct Ins *x;
	unsigned *in, *out, *use, *def;

	block_count = 0;
	for (i = 0; i < ir_count; i++) {
		x = &ir[i];
		if (!i || x->op == ILABEL || ir[i - 1].op == IBR || leaves(&ir[i - 1])) {
			if (block_count >= MAXB - 1)
				compile_error("function too big (blocks)");
			block_start[block_count++] = i;
		}
		if (x->op == ILABEL)
			label_block[x->label] = block_count - 1;
	}
	block_start[block_count] = ir_count;
	flow_count = 0;
	for (v = 0; v < vreg_count; v++)
		flow_index[v] = -1;
	for (b = 0; b < block_count; b++)
		for (i = block_start[b]; i < block_start[b + 1]; i++) {
			x = &ir[i];
			n = operand_count(x);
			for (k = 0; k < n; k++) {
				v = operand(x, k);
				if (v >= 0)
					note_flow(v, b, 0);
			}
			if (x->dest >= 0)
				note_flow(x->dest, b, 1);
		}
	set_words = (flow_count + 31) >> 5;
	if (block_count * set_words >= SETS)
		compile_error("function too big (liveness)");
	n = block_count * set_words;
	for (i = 0; i < n; i++)
		live_in[i] = live_out[i] = block_use[i] = block_def[i] = 0;
	for (b = 0; b < block_count; b++) {
		use = block_use + b * set_words;
		def = block_def + b * set_words;
		for (i = block_start[b]; i < block_start[b + 1]; i++) {
			x = &ir[i];
			n = operand_count(x);
			for (k = 0; k < n; k++) {
				v = operand(x, k);
				if (v >= 0 && flow_index[v] >= 0 && !bit_test(def, flow_index[v]))
					bit_set(use, flow_index[v]);
			}
			if (x->dest >= 0 && flow_index[x->dest] >= 0)
				bit_set(def, flow_index[x->dest]);
		}
	}
	if (!set_words)
		return;
	do {
		changed = 0;
		for (b = block_count - 1; b >= 0; b--) {
			x = &ir[block_start[b + 1] - 1];
			s1 = -1;
			s2 = -1;
			if (x->op == IJMP || x->op == IBR || x->op == ISWITCH)
				s2 = label_block[x->label];
			if (!leaves(x) && b + 1 < block_count)
				s1 = b + 1;
			out = live_out + b * set_words;
			in = live_in + b * set_words;
			use = block_use + b * set_words;
			def = block_def + b * set_words;
			for (w = 0; w < set_words; w++) {
				o = 0;
				if (s1 >= 0)
					o = live_in[s1 * set_words + w];
				if (s2 >= 0)
					o |= live_in[s2 * set_words + w];
				if (x->op == ISWITCH)
					for (k = 0; k < x->aux; k++)
						o |= live_in[label_block[switch_labels[x->depth + k]] *
						                 set_words +
						             w];
				out[w] = o;
				o = use[w] | (o & ~def[w]);
				if (o != in[w]) {
					in[w] = o;
					changed = 1;
				}
			}
		}
	} while (changed);
}

unsigned *conflict_row(int v)
{
	int q = v >> 5;

	return interference + (q * (q + 1) >> 1) * 32 + (v & 31) * (q + 1);
}

void add_conflict(int a, int b)
{
	if (a > b)
		bit_set(conflict_row(a), b);
	else if (a < b)
		bit_set(conflict_row(b), a);
}

void make_live(int v)
{
	if (!live_slot[v]) {
		live_list[live_count++] = v;
		live_slot[v] = live_count;
	}
}

void make_dead(int v)
{
	int at = live_slot[v];

	if (at) {
		live_count--;
		live_list[at - 1] = live_list[live_count];
		live_slot[live_list[at - 1]] = at;
		live_slot[v] = 0;
	}
}

/* v wants to share a register with u */
void add_affinity(int v, int u)
{
	int k;

	for (k = AFFINE * v; k < AFFINE * v + AFFINE; k++)
		if (affine[k] < 0 || affine[k] == u) {
			affine[k] = u;
			return;
		}
}

/* Machine registers that the code for x overwrites besides its result */
int clobbered(struct Ins *x)
{
	switch (x->op) {
	case ICALL:
	case ISTPAIR:
		return 0xFF;
	case IDIV:
		return 0xF7;
	case ISWITCH:
		return 3;
	case ISHI:
		return shift_cost(x->imm, x->aux) == 3 ? 2 : 0;
	case ISET:
	case IBR:
		return x->src2 < 0 && (x->imm || x->aux >= CTZ);
	case ILOAD:
	case ISTORE:
		return x->aux < 4 && x->imm;
	case ILOADX:
	case ISTOREX:
		return 1;
	}
	return 0;
}

/* Does the code for x pass anything through r0 or r1 to or from the frame? */
int uses_frame(struct Ins *x)
{
	int k, v;

	if ((x->op == ILOAD || x->op == ISTORE) && x->src1 < 0)
		return 1; /* the distance is not known yet */
	if (x->dest >= 0 && in_frame[x->dest])
		return 1;
	for (k = operand_count(x) - 1; k >= 0; k--) {
		v = operand(x, k);
		if (v >= 0 && in_frame[v])
			return 1;
	}
	return 0;
}

/* Walk back through a block's instructions, noting what is live */
void build_interference(void)
{
	int i, b, k, v, w, n;
	int d, a, c, clobber, keep;
	unsigned bits;
	struct Ins *x;

	n = conflict_row(vreg_count) - interference;
	if (n > MATRIX)
		compile_error("function too big (live values)");
	for (i = 0; i < n; i++)
		interference[i] = 0;
	for (v = 0; v < vreg_count; v++) {
		spill_weight[v] = 0;
		forbidden[v] = scratch_reserved ? 3 : 0;
		preferred[v] = 0;
		live_slot[v] = 0;
		origin[v] = 0;
	}
	for (i = 0; i < AFFINE * vreg_count; i++)
		affine[i] = -1;
	for (b = 0; b < block_count; b++) {
		while (live_count)
			make_dead(live_list[0]);
		for (w = 0; w < set_words; w++) {
			bits = live_out[b * set_words + w];
			for (k = 32 * w; bits; k++) {
				if (bits & 1)
					make_live(flow_value[k]);
				bits >>= 1;
			}
		}
		for (i = block_start[b + 1] - 1; i >= block_start[b]; i--) {
			x = &ir[i];
			d = x->dest;
			a = x->src1;
			c = x->src2;
			if (d >= 0 && !live_slot[d]) {
				if (is_pure(x)) {
					x->op = INOP;
					x->dest = x->src1 = x->src2 = -1;
					continue;
				}
				if (x->op == ICALL)
					x->dest = d = -1;
			}
			n = loop_weight(x);
			if (d >= 0) {
				spill_weight[d] += n;
				for (k = 0; k < live_count; k++)
					if (!(x->op == IMOV && live_list[k] == a))
						add_conflict(d, live_list[k]);
				make_dead(d);
			}
			if (d >= 0)
				origin[d] = (x->op == IIMM || x->op == IADDRG ||
				             (x->op == IADDRL && !x->aux)) &&
				                    !origin[d]
				                ? i + 1
				                : -1;
			clobber = clobbered(x);
			keep = -1; /* an operand that may sit in r0 and survive */
			switch (x->op) {
			case IMOV:
				add_affinity(d, a);
				add_affinity(a, d);
				break;
			case IADD:
			case IAND:
			case IOR:
			case IXOR:
				if (!live_slot[c]) {
					add_affinity(d, c);
					add_affinity(c, d);
				}
			case ISUB:
			case ISHL:
			case ISHR:
			case ISAR:
			case IADDI:
			case ISHI:
				if (!live_slot[a]) {
					add_affinity(d, a);
					add_affinity(a, d);
				}
				if (x->op >= ISHL && x->op <= ISAR)
					add_conflict(d, c);
				forbidden[d] |= clobber;
				break;
			case ISET:
			case IBR:
				if (clobber) {
					keep = a;
					preferred[a] |= 1;
				}
				break;
			case ILOAD:
				if (clobber)
					preferred[d] |= 1;
				break;
			case ILOADX:
				keep = a;
				preferred[a] |= 1;
				if (c != a)
					forbidden[c] |= 1;
				break;
			case ISTOREX:
				keep = a;
				preferred[a] |= 1;
				if (c != a)
					forbidden[c] |= 1;
				if (x->imm != a)
					forbidden[x->imm] |= 1;
				break;
			case ILOADP:
				origin[a] = -1; /* it changes */
				for (k = 0; k < live_count; k++)
					add_conflict(a, live_list[k]);
				break;
			case ISTORE:
				if (clobber) {
					keep = c;
					preferred[c] |= 1;
					if (a >= 0 && a != c)
						forbidden[a] |= 1;
				}
				break;
			case IDIV:
				preferred[a] |= 1 << 4;
				preferred[c] |= 1 << 5;
				preferred[d] |= x->aux & 2 ? 4 : 1;
				break;
			case ICALL:
				if (d >= 0)
					preferred[d] |= 1;
				for (k = 0; k < x->aux && k < 4; k++)
					if (call_args[x->imm + k] >= 0)
						preferred[call_args[x->imm + k]] |= 16 << k;
				if (a >= 0)
					forbidden[a] |= 0xF5;
				break;
			case IPARAM:
				if (x->imm < 4)
					preferred[d] |= 1 << (4 + x->imm);
				break;
			case IRET:
				if (a >= 0)
					preferred[a] |= 1;
				break;
			}
			if (clobber)
				for (k = 0; k < live_count; k++)
					if (live_list[k] != keep)
						forbidden[live_list[k]] |= clobber;
			w = operand_count(x);
			for (k = 0; k < w; k++) {
				v = operand(x, k);
				if (v >= 0) {
					make_live(v);
					spill_weight[v] += n;
				}
			}
			if (spilled && uses_frame(x)) {
				if (d >= 0)
					forbidden[d] |= 3;
				for (k = 0; k < live_count; k++)
					forbidden[live_list[k]] |= 3;
			}
		}
	}
	while (live_count)
		make_dead(live_list[0]);
}

int has_conflict(int a, int b)
{
	return a > b ? bit_test(conflict_row(a), b) : bit_test(conflict_row(b), a);
}

/* The lowest frame slot whose other users are never live with v */
int find_slot(int v, int frame)
{
	int slot, u;

	for (slot = frame;; slot += 4) {
		for (u = 0; u < vreg_count; u++)
			if (spill_slot[u] == slot && has_conflict(u, v))
				break;
		if (u == vreg_count)
			return slot;
	}
}

int color_order[MAXV];
/* Busiest first, for equals the older one */
void order_values(void)
{
	int gap, i, j, v, w;

	for (gap = color_count > 40 ? 40 : 13; gap; gap /= 3)
		for (i = gap; i < color_count; i++) {
			v = color_order[i];
			w = spill_weight[v];
			for (j = i - gap; j >= 0; j -= gap) {
				if (spill_weight[color_order[j]] > w ||
				    (spill_weight[color_order[j]] == w && color_order[j] < v))
					break;
				color_order[j + gap] = color_order[j];
			}
			color_order[j + gap] = v;
		}
}

/* Busiest values first. Each looks at its row for conflicts with lower
   numbers and passes its own choice on to those. */
int again; /* more values went to the frame */
int assign_registers(int frame)
{
	/* the cheapest first: r8 and up have to be saved */
	static char order[16] = {2, 3, 1, 7, 6, 5, 4, 0, 14, 13, 12, 11, 10, 9, 8, 0};
	int top = frame; /* end of the slots */
	int i, k, v, u, w, n, r, usable, pick, shared, hint;
	unsigned bits;
	unsigned *row;

	color_count = 0;
	again = 0;
	for (v = 0; v < vreg_count; v++) {
		reg_of[v] = -1;
		spill_slot[v] = -1;
		if (origin[v] > 0)
			spill_weight[v] = (spill_weight[v] + 1) >> 1;
		if (spill_weight[v])
			color_order[color_count++] = v;
	}
	order_values();
	/* a value computed step by step should start where it has to end */
	for (v = vreg_count - 1; v >= 0; v--)
		for (k = AFFINE * v; k < AFFINE * v + AFFINE && affine[k] >= 0; k++)
			if (affine[k] < v)
				preferred[affine[k]] |= preferred[v] & ~forbidden[v];
	for (i = 0; i < color_count; i++) {
		v = color_order[i];
		row = conflict_row(v);
		usable = ~forbidden[v] & 0x7FFF;
		n = 0; /* neighbours without a register go to live_list */
		for (w = 0; w <= v >> 5; w++) {
			bits = row[w];
			for (u = w * 32; bits; u++) {
				if (!(bits & 255)) {
					bits >>= 8;
					u += 7;
					continue;
				}
				if (bits & 1) {
					if (reg_of[u] >= 0)
						usable &= ~(1 << reg_of[u]);
					else
						live_list[n++] = u;
				}
				bits >>= 1;
			}
		}
		if (!usable || in_frame[v]) {
			if (!in_frame[v])
				in_frame[v] = again = spilled = 1;
			if (origin[v] > 0) {
				spill_slot[v] = -1 - origin[v];
				continue;
			}
			spill_slot[v] = find_slot(v, frame);
			if (spill_slot[v] >= top)
				top = spill_slot[v] + 4;
			continue;
		}
		shared = 0; /* registers of values that want to share one with v */
		hint = 0;   /* where such values would like to go */
		for (k = AFFINE * v; k < AFFINE * v + AFFINE; k++) {
			u = affine[k];
			if (u < 0)
				break;
			if (reg_of[u] >= 0)
				shared |= 1 << reg_of[u];
			else
				hint |= preferred[u];
		}
		pick = usable & shared & preferred[v];
		if (!pick)
			pick = usable & shared;
		if (!pick)
			pick = usable & preferred[v];
		if (!pick)
			pick = usable & hint;
		if (!pick)
			pick = usable;
		for (k = 0; !(pick >> (r = order[k]) & 1); k++)
			;
		reg_of[v] = r;
		for (k = 0; k < n; k++)
			forbidden[live_list[k]] |= 1 << r;
	}
	return top;
}
