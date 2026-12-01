#include "stage.h"

static HOST_BRIDGE bridge;
static UCHAR stack[0x2000] __attribute__((aligned(32)));
static int exitCode;

static void leave(void)
{
    exitCode = 0;
    HostLeave();
}
static void boot(void *request) { NtldrBoot(request); }

int HostBoot(BOOT_REQUEST *request, HOST_VOLUME *volume, ULONG kind, const char *description, ULONG hardware)
{
    static BOOT_REQUEST copy;
    copy = *request;
    bridge.Kind = kind;
    bridge.Description = description;
    bridge.Call = HostCallRequest;
    bridge.Exit = leave;
    copy.Host = &bridge;
    exitCode = 1;
    HostSetVolume(volume);
    HostEnter(boot, &copy, stack + sizeof(stack), hardware);
    return exitCode;
}
