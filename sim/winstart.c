/* Host-sim entry for Windows-style programs (no windows.h here: it clashes with ntdll.h). */
#include <ntdll.h>
int WinMain(void *inst, void *prev, char *cmd, int show);
void NtProcessStartup(PEB_LITE *Peb)
{
    UNREFERENCED(Peb);
    int r = WinMain((void *)1, 0, "", 1);
    NtTerminateProcess(NtCurrentProcess(), r);
}
