/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* Memory, text buffers, tokens and types */

/* ---- memory: never given back, the program is short-lived ---- */
char *heap_at, *heap_end;
char *alloc(int n)
{
	char *p;
	int i;

	n = (n + ALIGN - 1) & ~(ALIGN - 1);
	if (heap_end - heap_at < n) {
		heap_at = more_memory(n > HEAP_STEP ? n : HEAP_STEP);
		heap_end = heap_at + (n > HEAP_STEP ? n : HEAP_STEP);
	}
	p = heap_at;
	heap_at += n;
	for (i = 0; i < n; i++)
		p[i] = 0;
	return p;
}
/* trees and their text live until the end of the function or declaration */
struct Chunk {
	struct Chunk *next;
	char *end;
};
struct Chunk *chunks, *chunk;
char *passing_at;
char *passing(int n)
{
	char *p;
	int i, size;

	n = (n + ALIGN - 1) & ~(ALIGN - 1);
	while (!chunk || chunk->end - passing_at < n) {
		if (chunk ? !chunk->next : !chunks) {
			size = n + (int)sizeof(struct Chunk) > HEAP_STEP / 2 ? n + (int)sizeof(struct Chunk) : HEAP_STEP / 2;
			p = alloc(size);
			((struct Chunk *)p)->end = p + size;
			if (chunk)
				chunk->next = (struct Chunk *)p;
			else
				chunks = (struct Chunk *)p;
		}
		chunk = chunk ? chunk->next : chunks;
		passing_at = (char *)(chunk + 1);
	}
	p = passing_at;
	passing_at += n;
	for (i = 0; i < n; i++)
		p[i] = 0;
	return p;
}
void forget_trees(void) { chunk = 0; }
#define NEW(type) ((struct type *)alloc(sizeof(struct type)))

struct Buf {
	char *p;
	int n, cap;
	int temp; /* gone with the trees */
};
char *spare[28]; /* outgrown buffers of 1 << i bytes, each begins with the next */
void put(struct Buf *b, int c)
{
	char *old = b->p;
	int i, k;

	if (b->n + 1 >= b->cap) {
		b->cap = b->cap ? b->cap * 2 : 32;
		for (k = 5; 1 << k < b->cap; k++)
			;
		b->p = b->temp ? passing(b->cap) : spare[k];
		if (b->temp)
			;
		else if (b->p)
			spare[k] = *(char **)b->p;
		else
			b->p = alloc(b->cap);
		for (i = 0; i < b->n; i++)
			b->p[i] = old[i];
		if (old && !b->temp) {
			*(char **)old = spare[k - 1];
			spare[k - 1] = old;
		}
	}
	b->p[b->n++] = c;
	b->p[b->n] = 0;
}
void drop(struct Buf *b) /* its text isn't needed any more */
{
	int k;

	for (k = 5; 1 << k < b->cap; k++)
		;
	if (b->p && !b->temp) {
		*(char **)b->p = spare[k];
		spare[k] = b->p;
	}
	b->p = 0;
	b->n = b->cap = 0;
}
void puts_to(struct Buf *b, char *s)
{
	while (*s)
		put(b, *s++);
}
char *number(int n)
{
	static char *known[100];
	char *s;
	unsigned u = n < 0 ? -(unsigned)n : n;

	if (u < 100 && n >= 0 && known[n])
		return known[n];
	s = alloc(n >= 0 && n < 1000 ? 4 : 12) + (n >= 0 && n < 1000 ? 3 : 11);
	do
		*--s = '0' + u % 10;
	while (u /= 10);
	if (n < 0)
		*--s = '-';
	else if (n < 100)
		known[n] = s;
	return s;
}
/* %s takes the next text */
void print3(struct Buf *b, char *f, char *x, char *y, char *z)
{
	for (; *f; f++)
		if (*f == '%' && f[1] == 's') {
			f++;
			puts_to(b, x);
			x = y;
			y = z;
		} else
			put(b, *f);
}
#define P1(b, f, x) print3(b, f, x, 0, 0)
#define P2(b, f, x, y) print3(b, f, x, y, 0)
#define P3(b, f, x, y, z) print3(b, f, x, y, z)
char *text(struct Buf *b) { return b->p ? b->p : ""; }
char *join3(char *a, char *b, char *c)
{
	int i, j = 0, k = 0;
	char *s;

	for (i = 0; a[i]; i++)
		;
	while (b[j])
		j++;
	while (c[k])
		k++;
	s = alloc(i + j + k + 1);
	for (k = 0; c[k]; k++)
		s[i + j + k] = c[k];
	for (j = 0; b[j]; j++)
		s[i + j] = b[j];
	for (i = 0; a[i]; i++)
		s[i] = a[i];
	return s;
}
char *join(char *a, char *b)
{
	return join3(a, b, "");
}
int same_text(char *a, char *b)
{
	while (*a && *a == *b) {
		a++;
		b++;
	}
	return *a == *b;
}
int begins(char *s, char *with)
{
	while (*with)
		if (*s++ != *with++)
			return 0;
	return 1;
}
int length_of(char *s)
{
	int n = 0;

	while (s[n])
		n++;
	return n;
}

