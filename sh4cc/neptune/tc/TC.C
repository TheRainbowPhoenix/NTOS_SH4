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
#define CLIP_MAX 512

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
    int n = 0;
    if (msg_count >= MSG_MAX)
        return;
    while (s[n] && n < MSG_LEN - 1) {
        msg[msg_count][n] = s[n];
        n++;
    }
    msg[msg_count][n] = 0;
    msg_line[msg_count] = line;
    msg_count++;
}
static void clear_messages(void)
{
    msg_count = 0;
    msg_sel = 0;
}

/* ---- drawing ---- */
static char *menu_names[6] = { "File", "Edit", "Search", "Run", "Compile", "Help" };
static int menu_x[6];
/* item text, command */
enum { C_NONE, C_NEW, C_OPEN, C_SAVE, C_SAVEAS, C_QUIT, C_DELLINE, C_COPYLINE, C_PASTE, C_FIND, C_AGAIN,
       C_GOTO, C_RUN, C_COMPILE, C_MAKE, C_LINK, C_MESSAGES, C_ABOUT, C_KEYS };
static char *file_items[6] = { "New", "Open...      F3", "Save         F2", "Save as...", "Quit        Alt-X", 0 };
static int file_cmd[6] = { C_NEW, C_OPEN, C_SAVE, C_SAVEAS, C_QUIT, 0 };
static char *edit_items[4] = { "Delete line  ^Y", "Copy line", "Paste line", 0 };
static int edit_cmd[4] = { C_DELLINE, C_COPYLINE, C_PASTE, 0 };
static char *search_items[4] = { "Find...      F7", "Search again", "Go to line...", 0 };
static int search_cmd[4] = { C_FIND, C_AGAIN, C_GOTO, 0 };
static char *run_items[2] = { "Run           F8", 0 };
static int run_cmd[2] = { C_RUN, 0 };
static char *compile_items[5] = { "Compile to OBJ", "Make EXE       F9", "Link", "Messages       F6", 0 };
static int compile_cmd[5] = { C_COMPILE, C_MAKE, C_LINK, C_MESSAGES, 0 };
static char *help_items[3] = { "About", "Keys", 0 };
static int help_cmd[3] = { C_ABOUT, C_KEYS, 0 };

