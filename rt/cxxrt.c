/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* What C++ programs need at run time: arrays of objects, exceptions, dynamic_cast.
 * The names between ` ` are Microsoft's.  Wants malloc, free and exit from the C library. */
void *malloc(unsigned int size);
void free(void *p);
void exit(int status);

__declspec(selectany) void *`??2@YAPAXI@Z`(unsigned int size) { return malloc(size ? size : 1); } /* operator new */
__declspec(selectany) void *`??_U@YAPAXI@Z`(unsigned int size) { return malloc(size ? size : 1); }
__declspec(selectany) void `??3@YAXPAX@Z`(void *p)
{
	if (p)
		free(p);
}
__declspec(selectany) void `??_V@YAXPAX@Z`(void *p)
{
	if (p)
		free(p);
}
__declspec(selectany) void _purecall(void) { exit(25); } /* R6025 */

void *__vec_ctor(char *p, int size, unsigned int n, void (*f)(void *))
{
	char *q = p;

	for (; n; n--, q += size)
		f(q);
	return p;
}
void *__vec_dtor(char *p, int size, unsigned int n, void (*f)(void *))
{
	char *q = p + size * n;

	for (; n; n--) {
		q -= size;
		f(q);
	}
	return p;
}
void __copy(char *to, char *from, int n)
{
	while (n--)
		*to++ = *from++;
}

/* ---- the end of the program ---- */
struct End {
	void (*f)(void);
	struct End *next;
};
static struct End *ends;
void __at_end(void (*f)(void))
{
	struct End *e = malloc(sizeof(struct End));

	e->f = f;
	e->next = ends;
	ends = e;
}
void __cxx_end(void)
{
	struct End *e;

	while (ends) {
		e = ends;
		ends = e->next;
		e->f();
	}
}

/* ---- exceptions ----
 * A try block has a frame of 16 words: outer frame, objects alive, exceptions being handled, -, registers.
 * A thrown object stands behind a header of 4 words: next, throw information, address for the handler. */
__asm__ int __setjmp(int *buf)
{
	"        add     #36,r4"
	"        sts.l   pr,@-r4"
	"        mov.l   r15,@-r4"
	"        mov.l   r14,@-r4"
	"        mov.l   r13,@-r4"
	"        mov.l   r12,@-r4"
	"        mov.l   r11,@-r4"
	"        mov.l   r10,@-r4"
	"        mov.l   r9,@-r4"
	"        mov.l   r8,@-r4"
	"        rts"
	"        mov     #0,r0"
}
__asm__ void __jump(int *buf)
{
	"        mov.l   @r4+,r8"
	"        mov.l   @r4+,r9"
	"        mov.l   @r4+,r10"
	"        mov.l   @r4+,r11"
	"        mov.l   @r4+,r12"
	"        mov.l   @r4+,r13"
	"        mov.l   @r4+,r14"
	"        mov.l   @r4+,r15"
	"        lds.l   @r4+,pr"
	"        rts"
	"        mov     #1,r0"
}
static int *frames, *objects, *handled, *thrown;
void (*__terminate_handler)(void);
void __eh_enter(int *frame)
{
	frame[0] = (int)frames;
	frame[1] = (int)objects;
	frame[2] = (int)handled;
	frames = frame;
}
void __eh_leave(int *frame) { frames = (int *)frame[0]; }
/* objects on the stack that die when an exception passes them */
void __eh_push(int *node, void *object, void *dtor)
{
	node[0] = (int)objects;
	node[1] = (int)object;
	node[2] = (int)dtor;
	objects = node;
}
void __eh_pop(int *node) { objects = (int *)node[0]; }
void *__eh_alloc(int size) { return (int *)malloc(size + 16) + 4; }
static void drop(int *e)
{
	int *info = (int *)e[1];

	if (info[0])
		((void (*)(void *))info[0])(e + 4);
	free(e);
}
void __eh_end(void)
{
	int *e = handled;

	handled = (int *)e[0];
	drop(e);
}
static void unwind(void)
{
	int *f = frames, *o;

	if (!f) {
		if (__terminate_handler)
			__terminate_handler();
		exit(3);
	}
	while (objects != (int *)f[1]) {
		o = objects;
		objects = (int *)o[0];
		((void (*)(void *))o[2])((void *)o[1]);
	}
	while (handled != (int *)f[2])
		__eh_end();
	frames = (int *)f[0];
	__jump(f + 4);
}
void __eh_throw(void *object, int *info)
{
	thrown = (int *)object - 4;
	thrown[1] = (int)info;
	unwind();
}
void __eh_rethrow(void)
{
	if (!thrown) {
		if (!handled)
			exit(3);
		thrown = handled;
		handled = (int *)thrown[0];
	}
	unwind();
}
static int same_type(int *a, int *b) /* one type may have a descriptor in each module */
{
	char *s = (char *)(a + 2), *t = (char *)(b + 2);

	if (a == b)
		return 1;
	while (*s && *s == *t) {
		s++;
		t++;
	}
	return *s == *t;
}
int __eh_match(int *frame, void *type)
{
	int *info = (int *)thrown[1], n = info[1] & 0xffffff, i;

	for (i = 0; i < n; i++)
		if (same_type((int *)info[2 + 2 * i], type)) {
			thrown[2] = info[3 + 2 * i];
			return 1;
		}
	return 0;
}
void __eh_begin(int *frame)
{
	int *e = thrown;

	thrown = 0;
	e[0] = (int)handled;
	handled = e;
}
void *__eh_object(void)
{
	int *e = handled;

	if (((int *)e[1])[1] >> 30 & 1) { /* a pointer: moved to the base that is caught */
		e[3] = e[4] ? e[4] + e[2] : 0;
		return e + 3;
	}
	return (char *)(e + 4) + e[2];
}
void *__eh_pointer(void) { return *(void **)__eh_object(); }

/* ---- type information, laid out as Microsoft's ----
 * In front of a table: { 0, table's offset, 0, descriptor, hierarchy }; hierarchy: { 0, 0, n, list };
 * the list has { descriptor, 0, offset, vbptr or -1, place in the vbtable, 0 } for each base. */
void *__RTtypeid(void *p, int table)
{
	int *locator = (int *)(*(int **)((char *)p + table))[-1];

	return (void *)locator[3];
}
void `??1type_info@@UAA@XZ`(void *this) {}
void *__RTDynamicCast(void *p, int table, void *from, void *to, int is_reference)
{
	int *locator, *list, *b, i, at;
	char *whole;

	if (!p)
		return 0;
	locator = (int *)(*(int **)((char *)p + table))[-1];
	whole = (char *)p + table - locator[1];
	if (!to)
		return whole;
	list = (int *)((int *)locator[4])[3];
	for (i = 0; i < ((int *)locator[4])[2]; i++) {
		b = (int *)list[i];
		if (!same_type((int *)b[0], to))
			continue;
		at = b[2];
		if (b[3] >= 0)
			at += b[3] + *(int *)(*(char **)(whole + b[3]) + b[4]);
		return whole + at;
	}
	if (is_reference)
		__eh_throw(__eh_alloc(4), 0);
	return 0;
}
/* the driver makes one of these that calls the __sinit_ functions of all modules */
__declspec(selectany) void __cxx_init(void) {}
