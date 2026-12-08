/* jni.c (included by jlib.c): native libraries and a JNI subset.
 *
 *   System.loadLibrary("name")  -> name.DLL in the current folder, then \TC\JAVA\LIB\  (System.load takes a path)
 *   a native method is called through Java_<class>_<method> (the JNI short name, then the long one with the arguments)
 *
 * A library is an image made by `shlink -f exe -e _jni_natives` (see sdk/include/jni.h, JNI_TABLE_*): the PE entry
 * point is not code but the table { "Java_Cls_method", function } ... { 0, 0 }.  The loader maps the image in a
 * fresh region, applies the base relocations and flushes the instruction cache; there is no import table, a library
 * reaches the VM only through the JNIEnv it is given.  On the PC (J_POSIX) nothing can be loaded: SH4 code.
 *
 * Supported argument and result types: boolean, byte, char, short, int, float and references (a reference is the
 * VM's handle, as a jobject).  long and double are refused with UnsatisfiedLinkError.  The JNIEnv function table
 * has the real JNI slot numbers; the slots that are not implemented stay empty.
 */
#define JNI_MAXLIBS 8
#define JNI_ENV_SLOTS 240
static void **jni_libs[JNI_MAXLIBS];
static char *jni_libnames[JNI_MAXLIBS];
static int jni_nlibs;
static void *jni_table[JNI_ENV_SLOTS];
static void *jni_env_ptr;
static JVM *jni_vm;
static int jni_pinned;          /* references handed to the native: pinned until it returns */

