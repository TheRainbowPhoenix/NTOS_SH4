/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* Expressions */

struct Ex *parse_unary(void);
struct Ex *assign(char *op, struct Ex *a, struct Ex *b);
struct Ex *operator_call(char *op, struct Ex *a, struct Ex *b, int postfix);

struct Ex *this_ex(void)
{
	if (!fn_class || (fn && fn->flags & F_STATIC))
		fail("there is no this here", "");
	return text_ex("this", ptr_to(with_cv(type_of_class(fn_class), fn ? fn->type->cv : 0)));
}
struct Ex *parse_args(char *end)
{
	struct Ex *first = 0, **last = &first;
	int old = no_greater;

	no_greater = 0;
	if (!is(end))
		do {
			*last = copy_ex(parse_assign());
			last = &(*last)->next;
		} while (accept(","));
	expect(end);
	no_greater = old;
	return first;
}
int can_be_null(struct Ex *e) { return !is_simple(e) || e->op == X_VAR; }

/* a name used as a value; obj: written behind . or -> */
struct Ex *name_value(struct Qn *q, struct Ex *obj)
{
	struct Sym *y = q->sym;
	struct Ex *e;
	struct Class *c;

	if (q->name == assign_key && is("(") && ((q->in && q->in->kind == SC_CLASS) || obj || fn_class)) {
		c = q->in && q->in->kind == SC_CLASS ? q->in->cls : obj ? obj->type->cls : fn_class;
		if (!y || y->scope != c->scope || !special(c, IMP_ASSIGN)) {
			e = node(X_NAMES, mk(VOID, 0), as_base(obj ? obj : deref(this_ex()), c), 0);
			e->sym = y;
			e->text = assign_key;
			e->cls = c;
			return e;
		}
	}
	if (!y) {
		if (!is("(") || obj)
			fail("unknown name: ", q->name);
		e = node(X_NAMES, mk(VOID, 0), 0, 0); /* the arguments may know it */
		e->text = q->name;
		e->targs = q->targs;
		e->has_targs = q->has_targs;
		return e;
	}
	if (y->kind == S_CONST) {
		if (y->targs && y->targs->sym && !y->known)
			return addr(var_ex(y->targs->sym));
		e = num_of(y->value, y->type);
		return obj ? comma(obj, e) : e;
	}
	if (y->kind == S_VAR) {
		e = var_ex(y);
		return obj && !is_simple(addr(obj)) && obj->op != X_VAR ? deref(comma(addr(obj), addr(e))) : e;
	}
	if (y->kind == S_FIELD) {
		c = y->scope->cls;
		if (!obj)
			obj = deref(this_ex());
		if (!is_class(obj->type) || !derives(obj->type->cls, c))
			fail("not a member of this class: ", y->name);
		return field(as_base(obj, c), y);
	}
	if (y->kind != S_FUNC && y->kind != S_TMPL)
		fail("a value is expected, not ", q->name);
	e = node(X_NAMES, mk(VOID, 0), obj, 0);
	e->sym = y;
	e->targs = q->targs;
	e->has_targs = q->has_targs;
	e->exact = q->exact;
	if (!obj && y->scope && y->scope->kind == SC_CLASS && fn_class && !(fn && fn->flags & F_STATIC) && derives(fn_class, y->scope->cls))
		e->a = deref(this_ex());
	return e;
}
/* decide on a function where only one is possible */
struct Ex *settle(struct Ex *e)
{
	struct Sym *f;

	if (e->op != X_NAMES || !e->sym)
		return e;
	f = e->sym;
	if (f->kind == S_TMPL && e->has_targs)
		f = function_instance(f, e->targs, 0, 0);
	if (!f || f->kind != S_FUNC || f->over)
		return e;
	e = var_ex(f);
	e->lv = 0;
	return e;
}
struct Ex *call_value(struct Ex *f, struct Ex *args)
{
	struct Type *t;

	if (f->op == X_NAMES && f->text == assign_key && f->cls) { /* a.operator=(b) with the operator the compiler makes */
		if (args && !args->next && is_class(args->type) && derives(args->type->cls, f->cls))
			return special(f->cls, IMP_ASSIGN) ? call_fn(special(f->cls, IMP_ASSIGN), f->a, args, 1) : assign("=", f->a, convert(args, plain(f->a->type)));
		if (!f->sym)
			fail("no assignment operator for class ", f->cls->name);
	}
	if (f->op == X_NAMES)
		return call_names(f, args);
	if (f->op == X_BIN && f->text == member_call_text) {
		/* (object.*pointer)(...) */
		t = f->type;
		args = match_args(0, t, args);
		return finish_call(code_ptr(f->b, t, f->a->type->to->cls), t, f->a, args);
	}
	if (is_class(f->type)) {
		struct Sym *s = find_in_class(f->type->cls, intern("operator()"), 0);
		struct Ex *n;
		if (!s) { /* converts to a pointer to a function */
			int how = 9999;
			s = find_conversion(f->type->cls, 0, &how, 0, 0);
			if (!s)
				fail("this object can't be called", "");
			return call_value(call_fn(s, f, 0, 0), args);
		}
		n = node(X_NAMES, mk(VOID, 0), f, 0);
		n->sym = s;
		return call_names(n, args);
	}
	t = f->type;
	if (t->kind == PTR)
		t = t->to;
	if (t->kind != FUNC)
		fail("this can't be called", "");
	return finish_call(f, t, 0, match_args(0, t, args));
}
struct Ex *arrow(struct Ex *e)
{
	struct Sym *s;
	struct Ex *n;
	int i;

	for (i = 0; is_class(e->type) && i < 8; i++) {
		s = find_in_class(e->type->cls, intern("operator->"), 0);
		if (!s) {
			int how = 9999;
			s = find_conversion(e->type->cls, 0, &how, e->type->cv, 0);
			if (!s || s->type->to->kind != PTR)
				fail("-> needs a pointer", "");
			return call_fn(s, e, 0, 0);
		}
		n = node(X_NAMES, mk(VOID, 0), e, 0);
		n->sym = s;
		e = call_names(n, 0);
	}
	return e;
}
struct Ex *member_of(struct Ex *obj)
{
	struct Qn q;
	struct Scope *old = cur;
	struct Sym *y;
	int save = pos;

