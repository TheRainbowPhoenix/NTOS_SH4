/* The common controls of Neptune (COMCTL32 in spirit): toolbar, tab, tree view, list view, trackbar, up-down and the
 * drop-down combo box.  Each control keeps its state in a heap block hung on GWL_USERDATA and talks to its parent with
 * WM_COMMAND (id | code << 16), see sdk/include/commctrl.h.  Written in the sh4cc subset: small functions, window
 * procedures are thin switches. */
#include "w32.h"
#include <commctrl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MX(l) ((int)(short)LOWORD(l))
#define MY(l) ((int)(short)HIWORD(l))

static void note(HWND h, int code)
{
    HWND p = GetParent(h);
    if (p) SendMessage(p, WM_COMMAND, MAKELONG(GetWindowLong(h, GWL_ID), code), (LPARAM)h);
}
static void *state(HWND h, int size)
{
    void *d = (void *)GetWindowLong(h, GWL_USERDATA);
    if (!d) {
        d = calloc(1, size);
        SetWindowLong(h, GWL_USERDATA, (long)d);
    }
    return d;
}
static void freestate(HWND h)
{
    void *d = (void *)GetWindowLong(h, GWL_USERDATA);
    if (d) free(d);
    SetWindowLong(h, GWL_USERDATA, 0);
}
static void fillc(HDC dc, int x, int y, int w, int hh, int color)
{
    RECT r;
    r.left = x; r.top = y; r.right = x + w; r.bottom = y + hh;
    FillRect(dc, &r, w32_sys_brush(color));
}
static int tw(HDC dc, const char *s)
{
    SIZE z;
    GetTextExtentPoint(dc, s, (int)strlen(s), &z);
    return z.cx;
}
static void fit(HDC dc, const char *s, int maxw, char *out, int cap)     /* s, cut short until it fits maxw pixels */
{
    int n;
    strncpy(out, s, cap - 1);
    out[cap - 1] = 0;
    n = (int)strlen(out);
    while (n > 0 && tw(dc, out) > maxw) out[--n] = 0;
}
static void dot_h(HDC dc, int x0, int x1, int y)
{
    int x;
    for (x = x0; x < x1; x += 2) SetPixel(dc, x, y, GetSysColor(COLOR_BTNSHADOW));
}
static void dot_v(HDC dc, int x, int y0, int y1)
{
    int y;
    for (y = y0; y < y1; y += 2) SetPixel(dc, x, y, GetSysColor(COLOR_BTNSHADOW));
}
static void arrow_down(HDC dc, int cx, int y, int color)     /* 5 wide triangle pointing down */
{
    fillc(dc, cx - 2, y, 5, 1, color);
    fillc(dc, cx - 1, y + 1, 3, 1, color);
    fillc(dc, cx, y + 2, 1, 1, color);
}
static void arrow_up(HDC dc, int cx, int y, int color)
{
    fillc(dc, cx, y, 1, 1, color);
    fillc(dc, cx - 1, y + 1, 3, 1, color);
    fillc(dc, cx - 2, y + 2, 5, 1, color);
}

/* ======================================================================== toolbar */
#define TB_MAX 32
typedef struct { int bmp, id, state, style, x, w; } TBBtn;
typedef struct { int strip, n, down, inside; TBBtn b[TB_MAX]; } Toolbar;

static int tb_hit(Toolbar *t, int x, int y)
{
    int i;
    if (y < 2 || y >= 24) return -1;
    for (i = 0; i < t->n; i++)
        if (t->b[i].style != TBSTYLE_SEP && x >= t->b[i].x && x < t->b[i].x + t->b[i].w) return i;
    return -1;
}
static int tb_find(Toolbar *t, int id)
{
    int i;
    for (i = 0; i < t->n; i++) if (t->b[i].style != TBSTYLE_SEP && t->b[i].id == id) return i;
    return -1;
}
static void tb_add(Toolbar *t, const TBBUTTON *s)
{
    TBBtn *b;
    if (t->n >= TB_MAX) return;
    b = &t->b[t->n];
    b->bmp = s->iBitmap; b->id = s->idCommand; b->state = s->fsState; b->style = s->fsStyle;
    b->x = t->n ? t->b[t->n - 1].x + t->b[t->n - 1].w : 2;
    b->w = s->fsStyle == TBSTYLE_SEP ? 8 : 24;
    t->n++;
}
static void tb_paint(HWND h, Toolbar *t)
{
    PAINTSTRUCT ps;
    RECT c, r;
    int i, dn, x, y;
    HDC dc = BeginPaint(h, &ps);
    GetClientRect(h, &c);
    FillRect(dc, &c, w32_sys_brush(COLOR_BTNFACE));
    fillc(dc, 0, c.bottom - 1, c.right, 1, COLOR_BTNSHADOW);
    for (i = 0; i < t->n; i++) {
        TBBtn *b = &t->b[i];
        if (b->style == TBSTYLE_SEP) continue;
        dn = (b->state & TBSTATE_CHECKED) || (t->down == i && t->inside);
        r.left = b->x; r.top = 2; r.right = b->x + b->w; r.bottom = 24;
        w32_draw_frame3d(dc, &r, dn);
        DrawStripImage(dc, b->x + 4 + dn, 5 + dn, t->strip, b->bmp);
        if (!(b->state & TBSTATE_ENABLED))                     /* grayed: wash every other pixel with the face colour */
            for (y = 0; y < 16; y++)
                for (x = (y & 1); x < 16; x += 2) SetPixel(dc, b->x + 4 + x, 5 + y, GetSysColor(COLOR_BTNFACE));
    }
    EndPaint(h, &ps);
}
static void tb_up(HWND h, Toolbar *t, int x, int y)
{
    int i = t->down, ok = t->inside && tb_hit(t, x, y) == i;
    HWND p = GetParent(h);
    t->down = -1;
    ReleaseCapture();
    if (i >= 0 && ok) {
        if (t->b[i].style == TBSTYLE_CHECK) t->b[i].state ^= TBSTATE_CHECKED;
        InvalidateRect(h, 0, FALSE);
        UpdateWindow(h);
        if (p) SendMessage(p, WM_COMMAND, MAKELONG(t->b[i].id, 0), (LPARAM)h);
    } else InvalidateRect(h, 0, FALSE);
}
static LRESULT FAR PASCAL toolbar_proc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    Toolbar *t = (Toolbar *)state(h, sizeof(Toolbar));
    int i;
    if (!t) return DefWindowProc(h, msg, w, l);
    switch (msg) {
    case WM_PAINT: tb_paint(h, t); return 0;
    case WM_ERASEBKGND: return 1;
    case TB_SETSTRIP: t->strip = (int)w; InvalidateRect(h, 0, FALSE); return 0;
    case TB_ADDBUTTON: tb_add(t, (const TBBUTTON *)l); InvalidateRect(h, 0, FALSE); return 0;
    case TB_BUTTONCOUNT: return t->n;
    case TB_ENABLEBUTTON:
        i = tb_find(t, (int)w);
        if (i < 0) return 0;
        if (l) t->b[i].state |= TBSTATE_ENABLED; else t->b[i].state &= ~TBSTATE_ENABLED;
        InvalidateRect(h, 0, FALSE);
        return 1;
    case TB_CHECKBUTTON:
        i = tb_find(t, (int)w);
        if (i < 0) return 0;
        if (l) t->b[i].state |= TBSTATE_CHECKED; else t->b[i].state &= ~TBSTATE_CHECKED;
        InvalidateRect(h, 0, FALSE);
        return 1;
    case TB_ISBUTTONCHECKED:
        i = tb_find(t, (int)w);
        return i >= 0 && (t->b[i].state & TBSTATE_CHECKED) ? 1 : 0;
    case WM_LBUTTONDOWN:
        i = tb_hit(t, MX(l), MY(l));
        if (i >= 0 && (t->b[i].state & TBSTATE_ENABLED)) {
            t->down = i; t->inside = 1;
            SetCapture(h);
            InvalidateRect(h, 0, FALSE);
        }
        return 0;
    case WM_MOUSEMOVE:
        if (t->down >= 0) {
            int in = tb_hit(t, MX(l), MY(l)) == t->down;
            if (in != t->inside) { t->inside = in; InvalidateRect(h, 0, FALSE); }
        }
        return 0;
    case WM_LBUTTONUP:
        if (t->down >= 0) tb_up(h, t, MX(l), MY(l));
        return 0;
    case WM_DESTROY: freestate(h); return 0;
    }
    return DefWindowProc(h, msg, w, l);
}

/* ======================================================================== tab control */
#define TAB_MAX 16
#define TAB_H 20
typedef struct { char t[24]; long param; } TabItem;
typedef struct { int n, sel; TabItem it[TAB_MAX]; } Tab;

