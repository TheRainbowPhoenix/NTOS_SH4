/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* File level declarations, tables of virtual functions, type information, and the order of the output */

struct Sym *used_list, *work, *work_last;
struct Sym *init_locals;
int init_temps, init_eh;
struct Init_state {
	struct Sym *locals;
	struct Buf *code;
	struct Sym *fn;
	struct Class *cls;
	struct Local *pending;
	int temps, tried;
};
void init_begin(struct Init_state *s, struct Buf *to)
{
	s->locals = fn_locals;
	s->code = fn_code;
	s->temps = temp_count;
	s->fn = fn;
	s->cls = fn_class;
	s->pending = pending;
	s->tried = has_try;
	fn = 0;
	fn_class = 0;
	pending = 0;
	has_try = 0;
	fn_locals = init_locals;
	temp_count = init_temps;
	fn_code = to;
}
void init_end(struct Init_state *s)
{
	init_locals = fn_locals;
	init_temps = temp_count;
	fn_locals = s->locals;
	fn_code = s->code;
	temp_count = s->temps;
	fn = s->fn;
	fn_class = s->cls;
	pending = s->pending;
	has_try = s->tried;
}

void queue(struct Sym *f)
{
	if (f->state)
		return;
	f->state = 1;
	f->later = 0;
	if (work_last)
		work_last->later = f;
	else
		work = f;
	work_last = f;
}
void define_static(struct Sym *y);
struct Queued { /* functions made from templates are chained by later already */
	struct Sym *f;
	struct Queued *next;
};
struct Queued *queue_first, *queue_last;
void enqueue(struct Sym *f)
{
	struct Queued *q;

	if (f->state)
		return;
	f->state = 1;
	q = NEW(Queued);
	q->f = f;
	if (queue_last)
		queue_last->next = q;
	else
		queue_first = q;
	queue_last = q;
}
void use(struct Sym *y)
{
	if (y->flags & F_LOCAL || y->used)
		return;
	y->used = 1;
	y->used_next = used_list;
	used_list = y;
	if (y->kind == S_FUNC) {
		if (!y->body && !(y->flags & F_IMPLICIT) && y->scope && y->scope->kind == SC_CLASS)
			find_outside(y);
		if (y->body || y->flags & F_IMPLICIT)
			enqueue(y);
	} else if (y->data)
		puts_to(&out_data, y->data);
	else if (y->scope && y->scope->kind == SC_CLASS && y->flags & F_EXTERN)
		define_static(y);
}

/* ---- helper functions the compiler makes ---- */
void add_function(char *t) /* and its first line as a declaration */
{
	char *p = t;

	puts_to(&out_functions, t);
	while (*p != '\n')
		put(&out_externs, *p++);
	puts_to(&out_externs, ";\n");
}
struct Sym *made_function(char *name, struct Type *t, struct Class *c)
{
	struct Sym *f = new_sym(S_FUNC, name, t, c ? c->scope : global_scope);

	f->cname = name;
	f->flags = F_INLINE;
	f->state = 2;
	return f;
}
struct Type *deleting_type(void)
{
	static struct Type *t;

	if (!t) {
		t = mk(FUNC, ptr_to(mk(VOID, 0)));
		t->params = NEW(Param);
		t->params->type = mk(UINT, 0);
	}
	return t;
}
struct Made { /* one of each kind per class */
	struct Class *c;
	int kind;
	struct Sym *f;
	struct Made *next;
};
struct Made *made;
struct Sym *find_made(struct Class *c, int kind)
{
	struct Made *m;

	for (m = made; m; m = m->next)
		if (m->c == c && m->kind == kind)
			return m->f;
	return 0;
}
struct Sym *keep_made(struct Class *c, int kind, struct Sym *f)
{
	struct Made *m = NEW(Made);

	m->c = c;
	m->kind = kind;
	m->f = f;
	m->next = made;
	made = m;
	f->state = 2;
	return f;
}
char *this_text(struct Class *c, char *name) { return c_decl(ptr_to(type_of_class(c)), name); }
/* the destructor of a whole object: with virtual bases one more function */
struct Sym *whole_dtor(struct Class *c)
{
	struct Sym *d = special(c, IMP_DTOR), *f;
	struct Buf b;
	struct Ex *e, *obj;
	int k;

	if (!c->vbase_count)
		return d;
	f = find_made(c, 1);
	if (f)
		return f;
	f = keep_made(c, 1, made_function(c_name(class_name_as("??_D", c, "QAAXXZ")), mk(FUNC, mk(VOID, 0)), c));
	b.p = 0;
	b.n = b.cap = b.temp = 0;
	P3(&b, "%svoid %s(%s)\n{\n", weak_word, f->cname, this_text(c, "this"));
	P1(&b, "%s(this);\n", (use(d), symbol_name(d)));
	obj = deref(text_ex("this", ptr_to(type_of_class(c))));
	for (k = c->vbase_count - 1; k >= 0; k--) {
		struct Sym *v = special(c->vbases[k], IMP_DTOR);
		if (!v)
			continue;
		e = node(X_CALL, mk(VOID, 0), var_ex(v), 0);
		e->args = copy_ex(addr(base_at(obj, c->vbases[k], c->vbase_at[k])));
		P1(&b, "%s;\n", ex_text(e));
	}
	puts_to(&b, "}\n");
	add_function(text(&b));
	return f;
}
/* what the table holds for a destructor: also gives the memory back if asked to */
struct Sym *deleting_dtor(struct Class *c)
{
	struct Sym *f = find_made(c, 2), *d, *del;
	struct Buf b;

