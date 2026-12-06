/* jfile.c (included by jlib.c): java.io.OutputStream / InputStream bases, System.in, and the file natives of java.lang.Jvm
 * (FileInputStream, FileOutputStream, File are Java source in java/lib). */
#if (defined(__linux__) || defined(_WIN32)) && !defined(__sh__)
#define J_POSIX 1
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef _WIN32
#include <direct.h>
#endif
#else
#include <dir.h>
#endif

/* ---- OutputStream: write(int) is abstract, the array forms call it ---- */
static int j_call_virtual(JVM *vm, int obj, const char *name, const char *desc, int *args, int nargs)
{
    JMethod *m = vm_find_method(OBJ(obj)->cls, name, desc);
    if (!m) { vm_throw(vm, "java/lang/AbstractMethodError", name); return 0; }
    args[0] = obj;
    return vm_call(vm, m, args, nargs);
}
static void n_os_init(JVM *vm, int *a) { }
static void n_os_noop(JVM *vm, int *a) { }
static void os_write_range(JVM *vm, int self, int arr, int off, int len)
{
    Obj *o = OBJ(arr);
    int i, args[4];
    if (!o) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    if (off < 0 || len < 0 || off + len > o->len) { vm_throw(vm, "java/lang/IndexOutOfBoundsException", 0); return; }
    for (i = 0; i < len; i++) {
        args[1] = ((signed char *)OBJ(arr)->d)[off + i];
        if (!j_call_virtual(vm, self, "write", "(I)V", args, 2)) return;
    }
}
static void n_os_write_b(JVM *vm, int *a) { Obj *o = OBJ(a[1]); os_write_range(vm, a[0], a[1], 0, o ? o->len : 0); }
static void n_os_write_bii(JVM *vm, int *a) { os_write_range(vm, a[0], a[1], a[2], a[3]); }
static void n_ps_write_bii(JVM *vm, int *a)
{
    Obj *o = OBJ(a[1]);
    if (!o) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    if (a[2] < 0 || a[3] < 0 || a[2] + a[3] > o->len) { vm_throw(vm, "java/lang/IndexOutOfBoundsException", 0); return; }
    vm_out(vm, ps_fd(vm, a[0]), (const char *)o->d + a[2], a[3]);
}
static void n_ps_write_b(JVM *vm, int *a) { Obj *o = OBJ(a[1]); if (!o) { vm_throw(vm, "java/lang/NullPointerException", 0); return; } vm_out(vm, ps_fd(vm, a[0]), (const char *)o->d, o->len); }

/* ---- InputStream: read() is abstract ---- */
static void is_read_range(JVM *vm, int *a, int arr, int off, int len)
{
    Obj *o = OBJ(arr);
    int i, args[4], self = a[0];
    if (!o) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    if (off < 0 || len < 0 || off + len > o->len) { vm_throw(vm, "java/lang/IndexOutOfBoundsException", 0); return; }
    if (len == 0) { a[0] = 0; return; }
    for (i = 0; i < len; i++) {
        if (!j_call_virtual(vm, self, "read", "()I", args, 1)) return;
        if (args[0] < 0) break;
        ((signed char *)OBJ(arr)->d)[off + i] = (signed char)args[0];
    }
    a[0] = (i == 0) ? -1 : i;
}
static void n_is_read_b(JVM *vm, int *a) { Obj *o = OBJ(a[1]); is_read_range(vm, a, a[1], 0, o ? o->len : 0); }
static void n_is_read_bii(JVM *vm, int *a) { is_read_range(vm, a, a[1], a[2], a[3]); }
static void n_is_available(JVM *vm, int *a) { a[0] = 0; }
static void n_is_skip(JVM *vm, int *a)         /* skip(J)J */
{
    int args[4], k = 0, self = a[0], n = a[2];
    while (k < n) {
        if (!j_call_virtual(vm, self, "read", "()I", args, 1)) return;
        if (args[0] < 0) break;
        k++;
    }
    a[0] = 0; a[1] = k;
}
/* System.in: the process's standard input; a read returns at most one line */
static void n_stdin_read(JVM *vm, int *a) { int c; vm_flush(vm); c = fgetc(stdin); a[0] = c < 0 ? -1 : (c & 255); }
static void n_stdin_read_bii(JVM *vm, int *a)
{
    Obj *o = OBJ(a[1]);
    int off = a[2], len = a[3], n = 0, c;
    if (!o) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    if (off < 0 || len < 0 || off + len > o->len) { vm_throw(vm, "java/lang/IndexOutOfBoundsException", 0); return; }
    vm_flush(vm);
    while (n < len) {
        c = fgetc(stdin);
        if (c < 0) break;
        ((signed char *)OBJ(a[1])->d)[off + n++] = (signed char)c;
        if (c == '\n') break;
    }
    a[0] = n == 0 && len > 0 ? -1 : n;
}

