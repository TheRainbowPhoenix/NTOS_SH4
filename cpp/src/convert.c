/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* Conversions, temporaries, calls and the choice among overloads */

struct Sym *fn;          /* being written, 0: file level */
struct Class *fn_class;  /* its this */
struct Buf *fn_code;
struct Sym *fn_locals;   /* all of them, by later */
struct Local *pending;   /* temporaries of the statement at hand */
int temp_count, cond_depth;

char *local_name(struct Sym *y)
{
	struct Sym *o;
	char *base = y->name ? y->name : "arg";
	int n = 1;

	if (y->cname)
		return y->cname;
	y->cname = base;
	o = find_in_space(global_scope, base, -1, 0);
	if ((o && (o->kind == S_FUNC || o->kind == S_VAR)) || same_text(base, "main"))
		y->cname = join3(base, "__", number(n++));
again:
	for (o = fn_locals; o; o = o->later)
		if (o != y && o->cname && same_text(o->cname, y->cname)) {
			y->cname = join3(base, "__", number(n++));
			goto again;
		}
	return y->cname;
}
struct Sym *add_local(char *name, struct Type *t, struct Scope *s)
{
	struct Sym *y = s ? declare(S_VAR, name, t, s) : new_sym(S_VAR, name, t, 0);

	y->flags = F_LOCAL;
	y->later = fn_locals;
	fn_locals = y;
	return y;
}
struct Sym *new_temp(struct Type *t)
{
	struct Sym *y = add_local(join("__t", number(++temp_count)), t->kind == REF ? ptr_to(t->to) : plain(t), 0);

	y->flags |= F_TEMP;
	y->cname = y->name;
	return y;
}
struct Ex *var_ex(struct Sym *y)
{
	struct Ex *e = node(X_VAR, y->type->kind == REF ? ptr_to(y->type->to) : y->type, 0, 0);

	e->sym = y;
	e->lv = 1;
	if (y->type->kind == REF)
		return deref(e);
	if (y->known && y->type->cv & CONST) {
		e->known = 1;
		e->value = y->value;
	}
	return e;
}
struct Ex *set_ex(struct Ex *a, struct Ex *b)
{
	struct Ex *e = node(X_SET, a->type, a, b);

	e->text = "=";
	return e;
}
int is_simple(struct Ex *e)
{
	return (e->op == X_VAR && e->sym->flags & F_LOCAL) || e->op == X_TEXT || e->known || (e->op == X_ADDR && e->a->op == X_VAR) ||
	       (e->op == X_CAST && is_simple(e->a));
}
/* e for looking at twice; *before is what has to happen first */
struct Ex *once(struct Ex *e, struct Ex **before)
{
	struct Sym *t;

	if (is_simple(e))
		return e;
	t = new_temp(e->type);
	*before = comma(*before, set_ex(var_ex(t), e));
	return var_ex(t);
}
struct Ex *binary_ex(char *op, struct Type *t, struct Ex *a, struct Ex *b)
{
	struct Ex *e = node(X_BIN, t, a, b);

	e->text = op;
	return e;
}
struct Ex *byte_ptr(struct Ex *p) { return cast_ex(ptr_to(mk(CHAR, 0)), p); }

/* ---- special members ---- */
enum { IMP_CTOR, IMP_COPY, IMP_ASSIGN, IMP_DTOR };
struct Sym *special(struct Class *c, int which);
int has_params(struct Sym *f, int n) /* can be called with n arguments */
{
	struct Param *p, *d = f->defs;

	for (p = f->type->params; p && n; p = p->next, n--)
		if (d)
			d = d->next;
	return n ? f->type->variadic : !p || (d && d->def) || p->def;
}
int is_ref_to_class(struct Type *t, struct Class *c) { return t->kind == REF && is_class(t->to) && t->to->cls == c; }
struct Sym *class_ctors(struct Class *c)
{
	complete(c);
	return find_here(c->scope, ctor_key, 0);
}
/* user-written or implicit; 0 if nothing has to be done */
struct Sym *special(struct Class *c, int which)
{
	struct Sym *f, *y;
	struct Type *t;
	struct Param *p;
	int i, needed;
	struct Type *ft;
	struct Sym *base_dtor = 0;

