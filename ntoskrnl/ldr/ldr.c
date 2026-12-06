/* Kernel-side image loader. Boot modules are already in place (ntldr did
 * them); later images come through here. The simulator has no PE images,
 * so it replaces this file with sim/ldr_sim.c. */
#include <ntosp.h>

static SYSTEM_MODULE_ENTRY modules[32];
static ULONG moduleCount;
static ULONG_PTR kernelBase;
#ifndef NEPTUNE_SIM
static ULONG_PTR ntdllBase;
static ULONG ntdllSize;
#endif
static const UCHAR *image;

void LdrRecordModule(const char *name, ULONG_PTR base, ULONG size, BOOLEAN driver)
{
    if (moduleCount == ARRAYSIZE(modules)) return;
    SYSTEM_MODULE_ENTRY *m = &modules[moduleCount++];
    m->Base = (ULONG)base;
    m->Size = size;
    m->IsDriver = driver;
    rtl_strcpy(m->Name, name, sizeof(m->Name));
}
ULONG LdrQueryModules(SYSTEM_MODULE_ENTRY *out, ULONG max)
{
    ULONG n = moduleCount < max ? moduleCount : max;
    memcpy(out, modules, n * sizeof(*out));
    return n;
}
void *LdrFindBootFile(const char *path, ULONG *size)
{
    const NIMG_HEADER *h = (const NIMG_HEADER *)image;
    const NIMG_ENTRY *e = (const NIMG_ENTRY *)(h + 1);
    if (!image || h->Magic != NIMG_MAGIC) return 0;
    for (ULONG i = 0; i < h->Count; i++)
        if (!rtl_stricmp(e[i].Path, path)) {
            *size = e[i].Size;
            return (void *)(image + e[i].Offset);
        }
    return 0;
}
void LdrInitSystem(const LOADER_PARAMETER_BLOCK *b)
{
    image = (const UCHAR *)b->ImageBase;
    for (ULONG i = 0; i < b->ModuleCount; i++)
        LdrRecordModule(b->Modules[i].Name, b->Modules[i].Base, b->Modules[i].Size, i != 0);
    if (b->ModuleCount) kernelBase = b->Modules[0].Base;
}
#ifndef NEPTUNE_SIM
ULONG_PTR LdrKernelExport(const char *name) { return pe_export(kernelBase, name); }
ULONG_PTR LdrNtdllExport(const char *name) { return ntdllBase ? pe_export(ntdllBase, name) : 0; }

static ULONG_PTR resolve(void *ctx, const char *module, const char *name)
{
    UNREFERENCED(ctx);
    if (!rtl_stricmp(module, "ntoskrnl.exe")) return LdrKernelExport(name);
    if (!rtl_stricmp(module, "ntdll.dll")) return LdrNtdllExport(name);
    return 0;
}
/* SizeOfStackReserve of the image last loaded: the program runs on its thread's stack, so a compiler with deep
 * recursion asks for more than the 48 KiB default */
ULONG LdrStackReserve;
NTSTATUS LdrLoadImage(const char *path, EPROCESS *owner, void **base, ULONG *pages, ULONG_PTR *entry)
{
    /* \SystemRoot-relative and absolute names both go through Io */
    void *file;
    ULONG size, filePages;
    NTSTATUS st = IoReadWholeFile(path, &file, &size, &filePages);
    if (!NT_SUCCESS(st)) return st;
    {
        const UCHAR *f = file;
        ULONG pe = size > 0x40 ? f[0x3c] | f[0x3d] << 8 | f[0x3e] << 16 | (ULONG)f[0x3f] << 24 : 0;
        LdrStackReserve = 0;
        if (pe && pe + 24 + 76 < size) {
            const UCHAR *o = f + pe + 24 + 72;
            LdrStackReserve = o[0] | o[1] << 8 | o[2] << 16 | (ULONG)o[3] << 24;
        }
    }
    ULONG need = pe_image_size(file, size);
    *pages = (ULONG)(PAGE_ALIGN_UP(need) / PAGE_SIZE);
    UCHAR liveMap[128];                 /* pages the file fills; an image over 4 MiB cannot be mapped anyway */
    const UCHAR *map = owner && pe_image_live(file, size, liveMap, sizeof(liveMap)) ? liveMap : 0;
    *base = !need ? 0 : owner ? MmAllocateImage(owner, *pages, map) : MmAllocatePages(*pages);
    if (!need) st = STATUS_INVALID_IMAGE_FORMAT;
    else if (!*base) st = STATUS_NO_MEMORY;
    else {
        st = owner && map ? pe_load_live(file, size, *base, resolve, 0, entry, map) : pe_load(file, size, *base, resolve, 0, entry);
        if (NT_SUCCESS(st)) {
            if (!map) HalSweepCache(*base, *pages * PAGE_SIZE);
            else for (ULONG pg = 0; pg < *pages; pg++)      /* not the .bss pages: touching one would commit it */
                if ((map[pg >> 3] >> (pg & 7)) & 1) HalSweepCache((char *)*base + pg * PAGE_SIZE, PAGE_SIZE);
            if (owner) {
                /* headers and every section that is not writable: read-only */
                ULONG rva, length;
                int writable;
                MmProtectImageRange(*base, PAGE_SIZE, PAGE_READONLY);
                for (ULONG i = 0; pe_section(file, size, i, &rva, &length, &writable); i++)
                    if (!writable && !(rva & (PAGE_SIZE - 1)))
                        MmProtectImageRange((char *)*base + rva, length, PAGE_READONLY);
            }
        } else if (!owner) MmFreePages(*base, *pages);      /* else: with the process */
    }
    MmFreePages(file, filePages);
    return st;
}
int LdrIsNtdllAddress(ULONG_PTR a) { return ntdllBase && a >= ntdllBase && a - ntdllBase < ntdllSize; }
/* ntdll is loaded once and shared by every process. */
NTSTATUS LdrLoadNtdll(void)
{
    void *base;
    ULONG pages;
    ULONG_PTR entry;
    NTSTATUS st = LdrLoadImage("\\SystemRoot\\System32\\ntdll.dll", 0, &base, &pages, &entry);
    if (NT_SUCCESS(st)) {
        ntdllBase = (ULONG_PTR)base;
        ntdllSize = pages * PAGE_SIZE;
        LdrRecordModule("ntdll.dll", ntdllBase, pages * PAGE_SIZE, FALSE);
    }
    return st;
}
#endif
