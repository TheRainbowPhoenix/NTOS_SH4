/* KiSystemStartup: phase-by-phase initialisation, then the first process. */
#include <ntosp.h>
#ifndef NEPTUNE_SIM
#include "../mm/pager.h"
ULONG MmLowWater(int reset);
ULONG ExTrimPool(void);
static ULONG tileCache[33 * 33];                /* checksums of what the panel shows (hal/sh/io.c) */
#endif

void BvInitialize(USHORT *framebuffer);
ULONG PsQueryProcesses(SYSTEM_PROCESS_ENTRY *out, ULONG max);
NTSTATUS LdrLoadNtdll(void);

static const LOADER_PARAMETER_BLOCK *loaderBlock;
static ULONG kernelPages;

static void step(const char *text)
{
    if (!loaderBlock->DebugBoot) return;
    InbvDisplayString(text);
    InbvDisplayString("\n");
}
static void must(NTSTATUS st, ULONG phase)
{
    if (!NT_SUCCESS(st)) KeBugCheck(0x31, phase, (ULONG)st, 0);
}
/* Runs in a system thread, because loading drivers and images may block. */
static void phase1(void *a, void *b)
{
    UNREFERENCED(a); UNREFERENCED(b);
    char line[64];
    for (ULONG i = 1; i < loaderBlock->ModuleCount; i++) {
        const LOADER_MODULE *m = &loaderBlock->Modules[i];
        NTSTATUS st = IoLoadDriver(m->Name, m->Entry);
        rtl_snprintf(line, sizeof(line), "Io: %-12s %s", m->Name, NT_SUCCESS(st) ? "started" : "FAILED");
        step(line);
    }
    must(IoCreateSymbolicLink("\\SystemRoot", "\\Device\\Ramdisk0\\Windows"), 2);
#ifndef NEPTUNE_SIM
    must(LdrLoadNtdll(), 3);
#endif
    step("Se: system token ready");
    EPROCESS *smss;
    KTHREAD *thread;
    must(PsCreateProcess("\\SystemRoot\\System32\\smss.exe", "smss", "\\??\\C:\\", &smss, &thread), 4);
    step("Ps: starting smss.exe");
    KiReadyThread(thread);
    ObDereferenceObject(thread);
    KeWaitForSingleObject(smss, ~0u);
    KeBugCheck(0xC000021A, (ULONG)smss->ExitStatus, 0, 0); /* the session manager died */
}
void KiSystemStartup(const LOADER_PARAMETER_BLOCK *block)
{
    static LOADER_PARAMETER_BLOCK copy;
    if (block->Magic != LOADER_MAGIC || block->Size != sizeof(*block))
        for (;;) HalHalt(ShutdownNoReboot);
    memcpy(&copy, block, sizeof(copy));        
    loaderBlock = &copy;
    HalDisableInterrupts();
    HalInitialize(loaderBlock);
    HalVideoSetCache(tileCache);

    /* the frame buffer comes first so every later step can speak */
    ULONG_PTR free = PAGE_ALIGN_UP(copy.FreeBase);
    BvInitialize((USHORT *)free);
    free += PAGE_ALIGN_UP(BV_BUFFER_BYTES(HalBoard));
    if (copy.DebugBoot) {
        char line[64];
        InbvDisplayString("Neptune OS 0.3.4\n");
        rtl_snprintf(line, sizeof(line), "HAL: %s %ux%u", HalBoard->Name, HalBoard->Width, HalBoard->Height);
        step(line);
    }
    if (free >= copy.FreeTop || copy.FreeTop - free < 2 * PAGE_SIZE)
        KeBugCheck(0x31, 0, (ULONG)free, (ULONG)copy.FreeTop);
    MmInitSystem(free, copy.FreeTop);
#ifndef NEPTUNE_SIM
    if (copy.ExtraBase && !MmAddMemoryRange(copy.ExtraBase, copy.ExtraTop))
        KeBugCheck(0x31, 0, (ULONG)copy.ExtraBase, (ULONG)copy.ExtraTop);
#endif
#ifndef NEPTUNE_SIM
    MiInitializePager();
#endif
    ULONG total, available;
    MmQueryStatistics(&total, &available);
    {
        char line[64];
        rtl_snprintf(line, sizeof(line), "Mm: %u KiB free", available * 4);
        step(line);
    }
    kernelPages = (ULONG)(PAGE_ALIGN_UP(copy.Modules[0].Size) / PAGE_SIZE);
    PsInitSystem();
    KiInitScheduler();
    step("Ke: dispatcher ready");
    ObInitSystem();
    step("Ob: namespace ready");
    ExInitSystem();
    LdrInitSystem(loaderBlock);
    IoInitSystem(loaderBlock);
    step("Io: manager ready");
    ULONG hiveSize = 0;
    const void *hive = LdrFindBootFile("\\Windows\\System32\\config\\SYSTEM", &hiveSize);
    CmInitSystem(hive, hiveSize);
    step("Cm: SYSTEM hive loaded");

    KTHREAD *t = KiCreateThread(PsInitialSystemProcess, phase1, 0, 0, 4);
    if (!t) KeBugCheck(0x31, 1, 0, 0);
    KiReadyThread(t);
    ObDereferenceObject(t);
    PsStartReaper();
    HalStartClock(100);
    KiIdleLoop();
}