	complete(c);
	if (c->imp_done & 1 << which)
		return c->imp[which];
	for (f = find_here(c->scope, which == IMP_DTOR ? dtor_key : which == IMP_ASSIGN ? assign_key : ctor_key, 0); f; f = f->over) {
		if (f->kind != S_FUNC || (f->flags & F_IMPLICIT))
			continue;
		p = f->type->params;
		if (which == IMP_DTOR || (which == IMP_CTOR && has_params(f, 0)) ||
		    (which == IMP_COPY && p && is_ref_to_class(p->type, c) && has_params(f, 1)) ||
		    (which == IMP_ASSIGN && p && (is_ref_to_class(p->type, c) || (is_class(p->type) && p->type->cls == c))))
			break;
	}
	c->imp_done |= 1 << which;
	if (f)
		return c->imp[which] = f;
	if (which == IMP_CTOR && class_ctors(c)) {
		for (f = class_ctors(c); f && f->flags & F_IMPLICIT; f = f->over)
			;
		if (f) {
			c->imp_done &= ~(1 << which);
			return 0;
		}
	}
	needed = which == IMP_DTOR ? 0 : c->own_vfptr || c->vfptr >= 0 || c->vbptr >= 0;
	for (i = 0; !needed && i < c->base_count; i++)
		needed = special(c->bases[i].cls, which) != 0;
	for (y = c->fields; !needed && y; y = y->order) {
		for (t = y->type; t->kind == ARRAY; t = t->to)
			;
		if (is_class(t))
			needed = special(t->cls, which) != 0;
	}
	if (!needed)
		return 0;
	ft = mk(FUNC, mk(VOID, 0));
	if (which == IMP_COPY || which == IMP_ASSIGN) {
		ft->params = NEW(Param);
		ft->params->name = "from";
		ft->params->type = ref_to(with_cv(type_of_class(c), CONST));
		if (which == IMP_ASSIGN)
			ft->to = ref_to(type_of_class(c));
	}
	y = 0;
	if (which == IMP_DTOR) { /* virtual if a base has a virtual one */
		f = new_sym(S_FUNC, dtor_key, ft, c->scope);
		f->flags = F_VIRTUAL | F_DTOR;
		y = overridden(c, f);
		base_dtor = y;
	}
	f = declare(S_FUNC, which == IMP_DTOR ? dtor_key : which == IMP_ASSIGN ? assign_key : ctor_key, ft, c->scope);
	for (y = f->next; y && y->name != f->name; y = y->next)
		;
	f->over = y;
	y = which == IMP_DTOR ? base_dtor : 0;
	f->flags = F_IMPLICIT | F_INLINE | (which == IMP_DTOR ? F_DTOR : which == IMP_ASSIGN ? 0 : F_CTOR);
	f->number = which;
	if (y) {
		f->flags |= F_VIRTUAL;
		f->vcls = y->vcls;
		f->vslot = y->vslot;
	}
	return c->imp[which] = f;
}

/* ---- pointers to bases ---- */
struct Ex *to_base(struct Ex *p, struct Class *d, struct Class *b, int may_be_null)
{
	struct Path path;
	struct Ex *before = 0, *q, *r;
	struct Type *t = ptr_to(with_cv(type_of_class(b), p->type->to->cv));

	if (d == b)
		return p;
	if (!find_base(d, b, &path))
		fail("not a base class: ", b->name);
	if (!path.virt && !path.offset)
		return cast_ex(t, p);
	if (!path.virt) {
		if (!may_be_null)
			return cast_ex(t, binary_ex("+", ptr_to(mk(CHAR, 0)), byte_ptr(p), num(path.offset)));
		q = once(p, &before);
		r = cast_ex(t, binary_ex("+", ptr_to(mk(CHAR, 0)), byte_ptr(q), num(path.offset)));
	} else {
		q = once(p, &before);
		r = cast_ex(ptr_to(ptr_to(mk(INT, 0))), binary_ex("+", ptr_to(mk(CHAR, 0)), byte_ptr(q), num(d->vbptr)));
		r = deref(binary_ex("+", ptr_to(mk(INT, 0)), deref(r), num(vbase_index(d, path.virt) + 1)));
		r = binary_ex("+", ptr_to(mk(CHAR, 0)), binary_ex("+", ptr_to(mk(CHAR, 0)), byte_ptr(q), r), num(d->vbptr + path.offset));
		r = cast_ex(t, r);
	}
	if (may_be_null) {
		r = node(X_COND, t, q, r);
		r->c = cast_ex(t, num(0));
	}
	return comma(before, r);
}
struct Ex *from_base(struct Ex *p, struct Class *b, struct Type *t, int may_be_null)
{
	struct Path path;
	struct Ex *before = 0, *q, *r;

	if (!find_base(t->to->cls, b, &path))
		return cast_ex(t, p);
	if (path.virt)
		fail("a virtual base can't be cast down", "");
	if (!path.offset)
		return cast_ex(t, p);
	q = may_be_null ? once(p, &before) : p;
	r = cast_ex(t, binary_ex("-", ptr_to(mk(CHAR, 0)), byte_ptr(q), num(path.offset)));
	if (may_be_null) {
		r = node(X_COND, t, q, r);
		r->c = cast_ex(t, num(0));
	}
	return comma(before, r);
}
/* an object seen as its base */
struct Ex *as_base(struct Ex *obj, struct Class *b)
{
	struct Ex *e;

	if (obj->type->cls == b)
		return obj;
	e = deref(to_base(addr(obj), obj->type->cls, b, 0));
	e->lv = obj->lv;
	return e;
}

