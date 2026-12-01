/* Configuration manager: a volatile in-memory key tree under
 * \Registry\Machine\System, filled from config\SYSTEM at boot.
 * Writing the hive back needs storage (M6). */
#include <ntosp.h>
#include <hive.h>

typedef struct _CM_VALUE { LIST_ENTRY Entry; char Name[32]; ULONG Type, Size; UCHAR Data[128]; } CM_VALUE;
typedef struct _CM_NODE { LIST_ENTRY Entry, Keys, Values; char Name[40]; } CM_NODE;
typedef struct { CM_NODE *Node; } CM_KEY_BODY;

const OBJECT_TYPE CmKeyType = { "Key", 0 };
static CM_NODE root;
static const char prefix[] = "\\Registry\\Machine\\System";

/* path is relative to the System key */
static CM_NODE *walk(const char *path, BOOLEAN create, ULONG *created)
{
    CM_NODE *node = &root;
    while (*path) {
        if (*path == '\\') { path++; continue; }
        char part[40];
        ULONG n = 0;
        while (path[n] && path[n] != '\\' && n + 1 < sizeof(part)) part[n] = path[n], n++;
        part[n] = 0;
        path += n;
        CM_NODE *found = 0;
        for (LIST_ENTRY *e = node->Keys.Flink; e != &node->Keys; e = e->Flink) {
            CM_NODE *c = CONTAINING_RECORD(e, CM_NODE, Entry);
            if (!rtl_stricmp(c->Name, part)) { found = c; break; }
        }
        if (!found) {
            if (!create) return 0;
            found = ExAllocatePoolWithTag(sizeof(*found), POOL_TAG('C','m','K','y'));
            if (!found) return 0;
            rtl_strcpy(found->Name, part, sizeof(found->Name));
            InitializeListHead(&found->Keys);
            InitializeListHead(&found->Values);
            InsertTailList(&node->Keys, &found->Entry);
            if (created) *created = 1;
        }
        node = found;
    }
    return node;
}
static CM_VALUE *value_of(CM_NODE *node, const char *name)
{
    for (LIST_ENTRY *e = node->Values.Flink; e != &node->Values; e = e->Flink) {
        CM_VALUE *v = CONTAINING_RECORD(e, CM_VALUE, Entry);
        if (!rtl_stricmp(v->Name, name)) return v;
    }
    return 0;
}
static NTSTATUS set_value(CM_NODE *node, const char *name, ULONG type, const void *data, ULONG size)
{
    if (size > sizeof(((CM_VALUE *)0)->Data)) return STATUS_NOT_SUPPORTED;
    CM_VALUE *v = value_of(node, name);
    if (!v) {
        v = ExAllocatePoolWithTag(sizeof(*v), POOL_TAG('C','m','V','l'));
        if (!v) return STATUS_NO_MEMORY;
        rtl_strcpy(v->Name, name, sizeof(v->Name));
        InsertTailList(&node->Values, &v->Entry);
    }
    v->Type = type;
    v->Size = size;
    memcpy(v->Data, data, size);
    return STATUS_SUCCESS;
}
static void load_line(void *ctx, const char *key, const char *name, const char *value)
{
    UNREFERENCED(ctx);
    CM_NODE *node = walk(key, TRUE, 0);
    if (node && name) set_value(node, name, REG_SZ, value, (ULONG)strlen(value) + 1);
}
void CmInitSystem(const void *hive, ULONG size)
{
    InitializeListHead(&root.Keys);
    InitializeListHead(&root.Values);
    if (hive) hive_parse(hive, size, load_line, 0);
}
NTSTATUS CmReadString(const char *key, const char *value, char *out, ULONG cap)
{
    CM_NODE *node = walk(key, FALSE, 0);
    CM_VALUE *v = node ? value_of(node, value) : 0;
    if (!v) return STATUS_OBJECT_NAME_NOT_FOUND;
    rtl_strcpy(out, (const char *)v->Data, cap);
    return STATUS_SUCCESS;
}

