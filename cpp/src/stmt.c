/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* Statements, function bodies and what the compiler adds to them */

struct Jump { /* where break and continue go */
	struct Scope *at;
	struct Jump *outer;
	int is_loop;
};
struct Jump *jumps;
struct Scope *body_scope;
int has_try, eh_count;
struct Sym *result_var;
struct Sym *current_field_owner;

void code(char *s) { puts_to(fn_code, s); }
void line_of(struct Ex *e)
{
	if (!e)
		return;
	print_ex(fn_code, e);
	code(";\n");
}
int eh_objects(void) { return unwinding && fn_code; }
/* what is left of the temporaries of a statement */
struct Ex *kill_pending(struct Local *until)
{
	struct Ex *all = 0, *d;
	struct Local *l;
	struct Sym *flag;

	for (l = pending; l != until; l = l->next) {
		d = destroy(var_ex(l->var), 1);
		if (l->flag) {
			flag = new_sym(S_VAR, join("__t", number(l->flag)), mk(INT, 0), 0);
			flag->flags = F_LOCAL;
			flag->cname = flag->name;
			d = binary_ex("&&", mk(INT, 0), var_ex(flag), node(X_COMMA, mk(INT, 0), d, num(0)));
		}
		all = comma(all, d);
	}
	return all;
}
void clear_flags(struct Local *until)
{
	struct Local *l;

	for (l = pending; l != until; l = l->next)
		if (l->flag) {
			code("__t");
			code(number(l->flag));
			code(" = 0;\n");
		}
}
void full_statement(struct Ex *e)
{
	struct Ex *d;

	clear_flags(0);
	line_of(e);
	d = kill_pending(0);
	pending = 0;
	line_of(d);
}
/* a value that outlives its temporaries */
struct Ex *full_value(struct Ex *e)
{
	struct Ex *d;
	struct Sym *v;
	struct Local *l;
	struct Ex *flags = 0;

	if (!pending)
		return e;
	for (l = pending; l; l = l->next)
		if (l->flag) {
			v = new_sym(S_VAR, join("__t", number(l->flag)), mk(INT, 0), 0);
			v->flags = F_LOCAL;
			v->cname = v->name;
			flags = comma(flags, set_ex(var_ex(v), num(0)));
		}
	d = kill_pending(0);
	pending = 0;
	if (e->type->kind == VOID)
		return comma(comma(flags, e), d);
	v = new_temp(decayed(e->type));
	return comma(comma(comma(flags, set_ex(var_ex(v), e)), d), var_ex(v));
}
void add_dying(struct Scope *s, struct Sym *v, int flag)
{
	struct Local *l = NEW(Local);

	l->var = v;
	l->flag = flag;
	l->next = s->locals;
	s->locals = l;
}
void kill_locals(struct Scope *from, struct Scope *to) /* to stays */
{
	struct Scope *s;
	struct Local *l;

	for (s = from; s && s != to; s = s->up) {
		for (l = s->locals; l; l = l->next)
			if (!l->var && l->flag < 0)
				code("__eh_end();\n");
			else if (!l->var) { /* a try block */
				code("__eh_leave(__e");
				code(number(l->flag));
				code(");\n");
			} else {
				if (l->flag) {
					code("__eh_pop(__o");
					code(number(l->flag));
					code(");\n");
				}
				line_of(destroy(var_ex(l->var), 1));
			}
		if (s == body_scope)
			break;
	}
}
void guard_local(struct Scope *s, struct Sym *v)
{
	struct Type *t = v->type;
	int flag = 0;

	elements(&t);
	if (!is_class(t) || !special(t->cls, IMP_DTOR))
		return;
	if (eh_objects() && t == v->type) {
		flag = ++eh_count;
		P3(fn_code, "__eh_push(__o%s, &%s, (void *)%s);\n", number(flag), local_name(v), ex_text(var_ex(whole_dtor(t->cls))));
		runtime_used |= 2;
	}
	add_dying(s, v, flag);
}

