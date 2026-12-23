/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* Names as written, templates.  A template is a piece of the token list that is read again for each use. */

struct Context {
	int pos, half, cond_depth, no_greater;
	struct Scope *cur;
	struct Sym *fn;
	struct Class *fn_class;
	struct Local *pending;
	struct Context *outer;
	char *what;
};
struct Context *contexts;
void enter(struct Context *c, int at, struct Scope *s, char *what)
{
	int depth = 0;
	struct Context *o;

	for (o = contexts; o; o = o->outer)
		depth++;
	if (depth > 200)
		fail("templates or classes nested too deeply: ", what);
	c->pos = pos;
	c->half = half;
	c->cond_depth = cond_depth;
	c->no_greater = no_greater;
	c->cur = cur;
	c->fn = fn;
	c->fn_class = fn_class;
	c->pending = pending;
	c->outer = contexts;
	c->what = what;
	contexts = c;
	pos = at;
	half = 0;
	no_greater = 0;
	cond_depth = 0;
	cur = s;
}
void leave(void)
{
	struct Context *c = contexts;

	contexts = c->outer;
	pos = c->pos;
	half = c->half;
	cond_depth = c->cond_depth;
	no_greater = c->no_greater;
	cur = c->cur;
	fn = c->fn;
	fn_class = c->fn_class;
	pending = c->pending;
}
/* "while reading A<int>, used at x.cpp:12" */
void note_context(struct Buf *b)
{
	struct Context *c;
	int n = 0;

	for (c = contexts; c && n < 4; c = c->outer, n++)
		if (c->what)
			P3(b, "\nsh4cpp:   in %s, needed at %s:%s", c->what, files[toks[c->pos].file], number(toks[c->pos].line));
}

struct Scope *space_of(struct Scope *s)
{
	while (s->kind != SC_GLOBAL)
		s = s->up;
	return s;
}
struct Type *depend_type(char *name)
{
	struct Type *t = mk(TDEP, 0);

	t->name = name;
	return t;
}
struct Targ *type_arg(struct Type *t)
{
	struct Targ *a = NEW(Targ);

	a->type = t;
	return a;
}
int depends(struct Targ *a)
{
	for (; a; a = a->next)
		if ((a->type && is_depend(a->type)) || (a->sym && a->sym->kind == S_CONST && !a->sym->known) || (a->tmpl && !a->tmpl->defined && a->tmpl->flags))
			return 1;
	return 0;
}
/* a scope in which the parameters mean the arguments */
struct Scope *bind_params(struct Sym *params, struct Targ *args, struct Scope *up)
{
	struct Scope *s = new_scope(SC_TMPL, up, 8);
	struct Sym *p, *y;

