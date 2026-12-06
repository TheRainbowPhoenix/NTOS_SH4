/* win32k: the GDI engine.  Objects (pens, brushes, fonts, bitmaps, regions), device contexts and
 * the drawing primitives, on 16-bit RGB565 surfaces: the screen (the boot video frame buffer)
 * and memory bitmaps.  Included by drivers/win32k.c (one object, like every driver).
 *
 * Coordinates are device coordinates plus the DC's viewport origin (MM_TEXT only). Clipping is
 * a list of rectangles (a "region" is at most RGN_MAX rectangles; when an operation would
 * produce more, the region collapses to its bounding box). */
#include "w32.h"

/* ------------------------------------------------------------------ regions */
static void rgn_set(Rgn *r, int l, int t, int rr, int b)
{
    r->n = 0;
    if (rr > l && b > t) {
        r->r[0] = (W32_RECT){ l, t, rr, b };
        r->n = 1;
    }
}
static int rect_empty(const W32_RECT *a) { return a->right <= a->left || a->bottom <= a->top; }
static int rect_intersect(W32_RECT *d, const W32_RECT *a, const W32_RECT *b)
{
    d->left = a->left > b->left ? a->left : b->left;
    d->top = a->top > b->top ? a->top : b->top;
    d->right = a->right < b->right ? a->right : b->right;
    d->bottom = a->bottom < b->bottom ? a->bottom : b->bottom;
    return !rect_empty(d);
}
static void rect_union(W32_RECT *d, const W32_RECT *a, const W32_RECT *b)
{
    if (rect_empty(a)) { *d = *b; return; }
    if (rect_empty(b)) { *d = *a; return; }
    d->left = a->left < b->left ? a->left : b->left;
    d->top = a->top < b->top ? a->top : b->top;
    d->right = a->right > b->right ? a->right : b->right;
    d->bottom = a->bottom > b->bottom ? a->bottom : b->bottom;
}
static void rgn_bounds(const Rgn *r, W32_RECT *out)
{
    *out = (W32_RECT){ 0, 0, 0, 0 };
    for (int i = 0; i < r->n; i++) rect_union(out, out, &r->r[i]);
}
static void rgn_intersect_rect(Rgn *r, const W32_RECT *c)
{
    int n = 0;
    for (int i = 0; i < r->n; i++) {
        W32_RECT t;
        if (rect_intersect(&t, &r->r[i], c)) r->r[n++] = t;
    }
    r->n = n;
}
static void rgn_subtract_rect(Rgn *r, const W32_RECT *c)
{
    Rgn out;
    out.n = 0;
    for (int i = 0; i < r->n; i++) {
        W32_RECT a = r->r[i], t;
        if (!rect_intersect(&t, &a, c)) {
            if (out.n < RGN_MAX) out.r[out.n++] = a;
            continue;
        }
        W32_RECT piece[4];
        int np = 0;
        if (t.top > a.top) piece[np++] = (W32_RECT){ a.left, a.top, a.right, t.top };
        if (t.bottom < a.bottom) piece[np++] = (W32_RECT){ a.left, t.bottom, a.right, a.bottom };
        if (t.left > a.left) piece[np++] = (W32_RECT){ a.left, t.top, t.left, t.bottom };
        if (t.right < a.right) piece[np++] = (W32_RECT){ t.right, t.top, a.right, t.bottom };
        for (int k = 0; k < np; k++) {
            if (out.n < RGN_MAX) out.r[out.n++] = piece[k];
            else { /* overflow: fall back to the bounding box of what is left */
                W32_RECT b;
                rgn_bounds(r, &b);
                rgn_set(r, b.left, b.top, b.right, b.bottom);
                return;
            }
        }
    }
    *r = out;
}
static void rgn_intersect(Rgn *r, const Rgn *o)
{
    Rgn out;
    out.n = 0;
    for (int i = 0; i < r->n; i++)
        for (int j = 0; j < o->n; j++) {
            W32_RECT t;
            if (rect_intersect(&t, &r->r[i], &o->r[j])) {
                if (out.n < RGN_MAX) out.r[out.n++] = t;
                else { W32_RECT b; rgn_bounds(r, &b); rgn_intersect_rect(r, &b); return; }
            }
        }
    *r = out;
}

/* ------------------------------------------------------------------ objects */
GdiObj gdi[MAX_GDI];
static DC dcs[MAX_DC];
static Bitmap bitmaps[MAX_BMP];

static HND obj_alloc(int type)
{
    for (int i = 0; i < MAX_GDI; i++)
        if (!gdi[i].used) {
            memset(&gdi[i], 0, sizeof gdi[i]);
            gdi[i].used = 1;
            gdi[i].type = (UCHAR)type;
            gdi[i].tid = PsGetCurrentThreadId();
            return (HND)(type << 16 | (i + 1));
        }
    return 0;
}
static GdiObj *obj_get(HND h, int type)
{
    unsigned i = (h & 0xFFFF);
    if (!i || i > MAX_GDI || (int)(h >> 16) != type) return 0;
    GdiObj *o = &gdi[i - 1];
    return o->used && o->type == type ? o : 0;
}
static GdiObj *obj_any(HND h)
{
    unsigned i = (h & 0xFFFF);
    if (!i || i > MAX_GDI) return 0;
    GdiObj *o = &gdi[i - 1];
    return o->used && (int)(h >> 16) == o->type ? o : 0;
}
#define RGB565(c) ((USHORT)((((c) & 0xFF) >> 3) << 11 | ((((c) >> 8) & 0xFF) >> 2) << 5 | (((c) >> 16) & 0xFF) >> 3))
static COLORREF from565(USHORT p)
{
    unsigned r = (p >> 11) & 31, g = (p >> 5) & 63, b = p & 31;
    return (r << 3 | r >> 2) | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2) << 16;
}

