/* jexec.c: the bytecode interpreter */
#include "jvm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RD2(p) (((p)[0] << 8) | (p)[1])
#define RDS2(p) ((short)(((p)[0] << 8) | (p)[1]))
#define RD4(p) (((p)[0] << 24) | ((p)[1] << 16) | ((p)[2] << 8) | (p)[3])

int vm_resolve_string_const(JVM *vm, JClass *c, int idx)
{
    char buf[1024];
    int s;
    if (c->cpres[idx]) return (int)(long)c->cpres[idx];
    {
        int off = c->cpoff[idx];
        int ui = (c->data[off + 1] << 8) | c->data[off + 2];
        int n, uo = c->cpoff[ui];
        char *big;
        n = (c->data[uo + 1] << 8) | c->data[uo + 2];
        big = n < 1000 ? buf : (char *)malloc(n + 1);
        memcpy(big, c->data + uo + 3, n);
        big[n] = 0;
        s = vm_new_string(vm, big);
        if (big != buf) free(big);
    }
    if (!s) return 0;
    s = vm_intern(vm, s);
    vm_pin(vm, s);
    c->cpres[idx] = (void *)(long)s;
    return s;
}

static JClass *resolve_class(JVM *vm, JClass *c, int idx)
{
    char nb[256];
    JClass *r;
    if (c->cpres[idx]) return (JClass *)c->cpres[idx];
    cp_class_name(c, idx, nb, sizeof nb);
    r = vm_find_class(vm, nb);
    if (r) c->cpres[idx] = r;
    return r;
}

static JField *find_field(JClass *k, const char *name, const char *desc)
{
    int i;
    JField *f;
    for (; k; k = k->super) {
        for (i = 0; i < k->nfields; i++)
            if (!strcmp(k->fields[i].name, name) && !strcmp(k->fields[i].desc, desc)) return &k->fields[i];
        for (i = 0; i < k->niface; i++) {
            f = find_field(k->ifaces[i], name, desc);
            if (f) return f;
        }
    }
    return 0;
}

static JField *resolve_field(JVM *vm, JClass *c, int idx)
{
    char cn[256], fn[128], fd[128];
    JClass *oc;
    JField *f;
    int nt;
    if (c->cpres[idx]) return (JField *)c->cpres[idx];
    cp_class_name(c, cp_u2(c, idx, 0), cn, sizeof cn);
    nt = cp_u2(c, idx, 1);
    cp_utf8(c, cp_u2(c, nt, 0), fn, sizeof fn);
    cp_utf8(c, cp_u2(c, nt, 1), fd, sizeof fd);
    oc = vm_find_class(vm, cn);
    if (!oc) return 0;
    f = find_field(oc, fn, fd);
    if (!f) {
        char msg[300];
        sprintf(msg, "%s.%s", cn, fn);
        vm_throw(vm, "java/lang/NoSuchFieldError", msg);
        return 0;
    }
    c->cpres[idx] = f;
    return f;
}

static JMethod *resolve_method(JVM *vm, JClass *c, int idx)
{
    char cn[256], mn[128], md[256];
    JClass *oc;
    JMethod *m;
    int nt;
    if (c->cpres[idx]) return (JMethod *)c->cpres[idx];
    cp_class_name(c, cp_u2(c, idx, 0), cn, sizeof cn);
    nt = cp_u2(c, idx, 1);
    cp_utf8(c, cp_u2(c, nt, 0), mn, sizeof mn);
    cp_utf8(c, cp_u2(c, nt, 1), md, sizeof md);
    oc = vm_find_class(vm, cn);
    if (!oc) return 0;
    m = vm_find_method(oc, mn, md);
    if (!m && oc->super == 0 && oc->name[0] == '[') m = vm_find_method(vm->c_object, mn, md);
    if (!m) {
        char msg[500];
        sprintf(msg, "%s.%s%s", cn, mn, md);
        vm_throw(vm, "java/lang/NoSuchMethodError", msg);
        return 0;
    }
    c->cpres[idx] = m;
    return m;
}

int vm_ensure_init(JVM *vm, JClass *c)
{
    JMethod *m;
    int i;
    if (c->state >= 3) return c->state == 3;
    if (c->state == 2) return 1;                     /* being initialized (by this thread) */
    if (c->state == 0) c->state = 1;
    c->state = 2;
    if (c->super && !vm_ensure_init(vm, c->super)) { c->state = 4; return 0; }
    if (!(c->flags & ACC_INTERFACE)) {
        for (i = 0; i < c->niface; i++) if (!vm_ensure_init(vm, c->ifaces[i])) { c->state = 4; return 0; }
    }
    if (c->builtin && !vm_builtin_init(vm, c)) { c->state = 4; return 0; }
    m = vm_find_declared(c, "<clinit>", "()V");
    if (m && m->code) {
        int a[2];
        if (!vm_call(vm, m, a, 0)) { c->state = 4; return 0; }
    }
    c->state = 3;
    return 1;
}

/* ---- stack trace: one text line per frame, kept in the Throwable's trace slot ---- */
void vm_fill_trace(JVM *vm, int exc, int skip_inits)
{
    char *buf;
    int i, n = 0, lines = 0, cap = 4096;
    Obj *o = H(vm, exc);
    int s;
    if (!o || o->cls->nslots < TH_SLOTS) return;
    buf = (char *)malloc(cap);
    if (!buf) return;
    buf[0] = 0;
    for (i = vm->nframes - 1; i >= 0 && lines < 25; i--) {
        JMethod *m = vm->frames[i].m;
        char line[400];
        int ln = -1, k;
        if (skip_inits && m->name[0] == '<' && m->name[1] == 'i' && m->owner && vm_is_subclass(m->owner, vm->c_throwable)) continue;
        skip_inits = 0;
        for (k = 0; k < m->nlines; k++) {
            int pc = ((int *)m->lines)[2 * k];
            if (pc <= vm->frames[i].pc) ln = ((int *)m->lines)[2 * k + 1];
        }
        {
            char cn[200];
            int q;
            strncpy(cn, m->owner->name, 199); cn[199] = 0;
            for (q = 0; cn[q]; q++) if (cn[q] == '/') cn[q] = '.';
            if (m->flags & ACC_NATIVE) sprintf(line, "\tat %s.%s(Native Method)\n", cn, m->name);
            else if (ln >= 0 && m->owner->srcfile) sprintf(line, "\tat %s.%s(%s:%d)\n", cn, m->name, m->owner->srcfile, ln);
            else if (m->owner->srcfile) sprintf(line, "\tat %s.%s(%s)\n", cn, m->name, m->owner->srcfile);
            else sprintf(line, "\tat %s.%s(Unknown Source)\n", cn, m->name);
        }
        k = (int)strlen(line);
        if (n + k + 1 >= cap) break;
        memcpy(buf + n, line, k + 1);
        n += k;
        lines++;
    }
    s = vm_new_string(vm, buf);
    free(buf);
    o = H(vm, exc);
    if (s && o) o->d[TH_TRACE] = s;
}

