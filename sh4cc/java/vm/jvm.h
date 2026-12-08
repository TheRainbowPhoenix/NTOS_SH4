/* SH4JVM: a small Java virtual machine in portable C (class files up to Java 8 without invokedynamic).
 * It is written in the SH4CC C subset (no long long, no unions, no struct by value, no bit-fields), so the same source
 * builds with gcc on the PC and with sh4cc on Neptune.  Object references are handles (indexes into a table), never raw
 * pointers, so a slot is always a 32-bit int and the heap can be collected without moving anything. */
#ifndef SH4JVM_H
#define SH4JVM_H
#if (!defined(__GNUC__) || defined(J_SOFT64)) && !defined(J_NOMATH)
#define J_NOMATH 1      /* no 64-bit double / libm: the soft routines in jsoft.c are used */
#endif


#define JVM_VERSION "0.3.2"

/* limits (all overridable on the command line where it matters) */
#define J_MAXFRAMES 1200
#define J_DEFSTACK  32768           /* slots of operand stack + locals for the whole thread */
#define J_MAXCLASSES 512

/* access flags */
#define ACC_PUBLIC 0x0001
#define ACC_PRIVATE 0x0002
#define ACC_PROTECTED 0x0004
#define ACC_STATIC 0x0008
#define ACC_FINAL 0x0010
#define ACC_SYNCHRONIZED 0x0020
#define ACC_NATIVE 0x0100
#define ACC_INTERFACE 0x0200
#define ACC_ABSTRACT 0x0400

/* constant pool tags */
#define CP_UTF8 1
#define CP_INT 3
#define CP_FLOAT 4
#define CP_LONG 5
#define CP_DOUBLE 6
#define CP_CLASS 7
#define CP_STRING 8
#define CP_FIELD 9
#define CP_METHOD 10
#define CP_IMETHOD 11
#define CP_NAMETYPE 12

typedef struct JVM JVM;
typedef struct JClass JClass;
typedef struct JMethod JMethod;
typedef struct JField JField;
typedef struct Obj Obj;
typedef void (*NativeFn)(JVM *vm, int *a);   /* a[0..] are the arguments (receiver first); the result goes to a[0] (a[1]) */

struct JField {
    char *name;
    char *desc;
    int flags;
    int slot;                 /* instance: slot index in the object; static: index in cls->statics */
    int wide;                 /* long or double: two slots */
    int isref;
    int cvalue;               /* ConstantValue constant-pool index, 0 if none */
    char *sig;                /* Signature attribute (only kept when vm->keepsig) */
    JClass *owner;
};

struct JMethod {
    char *name;
    char *desc;
    int flags;
    JClass *owner;
    unsigned char *code;
    int code_len;
    int nobtu;                /* J_BTU: the method has opcodes the unit must not run */
    int max_stack, max_locals;
    int nargs;                /* argument slots including the receiver */
    int nret;                 /* result slots: 0, 1 or 2 */
    int *exc;                 /* start, end, handler, catch-class cp index; 4 ints per entry */
    int nexc;
    int vindex;               /* slot in the vtable, -1 if not virtual */
    NativeFn native;
    char *sig;                /* Signature attribute (only kept when vm->keepsig) */
    unsigned char *lines;     /* LineNumberTable: pairs (pc, line) as ints */
    int nlines;
};

struct JClass {
    char *name;               /* internal form: java/lang/String, [I, [Ljava/lang/String; */
    JClass *super;
    JClass **ifaces;
    int niface;
    int flags;
    int state;                /* 0 loaded, 1 linked, 2 initializing, 3 ready, 4 failed */
    unsigned char *data;      /* the class file image */
    int datalen;
    int ncp;
    int *cpoff;               /* offset of each constant-pool entry in data; 0 for the unusable second slot of long/double */
    void **cpres;             /* resolved: JClass*, JMethod*, JField*, or a string handle (cast) */
    void **cpres2;            /* inline cache for interface calls */
    JField *fields;
    int nfields;
    JMethod *methods;
    int nmethods;
    JMethod **vtable;
    int nvtable;
    int nslots;               /* instance size in slots, including superclasses */
    char *slotref;            /* per instance slot: 1 if it holds a reference */
    int *statics;
    char *staticref;
    int nstatics;
    JClass *elem;             /* array classes: the element class (NULL for primitive element) */
    int etype;                /* array classes: element descriptor char (B C D F I J S Z L [) */
    int mirror;               /* java/lang/Class object handle, 0 until asked for */
    char *srcfile;
    char *sig;                /* Signature attribute (only kept when vm->keepsig) */
    int builtin;
};