/* ---- java.lang.Jvm: files.  fd 0..2 are the standard streams; others index fdtab ---- */
#define J_MAXFD 40
static FILE *j_fdtab[J_MAXFD];
static int j_path(JVM *vm, int s, char *buf, int cap)
{
    int k;
    if (!OBJ(s)) { vm_throw(vm, "java/lang/NullPointerException", 0); return 0; }
    k = vm_string_utf8(vm, s, buf, cap - 1);
    buf[k] = 0;
#ifdef J_POSIX
    { int i; for (i = 0; i < k; i++) if (buf[i] == '\\') buf[i] = '/'; }   /* Path uses DOS separators */
#endif
    return 1;
}
static void n_jvm_open(JVM *vm, int *a)           /* open(String, int mode 0 read, 1 write, 2 append) -> fd or -1 */
{
    char p[300];
    int i, mode = a[1];
    FILE *f;
    if (!j_path(vm, a[0], p, sizeof p)) return;
    for (i = 3; i < J_MAXFD; i++) if (!j_fdtab[i]) break;
    if (i >= J_MAXFD) { a[0] = -1; return; }
    f = fopen(p, mode == 0 ? "rb" : (mode == 1 ? "wb" : "ab"));
    if (!f) { a[0] = -1; return; }
    j_fdtab[i] = f;
    a[0] = i;
}
static FILE *j_fd(int fd) { return fd == 0 ? stdin : (fd >= 3 && fd < J_MAXFD ? j_fdtab[fd] : 0); }
static void n_jvm_read(JVM *vm, int *a)           /* read(int fd, byte[] b, int off, int len) -> count, -1 at the end */
{
    Obj *o = OBJ(a[1]);
    FILE *f = j_fd(a[0]);
    int n;
    if (!o) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    if (!f) { vm_throw(vm, "java/io/IOException", "Stream Closed"); return; }
    if (a[2] < 0 || a[3] < 0 || a[2] + a[3] > o->len) { vm_throw(vm, "java/lang/IndexOutOfBoundsException", 0); return; }
    if (a[3] == 0) { a[0] = 0; return; }
    n = (int)fread((char *)o->d + a[2], 1, a[3], f);
    a[0] = n > 0 ? n : -1;
}
static void n_jvm_write(JVM *vm, int *a)          /* write(int fd, byte[] b, int off, int len) */
{
    Obj *o = OBJ(a[1]);
    if (!o) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    if (a[2] < 0 || a[3] < 0 || a[2] + a[3] > o->len) { vm_throw(vm, "java/lang/IndexOutOfBoundsException", 0); return; }
    if (a[0] == 1 || a[0] == 2) { vm_out(vm, a[0], (const char *)o->d + a[2], a[3]); return; }
    {
        FILE *f = j_fd(a[0]);
        if (!f) { vm_throw(vm, "java/io/IOException", "Stream Closed"); return; }
        if ((int)fwrite((char *)o->d + a[2], 1, a[3], f) != a[3]) vm_throw(vm, "java/io/IOException", "write failed");
    }
}
static void n_jvm_close(JVM *vm, int *a)
{
    FILE *f = a[0] >= 3 && a[0] < J_MAXFD ? j_fdtab[a[0]] : 0;
    if (f) { fclose(f); j_fdtab[a[0]] = 0; }
}
static void n_jvm_flush(JVM *vm, int *a) { FILE *f = j_fd(a[0]); if (f) fflush(f); else vm_flush(vm); }
/* kind(String) -> 0 missing, 1 file, 2 directory */
static int j_kind(const char *p, long *size)
{
    if (size) *size = 0;
#ifdef J_POSIX
    {
        struct stat st;
        if (stat(p, &st)) return 0;
        if (size) *size = (long)st.st_size;
        return S_ISDIR(st.st_mode) ? 2 : 1;
    }
#else
    {
        struct ffblk f;
        char q[320];
        int n = (int)strlen(p);
        if (n == 0) return 0;
        if (n <= 3 && p[n - 1] == '\\') return 2;                 /* a root */
        if (findfirst(p, &f, 0x16) != 0) return 0;
        if (size) *size = f.ff_fsize;
        (void)q;
        return (f.ff_attrib & 0x10) ? 2 : 1;
    }
#endif
}
static void n_jvm_kind(JVM *vm, int *a) { char p[300]; if (!j_path(vm, a[0], p, sizeof p)) return; a[0] = j_kind(p, 0); }
static void n_jvm_length(JVM *vm, int *a)         /* length(String) -> long */
{
    char p[300]; long sz; int k;
    if (!j_path(vm, a[0], p, sizeof p)) return;
    k = j_kind(p, &sz);
    a[0] = 0; a[1] = k == 1 ? (int)sz : 0;
}
static void n_jvm_delete(JVM *vm, int *a)
{
    char p[300]; int k;
    if (!j_path(vm, a[0], p, sizeof p)) return;
    k = j_kind(p, 0);
    if (k == 2) {
#ifdef J_POSIX
        a[0] = rmdir(p) == 0;
#else
        a[0] = rmdir(p) == 0;
#endif
    } else if (k == 1) a[0] = remove(p) == 0; else a[0] = 0;
}
static void n_jvm_mkdir(JVM *vm, int *a)
{
    char p[300];
    if (!j_path(vm, a[0], p, sizeof p)) return;
#ifdef _WIN32
    a[0] = _mkdir(p) == 0;
#elif defined(J_POSIX)
    a[0] = mkdir(p, 0777) == 0;
#else
    a[0] = mkdir(p) == 0;
#endif
}
static void n_jvm_rename(JVM *vm, int *a)
{
    char p[300], q[300];
    if (!j_path(vm, a[0], p, sizeof p) || !j_path(vm, a[1], q, sizeof q)) return;
    a[0] = rename(p, q) == 0;
}
/* list(String dir) -> String[] of the names, or null */
static void n_jvm_list(JVM *vm, int *a)
{
    char p[300];
    char **names = 0;
    int n = 0, cap = 0, i, arr;
    if (!j_path(vm, a[0], p, sizeof p)) return;
    if (j_kind(p, 0) != 2) { a[0] = 0; return; }
#ifdef J_POSIX
    {
        DIR *d = opendir(p);
        struct dirent *e;
        if (!d) { a[0] = 0; return; }
        while ((e = readdir(d)) != 0) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            if (n == cap) { cap = cap ? cap * 2 : 16; names = (char **)realloc(names, cap * sizeof(char *)); }
            names[n++] = jstrdup(e->d_name);
        }
        closedir(d);
    }