	if (!is_class(obj->type)) {
		/* p->~T() where T is no class */
		if (is("~") || (toks[pos].kind == T_ID && is_at(pos + 1, "::"))) {
			while (!is("("))
				next();
			next();
			expect(")");
			return cast_ex(mk(VOID, 0), obj);
		}
		fail("a class is needed on the left of ", tok());
	}
	complete(obj->type->cls);
	if (is("~") || (toks[pos].kind == T_ID && is_at(pos + 1, "::") && is_at(pos + 2, "~"))) {
		int exact = !is("~");
		while (!is("("))
			next();
		next();
		expect(")");
		obj = destroy(obj, exact);
		return obj ? obj : cast_ex(mk(VOID, 0), num(0));
	}
	if (toks[pos].kind == T_ID && !is_at(pos + 1, "::") && !is("operator")) {
		q.name = tok();
		q.targs = 0;
		q.has_targs = q.exact = 0;
		q.type = 0;
		q.sym = find_in_class(obj->type->cls, q.name, 0);
		if (!q.sym)
			fail("no such member in ", obj->type->cls->name);
		next();
		if (q.sym->kind == S_TMPL && is("<")) {
			q.targs = parse_targs(q.sym->tmpl);
			q.has_targs = 1;
		}
	} else {
		/* Base::name, operator x: looked up in the class first, then here */
		struct Scope *s = NEW(Scope);
		*s = *obj->type->cls->scope;
		s->up = old;
		cur = s;
		parse_name(&q, 0);
		cur = old;
		if (q.special == F_CONV) {
			int how = 9999;
			y = find_conversion(obj->type->cls, q.conv, &how, obj->type->cv, 0);
			if (!y)
				fail("no such conversion", "");
			expect("(");
			expect(")");
			return call_fn(y, obj, 0, q.exact);
		}
		if (!q.sym && !q.exact)
			q.sym = find_in_class(obj->type->cls, q.name, 0);
	}
	if (q.sym && q.sym->kind == S_TYPE) {
		pos = save;
		fail("a member that is a type", "");
	}
	return name_value(&q, obj);
}
struct Ex *index_ex(struct Ex *a, struct Ex *b)
{
	struct Ex *e;

	if (is_class(a->type) || is_class(b->type)) {
		if (is_class(a->type) && find_in_class(a->type->cls, intern("operator[]"), 0) && (e = operator_call("[]", a, b, 0)))
			return e;
		if (is_class(a->type))
			a = to_builtin(a, 1);
		if (is_class(b->type))
			b = to_builtin(b, 0);
	}
	if (a->type->kind != PTR && a->type->kind != ARRAY) {
		e = a;
		a = b;
		b = e;
	}
	if (a->type->kind != PTR && a->type->kind != ARRAY)
		fail("[ ] needs an array or a pointer", "");
	return deref(binary_ex("+", ptr_to(a->type->to), a, b));
}
struct Ex *postfix(struct Ex *e)
{
	struct Ex *n;

	for (;;)
		if (accept("(")) {
			struct Ex *args = parse_args(")");
			e = call_value(e, args);
		} else if (accept("[")) {
			e = index_ex(settle(e), parse_expr());
			expect("]");
		} else if (accept(".")) {
			e = member_of(e);
		} else if (accept("->")) {
			e = arrow(settle(e));
			if (e->type->kind != PTR && e->type->kind != ARRAY)
				fail("-> needs a pointer", "");
			e = member_of(deref(e->type->kind == ARRAY ? cast_ex(ptr_to(e->type->to), e) : e));
		} else if (is("++") || is("--")) {
			char *op = tok();
			next();
			if (is_class(e->type) || e->type->kind == ENUM) {
				n = operator_call(op, e, num(0), 1);
				if (!n)
					n = operator_call(op, e, 0, 0);
				if (!n)
					fail("no operator for ", op);
				e = n;
				continue;
			}
			n = node(X_POST, plain(e->type), e, 0);
			n->text = op;
			if (e->type->kind == BOOL)
				n = set_ex(e, num(1));
			e = n;
		} else
			return e;
}

/* ---- operators ---- */
struct Ex *to_builtin(struct Ex *e, int want_pointer)
{
	struct Sym *s, *f, *best = 0;
	int how = 9999, score = 9999, r, i;
	struct Class *c;

	if (!is_class(e->type))
		return e;
	c = e->type->cls;
	complete(c);
	for (i = -1; i < c->base_count && !best; i++) {
		if (i >= 0) {
			best = find_conversion(c->bases[i].cls, 0, &how, e->type->cv & CONST, 0);
			continue;
		}
		for (f = find_here(c->scope, conv_key, 0); f; f = f->over) {
			struct Type *t = f->type->to->kind == REF ? f->type->to->to : f->type->to;
			if (is_class(t))
				continue;
			r = (e->type->cv & CONST && !(f->type->cv & CONST) ? 60 : 0) + (want_pointer == (t->kind == PTR) ? 0 : 5) + (is_arith(t) || t->kind == PTR ? 0 : 1);
			if (r < score) {
				best = f;
				score = r;
			}
		}
	}
	s = best;
	if (!s)
		fail("this operator isn't defined for class ", c->name);
	return call_fn(s, e, 0, 0);
}
struct Ex *operator_try(char *op, struct Ex *a, struct Ex *b, int postfix_form);
struct Ex *operator_call(char *op, struct Ex *a, struct Ex *b, int postfix_form)
{
	struct Type *old = enum_only;
	struct Ex *e;

	enum_only = is_class(a->type) || (b && is_class(b->type)) ? 0 : a->type->kind == ENUM ? a->type : b && b->type->kind == ENUM ? b->type : 0;
	e = operator_try(op, a, b, postfix_form);
	enum_only = old;
	return e;
}
struct Ex *operator_try(char *op, struct Ex *a, struct Ex *b, int postfix_form)
{
	char *name = intern(join("operator", op));
	struct Cand best;
	struct Sym *set = 0, *f, *g;
	struct Ex *args, *both;

	if (same_text(op, "=") && is_class(a->type))
		special(a->type->cls, IMP_ASSIGN);
	best.f = 0;
	best.total = 0;
	if (a->op == X_NAMES)
		a = settle(a);
	if (b && b->op == X_NAMES)
		b = settle(b);
	if (a->op == X_NAMES)
		return 0;
	args = b ? copy_ex(b) : 0;
	if (args)
		args->next = 0;
	if (is_class(a->type)) {
		set = find_in_class(a->type->cls, name, 0);
		if (set)
			best_of(set, a, args, 0, 0, 1, 1, &best);
	}
	f = best.f;
	if (!same_text(op, "=") && !same_text(op, "()") && !same_text(op, "[]") && !same_text(op, "->")) {
		both = arg_list(copy_ex(a), args);
		for (struct Scope *s = cur; s; s = s->up)
			if (s->kind != SC_CLASS && (g = find_in_space(s, name, 0, 0))) {
				best_of(g, 0, both, 0, 0, 1, 1, &best);
				if (s->kind == SC_GLOBAL)
					break;
			}
		best_with_arguments(name, 0, 0, both, 0, 0, &best);
		if (best.f != f) {
			enum_only = 0;
			return call_fn(best.f, 0, arg_list(copy_ex(a), args), 0);
		}
	}
	enum_only = 0;
	return f ? call_fn(f, a, args, 0) : 0;
}
struct Type *common_type(struct Type *a, struct Type *b)
{
	int k;

