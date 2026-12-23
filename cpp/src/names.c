/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* Symbols, scopes, classes and their layout, decorated names */

struct Scope *global_scope, *cur;
struct Class *all_classes;
int class_count;

struct Scope *new_scope(int kind, struct Scope *up, int size)
{
	struct Scope *s = NEW(Scope);

	s->kind = kind;
	s->up = up;
	s->mask = size - 1;
	s->tab = (struct Sym **)alloc(size * sizeof(struct Sym *));
	return s;
}
void add_use(struct Scope *s, struct Scope *space)
{
	if (!s->use)
		s->use = (struct Scope **)alloc(USING_MAX * sizeof(struct Scope *));
	s->use[s->uses++] = space;
}
unsigned slot_of(struct Scope *s, char *name) { return hash_of(name, length_of(name)) & s->mask; }
struct Sym *new_sym(int kind, char *name, struct Type *type, struct Scope *s)
{
	struct Sym *y = NEW(Sym);

	y->kind = kind;
	y->name = name;
	y->type = type;
	y->scope = s;
	y->line = pos;
	return y;
}
/* in one scope; want: 0 anything, 1 a type, 2 a namespace or type */
struct Sym *find_here(struct Scope *s, char *name, int want)
{
	struct Sym *y, *tag = 0;

	for (y = s->tab[slot_of(s, name)]; y; y = y->next)
		if (y->name == name) {
			if (y->kind == S_FUNC && y->flags & F_HIDDEN && want >= 0)
				continue;
			if (want == 1 && y->kind != S_TYPE && !(y->kind == S_TMPL && y->tmpl->is_class))
				continue;
			if (want == 2 && y->kind != S_TYPE && y->kind != S_SPACE && !(y->kind == S_TMPL && y->tmpl->is_class))
				continue;
			if (y->flags & F_TAG && want <= 0) {
				if (!tag)
					tag = y;
				continue;
			}
			return y;
		}
	return tag;
}
struct Sym *declare(int kind, char *name, struct Type *type, struct Scope *s)
{
	struct Sym *y = new_sym(kind, name, type, s);
	struct Sym **p = &s->tab[slot_of(s, name)];

	y->next = *p;
	*p = y;
	return y;
}
void complete(struct Class *c);
struct Sym *find_in_class(struct Class *c, char *name, int want)
{
	struct Sym *y;
	int i;

	complete(c);
	y = find_here(c->scope, name, want);
	for (i = 0; !y && i < c->base_count; i++)
		y = find_in_class(c->bases[i].cls, name, want);
	return y;
}
struct Sym *find_in_space(struct Scope *s, char *name, int want, int depth)
{
	struct Sym *y = find_here(s, name, want);
	int i;

	for (i = 0; !y && i < s->uses && depth < 6; i++)
		y = find_in_space(s->use[i], name, want, depth + 1);
	return y;
}
struct Sym *lookup_from(struct Scope *s, char *name, int want)
{
	struct Sym *y;

	for (; s; s = s->up) {
		if (s->kind == SC_CLASS && s->up && s->up->kind == SC_TMPL && s->cls->state && !find_here(s, name, want) && (y = find_here(s->up, name, want)))
			return y; /* parameters go before members of the bases */
		if (s->kind == SC_CLASS)
			y = s->cls->state == 0 ? find_here(s, name, want) : find_in_class(s->cls, name, want);
		else
			y = find_in_space(s, name, want, 0);
		if (y)
			return y;
	}
	return 0;
}
struct Sym *lookup(char *name, int want) { return lookup_from(cur, name, want); }
struct Class *new_class(char *name, int key, struct Scope *s)
{
	struct Class *c = NEW(Class);
	struct Type *t = mk(CLASS, 0);

	t->cls = c;
	c->name = name;
	c->key = key;
	c->scope = new_scope(SC_CLASS, s, 16);
	c->scope->cls = c;
	c->number = ++class_count;
	c->vfptr = c->vbptr = -1;
	c->all = all_classes;
	c->pack = 8;
	all_classes = c;
	c->sym = new_sym(S_TYPE, name, t, s);
	c->sym->flags = F_TAG;
	return c;
}
struct Type *type_of_class(struct Class *c) { return c->sym->type; }

