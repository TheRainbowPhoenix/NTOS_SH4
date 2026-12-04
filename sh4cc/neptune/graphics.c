/* graphics.c: Borland BGI drawn on the character console (see graphics.h). */
#include <graphics.h>
#include <conio.h>
#include <math.h>

#define VW 640
#define VH 480

static int g_on;
static int g_error = grNoInitGraph;
static int g_cols = 80, g_rows = 25;
static int g_color = 15;
static int g_bk;
static int g_fill = SOLID_FILL;
static int g_fillcolor = 15;
static int g_x, g_y;
static int g_vl, g_vt, g_vr = VW - 1, g_vb = VH - 1;
static int g_just_h, g_just_v;

static int cell_x(int x) { return x * g_cols / VW; }
static int cell_y(int y) { return y * g_rows / VH; }
static void cell_put(int cx, int cy, int color, int ch)
{
    if (cx < 0 || cy < 0 || cx >= g_cols || cy >= g_rows)
        return;
    textcolor(color & 15);
    textbackground(g_bk & 7);
    gotoxy(cx + 1, cy + 1);
    putch(ch);
}
void detectgraph(int *driver, int *mode) { *driver = VGA; *mode = VGAHI; }
void initgraph(int *driver, int *mode, const char *path)
{
    struct con_info info;
    con_getinfo(&info);
    g_cols = info.columns > 0 ? info.columns : 80;
    g_rows = info.rows > 0 ? info.rows : 25;
    if (*driver == DETECT) {
        *driver = VGA;
        *mode = VGAHI;
    }
    g_on = 1;
    g_error = grOk;
    g_vl = 0; g_vt = 0; g_vr = VW - 1; g_vb = VH - 1;
    g_x = 0; g_y = 0;
    window(1, 1, g_cols, g_rows);
    textbackground(BLACK);
    clrscr();
}
void closegraph(void)
{
    g_on = 0;
    window(1, 1, g_cols, g_rows);
    textattr(7);
    clrscr();
}
void restorecrtmode(void) { closegraph(); }
void setgraphmode(int mode) { g_on = 1; }
int getgraphmode(void) { return VGAHI; }
int getmaxmode(void) { return 2; }
void registerbgidriver(void *driver) { }
int graphresult(void)
{
    int e = g_error;
    g_error = g_on ? grOk : grNoInitGraph;
    return e;
}
char *grapherrormsg(int code)
{
    if (code == grOk) return "No error";
    if (code == grNoInitGraph) return "(BGI) graphics not installed";
    if (code == grNotDetected) return "Graphics hardware not detected";
    return "Graphics error";
}
int getmaxx(void) { return VW - 1; }
int getmaxy(void) { return VH - 1; }
int getmaxcolor(void) { return 15; }
void setcolor(int c) { g_color = c & 15; }
int getcolor(void) { return g_color; }
void setbkcolor(int c) { g_bk = c & 15; }
void cleardevice(void)
{
    textattr(7 | (g_bk & 7) << 4);
    clrscr();
    g_x = 0;
    g_y = 0;
}
void clearviewport(void) { cleardevice(); }
void setviewport(int l, int t, int r, int b, int clip) { g_vl = l; g_vt = t; g_vr = r; g_vb = b; g_x = 0; g_y = 0; }
void getviewsettings(struct viewporttype *v) { v->left = g_vl; v->top = g_vt; v->right = g_vr; v->bottom = g_vb; v->clip = 1; }
void putpixel(int x, int y, int c)
{
    x += g_vl; y += g_vt;
    if (x < g_vl || y < g_vt || x > g_vr || y > g_vb)
        return;
    cell_put(cell_x(x), cell_y(y), c, 219);
}
unsigned getpixel(int x, int y) { return 0; }
static void plot(int x, int y) { putpixel(x, y, g_color); }
void line(int x1, int y1, int x2, int y2)
{
    int dx = x2 - x1, dy = y2 - y1;
    int sx = VW / g_cols, sy = VH / g_rows;
    int n, i;
    int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
    n = (adx > ady ? adx : ady) / (adx > ady ? sx : sy);
    if (n < 1)
        n = 1;
    for (i = 0; i <= n; i++)
        plot(x1 + dx * i / n, y1 + dy * i / n);
}
void moveto(int x, int y) { g_x = x; g_y = y; }
void moverel(int dx, int dy) { g_x += dx; g_y += dy; }
void lineto(int x, int y) { line(g_x, g_y, x, y); g_x = x; g_y = y; }
void linerel(int dx, int dy) { lineto(g_x + dx, g_y + dy); }
int getx(void) { return g_x; }
int gety(void) { return g_y; }
void rectangle(int l, int t, int r, int b)
{
    line(l, t, r, t); line(r, t, r, b); line(r, b, l, b); line(l, b, l, t);
}
void bar(int l, int t, int r, int b)
{
    int x, y;
    int sx = VW / g_cols, sy = VH / g_rows;
    int c = g_fill == EMPTY_FILL ? g_bk : g_fillcolor;
    if (l > r) { x = l; l = r; r = x; }
    if (t > b) { y = t; t = b; b = y; }
    for (y = t; y <= b + sy - 1; y += sy)
        for (x = l; x <= r + sx - 1; x += sx)
            putpixel(x > r ? r : x, y > b ? b : y, c);
}
void bar3d(int l, int t, int r, int b, int depth, int top)
{
    bar(l, t, r, b);
    rectangle(l, t, r, b);
    if (depth > 0) {
        line(r, t, r + depth, t - depth);
        line(r + depth, t - depth, r + depth, b - depth);
        line(r, b, r + depth, b - depth);
        if (top)
            line(l, t, l + depth, t - depth), line(l + depth, t - depth, r + depth, t - depth);
    }
}
void arc(int x, int y, int a0, int a1, int r) { ellipse(x, y, a0, a1, r, r); }
void ellipse(int x, int y, int a0, int a1, int rx, int ry)
{
    int a;
    if (a1 < a0)
        a1 += 360;
    for (a = a0; a <= a1; a += 3)
        plot(x + (int)(rx * cos(a * 0.0174533)), y - (int)(ry * sin(a * 0.0174533)));
}
void circle(int x, int y, int r) { ellipse(x, y, 0, 360, r, r); }
void fillellipse(int x, int y, int rx, int ry)
{
    int yy, w;
    int sy = VH / g_rows;
    for (yy = -ry; yy <= ry; yy += sy) {
        w = (int)(rx * sqrt(1.0 - (double)yy * yy / ((double)ry * ry + 1)));
        line(x - w, y + yy, x + w, y + yy);
    }
    ellipse(x, y, 0, 360, rx, ry);
}
void pieslice(int x, int y, int a0, int a1, int r) { arc(x, y, a0, a1, r); }
void floodfill(int x, int y, int border) { }
void drawpoly(int n, int *p)
{
    int i;
    for (i = 0; i < n - 1; i++)
        line(p[2 * i], p[2 * i + 1], p[2 * i + 2], p[2 * i + 3]);
}
void fillpoly(int n, int *p) { drawpoly(n, p); }
void setlinestyle(int style, unsigned pattern, int thickness) { }
void setfillstyle(int pattern, int color) { g_fill = pattern; g_fillcolor = color & 15; }
void settextstyle(int font, int dir, int size) { }
void settextjustify(int h, int v) { g_just_h = h; g_just_v = v; }
static int slen(const char *s) { int n = 0; while (s[n]) n++; return n; }
int textwidth(const char *s) { return slen(s) * (VW / g_cols); }
int textheight(const char *s) { return VH / g_rows; }
void outtextxy(int x, int y, const char *text)
{
    int cx, cy, n = 0;
    while (text[n])
        n++;
    x += g_vl; y += g_vt;
    cx = cell_x(x);
    cy = cell_y(y);
    if (g_just_h == CENTER_TEXT)
        cx -= n / 2;
    else if (g_just_h == RIGHT_TEXT)
        cx -= n;
    for (n = 0; text[n]; n++)
        cell_put(cx + n, cy, g_color, text[n]);
}
void outtext(const char *text) { outtextxy(g_x, g_y, text); }
