/* Boot video: a text-mode console over one RGB565 frame buffer, used by the
 * boot manager, the kernel (NtDisplayString, STOP screen) and the console
 * driver. It keeps a character/attribute buffer like VGA text mode:
 *   - three code page 437 fonts, 8 pixels wide, 12 (default), 10 or 8 high
 *   - 16 colours, attribute = background << 4 | foreground (as COLOR and DOS)
 *   - the ANSI sequences ESC [ ... m H f J K A B C D G s u and ?25h/l
 * Everything is mirrored to the debug serial port. */
#include <ddk.h>
#include "confont.h"

#define MAX_CELLS ((int)BV_CELLS(HalBoard))
#define RGB(r, g, b) ((USHORT)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))
static const USHORT palette[16] = {
    RGB(0, 0, 0),       RGB(0, 0, 170),     RGB(0, 170, 0),     RGB(0, 170, 170),
    RGB(170, 0, 0),     RGB(170, 0, 170),   RGB(170, 85, 0),    RGB(170, 170, 170),
    RGB(85, 85, 85),    RGB(85, 85, 255),   RGB(85, 255, 85),   RGB(85, 255, 255),
    RGB(255, 85, 85),   RGB(255, 85, 255),  RGB(255, 255, 85),  RGB(255, 255, 255),
};
/* ANSI colour numbers are in RGB bit order, VGA's in BGR */
static const UCHAR ansiColor[8] = { 0, 4, 2, 6, 1, 5, 3, 7 };

static int graphics;       /* win32k owns the screen: the console keeps its cells but does not paint */
static USHORT *fb;
static int width, height, reserve, cx, cy, savedX, savedY;
static int fontHeight = 12;
static int inverse, cursorOn, cursorHidden;
static UCHAR attribute = 0x07, startAttribute = 0x07, defaultAttribute = 0x07;
static USHORT *cells;                           /* low byte: character; after fb */

static struct { int state, count, private; int param[8]; } esc;

static int cols(void) { int n = width / 8; return n > 100 ? 100 : n; }
static int rows(void) { return (height - reserve) / fontHeight; }
static int stored(void) { return MAX_CELLS / cols(); }

USHORT *InbvFrameBuffer(void) { return fb; }
void InbvFlush(int y0, int y1)
{
    if (y0 < 0) y0 = 0;
    if (y1 > height) y1 = height;
    if (y1 > y0) HalVideoPresent(fb, y0, y1);
}
void InbvFlushRect(int x0, int y0, int x1, int y1)
{
    HalVideoPresentRect(fb, x0, y0, x1, y1);
}
void InbvFillRect(int x, int y, int w, int h, USHORT color)
{
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++)
            if (i >= 0 && j >= 0 && i < width && j < height) fb[j * width + i] = color;
}
static const unsigned char *glyph_rows(UCHAR c)
{
    return fontHeight == 8 ? confont8x8[c] : fontHeight == 10 ? confont8x10[c] : confont8x12[c];
}
static void glyph(int x, int y, UCHAR c, USHORT fg, USHORT bg)
{
    const unsigned char *g = glyph_rows(c);
    if (graphics) return;
    if (x < 0 || y < 0 || x + 8 > width || y + fontHeight > height) return;
    USHORT *at = fb + y * width + x;
    for (int j = 0; j < fontHeight; j++, at += width)
        for (int i = 0; i < 8; i++) at[i] = (g[j] & (0x80 >> i)) ? fg : bg;
}
void InbvDrawText(int x, int y, const char *s, USHORT fg, USHORT bg)
{
    for (; *s; s++, x += 8) glyph(x, y, (UCHAR)*s, fg, bg);
}
static USHORT blank(UCHAR a) { return (USHORT)(a << 8 | ' '); }

