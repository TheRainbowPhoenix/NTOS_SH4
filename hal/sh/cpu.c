/* Kernel-only SH code: vectors, interrupt controller, clock, trap dispatch,
 * threads' first frame, the system-call path. */
#include "shdefs.h"
#include <ntosp.h>
#include "../../ntoskrnl/mm/pager.h"
#include <sysgate.h>

typedef struct { ULONG gbr, macl, mach, pr, ssr, spc, r[16]; } KTRAP_FRAME;

extern char KiVectorBase[];
extern ULONG KiBugRegs[22];
extern int KiBugHasRegs;
static void record(const KTRAP_FRAME *f)
{
    memcpy(KiBugRegs, f, sizeof(KTRAP_FRAME));
    KiBugHasRegs = 1;
}
void KiThreadTrampoline(void);
ULONG KiServiceArguments(ULONG number);

#define EXPEVT R32(0xFF000024)
#define INTEVT R32(0xFF000028)
#define TRA    R32(0xFF000020)
#define SR_BL  0x10000000u
#define SR_IMASK 0xF0u

static ULONG get_sr(void) { ULONG v; __asm__ volatile("stc sr,%0" : "=r"(v)); return v; }
static void set_sr(ULONG v) { __asm__ volatile("ldc %0,sr" : : "r"(v) : "memory"); }
void HalDisableInterrupts(void) { set_sr(get_sr() | SR_IMASK); }
void HalEnableInterrupts(void) { set_sr(get_sr() & ~(SR_IMASK | SR_BL)); }

void HalInitialize(const LOADER_PARAMETER_BLOCK *b)
{
    const HAL_BOARD *board = HalQueryBoard(b->BoardId);
    if (board) HalBoard = board;
    if (HalBoard->ScifBase) R16(HalBoard->ScifBase + 0x08) = 0x30; /* TE, RE */
    __asm__ volatile("ldc %0,vbr" : : "r"(KiVectorBase));
    set_sr((get_sr() & ~SR_BL) | SR_IMASK);
}

/* TMU channel 0, clocked at peripheral clock / 4, same layout on both SoCs */
#define TMU_TSTR  R8(HalBoard->TmuBase + 0x04)
#define TMU_TCOR0 R32(HalBoard->TmuBase + 0x08)
#define TMU_TCNT0 R32(HalBoard->TmuBase + 0x0C)
#define TMU_TCR0  R16(HalBoard->TmuBase + 0x10)
void HalStartClock(ULONG hz)
{
    ULONG reload = HalBoard->PeripheralHz / 4 / hz;
    if (HalBoard->Id == BOARD_QEMU_SH4EB) {
        R16(0xFFD00004) = (R16(0xFFD00004) & 0x0FFF) | 0xF000; /* IPRA: TMU0 */
    } else {
        /* SH7305 INTC: TMU0 priority in IPRA[15:12], unmask IMR4 bit 4 */
        R16(0xA4080000) = (R16(0xA4080000) & 0x0FFF) | 0xF000;
        R8(0xA40800C0 + 4 * 4) = 1 << 4;
    }
    TMU_TSTR &= (UCHAR)~1;
    TMU_TCOR0 = reload;
    TMU_TCNT0 = reload;
    TMU_TCR0 = 0x0020;                          /* underflow interrupt, Pphi/4 */
    TMU_TSTR |= 1;
}
void HalIdle(void)
{
    HalEnableInterrupts();
    __asm__ volatile("sleep");
    HalDisableInterrupts();
}
void HalHalt(ULONG action)
{
    HalDisableInterrupts();
    if (action == ShutdownReboot) {
        /* manual reset: raise an exception with SR.BL set */
        set_sr(get_sr() | SR_BL);
        __asm__ volatile("trapa #0");
    }
    for (;;) __asm__ volatile("sleep");
}
void HalContextInit(KCONTEXT *ctx, void *stack, ULONG size, void (*entry)(void *, void *), void *a, void *b)
{
    ULONG *sp = (ULONG *)((char *)stack + size);
    /* matches the pop order of HalContextSwitch */
    *--sp = (ULONG)entry;                       /* r8 */
    *--sp = (ULONG)a;                           /* r9 */
    *--sp = (ULONG)b;                           /* r10 */
    for (int i = 11; i <= 14; i++) *--sp = 0;
    *--sp = (ULONG)KiThreadTrampoline;          /* pr */
    *--sp = 0;                                  /* mach */
    *--sp = 0;                                  /* macl */
    *--sp = 0;                                  /* gbr */
    ctx->Sp = (ULONG_PTR)sp;
}
/* Thread leaves the kernel for program code. */
void PspUserThreadStart(void *start, void *argument)
{
    HalEnableInterrupts();
    ((void (*)(void *))start)(argument);
    HalDisableInterrupts();                     /* entry returned: end the thread */
    NtTerminateThread(NtCurrentThread(), 0);
}

