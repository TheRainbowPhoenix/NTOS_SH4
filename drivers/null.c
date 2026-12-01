/* null.sys: reads are empty, writes vanish. The smallest possible driver. */
#include <ddk.h>

static NTSTATUS null_rw(PDEVICE_OBJECT d, PIRP irp)
{
    UNREFERENCED(d);
    if (irp->MajorFunction == IRP_MJ_READ) return IoCompleteRequest(irp, STATUS_END_OF_FILE, 0);
    return IoCompleteRequest(irp, STATUS_SUCCESS, irp->Length);
}
DRIVER_ENTRY(null)
{
    PDEVICE_OBJECT dev;
    Driver->MajorFunction[IRP_MJ_READ] = null_rw;
    Driver->MajorFunction[IRP_MJ_WRITE] = null_rw;
    NTSTATUS st = IoCreateDevice(Driver, 0, "\\Device\\Null", &dev);
    if (NT_SUCCESS(st)) st = IoCreateSymbolicLink("\\??\\NUL", "\\Device\\Null");
    return st;
}
