/* I/O manager: drivers, devices, file objects, synchronous IRPs. */
#include <ntosp.h>

static void file_delete(void *body);
const OBJECT_TYPE IoDeviceType = { "Device", 0 };
const OBJECT_TYPE IoFileType = { "File", file_delete };
static const void *bootImage;
static ULONG bootImageSize, reclaimImage;
static const HOST_BRIDGE *hostBridge;
const HOST_BRIDGE *IoGetHostBridge(void) { return hostBridge; }

void IoGetBootImage(const void **base, ULONG *size) { *base = bootImage; *size = bootImageSize; }

int IoReleaseBootImage(void)
{
#ifndef NEPTUNE_SIM
    if (!reclaimImage || !bootImage || !hostBridge || hostBridge->Kind != HOST_EXWORD) return 0;
    ULONG_PTR base = (ULONG_PTR)bootImage;
    if ((base & (PAGE_SIZE-1)) || !bootImageSize || base + bootImageSize < base) return 0;
    /* All boot modules are relocated elsewhere and SYSTEM was copied
     * before phase1. Ramfs nodes now refer to immutable file offsets. */
    if (!MmAddMemoryRange(base, PAGE_ALIGN_UP(base + bootImageSize))) return 0;
    bootImage = 0;
    bootImageSize = reclaimImage = 0;
    LdrForgetBootImage();
    return 1;
#else
    return 0;
#endif
}

NTSTATUS IoCompleteRequest(PIRP irp, NTSTATUS status, ULONG_PTR information)
{
    irp->IoStatus.Status = status;
    irp->IoStatus.Information = information;
    return status;
}
static NTSTATUS call_driver(PDEVICE_OBJECT dev, PIRP irp)
{
    PDRIVER_DISPATCH fn = dev->DriverObject->MajorFunction[irp->MajorFunction];
    if (fn) return fn(dev, irp);
    /* opening and closing succeed unless a driver says otherwise */
    if (irp->MajorFunction == IRP_MJ_CREATE || irp->MajorFunction == IRP_MJ_CLOSE)
        return IoCompleteRequest(irp, STATUS_SUCCESS, 0);
    return IoCompleteRequest(irp, STATUS_INVALID_DEVICE_REQUEST, 0);
}
NTSTATUS IoCreateDevice(PDRIVER_OBJECT driver, ULONG extension, const char *name, PDEVICE_OBJECT *device)
{
    DEVICE_OBJECT *d;
    NTSTATUS st = ObCreateObject(&IoDeviceType, sizeof(*d) + extension, (void **)&d);
    if (!NT_SUCCESS(st)) return st;
    d->DriverObject = driver;
    d->DeviceExtension = extension ? d + 1 : 0;
    st = ObInsertObject(d, name);
    ObDereferenceObject(d);
    if (NT_SUCCESS(st)) *device = d;
    return st;
}
NTSTATUS IoCreateSymbolicLink(const char *link, const char *target)
{
    OBJECT_SYMLINK *l;
    NTSTATUS st = ObCreateObject(&ObSymlinkType, sizeof(*l), (void **)&l);
    if (!NT_SUCCESS(st)) return st;
    rtl_strcpy(l->Target, target, sizeof(l->Target));
    st = ObInsertObject(l, link);
    ObDereferenceObject(l);
    return st;
}
#define LOADED_MAX 24
static struct { char name[16]; ULONG_PTR entry; } loaded[LOADED_MAX];
static ULONG loadedCount;
/* for the STOP screen: the n-th driver started, its name and entry point */
int IoEnumerateDrivers(ULONG n, const char **name, ULONG_PTR *entry)
{
    if (n >= loadedCount) return 0;
    *name = loaded[n].name;
    *entry = loaded[n].entry;
    return 1;
}
NTSTATUS IoLoadDriver(const char *name, ULONG_PTR entry)
{
    if (loadedCount < LOADED_MAX) {
        rtl_strcpy(loaded[loadedCount].name, name, sizeof(loaded[0].name));
        loaded[loadedCount++].entry = entry;
    }
    DRIVER_OBJECT *drv = ExAllocatePoolWithTag(sizeof(*drv), POOL_TAG('D','r','v','r'));
    if (!drv) return STATUS_NO_MEMORY;
    rtl_strcpy(drv->Name, name, sizeof(drv->Name));
    NTSTATUS st = ((NTSTATUS (*)(PDRIVER_OBJECT))entry)(drv);
    /* a failed driver must not have left devices behind */
    if (!NT_SUCCESS(st)) ExFreePool(drv);
    return st;
}
void IoInitSystem(const LOADER_PARAMETER_BLOCK *b)
{
    bootImage = (const void *)b->ImageBase;
    bootImageSize = b->ImageSize;
    reclaimImage = b->ReclaimImage;
    hostBridge = b->Host;
}

