/* paint: a small bitmap editor in the spirit of Paintbrush.  The picture lives in a memory DC (CW x CH);
 * the window shows a part of it (scroll bars), a tool box on the left and a colour palette at the bottom.
 * Tools: pencil, brush, eraser, line, rectangle, ellipse (outline and filled), fill, pick colour.
 * Undo keeps the picture as it was before the last stroke.  Files are 24-bit .bmp. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "paint.h"

void rc_init(void);

#define CW 360
#define CH 200
#define TB 26                           /* tool button size */
#define TBW (2 * TB)
#define PALH 34

enum { T_PENCIL, T_BRUSH, T_ERASER, T_LINE, T_RECT, T_FRECT, T_ELL, T_FELL, T_FILL, T_PICK, NTOOL };
static const COLORREF vga[16] = {
    0x000000, 0x000080, 0x008000, 0x008080, 0x800000, 0x800080, 0x808000, 0xC0C0C0,
    0x808080, 0x0000FF, 0x00FF00, 0x00FFFF, 0xFF0000, 0xFF00FF, 0xFFFF00, 0xFFFFFF };
static const int widths[4] = { 1, 2, 4, 8 };

static HWND hmain;
static HDC cur, snap;
static HBITMAP bcur, bsnap;
static int tool = T_PENCIL, wsel = 0, vx, vy, drawing, sx, sy, lx, ly, can_undo, changed;
static COLORREF fg = 0x000000;
static char path[128];