static int tab_w(HDC dc, Tab *t, int i) { return tw(dc, t->it[i].t) + 16; }
static int tab_hit(HWND h, Tab *t, int x, int y)
{
    HDC dc = GetDC(h);
    int i, px = 2, hit = -1;
    if (y >= 0 && y < TAB_H)
        for (i = 0; i < t->n; i++) {
            int wd = tab_w(dc, t, i);
            if (x >= px && x < px + wd) { hit = i; break; }
            px += wd;
        }
    ReleaseDC(h, dc);
    return hit;
}
static void tab_one(HDC dc, Tab *t, int i, int x, int wd, int sel)
{
    int top = sel ? 0 : 2, l = sel ? x - 2 : x, r = sel ? x + wd + 2 : x + wd;
    fillc(dc, l, top, r - l, TAB_H - 1 - top, COLOR_BTNFACE);
    fillc(dc, l, top + 1, 1, TAB_H - 2 - top, COLOR_BTNHIGHLIGHT);
    fillc(dc, l + 1, top, r - l - 2, 1, COLOR_BTNHIGHLIGHT);
    fillc(dc, r - 1, top + 1, 1, TAB_H - 2 - top, COLOR_BTNSHADOW);
    if (sel) fillc(dc, l + 1, TAB_H - 2, r - l - 2, 2, COLOR_BTNFACE);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(COLOR_BTNTEXT));
    TextOut(dc, x + 8, sel ? 3 : 5, t->it[i].t, (int)strlen(t->it[i].t));
}
static void tab_paint(HWND h, Tab *t)
{
    PAINTSTRUCT ps;
    RECT c, r;
    int i, px = 2, selx = 0, selw = 0;
    HDC dc = BeginPaint(h, &ps);
    GetClientRect(h, &c);
    FillRect(dc, &c, w32_sys_brush(COLOR_BTNFACE));
    r.left = 0; r.top = TAB_H - 2; r.right = c.right; r.bottom = c.bottom;
    w32_draw_frame3d(dc, &r, 0);
    for (i = 0; i < t->n; i++) {
        int wd = tab_w(dc, t, i);
        if (i == t->sel) { selx = px; selw = wd; }
        else tab_one(dc, t, i, px, wd, 0);
        px += wd;
    }
    if (t->sel >= 0 && t->sel < t->n) tab_one(dc, t, t->sel, selx, selw, 1);
    EndPaint(h, &ps);
}
static void tab_set(HWND h, Tab *t, int i, int notify)
{
    if (i < 0 || i >= t->n || i == t->sel) return;
    t->sel = i;
    InvalidateRect(h, 0, FALSE);
    if (notify) note(h, TCN_SELCHANGE);
}
static LRESULT tab_msg(HWND h, Tab *t, UINT msg, WPARAM w, LPARAM l)
{
    int i;
    switch (msg) {
    case TCM_INSERTITEM: {
        const TCITEM *ti = (const TCITEM *)l;
        int at = (int)w;
        if (t->n >= TAB_MAX) return -1;
        if (at < 0 || at > t->n) at = t->n;
        memmove(t->it + at + 1, t->it + at, (t->n - at) * sizeof t->it[0]);
        strncpy(t->it[at].t, ti->pszText ? ti->pszText : "", 23);
        t->it[at].t[23] = 0;
        t->it[at].param = ti->lParam;
        if (t->n == 0) t->sel = 0; else if (t->sel >= at) t->sel++;
        t->n++;
        InvalidateRect(h, 0, FALSE);
        return at;
    }
    case TCM_DELETEITEM:
        i = (int)w;
        if (i < 0 || i >= t->n) return 0;
        memmove(t->it + i, t->it + i + 1, (t->n - i - 1) * sizeof t->it[0]);
        t->n--;
        if (t->sel >= t->n) t->sel = t->n - 1;
        InvalidateRect(h, 0, FALSE);
        return 1;
    case TCM_GETCURSEL: return t->n ? t->sel : -1;
    case TCM_SETCURSEL: tab_set(h, t, (int)w, 0); return 0;
    case TCM_GETITEMCOUNT: return t->n;
    case TCM_GETITEMPARAM: return (int)w >= 0 && (int)w < t->n ? t->it[w].param : 0;
    case TCM_ADJUSTRECT: {
        RECT *r = (RECT *)l;
        r->left += 4; r->top += TAB_H + 2; r->right -= 4; r->bottom -= 4;
        return 0;
    }
    }
    return 0;
}
static LRESULT FAR PASCAL tab_proc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    Tab *t = (Tab *)state(h, sizeof(Tab));
    if (!t) return DefWindowProc(h, msg, w, l);
    switch (msg) {
    case WM_PAINT: tab_paint(h, t); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_LBUTTONDOWN: SetFocus(h); tab_set(h, t, tab_hit(h, t, MX(l), MY(l)), 1); return 0;
    case WM_GETDLGCODE: return 1;
    case WM_KEYDOWN:
        if (w == VK_LEFT) tab_set(h, t, t->sel - 1, 1);
        else if (w == VK_RIGHT) tab_set(h, t, t->sel + 1, 1);
        else return DefWindowProc(h, msg, w, l);
        return 0;
    case WM_DESTROY: freestate(h); return 0;
    case TCM_INSERTITEM: case TCM_DELETEITEM: case TCM_GETCURSEL: case TCM_SETCURSEL: case TCM_GETITEMCOUNT:
    case TCM_GETITEMPARAM: case TCM_ADJUSTRECT:
        return tab_msg(h, t, msg, w, l);
    }
    return DefWindowProc(h, msg, w, l);
}

/* ======================================================================== trackbar */
typedef struct { int lo, hi, pos, freq, drag; } Track;
#define TK_PAD 7

static int tk_x(HWND h, Track *k)                  /* x of the thumb centre */
{
    RECT r;
    int span, range = k->hi - k->lo;
    GetClientRect(h, &r);
    span = r.right - 2 * TK_PAD;
    return TK_PAD + (range > 0 ? (k->pos - k->lo) * span / range : 0);
}
static void tk_paint(HWND h, Track *k)
{
    PAINTSTRUCT ps;
    RECT c, r;
    int cx, i, range = k->hi - k->lo, span;
    HDC dc = BeginPaint(h, &ps);
    GetClientRect(h, &c);
    FillRect(dc, &c, w32_sys_brush(COLOR_BTNFACE));
    r.left = TK_PAD - 2; r.right = c.right - TK_PAD + 2; r.top = 9; r.bottom = 15;
    w32_draw_frame3d(dc, &r, 1);
    fillc(dc, r.left + 1, 10, r.right - r.left - 1, 5, COLOR_WINDOW);
    fillc(dc, r.left, 14, r.right - r.left, 1, COLOR_BTNHIGHLIGHT);
    span = c.right - 2 * TK_PAD;
    if (k->freq > 0 && range > 0)
        for (i = k->lo; i <= k->hi; i += k->freq) fillc(dc, TK_PAD + (i - k->lo) * span / range, 25, 1, 4, COLOR_WINDOWTEXT);
    cx = tk_x(h, k);
    r.left = cx - 5; r.right = cx + 6; r.top = 2; r.bottom = 23;
    w32_draw_frame3d(dc, &r, 0);
    EndPaint(h, &ps);
}
static void tk_set(HWND h, Track *k, int pos, int code)
{
    if (pos < k->lo) pos = k->lo;
    if (pos > k->hi) pos = k->hi;
    if (pos == k->pos && code == 0) return;
    k->pos = pos;
    InvalidateRect(h, 0, FALSE);
    if (code && GetParent(h)) SendMessage(GetParent(h), WM_HSCROLL, (WPARAM)code | ((WPARAM)(pos & 0xFFFF) << 16), (LPARAM)h);
}
static void tk_mouse(HWND h, Track *k, int x, int code)
{
    RECT r;
    int span, range = k->hi - k->lo;
    GetClientRect(h, &r);
    span = r.right - 2 * TK_PAD;
    if (span < 1) span = 1;
    tk_set(h, k, k->lo + ((x - TK_PAD) * range + span / 2) / span, code);
}
static LRESULT FAR PASCAL track_proc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    Track *k = (Track *)state(h, sizeof(Track));
    int page;
    if (!k) return DefWindowProc(h, msg, w, l);
    if (k->hi == 0 && k->lo == 0) k->hi = 100;
    page = (k->hi - k->lo) / 10;
    if (page < 1) page = 1;
    switch (msg) {
    case WM_PAINT: tk_paint(h, k); return 0;
    case WM_ERASEBKGND: return 1;
    case TBM_SETRANGE: k->lo = (int)(short)LOWORD(l); k->hi = (int)(short)HIWORD(l); if (k->hi <= k->lo) k->hi = k->lo + 1; tk_set(h, k, k->pos, 0); InvalidateRect(h, 0, FALSE); return 0;
    case TBM_SETPOS: tk_set(h, k, (int)l, 0); return 0;
    case TBM_GETPOS: return k->pos;
    case TBM_SETTICFREQ: k->freq = (int)w; InvalidateRect(h, 0, FALSE); return 0;
    case WM_LBUTTONDOWN: SetFocus(h); k->drag = 1; SetCapture(h); tk_mouse(h, k, MX(l), SB_THUMBTRACK); return 0;
    case WM_MOUSEMOVE: if (k->drag) tk_mouse(h, k, MX(l), SB_THUMBTRACK); return 0;
    case WM_LBUTTONUP:
        if (k->drag) { k->drag = 0; ReleaseCapture(); tk_mouse(h, k, MX(l), SB_THUMBPOSITION); }
        return 0;
    case WM_GETDLGCODE: return 1;
    case WM_KEYDOWN:
        if (w == VK_LEFT || w == VK_DOWN) tk_set(h, k, k->pos - 1, SB_THUMBPOSITION);
        else if (w == VK_RIGHT || w == VK_UP) tk_set(h, k, k->pos + 1, SB_THUMBPOSITION);
        else if (w == VK_PRIOR) tk_set(h, k, k->pos - page, SB_THUMBPOSITION);
        else if (w == VK_NEXT) tk_set(h, k, k->pos + page, SB_THUMBPOSITION);
        else if (w == VK_HOME) tk_set(h, k, k->lo, SB_THUMBPOSITION);
        else if (w == VK_END) tk_set(h, k, k->hi, SB_THUMBPOSITION);
        else return DefWindowProc(h, msg, w, l);
        return 0;
    case WM_DESTROY: freestate(h); return 0;
    }
    return DefWindowProc(h, msg, w, l);
}

/* ======================================================================== up-down */
typedef struct { int lo, hi, pos, hot, first; HWND buddy; } UpDown;

