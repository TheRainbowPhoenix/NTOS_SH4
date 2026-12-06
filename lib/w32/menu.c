/* Basic Windows 3.1 style menus: a menu bar under the caption and one level of drop-down popups.
 * Menus live in the client library; win32k only knows "this top-level window has a menu" (its id). */
#include "w32.h"

#define MAXM 20
#define MAXI 48
typedef struct { char text[32]; UINT id; UINT flags; HMENU sub; } MItem;
typedef struct { int used; int n; int first; MItem it[MAXI]; } Menu;   /* first: leftmost menu bar item shown */
static Menu menus[MAXM];

static Menu *M(HMENU h) { return (h >= 1 && h <= MAXM && menus[h - 1].used) ? &menus[h - 1] : 0; }
HMENU CreateMenu(void)
{
    int i;
    for (i = 0; i < MAXM; i++)
        if (!menus[i].used) { menus[i].used = 1; menus[i].n = 0; menus[i].first = 0; return (HMENU)(i + 1); }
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
    if (!(flags & MF_SEPARATOR) && text) for (; text[i] && i < 31; i++) it->text[i] = text[i];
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
    for (; *s && *s != '\t' && n < 63; s++) {            /* the & prefix is not drawn; text after a tab is the accelerator column */
        if (*s == '&' && s[1]) s++;
        b[n++] = *s;
    }
    GetTextExtentPoint(dc, b, n, &z);
    return z.cx;
}
static int item_x(HDC dc, Menu *m, int idx, int x0)
{
    int i, x = x0;
    for (i = m->first; i < idx; i++) x += text_w(dc, m->it[i].text) + 16;
    return x;
}
static void tri(HDC dc, const RECT *r, int dir, int on);
/* A menu bar wider than the window shows a pair of arrow buttons at its right end that scroll the items. */
static int bar_limit(HDC dc, Menu *m, const RECT *bar, int *aw)
{
    int i, total = 8;
    *aw = bar->bottom - bar->top;
    for (i = 0; i < m->n; i++) total += text_w(dc, m->it[i].text) + 16;
    return total > bar->right - bar->left || m->first > 0 ? bar->right - 2 * *aw : bar->right;
}
void w32_draw_menubar(HDC dc, HWND h, const RECT *bar)
{
    Menu *m = M(GetMenu(h));
    int i, x, aw, limit, more = 0, scrolled;
    if (!m) return;
    limit = bar_limit(dc, m, bar, &aw);
    scrolled = limit != bar->right;
    if (m->first >= m->n) m->first = m->n ? m->n - 1 : 0;
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(COLOR_MENUTEXT));
    x = bar->left + 8;
    for (i = m->first; i < m->n; i++) {
        RECT r;
        int w = text_w(dc, m->it[i].text);
        if (x + w + 8 > limit && scrolled) { more = 1; break; }
        r.left = x; r.top = bar->top; r.right = x + w; r.bottom = bar->bottom;
        DrawText(dc, m->it[i].text, -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        x = r.right + 16;
    }
    if (scrolled) {
        RECT a, b;
        a.left = limit; a.right = limit + aw; a.top = bar->top; a.bottom = bar->bottom;
        b = a; b.left = a.right; b.right = b.left + aw;
        w32_draw_frame3d(dc, &a, 0); FrameRect(dc, &a, w32_sys_brush(COLOR_WINDOWFRAME)); tri(dc, &a, 2, m->first > 0);
        w32_draw_frame3d(dc, &b, 0); FrameRect(dc, &b, w32_sys_brush(COLOR_WINDOWFRAME)); tri(dc, &b, 3, more);
    }
}

