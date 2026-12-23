/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* long long: two words in memory, high word first. Everything here is done on the tree with 32-bit
   operations, so no later pass knows about it. Multiplying, dividing, shifting by a variable and
   the way to and from float are calls, see rt/int64.c. */

int is_long(struct Type *t)
{
	return t->kind == TLONG;
}

/* Values of these types live in memory and move by address */
int is_by_address(struct Type *t)
{
	return t->kind == TSTRUCT || t->kind == TLONG;
}

struct Node *long_number(int high, int low, struct Type *type)
{
	struct Node *n = new_number(low);

	n->third = new_number(high);
	n->type = type;
	return n;
}

struct Node *new_comma(struct Node *a, struct Node *b)
{
	if (!a)
		return b;
	a = new_node(NCOMMA, a, b);
	a->type = b->type;
	return a;
}

struct Node *new_assign(struct Node *a, struct Node *b)
{
	if (a->op == NBITS)
		return assign_bits(a, b);
	b = new_node(NASSIGN, a, b);
	b->type = a->type;
	return b;
}

/* k 0: the high word, 1: the low one */
struct Node *long_word(struct Node *n, int k)
{
	struct Node *w;

	if (n->op == NNUM) {
		w = new_number(k ? n->value : n->third->value);
		w->type = type_uint;
		return w;
	}
	w = new_node(NMEMBER, n, 0);
	w->value = 4 * k;
	w->type = k || n->type->uns ? type_uint : type_int;
	if (n->type->vol)
		w->type = volatile_type(w->type);
	return place_member(w, n->type->align, w->value);
}

/* n in a form that may be looked at twice; what has to happen first joins *before */
struct Node *long_operand(struct Node **before, struct Node *n)
{
	struct Node *p = n;
	struct Node *t;

	if (n->op == NNUM)
		return n;
	while (p->op == NMEMBER)
		p = p->lhs;
	if (p->op == NVAR || (p->op == NDEREF && p->lhs->op == NVAR))
		return n;
	t = new_temp(n->type);
	*before = new_comma(*before, new_copy(t, n, n->type));
	return t;
}

/* n, which must have an address */
struct Node *long_in_memory(struct Node *n)
{
	struct Node *t;

	if (n->op != NNUM && n->type->align >= 4)
		return n;
	t = new_temp(n->type);
	return new_comma(new_comma(new_assign(long_word(t, 0), long_word(n, 0)),
	                           new_assign(long_word(t, 1), long_word(n, 1))), t);
}

struct Node *new_address(struct Node *n)
{
	struct Node *a = new_node(NADDR, n, 0);

	a->type = pointer_to(n->type);
	return a;
}

/* name(&t, &a, &b) or name(&t, &a, count) */
struct Node *long_call(char *name, struct Node *t, struct Node *a, struct Node *b)
{
	struct Node *n = runtime_call(name, t ? new_address(t) : new_address(a),
	                              t ? new_address(a) : 0, type_int);

	if (b) {
		n->lhs->next->next = new_node(NCAST, is_long(b->type) ? new_address(b) : b, 0);
		n->lhs->next->next->type = n->lhs->next->next->lhs->type;
		n->value = 3;
	}
	return n;
}

/* to and from the other arithmetic types */
struct Node *convert_long(struct Node *n, struct Type *to)
{
	struct Node *before = 0;
	struct Node *t;

