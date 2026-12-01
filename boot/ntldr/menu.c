/* Neptune Boot Manager screen: text mode, grey title and footer bars. */
#include "ntldr.h"

#define BLACK 0x0000
#define GREY  0xBDF7
#define WHITE 0xFFFF

static const char *entries[] = { "Neptune", "Neptune (Debug boot)" };

static void bar(int y, const char *text, int centred)
{
    int w = HalBoard->Width;
    InbvFillRect(0, y, w, 16, GREY);
    InbvDrawText(centred ? (w - (int)strlen(text) * 8) / 2 : 8, y + 2, text, BLACK, GREY);
}
static void draw(int selected, int seconds)
{
    int w = HalBoard->Width, h = HalBoard->Height, columns = w / 8;
    InbvFillRect(0, 0, w, h, BLACK);
    bar(8, "Neptune Boot Manager", 1);
    InbvDrawText(8, 40, "Choose a system to start:", GREY, BLACK);
    for (int i = 0; i < 2; i++) {
        int y = 72 + i * 16;
        USHORT fg = i == selected ? BLACK : GREY, bg = i == selected ? GREY : BLACK;
        InbvFillRect(16, y, w - 32, 16, bg);
        InbvDrawText(24, y + 2, entries[i], fg, bg);
        if (i == selected) InbvDrawText(w - 32, y + 2, ">", fg, bg);
    }
    char line[64];
    if (seconds >= 0) {
        rtl_snprintf(line, sizeof(line), "Starting in %d s", seconds);
        InbvDrawText(8, 120, line, WHITE, BLACK);
    }
    InbvDrawText(8, 152, HalBoard->Name, GREY, BLACK);
    bar(h - 24, columns >= 50 ? "ENTER=Choose   UP/DOWN=Select   ESC=Default" : "ENTER=Choose  UP/DOWN=Select", 0);
    InbvFlush(0, h);
}
/* returns 1 for debug boot. poll() reports a key; it waits about 100 ms. */
int BmSelect(int (*poll)(void), int defaultEntry, int seconds)
{
    int selected = defaultEntry, tenths = seconds * 10, shown = -2;
    for (;;) {
        int left = tenths >= 0 ? (tenths + 9) / 10 : -1;
        if (left != shown) draw(selected, shown = left);
        int key = poll();
        if (key == BM_ENTER) break;
        if (key == BM_ESCAPE) { selected = defaultEntry; break; }
        if (key == BM_UP || key == BM_DOWN) {
            selected ^= 1;
            tenths = -1;                        /* a key stops the countdown */
            shown = -2;
        } else if (tenths >= 0 && !tenths--) break;
    }
    InbvClear();
    return selected;
}
