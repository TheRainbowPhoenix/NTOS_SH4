/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* Expressions as trees, and how types and trees are written in C */

enum { X_NUM, X_STR, X_VAR, X_FIELD, X_DEREF, X_ADDR, X_UN, X_POST, X_BIN, X_SET, X_COND, X_CALL, X_CAST, X_COMMA, X_TEXT, X_NAMES,
       X_THROW };
struct Ex {
	int op, lv;       /* lv: 1 can be assigned to, 2 a temporary object */
	struct Type *type;
	struct Ex *a, *b, *c;
	struct Ex *args, *next; /* CALL: what it is given */
	struct Sym *sym;
	char *text;
	int known, value; /* an integer constant */
	struct Sym *temp; /* DEREF of a call that fills this temporary */
	struct Targ *targs;
	int has_targs, exact; /* NAMES: f<int>; written as Class::f */
	struct Class *cls;    /* NAMES: found through this class */
	struct Scope *from;
};
struct Ex *node(int op, struct Type *t, struct Ex *a, struct Ex *b)
{
	struct Ex *e = ((struct Ex *)passing(sizeof(struct Ex)));

	e->op = op;
	e->type = t;
	e->a = a;
	e->b = b;
	return e;
}
struct Ex *num_of(int n, struct Type *t)
{
	struct Ex *e = node(X_NUM, t, 0, 0);

	e->known = 1;
	e->value = n;
	e->text = n < 0 ? join3("(", number(n), ")") : number(n);
	return e;
}
struct Ex *num(int n) { return num_of(n, mk(INT, 0)); }
struct Ex *text_ex(char *s, struct Type *t)
{
	struct Ex *e = node(X_TEXT, t, 0, 0);

	e->text = s;
	return e;
}
struct Ex *cast_ex(struct Type *t, struct Ex *a)
{
	struct Ex *e;

	if (same(t, a->type) && !a->lv)
		return a;
	e = node(X_CAST, t, a, 0);
	if (is_arith(t)) /* (int)(void *)1 */
		while (a->op == X_CAST && a->type->kind == PTR && !a->known && (a->a->known || (a->a->op == X_CAST && a->a->type->kind == PTR)))
			a = a->a;
	if (a->known && is_arith(t) && !is_real(t)) {
		e->known = 1;
		e->value = t->kind == CHAR || t->kind == SCHAR ? (signed char)a->value : t->kind == UCHAR ? (unsigned char)a->value
		           : t->kind == SHORT ? (short)a->value : t->kind == USHORT || t->kind == WCHAR ? (unsigned short)a->value
		           : t->kind == BOOL ? a->value != 0 : a->value;
	}
	return e;
}
struct Ex *deref(struct Ex *a)
{
	struct Ex *e;

	if (a->op == X_ADDR) {
		e = ((struct Ex *)passing(sizeof(struct Ex)));
		*e = *a->a;
		if (!e->lv)
			e->lv = 1;
		return e;
	}
	e = node(X_DEREF, a->type->to, a, 0);
	e->lv = e->type->kind == FUNC ? 0 : 1;
	return e;
}
struct Ex *addr(struct Ex *a)
{
	if (a->op == X_DEREF)
		return same(a->a->type, ptr_to(a->type)) ? a->a : cast_ex(ptr_to(a->type), a->a);
	return node(X_ADDR, ptr_to(a->type), a, 0);
}
struct Ex *comma(struct Ex *a, struct Ex *b)
{
	struct Ex *e;

	if (!a)
		return b;
	if (!b)
		return a;
	if (b->op == X_DEREF && is_class(b->type)) { /* keeps being an object */
		e = ((struct Ex *)passing(sizeof(struct Ex)));
		*e = *b;
		e->a = comma(a, b->a);
		e->temp = 0;
		return e;
	}
	return node(X_COMMA, b->type, a, b);
}
struct Ex *field(struct Ex *obj, struct Sym *f)
{
	struct Ex *e;

	if (f->outer)
		obj = field(obj, f->outer);
	e = node(X_FIELD, f->type->kind == REF ? f->type->to : add_cv(f->type, obj->type->cv & CONST), obj, 0);
	e->sym = f;
	e->lv = 1;
	if (f->type->kind == REF) {
		e->type = ptr_to(f->type->to);
		return deref(e);
	}
	return e;
}
struct Ex *arg_list(struct Ex *first, struct Ex *rest)
{
	first->next = rest;
	return first;
}
struct Ex *copy_ex(struct Ex *e)
{
	struct Ex *n = ((struct Ex *)passing(sizeof(struct Ex)));