void vm_throw(JVM *vm, const char *cn, const char *msg)
{
#ifdef J_BTU
    if (vm->btu) { printf("throw %s\n", cn); btu_dump(); }
#endif
    JClass *c;
    int e, s = 0;
    Obj *o;
    int saved = vm->exc;
    vm->exc = 0;
    c = vm_find_class(vm, cn);
    if (!c) { if (!vm->exc) vm->exc = saved; return; }       /* NoClassDefFoundError is now pending */
    e = vm_new_object(vm, c);
    if (!e) return;
    vm_pin(vm, e);
    if (msg) s = vm_new_string(vm, msg);
    o = H(vm, e);
    if (s) o->d[TH_MSG] = s;
    vm_fill_trace(vm, e, 0);
    vm_unpin(vm, 1);
    vm->exc = e;
}

/* ---- calling ---- */
static JMethod *find_impl(JClass *k, JMethod *m)
{
    JClass *c;
    JMethod *r, *def = 0;
    int i;
    for (c = k; c; c = c->super) {
        r = vm_find_declared(c, m->name, m->desc);
        if (r && !(r->flags & (ACC_STATIC | ACC_ABSTRACT))) return r;
    }
    for (c = k; c && !def; c = c->super) {                     /* Java 8 default methods */
        for (i = 0; i < c->niface && !def; i++) {
            r = vm_find_method(c->ifaces[i], m->name, m->desc);
            if (r && !(r->flags & ACC_ABSTRACT)) def = r;
        }
    }
    return def;
}

static int exec(JVM *vm, JMethod *start, int *args);

int vm_call(JVM *vm, JMethod *m, int *args, int nargs)
{
    int *base = vm->sp;
    int r, i;
    if (base + nargs + 16 > vm->stack + vm->nstack) { vm_throw(vm, "java/lang/StackOverflowError", 0); return 0; }
    for (i = 0; i < nargs; i++) base[i] = args[i];
    vm->sp = base + nargs;
    r = exec(vm, m, base);
    vm->sp = base;
    for (i = 0; i < m->nret && i < 2; i++) args[i] = base[i];
    return r;
}

#define NPE() do { vm_throw(vm, "java/lang/NullPointerException", 0); goto throw_exc; } while (0)

static int check_index(JVM *vm, Obj *o, int idx)
{
    if ((unsigned)idx >= (unsigned)o->len) {
        char msg[80];
        sprintf(msg, "Index %d out of bounds for length %d", idx, o->len);
        vm_throw(vm, "java/lang/ArrayIndexOutOfBoundsException", msg);
        return 0;
    }
    return 1;
}

static int multi_new(JVM *vm, JClass *ac, int *dims, int nd)
{
    int len = dims[0], arr, i;
    arr = vm_new_array(vm, ac, len);
    if (!arr || nd == 1) return arr;
    vm_pin(vm, arr);
    for (i = 0; i < len; i++) {
        char nm[300];
        JClass *sub;
        int e;
        strcpy(nm, ac->name + 1);
        sub = vm_array_class(vm, nm);
        e = multi_new(vm, sub, dims + 1, nd - 1);
        if (!e) { vm_unpin(vm, 1); return 0; }
        H(vm, arr)->d[i] = e;
    }
    vm_unpin(vm, 1);
    return arr;
}

#define PUSH(v) (*sp++ = (v))
#define POP() (*--sp)


typedef struct Ctx { JVM *vm; JClass *cls; unsigned char *code; int *loc; int *sp; int pc; int ipc; } Ctx;
static int op_ldc(Ctx *c, int op)
{
    JVM *vm = c->vm; JClass *cls = c->cls; unsigned char *code = c->code; int *loc = c->loc; int *sp = c->sp;
    int pc = c->pc, ipc = c->ipc, i;
    (void)cls; (void)code; (void)loc; (void)ipc; (void)i;
    switch (op) {
        case 18: case 19: case 20: {
            int idx, t;
            if (op == 18) idx = code[pc++]; else { idx = RD2(code + pc); pc += 2; }
            t = cp_tag(cls, idx);
            if (op == 20) {
                int o = cls->cpoff[idx] + 1;
                PUSH(RD4(cls->data + o));
                PUSH(RD4(cls->data + o + 4));
            } else if (t == CP_INT || t == CP_FLOAT) PUSH(cp_i4(cls, idx));
            else if (t == CP_STRING) {
                int s = vm_resolve_string_const(vm, cls, idx);
                if (!s) goto throw_exc;
                PUSH(s);
            } else if (t == CP_CLASS) {
                JClass *k = resolve_class(vm, cls, idx);
                int mh;
                if (!k) goto throw_exc;
                mh = vm_class_mirror(vm, k);
                if (!mh) goto throw_exc;
                PUSH(mh);
            } else { vm_throw(vm, "java/lang/VirtualMachineError", "unsupported ldc constant"); goto throw_exc; }
            break;
        }
        default: break;
    }
    c->sp = sp; c->pc = pc;
    return 1;
throw_exc:
    c->sp = sp; c->pc = pc;
    return 0;
}

static int op_arr(Ctx *c, int op)
{
    JVM *vm = c->vm; JClass *cls = c->cls; unsigned char *code = c->code; int *loc = c->loc; int *sp = c->sp;
    int pc = c->pc, ipc = c->ipc, i;
    (void)cls; (void)code; (void)loc; (void)ipc; (void)i;
    switch (op) {
        case 46: case 48: case 50: case 51: case 52: case 53: {          /* iaload faload aaload baload caload saload */
            int idx = POP(), ar = POP();
            Obj *o = H(vm, ar);
#ifdef J_BTU
            if (!o && btu_check) { int q; printf("NPE46 idx=%d loc:", idx); for (q = 0; q < 6; q++) printf(" %lx", (unsigned long)c->loc[q]); printf(" | this: "); if (c->loc[0]) for (q = 0; q < 8; q++) printf(" %lx", ((unsigned long *)(unsigned long)c->loc[0])[q]); printf("\n"); btu_dump(); }
#endif
            if (!o) NPE();
            if (!check_index(vm, o, idx)) goto throw_exc;
            if (op == 51) PUSH(((signed char *)o->d)[idx]);
            else if (op == 52) PUSH(((unsigned short *)o->d)[idx]);
            else if (op == 53) PUSH(((short *)o->d)[idx]);
            else PUSH(o->d[idx]);
            break;
        }
        case 47: case 49: {                                              /* laload daload */
            int idx = POP(), ar = POP();
            Obj *o = H(vm, ar);
            if (!o) NPE();
            if (!check_index(vm, o, idx)) goto throw_exc;
            PUSH(o->d[idx * 2]); PUSH(o->d[idx * 2 + 1]);                /* stored high word first */
            break;
        }
        case 79: case 81: case 83: case 84: case 85: case 86: {          /* iastore fastore aastore bastore castore sastore */
            int v = POP(), idx = POP(), ar = POP();
            Obj *o = H(vm, ar);
            if (!o) NPE();
            if (!check_index(vm, o, idx)) goto throw_exc;
            if (op == 83 && v) {
                Obj *vo = H(vm, v);
                JClass *ec = o->cls->elem;
                if (vo && ec && !vm_is_subclass(vo->cls, ec)) {
                    vm_throw(vm, "java/lang/ArrayStoreException", vo->cls->name);
                    goto throw_exc;
                }
            }
            if (op == 84) ((signed char *)o->d)[idx] = (signed char)v;
            else if (op == 85 || op == 86) ((short *)o->d)[idx] = (short)v;
            else o->d[idx] = v;
            break;
        }
        case 80: case 82: {                                              /* lastore dastore */
            int lo = POP(), hi = POP(), idx = POP(), ar = POP();
            Obj *o = H(vm, ar);
            if (!o) NPE();
            if (!check_index(vm, o, idx)) goto throw_exc;
            o->d[idx * 2] = hi; o->d[idx * 2 + 1] = lo;
            break;
        }
        default: break;
    }
    c->sp = sp; c->pc = pc;
    return 1;
throw_exc:
    c->sp = sp; c->pc = pc;
    return 0;
}

