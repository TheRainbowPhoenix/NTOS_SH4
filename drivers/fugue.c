/* fugue.sys: READ ONLY. Casio's flash file system, as F: and E:.
 *
 *   F:  "storage memory" (\fls0): NOR 0x1A20000, 242 sectors of 128 KiB
 *   E:  the eActivity volume:     NOR 0x3860000,  61 sectors
 *
 * Fugue is a log-structured layer: a 4 KiB logical cluster may be anywhere in
 * the flash and old copies are left behind. fugue_map.h (from wince-classpad)
 * scans the records and says where the live copy of each cluster is; on top
 * of that block device sits an ordinary FAT12/FAT16 volume, read here with
 * long names. Nothing in this file writes, programs or erases the flash, and
 * every create-or-change request is refused: Casio's OS must find the volume
 * exactly as it left it. FSUTIL FSINFO (open "\Device\Fugue0" with no path)
 * prints what was found, or why a window could not be mounted. */
#include <ddk.h>
#include "fugue_map.h"

#define TAG 0x6775664Eu
#ifndef NOR_BASE
#define NOR_BASE ((const UCHAR *)0xA0000000u)
#endif
#define LFN_MAX 128

typedef struct {
    const char *letter, *device;
    ULONG chipOffset, sectors;
    PDEVICE_OBJECT dev;
    int state;                                  /* 0 not tried, 1 mounted, -1 failed */
    const char *why;
    CLASSPAD_FUGUE map;
    USHORT *loc;
    ULONG part, spc, reserved, nfats, rootEntries, fatSectors, total, rootLba, dataLba, clusters;
    int bits;
} VOL;
static VOL vols[2] = {
    { "F:", "\\Device\\Fugue0", 0x1A20000u, 242 },
    { "E:", "\\Device\\Fugue1", 0x3860000u, 61 },
};
static UCHAR erased[512];

typedef struct { VOL *v; ULONG kind, first, size, pos; } FCTX;      /* kind: 0 report, 1 file, 2 dir */
enum { K_REPORT, K_FILE, K_DIR };

static ULONG le16(const UCHAR *p) { return p[0] | (ULONG)p[1] << 8; }
static ULONG le32(const UCHAR *p) { return le16(p) | le16(p + 2) << 16; }

static const UCHAR *blk(VOL *v, ULONG lba)
{
    const UCHAR *p = ClasspadFugueCluster(&v->map, lba / CLASSPAD_FUGUE_BLOCKS_PER_PAGE);
    return p ? p + (lba % CLASSPAD_FUGUE_BLOCKS_PER_PAGE) * 512 : erased;
}
static int boot_sector_ok(const UCHAR *b)
{
    return b[510] == 0x55 && b[511] == 0xAA && (b[0] == 0xEB || b[0] == 0xE9) && le16(b + 11) == 512 && b[13];
}
static void mount(VOL *v)
{
    if (v->state) return;
    v->state = -1;
    memset(erased, 0xFF, sizeof(erased));
    ULONG slots = v->sectors * CLASSPAD_FUGUE_DATA_SLOTS;
    v->loc = ExAllocatePoolWithTag(slots * sizeof(USHORT), TAG);
    ULONG *ver = ExAllocatePoolWithTag(slots * sizeof(ULONG), TAG);
    if (!v->loc || !ver) { v->why = "out of memory"; goto done; }
    ClasspadFugueScan(&v->map, NOR_BASE + v->chipOffset, v->sectors, v->loc, ver, slots);
    if (!v->map.live) { v->why = "no Fugue records in this window"; goto done; }
    v->part = 0;
    const UCHAR *b = blk(v, 0);
    if (!boot_sector_ok(b) && v->map.blocks) {  /* an MBR: its first partition */
        const UCHAR *m = blk(v, 0);
        v->part = le32(m + 454);
        b = blk(v, v->part);
    }
    if (!boot_sector_ok(b)) { v->why = "no FAT boot sector (not formatted, or wiped)"; goto done; }
    v->spc = b[13];
    v->reserved = le16(b + 14);
    v->nfats = b[16];
    v->rootEntries = le16(b + 17);
    v->total = le16(b + 19) ? le16(b + 19) : le32(b + 32);
    v->fatSectors = le16(b + 22);
    if (!v->fatSectors || !v->nfats || !v->total) { v->why = "FAT32 or damaged boot sector"; goto done; }
    v->rootLba = v->part + v->reserved + v->nfats * v->fatSectors;
    v->dataLba = v->rootLba + (v->rootEntries * 32 + 511) / 512;
    v->clusters = (v->total - (v->dataLba - v->part)) / v->spc;
    v->bits = v->clusters < 4085 ? 12 : 16;
    v->state = 1;
done:
    if (ver) ExFreePool(ver);
    if (v->state != 1 && v->loc) ExFreePool(v->loc), v->loc = 0;
}