/* equal names are one string */
struct Name {
	struct Name *next;
	char *s;
};
struct Name *names[NAME_HASH];
unsigned hash_of(char *s, int n)
{
	unsigned h = 5381;

	while (n--)
		h = h * 33 + *s++;
	return h ^ h >> 11;
}
char *intern_n(char *s, int n)
{
	unsigned h = hash_of(s, n) & (NAME_HASH - 1);
	struct Name *p;
	int i;

	for (p = names[h]; p; p = p->next) {
		for (i = 0; i < n && p->s[i] == s[i]; i++)
			;
		if (i == n && !p->s[n])
			return p->s;
	}
	p = NEW(Name);
	p->s = alloc(n + 1);
	for (i = 0; i < n; i++)
		p->s[i] = s[i];
	p->next = names[h];
	names[h] = p;
	return p->s;
}
char *intern(char *s) { return intern_n(s, length_of(s)); }

/* ---- tokens ---- */
enum { T_END, T_ID, T_NUM, T_STR, T_CHAR, T_PUNCT };
struct Tok {
	char *s;
	int line;
	short file;
	char kind, key;
};
struct Tok *toks;
int tok_count, tok_cap, pos, half; /* half: the first > of >> is gone */
char *files[FILES_MAX];
int file_count, file_now;

void fail(char *what, char *detail)
{
	struct Buf b;
	struct Tok *t = &toks[pos < tok_count ? pos : tok_count - 1];

	b.p = 0;
	b.n = b.cap = b.temp = 0;
	if (tok_count)
		P3(&b, "sh4cpp: %s:%s: '%s': ", files[t->file], number(t->line), t->s);
	else
		puts_to(&b, "sh4cpp: ");
	puts_to(&b, what);
	puts_to(&b, detail);
	put(&b, '\n');
	note_context(&b);
	write(2, b.p, b.n);
	exit(1);
}

enum { K_NONE, K_BASE, K_TYPE, K_SPEC, K_SKIP, K_OTHER };
char *base_words[] = {"void", "char", "short", "int", "long", "signed", "unsigned", "float", "double", "bool", "__int64",
                      "__int32", "__int16", "__int8", "__wchar_t", 0};
char *type_words[] = {"class", "struct", "union", "enum", "typename", 0};
char *spec_words[] = {"const", "volatile", "static", "extern", "inline", "virtual", "typedef", "register", "auto", "friend",
                      "explicit", "mutable", "__inline", "__forceinline", "_inline", "__declspec", "_declspec", "__const", 0};
char *skip_words[] = {"__cdecl", "_cdecl", "cdecl", "__stdcall", "_stdcall", "__fastcall", "_fastcall", "__pascal", "_pascal", "pascal",
                      "PASCAL", "__far", "_far", "far", "__near", "_near", "near", "__huge", "_huge", "huge", "__export", "_export",
                      "__import", "_import", "__loadds", "_loadds", "__saveregs", "_saveregs", "__interrupt", "__thread", "__rtti",
                      "__thiscall", "__unaligned", "__msfastcall", "__extension__", "__restrict", "_cs", "_ds", "_es", "_ss", "_seg", "__ss",
                      "__cs", "__ds", "__es", 0};