	if (is_real(a) || is_real(b)) {
		k = is_real(a) ? a->kind : FLOAT;
		if (is_real(b) && b->kind > k)
			k = b->kind;
		return mk(k, 0);
	}
	k = a->kind > b->kind ? a->kind : b->kind;
	if (a->kind == ENUM || b->kind == ENUM)
		k = a->kind == ENUM ? (b->kind == ENUM ? INT : b->kind) : a->kind;
	if (k < INT)
		k = INT;
	if (k == LONG && (a->kind == UINT || b->kind == UINT))
		k = ULONG;
	return mk(k, 0);
}
int fold(char *op, int a, int b, int is_unsigned, int *r)
{
	unsigned x = a, y = b;

	switch (*op) {
	case '+':
		*r = x + y;
		return 1;
	case '-':
		*r = x - y;
		return 1;
	case '*':
		*r = x * y;
		return 1;
	case '/':
	case '%':
		if (!b)
			return 0;
		*r = *op == '/' ? (is_unsigned ? x / y : a / b) : is_unsigned ? x % y : a % b;
		return 1;
	case '&':
		*r = op[1] ? a && b : a & b;
		return 1;
	case '|':
		*r = op[1] ? a || b : a | b;
		return 1;
	case '^':
		*r = a ^ b;
		return 1;
	case '=':
		*r = a == b;
		return 1;
	case '!':
		*r = a != b;
		return 1;
	case '<':
		*r = op[1] == '<' ? (int)(x << (b & 31)) : op[1] ? (is_unsigned ? x <= y : a <= b) : is_unsigned ? x < y : a < b;
		return 1;
	case '>':
		*r = op[1] == '>' ? (is_unsigned ? (int)(x >> (b & 31)) : a >> (b & 31)) : op[1] ? (is_unsigned ? x >= y : a >= b) : is_unsigned ? x > y : a > b;
		return 1;
	}
	return 0;
}
int is_compare(char *op) { return same_text(op, "==") || same_text(op, "!=") || ((*op == '<' || *op == '>') && (!op[1] || op[1] == '=')); }
struct Ex *binary(char *op, struct Ex *a, struct Ex *b)
{
	struct Ex *e;
	struct Type *t, *x, *y;
	struct Path p;
	int r;

	a = settle(a);
	b = settle(b);
	if (is_class(a->type) || is_class(b->type) || a->type->kind == ENUM || b->type->kind == ENUM) {
		e = operator_call(op, a, b, 0);
		if (e)
			return e;
		if (is_class(a->type)) {
			r = 9999;
			a = b->type->kind == PTR && find_conversion(a->type->cls, plain(b->type), &r, a->type->cv, 0) ? convert(a, plain(b->type)) : to_builtin(a, b->type->kind == PTR || b->type->kind == ARRAY);
		}
		if (is_class(b->type)) {
			r = 9999;
			b = a->type->kind == PTR && find_conversion(b->type->cls, plain(a->type), &r, b->type->cv, 0) ? convert(b, plain(a->type)) : to_builtin(b, a->type->kind == PTR || a->type->kind == ARRAY);
		}
	}
	x = decayed(a->type);
	y = decayed(b->type);
	if (x->kind == MEMPTR || y->kind == MEMPTR) {
		if (x->kind != MEMPTR)
			a = num(y->to->kind == FUNC ? 0 : -1);
		if (y->kind != MEMPTR)
			b = num(x->to->kind == FUNC ? 0 : -1);
		return binary_ex(op, mk(BOOL, 0), a, b);
	}
	if (is_compare(op) || same_text(op, "&&") || same_text(op, "||")) {
		t = mk(BOOL, 0);
		if (is_compare(op) && x->kind == PTR && y->kind == PTR && is_class(x->to) && is_class(y->to) && x->to->cls != y->to->cls) {
			if (find_base(x->to->cls, y->to->cls, &p))
				a = convert(a, y);
			else if (find_base(y->to->cls, x->to->cls, &p))
				b = convert(b, x);
		}
		r = !is_real(x) && !is_real(y) && ((x->kind != PTR && y->kind != PTR && common_type(x, y)->kind != INT && common_type(x, y)->kind != LONG));
	} else if (x->kind == PTR && y->kind == PTR && same_text(op, "-")) {
		t = mk(INT, 0);
		r = 0;
	} else if (x->kind == PTR || y->kind == PTR) {
		if (*op != '+' && *op != '-')
			fail("a pointer doesn't go with ", op);
		t = x->kind == PTR ? plain(x) : plain(y);
		r = 0;
		if (is_class(t->to))
			size_of(t->to);
	} else if (same_text(op, "<<") || same_text(op, ">>")) {
		t = common_type(x, x);
		r = t->kind == UINT || t->kind == ULONG;
	} else {
		if (!is_arith(x) && x->kind != ENUM)
			fail("no such operation on this type: ", op);
		if (!is_arith(y) && y->kind != ENUM)
			fail("no such operation on this type: ", op);
		t = common_type(x, y);
		r = t->kind == UINT || t->kind == ULONG;
	}
	e = binary_ex(op, t, a, b);
	if (a->known && b->known && x->kind != PTR && y->kind != PTR && !is_real(t) && size_of(t) <= 4 && size_of(x) <= 4 && size_of(y) <= 4 &&
	    fold(op, a->value, b->value, r, &e->value))
		e->known = 1;
	else if ((same_text(op, "&&") && a->known && !a->value) || (same_text(op, "||") && a->known && a->value)) {
		e->known = 1;
		e->value = a->value != 0;
	}
	return e;
}
struct Ex *assign(char *op, struct Ex *a, struct Ex *b)
{
	struct Ex *e;
	struct Type *t;

	a = settle(a);
	if (is_class(a->type)) {
		if (same_text(op, "=")) {
			if (is_class(b->type) && b->type->cls == a->type->cls && !special(a->type->cls, IMP_ASSIGN)) {
				struct Ex *before = 0, *p = once(addr(a), &before);
				return deref(comma(comma(before, set_ex(deref(p), b)), p));
			}
			e = operator_call(op, a, b, 0);
			if (!e && !special(a->type->cls, IMP_ASSIGN))
				return assign(op, a, convert(b, plain(a->type)));
		} else
			e = operator_call(op, a, b, 0);
		if (!e) {
			struct Ex *v = 0;
			int how = 9999;
			struct Sym *s = find_conversion(a->type->cls, 0, &how, 0, 0);
			if (s && s->type->to->kind == REF && !same_text(op, "="))
				v = call_fn(s, a, 0, 0);
			if (!v)
				fail("no assignment operator for class ", a->type->cls->name);
			return assign(op, v, b);
		}
		return e;
	}
	if ((is_class(b->type) || a->type->kind == ENUM) && !same_text(op, "=")) {
		e = operator_call(op, a, b, 0);
		if (e)
			return e;
		b = is_class(b->type) ? to_builtin(b, 0) : b;
	}
	t = a->type;
	if (same_text(op, "="))
		b = convert(b, plain(t));
	else if (t->kind == BOOL) {
		e = binary(intern_n(op, length_of(op) - 1), a, b);
		op = "=";
		b = to_bool(e);
	}
	e = set_ex(a, b);
	e->text = op;
	e->type = plain(t);
	if (is_simple(addr(a)) || a->op == X_FIELD) { /* the result is the variable */
		if (is("=") || is(")") || is(".") || is("+=") || is("-=")) {
			struct Ex *before = 0, *p = once(addr(a), &before);
			e->a = deref(p);
			e = deref(comma(comma(before, e), p));
			e->type = t;
		}
	}
	return e;
}
struct Ex *unary(char *op, struct Ex *a)
{
	struct Ex *e;
	struct Type *t;

