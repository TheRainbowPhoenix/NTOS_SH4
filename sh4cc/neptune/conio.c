/* conio over the console driver's text-mode controls. Portable between gcc
 * and SH4CC; the system layer below it is sys_ntdll.c or sys_gate.c. */
#include <conio.h>
#include "consys.h"

#define MAX_COLUMNS 100
#define IOCTL_CLEAR       0x00010001
#define IOCTL_GET_INFO    0x00010003
#define IOCTL_SET_FONT    0x00010005
#define IOCTL_WRITE_CELLS 0x00010006
#define IOCTL_SET_CURSOR  0x00010007
#define IOCTL_READ_EVENT  0x00010008
#define IOCTL_KEYBOARD    0x00010009

struct cells { int x, y, width, height; const unsigned short *data; int stride; };
struct cursor { int x, y, visible; };

static unsigned short screen[7500];
static int columns, rows;
static int left, top, right, bottom;     /* window, 0-based inclusive */
static int cx, cy, attribute = 7, cursor_on = 1;
static int pending = -1;                 /* second byte of an extended key */
static struct con_event waiting;         /* an event kbhit() already took */
static int have_waiting;

static void fill_blank(void)
{
    int i;
    for (i = 0; i < 7500; i++) screen[i] = (unsigned short)((7 << 8) | ' ');
}
static void query(struct con_info *info)
{
    con_ioctl(IOCTL_GET_INFO, 0, 0, info, sizeof(struct con_info));
}
static void start(void)
{
    struct con_info info;
    if (columns) return;
    query(&info);
    columns = info.columns;
    rows = info.rows;
    attribute = info.attribute;
    right = columns - 1;
    bottom = rows - 1;
    cx = info.cursor_x;
    cy = info.cursor_y;
    fill_blank();
}
static void place_cursor(void)
{
    struct cursor c;
    c.x = cx;
    c.y = cy;
    c.visible = cursor_on;
    con_ioctl(IOCTL_SET_CURSOR, &c, sizeof(c), 0, 0);
}
/* Changes collect in one rectangle and go out in one call: on some screens a
 * call costs a whole frame. Only cells that were marked are ever sent. */
static int dirty, dx0, dy0, dx1, dy1;

static void commit(void)
{
    struct cells c;
    if (!dirty) return;
    c.x = dx0;
    c.y = dy0;
    c.width = dx1 - dx0 + 1;
    c.height = dy1 - dy0 + 1;
    c.data = screen + dy0 * MAX_COLUMNS + dx0;
    c.stride = MAX_COLUMNS;
    con_ioctl(IOCTL_WRITE_CELLS, &c, sizeof(c), 0, 0);
    dirty = 0;
}
static void mark(int x0, int y0, int x1, int y1)
{
    if (dirty) {
        if (x0 >= dx0 && x1 <= dx1 && y0 >= dy0 && y1 <= dy1) return;
        if (y0 == dy0 && y1 == dy1 && x0 <= dx1 + 1 && x1 >= dx0 - 1) {
            if (x0 < dx0) dx0 = x0;
            if (x1 > dx1) dx1 = x1;
            return;
        }
        if (x0 == dx0 && x1 == dx1 && y0 <= dy1 + 1 && y1 >= dy0 - 1) {
            if (y0 < dy0) dy0 = y0;
            if (y1 > dy1) dy1 = y1;
            return;
        }
        commit();
    }
    dirty = 1;
    dx0 = x0;
    dy0 = y0;
    dx1 = x1;
    dy1 = y1;
}
/* the grid changes when the keyboard or the font does */
static void resize(void)
{
    struct con_info info;
    query(&info);
    columns = info.columns;
    rows = info.rows;
    left = 0;
    top = 0;
    right = columns - 1;
    bottom = rows - 1;
    if (cx > right) cx = right;
    if (cy > bottom) cy = bottom;
    con_ioctl(IOCTL_CLEAR, 0, 0, 0, 0);
    fill_blank();
}
void con_getinfo(struct con_info *info)
{
    start();
    query(info);
    /* the grid can also change under us: the keyboard has its own key */
    if (info->columns != columns || info->rows != rows) resize();
}
void con_keyboard(int visible)
{
    start();
    con_ioctl(IOCTL_KEYBOARD, &visible, sizeof(visible), 0, 0);
    resize();
}
void con_font(int height)
{
    start();
    con_ioctl(IOCTL_SET_FONT, &height, sizeof(height), 0, 0);
    resize();
}
void con_raw(const char *s)
{
    int n = 0;
    while (s[n]) n++;
    con_write(s, n);
}
void window(int l, int t, int r, int b)
{
    start();
    if (l < 1 || t < 1 || r > columns || b > rows || l > r || t > b) return;
    left = l - 1;
    top = t - 1;
    right = r - 1;
    bottom = b - 1;
    gotoxy(1, 1);
}
void gotoxy(int x, int y)
{
    start();
    if (x < 1 || y < 1 || left + x - 1 > right || top + y - 1 > bottom) return;
    cx = left + x - 1;
    cy = top + y - 1;
    place_cursor();
}
int wherex(void) { return cx - left + 1; }
int wherey(void) { return cy - top + 1; }
void textattr(int a) { start(); attribute = a & 255; }
void textcolor(int color) { start(); attribute = (attribute & 0xF0) | (color & 15); }
void textbackground(int color) { start(); attribute = (attribute & 0x0F) | ((color & 7) << 4); }
void _setcursortype(int type) { start(); cursor_on = type != _NOCURSOR; place_cursor(); }

