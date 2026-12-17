/* neptune.d01, first half: identify the ROM, take the memory arena known for
 * it, put stage1 there and call it. NOT YET RUN ON HARDWARE. */
#include <hostfs.h>
#include "exword.h"
#include "../../../hal/sh/shdefs.h"
#ifdef NEPTUNE_DIAG
#include "../../../hal/sh/mark.h"
#define MARK(n) mark_stage(n)
#else
#define MARK(n) ((void)0)
#endif
#include "../../../hal/bootvid/font8x16.h"

extern const UCHAR stage1_a8500[], stage1_a8500_end[], stage1_d6600[], stage1_d6600_end[];

/* Only these two ROM revisions have a known free arena (NTOS_SH4's exword
 * port, after Edelweiss). This is not a reservation by the firmware. */
typedef struct { ULONG address; UCHAR bytes[16]; } SIGNATURE;
typedef struct { ULONG board, start, end; SIGNATURE checks[3]; } PROFILE;
static const PROFILE profiles[2] = {
    { BOARD_EXWORD_A8500, 0x8c700000u, 0x8ca00000u,   /* 3 MiB (reported free by the owner; the D6600 has the same size) */
      { { 0x8004634cu, { 0x4f,0x22,0x7f,0xc0,0x1f,0x7a,0x1f,0x69,0x1f,0x58,0xe1,0,0x35,0x10,0x8f,2 } },
        { 0x802d89bcu, { 0x4f,0x22,0x7f,0xfc,0xd1,0x96,0x2f,0x52,0xd5,0x96,0x41,0x0b,0xe6,8,0xd7,0x94 } },
        { 0x80025514u, { 0x2f,0xc6,0x2f,0xd6,0x2f,0xe6,0x4f,0x22,0xb0,0x15,0xec,1,0x6d,0x0d,0xd2,0x4a } } } },
    { BOARD_EXWORD_D6600, 0x8c800000u, 0x8cb00000u,   /* 3 MiB: Ghidra found no references into 8c900000..8cffffff */
      { { 0x80047020u, { 0x4f,0x22,0x7f,0xc0,0x1f,0x7a,0x1f,0x69,0x1f,0x58,0xe1,0,0x35,0x10,0x8f,2 } },
        { 0x802f980cu, { 0x4f,0x22,0x7f,0xfc,0xd1,0x57,0x2f,0x52,0xd5,0x57,0x41,0x0b,0xe6,8,0xd7,0x55 } },
        { 0x80024ad6u, { 0x2f,0xc6,0x2f,0xd6,0x2f,0xe6,0x4f,0x22,0xb0,0x15,0xec,1,0x6d,0x0d,0xd2,0x46 } } } },
};

static char path[HOSTFS_PATH_CAP] __attribute__((aligned(4)));
static UCHAR bounce[HOSTFS_BOUNCE_CAP] __attribute__((aligned(4)));
static char name[EXWORD_NAME_CAP] __attribute__((aligned(4)));

/* the ROM through P2, so a stale cache line cannot answer */
static int matches_at(const PROFILE *p, ULONG alias)
{
    for (int i = 0; i < 3; i++) {
        const volatile UCHAR *rom = (const volatile UCHAR *)(p->checks[i].address | alias);
        for (int k = 0; k < 16; k++)
            if (rom[k] != p->checks[i].bytes[k]) return 0;
    }
    return 1;
}
/* Ported from feat/cmd-cli-exword: try the same full fingerprint through
 * the cached ROM view only when the uncached view fails. */
static int matches(const PROFILE *p)
{
    return matches_at(p, 0x20000000u) || matches_at(p, 0);
}
static void purge(ULONG start, ULONG end)
{
    for (ULONG a = start; a < end; a += 32) __asm__ volatile("ocbp @%0" : : "r"(a) : "memory");
    __asm__ volatile("synco" : : : "memory");
}
/* The D6600 arena is above 8 MiB: refuse if that merely mirrors low memory. */
static int upper_memory_is_real(ULONG start, ULONG end)
{
    ULONG sr;
    int good = 1;
    __asm__ volatile("stc sr,%0" : "=r"(sr));
    __asm__ volatile("ldc %0,sr" : : "r"(sr | 0xF0));
    for (ULONG p = start; good && p < end; p += 4096) {
        ULONG low = p - 0x800000u;
        purge(p, p + 32);
        purge(low, low + 32);
        volatile ULONG *hi = (volatile ULONG *)(p | 0x20000000u), *lo = (volatile ULONG *)(low | 0x20000000u);
        ULONG oldHi = *hi, oldLo = *lo;
        *hi = ~oldLo;
        __asm__ volatile("synco" : : : "memory");
        if (*hi != ~oldLo || *lo != oldLo) good = 0;
        *hi = oldHi;
        *lo = oldLo;
        __asm__ volatile("synco" : : : "memory");
    }
    /* The old EX-word port also refused a nonempty upper arena. Never
     * clear it merely because a ROM matched: that could destroy host data. */
    if (good) {
        purge(start, end);
        for (ULONG p = start; p < end; p += 4)
            if (*(volatile ULONG *)(p | 0x20000000u)) { good = 0; break; }
    }
    __asm__ volatile("ldc %0,sr" : : "r"(sr));
    return good;
}