/* ---- how well does it fit?  0 exactly, more is worse, -1 not at all ---- */
int rank(struct Ex *e, struct Type *to, int user);
struct Type *decayed(struct Type *t) { return t->kind == ARRAY ? ptr_to(t->to) : t->kind == FUNC ? ptr_to(t) : t; }
int is_null(struct Ex *e)
{
	if (e->op == X_CAST && e->type->kind == PTR && e->type->to->kind == VOID && e->a->known && !e->a->value)
		return 1; /* C's NULL */
	return e->known && !e->value && is_integer(e->type) && e->op != X_VAR;
}
int rank_pointer(struct Type *from, struct Type *to, int is_string)
{
	int extra = 0;
	struct Path p;
	struct Type *f = from->to, *t = to->to;

	if (f->kind == FUNC || t->kind == FUNC)
		return same(f, t) ? 0 : t->kind == VOID ? 29 : -1;
	if (f->cv & ~t->cv)
		extra = is_string ? 2 : 60;
	else if (f->cv != t->cv)
		extra = 1;
	f = plain(f);
	t = plain(t);
	if (same(f, t))
		return extra;
	while (f->kind == PTR && t->kind == PTR) { /* T ** to const T ** and the like */
		f = plain(f->to);
		t = plain(t->to);
		if (same(f, t))
			return extra + 60;
	}
	if (t->kind == VOID)
		return 29 + extra;
	if (is_class(f) && is_class(t) && find_base(f->cls, t->cls, &p))
		return 20 + (p.depth > 7 ? 7 : p.depth) + extra;
	if (f->kind == ARRAY && t->kind == ARRAY && same(plain(f->to), plain(t->to)))
		return extra;
	return -1;
}
int rank_simple(struct Type *f, struct Type *t)
{
	int size;

	if (f->kind == t->kind)
		return f->kind == ENUM && f->sym != t->sym ? 40 : 0;
	if (t->kind == ENUM)
		return is_integer(f) ? 40 : -1;
	if (f->kind == ENUM)
		return t->kind == INT ? 10 : 20;
	size = f->kind == BOOL || f->kind == CHAR || f->kind == SCHAR || f->kind == UCHAR || f->kind == SHORT || f->kind == USHORT || f->kind == WCHAR;
	if ((t->kind == INT && size) || (t->kind == DOUBLE && f->kind == FLOAT))
		return 10;
	return 20;
}
struct Sym *pick_function(struct Ex *set, struct Type *want);
/* conversion functions of a class and its bases, best first */
struct Sym *find_conversion(struct Class *c, struct Type *to, int *how, int is_const, int depth)
{
	struct Sym *f, *best = 0, *g;
	struct Ex e;
	int i, r;

	complete(c);
	for (f = find_here(c->scope, conv_key, 0); f; f = f->over) {
		if (f->kind != S_FUNC)
			continue;
		e = *text_ex("", f->type->to->kind == REF ? f->type->to->to : f->type->to);
		e.lv = f->type->to->kind == REF;
		r = to ? rank(&e, to, 0) : is_class(e.type) ? -1 : 0;
		if (r < 0)
			continue;
		if (is_const && !(f->type->cv & CONST))
			r += 60;
		else if (!is_const && f->type->cv & CONST)
			r++;
		if (!best || r < *how) {
			best = f;
			*how = r;
		}
	}
	for (i = 0; i < c->base_count; i++) {
		r = 9999;
		g = find_conversion(c->bases[i].cls, to, &r, is_const, depth + 1);
		if (g && (!best || r < *how)) {
			best = g;
			*how = r;
		}
	}
	return best;
}
struct Sym *best_ctor(struct Class *c, struct Ex *args, int may_explicit, int user, int *how);
int rank(struct Ex *e, struct Type *to, int user)
{
	struct Type *f = e->type, *t = to;
	struct Path p;
	struct Ex x;
	int r, how;

	if (e->op == X_NAMES)
		return pick_function(e, to->kind == REF && (to->to->kind == PTR || to->to->kind == MEMPTR) ? plain(to->to) : to) ? 0 : -1;
	if (to->kind == REF) {
		t = to->to;
		if (t->kind == ARRAY || t->kind == FUNC)
			return same(f, t) || (f->kind == ARRAY && t->kind == ARRAY && same(plain(f->to), plain(t->to)) && f->n == t->n) ? 0 : -1;
		r = -1;
		if (f->kind != ARRAY || t->kind == ARRAY) {
			if (same(plain(f), plain(t)))
				r = 0;
			else if (is_class(f) && is_class(t) && find_base(f->cls, t->cls, &p))
				r = 20 + (p.depth > 8 ? 8 : p.depth);
		}
		if (r >= 0) {
			if (f->cv & ~t->cv)
				return r + 60;
			if (e->lv == 1)
				return r + (f->cv != t->cv);
			if (t->cv & CONST)
				return r + 1;
			return is_class(f) ? r + 3 : -1;
		}
		if (is_class(f) && user) { /* operator T & */
			how = 9999;
			if (find_conversion(f->cls, to, &how, f->cv & CONST, 0))
				return 100 + how;
		}
		if (!(t->cv & CONST))
			return -1;
		return (r = rank(e, plain(t), user)) < 0 ? -1 : r + 1;
	}
	if (is_class(t)) {
		if (is_class(f) && (f->cls == t->cls || find_base(f->cls, t->cls, &p)))
			return f->cls == t->cls ? 0 : 20 + p.depth;
		if (!user)
			return -1;
		x = *e;
		x.next = 0;
		how = 9999;
		if (best_ctor(t->cls, &x, 0, 0, &how))
			return 100 + how;
		if (is_class(f) && find_conversion(f->cls, t, &how, f->cv & CONST, 0))
			return 100 + how;
		return -1;
	}
	if (is_class(f)) {
		how = 9999;
		return user && find_conversion(f->cls, to, &how, f->cv & CONST, 0) ? 100 + how : -1;
	}
	f = decayed(f);
	if (t->kind == VOID)
		return 0;
	if (t->kind == PTR) {
		if (f->kind == PTR && !is_null(e))
			return rank_pointer(f, t, e->op == X_STR);
		return is_null(e) ? 25 : -1;
	}
	if (f->kind == PTR && is_arith(t) && is_null(e))
		return 26; /* NULL where 0 is meant */
	if (t->kind == MEMPTR)
		return f->kind == MEMPTR ? (same(plain(f->to), plain(t->to)) || f->to->kind == FUNC) && derives(t->cls, f->cls) ? same(plain(f), plain(t)) ? 0 : 20 : -1 : is_null(e) ? 25 : -1;
	if (t->kind == BOOL && (f->kind == PTR || f->kind == MEMPTR))
		return 35;
	if ((is_arith(t) || t->kind == ENUM) && (is_arith(f) || f->kind == ENUM))
		return rank_simple(f, t);
	return -1;
}