/* ---- initial values ---- */
int is_constant(struct Ex *e)
{
	switch (e->op) {
	case X_NUM:
	case X_STR:
		return 1;
	case X_VAR:
		return e->sym->kind == S_FUNC || (e->type->kind == ARRAY && !(e->sym->flags & F_LOCAL && !(e->sym->flags & F_STATIC))) || e->known;
	case X_ADDR:
		if (e->a->op == X_VAR)
			return !(e->a->sym->flags & F_LOCAL) || e->a->sym->flags & F_STATIC;
		if (e->a->op == X_FIELD)
			return e->a->a->op == X_DEREF ? is_constant(e->a->a->a) : is_constant(addr(e->a->a));
		return e->a->op == X_STR || (e->a->op == X_DEREF && is_constant(e->a->a));
	case X_CAST:
	case X_UN:
		return is_constant(e->a);
	case X_BIN:
		return is_constant(e->a) && is_constant(e->b);
	case X_COND:
		return e->known;
	}
	return e->known;
}
int needs_code(struct Type *t) /* its elements have constructors */
{
	struct Sym *f;
	struct Class *c;
	int i;

	while (t->kind == ARRAY)
		t = t->to;
	if (!is_class(t))
		return 0;
	c = t->cls;
	complete(c);
	if (class_ctors(c) || c->base_count || c->vfptr >= 0)
		return 1;
	for (f = c->fields; f; f = f->order)
		if (needs_code(f->type))
			return 1;
	(void)i;
	return 0;
}
/* { ... } for something without constructors, as C text; *fixed: made of constants */
void brace_text(struct Type **pt, struct Buf *b, int *fixed, int braces)
{
	struct Type *t = *pt, *n;
	struct Sym *f;
	struct Ex *e;
	int i = 0, open;

	open = accept("{");
	if (t->kind == ARRAY) {
		if (toks[pos].kind == T_STR && size_of(t->to) <= 2 && !is_class(t->to)) {
			e = string_ex();
			puts_to(b, e->text);
			i = e->type->n;
			if (open)
				expect("}");
		} else {
			put(b, '{');
			while (open ? !is("}") : t->n < 0 || i < t->n) {
				n = t->to;
				if (i)
					puts_to(b, ", ");
				brace_text(&n, b, fixed, 1);
				i++;
				if (!open && i == t->n)
					break;
				if (!accept(","))
					break;
			}
			put(b, '}');
			if (open)
				expect("}");
			if (!i)
				i = 1;
		}
		if (t->n < 0) {
			n = NEW(Type);
			*n = *t;
			n->n = i;
			*pt = n;
		}
		return;
	}
	if (is_class(t)) {
		complete(t->cls);
		if (!open) { /* an object of that class, or braces left out */
			int save = pos;
			struct Local *l = pending;
			if (!is("{") && toks[pos].kind != T_NUM && toks[pos].kind != T_STR) {
				e = settle(parse_assign());
				if (is_class(e->type) && e->type->cls == t->cls) {
					*fixed = 0;
					print_ex(b, e);
					return;
				}
			}
			pos = save;
			pending = l;
		}
		put(b, '{');
		for (f = t->cls->fields; f && (!open || !is("}")); f = f->order) {
			if (!f->name && f->bits >= 0)
				continue;
			if (i++)
				puts_to(b, ", ");
			n = f->type;
			if (n->kind == ARRAY && n->n < 0) {
				fail("an array without a size can't be filled here", "");
			}
			brace_text(&n, b, fixed, 1);
			if (t->cls->key == 'T') {
				if (open)
					accept(",");
				break;
			}
			if (is("}") || (!open && !f->order))
				break;
			if (!accept(","))
				break;
			if (is("}"))
				break;
		}
		if (!i)
			put(b, '0');
		put(b, '}');
		if (open) {
			accept(",");
			expect("}");
		}
		return;
	}
	if (is("}")) {
		put(b, '0');
	} else {
		e = settle(parse_assign());
		e = convert(e, t->kind == REF ? t : plain(t));
		if (!is_constant(e))
			*fixed = 0;
		if (e->op == X_COMMA)
			put(b, '(');
		print_ex(b, e);
		if (e->op == X_COMMA)
			put(b, ')');
	}
	if (open) {
		accept(",");
		expect("}");
	}
}
/* element by element, for classes with constructors */
void brace_code(struct Ex *where, struct Type **pt)
{
	struct Type *t = *pt, *n;
	struct Sym *f;
	struct Ex *e;
	int i = 0, open = accept("{");

	if (t->kind == ARRAY && !(toks[pos].kind == T_STR && !is_class(t->to) && size_of(t->to) <= 2)) {
		while (open ? !is("}") : i < t->n) {
			n = t->to;
			brace_code(deref(binary_ex("+", ptr_to(t->to), cast_ex(ptr_to(t->to), addr(where)), num(i))), &n);
			i++;
			if (!accept(","))
				break;
		}
		if (open)
			expect("}");
		if (t->n < 0) {
			n = NEW(Type);
			*n = *t;
			n->n = i;
			*pt = n;
		}
		for (; is_class(t->to) && i < t->n; i++)
			full_statement(construct(deref(binary_ex("+", ptr_to(t->to), cast_ex(ptr_to(t->to), addr(where)), num(i))), t->to->cls, 0, 1));
		return;
	}
	if (is_class(t) && open && !class_ctors(t->cls)) {
		for (f = t->cls->fields; f && !is("}"); f = f->order) {
			n = f->type;
			brace_code(field(where, f), &n);
			if (!accept(","))
				break;
		}
		expect("}");
		for (; f && f->order; f = f->order)
			if (is_class(f->order->type))
				full_statement(construct(field(where, f->order), f->order->type->cls, 0, 1));
		return;
	}
	if (is_class(t) && !open && !class_ctors(t->cls)) { /* braces left out, or an object */
		int save = pos;
		struct Local *l = pending;
		if (toks[pos].kind != T_NUM && toks[pos].kind != T_STR && !is("&")) {
			e = settle(parse_assign());
			if (is_class(e->type) && derives(e->type->cls, t->cls)) {
				full_statement(copy_object(where, convert(e, plain(t))));
				return;
			}
		}
		pos = save;
		pending = l;
		for (f = t->cls->fields; f; f = f->order) {
			n = f->type;
			brace_code(field(where, f), &n);
			if (t->cls->key == 'T' || !f->order || !accept(","))
				break;
		}
		return;
	}
	e = parse_assign();
	if (is_class(t))
		full_statement(copy_object(where, convert(e, plain(t))));
	else if (t->kind == ARRAY)
		full_statement(text_ex(join3("__copy(", ex_text(where), join3(", ", ex_text(e), join3(", ", number(e->type->n), ")"))), mk(VOID, 0)));
	else
		full_statement(set_ex(where, convert(e, plain(t))));
	if (open)
		expect("}");
}
int count_elements(void) /* of { a, b, c } at pos */
{
	int save = pos, n = 0, any = 0;

	expect("{");
	while (!is("}")) {
		any = 1;
		if (is("{") || is("(") || is("["))
			skip_balanced();
		else {
			if (is(","))
				n++, any = 0;
			next();
		}
		if (toks[pos].kind == T_END)
			fail("a list never ends", "");
	}
	pos = save;
	return n + any;
}
char *c_type_of(struct Type *t, char *name)
{
	if (has_try && t->kind != CLASS && t->kind != ARRAY)
		t = add_cv(t, VOLATILE);
	return c_decl(t, name);
}
struct Buf global_code, global_end; /* run before and after main */
/* one local variable; behind its declarator */
/* a static variable of a function lives outside of it: copies of an inline function share it, and it can be
 * destroyed at the end of the program */
