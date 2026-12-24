/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* Declarators, initial data and statement trees */

struct Node *parse_statement(void);
struct Type *parse_full_declarator(struct Type *type, char *name);
int declared_static, saw_extern, saw_volatile;
struct Node *current_switch;
struct Node *parse_asm_body(void);
int variadic; /* parameters before "...", or -1 */
/* One label table per function */
#define GOTO_MAX 32
char *goto_names[GOTO_MAX];
int goto_defined[GOTO_MAX];
int goto_ir[GOTO_MAX];
int goto_count;
int goto_slot(char *name)
{
	int i;

	for (i = 0; i < goto_count; i++)
		if (string_equal(goto_names[i], name))
			return i;
	if (goto_count >= GOTO_MAX)
		compile_error("too many labels");
	goto_names[goto_count] = intern_local(name, string_length(name));
	goto_defined[goto_count] = 0;
	goto_ir[goto_count] = -1;
	return goto_count++;
}

void skip_parentheses(void)
{
	int depth = 1, commas = 0;

	dots_seen = 0;
	while (depth) {
		if (token_is("..."))
			dots_seen = commas; /* so many parameters before it */
		else if (depth == 1 && token_is(","))
			commas++;
		if (token_kind == KEOF)
			compile_error("unbalanced parentheses");
		if (token_is("("))
			depth++;
		else if (token_is(")"))
			depth--;
		next_token();
	}
}

int saw_weak;
/* Nonzero for static */
int skip_qualifiers(void)
{
	int is_static = 0;

	for (;;) {
		if (token_key == KEY_STATIC)
			is_static = 1;
		else if (token_key == KEY_EXTERN)
			saw_extern = 1;
		else if (token_key == KEY_VOLATILE)
			saw_volatile = 1;
		else if (token_key == KEY_ATTRIBUTE || token_key == KEY_DECLSPEC) {
			next_token();
			expect("(");
			if (token_is("selectany")) /* the linker keeps one of several */
				saw_weak = 1;
			skip_parentheses();
			continue;
		} else if (!token_key || token_key > KEY_IGNORED)
			return is_static;
		next_token();
	}
}

int starts_type_keyword(void)
{
	return token_key && token_key <= KEY_TYPE;
}

int starts_type(void)
{
	struct Sym *s;

	if (token_kind != KID || token_key)
		return token_key && token_key <= KEY_TYPE;
	s = find_symbol(token_text);
	return s && s->kind == STYPEDEF;
}

/* the members of an unnamed struct or union belong to the outer one */
struct Sym *splice_members(struct Type *type, struct Sym *last,
                           struct Type *inner, int *offset)
{
	struct Sym *m;
	int at = 0;

	if (!inner->members)
		return last;
	if (offset) {
		at = align_up(*offset, inner->align < pack_align ? inner->align : pack_align);
		*offset = at + inner->size;
	}
	if (inner->align > type->align)
		type->align = inner->align;
	if (last)
		last->next = inner->members;
	else
		type->members = inner->members;
	for (m = inner->members; m; m = m->next) {
		m->offset += at;
		last = m;
	}
	return last;
}

struct Type *parse_struct(int is_union)
{
	struct Sym *tag = 0;
	struct Sym *member;
	struct Sym *last = 0;
	struct Type *type, *base, *member_type;
	char name[256];
	char member_name[256];
	int i;
	int offset = 0;
	int biggest = 0;
	int bits = 0; /* where the next bit field goes, 0: at offset */
	int width, unit, align;

	name[0] = 0;
	if (token_kind == KID) {
		for (i = 0; i <= token_length; i++)
			name[i] = token_text[i];
		tag = find_in_list(tags, name);
		next_token();
	}
	if (!tag || (in_function && token_is("{") && tag->type->size)) {
		tag = new_symbol(name, STAG, new_type(TSTRUCT, 0, 0));
		tag->next = tags;
		tags = tag;
	}
	type = tag->type;
	if (!accept("{"))
		return type;
	type->align = 1;
	for (int pg = -1; !accept("}"); need_progress(&pg)) {
		base = parse_base_type();
		do {
			if (token_is(";") && base->kind == TSTRUCT) { /* unnamed */
				last = splice_members(type, last, base, is_union ? 0 : &offset);
				if (is_union && base->size > biggest)
					biggest = base->size;
				bits = 0;
				break;
			}
			member_name[0] = 0;
			member_type = base;
			if (!token_is(":"))
				member_type = parse_full_declarator(base, member_name);
			if (accept(":")) {
				width = parse_constant();
				unit = member_type->size * 8;
				if (width < 0 || width > unit)
					compile_error("bad bit field width");
				if (!bits)
					bits = offset * 8;
				if (is_union)
					bits = 0;
				align = member_type->align < pack_align ? member_type->align : pack_align;
				if (!width || bits / unit != (bits + width - 1) / unit)
					bits = align_up(bits, unit);
				if (member_name[0]) {
					member = new_symbol(member_name, SMEMBER, member_type);
					member->offset = bits / unit * member_type->size;
					member->index = width + ((unit - bits % unit - width) << 6);
					if (last)
						last->next = member;
					else
						type->members = member;
					last = member;
					if (align > type->align)
						type->align = align;
				}
				bits += width;
				offset = (bits + 7) / 8;
				if (is_union && member_type->size > biggest)
					biggest = member_type->size;
				continue;
			}
			bits = 0;
			member = new_symbol(member_name, SMEMBER, member_type);
			align = member_type->align < pack_align ? member_type->align : pack_align;
			if (is_union) {
				member->offset = 0;
				if (member_type->size > biggest)
					biggest = member_type->size;
			} else {
				offset = align_up(offset, align);
				member->offset = offset;
				offset += member_type->size;
			}
			if (align > type->align)
				type->align = align;
			if (last)
				last->next = member;
			else
				type->members = member;
			last = member;
		} while (accept(","));
		expect(";");
	}
	if (is_union)
		offset = biggest;
	type->size = align_up(offset, type->align);
	return type;
}

