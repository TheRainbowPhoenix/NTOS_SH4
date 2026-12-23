/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* Typed expression trees and constant folding */

struct Node *parse_expression(void);
struct Node *parse_assignment(void);
struct Node *parse_ternary(void);
struct Node *parse_unary(void);
int starts_type(void);
struct Node *new_bits(struct Node *n, int width, int shift);
struct Node *place_member(struct Node *n, int align, int place);
struct Node *packed_part(struct Node *n, int at, int unit);
struct Node *new_temp(struct Type *type);
struct Node *new_assign(struct Node *a, struct Node *b);
struct Node *convert_value(struct Node *n, struct Type *to);
struct Type *parse_base_type(void);
struct Type *parse_type_name(char *name);
int is_long(struct Type *t);
int is_by_address(struct Type *t);
struct Node *new_address(struct Node *n);
struct Node *long_number(int high, int low, struct Type *type);
struct Node *new_comma(struct Node *a, struct Node *b);
struct Node *long_word(struct Node *n, int k);
struct Node *long_operand(struct Node **before, struct Node *n);
struct Node *long_in_memory(struct Node *n);
struct Node *convert_long(struct Node *n, struct Type *to);
struct Node *long_truth(struct Node *n);
struct Node *long_binary(int op, struct Node *a, struct Node *b);
struct Node *long_compound(int op, struct Node *a, struct Node *b);
struct Node *long_step(struct Node *n, int op, int postfix);
struct Node *parse_compound_literal(struct Type *type);
struct Node *parse_statement_expression(void);
struct Node *union_cast(struct Type *type, struct Node *value);
struct Type *parse_declarator(struct Type *type, char *name);

struct Node *new_node(int op, struct Node *lhs, struct Node *rhs)
{
	struct Node *n;

	if (node_count >= NODE_MAX)
		compile_error("function or initializer too big (nodes)");
	n = &nodes[node_count++];
	n->op = op;
	n->lhs = lhs;
	n->rhs = rhs;
	n->third = 0;
	n->body = 0;
	n->next = 0;
	n->sym = 0;
	n->value = 0;
	n->type = type_int;
	return n;
}

struct Node *new_number(int value)
{
	struct Node *n = new_node(NNUM, 0, 0);

	n->value = value;
	return n;
}

struct Node *new_variable(struct Sym *s)
{
	struct Node *n = new_node(NVAR, 0, 0);

	n->sym = s;
	n->type = s->type;
	s->uses += 1;
	return n;
}

struct Node *new_copy(struct Node *dst, struct Node *src, struct Type *type)
{
	struct Node *n = new_node(NCOPY, dst, src);

	n->type = type;
	n->value = type->size;
	n->third = new_number(type->align);
	return n;
}

int fold_constant(int op, int a, int b, int uns)
{
	unsigned x = a;
	unsigned y = b;

	if (op == NADD)
		return a + b;
	if (op == NSUB)
		return a - b;
	if (op == NMUL)
		return a * b;
	if (op == NDIV) {
		if (uns)
			return x / y;
		return a / b;
	}
	if (op == NMOD) {
		if (uns)
			return x % y;
		return a % b;
	}
	if (op == NAND)
		return a & b;
	if (op == NOR)
		return a | b;
	if (op == NXOR)
		return a ^ b;
	if (op == NSHL)
		return a << b;
	if (op == NSHR) {
		if (uns)
			return x >> b;
		return a >> b;
	}
	if (op == NEQ)
		return a == b;
	if (op == NNE)
		return a != b;
	if (op == NLT) {
		if (uns)
			return x < y;
		return a < b;
	}
	if (uns)
		return x <= y;
	return a <= b;
}

/* Soft float calls */
int is_float(struct Type *t)
{
	return t->kind == TFLOAT;
}

struct Node *float_number(int bits)
{
	struct Node *n = new_number(bits);

	n->type = type_float;
	return n;
}

/* Declare helper on first use */
struct Node *runtime_call(char *name, struct Node *a, struct Node *b,
                          struct Type *result)
{
	struct Sym *s = find_global(name);
	struct Node *call, *x;

	if (!s)
		s = add_global(name, SFUNC, type_int);
	call = new_node(NCALL, 0, 0);
	call->sym = s;
	call->type = result;
	x = new_node(NCAST, a, 0);
	x->type = a->type;
	call->lhs = x;
	call->value = 1;
	if (b) {
		x->next = new_node(NCAST, b, 0);
		x->next->type = b->type;
		call->value = 2;
	}
	return call;
}

/* Does a value need more than another width to become the other type? */
int differs(struct Type *a, struct Type *b)
{
	return is_float(a) != is_float(b) || a->kind == TLONG || b->kind == TLONG;
}

