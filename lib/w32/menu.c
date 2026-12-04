/* Basic Windows 3.1 style menus: a menu bar under the caption and one level of drop-down popups.
 * Menus live in the client library; win32k only knows "this top-level window has a menu" (its id). */
#include "w32.h"

#define MAXM 12
#define MAXI 16
typedef struct { char text[24]; UINT id; UINT flags; HMENU sub; } MItem;
typedef struct { int used; int n; MItem it[MAXI]; } Menu;
static Menu menus[MAXM];

static Menu *M(HMENU h) { return (h >= 1 && h <= MAXM && menus[h - 1].used) ? &menus[h - 1] : 0; }
HMENU CreateMenu(void)
{
    int i;
    for (i = 0; i < MAXM; i++)
        if (!menus[i].used) { menus[i].used = 1; menus[i].n = 0; return (HMENU)(i + 1); }
    return 0;
}
HMENU CreatePopupMenu(void) { return CreateMenu(); }
BOOL DestroyMenu(HMENU h)
{
    Menu *m = M(h);
    int i;
    if (!m) return FALSE;
    for (i = 0; i < m->n; i++) if (m->it[i].flags & MF_POPUP) DestroyMenu(m->it[i].sub);
    m->used = 0;
    return TRUE;
}
BOOL AppendMenu(HMENU h, UINT flags, UINT id, LPCSTR text)
{
    Menu *m = M(h);
    MItem *it;
    int i = 0;
    if (!m || m->n >= MAXI) return FALSE;
    it = &m->it[m->n++];
    it->flags = flags;
    it->id = id;
    it->sub = (flags & MF_POPUP) ? (HMENU)id : 0;
    if (!(flags & MF_SEPARATOR) && text) for (; text[i] && i < 23; i++) it->text[i] = text[i];
    it->text[i] = 0;
    return TRUE;
}
BOOL CheckMenuItem(HMENU h, UINT id, UINT flags)
{
    Menu *m = M(h);
    int i;
    if (!m) return FALSE;
    for (i = 0; i < m->n; i++)
        if (m->it[i].id == id) { if (flags & MF_CHECKED) m->it[i].flags |= MF_CHECKED; else m->it[i].flags &= ~MF_CHECKED; return TRUE; }
    return FALSE;
}
BOOL SetMenu(HWND h, HMENU m)
{
    if (!IsWindow(h) || (GetWindowLong(h, GWL_STYLE) & WS_CHILD)) return FALSE;
    SetWindowLong(h, GWL_ID, (LONG)m);          /* win32k recomputes the client area */
    SendMessage(h, WM_NCPAINT, 1, 0);
    InvalidateRect(h, 0, TRUE);
    return TRUE;
}
HMENU GetMenu(HWND h) { return (GetWindowLong(h, GWL_STYLE) & WS_CHILD) ? 0 : (HMENU)GetWindowLong(h, GWL_ID); }

static int text_w(HDC dc, const char *s)
{
    SIZE z;
    char b[64];
    int n = 0;
    for (; *s && n < 63; s++) {            /* the & prefix is not drawn */
        if (*s == '&' && s[1]) s++;
        b[n++] = *s;
    }
    GetTextExtentPoint(dc, b, n, &z);
    return z.cx;
}
static int item_x(HDC dc, Menu *m, int idx, int x0)
{
    int i, x = x0;
    for (i = 0; i < idx; i++) x += text_w(dc, m->it[i].text) + 16;
    return x;
}
void w32_draw_menubar(HDC dc, HWND h, const RECT *bar)
{
    Menu *m = M(GetMenu(h));
    int i, x;
    if (!m) return;
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(COLOR_MENUTEXT));
    x = bar->left + 8;
    for (i = 0; i < m->n; i++) {
        RECT r;
        r.left = x; r.top = bar->top; r.right = x + text_w(dc, m->it[i].text); r.bottom = bar->bottom;
        DrawText(dc, m->it[i].text, -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        x = r.right + 16;
    }
}

