/* user32: window classes and windows, the message loop, DefWindowProc with the Windows 3.1
 * non-client look, painting, timers, MessageBox.  Window procedures run here in user mode: the
 * kernel (win32k.sys) stores their addresses and queues messages, and this library delivers them. */
#include "w32.h"

static int inited;
static unsigned my_tid;
static COLORREF sys_colors[21] = {
    0xC0C0C0, 0x808000, 0x800000, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF, 0x000000, 0x000000, 0x000000, 0xFFFFFF,
    0xC0C0C0, 0xC0C0C0, 0x808080, 0x800000, 0xFFFFFF, 0xC0C0C0, 0x808080, 0x808080, 0x000000, 0x000000, 0xFFFFFF
};
static HBRUSH brush_cache[21];

COLORREF GetSysColor(int i) { return i >= 0 && i < 21 ? sys_colors[i] : 0; }
HBRUSH w32_sys_brush(int i)
{
    if (i < 0 || i >= 21) i = COLOR_WINDOW;
    if (!brush_cache[i]) brush_cache[i] = CreateSolidBrush(sys_colors[i]);
    return brush_cache[i];
}
int GetSystemMetrics(int i) { return (int)CALL1(W32_GetSystemMetrics, i); }
DWORD GetTickCount(void) { return (DWORD)CALL0(W32_GetTickCount); }
int GetKeyState(int vk) { return (int)CALL1(W32_GetKeyState, vk); }
HCURSOR LoadCursor(HINSTANCE i, LPCSTR n) { return 1; }

static void init(void)
{
    if (inited) return;
    inited = 1;
    my_tid = (unsigned)CALL0(W32_GetCurrentThread);
    w32_init_controls();
}

/* ------------------------------------------------------------------ classes */
static void copy_name(char *d, LPCSTR s, int cap)
{
    int i = 0;
    if (!s || (unsigned long)s < 0x10000UL) { d[0] = 0; return; }
    while (s[i] && i < cap - 1) { d[i] = s[i]; i++; }
    d[i] = 0;
}
/* the menu a class names (Win16 style): loaded for its top-level windows that are created without one */
static struct { char cls[32]; LPCSTR menu; } cmenu[8];
HMENU LoadMenu(HINSTANCE inst, LPCSTR name);
ATOM RegisterClassEx(const WNDCLASSEX *e)
{
    WNDCLASS c;
    c.style = e->style; c.lpfnWndProc = e->lpfnWndProc; c.cbClsExtra = e->cbClsExtra; c.cbWndExtra = e->cbWndExtra;
    c.hInstance = e->hInstance; c.hIcon = e->hIcon; c.hCursor = e->hCursor; c.hbrBackground = e->hbrBackground;
    c.lpszMenuName = e->lpszMenuName; c.lpszClassName = e->lpszClassName;
    return RegisterClass(&c);
}
ATOM RegisterClass(const WNDCLASS *c)
{
    W32_CLASS k;
    init();
    if (c->lpszMenuName && c->lpszClassName) {
        int i;
        for (i = 0; i < 8; i++) if (!cmenu[i].menu) { strncpy(cmenu[i].cls, c->lpszClassName, 31); cmenu[i].cls[31] = 0; cmenu[i].menu = c->lpszMenuName; break; }
    }
    k.Style = c->style;
    k.WndProc = (W32_ARG)c->lpfnWndProc;
    k.ClsExtra = c->cbClsExtra;
    k.WndExtra = c->cbWndExtra;
    k.Instance = c->hInstance;
    k.Icon = c->hIcon;
    k.Cursor = c->hCursor;
    k.Background = c->hbrBackground;
    copy_name(k.Name, c->lpszClassName, sizeof k.Name);
    return (ATOM)CALL1(W32_RegisterClass, &k);
}
BOOL UnregisterClass(LPCSTR name, HINSTANCE inst) { return (BOOL)CALL1(W32_UnregisterClass, name); }
HBRUSH w32_class_brush(unsigned bg)
{
    if (bg >= 1 && bg <= 21) return w32_sys_brush((int)bg - 1);
    return bg;
}

/* ------------------------------------------------------------------ sending */
LRESULT CallWindowProc(WNDPROC p, HWND h, UINT msg, WPARAM w, LPARAM l)
{
    if (!p) return 0;
    return p(h, msg, w, l);
}
static WNDPROC proc_of(HWND h) { return (WNDPROC)CALL2(W32_GetWindowLong, h, GWL_WNDPROC); }
LRESULT SendMessage(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    unsigned tid;
    WNDPROC p;
    init();
    if (!h) return 0;
    tid = (unsigned)CALL1(W32_WindowThread, h);
    if (!tid) return 0;
    if (tid != my_tid) {            /* another thread: no synchronous reply here, post it */
        CALL4(W32_PostMessage, h, msg, w, l);
        return 0;
    }
    p = proc_of(h);
    return p ? p(h, msg, w, l) : 0;
}
BOOL PostMessage(HWND h, UINT msg, WPARAM w, LPARAM l) { init(); return (BOOL)CALL4(W32_PostMessage, h, msg, w, l); }
void PostQuitMessage(int code) { init(); CALL1(W32_PostQuit, code); }

