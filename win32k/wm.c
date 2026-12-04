/* win32k: window manager policies.  wm_win31 draws and behaves like Windows 3.1 (free
 * overlapping windows, thick sizing frames, caption with system menu box and min/max buttons,
 * menu bar, scroll bars); wm_phone is the stricter later policy (every top-level window fills
 * the work area, nothing can be dragged, thin captions) - a first cut, to prove the seam.
 * Metrics follow the screen: portrait ClassPad, landscape EX-word, whatever comes next. */
#include "w32.h"

int w32_reserved_bottom;
static int work_h(void)
{
    INBV_INFO i;
    InbvGetInfo(&i);
    int full = HalGetBoard()->Height;
    int h = full - i.BottomReserve;          /* the DOS keyboard's share, whatever the console font */
    return (h > 0 && h <= full ? h : full) - w32_reserved_bottom;
}
static int is_small(void)
{
    int w = HalGetBoard()->Width, h = HalGetBoard()->Height;
    return (w < h ? w : h) < 360;
}

/* ---- shared geometry helpers ---- */
static int m_caption(void) { return is_small() ? 15 : 18; }
static int m_menu(void) { return is_small() ? 15 : 18; }
static int m_scroll(void) { return is_small() ? 14 : 16; }
static int m_thick(void) { return is_small() ? 3 : 4; }
#define M_DLG 3

static int frame_of(const Wnd *w)
{
    if (w->style & WS_CHILD) return (w->style & WS_BORDER) ? 1 : 0;
    if (wm == &wm_tile && !(w->style & WS_POPUP)) return 1;     /* tiled windows: a hairline, nothing to grab */
    if (w->style & WS_THICKFRAME) return m_thick();
    if (w->style & WS_DLGFRAME) return M_DLG;
    if (w->style & WS_BORDER) return 1;
    return 0;
}
static int has_caption(const Wnd *w) { return !(w->style & WS_CHILD) && (w->style & WS_CAPTION) == WS_CAPTION; }

