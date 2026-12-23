/* symbols, scopes, classes, templates */
enum { S_VAR, S_FUNC, S_TYPE, S_CONST, S_SPACE, S_TMPL, S_FIELD };
enum {
	F_STATIC = 1, F_VIRTUAL = 2, F_PURE = 4, F_INLINE = 8, F_C = 16 /* extern "C" */, F_CTOR = 32, F_DTOR = 64, F_CONV = 128,
	F_FRIEND = 256, F_EXPLICIT = 512, F_TAG = 1024, F_IMPLICIT = 2048, F_EXTERN = 4096, F_DEFINED = 8192, F_LOCAL = 16384,
	F_WEAK = 32768, F_TEMP = 65536, F_HIDDEN = 131072 /* found through its arguments only */, F_CLOSURE = 262144, F_BUILTIN = 524288 /* nobody declared it */
};
enum { PUBLIC, PROTECTED, PRIVATE };
struct Sym {
	char *name, *cname;
	struct Sym *next;  /* same hash */
	struct Sym *over;  /* same name: overloads */
	struct Sym *order; /* fields as declared */
	struct Type *type;
	struct Scope *scope;
	int kind, flags, access;
	int value, known;    /* constants */
	int body, line;      /* token of : or { */
	struct Scope *bind;  /* where the names of the body are looked up */
	struct Class *vcls;  /* virtual: introduced here */
	int vslot;
	struct Tmpl *tmpl;
	struct Targ *targs;
	struct Scope *space;
	int offset, bits, bit_at; /* fields */
	struct Sym *outer;   /* member of an unnamed union: the field that holds it */
	int state;           /* 1 waits for its body, 2 written */
	int number;
	struct Sym *later;   /* queue */
	struct Param *defs;  /* parameters with default values */
	char *data;          /* its definition in C, written if it is used */
	int used;
	struct Sym *used_next;
};
enum { SC_GLOBAL, SC_CLASS, SC_BLOCK, SC_TMPL };
#define USING_MAX 24
struct Scope {
	int kind, mask;
	struct Scope *up;
	struct Sym **tab;
	struct Class *cls;
	struct Sym *sym; /* namespace, function */
	struct Scope **use; /* using namespace */
	int uses;
	struct Local *locals; /* to destroy, last first */
};
struct Local {
	struct Sym *var;
	struct Local *next;
	int flag; /* number of a variable that tells whether it lives */
};
#define BASES_MAX 16
struct Base {
	struct Class *cls;
	int virt, access, offset;
};
struct Class {
	char *name, *cname;
	struct Sym *sym;
	struct Scope *scope;
	struct Base bases[BASES_MAX];
	int base_count;
	struct Class **vbases; /* all virtual bases */
	int *vbase_at;
	int vbase_count;
	int vfptr, vbptr;      /* offsets, -1 none */
	int own_vfptr, own_vbptr;
	struct Class *primary; /* the base whose table is extended */
	struct Sym **slots;
	int slot_count;
	int size, nvsize, align, pack;
	struct Sym *fields, *last_field;
	int state;             /* 0 only declared, 1 being read, 2 complete */
	int key;               /* 'V' class, 'U' struct, 'T' union */
	struct Tmpl *tmpl;
	struct Targ *targs;
	int body;
	int used, vtable_done, number;
	struct Class *all;
	struct Sym *imp[4];    /* implicit default constructor, copy, assignment, destructor */
	int imp_done, rtti_done, local;
	int empty, abstract, order;
	struct Friend *friends;
};
struct Tmpl {
	char *name;
	struct Sym *params; /* linked by order; value is the position */
	int is_class, start; /* token behind template<...> */
	struct Scope *scope;
	struct Spec *specs;
	struct Outside *outside; /* members defined outside */
	struct Class *instances;
	struct Sym *functions;
	struct Tmpl *next;
	struct Class *owner;
	int flags;
	int defined;
};
struct Spec { /* a specialization */
	struct Sym *params;
	struct Targ *args;
	int start;
	struct Spec *next;
	struct Scope *scope;
};
struct Outside {
	struct Sym *params;
	int start; /* the declaration */
	char *name; /* of the member */
	struct Outside *next;
	struct Scope *scope;
	struct Tmpl *inner; /* a member template */
	int argcount;
};
