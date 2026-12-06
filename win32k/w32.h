/* win32k internals shared by gdi.c, user.c, wm.c and service.c (all included by drivers/win32k.c). */
#pragma once
#include <ddk.h>
#include <neptuneio.h>
#include <w32k.h>
#include <winconst.h>
#include "../hal/bootvid/confont.h"

typedef unsigned HND, COLORREF, DWORD;

#define RGN_MAX 8
typedef struct { int n; W32_RECT r[RGN_MAX]; } Rgn;

enum { GT_PEN = 1, GT_BRUSH, GT_FONT, GT_BITMAP, GT_RGN, GT_DC };
#define MAX_GDI 256
#define MAX_DC 16
#define MAX_BMP 24

typedef struct {
    UCHAR used, type, stock;
    unsigned tid;                                 /* the thread that made it: its objects go when it ends */
    union {
        struct { COLORREF color; int width, style; } pen;
        struct { COLORREF color; int hollow, hatch, pattern; } brush;
        struct { int size, scale, bold, win; } font;
        struct { int index; } bmp;
        Rgn *rgn;
    } u;
} GdiObj;
typedef struct { int used, w, h; USHORT *bits; } Bitmap;

typedef struct {
    HND pen, brush, font;
    COLORREF bk, text;
    int bkmode, rop2, align, vx, vy, has_app;
    Rgn app;
} DCState;
typedef struct {
    UCHAR used, screen, window;
    unsigned tid;
    HND hwnd, own_bmp, bmp;
    USHORT *bits;
    int sw, sh, stride;
    int ox, oy;             /* device position of logical (0,0) before SetViewportOrg */
    int vx, vy;             /* viewport origin in device pixels (includes ox, oy) */
    Rgn sys, app, clip;
    int has_app;
    HND pen, brush, font;
    COLORREF bk, text;
    int bkmode, rop2, align, curx, cury;
    DCState saved[2];
    int nsaved;
} DC;

extern GdiObj gdi[MAX_GDI];
extern unsigned PsGetCurrentThreadId(void);

/* ------------------------------------------------------------------ USER objects */
#define MAX_WND 64
#define MAX_CLS 64
#define MAX_Q 8
#define Q_MSGS 40
#define MAX_TIMER 16
#define DESKTOP 0
#define NONE (-1)
#define TICK_MS 10

typedef struct { UCHAR used; unsigned tid; W32_CLASS c; } Cls;
typedef struct {
    UCHAR used, enabled, has_inv, inv_nc, erase, zoom;       /* zoom: 0 normal, 1 iconic (tiled: in the background), 2 maximised */
    UCHAR slot;                                              /* tiled policy: 0/1 a cell, 2 the whole screen, 3 background */
    unsigned bgseq;
    USHORT seq;
    int cls, parent, child, next, prev;
    DWORD style, exstyle, id, inst;
    W32_ARG udata, wndproc;
    W32_RECT rect, client, inv, restore;                     /* screen coordinates */
    unsigned tid;
    char text[96];
    UCHAR extra[16];
} Wnd;
typedef struct {
    UCHAR used;
    unsigned tid;
    W32_MSG m[Q_MSGS];
    int head, count, quit, quit_code;
    KEVENT ev;
} Queue;
typedef struct { UCHAR used; unsigned tid, hwnd, id, interval, due; W32_ARG proc; } Timer;

/* the window manager policy: everything that makes windows look and behave like Windows 3.1
 * (or, later, like a phone).  win32k calls only these hooks for geometry and hit testing. */
typedef struct WmPolicy {
    const char *name;
    void (*metrics)(int *m);                                  /* fill SMX_* */
    void (*place)(Wnd *w, int index, int *x, int *y, int *cx, int *cy);  /* CW_USEDEFAULT on top-levels */
    void (*calc_client)(Wnd *w);                              /* client rectangle from w->rect */
    void (*layout)(Wnd *w, W32_NCINFO *n);
    int (*hit)(Wnd *w, int x, int y);
    int can_move, can_size;
    void (*zoom_rect)(Wnd *w, W32_RECT *r);                   /* the rectangle of a maximised window */
    int (*arrange)(void);                                     /* after the display or policy changed */
} WmPolicy;
extern const WmPolicy wm_win31, wm_phone, wm_tile;
extern const WmPolicy *wm;
extern int w32_reserved_bottom;      /* pixels at the bottom the tiles leave free (the on-screen keyboard) */