static NTSTATUS open_key(PHANDLE handle, POBJECT_ATTRIBUTES oa, BOOLEAN create, PULONG disposition)
{
    char path[192];
    if (!handle) return STATUS_INVALID_PARAMETER;
    NTSTATUS st = ObCapturePath(oa, path, sizeof(path));
    if (!NT_SUCCESS(st)) return st;
    ULONG n = sizeof(prefix) - 1;
    char head[sizeof(prefix)];
    rtl_strcpy(head, path, sizeof(head));
    if (rtl_stricmp(head, prefix) || (path[n] && path[n] != '\\')) return STATUS_OBJECT_PATH_NOT_FOUND;
    ULONG created = 0;
    CM_NODE *node = walk(path + n, create, create ? &created : 0);
    if (!node) return create ? STATUS_NO_MEMORY : STATUS_OBJECT_NAME_NOT_FOUND;
    CM_KEY_BODY *k;
    st = ObCreateObject(&CmKeyType, sizeof(*k), (void **)&k);
    if (!NT_SUCCESS(st)) return st;
    k->Node = node;
    st = ObInsertHandle(k, handle);
    ObDereferenceObject(k);
    if (disposition) *disposition = created ? 1 : 2;
    return st;
}
NTSTATUS NtInitializeRegistry(ULONG Flag)
{
    UNREFERENCED(Flag);                        /* hive already loaded at boot */
    return STATUS_SUCCESS;
}
NTSTATUS NtCreateKey(PHANDLE Handle, ACCESS_MASK Access, POBJECT_ATTRIBUTES Oa, ULONG TitleIndex,
                     PUNICODE_STRING Class, ULONG Options, PULONG Disposition)
{
    UNREFERENCED(Access); UNREFERENCED(TitleIndex); UNREFERENCED(Class); UNREFERENCED(Options);
    return open_key(Handle, Oa, TRUE, Disposition);
}
NTSTATUS NtOpenKey(PHANDLE Handle, ACCESS_MASK Access, POBJECT_ATTRIBUTES Oa)
{
    UNREFERENCED(Access);
    return open_key(Handle, Oa, FALSE, 0);
}
NTSTATUS NtSetValueKey(HANDLE Key, PUNICODE_STRING Name, ULONG TitleIndex, ULONG Type, PVOID Data, ULONG Size)
{
    UNREFERENCED(TitleIndex);
    if (!Name || (Size && !Data)) return STATUS_INVALID_PARAMETER;
    CM_KEY_BODY *k;
    NTSTATUS st = ObReferenceByHandle(Key, &CmKeyType, (void **)&k);
    if (!NT_SUCCESS(st)) return st;
    char name[32];
    rtl_wide_to_ansi(name, sizeof(name), Name->Buffer, Name->Length / 2);
    st = set_value(k->Node, name, Type, Data, Size);
    ObDereferenceObject(k);
    return st;
}
NTSTATUS NtQueryValueKey(HANDLE Key, PUNICODE_STRING Name, ULONG Class, PVOID Info, ULONG Length, PULONG ResultLength)
{
    UNREFERENCED(Class);
    KEY_VALUE_INFO *out = Info;
    if (!Name || !out || Length < sizeof(*out)) return STATUS_BUFFER_TOO_SMALL;
    CM_KEY_BODY *k;
    NTSTATUS st = ObReferenceByHandle(Key, &CmKeyType, (void **)&k);
    if (!NT_SUCCESS(st)) return st;
    char name[32];
    rtl_wide_to_ansi(name, sizeof(name), Name->Buffer, Name->Length / 2);
    CM_VALUE *v = value_of(k->Node, name);
    if (!v) st = STATUS_OBJECT_NAME_NOT_FOUND;
    else {
        out->Type = v->Type;
        out->DataLength = v->Size;
        memcpy(out->Data, v->Data, v->Size);
        if (ResultLength) *ResultLength = sizeof(*out);
    }
    ObDereferenceObject(k);
    return st;
}