static void stack_overflow(KTRAP_FRAME *f)
{
    EPROCESS *p = PsGetCurrentProcess();
    if (p != PsInitialSystemProcess && KiStackOverflow(f->r[15])) {
        char line[96];
        rtl_snprintf(line, sizeof(line), "\n%s: stack overflow at PC %08X\n", p->ImageName, f->spc);
        InbvDisplayString(line);
        PsTerminateProcess(p, 0xC00000FDu);     /* STATUS_STACK_OVERFLOW; does not return */
    }
}
#ifndef NT_SLIM   /* NT_SLIM=1 compiles the debugger and the UBC out (UPDADN2) */
/* ---- debugger support ------------------------------------------------------------------------------------------
 * A program that installs a handler (TRAPA #0x2B, r4 = handler) is its own debugger: a breakpoint (TRAPA #0x2D) or a
 * fault pushes the registers on the program's own stack as a DBG_CONTEXT and enters the handler with r4 = the context;
 * the handler ends with TRAPA #0x2C (r4 = the context, possibly changed) and the program goes on from there.  The
 * debugger library (sh4cc/neptune/dbg.c) plants and removes the TRAPA instructions itself.  The handler runs in user
 * mode with the program's rights; one debugged process at a time. */
typedef struct { ULONG r[16], pc, pr, gbr, macl, mach, sr, event, address; } DBG_CONTEXT;
static EPROCESS *dbgProcess;
static ULONG dbgHandler;
static int on_stack(ULONG a, ULONG n)           /* inside the running thread's own stack (above its guard zone) */
{
    KTHREAD *t = KiCurrentThread;
    ULONG lo = (ULONG)(ULONG_PTR)t->Stack, hi = lo + t->StackPages * PAGE_SIZE;
    return t->Stack && a >= lo + 256 && a + n <= hi && !(a & 3);
}
/* hardware breakpoints: the user break controller (UBC, 0xFF200000).  TRAPA #0x2A, r4 = operation:
 * -1 probe (returns 1 if there is a UBC), 0 everything off, 1 break after the instruction at r5, 2 watch the address r5
 * (r6: 1 read, 2 write, 3 both), 3 single-step the instruction at r5; 4 = stop stepping.  Channel 0 does break/step, channel 1 the watch.
 * A break is the general exception 0x1E0 and enters the debugger like a TRAPA breakpoint. */