/* ---- sizes ---- */
int round_up(int n, int to) { return (n + to - 1) / to * to; }
int size_of(struct Type *t)
{
	switch (t->kind) {
	case BOOL:
	case CHAR:
	case SCHAR:
	case UCHAR:
		return 1;
	case SHORT:
	case USHORT:
	case WCHAR:
		return 2;
	case LLONG:
	case ULLONG:
		return 8;
	case ARRAY:
		if (t->n < 0)
			fail("the size of this array isn't known", "");
		return t->n * size_of(t->to);
	case CLASS:
		complete(t->cls);
		if (t->cls->state != 2)
			fail("this class isn't complete: ", t->cls->name);
		return t->cls->size;
	case REF:
		return size_of(t->to);
	case VOID:
	case FUNC:
		return 1;
	}
	return 4;
}
int align_of(struct Type *t)
{
	if (t->kind == ARRAY)
		return align_of(t->to);
	if (t->kind == CLASS) {
		size_of(t);
		return t->cls->align;
	}
	return t->kind == REF || size_of(t) > 4 ? 4 : size_of(t);
}

/* ---- bases ---- */
struct Path {
	struct Class *virt; /* over this virtual base */
	int offset;         /* from there, or from the start */
	int depth;
};
int find_base(struct Class *d, struct Class *b, struct Path *p)
{
	int i;
	struct Path q, best;
	int found = 0;

	if (d == b) {
		p->virt = 0;
		p->offset = 0;
		p->depth = 0;
		return 1;
	}
	complete(d);
	best.depth = 9999;
	for (i = 0; i < d->base_count; i++)
		if (find_base(d->bases[i].cls, b, &q)) {
			if (!q.virt) {
				if (d->bases[i].virt)
					q.virt = d->bases[i].cls;
				else
					q.offset += d->bases[i].offset;
			}
			q.depth++;
			if (q.depth < best.depth)
				best = q;
			found = 1;
		}
	if (found)
		*p = best;
	return found;
}
int derives(struct Class *d, struct Class *b)
{
	struct Path p;

	return find_base(d, b, &p);
}
int vbase_index(struct Class *c, struct Class *v)
{
	int i;

	for (i = 0; i < c->vbase_count; i++)
		if (c->vbases[i] == v)
			return i;
	fail("not a virtual base", "");
	return 0;
}
/* where a base lies in a complete object */
int base_offset(struct Class *d, struct Path *p) { return p->virt ? d->vbase_at[vbase_index(d, p->virt)] + p->offset : p->offset; }

/* ---- layout, as Microsoft's compiler does it ---- */
void add_vbase(struct Class *c, struct Class *v)
{
	int i;

	for (i = 0; i < c->vbase_count; i++)
		if (c->vbases[i] == v)
			return;
	if (!c->vbases) {
		c->vbases = (struct Class **)alloc(32 * sizeof(struct Class *));
		c->vbase_at = (int *)alloc(32 * sizeof(int));
	}
	if (c->vbase_count >= 32)
		fail("too many virtual bases", "");
	c->vbases[c->vbase_count++] = v;
}
void lay_base(struct Class *c, struct Base *b, int *at)
{
	int align = b->cls->align < c->pack ? b->cls->align : c->pack;

	if (b->cls->empty) {
		b->offset = *at;
		return;
	}
	*at = round_up(*at, align);
	b->offset = *at;
	*at += b->cls->nvsize;
	if (align > c->align)
		c->align = align;
}
struct Sym *overridden(struct Class *c, struct Sym *f)
{
	struct Sym *g;
	int i;