#else
    {
        struct ffblk f;
        char pat[330];
        int l = (int)strlen(p), r;
        strcpy(pat, p);
        if (l && pat[l - 1] != '\\' && pat[l - 1] != '/') strcat(pat, "\\");
        strcat(pat, "*.*");
        for (r = findfirst(pat, &f, 0x16); r == 0; r = findnext(&f)) {
            if (!strcmp(f.ff_name, ".") || !strcmp(f.ff_name, "..")) continue;
            if (n == cap) { cap = cap ? cap * 2 : 16; names = (char **)realloc(names, cap * sizeof(char *)); }
            names[n] = (char *)malloc(strlen(f.ff_name) + 1);
            strcpy(names[n++], f.ff_name);
        }
    }
#endif
    arr = vm_new_array(vm, vm_array_class(vm, "[Ljava/lang/String;"), n);
    if (!arr) { for (i = 0; i < n; i++) free(names[i]); free(names); return; }
    vm_pin(vm, arr);
    for (i = 0; i < n; i++) {
        int s = vm_new_string(vm, names[i]);
        if (!s) { vm_unpin(vm, 1); return; }
        ((int *)OBJ(arr)->d)[i] = s;
    }
    vm_unpin(vm, 1);
    for (i = 0; i < n; i++) free(names[i]);
    free(names);
    a[0] = arr;
}
static void n_jvm_cwd(JVM *vm, int *a)
{
    char b[300];
#ifdef J_POSIX
    if (!getcwd(b, sizeof b)) strcpy(b, ".");
#else
    if (!getcwd(b, sizeof b - 1)) strcpy(b, "C:\\");
#endif
    a[0] = vm_new_string(vm, b);
}
static NativeFn lookup4(const char *cls, const char *name, const char *desc);
NativeFn vm_lookup_native(const char *cls, const char *name, const char *desc)
{
    if (!strcmp(cls, "java/lang/Jvm")) {
        if (!strcmp(name, "newArrayLike")) return n_sys_newlike;
        if (!strcmp(name, "open")) return n_jvm_open;
        if (!strcmp(name, "read")) return n_jvm_read;
        if (!strcmp(name, "write")) return n_jvm_write;
        if (!strcmp(name, "close")) return n_jvm_close;
        if (!strcmp(name, "flush")) return n_jvm_flush;
        if (!strcmp(name, "kind")) return n_jvm_kind;
        if (!strcmp(name, "length")) return n_jvm_length;
        if (!strcmp(name, "delete")) return n_jvm_delete;
        if (!strcmp(name, "mkdir")) return n_jvm_mkdir;
        if (!strcmp(name, "rename")) return n_jvm_rename;
        if (!strcmp(name, "list")) return n_jvm_list;
        if (!strcmp(name, "cwd")) return n_jvm_cwd;
    }
    return lookup4(cls, name, desc);
}