/* Conversions that take code */
struct Node *convert_value(struct Node *n, struct Type *to)
{
	struct Node *r;
	int from_unsigned;

	if (n->type->kind == TLONG || to->kind == TLONG)
		return to->kind == TVOID ? n : convert_long(n, to);
	if (is_float(n->type) == is_float(to))
		return n;
	if (is_float(to)) {
		from_unsigned = is_unsigned_type(n->type) && n->type->size == 4;
		if (n->op == NNUM)
			return float_number(from_unsigned ? __utof(n->value) : __itof(n->value));
		return runtime_call(from_unsigned ? "__utof" : "__itof", n, 0, type_float);
	}
	if (to->kind == TPTR || to->kind == TARR || to->kind == TSTRUCT ||
	    to->kind == TVOID)
		return n;
	if (n->op == NNUM) {
		r = new_number(to->uns && to->size == 4 ? __ftou(n->value)
		                                        : __ftoi(n->value));
		r->type = to->size < 4 ? type_int : to;
	} else
		r = runtime_call(to->uns && to->size == 4 ? "__ftou" : "__ftoi", n, 0,
		                 to->uns && to->size == 4 ? type_uint : type_int);
	if (to->size < 4) {
		r = new_node(NCAST, r, 0);
		r->type = to;
	}
	return r;
}

/* Float condition, compare with zero */
struct Node *truth(struct Node *n)
{
	if (n->type->kind == TLONG)
		return long_truth(n);
	if (!is_float(n->type))
		return n;
	return runtime_call("__fne", n, float_number(0), type_int);
}

struct Node *float_binary(int op, struct Node *a, struct Node *b)
{
	char *name;
	unsigned x, y;
	struct Node *r;

	a = convert_value(a, type_float);
	b = convert_value(b, type_float);
	if (op == NADD)
		name = "__fadd";
	else if (op == NSUB)
		name = "__fsub";
	else if (op == NMUL)
		name = "__fmul";
	else if (op == NDIV)
		name = "__fdiv";
	else if (op == NEQ)
		name = "__feq";
	else if (op == NNE)
		name = "__fne";
	else if (op == NLT)
		name = "__flt";
	else if (op == NLE)
		name = "__fle";
	else {
		compile_error("operator not allowed on floating point");
		name = 0;
	}
	if (a->op == NNUM && b->op == NNUM) {
		x = a->value;
		y = b->value;
		if (op == NADD)
			return float_number(__fadd(x, y));
		if (op == NSUB)
			return float_number(__fsub(x, y));
		if (op == NMUL)
			return float_number(__fmul(x, y));
		if (op == NDIV) /* by zero: infinity or NaN, as IEEE has it */
			return float_number(__fdiv(x, y));
		if (op == NEQ)
			return new_number(__feq(x, y));
		if (op == NNE)
			return new_number(__fne(x, y));
		if (op == NLT)
			return new_number(__flt(x, y));
		if (op == NLE)
			return new_number(__fle(x, y));
	}
	r = runtime_call(name, a, b, op >= NEQ ? type_int : type_float);
	return r;
}

struct Node *new_binary(int op, struct Node *a, struct Node *b)
{
	struct Node *n;
	int uns;

	if (is_float(a->type) || is_float(b->type))
		return float_binary(op, a, b);
	if (a->type->kind == TLONG || b->type->kind == TLONG)
		return long_binary(op, a, b);
	uns = is_unsigned_type(a->type) || is_unsigned_type(b->type);
	if (op == NSHL || op == NSHR)
		uns = is_unsigned_type(a->type);
	if (a->op == NNUM && b->op == NNUM &&
	    !((op == NDIV || op == NMOD) && !b->value)) {
		n = new_number(fold_constant(op, a->value, b->value, uns));
		if (uns && op < NEQ)
			n->type = type_uint;
		return n;
	}
	n = new_node(op, a, b);
	n->value = uns;
	if (uns && op < NEQ)
		n->type = type_uint;
	return n;
}

struct Node *scale_index(struct Node *n, int size)
{
	if (size == 1)
		return n;
	return new_binary(NMUL, n, new_number(size));
}

/* + and - with pointer arithmetic */
struct Sym *va_last; /* in a function with "..." : the parameter before it, */
struct Sym *va_next; /* and the variable with the address of the first one behind */
struct Node *new_add_sub(int op, struct Node *a, struct Node *b)
{
	struct Node *n;

	if (va_next && op == NADD && b->op == NNUM) {
		/* (char *)&last + sizeof(last), the va_start() of other compilers */
		for (n = a; n->op == NCAST; n = n->lhs)
			;
		if (n->op == NADDR && n->lhs->op == NVAR && n->lhs->sym == va_last &&
		    b->value * (is_pointer(a->type) ? a->type->base->size : 1) == (va_last->type->size + 3 & -4)) {
			n = new_node(NCAST, new_variable(va_next), 0);
			n->type = a->type;
			return n;
		}
	}

