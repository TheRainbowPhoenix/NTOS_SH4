/* Virtual memory and sections over the UTLB pager (pager.h).
 *
 * All programs share the one window (a single address space, ASID 0), each
 * range owned by a process through its VAD list. Protection is enforced by the
 * hardware; ownership is enforced by these calls, not by the TLB.
 *
 * Cache rule: a page is always mapped at a virtual address with the same
 * colour (bit 12) as its physical address, so the window alias, the P1 alias
 * and every view of a section hit the same operand-cache lines. */
#include <ntosp.h>
#include "pager.h"

typedef struct { void *Base; ULONG Pages, Size; } SECTION;

static void section_delete(void *body)
{
    SECTION *s = body;
    MmFreePages(s->Base, s->Pages);
}
const OBJECT_TYPE MmSectionType = { "Section", section_delete };

static ULONG protect_to_pte(ULONG protect)
{
    switch (protect) {
    case PAGE_READONLY: return PTE_RO;
    case PAGE_READWRITE: return PTE_RW;
    case PAGE_EXECUTE_READ: return PTE_RO;
    case PAGE_NOACCESS: return PTE_RW & ~PTE_VALID;
    }
    return 0;
}
static ULONG pte_to_protect(ULONG pte)
{
    if (!(pte & PTE_COMMITTED)) return 0;
    if (!(pte & PTE_VALID)) return PAGE_NOACCESS;
    return (pte & 0x60) == 0x60 ? PAGE_READWRITE : PAGE_READONLY;
}
static ULONG index_of(const void *a) { return ((ULONG)(ULONG_PTR)a - MI_BASE) / PAGE_SIZE; }
static void *address_of(ULONG i) { return (void *)(ULONG_PTR)(MI_BASE + i * PAGE_SIZE); }