static int op_num(Ctx *c, int op)
{
    JVM *vm = c->vm; JClass *cls = c->cls; unsigned char *code = c->code; int *loc = c->loc; int *sp = c->sp;
    int pc = c->pc, ipc = c->ipc, i;
    (void)cls; (void)code; (void)loc; (void)ipc; (void)i;
    switch (op) {
        case 97: sp -= 2; l_add(sp - 2, sp); break;
        case 98: sp--; sp[-1] = f_arith('+', sp[-1], sp[0]); break;
        case 99: sp -= 2; d_add(sp - 2, sp); break;
        case 101: sp -= 2; l_sub(sp - 2, sp); break;
        case 102: sp--; sp[-1] = f_arith('-', sp[-1], sp[0]); break;
        case 103: sp -= 2; d_sub(sp - 2, sp); break;
        case 105: sp -= 2; l_mul(sp - 2, sp); break;
        case 106: sp--; sp[-1] = f_arith('*', sp[-1], sp[0]); break;
        case 107: sp -= 2; d_mul(sp - 2, sp); break;
        case 108: case 112: {
            int b = sp[-1], a = sp[-2];
            if (b == 0) { vm_throw(vm, "java/lang/ArithmeticException", "/ by zero"); goto throw_exc; }
            sp--;
            if (b == -1) sp[-1] = op == 108 ? (int)(0u - (unsigned)a) : 0;
            else sp[-1] = op == 108 ? a / b : a % b;
            break;
        }
        case 109: case 113:
            sp -= 2;
            if (op == 109 ? l_div(sp - 2, sp) : l_rem(sp - 2, sp)) { vm_throw(vm, "java/lang/ArithmeticException", "/ by zero"); goto throw_exc; }
            break;
        case 110: sp--; sp[-1] = f_arith('/', sp[-1], sp[0]); break;
        case 111: sp -= 2; d_div(sp - 2, sp); break;
        case 114: sp--; sp[-1] = f_arith('%', sp[-1], sp[0]); break;
        case 115: sp -= 2; d_rem(sp - 2, sp); break;
        case 117: l_neg(sp - 2); break;
        case 118: sp[-1] ^= (int)0x80000000; break;
        case 119: d_neg(sp - 2); break;
        case 121: sp--; l_shl(sp - 2, sp[0]); break;
        case 123: sp--; l_shr(sp - 2, sp[0]); break;
        case 125: sp--; l_ushr(sp - 2, sp[0]); break;
        case 127: sp -= 2; l_and(sp - 2, sp); break;
        case 129: sp -= 2; l_or(sp - 2, sp); break;
        case 131: sp -= 2; l_xor(sp - 2, sp); break;
        case 133: sp++; l_fromint(sp - 2, sp[-2]); break;
        case 134: sp[-1] = f_fromint(sp[-1]); break;
        case 135: sp++; d_fromint(sp - 2, sp[-2]); break;
        case 136: sp--; sp[-1] = sp[0]; break;                          /* l2i: keep the low word */
        case 137: { int o[2]; f_fromlong(sp - 2, o); sp--; sp[-1] = o[0]; break; }
        case 138: { int o[2]; d_fromlong(o, sp - 2); sp[-2] = o[0]; sp[-1] = o[1]; break; }
        case 139: sp[-1] = f_toint(sp[-1]); break;
        case 140: { int o[2]; f_tolong(sp[-1], o); sp[-1] = o[0]; PUSH(o[1]); break; }
        case 141: { int fb = sp[-1], o[2]; d_fromfloat(o, fb); sp[-1] = o[0]; PUSH(o[1]); break; }
        case 142: { int r = d_toint(sp - 2); sp--; sp[-1] = r; break; }
        case 143: { int o[2]; d_tolong(sp - 2, o); sp[-2] = o[0]; sp[-1] = o[1]; break; }
        case 144: { int r = d_tofloat(sp - 2); sp--; sp[-1] = r; break; }
        case 148: { int r; sp -= 3; r = l_cmp(sp - 1, sp + 1); sp[-1] = r; break; }
        case 149: case 150: { int r; sp--; r = f_cmp(sp[-1], sp[0], op == 149 ? -1 : 1); sp[-1] = r; break; }
        case 151: case 152: { int r; sp -= 3; r = d_cmp(sp - 1, sp + 1, op == 151 ? -1 : 1); sp[-1] = r; break; }
        default: break;
    }
    c->sp = sp; c->pc = pc;
    return 1;
throw_exc:
    c->sp = sp; c->pc = pc;
    return 0;
}

static int op_sw(Ctx *c, int op)
{
    JVM *vm = c->vm; JClass *cls = c->cls; unsigned char *code = c->code; int *loc = c->loc; int *sp = c->sp;
    int pc = c->pc, ipc = c->ipc, i;
    (void)cls; (void)code; (void)loc; (void)ipc; (void)i;
    switch (op) {
        case 170: {                                                      /* tableswitch */
            int key = POP(), p = (pc + 3) & ~3, def, lo, hi;
            def = RD4(code + p); lo = RD4(code + p + 4); hi = RD4(code + p + 8);
            if (key < lo || key > hi) pc = ipc + def;
            else pc = ipc + RD4(code + p + 12 + (key - lo) * 4);
            break;
        }
        case 171: {                                                      /* lookupswitch */
            int key = POP(), p = (pc + 3) & ~3, def, n, k, tgt;
            def = RD4(code + p); n = RD4(code + p + 4);
            tgt = def;
            for (k = 0; k < n; k++) if (RD4(code + p + 8 + k * 8) == key) { tgt = RD4(code + p + 12 + k * 8); break; }
            pc = ipc + tgt;
            break;
        }
        default: break;
    }
    c->sp = sp; c->pc = pc;
    return 1;
throw_exc:
    c->sp = sp; c->pc = pc;
    return 0;
}