	if (is_pointer(a->type) && b->type->kind == TLONG)
		b = convert_long(b, type_int);
	if (is_pointer(b->type) && a->type->kind == TLONG)
		a = convert_long(a, type_int);
	if (op == NADD && !is_pointer(a->type) && is_pointer(b->type)) {
		n = a;
		a = b;
		b = n;
	}
	if (!is_pointer(a->type))
		return new_binary(op, a, b);
	if (is_pointer(b->type)) {
		n = new_binary(NSUB, a, b);
		n->type = type_int;
		if (a->type->base->size > 1) {
			n = new_binary(NDIV, n, new_number(a->type->base->size));
			if (n->op == NDIV)
				n->value = 2; /* the remainder is known to be 0 */
		}
		return n;
	}
	if ((b->op == NADD || b->op == NSUB) && b->rhs->op == NNUM &&
	    !is_pointer(b->type) && b->type->size == 4) {
		/* p + (i + 1) is (p + i) + 1: neighbours share p + i */
		n = new_add_sub(op, a, b->lhs);
		return new_add_sub(op == b->op ? NADD : NSUB, n, b->rhs);
	}
	n = new_node(op, a, scale_index(b, a->type->base->size));
	if (op == NSUB && n->rhs->op == NNUM) { /* one form for all displacements */
		n->op = NADD;
		n->rhs = new_number(-n->rhs->value);
	}
	n->type = pointer_to(a->type->base);
	return n;
}

struct Node *new_deref(struct Node *a)
{
	struct Node *n;

	if (!is_pointer(a->type))
		compile_error("dereference of a non-pointer");
	if (a->type->base->kind == TFUNC)
		return a;
	n = new_node(NDEREF, a, 0);
	n->type = a->type->base;
	if (n->type->align < n->type->size && !is_aggregate(n->type)) { /* from a packed array */
		a = new_node(NMEMBER, n, 0);
		a->type = n->type;
		return place_member(a, n->type->align, 0);
	}
	return n;
}

struct Node *new_member(struct Node *a, char *name)
{
	struct Sym *m;
	struct Node *n;

	if (a->type->kind != TSTRUCT)
		compile_error("member access on a non-struct");
	m = find_in_list(a->type->members, name);
	if (!m) {
		error_detail(name);
		compile_error(": no such member");
	}
	n = new_node(NMEMBER, a, 0);
	n->value = m->offset;
	n->type = a->type->vol ? volatile_type(m->type) : m->type;
	if (m->index)
		return new_bits(n, m->index & 63, m->index >> 6);
	return place_member(n, a->type->align, m->offset);
}

/* bit field in the word n: reading is ready made, see assign_bits() */
struct Node *new_bits(struct Node *n, int width, int shift)
{
	struct Node *b = new_node(NBITS, n, 0);
	int type_uns = n->type->uns;

	b->value = shift;
	b->third = new_number(width);
	b->type = type_uns && width == 32 ? type_uint : type_int;
	if (type_uns) {
		if (width < 32)
			n = new_binary(NAND, new_binary(NSHR, n, new_number(shift)),
			               new_number((1 << width) - 1));
	} else
		n = new_binary(NSHR,
		               new_binary(NSHL, n, new_number(32 - width - shift)),
		               new_number(32 - width));
	b->rhs = n;
	return b;
}

int has_side_effects(struct Node *n)
{
	for (; n; n = n->lhs)
		if (n->op == NCALL || n->op == NASSIGN || n->op == NOPASSIGN ||
		    n->op == NPOSTINC || n->op == NCOPY || n->op == NCOND || n->op == NCOMMA || n->op == NSTMTS ||
		    (n->op != NCAST && n->op != NMEMBER && n->op != NDEREF && n->rhs &&
		     has_side_effects(n->rhs)))
			return 1;
	return 0;
}

/* The target n will be used twice: if finding it does anything, do that first */
struct Node *fix_target(struct Node *n)
{
	struct Node *t;

	while (n->op == NMEMBER)
		n = n->lhs;
	if (n->op != NDEREF || !has_side_effects(n->lhs))
		return 0;
	t = new_temp(n->lhs->type->kind == TPTR ? n->lhs->type : pointer_to(n->type));
	t = new_assign(t, n->lhs);
	n->lhs = t->lhs;
	return t;
}

/* The member n lies "place" bytes away from an address that is a multiple of
   "align". A word that isn't where the SH4 can load it is put together from
   smaller ones: third->value is 0 then, value their size. */
