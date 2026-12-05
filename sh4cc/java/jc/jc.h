/* sh4jc: a Java compiler in portable C (the SH4CC C subset: no long long, no unions, no struct by value, no bit-fields).
 * Source: Java 1.3 plus the common 5-8 extras (generics by erasure with Signature-based inference, enums, enhanced for,
 * autoboxing, varargs, default methods, anonymous/inner classes, try-with-resources).  Output: version 49 class files
 * (no StackMapTable), run by SH4JVM, the JDK, or any JVM. */
#ifndef SH4JC_H
#define SH4JC_H
#include "../vm/jvm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------- memory, diagnostics */
void *jc_alloc(int n);                    /* arena, zeroed */
char *jc_strdup(const char *s);
char *jc_strndup(const char *s, int n);
char *jc_fmt(const char *fmt, ...);       /* arena printf */
void jc_error(int line, const char *fmt, ...);        /* records an error and keeps going when possible */
void jc_fatal(int line, const char *fmt, ...);        /* records and longjmp-free abort flag: callers check jc_failed() */
int jc_errors(void);
extern const char *jc_file;               /* current source file name for messages */
extern int jc_bail;                       /* set after a fatal error: stop parsing */

/* ---------------------------------------------------------------- tokens */
enum {
    TK_EOF = 0, TK_IDENT = 256, TK_INT, TK_LONG, TK_FLOAT, TK_DOUBLE, TK_CHAR, TK_STRING,
    TK_EQ, TK_NE, TK_LE, TK_GE, TK_ANDAND, TK_OROR, TK_INC, TK_DEC, TK_SHL,
    TK_ADDEQ, TK_SUBEQ, TK_MULEQ, TK_DIVEQ, TK_MODEQ, TK_ANDEQ, TK_OREQ, TK_XOREQ, TK_SHLEQ,
    TK_ARROW, TK_COLCOL, TK_ELLIPSIS,
    /* keywords */
    KW_ABSTRACT, KW_ASSERT, KW_BOOLEAN, KW_BREAK, KW_BYTE, KW_CASE, KW_CATCH, KW_CHAR, KW_CLASS, KW_CONST, KW_CONTINUE,
    KW_DEFAULT, KW_DO, KW_DOUBLE, KW_ELSE, KW_ENUM, KW_EXTENDS, KW_FINAL, KW_FINALLY, KW_FLOAT, KW_FOR, KW_GOTO, KW_IF,
    KW_IMPLEMENTS, KW_IMPORT, KW_INSTANCEOF, KW_INT, KW_INTERFACE, KW_LONG, KW_NATIVE, KW_NEW, KW_PACKAGE, KW_PRIVATE,
    KW_PROTECTED, KW_PUBLIC, KW_RETURN, KW_SHORT, KW_STATIC, KW_STRICTFP, KW_SUPER, KW_SWITCH, KW_SYNCHRONIZED, KW_THIS,
    KW_THROW, KW_THROWS, KW_TRANSIENT, KW_TRY, KW_VOID, KW_VOLATILE, KW_WHILE, KW_TRUE, KW_FALSE, KW_NULL
};
#define OP_SHR 0x1001
#define OP_USHR 0x1002
#define OP_SHREQ 0x1003
#define OP_USHREQ 0x1004
typedef struct Tok {
    short kind;
    short flag;               /* TK_INT etc.: 1 if the literal was hex/octal/binary (may use the sign bit) */
    int line;
    int pos;                  /* source offset, to see whether two '>' touch */
    char *text;               /* identifier / string contents (UTF-8) / number text */
    int v0, v1;               /* integer value (v0 = high word for long) */
} Tok;
Tok *jc_lex(const char *src, int len, int *ntok);   /* NULL on error (already reported) */