/* ---- calls ---- */
struct Ex *convert(struct Ex *e, struct Type *to);
struct Ex *call_fn(struct Sym *f, struct Ex *obj, struct Ex *args, int directly);
struct Ex *construct(struct Ex *where, struct Class *c, struct Ex *args, int may_explicit);
void add_pending(struct Sym *temp, struct Ex *made)
{
	struct Local *l;
	struct Sym *flag;

	if (!special(temp->type->cls, IMP_DTOR))
		return;
	l = NEW(Local);
	l->var = temp;
	l->next = pending;
	pending = l;
	if (cond_depth) {
		flag = new_temp(mk(INT, 0));
		l->flag = temp_count;
		if (made && made->op == X_DEREF)
			made->a = comma(set_ex(var_ex(flag), num(1)), made->a);
	}
}
struct Ex *temp_object(struct Sym *t, struct Ex *call)
{
	struct Ex *e = deref(call);

	e->lv = 2;
	e->temp = t;
	add_pending(t, e);
	return e;
}
/* the temporary isn't needed: its maker works on where instead */
struct Ex *made_at(struct Ex *e, struct Ex *where)
{
	struct Local **l;
	struct Ex *a, *call, **root = &e->a, *n;
	char *flag;

	for (l = &pending; *l; l = &(*l)->next)
		if ((*l)->var == e->temp) {
			if ((*l)->flag) {
				flag = join("__t", number((*l)->flag));
				for (; (*root)->op == X_COMMA; root = &(*root)->b)
					if ((*root)->a->op == X_SET && (*root)->a->a->op == X_VAR && same_text((*root)->a->a->sym->name, flag)) {
						*root = (*root)->b;
						break;
					}
			}
			*l = (*l)->next;
			break;
		}
	e->temp->flags |= F_DEFINED; /* never declared */
	for (call = e->a; call->op == X_COMMA; call = call->b)
		;
	if (call->op != X_CALL)
		fail("internal: temporary", "");
	for (root = &call->args; *root; root = &(*root)->next) {
		a = *root;
		if (a->op == X_ADDR && a->a->op == X_VAR && a->a->sym == e->temp) {
			n = a->next;
			*root = copy_ex(addr(where));
			(*root)->next = n;
			return e->a;
		}
	}
	fail("internal: temporary not found", "");
	return 0;
}
struct Ex *copy_object(struct Ex *where, struct Ex *from);
struct Ex *object_arg(struct Ex *e, struct Type *t) /* by value: the address of a copy */
{
	struct Sym *v;
	struct Ex *x;

	if (e->temp && e->type->cls == t->cls)
		return cast_ex(ptr_to(plain(t)), e->a);
	x = convert(e, plain(t));
	if (x->temp)
		return x->a;
	v = new_temp(t);
	x = copy_object(var_ex(v), x);
	x = deref(comma(x, addr(var_ex(v))));
	add_pending(v, x);
	return x->a;
}
struct Ex *to_bool(struct Ex *e)
{
	if (e->type->kind == BOOL)
		return e;
	if (e->known)
		return num_of(e->value != 0, mk(BOOL, 0));
	return binary_ex("!=", mk(BOOL, 0), e, num(0));
}
struct Ex *convert(struct Ex *e, struct Type *to)
{
	struct Type *f = e->type, *t = to;
	struct Path p;
	struct Sym *s, *v;
	struct Ex *x;
	int how = 9999;

