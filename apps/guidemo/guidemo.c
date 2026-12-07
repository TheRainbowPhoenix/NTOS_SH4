/* GUIDEMO: a tour of every GUI feature Neptune has, so a broken area is easy to spot.
 * Pages: pens, shapes/brushes/hatches, text/fonts, bitmaps/ROPs/StretchBlt, clipping/viewport origin,
 * timer animation (double-buffered), mouse+keyboard+capture, child controls, dialogs/message boxes
 * and a self-test that draws, reads pixels back and reports PASS/FAIL per feature. */
#include <windows.h>
#include "guidemo.h"

#define NPAGES 11
#define IDC_BASE 300

static const char *page_name[NPAGES] = { "Lines and pens", "Shapes and brushes", "Text and fonts", "Bitmaps and ROPs",
    "Clipping and origin", "Animation", "Mouse and keyboard", "Controls", "Dialogs and boxes", "Self-test", "Menus and toolbars" };
static int page;
static HWND hmain;
static HINSTANCE hinst;
static int bx = 20, by = 20, bdx = 3, bdy = 2, frames;            /* animation */
static int mx, my, mbtn, lastkey, lastchar, nkeys, nmoves, dragging;   /* input */
static POINT trail[64]; static int ntrail;
static char status[80] = "";
static int test_pass, test_fail;
static char test_log[10][64];
static HWND page_kids[12]; static int nkids;
static HMENU main_menu, wide_menu;
#define NTB 24
static int tb_off, tb_down = -1;                                   /* the scrolling speed bar on the menus page */

static void txt(HDC dc, int x, int y, const char *s) { TextOut(dc, x, y, s, (int)strlen(s)); }

static void page_lines(HDC dc, RECT *c)
{
    static const int st[] = { PS_SOLID, PS_DASH, PS_DOT, PS_NULL };
    static const char *nm[] = { "solid", "dash", "dot", "null" };
    int i, w;
    HPEN old;
    txt(dc, 8, 4, "Pen styles and widths, diagonal lines, MoveTo/LineTo");
    for (i = 0; i < 4; i++) {
        HPEN p = CreatePen(st[i], 1, RGB(0, 0, 160));
        old = SelectObject(dc, p);
        MoveTo(dc, 80, 28 + i * 14); LineTo(dc, c->right - 10, 28 + i * 14);
        SelectObject(dc, old); DeleteObject(p);
        txt(dc, 8, 22 + i * 14, nm[i]);
    }
    for (w = 1; w <= 6; w++) {
        HPEN p = CreatePen(PS_SOLID, w, RGB(200 - w * 25, 40 * w, 60));
        old = SelectObject(dc, p);
        MoveTo(dc, 20, 100 + w * 14); LineTo(dc, 20 + w * 30 + 60, 100 + w * 14);
        SelectObject(dc, old); DeleteObject(p);
    }
    for (i = 0; i < 16; i++) {                                      /* fan of lines */
        HPEN p = CreatePen(PS_SOLID, 1, RGB(i * 16, 255 - i * 16, 128));
        old = SelectObject(dc, p);
        MoveTo(dc, c->right / 2, 190); LineTo(dc, c->right / 2 + (i - 8) * 14, c->bottom - 10);
        SelectObject(dc, old); DeleteObject(p);
    }
    {
        POINT zig[6]; HPEN p = CreatePen(PS_SOLID, 2, RGB(180, 0, 0));
        for (i = 0; i < 6; i++) { zig[i].x = c->right - 120 + i * 20; zig[i].y = 110 + (i & 1) * 30; }
        old = SelectObject(dc, p); Polyline(dc, zig, 6); SelectObject(dc, old); DeleteObject(p);
    }
    for (i = 0; i < 40; i++) SetPixel(dc, 10 + i * 2, c->bottom - 6, RGB(i * 6, 0, 255 - i * 6));
}

