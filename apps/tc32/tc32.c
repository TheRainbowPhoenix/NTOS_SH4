/* TC32: the Turbo C-style editor on the Neptune GDI.  A menu bar, a speed bar (toolbar), a syntax-colouring text
 * editor for C, C++ and Java sources, a message pane for compiler errors and a status line.  Everything is an
 * ordinary tiled window: the editor takes one cell, the on-screen keyboard (the console's own, osk.sys) or a second program the other.
 * Redraws are partial: a typed character repaints one text row, moving the caret two.
 * Compile and Make start SH4CC.EXE and SHLINK.EXE, exactly as the console TC.EXE does. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include "tc32.h"
#ifndef __NEPTUNE__
#include <strings.h>
#define stricmp strcasecmp          /* the host simulator build */
#endif
#ifdef __NEPTUNE__
#include <process.h>
#include <dir.h>
#include <dos.h>
#endif

void rc_init(void);

#ifdef JB32                  /* JB32: the same editor as TC32, dressed as a Java IDE (own icon, Java sample, .PRJ projects) */
#define APPNAME "JB32"
#define NEWNAME "NONAME.JAVA"
#else
#define APPNAME "TC32"
#define NEWNAME "NONAME.C"
#endif
#define BUFSZ 40000
#define CW 8                 /* the editor font: 8 x 12 cells */
#define CH 12
#define TOOLH 26
#define STATH 16
#define MSGROWS 5
#define MAXMSG 40
#define MSGLEN 70
#define SBW 9                /* the editor's scroll bar */

static char buf[BUFSZ + 1];
static int len, cur, anc = -1, top, topline = 1, nlines = 1, left_col, want_col = -1;
static int dirty, lang;      /* 0 text, 1 C, 2 C++, 3 Java */
static char path[80] = NEWNAME;
static char clip[2048];
static char findtext[40];
static char status[80];
static HWND hmain, hed;
static int msg_n, msg_sel = -1;
static char msgs[MAXMSG][MSGLEN];
static int msgline[MAXMSG];
static int tracking;

/* ------------------------------------------------------------------ text helpers */
static int ls(int o) { while (o > 0 && buf[o - 1] != '\n') o--; return o; }
static int le(int o) { while (o < len && buf[o] != '\n') o++; return o; }
static int lineno(int o)
{
    int i, n = 1;
    for (i = 0; i < o; i++) if (buf[i] == '\n') n++;
    return n;
}
static int count_lines(void)
{
    int i, n = 1;
    for (i = 0; i < len; i++) if (buf[i] == '\n') n++;
    return n;
}
static int next_line(int o) { o = le(o); return o < len ? o + 1 : o; }
static int prev_line(int o) { o = ls(o); return o > 0 ? ls(o - 1) : 0; }

#ifdef __NEPTUNE__
extern int sys_spawn_status;
extern int sys_free_kib(void);
#endif
static void set_lang(void)
{
    char *dot = strrchr(path, '.');
    lang = 0;
    if (!dot) return;
    if (!stricmp(dot, ".C") || !stricmp(dot, ".H")) lang = 1;
    else if (!stricmp(dot, ".CPP") || !stricmp(dot, ".HPP") || !stricmp(dot, ".CC") || !stricmp(dot, ".CXX")) lang = 2;
    else if (!stricmp(dot, ".JAVA")) lang = 3;
    else if (!stricmp(dot, ".PRJ")) lang = 4;      /* a project: C or Java, decided by its first file */
}
static void set_status(const char *s) { strncpy(status, s, 79); status[79] = 0; }

/* ------------------------------------------------------------------ syntax colours */
#define C_TEXT 0
#define C_KEY 1
#define C_CMT 2
#define C_STR 3
#define C_NUM 4
#define C_PP 5
static const COLORREF palette[6] = { 0x000000, 0x800000, 0x808000, 0x000080, 0x008000, 0x800080 };
static const char *keywords =
    " if else while for do switch case default break continue return goto struct union enum typedef static extern const volatile"
    " sizeof int char short long unsigned signed float double void register auto class public private protected new delete this"
    " template namespace using virtual operator try catch throw import package interface extends implements final abstract"
    " boolean byte null true false instanceof synchronized native super throws ";
static int is_keyword(const char *w, int n)
{
    const char *p = keywords;
    while (*p) {
        const char *q = p + 1;
        int k = 0;
        while (q[k] && q[k] != ' ') k++;
        if (k == n && !strncmp(q, w, n)) return 1;
        p = q + k;
        if (!*p) break;
    }
    return 0;
}
/* colours of one line (a block comment may continue from the line before); *state: 1 inside a block comment */
static void lex_line(int s, int e, int *state, unsigned char *col)
{
    int i = s, n = e - s;
    if (n > 250) n = 250;
    while (i < s + n) {
        char c = buf[i];
        int k = i - s;
        if (*state) {
            col[k] = C_CMT;
            if (c == '*' && i + 1 < e && buf[i + 1] == '/') { col[k + 1] = C_CMT; i += 2; *state = 0; continue; }
            i++;
            continue;
        }
        if (lang == 0 || lang == 4) { col[k] = C_TEXT; i++; continue; }
        if (c == '/' && i + 1 < e && buf[i + 1] == '*') { *state = 1; col[k] = col[k + 1] = C_CMT; i += 2; continue; }
        if (c == '/' && i + 1 < e && buf[i + 1] == '/') { while (i < s + n) col[i++ - s] = C_CMT; break; }
        if (c == '"' || c == '\'') {
            char q = c;
            col[k] = C_STR;
            i++;
            while (i < s + n && buf[i] != q) { col[i - s] = C_STR; if (buf[i] == '\\' && i + 1 < s + n) { i++; col[i - s] = C_STR; } i++; }
            if (i < s + n) col[i++ - s] = C_STR;
            continue;
        }
        if (c == '#' && lang != 3) {
            int j = s;
            while (j < i && (buf[j] == ' ' || buf[j] == '\t')) j++;
            if (j == i) { while (i < s + n) col[i++ - s] = C_PP; break; }
        }
        if ((c >= '0' && c <= '9')) {
            while (i < s + n && ((buf[i] >= '0' && buf[i] <= '9') || (buf[i] >= 'a' && buf[i] <= 'f') || (buf[i] >= 'A' && buf[i] <= 'F') || buf[i] == 'x' || buf[i] == 'X' || buf[i] == '.')) col[i++ - s] = C_NUM;
            continue;
        }
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_') {
            int j = i;
            while (j < s + n && ((buf[j] >= 'a' && buf[j] <= 'z') || (buf[j] >= 'A' && buf[j] <= 'Z') || buf[j] == '_' || (buf[j] >= '0' && buf[j] <= '9'))) j++;
            {
                int kw = is_keyword(buf + i, j - i);
                while (i < j) col[i++ - s] = kw ? C_KEY : C_TEXT;
            }
            continue;
        }
        col[k] = C_TEXT;
        i++;
    }
}
static int state_at(int off)                    /* inside a block comment at the start of the line at OFF? */
{
    int p = 0, st = 0;
    unsigned char col[256];
    if (lang == 0 || lang == 4) return 0;
    while (p < off) {
        int e = le(p);
        lex_line(p, e, &st, col);
        p = e < len ? e + 1 : len + 1;
    }
    return st;
}

