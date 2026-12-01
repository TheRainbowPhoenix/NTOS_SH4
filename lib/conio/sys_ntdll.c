/* the system layer for programs built by gcc against ntdll.dll */
#include <ntdll.h>
#include "sys.h"

int main(void);
static HANDLE console;

static void open_console(void)
{
    UNICODE_STRING name;
    OBJECT_ATTRIBUTES oa;
    IO_STATUS_BLOCK io;
    RtlInitUnicodeString(&name, L"\\??\\CONOUT$");
    InitializeObjectAttributes(&oa, &name, OBJ_CASE_INSENSITIVE, 0, 0);
    NtOpenFile(&console, GENERIC_READ | GENERIC_WRITE, &oa, &io, 0, 0);
}
int con_ioctl(int code, const void *in, int in_length, void *out, int out_length)
{
    IO_STATUS_BLOCK io;
    return NtDeviceIoControlFile(console, 0, 0, 0, &io, (ULONG)code, (PVOID)in, (ULONG)in_length,
                                 out, (ULONG)out_length);
}
void con_write(const char *s, int n)
{
    IO_STATUS_BLOCK io;
    NtWriteFile(console, 0, 0, 0, &io, (PVOID)s, (ULONG)n, 0, 0);
}
void con_sleep(int milliseconds)
{
    LARGE_INTEGER t;
    t.QuadPart = -(long long)milliseconds * 10000;
    NtDelayExecution(FALSE, &t);
}
void con_exit(int status) { NtTerminateProcess(NtCurrentProcess(), status); }

/* the arguments of a variadic call, made contiguous */
int cprintf(const char *format, ...)
{
    va_list ap;
    con_arg values[12];
    values[0] = (con_arg)format;
    va_start(ap, format);
    for (int i = 1; i < 12; i++) values[i] = va_arg(ap, con_arg);
    va_end(ap);
    return con_format(values);
}
void NtProcessStartup(PEB_LITE *Peb)
{
    UNREFERENCED(Peb);
    open_console();
    con_exit(main());
}