static HND stock[24];
static void gdi_init_stock(void)
{
    static const COLORREF gray[5] = { 0xFFFFFF, 0xC0C0C0, 0x808080, 0x404040, 0x000000 };
    for (int i = 0; i < 5; i++) {
        stock[i] = obj_alloc(GT_BRUSH);
        GdiObj *o = obj_get(stock[i], GT_BRUSH);
        o->u.brush.color = gray[i];
        o->u.brush.hatch = -1;                 /* solid: 0 would be a horizontal hatch */
        o->stock = 1;
    }
    stock[NULL_BRUSH] = obj_alloc(GT_BRUSH);
    obj_get(stock[NULL_BRUSH], GT_BRUSH)->u.brush.hatch = -1;
    obj_get(stock[NULL_BRUSH], GT_BRUSH)->u.brush.hollow = 1;
    obj_get(stock[NULL_BRUSH], GT_BRUSH)->stock = 1;
    static const COLORREF pens[2] = { 0xFFFFFF, 0 };
    for (int i = 0; i < 2; i++) {
        stock[WHITE_PEN + i] = obj_alloc(GT_PEN);
        GdiObj *o = obj_get(stock[WHITE_PEN + i], GT_PEN);
        o->u.pen.color = pens[i];
        o->u.pen.width = 1;
        o->stock = 1;
    }
    stock[NULL_PEN] = obj_alloc(GT_PEN);
    obj_get(stock[NULL_PEN], GT_PEN)->u.pen.style = PS_NULL;
    obj_get(stock[NULL_PEN], GT_PEN)->stock = 1;
    /* win: 0 console cell font, 1 System (VGASYS), 2 MS Sans Serif 8, 3 MS Sans Serif 10 */
    static const struct { int slot, size, scale, bold, win; } fonts[] = {
        { OEM_FIXED_FONT, 12, 1, 0, 0 }, { ANSI_FIXED_FONT, 12, 1, 0, 0 }, { ANSI_VAR_FONT, 12, 1, 0, 2 },
        { SYSTEM_FONT, 12, 1, 0, 1 }, { DEVICE_DEFAULT_FONT, 12, 1, 0, 1 }, { SYSTEM_FIXED_FONT, 12, 1, 0, 0 },
    };
    for (unsigned i = 0; i < sizeof fonts / sizeof fonts[0]; i++) {
        stock[fonts[i].slot] = obj_alloc(GT_FONT);
        GdiObj *o = obj_get(stock[fonts[i].slot], GT_FONT);
        o->u.font.size = fonts[i].size;
        o->u.font.scale = fonts[i].scale;
        o->u.font.bold = fonts[i].bold;
        o->u.font.win = fonts[i].win;
        o->stock = 1;
    }
}
static int w32_screen_w(void) { return HalGetBoard()->Width; }
static int work_h(void);        /* wm.c: the screen above the on-screen keyboard */
/* drawing stops at the top of the keyboard: its pixels belong to osk.sys */
static int w32_screen_h(void) { return work_h(); }

/* A thread ended (returned, crashed, was killed): the pens, brushes, fonts, bitmaps, regions and DCs it made go too.
 * The tables are small and shared by every program, so one program that dies with objects open would end drawing for all. */
static void free_bitmap(int idx);
static void gdi_release_thread(unsigned tid)
{
    for (int i = 0; i < MAX_DC; i++)
        if (dcs[i].used && dcs[i].tid == tid) {
            if (dcs[i].own_bmp) { GdiObj *o = obj_get(dcs[i].own_bmp, GT_BITMAP); if (o) { free_bitmap(o->u.bmp.index); o->used = 0; } }
            dcs[i].used = 0;
        }
    for (int i = 0; i < MAX_GDI; i++) {
        GdiObj *o = &gdi[i];
        if (!o->used || o->stock || o->tid != tid) continue;
        if (o->type == GT_BITMAP) free_bitmap(o->u.bmp.index);
        if (o->type == GT_RGN && o->u.rgn) ExFreePool(o->u.rgn);
        o->used = 0;
    }
}

/* ------------------------------------------------------------------ DCs */
static HND dc_alloc(void)
{
    for (int i = 0; i < MAX_DC; i++)
        if (!dcs[i].used) {
            DC *d = &dcs[i];
            memset(d, 0, sizeof *d);
            d->used = 1;
            d->tid = PsGetCurrentThreadId();
            d->pen = stock[BLACK_PEN];
            d->brush = stock[WHITE_BRUSH];
            d->font = stock[SYSTEM_FONT];
            d->bk = 0xFFFFFF;
            d->text = 0;
            d->bkmode = OPAQUE;
            d->rop2 = R2_COPYPEN;
            return (HND)(GT_DC << 16 | (i + 1));
        }
    return 0;
}
static DC *dc_get(HND h)
{
    unsigned i = h & 0xFFFF;
    if ((int)(h >> 16) != GT_DC || !i || i > MAX_DC || !dcs[i - 1].used) return 0;
    return &dcs[i - 1];
}
/* the effective clip: system (visible) region ∩ application clip */
static void dc_reclip(DC *d)
{
    d->clip = d->sys;
    if (d->has_app) rgn_intersect(&d->clip, &d->app);
    W32_RECT surf = { 0, 0, d->sw, d->sh };
    rgn_intersect_rect(&d->clip, &surf);
}
static void dc_attach_screen(DC *d)
{
    d->bits = InbvFrameBuffer();
    d->sw = d->stride = w32_screen_w();
    d->sh = w32_screen_h();
}

/* dirty rows of the screen, flushed once per service call */
/* The screen is presented from one dirty rectangle, and only when the program has gone idle (it waits for a
 * message) or has been drawing for a while: a panel transfer costs far more than the drawing. */
static int dirty_l = 0x7FFFFFFF, dirty_t = 0x7FFFFFFF, dirty_r = -1, dirty_b = -1;
static unsigned dirty_since;
static void mark_dirty_x(DC *d, int x0, int x1, int y0, int y1)
{
    if (!d->screen) return;
    if (dirty_r < 0) dirty_since = KeQueryTickCount();
    if (x0 < dirty_l) dirty_l = x0;
    if (x1 > dirty_r) dirty_r = x1;
    if (y0 < dirty_t) dirty_t = y0;
    if (y1 > dirty_b) dirty_b = y1;
}
#define mark_dirty(d, y0, y1) mark_dirty_x(d, 0, w32_screen_w(), y0, y1)
static void flush_dirty(void)
{
    if (dirty_r >= 0) InbvFlushRect(dirty_l, dirty_t, dirty_r, dirty_b);
    dirty_l = dirty_t = 0x7FFFFFFF;
    dirty_r = dirty_b = -1;
}
/* called after every service: present only if the dirty region has been waiting a while */
static void flush_if_old(void)
{
    if (dirty_r >= 0 && KeQueryTickCount() - dirty_since >= 8) flush_dirty();
}