	if (f)
		return f;
	d = whole_dtor(c);
	{
		struct Sym n = *special(c, IMP_DTOR);
		n.type = deleting_type();
		n.scope = c->scope;
		n.flags |= F_VIRTUAL | F_DTOR;
		f = keep_made(c, 2, made_function(c_name(decorate_as(&n, "?_G")), deleting_type(), c));
	}
	del = delete_function(c, 0);
	b.p = 0;
	b.n = b.cap = b.temp = 0;
	P3(&b, "%svoid *%s(%s, unsigned int flags)\n{\n", weak_word, f->cname, this_text(c, "this"));
	use(d);
	P1(&b, "%s(this);\nif (flags & 1)\n", symbol_name(d));
	use(del);
	P2(&b, "%s((void *)this%s);\nreturn this;\n}\n", symbol_name(del), del->type->params && del->type->params->next ? join(", ", number(c->size)) : "");
	add_function(text(&b));
	return f;
}
/* a constructor that takes nothing but this */
struct Sym *ctor_closure(struct Class *c)
{
	struct Sym *k = special(c, IMP_CTOR), *f;
	struct Buf b;
	struct Ex *e;
	struct Init_state s;

	if (!k->type->params && !c->vbase_count)
		return k;
	f = find_made(c, 3);
	if (f)
		return f;
	f = keep_made(c, 3, made_function(c_name(class_name_as("??_F", c, "QAAXXZ")), mk(FUNC, mk(VOID, 0)), c));
	b.p = 0;
	b.n = b.cap = b.temp = 0;
	init_begin(&s, &b);
	fn_locals = 0;
	e = construct(deref(text_ex("this", ptr_to(type_of_class(c)))), c, 0, 1);
	full_statement(e);
	{
		struct Sym *v;
		struct Buf d;
		d.p = 0;
		d.n = d.cap = d.temp = 0;
		P3(&d, "%svoid %s(%s)\n{\n", weak_word, f->cname, this_text(c, "this"));
		for (v = fn_locals; v; v = v->later)
			if (!(v->flags & F_DEFINED))
				P1(&d, "%s;\n", c_decl(v->type, v->cname));
		puts_to(&d, text(&b));
		puts_to(&d, "}\n");
		add_function(text(&d));
	}
	fn_locals = init_locals;
	temp_count = init_temps;
	init_end(&s);
	return f;
}
struct Ex *assign_base(struct Ex *to, struct Ex *from)
{
	struct Sym *f = special(to->type->cls, IMP_ASSIGN);

	if (to->type->cls->empty)
		return 0;
	return f ? call_fn(f, to, copy_ex(from), 1) : set_ex(to, from);
}
/* a pointer to a member function is the address of its code; for a virtual one, of code that looks it up */
struct Ex *member_pointer(struct Sym *f, struct Type *to)
{
	struct Class *c = f->scope->cls;
	struct Sym *g;
	struct Buf b, args;
	struct Param *p;
	struct Sym *names[64];
	struct Path path;
	int n = 0;
	struct Type *t;
	struct Ex *e;

	if (to->kind == MEMPTR && find_base(to->cls, c, &path) && (path.virt || path.offset))
		fail("a pointer to a member of a base at another address isn't supported: ", f->name);
	if (!(f->flags & F_VIRTUAL)) {
		e = cast_ex(to, addr(var_ex(f)));
		return e;
	}
	g = f->outer; /* made before */
	if (!g) {
		g = made_function(c_name(join(decorate(f), "$vcall")), f->type, c);
		f->outer = g;
		b.p = args.p = 0;
		b.n = b.cap = args.n = args.cap = args.temp = 0;
		for (p = f->type->params; p; p = p->next) {
			names[n] = new_sym(S_VAR, join("a", number(n)), c_param(p->type), 0);
			names[n]->cname = names[n]->name;
			P1(&args, ", %s", names[n]->name);
			n++;
		}
		t = f->type;
		P2(&b, "%s%s\n{\n", weak_word, c_decl(c_result(f), join(g->cname, c_params_named(t, c, names, 0))));
		e = deref(text_ex("this", ptr_to(type_of_class(c))));
		e = code_ptr(vtable_entry(to_base(addr(e), c, f->vcls, 0), f->vcls, f->vslot), t, f->vcls);
		P3(&b, "%s(%s)(%s", t->to->kind == VOID ? "" : "return ", ex_text(e), ex_text(to_base(text_ex("this", ptr_to(type_of_class(c))), c, f->vcls, 0)));
		P2(&b, "%s%s);\n}\n", is_class(t->to) ? ", __ret" : "", text(&args));
		add_function(text(&b));
	}
	return cast_ex(to, addr(var_ex(g)));
}

