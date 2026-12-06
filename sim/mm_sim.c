/* Virtual memory and sections.
 * v0.1 has no MMU translation: every process sees physical (P1) addresses,
 * a "reservation" is backed at once, and page protection is recorded but not
 * enforced. The system calls and the VAD list are shaped so that milestone
 * M4 can put page tables underneath without changing callers. */
#include <ntosp.h>

typedef struct { void *Base; ULONG Pages, Size; } SECTION;

static void section_delete(void *body)
{
    SECTION *s = body;
    MmFreePages(s->Base, s->Pages);
}
const OBJECT_TYPE MmSectionType = { "Section", section_delete };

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
static void drop_vad(EPROCESS *p, VAD *v)
{
    if (v->Section) ObDereferenceObject(v->Section);
    else {
        MmFreePages(v->Base, v->Pages);
        p->PrivatePages -= v->Pages;
    }
    RemoveEntryList(&v->Entry);
    ExFreePool(v);
}
void MmCleanProcess(EPROCESS *p)
{
    while (!IsListEmpty(&p->Vads)) drop_vad(p, CONTAINING_RECORD(p->Vads.Flink, VAD, Entry));
}

NTSTATUS NtAllocateVirtualMemory(HANDLE Process, PVOID *Base, ULONG ZeroBits, PSIZE_T Size, ULONG Type, ULONG Protect)
{
    UNREFERENCED(ZeroBits);
    if (!Base || !Size || !*Size || !(Type & (MEM_COMMIT | MEM_RESERVE))) return STATUS_INVALID_PARAMETER;
    EPROCESS *p;
    NTSTATUS st = process_from(Process, &p);
    if (!NT_SUCCESS(st)) return st;
    ULONG pages = (ULONG)(PAGE_ALIGN_UP(*Size) / PAGE_SIZE);
    if (*Base) {
        /* committing inside an earlier reservation: already backed */
        VAD *v = find_vad(p, *Base);
        st = v && (Type & MEM_COMMIT) ? STATUS_SUCCESS : STATUS_NOT_SUPPORTED;
    } else {
        void *mem = MmAllocatePages(pages);
        if (!mem) st = STATUS_NO_MEMORY;
        else if (!add_vad(p, mem, pages, Protect, 0)) MmFreePages(mem, pages), st = STATUS_NO_MEMORY;
        else *Base = mem, *Size = (SIZE_T)pages * PAGE_SIZE, p->PrivatePages += pages;
    }
    ObDereferenceObject(p);
    return st;
}
NTSTATUS NtFreeVirtualMemory(HANDLE Process, PVOID *Base, PSIZE_T Size, ULONG FreeType)
{
    if (!Base || !(FreeType & MEM_RELEASE)) return STATUS_NOT_SUPPORTED;
    EPROCESS *p;
    NTSTATUS st = process_from(Process, &p);
    if (!NT_SUCCESS(st)) return st;
    VAD *v = find_vad(p, *Base);
    if (!v || v->Base != *Base || v->Section) st = STATUS_INVALID_PARAMETER;
    else {
        if (Size) *Size = (SIZE_T)v->Pages * PAGE_SIZE;
        drop_vad(p, v);
    }
    ObDereferenceObject(p);
    return st;
}
NTSTATUS NtProtectVirtualMemory(HANDLE Process, PVOID *Base, PSIZE_T Size, ULONG NewProtect, PULONG OldProtect)
{
    UNREFERENCED(Size);
    EPROCESS *p;
    NTSTATUS st = process_from(Process, &p);
    if (!NT_SUCCESS(st)) return st;
    VAD *v = Base ? find_vad(p, *Base) : 0;
    if (!v) st = STATUS_INVALID_PARAMETER;
    else {
        if (OldProtect) *OldProtect = v->Protect;
        v->Protect = NewProtect;          /* recorded only, see top of file */
    }
    ObDereferenceObject(p);
    return st;
}
NTSTATUS NtCreateSection(PHANDLE Handle, ACCESS_MASK Access, POBJECT_ATTRIBUTES Oa, PLARGE_INTEGER MaximumSize,
                         ULONG Protect, ULONG Attributes, HANDLE File)
{
    UNREFERENCED(Access); UNREFERENCED(Protect); UNREFERENCED(Attributes);
    ULONG size = MaximumSize ? MaximumSize->u.Low : 0;
    if (!Handle || File) return File ? STATUS_NOT_IMPLEMENTED : STATUS_INVALID_PARAMETER;
    if (!size) return STATUS_INVALID_PARAMETER;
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
    if (!Base) return STATUS_INVALID_PARAMETER;
    SECTION *s;
    NTSTATUS st = ObReferenceByHandle(Section, &MmSectionType, (void **)&s);
    if (!NT_SUCCESS(st)) return st;
    EPROCESS *p;
    st = process_from(Process, &p);
    if (NT_SUCCESS(st)) {
        ULONG off = Offset ? Offset->u.Low : 0;
        if (off >= s->Size || (off & (PAGE_SIZE - 1))) st = STATUS_INVALID_PARAMETER;
        else if (!add_vad(p, (char *)s->Base + off, s->Pages - off / PAGE_SIZE, Protect, s)) st = STATUS_NO_MEMORY;
        else {
            ObReferenceObject(s);          /* the view keeps the pages alive */
            *Base = (char *)s->Base + off;
            if (ViewSize) *ViewSize = s->Size - off;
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
    return STATUS_NOT_IMPLEMENTED;       /* needs the MMU (M4) and storage (M6) */
}
NTSTATUS NtQueryVirtualMemory(HANDLE Process, PVOID Base, ULONG Class, PVOID Buffer, SIZE_T Length, PSIZE_T Result)
{
    (void)Process; (void)Base; (void)Class; (void)Buffer; (void)Length; (void)Result;
    return STATUS_NOT_IMPLEMENTED;
}
void *MmAllocateImage(EPROCESS *p, ULONG pages, const UCHAR *map) { (void)p; (void)pages; (void)map; return 0; }
void MmProtectImageRange(void *b, ULONG l, ULONG p) { (void)b; (void)l; (void)p; }