/* ---- system information, display, shutdown ---- */
NTSTATUS NtDisplayString(PUNICODE_STRING String)
{
    char text[256];
    if (!String || !String->Buffer) return STATUS_INVALID_PARAMETER;
    rtl_wide_to_ansi(text, sizeof(text), String->Buffer, String->Length / 2);
    InbvDisplayString(text);
    return STATUS_SUCCESS;
}
NTSTATUS NtQuerySystemInformation(ULONG Class, PVOID Buffer, ULONG Length, PULONG ReturnLength)
{
    ULONG used = 0;
    if (!Buffer) return STATUS_INVALID_PARAMETER;
    if (Class == SystemBasicInformation) {
        SYSTEM_BASIC_INFORMATION *i = Buffer;
        SYSTEM_PROCESS_ENTRY p[16];
        if (Length < sizeof(*i)) return STATUS_BUFFER_TOO_SMALL;
        memset(i, 0, sizeof(*i));
        i->PageSize = PAGE_SIZE;
        MmQueryStatistics(&i->PhysicalPages, &i->FreePages);
        i->ProcessCount = PsQueryProcesses(p, 16);
        i->TickCount = KeQueryTickCount();
        i->KernelPages = kernelPages;
        rtl_strcpy(i->BoardName, HalBoard->Name, sizeof(i->BoardName));
        used = sizeof(*i);
    } else if (Class == SystemTimeOfDayInformation) {
        SYSTEM_TIMEOFDAY_LITE *t = Buffer;
        HAL_TIME now;
        if (Length < sizeof(*t)) return STATUS_BUFFER_TOO_SMALL;
        t->UptimeMilliseconds = KeQueryTickCount() * 10u;
        t->HasRealTimeClock = (ULONG)HalReadRtc(&now);
        used = sizeof(*t);
    } else if (Class == SystemProcessInformation) {
        used = PsQueryProcesses(Buffer, Length / sizeof(SYSTEM_PROCESS_ENTRY)) * sizeof(SYSTEM_PROCESS_ENTRY);
    } else if (Class == SystemModuleInformation) {
        used = LdrQueryModules(Buffer, Length / sizeof(SYSTEM_MODULE_ENTRY)) * sizeof(SYSTEM_MODULE_ENTRY);
    } else if (Class == 100) {                          /* SystemTlbInformation: the number of TLB refills so far (a unit that cannot take a miss, such as the SH7305 BTU, checks it) */
        if (Length < 4) return STATUS_BUFFER_TOO_SMALL;
        MiTlbStatistics((ULONG *)Buffer);
        used = 4;
    } else if (Class == 102) {                          /* contiguous physical pages, answered as their P1 address: memory the SH7305 BTU can use without the TLB */
        ULONG *u = Buffer;
        if (Length < 8) return STATUS_BUFFER_TOO_SMALL;
        u[1] = (ULONG)(ULONG_PTR)MmAllocatePages(u[0]);
        used = 8;
    } else if (Class == 103) {                          /* ... and give them back */
        ULONG *u = Buffer;
        if (Length < 8) return STATUS_BUFFER_TOO_SMALL;
        if (u[1]) MmFreePages((void *)(ULONG_PTR)u[1], u[0]);
        used = 8;
    } else if (Class == 104) {                          /* trim: free what can be freed now (the stacks of dead threads); answers the free pages after it */
        ULONG *u = Buffer, total, freep;
        if (Length < 8) return STATUS_BUFFER_TOO_SMALL;
        MmQueryStatistics(&total, &freep);
        u[1] = freep;
        KiReapThreads();
        ExTrimPool();
        MmQueryStatistics(&total, &freep);
        u[0] = freep;                                   /* after; u[1] is before */
        used = 8;
    } else if (Class == 106) {                          /* fewest free pages since the last reset: in = 1 resets */
        ULONG *u = Buffer;
        if (Length < 8) return STATUS_BUFFER_TOO_SMALL;
        u[1] = MmLowWater((int)u[0]);                   /* u[1] first: u[0] is the request */
        u[0] = u[1];
        used = 8;
    } else return STATUS_INVALID_INFO_CLASS;
    if (ReturnLength) *ReturnLength = used;
    return STATUS_SUCCESS;
}
NTSTATUS NtFlushInstructionCache(HANDLE Process, PVOID Base, SIZE_T Length)
{
    if (Process != NtCurrentProcess() || !Base) return STATUS_INVALID_PARAMETER;
    HalSweepCache(Base, (ULONG)Length);
    return STATUS_SUCCESS;
}
NTSTATUS NtShutdownSystem(ULONG Action)
{
    if (!PsGetCurrentProcess()->IsAdmin) return STATUS_ACCESS_DENIED;
    const HOST_BRIDGE *host = IoGetHostBridge();
    if (Action != ShutdownReboot && host && host->Exit) {
        InbvDisplayString("\nReturning to the host system...\n");
        HalDisableInterrupts();
        host->Exit();                          /* does not return */
    }
    InbvDisplayString(Action == ShutdownReboot ? "\nRestarting...\n"
                                               : "\nIt is now safe to reset your device.\n");
    HalHalt(Action);
    return STATUS_SUCCESS;
}
void DbgPrint(const char *fmt, ...)
{
    char line[160];
    va_list ap;
    va_start(ap, fmt);
    rtl_vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    for (const char *p = line; *p; p++) HalDebugPutc(*p);
}
const HAL_BOARD *HalGetBoard(void) { return HalBoard; }
