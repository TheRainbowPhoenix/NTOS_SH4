/* Host stand-in for stage0 + ntldr.  usage: neptune-sim image script shotdir */
#include <stdio.h>
#include <stdlib.h>
#include <ddk.h>
#include "../boot/ntldr/ntldr.h"
#include "sim.h"

#define DECLARE(n) NTSTATUS n##_DriverEntry(PDRIVER_OBJECT);
DECLARE(ramfs) DECLARE(condrv) DECLARE(null) DECLARE(lcd) DECLARE(serial) DECLARE(touch) DECLARE(osk) DECLARE(win32k)
#define ENTRY(n) { #n ".sys", n##_DriverEntry }
static const struct { const char *name; NTSTATUS (*entry)(PDRIVER_OBJECT); } drivers[] = {
    ENTRY(ramfs), ENTRY(condrv), ENTRY(null), ENTRY(lcd), ENTRY(serial), ENTRY(touch), ENTRY(osk), ENTRY(win32k),
};
void KiSystemStartup(const LOADER_PARAMETER_BLOCK *);

static int menuPolls;
static int menu_poll(void)
{
    if (++menuPolls == 1) SimScreenshot("01-bootmenu");
    return BM_ENTER;
}
static void *read_file(const char *path, ULONG *size)
{
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); exit(1); }
    fseek(f, 0, SEEK_END);
    *size = (ULONG)ftell(f);
    rewind(f);
    void *p = malloc(*size);
    if (fread(p, 1, *size, f) != *size) exit(1);
    fclose(f);
    return p;
}
int main(int argc, char **argv)
{
    if (argc != 4) { fprintf(stderr, "usage: %s image script shotdir\n", argv[0]); return 2; }
    static LOADER_PARAMETER_BLOCK b;
    ULONG size;
    b.Magic = LOADER_MAGIC;
    b.Size = sizeof(b);
    b.BoardId = BOARD_SIM;
    b.ImageBase = (ULONG_PTR)read_file(argv[1], &size);
    b.ImageSize = size;
    SimOpenScript(argv[2], argv[3]);

    HalBoard = HalQueryBoard(BOARD_SIM);
    BvInitialize(calloc(BV_BUFFER_BYTES(HalBoard), 1));
    b.DebugBoot = (ULONG)BmSelect(menu_poll, 1, 5);

    b.ModuleCount = 1;
    rtl_strcpy(b.Modules[0].Name, "ntoskrnl.exe", sizeof(b.Modules[0].Name));
    for (ULONG i = 0; i < ARRAYSIZE(drivers); i++) {
        LOADER_MODULE *m = &b.Modules[b.ModuleCount++];
        rtl_strcpy(m->Name, drivers[i].name, sizeof(m->Name));
        m->Entry = (ULONG_PTR)drivers[i].entry;
    }
    InbvDisplayString("Host simulator: modules are linked in,\nno PE images are loaded.\n\n");
    size_t pool = 8u << 20;
    b.FreeBase = (ULONG_PTR)aligned_alloc(4096, pool);
    b.FreeTop = b.FreeBase + pool;
    KiSystemStartup(&b);
    return 0;
}
