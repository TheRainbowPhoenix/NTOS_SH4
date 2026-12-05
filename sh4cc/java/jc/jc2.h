/* sh4jc internals: code generation structures */
#ifndef JC2_H
#define JC2_H
#include "jc.h"

typedef struct Local Local;
typedef struct CFrame CFrame;
typedef struct Capture Capture;
typedef struct OutClass OutClass;
typedef struct Jctx Jctx;
typedef struct Label Label;

typedef struct Buf { unsigned char *b; int len, cap; } Buf;
void buf_u1(Buf *b, int v); void buf_u2(Buf *b, int v); void buf_u4(Buf *b, int v);
void buf_bytes(Buf *b, const void *p, int n);
void buf_set2(Buf *b, int at, int v); void buf_set4(Buf *b, int at, int v);

struct Local { char *name; Type *type; int slot; Local *next; CFrame *frame; int hasconst, cv0, cv1; char *cstr; };
struct Capture { Local *lv; char *fname; Capture *next; };

/* ---- constant pool / class file (jcout.c) */
typedef struct CPEnt CPEnt;
struct CPEnt { char *key; int idx; CPEnt *next; };
struct OutClass {
    Buf cp; int cpcount; CPEnt *hash[512];
    Buf fields; int nfields; Buf methods; int nmethods;
    Buf attrs; int nattrs;
    Buf inner; int ninner;
    Cls *cls; char *srcfile; int access;
    int version;
    int *fpos; Fld **fsym; int nfp, capfp;
    int *mpos; Mth **msym; int nmp, capmp;
    OutClass *next;
};
OutClass *oc_new(Cls *c);
int oc_utf8(OutClass *o, const char *s);
int oc_class(OutClass *o, const char *internal);          /* internal name or array descriptor */
int oc_string(OutClass *o, const char *s);
int oc_int(OutClass *o, int v);
int oc_float(OutClass *o, int bits);
int oc_long(OutClass *o, int hi, int lo);
int oc_double(OutClass *o, int hi, int lo);
int oc_field(OutClass *o, const char *owner, const char *name, const char *desc);
int oc_method(OutClass *o, const char *owner, const char *name, const char *desc, int iface);
void oc_write(OutClass *o, Buf *out, Cls *c);
char *mutf8(const char *s, int *len);

/* ---- code buffer (jccode.c) */
struct Label { int pos; int *fix; int nfix, capfix; int depth; };
typedef struct Code { Buf b; int depth, maxdepth, reach; Buf exc; int nexc; Buf ln; int nln; int lastline; } Code;
struct Jctx { Jctx *up; int kind; char *label; Label *brk, *cont; Node *fin; int slot; int *gaps; int ngaps, capgaps; int *open; int nopen; Local *locals; };
enum { J_LOOP = 1, J_SWITCH, J_LABEL, J_FIN, J_SYNC };
struct CFrame {
    Cls *cls; Mth *mth; int isstatic; int isctor;
    Type *ret;
    Local *locals; int nextslot, maxslot;
    Code code; OutClass *oc; Jctx *jc;
    int line; int noThis;
};
extern CFrame *F;
#define PC (F->code.b.len)
void emit(int op);                              /* simple op, stack delta from the table */
void emit_b(int op, int arg);                   /* op + 1 byte */
void emit_s(int op, int arg);                   /* op + 2 bytes */
void emit_cp(int op, int idx);                  /* ldc/ldc_w/ldc2_w/new/checkcast/anewarray/instanceof: picks form */
void emit_local(int op, int slot);              /* iload.. astore with short forms */
void emit_iinc(int slot, int v);
void emit_field(int op, Cls *owner, const char *name, Type *t);
void emit_invoke(int op, const char *owner, const char *name, const char *desc);
void emit_jump(int op, Label *l);
void place(Label *l);
Label *new_label(void);
void emit_iconst(int v);
void emit_lconst(int hi, int lo);
void emit_fconst(int bits);
void emit_dconst(int hi, int lo);
void emit_sconst(const char *s);
void set_line(int line);
void add_catch(int start, int end, int handler, int type);
void frame_begin(Cls *c, Mth *m, int isstatic);
Local *new_local(const char *name, Type *t);
int alloc_slots(int n);
void code_stack(int d);
int desc_argslots(const char *desc);
int desc_retslots(const char *desc);
void emit_tableswitch(int lo, int hi, Label **targets, Label *dflt);
void emit_lookupswitch(int n, int *keys, Label **targets, Label *dflt);