char *other_words[] = {"operator", "template", "this", "new", "delete", "sizeof", "return", "if", "else", "while", "for", "do", "switch",
                       "case", "default", "break", "continue", "goto", "try", "catch", "throw", "namespace", "using", "public", "private",
                       "protected", "true", "false", "typeid", "dynamic_cast", "static_cast", "const_cast", "reinterpret_cast",
                       "__asm", "asm", "_asm", "__try", "__finally", "__except", "__leave", "__uuidof", "__alignof__", 0};
struct Key {
	char *s;
	char key;
	struct Key *next;
};
struct Key *keys[64];
void add_keys(char **list, int key)
{
	struct Key *k;
	unsigned h;

	for (; *list; list++) {
		k = NEW(Key);
		k->s = intern(*list);
		k->key = key;
		h = hash_of(*list, length_of(*list)) & 63;
		k->next = keys[h];
		keys[h] = k;
	}
}
int key_of(char *s, int n)
{
	struct Key *k;

	for (k = keys[hash_of(s, n) & 63]; k; k = k->next)
		if (k->s == s)
			return k->key;
	return K_NONE;
}
void add_tok(int kind, char *s, int n, int line)
{
	struct Tok *old = toks;
	int i;

	if (tok_count >= tok_cap) {
		tok_cap = tok_cap ? tok_cap * 2 : 1024;
		toks = (struct Tok *)alloc(tok_cap * sizeof(struct Tok));
		for (i = 0; i < tok_count; i++)
			toks[i] = old[i];
	}
	toks[tok_count].kind = kind;
	toks[tok_count].s = intern_n(s, n);
	toks[tok_count].line = line;
	toks[tok_count].file = file_now;
	toks[tok_count].key = kind == T_ID ? key_of(toks[tok_count].s, n) : 0;
	tok_count++;
}
int is_letter(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '$'; }
int is_digit(int c) { return c >= '0' && c <= '9'; }
char *long_puncts[] = {"<<=", ">>=", "...", "->*", "::", "->", ".*", "<<", ">>", "<=", ">=", "==", "!=", "&&", "||",
                       "++",  "--",  "+=",  "-=",  "*=", "/=", "%=", "&=", "|=", "^=", 0};
void cur_file(char *s, int n)
{
	s = intern_n(s, n);
	for (file_now = file_count - 1; file_now >= 0; file_now--)
		if (files[file_now] == s)
			return;
	if (file_count >= FILES_MAX)
		fail("too many files", "");
	file_now = file_count;
	files[file_count++] = s;
}
/* the text of sh4cc -P: no comments, no directives but #line */
void read_tokens(char *p)
{
	char *q;
	int line = 1, i, c;

	if (!tok_cap) {
		for (q = p; *q; q++)
			;
		tok_cap = (q - p) / 3 + 64;
		toks = (struct Tok *)alloc(tok_cap * sizeof(struct Tok));
	}
	for (;;) {
		while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\f' || *p == '\v' || *p == '\n' || *p == '\\')
			if (*p++ == '\n')
				line++;
		if (!*p || *p == 26)
			break;
		if (*p == '#' && p[2] == ' ' && p[1] != ' ') { /* #p 4 is #pragma pack; #s f 16, #e f 16, #i (lib) */
			for (q = p; *q && *q != '\n'; q++)
				;
			note_pragma(p[1], p + 3, q - p - 3, tok_count);
			line--;
			p = q;
			continue;
		}
		if (*p == '#') {
			for (q = p + 1; *q == ' ' || is_letter(*q); q++)
				;
			if (is_digit(*q)) {
				for (line = 0; is_digit(*q); q++)
					line = line * 10 + *q - '0';
				while (*q == ' ')
					q++;
				if (*q == '"') {
					for (p = ++q; *q && *q != '"'; q++)
						;
					cur_file(p, q - p);
				}
				line--;
			}
			for (p = q; *p && *p != '\n'; p++)
				;
			continue;
		}
		q = p;
		c = *p;
		if (c == 'L' && (p[1] == '"' || p[1] == '\''))
			c = *++q;
		if (is_letter(c)) {
			while (is_letter(*q) || is_digit(*q))
				q++;
			c = key_of(intern_n(p, q - p), q - p);
			if (c != K_SKIP)
				add_tok(T_ID, p, q - p, line);
		} else if (is_digit(c) || (c == '.' && is_digit(p[1]))) {
			while (is_letter(*q) || is_digit(*q) || *q == '.' ||
			       ((*q == '+' || *q == '-') && (q[-1] == 'e' || q[-1] == 'E') && p[1] != 'x' && p[1] != 'X'))
				q++;
			add_tok(T_NUM, p, q - p, line);
		} else if (c == '"' || c == '\'') {
			for (q++; *q && *q != c; q++)
				if (*q == '\\' && q[1])
					q++;
			q++;
			add_tok(c == '"' ? T_STR : T_CHAR, p, q - p, line);
		} else {
			for (i = 0; long_puncts[i]; i++)
				if (begins(p, long_puncts[i]))
					break;
			q = p + (long_puncts[i] ? length_of(long_puncts[i]) : 1);
			add_tok(T_PUNCT, p, q - p, line);
		}
		p = q;
	}
	add_tok(T_END, "end of file", 11, line);
}