struct Node *place_member(struct Node *n, int align, int place)
{
	struct Node *b, *part;
	int size = n->type->size;
	int unit, i;

	unit = place & -place;
	if (!unit || unit > align)
		unit = align;
	if (is_aggregate(n->type)) {
		if (n->type->align > unit)
			n->type = realigned_type(n->type, unit);
		return n;
	}
	if (size <= unit)
		return n;
	b = new_node(NBITS, n, 0);
	b->value = unit;
	b->third = new_number(0);
	b->type = n->type;
	for (i = 0; i < size; i += unit) {
		part = packed_part(n, i, unit);
		b->rhs = i ? new_binary(NOR, new_binary(NSHL, b->rhs, new_number(8 * unit)), part) : part;
	}
	if (size == 2)
		b->rhs = new_node(NCAST, b->rhs, 0);
	b->rhs->type = n->type;
	return b;
}

struct Node *packed_part(struct Node *n, int at, int unit)
{
	struct Node *part = new_node(NMEMBER, n->lhs, 0);

	part->value = n->value + at;
	part->type = unit == 2 ? type_wide : type_byte;
	if (n->type->vol)
		part->type = volatile_type(part->type);
	return part;
}

/* the bits of a float or pointer as a number */
struct Node *as_word(struct Node *n)
{
	struct Node *w;

	if (n->type->kind == TINT)
		return n;
	if (n->op == NNUM)
		return new_number(n->value);
	w = new_node(NCAST, n, 0);
	if (n->op == NVAR && n->type->size == 4) {
		w->op = NVAR;
		w->lhs = 0;
		w->sym = n->sym;
	}
	w->type = type_uint;
	return w;
}

/* word = (word & ~mask) | (value << shift & mask), or a packed word in parts */
struct Node *assign_bits(struct Node *b, struct Node *value)
{
	struct Node *word = b->lhs;
	struct Node *before = fix_target(word);
	struct Node *n, *t;
	int width = b->third->value;
	int size = word->type->size;
	int i, mask;

	if (!width) {
		value = convert_value(value, b->type);
		value = as_word(value);
		if (value->op != NNUM && value->op != NVAR) {
			t = new_temp(type_uint);
			before = new_comma(before, new_assign(t, value));
			value = t;
		}
		for (i = 0; i < size; i += b->value)
			before = new_comma(before, new_assign(packed_part(word, i, b->value),
			    new_binary(NSHR, value, new_number(8 * (size - b->value - i)))));
		t = new_node(value->op, value->lhs, value->rhs);
		t->sym = value->sym;
		t->value = value->value;
		t->type = b->type;
		return new_comma(before, t);
	}
	mask = (width == 32 ? -1 : (1 << width) - 1) << b->value;
	n = new_binary(NAND, new_binary(NSHL, convert_value(value, type_int),
	                                new_number(b->value)),
	               new_number(mask));
	n = new_binary(NOR, new_binary(NAND, word, new_number(~mask)), n);
	n = new_node(NASSIGN, word, n);
	n->type = word->type;
	n = new_comma(before, n);
	return word->type->vol ? n : new_comma(n, b->rhs);
}

/* parameter k of a signature string, 0 past its end */
int signature_at(char *sig, int k)
{
	int i;

	for (i = 0; i < k && sig[i]; i++)
		;
	return sig[i];
}

/* a frame slot for a struct that a call passes or returns by value */
struct Node *new_temp(struct Type *type)
{
	struct Sym *s;

	if (!current_function)
		compile_error("struct value outside a function");
	s = new_symbol("__t", SLOCAL, type);
	s->next_local = current_function->locals;
	current_function->locals = s;
	return new_variable(s);
}

/* how a function returns its value: 0 in r0, 1 as a word in r0, 2 in r0 and r1,
   3 at an address that the caller passes */
int result_way(struct Type *t, int abi)
{
	if (!is_by_address(t))
		return 0;
	if (abi == ABI_GCC && (t->size == 4 || t->size == 8 || t->size < 3) && t->align >= (t->size > 4 ? 4 : t->size))
		return t->size == 8 ? 2 : 1;
	return abi == ABI_MS && t->size <= 4 ? 1 : 3;
}

/* word k of an object that begins at a multiple of four */
struct Node *object_word(struct Node *n, int k)
{
	n = new_node(NMEMBER, n, 0);
	n->value = 4 * k;
	n->type = type_uint;
	return place_member(n, 4, 4 * k);
}

/* objects smaller than a word sit at its low end in a register, at its high end in memory. SHC
   passes all of them in memory */
struct Node *shift_small(int op, struct Node *n, struct Type *type, int abi)
{
	return type->size < 4 && abi != ABI_SHC ? new_binary(op, n, new_number(32 - 8 * type->size)) : n;
}

