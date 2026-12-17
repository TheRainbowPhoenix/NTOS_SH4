/* Shared, read-only model/arena policy. No hardware accesses here.
 * A8500 ROM32A: 8 MiB SDRAM. A stock 8 MiB ExQlem snapshot at the
 * Library screen had clear RAM in [3,6) MiB, but firmware data at 6 MiB.
 * The legacy stage1 location at 7 MiB is retained separately.
 * Clear RAM is evidence, NOT a firmware allocation/reservation.
 * Never select arbitrary memory outside these explicit candidates. */
#pragma once
#include <loader.h>

#define EXWORD_A8500_RAM_END   0x8c800000u
#define EXWORD_D6600_RAM_END   0x8d000000u
#define EXWORD_A8500_STAGE    0x8c700000u
#define EXWORD_D6600_STAGE    0x8c800000u
#define EXWORD_STAGE_BYTES    0xc000u
#define EXWORD_A8500_MIN_OS   0x200000u
/* Optional discontiguous memory within the original legacy final-MiB
 * arena. Leave the stage, firmware registry area and last 64 KiB alone. */
#define EXWORD_A8500_EXTRA_START 0x8c730000u
#define EXWORD_A8500_EXTRA_END   0x8c7f0000u
#define EXWORD_A8500_EXTRA_MIN   0x10000u

typedef struct {
    ULONG Start, End, Stage;
} EXWORD_ARENA;
typedef int (*EXWORD_CLEAR)(ULONG start, ULONG end, void *ctx);

/* Prefer a full 3 MiB, then try each 2 MiB subspan. Do not select the
 * legacy 1 MiB arena for the current full kernel (it cannot fit). */
static inline int ExwordSelectA8500Arena(EXWORD_CLEAR clear, void *ctx, EXWORD_ARENA *a)
{
    static const ULONG bounds[][2] = {
        { 0x8c300000u, 0x8c600000u },
        { 0x8c400000u, 0x8c600000u },
        { 0x8c300000u, 0x8c500000u },
    };
    if (!clear(EXWORD_A8500_STAGE, EXWORD_A8500_STAGE + EXWORD_STAGE_BYTES, ctx))
        return 0;
    for (unsigned i = 0; i < sizeof(bounds)/sizeof(bounds[0]); i++) {
        if (clear(bounds[i][0], bounds[i][1], ctx)) {
            a->Start = bounds[i][0];
            a->End = bounds[i][1];
            a->Stage = EXWORD_A8500_STAGE;
            return 1;
        }
    }
    return 0;
}
/* Find the largest clear page run, without crossing any occupied page. */
static inline void ExwordSelectA8500Extra(EXWORD_CLEAR clear, void *ctx, ULONG *start, ULONG *end)
{
    ULONG run = EXWORD_A8500_EXTRA_START, best = 0;
    *start = *end = 0;
    for (ULONG p = run; p < EXWORD_A8500_EXTRA_END; p += 4096u) {
        if (!clear(p, p + 4096u, ctx)) { run = p + 4096u; continue; }
        ULONG len = p + 4096u - run;
        if (len >= EXWORD_A8500_EXTRA_MIN && len > best) {
            best = len;
            *start = run;
            *end = p + 4096u;
        }
    }
}
static inline int ExwordArenaValid(ULONG board, const EXWORD_ARENA *a)
{
    ULONG limit = board == BOARD_EXWORD_A8500 ? EXWORD_A8500_RAM_END :
                  board == BOARD_EXWORD_D6600 ? EXWORD_D6600_RAM_END : 0;
    if (!limit || a->Start < 0x8c000000u || a->Start >= a->End ||
        a->End > limit || a->Stage < 0x8c000000u ||
        a->Stage > limit - EXWORD_STAGE_BYTES ||
        ((a->Start | a->End | a->Stage) & 4095u)) return 0;
    if (board == BOARD_EXWORD_A8500)
        return a->Stage == EXWORD_A8500_STAGE &&
               a->Start >= 0x8c300000u && a->End <= 0x8c600000u &&
               a->End - a->Start >= EXWORD_A8500_MIN_OS;
    return a->Stage == EXWORD_D6600_STAGE && a->Start == a->Stage &&
           a->End == 0x8cb00000u;
}