/* Drop-down: draws the popup, runs a small modal loop, returns the chosen command id or 0. */
static UINT popup_loop(HWND owner, Menu *m, int sx, int sy)
{
    HDC dc = GetDC(0);
    TEXTMETRIC tm;
    RECT box;
    int i, w = 60, ih, sel = -1, sw, sh;
    UINT result = 0;
    int armed = 0;            /* the release of the click that opened the menu must not close it */
    MSG msg;
    GetTextMetrics(dc, &tm);
    ih = tm.tmHeight + 4;
    for (i = 0; i < m->n; i++) { int t = text_w(dc, m->it[i].text) + 24; if (t > w) w = t; }
    sw = GetSystemMetrics(SM_CXSCREEN); sh = GetSystemMetrics(SM_CYSCREEN);
    box.left = sx; box.top = sy; box.right = sx + w + 2; box.bottom = sy + m->n * ih + 2;
    if (box.right > sw) { box.left -= box.right - sw; box.right = sw; }
    if (box.bottom > sh) { box.top -= box.bottom - sh; box.bottom = sh; }
    SetCapture(owner);
    for (;;) {
        POINT p;
        int idx = -1, redraw;
        RECT r;
        /* paint */
        FillRect(dc, &box, w32_sys_brush(COLOR_MENU));
        FrameRect(dc, &box, w32_sys_brush(COLOR_WINDOWFRAME));
        SetBkMode(dc, TRANSPARENT);
        for (i = 0; i < m->n; i++) {
            MItem *it = &m->it[i];
            r.left = box.left + 1; r.right = box.right - 1; r.top = box.top + 1 + i * ih; r.bottom = r.top + ih;
            if (it->flags & MF_SEPARATOR) {
                RECT l = r; l.top += ih / 2; l.bottom = l.top + 1; FillRect(dc, &l, w32_sys_brush(COLOR_WINDOWFRAME));
                continue;
            }
            if (i == sel) FillRect(dc, &r, w32_sys_brush(COLOR_HIGHLIGHT));
            SetTextColor(dc, (it->flags & (MF_GRAYED | MF_DISABLED)) ? GetSysColor(COLOR_GRAYTEXT) : GetSysColor(i == sel ? COLOR_HIGHLIGHTTEXT : COLOR_MENUTEXT));
            r.left += 4;
            if (it->flags & MF_CHECKED) DrawText(dc, "x", 1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            r.left += 12;
            DrawText(dc, it->text, -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }
        redraw = 0;
        while (!redraw) {
            if (!GetMessage(&msg, 0, 0, 0)) { PostQuitMessage((int)msg.wParam); goto done; }
            p = msg.pt;
            if (msg.message == WM_MOUSEMOVE || msg.message == WM_LBUTTONDOWN || msg.message == WM_LBUTTONUP) {
                if (p.x > box.left && p.x < box.right && p.y > box.top && p.y < box.bottom)
                    idx = (p.y - box.top - 1) / ih;
                if (idx >= m->n || (idx >= 0 && (m->it[idx].flags & (MF_SEPARATOR | MF_GRAYED | MF_DISABLED)))) idx = -1;
                if (msg.message == WM_MOUSEMOVE) { if (idx != sel) { sel = idx; redraw = 1; } }
                else if (msg.message == WM_LBUTTONUP || msg.message == WM_LBUTTONDOWN) {
                    if (msg.message == WM_LBUTTONUP && idx < 0 && !armed) { armed = 1; continue; }
                    armed = 1;
                    if (idx >= 0) result = m->it[idx].id;
                    if (msg.message == WM_LBUTTONUP || idx < 0) goto done;
                }
            } else if (msg.message == WM_KEYDOWN) {
                if (msg.wParam == VK_ESCAPE) goto done;
                if (msg.wParam == VK_DOWN || msg.wParam == VK_UP) {
                    int d = msg.wParam == VK_DOWN ? 1 : -1, k = sel;
                    for (i = 0; i < m->n; i++) {
                        k = (k + d + m->n) % m->n;
                        if (!(m->it[k].flags & (MF_SEPARATOR | MF_GRAYED | MF_DISABLED))) { sel = k; break; }
                    }
                    redraw = 1;
                } else if (msg.wParam == VK_RETURN) {
                    if (sel >= 0) result = m->it[sel].id;
                    goto done;
                }
            } else DispatchMessage(&msg);
        }
    }
done:
    ReleaseCapture();
    ReleaseDC(0, dc);
    /* repaint what the popup covered */
    InvalidateRect(0, 0, TRUE);
    {
        HWND top = owner;
        InvalidateRect(top, 0, TRUE);
        SendMessage(top, WM_NCPAINT, 1, 0);
    }
    return result;
}
BOOL w32_menu_click(HWND h, const RECT *bar, int x, int y)
{
    Menu *m = M(GetMenu(h));
    HDC dc;
    int i, cx;
    POINT o;
    UINT cmd = 0;
    if (!m) return FALSE;
    { RECT wr; GetWindowRect(h, &wr); x -= wr.left; y -= wr.top; }      /* hit coordinates arrive in screen space */
    dc = GetWindowDC(h);
    cx = bar->left + 8;
    for (i = 0; i < m->n; i++) {
        int w = text_w(dc, m->it[i].text);
        if (x >= cx - 8 && x < cx + w + 8) {
            o.x = 0; o.y = 0;
            ClientToScreen(h, &o);
            ReleaseDC(h, dc);
            {
                W32_NCINFO n;
                POINT wo;
                RECT wr;
                GetWindowRect(h, &wr);
                wo.x = wr.left; wo.y = wr.top;
                CALL2(W32_GetWindowInfo, h, &n);
                if (m->it[i].flags & MF_POPUP) {
                    Menu *sub = M(m->it[i].sub);
                    HDC d2 = GetWindowDC(h);
                    int px = wo.x + item_x(d2, m, i, bar->left + 8) - 8, py = wo.y + bar->bottom + 1;
                    ReleaseDC(h, d2);
                    if (sub) cmd = popup_loop(h, sub, px, py);
                } else cmd = m->it[i].id;
            }
            if (cmd) PostMessage(h, WM_COMMAND, cmd, 0);
            return TRUE;
        }
        cx += w + 16;
    }
    ReleaseDC(h, dc);
    return FALSE;
}
