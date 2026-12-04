/* TC.C: a Turbo C-style editor and build shell for Neptune OS.
 *
 * Menus (File Edit Search Run Compile Help), a blue editor window, a message window for compiler
 * errors and a key-hint line.  Compile and Make run SH4CC.EXE and SHLINK.EXE; Run starts the
 * program on the same console and returns here.  Everything works with the keyboard (F-keys,
 * arrows, Alt+letter), and by touch: tap a menu, an item, an error line or a spot in the text.
 *
 * Written in the C subset SH4CC compiles, so TC.EXE is built by the toolchain it drives.
 * Keys: F10 menu, F2 save, F3 open, F9 make, F8 run, F6 messages, Ctrl-Y / F4 delete line.
 * Without F-keys: Ctrl-W menu, Ctrl-S save, Ctrl-O open, Ctrl-B make, Ctrl-R run, Ctrl-X quit. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <conio.h>
#include <process.h>
#include <dir.h>

#define MAXW 100
#define MAXH 64
#define TEXT_MAX 60000
#define MSG_MAX 40
#define MSG_LEN 76
#define NAME_MAX 80
#define CLIP_MAX 4096
#define NM 7             /* menus */
#define A_KW 0x1F
#define A_STR 0x1A
#define A_NUM 0x1B
#define A_COM 0x13
#define A_PRE 0x1D
#define A_SEL 0x70
#define LATTR_MAX 400

/* colors, Turbo C 2.0 style */
#define A_MENU 0x70      /* black on light gray */
#define A_MENUSEL 0x20   /* black on green */
#define A_MENUKEY 0x74   /* red hot-key letter */
#define A_FRAME 0x17     /* white on blue */
#define A_TEXT 0x1E      /* yellow on blue */
#define A_STATUS 0x70
#define A_BOX 0x70
#define A_BOXIN 0x0F
#define A_MSG 0x3F       /* white on cyan */
#define A_MSGSEL 0x2F
#define A_ERR 0x4F

static int W = 80, H = 25;
static unsigned short scr[MAXW * MAXH];
static unsigned short saved[MAXW * MAXH];

static char text[TEXT_MAX];
static int len;
static int cur;           /* offset of the cursor */
static int top;           /* offset of the first visible line */
static int left;          /* first visible column */
static int want;          /* column the cursor wants while moving vertically */
static int dirty;
static char path[NAME_MAX];
static char work[NAME_MAX];     /* folder used for the diagnostics files */
static char clip[CLIP_MAX];
static int cliplen;
static char search[40];
static int cliplines;     /* the clip holds whole lines */
static int sel_on;        /* selecting (the OSK Select key) */
static int sel_from = -1; /* the other end of the selection */
static int syntax_on = 1;

static char msg[MSG_MAX][MSG_LEN];
static int msg_count;
static int msg_sel;
static int msg_line[MSG_MAX];
static int msg_focus;
static int msg_rows;       /* height of the message window, 0 = hidden */

static int menu_open = -1;
static int menu_item;
static int quit;

/* ---- screen helpers ---- */
static void put(int x, int y, int ch, int attr)
{
    if (x < 0 || y < 0 || x >= W || y >= H)
        return;
    scr[y * MAXW + x] = (attr << 8) | (ch & 255);
}
static void str(int x, int y, char *s, int attr)
{
    while (*s) {
        put(x++, y, *s, attr);
        s++;
    }
}
static void strn(int x, int y, char *s, int maxw, int attr)
{
    while (*s && maxw-- > 0) {
        put(x++, y, *s, attr);
        s++;
    }
}
/* word-wraps s to width columns and appends the pieces to wrapped[]; first is the indent of later pieces */
#define WRAP_MAX 10
static char wrapped[WRAP_MAX][80];
static int wrapped_n;
static void wrap_add(char *s, int width, int indent)
{
    int first = 1;
    if (width > 78) width = 78;
    if (width < 8) width = 8;
    while (*s && wrapped_n < WRAP_MAX) {
        int w = first ? width : width - indent;
        int total = strlen(s);
        int cut = total <= w ? total : w;
        int k, o = 0;
        if (cut < total) {
            k = cut;
            while (k > w / 2 && s[k] != ' ') k--;
            if (s[k] == ' ' && k > w / 2) cut = k;
        }
        if (!first)
            while (o < indent) wrapped[wrapped_n][o++] = ' ';
        for (k = 0; k < cut; k++) wrapped[wrapped_n][o++] = s[k];
        wrapped[wrapped_n][o] = 0;
        wrapped_n++;
        s += cut;
        while (*s == ' ') s++;
        first = 0;
    }
}
static void fill(int x, int y, int w, int h, int ch, int attr)
{
    int i, j;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
            put(x + i, y + j, ch, attr);
}
static void box(int x, int y, int w, int h, int attr, char *title)
{
    int i;
    fill(x, y, w, h, ' ', attr);
    for (i = 1; i < w - 1; i++) {
        put(x + i, y, 205, attr);
        put(x + i, y + h - 1, 205, attr);
    }
    for (i = 1; i < h - 1; i++) {
        put(x, y + i, 186, attr);
        put(x + w - 1, y + i, 186, attr);
    }
    put(x, y, 201, attr);
    put(x + w - 1, y, 187, attr);
    put(x, y + h - 1, 200, attr);
    put(x + w - 1, y + h - 1, 188, attr);
    if (title && title[0]) {
        put(x + 2, y, ' ', attr);
        str(x + 3, y, title, attr);
        put(x + 3 + strlen(title), y, ' ', attr);
    }
}
static void flush(void)
{
    int y, x;
    static unsigned short row[MAXW * MAXH];
    /* scr has stride MAXW; puttext wants W-wide rows */
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++)
            row[y * W + x] = scr[y * MAXW + x];
    puttext(1, 1, W, H, row);
}
static void show_cursor(int x, int y)
{
    gotoxy(x + 1, y + 1);
}

/* ---- text buffer ---- */
static int line_start(int off)
{
    while (off > 0 && text[off - 1] != '\n')
        off--;
    return off;
}
static int line_end(int off)
{
    while (off < len && text[off] != '\n')
        off++;
    return off;
}
static int column_of(int off)
{
    int s = line_start(off);
    int col = 0;
    while (s < off) {
        if (text[s] == '\t')
            col = (col + 8) & ~7;
        else
            col++;
        s++;
    }
    return col;
}
static int offset_at_column(int s, int col)
{
    int c = 0;
    int e = line_end(s);
    while (s < e) {
        int w = text[s] == '\t' ? ((c + 8) & ~7) - c : 1;
        if (c + w > col)
            break;
        c += w;
        s++;
    }
    return s;
}
static int line_number(int off)
{
    int n = 1;
    int i;
    for (i = 0; i < off && i < len; i++)
        if (text[i] == '\n')
            n++;
    return n;
}
static int offset_of_line(int n)
{
    int i = 0;
    while (n > 1 && i < len) {
        if (text[i] == '\n')
            n--;
        i++;
    }
    return i;
}
static int insert(int at, char *s, int n)
{
    int i;
    if (len + n >= TEXT_MAX)
        return 0;
    for (i = len - 1; i >= at; i--)
        text[i + n] = text[i];
    for (i = 0; i < n; i++)
        text[at + i] = s[i];
    len += n;
    dirty = 1;
    return 1;
}
static void remove_range(int at, int n)
{
    int i;
    if (at < 0 || at + n > len)
        return;
    for (i = at; i + n < len; i++)
        text[i] = text[i + n];
    len -= n;
    dirty = 1;
}
static int edit_rows(void)
{
    return H - 2 - msg_rows - 2;      /* menu, status, frame top and bottom */
}
static int edit_cols(void)
{
    return W - 2;
}
static void scroll_to_cursor(void)
{
    int rows = edit_rows();
    int col = column_of(cur);
    int s;
    int n = 0;
    if (rows < 1)
        rows = 1;
    if (cur < top)
        top = line_start(cur);
    /* count lines from top to the cursor line */
    s = top;
    while (s < line_start(cur)) {
        s = line_end(s) + 1;
        n++;
    }
    while (n >= rows) {
        top = line_end(top) + 1;
        n--;
    }
    if (col < left)
        left = col;
    if (col >= left + edit_cols())
        left = col - edit_cols() + 1;
}