/* ---------------------------------------------------------------- AST */
enum {
    N_NONE = 0,
    /* types */ N_TYPE,                 /* name = dotted name or primitive; a = type args (list of N_TYPE); ival = array dims; ival2 = wildcard */
    /* expressions */
    N_LIT, N_NAME, N_FIELD, N_CALL, N_NEW, N_NEWARRAY, N_ARRAYLIT, N_INDEX, N_UNARY, N_POSTFIX, N_BINARY, N_ASSIGN, N_COND,
    N_CAST, N_INSTANCEOF, N_THIS, N_SUPER, N_CLASSLIT, N_LAMBDA, N_PAREN,
    /* statements */
    N_BLOCK, N_LOCAL, N_EXPRSTMT, N_IF, N_WHILE, N_DO, N_FOR, N_FOREACH, N_RETURN, N_BREAK, N_CONTINUE, N_THROW, N_TRY,
    N_CATCH, N_SWITCH, N_CASE, N_SYNC, N_LABEL, N_EMPTY, N_LOCALCLASS, N_ASSERT,
    /* declarations */
    N_CLASS, N_FIELDDECL, N_METHOD, N_INIT, N_PARAM, N_ENUMCONST, N_VARDECL, N_COMPUNIT, N_IMPORT, N_TPARAM
};
/* literal kinds (Node.op for N_LIT) */
enum { L_INT = 1, L_LONG, L_FLOAT, L_DOUBLE, L_CHAR, L_STRING, L_BOOL, L_NULL };
/* modifiers */
#define M_PUBLIC 0x0001
#define M_PRIVATE 0x0002
#define M_PROTECTED 0x0004
#define M_STATIC 0x0008
#define M_FINAL 0x0010
#define M_SYNCHRONIZED 0x0020
#define M_VOLATILE 0x0040
#define M_TRANSIENT 0x0080
#define M_NATIVE 0x0100
#define M_INTERFACE 0x0200
#define M_ABSTRACT 0x0400
#define M_STRICT 0x0800
#define M_ENUM 0x4000
#define M_DEFAULT 0x10000          /* interface default method (has a body) */
#define M_VARARGS 0x20000
typedef struct Node Node;
struct Node {
    short kind;
    short op;                 /* operator token, literal kind, ... */
    int line;
    int flags;                /* modifiers */
    Node *a, *b, *c, *d;
    Node *next;
    char *name;
    int ival, ival2;          /* integer literal (ival2 low word / hi in ival for long) */
    struct Type *ty;          /* attributed type (jcattr) */
    void *sym;                /* resolved symbol */
    int aux;                  /* attribution scratch (slot numbers, constant flags ...) */
    int aux2;
    int isconst;              /* compile-time constant: value in cv0/cv1/cstr (type in ty) */
    int cv0, cv1;
    char *cstr;
    int done;                 /* attributed */
};
Node *jc_parse(Tok *toks, int ntok, const char *src);   /* N_COMPUNIT: name = package, a = imports, b = type decls */
Node *jc_node(int kind, int line);
int jc_list_len(Node *n);