#define UBC_BASE 0xFF200000u
#define UBC(o) R32(UBC_BASE + (o))
static ULONG ubcBreak, ubcWatch, ubcWatchRw, ubcStep, ubcStepAddr;
static void ubc_program(void)
{
    if (!ubcStep && !ubcBreak && !ubcWatch) return;      /* nothing asked: leave the registers to the program */
    UBC(0x00) = 0; UBC(0x20) = 0;
    UBC(0x620) = 0;                              /* CBCR: break through the general exception, not DBR */
    if (ubcStep || ubcBreak) {
        UBC(0x08) = ubcStep ? ubcStepAddr : ubcBreak;   /* a step is a break on the instruction about to run */
        UBC(0x0C) = 0;
        UBC(0x04) = (1u << 13) | 2u | 1u;        /* reserved, break after the instruction, break interrupt */
        UBC(0x00) = (1u << 4) | 1u;              /* instruction fetch, enable */
    }
    if (ubcWatch) {                              /* channel 1: operand access (the ExQlem UBC model does not raise these yet) */
        UBC(0x28) = ubcWatch;
        UBC(0x2C) = 0;
        UBC(0x30) = 0;
        UBC(0x34) = 0xFFFFFFFFu;                 /* any data */
        UBC(0x38) = 0;
        UBC(0x24) = (1u << 13) | 1u;
        UBC(0x20) = (2u << 4) | (ubcWatchRw << 1) | 1u;
    }
}
static void ubc_trap(KTRAP_FRAME *f)
{
    LONG op = (LONG)f->r[4];
    if (op == -1) {
        UBC(0x08) = 0x5A5A5A5Au;
        f->r[0] = UBC(0x08) == 0x5A5A5A5Au;
        UBC(0x08) = 0;
        return;
    }
    if (op == 0) ubcBreak = ubcWatch = ubcStep = 0;
    else if (op == 1) ubcBreak = f->r[5];
    else if (op == 2) { ubcWatch = f->r[5]; ubcWatchRw = f->r[6] & 3; }
    else if (op == 3) { ubcStep = 1; ubcStepAddr = f->r[5]; }
    else if (op == 4) ubcStep = 0;
    ubc_program();
    f->r[0] = 0;
}
static int debug_enter(KTRAP_FRAME *f, ULONG pc, ULONG event, ULONG address)
{
    EPROCESS *p = PsGetCurrentProcess();
    if (p == PsInitialSystemProcess || p != dbgProcess || !dbgHandler || p->Exiting) return 0;
    /* the kernel works on the program's own stack, below the trap frame: put the context under all of that */
    ULONG top = f->r[15], here = (ULONG)(ULONG_PTR)&p;
    if (here < top) top = here;
    ULONG sp = (top - 512 - sizeof(DBG_CONTEXT) - 32) & ~3u;
    if (!on_stack(sp, sizeof(DBG_CONTEXT) + 32)) return 0;
    DBG_CONTEXT *c = (DBG_CONTEXT *)(ULONG_PTR)sp;
    for (int i = 0; i < 16; i++) c->r[i] = f->r[i];
    c->pc = pc;
    c->pr = f->pr;
    c->gbr = f->gbr;
    c->macl = f->macl;
    c->mach = f->mach;
    c->sr = f->ssr;
    c->event = event;
    c->address = address;
    f->r[15] = sp - 8;
    f->r[4] = sp;
    f->pr = 0;
    f->spc = dbgHandler;
    return 1;
}
static void debug_trap(KTRAP_FRAME *f, ULONG code)
{
    EPROCESS *p = PsGetCurrentProcess();
    if (code == 0x2B) {                         /* install */
        dbgProcess = p;
        dbgHandler = f->r[4];
        f->r[0] = 0;
        return;
    }
    if (code == 0x2D) {                         /* breakpoint: spc is after the TRAPA */
        if (debug_enter(f, f->spc - 2, 0x160, 0)) return;
        char line[96];
        rtl_snprintf(line, sizeof(line), "\n%s: breakpoint at PC %08X\n", p->ImageName, f->spc - 2);
        InbvDisplayString(line);
        PsTerminateProcess(p, 0x80000003u);     /* STATUS_BREAKPOINT; does not return */
    }
    /* 0x2C: continue from the context in r4 */
    DBG_CONTEXT *c = (DBG_CONTEXT *)(ULONG_PTR)f->r[4];
    if (p != dbgProcess || !on_stack((ULONG)(ULONG_PTR)c, sizeof(*c)))
        PsTerminateProcess(p, 0xC0000005u);
    for (int i = 0; i < 16; i++) f->r[i] = c->r[i];
    f->spc = c->pc;
    f->pr = c->pr;
    f->gbr = c->gbr;
    f->macl = c->macl;
    f->mach = c->mach;
    f->ssr = (f->ssr & ~0x303u) | (c->sr & 0x303u);   /* T, S, Q, M: the rest is the mode the program runs in */
    ubc_program();                              /* the hardware breakpoints and the step, as the debugger asked */
}
#endif /* !NT_SLIM */
static void system_call(KTRAP_FRAME *f)
{
    stack_overflow(f);
    ULONG number = f->r[0], count = KiServiceArguments(number);
    ULONG_PTR args[11] = { f->r[4], f->r[5], f->r[6], f->r[7] };
    const ULONG *stack = (const ULONG *)f->r[15]; /* SH ABI: args 5.. on the stack */
    for (ULONG i = 4; i < count && i < 11; i++) args[i] = stack[i - 4];
    f->r[0] = (ULONG)KiSystemService(number, args);
}
#define TEA R32(0xFF00000C)

