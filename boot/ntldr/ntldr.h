/* ntldr: shared by every stage0 (qemu, updadn2, hh3, d01). */
#pragma once
#include <ddk.h>
#include <peload.h>

enum { BM_NONE, BM_UP, BM_DOWN, BM_ENTER, BM_ESCAPE };
int BmSelect(int (*poll)(void), int defaultEntry, int seconds);
void BvInitialize(void *framebuffer);

typedef struct {
    ULONG BoardId;
    const void *Image;                  /* NEPTUNE.IMG in memory */
    ULONG ImageSize;
    ULONG_PTR OsBase, OsTop;            /* 0: the board's default */
    const HOST_BRIDGE *Host;            /* 0: a bare boot */
    ULONG_PTR ExtraBase, ExtraTop;
    ULONG ReclaimImage;
} BOOT_REQUEST;

/* Does not return. */
void NtldrBoot(const BOOT_REQUEST *request);
