/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* Declarations and classes */

void parse_class(struct Class *c);
void define_function(struct Sym *f, int at, struct Scope *bind);
void enqueue(struct Sym *f);

struct Type *parse_type_id(void)
{
	struct Specs s;
	struct Decl d;

	parse_specs(&s, 0);
	return parse_declarator(s.type, &d, 1);
}
/* behind ( something that begins like a type but may be T(x) + 1 */
struct Type *parse_type_id_or_not(void)
{
	struct Specs s;
	struct Decl d;
	struct Type *t;
	int save = pos;

	parse_specs(&s, 0);
	if (is("(") && !is_at(pos + 1, "*") && !is_at(pos + 1, "&") && !is_at(pos + 1, ")")) {
		next();
		if (!type_starts() && !(toks[pos].kind == T_ID && is_at(pos + 1, "::"))) {
			pos = save;
			return 0;
		}
		pos--;
	}
	d.bad = 0;
	t = parse_declarator(s.type, &d, 3);
	if (d.bad) {
		pos = save;
		return 0;
	}
	return t;
}
void skip_attribute(void)
{
	next();
	if (is("("))
		skip_balanced();
}
/* A::A(  A::~A(  A::operator x: a function without a type in front */
int is_special_name(struct Class *in)
{
	int save = pos, r = 0;
	char *last = 0;

	if (in && tok() == in->name && is_at(pos + 1, "("))
		return !is_at(pos + 2, "*") || is_at(pos + 3, "this");
	if (is("~") || is("operator"))
		return 1;
	if (is("::"))
		pos++;
	while (toks[pos].kind == T_ID && !toks[pos].key) {
		last = tok();
		pos++;
		if (is("<")) {
			struct Sym *y = lookup(last, 0);
			if (!y || (y->kind != S_TMPL && !(y->kind == S_TYPE && is_class(y->type) && y->type->cls->tmpl)))
				break;
			skip_angles();
		}
		if (!is("::"))
			break;
		pos++;
		if (is("~") || is("operator") || (tok() == last && (is_at(pos + 1, "(") || is_at(pos + 1, "<")))) {
			r = 1;
			break;
		}
	}
	pos = save;
	half = 0;
	return r;
}
struct Type *parse_enum(void)
{
	struct Sym *y = 0, *c;
	struct Type *t;
	char *name = 0;
	int n = 0;
	struct Scope *s = cur;

	while (is("__declspec"))
		skip_attribute();
	if (toks[pos].kind == T_ID && !is("{")) {
		if (is_at(pos + 1, "::")) {
			struct Qn q;
			parse_name(&q, 1);
			if (!q.type)
				fail("unknown enum ", q.name);
			return q.type;
		}
		name = tok();
		next();
		if (!is("{")) {
			y = lookup(name, 1);
			if (y)
				return y->type;
		}
	}
	while (s->kind == SC_TMPL)
		s = s->up;
	t = mk(ENUM, 0);
	if (name) {
		y = declare(S_TYPE, name, t, s);
		y->flags = F_TAG;
	} else
		y = new_sym(S_TYPE, join("__unnamed", number(++class_count)), t, s);
	t->sym = y;
	if (!accept("{"))
		return t;
	while (!accept("}")) {
		name = tok();
		next();
		if (accept("="))
			n = parse_constant();
		c = declare(S_CONST, name, t, s);
		c->value = n++;
		c->known = 1;
		if (!accept(",") && !is("}"))
			fail("expected , or }", "");
	}
	return t;
}
struct Type *parse_class_spec(struct Specs *sp)
{
	char *word = tok(), *name = 0;
	int key = *word == 'c' ? 'V' : *word == 's' ? 'U' : 'T';
	struct Class *c = 0;
	struct Sym *y;
	struct Scope *s;
	struct Qn q;
	int defines, save;

