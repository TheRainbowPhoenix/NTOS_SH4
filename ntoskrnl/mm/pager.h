/* The SH-4A UTLB pager: one 4 MiB window of demand-refilled 4 KiB pages with
 * hardware read-only / read-write / no-access protection. The window covers
 * 0x08100000, where NTOS_SH4 programs expect their API page.
 *
 * A page table entry is the PTEL value itself plus two software bits (physical
 * addresses never reach bits 31:30). Mapping flags are the ones NTOS_SH4
 * proved on the fx-CP400: RW 0x17C, RO 0x15C. */
#pragma once
#include <ntdef.h>

#define MI_BASE   0x08000000u
#define MI_PAGES  2048u
#define MI_LIMIT  (MI_BASE + MI_PAGES * PAGE_SIZE)

#define PTE_RESERVED  0x80000000u
#define PTE_COMMITTED 0x40000000u
#define PTE_DEMAND    0x20000000u   /* reserved, not committed: a first touch commits a zeroed read-write page (image .bss) */
#define PTE_PHYSICAL  0x1FFFF000u
#define PTE_RW        0x0000017Cu
#define PTE_RO        0x0000015Cu
#define PTE_VALID     0x00000100u

extern ULONG MiPte[MI_PAGES];

void MiInitializePager(void);
void MiFlushTlb(void);
int MiCommitDemand(ULONG index);          /* virtual.c: commit one zero page of a demand range; 0 when memory is short */
int MiRefill(ULONG address);              /* 1: retry; 0: invalid; -1: out of physical pages */
void MiTlbStatistics(ULONG *refills);
