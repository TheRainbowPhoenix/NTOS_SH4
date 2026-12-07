/* osk.sys: on-screen keyboard in the lower part of a portrait touch screen.
 * The letter layout and hit boxes are NTOS_SH4's payload/wince/nt_touchkb.h
 * (designed on 320x528); coordinates are scaled to the actual panel. Above
 * it, a row of the keys a command line needs, and a text-editing pane that
 * can replace the letters.
 *
 * Landscape dictionaries have real letter keys, so they get a small panel with
 * only what is missing: digits and punctuation (two pages), Space, Tab, Esc,
 * Del and Enter. It starts hidden; the AUDIO or LAYOUT key shows it. */
#include <ddk.h>
#include <neptuneio.h>
#include "uifont.h"
#include "keyfont.h"

#define DESIGN_W 320
#define DESIGN_H 528
#define TOP 271
#define FACE    0xFFFF
#define PANEL   0x2945
#define INK     0x0000
#define SPECIAL 0xAD55
#define ACTIVE  0x3D9F          /* a key that is switched on */

/* what a cap does; values below 0x200 are posted to the input queue */
enum { TOGGLE = 0x200, SHIFT, CONTROL, EDITPANE, SELECT };

typedef struct { short x, y, w, h; unsigned short normal, symbol; const char *label; unsigned short symbol2; } CAP;
#define L(x, y, w, c, s, t) { x, y, w, 49, c, s, 0, t }
static const CAP letters[] = {
    L(0,317,32,'q','1','!'), L(32,317,32,'w','2','@'), L(64,317,32,'e','3','#'), L(96,317,32,'r','4','$'),
    L(128,317,32,'t','5','%'), L(160,317,32,'y','6','^'), L(192,317,32,'u','7','['), L(224,317,32,'i','8',']'),
    L(256,317,32,'o','9','{'), L(288,317,32,'p','0','}'),
    L(16,370,32,'a','\\','\''), L(48,370,32,'s','/','`'), L(80,370,32,'d',':','~'), L(112,370,32,'f','*',';'),
    L(144,370,32,'g','?',':'), L(176,370,32,'h','"',','), L(208,370,32,'j','<','.'), L(240,370,32,'k','>','/'),
    L(272,370,32,'l','|','?'),
    { 0,422,48,49, SHIFT, SHIFT, "^", 0 },
    L(50,422,32,'z','_','<'), L(82,422,32,'x','-','>'), L(114,422,32,'c','+','('), L(146,422,32,'v','=',')'),
    L(178,422,32,'b','(','='), L(210,422,32,'n',')','+'), L(242,422,32,'m','&','_'),
    { 276,422,44,49, 8, 8, "<-", 8 },
    { 0,475,49,51, TOGGLE, TOGGLE, "123", TOGGLE },
    { 50,475,31,51, ',', ';', 0, '|' }, { 83,475,160,51, ' ', ' ', "space", ' ' },
    { 244,475,33,51, '.', '.', 0, '\\' }, { 277,475,43,51, '\n', '\n', "ok", '\n' },
};
#define K(x, y, w, h, code, text) { x, y, w, h, code, code, text, code }
static const CAP editing[] = {
    K(0,317,73,157, NKEY_LEFT, "<"),
    K(74,317,81,51, NKEY_UP, "^"),
    K(74,370,81,51, SELECT, "Select"),
    K(74,423,81,51, NKEY_DOWN, "v"),
    K(156,317,73,157, NKEY_RIGHT, ">"),
    K(230,317,90,51, NKEY_SELECT_ALL, "Select all"),
    K(230,370,90,51, NKEY_COPY, "Copy"),
    K(230,423,90,51, NKEY_PASTE, "Paste"),
    K(230,475,90,51, 8, "<-"),
    K(0,475,114,51, NKEY_HOME, "|<"),
    K(115,475,114,51, NKEY_END, ">|"),
};
/* the smart row, shown above both */
static const CAP helpers[] = {
    K(0,273,50,42, 27, "Esc"),
    K(51,273,50,42, '\t', "Tab"),
    K(102,273,50,42, CONTROL, "Ctrl"),
    K(153,273,55,42, NKEY_HOME, "Home"),
    K(209,273,50,42, NKEY_END, "End"),
    K(260,273,60,42, EDITPANE, "<I>"),
};

