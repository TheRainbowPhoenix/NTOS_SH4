/* EX-word stage1. The firmware stays resident and keeps owning storage:
 *   - Neptune lives entirely in the 1 MiB arena the .d01 checked;
 *   - the firmware's MMU entries are saved, replaced by Neptune's, and put
 *     back around every file call and on exit (host/world.c);
 *   - drive H: is the add-in's own folder, flat: no subfolders. */
#include "../ntldr.h"
#include "../../../host/stage.h"
#include "exword.h"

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

static const char *const folders[] = {
    "\\\\drv0\\NEPTU\\_CONTENT", "\\\\drv0\\CASIO\\NEPTU\\_CONTENT",
    "\\\\crd0\\NEPTU\\_CONTENT", "\\\\crd0\\CASIO\\NEPTU\\_CONTENT",
    /* installed in place of the NTOS add-in */
    "\\\\drv0\\NTOSH\\_CONTENT", "\\\\drv0\\CASIO\\NTOSH\\_CONTENT",
    "\\\\crd0\\NTOSH\\_CONTENT", "\\\\crd0\\CASIO\\NTOSH\\_CONTENT",
};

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
    rtl_snprintf(path, HOSTFS_PATH_CAP, "%s\\NEPTUNE.IMG", folder);
    int fd = fw_open(path, 1);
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

const char *stage1_main(const EXWORD_ARGS *a)
{
    HalBoard = HalQueryBoard(a->Board);
    found = a->Name;
    UCHAR *image = (UCHAR *)(a->ArenaStart + 0xC000);
    const char *folder = 0;
    int size = 0;
    for (ULONG i = 0; !size && i < ARRAYSIZE(folders); i++) {
        size = read_image(folders[i], a->Path, a->Bounce, image, 0x60000);
        folder = folders[i];
    }
    if (size <= 0) return size ? "NEPTUNE.IMG could not be read" : "no NEPTUNE.IMG beside the add-in";
    char line[96];
    if (a->Say) {
        rtl_snprintf(line, sizeof(line), "4 NEPTUNE.IMG read, %u bytes", (ULONG)size);
        a->Say(4, line);
    }

    MARK(5);                                    /* image read */
    volume.ops = &ops;
    volume.root = folder;
    volume.flat = 1;
    volume.path = a->Path;
    volume.bounce = a->Bounce;
    BOOT_REQUEST r = { a->Board, image, (ULONG)size, PAGE_ALIGN_UP((ULONG)image + (ULONG)size), a->ArenaEnd, 0 };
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