/* ------------------------------------------------------------------ windows */
static void notify_size(HWND h, int moved, int sized)
{
    W32_NCINFO n;
    RECT c;
    POINT o;
    HWND parent;
    if (!moved && !sized) return;
    CALL2(W32_GetWindowInfo, h, &n);
    if (sized) {
        GetClientRect(h, &c);
        SendMessage(h, WM_SIZE, n.Zoomed ? SIZE_MAXIMIZED : SIZE_RESTORED, MAKELONG(c.right - c.left, c.bottom - c.top));
    }
    o.x = 0; o.y = 0;
    ClientToScreen(h, &o);
    parent = GetParent(h);
    if (parent) { POINT po; po.x = 0; po.y = 0; ClientToScreen(parent, &po); o.x -= po.x; o.y -= po.y; }
    SendMessage(h, WM_MOVE, 0, MAKELONG(o.x, o.y));
}
HWND CreateWindowEx(DWORD ex, LPCSTR cls, LPCSTR title, DWORD style, int x, int y, int w, int h, HWND parent, HMENU menu, HINSTANCE inst, LPVOID param)
{
    W32_CREATE c;
    W32_CLASS k;
    CREATESTRUCT cs;
    HWND hwnd;
    long atom;
    int i;
    init();
    atom = CALL2(W32_FindClass, cls, &k);
    if (!atom) return 0;
    if (!menu && !parent && (unsigned long)cls > 0xFFFF) {
        for (i = 0; i < 8; i++) if (cmenu[i].menu && !strcmp(cmenu[i].cls, cls)) { menu = LoadMenu(inst, cmenu[i].menu); break; }
    }
    c.Style = style & ~(DWORD)WS_VISIBLE;
    c.ExStyle = ex;
    c.ClassAtom = (unsigned)atom;
    c.X = x; c.Y = y; c.Width = w; c.Height = h;
    c.Parent = parent;
    c.Menu = menu;
    c.Instance = inst;
    c.WndProc = k.WndProc;
    for (i = 0; i < 47 && title && title[i]; i++) c.Title[i] = title[i];
    c.Title[i] = 0;
    hwnd = (HWND)CALL1(W32_CreateWindow, &c);
    if (!hwnd) return 0;
    cs.lpCreateParams = param; cs.hInstance = inst; cs.hMenu = menu; cs.hwndParent = parent;
    cs.cx = w; cs.cy = h; cs.x = x; cs.y = y; cs.style = (LONG)style; cs.lpszName = title; cs.lpszClass = cls; cs.dwExStyle = ex;
    if (!SendMessage(hwnd, WM_NCCREATE, 0, (LPARAM)&cs)) { CALL1(W32_DestroyWindow, hwnd); return 0; }
    if (SendMessage(hwnd, WM_CREATE, 0, (LPARAM)&cs) == -1) {
        SendMessage(hwnd, WM_NCDESTROY, 0, 0);
        CALL1(W32_DestroyWindow, hwnd);
        return 0;
    }
    if (IsWindow(hwnd)) {
        RECT r;
        GetClientRect(hwnd, &r);
        SendMessage(hwnd, WM_SIZE, SIZE_RESTORED, MAKELONG(r.right - r.left, r.bottom - r.top));
        notify_size(hwnd, 1, 0);
        if (style & WS_VISIBLE) ShowWindow(hwnd, (style & WS_MAXIMIZE) ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL);
    }
    return hwnd;
}
HWND CreateWindow(LPCSTR cls, LPCSTR title, DWORD style, int x, int y, int w, int h, HWND parent, HMENU menu, HINSTANCE inst, LPVOID param)
{
    return CreateWindowEx(0, cls, title, style, x, y, w, h, parent, menu, inst, param);
}
BOOL DestroyWindow(HWND h)
{
    HWND child;
    int n = 0;
    HWND kids[32];
    if (!IsWindow(h)) return FALSE;
    SendMessage(h, WM_DESTROY, 0, 0);
    for (child = GetWindow(h, GW_CHILD); child && n < 32; child = GetWindow(child, GW_HWNDNEXT))
        kids[n++] = child;
    while (n > 0) { n--; if (IsWindow(kids[n])) DestroyWindow(kids[n]); }
    SendMessage(h, WM_NCDESTROY, 0, 0);
    return (BOOL)CALL1(W32_DestroyWindow, h);
}
BOOL ShowWindow(HWND h, int cmd)
{
    long r;
    HWND before, after;
    if (!IsWindow(h)) return FALSE;
    if (cmd != SW_HIDE && !(CALL2(W32_GetWindowLong, h, GWL_STYLE) & WS_VISIBLE))
        SendMessage(h, WM_SHOWWINDOW, 1, 0);
    else if (cmd == SW_HIDE && (CALL2(W32_GetWindowLong, h, GWL_STYLE) & WS_VISIBLE))
        SendMessage(h, WM_SHOWWINDOW, 0, 0);
    before = (HWND)CALL0(W32_GetActiveWindow);
    r = CALL2(W32_ShowWindow, h, cmd);
    after = (HWND)CALL0(W32_GetActiveWindow);
    if (r & 2) notify_size(h, 1, 1);
    if (after != before) {
        if (before) SendMessage(before, WM_ACTIVATE, WA_INACTIVE, 0);
        if (after) SendMessage(after, WM_ACTIVATE, WA_ACTIVE, 0);
    }
    return (BOOL)(r & 1);
}
void UpdateWindow(HWND h)
{
    MSG m;
    /* paint now if something is pending for this window */
    while (CALL5(W32_GetMessage, &m, h, WM_PAINT, WM_PAINT, 2) == 1) {
        if (m.message != WM_PAINT) break;
        DispatchMessage(&m);
    }
}
BOOL SetWindowPos(HWND h, HWND after, int x, int y, int w, int hh, UINT flags)
{
    long r = w32_call(W32_SetWindowPos, h, after, x, y, w, hh, flags, 0);
    notify_size(h, (int)(r & 1), (int)((r >> 1) & 1));
    return IsWindow(h);
}
BOOL MoveWindow(HWND h, int x, int y, int w, int hh, BOOL repaint)
{
    return SetWindowPos(h, 0, x, y, w, hh, SWP_NOZORDER | (repaint ? 0 : SWP_NOREDRAW));
}
void GetWindowRect(HWND h, RECT *r) { CALL2(W32_GetWindowRect, h, r); }
void GetClientRect(HWND h, RECT *r) { CALL2(W32_GetClientRect, h, r); }
void SetWindowText(HWND h, LPCSTR s)
{
    CALL2(W32_SetWindowText, h, s);
    if (GetWindowLong(h, GWL_STYLE) & WS_CHILD) InvalidateRect(h, 0, TRUE);      /* a label shows its new text at once */
}
int GetWindowText(HWND h, LPSTR s, int max) { return (int)CALL3(W32_GetWindowText, h, s, max); }
HWND SetParent(HWND c, HWND p) { return (HWND)CALL2(W32_SetParent, c, p); }
HWND GetParent(HWND h) { return (HWND)CALL2(W32_GetWindowLong, h, GWL_HWNDPARENT); }
HWND GetWindow(HWND h, UINT cmd) { return (HWND)CALL2(W32_GetWindow, h, cmd); }
HWND GetDesktopWindow(void) { return (HWND)CALL0(W32_GetDesktopWindow); }
BOOL IsWindow(HWND h) { return (BOOL)CALL1(W32_IsWindow, h); }
BOOL IsWindowVisible(HWND h) { return (CALL2(W32_GetWindowLong, h, GWL_STYLE) & WS_VISIBLE) != 0; }
BOOL IsWindowEnabled(HWND h) { return (CALL2(W32_GetWindowLong, h, GWL_STYLE) & WS_DISABLED) == 0; }
BOOL EnableWindow(HWND h, BOOL e)
{
    long was = CALL2(W32_EnableWindow, h, e);
    if (was != (e != 0)) SendMessage(h, WM_ENABLE, e != 0, 0);
    return !was;
}
HWND SetFocus(HWND h)
{
    HWND old = (HWND)CALL1(W32_SetFocus, h);
    if (old != h) {
        if (old && IsWindow(old)) SendMessage(old, WM_KILLFOCUS, h, 0);
        if (h) SendMessage(h, WM_SETFOCUS, old, 0);
    }
    return old;
}
HWND GetFocus(void) { return (HWND)CALL0(W32_GetFocus); }
HWND SetActiveWindow(HWND h)
{
    HWND old = (HWND)CALL1(W32_SetActiveWindow, h);
    if (old != h) {
        if (old) SendMessage(old, WM_ACTIVATE, WA_INACTIVE, 0);
        SendMessage(h, WM_ACTIVATE, WA_ACTIVE, 0);
    }
    return old;
}
HWND GetActiveWindow(void) { return (HWND)CALL0(W32_GetActiveWindow); }
HWND SetCapture(HWND h) { return (HWND)CALL1(W32_SetCapture, h); }
void ReleaseCapture(void) { CALL0(W32_ReleaseCapture); }
HWND GetCapture(void) { return 0; }
BOOL BringWindowToTop(HWND h) { return (BOOL)CALL1(W32_BringToTop, h); }
void InvalidateRect(HWND h, const RECT *r, BOOL erase) { CALL3(W32_InvalidateRect, h, r, erase); }
void ValidateRect(HWND h, const RECT *r) { CALL2(W32_ValidateRect, h, r); }
BOOL GetUpdateRect(HWND h, RECT *r, BOOL erase) { return (BOOL)CALL2(W32_GetUpdateRect, h, r); }
static HWND seen[24];
static int nseen;
static int painted(HWND h)                  /* has this top-level window been painted before? (remembers the last 24) */
{
    int i;
    for (i = 0; i < 24; i++) if (seen[i] == h) return 1;
    seen[nseen++ % 24] = h;
    return 0;
}
HDC BeginPaint(HWND h, PAINTSTRUCT *ps)
{
    W32_PAINT p;
    if (!CALL2(W32_BeginPaint, h, &p)) return 0;
    ps->hdc = p.Hdc;
    ps->fErase = FALSE;
    ps->rcPaint.left = p.Paint.left; ps->rcPaint.top = p.Paint.top; ps->rcPaint.right = p.Paint.right; ps->rcPaint.bottom = p.Paint.bottom;
    if (!p.Erase && !GetParent(h) && !painted(h)) p.Erase = 1;          /* Windows erases a new window's background on its first paint */
    if (p.Erase) ps->fErase = !SendMessage(h, WM_ERASEBKGND, p.Hdc, 0);
    return ps->hdc;
}
void EndPaint(HWND h, const PAINTSTRUCT *ps) { CALL1(W32_ReleaseDC, ps->hdc); }
HDC GetDC(HWND h) { return (HDC)CALL2(W32_GetDC, h, 0); }
HDC GetWindowDC(HWND h) { return (HDC)CALL2(W32_GetDC, h, 1); }
int ReleaseDC(HWND h, HDC dc) { return (int)CALL1(W32_ReleaseDC, dc); }
long GetWindowLong(HWND h, int i) { return CALL2(W32_GetWindowLong, h, i); }
long SetWindowLong(HWND h, int i, long v) { return CALL3(W32_SetWindowLong, h, i, v); }
WORD GetWindowWord(HWND h, int i) { return (WORD)CALL2(W32_GetWindowLong, h, i); }
WORD SetWindowWord(HWND h, int i, WORD v) { return (WORD)CALL3(W32_SetWindowLong, h, i, v); }
LONG GetClassLong(HWND h, int i) { return (LONG)CALL2(W32_GetClassLong, h, i); }
UINT SetTimer(HWND h, UINT id, UINT ms, TIMERPROC p) { init(); return (UINT)CALL4(W32_SetTimer, h, id, ms, p); }
BOOL KillTimer(HWND h, UINT id) { return (BOOL)CALL2(W32_KillTimer, h, id); }
void ClientToScreen(HWND h, POINT *p) { W32_POINT q; q.x = p->x; q.y = p->y; CALL2(W32_ClientToScreen, h, &q); p->x = q.x; p->y = q.y; }
void ScreenToClient(HWND h, POINT *p) { W32_POINT q; q.x = p->x; q.y = p->y; CALL2(W32_ScreenToClient, h, &q); p->x = q.x; p->y = q.y; }
HWND WindowFromPoint(POINT p) { return (HWND)CALL2(W32_WindowFromPoint, p.x, p.y); }
void ScrollWindow(HWND h, int dx, int dy, const RECT *r, const RECT *clip)
{
    CALL3(W32_ScrollWindow, h, dx, dy);
    InvalidateRect(h, 0, TRUE);
}
HWND GetDlgItem(HWND dlg, int id)
{
    HWND c;
    for (c = GetWindow(dlg, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT))
        if (CALL2(W32_GetWindowLong, c, GWL_ID) == id) return c;
    return 0;
}
HWND FindWindow(LPCSTR cls, LPCSTR title) { return 0; }
void AdjustWindowRect(RECT *r, DWORD style, BOOL menu)
{
    int cap = (style & WS_CAPTION) == WS_CAPTION ? GetSystemMetrics(SM_CYCAPTION) : 0;
    int f = (style & WS_THICKFRAME) ? GetSystemMetrics(SM_CXFRAME) : (style & WS_DLGFRAME) ? GetSystemMetrics(SM_CXDLGFRAME) : (style & WS_BORDER) ? 1 : 0;
    r->left -= f; r->right += f; r->top -= f + cap; r->bottom += f;
    if (menu) r->top -= GetSystemMetrics(SM_CYMENU) + 1;
}
int SetWindowPolicy(int policy) { return (int)CALL1(W32_SetDisplayMode, policy); }
int RotateDisplay(void) { return 0; }
int PostKey(UINT vk, UINT ch) { return (int)CALL2(W32_PostKey, vk, ch); }
int ReserveWorkArea(int px) { return (int)CALL1(W32_ReserveWorkArea, px); }
int TileCommand(int cmd) { return (int)CALL1(W32_TileCommand, cmd); }
/* Dialogs break the tiling.  Like the original GUIDialog: a height (percent of the screen: 25, 35, 55, 60, 75, 95;
 * the pixel height is screen_height * pct / 100 - 6) and a vertical alignment, at most 320 wide and centered horizontally. */