void static_variable(struct Sym *v, struct Type *t)
{
	char *word = fn && *linkage(fn) != '_' ? "static " : weak_word, *name, *guard;
	struct Buf b, body, *out = fn_code;
	int fixed = 1, save;
	struct Ex *e = 0, *args = 0;
	struct Type *el = t;

	b.p = body.p = 0;
	b.n = b.cap = body.n = body.cap = body.temp = 0;
	name = c_name(join3("?", v->name, join3("@?", number(++static_count), join("?", fn ? decorate(fn) : "?init"))));
	guard = c_name(join3("?$S", number(static_count), join("@?1?", fn ? decorate(fn) : "?init")));
	if (*word != '_')
		name = join3(v->name, "__static", number(static_count)), guard = join("__guard", number(static_count));
	v->flags = F_STATIC | F_DEFINED;
	v->cname = name;
	v->used = 1;
	while (el->kind == ARRAY)
		el = el->to;
	if (is_class(el))
		size_of(el);
	fn_code = &body;
	if (is("=") && is_at(pos + 1, "{"))
		next();
	if (is("{") || (is("=") && t->kind == ARRAY)) {
		accept("=");
		save = pos;
		if (!needs_code(t)) {
			brace_text(&v->type, &b, &fixed, 1);
			if (!fixed) {
				pos = save;
				b.n = 0;
			}
		} else
			fixed = 0;
		if (!fixed) {
			if (v->type->kind == ARRAY && v->type->n < 0) {
				v->type = NEW(Type);
				*v->type = *t;
				v->type->n = count_elements();
			}
			brace_code(var_ex(v), &v->type);
		}
	} else if (is_class(el)) {
		if (accept("="))
			e = copy_object(var_ex(v), convert(parse_assign(), plain(el)));
		else if (t->kind == ARRAY) {
			if (special(el->cls, IMP_CTOR))
				e = vector_call("__vec_ctor", addr(var_ex(v)), size_of(el), num(size_of(t) / size_of(el)), ctor_closure(el->cls));
		} else {
			if (accept("("))
				args = parse_args(")");
			e = construct(var_ex(v), el->cls, args, 1);
		}
		full_statement(e);
	} else {
		if (accept("="))
			e = parse_assign();
		else if (accept("(")) {
			e = parse_assign();
			expect(")");
		}
		if (e) {
			e = convert(e, t->kind == REF ? t : plain(t));
			if (is_constant(e)) {
				print_ex(&b, e);
				if (t->cv & CONST && e->known && is_integer(t) && size_of(t) <= 4) {
					v->known = 1;
					v->value = cast_ex(plain(t), num(e->value))->value;
				}
			} else
				full_statement(set_ex(t->kind == REF ? text_ex(name, e->type) : var_ex(v), e));
		}
	}
	at_end(v);
	P2(&out_data, "%s%s", word, c_decl(v->type, name));
	if (b.n)
		P1(&out_data, " = %s", text(&b));
	puts_to(&out_data, ";\n");
	fn_code = out;
	if (body.n) {
		P2(&out_data, "%sint %s;\n", word, guard);
		P3(fn_code, "if (!%s) {\n%s = 1;\n%s}\n", guard, guard, text(&body));
	}
}
void local_variable(struct Type *t, char *name, int flags, struct Scope *s)
{
	struct Sym *v;
	struct Buf b;
	struct Ex *e, *args;
	struct Type *el;
	int fixed = 1, is_static = flags & F_STATIC;

	b.p = 0;
	b.n = b.cap = b.temp = 0;
	v = add_local(name, t, s);
	if (t->kind == VOID)
		fail("a variable of type void", "");
	if (is_static) {
		static_variable(v, t);
		return;
	}
	for (el = t; el->kind == ARRAY; el = el->to)
		;
	if (is_class(el))
		size_of(el);
	if (is("=") && is_at(pos + 1, "{"))
		next();
	if (is("{") || (is("=") && t->kind == ARRAY)) {
		accept("=");
		if (!needs_code(t)) {
			brace_text(&v->type, &b, &fixed, 1);
			puts_to(&b, ";\n");
			if (pending)
				clear_flags(0);
			P2(fn_code, "%s = %s", c_type_of(v->type, local_name(v)), text(&b));
			line_of(kill_pending(0));
			pending = 0;
			return;
		}
		if (t->kind == ARRAY && t->n < 0) {
			v->type = NEW(Type);
			*v->type = *t;
			v->type->n = count_elements();
		}
		P1(fn_code, "%s;\n", c_type_of(v->type, local_name(v)));
		brace_code(var_ex(v), &v->type);
		guard_local(s, v);
		return;
	}
	e = 0;
	args = 0;
	if (t->kind == REF) {
		struct Local *l;
		if (!accept("=")) {
			expect("(");
			e = parse_assign();
			expect(")");
		} else
			e = parse_assign();
		e = convert(e, t);
		/* what it refers to lives as long as it does */
		clear_flags(0);
		P2(fn_code, "%s = %s;\n", c_decl(t, local_name(v)), e->op == X_COMMA ? join3("(", ex_text(e), ")") : ex_text(e));
		for (l = pending; l; l = l->next)
			if (!l->flag)
				add_dying(s, l->var, 0);
		pending = 0;
		return;
	}
	if (is_class(el)) {
		P1(fn_code, "%s;\n", c_type_of(t, local_name(v)));
		v->line = pos;
		if (accept("=")) {
			struct Ex *x = parse_assign();
			if (is_class(x->type) && derives(x->type->cls, el->cls))
				e = copy_object(var_ex(v), convert(x, plain(el)));
			else
				e = copy_object(var_ex(v), convert(x, plain(el)));
		} else if (t->kind == ARRAY) {
			if (special(el->cls, IMP_CTOR))
				e = vector_call("__vec_ctor", addr(var_ex(v)), size_of(el), num(elements(&t)), ctor_closure(el->cls));
			t = v->type;
		} else {
			if (accept("("))
				args = parse_args(")");
			e = construct(var_ex(v), el->cls, args, 1);
		}
		full_statement(e);
		guard_local(s, v);
		return;
	}
	if (accept("=")) {
		e = parse_assign();
		if (is(",") && 0)
			;
		e = convert(e, plain(t));
	} else if (is("(")) {
		next();
		e = convert(parse_assign(), plain(t));
		expect(")");
	}
	if (e && t->cv & CONST && e->known && is_integer(t) && size_of(t) <= 4) {
		v->known = 1;
		v->value = cast_ex(plain(t), num(e->value))->value;
	}
	if (!e)
		P1(fn_code, "%s;\n", c_type_of(t, local_name(v)));
	else {
		clear_flags(0);
		P2(fn_code, "%s = %s;\n", c_type_of(t, local_name(v)), e->op == X_COMMA ? join3("(", ex_text(e), ")") : ex_text(e));
		line_of(kill_pending(0));
		pending = 0;
	}
}
int declaration_starts(void)
{
	int save = pos, r, k;
	struct Specs s;

	if (toks[pos].key == K_SPEC)
		return 1;
	if (!type_starts())
		return 0;
	if (toks[pos].key == K_TYPE)
		return 1;
	/* T(...) may be a value */
	if (toks[pos].key == K_BASE) {
		k = pos;
		while (toks[k].key == K_BASE)
			k++;
		if (!is_at(k, "("))
			return 1;
		pos = k;
	} else {
		parse_specs(&s, 0);
		if (!is("(")) {
			r = !is(".") && !is("->") && !is(";");
			pos = save;
			half = 0;
			return r;
		}
	}
	/* T (*f)(int)   T (x);  against  T(x).f();  T(a, b); */
	k = pos + 1;
	r = 0;
	while (toks[k].kind == T_ID && is_at(k + 1, "::"))
		k += 2;
	if (k > pos + 1 && !is_at(k, "*"))
		k = pos + 1;
	if (is_at(k, "*") || is_at(k, "&") || (toks[k].kind == T_ID && is_at(k + 1, ")"))) {
		skip_balanced();
		r = is("(") || is("=") || is("[") || is(";") || is(",");
		if (toks[k].kind == T_ID && r && lookup(toks[k].s, 0) && !is("=") && !is("("))
			r = 0;
		if (is_at(k, "*") && is(";"))
			r = 0;
	}
	pos = save;
	half = 0;
	return r;
}
void using_declaration(void);
void declaration(struct Scope *s)
{
	struct Specs sp;
	struct Decl d;
	struct Type *t;
	struct Sym *f;

	if (is("using") || is("namespace")) {
		using_declaration();
		return;
	}
	parse_specs(&sp, 0);
	if (accept(";")) {
		if (sp.defined && !*sp.defined->name && is_class(sp.type)) { /* an unnamed union */
			struct Sym *v = add_local(join("__u", number(sp.defined->number)), sp.type, 0);
			P1(fn_code, "%s;\n", c_decl(sp.type, local_name(v)));
			for (f = sp.defined->fields; f; f = f->order) {
				struct Sym *a = declare(S_VAR, f->name, f->type, s);
				a->flags = F_LOCAL;
				a->cname = join3(local_name(v), ".", f->name);
			}
		}
		return;
	}
	do {
		t = parse_declarator(sp.type, &d, 0);
		if (sp.is_typedef) {
			declare(S_TYPE, d.q.name, t, s);
			continue;
		}
		if (t->kind == FUNC) {
			d.type = t;
			declare_function(space_of(cur), &d, sp.flags, PUBLIC);
			f = find_here(space_of(cur), d.q.name, 0);
			continue;
		}
		if (sp.flags & F_EXTERN) {
			f = find_here(global_scope, d.q.name, 0);
			if (!f) {
				f = declare(S_VAR, d.q.name, t, global_scope);
				f->flags = F_EXTERN;
			}
			f = declare(S_VAR, d.q.name, t, s);
			f->flags = F_EXTERN;
			f->scope = global_scope;
			continue;
		}
		local_variable(t, d.q.name, sp.flags, s);
	} while (accept(","));
	expect(";");
}

