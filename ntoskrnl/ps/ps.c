/* Processes and threads. */
#include <ntosp.h>

void MmCleanProcess(EPROCESS *p);
void PspUserThreadStart(void *start, void *argument); /* arch: enter program code */
ULONG_PTR PspThreadThunk(void);

static LIST_ENTRY processes;
static ULONG nextPid = 4;
EPROCESS *PsInitialSystemProcess;

/* the image is a range of the pager window and goes with MmCleanProcess */
const OBJECT_TYPE PsProcessType = { "Process", 0 };
const OBJECT_TYPE PsThreadType = { "Thread", 0 };

static EPROCESS *allocate_process(const char *name)
{
    EPROCESS *p;
    if (!NT_SUCCESS(ObCreateObject(&PsProcessType, sizeof(*p), (void **)&p))) return 0;
    KiInitializeDispatcher(&p->Header, NotificationEvent, 0);
    InitializeListHead(&p->Vads);
    InitializeListHead(&p->Threads);
    InsertTailList(&processes, &p->AllEntry);
    p->ProcessId = nextPid;
    nextPid += 4;
    p->IsAdmin = 1;                            /* no logon yet */
    p->ExitStatus = STATUS_PENDING;
    rtl_strcpy(p->ImageName, name, sizeof(p->ImageName));
    return p;
}
void PsInitSystem(void)
{
    InitializeListHead(&processes);
    PsInitialSystemProcess = allocate_process("System");
}

static void thread_startup(void *start, void *argument)
{
    /* first run of a thread: leave the kernel */
    PspUserThreadStart(start, argument);
}
NTSTATUS PsCreateProcess(const char *imagePath, const char *commandLine, const char *currentDir,
                         EPROCESS **process, KTHREAD **thread)
{
    void *image;
    ULONG pages;
    ULONG_PTR entry;
    const char *name = imagePath;
    for (const char *s = imagePath; *s; s++)
        if (*s == '\\') name = s + 1;
    KiReapThreads();
    EPROCESS *p = allocate_process(name);
    if (!p) return STATUS_NO_MEMORY;
    NTSTATUS st = LdrLoadImage(imagePath, p, &image, &pages, &entry);
    if (!NT_SUCCESS(st)) {
        MmCleanProcess(p);
        RemoveEntryList(&p->AllEntry);
        ObDereferenceObject(p);
        return st;
    }
    p->ParentId = PsGetCurrentProcess()->ProcessId;
    ULONG stack_pages = LdrStackReserve / PAGE_SIZE;
    if (stack_pages < 12) stack_pages = 12;
    if (stack_pages > 64) stack_pages = 64;
    PEB_LITE *peb = 0;
    SIZE_T size = sizeof(*peb);
    peb = MmAllocatePages((ULONG)(PAGE_ALIGN_UP(size) / PAGE_SIZE));
    KTHREAD *t = 0;
    if (peb) {
        p->Peb = peb;
        peb->ProcessId = p->ProcessId;
        peb->ParentProcessId = p->ParentId;
        rtl_ansi_to_wide(peb->ImagePath, ARRAYSIZE(peb->ImagePath), imagePath);
        rtl_ansi_to_wide(peb->CommandLine, ARRAYSIZE(peb->CommandLine), commandLine);
        rtl_ansi_to_wide(peb->CurrentDirectory, ARRAYSIZE(peb->CurrentDirectory), currentDir);
        t = KiCreateThread(p, thread_startup, (void *)entry, peb, stack_pages);
    }
    if (!t) {
        if (peb) MmFreePages(peb, (ULONG)(PAGE_ALIGN_UP(size) / PAGE_SIZE));
        MmCleanProcess(p);
        RemoveEntryList(&p->AllEntry);
        ObDereferenceObject(p);
        return STATUS_NO_MEMORY;
    }
    ObReferenceObject(p);                      /* held while it has threads */
    *process = p;
    *thread = t;
    return STATUS_SUCCESS;
}
/* ---- the task killer: Shift+Clear, Ctrl+C in a program's line input ----
 * Asked from a key handler (tick context) or from a driver, done by a system thread: the youngest process that is
 * not part of the system (smss, cmd) or one given pid is terminated, whatever it is doing. */
