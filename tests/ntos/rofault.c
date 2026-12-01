/* Writing a page protected read-only must kill the process (0xC0000005). */
#include <ntdll.h>
static volatile ULONG scratch;
void NtProcessStartup(PEB_LITE *Peb)
{
    UNREFERENCED(Peb);
    PVOID base = 0;
    SIZE_T size = 4096;
    ULONG old;
    NtAllocateVirtualMemory(NtCurrentProcess(), &base, 0, &size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    volatile ULONG *p = base;
    *p = 1;                                     /* writable entry is now in the TLB */
    NtProtectVirtualMemory(NtCurrentProcess(), &base, &size, PAGE_READONLY, &old);
    scratch = *p;
    *p = 2;                                     /* must fault */
    NtTerminateProcess(NtCurrentProcess(), (NTSTATUS)0xBADF0001);
}