	if (*op == '&' && a->op == X_NAMES)
		return a;
	a = settle(a);
	if (is_class(a->type) || a->type->kind == ENUM) {
		e = operator_call(op, a, 0, 0);
		if (e)
			return e;
		if (*op != '&')
			a = to_builtin(a, *op == '*');
	}
	t = decayed(a->type);
	switch (*op) {
	case '&':
		if (a->op == X_CAST && a->a->lv && a->a->op != X_CAST && a->type->kind == PTR && a->a->type->kind == PTR)
			return cast_ex(ptr_to(a->type), addr(a->a)); /* &(void *)p, as Borland and Microsoft had it */
		if (!a->lv && a->type->kind != FUNC && !is_class(a->type) && a->op != X_STR)
			fail("this has no address", "");
		return addr(a);
	case '*':
		if (t->kind != PTR)
			fail("* needs a pointer", "");
		if (a->type->kind == FUNC)
			return a;
		return deref(a->type->kind == ARRAY ? cast_ex(t, a) : a);
	case '!':
		e = node(X_UN, mk(BOOL, 0), a, 0);
		e->value = !a->value;
		if (t->kind == MEMPTR && t->to->kind != FUNC)
			return binary_ex("==", mk(BOOL, 0), a, num(-1));
		break;
	case '~':
		e = node(X_UN, common_type(t, t), a, 0);
		e->value = ~a->value;
		break;
	case '-':
		if (op[1])
			goto step;
		e = node(X_UN, common_type(t, t), a, 0);
		e->value = -(unsigned)a->value;
		break;
	default:
		if (op[1])
			goto step;
		e = node(X_UN, t->kind == PTR ? t : common_type(t, t), a, 0);
		e->value = a->value;
	}
	e->text = op;
	e->known = a->known && !is_real(t) && t->kind != PTR && size_of(t) <= 4;
	return e;
step:
	if (t->kind == BOOL)
		return set_ex(a, num(op[0] == '+'));
	e = node(X_UN, plain(t), a, 0);
	e->text = op;
	{ /* the result is the variable */
		struct Ex *before = 0, *p;
		if (is(")") || is(".") || is("=") || is("++") || is("--")) {
			p = once(addr(a), &before);
			e->a = deref(p);
			e = deref(comma(comma(before, e), p));
		}
	}
	return e;
}

/* ---- constants ---- */
int char_value(char **s)
{
	int c = *(*s)++, v = 0, i;

	if (c != '\\')
		return (signed char)c;
	c = *(*s)++;
	if (c >= '0' && c <= '7') {
		v = c - '0';
		for (i = 0; i < 2 && **s >= '0' && **s <= '7'; i++)
			v = v * 8 + *(*s)++ - '0';
		return (signed char)v;
	}
	if (c == 'x') {
		for (i = 0;; (*s)++, i++) {
			c = **s;
			if (is_digit(c))
				v = v * 16 + c - '0';
			else if ((c | 32) >= 'a' && (c | 32) <= 'f')
				v = v * 16 + (c | 32) - 'a' + 10;
			else
				break;
		}
		return i > 2 ? v : (signed char)v;
	}
	switch (c) {
	case 'n': return 10;
	case 't': return 9;
	case 'r': return 13;
	case 'a': return 7;
	case 'b': return 8;
	case 'f': return 12;
	case 'v': return 11;
	}
	return c;
}
struct Ex *number_ex(char *s)
{
	struct Ex *e = node(X_NUM, mk(INT, 0), 0, 0);
	unsigned v = 0, high = 0;
	int radix = 10, real = 0, d, uns = 0, longs = 0, wide = 0;
	char *p = s;
	struct Buf b;

	if (*p == '0' && (p[1] | 32) == 'x') {
		radix = 16;
		p += 2;
	} else {
		for (; *p; p++)
			if (*p == '.' || (*p | 32) == 'e')
				real = 1;
		p = s;
		if (*p == '0')
			radix = 8;
	}
	if (real) {
		while (*p)
			p++;
		e->type = mk((p[-1] | 32) == 'f' ? FLOAT : (p[-1] | 32) == 'l' ? LDOUBLE : DOUBLE, 0);
		e->text = (p[-1] | 32) == 'l' ? intern_n(s, p - s - 1) : s;
		return e;
	}
	for (;; p++) {
		d = is_digit(*p) ? *p - '0' : (*p | 32) >= 'a' && (*p | 32) <= 'f' ? (*p | 32) - 'a' + 10 : 99;
		if (d >= radix)
			break;
		high = high * radix + (((v >> 16) * radix + (((v & 65535) * radix + d) >> 16)) >> 16);
		v = v * radix + d;
	}
	for (; *p; p++)
		if ((*p | 32) == 'u')
			uns = 1;
		else if ((*p | 32) == 'l')
			longs++;
		else if ((*p | 32) == 'i') {
			wide = p[1] == '6';
			break;
		}
	if (longs > 1 || high)
		wide = 1;
	if (!wide && (int)v < 0 && (radix != 10 || uns))
		uns = 1;
	else if (!wide && (int)v < 0)
		uns = longs = 1;
	e->type = mk(wide ? (uns || (int)high < 0 ? ULLONG : LLONG) : longs ? (uns ? ULONG : LONG) : uns ? UINT : INT, 0);
	e->known = !wide;
	e->value = v;
	if (wide) {
		b.p = 0;
		b.n = b.cap = b.temp = 0;
		for (p = s; is_digit(*p) || (radix == 16 && ((*p | 32) == 'x' || ((*p | 32) >= 'a' && (*p | 32) <= 'f'))); p++)
			put(&b, *p);
		puts_to(&b, uns ? "ULL" : "LL");
		e->text = text(&b);
	} else
		e->text = s;
	return e;
}
struct Ex *string_ex(void)
{
	struct Buf b;
	struct Ex *e;
	char *s;
	int n = 1, wide = *tok() == 'L';

	b.p = 0;
	b.n = b.cap = b.temp = 0;
	for (; toks[pos].kind == T_STR && !half; next()) {
		s = tok();
		if (b.n)
			put(&b, ' ');
		if (wide && *s != 'L')
			put(&b, 'L');
		puts_to(&b, s);
		s += *s == 'L' ? 2 : 1;
		while (*s != '"') {
			char_value(&s);
			n++;
		}
	}
	e = node(X_STR, mk(ARRAY, with_cv(wide ? wide_type : mk(CHAR, 0), CONST)), 0, 0);
	e->type->n = n;
	e->text = text(&b);
	e->lv = 1;
	return e;
}

/* ---- casts, new, delete ---- */
struct Ex *make_object(struct Type *t, struct Ex *args) /* T(args) */
{
	struct Sym *v;
	struct Ex *e;

