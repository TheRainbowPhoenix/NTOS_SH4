/* paint: a bitmap editor laid out like the Windows NT Paint: a tool box of sixteen tools with its option box on the left,
 * the picture in the middle (scroll bars, zoom 1x/2x/4x), a colour box and a status bar below.  The picture lives in a
 * memory DC (CW x CH).  Left tap picks the foreground colour; the small back square of the colour indicator switches
 * to the background colour (what the eraser leaves and what filled shapes use).  One level of undo.  Files are .bmp.
 * The tool icons are the ones of the ReactOS Paint (img/iconbar.bmp). */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "paint.h"

void rc_init(void);

#define CW cw
#define CH ch
#define TB 25                           /* tool button size */
#define TBW (2 * TB + 4)
#define OPTY (2 + 8 * TB + 3)           /* the option box under the tools */
#define OPTH 31
#define PALH 36
#define SBH 16
#define K(r, g, b) ((r) | ((g) << 8) | ((b) << 16))

enum { T_FSEL, T_SEL, T_ERASER, T_FILL, T_PICK, T_ZOOM, T_PENCIL, T_BRUSH, T_AIR, T_TEXT, T_LINE, T_CURVE, T_RECT, T_POLY, T_ELL, T_RRECT, NTOOL };
static const COLORREF pal[28] = {
    K(0,0,0), K(128,128,128), K(128,0,0), K(128,128,0), K(0,128,0), K(0,128,128), K(0,0,128), K(128,0,128), K(128,128,64), K(0,64,64), K(0,128,255), K(0,64,128), K(64,0,255), K(128,64,0),
    K(255,255,255), K(192,192,192), K(255,0,0), K(255,255,0), K(0,255,0), K(0,255,255), K(0,0,255), K(255,0,255), K(255,255,128), K(0,255,128), K(128,255,255), K(128,128,255), K(255,0,128), K(255,128,64) };
static const char *const tips[NTOOL] = { "Free-Form Select", "Select", "Eraser", "Fill With Color", "Pick Color", "Magnifier", "Pencil", "Brush", "Airbrush", "Text", "Line", "Curve", "Rectangle", "Polygon", "Ellipse", "Rounded Rectangle" };

static HWND hmain;
static HDC cur, snap, base, fdc, clip;                /* picture, undo copy, picture without the floating selection, floating pixels, clipboard */
static HBITMAP bcur, bsnap, bbase, bf, bclip;
static int cw = 360, ch = 200, clipw, cliph;
static int tool = T_PENCIL, prev_tool = T_PENCIL, wsel = 0, fsel = 0, zsel = 0, zm = 1, vx, vy;
static int drawing, sx, sy, lx, ly, can_undo, changed, bgmode;
static int sel_on, sel_float, selx, sely, selw, selh, grabx, graby;
static int kax, kay, kbx, kby;                  /* the end points of the curve being shaped */
static int curve_stage, cx1, cy1, cx2, cy2, poly_on, npts, ptx[32], pty[32];
static int show_tools = 1, show_colors = 1, show_status = 1;
static COLORREF fg = 0x000000, bg = 0xFFFFFF;
static char path[128], tmsg[96];
static DWORD last_tap;
#define IDC_TEXT 300
#define IDC_R 301