static void ud_show(UpDown *u)
{
    char b[16];
    if (u->buddy) { sprintf(b, "%d", u->pos); SetWindowText(u->buddy, b); }
}
static int ud_value(UpDown *u)
{
    char b[16];
    int v = u->pos;
    if (u->buddy) { GetWindowText(u->buddy, b, sizeof b); v = atoi(b); }
    if (v < u->lo) v = u->lo;
    if (v > u->hi) v = u->hi;
    return v;
}
static void ud_step(HWND h, UpDown *u, int d)
{
    int v = ud_value(u) + d;
    if (v < u->lo) v = u->lo;
    if (v > u->hi) v = u->hi;
    if (v == u->pos && !u->buddy) return;
    u->pos = v;
    ud_show(u);
    note(h, UDN_CHANGE);
}
static void ud_paint(HWND h, UpDown *u)
{
    PAINTSTRUCT ps;
    RECT c, r;
    int mid, col;
    HDC dc = BeginPaint(h, &ps);
    GetClientRect(h, &c);
    mid = c.bottom / 2;
    r.left = 0; r.right = c.right; r.top = 0; r.bottom = mid;
    w32_draw_frame3d(dc, &r, u->hot == 1);
    r.top = mid; r.bottom = c.bottom;
    w32_draw_frame3d(dc, &r, u->hot == -1);
    col = GetSysColor(COLOR_BTNTEXT);
    arrow_up(dc, c.right / 2 + (u->hot == 1), mid / 2 - 1 + (u->hot == 1), COLOR_BTNTEXT);
    arrow_down(dc, c.right / 2 + (u->hot == -1), mid + (c.bottom - mid) / 2 - 1 + (u->hot == -1), COLOR_BTNTEXT);
    (void)col;
    EndPaint(h, &ps);
}
static LRESULT FAR PASCAL updown_proc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    UpDown *u = (UpDown *)state(h, sizeof(UpDown));
    RECT c;
    if (!u) return DefWindowProc(h, msg, w, l);
    if (u->hi == 0 && u->lo == 0) u->hi = 100;
    switch (msg) {
    case WM_PAINT: ud_paint(h, u); return 0;
    case WM_ERASEBKGND: return 1;
    case UDM_SETRANGE: u->hi = (int)(short)LOWORD(l); u->lo = (int)(short)HIWORD(l); if (u->pos < u->lo) u->pos = u->lo; if (u->pos > u->hi) u->pos = u->hi; ud_show(u); return 0;
    case UDM_SETPOS: u->pos = (int)l; if (u->pos < u->lo) u->pos = u->lo; if (u->pos > u->hi) u->pos = u->hi; ud_show(u); return 0;
    case UDM_GETPOS: return ud_value(u);
    case UDM_SETBUDDY: u->buddy = (HWND)w; ud_show(u); return 0;
    case WM_LBUTTONDOWN:
        GetClientRect(h, &c);
        u->hot = MY(l) < c.bottom / 2 ? 1 : -1;
        SetCapture(h);
        ud_step(h, u, u->hot);
        SetTimer(h, 1, 400, 0);
        InvalidateRect(h, 0, FALSE);
        return 0;
    case WM_TIMER:
        if (u->hot) { SetTimer(h, 1, 80, 0); ud_step(h, u, u->hot); }
        return 0;
    case WM_LBUTTONUP:
        if (u->hot) { u->hot = 0; KillTimer(h, 1); ReleaseCapture(); InvalidateRect(h, 0, FALSE); }
        return 0;
    case WM_DESTROY: KillTimer(h, 1); freestate(h); return 0;
    }
    return DefWindowProc(h, msg, w, l);
}

/* ======================================================================== combo box (drop-down list) */
typedef struct { char **s; int n, cap, sel; } Combo;
#define CB_ROW 16
#define CB_MAXROWS 8

static void cb_paint(HWND h, Combo *c)
{
    PAINTSTRUCT ps;
    RECT r, b;
    HDC dc = BeginPaint(h, &ps);
    char txt[64];
    GetClientRect(h, &r);
    w32_draw_frame3d(dc, &r, 1);
    fillc(dc, 1, 1, r.right - 2, r.bottom - 2, COLOR_WINDOW);
    b.left = r.right - 17; b.right = r.right - 1; b.top = 1; b.bottom = r.bottom - 1;
    w32_draw_frame3d(dc, &b, 0);
    arrow_down(dc, b.left + 8, (b.top + b.bottom) / 2 - 1, COLOR_BTNTEXT);
    if (c->sel >= 0 && c->sel < c->n) {
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, GetSysColor(IsWindowEnabled(h) ? COLOR_WINDOWTEXT : COLOR_GRAYTEXT));
        fit(dc, c->s[c->sel], b.left - 6, txt, sizeof txt);
        TextOut(dc, 4, (r.bottom - 14) / 2, txt, (int)strlen(txt));
    }
    EndPaint(h, &ps);
}
static void cb_list(HDC dc, Combo *c, const RECT *box, int first, int rows, int hot)
{
    int k;
    char txt[64];
    FillRect(dc, box, w32_sys_brush(COLOR_WINDOW));
    FrameRect(dc, box, w32_sys_brush(COLOR_WINDOWFRAME));
    SetBkMode(dc, TRANSPARENT);
    for (k = 0; k < rows; k++) {
        int i = first + k, y = box->top + 1 + k * CB_ROW;
        if (i == hot) fillc(dc, box->left + 1, y, box->right - box->left - 2, CB_ROW, COLOR_HIGHLIGHT);
        SetTextColor(dc, GetSysColor(i == hot ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT));
        fit(dc, c->s[i], box->right - box->left - 8, txt, sizeof txt);
        TextOut(dc, box->left + 4, y + 1, txt, (int)strlen(txt));
    }
}
static int cb_pick(Combo *c, const RECT *box, int first, int rows, POINT p)
{
    int k;
    if (p.x <= box->left || p.x >= box->right || p.y <= box->top || p.y >= box->bottom - 1) return -1;
    k = (p.y - box->top - 1) / CB_ROW;
    return k < rows ? first + k : -1;
}
static int cb_key(Combo *c, int hot, WPARAM key, int *done)
{
    if (key == VK_ESCAPE) { *done = 2; return hot; }
    if (key == VK_RETURN) { *done = 1; return hot; }
    if (key == VK_DOWN && hot < c->n - 1) return hot + 1;
    if (key == VK_UP && hot > 0) return hot - 1;
    if (key == VK_HOME) return 0;
    if (key == VK_END) return c->n - 1;
    return hot;
}
static int cb_drop(HWND h, Combo *c)                 /* runs the drop-down; returns the chosen index or -1 */
{
    HDC dc = GetDC(0);
    RECT wr, box;
    MSG m;
    POINT p;
    int rows = c->n < CB_MAXROWS ? c->n : CB_MAXROWS, first = 0, hot = c->sel, done = 0, armed = 0, res = -1, sh, redraw = 1, ni;
    if (rows < 1) { ReleaseDC(0, dc); return -1; }
    GetWindowRect(h, &wr);
    sh = GetSystemMetrics(SM_CYWORK);
    box.left = wr.left; box.right = wr.right; box.top = wr.bottom - 1; box.bottom = box.top + rows * CB_ROW + 2;
    if (box.bottom > sh) { box.bottom = wr.top + 1; box.top = box.bottom - rows * CB_ROW - 2; }
    if (hot < 0) hot = 0;
    if (hot < first) first = hot;
    if (hot >= first + rows) first = hot - rows + 1;
    SetCapture(h);
    while (!done) {
        if (redraw) { cb_list(dc, c, &box, first, rows, hot); redraw = 0; }
        if (!GetMessage(&m, 0, 0, 0)) { PostQuitMessage((int)m.wParam); break; }
        p = m.pt;
        if (m.message == WM_MOUSEMOVE) {
            ni = cb_pick(c, &box, first, rows, p);
            if (ni >= 0 && ni != hot) { hot = ni; redraw = 1; }
            if (ni == first && first > 0) { first--; hot = first; redraw = 1; }                       /* hover on the edge rows scrolls */
            else if (ni == first + rows - 1 && first + rows < c->n) { first++; hot = first + rows - 1; redraw = 1; }
        } else if (m.message == WM_LBUTTONDOWN) {
            ni = cb_pick(c, &box, first, rows, p);
            if (ni < 0) done = 2; else hot = ni;
            armed = 1;
        } else if (m.message == WM_LBUTTONUP) {
            ni = cb_pick(c, &box, first, rows, p);
            if (ni >= 0) { hot = ni; done = 1; }
            else if (armed) done = 2;
            armed = 1;                                   /* the release of the click that opened the list does not close it */
        } else if (m.message == WM_KEYDOWN) {
            ni = cb_key(c, hot, m.wParam, &done);
            if (ni != hot) { hot = ni; redraw = 1; if (hot < first) first = hot; if (hot >= first + rows) first = hot - rows + 1; }
        } else {
            DispatchMessage(&m);
            if (m.message == WM_PAINT) redraw = 1;
        }
    }
    if (done == 1) res = hot;
    ReleaseCapture();
    ReleaseDC(0, dc);
    InvalidateRect(0, 0, TRUE);
    {
        HWND top = h;
        while (GetParent(top)) top = GetParent(top);
        InvalidateRect(top, 0, TRUE);
        SendMessage(top, WM_NCPAINT, 1, 0);
    }
    return res;
}
static void cb_choose(HWND h, Combo *c, int i)
{
    if (i < 0 || i >= c->n || i == c->sel) return;
    c->sel = i;
    InvalidateRect(h, 0, FALSE);
    note(h, CBN_SELCHANGE);
}
static void cb_open(HWND h, Combo *c)
{
    SetFocus(h);
    cb_choose(h, c, cb_drop(h, c));
}
static LRESULT cb_msg(HWND h, Combo *c, UINT msg, WPARAM w, LPARAM l)
{
    int i;
    switch (msg) {
    case CB_ADDSTRING: {
        char *s;
        if (c->n >= c->cap) {
            int nc = c->cap ? c->cap * 2 : 8;
            char **ns = (char **)realloc(c->s, nc * sizeof *ns);
            if (!ns) return -1;
            c->s = ns; c->cap = nc;
        }
        s = (char *)malloc(strlen((const char *)l) + 1);
        if (!s) return -1;
        strcpy(s, (const char *)l);
        c->s[c->n] = s;
        InvalidateRect(h, 0, FALSE);
        return c->n++;
    }
    case CB_RESETCONTENT:
        for (i = 0; i < c->n; i++) free(c->s[i]);
        c->n = 0; c->sel = -1;
        InvalidateRect(h, 0, FALSE);
        return 0;
    case CB_GETCOUNT: return c->n;
    case CB_GETCURSEL: return c->sel;
    case CB_SETCURSEL: c->sel = (int)w >= 0 && (int)w < c->n ? (int)w : -1; InvalidateRect(h, 0, FALSE); return c->sel;
    case CB_GETLBTEXT:
        if ((int)w < 0 || (int)w >= c->n) return -1;
        strcpy((char *)l, c->s[w]);
        return (LRESULT)strlen(c->s[w]);
    }
    return 0;
}
static LRESULT FAR PASCAL combo_proc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    Combo *c = (Combo *)state(h, sizeof(Combo));
    if (!c) return DefWindowProc(h, msg, w, l);
    switch (msg) {
    case WM_PAINT: cb_paint(h, c); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_LBUTTONDOWN: if (IsWindowEnabled(h)) cb_open(h, c); return 0;
    case WM_GETDLGCODE: return 1;
    case WM_KEYDOWN:
        if (w == VK_F4 || w == VK_SPACE || w == VK_RETURN) cb_open(h, c);
        else if (w == VK_DOWN) cb_choose(h, c, c->sel + 1);
        else if (w == VK_UP) cb_choose(h, c, c->sel - 1);
        else return DefWindowProc(h, msg, w, l);
        return 0;
    case WM_DESTROY: cb_msg(h, c, CB_RESETCONTENT, 0, 0); free(c->s); freestate(h); return 0;
    case CB_ADDSTRING: case CB_RESETCONTENT: case CB_GETCOUNT: case CB_GETCURSEL: case CB_SETCURSEL: case CB_GETLBTEXT:
        return cb_msg(h, c, msg, w, l);
    }
    return DefWindowProc(h, msg, w, l);
}

