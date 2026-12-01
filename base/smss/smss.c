/* smss.exe: the first program. Prepare the namespace, start the shell, wait,
 * start it again; shut down if that cannot be done. */
#include <ntdll.h>

static void print(const char *s)
{
    WCHAR wide[128];
    UNICODE_STRING u;
    rtl_ansi_to_wide(wide, ARRAYSIZE(wide), s);
    RtlInitUnicodeString(&u, wide);
    NtDisplayString(&u);
}
static void dos_link(PCWSTR link, PCWSTR target)
{
    UNICODE_STRING name, to;
    OBJECT_ATTRIBUTES oa;
    HANDLE h;
    RtlInitUnicodeString(&name, link);
    RtlInitUnicodeString(&to, target);
    InitializeObjectAttributes(&oa, &name, OBJ_PERMANENT, 0, 0);
    if (NT_SUCCESS(NtCreateSymbolicLinkObject(&h, GENERIC_READ, &oa, &to))) NtClose(h);
}
void NtProcessStartup(PEB_LITE *Peb)
{
    UNREFERENCED(Peb);
    print("smss: session manager started\n");
    NtInitializeRegistry(0);
    dos_link(L"\\??\\SystemDrive", L"\\??\\C:");
    /* the kernel says "not implemented" until M6; that is not an error here */
    NtCreatePagingFile(0, 0, 0, 0);
    for (;;) {
        RTL_USER_PROCESS_INFORMATION shell;
        NTSTATUS st = RtlCreateUserProcess(L"\\SystemRoot\\System32\\cmd.exe", L"cmd", L"\\??\\C:\\", &shell);
        if (!NT_SUCCESS(st)) {
            char line[64];
            rtl_snprintf(line, sizeof(line), "smss: cannot start cmd.exe (0x%08X)\n", st);
            print(line);
            break;
        }
        NtResumeThread(shell.Thread, 0);
        NtWaitForSingleObject(shell.Process, FALSE, 0);
        NtClose(shell.Thread);
        NtClose(shell.Process);
    }
    NtShutdownSystem(ShutdownNoReboot);
    NtTerminateProcess(NtCurrentProcess(), STATUS_UNSUCCESSFUL);
}