/* ---- attribution (jcattr.c, jcres.c, jcconst.c) */
Type *attr(Node *n, Type *expect);                /* expression: sets n->ty, returns it; errors give Object-ish recovery types */
Type *attr_cond(Node *n);                         /* boolean context */
int assign_conv_ok(Type *to, Type *from, Node *e);  /* assignment context incl. constant narrowing and boxing */
void fold_binary(Node *n);
void fold_unary(Node *n);
void fold_cast(Node *n, Type *to);
void const_from_lit(Node *n);
Mth *resolve_method(Cls *c, Type *recv, const char *name, Node *args, int line, int quiet, Type **rettype, int staticonly);
Mth *resolve_ctor(Cls *c, Type *ctype, Node *args, int line, Type **dummy);
Local *lookup_local(const char *name, int *level, Cls **at);
void capture_local(Cls *c, Local *lv);
Fld *field_const(Fld *f);
extern Mth *jc_last_inferred;
extern int jc_last_phase;
int is_castable(Type *to, Type *from);
int method_applicable(Mth *m, Type *recv, Node *args, int phase, Type ***ptypes, int *nargs_out);
Type *infer_return(Mth *m, Type *recv, Node *args, Type **formals, int nformals, Type *expect);

/* ---- generation (jcexpr.c, jcstmt.c, jcclass.c) */
void gen_expr(Node *n);                           /* value left on the stack (void calls leave nothing) */
void gen_expr_to(Node *n, Type *to);              /* expr then assignment conversion (box/unbox/widen) */
void gen_discard(Node *n);                        /* expression statement */
void gen_cond(Node *n, Label *target, int jump_if);   /* branch when n == jump_if */
void gen_conv(Type *from, Type *to);              /* primitive widening/narrowing and boxing/unboxing; cast checks for refs */
void gen_stmt(Node *n);
void gen_block_stmts(Node *list);
void gen_load_local(Local *lv);
void gen_store_local(Local *lv);
void gen_this_of(Cls *target);                    /* push the (outer) instance of class target */
void gen_pop_type(Type *t);
void gen_checkcast_if_needed(Type *declared, Type *actual);
void gen_new_object(Node *n);
void gen_load_captures(Cls *c);
int needs_outer(Cls *c);
void compile_class(Cls *c);
void compile_all(Cls **classes, int n);
void gen_local_class_decl(Node *n);
extern OutClass *jc_outs;
extern int jc_target;                              /* 0: StringBuffer concat */

#endif
/* ---- resolution helpers (jcres.c) */
#ifndef JC2_EXTRA
#define JC2_EXTRA
typedef struct VarRef { int kind; Local *lv; Fld *f; int level; Cls *at; } VarRef;   /* kind: 1 local, 2 field, 4 captured local */
int lookup_var(const char *name, VarRef *r);
Capture *get_capture(Cls *c, Local *lv, int create);
int is_varargs(Mth *m);
Type *ty_erase(Type *t);
int outer_ok(int level);                 /* instance of the class `level` hops out is reachable from the current frame */
Cls *cls_at_level(int level);
Type *method_ret(Mth *m, Type *recv, Node *args, Type *expect);
Type *method_param(Mth *m, Type *recv, int i);
int ctor_candidates(Cls *c, Mth **out, int max);
CFrame *enter_frame(Cls *c, int isstatic);
Type *this_type(Cls *c);
void const_convert(Node *n, Type *to);
char *ctor_full_desc(Cls *c, Mth *m);
void jc_warn_unsupported(int line, const char *what);
Cls *anon_class_for(Node *n, Type *base);
int is_inner_ctx(Cls *c);
#endif

/* ---- generation helpers shared between jcexpr.c / jcexpr2.c / jcstmt.c */
#ifndef JC2_GEN
#define JC2_GEN
void emit_checkcast(Type *t);
void emit_newarray(Type *elem);
void emit_xaload(Type *elem);
void emit_xastore(Type *elem);
void gen_const(Node *n);
void gen_box(char k);
void gen_unbox(Type *boxty);
void gen_this_hops(int level);
void gen_load_captured(Local *lv);
void gen_args(Mth *m, Type *recv, Node *args, int pack);
void gen_call(Node *n);
void gen_misc(Node *n);
void gen_assign(Node *n, int used);
void gen_incdec(Node *n, int used);
void gen_concat(Node *n);
void gen_array_lit(Node *lit, Type *t);
void gen_cast_conv(Type *from, Type *to);
void gen_bool_value(Node *n);
void gen_unwind(Jctx *to);
void gen_unwind_end(Jctx *to);
void emit_return_for(Type *t);
void emit_store_type(Type *t, int slot);
void emit_load_type(Type *t, int slot);
void check_assign(Node *e, Type *to, int line);
const char *prim_name(char k);
const char *box_class(char k);
Local *declare_local(const char *name, Type *t);
void pop_value(Type *t);
#endif