/* the dictionary panel, in its own 528x320 coordinates; pages as in the
 * owner's Exword-toybox shell */
#define SMALL_W 528
#define SMALL_H 320
#define SMALL_TOP 220
static const char *const smallPages[2][3] = {
    { "1234567890", ".,/-\\:;?=+", "!@#$%^&*()" },
    { "1234567890", "[]{}<>|'\"`",  "_%~!@#$^&*" },
};
static CAP smallKeys[36];
static const CAP smallBottom[] = {
    { 8,293,94,26, ' ', ' ', "SPACE" },   { 108,293,62,26, '\t', '\t', "TAB" },
    { 176,293,66,26, 27, 27, "ESC" },     { 248,293,62,26, 8, 8, "DEL" },
    { 316,293,102,26, '\n', '\n', "ENTER" }, { 424,293,96,26, TOGGLE, TOGGLE, "SYM 1" },
};
static int compact;
static int designW = DESIGN_W, designH = DESIGN_H, top = TOP;

static const CAP *lit;                          /* the key under the finger: drawn pressed */
static int symbols, shifted, controlled, editPane, selecting;
static const CAP *held;
static int heldTicks;
static int visible = 1;
static int pointing, pointX, pointY;            /* a touch outside the keyboard */

static int sx(int x) { return x * HalGetBoard()->Width / designW; }
static int sy(int y) { return y * HalGetBoard()->Height / designH; }

