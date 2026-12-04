/* CC.C: the command-line driver.  cc [-r] [-I dir] name[.c]   compiles NAME.C, links NAME.EXE with the
 * Neptune runtime and, with -r, runs it.  It only starts SH4CC.EXE and SHLINK.EXE (see TC.C). */
#include <stdio.h>
#include <string.h>
#include <process.h>

int main(int argc, char **argv)
{
    char source[80], object[80], program[80];
    char *cc[12];
    char *ln[8];
    char *args[3];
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
    status = spawnv(P_WAIT, "\\TC\\BIN\\SH4CC.EXE", cc);
    if (status != 0)
        return status;
    ln[0] = "shlink";
    ln[1] = "@\\TC\\LIB\\NTRT.RSP";
    ln[2] = "-o";
    ln[3] = program;
    ln[4] = object;
    ln[5] = 0;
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