/* ------------------------------------------------------------------ the editor window */
static void ed_size(int *cols, int *rows, int *w, int *h)
{
    RECT r;
    GetClientRect(hed, &r);
    *w = r.right; *h = r.bottom;
    *cols = (r.right - SBW) / CW;
    *rows = r.bottom / CH;
    if (*rows < 1) *rows = 1;
}
static void inv_rows(int row0, int row1)       /* repaint text rows row0..row1 (row1 < 0: to the bottom) */
{
    RECT r;
    int cols, rows, w, h;
    ed_size(&cols, &rows, &w, &h);
    r.left = 0; r.right = w; r.top = row0 * CH; r.bottom = row1 < 0 ? h : (row1 + 1) * CH;
    if (r.top < 0) r.top = 0;
    InvalidateRect(hed, &r, FALSE);
}
static int row_of(int off)                      /* the row of OFF in the window, -1 above the top, huge below */
{
    int p, row = 0;
    if (off < top) return -1;
    for (p = top; p < off && row < 1000; ) {
        int e = le(p);
        if (off <= e) break;
        p = e + 1;
        row++;
    }
    return row;
}
static void update_title(void)
{
    char t[100];
    wsprintf(t, APPNAME " - %s%s", path, dirty ? " *" : "");
    SetWindowText(hmain, t);
}
static void scrollbar_rect(RECT *r)
{
    int cols, rows, w, h;
    ed_size(&cols, &rows, &w, &h);
    r->left = w - SBW; r->right = w; r->top = 0; r->bottom = h;
}
/* keep the caret on screen; returns 1 when the view moved (everything must repaint) */
static int ensure_visible(void)
{
    int cols, rows, w, h, moved = 0, c, row;
    ed_size(&cols, &rows, &w, &h);
    if (cur < top) {
        while (cur < top) { top = prev_line(top); topline--; }
        moved = 1;
    } else {
        row = row_of(cur);
        while (row >= rows) { top = next_line(top); topline++; row--; moved = 1; }
    }
    c = cur - ls(cur);
    if (c < left_col) { left_col = c; moved = 1; }
    else if (c >= left_col + cols) { left_col = c - cols + 1; moved = 1; }
    if (moved) InvalidateRect(hed, 0, FALSE);
    return moved;
}
/* move the caret; the old and new rows repaint */
static void refresh_status(void);
static void goto_off(int off, int keep_sel)
{
    int old = cur, r0, r1;
    if (off < 0) off = 0;
    if (off > len) off = len;
    if (!keep_sel && anc >= 0) { anc = -1; InvalidateRect(hed, 0, FALSE); }
    r0 = row_of(old);
    cur = off;
    refresh_status();
    if (!ensure_visible()) {
        r1 = row_of(cur);
        if (anc >= 0) InvalidateRect(hed, 0, FALSE);
        else {
            if (r0 >= 0) inv_rows(r0, r0);
            if (r1 >= 0) inv_rows(r1, r1);
        }
    }
}
static void sel_range(int *a, int *b)
{
    if (anc < 0 || anc == cur) { *a = *b = -1; return; }
    *a = anc < cur ? anc : cur;
    *b = anc < cur ? cur : anc;
}
static void paint_editor(HDC dc, const RECT *clipr)
{
    int cols, rows, w, h, r0, r1, row, p = top, st, sa, sb;
    unsigned char col[260];
    char line[260];
    HBRUSH white = GetStockObject(WHITE_BRUSH);
    ed_size(&cols, &rows, &w, &h);
    r0 = clipr->top / CH;
    r1 = (clipr->bottom - 1) / CH;
    if (r1 >= rows) r1 = rows;
    SelectObject(dc, GetStockObject(ANSI_FIXED_FONT));
    SetBkMode(dc, OPAQUE);
    st = state_at(top);
    sel_range(&sa, &sb);
    for (row = 0; row <= r1; row++) {
        int e, n, x, i, run0;
        RECT rr;
        e = p <= len ? le(p) : p;
        if (row >= r0) {
            rr.left = 0; rr.top = row * CH; rr.right = w - SBW; rr.bottom = rr.top + CH;
            n = p <= len ? e - p : 0;
            memset(col, 0, sizeof col);
            if (p <= len) lex_line(p, e, &st, col);
            /* the visible slice, one TextOut per run of equal colour and selection */
            x = 0;
            i = left_col;
            while (i < left_col + cols) {
                int j = i, c, selected, off;
                if (i >= n) break;
                off = p + i;
                c = col[i < 250 ? i : 249];
                selected = sa >= 0 && off >= sa && off < sb;
                while (j < left_col + cols && j < n && j < 250 && col[j] == c && (sa >= 0 && p + j >= sa && p + j < sb) == selected) j++;
                if (j == i) j = i + 1;
                memcpy(line, buf + p + i, j - i);
                line[j - i] = 0;
                SetTextColor(dc, selected ? GetSysColor(COLOR_HIGHLIGHTTEXT) : palette[c]);
                SetBkColor(dc, selected ? GetSysColor(COLOR_HIGHLIGHT) : GetSysColor(COLOR_WINDOW));
                TextOut(dc, x, rr.top, line, j - i);
                x += (j - i) * CW;
                i = j;
            }
            (void)run0;
            if (x < w - SBW) { RECT f; f.left = x; f.right = w - SBW; f.top = rr.top; f.bottom = rr.bottom; FillRect(dc, &f, white); }
            if (GetFocus() == hed && cur >= p && cur <= e && cur - p >= left_col && cur - p < left_col + cols + 1) {
                RECT cr;
                cr.left = (cur - p - left_col) * CW; cr.right = cr.left + 2; cr.top = rr.top; cr.bottom = rr.bottom;
                FillRect(dc, &cr, GetStockObject(BLACK_BRUSH));
            }
        } else if (p <= len) lex_line(p, e, &st, col);
        if (p > len || e >= len) { p = len + 1; } else p = e + 1;
    }
    {   /* below the text */
        RECT f;
        f.left = 0; f.right = w - SBW; f.top = (r1 + 1) * CH; f.bottom = h;
        if (f.top < clipr->bottom) FillRect(dc, &f, white);
    }
    {   /* the scroll bar */
        RECT sb2, th;
        int track, thumb, pos;
        scrollbar_rect(&sb2);
        FillRect(dc, &sb2, GetStockObject(LTGRAY_BRUSH));
        track = sb2.bottom - sb2.top - 2;
        thumb = nlines > rows ? track * rows / nlines : track;
        if (thumb < 8) thumb = 8;
        pos = nlines > rows ? (track - thumb) * (topline - 1) / (nlines - rows) : 0;
        th.left = sb2.left + 1; th.right = sb2.right - 1; th.top = 1 + pos; th.bottom = th.top + thumb;
        FillRect(dc, &th, GetStockObject(GRAY_BRUSH));
        FrameRect(dc, &th, GetStockObject(BLACK_BRUSH));
    }
}

