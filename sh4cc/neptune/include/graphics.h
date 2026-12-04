#ifndef _GRAPHICS_H
#define _GRAPHICS_H
/* Borland BGI, drawn on the character console. Neptune has no pixel mode for programs, so the
 * 640x480 "pixel" space is mapped onto the text cells (one cell covers several pixels, a filled
 * cell is a CP437 block).  Shapes, bars, charts and outtextxy() text come out recognisably but
 * coarse; getpixel(), floodfill() and the image calls are not supported. */
enum graphics_drivers { DETECT, CGA, MCGA, EGA, EGA64, EGAMONO, IBM8514, HERCMONO, ATT400, VGA, PC3270 };
enum graphics_errors { grOk = 0, grNoInitGraph = -1, grNotDetected = -2, grFileNotFound = -3,
                       grInvalidDriver = -4, grNoLoadMem = -5, grNoScanMem = -6, grNoFloodMem = -7,
                       grFontNotFound = -8, grNoFontMem = -9, grInvalidMode = -10, grError = -11,
                       grIOerror = -12, grInvalidFont = -13, grInvalidFontNum = -14 };
enum line_styles { SOLID_LINE, DOTTED_LINE, CENTER_LINE, DASHED_LINE, USERBIT_LINE };
enum fill_patterns { EMPTY_FILL, SOLID_FILL, LINE_FILL, LTSLASH_FILL, SLASH_FILL, BKSLASH_FILL,
                     LTBKSLASH_FILL, HATCH_FILL, XHATCH_FILL, INTERLEAVE_FILL, WIDE_DOT_FILL,
                     CLOSE_DOT_FILL, USER_FILL };
enum text_just { LEFT_TEXT, CENTER_TEXT, RIGHT_TEXT, BOTTOM_TEXT = 0, TOP_TEXT = 2 };
enum fonts { DEFAULT_FONT, TRIPLEX_FONT, SMALL_FONT, SANS_SERIF_FONT, GOTHIC_FONT };
#define HORIZ_DIR 0
#define VERT_DIR 1
struct viewporttype { int left, top, right, bottom, clip; };
struct fillsettingstype { int pattern, color; };
struct palettetype { unsigned char size; signed char colors[16]; };
void initgraph(int *driver, int *mode, const char *path);
void closegraph(void);
int graphresult(void);
char *grapherrormsg(int code);
int getmaxx(void); int getmaxy(void); int getmaxcolor(void);
void setcolor(int c); int getcolor(void); void setbkcolor(int c);
void cleardevice(void);
void putpixel(int x, int y, int c); unsigned getpixel(int x, int y);
void line(int x1, int y1, int x2, int y2);
void moveto(int x, int y); void lineto(int x, int y);
void rectangle(int l, int t, int r, int b);
void bar(int l, int t, int r, int b);
void circle(int x, int y, int r);
void setlinestyle(int style, unsigned pattern, int thickness);
void setfillstyle(int pattern, int color);
void outtextxy(int x, int y, const char *text);
void settextstyle(int font, int dir, int size);
void settextjustify(int h, int v);
int textwidth(const char *s); int textheight(const char *s);
void setviewport(int l, int t, int r, int b, int clip);
void floodfill(int x, int y, int border);
void arc(int x, int y, int a0, int a1, int r);
void ellipse(int x, int y, int a0, int a1, int rx, int ry);
void fillpoly(int n, int *points);
void drawpoly(int n, int *points);
void detectgraph(int *driver, int *mode);
void outtext(const char *text);
void moverel(int dx, int dy); void linerel(int dx, int dy);
int getx(void); int gety(void);
void bar3d(int l, int t, int r, int b, int depth, int top);
void fillellipse(int x, int y, int rx, int ry);
void pieslice(int x, int y, int a0, int a1, int r);
void restorecrtmode(void); void setgraphmode(int mode); int getgraphmode(void);
void clearviewport(void); int getmaxmode(void);
void registerbgidriver(void *driver);
void getviewsettings(struct viewporttype *v);
#define VGAHI 2
#define VGALO 0
#define EGAHI 1
#define CGAC0 0
#define BLACK_ 0
#define COPY_PUT 0
#define XOR_PUT 1
#define OR_PUT 2
#define AND_PUT 3
#define NOT_PUT 4
#endif