	if (e->op == X_NAMES && to->kind == REF && (to->to->kind == PTR || to->to->kind == MEMPTR)) {
		t = plain(to->to);
		v = new_temp(t);
		return comma(set_ex(var_ex(v), convert(e, t)), cast_ex(ptr_to(t), addr(var_ex(v))));
	}
	if (e->op == X_NAMES) {
		s = pick_function(e, to);
		if (!s)
			fail("no such overload of ", e->sym->name);
		x = var_ex(s);
		x->lv = 0;
		if (to->kind == MEMPTR)
			return member_pointer(s, to);
		return to->kind == REF || to->kind == PTR ? addr(x) : x;
	}
	if (to->kind == REF) {
		t = to->to;
		if (t->kind == ARRAY || t->kind == FUNC)
			return addr(e);
		if (f->kind != ARRAY) {
			if (same(plain(f), plain(t)) && e->lv)
				return cast_ex(ptr_to(t), addr(e));
			if (is_class(f) && is_class(t) && find_base(f->cls, t->cls, &p))
				return cast_ex(ptr_to(t), to_base(addr(e), f->cls, t->cls, 0));
		}
		if (is_class(f)) {
			s = find_conversion(f->cls, to, &how, f->cv & CONST, 0);
			if (s && s->type->to->kind == REF)
				return convert(call_fn(s, e, 0, 0), to);
		}
		x = convert(e, plain(t));
		if (is_class(t))
			return cast_ex(ptr_to(t), addr(x));
		v = new_temp(t);
		return comma(set_ex(var_ex(v), x), cast_ex(ptr_to(t), addr(var_ex(v))));
	}
	if (is_class(t)) {
		if (is_class(f) && f->cls == t->cls)
			return e;
		if (is_class(f) && find_base(f->cls, t->cls, &p))
			return as_base(e, t->cls);
		x = copy_ex(e);
		if (best_ctor(t->cls, x, 0, 1, &how)) {
			v = new_temp(t);
			return temp_object(v, construct(var_ex(v), t->cls, x, 0));
		}
		if (is_class(f) && (s = find_conversion(f->cls, t, &how, f->cv & CONST, 0)))
			return convert(call_fn(s, e, 0, 0), to);
		fail("no conversion to class ", t->cls->name);
	}
	if (is_class(f)) {
		s = find_conversion(f->cls, t->kind == VOID ? 0 : to, &how, f->cv & CONST, 0);
		if (t->kind == VOID)
			return e;
		if (!s)
			fail("no conversion from class ", f->cls->name);
		return convert(call_fn(s, e, 0, 0), to);
	}
	if (t->kind == BOOL)
		return to_bool(e);
	if (t->kind == PTR && f->kind == PTR && is_class(t->to) && is_class(f->to) && t->to->cls != f->to->cls && find_base(f->to->cls, t->to->cls, &p))
		return cast_ex(t, to_base(e, f->to->cls, t->to->cls, 1));
	if (t->kind == MEMPTR && t->to->kind != FUNC && is_null(e))
		return num_of(-1, t);
	if (same(plain(t), plain(f)) && e->op != X_BIN) {
		if (e->lv) {
			x = copy_ex(e);
			x->lv = 0;
			return x;
		}
		return e;
	}
	if (t->kind == VOID)
		return e;
	return cast_ex(plain(t), e);
}
struct Ex *default_arg(struct Sym *f, struct Param *p);
/* the arguments as the parameters want them */
struct Ex *match_args(struct Sym *f, struct Type *t, struct Ex *args)
{
	struct Ex *first = 0, **last = &first, *a, *n;
	struct Param *p = t->params, *d = f ? f->defs : 0;

	for (a = args; a || p; a = n) {
		n = a ? a->next : 0;
		if (!p) {
			if (!t->variadic)
				fail("too many arguments", f ? join(" for ", f->name) : "");
			if (is_class(a->type) && is_plain_data(a->type))
				a = copy_ex(a);
			else if (is_class(a->type)) { /* Microsoft hands over the bytes; one word will do for CString and the like */
				a = a->type->cls->size <= 4 ? deref(cast_ex(ptr_to(mk(INT, 0)), addr(a))) : addr(a);
			} else if (a->type->kind == FLOAT)
				a = cast_ex(mk(DOUBLE, 0), a);
			else
				a = a->op == X_NAMES ? convert(a, ptr_to(a->sym->type)) : copy_ex(a);
		} else {
			if (!a) {
				a = default_arg(f, d && d->def ? d : p);
			}
			a = is_class(p->type) && is_plain_data(p->type) ? convert(a, plain(p->type)) : is_class(p->type) ? object_arg(a, p->type) : convert(a, p->type->kind == ARRAY || p->type->kind == FUNC ? c_param(p->type) : p->type);
			a = copy_ex(a);
			p = p->next;
			if (d)
				d = d->next;
		}
		a->next = 0;
		*last = a;
		last = &a->next;
	}
	return first;
}
/* the value of a call: a reference is followed, an object is in its temporary */
/* handed over as its bytes, as in C */
int is_plain_data(struct Type *t)
{
	complete(t->cls);
	return t->cls->state == 2 && !special(t->cls, IMP_COPY) && !special(t->cls, IMP_DTOR);
}
struct Ex *finish_call(struct Ex *callee, struct Type *t, struct Ex *obj, struct Ex *args)
{
	struct Ex *e;
	struct Sym *v = 0;

