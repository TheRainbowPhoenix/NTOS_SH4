/* sh4jvm: the SH4JVM launcher.  sh4jvm [-cp path] [-Xmx<bytes>] [-trace] Class [args...]
 * Single translation unit: the whole VM is included so it builds with one compiler invocation (gcc or sh4cc). */
#include "jvm.h"
#ifdef SH4JVM_SINGLE                      /* the whole VM in one translation unit (host convenience) */
#include "jmath.c"
#include "jcore.c"
#include "jexec.c"
#include "jlib.c"
#endif
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#ifndef SH4JVM_NOMAIN
int main(int argc, char **argv)
{
    int i = 1, rc;
    const char *cp = ".";
    long heap = 0;
    JVM *vm;
    while (i < argc && argv[i][0] == '-') {
        if ((!strcmp(argv[i], "-cp") || !strcmp(argv[i], "-classpath")) && i + 1 < argc) { cp = argv[i + 1]; i += 2; }
        else if (!strncmp(argv[i], "-Xmx", 4)) { heap = atol(argv[i] + 4); i++; }
        else if (!strcmp(argv[i], "-version")) { printf("sh4jvm 1.0 (Java SE 8 subset)\n"); return 0; }
        else { fprintf(stderr, "sh4jvm: unknown option %s\n", argv[i]); return 2; }
    }
    if (i >= argc) { fprintf(stderr, "usage: sh4jvm [-cp path] [-Xmx<bytes>] Class [args...]\n"); return 2; }
    vm = vm_new(heap);
    if (!vm) { fprintf(stderr, "sh4jvm: out of memory\n"); return 2; }
    {
        const char *lib = getenv("SH4JVM_LIB");
#ifdef SH4JVM_DEFLIB
        if (!lib || !*lib) lib = SH4JVM_DEFLIB;
#endif
        char *p = (char *)malloc(strlen(cp) + (lib ? strlen(lib) : 0) + 4);
        strcpy(p, cp);
        if (lib && *lib) { strcat(p, ";"); strcat(p, lib); }
        vm->classpath = p;
    }
    rc = vm_run_main(vm, argv[i], argc - i - 1, argv + i + 1);
    vm_flush(vm);
    return rc;
}
#endif