/* ---- file names and messages ---- */
static void base_name(char *dst)
{
    int i, s = 0, n = 0;
    for (i = 0; path[i]; i++)
        if (path[i] == '\\' || path[i] == '/' || path[i] == ':')
            s = i + 1;
    for (i = s; path[i] && path[i] != '.' && n < 12; i++)
        dst[n++] = path[i];
    dst[n] = 0;
}
static void with_ext(char *dst, char *ext)
{
    int i, last = -1;
    strcpy(dst, path);
    for (i = 0; dst[i]; i++) {
        if (dst[i] == '\\' || dst[i] == '/')
            last = -1;
        else if (dst[i] == '.')
            last = i;
    }
    if (last >= 0)
        dst[last] = 0;
    strcat(dst, ext);
}
static void add_message(char *s, int line)
{
    int i, width = W - 4;
    if (width > MSG_LEN - 1) width = MSG_LEN - 1;
    wrapped_n = 0;
    wrap_add(s, width, 2);
    for (i = 0; i < wrapped_n && msg_count < MSG_MAX; i++) {
        strcpy(msg[msg_count], wrapped[i]);
        msg_line[msg_count] = i == 0 ? line : 0;
        msg_count++;
    }
}
static int msg_height(void)
{
    int r = (H - 6) / 3;
    return r < 3 ? 3 : r > 7 ? 7 : r;
}
static void clear_messages(void)
{
    msg_count = 0;
    msg_sel = 0;
}

/* ---- drawing ---- */
static char *menu_names[NM] = { "File", "Edit", "Search", "Run", "Compile", "Options", "Help" };
static int menu_x[NM];
/* item text, command */
enum { C_NONE, C_NEW, C_OPEN, C_SAVE, C_SAVEAS, C_QUIT, C_DELLINE, C_COPYLINE, C_PASTE, C_FIND, C_AGAIN,
       C_GOTO, C_RUN, C_COMPILE, C_MAKE, C_LINK, C_MESSAGES, C_ABOUT, C_KEYS, C_SELALL, C_COPYSEL, C_CUT,
       C_PASTESEL, C_SYNTAX, C_CLOSEMSG };
static char *file_items[6] = { "New", "Open...      F3", "Save         F2", "Save as...", "Quit        Alt-X", 0 };
static int file_cmd[6] = { C_NEW, C_OPEN, C_SAVE, C_SAVEAS, C_QUIT, 0 };
static char *edit_items[8] = { "Delete line  ^Y", "Copy line", "Paste line", "Select all", "Copy", "Cut", "Paste", 0 };
static int edit_cmd[8] = { C_DELLINE, C_COPYLINE, C_PASTE, C_SELALL, C_COPYSEL, C_CUT, C_PASTESEL, 0 };
static char *search_items[4] = { "Find...      F7", "Search again", "Go to line...", 0 };
static int search_cmd[4] = { C_FIND, C_AGAIN, C_GOTO, 0 };
static char *run_items[2] = { "Run           F8", 0 };
static int run_cmd[2] = { C_RUN, 0 };
static char *compile_items[5] = { "Compile to OBJ", "Make EXE       F9", "Link", "Messages       F6", 0 };
static int compile_cmd[5] = { C_COMPILE, C_MAKE, C_LINK, C_MESSAGES, 0 };
static char *option_items[4] = { "Syntax colour", "Messages       F6", "Close messages", 0 };
static int option_cmd[4] = { C_SYNTAX, C_MESSAGES, C_CLOSEMSG, 0 };
static char *help_items[3] = { "About", "Keys", 0 };
static int help_cmd[3] = { C_ABOUT, C_KEYS, 0 };

static char **items_of(int m)
{
    if (m == 0) return file_items;
    if (m == 1) return edit_items;
    if (m == 2) return search_items;
    if (m == 3) return run_items;
    if (m == 4) return compile_items;
    if (m == 5) return option_items;
    return help_items;
}
static int *cmds_of(int m)
{
    if (m == 0) return file_cmd;
    if (m == 1) return edit_cmd;
    if (m == 2) return search_cmd;
    if (m == 3) return run_cmd;
    if (m == 4) return compile_cmd;
    if (m == 5) return option_cmd;
    return help_cmd;
}
static int count_items(int m)
{
    char **it = items_of(m);
    int n = 0;
    while (it[n])
        n++;
    return n;
}
static int menu_width(int m)
{
    char **it = items_of(m);
    int i, w = 0;
    for (i = 0; it[i]; i++)
        if ((int)strlen(it[i]) > w)
            w = strlen(it[i]);
    return w + 4;
}

