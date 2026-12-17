/* ExQlem (the EX-word QEMU machine): boot/ntldr/exword/stage1.c as it ships (real SH7305 hardware path: LCD, touch,
 * keys, timers) over a fake firmware file system that holds NEPTUNE.IMG, given an explicit OS arena.
 * Run:  qemu-system-sh4eb -machine exword -kernel build/exq.elf   (linked at 0x8CB00000, outside the arena) */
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
static void say(int row, const char *text) { (void)row; (void)text; }

#ifdef EXQ_TEST_MAILBOX
#define PROBE_SOURCE(leaf) \
    "#include <stdio.h>\n" \
    "int main(void) {\n" \
    "  volatile int a=19, b=23;\n" \
    "  FILE *f=fopen(\"H:\\\\" leaf "\", \"w\");\n" \
    "  if (!f) return 7;\n" \
    "  if (fprintf(f,\"EXQ_RESULT=%d\\n\",a+b)<0) { fclose(f); return 8; }\n" \
    "  if (fclose(f)) return 9;\n" \
    "  return a+b!=42;\n" \
    "}\n"
static const char probe1[] = PROBE_SOURCE("P1.TXT");
static const char probe2[] = PROBE_SOURCE("P2.TXT");
static const char probe3[] = PROBE_SOURCE("P3.TXT");
#endif

#ifdef EXQ_STORAGE_PACK
#define EXQ_FILE(i, leaf, storage_leaf) \
    __asm__(".section .rodata\n.balign 4\n.global exq_file_" #i ", exq_end_" #i "\n" \
            "exq_file_" #i ":\n.incbin \"" leaf "\"\nexq_end_" #i ":\n.previous\n"); \
    extern const UCHAR exq_file_##i[], exq_end_##i[];
#include "exq_storage.inc"
#undef EXQ_FILE
static void add_storage(void)
{
#define EXQ_FILE(i, leaf, storage_leaf) FakeAdd("\\\\drv0\\NEPTU\\_CONTENT\\" storage_leaf, exq_file_##i, (ULONG)(exq_end_##i - exq_file_##i));
#include "exq_storage.inc"
#undef EXQ_FILE
}
#endif

void stage_main(void)
{
#ifdef EXQ_STORAGE_PACK
    add_storage();
#endif
#ifdef EXQ_TEST_MAILBOX
    volatile UCHAR *mail = (volatile UCHAR *)EXQ_TEST_MAILBOX;
    for (unsigned i = 0; i < 0x1000; i++) mail[i] = 0;
    FakeAdd("\\\\drv0\\NEPTU\\_CONTENT\\PROBE.C", probe1, sizeof(probe1)-1);
    FakeAdd("\\\\drv0\\NEPTU\\_CONTENT\\PROBE2.C", probe2, sizeof(probe2)-1);
    FakeAdd("\\\\drv0\\NEPTU\\_CONTENT\\PROBE3.C", probe3, sizeof(probe3)-1);
#endif
    FakeAdd("\\\\drv0\\NEPTU\\_CONTENT\\neptune.img", boot_image, (ULONG)(boot_image_end - boot_image));
#ifndef EXQ_ARENA_START
#define EXQ_ARENA_START 0x8C700000u     /* the A8500's arena: 0x8C700000-0x8C9FFFFF */
#endif
#ifndef EXQ_ARENA_END
#define EXQ_ARENA_END 0x8CA00000u       /* the A8500's 3 MiB */
#endif
#ifndef EXQ_TEST_BOARD
#define EXQ_TEST_BOARD BOARD_EXWORD_A8500
#endif
#ifndef EXQ_STAGE_BASE
#define EXQ_STAGE_BASE 0
#endif
    EXWORD_ARGS a = { EXQ_TEST_BOARD, EXQ_ARENA_START, EXQ_ARENA_END, path, bounce, name, say, EXQ_STAGE_BASE };
#ifdef EXQ_FALLBACK_TEST
    a.ArenaEnd = 0x8c500000u;
    a.ExtraBase = 0x8c730000u;
    a.ExtraTop = 0x8c7f0000u;
#endif
    stage1_main(&a);
    for (;;) __asm__ volatile("sleep");
}