/* ------------------------------------------------------------------ pixels and spans */
static USHORT rop2_apply(int rop2, USHORT dst, USHORT src)
{
    switch (rop2) {
    case R2_BLACK: return 0;
    case R2_WHITE: return 0xFFFF;
    case R2_NOT: return (USHORT)~dst;
    case R2_XORPEN: return (USHORT)(dst ^ src);
    default: return src;
    }
}
static void put_clipped(DC *d, int x, int y, USHORT c, int rop2)
{
    for (int i = 0; i < d->clip.n; i++) {
        const W32_RECT *r = &d->clip.r[i];
        if (x >= r->left && x < r->right && y >= r->top && y < r->bottom) {
            USHORT *p = d->bits + y * d->stride + x;
            *p = rop2 == R2_COPYPEN ? c : rop2_apply(rop2, *p, c);
            mark_dirty_x(d, x, x + 1, y, y + 1);
            return;
        }
    }
}
static void fill_clipped(DC *d, const W32_RECT *area, USHORT c, int rop2)
{
    for (int i = 0; i < d->clip.n; i++) {
        W32_RECT t;
        if (!rect_intersect(&t, area, &d->clip.r[i])) continue;
        for (int y = t.top; y < t.bottom; y++) {
            USHORT *p = d->bits + y * d->stride + t.left;
            if (rop2 == R2_COPYPEN) for (int x = t.left; x < t.right; x++) *p++ = c;
            else for (int x = t.left; x < t.right; x++, p++) *p = rop2_apply(rop2, *p, c);
        }
        mark_dirty_x(d, t.left, t.right, t.top, t.bottom);
    }
}
static void to_device(DC *d, W32_RECT *r)
{
    r->left += d->vx; r->right += d->vx; r->top += d->vy; r->bottom += d->vy;
}

/* brush colour at a device point; returns 0 for "not painted" (hatch gaps, hollow) */
static int brush_pixel(const GdiObj *b, int x, int y, USHORT *out)
{
    if (b->u.brush.hollow) return 0;
    USHORT c = RGB565(b->u.brush.color);
    if (b->u.brush.pattern) {
        const Bitmap *bm = &bitmaps[b->u.brush.pattern - 1];
        *out = bm->bits[(y % bm->h) * bm->w + (x % bm->w)];
        return 1;
    }
    if (b->u.brush.hatch >= 0) {
        int on = 0;
        switch (b->u.brush.hatch) {
        case 0: on = (y & 3) == 0; break;                 /* HS_HORIZONTAL */
        case 1: on = (x & 3) == 0; break;                 /* HS_VERTICAL */
        case 2: on = ((x - y) & 3) == 0; break;           /* HS_FDIAGONAL */
        case 3: on = ((x + y) & 3) == 0; break;           /* HS_BDIAGONAL */
        case 4: on = (x & 3) == 0 || (y & 3) == 0; break; /* HS_CROSS */
        default: on = ((x - y) & 3) == 0 || ((x + y) & 3) == 0; break;
        }
        if (!on) return 0;
    }
    *out = c;
    return 1;
}
static void fill_brush(DC *d, const W32_RECT *area, const GdiObj *b, int rop2)
{
    if (!b || b->u.brush.hollow) return;
    if (!b->u.brush.pattern && b->u.brush.hatch < 0) {
        fill_clipped(d, area, RGB565(b->u.brush.color), rop2);
        return;
    }
    for (int i = 0; i < d->clip.n; i++) {
        W32_RECT t;
        if (!rect_intersect(&t, area, &d->clip.r[i])) continue;
        for (int y = t.top; y < t.bottom; y++)
            for (int x = t.left; x < t.right; x++) {
                USHORT c;
                if (brush_pixel(b, x - d->vx, y - d->vy, &c)) {
                    USHORT *p = d->bits + y * d->stride + x;
                    *p = rop2_apply(rop2, *p, c);
                }
            }
        mark_dirty(d, t.top, t.bottom);
    }
}