void DialogRect(RECT *r, int heightPct, int align)
{
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYWORK);
    int h = sh * heightPct / 100 - 6;
    int w = sw > 320 ? 320 : sw;                      /* at most 320 wide, centered on a wider screen */
    r->left = (sw - w) / 2; r->right = r->left + w; r->top = align == DLG_TOP ? 0 : align == DLG_BOTTOM ? sh - h : (sh - h) / 2; r->bottom = r->top + h;
}
BOOL PlaceDialog(HWND dlg, int heightPct, int align)
{
    RECT r;
    DialogRect(&r, heightPct, align);
    return SetWindowPos(dlg, 0, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
}

/* ------------------------------------------------------------------ the message loop */
static void to_msg(MSG *m, const W32_MSG *k)
{
    m->hwnd = k->hwnd; m->message = k->message; m->wParam = (WPARAM)k->wParam; m->lParam = (LPARAM)k->lParam;
    m->time = k->time; m->pt.x = k->ptx; m->pt.y = k->pty;
}
BOOL PeekMessage(MSG *m, HWND h, UINT lo, UINT hi, UINT remove)
{
    W32_MSG k;
    long r;
    init();
    r = CALL5(W32_GetMessage, &k, h, lo, hi, remove & PM_REMOVE ? 2 : 0);
    if (r == 2) return FALSE;
    to_msg(m, &k);
    return TRUE;
}
BOOL GetMessage(MSG *m, HWND h, UINT lo, UINT hi)
{
    W32_MSG k;
    long r;
    init();
    r = CALL5(W32_GetMessage, &k, h, lo, hi, 3);
    to_msg(m, &k);
    return r == 1;
}
BOOL TranslateMessage(const MSG *m) { return FALSE; }   /* win32k already posts WM_CHAR next to WM_KEYDOWN */
LRESULT DispatchMessage(const MSG *m)
{
    WNDPROC p;
    if (!m->hwnd) return 0;
    /* A window procedure is an address in the process that owns the window.  A message for a window that
     * belongs to another thread (a stale handle after a window slot was reused, say) must never be called
     * here: that jumps into the middle of this program's data. */
    if ((unsigned)CALL1(W32_WindowThread, m->hwnd) != my_tid) return 0;
    if (m->message == WM_TIMER && m->lParam) {
        TIMERPROC t = (TIMERPROC)m->lParam;
        t(m->hwnd, WM_TIMER, m->wParam, m->time);
        return 0;
    }
    if (m->message == WM_PAINT && (m->pt.x & 1)) SendMessage(m->hwnd, WM_NCPAINT, 1, 0);
    p = proc_of(m->hwnd);
    return p ? p(m->hwnd, m->message, m->wParam, m->lParam) : 0;
}

/* ------------------------------------------------------------------ non-client drawing (Windows 3.1) */
void w32_draw_frame3d(HDC dc, const RECT *r, int pressed)
{
    RECT t;
    HBRUSH face = w32_sys_brush(COLOR_BTNFACE), hi = w32_sys_brush(COLOR_BTNHIGHLIGHT), sh = w32_sys_brush(COLOR_BTNSHADOW);
    t = *r;
    FillRect(dc, &t, face);
    if (!pressed) {
        t.left = r->left; t.top = r->top; t.right = r->right - 1; t.bottom = r->top + 1; FillRect(dc, &t, hi);
        t.right = r->left + 1; t.bottom = r->bottom - 1; FillRect(dc, &t, hi);
        t.left = r->left + 1; t.right = r->right; t.top = r->bottom - 1; t.bottom = r->bottom; FillRect(dc, &t, sh);
        t.left = r->right - 1; t.top = r->top + 1; t.bottom = r->bottom; FillRect(dc, &t, sh);
    } else {
        t.left = r->left; t.top = r->top; t.right = r->right; t.bottom = r->top + 1; FillRect(dc, &t, sh);
        t.right = r->left + 1; t.bottom = r->bottom; FillRect(dc, &t, sh);
    }
}

/* ------------------------------------------------------------------ scroll bars (the non-client ones) */
typedef struct { HWND h; int min[2], max[2], page[2], pos[2]; } SBSTATE;
static SBSTATE sbs[24];
static SBSTATE *sb_of(HWND h, int create)
{
    int i, free_slot = -1;
    for (i = 0; i < 24; i++) {
        if (sbs[i].h == h) return &sbs[i];
        if (free_slot < 0 && (!sbs[i].h || !IsWindow(sbs[i].h))) free_slot = i;
    }
    if (!create || free_slot < 0) return 0;
    memset(&sbs[free_slot], 0, sizeof(SBSTATE));
    sbs[free_slot].h = h;
    for (i = 0; i < 2; i++) sbs[free_slot].max[i] = 100;
    return &sbs[free_slot];
}
static int sb_clamp(SBSTATE *s, int b, int pos)
{
    int hi = s->max[b] - (s->page[b] > 0 ? (int)s->page[b] - 1 : 0);
    if (pos > hi) pos = hi;
    if (pos < s->min[b]) pos = s->min[b];
    return pos;
}
static void sb_redraw(HWND h) { SendMessage(h, WM_NCPAINT, 1, 0); }
int SetScrollInfo(HWND h, int bar, const SCROLLINFO *si, BOOL redraw)
{
    SBSTATE *s = sb_of(h, 1);
    int b = bar == SB_HORZ ? 0 : 1;
    if (!s || !si || bar > SB_VERT) return 0;
    if (si->fMask & SIF_RANGE) { s->min[b] = si->nMin; s->max[b] = si->nMax; }
    if (si->fMask & SIF_PAGE) s->page[b] = (int)si->nPage;
    if (si->fMask & SIF_POS) s->pos[b] = si->nPos;
    s->pos[b] = sb_clamp(s, b, s->pos[b]);
    if (redraw) sb_redraw(h);
    return s->pos[b];
}
BOOL GetScrollInfo(HWND h, int bar, SCROLLINFO *si)
{
    SBSTATE *s = sb_of(h, 0);
    int b = bar == SB_HORZ ? 0 : 1;
    if (!si || bar > SB_VERT) return FALSE;
    if (si->fMask & SIF_RANGE) { si->nMin = s ? s->min[b] : 0; si->nMax = s ? s->max[b] : 100; }
    if (si->fMask & SIF_PAGE) si->nPage = s ? (UINT)s->page[b] : 0;
    if (si->fMask & (SIF_POS | SIF_TRACKPOS)) si->nPos = si->nTrackPos = s ? s->pos[b] : 0;
    return TRUE;
}
int SetScrollPos(HWND h, int bar, int pos, BOOL redraw)
{
    SBSTATE *s = sb_of(h, 1);
    int b = bar == SB_HORZ ? 0 : 1, old;
    if (!s || bar > SB_VERT) return 0;
    old = s->pos[b];
    s->pos[b] = sb_clamp(s, b, pos);
    if (redraw && s->pos[b] != old) sb_redraw(h);
    return old;
}
int GetScrollPos(HWND h, int bar) { SBSTATE *s = sb_of(h, 0); return s && bar <= SB_VERT ? s->pos[bar == SB_HORZ ? 0 : 1] : 0; }
BOOL SetScrollRange(HWND h, int bar, int min, int max, BOOL redraw)
{
    SCROLLINFO si;
    si.fMask = SIF_RANGE; si.nMin = min; si.nMax = max;
    return SetScrollInfo(h, bar, &si, redraw) >= 0;
}
BOOL GetScrollRange(HWND h, int bar, int *min, int *max)
{
    SCROLLINFO si;
    si.fMask = SIF_RANGE;
    if (!GetScrollInfo(h, bar, &si)) return FALSE;
    if (min) *min = si.nMin;
    if (max) *max = si.nMax;
    return TRUE;
}
/* thumb geometry along the bar: [*t0, *t1) in the bar's own coordinates; track = the room between the arrow buttons */
static void sb_thumb(SBSTATE *s, int b, int len, int sz, int *t0, int *t1)
{
    int track = len - 2 * sz, range, span, tl, pos;
    if (track < 4) track = 4;
    range = s->max[b] - s->min[b] + 1;
    if (range < 1) range = 1;
    tl = s->page[b] > 0 ? (int)((long)track * s->page[b] / range) : sz;
    if (tl < sz) tl = sz;
    if (tl > track) tl = track;
    span = s->max[b] - s->min[b] - (s->page[b] > 0 ? (int)s->page[b] - 1 : 0);
    pos = span > 0 ? (int)((long)(s->pos[b] - s->min[b]) * (track - tl) / span) : 0;
    *t0 = sz + pos;
    *t1 = *t0 + tl;
}
static void sb_glyph(HDC dc, const RECT *b, int dir)
{
    /* dir 0 up, 1 down, 2 left, 3 right: four rows (or columns) of 1, 3, 5, 7 pixels, so every caret has the same shape */
    HBRUSH br = w32_sys_brush(COLOR_WINDOWTEXT);
    int cx = (b->left + b->right) / 2, cy = (b->top + b->bottom) / 2, i;
    for (i = 0; i < 4; i++) {
        RECT r;
        int half = (dir == 0 || dir == 2) ? i : 3 - i;      /* distance from the axis: the apex is the thin end */
        if (dir < 2) { r.left = cx - half; r.right = cx + half + 1; r.top = cy - 2 + i; r.bottom = r.top + 1; }
        else { r.top = cy - half; r.bottom = cy + half + 1; r.left = cx - 2 + i; r.right = r.left + 1; }
        FillRect(dc, &r, br);
    }
}
/* the dithered trough of Windows 3.1 / NT 3.5 scroll bars: white and light gray pixels in a checkerboard */
static HBRUSH sb_trough(HDC dc)
{
    static HBRUSH b;
    static HBITMAP bm;
    if (!b) {
        HDC m = CreateCompatibleDC(dc);
        int x, y;
        HGDIOBJ o;
        if (!m) return w32_sys_brush(COLOR_SCROLLBAR);
        bm = CreateCompatibleBitmap(dc, 8, 8);
        if (!bm) { DeleteDC(m); return w32_sys_brush(COLOR_SCROLLBAR); }
        o = SelectObject(m, bm);
        for (y = 0; y < 8; y++)
            for (x = 0; x < 8; x++) SetPixel(m, x, y, ((x ^ y) & 1) ? GetSysColor(COLOR_BTNHIGHLIGHT) : GetSysColor(COLOR_SCROLLBAR));
        SelectObject(m, o);
        DeleteDC(m);
        b = CreatePatternBrush(bm);
        if (!b) return w32_sys_brush(COLOR_SCROLLBAR);
    }
    return b;
}
static void arrow(HDC dc, int cx, int cy, int up)
{
    /* four rows of 1, 3, 5, 7 pixels, filled row by row: the same shape both ways up (a polygon fill dropped the apex row) */
    HBRUSH br = w32_sys_brush(COLOR_WINDOWTEXT);
    int i;
    for (i = 0; i < 4; i++) {
        RECT r;
        int half = up ? i : 3 - i;
        r.left = cx - half; r.right = cx + half + 1;
        r.top = cy - 2 + i; r.bottom = r.top + 1;
        FillRect(dc, &r, br);
    }
}
void w32_nc_paint(HWND h)
{
    W32_NCINFO n;
    HDC dc;
    RECT r, c;
    HBRUSH black = w32_sys_brush(COLOR_WINDOWFRAME), border = w32_sys_brush(COLOR_ACTIVEBORDER);
    int f, active, i;
    char title[48];
    if (!CALL2(W32_GetWindowInfo, h, &n)) return;
    f = n.Frame;
    if (f == 0 && n.Caption.right == 0 && !n.HasMenu && !n.VScroll.right && !n.HScroll.right) return;
    dc = GetWindowDC(h);
    if (!dc) return;
    /* the non-client area never touches the client (it would erase it and its children, and cost a repaint) */
    ExcludeClipRect(dc, n.Client.left, n.Client.top, n.Client.right, n.Client.bottom);
    active = n.Active;
    /* frame */
    r.left = n.Window.left; r.top = n.Window.top; r.right = n.Window.right; r.bottom = n.Window.bottom;
    if (f > 0) {
        FillRect(dc, &r, f > 1 ? border : black);
        FrameRect(dc, &r, black);
        if (f >= 3) {
            c.left = f - 1; c.top = f - 1; c.right = r.right - f + 1; c.bottom = r.bottom - f + 1;
            FrameRect(dc, &c, black);
        }
        if (n.CanSize && f >= 3) {           /* the corner ticks that show the frame can be dragged */
            int d = n.Caption.bottom - n.Caption.top;
            RECT t;
            if (d <= 0) d = 15;
            t.left = d; t.top = 0; t.right = d + 1; t.bottom = f; FillRect(dc, &t, black);
            t.left = r.right - d - 1; t.right = r.right - d; FillRect(dc, &t, black);
            t.top = r.bottom - f; t.bottom = r.bottom; FillRect(dc, &t, black);
            t.left = d; t.right = d + 1; FillRect(dc, &t, black);
        }
    }
    /* caption */
    if (n.Caption.right > n.Caption.left) {
        RECT cap = { 0, 0, 0, 0 };
        cap.left = n.Caption.left; cap.top = n.Caption.top; cap.right = n.Caption.right; cap.bottom = n.Caption.bottom;
        FillRect(dc, &cap, w32_sys_brush(active ? COLOR_ACTIVECAPTION : COLOR_INACTIVECAPTION));
        r.left = cap.left; r.top = cap.bottom; r.right = cap.right; r.bottom = cap.bottom + 1;
        FillRect(dc, &r, black);
        GetWindowText(h, title, sizeof title);
        {
            RECT tr = cap;
            if (n.SysMenu.right > n.SysMenu.left) tr.left = n.SysMenu.right;
            if (n.MinBox.right > n.MinBox.left) tr.right = n.MinBox.left;
            else if (n.MaxBox.right > n.MaxBox.left) tr.right = n.MaxBox.left;
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, GetSysColor(active ? COLOR_CAPTIONTEXT : COLOR_INACTIVECAPTIONTEXT));
            DrawText(dc, title, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        if (n.SysMenu.right > n.SysMenu.left) {
            RECT b, bar;
            b.left = n.SysMenu.left; b.top = n.SysMenu.top; b.right = n.SysMenu.right; b.bottom = n.SysMenu.bottom;
            w32_draw_frame3d(dc, &b, 0);
            FrameRect(dc, &b, black);
            bar.left = b.left + 4; bar.right = b.right - 4; bar.top = (b.top + b.bottom) / 2 - 1; bar.bottom = bar.top + 3;
            FillRect(dc, &bar, black);
        }
        if (n.MinBox.right > n.MinBox.left) {
            RECT b;
            b.left = n.MinBox.left; b.top = n.MinBox.top; b.right = n.MinBox.right; b.bottom = n.MinBox.bottom;
            w32_draw_frame3d(dc, &b, 0);
            FrameRect(dc, &b, black);
            arrow(dc, (b.left + b.right) / 2, (b.top + b.bottom) / 2, 0);
        }
        if (n.MaxBox.right > n.MaxBox.left) {
            RECT b;
            b.left = n.MaxBox.left; b.top = n.MaxBox.top; b.right = n.MaxBox.right; b.bottom = n.MaxBox.bottom;
            w32_draw_frame3d(dc, &b, 0);
            FrameRect(dc, &b, black);
            if (n.Zoomed) { arrow(dc, (b.left + b.right) / 2, (b.top + b.bottom) / 2 - 3, 1); arrow(dc, (b.left + b.right) / 2, (b.top + b.bottom) / 2 + 3, 0); }
            else arrow(dc, (b.left + b.right) / 2, (b.top + b.bottom) / 2, 1);
        }
    }
    if (n.HasMenu) {
        RECT bar;
        bar.left = n.MenuBar.left; bar.top = n.MenuBar.top; bar.right = n.MenuBar.right; bar.bottom = n.MenuBar.bottom;
        FillRect(dc, &bar, w32_sys_brush(COLOR_MENU));
        w32_draw_menubar(dc, h, &bar);
        r.left = bar.left; r.right = bar.right; r.top = bar.bottom; r.bottom = bar.bottom + 1;
        FillRect(dc, &r, black);
    }
    for (i = 0; i < 2; i++) {            /* scroll bar areas: a gray trough, arrow buttons and a thumb */
        const W32_RECT *s = i == 0 ? &n.VScroll : &n.HScroll;
        RECT sr, b1, b2;
        int sz;
        if (s->right <= s->left) continue;
        sr.left = s->left; sr.top = s->top; sr.right = s->right; sr.bottom = s->bottom;
        FillRect(dc, &sr, sb_trough(dc));
        sz = i == 0 ? s->right - s->left : s->bottom - s->top;
        b1 = sr; b2 = sr;
        if (i == 0) { b1.bottom = b1.top + sz; b2.top = b2.bottom - sz; }
        else { b1.right = b1.left + sz; b2.left = b2.right - sz; }
        w32_draw_frame3d(dc, &b1, 0); FrameRect(dc, &b1, black); sb_glyph(dc, &b1, i == 0 ? 0 : 2);
        w32_draw_frame3d(dc, &b2, 0); FrameRect(dc, &b2, black); sb_glyph(dc, &b2, i == 0 ? 1 : 3);
        {
            SBSTATE *st = sb_of(h, 0);
            int len = i == 0 ? s->bottom - s->top : s->right - s->left, t0, t1;
            if (st && st->max[i ? 0 : 1] > st->min[i ? 0 : 1] && len > 3 * sz) {
                RECT th = sr;
                int bb = i == 0 ? 1 : 0;
                sb_thumb(st, bb, len, sz, &t0, &t1);
                if (i == 0) { th.top = sr.top + t0; th.bottom = sr.top + t1; } else { th.left = sr.left + t0; th.right = sr.left + t1; }
                w32_draw_frame3d(dc, &th, 0); FrameRect(dc, &th, black);
            }
        }
    }
    ReleaseDC(h, dc);
}

/* ------------------------------------------------------------------ DefWindowProc */
static void track_move_size(HWND h, int hit, int sx, int sy)
{
    RECT start;
    MSG m;
    int min_w, min_h;
    GetWindowRect(h, &start);
    min_w = GetSystemMetrics(SM_CXMIN);
    min_h = GetSystemMetrics(SM_CYMIN);
    if (min_w < 40) min_w = 40;
    if (min_h < 30) min_h = 30;
    SetCapture(h);
    for (;;) {
        if (!GetMessage(&m, 0, 0, 0)) { PostQuitMessage((int)m.wParam); break; }
        if (m.message == WM_LBUTTONUP) break;
        if (m.message == WM_MOUSEMOVE) {
            int dx = m.pt.x - sx, dy = m.pt.y - sy;
            RECT r = start;
            if (hit == HTCAPTION) { r.left += dx; r.right += dx; r.top += dy; r.bottom += dy; }
            else {
                if (hit == HTLEFT || hit == HTTOPLEFT || hit == HTBOTTOMLEFT) r.left += dx;
                if (hit == HTRIGHT || hit == HTTOPRIGHT || hit == HTBOTTOMRIGHT) r.right += dx;
                if (hit == HTTOP || hit == HTTOPLEFT || hit == HTTOPRIGHT) r.top += dy;
                if (hit == HTBOTTOM || hit == HTBOTTOMLEFT || hit == HTBOTTOMRIGHT) r.bottom += dy;
                if (r.right - r.left < min_w) { if (hit == HTLEFT || hit == HTTOPLEFT || hit == HTBOTTOMLEFT) r.left = r.right - min_w; else r.right = r.left + min_w; }
                if (r.bottom - r.top < min_h) { if (hit == HTTOP || hit == HTTOPLEFT || hit == HTTOPRIGHT) r.top = r.bottom - min_h; else r.bottom = r.top + min_h; }
            }
            SetWindowPos(h, 0, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | (hit == HTCAPTION ? SWP_NOSIZE : 0));
            continue;
        }
        TranslateMessage(&m);
        DispatchMessage(&m);
    }
    ReleaseCapture();
}

/* a click in a window's own scroll bar: arrows and the trough send one WM_xSCROLL, the thumb is dragged */
static void sb_click(HWND h, int vert, int x, int y)
{
    W32_NCINFO n;
    SBSTATE *st = sb_of(h, 0);
    RECT wr;
    const W32_RECT *s;
    int b = vert ? 1 : 0, sz, len, t0, t1, at, code = -1, thumb = 0, grab = 0;
    UINT wm = vert ? WM_VSCROLL : WM_HSCROLL;
    CALL2(W32_GetWindowInfo, h, &n);
    s = vert ? &n.VScroll : &n.HScroll;
    GetWindowRect(h, &wr);
    x -= wr.left; y -= wr.top;
    sz = vert ? s->right - s->left : s->bottom - s->top;
    len = vert ? s->bottom - s->top : s->right - s->left;
    at = vert ? y - s->top : x - s->left;
    if (!st) st = sb_of(h, 1);
    if (!st) return;
    sb_thumb(st, b, len, sz, &t0, &t1);
    if (at < sz) code = SB_LINEUP;
    else if (at >= len - sz) code = SB_LINEDOWN;
    else if (at < t0) code = SB_PAGEUP;
    else if (at >= t1) code = SB_PAGEDOWN;
    else { thumb = 1; grab = at - t0; }
    if (!thumb) {
        SendMessage(h, wm, (WPARAM)code, 0);
        SendMessage(h, wm, SB_ENDSCROLL, 0);
        return;
    }
    {
        MSG m;
        int pos = st->pos[b], track = len - 2 * sz, tl = t1 - t0, span;
        span = st->max[b] - st->min[b] - (st->page[b] > 0 ? st->page[b] - 1 : 0);
        SetCapture(h);
        for (;;) {
            if (!GetMessage(&m, 0, 0, 0)) { PostQuitMessage((int)m.wParam); break; }
            if (m.message == WM_MOUSEMOVE || m.message == WM_LBUTTONUP) {
                int v = (vert ? m.pt.y - wr.top - s->top : m.pt.x - wr.left - s->left) - grab - sz;
                int room = track - tl;
                pos = room > 0 ? st->min[b] + (int)((long)v * span / room) : st->min[b];
                if (pos < st->min[b]) pos = st->min[b];
                if (pos > st->min[b] + span) pos = st->min[b] + span;
                SendMessage(h, wm, (WPARAM)((m.message == WM_LBUTTONUP ? SB_THUMBPOSITION : SB_THUMBTRACK) | ((unsigned)pos << 16)), 0);
                if (m.message == WM_LBUTTONUP) break;
            } else { TranslateMessage(&m); DispatchMessage(&m); }
        }
        ReleaseCapture();
        SendMessage(h, wm, SB_ENDSCROLL, 0);
    }
}
LRESULT w32_def_nc_mouse(HWND h, UINT msg, WPARAM hit, LPARAM l)
{
    int x = (short)(l & 0xFFFF), y = (short)((l >> 16) & 0xFFFF);
    if (msg != WM_NCLBUTTONDOWN) return 0;
    switch (hit) {
    case HTCAPTION: {
        W32_NCINFO n;
        CALL2(W32_GetWindowInfo, h, &n);
        if (n.CanMove && !n.Zoomed) track_move_size(h, HTCAPTION, x, y);
        break;
    }
    case HTLEFT: case HTRIGHT: case HTTOP: case HTBOTTOM: case HTTOPLEFT: case HTTOPRIGHT: case HTBOTTOMLEFT: case HTBOTTOMRIGHT:
        track_move_size(h, (int)hit, x, y);
        break;
    case HTSYSMENU: SendMessage(h, WM_SYSCOMMAND, SC_CLOSE, l); break;
    case HTZOOM: {
        W32_NCINFO n;
        CALL2(W32_GetWindowInfo, h, &n);
        SendMessage(h, WM_SYSCOMMAND, n.Zoomed ? SC_RESTORE : SC_MAXIMIZE, l);
        break;
    }
    case HTREDUCE: SendMessage(h, WM_SYSCOMMAND, SC_MINIMIZE, l); break;
    case HTVSCROLL: sb_click(h, 1, x, y); break;
    case HTHSCROLL: sb_click(h, 0, x, y); break;
    case HTMENU: {
        W32_NCINFO n;
        RECT bar;
        CALL2(W32_GetWindowInfo, h, &n);
        bar.left = n.MenuBar.left; bar.top = n.MenuBar.top; bar.right = n.MenuBar.right; bar.bottom = n.MenuBar.bottom;
        w32_menu_click(h, &bar, x, y);
        break;
    }
    }
    return 0;
}
LRESULT DefWindowProc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_NCCREATE: return 1;
    case WM_NCPAINT: w32_nc_paint(h); return 0;
    case WM_NCACTIVATE: w32_nc_paint(h); return 1;
    case WM_NCHITTEST: {
        int x = (short)(l & 0xFFFF), y = (short)((l >> 16) & 0xFFFF);
        return (LRESULT)CALL3(W32_HitTest, h, x, y);
    }
    case WM_NCLBUTTONDOWN: case WM_NCLBUTTONUP: case WM_NCMOUSEMOVE: return w32_def_nc_mouse(h, msg, w, l);
    case WM_ERASEBKGND: {
        RECT r;
        HBRUSH b = w32_class_brush((unsigned)GetClassLong(h, GCL_HBRBACKGROUND));
        if (!b) return 0;
        GetClientRect(h, &r);
        FillRect((HDC)w, &r, b);
        return 1;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(h, &ps);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_SYSCOMMAND:
        switch (w & 0xFFF0) {
        case SC_CLOSE: SendMessage(h, WM_CLOSE, 0, 0); break;
        case SC_MAXIMIZE: ShowWindow(h, SW_SHOWMAXIMIZED); break;
        case SC_RESTORE: ShowWindow(h, SW_RESTORE); break;
        case SC_MINIMIZE: break;                    /* no icons or task bar yet: the button is only drawn */
        }
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(w) != WA_INACTIVE) { HWND f = GetFocus(); if (!f || !IsWindow(f)) SetFocus(h); }
        w32_nc_paint(h);
        return 0;
    case WM_SETTEXT: SetWindowText(h, (LPCSTR)l); return 1;
    case WM_GETTEXT: return GetWindowText(h, (LPSTR)l, (int)w);
    case WM_GETTEXTLENGTH: { char b[48]; return GetWindowText(h, b, sizeof b); }
    case WM_QUERYENDSESSION: return 1;
    case WM_SETCURSOR: return 0;
    case WM_GETDLGCODE: return 0;
    case WM_MOUSEACTIVATE: return 1;
    }
    return 0;
}