/* ---- editing ---- */
static void after_edit(int from_off, int whole_rest)
{
    int r = row_of(ls(from_off));
    dirty = 1;
    update_title();
    refresh_status();
    if (ensure_visible()) return;
    if (r < 0) r = 0;
    if (whole_rest) inv_rows(r, -1); else inv_rows(r, r);
    {   /* the scroll bar thumb */
        RECT s;
        scrollbar_rect(&s);
        InvalidateRect(hed, &s, FALSE);
    }
}
static void insert_text(const char *s, int n)
{
    int i, nl = 0;
    if (len + n > BUFSZ) { set_status("Buffer full"); return; }
    for (i = 0; i < n; i++) if (s[i] == '\n') nl++;
    memmove(buf + cur + n, buf + cur, len - cur + 1);
    memcpy(buf + cur, s, n);
    len += n;
    {
        int at = cur;
        cur += n;
        nlines += nl;
        after_edit(at, nl > 0);
    }
}
static void delete_range(int a, int b)
{
    int i, nl = 0;
    if (b <= a) return;
    for (i = a; i < b; i++) if (buf[i] == '\n') nl++;
    memmove(buf + a, buf + b, len - b + 1);
    len -= b - a;
    cur = a;
    nlines -= nl;
    after_edit(a, nl > 0);
}
static int delete_selection(void)
{
    int a, b;
    sel_range(&a, &b);
    if (a < 0) return 0;
    anc = -1;
    delete_range(a, b);
    InvalidateRect(hed, 0, FALSE);
    return 1;
}
static void copy_selection(void)
{
    int a, b;
    sel_range(&a, &b);
    if (a < 0) return;
    if (b - a > (int)sizeof clip - 1) b = a + (int)sizeof clip - 1;
    memcpy(clip, buf + a, b - a);
    clip[b - a] = 0;
}
static void do_char(int c)
{
    char t[16];
    if (c == 8) {
        if (delete_selection()) return;
        if (cur > 0) delete_range(cur - 1, cur);
        return;
    }
    delete_selection();
    if (c == 13) {                                  /* new line, keeping the indent */
        int s = ls(cur), i = 0;
        t[i++] = '\n';
        while (s + i - 1 < cur && buf[s + i - 1] == ' ' && i < 14) { t[i] = ' '; i++; }
        insert_text(t, i);
    } else if (c == 9) insert_text("    ", 4);
    else if (c >= 32 && c < 256) { t[0] = (char)c; insert_text(t, 1); }
}
static void move_vertical(int dir, int lines)
{
    int s = ls(cur), col = want_col >= 0 ? want_col : cur - s, o = cur, k;
    for (k = 0; k < lines; k++) {
        if (dir < 0) { if (ls(o) == 0) break; o = prev_line(o); }
        else { int n = next_line(o); if (n == le(o) && le(o) >= len) break; o = n; }
    }
    s = ls(o);
    if (col > le(o) - s) col = le(o) - s;
    {
        int keep = want_col >= 0 ? want_col : cur - ls(cur);
        goto_off(s + col, GetKeyState(VK_SHIFT) < 0 || anc >= 0 && 0);
        want_col = keep;
    }
}
static void select_all(void) { anc = 0; goto_off(len, 1); InvalidateRect(hed, 0, FALSE); }
static void do_key(int vk)
{
    int sel = GetKeyState(VK_SHIFT) < 0;
    if (sel && anc < 0) anc = cur;
    switch (vk) {
    case VK_LEFT: want_col = -1; goto_off(cur - 1, sel); break;
    case VK_RIGHT: want_col = -1; goto_off(cur + 1, sel); break;
    case VK_HOME: want_col = -1; goto_off(ls(cur), sel); break;
    case VK_END: want_col = -1; goto_off(le(cur), sel); break;
    case VK_UP: move_vertical(-1, 1); break;
    case VK_DOWN: move_vertical(1, 1); break;
    case VK_PRIOR: { int c, r, w, h; ed_size(&c, &r, &w, &h); move_vertical(-1, r - 1); break; }
    case VK_NEXT: { int c, r, w, h; ed_size(&c, &r, &w, &h); move_vertical(1, r - 1); break; }
    case VK_DELETE:
        if (!delete_selection() && cur < len) delete_range(cur, cur + 1);
        break;
    }
    if (vk != VK_UP && vk != VK_DOWN && vk != VK_PRIOR && vk != VK_NEXT) want_col = -1;
}
static int find_next(const char *what, int from)
{
    int n = (int)strlen(what), i;
    if (!n) return -1;
    for (i = from; i + n <= len; i++)
        if (!strncmp(buf + i, what, n)) return i;
    for (i = 0; i < from && i + n <= len; i++)
        if (!strncmp(buf + i, what, n)) return i;
    return -1;
}
static void goto_line(int line)
{
    int p = 0, k = 1;
    while (k < line && p < len) { p = next_line(p); if (le(p) >= len && p == len) break; k++; }
    anc = -1;
    goto_off(p, 0);
}

static LRESULT FAR PASCAL EdProc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        paint_editor(dc, &ps.rcPaint);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_SETFOCUS: case WM_KILLFOCUS: { int r = row_of(cur); if (r >= 0) inv_rows(r, r); return 0; }
    case WM_CHAR: {
        if (w < 32 && w != 8 && w != 13 && w != 9) {      /* Ctrl+letter */
            switch (w) {
            case 3: copy_selection(); break;
            case 24: copy_selection(); delete_selection(); break;
            case 22: delete_selection(); insert_text(clip, (int)strlen(clip)); break;
            case 1: select_all(); break;
            case 19: SendMessage(hmain, WM_COMMAND, IDM_SAVE, 0); break;
            case 6: SendMessage(hmain, WM_COMMAND, IDM_FIND, 0); break;
            }
            return 0;
        }
        do_char((int)w);
        want_col = -1;
        return 0;
    }
    case WM_KEYDOWN:
        do_key((int)w);
        return 0;
    case WM_LBUTTONDOWN: {
        int x = (short)LOWORD(l), y = (short)HIWORD(l), cols, rows, wd, ht;
        SetFocus(h);
        ed_size(&cols, &rows, &wd, &ht);
        if (x >= wd - SBW) {                              /* the scroll bar: jump to that part of the file */
            int target = nlines > rows ? 1 + (nlines - rows) * y / ht : 1;
            if (target < 1) target = 1;
            top = 0; topline = 1;
            while (topline < target && next_line(top) > top) { top = next_line(top); topline++; }
            InvalidateRect(h, 0, FALSE);
            tracking = 2;
            SetCapture(h);
            return 0;
        }
        {
            int p = top, row = y / CH, col = x / CW + left_col, e;
            while (row > 0 && next_line(p) > p) { p = next_line(p); row--; }
            e = le(p);
            if (col > e - p) col = e - p;
            anc = cur = p + col;
            InvalidateRect(h, 0, FALSE);
            tracking = 1;
            SetCapture(h);
            want_col = -1;
        }
        return 0;
    }
    case WM_MOUSEMOVE:
        if (tracking == 1) {
            int x = (short)LOWORD(l), y = (short)HIWORD(l), cols, rows, wd, ht, p = top, row, col, e;
            ed_size(&cols, &rows, &wd, &ht);
            if (y < 0) { if (top > 0) { top = prev_line(top); topline--; } y = 0; }
            else if (y >= rows * CH) { if (next_line(top) > top) { top = next_line(top); topline++; } y = rows * CH - 1; }
            row = y / CH;
            col = x / CW + left_col;
            if (col < 0) col = 0;
            while (row > 0 && next_line(p) > p) { p = next_line(p); row--; }
            e = le(p);
            if (col > e - p) col = e - p;
            if (p + col != cur) { cur = p + col; InvalidateRect(h, 0, FALSE); }
        } else if (tracking == 2) {
            int y = (short)HIWORD(l), cols, rows, wd, ht, target;
            ed_size(&cols, &rows, &wd, &ht);
            target = nlines > rows ? 1 + (nlines - rows) * y / ht : 1;
            if (target < 1) target = 1;
            if (target > nlines) target = nlines;
            if (target != topline) {
                top = 0; topline = 1;
                while (topline < target && next_line(top) > top) { top = next_line(top); topline++; }
                InvalidateRect(h, 0, FALSE);
            }
        }
        return 0;
    case WM_LBUTTONUP:
        if (tracking) { ReleaseCapture(); if (tracking == 1 && anc == cur) anc = -1; tracking = 0; }
        return 0;
    }
    return DefWindowProc(h, msg, w, l);
}

