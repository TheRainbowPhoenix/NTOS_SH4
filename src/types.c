/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* Types and names. Locals grow down, globals up. */

struct Type *new_type(int kind, int size, struct Type *base)
{
	struct Type *t;

	if (type_count + local_types >= TYPE_MAX)
		compile_error("too many types");
	if (in_function)
		t = &types[TYPE_MAX - ++local_types];
	else
		t = &types[type_count++];
	t->kind = kind;
	t->size = size;
	t->align = size ? size : 1;
	t->base = base;
	t->uns = 0;
	t->vol = 0;
	t->members = 0;
	return t;
}

struct Type *pointer_to(struct Type *base)
{
	return new_type(TPTR, 4, base);
}

struct Type *array_of(struct Type *base, int count)
{
	struct Type *t = new_type(TARR, count * base->size, base);

	t->align = base->align;
	return t;
}

/* the same type with every access kept */
struct Type *volatile_type(struct Type *type)
{
	struct Type *t;

	if (type->vol || type->kind == TVOID || type->kind == TFUNC)
		return type;
	t = new_type(type->kind, type->size, type->base);
	t->align = type->align;
	t->uns = type->uns;
	t->members = type->members;
	t->vol = 1;
	if (type->kind == TARR)
		t->base = volatile_type(type->base);
	return t;
}

int is_aggregate(struct Type *t)
{
	return t->kind == TARR || t->kind == TSTRUCT || t->kind == TLONG;
}

/* the same type at a less convenient address */
struct Type *realigned_type(struct Type *type, int align)
{
	struct Type *t = new_type(type->kind, type->size, type->base);

	t->align = align;
	t->uns = type->uns;
	t->vol = type->vol;
	t->members = type->members;
	if (type->kind == TARR && type->base->align > align)
		t->base = realigned_type(type->base, align);
	return t;
}

int dots_seen;
struct Type *function_type(struct Type *result)
{
	struct Type *t = new_type(TFUNC, 4, result);

	t->abi = abi_now;
	t->uns = dots_seen; /* named parameters before "..." */
	dots_seen = 0;
	return t;
}

void clear_symbol(struct Sym *s, int kind, struct Type *type)
{
	s->kind = kind;
	s->type = type;
	s->next = 0;
	s->offset = 0;
	s->vreg = 0;
	s->uses = 0;
	s->address_taken = 0;
	s->value = 0;
	s->body = 0;
	s->params = 0;
	s->locals = 0;
	s->next_local = 0;
	s->chain = 0;
	s->section = REL_SYMBOL;
	s->is_static = 0;
	s->defined = 0;
	s->index = 0;
	s->sig = 0;
	s->abi = abi_now;
	s->place = 0;
}

struct Sym *new_global_symbol(char *name, int kind, struct Type *type)
{
	struct Sym *s;

	if (symbol_count + local_symbols >= SYMBOL_MAX)
		compile_error("too many symbols");
	s = &symbols[symbol_count++];
	s->name = intern_string(name, string_length(name));
	clear_symbol(s, kind, type);
	return s;
}

/* released with the function being compiled (permanent outside one) */
struct Sym *new_symbol(char *name, int kind, struct Type *type)
{
	struct Sym *s;

	if (!in_function)
		return new_global_symbol(name, kind, type);
	if (symbol_count + local_symbols >= SYMBOL_MAX)
		compile_error("too many symbols");
	s = &symbols[SYMBOL_MAX - ++local_symbols];
	s->name = intern_local(name, string_length(name));
	clear_symbol(s, kind, type);
	return s;
}

struct Sym *find_in_list(struct Sym *s, char *name)
{
	int first = name[0];

	while (s) {
		if (s->name[0] == first && string_equal(s->name, name))
			return s;
		s = s->next;
	}
	return 0;
}

struct Sym *global_bucket[HASH_MAX];
struct Sym *find_global(char *name)
{
	struct Sym *s = global_bucket[name_hash(name)];

	while (s && !string_equal(s->name, name))
		s = s->chain;
	return s;
}

struct Sym *find_symbol(char *name)
{
	struct Sym *s = find_in_list(locals, name);

	return s ? s : find_global(name);
}

/* File scope */
struct Sym *add_global(char *name, int kind, struct Type *type)
{
	struct Sym *s = new_global_symbol(name, kind, type);
	int hash = name_hash(name);

	s->chain = global_bucket[hash];
	global_bucket[hash] = s;
	s->next = globals;
	globals = s;
	return s;
}

int align_up(int n, int alignment)
{
	return (n + alignment - 1) & ~(alignment - 1);
}

int is_pointer(struct Type *t)
{
	return t->kind == TPTR || t->kind == TARR;
}

int is_unsigned_type(struct Type *t)
{
	return is_pointer(t) || (t->uns && t->size == 4);
}

void init_types(void)
{
	type_void = new_type(TVOID, 0, 0);
	type_char = new_type(TCHAR, 1, 0);
	type_int = new_type(TINT, 4, 0);
	type_uint = new_type(TINT, 4, 0);
	type_uint->uns = 1;
	type_float = new_type(TFLOAT, 4, 0);
	type_long = new_type(TLONG, 8, 0);
	type_long->align = 4;
	type_ulong = new_type(TLONG, 8, 0);
	type_ulong->align = 4;
	type_ulong->uns = 1;
	type_wide = new_type(TSHORT, 2, 0);
	type_wide->uns = 1;
	type_byte = new_type(TCHAR, 1, 0);
	type_byte->uns = 1;
}
