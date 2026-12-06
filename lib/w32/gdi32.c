/* gdi32: thin wrappers over the GDI services of win32k.sys, plus the pieces that are pure
 * client code (rectangles, DrawText, text extents). */
#include "w32.h"

HGDIOBJ GetStockObject(int i) { return (HGDIOBJ)CALL1(W32_GetStockObject, i); }
HPEN CreatePen(int style, int width, COLORREF c) { return (HPEN)CALL3(W32_CreatePen, style, width, c); }
HBRUSH CreateSolidBrush(COLORREF c) { return (HBRUSH)CALL2(W32_CreateSolidBrush, c, 0xFFFFFFFFu); }
HBRUSH CreateHatchBrush(int style, COLORREF c) { return (HBRUSH)CALL2(W32_CreateSolidBrush, c, style); }
HBRUSH CreatePatternBrush(HBITMAP b) { return (HBRUSH)CALL1(W32_CreatePatternBrush, b); }
HFONT CreateFont(int h, int w, int esc, int orient, int weight, DWORD it, DWORD ul, DWORD so, DWORD cs, DWORD op, DWORD cp, DWORD q, DWORD pitch, LPCSTR face)
{
    return (HFONT)CALL2(W32_CreateFont, h, weight);
}
HFONT CreateFontIndirect(const LOGFONT *f) { return (HFONT)CALL2(W32_CreateFont, f->lfHeight, f->lfWeight); }
HBITMAP CreateCompatibleBitmap(HDC dc, int w, int h) { return (HBITMAP)CALL2(W32_CreateCompatibleBitmap, w, h); }
HBITMAP CreateBitmap(int w, int h, UINT planes, UINT bpp, const void *bits) { return (HBITMAP)CALL3(W32_CreateBitmap, w, h, bits); }
HRGN CreateRectRgn(int l, int t, int r, int b) { return (HRGN)CALL4(W32_CreateRectRgn, l, t, r, b); }
BOOL DeleteObject(HGDIOBJ o) { return (BOOL)CALL1(W32_DeleteObject, o); }
HGDIOBJ SelectObject(HDC dc, HGDIOBJ o) { return (HGDIOBJ)CALL2(W32_SelectObject, dc, o); }
HDC CreateCompatibleDC(HDC dc) { return (HDC)CALL1(W32_CreateCompatibleDC, dc); }
BOOL DeleteDC(HDC dc) { return (BOOL)CALL1(W32_DeleteDC, dc); }
COLORREF SetBkColor(HDC dc, COLORREF c) { return (COLORREF)CALL2(W32_SetBkColor, dc, c); }
COLORREF SetTextColor(HDC dc, COLORREF c) { return (COLORREF)CALL2(W32_SetTextColor, dc, c); }
int SetBkMode(HDC dc, int m) { return (int)CALL2(W32_SetBkMode, dc, m); }
int SetROP2(HDC dc, int r) { return (int)CALL2(W32_SetROP2, dc, r); }
UINT SetTextAlign(HDC dc, UINT a) { return (UINT)CALL2(W32_SetTextAlign, dc, a); }
DWORD MoveTo(HDC dc, int x, int y) { return (DWORD)CALL3(W32_MoveTo, dc, x, y); }
BOOL MoveToEx(HDC dc, int x, int y, POINT *old)
{
    DWORD o = (DWORD)CALL3(W32_MoveTo, dc, x, y);
    if (old) { old->x = (short)(o & 0xFFFF); old->y = (short)(o >> 16); }
    return TRUE;
}
BOOL LineTo(HDC dc, int x, int y) { return (BOOL)CALL3(W32_LineTo, dc, x, y); }
BOOL Rectangle(HDC dc, int l, int t, int r, int b) { return (BOOL)CALL5(W32_Rectangle, dc, l, t, r, b); }
BOOL RoundRect(HDC dc, int l, int t, int r, int b, int w, int h) { return (BOOL)CALL5(W32_RoundRect, dc, l, t, r, b); }
BOOL Ellipse(HDC dc, int l, int t, int r, int b) { return (BOOL)CALL5(W32_Ellipse, dc, l, t, r, b); }
BOOL Polyline(HDC dc, const POINT *p, int n)
{
    W32_POINT pts[32];
    int i;
    if (n > 32) n = 32;
    for (i = 0; i < n; i++) { pts[i].x = p[i].x; pts[i].y = p[i].y; }
    return (BOOL)CALL3(W32_Polyline, dc, pts, n);
}
BOOL Polygon(HDC dc, const POINT *p, int n)
{
    W32_POINT pts[32];
    int i;
    if (n > 32) n = 32;
    for (i = 0; i < n; i++) { pts[i].x = p[i].x; pts[i].y = p[i].y; }
    return (BOOL)CALL3(W32_Polygon, dc, pts, n);
}
COLORREF SetPixel(HDC dc, int x, int y, COLORREF c) { return (COLORREF)CALL4(W32_SetPixel, dc, x, y, c); }
COLORREF GetPixel(HDC dc, int x, int y) { return (COLORREF)CALL3(W32_GetPixel, dc, x, y); }
BOOL PatBlt(HDC dc, int x, int y, int w, int h, DWORD rop) { return (BOOL)CALL6(W32_PatBlt, dc, x, y, w, h, rop); }
BOOL BitBlt(HDC dst, int x, int y, int w, int h, HDC src, int sx, int sy, DWORD rop)
{
    unsigned blk[9];
    blk[0] = dst; blk[1] = x; blk[2] = y; blk[3] = w; blk[4] = h; blk[5] = src; blk[6] = sx; blk[7] = sy; blk[8] = rop;
    return (BOOL)CALL1(W32_BitBlt, blk);
}
BOOL StretchBlt(HDC dst, int x, int y, int w, int h, HDC src, int sx, int sy, int sw, int sh, DWORD rop)
{
    unsigned blk[11];
    blk[0] = dst; blk[1] = x; blk[2] = y; blk[3] = w; blk[4] = h; blk[5] = src; blk[6] = sx; blk[7] = sy; blk[8] = sw; blk[9] = sh; blk[10] = rop;
    return (BOOL)CALL1(W32_StretchBlt, blk);
}
int FillRect(HDC dc, const RECT *r, HBRUSH b) { return (int)CALL3(W32_FillRect, dc, r, b); }
int FrameRect(HDC dc, const RECT *r, HBRUSH b) { return (int)CALL3(W32_FrameRect, dc, r, b); }
BOOL InvertRect(HDC dc, const RECT *r) { return (BOOL)CALL2(W32_InvertRect, dc, r); }
void DrawFocusRect(HDC dc, const RECT *r)
{
    HGDIOBJ old = SelectObject(dc, GetStockObject(NULL_BRUSH));
    int rop = SetROP2(dc, R2_XORPEN);
    HPEN pen = CreatePen(PS_DOT, 1, 0xFFFFFF), op;
    op = (HPEN)SelectObject(dc, pen);
    Rectangle(dc, r->left, r->top, r->right, r->bottom);
    SelectObject(dc, op);
    DeleteObject(pen);
    SetROP2(dc, rop);
    SelectObject(dc, old);
}
BOOL TextOut(HDC dc, int x, int y, LPCSTR s, int n) { return (BOOL)CALL5(W32_TextOut, dc, x, y, s, n); }
BOOL ExtTextOut(HDC dc, int x, int y, UINT opt, const RECT *r, LPCSTR s, UINT n, const int *dx)
{
    return (BOOL)w32_call(W32_ExtTextOut, dc, x, y, opt, (W32_ARG)r, (W32_ARG)s, n, 0);
}
BOOL GetTextMetrics(HDC dc, TEXTMETRIC *tm)
{
    W32_TEXTMETRIC t;
    int r = (int)CALL2(W32_GetTextMetrics, dc, &t);
    if (!r) return FALSE;
    tm->tmHeight = t.Height; tm->tmAscent = t.Ascent; tm->tmDescent = t.Descent;
    tm->tmInternalLeading = t.InternalLeading; tm->tmExternalLeading = t.ExternalLeading;
    tm->tmAveCharWidth = t.AveCharWidth; tm->tmMaxCharWidth = t.MaxCharWidth;
    return TRUE;
}
DWORD GetTextExtent(HDC dc, LPCSTR s, int n) { return (DWORD)CALL3(W32_GetTextExtent, dc, s, n); }
BOOL GetTextExtentPoint(HDC dc, LPCSTR s, int n, SIZE *sz)
{
    DWORD e = GetTextExtent(dc, s, n);
    sz->cx = (int)(e & 0xFFFF);
    sz->cy = (int)(e >> 16);
    return TRUE;
}
int SelectClipRgn(HDC dc, HRGN r) { return r ? (int)CALL2(W32_SelectObject, dc, r) : (int)CALL2(W32_SelectClipRect, dc, 0); }
int IntersectClipRect(HDC dc, int l, int t, int r, int b) { return (int)CALL5(W32_IntersectClipRect, dc, l, t, r, b); }
int ExcludeClipRect(HDC dc, int l, int t, int r, int b) { return (int)CALL5(W32_ExcludeClipRect, dc, l, t, r, b); }
int GetClipBox(HDC dc, RECT *r) { return (int)CALL2(W32_GetClipBox, dc, r); }
DWORD SetViewportOrg(HDC dc, int x, int y) { return (DWORD)CALL3(W32_SetViewportOrg, dc, x, y); }
BOOL SetViewportOrgEx(HDC dc, int x, int y, POINT *old)
{
    DWORD o = (DWORD)CALL1(W32_GetViewportOrg, dc);
    if (old) { old->x = (short)(o & 0xFFFF); old->y = (short)(o >> 16); }
    CALL3(W32_SetViewportOrg, dc, x, y);
    return TRUE;
}
int GetDeviceCaps(HDC dc, int i) { return (int)CALL2(W32_GetDeviceCaps, dc, i); }
int SaveDC(HDC dc) { return (int)CALL1(W32_SaveDC, dc); }
BOOL RestoreDC(HDC dc, int n) { return (BOOL)CALL2(W32_RestoreDC, dc, n); }
int GetObject(HGDIOBJ o, int n, void *buf) { return (int)CALL2(W32_GetObjectInfo, o, buf); }
DWORD GetCurrentPosition(HDC dc) { return (DWORD)CALL1(W32_GetCurrentPosition, dc); }