	for (g = find_here(c->scope, f->name, 0); g; g = g->over)
		if (g->kind == S_FUNC && g->flags & F_VIRTUAL && (f->flags & F_DTOR || same_params(f->type, g->type)))
			return g;
	for (i = 0; i < c->base_count; i++) {
		g = overridden(c->bases[i].cls, f);
		if (g)
			return g;
	}
	return 0;
}
void add_slot(struct Class *c, struct Sym *f)
{
	struct Sym **n;
	int i;

	if (!(c->slot_count & 15)) {
		n = (struct Sym **)alloc((c->slot_count + 16) * sizeof(struct Sym *));
		for (i = 0; i < c->slot_count; i++)
			n[i] = c->slots[i];
		c->slots = n;
	}
	c->slots[c->slot_count++] = f;
}
int has_virtual(struct Class *c, struct Sym **fns, int count)
{
	int i;

	for (i = 0; i < count; i++)
		if (fns[i]->vcls == c)
			return 1;
	return 0;
}
char *ctor_key;
void lay_out(struct Class *c, struct Sym **virtuals, int count)
{
	int at = 0, i, k, bits = 0, unit = 0, align, biggest = 0, had = 0;
	struct Sym *f;
	struct Base *b;

	c->align = 1;
	c->empty = 1;
	if (c->pack < 4 && (c->base_count || count || find_here(c->scope, ctor_key, 0)))
		c->pack = 4; /* the SH traps on odd addresses: only plain structures are packed tighter */
	for (i = 0; i < c->base_count; i++)
		if (!c->bases[i].virt && c->bases[i].cls->vfptr >= 0 && !c->primary)
			c->primary = c->bases[i].cls;
	/* new functions get slots in order; Microsoft puts overloads of one name in reverse, which we keep to */
	for (i = 0; i < count; i++) {
		f = virtuals[i];
		struct Sym *g = 0;
		for (k = 0; k < c->base_count && !g; k++)
			g = overridden(c->bases[k].cls, f);
		if (g) {
			f->vcls = g->vcls;
			f->vslot = g->vslot;
		} else
			f->vcls = c;
	}
	if (has_virtual(c, virtuals, count) && !c->primary) {
		c->own_vfptr = 1;
		c->vfptr = 0;
		at = 4;
		c->align = 4 < c->pack ? 4 : c->pack;
		c->empty = 0;
	}
	if (c->primary)
		for (i = 0; i < c->primary->slot_count; i++)
			add_slot(c, c->primary->slots[i]);
	for (i = 0; i < count; i++) {
		f = virtuals[i];
		if (f->vcls == c) {
			f->vslot = c->slot_count;
			add_slot(c, f);
		} else
			for (k = 0; c->primary && k < c->primary->slot_count; k++)
				if (c->slots[k]->vcls == f->vcls && c->slots[k]->vslot == f->vslot)
					c->slots[k] = f;
	}
	for (i = 0; i < count; i++)
		if (virtuals[i]->flags & F_PURE)
			c->abstract = 1;
	/* bases with a table pointer first */
	for (k = 0; k < 2; k++)
		for (i = 0; i < c->base_count; i++) {
			b = &c->bases[i];
			if (b->virt || (b->cls->vfptr >= 0) == k)
				continue;
			lay_base(c, b, &at);
			if (!b->cls->empty)
				c->empty = 0;
			if (b->cls == c->primary && c->vfptr < 0)
				c->vfptr = b->offset + b->cls->vfptr;
			if (b->cls->vbptr >= 0 && c->vbptr < 0) {
				c->vbptr = b->offset + b->cls->vbptr;
				for (had = 0; had < b->cls->vbase_count; had++)
					add_vbase(c, b->cls->vbases[had]);
			}
		}
	for (i = 0; i < c->base_count; i++) {
		b = &c->bases[i];
		for (k = 0; k < b->cls->vbase_count; k++)
			add_vbase(c, b->cls->vbases[k]);
		if (b->virt)
			add_vbase(c, b->cls);
	}
	if (c->vbase_count && c->vbptr < 0) {
		at = round_up(at, 4);
		c->vbptr = at;
		c->own_vbptr = 1;
		at += 4;
		c->align = 4 < c->pack ? 4 : c->pack;
	}
	if (c->vbase_count)
		c->empty = 0;
	for (f = c->fields; f; f = f->order) {
		c->empty = 0;
		align = align_of(f->type) < c->pack ? align_of(f->type) : c->pack;
		if (f->type->kind == REF)
			i = 4;
		else
			i = f->type->kind == ARRAY && f->type->n < 0 ? 0 : size_of(f->type);
		if (f->bits >= 0) {
			/* Microsoft: a new unit for another size of type, or when it is full */
			if (c->key == 'T')
				at = 0;
			else if (!f->bits || !bits || unit != i || bits + f->bits > i * 8 + 1) {
				unit = i;
				bits = 0;
				if (f->bits) {
					at = round_up(at, align) + i;
					bits = 1; /* bits of it in use, plus one */
				}
			}
			f->offset = c->key == 'T' ? 0 : at - i;
			bits += f->bits;
			if (f->name && align > c->align)
				c->align = align;
			if (c->key == 'T' && i > biggest)
				biggest = i;
			continue;
		}
		bits = 0;
		if (c->key == 'T') {
			if (i > biggest)
				biggest = i;
		} else {
			at = round_up(at, align);
			f->offset = at;
			at += i;
		}
		if (align > c->align)
			c->align = align;
	}
	if (c->key == 'T')
		at = biggest;
	c->nvsize = round_up(at, c->align);
	at = c->nvsize;
	for (i = 0; i < c->vbase_count; i++) {
		align = c->vbases[i]->align;
		if (align > c->align)
			c->align = align;
		at = round_up(at, align);
		c->vbase_at[i] = at;
		if (!c->vbases[i]->empty)
			at += c->vbases[i]->nvsize;
	}
	c->size = round_up(at, c->align);
	if (!c->size)
		c->size = c->nvsize = 1;
}

