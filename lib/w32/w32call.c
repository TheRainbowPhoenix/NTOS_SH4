/* The one call every GDI/USER function makes: an IOCTL to \Device\Win32k. */
#ifdef NEPTUNE_SIM
/* host simulator: 64-bit pointers, so use the real NT headers (windows.h is not needed here) */
#include <ntdll.h>
#include <w32k.h>
static HANDLE device;
static int open_device(void)
{
    UNICODE_STRING name;
    OBJECT_ATTRIBUTES oa;
    IO_STATUS_BLOCK io;
    RtlInitUnicodeString(&name, L"\\??\\WIN32K");
    InitializeObjectAttributes(&oa, &name, OBJ_CASE_INSENSITIVE, 0, 0);
    return NT_SUCCESS(NtOpenFile(&device, GENERIC_READ | GENERIC_WRITE, &oa, &io, 0, 0));
}
static int control(W32_CALL *c)
{
    IO_STATUS_BLOCK io;
    return NT_SUCCESS(NtDeviceIoControlFile(device, 0, 0, 0, &io, IOCTL_W32_CALL, c, sizeof(W32_CALL), c, sizeof(W32_CALL)));
}
#else
#include "w32.h"

/* the Nt calls are declared K&R style (as in crt_nt.c) so this file needs no NT headers: windows.h and ntdll.h clash */
int NtOpenFile();
int NtDeviceIoControlFile();
struct w32_iosb { int status; int information; };
struct w32_unicode { unsigned short length, maximum; unsigned short *buffer; };
struct w32_attributes { int length; int root; struct w32_unicode *name; int flags; int security, quality; };
static int device;
static int open_device(void)
{
    struct w32_attributes oa;
    struct w32_unicode name;
    struct w32_iosb io;
    static unsigned short wide[16];
    const char *n = "\\??\\WIN32K";
    int i;
    for (i = 0; n[i]; i++)
        wide[i] = n[i];
    name.length = name.maximum = i * 2;
    name.buffer = wide;
    oa.length = sizeof(oa);
    oa.root = 0;
    oa.name = &name;
    oa.flags = 0x40;
    oa.security = oa.quality = 0;
    return NtOpenFile(&device, 0xC0000000, &oa, &io, 0, 0) >= 0;
}
static int control(W32_CALL *c)
{
    struct w32_iosb io;
    return NtDeviceIoControlFile(device, 0, 0, 0, &io, IOCTL_W32_CALL, c, sizeof(W32_CALL), c, sizeof(W32_CALL)) >= 0;
}

#endif

static int opened;
long w32_call(unsigned svc, W32_ARG a0, W32_ARG a1, W32_ARG a2, W32_ARG a3, W32_ARG a4, W32_ARG a5, W32_ARG a6, W32_ARG a7)
{
    W32_CALL c;
    if (!opened) {
        if (!open_device())
            return 0;
        opened = 1;
    }
    c.Service = svc;
    c.Result = 0;
    c.Arg[0] = a0; c.Arg[1] = a1; c.Arg[2] = a2; c.Arg[3] = a3;
    c.Arg[4] = a4; c.Arg[5] = a5; c.Arg[6] = a6; c.Arg[7] = a7;
    if (!control(&c))
        return 0;
    return c.Result;
}