/* First free run of pages; colour < 2 forces the parity of the first page. */
static LONG find_free(ULONG pages, ULONG colour)
{
    for (ULONG i = 0, run = 0; i < MI_PAGES; i++) {
        if (MiPte[i]) { run = 0; continue; }
        if (!run && colour < 2 && (i & 1) != colour) continue;
        if (++run == pages) return (LONG)(i + 1 - pages);
    }
    return -1;
}
static NTSTATUS process_from(HANDLE h, EPROCESS **p)
{
    if (h == NtCurrentProcess()) {
        *p = PsGetCurrentProcess();
        ObReferenceObject(*p);
        return STATUS_SUCCESS;
    }
    return ObReferenceByHandle(h, &PsProcessType, (void **)p);
}
static VAD *find_vad(EPROCESS *p, const void *a)
{
    for (LIST_ENTRY *e = p->Vads.Flink; e != &p->Vads; e = e->Flink) {
        VAD *v = CONTAINING_RECORD(e, VAD, Entry);
        if ((const char *)a >= (char *)v->Base && (const char *)a < (char *)v->Base + v->Pages * PAGE_SIZE)
            return v;
    }
    return 0;
}
static VAD *add_vad(EPROCESS *p, void *base, ULONG pages, ULONG protect, void *section)
{
    VAD *v = ExAllocatePoolWithTag(sizeof(*v), POOL_TAG('V','a','d',' '));
    if (!v) return 0;
    v->Base = base;
    v->Pages = pages;
    v->Protect = protect;
    v->Section = section;
    InsertTailList(&p->Vads, &v->Entry);
    return v;
}
static void decommit(EPROCESS *p, ULONG first, ULONG pages)
{
    for (ULONG i = first; i < first + pages; i++) {
        if (!(MiPte[i] & PTE_COMMITTED)) continue;
        void *physical = (void *)(ULONG_PTR)(0x80000000u | (MiPte[i] & PTE_PHYSICAL));
        MiPte[i] = PTE_RESERVED;
        MmFreePages(physical, 1);
        p->PrivatePages--;
    }
    MiFlushTlb();
}
/* Fresh zeroed frames; pages that are already committed keep their contents. */
static NTSTATUS commit(EPROCESS *p, ULONG first, ULONG pages, ULONG protect)
{
    ULONG bits = protect_to_pte(protect), need = 0, total, available;
    for (ULONG i = first; i < first + pages; i++)
        if (!(MiPte[i] & PTE_COMMITTED)) need++;
    MmQueryStatistics(&total, &available);
    if (need > available) return STATUS_NO_MEMORY;
    for (ULONG i = first; i < first + pages; i++) {
        ULONG frame = MiPte[i] & PTE_PHYSICAL;
        if (!(MiPte[i] & PTE_COMMITTED)) {
            void *page = MmAllocatePageColoured(i & 1);
            if (!page) return STATUS_NO_MEMORY;
            frame = (ULONG)(ULONG_PTR)page & PTE_PHYSICAL;
            p->PrivatePages++;
        }
        MiPte[i] = PTE_RESERVED | PTE_COMMITTED | frame | bits;
    }
    MiFlushTlb();
    return STATUS_SUCCESS;
}
static void drop_vad(EPROCESS *p, VAD *v)
{
    ULONG first = index_of(v->Base);
    if (v->Section) ObDereferenceObject(v->Section);
    else decommit(p, first, v->Pages);
    memset(&MiPte[first], 0, v->Pages * sizeof(ULONG));
    MiFlushTlb();
    RemoveEntryList(&v->Entry);
    ExFreePool(v);
}
void MmCleanProcess(EPROCESS *p)
{
    while (!IsListEmpty(&p->Vads)) drop_vad(p, CONTAINING_RECORD(p->Vads.Flink, VAD, Entry));
}
static NTSTATUS reserve(EPROCESS *p, ULONG_PTR wanted, ULONG pages, ULONG protect, VAD **out)
{
    LONG first;
    if (wanted) {
        if (wanted < MI_BASE || wanted >= MI_LIMIT || pages > (MI_LIMIT - wanted) / PAGE_SIZE)
            return STATUS_CONFLICTING_ADDRESSES;
        first = (LONG)index_of((void *)wanted);
        for (ULONG i = 0; i < pages; i++)
            if (MiPte[first + i]) return STATUS_CONFLICTING_ADDRESSES;
    } else {
        first = find_free(pages, 2);
        if (first < 0) return STATUS_NO_MEMORY;
    }
    VAD *v = add_vad(p, address_of((ULONG)first), pages, protect, 0);
    if (!v) return STATUS_NO_MEMORY;
    for (ULONG i = 0; i < pages; i++) MiPte[first + i] = PTE_RESERVED;
    *out = v;
    return STATUS_SUCCESS;
}
/* Page range [*Base, *Base + *Size) inside one VAD of p, rounded outwards. */
static NTSTATUS range_in(EPROCESS *p, PVOID *Base, PSIZE_T Size, VAD **vad, ULONG *first, ULONG *pages)
{
    ULONG_PTR start = (ULONG_PTR)*Base & ~(ULONG_PTR)(PAGE_SIZE - 1);
    ULONG_PTR end = PAGE_ALIGN_UP((ULONG_PTR)*Base + (Size ? *Size : 1));
    VAD *v = find_vad(p, (void *)start);
    if (!v || end <= start || end > (ULONG_PTR)v->Base + v->Pages * PAGE_SIZE) return STATUS_CONFLICTING_ADDRESSES;
    *vad = v;
    *first = index_of((void *)start);
    *pages = (ULONG)((end - start) / PAGE_SIZE);
    return STATUS_SUCCESS;
}