	if (is_class(t->to) && !obj && is_plain_data(t->to)) {
		v = new_temp(t->to);
		e = node(X_CALL, plain(t->to), callee, 0);
		e->args = args;
		e = deref(comma(set_ex(var_ex(v), e), addr(var_ex(v))));
		e->lv = 2;
		return e;
	}
	if (is_class(t->to)) {
		v = new_temp(t->to);
		args = arg_list(copy_ex(addr(var_ex(v))), args);
	}
	if (obj)
		args = arg_list(copy_ex(obj), args);
	e = node(X_CALL, is_class(t->to) ? ptr_to(t->to) : t->to->kind == REF ? ptr_to(t->to->to) : t->to, callee, 0);
	e->args = args;
	if (v)
		return temp_object(v, e);
	if (c_value(t->to) != t->to)
		e = node(X_CAST, e->type, e, 0);
	return t->to->kind == REF ? deref(e) : e;
}
/* (*(type *)code)(this, ...) */
struct Ex *code_ptr(struct Ex *code, struct Type *t, struct Class *c)
{
	struct Ex *e = node(X_TEXT, ptr_to(t), 0, 0);
	char *proto = c_decl(c_returned(t->to, c), join("(*)", c_params(t, c)));

	e->text = join(join3("(", proto, ")("), join(ex_text(code), ")"));
	return e;
}
struct Ex *vtable_entry(struct Ex *p, struct Class *c, int slot)
{
	struct Ex *t = cast_ex(ptr_to(ptr_to(ptr_to(mk(VOID, 0)))), binary_ex("+", ptr_to(mk(CHAR, 0)), byte_ptr(p), num(c->vfptr)));

	return deref(binary_ex("+", ptr_to(ptr_to(mk(VOID, 0))), deref(t), num(slot)));
}
struct Ex *call_fn(struct Sym *f, struct Ex *obj, struct Ex *args, int directly)
{
	struct Class *c = this_of(f);
	struct Ex *before = 0, *p = 0, *e, *callee;

	if (f->type->kind != FUNC)
		fail("not a function: ", f->name);
	args = match_args(f, f->type, args);
	if (!c) {
		e = finish_call(var_ex(f), f->type, 0, args);
		if (obj && !is_simple(addr(obj)) && obj->op != X_DEREF)
			e = comma(obj, e);
		return e;
	}
	if (!obj)
		fail("this function needs an object: ", f->name);
	p = to_base(addr(obj), obj->type->cls, c, 0);
	p = cast_ex(ptr_to(type_of_class(c)), p);
	if (f->flags & F_VIRTUAL && !directly && obj->op != X_VAR) {
		p = to_base(once(p, &before), c, f->vcls, 0);
		p = once(p, &before);
		callee = code_ptr(vtable_entry(p, f->vcls, f->vslot), f->type, f->vcls);
	} else
		callee = var_ex(f);
	e = finish_call(callee, f->type, p, args);
	if (!before)
		return e;
	if (e->op == X_DEREF) {
		e->a = comma(before, e->a);
		return e;
	}
	return comma(before, e);
}

/* ---- objects ---- */
struct Ex *vector_call(char *name, struct Ex *p, int size, struct Ex *n, struct Sym *f)
{
	struct Ex *e = node(X_CALL, ptr_to(mk(VOID, 0)), text_ex(name, mk(INT, 0)), 0);
	struct Ex *g = cast_ex(ptr_to(mk(VOID, 0)), addr(var_ex(f)));

	runtime_used |= 1;
	g->next = 0;
	e->args = arg_list(copy_ex(byte_ptr(p)), arg_list(num(size), arg_list(copy_ex(n), g)));
	return e;
}
int elements(struct Type **t)
{
	int n = 1;

	for (; (*t)->kind == ARRAY; *t = (*t)->to)
		n *= (*t)->n;
	return n;
}
struct Ex *construct(struct Ex *where, struct Class *c, struct Ex *args, int may_explicit)
{
	struct Sym *f;
	struct Ex *e;
	int how = 9999;