	if (is_long(to) && is_long(n->type)) {
		if (n->type->uns == to->uns)
			return n;
		if (n->op == NNUM)
			return long_number(n->third->value, n->value, to);
		n = long_operand(&before, n);
		t = new_node(n->op, n->lhs, n->rhs);
		t->sym = n->sym;
		t->value = n->value;
		t->third = n->third;
		t->type = to;
		return new_comma(before, t);
	}
	if (is_long(to)) {
		if (is_float(n->type)) {
			t = new_temp(to);
			n = runtime_call(to->uns ? "__ftoull" : "__ftoll", new_address(t), n, type_int);
			return new_comma(n, t);
		}
		if (n->op == NNUM)
			return long_number(is_unsigned_type(n->type) || n->value >= 0 ? 0 : -1, n->value, to);
		t = new_temp(to);
		before = new_assign(long_word(t, 1), n);
		if (is_unsigned_type(n->type))
			n = new_number(0);
		else {
			n = long_word(t, 1);
			n->type = type_int;
			n = new_binary(NSHR, n, new_number(31));
		}
		return new_comma(new_comma(before, new_assign(long_word(t, 0), n)), t);
	}
	if (is_float(to))
		return runtime_call(n->type->uns ? "__ulltof" : "__lltof", new_address(long_in_memory(n)), 0, type_float);
	n = long_operand(&before, n);
	t = long_word(n, 1);
	if (t->op == NNUM)
		t = new_number(t->value);
	if (to->kind == TINT && !to->uns)
		t->type = type_int;
	if (to->size < 4) {
		t = new_node(NCAST, t, 0);
		t->type = to;
	}
	return new_comma(before, t);
}

/* as a condition */
struct Node *long_truth(struct Node *n)
{
	struct Node *before = 0;

	n = long_operand(&before, n);
	return new_comma(before, new_binary(NOR, long_word(n, 0), long_word(n, 1)));
}

struct Node *long_compare(int op, struct Node *a, struct Node *b, int uns)
{
	struct Node *before = 0;
	struct Node *n, *high;

	a = long_operand(&before, a);
	b = long_operand(&before, b);
	if (op == NEQ || op == NNE)
		return new_comma(before, new_binary(op,
		    new_binary(NOR, new_binary(NXOR, long_word(a, 0), long_word(b, 0)),
		               new_binary(NXOR, long_word(a, 1), long_word(b, 1))), new_number(0)));
	n = long_word(a, 0);
	high = long_word(b, 0);
	n->type = high->type = uns ? type_uint : type_int;
	n = new_node(NLOR, new_binary(NLT, n, high),
	             new_node(NLAND, new_binary(NEQ, long_word(a, 0), long_word(b, 0)),
	                      new_binary(op, long_word(a, 1), long_word(b, 1))));
	return new_comma(before, n);
}

int fold_long(int op, struct Node *a, struct Node *b, int *high, int *low)
{
	unsigned x = a->value;
	unsigned y = b->value;
	int h = a->third->value;
	int k = b->third->value;

	if (op == NADD) {
		*low = x + y;
		*high = h + k + (x + y < x);
	} else if (op == NSUB) {
		*low = x - y;
		*high = h - k - (x < y);
	} else if (op == NAND || op == NOR || op == NXOR) {
		*low = fold_constant(op, x, y, 1);
		*high = fold_constant(op, h, k, 1);
	} else if (op == NMUL) {
		unsigned p = (x & 65535) * (y & 65535);
		unsigned q = (x >> 16) * (y & 65535) + (p >> 16);
		unsigned r = (x & 65535) * (y >> 16) + (q & 65535);
		*low = r << 16 | (p & 65535);
		*high = (x >> 16) * (y >> 16) + (q >> 16) + (r >> 16) + h * y + x * k;
	} else
		return 0;
	return 1;
}

struct Node *long_shift(int op, struct Node *a, struct Node *b)
{
	struct Node *before = 0;
	struct Node *t, *h, *l;
	int n;

