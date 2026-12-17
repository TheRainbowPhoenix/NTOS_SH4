/* The common loader: boot menu, load ntoskrnl.exe and the boot drivers that
 * config/SYSTEM names for this board, bind imports, enter the kernel.
 * A stage0 only has to get the CPU and RAM usable and find the image. */
#include "ntldr.h"
#include <hive.h>

static LOADER_PARAMETER_BLOCK block;
static const UCHAR *image;
static ULONG_PTR next, top, kernelBase;
static int debugBoot;
static int hosted;

static void say(const char *s) { InbvDisplayString(s); InbvDisplayString("\n"); }
static void stop(const char *why, const char *what)
{
    char line[96];
    rtl_snprintf(line, sizeof(line), "ntldr: %s %s", why, what);
    say(line);
    for (;;) __asm__ volatile("sleep");
}
static const void *find_file(const char *path, ULONG *size)
{
    const NIMG_HEADER *h = (const NIMG_HEADER *)image;
    const NIMG_ENTRY *e = (const NIMG_ENTRY *)(h + 1);
    for (ULONG i = 0; i < h->Count; i++)
        if (!rtl_stricmp(e[i].Path, path)) {
            *size = e[i].Size;
            return image + e[i].Offset;
        }
    return 0;
}
static ULONG_PTR resolve(void *ctx, const char *module, const char *name)
{
    UNREFERENCED(ctx);
    return rtl_stricmp(module, "ntoskrnl.exe") ? 0 : pe_export(kernelBase, name);
}
static void load(const char *path, const char *name)
{
    ULONG size;
    const void *file = find_file(path, &size);
    if (!file) stop("missing", path);
    ULONG need = PAGE_ALIGN_UP(pe_image_size(file, size));
    if (!need || need > top - next || block.ModuleCount == LOADER_MAX_MODULES) stop("cannot place", name);
    LOADER_MODULE *m = &block.Modules[block.ModuleCount];
    m->Base = next;
    m->Size = need;
    rtl_strcpy(m->Name, name, sizeof(m->Name));
    if (!NT_SUCCESS(pe_load(file, size, (void *)next, resolve, 0, &m->Entry))) stop("bad image", name);
    HalSweepCache((void *)next, need);
    if (debugBoot) {
        char line[96];
        rtl_snprintf(line, sizeof(line), "Loaded: %s", path);
        say(line);
        rtl_snprintf(line, sizeof(line), "        at %08X, %u bytes", (ULONG)next, need);
        say(line);
    }
    block.ModuleCount++;
    next += need;
}