	for (p = params; p && args; p = p->order, args = args->next) {
		if (!p->name)
			continue;
		if (args->type)
			declare(S_TYPE, p->name, args->type, s);
		else if (args->tmpl) {
			y = declare(S_TMPL, p->name, 0, s);
			y->tmpl = args->tmpl;
		} else {
			y = declare(S_CONST, p->name, p->type && !is_depend(p->type) ? p->type : mk(INT, 0), s);
			y->value = args->value;
			y->known = !args->sym;
			y->targs = args;
			if (args->sym && args->sym->kind == S_CONST) {
				y->targs = 0;
				y->number = args->sym->value; /* still a parameter */
			}
		}
	}
	return s;
}
/* ---- arguments from types ---- */
#define BIND_MAX 32
int deduce_targs(struct Targ *p, struct Targ *a, struct Targ **b);
int put_bind(struct Targ **b, int n, struct Targ *a)
{
	if (b[n]) {
		if (a->type && b[n]->type)
			return same(a->type, b[n]->type);
		return !a->type == !b[n]->type && a->value == b[n]->value && a->tmpl == b[n]->tmpl;
	}
	b[n] = NEW(Targ);
	*b[n] = *a;
	b[n]->next = 0;
	return 1;
}
int deduce(struct Type *p, struct Type *a, struct Targ **b, int top)
{
	struct Targ x;
	struct Param *q, *r;
	int i;

	if (!is_depend(p))
		return top == 1 || same(p, a) || (p->kind == a->kind && same(plain(p), plain(a)));
	if (p->kind == TPARAM) {
		if (p->cv & ~a->cv && !top)
			return 0;
		x = *type_arg(with_cv(a, a->cv & ~p->cv));
		return put_bind(b, p->sym->value, &x);
	}
	if (p->kind == TDEP)
		return 1;
	if (p->kind == TSPEC) {
		if (!is_class(a))
			return 0;
		if (a->cls->tmpl == p->tmpl && a->cls->targs) {
			struct Targ *old[BIND_MAX];
			for (i = 0; i < BIND_MAX; i++)
				old[i] = b[i];
			if (deduce_targs(p->targs, a->cls->targs, b))
				return 1;
			for (i = 0; i < BIND_MAX; i++)
				b[i] = old[i];
			return 0;
		}
		if (!p->tmpl) {
			x.type = 0;
			x.tmpl = a->cls->tmpl;
			x.value = 0;
			x.sym = 0;
			x.next = 0;
			return a->cls->targs && put_bind(b, p->sym->value, &x) && deduce_targs(p->targs, a->cls->targs, b);
		}
		if (top) {
			complete(a->cls);
			for (i = 0; i < a->cls->base_count; i++)
				if (deduce(p, type_of_class(a->cls->bases[i].cls), b, 1))
					return 1;
		}
		return 0;
	}
	if (p->kind != a->kind)
		return 0;
	switch (p->kind) {
	case PTR:
		if (top && is_class(a->to) && !is_depend(p->to))
			return 1;
		return deduce(p->to, a->to, b, top ? (p->to->kind == TSPEC ? 1 : 2) : 0); /* 2: more const is fine */
	case REF:
		return deduce(p->to, a->to, b, 0);
	case ARRAY:
		if (p->sym) {
			x.type = 0;
			x.tmpl = 0;
			x.sym = 0;
			x.value = a->n;
			x.next = 0;
			if (!put_bind(b, p->sym->value, &x))
				return 0;
		} else if (p->n != a->n && p->n >= 0)
			return 0;
		return deduce(p->to, a->to, b, 0);
	case MEMPTR:
		x = *type_arg(type_of_class(a->cls));
		if (p->sym && !put_bind(b, p->sym->value, &x))
			return 0;
		return deduce(p->to, a->to, b, 0);
	case FUNC:
		if (!deduce(p->to, a->to, b, 0))
			return 0;
		for (q = p->params, r = a->params; q && r; q = q->next, r = r->next)
			if (!deduce(q->type, r->type, b, 0))
				return 0;
		return !q && !r && p->cv == a->cv;
	}
	return 0;
}
int deduce_targs(struct Targ *p, struct Targ *a, struct Targ **b)
{
	for (; p && a; p = p->next, a = a->next) {
		if (p->type) {
			if (!a->type || !(is_depend(p->type) ? deduce(p->type, a->type, b, 0) : same(p->type, a->type)))
				return 0;
		} else if (p->sym && p->sym->kind == S_CONST && !p->sym->known) {
			if (a->type || !put_bind(b, p->sym->number, a))
				return 0;
		} else if (p->tmpl != a->tmpl || p->value != a->value || (p->sym != a->sym))
			return 0;
	}
	return !p && !a;
}
struct Targ *chain_of(struct Targ **b, struct Sym *params)
{
	struct Targ *first = 0, **last = &first;
	int i = 0;

	for (; params; params = params->order, i++) {
		if (!b[i])
			return 0;
		*last = b[i];
		b[i]->next = 0;
		last = &b[i]->next;
	}
	return first;
}
/* the rest from the default values; 0 if one is missing */
int fill_defaults(struct Tmpl *t, struct Targ **b)
{
	struct Sym *p;
	struct Context c;
	int i = 0, k;
	struct Scope *s;
	struct Targ *first;
	struct Sym *cut;

	for (p = t->params; p; p = p->order, i++) {
		if (b[i])
			continue;
		if (!p->body)
			return 0;
		/* the earlier ones may be used */
		first = 0;
		for (k = i - 1; k >= 0; k--) {
			b[k]->next = first;
			first = b[k];
		}
		s = bind_params(t->params, first, t->scope);
		(void)cut;
		enter(&c, p->body, s, 0);
		b[i] = NEW(Targ);
		no_greater = 1;
		if (p->flags & F_TAG)
			b[i]->type = parse_type_id();
		else if (p->tmpl) {
			struct Sym *y = lookup(tok(), 0);
			if (!y || y->kind != S_TMPL)
				fail("a template is expected", "");
			b[i]->tmpl = y->tmpl;
		} else
			b[i]->value = parse_constant();
		leave();
	}
	return 1;
}
struct Targ *parse_targs(struct Tmpl *t)
{
	struct Targ *b[BIND_MAX];
	struct Sym *p = t->params;
	int n = 0, i, old = no_greater;
	struct Ex *e;

