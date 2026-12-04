/* Events, time, and the input class queue shared by keyboard drivers. */
#include <ntosp.h>

const OBJECT_TYPE ExEventType = { "Event", 0 };

#define INPUT_MAX 128
static ULONG queue[INPUT_MAX], qhead, qtail;
static KEVENT inputEvent;

void ExInitSystem(void) { KeInitializeEvent(&inputEvent, SynchronizationEvent, 0); }

void IoPostInput(ULONG c)
{
    ULONG next = (qtail + 1) % INPUT_MAX;
    if (next == qhead) return;                 /* full: drop */
    queue[qtail] = c;
    qtail = next;
    KeSetEvent(&inputEvent);
}
/* While the window system owns the screen it is the only reader of the input: the console (cmd, TC) waits, so a
 * key or a touch never goes to a console program that is merely sitting behind a GUI program. */
static int inputGrabbed;
void IoGrabInput(int on)
{
    inputGrabbed = on != 0;
    if (!on) qhead = qtail;                    /* what was typed for the windows is not for the console */
}
int IoReadInputGrabbed(ULONG *c)               /* the window system's own, never blocks */
{
    if (qhead == qtail) return 0;
    *c = queue[qhead];
    qhead = (qhead + 1) % INPUT_MAX;
    return 1;
}
ULONG IoReadInput(void)
{
    while (qhead == qtail || inputGrabbed) KeWaitForSingleObject(&inputEvent, inputGrabbed ? 5 : ~0u);
    ULONG c = queue[qhead];
    qhead = (qhead + 1) % INPUT_MAX;
    return c;
}

int IoReadInputTimeout(ULONG *c, ULONG ticks)
{
    if (inputGrabbed) {
        if (ticks) KeWaitForSingleObject(&inputEvent, ticks);
        return 0;
    }
    if (qhead == qtail && ticks) KeWaitForSingleObject(&inputEvent, ticks);
    if (qhead == qtail || inputGrabbed) return 0;
    *c = IoReadInput();
    return 1;
}

static void (*keyboardView)(int);
static int keyboardVisible;

void IoRegisterKeyboardView(void (*show)(int))
{
    keyboardView = show;
    keyboardVisible = 1;
}
void IoSetKeyboardVisible(int visible)
{
    if (!keyboardView || !visible == !keyboardVisible) return;
    keyboardVisible = visible != 0;
    keyboardView(keyboardVisible);
}
int IoQueryKeyboardVisible(void) { return keyboardVisible; }

static NTSTATUS event_op(HANDLE h, int set, PULONG previous)
{
    KEVENT *e;
    NTSTATUS st = ObReferenceByHandle(h, &ExEventType, (void **)&e);
    if (!NT_SUCCESS(st)) return st;
    if (previous) *previous = e->Signaled;
    if (set) KeSetEvent(e);
    else e->Signaled = 0;
    ObDereferenceObject(e);
    return STATUS_SUCCESS;
}
NTSTATUS NtSetEvent(HANDLE h, PULONG prev) { return event_op(h, 1, prev); }
NTSTATUS NtResetEvent(HANDLE h, PULONG prev) { return event_op(h, 0, prev); }
NTSTATUS NtCreateEvent(PHANDLE Handle, ACCESS_MASK Access, POBJECT_ATTRIBUTES Oa, ULONG Type, ULONG InitialState)
{
    UNREFERENCED(Access);
    if (!Handle) return STATUS_INVALID_PARAMETER;
    KEVENT *e;
    NTSTATUS st = ObCreateObject(&ExEventType, sizeof(*e), (void **)&e);
    if (!NT_SUCCESS(st)) return st;
    KeInitializeEvent(e, Type, InitialState);
    if (Oa && Oa->ObjectName) {
        char path[128];
        st = ObCapturePath(Oa, path, sizeof(path));
        if (NT_SUCCESS(st)) st = ObInsertObject(e, path);
    }
    if (NT_SUCCESS(st)) st = ObInsertHandle(e, Handle);
    ObDereferenceObject(e);
    return st;
}
