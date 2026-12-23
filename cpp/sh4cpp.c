/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/*
 * C++ to C for SH4CC.  Objects are laid out and names are decorated as Microsoft's compilers do.
 * The input has been through sh4cc -P.
 */
#include "../rt/host.h"
#ifdef __SH4CC__
#ifndef HEAP_TOTAL
#define HEAP_TOTAL 800000
#endif
char heap[HEAP_TOTAL];
int heap_used;
#else
#include <stdlib.h>
#endif
#include "../rt/rsp.h"
#ifdef __SH4CC__
#define HEAP_STEP 16384
#define ALIGN 4
#else
#define HEAP_STEP 1048576
#define ALIGN 8
#endif
#define NAME_HASH 4096
#define FILES_MAX 400
#define C_DIRS 8
char *c_dirs[C_DIRS]; /* -C: headers of C libraries, all extern "C" */
int c_dir_count;
int plain_names;       /* -n: names for reading, any C compiler takes them */
int rtti;              /* -GR */
char calling = 'A';
char *weak_word = "__declspec(selectany) ";
char *input_name;
struct Buf;
void note_context(struct Buf *b);
void fail(char *what, char *detail);
char *more_memory(int n)
{
#ifdef __SH4CC__
	char *p = heap + heap_used;

	heap_used += (n + 3) & ~3;
	if (heap_used > HEAP_TOTAL) { /* fail() would want some */
		write(2, "sh4cpp: out of memory: compile this on a PC\n", 44);
		exit(1);
	}
	return p;
#else
	char *p = malloc(n);

	if (!p)
		exit(1);
	return p;
#endif
}
struct Pack {
	int at, value;
	struct Pack *next;
};
struct Start { /* #pragma startup and exit */
	int kind, priority;
	char *name;
	struct Start *next;
};
struct Pack *packs;
struct Start *starts;
char *init_segment = "";
void note_pragma(int kind, char *p, int n, int at);
#include "src/base.c"
void note_pragma(int kind, char *p, int n, int at)
{
	struct Pack *k;
	struct Start *s;
	int i;

	if (kind == 'p') {
		k = NEW(Pack);
		k->at = at;
		k->value = *p - '0';
		k->next = packs;
		packs = k;
	} else if (kind == 'i')
		init_segment = n > 1 && p[1] == 'c' ? "040_" : n > 1 && p[1] == 'l' ? "050_" : "";
	else {
		s = NEW(Start);
		for (i = 0; i < n && (is_letter(p[i]) || is_digit(p[i])); i++)
			;
		s->kind = kind;
		s->name = intern_n(p, i);
		for (s->priority = 0; i < n && p[i] != '/'; i++)
			if (is_digit(p[i]))
				s->priority = s->priority * 10 + p[i] - '0';
		s->next = starts;
		starts = s;
	}
}
int pack_at(int at)
{
	struct Pack *p;

	for (p = packs; p; p = p->next)
		if (p->at <= at)
			return p->value;
	return 8;
}
#include "src/names.c"
#include "src/ctext.c"
#include "src/parse.h"
struct Buf out, out_functions, out_tables, out_externs;
struct Class_list {
	struct Class *c;
	struct Class_list *next;
};
struct Class_list *table_list;
struct Class_list *join_class(struct Class *c, struct Class_list *l)
{
	struct Class_list *n = NEW(Class_list);

	n->c = c;
	n->next = l;
	return n;
}
struct Scope *thunk_scope;
int end_count, class_order, is_deleting, static_count;
struct Buf out_data;
char *linkage(struct Sym *f);
char *member_call_text = "->*";
struct Sym *memory_function(char *name, struct Class *c);
struct Sym *ctor_closure(struct Class *c);
struct Ex *explicit_cast(struct Ex *e, struct Type *t);
struct Ex *to_builtin(struct Ex *e, int want_pointer);
struct Type *parse_type_id_or_not(void);
struct Ex *conditional(void);
struct Ex *settle(struct Ex *e);
void instantiate_all(struct Class *c);
void set_vfptrs(struct Class *c);
void set_vbptrs(struct Class *c);
int entry_at(struct Class *virt, int at);
void at_end(struct Sym *v);
struct Ex *assign_base(struct Ex *to, struct Ex *from);
void throw_pointers(struct Type *t, struct Class *d, struct Path at, struct Buf *b, int *n);
struct Sym *whole_dtor_or_not(struct Class *c);
void outer_declaration(int is_c);
int operator_exists(char *op, struct Ex *a);
int is_bits(struct Ex *e) { return e->op == X_FIELD && e->sym->bits >= 0; }
void use_later(struct Sym *y);
#include "src/convert.c"
#include "src/expr.c"
#include "src/template.c"
#include "src/decl.c"
#include "src/stmt.c"
#include "src/output.c"
int operator_exists(char *op, struct Ex *a)
{
	char *name = intern(join("operator", op));
	struct Scope *s;

	if (is_class(a->type) && find_in_class(a->type->cls, name, 0))
		return 1;
	for (s = cur; s; s = s->up)
		if (s->kind != SC_CLASS && find_in_space(s, name, 0, 0))
			return 1;
	return 0;
}
void use_later(struct Sym *y) { (void)y; }