/* ---- tables ---- */
struct Entry {
	struct Class *cls, *virt;
	int offset;
};
struct Entry entries[64];
int entry_count;
void list_entries(struct Class *x, struct Class *virt, int offset, int skip)
{
	int i;

	if (x->vfptr >= 0 && !skip && (x->own_vfptr || x->primary)) {
		if (entry_count >= 64)
			fail("too many tables of virtual functions", "");
		entries[entry_count].cls = x;
		entries[entry_count].virt = virt;
		entries[entry_count++].offset = offset;
	}
	for (i = 0; i < x->base_count; i++)
		if (!x->bases[i].virt)
			list_entries(x->bases[i].cls, virt, offset + x->bases[i].offset, x->bases[i].cls == x->primary);
}
void find_entries(struct Class *c)
{
	int i;

	entry_count = 0;
	list_entries(c, 0, 0, 0);
	for (i = 0; i < c->vbase_count; i++)
		list_entries(c->vbases[i], c->vbases[i], 0, 0);
}
char *table_name(struct Class *c, struct Entry *e, int n, char *prefix)
{
	struct Buf b;

	if (n == 1)
		return class_name_as(prefix, c, "6B@");
	b.p = 0;
	b.n = b.cap = b.temp = 0;
	puts_to(&b, "6B");
	back = NEW(Back);
	m_class(&b, e->cls == c && c->primary ? c->primary : e->cls);
	puts_to(&b, "@@");
	return class_name_as(prefix, c, text(&b));
}
char *rtti_locator(struct Class *c, struct Entry *e, int n);
char *thunk(struct Sym *g, char *target, struct Type *t, struct Class *from, int delta)
{
	struct Buf b;
	struct Param *p;
	struct Sym *names[64];
	char *name = c_name(join3(target[0] == '`' ? intern_n(target + 1, length_of(target) - 2) : target, "$adj", number(delta < 0 ? 100000 - delta : delta)));
	int n = 0;
	char *args = "";
	struct Sym *s = find_here(thunk_scope, intern(name), 0);

	if (s)
		return name;
	declare(S_VAR, intern(name), 0, thunk_scope);
	b.p = 0;
	b.n = b.cap = b.temp = 0;
	for (p = t->params; p; p = p->next) {
		names[n] = new_sym(S_VAR, join("a", number(n)), c_param(p->type), 0);
		names[n]->cname = names[n]->name;
		args = join3(args, ", ", names[n]->name);
		n++;
	}
	P2(&b, "%s%s\n{\n", weak_word, c_decl(c_returned(t->to, from), join(name, c_params_named(t, from, names, 0))));
	P3(&b, "%s%s((%s)", t->to->kind == VOID ? "" : "return ", target, c_decl(ptr_to(type_of_class(g->scope->cls)), ""));
	P3(&b, "((char *)this + %s)%s%s);\n}\n", join3("(", number(delta), ")"), is_class(t->to) ? ", __ret" : "", args);
	add_function(text(&b));
	return name;
}
void write_table(struct Class *c, struct Entry *e, int n)
{
	struct Buf b;
	struct Sym *f, *g;
	struct Path p, here;
	int i, delta;
	char *name = c_name(table_name(c, e, n, "??_7")), *target;

	b.p = 0;
	b.n = b.cap = b.temp = 0;
	P2(&b, "%svoid *%s[] = {", weak_word, name);
	if (rtti)
		P1(&b, "(void *)&%s, ", rtti_locator(c, e, n));
	here.virt = e->virt;
	here.offset = e->offset;
	for (i = 0; i < e->cls->slot_count; i++) {
		f = e->cls->slots[i];
		g = final_overrider(c, f);
		if (!g)
			fail("internal: no overrider for ", f->name);
		if (f->flags & F_DTOR) {
			special(c, IMP_DTOR);
			g = special(c, IMP_DTOR);
			target = deleting_dtor(c)->cname;
			p.virt = 0;
			p.offset = 0;
		} else if (g->flags & F_PURE && !g->body) {
			puts_to(&b, i ? ", (void *)_purecall" : "(void *)_purecall");
			runtime_used |= 8;
			continue;
		} else {
			use(g);
			target = symbol_name(g);
			if (!find_base(c, g->scope->cls, &p))
				fail("internal: overrider", "");
		}
		delta = base_offset(c, &p) - base_offset(c, &here);
		if (delta)
			target = thunk(g, target, f->flags & F_DTOR ? deleting_type() : g->type, f->vcls, delta);
		P2(&b, "%s(void *)%s", i ? ", " : "", target);
	}
	puts_to(&b, "};\n");
	puts_to(&out_tables, text(&b));
	P1(&out_externs, "extern void *%s[];\n", name);
}
struct Entry *copy_entries(int *n)
{
	struct Entry *e = (struct Entry *)alloc(entry_count * sizeof(struct Entry) + 1);
	int i;

	for (i = 0; i < entry_count; i++)
		e[i] = entries[i];
	*n = entry_count;
	return e;
}
void need_tables(struct Class *c)
{
	if (c->vtable_done)
		return;
	c->vtable_done = 1;
	table_list = join_class(c, table_list);
}
void set_vfptrs(struct Class *c)
{
	struct Entry *e;
	int n, i;
	struct Ex *p;

	find_entries(c);
	if (!entry_count)
		return;
	e = copy_entries(&n);
	need_tables(c);
	for (i = 0; i < n; i++) {
		p = text_ex("this", ptr_to(type_of_class(c)));
		if (e[i].virt)
			p = to_base(p, c, e[i].virt, 0);
		p = binary_ex("+", ptr_to(mk(CHAR, 0)), byte_ptr(p), num(e[i].offset + e[i].cls->vfptr));
		P3(fn_code, "*(void ***)(%s) = %s%s;\n", ex_text(p), c_name(table_name(c, &e[i], n, "??_7")), rtti ? " + 1" : "");
	}
}
/* tables of the distances to virtual bases */
void vb_entries(struct Class *x, struct Class *virt, int offset)
{
	int i;

	if (x->own_vbptr || (x->vbptr >= 0 && !entry_at(virt, offset + x->vbptr))) {
		entries[entry_count].cls = x;
		entries[entry_count].virt = virt;
		entries[entry_count++].offset = offset;
	}
	for (i = 0; i < x->base_count; i++)
		if (!x->bases[i].virt)
			vb_entries(x->bases[i].cls, virt, offset + x->bases[i].offset);
}
int entry_at(struct Class *virt, int at)
{
	int i;

	for (i = 0; i < entry_count; i++)
		if (entries[i].virt == virt && entries[i].offset + entries[i].cls->vbptr == at)
			return 1;
	return 0;
}
void set_vbptrs(struct Class *c)
{
	struct Entry *e;
	int n, i, k, at;
	char *name;
	struct Buf b;

	entry_count = 0;
	vb_entries(c, 0, 0);
	for (i = 0; i < c->vbase_count; i++)
		vb_entries(c->vbases[i], c->vbases[i], 0);
	e = copy_entries(&n);
	for (i = 0; i < n; i++) {
		name = c_name(join3(class_name_as("??_8", c, "7B"), i ? number(i) : "", "@"));
		at = (e[i].virt ? c->vbase_at[vbase_index(c, e[i].virt)] : 0) + e[i].offset + e[i].cls->vbptr;
		P2(fn_code, "*(int **)((char *)this + %s) = %s;\n", number(at), name);
		if (find_here(thunk_scope, intern(name), 0))
			continue;
		declare(S_VAR, intern(name), 0, thunk_scope);
		b.p = 0;
		b.n = b.cap = b.temp = 0;
		P3(&b, "%sint %s[] = {%s", weak_word, name, number(-e[i].cls->vbptr));
		for (k = 0; k < e[i].cls->vbase_count; k++)
			P1(&b, ", %s", number(c->vbase_at[vbase_index(c, e[i].cls->vbases[k])] - at));
		puts_to(&b, "};\n");
		puts_to(&out_tables, text(&b));
		P1(&out_externs, "extern int %s[];\n", name);
	}
}