/* ---- rectangles ---- */
void SetRect(RECT *r, int l, int t, int rr, int b) { r->left = l; r->top = t; r->right = rr; r->bottom = b; }
BOOL PtInRect(const RECT *r, POINT p) { return p.x >= r->left && p.x < r->right && p.y >= r->top && p.y < r->bottom; }
BOOL IsRectEmpty(const RECT *r) { return r->right <= r->left || r->bottom <= r->top; }
void OffsetRect(RECT *r, int dx, int dy) { r->left += dx; r->right += dx; r->top += dy; r->bottom += dy; }
void InflateRect(RECT *r, int dx, int dy) { r->left -= dx; r->right += dx; r->top -= dy; r->bottom += dy; }
BOOL EqualRect(const RECT *a, const RECT *b) { return a->left == b->left && a->top == b->top && a->right == b->right && a->bottom == b->bottom; }
void CopyRect(RECT *d, const RECT *s) { *d = *s; }
BOOL IntersectRect(RECT *d, const RECT *a, const RECT *b)
{
    d->left = a->left > b->left ? a->left : b->left;
    d->top = a->top > b->top ? a->top : b->top;
    d->right = a->right < b->right ? a->right : b->right;
    d->bottom = a->bottom < b->bottom ? a->bottom : b->bottom;
    if (d->right <= d->left || d->bottom <= d->top) { d->left = d->top = d->right = d->bottom = 0; return FALSE; }
    return TRUE;
}
BOOL UnionRect(RECT *d, const RECT *a, const RECT *b)
{
    if (IsRectEmpty(a)) { *d = *b; return !IsRectEmpty(b); }
    if (IsRectEmpty(b)) { *d = *a; return TRUE; }
    d->left = a->left < b->left ? a->left : b->left;
    d->top = a->top < b->top ? a->top : b->top;
    d->right = a->right > b->right ? a->right : b->right;
    d->bottom = a->bottom > b->bottom ? a->bottom : b->bottom;
    return TRUE;
}