static int label_width(const char *s)
{
    int w = 0;
    for (; *s; s++) w += uifont[(UCHAR)*s - 32].advance;
    return w;
}
static void label_draw(int x, int y, const char *s, int scale, USHORT color)
{
    USHORT *fb = InbvFrameBuffer();
    int width = HalGetBoard()->Width, height = HalGetBoard()->Height;
    for (; *s; s++) {
        int index = (UCHAR)*s - 32;
        for (int r = 0; r < UIFONT_HEIGHT; r++)
            for (int c = 0; c < 16; c++) {
                if (!(uifont[index].row[r] & (1u << c))) continue;
                for (int j = 0; j < scale; j++)
                    for (int i = 0; i < scale; i++) {
                        int px = x + (uifont[index].left + c) * scale + i, py = y + r * scale + j;
                        if (px >= 0 && px < width && py >= 0 && py < height) fb[py * width + px] = color;
                    }
            }
        x += uifont[index].advance * scale;
    }
}
/* one character, in the key-cap font at its own size */
static void key_draw(int x, int y, char ch, USHORT color)
{
    USHORT *fb = InbvFrameBuffer();
    int width = HalGetBoard()->Width, height = HalGetBoard()->Height;
    const unsigned short *glyph = keyfont[(UCHAR)ch - 32];
    for (int r = 0; r < KEYFONT_HEIGHT; r++)
        for (int c = 0; c < KEYFONT_WIDTH; c++)
            if ((glyph[r] & (1u << c)) && x + c >= 0 && x + c < width && y + r >= 0 && y + r < height)
                fb[(y + r) * width + x + c] = color;
}
static unsigned cap_code(const CAP *c)
{
    return symbols == 2 && !compact ? c->symbol2 : symbols ? c->symbol : c->normal;
}
static void draw_cap(const CAP *c)
{
    char one[2] = { (char)cap_code(c), 0 };
    const char *label = c->label ? c->label : one;
    if (!c->label && shifted && !symbols && one[0] >= 'a' && one[0] <= 'z') one[0] -= 32;
    if (c->normal == TOGGLE && symbols) label = compact ? "SYM 2" : symbols == 1 ? "#+=" : "abc";
    if (c->normal == EDITPANE && editPane) label = "abc";
    USHORT face = c->label && c->normal != ' ' ? SPECIAL : FACE;
    if (c == lit) face = ACTIVE;
    if ((c->normal == SHIFT && shifted) || (c->normal == CONTROL && controlled) ||
        (c->normal == SELECT && selecting)) face = ACTIVE;
    int x = sx(c->x) + 1, y = sy(c->y) + 1, w = sx(c->w) - 2, h = sy(c->h) - 2;
    InbvFillRect(x, y, w, h, face);
    if (!label[1])                          /* a letter, digit or symbol */
        key_draw(x + (w - KEYFONT_WIDTH) / 2, y + (h - KEYFONT_HEIGHT) / 2, label[0], INK);
    else
        label_draw(x + (w - label_width(label)) / 2, y + (h - 9) / 2, label, 1, INK);
}
static void draw(void)
{
    if (!visible) return;
    InbvFillRect(0, sy(top), sx(designW), HalGetBoard()->Height - sy(top), PANEL);
    if (compact) {
        for (ULONG i = 0; i < 30; i++) draw_cap(&smallKeys[i]);
        for (ULONG i = 0; i < ARRAYSIZE(smallBottom); i++) draw_cap(&smallBottom[i]);
        InbvFlush(sy(top), HalGetBoard()->Height);
        return;
    }
    for (ULONG i = 0; i < ARRAYSIZE(helpers); i++) draw_cap(&helpers[i]);
    const CAP *pane = editPane ? editing : letters;
    ULONG count = editPane ? ARRAYSIZE(editing) : ARRAYSIZE(letters);
    for (ULONG i = 0; i < count; i++) draw_cap(&pane[i]);
    InbvFlush(sy(top), HalGetBoard()->Height);
}
static int moves(unsigned code)
{
    return code == NKEY_LEFT || code == NKEY_RIGHT || code == NKEY_HOME || code == NKEY_END || code == NKEY_UP || code == NKEY_DOWN || code == NKEY_PGUP || code == NKEY_PGDN;
}
static void press(const CAP *c)
{
    unsigned code = editPane ? c->normal : cap_code(c);
    switch (c->normal) {
    case TOGGLE: symbols = compact ? !symbols : (symbols + 1) % 3; draw(); return;
    case SHIFT: shifted = !shifted; draw(); return;
    case CONTROL: controlled = !controlled; draw(); return;
    case EDITPANE:
        editPane = !editPane;
        if (!editPane && selecting) selecting = 0, IoPostInput(NKEY_SELECT_OFF);
        draw();
        return;
    case SELECT:
        selecting = !selecting;
        IoPostInput(selecting ? NKEY_SELECT_ON : NKEY_SELECT_OFF);
        draw();
        return;
    }
    int redraw = 0;
    if (shifted && code >= 'a' && code <= 'z') code -= 32;
    if (controlled && ((code | 32) >= 'a' && (code | 32) <= 'z')) code &= 31;
    if (controlled) controlled = 0, redraw = 1;
    if (shifted) shifted = 0, redraw = 1;
    IoPostInput(code);
    /* the console ends a selection on anything but moving; so does the key */
    if (selecting && !moves(code)) selecting = 0, redraw = 1;
    if (redraw) draw();
}
static const CAP *hit(const CAP *caps, ULONG count, int x, int y)
{
    for (ULONG i = 0; i < count; i++)
        if (x >= caps[i].x && x < caps[i].x + caps[i].w && y >= caps[i].y && y < caps[i].y + caps[i].h)
            return &caps[i];
    return 0;
}
static int repeats(unsigned code)
{
    return code == 8 || code == NKEY_LEFT || code == NKEY_RIGHT || code == NKEY_UP || code == NKEY_DOWN;
}
/* anywhere above the keyboard, a touch is the console's mouse */
static void point(unsigned type, int x, int y)
{
    IoPostInput(NINPUT_MOUSE(type, x, y));
    pointX = x;
    pointY = y;
}
/* The seven icons under the screen (Settings Menu Main Resize Swap Rotate Esc). A tap fires when the pen
   comes up over the icon it went down on. Left edges in sensor pixels, 320 wide. */
