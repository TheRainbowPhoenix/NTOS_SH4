/* EX-word stage1. The firmware stays resident and keeps owning storage:
 *   - Neptune lives in the checked OS arena; A8500 stage1 is in its legacy separate slot;
 *   - the firmware's MMU entries are saved, replaced by Neptune's, and put
 *     back around every file call and on exit (host/world.c);
 *   - drive H: is the add-in's own folder, flat: no subfolders. */
#include "../ntldr.h"
#include "../../../host/stage.h"
#include "exword.h"
#include "arena.h"

/* tests/loader/ rebuilds this file against a fake firmware for QEMU */
#ifndef LOADER_HW
#define LOADER_HW (HW_SH7305 | HW_EXWORD_PEN)
#endif

#ifdef NEPTUNE_DIAG
#include "../../../hal/sh/mark.h"
#define MARK(n) do { if (LOADER_HW) mark_stage(n); } while (0)
#else
#define MARK(n) ((void)0)
#endif

int fw_create(const char *path, int type);
int fw_delete(const char *path);
int fw_open(const char *path, int mode);                /* 1 read, 2 write */
int fw_close(int fd);
int fw_filesize(int fd);
int fw_seek(int fd, int offset, int whence);
int fw_read(int fd, void *buffer, int n);
int fw_write(int fd, const void *buffer, int n);
int fw_findfirst(const char *pattern, int *handle, char *name, ULONG *kind);
int fw_findnext(int handle, char *name, ULONG *kind);
int fw_findclose(int handle);

static char *found;                     /* EXWORD_NAME_CAP bytes in the .d01 */

static int h_open(const char *path, int write) { return fw_open(path, write ? 2 : 1); }
static int h_close(int fd) { return fw_close(fd) >= 0 ? 0 : -1; }
static int h_size(int fd) { return fw_filesize(fd); }
static int h_seek(int fd, int at) { return fw_seek(fd, at, 0) < 0 ? -1 : at; }
static int h_read(int fd, void *b, int n) { return fw_read(fd, b, n); }
/* the firmware need not return a count: any success wrote everything */
static int h_write(int fd, const void *b, int n) { return fw_write(fd, b, n) < 0 ? -1 : n; }
static int h_create(const char *path) { return fw_create(path, 1) < 0; }
static int h_remove(const char *path) { return fw_delete(path) < 0; }
static int h_mkdir(const char *path) { UNREFERENCED(path); return 1; }
static void result(char *name, ULONG *kind, ULONG *size, ULONG native)
{
    rtl_strcpy(name, found, HOSTFS_NAME);
    *kind = native == 5 ? HOSTFS_DIR : HOSTFS_FILE;
    *size = 0;                          /* listings do not carry sizes */
}
static int h_find_first(const char *pattern, int *handle, char *name, ULONG *kind, ULONG *size)
{
    ULONG native = 0;
    found[0] = 0;
    if (fw_findfirst(pattern, handle, found, &native) < 0) return -1;
    result(name, kind, size, native);
    return 0;
}
static int h_find_next(int handle, char *name, ULONG *kind, ULONG *size)
{
    ULONG native = 0;
    found[0] = 0;
    if (fw_findnext(handle, found, &native) < 0) return -1;
    result(name, kind, size, native);
    return 0;
}
static int h_find_close(int handle) { return fw_findclose(handle) >= 0 ? 0 : -1; }
static const HOST_OPS ops = { h_open, h_close, h_size, h_seek, h_read, h_write, h_create, h_remove, h_mkdir,
                              h_find_first, h_find_next, h_find_close };
static HOST_VOLUME volume;

/* Where the transfer tool puts an add-in's files, as Edelweiss searches for
 * them: the drive roots below, then the application's folder, then _CONTENT.
 * Card 1 is where a dictionary shows "In Card1". */
static const char *const roots[] = {
    "\\\\drv0", "\\\\drv0\\CASIO", "\\\\crd0\\CASIO", "\\\\crd1\\CASIO", "\\\\crd0", "\\\\crd1",
};
/* NTOSH: installed in place of the NTOS add-in */
static const char *const apps[] = { "NEPTU", "NTOSH" };
#define FOLDERS (ARRAYSIZE(roots) * ARRAYSIZE(apps) * 2)
static void folder_name(char *out, ULONG i)
{
    ULONG content = i % 2, app = i / 2 % ARRAYSIZE(apps), root = i / 2 / ARRAYSIZE(apps);
    rtl_snprintf(out, HOSTFS_PATH_CAP, "%s\\%s%s", roots[root], apps[app], content ? "" : "\\_CONTENT");
}

/* Waits for keys to be let go, but not for ever: on real dictionaries a
 * switch or sensor can hold a bit of the matrix high, and an emulator's never
 * does. What is still down is returned. */
static void keys_released(USHORT w[6])
{
    for (int i = 0; i < 400000; i++) {
        HalKeyScan(w);
        if (!(w[0] | w[1] | w[2] | w[3] | w[4] | w[5])) return;
    }
}
/* NEPTUNE.IMG of one folder into buffer: size, 0 if not there, -1 if bad.
 * The firmware only ever sees the add-in's own scratch memory. */