static void paint(int x, int y)
{
    USHORT c = cells[y * cols() + x];
    glyph(x * 8, y * fontHeight, (UCHAR)c, palette[(c >> 8) & 15], palette[c >> 12]);
}
/* ---- scroll-back: rows that scrolled off the top, kept in a ring ---- */
/* the ring is given by the kernel (the boot stages keep no history): rows of up to 100 cells */
static USHORT (*back)[100];
static int BACK_ROWS;
static int backCount, backHead, backCols, viewBack;     /* viewBack: rows the view is above the live screen */
static void paint_cell_value(int x, int y, USHORT c)
{
    glyph(x * 8, y * fontHeight, (UCHAR)c, palette[(c >> 8) & 15], palette[c >> 12]);
}
static void paint_all(void);
static void paint_view(void)
{
    int w = cols(), n = rows();
    if (graphics) return;
    for (int y = 0; y < n; y++) {
        int v = backCount - viewBack + y;       /* index in history ++ live screen */
        for (int x = 0; x < w; x++) {
            USHORT c = v < backCount ? back[(backHead - backCount + v + BACK_ROWS * 2) % BACK_ROWS][x] : cells[(v - backCount) * w + x];
            paint_cell_value(x, y, c);
        }
    }
    cursorOn = 0;
    InbvFlush(0, rows() * fontHeight);
}
/* delta rows toward older text (negative: newer); 0 goes back to the live screen. Returns the offset now. */
void InbvSetBackBuffer(void *memory, int rows)
{
    back = memory;
    BACK_ROWS = memory ? rows : 0;
    backCount = backHead = viewBack = 0;
}
int InbvScrollBack(int delta)
{
    if (!BACK_ROWS) return 0;
    if (!delta || cols() != backCols) {
        if (viewBack) { viewBack = 0; paint_all(); }
        if (cols() != backCols) backCols = cols(), backCount = 0, backHead = 0;
        return 0;
    }
    int old = viewBack;
    viewBack += delta;
    if (viewBack < 0) viewBack = 0;
    if (viewBack > backCount) viewBack = backCount;
    if (viewBack != old) {
        InbvShowCursor(0);
        if (viewBack) paint_view(); else paint_all();
    }
    return viewBack;
}
static void paint_all(void)
{
    if (graphics) return;
    cursorOn = 0;
    for (int y = 0; y < rows(); y++)
        for (int x = 0; x < cols(); x++) paint(x, y);
    int used = rows() * fontHeight;             /* the strips outside the grid */
    USHORT bg = palette[defaultAttribute >> 4];
    InbvFillRect(0, used, width, height - reserve - used, bg);
    InbvFillRect(cols() * 8, 0, width - cols() * 8, used, bg);
    InbvFlush(0, height - reserve);
}
static void fill_cells(int from, int to, UCHAR a)
{
    for (int i = from; i < to; i++) cells[i] = blank(a);
}
/* underline cursor, drawn and removed by inverting it. Returns the text row
 * that changed, or -1: a flush can cost a whole frame, so callers batch it. */
static int draw_cursor(int on)
{
    if (graphics) return -1;
    if (cursorHidden) on = 0;
    if (on == cursorOn || (on && (cx >= cols() || cy >= rows()))) return -1;
    cursorOn = on;
    for (int j = fontHeight - 2; j < fontHeight; j++)
        for (int i = 0; i < 8; i++) fb[(cy * fontHeight + j) * width + cx * 8 + i] ^= palette[7];
    return cy;
}
static void flush_rows(int first, int end)
{
    if (end > first) InbvFlush(first * fontHeight, end * fontHeight);
}
void InbvShowCursor(int on)
{
    int row = draw_cursor(on);
    if (row >= 0) flush_rows(row, row + 1);
}
void InbvSetInverse(int on) { inverse = on; }

