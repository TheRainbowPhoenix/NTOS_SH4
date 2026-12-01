/* What "the host's machine state" is, and how it is swapped.
 * Neptune only touches: SR, VBR, the MMU (it flushes the UTLB and builds its
 * own), INTC masks/priorities and TMU0. Everything else is left alone, so
 * that is all that has to be put back. */
#include "world.h"
#include <ntstatus.h>
#include <hal.h>

#define R8(a)  (*(volatile UCHAR *)(a))
#define R16(a) (*(volatile USHORT *)(a))
#define R32(a) (*(volatile ULONG *)(a))

#define PTEH   R32(0xFF000000)
#define MMUCR  R32(0xFF000010)
#define UTLB_ADDRESS(i) R32(0xF6000000u | (ULONG)(i) << 8)
#define UTLB_DATA(i)    R32(0xF7000000u | (ULONG)(i) << 8)
#define INTC_IPR(i)  R16(0xA4080000u + 4 * (i))        /* 12 registers */
#define INTC_IMR(i)  R8(0xA4080080u + 4 * (i))         /* write 1: mask */
#define INTC_IMCR(i) R8(0xA40800C0u + 4 * (i))         /* write 1: unmask */
#define INTC_IRQMSK    R8(0xA4140044)                  /* pins; write 1: mask */
#define INTC_IRQMSKCLR R8(0xA4140064)
#define PEN_CTRL  R16(0xA4050114)
#define CPG_STBCR R32(0xA4150020)                      /* what SLEEP means */
#define CPG_MSTP0 R32(0xA4150030)                      /* 1: module stopped */
#define MSTP0_NEEDED ((1u << 15) | (1u << 6))          /* TMU0, KEYSC */
#define CPG_MSTP2 R32(0xA4150038)
#define MSTP2_IIC0 (1u << 11)
#define PIN_PJCR  R16(0xA4050110)
#define PIN_PRCR  R16(0xA405011C)
#define IIC_ICCR  R8(0xA4470004)
#define IIC_ICIC  R8(0xA447000C)
#define IIC_ICCL  R8(0xA4470010)
#define IIC_ICCH  R8(0xA4470014)
#define TMU_TSTR  R8(0xA4490004)
#define TMU_TCOR0 R32(0xA4490008)
#define TMU_TCNT0 R32(0xA449000C)
#define TMU_TCR0  R16(0xA4490010)

typedef struct {
    ULONG sr, vbr, mmucr, pteh;
    ULONG utlbAddress[64], utlbData[64];
    USHORT ipr[12], tcr0;
    UCHAR imr[13], tstr, irqmsk, iccr, icic, iccl, icch;
    USHORT pen, pjcr, prcr;
    ULONG stbcr, mstp0, mstp2;
    ULONG tcor0, tcnt0;
} MACHINE;

static MACHINE host, mine;
static ULONG hostGbr;          /* the host's own code may rely on it */
static ULONG hardware;
static HOST_VOLUME *volume;

void HostWorldEnter(void (*main)(void *), void *argument, void *stack);
void HostWorldLeave(void);
long HostOnStack(long (*fn)(void *), void *argument);

static ULONG get_sr(void) { ULONG v; __asm__ volatile("stc sr,%0" : "=r"(v)); return v; }
static void set_sr(ULONG v) { __asm__ volatile("ldc %0,sr" : : "r"(v) : "memory"); }
static ULONG get_vbr(void) { ULONG v; __asm__ volatile("stc vbr,%0" : "=r"(v)); return v; }
static ULONG get_gbr(void) { ULONG v; __asm__ volatile("stc gbr,%0" : "=r"(v)); return v; }
static void set_gbr(ULONG v) { __asm__ volatile("ldc %0,gbr" : : "r"(v)); }
static void set_vbr(ULONG v) { __asm__ volatile("ldc %0,vbr" : : "r"(v) : "memory"); }
static void sync_mmu(void) { __asm__ volatile("icbi @r15\n\tsynco" : : : "memory"); }