/* ---- type information ---- */
char *type_name(struct Type *t) /* .?AVname@@ */
{
	struct Buf b;

	b.p = 0;
	b.n = b.cap = b.temp = 0;
	back = NEW(Back);
	put(&b, '.');
	if (is_class(t) || t->kind == ENUM)
		puts_to(&b, "?A");
	m_type(&b, plain(t));
	return text(&b);
}
char *descriptor(struct Type *t)
{
	char *n = type_name(t), *name = c_name(join3("??_R0", n + 1, "@8"));

	if (find_here(thunk_scope, intern(name), 0))
		return name;
	declare(S_VAR, intern(name), 0, thunk_scope);
	P3(&out_externs, "%sstruct { void *table, *spare; char name[%s]; } %s", weak_word, number(length_of(n) + 1), name);
	P1(&out_externs, " = {0, 0, \"%s\"};\n", n);
	return name;
}
struct Ex *type_info_of(struct Type *t)
{
	return deref(text_ex(join(type_info_type->kind == CLASS ? join3("(", c_decl(ptr_to(type_info_type), ""), ")&") : "&", descriptor(t)), ptr_to(type_info_type)));
}
void list_bases(struct Class *c, struct Class *d, struct Path at, struct Buf *b, int *n, char *base_name)
{
	char *name = c_name(join(class_name_as("??_R1", d, "8"), join3(number(*n), "in", base_name)));
	struct Path p;
	int i, start = b->n;
	struct Buf r;

	(void)start;
	r.p = 0;
	r.n = r.cap = r.temp = 0;
	P2(&r, "static int %s[6] = {(int)&%s, ", name, descriptor(type_of_class(d)));
	P3(&r, "0, %s, %s, %s", number(at.offset), number(at.virt ? c->vbptr : -1), number(at.virt ? 4 * (vbase_index(c, at.virt) + 1) : 0));
	P1(&r, ", %s};\n", number(0));
	puts_to(&out_externs, text(&r));
	P2(b, "%s(int)%s", *n ? ", " : "", name);
	++*n;
	for (i = 0; i < d->base_count; i++) {
		p = at;
		if (d->bases[i].virt) {
			p.virt = d->bases[i].cls;
			p.offset = 0;
		} else
			p.offset += d->bases[i].offset;
		list_bases(c, d->bases[i].cls, p, b, n, base_name);
	}
}
char *rtti_locator(struct Class *c, struct Entry *e, int n)
{
	char *name = c_name(table_name(c, e, n, "??_R4")), *hier = c_name(class_name_as("??_R3", c, "8")), *list = c_name(class_name_as("??_R2", c, "8"));
	struct Buf b;
	struct Path p;
	int count = 0;

	if (!c->rtti_done) {
		c->rtti_done = 1;
		b.p = 0;
		b.n = b.cap = b.temp = 0;
		p.virt = 0;
		p.offset = p.depth = 0;
		list_bases(c, c, p, &b, &count, tidy(class_name_as("", c, "")));
		P2(&out_externs, "static int %s[] = {%s};\n", list, text(&b));
		P3(&out_externs, "static int %s[4] = {0, 0, %s, (int)%s};\n", hier, number(count), list);
	}
	p.virt = e->virt;
	p.offset = e->offset;
	P3(&out_externs, "static int %s[5] = {0, %s, 0, (int)&%s, ", name, number(base_offset(c, &p) + e->cls->vfptr), descriptor(type_of_class(c)));
	P1(&out_externs, "(int)%s};\n", hier);
	return name;
}
void throw_bases(struct Class *c, struct Class *d, struct Path at, struct Buf *b, int *n)
{
	int i;
	struct Path p;

	P2(b, ", (int)&%s, %s", descriptor(type_of_class(d)), number(base_offset(c, &at)));
	++*n;
	for (i = 0; i < d->base_count; i++) {
		p = at;
		if (d->bases[i].virt) {
			p.virt = d->bases[i].cls;
			p.offset = 0;
		} else
			p.offset += d->bases[i].offset;
		throw_bases(c, d->bases[i].cls, p, b, n);
	}
}
/* what a thrown object can be caught as: destructor, count, then descriptor and offset of each */
char *throw_info(struct Type *t)
{
	char *name = c_name(join("_TI", type_name(t) + 1));
	struct Buf b;
	struct Path p;
	struct Sym *d;
	int n = 0;

	if (find_here(thunk_scope, intern(name), 0))
		return name;
	declare(S_VAR, intern(name), 0, thunk_scope);
	b.p = 0;
	b.n = b.cap = b.temp = 0;
	p.virt = 0;
	p.offset = p.depth = 0;
	if (is_class(t))
		throw_bases(t->cls, t->cls, p, &b, &n);
	else if (t->kind == PTR && is_class(t->to)) { /* offsets of the bases it points to; bit 30: a pointer */
		struct Buf c;
		complete(t->to->cls);
		c.p = 0;
		c.n = c.cap = c.temp = 0;
		throw_pointers(t, t->to->cls, p, &b, &n);
	} else {
		P1(&b, ", (int)&%s, 0", descriptor(t));
		n = 1;
	}
	if (t->kind == PTR) {
		P1(&b, ", (int)&%s, 0", descriptor(ptr_to(mk(VOID, 0))));
		n++;
	}
	d = is_class(t) ? whole_dtor_or_not(t->cls) : 0;
	if (d)
		use(d);
	P3(&out_tables, "static int %s[] = {%s, %s", name, d ? join("(int)", symbol_name(d)) : "0", number(n | (t->kind == PTR ? 1 << 30 : 0)));
	P1(&out_tables, "%s};\n", text(&b));
	P1(&out_externs, "extern int %s[];\n", name);
	return name;
}
void throw_pointers(struct Type *t, struct Class *d, struct Path at, struct Buf *b, int *n)
{
	int i;
	struct Path p;

	P2(b, ", (int)&%s, %s", descriptor(ptr_to(with_cv(type_of_class(d), t->to->cv))), number(at.virt ? 0 : at.offset));
	++*n;
	for (i = 0; i < d->base_count; i++) {
		p = at;
		if (d->bases[i].virt)
			continue;
		p.offset += d->bases[i].offset;
		throw_pointers(t, d->bases[i].cls, p, b, n);
	}
}
struct Sym *whole_dtor_or_not(struct Class *c) { return special(c, IMP_DTOR) ? whole_dtor(c) : 0; }

