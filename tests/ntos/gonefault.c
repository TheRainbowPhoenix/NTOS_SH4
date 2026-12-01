/* Reading a decommitted page must kill the process (0xC0000005). */
#include <ntdll.h>
void NtProcessStartup(PEB_LITE *Peb)
{
    UNREFERENCED(Peb);
    PVOID base = 0;
    SIZE_T size = 4096;
    NtAllocateVirtualMemory(NtCurrentProcess(), &base, 0, &size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    volatile ULONG *p = base;
    *p = 1;
    size = 4096;
    NtFreeVirtualMemory(NtCurrentProcess(), &base, &size, MEM_DECOMMIT);
    NTSTATUS st = (NTSTATUS)*p;                 /* must fault */
    UNREFERENCED(st);
    NtTerminateProcess(NtCurrentProcess(), (NTSTATUS)0xBADF0002);
}
