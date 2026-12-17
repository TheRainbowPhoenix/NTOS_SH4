/* CC.C: the build driver.  One program does the whole job so that CC, TC and TC32 behave the same way:
 *
 *   cc [-c] [-r] [-E errfile] [-I dir] name[.c | .java | .prj]
 *
 *   NAME.PRJ   a project: one source file per line (# starts a comment); every file is compiled and all are linked
 *              into NAME.EXE (a C file's own name is used when there is no project)
 *   NAME.RC    a resource script next to the program: RC.EXE writes NAMERC.C, which is built and linked as well
 *   NAME.CPP   C++ (the Borland-era subset of sh4cpp): SH4CPP.EXE lowers it to C, then SH4CC; IOSTREAM.OBJ is linked
 *   NAME.JAVA  Java source (or a .PRJ listing only .java files): SH4JC.EXE compiles it to .class files next to the
 *              source; -r runs the class that has main() with JAVA.EXE.  -I dir becomes the class path
 *   -O file    Java: the program's output goes to this file (the Win32 IDE shows it in a window)
 *   -c         compile only (also chosen for a module that has no main/WinMain: getopt.c, matherr.c ...)
 *   -r         run the program afterwards (-R: Java only, run without compiling first)
 *   -E file    diagnostics of the failing tool go to this file (the IDEs show it)
 *
 * It only starts SH4CC.EXE, SHLINK.EXE and RC.EXE.  The kernel keeps 127 characters of a command line, so the
 * arguments of the compiler and the linker travel in a response file (@name).  Exit code: 0 ok, 1 a tool
 * failed (its message is in the -E file or on the screen), 2 usage, 3 not supported, 4 file problem. */
#include <stdio.h>
#include <string.h>
#include <process.h>
#include <dir.h>

extern int sys_spawn_status;
extern int sys_free_kib(void);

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
        {
            char why[100];
            if (status != -1 || sys_spawn_status >= 0)
                sprintf(why, "%s exited with status %08X (%d KiB free)", exe, status, sys_free_kib());
            else if ((unsigned)sys_spawn_status == 0xC0000034u || (unsigned)sys_spawn_status == 0xC000003Au)
                sprintf(why, "%s not found (looked in C:\\TC\\BIN, H:\\, H:\\TC\\BIN, H:\\Neptune)", exe);
            else
                sprintf(why, "could not start %s (status %08X, %d KiB free)", exe, sys_spawn_status, sys_free_kib());
            report(why);
        }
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

static int is_cpp(char *s)
{
    return ends_with(s, ".CPP") || ends_with(s, ".CXX") || ends_with(s, ".CC");
}

/* does the file define main() or WinMain()?  windows.h or WinMain make it a GUI program */
static int need_compat;                   /* windowsx.h, commdlg.h or shellapi.h: link the Win16 / common dialog layer (COMPAT.OBJ) */
static int need_psheet;                   /* prsht.h: property sheets and wizards (PSHEET.OBJ) */
static int need_cc;                       /* a source includes commctrl.h: link the common controls (COMMCTL.OBJ) */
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
        if (strstr(line, "commctrl.h"))
            need_cc = 1;
        if (strstr(line, "prsht.h")) {
            need_psheet = need_cc = 1;
            *gui = 1;
        }
        if (strstr(line, "windowsx.h") || strstr(line, "commdlg.h") || strstr(line, "shellapi.h")) {
            need_compat = 1;
            *gui = 1;
        }
        if (strstr(line, "Arc(") || strstr(line, "CheckRadioButton") || strstr(line, "MulDiv") || strstr(line, "GetModuleFileName") || strstr(line, "Pie(") || strstr(line, "Chord(") || strstr(line, "DefDlgProc") || strstr(line, "DefMDIChildProc") || strstr(line, "GetFileVersionInfo") || strstr(line, "SendDlgItemMessage") || strstr(line, "SetDlgItemText") || strstr(line, "GetDlgItemText")) {
            need_compat = 1;               /* Win16-era dialog helpers live in COMPAT.OBJ */
            *gui = 1;
        }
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


/* Java: the package and whether the file has a main method */
static void scan_java(char *file, int *has_main, char *pkg)
{
    char line[200];
    char *p, *e;
    FILE *f = fopen(file, "r");
    if (!f)
        return;
    while (fgets(line, sizeof line, f)) {
        p = line;
        while (*p == ' ' || *p == '\t')
            p++;
        if (!pkg[0] && !strncmp(p, "package ", 8)) {
            p += 8;
            while (*p == ' ')
                p++;
            for (e = p; *e && *e != ';' && *e != ' ' && *e != '\r' && *e != '\n'; e++)
                ;
            if (e - p < 60) {
                *e = 0;
                strcpy(pkg, p);
            }
        }
        if (strstr(line, "void main") || strstr(line, "main(String"))
            *has_main = 1;
    }
    fclose(f);
}

