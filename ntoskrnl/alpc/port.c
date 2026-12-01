/* Message ports, reduced: a named port with a message queue. Connecting
 * gives a handle to the same queue; replies and shared views come later. */
#include <ntosp.h>

#define PORT_DEPTH 8
typedef struct { KEVENT Ready; ULONG Head, Count; PORT_MESSAGE Queue[PORT_DEPTH]; } PORT;
const OBJECT_TYPE AlpcPortType = { "ALPC Port", 0 };

NTSTATUS NtAlpcCreatePort(PHANDLE Handle, POBJECT_ATTRIBUTES Oa, PVOID Attributes)
{
    UNREFERENCED(Attributes);
    if (!Handle) return STATUS_INVALID_PARAMETER;
    PORT *port;
    NTSTATUS st = ObCreateObject(&AlpcPortType, sizeof(*port), (void **)&port);
    if (!NT_SUCCESS(st)) return st;
    KeInitializeEvent(&port->Ready, SynchronizationEvent, 0);
    if (Oa && Oa->ObjectName) {
        char path[128];
        st = ObCapturePath(Oa, path, sizeof(path));
        if (NT_SUCCESS(st)) st = ObInsertObject(port, path);
    }
    if (NT_SUCCESS(st)) st = ObInsertHandle(port, Handle);
    ObDereferenceObject(port);
    return st;
}
NTSTATUS NtConnectPort(PHANDLE Handle, PUNICODE_STRING Name, PVOID Qos, PVOID ClientView, PVOID ServerView,
                       PULONG MaxMessage, PVOID Info, PULONG InfoLength)
{
    UNREFERENCED(Qos); UNREFERENCED(ClientView); UNREFERENCED(ServerView); UNREFERENCED(Info);
    UNREFERENCED(InfoLength);
    if (!Handle || !Name) return STATUS_INVALID_PARAMETER;
    char path[128];
    rtl_wide_to_ansi(path, sizeof(path), Name->Buffer, Name->Length / 2);
    void *port;
    NTSTATUS st = ObLookup(path, &port, 0, 0, TRUE);
    if (!NT_SUCCESS(st)) return st;
    if (OB_HEADER(port)->Type != &AlpcPortType) st = STATUS_OBJECT_TYPE_MISMATCH;
    else st = ObInsertHandle(port, Handle);
    if (MaxMessage) *MaxMessage = sizeof(((PORT_MESSAGE *)0)->Data);
    ObDereferenceObject(port);
    return st;
}
NTSTATUS NtRequestPort(HANDLE Handle, PORT_MESSAGE *Message)
{
    PORT *port;
    if (!Message || Message->DataLength > sizeof(Message->Data)) return STATUS_INVALID_PARAMETER;
    NTSTATUS st = ObReferenceByHandle(Handle, &AlpcPortType, (void **)&port);
    if (!NT_SUCCESS(st)) return st;
    if (port->Count == PORT_DEPTH) st = STATUS_INSUFFICIENT_RESOURCES;
    else {
        port->Queue[(port->Head + port->Count++) % PORT_DEPTH] = *Message;
        KeSetEvent(&port->Ready);
    }
    ObDereferenceObject(port);
    return st;
}
NTSTATUS NtReplyWaitReceivePort(HANDLE Handle, PVOID *Context, PORT_MESSAGE *Reply, PORT_MESSAGE *Receive)
{
    UNREFERENCED(Context);
    PORT *port;
    if (Reply) return STATUS_NOT_IMPLEMENTED;
    if (!Receive) return STATUS_INVALID_PARAMETER;
    NTSTATUS st = ObReferenceByHandle(Handle, &AlpcPortType, (void **)&port);
    if (!NT_SUCCESS(st)) return st;
    while (!port->Count) KeWaitForSingleObject(&port->Ready, ~0u);
    *Receive = port->Queue[port->Head];
    port->Head = (port->Head + 1) % PORT_DEPTH;
    port->Count--;
    ObDereferenceObject(port);
    return STATUS_SUCCESS;
}