static void page_shapes(HDC dc, RECT *c)
{
    static const int hs[] = { HS_HORIZONTAL, HS_VERTICAL, HS_FDIAGONAL, HS_BDIAGONAL, HS_CROSS, HS_DIAGCROSS };
    int i;
    HBRUSH b, ob;
    POINT tri[3], star[10];
    txt(dc, 8, 4, "Rectangle, RoundRect, Ellipse, Polygon, solid + hatch brushes");
    b = CreateSolidBrush(RGB(255, 200, 0)); ob = SelectObject(dc, b);
    Rectangle(dc, 10, 24, 80, 64); RoundRect(dc, 90, 24, 160, 64, 14, 14); Ellipse(dc, 170, 24, 240, 64);
    SelectObject(dc, ob); DeleteObject(b);
    tri[0].x = 260; tri[0].y = 64; tri[1].x = 295; tri[1].y = 24; tri[2].x = 330; tri[2].y = 64;
    b = CreateSolidBrush(RGB(0, 170, 90)); ob = SelectObject(dc, b); Polygon(dc, tri, 3); SelectObject(dc, ob); DeleteObject(b);
    for (i = 0; i < 6; i++) {
        b = CreateHatchBrush(hs[i], RGB(0, 0, 0)); ob = SelectObject(dc, b);
        SetBkColor(dc, RGB(255, 255, 200));
        Rectangle(dc, 10 + i * 52, 80, 56 + i * 52, 130);
        SelectObject(dc, ob); DeleteObject(b);
    }
    for (i = 0; i < 10; i++) { int r = (i & 1) ? 18 : 42; star[i].x = 60 + (r * (int)((i % 5) < 3 ? 1 : -1)) / 1; star[i].y = 0; }
    for (i = 0; i < 10; i++) {                                      /* star from integer sine table */
        static const int s[10] = { 0, 59, 95, 95, 59, 0, -59, -95, -95, -59 }, k[10] = { -100, -81, -31, 31, 81, 100, 81, 31, -31, -81 };
        int r = (i & 1) ? 18 : 42;
        star[i].x = 60 + r * s[i] / 100; star[i].y = 190 + r * k[i] / 100 * (i < 5 ? 1 : 1);
    }
    b = CreateSolidBrush(RGB(200, 60, 200)); ob = SelectObject(dc, b); Polygon(dc, star, 10); SelectObject(dc, ob); DeleteObject(b);
    SelectObject(dc, GetStockObject(NULL_BRUSH)); Ellipse(dc, 120, 150, 220, 230); Ellipse(dc, 140, 170, 200, 210);
    SelectObject(dc, GetStockObject(WHITE_BRUSH));
    for (i = 0; i < 8; i++) {                                       /* stock brush row */
        static const int sb[8] = { WHITE_BRUSH, LTGRAY_BRUSH, GRAY_BRUSH, DKGRAY_BRUSH, BLACK_BRUSH, WHITE_BRUSH, LTGRAY_BRUSH, GRAY_BRUSH };
        RECT r; r.left = 240 + (i % 4) * 30; r.top = 150 + (i / 4) * 30; r.right = r.left + 26; r.bottom = r.top + 26;
        FillRect(dc, &r, GetStockObject(sb[i])); FrameRect(dc, &r, GetStockObject(BLACK_BRUSH));
    }
    SetBkColor(dc, GetSysColor(COLOR_WINDOW));
}