static int menu_first, menu_last;     /* the menus on screen: menu_first..menu_last */
/* positions for the visible part of the bar; "<" and ">" mark that more menus are hidden */
static void layout_menu(void)
{
    int m, x;
    if (menu_open >= 0 && menu_open < menu_first)
        menu_first = menu_open;
    for (;;) {
        x = menu_first > 0 ? 3 : 1;
        for (m = 0; m < NM; m++)
            menu_x[m] = -100;
        menu_last = menu_first - 1;
        for (m = menu_first; m < NM; m++) {
            int w = strlen(menu_names[m]) + 2;
            int room = m == NM - 1 ? W : W - 2;       /* keep the last column for ">" unless this is the last menu */
            if (x + w - 1 > room && m > menu_first)
                break;
            menu_x[m] = x;
            menu_last = m;
            x += w;
        }
        if (menu_open > menu_last && menu_first < menu_open)
            menu_first++;
        else
            break;
    }
}
static void draw_menu_bar(void)
{
    int m;
    layout_menu();
    fill(0, 0, W, 1, ' ', A_MENU);
    for (m = menu_first; m <= menu_last; m++) {
        int x = menu_x[m];
        if (m == menu_open) {
            fill(x - 1, 0, strlen(menu_names[m]) + 2, 1, ' ', A_MENUSEL);
            str(x, 0, menu_names[m], A_MENUSEL);
        } else {
            put(x, 0, menu_names[m][0], A_MENUKEY);
            str(x + 1, 0, menu_names[m] + 1, A_MENU);
        }
    }
    if (menu_first > 0)
        put(0, 0, '<', A_MENUKEY);
    if (menu_last < NM - 1)
        put(W - 1, 0, '>', A_MENUKEY);
}
static void draw_dropdown(void)
{
    char **it;
    int i, n, w, x;
    if (menu_open < 0 || menu_item < 0)
        return;
    it = items_of(menu_open);
    n = count_items(menu_open);
    w = menu_width(menu_open);
    x = menu_x[menu_open] - 1;
    if (x + w > W)
        x = W - w;
    box(x, 1, w, n + 2, A_BOX, 0);
    for (i = 0; i < n; i++) {
        int a = i == menu_item ? A_MENUSEL : A_BOX;
        fill(x + 1, 2 + i, w - 2, 1, ' ', a);
        strn(x + 2, 2 + i, it[i], w - 3, a);
    }
}
static void draw_status(char *extra)
{
    fill(0, H - 1, W, 1, ' ', A_STATUS);
    if (extra && extra[0])
        str(1, H - 1, extra, A_STATUS);
    else if (W >= 60)
        str(1, H - 1, "F2 Save  F3 Open  F6 Msgs  F8 Run  F9 Make  F10 Menu", A_STATUS);
    else
        str(1, H - 1, "F2 Save F8 Run F9 Make F10 Menu", A_STATUS);
}
static char *keywords[] = { "auto", "break", "case", "char", "const", "continue", "default", "do", "double", "else",
    "enum", "extern", "float", "for", "goto", "if", "int", "long", "register", "return", "short", "signed",
    "sizeof", "static", "struct", "switch", "typedef", "union", "unsigned", "void", "volatile", "while", 0 };
static unsigned char lattr[LATTR_MAX];
static int is_idc(int c)
{
    return c == '_' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}
static int is_kw(char *p, int n)
{
    int i;
    for (i = 0; keywords[i]; i++)
        if ((int)strlen(keywords[i]) == n && strncmp(keywords[i], p, n) == 0)
            return 1;
    return 0;
}
static void setat(int k, int a)
{
    if (k >= 0 && k < LATTR_MAX)
        lattr[k] = a;
}
/* colours text[s..e) into lattr; in_c says the line starts inside a comment; returns that state at its end */
static int colour_line(int s, int e, int in_c)
{
    int i = s, k, q, pre = 0, first = 1, start;
    for (k = 0; k < LATTR_MAX && k < e - s; k++)
        lattr[k] = A_TEXT;
    while (i < e) {
        int c = text[i];
        k = i - s;
        if (in_c) {
            setat(k, A_COM);
            if (c == '*' && i + 1 < e && text[i + 1] == '/') {
                setat(k + 1, A_COM);
                i++;
                in_c = 0;
            }
            i++;
            continue;
        }
        if (c == '/' && i + 1 < e && text[i + 1] == '*') {
            setat(k, A_COM);
            setat(k + 1, A_COM);
            i += 2;
            in_c = 1;
            first = 0;
            continue;
        }
        if (c == '/' && i + 1 < e && text[i + 1] == '/') {
            while (i < e) {
                setat(i - s, A_COM);
                i++;
            }
            break;
        }
        if (c == '"' || c == '\'') {
            q = c;
            setat(k, A_STR);
            i++;
            while (i < e) {
                setat(i - s, A_STR);
                if (text[i] == '\\' && i + 1 < e) {
                    setat(i + 1 - s, A_STR);
                    i += 2;
                    continue;
                }
                if (text[i] == q) {
                    i++;
                    break;
                }
                i++;
            }
            first = 0;
            continue;
        }
        if (c == '#' && first)
            pre = 1;
        if (c != ' ' && c != '\t')
            first = 0;
        if (pre) {
            setat(k, A_PRE);
            i++;
            continue;
        }
        if (c >= '0' && c <= '9') {
            while (i < e && (is_idc(text[i]) || text[i] == '.')) {
                setat(i - s, A_NUM);
                i++;
            }
            continue;
        }
        if (is_idc(c)) {
            start = i;
            while (i < e && is_idc(text[i]))
                i++;
            if (is_kw(text + start, i - start))
                for (q = start; q < i; q++)
                    setat(q - s, A_KW);
            continue;
        }
        i++;
    }
    return in_c;
}
/* are we inside a block comment at the start of the line at offset upto? */
static int comment_state(int upto)
{
    int s = 0, e, in_c = 0;
    while (s < upto && s <= len) {
        e = line_end(s);
        in_c = colour_line(s, e, in_c);
        s = e + 1;
    }
    return in_c;
}
static void selection(int *a, int *b)
{
    if (sel_from < 0 || sel_from == cur) {
        *a = *b = -1;
        return;
    }
    *a = sel_from < cur ? sel_from : cur;
    *b = sel_from < cur ? cur : sel_from;
}
static void draw_editor(void)
{
    int rows = edit_rows();
    int cols = edit_cols();
    int y, x, s, e, c, i, in_c = 0, sa, sb, a;
    char title[NAME_MAX + 8];
    char pos[24];
    int h = rows + 2;
    box(0, 1, W, h, A_FRAME, 0);
    strcpy(title, path[0] ? path : "NONAME00.C");
    if (dirty)
        strcat(title, " *");
    put(W / 2 - 1 - (int)strlen(title) / 2, 1, ' ', A_FRAME);
    str(W / 2 - (int)strlen(title) / 2, 1, title, A_FRAME);
    put(W / 2 + (int)strlen(title) - (int)strlen(title) / 2, 1, ' ', A_FRAME);
    s = top;
    selection(&sa, &sb);
    if (syntax_on)
        in_c = comment_state(top);
    for (y = 0; y < rows; y++) {
        e = line_end(s);
        c = 0;
        if (syntax_on)
            in_c = colour_line(s, e, in_c);
        for (i = s; i < e && c < left + cols; i++) {
            int ch = text[i];
            a = syntax_on && i - s < LATTR_MAX ? lattr[i - s] : A_TEXT;
            if (i >= sa && i < sb)
                a = A_SEL;
            if (ch == '\t') {
                int next = (c + 8) & ~7;
                while (c < next) {
                    if (c >= left)
                        put(1 + c - left, 2 + y, ' ', a);
                    c++;
                }
            } else {
                if (c >= left)
                    put(1 + c - left, 2 + y, ch, a);
                c++;
            }
        }
        for (x = 0; x < cols; x++)
            if ((scr[(2 + y) * MAXW + 1 + x] & 255) == 0)
                put(1 + x, 2 + y, ' ', A_TEXT);
        if (e >= len)
            s = len + 1;
        else
            s = e + 1;
        if (s > len + 1)
            s = len + 1;
    }
    /* line:col at the bottom-left of the frame, like Turbo C */
    {
        int line = line_number(cur);
        int col = column_of(cur) + 1;
        i = 0;
        pos[i++] = ' ';
        sprintf(pos + 1, "%d:%d ", line, col);
        str(2, 1 + h - 1, pos, A_FRAME);
    }
}
static void draw_messages(void)
{
    int rows, y0, i, first;
    if (!msg_rows)
        return;
    y0 = H - 1 - msg_rows;
    box(0, y0, W, msg_rows, A_MSG, "Message");
    rows = msg_rows - 2;
    first = 0;
    if (msg_sel >= rows)
        first = msg_sel - rows + 1;
    for (i = 0; i < rows && first + i < msg_count; i++) {
        int a = first + i == msg_sel && msg_focus ? A_MSGSEL : A_MSG;
        fill(1, y0 + 1 + i, W - 2, 1, ' ', a);
        strn(1, y0 + 1 + i, msg[first + i], W - 2, a);
    }
}
static int cursor_screen_x, cursor_screen_y;
static char status_text[80];
static void redraw(void)
{
    int row;
    scroll_to_cursor();
    fill(0, 0, W, H, ' ', A_TEXT);
    draw_editor();
    draw_messages();
    draw_menu_bar();
    draw_status(status_text);
    draw_dropdown();
    flush();
    row = 0;
    {
        int rows = edit_rows();
        int s = top, n = 0;
        while (s < line_start(cur) && n < rows) {
            s = line_end(s) + 1;
            n++;
        }
        row = n;
    }
    cursor_screen_x = 1 + column_of(cur) - left;
    cursor_screen_y = 2 + row;
    if (!msg_focus && menu_open < 0)
        show_cursor(cursor_screen_x, cursor_screen_y);
    else
        show_cursor(W - 1, 0);
}

