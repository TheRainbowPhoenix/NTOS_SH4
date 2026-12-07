/* HAL: everything that differs between machines. Implemented once for SH
 * (hal/sh + hal/boards.c) and once for the host simulator (sim/). */
#pragma once
#include "ntdef.h"
#include "loader.h"

enum { LCD_NONE, LCD_CP400, LCD_EXWORD, LCD_SIM };
enum { KEYS_NONE, KEYS_CP400, KEYS_EXWORD, KEYS_SERIAL };

typedef struct {
    ULONG Id;
    const char *Name, *ServiceTag;   /* ServiceTag matches Boards= in SYSTEM */
    USHORT Width, Height;
    ULONG RamBase, RamSize;
    ULONG OsBase, OsTop;             /* region ntldr hands to the kernel */
    UCHAR Lcd, Keys, HasTouch;
    ULONG TmuBase;
    ULONG PeripheralHz;              /* nominal; calibrate against the RTC later */
    ULONG ScifBase;                  /* 0: no debug serial */
    ULONG RtcBase;                   /* 0: no real-time clock driver */
    ULONG LinkBase;                  /* 0: no second UART for the PPP link (net.sys then has loopback only) */
} HAL_BOARD;

const HAL_BOARD *HalQueryBoard(ULONG id);

/* boot video's buffer: the frame, then text cells for the smallest font */
#define BV_CELLS(b) ((ULONG)((b)->Width / 8) * ((b)->Height / 8))
#define BV_BUFFER_BYTES(b) ((ULONG)(b)->Width * (b)->Height * 2 + BV_CELLS(b) * 2)
extern const HAL_BOARD *HalBoard;

typedef struct {
    ULONG_PTR Sp;                    /* SH: saved stack pointer */
    void *Host;                      /* simulator: ucontext_t */
} KCONTEXT;

void HalInitialize(const LOADER_PARAMETER_BLOCK *block);
void HalContextInit(KCONTEXT *ctx, void *stack, ULONG size, void (*entry)(void *, void *), void *a, void *b);
void HalContextSwitch(KCONTEXT *from, KCONTEXT *to);
void HalEnableInterrupts(void);
void HalDisableInterrupts(void);
void HalStartClock(ULONG hz);
void HalIdle(void);                  /* enable interrupts, wait for a tick */
void HalHalt(ULONG action);          /* does not return */
void HalDebugPutc(char c);
int HalDebugGetc(void);              /* -1 if nothing */
int HalLinkPresent(void);            /* a byte link for PPP (second UART, USB CDC-ACM, or the simulator's pty) */
void HalLinkPutc(unsigned char c);
int HalLinkGetc(void);               /* -1 if nothing */
void HalTouchRelease(void);          /* wait for pen up, report consumed */
#ifdef NEPTUNE_DIAG
void HalMark(int stage);             /* EX-word: boot stage on the panel */
#else
#define HalMark(stage) ((void)0)
#endif
void HalVideoPresent(const USHORT *fb, int y0, int y1);
void HalVideoSetCache(unsigned *table);   /* 33 * 33 words the kernel gives: the panel is then sent only what changed */
void HalVideoInvalidate(void);       /* forget what the panel shows: the next present sends everything */
/* only the rectangle changed: the ClassPad panel takes a window; the EX-word panel is only proven with whole frames */
void HalVideoPresentRect(const USHORT *fb, int x0, int y0, int x1, int y1);
typedef struct { USHORT Year, Month, Day, Hour, Minute, Second, Milliseconds; } HAL_TIME;
int HalReadRtc(HAL_TIME *Time);      /* 0: no clock, or it holds nonsense */
void HalKeyScan(USHORT words[6]);    /* 96-bit matrix image */
int HalTouchRead(int *x, int *y);    /* 1 while pressed */
void HalSweepCache(void *base, ULONG length);

/* implemented by the kernel, called by the HAL */
void KiClockInterrupt(void);