char *read_file(char *path)
{
	int fd = open(path, 0, 0), n, used = 0, size = 65536, i;
	char *b, *old;

	if (fd < 0)
		return 0;
	b = more_memory(size);
	while ((n = read(fd, b + used, size - used - 1)) > 0) {
		used += n;
		if (used >= size - 1) {
			old = b;
			size *= 2;
			b = more_memory(size);
			for (i = 0; i < used; i++)
				b[i] = old[i];
		}
	}
	b[used] = 0;
	close(fd);
	return b;
}
void start(void)
{
	struct Type *t;
	struct Decl d;
	struct Sym *f;
	int i;

	add_keys(base_words, K_BASE);
	add_keys(type_words, K_TYPE);
	add_keys(spec_words, K_SPEC);
	add_keys(skip_words, K_SKIP);
	add_keys(other_words, K_OTHER);
	ctor_key = intern("{ctor}");
	dtor_key = intern("~");
	assign_key = intern("operator=");
	conv_key = intern("operator {}");
	global_scope = cur = new_scope(SC_GLOBAL, 0, 4096);
	thunk_scope = new_scope(SC_GLOBAL, 0, 256);
	wide_type = mk(WCHAR, 0);
	declare(S_TYPE, intern("wchar_t"), wide_type, global_scope);
	back = NEW(Back);
	for (i = 0; i < 4; i++) {
		t = mk(FUNC, i & 1 ? mk(VOID, 0) : ptr_to(mk(VOID, 0)));
		t->params = NEW(Param);
		t->params->type = i & 1 ? ptr_to(mk(VOID, 0)) : mk(UINT, 0);
		d.q.name = intern(i == 0 ? "operator new" : i == 1 ? "operator delete" : i == 2 ? "operator new[]" : "operator delete[]");
		d.q.special = 0;
		d.type = t;
		f = declare_function(global_scope, &d, 0, PUBLIC);
		f->flags |= F_BUILTIN;
	}
	type_info_type = mk(CHAR, 0);
}
int text_order(char *a, char *b)
{
	while (*a && *a == *b)
		a++, b++;
	return *a - *b;
}
/* sh4cpp -init out.c a.o b.o x.lib: a __cxx_init() that starts the global objects of all of them,
 * those of #pragma startup and init_seg first: their names have a number behind __sinit_ */
int make_init(char *output, int count, char **objects)
{
	char *names[256], block[512], name[256], *mark = "__sinit_";
	int i, k, n, fd, got = 0, at = 0, used = 0;

	for (k = 0; k < count; k++) {
		fd = open(objects[k], 0, 0);
		if (fd < 0)
			fail("cannot read ", objects[k]);
		at = 0;
		while ((n = read(fd, block, 512)) > 0)
			for (i = 0; i < n; i++)
				if (at < 8)
					at = block[i] == mark[at] ? at + 1 : block[i] == '_' ? at == 2 ? 2 : 1 : 0;
				else if ((is_letter(block[i]) || is_digit(block[i])) && at < 255) {
					name[at++] = block[i];
				} else {
					char *s = intern_n(name + 8, at - 8);
					for (at = 0; at < used && names[at] != s; at++)
						;
					if (at == used) {
						if (used == 256)
							fail("too many modules with global objects", "");
						for (; at && text_order(s, names[at - 1]) < 0; at--)
							names[at] = names[at - 1];
						names[at] = s;
						used++;
					}
					at = 0;
				}
		close(fd);
	}
	(void)got;
	for (k = 0; k < used; k++)
		P1(&out, "void __sinit_%s(void);\n", names[k]);
	puts_to(&out, "void __cxx_init(void)\n{\n");
	for (k = 0; k < used; k++)
		P1(&out, "\t__sinit_%s();\n", names[k]);
	puts_to(&out, "}\n");
	fd = open(output, OUTPUT_FLAGS, 0644);
	if (fd < 0 || write(fd, text(&out), out.n) != out.n)
		fail("cannot write ", output);
	close(fd);
	return 0;
}
static int tool_main(int argc, char **argv)
{
	int i, fd;
	char *input = 0, *output = 0, *p, *a;

	if (argc > 3 && same_text(argv[1], "-init"))
		return make_init(argv[2], argc - 3, argv + 3);
	for (i = 1; i < argc; i++) {
		a = argv[i];
		if (same_text(a, "-o") && i + 1 < argc)
			output = argv[++i];
		else if (same_text(a, "-C") && i + 1 < argc && c_dir_count < C_DIRS)
			c_dirs[c_dir_count++] = argv[++i];
		else if (same_text(a, "-n")) {
			plain_names = 1;
			weak_word = "__attribute__((weak)) ";
		} else if (same_text(a, "-GR"))
			rtti = 1;
		else if (same_text(a, "-GX"))
			unwinding = 1;
		else if (a[0] == '-')
			fail("unknown option: ", a);
		else
			input = a;
	}
	if (!input || !output) {
		a = "usage: sh4cpp [-GX] [-GR] [-n] [-C dir] input.ii -o output.c\n       sh4cpp -init init.c a.o b.o ...\n";
		write(2, a, length_of(a));
		return 2;
	}
	start();
	p = read_file(input);
	if (!p)
		fail("cannot read ", input);
	for (input_name = a = input; *a; a++)
		if (*a == '/' || *a == '\\')
			input_name = a + 1;
	files[0] = intern(input);
	file_count = 1;
	read_tokens(p);
	pos = 0;
	while (toks[pos].kind != T_END) {
		outer_declaration(0);
		if (type_info_type->kind == CHAR) {
			struct Sym *y = find_here(global_scope, intern("type_info"), 1);

			if (!y)
				y = find_here(global_scope, intern("typeinfo"), 1);
			if (y && is_class(y->type))
				type_info_type = y->type;
		}
	}
	write_all();
	fd = open(output, OUTPUT_FLAGS, 0644);
	if (fd < 0 || write(fd, text(&out), out.n) != out.n)
		fail("cannot write ", output);
	close(fd);
	return 0;
}