/* ---- input ---- */
static void wait_event(struct con_event *ev)
{
    for (;;) {
        con_event(ev, -1);
        if (ev->type == CON_KEY || ev->type == CON_DOWN)
            return;
        if (ev->key == NK_RESIZE) {
            return;
        }
    }
}
static void refresh_size(void)
{
    struct con_info info;
    con_getinfo(&info);
    W = info.columns;
    H = info.rows;
    if (W > MAXW) W = MAXW;
    if (H > MAXH) H = MAXH;
    if (W < 32) W = 32;
    if (H < 12) H = 12;
}
/* a modal one-line input box; returns 1 for Enter, 0 for Esc */
static int input_box(char *title, char *buffer, int cap)
{
    int n = strlen(buffer);
    int w = W - 8 > 60 ? 60 : W - 8;
    int x = (W - w) / 2;
    int y = H / 3;
    struct con_event ev;
    for (;;) {
        int shown = n > w - 4 ? n - (w - 4) : 0;
        int i;
        box(x, y, w, 5, A_BOX, title);
        fill(x + 2, y + 2, w - 4, 1, ' ', A_BOXIN);
        for (i = 0; i < w - 4 && buffer[shown + i]; i++)
            put(x + 2 + i, y + 2, buffer[shown + i], A_BOXIN);
        flush();
        show_cursor(x + 2 + n - shown, y + 2);
        wait_event(&ev);
        if (ev.type == CON_DOWN)
            continue;
        if (ev.key == 13 || ev.key == 10)
            return 1;
        if (ev.key == 27)
            return 0;
        if ((ev.key == 8 || ev.key == 127) && n > 0)
            buffer[--n] = 0;
        else if (ev.key >= 32 && ev.key < 127 && n < cap - 1) {
            buffer[n++] = ev.key;
            buffer[n] = 0;
        } else if (ev.key == NK_RESIZE) {
            refresh_size();
            return 0;
        }
    }
}
static void message_box(char *title, char *line1, char *line2)
{
    int w = W - 6 > 56 ? 56 : W - 6;
    int x = (W - w) / 2;
    int y = H / 3;
    int i;
    struct con_event ev;
    redraw();
    wrapped_n = 0;
    wrap_add(line1, w - 4, 0);
    if (line2)
        wrap_add(line2, w - 4, 0);
    if (y + wrapped_n + 4 > H - 1)
        y = H - 1 - wrapped_n - 4;
    if (y < 1)
        y = 1;
    box(x, y, w, wrapped_n + 4, A_BOX, title);
    for (i = 0; i < wrapped_n; i++)
        strn(x + 2, y + 1 + i, wrapped[i], w - 4, A_BOX);
    strn(x + w / 2 - 6, y + wrapped_n + 2, "[ Press a key ]", w - 2, A_MENUSEL);
    flush();
    wait_event(&ev);
}
static int ask_yes_no(char *title, char *question)
{
    int w = W - 6 > 50 ? 50 : W - 6;
    int x = (W - w) / 2;
    int y = H / 3;
    int i;
    struct con_event ev;
    redraw();
    wrapped_n = 0;
    wrap_add(question, w - 4, 0);
    box(x, y, w, wrapped_n + 4, A_BOX, title);
    for (i = 0; i < wrapped_n; i++)
        strn(x + 2, y + 1 + i, wrapped[i], w - 4, A_BOX);
    strn(x + 2, y + wrapped_n + 2, "Y yes  N no  Esc cancel", w - 4, A_BOX);
    flush();
    for (;;) {
        wait_event(&ev);
        if (ev.type != CON_KEY)
            continue;
        if (ev.key == 'y' || ev.key == 'Y')
            return 1;
        if (ev.key == 'n' || ev.key == 'N')
            return 0;
        if (ev.key == 27)
            return -1;
    }
}