/* ---- Windows 3.1 ---- */
static void w31_metrics(int *m)
{
    int W = HalGetBoard()->Width, H = HalGetBoard()->Height;
    m[SMX_CXSCREEN] = W; m[SMX_CYSCREEN] = H;
    m[SMX_CXVSCROLL] = m[SMX_CYHSCROLL] = m_scroll();
    m[SMX_CYCAPTION] = m_caption() + 1;
    m[SMX_CXBORDER] = m[SMX_CYBORDER] = 1;
    m[SMX_CXDLGFRAME] = m[SMX_CYDLGFRAME] = M_DLG;
    m[SMX_CYVTHUMB] = m[SMX_CXHTHUMB] = m_scroll();
    m[SMX_CXICON] = m[SMX_CYICON] = 32;
    m[SMX_CXCURSOR] = m[SMX_CYCURSOR] = 16;
    m[SMX_CYMENU] = m_menu();
    m[SMX_CXFULLSCREEN] = W; m[SMX_CYFULLSCREEN] = work_h() - m_caption() - 1;
    m[SMX_CXFRAME] = m[SMX_CYFRAME] = m_thick();
    m[SMX_CXMIN] = 3 * m_caption(); m[SMX_CYMIN] = m_caption() + 2 * m_thick();
    m[SMX_CXSIZE] = m[SMX_CYSIZE] = m_caption();
    m[SMX_PORTRAIT] = H > W;
    m[SMX_WORKX] = W; m[SMX_WORKY] = work_h();
}
static void w31_place(Wnd *w, int index, int *x, int *y, int *cx, int *cy)
{
    int W = HalGetBoard()->Width, H = work_h(), step = m_caption() + m_thick();
    if (*cx == CW_USEDEFAULT) *cx = W * 7 / 10 + (W < H ? 0 : 0);
    if (*cy == CW_USEDEFAULT) *cy = H * 6 / 10;
    if (*cx > W) *cx = W;
    if (*cy > H) *cy = H;
    if (*x == CW_USEDEFAULT) {
        *x = (index % 5) * step;
        if (*x + *cx > W) *x = W - *cx;
    }
    if (*y == CW_USEDEFAULT) {
        *y = (index % 5) * step;
        if (*y + *cy > H) *y = H - *cy;
    }
}
static void w31_layout(Wnd *w, W32_NCINFO *n);
static void w31_calc_client(Wnd *w)
{
    W32_NCINFO n;
    w31_layout(w, &n);
    w->client = (W32_RECT){ w->rect.left + n.Client.left, w->rect.top + n.Client.top,
                            w->rect.left + n.Client.right, w->rect.top + n.Client.bottom };
}
extern int w32_menu_of(const Wnd *w);   /* defined in user.c: has the window a menu bar */
static void w31_layout(Wnd *w, W32_NCINFO *n)
{
    int W = w->rect.right - w->rect.left, H = w->rect.bottom - w->rect.top;
    int f = frame_of(w), C = m_caption(), M = m_menu(), S = m_scroll();
    memset(n, 0, sizeof *n);
    n->Window = (W32_RECT){ 0, 0, W, H };
    n->Frame = f;
    n->Border = 1;
    n->Style = (int)w->style;
    n->ExStyle = (int)w->exstyle;
    n->Zoomed = w->zoom == 2;
    n->Iconic = w->zoom == 1;
    n->CanMove = wm->can_move;
    n->CanSize = wm->can_size && (w->style & WS_THICKFRAME) && w->zoom == 0;
    int top = f;
    int left = f, right = W - f;
    if (has_caption(w)) {
        n->Caption = (W32_RECT){ f, f, W - f, f + C };
        if (w->style & WS_SYSMENU) n->SysMenu = (W32_RECT){ f, f, f + C, f + C };
        int rx = W - f;
        if (w->style & WS_MAXIMIZEBOX) { n->MaxBox = (W32_RECT){ rx - C, f, rx, f + C }; rx -= C; }
        if (w->style & WS_MINIMIZEBOX) { n->MinBox = (W32_RECT){ rx - C, f, rx, f + C }; }
        top = f + C + 1;                              /* one line under the caption */
    }
    n->HasMenu = w32_menu_of(w);
    if (n->HasMenu) {
        n->MenuBar = (W32_RECT){ left, top, right, top + M };
        top += M + 1;
    }
    int bottom = H - f;
    if (w->style & WS_VSCROLL) { n->VScroll = (W32_RECT){ right - S, top, right, bottom - ((w->style & WS_HSCROLL) ? S : 0) }; right -= S; }
    if (w->style & WS_HSCROLL) { n->HScroll = (W32_RECT){ left, bottom - S, right, bottom }; bottom -= S; }
    n->Client = (W32_RECT){ left, top, right, bottom };
    if (n->Client.bottom < n->Client.top) n->Client.bottom = n->Client.top;
    if (n->Client.right < n->Client.left) n->Client.right = n->Client.left;
}
static int in_rect(const W32_RECT *r, int x, int y) { return x >= r->left && x < r->right && y >= r->top && y < r->bottom; }
static int w31_hit(Wnd *w, int sx, int sy)
{
    W32_NCINFO n;
    int x = sx - w->rect.left, y = sy - w->rect.top;
    w31_layout(w, &n);
    if (!in_rect(&n.Window, x, y)) return HTNOWHERE;
    if (in_rect(&n.Client, x, y)) return HTCLIENT;
    if (in_rect(&n.SysMenu, x, y)) return HTSYSMENU;
    if (in_rect(&n.MinBox, x, y)) return HTREDUCE;
    if (in_rect(&n.MaxBox, x, y)) return HTZOOM;
    if (in_rect(&n.VScroll, x, y)) return HTVSCROLL;
    if (in_rect(&n.HScroll, x, y)) return HTHSCROLL;
    if (in_rect(&n.MenuBar, x, y)) return HTMENU;
    if (in_rect(&n.Caption, x, y)) return HTCAPTION;
    if (n.CanSize) {
        int f = n.Frame, c = m_caption();
        int l = x < f, r = x >= n.Window.right - f, t = y < f, b = y >= n.Window.bottom - f;
        int corner_x = x < c || x >= n.Window.right - c, corner_y = y < c || y >= n.Window.bottom - c;
        if (t && corner_x) return l ? HTTOPLEFT : r ? HTTOPRIGHT : HTTOP;
        if (b && corner_x) return l ? HTBOTTOMLEFT : r ? HTBOTTOMRIGHT : HTBOTTOM;
        if (l && corner_y) return t ? HTTOPLEFT : HTBOTTOMLEFT;
        if (r && corner_y) return t ? HTTOPRIGHT : HTBOTTOMRIGHT;
        if (l) return HTLEFT;
        if (r) return HTRIGHT;
        if (t) return HTTOP;
        if (b) return HTBOTTOM;
    }
    return HTBORDER;
}
static void w31_zoom(Wnd *w, W32_RECT *r)
{
    int f = frame_of(w);
    *r = (W32_RECT){ -f, -f, HalGetBoard()->Width + f, work_h() + f };
}
static int w31_arrange(void) { return 0; }
const WmPolicy wm_win31 = { "Windows 3.1", w31_metrics, w31_place, w31_calc_client, w31_layout, w31_hit, 1, 1, w31_zoom, w31_arrange };