	complete(c);
	if (c->state != 2)
		fail("this class isn't complete: ", c->name);
	if (!args) {
		f = special(c, IMP_CTOR);
		if (!f) {
			if (class_ctors(c) && !(class_ctors(c)->flags & F_IMPLICIT))
				fail("no constructor without arguments in ", c->name);
			return 0;
		}
	} else if (!args->next && is_class(args->type) && args->type->cls == c && !special(c, IMP_COPY))
		return set_ex(where, args);
	else {
		if (args && !args->next && is_class(args->type) && derives(args->type->cls, c))
			special(c, IMP_COPY);
		f = best_ctor(c, args, may_explicit, 1, &how);
		if (!f && !args->next && is_class(args->type) && derives(args->type->cls, c))
			return set_ex(where, as_base(args, c));
	}
	if (!f)
		fail("no constructor fits for ", c->name);
	args = match_args(f, f->type, args);
	if (wants_whole(f)) {
		struct Ex **l;
		for (l = &args; *l; l = &(*l)->next)
			;
		*l = num(1);
	}
	e = node(X_CALL, ptr_to(type_of_class(c)), var_ex(f), 0);
	e->args = arg_list(copy_ex(addr(where)), args);
	return e;
}
struct Ex *copy_object(struct Ex *where, struct Ex *from)
{
	if (from->temp && from->type->cls == where->type->cls)
		return made_at(from, where);
	return construct(where, where->type->cls, copy_ex(from), 1);
}
struct Ex *destroy(struct Ex *obj, int directly)
{
	struct Type *t = obj->type;
	int n = elements(&t);
	struct Sym *d;
	struct Ex *e, *p, *before = 0;

	if (!is_class(t) || !(d = special(t->cls, IMP_DTOR)))
		return 0;
	if (t != obj->type)
		return vector_call("__vec_dtor", addr(obj), size_of(t), num(n), whole_dtor(t->cls));
	if (d->flags & F_VIRTUAL && !directly) {
		p = once(to_base(once(addr(obj), &before), t->cls, d->vcls, 0), &before);
		e = node(X_CALL, mk(VOID, 0), code_ptr(vtable_entry(p, d->vcls, d->vslot), deleting_type(), d->vcls), 0);
		e->args = arg_list(copy_ex(p), num(0));
		return comma(before, e);
	}
	d = whole_dtor(t->cls);
	e = node(X_CALL, mk(VOID, 0), var_ex(d), 0);
	e->args = copy_ex(addr(obj));
	return e;
}

/* ---- overloads ---- */
#define ARGS_MAX 32
struct Cand {
	struct Sym *f;
	int ranks[ARGS_MAX], total;
	struct Sym *from_tmpl;
	int hidden;
};
struct Sym *function_instance(struct Sym *t, struct Targ *given, struct Ex *args, struct Type *want);
int judge(struct Cand *c, struct Ex *obj, struct Ex *args, int user)
{
	struct Type *t = c->f->type;
	struct Param *p = t->params, *d = c->f->defs;
	struct Class *k = this_of(c->f);
	struct Path path;
	int n = 0, r;

	c->total = 0;
	if (t->kind != FUNC)
		return 0;
	if (k && !(c->f->flags & F_CTOR)) {
		r = 0;
		if (!obj)
			r = 70;
		else {
			if (!is_class(obj->type) || !find_base(obj->type->cls, k, &path))
				return 0;
			if (obj->type->cv & ~t->cv)
				r = 60;
			else if (obj->type->cv != t->cv)
				r = 1;
		}
		c->ranks[n++] = r;
		c->total = r;
	} else
		c->ranks[n++] = 0;
	for (; args; args = args->next) {
		if (!p) {
			if (!t->variadic)
				return 0;
			r = 1000;
		} else {
			r = rank(args, p->type->kind == ARRAY || p->type->kind == FUNC ? c_param(p->type) : p->type, user);
			if (r < 0)
				return 0;
			p = p->next;
			if (d)
				d = d->next;
		}
		if (n < ARGS_MAX)
			c->ranks[n++] = r;
		c->total += r;
	}
	if (p && !(p->def || (d && d->def)))
		return 0;
	while (n < ARGS_MAX)
		c->ranks[n++] = 0;
	return 1;
}
int better(struct Cand *a, struct Cand *b)
{
	int i, more = 0, less = 0;

	for (i = 0; i < ARGS_MAX; i++)
		if (a->ranks[i] < b->ranks[i])
			more = 1;
		else if (a->ranks[i] > b->ranks[i])
			less = 1;
	if (more != less)
		return more;
	if (more && a->total != b->total)
		return a->total < b->total;
	if (!a->from_tmpl != !b->from_tmpl)
		return !a->from_tmpl;
	if (a->from_tmpl)
		return more_special(a->from_tmpl, b->from_tmpl);
	/* a member of the derived class hides that of the base */
	if (a->f->scope != b->f->scope && a->f->scope && b->f->scope && a->f->scope->kind == SC_CLASS && b->f->scope->kind == SC_CLASS)
		return derives(a->f->scope->cls, b->f->scope->cls);
	return a->f->body && !b->f->body;
}
struct Type *enum_only; /* an operator on this enum and no class: only functions that take the enum count */
int takes_enum(struct Type *f)
{
	struct Param *p;
	struct Type *t;

	for (p = f->params; p; p = p->next) {
		t = p->type->kind == REF ? p->type->to : p->type;
		if (t->kind == ENUM && t->sym == enum_only->sym)
			return 1;
	}
	return 0;
}
struct Sym *best_of(struct Sym *set, struct Ex *obj, struct Ex *args, struct Targ *targs, int has_targs, int may_explicit, int user, struct Cand *best)
{
	struct Cand c;
	struct Sym *g;