/* ---- files ---- */
static int has_wild(char *s)
{
    for (; *s; s++)
        if (*s == '*' || *s == '?')
            return 1;
    return 0;
}
/* a small file browser: folders first, ".." to go up; returns the full name of the chosen file in out (1) or 0 */
#define BR_MAX 160
static char br_name[BR_MAX][14];
static char br_dir[BR_MAX];
static int browse_files(char *out)
{
    char dir[NAME_MAX];
    int count, sel = 0, i, pass, rows, first, w, x, y, n;
    struct ffblk f;
    struct con_event ev;
    if (!getcwd(dir, NAME_MAX))
        strcpy(dir, "\\");
    for (;;) {
        count = 0;
        n = strlen(dir);
        if (n > 3 || (n == 3 && dir[1] != ':') || (n == 2 && dir[1] != ':')) {
            strcpy(br_name[count], "..");
            br_dir[count++] = 1;
        }
        for (pass = 0; pass < 2; pass++) {
            int done = findfirst("*", &f, FA_DIREC);
            while (!done && count < BR_MAX) {
                int is_dir = (f.ff_attrib & FA_DIREC) != 0;
                if (is_dir == (pass == 0) && strcmp(f.ff_name, ".") != 0 && strcmp(f.ff_name, "..") != 0) {
                    strncpy(br_name[count], f.ff_name, 13);
                    br_name[count][13] = 0;
                    br_dir[count++] = is_dir;
                }
                done = findnext(&f);
            }
        }
        if (sel >= count)
            sel = 0;
        for (;;) {
            rows = H - 7 > 16 ? 16 : H - 7;
            if (rows < 3)
                rows = 3;
            w = W - 4 > 36 ? 36 : W - 4;
            x = (W - w) / 2;
            y = 2;
            first = sel >= rows ? sel - rows + 1 : 0;
            redraw();
            box(x, y, w, rows + 2, A_BOX, "Open file");
            fill(x + 1, y + rows + 1, w - 2, 1, 205, A_BOX);
            strn(x + 2, y + rows + 1, n > w - 6 ? dir + n - (w - 6) : dir, w - 4, A_BOX);
            for (i = 0; i < rows && first + i < count; i++) {
                char label[20];
                int a = first + i == sel ? A_MENUSEL : A_BOX;
                if (br_dir[first + i])
                    sprintf(label, "[%s]", br_name[first + i]);
                else
                    strcpy(label, br_name[first + i]);
                fill(x + 1, y + 1 + i, w - 2, 1, ' ', a);
                strn(x + 2, y + 1 + i, label, w - 4, a);
            }
            if (!count)
                strn(x + 2, y + 1, "(empty)", w - 4, A_BOX);
            flush();
            wait_event(&ev);
            if (ev.type == CON_DOWN) {
                if (ev.x >= x + 1 && ev.x < x + w - 1 && ev.y >= y + 1 && ev.y < y + 1 + rows &&
                    first + ev.y - y - 1 < count) {
                    sel = first + ev.y - y - 1;
                    ev.key = 13;
                } else
                    return 0;
            }
            if (ev.key == NK_UP && sel > 0)
                sel--;
            else if (ev.key == NK_DOWN && sel < count - 1)
                sel++;
            else if (ev.key == NK_PGUP)
                sel = sel > rows ? sel - rows : 0;
            else if (ev.key == NK_PGDN)
                sel = sel + rows < count ? sel + rows : count - 1;
            else if (ev.key == NK_HOME)
                sel = 0;
            else if (ev.key == NK_END)
                sel = count ? count - 1 : 0;
            else if (ev.key == 8 || ev.key == NK_LEFT) {
                chdir("..");
                getcwd(dir, NAME_MAX);
                sel = 0;
                break;
            } else if ((ev.key == 13 || ev.key == 10 || ev.key == NK_RIGHT) && count) {
                if (br_dir[sel]) {
                    chdir(br_name[sel]);
                    getcwd(dir, NAME_MAX);
                    sel = 0;
                    break;
                }
                if (ev.key == NK_RIGHT)
                    continue;
                strcpy(out, dir);
                if (dir[strlen(dir) - 1] != '\\')
                    strcat(out, "\\");
                strcat(out, br_name[sel]);
                return 1;
            } else if (ev.key == 27 || ev.key == NK_MENU || ev.key == NK_MAIN)
                return 0;
            else if (ev.key == NK_RESIZE) {
                refresh_size();
                return 0;
            }
        }
    }
}
static int load_file(char *name)
{
    FILE *f = fopen(name, "rb");
    int n = 0, c;
    if (!f)
        return 0;
    len = 0;
    while (n < TEXT_MAX - 1 && (c = fgetc(f)) != EOF) {
        if (c == '\r')
            continue;
        if (c == 26)
            break;
        text[n++] = c;
    }
    fclose(f);
    len = n;
    cur = 0;
    top = 0;
    left = 0;
    want = 0;
    dirty = 0;
    strcpy(path, name);
    return 1;
}
static int save_file(char *name)
{
    FILE *f = fopen(name, "wb");
    if (!f)
        return 0;
    if (len && fwrite(text, 1, len, f) != (size_t)len) {
        fclose(f);
        return 0;
    }
    fclose(f);
    strcpy(path, name);
    dirty = 0;
    return 1;
}
static int save_as(void)
{
    char name[NAME_MAX];
    strcpy(name, path[0] ? path : "NONAME00.C");
    if (!input_box("Save file as", name, NAME_MAX))
        return 0;
    if (!save_file(name)) {
        message_box("Save", "Cannot write the file.", name);
        return 0;
    }
    return 1;
}
static int save_current(void)
{
    if (!path[0])
        return save_as();
    if (!save_file(path)) {
        message_box("Save", "Cannot write the file.", path);
        return 0;
    }
    return 1;
}
static int confirm_discard(void)
{
    int r;
    if (!dirty)
        return 1;
    r = ask_yes_no("Source modified", "Save the changes first?");
    if (r < 0)
        return 0;
    if (r)
        return save_current();
    return 1;
}
static void new_file(void)
{
    if (!confirm_discard())
        return;
    len = 0;
    cur = top = left = want = 0;
    dirty = 0;
    path[0] = 0;
    clear_messages();
    msg_rows = 0;
}
static void open_file(void)
{
    char name[NAME_MAX];
    if (!confirm_discard())
        return;
    if (!browse_files(name))
        return;
    if (!load_file(name))
        message_box("Open", "Cannot read the file.", name);
    else {
        clear_messages();
        msg_rows = 0;
    }
}

/* ---- editing commands ---- */
static void move_vertical(int delta)
{
    int s = line_start(cur);
    int col = want;
    if (delta < 0) {
        while (delta < 0) {
            if (s == 0)
                break;
            s = line_start(s - 1);
            delta++;
        }
    } else {
        while (delta > 0) {
            int e = line_end(s);
            if (e >= len)
                break;
            s = e + 1;
            delta--;
        }
    }
    cur = offset_at_column(s, col);
}
static void type_char(int ch)
{
    char one[1];
    one[0] = ch;
    if (insert(cur, one, 1))
        cur++;
    want = column_of(cur);
}
static void type_newline(void)
{
    char indent[64];
    int s = line_start(cur);
    int n = 0;
    /* copy the leading white space of the current line (auto-indent) */
    while (s + n < cur && (text[s + n] == ' ' || text[s + n] == '\t') && n < 60) {
        indent[n] = text[s + n];
        n++;
    }
    if (cur > 0 && text[cur - 1] == '{' && n < 56) {
        indent[n++] = ' ';
        indent[n++] = ' ';
        indent[n++] = ' ';
        indent[n++] = ' ';
    }
    type_char('\n');
    if (insert(cur, indent, n))
        cur += n;
    want = column_of(cur);
}
static void delete_line(void)
{
    int s = line_start(cur);
    int e = line_end(cur);
    int n = e - s + 1;
    if (e >= len)
        n = e - s;
    if (n > CLIP_MAX - 1)
        n = CLIP_MAX - 1;
    memcpy(clip, text + s, n);
    cliplen = n;
    cliplines = 1;
    if (e >= len && s > 0) {
        remove_range(s - 1, e - s + 1);
        cur = line_start(s - 1);
    } else {
        remove_range(s, e - s + (e < len ? 1 : 0));
        cur = s;
    }
    want = column_of(cur);
}
static void copy_line(void)
{
    int s = line_start(cur);
    int e = line_end(cur);
    int n = e - s;
    if (n > CLIP_MAX - 2)
        n = CLIP_MAX - 2;
    memcpy(clip, text + s, n);
    clip[n++] = '\n';
    cliplen = n;
    cliplines = 1;
}
static void paste(void)
{
    int s = line_start(cur);
    if (!cliplen)
        return;
    if (insert(s, clip, cliplen))
        cur = s + cliplen;
    if (clip[cliplen - 1] != '\n')
        type_char('\n');
    want = column_of(cur);
}
static void end_selection(void)
{
    sel_on = 0;
    sel_from = -1;
}
/* removes the selected text (if any); 1 when there was something */
static int delete_selection(void)
{
    int a, b;
    selection(&a, &b);
    end_selection();
    if (a < 0)
        return 0;
    remove_range(a, b - a);
    cur = a;
    want = column_of(cur);
    return 1;
}
static void copy_selection(int cut)
{
    int a, b, n;
    selection(&a, &b);
    if (a < 0)
        return;
    n = b - a;
    if (n > CLIP_MAX - 1)
        n = CLIP_MAX - 1;
    memcpy(clip, text + a, n);
    cliplen = n;
    cliplines = 0;
    if (cut)
        delete_selection();
    else
        end_selection();
}
static void paste_text(void)
{
    if (!cliplen)
        return;
    delete_selection();
    if (cliplines) {
        paste();
        return;
    }
    if (insert(cur, clip, cliplen))
        cur += cliplen;
    want = column_of(cur);
}
static void select_all(void)
{
    sel_from = 0;
    cur = len;
    sel_on = 1;
    want = column_of(cur);
}
static void find_text(int again)
{
    int i, n;
    if (!again || !search[0]) {
        if (!input_box("Find", search, sizeof(search)))
            return;
    }
    n = strlen(search);
    if (!n)
        return;
    for (i = cur + 1; i + n <= len; i++)
        if (text[i] == search[0] && !memcmp(text + i, search, n)) {
            cur = i;
            want = column_of(cur);
            return;
        }
    for (i = 0; i < cur && i + n <= len; i++)
        if (text[i] == search[0] && !memcmp(text + i, search, n)) {
            cur = i;
            want = column_of(cur);
            return;
        }
    strcpy(status_text, "Search string not found");
}
static void goto_line(int line)
{
    if (line < 1)
        line = 1;
    cur = offset_of_line(line);
    top = line_start(cur);
    want = column_of(cur);
}
static void goto_line_dialog(void)
{
    char num[12];
    num[0] = 0;
    if (input_box("Go to line", num, sizeof(num)))
        goto_line(atoi(num));
}