static int op_field(Ctx *c, int op)
{
    JVM *vm = c->vm; JClass *cls = c->cls; unsigned char *code = c->code; int *loc = c->loc; int *sp = c->sp;
    int pc = c->pc, ipc = c->ipc, i;
    (void)cls; (void)code; (void)loc; (void)ipc; (void)i;
    switch (op) {
        case 178: case 179: case 180: case 181: {                        /* get/put static/field */
            int idx = RD2(code + pc);
            JField *fl;
            int v1, v2 = 0, w, ref = 0;
            Obj *o = 0;
            pc += 2;
            fl = resolve_field(vm, cls, idx);
            if (!fl) goto throw_exc;
            w = fl->wide;
            if (op == 178 || op == 179) {
                JClass *oc = fl->owner;
                if (oc->state != 3) {
                    vm->sp = sp;
                    if (!vm_ensure_init(vm, oc)) goto throw_exc;
                }
                if (fl->cvalue && !fl->wide && oc->statics[fl->slot] == 0 && cp_tag(oc, fl->cvalue) == CP_STRING) {
                    int s = vm_resolve_string_const(vm, oc, fl->cvalue);
                    if (!s) goto throw_exc;
                    oc->statics[fl->slot] = s;
                }
                if (op == 178) {
                    PUSH(oc->statics[fl->slot]);
                    if (w) PUSH(oc->statics[fl->slot + 1]);
                } else {
                    if (w) { v2 = POP(); v1 = POP(); oc->statics[fl->slot] = v1; oc->statics[fl->slot + 1] = v2; }
                    else oc->statics[fl->slot] = POP();
                }
            } else if (op == 180) {
                ref = POP();
                o = H(vm, ref);
                if (!o) NPE();
                PUSH(o->d[fl->slot]);
                if (w) PUSH(o->d[fl->slot + 1]);
            } else {
                if (w) { v2 = POP(); v1 = POP(); ref = POP(); o = H(vm, ref); if (!o) NPE(); o->d[fl->slot] = v1; o->d[fl->slot + 1] = v2; }
                else { v1 = POP(); ref = POP(); o = H(vm, ref); if (!o) NPE(); o->d[fl->slot] = v1; }
            }
            break;
        }
        default: break;
    }
    c->sp = sp; c->pc = pc;
    return 1;
throw_exc:
    c->sp = sp; c->pc = pc;
    return 0;
}

static int op_new(Ctx *c, int op)
{
    JVM *vm = c->vm; JClass *cls = c->cls; unsigned char *code = c->code; int *loc = c->loc; int *sp = c->sp;
    int pc = c->pc, ipc = c->ipc, i;
    (void)cls; (void)code; (void)loc; (void)ipc; (void)i;
    switch (op) {
        case 187: {
            JClass *k = resolve_class(vm, cls, RD2(code + pc));
            int h;
            pc += 2;
            if (!k) goto throw_exc;
            if (k->state != 3) { vm->sp = sp; if (!vm_ensure_init(vm, k)) goto throw_exc; }
            if (k->flags & (ACC_ABSTRACT | ACC_INTERFACE)) { vm_throw(vm, "java/lang/InstantiationError", k->name); goto throw_exc; }
            if (vm->gc_pending) { vm_gc(vm, sp); }
            h = vm_new_object(vm, k);
            if (!h) goto throw_exc;
            PUSH(h);
            break;
        }
        case 188: {
            static const char *names[] = { "", "", "", "", "[Z", "[C", "[F", "[D", "[B", "[S", "[I", "[J" };
            int t = code[pc++], n = POP(), h;
            JClass *ac;
            if (t < 4 || t > 11) { vm_throw(vm, "java/lang/VirtualMachineError", "bad newarray"); goto throw_exc; }
            ac = vm_array_class(vm, names[t]);
            if (vm->gc_pending) vm_gc(vm, sp);
            h = vm_new_array(vm, ac, n);
            if (!h) goto throw_exc;
            PUSH(h);
            break;
        }
        case 189: {
            JClass *k = resolve_class(vm, cls, RD2(code + pc)), *ac;
            int n = POP(), h;
            char nm[300];
            pc += 2;
            if (!k) goto throw_exc;
            if (k->name[0] == '[') sprintf(nm, "[%s", k->name); else sprintf(nm, "[L%s;", k->name);
            ac = vm_array_class(vm, nm);
            if (!ac) goto throw_exc;
            if (vm->gc_pending) vm_gc(vm, sp);
            h = vm_new_array(vm, ac, n);
            if (!h) goto throw_exc;
            PUSH(h);
            break;
        }
        case 190: {
            Obj *o = H(vm, POP());
            if (!o) NPE();
            PUSH(o->len);
            break;
        }
        case 191: {
            int e = POP();
            Obj *o = H(vm, e);
            if (!o) NPE();
            vm->exc = e;
            goto throw_exc;
        }
        case 192: case 193: {
            JClass *k = resolve_class(vm, cls, RD2(code + pc));
            int r = sp[-1];
            Obj *o = H(vm, r);
            pc += 2;
            if (!k) goto throw_exc;
            if (op == 192) {
                if (o && !vm_is_subclass(o->cls, k)) {
                    char msg[600], a[250], b[250];
                    int q;
                    strncpy(a, o->cls->name, 249); a[249] = 0;
                    strncpy(b, k->name, 249); b[249] = 0;
                    for (q = 0; a[q]; q++) if (a[q] == '/') a[q] = '.';
                    for (q = 0; b[q]; q++) if (b[q] == '/') b[q] = '.';
                    sprintf(msg, "class %s cannot be cast to class %s", a, b);
                    vm_throw(vm, "java/lang/ClassCastException", msg);
                    goto throw_exc;
                }
            } else sp[-1] = o && vm_is_subclass(o->cls, k);
            break;
        }
        case 196: {                                                      /* wide */
            int op2 = code[pc], n = RD2(code + pc + 1);
            pc += 3;
            if (op2 == 132) { loc[n] += RDS2(code + pc); pc += 2; }
            else if (op2 == 21 || op2 == 23 || op2 == 25) PUSH(loc[n]);
            else if (op2 == 22 || op2 == 24) { PUSH(loc[n]); PUSH(loc[n + 1]); }
            else if (op2 == 54 || op2 == 56 || op2 == 58) loc[n] = POP();
            else if (op2 == 55 || op2 == 57) { loc[n + 1] = POP(); loc[n] = POP(); }
            else if (op2 == 169) pc = loc[n];
            else { vm_throw(vm, "java/lang/VirtualMachineError", "bad wide"); goto throw_exc; }
            break;
        }
        case 197: {
            JClass *k = resolve_class(vm, cls, RD2(code + pc));
            int nd = code[pc + 2], dims[16], j, h;
            pc += 3;
            if (!k) goto throw_exc;
            if (nd > 16) nd = 16;
            for (j = nd - 1; j >= 0; j--) dims[j] = POP();
            for (j = 0; j < nd; j++) if (dims[j] < 0) { char nm_[16]; sprintf(nm_, "%d", dims[j]); vm_throw(vm, "java/lang/NegativeArraySizeException", nm_); goto throw_exc; }
            vm->sp = sp;
            h = multi_new(vm, k, dims, nd);
            if (!h) goto throw_exc;
            PUSH(h);
            break;
        }
        default: break;
    }
    c->sp = sp; c->pc = pc;
    return 1;
throw_exc:
    c->sp = sp; c->pc = pc;
    return 0;
}

