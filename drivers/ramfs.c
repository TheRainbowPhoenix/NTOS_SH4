/* ramfs.sys: a writable in-memory file system, filled from the boot image.
 * It stands in for real storage until flash/fugue can be read (M5). */
#include <ddk.h>
#include <loader.h>

typedef struct node {
    struct node *parent, *child, *next;
    char name[48];
    UCHAR *data;
    ULONG size, capacity, dir, readonlyData, opens, deletePending, deny;
    ULONG backing, offset;             /* 1: TCPACK.IMG; 2: flat EXE; 3: NEPTUNE.IMG */
} NODE;
static NODE root = { .dir = 1 };
#define TAG 0x52614673u
#define TCPK_MAGIC 0x5443504Bu
#define TC_PACK "TCPACK.IMG"
#define STORAGE_CHUNK 4096u

/* Firmware calls must use untranslated request/data addresses. Only this
 * small transient bounce lives in RAM, not the contents of TCPACK.IMG.
 * Never call this from the UTLB exception handler. */
typedef struct {
    HOSTFS_REQUEST r;
    char path[64];
    UCHAR bytes[STORAGE_CHUNK];
} STORAGE_CALL;

static NTSTATUS storage_read(const char *path, ULONG at, void *out, ULONG len, ULONG *fileSize)
{
    const HOST_BRIDGE *host = IoGetHostBridge();
    if (!host || host->Kind != HOST_EXWORD) return STATUS_NO_SUCH_DEVICE;
    STORAGE_CALL *c = ExAllocatePoolWithTag(sizeof(*c), TAG);
    if (!c) return STATUS_NO_MEMORY;
    rtl_strcpy(c->path, path, sizeof(c->path));
    NTSTATUS st = STATUS_SUCCESS;
    while (len) {
        ULONG part = len < STORAGE_CHUNK ? len : STORAGE_CHUNK;
        memset(&c->r, 0, sizeof(c->r));
        c->r.Op = HOSTOP_READ;
        c->r.Path = c->path;
        c->r.Offset = at;
        c->r.Length = part;
        c->r.Buffer = c->bytes;
        st = host->Call(&c->r);
        if (!NT_SUCCESS(st)) break;
        if (fileSize) *fileSize = c->r.Size;
        if (c->r.Transferred != part) { st = STATUS_END_OF_FILE; break; }
        memcpy(out, c->bytes, part);
        out = (UCHAR *)out + part;
        at += part;
        len -= part;
    }
    ExFreePool(c);
    return st;
}

static NTSTATUS read_backed(NODE *n, ULONG at, void *out, ULONG len)
{
    return storage_read(n->backing == 1 ? TC_PACK : n->backing == 3 ? "NEPTUNE.IMG" : n->name,
                        n->offset + at, out, len, 0);
}