/* A program's fault ends that program, not the machine. "A program's" means
 * the fault address or the faulting instruction is in the pager window, or the
 * instruction is in ntdll working for a program. Anything else is a bug in the
 * kernel or a driver and stops. */
static void access_fault(KTRAP_FRAME *f, ULONG event, ULONG address)
{
    EPROCESS *p = PsGetCurrentProcess();
    ULONG pc = f->spc;
    int window = (address >= MI_BASE && address < MI_LIMIT) || (pc >= MI_BASE && pc < MI_LIMIT);
#ifndef NT_SLIM
    if (p != PsInitialSystemProcess && (window || LdrIsNtdllAddress(pc)) && debug_enter(f, pc, event, address)) return;
#endif
    if (p != PsInitialSystemProcess && (window || LdrIsNtdllAddress(pc))) {
        char line[96];
        rtl_snprintf(line, sizeof(line), "\n%s: access violation (%03X) at %08X, PC %08X\n",
                     p->ImageName, event, address, pc);
        InbvDisplayString(line);
        PsTerminateProcess(p, STATUS_ACCESS_VIOLATION); /* does not return */
    }
    record(f);
    KeBugCheck(0x50, event, pc, address);
}
void KiTrapDispatch(KTRAP_FRAME *f, ULONG vector)
{
    if (vector == 2) {
        ULONG event = INTEVT;
        if (event == 0x400) {                   /* TMU0 underflow */
            TMU_TCR0 &= (USHORT)~0x100;
            stack_overflow(f);
            KiClockInterrupt();
            return;
        }
        record(f);
        KeBugCheck(0x12, event, f->spc, 0);
    }
    ULONG event = EXPEVT;
    if (vector == 0 && event == 0x160) {        /* TRAPA */
        if ((TRA >> 2) == 0x2E) {
            system_call(f);
            return;
        }
#ifndef NT_SLIM
        if ((TRA >> 2) == 0x2A) {
            ubc_trap(f);
            return;
        }
        if ((TRA >> 2) >= 0x2B && (TRA >> 2) <= 0x2D) {
            debug_trap(f, TRA >> 2);
            return;
        }
#endif
        record(f);
        KeBugCheck(0x1E, TRA >> 2, f->spc, 0);
    }
#ifndef NT_SLIM
    if (vector == 0 && event == 0x1E0) {        /* user break: the UBC */
        ULONG hit = UBC(0x600);                  /* CCMFR: which channel */
        UBC(0x600) = 0;
        UBC(0x00) = 0; UBC(0x20) = 0;            /* off while the debugger talks; it arms again with TRAPA #0x2A */
        ubcStep = 0;
        if (debug_enter(f, f->spc, 0x1E0, hit)) return;
        record(f);
        KeBugCheck(0x1E, event, f->spc, hit);
    }
#endif
    ULONG address = TEA;
    /* the system call gate: step over the load and serve the request */
    if (vector == 1 && event == 0x040 && address == NEPTUNE_SYSCALL_GATE) {
        f->spc += 2;
        system_call(f);
        return;
    }
    if (event == 0x040 || event == 0x060) {
        int refill = MiRefill(address);
        if (refill > 0) return;
        if (refill < 0 && PsGetCurrentProcess() != PsInitialSystemProcess &&
            f->spc >= MI_BASE && f->spc < MI_LIMIT) {
            EPROCESS *p = PsGetCurrentProcess();
            ULONG total, free;
            char line[120];
            MmQueryStatistics(&total, &free);
            rtl_snprintf(line, sizeof(line), "\n%s: demand page out of memory at %08X (%u KiB free)\n",
                         p->ImageName, address, free * 4);
            InbvDisplayString(line);
            PsTerminateProcess(p, STATUS_NO_MEMORY);
        }
    }
    if (event == 0x040 || event == 0x060 || event == 0x080 || event == 0x0A0 || event == 0x0C0 ||
        event == 0x0E0 || event == 0x100 || event == 0x180 || event == 0x1A0) {
        access_fault(f, event, address);
        return;
    }
    record(f);
    KeBugCheck(0x1E, event, f->spc, address);
}