/* node layouts (documented here once):
 *  N_TYPE        name, a=type args, ival=dims, ival2=1 for ? wildcard (b = bound), op=1 super bound
 *  N_LIT         op=literal kind, ival/ival2 = value (long: ival=hi), name = string / number text
 *  N_NAME        name
 *  N_FIELD       a=target, name
 *  N_CALL        a=target (NULL: unqualified), name, b=args; op=1 when target is `super`
 *  N_NEW         a=type, b=args, c=class body members (anonymous), d=outer expr (outer.new Inner())
 *  N_NEWARRAY    a=element type, b=dimension exprs, ival=extra dims, c=initializer (N_ARRAYLIT)
 *  N_ARRAYLIT    a=elements
 *  N_INDEX       a, b
 *  N_UNARY       op, a  (+ - ! ~ ++ -- prefix)      N_POSTFIX op (TK_INC/TK_DEC), a
 *  N_BINARY      op, a, b     N_ASSIGN op ('=' or compound token), a, b
 *  N_COND        a ? b : c    N_CAST a=type b=expr   N_INSTANCEOF a=expr b=type   N_PAREN a
 *  N_CLASSLIT    a=type       N_THIS (a=qualifier type or NULL)   N_SUPER
 *  N_LAMBDA      a=params, b=body (expression or block)
 *  N_BLOCK       a=statements   N_LOCAL a=type, b=vardecl list, flags   N_VARDECL name, ival=extra dims, a=init
 *  N_EXPRSTMT a   N_IF a b c   N_WHILE a b   N_DO a b   N_FOR a=init list b=cond c=update list d=body
 *  N_FOREACH a=type name=var b=iterable c=body   N_RETURN a   N_BREAK name   N_CONTINUE name   N_THROW a
 *  N_TRY a=resources b=block c=catches d=finally   N_CATCH a=types(list) name=var b=block
 *  N_SWITCH a=selector b=cases   N_CASE a=labels(list, NULL op=default) b=statements ; op=1 default present
 *  N_SYNC a b   N_LABEL name a   N_LOCALCLASS a=N_CLASS   N_ASSERT a b
 *  N_CLASS       name, flags, a=superclass type, b=interfaces, c=members, d=type params; op: 1 class 2 interface 3 enum 4 annotation
 *  N_FIELDDECL   flags, a=type, b=vardecls          N_METHOD name ("<init>" for ctors), flags, a=return type, b=params, c=body, d=throws; aux=type params
 *  N_INIT        flags (M_STATIC), a=block          N_PARAM a=type name flags;   N_ENUMCONST name, a=args, b=body members
 *  N_COMPUNIT    name=package, a=imports (N_IMPORT name, flags: 1 static, op: 1 on-demand), b=types
 */

/* ---------------------------------------------------------------- types and symbols */
typedef struct Cls Cls;
typedef struct Fld Fld;
typedef struct Mth Mth;
typedef struct Type Type;
struct Type {
    char kind;                /* 'V' void, 'Z','B','C','S','I','J','F','D' primitives, 'L' class, '[' array, 'N' null, 'T' type variable */
    Cls *cls;                 /* kind L */
    Type *elem;               /* kind [ */
    Type **args;              /* generic type arguments (kind L), NULL if raw */
    int nargs;
    char *tvar;               /* kind T: the name */
    Type *bound;              /* kind T: erasure bound (or wildcard upper bound) */
    char wild;                /* 0, '?' (unbounded), '+' extends, '-' super */
    char *desc;               /* cached erased descriptor */
    Type *arrof;              /* cached array-of-this type */
};
struct Fld {
    char *name;
    Type *type;
    int flags;
    Cls *owner;
    int hasconst;             /* compile-time constant value known */
    int cv0, cv1;             /* its value (int / float bits; long and double hi,lo) */
    char *cstr;               /* string constant */
    char *sig;                /* field Signature attribute */
    Node *init;               /* source initializer, for constant evaluation on demand */
    int constdone;
    Fld *next;
};
struct Mth {
    char *name;
    char *desc;               /* erased descriptor */
    Type **ptypes;            /* parameter types (with generics) */
    int nparams;
    Type *ret;
    int flags;
    Cls *owner;
    Node *decl;               /* source declaration, NULL for loaded classes */
    char **tparams;           /* method type parameter names */
    int ntparams;
    Type **tbounds;
    Mth *next;
    char *sig;                /* method Signature attribute */
    int isctor;
    Mth *superctor;           /* anonymous class constructors: the superclass constructor they forward to */
    Type **throws;
    int nthrows;
};
struct Cls {
    char *name;               /* internal name a/b/C$D */
    char *simple;             /* simple name */
    int flags;                /* M_* plus ACC bits */
    Cls *super;
    Type *supertype;          /* with type arguments */
    Cls **ifaces;
    Type **iftypes;
    int niface;
    Fld *fields;
    Mth *methods;
    Cls *outer;               /* lexically enclosing class */
    Cls *members;             /* chain of member classes (nested) */
    Cls *nextmember;
    char **tparams;           /* type parameter names */
    Type **tbounds;
    int ntparams;
    Node *decl;               /* source declaration or NULL */
    int loaded;               /* members filled in */
    int fromsrc;
    JClass *jc;               /* the VM's view, for loaded classes */
    int isinner;              /* has an outer instance (non-static member/local/anonymous class) */
    int islocal;
    int anon;
    int enumbody;             /* anonymous subclass made for an enum constant with a class body */
    int nanon;                /* counter for anonymous/local names */
    int declared;             /* source members entered */
    Node *unit;               /* compilation unit (imports) */
    char *pkg;
    struct Capture *captures; /* local variables captured by a local/anonymous class */
    int ncaptures;
    struct Local *defscope;   /* locals visible where a local class was declared */
    struct CFrame *deffr;      /* method frame of the declaration (NULL for member classes) */
    struct OutClass *out;     /* class file being built */
    int outthis_static;       /* declared in a static context: no this$0 */
    int hasouterthis;
    int enumcount;
    Cls *hashnext;
    Type *rawtype;
    char *sig;                /* class Signature attribute (generics), if any */
    int enumdone;
};