/* ---- the compiler and linker ---- */
static int tool_status;      /* what the last tool returned: -1 means it could not even start (memory, disk, file name) */
static void read_diagnostics(char *file, char *tool)
{
    FILE *f = fopen(file, "rb");
    char line[MSG_LEN + 40];
    int n, c;
    if (!f) {
        char why[MSG_LEN];
        sprintf(why, "%s ended with %d and wrote no diagnostics%s", tool, tool_status,
                tool_status < 0 ? " (could not start: out of memory or disk space?)" : "");
        add_message(why, 0);
        return;
    }
    n = 0;
    for (;;) {
        c = fgetc(f);
        if (c == EOF || c == '\n') {
            line[n] = 0;
            if (n) {
                char *p = strstr(line, tool);
                int ln = 0;
                char *q;
                if (!p)
                    p = line;
                q = strchr(p, ':');
                /* "sh4cc: file.c:12: message" or "shlink: message" */
                if (q) {
                    char *r = strchr(q + 1, ':');
                    if (r) {
                        char *d = r - 1;
                        while (d > q && *d >= '0' && *d <= '9')
                            d--;
                        if (d < r - 1 && *d == ':')
                            ln = atoi(d + 1);
                    }
                }
                add_message(p, ln);
            }
            n = 0;
            if (c == EOF)
                break;
        } else if (c != '\r' && n < (int)sizeof(line) - 1)
            line[n++] = c;
    }
    fclose(f);
}
static int run_tool(char *exe, char **argv)
{
    int status;
    status = spawnv(P_WAIT, exe, argv);
    return status;
}
/* The kernel keeps 127 characters of a command line, so the arguments go through a response file (@name):
 * long paths (and the extra resource object) used to be cut off in the middle, and the tool failed before it
 * could even open its diagnostics file. */
static int run_rsp(char *exe, char *name, char *first, char **w, int n)
{
    char rsp[NAME_MAX + 16], at[NAME_MAX + 20];
    char *argv[4];
    FILE *f;
    int i;
    strcpy(rsp, work);
    strcat(rsp, "TCTOOL.RSP");
    f = fopen(rsp, "wb");
    if (!f)
        return -1;
    for (i = 0; i < n; i++) {
        fputc('"', f);
        fputs(w[i], f);
        fputs("\"\n", f);
    }
    fclose(f);
    sprintf(at, "@%s", rsp);
    i = 0;
    argv[i++] = name;
    if (first)
        argv[i++] = first;
    argv[i++] = at;
    argv[i] = 0;
    i = run_tool(exe, argv);
    remove(rsp);
    return i;
}
/* resource file names: 8.3, first six letters of the program name then RC (WINHELLO -> WINHERC.C) */
static void rc_name(char *dst, char *ext)
{
    int i, base = 0, dot = -1;
    strcpy(dst, path);
    for (i = 0; dst[i]; i++) {
        if (dst[i] == '\\' || dst[i] == '/') { base = i + 1; dot = -1; }
        else if (dst[i] == '.') dot = i;
    }
    if (dot < 0) dot = i;
    if (dot - base > 6) dot = base + 6;
    dst[dot] = 0;
    strcat(dst, "RC");
    strcat(dst, ext);
}
static int compile_resources(char *obj, int *have)
{
    char rcsrc[NAME_MAX], rcc[NAME_MAX];
    char *a[6];
    FILE *f;
    int status;
    *have = 0;
    with_ext(rcsrc, ".RC");
    f = fopen(rcsrc, "rb");
    if (!f)
        return 0;
    fclose(f);
    rc_name(rcc, ".C");
    rc_name(obj, ".OBJ");
    a[0] = "rc"; a[1] = rcsrc; a[2] = "-o"; a[3] = rcc; a[4] = 0;
    status = spawnv(P_WAIT, "\\TC\\BIN\\RC.EXE", a);
    if (status != 0)
        return status;
    a[0] = "sh4cc"; a[1] = rcc; a[2] = "-o"; a[3] = obj; a[4] = 0;
    status = spawnv(P_WAIT, "\\TC\\BIN\\SH4CC.EXE", a);
    if (status == 0)
        *have = 1;
    return status;
}
static int compile_source(void)
{
    char obj[NAME_MAX];
    char err[NAME_MAX + 16];
    char *argv[10];
    int status;
    if (!path[0] || dirty)
        if (!save_current())
            return 0;
    with_ext(obj, ".OBJ");
    strcpy(err, work);
    strcat(err, "TCERR.TXT");
    clear_messages();
    msg_rows = 0;
    sprintf(status_text, "Compiling %s ...", path);
    redraw();
    argv[0] = path;
    argv[1] = "-o";
    argv[2] = obj;
    argv[3] = "-E";
    argv[4] = err;
    remove(err);
    status = run_rsp("\\TC\\BIN\\SH4CC.EXE", "sh4cc", 0, argv, 5);
    tool_status = status;
    if (status == 0) {
        char robj[NAME_MAX];
        int have;
        status = compile_resources(robj, &have);
        tool_status = status;
    }
    status_text[0] = 0;
    if (status != 0) {
        add_message("Compile failed:", 0);
        read_diagnostics(err, "sh4cc");
        msg_rows = msg_height();
        msg_focus = 1;
        msg_sel = msg_count > 1 ? 1 : 0;
        return 0;
    }
    add_message("Compile: no errors.", 0);
    strcpy(status_text, "Compile: no errors.");
    return 1;
}
/* A program that defines WinMain is a GUI program: it links the Windows runtime (WINRT.RSP), which brings
 * the _main shim that calls WinMain; everything else links the console runtime. */