/* ---- a refusal, written straight to the panel (rows start at 40) ---- */
static void command(USHORT cmd)
{
    volatile UCHAR *rs = (volatile UCHAR *)0xA405013Cu;
    *rs &= (UCHAR)~0x10;
    __asm__ volatile("synco");
    R16(0xB4000000u) = cmd;
    __asm__ volatile("synco");
    *rs |= 0x10;
}
static void at(USHORT code, int from, int to)
{
    command(code);
    USHORT v[4] = { (USHORT)(from >> 8), (USHORT)(from & 255), (USHORT)(to >> 8), (USHORT)(to & 255) };
    for (int i = 0; i < 4; i++) {
        R16(0xB4000000u) = v[i];
        __asm__ volatile("synco");
    }
}
/* The firmware's other tasks use the same panel. Every line is kept, and a
 * change repaints the whole screen in one go with interrupts off, so that the
 * firmware cannot slip its own window or pixels in between ours. */
#define LOG_ROWS 20
static char log[LOG_ROWS][68];
static void paint(void)
{
    ULONG sr;
    __asm__ volatile("stc sr,%0" : "=r"(sr));
    __asm__ volatile("ldc %0,sr" : : "r"(sr | 0xF0));
    at(0x2A, 0, 527);
    at(0x2B, 40, 40 + 319);
    command(0x2C);
    for (int y = 0; y < 320; y++) {
        int row = y >> 4, line = y & 15;
        const char *text = row < LOG_ROWS ? log[row] : "";
        for (int column = 0; column < 66; column++) {
            char c = text[column];
            unsigned bits = c ? font8x16[c >= 32 && c < 127 ? c - 32 : 0][line] : 0;
            for (int x = 0; x < 8; x++) R16(0xB4000000u) = (bits & (0x80 >> x)) ? 0xFFFF : 0;
        }
    }
    command(0x29);
    __asm__ volatile("synco");
    __asm__ volatile("ldc %0,sr" : : "r"(sr));
}
static void say(int row, const char *text)
{
    if (row >= 0 && row < LOG_ROWS) {
        int i = 0;
        while (text[i] && i < 66) { log[row][i] = text[i]; i++; }
        log[row][i] = 0;
    }
    paint();
}
static void scan_keys(USHORT w[6])
{
    for (int i = 0; i < 6; i++) w[i] = R16(0xA44B0000u + 2 * i);
}
static int any_key(void)
{
    ULONG any = 0;
    for (int i = 0; i < 6; i++) any |= R16(0xA44B0000u + 2 * i);
    return any != 0;
}
/* every wait is bounded or edge-triggered: see stage1's keys_released */
static void refuse(const char *why)
{
    say(8, "Neptune cannot start:");
    say(9, why);
    say(11, "Press a key.");
    USHORT before[6], now[6];
    for (int i = 0; i < 400000 && any_key(); i++) ;
    scan_keys(before);
    for (int pressed = 0; !pressed;) {
        scan_keys(now);
        for (int i = 0; i < 6; i++) pressed |= now[i] & ~before[i];
    }
    for (int i = 0; i < 400000 && any_key(); i++) ;
}

void d01_main(void)
{
    MARK(1);                                    /* the add-in is running */
    const PROFILE *p = matches(&profiles[0]) ? &profiles[0] : matches(&profiles[1]) ? &profiles[1] : 0;
    say(0, "Neptune OS 0.3.4 loader (these lines show how far it got)");
    MARK(2);                                    /* ROM looked at, text drawn */
    if (!p) { refuse("this ROM is not a known XD-A8500 or XD-D6600"); return; }
    int upper = p->board == BOARD_EXWORD_D6600;
    say(1, upper ? "1 ROM: XD-D6600" : "1 ROM: XD-A8500");
    /* Legacy A8500 ROM profile established only the final 1 MiB below
     * 0x8c800000. Do not silently use the unverified 3 MiB span. This
     * branch is experimental until a larger firmware-owned arena is proven. */
    if (!upper && p->end > 0x8c800000u) { refuse("A8500 arena exceeds 8 MiB; use test harness"); return; }
    if (upper && !upper_memory_is_real(p->start, p->end)) { refuse("upper RAM aliases low RAM or is not clear"); return; }
    const UCHAR *from = upper ? stage1_d6600 : stage1_a8500;
    const UCHAR *to = upper ? stage1_d6600_end : stage1_a8500_end;
    say(2, "2 memory checked");
    MARK(3);
    purge(p->start, p->end);
    memcpy((void *)p->start, from, (size_t)(to - from));
    for (ULONG a = p->start; a < p->start + (ULONG)(to - from); a += 32)
        __asm__ volatile("ocbwb @%0\n\ticbi @%0" : : "r"(a) : "memory");
    __asm__ volatile("synco" : : : "memory");

    static EXWORD_ARGS args;
    args.Board = p->board;
    args.ArenaStart = p->start;
    args.ArenaEnd = p->end;
    args.Path = path;
    args.Bounce = bounce;
    args.Name = name;
    args.Say = say;
    say(3, "3 stage1 copied; reading NEPTUNE.IMG");
    MARK(4);
    const char *why = ((STAGE1)p->start)(&args);
    purge(p->start, p->end);
    if (upper) {                                /* leave it clear, as found */
        for (ULONG a = p->start; a < p->end; a += 4) *(volatile ULONG *)(a | 0x20000000u) = 0;
    }
    if (why) refuse(why);
}
