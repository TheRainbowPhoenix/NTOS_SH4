/* tvdemo: a small text-mode desktop in the Turbo Vision manner, on conio.
 * Touch (or a terminal's mouse) works as the mouse: menus, buttons, close
 * boxes and dragging windows by their title bars. Everything also works from
 * the keyboard. Written in the C subset SH4CC accepts. */
#include <conio.h>

/* code page 437 */
enum {
    SHADE = 0xB0, BLOCK = 0xFE, EQUIV = 0xF0, LOWER = 0xDC, UPPER = 0xDF,
    H1 = 0xC4, V1 = 0xB3, TL1 = 0xDA, TR1 = 0xBF, BL1 = 0xC0, BR1 = 0xD9, LT1 = 0xC3, RT1 = 0xB4,
    H2 = 0xCD, V2 = 0xBA, TL2 = 0xC9, TR2 = 0xBB, BL2 = 0xC8, BR2 = 0xBC
};
enum {
    CMD_NONE, CMD_ABOUT, CMD_NOTE, CMD_ANSI, CMD_EXIT, CMD_CALC, CMD_ASCII, CMD_COLORS,
    CMD_CLOSE, CMD_NEXT, CMD_KEYBOARD, CMD_FONT12, CMD_FONT10, CMD_FONT8, CMD_HELP
};
enum { W_ABOUT, W_HELP, W_CALC, W_ASCII, W_COLORS, W_NOTE, W_COUNT };

struct window { int open, x, y, w, h; const char *title; };
struct item { const char *text; int command; };

static unsigned short frame[7500];
static int columns, rows, keyboard, has_pointer, font;
static struct window windows[W_COUNT];
static int order[W_COUNT];              /* back to front, open ones only */
static int shown;
static int menu = -1, choice;           /* open menu and highlighted item */
static int dragging = -1, drag_dx, drag_dy;
static int running = 1;

/* calculator */
static int accumulator, entry, entering, operation, failed;
/* ASCII table */
static int picked = 65;
/* note */
enum { NOTE_LINES = 8, NOTE_WIDTH = 30 };
static char note[NOTE_LINES][NOTE_WIDTH + 1];
static int note_x, note_y;

static const char *const titles[5] = { "", "File", "Window", "Options", "Help" };
static const struct item system_menu[] = { { "About...", CMD_ABOUT }, { 0, 0 } };
static const struct item file_menu[] = {
    { "New note", CMD_NOTE }, { "ANSI colour test", CMD_ANSI }, { "Exit      Alt-X", CMD_EXIT }, { 0, 0 } };
static const struct item window_menu[] = {
    { "Calculator", CMD_CALC }, { "ASCII table", CMD_ASCII }, { "Colour table", CMD_COLORS },
    { "Next        F6", CMD_NEXT }, { "Close      Esc", CMD_CLOSE }, { 0, 0 } };
static const struct item options_menu[] = {
    { "Keyboard on/off", CMD_KEYBOARD }, { "Font 8x12", CMD_FONT12 }, { "Font 8x10", CMD_FONT10 },
    { "Font 8x8", CMD_FONT8 }, { 0, 0 } };
static const struct item help_menu[] = { { "Keys...    F1", CMD_HELP }, { "About...", CMD_ABOUT }, { 0, 0 } };

