/* Borland-style console I/O for Neptune. This header and the programs that
 * use it stay inside the C subset SH4CC accepts, so they build with either
 * gcc (make) or tools/bcc.py. */
#ifndef NEPTUNE_CONIO_H
#define NEPTUNE_CONIO_H

enum COLORS {
    BLACK, BLUE, GREEN, CYAN, RED, MAGENTA, BROWN, LIGHTGRAY,
    DARKGRAY, LIGHTBLUE, LIGHTGREEN, LIGHTCYAN, LIGHTRED, LIGHTMAGENTA, YELLOW, WHITE
};
#define _NOCURSOR 0
#define _SOLIDCURSOR 1
#define _NORMALCURSOR 2
#define BLINK 128                       /* accepted, not blinking */
#define LASTMODE (-1)
#define BW40 0
#define C40 1
#define MONO 7

void clrscr(void);
void clreol(void);
void gotoxy(int x, int y);              /* 1-based, inside window() */
int wherex(void);
int wherey(void);
void window(int left, int top, int right, int bottom);
void textcolor(int color);
void textbackground(int color);
void textattr(int attribute);
void _setcursortype(int type);
int putch(int c);
int cputs(const char *s);
#ifdef __SH4CC__
int cprintf();                          /* SH4CC has no "..." prototypes */
#else
int cprintf(const char *format, ...);   /* %c %s %d %u %x %%, width, 0 */
/* Borland extras */
#define C80 3
#define BW80 2
#define C4350 64
void textmode(int mode);                /* accepted, no change */
void highvideo(void);
void lowvideo(void);
void normvideo(void);
void insline(void);
void delline(void);
char *cgets(char *buffer);                /* buffer[0] = size, buffer[1] receives the length */
int bioskey(int cmd);
int cprintf_args(const int *arguments);
#endif
/* Extended keys give 0 first, then the PC scan code, as DOS does. */
int getch(void);
int getche(void);
int kbhit(void);
void delay(int milliseconds);
/* rectangles of cells: low byte CP437 character, high byte attribute */
int gettext(int left, int top, int right, int bottom, void *destination);
int puttext(int left, int top, int right, int bottom, void *source);
int movetext(int left, int top, int right, int bottom, int destleft, int desttop);

struct text_info {
    unsigned char winleft, wintop, winright, winbottom, attribute, normattr, currmode,
                  screenheight, screenwidth, curx, cury;
};
void gettextinfo(struct text_info *info);
int wherex(void);
/* ---- Neptune extensions ---- */
struct con_info {
    int columns, rows, cursor_x, cursor_y, attribute, font_height;
    int has_pointer, keyboard_visible;
};
enum { CON_NONE, CON_KEY, CON_DOWN, CON_DRAG, CON_UP };
struct con_event {
    int type;                           /* CON_... */
    int key;                            /* ASCII, or a NK_ value */
    int x, y;                           /* pointer: 0-based cell */
};
enum {
    NK_LEFT = 256, NK_RIGHT, NK_UP, NK_DOWN, NK_HOME, NK_END, NK_DELETE,
    NK_SELECT_ON, NK_SELECT_OFF, NK_SELECT_ALL, NK_COPY, NK_PASTE, NK_PGUP, NK_PGDN,
    NK_F1, NK_F2, NK_F3, NK_F4, NK_F5, NK_F6, NK_F7, NK_F8, NK_F9, NK_F10,
    NK_RESIZE,                          /* ask con_getinfo again */
    /* the ClassPad icon strip under the screen; programs decide what they mean (Esc arrives as 27) */
    NK_SETTINGS, NK_MENU, NK_MAIN, NK_FULL, NK_SWAP, NK_ROTATE,
    NK_ALT = 512
};
void con_getinfo(struct con_info *info);
void con_event(struct con_event *event, int timeout_ms);    /* <0: wait */
void con_keyboard(int visible);         /* the on-screen keyboard, if any */
void con_font(int height);              /* 8, 10 or 12 */
void con_raw(const char *s);            /* straight to the ANSI console */
void con_exit(int status);

/* Borland extras */
#define C80 3
#define BW80 2
#define C4350 64
void textmode(int mode);                /* accepted, no change */
void highvideo(void);
void lowvideo(void);
void normvideo(void);
void insline(void);
void delline(void);
char *cgets(char *buffer);                /* buffer[0] = size, buffer[1] receives the length */
int bioskey(int cmd);
int cprintf_args(const int *arguments);
#endif
