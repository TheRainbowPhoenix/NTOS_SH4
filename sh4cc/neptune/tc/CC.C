/* CC.C: the build driver.  One program does the whole job so that CC, TC and TC32 behave the same way:
 *
 *   cc [-c] [-r] [-E errfile] [-I dir] name[.c | .prj]
 *
 *   NAME.PRJ   a project: one source file per line (# starts a comment); every file is compiled and all are linked
 *              into NAME.EXE (a C file's own name is used when there is no project)
 *   NAME.RC    a resource script next to the program: RC.EXE writes NAMERC.C, which is built and linked as well
 *   -c         compile only (also chosen for a module that has no main/WinMain: getopt.c, matherr.c ...)
 *   -r         run the program afterwards
 *   -E file    diagnostics of the failing tool go to this file (the IDEs show it)
 *
 * It only starts SH4CC.EXE, SHLINK.EXE and RC.EXE.  The kernel keeps 127 characters of a command line, so the
 * arguments of the compiler and the linker travel in a response file (@name).  Exit code: 0 ok, 1 a tool
 * failed (its message is in the -E file or on the screen), 2 usage, 3 not supported (C++, Java), 4 file problem. */
#include <stdio.h>
#include <string.h>
#include <process.h>

#define MAXSRC 24
#define NAMELEN 80

static char errfile[NAMELEN];
static int quiet;            /* with -E the IDE owns the screen: say nothing except in the file */
static char note[120];       /* a remark for the IDE when the build worked */

/* say something in the -E file (when given) and on the screen */
static void report(char *text)
{
    FILE *f;
    if (!quiet)
        printf("%s\n", text);
    if (errfile[0]) {
        f = fopen(errfile, "wb");
        if (f) {
            fputs("cc: ", f);
            fputs(text, f);
            fputs("\n", f);
            fclose(f);
        }
    }
}

/* run a tool with its arguments in a response file; first is an optional @file for the tool before the rest */
static int run_rsp(char *exe, char *name, char *first, char **w, int n)
{
    char *argv[4];
    char *rsp = "CC$$$.RSP";
    FILE *f;
    int i, status;
    f = fopen(rsp, "wb");
    if (!f) {
        report("cannot create CC$$$.RSP (disk full or read-only?)");
        return 1;
    }
    for (i = 0; i < n; i++) {
        fputc('"', f);
        fputs(w[i], f);
        fputs("\"\n", f);
    }
    if (errfile[0]) {
        fputs("-E\n\"", f);
        fputs(errfile, f);
        fputs("\"\n", f);
    }
    fclose(f);
    i = 0;
    argv[i++] = name;
    if (first)
        argv[i++] = first;
    argv[i++] = "@CC$$$.RSP";
    argv[i] = 0;
    status = spawnv(P_WAIT, exe, argv);
    remove(rsp);
    if (status < 0) {
        report("could not start the tool (out of memory or disk space?)");
        return 1;
    }
    return status;
}

/* success: leave a remark for the IDE (or nothing) */
static void done_ok(void)
{
    FILE *f;
    if (!errfile[0])
        return;
    remove(errfile);
    if (note[0]) {
        f = fopen(errfile, "wb");
        if (f) {
            fputs("cc: ", f);
            fputs(note, f);
            fputs("\n", f);
            fclose(f);
        }
    }
}
static int ends_with(char *s, char *ext)
{
    int a = strlen(s), b = strlen(ext), i;
    if (a < b)
        return 0;
    for (i = 0; i < b; i++) {
        char c = s[a - b + i];
        if (c >= 'a' && c <= 'z')
            c -= 32;
        if (c != ext[i])
            return 0;
    }
    return 1;
}

/* does the file define main() or WinMain()?  windows.h or WinMain make it a GUI program */
static void scan_source(char *file, int *has_main, int *gui)
{
    char line[200];
    char *p;
    FILE *f = fopen(file, "r");
    if (!f)
        return;
    while (fgets(line, sizeof line, f)) {
        if (strstr(line, "windows.h"))
            *gui = 1;
        if (strstr(line, "WinMain")) {
            *gui = 1;
            *has_main = 1;
        }
        for (p = strstr(line, "main"); p; p = strstr(p + 1, "main")) {
            char *q = p + 4;
            while (*q == ' ' || *q == '\t')
                q++;
            if (*q == '(' && (p == line || !(p[-1] == '_' || (p[-1] >= '0' && p[-1] <= '9') ||
                                             (p[-1] >= 'a' && p[-1] <= 'z') || (p[-1] >= 'A' && p[-1] <= 'Z'))))
                *has_main = 1;
        }
    }
    fclose(f);
}