/* ---------------------------------------------------------------- class model (jccls.c) */
void cls_init(JVM *vm);
Cls *cls_find(const char *internal);              /* by internal name; NULL if missing; loads from the VM/classpath */
Cls *cls_new_source(const char *internal, Node *decl, Cls *outer);
void cls_load(Cls *c);                            /* ensure members of a loaded class are filled */
Type *ty_prim(char kind);
Type *ty_class(Cls *c);
Type *ty_array(Type *elem);
Type *ty_null(void);
Type *ty_from_desc(const char *d, const char **end);
char *ty_desc(Type *t);                           /* erased descriptor, interned */
char *ty_str(Type *t);                            /* readable, for messages */
int ty_isprim(Type *t);
int ty_isnumeric(Type *t);
int ty_isintegral(Type *t);
int ty_isref(Type *t);
int ty_same(Type *a, Type *b);
int ty_slots(Type *t);                            /* 0 void, 1, 2 */
int cls_subclass(Cls *c, Cls *base);              /* c is base or extends/implements it */
int ty_assignable(Type *to, Type *from);          /* widening reference/primitive conversion allowed */
Type *ty_erase_tvar(Type *t);
Cls *cls_object(void); Cls *cls_string(void);
Type *ty_object(void); Type *ty_string(void);
Fld *cls_field(Cls *c, const char *name);                         /* c, superclasses, interfaces */
Cls *cls_member(Cls *c, const char *simple);                      /* member class, searching supertypes */
void cls_declare(Cls *c);                                         /* source classes: enter fields and methods */
Type *resolve_type(Node *tn, Cls *ctx, Mth *mctx);                /* N_TYPE -> Type; error reported, returns Object on failure */
Cls *resolve_cname(const char *name, Cls *ctx, int line, int quiet);
extern Cls *(*jc_local_class)(const char *name);                  /* hook: local classes visible at the current point */
extern char **jc_cur_tvars; extern Type **jc_cur_tbounds; extern int jc_cur_ntvars;    /* method type variables in scope */
Type *ty_boxed(Type *prim);                                       /* int -> Integer */
Type *ty_unboxed(Type *t);                                        /* Integer -> int, else NULL */
int ty_isstring(Type *t);
Type *ty_subst(Type *t, Cls *decl, Type *recv);                   /* replace type variables of decl by recv's arguments */
Type *ty_supertype_as(Type *t, Cls *target);                      /* view t as a (parameterized) instance of target */
void cls_all_methods(Cls *c, const char *name, Mth **out, int *n, int max);   /* collect by name over the hierarchy */
Mth *cls_find_declared(Cls *c, const char *name, const char *desc);
Cls *cls_lookup_loaded(const char *internal);
extern JVM *jc_vm;
int cls_is_enum(Cls *c);
Type *ty_lub(Type *a, Type *b);

#endif

/* ---------------------------------------------------------------- errors with recovery */
#include <setjmp.h>
extern jmp_buf jc_jmp;
extern int jc_jmp_armed;
extern FILE *jc_errfp;                    /* diagnostics file (-E) or 0 for stderr */
#define jc_err (jc_errfp ? jc_errfp : stderr)
extern jmp_buf *jc_stmt_jmp;       /* when set, jc_error longjmps here (statement-level recovery) */