	next();
	while (is("__declspec") || is("_declspec"))
		skip_attribute();
	while (toks[pos].kind == T_ID && toks[pos + 1].kind == T_ID && !toks[pos + 1].key && (is_at(pos + 2, "{") || is_at(pos + 2, ":"))) {
		if (lookup(tok(), 1))
			break;
		next(); /* an export macro that stayed */
	}
	if (toks[pos].kind == T_ID && !toks[pos].key) {
		save = pos;
		name = tok();
		if (is_at(pos + 1, "::") || is_at(pos + 1, "<")) {
			parse_name(&q, 1);
			if (!q.type)
				fail("unknown class ", q.name);
			if (!is_class(q.type))
				return q.type;
			c = q.type->cls;
			if (is("{") || is(":")) {
				if (c->tmpl && c->state == 0) /* Borland's way to specialize: class A<int> { */
					goto define;
				goto define;
			}
			return q.type;
		}
		next();
		(void)save;
	}
	defines = is("{") || (is(":") && !sp->thread);
	s = cur;
	if (name) {
		y = find_here(s, name, 1);
		if (!defines && (!is(";") || sp->is_friend))
			y = lookup(name, 1);
		if (y && y->kind == S_TMPL)
			y = 0;
		if (y && !is_class(y->type)) {
			if (is_depend(y->type) || !defines)
				return y->type;
			y = 0;
		}
		if (y && (!defines || y->type->cls->state == 0))
			c = y->type->cls;
		if (!c && !defines && (!is(";") || sp->is_friend))
			while (s->kind == SC_CLASS || s->kind == SC_TMPL)
				s = s->up;
	}
	if (!c) {
		c = new_class(name ? name : "", key, s);
		if (name) {
			y = declare(S_TYPE, name, type_of_class(c), s);
			y->flags = F_TAG;
		}
		for (; s; s = s->up)
			if (s->kind == SC_BLOCK)
				c->local = 1;
	}
	if (!defines)
		return type_of_class(c);
define:
	c->key = key;
	if (c->state == 2)
		fail("this class is defined twice: ", c->name);
	parse_class(c);
	sp->defined = c;
	return type_of_class(c);
}
void parse_specs(struct Specs *s, int in_class)
{
	int is_long = 0, is_short = 0, is_unsigned = 0, is_signed = 0, base = -1, cv = 0, had = 0;
	struct Type *t = 0;
	struct Qn q;
	char *w;

	s->flags = s->is_typedef = s->is_friend = 0;
	s->given = 1;
	s->defined = 0;
	s->thread = in_class; /* class X : 3 can't happen, but a bit field may follow */
	s->thread = 0;
	for (;; ) {
		w = tok();
		if (half)
			break;
		if (toks[pos].key == K_SPEC) {
			if (is("const") || is("__const"))
				cv |= CONST;
			else if (is("volatile"))
				cv |= VOLATILE;
			else if (is("static"))
				s->flags |= F_STATIC;
			else if (is("extern"))
				s->flags |= F_EXTERN;
			else if (is("inline") || is("__inline") || is("_inline") || is("__forceinline"))
				s->flags |= F_INLINE;
			else if (is("virtual"))
				s->flags |= F_VIRTUAL;
			else if (is("typedef"))
				s->is_typedef = 1;
			else if (is("friend"))
				s->is_friend = 1;
			else if (is("explicit"))
				s->flags |= F_EXPLICIT;
			else if (is("__declspec") || is("_declspec")) {
				if (is_at(pos + 1, "(") && is_at(pos + 2, "selectany"))
					s->flags |= F_WEAK;
				skip_attribute();
				continue;
			}
			next();
			continue;
		}
		if (toks[pos].key == K_BASE && !t) {
			had = 1;
			if (is("long"))
				is_long++;
			else if (is("short"))
				is_short = 1;
			else if (is("unsigned"))
				is_unsigned = 1;
			else if (is("signed"))
				is_signed = 1;
			else if (is("__int64")) {
				base = INT;
				is_long = 2;
			} else
				base = is("void") ? VOID : is("char") || is("__int8") ? CHAR : is("int") || is("__int32") ? INT : is("float") ? FLOAT : is("double") ? DOUBLE
				       : is("bool") ? BOOL : is("__int16") ? SHORT : WCHAR;
			next();
			continue;
		}
		if (t || had)
			break;
		if (toks[pos].key == K_TYPE) {
			if (is("enum")) {
				next();
				t = parse_enum();
			} else if (accept("typename")) {
				parse_name(&q, 1);
				if (!q.type)
					fail("not a type: ", q.name);
				t = q.type;
			} else
				t = parse_class_spec(s);
			continue;
		}
		if ((toks[pos].kind == T_ID && !toks[pos].key) || is("::")) {
			if (is_special_name(in_class ? cur->kind == SC_CLASS ? cur->cls : cur->kind == SC_TMPL && cur->up && cur->up->kind == SC_CLASS ? cur->up->cls : 0 : 0) || !type_starts())
				break;
			parse_name(&q, 0);
			if (!q.type)
				fail("not a type: ", q.name);
			t = q.type;
			continue;
		}
		break;
	}
	if (had) {
		if (base < 0)
			base = INT;
		if (base == CHAR)
			base = is_unsigned ? UCHAR : is_signed ? SCHAR : CHAR;
		else if (base == INT || base == SHORT) {
			base = is_long > 1 ? LLONG : is_long ? LONG : is_short || base == SHORT ? SHORT : INT;
			base += is_unsigned;
		} else if (base == DOUBLE && is_long)
			base = LDOUBLE;
		t = mk(base, 0);
	}
	if (!t) {
		s->given = 0;
		t = mk(INT, 0);
	}
	s->type = cv ? add_cv(t, cv) : t;
}

/* ---- declarators ---- */
int looks_like_params(void) /* at ( */
{
	int save = pos, r;

	next();
	r = is(")") || is("...") || type_starts() || toks[pos].key == K_SPEC;
	if (r && toks[pos].kind == T_ID) { /* T(x) or T(x, y) could also be an object */
		struct Specs s;
		parse_specs(&s, 0);
		if (is("(")) {
			next();
			if (accept("*")) {
				while (accept("const") || accept("*"))
					;
				if (toks[pos].kind == T_ID)
					next();
				r = is("[") || is("(") || (is(")") && (is_at(pos + 1, "(") || is_at(pos + 1, "[")));
			} else if (is("&") || is(")") || is("...") || toks[pos].key == K_SPEC)
				;
			else if (toks[pos].kind == T_ID && is_at(pos + 1, "::")) {
				while (toks[pos].kind == T_ID && is_at(pos + 1, "::"))
					pos += 2;
				r = is("*");
			} else if (is("(") || is("::") || toks[pos].kind != T_ID)
				r = 0;
			else if (type_starts()) {
				pos--;
				skip_balanced();
				r = is(")") || is(",");
			} else
				r = is_at(pos + 1, "[") || (is_at(pos + 1, ")") && !is_at(pos + 2, "."));
			if (r && toks[pos].kind == T_ID && is_at(pos + 1, ")") && is_at(pos + 2, ",")) {
				pos += 3;
				r = is("...") || type_starts();
			}
		} else if (is("::") || is("."))
			r = 0;
	}
	pos = save;
	return r;
}
struct Type *parse_params(struct Type *to)
{
	struct Type *f = mk(FUNC, to), *t;
	struct Param **last = &f->params, *p;
	struct Specs s;
	struct Decl d;
	int depth;