#ifdef J_BTU
/* BTU object model: a reference is the address of the object itself (never a handle index), the array length is at +4 and the payload
 * starts at +8, as the SH7305 bytecode unit expects for iaload/iastore/arraylength.  mark, size and the heap index sit in front. */
struct Obj {
    JClass *cls;
    int len;                  /* array length, -1 for plain objects */
    int d[1];                 /* instance slots, or array elements (the object is really larger) */
};
#define OHDR 12
#define OMARK(o) (((int *)(o))[-3])
#define OSIZE(o) (((int *)(o))[-2])
#define OIDX(o) (((int *)(o))[-1])
#else
struct Obj {
    JClass *cls;
    int len;                  /* array length, -1 for plain objects */
    int mark;
    int size;                 /* bytes of data */
    int *d;                   /* instance slots, or array elements */
};
#define OMARK(o) ((o)->mark)
#define OSIZE(o) ((o)->size)
#endif

typedef struct Frame {
    JMethod *m;
    int pc;
    int *locals;
    int *base;                /* where this frame's operand stack starts */
} Frame;

struct JVM {
    JClass *classes[J_MAXCLASSES];
    int nclasses;
    Obj **heap;
    int hcap;
    int hused;
    int hhint;
    long bytes;               /* allocated since the last collection */
    long limit;
    long total;
    int *stack;
    int nstack;
    int *sp;                  /* saved top (valid while a native runs or an exception is built) */
    Frame *frames;
    int maxframes;
    int nframes;
    int exc;                  /* pending exception handle */
    int strings[1024];        /* interned strings: handles; the table is open-addressed on the hash */
    int nstrings;
    int *pins;
    int npins;
    int cappins;
    char *classpath;          /* directories separated by ; or : */
    int exitcode;
    int exiting;
    int trace;
    int depth;                /* nested exec() calls */
    JClass *c_object, *c_string, *c_class, *c_throwable;
    int gc_pending;
    int keepsig;              /* the compiler wants generic Signature attributes */
    int ncollect;
    char *outbuf;
    int outlen;
    int btu;                  /* J_BTU: 1 while the bytecode unit runs the instructions it knows */
    unsigned long nsw;        /* J_BTU: instructions the interpreter itself executed */
    unsigned lo, hi;          /* J_BTU: address range of the objects (conservative stack scan) */
};

/* ---- 64-bit and double helpers on slot pairs (jmath.c): a points at two slots, high word first ---- */
void l_add(int *a, int *b); void l_sub(int *a, int *b); void l_mul(int *a, int *b);
int l_div(int *a, int *b);  int l_rem(int *a, int *b);                 /* nonzero: division by zero */
void l_neg(int *a); void l_and(int *a, int *b); void l_or(int *a, int *b); void l_xor(int *a, int *b);
void l_shl(int *a, int n); void l_shr(int *a, int n); void l_ushr(int *a, int n);
int l_cmp(int *a, int *b);
void l_fromint(int *a, int v);
int f2int(float f); float int2f(int i); int f_bits(float f);
void d_add(int *a, int *b); void d_sub(int *a, int *b); void d_mul(int *a, int *b); void d_div(int *a, int *b); void d_rem(int *a, int *b);
void d_neg(int *a); int d_cmp(int *a, int *b, int nanres);
void d_fromint(int *a, int v); void d_fromlong(int *a, int *l); void d_fromfloat(int *a, int fbits);
int d_toint(int *a); void d_tolong(int *a, int *out); int d_tofloat(int *a);
void f_fromlong(int *l, int *out);
int f_tolongbits(int fb, int *out);
int f_arith(int op, int a, int b);                                       /* op: + - * / % */
int f_cmp(int a, int b, int nanres);
int f_toint(int a); int f_fromint(int v); void f_tolong(int a, int *out); int f_fromdouble_unused(void);
int fmt_double(int *a, char *out); int fmt_float(int bits, char *out);   /* Java Double.toString / Float.toString */
int parse_double(const char *s, int *out);
int dbl_digits(int *a, int isfloat, char *digs, int *dexp);
int fmt_fixed(int *dv, int isfloat, int prec, char *out);
int fmt_sci(int *dv, int isfloat, int prec, int upper, char *out);                              /* 1 on success */