	for (i = 0; i < BIND_MAX; i++)
		b[i] = 0;
	expect("<");
	no_greater = 1;
	if (!is(">") && !is(">>"))
		do {
			if (!p)
				fail("too many arguments for template ", t->name);
			b[n] = NEW(Targ);
			if (p->flags & F_TAG)
				b[n]->type = parse_type_id();
			else if (p->tmpl) {
				struct Qn q;
				parse_name(&q, 1);
				if (!q.sym || q.sym->kind != S_TMPL)
					fail("a template is expected", "");
				b[n]->tmpl = q.sym->tmpl;
			} else {
				i = pos;
				if (toks[pos].kind == T_ID && (is_at(pos + 1, ",") || is_at(pos + 1, ">") || is_at(pos + 1, ">>"))) {
					struct Sym *y = lookup(tok(), 0);
					if (y && y->kind == S_CONST && !y->known) { /* a parameter of the template being read */
						b[n]->sym = y->targs && y->targs->sym ? y->targs->sym : y;
						next();
						goto got;
					}
				}
				e = conditional();
				if (e->known)
					b[n]->value = e->value;
				else {
					while (e->op == X_CAST)
						e = e->a;
					if (e->known) {
						b[n]->value = e->value;
						goto got;
					}
					if (e->op == X_ADDR)
						e = e->a;
					if (e->op == X_NAMES)
						e = settle(e);
					if (e->op != X_VAR) {
						if (e->op == X_CAST || e->type->kind == TPARAM)
							fail("a constant is expected", "");
						b[n]->sym = new_sym(S_CONST, "?", mk(INT, 0), 0); /* depends on parameters */
						b[n]->sym->number = BIND_MAX - 1;
					} else
						b[n]->sym = e->sym;
				}
			}
got:
			n++;
			p = p->order;
		} while (accept(","));
	no_greater = old;
	if (!accept_greater())
		fail("'>' expected after the template arguments", "");
	if (t->is_class && p && !depends(b[0]) && !fill_defaults(t, b))
		fail("not enough arguments for template ", t->name);
	if (t->is_class && p) {
		for (i = 0; i < n; i++)
			if (depends(b[i]))
				break;
		if (i < n || !b[n])
			fill_defaults(t, b);
		n = 0;
		for (p = t->params; p; p = p->order)
			n++;
	}
	for (i = 0; i + 1 < n; i++)
		b[i]->next = b[i + 1];
	if (n)
		b[n - 1]->next = 0;
	return n ? b[0] : 0;
}
struct Class *instance_of(struct Tmpl *t, struct Targ *a)
{
	struct Class *c;
	struct Spec *s, *best = 0;
	struct Targ *b[BIND_MAX], *b2[BIND_MAX];
	int i;

	for (c = t->instances; c; c = c->sym->space ? (struct Class *)c->sym->space : 0)
		if (same_targs(c->targs, a))
			return c;
	c = new_class(t->name, t->flags, t->scope);
	c->tmpl = t;
	c->targs = a;
	c->sym->space = (struct Scope *)t->instances;
	t->instances = c;
	(void)best;
	(void)s;
	(void)b;
	(void)b2;
	(void)i;
	return c;
}
/* when the class is needed, not only its name */
void choose_body(struct Class *c)
{
	struct Tmpl *t = c->tmpl;
	struct Spec *s, *best = 0;
	struct Targ *b[BIND_MAX], *b2[BIND_MAX], *best_args = 0, *x;
	int i;

	for (s = t->specs; s; s = s->next) {
		for (i = 0; i < BIND_MAX; i++)
			b[i] = 0;
		if (!deduce_targs(s->args, c->targs, b) || (s->params && !chain_of(b, s->params)))
			continue;
		if (best) { /* the more special one: its pattern fits the other's */
			for (i = 0; i < BIND_MAX; i++)
				b2[i] = 0;
			if (!deduce_targs(best->args, s->args, b2))
				continue;
		}
		best = s;
		best_args = chain_of(b, s->params);
	}
	if (best) {
		c->body = best->start;
		c->scope->up = bind_params(best->params, best_args, best->scope);
	} else {
		if (!t->start)
			fail("this template is declared but not defined: ", t->name);
		c->body = t->start;
		x = c->targs;
		c->scope->up = bind_params(t->params, x, t->scope);
	}
}
struct Type *use_template(struct Tmpl *t, struct Targ *a)
{
	struct Type *y;