	expect("(");
	if (is("void") && is_at(pos + 1, ")"))
		next();
	while (!accept(")")) {
		if (accept("...")) {
			f->variadic = 1;
			expect(")");
			break;
		}
		parse_specs(&s, 0);
		if (!s.given)
			fail("a type is expected", "");
		t = parse_declarator(s.type, &d, 1);
		p = NEW(Param);
		if (t->kind == ARRAY) {
			struct Type *a = NEW(Type);
			*a = *ptr_to(t->to);
			a->n = 1;
			t = a;
		}
		p->type = t->kind == FUNC ? ptr_to(t) : t;
		p->name = d.q.name;
		if (accept("=")) {
			p->def = pos;
			for (depth = 0; depth || (!is(",") && !is(")"));) {
				if (is("(") || is("[") || is("{")) {
					skip_balanced();
					continue;
				}
				if (toks[pos].kind == T_ID && is_at(pos + 1, "<")) {
					struct Sym *y = lookup(tok(), 0);
					if (y && (y->kind == S_TMPL || (y->kind == S_TYPE && is_class(y->type) && y->type->cls->tmpl))) {
						next();
						skip_angles();
						half = 0;
						continue;
					}
				}
				if (toks[pos].kind == T_END)
					fail("a default value never ends", "");
				next();
			}
		}
		*last = p;
		last = &p->next;
		if (!accept(",") && !is(")") && !is("..."))
			fail("expected , or ) in the parameters", "");
	}
	for (;;) {
		if (accept("const") || accept("__const"))
			f->cv |= CONST;
		else if (accept("volatile"))
			f->cv |= VOLATILE;
		else if (is("throw"))
			skip_attribute();
		else
			break;
	}
	return f;
}
struct Type *parse_suffix(struct Type *t, int kind)
{
	struct Type *a;
	struct Ex *e;
	int n;
	struct Sym *dep = 0;

	if (is("[")) {
		next();
		n = -1;
		if (!is("]")) {
			if (toks[pos].kind == T_ID && is_at(pos + 1, "]")) {
				dep = lookup(tok(), 0);
				if (dep && dep->kind == S_CONST && !dep->known)
					next();
				else
					dep = 0;
			}
			if (!dep) {
				e = parse_expr();
				if (!e->known) {
					if (kind == 4)
						n = 0;
					else
						fail("the size of an array must be a constant", "");
				} else
					n = e->value;
			}
		}
		expect("]");
		t = parse_suffix(t, kind);
		a = mk(ARRAY, t);
		a->n = n;
		a->sym = dep;
		return a;
	}
	if (is("(") && (kind == 1 || looks_like_params()))
		return parse_params(t); /* a function returns no array */
	return t;
}
/* kind 0: a name is wanted, 1: may be missing, 2: arrays only, 3: in ( ) of a cast */
struct Type *parse_declarator(struct Type *t, struct Decl *d, int kind)
{
	int inner = 0, after, save;
	struct Scope *old = cur, *s;

	d->q.name = 0;
	d->q.sym = 0;
	d->q.in = 0;
	d->q.special = 0;
	d->q.exact = 0;
	d->q.has_targs = 0;
	d->q.targs = 0;
	d->line = pos;
	if (kind == 2)
		return parse_suffix(t, 0);
	for (;;) {
		if (accept("*"))
			t = ptr_to(t);
		else if (accept("&"))
			t = ref_to(t);
		else if (is("const") || is("volatile") || is("__const")) {
			t = add_cv(t, is("volatile") ? VOLATILE : CONST);
			next();
		} else if (is("__declspec"))
			skip_attribute();
		else if (toks[pos].kind == T_ID && !toks[pos].key && (is_at(pos + 1, "::") || is_at(pos + 1, "<"))) {
			struct Qn q;
			struct Type *m;
			save = pos;
			after = 0;
			while (toks[pos].kind == T_ID) {
				next();
				if (is("<")) {
					struct Sym *y = lookup(toks[pos - 1].s, 0);
					if (!y || (y->kind != S_TMPL && y->kind != S_TYPE))
						break;
					skip_angles();
				}
				if (!accept("::"))
					break;
				if (is("*")) {
					after = 1;
					break;
				}
			}
			pos = save;
			half = 0;
			if (!after)
				break;
			parse_name(&q, 2);
			expect("::");
			expect("*");
			m = mk(MEMPTR, t);
			if (q.type && is_class(q.type))
				m->cls = q.type->cls;
			else if (q.type && q.type->kind == TPARAM)
				m->sym = q.type->sym;
			else
				fail("not a class: ", q.name);
			t = m;
		} else
			break;
	}
	if (is("(")) {
		save = pos;
		next();
		if (kind == 0 || is("*") || is("&") || (toks[pos].kind == T_ID && !type_starts() && !is("const")) || is("(") ||
		    (toks[pos].kind == T_ID && is_at(pos + 1, "::")))
			inner = pos;
		if (inner && kind && toks[pos].kind == T_ID && !toks[pos].key && is_at(pos + 1, "::")) { /* (A::*f)() or a parameter */
			while (toks[pos].kind == T_ID && is_at(pos + 1, "::"))
				pos += 2;
			if (!is("*"))
				inner = 0;
		}
		pos = save;
	}
	if (inner) {
		skip_balanced();
		t = parse_suffix(t, kind);
		after = pos;
		pos = inner;
		t = parse_declarator(t, d, kind);
		if (!is(")")) {
			if (kind == 3) {
				d->bad = 1;
				return t;
			}
			fail("expected )", "");
		}
		pos = after;
		cur = old;
		return t;
	}
	if ((toks[pos].kind == T_ID && !toks[pos].key) || is("::") || is("~") || is("operator")) {
		if (kind == 3) {
			d->bad = 1;
			return t;
		}
		if (toks[pos].kind == T_ID && !is("operator") && !is_at(pos + 1, "::") && !is_at(pos + 1, "<")) {
			d->q.name = tok();
			next();
		} else if (toks[pos].kind == T_ID && !is("operator") && is_at(pos + 1, "<")) {
			struct Sym *y = lookup(tok(), 0);
			if (y && (y->kind == S_TMPL || y->kind == S_TYPE))
				parse_name(&d->q, 0);
			else {
				d->q.name = tok();
				next();
			}
		} else
			parse_name(&d->q, 0);
	} else if (toks[pos].kind == T_ID && toks[pos].key == K_BASE && is("__wchar_t"))
		next();
	else if (!kind && !is(":"))
		fail("a name is expected", "");
	if (d->q.in && d->q.in->kind == SC_CLASS) { /* the parameters know the names of the class */
		s = NEW(Scope);
		*s = *d->q.in;
		if (s->kind == SC_CLASS && !(s->cls->tmpl && s->cls->targs))
			s->up = d->q.in->up;
		cur = s;
		if (old->kind == SC_TMPL) {
			s->up = NEW(Scope);
			*s->up = *old;
			s->up->up = d->q.in->up;
		}
		t = parse_suffix(t, kind);
		cur = old;
		return t;
	}
	if (d->q.in && d->q.in->kind == SC_GLOBAL && d->q.in != global_scope)
		cur = d->q.in;
	t = parse_suffix(t, kind);
	cur = old;
	return t;
}