static char **items_of(int m)
{
    if (m == 0) return file_items;
    if (m == 1) return edit_items;
    if (m == 2) return search_items;
    if (m == 3) return run_items;
    if (m == 4) return compile_items;
    return help_items;
}
static int *cmds_of(int m)
{
    if (m == 0) return file_cmd;
    if (m == 1) return edit_cmd;
    if (m == 2) return search_cmd;
    if (m == 3) return run_cmd;
    if (m == 4) return compile_cmd;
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

static void draw_menu_bar(void)
{
    int m, x = 1;
    fill(0, 0, W, 1, ' ', A_MENU);
    for (m = 0; m < 6; m++) {
        menu_x[m] = x;
        if (m == menu_open) {
            fill(x - 1, 0, strlen(menu_names[m]) + 2, 1, ' ', A_MENUSEL);
            str(x, 0, menu_names[m], A_MENUSEL);
        } else {
            put(x, 0, menu_names[m][0], A_MENUKEY);
            str(x + 1, 0, menu_names[m] + 1, A_MENU);
        }
        x += strlen(menu_names[m]) + 2;
    }
}
static void draw_dropdown(void)
{
    char **it;
    int i, n, w, x;
    if (menu_open < 0)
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
        str(x + 2, 2 + i, it[i], a);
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
static void draw_editor(void)
{
    int rows = edit_rows();
    int cols = edit_cols();
    int y, x, s, e, c, i;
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
    for (y = 0; y < rows; y++) {
        e = line_end(s);
        c = 0;
        for (i = s; i < e && c < left + cols; i++) {
            int ch = text[i];
            if (ch == '\t') {
                int next = (c + 8) & ~7;
                while (c < next) {
                    if (c >= left)
                        put(1 + c - left, 2 + y, ' ', A_TEXT);
                    c++;
                }
            } else {
                if (c >= left)
                    put(1 + c - left, 2 + y, ch, A_TEXT);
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
        str(1, y0 + 1 + i, msg[first + i], a);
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
    struct con_event ev;
    box(x, y, w, 6, A_BOX, title);
    str(x + 2, y + 2, line1, A_BOX);
    if (line2)
        str(x + 2, y + 3, line2, A_BOX);
    str(x + w / 2 - 6, y + 4, "[ Press a key ]", A_MENUSEL);
    flush();
    wait_event(&ev);
}
static int ask_yes_no(char *title, char *question)
{
    int w = W - 6 > 50 ? 50 : W - 6;
    int x = (W - w) / 2;
    int y = H / 3;
    struct con_event ev;
    box(x, y, w, 5, A_BOX, title);
    str(x + 2, y + 2, question, A_BOX);
    str(x + 2, y + 3, "Y = yes   N = no   Esc = cancel", A_BOX);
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
/* lists the files matching a pattern and returns the chosen name in out (1) or 0 */
static int pick_file(char *pattern, char *out)
{
    static char names[64][16];
    int count = 0;
    int sel = 0;
    int i;
    struct ffblk f;
    struct con_event ev;
    int done = findfirst(pattern, &f, 0);
    while (!done && count < 64) {
        strncpy(names[count], f.ff_name, 15);
        names[count][15] = 0;
        count++;
        done = findnext(&f);
    }
    if (!count) {
        message_box("Open", "No files match.", 0);
        return 0;
    }
    for (;;) {
        int rows = H - 8 > 16 ? 16 : H - 8;
        int w = 24;
        int x = (W - w) / 2;
        int y = 3;
        int first = sel >= rows ? sel - rows + 1 : 0;
        box(x, y, w, rows + 2, A_BOX, "Files");
        for (i = 0; i < rows && first + i < count; i++) {
            int a = first + i == sel ? A_MENUSEL : A_BOX;
            fill(x + 1, y + 1 + i, w - 2, 1, ' ', a);
            str(x + 2, y + 1 + i, names[first + i], a);
        }
        flush();
        wait_event(&ev);
        if (ev.type == CON_DOWN) {
            if (ev.x >= x + 1 && ev.x < x + w - 1 && ev.y >= y + 1 && ev.y < y + 1 + rows &&
                first + ev.y - y - 1 < count) {
                sel = first + ev.y - y - 1;
                strcpy(out, names[sel]);
                return 1;
            }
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
        else if (ev.key == 13 || ev.key == 10) {
            strcpy(out, names[sel]);
            return 1;
        } else if (ev.key == 27)
            return 0;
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
    strcpy(name, "*.C");
    if (!input_box("Open file (wildcards list)", name, NAME_MAX))
        return;
    if (has_wild(name)) {
        char chosen[NAME_MAX];
        if (!pick_file(name, chosen))
            return;
        strcpy(name, chosen);
    }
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
static void read_diagnostics(char *file, char *tool)
{
    FILE *f = fopen(file, "rb");
    char line[MSG_LEN + 40];
    int n, c;
    if (!f) {
        add_message("(no diagnostics file)", 0);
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
    msg_rows = H > 20 ? 7 : 5;
    sprintf(status_text, "Compiling %s ...", path);
    redraw();
    argv[0] = "sh4cc";
    argv[1] = path;
    argv[2] = "-o";
    argv[3] = obj;
    argv[4] = "-E";
    argv[5] = err;
    argv[6] = 0;
    remove(err);
    status = run_tool("\\TC\\BIN\\SH4CC.EXE", argv);
    status_text[0] = 0;
    if (status != 0) {
        add_message("Compile failed:", 0);
        read_diagnostics(err, "sh4cc");
        msg_focus = 1;
        msg_sel = msg_count > 1 ? 1 : 0;
        return 0;
    }
    add_message("Compile: no errors.", 0);
    return 1;
}
static int link_program(void)
{
    char obj[NAME_MAX], exe[NAME_MAX];
    char err[NAME_MAX + 16];
    char *argv[12];
    int status;
    with_ext(obj, ".OBJ");
    with_ext(exe, ".EXE");
    strcpy(err, work);
    strcat(err, "TCERR.TXT");
    sprintf(status_text, "Linking %s ...", exe);
    redraw();
    argv[0] = "shlink";
    argv[1] = "@\\TC\\LIB\\NTRT.RSP";
    argv[2] = "-o";
    argv[3] = exe;
    argv[4] = obj;
    argv[5] = "-E";
    argv[6] = err;
    argv[7] = 0;
    remove(err);
    status = run_tool("\\TC\\BIN\\SHLINK.EXE", argv);
    status_text[0] = 0;
    if (status != 0) {
        add_message("Link failed:", 0);
        read_diagnostics(err, "shlink");
        msg_focus = 1;
        return 0;
    }
    add_message("Link: success.", 0);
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
    message_box("Keys", "F2 save F3 open F7 find F8 run F9 make", "F6 messages  F10 menu  ^Y delete line");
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
    case C_PASTE: paste(); break;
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
            msg_rows = H > 20 ? 7 : 5;
        msg_focus = msg_rows ? 1 : 0;
        break;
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
    if (key == 27) {
        menu_open = -1;
    } else if (key == NK_LEFT) {
        menu_open = (menu_open + 5) % 6;
        menu_item = 0;
    } else if (key == NK_RIGHT) {
        menu_open = (menu_open + 1) % 6;
        menu_item = 0;
    } else if (key == NK_UP) {
        menu_item = (menu_item + n - 1) % n;
    } else if (key == NK_DOWN) {
        menu_item = (menu_item + 1) % n;
    } else if (key == 13 || key == 10) {
        int c = cmds_of(menu_open)[menu_item];
        menu_open = -1;
        command(c);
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
        if (y >= 2 && y < 2 + n && x >= dx && x < dx + w) {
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
        for (m = 5; m >= 0; m--)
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
        else if (c == 'h') { menu_open = 5; menu_item = 0; }
        return;
    }
    switch (key) {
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
        else if (key == 27) msg_focus = 0;
        return;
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
    case 27: break;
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