/* ---- FAT ---- */
static UCHAR fat_byte(VOL *v, ULONG offset)
{
    return blk(v, v->part + v->reserved + offset / 512)[offset % 512];
}
static ULONG fat_next(VOL *v, ULONG c)
{
    if (v->bits == 16) return fat_byte(v, c * 2) | (ULONG)fat_byte(v, c * 2 + 1) << 8;
    ULONG at = c + c / 2, w = fat_byte(v, at) | (ULONG)fat_byte(v, at + 1) << 8;
    return c & 1 ? w >> 4 : w & 0xFFF;
}
static int fat_end(VOL *v, ULONG c) { return c < 2 || c >= v->clusters + 2 || c >= (v->bits == 16 ? 0xFFF8u : 0xFF8u); }
static const UCHAR *cluster_sector(VOL *v, ULONG c, ULONG n)
{
    return blk(v, v->dataLba + (c - 2) * v->spc + n);
}

/* directory entry number i of the directory starting at cluster 'first' (0: root) */
static const UCHAR *dir_entry(VOL *v, ULONG first, ULONG i)
{
    if (!first) return i < v->rootEntries ? blk(v, v->rootLba + i / 16) + i % 16 * 32 : 0;
    ULONG perCluster = v->spc * 16, c = first;
    for (ULONG n = i / perCluster; n; n--) {
        c = fat_next(v, c);
        if (fat_end(v, c)) return 0;
    }
    return cluster_sector(v, c, i % perCluster / 16) + i % 16 * 32;
}
typedef struct { char name[LFN_MAX]; ULONG attr, first, size; } DENT;
/* the next real entry at or after *i; 1 found, 0 end of directory */
static int dir_next(VOL *v, ULONG first, ULONG *i, DENT *d)
{
    char lfn[LFN_MAX];
    int haveLfn = 0;
    for (;; ++*i) {
        const UCHAR *e = dir_entry(v, first, *i);
        if (!e || e[0] == 0) return 0;
        if (e[0] == 0xE5) { haveLfn = 0; continue; }
        if (e[11] == 0x0F) {                    /* a piece of a long name */
            static const UCHAR at[13] = { 1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30 };
            ULONG order = e[0] & 0x3F;
            if (e[0] & 0x40) { memset(lfn, 0, sizeof(lfn)); haveLfn = 1; }
            if (haveLfn && order >= 1 && order * 13 < LFN_MAX)
                for (int k = 0; k < 13; k++) {
                    ULONG ch = le16(e + at[k]);
                    if (ch == 0 || ch == 0xFFFF) break;
                    lfn[(order - 1) * 13 + (ULONG)k] = ch < 128 ? (char)ch : '?';
                }
            continue;
        }
        if (e[11] & 0x08 || e[0] == '.') { haveLfn = 0; continue; }     /* the label, "." and ".." */
        if (haveLfn && lfn[0]) rtl_strcpy(d->name, lfn, sizeof(d->name));
        else {
            ULONG n = 0;
            for (int k = 0; k < 11 && n < sizeof(d->name) - 2; k++) {
                if (e[k] == ' ') { if (k < 8) k = 7; continue; }
                if (k == 8) d->name[n++] = '.';
                UCHAR ch = e[k];
                int lower = k < 8 ? e[12] & 8 : e[12] & 16;      /* the NT lower-case flags */
                d->name[n++] = (char)(lower && ch >= 'A' && ch <= 'Z' ? ch | 0x20 : ch);
            }
            d->name[n] = 0;
        }
        haveLfn = 0;
        d->attr = e[11];
        d->first = le16(e + 26);
        d->size = le32(e + 28);
        return 1;
    }
}
static int lookup(VOL *v, const char *path, ULONG *kind, ULONG *first, ULONG *size)
{
    *kind = K_DIR; *first = 0; *size = 0;
    while (*path) {
        while (*path == '\\' || *path == '/') path++;
        if (!*path) break;
        char part[LFN_MAX];
        ULONG n = 0;
        while (*path && *path != '\\' && *path != '/' && n < sizeof(part) - 1) part[n++] = *path++;
        part[n] = 0;
        if (*kind != K_DIR) return 0;
        DENT d;
        ULONG i = 0;
        int found = 0;
        while (!found && dir_next(v, *first, &i, &d)) {
            if (!rtl_stricmp(d.name, part)) found = 1;
            i++;
        }
        if (!found) return 0;
        *kind = d.attr & 0x10 ? K_DIR : K_FILE;
        *first = d.first;
        *size = d.attr & 0x10 ? 0 : d.size;
    }
    return 1;
}