/* ---- functions ---- */
int is_unnamed_space(struct Scope *s)
{
	for (; s; s = s->up)
		if (s->kind == SC_GLOBAL && s->sym && s->sym->flags & F_STATIC)
			return 1;
	return 0;
}
struct Sym *declare_function(struct Scope *s, struct Decl *d, int flags, int access)
{
	char *name = d->q.name;
	struct Sym *f, *first, *g;
	struct Param *p, *q;

	if (d->q.special == F_CTOR)
		name = ctor_key;
	flags |= d->q.special;
	if (same_text(name, "operator="))
		name = assign_key;
	if (s->kind != SC_CLASS && (begins(name, "operator new") || begins(name, "operator delete")))
		s = global_scope;
	first = find_here(s, name, -1);
	if (first && first->kind != S_FUNC && first->kind != S_TMPL)
		first = 0;
	for (f = first; f; f = f->over)
		if (f->kind == S_FUNC && !(f->flags & F_IMPLICIT) && same_params(f->type, d->type) && (!(flags & F_CONV) || same(f->type->to, d->type->to)))
			break;
	if (!f && flags & F_C)
		for (f = first; f; f = f->over) /* extern "C": one of the name */
			if (f->kind == S_FUNC && f->flags & F_C)
				break;
	if (f) {
		for (p = d->type->params, q = f->defs; p; p = p->next) {
			if (q && q->def && !p->def)
				p->def = q->def;
			if (q)
				q = q->next;
		}
		f->defs = d->type->params;
		f->flags &= ~F_BUILTIN;
		if (d->type->params || !f->type->params)
			f->type = d->type;
		if (!(f->flags & F_C) || flags & F_INLINE)
			f->flags |= flags & (F_INLINE | F_STATIC);
		return f;
	}
	f = declare(S_FUNC, name, d->type, s);
	f->flags = flags & ~F_EXTERN;
	f->access = access;
	f->defs = d->type->params;
	f->bind = cur;
	if (is_unnamed_space(s))
		f->flags |= F_STATIC;
	/* the chain goes through all of them, newest first */
	for (g = f->next; g; g = g->next)
		if (g->name == name && (g->kind == S_FUNC || g->kind == S_TMPL)) {
			f->over = g;
			break;
		}
	return f;
}
/* behind the declarator: { or : or try */
int is_body(void) { return is("{") || is(":") || is("try"); }
void skip_body(void)
{
	accept("try");
	if (accept(":"))
		while (!is("{")) {
			if (is("("))
				skip_balanced();
			else if (is("<"))
				skip_angles();
			else
				next();
			if (toks[pos].kind == T_END)
				fail("the body is missing", "");
		}
	skip_balanced();
	while (is("catch")) {
		next();
		skip_balanced();
		skip_balanced();
	}
}
void define_function(struct Sym *f, int at, struct Scope *bind)
{
	if (f->flags & F_DEFINED)
		fail("this function is defined twice: ", f->name);
	f->flags |= F_DEFINED;
	f->body = at;
	f->bind = bind;
	if (f->used) /* by the initializer of an earlier object */
		enqueue(f);
}

/* ---- classes ---- */
#define VIRTUALS_MAX 512
struct Sym *virtuals[VIRTUALS_MAX];
int virtual_count;
void add_field(struct Class *c, struct Sym *f)
{
	if (c->last_field)
		c->last_field->order = f;
	else
		c->fields = f;
	c->last_field = f;
}
struct Sym *inside(struct Sym *f, struct Sym *holder)
{
	struct Sym *h;