/* the function that a complete object of class d answers with */
struct Sym *final_overrider(struct Class *d, struct Sym *f)
{
	struct Sym *g, *best = 0;
	int i;

	for (g = find_here(d->scope, f->name, 0); g; g = g->over)
		if (g->kind == S_FUNC && g->flags & F_VIRTUAL && (f->flags & F_DTOR || same_params(f->type, g->type)))
			return g;
	for (i = 0; i < d->base_count; i++)
		if (derives(d->bases[i].cls, f->vcls) || d->bases[i].cls == f->vcls) {
			g = final_overrider(d->bases[i].cls, f);
			if (g && (!best || derives(g->scope->cls, best->scope->cls)))
				best = g;
		}
	return best;
}

/* ---- Microsoft's decorated names ---- */
struct Back {
	char *name[10];
	struct Type *type[10];
	int names, types;
};
struct Back *back;
void m_type(struct Buf *b, struct Type *t);
void m_number(struct Buf *b, int n)
{
	char d[12];
	int k = 0;
	unsigned u = n;

	if (n < 0) {
		put(b, '?');
		u = -n;
	}
	if (u && u <= 10) {
		put(b, '0' + u - 1);
		return;
	}
	do
		d[k++] = 'A' + (u & 15);
	while (u >>= 4);
	while (k)
		put(b, d[--k]);
	put(b, '@');
}
void m_word(struct Buf *b, char *s)
{
	int i;

	for (i = 0; i < back->names; i++)
		if (same_text(back->name[i], s)) {
			put(b, '0' + i);
			return;
		}
	if (back->names < 10)
		back->name[back->names++] = s;
	puts_to(b, s);
	put(b, '@');
}
void m_scopes(struct Buf *b, struct Scope *s);
char *decorate(struct Sym *y);
void m_targs(struct Buf *b, struct Targ *a)
{
	for (; a; a = a->next)
		if (a->type) {
			if (a->type->kind == PTR || !a->type->cv)
				m_type(b, a->type);
			else {
				puts_to(b, a->type->cv & CONST ? "$$CB" : "$$CC");
				m_type(b, plain(a->type));
			}
		} else if (a->sym && a->sym->kind != S_VAR && a->sym->kind != S_FUNC) {
			puts_to(b, "$0");
			m_number(b, a->value);
		} else if (a->sym) {
			puts_to(b, "$1");
			puts_to(b, decorate(a->sym));
		} else {
			puts_to(b, "$0");
			m_number(b, a->value);
		}
}
char *m_template(char *name, struct Targ *a)
{
	struct Buf b;
	struct Back *old = back;

	b.p = 0;
	b.n = b.cap = b.temp = 0;
	back = NEW(Back);
	puts_to(&b, "?$");
	m_word(&b, name);
	m_targs(&b, a);
	back = old;
	return text(&b);
}
void m_class(struct Buf *b, struct Class *c)
{
	if (c->targs)
		m_word(b, m_template(c->tmpl->name, c->targs));
	else
		m_word(b, c->name);
	m_scopes(b, c->sym->scope);
}
void m_scopes(struct Buf *b, struct Scope *s)
{
	for (; s; s = s->up)
		if (s->kind == SC_CLASS) {
			m_class(b, s->cls);
			return;
		} else if (s->kind == SC_GLOBAL && s->sym)
			m_word(b, s->sym->name);
}
void m_params(struct Buf *b, struct Type *f)
{
	struct Param *p;
	struct Type *t;
	int i, start;

	if (!f->params && !f->variadic) {
		put(b, 'X');
		return;
	}
	for (p = f->params; p; p = p->next) {
		t = p->type->kind == REF ? p->type : plain(p->type);
		for (i = 0; i < back->types; i++)
			if (same(back->type[i], t))
				break;
		if (i < back->types) {
			put(b, '0' + i);
			continue;
		}
		start = b->n;
		m_type(b, t);
		if (b->n - start > 1 && back->types < 10)
			back->type[back->types++] = t;
	}
	put(b, f->variadic ? 'Z' : '@');
}
void m_function(struct Buf *b, struct Type *f, int no_result)
{
	put(b, calling);
	if (no_result)
		put(b, '@');
	else {
		if (f->to->kind == CLASS || f->to->kind == ENUM) {
			put(b, '?');
			put(b, 'A' + f->to->cv);
		}
		m_type(b, f->to);
	}
	m_params(b, f);
	put(b, 'Z');
}
void m_type(struct Buf *b, struct Type *t)
{
	switch (t->kind) {
	case BOOL:
		puts_to(b, "_N");
		return;
	case WCHAR:
		put(b, 'G'); /* an unsigned short, in Microsoft's compiler up to 6.0 */
		return;
	case LLONG:
		puts_to(b, "_J");
		return;
	case ULLONG:
		puts_to(b, "_K");
		return;
	case PTR:
	case REF:
		put(b, t->kind == REF ? 'A' : 'P' + (t->n == 1 ? CONST : t->cv)); /* 1: declared as an array */
		t = t->to;
		if (t->kind == FUNC) {
			put(b, '6');
			m_function(b, t, 0);
			return;
		}
		put(b, 'A' + (t->kind == ARRAY ? t->to->cv : t->cv));
		if (t->kind == ARRAY) {
			struct Type *e = t;
			int n = 0;
			for (; e->kind == ARRAY; e = e->to)
				n++;
			put(b, 'Y');
			m_number(b, n);
			for (; t->kind == ARRAY; t = t->to)
				m_number(b, t->n);
		}
		m_type(b, t);
		return;
	case ARRAY:
		put(b, 'P' + CONST);
		put(b, 'A' + t->to->cv);
		m_type(b, t->to);
		return;
	case CLASS:
		put(b, t->cls->key);
		m_class(b, t->cls);
		put(b, '@');
		return;
	case ENUM:
		puts_to(b, "W4");
		m_word(b, t->sym->name);
		m_scopes(b, t->sym->scope);
		put(b, '@');
		return;
	case MEMPTR:
		put(b, 'P' + t->cv);
		if (t->to->kind == FUNC) {
			put(b, '8');
			m_class(b, t->cls);
			put(b, '@');
			put(b, 'A' + t->to->cv);
			m_function(b, t->to, 0);
		} else {
			put(b, 'Q' + t->to->cv);
			m_class(b, t->cls);
			put(b, '@');
			m_type(b, t->to);
		}
		return;
	case FUNC:
		puts_to(b, "$$A6");
		m_function(b, t, 0);
		return;
	}
	if (t->kind < ENUM)
		put(b, "X?DCEFG?HIJK??MNO"[t->kind]);
	else
		fail("this type depends on a template parameter", "");
}
/* op, one operand, two operands or both */
char *op_names[] = {"new",  "2", "delete", "3", "=",  "4", ">>", "5", "<<", "6", "!",  "7",  "==", "8",  "!=", "9",  "[]", "A",
                    "->",   "C", "*",      "D", "++", "E", "--", "F", "-",  "G", "+",  "H",  "&",  "I",  "->*", "J", "/",  "K",
                    "%",    "L", "<",      "M", "<=", "N", ">",  "O", ">=", "P", ",",  "Q",  "()", "R",  "~",  "S",  "^",  "T",
                    "|",    "U", "&&",     "V", "||", "W", "*=", "X", "+=", "Y", "-=", "Z",  "/=", "_0", "%=", "_1", ">>=", "_2",
                    "<<=",  "_3", "&=",    "_4", "|=", "_5", "^=", "_6", "new[]", "_U", "delete[]", "_V", 0};