	if (depends(a) || !t->is_class) {
		y = mk(TSPEC, 0);
		y->tmpl = t;
		y->targs = a;
		return y;
	}
	return type_of_class(instance_of(t, a));
}
char *targs_text(struct Targ *a);
char *type_text(struct Type *t)
{
	char *s;
	struct Param *p;

	switch (t->kind) {
	case PTR: s = join(type_text(t->to), " *"); break;
	case REF: s = join(type_text(t->to), " &"); break;
	case ARRAY: s = join3(type_text(t->to), " [", join(t->n < 0 ? "" : number(t->n), "]")); break;
	case CLASS: s = t->cls->targs ? join(t->cls->name, targs_text(t->cls->targs)) : t->cls->name; break;
	case ENUM: s = t->sym->name; break;
	case MEMPTR: s = join3(type_text(t->to), " ", t->cls ? join(t->cls->name, "::*") : "?::*"); break;
	case TPARAM: s = t->sym->name ? t->sym->name : "T"; break;
	case TSPEC: s = t->tmpl ? join(t->tmpl->name, targs_text(t->targs)) : "template"; break;
	case TDEP: s = t->name; break;
	case FUNC:
		s = join(type_text(t->to), " (");
		for (p = t->params; p; p = p->next)
			s = join3(s, type_text(p->type), p->next ? ", " : "");
		s = join(s, ")");
		break;
	default: s = t->kind == BOOL ? "bool" : t->kind == WCHAR ? "wchar_t" : simple_names[t->kind];
	}
	return t->cv & CONST ? join("const ", s) : s;
}
char *targs_text(struct Targ *a)
{
	char *s = "<";

	for (; a; a = a->next)
		s = join3(s, a->type ? type_text(a->type) : a->tmpl ? a->tmpl->name : a->sym ? (a->sym->name ? a->sym->name : "?") : number(a->value), a->next ? ", " : "");
	return join(s, ">");
}

/* ---- functions from templates ---- */
struct Sym *make_function(struct Sym *ts, struct Targ *a);
struct Sym *function_instance(struct Sym *ts, struct Targ *given, struct Ex *args, struct Type *want)
{
	struct Tmpl *t = ts->tmpl;
	struct Targ *b[BIND_MAX], *a;
	struct Param *p;
	struct Type *x, *y;
	struct Ex *e;
	int i, count = 0;

	if (t->is_class)
		return 0;
	for (i = 0; i < BIND_MAX; i++)
		b[i] = 0;
	for (i = 0, a = given; a; a = a->next, i++) {
		b[i] = NEW(Targ);
		*b[i] = *a;
		b[i]->next = 0;
	}
	if (want) {
		if (!deduce(ts->type, want, b, 0))
			return 0;
	} else if (args || !given) {
		p = ts->type->params;
		for (e = args; e; e = e->next, count++) {
			if (!p) {
				if (!ts->type->variadic)
					return 0;
				continue;
			}
			x = p->type;
			if (is_depend(x)) {
				y = e->type;
				if (e->op == X_NAMES) {
					struct Ex *s = settle(e);
					if (s->op == X_NAMES) {
						p = p->next;
						continue;
					}
					y = s->type;
				}
				if (x->kind == REF) {
					x = x->to;
					if (y->kind == ARRAY && x->kind != ARRAY && x->kind != TPARAM)
						y = decayed(y);
				} else
					y = plain(decayed(y));
				{
					struct Targ *old[BIND_MAX];
					for (i = 0; i < BIND_MAX; i++)
						old[i] = b[i];
					if (!deduce(x, y, b, 1)) {
						if (!given)
							return 0;
						for (i = 0; i < BIND_MAX; i++) /* f<int>(...) may convert */
							b[i] = old[i];
					}
				}
			}
			p = p->next;
		}
		if (p && !p->def)
			return 0;
	}
	if (!fill_defaults(t, b))
		return 0;
	a = chain_of(b, t->params);
	return a || !t->params ? make_function(ts, a) : 0;
}
int more_special(struct Sym *a, struct Sym *b)
{
	struct Targ *x[BIND_MAX];
	struct Param *p, *q;
	int i, ab = 1, ba = 1;

	for (i = 0; i < BIND_MAX; i++)
		x[i] = 0;
	for (p = b->type->params, q = a->type->params; p && q; p = p->next, q = q->next)
		if (!deduce(p->type->kind == REF ? p->type->to : p->type, q->type->kind == REF ? q->type->to : q->type, x, 0))
			ab = 0;
	for (i = 0; i < BIND_MAX; i++)
		x[i] = 0;
	for (p = a->type->params, q = b->type->params; p && q; p = p->next, q = q->next)
		if (!deduce(p->type->kind == REF ? p->type->to : p->type, q->type->kind == REF ? q->type->to : q->type, x, 0))
			ba = 0;
	return ab && !ba;
}