NTSTATUS NtAllocateVirtualMemory(HANDLE Process, PVOID *Base, ULONG ZeroBits, PSIZE_T Size, ULONG Type, ULONG Protect)
{
    UNREFERENCED(ZeroBits);
    if (!Base || !Size || !*Size || !(Type & (MEM_COMMIT | MEM_RESERVE)) || !protect_to_pte(Protect) ||
        *Size > MI_PAGES * PAGE_SIZE) return STATUS_INVALID_PARAMETER;
    EPROCESS *p;
    NTSTATUS st = process_from(Process, &p);
    if (!NT_SUCCESS(st)) return st;
    VAD *v = 0;
    ULONG first = 0, pages = 0;
    if ((Type & MEM_RESERVE) || !*Base) {
        ULONG_PTR wanted = (ULONG_PTR)*Base & ~(ULONG_PTR)(PAGE_SIZE - 1);
        pages = (ULONG)(PAGE_ALIGN_UP((ULONG_PTR)*Base - wanted + *Size) / PAGE_SIZE);
        st = reserve(p, wanted, pages, Protect, &v);
        if (NT_SUCCESS(st)) first = index_of(v->Base);
        if (NT_SUCCESS(st) && (Type & MEM_COMMIT)) {
            st = commit(p, first, pages, Protect);
            if (!NT_SUCCESS(st)) drop_vad(p, v);
        }
    } else {
        st = range_in(p, Base, Size, &v, &first, &pages);
        if (NT_SUCCESS(st) && v->Section) st = STATUS_CONFLICTING_ADDRESSES;
        if (NT_SUCCESS(st)) st = commit(p, first, pages, Protect);
    }
    if (NT_SUCCESS(st)) {
        *Base = address_of(first);
        *Size = (SIZE_T)pages * PAGE_SIZE;
    }
    ObDereferenceObject(p);
    return st;
}
NTSTATUS NtFreeVirtualMemory(HANDLE Process, PVOID *Base, PSIZE_T Size, ULONG FreeType)
{
    if (!Base || !Size || (FreeType != MEM_RELEASE && FreeType != MEM_DECOMMIT)) return STATUS_INVALID_PARAMETER;
    EPROCESS *p;
    NTSTATUS st = process_from(Process, &p);
    if (!NT_SUCCESS(st)) return st;
    VAD *v = find_vad(p, *Base);
    ULONG first, pages;
    if (!v || v->Section) st = STATUS_INVALID_PARAMETER;
    else if (FreeType == MEM_RELEASE) {
        if (v->Base != *Base || *Size) st = STATUS_INVALID_PARAMETER;
        else {
            *Size = (SIZE_T)v->Pages * PAGE_SIZE;
            drop_vad(p, v);
        }
    } else {
        if (!*Size && v->Base == *Base) first = index_of(v->Base), pages = v->Pages;
        else if (!*Size) st = STATUS_INVALID_PARAMETER;
        else st = range_in(p, Base, Size, &v, &first, &pages);
        if (NT_SUCCESS(st)) {
            decommit(p, first, pages);
            *Base = address_of(first);
            *Size = (SIZE_T)pages * PAGE_SIZE;
        }
    }
    ObDereferenceObject(p);
    return st;
}
NTSTATUS NtProtectVirtualMemory(HANDLE Process, PVOID *Base, PSIZE_T Size, ULONG NewProtect, PULONG OldProtect)
{
    if (!Base || !Size || !*Size || !protect_to_pte(NewProtect)) return STATUS_INVALID_PARAMETER;
    EPROCESS *p;
    NTSTATUS st = process_from(Process, &p);
    if (!NT_SUCCESS(st)) return st;
    VAD *v;
    ULONG first, pages;
    st = range_in(p, Base, Size, &v, &first, &pages);
    for (ULONG i = first; NT_SUCCESS(st) && i < first + pages; i++)
        if (!(MiPte[i] & PTE_COMMITTED)) st = STATUS_NOT_COMMITTED;
    if (NT_SUCCESS(st)) {
        if (OldProtect) *OldProtect = pte_to_protect(MiPte[first]);
        for (ULONG i = first; i < first + pages; i++)
            MiPte[i] = (MiPte[i] & (PTE_RESERVED | PTE_COMMITTED | PTE_PHYSICAL)) | protect_to_pte(NewProtect);
        MiFlushTlb();
        *Base = address_of(first);
        *Size = (SIZE_T)pages * PAGE_SIZE;
    }
    ObDereferenceObject(p);
    return st;
}
NTSTATUS NtQueryVirtualMemory(HANDLE Process, PVOID Base, ULONG Class, PVOID Buffer, SIZE_T Length, PSIZE_T Result)
{
    MEMORY_BASIC_INFORMATION *info = Buffer;
    if (Class || !info || Length < sizeof(*info)) return STATUS_INVALID_PARAMETER;
    EPROCESS *p;
    NTSTATUS st = process_from(Process, &p);
    if (!NT_SUCCESS(st)) return st;
    memset(info, 0, sizeof(*info));
    info->BaseAddress = (PVOID)((ULONG_PTR)Base & ~(ULONG_PTR)(PAGE_SIZE - 1));
    info->RegionSize = PAGE_SIZE;
    info->State = MEM_FREE;
    info->Protect = PAGE_NOACCESS;
    VAD *v = find_vad(p, Base);
    if (v) {
        ULONG pte = MiPte[index_of(Base)];
        info->AllocationBase = v->Base;
        info->AllocationProtect = v->Protect;
        info->State = pte & PTE_COMMITTED ? MEM_COMMIT : MEM_RESERVE;
        info->Protect = pte & PTE_COMMITTED ? pte_to_protect(pte) : 0;
    }
    if (Result) *Result = sizeof(*info);
    ObDereferenceObject(p);
    return STATUS_SUCCESS;
}