/* ------------------------------------------------------------------ lines, boxes, ellipses */
static void pen_dot(DC *d, const GdiObj *pen, int x, int y, USHORT c)
{
    int w = pen->u.pen.width > 0 ? pen->u.pen.width : 1;
    if (w == 1) { put_clipped(d, x, y, c, d->rop2); return; }
    W32_RECT r = { x - w / 2, y - w / 2, x - w / 2 + w, y - w / 2 + w };
    fill_clipped(d, &r, c, d->rop2);
}
static void line_device(DC *d, int x0, int y0, int x1, int y1)
{
    const GdiObj *pen = obj_get(d->pen, GT_PEN);
    if (!pen || pen->u.pen.style == PS_NULL) return;
    USHORT c = RGB565(pen->u.pen.color);
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;     /* -|dy| */
    int err = dx + dy, n = 0;
    for (;;) {
        int on = 1;
        if (pen->u.pen.style == PS_DASH) on = (n / 6) % 2 == 0;
        else if (pen->u.pen.style == PS_DOT) on = (n & 1) == 0;
        if (on) pen_dot(d, pen, x0, y0, c);
        n++;
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}
static void gdi_lineto(DC *d, int x, int y)
{
    line_device(d, d->curx + d->vx, d->cury + d->vy, x + d->vx, y + d->vy);
    d->curx = x;
    d->cury = y;
}
static void frame_rect_pen(DC *d, W32_RECT r) /* r: device, right/bottom exclusive */
{
    const GdiObj *pen = obj_get(d->pen, GT_PEN);
    if (!pen || pen->u.pen.style == PS_NULL) return;
    int x0 = r.left, y0 = r.top, x1 = r.right - 1, y1 = r.bottom - 1;
    line_device(d, x0, y0, x1, y0);
    line_device(d, x1, y0, x1, y1);
    line_device(d, x1, y1, x0, y1);
    line_device(d, x0, y1, x0, y0);
}
static void gdi_rectangle(DC *d, int l, int t, int r, int b)
{
    W32_RECT dev = { l, t, r, b };
    to_device(d, &dev);
    const GdiObj *pen = obj_get(d->pen, GT_PEN);
    int pw = pen && pen->u.pen.style != PS_NULL ? 1 : 0;
    W32_RECT in = { dev.left + pw, dev.top + pw, dev.right - pw, dev.bottom - pw };
    fill_brush(d, &in, obj_get(d->brush, GT_BRUSH), R2_COPYPEN);
    frame_rect_pen(d, dev);
}
static unsigned isqrt(unsigned v)
{
    unsigned r = 0, bit = 1u << 30;
    while (bit > v) bit >>= 2;
    while (bit) {
        if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; }
        else r >>= 1;
        bit >>= 2;
    }
    return r;
}
static void gdi_ellipse(DC *d, int l, int t, int r, int b)
{
    W32_RECT dev = { l, t, r, b };
    to_device(d, &dev);
    int w = dev.right - dev.left, h = dev.bottom - dev.top;
    if (w < 2 || h < 2) return;
    const GdiObj *brush = obj_get(d->brush, GT_BRUSH);
    const GdiObj *pen = obj_get(d->pen, GT_PEN);
    USHORT pc = pen ? RGB565(pen->u.pen.color) : 0;
    int a2 = w, b2 = h;    /* semi-axes doubled: work with centre at half pixels */
    int prevx = -1;
    for (int j = 0; j < h; j++) {
        /* row centre relative to the middle, in half pixels */
        int dy = 2 * j + 1 - h;
        unsigned num = (unsigned)(b2 * b2 - dy * dy);
        /* half = a2 * sqrt(num) / b2, in 32 bits: sqrt(num << 8) is 16 * sqrt(num) */
        unsigned half = ((unsigned)a2 * isqrt(num << 8)) / ((unsigned)b2 << 4);
        int xl = dev.left + (w - (int)half) / 2, xr = dev.left + (w + (int)half + 1) / 2;
        if (xr <= xl) xr = xl + 1;
        W32_RECT row = { xl + 1, dev.top + j, xr - 1, dev.top + j + 1 };
        if (brush && !brush->u.brush.hollow) fill_brush(d, &row, brush, R2_COPYPEN);
        if (pen && pen->u.pen.style != PS_NULL) {
            /* outline: join this row's edge with the previous row's so steep parts stay closed */
            int from = prevx >= 0 ? prevx : xl, lo = xl < from ? xl : from, hi = xl < from ? from : xl;
            for (int x = lo; x <= hi; x++) put_clipped(d, x, dev.top + j, pc, d->rop2);
            from = prevx >= 0 ? (2 * dev.left + w - prevx - 1 + 0) : xr - 1;
            lo = xr - 1 < from ? xr - 1 : from;
            hi = xr - 1 < from ? from : xr - 1;
            for (int x = lo; x <= hi; x++) put_clipped(d, x, dev.top + j, pc, d->rop2);
        }
        prevx = xl;
    }
    if (pen && pen->u.pen.style != PS_NULL) { /* top and bottom caps */
        W32_RECT top = { dev.left + w / 2 - 1, dev.top, dev.left + w / 2 + 1, dev.top + 1 };
        W32_RECT bot = { dev.left + w / 2 - 1, dev.bottom - 1, dev.left + w / 2 + 1, dev.bottom };
        fill_clipped(d, &top, pc, d->rop2);
        fill_clipped(d, &bot, pc, d->rop2);
    }
}
static void gdi_polygon(DC *d, const W32_POINT *p, int n, int fill)
{
    if (n < 2 || n > 32) return;
    const GdiObj *brush = obj_get(d->brush, GT_BRUSH);
    if (fill && brush && !brush->u.brush.hollow && n >= 3) {
        int ymin = 100000, ymax = -100000;
        for (int i = 0; i < n; i++) {
            if (p[i].y < ymin) ymin = p[i].y;
            if (p[i].y > ymax) ymax = p[i].y;
        }
        for (int y = ymin; y <= ymax; y++) {
            int xs[32], k = 0;
            for (int i = 0; i < n; i++) {
                W32_POINT a = p[i], b = p[(i + 1) % n];
                if (a.y == b.y) continue;
                if (a.y > b.y) { W32_POINT t = a; a = b; b = t; }
                if (y >= a.y && y < b.y) xs[k++] = a.x + (b.x - a.x) * (y - a.y) / (b.y - a.y);
            }
            for (int i = 1; i < k; i++)           /* insertion sort */
                for (int j = i; j > 0 && xs[j] < xs[j - 1]; j--) { int t = xs[j]; xs[j] = xs[j - 1]; xs[j - 1] = t; }
            for (int i = 0; i + 1 < k; i += 2) {
                W32_RECT r = { xs[i] + d->vx, y + d->vy, xs[i + 1] + d->vx, y + d->vy + 1 };
                fill_brush(d, &r, brush, R2_COPYPEN);
            }
        }
    }
    for (int i = 0; i + 1 < n; i++) line_device(d, p[i].x + d->vx, p[i].y + d->vy, p[i + 1].x + d->vx, p[i + 1].y + d->vy);
    if (fill) line_device(d, p[n - 1].x + d->vx, p[n - 1].y + d->vy, p[0].x + d->vx, p[0].y + d->vy);
}

#include "winfont.h"
/* ------------------------------------------------------------------ blits */
static const unsigned char *glyph_of(int size, unsigned char c)
{
    return size == 8 ? confont8x8[c] : size == 10 ? confont8x10[c] : confont8x12[c];
}
static const WinFont *wfont(const GdiObj *f)
{
    switch (f->u.font.win) { case 1: return &wf_sys; case 2: return &wf_sans8; case 3: return &wf_sans10; default: return 0; }
}
static int wf_gw(const WinFont *wf, int bold, unsigned char c)
{
    if (c < wf->first || c > wf->last) c = wf->first + 1 > wf->last ? wf->first : '?';
    if (c < wf->first || c > wf->last) return 0;
    return wf->w[c - wf->first] + (bold ? 1 : 0);
}
static int font_cell_w(const GdiObj *f)
{
    const WinFont *wf = wfont(f);
    return wf ? wf_gw(wf, f->u.font.bold, 'x') : 8 * f->u.font.scale;
}
static int font_cell_h(const GdiObj *f)
{
    const WinFont *wf = wfont(f);
    return wf ? wf->h : f->u.font.size * f->u.font.scale;
}
static int text_width(const GdiObj *f, const char *s, int n)
{
    const WinFont *wf = wfont(f);
    if (!wf) return n * font_cell_w(f);
    int w = 0;
    for (int i = 0; i < n; i++) w += wf_gw(wf, f->u.font.bold, (unsigned char)s[i]);
    return w;
}

/* proportional glyphs: drawn straight into the surface, one clip rectangle at a time, one dirty mark per string */
static void textout_win(DC *d, const WinFont *wf, int bold, int x, int y, const char *s, int n, USHORT fg)
{
    int tw = 0;
    for (int k = 0; k < n; k++) tw += wf_gw(wf, bold, (unsigned char)s[k]);
    for (int ci = 0; ci < d->clip.n; ci++) {
        const W32_RECT *cr = &d->clip.r[ci];
        if (y + wf->h <= cr->top || y >= cr->bottom || x + tw <= cr->left || x >= cr->right) continue;
        int gx = x;
        for (int k = 0; k < n; k++) {
            unsigned char c = (unsigned char)s[k];
            if (c < wf->first || c > wf->last) c = '?';
            int gw = wf->w[c - wf->first], adv = gw + (bold ? 1 : 0);
            if (gx + adv > cr->left && gx < cr->right) {
                const unsigned char *g = wf->bits + wf->off[c - wf->first];
                int strips = (gw + 7) / 8;
                for (int j = 0; j < wf->h; j++) {
                    int py = y + j;
                    if (py < cr->top || py >= cr->bottom) continue;
                    USHORT *row = d->bits + py * d->stride;
                    for (int i = 0; i < gw; i++) {
                        if (!(g[j * strips + (i >> 3)] & (0x80 >> (i & 7)))) continue;
                        int px = gx + i;
                        if (px >= cr->left && px < cr->right) row[px] = fg;
                        if (bold && px + 1 >= cr->left && px + 1 < cr->right) row[px + 1] = fg;
                    }
                }
            }
            gx += adv;
            if (gx >= cr->right) break;
        }
    }
    mark_dirty_x(d, x, x + tw, y, y + wf->h);
}