static int linew(void) { return wsel + 1; }                       /* line and curve: 1..5 */
static int brushw(void) { return 2 + 2 * (wsel > 2 ? 2 : wsel); }
static int erasew(void) { return 6 + 4 * (wsel > 3 ? 3 : wsel); }
static void view_rect(RECT *r)
{
    GetClientRect(hmain, r);
    if (show_tools) r->left = TBW;
    r->bottom -= (show_colors ? PALH : 0) + (show_status ? SBH : 0);
    if (r->bottom < r->top) r->bottom = r->top;
}
static void set_title(void)
{
    char t[160];
    const char *n = path[0] ? path : "untitled", *s = strrchr(n, '\\');
    wsprintf(t, "%s - Paint", s ? s + 1 : n);
    SetWindowText(hmain, t);
}
static void bars(void)
{
    SCROLLINFO si;
    RECT v;
    view_rect(&v);
    si.cbSize = sizeof si; si.fMask = SIF_ALL | SIF_DISABLENOSCROLL; si.nTrackPos = 0;
    si.nMin = 0; si.nMax = CH - 1; si.nPage = (UINT)((v.bottom - v.top) / zm); si.nPos = vy;
    SetScrollInfo(hmain, SB_VERT, &si, TRUE);
    si.nMax = CW - 1; si.nPage = (UINT)((v.right - v.left) / zm); si.nPos = vx;
    SetScrollInfo(hmain, SB_HORZ, &si, TRUE);
}
static void clamp_view(void)
{
    RECT v;
    int mx, my;
    view_rect(&v);
    mx = CW - (v.right - v.left) / zm; my = CH - (v.bottom - v.top) / zm;
    if (vx > mx) vx = mx;
    if (vy > my) vy = my;
    if (vx < 0) vx = 0;
    if (vy < 0) vy = 0;
}
static void redraw_view(void)
{
    RECT v;
    view_rect(&v);
    InvalidateRect(hmain, &v, FALSE);
}
/* copy part of the picture to the window (canvas coordinates) */
static void show(int x0, int y0, int x1, int y1)
{
    RECT v;
    HDC dc;
    int l, t, r, b;
    if (zm != 1 || sel_on) { redraw_view(); return; }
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
static void paint_rect(HDC dc, COLORREF c, int l, int t, int r, int b)
{
    RECT q;
    HBRUSH br = CreateSolidBrush(c);
    q.left = l; q.top = t; q.right = r; q.bottom = b;
    FillRect(dc, &q, br);
    DeleteObject(br);
}
static void white(HDC dc) { paint_rect(dc, 0xFFFFFF, 0, 0, CW, CH); }
static HDC mkdc(int w, int h, HBITMAP *bm)
{
    HDC sdc = GetDC(hmain), d = CreateCompatibleDC(sdc);
    *bm = CreateCompatibleBitmap(sdc, w, h);
    ReleaseDC(hmain, sdc);
    SelectObject(d, *bm);
    return d;
}
static void freedc(HDC *d, HBITMAP *bm)
{
    if (*d) { DeleteDC(*d); *d = 0; }
    if (*bm) { DeleteObject(*bm); *bm = 0; }
}
/* a new picture size: the old picture is kept in the corner, the rest is white */
static void set_canvas(int w, int h, int keep)
{
    HDC nc, ns, nb;
    HBITMAP bc, bs, bb;
    nc = mkdc(w, h, &bc); ns = mkdc(w, h, &bs); nb = mkdc(w, h, &bb);
    paint_rect(nc, 0xFFFFFF, 0, 0, w, h);
    if (keep && cur) BitBlt(nc, 0, 0, w < cw ? w : cw, h < ch ? h : ch, cur, 0, 0, SRCCOPY);
    BitBlt(ns, 0, 0, w, h, nc, 0, 0, SRCCOPY);
    freedc(&cur, &bcur); freedc(&snap, &bsnap); freedc(&base, &bbase);
    cur = nc; snap = ns; base = nb; bcur = bc; bsnap = bs; bbase = bb;
    cw = w; ch = h; vx = vy = 0; can_undo = 0; sel_on = sel_float = 0;
    freedc(&fdc, &bf);
    clamp_view(); bars();
    if (hmain) InvalidateRect(hmain, 0, TRUE);
}
static void begin_stroke(void)
{
    BitBlt(snap, 0, 0, CW, CH, cur, 0, 0, SRCCOPY);
    can_undo = 1;
    changed = 1;
}
static void sel_commit(void)
{
    if (sel_float) { freedc(&fdc, &bf); sel_float = 0; }
    if (sel_on) { sel_on = 0; redraw_view(); }
}
static void do_undo(void)
{
    sel_commit();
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

static COLORREF pen_col(void) { return fg; }
/* shapes: style 0 = outline in the foreground colour, 1 = outline and fill with the background, 2 = filled with the foreground */
static void draw_shape(int tl, int x0, int y0, int x1, int y1)
{
    int w = tl == T_LINE ? linew() : 1;
    HPEN pen = fsel == 2 && tl >= T_RECT && tl != T_LINE ? (HPEN)GetStockObject(NULL_PEN) : CreatePen(PS_SOLID, w, pen_col()), op;
    HBRUSH br = 0, ob;
    int l = x0 < x1 ? x0 : x1, r = x0 < x1 ? x1 : x0, t = y0 < y1 ? y0 : y1, b = y0 < y1 ? y1 : y0;
    if (tl != T_LINE && fsel == 1) br = CreateSolidBrush(bg);
    else if (tl != T_LINE && fsel == 2) br = CreateSolidBrush(fg);
    op = (HPEN)SelectObject(cur, pen);
    ob = (HBRUSH)SelectObject(cur, br ? (HGDIOBJ)br : GetStockObject(NULL_BRUSH));
    if (tl == T_LINE) { MoveTo(cur, x0, y0); LineTo(cur, x1, y1); }
    else if (tl == T_RECT) Rectangle(cur, l, t, r + 1, b + 1);
    else if (tl == T_RRECT) RoundRect(cur, l, t, r + 1, b + 1, 12, 12);
    else Ellipse(cur, l, t, r + 1, b + 1);
    SelectObject(cur, op); SelectObject(cur, ob);
    if (pen != GetStockObject(NULL_PEN)) DeleteObject(pen);
    if (br) DeleteObject(br);
}
static void draw_curve(void)
{
    HPEN pen = CreatePen(PS_SOLID, linew(), fg), op = (HPEN)SelectObject(cur, pen);
    int i, n = 24;
    int ex0 = curve_stage ? kax : sx, ey0 = curve_stage ? kay : sy, ex1 = curve_stage ? kbx : lx, ey1 = curve_stage ? kby : ly;
    double ax = ex0, ay = ey0, bx = ex1, by = ey1, c1x = curve_stage >= 1 ? cx1 : ex0, c1y = curve_stage >= 1 ? cy1 : ey0, c2x = curve_stage >= 2 ? cx2 : c1x, c2y = curve_stage >= 2 ? cy2 : c1y;
    MoveTo(cur, ex0, ey0);
    for (i = 1; i <= n; i++) {
        double t = (double)i / n, u = 1.0 - t;
        double x = u * u * u * ax + 3 * u * u * t * c1x + 3 * u * t * t * c2x + t * t * t * bx;
        double y = u * u * u * ay + 3 * u * u * t * c1y + 3 * u * t * t * c2y + t * t * t * by;
        LineTo(cur, (int)(x + 0.5), (int)(y + 0.5));
    }
    SelectObject(cur, op); DeleteObject(pen);
}
static void draw_poly(int closed)
{
    HPEN pen = fsel == 2 ? (HPEN)GetStockObject(NULL_PEN) : CreatePen(PS_SOLID, 1, fg), op;
    HBRUSH br = 0, ob;
    POINT p[32];
    int i;
    for (i = 0; i < npts; i++) { p[i].x = ptx[i]; p[i].y = pty[i]; }
    if (closed && fsel == 1) br = CreateSolidBrush(bg);
    else if (closed && fsel == 2) br = CreateSolidBrush(fg);
    op = (HPEN)SelectObject(cur, pen);
    ob = (HBRUSH)SelectObject(cur, br ? (HGDIOBJ)br : GetStockObject(NULL_BRUSH));
    if (closed && npts >= 3) Polygon(cur, p, npts);
    else { MoveTo(cur, p[0].x, p[0].y); for (i = 1; i < npts; i++) LineTo(cur, p[i].x, p[i].y); }
    SelectObject(cur, op); SelectObject(cur, ob);
    if (pen != GetStockObject(NULL_PEN)) DeleteObject(pen);
    if (br) DeleteObject(br);
}
static void spray(int x, int y)
{
    int r = 4 + 4 * wsel, i;
    for (i = 0; i < 8; i++) {
        int dx = rand() % (2 * r + 1) - r, dy = rand() % (2 * r + 1) - r;
        if (dx * dx + dy * dy <= r * r && x + dx >= 0 && y + dy >= 0 && x + dx < CW && y + dy < CH) SetPixel(cur, x + dx, y + dy, fg);
    }
    show(x - r, y - r, x + r + 1, y + r + 1);
}
static void stroke_to(int x, int y)
{
    int pad = 20, a = lx < x ? lx : x, b = lx < x ? x : lx, c = ly < y ? ly : y, d = ly < y ? y : ly;
    if (tool == T_PENCIL || tool == T_BRUSH) {
        HPEN pen = CreatePen(PS_SOLID, tool == T_PENCIL ? 1 : brushw(), fg), op = (HPEN)SelectObject(cur, pen);
        MoveTo(cur, lx, ly); LineTo(cur, x, y); SetPixel(cur, x, y, fg);
        SelectObject(cur, op); DeleteObject(pen);
        show(a - pad, c - pad, b + pad, d + pad);
    } else if (tool == T_ERASER) {
        int s = erasew(), i, n = (b - a > d - c ? b - a : d - c) + 1;
        for (i = 0; i <= n; i += (s / 2 > 0 ? s / 2 : 1)) {
            int ex = lx + (x - lx) * i / n, ey = ly + (y - ly) * i / n;
            paint_rect(cur, bg, ex - s / 2, ey - s / 2, ex - s / 2 + s, ey - s / 2 + s);
        }
        show(a - s, c - s, b + s, d + s);
    }
    lx = x; ly = y;
}
/* ---- selection ---- */
static void sel_lift(void)                       /* the first move of a selection: pick the pixels up */
{
    if (sel_float) return;
    begin_stroke();
    fdc = mkdc(selw, selh, &bf);
    BitBlt(fdc, 0, 0, selw, selh, cur, selx, sely, SRCCOPY);
    paint_rect(cur, bg, selx, sely, selx + selw, sely + selh);
    BitBlt(base, 0, 0, CW, CH, cur, 0, 0, SRCCOPY);
    sel_float = 1;
}
static void sel_put(void)                        /* base + the floating pixels at the selection */
{
    BitBlt(cur, 0, 0, CW, CH, base, 0, 0, SRCCOPY);
    BitBlt(cur, selx, sely, selw, selh, fdc, 0, 0, SRCCOPY);
}
static void sel_copy(void)
{
    if (!sel_on) return;
    freedc(&clip, &bclip);
    clip = mkdc(selw, selh, &bclip);
    BitBlt(clip, 0, 0, selw, selh, sel_float ? fdc : cur, sel_float ? 0 : selx, sel_float ? 0 : sely, SRCCOPY);
    clipw = selw; cliph = selh;
}
static void sel_clear(void)
{
    if (!sel_on) return;
    if (sel_float) { BitBlt(cur, 0, 0, CW, CH, base, 0, 0, SRCCOPY); }
    else { begin_stroke(); paint_rect(cur, bg, selx, sely, selx + selw, sely + selh); }
    freedc(&fdc, &bf); sel_float = 0; sel_on = 0;
    redraw_view();
}
static void sel_paste(void)
{
    if (!clip) return;
    sel_commit();
    begin_stroke();
    fdc = mkdc(clipw, cliph, &bf);
    BitBlt(fdc, 0, 0, clipw, cliph, clip, 0, 0, SRCCOPY);
    BitBlt(base, 0, 0, CW, CH, cur, 0, 0, SRCCOPY);
    selw = clipw; selh = cliph; selx = vx; sely = vy;
    if (selx + selw > CW) selx = CW - selw < 0 ? 0 : CW - selw;
    if (sely + selh > CH) sely = CH - selh < 0 ? 0 : CH - selh;
    sel_on = sel_float = 1;
    tool = T_SEL;
    sel_put();
    redraw_view();
}
static int store(const char *name)
{
    FILE *f = fopen(name, "wb");
    unsigned char hdr[54];
    long size = 54 + (long)((CW * 3 + 3) & ~3) * CH;
    int x, y;
    unsigned char *row;
    if (!f) { MessageBox(hmain, "The file could not be saved.", "Paint", MB_OK); return 0; }
    memset(hdr, 0, 54);
    hdr[0] = 'B'; hdr[1] = 'M';
    hdr[2] = (unsigned char)size; hdr[3] = (unsigned char)(size >> 8); hdr[4] = (unsigned char)(size >> 16);
    hdr[10] = 54; hdr[14] = 40;
    hdr[18] = CW & 255; hdr[19] = CW >> 8; hdr[22] = CH & 255; hdr[23] = CH >> 8;
    hdr[26] = 1; hdr[28] = 24;
    fwrite(hdr, 1, 54, f);
    row = (unsigned char *)malloc(CW * 3 + 4);
    if (!row) { fclose(f); return 0; }
    for (y = CH - 1; y >= 0; y--) {
        int n = 0;
        for (x = 0; x < CW; x++) {
            COLORREF c = GetPixel(cur, x, y);
            row[n++] = (unsigned char)(c >> 16); row[n++] = (unsigned char)(c >> 8); row[n++] = (unsigned char)c;
        }
        while (n & 3) row[n++] = 0;
        fwrite(row, 1, n, f);
    }
    free(row);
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
    set_canvas(w < 480 ? w : 480, h < 320 ? h : 320, 0);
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
    *x = (mx - v.left) / zm + vx; *y = (my - v.top) / zm + vy;
    if (*x < 0) *x = 0;
    if (*y < 0) *y = 0;
    if (*x >= CW) *x = CW - 1;
    if (*y >= CH) *y = CH - 1;
}
/* ---- the user interface around the picture ---- */
static void tool_rect(int t, RECT *r) { r->left = 2 + (t % 2) * TB; r->top = 2 + (t / 2) * TB; r->right = r->left + TB; r->bottom = r->top + TB; }
static int nopts(void)
{
    switch (tool) {
    case T_LINE: case T_CURVE: return 5;
    case T_RECT: case T_POLY: case T_ELL: case T_RRECT: return 3;
    case T_ERASER: return 4;
    case T_BRUSH: case T_AIR: case T_ZOOM: return 3;
    }
    return 0;
}
static void opt_rect(int i, RECT *r)
{
    int n = nopts();
    r->left = 2; r->right = 2 + 2 * TB; r->top = OPTY + i * (OPTH / n); r->bottom = r->top + OPTH / n;
}
static void pal_rect(int i, RECT *r, int H)
{
    r->left = 40 + (i % 14) * 15; r->right = r->left + 15; r->top = H - PALH - (show_status ? SBH : 0) + 2 + (i / 14) * 16; r->bottom = r->top + 16;
}
static void bevel(HDC dc, const RECT *r, int down)       /* raised or sunken, like the NT tool buttons */
{
    RECT t;
    paint_rect(dc, GetSysColor(COLOR_BTNFACE), r->left, r->top, r->right, r->bottom);
    paint_rect(dc, down ? 0x808080 : 0xFFFFFF, r->left, r->top, r->right - 1, r->top + 1);
    paint_rect(dc, down ? 0x808080 : 0xFFFFFF, r->left, r->top, r->left + 1, r->bottom - 1);
    paint_rect(dc, down ? 0xFFFFFF : 0x808080, r->left + 1, r->bottom - 1, r->right, r->bottom);
    paint_rect(dc, down ? 0xFFFFFF : 0x808080, r->right - 1, r->top + 1, r->right, r->bottom);
    t = *r;
    (void)t;
}
static void paint_ui(HDC dc, int H, int W)
{
    int i, py = H - PALH - (show_status ? SBH : 0);
    RECT r;
    COLORREF face = GetSysColor(COLOR_BTNFACE);
    if (show_tools) {
        paint_rect(dc, face, 0, 0, TBW, py);
        for (i = 0; i < NTOOL; i++) {
            tool_rect(i, &r); bevel(dc, &r, i == tool);
            DrawStripImage(dc, r.left + 4 + (i == tool), r.top + 4 + (i == tool), IDB_TOOLBOX, i);
        }
        r.left = 2; r.right = 2 + 2 * TB; r.top = OPTY; r.bottom = OPTY + OPTH;
        paint_rect(dc, 0x808080, r.left, r.top, r.right, r.bottom);
        paint_rect(dc, 0xFFFFFF, r.left + 1, r.top + 1, r.right - 1, r.bottom - 1);
        paint_rect(dc, face, r.left + 1, r.top + 1, r.right - 2, r.bottom - 2);
        for (i = 0; i < nopts(); i++) {
            int sel = (tool == T_LINE || tool == T_CURVE) ? i == wsel : (tool == T_RECT || tool == T_POLY || tool == T_ELL || tool == T_RRECT) ? i == fsel : tool == T_ZOOM ? i == zsel : i == wsel;
            RECT o;
            int mx, my;
            opt_rect(i, &o);
            if (sel) paint_rect(dc, 0x000080, o.left + 2, o.top, o.right - 3, o.bottom);
            mx = (o.left + o.right) / 2; my = (o.top + o.bottom) / 2;
            if (tool == T_LINE || tool == T_CURVE) paint_rect(dc, sel ? 0xFFFFFF : 0, o.left + 6, my - (i + 1) / 2, o.right - 7, my - (i + 1) / 2 + i + 1);
            else if (tool == T_ERASER) { int sz = 3 + i * 2; paint_rect(dc, sel ? 0xFFFFFF : 0, mx - sz / 2, my - sz / 2, mx - sz / 2 + sz, my - sz / 2 + sz); }
            else if (tool == T_BRUSH || tool == T_AIR) { int s = 2 + i * 2; paint_rect(dc, sel ? 0xFFFFFF : 0, mx - s / 2, my - s / 2, mx - s / 2 + s, my - s / 2 + s); }
            else if (tool == T_ZOOM) { char z[4]; z[0] = i == 0 ? '1' : i == 1 ? '2' : '4'; z[1] = 'x'; z[2] = 0; SetBkMode(dc, TRANSPARENT); SetTextColor(dc, sel ? 0xFFFFFF : 0); TextOut(dc, mx - 6, o.top - 1, z, 2); }
            else {   /* the three fill styles of a shape */
                RECT q; q.left = o.left + 10; q.right = o.right - 11; q.top = o.top + 1; q.bottom = o.bottom - 1;
                paint_rect(dc, sel ? 0xFFFFFF : 0, q.left, q.top, q.right, q.bottom);
                if (i == 1) paint_rect(dc, 0x808080, q.left + 1, q.top + 1, q.right - 1, q.bottom - 1);
                else if (i == 0) paint_rect(dc, sel ? 0x000080 : face, q.left + 1, q.top + 1, q.right - 1, q.bottom - 1);
            }
        }
    }
    if (show_colors) {
        paint_rect(dc, face, 0, py, W, py + PALH);
        paint_rect(dc, 0x808080, 0, py, W, py + 1);
        paint_rect(dc, 0xFFFFFF, 0, py + 1, W, py + 2);
        r.left = 14; r.top = py + 14; r.right = 34; r.bottom = py + 32;               /* background square (behind) */
        bevel(dc, &r, 1); paint_rect(dc, bg, r.left + 2, r.top + 2, r.right - 2, r.bottom - 2);
        if (bgmode) paint_rect(dc, 0x000080, r.left, r.bottom, r.right, r.bottom + 2 > py + PALH ? py + PALH : r.bottom + 2);
        r.left = 4; r.top = py + 6; r.right = 24; r.bottom = py + 24;                  /* foreground square (in front) */
        bevel(dc, &r, 1); paint_rect(dc, fg, r.left + 2, r.top + 2, r.right - 2, r.bottom - 2);
        for (i = 0; i < 28; i++) {
            pal_rect(i, &r, H);
            bevel(dc, &r, 1);
            paint_rect(dc, pal[i], r.left + 2, r.top + 2, r.right - 2, r.bottom - 2);
        }
    }
}
static void status(const char *msg)
{
    RECT c;
    HDC dc;
    if (!show_status) return;
    dc = GetDC(hmain);
    GetClientRect(hmain, &c);
    paint_rect(dc, GetSysColor(COLOR_BTNFACE), 0, c.bottom - SBH, c.right, c.bottom);
    paint_rect(dc, 0x808080, 0, c.bottom - SBH, c.right, c.bottom - SBH + 1);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, 0);
    TextOut(dc, 4, c.bottom - SBH + 2, msg, (int)strlen(msg));
    ReleaseDC(hmain, dc);
}
static void status_xy(int x, int y)
{
    char t[64];
    wsprintf(t, "%s   %d,%d   (%dx%d)", tips[tool], x, y, CW, CH);
    status(t);
}
static void sync_menu(void)
{
    HMENU m = GetMenu(hmain);
    CheckMenuItem(m, IDM_TOOLS, show_tools ? MF_CHECKED : 0);
    CheckMenuItem(m, IDM_COLORS, show_colors ? MF_CHECKED : 0);
    CheckMenuItem(m, IDM_STATUS, show_status ? MF_CHECKED : 0);
}
static void set_zoom(int z)
{
    zm = z; zsel = z == 1 ? 0 : z == 2 ? 1 : 2;
    clamp_view(); bars();
    InvalidateRect(hmain, 0, TRUE);
}
static void set_tool(int t)
{
    if (t == tool) return;
    if (sel_on) sel_commit();
    poly_on = 0; curve_stage = 0;
    prev_tool = tool;
    tool = t;
    wsel = tool == T_LINE || tool == T_CURVE ? (wsel > 4 ? 0 : wsel) : (wsel > 3 ? 0 : wsel);
    InvalidateRect(hmain, 0, FALSE);
}
static BOOL FAR PASCAL TextProc(HWND d, UINT msg, WPARAM w, LPARAM l)
{
    if (msg == WM_INITDIALOG) { SetFocus(GetDlgItem(d, IDC_TEXT)); return 1; }
    if (msg == WM_COMMAND && LOWORD(w) == IDOK) GetWindowText(GetDlgItem(d, IDC_TEXT), tmsg, sizeof tmsg);
    return 0;
}
static int rgb_n[3];
static BOOL FAR PASCAL ColorProc(HWND d, UINT msg, WPARAM w, LPARAM l)
{
    if (msg == WM_INITDIALOG) {
        COLORREF c = bgmode ? bg : fg;
        char t[8];
        wsprintf(t, "%d", (int)(c & 255)); SetWindowText(GetDlgItem(d, IDC_R), t);
        wsprintf(t, "%d", (int)((c >> 8) & 255)); SetWindowText(GetDlgItem(d, IDC_R + 1), t);
        wsprintf(t, "%d", (int)((c >> 16) & 255)); SetWindowText(GetDlgItem(d, IDC_R + 2), t);
        SetFocus(GetDlgItem(d, IDC_R));
        return 1;
    }
    if (msg == WM_COMMAND && LOWORD(w) == IDOK) {
        int i;
        for (i = 0; i < 3; i++) { char t[8]; GetWindowText(GetDlgItem(d, IDC_R + i), t, sizeof t); rgb_n[i] = atoi(t); if (rgb_n[i] < 0) rgb_n[i] = 0; if (rgb_n[i] > 255) rgb_n[i] = 255; }
    }
    return 0;
}
static LRESULT on_paint(HWND h, UINT msg, WPARAM w, LPARAM l)
{
 {
        PAINTSTRUCT ps;
        RECT v, c;
        HDC dc = BeginPaint(h, &ps);
        int vw, vh, sw, sh;
        HBRUSH g = CreateSolidBrush(0x808080);
        GetClientRect(h, &c);
        view_rect(&v);
        paint_ui(dc, c.bottom, c.right);
        vw = v.right - v.left; vh = v.bottom - v.top;
        sw = (vw + zm - 1) / zm; sh = (vh + zm - 1) / zm;
        if (sw > CW - vx) sw = CW - vx;
        if (sh > CH - vy) sh = CH - vy;
        if (zm == 1) BitBlt(dc, v.left, v.top, sw, sh, cur, vx, vy, SRCCOPY);
        else StretchBlt(dc, v.left, v.top, sw * zm, sh * zm, cur, vx, vy, sw, sh, SRCCOPY);
        if (sw * zm < vw) { RECT e = v; e.left = v.left + sw * zm; FillRect(dc, &e, g); }
        if (sh * zm < vh) { RECT e = v; e.top = v.top + sh * zm; FillRect(dc, &e, g); }
        if (sel_on) {                      /* the selection marquee: an inverted frame */
            int l = v.left + (selx - vx) * zm, t = v.top + (sely - vy) * zm, rr = l + selw * zm, b = t + selh * zm;
            HPEN pen = CreatePen(PS_SOLID, 1, 0xFFFFFF), op;
            HBRUSH ob = (HBRUSH)SelectObject(dc, GetStockObject(NULL_BRUSH));
            int old = SetROP2(dc, R2_XORPEN);
            op = (HPEN)SelectObject(dc, pen);
            Rectangle(dc, l, t, rr, b);
            SelectObject(dc, op); SelectObject(dc, ob); SetROP2(dc, old); DeleteObject(pen);
        }
        DeleteObject(g);
        EndPaint(h, &ps);
        status_xy(0, 0);
        return 0;
    }
    return 0;
}
static LRESULT on_down(HWND h, UINT msg, WPARAM w, LPARAM l)
{
 {
        POINT p;
        RECT r, v, c;
        int i, H, right = msg == WM_RBUTTONDOWN;
        COLORREF sf = fg, sb = bg;
        drawing = 0;
        p.x = (short)LOWORD(l); p.y = (short)HIWORD(l);
        GetClientRect(h, &c);
        H = c.bottom;
        if (show_tools) {
            for (i = 0; i < NTOOL; i++) { tool_rect(i, &r); if (PtInRect(&r, p)) { set_tool(i); status(tips[i]); return 0; } }
            for (i = 0; i < nopts(); i++) {
                opt_rect(i, &r);
                if (PtInRect(&r, p)) {
                    if (tool == T_ZOOM) set_zoom(i == 0 ? 1 : i == 1 ? 2 : 4);
                    else if (tool == T_RECT || tool == T_POLY || tool == T_ELL || tool == T_RRECT) fsel = i;
                    else wsel = i;
                    InvalidateRect(h, 0, FALSE);
                    return 0;
                }
            }
        }
        if (show_colors) {
            int py = H - PALH - (show_status ? SBH : 0);
            for (i = 0; i < 28; i++) { pal_rect(i, &r, H); if (PtInRect(&r, p)) { if (right || bgmode) bg = pal[i]; else fg = pal[i]; InvalidateRect(h, 0, FALSE); return 0; } }
            r.left = 14; r.top = py + 14; r.right = 34; r.bottom = py + 32;
            if (PtInRect(&r, p)) { bgmode = 1; InvalidateRect(h, 0, FALSE); return 0; }
            r.left = 4; r.top = py + 6; r.right = 24; r.bottom = py + 24;
            if (PtInRect(&r, p)) { bgmode = 0; InvalidateRect(h, 0, FALSE); return 0; }
            if (p.y >= py) return 0;
        }
        view_rect(&v);
        if (!PtInRect(&v, p)) return 0;
        if (right) { fg = sb; bg = sf; }                  /* the right button draws with the background colour */
        to_canvas(p.x, p.y, &sx, &sy);
        status_xy(sx, sy);
        /* the selection tools */
        if (tool == T_SEL || tool == T_FSEL) {
            if (sel_on && sx >= selx && sx < selx + selw && sy >= sely && sy < sely + selh) {
                sel_lift();
                grabx = sx - selx; graby = sy - sely;
                drawing = 2;
            } else {
                sel_commit();
                lx = sx; ly = sy;
                drawing = 3;
            }
            SetCapture(h);
            return 0;
        }
        if (sel_on) sel_commit();
        if (tool == T_PICK) { if (right) { fg = sb; bg = GetPixel(cur, sx, sy); } else { fg = GetPixel(cur, sx, sy); } set_tool(prev_tool == T_PICK ? T_PENCIL : prev_tool); InvalidateRect(h, 0, FALSE); return 0; }
        if (tool == T_ZOOM) { set_zoom(zm == 1 ? 2 : 1); vx = sx - (v.right - v.left) / (2 * zm); vy = sy - (v.bottom - v.top) / (2 * zm); clamp_view(); bars(); InvalidateRect(h, 0, TRUE); return 0; }
        if (tool == T_TEXT) {                                /* the dialog opens when the pen comes up: not in the middle of a press */
            drawing = 5; SetCapture(h);
            return 0;
        }
        if (tool == T_FILL) { begin_stroke(); flood(sx, sy, fg); show(0, 0, CW, CH); if (right) { fg = sf; bg = sb; } return 0; }
        if (tool == T_CURVE && curve_stage > 0) {            /* dragging a control point of the curve */
            drawing = 4;
            SetCapture(h);
            return 0;
        }
        if (tool == T_POLY && poly_on) {
            if (npts >= 3 && abs(sx - ptx[0]) < 6 && abs(sy - pty[0]) < 6) {         /* back at the start: close it */
                BitBlt(cur, 0, 0, CW, CH, snap, 0, 0, SRCCOPY);
                draw_poly(1); poly_on = 0; show(0, 0, CW, CH);
                return 0;
            }
            if (npts < 31) { ptx[npts] = sx; pty[npts] = sy; npts++; }
            BitBlt(cur, 0, 0, CW, CH, snap, 0, 0, SRCCOPY);
            draw_poly(0); show(0, 0, CW, CH);
            return 0;
        }
        begin_stroke();
        drawing = 1; lx = sx; ly = sy;
        if (tool == T_POLY) { poly_on = 1; npts = 2; ptx[0] = ptx[1] = sx; pty[0] = pty[1] = sy; }
        SetCapture(h);
        if (tool == T_AIR) { SetTimer(h, 1, 40, 0); spray(sx, sy); }
        else if (tool == T_PENCIL || tool == T_BRUSH || tool == T_ERASER) stroke_to(sx, sy);
        if (right) { fg = sf; bg = sb; }
        return 0;
    }
    return 0;
}
static LRESULT on_move(HWND h, UINT msg, WPARAM w, LPARAM l)
{

        if (drawing && !(w & MK_LBUTTON)) { if (drawing == 1 && tool == T_AIR) KillTimer(h, 1); drawing = 0; ReleaseCapture(); }       /* the button went up unseen */
        if (drawing) {
            int x, y;
            to_canvas((short)LOWORD(l), (short)HIWORD(l), &x, &y);
            status_xy(x, y);
            if (drawing == 5) return 0;
            if (drawing == 3) {                         /* sweeping a selection */
                selx = sx < x ? sx : x; sely = sy < y ? sy : y; selw = abs(x - sx) + 1; selh = abs(y - sy) + 1; sel_on = 1;
                redraw_view();
            } else if (drawing == 2) {                  /* moving the floating pixels */
                selx = x - grabx; sely = y - graby;
                if (selx < 0) selx = 0;
                if (sely < 0) sely = 0;
                if (selx + selw > CW) selx = CW - selw;
                if (sely + selh > CH) sely = CH - selh;
                sel_put(); redraw_view();
            } else if (drawing == 4) {
                BitBlt(cur, 0, 0, CW, CH, snap, 0, 0, SRCCOPY);
                if (curve_stage == 1) { cx1 = x; cy1 = y; } else { cx2 = x; cy2 = y; }
                draw_curve(); show(0, 0, CW, CH);
            } else if (tool == T_PENCIL || tool == T_BRUSH || tool == T_ERASER) stroke_to(x, y);
            else if (tool == T_AIR) { lx = x; ly = y; }
            else if (x != lx || y != ly) {
                lx = x; ly = y;
                BitBlt(cur, 0, 0, CW, CH, snap, 0, 0, SRCCOPY);       /* the shape follows the pointer */
                if (tool == T_POLY) { ptx[npts - 1] = x; pty[npts - 1] = y; draw_poly(0); }
                else if (tool == T_CURVE) draw_curve();
                else draw_shape(tool, sx, sy, lx, ly);
                show(0, 0, CW, CH);
            }
        }
        return 0;
    return 0;
}
static LRESULT on_up(HWND h, UINT msg, WPARAM w, LPARAM l)
{

        if (drawing) {
            int d = drawing;
            drawing = 0; ReleaseCapture();
            if (tool == T_AIR) KillTimer(h, 1);
            if (d == 5) {
                tmsg[0] = 0;
                DialogBox(0, MAKEINTRESOURCE(IDD_TEXT), h, TextProc);
                if (tmsg[0]) {
                    begin_stroke();
                    SetBkMode(cur, TRANSPARENT); SetTextColor(cur, fg);
                    TextOut(cur, sx, sy, tmsg, (int)strlen(tmsg));
                    show(0, 0, CW, CH);
                }
            } else if (d == 3) {
                if (selw < 2 || selh < 2) sel_on = 0;
                redraw_view();
            } else if (d == 2) {
                redraw_view();
            } else if (d == 4) {
                curve_stage++;
                if (curve_stage > 2) { curve_stage = 0; }
            } else if (tool == T_CURVE) {
                if (lx != sx || ly != sy) { curve_stage = 1; kax = sx; kay = sy; kbx = lx; kby = ly; cx1 = lx; cy1 = ly; cx2 = lx; cy2 = ly; }
            } else if (tool == T_POLY) {
                if (lx != sx || ly != sy) { ptx[1] = lx; pty[1] = ly; npts = 2; }
                else poly_on = 1;
            }
        }
        return 0;
    return 0;
}
static LRESULT on_command(HWND h, UINT msg, WPARAM w, LPARAM l)
{

        switch (LOWORD(w)) {
        case IDM_NEW:
            if (!save_changes()) break;
            sel_commit(); white(cur); can_undo = 0; changed = 0; path[0] = 0; vx = vy = 0; set_title(); bars(); InvalidateRect(h, 0, TRUE);
            break;
        case IDM_OPEN: { char f[128]; if (!save_changes()) break; f[0] = 0; if (FileDialog(h, "Open", f, sizeof f, "BMP", 0)) load(f); break; }
        case IDM_SAVE: sel_commit(); if (path[0]) { store(path); break; }
        /* fall through */
        case IDM_SAVEAS: { char f[128]; sel_commit(); strcpy(f, path); if (FileDialog(h, "Save As", f, sizeof f, "BMP", 1)) store(f); break; }
        case IDM_EXIT: SendMessage(h, WM_CLOSE, 0, 0); break;
        case IDM_UNDO: do_undo(); break;
        case IDM_CUT: sel_copy(); sel_clear(); break;
        case IDM_COPY: sel_copy(); break;
        case IDM_PASTE: sel_paste(); break;
        case IDM_DELSEL: sel_clear(); break;
        case IDM_SELALL: sel_commit(); set_tool(T_SEL); selx = sely = 0; selw = CW; selh = CH; sel_on = 1; redraw_view(); break;
        case IDM_TOOLS: show_tools = !show_tools; sync_menu(); clamp_view(); bars(); InvalidateRect(h, 0, TRUE); break;
        case IDM_COLORS: show_colors = !show_colors; sync_menu(); clamp_view(); bars(); InvalidateRect(h, 0, TRUE); break;
        case IDM_STATUS: show_status = !show_status; sync_menu(); clamp_view(); bars(); InvalidateRect(h, 0, TRUE); break;
        case IDM_Z1: set_zoom(1); break;
        case IDM_Z2: set_zoom(2); break;
        case IDM_Z4: set_zoom(4); break;
        case IDM_FLIPH: { int x; sel_commit(); begin_stroke(); for (x = 0; x < CW; x++) BitBlt(cur, x, 0, 1, CH, snap, CW - 1 - x, 0, SRCCOPY); show(0, 0, CW, CH); break; }
        case IDM_FLIPV: { int y; sel_commit(); begin_stroke(); for (y = 0; y < CH; y++) BitBlt(cur, 0, y, CW, 1, snap, 0, CH - 1 - y, SRCCOPY); show(0, 0, CW, CH); break; }
        case IDM_INVERT: sel_commit(); begin_stroke(); PatBlt(cur, 0, 0, CW, CH, DSTINVERT); show(0, 0, CW, CH); break;
        case IDM_CLEAR: sel_commit(); begin_stroke(); paint_rect(cur, bg, 0, 0, CW, CH); show(0, 0, CW, CH); break;
        case IDM_SIZE1: set_canvas(240, 160, 1); break;
        case IDM_SIZE2: set_canvas(360, 200, 1); break;
        case IDM_SIZE3: set_canvas(480, 320, 1); break;
        case IDM_EDITCOL: { COLORREF c = bgmode ? bg : fg; if (PickColor(h, &c)) { if (bgmode) bg = c; else fg = c; InvalidateRect(h, 0, FALSE); } break; }
        case IDM_SWAPCOL: { COLORREF t = fg; fg = bg; bg = t; InvalidateRect(h, 0, FALSE); break; }
        case IDM_ABOUT: MessageBox(h, "Paint for Neptune 0.3.4\nTool icons from the ReactOS Paint.", "About Paint", MB_OK); break;
        }
        return 0;
    return 0;
}
static LRESULT FAR PASCAL PtProc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_CREATE: {
        hmain = h;
        set_canvas(cw, ch, 0);
        return 0;
    }
    case WM_SIZE: clamp_view(); bars(); InvalidateRect(h, 0, TRUE); return 0;
    case WM_VSCROLL: case WM_HSCROLL: {
        int code = LOWORD(w), v = msg == WM_VSCROLL ? vy : vx, page, lim;
        RECT r;
        view_rect(&r);
        page = (msg == WM_VSCROLL ? r.bottom - r.top : r.right - r.left) / zm;
        lim = (msg == WM_VSCROLL ? CH : CW) - page;
        if (code == SB_LINEUP) v -= 10; else if (code == SB_LINEDOWN) v += 10;
        else if (code == SB_PAGEUP) v -= page - 10; else if (code == SB_PAGEDOWN) v += page - 10;
        else if (code == SB_THUMBTRACK || code == SB_THUMBPOSITION) v = (int)((unsigned)w >> 16);
        if (v > lim) v = lim;
        if (v < 0) v = 0;
        if (msg == WM_VSCROLL) vy = v; else vx = v;
        bars();
        redraw_view();
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: return on_paint(h, msg, w, l);
    case WM_TIMER:
        if (drawing && tool == T_AIR) spray(lx, ly);
        return 0;
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: return on_down(h, msg, w, l);
    case WM_MOUSEMOVE: return on_move(h, msg, w, l);
    case WM_LBUTTONUP: case WM_RBUTTONUP: return on_up(h, msg, w, l);
    case WM_CLOSE:
        if (save_changes()) DestroyWindow(h);
        return 0;
    case WM_COMMAND: return on_command(h, msg, w, l);
    case WM_DESTROY:
        freedc(&cur, &bcur); freedc(&snap, &bsnap); freedc(&base, &bbase); freedc(&fdc, &bf); freedc(&clip, &bclip);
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
    hmain = CreateWindow("NeptunePaint", "untitled - Paint", WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                         0, LoadMenu(inst, MAKEINTRESOURCE(IDR_MAIN)), inst, 0);
    if (!hmain) return 1;
    ShowWindow(hmain, show_);
    UpdateWindow(hmain);
    sync_menu();
    bars();
    if (cmd && cmd[0]) { while (*cmd == ' ') cmd++; if (cmd[0]) load(cmd); }
    while (GetMessage(&m, 0, 0, 0)) { TranslateMessage(&m); DispatchMessage(&m); }
    return (int)m.wParam;
}
