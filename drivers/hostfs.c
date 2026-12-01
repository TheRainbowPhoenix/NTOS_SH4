/* hostfs.sys: \Device\HostFs (drive H:), the files of the system that started
 * Neptune. A file object holds only a path and an offset; every operation is a
 * complete open-transfer-close on the host side (sdk/include/hostfs.h), so
 * closing - or never closing - a Neptune handle cannot leave a host file open. */
#include <ddk.h>
#include <hostfs.h>

#define TAG 0x74736F48u
typedef struct { ULONG kind, size; char path[96]; } HFILE;

static const HOST_BRIDGE *bridge;

/* Request, path and data all live in pool: untranslated memory. */
typedef struct { HOSTFS_REQUEST r; char path[128]; UCHAR data[512]; } CALL;

static NTSTATUS call(CALL *c, ULONG op, const char *path, ULONG offset, ULONG length, ULONG index)
{
    memset(&c->r, 0, sizeof(c->r));
    rtl_strcpy(c->path, path, sizeof(c->path));
    c->r.Op = op;
    c->r.Path = c->path;
    c->r.Offset = offset;
    c->r.Length = length;
    c->r.Buffer = length ? c->data : 0;
    c->r.Index = index;
    return bridge->Call(&c->r);
}
static NTSTATUS finish(PIRP irp, CALL *c, NTSTATUS st, ULONG_PTR information)
{
    if (c) ExFreePool(c);
    return IoCompleteRequest(irp, st, information);
}
static NTSTATUS h_create(PDEVICE_OBJECT d, PIRP irp)
{
    UNREFERENCED(d);
    FILE_OBJECT *f = irp->FileObject;
    ULONG disposition = irp->Disposition, information = 0;
    CALL *c = ExAllocatePoolWithTag(sizeof(*c), TAG);
    HFILE *h = ExAllocatePoolWithTag(sizeof(*h), TAG);
    if (!c || !h || strlen(f->Name) >= sizeof(h->path)) {
        if (h) ExFreePool(h);
        return finish(irp, c, STATUS_NO_MEMORY, 0);
    }
    rtl_strcpy(h->path, f->Name, sizeof(h->path));
    NTSTATUS st = call(c, HOSTOP_STAT, h->path, 0, 0, 0);
    if (NT_SUCCESS(st)) {
        h->kind = c->r.Kind;
        h->size = c->r.Size;
        if (disposition == FILE_CREATE) st = STATUS_OBJECT_NAME_COLLISION;
        else if ((f->Options & FILE_DIRECTORY_FILE) && h->kind != HOSTFS_DIR) st = STATUS_NOT_A_DIRECTORY;
        else if (h->kind == HOSTFS_FILE && (disposition == FILE_OVERWRITE_IF || disposition == FILE_SUPERSEDE)) {
            st = call(c, HOSTOP_DELETE, h->path, 0, 0, 0);
            if (NT_SUCCESS(st)) st = call(c, HOSTOP_CREATE, h->path, 0, 0, 0);
            h->size = 0;
        }
    } else if (st == STATUS_OBJECT_NAME_NOT_FOUND && disposition != FILE_OPEN) {
        int dir = (f->Options & FILE_DIRECTORY_FILE) != 0;
        st = call(c, dir ? HOSTOP_MKDIR : HOSTOP_CREATE, h->path, 0, 0, 0);
        h->kind = dir ? HOSTFS_DIR : HOSTFS_FILE;
        h->size = 0;
        information = 2;
    }
    if (NT_SUCCESS(st)) f->FsContext = h;
    else ExFreePool(h);
    return finish(irp, c, st, information);
}
static NTSTATUS h_close(PDEVICE_OBJECT d, PIRP irp)
{
    UNREFERENCED(d);
    ExFreePool(irp->FileObject->FsContext);    /* nothing to close on the host */
    return IoCompleteRequest(irp, STATUS_SUCCESS, 0);
}
static NTSTATUS h_transfer(PDEVICE_OBJECT d, PIRP irp)
{
    UNREFERENCED(d);
    HFILE *h = irp->FileObject->FsContext;
    int write = irp->MajorFunction == IRP_MJ_WRITE;
    if (h->kind != HOSTFS_FILE) return IoCompleteRequest(irp, STATUS_FILE_IS_A_DIRECTORY, 0);
    CALL *c = ExAllocatePoolWithTag(sizeof(*c), TAG);
    if (!c) return IoCompleteRequest(irp, STATUS_NO_MEMORY, 0);
    NTSTATUS st = STATUS_SUCCESS;
    ULONG done = 0;
    while (done < irp->Length) {
        ULONG part = irp->Length - done;
        if (part > sizeof(c->data)) part = sizeof(c->data);
        if (write) memcpy(c->data, (UCHAR *)irp->Buffer + done, part);
        st = call(c, write ? HOSTOP_WRITE : HOSTOP_READ, h->path, irp->ByteOffset + done, part, 0);
        if (!NT_SUCCESS(st)) break;
        if (!write) memcpy((UCHAR *)irp->Buffer + done, c->data, c->r.Transferred);
        done += c->r.Transferred;
        if (c->r.Transferred < part) break;
    }
    if (NT_SUCCESS(st) && !write && !done && irp->Length) st = STATUS_END_OF_FILE;
    if (write && irp->ByteOffset + done > h->size) h->size = irp->ByteOffset + done;
    return finish(irp, c, st, done);
}
static NTSTATUS h_query(PDEVICE_OBJECT d, PIRP irp)
{
    UNREFERENCED(d);
    HFILE *h = irp->FileObject->FsContext;
    FILE_STANDARD_INFORMATION *i = irp->Buffer;
    if (irp->Code != FileStandardInformation) return IoCompleteRequest(irp, STATUS_INVALID_INFO_CLASS, 0);
    if (irp->Length < sizeof(*i)) return IoCompleteRequest(irp, STATUS_BUFFER_TOO_SMALL, 0);
    i->AllocationSize = i->EndOfFile = h->size;
    i->Attributes = h->kind == HOSTFS_DIR ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
    return IoCompleteRequest(irp, STATUS_SUCCESS, sizeof(*i));
}
static NTSTATUS h_set(PDEVICE_OBJECT d, PIRP irp)
{
    UNREFERENCED(d);
    HFILE *h = irp->FileObject->FsContext;
    if (irp->Code == FilePositionInformation && irp->Length >= 4) {
        irp->FileObject->CurrentByteOffset = *(ULONG *)irp->Buffer;
        return IoCompleteRequest(irp, STATUS_SUCCESS, 0);
    }
    if (irp->Code != FileDispositionInformation) return IoCompleteRequest(irp, STATUS_INVALID_INFO_CLASS, 0);
    CALL *c = ExAllocatePoolWithTag(sizeof(*c), TAG);
    if (!c) return IoCompleteRequest(irp, STATUS_NO_MEMORY, 0);
    return finish(irp, c, call(c, HOSTOP_DELETE, h->path, 0, 0, 0), 0);
}
static NTSTATUS h_directory(PDEVICE_OBJECT d, PIRP irp)
{
    UNREFERENCED(d);
    FILE_OBJECT *f = irp->FileObject;
    HFILE *h = f->FsContext;
    FILE_DIRECTORY_INFORMATION *i = irp->Buffer;
    if (h->kind != HOSTFS_DIR) return IoCompleteRequest(irp, STATUS_NOT_A_DIRECTORY, 0);
    if (irp->Length < sizeof(*i)) return IoCompleteRequest(irp, STATUS_BUFFER_TOO_SMALL, 0);
    if (irp->Disposition) f->DirIndex = 0;
    CALL *c = ExAllocatePoolWithTag(sizeof(*c), TAG);
    if (!c) return IoCompleteRequest(irp, STATUS_NO_MEMORY, 0);
    NTSTATUS st = call(c, HOSTOP_LIST, h->path, 0, 0, f->DirIndex);
    if (!NT_SUCCESS(st)) return finish(irp, c, st, 0);
    f->DirIndex++;
    i->FileAttributes = c->r.Kind == HOSTFS_DIR ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
    i->EndOfFile = c->r.Size;
    ULONG len = 0;
    while (c->r.Name[len] && len < ARRAYSIZE(i->FileName) - 1) i->FileName[len] = (UCHAR)c->r.Name[len], len++;
    i->FileName[len] = 0;
    i->FileNameLength = len * 2;
    return finish(irp, c, STATUS_SUCCESS, sizeof(*i));
}
DRIVER_ENTRY(hostfs)
{
    bridge = IoGetHostBridge();
    if (!bridge) return STATUS_NO_SUCH_DEVICE;
    PDEVICE_OBJECT dev;
    Driver->MajorFunction[IRP_MJ_CREATE] = h_create;
    Driver->MajorFunction[IRP_MJ_CLOSE] = h_close;
    Driver->MajorFunction[IRP_MJ_READ] = h_transfer;
    Driver->MajorFunction[IRP_MJ_WRITE] = h_transfer;
    Driver->MajorFunction[IRP_MJ_QUERY_INFORMATION] = h_query;
    Driver->MajorFunction[IRP_MJ_SET_INFORMATION] = h_set;
    Driver->MajorFunction[IRP_MJ_DIRECTORY_CONTROL] = h_directory;
    NTSTATUS st = IoCreateDevice(Driver, 0, "\\Device\\HostFs", &dev);
    if (NT_SUCCESS(st)) st = IoCreateSymbolicLink("\\??\\H:", "\\Device\\HostFs");
    return st;
}