static KEVENT killEvent;
static volatile ULONG killPid, killPending;
static volatile int killEventReady;
static int is_smss(EPROCESS *p)
{
    const char *n = p->ImageName, *base = n, *s;
    for (s = n; *s; s++) if (*s == '\\' || *s == '/') base = s + 1;
    return !rtl_stricmp(base, "smss.exe") || p == PsInitialSystemProcess;
}
static int is_shell(EPROCESS *p)
{
    const char *n = p->ImageName, *base = n, *s;
    for (s = n; *s; s++) if (*s == '\\' || *s == '/') base = s + 1;
    return !rtl_stricmp(base, "cmd.exe") || !rtl_stricmp(base, "smss.exe") || p == PsInitialSystemProcess;
}
void PsRequestKill(ULONG pid)
{
    killPid = pid;
    killPending = 1;
    KeSetEvent(&killEvent);
}
ULONG PsCurrentProcessId(void) { return PsGetCurrentProcess()->ProcessId; }
/* the parent of a live process; ~0u when there is no such process (it ended: its children are orphans) */
ULONG PsGetParentProcessId(ULONG pid)
{
    for (LIST_ENTRY *e = processes.Flink; e != &processes; e = e->Flink) {
        EPROCESS *p = CONTAINING_RECORD(e, EPROCESS, AllEntry);
        if (!p->Exiting && p->ProcessId == pid) return p->ParentId;
    }
    return ~0u;
}
/* live processes that descend from pid (children, grandchildren ...); with kill, they are asked to end */
static EPROCESS *find_live(ULONG pid)
{
    for (LIST_ENTRY *e = processes.Flink; e != &processes; e = e->Flink) {
        EPROCESS *p = CONTAINING_RECORD(e, EPROCESS, AllEntry);
        if (!p->Exiting && p->ProcessId == pid) return p;
    }
    return 0;
}
ULONG PsDescendants(ULONG pid, int kill)
{
    ULONG n = 0;
    for (LIST_ENTRY *e = processes.Flink; e != &processes; e = e->Flink) {
        EPROCESS *p = CONTAINING_RECORD(e, EPROCESS, AllEntry), *q = p;
        int depth = 0;
        if (p->Exiting) continue;
        while (q && q->ParentId != pid && depth++ < 12) q = find_live(q->ParentId);
        if (q && q->ParentId == pid) { n++; if (kill) PsRequestKill(p->ProcessId); }
    }
    return n;
}
static void reaper(void *a, void *b)
{
    for (;;) {
        KeWaitForSingleObject(&killEvent, ~0u);
        for (;;) {                                      /* orphaned nested shells */
            EPROCESS *o = 0;
            for (LIST_ENTRY *e = processes.Blink; e != &processes && !o; e = e->Blink) {
                EPROCESS *p = CONTAINING_RECORD(e, EPROCESS, AllEntry), *q;
                int alive = 0;
                const char *n = p->ImageName, *base = n, *c;
                for (c = n; *c; c++) if (*c == '\\' || *c == '/') base = c + 1;
                if (p->Exiting || rtl_stricmp(base, "cmd.exe")) continue;
                for (LIST_ENTRY *f = processes.Flink; f != &processes; f = f->Flink) {
                    q = CONTAINING_RECORD(f, EPROCESS, AllEntry);
                    if (!q->Exiting && q->ProcessId == p->ParentId) alive = 1;
                }
                if (!alive) o = p;
            }
            if (!o) break;
            PsTerminateProcess(o, 0xC000013A);
        }
        if (!killPending) continue;
        killPending = 0;
        if (killPid == PS_KILL_ALL) {                 /* soft reboot: everything but smss goes; smss starts a fresh shell */
            for (;;) {
                EPROCESS *v = 0;
                for (LIST_ENTRY *e = processes.Blink; e != &processes; e = e->Blink) {
                    EPROCESS *p = CONTAINING_RECORD(e, EPROCESS, AllEntry);
                    if (p->Exiting || is_smss(p)) continue;
                    v = p; break;
                }
                if (!v) break;
                PsTerminateProcess(v, 0xC000013A);
            }
            continue;
        }
        EPROCESS *victim = 0;
        for (LIST_ENTRY *e = processes.Blink; e != &processes; e = e->Blink) {
            EPROCESS *p = CONTAINING_RECORD(e, EPROCESS, AllEntry);
            if (p->Exiting || is_shell(p)) continue;
            if (killPid ? p->ProcessId == killPid : 1) { victim = p; break; }
        }
        if (victim) PsTerminateProcess(victim, 0xC000013A);       /* STATUS_CONTROL_C_EXIT */
    }
}
void PsStartReaper(void)
{
    KeInitializeEvent(&killEvent, SynchronizationEvent, 0);
    killEventReady = 1;
    KTHREAD *t = KiCreateThread(PsInitialSystemProcess, reaper, 0, 0, 4);
    if (t) { KiReadyThread(t); ObDereferenceObject(t); }
}
/* a driver (win32k) learns when a thread ends, in the context of whoever ends it, before the thread is gone */
static void (*threadExit)(ULONG);
void PsRegisterThreadExit(void (*cb)(ULONG Tid)) { threadExit = cb; }
static void notify_exit(KTHREAD *t) { if (threadExit) threadExit((ULONG)(ULONG_PTR)t); }
static void process_rundown(EPROCESS *p)
{
    if (p->Exiting) return;
    p->Exiting = TRUE;
    for (ULONG i = 0; i < PROCESS_HANDLES; i++)
        if (p->Handles[i]) {
            void *body = p->Handles[i];
            p->Handles[i] = 0;
            ObReleaseHandle(body);
        }
    MmCleanProcess(p);
    if (p->Peb) MmFreePages(p->Peb, (ULONG)(PAGE_ALIGN_UP(sizeof(PEB_LITE)) / PAGE_SIZE));
    p->Peb = 0;
    RemoveEntryList(&p->AllEntry);
    KiSignalObject(&p->Header);
    /* a nested shell (cmd.exe started by a program such as progman) must not outlive its parent: it would go on
     * reading the console next to the real shell */
    if (killEventReady) KeSetEvent(&killEvent);       /* the reaper looks for orphaned shells */
}
void PsTerminateProcess(EPROCESS *p, NTSTATUS status)
{
    if (p == PsInitialSystemProcess || p->Exiting) return;
    p->ExitStatus = status;
    BOOLEAN self = p == PsGetCurrentProcess();
    LIST_ENTRY *e = p->Threads.Flink;
    while (e != &p->Threads) {
        KTHREAD *t = CONTAINING_RECORD(e, KTHREAD, ProcessEntry);
        e = e->Flink;
        notify_exit(t);
        if (t != KiCurrentThread) KiTerminateThread(t, status);
    }
    process_rundown(p);
    if (self) KiTerminateThread(KiCurrentThread, status);
    ObDereferenceObject(p);                    /* may free p: nothing touches it after */
    if (self) KiSchedule();                    /* never returns */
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
static void capture(char *out, ULONG cap, const UNICODE_STRING *s)
{
    out[0] = 0;
    if (s && s->Buffer) rtl_wide_to_ansi(out, cap, s->Buffer, s->Length / 2);
}

/* Creates the process with its first thread suspended. */
NTSTATUS NtCreateUserProcess(PHANDLE Process, PHANDLE Thread, const RTL_USER_PROCESS_PARAMETERS *Parameters, PULONG ProcessId)
{
    if (!Process || !Thread || !Parameters) return STATUS_INVALID_PARAMETER;
    char image[128], command[128], dir[128];
    capture(image, sizeof(image), Parameters->ImagePathName);
    capture(command, sizeof(command), Parameters->CommandLine);
    capture(dir, sizeof(dir), Parameters->CurrentDirectory);
    EPROCESS *p;
    KTHREAD *t;
    NTSTATUS st = PsCreateProcess(image, command, dir, &p, &t);
    if (!NT_SUCCESS(st)) return st;
    st = ObInsertHandle(p, Process);
    if (NT_SUCCESS(st)) st = ObInsertHandle(t, Thread);
    if (ProcessId) *ProcessId = p->ProcessId;
    ObDereferenceObject(t);
    if (!NT_SUCCESS(st)) PsTerminateProcess(p, st);
    ObDereferenceObject(p);                    /* creation reference */
    return st;
}
NTSTATUS NtOpenProcess(PHANDLE Handle, ACCESS_MASK Access, POBJECT_ATTRIBUTES Oa, PULONG ProcessId)
{
    UNREFERENCED(Access); UNREFERENCED(Oa);
    if (!Handle || !ProcessId) return STATUS_INVALID_PARAMETER;
    for (LIST_ENTRY *e = processes.Flink; e != &processes; e = e->Flink) {
        EPROCESS *p = CONTAINING_RECORD(e, EPROCESS, AllEntry);
        if (p->ProcessId == *ProcessId) return ObInsertHandle(p, Handle);
    }
    return STATUS_INVALID_PARAMETER;
}
NTSTATUS NtTerminateProcess(HANDLE Process, NTSTATUS ExitStatus)
{
    EPROCESS *p;
    NTSTATUS st = process_from(Process, &p);
    if (!NT_SUCCESS(st)) return st;
    if (p == PsInitialSystemProcess) st = STATUS_ACCESS_DENIED;
    ObDereferenceObject(p);
    if (NT_SUCCESS(st)) PsTerminateProcess(p, ExitStatus);
    return st;
}
NTSTATUS NtQueryInformationProcess(HANDLE Process, ULONG Class, PVOID Buffer, ULONG Length, PULONG ReturnLength)
{
    PROCESS_BASIC_INFORMATION *info = Buffer;
    if (Class != ProcessBasicInformation) return STATUS_INVALID_INFO_CLASS;
    if (!info || Length < sizeof(*info)) return STATUS_BUFFER_TOO_SMALL;
    EPROCESS *p;
    NTSTATUS st = process_from(Process, &p);
    if (!NT_SUCCESS(st)) return st;
    info->ExitStatus = p->ExitStatus;
    info->UniqueProcessId = p->ProcessId;
    info->InheritedFromUniqueProcessId = p->ParentId;
    if (ReturnLength) *ReturnLength = sizeof(*info);
    ObDereferenceObject(p);
    return STATUS_SUCCESS;
}
NTSTATUS NtCreateThreadEx(PHANDLE Thread, ACCESS_MASK Access, POBJECT_ATTRIBUTES Oa, HANDLE Process, PVOID Start,
                          PVOID Argument, ULONG Flags, SIZE_T ZeroBits, SIZE_T StackSize, SIZE_T MaxStackSize,
                          PVOID AttributeList)
{
    UNREFERENCED(Access); UNREFERENCED(Oa); UNREFERENCED(ZeroBits); UNREFERENCED(MaxStackSize);
    UNREFERENCED(AttributeList);
    if (!Thread || !Start) return STATUS_INVALID_PARAMETER;
    EPROCESS *p;
    NTSTATUS st = process_from(Process, &p);
    if (!NT_SUCCESS(st)) return st;
    ULONG pages = StackSize ? (ULONG)(PAGE_ALIGN_UP(StackSize) / PAGE_SIZE) : 2;
    KTHREAD *t = p->Exiting ? 0 : KiCreateThread(p, thread_startup, Start, Argument, pages);
    if (!t) st = STATUS_NO_MEMORY;
    else {
        st = ObInsertHandle(t, Thread);
        if (!(Flags & 1)) KiReadyThread(t);    /* 1: create suspended */
        ObDereferenceObject(t);
    }
    ObDereferenceObject(p);
    return st;
}
NTSTATUS NtResumeThread(HANDLE Thread, PULONG PreviousCount)
{
    KTHREAD *t;
    NTSTATUS st = ObReferenceByHandle(Thread, &PsThreadType, (void **)&t);
    if (!NT_SUCCESS(st)) return st;
    if (PreviousCount) *PreviousCount = t->State == THREAD_SUSPENDED;
    if (t->State == THREAD_SUSPENDED) KiReadyThread(t);
    ObDereferenceObject(t);
    return STATUS_SUCCESS;
}
NTSTATUS NtTerminateThread(HANDLE Thread, NTSTATUS ExitStatus)
{
    KTHREAD *t = KiCurrentThread;
    if (Thread == NtCurrentThread()) ObReferenceObject(t);
    else {
        NTSTATUS st = ObReferenceByHandle(Thread, &PsThreadType, (void **)&t);
        if (!NT_SUCCESS(st)) return st;
    }
    EPROCESS *p = t->Process;
    BOOLEAN last = t->State != THREAD_TERMINATED && p->Threads.Flink == &t->ProcessEntry &&
                   p->Threads.Blink == &t->ProcessEntry;
    ObDereferenceObject(t);
    if (last) PsTerminateProcess(p, ExitStatus);
    else { notify_exit(t); KiTerminateThread(t, ExitStatus); }
    if (t == KiCurrentThread) KiSchedule();
    return STATUS_SUCCESS;
}
ULONG PsQueryProcesses(SYSTEM_PROCESS_ENTRY *out, ULONG max)
{
    ULONG n = 0;
    for (LIST_ENTRY *e = processes.Flink; e != &processes && n < max; e = e->Flink, n++) {
        EPROCESS *p = CONTAINING_RECORD(e, EPROCESS, AllEntry);
        ULONG threads = 0;
        for (LIST_ENTRY *t = p->Threads.Flink; t != &p->Threads; t = t->Flink) threads++;
        out[n] = (SYSTEM_PROCESS_ENTRY){ p->ProcessId, p->ParentId, threads, p->PrivatePages, "" };
        rtl_strcpy(out[n].ImageName, p->ImageName, sizeof(out[n].ImageName));
    }
    return n;
}