/* n in a form whose words can be read */
struct Node *in_words(struct Node **before, struct Node *n)
{
	struct Node *t;

	if (n->type->align >= 4 && !(n->type->size & 3))
		return long_operand(before, n);
	t = new_temp(n->type);
	*before = new_comma(*before, new_copy(t, n, n->type));
	return t;
}

struct Node *last_argument;
void add_argument(struct Node *call, struct Node *value, int place)
{
	struct Node *arg = new_node(NCAST, value, 0);

	arg->type = value->type;
	arg->value = place;
	if (call->lhs)
		last_argument->next = arg;
	else
		call->lhs = arg;
	last_argument = arg;
	call->value++;
}

/* Past '(', args linked by next */
struct Node *parse_call(struct Sym *function, struct Node *pointer,
                        struct Type *result)
{
	struct Node *call = new_node(NCALL, 0, pointer);
	struct Node *last;
	struct Node *temp = 0;
	struct Node *value;
	char *sig = function ? function->sig : 0;
	int code, k, abi, way, dots = 1000, count = 0;

	abi = function ? function->abi : pointer->type->base->abi;
	way = result_way(result, abi);
	call->sym = function;
	call->type = result;
	if (way) {
		temp = new_temp(result);
		call->type = way == 1 ? type_uint : type_void;
	}
	if (way == 3)
		add_argument(call, new_address(temp), 2);
	last = last_argument;
	for (k = 0; sig && sig[k]; k++)
		if (sig[k] == '.')
			dots = k;
	if (!function && pointer->type->base->uns)
		dots = pointer->type->base->uns;
	for (int pg = -1; !accept(")"); need_progress(&pg)) {
		value = parse_assignment();
		last_argument = last;
		code = sig ? signature_at(sig, call->value) : 0;
		if (code == 'h' && value->type->kind != TLONG)
			value = convert_long(value, type_long);
		else if ((code == 'i' || code == 'f') && value->type->kind == TLONG)
			value = convert_long(value, code == 'f' ? type_float : type_int);
		if (is_by_address(value->type)) { /* its words */
			struct Node *before = 0;
			value = in_words(&before, value);
			for (k = 0; 4 * k < value->type->size; k++) {
				struct Node *word = value->type->kind == TLONG ? long_word(value, k)
				                    : shift_small(NSHR, object_word(value, k), value->type, abi);
				add_argument(call, new_comma(before, word), 1);
				before = 0;
			}
		} else {
			if (code == 'f')
				value = convert_value(value, type_float);
			else if (code && code != '.' && is_float(value->type))
				value = convert_value(value, type_int);
			add_argument(call, value, (function ? call->value : count) >= dots - 1); /* SHC: "..." and the one before it */
		}
		count++;
		last = last_argument;
		accept(",");
	}
	call->type = way == 1 ? type_uint : way ? type_void : result;
	call->third = way == 2 ? new_address(temp) : 0;
	if (way == 1)
		call = new_assign(object_word(temp, 0), shift_small(NSHL, call, result, abi));
	return way ? new_comma(call, temp) : call;
}

/* (type *)p as the target of an assignment: p, seen as the other type */
struct Node *cast_lvalue(struct Node *n)
{
	struct Node *a = n->lhs;
	struct Node *m;

	if (n->op != NCAST || a->type->size != n->type->size ||
	    (a->op != NVAR && a->op != NDEREF && a->op != NMEMBER &&
	     (a->op != NBITS || a->third->value)))
		return n;
	m = new_node(a->op, a->lhs, a->rhs);
	m->sym = a->sym;
	m->value = a->value;
	m->type = n->type;
	if (a->op == NBITS) {
		m->third = a->third;
		m->rhs = n;
	}
	return m;
}

struct Node *parse_postfix(struct Node *n)
{
	struct Node *m;