/* ---- statements ---- */
void statement(void);
void block(void) /* behind { */
{
	struct Scope *s = new_scope(SC_BLOCK, cur, 8);

	cur = s;
	code("{\n");
	while (!accept("}")) {
		if (toks[pos].kind == T_END)
			fail("a } is missing", "");
		statement();
	}
	kill_locals(s, s->up);
	code("}\n");
	cur = s->up;
}
/* a condition may declare its variable */
struct Ex *parse_condition(struct Scope *s)
{
	struct Specs sp;
	struct Decl d;
	struct Type *t;
	struct Sym *v;
	struct Ex *e;

	if (!declaration_starts())
		return full_value(condition_value(parse_expr()));
	parse_specs(&sp, 0);
	t = parse_declarator(sp.type, &d, 0);
	v = add_local(d.q.name, t, s);
	expect("=");
	e = parse_assign();
	if (is_class(t)) {
		P1(fn_code, "%s;\n", c_decl(t, local_name(v)));
		full_statement(copy_object(var_ex(v), convert(e, plain(t))));
		guard_local(s, v);
		return condition_value(var_ex(v));
	}
	P1(fn_code, "%s;\n", c_type_of(t, local_name(v)));
	e = convert(e, t->kind == REF ? t : plain(t));
	e = set_ex(t->kind == REF ? text_ex(local_name(v), e->type) : var_ex(v), e);
	return full_value(t->kind == REF ? comma(e, var_ex(v)) : e);
}
void single(void) /* the statement of an if or a loop */
{
	struct Scope *s = new_scope(SC_BLOCK, cur, 4);

	cur = s;
	code("{\n");
	statement();
	kill_locals(s, s->up);
	code("}\n");
	cur = s->up;
}
void loop_body(void)
{
	struct Jump j;

	j.at = cur;
	j.outer = jumps;
	j.is_loop = 1;
	jumps = &j;
	single();
	jumps = j.outer;
}
void return_statement(void)
{
	struct Ex *e;
	struct Type *t = fn->type->to;

	if (accept(";")) {
		kill_locals(cur, 0);
		if (fn->flags & F_CTOR || is_deleting)
			code("return this;\n");
		else if (fn->flags & F_DTOR)
			code("goto __done;\n");
		else
			code("return;\n");
		return;
	}
	e = parse_expr();
	expect(";");
	if (fn->flags & (F_CTOR | F_DTOR) || t->kind == VOID) {
		full_statement(e);
		kill_locals(cur, 0);
		code(fn->flags & F_CTOR ? "return this;\n" : fn->flags & F_DTOR ? "goto __done;\n" : "return;\n");
		return;
	}
	if (is_class(t)) {
		struct Ex *to = deref(text_ex("__ret", ptr_to(plain(t))));
		full_statement(copy_object(to, convert(e, plain(t))));
		kill_locals(cur, 0);
		code(hidden_result(t, this_of(fn)) ? "return __ret;\n" : "return *__ret;\n");
		return;
	}
	e = convert(e, t->kind == REF ? t : plain(t));
	{
		struct Scope *s;
		int any = pending != 0;
		for (s = cur; s && !any; s = s->up) {
			any = s->locals != 0;
			if (s == body_scope)
				break;
		}
		if (any && !e->known) {
			if (!result_var)
				result_var = new_temp(t);
			full_statement(set_ex(text_ex(result_var->cname, e->type), e));
			kill_locals(cur, 0);
			P1(fn_code, "return %s;\n", result_var->cname);
			return;
		}
	}
	kill_locals(cur, 0);
	P1(fn_code, "return %s;\n", ex_text(e));
}
void try_statement(void)
{
	int n = ++eh_count, any = 0;
	struct Specs sp;
	struct Decl d;
	struct Type *t;
	struct Sym *v;
	struct Scope *s;
	char *num_text = number(n);

	runtime_used |= 2;
	P3(fn_code, "__eh_enter(__e%s);\nif (!__setjmp(__e%s + 4)) {\n", num_text, num_text, 0);
	s = new_scope(SC_BLOCK, cur, 4);
	cur = s;
	add_dying(s, 0, n);
	expect("{");
	block();
	kill_locals(s, s->up);
	cur = s->up;
	code("}");
	while (accept("catch")) {
		expect("(");
		s = new_scope(SC_BLOCK, cur, 4);
		cur = s;
		if (accept("...")) {
			P1(fn_code, " else {\n__eh_begin(__e%s);\n", num_text);
			any = 1;
			v = 0;
		} else {
			parse_specs(&sp, 0);
			t = parse_declarator(sp.type, &d, 1);
			P2(fn_code, " else if (__eh_match(__e%s, %s)) {\n", num_text, ex_text(addr(type_info_of(plain(t->kind == REF ? t->to : t)))));
			P1(fn_code, "__eh_begin(__e%s);\n", num_text);
			if (d.q.name) {
				v = add_local(d.q.name, t, s);
				if (t->kind == REF)
					P1(fn_code, "%s = __eh_object();\n", c_decl(t, local_name(v)));
				else {
					P1(fn_code, "%s;\n", c_decl(t, local_name(v)));
					if (is_class(t)) {
						full_statement(copy_object(var_ex(v), deref(text_ex("__eh_object()", ptr_to(plain(t))))));
						guard_local(s, v);
					} else if (t->kind == PTR)
						P1(fn_code, "%s = __eh_pointer();\n", local_name(v));
					else
						P2(fn_code, "%s = *(%s)__eh_object();\n", local_name(v), c_decl(ptr_to(t), ""));
				}
			}
		}
		expect(")");
		{
			struct Local *l = NEW(Local); /* leaving it ends the exception */
			l->var = 0;
			l->flag = -n;
			l->next = s->locals;
			s->locals = l;
		}
		expect("{");
		block();
		kill_locals(s, s->up);
		cur = s->up;
		code("}");
	}
	code(any ? "\n" : " else\n__eh_rethrow();\n");
}
void statement(void)
{
	struct Ex *e;
	struct Scope *s;
	struct Jump j;
	int save;

	if (accept("{")) {
		block();
		return;
	}
	if (accept(";")) {
		code(";\n");
		return;
	}
	if (toks[pos].kind == T_ID && is_at(pos + 1, ":") && !is_at(pos + 1, "::") && toks[pos].key != K_OTHER) {
		P1(fn_code, "L_%s:;\n", tok());
		next();
		next();
		if (!is("}"))
			statement();
		return;
	}
	if (toks[pos].key != K_OTHER || is("using") || is("namespace")) {
		if (is("using") || is("namespace") || declaration_starts()) {
			declaration(cur);
			return;
		}
		goto expression;
	}
	if (accept("if")) {
		s = new_scope(SC_BLOCK, cur, 4);
		cur = s;
		expect("(");
		code("{\n");
		e = parse_condition(s);
		expect(")");
		P1(fn_code, "if (%s)\n", ex_text(e));
		single();
		if (accept("else")) {
			code("else\n");
			single();
		}
		kill_locals(s, s->up);
		code("}\n");
		cur = s->up;
		return;
	}
	if (accept("while")) {
		struct Buf *old = fn_code, b;
		s = new_scope(SC_BLOCK, cur, 4);
		cur = s;
		expect("(");
		b.p = 0;
		b.n = b.cap = b.temp = 0;
		fn_code = &b;
		e = parse_condition(s);
		fn_code = old;
		expect(")");
		if (b.n) { /* it declares something */
			code("for (;;) {\n");
			code(text(&b));
			P1(fn_code, "if (!(%s))\nbreak;\n", ex_text(e));
			loop_body();
			kill_locals(s, s->up);
			code("}\n");
		} else {
			P1(fn_code, "while (%s)\n", ex_text(e));
			loop_body();
		}
		cur = s->up;
		return;
	}
	if (accept("do")) {
		code("do\n");
		loop_body();
		if (!accept("while"))
			fail("while is missing behind do", "");
		expect("(");
		e = full_value(condition_value(parse_expr()));
		expect(")");
		accept(";");
		P1(fn_code, "while (%s);\n", ex_text(e));
		return;
	}
	if (accept("for")) {
		struct Ex *step = 0, *test = 0;
		struct Local *l;
		expect("(");
		if (is(";"))
			next();
		else if (declaration_starts())
			declaration(cur); /* seen behind the loop too, as it used to be */
		else {
			full_statement(parse_expr());
			expect(";");
		}
		s = new_scope(SC_BLOCK, cur, 4);
		cur = s;
		if (!is(";"))
			test = parse_condition(s);
		expect(";");
		save = pos;
		if (!is(")"))
			step = full_value(parse_expr());
		expect(")");
		(void)l;
		P2(fn_code, "for (; %s; %s)\n", test ? ex_text(test) : "", step ? ex_text(step) : "");
		loop_body();
		cur = s->up;
		(void)save;
		return;
	}
	if (accept("switch")) {
		s = new_scope(SC_BLOCK, cur, 4);
		cur = s;
		code("{\n");
		expect("(");
		e = parse_condition(s);
		if (is_class(e->type))
			e = to_builtin(e, 0);
		expect(")");
		P1(fn_code, "switch (%s)\n", ex_text(e));
		j.at = cur;
		j.outer = jumps;
		j.is_loop = 0;
		jumps = &j;
		single();
		jumps = j.outer;
		kill_locals(s, s->up);
		code("}\n");
		cur = s->up;
		return;
	}
	if (accept("case")) {
		save = parse_constant();
		expect(":");
		P1(fn_code, "case %s:;\n", number(save));
		if (!is("}"))
			statement();
		return;
	}
	if (is("default") && is_at(pos + 1, ":")) {
		next();
		next();
		code("default:;\n");
		if (!is("}"))
			statement();
		return;
	}
	if (is("break") || is("continue")) {
		struct Jump *k = jumps;
		char *w = tok();
		next();
		expect(";");
		while (k && *w == 'c' && !k->is_loop)
			k = k->outer;
		if (!k)
			fail("nothing to leave here", "");
		kill_locals(cur, k->at);
		P1(fn_code, "%s;\n", w);
		return;
	}
	if (accept("return")) {
		return_statement();
		return;
	}
	if (accept("goto")) {
		P1(fn_code, "goto L_%s;\n", tok());
		next();
		expect(";");
		return;
	}
	if (accept("try")) {
		try_statement();
		return;
	}
	if (is("__asm") || is("asm") || is("_asm"))
		fail("x86 code can't be translated", "");
	if (is("__try"))
		fail("__try isn't supported", "");
	if (is("delete") || is("new") || is("throw") || is("this") || 1) {
expression:
		e = parse_expr();
		if (e->op == X_NAMES && e->sym)
			e = settle(e);
		expect(";");
		if (e->op == X_DEREF && !(e->type->cv & VOLATILE))
			e = e->a; /* only the call counts */
		full_statement(e);
	}
}