	*n = *e;
	n->next = 0;
	return n;
}

/* ---- types in C ---- */
void need_class(struct Class *c)
{
	if (c->used)
		return;
	c->used = 1;
}
char *class_tag(struct Class *c)
{
	struct Buf b;

	if (!c->cname) {
		b.p = 0;
		b.n = b.cap = b.temp = 0;
		puts_to(&b, c->name && *c->name ? tidy(c->name) : "unnamed");
		if (c->targs || c->sym->scope != global_scope || !c->name || !*c->name) {
			put(&b, '_');
			puts_to(&b, number(c->number));
		}
		c->cname = text(&b);
	}
	need_class(c);
	return c->cname;
}
char *simple_names[] = {"void", "unsigned char", "char", "signed char", "unsigned char", "short", "unsigned short", "unsigned short", "int",
                        "unsigned int", "long", "unsigned long", "long long", "unsigned long long", "float", "double", "double", "int"};
int is_plain_data(struct Type *t);
struct Class *this_of(struct Sym *f);
char *c_params(struct Type *f, struct Class *this_class);
/* a result that goes where a hidden argument points: classes with a copy constructor or a destructor,
   and all classes that member functions return */
int hidden_result(struct Type *t, struct Class *this_class) { return is_class(t) && (this_class || !is_plain_data(t)); }
struct Type *c_value(struct Type *t);
struct Type *c_returned(struct Type *t, struct Class *this_class)
{
	return is_class(t) && !hidden_result(t, this_class) ? plain(t) : c_value(t);
}
/* what a function gives back in C: objects by address, and nothing that needs brackets to write */
struct Type *c_value(struct Type *t)
{
	if (is_class(t))
		return ptr_to(plain(t));
	if ((t->kind == PTR || t->kind == REF) && (t->to->kind == FUNC || t->to->kind == ARRAY))
		return ptr_to(mk(VOID, 0));
	return t;
}
/* the declaration of d with type t */
char *c_decl(struct Type *t, char *d)
{
	char *s;

	switch (t->kind) {
	case PTR:
	case REF:
		s = join(t->cv & VOLATILE ? "*volatile " : "*", d);
		if (t->to->kind == FUNC || t->to->kind == ARRAY)
			s = join3("(", s, ")");
		return c_decl(t->to, s);
	case ARRAY:
		return c_decl(t->to, join(d, t->n < 0 ? "[]" : join3("[", number(t->n ? t->n : 1), "]")));
	case FUNC:
		s = join(d, c_params(t, 0));
		return c_decl(c_returned(t->to, 0), s);
	case CLASS:
		s = join(t->cls->key == 'T' ? "union " : "struct ", class_tag(t->cls));
		break;
	case MEMPTR:
		s = t->to->kind == FUNC ? "void *" : "int";
		break;
	case TPARAM:
	case TSPEC:
	case TDEP:
		fail("this type depends on a template parameter", "");
	default:
		s = simple_names[t->kind];
	}
	if (t->cv & VOLATILE)
		s = join("volatile ", s);
	return *d ? join3(s, " ", d) : s;
}
struct Type *c_param(struct Type *t)
{
	if (is_class(t))
		return is_plain_data(t) ? plain(t) : ptr_to(plain(t));
	if (t->kind == ARRAY)
		return ptr_to(t->to);
	if (t->kind == FUNC)
		return ptr_to(t);
	return t;
}
char *local_name(struct Sym *y);
/* names: of a definition */
char *c_params_named(struct Type *f, struct Class *this_class, struct Sym **names, int extra)
{
	struct Buf b;
	struct Param *p;
	int n = 0;

	b.p = 0;
	b.n = b.cap = b.temp = 0;
	put(&b, '(');
	if (this_class) {
		puts_to(&b, c_decl(ptr_to(type_of_class(this_class)), names ? "this" : ""));
		n++;
	}
	if (hidden_result(f->to, this_class)) {
		puts_to(&b, n++ ? ", " : "");
		puts_to(&b, c_decl(ptr_to(plain(f->to)), names ? "__ret" : ""));
	}
	for (p = f->params; p; p = p->next) {
		puts_to(&b, n++ ? ", " : "");
		puts_to(&b, c_decl(c_param(p->type), names ? local_name(*names++) : ""));
	}
	if (extra) {
		puts_to(&b, n++ ? ", " : "");
		puts_to(&b, names ? "int __whole" : "int");
	}
	if (f->variadic)
		puts_to(&b, n ? ", ..." : "");
	else if (!n)
		puts_to(&b, "void");
	put(&b, ')');
	return text(&b);
}
char *c_params(struct Type *f, struct Class *this_class) { return c_params_named(f, this_class, 0, 0); }
/* constructors of a class with virtual bases are told whether the object is whole */
int wants_whole(struct Sym *f) { return f->flags & F_CTOR && f->scope->cls->vbase_count; }
struct Class *this_of(struct Sym *f) { return f->scope && f->scope->kind == SC_CLASS && !(f->flags & F_STATIC) ? f->scope->cls : 0; }
struct Type *c_result(struct Sym *f)
{
	if (f->flags & F_CTOR)
		return ptr_to(type_of_class(f->scope->cls));
	return c_returned(f->type->to, this_of(f));
}

