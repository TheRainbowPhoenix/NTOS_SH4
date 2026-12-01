/* QEMU: boot/ntldr/exword/stage1.c as it ships, over a fake firmware, linked
 * into the QEMU stage and given the same 1 MiB arena budget as an A8500. */
#include "fakefs.h"
#include "../../boot/ntldr/exword/exword.h"
#include "../../host/stage.h"
#include <rtl.h>

const char *stage1_main(const EXWORD_ARGS *args);

int fw_create(const char *path, int type) { return FakeCreate(path); }
int fw_delete(const char *path) { return FakeRemove(path); }
int fw_open(const char *path, int mode) { return FakeOpen(path, mode == 2); }
int fw_close(int fd) { return FakeClose(fd); }
int fw_filesize(int fd) { return FakeSize(fd); }
int fw_seek(int fd, int offset, int whence) { return whence ? -1 : FakeSeek(fd, offset); }
int fw_read(int fd, void *buffer, int n) { return FakeRead(fd, buffer, n); }
/* like the real one, the count it returns is not to be relied on */
int fw_write(int fd, const void *buffer, int n) { return FakeWrite(fd, buffer, n) == n ? 0 : -1; }
int fw_findfirst(const char *pattern, int *handle, char *name, ULONG *kind)
{
    const char *leaf;
    ULONG size;
    if (FakeFindFirst(pattern, handle, &leaf, &size)) return -1;
    rtl_strcpy(name, leaf, EXWORD_NAME_CAP);
    *kind = 1;
    return 0;
}
int fw_findnext(int handle, char *name, ULONG *kind)
{
    const char *leaf;
    ULONG size;
    if (FakeFindNext(handle, &leaf, &size)) return -1;
    rtl_strcpy(name, leaf, EXWORD_NAME_CAP);
    *kind = 1;
    return 0;
}
int fw_findclose(int handle) { return FakeFindClose(handle); }

static char path[160], name[EXWORD_NAME_CAP];
static UCHAR bounce[1024];

/* the test programs the EX-word keeps on H: instead of inside the image */
#define TESTS(X) X(mmtest) X(mmrotest) X(vmtest) X(nativevm) X(mmreuse) X(mmstress) X(obtest) X(evtest) X(pooltest) X(iotest) X(proctest) X(procnext) X(procfinal) X(rofault) X(gonefault)
#define EMBED(n) __asm__(".section .rodata\n.balign 4\n.global " #n "_start, " #n "_end\n" \
    #n "_start:\n.incbin \"" #n ".exe\"\n" #n "_end:\n.previous\n"); \
    extern const UCHAR n##_start[], n##_end[];
TESTS(EMBED)
#define ADD(n) FakeAdd("\\\\drv0\\NEPTU\\_CONTENT\\" #n ".exe", n##_start, (ULONG)(n##_end - n##_start));
static void say(int row, const char *text)
{
    (void)row;
    while (*text) HalDebugPutc(*text++);
    HalDebugPutc('\r');
    HalDebugPutc('\n');
}
void stage_main(void)
{
    static const char hello[] = "Hello from the fake EX-word file system.\n";
    *(volatile USHORT *)0xFFE80008 = 0x30;
    FakeAdd("\\\\drv0\\NEPTU\\_CONTENT\\NEPTUNE.IMG", boot_image, (ULONG)(boot_image_end - boot_image));
    FakeAdd("\\\\drv0\\NEPTU\\_CONTENT\\HOST.TXT", hello, sizeof(hello) - 1);
    TESTS(ADD)
    EXWORD_ARGS a = { BOARD_QEMU_SH4EB, 0x8C700000u, 0x8C800000u, path, bounce, name, say };
    const char *why = stage1_main(&a);
    const char *p = why ? why : "exword stage1 returned";
    FakeReport();
    while (*p) HalDebugPutc(*p++);
    HalDebugPutc('\r');
    HalDebugPutc('\n');
    for (;;) __asm__ volatile("sleep");
}