static int source_is_gui(char *file)
{
    char line[200];
    FILE *f = fopen(file, "r");
    int gui = 0;
    if (!f)
        return 0;
    while (!gui && fgets(line, sizeof line, f))
        if (strstr(line, "WinMain") || strstr(line, "windows.h"))
            gui = 1;
    fclose(f);
    return gui;
}
static int link_program(void)
{
    char obj[NAME_MAX], exe[NAME_MAX];
    char err[NAME_MAX + 16];
    char *argv[12];
    char robj[NAME_MAX];
    int status, n, have;
    FILE *rf;
    with_ext(obj, ".OBJ");
    with_ext(exe, ".EXE");
    with_ext(robj, ".RC");
    rf = fopen(robj, "rb");
    have = rf != 0;
    if (rf) fclose(rf);
    rc_name(robj, ".OBJ");
    strcpy(err, work);
    strcat(err, "TCERR.TXT");
    sprintf(status_text, "Linking %s ...", exe);
    redraw();
    argv[0] = "-o";
    argv[1] = exe;
    argv[2] = obj;
    n = 3;
    if (have) argv[n++] = robj;
    argv[n++] = "-E";
    argv[n++] = err;
    remove(err);
    status = run_rsp("\\TC\\BIN\\SHLINK.EXE", "shlink", source_is_gui(path) ? "@\\TC\\LIB\\WINRT.RSP" : "@\\TC\\LIB\\NTRT.RSP", argv, n);
    tool_status = status;
    status_text[0] = 0;
    if (status != 0) {
        add_message("Link failed:", 0);
        read_diagnostics(err, "shlink");
        msg_rows = msg_height();
        msg_focus = 1;
        return 0;
    }
    add_message("Link: success.", 0);
    strcpy(status_text, "Link: success.");
    return 1;
}
static void do_make(void)
{
    if (compile_source())
        link_program();
}
static void do_run(void)
{
    char exe[NAME_MAX];
    char *argv[2];
    int status;
    struct con_info info;
    if (!compile_source())
        return;
    if (!link_program())
        return;
    with_ext(exe, ".EXE");
    gettext(1, 1, W, H, saved);
    textattr(7);
    clrscr();
    gotoxy(1, 1);
    argv[0] = exe;
    argv[1] = 0;
    status = spawnv(P_WAIT, exe, argv);
    cprintf("\r\n\r\n[ %s finished, exit code %d. Press a key. ]", exe, status);
    getch();
    con_getinfo(&info);
    puttext(1, 1, W, H, saved);
    {
        char text_line[MSG_LEN];
        sprintf(text_line, "Ran %s: exit code %d", exe, status);
        add_message(text_line, 0);
    }
}

/* ---- command dispatch ---- */
static void show_about(void)
{
    message_box("About", "Neptune TC  -  Turbo C-style editor", "SH4CC + SHLINK on Neptune OS");
}
static void show_keys(void)
{
    message_box("Keys", "F2 save F3 open F7 find F8 run F9 make F6 messages F10 menu ^Y delete line.",
                "Device keys: Menu = menu bar, Settings = Options, Main = back to the editor, Resize = messages on/off, Swap = editor/messages, Rotate = search again, Esc = close.");
}
static void command(int c)
{
    status_text[0] = 0;
    switch (c) {
    case C_NEW: new_file(); break;
    case C_OPEN: open_file(); break;
    case C_SAVE: save_current(); break;
    case C_SAVEAS: save_as(); break;
    case C_QUIT:
        if (confirm_discard())
            quit = 1;
        break;
    case C_DELLINE: delete_line(); break;
    case C_COPYLINE: copy_line(); break;
    case C_PASTE: delete_selection(); paste(); break;
    case C_FIND: find_text(0); break;
    case C_AGAIN: find_text(1); break;
    case C_GOTO: goto_line_dialog(); break;
    case C_RUN: do_run(); break;
    case C_COMPILE: compile_source(); break;
    case C_MAKE: do_make(); break;
    case C_LINK:
        if (compile_source())
            link_program();
        break;
    case C_MESSAGES:
        if (msg_rows)
            msg_rows = 0;
        else if (msg_count)
            msg_rows = msg_height();
        else
            strcpy(status_text, "No messages.");
        msg_focus = msg_rows ? 1 : 0;
        break;
    case C_CLOSEMSG: msg_rows = 0; msg_focus = 0; break;
    case C_SYNTAX: syntax_on = !syntax_on; break;
    case C_SELALL: select_all(); break;
    case C_COPYSEL: copy_selection(0); break;
    case C_CUT: copy_selection(1); break;
    case C_PASTESEL: paste_text(); break;
    case C_ABOUT: show_about(); break;
    case C_KEYS: show_keys(); break;
    }
}