/* ------------------------------------------------------------------ MessageBox */
static int msgbox_result;
static const char *msgbox_text;
static int msgbox_lines;
static int msgbox_th, msgbox_area, msgbox_vs;   /* text height, visible text height, scrolled? */
static LRESULT msgbox_proc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        RECT r;
        HDC dc = BeginPaint(h, &ps);
        GetClientRect(h, &r);
        r.left += 10; r.top += 8; r.right -= 10;
        if (msgbox_vs) {
            IntersectClipRect(dc, 0, 0, r.right + 10, 8 + msgbox_area);
            r.top -= GetScrollPos(h, SB_VERT);
        }
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
        DrawText(dc, msgbox_text, -1, &r, DT_LEFT | DT_WORDBREAK);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_VSCROLL: {
        int p = GetScrollPos(h, SB_VERT), code = LOWORD(w), step = 12, page = msgbox_area - 12, mx = msgbox_th - msgbox_area;
        if (code == SB_LINEUP) p -= step;
        else if (code == SB_LINEDOWN) p += step;
        else if (code == SB_PAGEUP) p -= page;
        else if (code == SB_PAGEDOWN) p += page;
        else if (code == SB_THUMBTRACK || code == SB_THUMBPOSITION) p = (int)((unsigned)w >> 16);
        else return 0;
        if (p > mx) p = mx;
        if (p < 0) p = 0;
        SetScrollPos(h, SB_VERT, p, TRUE);
        { RECT r; GetClientRect(h, &r); r.bottom = 8 + msgbox_area; InvalidateRect(h, &r, TRUE); }
        return 0;
    }
    case WM_COMMAND:
        msgbox_result = (int)(w & 0xFFFF);
        PostMessage(h, WM_CLOSE, 0, 0);
        return 0;
    case WM_CLOSE:
        if (!msgbox_result) msgbox_result = IDCANCEL;
        DestroyWindow(h);
        return 0;
    }
    return DefWindowProc(h, msg, w, l);
}
int MessageBox(HWND owner, LPCSTR text, LPCSTR caption, UINT type)
{
    static int registered;
    WNDCLASS wc;
    HWND h;
    MSG m;
    RECT tr;
    HDC sdc;
    TEXTMETRIC tm;
    int bw, bh, ids[3], n = 0, i, W, H, sw, sh, cw, ch, total, defb = (type & 0x0F00) >> 8;
    const char *names[3];
    init();
    if (!registered) {
        wc.style = 0; wc.lpfnWndProc = msgbox_proc; wc.cbClsExtra = wc.cbWndExtra = 0; wc.hInstance = 0; wc.hIcon = 0; wc.hCursor = 0;
        wc.hbrBackground = COLOR_BTNFACE + 1; wc.lpszMenuName = 0; wc.lpszClassName = "NeptuneMsgBox";
        RegisterClass(&wc);
        registered = 1;
    }
    switch (type & 0x0F) {
    case MB_OKCANCEL: ids[0] = IDOK; names[0] = "OK"; ids[1] = IDCANCEL; names[1] = "Cancel"; n = 2; break;
    case MB_YESNO: ids[0] = IDYES; names[0] = "Yes"; ids[1] = IDNO; names[1] = "No"; n = 2; break;
    case MB_YESNOCANCEL: ids[0] = IDYES; names[0] = "Yes"; ids[1] = IDNO; names[1] = "No"; ids[2] = IDCANCEL; names[2] = "Cancel"; n = 3; break;
    default: ids[0] = IDOK; names[0] = "OK"; n = 1; break;
    }
    sdc = GetDC(0);
    GetTextMetrics(sdc, &tm);
    ReleaseDC(0, sdc);
    sw = GetSystemMetrics(SM_CXSCREEN); sh = GetSystemMetrics(SM_CYWORK);
    bw = 8 * tm.tmAveCharWidth + 6; bh = tm.tmHeight + 8;
    cw = sw - 24 - 2 * GetSystemMetrics(SM_CXDLGFRAME);
    tr.left = 0; tr.top = 0; tr.right = cw - 20 > 240 ? 240 : cw - 20; tr.bottom = 0;
    if (tr.right < 4 * bw) tr.right = 4 * bw;
    msgbox_text = text;
    {
        HDC dc = GetDC(0);
        DrawText(dc, text, -1, &tr, DT_CALCRECT | DT_WORDBREAK);
        ReleaseDC(0, dc);
    }
    total = n * bw + (n - 1) * 8;
    cw = tr.right - tr.left;
    if (cw < total) cw = total;
    cw += 20;
    msgbox_th = tr.bottom - tr.top;
    ch = 8 + msgbox_th + 14 + bh + 8;
    W = sw > 320 ? 320 : sw;                  /* at most 320 wide, centered */
    cw = W - 2 * GetSystemMetrics(SM_CXDLGFRAME);
    msgbox_vs = 0;
    if (ch + 2 * GetSystemMetrics(SM_CYDLGFRAME) + GetSystemMetrics(SM_CYCAPTION) > sh) {
        /* too tall for the screen: scroll the text (a vertical bar), laid out again for the narrower client */
        int maxch = sh - 2 * GetSystemMetrics(SM_CYDLGFRAME) - GetSystemMetrics(SM_CYCAPTION);
        HDC dc = GetDC(0);
        tr.left = 0; tr.top = 0; tr.right = cw - 20 - GetSystemMetrics(SM_CXVSCROLL); tr.bottom = 0;
        DrawText(dc, text, -1, &tr, DT_CALCRECT | DT_WORDBREAK);
        ReleaseDC(0, dc);
        msgbox_th = tr.bottom - tr.top;
        ch = maxch;
        msgbox_vs = 1;
        cw -= GetSystemMetrics(SM_CXVSCROLL);
        msgbox_area = ch - 8 - 14 - bh - 8;
    }
    H = ch + 2 * GetSystemMetrics(SM_CYDLGFRAME) + GetSystemMetrics(SM_CYCAPTION);
    msgbox_result = 0;
    h = CreateWindowEx(WS_EX_DLGMODALFRAME, "NeptuneMsgBox", caption ? caption : "", WS_POPUP | WS_CAPTION | WS_SYSMENU | (msgbox_vs ? WS_VSCROLL : 0), (sw - W) / 2, (sh - H) / 2, W, H, 0, 0, 0, 0);   /* owner is not parent: a popup lives on the desktop */
    if (!h) return 0;
    if (msgbox_vs) {
        SCROLLINFO si;
        si.cbSize = sizeof(si); si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS; si.nMin = 0; si.nMax = msgbox_th - 1; si.nPage = msgbox_area; si.nPos = 0;
        SetScrollInfo(h, SB_VERT, &si, FALSE);
    }
    for (i = 0; i < n; i++) {
        int x = (cw - total) / 2 + i * (bw + 8);
        HWND b = CreateWindow("BUTTON", names[i], WS_CHILD | WS_VISIBLE | WS_TABSTOP | (i == defb ? BS_DEFPUSHBUTTON : BS_PUSHBUTTON), x, ch - bh - 8, bw, bh, h, (HMENU)ids[i], 0, 0);
        if (i == defb && b) SetFocus(b);
    }
    ShowWindow(h, SW_SHOWNORMAL);
    if (owner) EnableWindow(owner, FALSE);
    while (IsWindow(h) && GetMessage(&m, 0, 0, 0)) {
        TranslateMessage(&m);
        DispatchMessage(&m);
    }
    if (owner) EnableWindow(owner, TRUE);
    return msgbox_result;
}

