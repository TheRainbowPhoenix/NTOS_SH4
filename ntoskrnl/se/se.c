/* Security, reduced: each process has a user id and an admin flag; each
 * object has an owner and a mode (0 = admin only). No SIDs or ACLs yet. */
#include <ntosp.h>

typedef struct { ULONG UserId, IsAdmin; } TOKEN;
const OBJECT_TYPE SeTokenType = { "Token", 0 };

/* A file's security lives in its file system, which sees it as an
 * information class. Other objects keep an owner and a mode. */
static NTSTATUS security(HANDLE Handle, SECURITY_DESCRIPTOR_LITE *Descriptor, int set)
{
    if (!Descriptor) return STATUS_INVALID_PARAMETER;
    void *body;
    NTSTATUS st = ObReferenceByHandle(Handle, 0, &body);
    if (!NT_SUCCESS(st)) return st;
    EPROCESS *p = PsGetCurrentProcess();
    OBJECT_HEADER *h = OB_HEADER(body);
    if (h->Type == &IoFileType) {
        IO_STATUS_BLOCK io;
        ObDereferenceObject(body);
        if (set && !p->IsAdmin) return STATUS_ACCESS_DENIED;
        return set ? NtSetInformationFile(Handle, &io, Descriptor, sizeof(*Descriptor), FileSecurityInformationNeptune)
                   : NtQueryInformationFile(Handle, &io, Descriptor, sizeof(*Descriptor), FileSecurityInformationNeptune);
    }
    if (!set) Descriptor->OwnerId = h->OwnerId, Descriptor->Mode = h->Mode;
    else if (!p->IsAdmin && h->OwnerId != p->UserId) st = STATUS_ACCESS_DENIED;
    else h->OwnerId = Descriptor->OwnerId, h->Mode = Descriptor->Mode;
    ObDereferenceObject(body);
    return st;
}
NTSTATUS NtSetSecurityObject(HANDLE Handle, ULONG Information, SECURITY_DESCRIPTOR_LITE *Descriptor)
{
    UNREFERENCED(Information);
    return security(Handle, Descriptor, 1);
}
NTSTATUS NtQuerySecurityObject(HANDLE Handle, ULONG Information, SECURITY_DESCRIPTOR_LITE *Descriptor,
                               ULONG Length, PULONG Needed)
{
    UNREFERENCED(Information);
    if (Needed) *Needed = sizeof(*Descriptor);
    if (Length < sizeof(*Descriptor)) return STATUS_BUFFER_TOO_SMALL;
    return security(Handle, Descriptor, 0);
}
NTSTATUS NtOpenProcessToken(HANDLE Process, ACCESS_MASK Access, PHANDLE Token)
{
    UNREFERENCED(Access);
    EPROCESS *p = PsGetCurrentProcess();
    if (!Token) return STATUS_INVALID_PARAMETER;
    if (Process != NtCurrentProcess()) return STATUS_NOT_IMPLEMENTED;
    TOKEN *t;
    NTSTATUS st = ObCreateObject(&SeTokenType, sizeof(*t), (void **)&t);
    if (!NT_SUCCESS(st)) return st;
    t->UserId = p->UserId;
    t->IsAdmin = p->IsAdmin;
    st = ObInsertHandle(t, Token);
    ObDereferenceObject(t);
    return st;
}
NTSTATUS NtQueryInformationToken(HANDLE Token, ULONG Class, PVOID Buffer, ULONG Length, PULONG ReturnLength)
{
    TOKEN_USER_LITE *out = Buffer;
    if (Class != TokenUser) return STATUS_INVALID_INFO_CLASS;
    if (!out || Length < sizeof(*out)) return STATUS_BUFFER_TOO_SMALL;
    TOKEN *t;
    NTSTATUS st = ObReferenceByHandle(Token, &SeTokenType, (void **)&t);
    if (!NT_SUCCESS(st)) return st;
    out->UserId = t->UserId;
    out->IsAdmin = t->IsAdmin;
    if (ReturnLength) *ReturnLength = sizeof(*out);
    ObDereferenceObject(t);
    return STATUS_SUCCESS;
}