/* __attribute__((...)) here; 1 if one says packed */
int packed_attribute(void)
{
	int packed = 0, depth;

	while (token_key == KEY_ATTRIBUTE) {
		next_token();
		expect("(");
		for (depth = 1; depth && token_kind != KEOF; next_token()) {
			if (token_is("("))
				depth++;
			else if (token_is(")"))
				depth--;
			else if (token_is("packed") || token_is("__packed__"))
				packed = 1;
		}
	}
	return packed;
}

/* the type: int, or with packed the smallest that holds every value */
struct Type *parse_enum(void)
{
	int value = 0, low = 0, high = 0, packed;
	struct Sym *s;
	struct Type *t;

	packed = packed_attribute();
	if (token_kind == KID)
		next_token();
	packed |= packed_attribute();
	if (!accept("{"))
		return type_int;
	for (int pg = -1; !accept("}"); need_progress(&pg)) {
		if (in_function) {
			s = new_symbol(token_text, SENUM, type_int);
			s->next = locals;
			locals = s;
		} else
			s = add_global(token_text, SENUM, type_int);
		next_token();
		if (accept("="))
			value = parse_constant();
		if (value < low)
			low = value;
		if (value > high)
			high = value;
		s->value = value++;
		accept(",");
	}
	packed |= packed_attribute();
	if (!packed || low < -32768 || high > 65535 || (low < 0 && high > 32767))
		return type_int;
	if (low >= -128 && high <= 127)
		return type_char;
	t = new_type(low >= 0 && high <= 255 ? TCHAR : TSHORT, low >= 0 && high <= 255 ? 1 : 2, 0);
	t->uns = low >= 0;
	return t;
}

struct Type *parse_type_specifier(void)
{
	int uns = 0;
	int kind = TINT;
	struct Sym *s;
	struct Type *t;

	if (accept("struct"))
		return parse_struct(0);
	if (accept("union"))
		return parse_struct(1);
	if (accept("enum")) {
		return parse_enum();
	}
	if (token_kind == KID) {
		s = find_symbol(token_text);
		if (s && s->kind == STYPEDEF) {
			next_token();
			return s->type;
		}
	}
	for (;;) {
		if (accept("unsigned"))
			uns = 1;
		else if (accept("char"))
			kind = TCHAR;
		else if (accept("short"))
			kind = TSHORT;
		else if (accept("void"))
			kind = TVOID;
		else if (accept("float") || accept("double"))
			kind = TFLOAT;
		else if (accept("long")) {
			if (accept("long"))
				kind = TLONG;
		} else if (accept("__int64")) {
			kind = TLONG;
		} else if (!accept("int") && !accept("const") && !accept("signed"))
			break;
	}
	if (kind == TVOID)
		return type_void;
	if (kind == TFLOAT)
		return type_float;
	if (kind == TLONG)
		return uns ? type_ulong : type_long;
	if (kind == TINT)
		return uns ? type_uint : type_int;
	if (kind == TCHAR && !uns)
		return type_char;
	t = new_type(kind, kind == TCHAR ? 1 : 2, 0);
	t->uns = uns;
	return t;
}

struct Type *parse_base_type(void)
{
	struct Type *t;
	int is_static, vol;

	saw_volatile = 0;
	is_static = skip_qualifiers();
	vol = saw_volatile;
	t = parse_type_specifier();
	saw_volatile = vol;
	if (skip_qualifiers())
		is_static = 1;
	declared_static = is_static;
	return saw_volatile ? volatile_type(t) : t;
}

struct Type *parse_array_suffix(struct Type *t)
{
	int count = 0;

	if (!accept("["))
		return t;
	if (!token_is("]"))
		count = parse_constant();
	expect("]");
	return array_of(parse_array_suffix(t), count);
}

/* a type built around "hole" gets the real one in its place */
struct Type *fill_type(struct Type *t, struct Type *hole, struct Type *real)
{
	int size;

	if (t == hole)
		return real;
	size = t->base->size;
	t->base = fill_type(t->base, hole, real);
	if (t->kind == TARR) {
		if (size)
			t->size = t->size / size * t->base->size;
		t->align = t->base->align;
	}
	return t;
}

/* name, *name, name[n], (*name)(args), (*(*name)(args))[n]... A plain name leaves
   its "(" to the caller: only there it can be a function with a body. */
struct Type *parse_declarator(struct Type *type, char *name)
{
	struct Type *hole, *inner;
	int i;

	while (accept("*")) {
		type = pointer_to(type);
		saw_volatile = 0;
		skip_qualifiers();
		type->vol = saw_volatile;
	}
	skip_qualifiers();
	name[0] = 0;
	if (token_kind == KID && !starts_type_keyword()) {
		for (i = 0; i <= token_length; i++)
			name[i] = token_text[i];
		next_token();
		type = parse_array_suffix(type);
	} else if (accept("(")) {
		skip_qualifiers();
		if (starts_type() || token_is(")") || token_is("...")) {
			skip_parentheses(); /* a function without a name */
			return function_type(type);
		}
		hole = new_type(TVOID, 1, 0);
		inner = parse_declarator(hole, name);
		if (accept("(")) { /* (*name(args))...: a function in the middle */
			skip_parentheses();
			inner = function_type(inner);
		}
		expect(")");
		if (inner == hole) { /* (name) */
			type = parse_array_suffix(type);
			skip_qualifiers();
			return type;
		}
		if (accept("(")) {
			skip_parentheses();
			type = function_type(type);
		} else
			type = parse_array_suffix(type);
		type = fill_type(inner, hole, type);
	} else
		type = parse_array_suffix(type);
	skip_qualifiers();
	return type;
}

/* where a function has no body: name(args) is a type like any other */
struct Type *parse_full_declarator(struct Type *type, char *name)
{
	type = parse_declarator(type, name);
	if (accept("(")) {
		skip_parentheses();
		skip_qualifiers();
		type = function_type(type);
	}
	return type;
}

struct Type *parse_type_name(char *name)
{
	return parse_full_declarator(parse_base_type(), name);
}

/* between two declarators */
void next_declarator(void)
{
	if (!accept(",") && !token_is(";"))
		expect(";");
}

/* a copy that outlives the function being compiled */
struct Type *permanent_type(struct Type *t)
{
	struct Type *r;
	int mode = in_function;

