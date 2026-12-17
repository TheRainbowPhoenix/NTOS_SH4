/* Disjoint, explicitly supplied physical regions. Each has its own byte map.
 * Never allocate across a hole. */
#include <ntosp.h>
#define PFN_REGIONS 3
typedef struct {
    UCHAR *used;
    ULONG_PTR base, first, top;
    ULONG count;
} PFN_REGION;
static PFN_REGION regions[PFN_REGIONS];
static ULONG nr, count, nfree, lowFree = 0xFFFFFFFFu;

int MmAddMemoryRange(ULONG_PTR base, ULONG_PTR top)
{
    if (nr == PFN_REGIONS || (base & (PAGE_SIZE-1)) || (top & (PAGE_SIZE-1)) ||
        top <= base || top - base < 2 * PAGE_SIZE) return 0;
    for (ULONG i = 0; i < nr; i++)
        if (base < regions[i].top && regions[i].base < top) return 0;
    ULONG pages = (ULONG)((top - base) / PAGE_SIZE);
    ULONG mapPages = (pages + PAGE_SIZE - 1) / PAGE_SIZE;
    if (mapPages >= pages) return 0;
    PFN_REGION *r = &regions[nr++];
    r->base = base; r->top = top;
    r->used = (UCHAR *)base;
    r->first = base + mapPages * PAGE_SIZE;
    r->count = pages - mapPages;
    memset(r->used, 0, r->count);
    count += r->count;
    nfree += r->count;
    return 1;
}
void MmInitSystem(ULONG_PTR base, ULONG_PTR top)
{
    nr = count = nfree = 0;
    lowFree = 0xFFFFFFFFu;
    if (!MmAddMemoryRange(PAGE_ALIGN_UP(base), top & ~(ULONG_PTR)(PAGE_SIZE-1)))
        KeBugCheck(0x4E, base, top, 0);
}
ULONG ExTrimPool(void);

static void *take(PFN_REGION *r, ULONG at, ULONG pages)
{
    memset(r->used + at, 1, pages);
    nfree -= pages;
    if (nfree < lowFree) lowFree = nfree;
    void *p = (void *)(r->first + (ULONG_PTR)at * PAGE_SIZE);
    memset(p, 0, (size_t)pages * PAGE_SIZE);
    return p;
}
static void *find_run(ULONG pages)
{
    if (pages > nfree) return 0;
    for (ULONG j = 0; j < nr; j++) {
        PFN_REGION *r = &regions[j];
        for (ULONG i = 0, run = 0; i < r->count; i++) {
            run = r->used[i] ? 0 : run + 1;
            if (run == pages) return take(r, i + 1 - pages, pages);
        }
    }
    return 0;
}
void *MmAllocatePages(ULONG pages)
{
    static int trimming;
    if (!pages) return 0;
    void *p = find_run(pages);
    if (!p && !trimming) {
        trimming = 1;
        ExTrimPool();
        p = find_run(pages);
        trimming = 0;
    }
    return p;
}
/* Fault context: no blocking calls, firmware I/O or pool trimming. */
void *MmAllocatePageColoured(ULONG colour)
{
    for (ULONG j = 0; j < nr; j++) {
        PFN_REGION *r = &regions[j];
        for (ULONG i = 0; i < r->count; i++)
            if (!r->used[i] && (((r->first + (ULONG_PTR)i * PAGE_SIZE) >> 12) & 1) == colour)
                return take(r, i, 1);
    }
    return 0;
}
void MmFreePages(void *p, ULONG pages)
{
    if (!p || !pages) return;
    ULONG_PTR address = (ULONG_PTR)p;
    for (ULONG j = 0; j < nr; j++) {
        PFN_REGION *r = &regions[j];
        if (address < r->first || address >= r->top || (address & (PAGE_SIZE-1))) continue;
        ULONG at = (ULONG)((address-r->first)/PAGE_SIZE);
        if (pages > r->count-at) break;
        for (ULONG i = at; i < at+pages; i++)
            if (!r->used[i]) KeBugCheck(0x4E, address, pages, 1);
        memset(r->used+at, 0, pages);
        nfree += pages;
        return;
    }
    KeBugCheck(0x4E, address, pages, 0);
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