#ifndef J_POSIX
void *sys_alloc(int bytes);
int NtFlushInstructionCache();
static int jle32(const unsigned char *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (p[3] << 24); }
static int jle16(const unsigned char *p) { return p[0] | (p[1] << 8); }
static int jbe32(const unsigned char *p) { return (p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }
static void jput32(unsigned char *p, int v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
/* map the image in file: the table its entry point names, or 0 with the reason in err */
static void **jni_map_image(const char *path, const char **err)
{
    FILE *f = fopen(path, "rb");
    unsigned char *file, *img, *opt;
    int size, pe, nsec, optsz, imgsize, entry, preferred, relrva, relsize, i, p, delta;
    if (!f) { *err = "cannot open the file"; return 0; }
    fseek(f, 0, 2);
    size = (int)ftell(f);
    fseek(f, 0, 0);
    file = (unsigned char *)malloc(size + 4);
    if (!file) { fclose(f); *err = "out of memory"; return 0; }
    if (fread(file, 1, size, f) != size) { fclose(f); free(file); *err = "read error"; return 0; }
    fclose(f);
    if (size < 0x100 || file[0] != 'M' || file[1] != 'Z') goto bad;
    pe = jle32(file + 0x3C);
    if (pe < 0 || pe + 24 + 224 > size || file[pe] != 'P' || file[pe + 1] != 'E') goto bad;
    nsec = jle16(file + pe + 6);
    optsz = jle16(file + pe + 20);
    opt = file + pe + 24;
    if (optsz < 144) goto bad;
    imgsize = jle32(opt + 56);
    entry = jle32(opt + 16);
    preferred = jle32(opt + 28);
    relrva = jle32(opt + 136);
    relsize = jle32(opt + 140);
    if (imgsize <= 0 || imgsize > 0x400000 || entry <= 0 || entry + 8 > imgsize) goto bad;
    img = (unsigned char *)sys_alloc((imgsize + 4095) & ~4095);
    if (!img) { free(file); *err = "out of memory"; return 0; }
    for (i = 0; i < nsec; i++) {
        unsigned char *s = opt + optsz + 40 * i;
        int vsize = jle32(s + 8), va = jle32(s + 12), raw = jle32(s + 16), ptr = jle32(s + 20);
        int n = raw < vsize ? raw : vsize;
        if (pe + 24 + optsz + 40 * (i + 1) > size) goto bad;
        if (n > 0) {
            if (ptr < 0 || ptr + n > size || va < 0 || va + n > imgsize) goto bad;
            memcpy(img + va, file + ptr, n);
        }
    }
    delta = (int)img - preferred;
    for (p = relrva; p + 8 <= relrva + relsize && p + 8 <= imgsize;) {
        int page = jle32(img + p), blk = jle32(img + p + 4), k;
        if (blk < 8 || p + blk > imgsize) goto bad;
        for (k = 8; k + 2 <= blk; k += 2) {
            int e = jle16(img + p + k);
            int at = page + (e & 4095);
            if ((e >> 12) == 3) {
                if (at < 0 || at + 4 > imgsize) goto bad;
                jput32(img + at, jbe32(img + at) + delta);
            }
        }
        p += blk;
    }
    free(file);
    NtFlushInstructionCache(-1, img, (imgsize + 4095) & ~4095);
    return (void **)(img + entry);
bad:
    free(file);
    *err = "not a native library image";
    return 0;
}
#else
static void **jni_map_image(const char *path, const char **err)
{
    *err = "native libraries are SH4 code: run this on the device";
    return 0;
}
#endif

static int jni_load_path(JVM *vm, const char *path)
{
    const char *err = "";
    void **t;
    int i;
    for (i = 0; i < jni_nlibs; i++)
        if (!strcmp(jni_libnames[i], path)) return 1;
    if (jni_nlibs >= JNI_MAXLIBS) { vm_throw(vm, "java/lang/UnsatisfiedLinkError", "too many native libraries"); return 0; }
    t = jni_map_image(path, &err);
    if (!t) {
        char msg[160];
        sprintf(msg, "%.100s: %s", path, err);
        vm_throw(vm, "java/lang/UnsatisfiedLinkError", msg);
        return 0;
    }
    jni_libs[jni_nlibs] = t;
    jni_libnames[jni_nlibs++] = jstrdup(path);
    return 1;
}
static void n_sys_load(JVM *vm, int *a)
{
    char *p;
    if (!a[0]) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    p = jstr(vm, a[0]);
    if (p) { jni_load_path(vm, p); free(p); }
}
static void n_sys_loadlib(JVM *vm, int *a)
{
    char *n, path[160];
    FILE *f;
    if (!a[0]) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    n = jstr(vm, a[0]);
    if (!n) return;
    sprintf(path, "%.80s.DLL", n);
    f = fopen(path, "rb");
    if (f) fclose(f);
    else {                                      /* the class path folders (the class may be run from anywhere), then the library folder */
        const char *p = vm->classpath;
        int found = 0;
        while (p && *p && !found) {
            char dir[100];
            int k = 0;
            while (*p && *p != ';' && !(*p == ':' && p[1] != '\\' && p[1] != '/')) { if (k < 80) dir[k++] = *p; p++; }
            if (*p) p++;
            dir[k] = 0;
            if (!k || (k > 4 && (dir[k - 4] == '.'))) continue;     /* skip .PAK / .JAR entries */
            if (dir[k - 1] != '/' && dir[k - 1] != '\\') dir[k++] = '/';
            sprintf(path, "%.80s%.60s.DLL", dir, n);
            f = fopen(path, "rb");
            if (f) { fclose(f); found = 1; }
        }
        if (!found) sprintf(path, "\\TC\\JAVA\\LIB\\%.60s.DLL", n);
    }
    free(n);
    jni_load_path(vm, path);
}

/* ---------------------------------------------------------------- the function table */
static JClass *jni_class_of(JVM *vm, int mirror)      /* a java.lang.Class handle -> its class */
{
    int i;
    for (i = 0; i < vm->nclasses; i++)
        if (vm->classes[i] && vm->classes[i]->mirror == mirror) return vm->classes[i];
    return 0;
}
static int jni_ref(int h) { if (h) { vm_pin(jni_vm, h); jni_pinned++; } return h; }
static int jf_version(void *env) { return 0x00010006; }
static int jf_findclass(void *env, const char *name)
{
    JClass *c = vm_find_class(jni_vm, name);
    if (!c) return 0;
    return jni_ref(vm_class_mirror(jni_vm, c));
}
static int jf_thrownew(void *env, int cls, const char *msg)
{
    JClass *c = jni_class_of(jni_vm, cls);
    vm_throw(jni_vm, c ? c->name : "java/lang/RuntimeException", msg);
    return 0;
}
static int jf_exoccurred(void *env) { return jni_vm->exc; }
static int jf_exclear(void *env) { jni_vm->exc = 0; return 0; }
static int jf_excheck(void *env) { return jni_vm->exc != 0; }
static int jf_idref(void *env, int h) { return h; }
static void jf_delref(void *env, int h) { }
static int jf_objclass(void *env, int obj)
{
    Obj *o = obj ? H(jni_vm, obj) : 0;
    return o ? jni_ref(vm_class_mirror(jni_vm, o->cls)) : 0;
}
static int jf_getmid(void *env, int cls, const char *name, const char *sig)
{
    JClass *c = jni_class_of(jni_vm, cls);
    return c ? (int)vm_find_method(c, name, sig) : 0;
}
/* Call<T>MethodA and CallStatic<T>MethodA: the arguments are an array of jvalue (two ints each, the value first) */
static int jni_call(int recv, int mid, const int *jv)
{
    JMethod *m = (JMethod *)mid;
    int args[40], n = 0, k;
    const char *d;
    if (!m) return 0;
    if (!(m->flags & ACC_STATIC)) args[n++] = recv;
    d = m->desc + 1;
    for (k = 0; *d != ')' && n < 36; k++) {
        char t = *d;
        if (t == 'J' || t == 'D') { vm_throw(jni_vm, "java/lang/UnsatisfiedLinkError", "long and double arguments"); return 0; }
        args[n++] = jv[2 * k];
        if (t == '[') { while (*d == '[') d++; }
        if (*d == 'L') while (*d != ';') d++;
        d++;
    }
    if (!vm_call(jni_vm, m, args, n)) return 0;
    return args[0];
}
static int jf_callstatic(void *env, int cls, int mid, const int *jv) { return jni_call(0, mid, jv); }
static int jf_callmethod(void *env, int obj, int mid, const int *jv) { return jni_call(obj, mid, jv); }
static int jf_newstring(void *env, const char *s) { return s ? jni_ref(vm_new_string(jni_vm, s)) : 0; }
static int jf_strlen(void *env, int s) { return vm_string_len(jni_vm, s); }
static int jf_strutflen(void *env, int s)
{
    char *t = jstr(jni_vm, s);
    int n = t ? (int)strlen(t) : 0;
    free(t);
    return n;
}
static const char *jf_strchars(void *env, int s, char *iscopy)
{
    if (iscopy) *iscopy = 1;
    return jstr(jni_vm, s);
}
static void jf_relstrchars(void *env, int s, const char *p) { free((void *)p); }
static int jf_arraylen(void *env, int arr) { Obj *o = arr ? H(jni_vm, arr) : 0; return o ? o->len : 0; }
static int jni_newarray(const char *cls, int n)
{
    JClass *ac = vm_array_class(jni_vm, cls);
    return ac ? jni_ref(vm_new_array(jni_vm, ac, n)) : 0;
}
static int jf_newbytearray(void *env, int n) { return jni_newarray("[B", n); }
static int jf_newchararray(void *env, int n) { return jni_newarray("[C", n); }
static int jf_newshortarray(void *env, int n) { return jni_newarray("[S", n); }
static int jf_newintarray(void *env, int n) { return jni_newarray("[I", n); }
static int jf_newfloatarray(void *env, int n) { return jni_newarray("[F", n); }
static int jf_newboolarray(void *env, int n) { return jni_newarray("[Z", n); }
static int jf_newobjarray(void *env, int n, int cls, int init)
{
    JClass *c = jni_class_of(jni_vm, cls);
    char nm[120];
    int a, i;
    if (!c) return 0;
    sprintf(nm, c->name[0] == '[' ? "[%s" : "[L%s;", c->name);
    a = jni_newarray(nm, n);
    for (i = 0; a && i < n; i++) H(jni_vm, a)->d[i] = init;
    return a;
}
static int jf_getobjelem(void *env, int arr, int i) { Obj *o = H(jni_vm, arr); return o && i >= 0 && i < o->len ? jni_ref(o->d[i]) : 0; }
static void jf_setobjelem(void *env, int arr, int i, int v) { Obj *o = H(jni_vm, arr); if (o && i >= 0 && i < o->len) o->d[i] = v; }
/* primitive arrays are stored packed and never move: the elements are handed out in place */
static void *jf_arrelems(void *env, int arr, char *iscopy)
{
    Obj *o = arr ? H(jni_vm, arr) : 0;
    if (iscopy) *iscopy = 0;
    return o ? (void *)o->d : 0;
}
static void jf_relarrelems(void *env, int arr, void *p, int mode) { }
static int jni_esize(int arr)
{
    Obj *o = H(jni_vm, arr);
    int t = o ? o->cls->etype : 0;
    return t == 'B' || t == 'Z' ? 1 : t == 'C' || t == 'S' ? 2 : 4;
}
static void jf_getarrregion(void *env, int arr, int start, int len, void *buf)
{
    Obj *o = H(jni_vm, arr);
    int es = jni_esize(arr);
    if (!o || start < 0 || len < 0 || start + len > o->len) { vm_throw(jni_vm, "java/lang/ArrayIndexOutOfBoundsException", 0); return; }
    memcpy(buf, (char *)o->d + start * es, len * es);
}
static void jf_setarrregion(void *env, int arr, int start, int len, const void *buf)
{
    Obj *o = H(jni_vm, arr);
    int es = jni_esize(arr);
    if (!o || start < 0 || len < 0 || start + len > o->len) { vm_throw(jni_vm, "java/lang/ArrayIndexOutOfBoundsException", 0); return; }
    memcpy((char *)o->d + start * es, buf, len * es);
}
static JField *jni_field(int cls, const char *name, const char *sig, int stat)
{
    JClass *c = jni_class_of(jni_vm, cls);
    for (; c; c = c->super) {
        int i;
        for (i = 0; i < c->nfields; i++)
            if (!strcmp(c->fields[i].name, name) && !strcmp(c->fields[i].desc, sig) && !!(c->fields[i].flags & ACC_STATIC) == stat)
                return &c->fields[i];
    }
    return 0;
}
static int jf_getfid(void *env, int cls, const char *n, const char *s) { return (int)jni_field(cls, n, s, 0); }
static int jf_getsfid(void *env, int cls, const char *n, const char *s) { return (int)jni_field(cls, n, s, 1); }
static int jf_getfield(void *env, int obj, int fid)
{
    Obj *o = obj ? H(jni_vm, obj) : 0;
    JField *f = (JField *)fid;
    return o && f ? o->d[f->slot] : 0;
}
static void jf_setfield(void *env, int obj, int fid, int v)
{
    Obj *o = obj ? H(jni_vm, obj) : 0;
    JField *f = (JField *)fid;
    if (o && f) o->d[f->slot] = v;
}
static int jf_getsfield(void *env, int cls, int fid)
{
    JField *f = (JField *)fid;
    return f && f->owner ? f->owner->statics[f->slot] : 0;
}
static void jf_setsfield(void *env, int cls, int fid, int v)
{
    JField *f = (JField *)fid;
    if (f && f->owner) f->owner->statics[f->slot] = v;
}
static int jf_issame(void *env, int a, int b) { return a == b; }
static int jf_isinst(void *env, int obj, int cls)
{
    Obj *o = obj ? H(jni_vm, obj) : 0;
    JClass *c = jni_class_of(jni_vm, cls);
    return !obj || (o && c && vm_is_subclass(o->cls, c));
}
static void jni_init_table(void)
{
    static int done;
    int i;
    if (done) return;
    done = 1;
    jni_env_ptr = jni_table;
    for (i = 0; i < JNI_ENV_SLOTS; i++) jni_table[i] = 0;
    jni_table[4] = (void *)jf_version;
    jni_table[6] = (void *)jf_findclass;
    jni_table[14] = (void *)jf_thrownew;
    jni_table[15] = (void *)jf_exoccurred;
    jni_table[17] = (void *)jf_exclear;
    jni_table[21] = (void *)jf_idref;       /* NewGlobalRef: handles are stable; keep the object reachable from the caller */
    jni_table[22] = (void *)jf_delref;
    jni_table[23] = (void *)jf_delref;
    jni_table[24] = (void *)jf_issame;
    jni_table[25] = (void *)jf_idref;
    jni_table[31] = (void *)jf_objclass;
    jni_table[32] = (void *)jf_isinst;
    jni_table[33] = (void *)jf_getmid;
    jni_table[113] = (void *)jf_getmid;
    /* the real layout: Call<T>MethodA are 36, 39, 42, ...; the V and variadic forms are left empty */
    for (i = 34; i <= 63; i++) jni_table[i] = 0;
    for (i = 0; i < 10; i++) jni_table[36 + 3 * i] = (void *)jf_callmethod;
    for (i = 0; i < 10; i++) jni_table[116 + 3 * i] = (void *)jf_callstatic;
    jni_table[94] = (void *)jf_getfid;
    for (i = 95; i <= 103; i++) jni_table[i] = (void *)jf_getfield;
    for (i = 104; i <= 112; i++) jni_table[i] = (void *)jf_setfield;
    jni_table[144] = (void *)jf_getsfid;
    for (i = 145; i <= 153; i++) jni_table[i] = (void *)jf_getsfield;
    for (i = 154; i <= 162; i++) jni_table[i] = (void *)jf_setsfield;
    jni_table[164] = (void *)jf_strlen;
    jni_table[167] = (void *)jf_newstring;
    jni_table[168] = (void *)jf_strutflen;
    jni_table[169] = (void *)jf_strchars;
    jni_table[170] = (void *)jf_relstrchars;
    jni_table[171] = (void *)jf_arraylen;
    jni_table[172] = (void *)jf_newobjarray;
    jni_table[173] = (void *)jf_getobjelem;
    jni_table[174] = (void *)jf_setobjelem;
    jni_table[175] = (void *)jf_newboolarray;
    jni_table[176] = (void *)jf_newbytearray;
    jni_table[177] = (void *)jf_newchararray;
    jni_table[178] = (void *)jf_newshortarray;
    jni_table[179] = (void *)jf_newintarray;
    jni_table[181] = (void *)jf_newfloatarray;
    for (i = 183; i <= 190; i++) jni_table[i] = (void *)jf_arrelems;
    for (i = 191; i <= 198; i++) jni_table[i] = (void *)jf_relarrelems;
    for (i = 199; i <= 206; i++) jni_table[i] = (void *)jf_getarrregion;
    for (i = 207; i <= 214; i++) jni_table[i] = (void *)jf_setarrregion;
    jni_table[228] = (void *)jf_excheck;
}

/* ---------------------------------------------------------------- the trampoline for native methods */
static const char *jni_mangle(const char *s, char *out, int max)
{
    int n = 0;
    for (; *s && n < max - 8; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '/') out[n++] = '_';
        else if (c == '_') { out[n++] = '_'; out[n++] = '1'; }
        else if (c == ';') { out[n++] = '_'; out[n++] = '2'; }
        else if (c == '[') { out[n++] = '_'; out[n++] = '3'; }
        else if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) out[n++] = (char)c;
        else n += sprintf(out + n, "_0%04x", c);
    }
    out[n] = 0;
    return out;
}
static void *jni_find(const char *name)
{
    int i, k;
    for (i = 0; i < jni_nlibs; i++)
        for (k = 0; jni_libs[i][2 * k]; k++)
            if (!strcmp((const char *)jni_libs[i][2 * k], name)) return jni_libs[i][2 * k + 1];
    return 0;
}
static int jni_invoke(void *fn, const int *v, int n)
{
    int a[12], i;
    for (i = 0; i < 12; i++) a[i] = i < n ? v[i] : 0;
    return ((int (*)(int, int, int, int, int, int, int, int, int, int, int, int))fn)(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9], a[10], a[11]);
}
void vm_jni_trampoline(JVM *vm, int *a)
{
    JMethod *m = vm->frames[vm->nframes - 1].m;
    char cn[200], mn[120], full[360], sg[200];
    void *fn;
    int v[12], n = 0, i, r, pins;
    const char *d;
    jni_vm = vm;
    jni_init_table();
    jni_mangle(m->owner->name, cn, sizeof cn);
    jni_mangle(m->name, mn, sizeof mn);
    sprintf(full, "Java_%s_%s", cn, mn);
    fn = jni_find(full);
    if (!fn) {                              /* the long name: the argument types follow */
        char args[100];
        int k = 0;
        for (d = m->desc + 1; *d != ')' && k < 90; d++) args[k++] = *d;
        args[k] = 0;
        jni_mangle(args, sg, sizeof sg);
        strcat(full, "__");
        strcat(full, sg);
        fn = jni_find(full);
    }
    if (!fn) {
        sprintf(full, "%.150s.%.60s%.50s", m->owner->name, m->name, m->desc);
        vm_throw(vm, "java/lang/UnsatisfiedLinkError", full);
        return;
    }
    for (d = m->desc + 1; *d != ')'; d++)
        if (*d == 'J' || *d == 'D') {
            vm_throw(vm, "java/lang/UnsatisfiedLinkError", "long and double arguments are not supported by the native interface");
            return;
        }
    v[n++] = (int)&jni_env_ptr;
    v[n++] = (m->flags & ACC_STATIC) ? jni_ref(vm_class_mirror(vm, m->owner)) : a[0];
    for (i = (m->flags & ACC_STATIC) ? 0 : 1; i < m->nargs && n < 12; i++) v[n++] = a[i];
    pins = jni_pinned;
    jni_pinned = 0;
    for (d = m->desc + 1; *d != ')'; d++) ;
    r = jni_invoke(fn, v, n);
    vm_unpin(vm, jni_pinned);
    jni_pinned = pins;
    if (d[1] == 'V') return;
    if (d[1] == 'Z') r = r != 0;
    else if (d[1] == 'B') r = (signed char)r;
    else if (d[1] == 'C') r = r & 0xFFFF;
    else if (d[1] == 'S') r = (short)r;
    a[0] = r;
}
