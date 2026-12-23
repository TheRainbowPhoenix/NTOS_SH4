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
/* the screen goes back to the console when the last window is gone */
static void w32_release_screen(void)
{
    if (w32_started && top_level_count() == 0) {
        w32_started = 0;
        IoGrabInput(0);
        InbvSetGraphics(0);
    }
}
/* A thread ended (returned, crashed, was killed): its windows, timers and queue go with it. Without this a program
 * that exits with a window open leaves win32k owning the screen and the console never paints again. */
static void w32_thread_exit(ULONG tid)
{
    int any = 0;
    /* also when no window is left: classes, timers and the queue outlive a program that closed its own */
    /* the dying thread may have been inside a service holding the lock: wait a little, then go on without it */
    int locked = KeWaitForSingleObject(&big_lock, 20) == STATUS_SUCCESS;
    for (int guard = 0; guard < MAX_WND; guard++) {
        int found = NONE;
        for (int i = wnd[DESKTOP].child; i != NONE; i = wnd[i].next)
            if (wnd[i].tid == tid) { found = i; break; }
        if (found == NONE) break;
        W32_ARG args[6] = { 0 };
        int handled = 0;
        args[0] = (W32_ARG)hwnd_of(found);
        user_service(W32_DestroyWindow, args, &handled);
        any = 1;
    }
    for (int k = 0; k < MAX_CLS; k++) if (classes[k].used && classes[k].tid == tid) classes[k].used = 0;   /* its window procedure is gone */
    gdi_release_thread(tid);
    for (int k = 0; k < MAX_TIMER; k++) if (timers[k].used && timers[k].tid == tid) timers[k].used = 0;
    for (int k = 0; k < MAX_Q; k++) if (queues[k].used && queues[k].tid == tid) queues[k].used = 0;
    if (any) { w32_release_screen(); flush_dirty(); }
    (void)locked;
    KeSetEvent(&big_lock);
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
        IoGrabInput(1);
        InbvSetGraphics(1);
        W32_RECT all = { 0, 0, HalGetBoard()->Width, HalGetBoard()->Height };
        expose(&all);
    } else if (c->Service == W32_DestroyWindow) w32_release_screen();
    flush_if_old();
    KeSetEvent(&big_lock);
    return IoCompleteRequest(irp, STATUS_SUCCESS, sizeof(W32_CALL));
}
DRIVER_ENTRY(win32k)
{
    PDEVICE_OBJECT dev;
    KeInitializeEvent(&big_lock, 1, 1);
    desktop_init();
    PsRegisterThreadExit(w32_thread_exit);
    gdi_init_stock();
    metrics_refresh();
    Driver->MajorFunction[IRP_MJ_DEVICE_CONTROL] = w32_control;
    NTSTATUS st = IoCreateDevice(Driver, 0, "\\Device\\Win32k", &dev);
    if (NT_SUCCESS(st)) IoCreateSymbolicLink("\\??\\WIN32K", "\\Device\\Win32k");
    return st;
}