	if (!f)
		return holder;
	h = NEW(Sym);
	*h = *f;
	h->outer = inside(f->outer, holder);
	return h;
}
/* the members of an unnamed union are names of the outer class */
void lift_members(struct Class *c, struct Class *inner, struct Sym *holder)
{
	struct Sym *f, *g;

	for (f = inner->fields; f; f = f->order)
		if (f->name && f->name[0] != '?') {
			g = declare(S_FIELD, f->name, f->type, c->scope);
			g->outer = holder;
			g->cname = f->cname;
			g->bits = f->bits;
			g->offset = f->offset;
			if (f->outer) {
				g->outer = inside(f->outer, holder);
			}
		}
	for (int i = 0; i <= inner->scope->mask; i++)
		for (f = inner->scope->tab[i]; f; f = f->next)
			if (f->kind == S_FIELD && f->outer && !find_here(c->scope, f->name, 0)) {
				g = declare(S_FIELD, f->name, f->type, c->scope);
				g->outer = inside(f->outer, holder);
				g->cname = f->cname;
				g->bits = f->bits;
			}
}
void read_template(int access);
void using_declaration(void);
void add_virtual(struct Class *c, struct Sym *f, int from)
{
	int i, k;

	if (virtual_count >= VIRTUALS_MAX)
		fail("too many virtual functions", "");
	/* overloads stand together, the newest first, as Microsoft has them */
	for (i = from; i < virtual_count; i++)
		if (virtuals[i]->name == f->name)
			break;
	for (k = virtual_count++; k > i; k--)
		virtuals[k] = virtuals[k - 1];
	virtuals[i] = f;
	(void)c;
}
void member(struct Class *c, int access, int from)
{
	struct Specs s;
	struct Decl d;
	struct Type *t;
	struct Sym *f;
	struct Sym probe;
	int start;

	if (accept(";"))
		return;
	if (accept("template")) {
		read_template(access);
		return;
	}
	if (is("using")) {
		using_declaration();
		return;
	}
	if ((is("__asm") || is("asm")) && is_at(pos + 1, "{"))
		fail("no x86 code, please", "");
	parse_specs(&s, 1);
	if (s.is_friend) {
		if (accept(";"))
			return;
		if (!s.given && is("::"))
			;
		do {
			struct Scope *space = space_of(c->sym->scope), *old = cur;
			d.type = parse_declarator(s.type, &d, 0);
			if (d.type->kind != FUNC) {
				if (is(";"))
					break;
				fail("friend what?", "");
			}
			if (d.q.in) {
				if (is_body())
					skip_body();
				continue;
			}
			f = declare_function(space, &d, s.flags & ~(F_VIRTUAL), PUBLIC);
			if (c->tmpl && !is_body())
				f->flags |= F_FRIEND;
			if (is_body()) {
				f->flags |= F_INLINE;
				define_function(f, pos, old);
				skip_body();
				return;
			}
		} while (accept(","));
		expect(";");
		return;
	}
	if (is(";")) { /* struct X; or an unnamed union */
		next();
		if (is_class(s.type) && s.defined && (!*s.defined->name)) {
			f = new_sym(S_FIELD, join("?u", number(s.defined->number)), s.type, c->scope);
			f->cname = join("__u", number(s.defined->number));
			f->bits = -1;
			add_field(c, f);
			lift_members(c, s.defined, f);
		}
		return;
	}
	do {
		start = pos;
		t = parse_declarator(s.type, &d, 0);
		d.type = t;
		if (!s.given && (d.q.in || d.q.special == F_CONV) && t->kind != FUNC)
			continue; /* Base::name; gives it back its access, which we don't check */
		if (d.q.special == F_CTOR || (!s.given && d.q.name == c->name && t->kind == FUNC)) {
			d.q.special = F_CTOR;
			t->to = mk(VOID, 0);
		}
		if (d.q.special == F_DTOR)
			t->to = mk(VOID, 0);
		if (d.q.special == F_CONV)
			t->to = d.q.conv;
		if (s.is_typedef) {
			f = declare(S_TYPE, d.q.name, t, c->scope);
			f->access = access;
			if (is_class(t) && !*t->cls->name && s.defined == t->cls)
				t->cls->name = d.q.name;
			continue;
		}
		if (t->kind == FUNC) {
			f = declare_function(c->scope, &d, s.flags, access);
			f->bind = c->scope;
			if (begins(f->name, "operator new") || begins(f->name, "operator delete"))
				f->flags |= F_STATIC;
			if (!(f->flags & (F_STATIC | F_CTOR))) {
				probe = *f;
				if (!(f->flags & F_VIRTUAL)) {
					int i;
					probe.flags |= F_VIRTUAL;
					for (i = 0; i < c->base_count; i++)
						if (overridden(c->bases[i].cls, &probe))
							f->flags |= F_VIRTUAL;
				}
			}
			if (is("=") && is_at(pos + 1, "0")) {
				pos += 2;
				f->flags |= F_PURE;
			}
			if (f->flags & F_VIRTUAL)
				add_virtual(c, f, from);
			if (is_body()) {
				f->flags |= F_INLINE;
				define_function(f, pos, c->scope);
				skip_body();
				accept(";");
				return;
			}
			continue;
		}
		if (s.flags & F_STATIC) {
			f = declare(S_VAR, d.q.name, t, c->scope);
			f->flags = F_STATIC | F_EXTERN;
			f->access = access;
			if (accept("=")) {
				struct Ex *e = parse_assign();
				if (e->known) {
					f->known = 1;
					f->value = e->value;
				}
			}
			continue;
		}
		if (t->kind == VOID)
			fail("a member of type void", "");
		f = d.q.name ? declare(S_FIELD, d.q.name, t, c->scope) : new_sym(S_FIELD, 0, t, c->scope);
		f->access = access;
		f->bits = -1;
		if (accept(":"))
			f->bits = parse_constant();
		if (is_class(t))
			size_of(t);
		add_field(c, f);
	} while (accept(","));
	(void)start;
	expect(";");
}
void parse_class(struct Class *c) /* at : or { */
{
	int access = c->key == 'V' ? PRIVATE : PUBLIC, a, virt, from = virtual_count;
	struct Scope *old = cur;
	struct Base *b;
	struct Qn q;
	struct Sym *y;

	c->state = 1;
	c->pack = pack_at(pos);
	if (accept(":"))
		do {
			a = c->key == 'V' ? PRIVATE : PUBLIC;
			virt = 0;
			for (;;)
				if (accept("virtual"))
					virt = 1;
				else if (accept("public"))
					a = PUBLIC;
				else if (accept("protected"))
					a = PROTECTED;
				else if (accept("private"))
					a = PRIVATE;
				else if (accept("typename"))
					;
				else
					break;
			parse_name(&q, 1);
			if (!q.type || !is_class(q.type))
				fail("not a class: ", q.type ? type_text(q.type) : q.name);
			complete(q.type->cls);
			if (q.type->cls->state != 2)
				fail("this base isn't defined yet: ", q.name);
			if (c->base_count >= BASES_MAX)
				fail("too many bases", "");
			b = &c->bases[c->base_count++];
			b->cls = q.type->cls;
			b->virt = virt;
			b->access = a;
		} while (accept(","));
	if (*c->name) {
		y = declare(S_TYPE, c->name, type_of_class(c), c->scope);
		y->flags = F_TAG;
	}
	cur = c->scope;
	expect("{");
	while (!accept("}")) {
		if (is("public") || is("protected") || is("private")) {
			access = is("public") ? PUBLIC : is("private") ? PRIVATE : PROTECTED;
			next();
			if (toks[pos].kind == T_ID && is_at(pos + 1, ":")) /* signals: of other people's tools */
				next();
			expect(":");
			continue;
		}
		if (is("__published")) {
			next();
			expect(":");
			access = PUBLIC;
			continue;
		}
		member(c, access, from);
	}
	lay_out(c, virtuals + from, virtual_count - from);
	virtual_count = from;
	c->state = 2;
	c->order = ++class_order;
	cur = old;
}
void complete(struct Class *c)
{
	struct Context x;

	if (c->state || !c->tmpl)
		return;
	if (!c->body) {
		if (!c->tmpl->start && !c->tmpl->specs)
			return;
		choose_body(c);
	}
	enter(&x, c->body, c->scope->up, type_text(type_of_class(c)));
	fn = 0;
	fn_class = 0;
	parse_class(c);
	leave();
}

