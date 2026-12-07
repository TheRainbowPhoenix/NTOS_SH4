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
    int usebtu = 0, btustat = 0;
    JVM *vm;
    while (i < argc && argv[i][0] == '-') {
        if ((!strcmp(argv[i], "-cp") || !strcmp(argv[i], "-classpath")) && i + 1 < argc) { cp = argv[i + 1]; i += 2; }
        else if (!strncmp(argv[i], "-Xmx", 4)) { heap = atol(argv[i] + 4); i++; }
#ifdef J_BTU
        else if (!strcmp(argv[i], "-btu")) { usebtu = 1; i++; }
        else if (!strncmp(argv[i], "-btutrace", 9)) { usebtu = 1; btu_set_trace(atoi(argv[i] + 9)); i++; }
        else if (!strcmp(argv[i], "-btustat")) { usebtu = 1; btustat = 1; i++; }
        else if (!strcmp(argv[i], "-notouch")) { btu_set_touch(0); i++; }
        else if (!strcmp(argv[i], "-btupre")) { usebtu = 1; btu_set_check(3); i++; }
        else if (!strncmp(argv[i], "-btucheck2", 10)) { usebtu = 1; btu_set_check(2); btu_set_trace(-1); if (argv[i][10]) btu_set_cd(atoi(argv[i] + 10)); i++; }
        else if (!strcmp(argv[i], "-btucheck")) { usebtu = 1; btu_set_check(1); btu_set_trace(-1); i++; }
        else if (!strcmp(argv[i], "-noskip")) { usebtu = 1; btu_set_noskip(1); i++; }
        else if (!strcmp(argv[i], "-count")) { btustat = 2; i++; }
#endif
        else if (!strcmp(argv[i], "-version")) { printf("sh4jvm 1.0 (Java SE 8 subset)\n"); return 0; }
        else { fprintf(stderr, "sh4jvm: unknown option %s\n", argv[i]); return 2; }
    }
    if (i >= argc) { fprintf(stderr, "usage: sh4jvm [-btu] [-cp path] [-Xmx<bytes>] Class [args...]\n"); return 2; }
#ifdef J_BTU
    if (usebtu) btu_arena(heap > 0 ? heap + 1048576L : 3145728L);
#endif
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
#ifdef J_BTU
    if (usebtu) {
        if (btu_init()) { vm->btu = 1; fprintf(stderr, "sh4jvm: BTU on\n"); }
        else fprintf(stderr, "sh4jvm: BTU not available, interpreting\n");
    }
#endif
    rc = vm_run_main(vm, argv[i], argc - i - 1, argv + i + 1);
    vm_flush(vm);
#ifdef J_BTU
    if (vm->btu) btu_shutdown();
    if (btustat) {
        int k;
        printf("interpreter executed %lu bytecodes", vm->nsw);
        if (vm->btu) {
            printf("; BTU: %lu entries, %lu events, %lu TLB-miss reruns; software opcodes:", btu_stat(0), btu_stat(1), btu_stat(1000));
            for (k = 0; k < 256; k++) if (btu_stat(256 + k) * 50 > btu_stat(0)) printf(" %d:%lu", k, btu_stat(256 + k));
        }
        printf("\n");
    }
#endif
    return rc;
}
#endif
