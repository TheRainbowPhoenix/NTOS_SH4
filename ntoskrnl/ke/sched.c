/* Dispatcher: one CPU, one round-robin ready queue, an idle thread.
 * The kernel is not preemptible: it runs with interrupts masked, and the
 * only places they open are program code and the idle loop. */
#include <ntosp.h>

#define STACK_GUARD_PAGES 4
KTHREAD *KiCurrentThread;
static KTHREAD idleThread;
static LIST_ENTRY ready, reaper, allThreads;
static ULONG ticks, nextTid = 4;
static void (*tickCallbacks[8])(void);
static ULONG callbackCount;

void KiInitScheduler(void)
{
    InitializeListHead(&ready);
    InitializeListHead(&reaper);
    InitializeListHead(&allThreads);
    KiInitializeDispatcher(&idleThread.Header, NotificationEvent, 0);
    idleThread.State = THREAD_RUNNING;
    idleThread.Process = PsInitialSystemProcess;
    KiCurrentThread = &idleThread;             /* the boot stack becomes idle */
}
void KiReadyThread(KTHREAD *t)
{
    if (t->State == THREAD_TERMINATED) return;
    t->State = THREAD_READY;
    InsertTailList(&ready, &t->ReadyEntry);
}
void KiSchedule(void)
{
    KTHREAD *old = KiCurrentThread, *next = &idleThread;
    if (!IsListEmpty(&ready)) {
        next = CONTAINING_RECORD(ready.Flink, KTHREAD, ReadyEntry);
        RemoveEntryList(&next->ReadyEntry);
    } else if (old->State == THREAD_RUNNING) return;
    if (old->State == THREAD_RUNNING && old != &idleThread) KiReadyThread(old);
    next->State = THREAD_RUNNING;
    if (next == old) return;
    KiCurrentThread = next;
    HalContextSwitch(&old->Context, &next->Context);
}
/* Frees the stacks of dead threads. Idle does it, and so does process
 * creation: a program that launches one child after another may never let
 * the processor go idle, and 16 KiB per dead thread adds up quickly. */
void KiReapThreads(void)
{
    LIST_ENTRY *e = reaper.Flink;
    while (e != &reaper) {
        KTHREAD *t = CONTAINING_RECORD(e, KTHREAD, ReadyEntry);
        e = e->Flink;
        if (t == KiCurrentThread) continue;     /* still on its stack */
        RemoveEntryList(&t->ReadyEntry);
        RemoveEntryList(&t->AllEntry);
        MmFreePages(t->StackAlloc, t->StackPages + STACK_GUARD_PAGES);
        t->Stack = t->StackAlloc = 0;
        ObDereferenceObject(t);
    }
}
void KiIdleLoop(void)
{
    for (;;) {
        KiReapThreads();
        if (!IsListEmpty(&ready)) {
            idleThread.State = THREAD_READY;
            KiSchedule();
            idleThread.State = THREAD_RUNNING;
        } else HalIdle();
    }
}
int KiStackOverflow(ULONG sp)
{
    KTHREAD *t = KiCurrentThread;
    return t != &idleThread && t->Stack && sp < (ULONG)(ULONG_PTR)t->Stack + 256;
}
KTHREAD *KiCreateThread(EPROCESS *p, void (*start)(void *, void *), void *a, void *b, ULONG stackPages)
{
    KTHREAD *t;
    if (!NT_SUCCESS(ObCreateObject(&PsThreadType, sizeof(*t), (void **)&t))) return 0;
    KiInitializeDispatcher(&t->Header, NotificationEvent, 0);
    /* the programs run on this stack and nothing stops them at its end: a guard zone below it is checked by the clock
     * and the system call path (KiStackOverflow) before a deep recursion reaches another allocation */
    t->StackAlloc = MmAllocatePages(stackPages + STACK_GUARD_PAGES);
    t->Stack = t->StackAlloc ? (char *)t->StackAlloc + STACK_GUARD_PAGES * PAGE_SIZE : 0;
    if (!t->Stack) {
        ObDereferenceObject(t);
        return 0;
    }
    t->StackPages = stackPages;
    t->Process = p;
    t->ThreadId = nextTid += 4;
    t->State = THREAD_SUSPENDED;
    InitializeListHead(&t->ReadyEntry);
    InitializeListHead(&t->WaitEntry);
    InsertTailList(&p->Threads, &t->ProcessEntry);
    InsertTailList(&allThreads, &t->AllEntry);
    HalContextInit(&t->Context, t->Stack, stackPages * PAGE_SIZE, start, a, b);
    ObReferenceObject(t);                      /* held until reaped */
    return t;
}
void KiTerminateThread(KTHREAD *t, NTSTATUS status)
{
    if (t->State == THREAD_TERMINATED) return;
    if (t->State == THREAD_READY) RemoveEntryList(&t->ReadyEntry);
    if (t->State == THREAD_WAITING) RemoveEntryList(&t->WaitEntry);
    t->State = THREAD_TERMINATED;
    t->ExitStatus = status;
    RemoveEntryList(&t->ProcessEntry);
    InsertTailList(&reaper, &t->ReadyEntry);   /* stack freed by idle */
    KiSignalObject(&t->Header);
}