/* ---- function bodies ---- */
void set_tables(struct Class *c, int whole);
void whole_bases(struct Class *c, struct Ex *obj, struct Ex *(*make)(struct Ex *, struct Class *));
struct Init { /* : member(args) */
	struct Sym *field;
	struct Class *base;
	int at;
	struct Init *next;
};
struct Ex *this_obj(void) { return deref(text_ex("this", ptr_to(type_of_class(fn_class)))); }
struct Ex *base_at(struct Ex *obj, struct Class *b, int offset)
{
	return deref(cast_ex(ptr_to(type_of_class(b)), offset ? binary_ex("+", ptr_to(mk(CHAR, 0)), byte_ptr(addr(obj)), num(offset)) : byte_ptr(addr(obj))));
}
void part_of_whole(struct Ex *e) /* constructors of bases aren't told to make virtual bases */
{
	struct Ex *a;

	if (e && e->op == X_CALL && e->a->op == X_VAR && wants_whole(e->a->sym)) {
		for (a = e->args; a->next; a = a->next)
			;
		a->text = "0";
	}
}
struct Ex *init_args(struct Init *i)
{
	struct Ex *args;
	int save = pos;

	if (!i)
		return 0;
	pos = i->at;
	expect("(");
	args = parse_args(")");
	pos = save;
	return args;
}
void constructor_start(struct Init *list)
{
	struct Class *c = fn_class;
	struct Init *i;
	struct Ex *e, *args;
	struct Sym *f;
	struct Type *t;
	int k;
	struct Path p;

	if (c->vbase_count) {
		code("if (__whole) {\n");
		set_vbptrs(c);
		for (k = 0; k < c->vbase_count; k++) {
			for (i = list; i && i->base != c->vbases[k]; i = i->next)
				;
			e = construct(base_at(this_obj(), c->vbases[k], c->vbase_at[k]), c->vbases[k], init_args(i), 1);
			part_of_whole(e);
			full_statement(e);
		}
		code("}\n");
	}
	for (k = 0; k < c->base_count; k++) {
		if (c->bases[k].virt)
			continue;
		for (i = list; i && i->base != c->bases[k].cls; i = i->next)
			;
		e = construct(base_at(this_obj(), c->bases[k].cls, c->bases[k].offset), c->bases[k].cls, init_args(i), 1);
		part_of_whole(e);
		full_statement(e);
	}
	(void)p;
	set_vfptrs(c);
	for (f = c->fields; f; f = f->order) {
		for (i = list; i && i->field != f; i = i->next)
			;
		if (!i && f->name && f->name[0] == '?') {
			for (i = list; i; i = i->next)
				if (i->field && i->field->outer == f) {
					args = init_args(i);
					full_statement(set_ex(field(this_obj(), i->field), convert(args, plain(i->field->type))));
				}
			continue;
		}
		t = f->type;
		if (is_class(t))
			full_statement(construct(field(this_obj(), f), t->cls, init_args(i), 1));
		else if (t->kind == ARRAY) {
			k = elements(&t);
			if (is_class(t) && special(t->cls, IMP_CTOR))
				full_statement(vector_call("__vec_ctor", addr(field(this_obj(), f)), size_of(t), num(k), ctor_closure(t->cls)));
		} else if (i) {
			args = init_args(i);
			if (t->kind == REF) {
				e = field(this_obj(), f)->a;
				full_statement(set_ex(e, convert(args, t)));
			} else
				full_statement(set_ex(field(this_obj(), f), args ? convert(args, plain(t)) : cast_ex(plain(t), num(0))));
		}
	}
}
void destroy_fields(struct Sym *f) /* last first */
{
	if (!f)
		return;
	destroy_fields(f->order);
	line_of(destroy(field(this_obj(), f), 1));
}
void destructor_end(void)
{
	struct Class *c = fn_class;
	struct Ex *e;
	struct Sym *d;
	int k;

	destroy_fields(c->fields);
	for (k = c->base_count - 1; k >= 0; k--) {
		if (c->bases[k].virt || !(d = special(c->bases[k].cls, IMP_DTOR)))
			continue;
		e = node(X_CALL, mk(VOID, 0), var_ex(d), 0);
		e->args = copy_ex(addr(base_at(this_obj(), c->bases[k].cls, c->bases[k].offset)));
		line_of(e);
	}
}
struct Init *read_inits(void) /* behind : */
{
	struct Init *first = 0, *i;
	struct Qn q;
	struct Class *c = fn_class;
	struct Sym *y;

