/* flash.sys: \Device\Flash0, READ ONLY. There is deliberately no program or
 * erase code in this tree yet. Enabled for ClassPad only, whose 64 MiB NOR
 * layout is known. */
#include <ddk.h>

#define NOR_BASE ((const UCHAR *)0xA0000000u)
#define NOR_SIZE (64u << 20)

static NTSTATUS flash_read(PDEVICE_OBJECT d, PIRP irp)
{
    UNREFERENCED(d);
    if (irp->ByteOffset >= NOR_SIZE) return IoCompleteRequest(irp, STATUS_END_OF_FILE, 0);
    ULONG n = NOR_SIZE - irp->ByteOffset;
    if (n > irp->Length) n = irp->Length;
    memcpy(irp->Buffer, NOR_BASE + irp->ByteOffset, n);
    return IoCompleteRequest(irp, STATUS_SUCCESS, n);
}
static NTSTATUS flash_write(PDEVICE_OBJECT d, PIRP irp)
{
    UNREFERENCED(d);
    return IoCompleteRequest(irp, STATUS_MEDIA_WRITE_PROTECTED, 0);
}
DRIVER_ENTRY(flash)
{
    PDEVICE_OBJECT dev;
    if (HalGetBoard()->Id != BOARD_CP400) return STATUS_NO_SUCH_DEVICE;
    Driver->MajorFunction[IRP_MJ_READ] = flash_read;
    Driver->MajorFunction[IRP_MJ_WRITE] = flash_write;
    return IoCreateDevice(Driver, 0, "\\Device\\Flash0", &dev);
}
