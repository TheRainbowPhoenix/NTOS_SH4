#include <ntdll.h>

NTSTATUS RtlCreateUserProcess(PCWSTR ImagePath, PCWSTR CommandLine, PCWSTR CurrentDirectory,
                              RTL_USER_PROCESS_INFORMATION *Information)
{
    UNICODE_STRING image, command, directory;
    RtlInitUnicodeString(&image, ImagePath);
    RtlInitUnicodeString(&command, CommandLine);
    RtlInitUnicodeString(&directory, CurrentDirectory);
    RTL_USER_PROCESS_PARAMETERS parameters = { &image, &command, &directory };
    return NtCreateUserProcess(&Information->Process, &Information->Thread, &parameters,
                               &Information->ProcessId);
}

/* One page holding the structure; the strings are the caller's own. */
NTSTATUS RtlCreateProcessParametersEx(RTL_USER_PROCESS_PARAMETERS **Parameters, PUNICODE_STRING ImagePathName,
                                      PUNICODE_STRING DllPath, PUNICODE_STRING CurrentDirectory,
                                      PUNICODE_STRING CommandLine, PVOID Environment, PUNICODE_STRING WindowTitle,
                                      PUNICODE_STRING DesktopInfo, PUNICODE_STRING ShellInfo,
                                      PUNICODE_STRING RuntimeData, ULONG Flags)
{
    UNREFERENCED(DllPath); UNREFERENCED(Environment); UNREFERENCED(WindowTitle); UNREFERENCED(DesktopInfo);
    UNREFERENCED(ShellInfo); UNREFERENCED(RuntimeData); UNREFERENCED(Flags);
    if (!Parameters || !ImagePathName) return STATUS_INVALID_PARAMETER;
    PVOID base = 0;
    SIZE_T size = sizeof(**Parameters);
    NTSTATUS st = NtAllocateVirtualMemory(NtCurrentProcess(), &base, 0, &size, MEM_COMMIT | MEM_RESERVE,
                                          PAGE_READWRITE);
    if (!NT_SUCCESS(st)) return st;
    RTL_USER_PROCESS_PARAMETERS *p = base;
    p->ImagePathName = ImagePathName;
    p->CommandLine = CommandLine ? CommandLine : ImagePathName;
    p->CurrentDirectory = CurrentDirectory;
    *Parameters = p;
    return STATUS_SUCCESS;
}
NTSTATUS RtlDestroyProcessParameters(RTL_USER_PROCESS_PARAMETERS *Parameters)
{
    PVOID base = Parameters;
    SIZE_T size = 0;
    return NtFreeVirtualMemory(NtCurrentProcess(), &base, &size, MEM_RELEASE);
}