static void page_text(HDC dc, RECT *c)
{
    static const char *faces[] = { "System", "Fixed", "Var" };
    int i, y = 22;
    HFONT f, of;
    TEXTMETRIC tm;
    RECT r;
    txt(dc, 8, 4, "Fonts, colours, alignment, DrawText, TextMetrics, opaque/transparent");
    for (i = 0; i < 3; i++) {
        of = SelectObject(dc, GetStockObject(i == 0 ? SYSTEM_FONT : i == 1 ? ANSI_FIXED_FONT : ANSI_VAR_FONT));
        txt(dc, 10, y, faces[i]); GetTextMetrics(dc, &tm);
        { char b[48]; wsprintf(b, "height %d avg %d max %d", tm.tmHeight, tm.tmAveCharWidth, tm.tmMaxCharWidth); txt(dc, 100, y, b); }
        y += tm.tmHeight + 2; SelectObject(dc, of);
    }
    f = CreateFont(24, 0, 0, 0, 700, 0, 0, 0, 0, 0, 0, 0, 0, "Helv"); of = SelectObject(dc, f);
    SetTextColor(dc, RGB(180, 0, 0)); txt(dc, 10, y, "Bold 24"); y += 28; SelectObject(dc, of); DeleteObject(f);
    f = CreateFont(16, 0, 0, 0, 400, 1, 1, 0, 0, 0, 0, 0, 0, "Helv"); of = SelectObject(dc, f);
    SetTextColor(dc, RGB(0, 0, 180)); txt(dc, 10, y, "Italic underline 16"); y += 22; SelectObject(dc, of); DeleteObject(f);
    SetTextColor(dc, RGB(0, 0, 0));
    SetBkMode(dc, OPAQUE); SetBkColor(dc, RGB(255, 255, 0)); txt(dc, 10, y, " opaque on yellow "); y += 18;
    SetBkMode(dc, TRANSPARENT); txt(dc, 10, y, "transparent over a rule"); MoveTo(dc, 10, y + 6); LineTo(dc, 190, y + 6); y += 20;
    SetBkMode(dc, OPAQUE); SetBkColor(dc, GetSysColor(COLOR_WINDOW));
    SetTextAlign(dc, TA_CENTER); txt(dc, c->right / 2, y, "centred (TA_CENTER)"); SetTextAlign(dc, TA_LEFT); y += 18;
    SetTextAlign(dc, TA_RIGHT); txt(dc, c->right - 6, y, "right aligned"); SetTextAlign(dc, TA_LEFT); y += 20;
    r.left = 10; r.top = y; r.right = c->right - 10; r.bottom = y + 40;
    FrameRect(dc, &r, GetStockObject(BLACK_BRUSH));
    DrawText(dc, "DrawText wraps long strings at word breaks inside its rectangle.", -1, &r, DT_WORDBREAK | DT_NOPREFIX);
    r.top += 44; r.bottom = r.top + 16;
    DrawText(dc, "centred, single line", -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    { char b[64]; int i2; for (i2 = 0; i2 < 32; i2++) b[i2] = 'A' + i2 % 26; b[32] = 0; txt(dc, 10, r.bottom + 4, b); }
}

static HBITMAP make_bmp(HDC dc, int w, int h)
{
    HBITMAP b = CreateCompatibleBitmap(dc, w, h);
    HDC m = CreateCompatibleDC(dc);
    HBITMAP o = SelectObject(m, b);
    int i;
    HBRUSH br = CreateSolidBrush(RGB(255, 255, 255));
    RECT r; r.left = 0; r.top = 0; r.right = w; r.bottom = h; FillRect(m, &r, br); DeleteObject(br);
    for (i = 0; i < w; i += 4) {
        HPEN p = CreatePen(PS_SOLID, 1, RGB(i * 255 / w, 0, 255 - i * 255 / w)); HPEN op = SelectObject(m, p);
        MoveTo(m, i, 0); LineTo(m, w - i, h); SelectObject(m, op); DeleteObject(p);
    }
    Ellipse(m, w / 4, h / 4, 3 * w / 4, 3 * h / 4); FrameRect(m, &r, GetStockObject(BLACK_BRUSH));
    SelectObject(m, o); DeleteDC(m);
    return b;
}

static void page_bitmaps(HDC dc, RECT *c)
{
    static const DWORD rops[6] = { SRCCOPY, SRCINVERT, SRCAND, SRCPAINT, NOTSRCCOPY, SRCERASE };
    static const char *nm[6] = { "SRCCOPY", "SRCINVERT", "SRCAND", "SRCPAINT", "NOTSRCCOPY", "SRCERASE" };
    HBITMAP b = make_bmp(dc, 48, 40), ob;
    HDC m = CreateCompatibleDC(dc);
    int i;
    txt(dc, 8, 4, "CreateCompatibleBitmap, BitBlt with ROPs, StretchBlt, PatBlt, DrawIcon");
    ob = SelectObject(m, b);
    for (i = 0; i < 6; i++) {
        RECT bg; bg.left = 10 + (i % 3) * 110; bg.top = 24 + (i / 3) * 70; bg.right = bg.left + 100; bg.bottom = bg.top + 56;
        FillRect(dc, &bg, GetStockObject(LTGRAY_BRUSH));
        BitBlt(dc, bg.left + 4, bg.top + 4, 48, 40, m, 0, 0, rops[i]);
        txt(dc, bg.left + 54, bg.top + 4, nm[i] + (i == 4 ? 3 : 0));
    }
    StretchBlt(dc, 10, 170, 96, 80, m, 0, 0, 48, 40, SRCCOPY);       /* enlarge x2 */
    StretchBlt(dc, 116, 170, 24, 20, m, 0, 0, 48, 40, SRCCOPY);      /* shrink /2 */
    StretchBlt(dc, 150, 170, 48, 40, m, 47, 0, -48, 40, SRCCOPY);    /* mirror */
    PatBlt(dc, 210, 170, 40, 30, BLACKNESS); PatBlt(dc, 216, 176, 28, 18, WHITENESS); PatBlt(dc, 222, 180, 16, 10, DSTINVERT);
    DrawIcon(dc, 260, 170, LoadIcon(0, MAKEINTRESOURCE(IDI_APP)));
    SelectObject(m, ob); DeleteDC(m); DeleteObject(b);
}

static void page_clip(HDC dc, RECT *c)
{
    int i, saved;
    HRGN rg;
    RECT box;
    txt(dc, 8, 4, "IntersectClipRect, ExcludeClipRect, SelectClipRgn, SaveDC/RestoreDC, SetViewportOrg");
    saved = SaveDC(dc);
    IntersectClipRect(dc, 20, 30, 120, 90);
    for (i = 0; i < 20; i++) { MoveTo(dc, 0, i * 10); LineTo(dc, 200, i * 10 + 60); }     /* lines clipped to a box */
    GetClipBox(dc, &box);
    RestoreDC(dc, saved);
    saved = SaveDC(dc);
    ExcludeClipRect(dc, 190, 50, 230, 90);
    for (i = 0; i < 12; i++) Rectangle(dc, 150 + i, 30 + i, 280 - i, 110 - i);                 /* hole in the middle */
    RestoreDC(dc, saved);
    rg = CreateRectRgn(20, 120, 90, 170); SelectClipRgn(dc, rg);
    Ellipse(dc, 0, 100, 140, 200); SelectClipRgn(dc, 0); DeleteObject(rg);
    saved = SaveDC(dc);
    SetViewportOrg(dc, 150, 130);                                                              /* origin moves */
    Rectangle(dc, 0, 0, 60, 40); MoveTo(dc, 0, 0); LineTo(dc, 60, 40); MoveTo(dc, 60, 0); LineTo(dc, 0, 40);
    txt(dc, 4, 44, "origin 150,130");
    RestoreDC(dc, saved);
    { char b[64]; wsprintf(b, "clip box %d,%d - %d,%d", box.left, box.top, box.right, box.bottom); txt(dc, 10, 210, b); }
    { char b[48]; wsprintf(b, "caps: %dx%d, %d bpp", GetDeviceCaps(dc, HORZRES), GetDeviceCaps(dc, VERTRES), GetDeviceCaps(dc, BITSPIXEL)); txt(dc, 10, 228, b); }
}

static void page_anim(HDC dc, RECT *c)
{
    int w = c->right - 20, h = c->bottom - 50;
    HDC m = CreateCompatibleDC(dc);
    HBITMAP b = CreateCompatibleBitmap(dc, w, h), ob;
    RECT r; char s[48];
    if (!b) { txt(dc, 10, 30, "no memory for the back buffer"); DeleteDC(m); return; }
    ob = SelectObject(m, b);
    r.left = 0; r.top = 0; r.right = w; r.bottom = h; FillRect(m, &r, GetStockObject(WHITE_BRUSH));
    SelectObject(m, GetStockObject(DKGRAY_BRUSH)); Ellipse(m, bx % (w - 24), by % (h - 24), bx % (w - 24) + 24, by % (h - 24) + 24);
    FrameRect(m, &r, GetStockObject(BLACK_BRUSH));
    BitBlt(dc, 10, 36, w, h, m, 0, 0, SRCCOPY);
    SelectObject(m, ob); DeleteObject(b); DeleteDC(m);
    wsprintf(s, "frame %d (timer, double-buffered BitBlt)   ", frames); txt(dc, 8, 4, s);
    txt(dc, 8, 20, "Ball moves by WM_TIMER only; InvalidateRect repaints.");
}

static void page_input(HDC dc, RECT *c)
{
    char s[96]; int i;
    wsprintf(s, "mouse %d,%d buttons %d moves %d  %s", mx, my, mbtn, nmoves, dragging ? "CAPTURED" : "        "); txt(dc, 8, 4, s);
    wsprintf(s, "keys %d  last vk %02X char %c shift %d ctrl %d   ", nkeys, lastkey, lastchar >= 32 ? lastchar : '?', GetKeyState(VK_SHIFT) < 0, GetKeyState(VK_CONTROL) < 0); txt(dc, 8, 20, s);
    txt(dc, 8, 36, "Drag with the left button (SetCapture). Type any key. Right click = popup.");
    for (i = 1; i < ntrail; i++) { MoveTo(dc, trail[i - 1].x, trail[i - 1].y); LineTo(dc, trail[i].x, trail[i].y); }
}


/* ---- the "Menus and toolbars" page: popups taller than the screen, a menu bar wider than the window, and a speed bar
 * with more buttons than fit ---- */
#define TBW 26
#define TBA 14
static int tb_lim(const RECT *c) { return NTB * TBW + 4 > c->right ? c->right - 2 * TBA : c->right; }
static void tb_btn(RECT *r, int i) { r->left = 4 + (i - tb_off) * TBW; r->right = r->left + TBW - 2; r->top = 26; r->bottom = 50; }
static void tb_face(HDC dc, const RECT *r, int down)
{
    HBRUSH face = CreateSolidBrush(GetSysColor(COLOR_BTNFACE)), hi = CreateSolidBrush(down ? GetSysColor(COLOR_BTNSHADOW) : GetSysColor(COLOR_WINDOW));
    HBRUSH lo = CreateSolidBrush(down ? GetSysColor(COLOR_WINDOW) : GetSysColor(COLOR_BTNSHADOW));
    RECT t;
    FillRect(dc, r, face);
    t = *r; t.right = t.left + 1; FillRect(dc, &t, hi);
    t = *r; t.bottom = t.top + 1; FillRect(dc, &t, hi);
    t = *r; t.left = t.right - 1; FillRect(dc, &t, lo);
    t = *r; t.top = t.bottom - 1; FillRect(dc, &t, lo);
    FrameRect(dc, r, GetStockObject(BLACK_BRUSH));
    DeleteObject(face); DeleteObject(hi); DeleteObject(lo);
}
static void page_menus(HDC dc, RECT *c)
{
    RECT r, bar;
    int i, lim = tb_lim(c), k;
    char t[16];
    txt(dc, 8, 4, "Tall popup, wide menu bar, scrolling speed bar");
    bar.left = 0; bar.right = c->right; bar.top = 24; bar.bottom = 52;
    FillRect(dc, &bar, CreateSolidBrush(GetSysColor(COLOR_BTNFACE)));
    for (i = tb_off; i < NTB; i++) {
        tb_btn(&r, i);
        if (r.right > lim) break;
        tb_face(dc, &r, i == tb_down);
        wsprintf(t, "%d", i + 1);
        { RECT q = r; if (i == tb_down) OffsetRect(&q, 1, 1); SetTextColor(dc, 0); DrawText(dc, t, -1, &q, DT_CENTER | DT_VCENTER | DT_SINGLELINE); }
    }
    if (lim != c->right) {
        for (k = 0; k < 2; k++) {
            POINT p[3];
            int cx, cy, on = k ? (tb_off + (lim - 4) / TBW < NTB) : tb_off > 0;
            HBRUSH ink = CreateSolidBrush(on ? 0 : GetSysColor(COLOR_BTNSHADOW));
            HGDIOBJ ob, op;
            r.left = lim + k * TBA; r.right = r.left + TBA; r.top = 26; r.bottom = 50;
            tb_face(dc, &r, 0);
            cx = (r.left + r.right) / 2; cy = 38;
            p[0].y = cy - 4; p[1].y = cy + 4; p[2].y = cy;
            p[0].x = p[1].x = k ? cx - 2 : cx + 2; p[2].x = k ? cx + 3 : cx - 3;
            ob = SelectObject(dc, ink); op = SelectObject(dc, GetStockObject(NULL_PEN));
            Polygon(dc, p, 3);
            SelectObject(dc, op); SelectObject(dc, ob); DeleteObject(ink);
        }
    }
    txt(dc, 8, 58, wide_menu && GetMenu(hmain) == wide_menu ? "Menu bar: wide (use the arrows)" : "Menu bar: normal");
}
static HMENU make_wide_menu(void)
{
    HMENU bar = CreateMenu();
    int i;
    for (i = 0; i < 12; i++) {
        char t[24];
        HMENU sub = CreatePopupMenu();
        wsprintf(t, "Menu &%d long name", i + 1);
        AppendMenu(sub, MF_STRING, IDM_PAGE, "First page");
        AppendMenu(sub, MF_STRING, IDM_PAGE + 10, "This page");
        AppendMenu(bar, MF_POPUP, (UINT)sub, t);
    }
    return bar;
}
static void tall_popup(int y)
{
    HMENU pm = CreateMenu();
    POINT p;
    int i;
    for (i = 0; i < 40; i++) {
        char t[24];
        wsprintf(t, "Item number %d", i + 1);
        if (i == 9 || i == 25) AppendMenu(pm, MF_SEPARATOR, 0, 0);
        AppendMenu(pm, MF_STRING | (i % 7 == 3 ? MF_GRAYED : 0) | (i % 5 == 0 ? MF_CHECKED : 0), IDM_PAGE + (i % 11), t);
        if (pm && i == 14) AppendMenu(pm, MF_STRING, IDM_PAGE + 10, "Back to this page");
    }
    p.x = 20; p.y = y;
    ClientToScreen(hmain, &p);
    TrackPopupMenu(pm, 0, p.x, p.y, 0, hmain, 0);
    DestroyMenu(pm);
}

static void kill_kids(void)
{
    int i;
    for (i = 0; i < nkids; i++) if (IsWindow(page_kids[i])) DestroyWindow(page_kids[i]);
    nkids = 0;
}
static HWND kid(const char *cls, const char *t, DWORD st, int x, int y, int w, int h, int id)
{
    HWND k = CreateWindow(cls, t, WS_CHILD | WS_VISIBLE | st, x, y, w, h, hmain, (HMENU)id, hinst, 0);
    if (k && nkids < 12) page_kids[nkids++] = k;
    return k;
}
static void make_controls(void)
{
    int i;
    kill_kids();
    if (page == 7) {
        kid("STATIC", "Static text control", SS_LEFT, 10, 24, 160, 16, -1);
        kid("EDIT", "edit me", WS_TABSTOP | WS_BORDER, 10, 44, 160, 22, IDC_BASE);
        kid("BUTTON", "Push", WS_TABSTOP | BS_PUSHBUTTON, 10, 76, 70, 24, IDC_BASE + 1);
        kid("BUTTON", "Default", WS_TABSTOP | BS_DEFPUSHBUTTON, 90, 76, 70, 24, IDC_BASE + 2);
        kid("BUTTON", "Check A", WS_TABSTOP | BS_AUTOCHECKBOX, 10, 110, 100, 18, IDC_BASE + 3);
        kid("BUTTON", "Check B", WS_TABSTOP | BS_AUTOCHECKBOX, 10, 130, 100, 18, IDC_BASE + 4);
        kid("BUTTON", "Radio 1", WS_TABSTOP | BS_AUTORADIOBUTTON, 130, 110, 90, 18, IDC_BASE + 5);
        kid("BUTTON", "Radio 2", BS_AUTORADIOBUTTON, 130, 130, 90, 18, IDC_BASE + 6);
        kid("BUTTON", "Radio 3", BS_AUTORADIOBUTTON, 130, 150, 90, 18, IDC_BASE + 7);
        kid("BUTTON", "Group", BS_GROUPBOX, 120, 96, 110, 76, -1);
        kid("STATIC", "", SS_BLACKFRAME, 10, 160, 100, 20, -1);
        kid("STATIC", "", SS_GRAYRECT, 10, 186, 100, 12, -1);
        for (i = 0; i < nkids; i++) UpdateWindow(page_kids[i]);
    } else if (page == 8) {
        kid("BUTTON", "OK message", BS_PUSHBUTTON | WS_TABSTOP, 10, 24, 110, 24, IDC_BASE + 10);
        kid("BUTTON", "OK/Cancel", BS_PUSHBUTTON | WS_TABSTOP, 130, 24, 110, 24, IDC_BASE + 11);
        kid("BUTTON", "Yes/No", BS_PUSHBUTTON | WS_TABSTOP, 10, 54, 110, 24, IDC_BASE + 12);
        kid("BUTTON", "Yes/No/Cancel", BS_PUSHBUTTON | WS_TABSTOP, 130, 54, 110, 24, IDC_BASE + 13);
        kid("BUTTON", "About box", BS_PUSHBUTTON | WS_TABSTOP, 10, 84, 110, 24, IDC_BASE + 14);
        kid("BUTTON", "File Open...", BS_PUSHBUTTON | WS_TABSTOP, 130, 84, 110, 24, IDC_BASE + 15);
        kid("BUTTON", "File Save...", BS_PUSHBUTTON | WS_TABSTOP, 10, 114, 110, 24, IDC_BASE + 16);
        kid("BUTTON", "Popup menu", BS_PUSHBUTTON | WS_TABSTOP, 130, 114, 110, 24, IDC_BASE + 17);
    } else if (page == 10) {
        kid("BUTTON", "Tall popup", BS_PUSHBUTTON | WS_TABSTOP, 10, 80, 110, 24, IDC_BASE + 20);
        kid("BUTTON", "Popup at bottom", BS_PUSHBUTTON | WS_TABSTOP, 130, 80, 130, 24, IDC_BASE + 21);
        kid("BUTTON", "Wide menu bar", BS_PUSHBUTTON | WS_TABSTOP, 10, 110, 110, 24, IDC_BASE + 22);
        kid("BUTTON", "Normal menu bar", BS_PUSHBUTTON | WS_TABSTOP, 130, 110, 130, 24, IDC_BASE + 23);
        kid("BUTTON", "Scroll bars on/off", BS_PUSHBUTTON | WS_TABSTOP, 10, 140, 160, 24, IDC_BASE + 24);
    }
}

static void run_tests(HDC dc)
{
    static const char *names[10] = { "SetPixel/GetPixel", "FillRect colour", "Rectangle outline", "LineTo", "Ellipse fill", "BitBlt SRCCOPY",
        "SRCINVERT twice", "Clip rect", "Viewport origin", "Memory DC bitmap" };
    int i, ok[10];
    HDC m;
    HBITMAP b, ob;
    HBRUSH br;
    RECT r;
    COLORREF red = RGB(255, 0, 0), blue = RGB(0, 0, 255);
    test_pass = test_fail = 0;
    for (i = 0; i < 10; i++) ok[i] = 0;
    SetPixel(dc, 5, 5, red); ok[0] = GetPixel(dc, 5, 5) == red;
    br = CreateSolidBrush(blue); r.left = 10; r.top = 10; r.right = 20; r.bottom = 20; FillRect(dc, &r, br);
    ok[1] = GetPixel(dc, 15, 15) == blue;
    { HBRUSH ob2 = SelectObject(dc, GetStockObject(NULL_BRUSH)); HPEN p = CreatePen(PS_SOLID, 1, red), op = SelectObject(dc, p);
      Rectangle(dc, 30, 10, 50, 30); ok[2] = GetPixel(dc, 30, 15) == red; MoveTo(dc, 60, 10); LineTo(dc, 80, 10); ok[3] = GetPixel(dc, 70, 10) == red;
      SelectObject(dc, op); DeleteObject(p); SelectObject(dc, ob2); }
    { HBRUSH ob2 = SelectObject(dc, br); HPEN op = SelectObject(dc, GetStockObject(NULL_PEN)); Ellipse(dc, 90, 10, 120, 40); ok[4] = GetPixel(dc, 105, 25) == blue;
      SelectObject(dc, op); SelectObject(dc, ob2); }
    m = CreateCompatibleDC(dc); b = CreateCompatibleBitmap(dc, 20, 20);
    ok[9] = m && b;
    if (ok[9]) {
        ob = SelectObject(m, b); r.left = 0; r.top = 0; r.right = 20; r.bottom = 20; FillRect(m, &r, br);
        ok[9] = GetPixel(m, 3, 3) == blue;
        BitBlt(dc, 130, 10, 20, 20, m, 0, 0, SRCCOPY); ok[5] = GetPixel(dc, 140, 20) == blue;
        { COLORREF before = GetPixel(dc, 140, 20); BitBlt(dc, 130, 10, 20, 20, m, 0, 0, SRCINVERT); BitBlt(dc, 130, 10, 20, 20, m, 0, 0, SRCINVERT); ok[6] = GetPixel(dc, 140, 20) == before; }
        SelectObject(m, ob);
    }
    if (b) DeleteObject(b);
    if (m) DeleteDC(m);
    { int s = SaveDC(dc); IntersectClipRect(dc, 160, 10, 170, 20); SetPixel(dc, 165, 15, red); SetPixel(dc, 175, 15, red);
      ok[7] = GetPixel(dc, 165, 15) == red && GetPixel(dc, 175, 15) != red; RestoreDC(dc, s); }
    { int s = SaveDC(dc); SetViewportOrg(dc, 200, 10); SetPixel(dc, 5, 5, red); RestoreDC(dc, s); ok[8] = GetPixel(dc, 205, 15) == red; }
    DeleteObject(br);
    for (i = 0; i < 10; i++) { wsprintf(test_log[i], "%-20s %s", names[i], ok[i] ? "PASS" : "FAIL"); if (ok[i]) test_pass++; else test_fail++; }
}
static void page_test(HDC dc, RECT *c)
{
    int i;
    char s[48];
    txt(dc, 8, 4, "Self-test: draws shapes at the top left, reads them back");
    txt(dc, 8, 60, "(results below; a FAIL names the broken primitive)");
    run_tests(dc);
    for (i = 0; i < 10; i++) txt(dc, 10, 80 + i * 16, test_log[i]);
    wsprintf(s, "%d passed, %d failed", test_pass, test_fail); txt(dc, 10, 80 + i * 16 + 6, s);
}

static void inv_strip(HWND h) { RECT r; GetClientRect(h, &r); r.top = 22; r.bottom = 54; InvalidateRect(h, &r, FALSE); }   /* the speed bar only */
static LRESULT FAR PASCAL WndProc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_CREATE:
        SetTimer(h, 1, 60, 0);
        return 0;
    case WM_VSCROLL: case WM_HSCROLL: {
        int bar = msg == WM_VSCROLL ? SB_VERT : SB_HORZ, code = LOWORD(w), pos = GetScrollPos(h, bar), np = pos;
        if (code == SB_LINEUP) np--; else if (code == SB_LINEDOWN) np++;
        else if (code == SB_PAGEUP) np -= 10; else if (code == SB_PAGEDOWN) np += 10;
        else if (code == SB_THUMBTRACK || code == SB_THUMBPOSITION) np = HIWORD(w);
        if (code != SB_ENDSCROLL) { SetScrollPos(h, bar, np, TRUE); wsprintf(status, "GUIDEMO - %s scroll %d", bar == SB_VERT ? "vertical" : "horizontal", GetScrollPos(h, bar)); SetWindowText(h, status); }
        return 0;
    }
    case WM_TIMER:
        bx += bdx; by += bdy; if (bx < 0 || bx > 4000) bdx = -bdx; if (by < 0 || by > 4000) bdy = -bdy;
        frames++;
        if (page == 5) { RECT r; GetClientRect(h, &r); r.top = 36; InvalidateRect(h, &r, FALSE); r.top = 0; r.bottom = 34; InvalidateRect(h, &r, TRUE); }
        return 0;
    case WM_COMMAND: {
        int id = LOWORD(w);
        if (id >= IDM_PAGE && id < IDM_PAGE + NPAGES) {
            page = id - IDM_PAGE; kill_kids(); make_controls(); ntrail = 0;
            wsprintf(status, "GUIDEMO - %s", page_name[page]); SetWindowText(h, status);
            InvalidateRect(h, 0, TRUE);
        } else if (id == IDM_EXIT) DestroyWindow(h);
        else if (id == IDM_ABOUT) DialogBox(hinst, MAKEINTRESOURCE(IDD_ABOUT), h, 0);
        else if (id == IDC_BASE + 10) MessageBox(h, "A plain OK box.", "GUIDEMO", MB_OK | MB_ICONASTERISK);
        else if (id == IDC_BASE + 11) { int r = MessageBox(h, "OK or Cancel?", "GUIDEMO", MB_OKCANCEL | MB_ICONQUESTION); wsprintf(status, "OK/Cancel returned %d", r); SetWindowText(h, status); }
        else if (id == IDC_BASE + 12) { int r = MessageBox(h, "Yes or No?", "GUIDEMO", MB_YESNO | MB_ICONEXCLAMATION); wsprintf(status, "Yes/No returned %d", r); SetWindowText(h, status); }
        else if (id == IDC_BASE + 13) { int r = MessageBox(h, "Yes, No or Cancel?", "GUIDEMO", MB_YESNOCANCEL | MB_ICONHAND); wsprintf(status, "YNC returned %d", r); SetWindowText(h, status); }
        else if (id == IDC_BASE + 14) DialogBox(hinst, MAKEINTRESOURCE(IDD_ABOUT), h, 0);
        else if (id == IDC_BASE + 15 || id == IDC_BASE + 16) {
            char path[128]; path[0] = 0;
            if (FileDialog(h, id == IDC_BASE + 15 ? "Open" : "Save as", path, sizeof path, "*.*", id == IDC_BASE + 16)) { wsprintf(status, "picked %s", path); SetWindowText(h, status); }
        } else if (id == IDC_BASE + 20) tall_popup(60);
        else if (id == IDC_BASE + 21) { RECT cr; GetClientRect(h, &cr); tall_popup(cr.bottom - 20); }
        else if (id == IDC_BASE + 22) { if (!wide_menu) wide_menu = make_wide_menu(); SetMenu(h, wide_menu); InvalidateRect(h, 0, TRUE); }
        else if (id == IDC_BASE + 24) {
            LONG st = GetWindowLong(h, GWL_STYLE);
            SetWindowLong(h, GWL_STYLE, st ^ (WS_VSCROLL | WS_HSCROLL));
            if (!(st & WS_VSCROLL)) {
                SCROLLINFO si;
                si.cbSize = sizeof si; si.fMask = SIF_ALL; si.nMin = 0; si.nMax = 99; si.nPage = 10; si.nPos = 0;
                SetScrollInfo(h, SB_VERT, &si, FALSE); SetScrollInfo(h, SB_HORZ, &si, FALSE);
            }
            InvalidateRect(h, 0, TRUE);
        } else if (id == IDC_BASE + 23) { SetMenu(h, main_menu); InvalidateRect(h, 0, TRUE); }
        else if (id == IDC_BASE + 17) {
            HMENU pm = CreateMenu(); POINT p; p.x = 130; p.y = 140;
            AppendMenu(pm, MF_STRING, IDM_PAGE, "First page"); AppendMenu(pm, MF_STRING | MF_CHECKED, IDM_PAGE + 5, "Animation");
            AppendMenu(pm, MF_SEPARATOR, 0, 0); AppendMenu(pm, MF_STRING | MF_GRAYED, 0, "Grayed");
            ClientToScreen(h, &p); TrackPopupMenu(pm, 0, p.x, p.y, 0, h, 0); DestroyMenu(pm);
        }
        return 0;
    }
    case WM_LBUTTONDOWN:
        if (GetFocus() != h) SetFocus(h);               /* a click on the page takes the focus back from an edit box */
        if (page == 10) {
            POINT q; RECT cr, r; int i, lim, k;
            q.x = (short)LOWORD(l); q.y = (short)HIWORD(l);
            GetClientRect(h, &cr); lim = tb_lim(&cr);
            if (lim != cr.right) for (k = 0; k < 2; k++) {
                r.left = lim + k * TBA; r.right = r.left + TBA; r.top = 26; r.bottom = 50;
                if (PtInRect(&r, q)) {
                    if (k == 0 && tb_off > 0) tb_off--; else if (k == 1 && tb_off + (lim - 4) / TBW < NTB) tb_off++;
                    InvalidateRect(h, 0, FALSE); return 0;
                }
            }
            for (i = tb_off; i < NTB; i++) {
                tb_btn(&r, i);
                if (r.right > lim) break;
                if (PtInRect(&r, q)) { tb_down = i; wsprintf(status, "GUIDEMO - speed button %d", i + 1); SetWindowText(h, status); inv_strip(h); SetCapture(h); return 0; }
            }
        }
        if (page == 6) { dragging = 1; SetCapture(h); ntrail = 0; mbtn |= 1; }
        mx = (short)LOWORD(l); my = (short)HIWORD(l);
        InvalidateRect(h, 0, FALSE);
        return 0;
    case WM_LBUTTONUP:
        if (tb_down >= 0) { tb_down = -1; ReleaseCapture(); inv_strip(h); }
        if (dragging) { dragging = 0; ReleaseCapture(); }
        mbtn &= ~1; InvalidateRect(h, 0, FALSE);
        return 0;
    case WM_RBUTTONDOWN:
        if (page == 6) {
            HMENU pm = CreateMenu(); POINT p; p.x = (short)LOWORD(l); p.y = (short)HIWORD(l);
            AppendMenu(pm, MF_STRING, IDM_PAGE + 7, "Controls page"); AppendMenu(pm, MF_STRING, IDM_PAGE + 9, "Self-test page");
            AppendMenu(pm, MF_SEPARATOR, 0, 0); AppendMenu(pm, MF_STRING, IDM_EXIT, "Exit");
            ClientToScreen(h, &p); TrackPopupMenu(pm, 0, p.x, p.y, 0, h, 0); DestroyMenu(pm);
        }
        return 0;
    case WM_MOUSEMOVE:
        mx = (short)LOWORD(l); my = (short)HIWORD(l); nmoves++;
        if (page == 6) {
            if (dragging && ntrail < 64) { trail[ntrail].x = mx; trail[ntrail].y = my; ntrail++; }
            InvalidateRect(h, 0, FALSE);
        }
        return 0;
    case WM_KEYDOWN:
        lastkey = (int)w; nkeys++; if (page == 6) InvalidateRect(h, 0, FALSE);
        return 0;
    case WM_CHAR:
        lastchar = (int)w; if (page == 6) InvalidateRect(h, 0, FALSE);
        return 0;
    case WM_SIZE:
        InvalidateRect(h, 0, TRUE);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps; RECT c;
        HDC dc = BeginPaint(h, &ps);
        GetClientRect(h, &c);
        SetBkMode(dc, TRANSPARENT);
        switch (page) {
        case 0: page_lines(dc, &c); break;
        case 1: page_shapes(dc, &c); break;
        case 2: page_text(dc, &c); break;
        case 3: page_bitmaps(dc, &c); break;
        case 4: page_clip(dc, &c); break;
        case 5: page_anim(dc, &c); break;
        case 6: page_input(dc, &c); break;
        case 7: txt(dc, 8, 4, "Child controls: static, edit, buttons, check, radio, group"); break;
        case 8: txt(dc, 8, 4, "MessageBox variants, DialogBox, FileDialog, popup menu"); break;
        case 9: page_test(dc, &c); break;
        case 10: page_menus(dc, &c); break;
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_DESTROY:
        kill_kids(); KillTimer(h, 1);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(h, msg, w, l);
}

void rc_init(void);
int WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    WNDCLASS wc;
    MSG m;
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN), W = 360, H = 300;
    hinst = inst;
    if (W > sw) W = sw;
    if (H > sh) H = sh;
    wc.style = 0; wc.lpfnWndProc = WndProc; wc.cbClsExtra = wc.cbWndExtra = 0; wc.hInstance = inst;
    wc.hIcon = 0; wc.hCursor = 0; wc.hbrBackground = COLOR_WINDOW + 1; wc.lpszMenuName = 0; wc.lpszClassName = "GuiDemo";
    if (!RegisterClass(&wc)) return 1;
    rc_init();
    main_menu = LoadMenu(inst, MAKEINTRESOURCE(IDR_MAIN));
    hmain = CreateWindow("GuiDemo", "GUIDEMO - Lines and pens", WS_OVERLAPPEDWINDOW | WS_VISIBLE, (sw - W) / 2, (sh - H) / 4, W, H, 0, main_menu, inst, 0);
    if (!hmain) return 1;
    ShowWindow(hmain, show);
    UpdateWindow(hmain);
    while (GetMessage(&m, 0, 0, 0)) { TranslateMessage(&m); DispatchMessage(&m); }
    UnregisterClass("GuiDemo", inst);
    return (int)m.wParam;
}