	do {
		i = NEW(Init);
		if (toks[pos].kind == T_ID && is_at(pos + 1, "(") && (y = find_here(c->scope, tok(), 0)) && y->kind == S_FIELD) {
			i->field = y;
			next();
		} else if (is("(")) {
			if (c->base_count != 1)
				fail("which base?", "");
			i->base = c->bases[0].cls;
		} else {
			parse_name(&q, 1);
			if (!q.type || !is_class(q.type))
				fail("no such member or base: ", q.name);
			i->base = q.type->cls;
		}
		i->at = pos;
		i->next = first;
		first = i;
		skip_balanced();
	} while (accept(","));
	return first;
}
int body_has_try(int at)
{
	int depth = 0;

	for (; toks[at].kind != T_END; at++) {
		if (toks[at].s[0] == '{' && toks[at].kind == T_PUNCT)
			depth++;
		else if (toks[at].s[0] == '}' && toks[at].kind == T_PUNCT) {
			if (!--depth)
				return 0;
		} else if (toks[at].key == K_OTHER && same_text(toks[at].s, "try"))
			return 1;
	}
	return 0;
}
void implicit_body(struct Sym *f)
{
	struct Class *c = fn_class;
	struct Ex *from, *e;
	struct Sym *y;
	struct Type *t;
	int k, n;

	if (f->number == IMP_CTOR) {
		constructor_start(0);
		return;
	}
	if (f->number == IMP_DTOR)
		return;
	from = deref(text_ex("from", ptr_to(with_cv(type_of_class(c), CONST))));
	if (f->number == IMP_COPY && c->vbase_count) {
		code("if (__whole) {\n");
		set_vbptrs(c);
		for (k = 0; k < c->vbase_count; k++) {
			e = construct(base_at(this_obj(), c->vbases[k], c->vbase_at[k]), c->vbases[k], copy_ex(as_base(from, c->vbases[k])), 1);
			part_of_whole(e);
			full_statement(e);
		}
		code("}\n");
	}
	for (k = 0; k < c->base_count; k++) {
		if (c->bases[k].virt)
			continue;
		e = base_at(this_obj(), c->bases[k].cls, c->bases[k].offset);
		if (f->number == IMP_COPY) {
			e = construct(e, c->bases[k].cls, copy_ex(as_base(from, c->bases[k].cls)), 1);
			part_of_whole(e);
		} else
			e = assign_base(e, as_base(from, c->bases[k].cls));
		full_statement(e);
	}
	if (f->number == IMP_COPY)
		set_vfptrs(c);
	for (y = c->fields; y; y = y->order) {
		if (!y->name && y->bits >= 0)
			continue;
		t = y->type;
		n = elements(&t);
		if (y->type->kind == ARRAY) {
			if (is_class(t) && special(t->cls, f->number)) {
				struct Sym *i = new_temp(mk(INT, 0));
				struct Ex *a = deref(binary_ex("+", ptr_to(t), cast_ex(ptr_to(t), addr(field(this_obj(), y))), var_ex(i)));
				struct Ex *b = deref(binary_ex("+", ptr_to(t), cast_ex(ptr_to(t), addr(field(from, y))), var_ex(i)));
				P3(fn_code, "for (%s = 0; %s < ", i->cname, i->cname, 0);
				P2(fn_code, "%s; %s++)\n", number(n), i->cname);
				full_statement(f->number == IMP_COPY ? construct(a, t->cls, copy_ex(b), 1) : assign_base(a, b));
			} else
				P3(fn_code, "__copy(&%s, &%s, %s);\n", ex_text(field(this_obj(), y)), ex_text(field(from, y)), number(size_of(y->type))), runtime_used |= 1;
			continue;
		}
		if (y->type->kind == REF) {
			line_of(set_ex(field(this_obj(), y)->a, field(from, y)->a));
			continue;
		}
		if (is_class(t))
			full_statement(f->number == IMP_COPY ? construct(field(this_obj(), y), t->cls, copy_ex(field(from, y)), 1) : assign_base(field(this_obj(), y), field(from, y)));
		else
			line_of(set_ex(field(this_obj(), y), field(from, y)));
	}
}
int from_template(struct Scope *s)
{
	for (; s; s = s->up)
		if (s->kind == SC_CLASS && s->cls->targs)
			return 1;
	return 0;
}
int is_main(struct Sym *f) { return f->scope == global_scope && f->kind == S_FUNC && (same_text(f->name, "main") || same_text(f->name, "WinMain")); }
char *linkage(struct Sym *f)
{
	if (from_template(f->scope))
		return weak_word;
	return f->flags & F_STATIC && !(f->scope && f->scope->kind == SC_CLASS) ? "static " : f->flags & (F_INLINE | F_WEAK) || f->targs || f->flags & F_IMPLICIT ? weak_word : "";
}
void write_function(struct Sym *f)
{
	struct Context x;
	struct Buf b, decls;
	struct Scope *s;
	struct Param *p;
	struct Sym *names[64], *v;
	struct Init *inits = 0;
	char *proto;
	int n = 0, k;

	if (!f->body && !(f->flags & F_IMPLICIT))
		return;
	b.p = decls.p = 0;
	b.n = b.cap = decls.n = decls.cap = decls.temp = 0;
	enter(&x, f->body ? f->body : pos, f->bind ? f->bind : f->scope, join3(f->scope && f->scope->kind == SC_CLASS ? join(type_text(type_of_class(f->scope->cls)), "::") : "", f->flags & F_CTOR ? "constructor" : f->flags & F_DTOR ? "destructor" : f->name, ""));
	fn = f;
	fn_class = f->scope && f->scope->kind == SC_CLASS ? f->scope->cls : 0;
	fn_locals = 0;
	fn_code = &b;
	pending = 0;
	temp_count = 0;
	eh_count = 0;
	result_var = 0;
	jumps = 0;
	has_try = f->body ? body_has_try(f->body) : 0;
	if (fn_class && f->tmpl && f->bind->kind == SC_TMPL) /* a member template: the class is behind the parameters */
		;
	s = new_scope(SC_BLOCK, cur, 16);
	s->sym = f;
	cur = body_scope = s;
	for (p = f->type->params; p; p = p->next) {
		if (n >= 64)
			fail("too many parameters", "");
		names[n] = add_local(p->name ? p->name : join("__p", number(n)), p->type, s);
		if (is_class(p->type) && !is_plain_data(p->type)) { /* handed over as an address */
			struct Sym *y = names[n];
			char *c = local_name(y);
			y->cname = join3("(*", c, ")");
			v = new_sym(S_VAR, c, ptr_to(p->type), 0);
			v->cname = c;
			v->flags = F_LOCAL;
			names[n] = v;
		}
		n++;
	}
	proto = join(symbol_name(f), c_params_named(f->type, this_of(f), names, wants_whole(f)));
	if (accept("try"))
		fail("a function body that is a try block", "");
	if (f->flags & F_IMPLICIT)
		implicit_body(f);
	else {
		if (accept(":"))
			inits = read_inits();
		if (f->flags & F_CTOR)
			constructor_start(inits);
		if (f->flags & F_DTOR && fn_class->vfptr >= 0)
			set_vfptrs(fn_class);
		expect("{");
		while (!accept("}")) {
			if (toks[pos].kind == T_END)
				fail("a } is missing", "");
			statement();
		}
		kill_locals(s, 0);
	}
	if (f->flags & F_DTOR) {
		code("__done:;\n");
		destructor_end();
	} else if (f->flags & F_CTOR)
		code("return this;\n");
	else if (f->flags & F_IMPLICIT && f->number == IMP_ASSIGN)
		code("return this;\n");
	else if (f->scope == global_scope && same_text(f->name, "main"))
		code("return 0;\n");
	else if (is_class(f->type->to))
		code(hidden_result(f->type->to, this_of(f)) ? "return __ret;\n" : "return *__ret;\n");
	if (is_main(f)) { /* objects outside of functions live around it */
		proto = join3("__cxx_", f->name, c_params_named(f->type, 0, names, 0));
		P1(&out_externs, "%s;\nvoid __cxx_init(void);\nvoid __cxx_end(void);\n", c_decl(c_result(f), join3("__cxx_", f->name, c_params(f->type, 0))));
	}
	P3(&decls, "%s%s\n{\n", linkage(f), c_decl(c_result(f), proto), 0);
	if (is_class(f->type->to) && !hidden_result(f->type->to, this_of(f)))
		P2(&decls, "%s, *__ret = &__rv;\n", c_decl(plain(f->type->to), "__rv"), "");
	for (v = fn_locals; v; v = v->later)
		if (v->flags & F_TEMP && !(v->flags & F_DEFINED))
			P1(&decls, "%s;\n", c_decl(v->type, v->cname));
	for (k = 1; k <= eh_count; k++) {
		if (has_try)
			P1(&decls, "int __e%s[16];\n", number(k));
		if (unwinding)
			P1(&decls, "int __o%s[4];\n", number(k));
	}
	puts_to(&decls, text(&b));
	puts_to(&decls, "}\n");
	if (is_main(f)) {
		P2(&decls, "%s\n{\nint r%s;\n__cxx_init();\n", c_decl(c_result(f), join(f->name, c_params_named(f->type, 0, names, 0))), f->type->to->kind == VOID ? " = 0" : "");
		P2(&decls, "%s__cxx_%s(", f->type->to->kind == VOID ? "" : "r = ", f->name);
		for (p = f->type->params, k = 0; p; p = p->next, k++)
			P2(&decls, "%s%s", k ? ", " : "", local_name(names[k]));
		P1(&decls, ");\n__cxx_end();\n%s}\n", f->type->to->kind == VOID ? "" : "return r;\n");
	}
	leave();
	puts_to(&out_functions, text(&decls));
	drop(&decls);
	drop(&b);
	fn_code = 0;
}