static NODE *find(NODE *dir, const char *name)
{
    for (NODE *n = dir->child; n; n = n->next)
        if (!rtl_stricmp(n->name, name)) return n;
    return 0;
}
static NODE *add(NODE *dir, const char *name, ULONG isDir)
{
    NODE *n = ExAllocatePoolWithTag(sizeof(*n), TAG);
    if (!n) return 0;
    rtl_strcpy(n->name, name, sizeof(n->name));
    n->parent = dir;
    n->dir = isDir;
    /* append, so listings keep creation order */
    NODE **p = &dir->child;
    while (*p) p = &(*p)->next;
    *p = n;
    return n;
}
static void destroy(NODE *n)
{
    NODE **p = &n->parent->child;
    while (*p != n) p = &(*p)->next;
    *p = n->next;
    if (n->data && !n->readonlyData) ExFreePool(n->data);
    ExFreePool(n);
}
/* Walks all but the last component. leaf is "" for the root. */
static NTSTATUS walk(const char *path, NODE **dir, char *leaf, ULONG cap)
{
    NODE *d = &root;
    leaf[0] = 0;
    while (*path == '\\') path++;
    while (*path) {
        ULONG n = 0;
        while (path[n] && path[n] != '\\' && n + 1 < cap) leaf[n] = path[n], n++;
        leaf[n] = 0;
        if (path[n] && path[n] != '\\') return STATUS_OBJECT_NAME_INVALID;
        path += n;
        while (*path == '\\') path++;
        if (!*path) break;
        d = find(d, leaf);
        if (!d || !d->dir) return STATUS_OBJECT_PATH_NOT_FOUND;
    }
    *dir = d;
    return STATUS_SUCCESS;
}
static NTSTATUS fs_create(PDEVICE_OBJECT dev, PIRP irp)
{
    UNREFERENCED(dev);
    FILE_OBJECT *f = irp->FileObject;
    NODE *dir, *n;
    char leaf[48];
    NTSTATUS st = walk(f->Name, &dir, leaf, sizeof(leaf));
    if (!NT_SUCCESS(st)) return IoCompleteRequest(irp, st, 0);
    n = leaf[0] ? find(dir, leaf) : dir;
    ULONG d = irp->Disposition, wantDir = f->Options & FILE_DIRECTORY_FILE;
    if (n) {
        if (d == FILE_CREATE) return IoCompleteRequest(irp, STATUS_OBJECT_NAME_COLLISION, 0);
        if (wantDir && !n->dir) return IoCompleteRequest(irp, STATUS_NOT_A_DIRECTORY, 0);
        if (!n->dir && (d == FILE_SUPERSEDE || d == FILE_OVERWRITE_IF)) {
            if (n->deny & ACL_DENY_WRITE) return IoCompleteRequest(irp, STATUS_ACCESS_DENIED, 0);
            n->size = 0;
        }
    } else {
        if (d == FILE_OPEN) return IoCompleteRequest(irp, STATUS_OBJECT_NAME_NOT_FOUND, 0);
        n = add(dir, leaf, wantDir != 0);
        if (!n) return IoCompleteRequest(irp, STATUS_NO_MEMORY, 0);
    }
    n->opens++;
    f->FsContext = n;
    return IoCompleteRequest(irp, STATUS_SUCCESS, 0);
}
static NTSTATUS fs_close(PDEVICE_OBJECT dev, PIRP irp)
{
    UNREFERENCED(dev);
    NODE *n = irp->FileObject->FsContext;
    if (!--n->opens && n->deletePending) destroy(n);
    return IoCompleteRequest(irp, STATUS_SUCCESS, 0);
}
static NTSTATUS fs_read(PDEVICE_OBJECT dev, PIRP irp)
{
    UNREFERENCED(dev);
    NODE *n = irp->FileObject->FsContext;
    if (n->dir) return IoCompleteRequest(irp, STATUS_FILE_IS_A_DIRECTORY, 0);
    if (n->deny & ACL_DENY_READ) return IoCompleteRequest(irp, STATUS_ACCESS_DENIED, 0);
    if (irp->ByteOffset >= n->size) return IoCompleteRequest(irp, irp->Length ? STATUS_END_OF_FILE : STATUS_SUCCESS, 0);
    ULONG count = n->size - irp->ByteOffset;
    if (count > irp->Length) count = irp->Length;
    if (n->backing) {
        NTSTATUS st = read_backed(n, irp->ByteOffset, irp->Buffer, count);
        if (!NT_SUCCESS(st)) return IoCompleteRequest(irp, st, 0);
    } else memcpy(irp->Buffer, n->data + irp->ByteOffset, count);
    return IoCompleteRequest(irp, STATUS_SUCCESS, count);
}
static NTSTATUS reserve(NODE *n, ULONG need)
{
    if (need <= n->capacity && !n->readonlyData) return STATUS_SUCCESS;
    ULONG cap = (need + 511) & ~511u;
    /* grow geometrically: small sequential writes must not free and re-allocate (fragment) the pool every 512 bytes */
    if (n->capacity && cap < n->capacity * 2 && n->capacity * 2 <= (1u << 20)) cap = n->capacity * 2;
    else if (!n->capacity && cap < 4096) cap = 4096;
    UCHAR *p = ExAllocatePoolWithTag(cap, TAG);
    if (!p) return STATUS_NO_MEMORY;
    if (n->size) {
        if (n->backing) {
            NTSTATUS st = read_backed(n, 0, p, n->size);
            if (!NT_SUCCESS(st)) { ExFreePool(p); return st; }
        } else memcpy(p, n->data, n->size);
    }
    if (n->data && !n->readonlyData) ExFreePool(n->data);
    n->data = p;
    n->capacity = cap;
    n->readonlyData = n->backing = n->offset = 0;
    return STATUS_SUCCESS;
}
static NTSTATUS fs_write(PDEVICE_OBJECT dev, PIRP irp)
{
    UNREFERENCED(dev);
    NODE *n = irp->FileObject->FsContext;
    if (n->dir) return IoCompleteRequest(irp, STATUS_FILE_IS_A_DIRECTORY, 0);
    if (n->deny & ACL_DENY_WRITE) return IoCompleteRequest(irp, STATUS_ACCESS_DENIED, 0);
    ULONG end = irp->ByteOffset + irp->Length;
    if (end < irp->ByteOffset || end > (1u << 20)) return IoCompleteRequest(irp, STATUS_INSUFFICIENT_RESOURCES, 0);
    NTSTATUS st = reserve(n, end > n->size ? end : n->size);
    if (!NT_SUCCESS(st)) return IoCompleteRequest(irp, st, 0);
    memcpy(n->data + irp->ByteOffset, irp->Buffer, irp->Length);
    if (end > n->size) n->size = end;
    return IoCompleteRequest(irp, STATUS_SUCCESS, irp->Length);
}
static NTSTATUS fs_query(PDEVICE_OBJECT dev, PIRP irp)
{
    UNREFERENCED(dev);
    NODE *n = irp->FileObject->FsContext;
    FILE_STANDARD_INFORMATION *i = irp->Buffer;
    if (irp->Code == FileSecurityInformationNeptune) {
        SECURITY_DESCRIPTOR_LITE *sd = irp->Buffer;
        if (irp->Length < sizeof(*sd)) return IoCompleteRequest(irp, STATUS_BUFFER_TOO_SMALL, 0);
        sd->OwnerId = 0;
        sd->Mode = n->deny;
        return IoCompleteRequest(irp, STATUS_SUCCESS, sizeof(*sd));
    }
    if (irp->Code != FileStandardInformation) return IoCompleteRequest(irp, STATUS_INVALID_INFO_CLASS, 0);
    if (irp->Length < sizeof(*i)) return IoCompleteRequest(irp, STATUS_BUFFER_TOO_SMALL, 0);
    i->AllocationSize = n->capacity ? n->capacity : n->size;
    i->EndOfFile = n->size;
    i->Attributes = n->dir ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
    return IoCompleteRequest(irp, STATUS_SUCCESS, sizeof(*i));
}
static NTSTATUS fs_set(PDEVICE_OBJECT dev, PIRP irp)
{
    UNREFERENCED(dev);
    FILE_OBJECT *f = irp->FileObject;
    NODE *n = f->FsContext;
    if (irp->Code == FileSecurityInformationNeptune && irp->Length >= sizeof(SECURITY_DESCRIPTOR_LITE)) {
        n->deny = ((const SECURITY_DESCRIPTOR_LITE *)irp->Buffer)->Mode & ACL_DENY_ALL;
    } else if (irp->Code == FileDispositionInformation) {
        if (n->deny & ACL_DENY_DELETE) return IoCompleteRequest(irp, STATUS_ACCESS_DENIED, 0);
        if (n == &root) return IoCompleteRequest(irp, STATUS_ACCESS_DENIED, 0);
        if (n->child) return IoCompleteRequest(irp, STATUS_DIRECTORY_NOT_EMPTY, 0);
        n->deletePending = 1;
    } else if (irp->Code == FilePositionInformation && irp->Length >= 4) {
        f->CurrentByteOffset = *(ULONG *)irp->Buffer;
    } else return IoCompleteRequest(irp, STATUS_INVALID_INFO_CLASS, 0);
    return IoCompleteRequest(irp, STATUS_SUCCESS, 0);
}
static NTSTATUS fs_directory(PDEVICE_OBJECT dev, PIRP irp)
{
    UNREFERENCED(dev);
    FILE_OBJECT *f = irp->FileObject;
    NODE *n = f->FsContext;
    FILE_DIRECTORY_INFORMATION *i = irp->Buffer;
    if (!n->dir) return IoCompleteRequest(irp, STATUS_NOT_A_DIRECTORY, 0);
    if (irp->Length < sizeof(*i)) return IoCompleteRequest(irp, STATUS_BUFFER_TOO_SMALL, 0);
    if (irp->Disposition) f->DirIndex = 0;
    NODE *c = n->child;
    for (ULONG k = 0; c && k < f->DirIndex; k++) c = c->next;
    if (!c) return IoCompleteRequest(irp, STATUS_NO_MORE_FILES, 0);
    f->DirIndex++;
    i->FileAttributes = c->dir ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
    i->EndOfFile = c->size;
    ULONG len = 0;
    while (c->name[len] && len < ARRAYSIZE(i->FileName) - 1) i->FileName[len] = (UCHAR)c->name[len], len++;
    i->FileName[len] = 0;
    i->FileNameLength = len * 2;
    return IoCompleteRequest(irp, STATUS_SUCCESS, sizeof(*i));
}
static void finish_boot_nodes(NODE *dir, int released)
{
    for (NODE *n = dir->child; n; n = n->next) {
        if (n->dir) finish_boot_nodes(n, released);
        else if (n->backing == 3) {
            if (released) n->data = 0;
            else n->backing = n->offset = 0;
        }
    }
}
static void populate(void)
{
    const void *base;
    ULONG size;
    IoGetBootImage(&base, &size);
    const NIMG_HEADER *h = base;
    if (!base || size < sizeof(*h) || h->Magic != NIMG_MAGIC ||
        h->Count > (size-sizeof(*h))/sizeof(NIMG_ENTRY)) return;
    /* Probe the exact boot file on the same host volume before switching
     * away from the resident copy. If the check or release fails, retain RAM. */
    NIMG_HEADER disk;
    ULONG diskSize = 0;
    int backed = NT_SUCCESS(storage_read("NEPTUNE.IMG", 0, &disk, sizeof(disk), &diskSize)) &&
                 diskSize == size && disk.Magic == h->Magic && disk.Count == h->Count;
    const NIMG_ENTRY *e = (const NIMG_ENTRY *)(h + 1);
    for (ULONG i = 0; i < h->Count; i++) {
        if (e[i].Offset > size || e[i].Size > size-e[i].Offset) goto failed;
        NODE *dir = &root;
        const char *p = e[i].Path;
        while (*p == '\\') p++;
        for (;;) {
            char part[48];
            ULONG n = 0;
            while (p[n] && p[n] != '\\' && n + 1 < sizeof(part)) part[n] = p[n], n++;
            part[n] = 0;
            NODE *c = find(dir, part);
            if (!c) c = add(dir, part, p[n] == '\\');
            if (!c) goto failed;
            if (!p[n]) {
                /* files point into the image until first written */
                c->data = (UCHAR *)base + e[i].Offset;
                c->size = e[i].Size;
                c->readonlyData = 1;
                if (backed) { c->backing = 3; c->offset = e[i].Offset; }
                break;
            }
            dir = c;
            p += n + 1;
        }
    }
    if (backed) {
        int released = IoReleaseBootImage();
        finish_boot_nodes(&root, released);
        DbgPrint("Boot image storage backing: %s (%u KiB)\n", released ? "released RAM" : "retained RAM", size / 1024);
    }
    return;
failed:
    if (backed) finish_boot_nodes(&root, 0);
}
/* The pack is a flat firmware file, but presents the ordinary C:\TC
 * directory tree. Offset zero is a reference to a separate H:\*.EXE.
 * Validate the complete bounded directory before installing any nodes. */