void InbvSetGraphics(int on)
{
    graphics = on;
    cursorOn = 0;
    if (!on) paint_all();
}
void InbvClear(void)
{
    cursorOn = 0;
    cx = cy = 0;
    attribute = defaultAttribute;
    fill_cells(0, MAX_CELLS, defaultAttribute);
    paint_all();
}
/* the grid changed height: keep the cursor's line on screen */
static void refit(void)
{
    int over = cy - (rows() - 1), w = cols();
    if (over > 0) {
        memmove(cells, cells + over * w, (size_t)(stored() - over) * w * 2);
        cy -= over;
    }
    fill_cells(rows() * w, MAX_CELLS, defaultAttribute);
    paint_all();
}
void InbvSetBottomReserve(int pixels)
{
    InbvShowCursor(0);
    reserve = pixels;
    refit();
}
int InbvSetFont(int pixels)
{
    if (pixels != 8 && pixels != 10 && pixels != 12) return 0;
    InbvShowCursor(0);
    fontHeight = pixels;
    refit();
    return 1;
}
void InbvGetInfo(INBV_INFO *info)
{
    info->Columns = cols();
    info->Rows = rows();
    info->CursorX = cx < cols() ? cx : cols() - 1;
    info->CursorY = cy;
    info->Attribute = defaultAttribute;
    info->FontHeight = fontHeight;
    info->BottomReserve = reserve;
}
static void serial_string(const char *s) { while (*s) HalDebugPutc(*s++); }
static void serial_sgr(UCHAR a)
{
    char s[24];
    rtl_snprintf(s, sizeof(s), "\x1b[0;%u;%um",
                 (a & 8 ? 90 : 30) + ansiColor[a & 7], (a & 0x80 ? 100 : 40) + ansiColor[(a >> 4) & 7]);
    serial_string(s);
}
/* code page 437 for a UTF-8 terminal: the shade, line and block characters */
static void serial_char(UCHAR c)
{
    static const USHORT drawing[48] = {
        0x2591,0x2592,0x2593,0x2502,0x2524,0x2561,0x2562,0x2556,0x2555,0x2563,0x2551,0x2557,0x255D,0x255C,0x255B,0x2510,
        0x2514,0x2534,0x252C,0x251C,0x2500,0x253C,0x255E,0x255F,0x255A,0x2554,0x2569,0x2566,0x2560,0x2550,0x256C,0x2567,
        0x2568,0x2564,0x2565,0x2559,0x2558,0x2552,0x2553,0x256B,0x256A,0x2518,0x250C,0x2588,0x2584,0x258C,0x2590,0x2580,
    };
    if (c < 0x80) { HalDebugPutc((char)c); return; }
    ULONG u = c >= 0xB0 && c < 0xE0 ? drawing[c - 0xB0] : c == 0xFE ? 0x25A0 : c == 0xFA ? 0x00B7 : '?';
    if (u < 0x80) { HalDebugPutc((char)u); return; }
    if (u < 0x800) HalDebugPutc((char)(0xC0 | u >> 6));
    else {
        HalDebugPutc((char)(0xE0 | u >> 12));
        HalDebugPutc((char)(0x80 | ((u >> 6) & 63)));
    }
    HalDebugPutc((char)(0x80 | (u & 63)));
}
/* COLOR: like cmd.exe, the whole screen takes the new attribute */
void InbvSetColor(int a)
{
    InbvShowCursor(0);
    defaultAttribute = attribute = a < 0 ? startAttribute : (UCHAR)a;
    for (int i = 0; i < MAX_CELLS; i++) cells[i] = (USHORT)((cells[i] & 0xFF) | defaultAttribute << 8);
    serial_sgr(defaultAttribute);
    paint_all();
}
/* a rectangle of cells (low byte character, high byte attribute) */
void InbvWriteCells(int x, int y, int w, int h, const USHORT *source, int stride)
{
    int erased = draw_cursor(0);
    int top = rows(), bottom = 0;
    if (erased >= 0) { top = erased; bottom = erased + 1; }
    if (!stride) stride = w;
    int serial = HalBoard->Keys == KEYS_SERIAL;
    for (int j = 0; j < h; j++) {
        if (y + j < 0 || y + j >= rows()) continue;
        int last = -1, position = -1;
        for (int i = 0; i < w; i++) {
            if (x + i < 0 || x + i >= cols()) continue;
            USHORT c = source[j * stride + i], *cell = &cells[(y + j) * cols() + x + i];
            if (*cell == c) continue;
            *cell = c;
            paint(x + i, y + j);
            if (serial) {                       /* the same picture on a terminal */
                if (position != x + i) {
                    char s[16];
                    rtl_snprintf(s, sizeof(s), "\x1b[%u;%uH", y + j + 1, x + i + 1);
                    serial_string(s);
                }
                if (last != c >> 8) serial_sgr((UCHAR)(last = c >> 8));
                serial_char((UCHAR)c >= 32 ? (UCHAR)c : ' ');
                position = x + i + 1;
            }
            if (y + j < top) top = y + j;
            if (y + j + 1 > bottom) bottom = y + j + 1;
        }
    }
    flush_rows(top, bottom);
}
void InbvSetCursor(int x, int y, int visible)
{
    x = x < 0 ? 0 : x >= cols() ? cols() - 1 : x;
    y = y < 0 ? 0 : y >= rows() ? rows() - 1 : y;
    if (x == cx && y == cy && cursorHidden == !visible && cursorOn == !!visible) return;
    int before = draw_cursor(0);
    cx = x;
    cy = y;
    cursorHidden = !visible;
    int after = draw_cursor(visible);
    int top = before < 0 ? after : after < 0 || before < after ? before : after;
    int bottom = before > after ? before : after;
    if (bottom >= 0) flush_rows(top, bottom + 1);
}