static void gdi_textout(DC *d, int x, int y, const char *s, int n, const W32_RECT *opaque)
{
    const GdiObj *f = obj_get(d->font, GT_FONT);
    if (!f) return;
    const WinFont *wf = wfont(f);
    int cw = font_cell_w(f), ch = font_cell_h(f), sc = f->u.font.scale, size = f->u.font.size;
    int tw = text_width(f, s, n);
    if (d->align & 2) { if ((d->align & 6) == 6) x -= tw / 2; else x -= tw; }
    if (d->align & 8) y -= ch;
    x += d->vx;
    y += d->vy;
    USHORT fg = RGB565(d->text), bg = RGB565(d->bk);
    if (opaque) fill_clipped(d, opaque, bg, R2_COPYPEN);
    else if (d->bkmode == OPAQUE) {
        W32_RECT r = { x, y, x + tw, y + ch };
        fill_clipped(d, &r, bg, R2_COPYPEN);
    }
    if (wf) { textout_win(d, wf, f->u.font.bold, x, y, s, n, fg); return; }
    W32_RECT box;
    rgn_bounds(&d->clip, &box);
    for (int k = 0; k < n; k++) {
        int gx = x + k * cw;
        if (gx + cw <= box.left || gx >= box.right || y + ch <= box.top || y >= box.bottom) continue;
        const unsigned char *g = glyph_of(size, (unsigned char)s[k]);
        for (int j = 0; j < size * sc; j++) {
            unsigned bits = g[j / sc];
            for (int i = 0; i < cw; i++) {
                int on = (bits & (0x80 >> (i / sc))) != 0;
                if (!on && f->u.font.bold && i / sc > 0) on = (bits & (0x80 >> (i / sc - 1))) != 0 && (i % sc) == 0;
                if (on) put_clipped(d, gx + i, y + j, fg, R2_COPYPEN);
            }
        }
    }
}

static USHORT rop_combine(DWORD rop, USHORT dst, USHORT src, USHORT pat)
{
    switch (rop) {
    case SRCCOPY: return src;
    case SRCPAINT: return dst | src;
    case SRCAND: return dst & src;
    case SRCINVERT: return dst ^ src;
    case SRCERASE: return (USHORT)(~dst & src);
    case NOTSRCCOPY: return (USHORT)~src;
    case PATCOPY: return pat;
    case PATINVERT: return dst ^ pat;
    case DSTINVERT: return (USHORT)~dst;
    case BLACKNESS: return 0;
    case WHITENESS: return 0xFFFF;
    default: return src;
    }
}
static int rop_uses_src(DWORD rop)
{
    return !(rop == PATCOPY || rop == PATINVERT || rop == DSTINVERT || rop == BLACKNESS || rop == WHITENESS);
}
static void gdi_blt(DC *dst, int x, int y, int w, int h, DC *src, int sx, int sy, int sw, int sh, DWORD rop)
{
    if (w <= 0 || h <= 0) return;
    const GdiObj *brush = obj_get(dst->brush, GT_BRUSH);
    int uses_src = rop_uses_src(rop);
    if (uses_src && !src) return;
    x += dst->vx; y += dst->vy;
    if (src) { sx += src->vx; sy += src->vy; }
    int overlap = src && src->bits == dst->bits && sy < y;
    for (int jj = 0; jj < h; jj++) {
        int j = overlap ? h - 1 - jj : jj;
        int dy = y + j;
        int syy = uses_src ? sy + (sh == h ? j : j * sh / h) : 0;
        for (int ii = 0; ii < w; ii++) {
            int i = (src && src->bits == dst->bits && sx < x) ? w - 1 - ii : ii;
            int dx = x + i;
            int hit = 0;
            for (int k = 0; k < dst->clip.n; k++) {
                const W32_RECT *r = &dst->clip.r[k];
                if (dx >= r->left && dx < r->right && dy >= r->top && dy < r->bottom) { hit = 1; break; }
            }
            if (!hit) continue;
            USHORT s = 0, pat = 0;
            if (uses_src) {
                int sxx = sx + (sw == w ? i : i * sw / w);
                if (sxx < 0 || sxx >= src->sw || syy < 0 || syy >= src->sh) continue;
                s = src->bits[syy * src->stride + sxx];
            }
            if (rop == PATCOPY || rop == PATINVERT) {
                if (!brush || !brush_pixel(brush, dx - dst->vx, dy - dst->vy, &pat)) continue;
            }
            USHORT *p = dst->bits + dy * dst->stride + dx;
            *p = rop_combine(rop, *p, s, pat);
        }
    }
    mark_dirty(dst, y, y + h);
}

/* ------------------------------------------------------------------ the services */
static int new_bitmap(int w, int h, const USHORT *init)
{
    if (w <= 0 || h <= 0 || w > 1024 || h > 1024) return 0;
    for (int i = 0; i < MAX_BMP; i++)
        if (!bitmaps[i].used) {
            USHORT *bits = ExAllocatePoolWithTag((ULONG)w * h * 2, 0x6B32576E);
            if (!bits) return 0;
            if (init) memcpy(bits, init, (size_t)w * h * 2);
            else for (int k = 0; k < w * h; k++) bits[k] = 0xFFFF;
            bitmaps[i] = (Bitmap){ 1, w, h, bits };
            return i + 1;
        }
    return 0;
}
static void free_bitmap(int idx)
{
    if (idx > 0 && bitmaps[idx - 1].used) {
        ExFreePool(bitmaps[idx - 1].bits);
        bitmaps[idx - 1].used = 0;
    }
}
static void dc_select_bitmap(DC *d, HND hb)
{
    GdiObj *o = obj_get(hb, GT_BITMAP);
    if (!o) return;
    Bitmap *b = &bitmaps[o->u.bmp.index - 1];
    d->bmp = hb;
    d->bits = b->bits;
    d->sw = d->stride = b->w;
    d->sh = b->h;
    d->screen = 0;
    d->sys = (Rgn){ 1, { { 0, 0, b->w, b->h } } };
    dc_reclip(d);
}