	if (!t || t < types + type_count)
		return t;
	in_function = 0;
	r = new_type(t->kind, t->size, permanent_type(t->base));
	in_function = mode;
	r->align = t->align;
	r->uns = t->uns;
	r->vol = t->vol;
	r->members = t->members;
	return r;
}

/* Static initializers */
void put_data_value(int offset, int value, int size)
{
	int i;

	for (i = 0; i < size; i++)
		set_data(offset + i, (value >> (8 * (size - 1 - i))) & 255);
}

/* Big endian (offset, kind, symbol index) */
void put_record_word(char *p, int v)
{
	p[0] = v >> 24;
	p[1] = v >> 16;
	p[2] = v >> 8;
	p[3] = v;
}

void add_relocation(int offset, int kind, struct Sym *symbol)
{
	int slot = reloc_count % RELOC_BUFFER;
	int index = 0;

	if (reloc_count && !slot)
		spool_write(&reloc_spool, reloc_records, RELOC_BUFFER * 12);
	if (kind == REL_SYMBOL)
		index = symbol - symbols;
	put_record_word(reloc_records + 12 * slot, offset);
	put_record_word(reloc_records + 12 * slot + 4, kind);
	put_record_word(reloc_records + 12 * slot + 8, index);
	reloc_count++;
}

/* Symbol + constant addend */
struct Sym *constant_symbol;
int constant_addend;
/* { i, i + 1 } for an automatic object: assignments after the copy */
struct Node *late_head, *late_tail;
struct Sym *late_object; /* 0: only constants are allowed */
int late_base;
int constant_address(struct Node *n)
{
	while (n->op == NCAST)
		n = n->lhs;
	if (n->op == NADDR)
		n = n->lhs;
	else if (n->op == NADD) {
		if (n->rhs->op != NNUM || !constant_address(n->lhs))
			return 0;
		constant_addend += n->rhs->value;
		return 1;
	} else if (!n->type || n->type->kind != TARR)
		return 0;
	if (n->op == NVAR) {
		constant_symbol = n->sym;
		constant_addend = 0;
		return n->sym->kind == SGLOBAL;
	}
	if (n->op == NMEMBER) {
		if (!constant_address(new_node(NADDR, n->lhs, 0)))
			return 0;
		constant_addend += n->value;
		return 1;
	}
	if (n->op == NDEREF)
		return constant_address(n->lhs);
	return 0;
}

void append_statement(struct Node **head, struct Node **tail, struct Node *s)
{
	if (*tail)
		(*tail)->next = s;
	else
		*head = s;
	*tail = s;
}

/* of a union cast: the member of the operand's kind */
struct Sym *member_of_kind(struct Type *type, struct Type *from)
{
	struct Sym *m;

	for (m = type->members; m; m = m->next)
		if (m->type->kind == from->kind && m->type->size == from->size)
			return m;
	for (m = type->members; m; m = m->next)
		if (!is_aggregate(m->type) && !is_float(m->type) == !is_float(from))
			return m;
	compile_error("cast to a union without such a member");
	return 0;
}

struct Node *union_cast(struct Type *type, struct Node *value)
{
	struct Sym *m = member_of_kind(type, value->type);
	struct Node *v = new_variable(new_temp(type)->sym);
	struct Node *p, *n;

	p = new_node(NADDR, v, 0);
	p->type = pointer_to(m->type);
	n = new_node(NASSIGN, new_deref(p), convert_value(value, m->type));
	n->type = m->type;
	n = new_node(NCOMMA, n, v);
	n->type = type;
	return n;
}

struct Node *parse_statement_expression(void)
{
	struct Node *head = 0, *tail = 0, *last = 0, *block, *n;
	struct Sym *mark = locals;
	struct Sym *tag_mark = tags;

	for (int pg = -1; !accept("}"); need_progress(&pg)) {
		last = 0;
		if (starts_type())
			parse_local_declaration(&head, &tail);
		else {
			last = parse_statement();
			append_statement(&head, &tail, last);
		}
	}
	locals = mark;
	tags = tag_mark;
	n = new_node(NSTMTS, 0, 0);
	if (last && last->op == SEXPR) {
		n->rhs = last->lhs;
		last->op = SBLOCK; /* its value is taken below */
		last->lhs = 0;
	} else
		n->rhs = new_number(0);
	block = new_node(SBLOCK, head, 0);
	n->lhs = block;
	n->type = n->rhs->type;
	return n;
}

int init_node(struct Type *type, int offset, struct Node *n);

struct Node *first_value;
int first_marks[3];

void init_scalar(struct Type *type, int offset)
{
	int node_mark = node_count;
	int type_mark = type_count;
	int local_mark = local_types;
	struct Node *n = first_value;

	if (n) { /* read already, to see whether it is a structure */
		first_value = 0;
		node_mark = first_marks[0];
		type_mark = first_marks[1];
		local_mark = first_marks[2];
	} else
		n = parse_ternary();
	if (is_aggregate(n->type) && !is_long(n->type) && n->op != NSTR && n->type->kind == TSTRUCT)
		compile_error("a structure does not fit here");
	if (init_node(type, offset, n))
		return; /* kept for run time */
	node_count = node_mark;
	type_count = type_mark;
	local_types = local_mark; /* large tables must not exhaust the pools */
}