/* ------------------------------------------------------------------ files */
static void expand_tabs(void)
{
    static char tmp[BUFSZ + 1];
    int i, n = 0;
    for (i = 0; i < len && n < BUFSZ - 4; i++) {
        if (buf[i] == '\t') { tmp[n++] = ' '; tmp[n++] = ' '; tmp[n++] = ' '; tmp[n++] = ' '; }
        else if (buf[i] != '\r') tmp[n++] = buf[i];
    }
    memcpy(buf, tmp, n);
    len = n;
    buf[len] = 0;
}
static void new_file(const char *name)
{
    len = 0; buf[0] = 0; cur = top = 0; topline = 1; nlines = 1; anc = -1; left_col = 0; dirty = 0;
    strncpy(path, name, 79); path[79] = 0;
    set_lang();
}
static int load_file(const char *name)
{
    FILE *f = fopen(name, "rb");
    int n;
    if (!f) return 0;
    n = (int)fread(buf, 1, BUFSZ, f);
    fclose(f);
    len = n < 0 ? 0 : n;
    buf[len] = 0;
    expand_tabs();
    cur = top = 0; topline = 1; anc = -1; left_col = 0; dirty = 0;
    nlines = count_lines();
    strncpy(path, name, 79); path[79] = 0;
    set_lang();
    return 1;
}
static int file_exists(const char *name)
{
    FILE *f = fopen(name, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}
static int save_file(void)
{
    FILE *f = fopen(path, "wb");
    if (!f) { set_status("Cannot write the file"); return 0; }
    fwrite(buf, 1, len, f);
    fclose(f);
    dirty = 0;
    update_title();
    set_status("Saved");
    return 1;
}

/* ------------------------------------------------------------------ the prompt dialog (Open, Save as, Find, Go to) */
static const char *prompt_title, *prompt_label;
static char *prompt_text;
static int prompt_is_file;

static void next_file(HWND d)
{
#ifdef __NEPTUNE__
    static struct ffblk f;
    static int busy;
    int r = busy ? findnext(&f) : findfirst("*.*", &f, 0);
    if (r != 0) { r = findfirst("*.*", &f, 0); }
    busy = r == 0;
    if (r == 0) SetWindowText(GetDlgItem(d, IDC_TEXT), f.ff_name);
#else
    SetWindowText(GetDlgItem(d, IDC_TEXT), "TC32.C");
#endif
}
static BOOL FAR PASCAL PromptProc(HWND d, UINT msg, WPARAM w, LPARAM l)
{
    if (msg == WM_INITDIALOG) {
        HWND t = GetDlgItem(d, IDC_TEXT);
        SetWindowText(d, prompt_title);
        SetWindowText(GetDlgItem(d, IDC_LABEL), prompt_label);
        SetWindowText(t, prompt_text);
        if (!prompt_is_file) ShowWindow(GetDlgItem(d, IDC_NEXT), SW_HIDE);
        SetFocus(t);
        return 1;
    }
    if (msg == WM_COMMAND) {
        if (LOWORD(w) == IDC_NEXT) { next_file(d); return 1; }
        if (LOWORD(w) == IDOK) GetWindowText(GetDlgItem(d, IDC_TEXT), prompt_text, 79);
    }
    return 0;
}
static int prompt(const char *title, const char *label, char *text, int is_file)
{
    prompt_title = title; prompt_label = label; prompt_text = text; prompt_is_file = is_file;
    return DialogBox(0, MAKEINTRESOURCE(IDD_PROMPT), hmain, PromptProc) == IDOK;
}

/* ------------------------------------------------------------------ messages, compile, make, run */
static void add_msg(const char *s, int line)
{
    if (msg_n >= MAXMSG) return;
    strncpy(msgs[msg_n], s, MSGLEN - 1);
    msgs[msg_n][MSGLEN - 1] = 0;
    msgline[msg_n++] = line;
}
static void relayout(void);
static int last_status;      /* what the last tool returned; -1: it could not start (command line, memory or disk) */
static void read_diagnostics(const char *file, const char *tool)
{
    FILE *f = fopen(file, "rb");
    char line[MSGLEN + 40];
    int n = 0, c;
    if (!f) {
        char why[MSGLEN];
        if (last_status == 0) return;                  /* it worked and had nothing to say */
        wsprintf(why, "%s ended with %d and wrote no diagnostics%s", tool, last_status, last_status < 0 ? " (could not start)" : "");
        add_msg(why, 0);
#ifdef __NEPTUNE__
        if (last_status < 0) {
            wsprintf(why, "Start failed: status %08X, %d KiB of memory free", sys_spawn_status, sys_free_kib());
            add_msg(why, 0);
            add_msg("0xC0000017 / 0xC000007F: out of memory or disk space. Close programs (Shift+Clear) and try again.", 0);
        }
#endif
        return;
    }
    for (;;) {
        c = fgetc(f);
        if (c == EOF || c == '\n') {
            line[n] = 0;
            if (n) {
                char *p = strstr(line, tool), *q, *r;
                int ln = 0;
                if (!p) p = line;
                q = strchr(p, ':');
                if (q) {
                    r = strchr(q + 1, ':');
                    if (r) {
                        char *d = r - 1;
                        while (d > q && *d >= '0' && *d <= '9') d--;
                        if (d < r - 1 && *d == ':') ln = atoi(d + 1);
                    }
                }
                add_msg(p, ln);
            }
            n = 0;
            if (c == EOF) break;
        } else if (c != '\r' && n < (int)sizeof line - 1) line[n++] = (char)c;
    }
    fclose(f);
}
static void with_ext(char *dst, const char *ext)
{
    char *dot;
    strcpy(dst, path);
    dot = strrchr(dst, '.');
    if (dot && !strchr(dot, '\\')) *dot = 0;
    strcat(dst, ext);
}
static int uses_winmain(void)
{
    int i;
    for (i = 0; i + 7 <= len; i++) if (!strncmp(buf + i, "WinMain", 7)) return 1;
    for (i = 0; i + 9 <= len; i++) if (!strncmp(buf + i, "windows.h", 9)) return 1;
    return 0;
}
static int run_tool(const char *exe, char **argv)
{
#ifdef __NEPTUNE__
    return spawnv(P_WAIT, (char *)exe, argv);
#else
    (void)exe; (void)argv;
    return 1;                      /* the host simulator has no compiler to start */
#endif
}
static void msg_window(const char *title);
static void show_messages(void) { msg_window(lang == 0 ? "Messages" : "Messages"); }
static void busy(const char *s) { set_status(s); refresh_status(); UpdateWindow(hmain); }
/* Like the Borland IDE: while the compiler runs a small window in the middle of the screen says so, and nothing else answers (the main window is
 * disabled, and whatever was typed or tapped meanwhile is thrown away when it ends). */
static HWND hbusy;
static LRESULT FAR PASCAL BusyProc(HWND h, UINT msg, WPARAM w, LPARAM l) { return DefWindowProc(h, msg, w, l); }
static void busy_begin(const char *what)
{
    static int reg;
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN), bw = 220, bh = 70;
    MSG m;
    if (!reg) {
        WNDCLASS wc;
        memset(&wc, 0, sizeof wc);
        wc.lpfnWndProc = BusyProc; wc.hbrBackground = COLOR_BTNFACE + 1; wc.lpszClassName = "TC32Busy";
        RegisterClass(&wc);
        reg = 1;
    }
    hbusy = CreateWindowEx(WS_EX_DLGMODALFRAME, "TC32Busy", "Compiling", WS_POPUP | WS_CAPTION, (sw - bw) / 2, (sh - bh) / 2, bw, bh, hmain, 0, 0, 0);
    if (!hbusy) return;
    CreateWindow("STATIC", what, WS_CHILD | WS_VISIBLE | SS_CENTER, 8, 14, bw - 16 - 8, 20, hbusy, (HMENU)0, 0, 0);
    EnableWindow(hmain, FALSE);
    ShowWindow(hbusy, SW_SHOWNORMAL);
    UpdateWindow(hbusy);
    while (PeekMessage(&m, 0, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessage(&m); }   /* paint it now: the compiler call does not return for a while */
}
static void busy_end(void)
{
    MSG m;
    if (!hbusy) return;
    DestroyWindow(hbusy);
    hbusy = 0;
    EnableWindow(hmain, TRUE);
    while (PeekMessage(&m, 0, 0x100, 0x109, PM_REMOVE)) ;
    while (PeekMessage(&m, 0, 0x200, 0x20A, PM_REMOVE)) ;
    SetFocus(hmain);
}
/* Everything goes through CC.EXE, the same driver as the TC editor and the command line: projects, resources,
 * modules without main(), and the refusal of C++ and Java sources all happen there, in one place. */
static int is_java_target(void)
{
    char line[100], *p;
    FILE *f;
    if (lang == 3) return 1;
    if (lang != 4) return 0;
    f = fopen(path, "r");
    if (!f) return 0;
    while (fgets(line, sizeof line, f)) {
        p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '#' || *p == ';' || *p == '\r' || *p == '\n' || !*p) continue;
        fclose(f);
        p = strrchr(line, '.');
        return p && (p[1] | 32) == 'j' && (p[2] | 32) == 'a' && (p[3] | 32) == 'v' && (p[4] | 32) == 'a';
    }
    fclose(f);
    return 0;
}
static int build(int compile_only)
{
    char err[84];
    char *argv[6];
    int status, n = 0;
    msg_n = 0;
    if (lang == 0) { add_msg("Open a C or Java source file to compile.", 0); show_messages(); return 0; }
    if ((dirty || !file_exists(path)) && !save_file()) return 0;      /* the new NONAME file is not on disk yet */
    with_ext(err, ".ERR");
    busy(compile_only ? "Compiling ..." : "Building ...");
    argv[n++] = "cc";
    if (compile_only) argv[n++] = "-c";
    argv[n++] = "-E"; argv[n++] = err; argv[n++] = path; argv[n] = 0;
    remove(err);
    busy_begin(compile_only ? "Compiling, please wait ..." : "Building, please wait ...");
    status = run_tool("\\TC\\BIN\\CC.EXE", argv);
    busy_end();
    last_status = status;
    if (status != 0) {
        add_msg(status == 3 ? "Not supported:" : "Build failed:", 0);
        read_diagnostics(err, "cc");
        remove(err);
        set_status(status == 3 ? "Not supported" : "Build failed");
        show_messages();
        return 0;
    }
    add_msg(compile_only ? "Compile: no errors." : "Build: success.", 0);
    read_diagnostics(err, "cc");
    remove(err);
    set_status(compile_only ? "Compile: no errors." : "Build: success.");
    show_messages();
    return 1;
}
static int compile_source(void) { return build(1); }
static int link_program(void) { return 1; }      /* build(0) already compiled and linked */
/* Run: a console program has its standard output redirected to a file, which is then shown in the message
 * window; a Windows program (WinMain) just starts.  Shift+Clear or Ctrl+C kills a program that hangs. */
