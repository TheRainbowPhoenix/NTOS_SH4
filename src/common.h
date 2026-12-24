/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* Workspace shared by the compiler passes */

/*
 * Two sizes, one compiler: both write the same objects.
 * POCKET runs from a 944K arena (image, tables and stack), HOST from a PC's memory.
 * A build made by sh4cc is a pocket one unless told otherwise.
 */
#if !defined(SH4CC_HOST) && !defined(SH4CC_POCKET)
#ifdef __SH4CC__
#define SH4CC_POCKET
#else
#define SH4CC_HOST
#endif
#endif

#ifdef SH4CC_HOST
/* The desk model */
#define SOURCE_MAX    1048576
#define CODE_MAX      600000
#define DATA_MAX      65536
#define STRING_MAX    65536
#define POOL_MAX      8000000
#define NODE_MAX      41000
#define TYPE_MAX      60000
#define SYMBOL_MAX    60000
#define MACRO_MAX     30000
#define MAXIR         30000
#define MAXARG        8000
#define MAXV          8192
#define SWITCH_MAX    8000
#define MAXW          256
#define MAXB          8000
#define SETS          200000
#define MATRIX        2000000
#define FIXUP_MAX     40000
#define JUMP_MAX      8000
#define TABLE_FIX_MAX 12000
#else
/* The pocket model */
#define SOURCE_MAX    57344 /* one 8 KB window per open file */
#define CODE_MAX      92160 /* .text of one object */
#define DATA_MAX      16384 /* window on .data */
#define STRING_MAX    8192  /* window on string literals */
#define POOL_MAX      73728
#define NODE_MAX      4100 /* per function */
#define TYPE_MAX      1500
#define SYMBOL_MAX    2400
#define MACRO_MAX     2200
#define MAXIR         2400
#define MAXARG        1000
#define MAXV          1500
#define SWITCH_MAX    800
#define MAXW          47 /* MAXV / 32, rounded up */
#define MAXB          400
#define SETS          4096
#define MATRIX        20352 /* 1100 values once renumbered */
#define FIXUP_MAX     2800
#define JUMP_MAX      600
#define TABLE_FIX_MAX 800
#endif
#define WINDOW       8192
#define RELOC_BUFFER 128
#ifdef SH4CC_HOST
#define FILE_DEPTH   40
#define INPUT_MAX    300
#define TOKEN_MAX    16384
#define EXPAND_MAX   262144 /* text of macro invocations being expanded */
#else
#define FILE_DEPTH   12
#define INPUT_MAX    40
#define TOKEN_MAX    2048
#define EXPAND_MAX   12288
#endif
#define HASH_MAX     128

enum { TVOID, TCHAR, TSHORT, TINT, TPTR, TARR, TSTRUCT, TFUNC, TFLOAT, TLONG };
enum { SLOCAL, SGLOBAL, SFUNC, SENUM, STYPEDEF, STAG, SMEMBER };
enum { KEOF, KNUM, KID, KSTR, KPUNCT };
/* Reloc target, symbol or section */
enum { REL_NONE, REL_SYMBOL, REL_TEXT, REL_STRING, REL_DATA, REL_BSS };
/* expression nodes, then statement nodes */
enum {
	NNUM = 1,
	NVAR,
	NSTR,
	NADD,
	NSUB,
	NMUL,
	NDIV,
	NMOD,
	NAND,
	NOR,
	NXOR,
	NSHL,
	NSHR,
	NEQ,
	NNE,
	NLT,
	NLE,
	NLAND,
	NLOR,
	NNOT,
	NBNOT,
	NNEG,
	NASSIGN,
	NOPASSIGN,
	NPOSTINC,
	NADDR,
	NDEREF,
	NMEMBER,
	NCALL,
	NCOND,
	NCOMMA,
	NCAST,
	NFUNCADDR,
	NVARARGS,
	NCOPY,
	NBITS, /* bit field: lhs the word, rhs its value, third the width, value the shift */
	NSTMTS, /* ({ ... }): lhs the statements, rhs the value */
	SEXPR,
	SIF,
	SFOR,
	SDO,
	SRET,
	SBLOCK,
	SBREAK,
	SCONT,
	SSWITCH,
	SCASE,
	SDEFAULT,
	SASM,
	SLABEL,
	SGOTO
};