/* 1 if the value is stored at run time: its nodes stay */
int init_node(struct Type *type, int offset, struct Node *n)
{
	struct Node *source = n;
	int addend;

	while (n->op == NCAST)
		n = n->lhs;
	if (n->op == NNUM) {
		n = convert_value(n, type);
		if (is_long(type)) {
			put_data_value(offset, n->third->value, 4);
			put_data_value(offset + 4, n->value, 4);
		} else
			put_data_value(offset, n->value, type->size);
	} else if (n->op == NSTR && type->size == 4) {
		put_data_value(offset, n->value, 4);
		add_relocation(offset, REL_STRING, 0);
	} else if (n->op == NFUNCADDR) {
		n->sym->uses = 1;
		add_relocation(offset, REL_SYMBOL, n->sym);
	} else if (constant_address(n)) {
		constant_symbol->uses = 1;
		addend = constant_addend;
		if (constant_symbol->section != REL_SYMBOL)
			addend += constant_symbol->offset;
		put_data_value(offset, addend, 4);
		add_relocation(offset, constant_symbol->section, constant_symbol);
	} else if (late_object) {
		n = new_node(NADDR, new_variable(late_object), 0);
		n->type = pointer_to(type);
		late_object->address_taken = 1;
		if (offset > late_base)
			n = new_node(NADD, n, new_number(offset - late_base));
		n->type = pointer_to(type);
		if (is_long(type))
			n = new_copy(new_deref(n), long_in_memory(convert_value(source, type)), type);
		else
			n = new_node(NASSIGN, new_deref(n), convert_value(source, type));
		n->type = type;
		append_statement(&late_head, &late_tail, new_node(SEXPR, n, 0));
		return 1;
	} else
		compile_error("initializer is not a constant");
	return 0;
}

/* the next one to initialize: of a union only the first */
struct Sym *next_member(struct Type *type, struct Sym *m)
{
	struct Sym *n = m->next;

	while (n && n->offset == m->offset && !n->index && !m->index)
		n = n->next;
	return n;
}

/* a bit field lies in zeroed bytes */
void init_bits(struct Sym *member, int offset)
{
	int width = member->index & 63;
	int size = member->type->size;
	int i, value;

	if (first_value) {
		if (first_value->op != NNUM)
			compile_error("constant expected");
		value = first_value->value;
		first_value = 0;
	} else
		value = parse_constant();
	if (width < 32)
		value &= (1 << width) - 1;
	value <<= member->index >> 6;
	for (i = 0; i < size; i++)
		or_data(offset + i, (value >> (8 * (size - 1 - i))) & 255);
}

/* Array element count */
int init_value(struct Type *type, int offset)
{
	int i;
	int n = 0;
	int index = 0;
	int count = 0;
	struct Sym *member;

	if (type->kind == TARR && type->base->size == 2 && token_kind == KSTR && token_wide) {
		for (; token_kind == KSTR; next_token())
			for (i = 0; i < token_length; i++)
				if (!type->size || n * 2 < type->size)
					put_data_value(offset + 2 * n++, token_text[i] & 255, 2);
		if (!type->size || n * 2 < type->size)
			put_data_value(offset + 2 * n, 0, 2);
		return n + 1;
	}
	if (type->kind == TARR && type->base->size == 1 && token_kind == KSTR) {
		while (token_kind == KSTR) {
			for (i = 0; i < token_length; i++) {
				if (!type->size || n < type->size)
					set_data(offset + n, token_text[i]);
				n++;
			}
			next_token();
		}
		if (!type->size || n < type->size)
			set_data(offset + n, 0);
		return n + 1;
	}
	/* a struct or union in parentheses: (T){ }, or GNU's (union)value */
	if (type->kind == TSTRUCT && accept("(")) {
		if (starts_type()) {
			char name[64];
			parse_type_name(name);
			expect(")");
			if (token_is("{"))
				init_value(type, offset);
			else {
				struct Node *v = parse_unary();
				member = member_of_kind(type, v->type);
				init_node(member->type, offset + member->offset, v);
			}
		} else {
			init_value(type, offset);
			expect(")");
		}
		return 0;
	}
	if (accept("{")) {
		if (type->kind == TARR && token_kind == KSTR && type->base->size == 1 + token_wide) {
			count = init_value(type, offset); /* { "text" } */
			accept(",");
			expect("}");
			return count;
		}
		member = type->members;
		for (int pg = -1; !accept("}"); need_progress(&pg)) {
			if (accept(".")) {
				member = find_in_list(type->members, token_text);
				next_token();
				expect("=");
				if (!member)
					compile_error("unknown member in initializer");
			}
			if (type->kind == TARR && accept("[")) {
				index = parse_constant();
				expect("]");
				expect("=");
			}
			if (type->kind == TARR) {
				init_value(type->base, offset + index * type->base->size);
				index++;
				if (index > count)
					count = index;
			} else if (type->kind == TSTRUCT) {
				if (!member)
					compile_error("too many initializers");
				if (member->index)
					init_bits(member, offset + member->offset);
				else
					init_value(member->type, offset + member->offset);
				member = next_member(type, member);
			} else
				init_value(type, offset);
			accept(",");
		}
		return count;
	}
	if (late_object && type->kind == TSTRUCT && (first_value || token_kind != KSTR)) {
		/* a whole structure, or the first of its members */
		struct Node *n = first_value, *to;

		if (!n) {
			first_marks[0] = node_count;
			first_marks[1] = type_count;
			first_marks[2] = local_types;
			n = parse_ternary();
		}
		first_value = 0;
		if (n->type->kind == TSTRUCT && n->type->members == type->members) {
			to = new_node(NADDR, new_variable(late_object), 0);
			late_object->address_taken = 1;
			to->type = pointer_to(type);
			to = new_node(NADD, to, new_number(offset - late_base));
			to->type = pointer_to(type);
			n = new_copy(new_deref(to), n, type);
			append_statement(&late_head, &late_tail, new_node(SEXPR, n, 0));
			return 0;
		}
		first_value = n;
	}
	if (is_aggregate(type) && !is_long(type)) { /* inner braces left out */
		member = type->members;
		if (type->kind == TARR && type->base->size)
			count = type->size / type->base->size;
		for (; type->kind == TARR ? index < count : member != 0; index++) {
			if (index && (!accept(",") || token_is("}")))
				break;
			if (type->kind == TARR)
				init_value(type->base, offset + index * type->base->size);
			else {
				if (member->index)
					init_bits(member, offset + member->offset);
				else
					init_value(member->type, offset + member->offset);
				member = next_member(type, member);
			}
		}
		if (!index)
			compile_error("this initializer needs braces");
		return 0;
	}
	init_scalar(type, offset);
	return 0;
}

int open_array; /* in an array whose end is not known yet */

