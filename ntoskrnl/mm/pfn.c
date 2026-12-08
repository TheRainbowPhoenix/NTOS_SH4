/* Physical pages. A byte per page: simple, and 16 MiB costs 4 KiB. */
#include <ntosp.h>

static UCHAR *used;
static ULONG_PTR first;
static ULONG count, nfree, lowFree = 0xFFFFFFFF;       /* lowFree: fewest free pages since the last reset */

void MmInitSystem(ULONG_PTR base, ULONG_PTR top)
{
    base = PAGE_ALIGN_UP(base);
    ULONG pages = (ULONG)((top - base) / PAGE_SIZE);
    used = (UCHAR *)base;                    /* the map sits at the bottom */
    ULONG mapPages = (pages + PAGE_SIZE - 1) / PAGE_SIZE;
    first = base + mapPages * PAGE_SIZE;
    count = nfree = pages - mapPages;
    memset(used, 0, count);
}
ULONG ExTrimPool(void);
static int MiHasRun(ULONG pages)
{
    for (ULONG i = 0, run = 0; i < count; i++) {
        run = used[i] ? 0 : run + 1;
        if (run == pages) return 1;
    }
    return 0;
}
void *MmAllocatePages(ULONG pages)
{
    static int trimming;
    if (!pages) return 0;
    if (pages > nfree || (!trimming && !MiHasRun(pages))) {      /* no run: give back the pool chunks that are empty, once, and look again */
        if (trimming) return 0;
        trimming = 1;
        ExTrimPool();
        void *p = MmAllocatePages(pages);
        trimming = 0;
        return p;
    }
    for (ULONG i = 0, run = 0; i < count; i++) {
        run = used[i] ? 0 : run + 1;
        if (run == pages) {
            ULONG start = i + 1 - pages;
            memset(used + start, 1, pages);
            nfree -= pages;
            if (nfree < lowFree) lowFree = nfree;
            void *p = (void *)(first + (ULONG_PTR)start * PAGE_SIZE);
            memset(p, 0, (size_t)pages * PAGE_SIZE);
            return p;
        }
    }
    return 0;
}
/* one page whose physical bit 12 equals colour, so aliases share cache lines */
void *MmAllocatePageColoured(ULONG colour)
{
    for (ULONG i = 0; i < count; i++)
        if (!used[i] && (((first + (ULONG_PTR)i * PAGE_SIZE) >> 12) & 1) == colour) {
            used[i] = 1;
            nfree--;
            if (nfree < lowFree) lowFree = nfree;
            void *p = (void *)(first + (ULONG_PTR)i * PAGE_SIZE);
            memset(p, 0, PAGE_SIZE);
            return p;
        }
    return 0;
}
void MmFreePages(void *p, ULONG pages)
{
    if (!p) return;
    ULONG start = (ULONG)(((ULONG_PTR)p - first) / PAGE_SIZE);
    if (start >= count || pages > count - start) KeBugCheck(0x4E, (ULONG_PTR)p, pages, 0);
    for (ULONG i = start; i < start + pages; i++) {
        if (!used[i]) KeBugCheck(0x4E, (ULONG_PTR)p, pages, 1);
        used[i] = 0;
        nfree++;
    }
}
void MmQueryStatistics(ULONG *total, ULONG *freePages)
{
    *total = count;
    *freePages = nfree;
}
ULONG MmLowWater(int reset)
{
    ULONG low = lowFree < nfree ? lowFree : nfree;
    if (reset) lowFree = nfree;
    return low;
}
