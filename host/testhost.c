/* A pretend host for QEMU: a few files in RAM behind the same HOST_OPS as the
 * real ones, with a descriptor table so that SELFTEST-style checks can see
 * that nothing stays open. It exercises gate, world switch and driver. */
#include "world.h"
#include <rtl.h>

#define FILES 8
#define CAPACITY 2048
typedef struct { char name[HOSTFS_NAME]; ULONG size; int used; UCHAR data[CAPACITY]; } TFILE;
static TFILE files[FILES];
static struct { int used, file; ULONG at; } fds[4];
static int finder, findAt;

static const char *leaf(const char *path) { return memcmp(path, "T:\\", 3) ? path : path + 3; }
static int lookup(const char *path)
{
    for (int i = 0; i < FILES; i++)
        if (files[i].used && !rtl_stricmp(files[i].name, leaf(path))) return i;
    return -1;
}
static int t_open(const char *path, int write)
{
    int f = lookup(path);
    (void)write;
    for (int i = 0; f >= 0 && i < 4; i++)
        if (!fds[i].used) { fds[i].used = 1; fds[i].file = f; fds[i].at = 0; return i; }
    return -1;
}
static int t_close(int fd)
{
    if (fd < 0 || fd >= 4 || !fds[fd].used) return -18;
    fds[fd].used = 0;
    return 0;
}
static int t_size(int fd) { return (int)files[fds[fd].file].size; }
static int t_seek(int fd, int at) { fds[fd].at = (ULONG)at; return (ULONG)at <= CAPACITY ? at : -1; }
static int t_read(int fd, void *b, int n)
{
    TFILE *f = &files[fds[fd].file];
    ULONG left = f->size > fds[fd].at ? f->size - fds[fd].at : 0;
    if ((ULONG)n > left) n = (int)left;
    memcpy(b, f->data + fds[fd].at, (size_t)n);
    fds[fd].at += (ULONG)n;
    return n;
}
static int t_write(int fd, const void *b, int n)
{
    TFILE *f = &files[fds[fd].file];
    if (fds[fd].at + (ULONG)n > CAPACITY) return -13;
    memcpy(f->data + fds[fd].at, b, (size_t)n);
    fds[fd].at += (ULONG)n;
    if (fds[fd].at > f->size) f->size = fds[fd].at;
    return n;
}
static int t_create(const char *path)
{
    if (lookup(path) >= 0) return -9;
    for (int i = 0; i < FILES; i++)
        if (!files[i].used) {
            files[i].used = 1;
            files[i].size = 0;
            rtl_strcpy(files[i].name, leaf(path), HOSTFS_NAME);
            return 0;
        }
    return -13;
}
static int t_remove(const char *path)
{
    int f = lookup(path);
    if (f < 0) return -14;
    files[f].used = 0;
    return 0;
}
static int t_mkdir(const char *path) { (void)path; return -2; }
static int emit(char *name, ULONG *kind, ULONG *size)
{
    while (findAt < FILES && !files[findAt].used) findAt++;
    if (findAt >= FILES) return -16;
    rtl_strcpy(name, files[findAt].name, HOSTFS_NAME);
    *kind = HOSTFS_FILE;
    *size = files[findAt].size;
    findAt++;
    return 0;
}
static int t_find_first(const char *pattern, int *h, char *name, ULONG *kind, ULONG *size)
{
    (void)pattern;
    if (finder) return -30;
    findAt = 0;
    if (emit(name, kind, size)) return -14;
    finder = 1;
    *h = 1;
    return 0;
}
static int t_find_next(int h, char *name, ULONG *kind, ULONG *size) { return h == 1 && finder ? emit(name, kind, size) : -18; }
static int t_find_close(int h)
{
    if (h != 1 || !finder) return -18;
    finder = 0;
    return 0;
}
static const HOST_OPS ops = { t_open, t_close, t_size, t_seek, t_read, t_write, t_create, t_remove, t_mkdir,
                              t_find_first, t_find_next, t_find_close };
static char path[HOSTFS_PATH_CAP];
static UCHAR bounce[HOSTFS_BOUNCE_CAP];
static HOST_VOLUME volume = { &ops, "T:", 1, path, bounce, 0, 0, 0 };

HOST_VOLUME *TestHostVolume(void)
{
    static const char hello[] = "Hello from the host file system.\n";
    t_create("T:\\HOST.TXT");
    memcpy(files[0].data, hello, sizeof(hello) - 1);
    files[0].size = sizeof(hello) - 1;
    return &volume;
}