static int read_image(const char *folder, char *path, UCHAR *bounce, UCHAR *buffer, ULONG room)
{
    /* the firmware's file system may be case sensitive and uploads often lower-case names */
    static const char *const names[] = { "NEPTUNE.IMG", "neptune.img", "Neptune.img", "Neptune.IMG", "neptune.IMG", "NEPTUNE.img" };
    int fd = -1;
    for (int n = 0; fd < 0 && n < 6; n++) {
        rtl_snprintf(path, HOSTFS_PATH_CAP, "%s\\%s", folder, names[n]);
        fd = fw_open(path, 1);
    }
    if (fd < 0) return 0;
    int size = fw_filesize(fd), done = 0;
    if (size > 0 && (ULONG)size <= room)
        while (done < size) {
            int part = size - done > HOSTFS_BOUNCE_CAP ? HOSTFS_BOUNCE_CAP : size - done;
            int n = fw_read(fd, bounce, part);
            if (n <= 0 || n > part) break;
            memcpy(buffer + done, bounce, (size_t)n);
            done += n;
        }
    if (fw_close(fd) < 0) return -1;
    return size > 0 && done == size ? size : -1;
}

/* how large NEPTUNE.IMG may be: 384 KiB in a 1 MiB arena, 1.25 MiB once the arena is 3 MiB (A8500 and D6600) */
static ULONG image_room(const EXWORD_ARGS *a)
{
    ULONG arena = a->ArenaEnd - a->ArenaStart;
    if (arena >= 0x800000u) return 0x600000u;       /* ExQlem test builds: the whole development image (6 MiB of the 9 MiB arena) */
    if (arena >= 0x300000u) return 0x140000u;
    if (arena >= 0x200000u) return 0xA0000u;
    return 0x60000u;
}

const char *stage1_main(const EXWORD_ARGS *a)
{
    HalBoard = HalQueryBoard(a->Board);
    found = a->Name;
    /* The A8500 stage lives outside the OS arena, so it need not consume
     * 48 KiB of it. Legacy harnesses and D6600 keep stage1 at the base. */
    ULONG reserve = !a->StageBase || a->StageBase == a->ArenaStart ? EXWORD_STAGE_BYTES : 0;
    if (a->ArenaStart >= a->ArenaEnd || a->ArenaEnd - a->ArenaStart <= reserve)
        return "invalid EX-word OS arena";
    UCHAR *image = (UCHAR *)(a->ArenaStart + reserve);
    static char folder[HOSTFS_PATH_CAP];
    char line[96];
    int size = 0;
    for (ULONG i = 0; !size && i < FOLDERS; i++) {
        folder_name(folder, i);
        size = read_image(folder, a->Path, a->Bounce, image, image_room(a));
    }
    if (size <= 0) {
        if (a->Say && !size) {                  /* say where it looked */
            a->Say(13, "looked for NEPTUNE.IMG in <root>\\NEPTU\\_CONTENT and <root>\\NEPTU,");
            a->Say(14, "roots: drv0, drv0\\CASIO, crd0\\CASIO, crd1\\CASIO, crd0, crd1");
        }
        return size ? "NEPTUNE.IMG could not be read" : "no NEPTUNE.IMG found beside the add-in";
    }
    if (a->Say) {
        rtl_snprintf(line, sizeof(line), "4 NEPTUNE.IMG read from %s", folder);
        a->Say(4, line);
    }

    MARK(5);                                    /* image read */
    volume.ops = &ops;
    volume.root = folder;
    volume.flat = 1;
    volume.path = a->Path;
    volume.bounce = a->Bounce;
    BOOT_REQUEST r = { a->Board, image, (ULONG)size, PAGE_ALIGN_UP((ULONG)image + (ULONG)size), a->ArenaEnd, 0 };
    r.ReclaimImage = 1;
    if (a->Board == BOARD_EXWORD_A8500 && a->ExtraBase >= EXWORD_A8500_EXTRA_START &&
        a->ExtraTop <= EXWORD_A8500_EXTRA_END && a->ExtraTop > a->ExtraBase &&
        !((a->ExtraBase | a->ExtraTop) & 4095u)) {
        r.ExtraBase = a->ExtraBase;
        r.ExtraTop = a->ExtraTop;
    }
    USHORT held[6];
    keys_released(held);
    if (a->Say) {
        rtl_snprintf(line, sizeof(line), "5 keys %04X %04X %04X %04X %04X %04X",
                     held[0], held[1], held[2], held[3], held[4], held[5]);
        a->Say(5, line);
        a->Say(6, "6 taking over the machine (if this stays, report it)");
    }
    MARK(6);                                    /* about to take over */
    HostBoot(&r, &volume, HOST_EXWORD, "EX-word firmware", LOADER_HW);
    keys_released(held);
    return 0;
}