	for (; set; set = set->over) {
		if (set->kind == S_VAR || set->kind == S_TYPE)
			continue;
		if (!may_explicit && set->flags & F_EXPLICIT)
			continue;
		c.from_tmpl = 0;
		if (set->kind == S_TMPL) {
			g = function_instance(set, targs, args, 0);
			if (!g)
				continue;
			c.f = g;
			c.from_tmpl = set;
		} else {
			if (has_targs)
				continue;
			c.f = set;
		}
		if (c.f == best->f || (enum_only && !takes_enum(c.f->type)))
			continue;
		if (!judge(&c, obj, args, user))
			continue;
		/* a friend of a template class that has no body means the template of that name */
		if (best->f && c.f->flags & F_FRIEND && !c.f->body && best->f->targs)
			continue;
		if (best->f && best->f->flags & F_FRIEND && !best->f->body && c.f->targs)
			best->f = 0;
		if (!best->f || better(&c, best))
			*best = c;
	}
	return best->f;
}
struct Sym *best_ctor(struct Class *c, struct Ex *args, int may_explicit, int user, int *how)
{
	struct Cand best;
	struct Sym *f;

	special(c, IMP_COPY);
	best.f = 0;
	f = best_of(class_ctors(c), 0, args, 0, 0, may_explicit, user, &best);
	if (f)
		*how = best.total;
	else if (args && !args->next && is_class(args->type) && args->type->cls == c) {
		*how = 0; /* copied as bytes */
		return special(c, IMP_COPY);
	}
	return f;
}
/* the namespaces of the arguments join in */
struct Sym *best_with_arguments(char *name, struct Sym *set, struct Ex *obj, struct Ex *args, struct Targ *targs, int has_targs, struct Cand *best)
{
	struct Ex *a;
	struct Type *t;
	struct Scope *s, *seen = 0;
	struct Sym *y;

	best_of(set, obj, args, targs, has_targs, 1, 1, best);
	if (set && set->scope && set->scope->kind == SC_CLASS)
		return best->f;
	for (s = cur; s; s = s->up) { /* using namespace: more of the same name */
		int i;
		for (i = 0; i < s->uses; i++) {
			y = find_here(s->use[i], name, -1);
			if (y && y != set && (y->kind == S_FUNC || y->kind == S_TMPL))
				best_of(y, obj, args, targs, has_targs, 1, 1, best);
		}
	}
	for (a = args; a; a = a->next) {
		for (t = a->type; t->kind == PTR || t->kind == ARRAY || t->kind == REF; t = t->to)
			;
		s = is_class(t) ? t->cls->sym->scope : t->kind == ENUM ? t->sym->scope : 0;
		while (s && s->kind != SC_GLOBAL)
			s = s->up;
		if (!s || s == seen)
			continue;
		seen = s;
		y = find_here(s, name, -1);
		if (y && y != set && (y->kind == S_FUNC || y->kind == S_TMPL))
			best_of(y, obj, args, targs, has_targs, 1, 1, best);
	}
	return best->f;
}
struct Sym *pick_function(struct Ex *set, struct Type *want)
{
	struct Sym *f, *g;
	struct Type *t = want->kind == PTR || want->kind == REF || want->kind == MEMPTR ? want->to : want;

	if (want->kind == VOID || (t->kind != FUNC && !set->sym->over && set->sym->kind == S_FUNC))
		return t->kind == VOID || want->kind == VOID || want->kind == BOOL ? set->sym : 0;
	if (t->kind != FUNC)
		return 0;
	for (f = set->sym; f; f = f->over)
		if (f->kind == S_FUNC && same(f->type->to, t->to) && f->type->variadic == t->variadic && (same_params(f->type, t) || (want->kind != MEMPTR && same_params(with_cv(f->type, 0), with_cv(t, 0)))))
			return f;
	for (f = set->sym; f; f = f->over)
		if (f->kind == S_TMPL && (g = function_instance(f, set->targs, 0, t)))
			return g;
	return 0;
}
struct Ex *call_names(struct Ex *set, struct Ex *args)
{
	struct Cand best;
	struct Sym *f;
	struct Ex *obj = set->a, *a;
	struct Buf b;

	best.f = 0;
	f = best_with_arguments(set->text ? set->text : set->sym->name, set->sym, obj, args, set->targs, set->has_targs, &best);
	if (!f) {
		b.p = 0;
		b.n = b.cap = b.temp = 0;
		puts_to(&b, set->text ? set->text : set->sym->name);
		put(&b, '(');
		for (a = args; a; a = a->next) {
			puts_to(&b, a->op == X_NAMES ? "function" : is_depend(a->type) ? "?" : type_text(a->type));
			puts_to(&b, a->next ? ", " : "");
		}
		put(&b, ')');
		fail("no function fits: ", text(&b));
	}
	if (this_of(f) && !obj)
		fail("this function needs an object: ", f->name);
	return call_fn(f, obj, args, set->exact);
}