/* ---- the main loop ---- */
static void goto_message(void)
{
    if (msg_sel >= 0 && msg_sel < msg_count && msg_line[msg_sel] > 0) {
        goto_line(msg_line[msg_sel]);
        msg_focus = 0;
    }
}
static void handle_menu_key(int key)
{
    int n = count_items(menu_open);
    if (key == 27 || key == NK_MENU || key == NK_MAIN) {
        menu_open = -1;
    } else if (key == NK_LEFT) {
        menu_open = (menu_open + NM - 1) % NM;
        if (menu_item > 0) menu_item = 0;
    } else if (key == NK_RIGHT) {
        menu_open = (menu_open + 1) % NM;
        if (menu_item > 0) menu_item = 0;
    } else if (key == NK_UP) {
        if (menu_item >= 0) menu_item--;          /* up from the first item goes back to the menu bar */
    } else if (key == NK_DOWN) {
        menu_item = menu_item < 0 ? 0 : (menu_item + 1) % n;
    } else if (key == 13 || key == 10) {
        if (menu_item < 0) menu_item = 0;
        else {
            int c = cmds_of(menu_open)[menu_item];
            menu_open = -1;
            command(c);
        }
    } else if (key == NK_SETTINGS) {
        menu_open = 5;
        menu_item = 0;
    }
}
static void handle_pointer(int x, int y)
{
    int m;
    if (menu_open >= 0) {
        int w = menu_width(menu_open);
        int n = count_items(menu_open);
        int dx = menu_x[menu_open] - 1;
        if (dx + w > W)
            dx = W - w;
        if (menu_item >= 0 && y >= 2 && y < 2 + n && x >= dx && x < dx + w) {
            int c = cmds_of(menu_open)[y - 2];
            menu_open = -1;
            command(c);
            return;
        }
        menu_open = -1;
        if (y != 0)
            return;
    }
    if (y == 0) {
        if (x == 0 && menu_first > 0) { menu_first--; return; }
        if (x == W - 1 && menu_last < NM - 1) { menu_first++; return; }
        for (m = menu_last; m >= menu_first; m--)
            if (x >= menu_x[m] - 1) {
                menu_open = m;
                menu_item = 0;
                return;
            }
        return;
    }
    if (y == H - 1) {
        menu_open = 0;
        menu_item = 0;
        return;
    }
    if (msg_rows && y >= H - 1 - msg_rows) {
        int first = 0;
        int rows = msg_rows - 2;
        int row = y - (H - 1 - msg_rows) - 1;
        if (msg_sel >= rows)
            first = msg_sel - rows + 1;
        if (row >= 0 && first + row < msg_count) {
            msg_sel = first + row;
            msg_focus = 1;
            goto_message();
        }
        return;
    }
    if (y >= 2 && y < 2 + edit_rows()) {
        int s = top;
        int r = y - 2;
        while (r > 0 && line_end(s) < len) {
            s = line_end(s) + 1;
            r--;
        }
        cur = offset_at_column(s, x - 1 + left);
        want = column_of(cur);
        msg_focus = 0;
    }
}
static void handle_key(int key)
{
    char tab[4];
    if (key >= NK_ALT) {
        int c = key - NK_ALT;
        if (c == 'x')
            command(C_QUIT);
        else if (c == 'f') { menu_open = 0; menu_item = 0; }
        else if (c == 'e') { menu_open = 1; menu_item = 0; }
        else if (c == 's') { menu_open = 2; menu_item = 0; }
        else if (c == 'r') { menu_open = 3; menu_item = 0; }
        else if (c == 'c') { menu_open = 4; menu_item = 0; }
        else if (c == 'o') { menu_open = 5; menu_item = 0; }
        else if (c == 'h') { menu_open = 6; menu_item = 0; }
        return;
    }
    switch (key) {
    case NK_MENU: menu_open = 0; menu_item = 0; return;
    case NK_SETTINGS: menu_open = 5; menu_item = 0; return;
    case NK_MAIN: msg_focus = 0; end_selection(); return;
    case NK_FULL: command(C_MESSAGES); return;
    case NK_SWAP: if (msg_rows) msg_focus = !msg_focus; return;
    case NK_ROTATE: command(C_AGAIN); return;
    case NK_F1: command(C_KEYS); return;
    case NK_F2: command(C_SAVE); return;
    case NK_F3: command(C_OPEN); return;
    case NK_F4: delete_line(); return;
    case NK_F6: command(C_MESSAGES); return;
    case NK_F7: command(C_FIND); return;
    case NK_F8: command(C_RUN); return;
    case NK_F9: command(C_MAKE); return;
    case NK_F10: menu_open = 0; menu_item = 0; return;
    }
    if (msg_focus && msg_rows) {
        if (key == NK_UP && msg_sel > 0) msg_sel--;
        else if (key == NK_DOWN && msg_sel < msg_count - 1) msg_sel++;
        else if (key == 13 || key == 10) goto_message();
        else if (key == 27) msg_focus = 0, msg_rows = 0;
        return;
    }
    switch (key) {
    case NK_SELECT_ON: sel_on = 1; sel_from = cur; return;
    case NK_SELECT_OFF: end_selection(); return;
    case NK_SELECT_ALL: select_all(); return;
    case NK_COPY: copy_selection(0); return;
    case NK_PASTE: paste_text(); return;
    }
    /* anything but moving ends a selection; typing and deleting replace it */
    if (key != NK_LEFT && key != NK_RIGHT && key != NK_UP && key != NK_DOWN && key != NK_HOME && key != NK_END &&
        key != NK_PGUP && key != NK_PGDN) {
        if (sel_from >= 0 && sel_from != cur && (key == 8 || key == 127 || key == NK_DELETE)) {
            delete_selection();
            return;
        }
        if (key >= 32 || key == 13 || key == 10 || key == 9)
            delete_selection();
        else
            end_selection();
    }
    switch (key) {
    case NK_LEFT: if (cur > 0) cur--; want = column_of(cur); break;
    case NK_RIGHT: if (cur < len) cur++; want = column_of(cur); break;
    case NK_UP: move_vertical(-1); break;
    case NK_DOWN: move_vertical(1); break;
    case NK_PGUP: move_vertical(-edit_rows() + 1); break;
    case NK_PGDN: move_vertical(edit_rows() - 1); break;
    case NK_HOME: cur = line_start(cur); want = 0; break;
    case NK_END: cur = line_end(cur); want = column_of(cur); break;
    case NK_DELETE: if (cur < len) remove_range(cur, 1); break;
    case 8:
    case 127:
        if (cur > 0) {
            remove_range(cur - 1, 1);
            cur--;
            want = column_of(cur);
        }
        break;
    case 13:
    case 10: type_newline(); break;
    case 9: {
        int pad = 4 - column_of(cur) % 4;
        int i;
        for (i = 0; i < pad; i++)
            tab[i] = ' ';
        if (insert(cur, tab, pad))
            cur += pad;
        want = column_of(cur);
        break;
    }
    case 25: delete_line(); break;       /* Ctrl-Y */
    case 2: command(C_MAKE); break;      /* Ctrl-B: for keyboards without F-keys */
    case 18: command(C_RUN); break;      /* Ctrl-R */
    case 19: command(C_SAVE); break;     /* Ctrl-S */
    case 15: command(C_OPEN); break;     /* Ctrl-O */
    case 24: command(C_QUIT); break;     /* Ctrl-X */
    case 23: menu_open = 0; menu_item = 0; break;   /* Ctrl-W: menu bar */
    case 27: if (msg_rows) msg_rows = 0; break;
    default:
        if (key >= 32 && key < 256)
            type_char(key);
    }
}

static char default_source[] =
    "#include <stdio.h>\n\nint main(void)\n{\n    printf(\"Hello from Neptune!\\n\");\n    return 0;\n}\n";

int main(int argc, char **argv)
{
    struct con_event ev;
    char cwd[NAME_MAX];
    char name[NAME_MAX];
    int i;
    refresh_size();
    strcpy(work, "\\TC\\");
    if (getcwd(cwd, NAME_MAX)) {
        /* diagnostics go next to the sources (the volume may not have \TC writable) */
        int n = strlen(cwd);
        if (n > 0 && n < NAME_MAX - 8) {
            strcpy(work, cwd);
            if (work[n - 1] != '\\')
                strcat(work, "\\");
        }
    }
    name[0] = 0;
    if (argc > 1)
        strcpy(name, argv[1]);
    if (name[0] && !load_file(name)) {
        strcpy(path, name);       /* a new file with that name */
        len = 0;
        strcpy(text, default_source);
        len = strlen(text);
        dirty = 1;
    } else if (!name[0]) {
        if (!load_file("\\TC\\EXAMPLES\\HELLO.C")) {
            strcpy(text, default_source);
            len = strlen(text);
            path[0] = 0;
        }
    }
    for (i = 0; i < 16; i++)
        saved[i] = 0;
    _setcursortype(_NORMALCURSOR);
    while (!quit) {
        redraw();
        wait_event(&ev);
        status_text[0] = 0;
        if (ev.type == CON_DOWN)
            handle_pointer(ev.x, ev.y);
        else if (ev.key == NK_RESIZE)
            refresh_size();
        else if (menu_open >= 0)
            handle_menu_key(ev.key);
        else
            handle_key(ev.key);
        if (cur < 0)
            cur = 0;
        if (cur > len)
            cur = len;
    }
    textattr(7);
    clrscr();
    return 0;
}