	for (;;) {
		if (token_kind != KPUNCT)
			return n;
		if (accept("[")) {
			m = parse_expression();
			expect("]");
			n = new_deref(new_add_sub(NADD, n, m));
		} else if (accept(".")) {
			n = new_member(n, token_text);
			next_token();
		} else if (accept("->")) {
			n = new_member(new_deref(n), token_text);
			next_token();
		} else if (accept("(")) {
			if (!is_pointer(n->type) || n->type->base->kind != TFUNC)
				compile_error("called object is not a function");
			n = parse_call(0, n, n->type->base->base);
		} else if ((token_is("++") || token_is("--")) && n->type->kind == TLONG) {
			n = long_step(n, token_is("++") ? NADD : NSUB, 1);
			next_token();
		} else if ((token_is("++") || token_is("--")) && is_float(n->type)) {
			/* Undo increment for postfix */
			m = new_node(NASSIGN, n,
			             float_binary(token_is("++") ? NADD : NSUB, n,
			                          float_number(0x3F800000)));
			m->type = n->type;
			n = float_binary(token_is("++") ? NSUB : NADD, m,
			                 float_number(0x3F800000));
			next_token();
		} else if (token_is("++") || token_is("--")) {
			n = cast_lvalue(n);
			m = new_node(NPOSTINC, n, 0);
			m->value = token_is("++") ? 1 : -1;
			if (is_pointer(n->type))
				m->value *= n->type->base->size;
			if (n->op == NBITS) {
				struct Node *before = fix_target(n->lhs);
				struct Node *old = new_temp(n->type);
				before = new_comma(before, new_assign(old, n));
				before = new_comma(before, assign_bits(n, new_binary(NADD, old, new_number(m->value))));
				n = new_comma(before, old);
				next_token();
				continue;
			}
			m->type = n->type;
			n = m;
			next_token();
		} else
			return n;
	}
}

struct Node *parse_primary(void)
{
	struct Node *n;
	struct Sym *s;
	int i;
	char name[256];

	if (accept("(")) {
		n = parse_expression();
		expect(")");
		return n;
	}
	if (token_kind == KNUM) {
		n = new_number(token_value);
		if (token_unsigned)
			n->type = type_uint;
		if (token_float)
			n->type = type_float;
		if (token_long)
			n = long_number(token_high, token_value, token_unsigned ? type_ulong : type_long);
		next_token();
		return n;
	}
	if (token_kind == KSTR) {
		n = new_node(NSTR, 0, 0);
		n->type = token_wide ? type_wide : type_char;
		n->value = add_string_literal(&i);
		n->type = array_of(n->type, i);
		return n;
	}
	if (token_kind != KID)
		compile_error("expression expected");
	for (i = 0; i <= token_length; i++)
		name[i] = token_text[i];
	next_token();
	s = find_symbol(name);
	if (!s && token_is("("))
		s = add_global(name, SFUNC, type_int);
	if (!s) {
		error_detail(name);
		compile_error(": undeclared identifier");
	}
	if (s->kind == SENUM)
		return new_number(s->value);
	if (s->kind == SFUNC) {
		if (accept("("))
			return parse_call(s, 0, s->type);
		n = new_node(NFUNCADDR, 0, 0);
		n->sym = s;
		n->type = pointer_to(function_type(s->type));
		n->type->base->abi = s->abi;
		return n;
	}
	return new_variable(s);
}

struct Node *parse_unary(void)
{
	struct Node *n, *a;
	struct Type *t;
	char name[256];
	int op;