/* build (and with -r run) Java sources: SH4JC.EXE writes the .class files, JAVA.EXE runs one */
static char outfile[NAMELEN];   /* -O file: the Java program's output goes there */
static int java_build(char names[][NAMELEN], int nsrc, int run, char *cpdir, int runonly)
{
    char outdir[NAMELEN], mainc[NAMELEN], pkg[64], base[NAMELEN];
    char *w[MAXSRC + 6], *s, *dot;
    int i, nw = 0, status, has_main = 0, mi = -1;
    strcpy(outdir, names[0]);
    s = strrchr(outdir, '\\');
    if (s) {
        if (s == outdir || s[-1] == ':')
            s[1] = 0;
        else
            *s = 0;
    } else
        strcpy(outdir, ".");
    w[nw++] = "-d";
    w[nw++] = outdir;
    if (cpdir[0]) {
        w[nw++] = "-cp";
        w[nw++] = cpdir;
    }
    for (i = 0; i < nsrc; i++) {
        FILE *f = fopen(names[i], "r");
        if (!f) {
            char text[NAMELEN + 24];
            sprintf(text, "cannot open %s", names[i]);
            report(text);
            return 4;
        }
        fclose(f);
        w[nw++] = names[i];
    }
    if (!runonly) {
        status = run_rsp("\\TC\\BIN\\SH4JC.EXE", "sh4jc", 0, w, nw);
        if (status != 0)
            return 1;
    }
    pkg[0] = 0;
    for (i = 0; i < nsrc && mi < 0; i++) {
        has_main = 0;
        pkg[0] = 0;
        scan_java(names[i], &has_main, pkg);
        if (has_main)
            mi = i;
    }
    if (mi < 0) {
        if (!quiet)
            printf("%s: classes compiled (no main method to run)\n", names[0]);
        strcpy(note, "no main(): classes compiled, nothing to run");
        done_ok();
        return 0;
    }
    s = strrchr(names[mi], '\\');
    strcpy(base, s ? s + 1 : names[mi]);
    dot = strrchr(base, '.');
    if (dot)
        *dot = 0;
    mainc[0] = 0;
    if (pkg[0]) {
        strcpy(mainc, pkg);
        strcat(mainc, ".");
    }
    strcat(mainc, base);
    if (!quiet)
        printf("%s: classes built; run with: sh4jvm -cp %s %s\n", names[0], outdir, mainc);
    done_ok();
    if (run) {
        char *args[8];
        i = 0;
        args[i++] = "sh4jvm";
        args[i++] = "-cp";
        args[i++] = outdir;
        args[i++] = mainc;
        if (outfile[0]) {
            args[i++] = ">";
            args[i++] = outfile;
        }
        args[i] = 0;
        return spawnv(P_WAIT, "\\TC\\BIN\\JAVA.EXE", args);
    }
    return 0;
}