static void blank_span(int x0, int x1, int y)
{
    int x;
    for (x = x0; x <= x1; x++) screen[y * MAX_COLUMNS + x] = (unsigned short)((attribute << 8) | ' ');
}
void clrscr(void)
{
    int y;
    start();
    for (y = top; y <= bottom; y++) blank_span(left, right, y);
    mark(left, top, right, bottom);
    commit();
    cx = left;
    cy = top;
    place_cursor();
}
void clreol(void)
{
    start();
    blank_span(cx, right, cy);
    mark(cx, cy, right, cy);
    commit();
}
static void line_feed(void)
{
    int x, y;
    if (cy < bottom) { cy++; return; }
    for (y = top; y < bottom; y++)
        for (x = left; x <= right; x++)
            screen[y * MAX_COLUMNS + x] = screen[(y + 1) * MAX_COLUMNS + x];
    blank_span(left, right, bottom);
    mark(left, top, right, bottom);
}
/* into the shadow; the caller commits */
static void emit(int c)
{
    if (c == '\r') cx = left;
    else if (c == '\n') line_feed();
    else if (c == '\b') { if (cx > left) cx--; }
    else {
        screen[cy * MAX_COLUMNS + cx] = (unsigned short)((attribute << 8) | (c & 255));
        mark(cx, cy, cx, cy);
        if (cx < right) cx++;
        else { cx = left; line_feed(); }
    }
}
int putch(int c)
{
    start();
    emit(c);
    commit();
    place_cursor();
    return c;
}
int cputs(const char *s)
{
    start();
    while (*s) emit((unsigned char)*s++);
    commit();
    place_cursor();
    return 0;
}
int puttext(int l, int t, int r, int b, void *source)
{
    unsigned short *from = (unsigned short *)source;
    int x, y;
    start();
    if (l < 1 || t < 1 || r > columns || b > rows || l > r || t > b) return 0;
    for (y = t - 1; y < b; y++)
        for (x = l - 1; x < r; x++) screen[y * MAX_COLUMNS + x] = *from++;
    mark(l - 1, t - 1, r - 1, b - 1);
    commit();
    return 1;
}
int gettext(int l, int t, int r, int b, void *destination)
{
    unsigned short *to = (unsigned short *)destination;
    int x, y;
    start();
    if (l < 1 || t < 1 || r > columns || b > rows || l > r || t > b) return 0;
    for (y = t - 1; y < b; y++)
        for (x = l - 1; x < r; x++) *to++ = screen[y * MAX_COLUMNS + x];
    return 1;
}
void con_event(struct con_event *event, int timeout_ms)
{
    start();
    if (have_waiting) {
        have_waiting = 0;
        event->type = waiting.type;
        event->key = waiting.key;
        event->x = waiting.x;
        event->y = waiting.y;
        return;
    }
    event->type = CON_NONE;
    con_ioctl(IOCTL_READ_EVENT, &timeout_ms, sizeof(timeout_ms), event, sizeof(struct con_event));
}
static int scan_code(int key)
{
    static const char alt_letters[26] = {
        30, 48, 46, 32, 18, 33, 34, 35, 23, 36, 37, 38, 50, 49, 24, 25, 16, 19, 31, 20, 22, 47, 17, 45, 21, 44
    };
    if (key >= NK_ALT) return alt_letters[(key - NK_ALT - 'a') & 31];
    if (key >= NK_F1 && key <= NK_F10) return 59 + key - NK_F1;
    if (key == NK_UP) return 72;
    if (key == NK_DOWN) return 80;
    if (key == NK_LEFT) return 75;
    if (key == NK_RIGHT) return 77;
    if (key == NK_HOME) return 71;
    if (key == NK_END) return 79;
    if (key == NK_PGUP) return 73;
    if (key == NK_PGDN) return 81;
    if (key == NK_DELETE) return 83;
    return 0;
}
int kbhit(void)
{
    if (pending >= 0) return 1;
    for (;;) {
        if (!have_waiting) {
            con_event(&waiting, 0);
            if (waiting.type == CON_NONE) return 0;
            have_waiting = 1;
        }
        if (waiting.type == CON_KEY && waiting.key != NK_RESIZE) return 1;
        have_waiting = 0;               /* pointer events are not keys */
    }
}
int getch(void)
{
    struct con_event e;
    int key;
    if (pending >= 0) {
        key = pending;
        pending = -1;
        return key;
    }
    do con_event(&e, -1); while (e.type != CON_KEY || e.key == NK_RESIZE);
    if (e.key == '\n') return '\r';
    if (e.key < 256) return e.key;
    pending = scan_code(e.key);
    return 0;
}
int getche(void)
{
    int c = getch();
    if (c >= 32) putch(c);
    return c;
}
void delay(int milliseconds) { con_sleep(milliseconds); }

