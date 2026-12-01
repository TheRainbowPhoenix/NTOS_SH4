/* QEMU: boot/ntldr/hh3/main.c as it ships, over a fake Casio OS. */
#include "fakefs.h"
#include "../../boot/ntldr/hh3/os.h"
#include <rtl.h>

int hh3_main(int argc, char **argv, char **envp);
CASIO_OS os;
static int allocated, freed;

static void *m_alloc(unsigned n) { if (n > (6u << 20) || allocated != freed) return 0; allocated++; return (void *)0x8C200000u; }
static void m_free(void *p) { if (p == (void *)0x8C200000u) freed++; }
static void nothing(void) { }
static void printf_(unsigned x, unsigned y, int i, int z, const char *fmt, ...)
{
    for (; *fmt; fmt++) HalDebugPutc(*fmt);
    HalDebugPutc('\n');
}
static int casio_path(const char *p) { return p[0] == '\\' && p[1] != '\\'; }
static int f_open(const char *path, int flags)
{
    if (!casio_path(path)) return -7;           /* ENOVOLUME */
    if (flags & 4 && FakeCreate(path)) return -1;
    return FakeOpen(path, flags & 2);
}
static int f_fstat(int fd, void *stat)
{
    ULONG *w = stat;
    int size = FakeSize(fd);
    w[1] = (ULONG)size;
    return size < 0 ? -1 : 0;
}
static int f_lseek(int fd, int at, int whence) { return whence ? -1 : FakeSeek(fd, at); }
static int f_mkdir(const char *path) { return -1; }
static void wide(USHORT *to, const char *from) { while ((*to++ = (UCHAR)*from++) != 0) ; }
static int f_first(const USHORT *pattern, int *handle, USHORT *name, CASIO_FIND *info)
{
    char narrow[160];
    ULONG i = 0, size;
    const char *leaf;
    for (; pattern[i] && i + 1 < sizeof(narrow); i++) narrow[i] = (char)pattern[i];
    narrow[i] = 0;
    if (!casio_path(narrow)) return -7;
    if (FakeFindFirst(narrow, handle, &leaf, &size)) return -1;
    wide(name, leaf);
    info->type = 1;
    info->size = size;
    return 0;
}
static int f_next(int handle, USHORT *name, CASIO_FIND *info)
{
    const char *leaf;
    ULONG size;
    if (FakeFindNext(handle, &leaf, &size)) return -1;
    wide(name, leaf);
    info->type = 1;
    info->size = size;
    return 0;
}
int OsInitialize(char **envp)
{
    os.Mem_Malloc = m_alloc;       os.Mem_Free = m_free;
    os.LCD_Refresh = nothing;       os.LCD_ClearScreen = nothing;   os.Debug_Printf = printf_;
    os.File_Open = f_open;          os.File_Close = FakeClose;      os.File_Fstat = f_fstat;
    os.File_Lseek = f_lseek;        os.File_Read = FakeRead;        os.File_Write = FakeWrite;
    os.File_Remove = FakeRemove;    os.File_Mkdir = f_mkdir;        os.File_FindFirst = f_first;
    os.File_FindNext = f_next;      os.File_FindClose = FakeFindClose;
    return 1;
}
void stage_main(void)
{
    static const char hello[] = "Hello from the fake Casio file system.\n";
    *(volatile USHORT *)0xFFE80008 = 0x30;
    FakeAdd("\\fls0\\Neptune\\NEPTUNE.IMG", boot_image, (ULONG)(boot_image_end - boot_image));
    FakeAdd("\\fls0\\Neptune\\HOST.TXT", hello, sizeof(hello) - 1);
    hh3_main(0, 0, 0);
    FakeReport();
    const char *p = allocated == 1 && freed == 1 ? "hh3 loader returned, its memory freed\r\n" : "MEMORY NOT FREED\r\n";
    while (*p) HalDebugPutc(*p++);
    for (;;) __asm__ volatile("sleep");
}