static int lw(void) { return widths[wsel]; }
static void view_rect(RECT *r)          /* where the picture is shown, in client coordinates */
{
    GetClientRect(hmain, r);
    r->left = TBW; r->bottom -= PALH;
    if (r->bottom < r->top) r->bottom = r->top;
}
static void set_title(void)
{
    char t[160];
    const char *n = path[0] ? path : "(Untitled)", *s = strrchr(n, '\\');
    wsprintf(t, "Paint - %s", s ? s + 1 : n);
    SetWindowText(hmain, t);
}
static void bars(void)
{
    SCROLLINFO si;
    RECT v;
    view_rect(&v);
    si.cbSize = sizeof si; si.fMask = SIF_ALL | SIF_DISABLENOSCROLL; si.nTrackPos = 0;
    si.nMin = 0; si.nMax = CH - 1; si.nPage = (UINT)(v.bottom - v.top); si.nPos = vy;
    SetScrollInfo(hmain, SB_VERT, &si, TRUE);
    si.nMax = CW - 1; si.nPage = (UINT)(v.right - v.left); si.nPos = vx;
    SetScrollInfo(hmain, SB_HORZ, &si, TRUE);
}
static void clamp_view(void)
{
    RECT v;
    view_rect(&v);
    if (vx > CW - (v.right - v.left)) vx = CW - (v.right - v.left);
    if (vy > CH - (v.bottom - v.top)) vy = CH - (v.bottom - v.top);
    if (vx < 0) vx = 0;
    if (vy < 0) vy = 0;
}
/* copy part of the picture to the window (canvas coordinates) */
static void show(int x0, int y0, int x1, int y1)
{
    RECT v;
    HDC dc;
    int l, t, r, b;
    view_rect(&v);
    l = x0 - vx + v.left; t = y0 - vy + v.top; r = x1 - vx + v.left; b = y1 - vy + v.top;
    if (l < v.left) l = v.left;
    if (t < v.top) t = v.top;
    if (r > v.right) r = v.right;
    if (b > v.bottom) b = v.bottom;
    if (r <= l || b <= t) return;
    dc = GetDC(hmain);
    BitBlt(dc, l, t, r - l, b - t, cur, l - v.left + vx, t - v.top + vy, SRCCOPY);
    ReleaseDC(hmain, dc);
}
static void white(HDC dc)
{
    RECT r;
    HBRUSH b = CreateSolidBrush(0xFFFFFF);
    r.left = r.top = 0; r.right = CW; r.bottom = CH;
    FillRect(dc, &r, b);
    DeleteObject(b);
}
static void begin_stroke(void)
{
    BitBlt(snap, 0, 0, CW, CH, cur, 0, 0, SRCCOPY);
    can_undo = 1;
    changed = 1;
}
static void do_undo(void)
{
    if (!can_undo) return;
    BitBlt(cur, 0, 0, CW, CH, snap, 0, 0, SRCCOPY);
    can_undo = 0;
    show(0, 0, CW, CH);
}
static void fill_run(int x0, int x1, int y, COLORREF c)
{
    RECT r;
    HBRUSH b = CreateSolidBrush(c);
    r.left = x0; r.right = x1 + 1; r.top = y; r.bottom = y + 1;
    FillRect(cur, &r, b);
    DeleteObject(b);
}
/* scanline flood fill from (x, y): the pixels of the colour found there become `c` */
static void flood(int x, int y, COLORREF c)
{
    COLORREF target = GetPixel(cur, x, y);
    int *stack, sp = 0, cap = 4096;
    if (target == c || x < 0 || y < 0 || x >= CW || y >= CH) return;
    stack = (int *)malloc(cap * 2 * sizeof(int));
    if (!stack) return;
    stack[0] = x; stack[1] = y; sp = 1;
    while (sp > 0) {
        int xx, yy, l, r, k;
        sp--;
        xx = stack[sp * 2]; yy = stack[sp * 2 + 1];
        if (GetPixel(cur, xx, yy) != target) continue;
        l = xx; r = xx;
        while (l > 0 && GetPixel(cur, l - 1, yy) == target) l--;
        while (r < CW - 1 && GetPixel(cur, r + 1, yy) == target) r++;
        fill_run(l, r, yy, c);
        for (k = 0; k < 2; k++) {
            int ny = yy + (k ? 1 : -1), in = 0, i;
            if (ny < 0 || ny >= CH) continue;
            for (i = l; i <= r; i++) {
                if (GetPixel(cur, i, ny) == target) {
                    if (!in && sp < cap) { stack[sp * 2] = i; stack[sp * 2 + 1] = ny; sp++; }
                    in = 1;
                } else in = 0;
            }
        }
    }
    free(stack);
}
static void shape(int tl)
{
    HPEN pen = CreatePen(PS_SOLID, lw(), fg), op;
    HBRUSH br = (tl == T_FRECT || tl == T_FELL) ? CreateSolidBrush(fg) : 0, ob;
    int l = sx < lx ? sx : lx, r = sx < lx ? lx : sx, t = sy < ly ? sy : ly, b = sy < ly ? ly : sy;
    op = (HPEN)SelectObject(cur, pen);
    ob = (HBRUSH)SelectObject(cur, br ? (HGDIOBJ)br : GetStockObject(NULL_BRUSH));
    if (tl == T_LINE) { MoveTo(cur, sx, sy); LineTo(cur, lx, ly); }
    else if (tl == T_RECT || tl == T_FRECT) Rectangle(cur, l, t, r + 1, b + 1);
    else Ellipse(cur, l, t, r + 1, b + 1);
    SelectObject(cur, op); SelectObject(cur, ob);
    DeleteObject(pen);
    if (br) DeleteObject(br);
}
static void stroke_to(int x, int y)
{
    int pad = lw() + 10, a = lx < x ? lx : x, b = lx < x ? x : lx, c = ly < y ? ly : y, d = ly < y ? y : ly;
    if (tool == T_PENCIL || tool == T_BRUSH) {
        HPEN pen = CreatePen(PS_SOLID, tool == T_PENCIL ? 1 : lw() < 2 ? 3 : lw() + 1, fg), op = (HPEN)SelectObject(cur, pen);
        MoveTo(cur, lx, ly); LineTo(cur, x, y); SetPixel(cur, x, y, fg);
        SelectObject(cur, op); DeleteObject(pen);
        show(a - pad, c - pad, b + pad, d + pad);
    } else if (tool == T_ERASER) {
        int s = 3 * lw() + 3, i, n = (b - a > d - c ? b - a : d - c) + 1;
        HBRUSH br = CreateSolidBrush(0xFFFFFF);
        for (i = 0; i <= n; i += (s / 2 > 0 ? s / 2 : 1)) {
            RECT r;
            int ex = lx + (x - lx) * i / n, ey = ly + (y - ly) * i / n;
            r.left = ex - s / 2; r.top = ey - s / 2; r.right = r.left + s; r.bottom = r.top + s;
            FillRect(cur, &r, br);
        }
        DeleteObject(br);
        show(a - s, c - s, b + s, d + s);
    }
    lx = x; ly = y;
}
static void draw_tool_glyph(HDC dc, int t, int x, int y)       /* a 16 x 16 picture inside a tool button */
{
    HPEN k = CreatePen(PS_SOLID, 1, 0), op = (HPEN)SelectObject(dc, k);
    HBRUSH gray = CreateSolidBrush(0x808080), red = CreateSolidBrush(0x0000FF), ob = (HBRUSH)SelectObject(dc, GetStockObject(NULL_BRUSH));
    switch (t) {
    case T_PENCIL: MoveTo(dc, x + 3, y + 12); LineTo(dc, x + 12, y + 3); MoveTo(dc, x + 4, y + 13); LineTo(dc, x + 13, y + 4); SetPixel(dc, x + 2, y + 13, 0); break;
    case T_BRUSH: MoveTo(dc, x + 4, y + 11); LineTo(dc, x + 11, y + 4); MoveTo(dc, x + 5, y + 12); LineTo(dc, x + 12, y + 5); SelectObject(dc, gray); Rectangle(dc, x + 2, y + 11, x + 6, y + 15); break;
    case T_ERASER: SelectObject(dc, red); Rectangle(dc, x + 2, y + 6, x + 14, y + 13); MoveTo(dc, x + 8, y + 6); LineTo(dc, x + 8, y + 13); break;
    case T_LINE: MoveTo(dc, x + 2, y + 13); LineTo(dc, x + 13, y + 2); break;
    case T_RECT: Rectangle(dc, x + 2, y + 3, x + 14, y + 13); break;
    case T_FRECT: SelectObject(dc, gray); Rectangle(dc, x + 2, y + 3, x + 14, y + 13); break;
    case T_ELL: Ellipse(dc, x + 1, y + 3, x + 15, y + 13); break;
    case T_FELL: SelectObject(dc, gray); Ellipse(dc, x + 1, y + 3, x + 15, y + 13); break;
    case T_FILL: { POINT p[4]; p[0].x = x + 3; p[0].y = y + 8; p[1].x = x + 8; p[1].y = y + 3; p[2].x = x + 13; p[2].y = y + 8; p[3].x = x + 8; p[3].y = y + 13;
                   SelectObject(dc, gray); Polygon(dc, p, 4); MoveTo(dc, x + 14, y + 10); LineTo(dc, x + 14, y + 14); break; }
    case T_PICK: Ellipse(dc, x + 8, y + 2, x + 14, y + 8); MoveTo(dc, x + 8, y + 8); LineTo(dc, x + 2, y + 14); break;
    }
    SelectObject(dc, op); SelectObject(dc, ob);
    DeleteObject(k); DeleteObject(gray); DeleteObject(red);
}
static void bevel(HDC dc, RECT *r, int down)
{
    HBRUSH face = CreateSolidBrush(GetSysColor(COLOR_BTNFACE)), hi = CreateSolidBrush(0xFFFFFF), sh = CreateSolidBrush(0x808080), fr = CreateSolidBrush(0);
    RECT t;
    FillRect(dc, r, face);
    FrameRect(dc, r, fr);
    t = *r; t.left++; t.top++; t.right--; t.bottom = t.top + 1; if (!down) FillRect(dc, &t, hi);
    t = *r; t.left++; t.top++; t.right = t.left + 1; t.bottom--; if (!down) FillRect(dc, &t, hi);
    t = *r; t.left++; t.right--; t.top = t.bottom - 2; t.bottom--; FillRect(dc, &t, sh);
    t = *r; t.left = t.right - 2; t.right--; t.top++; t.bottom--; FillRect(dc, &t, sh);
    DeleteObject(face); DeleteObject(hi); DeleteObject(sh); DeleteObject(fr);
}
static void tool_rect(int t, RECT *r) { r->left = (t % 2) * TB; r->top = (t / 2) * TB; r->right = r->left + TB; r->bottom = r->top + TB; }
static void width_rect(int i, RECT *r) { r->left = 2; r->right = TBW - 2; r->top = 5 * TB + 6 + i * 16; r->bottom = r->top + 14; }
static void pal_rect(int i, RECT *r, int H)
{
    r->left = 40 + (i % 8) * 20; r->right = r->left + 20; r->top = H - PALH + 2 + (i / 8) * 15; r->bottom = r->top + 15;
}
static void paint_ui(HDC dc, int H)
{
    int i;
    RECT r;
    HBRUSH k = CreateSolidBrush(0), face = CreateSolidBrush(GetSysColor(COLOR_BTNFACE));
    r.left = 0; r.top = 0; r.right = TBW; r.bottom = H - PALH;
    FillRect(dc, &r, face);
    for (i = 0; i < NTOOL; i++) { tool_rect(i, &r); bevel(dc, &r, i == tool); draw_tool_glyph(dc, i, r.left + 5 + (i == tool), r.top + 5 + (i == tool)); }
    for (i = 0; i < 4; i++) {
        HBRUSH b = CreateSolidBrush(0);
        RECT s;
        width_rect(i, &r);
        FillRect(dc, &r, face);
        if (i == wsel) { HBRUSH h = CreateSolidBrush(0xFFFFFF); FillRect(dc, &r, h); DeleteObject(h); }
        FrameRect(dc, &r, k);
        s.left = r.left + 6; s.right = r.right - 6; s.top = (r.top + r.bottom) / 2 - widths[i] / 2; s.bottom = s.top + widths[i];
        FillRect(dc, &s, b);
        DeleteObject(b);
    }
    r.left = 0; r.top = H - PALH; r.right = 4000; r.bottom = H;
    FillRect(dc, &r, face);
    r.left = 4; r.top = H - PALH + 3; r.right = 36; r.bottom = H - 3;       /* the current colour */
    { HBRUSH c = CreateSolidBrush(fg); FillRect(dc, &r, c); DeleteObject(c); FrameRect(dc, &r, k); }
    for (i = 0; i < 16; i++) {
        HBRUSH c = CreateSolidBrush(vga[i]);
        pal_rect(i, &r, H);
        FillRect(dc, &r, c);
        FrameRect(dc, &r, k);
        DeleteObject(c);
    }
    DeleteObject(k); DeleteObject(face);
}
static int store(const char *name)
{
    FILE *f = fopen(name, "wb");
    unsigned char hdr[54];
    long size = 54 + (long)((CW * 3 + 3) & ~3) * CH;
    int x, y;
    if (!f) { MessageBox(hmain, "The file could not be saved.", "Paint", MB_OK); return 0; }
    memset(hdr, 0, 54);
    hdr[0] = 'B'; hdr[1] = 'M';
    hdr[2] = (unsigned char)size; hdr[3] = (unsigned char)(size >> 8); hdr[4] = (unsigned char)(size >> 16);
    hdr[10] = 54; hdr[14] = 40;
    hdr[18] = CW & 255; hdr[19] = CW >> 8; hdr[22] = CH & 255; hdr[23] = CH >> 8;
    hdr[26] = 1; hdr[28] = 24;
    fwrite(hdr, 1, 54, f);
    for (y = CH - 1; y >= 0; y--) {
        unsigned char row[CW * 3 + 4];
        int n = 0;
        for (x = 0; x < CW; x++) {
            COLORREF c = GetPixel(cur, x, y);
            row[n++] = (unsigned char)(c >> 16); row[n++] = (unsigned char)(c >> 8); row[n++] = (unsigned char)c;
        }
        while (n & 3) row[n++] = 0;
        fwrite(row, 1, n, f);
    }
    fclose(f);
    strncpy(path, name, sizeof path - 1);
    changed = 0;
    set_title();
    return 1;
}
static int load(const char *name)
{
    FILE *f = fopen(name, "rb");
    unsigned char hdr[54], pal[1024], *row;
    int w, h, bpp, x, y, ncol = 0, stride;
    unsigned off;
    if (!f) { MessageBox(hmain, "The file could not be opened.", "Paint", MB_OK); return 0; }
    if (fread(hdr, 1, 54, f) != 54 || hdr[0] != 'B' || hdr[1] != 'M') { fclose(f); MessageBox(hmain, "This is not a .bmp file.", "Paint", MB_OK); return 0; }
    w = hdr[18] | hdr[19] << 8; h = hdr[22] | hdr[23] << 8; bpp = hdr[28]; off = hdr[10] | hdr[11] << 8 | hdr[12] << 16;
    if ((bpp != 24 && bpp != 8 && bpp != 4) || hdr[30] || w <= 0 || h <= 0) { fclose(f); MessageBox(hmain, "Only uncompressed 4, 8 and 24 bit bitmaps can be opened.", "Paint", MB_OK); return 0; }
    if (bpp <= 8) {
        ncol = 1 << bpp;
        fseek(f, 14 + (hdr[14] | hdr[15] << 8), SEEK_SET);
        fread(pal, 4, ncol, f);
    }
    stride = ((w * bpp + 31) / 32) * 4;
    row = (unsigned char *)malloc(stride);
    if (!row) { fclose(f); return 0; }
    begin_stroke();
    white(cur);
    fseek(f, off, SEEK_SET);
    for (y = h - 1; y >= 0; y--) {
        int run0 = 0;
        COLORREF rc = 0;
        if (fread(row, 1, stride, f) != (size_t)stride) break;
        if (y >= CH) continue;
        for (x = 0; x <= w && x <= CW; x++) {
            COLORREF c = 0xFFFFFFFFu;
            if (x < w && x < CW) {
                if (bpp == 24) c = (COLORREF)row[x * 3 + 2] | (COLORREF)row[x * 3 + 1] << 8 | (COLORREF)row[x * 3] << 16;
                else { int i = bpp == 8 ? row[x] : ((x & 1) ? row[x / 2] & 15 : row[x / 2] >> 4); c = (COLORREF)pal[i * 4 + 2] | (COLORREF)pal[i * 4 + 1] << 8 | (COLORREF)pal[i * 4] << 16; }
            }
            if (x == 0) { rc = c; run0 = 0; continue; }
            if (c != rc) { if (rc != 0xFFFFFFFFu && rc != 0xFFFFFF) fill_run(run0, x - 1, y, rc); rc = c; run0 = x; }
        }
    }
    free(row);
    fclose(f);
    strncpy(path, name, sizeof path - 1);
    can_undo = 0; changed = 0;
    vx = vy = 0;
    set_title();
    bars();
    InvalidateRect(hmain, 0, TRUE);
    return 1;
}
static int save_changes(void)
{
    int a;
    if (!changed) return 1;
    a = MessageBox(hmain, "The picture has changed. Save the changes?", "Paint", MB_YESNOCANCEL);
    if (a == IDCANCEL) return 0;
    if (a == IDYES) { SendMessage(hmain, WM_COMMAND, IDM_SAVE, 0); return !changed; }
    return 1;
}
static void to_canvas(int mx, int my, int *x, int *y)
{
    RECT v;
    view_rect(&v);
    *x = mx - v.left + vx; *y = my - v.top + vy;
    if (*x < 0) *x = 0;
    if (*y < 0) *y = 0;
    if (*x >= CW) *x = CW - 1;
    if (*y >= CH) *y = CH - 1;
}
static LRESULT FAR PASCAL PtProc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_CREATE: {
        HDC dc = GetDC(h);
        cur = CreateCompatibleDC(dc); snap = CreateCompatibleDC(dc);
        bcur = CreateCompatibleBitmap(dc, CW, CH); bsnap = CreateCompatibleBitmap(dc, CW, CH);
        ReleaseDC(h, dc);
        SelectObject(cur, bcur); SelectObject(snap, bsnap);
        white(cur); white(snap);
        return 0;
    }
    case WM_SIZE: clamp_view(); bars(); InvalidateRect(h, 0, TRUE); return 0;
    case WM_VSCROLL: case WM_HSCROLL: {
        int code = LOWORD(w), v = msg == WM_VSCROLL ? vy : vx, page, lim;
        RECT r;
        view_rect(&r);
        page = msg == WM_VSCROLL ? r.bottom - r.top : r.right - r.left;
        lim = (msg == WM_VSCROLL ? CH : CW) - page;
        if (code == SB_LINEUP) v -= 10; else if (code == SB_LINEDOWN) v += 10;
        else if (code == SB_PAGEUP) v -= page - 10; else if (code == SB_PAGEDOWN) v += page - 10;
        else if (code == SB_THUMBTRACK || code == SB_THUMBPOSITION) v = (int)((unsigned)w >> 16);
        if (v > lim) v = lim;
        if (v < 0) v = 0;
        if (msg == WM_VSCROLL) vy = v; else vx = v;
        bars();
        InvalidateRect(h, 0, FALSE);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        RECT v, c;
        HDC dc = BeginPaint(h, &ps);
        int H;
        HBRUSH g = CreateSolidBrush(0x808080);
        GetClientRect(h, &c);
        H = c.bottom;
        view_rect(&v);
        paint_ui(dc, H);
        BitBlt(dc, v.left, v.top, v.right - v.left < CW - vx ? v.right - v.left : CW - vx, v.bottom - v.top < CH - vy ? v.bottom - v.top : CH - vy, cur, vx, vy, SRCCOPY);
        if (CW - vx < v.right - v.left) { RECT e = v; e.left = v.left + CW - vx; FillRect(dc, &e, g); }
        if (CH - vy < v.bottom - v.top) { RECT e = v; e.top = v.top + CH - vy; FillRect(dc, &e, g); }
        DeleteObject(g);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        POINT p;
        RECT r, v, c;
        int i, H;
        drawing = 0;
        p.x = (short)LOWORD(l); p.y = (short)HIWORD(l);
        GetClientRect(h, &c);
        H = c.bottom;
        for (i = 0; i < NTOOL; i++) { tool_rect(i, &r); if (PtInRect(&r, p)) { tool = i; InvalidateRect(h, 0, FALSE); return 0; } }
        for (i = 0; i < 4; i++) { width_rect(i, &r); if (PtInRect(&r, p)) { wsel = i; InvalidateRect(h, 0, FALSE); return 0; } }
        for (i = 0; i < 16; i++) { pal_rect(i, &r, H); if (PtInRect(&r, p)) { fg = vga[i]; InvalidateRect(h, 0, FALSE); return 0; } }
        view_rect(&v);
        if (!PtInRect(&v, p)) return 0;
        to_canvas(p.x, p.y, &sx, &sy);
        if (tool == T_PICK) { fg = GetPixel(cur, sx, sy); InvalidateRect(h, 0, FALSE); return 0; }
        begin_stroke();
        if (tool == T_FILL) { flood(sx, sy, fg); show(0, 0, CW, CH); return 0; }
        drawing = 1; lx = sx; ly = sy;
        SetCapture(h);
        if (tool <= T_ERASER) stroke_to(sx, sy);
        return 0;
    }
    case WM_MOUSEMOVE:
        if (drawing && !(w & MK_LBUTTON)) { drawing = 0; ReleaseCapture(); }       /* the button went up unseen */
        if (drawing) {
            int x, y;
            to_canvas((short)LOWORD(l), (short)HIWORD(l), &x, &y);
            if (tool <= T_ERASER) stroke_to(x, y);
            else if (x != lx || y != ly) {
                lx = x; ly = y;
                BitBlt(cur, 0, 0, CW, CH, snap, 0, 0, SRCCOPY);       /* the shape follows the pointer */
                shape(tool);
                show(0, 0, CW, CH);
            }
        }
        return 0;
    case WM_LBUTTONUP:
        if (drawing) { drawing = 0; ReleaseCapture(); }
        return 0;
    case WM_CLOSE:
        if (save_changes()) DestroyWindow(h);
        return 0;
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case IDM_NEW:
            if (!save_changes()) break;
            white(cur); can_undo = 0; changed = 0; path[0] = 0; vx = vy = 0; set_title(); bars(); InvalidateRect(h, 0, TRUE);
            break;
        case IDM_OPEN: { char f[128]; if (!save_changes()) break; f[0] = 0; if (FileDialog(h, "Open", f, sizeof f, "BMP", 0)) load(f); break; }
        case IDM_SAVE: if (path[0]) { store(path); break; }
        /* fall through */
        case IDM_SAVEAS: { char f[128]; strcpy(f, path); if (FileDialog(h, "Save As", f, sizeof f, "BMP", 1)) store(f); break; }
        case IDM_EXIT: SendMessage(h, WM_CLOSE, 0, 0); break;
        case IDM_UNDO: do_undo(); break;
        case IDM_CLEAR: begin_stroke(); white(cur); show(0, 0, CW, CH); break;
        case IDM_ABOUT: MessageBox(h, "Paint for Neptune 0.3.4", "About Paint", MB_OK); break;
        }
        return 0;
    case WM_DESTROY:
        DeleteDC(cur); DeleteDC(snap); DeleteObject(bcur); DeleteObject(bsnap);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(h, msg, w, l);
}
int WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show_)
{
    WNDCLASS wc;
    MSG m;
    rc_init();
    wc.style = 0; wc.lpfnWndProc = PtProc; wc.cbClsExtra = wc.cbWndExtra = 0; wc.hInstance = inst;
    wc.hIcon = LoadIcon(inst, MAKEINTRESOURCE(IDI_APP)); wc.hCursor = 0; wc.hbrBackground = COLOR_BTNFACE + 1; wc.lpszMenuName = 0; wc.lpszClassName = "NeptunePaint";
    RegisterClass(&wc);
    hmain = CreateWindow("NeptunePaint", "Paint - (Untitled)", WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                         0, LoadMenu(inst, MAKEINTRESOURCE(IDR_MAIN)), inst, 0);
    if (!hmain) return 1;
    ShowWindow(hmain, show_);
    UpdateWindow(hmain);
    bars();
    if (cmd && cmd[0]) { while (*cmd == ' ') cmd++; if (cmd[0]) load(cmd); }
    while (GetMessage(&m, 0, 0, 0)) { TranslateMessage(&m); DispatchMessage(&m); }
    return (int)m.wParam;
}