static void file_delete(void *body)
{
    FILE_OBJECT *f = body;
    if (!f->DeviceObject) return;
    IRP irp = { .MajorFunction = IRP_MJ_CLOSE, .FileObject = f };
    call_driver(f->DeviceObject, &irp);
}
static NTSTATUS open_file(const char *path, ULONG disposition, ULONG options, FILE_OBJECT **out, ULONG *information)
{
    void *dev;
    char rest[128];
    NTSTATUS st = ObLookup(path, &dev, rest, sizeof(rest), TRUE);
    if (!NT_SUCCESS(st)) return st;
    FILE_OBJECT *f = 0;
    if (OB_HEADER(dev)->Type != &IoDeviceType) st = STATUS_OBJECT_TYPE_MISMATCH;
    else st = ObCreateObject(&IoFileType, sizeof(*f), (void **)&f);
    ObDereferenceObject(dev);
    if (!NT_SUCCESS(st)) return st;
    f->DeviceObject = dev;
    f->Options = options;
    rtl_strcpy(f->Name, rest, sizeof(f->Name));
    IRP irp = { .MajorFunction = IRP_MJ_CREATE, .FileObject = f, .Disposition = disposition };
    st = call_driver(dev, &irp);
    if (!NT_SUCCESS(st)) {
        f->DeviceObject = 0;                   /* never opened: no close */
        ObDereferenceObject(f);
        return st;
    }
    if (information) *information = (ULONG)irp.IoStatus.Information;
    *out = f;
    return st;
}
static NTSTATUS transfer(FILE_OBJECT *f, UCHAR major, void *buffer, ULONG length, PLARGE_INTEGER offset,
                         PIO_STATUS_BLOCK iosb)
{
    IRP irp = { .MajorFunction = major, .FileObject = f, .Buffer = buffer, .Length = length,
                .ByteOffset = offset ? offset->u.Low : f->CurrentByteOffset };
    NTSTATUS st = call_driver(f->DeviceObject, &irp);
    if (NT_SUCCESS(st)) f->CurrentByteOffset = irp.ByteOffset + (ULONG)irp.IoStatus.Information;
    if (iosb) *iosb = irp.IoStatus;
    return st;
}
/* The image loader holds a Neptune file object, never a firmware descriptor.
 * Read at explicit offsets; short successful IRPs are not valid image data. */
