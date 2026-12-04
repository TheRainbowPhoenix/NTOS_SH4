/* win32k.sys: the Windows subsystem kernel part - GDI engine, window manager, message queues.
 * One device, \Device\Win32k (\??\WIN32K), one IOCTL: IOCTL_W32_CALL (see sdk/include/w32k.h).
 * The sources are in win32k/ and are included here, so the driver stays a single object. */
/* -Os: at -O2 the SH4 back end calls libgcc block-move helpers for struct copies; at -Os it calls memcpy, which the kernel exports */
#pragma GCC optimize ("Os")
#include "../win32k/w32.h"
#include "../win32k/gdi.c"
#include "../win32k/wm.c"
#include "../win32k/user.c"

static int top_level_count(void)
{
    int n = 0;
    for (int i = wnd[DESKTOP].child; i != NONE; i = wnd[i].next) n++;
    return n;
}
static NTSTATUS w32_control(PDEVICE_OBJECT dev, PIRP irp)
{
    UNREFERENCED(dev);
    if (irp->Code != IOCTL_W32_CALL || !irp->Buffer || irp->Length < sizeof(W32_CALL))
        return IoCompleteRequest(irp, STATUS_INVALID_DEVICE_REQUEST, 0);
    W32_CALL *c = irp->Buffer;
    KeWaitForSingleObject(&big_lock, ~0u);
    int handled = 0;
    W32_RES r = gdi_service(c->Service, c->Arg, &handled);
    if (!handled) r = user_service(c->Service, c->Arg, &handled);
    /* the input is a kernel copy of the caller's W32_CALL; the result goes back through the output buffer */
    W32_CALL *res = (irp->OutBuffer && irp->OutLength >= sizeof(W32_CALL)) ? irp->OutBuffer : c;
    res->Service = c->Service;
    res->Result = handled ? r : 0;
    /* the screen belongs to win32k while a window exists */
    if (c->Service == W32_CreateWindow && r && !w32_started) {
        w32_started = 1;
        InbvSetGraphics(1);
        W32_RECT all = { 0, 0, HalGetBoard()->Width, HalGetBoard()->Height };
        expose(&all);
    } else if (c->Service == W32_DestroyWindow && w32_started && top_level_count() == 0) {
        w32_started = 0;
        InbvSetGraphics(0);
    }
    flush_if_old();
    KeSetEvent(&big_lock);
    return IoCompleteRequest(irp, STATUS_SUCCESS, sizeof(W32_CALL));
}
DRIVER_ENTRY(win32k)
{
    PDEVICE_OBJECT dev;
    KeInitializeEvent(&big_lock, 1, 1);
    desktop_init();
    gdi_init_stock();
    metrics_refresh();
    Driver->MajorFunction[IRP_MJ_DEVICE_CONTROL] = w32_control;
    NTSTATUS st = IoCreateDevice(Driver, 0, "\\Device\\Win32k", &dev);
    if (NT_SUCCESS(st)) IoCreateSymbolicLink("\\??\\WIN32K", "\\Device\\Win32k");
    return st;
}
