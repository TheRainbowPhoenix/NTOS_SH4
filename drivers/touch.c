/* touch.sys: \Device\Touch0. A read returns the current TOUCH_STATE. Other
 * panels (EX-word, second screen) get their own driver with the same read. */
#include <ddk.h>
#include <neptuneio.h>

static NTSTATUS touch_read(PDEVICE_OBJECT d, PIRP irp)
{
    UNREFERENCED(d);
    TOUCH_STATE s = { 0, 0, 0 };
    if (irp->Length < sizeof(s)) return IoCompleteRequest(irp, STATUS_BUFFER_TOO_SMALL, 0);
    s.Pressed = HalTouchRead(&s.X, &s.Y);
    memcpy(irp->Buffer, &s, sizeof(s));
    return IoCompleteRequest(irp, STATUS_SUCCESS, sizeof(s));
}
DRIVER_ENTRY(touch)
{
    PDEVICE_OBJECT dev;
    if (!HalGetBoard()->HasTouch) return STATUS_NO_SUCH_DEVICE;
    Driver->MajorFunction[IRP_MJ_READ] = touch_read;
    return IoCreateDevice(Driver, 0, "\\Device\\Touch0", &dev);
}