/* ---- names ---- */
struct Scope *scope_of_sym(struct Sym *y)
{
	if (y->kind == S_SPACE)
		return y->space;
	if (y->kind == S_TYPE && is_class(y->type)) {
		complete(y->type->cls);
		return y->type->cls->scope;
	}
	return 0;
}
struct Sym *find_member(struct Scope *s, char *name, int want)
{
	return s->kind == SC_CLASS ? find_in_class(s->cls, name, want) : find_in_space(s, name, want, 0);
}
char *operator_name(void) /* behind the word operator */
{
	char *s = tok();

	if (is("(") || is("[")) {
		next();
		next();
		return intern(*s == '(' ? "operator()" : "operator[]");
	}
	if (is("new") || is("delete")) {
		next();
		if (is("[")) {
			next();
			expect("]");
			return intern(*s == 'n' ? "operator new[]" : "operator delete[]");
		}
		return intern(join("operator ", s));
	}
	next();
	return intern(join("operator", s));
}
void parse_name(struct Qn *q, int want)
{
	struct Scope *s = 0;
	struct Sym *y;
	struct Class *c;
	char *name;

	q->name = 0;
	q->sym = 0;
	q->in = 0;
	q->targs = 0;
	q->has_targs = q->exact = q->special = 0;
	q->type = q->of_type = q->conv = 0;
	if (accept("::")) {
		s = global_scope;
		q->exact = 1;
	}
	for (;;) {
		q->in = s;
		if (is("~")) {
			next();
			q->name = dtor_key;
			q->special = F_DTOR;
			q->type = 0;
			next();
			if (is("<"))
				skip_angles();
			if (s && s->kind == SC_CLASS)
				q->sym = find_here(s, dtor_key, 0);
			return;
		}
		if (accept("operator")) {
			q->type = 0;
			if (toks[pos].kind == T_ID && !is("new") && !is("delete")) {
				struct Specs sp;
				struct Scope *old = cur;
				struct Type *t;
				if (s && s->kind == SC_CLASS) {
					cur = NEW(Scope);
					*cur = *s;
					cur->up = old;
				}
				parse_specs(&sp, 0);
				t = sp.type;
				for (;;) {
					if (accept("*"))
						t = ptr_to(t);
					else if (accept("&"))
						t = ref_to(t);
					else if (is("const") || is("volatile")) {
						t = add_cv(t, is("const") ? CONST : VOLATILE);
						next();
					} else
						break;
				}
				cur = old;
				q->special = F_CONV;
				q->conv = t;
				q->name = conv_key;
				return;
			}
			q->name = operator_name();
			if (s && s->kind != SC_CLASS && (begins(q->name, "operator new") || begins(q->name, "operator delete")))
				s = global_scope; /* old libraries say std:: */
			q->sym = s ? find_member(s, q->name, 0) : lookup(q->name, 0);
			return;
		}
		accept("template");
		if (toks[pos].kind != T_ID || toks[pos].key == K_OTHER || toks[pos].key == K_BASE || toks[pos].key == K_TYPE)
			fail("a name is expected", "");
		q->name = name = tok();
		next();
		y = s ? find_member(s, name, is("::") ? 2 : want) : lookup(name, is("::") ? 2 : want);
		if (!y && s && s->kind == SC_CLASS && s->cls->name == name && (is("(") || want <= 0)) {
			q->special = F_CTOR;
			q->name = ctor_key;
			return;
		}
		if (y && y->kind == S_TYPE && y->type->kind == TPARAM && is("<") && y->tmpl) {
			struct Type *t = mk(TSPEC, 0);
			t->sym = y;
			t->targs = parse_targs(y->tmpl);
			q->type = t;
			q->sym = new_sym(S_TYPE, name, t, 0);
			return;
		}
		if (y && is("<") && ((y->kind == S_TMPL) || (y->kind == S_TYPE && is_class(y->type) && y->type->cls->tmpl))) {
			struct Tmpl *t = y->kind == S_TMPL ? y->tmpl : y->type->cls->tmpl;
			struct Targ *a = parse_targs(t);
			if (!t->is_class) {
				q->targs = a;
				q->has_targs = 1;
				q->sym = y;
				return;
			}
			y = NEW(Sym);
			y->kind = S_TYPE;
			y->name = name;
			y->type = use_template(t, a);
		} else if (y && y->kind == S_TMPL && y->tmpl->is_class && !want && !is("<")) {
			/* the bare name of a template: an argument, or a constructor */
		}
		q->sym = y;
		q->type = y && y->kind == S_TYPE ? y->type : 0;
		if (!is("::") || is_at(pos + 1, "*"))
			break;
		if (!y)
			fail("this is no class or namespace: ", name);
		if (y->kind == S_TYPE && (is_depend(y->type) || y->type->kind == TPARAM)) {
			/* T::something: known when T is */
			char *all = name;
			while (accept("::")) {
				accept("template");
				all = join3(all, "::", tok());
				next();
				if (is("<"))
					skip_angles();
			}
			q->type = depend_type(intern(all));
			q->sym = new_sym(S_TYPE, q->name, q->type, 0);
			return;
		}
		s = scope_of_sym(y);
		if (!s)
			fail("this is no class or namespace: ", name);
		next();
		q->exact = 1;
		if (is("~") || is("operator"))
			continue;
		/* A::A */
		c = s->kind == SC_CLASS ? s->cls : 0;
		if (c && (tok() == c->name || tok() == name) && (is_at(pos + 1, "(") || is_at(pos + 1, "<"))) {
			next();
			if (is("<"))
				skip_angles();
			q->in = s;
			q->special = F_CTOR;
			q->name = ctor_key;
			q->sym = find_here(s, ctor_key, 0);
			q->type = 0;
			return;
		}
	}
}
/* does a type begin at pos? */
int type_starts(void)
{
	struct Scope *s = 0;
	struct Sym *y;
	int save = pos, r = 0, want;
	struct Qn q;

	if (half)
		return 0;
	if (toks[pos].key == K_BASE || toks[pos].key == K_TYPE)
		return 1;
	if (is("const") || is("volatile") || is("__const") || is("register"))
		return 1;
	if (is("::")) {
		s = global_scope;
		pos++;
	}
	while (toks[pos].kind == T_ID && !toks[pos].key) {
		want = is_at(pos + 1, "::") ? 2 : 0;
		y = s ? find_member(s, tok(), want) : lookup(tok(), want);
		if (!y)
			break;
		pos++;
		if (is("<") && (y->kind == S_TMPL ? y->tmpl->is_class : y->kind == S_TYPE && ((is_class(y->type) && y->type->cls->tmpl) || y->tmpl))) {
			skip_angles();
			if (is("::") && !is_at(pos + 1, "*")) {
				pos = save;
				parse_name(&q, 0);
				r = q.type != 0;
				break;
			}
			r = 1;
			break;
		}
		if (is("::") && !is_at(pos + 1, "*")) {
			if (y->kind == S_TYPE && y->type->kind != CLASS) {
				r = is_depend(y->type);
				break;
			}
			s = scope_of_sym(y);
			if (!s)
				break;
			pos++;
			if (s->kind == SC_CLASS && tok() == s->cls->name && is_at(pos + 1, "("))
				break;
			continue;
		}
		r = y->kind == S_TYPE;
		break;
	}
	pos = save;
	half = 0;
	return r;
}