	if (token_kind != KPUNCT && !token_key)
		return parse_postfix(parse_primary());
	if (accept("-")) {
		a = parse_unary();
		if (is_float(a->type)) {
			if (a->op == NNUM)
				return float_number(__fneg(a->value));
			n = new_node(NXOR, a, new_number(0x80000000));
			n->type = type_float;
			return n;
		}
		if (a->type->kind == TLONG)
			return long_binary(NSUB, new_number(0), a);
		n = new_node(NNEG, a, 0);
		if (a->op == NNUM)
			n = new_number(-a->value);
		if (is_unsigned_type(a->type))
			n->type = type_uint;
		return n;
	}
	if (accept("+"))
		return parse_unary();
	if (accept("!")) {
		a = parse_unary();
		if (a->type->kind == TLONG)
			a = long_truth(a);
		if (a->op == NNUM)
			return new_number(a->value == 0);
		return new_node(NNOT, truth(a), 0);
	}
	if (accept("~")) {
		a = parse_unary();
		if (a->type->kind == TLONG)
			return long_binary(NXOR, a, long_number(-1, -1, a->type));
		n = new_node(NBNOT, a, 0);
		if (a->op == NNUM)
			n = new_number(~a->value);
		if (is_unsigned_type(a->type))
			n->type = type_uint;
		return n;
	}
	if (accept("*"))
		return new_deref(parse_unary());
	if (accept("&")) {
		a = parse_unary();
		if (a->op == NFUNCADDR)
			return a;
		if (a->op == NVAR)
			a->sym->address_taken = 1;
		if (a->op == NBITS) {
			if (a->third->value)
				compile_error("address of a bit field");
			a = a->lhs;
		}
		/* offsetof(): &((struct s *)0)->member */
		op = 0;
		for (n = a; n->op == NMEMBER; n = n->lhs)
			op += n->value;
		if (n->op == NDEREF) {
			n = n->lhs;
			while (n->op == NCAST)
				n = n->lhs;
			if (n->op == NNUM) {
				n = new_number(n->value + op);
				n->type = pointer_to(a->type);
				return n;
			}
		}
		n = new_node(NADDR, a, 0);
		n->type = pointer_to(a->type);
		return n;
	}
	if (token_is("++") || token_is("--")) {
		op = token_is("++") ? NADD : NSUB;
		next_token();
		a = cast_lvalue(parse_unary());
		if (a->type->kind == TLONG)
			return long_step(a, op, 0);
		if (is_float(a->type)) {
			n = new_node(NASSIGN, a, float_binary(op, a, float_number(0x3F800000)));
			n->type = a->type;
			return n;
		}
		if (a->op == NBITS) {
			struct Node *before = fix_target(a->lhs);
			return new_comma(before, assign_bits(a, new_add_sub(op, a, new_number(1))));
		}
		n = new_node(NOPASSIGN, a,
		             new_number(is_pointer(a->type) ? a->type->base->size : 1));
		n->value = op;
		n->type = a->type;
		return n;
	}
	if (accept("sizeof")) {
		if (accept("(")) {
			if (starts_type()) {
				t = parse_type_name(name);
				expect(")");
				return new_number(t->size);
			}
			a = parse_expression();
			expect(")");
			a = parse_postfix(a);
			return new_number(a->type->size);
		}
		a = parse_unary();
		return new_number(a->type->size);
	}
	if (accept("(")) {
		if (accept("{")) { /* GNU: a block with a value */
			n = parse_statement_expression();
			expect(")");
			return parse_postfix(n);
		}
		if (starts_type()) {
			t = parse_type_name(name);
			expect(")");
			if (token_is("{"))
				return parse_postfix(parse_compound_literal(t));
			n = parse_unary();
			if (t->kind == TSTRUCT && n->type->kind != TSTRUCT)
				return union_cast(t, n);
			if (differs(t, n->type))
				return convert_value(n, t);
			if (is_float(t))
				return n;
			a = n;
			if (a->op == NNUM &&
			    (t->kind == TCHAR || t->kind == TSHORT ||
			     t->kind == TINT)) { /* Constant cast, e.g. RGB table */
				int v = a->value;
				if (t->size == 1)
					v = t->uns ? (v & 255) : (int)(signed char)v;
				else if (t->size == 2)
					v = t->uns ? (v & 65535) : (int)(short)v;
				n = new_number(v);
				if (t->size == 4)
					n->type = t;
				return n;
			}
			n = new_node(NCAST, a, 0);
			n->type = t;
			return n;
		}
		n = parse_expression();
		expect(")");
		return parse_postfix(n);
	}
	return parse_postfix(parse_primary());
}

int precedence(void)
{
	int c = token_text[0];
	int d = token_text[1];

	if (token_kind != KPUNCT)
		return 0;
	switch (c) {
	case '*':
	case '/':
	case '%':
		return d ? 0 : 10;
	case '+':
	case '-':
		return d ? 0 : 9;
	case '<':
	case '>':
		return d != c ? 7 : token_text[2] ? 0 : 8;
	case '=':
	case '!':
		return d == '=' ? 6 : 0;
	case '&':
		return d == c ? 2 : d ? 0 : 5;
	case '^':
		return d ? 0 : 4;
	case '|':
		return d == c ? 1 : d ? 0 : 3;
	}
	return 0;
}

int binary_operator(char *s)
{
	int c = s[0];

	if (c == '*')
		return NMUL;
	if (c == '/')
		return NDIV;
	if (c == '%')
		return NMOD;
	if (c == '+')
		return NADD;
	if (c == '-')
		return NSUB;
	if (c == '^')
		return NXOR;
	if (c == '&')
		return s[1] == '&' ? NLAND : NAND;
	if (c == '|')
		return s[1] == '|' ? NLOR : NOR;
	if (c == '=')
		return NEQ;
	if (c == '!')
		return NNE;
	if (s[1] == c)
		return c == '<' ? NSHL : NSHR;
	return s[1] == '=' ? NLE : NLT;
}

struct Node *parse_binary(int min_precedence)
{
	struct Node *n = parse_unary();
	struct Node *r;
	int level, op, greater;

	for (;;) {
		level = precedence();
		if (!level || level < min_precedence)
			return n;
		op = binary_operator(token_text);
		greater = token_text[0] == '>' && token_text[1] != '>';
		next_token();
		r = parse_binary(level + 1);
		if (op == NLAND || op == NLOR) {
			n = new_node(op, truth(n), truth(r));
			if (n->lhs->op == NNUM && (!n->lhs->value == (op == NLAND) ||
			                           n->rhs->op == NNUM))
				n = new_number(op == NLAND ? n->lhs->value && n->rhs->value
				                           : n->lhs->value || n->rhs->value);
		}
		else if (op == NADD || op == NSUB)
			n = new_add_sub(op, n, r);
		else if (greater)
			n = new_binary(op, r, n);
		else
			n = new_binary(op, n, r);
	}
}