/* ---- trees in C ---- */
void use(struct Sym *y);
void print_ex(struct Buf *b, struct Ex *e);
void print_sub(struct Buf *b, struct Ex *e)
{
	int simple = e->op == X_NUM || e->op == X_VAR || e->op == X_FIELD || e->op == X_STR;

	if (!simple)
		put(b, '(');
	print_ex(b, e);
	if (!simple)
		put(b, ')');
}
void print_ex(struct Buf *b, struct Ex *e)
{
	struct Ex *a;

	switch (e->op) {
	case X_NUM:
	case X_STR:
	case X_TEXT:
		puts_to(b, e->text);
		break;
	case X_VAR:
		if (e->known && e->lv != 9 && is_integer(e->type)) {
			if (e->value < 0)
				put(b, '(');
			puts_to(b, number(e->value));
			if (e->value < 0)
				put(b, ')');
			break;
		}
		use(e->sym);
		puts_to(b, e->sym->flags & F_LOCAL ? local_name(e->sym) : symbol_name(e->sym));
		break;
	case X_FIELD:
		if (e->a->op == X_DEREF) {
			print_sub(b, e->a->a);
			puts_to(b, "->");
		} else {
			print_sub(b, e->a);
			put(b, '.');
		}
		if (e->a->type->kind == CLASS)
			need_class(e->a->type->cls);
		puts_to(b, e->sym->cname ? e->sym->cname : e->sym->name);
		break;
	case X_DEREF:
		if (e->type->kind == CLASS)
			need_class(e->type->cls);
		put(b, '*');
		print_sub(b, e->a);
		break;
	case X_ADDR:
		put(b, '&');
		if (e->a->op == X_VAR && e->a->known) { /* a constant, but its address is wanted */
			a = copy_ex(e->a);
			a->lv = 9;
			print_sub(b, a);
			break;
		}
		print_sub(b, e->a);
		break;
	case X_UN:
		puts_to(b, e->text);
		print_sub(b, e->a);
		break;
	case X_POST:
		print_sub(b, e->a);
		puts_to(b, e->text);
		break;
	case X_BIN:
	case X_SET:
		print_sub(b, e->a);
		put(b, ' ');
		puts_to(b, e->text);
		put(b, ' ');
		print_sub(b, e->b);
		break;
	case X_COND:
		print_sub(b, e->a);
		puts_to(b, " ? ");
		print_sub(b, e->b);
		puts_to(b, " : ");
		print_sub(b, e->c);
		break;
	case X_COMMA:
		print_sub(b, e->a);
		puts_to(b, ", ");
		print_sub(b, e->b);
		break;
	case X_CAST:
		put(b, '(');
		puts_to(b, c_decl(e->type, ""));
		put(b, ')');
		print_sub(b, e->a);
		break;
	case X_CALL:
		print_sub(b, e->a);
		put(b, '(');
		for (a = e->args; a; a = a->next) {
			if (a->op == X_COMMA)
				print_sub(b, a);
			else
				print_ex(b, a);
			if (a->next)
				puts_to(b, ", ");
		}
		put(b, ')');
		break;
	case X_NAMES:
		fail("which function is meant? ", e->sym->name);
	}
}
char *ex_text(struct Ex *e)
{
	struct Buf b;

	b.p = 0;
	b.n = b.cap = 0;
	b.temp = 1;
	print_ex(&b, e);
	return text(&b);
}