/* ---- the report (FSUTIL FSINFO) ---- */
static char report[1536];
static ULONG reportLength;
static void add(const char *line)
{
    ULONG n = (ULONG)strlen(line);
    if (n > sizeof(report) - reportLength) n = sizeof(report) - reportLength;
    memcpy(report + reportLength, line, n);
    reportLength += n;
}
static void make_report(void)
{
    char line[128];
    reportLength = 0;
    add("Fugue volumes (read only)\n");
    for (int k = 0; k < 2; k++) {
        VOL *v = &vols[k];
        mount(v);
        rtl_snprintf(line, sizeof(line), "%s NOR+%08X, %u sectors: ", v->letter, v->chipOffset, v->sectors);
        add(line);
        if (v->state != 1) {
            rtl_snprintf(line, sizeof(line), "not mounted: %s\n", v->why ? v->why : "?");
            add(line);
            if (v->loc || v->map.live) continue;
            continue;
        }
        rtl_snprintf(line, sizeof(line), "FAT%u\n  %u live clusters, %u records, %u rejected\n", (ULONG)v->bits,
                     v->map.live, v->map.records, v->map.rejected);
        add(line);
        rtl_snprintf(line, sizeof(line), "  512 B/sector, %u sectors/cluster, %u sectors, %u root entries\n",
                     v->spc, v->total, v->rootEntries);
        add(line);
    }
}