/* ---- templates ---- */
struct Sym *read_params(void) /* < class T, int n = 3 > */
{
	struct Sym *first = 0, **last = &first, *p;
	struct Specs s;
	struct Decl d;
	struct Type *t;
	int n = 0, depth;

	expect("<");
	while (!accept_greater()) {
		p = NEW(Sym);
		if (is("template")) {
			next();
			p->tmpl = NEW(Tmpl);
			p->tmpl->params = read_params();
			p->tmpl->is_class = 1;
			p->tmpl->flags = 1;
			expect("class");
			p->kind = S_TYPE;
			p->type = mk(TPARAM, 0);
			p->type->sym = p;
			goto name;
		}
		if ((is("class") || is("typename")) && (is_at(pos + 1, ",") || is_at(pos + 1, ">") || is_at(pos + 1, "=") || is_at(pos + 2, ",") || is_at(pos + 2, ">") || is_at(pos + 2, "=") || is_at(pos + 2, ">>"))) {
			next();
			p->kind = S_TYPE;
			p->flags = F_TAG;
			p->type = mk(TPARAM, 0);
			p->type->sym = p;
name:
			if (toks[pos].kind == T_ID && !toks[pos].key) {
				p->name = tok();
				next();
			}
		} else {
			parse_specs(&s, 0);
			t = parse_declarator(s.type, &d, 1);
			p->kind = S_CONST;
			p->type = t;
			p->name = d.q.name;
			p->number = n;
		}
		p->value = n++;
		p->scope = cur;
		if (p->name) { /* later ones may use it */
			struct Sym *y = NEW(Sym);
			*y = *p;
			y->next = cur->tab[slot_of(cur, p->name)];
			cur->tab[slot_of(cur, p->name)] = y;
			y->order = 0;
			if (p->type->kind == TPARAM)
				y->type->sym = p;
		}
		if (accept("=")) {
			p->body = pos;
			for (depth = 0; depth || (!is(",") && !is(">") && !is(">>"));) {
				if (is("(")) {
					skip_balanced();
					continue;
				}
				if (toks[pos].kind == T_ID && is_at(pos + 1, "<")) {
					next();
					skip_angles();
					continue;
				}
				next();
			}
		}
		*last = p;
		last = &p->order;
		if (!accept(",") && !is(">") && !is(">>"))
			fail("expected , or >", "");
	}
	return first;
}
/* where the thing declared here ends */
void skip_declaration(void)
{
	while (!is(";")) {
		if (is("{")) {
			skip_balanced();
			while (is("catch")) {
				next();
				skip_balanced();
				skip_balanced();
			}
			if (is(";"))
				break;
			return;
		}
		if (is("(") || is("["))
			skip_balanced();
		else if (is(":") && 0)
			next();
		else
			next();
		if (toks[pos].kind == T_END)
			fail("a template never ends", "");
	}
	next();
}
void skip_class_template(void)
{
	while (!is("{") && !is(";"))
		next();
	if (is("{"))
		skip_balanced();
	expect(";");
}
struct Sym *make_function(struct Sym *ts, struct Targ *a)
{
	struct Tmpl *t = ts->tmpl;
	struct Sym *f;
	struct Context x;
	struct Specs s;
	struct Decl d;
	struct Scope *b;