int main(int argc, char **argv)
{
    char names[MAXSRC][NAMELEN];
    char objs[MAXSRC][NAMELEN];
    char *w[MAXSRC + 8];
    char name[NAMELEN], program[NAMELEN], prj[NAMELEN];
    char rcsrc[NAMELEN], rcc[NAMELEN], rcobj[NAMELEN], *rca[8];
    char *incs[4];
    char mapname[NAMELEN];
    char cpdir[NAMELEN];
    FILE *f;
    int i, n, nsrc, nw, status, run = 0, compile_only = 0, ninc = 0;
    int has_main = 0, gui = 0, has_rc = 0, runonly = 0, has_cpp = 0, dll = 0, debug = 0;
    name[0] = 0;
    errfile[0] = 0;
    cpdir[0] = 0;
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-r"))
            run = 1;
        else if (!strcmp(argv[i], "-O") && i + 1 < argc) {
            if (strlen(argv[i + 1]) < NAMELEN)
                strcpy(outfile, argv[i + 1]);
            i++;
        } else if (!strcmp(argv[i], "-R"))
            run = runonly = 1;           /* Java: run the classes built earlier, do not compile */
        else if (!strcmp(argv[i], "-c"))
            compile_only = 1;
        else if (!strcmp(argv[i], "-g"))
            debug = 1;                   /* link the debugger (DBG.OBJ) and write NAME.MAP: see neptune/dbg.c */
        else if (!strcmp(argv[i], "-d"))
            dll = 1;                     /* a native library: NAME.DLL, entry point _jni_natives (see jni.h) */
        else if (!strcmp(argv[i], "-E") && i + 1 < argc) {
            if (strlen(argv[i + 1]) < NAMELEN) {
                strcpy(errfile, argv[i + 1]);
                quiet = 1;
            }
            i++;
        } else if (!strcmp(argv[i], "-I") && i + 1 < argc && ninc < 2) {
            incs[ninc++] = "-I";
            incs[ninc++] = argv[++i];
            if (strlen(argv[i]) < NAMELEN)
                strcpy(cpdir, argv[i]);
        } else if (strlen(argv[i]) < NAMELEN - 8)
            strcpy(name, argv[i]);
    }
    if (!name[0]) {                          /* "cc" / "make" alone: the project of this folder, else its only source file */
        struct ffblk b;
        static const char *const pats[] = { "*.prj", "*.c", "*.cpp", "*.java", 0 };
        int k, found;
        for (k = 0; pats[k] && !name[0]; k++) {
            found = 0;
            if (findfirst(pats[k], &b, 0) == 0)
                do {
                    if (!found && strlen(b.ff_name) < NAMELEN - 8) strcpy(name, b.ff_name);
                    found++;
                } while (findnext(&b) == 0);
            if (found > 1 && k > 0) {
                report("several sources and no project: name one (cc NAME.C) or write NAME.PRJ");
                return 2;
            }
            if (found > 1 && k == 0) {
                report("several project files here: name one (cc NAME.PRJ)");
                return 2;
            }
        }
    }
    if (!name[0]) {
        printf("usage: cc [-c] [-r] [-d] [-g] [-E errfile] [-I dir] name[.c|.java|.prj]\n");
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
        if (!strrchr(name, '.') || strchr(strrchr(name, '.'), '\\')) {
            strcat(name, ".c");
            f = fopen(name, "r");
            if (f)
                fclose(f);
            else {
                strcpy(name + strlen(name) - 2, ".java");
                f = fopen(name, "r");
                if (f)
                    fclose(f);
                else
                    strcpy(name + strlen(name) - 5, ".c");
            }
        }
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
        set_ext(program, prj, dll ? ".dll" : ".exe");
    } else {
        strcpy(names[0], name);
        nsrc = 1;
        set_ext(program, name, dll ? ".dll" : ".exe");
    }
    {
        int nj = 0;
        for (i = 0; i < nsrc; i++)
            if (ends_with(names[i], ".JAVA"))
                nj++;
        if (nj) {
            if (nj != nsrc) {
                report("a project cannot mix Java and C sources");
                return 4;
            }
            return java_build(names, nsrc, run, cpdir, runonly);
        }
    }
    for (i = 0; i < nsrc; i++) {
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
        if (is_cpp(names[i])) {                  /* C++: SH4CPP.EXE lowers it to C (CC$$$.C), SH4CC compiles that */
            w[nw++] = names[i];
            w[nw++] = "-o";
            w[nw++] = "CC$$$.C";
            for (n = 0; n < ninc; n++)
                w[nw++] = incs[n];
            status = run_rsp("\\TC\\BIN\\SH4CPP.EXE", "sh4cpp", 0, w, nw);
            if (status != 0)
                return 1;
            nw = 0;
            w[nw++] = "CC$$$.C";
            has_cpp = 1;
        } else
            w[nw++] = names[i];
        w[nw++] = "-o";
        w[nw++] = objs[i];
        if (debug)
            w[nw++] = "-Dmain=user_main";
        for (n = 0; n < ninc; n++)
            w[nw++] = incs[n];
        status = run_rsp("\\TC\\BIN\\SH4CC.EXE", "sh4cc", 0, w, nw);
        if (is_cpp(names[i]))
            remove("CC$$$.C");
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
    if (dll) {
        w[nw++] = "-e";
        w[nw++] = "_jni_natives";
    }
    if (debug) {
        set_ext(mapname, name, ".map");
        w[nw++] = "-M";
        w[nw++] = mapname;
    }
    w[nw++] = "-o";
    w[nw++] = program;
    for (i = 0; i < nsrc; i++)
        w[nw++] = objs[i];
    if (has_rc)
        w[nw++] = rcobj;
    if (debug)
        w[nw++] = "\\TC\\LIB\\DBG.OBJ";
    if (has_cpp)
        w[nw++] = "\\TC\\LIB\\IOSTREAM.OBJ";       /* cout / cin */
    if (need_compat && gui)
        w[nw++] = "\\TC\\LIB\\COMPAT.OBJ";        /* GlobalAlloc, _lopen, DlgDirList, GetOpenFileName ... */
    if (need_psheet && gui)
        w[nw++] = "\\TC\\LIB\\PSHEET.OBJ";        /* PropertySheet */
    if (need_cc && gui)
        w[nw++] = "\\TC\\LIB\\COMMCTL.OBJ";        /* toolbar, tab, tree, list view ... (InitCommonControls) */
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