	if (!is_class(t)) {
		if (!args)
			return cast_ex(plain(t), num(0));
		if (args->next)
			fail("one value is enough for this type", "");
		return explicit_cast(args, t);
	}
	complete(t->cls);
	if (args && !args->next && is_class(args->type) && args->type->cls == t->cls && args->temp)
		return args;
	v = new_temp(t);
	e = construct(var_ex(v), t->cls, args, 1);
	if (!e) {
		e = var_ex(v);
		e->lv = 2;
		return e;
	}
	if (e->op != X_CALL)
		return deref(comma(e, addr(var_ex(v))));
	return temp_object(v, e);
}
struct Ex *explicit_cast(struct Ex *e, struct Type *t)
{
	struct Type *f;
	int how = 9999;
	struct Sym *s;

	if (e->op == X_NAMES) {
		if (rank(e, t, 0) >= 0)
			return convert(e, t);
		if (e->sym && e->sym->kind == S_FUNC && t->kind == MEMPTR)
			return cast_ex(t, member_pointer(e->sym, t));
		if (e->sym && e->sym->kind == S_FUNC)
			return cast_ex(t, addr(var_ex(e->sym)));
		fail("which function is meant?", "");
	}
	if (t->kind == VOID) {
		e = copy_ex(e);
		return node(X_CAST, mk(VOID, 0), e, 0);
	}
	if (t->kind == REF) {
		if (is_class(e->type) && is_class(t->to)) {
			if (derives(e->type->cls, t->to->cls))
				return deref(cast_ex(ptr_to(t->to), to_base(addr(e), e->type->cls, t->to->cls, 0)));
			if (t->to->cls->state && derives(t->to->cls, e->type->cls))
				return deref(from_base(addr(e), e->type->cls, ptr_to(t->to), 0));
			s = find_conversion(e->type->cls, t, &how, 0, 0);
			if (s)
				return deref(convert(e, t));
		} else if (is_class(e->type) && (s = find_conversion(e->type->cls, t, &how, 0, 0)))
			return deref(convert(e, t));
		if (!e->lv && (is_class(t->to) || t->to->cv & CONST))
			return deref(convert(e, t));
		return deref(cast_ex(ptr_to(t->to), addr(e)));
	}
	if (is_class(t)) {
		if (is_class(e->type) && e->type->cls == t->cls)
			return e;
		e = copy_ex(e);
		return make_object(t, e);
	}
	if (is_class(e->type)) {
		if (find_conversion(e->type->cls, t, &how, e->type->cv, 0))
			return convert(e, t);
		return explicit_cast(to_builtin(e, t->kind == PTR), t);
	}
	f = decayed(e->type);
	if (t->kind == PTR && f->kind == PTR && is_class(t->to) && is_class(f->to) && t->to->cls != f->to->cls) {
		if ((t->to->cls->state || t->to->cls->body) && (f->to->cls->state || f->to->cls->body)) {
			if (derives(f->to->cls, t->to->cls))
				return cast_ex(t, to_base(e, f->to->cls, t->to->cls, can_be_null(e)));
			if (derives(t->to->cls, f->to->cls))
				return from_base(e, f->to->cls, t, can_be_null(e));
		}
	}
	if (t->kind == BOOL)
		return to_bool(e);
	if (e->type->kind == ARRAY)
		e = cast_ex(f, e);
	e = cast_ex(plain(t), e);
	e->lv = 0;
	return e;
}
struct Sym *memory_function(char *name, struct Class *c)
{
	struct Sym *f = c ? find_in_class(c, name, 0) : 0;

	return f ? f : find_here(global_scope, name, 0);
}
struct Ex *new_ex(int global)
{
	struct Ex *place = 0, *args = 0, *e, *p, *made, *size, *count = 0;
	struct Type *t, *el;
	struct Sym *f, *v;
	struct Decl d;
	struct Specs s;
	int has_args = 0, cookie = 0, save;
	char *name;

	if (is("(")) {
		save = pos;
		next();
		if (type_starts()) { /* new (T) */
			t = parse_type_id();
			expect(")");
			goto have_type;
		}
		pos = save;
		next();
		place = parse_args(")");
	}
	if (accept("(")) {
		t = parse_type_id();
		expect(")");
	} else {
		parse_specs(&s, 0);
		t = s.type;
		while (is("*") || is("&")) {
			t = ptr_to(t);
			next();
			while (is("const") || is("volatile")) {
				next();
			}
		}
		if (is("[")) {
			next();
			count = parse_expr();
			expect("]");
			el = t;
			if (is("["))
				t = parse_declarator(t, &d, 2);
			(void)el;
		}
	}
have_type:
	if (t->kind == ARRAY && !count) {
		count = num(t->n);
		t = t->to;
	}
	if (accept("(")) {
		has_args = 1;
		args = parse_args(")");
	}
	el = t;
	while (el->kind == ARRAY)
		el = el->to;
	if (is_class(el))
		size_of(el);
	if (count) {
		if (is_class(count->type))
			count = to_builtin(count, 0);
		count = cast_ex(mk(UINT, 0), count);
		cookie = is_class(el) && special(el->cls, IMP_DTOR) ? 4 : 0;
	}
	name = count ? intern("operator new[]") : intern("operator new");
	f = 0;
	if (!global && is_class(el))
		f = memory_function(name, el->cls);
	if (!f)
		f = memory_function(name, 0);
	if (count && f->flags & F_BUILTIN && !f->over)
		f = memory_function(intern("operator new"), global || count || !is_class(el) ? 0 : el->cls);
	made = 0;
	if (count) {
		count = once(count, &made);
		size = binary_ex("*", mk(UINT, 0), count, num(size_of(t)));
		if (cookie)
			size = binary_ex("+", mk(UINT, 0), size, num(cookie));
	} else
		size = num_of(size_of(t), mk(UINT, 0));
	size = copy_ex(size);
	size->next = place;
	e = node(X_NAMES, mk(VOID, 0), 0, 0);
	e->sym = f;
	e = call_names(e, size);
	e = comma(made, e);
	if (count) {
		v = new_temp(ptr_to(t));
		p = var_ex(v);
		made = 0;
		if (cookie)
			made = comma(set_ex(deref(cast_ex(ptr_to(mk(UINT, 0)), p)), count), set_ex(p, cast_ex(ptr_to(t), binary_ex("+", ptr_to(mk(CHAR, 0)), byte_ptr(p), num(4)))));
		if (is_class(el) && special(el->cls, IMP_CTOR)) {
			struct Ex *n = t->kind == ARRAY ? binary_ex("*", mk(UINT, 0), count, num(size_of(t) / size_of(el))) : count;
			made = comma(made, vector_call("__vec_ctor", p, size_of(el), n, ctor_closure(el->cls)));
		}
		if (!made)
			return cast_ex(ptr_to(t), e);
		e = binary_ex("&&", mk(INT, 0), set_ex(p, cast_ex(ptr_to(t), e)), node(X_COMMA, mk(INT, 0), made, num(1)));
		return comma(e, var_ex(v));
	}
	if (!is_class(t) && !has_args)
		return cast_ex(ptr_to(t), e);
	v = new_temp(ptr_to(plain(t)));
	p = var_ex(v);
	cond_depth++;
	if (is_class(t)) {
		if (t->cls->abstract && 0)
			fail("abstract class", "");
		made = construct(deref(p), t->cls, args, 1);
	} else
		made = args ? set_ex(deref(p), convert(args, plain(t))) : set_ex(deref(p), cast_ex(plain(t), num(0)));
	cond_depth--;
	if (!made)
		return cast_ex(ptr_to(t), e);
	e = binary_ex("&&", mk(INT, 0), set_ex(p, cast_ex(ptr_to(plain(t)), e)), node(X_COMMA, mk(INT, 0), made, num(1)));
	return comma(e, cast_ex(ptr_to(t), var_ex(v)));
}
/* operator delete(void *) or (void *, unsigned) */
struct Sym *delete_function(struct Class *c, int array)
{
	struct Sym *f, *best = 0;
	struct Param *p;