NTSTATUS IoOpenImage(const char *path, FILE_OBJECT **file, ULONG *size)
{
    FILE_OBJECT *f;
    NTSTATUS st = open_file(path, FILE_OPEN, 0, &f, 0);
    if (!NT_SUCCESS(st)) return st;
    FILE_STANDARD_INFORMATION info;
    IRP irp = { .MajorFunction = IRP_MJ_QUERY_INFORMATION, .FileObject = f, .Buffer = &info,
                .Length = sizeof(info), .Code = FileStandardInformation };
    st = call_driver(f->DeviceObject, &irp);
    if (NT_SUCCESS(st) && (!info.EndOfFile || (info.Attributes & FILE_ATTRIBUTE_DIRECTORY)))
        st = STATUS_INVALID_IMAGE_FORMAT;
    if (!NT_SUCCESS(st)) { ObDereferenceObject(f); return st; }
    *file = f;
    *size = info.EndOfFile;
    return STATUS_SUCCESS;
}
NTSTATUS IoReadImageAt(void *file, ULONG offset, void *dest, ULONG length)
{
    LARGE_INTEGER at;
    IO_STATUS_BLOCK io;
    at.u.High = 0;
    at.u.Low = offset;
    NTSTATUS st = transfer(file, IRP_MJ_READ, dest, length, &at, &io);
    if (NT_SUCCESS(st) && io.Information != length) return STATUS_END_OF_FILE;
    return st;
}
NTSTATUS IoReadWholeFile(const char *path, void **data, ULONG *size, ULONG *pages)
{
    FILE_OBJECT *f;
    NTSTATUS st = open_file(path, FILE_OPEN, 0, &f, 0);
    if (!NT_SUCCESS(st)) return st;
    FILE_STANDARD_INFORMATION info;
    IRP irp = { .MajorFunction = IRP_MJ_QUERY_INFORMATION, .FileObject = f, .Buffer = &info,
                .Length = sizeof(info), .Code = FileStandardInformation };
    st = call_driver(f->DeviceObject, &irp);
    if (NT_SUCCESS(st)) {
        *size = info.EndOfFile;
        *pages = (ULONG)(PAGE_ALIGN_UP(info.EndOfFile ? info.EndOfFile : 1) / PAGE_SIZE);
        *data = MmAllocatePages(*pages);
        if (!*data) st = STATUS_NO_MEMORY;
        else {
            st = transfer(f, IRP_MJ_READ, *data, info.EndOfFile, 0, 0);
            if (!NT_SUCCESS(st)) MmFreePages(*data, *pages);
        }
    }
    ObDereferenceObject(f);
    return st;
}