/* ---- waits ---- */
void KiInitializeDispatcher(DISPATCHER_HEADER *h, ULONG type, ULONG state)
{
    h->Synchronization = type == SynchronizationEvent;
    h->Signaled = state != 0;
    InitializeListHead(&h->Waiters);
}
void KiUnwaitThread(KTHREAD *t, NTSTATUS status)
{
    RemoveEntryList(&t->WaitEntry);
    t->TimedWait = 0;
    t->WaitStatus = status;
    KiReadyThread(t);
}
void KiSignalObject(DISPATCHER_HEADER *h)
{
    h->Signaled = 1;
    while (h->Signaled && !IsListEmpty(&h->Waiters)) {
        KiUnwaitThread(CONTAINING_RECORD(h->Waiters.Flink, KTHREAD, WaitEntry), STATUS_SUCCESS);
        if (h->Synchronization) h->Signaled = 0;
    }
}
void KeInitializeEvent(PKEVENT e, ULONG type, ULONG state)
{
    KiInitializeDispatcher((DISPATCHER_HEADER *)e, type, state);
}
void KeSetEvent(PKEVENT e) { KiSignalObject((DISPATCHER_HEADER *)e); }

NTSTATUS KeWaitForSingleObject(PVOID object, ULONG timeout)
{
    DISPATCHER_HEADER *h = object;
    KTHREAD *t = KiCurrentThread;
    if (h && h->Signaled) {
        if (h->Synchronization) h->Signaled = 0;
        return STATUS_SUCCESS;
    }
    if (!timeout) return STATUS_TIMEOUT;
    if (t == &idleThread) KeBugCheck(0x0A, (ULONG_PTR)h, 0, 0);
    t->State = THREAD_WAITING;
    t->TimedWait = timeout != ~0u;
    t->WakeTick = ticks + timeout;
    /* a delay waits on nothing: park the entry on itself */
    if (h) InsertTailList(&h->Waiters, &t->WaitEntry);
    else InitializeListHead(&t->WaitEntry);
    KiSchedule();
    return t->WaitStatus;
}

/* ---- clock ---- */
ULONG KeQueryTickCount(void) { return ticks; }
ULONG PsGetCurrentThreadId(void) { return (ULONG)(ULONG_PTR)KiCurrentThread; }
void KeRegisterTickCallback(void (*cb)(void))
{
    if (callbackCount < ARRAYSIZE(tickCallbacks)) tickCallbacks[callbackCount++] = cb;
}
void KiClockInterrupt(void)
{
    ticks++;
    for (LIST_ENTRY *e = allThreads.Flink; e != &allThreads; e = e->Flink) {
        KTHREAD *t = CONTAINING_RECORD(e, KTHREAD, AllEntry);
        if (t->State == THREAD_WAITING && t->TimedWait && (LONG)(ticks - t->WakeTick) >= 0)
            KiUnwaitThread(t, STATUS_TIMEOUT);
    }
    for (ULONG i = 0; i < callbackCount; i++) tickCallbacks[i]();
    /* quantum is one tick; idle switches by itself */
    if (KiCurrentThread != &idleThread) KiSchedule();
}

/* ---- system services ---- */
#define TICK_MS 10
static ULONG interval_ticks(PLARGE_INTEGER t)
{
    if (!t) return ~0u;
    /* relative NT interval: negative, 100 ns units. Low word is enough here. */
    ULONG units = t->QuadPart < 0 ? 0u - (ULONG)t->u.Low : 0;
    return units ? units / (TICK_MS * 10000u) + 1 : 0;
}
NTSTATUS NtWaitForSingleObject(HANDLE Handle, ULONG Alertable, PLARGE_INTEGER Timeout)
{
    UNREFERENCED(Alertable);
    void *body;
    NTSTATUS st = ObReferenceByHandle(Handle, 0, &body);
    if (!NT_SUCCESS(st)) return st;
    const OBJECT_TYPE *type = OB_HEADER(body)->Type;
    if (type != &ExEventType && type != &PsProcessType && type != &PsThreadType) st = STATUS_OBJECT_TYPE_MISMATCH;
    else st = KeWaitForSingleObject(body, interval_ticks(Timeout));
    ObDereferenceObject(body);
    return st;
}
NTSTATUS NtDelayExecution(ULONG Alertable, PLARGE_INTEGER Interval)
{
    UNREFERENCED(Alertable);
    ULONG n = interval_ticks(Interval);
    if (n && n != ~0u) KeWaitForSingleObject(0, n);
    else KiSchedule();
    return STATUS_SUCCESS;
}
NTSTATUS NtQuerySystemTime(PLARGE_INTEGER Time)
{
    if (!Time) return STATUS_INVALID_PARAMETER;
    HAL_TIME t;
    if (HalReadRtc(&t)) {
        TIME_FIELDS f = { (short)t.Year, (short)t.Month, (short)t.Day, (short)t.Hour, (short)t.Minute,
                          (short)t.Second, (short)t.Milliseconds, 0 };
        if (RtlTimeFieldsToTime(&f, Time)) return STATUS_SUCCESS;
    }
    /* no clock: time since boot, which reads as a date in 1601 */
    Time->QuadPart = (long long)ticks * (TICK_MS * 10000);
    return STATUS_SUCCESS;
}