/* Infer [] bound from static initializer */
int define_data_object(struct Type **type)
{
	int offset, count;
	struct Type *t = *type;

	data_size = align_up(data_size, 4);
	offset = data_size;
	if (t->kind == TARR && !t->size) {
		open_array++;
		count = init_value(t, offset);
		open_array--;
		t = array_of(t->base, count);
		*type = t;
		data_size = offset + t->size;
	} else {
		data_size = offset + t->size; /* &(T){ } inside comes after it */
		init_value(t, offset);
	}
	return offset;
}


/* { ... } for the automatic object s: a copy of static data, then what is left in
   late_head */
struct Node *copy_initializer(struct Sym *s, struct Type *type)
{
	struct Sym *source = new_symbol("", SGLOBAL, type);

	if (late_object)
		compile_error("nested compound literal");
	source->section = REL_DATA;
	late_head = late_tail = 0;
	late_object = s;
	late_base = align_up(data_size, 4);
	source->offset = define_data_object(&type);
	late_object = 0;
	source->type = type;
	s->type = type;
	return new_copy(new_variable(s), new_variable(source), type);
}

/* (type){ ... } outside a function: an object without a name */
struct Node *file_literal(struct Type *type)
{
	struct Sym *s = new_global_symbol("", SGLOBAL, type);

	if (open_array)
		compile_error("give the array with this compound literal a size");
	s->section = REL_DATA;
	s->offset = define_data_object(&type);
	s->type = type;
	s->defined = 1;
	s->is_static = 1;
	return new_variable(s);
}

/* (type){ ... } */
struct Node *parse_compound_literal(struct Type *type)
{
	struct Node *n, *v;

	if (!in_function)
		return file_literal(type);
	if (!is_aggregate(type))
		compile_error("compound literal of a simple type");
	v = new_temp(type);
	n = copy_initializer(v->sym, type);
	v = new_variable(v->sym);
	while (late_head) {
		n = new_node(NCOMMA, n, late_head->lhs);
		n->type = n->rhs->type;
		late_head = late_head->next;
	}
	n = new_node(NCOMMA, n, v);
	n->type = v->type;
	return n;
}

void parse_static_assert(void)
{
	expect("(");
	if (!parse_constant())
		compile_error("static assertion failed");
	if (accept(","))
		next_token();
	expect(")");
	expect(";");
}

void parse_local_declaration(struct Node **head, struct Node **tail)
{
	struct Type *base, *type;
	struct Sym *s;
	struct Node *init;
	char name[256];
	int is_static, is_extern;

	if (accept("typedef")) {
		base = parse_base_type();
		while (!token_is(";")) {
			type = parse_full_declarator(base, name);
			s = new_symbol(name, STYPEDEF, type);
			s->next = locals;
			locals = s;
			next_declarator();
		}
		next_token();
		return;
	}
	if (accept("__auto_type")) { /* GNU: the type of its value */
		for (is_static = 0; is_static <= token_length; is_static++)
			name[is_static] = token_text[is_static];
		next_token();
		expect("=");
		init = parse_assignment();
		type = init->type->kind == TARR ? pointer_to(init->type->base) : init->type;
		s = new_symbol(name, SLOCAL, type);
		s->next = locals;
		locals = s;
		s->next_local = current_function->locals;
		current_function->locals = s;
		init = is_aggregate(type) ? new_copy(new_variable(s), init, type)
		                          : new_assign(new_variable(s), convert_value(init, type));
		append_statement(head, tail, new_node(SEXPR, init, 0));
		expect(";");
		return;
	}
	saw_extern = 0;
	base = parse_base_type();
	is_static = declared_static;
	is_extern = saw_extern;
	for (int pg = -1; !accept(";"); need_progress(&pg)) {
		type = parse_full_declarator(base, name);
		if (type->kind == TFUNC || is_extern) { /* lives at file scope */
			s = find_global(name);
			if (!s) {
				s = add_global(name, type->kind == TFUNC ? SFUNC : SGLOBAL,
				               permanent_type(type->kind == TFUNC ? type->base : type));
				s->value = type->kind != TFUNC;
			}
			next_declarator();
			continue;
		}
		if (is_static) {
			s = new_symbol(name, SGLOBAL, type);
			s->next = locals;
			locals = s;
			if (accept("=")) {
				s->section = REL_DATA;
				s->offset = define_data_object(&type);
				s->type = type;
			} else {
				s->section = REL_BSS;
				bss_size = align_up(bss_size, 4);
				s->offset = bss_size;
				bss_size += type->size;
			}
		} else {
			s = new_symbol(name, SLOCAL, type);
			s->address_taken = type->vol;
			s->next = locals;
			locals = s;
			s->next_local = current_function->locals;
			current_function->locals = s;
			if (accept("=")) {
				if (is_long(type)) {
					init = long_in_memory(convert_value(parse_assignment(), type));
					init = new_copy(new_variable(s), init, type);
				} else if (is_aggregate(type) && (token_is("{") || token_kind == KSTR)) {
					init = copy_initializer(s, type);
				} else if (type->kind == TSTRUCT)
					init = new_copy(new_variable(s), parse_assignment(), type);
				else {
					init = parse_assignment();
					if (differs(type, init->type))
						init = convert_value(init, type);
					init = new_node(NASSIGN, new_variable(s), init);
					init->type = type;
				}
				append_statement(head, tail, new_node(SEXPR, init, 0));
				while (late_head) {
					init = late_head->next;
					late_head->next = 0;
					append_statement(head, tail, late_head);
					late_head = init;
				}
			}
		}
		next_declarator();
	}
}

struct Node *parse_block(void)
{
	struct Node *block = new_node(SBLOCK, 0, 0);
	struct Node *head = 0;
	struct Node *tail = 0;
	struct Sym *mark = locals;
	struct Sym *tag_mark = tags;

	for (int pg = -1; !accept("}"); need_progress(&pg)) {
		if (starts_type())
			parse_local_declaration(&head, &tail);
		else
			append_statement(&head, &tail, parse_statement());
	}
	locals = mark;
	tags = tag_mark;
	block->lhs = head;
	return block;
}

/* __asm__ volatile ("text" : "=r"(result) : : "memory");
   The text becomes a small function of its own, emitted at the end of the file, and
   the statement calls it. So there are no inputs, and what it changes is what any
   call may change. The result leaves in r0. */
