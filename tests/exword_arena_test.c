#include <assert.h>
#include <stdio.h>
#include "../boot/ntldr/exword/arena.h"

typedef struct { ULONG dirtyStart, dirtyEnd; int calls; } TEST;
static int clear(ULONG start, ULONG end, void *ctx)
{
    TEST *t = ctx;
    assert(start >= 0x8c000000u && start < end && end <= EXWORD_A8500_RAM_END);
    t->calls++;
    return start >= t->dirtyEnd || end <= t->dirtyStart;
}
int main(void)
{
    EXWORD_ARENA a;
    TEST t = { 0x8c600000u, 0x8c640000u, 0 };
    assert(ExwordSelectA8500Arena(clear, &t, &a));
    assert(a.Start == 0x8c300000u && a.End == 0x8c600000u);
    assert(a.Stage == EXWORD_A8500_STAGE && ExwordArenaValid(BOARD_EXWORD_A8500, &a));
    t = (TEST){ 0x8c300000u, 0x8c301000u, 0 };
    assert(ExwordSelectA8500Arena(clear, &t, &a));
    assert(a.Start == 0x8c400000u && a.End == 0x8c600000u);
    t = (TEST){ 0x8c500000u, 0x8c501000u, 0 };
    assert(ExwordSelectA8500Arena(clear, &t, &a));
    assert(a.Start == 0x8c300000u && a.End == 0x8c500000u);
    t = (TEST){ 0x8c400000u, 0x8c401000u, 0 };
    assert(!ExwordSelectA8500Arena(clear, &t, &a));
    t = (TEST){ EXWORD_A8500_STAGE, EXWORD_A8500_STAGE + 4096, 0 };
    assert(!ExwordSelectA8500Arena(clear, &t, &a) && t.calls == 1);
    a = (EXWORD_ARENA){ 0x8c700000u, 0x8ca00000u, 0x8c700000u };
    assert(!ExwordArenaValid(BOARD_EXWORD_A8500, &a));
    a = (EXWORD_ARENA){ EXWORD_D6600_STAGE, 0x8cb00000u, EXWORD_D6600_STAGE };
    assert(ExwordArenaValid(BOARD_EXWORD_D6600, &a));
    assert(!ExwordArenaValid(BOARD_EXWORD_A8500, &a));
    ULONG start, end;
    t = (TEST){ 0x8c740000u, 0x8c741000u, 0 };
    ExwordSelectA8500Extra(clear, &t, &start, &end);
    assert(start == 0x8c741000u && end == EXWORD_A8500_EXTRA_END);
    t = (TEST){ EXWORD_A8500_EXTRA_START, EXWORD_A8500_EXTRA_END, 0 };
    ExwordSelectA8500Extra(clear, &t, &start, &end);
    assert(!start && !end);
    puts("PASS adaptive A8500 arena: 8 MiB bound, 3/2 MiB choices, occupied stage refusal, D6600 16 MiB");
    return 0;
}