char *decorate_as(struct Sym *y, char *special)
{
	struct Buf b;
	struct Back *old = back;
	struct Class *c = y->scope && y->scope->kind == SC_CLASS ? y->scope->cls : 0;
	char *n = y->name;
	int i, fl = y->flags;

	b.p = 0;
	b.n = b.cap = b.temp = 0;
	back = NEW(Back);
	put(&b, '?');
	if (special)
		puts_to(&b, special);
	else if (fl & F_CTOR)
		puts_to(&b, "?0");
	else if (fl & F_DTOR)
		puts_to(&b, "?1");
	else if (fl & F_CONV)
		puts_to(&b, "?B");
	else if (y->kind == S_FUNC && begins(n, "operator") && !is_letter(n[8]) && !is_digit(n[8])) {
		n += n[8] == ' ' ? 9 : 8;
		for (i = 0; op_names[i]; i += 2)
			if (same_text(op_names[i], n))
				break;
		if (!op_names[i])
			fail("operator without a decorated name: ", n);
		put(&b, '?');
		puts_to(&b, op_names[i + 1]);
	} else if (y->targs)
		m_word(&b, m_template(n, y->targs));
	else
		m_word(&b, n);
	m_scopes(&b, y->scope);
	put(&b, '@');
	if (y->kind == S_FUNC) {
		if (c) {
			i = (y->access == PRIVATE ? 'A' : y->access == PROTECTED ? 'I' : 'Q') + (fl & F_STATIC ? 2 : fl & F_VIRTUAL ? 4 : 0);
			put(&b, i);
			if (!(fl & F_STATIC))
				put(&b, 'A' + y->type->cv);
		} else
			put(&b, 'Y');
		m_function(&b, y->type, fl & (F_CTOR | F_DTOR) && !(special && same_text(special, "?_G")));
	} else {
		put(&b, c ? (y->access == PRIVATE ? '0' : y->access == PROTECTED ? '1' : '2') : '3');
		m_type(&b, y->type->kind == ARRAY ? ptr_to(y->type->to) : y->type->kind == REF ? y->type : plain(y->type));
		if (y->type->kind == MEMPTR) {
			put(&b, 'Q' + y->type->to->cv);
			m_class(&b, y->type->cls);
			put(&b, '@');
		} else
			put(&b, 'A' + (y->type->kind == PTR || y->type->kind == REF || y->type->kind == ARRAY ? y->type->to->cv : y->type->cv));
	}
	back = old;
	return text(&b);
}
char *decorate(struct Sym *y) { return decorate_as(y, 0); }
/* ??_7name@@6B@ and its kind */
char *class_name_as(char *prefix, struct Class *c, char *suffix)
{
	struct Buf b;
	struct Back *old = back;

	b.p = 0;
	b.n = b.cap = b.temp = 0;
	back = NEW(Back);
	puts_to(&b, prefix);
	m_class(&b, c);
	put(&b, '@');
	puts_to(&b, suffix);
	back = old;
	return text(&b);
}