typedef struct { char service[32], path[96]; int wanted; } SERVICE;
static SERVICE current;
static void flush_service(void)
{
    if (current.wanted && current.path[0]) {
        /* \SystemRoot\x -> \Windows\x */
        char path[96], name[32];
        const char *p = current.path;
        if (strlen(p) > 11 && p[11] == '\\') p += 11;
        rtl_snprintf(path, sizeof(path), "\\Windows%s", p);
        rtl_snprintf(name, sizeof(name), "%s.sys", current.service);
        load(path, name);
    }
    current.wanted = 0;
    current.path[0] = 0;
}
static void hive_line(void *ctx, const char *key, const char *name, const char *value)
{
    UNREFERENCED(ctx);
    if (!name) {
        flush_service();
        static const char services[] = "Services\\";
        if (!memcmp(key, services, 9)) rtl_strcpy(current.service, key + 9, sizeof(current.service));
        else current.service[0] = 0;
        return;
    }
    if (!current.service[0]) return;
    if (!rtl_stricmp(name, "ImagePath")) rtl_strcpy(current.path, value, sizeof(current.path));
    if (!rtl_stricmp(name, "Boards")) {
        /* a board has one or more comma-separated tags */
        const char *tag = HalBoard->ServiceTag;
        while (*tag) {
            char one[16];
            ULONG n = 0;
            while (tag[n] && tag[n] != ',' && n + 1 < sizeof(one)) one[n] = tag[n], n++;
            one[n] = 0;
            if (hive_list_contains(value, one)) current.wanted = 1;
            tag += n + (tag[n] == ',');
        }
        /* drivers that need a system underneath us */
        if (hosted && hive_list_contains(value, "host")) current.wanted = 1;
    }
}
static int poll_key(void)
{
    for (volatile int i = 0; i < 400000; i++) ; /* about 0.1 s, uncalibrated */
    if (HalBoard->Keys == KEYS_SERIAL) {
        int c = HalDebugGetc();
        if (c == '\r' || c == '\n') return BM_ENTER;
        if (c == 'k') return BM_UP;
        if (c == 'j') return BM_DOWN;
        return BM_NONE;
    }
    static USHORT last[6];
    static int started;
    USHORT w[6];
    int key = BM_NONE;
    HalKeyScan(w);
    if (!started) memcpy(last, w, sizeof(last)), started = 1;
#define NEW(row, col) (((w[(row) >> 1] & ~last[(row) >> 1]) >> (((row) & 1) * 8 + (col))) & 1)
    if (HalBoard->Keys == KEYS_CP400) {
        if (NEW(1, 2)) key = BM_ENTER;          /* EXE */
        if (NEW(4, 7)) key = BM_UP;
        if (NEW(4, 6)) key = BM_DOWN;
        if (NEW(0, 1)) key = BM_ESCAPE;         /* Clear */
    } else {
        if (NEW(6, 6)) key = BM_ENTER;
        if (NEW(7, 6)) key = BM_UP;
        if (NEW(6, 7)) key = BM_DOWN;
        if (NEW(5, 6)) key = BM_ESCAPE;         /* EXIT */
    }
    memcpy(last, w, sizeof(last));
    return key;
}
void NtldrBoot(const BOOT_REQUEST *request)
{
    const void *bootImage = request->Image;
    ULONG imageSize = request->ImageSize, boardId = request->BoardId;
    HalBoard = HalQueryBoard(boardId);
    if (!HalBoard) for (;;) ;
    HalMark(7);                                 /* the machine is ours */
    image = bootImage;
    ULONG_PTR osBase = request->OsBase ? request->OsBase : HalBoard->OsBase;
    ULONG_PTR osTop = request->OsTop ? request->OsTop : HalBoard->OsTop;
    hosted = request->Host != 0;
    /* the loader's frame buffer borrows the top of the OS region */
    ULONG screen = PAGE_ALIGN_UP(BV_BUFFER_BYTES(HalBoard));
    BvInitialize((USHORT *)(osTop - screen));
    HalMark(8);                                 /* first frame done */
    if (((const NIMG_HEADER *)image)->Magic != NIMG_MAGIC) stop("no boot image", "");
    debugBoot = BmSelect(poll_key, 1, 5);
    HalMark(9);                                 /* boot menu done */
    next = osBase;
    top = osTop - screen;
    block.Host = request->Host;
    block.Magic = LOADER_MAGIC;
    block.Size = sizeof(block);
    block.BoardId = boardId;
    block.ImageBase = (ULONG_PTR)image;
    block.ImageSize = imageSize;
    block.ExtraBase = request->ExtraBase;
    block.ExtraTop = request->ExtraTop;
    block.ReclaimImage = request->ReclaimImage;
    block.DebugBoot = (ULONG)debugBoot;
    if (debugBoot) say("Neptune Boot Manager: debug boot\n");
    else say("Starting Neptune...");
    load("\\Windows\\System32\\ntoskrnl.exe", "ntoskrnl.exe");
    kernelBase = block.Modules[0].Base;
    ULONG size;
    const char *hive = find_file("\\Windows\\System32\\config\\SYSTEM", &size);
    if (!hive) stop("missing", "config\\SYSTEM");
    hive_parse(hive, size, hive_line, 0);
    flush_service();
    block.FreeBase = next;
    block.FreeTop = osTop;       /* kernel makes its own frame buffer */
    if (debugBoot) say("Starting the kernel...\n");
    HalDisableInterrupts();
    HalMark(10);                                /* entering the kernel */
    ((void (*)(const LOADER_PARAMETER_BLOCK *))block.Modules[0].Entry)(&block);
    stop("kernel returned", "");
}
void HalDisableInterrupts(void)
{
    ULONG sr;
    __asm__ volatile("stc sr,%0" : "=r"(sr));
    __asm__ volatile("ldc %0,sr" : : "r"(sr | 0xF0));
}