static void run_program(void)
{
    char exe[84], out[84], *argv[4];
    int status;
    with_ext(exe, ".EXE");
#ifdef __NEPTUNE__
    /* Every program runs as a process of its own: a Windows program (WinMain) opens its window, a console program,
     * Java included, runs in a console window (CONHOST) that stays on screen when it ends.  Shift+Clear ends the
     * youngest program, and the soft reboot (Shift+EXE+Clear) is there for the rest. */
    {
        char cmd[128];
        if (is_java_target()) wsprintf(cmd, "\\TC\\BIN\\CC.EXE -R %s", path);
        else wsprintf(cmd, "%s", exe);
        set_status("Running ...");
        if (WinExec(cmd, SW_SHOWNORMAL) <= 31) set_status("Cannot run the program");
        return;
    }
#endif
    if (is_java_target()) {                   /* host simulator: CC.EXE -R starts the VM */
        char *jargv[7];
        with_ext(out, ".OUT");
        remove(out);
        jargv[0] = "cc"; jargv[1] = "-R"; jargv[2] = "-O"; jargv[3] = out; jargv[4] = path; jargv[5] = 0;
        busy("Running Java (Shift+Clear stops it) ...");
        status = run_tool("\\TC\\BIN\\CC.EXE", jargv);
    } else if (uses_winmain()) {
        return;
    }
    if (!is_java_target()) {
        with_ext(out, ".OUT");
        remove(out);
        argv[0] = exe; argv[1] = ">"; argv[2] = out; argv[3] = 0;
        busy("Running (Shift+Clear stops it) ...");
        status = run_tool(exe, argv);
    }
    msg_n = 0;
    {
        FILE *f = fopen(out, "rb");
        char line[MSGLEN];
        int n = 0, c;
        if (f) {
            for (;;) {
                c = fgetc(f);
                if (c == EOF || c == '\n') {
                    if (n || c == '\n') { line[n] = 0; add_msg(line, 0); }
                    n = 0;
                    if (c == EOF) break;
                } else if (c == '\t') { if (n < MSGLEN - 5) { do line[n++] = ' '; while (n & 3); } }
                else if (c != '\r' && c >= 32 && n < MSGLEN - 1) line[n++] = (char)c;
            }
            fclose(f);
            remove(out);
        }
    }
    {
        char t[MSGLEN];
        if (msg_n == 0) add_msg("(the program wrote nothing)", 0);
        wsprintf(t, "Exit code %d", status);
        add_msg(t, 0);
        set_status(t);
    }
    msg_window("Output");
}

/* ------------------------------------------------------------------ the message subwindow
 * A subwindow is a small window that cannot be resized but can be closed (its close box, or the Close key):
 * a popup with a caption, like a dialog, but it stays open next to the editor while you work. */
#define MSGVIS 7
static HWND hmsg;
static int msg_top;
static LRESULT FAR PASCAL MsgProc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        RECT c, r, a;
        int k, x;
        HDC dc = BeginPaint(h, &ps);
        GetClientRect(h, &c);
        SelectObject(dc, GetStockObject(ANSI_FIXED_FONT));
        FillRect(dc, &c, GetStockObject(WHITE_BRUSH));
        SetBkMode(dc, OPAQUE);
        for (k = 0; k < MSGVIS && msg_top + k < msg_n; k++) {
            int i = msg_top + k;
            r.left = 0; r.right = c.right - 14; r.top = 2 + k * CH; r.bottom = r.top + CH;
            SetTextColor(dc, i == msg_sel ? GetSysColor(COLOR_HIGHLIGHTTEXT) : 0);
            SetBkColor(dc, i == msg_sel ? GetSysColor(COLOR_HIGHLIGHT) : GetSysColor(COLOR_WINDOW));
            FillRect(dc, &r, CreateSolidBrush(i == msg_sel ? GetSysColor(COLOR_HIGHLIGHT) : GetSysColor(COLOR_WINDOW)));
            TextOut(dc, 3, r.top, msgs[i], (int)strlen(msgs[i]));
        }
        a.left = c.right - 14; a.right = c.right; a.top = 0; a.bottom = c.bottom;      /* the scroll strip: up / down */
        FillRect(dc, &a, CreateSolidBrush(GetSysColor(COLOR_BTNFACE)));
        r = a; r.right = r.left + 1; FillRect(dc, &r, GetStockObject(BLACK_BRUSH));
        for (x = 0; x < 4; x++) {
            r.left = a.left + 7 - x; r.right = a.left + 8 + x; r.top = 8 + x; r.bottom = r.top + 1;
            FillRect(dc, &r, GetStockObject(BLACK_BRUSH));
            r.top = c.bottom - 12 - x; r.bottom = r.top + 1;
            FillRect(dc, &r, GetStockObject(BLACK_BRUSH));
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        RECT c;
        int x = (short)LOWORD(l), y = (short)HIWORD(l);
        GetClientRect(h, &c);
        if (x >= c.right - 14) {
            msg_top += y < c.bottom / 2 ? -(MSGVIS - 1) : MSGVIS - 1;
            if (msg_top > msg_n - MSGVIS) msg_top = msg_n - MSGVIS;
            if (msg_top < 0) msg_top = 0;
        } else {
            int k = msg_top + (y - 2) / CH;
            if (k >= 0 && k < msg_n) { msg_sel = k; if (msgline[k] > 0) goto_line(msgline[k]); }
        }
        InvalidateRect(h, 0, TRUE);
        return 0;
    }
    case WM_KEYDOWN:
        if (w == VK_ESCAPE) { DestroyWindow(h); return 0; }
        if (w == VK_UP && msg_sel > 0) msg_sel--;
        else if (w == VK_DOWN && msg_sel < msg_n - 1) msg_sel++;
        else break;
        if (msg_sel < msg_top) msg_top = msg_sel;
        if (msg_sel >= msg_top + MSGVIS) msg_top = msg_sel - MSGVIS + 1;
        if (msgline[msg_sel] > 0) goto_line(msgline[msg_sel]);
        InvalidateRect(h, 0, TRUE);
        return 0;
    case WM_CLOSE:
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        if (h == hmsg) hmsg = 0;
        return 0;
    }
    return DefWindowProc(h, msg, w, l);
}
/* the subwindow sits along the bottom of its editor window (one tile of a split screen), not of the whole screen */
static void msg_place(int *x, int *y, int *W, int *H)
{
    RECT o;
    int sh = GetSystemMetrics(SM_CYSCREEN);
    *H = MSGVIS * CH + 4 + GetSystemMetrics(SM_CYCAPTION) + 2 * GetSystemMetrics(SM_CYDLGFRAME);
    GetWindowRect(hmain, &o);
    if (o.right <= o.left) { o.left = 0; o.right = GetSystemMetrics(SM_CXSCREEN); o.bottom = sh; }
    *x = o.left; *W = o.right - o.left;
    *y = o.bottom - *H;
    if (*y < 0) *y = 0;
}
static void msg_window(const char *title)
{
    int x, y, W, H;
    msg_top = 0;
    msg_sel = msg_n > 1 ? 1 : 0;
    msg_place(&x, &y, &W, &H);
    if (hmsg) {                                   /* the same window, new contents */
        SetWindowText(hmsg, title);
        MoveWindow(hmsg, x, y, W, H, TRUE);
        InvalidateRect(hmsg, 0, TRUE);
        return;
    }
    hmsg = CreateWindowEx(WS_EX_DLGMODALFRAME, "TC32Msg", title, WS_POPUP | WS_CAPTION | WS_SYSMENU,
                          x, y, W, H, 0, 0, 0, 0);
    if (!hmsg) return;
    ShowWindow(hmsg, SW_SHOWNORMAL);
    UpdateWindow(hmsg);
    if (hed) SetFocus(hed);
}

