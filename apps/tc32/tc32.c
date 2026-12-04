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
static char path[80] = "NONAME.C";
static char clip[2048];
static char findtext[40];
static char status[80];
static HWND hmain, hed;
static int msg_n, msg_sel = -1, msg_open;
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

static void set_lang(void)
{
    char *dot = strrchr(path, '.');
    lang = 0;
    if (!dot) return;
    if (!stricmp(dot, ".C") || !stricmp(dot, ".H")) lang = 1;
    else if (!stricmp(dot, ".CPP") || !stricmp(dot, ".HPP") || !stricmp(dot, ".CC") || !stricmp(dot, ".CXX")) lang = 2;
    else if (!stricmp(dot, ".JAVA")) lang = 3;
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
        if (lang == 0) { col[k] = C_TEXT; i++; continue; }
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
    if (lang == 0) return 0;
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
    wsprintf(t, "TC32 - %s%s", path, dirty ? " *" : "");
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
        wsprintf(why, "%s ended with %d and wrote no diagnostics%s", tool, last_status, last_status < 0 ? " (could not start: memory or disk space?)" : "");
        add_msg(why, 0);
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
/* the resource file's names: 8.3, the first six letters of the program name then RC (WINHELLO -> WINHERC.C) */
static void rc_name(char *dst, const char *ext)
{
    char *slash, *dot;
    strcpy(dst, path);
    slash = strrchr(dst, '\\');
    dot = strrchr(dst, '.');
    if (!dot || (slash && dot < slash)) dot = dst + strlen(dst);
    if (dot - (slash ? slash + 1 : dst) > 6) dot = (slash ? slash + 1 : dst) + 6;
    *dot = 0;
    strcat(dst, "RC");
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
/* The kernel keeps 127 characters of a command line, so the arguments go through a response file (@name);
 * with full paths and the resource object a direct command line was cut in the middle of an argument. */
static int run_rsp(const char *exe, const char *name, const char *first, char **w, int n)
{
    char rsp[84], at[88];
    char *argv[4];
    int i, status;
    FILE *f;
    with_ext(rsp, ".TCR");
    f = fopen(rsp, "wb");
    if (!f) return -1;
    for (i = 0; i < n; i++) { fputc('"', f); fputs(w[i], f); fputs("\"\n", f); }
    fclose(f);
    wsprintf(at, "@%s", rsp);
    i = 0;
    argv[i++] = (char *)name;
    if (first) argv[i++] = (char *)first;
    argv[i++] = at;
    argv[i] = 0;
    status = run_tool(exe, argv);
    last_status = status;
    remove(rsp);
    return status;
}
static void show_messages(void)
{
    msg_open = msg_n > 0;
    msg_sel = msg_n > 1 ? 1 : 0;
    relayout();
    InvalidateRect(hmain, 0, TRUE);
}
static int compile_source(void)
{
    char obj[80], err[80], rcsrc[80];
    char *argv[10];
    int status;
    msg_n = 0;
    if (lang == 3) { add_msg("SH4JC (Java) is a draft: no compiler on the device yet.", 0); show_messages(); return 0; }
    if (lang == 2) { add_msg("C++ is translated on the PC (sh4cxx); compile C here.", 0); show_messages(); return 0; }
    if (lang != 1) { add_msg("Open a .C file to compile.", 0); show_messages(); return 0; }
    if (dirty && !save_file()) return 0;
    with_ext(obj, ".OBJ");
    with_ext(err, ".ERR");
    with_ext(rcsrc, ".RC");
    {   /* a resource script next to the source is compiled first */
        FILE *f = fopen(rcsrc, "rb");
        if (f) {
            char rcc[80];
            fclose(f);
            rc_name(rcc, ".C");
            argv[0] = "rc"; argv[1] = rcsrc; argv[2] = "-o"; argv[3] = rcc; argv[4] = 0;
            set_status("Compiling resources ...");
            status = run_tool("\\TC\\BIN\\RC.EXE", argv);
            if (status != 0) { add_msg("rc: the resource script did not compile", 0); show_messages(); return 0; }
            strcpy(err, rcc);
            {
                char robj[80];
                strcpy(robj, rcc);
                strcpy(strrchr(robj, '.'), ".OBJ");
                argv[0] = rcc; argv[1] = "-o"; argv[2] = robj;
                status = run_rsp("\\TC\\BIN\\SH4CC.EXE", "sh4cc", 0, argv, 3);
                if (status != 0) { add_msg("sh4cc: the resource file did not compile", 0); show_messages(); return 0; }
            }
        }
    }
    with_ext(err, ".ERR");
    set_status("Compiling ...");
    argv[0] = path; argv[1] = "-o"; argv[2] = obj; argv[3] = "-E"; argv[4] = err;
    remove(err);
    status = run_rsp("\\TC\\BIN\\SH4CC.EXE", "sh4cc", 0, argv, 5);
    if (status != 0) {
        add_msg("Compile failed:", 0);
        read_diagnostics(err, "sh4cc");
        set_status("Compile failed");
        show_messages();
        return 0;
    }
    add_msg("Compile: no errors.", 0);
    set_status("Compile: no errors.");
    show_messages();
    return 1;
}
static int link_program(void)
{
    char obj[80], exe[80], err[80], rcobj[80], rcsrc[80];
    char *argv[12];
    int status, n = 0;
    FILE *f;
    with_ext(obj, ".OBJ"); with_ext(exe, ".EXE"); with_ext(err, ".ERR"); with_ext(rcsrc, ".RC");
    argv[n++] = "-o"; argv[n++] = exe; argv[n++] = obj;
    f = fopen(rcsrc, "rb");
    if (f) { fclose(f); rc_name(rcobj, ".OBJ"); argv[n++] = rcobj; }
    argv[n++] = "-E"; argv[n++] = err; argv[n] = 0;
    set_status("Linking ...");
    remove(err);
    status = run_rsp("\\TC\\BIN\\SHLINK.EXE", "shlink", uses_winmain() ? "@\\TC\\LIB\\WINRT.RSP" : "@\\TC\\LIB\\NTRT.RSP", argv, n);
    if (status != 0) {
        msg_n = 0;
        add_msg("Link failed:", 0);
        read_diagnostics(err, "shlink");
        show_messages();
        return 0;
    }
    {
        char t[100];
        wsprintf(t, "%s built", exe);
        set_status(t);
    }
    return 1;
}
static void run_program(void)
{
    char exe[80];
    char *argv[2];
    with_ext(exe, ".EXE");
    set_status("Running ...");
    argv[0] = exe; argv[1] = 0;
#ifdef __NEPTUNE__
    if (WinExec(exe, SW_SHOWNORMAL) <= 31) set_status("Cannot run the program");
#else
    (void)argv;
#endif
}

/* ------------------------------------------------------------------ the main window: speed bar, editor, messages, status */
typedef struct { const char *label; int cmd; } Tool;
static const Tool tools[] = {
    { "New", IDM_NEW }, { "Open", IDM_OPEN }, { "Save", IDM_SAVE }, { 0, 0 },
    { "Cut", IDM_CUT }, { "Copy", IDM_COPY }, { "Paste", IDM_PASTE }, { 0, 0 },
    { "Cmp", IDM_COMPILE }, { "Make", IDM_MAKE }, { "Run", IDM_RUN },
};
#define NTOOLS 11
static int tool_x[NTOOLS + 1];
static int tool_down = -1;

static void tool_layout(HDC dc)
{
    int i, x = 3;
    SIZE z;
    HFONT old = SelectObject(dc, GetStockObject(ANSI_VAR_FONT));
    for (i = 0; i < NTOOLS; i++) {
        tool_x[i] = x;
        if (!tools[i].label) { x += 8; continue; }
        GetTextExtentPoint(dc, tools[i].label, (int)strlen(tools[i].label), &z);
        x += z.cx + 10;
    }
    tool_x[NTOOLS] = x;
    SelectObject(dc, old);
}
static void tool_rect(int i, RECT *r)
{
    r->left = tool_x[i]; r->right = tool_x[i + 1] - 2; r->top = 2; r->bottom = TOOLH - 3;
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
static void draw_tool(HDC dc, int i)
{
    RECT r;
    HFONT old;
    if (!tools[i].label) return;
    tool_rect(i, &r);
    bevel(dc, &r, i == tool_down);
    old = SelectObject(dc, GetStockObject(ANSI_VAR_FONT));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(COLOR_BTNTEXT));
    if (i == tool_down) OffsetRect(&r, 1, 1);
    DrawText(dc, tools[i].label, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, old);
}
static int msg_height(void) { return msg_open ? MSGROWS * CH + 2 : 0; }
static void relayout(void)
{
    RECT r;
    int mh = msg_height();
    GetClientRect(hmain, &r);
    MoveWindow(hed, 0, TOOLH, r.right, r.bottom - TOOLH - STATH - mh, TRUE);
}
static void paint_main(HDC dc, const RECT *clipr)
{
    RECT r, u, c;
    int i, mh = msg_height();
    GetClientRect(hmain, &c);
    r.left = 0; r.right = c.right; r.top = 0; r.bottom = TOOLH;
    if (IntersectRect(&u, &r, clipr)) {
        FillRect(dc, &r, CreateSolidBrush(GetSysColor(COLOR_BTNFACE)));
        r.top = TOOLH - 1; FillRect(dc, &r, GetStockObject(BLACK_BRUSH));
        tool_layout(dc);
        for (i = 0; i < NTOOLS; i++) draw_tool(dc, i);
    }
    if (mh) {                                     /* the message pane, between editor and status line */
        r.left = 0; r.right = c.right; r.bottom = c.bottom - STATH; r.top = r.bottom - mh;
        if (IntersectRect(&u, &r, clipr)) {
            int k;
            SelectObject(dc, GetStockObject(ANSI_FIXED_FONT));
            SetBkMode(dc, OPAQUE);
            FillRect(dc, &r, GetStockObject(WHITE_BRUSH));
            FillRect(dc, &r, GetStockObject(WHITE_BRUSH));
            u = r; u.bottom = u.top + 1; FillRect(dc, &u, GetStockObject(BLACK_BRUSH));
            for (k = 0; k < MSGROWS && k < msg_n; k++) {
                int row = k;
                if (row >= msg_n) break;
                SetTextColor(dc, k == msg_sel ? GetSysColor(COLOR_HIGHLIGHTTEXT) : 0);
                SetBkColor(dc, k == msg_sel ? GetSysColor(COLOR_HIGHLIGHT) : GetSysColor(COLOR_WINDOW));
                TextOut(dc, 2, r.top + 2 + k * CH, msgs[k], (int)strlen(msgs[k]));
            }
        }
    }
    r.left = 0; r.right = c.right; r.bottom = c.bottom; r.top = c.bottom - STATH;
    if (IntersectRect(&u, &r, clipr)) {
        char t[120];
        HFONT old = SelectObject(dc, GetStockObject(ANSI_VAR_FONT));
        FillRect(dc, &r, CreateSolidBrush(GetSysColor(COLOR_BTNFACE)));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, 0);
        wsprintf(t, "Ln %d  Col %d   %s   %s", lineno(cur), cur - ls(cur) + 1, lang == 1 ? "C" : lang == 2 ? "C++" : lang == 3 ? "Java" : "Text", status);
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
    return MessageBox(hmain, "The file has changed. Discard the changes?", "TC32", MB_YESNO) == IDYES;
}
static void command(int id)
{
    char t[80];
    switch (id) {
    case IDM_NEW:
        if (!confirm_discard()) break;
        new_file("NONAME.C");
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
    case IDM_MAKE: if (compile_source()) link_program(); break;
    case IDM_RUN:
        if (compile_source() && link_program()) run_program();
        break;
    case IDM_SWAP: TileCommand(TILE_SWAP); break;
    case IDM_RESIZE: TileCommand(TILE_RESIZE); break;
    case IDM_KEYBD: TileCommand(TILE_KEYBOARD); break;
    case IDM_ABOUT:
        MessageBox(hmain, "TC32 0.2.10\nC, C++ and Java editor on the Neptune GDI.", "About TC32", MB_OK);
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
        int i, mh = msg_height();
        p.x = (short)LOWORD(l); p.y = (short)HIWORD(l);
        for (i = 0; i < NTOOLS; i++) {
            if (!tools[i].label) continue;
            tool_rect(i, &r);
            if (PtInRect(&r, p)) { tool_down = i; InvalidateRect(h, &r, FALSE); SetCapture(h); return 0; }
        }
        if (mh) {
            GetClientRect(h, &r);
            r.bottom -= STATH; r.top = r.bottom - mh;
            if (PtInRect(&r, p)) {
                int k = (p.y - r.top - 2) / CH;
                if (k >= 0 && k < msg_n) {
                    msg_sel = k;
                    InvalidateRect(h, &r, FALSE);
                    if (msgline[k] > 0) goto_line(msgline[k]);
                }
                if (p.x > r.right - 14 && p.y < r.top + 14) { msg_open = 0; relayout(); InvalidateRect(h, 0, TRUE); }
            }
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
    new_file("NONAME.C");
    if (cmd && cmd[0]) load_file(cmd);
    else {
        static const char sample[] =
            "/* Welcome to TC32: edit here, then Compile, Make and Run. */\n"
            "#include <stdio.h>\n\n"
            "int main(void)\n{\n    printf(\"Hello, Neptune!\\n\");\n    return 0;\n}\n";
        memcpy(buf, sample, sizeof sample - 1);
        len = (int)sizeof sample - 1;
        buf[len] = 0;
        nlines = count_lines();
    }
    hmain = CreateWindow("TC32", "TC32", WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, 0, LoadMenu(inst, MAKEINTRESOURCE(IDR_MAIN)), inst, 0);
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