/* the project file: one name per line, relative to the project's directory */
static int read_project(char *prj, char names[][NAMELEN])
{
    char line[200], dir[NAMELEN];
    char *s, *e;
    FILE *f = fopen(prj, "r");
    int n = 0;
    if (!f)
        return -1;
    strcpy(dir, prj);
    s = strrchr(dir, '\\');
    if (s)
        s[1] = 0;
    else
        dir[0] = 0;
    while (fgets(line, sizeof line, f)) {
        s = line;
        while (*s == ' ' || *s == '\t')
            s++;
        if (*s == '#' || *s == ';' || *s == '\r' || *s == '\n' || *s == 0 || *s == 0x1a)
            continue;
        for (e = s; *e && *e != '\r' && *e != '\n' && *e != ' ' && *e != '\t' && *e != '#'; e++)
            ;
        *e = 0;
        if (n >= MAXSRC) {
            fclose(f);
            report("project has too many files (limit 24)");
            return -2;
        }
        if (strlen(dir) + strlen(s) >= NAMELEN) {
            fclose(f);
            report("a file name in the project is too long");
            return -2;
        }
        strcpy(names[n], dir);
        if (s[0] == '\\' || (s[0] && s[1] == ':'))
            strcpy(names[n], s);
        else
            strcat(names[n], s);
        n++;
    }
    fclose(f);
    return n;
}

static void set_ext(char *dst, char *src, char *ext)
{
    char *dot;
    strcpy(dst, src);
    dot = strrchr(dst, '.');
    if (!dot || strchr(dot, '\\'))
        dot = dst + strlen(dst);
    strcpy(dot, ext);
}

/* resource script names: 8.3, the first six letters of the program name, then RC (WINHELLO -> WINHERC.C) */
static void rc_name(char *dst, char *src, char *ext)
{
    char *slash, *base, *dot;
    strcpy(dst, src);
    slash = strrchr(dst, '\\');
    base = slash ? slash + 1 : dst;
    dot = strrchr(base, '.');
    if (!dot)
        dot = base + strlen(base);
    if (dot - base > 6)
        dot = base + 6;
    *dot = 0;
    strcat(dst, "RC");
    strcat(dst, ext);
}