/* ---- images: loaded RW, then protected section by section ---- */
/* An image: the pages its file fills (map) are committed now; the rest (.bss) is committed a page at a time by the
 * first touch (MiCommitDemand), so a compiler with a large static table only pays for what it uses. */
void *MmAllocateImage(EPROCESS *p, ULONG pages, const UCHAR *map)
{
    VAD *v;
    ULONG live = 0;
    for (ULONG i = 0; i < pages; i++) live += map ? (map[i >> 3] >> (i & 7)) & 1 : 1;
    ULONG available, total;
    MmQueryStatistics(&total, &available);
    if (live > available) {
        ULONG ExTrimPool(void);
        ExTrimPool();
        MmQueryStatistics(&total, &available);
        if (live > available) return 0;
    }
    if (!NT_SUCCESS(reserve(p, 0, pages, PAGE_READWRITE, &v))) return 0;
    ULONG first = index_of(v->Base);
    for (ULONG i = 0; i < pages; i++) {
        if (map && !((map[i >> 3] >> (i & 7)) & 1)) { MiPte[first + i] = PTE_RESERVED | PTE_DEMAND; continue; }
        if (!NT_SUCCESS(commit(p, first + i, 1, PAGE_READWRITE))) { drop_vad(p, v); return 0; }
    }
    return v->Base;
}
int MiCommitDemand(ULONG index)
{
    ULONG total, available;
    EPROCESS *p = PsGetCurrentProcess();
    MmQueryStatistics(&total, &available);
    if (!available || !p) return 0;
    void *page = MmAllocatePageColoured(index & 1);
    if (!page) return 0;
    memset(page, 0, PAGE_SIZE);
    MiPte[index] = PTE_RESERVED | PTE_COMMITTED | ((ULONG)(ULONG_PTR)page & PTE_PHYSICAL) | PTE_RW;
    p->PrivatePages++;
    return 1;
}
void MmProtectImageRange(void *base, ULONG length, ULONG protect)
{
    ULONG first = index_of(base);
    for (ULONG i = first; i < first + PAGE_ALIGN_UP(length) / PAGE_SIZE && i < MI_PAGES; i++)
        MiPte[i] = (MiPte[i] & (PTE_RESERVED | PTE_COMMITTED | PTE_DEMAND | PTE_PHYSICAL)) | protect_to_pte(protect);
    MiFlushTlb();
}