struct Type {
	int size;
	short kind, align;
	char uns, vol, abi; /* abi: of a function */
	struct Type *base;
	struct Sym *members;
};
#define PARAM_MAX 16 /* of a macro */
#ifdef SH4CC_HOST
#define ARGS_MAX 256 /* words of a call */
#else
#define ARGS_MAX 48
#endif
enum { ABI_GCC, ABI_SHC, ABI_MS };
int abi_now; /* of functions declared here: -abi, #pragma abi */
struct Sym {
	char kind, address_taken;
	/* Global binding */
	char section, is_static, defined;
	char weak;
	char abi;   /* of a function */
	char place; /* parameter: 1 on SHC's stack, 2 address of the result */
	char *name;
	struct Type *type;
	struct Sym *next, *chain; /* chain: globals with the same hash */
	int offset, vreg, uses;
	int value;
	struct Node *body;
	struct Sym *params, *locals, *next_local;
	int index; /* in the object file */
	char *sig; /* f float, i integer, . varargs */
};
struct Node {
	int op, value;
	struct Type *type;
	struct Node *lhs, *rhs, *third, *body, *next;
	struct Sym *sym;
};
/* Resume here after #include or macro expansion */
struct Input {
	char *resume, *file_name, *body;
	int line, is_file, source_mark, expand_mark;
};

char source_arena[SOURCE_MAX];
int source_used;
char pool[POOL_MAX];
int pool_used;
struct Node nodes[NODE_MAX];
int node_count;
struct Type types[TYPE_MAX];
int type_count;
struct Sym symbols[SYMBOL_MAX];
int symbol_count;
struct Sym *globals, *locals, *tags, *current_function;
struct Type *type_void, *type_char, *type_int, *type_uint, *type_float, *type_long, *type_ulong, *type_wide, *type_byte;
unsigned char code[CODE_MAX];
int code_pos;
/* Older bytes on disk */
struct Spool {
	char *suffix;
	int fd, flushed;
};
char data[DATA_MAX];
int data_size, bss_size;
struct Spool data_spool;
char strings[STRING_MAX];
int string_size;
struct Spool string_spool;
char reloc_records[RELOC_BUFFER * 12];
int reloc_count;
struct Spool reloc_spool;
char *output_path;
/* Scratch space at the high end */
int in_function, local_symbols, local_types, local_pool;
/* source lines of __asm__ functions, each function's list ends with 0 */
#define ASM_LINE_MAX 400
char *asm_lines[ASM_LINE_MAX];
int asm_line_count, declared_asm;
/* texts of __asm__ statements and the functions made of them */
#define INLINE_MAX 24
char *inline_text[INLINE_MAX];
struct Sym *inline_sym[INLINE_MAX];
int inline_count;

#ifndef SH4CC_POCKET
enum {
	OBF_SUBST = 1,
	OBF_OPAQUE = 2,
	OBF_DSP = 4,
	OBF_SHUFFLE = 8,
	OBF_FLATTEN = 16,
	OBF_EXC = 32,
	OBF_UNPACK = 64,
	OBF_BTU = 128,
	OBF_VM = 256,
	OBF_MBA = 512,
	OBF_SMC = 1024
};
struct Obf {
	int on;      /* any protection at all */
	int mask;    /* which layers */
	int level;   /* 0..4, for reporting */
	int dsp_rate;    /* percent of eligible ops routed through the DSP */
	int subst_rate;  /* percent of eligible ops substituted */
	int opaque_rate; /* percent of branch points given an opaque guard */
	unsigned seed;   /* reproducible randomness */
	unsigned state;  /* PRNG state */
	int sat;         /* use SR.S saturation detours and opaque constants */
	int mba_rate;    /* percent of ops expanded to Mixed Boolean-Arithmetic */
	int dsp_level;   /* 1 per-op, 2 multi-register, 3 X/Y RAM scratch stack */
	int vm_hard;        /* -obf-gate: hardened encrypted VM */
	char *vm_names[16]; /* functions to run under the VM */
	int vm_count;
	char *smc_names[16]; /* functions to self-modify */
	int smc_count;
};
extern struct Obf obf;
void obf_smc_function(struct Sym *f);
int obf_smc_wanted(struct Sym *f);
#endif