/* ---- phone ---- */
static void ph_metrics(int *m)
{
    w31_metrics(m);
    m[SMX_CYCAPTION] = m_caption();
    m[SMX_CXFRAME] = m[SMX_CYFRAME] = 0;
    m[SMX_CXMIN] = 0; m[SMX_CYMIN] = 0;
}
static void ph_place(Wnd *w, int index, int *x, int *y, int *cx, int *cy)
{
    *x = 0; *y = 0; *cx = HalGetBoard()->Width; *cy = work_h();
}
static void ph_layout(Wnd *w, W32_NCINFO *n)
{
    w31_layout(w, n);
    n->CanMove = n->CanSize = 0;
    n->MinBox = n->MaxBox = (W32_RECT){ 0, 0, 0, 0 };     /* no minimise/maximise: windows are always full */
}
static void ph_calc_client(Wnd *w)
{
    W32_NCINFO n;
    ph_layout(w, &n);
    w->client = (W32_RECT){ w->rect.left + n.Client.left, w->rect.top + n.Client.top, w->rect.left + n.Client.right, w->rect.top + n.Client.bottom };
}
static int ph_hit(Wnd *w, int sx, int sy)
{
    int h = w31_hit(w, sx, sy);
    return (h == HTCAPTION || h == HTLEFT || h == HTRIGHT || h == HTTOP || h == HTBOTTOM || (h >= HTTOPLEFT && h <= HTBOTTOMRIGHT)) ? (h == HTCAPTION ? HTCAPTION : HTBORDER) : h;
}
static void ph_zoom(Wnd *w, W32_RECT *r) { *r = (W32_RECT){ 0, 0, HalGetBoard()->Width, work_h() }; }
extern int w32_phone_arrange(void);
const WmPolicy wm_phone = { "Phone", ph_metrics, ph_place, ph_calc_client, ph_layout, ph_hit, 0, 0, ph_zoom, w32_phone_arrange };

/* ---- tiled: the ClassPad / EX-word way ----
 * The screen is a grid (1x2 on a portrait panel, 2x1 on a landscape one) and every application window is
 * one cell, or the whole screen.  Nothing is dragged or sized by hand.  Only dialogs and message boxes (popups)
 * float, placed by height (a percentage of the screen) and alignment, like the original GUIDialog. */
static int tl_dialog(const Wnd *w) { return (w->style & WS_POPUP) != 0; }
static void tl_place(Wnd *w, int index, int *x, int *y, int *cx, int *cy)
{
    if (tl_dialog(w)) { w31_place(w, index, x, y, cx, cy); return; }
    *x = 0; *y = 0; *cx = HalGetBoard()->Width; *cy = work_h();
}
static void tl_layout(Wnd *w, W32_NCINFO *n)
{
    w31_layout(w, n);
    n->CanMove = n->CanSize = 0;
    n->MinBox = (W32_RECT){ 0, 0, 0, 0 };
    if (tl_dialog(w)) n->MaxBox = (W32_RECT){ 0, 0, 0, 0 };
}
static void tl_calc_client(Wnd *w)
{
    W32_NCINFO n;
    tl_layout(w, &n);
    w->client = (W32_RECT){ w->rect.left + n.Client.left, w->rect.top + n.Client.top, w->rect.left + n.Client.right, w->rect.top + n.Client.bottom };
}
static int tl_hit(Wnd *w, int sx, int sy)
{
    int h = w31_hit(w, sx, sy);
    return (h >= HTLEFT && h <= HTBOTTOMRIGHT) ? HTBORDER : h;
}
static void tl_zoom(Wnd *w, W32_RECT *r) { *r = (W32_RECT){ 0, 0, HalGetBoard()->Width, work_h() }; }
extern int w32_tile_arrange(void);
const WmPolicy wm_tile = { "Tiled", w31_metrics, tl_place, tl_calc_client, tl_layout, tl_hit, 0, 0, tl_zoom, w32_tile_arrange };
const WmPolicy *wm = &wm_tile;