/* ---- sections: physically contiguous, mapped as views in the window ---- */
NTSTATUS NtCreateSection(PHANDLE Handle, ACCESS_MASK Access, POBJECT_ATTRIBUTES Oa, PLARGE_INTEGER MaximumSize,
                         ULONG Protect, ULONG Attributes, HANDLE File)
{
    UNREFERENCED(Access); UNREFERENCED(Protect); UNREFERENCED(Attributes);
    ULONG size = MaximumSize ? MaximumSize->u.Low : 0;
    if (!Handle || File) return File ? STATUS_NOT_IMPLEMENTED : STATUS_INVALID_PARAMETER;
    if (!size || size > MI_PAGES * PAGE_SIZE) return STATUS_INVALID_PARAMETER;
    SECTION *s;
    NTSTATUS st = ObCreateObject(&MmSectionType, sizeof(*s), (void **)&s);
    if (!NT_SUCCESS(st)) return st;
    s->Size = size;
    s->Pages = (ULONG)(PAGE_ALIGN_UP(size) / PAGE_SIZE);
    s->Base = MmAllocatePages(s->Pages);
    if (!s->Base) st = STATUS_NO_MEMORY;
    if (NT_SUCCESS(st) && Oa && Oa->ObjectName) {
        char path[128];
        st = ObCapturePath(Oa, path, sizeof(path));
        if (NT_SUCCESS(st)) st = ObInsertObject(s, path);
    }
    if (NT_SUCCESS(st)) st = ObInsertHandle(s, Handle);
    ObDereferenceObject(s);
    return st;
}
NTSTATUS NtMapViewOfSection(HANDLE Section, HANDLE Process, PVOID *Base, ULONG ZeroBits, SIZE_T CommitSize,
                            PLARGE_INTEGER Offset, PSIZE_T ViewSize, ULONG Inherit, ULONG AllocationType, ULONG Protect)
{
    UNREFERENCED(ZeroBits); UNREFERENCED(CommitSize); UNREFERENCED(Inherit); UNREFERENCED(AllocationType);
    ULONG bits = protect_to_pte(Protect);
    if (!Base || !bits) return STATUS_INVALID_PARAMETER;
    SECTION *s;
    NTSTATUS st = ObReferenceByHandle(Section, &MmSectionType, (void **)&s);
    if (!NT_SUCCESS(st)) return st;
    EPROCESS *p;
    st = process_from(Process, &p);
    if (NT_SUCCESS(st)) {
        ULONG off = Offset ? Offset->u.Low : 0;
        if (off >= s->Size || (off & (PAGE_SIZE - 1))) st = STATUS_INVALID_PARAMETER;
        else {
            ULONG pages = s->Pages - off / PAGE_SIZE;
            ULONG physical = ((ULONG)(ULONG_PTR)s->Base + off) & PTE_PHYSICAL;
            LONG first = find_free(pages, (physical >> 12) & 1);
            VAD *v = first < 0 ? 0 : add_vad(p, address_of((ULONG)first), pages, Protect, s);
            if (!v) st = STATUS_NO_MEMORY;
            else {
                for (ULONG i = 0; i < pages; i++)
                    MiPte[first + i] = PTE_RESERVED | PTE_COMMITTED | (physical + i * PAGE_SIZE) | bits;
                MiFlushTlb();
                ObReferenceObject(s);          /* the view keeps the pages alive */
                *Base = v->Base;
                if (ViewSize) *ViewSize = s->Size - off;
            }
        }
        ObDereferenceObject(p);
    }
    ObDereferenceObject(s);
    return st;
}
NTSTATUS NtUnmapViewOfSection(HANDLE Process, PVOID Base)
{
    EPROCESS *p;
    NTSTATUS st = process_from(Process, &p);
    if (!NT_SUCCESS(st)) return st;
    VAD *v = find_vad(p, Base);
    if (!v || !v->Section) st = STATUS_INVALID_PARAMETER;
    else drop_vad(p, v);
    ObDereferenceObject(p);
    return st;
}
NTSTATUS NtCreatePagingFile(PUNICODE_STRING Name, PLARGE_INTEGER Min, PLARGE_INTEGER Max, ULONG Priority)
{
    UNREFERENCED(Name); UNREFERENCED(Min); UNREFERENCED(Max); UNREFERENCED(Priority);
    return STATUS_NOT_IMPLEMENTED;       /* demand paging to storage is not done */
}