/* ======================================================================== tree view */
#define TV_IH 18
typedef struct { char t[40]; int parent, child, last, next, img, haschild, open, used; long param; } TNode;
typedef struct { TNode *n; int cap, sel, top, strip, lastexp, lastitem; DWORD lastclick; HWND ed; int edit; WNDPROC edold; char edsave[40]; } Tree;

static TNode *tn(Tree *t, int i) { return &t->n[i]; }
static int tv_ok(Tree *t, int i) { return i > 0 && i < t->cap && t->n[i].used; }
static int tv_alloc(Tree *t)
{
    int i;
    for (i = 1; i < t->cap; i++) if (!t->n[i].used) return i;
    {
        int nc = t->cap ? t->cap * 2 : 32;
        TNode *nn = (TNode *)realloc(t->n, nc * sizeof(TNode));
        if (!nn) return 0;
        memset(nn + t->cap, 0, (nc - t->cap) * sizeof(TNode));
        t->n = nn;
        i = t->cap ? t->cap : 1;
        t->cap = nc;
        t->n[0].used = 1; t->n[0].open = 1;
        return i;
    }
}
static int tv_insert(Tree *t, const TVINSERTSTRUCT *s)
{
    int i, p = s->hParent, a = s->hInsertAfter;
    if (!t->cap) { tv_alloc(t); }
    if (p != 0 && !tv_ok(t, p)) return 0;
    i = tv_alloc(t);
    if (!i) return 0;
    memset(tn(t, i), 0, sizeof(TNode));
    strncpy(tn(t, i)->t, s->pszText ? s->pszText : "", 39);
    tn(t, i)->parent = p; tn(t, i)->img = s->iImage; tn(t, i)->param = s->lParam;
    tn(t, i)->haschild = s->cChildren; tn(t, i)->used = 1;
    if (a == -1) {                                            /* first child */
        tn(t, i)->next = tn(t, p)->child;
        tn(t, p)->child = i;
        if (!tn(t, i)->next) tn(t, p)->last = i;
    } else if (a == 0 || !tv_ok(t, a) || tn(t, a)->parent != p) {   /* last child */
        if (tn(t, p)->last) tn(t, tn(t, p)->last)->next = i; else tn(t, p)->child = i;
        tn(t, p)->last = i;
    } else {
        tn(t, i)->next = tn(t, a)->next;
        tn(t, a)->next = i;
        if (tn(t, p)->last == a) tn(t, p)->last = i;
    }
    return i;
}
static void tv_free(Tree *t, int i)                           /* a node and everything below it */
{
    int c = tn(t, i)->child;
    while (c) { int nx = tn(t, c)->next; tv_free(t, c); c = nx; }
    tn(t, i)->used = 0;
}
static void tv_delete(Tree *t, int i)
{
    int p, c, prev = 0;
    if (i == 0) {
        c = tn(t, 0)->child;
        while (c) { int nx = tn(t, c)->next; tv_free(t, c); c = nx; }
        tn(t, 0)->child = tn(t, 0)->last = 0;
        t->sel = 0; t->top = 0;
        return;
    }
    if (!tv_ok(t, i)) return;
    p = tn(t, i)->parent;
    for (c = tn(t, p)->child; c && c != i; c = tn(t, c)->next) prev = c;
    if (prev) tn(t, prev)->next = tn(t, i)->next; else tn(t, p)->child = tn(t, i)->next;
    if (tn(t, p)->last == i) tn(t, p)->last = prev;
    {
        int s;                                               /* a selection inside the deleted subtree moves to the parent */
        for (s = t->sel; s; s = tn(t, s)->parent) if (s == i) { t->sel = p; break; }
    }
    tv_free(t, i);
}
static int tv_depth(Tree *t, int i)
{
    int d = 0;
    while (tn(t, i)->parent) { d++; i = tn(t, i)->parent; }
    return d;
}
static int tv_nextvis(Tree *t, int i)
{
    if (tn(t, i)->open && tn(t, i)->child) return tn(t, i)->child;
    while (i) {
        if (tn(t, i)->next) return tn(t, i)->next;
        i = tn(t, i)->parent;
    }
    return 0;
}
static int tv_prevvis(Tree *t, int i)
{
    int k, prev = 0;
    for (k = tn(t, 0)->child; k && k != i; k = tv_nextvis(t, k)) prev = k;
    return k == i ? prev : 0;
}
static int tv_rowof(Tree *t, int i)
{
    int k, r = 0;
    for (k = tn(t, 0)->child; k; k = tv_nextvis(t, k), r++) if (k == i) return r;
    return -1;
}
static int tv_rows(Tree *t)
{
    int k, r = 0;
    for (k = tn(t, 0)->child; k; k = tv_nextvis(t, k)) r++;
    return r;
}
static int tv_page(HWND h)
{
    RECT r;
    GetClientRect(h, &r);
    return r.bottom / TV_IH > 0 ? r.bottom / TV_IH : 1;
}
static void tv_fix(HWND h, Tree *t)                           /* keep the selection in view, update the scroll bar */
{
    int rows = tv_rows(t), page = tv_page(h), sr = t->sel ? tv_rowof(t, t->sel) : -1;
    SCROLLINFO si;
    if (sr >= 0 && sr < t->top) t->top = sr;
    if (sr >= t->top + page) t->top = sr - page + 1;
    if (t->top > rows - page) t->top = rows - page;
    if (t->top < 0) t->top = 0;
    if (GetWindowLong(h, GWL_STYLE) & WS_VSCROLL) {
        si.cbSize = sizeof si; si.fMask = SIF_ALL | SIF_DISABLENOSCROLL;
        si.nMin = 0; si.nMax = rows > 0 ? rows - 1 : 0; si.nPage = (UINT)page; si.nPos = t->top; si.nTrackPos = 0;
        SetScrollInfo(h, SB_VERT, &si, TRUE);
    }
    InvalidateRect(h, 0, FALSE);
}
#define TV_CX(d) ((d) * 16 + 8)
static int tv_has(Tree *t, int i) { return tn(t, i)->child || tn(t, i)->haschild; }
static void tv_box(HDC dc, int cx, int cy, int open)
{
    fillc(dc, cx - 4, cy - 4, 9, 9, COLOR_BTNSHADOW);
    fillc(dc, cx - 3, cy - 3, 7, 7, COLOR_WINDOW);
    fillc(dc, cx - 2, cy, 5, 1, COLOR_WINDOWTEXT);
    if (!open) fillc(dc, cx, cy - 2, 1, 5, COLOR_WINDOWTEXT);
}
static void tv_lines(Tree *t, HDC dc, int i, int d, int y)
{
    int cy = y + TV_IH / 2, a = i, k;
    if (d > 0) {
        dot_h(dc, TV_CX(d), TV_CX(d) + 8, cy);
        dot_v(dc, TV_CX(d), y, tn(t, i)->next ? y + TV_IH : cy + 1);
        a = tn(t, i)->parent;
        for (k = d - 1; k >= 1; k--) {                      /* the vertical lines of the ancestors that continue below */
            if (tn(t, a)->next) dot_v(dc, TV_CX(k), y, y + TV_IH);
            a = tn(t, a)->parent;
        }
    }
    if (tv_has(t, i)) tv_box(dc, TV_CX(d), cy, tn(t, i)->open);
}
static void tv_row(HWND h, Tree *t, HDC dc, int i, int y, int width)
{
    int d = tv_depth(t, i), x = TV_CX(d) + 8, tx, w;
    SIZE z;
    RECT r;
    tv_lines(t, dc, i, d, y);
    if (t->strip) DrawStripImage(dc, x, y + 1, t->strip, tn(t, i)->img);
    tx = x + (t->strip ? 19 : 2);
    GetTextExtentPoint(dc, tn(t, i)->t, (int)strlen(tn(t, i)->t), &z);
    w = z.cx + 4;
    r.left = tx - 2; r.right = tx - 2 + w; r.top = y + 1; r.bottom = y + TV_IH - 1;
    if (i == t->sel) {
        FillRect(dc, &r, w32_sys_brush(GetFocus() == h ? COLOR_HIGHLIGHT : COLOR_BTNSHADOW));
        SetTextColor(dc, GetSysColor(COLOR_HIGHLIGHTTEXT));
    } else SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
    TextOut(dc, tx, y + 2, tn(t, i)->t, (int)strlen(tn(t, i)->t));
    (void)width;
}
static void tv_paint(HWND h, Tree *t)
{
    PAINTSTRUCT ps;
    RECT c;
    int k, r = 0;
    HDC dc = BeginPaint(h, &ps);
    GetClientRect(h, &c);
    FillRect(dc, &c, w32_sys_brush(COLOR_WINDOW));
    SetBkMode(dc, TRANSPARENT);
    if (t->cap)
        for (k = tn(t, 0)->child; k; k = tv_nextvis(t, k), r++) {
            if (r < t->top) continue;
            if ((r - t->top) * TV_IH >= c.bottom) break;
            tv_row(h, t, dc, k, (r - t->top) * TV_IH, c.right);
        }
    EndPaint(h, &ps);
}
static void tv_select(HWND h, Tree *t, int i, int notify)
{
    int p;
    if (i && !tv_ok(t, i)) return;
    for (p = i ? tn(t, i)->parent : 0; p; p = tn(t, p)->parent) tn(t, p)->open = 1;
    if (t->sel == i) { tv_fix(h, t); return; }
    t->sel = i;
    tv_fix(h, t);
    if (notify) note(h, TVN_SELCHANGED);
}
static void tv_expand(HWND h, Tree *t, int i, int code)
{
    int s;
    if (!tv_ok(t, i)) return;
    if (code == TVE_TOGGLE) code = tn(t, i)->open ? TVE_COLLAPSE : TVE_EXPAND;
    if (code == TVE_EXPAND) {
        if (tn(t, i)->open) return;
        t->lastexp = i;
        note(h, TVN_ITEMEXPANDING);                         /* the application adds the children now */
        if (!tv_ok(t, i)) return;
        if (!tn(t, i)->child) { tn(t, i)->haschild = 0; tv_fix(h, t); return; }
        tn(t, i)->open = 1;
    } else {
        if (!tn(t, i)->open) return;
        tn(t, i)->open = 0;
        for (s = t->sel; s; s = tn(t, s)->parent)           /* the selection was inside: it moves to the collapsed item */
            if (s == i) { if (t->sel != i) { t->sel = i; note(h, TVN_SELCHANGED); } break; }
    }
    tv_fix(h, t);
}
static int tv_hit(HWND h, Tree *t, int x, int y, int *onbox)
{
    int row = t->top + y / TV_IH, k, r = 0;
    *onbox = 0;
    if (y < 0 || !t->cap) return 0;
    for (k = tn(t, 0)->child; k; k = tv_nextvis(t, k), r++)
        if (r == row) {
            int cx = TV_CX(tv_depth(t, k));
            if (tv_has(t, k) && x >= cx - 5 && x <= cx + 5) *onbox = 1;
            return k;
        }
    (void)h;
    return 0;
}
#define TVM_ENDEDIT (WM_USER + 0x6F)                           /* private: wParam 1 accept, 0 cancel */
static LRESULT FAR PASCAL tv_edproc(HWND e, UINT msg, WPARAM w, LPARAM l)
{
    HWND tree = GetParent(e);
    Tree *t = (Tree *)GetWindowLong(tree, GWL_USERDATA);
    WNDPROC old = t ? t->edold : 0;
    if (!old) return DefWindowProc(e, msg, w, l);
    if (msg == WM_KEYDOWN && (w == VK_RETURN || w == VK_ESCAPE)) { PostMessage(tree, TVM_ENDEDIT, w == VK_RETURN, 0); return 0; }
    if (msg == WM_CHAR && (w == 13 || w == 27)) return 0;
    if (msg == WM_KILLFOCUS) PostMessage(tree, TVM_ENDEDIT, 1, 0);
    return CallWindowProc(old, e, msg, w, l);
}
static int tv_rect(HWND h, Tree *t, int i, RECT *r)               /* the label of item i, if it is on screen */
{
    int k, row = 0, d = tv_depth(t, i), x;
    HDC dc;
    SIZE z;
    for (k = tn(t, 0)->child; k && k != i; k = tv_nextvis(t, k)) row++;
    if (!k || row < t->top) return 0;
    x = TV_CX(d) + 8 + (t->strip ? 19 : 2) - 2;
    dc = GetDC(h);
    GetTextExtentPoint(dc, tn(t, i)->t, (int)strlen(tn(t, i)->t), &z);
    ReleaseDC(h, dc);
    r->left = x; r->top = (row - t->top) * TV_IH; r->bottom = r->top + TV_IH; r->right = x + z.cx + 4;
    return 1;
}
static void tv_endedit(HWND h, Tree *t, int accept)
{
    char txt[64];
    int i = t->edit;
    HWND e = t->ed;
    if (!e) return;
    t->ed = 0; t->edit = 0;                                         /* before the destroy: its KILLFOCUS must not come back here */
    GetWindowText(e, txt, sizeof txt);
    t->edold = 0;
    DestroyWindow(e);
    SetFocus(h);
    if (accept && tv_ok(t, i) && txt[0] && strcmp(txt, tn(t, i)->t)) {
        strncpy(t->edsave, tn(t, i)->t, 39);
        strncpy(tn(t, i)->t, txt, 39); tn(t, i)->t[39] = 0;
        if (SendMessage(GetParent(h), WM_COMMAND, MAKELONG(GetWindowLong(h, GWL_ID), TVN_ENDLABELEDIT), (LPARAM)h))
            strcpy(tn(t, i)->t, t->edsave);
    }
    InvalidateRect(h, 0, TRUE);
}
static void tv_edit(HWND h, Tree *t, int i)
{
    RECT r, c;
    if (!tv_ok(t, i) || t->ed) return;
    tv_select(h, t, i, 0);
    if (SendMessage(GetParent(h), WM_COMMAND, MAKELONG(GetWindowLong(h, GWL_ID), TVN_BEGINLABELEDIT), (LPARAM)h)) return;
    if (!tv_rect(h, t, i, &r)) return;
    GetClientRect(h, &c);
    if (r.right < r.left + 60) r.right = r.left + 60;
    if (r.right > c.right - 2) r.right = c.right - 2;
    t->edit = i;
    t->ed = CreateWindow("EDIT", tn(t, i)->t, WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, r.left, r.top, r.right - r.left, TV_IH, h, (HMENU)0x7001, 0, 0);
    if (!t->ed) { t->edit = 0; return; }
    t->edold = (WNDPROC)GetWindowLong(t->ed, GWL_WNDPROC);
    SetWindowLong(t->ed, GWL_WNDPROC, (long)tv_edproc);
    SetFocus(t->ed);
    SendMessage(t->ed, EM_SETSEL, 0, (LPARAM)strlen(tn(t, i)->t));
}
static void tv_click(HWND h, Tree *t, int x, int y)
{
    int box, i = tv_hit(h, t, x, y, &box);
    DWORD now = GetTickCount();
    if (t->ed) tv_endedit(h, t, 1);
    SetFocus(h);
    if (!i) return;
    if (box) { tv_expand(h, t, i, TVE_TOGGLE); return; }
    if (i == t->lastitem && now - t->lastclick < 700) {
        t->lastitem = 0;
        tv_expand(h, t, i, TVE_TOGGLE);
        note(h, TVN_DBLCLK);
        return;
    }
    if (i == t->sel && (GetWindowLong(h, GWL_STYLE) & TVS_EDITLABELS)) { t->lastitem = i; t->lastclick = now; tv_edit(h, t, i); return; }
    t->lastitem = i; t->lastclick = now;
    tv_select(h, t, i, 1);
}
static void tv_key(HWND h, Tree *t, WPARAM k)
{
    int s = t->sel, n, page = tv_page(h);
    if (!s) { tv_select(h, t, tn(t, 0)->child, 1); return; }
    if (k == VK_F2 && (GetWindowLong(h, GWL_STYLE) & TVS_EDITLABELS)) { tv_edit(h, t, s); return; }
    if (k == VK_DOWN) { n = tv_nextvis(t, s); if (n) tv_select(h, t, n, 1); }
    else if (k == VK_UP) { n = tv_prevvis(t, s); if (n) tv_select(h, t, n, 1); }
    else if (k == VK_HOME) tv_select(h, t, tn(t, 0)->child, 1);
    else if (k == VK_NEXT) { n = s; while (page-- > 0 && tv_nextvis(t, n)) n = tv_nextvis(t, n); tv_select(h, t, n, 1); }
    else if (k == VK_PRIOR) { n = s; while (page-- > 0 && tv_prevvis(t, n)) n = tv_prevvis(t, n); tv_select(h, t, n, 1); }
    else if (k == VK_RIGHT) {
        if (!tv_has(t, s)) return;
        if (!tn(t, s)->open) tv_expand(h, t, s, TVE_EXPAND);
        else if (tn(t, s)->child) tv_select(h, t, tn(t, s)->child, 1);
    } else if (k == VK_LEFT) {
        if (tn(t, s)->open) tv_expand(h, t, s, TVE_COLLAPSE);
        else if (tn(t, s)->parent) tv_select(h, t, tn(t, s)->parent, 1);
    } else if (k == VK_RETURN) note(h, TVN_DBLCLK);
}
static void tv_vscroll(HWND h, Tree *t, WPARAM w)
{
    int code = LOWORD(w), page = tv_page(h);
    if (code == SB_LINEUP) t->top--;
    else if (code == SB_LINEDOWN) t->top++;
    else if (code == SB_PAGEUP) t->top -= page - 1;
    else if (code == SB_PAGEDOWN) t->top += page - 1;
    else if (code == SB_THUMBTRACK || code == SB_THUMBPOSITION) t->top = (int)((unsigned)w >> 16);
    {
        int rows = tv_rows(t);
        if (t->top > rows - page) t->top = rows - page;
        if (t->top < 0) t->top = 0;
    }
    {
        int sel = t->sel;
        t->sel = 0;                                         /* do not drag the view back to the selection */
        tv_fix(h, t);
        t->sel = sel;
    }
}
static LRESULT tv_msg(HWND h, Tree *t, UINT msg, WPARAM w, LPARAM l)
{
    int i = (int)w;
    switch (msg) {
    case TVM_INSERTITEM: i = tv_insert(t, (const TVINSERTSTRUCT *)l); tv_fix(h, t); return i;
    case TVM_DELETEITEM: if (t->cap) { tv_delete(t, i); tv_fix(h, t); } return 1;
    case TVM_EXPAND: tv_expand(h, t, (int)l, i); return 1;
    case TVM_SELECTITEM: tv_select(h, t, i, 0); return 1;
    case TVM_ENSUREVISIBLE: tv_select(h, t, t->sel, 0); return 0;
    case TVM_GETLASTEXPAND: return t->lastexp;
    case TVM_SETIMAGES: t->strip = i; InvalidateRect(h, 0, FALSE); return 0;
    case TVM_GETNEXTITEM: {
        int it = (int)l;
        if (!t->cap) return 0;
        if (i == TVGN_ROOT) return tn(t, 0)->child;
        if (i == TVGN_CARET) return t->sel;
        if (it && !tv_ok(t, it)) return 0;
        if (i == TVGN_NEXT) return tn(t, it)->next;
        if (i == TVGN_PARENT) return tn(t, it)->parent;
        if (i == TVGN_CHILD) return tn(t, it)->child;
        return 0;
    }
    case TVM_GETITEMTEXT: if (!tv_ok(t, i)) return 0; strcpy((char *)l, tn(t, i)->t); return 1;
    case TVM_GETITEMPARAM: return tv_ok(t, i) ? tn(t, i)->param : 0;
    case TVM_SETITEMTEXT:
        if (!tv_ok(t, i)) return 0;
        strncpy(tn(t, i)->t, (const char *)l, 39);
        InvalidateRect(h, 0, FALSE);
        return 1;
    case TVM_EDITLABEL: tv_edit(h, t, i); return 0;
    case TVM_ENDEDIT: tv_endedit(h, t, i); return 0;
    case TVM_SETITEMIMAGE: if (tv_ok(t, i)) { tn(t, i)->img = (int)l; InvalidateRect(h, 0, FALSE); } return 0;
    }
    return 0;
}
static LRESULT FAR PASCAL tree_proc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    Tree *t = (Tree *)state(h, sizeof(Tree));
    if (!t) return DefWindowProc(h, msg, w, l);
    if (!t->cap) tv_alloc(t);
    switch (msg) {
    case WM_PAINT: tv_paint(h, t); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: tv_fix(h, t); return 0;
    case WM_LBUTTONDOWN: tv_click(h, t, MX(l), MY(l)); return 0;
    case WM_GETDLGCODE: return 4;
    case WM_SETFOCUS: case WM_KILLFOCUS: InvalidateRect(h, 0, FALSE); return 0;
    case WM_KEYDOWN: tv_key(h, t, w); return 0;
    case WM_VSCROLL: tv_vscroll(h, t, w); return 0;
    case WM_DESTROY: if (t->n) free(t->n); freestate(h); return 0;
    case TVM_INSERTITEM: case TVM_DELETEITEM: case TVM_EXPAND: case TVM_GETNEXTITEM: case TVM_SELECTITEM: case TVM_GETITEMTEXT:
    case TVM_GETITEMPARAM: case TVM_SETIMAGES: case TVM_GETLASTEXPAND: case TVM_SETITEMTEXT: case TVM_SETITEMIMAGE: case TVM_ENSUREVISIBLE: case TVM_EDITLABEL: case TVM_ENDEDIT:
        return tv_msg(h, t, msg, w, l);
    }
    return DefWindowProc(h, msg, w, l);
}