static void capture(MACHINE *m)
{
    m->sr = get_sr();
    set_sr(m->sr | 0xF0);                       /* IMASK 15 while we look */
    m->vbr = get_vbr();
    m->mmucr = MMUCR;
    m->pteh = PTEH;
    for (int i = 0; i < 64; i++) {
        m->utlbAddress[i] = UTLB_ADDRESS(i);
        m->utlbData[i] = UTLB_DATA(i);
    }
    if (!(hardware & HW_SH7305)) return;
    for (int i = 0; i < 12; i++) m->ipr[i] = INTC_IPR(i);
    for (int i = 0; i < 13; i++) m->imr[i] = INTC_IMR(i);
    m->tstr = TMU_TSTR;
    m->tcr0 = TMU_TCR0;
    m->tcor0 = TMU_TCOR0;
    m->tcnt0 = TMU_TCNT0;
    m->irqmsk = INTC_IRQMSK;
    m->stbcr = CPG_STBCR;
    m->mstp0 = CPG_MSTP0;
    if (!(hardware & (HW_EXWORD_PEN | HW_CP_PEN))) return;
    m->pen = PEN_CTRL;
    m->pjcr = PIN_PJCR;
    m->prcr = PIN_PRCR;
    m->mstp2 = CPG_MSTP2;                       /* a stopped module reads as junk */
    CPG_MSTP2 = m->mstp2 & ~MSTP2_IIC0;
    m->iccr = IIC_ICCR;
    m->icic = IIC_ICIC;
    m->iccl = IIC_ICCL;
    m->icch = IIC_ICCH;
    CPG_MSTP2 = m->mstp2;
}
/* Interrupts must be masked. SR is loaded last by the caller. */
static void apply(const MACHINE *m, int restoreTlb)
{
    if (hardware & HW_SH7305) {
        TMU_TSTR &= (UCHAR)~1;
        for (int i = 0; i < 12; i++) INTC_IPR(i) = 0;
    }
    set_vbr(m->vbr);
    MMUCR = 4;                                  /* AT off, TI: flush */
    sync_mmu();
    PTEH = m->pteh;
    if (restoreTlb)
        for (int i = 0; i < 64; i++) {
            UTLB_DATA(i) = m->utlbData[i];
            UTLB_ADDRESS(i) = m->utlbAddress[i];
        }
    /* keep the saved MMU mode, but never re-flush what was just loaded */
    MMUCR = m->mmucr & ~4u;
    sync_mmu();
    if (!(hardware & HW_SH7305)) return;
    CPG_MSTP0 = m->mstp0;
    CPG_STBCR = m->stbcr;
    for (int i = 0; i < 13; i++) {
        INTC_IMR(i) = m->imr[i];
        INTC_IMCR(i) = (UCHAR)~m->imr[i];
    }
    TMU_TCOR0 = m->tcor0;
    TMU_TCNT0 = m->tcnt0;
    TMU_TCR0 = (USHORT)(m->tcr0 & ~0x100);
    for (int i = 0; i < 12; i++) INTC_IPR(i) = m->ipr[i];
    TMU_TSTR = (UCHAR)((TMU_TSTR & ~1) | (m->tstr & 1));
    INTC_IRQMSK = 0xFF;
    INTC_IRQMSKCLR = (UCHAR)~m->irqmsk;
    if (!(hardware & (HW_EXWORD_PEN | HW_CP_PEN))) return;
    CPG_MSTP2 &= ~MSTP2_IIC0;
    IIC_ICIC = 0;
    IIC_ICCR = 0;
    IIC_ICCL = m->iccl;
    IIC_ICCH = m->icch;
    IIC_ICCR = m->iccr;
    if (hardware & HW_EXWORD_PEN) PEN_CTRL = m->pen;
    if (hardware & HW_CP_PEN) {
        PIN_PJCR = m->pjcr;
        PIN_PRCR = m->prcr;
    }
    IIC_ICIC = m->icic;
    CPG_MSTP2 = (CPG_MSTP2 & ~MSTP2_IIC0) | (m->mstp2 & MSTP2_IIC0);
}
/* From now on the machine is Neptune's: no host interrupt may arrive. */
static void own_machine(void)
{
    if (hardware & HW_SH7305) {
        TMU_TSTR &= (UCHAR)~1;
        for (int i = 0; i < 12; i++) INTC_IPR(i) = 0;
        for (int i = 0; i < 13; i++) INTC_IMR(i) = 0xFF;
        INTC_IRQMSK = 0xFF;
        /* the host may leave the timer stopped, or SLEEP meaning standby */
        CPG_MSTP0 &= ~MSTP0_NEEDED;
        CPG_STBCR = 0;
    }
    MMUCR = 4;                                  /* the host's TLB goes */
    sync_mmu();
}
ULONG HostRestoreMachine(void)
{
    set_sr(get_sr() | 0xF0);
    apply(&host, 1);
    return host.sr;
}
void HostSetVolume(HOST_VOLUME *v) { volume = v; }
HOST_VOLUME *HostVolume(void) { return volume; }

static void (*mainFunction)(void *);
static void start(void *argument)
{
    own_machine();
    if (hardware & HW_CP_PEN) HalTouchRelease();    /* the tap that started us */
    mainFunction(argument);
}
void HostEnter(void (*main)(void *), void *argument, void *stack, ULONG hw)
{
    hardware = hw;
    ULONG sr = get_sr();
    capture(&host);
    host.sr = sr;
    hostGbr = get_gbr();
    mainFunction = main;
    HostWorldEnter(start, argument, stack);
}
void HostLeave(void)
{
    set_sr(get_sr() | 0xF0);
    /* "ok" on the touch keyboard acts as soon as it is touched: the finger is
     * usually still there. Do not give the host a panel in mid-touch. */
    if (hardware & HW_CP_PEN) HalTouchRelease();
    HostWorldLeave();
    for (;;) ;
}
/* On the host stack, with the host machine restored. */
static long run_request(void *r)
{
    ULONG masked = get_sr(), gbr = get_gbr();
    set_gbr(hostGbr);
    set_sr(host.sr);                            /* the host may need its IRQs */
    long st = HostFsExecute(volume, r);
    set_sr(masked);
    set_gbr(gbr);
    return st;
}

NTSTATUS HostCallRequest(HOSTFS_REQUEST *r)
{
    if (!volume) return STATUS_DEVICE_NOT_READY;
    ULONG sr = get_sr();
    set_sr(sr | 0xF0);
    capture(&mine);
    apply(&host, 1);
    NTSTATUS st = (NTSTATUS)HostOnStack(run_request, r);
    set_sr(get_sr() | 0xF0);
    ULONG hostSr = host.sr;
    capture(&host);                             /* the OS may have moved on */
    host.sr = hostSr;                           /* but keep its own SR */
    apply(&mine, 0);                            /* Neptune refills its TLB */
    set_sr(sr);
    return st;
}