static int op_invoke(Ctx *c, int op, JMethod **tmo)
{
    JVM *vm = c->vm; JClass *cls = c->cls; unsigned char *code = c->code; int *sp = c->sp;
    int pc = c->pc, idx = RD2(code + pc), na;
    JMethod *tm, *rm;
    pc += (op == 185) ? 4 : 2;
    rm = resolve_method(vm, cls, idx);
    if (!rm) goto throw_exc;
    tm = rm;
    na = rm->nargs;
    if (op == 184) {
        if (rm->owner->state != 3) {
            vm->sp = sp;
            if (!vm_ensure_init(vm, rm->owner)) goto throw_exc;
        }
    } else {
        int recv = sp[-na];
        Obj *ro = H(vm, recv);
        if (!ro) { vm_throw(vm, "java/lang/NullPointerException", 0); goto throw_exc; }
        if (op == 182) {
            if (rm->vindex >= 0 && ro->cls->vtable && rm->vindex < ro->cls->nvtable) tm = ro->cls->vtable[rm->vindex];
            else if (!(rm->flags & ACC_PRIVATE)) { tm = find_impl(ro->cls, rm); if (!tm) tm = rm; }
        } else if (op == 185) {
            if (cls->cpres2[idx] && ((JMethod *)cls->cpres2[idx])->owner == ro->cls) tm = ((JMethod *)cls->cpres2[idx]);
            else {
                tm = find_impl(ro->cls, rm);
                if (!tm) { vm_throw(vm, "java/lang/AbstractMethodError", rm->name); goto throw_exc; }
                cls->cpres2[idx] = tm;
            }
        }
    }
    if (tm->native) {
        if (vm->nframes >= vm->maxframes) { vm_throw(vm, "java/lang/StackOverflowError", 0); goto throw_exc; }
        c->pc = pc;
        c->sp = sp;
        vm->frames[vm->nframes - 1].pc = pc;
        vm->sp = sp;
        {
            Frame *nf = &vm->frames[vm->nframes++];
            nf->m = tm; nf->pc = 0; nf->locals = sp - na; nf->base = sp;
        }
        tm->native(vm, sp - na);
        vm->nframes--;
        if (vm->exc) goto throw_exc;
        c->sp = sp - na + tm->nret;
        return 1;
    }
    if (!tm->code) { vm_throw(vm, "java/lang/AbstractMethodError", tm->name); goto throw_exc; }
    if (vm->nframes >= vm->maxframes || sp + tm->max_locals + tm->max_stack + 8 > vm->stack + vm->nstack) {
        vm_throw(vm, "java/lang/StackOverflowError", 0);
        goto throw_exc;
    }
    vm->frames[vm->nframes - 1].pc = pc;
    c->pc = pc; c->sp = sp;
    *tmo = tm;
    return 2;
throw_exc:
    c->sp = sp; c->pc = pc;
    return 0;
}

static int op_misc(Ctx *c, int op)
{
    JVM *vm = c->vm; JClass *cls = c->cls; unsigned char *code = c->code; int *loc = c->loc; int *sp = c->sp;
    int pc = c->pc, ipc = c->ipc, i;
    (void)cls; (void)code; (void)loc; (void)ipc; (void)i;
    switch (op) {
        case 9: case 10: PUSH(0); PUSH(op - 9); break;
        case 11: case 12: case 13: PUSH(f_bits((float)(op - 11))); break;
        case 14: case 15: { int d[2]; d_fromint(d, op - 14); PUSH(d[0]); PUSH(d[1]); break; }
        case 22: case 24: PUSH(loc[code[pc]]); PUSH(loc[code[pc] + 1]); pc++; break;
        case 30: case 31: case 32: case 33: PUSH(loc[op - 30]); PUSH(loc[op - 30 + 1]); break;
        case 38: case 39: case 40: case 41: PUSH(loc[op - 38]); PUSH(loc[op - 38 + 1]); break;
        case 55: case 57: { int n = code[pc++]; loc[n + 1] = POP(); loc[n] = POP(); break; }
        case 63: case 64: case 65: case 66: loc[op - 63 + 1] = POP(); loc[op - 63] = POP(); break;
        case 71: case 72: case 73: case 74: loc[op - 71 + 1] = POP(); loc[op - 71] = POP(); break;
        case 87: sp--; break;
        case 88: sp -= 2; break;
        case 89: sp[0] = sp[-1]; sp++; break;
        case 90: { int a = sp[-1], b = sp[-2]; sp[-2] = a; sp[-1] = b; sp[0] = a; sp++; break; }
        case 91: { int a = sp[-1], b = sp[-2], c = sp[-3]; sp[-3] = a; sp[-2] = c; sp[-1] = b; sp[0] = a; sp++; break; }
        case 92: sp[0] = sp[-2]; sp[1] = sp[-1]; sp += 2; break;
        case 93: { int a = sp[-1], b = sp[-2], c = sp[-3]; sp[-3] = b; sp[-2] = a; sp[-1] = c; sp[0] = b; sp[1] = a; sp += 2; break; }
        case 94: { int a = sp[-1], b = sp[-2], c = sp[-3], d = sp[-4]; sp[-4] = b; sp[-3] = a; sp[-2] = d; sp[-1] = c; sp[0] = b; sp[1] = a; sp += 2; break; }
        case 95: { int t = sp[-1]; sp[-1] = sp[-2]; sp[-2] = t; break; }
        case 145: sp[-1] = (signed char)sp[-1]; break;
        case 146: sp[-1] = (unsigned short)sp[-1]; break;
        case 147: sp[-1] = (short)sp[-1]; break;
        case 168: PUSH(pc + 2); pc = ipc + RDS2(code + pc); break;
        case 169: pc = loc[code[pc]]; break;
        case 186:
            vm_throw(vm, "java/lang/BootstrapMethodError", "invokedynamic (lambdas) is not supported");
            goto throw_exc;
        case 194: case 195: sp--; if (!H(vm, *sp)) NPE(); break;
        case 198: if (POP() == 0) pc = ipc + RDS2(code + pc); else pc += 2; break;
        case 199: if (POP() != 0) pc = ipc + RDS2(code + pc); else pc += 2; break;
        case 200: pc = ipc + RD4(code + pc); break;
        case 201: PUSH(pc + 4); pc = ipc + RD4(code + pc); break;

        default: break;
    }
    c->sp = sp; c->pc = pc;
    return 1;
throw_exc:
    c->sp = sp; c->pc = pc;
    return 0;
}