	for (f = memory_function(array ? intern("operator delete[]") : intern("operator delete"), c); f; f = f->over) {
		if (f->kind != S_FUNC || !(p = f->type->params) || p->type->kind != PTR || p->type->to->kind != VOID)
			continue;
		if (!p->next)
			best = f;
		else if (!best && !p->next->next && is_integer(p->next->type))
			best = f;
	}
	if (array && (!best || best->flags & F_BUILTIN))
		return delete_function(0, 0);
	return best ? best : delete_function(0, 0);
}
struct Ex *delete_ex(int global)
{
	int array = 0;
	struct Ex *p, *before = 0, *e, *q, *args;
	struct Type *t;
	struct Sym *f, *d;

	if (accept("[")) {
		array = 1;
		if (!is("]"))
			parse_expr();
		expect("]");
	}
	p = parse_unary();
	if (is_class(p->type))
		p = to_builtin(p, 1);
	t = p->type;
	if (t->kind == ARRAY)
		t = decayed(t);
	if (t->kind != PTR)
		fail("delete needs a pointer", "");
	t = t->to;
	if (is_class(t) && !t->cls->state && !t->cls->body && !t->cls->tmpl)
		d = 0;
	else
		d = is_class(t) ? special(t->cls, IMP_DTOR) : 0;
	f = delete_function(is_class(t) && !global && (t->cls->state || t->cls->body) ? t->cls : 0, array);
	if (!d) {
		args = copy_ex(cast_ex(ptr_to(mk(VOID, 0)), p));
		if (f->type->params && f->type->params->next)
			args->next = num(is_class(t) ? t->cls->size : 1);
		return call_fn(f, 0, args, 0);
	}
	q = once(p, &before);
	if (array) {
		struct Ex *raw = cast_ex(ptr_to(mk(UINT, 0)), binary_ex("-", ptr_to(mk(CHAR, 0)), byte_ptr(q), num(4)));
		e = vector_call("__vec_dtor", q, size_of(t), deref(raw), whole_dtor(t->cls));
		e = comma(e, call_fn(f, 0, copy_ex(cast_ex(ptr_to(mk(VOID, 0)), raw)), 0));
	} else if (d->flags & F_VIRTUAL) {
		struct Ex *o = once(to_base(q, t->cls, d->vcls, 0), &before);
		e = 0;
		o = q;
		{
			struct Ex *b2 = 0, *b = once(to_base(q, t->cls, d->vcls, 0), &b2);
			e = node(X_CALL, mk(VOID, 0), code_ptr(vtable_entry(b, d->vcls, d->vslot), deleting_type(), d->vcls), 0);
			e->args = arg_list(copy_ex(b), num(1));
			e = comma(b2, e);
		}
	} else {
		args = copy_ex(cast_ex(ptr_to(mk(VOID, 0)), q));
		if (f->type->params && f->type->params->next)
			args->next = num(t->cls->size);
		e = comma(destroy(deref(q), 1), call_fn(f, 0, args, 0));
	}
	e = binary_ex("&&", mk(INT, 0), q, node(X_COMMA, mk(INT, 0), e, num(1)));
	return cast_ex(mk(VOID, 0), comma(before, e));
}
struct Ex *throw_ex(void)
{
	struct Ex *e, *p, *made;
	struct Sym *v;
	struct Type *t;

	runtime_used |= 2;
	if (is(";") || is(")") || is(":") || is(","))
		return text_ex("__eh_rethrow()", mk(VOID, 0));
	e = settle(parse_assign());
	t = plain(decayed(e->type));
	v = new_temp(ptr_to(t));
	p = var_ex(v);
	made = set_ex(p, text_ex(join3("__eh_alloc(", number(size_of(t)), ")"), ptr_to(t)));
	if (is_class(t))
		made = comma(made, copy_object(deref(p), e));
	else
		made = comma(made, set_ex(deref(p), convert(e, t)));
	return comma(made, text_ex(join3("__eh_throw(", v->cname, join3(", ", throw_info(t), ")")), mk(VOID, 0)));
}
struct Ex *dynamic_cast_ex(struct Type *t, struct Ex *e)
{
	struct Type *to = t->to, *from;
	struct Ex *p, *before = 0, *r;

	from = t->kind == REF ? e->type : decayed(e->type)->to;
	p = t->kind == REF ? addr(e) : e;
	if (to->kind != VOID && (!is_class(to) || !is_class(from)))
		fail("dynamic_cast wants classes", "");
	if (to->kind != VOID && derives(from->cls, to->cls))
		return t->kind == REF ? deref(to_base(p, from->cls, to->cls, 0)) : to_base(p, from->cls, to->cls, 1);
	complete(from->cls);
	if (from->cls->vfptr < 0 && to->kind != VOID && derives(to->cls, from->cls))
		return explicit_cast(e, t); /* no run-time type to look at */
	if (from->cls->vfptr < 0)
		fail("dynamic_cast wants a class with virtual functions", "");
	runtime_used |= 4;
	p = once(p, &before);
	r = node(X_CALL, ptr_to(mk(VOID, 0)), text_ex("__RTDynamicCast", mk(INT, 0)), 0);
	r->args = arg_list(copy_ex(cast_ex(ptr_to(mk(VOID, 0)), p)), arg_list(num(from->cls->vfptr), arg_list(copy_ex(cast_ex(ptr_to(mk(VOID, 0)), addr(type_info_of(plain(from))))),
	          arg_list(to->kind == VOID ? num(0) : copy_ex(cast_ex(ptr_to(mk(VOID, 0)), addr(type_info_of(plain(to))))), num(t->kind == REF)))));
	r = comma(before, cast_ex(ptr_to(to), r));
	return t->kind == REF ? deref(r) : r;
}

/* ---- the levels of an expression ---- */
struct Ex *primary(void)
{
	struct Qn q;
	struct Ex *e;
	struct Type *t;
	char *s = tok();
	int save, old;