static W32_RES gdi_service(unsigned svc, W32_ARG *a, int *handled)
{
    *handled = 1;
    switch (svc) {
    case W32_GetStockObject: return a[0] < 24 ? (int)stock[a[0]] : 0;
    case W32_CreatePen: {
        HND h = obj_alloc(GT_PEN);
        GdiObj *o = obj_get(h, GT_PEN);
        if (!o) return 0;
        o->u.pen.style = (int)a[0];
        o->u.pen.width = (int)a[1];
        o->u.pen.color = a[2];
        return (int)h;
    }
    case W32_CreateSolidBrush: {
        HND h = obj_alloc(GT_BRUSH);
        GdiObj *o = obj_get(h, GT_BRUSH);
        if (!o) return 0;
        o->u.brush.color = a[0];
        o->u.brush.hatch = a[1] == 0xFFFFFFFFu ? -1 : (int)a[1];
        return (int)h;
    }
    case W32_CreatePatternBrush: {
        GdiObj *b = obj_get(a[0], GT_BITMAP);
        if (!b) return 0;
        HND h = obj_alloc(GT_BRUSH);
        GdiObj *o = obj_get(h, GT_BRUSH);
        if (!o) return 0;
        o->u.brush.hatch = -1;
        o->u.brush.pattern = b->u.bmp.index;     /* shares the bitmap's bits; the bitmap must outlive it */
        return (int)h;
    }
    case W32_CreateFont: {                       /* a0 height, a1 weight */
        int hgt = (int)a[0] < 0 ? -(int)a[0] : (int)a[0];
        HND h = obj_alloc(GT_FONT);
        GdiObj *o = obj_get(h, GT_FONT);
        if (!o) return 0;
        o->u.font.scale = 1;
        o->u.font.size = 12;
        o->u.font.win = hgt && hgt <= 13 ? 2 : hgt ? 3 : 2;   /* MS Sans Serif 8 / 10 */
        o->u.font.bold = a[1] >= 600;
        return (int)h;
    }
    case W32_CreateCompatibleBitmap: {
        int idx = new_bitmap((int)a[0], (int)a[1], 0);
        if (!idx) return 0;
        HND h = obj_alloc(GT_BITMAP);
        GdiObj *o = obj_get(h, GT_BITMAP);
        if (!o) { free_bitmap(idx); return 0; }
        o->u.bmp.index = idx;
        return (int)h;
    }
    case W32_CreateBitmap: {                     /* a0 w, a1 h, a2 bits (RGB565 or 0) */
        int idx = new_bitmap((int)a[0], (int)a[1], (const USHORT *)a[2]);
        if (!idx) return 0;
        HND h = obj_alloc(GT_BITMAP);
        GdiObj *o = obj_get(h, GT_BITMAP);
        if (!o) { free_bitmap(idx); return 0; }
        o->u.bmp.index = idx;
        return (int)h;
    }
    case W32_CreateRectRgn: {
        HND h = obj_alloc(GT_RGN);
        GdiObj *o = obj_get(h, GT_RGN);
        if (!o) return 0;
        o->u.rgn = ExAllocatePoolWithTag(sizeof(Rgn), 0x6B32576E);
        if (!o->u.rgn) { o->used = 0; return 0; }
        rgn_set(o->u.rgn, (int)a[0], (int)a[1], (int)a[2], (int)a[3]);
        return (int)h;
    }
    case W32_DeleteObject: {
        GdiObj *o = obj_any(a[0]);
        if (!o || o->stock) return 0;
        if (o->type == GT_BITMAP) free_bitmap(o->u.bmp.index);
        if (o->type == GT_RGN) ExFreePool(o->u.rgn);
        o->used = 0;
        return 1;
    }
    case W32_SelectObject: {
        DC *d = dc_get(a[0]);
        GdiObj *o = obj_any(a[1]);
        if (!d || !o) return 0;
        HND old = 0;
        switch (o->type) {
        case GT_PEN: old = d->pen; d->pen = a[1]; break;
        case GT_BRUSH: old = d->brush; d->brush = a[1]; break;
        case GT_FONT: old = d->font; d->font = a[1]; break;
        case GT_BITMAP: if (d->screen) return 0; old = d->bmp; dc_select_bitmap(d, a[1]); break;
        case GT_RGN: {
            old = 1;
            d->app = *o->u.rgn;
            if (d->screen) for (int i = 0; i < d->app.n; i++) { d->app.r[i].left += d->ox; d->app.r[i].right += d->ox; d->app.r[i].top += d->oy; d->app.r[i].bottom += d->oy; }
            d->has_app = 1;
            dc_reclip(d);
            return o->u.rgn->n > 1 ? 3 : o->u.rgn->n ? 2 : 1;
        }
        }
        return (int)old;
    }
    case W32_CreateCompatibleDC: {
        HND h = dc_alloc();
        DC *d = dc_get(h);
        if (!d) return 0;
        int idx = new_bitmap(1, 1, 0);
        HND hb = obj_alloc(GT_BITMAP);
        GdiObj *o = obj_get(hb, GT_BITMAP);
        if (!idx || !o) { d->used = 0; return 0; }
        o->u.bmp.index = idx;
        d->own_bmp = hb;
        dc_select_bitmap(d, hb);
        return (int)h;
    }
    case W32_DeleteDC: {
        DC *d = dc_get(a[0]);
        if (!d || d->window) return 0;
        if (d->own_bmp) { GdiObj *o = obj_get(d->own_bmp, GT_BITMAP); if (o) { free_bitmap(o->u.bmp.index); o->used = 0; } }
        d->used = 0;
        return 1;
    }
    case W32_SetBkColor: { DC *d = dc_get(a[0]); if (!d) return 0; COLORREF o = d->bk; d->bk = a[1]; return (int)o; }
    case W32_SetTextColor: { DC *d = dc_get(a[0]); if (!d) return 0; COLORREF o = d->text; d->text = a[1]; return (int)o; }
    case W32_SetBkMode: { DC *d = dc_get(a[0]); if (!d) return 0; int o = d->bkmode; d->bkmode = (int)a[1]; return o; }
    case W32_SetROP2: { DC *d = dc_get(a[0]); if (!d) return 0; int o = d->rop2; d->rop2 = (int)a[1]; return o; }
    case W32_SetTextAlign: { DC *d = dc_get(a[0]); if (!d) return 0; int o = d->align; d->align = (int)a[1]; return o; }
    case W32_MoveTo: {
        DC *d = dc_get(a[0]);
        if (!d) return 0;
        int old = (d->curx & 0xFFFF) | d->cury << 16;
        d->curx = (int)a[1]; d->cury = (int)a[2];
        return old;
    }
    case W32_GetCurrentPosition: { DC *d = dc_get(a[0]); return d ? (d->curx & 0xFFFF) | d->cury << 16 : 0; }
    case W32_LineTo: { DC *d = dc_get(a[0]); if (!d) return 0; gdi_lineto(d, (int)a[1], (int)a[2]); return 1; }
    case W32_Rectangle: { DC *d = dc_get(a[0]); if (!d) return 0; gdi_rectangle(d, (int)a[1], (int)a[2], (int)a[3], (int)a[4]); return 1; }
    case W32_RoundRect: { DC *d = dc_get(a[0]); if (!d) return 0; gdi_rectangle(d, (int)a[1], (int)a[2], (int)a[3], (int)a[4]); return 1; }
    case W32_Ellipse: { DC *d = dc_get(a[0]); if (!d) return 0; gdi_ellipse(d, (int)a[1], (int)a[2], (int)a[3], (int)a[4]); return 1; }
    case W32_Polyline: { DC *d = dc_get(a[0]); if (!d) return 0; gdi_polygon(d, (const W32_POINT *)a[1], (int)a[2], 0); return 1; }
    case W32_Polygon: { DC *d = dc_get(a[0]); if (!d) return 0; gdi_polygon(d, (const W32_POINT *)a[1], (int)a[2], 1); return 1; }
    case W32_SetPixel: {
        DC *d = dc_get(a[0]);
        if (!d) return -1;
        put_clipped(d, (int)a[1] + d->vx, (int)a[2] + d->vy, RGB565(a[3]), R2_COPYPEN);
        return (int)a[3];
    }
    case W32_GetPixel: {
        DC *d = dc_get(a[0]);
        int x = (int)a[1] + d->vx, y = (int)a[2] + d->vy;
        if (!d) return -1;
        for (int i = 0; i < d->clip.n; i++) {
            const W32_RECT *r = &d->clip.r[i];
            if (x >= r->left && x < r->right && y >= r->top && y < r->bottom)
                return (int)from565(d->bits[y * d->stride + x]);
        }
        return -1;
    }
    case W32_PatBlt: {
        DC *d = dc_get(a[0]);
        if (!d) return 0;
        gdi_blt(d, (int)a[1], (int)a[2], (int)a[3], (int)a[4], 0, 0, 0, 0, 0, a[5]);
        return 1;
    }
    case W32_BitBlt: {                  /* a0: block {dst, x, y, w, h, src, sx, sy, rop} */
        const unsigned *p = (const unsigned *)a[0];
        DC *d = dc_get(p[0]), *s = dc_get(p[5]);
        if (!d) return 0;
        gdi_blt(d, (int)p[1], (int)p[2], (int)p[3], (int)p[4], s, (int)p[6], (int)p[7], (int)p[3], (int)p[4], p[8]);
        return 1;
    }
    case W32_StretchBlt: {              /* a[0] -> pointer to a W32_STRETCH block */
        const unsigned *p = (const unsigned *)a[0];
        DC *d = dc_get(p[0]), *s = dc_get(p[5]);
        if (!d) return 0;
        gdi_blt(d, (int)p[1], (int)p[2], (int)p[3], (int)p[4], s, (int)p[6], (int)p[7], (int)p[8], (int)p[9], p[10]);
        return 1;
    }
    case W32_FillRect: {
        DC *d = dc_get(a[0]);
        const W32_RECT *r = (const W32_RECT *)a[1];
        GdiObj *b = obj_get(a[2], GT_BRUSH);
        if (!d || !b) return 0;
        W32_RECT dev = *r;
        to_device(d, &dev);
        fill_brush(d, &dev, b, R2_COPYPEN);
        return 1;
    }
    case W32_FrameRect: {
        DC *d = dc_get(a[0]);
        const W32_RECT *r = (const W32_RECT *)a[1];
        GdiObj *b = obj_get(a[2], GT_BRUSH);
        if (!d || !b) return 0;
        W32_RECT dev = *r, e;
        to_device(d, &dev);
        e = (W32_RECT){ dev.left, dev.top, dev.right, dev.top + 1 };            fill_brush(d, &e, b, R2_COPYPEN);
        e = (W32_RECT){ dev.left, dev.bottom - 1, dev.right, dev.bottom };      fill_brush(d, &e, b, R2_COPYPEN);
        e = (W32_RECT){ dev.left, dev.top + 1, dev.left + 1, dev.bottom - 1 };  fill_brush(d, &e, b, R2_COPYPEN);
        e = (W32_RECT){ dev.right - 1, dev.top + 1, dev.right, dev.bottom - 1 }; fill_brush(d, &e, b, R2_COPYPEN);
        return 1;
    }
    case W32_InvertRect: {
        DC *d = dc_get(a[0]);
        const W32_RECT *r = (const W32_RECT *)a[1];
        if (!d) return 0;
        W32_RECT dev = *r;
        to_device(d, &dev);
        fill_clipped(d, &dev, 0xFFFF, R2_XORPEN);
        return 1;
    }
    case W32_TextOut: {                 /* dc, x, y, string, count */
        DC *d = dc_get(a[0]);
        if (!d) return 0;
        gdi_textout(d, (int)a[1], (int)a[2], (const char *)a[3], (int)a[4], 0);
        return 1;
    }
    case W32_ExtTextOut: {              /* dc, x, y, opt, rect*, string, count */
        DC *d = dc_get(a[0]);
        if (!d) return 0;
        W32_RECT r;
        const W32_RECT *op = 0;
        if (a[4] && (a[3] & ETO_OPAQUE)) { r = *(const W32_RECT *)a[4]; to_device(d, &r); op = &r; }
        W32_RECT saveclip[1];
        Rgn keep = d->clip;
        if (a[4] && (a[3] & ETO_CLIPPED)) {
            W32_RECT c = *(const W32_RECT *)a[4];
            to_device(d, &c);
            rgn_intersect_rect(&d->clip, &c);
        }
        (void)saveclip;
        gdi_textout(d, (int)a[1], (int)a[2], (const char *)a[5], (int)a[6], op);
        d->clip = keep;
        return 1;
    }
    case W32_DrawBits: {                 /* dc, x, y, w, h, bits565, key: copy a picture, skipping the colour key */
        DC *d = dc_get(a[0]);
        const USHORT *bits = (const USHORT *)a[5];
        int x = (int)a[1] + (d ? d->vx : 0), y = (int)a[2] + (d ? d->vy : 0), w = (int)a[3], h = (int)a[4];
        if (!d || !bits || w <= 0 || h <= 0 || w > 256 || h > 256) return 0;
        for (int ci = 0; ci < d->clip.n; ci++) {
            const W32_RECT *cr = &d->clip.r[ci];
            for (int j = 0; j < h; j++) {
                int py = y + j;
                if (py < cr->top || py >= cr->bottom) continue;
                for (int i = 0; i < w; i++) {
                    int px = x + i;
                    USHORT c = bits[j * w + i];
                    if (c != 0xF81F && px >= cr->left && px < cr->right) d->bits[py * d->stride + px] = c;
                }
            }
        }
        mark_dirty_x(d, x, x + w, y, y + h);
        return 1;
    }
    case W32_GetCharWidths: {            /* dc, int[256] out: the advance of every character in the DC's font */
        DC *d = dc_get(a[0]);
        int *out = (int *)a[1];
        const GdiObj *f = d ? obj_get(d->font, GT_FONT) : 0;
        if (!f || !out) return 0;
        const WinFont *wf = wfont(f);
        for (int c = 0; c < 256; c++) out[c] = wf ? wf_gw(wf, f->u.font.bold, (unsigned char)c) : font_cell_w(f);
        return 1;
    }
    case W32_GetTextMetrics: {
        DC *d = dc_get(a[0]);
        W32_TEXTMETRIC *tm = (W32_TEXTMETRIC *)a[1];
        const GdiObj *f = d ? obj_get(d->font, GT_FONT) : 0;
        if (!f) return 0;
        tm->Height = font_cell_h(f);
        tm->Ascent = wfont(f) ? wfont(f)->asc : tm->Height - f->u.font.scale * 2;
        tm->Descent = tm->Height - tm->Ascent;
        tm->InternalLeading = 0;
        tm->ExternalLeading = 0;
        tm->AveCharWidth = tm->MaxCharWidth = font_cell_w(f);
        if (wfont(f)) {
            const WinFont *wf = wfont(f);
            for (int c = wf->first; c <= wf->last; c++)
                if (wf_gw(wf, f->u.font.bold, (unsigned char)c) > tm->MaxCharWidth) tm->MaxCharWidth = wf_gw(wf, f->u.font.bold, (unsigned char)c);
        }
        return 1;
    }
    case W32_GetTextExtent: {
        DC *d = dc_get(a[0]);
        const GdiObj *f = d ? obj_get(d->font, GT_FONT) : 0;
        if (!f) return 0;
        return (text_width(f, (const char *)a[1], (int)a[2]) & 0xFFFF) | font_cell_h(f) << 16;
    }
    case W32_SelectClipRect: {          /* dc, rect* or 0 (remove) */
        DC *d = dc_get(a[0]);
        if (!d) return 0;
        if (!a[1]) d->has_app = 0;
        else {
            W32_RECT r = *(const W32_RECT *)a[1];
            to_device(d, &r);
            d->has_app = 1;
            rgn_set(&d->app, r.left, r.top, r.right, r.bottom);
        }
        dc_reclip(d);
        return d->clip.n ? 2 : 1;
    }
    case W32_IntersectClipRect: case W32_ExcludeClipRect: {
        DC *d = dc_get(a[0]);
        if (!d) return 0;
        W32_RECT r = { (int)a[1], (int)a[2], (int)a[3], (int)a[4] };
        to_device(d, &r);
        if (!d->has_app) { d->app = d->clip; d->has_app = 1; }
        if (svc == W32_IntersectClipRect) rgn_intersect_rect(&d->app, &r);
        else rgn_subtract_rect(&d->app, &r);
        dc_reclip(d);
        return d->clip.n > 1 ? 3 : d->clip.n ? 2 : 1;
    }
    case W32_GetClipBox: {
        DC *d = dc_get(a[0]);
        W32_RECT *out = (W32_RECT *)a[1];
        if (!d) return 0;
        rgn_bounds(&d->clip, out);
        out->left -= d->vx; out->right -= d->vx; out->top -= d->vy; out->bottom -= d->vy;
        return d->clip.n ? 2 : 1;
    }
    case W32_SetViewportOrg: {
        DC *d = dc_get(a[0]);
        if (!d) return 0;
        d->vx = d->ox + (int)a[1];
        d->vy = d->oy + (int)a[2];
        return 1;
    }
    case W32_GetViewportOrg: {
        DC *d = dc_get(a[0]);
        return d ? ((d->vx - d->ox) & 0xFFFF) | (d->vy - d->oy) << 16 : 0;
    }
    case W32_GetDeviceCaps: {
        DC *d = dc_get(a[0]);
        if (!d) return 0;
        switch (a[1]) {
        case HORZRES: return d->sw;
        case VERTRES: return d->sh;
        case BITSPIXEL: return 16;
        case LOGPIXELSX: case LOGPIXELSY: return 96;
        case NUMCOLORS: return -1;
        }
        return 0;
    }
    case W32_SaveDC: {
        DC *d = dc_get(a[0]);
        if (!d || d->nsaved >= 4) return 0;
        d->saved[d->nsaved++] = (DCState){ .pen = d->pen, .brush = d->brush, .font = d->font, .bk = d->bk, .text = d->text, .bkmode = d->bkmode, .rop2 = d->rop2, .align = d->align, .vx = d->vx, .vy = d->vy, .has_app = d->has_app, .app = d->app };
        return d->nsaved;
    }
    case W32_RestoreDC: {
        DC *d = dc_get(a[0]);
        if (!d || d->nsaved <= 0) return 0;
        DCState *s = &d->saved[--d->nsaved];
        d->pen = s->pen; d->brush = s->brush; d->font = s->font; d->bk = s->bk; d->text = s->text;
        d->bkmode = s->bkmode; d->rop2 = s->rop2; d->align = s->align; d->vx = s->vx; d->vy = s->vy;
        d->app = s->app; d->has_app = s->has_app;
        dc_reclip(d);
        return 1;
    }
    case W32_GetBitmapInfo: {
        GdiObj *o = obj_get(a[0], GT_BITMAP);
        if (!o) return 0;
        const Bitmap *b = &bitmaps[o->u.bmp.index - 1];
        return (b->w & 0xFFFF) | b->h << 16;
    }
    case W32_SetBitmapBits: {           /* bitmap, bits (RGB565), count in pixels */
        GdiObj *o = obj_get(a[0], GT_BITMAP);
        if (!o) return 0;
        const Bitmap *b = &bitmaps[o->u.bmp.index - 1];
        unsigned n = a[2] < (unsigned)(b->w * b->h) ? a[2] : (unsigned)(b->w * b->h);
        memcpy(b->bits, (const void *)a[1], n * 2);
        return (int)n;
    }
    case W32_GetObjectInfo: {           /* object, buffer: font -> height; bitmap -> w,h ; pen/brush -> colour */
        GdiObj *o = obj_any(a[0]);
        int *out = (int *)a[1];
        if (!o) return 0;
        switch (o->type) {
        case GT_FONT: out[0] = font_cell_h(o); out[1] = font_cell_w(o); return 8;
        case GT_BITMAP: { const Bitmap *b = &bitmaps[o->u.bmp.index - 1]; out[0] = b->w; out[1] = b->h; return 8; }
        case GT_PEN: out[0] = (int)o->u.pen.color; out[1] = o->u.pen.width; return 8;
        case GT_BRUSH: out[0] = (int)o->u.brush.color; out[1] = o->u.brush.hollow; return 8;
        }
        return 0;
    }
    }
    *handled = 0;
    return 0;
}
