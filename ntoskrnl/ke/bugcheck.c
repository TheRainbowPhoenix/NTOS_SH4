/* The STOP screen, in the style of NT 3.x / early Windows: a blue text screen with the code and its name, the
 * faulting registers, the drivers that were loaded and a raw dump of the kernel stack with the addresses that
 * point into the kernel marked. It adapts to the text grid (a ClassPad is 40 columns, an EX-word 100). */
#include <ntosp.h>

ULONG KiBugRegs[22];            /* gbr macl mach pr ssr spc r0..r15 of the trap, when there was one */
int KiBugHasRegs;

ULONG KeQueryTickCount(void);

static const struct { ULONG code; const char *name; } names[] = {
    { 0x0A, "IRQL_NOT_LESS_OR_EQUAL" },
    { 0x12, "UNEXPECTED_INTERRUPT" },
    { 0x1E, "KMODE_EXCEPTION_NOT_HANDLED" },
    { 0x31, "PHASE0_INITIALIZATION_FAILED" },
    { 0x4E, "PFN_LIST_CORRUPT" },
    { 0x50, "PAGE_FAULT_IN_NONPAGED_AREA" },
    { 0x69, "OBJECT_INITIALIZATION_FAILED" },
    { 0xC2, "BAD_POOL_CALLER" },
    { 0xC000021A, "STATUS_SYSTEM_PROCESS_TERMINATED" },
};

static int gridCols = 40, gridRows = 40, used;
static void line(const char *fmt, ULONG a, ULONG b, ULONG c, ULONG d)
{
    char text[130];
    if (used >= gridRows - 1) return;
    rtl_snprintf(text, sizeof(text), fmt, a, b, c, d);
    int n = (int)strlen(text);
    if (n > gridCols) n = gridCols, text[n] = 0;        /* never wrap: a wrapped line costs a second row */
    InbvDisplayString(text);
    if (n < gridCols) InbvDisplayString("\n");
    used++;
}
static const char *where(ULONG address, ULONG *offset)
{
    /* the kernel image is a PE of about 64 KiB; its exact base is not kept, so near KeBugCheck counts */
    ULONG here = (ULONG)(ULONG_PTR)KeBugCheck, base = here & ~0xFFFFu;
    if (address >= base && address < base + 0x10000u) { *offset = address - base; return "ntoskrnl"; }
    const char *name;
    ULONG_PTR entry;
    const char *best = 0;
    ULONG bestEntry = 0;
    for (ULONG i = 0; IoEnumerateDrivers(i, &name, &entry); i++)
        if (entry <= address && address - entry < 0x4000 && entry >= bestEntry) best = name, bestEntry = (ULONG)entry;
    if (best) { *offset = address - bestEntry; return best; }
    return 0;
}

void KeBugCheck(ULONG code, ULONG_PTR p1, ULONG_PTR p2, ULONG_PTR p3)
{
    INBV_INFO info;
    const char *what = "UNKNOWN_BUGCHECK";
    ULONG sp = (ULONG)__builtin_frame_address(0);
    HalDisableInterrupts();
    InbvSetBottomReserve(0);
    InbvSetColor(0x1F);
    InbvClear();
    InbvShowCursor(0);
    InbvGetInfo(&info);
    gridCols = (int)info.Columns;
    gridRows = (int)info.Rows;
    used = 0;
    for (ULONG i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        if (names[i].code == code) what = names[i].name;

    line("*** STOP: 0x%08X (0x%08X,0x%08X,0x%08X)", code, (ULONG)p1, (ULONG)p2, (ULONG)p3);
    {
        char text[64];
        rtl_snprintf(text, sizeof(text), "%s", what, 0, 0, 0);
        line("%s", (ULONG)(ULONG_PTR)text, 0, 0, 0);
    }
    line("", 0, 0, 0, 0);
    {
        EPROCESS *p = KiCurrentThread ? PsGetCurrentProcess() : 0;
        ULONG t = KeQueryTickCount();
        line("Process %s   Thread %u   Up %u s",
             (ULONG)(ULONG_PTR)(p ? p->ImageName : "(none)"), KiCurrentThread ? KiCurrentThread->ThreadId : 0, t / 100, 0);
    }
    if (KiBugHasRegs) {
        const ULONG *r = &KiBugRegs[6];
        line("PC=%08X PR=%08X SR=%08X SP=%08X", KiBugRegs[5], KiBugRegs[3], KiBugRegs[4], r[15]);
        for (int i = 0; i < 16; i += 4)
            line(gridCols >= 40 ? "R%02u..: %08X %08X %08X" : "R%u %08X %08X %08X", (ULONG)i, r[i], r[i + 1], r[i + 2]);
        sp = r[15];
    }
    line("", 0, 0, 0, 0);
    {
        const char *name;
        ULONG_PTR entry;
        int any = 0;
        for (ULONG i = 0; IoEnumerateDrivers(i, &name, &entry); i++) {
            if (!any) line("Base     Name", 0, 0, 0, 0), any = 1;
            line("%08X %s", (ULONG)entry, (ULONG)(ULONG_PTR)name, 0, 0);
            if (used > gridRows / 2 + 2) break;
        }
        if (any) line("", 0, 0, 0, 0);
    }
    line("Address  dword dump   Build [0.2.10]", 0, 0, 0, 0);
    {
        const ULONG *stack = (const ULONG *)(sp & ~3u);
        int footer = 3;
        for (int i = 0; used < gridRows - footer - 1; i += 2) {
            ULONG a = stack[i], b = stack[i + 1], oa = 0, ob = 0;
            const char *na = where(a, &oa), *nb = where(b, &ob);
            if (na || nb) line("%08X %08X %08X *", (ULONG)(ULONG_PTR)(stack + i), a, b, 0);
            else line("%08X %08X %08X", (ULONG)(ULONG_PTR)(stack + i), a, b, 0);
        }
    }
    line("", 0, 0, 0, 0);
    line("Restart the device. If this keeps", 0, 0, 0, 0);
    line("happening, report the STOP line.", 0, 0, 0, 0);
    for (;;) HalHalt(ShutdownNoReboot);
}