static int find_handler(JVM *vm, JMethod *m, JClass *cls, int at, Obj *eo, int e)
{
    int k;
    for (k = 0; k < m->nexc; k++) {
        int st = m->exc[k * 4], en = m->exc[k * 4 + 1], hd = m->exc[k * 4 + 2], ci = m->exc[k * 4 + 3];
        if (at < st || at >= en) continue;
        if (ci) {
            JClass *ck = resolve_class(vm, cls, ci);
            if (!ck) { vm->exc = e; continue; }
            if (!vm_is_subclass(eo->cls, ck)) continue;
        }
        return hd;
    }
    return -1;
}

#ifdef J_BTU
extern unsigned long btu_cnt;
static int rp_on, rp_left, rp_n, rp_rn, rp_pc0, rp_sp0;
static const unsigned char *rp_np;
static int *rp_nsp;
static int rp_snap[512], rp_res[512];
#endif


static int exec(JVM *vm, JMethod *start, int *args)
{
    int base_depth = vm->nframes;
    Frame *f = 0;
    JMethod *m;
    JClass *cls;
    unsigned char *code;
    int *loc, *sp;
    int pc = 0, ipc, op, i, r_;
    Ctx c;

    /* a native start method: just call it */
    if (start->native) {
        vm->sp = args + start->nargs;
        if (vm->nframes >= vm->maxframes) { vm_throw(vm, "java/lang/StackOverflowError", 0); return 0; }
        f = &vm->frames[vm->nframes++];
        f->m = start; f->pc = 0; f->locals = args; f->base = args;
        start->native(vm, args);
        vm->nframes--;
        return vm->exc ? 0 : 1;
    }
    if (!start->code) { vm_throw(vm, "java/lang/AbstractMethodError", start->name); return 0; }
    if (vm->nframes >= vm->maxframes || args + start->max_locals + start->max_stack + 8 > vm->stack + vm->nstack) {
        vm_throw(vm, "java/lang/StackOverflowError", 0);
        return 0;
    }
    f = &vm->frames[vm->nframes++];
    f->m = start; f->pc = 0; f->locals = args;
    for (i = start->nargs; i < start->max_locals; i++) args[i] = 0;
    f->base = args + start->max_locals;
    m = start; cls = m->owner; code = m->code; loc = f->locals; sp = f->base; pc = 0;

    for (;;) {
#ifdef J_BTU
        if (rp_on) {                                                      /* -btucheck 2: replaying what the unit just did in software */
            if (code + pc == rp_np || ++rp_left > 3000000) {
                int bad = (code + pc != rp_np) || sp != rp_nsp || memcmp(loc, rp_res, rp_rn * 4) != 0, q;
                if (bad) {
                    printf("BTU REPLAY MISMATCH in %s.%s: entered pc %d sp %d; unit left pc %d sp %d, software pc %d sp %d\n", m->owner->name, m->name, rp_pc0, rp_sp0, (int)(rp_np - code), (int)(rp_nsp - f->base), pc, (int)(sp - f->base));
                    for (q = 0; q < rp_rn; q++) if (loc[q] != rp_res[q]) printf("  word %d (%s %d): unit %lx software %lx\n", q, q < m->max_locals ? "local" : "stack", q < m->max_locals ? q : q - m->max_locals, (unsigned long)rp_res[q], (unsigned long)loc[q]);
                    printf("  sw stack:"); for (q = 0; q < (int)(sp - f->base); q++) printf(" %lx", (unsigned long)f->base[q]); printf("\n  locals:"); for (q = 0; q < m->max_locals; q++) printf(" %lx", (unsigned long)loc[q]);
                    if (sp - f->base >= 2 && sp[-2]) printf("\n  arr %lx len %lx idx %ld", (unsigned long)sp[-2], ((unsigned long *)(unsigned long)sp[-2])[1], (long)sp[-1]);
                    printf("\n  code:"); for (q = 0; q < 8; q++) printf(" %d", code[rp_pc0 + q]);
                    printf("\n");
                    btu_dump();
                    exit(3);
                }
                rp_on = 0;
            }
        }
        if (vm->btu && !m->nobtu && !rp_on && !btu_skip[code[pc]]) {        /* the bytecode unit runs everything it knows, up to the next opcode it does not */
            const unsigned char *np;
            int *nsp, info, k, tries, *sp0 = sp, pc0 = pc;
            if (btu_check == 3) { int q, d = (int)(sp - f->base); printf("enter %s.%s pc %d op %d depth %d loc[%d] stk:", m->name, m->name, pc, code[pc], d, m->max_locals); for (q = d > 4 ? d - 4 : 0; q < d; q++) printf(" %lx", (unsigned long)f->base[q]); printf(" L:"); for (q = 0; q < m->max_locals && q < 4; q++) printf(" %lx", (unsigned long)loc[q]); printf("\n"); fflush(stdout); }
            rp_n = (int)(sp - loc); if (rp_n > 512) rp_n = -1; else memcpy(rp_snap, loc, rp_n * 4);
            for (tries = 0;; tries++) {
                if (btu_touch) { btu_touch_frame(vm, loc, sp); btu_touch_range(code, m->code_len, 0); btu_touch_range(loc, (int)((f->base + m->max_stack + 2) - loc) * 4, 1); }   /* the unit cannot take a TLB miss: have the pages it uses mapped */
                k = btu_run(code + pc, loc, sp, &np, &nsp, &info);
                if (!btu_missed) break;
                if (rp_n < 0) break;
                memcpy(loc, rp_snap, rp_n * 4);                        /* it did: the run restarted from its entry with the frame half changed - put the frame back and go again */
                if (tries >= 8) { k = -1; break; }
            }
            if (k == -1) { np = code + pc; nsp = sp; }
            if (k == 0 && btu_check >= 2 && rp_n >= 0 && btu_cnt > 0 && nsp >= loc && nsp - loc <= 512) {
                rp_rn = (int)(nsp - loc);
                memcpy(rp_res, loc, rp_rn * 4);
                memcpy(loc, rp_snap, rp_n * 4);
                rp_on = 1; rp_left = 0; rp_np = np; rp_nsp = nsp; rp_pc0 = pc; rp_sp0 = (int)(sp - f->base);
                continue;
            }
            if (k == 2) vm->btu = 0;
            else if (k == -1) { }                                         /* the unit kept taking TLB misses: the interpreter does this opcode */
            else {
                if (k == 0 && np == code + pc && !btu_noskip) btu_skip[code[pc]] = 1;      /* the unit never runs this opcode: do not enter for it again */
                pc = (int)(np - code); sp = nsp;
                if (btu_check) {                                              /* -btucheck: is the state the unit left sane? */
                    int bad = 0, o = code[pc];
                    if (sp < f->base || sp > f->base + m->max_stack || pc >= m->code_len) bad = 1;
                    else if (o == 180 && sp[-1] && !vm_obj_live(vm, sp[-1])) bad = 2;            /* getfield: the object */
                    else if (o == 181 && sp[-2] && !vm_obj_live(vm, sp[-2])) bad = 3;            /* putfield */
                    else if ((o == 46 || o == 50 || o == 51 || o == 52 || o == 53) && sp[-2] && !vm_obj_live(vm, sp[-2])) bad = 4;
                    else if (o == 190 && sp[-1] && !vm_obj_live(vm, sp[-1])) bad = 5;
                    if (bad) {
                        printf("BTU check %d at %s.%s pc %d op %d sp %d max_stack %d max_locals %d len %d (entered at pc %d with sp %d)\n", bad, m->owner->name, m->name, pc, o, (int)(sp - f->base), m->max_stack, m->max_locals, m->code_len, pc0, (int)(sp0 - f->base));
                        { int q; printf("code@pc0:"); for (q = 0; q < 8; q++) printf(" %d", code[pc0 + q]); printf(" | stack@entry:"); for (q = -2; q < 3; q++) printf(" %lx", (unsigned long)f->base[q]); printf(" | locals %lx base %lx\n", (unsigned long)f->locals, (unsigned long)f->base); }
                        btu_dump();
                        exit(3);
                    }
                }
            }
        }
#endif
        ipc = pc;
        op = code[pc++];
#ifdef J_BTU
        vm->nsw++;
#endif
        switch (op) {
        case 0: break;
        case 1: PUSH(0); break;
        case 2: case 3: case 4: case 5: case 6: case 7: case 8: PUSH(op - 3); break;
        case 16: PUSH((signed char)code[pc]); pc++; break;
        case 17: PUSH(RDS2(code + pc)); pc += 2; break;
        case 21: case 23: case 25: PUSH(loc[code[pc]]); pc++; break;
        case 26: case 27: case 28: case 29: PUSH(loc[op - 26]); break;
        case 34: case 35: case 36: case 37: PUSH(loc[op - 34]); break;
        case 42: case 43: case 44: case 45: PUSH(loc[op - 42]); break;
        case 54: case 56: case 58: loc[code[pc]] = POP(); pc++; break;
        case 59: case 60: case 61: case 62: loc[op - 59] = POP(); break;
        case 67: case 68: case 69: case 70: loc[op - 67] = POP(); break;
        case 75: case 76: case 77: case 78: loc[op - 75] = POP(); break;
        case 96: sp--; sp[-1] += sp[0]; break;
        case 100: sp--; sp[-1] -= sp[0]; break;
        case 104: sp--; sp[-1] = (int)((unsigned)sp[-1] * (unsigned)sp[0]); break;
        case 116: sp[-1] = (int)(0u - (unsigned)sp[-1]); break;
        case 120: sp--; sp[-1] = (int)((unsigned)sp[-1] << (sp[0] & 31)); break;
        case 122: sp--; sp[-1] = sp[-1] >> (sp[0] & 31); break;
        case 124: sp--; sp[-1] = (int)((unsigned)sp[-1] >> (sp[0] & 31)); break;
        case 126: sp--; sp[-1] &= sp[0]; break;
        case 128: sp--; sp[-1] |= sp[0]; break;
        case 130: sp--; sp[-1] ^= sp[0]; break;
        case 132: loc[code[pc]] += (signed char)code[pc + 1]; pc += 2; break;
        case 153: if (POP() == 0) pc = ipc + RDS2(code + pc); else pc += 2; break;
        case 154: if (POP() != 0) pc = ipc + RDS2(code + pc); else pc += 2; break;
        case 155: if (POP() < 0) pc = ipc + RDS2(code + pc); else pc += 2; break;
        case 156: if (POP() >= 0) pc = ipc + RDS2(code + pc); else pc += 2; break;
        case 157: if (POP() > 0) pc = ipc + RDS2(code + pc); else pc += 2; break;
        case 158: if (POP() <= 0) pc = ipc + RDS2(code + pc); else pc += 2; break;
        case 159: sp -= 2; if (sp[0] == sp[1]) pc = ipc + RDS2(code + pc); else pc += 2; break;
        case 160: sp -= 2; if (sp[0] != sp[1]) pc = ipc + RDS2(code + pc); else pc += 2; break;
        case 161: sp -= 2; if (sp[0] < sp[1]) pc = ipc + RDS2(code + pc); else pc += 2; break;
        case 162: sp -= 2; if (sp[0] >= sp[1]) pc = ipc + RDS2(code + pc); else pc += 2; break;
        case 163: sp -= 2; if (sp[0] > sp[1]) pc = ipc + RDS2(code + pc); else pc += 2; break;
        case 164: sp -= 2; if (sp[0] <= sp[1]) pc = ipc + RDS2(code + pc); else pc += 2; break;
        case 165: sp -= 2; if (sp[0] == sp[1]) pc = ipc + RDS2(code + pc); else pc += 2; break;
        case 166: sp -= 2; if (sp[0] != sp[1]) pc = ipc + RDS2(code + pc); else pc += 2; break;
        case 167: pc = ipc + RDS2(code + pc); break;
        case 172: case 174: case 176: case 173: case 175: {             /* returns */
            int nr = (op == 173 || op == 175) ? 2 : 1, r0 = 0, r1 = 0;
            int *dest = f->locals;
            if (nr == 2) { r1 = sp[-1]; r0 = sp[-2]; } else r0 = sp[-1];
            dest[0] = r0;
            if (nr == 2) dest[1] = r1;
            vm->nframes--;
            if (vm->nframes == base_depth) return 1;
            f = &vm->frames[vm->nframes - 1];
            m = f->m; cls = m->owner; code = m->code; loc = f->locals; pc = f->pc;
            sp = dest + nr;
            break;
        }
        case 177: {
            int *dest = f->locals;
            vm->nframes--;
            if (vm->nframes == base_depth) return 1;
            f = &vm->frames[vm->nframes - 1];
            m = f->m; cls = m->owner; code = m->code; loc = f->locals; pc = f->pc;
            sp = dest;
            break;
        }
        case 18: case 19: case 20:
        { c.vm = vm; c.cls = cls; c.code = code; c.loc = loc; c.sp = sp; c.pc = pc; c.ipc = ipc; r_ = op_ldc(&c, op); sp = c.sp; pc = c.pc; if (!r_) goto throw_exc; break; }
        case 46: case 48: case 50: case 51: case 52: case 53: case 47: case 49: case 79: case 81: case 83: case 84: case 85: case 86: case 80: case 82:
        { c.vm = vm; c.cls = cls; c.code = code; c.loc = loc; c.sp = sp; c.pc = pc; c.ipc = ipc; r_ = op_arr(&c, op); sp = c.sp; pc = c.pc; if (!r_) goto throw_exc; break; }
        case 97: case 98: case 99: case 101: case 102: case 103: case 105: case 106: case 107: case 108: case 112: case 109: case 113: case 110: case 111: case 114: case 115: case 117: case 118: case 119: case 121: case 123: case 125: case 127: case 129: case 131: case 133: case 134: case 135: case 136: case 137: case 138: case 139: case 140: case 141: case 142: case 143: case 144: case 148: case 149: case 150: case 151: case 152:
        { c.vm = vm; c.cls = cls; c.code = code; c.loc = loc; c.sp = sp; c.pc = pc; c.ipc = ipc; r_ = op_num(&c, op); sp = c.sp; pc = c.pc; if (!r_) goto throw_exc; break; }
        case 170: case 171:
        { c.vm = vm; c.cls = cls; c.code = code; c.loc = loc; c.sp = sp; c.pc = pc; c.ipc = ipc; r_ = op_sw(&c, op); sp = c.sp; pc = c.pc; if (!r_) goto throw_exc; break; }
        case 178: case 179: case 180: case 181:
        { c.vm = vm; c.cls = cls; c.code = code; c.loc = loc; c.sp = sp; c.pc = pc; c.ipc = ipc; r_ = op_field(&c, op); sp = c.sp; pc = c.pc; if (!r_) goto throw_exc; break; }
        case 187: case 188: case 189: case 190: case 191: case 192: case 193: case 196: case 197:
        { c.vm = vm; c.cls = cls; c.code = code; c.loc = loc; c.sp = sp; c.pc = pc; c.ipc = ipc; r_ = op_new(&c, op); sp = c.sp; pc = c.pc; if (!r_) goto throw_exc; break; }
        case 182: case 183: case 184: case 185: {
            int r_;
            JMethod *tm;
            c.vm = vm; c.cls = cls; c.code = code; c.loc = loc; c.sp = sp; c.pc = pc; c.ipc = ipc;
            r_ = op_invoke(&c, op, &tm);
            sp = c.sp; pc = c.pc;
            if (!r_) goto throw_exc;
            if (r_ == 1) break;
            {
                int na = tm->nargs, *nl = sp - na;
                for (i = na; i < tm->max_locals; i++) nl[i] = 0;
                f = &vm->frames[vm->nframes++];
                f->m = tm; f->pc = 0; f->locals = nl; f->base = nl + tm->max_locals;
                m = tm; cls = m->owner; code = m->code; loc = nl; sp = f->base; pc = 0;
            }
            break;
        }

        case 9: case 10: case 11: case 12: case 13: case 14: case 15: case 22: case 24: case 30: case 31: case 32: case 33: case 38: case 39: case 40: case 41: case 55: case 57: case 63: case 64: case 65: case 66: case 71: case 72: case 73: case 74: case 87: case 88: case 89: case 90: case 91: case 92: case 93: case 94: case 95: case 145: case 146: case 147: case 168: case 169: case 186: case 194: case 195: case 198: case 199: case 200: case 201:
        { c.vm = vm; c.cls = cls; c.code = code; c.loc = loc; c.sp = sp; c.pc = pc; c.ipc = ipc; r_ = op_misc(&c, op); sp = c.sp; pc = c.pc; if (!r_) goto throw_exc; break; }
        default: {
            char msg[40];
            sprintf(msg, "bad opcode %d", op);
            vm_throw(vm, "java/lang/VirtualMachineError", msg);
            goto throw_exc;
        }
        }
        continue;

    throw_exc:
#ifdef J_BTU
        if (rp_on) { printf("BTU REPLAY: software threw where the unit did not (pc %d ipc %d op %d)\n", pc, ipc, code[ipc]); btu_dump(); exit(3); }
#endif
        {
            int e = vm->exc;
            Obj *eo = H(vm, e);
            int at = ipc, hp;
            if (!eo) { vm->exc = 0; return 0; }
            f->pc = pc;
            for (;;) {
                hp = find_handler(vm, m, cls, at, eo, e);
                if (hp >= 0) {
                    pc = hp;
                    sp = f->base;
                    PUSH(e);
                    vm->exc = 0;
                    break;
                }
                vm->nframes--;
                if (vm->nframes == base_depth) return 0;          /* leaves vm->exc set */
                f = &vm->frames[vm->nframes - 1];
                m = f->m; cls = m->owner; code = m->code; loc = f->locals;
                at = f->pc - 1;
            }
        }
    }
}