	for (f = t->functions; f; f = f->later)
		if (same_targs(f->targs, a))
			return f;
	b = bind_params(t->params, a, t->scope);
	enter(&x, t->start, b, t->name);
	parse_specs(&s, ts->flags & F_CTOR || (t->scope->kind == SC_CLASS));
	d.type = parse_declarator(s.type, &d, 0);
	if (ts->flags & F_CTOR)
		d.type->to = mk(VOID, 0);
	f = new_sym(S_FUNC, ts->name, d.type, t->scope);
	f->flags = (s.flags & F_STATIC) | F_INLINE | (ts->flags & (F_CTOR | F_CONV | F_EXPLICIT));
	f->access = ts->access;
	f->defs = d.type->params;
	f->targs = a;
	f->tmpl = t;
	f->bind = b;
	f->later = t->functions;
	t->functions = f;
	if (is_body()) {
		f->body = pos;
		f->flags |= F_DEFINED;
	}
	leave();
	return f;
}
/* A<T>::b behind template<...>; the pattern of A's arguments and the name of the member */
int outside_member(struct Tmpl **t, struct Targ **args, char **name)
{
	int save = pos, r = 0;
	struct Sym *y;
	struct Scope *in = 0;

	*t = 0;
	while (!is(";") && !is("{") && !is("(") && toks[pos].kind != T_END) {
		if (is("operator"))
			break;
		if (toks[pos].kind == T_ID && !toks[pos].key && is_at(pos + 1, "::")) { /* space::A<T>::b */
			y = in ? find_member(in, tok(), 2) : lookup(tok(), 2);
			in = y && y->kind == S_SPACE ? scope_of_sym(y) : 0;
			pos += in ? 2 : 1;
			if (in)
				continue;
		}
		if (toks[pos].kind == T_ID && !toks[pos].key && (is_at(pos + 1, "<"))) {
			y = in ? find_member(in, tok(), 0) : lookup(tok(), 0);
			in = 0;
			if (y && y->kind == S_TMPL && y->tmpl->is_class) {
				int at = pos + 1;
				next();
				skip_angles();
				if (is("::") && !is_at(pos + 1, "*")) {
					int end = pos;
					pos = at;
					half = 0;
					*args = parse_targs(y->tmpl);
					pos = end;
					half = 0;
					*t = y->tmpl;
					next();
					accept("template");
					while (toks[pos].kind == T_ID && !toks[pos].key && is_at(pos + 1, "::"))
						pos += 2;
					if (is("~"))
						*name = dtor_key;
					else if (accept("operator")) {
						if (toks[pos].kind == T_ID && !is("new") && !is("delete"))
							*name = conv_key;
						else {
							*name = operator_name();
							if (same_text(*name, "operator="))
								*name = assign_key;
						}
						r = 1;
						break;
					} else
						*name = tok() == y->name ? ctor_key : tok();
					if (*name == ctor_key && is_at(pos + 1, "<")) {
						r = 1;
						break;
					}
					if (is("~") || is_at(pos + 1, "(") || is_at(pos + 1, "=") || is_at(pos + 1, ";") || is_at(pos + 1, "[")) {
						r = 1;
						break;
					}
				}
				continue;
			}
		}
		next();
	}
	pos = save;
	half = 0;
	return r;
}
void read_template(int access) /* behind the word template */
{
	struct Scope *old = cur, *s = new_scope(SC_TMPL, cur, 8);
	struct Tmpl *t;
	struct Sym *params, *y, *f;
	struct Specs sp;
	struct Decl d;
	struct Targ *args;
	struct Context x;
	char *name;
	int start, key, explicit_one, at;

	if (!is("<")) { /* template class A<int>; */
		if (is("class") || is("struct")) {
			struct Qn q;
			next();
			parse_name(&q, 1);
			if (q.type && is_class(q.type))
				instantiate_all(q.type->cls);
			expect(";");
			return;
		}
		skip_declaration();
		return;
	}
	cur = s;
	params = read_params();
	explicit_one = !params;
	if (is("template")) { /* a member template of a class template, defined outside */
		skip_declaration();
		cur = old;
		return;
	}
	start = pos;
	if (accept("friend")) {
		cur = old;
		skip_declaration();
		return;
	}
	if ((is("class") || is("struct") || is("union")) ) {
		key = is("class") ? 'V' : is("struct") ? 'U' : 'T';
		at = pos;
		next();
		while (is("__declspec"))
			skip_attribute();
		name = tok();
		if (toks[pos].kind != T_ID)
			fail("a name is expected", "");
		if (toks[pos + 1].kind == T_ID && !toks[pos + 1].key && (is_at(pos + 2, "{") || is_at(pos + 2, ":") || is_at(pos + 2, "<"))) {
			next();
			name = tok();
		}
		if (is_at(pos + 1, "{") || is_at(pos + 1, ":") || is_at(pos + 1, ";")) {
			next();
			y = find_here(old, name, -1);
			if (!y || y->kind != S_TMPL) {
				y = declare(S_TMPL, name, 0, old);
				y->tmpl = NEW(Tmpl);
			}
			t = y->tmpl;
			t->name = name;
			if (t->params) { /* default values may be in either */
				struct Sym *p, *q;
				for (p = params, q = t->params; p && q; p = p->order, q = q->order)
					if (!p->body)
						p->body = q->body;
			}
			t->params = params;
			t->is_class = 1;
			t->scope = old;
			t->flags = key;
			if (!is(";")) {
				t->start = pos;
				t->defined = 1;
			}
			cur = old;
			skip_class_template();
			return;
		}
		if (is_at(pos + 1, "<")) { /* a specialization */
			y = lookup(name, 0);
			if (y && y->kind == S_TYPE && is_class(y->type) && y->type->cls->tmpl) {
				t = y->type->cls->tmpl;
			} else {
				if (!y || y->kind != S_TMPL)
					fail("no such template: ", name);
				t = y->tmpl;
			}
			next();
			args = parse_targs(t);
			if (is("{") || is(":")) {
				struct Spec *z = NEW(Spec);
				z->params = params;
				z->args = args;
				z->start = pos;
				z->scope = old;
				z->next = t->specs;
				t->specs = z;
				cur = old;
				skip_class_template();
				return;
			}
			if (is(";")) {
				next();
				cur = old;
				return;
			}
		}
		pos = at;
	}
	if (outside_member(&t, &args, &name)) {
		struct Outside *o = NEW(Outside);
		o->params = params;
		o->start = start;
		o->name = name;
		o->scope = old;
		o->inner = (struct Tmpl *)args;
		o->next = t->outside;
		t->outside = o;
		pos = start;
		cur = old;
		skip_declaration();
		return;
	}
	/* a function */
	parse_specs(&sp, old->kind == SC_CLASS);
	if (old->kind == SC_CLASS && !sp.given && 0)
		;
	if (is(";")) {
		next();
		cur = old;
		return;
	}
	d.type = parse_declarator(sp.type, &d, 0);
	if (d.type->kind != FUNC)
		fail("a function or class is expected behind template", "");
	if (old->kind == SC_CLASS && !sp.given && d.q.name == old->cls->name)
		d.q.special = F_CTOR;
	if (d.q.special == F_CTOR) {
		d.q.name = ctor_key;
		d.type->to = mk(VOID, 0);
	}
	if (d.q.special == F_CONV)
		d.type->to = d.q.conv;
	if (explicit_one || d.q.has_targs) { /* template<> void f<int>(int) */
		struct Sym *g = 0;
		for (f = d.q.sym ? d.q.sym : lookup(d.q.name, 0); f; f = f->over)
			if (f->kind == S_TMPL && (g = function_instance(f, d.q.targs, 0, d.type)))
				break;
		if (!g)
			fail("no such template: ", d.q.name);
		g->type = d.type;
		if (is_body()) {
			g->flags = (g->flags & ~(F_DEFINED)) | (sp.flags & F_INLINE) | F_WEAK;
			define_function(g, pos, old);
			skip_body();
			accept(";");
		} else
			expect(";");
		cur = old;
		return;
	}
	if (d.q.in) { /* namespace::f defined outside; members of classes the same way */
		old = d.q.in;
	}
	name = d.q.name;
	for (y = find_here(old, name, -1); y; y = y->over)
		if (y->kind == S_TMPL && same(y->type->to, d.type->to) && same_params(y->type, d.type))
			break;
	if (!y) {
		f = find_here(old, name, -1);
		y = declare(S_TMPL, name, d.type, old);
		y->over = f && (f->kind == S_FUNC || f->kind == S_TMPL) ? f : 0;
		y->tmpl = NEW(Tmpl);
		y->tmpl->name = name;
		y->access = access;
		y->flags = d.q.special | (sp.flags & F_EXPLICIT);
	}
	t = y->tmpl;
	if (is_body() || !t->defined) {
		struct Sym *p, *q;
		for (p = params, q = t->params; p && q; p = p->order, q = q->order)
			if (!p->body)
				p->body = q->body;
		t->params = params;
		t->start = start;
		t->scope = old;
	}
	if (y->type != d.type) {
		struct Param *p, *q;
		for (p = d.type->params, q = y->type->params; p && q; p = p->next, q = q->next)
			if (!p->def)
				p->def = q->def;
	}
	y->type = d.type;
	if (is_body()) {
		t->defined = 1;
		skip_body();
		accept(";");
		if (t->functions) { /* used before it was defined */
			for (f = t->functions; f; f = f->later)
				if (!f->body) {
					struct Scope *b = bind_params(t->params, f->targs, t->scope);
					enter(&x, t->start, b, t->name);
					parse_specs(&sp, t->scope->kind == SC_CLASS);
					f->type = parse_declarator(sp.type, &d, 0);
					if (f->flags & F_CTOR)
						f->type->to = mk(VOID, 0);
					f->body = pos;
					f->bind = b;
					f->flags |= F_DEFINED;
					leave();
				}
		}
	} else
		expect(";");
	cur = space_of(old) == old ? old : old;
	cur = s->up;
}
/* the body of a member, or the value of a static one, written outside of a class template */
int find_outside(struct Sym *f)
{
	struct Class *c = f->scope->cls;
	struct Outside *o, *best = 0;
	struct Targ *b[BIND_MAX], *args = 0, *best_args = 0;
	struct Context x;
	struct Specs s;
	struct Decl d;
	struct Scope *bind, *up;
	int i, pass;

	while (c && !(c->tmpl && c->targs)) {
		up = c->sym->scope;
		while (up && up->kind != SC_CLASS)
			up = up->up;
		c = up ? up->cls : 0;
	}
	if (!c)
		return 0;
	for (pass = 0; pass < 2; pass++)
		for (o = c->tmpl->outside; o; o = o->next) {
			if ((o->params != 0) != pass)
				continue;
			if (o->name != f->name && !(f->flags & F_CTOR && o->name == ctor_key))
				continue;
			for (i = 0; i < BIND_MAX; i++)
				b[i] = 0;
			if (!deduce_targs((struct Targ *)o->inner, c->targs, b))
				continue;
			args = chain_of(b, o->params);
			if (o->params && !args)
				continue;
			bind = bind_params(o->params, args, f->scope);
			enter(&x, o->start, bind, join3(c->name, "::", f->name));
			parse_specs(&s, 0);
			d.type = parse_declarator(s.type, &d, 0);
			if (f->flags & (F_CTOR | F_DTOR))
				d.type->to = mk(VOID, 0);
			if (f->flags & F_CONV)
				d.type->to = d.q.conv;
			if (f->kind == S_FUNC ? is_body() && same_params(d.type, f->type) && (!(f->flags & F_CONV) || same(d.type->to, f->type->to)) : 1) {
				if (f->kind == S_FUNC) {
					f->type = d.type;
					f->flags |= F_DEFINED;
				} else if (d.type->kind == ARRAY)
					f->type = d.type;
				f->body = pos;
				f->bind = bind;
				leave();
				return 1;
			}
			leave();
		}
	(void)best;
	(void)best_args;
	return 0;
}
struct Ex *default_arg(struct Sym *f, struct Param *p)
{
	struct Context x;
	struct Ex *e;
	struct Local *l;

	if (!p->def)
		fail("not enough arguments", f ? join(" for ", f->name) : "");
	enter(&x, p->def, f->tmpl || f->scope->kind != SC_CLASS ? f->bind ? f->bind : f->scope : f->scope, 0);
	cond_depth = x.cond_depth;
	e = parse_assign();
	l = pending;
	leave();
	pending = l;
	return e;
}