	if (b->op == NNUM && !b->value)
		return a;
	if (b->op != NNUM || b->value < 0 || b->value > 63) {
		t = new_temp(a->type);
		return new_comma(long_call(op == NSHL ? "__llshl" : a->type->uns ? "__llshru" : "__llshr",
		                           t, long_in_memory(a), b), t);
	}
	n = b->value;
	a = long_operand(&before, a);
	h = long_word(a, 0);
	if (h->op == NNUM && !a->type->uns)
		h->type = type_int;
	l = long_word(a, 1);
	if (op == NSHL) {
		h = n >= 32 ? new_binary(NSHL, l, new_number(n - 32))
		            : new_binary(NOR, new_binary(NSHL, h, new_number(n)),
		                         new_binary(NSHR, l, new_number(32 - n)));
		l = n >= 32 ? new_number(0) : new_binary(NSHL, l, new_number(n));
	} else {
		l = n >= 32 ? new_binary(NSHR, h, new_number(n - 32))
		            : new_binary(NOR, new_binary(NSHR, l, new_number(n)),
		                         new_binary(NSHL, h, new_number(32 - n)));
		h = n >= 32 ? a->type->uns ? new_number(0) : new_binary(NSHR, h, new_number(31))
		            : new_binary(NSHR, h, new_number(n));
	}
	if (h->op == NNUM && l->op == NNUM)
		return long_number(h->value, l->value, a->type);
	t = new_temp(a->type);
	before = new_comma(before, new_assign(long_word(t, 0), h));
	return new_comma(new_comma(before, new_assign(long_word(t, 1), l)), t);
}

struct Node *long_binary(int op, struct Node *a, struct Node *b)
{
	struct Node *before = 0;
	struct Node *t, *carry;
	struct Type *type;
	int high, low, uns;
	char *name;

	if (op == NSHL || op == NSHR) {
		if (is_long(b->type))
			b = convert_long(b, type_int);
		return is_long(a->type) ? long_shift(op, a, b) : new_binary(op, a, b);
	}
	uns = (is_long(a->type) && a->type->uns) || (is_long(b->type) && b->type->uns);
	type = uns ? type_ulong : type_long;
	a = convert_long(a, type);
	b = convert_long(b, type);
	if (op >= NEQ && op <= NLE)
		return long_compare(op, a, b, uns);
	if (a->op == NNUM && b->op == NNUM && fold_long(op, a, b, &high, &low))
		return long_number(high, low, type);
	t = new_temp(type);
	name = 0;
	if (op == NMUL)
		name = "__llmul";
	else if (op == NDIV)
		name = uns ? "__lldivu" : "__lldiv";
	else if (op == NMOD)
		name = uns ? "__llmodu" : "__llmod";
	if (name)
		return new_comma(long_call(name, t, long_in_memory(a), long_in_memory(b)), t);
	a = long_operand(&before, a);
	b = long_operand(&before, b);
	if (op == NADD || op == NSUB) {
		before = new_comma(before, new_assign(long_word(t, 1), new_binary(op, long_word(a, 1), long_word(b, 1))));
		carry = op == NADD ? new_binary(NLT, long_word(t, 1), long_word(b, 1))
		                   : new_binary(NLT, long_word(a, 1), long_word(b, 1));
		carry = new_binary(op, new_binary(op, long_word(a, 0), long_word(b, 0)), carry);
		before = new_comma(before, new_assign(long_word(t, 0), carry));
	} else
		for (low = 0; low < 2; low++)
			before = new_comma(before, new_assign(long_word(t, low), new_binary(op, long_word(a, low), long_word(b, low))));
	return new_comma(before, t);
}

/* a op= b where one side is long */
struct Node *long_compound(int op, struct Node *a, struct Node *b)
{
	struct Node *before = fix_target(a);

	b = new_binary(op, a, b);
	if (is_long(a->type))
		b = new_copy(a, long_in_memory(convert_value(b, a->type)), a->type);
	else
		b = new_assign(a, convert_value(b, a->type));
	return new_comma(before, b);
}

struct Node *long_step(struct Node *n, int op, int postfix)
{
	struct Node *old = new_temp(n->type);
	struct Node *p;

	if (!postfix)
		return long_compound(op, n, new_number(1));
	p = new_temp(pointer_to(n->type));
	n = new_comma(new_assign(p, new_address(n)), new_copy(old, new_deref(p), n->type));
	return new_comma(new_comma(n, long_compound(op, new_deref(p), new_number(1))), old);
}
