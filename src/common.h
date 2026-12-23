/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* Workspace shared by the compiler passes */

#ifdef SH4CC_BIG
/* Large tables for host tests */
#define SOURCE_MAX    262144
#define CODE_MAX      600000
#define DATA_MAX      65536
#define STRING_MAX    65536
#define POOL_MAX      200000
#define NODE_MAX      41000
#define TYPE_MAX      8000
#define SYMBOL_MAX    8000
#define MACRO_MAX     2000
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
/* 960K device build */
#define SOURCE_MAX    57344 /* one 8 KB window per open file */
#define CODE_MAX      81920 /* .text of one object */
#define DATA_MAX      16384 /* window on .data */
#define STRING_MAX    8192  /* window on string literals */
#define POOL_MAX      47104
#define NODE_MAX      4100 /* per function */
#define TYPE_MAX      1100
#define SYMBOL_MAX    1460
#define MACRO_MAX     1300
#define MAXIR         2000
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
#define EXPAND_MAX   12288 /* text of macro invocations being expanded */
#define RELOC_BUFFER 128
#define INPUT_MAX    32
#define FILE_DEPTH   12
#define TOKEN_MAX    2048
#define HASH_MAX     128

enum { TVOID, TCHAR, TSHORT, TINT, TPTR, TARR, TSTRUCT, TFUNC, TFLOAT };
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
	char uns, vol;
	struct Type *base;
	struct Sym *members;
};
#define PARAM_MAX 16 /* of a macro */
struct Sym {
	char kind, address_taken;
	/* Global binding */
	char section, is_static, defined;
	char byref; /* Pointer to caller's struct copy */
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
	char *resume, *file_name;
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
struct Type *type_void, *type_char, *type_int, *type_uint, *type_float;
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