struct Node *parse_asm_statement(void)
{
	struct Node *call, *result = 0;
	struct Sym *s;
	char text[256], name[16];
	int i, n = 0;

	skip_qualifiers();
	expect("(");
	for (; token_kind == KSTR; next_token())
		for (i = 0; i < token_length; i++) {
			if (n > 250)
				compile_error("too much assembly");
			if (token_text[i] == '%' && token_text[i + 1] == '0')
				text[n++] = 'r';
			else
				text[n++] = token_text[i];
		}
	text[n] = 0;
	if (accept(":") && token_kind == KSTR) {
		if (token_text[0] != '=')
			compile_error("__asm__ statements cannot have inputs");
		next_token();
		expect("(");
		result = parse_expression();
		expect(")");
	}
	if (accept(":") && token_kind == KSTR)
		compile_error("__asm__ statements cannot have inputs");
	if (accept(":"))
		for (; token_kind == KSTR; accept(",")) {
			/* r8 to r14 and pr belong to the caller */
			if (string_equal(token_text, "pr") ||
			    (token_text[0] == 'r' && (token_length == 3 || token_text[1] > '7')))
				compile_error("__asm__ statements cannot change r8 to r14 or pr");
			next_token();
		}
	expect(")");
	expect(";");
	for (i = 0; i < inline_count && !string_equal(inline_text[i], text); i++)
		;
	name[0] = '=';
	name[1] = 'a';
	name[2] = '0' + i / 10;
	name[3] = '0' + i % 10;
	name[4] = 0;
	if (i == inline_count) {
		if (inline_count == INLINE_MAX)
			compile_error("too many __asm__ statements");
		inline_text[inline_count] = intern_string(text, n);
		inline_sym[inline_count] = add_global(name, SFUNC, type_uint);
		inline_sym[inline_count++]->is_static = 1;
	}
	s = inline_sym[i];
	call = new_node(NCALL, 0, 0);
	call->sym = s;
	call->type = type_uint;
	if (result)
		call = new_assign(result, call);
	return new_node(SEXPR, call, 0);
}

/* the functions of the __asm__ statements */
void gen_asm_statements(void)
{
	char *p, *q;
	int i;

	for (i = 0; i < inline_count; i++) {
		asm_line_count = 0;
		for (p = inline_text[i]; *p; p = *q ? q + 1 : q) {
			for (q = p; *q && *q != '\n' && *q != ';'; q++)
				;
			asm_lines[asm_line_count++] = intern_string(p, q - p);
		}
		asm_lines[asm_line_count++] = "rts";
		asm_lines[asm_line_count++] = "nop";
		asm_lines[asm_line_count++] = 0;
		inline_sym[i]->body = new_node(SASM, 0, 0);
		inline_sym[i]->body->value = 0;
		inline_sym[i]->params = inline_sym[i]->locals = 0;
		inline_sym[i]->defined = 1;
		gen_function(inline_sym[i]);
	}
}

struct Node *parse_condition(void)
{
	struct Node *n;

	expect("(");
	n = truth(parse_expression());
	expect(")");
	return n;
}

/* An expression, perhaps with a label */
struct Node *parse_simple_statement(void)
{
	struct Node *n, *outer;

	if (token_kind == KID && !macro_depth) {
		char *p = cursor;
		while (*p == ' ' || *p == '\t')
			p++;
		if (*p == ':' && p[1] != ':') {
			n = new_node(SLABEL, 0, 0);
			n->value = goto_slot(token_text);
			if (goto_defined[n->value])
				compile_error("label defined twice");
			goto_defined[n->value] = 1;
			next_token();
			expect(":");
			outer = n;
			if (!token_is("}"))
				n->next = parse_statement();
			n = new_node(SBLOCK, outer, 0);
			return n;
		}
	}
	n = new_node(SEXPR, parse_expression(), 0);
	expect(";");
	return n;
}

struct Node *parse_statement(void)
{
	struct Node *n, *outer, *s;
	int way;