/* ------------------------------------------------------------------ the main window: speed bar, editor, messages, status */
/* 16 x 16 toolbar glyphs in the 16-colour style of Windows 3.1 / NT 3.5 buttons, drawn pixel for pixel (no scaling):
 * ' ' transparent, # black, w white, g grey, l light grey, y yellow, o olive, b blue, n navy, r red, G green, d dark green */
#define ICW 16
static const char *const ico_new[16] = {
    "                ",
      "   ######       ",
      "   #wwwww##     ",
      "   #wwwww#w#    ",
      "   #wwwww###    ",
      "   #wwwwwww#    ",
      "   #wgggggw#    ",
      "   #wwwwwww#    ",
      "   #wgggggw#    ",
      "   #wwwwwww#    ",
      "   #wgggggw#    ",
      "   #wwwwwww#    ",
      "   #wwwwwww#    ",
      "   #########    ",
      "                ",
      "                " };
static const char *const ico_open[16] = {
    "                ",
      "                ",
      " ####           ",
      " #yyy#          ",
      " #yyy###########",
      " #ooooooooooooo#",
      " #ooooooooooooo#",
      " #ooooooooooooo#",
      " ###############",
      " #yyyyyyyyyyyyy#",
      " #yyyyyyyyyyyyy#",
      " #yyyyyyyyyyyyy#",
      " #yyyyyyyyyyyyy#",
      " ###############",
      "                ",
      "                " };
static const char *const ico_save[16] = {
    "                ",
      "                ",
      " ############## ",
      " #nnlllllllnnn# ",
      " #nnlllllllnnn# ",
      " #nnllllllgnnn# ",
      " #nnlllllllnnn# ",
      " #nnnnnnnnnnnn# ",
      " #nwwwwwwwwwwn# ",
      " #nwggggggggwn# ",
      " #nwwwwwwwwwwn# ",
      " #nwggggggggwn# ",
      " #nwwwwwwwwwwn# ",
      " #nwggggggggwn# ",
      " ############## ",
      "                " };
static const char *const ico_cut[16] = {
    "                ",
      "   #       #    ",
      "    #     #     ",
      "     #   #      ",
      "      # #       ",
      "       #        ",
      "      # #       ",
      "     #   #      ",
      "    #     #     ",
      "   #       #    ",
      " #rrr#   #rrr#  ",
      " #r#r#   #r#r#  ",
      " #rrr#   #rrr#  ",
      "  ###     ###   ",
      "                ",
      "                " };
static const char *const ico_copy[16] = {
    "                ",
      " #########      ",
      " #wwwwwww#      ",
      " #wwwwwww#      ",
      " #www#########  ",
      " #www#wwwwwww#  ",
      " #www#wgggggw#  ",
      " #www#wwwwwww#  ",
      " #www#wgggggw#  ",
      " #www#wwwwwww#  ",
      " #####wgggggw#  ",
      "     #wwwwwww#  ",
      "     #wgggggw#  ",
      "     #wwwwwww#  ",
      "     #########  ",
      "                " };
static const char *const ico_paste[16] = {
    "                ",
      "     #####      ",
      "   ##lllll##    ",
      "  #ooo###ooo#   ",
      "  #ooooooooo#   ",
      "  #oo#########  ",
      "  #oo#wwwwwww#  ",
      "  #oo#wgggggw#  ",
      "  #oo#wwwwwww#  ",
      "  #oo#wgggggw#  ",
      "  #oo#wwwwwww#  ",
      "  #oo#wgggggw#  ",
      "  #oo#wwwwwww#  ",
      "  ############  ",
      "                ",
      "                " };
static const char *const ico_cmp[16] = {
    "                ",
      "                ",
      "                ",
      "                ",
      "            dd  ",
      "           ddd  ",
      "          ddd   ",
      "  d      ddd    ",
      "  dd    ddd     ",
      "  ddd  ddd      ",
      "   dddddd       ",
      "    dddd        ",
      "     dd         ",
      "                ",
      "                ",
      "                " };
static const char *const ico_make[16] = {
    "                ",
      "      bbbb      ",
      "      bbbb      ",
      "      bbbb      ",
      "      bbbb      ",
      "  bbbbbbbbbbbb  ",
      "   bbbbbbbbbb   ",
      "    bbbbbbbb    ",
      "     bbbbbb     ",
      "      bbbb      ",
      "       bb       ",
      " #            # ",
      " #            # ",
      " ############## ",
      "                ",
      "                " };
static const char *const ico_run[16] = {
    "                ",
      "                ",
      "   ##           ",
      "   #G##         ",
      "   #GGG##       ",
      "   #GGGGG##     ",
      "   #GGGGGGG##   ",
      "   #GGGGGGGGG#  ",
      "   #GGGGGGG##   ",
      "   #GGGGG##     ",
      "   #GGG##       ",
      "   #G##         ",
      "   ##           ",
      "                ",
      "                ",
      "                " };
typedef struct { const char *label; int cmd; const char *const *icon; int img; } Tool;      /* img: cell of the IDB_TOOLS strip, or -1 to draw the glyph */
static const Tool tools[] = {
    { "New", IDM_NEW, ico_new, 0 }, { "Open", IDM_OPEN, ico_open, 1 }, { "Save", IDM_SAVE, ico_save, 2 }, { 0, 0, 0, -1 },
    { "Cut", IDM_CUT, ico_cut, 6 }, { "Copy", IDM_COPY, ico_copy, 7 }, { "Paste", IDM_PASTE, ico_paste, 8 }, { 0, 0, 0, -1 },
    { "Cmp", IDM_COMPILE, ico_cmp, -1 }, { "Make", IDM_MAKE, ico_make, -1 }, { "Run", IDM_RUN, ico_run, -1 },
};
#define NTOOLS 11
static int tool_x[NTOOLS + 1];
static int tool_down = -1;