/* ---- vm ---- */
JVM *vm_new(long heapbytes);
void vm_free(JVM *vm);
JClass *vm_find_class(JVM *vm, const char *name);        /* load (and link) by internal name; NULL: pending NoClassDefFoundError */
JClass *vm_array_class(JVM *vm, const char *name);
JClass *vm_define_builtin(JVM *vm, const char *name);
int vm_init_class(JVM *vm, JClass *c);                   /* run <clinit>; 0 if an exception is pending */
JMethod *vm_find_method(JClass *c, const char *name, const char *desc);  /* this class and its supers and interfaces */
JMethod *vm_find_declared(JClass *c, const char *name, const char *desc);
int vm_is_subclass(JClass *c, JClass *target);
int vm_call(JVM *vm, JMethod *m, int *args, int nargs);  /* run to completion; result in args[0..]; 0 if an exception is pending */
int vm_run_main(JVM *vm, const char *cls, int argc, char **argv);
int vm_ensure_init(JVM *vm, JClass *c);
void vm_fill_trace(JVM *vm, int exc, int skip_inits);
char *jstrdup(const char *s);
void vm_desc_counts(const char *d, int *nargs, int *nret);
void vm_link(JVM *vm, JClass *c);
void vm_build_vtable(JClass *c);
JClass *vm_new_class(JVM *vm, const char *name);
char *cp_utf8(JClass *c, int i, char *buf, int max);
char *cp_class_name(JClass *c, int i, char *buf, int max);
int cp_tag(JClass *c, int i);
int cp_u2(JClass *c, int i, int k);
int cp_i4(JClass *c, int i);
JClass *vm_loaded(JVM *vm, const char *name);
int vm_builtin_init(JVM *vm, JClass *c);
int vm_class_mirror(JVM *vm, JClass *c);
int vm_resolve_string_const(JVM *vm, JClass *c, int idx);
#define TH_MSG 0
#define TH_CAUSE 1
#define TH_TRACE 2
#define TH_SLOTS 3

int vm_new_object(JVM *vm, JClass *c);                   /* handle; 0 on out of memory (exception set) */
int vm_new_array(JVM *vm, JClass *arrayclass, int len);
int vm_new_string(JVM *vm, const char *utf8);
int vm_new_string_chars(JVM *vm, const unsigned short *chars, int n);
int vm_intern(JVM *vm, int str);
int vm_string_len(JVM *vm, int h);
unsigned short *vm_string_chars(JVM *vm, int h);
int vm_string_utf8(JVM *vm, int h, char *out, int max);
void vm_throw(JVM *vm, const char *cls, const char *msg);
int vm_pin(JVM *vm, int h);
void vm_unpin(JVM *vm, int n);
void vm_jni_trampoline(JVM *vm, int *a);               /* the native of every native method no table knows: Java_<class>_<method> in a loaded library */
void vm_gc(JVM *vm, int *sp);
void vm_register_natives(JVM *vm);
NativeFn vm_lookup_native(const char *cls, const char *name, const char *desc);   /* natives of library classes loaded from files (java.lang.Jvm ...) */
Obj *H(JVM *vm, int h);
void vm_print_trace(JVM *vm, int exc);
void vm_out(JVM *vm, int fd, const char *s, int n);
void vm_flush(JVM *vm);
int vm_obj_live(JVM *vm, int v);                        /* is v (any int) the handle of a live object */
#ifdef J_BTU
int btu_method_ok(const unsigned char *c, int len);               /* 0: has float/double/jsr/ret opcodes */
void btu_sync(const void *p, int len);                           /* write back + invalidate for the unit */
int btu_init(void);                                      /* 1 if the SH7305 BTU is there and runs a test program */
int btu_run(const unsigned char *pc, int *loc, int *sp, const unsigned char **npc, int **nsp, int *info);  /* 0 trap, 1 event, 2 not running */
void btu_shutdown(void);
void btu_set_trace(int n);                               /* n > 0: print the first n entries; -1: dump the last entries when an exception is thrown */
void btu_dump(void);
void btu_set_check(int n);
void btu_set_touch(int n);
void btu_set_cd(int n);
int btu_arena(long bytes);
void *btu_alloc(int n);
void btu_free(void *p);
void *btu_realloc(void *p, int n);
#include <stdlib.h>
#define malloc(n) btu_alloc(n)                    /* everything the VM allocates goes into the arena the unit can reach without the TLB */
#define free(p) btu_free(p)
#define realloc(p, n) btu_realloc(p, n)
extern int btu_missed;
void btu_touch_frame(JVM *vm, int *loc, int *sp);
void btu_touch_range(const void *p, int bytes, int wr);
void btu_set_noskip(int n);
extern int btu_noskip, btu_check, btu_touch;
extern unsigned char btu_skip[256];                      /* opcodes the unit handed straight back */
unsigned long btu_stat(int i);                           /* 0 entries, 1 events, 256+op software opcode counts */
#endif

#endif