char *tok(void) { return half ? ">" : toks[pos].s; }
int is(char *s)
{
	char *t = half ? ">" : toks[pos].s;

	return *t == *s && toks[pos].kind != T_STR && toks[pos].kind != T_CHAR && same_text(t, s);
}
int is_at(int at, char *s) { return *toks[at].s == *s && toks[at].kind != T_STR && toks[at].kind != T_CHAR && same_text(toks[at].s, s); }
void next(void)
{
	half = 0;
	if (toks[pos].kind != T_END)
		pos++;
}
int accept(char *s)
{
	if (!is(s))
		return 0;
	next();
	return 1;
}
void expect(char *s)
{
	if (!accept(s))
		fail("expected ", s);
}
int accept_greater(void)
{
	if (is(">")) {
		next();
		return 1;
	}
	if (is(">>")) {
		half = 1;
		return 1;
	}
	return 0;
}
/* pos is at an opening bracket; goes behind the closing one */
void skip_balanced(void)
{
	int depth = 0;

	do {
		if (toks[pos].kind == T_END)
			fail("a bracket is never closed", "");
		if (is("(") || is("[") || is("{"))
			depth++;
		else if (is(")") || is("]") || is("}"))
			depth--;
		next();
	} while (depth);
}
/* < ... > of a template, by counting */
void skip_angles(void)
{
	int depth = 0;

	do {
		if (is("("))  {
			skip_balanced();
			continue;
		}
		if (is("<"))
			depth++;
		else if (is(">"))
			depth--;
		else if (is(">>"))
			depth -= 2;
		else if (toks[pos].kind == T_END || is(";") || is("{"))
			fail("'>' expected", "");
		next();
	} while (depth > 0);
}

/* ---- types ---- */
enum {
	VOID, BOOL, CHAR, SCHAR, UCHAR, SHORT, USHORT, WCHAR, INT, UINT, LONG, ULONG, LLONG, ULLONG, FLOAT, DOUBLE, LDOUBLE,
	ENUM, PTR, REF, ARRAY, FUNC, CLASS, MEMPTR, TPARAM, TSPEC, TDEP
};
enum { CONST = 1, VOLATILE = 2 };
struct Param {
	struct Type *type;
	char *name;
	int def; /* token of the default value */
	struct Param *next;
};
struct Type {
	short kind;
	char cv;       /* of a FUNC: of *this */
	char variadic;
	struct Type *to;
	int n;         /* elements, -1 not given */
	struct Class *cls;   /* CLASS; MEMPTR: member of */
	struct Sym *sym;     /* ENUM, TPARAM, ARRAY with a template's length */
	struct Param *params;
	struct Tmpl *tmpl;   /* TSPEC */
	struct Targ *targs;
	char *name;          /* TDEP */
	struct Type *ptr;    /* the pointer to it, if there was one */
};
struct Targ {
	struct Type *type; /* or a number */
	int value;
	struct Tmpl *tmpl; /* or a template */
	struct Sym *sym;   /* or the address of something, or a template's number parameter */
	struct Targ *next;
};
#include "parts.h"
struct Type simple_types[LDOUBLE + 1];
struct Type *mk(int kind, struct Type *to)
{
	struct Type *t;