	if (accept("{"))
		return parse_block();
	if (accept(";"))
		return new_node(SBLOCK, 0, 0);
	if (accept("__asm__"))
		return parse_asm_statement();
	if (accept("_Static_assert")) {
		parse_static_assert();
		return new_node(SBLOCK, 0, 0);
	}
	if (token_kind == KID && !token_key)
		return parse_simple_statement();
	if (accept("if")) {
		n = new_node(SIF, 0, 0);
		n->lhs = parse_condition();
		n->rhs = parse_statement();
		if (accept("else"))
			n->third = parse_statement();
		return n;
	}
	if (accept("while")) {
		n = new_node(SFOR, 0, 0);
		n->rhs = parse_condition();
		n->body = parse_statement();
		return n;
	}
	if (accept("for")) {
		struct Node *dh = 0, *dt = 0;
		struct Sym *dmark = locals;
		n = new_node(SFOR, 0, 0);
		expect("(");
		if (starts_type())
			parse_local_declaration(&dh, &dt); /* consumes the ';' */
		else {
			if (!token_is(";"))
				n->lhs = new_node(SEXPR, parse_expression(), 0);
			expect(";");
		}
		if (!token_is(";"))
			n->rhs = truth(parse_expression());
		expect(";");
		if (!token_is(")"))
			n->third = new_node(SEXPR, parse_expression(), 0);
		expect(")");
		n->body = parse_statement();
		if (dh) {
			struct Node *blk = new_node(SBLOCK, 0, 0);
			append_statement(&dh, &dt, n);
			blk->lhs = dh;
			locals = dmark;
			return blk;
		}
		return n;
	}
	if (accept("do")) {
		n = new_node(SDO, 0, 0);
		n->body = parse_statement();
		expect("while");
		n->rhs = parse_condition();
		expect(";");
		return n;
	}
	if (accept("return")) {
		n = new_node(SRET, 0, 0);
		if (!token_is(";")) {
			n->lhs = parse_expression();
			way = current_function ? result_way(current_function->type, current_function->abi) : 0;
			if (current_function && is_long(current_function->type))
				n->lhs = long_in_memory(convert_value(n->lhs, current_function->type));
			if (way && !is_by_address(n->lhs->type))
				compile_error("return: struct expected");
			if (way == 1) {
				struct Node *before = 0;
				struct Node *t = in_words(&before, n->lhs);
				n->lhs = new_comma(before, shift_small(NSHR, object_word(t, 0), t->type, current_function->abi));
			} else if (way == 2) {
				n->lhs = new_address(n->lhs);
				n->value = 1;
			} else if (way) {
				struct Sym *r = find_in_list(locals, "=ret");
				struct Node *dst = new_deref(new_variable(r));
				dst->type = current_function->type;
				n->lhs = new_comma(new_copy(dst, n->lhs, current_function->type), new_variable(r));
			} else if (current_function &&
			           differs(current_function->type, n->lhs->type))
				n->lhs = convert_value(n->lhs, current_function->type);
		}
		expect(";");
		return n;
	}
	if (accept("break")) {
		expect(";");
		return new_node(SBREAK, 0, 0);
	}
	if (accept("continue")) {
		expect(";");
		return new_node(SCONT, 0, 0);
	}
	if (accept("switch")) {
		n = new_node(SSWITCH, 0, 0);
		n->lhs = parse_condition();
		outer = current_switch;
		current_switch = n;
		n->body = parse_statement();
		current_switch = outer;
		return n;
	}
	if (token_is("case") || token_is("default")) {
		if (!current_switch)
			compile_error("case outside of switch");
		if (accept("case")) {
			n = new_node(SCASE, 0, 0);
			n->value = parse_constant();
			for (s = current_switch->third; s; s = s->third)
				if (s->value == n->value)
					compile_error("duplicate case");
			n->third = current_switch->third;
			current_switch->third = n;
		} else {
			next_token();
			n = new_node(SDEFAULT, 0, 0);
			current_switch->rhs = n;
		}
		n->body = new_number(0); /* holds the label number */
		expect(":");
		return n;
	}
	if (accept("goto")) {
		n = new_node(SGOTO, 0, 0);
		n->value = goto_slot(token_text);
		next_token();
		expect(";");
		return n;
	}
	return parse_simple_statement();
}

/* File scope */
/* __asm__ body, one string per line, no prologue */
struct Node *parse_asm_body(void)
{
	struct Node *n = new_node(SASM, 0, 0);

	asm_line_count = 0;
	n->value = 0;
	for (int pg = -1; !accept("}"); need_progress(&pg)) {
		if (token_kind != KSTR)
			compile_error("__asm__ bodies contain only strings");
		if (asm_line_count >= ASM_LINE_MAX - 1)
			compile_error("too much assembly");
		asm_lines[asm_line_count++] = intern_local(token_text, token_length);
		next_token();
	}
	asm_lines[asm_line_count++] = 0;
	return n;
}

void gen_function(struct Sym *f);
/* int f(a, b) int a; char *b; { */
void parse_old_parameters(int hidden, struct Sym *params, char *sig)
{
	struct Type *base, *type;
	struct Sym *v;
	char name[256];
	int k = hidden;

	while (starts_type()) {
		base = parse_base_type();
		while (!token_is(";")) {
			type = parse_full_declarator(base, name);
			v = find_in_list(locals, name);
			if (!v) {
				error_detail(name);
				compile_error(": not a parameter");
			}
			if (type->kind == TARR)
				type = pointer_to(type->base);
			if (type->kind == TFUNC)
				type = pointer_to(type);
			v->type = type;
			if (is_by_address(type))
				compile_error("declare this parameter in the parentheses");
			next_declarator();
		}
		next_token();
	}
	for (v = hidden ? params->next_local : params; v && k < 30; v = v->next_local)
		sig[k++] = is_float(v->type) ? 'f' : 'i';
	sig[k] = 0;
}