/* ---- the driver ---- */
static VOL *vol_of(PIRP irp)
{
    for (int k = 0; k < 2; k++)
        if (irp->FileObject->DeviceObject == vols[k].dev) return &vols[k];
    return 0;
}
static NTSTATUS f_create(PDEVICE_OBJECT d, PIRP irp)
{
    UNREFERENCED(d);
    FILE_OBJECT *f = irp->FileObject;
    VOL *v = vol_of(irp);
    if (!v) return IoCompleteRequest(irp, STATUS_NO_SUCH_DEVICE, 0);
    FCTX *c = ExAllocatePoolWithTag(sizeof(*c), TAG);
    if (!c) return IoCompleteRequest(irp, STATUS_NO_MEMORY, 0);
    memset(c, 0, sizeof(*c));
    c->v = v;
    int rootOnly = !f->Name[0] || (!f->Name[1] && (f->Name[0] == '\\' || f->Name[0] == '/'));
    if (rootOnly && !(f->Options & FILE_DIRECTORY_FILE)) {      /* the report: FSUTIL FSINFO */
        c->kind = K_REPORT;
        f->FsContext = c;
        return IoCompleteRequest(irp, STATUS_SUCCESS, 1);
    }
    mount(v);
    NTSTATUS st = STATUS_SUCCESS;
    ULONG kind = 0, first = 0, size = 0;
    if (v->state != 1) st = STATUS_NO_SUCH_DEVICE;
    else if (!lookup(v, f->Name, &kind, &first, &size)) st = irp->Disposition == FILE_OPEN ? STATUS_OBJECT_NAME_NOT_FOUND : STATUS_MEDIA_WRITE_PROTECTED;
    else if (irp->Disposition == FILE_CREATE) st = STATUS_OBJECT_NAME_COLLISION;
    else if (irp->Disposition == FILE_OVERWRITE_IF || irp->Disposition == FILE_SUPERSEDE) st = STATUS_MEDIA_WRITE_PROTECTED;
    else if ((f->Options & FILE_DIRECTORY_FILE) && kind != K_DIR) st = STATUS_NOT_A_DIRECTORY;
    if (!NT_SUCCESS(st)) { ExFreePool(c); return IoCompleteRequest(irp, st, 0); }
    c->kind = kind; c->first = first; c->size = size;
    f->FsContext = c;
    return IoCompleteRequest(irp, STATUS_SUCCESS, 1);
}
static NTSTATUS f_close(PDEVICE_OBJECT d, PIRP irp)
{
    UNREFERENCED(d);
    ExFreePool(irp->FileObject->FsContext);
    return IoCompleteRequest(irp, STATUS_SUCCESS, 0);
}
static NTSTATUS f_read(PDEVICE_OBJECT d, PIRP irp)
{
    UNREFERENCED(d);
    FCTX *c = irp->FileObject->FsContext;
    if (c->kind == K_REPORT) {
        if (!reportLength) make_report();
        if (irp->ByteOffset >= reportLength) { reportLength = 0; return IoCompleteRequest(irp, STATUS_END_OF_FILE, 0); }
        ULONG n = reportLength - irp->ByteOffset;
        if (n > irp->Length) n = irp->Length;
        memcpy(irp->Buffer, report + irp->ByteOffset, n);
        return IoCompleteRequest(irp, STATUS_SUCCESS, n);
    }
    if (c->kind != K_FILE) return IoCompleteRequest(irp, STATUS_FILE_IS_A_DIRECTORY, 0);
    VOL *v = c->v;
    ULONG at = irp->ByteOffset, done = 0, perCluster = v->spc * 512, cl = c->first;
    if (at >= c->size) return IoCompleteRequest(irp, STATUS_END_OF_FILE, 0);
    for (ULONG n = at / perCluster; n && !fat_end(v, cl); n--) cl = fat_next(v, cl);
    while (done < irp->Length && at < c->size && !fat_end(v, cl)) {
        ULONG inCluster = at % perCluster, sector = inCluster / 512, inSector = inCluster % 512;
        ULONG n = 512 - inSector;
        if (n > irp->Length - done) n = irp->Length - done;
        if (n > c->size - at) n = c->size - at;
        memcpy((UCHAR *)irp->Buffer + done, cluster_sector(v, cl, sector) + inSector, n);
        done += n;
        at += n;
        if (at % perCluster == 0) cl = fat_next(v, cl);
    }
    return IoCompleteRequest(irp, done ? STATUS_SUCCESS : STATUS_END_OF_FILE, done);
}
static NTSTATUS f_query(PDEVICE_OBJECT d, PIRP irp)
{
    UNREFERENCED(d);
    FCTX *c = irp->FileObject->FsContext;
    FILE_STANDARD_INFORMATION *i = irp->Buffer;
    if (irp->Code != FileStandardInformation) return IoCompleteRequest(irp, STATUS_INVALID_INFO_CLASS, 0);
    if (irp->Length < sizeof(*i)) return IoCompleteRequest(irp, STATUS_BUFFER_TOO_SMALL, 0);
    i->AllocationSize = i->EndOfFile = c->size;
    i->Attributes = c->kind == K_DIR ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
    return IoCompleteRequest(irp, STATUS_SUCCESS, sizeof(*i));
}
static NTSTATUS f_set(PDEVICE_OBJECT d, PIRP irp)
{
    UNREFERENCED(d);
    if (irp->Code == FilePositionInformation && irp->Length >= 4) {
        irp->FileObject->CurrentByteOffset = *(ULONG *)irp->Buffer;
        return IoCompleteRequest(irp, STATUS_SUCCESS, 0);
    }
    return IoCompleteRequest(irp, STATUS_MEDIA_WRITE_PROTECTED, 0);   /* delete, rename, truncate */
}
static NTSTATUS f_directory(PDEVICE_OBJECT d, PIRP irp)
{
    UNREFERENCED(d);
    FILE_OBJECT *f = irp->FileObject;
    FCTX *c = f->FsContext;
    FILE_DIRECTORY_INFORMATION *i = irp->Buffer;
    if (c->kind != K_DIR) return IoCompleteRequest(irp, STATUS_NOT_A_DIRECTORY, 0);
    if (irp->Length < sizeof(*i)) return IoCompleteRequest(irp, STATUS_BUFFER_TOO_SMALL, 0);
    if (irp->Disposition) c->pos = 0;
    DENT e;
    if (!dir_next(c->v, c->first, &c->pos, &e)) return IoCompleteRequest(irp, STATUS_NO_MORE_FILES, 0);
    c->pos++;
    i->FileAttributes = e.attr & 0x10 ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
    i->EndOfFile = e.attr & 0x10 ? 0 : e.size;
    ULONG len = 0;
    while (e.name[len] && len < ARRAYSIZE(i->FileName) - 1) i->FileName[len] = (UCHAR)e.name[len], len++;
    i->FileName[len] = 0;
    i->FileNameLength = len * 2;
    return IoCompleteRequest(irp, STATUS_SUCCESS, sizeof(*i));
}
DRIVER_ENTRY(fugue)
{
    if (HalGetBoard()->Id != BOARD_CP400) return STATUS_NO_SUCH_DEVICE;
    Driver->MajorFunction[IRP_MJ_CREATE] = f_create;
    Driver->MajorFunction[IRP_MJ_CLOSE] = f_close;
    Driver->MajorFunction[IRP_MJ_READ] = f_read;
    Driver->MajorFunction[IRP_MJ_QUERY_INFORMATION] = f_query;
    Driver->MajorFunction[IRP_MJ_SET_INFORMATION] = f_set;
    Driver->MajorFunction[IRP_MJ_DIRECTORY_CONTROL] = f_directory;
    for (int k = 0; k < 2; k++) {
        NTSTATUS st = IoCreateDevice(Driver, 0, vols[k].device, &vols[k].dev);
        if (!NT_SUCCESS(st)) return st;
        char link[16];
        rtl_snprintf(link, sizeof(link), "\\??\\%s", vols[k].letter);
        st = IoCreateSymbolicLink(link, vols[k].device);
        if (!NT_SUCCESS(st)) return st;
    }
    return STATUS_SUCCESS;
}