#define TAW 14                            /* width of a speed bar scroll arrow */
static int tool_off, tool_lim;            /* first button shown; right edge of the button area */
static void tool_layout(HDC dc)
{
    int i, x = 3, shift;
    RECT c;
    (void)dc;
    for (i = 0; i < NTOOLS; i++) {            /* icons only: every button is the same size */
        tool_x[i] = x;
        x += tools[i].label ? ICW + 8 : 8;
    }
    tool_x[NTOOLS] = x;
    GetClientRect(hmain, &c);
    if (x <= c.right) tool_off = 0;           /* it fits: no arrows */
    if (tool_off > NTOOLS - 1) tool_off = NTOOLS - 1;
    shift = tool_x[tool_off] - 3;
    for (i = 0; i <= NTOOLS; i++) tool_x[i] -= shift;
    tool_lim = x <= c.right ? c.right : c.right - 2 * TAW;
}
static int tool_shown(int i)               /* wholly inside the button area */
{
    return i >= tool_off && tool_x[i + 1] - 2 <= tool_lim;
}
static int tool_scrolls(void) { RECT c; GetClientRect(hmain, &c); return tool_lim != c.right; }
static void tool_rect(int i, RECT *r)
{
    r->left = tool_x[i]; r->right = tool_x[i + 1] - 2; r->top = 2; r->bottom = TOOLH - 3;
}
static void tool_arrow_rect(int right, RECT *r)
{
    r->left = tool_lim + right * TAW; r->right = r->left + TAW; r->top = 2; r->bottom = TOOLH - 3;
}
static void bevel(HDC dc, const RECT *k, int down)
{
    HBRUSH face = CreateSolidBrush(GetSysColor(COLOR_BTNFACE)), hi = CreateSolidBrush(down ? GetSysColor(COLOR_BTNSHADOW) : GetSysColor(COLOR_WINDOW));
    HBRUSH lo = CreateSolidBrush(down ? GetSysColor(COLOR_WINDOW) : GetSysColor(COLOR_BTNSHADOW)), fr = CreateSolidBrush(GetSysColor(COLOR_WINDOWFRAME));
    RECT r = *k, t;
    FillRect(dc, &r, face);
    t = r; t.right = t.left + 1; FillRect(dc, &t, hi);
    t = r; t.bottom = t.top + 1; FillRect(dc, &t, hi);
    t = r; t.left = t.right - 1; FillRect(dc, &t, lo);
    t = r; t.top = t.bottom - 1; FillRect(dc, &t, lo);
    FrameRect(dc, &r, fr);
    DeleteObject(face); DeleteObject(hi); DeleteObject(lo); DeleteObject(fr);
}
typedef struct { char c; COLORREF rgb; } PalEnt;
/* COLORREF 0xBBGGRR */
static const PalEnt pal[] = {
    { '#', 0x000000 }, { 'w', 0xFFFFFF }, { 'g', 0x808080 }, { 'l', 0xC0C0C0 },
    { 'y', 0x00FFFF }, { 'o', 0x008080 }, { 'b', 0xFF0000 }, { 'n', 0x800000 },
    { 'r', 0x0000FF }, { 'G', 0x00FF00 }, { 'd', 0x008000 } };