/* ---- DrawText: left/center/right, top/vcenter, optional word wrap, '\n' breaks, &-mnemonics ---- */
#define DT_MAX 256
int DrawText(HDC dc, LPCSTR s0, int n, RECT *r, UINT flags)
{
    TEXTMETRIC tm;
    int cw[256], line_h, width = r->right - r->left, y, nlines = 0, i, j, start, total_w = 0, ul = -1;
    int starts[32], lens[32], widths[32];
    char buf[DT_MAX + 1];
    const char *s = buf;
    GetTextMetrics(dc, &tm);
    CALL2(W32_GetCharWidths, dc, cw);
    line_h = tm.tmHeight;
    if (n < 0) { n = 0; while (s0[n]) n++; }
    if (n > DT_MAX) n = DT_MAX;
    /* strip the & prefixes (&& is a literal &), remembering the first underlined character */
    j = 0;
    for (i = 0; i < n; i++) {
        if (s0[i] == '&' && !(flags & DT_NOPREFIX) && i + 1 < n) {
            i++;
            if (s0[i] != '&' && ul < 0) ul = j;
        }
        buf[j++] = s0[i];
    }
    n = j;
    buf[n] = 0;
    /* break into lines */
    start = 0;
    {
        int w = 0, lastsp = -1, wsp = 0;
        for (i = 0; i <= n && nlines < 32; i++) {
            int brk = (i == n || s[i] == '\n');
            if (!brk && s[i] == ' ') { lastsp = i; wsp = w; }
            if (!brk && (flags & DT_WORDBREAK) && !(flags & DT_SINGLELINE) && width > 0 && w + cw[(unsigned char)s[i]] > width && i > start) {
                int e = lastsp > start ? lastsp : i, nx = lastsp > start ? lastsp + 1 : i;
                starts[nlines] = start; lens[nlines] = e - start; widths[nlines] = lastsp > start ? wsp : w;
                nlines++;
                start = nx; i = nx - 1; w = 0; lastsp = -1; wsp = 0;
                continue;
            }
            if (brk) {
                int e = i;
                if (e > start && s[e - 1] == '\r') e--;
                starts[nlines] = start; lens[nlines] = e - start; widths[nlines] = w;
                nlines++;
                start = i + 1; w = 0; lastsp = -1; wsp = 0;
                if (flags & DT_SINGLELINE) break;
                continue;
            }
            w += cw[(unsigned char)s[i]];
        }
    }
    if (nlines == 0) { starts[0] = 0; lens[0] = 0; widths[0] = 0; nlines = 1; }
    for (i = 0; i < nlines; i++) if (widths[i] > total_w) total_w = widths[i];
    if (flags & DT_CALCRECT) {
        r->right = r->left + total_w;
        r->bottom = r->top + nlines * line_h;
        return nlines * line_h;
    }
    y = r->top;
    if (flags & DT_VCENTER) y = r->top + (r->bottom - r->top - nlines * line_h) / 2;
    else if (flags & DT_BOTTOM) y = r->bottom - nlines * line_h;
    for (i = 0; i < nlines; i++) {
        int w = widths[i], x = r->left;
        if (flags & DT_CENTER) x = r->left + (width - w) / 2;
        else if (flags & DT_RIGHT) x = r->right - w;
        TextOut(dc, x, y, s + starts[i], lens[i]);
        if (ul >= starts[i] && ul < starts[i] + lens[i]) {        /* the mnemonic underline */
            RECT u;
            COLORREF c = SetTextColor(dc, 0);
            HBRUSH b;
            SetTextColor(dc, c);
            u.left = x;
            for (j = starts[i]; j < ul; j++) u.left += cw[(unsigned char)s[j]];
            u.right = u.left + cw[(unsigned char)s[ul]];
            u.top = y + tm.tmAscent + 1; u.bottom = u.top + 1;
            b = CreateSolidBrush(c);
            FillRect(dc, &u, b);
            DeleteObject(b);
        }
        y += line_h;
    }
    return nlines * line_h;
}

/* ------------------------------------------------------------------ misc */
void LineDDA(int x0, int y0, int x1, int y1, LINEDDAPROC proc, LPARAM data)
{
    int dx = x1 - x0, dy = y1 - y0, sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1, err, i, n;
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    n = dx > dy ? dx : dy;
    err = 0;
    {
        int x = x0, y = y0;
        for (i = 0; i <= n; i++) {
            proc(x, y, (LPSTR)data);
            if (dx >= dy) { x += sx; err += dy; if (2 * err >= dx) { y += sy; err -= dx; } }
            else { y += sy; err += dx; if (2 * err >= dy) { x += sx; err -= dy; } }
        }
    }
}