/* ---- file level ---- */
void at_end(struct Sym *v) /* destroyed when the program ends */
{
	struct Ex *e = destroy(var_ex(v), 1);
	char *name;

	if (!e)
		return;
	name = join3("__end_", number(++end_count), "");
	P2(&out_functions, "static void %s(void)\n{\n%s;\n}\n", name, ex_text(e));
	P1(&out_externs, "static void %s(void);\n", name);
	P1(fn_code, "__at_end(%s);\n", name);
	runtime_used |= 16;
}
char *data_word(struct Sym *v) { return v->flags & F_STATIC && !(v->scope && v->scope->kind == SC_CLASS) ? "static " : v->flags & F_WEAK ? weak_word : ""; }
/* a variable at file level or a static member, behind its declarator */
void global_variable(struct Sym *v)
{
	struct Type *t = v->type, *el = t;
	struct Buf b;
	int fixed = 1, save;
	struct Ex *e = 0, *args = 0;
	struct Init_state s;
	char *name;

	b.p = 0;
	b.n = b.cap = b.temp = 0;
	while (el->kind == ARRAY)
		el = el->to;
	if (is_class(el))
		size_of(el);
	v->flags = (v->flags & ~F_EXTERN) | F_DEFINED;
	name = symbol_name(v);
	init_begin(&s, &global_code);
	if (is("=") && is_at(pos + 1, "{"))
		next();
	if (is("{") || (is("=") && t->kind == ARRAY)) {
		accept("=");
		save = pos;
		if (!needs_code(t)) {
			brace_text(&v->type, &b, &fixed, 1);
			if (fixed) {
				b.n += 0;
				v->data = join(join3(data_word(v), c_decl(v->type, name), " = "), join(text(&b), ";\n"));
				goto done;
			}
			pos = save;
			pending = 0;
		}
		if (t->kind == ARRAY && t->n < 0) {
			v->type = NEW(Type);
			*v->type = *t;
			v->type->n = count_elements();
		}
		brace_code(var_ex(v), &v->type);
		v->data = join3(data_word(v), c_decl(v->type, name), ";\n");
		at_end(v);
		goto done;
	}
	if (is_class(el)) {
		v->data = join3(data_word(v), c_decl(t, name), ";\n");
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
		at_end(v);
		goto done;
	}
	if (accept("="))
		e = parse_assign();
	else if (accept("(")) {
		e = parse_assign();
		expect(")");
	}
	if (e)
		e = convert(e, t->kind == REF ? t : plain(t));
	if (e && t->cv & CONST && e->known && is_integer(t) && size_of(t) <= 4) {
		v->known = 1;
		v->value = cast_ex(plain(t), num(e->value))->value;
	}
	if (!e || is_constant(e)) {
		v->data = e ? join(join3(data_word(v), c_decl(t, name), " = "), join(ex_text(e), ";\n")) : join3(data_word(v), c_decl(t, name), ";\n");
	} else {
		v->data = join3(data_word(v), c_decl(t, name), ";\n");
		full_statement(set_ex(t->kind == REF ? text_ex(name, e->type) : var_ex(v), e));
	}
done:
	if (!(v->flags & F_STATIC) || (v->scope && v->scope->kind == SC_CLASS))
		use(v); /* others may want it */
	init_end(&s);
}
void define_static(struct Sym *y) /* a static member of a template's class */
{
	struct Context x;

	if (!find_outside(y))
		return;
	y->flags |= F_WEAK;
	y->used = 0;
	enter(&x, y->body, y->bind, y->name);
	used_list = y->used_next;
	global_variable(y);
	leave();
}
void instantiate_all(struct Class *c)
{
	int i;
	struct Sym *f;

	complete(c);
	for (i = 0; i <= c->scope->mask; i++)
		for (f = c->scope->tab[i]; f; f = f->next)
			if (f->kind == S_VAR)
				use(f);
			else if (f->kind == S_FUNC) {
				struct Sym *g;
				for (g = f; g; g = g->over)
					if (g->kind == S_FUNC)
						use(g);
			}
}
void using_declaration(void)
{
	struct Qn q;
	struct Sym *y, *n, *last = 0;
	struct Scope *s;
	char *name;

	if (accept("using")) {
		if (accept("namespace")) {
			if (is("std") && !lookup(tok(), 2)) { /* headers from before it */
				next();
				expect(";");
				return;
			}
			parse_name(&q, 2);
			if (!q.sym || q.sym->kind != S_SPACE)
				fail("no such namespace: ", q.name);
			for (s = cur; s->kind == SC_CLASS || s->kind == SC_TMPL; s = s->up)
				;
			if (s->uses >= USING_MAX)
				fail("too many namespaces in use", "");
			for (int i = 0; i < s->uses; i++)
				if (s->use[i] == q.sym->space)
					goto end;
			if (q.sym->space != s)
				add_use(s, q.sym->space);
			goto end;
		}
		accept("typename");
		parse_name(&q, 0);
		if (!q.sym)
			fail("unknown name: ", q.name);
		if (q.in == cur)
			goto end;
		if (find_here(cur, q.name, 0) == q.sym)
			goto end;
		for (y = q.sym; y; y = y->over) {
			for (n = find_here(cur, q.name, 0); n; n = n->over)
				if (n == y || (n->kind == S_FUNC && y->kind == S_FUNC && same_params(n->type, y->type)))
					break;
			if (n)
				continue;
			n = NEW(Sym);
			*n = *y;
			if (y->kind == S_FUNC || y->kind == S_VAR) { /* the original counts */
				symbol_name(y);
				n->cname = y->cname;
				use_later(y);
			}
			n->next = cur->tab[slot_of(cur, q.name)];
			cur->tab[slot_of(cur, q.name)] = n;
			n->over = 0;
			for (last = n->next; last; last = last->next)
				if (last->name == n->name && (last->kind == S_FUNC || last->kind == S_TMPL)) {
					n->over = last;
					break;
				}
			if (y->kind != S_FUNC && y->kind != S_TMPL)
				break;
		}
end:
		expect(";");
		return;
	}
	expect("namespace");
	name = 0;
	if (!is("{")) {
		name = tok();
		next();
	}
	if (accept("=")) {
		parse_name(&q, 2);
		y = declare(S_SPACE, name, 0, cur);
		y->space = q.sym->space;
		expect(";");
		return;
	}
	y = name ? find_here(cur, name, 2) : 0;
	if (!y) {
		s = new_scope(SC_GLOBAL, cur, 256);
		y = declare(S_SPACE, name ? name : "?A", 0, cur);
		y->space = s;
		s->sym = y;
		if (!name) {
			y->flags |= F_STATIC;
			add_use(cur, s);
		}
	}
	s = cur;
	cur = y->space;
	expect("{");
	while (!accept("}"))
		outer_declaration(0);
	cur = s;
}
int from_c_header(void)
{
	int i;

	for (i = 0; i < c_dir_count; i++)
		if (begins(files[toks[pos].file], c_dirs[i]))
			return 1;
	return 0;
}
void outer_declaration(int is_c)
{
	struct Specs sp;
	struct Decl d;
	struct Type *t;
	struct Sym *f;
	struct Scope *s = cur, *old = cur;
	int first = 1, in_c = is_c;

	forget_trees();
	if (!is_c && c_dir_count && from_c_header())
		is_c = in_c = 1;
	if (toks[pos].kind == T_END)
		fail("a } is missing", "");
	if (accept(";"))
		return;
	if (is("extern") && toks[pos + 1].kind == T_STR) {
		next();
		in_c = same_text(tok(), "\"C\"");
		next();
		if (accept("{")) {
			while (!accept("}"))
				outer_declaration(in_c);
			return;
		}
		is_c = in_c;
		if (!is("extern") && !is("typedef") && !is("static"))
			first = 2; /* extern "C" int x; declares only */
	}
	if (is("extern") && is_at(pos + 1, "template")) {
		next();
	}
	if (accept("template")) {
		read_template(PUBLIC);
		return;
	}
	if (is("using") || is("namespace")) {
		using_declaration();
		return;
	}
	if ((is("asm") || is("__asm")) && is_at(pos + 1, "{"))
		fail("x86 code can't be translated", "");
	if (toks[pos].kind == T_PUNCT && !is("::") && !is("~") && !is("*") && !is("&") && !is("("))
		fail("a declaration is expected", "");
	parse_specs(&sp, 0);
	if (accept(";"))
		return;
	do {
		cur = old;
		s = old;
		t = parse_declarator(sp.type, &d, 0);
		if (sp.is_typedef) {
			f = find_here(s, d.q.name, 1);
			if (same_text(d.q.name, "wchar_t"))
				wide_type = t;
			if (f && f->kind == S_TYPE && same(f->type, t))
				continue;
			f = declare(S_TYPE, d.q.name, t, s);
			if (is_class(t) && !*t->cls->name && t->cls->tmpl == 0) {
				t->cls->name = d.q.name;
				t->cls->sym->name = d.q.name;
			}
			if (t->kind == ENUM && begins(t->sym->name, "__unnamed"))
				t->sym->name = d.q.name;
			continue;
		}
		if (d.q.special & (F_CTOR | F_DTOR))
			t->to = mk(VOID, 0);
		if (d.q.special == F_CONV)
			t->to = d.q.conv;
		d.type = t;
		if (t->kind == FUNC) {
			if (d.q.in && d.q.in->kind == SC_CLASS) { /* a member */
				struct Class *c = d.q.in->cls;
				char *n = same_text(d.q.name, "operator=") ? assign_key : d.q.name;
				for (f = find_here(d.q.in, n, 0); f; f = f->over)
					if (f->kind == S_FUNC && !(f->flags & F_IMPLICIT) && (same_params(f->type, t) || (f->flags & F_STATIC && same_params(f->type, with_cv(t, f->type->cv)))) &&
					    (!(f->flags & F_CONV) || same(f->type->to, t->to)))
						break;
				if (!f)
					fail(join3("no such member in ", c->name, ": "), d.q.name == ctor_key ? "constructor" : d.q.name);
				f->type = t;
				if (is_body()) {
					struct Scope *bind = c->scope;
					define_function(f, pos, bind);
					if (sp.flags & F_INLINE || c->targs)
						f->flags |= F_INLINE;
					skip_body();
					if (!(f->flags & F_INLINE))
						use(f);
					return;
				}
				continue;
			}
			if (d.q.in)
				s = d.q.in;
			f = declare_function(s, &d, sp.flags | (is_c ? F_C : 0), PUBLIC);
			if (is_body()) {
				define_function(f, pos, s);
				if (sp.flags & F_STATIC)
					f->flags |= F_STATIC;
				skip_body();
				if (!(f->flags & (F_INLINE | F_STATIC)))
					use(f);
				return;
			}
			continue;
		}
		if (d.q.in && d.q.in->kind == SC_CLASS) { /* a static member */
			struct Scope *n = NEW(Scope);
			f = d.q.sym;
			if (!f || f->kind != S_VAR)
				fail("no such static member: ", d.q.name);
			f->type = t->kind == ARRAY || f->type->kind == ARRAY ? t : f->type;
			if (f->known && !is("="))
				;
			*n = *d.q.in;
			cur = n;
			f->used = 0;
			{
				struct Sym **l;
				for (l = &used_list; *l; l = &(*l)->used_next)
					if (*l == f) {
						*l = f->used_next;
						break;
					}
			}
			f->flags |= sp.flags & F_WEAK;
			global_variable(f);
			cur = old;
			continue;
		}
		if (d.q.in)
			s = d.q.in;
		f = find_here(s, d.q.name, 0);
		if (f && f->kind != S_VAR)
			f = 0;
		if (!f) {
			f = declare(S_VAR, d.q.name, t, s);
			f->flags = F_EXTERN | (is_c ? F_C : 0);
			if (is_unnamed_space(s))
				f->flags |= F_STATIC;
		} else if (t->kind != ARRAY || t->n >= 0)
			f->type = t;
		if ((sp.flags & F_EXTERN || first == 2) && !is("=") && !is("{") && !is("(")) {
			if (f->state == 0)
				f->state = 3; /* a constant is then no longer private */
			continue;
		}
		if (f->flags & F_DEFINED)
			fail("defined twice: ", f->name);
		if (sp.flags & F_STATIC || (t->cv & CONST && !(sp.flags & F_EXTERN) && f->state == 0 && !f->used && !(f->flags & F_C)) ||
		    (t->kind == ARRAY && t->to->cv & CONST && !(sp.flags & F_EXTERN) && f->state != 3))
			f->flags |= F_STATIC;
		f->flags |= sp.flags & F_WEAK;
		if (f->flags & F_WEAK)
			f->flags &= ~F_STATIC;
		global_variable(f);
	} while (accept(","));
	cur = old;
	expect(";");
}