/* ---- cprintf ---- */
static int number(unsigned int value, int base, int negative, int width, int zero)
{
    char text[36];
    int n = 0;
    int count = 0;
    do {
        text[n++] = "0123456789ABCDEF"[value % base];
        value /= base;
    } while (value);
    if (negative && zero) { emit('-'); count++; width--; }
    if (negative && !zero) text[n++] = '-';
    while (width > n) { emit(zero ? '0' : ' '); width--; count++; }
    while (n) { emit(text[--n]); count++; }
    return count;
}
/* called by cprintf with all of its arguments in one array */
int con_format(const con_arg *arguments)
{
    const char *f = (const char *)arguments[0];
    int next = 1;
    int count = 0;
    start();
    while (*f) {
        int width = 0;
        int zero = 0;
        char c = *f++;
        if (c != '%') {
            emit((unsigned char)c);
            count++;
            continue;
        }
        if (*f == '0') { zero = 1; f++; }
        while (*f >= '0' && *f <= '9') width = width * 10 + (*f++ - '0');
        c = *f ? *f++ : 0;
        if (c == 'd') {
            int v = (int)arguments[next++];
            count += number(v < 0 ? (unsigned int)(0 - v) : (unsigned int)v, 10, v < 0, width, zero);
        } else if (c == 'u') count += number((unsigned int)arguments[next++], 10, 0, width, zero);
        else if (c == 'x' || c == 'X') count += number((unsigned int)arguments[next++], 16, 0, width, zero);
        else if (c == 'c') { emit((int)arguments[next++] & 255); count++; }
        else if (c == 's') {
            const char *s = (const char *)arguments[next++];
            int n = 0;
            while (s[n]) n++;
            while (width > n) { emit(' '); width--; count++; }
            while (*s) { emit((unsigned char)*s++); count++; }
        } else { emit(c); count++; }
    }
    commit();
    place_cursor();
    return count;
}

/* ---- Borland extras ---- */
int cprintf_args(const con_arg *arguments) { return con_format(arguments); }
void textmode(int mode) { start(); }
void highvideo(void) { start(); attribute |= 8; }
void lowvideo(void) { start(); attribute &= ~8; }
void normvideo(void) { start(); attribute = 7; }
static void shift_lines(int from, int to, int count)
{
    static unsigned short row[200];
    int i;
    start();
    for (i = 0; i < count; i++) {
        int y = from < to ? from + count - 1 - i : from + i;
        int d = from < to ? to + count - 1 - i : to + i;
        gettext(left + 1, y + 1, right + 1, y + 1, row);
        puttext(left + 1, d + 1, right + 1, d + 1, row);
    }
}
void insline(void)
{
    start();
    if (cy < bottom)
        shift_lines(cy, cy + 1, bottom - cy);
    gotoxy(1, cy - top + 1);
    clreol();
}
void delline(void)
{
    int y = cy;
    start();
    if (cy < bottom)
        shift_lines(cy + 1, cy, bottom - cy);
    gotoxy(1, bottom - top + 1);
    clreol();
    gotoxy(1, y - top + 1);
}
char *cgets(char *buffer)
{
    int max = buffer[0] & 255;
    int n = 0;
    int c;
    for (;;) {
        c = getch();
        if (c == '\r' || c == '\n')
            break;
        if ((c == 8 || c == 127) && n) {
            n--;
            putch(8);
            putch(' ');
            putch(8);
        } else if (c >= 32 && c < 127 && n < max - 1) {
            buffer[2 + n++] = c;
            putch(c);
        }
    }
    buffer[1] = n;
    buffer[2 + n] = 0;
    return buffer + 2;
}
int bioskey(int cmd)
{
    int c;
    if (cmd)
        return kbhit();
    c = getch();
    if (c == 0)
        return getch() << 8;
    return c;
}