static const struct item *menu_items(int m)
{
    if (m == 0) return system_menu;
    if (m == 1) return file_menu;
    if (m == 2) return window_menu;
    if (m == 3) return options_menu;
    return help_menu;
}
static int length(const char *s)
{
    int n = 0;
    while (s[n]) n++;
    return n;
}
static int item_count(int m)
{
    const struct item *i = menu_items(m);
    int n = 0;
    while (i[n].text) n++;
    return n;
}
/* ---- drawing into the frame ---- */
static void put(int x, int y, int c, int a)
{
    if (x >= 0 && x < columns && y >= 0 && y < rows)
        frame[y * columns + x] = (unsigned short)((a << 8) | (c & 255));
}
static void text(int x, int y, const char *s, int a)
{
    while (*s) put(x++, y, (unsigned char)*s++, a);
}
static void fill(int x, int y, int w, int h, int c, int a)
{
    int i, j;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++) put(x + i, y + j, c, a);
}
/* darkens what is already there: the shadow under a window or menu */
static void dim(int x, int y)
{
    if (x >= 0 && x < columns && y >= 0 && y < rows)
        frame[y * columns + x] = (unsigned short)((frame[y * columns + x] & 0xFF) | 0x0800);
}
static void shadow(int x, int y, int w, int h)
{
    int i;
    for (i = 1; i <= h; i++) { dim(x + w, y + i); dim(x + w + 1, y + i); }
    for (i = 2; i < w; i++) dim(x + i, y + h);
}
static void box(int x, int y, int w, int h, int a, int twice)
{
    int i;
    fill(x, y, w, h, ' ', a);
    for (i = 1; i < w - 1; i++) {
        put(x + i, y, twice ? H2 : H1, a);
        put(x + i, y + h - 1, twice ? H2 : H1, a);
    }
    for (i = 1; i < h - 1; i++) {
        put(x, y + i, twice ? V2 : V1, a);
        put(x + w - 1, y + i, twice ? V2 : V1, a);
    }
    put(x, y, twice ? TL2 : TL1, a);
    put(x + w - 1, y, twice ? TR2 : TR1, a);
    put(x, y + h - 1, twice ? BL2 : BL1, a);
    put(x + w - 1, y + h - 1, twice ? BR2 : BR1, a);
}
/* a green push button with its half-block shadow; under: the dialog colour */
static void button(int x, int y, int w, const char *label, int under)
{
    int i;
    int background = under & 0xF0;
    fill(x, y, w, 1, ' ', 0x20);
    text(x + (w - length(label)) / 2, y, label, 0x2F);
    put(x + w, y, LOWER, background);
    for (i = 1; i <= w; i++) put(x + i, y + 1, UPPER, background);
}
static void number_text(char *out, int value)
{
    char digits[12];
    unsigned int v = value < 0 ? (unsigned int)(0 - value) : (unsigned int)value;
    int n = 0;
    do { digits[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    if (value < 0) digits[n++] = '-';
    while (n) *out++ = digits[--n];
    *out = 0;
}

/* ---- window contents ---- */
static const char calculator_keys[] = "789/456*123-0C=+";

static void draw_calculator(struct window *w)
{
    char shown_value[14];
    int i;
    if (failed) { shown_value[0] = 'E'; shown_value[1] = 'r'; shown_value[2] = 'r'; shown_value[3] = 0; }
    else number_text(shown_value, entering ? entry : accumulator);
    fill(w->x + 2, w->y + 1, w->w - 4, 1, ' ', 0x0A);
    text(w->x + w->w - 3 - length(shown_value), w->y + 1, shown_value, 0x0A);
    for (i = 0; i < 16; i++) {
        char label[2];
        label[0] = calculator_keys[i];
        label[1] = 0;
        button(w->x + 2 + (i % 4) * 5, w->y + 3 + (i / 4) * 2, 3, label, 0x70);
    }
}
static void draw_ascii(struct window *w)
{
    int i;
    char code[12];
    for (i = 0; i < 256; i++) {
        int x = w->x + 2 + (i % 32), y = w->y + 2 + (i / 32);
        put(x, y, i, i == picked ? 0x2F : 0x1E);
    }
    text(w->x + 2, w->y + 11, "Char:   Decimal:     Hex:", 0x1F);
    put(w->x + 8, w->y + 11, picked, 0x1E);
    number_text(code, picked);
    text(w->x + 19, w->y + 11, code, 0x1E);
    put(w->x + 28, w->y + 11, "0123456789ABCDEF"[picked >> 4], 0x1E);
    put(w->x + 29, w->y + 11, "0123456789ABCDEF"[picked & 15], 0x1E);
}
static void draw_colors(struct window *w)
{
    int f, b;
    for (b = 0; b < 16; b++)
        for (f = 0; f < 16; f++) {
            int a = (b << 4) | f;
            put(w->x + 2 + f * 2, w->y + 1 + b, "0123456789ABCDEF"[b], a);
            put(w->x + 3 + f * 2, w->y + 1 + b, "0123456789ABCDEF"[f], a);
        }
}
static void draw_note(struct window *w)
{
    int i;
    for (i = 0; i < NOTE_LINES; i++) text(w->x + 2, w->y + 1 + i, note[i], 0x1E);
}
static const char *const about_lines[] = {
    "Neptune text-mode desktop", "", "conio.h and the VGA fonts,", "code page 437 line drawing.",
    "Tap menus, buttons and", "close boxes; drag titles.", 0 };
static const char *const help_lines[] = {
    "F10       menu bar", "Alt+F W O H  menus", "F6        next window", "Esc       close",
    "F1        this help", "Alt+X     leave", "Calculator: digits + - * /", "Enter or = for the result", 0 };

static void draw_message(struct window *w, const char *const *lines)
{
    int i;
    for (i = 0; lines[i]; i++) text(w->x + (w->w - length(lines[i])) / 2, w->y + 2 + i, lines[i], 0x70);
    button(w->x + w->w / 2 - 4, w->y + w->h - 3, 8, "OK", 0x70);
}
static int attribute_of(int id)
{
    return id == W_ASCII || id == W_NOTE || id == W_COLORS ? 0x1F : 0x70;
}
static void draw_window(int id, int active)
{
    struct window *w = &windows[id];
    int a = attribute_of(id);
    int edge = active ? (a == 0x1F ? 0x1F : 0x7F) : (a == 0x1F ? 0x17 : 0x78);
    int i;
    shadow(w->x, w->y, w->w, w->h);
    fill(w->x, w->y, w->w, w->h, ' ', a);
    box(w->x, w->y, w->w, w->h, edge, active);
    fill(w->x + 1, w->y + 1, w->w - 2, w->h - 2, ' ', a);
    i = w->x + (w->w - length(w->title)) / 2;
    put(i - 1, w->y, ' ', edge);
    text(i, w->y, w->title, edge);
    put(i + length(w->title), w->y, ' ', edge);
    if (active) {
        put(w->x + 2, w->y, '[', edge);
        put(w->x + 3, w->y, BLOCK, (edge & 0xF0) | 0x0A);
        put(w->x + 4, w->y, ']', edge);
    }
    if (id == W_CALC) draw_calculator(w);
    else if (id == W_ASCII) draw_ascii(w);
    else if (id == W_COLORS) draw_colors(w);
    else if (id == W_NOTE) draw_note(w);
    else if (id == W_ABOUT) draw_message(w, about_lines);
    else draw_message(w, help_lines);
}
static int menu_x(int m)
{
    int x = 1, i;
    for (i = 0; i < m; i++) x += (i ? length(titles[i]) : 1) + 2;
    return x;
}
static int menu_width(int m)
{
    const struct item *i = menu_items(m);
    int n, widest = 8;
    for (n = 0; i[n].text; n++)
        if (length(i[n].text) > widest) widest = length(i[n].text);
    return widest + 4;
}
static int menu_left(int m)
{
    int x = menu_x(m) - 1;
    if (x + menu_width(m) + 2 > columns) x = columns - menu_width(m) - 2;
    return x < 0 ? 0 : x;
}
static void draw_menu_bar(void)
{
    int m;
    fill(0, 0, columns, 1, ' ', 0x70);
    for (m = 0; m < 5; m++) {
        int x = menu_x(m);
        int a = m == menu ? 0x20 : 0x70;
        put(x - 1, 0, ' ', a);
        if (!m) {
            put(x, 0, EQUIV, a);
            put(x + 1, 0, ' ', a);
        } else {
            text(x, 0, titles[m], a);
            put(x, 0, titles[m][0], (a & 0xF0) | 0x04);    /* the hot key */
            put(x + length(titles[m]), 0, ' ', a);
        }
    }
    if (menu >= 0) {
        const struct item *i = menu_items(menu);
        int x = menu_left(menu), w = menu_width(menu), h = item_count(menu) + 2, n;
        shadow(x, 1, w, h);
        box(x, 1, w, h, 0x70, 0);
        for (n = 0; i[n].text; n++) {
            int a = n == choice ? 0x20 : 0x70;
            fill(x + 1, 2 + n, w - 2, 1, ' ', a);
            text(x + 2, 2 + n, i[n].text, a);
            put(x + 2, 2 + n, i[n].text[0], (a & 0xF0) | 0x04);
        }
    }
}
/* the status line's hot spots: column ranges */
enum { S_HELP = 1, S_MENU = 9, S_EXIT = 18, S_KEYS = 29 };

static void status_item(int x, const char *hot, const char *label)
{
    text(x, rows - 1, hot, 0x74);
    text(x + length(hot), rows - 1, label, 0x70);
}
static void draw_status(void)
{
    fill(0, rows - 1, columns, 1, ' ', 0x70);
    status_item(S_HELP, "F1", " Help");
    status_item(S_MENU, "F10", " Menu");
    status_item(S_EXIT, "Alt-X", " Exit");
    status_item(S_KEYS, "Kbd", keyboard ? " off" : " on");
}
static void draw(void)
{
    int i;
    fill(0, 1, columns, rows - 2, SHADE, 0x71);
    for (i = 0; i < shown; i++) draw_window(order[i], i == shown - 1);
    draw_menu_bar();
    draw_status();
    puttext(1, 1, columns, rows, frame);
    if (shown && menu < 0 && order[shown - 1] == W_NOTE &&
        windows[W_NOTE].x + 2 + note_x < columns && windows[W_NOTE].y + 1 + note_y < rows - 1) {
        gotoxy(windows[W_NOTE].x + 3 + note_x, windows[W_NOTE].y + 2 + note_y);
        _setcursortype(_NORMALCURSOR);
    } else _setcursortype(_NOCURSOR);
}

/* ---- window management ---- */
static void keep_inside(struct window *w)
{
    if (w->x > columns - 6) w->x = columns - 6;
    if (w->x < 6 - w->w) w->x = 6 - w->w;
    if (w->y > rows - 2) w->y = rows - 2;
    if (w->y < 1) w->y = 1;
}
static void lower_from_order(int id)
{
    int i, j = 0;
    for (i = 0; i < shown; i++)
        if (order[i] != id) order[j++] = order[i];
    shown = j;
}
static void open_window(int id)
{
    struct window *w = &windows[id];
    if (!w->open) {
        w->open = 1;
        w->x = (columns - w->w) / 2;
        w->y = (rows - w->h) / 2;
        if (id == W_NOTE || id == W_CALC) { w->x = w->x > 2 ? w->x - 1 : w->x; w->y = w->y > 2 ? w->y - 1 : w->y; }
        if (w->x < 0) w->x = 0;
        keep_inside(w);
    }
    lower_from_order(id);
    order[shown++] = id;
}
static void close_window(int id)
{
    windows[id].open = 0;
    lower_from_order(id);
}
static void next_window(void)
{
    int top, i;
    if (shown < 2) return;
    top = order[shown - 1];
    for (i = shown - 1; i > 0; i--) order[i] = order[i - 1];
    order[0] = top;
}

/* ---- applications ---- */
static void calculate(void)
{
    if (!operation) accumulator = entering ? entry : accumulator;
    else if (entering) {
        if (operation == '+') accumulator += entry;
        else if (operation == '-') accumulator -= entry;
        else if (operation == '*') accumulator *= entry;
        else if (!entry) failed = 1;
        else {
            int negative = (accumulator < 0) != (entry < 0);
            unsigned int a = accumulator < 0 ? (unsigned int)(0 - accumulator) : (unsigned int)accumulator;
            unsigned int b = entry < 0 ? (unsigned int)(0 - entry) : (unsigned int)entry;
            accumulator = (int)(a / b);
            if (negative) accumulator = 0 - accumulator;
        }
    }
    entering = 0;
}
static void calculator_key(int c)
{
    if (c >= '0' && c <= '9') {
        if (!entering) { entry = 0; entering = 1; }
        if (entry < 100000000) entry = entry * 10 + (c - '0');
        failed = 0;
    } else if (c == '+' || c == '-' || c == '*' || c == '/') {
        calculate();
        operation = c;
    } else if (c == '=' || c == '\n') {
        calculate();
        operation = 0;
    } else if (c == 'c' || c == 'C') {
        accumulator = 0;
        entry = 0;
        entering = 0;
        operation = 0;
        failed = 0;
    }
}
static void note_key(int c)
{
    int n = length(note[note_y]), i;
    if (c >= 32 && c < 127) {
        if (n < NOTE_WIDTH && note_x <= n) {
            for (i = n; i >= note_x; i--) note[note_y][i + 1] = note[note_y][i];
            note[note_y][note_x++] = (char)c;
        }
    } else if (c == 8) {
        if (note_x) {
            for (i = note_x - 1; i < n; i++) note[note_y][i] = note[note_y][i + 1];
            note_x--;
        } else if (note_y) {
            note_y--;
            note_x = length(note[note_y]);
        }
    } else if (c == '\n') {
        if (note_y < NOTE_LINES - 1) note_y++;
        note_x = 0;
    } else if (c == NK_LEFT && note_x) note_x--;
    else if (c == NK_RIGHT && note_x < n) note_x++;
    else if (c == NK_UP && note_y) note_y--;
    else if (c == NK_DOWN && note_y < NOTE_LINES - 1) note_y++;
    else if (c == NK_HOME) note_x = 0;
    else if (c == NK_END) note_x = n;
    if (note_x > length(note[note_y])) note_x = length(note[note_y]);
}

/* leaves the desktop for the plain stream console */
static void ansi_test(void)
{
    struct con_event e;
    int i, j;
    char code[12];
    _setcursortype(_NOCURSOR);
    con_raw("\x1b[0m\x1b[2J\x1b[H");
    con_raw("\x1b[1;37;44m ANSI colour test \x1b[0m\n\n");
    for (j = 0; j < 4; j++) {
        static const int bases[4] = { 30, 90, 40, 100 };
        static const char *const names[4] = { "text   ", "bright ", "back   ", "br.back" };
        con_raw(names[j]);
        con_raw(" ");
        for (i = 0; i < 8; i++) {
            con_raw("\x1b[");
            number_text(code, bases[j] + i);
            con_raw(code);
            con_raw("m");
            number_text(code, i);
            con_raw(j < 2 ? "\xDB\xDB " : "   ");
            con_raw("\x1b[0m");
        }
        con_raw("\n");
    }
    con_raw("\n\x1b[7mreverse\x1b[27m \x1b[1;33mbold yellow\x1b[0m \x1b[36mcyan\x1b[0m\n");
    con_raw("\x1b[32m\xC9\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xBB\n");
    con_raw("\xBA \x1b[97mcp437 box\x1b[32m  \xBA\n");
    con_raw("\xC8\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xBC\x1b[0m\n");
    con_raw("\x1b[s\x1b[15;5Hrow 15, column 5\x1b[u");
    con_raw("\nTap or press a key to return.");
    do con_event(&e, -1); while (e.type != CON_KEY && e.type != CON_DOWN);
    con_raw("\x1b[0m\x1b[2J\x1b[H");
    clrscr();
}
static void resized(void)
{
    struct con_info info;
    int i;
    con_getinfo(&info);
    columns = info.columns;
    rows = info.rows;
    keyboard = info.keyboard_visible;
    font = info.font_height;
    has_pointer = info.has_pointer;
    for (i = 0; i < W_COUNT; i++)
        if (windows[i].open) keep_inside(&windows[i]);
    clrscr();
}
static void command(int id)
{
    menu = -1;
    if (id == CMD_ABOUT) open_window(W_ABOUT);
    else if (id == CMD_HELP) open_window(W_HELP);
    else if (id == CMD_NOTE) open_window(W_NOTE);
    else if (id == CMD_CALC) open_window(W_CALC);
    else if (id == CMD_ASCII) open_window(W_ASCII);
    else if (id == CMD_COLORS) open_window(W_COLORS);
    else if (id == CMD_NEXT) next_window();
    else if (id == CMD_CLOSE) { if (shown) close_window(order[shown - 1]); }
    else if (id == CMD_ANSI) ansi_test();
    else if (id == CMD_KEYBOARD) { con_keyboard(!keyboard); resized(); }
    else if (id == CMD_FONT12) { con_font(12); resized(); }
    else if (id == CMD_FONT10) { con_font(10); resized(); }
    else if (id == CMD_FONT8) { con_font(8); resized(); }
    else if (id == CMD_EXIT) running = 0;
}
static void open_menu(int m)
{
    menu = m;
    choice = 0;
}

/* ---- input ---- */
static void key(int c)
{
    int top = shown ? order[shown - 1] : -1;
    if (c == NK_RESIZE) {
        resized();
        return;
    }
    if (c >= NK_ALT) {
        int letter = c - NK_ALT;
        if (letter == 'x') running = 0;
        else if (letter == 'f') open_menu(1);
        else if (letter == 'w') open_menu(2);
        else if (letter == 'o') open_menu(3);
        else if (letter == 'h') open_menu(4);
        return;
    }
    if (menu >= 0) {
        int n = item_count(menu);
        if (c == 27 || c == NK_F10) menu = -1;
        else if (c == NK_LEFT) open_menu((menu + 4) % 5);
        else if (c == NK_RIGHT) open_menu((menu + 1) % 5);
        else if (c == NK_UP) choice = (choice + n - 1) % n;
        else if (c == NK_DOWN) choice = (choice + 1) % n;
        else if (c == '\n') command(menu_items(menu)[choice].command);
        else if (c < 256) {
            int i;
            for (i = 0; i < n; i++)
                if ((menu_items(menu)[i].text[0] | 32) == (c | 32)) { command(menu_items(menu)[i].command); break; }
        }
        return;
    }
    if (c == NK_F10) open_menu(1);
    else if (c == NK_F1) command(CMD_HELP);
    else if (c == NK_F1 + 5) next_window();
    else if (c == 27) command(CMD_CLOSE);
    else if (top == W_CALC) calculator_key(c);
    else if (top == W_NOTE) note_key(c);
    else if (top == W_ASCII) {
        if (c == NK_LEFT) picked = (picked + 255) & 255;
        else if (c == NK_RIGHT) picked = (picked + 1) & 255;
        else if (c == NK_UP) picked = (picked + 224) & 255;
        else if (c == NK_DOWN) picked = (picked + 32) & 255;
        else if (c >= 32 && c < 127) picked = c;
    } else if ((top == W_ABOUT || top == W_HELP) && c == '\n') close_window(top);
}
static int inside(struct window *w, int x, int y)
{
    return x >= w->x && x < w->x + w->w && y >= w->y && y < w->y + w->h;
}
static void click_window(int id, int x, int y)
{
    struct window *w = &windows[id];
    int rx = x - w->x, ry = y - w->y;
    if (!ry) {
        if (rx >= 2 && rx <= 4) close_window(id);
        else {
            dragging = id;
            drag_dx = rx;
            drag_dy = 0;
        }
        return;
    }
    if (id == W_CALC) {
        int column = (rx - 2) / 5, row = (ry - 3) / 2;
        if (rx >= 2 && column < 4 && ry >= 3 && row < 4) calculator_key(calculator_keys[row * 4 + column]);
    } else if (id == W_ASCII) {
        if (rx >= 2 && rx < 34 && ry >= 2 && ry < 10) picked = (ry - 2) * 32 + rx - 2;
    } else if (id == W_NOTE) {
        if (ry >= 1 && ry <= NOTE_LINES && rx >= 2) {
            note_y = ry - 1;
            note_x = rx - 2;
            if (note_x > length(note[note_y])) note_x = length(note[note_y]);
        }
    } else if (id == W_ABOUT || id == W_HELP) {
        if (ry >= w->h - 3 && ry <= w->h - 2 && rx >= w->w / 2 - 5 && rx <= w->w / 2 + 5) close_window(id);
    }
}
static void click(int x, int y)
{
    int i;
    if (menu >= 0) {
        int left = menu_left(menu), n = y - 2;
        if (y >= 2 && n < item_count(menu) && x > left && x < left + menu_width(menu) - 1) {
            command(menu_items(menu)[n].command);
            return;
        }
        menu = -1;
        if (y) return;                  /* a click elsewhere only closes it */
    }
    if (!y) {
        for (i = 4; i >= 0; i--)
            if (x >= menu_x(i) - 1) {
                if (x <= menu_x(i) + (i ? length(titles[i]) : 1)) open_menu(i);
                return;
            }
        return;
    }
    if (y == rows - 1) {
        if (x >= S_KEYS - 1) command(CMD_KEYBOARD);
        else if (x >= S_EXIT) command(CMD_EXIT);
        else if (x >= S_MENU) open_menu(1);
        else command(CMD_HELP);
        return;
    }
    for (i = shown - 1; i >= 0; i--) {
        int id = order[i];
        if (!inside(&windows[id], x, y)) continue;
        if (i != shown - 1) {
            lower_from_order(id);
            order[shown++] = id;
        }
        click_window(id, x, y);
        return;
    }
}
static void pointer(int type, int x, int y)
{
    if (type == CON_DOWN) click(x, y);
    else if (type == CON_DRAG) {
        if (dragging >= 0) {
            windows[dragging].x = x - drag_dx;
            windows[dragging].y = y - drag_dy;
            keep_inside(&windows[dragging]);
        } else if (menu >= 0 && y >= 2 && y - 2 < item_count(menu)) choice = y - 2;
    } else dragging = -1;
}
static void define(int id, int w, int h, const char *title)
{
    windows[id].w = w;
    windows[id].h = h;
    windows[id].title = title;
}
int main(void)
{
    struct con_event e;
    struct con_info info;
    int had_keyboard, had_font;

    con_getinfo(&info);
    had_keyboard = info.keyboard_visible;
    had_font = info.font_height;
    define(W_ABOUT, 32, 13, "About");
    define(W_HELP, 32, 15, "Keys");
    define(W_CALC, 24, 12, "Calculator");
    define(W_ASCII, 36, 13, "ASCII table");
    define(W_COLORS, 36, 18, "Colours");
    define(W_NOTE, 34, 10, "Note");
    resized();
    /* ask a terminal on the serial line for mouse reports; others ignore it */
    con_raw("\x1b[?1000h\x1b[?1002h\x1b[?1006h");
    open_window(W_ABOUT);
    draw();
    while (running) {
        con_event(&e, -1);
        if (e.type == CON_KEY) key(e.key);
        else if (e.type != CON_NONE) pointer(e.type, e.x, e.y);
        if (running) draw();
    }
    con_raw("\x1b[?1006l\x1b[?1002l\x1b[?1000l");
    if (font != had_font) con_font(had_font);
    if (keyboard != had_keyboard) con_keyboard(had_keyboard);
    con_raw("\x1b[0m");
    textattr(info.attribute);
    clrscr();
    _setcursortype(_NORMALCURSOR);
    return 0;
}