/* a small solid triangle in a row of the popup or the menu bar; dir: 0 up, 1 down, 2 left, 3 right */
static void tri(HDC dc, const RECT *r, int dir, int on)
{
    POINT p[3];
    int cx = (r->left + r->right) / 2, cy = (r->top + r->bottom) / 2;
    HGDIOBJ ob = SelectObject(dc, w32_sys_brush(on ? COLOR_MENUTEXT : COLOR_GRAYTEXT)), op = SelectObject(dc, GetStockObject(NULL_PEN));
    if (dir == 0) { p[0].x = cx - 4; p[0].y = cy + 2; p[1].x = cx + 5; p[1].y = cy + 2; p[2].x = cx; p[2].y = cy - 3; }
    else if (dir == 1) { p[0].x = cx - 4; p[0].y = cy - 2; p[1].x = cx + 5; p[1].y = cy - 2; p[2].x = cx; p[2].y = cy + 3; }
    else if (dir == 2) { p[0].x = cx + 2; p[0].y = cy - 4; p[1].x = cx + 2; p[1].y = cy + 5; p[2].x = cx - 3; p[2].y = cy; }
    else { p[0].x = cx - 2; p[0].y = cy - 4; p[1].x = cx - 2; p[1].y = cy + 5; p[2].x = cx + 3; p[2].y = cy; }
    Polygon(dc, p, 3);
    SelectObject(dc, op);
    SelectObject(dc, ob);
}
/* a check mark, 7 x 7 */
static void check(HDC dc, int x, int y, COLORREF c)
{
    static const char *g[7] = { "......#", ".....##", "#...##.", "##.##..", ".###...", "..#....", "......." };
    HBRUSH b = CreateSolidBrush(c);
    int i, j;
    for (j = 0; j < 7; j++)
        for (i = 0; i < 7; i++)
            if (g[j][i] == '#') { RECT p; p.left = x + i; p.top = y + j; p.right = p.left + 1; p.bottom = p.top + 1; FillRect(dc, &p, b); }
    DeleteObject(b);
}

/* Drop-down: draws the popup, runs a small modal loop, returns the chosen command id or 0.
 * Metrics follow Windows 3.1 / NT 3.5: an item is the font height + 2 high, a separator 9, the text starts 18 px in
 * (room for the check mark), 10 px of air on the right, and the accelerator ("Open\tF3") sits in its own column.
 * A popup taller than the screen shows an arrow row above and below the items: point at an arrow (or tap it) to
 * scroll, and the arrow keys bring the selection into view. */
