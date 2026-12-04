/* CC.C: the command-line driver.  cc [-r] [-I dir] name[.c]   compiles NAME.C, links NAME.EXE with the
 * Neptune runtime and, with -r, runs it.  It only starts SH4CC.EXE and SHLINK.EXE (see TC.C). */
#include <stdio.h>
#include <string.h>
#include <process.h>

/* A program that defines WinMain is a GUI program: it links the Windows runtime (WINRT.RSP), which brings
 * the _main shim that calls WinMain; everything else links the console runtime. */
static int source_is_gui(char *file)
{
    char line[200];
    FILE *f = fopen(file, "r");
    int gui = 0;
    if (!f)
        return 0;
    while (!gui && fgets(line, sizeof line, f))
        if (strstr(line, "WinMain") || strstr(line, "windows.h"))
            gui = 1;
    fclose(f);
    return gui;
}

int main(int argc, char **argv)
{
    char source[80], object[80], program[80];
    char *cc[12];
    char *ln[10];
    char *args[3];
    char rcsrc[80], rcc[80], rcobj[80], *rca[6];
    FILE *rf;
    int has_rc = 0;
    char *dot;
    int i, n, run = 0, status;
    source[0] = 0;
    n = 4;
    cc[0] = "sh4cc";
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-r"))
            run = 1;
        else if (!strcmp(argv[i], "-I") && i + 1 < argc && n < 8) {
            cc[n++] = "-I";
            cc[n++] = argv[++i];
        } else
            strcpy(source, argv[i]);
    }
    if (!source[0]) {
        printf("usage: cc [-r] [-I dir] name[.c]\n");
        return 2;
    }
    dot = strrchr(source, '.');
    if (!dot || strchr(dot, '\\'))
        strcat(source, ".c");
    strcpy(object, source);
    dot = strrchr(object, '.');
    strcpy(dot, ".obj");
    strcpy(program, source);
    dot = strrchr(program, '.');
    strcpy(dot, ".exe");
    cc[1] = source;
    cc[2] = "-o";
    cc[3] = object;
    cc[n] = 0;
    /* a resource script next to the source: RC writes NAMERC.C, which is compiled and linked as well */
    strcpy(rcsrc, source);
    dot = strrchr(rcsrc, '.');
    strcpy(dot, ".rc");
    rf = fopen(rcsrc, "rb");
    if (rf) {
        fclose(rf);
        has_rc = 1;
        /* 8.3 names: the first six letters of the program name, then RC */
        strcpy(rcc, source);
        dot = strrchr(rcc, '.');
        if (strrchr(rcc, '\\') && dot - strrchr(rcc, '\\') > 7)
            dot = strrchr(rcc, '\\') + 7;
        else if (!strrchr(rcc, '\\') && dot - rcc > 6)
            dot = rcc + 6;
        strcpy(dot, "RC.c");
        strcpy(rcobj, rcc);
        dot = strrchr(rcobj, '.');
        strcpy(dot, ".obj");
        rca[0] = "rc"; rca[1] = rcsrc; rca[2] = "-o"; rca[3] = rcc; rca[4] = 0;
        status = spawnv(P_WAIT, "\\TC\\BIN\\RC.EXE", rca);
        if (status != 0)
            return status;
        rca[0] = "sh4cc"; rca[1] = rcc; rca[2] = "-o"; rca[3] = rcobj; rca[4] = 0;
        status = spawnv(P_WAIT, "\\TC\\BIN\\SH4CC.EXE", rca);
        if (status != 0)
            return status;
    }
    status = spawnv(P_WAIT, "\\TC\\BIN\\SH4CC.EXE", cc);
    if (status != 0)
        return status;
    ln[0] = "shlink";
    ln[1] = source_is_gui(source) ? "@\\TC\\LIB\\WINRT.RSP" : "@\\TC\\LIB\\NTRT.RSP";
    ln[2] = "-o";
    ln[3] = program;
    ln[4] = object;
    ln[5] = 0;
    if (has_rc) {
        ln[5] = rcobj;
        ln[6] = 0;
    }
    status = spawnv(P_WAIT, "\\TC\\BIN\\SHLINK.EXE", ln);
    if (status != 0)
        return status;
    printf("%s: %s built\n", source, program);
    if (run) {
        args[0] = program;
        args[1] = 0;
        return spawnv(P_WAIT, program, args);
    }
    return 0;
}
