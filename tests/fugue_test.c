/* Host test of drivers/fugue.c: mount an image built by tools/mkfugue.py (argv[1]) and read it back
 * through the driver's own IRP handlers. make test */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdarg.h>

static unsigned char *chip;
#define NOR_BASE ((const UCHAR *)chip)
#include <ddk.h>
#include <ntstatus.h>
#include "../drivers/fugue.c"

static HAL_BOARD board;
const HAL_BOARD *HalGetBoard(void) { return &board; }
int rtl_snprintf(char *o, size_t n, const char *f, ...)
{ va_list a; va_start(a, f); int r = vsnprintf(o, n, f, a); va_end(a); return r; }
void rtl_strcpy(char *d, const char *s, size_t cap) { snprintf(d, cap, "%s", s); }
int rtl_stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
PVOID ExAllocatePoolWithTag(ULONG n, ULONG t) { (void)t; return malloc(n); }
void ExFreePool(PVOID p) { free(p); }
static DEVICE_OBJECT devs[4];
static int ndev;
NTSTATUS IoCreateDevice(PDRIVER_OBJECT d, ULONG e, const char *n, PDEVICE_OBJECT *o)
{ (void)d; (void)e; (void)n; *o = &devs[ndev++]; return STATUS_SUCCESS; }
NTSTATUS IoCreateSymbolicLink(const char *l, const char *t) { (void)l; (void)t; return STATUS_SUCCESS; }
NTSTATUS IoCompleteRequest(PIRP i, NTSTATUS s, ULONG_PTR n) { i->IoStatus.Status = s; i->IoStatus.Information = n; return s; }

static DRIVER_OBJECT drv;
static int bad;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); bad++; } } while (0)

static NTSTATUS open(int vol, const char *name, ULONG opts, ULONG disp, FILE_OBJECT *f)
{
    IRP irp; memset(&irp, 0, sizeof irp); memset(f, 0, sizeof *f);
    f->DeviceObject = &devs[vol]; strcpy(f->Name, name); f->Options = opts;
    irp.FileObject = f; irp.Disposition = disp;
    return drv.MajorFunction[IRP_MJ_CREATE](&devs[vol], &irp);
}
static NTSTATUS rd(FILE_OBJECT *f, ULONG at, void *b, ULONG n, ULONG *got)
{
    IRP irp; memset(&irp, 0, sizeof irp);
    irp.FileObject = f; irp.Buffer = b; irp.Length = n; irp.ByteOffset = at;
    NTSTATUS s = drv.MajorFunction[IRP_MJ_READ](f->DeviceObject, &irp);
    *got = (ULONG)irp.IoStatus.Information; return s;
}
static void shut(FILE_OBJECT *f) { IRP irp; memset(&irp, 0, sizeof irp); irp.FileObject = f; drv.MajorFunction[IRP_MJ_CLOSE](f->DeviceObject, &irp); }
static NTSTATUS dir(FILE_OBJECT *f, FILE_DIRECTORY_INFORMATION *i, int restart)
{
    IRP irp; memset(&irp, 0, sizeof irp);
    irp.FileObject = f; irp.Buffer = i; irp.Length = sizeof *i; irp.Disposition = restart;
    return drv.MajorFunction[IRP_MJ_DIRECTORY_CONTROL](f->DeviceObject, &irp);
}
static void name_of(const FILE_DIRECTORY_INFORMATION *i, char *o)
{ for (ULONG k = 0; k < i->FileNameLength / 2; k++) o[k] = (char)i->FileName[k]; o[i->FileNameLength / 2] = 0; }

int main(int argc, char **argv)
{
    if (argc < 3) return 2;
    size_t total = 0x3860000u + 61u * 0x20000u;
    chip = malloc(total); memset(chip, 0xFF, total);
    FILE *fp = fopen(argv[1], "rb"); if (!fp) return 2;
    size_t n = fread(chip + 0x1A20000u, 1, 242u * 0x20000u, fp); fclose(fp);
    CHECK(n == 242u * 0x20000u);
    FILE *src = fopen(argv[2], "rb"); if (!src) return 2;
    static unsigned char want[1 << 20]; size_t wantLen = fread(want, 1, sizeof want, src); fclose(src);

    board.Id = BOARD_CP400;
    CHECK(DriverEntry(&drv) == STATUS_SUCCESS);

    FILE_OBJECT f; char text[64]; ULONG got;
    /* the report */
    CHECK(open(0, "", 0, FILE_OPEN, &f) == STATUS_SUCCESS);
    char rep[1536] = {0};
    CHECK(rd(&f, 0, rep, sizeof rep - 1, &got) == STATUS_SUCCESS);
    printf("%s", rep);
    CHECK(strstr(rep, "F: NOR+01A20000") && strstr(rep, "FAT16"));
    CHECK(strstr(rep, "E: NOR+03860000") && strstr(rep, "not mounted"));
    shut(&f);

    /* root listing */
    FILE_DIRECTORY_INFORMATION di; int seenLong = 0, seenDir = 0, seenA = 0, seenBig = 0;
    CHECK(open(0, "\\", FILE_DIRECTORY_FILE, FILE_OPEN, &f) == STATUS_SUCCESS);
    for (int k = 0, r = 1; k < 20; k++, r = 0) {
        if (dir(&f, &di, r) != STATUS_SUCCESS) break;
        name_of(&di, text); printf("  [%s] %u\n", text, di.EndOfFile);
        if (!strcmp(text, "Long File Name.txt")) seenLong = 1;
        if (!strcmp(text, "Neptune")) seenDir = di.FileAttributes == FILE_ATTRIBUTE_DIRECTORY;
        if (!strcasecmp(text, "a.txt")) seenA = 1;
        if (!strcasecmp(text, "big.bin")) seenBig = di.EndOfFile == wantLen;
    }
    CHECK(dir(&f, &di, 0) == STATUS_NO_MORE_FILES);
    CHECK(seenLong && seenDir && seenA && seenBig);
    shut(&f);

    /* subdirectory file, long name, big file across clusters */
    CHECK(open(0, "\\Neptune\\readme.txt", 0, FILE_OPEN, &f) == STATUS_SUCCESS);
    CHECK(rd(&f, 0, text, 63, &got) == STATUS_SUCCESS && got > 0);
    shut(&f);
    CHECK(open(0, "\\long file name.TXT", 0, FILE_OPEN, &f) == STATUS_SUCCESS);
    shut(&f);
    static unsigned char buf[1 << 20];
    CHECK(open(0, "\\big.bin", 0, FILE_OPEN, &f) == STATUS_SUCCESS);
    CHECK(rd(&f, 0, buf, sizeof buf, &got) == STATUS_SUCCESS && got == wantLen && !memcmp(buf, want, wantLen));
    CHECK(rd(&f, 5000, buf, 3000, &got) == STATUS_SUCCESS && got == 3000 && !memcmp(buf, want + 5000, 3000));
    CHECK(rd(&f, (ULONG)wantLen, buf, 10, &got) == STATUS_END_OF_FILE);
    shut(&f);

    /* read only */
    CHECK(open(0, "\\new.txt", 0, FILE_CREATE, &f) == STATUS_MEDIA_WRITE_PROTECTED);
    CHECK(open(0, "\\big.bin", 0, FILE_OVERWRITE_IF, &f) == STATUS_MEDIA_WRITE_PROTECTED);
    CHECK(open(0, "\\nothere", 0, FILE_OPEN, &f) == STATUS_OBJECT_NAME_NOT_FOUND);
    printf(bad ? "fugue_test: %d FAILED\n" : "fugue_test: ok\n", bad);
    return bad != 0;
}
