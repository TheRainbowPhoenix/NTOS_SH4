/* Object manager: typed, reference-counted objects, a name tree with
 * symbolic links, and one handle table per process. */
#include <ntosp.h>

const OBJECT_TYPE ObDirectoryType = { "Directory", 0 };
const OBJECT_TYPE ObSymlinkType = { "SymbolicLink", 0 };
static OBJECT_DIRECTORY *root;

NTSTATUS ObCreateObject(const OBJECT_TYPE *type, ULONG size, void **body)
{
    OBJECT_HEADER *h = ExAllocatePoolWithTag(sizeof(*h) + size, POOL_TAG('O','b','j',' '));
    if (!h) return STATUS_NO_MEMORY;
    h->Type = type;
    h->References = 1;
    h->Mode = 3;
    InitializeListHead(&h->Entry);
    *body = OB_BODY(h);
    if (type == &ObDirectoryType) InitializeListHead(&((OBJECT_DIRECTORY *)*body)->Children);
    return STATUS_SUCCESS;
}
void ObReferenceObject(void *body) { OB_HEADER(body)->References++; }
void ObDereferenceObject(void *body)
{
    OBJECT_HEADER *h = OB_HEADER(body);
    if (--h->References > 0) return;
    if (h->Type->Delete) h->Type->Delete(body);
    ExFreePool(h);
}
static void *child(OBJECT_DIRECTORY *dir, const char *name)
{
    for (LIST_ENTRY *e = dir->Children.Flink; e != &dir->Children; e = e->Flink) {
        OBJECT_HEADER *h = CONTAINING_RECORD(e, OBJECT_HEADER, Entry);
        if (!rtl_stricmp(h->Name, name)) return OB_BODY(h);
    }
    return 0;
}
NTSTATUS ObLookup(const char *path, void **body, char *rest, ULONG restCap, BOOLEAN followLast)
{
    char buf[192], next[192];
    rtl_strcpy(buf, path, sizeof(buf));
    for (int depth = 0; depth < 8; depth++) {
        if (buf[0] != '\\') return STATUS_OBJECT_NAME_INVALID;
        void *node = root;
        char *p = buf + 1;
        int reparsed = 0;
        while (*p) {
            char part[OB_NAME_MAX];
            ULONG n = 0;
            while (p[n] && p[n] != '\\' && n + 1 < sizeof(part)) part[n] = p[n], n++;
            part[n] = 0;
            if (p[n] && p[n] != '\\') return STATUS_OBJECT_NAME_INVALID;
            void *found = child(node, part);
            if (!found) return p[n] ? STATUS_OBJECT_PATH_NOT_FOUND : STATUS_OBJECT_NAME_NOT_FOUND;
            p += n;
            const OBJECT_TYPE *type = OB_HEADER(found)->Type;
            if (type == &ObSymlinkType && (*p || followLast)) {
                rtl_snprintf(next, sizeof(next), "%s%s", ((OBJECT_SYMLINK *)found)->Target, p);
                rtl_strcpy(buf, next, sizeof(buf));
                reparsed = 1;
                break;
            }
            node = found;
            if (type == &IoDeviceType) break;  /* the rest belongs to the driver */
            if (*p == '\\') {
                if (type != &ObDirectoryType) return STATUS_OBJECT_PATH_NOT_FOUND;
                p++;
            }
        }
        if (reparsed) continue;
        if (*p && !rest) return STATUS_OBJECT_PATH_NOT_FOUND;
        if (rest) rtl_strcpy(rest, p, restCap);
        *body = node;
        ObReferenceObject(node);
        return STATUS_SUCCESS;
    }
    return STATUS_OBJECT_NAME_INVALID;          /* link loop */
}
NTSTATUS ObInsertObject(void *body, const char *path)
{
    const char *name = path;
    for (const char *p = path; *p; p++)
        if (*p == '\\') name = p + 1;
    if (path[0] != '\\' || !*name || strlen(name) >= OB_NAME_MAX) return STATUS_OBJECT_NAME_INVALID;
    char parent[192];
    ULONG n = (ULONG)(name - path - 1);
    if (n >= sizeof(parent)) return STATUS_OBJECT_NAME_INVALID;
    memcpy(parent, path, n);
    parent[n] = 0;
    void *dir = root;
    if (n) {
        NTSTATUS st = ObLookup(parent, &dir, 0, 0, TRUE);
        if (!NT_SUCCESS(st)) return STATUS_OBJECT_PATH_NOT_FOUND;
        ObDereferenceObject(dir);
    }
    if (OB_HEADER(dir)->Type != &ObDirectoryType) return STATUS_OBJECT_PATH_NOT_FOUND;
    if (child(dir, name)) return STATUS_OBJECT_NAME_COLLISION;
    OBJECT_HEADER *h = OB_HEADER(body);
    rtl_strcpy(h->Name, name, sizeof(h->Name));
    h->Parent = OB_HEADER(dir);
    InsertTailList(&((OBJECT_DIRECTORY *)dir)->Children, &h->Entry);
    h->References++;                           /* the namespace's reference */
    return STATUS_SUCCESS;
}
NTSTATUS ObInsertHandle(void *body, PHANDLE handle)
{
    EPROCESS *p = PsGetCurrentProcess();
    OBJECT_HEADER *h = OB_HEADER(body);
    if (h->Mode == 0 && !p->IsAdmin) return STATUS_ACCESS_DENIED;
    /* As in NTOS_SH4's object table: a cookie is issued once per boot, so a
     * stale handle can never name the object that later took its slot. */
    static ULONG sequence;
    if (sequence >= 0x1FFFFF) return STATUS_INSUFFICIENT_RESOURCES;
    for (ULONG i = 0; i < PROCESS_HANDLES; i++)
        if (!p->Handles[i]) {
            p->Handles[i] = body;
            p->HandleValues[i] = (++sequence << 8 | (i + 1)) << 2;
            h->References++;
            h->HandleCount++;
            *handle = (HANDLE)(ULONG_PTR)p->HandleValues[i];
            return STATUS_SUCCESS;
        }
    return STATUS_INSUFFICIENT_RESOURCES;
}
NTSTATUS ObReferenceByHandle(HANDLE handle, const OBJECT_TYPE *type, void **body)
{
    ULONG_PTR v = (ULONG_PTR)handle, i = ((v >> 2) & 0xFF) - 1;
    EPROCESS *p = PsGetCurrentProcess();
    if (!v || (v & 3) || i >= PROCESS_HANDLES || !p->Handles[i] || p->HandleValues[i] != v)
        return STATUS_INVALID_HANDLE;
    if (type && OB_HEADER(p->Handles[i])->Type != type) return STATUS_OBJECT_TYPE_MISMATCH;
    *body = p->Handles[i];
    ObReferenceObject(*body);
    return STATUS_SUCCESS;
}
/* As in NT, a name that is not permanent goes away with the last handle. */
void ObReleaseHandle(void *body)
{
    OBJECT_HEADER *h = OB_HEADER(body);
    if (!--h->HandleCount && h->Parent && !(h->Flags & OBJ_PERMANENT)) {
        RemoveEntryList(&h->Entry);
        h->Parent = 0;
        ObDereferenceObject(body);             /* the namespace's reference */
    }
    ObDereferenceObject(body);                 /* the handle's reference */
}
NTSTATUS ObCloseHandle(HANDLE handle)
{
    void *body;
    NTSTATUS st = ObReferenceByHandle(handle, 0, &body);
    if (!NT_SUCCESS(st)) return st;
    PsGetCurrentProcess()->Handles[(((ULONG_PTR)handle >> 2) & 0xFF) - 1] = 0;
    ObReleaseHandle(body);
    ObDereferenceObject(body);                 /* the lookup's reference */
    return STATUS_SUCCESS;
}
NTSTATUS ObCapturePath(POBJECT_ATTRIBUTES oa, char *out, ULONG cap)
{
    if (!oa || !oa->ObjectName || !oa->ObjectName->Buffer) return STATUS_OBJECT_NAME_INVALID;
    if (oa->RootDirectory) return STATUS_NOT_SUPPORTED;
    rtl_wide_to_ansi(out, cap, oa->ObjectName->Buffer, oa->ObjectName->Length / 2);
    return STATUS_SUCCESS;
}
static void make_directory(const char *path)
{
    void *d;
    if (!NT_SUCCESS(ObCreateObject(&ObDirectoryType, sizeof(OBJECT_DIRECTORY), &d)) ||
        !NT_SUCCESS(ObInsertObject(d, path)))
        KeBugCheck(0x69, 0, 0, 0);
    ObDereferenceObject(d);
}
void ObInitSystem(void)
{
    ObCreateObject(&ObDirectoryType, sizeof(OBJECT_DIRECTORY), (void **)&root);
    make_directory("\\Device");
    make_directory("\\??");
    make_directory("\\BaseNamedObjects");
    IoCreateSymbolicLink("\\DosDevices", "\\??");
}

