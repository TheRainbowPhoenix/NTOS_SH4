/* fugue.sys: READ ONLY. Casio's flash file system.
 *
 * What it does today: looks through the NOR for FAT boot sectors and reports
 * their geometry as text on \Device\Fugue0 (FSUTIL FSINFO). It has no write,
 * program or erase code.
 *
 * What it does not do: read files. Fugue moves clusters about, and finding
 * the current copy of a sector needs its remap table. The fygue add-in
 * (the source of the cluster kinds and metadata layout noted below) asks the
 * Casio firmware for that table; where it lives in flash is not decoded.
 * Under a host OS, use hostfs.sys (H:), which goes through Casio's driver.
 *   cluster kinds: data 0x11, file info 0x22, details 0x88
 *   metadata:      u8 mask[2] (mask[1]==0x0F), u32 age, u16 logical id,
 *                  u16 crc, 24 constant bytes, 3 x 0x5A, 3 ECC bytes */
#include <ddk.h>

#define NOR_BASE ((const UCHAR *)0xA0000000u)
#define NOR_SIZE (64u << 20)
#define FOUND_MAX 6

static char report[1024];
static ULONG reportLength;

static ULONG le16(const UCHAR *p) { return p[0] | (p[1] << 8); }
static ULONG le32(const UCHAR *p) { return le16(p) | (le16(p + 2) << 16); }

static void add(const char *line)
{
    ULONG n = (ULONG)strlen(line);
    if (n > sizeof(report) - reportLength) n = sizeof(report) - reportLength;
    memcpy(report + reportLength, line, n);
    reportLength += n;
}
static void scan(void)
{
    char line[128];
    ULONG found = 0;
    add("Fugue volume survey (read only)\n");
    for (ULONG at = 0; at < NOR_SIZE; at += 512) {
        const UCHAR *s = NOR_BASE + at;
        if (s[510] != 0x55 || s[511] != 0xAA || memcmp(s + 54, "FAT1", 4)) continue;
        ULONG bytes = le16(s + 11), sectors = le16(s + 19) ? le16(s + 19) : le32(s + 32);
        if (bytes < 512 || bytes > 4096 || (bytes & (bytes - 1)) || !s[13]) continue;
        if (found++ >= FOUND_MAX) continue;
        rtl_snprintf(line, sizeof(line), "FAT%s boot sector at NOR+%08X\n", s[58] == '2' ? "12" : "16", at);
        add(line);
        rtl_snprintf(line, sizeof(line), "  %u B/sector, %u sectors/cluster\n  %u sectors, %u root entries\n",
                     bytes, s[13], sectors, le16(s + 17));
        add(line);
    }
    rtl_snprintf(line, sizeof(line), "%u candidate(s). Files are not decoded.\n", found);
    add(line);
}
static NTSTATUS fugue_read(PDEVICE_OBJECT d, PIRP irp)
{
    UNREFERENCED(d);
    if (!reportLength) scan();
    if (irp->ByteOffset >= reportLength) return IoCompleteRequest(irp, STATUS_END_OF_FILE, 0);
    ULONG n = reportLength - irp->ByteOffset;
    if (n > irp->Length) n = irp->Length;
    memcpy(irp->Buffer, report + irp->ByteOffset, n);
    return IoCompleteRequest(irp, STATUS_SUCCESS, n);
}
DRIVER_ENTRY(fugue)
{
    PDEVICE_OBJECT dev;
    if (HalGetBoard()->Id != BOARD_CP400) return STATUS_NO_SUCH_DEVICE;
    Driver->MajorFunction[IRP_MJ_READ] = fugue_read;
    return IoCreateDevice(Driver, 0, "\\Device\\Fugue0", &dev);
}