/* Emit each function as soon as its body closes */
int parse_function(struct Type *result, char *name, int is_static)
{
	struct Sym *f;
	struct Sym *params = 0;
	struct Sym *last = 0;
	struct Sym *v, *v2;
	struct Sym *object = 0;
	int hidden;
	struct Type *type;
	struct Node *outer;
	char param_name[256];
	char sig[32];
	int sig_length, node_mark;
	int old_style = 0;
	struct Sym *longs = 0;
	struct Sym *word, *next;
	int k;
	struct Sym *tag_mark = tags;

	f = find_global(name);
	if (!f)
		f = add_global(name, SFUNC, result);
	f->type = result;
	locals = 0;
	if (is_static)
		f->is_static = 1;
	f->weak |= saw_weak;
	node_mark = node_count;
	in_function = 1;
	local_symbols = 0;
	local_types = 0;
	local_pool = 0;
	sig_length = 0;
	variadic = -1;
	goto_count = 0;
	hidden = result_way(result, f->abi) == 3;
	if (hidden) { /* Hidden first arg for struct return */
		v = new_symbol("=ret", SLOCAL, pointer_to(result));
		v->next = locals;
		locals = v;
		params = last = v;
		v->place = 2;
		sig[sig_length++] = 'i';
	}
	for (int pg = -1; !accept(")"); need_progress(&pg)) {
		if (accept("...")) {
			sig[sig_length++] = '.';
			variadic = 0;
			continue;
		}
		if (!token_key && token_kind == KID && !starts_type()) { /* f(a, b) int a; */
			for (sig_length = 0; sig_length <= token_length; sig_length++)
				param_name[sig_length] = token_text[sig_length];
			next_token();
			if (!token_is(",") && !token_is(")")) {
				error_detail(param_name);
				compile_error(": unknown type");
			}
			sig_length = 0;
			old_style = 1;
			type = type_int;
		} else {
			type = parse_base_type();
			if (type == type_void && token_is(")"))
				continue;
			type = parse_full_declarator(type, param_name);
			if (type->kind == TFUNC)
				type = pointer_to(type);
		}
		if (is_by_address(type)) { /* its words, put together before the body */
			v = new_symbol(param_name, SLOCAL, type);
			v->next = longs;
			longs = v;
			for (k = 0; 4 * k < type->size; k++) {
				if (sig_length < 30)
					sig[sig_length++] = !is_long(type) ? 'i' : k ? 'l' : 'h';
				word = new_symbol("", SLOCAL, type_uint);
				word->place = 1;
				if (last)
					last->next_local = word;
				else
					params = word;
				last = word;
				if (!k)
					v->locals = word;
				object = v;
			}
			accept(",");
			continue;
		}
		if (sig_length < 30)
			sig[sig_length++] = is_float(type) ? 'f' : 'i';
		if (type->kind == TARR)
			type = pointer_to(type->base);
		v = new_symbol(param_name, SLOCAL, type);
		v->next = locals;
		locals = v;
		if (last)
			last->next_local = v;
		else
			params = v;
		last = object = v;
		accept(",");
	}
	skip_qualifiers();
	sig[sig_length] = 0;
	if (old_style)
		parse_old_parameters(hidden, params, sig);
	sig_length = string_length(sig);
	if (sig_length)
		f->sig = intern_string(sig, sig_length);
	if (!token_is("{")) {
		tags = tag_mark;
		locals = 0;
		in_function = 0;
		node_count = node_mark;
		return 0;
	}
	if (f->defined)
		compile_error("function defined twice");
	current_function = f;
	f->params = params;
	f->locals = 0;
	v = 0;
	if (variadic >= 0) {
		variadic = 0;
		if (last)
			last->place |= 1;
		for (v = params; v; v = v->next_local)
			variadic++;
		va_last = object;
		v = va_next = new_symbol("__va_next", SLOCAL, pointer_to(type_char));
		v->next = locals;
		locals = v;
		f->locals = v;
	}
	for (word = longs; word; word = next) {
		next = word->next;
		word->next = locals;
		locals = word;
		word->next_local = f->locals;
		f->locals = word;
		longs = word;
	}
	expect("{");
	f->body = declared_asm ? parse_asm_body() : parse_block();
	for (word = longs; word && word->locals; word = word->next) {
		for (k = 0, v2 = word->locals; 4 * k < word->type->size; k++, v2 = v2->next_local) {
			outer = new_assign(object_word(new_variable(word), k), shift_small(NSHL, new_variable(v2), word->type, f->abi));
			outer = new_node(SEXPR, outer, 0);
			outer->next = f->body->lhs;
			f->body->lhs = outer;
		}
	}
	if (variadic >= 0) {
		/* va_start() copies __va_next, the address of the first extra argument */
		outer = new_node(NASSIGN, new_variable(v), new_node(NVARARGS, 0, 0));
		outer->type = v->type;
		outer = new_node(SEXPR, outer, 0);
		outer->next = f->body->lhs;
		f->body->lhs = outer;
	}
	for (sig_length = 0; sig_length < goto_count; sig_length++)
		if (!goto_defined[sig_length]) {
			error_detail(goto_names[sig_length]);
			compile_error(": label not defined");
		}
	va_next = 0;
	f->defined = 1;
#ifndef SH4CC_POCKET
	if (obf.on && (obf.mask & OBF_SMC) && obf_smc_wanted(f))
		obf_smc_function(f);
	else
#endif
		gen_function(f);
	/* Save return type before freeing locals */
	f->type = type_int;
	if (result >= types && result < types + type_count)
		f->type = result;
	else if (result->kind == TCHAR || result->kind == TSHORT)
		f->type = result->kind == TCHAR ? type_char : type_int;
	tags = tag_mark;
	locals = 0;
	in_function = 0;
	node_count = node_mark;
	local_symbols = 0;
	local_types = 0;
	local_pool = 0;
	f->body = 0;
	f->params = 0;
	f->locals = 0;
	return 1;
}

void parse_toplevel(void)
{
	struct Type *base, *type;
	struct Sym *s;
	char name[256];
	int is_typedef, is_extern, is_static, vol;

	if (accept(";"))
		return;
	if (accept("_Static_assert")) {
		parse_static_assert();
		return;
	}
	saw_extern = 0;
	saw_volatile = 0;
	saw_weak = 0;
	is_static = skip_qualifiers();
	declared_asm = accept("__asm__");
	if (declared_asm && skip_qualifiers())
		is_static = 1;
	is_typedef = accept("typedef");
	vol = saw_volatile;
	base = parse_base_type();
	if (vol)
		base = volatile_type(base);
	if (declared_static)
		is_static = 1;
	is_extern = saw_extern;
	for (int pg = -1; !accept(";"); need_progress(&pg)) {
		type = is_typedef ? parse_full_declarator(base, name)
		                  : parse_declarator(base, name);
		if (is_typedef) {
			add_global(name, STYPEDEF, type);
			next_declarator();
			continue;
		}
		if (type->kind == TFUNC) { /* its parameters are not known any more */
			if (!find_global(name)) {
				s = add_global(name, SFUNC, type->base);
				s->is_static = is_static;
			}
			if (token_is("{"))
				compile_error("name the type that this function returns");
			next_declarator();
			continue;
		}
		if (accept("(")) {
			if (parse_function(type, name, is_static))
				return;
			next_declarator();
			continue;
		}
		s = find_global(name);
		if (s)
			s->weak |= saw_weak;
		if (!s) {
			s = add_global(name, SGLOBAL, type);
			s->weak = saw_weak;
			s->is_static = is_static;
			s->value = is_extern;
		} else if (!is_extern) {
			s->value = 0;
			if (type->size)
				s->type = type;
		}
		if (accept("=")) {
			if (s->defined == 1)
				compile_error("redefinition");
			s->weak |= saw_weak;
			if (s->defined)
				init_value(type, s->offset);
			else
				s->offset = define_data_object(&type);
			s->type = type;
			s->defined = 1;
			s->value = 0;
		} else if (!s->value && !s->defined && type->size == 4 &&
		           !is_aggregate(type)) {
			/* A word nobody initialized yet. With a known place it can share
			   the address constant of its neighbours, see gen_place(). */
			data_size = align_up(data_size, 4);
			s->offset = data_size;
			set_data(data_size + 3, 0);
			data_size += 4;
			s->defined = 2;
		}
		next_declarator();
	}
}