static int stripIcon(int x)
{
    static const short edge[8] = { 0, 46, 91, 137, 183, 229, 274, 321 };
    for (int i = 0; i < 7; i++) if (x >= edge[i] && x < edge[i + 1]) return i;
    return -1;
}
static int stripDown = -1, stripLast = -1;
static void poll(void)
{
    int x, y;
    if (!HalTouchRead(&x, &y)) {
        held = 0;
        if (lit) {                                  /* the finger is up: the key goes back */
            const CAP *c = lit;
            lit = 0;
            draw_cap(c);
            InbvFlushRect(sx(c->x), sy(c->y), sx(c->x + c->w), sy(c->y + c->h));
        }
        if (stripDown >= 0) {
            static const USHORT code[7] = { NKEY_SETTINGS, NKEY_MENU, NKEY_MAIN, NKEY_FULL, NKEY_SWAP, NKEY_ROTATE, 27 };
            if (stripLast == stripDown) IoPostInput(code[stripDown]);
            stripDown = -1;
            return;
        }
        if (pointing) point(CON_EVENT_MOUSE_UP, pointX, pointY), pointing = 0;
        return;
    }
    if (stripDown >= 0 || (!pointing && !held && y >= HalGetBoard()->Height)) {
        int icon = stripIcon(x);
        if (stripDown < 0) stripDown = icon;
        stripLast = y >= HalGetBoard()->Height ? icon : -1;
        return;
    }
    if (pointing) {
        int dx = x - pointX, dy = y - pointY;
        if (dx * dx + dy * dy >= 36) point(CON_EVENT_MOUSE_DRAG, x, y);
        return;
    }
    if (held) {                             /* held down: repeat after 0.4 s */
        if (repeats(held->normal) && ++heldTicks >= 40) press(held), heldTicks = 32;
        return;
    }
    if (!visible || y < sy(top)) {
        pointing = 1;
        point(CON_EVENT_MOUSE_DOWN, x, y);
        return;
    }
    x = x * designW / HalGetBoard()->Width;
    y = y * designH / HalGetBoard()->Height;
    static const CAP nothing = { 0, 0, 0, 0, 0, 0, 0 };
    const CAP *c;
    if (compact) {
        c = hit(smallBottom, ARRAYSIZE(smallBottom), x, y);
        if (!c) c = hit(smallKeys, 30, x, y);
    } else {
        c = hit(helpers, ARRAYSIZE(helpers), x, y);
        if (!c) c = editPane ? hit(editing, ARRAYSIZE(editing), x, y) : hit(letters, ARRAYSIZE(letters), x, y);
    }
    held = c ? c : &nothing;
    heldTicks = 0;
    if (c) {
        lit = c;                                    /* the key shows it was hit */
        draw_cap(c);
        InbvFlushRect(sx(c->x), sy(c->y), sx(c->x + c->w), sy(c->y + c->h));
        press(c);
    }
}
static void show(int on)
{
    visible = on;
    held = 0;
    int h = HalGetBoard()->Height;
    InbvSetBottomReserve(on ? h - sy(top) : 0);
    if (on) draw();
}
static void build_small(void)
{
    for (int row = 0; row < 3; row++)
        for (int i = 0; i < 10; i++) {
            CAP *c = &smallKeys[row * 10 + i];
            c->x = (short)(4 + i * 52);
            c->y = (short)(SMALL_TOP + 1 + row * 24);
            c->w = 52;
            c->h = 24;
            c->normal = (UCHAR)smallPages[0][row][i];
            c->symbol = (UCHAR)smallPages[1][row][i];
            c->label = 0;
            c->symbol2 = c->symbol;
        }
}
DRIVER_ENTRY(osk)
{
    UNREFERENCED(Driver);
    const HAL_BOARD *b = HalGetBoard();
    if (!b->HasTouch) return STATUS_NO_SUCH_DEVICE;
    compact = b->Width > b->Height;
    if (compact) {
        designW = SMALL_W;
        designH = SMALL_H;
        top = SMALL_TOP;
        build_small();
    }
    IoRegisterKeyboardView(show);
    if (compact) IoSetKeyboardVisible(0);       /* the real keys come first */
    else {
        InbvSetBottomReserve(b->Height - sy(top));
        draw();
    }
    KeRegisterTickCallback(poll);
    return STATUS_SUCCESS;
}