	if (kind <= LDOUBLE) {
		simple_types[kind].kind = kind;
		return &simple_types[kind];
	}
	t = NEW(Type);
	t->kind = kind;
	t->to = to;
	return t;
}
struct Type *ptr_to(struct Type *t)
{
	if (!t->ptr || t->ptr->to != t)
		t->ptr = mk(PTR, t);
	return t->ptr;
}
struct Type *ref_to(struct Type *t) { return t->kind == REF ? t : mk(REF, t); }
struct Type *with_cv(struct Type *t, int cv)
{
	struct Type *n;

	if (t->cv == cv || t->kind == REF)
		return t;
	n = NEW(Type);
	*n = *t;
	n->cv = cv;
	return n;
}
struct Type *add_cv(struct Type *t, int cv)
{
	struct Type *n;

	if (t->kind == ARRAY) {
		if ((t->to->cv | cv) == t->to->cv)
			return t;
		n = NEW(Type);
		*n = *t;
		n->to = add_cv(t->to, cv);
		return n;
	}
	return t->kind == FUNC ? t : with_cv(t, t->cv | cv);
}
struct Type *plain(struct Type *t) { return with_cv(t, 0); }
int same_targs(struct Targ *a, struct Targ *b);
int same(struct Type *a, struct Type *b)
{
	struct Param *p, *q;

	if (a == b)
		return 1;
	if (a->kind != b->kind || a->cv != b->cv)
		return 0;
	switch (a->kind) {
	case PTR:
	case REF:
		return same(a->to, b->to);
	case ARRAY:
		return same(a->to, b->to) && (a->n == b->n || a->n < 0 || b->n < 0) && a->sym == b->sym;
	case MEMPTR:
		return a->cls == b->cls && same(a->to, b->to);
	case CLASS:
		return a->cls == b->cls;
	case ENUM:
		return a->sym == b->sym;
	case TPARAM:
		return a->sym == b->sym || a->sym->value == b->sym->value;
	case TSPEC:
		return a->tmpl == b->tmpl && same_targs(a->targs, b->targs);
	case TDEP:
		return a->name == b->name;
	case FUNC:
		if (a->variadic != b->variadic || !same(a->to, b->to))
			return 0;
		for (p = a->params, q = b->params; p && q; p = p->next, q = q->next)
			if (!same(plain(p->type), plain(q->type)))
				return 0;
		return !p && !q;
	}
	return 1;
}
int same_params(struct Type *a, struct Type *b)
{
	struct Param *p, *q;

	if (a->variadic != b->variadic || a->cv != b->cv)
		return 0;
	for (p = a->params, q = b->params; p && q; p = p->next, q = q->next)
		if (!same(plain(p->type), plain(q->type)))
			return 0;
	return !p && !q;
}
int same_targs(struct Targ *a, struct Targ *b)
{
	for (; a && b; a = a->next, b = b->next)
		if (!a->type != !b->type || (a->type ? !same(a->type, b->type) : a->value != b->value || a->tmpl != b->tmpl || a->sym != b->sym))
			return 0;
	return !a && !b;
}
int is_integer(struct Type *t) { return t->kind >= BOOL && t->kind <= ULLONG; }
int is_arith(struct Type *t) { return t->kind >= BOOL && t->kind <= LDOUBLE; }
int is_real(struct Type *t) { return t->kind >= FLOAT && t->kind <= LDOUBLE; }
int is_class(struct Type *t) { return t->kind == CLASS; }
int is_depend(struct Type *t)
{
	struct Param *p;
	struct Targ *a;

	for (; t; t = t->to) {
		if (t->kind == TPARAM || t->kind == TDEP || (t->kind == ARRAY && t->sym))
			return 1;
		if (t->kind == TSPEC)
			return 1;
		if (t->kind == FUNC)
			for (p = t->params; p; p = p->next)
				if (is_depend(p->type))
					return 1;
		if (t->kind == MEMPTR && !t->cls)
			return 1;
		if (t->kind == CLASS)
			for (a = t->cls->targs; a; a = a->next)
				if (a->type && is_depend(a->type))
					return 1;
	}
	return 0;
}