	if (half || toks[pos].kind == T_PUNCT) {
		if (is("(")) {
			next();
			old = no_greater;
			no_greater = 0;
			e = parse_expr();
			no_greater = old;
			expect(")");
			if (e->op == X_NAMES)
				e = copy_ex(e);
			return e;
		}
		if (is("::")) {
			if (is_at(pos + 1, "new")) {
				pos += 2;
				return new_ex(1);
			}
			if (is_at(pos + 1, "delete")) {
				pos += 2;
				return delete_ex(1);
			}
		} else if (!is("~"))
			fail("an expression is expected", "");
	}
	if (toks[pos].kind == T_NUM) {
		next();
		return number_ex(s);
	}
	if (toks[pos].kind == T_CHAR) {
		int wide = *s == 'L', v = 0;
		char *p = s + 1 + wide;
		while (*p != '\'')
			v = v << 8 | (char_value(&p) & (wide ? 65535 : 255));
		if (!wide && v < 256)
			v = (signed char)v;
		next();
		e = num_of(v, wide ? wide_type : mk(CHAR, 0));
		return e;
	}
	if (toks[pos].kind == T_STR)
		return string_ex();
	if (toks[pos].kind == T_END)
		fail("the file ends inside an expression", "");
	if (toks[pos].key == K_OTHER) {
		if (accept("this"))
			return this_ex();
		if (accept("true"))
			return num_of(1, mk(BOOL, 0));
		if (accept("false"))
			return num_of(0, mk(BOOL, 0));
		if (accept("new"))
			return new_ex(0);
		if (accept("delete"))
			return delete_ex(0);
		if (accept("throw"))
			return throw_ex();
		if (is("static_cast") || is("const_cast") || is("reinterpret_cast") || is("dynamic_cast")) {
			next();
			expect("<");
			t = parse_type_id();
			if (!accept_greater())
				fail("'>' expected", "");
			expect("(");
			old = no_greater;
			no_greater = 0;
			e = parse_expr();
			no_greater = old;
			expect(")");
			if (*s == 'd')
				return dynamic_cast_ex(t, e);
			if (*s == 'r' && t->kind != REF && e->op != X_NAMES)
				return cast_ex(plain(t), e);
			return explicit_cast(e, t);
		}
		if (accept("typeid")) {
			expect("(");
			if (type_starts()) {
				t = parse_type_id();
				e = 0;
			} else {
				e = parse_expr();
				t = e->type;
			}
			expect(")");
			t = plain(t->kind == REF ? t->to : t);
			if (e && is_class(t)) {
				complete(t->cls);
				if (t->cls->vfptr >= 0) {
					runtime_used |= 4;
					return deref(cast_ex(ptr_to(type_info_type), text_ex(join3("__RTtypeid(", ex_text(addr(e)), join3(", ", number(t->cls->vfptr), ")")), ptr_to(mk(VOID, 0)))));
				}
			}
			return type_info_of(t);
		}
		if (is("__uuidof"))
			fail("not supported: ", s);
	}
	save = pos;
	if (toks[pos].key == K_BASE || type_starts()) { /* int(x), CString("a") */
		struct Specs sp;
		parse_specs(&sp, 0);
		if (is("(")) {
			next();
			return make_object(sp.type, parse_args(")"));
		}
		pos = save;
		fail("a type isn't a value", "");
	}
	parse_name(&q, 0);
	if (q.special == F_CONV) {
		int how = 9999;
		struct Class *c = q.in && q.in->kind == SC_CLASS ? q.in->cls : fn_class;
		struct Sym *y = c && fn_class ? find_conversion(c, q.conv, &how, fn ? fn->type->cv : 0, 0) : 0;
		if (!y)
			fail("no such conversion", "");
		expect("(");
		expect(")");
		return call_fn(y, deref(this_ex()), 0, q.exact);
	}
	if (q.special == F_DTOR) {
		expect("(");
		expect(")");
		e = destroy(deref(this_ex()), q.exact);
		return e ? e : num(0);
	}
	return name_value(&q, 0);
}
struct Ex *member_pointer_ex(void) /* &A::b */
{
	struct Qn q;
	int save = pos;
	struct Ex *e;
	struct Type *t;

	next();
	if (!is("::") && (toks[pos].kind != T_ID || toks[pos].key == K_OTHER || (!is_at(pos + 1, "::") && !is_at(pos + 1, "<")))) {
		pos = save;
		return 0;
	}
	parse_name(&q, 0);
	if (!q.sym || !q.in || q.in->kind != SC_CLASS || (q.sym->kind != S_FIELD && q.sym->kind != S_FUNC && q.sym->kind != S_TMPL) ||
	    (q.sym->kind == S_FUNC && q.sym->flags & F_STATIC && !q.sym->over) || is("(") || is("[") || is(".") || is("->")) {
		pos = save;
		return 0;
	}
	if (q.sym->kind == S_FIELD) {
		t = mk(MEMPTR, q.sym->type);
		t->cls = q.sym->scope->cls;
		{
			struct Sym *o;
			int n = 0;
			for (o = q.sym; o; o = o->outer)
				n += o->offset;
			e = num_of(n, t);
		}
		e->known = 0;
		return e;
	}
	e = node(X_NAMES, mk(VOID, 0), 0, 0);
	e->sym = q.sym;
	e->targs = q.targs;
	e->has_targs = q.has_targs;
	e->cls = q.in->cls;
	if (q.sym->kind == S_FUNC && !q.sym->over && !(q.sym->flags & F_STATIC)) {
		t = mk(MEMPTR, q.sym->type);
		t->cls = q.sym->scope->cls;
		return member_pointer(q.sym, t);
	}
	return e;
}
struct Ex *parse_unary(void)
{
	char *op = tok();
	struct Ex *e;
	struct Type *t;
	int save, old;

	if (half || toks[pos].kind == T_PUNCT) {
		if (is("&")) {
			e = member_pointer_ex();
			if (e)
				return e;
		}
		if (is("*") || is("&") || is("-") || is("+") || is("!") || is("~") || is("++") || is("--")) {
			if (*op == '~' && toks[pos + 1].kind == T_ID && is_at(pos + 2, "(") && fn_class && toks[pos + 1].s == fn_class->name)
				return postfix(primary());
			next();
			return unary(op, parse_unary());
		}
		if (is("(")) {
			save = pos;
			next();
			if (type_starts()) {
				old = no_greater;
				no_greater = 0;
				t = parse_type_id_or_not();
				no_greater = old;
				if (t && accept(")")) {
					if (is(")") || is(",") || is(";") || is("]") || (toks[pos].kind == T_PUNCT && !is("(") && !is("*") && !is("&") && !is("-") && !is("+") && !is("!") && !is("~") && !is("++") && !is("--") && !is("::")))
						t = 0; /* (T) isn't a cast here */
					else
						return explicit_cast(parse_unary(), t);
				}
			}
			pos = save;
		}
	} else if (accept("sizeof")) {
		save = pos;
		if (is("(")) {
			next();
			if (type_starts()) {
				t = parse_type_id();
				expect(")");
				return num_of(size_of(t->kind == REF ? t->to : t), mk(UINT, 0));
			}
			pos = save;
		}
		{
			struct Local *p = pending;
			e = settle(parse_unary());
			pending = p;
		}
		return num_of(size_of(e->type), mk(UINT, 0));
	}
	return postfix(primary());
}
struct Ex *pointer_to_member(void)
{
	struct Ex *a = parse_unary(), *b, *e;
	struct Type *t;
	char *op;