/* ---- starting a program ---- */
int vm_run_main(JVM *vm, const char *cn, int argc, char **argv)
{
    char nm[256];
    JClass *c;
    JMethod *m;
    int arr, a[4], i;
    JClass *sc;
    for (i = 0; cn[i] && i < 255; i++) nm[i] = cn[i] == '.' ? '/' : cn[i];
    nm[i] = 0;
    c = vm_find_class(vm, nm);
    if (!c) goto uncaught;
    m = vm_find_declared(c, "main", "([Ljava/lang/String;)V");
    if (!m || !(m->flags & ACC_STATIC)) {
        vm_throw(vm, "java/lang/NoSuchMethodError", "main");
        goto uncaught;
    }
    if (!vm_ensure_init(vm, c)) goto uncaught;
    sc = vm_array_class(vm, "[Ljava/lang/String;");
    arr = vm_new_array(vm, sc, argc);
    if (!arr) goto uncaught;
    vm_pin(vm, arr);
    for (i = 0; i < argc; i++) {
        int s = vm_new_string(vm, argv[i]);
        if (!s) goto uncaught;
        H(vm, arr)->d[i] = s;
    }
    a[0] = arr;
    if (vm_call(vm, m, a, 1)) return vm->exitcode;
uncaught:
    if (vm->exc) {
        int e = vm->exc;
        vm->exc = 0;
        vm_flush(vm);
        vm_out(vm, 2, "Exception in thread \"main\" ", 27);
        vm_print_trace(vm, e);
    } else vm_out(vm, 2, "sh4jvm: cannot start\n", 21);
    return 1;
}
