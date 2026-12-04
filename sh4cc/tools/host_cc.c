/* Relocatable PC driver for the Neptune SH4 cross-toolchain.
 * CC builds SH4 PE, not a PC program. SH4CXX emits an SH ELF object.
 * The native Neptune TC editor is deliberately not a PC executable. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#include <process.h>
#define EXT ".exe"
#define SEP '\\'
#else
#include <unistd.h>
#include <sys/wait.h>
#define EXT ""
#define SEP '/'
#endif

#define CAP 4096
#define MAXARGS 128
static char root[CAP], bin[CAP], inc[CAP], lib[CAP];
static char obj[CAP], out[CAP], tmp[CAP], rsp[CAP], exe[CAP];
static char objects[64][CAP];
static int count;
static char *args[MAXARGS];

static void die(const char *msg) { fprintf(stderr, "cc: %s\n", msg); exit(2); }
static void join(char *outpath, const char *dir, const char *leaf) {
    if (snprintf(outpath, CAP, "%s/%s", dir, leaf) >= CAP) die("path too long");
}
static char *lastsep(char *s) {
    char *a = strrchr(s, '/'), *b = strrchr(s, '\\');
    return !a ? b : (!b || a > b ? a : b);
}
static void suffix(char *dest, const char *src, const char *ext) {
    if (strlen(src) >= CAP - 16) die("path too long");
    strcpy(dest, src);
    char *slash = lastsep(dest), *dot = strrchr(dest, '.');
    if (dot && (!slash || dot > slash)) *dot = 0;
    strcat(dest, ext);
}
static void init(void) {
#ifdef _WIN32
    DWORD n = GetModuleFileNameA(NULL, root, CAP);
    if (!n || n >= CAP) die("cannot locate driver");
#else
    ssize_t n = readlink("/proc/self/exe", root, CAP-1);
    if (n <= 0 || n >= CAP-1) die("cannot locate driver");
    root[n] = 0;
#endif
    char *s = lastsep(root); if (!s) die("cannot locate BIN"); *s = 0;
    strcpy(bin, root);
    s = lastsep(root); if (!s) die("cannot locate TC"); *s = 0;
    join(inc, root, "INCLUDE"); join(lib, root, "LIB");
}
static void add(char *s) {
    if (count >= MAXARGS-1) die("too many arguments");
    args[count++] = s; args[count] = NULL;
}
static void start(const char *tool) { count = 0; join(exe, bin, tool); add(exe); }

#ifdef _WIN32
/* _spawnv assembles a command line; quote every argument using CRT rules. */
static char *quote(const char *s) {
    char *r = malloc(2*strlen(s)+3), *p = r;
    if (!r) die("out of memory");
    *p++ = '"';
    while (*s) {
        size_t n = 0;
        while (*s == '\\') { n++; s++; }
        if (*s == '"' || !*s) n *= 2;
        while (n--) *p++ = '\\';
        if (*s == '"') *p++ = '\\';
        if (*s) *p++ = *s++;
    }
    *p++ = '"'; *p = 0; return r;
}
#endif
static void run(void) {
    int status;
#ifdef _WIN32
    const char *quoted[MAXARGS];
    for (int i=0;i<count;i++) quoted[i] = quote(args[i]);
    quoted[count] = NULL;
    status = (int)_spawnv(_P_WAIT, exe, quoted);
    for (int i=0;i<count;i++) free((void*)quoted[i]);
#else
    pid_t pid = fork();
    if (pid < 0) die("fork failed");
    if (!pid) { execv(exe, args); perror(exe); _exit(127); }
    if (waitpid(pid, &status, 0) != pid) die("wait failed");
    status = WIFEXITED(status) ? WEXITSTATUS(status) : 1;
#endif
    if (status) { fprintf(stderr, "%s failed (%d)\n", exe, status); exit(status < 0 ? 1 : status); }
}

#ifndef SH4CXX
static int gui(const char *src) {
    char line[1024]; FILE *f = fopen(src, "r");
    if (!f) die("cannot read source");
    while (fgets(line, sizeof line, f))
        if (strstr(line,"WinMain") || strstr(line,"windows.h")) { fclose(f); return 1; }
    fclose(f); return 0;
}
static void libraries(const char *name) {
    char line[CAP]; int n=0;
    join(rsp, lib, name);
    FILE *f=fopen(rsp,"r"); if (!f) die("cannot open runtime response file");
    while (fgets(line,sizeof line,f)) {
        line[strcspn(line,"\r\n")]=0;
        if (strncmp(line,"-l ",3)) continue;
        char *leaf=lastsep(line);
        leaf=leaf?leaf+1:line+3;
        if (n>=64) die("too many runtime objects");
        join(objects[n],lib,leaf); add("-l"); add(objects[n++]);
    }
    fclose(f);
    if (!n) die("runtime response contains no objects");
}
#endif
int main(int argc, char **argv) {
    char *source=NULL, *output=NULL, *opts[64]; int no=0;
    init();
    for (int i=1;i<argc;i++) {
        if (!strcmp(argv[i],"-o") && i+1<argc) output=argv[++i];
        else if ((!strcmp(argv[i],"-I") || !strcmp(argv[i],"-D")) && i+1<argc && no<62) {
            opts[no++]=argv[i]; opts[no++]=argv[++i];
        } else if ((!strncmp(argv[i],"-I",2) || !strncmp(argv[i],"-D",2)) && no<64) opts[no++]=argv[i];
        else if (!source && argv[i][0]!='-') source=argv[i];
        else die("usage: cc [-I dir] [-Dname] source.c [-o output.exe]; sh4cxx emits .obj");
    }
    if (!source) die("source required");
#ifdef SH4CXX
    suffix(obj, source, ".obj"); suffix(tmp, source, ".sh4cxx.tmp.c");
    start("sh4cpp" EXT); add("-I"); add(inc);
    for(int i=0;i<no;i++) add(opts[i]);
    add(source); add("-o"); add(tmp); run();
    start("sh4cc" EXT); add("-I"); add(inc);
    for(int i=0;i<no;i++) add(opts[i]);
    add(tmp); add("-o"); add(output?output:obj); run(); remove(tmp);
#else
    suffix(obj,source,".obj"); suffix(out,source,".exe");
    start("sh4cc" EXT); add("-I"); add(inc);
    for(int i=0;i<no;i++) add(opts[i]);
    add(source); add("-o"); add(obj); run();
    start("shlink" EXT); add("-f"); add("exe"); add("-e"); add("_ntos_entry");
    libraries(gui(source)?"WINRT.RSP":"NTRT.RSP");
    add("-o"); add(output?output:out); add(obj); run();
#endif
    return 0;
}