	while (is(".*") || is("->*")) {
		op = tok();
		next();
		b = parse_unary();
		if (*op == '-')
			a = deref(arrow(a));
		if (is_class(b->type))
			b = to_builtin(b, 0);
		t = b->type;
		if (t->kind != MEMPTR)
			fail("a pointer to a member is expected", "");
		a = addr(as_base(a, t->cls));
		if (t->to->kind == FUNC) {
			e = binary_ex(member_call_text, t->to, a, b);
			a = e;
			while (is(")")) /* (p->*f)(...) */
				break;
		} else {
			e = deref(cast_ex(ptr_to(t->to), binary_ex("+", ptr_to(mk(CHAR, 0)), byte_ptr(a), b)));
			a = e;
		}
	}
	return a;
}
char *levels[][5] = {{"*", "/", "%", 0}, {"+", "-", 0}, {"<<", ">>", 0}, {"<", ">", "<=", ">=", 0}, {"==", "!=", 0},
                     {"&", 0},           {"^", 0},      {"|", 0},        {"&&", 0},                 {"||", 0}};
struct Ex *parse_level(int n)
{
	struct Ex *a, *b;
	char *op;
	int i;

	if (n < 0)
		return pointer_to_member();
	a = parse_level(n - 1);
	for (;;) {
		op = 0;
		if (half || toks[pos].kind == T_PUNCT)
			for (i = 0; levels[n][i]; i++)
				if (is(levels[n][i]))
					op = levels[n][i];
		if (!op || (no_greater && *op == '>'))
			return a;
		next();
		if (n >= 8) {
			a = settle(a);
			if (is_class(a->type) && !operator_exists(op, a))
				a = to_builtin(a, 0);
			cond_depth++;
			b = parse_level(n - 1);
			cond_depth--;
		} else
			b = parse_level(n - 1);
		a = binary(op, a, b);
	}
}
struct Ex *condition_value(struct Ex *e)
{
	int how = 9999;
	struct Sym *s;

	e = settle(e);
	if (!is_class(e->type)) {
		if (e->type->kind == MEMPTR && e->type->to->kind != FUNC)
			return binary_ex("!=", mk(BOOL, 0), e, num(-1));
		return e;
	}
	s = find_conversion(e->type->cls, mk(BOOL, 0), &how, e->type->cv, 0);
	return s ? call_fn(s, e, 0, 0) : to_builtin(e, 0);
}
struct Ex *conditional(void)
{
	struct Ex *c = parse_level(9), *a, *b, *e;
	struct Type *x, *y, *t;
	int old;

	if (!is("?"))
		return c;
	next();
	c = condition_value(c);
	cond_depth++;
	old = no_greater;
	no_greater = 0;
	a = settle(parse_expr());
	no_greater = old;
	expect(":");
	b = settle(parse_assign());
	cond_depth--;
	if (c->known && !is_class(a->type) && !is_class(b->type) && a->known && b->known) {
		e = c->value ? a : b;
		return cast_ex(common_type(a->type, b->type), e);
	}
	x = decayed(a->type);
	y = decayed(b->type);
	if (x->kind == VOID || y->kind == VOID) {
		e = node(X_COND, mk(VOID, 0), c, cast_ex(mk(VOID, 0), a));
		e->c = cast_ex(mk(VOID, 0), b);
		return e;
	}
	if (is_class(x) || is_class(y)) {
		if (is_class(x) && is_class(y) && x->cls != y->cls)
			t = derives(x->cls, y->cls) ? y : derives(y->cls, x->cls) ? x : rank(a, plain(y), 1) >= 0 ? y : x;
		else if (is_class(x) && is_class(y))
			t = x;
		else {
			t = is_class(x) ? y : x; /* the side that isn't a class, if possible */
			if (rank(is_class(x) ? a : b, plain(t), 1) < 0 || (is_arith(t) && rank(is_class(x) ? b : a, plain(is_class(x) ? x : y), 1) >= 0))
				t = is_class(x) ? x : y;
		}
		cond_depth++;
		a = convert(a, plain(t));
		b = convert(b, plain(t));
		cond_depth--;
		if (is_class(t)) {
			e = node(X_COND, ptr_to(add_cv(t, y->cv | x->cv)), c, addr(a));
			e->c = addr(b);
			e = deref(e);
			e->lv = a->lv == 1 && b->lv == 1 ? 1 : 2;
			return e;
		}
	} else if (x->kind == PTR || y->kind == PTR) {
		if (x->kind != PTR)
			t = y;
		else if (y->kind != PTR)
			t = x;
		else
			t = x->to->kind == VOID ? x : y->to->kind == VOID ? y : is_class(x->to) && is_class(y->to) && derives(x->to->cls, y->to->cls) ? y : x;
		if (x->kind == PTR && y->kind == PTR && (x->to->cv | y->to->cv) != t->to->cv)
			t = ptr_to(add_cv(t->to, x->to->cv | y->to->cv));
		t = plain(t);
		a = convert(a, t);
		b = convert(b, t);
	} else if (same(plain(x), plain(y))) {
		t = plain(x);
		if (a->lv == 1 && b->lv == 1) {
			e = node(X_COND, ptr_to(add_cv(t, x->cv | y->cv)), c, addr(a));
			e->c = addr(b);
			if (is(")") || is(","))
				if (is_bits(a) || is_bits(b))
					goto value;
				else
					return deref(e);
		}
	} else {
		if ((!is_arith(x) && x->kind != ENUM && x->kind != MEMPTR) || (!is_arith(y) && y->kind != ENUM && y->kind != MEMPTR))
			fail("the two results of ? : don't go together", "");
		t = x->kind == MEMPTR ? x : y->kind == MEMPTR ? y : common_type(x, y);
	}
value:
	e = node(X_COND, t, c, a);
	e->c = b;
	return e;
}
struct Ex *parse_assign(void)
{
	struct Ex *a = conditional(), *b;
	char *op = tok();
	int n = length_of(op);

	if (!half && toks[pos].kind == T_PUNCT && op[n - 1] == '=' && !same_text(op, "==") && !same_text(op, "!=") && !same_text(op, "<=") && !same_text(op, ">=")) {
		next();
		if (a->op == X_NAMES)
			a = settle(a);
		b = parse_assign();
		return assign(op, a, b);
	}
	return a;
}
struct Ex *parse_expr(void)
{
	struct Ex *a = parse_assign(), *b;

	while (accept(",")) {
		a = settle(a);
		b = settle(parse_assign());
		if (is_class(a->type) || is_class(b->type)) {
			struct Ex *e = operator_exists(",", a) ? operator_call(",", a, b, 0) : 0;
			if (e) {
				a = e;
				continue;
			}
		}
		a = b->op == X_DEREF ? comma(a, b) : node(X_COMMA, b->type, a, b);
	}
	return a;
}
int parse_constant(void)
{
	struct Ex *e = conditional();

	if (!e->known)
		fail("a constant is expected", "");
	return e->value;
}