#define SEPH 9
#define TEXTX 18
static int item_h(const Menu *m, int i, int ih) { return (m->it[i].flags & MF_SEPARATOR) ? SEPH : ih; }
/* how many items, starting at `first`, fit in `avail` pixels (at least one) */
static int vis(const Menu *m, int first, int avail, int ih)
{
    int k = 0, y = 0;
    while (first + k < m->n && y + item_h(m, first + k, ih) <= avail) y += item_h(m, first + k++, ih);
    return k ? k : 1;
}
static int pop_back;        /* a submenu was closed with Esc or Left: return to its parent instead of closing all */
static int pop_depth;
static UINT popup_loop(HWND owner, Menu *m, int sx, int sy);
/* arrow at the right edge of an item that opens a submenu */
static void sub_arrow(HDC dc, const RECT *r, COLORREF c)
{
    int k, cy = (r->top + r->bottom) / 2;
    HBRUSH b = CreateSolidBrush(c);
    for (k = 0; k < 4; k++) {
        RECT t;
        t.left = r->right - 12 + k; t.right = t.left + 1; t.top = cy - (3 - k); t.bottom = cy + (3 - k) + 1;
        FillRect(dc, &t, b);
    }
    DeleteObject(b);
}
static UINT popup_loop(HWND owner, Menu *m, int sx, int sy)
{
    HDC dc = GetDC(0);
    TEXTMETRIC tm;
    RECT box;
    int i, w, lw = 0, aw = 0, ih, sel = -1, sw, sh, first = 0, scroll = 0, maxh, total = 0, avail, boxh, has_sub = 0, hit_y = 0;
    UINT result = 0;
    int armed = 0;            /* the release of the click that opened the menu must not close it */
    MSG msg;
    GetTextMetrics(dc, &tm);
    ih = tm.tmHeight + 2;
    for (i = 0; i < m->n; i++) {
        const char *t = strchr(m->it[i].text, '\t');
        int l = text_w(dc, m->it[i].text);
        total += item_h(m, i, ih);
        if (l > lw) lw = l;
        if (t) { int a = text_w(dc, t + 1); if (a > aw) aw = a; }
    }
    for (i = 0; i < m->n; i++) if (m->it[i].flags & MF_POPUP) { has_sub = 1; break; }
    w = TEXTX + lw + (aw ? 16 + aw : 0) + (has_sub ? 16 : 10);
    if (w < 60) w = 60;
    sw = GetSystemMetrics(SM_CXSCREEN); sh = GetSystemMetrics(SM_CYWORK);
    maxh = sh - 4;
    avail = total;
    boxh = total + 2;
    if (boxh > maxh) {                          /* does not fit: scroll */
        scroll = 1;
        boxh = maxh;
        avail = maxh - 2 - 2 * ih;
    }
    box.left = sx; box.top = sy; box.right = sx + w + 2; box.bottom = sy + boxh;
    if (box.right > sw) { box.left -= box.right - sw; box.right = sw; }
    if (box.bottom > sh) { box.top -= box.bottom - sh; box.bottom = sh; }
    if (box.top < 0) { box.bottom -= box.top; box.top = 0; }
    SetCapture(owner);
    for (;;) {
        POINT p;
        int idx = -1, redraw, zone = 0, n, y, k;
        RECT r;
        n = scroll ? vis(m, first, avail, ih) : m->n;
        /* paint */
        FillRect(dc, &box, w32_sys_brush(COLOR_MENU));
        FrameRect(dc, &box, w32_sys_brush(COLOR_WINDOWFRAME));
        SetBkMode(dc, TRANSPARENT);
        if (scroll) {
            r.left = box.left + 1; r.right = box.right - 1; r.top = box.top + 1; r.bottom = r.top + ih;
            tri(dc, &r, 0, first > 0);
            r.top = box.bottom - 1 - ih; r.bottom = r.top + ih;
            tri(dc, &r, 1, first + n < m->n);
        }
        y = box.top + 1 + (scroll ? ih : 0);
        for (k = 0; k < n; k++) {
            MItem *it;
            const char *acc;
            i = first + k;
            it = &m->it[i];
            r.left = box.left + 1; r.right = box.right - 1; r.top = y; r.bottom = y + item_h(m, i, ih);
            y = r.bottom;
            if (it->flags & MF_SEPARATOR) {
                RECT l = r; l.top += SEPH / 2; l.bottom = l.top + 1; l.left += 1; l.right -= 1;
                FillRect(dc, &l, w32_sys_brush(COLOR_WINDOWFRAME));
                continue;
            }
            if (i == sel) FillRect(dc, &r, w32_sys_brush(COLOR_HIGHLIGHT));
            {
                int dis = (it->flags & (MF_GRAYED | MF_DISABLED)) != 0;
                COLORREF c = dis ? GetSysColor(COLOR_GRAYTEXT) : GetSysColor(i == sel ? COLOR_HIGHLIGHTTEXT : COLOR_MENUTEXT);
                RECT t = r;
                if (it->flags & MF_CHECKED) check(dc, r.left + 5, r.top + (ih - 7) / 2, c);
                SetTextColor(dc, c);
                t.left = r.left + TEXTX - 1;
                if ((acc = strchr(it->text, '\t')) != 0) {
                    char head[32];
                    int hn = (int)(acc - it->text);
                    memcpy(head, it->text, hn); head[hn] = 0;
                    DrawText(dc, head, -1, &t, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
                    t.right = r.right - 10;
                    DrawText(dc, acc + 1, -1, &t, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
                } else DrawText(dc, it->text, -1, &t, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
                if (it->flags & MF_POPUP) sub_arrow(dc, &r, c);
            }
        }
        redraw = 0;
        while (!redraw) {
            if (!GetMessage(&msg, 0, 0, 0)) { PostQuitMessage((int)msg.wParam); goto done; }
            p = msg.pt;
            if (msg.message == WM_MOUSEMOVE || msg.message == WM_LBUTTONDOWN || msg.message == WM_LBUTTONUP) {
                idx = -1; zone = 0;
                if (p.x > box.left && p.x < box.right && p.y > box.top && p.y < box.bottom) {
                    if (scroll && p.y < box.top + 1 + ih) zone = -1;
                    else if (scroll && p.y >= box.bottom - 1 - ih) zone = 1;
                    else {
                        int yy = box.top + 1 + (scroll ? ih : 0);
                        for (k = 0; k < n; k++) {
                            int hh = item_h(m, first + k, ih);
                            if (p.y >= yy && p.y < yy + hh) { idx = first + k; hit_y = yy; break; }
                            yy += hh;
                        }
                    }
                }
                if (idx >= m->n || idx < 0 || (m->it[idx].flags & (MF_SEPARATOR | MF_GRAYED | MF_DISABLED))) idx = -1;
                if (zone) {
                    int nf = first, step = msg.message == WM_MOUSEMOVE ? 1 : (n > 1 ? n - 1 : 1), maxf = 0;
                    while (maxf + vis(m, maxf, avail, ih) < m->n) maxf++;       /* the first item of the last full page */
                    nf = first + zone * step;
                    if (nf > maxf) nf = maxf;
                    if (nf < 0) nf = 0;
                    if (msg.message != WM_LBUTTONUP) { sel = -1; first = nf; redraw = 1; }
                    if (msg.message != WM_MOUSEMOVE) armed = 1;
                } else if (msg.message == WM_MOUSEMOVE) { if (idx != sel) { sel = idx; redraw = 1; } }
                else {
                    if (msg.message == WM_LBUTTONUP && idx < 0 && !armed) { armed = 1; continue; }
                    armed = 1;
                    if (idx >= 0 && (m->it[idx].flags & MF_POPUP)) {
                        if (msg.message == WM_LBUTTONDOWN) { sel = idx; redraw = 1; }
                        else goto open_sub;
                        continue;
                    }
                    if (idx >= 0) result = m->it[idx].id;
                    if (msg.message == WM_LBUTTONUP || idx < 0) goto done;
                }
            } else if (msg.message == WM_KEYDOWN) {
                if (msg.wParam == VK_ESCAPE) { if (pop_depth > 0) pop_back = 1; goto done; }
                if (msg.wParam == VK_DOWN || msg.wParam == VK_UP) {
                    int d = msg.wParam == VK_DOWN ? 1 : -1, kk = sel;
                    for (i = 0; i < m->n; i++) {
                        kk = (kk + d + m->n) % m->n;
                        if (!(m->it[kk].flags & (MF_SEPARATOR | MF_GRAYED | MF_DISABLED))) { sel = kk; break; }
                    }
                    if (scroll) {
                        if (sel < first) first = sel;
                        while (sel >= first + vis(m, first, avail, ih)) first++;
                    }
                    redraw = 1;
                } else if (msg.wParam == VK_RIGHT && sel >= 0 && (m->it[sel].flags & MF_POPUP)) {
                    hit_y = box.top + 1 + (scroll ? ih : 0);
                    for (k = first; k < sel; k++) hit_y += item_h(m, k, ih);
                    goto open_sub;
                } else if (msg.wParam == VK_LEFT && pop_depth > 0) {
                    pop_back = 1;
                    goto done;
                } else if (msg.wParam == VK_RETURN) {
                    if (sel >= 0 && (m->it[sel].flags & MF_POPUP)) {
                        hit_y = box.top + 1 + (scroll ? ih : 0);
                        for (k = first; k < sel; k++) hit_y += item_h(m, k, ih);
                        goto open_sub;
                    }
                    if (sel >= 0) result = m->it[sel].id;
                    goto done;
                }
            } else {
                DispatchMessage(&msg);
                if (msg.message == WM_PAINT) redraw = 1;        /* a window under the popup painted over it */
            }
        }
        continue;
open_sub:
        {
            Menu *sm = M(m->it[sel >= 0 && (m->it[sel].flags & MF_POPUP) ? sel : 0].sub);
            UINT r2;
            if (idx >= 0 && (m->it[idx].flags & MF_POPUP)) sm = M(m->it[idx].sub);
            if (!sm || sm->n == 0) continue;
            pop_depth++;
            r2 = popup_loop(owner, sm, box.right - 2, hit_y - 1);
            pop_depth--;
            if (r2) { result = r2; goto done; }
            if (!pop_back) goto done;               /* clicked away: close the whole menu */
            pop_back = 0;
            SetCapture(owner);
            armed = 1;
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
/* a floating menu at screen position x,y: the chosen command goes to the owner as WM_COMMAND */
BOOL TrackPopupMenu(HMENU hm, UINT flags, int x, int y, int reserved, HWND owner, const RECT *r)
{
    Menu *m = M(hm);
    UINT cmd;
    if (!m || !m->n) return FALSE;
    cmd = popup_loop(owner, m, x, y);
    if (cmd) PostMessage(owner, WM_COMMAND, cmd, 0);
    return cmd != 0;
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
    {
        int aw, limit = bar_limit(dc, m, bar, &aw);
        if (limit != bar->right && x >= limit) {          /* the scroll arrows */
            int left = x < limit + aw;
            ReleaseDC(h, dc);
            if (left && m->first > 0) m->first--;
            else if (!left && m->first < m->n - 1) m->first++;
            SendMessage(h, WM_NCPAINT, 1, 0);
            return TRUE;
        }
    }
    cx = bar->left + 8;
    for (i = m->first; i < m->n; i++) {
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
