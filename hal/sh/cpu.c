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
        record(f);
        KeBugCheck(0x1E, TRA >> 2, f->spc, 0);
    }
    ULONG address = TEA;
    /* the system call gate: step over the load and serve the request */
    if (vector == 1 && event == 0x040 && address == NEPTUNE_SYSCALL_GATE) {
        f->spc += 2;
        system_call(f);
        return;
    }
    if ((event == 0x040 || event == 0x060) && MiRefill(address)) return;
    if (event == 0x040 || event == 0x060 || event == 0x080 || event == 0x0A0 || event == 0x0C0 ||
        event == 0x0E0 || event == 0x100 || event == 0x180 || event == 0x1A0) {
        access_fault(f, event, address);
        return;
    }
    record(f);
    KeBugCheck(0x1E, event, f->spc, address);
}