/* ---- the order of the output ---- */
void mark_fields(struct Class *c)
{
	struct Sym *f;
	int i;

	for (i = 0; i < c->base_count; i++)
		need_class(c->bases[i].cls);
	for (i = 0; i < c->vbase_count; i++)
		need_class(c->vbases[i]);
	for (f = c->fields; f; f = f->order)
		c_decl(f->type, "x");
}
void base_member(struct Class *b, char *name)
{
	if (b->empty)
		return;
	if (b->vbase_count)
		P2(&out, "\tint %s[%s];\n", name, number(b->nvsize / 4));
	else
		P2(&out, "\t%s %s;\n", c_decl(type_of_class(b), ""), name);
}
void write_struct(struct Class *c)
{
	struct Sym *in_unit = 0;
	struct Sym *f;
	struct Type *t;
	int i, k;

	if (c->order < 0 || c->state != 2)
		return;
	c->order = -1;
	for (i = 0; i < c->base_count; i++)
		write_struct(c->bases[i].cls);
	for (i = 0; i < c->vbase_count; i++)
		write_struct(c->vbases[i]);
	for (f = c->fields; f; f = f->order) {
		for (t = f->type; t->kind == ARRAY; t = t->to)
			;
		if (is_class(t))
			write_struct(t->cls);
	}
	if (c->pack < 8)
		P1(&out, "#pragma pack(push, %s)\n", number(c->pack));
	P1(&out, "%s {\n", c_decl(type_of_class(c), ""));
	if (c->own_vfptr)
		puts_to(&out, "\tvoid **__vf;\n");
	for (k = 0; k < 2; k++)
		for (i = 0; i < c->base_count; i++)
			if (!c->bases[i].virt && (c->bases[i].cls->vfptr >= 0) != k)
				base_member(c->bases[i].cls, join("__b", number(i)));
	if (c->own_vbptr)
		puts_to(&out, "\tint *__vb;\n");
	for (f = c->fields; f; f = f->order) {
		if (in_unit && (f->bits < 0 || f->offset != in_unit->offset || size_of(f->type) != size_of(in_unit->type))) {
			P1(&out, "\t%s : 0;\n", c_decl(plain(in_unit->type), ""));
			in_unit = 0;
		}
		if (f->bits > 0 && c->key != 'T') {
			if (!in_unit && f != c->fields)
				P1(&out, "\t%s : 0;\n", c_decl(plain(f->type), ""));
			in_unit = f;
		}
		if (f->bits >= 0)
			P2(&out, "\t%s : %s;\n", c_decl(plain(f->type), f->cname ? f->cname : f->name ? f->name : ""), number(f->bits));
		else
			P1(&out, "\t%s;\n", c_decl(f->type, f->cname ? f->cname : f->name));
	}
	if (in_unit)
		P1(&out, "\t%s : 0;\n", c_decl(plain(in_unit->type), ""));
	for (i = 0; i < c->vbase_count; i++)
		base_member(c->vbases[i], join("__v", number(i)));
	if (c->empty)
		puts_to(&out, "\tchar __nothing;\n");
	puts_to(&out, "};\n");
	if (c->pack < 8)
		puts_to(&out, "#pragma pack(pop)\n");
	if (!plain_names)
		P2(&out, "_Static_assert(sizeof(%s) == %s, \"layout\");\n", c_decl(type_of_class(c), ""), number(c->size));
}
void write_all(void)
{
	struct Queued *q;
	struct Class *c;
	struct Sym *y;
	struct Buf protos, init;
	int more, n, i;
	struct Entry *e;

	init.p = 0;
	init.n = init.cap = init.temp = 0;
	for (; starts; starts = starts->next) {
		y = lookup_from(global_scope, starts->name, 0);
		if (!y || y->kind != S_FUNC)
			continue;
		i = starts->priority;
		P2(&init, "void __sinit_%s_%s", join3(number(i / 100 % 10), number(i / 10 % 10), number(i % 10)), y->name);
		P2(&init, "%s(void)\n{\n%s;\n}\n", tidy(input_name),
		   starts->kind == 's' ? ex_text(call_fn(y, 0, 0, 1)) : join3("__at_end(", ex_text(var_ex(y)), ")"));
		if (starts->kind != 's')
			runtime_used |= 16;
	}
	/* everything that is needed, until nothing new turns up */
	do {
		more = 0;
		while (queue_first) {
			q = queue_first;
			queue_first = q->next;
			if (!queue_first)
				queue_last = 0;
			q->f->state = 2;
			forget_trees();
			write_function(q->f);
			more = 1;
		}
		while (table_list) {
			c = table_list->c;
			table_list = table_list->next;
			find_entries(c);
			e = copy_entries(&n);
			for (i = 0; i < n; i++)
				write_table(c, &e[i], n);
			more = 1;
		}
	} while (more);
	protos.p = 0;
	protos.n = protos.cap = protos.temp = 0;
	for (y = used_list; y; y = y->used_next)
		if (y->kind == S_FUNC && y->state != 2)
			P2(&protos, "extern %s%s;\n", "", c_decl(c_result(y), join(symbol_name(y), c_params_named(y->type, this_of(y), 0, wants_whole(y)))));
		else if (y->kind == S_FUNC)
			P2(&protos, "%s%s;\n", linkage(y), c_decl(c_result(y), join(symbol_name(y), c_params_named(y->type, this_of(y), 0, wants_whole(y)))));
		else if (y->kind == S_VAR)
			P2(&protos, "%s%s;\n", y->flags & F_STATIC && !(y->scope && y->scope->kind == SC_CLASS) && y->flags & F_DEFINED ? "static " : "extern ", c_decl(y->type, symbol_name(y)));
	if (global_code.n) {
		char *name = join3("__sinit_", init_segment, tidy(input_name));
		P1(&init, "void %s(void)\n{\n", name);
		for (y = init_locals; y; y = y->later)
			if (!(y->flags & F_DEFINED))
				P1(&init, "%s;\n", c_decl(y->type, y->cname));
		puts_to(&init, text(&global_code));
		puts_to(&init, "}\n");
	}
	do {
		more = 0;
		for (c = all_classes; c; c = c->all)
			if (c->used == 1) {
				c->used = 2;
				if (c->state == 0 && c->tmpl)
					;
				if (c->state == 2)
					mark_fields(c);
				more = 1;
			}
	} while (more);
	puts_to(&out, "/* made by sh4cpp */\n");
	for (c = all_classes; c; c = c->all)
		if (c->used)
			P1(&out, "%s;\n", c_decl(type_of_class(c), ""));
	for (c = all_classes; c; c = c->all)
		if (c->used)
			write_struct(c);
	if (runtime_used & 1)
		puts_to(&out, "void *__vec_ctor(char *p, int size, unsigned int n, void *f);\nvoid *__vec_dtor(char *p, int size, unsigned int n, void *f);\n"
		              "void __copy(void *to, void *from, int n);\n");
	if (runtime_used & 2 || unwinding)
		puts_to(&out, "void __eh_enter(int *frame);\nvoid __eh_leave(int *frame);\nint __setjmp(int *buf);\nint __eh_match(int *frame, void *type);\n"
		              "void __eh_begin(int *frame);\nvoid __eh_end(void);\nvoid *__eh_object(void);\nvoid *__eh_pointer(void);\nvoid __eh_rethrow(void);\n"
		              "void *__eh_alloc(int size);\nvoid __eh_throw(void *object, int *info);\nvoid __eh_push(int *node, void *object, void *dtor);\nvoid __eh_pop(int *node);\n");
	if (runtime_used & 4)
		puts_to(&out, "void *__RTDynamicCast(void *p, int table, void *from, void *to, int is_reference);\nvoid *__RTtypeid(void *p, int table);\n");
	if (runtime_used & 8)
		puts_to(&out, "void _purecall(void);\n");
	if (runtime_used & 16)
		puts_to(&out, "void __at_end(void (*f)(void));\n");
	puts_to(&out, text(&out_externs));
	puts_to(&out, text(&protos));
	puts_to(&out, text(&out_data));
	puts_to(&out, text(&out_tables));
	puts_to(&out, text(&out_functions));
	puts_to(&out, text(&init));
}