/* ---- the stream interface ---- */
static void scroll(void)
{
    int w = cols(), n = rows();
    if (backCols != w) backCols = w, backCount = 0, backHead = 0;
    if (BACK_ROWS) {
    memcpy(back[backHead], cells, (size_t)w * 2);       /* the row that is about to go */
    backHead = (backHead + 1) % BACK_ROWS;
    if (backCount < BACK_ROWS) backCount++;
    }
    memmove(cells, cells + w, (size_t)(n - 1) * w * 2);
    fill_cells((n - 1) * w, n * w, attribute);
    memmove(fb, fb + fontHeight * width, (size_t)(n - 1) * fontHeight * width * 2);
    InbvFillRect(0, (n - 1) * fontHeight, width, fontHeight, palette[attribute >> 4]);
    cy--;
}
static void erase_span(int from, int to)
{
    fill_cells(from, to, attribute);
    for (int i = from; i < to; i++) paint(i % cols(), i / cols());
}
static void sgr(int p)
{
    int fg = attribute & 15, bg = attribute >> 4;
    if (p == 0) fg = defaultAttribute & 15, bg = defaultAttribute >> 4, inverse = 0;
    else if (p == 1) fg |= 8;
    else if (p == 22) fg &= 7;
    else if (p == 5) bg |= 8;
    else if (p == 25) bg &= 7;
    else if (p == 7) inverse = 1;
    else if (p == 27) inverse = 0;
    else if (p >= 30 && p <= 37) fg = (fg & 8) | ansiColor[p - 30];
    else if (p == 39) fg = defaultAttribute & 15;
    else if (p >= 40 && p <= 47) bg = ansiColor[p - 40];
    else if (p == 49) bg = defaultAttribute >> 4;
    else if (p >= 90 && p <= 97) fg = 8 | ansiColor[p - 90];
    else if (p >= 100 && p <= 107) bg = 8 | ansiColor[p - 100];
    attribute = (UCHAR)(bg << 4 | fg);
}
static void control_sequence(char final)
{
    int a = esc.count ? esc.param[0] : 0, b = esc.count > 1 ? esc.param[1] : 0;
    int n = a ? a : 1, w = cols(), here = cy * w + (cx < w ? cx : w - 1);
    switch (final) {
    case 'm':
        if (!esc.count) sgr(0);
        for (int i = 0; i < esc.count; i++) sgr(esc.param[i]);
        return;
    case 'H': case 'f': cy = n - 1; cx = b ? b - 1 : 0; break;
    case 'A': cy -= n; break;
    case 'B': cy += n; break;
    case 'C': cx += n; break;
    case 'D': cx -= n; break;
    case 'G': cx = n - 1; break;
    case 'J':
        erase_span(a == 0 ? here : 0, a == 1 ? here + 1 : rows() * w);
        if (a == 2) cx = cy = 0;
        InbvFlush(0, rows() * fontHeight);
        return;
    case 'K':
        erase_span(a == 0 ? here : cy * w, a == 1 ? here + 1 : (cy + 1) * w);
        InbvFlush(cy * fontHeight, (cy + 1) * fontHeight);
        return;
    case 's': savedX = cx; savedY = cy; return;
    case 'u': cx = savedX; cy = savedY; break;
    case 'h': case 'l':
        if (esc.private && a == 25) cursorHidden = final == 'l';
        return;
    default: return;
    }
    if (cx < 0) cx = 0;
    if (cx >= w) cx = w - 1;
    if (cy < 0) cy = 0;
    if (cy >= rows()) cy = rows() - 1;
}
static void escape(char c)
{
    if (esc.state == 1) {
        esc.state = c == '[' ? 2 : 0;
        esc.count = esc.private = 0;
        memset(esc.param, 0, sizeof(esc.param));
        return;
    }
    if (c == '?') esc.private = 1;
    else if (c >= '0' && c <= '9') {
        if (!esc.count) esc.count = 1;
        if (esc.param[esc.count - 1] < 1000) esc.param[esc.count - 1] = esc.param[esc.count - 1] * 10 + c - '0';
    } else if (c == ';') {
        if (!esc.count) esc.count = 1;
        if (esc.count < (int)ARRAYSIZE(esc.param)) esc.count++;
    } else {
        esc.state = 0;
        control_sequence(c);
    }
}
static void put_cell(UCHAR c)
{
    if (cx >= cols()) cx = 0, cy++;
    while (cy >= rows()) scroll();
    UCHAR a = inverse ? (UCHAR)(attribute << 4 | attribute >> 4) : attribute;
    cells[cy * cols() + cx] = (USHORT)(a << 8 | c);
    paint(cx, cy);
    cx++;
}
void InbvDisplayString(const char *s)
{
    if (viewBack) InbvScrollBack(0);            /* new text brings the live screen back */
    InbvShowCursor(0);
    int top = rows(), bottom = 0, scrolled = 0;
    for (; *s; s++) {
        UCHAR c = (UCHAR)*s;
        serial_char(c);
        if (esc.state) { escape((char)c); continue; }
        if (c == 27) { esc.state = 1; continue; }
        if (c == '\n') cx = 0, cy++;
        else if (c == '\r') cx = 0;
        else if (c == '\t') do put_cell(' '); while (cx & 7);
        else if (c == '\b') {                   /* moves only; may go up a line */
            if (cx) cx--;
            else if (cy) cy--, cx = cols() - 1;
        } else if (c == 7) continue;
        else put_cell(c);
        while (cy >= rows()) scroll(), scrolled = 1;
        if (cy < top) top = cy;
        if (cy > bottom) bottom = cy;
    }
    if (scrolled) InbvFlush(0, rows() * fontHeight);
    else if (top <= bottom) InbvFlush(top * fontHeight, (bottom + 1) * fontHeight);
}
void BvInitialize(USHORT *buffer)
{
    fb = buffer;
    width = HalBoard->Width;
    height = HalBoard->Height;
    cells = fb + (size_t)width * height;
    reserve = 0;
    cx = cy = savedX = savedY = 0;
    inverse = cursorOn = cursorHidden = 0;
    esc.state = 0;
    fontHeight = 12;
    attribute = defaultAttribute = startAttribute;
    memset(fb, 0, (size_t)width * height * 2);
    fill_cells(0, MAX_CELLS, defaultAttribute);
    InbvFlush(0, height);
}