struct Node *parse_ternary(void)
{
	struct Node *n = parse_binary(1);
	struct Node *c;

	if (!accept("?"))
		return n;
	c = new_node(NCOND, truth(n), 0);
	c->rhs = parse_expression();
	expect(":");
	c->third = parse_ternary();
	if (is_long(c->rhs->type) || is_long(c->third->type)) {
		struct Type *to = (is_long(c->rhs->type) && c->rhs->type->uns) || (is_long(c->third->type) && c->third->type->uns) ? type_ulong : type_long;
		c->rhs = convert_value(c->rhs, to);
		c->third = convert_value(c->third, to);
	} else if (differs(c->rhs->type, c->third->type)) {
		c->rhs = convert_value(c->rhs, type_float);
		c->third = convert_value(c->third, type_float);
	}
	c->type = c->rhs->type;
	if (!is_pointer(c->type) && is_pointer(c->third->type))
		c->type = c->third->type;
	if (is_by_address(c->type)) { /* *(n ? &a : &b) */
		if (is_long(c->type)) {
			c->rhs = long_in_memory(c->rhs);
			c->third = long_in_memory(c->third);
		}
		c->rhs = new_node(NADDR, c->rhs, 0);
		c->third = new_node(NADDR, c->third, 0);
		n = new_node(NDEREF, c, 0);
		n->type = c->type;
		c->type = pointer_to(n->type);
		c->rhs->type = c->third->type = c->type;
		return n;
	}
	if (c->type->kind == TARR)
		c->type = pointer_to(c->type->base);
	else if (c->type->kind >= TCHAR && c->type->kind <= TINT &&
	         c->third->type->kind >= TCHAR && c->third->type->kind <= TINT)
		c->type = is_unsigned_type(c->type) || is_unsigned_type(c->third->type)
		              ? type_uint
		              : type_int;
	if (c->lhs->op == NNUM && c->rhs->op == NNUM && c->third->op == NNUM) {
		n = c->lhs->value ? c->rhs : c->third;
		n->type = c->type;
		return n;
	}
	return c;
}

int compound_operator(void)
{
	int d = token_text[1];

	if (token_kind != KPUNCT || !d || token_text[2] == '.')
		return 0;
	if (token_text[2] != '=' && (d != '=' || is_one_of(token_text[0], "=!<>")))
		return 0;
	return binary_operator(token_text);
}

struct Node *parse_assignment(void)
{
	struct Node *n = parse_ternary();
	struct Node *r;
	int op;

	if (accept("=")) {
		if (n->type->kind == TSTRUCT)
			return new_copy(n, parse_assignment(), n->type);
		n = cast_lvalue(n);
		r = parse_assignment();
		if (is_long(n->type))
			return new_copy(n, long_in_memory(convert_value(r, n->type)), n->type);
		if (n->op == NBITS)
			return assign_bits(n, r);
		if (differs(n->type, r->type))
			r = convert_value(r, n->type);
		r = new_node(NASSIGN, n, r);
		r->type = n->type;
		return r;
	}
	op = compound_operator();
	if (!op)
		return n;
	next_token();
	r = parse_assignment();
	n = cast_lvalue(n);
	if (is_long(n->type) || (is_long(r->type) && !is_pointer(n->type) && op != NSHL && op != NSHR))
		return long_compound(op, n, r);
	if (is_long(r->type))
		r = convert_long(r, type_int);
	if (n->op == NBITS) {
		struct Node *before = fix_target(n->lhs);
		if (op == NADD || op == NSUB)
			r = new_add_sub(op, n, r);
		else
			r = new_binary(op, n, r);
		return new_comma(before, assign_bits(n, r));
	}
	if (is_float(n->type) || is_float(r->type)) {
		r = convert_value(float_binary(op, n, r), n->type);
		r = new_node(NASSIGN, n, r);
		r->type = n->type;
		return r;
	}
	if (is_pointer(n->type))
		r = scale_index(r, n->type->base->size);
	r = new_node(NOPASSIGN, n, r);
	r->value = op;
	r->type = n->type;
	return r;
}

struct Node *parse_expression(void)
{
	struct Node *n = parse_assignment();

	while (accept(",")) {
		n = new_node(NCOMMA, n, parse_assignment());
		n->type = n->rhs->type;
	}
	return n;
}

int parse_constant(void)
{
	struct Node *n = parse_ternary();

	while (n->op == NCAST)
		n = n->lhs;
	if (n->op != NNUM)
		compile_error("constant expression expected");
	return n->value;
}