/* ---- services ---- */
NTSTATUS NtClose(HANDLE h) { return ObCloseHandle(h); }
NTSTATUS NtDuplicateObject(HANDLE SourceProcess, HANDLE Source, HANDLE TargetProcess, PHANDLE Target,
                           ACCESS_MASK Access, ULONG Attributes, ULONG Options)
{
    UNREFERENCED(Access); UNREFERENCED(Attributes); UNREFERENCED(Options);
    if (SourceProcess != NtCurrentProcess() || TargetProcess != NtCurrentProcess() || !Target)
        return STATUS_NOT_IMPLEMENTED;
    void *body;
    NTSTATUS st = ObReferenceByHandle(Source, 0, &body);
    if (!NT_SUCCESS(st)) return st;
    st = ObInsertHandle(body, Target);
    ObDereferenceObject(body);
    return st;
}
static NTSTATUS insert_and_open(void *body, POBJECT_ATTRIBUTES oa, PHANDLE h)
{
    char path[128];
    NTSTATUS st = ObCapturePath(oa, path, sizeof(path));
    if (NT_SUCCESS(st)) st = ObInsertObject(body, path);
    if (NT_SUCCESS(st)) OB_HEADER(body)->Flags |= oa->Attributes & OBJ_PERMANENT;
    if (NT_SUCCESS(st)) st = ObInsertHandle(body, h);
    ObDereferenceObject(body);
    return st;
}
NTSTATUS NtCreateDirectoryObject(PHANDLE Handle, ACCESS_MASK Access, POBJECT_ATTRIBUTES Oa)
{
    UNREFERENCED(Access);
    void *d;
    if (!Handle) return STATUS_INVALID_PARAMETER;
    NTSTATUS st = ObCreateObject(&ObDirectoryType, sizeof(OBJECT_DIRECTORY), &d);
    return NT_SUCCESS(st) ? insert_and_open(d, Oa, Handle) : st;
}
NTSTATUS NtOpenDirectoryObject(PHANDLE Handle, ACCESS_MASK Access, POBJECT_ATTRIBUTES Oa)
{
    UNREFERENCED(Access);
    char path[128];
    void *body;
    NTSTATUS st = ObCapturePath(Oa, path, sizeof(path));
    if (NT_SUCCESS(st)) st = ObLookup(path, &body, 0, 0, TRUE);
    if (!NT_SUCCESS(st)) return st;
    if (OB_HEADER(body)->Type != &ObDirectoryType) st = STATUS_OBJECT_TYPE_MISMATCH;
    else st = ObInsertHandle(body, Handle);
    ObDereferenceObject(body);
    return st;
}
/* One "name type" line per call. */
NTSTATUS NtQueryDirectoryObject(HANDLE Handle, PVOID Buffer, ULONG Length, ULONG ReturnSingle,
                                ULONG Restart, PULONG Context, PULONG ReturnLength)
{
    UNREFERENCED(ReturnSingle);
    OBJECT_DIRECTORY *d;
    if (!Buffer || !Context) return STATUS_INVALID_PARAMETER;
    NTSTATUS st = ObReferenceByHandle(Handle, &ObDirectoryType, (void **)&d);
    if (!NT_SUCCESS(st)) return st;
    if (Restart) *Context = 0;
    ULONG i = 0;
    st = STATUS_NO_MORE_ENTRIES;
    for (LIST_ENTRY *e = d->Children.Flink; e != &d->Children; e = e->Flink, i++) {
        if (i != *Context) continue;
        OBJECT_HEADER *h = CONTAINING_RECORD(e, OBJECT_HEADER, Entry);
        int n = rtl_snprintf(Buffer, Length, "%-16s %s", h->Name, h->Type->Name);
        if (ReturnLength) *ReturnLength = (ULONG)n;
        (*Context)++;
        st = STATUS_SUCCESS;
        break;
    }
    ObDereferenceObject(d);
    return st;
}
NTSTATUS NtCreateSymbolicLinkObject(PHANDLE Handle, ACCESS_MASK Access, POBJECT_ATTRIBUTES Oa, PUNICODE_STRING Target)
{
    UNREFERENCED(Access);
    OBJECT_SYMLINK *l;
    if (!Handle || !Target) return STATUS_INVALID_PARAMETER;
    NTSTATUS st = ObCreateObject(&ObSymlinkType, sizeof(*l), (void **)&l);
    if (!NT_SUCCESS(st)) return st;
    rtl_wide_to_ansi(l->Target, sizeof(l->Target), Target->Buffer, Target->Length / 2);
    return insert_and_open(l, Oa, Handle);
}
