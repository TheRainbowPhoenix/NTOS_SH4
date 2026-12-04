/* No PE images on the host: program paths name functions linked in. */
#include <ntosp.h>
#include <ntdll.h>
#include "sim.h"

void smss_main(PEB_LITE *);
void cmd_main(PEB_LITE *);
void tvdemo_main(PEB_LITE *);
void ansitest_main(PEB_LITE *);
void winhello_main(PEB_LITE *);
void wintile_main(PEB_LITE *);
void osk32_main(PEB_LITE *);
void progman_main(PEB_LITE *);
void tc32_main(PEB_LITE *);
void NtTerminateThreadSim(void) { NtTerminateThread(NtCurrentThread(), 0); }

int LdrIsNtdllAddress(ULONG_PTR a) { (void)a; return 0; }
NTSTATUS LdrLoadImage(const char *path, EPROCESS *owner, void **base, ULONG *pages, ULONG_PTR *entry)
{
    UNREFERENCED(owner);
    /* the file must exist, as on the real system */
    void *data;
    ULONG size, filePages;
    NTSTATUS st = IoReadWholeFile(path, &data, &size, &filePages);
    if (!NT_SUCCESS(st)) return st;
    MmFreePages(data, filePages);
    const char *name = path;
    for (const char *p = path; *p; p++)
        if (*p == '\\') name = p + 1;
    *base = 0;
    *pages = 0;
    if (!rtl_stricmp(name, "smss.exe")) *entry = (ULONG_PTR)smss_main;
    else if (!rtl_stricmp(name, "cmd.exe")) *entry = (ULONG_PTR)cmd_main;
    else if (!rtl_stricmp(name, "tvdemo.exe")) *entry = (ULONG_PTR)tvdemo_main;
    else if (!rtl_stricmp(name, "ansitest.exe")) *entry = (ULONG_PTR)ansitest_main;
    else if (!rtl_stricmp(name, "winhello.exe")) *entry = (ULONG_PTR)winhello_main;
    else if (!rtl_stricmp(name, "wintile.exe")) *entry = (ULONG_PTR)wintile_main;
    else if (!rtl_stricmp(name, "osk32.exe")) *entry = (ULONG_PTR)osk32_main;
    else if (!rtl_stricmp(name, "progman.exe")) *entry = (ULONG_PTR)progman_main;
    else if (!rtl_stricmp(name, "tc32.exe")) *entry = (ULONG_PTR)tc32_main;
    else return STATUS_INVALID_IMAGE_FORMAT;
    return STATUS_SUCCESS;
}