int main(int argc, char **argv)
{
    char names[MAXSRC][NAMELEN];
    char objs[MAXSRC][NAMELEN];
    char *w[MAXSRC + 8];
    char name[NAMELEN], program[NAMELEN], prj[NAMELEN];
    char rcsrc[NAMELEN], rcc[NAMELEN], rcobj[NAMELEN], *rca[8];
    char *incs[4];
    FILE *f;
    int i, n, nsrc, nw, status, run = 0, compile_only = 0, ninc = 0;
    int has_main = 0, gui = 0, has_rc = 0;
    name[0] = 0;
    errfile[0] = 0;
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-r"))
            run = 1;
        else if (!strcmp(argv[i], "-c"))
            compile_only = 1;
        else if (!strcmp(argv[i], "-E") && i + 1 < argc) {
            if (strlen(argv[i + 1]) < NAMELEN) {
                strcpy(errfile, argv[i + 1]);
                quiet = 1;
            }
            i++;
        } else if (!strcmp(argv[i], "-I") && i + 1 < argc && ninc < 2) {
            incs[ninc++] = "-I";
            incs[ninc++] = argv[++i];
        } else if (strlen(argv[i]) < NAMELEN - 8)
            strcpy(name, argv[i]);
    }
    if (!name[0]) {
        printf("usage: cc [-c] [-r] [-E errfile] [-I dir] name[.c|.prj]\n");
        return 2;
    }
    /* what was asked for: a project, or one source file */
    nsrc = 0;
    prj[0] = 0;
    if (ends_with(name, ".PRJ")) {
        strcpy(prj, name);
    } else {
        /* NAME.PRJ next to NAME (or NAME.C) names the whole program */
        set_ext(prj, name, ".prj");
        f = fopen(prj, "r");
        if (f)
            fclose(f);
        else
            prj[0] = 0;
        if (!strrchr(name, '.') || strchr(strrchr(name, '.'), '\\'))
            strcat(name, ".c");
    }
    if (prj[0]) {
        nsrc = read_project(prj, names);
        if (nsrc == -1) {
            report("cannot open the project file");
            return 4;
        }
        if (nsrc < 0)
            return 4;
        if (nsrc == 0) {
            report("the project lists no source files");
            return 4;
        }
        set_ext(program, prj, ".exe");
    } else {
        strcpy(names[0], name);
        nsrc = 1;
        set_ext(program, name, ".exe");
    }
    for (i = 0; i < nsrc; i++) {
        if (ends_with(names[i], ".CPP") || ends_with(names[i], ".CXX") || ends_with(names[i], ".CC") ||
            ends_with(names[i], ".HPP")) {
            report("C++ source: the C++ front end (sh4cpp) is not on the device yet; compile it on the PC");
            return 3;
        }
        if (ends_with(names[i], ".JAVA")) {
            report("Java source: SH4JC runs on the PC (sh4jc) and is not on the device yet");
            return 3;
        }
        f = fopen(names[i], "r");
        if (!f) {
            char text[NAMELEN + 24];
            sprintf(text, "cannot open %s", names[i]);
            report(text);
            return 4;
        }
        fclose(f);
        scan_source(names[i], &has_main, &gui);
        set_ext(objs[i], names[i], ".obj");
    }
    if (!has_main && !compile_only) {
        compile_only = 1;
        if (!quiet)
            printf("no main() in the source: compiling a module, not linking\n");
        strcpy(note, "no main(): compiled as a module, not linked");
    }
    /* a resource script next to the program */
    set_ext(rcsrc, prj[0] ? prj : names[0], ".rc");
    f = fopen(rcsrc, "rb");
    if (f && !compile_only) {
        fclose(f);
        has_rc = 1;
        rc_name(rcc, prj[0] ? prj : names[0], ".c");
        rc_name(rcobj, prj[0] ? prj : names[0], ".obj");
        rca[0] = "rc";
        rca[1] = rcsrc;
        rca[2] = "-o";
        rca[3] = rcc;
        rca[4] = rca[5] = rca[6] = 0;
        if (errfile[0]) {
            rca[4] = "-E";
            rca[5] = errfile;
        }
        status = spawnv(P_WAIT, "\\TC\\BIN\\RC.EXE", rca);
        if (status != 0) {
            report("the resource compiler failed (see the messages above)");
            return 1;
        }
        w[0] = rcc;
        w[1] = "-o";
        w[2] = rcobj;
        status = run_rsp("\\TC\\BIN\\SH4CC.EXE", "sh4cc", 0, w, 3);
        if (status != 0)
            return 1;
    } else if (f)
        fclose(f);
    /* compile every source */
    for (i = 0; i < nsrc; i++) {
        nw = 0;
        w[nw++] = names[i];
        w[nw++] = "-o";
        w[nw++] = objs[i];
        for (n = 0; n < ninc; n++)
            w[nw++] = incs[n];
        status = run_rsp("\\TC\\BIN\\SH4CC.EXE", "sh4cc", 0, w, nw);
        if (status != 0)
            return 1;
    }
    if (compile_only) {
        if (!quiet)
            printf("%s: compiled\n", names[0]);
        done_ok();
        return 0;
    }
    nw = 0;
    w[nw++] = "-o";
    w[nw++] = program;
    for (i = 0; i < nsrc; i++)
        w[nw++] = objs[i];
    if (has_rc)
        w[nw++] = rcobj;
    status = run_rsp("\\TC\\BIN\\SHLINK.EXE", "shlink", gui ? "@\\TC\\LIB\\WINRT.RSP" : "@\\TC\\LIB\\NTRT.RSP", w, nw);
    if (status != 0)
        return 1;
    if (!quiet)
        printf("%s: %s built\n", prj[0] ? prj : names[0], program);
    done_ok();
    if (run) {
        char *args[2];
        args[0] = program;
        args[1] = 0;
        return spawnv(P_WAIT, program, args);
    }
    return 0;
}