static void draw_tool(HDC dc, int i)
{
    RECT r;
    if (!tools[i].label || !tool_shown(i)) return;
    tool_rect(i, &r);
    bevel(dc, &r, i == tool_down);
    if (i == tool_down) OffsetRect(&r, 1, 1);
    if (tools[i].img >= 0) {
        DrawStripImage(dc, r.left + (r.right - r.left - ICW) / 2, r.top + (r.bottom - r.top - ICW) / 2, IDB_TOOLS, tools[i].img);
    } else if (tools[i].icon) {
        static HBRUSH pb[128];
        int y, x, k, oy = r.top + (r.bottom - r.top - ICW) / 2, ox = r.left + (r.right - r.left - ICW) / 2;
        for (y = 0; y < ICW; y++)                 /* one fill per run of equal pixels */
            for (x = 0; x < ICW; x++) {
                char c = tools[i].icon[y][x];
                RECT p;
                int e = x;
                if (c == ' ') continue;
                while (e + 1 < ICW && tools[i].icon[y][e + 1] == c) e++;
                if (!pb[(int)c & 127])
                    for (k = 0; k < (int)(sizeof pal / sizeof pal[0]); k++) if (pal[k].c == c) pb[(int)c & 127] = CreateSolidBrush(pal[k].rgb);
                p.left = ox + x; p.top = oy + y; p.right = ox + e + 1; p.bottom = p.top + 1;
                if (pb[(int)c & 127]) FillRect(dc, &p, pb[(int)c & 127]);
                x = e;
            }
    }
}
static void relayout(void)
{
    RECT r;
    GetClientRect(hmain, &r);
    MoveWindow(hed, 0, TOOLH, r.right, r.bottom - TOOLH - STATH, TRUE);
}
static void paint_main(HDC dc, const RECT *clipr)
{
    RECT r, u, c;
    int i;
    GetClientRect(hmain, &c);
    r.left = 0; r.right = c.right; r.top = 0; r.bottom = TOOLH;
    if (IntersectRect(&u, &r, clipr)) {
        FillRect(dc, &r, CreateSolidBrush(GetSysColor(COLOR_BTNFACE)));
        r.top = TOOLH - 1; FillRect(dc, &r, GetStockObject(BLACK_BRUSH));
        tool_layout(dc);
        for (i = 0; i < NTOOLS; i++) draw_tool(dc, i);
        if (tool_scrolls()) {
            int k, more = 0;
            for (i = 0; i < NTOOLS; i++) if (tools[i].label && !tool_shown(i) && i >= tool_off) more = 1;
            for (k = 0; k < 2; k++) {
                RECT ar;
                POINT t[3];
                HBRUSH ink = CreateSolidBrush((k ? more : tool_off > 0) ? GetSysColor(COLOR_BTNTEXT) : GetSysColor(COLOR_BTNSHADOW));
                HGDIOBJ ob, op;
                int cx, cy;
                tool_arrow_rect(k, &ar);
                bevel(dc, &ar, 0);
                cx = (ar.left + ar.right) / 2; cy = (ar.top + ar.bottom) / 2;
                t[0].y = cy - 4; t[1].y = cy + 4; t[2].y = cy;
                t[0].x = t[1].x = k ? cx - 2 : cx + 2;
                t[2].x = k ? cx + 3 : cx - 3;
                ob = SelectObject(dc, ink); op = SelectObject(dc, GetStockObject(NULL_PEN));
                Polygon(dc, t, 3);
                SelectObject(dc, op); SelectObject(dc, ob);
                DeleteObject(ink);
            }
        }
        if (c.right > tool_x[NTOOLS] + 24 && tool_lim == c.right) DrawIcon(dc, c.right - 20, 5, LoadIcon(0, MAKEINTRESOURCE(IDI_APP)));
    }
    r.left = 0; r.right = c.right; r.bottom = c.bottom; r.top = c.bottom - STATH;
    if (IntersectRect(&u, &r, clipr)) {
        char t[120];
        HFONT old = SelectObject(dc, GetStockObject(ANSI_VAR_FONT));
        FillRect(dc, &r, CreateSolidBrush(GetSysColor(COLOR_BTNFACE)));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, 0);
        wsprintf(t, "Ln %d  Col %d   %s   %s", lineno(cur), cur - ls(cur) + 1, lang == 1 ? "C" : lang == 2 ? "C++" : lang == 3 ? "Java" : lang == 4 ? "Project" : "Text", status);
        TextOut(dc, 4, r.top + 1, t, (int)strlen(t));
        SelectObject(dc, old);
    }
}
static void refresh_status(void)
{
    RECT r;
    GetClientRect(hmain, &r);
    r.top = r.bottom - STATH;
    InvalidateRect(hmain, &r, FALSE);
}
static int confirm_discard(void)
{
    if (!dirty) return 1;
    return MessageBox(hmain, "The file has changed. Discard the changes?", APPNAME, MB_YESNO) == IDYES;
}
static void command(int id)
{
    char t[80];
    switch (id) {
    case IDM_NEW:
        if (!confirm_discard()) break;
        new_file(NEWNAME);
        update_title();
        InvalidateRect(hed, 0, TRUE);
        break;
    case IDM_OPEN:
        if (!confirm_discard()) break;
        strcpy(t, path);
        if (FileDialog(hmain, "Open", t, sizeof t, "*.c;*.h;*.cpp;*.hpp;*.java;*.rc;*.txt", 0)) {
            if (load_file(t)) { update_title(); set_status("Opened"); }
            else { new_file(t); update_title(); set_status("New file"); }
            InvalidateRect(hed, 0, TRUE);
        }
        break;
    case IDM_SAVE: save_file(); break;
    case IDM_SAVEAS:
        strcpy(t, path);
        if (FileDialog(hmain, "Save as", t, sizeof t, 0, 1)) { strcpy(path, t); set_lang(); save_file(); InvalidateRect(hed, 0, TRUE); }
        break;
    case IDM_EXIT:
        if (confirm_discard()) DestroyWindow(hmain);
        break;
    case IDM_CUT: copy_selection(); delete_selection(); break;
    case IDM_COPY: copy_selection(); break;
    case IDM_PASTE: delete_selection(); insert_text(clip, (int)strlen(clip)); break;
    case IDM_SELALL: select_all(); break;
    case IDM_FIND:
        strcpy(t, findtext);
        if (prompt("Find", "Search for:", t, 0)) { strncpy(findtext, t, 39); findtext[39] = 0; command(IDM_FINDNEXT); }
        break;
    case IDM_FINDNEXT: {
        int at = find_next(findtext, cur < len ? cur + 1 : 0);
        if (at < 0) { set_status("Not found"); }
        else { anc = at; goto_off(at + (int)strlen(findtext), 1); set_status("Found"); InvalidateRect(hed, 0, FALSE); }
        break;
    }
    case IDM_GOTO:
        wsprintf(t, "%d", lineno(cur));
        if (prompt("Go to line", "Line number:", t, 0)) goto_line(atoi(t));
        break;
    case IDM_COMPILE: compile_source(); break;
    case IDM_MAKE: build(0); break;
    case IDM_RUN:
        if (build(0)) run_program();
        break;
    case IDM_SWAP: TileCommand(TILE_SWAP); break;
    case IDM_RESIZE: TileCommand(TILE_RESIZE); break;
    case IDM_KEYBD: TileCommand(TILE_KEYBOARD); break;
    case IDM_ABOUT:
        MessageBox(hmain, APPNAME " 0.3.4\nC, C++ and Java editor on the Neptune GDI.\nJava: SH4JC + JAVA.EXE (Java 1.3-1.7 source).", "About " APPNAME, MB_OK);
        break;
    }
    refresh_status();
    SetFocus(hed);
}
static LRESULT FAR PASCAL MainProc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_SIZE:
        if (hed) relayout();
        if (hmsg) { int mx, my, mw, mh; msg_place(&mx, &my, &mw, &mh); MoveWindow(hmsg, mx, my, mw, mh, TRUE); }
        InvalidateRect(h, 0, TRUE);
        return 0;
    case WM_SETFOCUS: if (hed) SetFocus(hed); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        paint_main(dc, &ps.rcPaint);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        POINT p;
        RECT r;
        int i;
        p.x = (short)LOWORD(l); p.y = (short)HIWORD(l);
        tool_layout(0);
        if (tool_scrolls()) {
            int k;
            for (k = 0; k < 2; k++) {
                tool_arrow_rect(k, &r);
                if (PtInRect(&r, p)) {
                    int j, more = 0;
                    for (j = 0; j < NTOOLS; j++) if (tools[j].label && !tool_shown(j) && j >= tool_off) more = 1;
                    if (k == 0 && tool_off > 0) tool_off--;
                    else if (k == 1 && more) tool_off++;
                    r.left = 0; r.right = 4000; r.top = 0; r.bottom = TOOLH;
                    InvalidateRect(h, &r, FALSE);
                    return 0;
                }
            }
        }
        for (i = 0; i < NTOOLS; i++) {
            if (!tools[i].label || !tool_shown(i)) continue;
            tool_rect(i, &r);
            if (PtInRect(&r, p)) { tool_down = i; set_status(tools[i].label); InvalidateRect(h, &r, FALSE); SetCapture(h); return 0; }
        }
        return 0;
    }
    case WM_LBUTTONUP:
        if (tool_down >= 0) {
            POINT p;
            RECT r;
            int i = tool_down;
            p.x = (short)LOWORD(l); p.y = (short)HIWORD(l);
            ReleaseCapture();
            tool_down = -1;
            tool_rect(i, &r);
            InvalidateRect(h, &r, FALSE);
            UpdateWindow(h);
            if (PtInRect(&r, p)) command(tools[i].cmd);
        }
        return 0;
    case WM_COMMAND:
        command((int)LOWORD(w));
        return 0;
    case WM_CLOSE:
        if (confirm_discard()) DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        if (hmsg) DestroyWindow(hmsg);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(h, msg, w, l);
}

int WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    WNDCLASS wc;
    MSG m;
    rc_init();
    wc.style = 0; wc.lpfnWndProc = MainProc; wc.cbClsExtra = wc.cbWndExtra = 0; wc.hInstance = inst;
    wc.hIcon = 0; wc.hCursor = 0; wc.hbrBackground = COLOR_BTNFACE + 1; wc.lpszMenuName = 0; wc.lpszClassName = "TC32";
    RegisterClass(&wc);
    wc.lpfnWndProc = EdProc; wc.hbrBackground = COLOR_WINDOW + 1; wc.lpszClassName = "TC32Edit";
    RegisterClass(&wc);
    wc.lpfnWndProc = MsgProc; wc.hbrBackground = COLOR_WINDOW + 1; wc.lpszClassName = "TC32Msg";
    RegisterClass(&wc);
    new_file(NEWNAME);
    if (cmd && cmd[0]) load_file(cmd);
    else {
#ifdef JB32
        static const char sample[] =
            "// Welcome to JB32: edit here, then Compile, Make and Run (F9 / F8).\n"
            "public class NONAME {\n"
            "    public static void main(String[] args) {\n"
            "        System.out.println(\"Hello, Neptune!\");\n"
            "    }\n}\n";
#else
        static const char sample[] =
            "/* Welcome to TC32: edit here, then Compile, Make and Run. */\n"
            "#include <stdio.h>\n\n"
            "int main(void)\n{\n    printf(\"Hello, Neptune!\\n\");\n    return 0;\n}\n";
#endif
        memcpy(buf, sample, sizeof sample - 1);
        len = (int)sizeof sample - 1;
        buf[len] = 0;
        nlines = count_lines();
    }
    hmain = CreateWindow("TC32", APPNAME, WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, 0, LoadMenu(inst, MAKEINTRESOURCE(IDR_MAIN)), inst, 0);
    if (!hmain) return 1;
    hed = CreateWindow("TC32Edit", "", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, TOOLH, 100, 100, hmain, (HMENU)1, inst, 0);
    update_title();
    relayout();
    ShowWindow(hmain, show);
    UpdateWindow(hmain);
    SetFocus(hed);
    while (GetMessage(&m, 0, 0, 0)) { TranslateMessage(&m); DispatchMessage(&m); }
    return (int)m.wParam;
}
