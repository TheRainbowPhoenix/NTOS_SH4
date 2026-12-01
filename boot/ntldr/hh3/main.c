/* neptune.hh3, the fx-CP400 stage0. The Casio OS stays resident and keeps
 * owning the storage memory:
 *   - RAM comes from Mem_Malloc, so nothing of the running OS is overwritten
 *     (its heap covers most of the 16 MiB);
 *   - Neptune reaches \fls0\Neptune (drive H:) through the host bridge;
 *   - SHUTDOWN gives the machine back and returns to the launcher.
 * NOT YET RUN ON HARDWARE. */
#include "../ntldr.h"
#include "../../../host/stage.h"
#include "os.h"

/* tests/loader/ rebuilds this file against a fake OS for QEMU */
#ifndef LOADER_BOARD
#define LOADER_BOARD BOARD_CP400
#define LOADER_HW (HW_SH7305 | HW_CP_PEN)
#endif

/* ---- the Casio file system behind HOST_OPS ---- */
static int h_open(const char *path, int write) { return os.File_Open(path, write ? 2 : 1); }
static int h_close(int fd) { return os.File_Close(fd) >= 0 ? 0 : -1; }
static int h_size(int fd)
{
    ULONG stat[8];
    return os.File_Fstat(fd, stat) < 0 ? -1 : (int)stat[1];
}
static int h_seek(int fd, int at) { return os.File_Lseek(fd, at, 0) < 0 ? -1 : at; }
static int h_read(int fd, void *b, int n) { return os.File_Read(fd, b, n); }
static int h_write(int fd, const void *b, int n) { return os.File_Write(fd, b, n); }
static int h_create(const char *path)
{
    int fd = os.File_Open(path, 2 | 4);
    if (fd < 0) return 1;
    return os.File_Close(fd) >= 0 ? 0 : HOST_CREATE_UNCLOSED;
}
static int h_remove(const char *path) { return os.File_Remove(path) < 0; }
static int h_mkdir(const char *path) { return os.File_Mkdir(path) < 0; }

static USHORT wide[HOSTFS_PATH_CAP], found[264];
static CASIO_FIND info;
static void result(char *name, ULONG *kind, ULONG *size)
{
    ULONG i = 0;
    for (; found[i] && i + 1 < HOSTFS_NAME; i++) name[i] = found[i] < 128 ? (char)found[i] : '?';
    name[i] = 0;
    *kind = info.type == 5 ? HOSTFS_DIR : HOSTFS_FILE;
    *size = info.size;
}
static int h_find_first(const char *pattern, int *handle, char *name, ULONG *kind, ULONG *size)
{
    ULONG i = 0;
    for (; pattern[i] && i + 1 < HOSTFS_PATH_CAP; i++) wide[i] = (UCHAR)pattern[i];
    wide[i] = 0;
    if (os.File_FindFirst(wide, handle, found, &info) != 0) return -1;
    result(name, kind, size);
    return 0;
}
static int h_find_next(int handle, char *name, ULONG *kind, ULONG *size)
{
    if (os.File_FindNext(handle, found, &info) != 0) return -1;
    result(name, kind, size);
    return 0;
}
static int h_find_close(int handle) { return os.File_FindClose(handle) >= 0 ? 0 : -1; }

static const HOST_OPS ops = { h_open, h_close, h_size, h_seek, h_read, h_write, h_create, h_remove, h_mkdir,
                              h_find_first, h_find_next, h_find_close };
static char path[HOSTFS_PATH_CAP] __attribute__((aligned(4)));
static UCHAR bounce[HOSTFS_BOUNCE_CAP] __attribute__((aligned(4)));
/* Casio OS paths start with one backslash (two give "device not mounted") */
static HOST_VOLUME volume = { &ops, "\\fls0\\Neptune", 0, path, bounce, 0, 0, 0 };

/* ---- the loader's own small needs ---- */
/* Waits for keys to be let go, but not for ever: a switch or sensor can hold
 * a bit of the matrix high on a real machine. */
static void keys_released(void)
{
    USHORT w[6];
    for (int i = 0; i < 400000; i++) {
        HalKeyScan(w);
        if (!(w[0] | w[1] | w[2] | w[3] | w[4] | w[5])) return;
    }
}
/* a message on the OS's own screen, until a key is pressed */
static void complain(const char *what)
{
    USHORT w[6];
    os.LCD_ClearScreen();
    os.Debug_Printf(0, 0, 0, 0, "Neptune cannot start:");
    os.Debug_Printf(0, 2, 0, 0, what);
    os.Debug_Printf(0, 4, 0, 0, "Press a key.");
    os.LCD_Refresh();
    keys_released();
    USHORT before[6];
    HalKeyScan(before);
    for (int pressed = 0; !pressed;) {          /* a key that was not down */
        HalKeyScan(w);
        for (int i = 0; i < 6; i++) pressed |= w[i] & ~before[i];
    }
    keys_released();
}
/* whole file into buffer; bytes read, or -1. One open, one close. */
static int read_image(const char *name, UCHAR *buffer, ULONG room)
{
    int fd = os.File_Open(name, 1);
    if (fd < 0) return -1;
    int size = h_size(fd), done = 0;
    if (size > 0 && (ULONG)size <= room)
        while (done < size) {
            int part = size - done > 4096 ? 4096 : size - done;
            int n = os.File_Read(fd, buffer + done, part);
            if (n <= 0 || n > part) break;
            done += n;
        }
    if (h_close(fd) != 0) return -1;
    return size > 0 && done == size ? size : -1;
}

int hh3_main(int argc, char **argv, char **envp)
{
    UNREFERENCED(argc);
    UNREFERENCED(argv);
    if (!OsInitialize(envp)) return 0;          /* unknown OS: touch nothing */
    HalBoard = HalQueryBoard(LOADER_BOARD);

    static const ULONG sizes[] = { 6u << 20, 4u << 20, 3u << 20, 2u << 20 };
    UCHAR *region = 0;
    ULONG bytes = 0;
    for (ULONG i = 0; !region && i < ARRAYSIZE(sizes); i++) region = os.Mem_Malloc(bytes = sizes[i]);
    if (!region || (ULONG)region < 0x8C000000u || (ULONG)region + bytes > 0x8D000000u) {
        complain("not enough memory");
        if (region) os.Mem_Free(region);
        return 0;
    }
    UCHAR *image = (UCHAR *)(((ULONG)region + 31) & ~31u);
    int size = read_image("\\fls0\\Neptune\\NEPTUNE.IMG", image, bytes / 2);
    if (size < 0) size = read_image("\\fls0\\NEPTUNE.IMG", image, bytes / 2);
    if (size < 0) complain("\\fls0\\Neptune\\NEPTUNE.IMG");
    else {
        BOOT_REQUEST r = { LOADER_BOARD, image, (ULONG)size,
                           PAGE_ALIGN_UP((ULONG)image + (ULONG)size), ((ULONG)region + bytes) & ~4095u, 0 };
        keys_released();                        /* the launcher's EXE */
        HostBoot(&r, &volume, HOST_HH3, "ClassPad Casio OS", LOADER_HW);
        keys_released();
    }
    os.Mem_Free(region);
    os.LCD_Refresh();
    return 0;
}