/* names that C accepts */
char *quoted(char *s) { return plain_names ? 0 : join3("`", s, "`"); }
char *tidy(char *s)
{
	struct Buf b;

	b.p = 0;
	b.n = b.cap = b.temp = 0;
	for (; *s; s++)
		if (is_letter(*s) || is_digit(*s))
			put(&b, *s);
		else if (*s == '?')
			puts_to(&b, "Q_");
		else if (*s == '@')
			puts_to(&b, "Z_");
		else
			puts_to(&b, "_s");
	return text(&b);
}
char *c_name(char *decorated)
{
	int n = length_of(decorated);

	if (n > 240) { /* as Microsoft's compiler, which stops at 247: here the rest is hashed */
		unsigned h = hash_of(decorated, n);
		decorated = join3(intern_n(decorated, 220), "@@", number(h & 0x7fffffff));
	}
	return plain_names ? join("m_", tidy(decorated)) : quoted(decorated);
}
char *symbol_name(struct Sym *y)
{
	if (y->cname)
		return y->cname;
	if (y->flags & F_LOCAL || y->kind == S_FIELD)
		y->cname = y->name;
	else if (y->flags & F_C || (y->kind == S_FUNC && y->scope == global_scope && same_text(y->name, "main")) ||
	         (y->kind == S_VAR && y->scope == global_scope))
		y->cname = y->name; /* Microsoft leaves main alone, and we also leave plain variables alone */
	else
		y->cname = c_name(decorate(y));
	if (y->kind == S_VAR && y->scope == global_scope && !(y->flags & (F_C | F_LOCAL)))
		y->cname = c_name(decorate(y));
	return y->cname;
}
