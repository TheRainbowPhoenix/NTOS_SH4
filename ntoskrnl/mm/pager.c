#include "pager.h"
#include <ntosp.h>

#define R32(a) (*(volatile ULONG *)(a))
#define PTEH  R32(0xFF000000)
#define PTEL  R32(0xFF000004)
#define MMUCR R32(0xFF000010)
/* AT, single virtual space, URB 63; TI added when flushing (NTOS values) */
#define MMUCR_ON    0x00FC0101u
#define MMUCR_FLUSH 0x00000004u

ULONG MiPte[MI_PAGES];
static ULONG refills;

static void sync_mmu(void) { __asm__ volatile("icbi @r15\n\tsynco" : : : "memory"); }
void MiFlushTlb(void)
{
    MMUCR = MMUCR_ON | MMUCR_FLUSH;
    sync_mmu();
}
void MiInitializePager(void)
{
    memset(MiPte, 0, sizeof(MiPte));
    PTEH = 0;
    MiFlushTlb();
}
int MiRefill(ULONG address)
{
    if (address < MI_BASE || address >= MI_LIMIT) return 0;
    ULONG index = (address - MI_BASE) / PAGE_SIZE, pte = MiPte[index];
    if ((pte & (PTE_COMMITTED | PTE_DEMAND)) == PTE_DEMAND) {
        if (!MiCommitDemand(index)) return -1; /* valid demand-zero page, no frame */
        pte = MiPte[index];
    }
    if (!(pte & PTE_COMMITTED) || !(pte & PTE_VALID)) return 0;
    PTEH = address & ~(PAGE_SIZE - 1);
    PTEL = pte & 0x1FFFFDFFu;
    __asm__ volatile("ldtlb\n\ticbi @r15\n\tsynco" : : : "memory");
    refills++;
    return 1;
}
void MiTlbStatistics(ULONG *n) { *n = refills; }
