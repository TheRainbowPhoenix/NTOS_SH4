/* lcd.sys: \Device\LCD0, the future graphics path (blit rectangles). */
#include <ddk.h>
#include <neptuneio.h>

static NTSTATUS lcd_control(PDEVICE_OBJECT d, PIRP irp)
{
    UNREFERENCED(d);
    const HAL_BOARD *b = HalGetBoard();
    if (irp->Code == IOCTL_LCD_GET_INFO && irp->OutBuffer && irp->OutLength >= sizeof(LCD_INFO)) {
        *(LCD_INFO *)irp->OutBuffer = (LCD_INFO){ b->Width, b->Height, 16 };
        return IoCompleteRequest(irp, STATUS_SUCCESS, sizeof(LCD_INFO));
    }
    if (irp->Code == IOCTL_LCD_BLIT && irp->Buffer && irp->Length >= sizeof(LCD_BLIT)) {
        const LCD_BLIT *r = irp->Buffer;
        if (r->X < 0 || r->Y < 0 || r->Width <= 0 || r->Height <= 0 || r->Width > b->Width - r->X ||
            r->Height > b->Height - r->Y)
            return IoCompleteRequest(irp, STATUS_INVALID_PARAMETER, 0);
        USHORT *fb = InbvFrameBuffer();
        for (int y = 0; y < r->Height; y++)
            memcpy(fb + (r->Y + y) * b->Width + r->X, r->Pixels + y * r->Width, (size_t)r->Width * 2);
        InbvFlush(r->Y, r->Y + r->Height);
        return IoCompleteRequest(irp, STATUS_SUCCESS, 0);
    }
    return IoCompleteRequest(irp, STATUS_INVALID_DEVICE_REQUEST, 0);
}
DRIVER_ENTRY(lcd)
{
    PDEVICE_OBJECT dev;
    Driver->MajorFunction[IRP_MJ_DEVICE_CONTROL] = lcd_control;
    return IoCreateDevice(Driver, 0, "\\Device\\LCD0", &dev);
}