/* ======================================================================== list view */
#define LV_COLS 6
#define LV_IH 18
typedef struct { char *s[LV_COLS]; int img, sel; long param; } LItem;
typedef struct {
    LItem *it; int inited, n, cap, ncol, sel, top, strip, lastcol, sortcol, asc, hdown, lastitem, xoff, rsz, rsx, rsw;
    char cn[LV_COLS][24]; int cx[LV_COLS]; DWORD lastclick;
} LView;
typedef struct { int mode, hdr, cw, chh, cols, rows, lines, page; } Geo;

static int lv_total(LView *v) { int c, t = 0; for (c = 0; c < v->ncol; c++) t += v->cx[c]; return t; }
static void lv_geo(HWND h, LView *v, Geo *g)
{
    RECT r;
    int cwid, chgt;
    GetClientRect(h, &r);
    cwid = r.right; chgt = r.bottom;
    g->mode = (int)(GetWindowLong(h, GWL_STYLE) & LVS_TYPEMASK);
    g->hdr = g->mode == LVS_REPORT ? 18 : 0;
    g->chh = LV_IH; g->cw = 120;
    if (g->mode == LVS_REPORT) { int t = lv_total(v); g->cw = t > cwid ? t : cwid; }
    else if (g->mode == LVS_LIST) g->cw = 140;
    else if (g->mode == LVS_ICON) { g->cw = 72; g->chh = 46; }
    g->rows = (chgt - g->hdr) / g->chh;
    if (g->rows < 1) g->rows = 1;
    g->cols = g->mode == LVS_REPORT ? 1 : cwid / g->cw;
    if (g->cols < 1) g->cols = 1;
    if (g->mode == LVS_LIST) { g->lines = (v->n + g->rows - 1) / g->rows; g->page = cwid / g->cw > 0 ? cwid / g->cw : 1; }
    else { g->lines = (v->n + g->cols - 1) / g->cols; g->page = g->rows; }
}
static void lv_pos(Geo *g, LView *v, int i, int *x, int *y)
{
    if (g->mode == LVS_LIST) { *x = (i / g->rows - v->top) * g->cw; *y = (i % g->rows) * g->chh; }
    else { *x = (i % g->cols) * g->cw; *y = g->hdr + (i / g->cols - v->top) * g->chh; }
}
static void lv_bars(HWND h, LView *v, Geo *g)
{
    SCROLLINFO si;
    int bar = g->mode == LVS_LIST ? SB_HORZ : SB_VERT;
    si.cbSize = sizeof si; si.fMask = SIF_ALL | SIF_DISABLENOSCROLL;
    si.nMin = 0; si.nMax = g->lines > 0 ? g->lines - 1 : 0; si.nPage = (UINT)g->page; si.nPos = v->top; si.nTrackPos = 0;
    if (GetWindowLong(h, GWL_STYLE) & (bar == SB_VERT ? WS_VSCROLL : WS_HSCROLL)) SetScrollInfo(h, bar, &si, TRUE);
    if (g->mode == LVS_REPORT && (GetWindowLong(h, GWL_STYLE) & WS_HSCROLL)) {       /* report view scrolls sideways in pixels */
        RECT r;
        GetClientRect(h, &r);
        si.nMin = 0; si.nMax = lv_total(v) > 0 ? lv_total(v) - 1 : 0; si.nPage = (UINT)r.right; si.nPos = v->xoff;
        SetScrollInfo(h, SB_HORZ, &si, TRUE);
    }
}
static void lv_fix(HWND h, LView *v, int follow)
{
    Geo g;
    int line;
    lv_geo(h, v, &g);
    if (follow && v->sel >= 0) {
        line = g.mode == LVS_LIST ? v->sel / g.rows : v->sel / g.cols;
        if (line < v->top) v->top = line;
        if (line >= v->top + g.page) v->top = line - g.page + 1;
    }
    if (v->top > g.lines - g.page) v->top = g.lines - g.page;
    if (v->top < 0) v->top = 0;
    if (g.mode == LVS_REPORT) { RECT r; int mx; GetClientRect(h, &r); mx = lv_total(v) - r.right; if (v->xoff > mx) v->xoff = mx; if (v->xoff < 0) v->xoff = 0; } else v->xoff = 0;
    lv_bars(h, v, &g);
    InvalidateRect(h, 0, FALSE);
}
static const char *lv_text(LView *v, int i, int c) { return v->it[i].s[c] ? v->it[i].s[c] : ""; }
static void lv_header(HDC dc, LView *v, int width)
{
    int c, x = -v->xoff;
    RECT r;
    for (c = 0; c < v->ncol; c++) {
        char txt[24];
        r.left = x; r.right = x + v->cx[c]; r.top = 0; r.bottom = 18;
        w32_draw_frame3d(dc, &r, v->hdown == c);
        fit(dc, v->cn[c], v->cx[c] - 10, txt, sizeof txt);
        SetTextColor(dc, GetSysColor(COLOR_BTNTEXT));
        TextOut(dc, x + 5 + (v->hdown == c), 2 + (v->hdown == c), txt, (int)strlen(txt));
        if (v->sortcol == c) {
            if (v->asc) arrow_up(dc, x + v->cx[c] - 10, 7, COLOR_BTNSHADOW); else arrow_down(dc, x + v->cx[c] - 10, 7, COLOR_BTNSHADOW);
        }
        x += v->cx[c];
    }
    if (x < width) fillc(dc, x, 0, width - x, 18, COLOR_BTNFACE);
}
static void lv_item(HWND h, LView *v, Geo *g, HDC dc, int i, int x, int y)
{
    char txt[64];
    int tx = x + 2, big = g->mode == LVS_ICON, c, hl = v->it[i].sel;
    RECT r;
    COLORREF fg = GetSysColor(hl ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT);
    SetTextColor(dc, fg);
    if (big) {                                               /* a 16 pixel image over the label */
        int lw;
        fit(dc, lv_text(v, i, 0), g->cw - 4, txt, sizeof txt);
        lw = tw(dc, txt);
        if (v->strip) DrawStripImage(dc, x + (g->cw - 16) / 2, y + 6, v->strip, v->it[i].img);
        r.left = x + (g->cw - lw) / 2 - 2; r.right = r.left + lw + 4; r.top = y + 26; r.bottom = y + 42;
        if (hl) FillRect(dc, &r, w32_sys_brush(GetFocus() == h ? COLOR_HIGHLIGHT : COLOR_BTNSHADOW));
        TextOut(dc, r.left + 2, y + 27, txt, (int)strlen(txt));
        return;
    }
    if (g->mode == LVS_REPORT) tx -= v->xoff;
    if (v->strip) { DrawStripImage(dc, tx, y + 1, v->strip, v->it[i].img); tx += 19; }
    if (g->mode == LVS_REPORT) {
        r.left = x - v->xoff; r.right = r.left + g->cw; r.top = y; r.bottom = y + LV_IH;
        if (hl) FillRect(dc, &r, w32_sys_brush(GetFocus() == h ? COLOR_HIGHLIGHT : COLOR_BTNSHADOW));
        x = -v->xoff;
        for (c = 0; c < v->ncol; c++) {
            int cl = c == 0 ? tx : x + 4;
            fit(dc, lv_text(v, i, c), x + v->cx[c] - cl - 4, txt, sizeof txt);
            TextOut(dc, cl, y + 2, txt, (int)strlen(txt));
            x += v->cx[c];
        }
        return;
    }
    fit(dc, lv_text(v, i, 0), g->cw - (tx - x) - 6, txt, sizeof txt);
    r.left = tx - 2; r.right = tx + tw(dc, txt) + 2; r.top = y + 1; r.bottom = y + LV_IH - 1;
    if (hl) FillRect(dc, &r, w32_sys_brush(GetFocus() == h ? COLOR_HIGHLIGHT : COLOR_BTNSHADOW));
    TextOut(dc, tx, y + 2, txt, (int)strlen(txt));
}
static void lv_paint(HWND h, LView *v)
{
    PAINTSTRUCT ps;
    RECT c;
    Geo g;
    int i, first, last, x, y;
    HDC dc = BeginPaint(h, &ps);
    GetClientRect(h, &c);
    lv_geo(h, v, &g);
    FillRect(dc, &c, w32_sys_brush(COLOR_WINDOW));
    SetBkMode(dc, TRANSPARENT);
    if (g.mode == LVS_LIST) { first = v->top * g.rows; last = (v->top + g.page + 1) * g.rows; }
    else { first = v->top * g.cols; last = (v->top + g.rows + 1) * g.cols; }
    if (last > v->n) last = v->n;
    for (i = first; i < last; i++) {
        lv_pos(&g, v, i, &x, &y);
        if (x >= c.right || y >= c.bottom) continue;
        lv_item(h, v, &g, dc, i, x, y);
    }
    if (g.hdr) lv_header(dc, v, c.right);
    EndPaint(h, &ps);
}
static int lv_at(HWND h, LView *v, int px, int py)
{
    Geo g;
    int i, first, last, x, y;
    lv_geo(h, v, &g);
    if (py < g.hdr) return -1;
    if (g.mode == LVS_REPORT) px += v->xoff;
    if (g.mode == LVS_LIST) { first = v->top * g.rows; last = (v->top + g.page + 1) * g.rows; }
    else { first = v->top * g.cols; last = (v->top + g.rows + 1) * g.cols; }
    if (last > v->n) last = v->n;
    for (i = first; i < last; i++) {
        lv_pos(&g, v, i, &x, &y);
        if (px >= x && px < x + g.cw && py >= y && py < y + g.chh) return i;
    }
    return -1;
}
static void lv_setsel(HWND h, LView *v, int i, int notify)
{
    int k;
    if (i >= v->n) i = v->n - 1;
    if (i < 0 && v->sel < 0) return;
    for (k = 0; k < v->n; k++) v->it[k].sel = (k == i);
    if (i == v->sel) { InvalidateRect(h, 0, FALSE); return; }
    v->sel = i;
    lv_fix(h, v, 1);
    if (notify) note(h, LVN_ITEMCHANGED);
}
static int lv_colat(LView *v, int x)
{
    int c, e = -v->xoff;
    for (c = 0; c < v->ncol; c++) { e += v->cx[c]; if (x < e) return c; }
    return -1;
}
static int lv_edge(LView *v, int x)                            /* the column whose right edge is within a fingertip of x, or -1 */
{
    int c, e = -v->xoff;
    for (c = 0; c < v->ncol; c++) { e += v->cx[c]; if (x >= e - 5 && x <= e + 3) return c; }
    return -1;
}
static void lv_click(HWND h, LView *v, int x, int y, int dbl)
{
    int i;
    SetFocus(h);
    if (y < 18 && (GetWindowLong(h, GWL_STYLE) & LVS_TYPEMASK) == LVS_REPORT) {
        v->rsz = lv_edge(v, x);
        if (v->rsz >= 0) { v->rsx = x; v->rsw = v->cx[v->rsz]; SetCapture(h); return; }
        v->hdown = lv_colat(v, x);
        if (v->hdown >= 0) { SetCapture(h); InvalidateRect(h, 0, FALSE); }
        return;
    }
    i = lv_at(h, v, x, y);
    if (i < 0) return;
    if (dbl || (i == v->lastitem && GetTickCount() - v->lastclick < 700)) {
        v->lastitem = -1;
        lv_setsel(h, v, i, 1);
        note(h, LVN_ITEMACTIVATE);
        return;
    }
    v->lastitem = i; v->lastclick = GetTickCount();
    lv_setsel(h, v, i, 1);
}
static void lv_move(HWND h, LView *v, int x)
{
    int w;
    if (v->rsz < 0) return;
    w = v->rsw + x - v->rsx;
    if (w < 16) w = 16;
    if (w > 600) w = 600;
    if (w != v->cx[v->rsz]) { v->cx[v->rsz] = w; lv_fix(h, v, 0); }
}
static void lv_up(HWND h, LView *v, int x, int y)
{
    int c = v->hdown;
    if (v->rsz >= 0) { lv_move(h, v, x); v->rsz = -1; ReleaseCapture(); InvalidateRect(h, 0, FALSE); return; }
    if (c < 0) return;
    v->hdown = -1;
    ReleaseCapture();
    InvalidateRect(h, 0, FALSE);
    if (y < 18 && lv_colat(v, x) == c) { v->lastcol = c; note(h, LVN_COLUMNCLICK); }
}
static void lv_key(HWND h, LView *v, WPARAM k)
{
    Geo g;
    int s = v->sel, step = 1;
    lv_geo(h, v, &g);
    if (v->n == 0) return;
    if (s < 0) { lv_setsel(h, v, 0, 1); return; }
    if (k == VK_RETURN) { note(h, LVN_ITEMACTIVATE); return; }
    if (k == VK_HOME) s = 0;
    else if (k == VK_END) s = v->n - 1;
    else if (k == VK_LEFT) s -= g.mode == LVS_LIST ? g.rows : 1;
    else if (k == VK_RIGHT) s += g.mode == LVS_LIST ? g.rows : 1;
    else if (k == VK_UP) s -= g.mode == LVS_LIST ? 1 : g.cols;
    else if (k == VK_DOWN) s += g.mode == LVS_LIST ? 1 : g.cols;
    else if (k == VK_PRIOR) s -= g.mode == LVS_LIST ? g.rows : g.rows * g.cols - g.cols;
    else if (k == VK_NEXT) s += g.mode == LVS_LIST ? g.rows : g.rows * g.cols - g.cols;
    else return;
    (void)step;
    if (s < 0) s = 0;
    if (s > v->n - 1) s = v->n - 1;
    lv_setsel(h, v, s, 1);
}
static void lv_scroll(HWND h, LView *v, UINT msg, WPARAM w)
{
    Geo g;
    int code = LOWORD(w);
    lv_geo(h, v, &g);
    if (msg == WM_HSCROLL && g.mode == LVS_REPORT) {
        RECT r;
        GetClientRect(h, &r);
        if (code == SB_LINEUP) v->xoff -= 16;
        else if (code == SB_LINEDOWN) v->xoff += 16;
        else if (code == SB_PAGEUP) v->xoff -= r.right - 16;
        else if (code == SB_PAGEDOWN) v->xoff += r.right - 16;
        else if (code == SB_THUMBTRACK || code == SB_THUMBPOSITION) v->xoff = (int)((unsigned)w >> 16);
        lv_fix(h, v, 0);
        return;
    }
    if (code == SB_LINEUP) v->top--;
    else if (code == SB_LINEDOWN) v->top++;
    else if (code == SB_PAGEUP) v->top -= g.page - 1;
    else if (code == SB_PAGEDOWN) v->top += g.page + 0 - 1;
    else if (code == SB_THUMBTRACK || code == SB_THUMBPOSITION) v->top = (int)((unsigned)w >> 16);
    lv_fix(h, v, 0);
}
static int lv_num(const char *s, long *out)                   /* digits with optional thousands commas; 0 if not a number */
{
    long n = 0;
    if (*s < '0' || *s > '9') return 0;
    while ((*s >= '0' && *s <= '9') || *s == ',') { if (*s != ',') n = n * 10 + (*s - '0'); s++; }
    *out = n;
    return 1;
}
static int lv_cmp(LView *v, int a, int b, int col)
{
    long x, y;
    const char *p = lv_text(v, a, col), *q = lv_text(v, b, col);
    if (lv_num(p, &x) && lv_num(q, &y) && x != y) return x < y ? -1 : 1;
    return stricmp(p, q);
}
static void lv_sort(HWND h, LView *v, int col, int asc)
{
    int i, j;
    v->sortcol = col; v->asc = asc;
    if (col < 0 || col >= LV_COLS) return;
    for (i = 1; i < v->n; i++) {                              /* stable insertion sort */
        LItem t;
        t = v->it[i];
        j = i - 1;
        while (j >= 0) {
            int c;
            LItem save;
            save = v->it[j + 1];
            v->it[j + 1] = t;                                  /* compare t (at j+1) with j */
            c = lv_cmp(v, j + 1, j, col);
            v->it[j + 1] = save;
            if (asc ? c >= 0 : c <= 0) break;
            v->it[j + 1] = v->it[j];
            j--;
        }
        v->it[j + 1] = t;
    }
    v->sel = -1;
    for (i = 0; i < v->n; i++) if (v->it[i].sel) v->sel = i;
    lv_fix(h, v, 1);
}
static int lv_add(LView *v, const LVITEM *s)
{
    int at = s->iItem;
    char *c;
    if (at < 0 || at > v->n) at = v->n;
    if (v->n >= v->cap) {
        int nc = v->cap ? v->cap * 2 : 32;
        LItem *ni = (LItem *)realloc(v->it, nc * sizeof(LItem));
        if (!ni) return -1;
        v->it = ni; v->cap = nc;
    }
    c = (char *)malloc(strlen(s->pszText ? s->pszText : "") + 1);
    if (!c) return -1;
    strcpy(c, s->pszText ? s->pszText : "");
    memmove(v->it + at + 1, v->it + at, (v->n - at) * sizeof(LItem));
    memset(&v->it[at], 0, sizeof(LItem));
    v->it[at].s[0] = c; v->it[at].img = s->iImage; v->it[at].param = s->lParam;
    if (v->sel >= at) v->sel++;
    v->n++;
    return at;
}
static void lv_free(LItem *it)
{
    int c;
    for (c = 0; c < LV_COLS; c++) if (it->s[c]) free(it->s[c]);
}
static void lv_delall(HWND h, LView *v)
{
    int i;
    for (i = 0; i < v->n; i++) lv_free(&v->it[i]);
    v->n = 0; v->sel = -1; v->top = 0;
    lv_fix(h, v, 0);
}
static void lv_settext(LView *v, int i, const LVSUBTEXT *s)
{
    char *c;
    if (i < 0 || i >= v->n || s->iSubItem < 0 || s->iSubItem >= LV_COLS) return;
    c = (char *)malloc(strlen(s->pszText) + 1);
    if (!c) return;
    strcpy(c, s->pszText);
    if (v->it[i].s[s->iSubItem]) free(v->it[i].s[s->iSubItem]);
    v->it[i].s[s->iSubItem] = c;
}
static LRESULT lv_msg(HWND h, LView *v, UINT msg, WPARAM w, LPARAM l)
{
    int i = (int)w;
    switch (msg) {
    case LVM_INSERTCOLUMN: {
        const LVCOLUMN *c = (const LVCOLUMN *)l;
        if (v->ncol >= LV_COLS) return -1;
        strncpy(v->cn[v->ncol], c->pszText ? c->pszText : "", 23);
        v->cx[v->ncol] = c->cx;
        InvalidateRect(h, 0, FALSE);
        return v->ncol++;
    }
    case LVM_INSERTITEM: i = lv_add(v, (const LVITEM *)l); lv_fix(h, v, 0); return i;
    case LVM_SETITEMTEXT: lv_settext(v, i, (const LVSUBTEXT *)l); InvalidateRect(h, 0, FALSE); return 1;
    case LVM_GETITEMCOUNT: return v->n;
    case LVM_DELETEALLITEMS: lv_delall(h, v); return 1;
    case LVM_DELETEITEM:
        if (i < 0 || i >= v->n) return 0;
        lv_free(&v->it[i]);
        memmove(v->it + i, v->it + i + 1, (v->n - i - 1) * sizeof(LItem));
        v->n--;
        if (v->sel == i) v->sel = -1; else if (v->sel > i) v->sel--;
        lv_fix(h, v, 0);
        return 1;
    case LVM_GETNEXTITEM: {
        int k;
        for (k = i + 1; k < v->n; k++) if (v->it[k].sel) return k;
        return -1;
    }
    case LVM_SETSELECTION: lv_setsel(h, v, i, 0); return 0;
    case LVM_GETITEMPARAM: return i >= 0 && i < v->n ? v->it[i].param : 0;
    case LVM_GETITEMTEXT: {
        int it = (int)(w & 0xFFFF), sub = (int)(w >> 16);
        if (it >= v->n || sub >= LV_COLS) { *(char *)l = 0; return 0; }
        strcpy((char *)l, lv_text(v, it, sub));
        return 1;
    }
    case LVM_SORT: lv_sort(h, v, i, (int)l); return 0;
    case LVM_GETLASTCOLUMN: return v->lastcol;
    case LVM_SETIMAGES: v->strip = i; InvalidateRect(h, 0, FALSE); return 0;
    case LVM_ENSUREVISIBLE: if (i >= 0 && i < v->n) { int s = v->sel; v->sel = i; lv_fix(h, v, 1); v->sel = s; } return 0;
    case LVM_SETITEMIMAGE: if (i >= 0 && i < v->n) { v->it[i].img = (int)l; InvalidateRect(h, 0, FALSE); } return 0;
    }
    return 0;
}
static LRESULT FAR PASCAL list_proc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    LView *v = (LView *)state(h, sizeof(LView));
    int i;
    if (!v) return DefWindowProc(h, msg, w, l);
    if (!v->inited) { v->inited = 1; v->sel = -1; v->sortcol = -1; v->hdown = -1; v->rsz = -1; v->lastitem = -1; v->lastcol = -1; }
    switch (msg) {
    case WM_PAINT: lv_paint(h, v); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: lv_fix(h, v, 1); return 0;
    case WM_LBUTTONDOWN: lv_click(h, v, MX(l), MY(l), 0); return 0;
    case WM_LBUTTONDBLCLK: lv_click(h, v, MX(l), MY(l), 1); return 0;
    case WM_LBUTTONUP: lv_up(h, v, MX(l), MY(l)); return 0;
    case WM_GETDLGCODE: return 4;
    case WM_SETFOCUS: case WM_KILLFOCUS: InvalidateRect(h, 0, FALSE); return 0;
    case WM_KEYDOWN: lv_key(h, v, w); return 0;
    case WM_VSCROLL: case WM_HSCROLL: lv_scroll(h, v, msg, w); return 0;
    case WM_MOUSEMOVE: if (v->rsz >= 0) lv_move(h, v, MX(l)); return 0;
    case LVM_SETCOLUMNWIDTH: if ((int)w >= 0 && (int)w < v->ncol) { v->cx[w] = (int)l; lv_fix(h, v, 0); } return 0;
    case LVM_GETCOLUMNWIDTH: return (int)w >= 0 && (int)w < v->ncol ? v->cx[w] : 0;
    case WM_DESTROY:
        for (i = 0; i < v->n; i++) lv_free(&v->it[i]);
        if (v->it) free(v->it);
        freestate(h);
        return 0;
    case LVM_INSERTCOLUMN: case LVM_INSERTITEM: case LVM_SETITEMTEXT: case LVM_GETITEMCOUNT: case LVM_DELETEALLITEMS:
    case LVM_DELETEITEM: case LVM_GETNEXTITEM: case LVM_SETSELECTION: case LVM_GETITEMPARAM: case LVM_GETITEMTEXT:
    case LVM_SORT: case LVM_GETLASTCOLUMN: case LVM_SETIMAGES: case LVM_ENSUREVISIBLE: case LVM_SETITEMIMAGE:
        return lv_msg(h, v, msg, w, l);
    }
    return DefWindowProc(h, msg, w, l);
}

static void reg1(LPCSTR name, WNDPROC p)
{
    WNDCLASS wc;
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = p;
    wc.lpszClassName = name;
    RegisterClass(&wc);
}
void InitCommonControls(void)
{
    static int done;
    if (done) return;
    done = 1;
    reg1(TOOLBARCLASSNAME, toolbar_proc);
    reg1(WC_TABCONTROL, tab_proc);
    reg1(WC_TREEVIEW, tree_proc);
    reg1(WC_LISTVIEW, list_proc);
    reg1(TRACKBAR_CLASS, track_proc);
    reg1(UPDOWN_CLASS, updown_proc);
    reg1("COMBOBOX", combo_proc);
}