static int tc_entry_valid(const NIMG_ENTRY *e, ULONG start, ULONG size)
{
    const char *p = e->Path;
    ULONG n = 0;
    while (n < sizeof(e->Path) && p[n]) n++;
    if (n < 7 || n == sizeof(e->Path) || memcmp(p, "\\TC\\", 4)) return 0;
    ULONG part = 0;
    for (ULONG i = 4; i <= n; i++) {
        char c = p[i];
        if (!c || c == '\\') {
            if (!part || part > 47 || (part == 1 && p[i-1] == '.') ||
                (part == 2 && p[i-2] == '.' && p[i-1] == '.')) return 0;
            part = 0;
        } else {
            if ((UCHAR)c < 32 || c == ':' || c == '/' || c == '*' || c == '?' || c == '"') return 0;
            part++;
        }
    }
    if (e->Offset) return e->Offset >= start && !(e->Offset & 31) &&
                         e->Offset <= size && e->Size <= size - e->Offset;
    if (memcmp(p, "\\TC\\BIN\\", 8) || n <= 12 || n > 20 || !e->Size) return 0;
    for (ULONG i = 8; i < n; i++) if (p[i] == '\\') return 0;
    return !rtl_stricmp(p + n - 4, ".EXE");
}
static void mount_tc(void)
{
    const HOST_BRIDGE *host = IoGetHostBridge();
    if (!host || host->Kind != HOST_EXWORD) return;
    NIMG_HEADER h;
    ULONG size = 0;
    NTSTATUS st = storage_read(TC_PACK, 0, &h, sizeof(h), &size);
    if (!NT_SUCCESS(st)) {
        DbgPrint("TC storage: cannot read H:\\TCPACK.IMG (%08X); SDK not mounted.\n", st);
        return;                                  /* old/bare package without external TC */
    }
    if (h.Magic != TCPK_MAGIC || !h.Count || h.Count > 512 ||
        size < sizeof(h) + h.Count * sizeof(NIMG_ENTRY)) {
        DbgPrint("TC storage: invalid TCPACK.IMG header; SDK not mounted.\n");
        return;
    }
    ULONG bytes = h.Count * sizeof(NIMG_ENTRY);
    NIMG_ENTRY *table = ExAllocatePoolWithTag(bytes, TAG);
    if (!table) return;
    st = storage_read(TC_PACK, sizeof(h), table, bytes, 0);
    if (!NT_SUCCESS(st)) goto end;
    for (ULONG i = 0; i < h.Count; i++) {
        if (!tc_entry_valid(&table[i], sizeof(h) + bytes, size)) goto end;
        for (ULONG j = 0; j < i; j++)
            if (!rtl_stricmp(table[i].Path, table[j].Path)) goto end;
    }
    for (ULONG i = 0; i < h.Count; i++) {
        NODE *dir = &root;
        const char *p = table[i].Path + 1;
        for (;;) {
            char name[48];
            ULONG n = 0;
            while (p[n] && p[n] != '\\') name[n] = p[n], n++;
            name[n] = 0;
            NODE *c = find(dir, name);
            if (!c) c = add(dir, name, p[n] != 0);
            if (!c) goto end;
            if (!p[n]) {
                if (c->dir || c->data || c->backing) goto end;
                c->size = table[i].Size;
                c->readonlyData = 1;
                c->backing = table[i].Offset ? 1 : 2;
                c->offset = table[i].Offset;
                break;
            }
            if (!c->dir) goto end;
            dir = c;
            p += n + 1;
        }
    }
end:
    ExFreePool(table);
}

DRIVER_ENTRY(ramfs)
{
    PDEVICE_OBJECT dev;
    Driver->MajorFunction[IRP_MJ_CREATE] = fs_create;
    Driver->MajorFunction[IRP_MJ_CLOSE] = fs_close;
    Driver->MajorFunction[IRP_MJ_READ] = fs_read;
    Driver->MajorFunction[IRP_MJ_WRITE] = fs_write;
    Driver->MajorFunction[IRP_MJ_QUERY_INFORMATION] = fs_query;
    Driver->MajorFunction[IRP_MJ_SET_INFORMATION] = fs_set;
    Driver->MajorFunction[IRP_MJ_DIRECTORY_CONTROL] = fs_directory;
    populate();
    mount_tc();
    NTSTATUS st = IoCreateDevice(Driver, 0, "\\Device\\Ramdisk0", &dev);
    if (NT_SUCCESS(st)) st = IoCreateSymbolicLink("\\??\\C:", "\\Device\\Ramdisk0");
    return st;
}