/* ------------------------------------------------------------------ wsprintf (%d %i %u %x %X %c %s %%, l and 0/width flags) */
#include <stdarg.h>
int wsprintf(LPSTR out, LPCSTR f, ...)
{
    va_list ap;
    char *o = out;
    va_start(ap, f);
    while (*f) {
        char tmp[16];
        int n, pad = 0, zero = 0, neg = 0, base = 10, upper = 0, left = 0;
        unsigned long v;
        if (*f != '%') { *o++ = *f++; continue; }
        f++;
        if (*f == '-') { left = 1; f++; }
        if (*f == '0') { zero = 1; f++; }
        while (*f >= '0' && *f <= '9') pad = pad * 10 + (*f++ - '0');
        if (*f == 'l') f++;
        switch (*f) {
        case 's': {
            const char *s = va_arg(ap, const char *);
            int len = 0;
            if (!s) s = "(null)";
            while (s[len]) len++;
            if (!left) while (pad > len) { *o++ = ' '; pad--; }
            while (*s) { *o++ = *s++; pad--; }
            if (left) while (pad > 0) { *o++ = ' '; pad--; }
            f++;
            continue;
        }
        case 'c': {
            if (!left) while (pad > 1) { *o++ = ' '; pad--; }
            *o++ = (char)va_arg(ap, int); pad--;
            if (left) while (pad > 0) { *o++ = ' '; pad--; }
            f++;
            continue;
        }
        case '%': *o++ = '%'; f++; continue;
        case 'd': case 'i': { long x = va_arg(ap, int); if (x < 0) { neg = 1; v = (unsigned long)-x; } else v = (unsigned long)x; break; }
        case 'x': v = va_arg(ap, unsigned); base = 16; break;
        case 'X': v = va_arg(ap, unsigned); base = 16; upper = 1; break;
        case 'u': v = va_arg(ap, unsigned); break;
        default: *o++ = *f ? *f : '%'; if (*f) f++; continue;
        }
        f++;
        n = 0;
        do { int d = (int)(v % base); tmp[n++] = (char)(d < 10 ? '0' + d : (upper ? 'A' : 'a') + d - 10); v /= base; } while (v);
        if (neg) { if (zero && !left) { *o++ = '-'; pad--; } else tmp[n++] = '-'; }
        if (!left) while (pad > n) { *o++ = zero ? '0' : ' '; pad--; }
        pad -= n;
        while (n) *o++ = tmp[--n];
        if (left) while (pad > 0) { *o++ = ' '; pad--; }
    }
    *o = 0;
    va_end(ap);
    return (int)(o - out);
}