/* ---- services ---- */
NTSTATUS NtCreateFile(PHANDLE Handle, ACCESS_MASK Access, POBJECT_ATTRIBUTES Oa, PIO_STATUS_BLOCK Iosb,
                      PLARGE_INTEGER AllocationSize, ULONG FileAttributes, ULONG ShareAccess,
                      ULONG Disposition, ULONG Options, PVOID Ea, ULONG EaLength)
{
    UNREFERENCED(Access); UNREFERENCED(AllocationSize); UNREFERENCED(FileAttributes);
    UNREFERENCED(ShareAccess); UNREFERENCED(Ea); UNREFERENCED(EaLength);
    char path[192];
    FILE_OBJECT *f;
    ULONG information = 0;
    if (!Handle) return STATUS_INVALID_PARAMETER;
    NTSTATUS st = ObCapturePath(Oa, path, sizeof(path));
    if (NT_SUCCESS(st)) st = open_file(path, Disposition, Options, &f, &information);
    if (NT_SUCCESS(st)) {
        st = ObInsertHandle(f, Handle);
        ObDereferenceObject(f);
    }
    if (Iosb) Iosb->Status = st, Iosb->Information = information;
    return st;
}
NTSTATUS NtOpenFile(PHANDLE Handle, ACCESS_MASK Access, POBJECT_ATTRIBUTES Oa, PIO_STATUS_BLOCK Iosb,
                    ULONG ShareAccess, ULONG Options)
{
    return NtCreateFile(Handle, Access, Oa, Iosb, 0, 0, ShareAccess, FILE_OPEN, Options, 0, 0);
}
static NTSTATUS rw(HANDLE h, UCHAR major, PIO_STATUS_BLOCK iosb, PVOID buffer, ULONG length, PLARGE_INTEGER offset)
{
    FILE_OBJECT *f;
    if (length && !buffer) return STATUS_INVALID_PARAMETER;
    NTSTATUS st = ObReferenceByHandle(h, &IoFileType, (void **)&f);
    if (!NT_SUCCESS(st)) return st;
    st = transfer(f, major, buffer, length, offset, iosb);
    ObDereferenceObject(f);
    return st;
}
NTSTATUS NtReadFile(HANDLE File, HANDLE Event, PVOID Apc, PVOID ApcContext, PIO_STATUS_BLOCK Iosb,
                    PVOID Buffer, ULONG Length, PLARGE_INTEGER Offset, PULONG Key)
{
    UNREFERENCED(Event); UNREFERENCED(Apc); UNREFERENCED(ApcContext); UNREFERENCED(Key);
    return rw(File, IRP_MJ_READ, Iosb, Buffer, Length, Offset);
}
NTSTATUS NtWriteFile(HANDLE File, HANDLE Event, PVOID Apc, PVOID ApcContext, PIO_STATUS_BLOCK Iosb,
                     PVOID Buffer, ULONG Length, PLARGE_INTEGER Offset, PULONG Key)
{
    UNREFERENCED(Event); UNREFERENCED(Apc); UNREFERENCED(ApcContext); UNREFERENCED(Key);
    return rw(File, IRP_MJ_WRITE, Iosb, Buffer, Length, Offset);
}
static NTSTATUS file_irp(HANDLE h, IRP *irp, PIO_STATUS_BLOCK iosb)
{
    FILE_OBJECT *f;
    NTSTATUS st = ObReferenceByHandle(h, &IoFileType, (void **)&f);
    if (!NT_SUCCESS(st)) return st;
    irp->FileObject = f;
    st = call_driver(f->DeviceObject, irp);
    if (iosb) *iosb = irp->IoStatus;
    ObDereferenceObject(f);
    return st;
}
NTSTATUS NtQueryDirectoryFile(HANDLE File, HANDLE Event, PVOID Apc, PVOID ApcContext, PIO_STATUS_BLOCK Iosb,
                              PVOID Buffer, ULONG Length, ULONG Class, ULONG ReturnSingle,
                              PUNICODE_STRING Pattern, ULONG Restart)
{
    UNREFERENCED(Event); UNREFERENCED(Apc); UNREFERENCED(ApcContext); UNREFERENCED(ReturnSingle);
    UNREFERENCED(Pattern);
    IRP irp = { .MajorFunction = IRP_MJ_DIRECTORY_CONTROL, .Buffer = Buffer, .Length = Length,
                .Code = Class, .Disposition = Restart };
    return file_irp(File, &irp, Iosb);
}
NTSTATUS NtQueryInformationFile(HANDLE File, PIO_STATUS_BLOCK Iosb, PVOID Buffer, ULONG Length, ULONG Class)
{
    IRP irp = { .MajorFunction = IRP_MJ_QUERY_INFORMATION, .Buffer = Buffer, .Length = Length, .Code = Class };
    return file_irp(File, &irp, Iosb);
}
NTSTATUS NtSetInformationFile(HANDLE File, PIO_STATUS_BLOCK Iosb, PVOID Buffer, ULONG Length, ULONG Class)
{
    IRP irp = { .MajorFunction = IRP_MJ_SET_INFORMATION, .Buffer = Buffer, .Length = Length, .Code = Class };
    return file_irp(File, &irp, Iosb);
}
NTSTATUS NtDeviceIoControlFile(HANDLE File, HANDLE Event, PVOID Apc, PVOID ApcContext, PIO_STATUS_BLOCK Iosb,
                               ULONG Code, PVOID In, ULONG InLength, PVOID Out, ULONG OutLength)
{
    UNREFERENCED(Event); UNREFERENCED(Apc); UNREFERENCED(ApcContext);
    IRP irp = { .MajorFunction = IRP_MJ_DEVICE_CONTROL, .Buffer = In, .Length = InLength,
                .OutBuffer = Out, .OutLength = OutLength, .Code = Code };
    return file_irp(File, &irp, Iosb);
}
NTSTATUS NtLoadDriver(PUNICODE_STRING ServiceName)
{
    if (!ServiceName) return STATUS_INVALID_PARAMETER;
    if (!PsGetCurrentProcess()->IsAdmin) return STATUS_ACCESS_DENIED;
    char name[32], key[96], image[96], module[32];
    rtl_wide_to_ansi(name, sizeof(name), ServiceName->Buffer, ServiceName->Length / 2);
    rtl_snprintf(key, sizeof(key), "Services\\%s", name);
    NTSTATUS st = CmReadString(key, "ImagePath", image, sizeof(image));
    if (!NT_SUCCESS(st)) return st;
    rtl_snprintf(module, sizeof(module), "%s.sys", name);
    void *base;
    ULONG pages;
    ULONG_PTR entry;
    st = LdrLoadImage(image, 0, &base, &pages, &entry);
    if (!NT_SUCCESS(st)) return st;
    st = IoLoadDriver(module, entry);
    if (!NT_SUCCESS(st)) MmFreePages(base, pages);
    else LdrRecordModule(module, (ULONG_PTR)base, pages * PAGE_SIZE, TRUE);
    return st;
}
