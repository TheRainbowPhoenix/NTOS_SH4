/* <windows.h> for Neptune: the Windows 3.1 / Win32 window and GDI API (a subset).
 * Source compatible with 16-bit style programs (WORD wParam, LONG lParam, FAR PASCAL are
 * accepted) and with plain Win32 ones.  Implemented by lib/w32 (user32, gdi32) on win32k.sys. */
#ifndef _WINDOWS_H
#define _WINDOWS_H
#ifdef __cplusplus
extern "C" {
#endif
#define FAR
#define NEAR
#define far
#define near
#define PASCAL
#define CALLBACK
#define WINAPI
#define APIENTRY
#define EXPORT
#define CONST const
#define VOID void
#define TRUE 1
#define FALSE 0
#ifndef NULL
#define NULL 0
#endif

typedef int BOOL;
typedef unsigned char BYTE;
typedef unsigned short WORD;
typedef short SHORT;
typedef unsigned long DWORD;
typedef unsigned int UINT;
typedef int INT;
typedef long LONG;
typedef char CHAR;
typedef char *LPSTR, *PSTR, *NPSTR;
typedef const char *LPCSTR, *PCSTR;
typedef void *LPVOID;
typedef const void *LPCVOID;
typedef unsigned int WPARAM;
typedef long LPARAM;
typedef long LRESULT;
typedef unsigned long COLORREF;
typedef unsigned int HANDLE;
typedef HANDLE HWND, HDC, HINSTANCE, HMODULE, HGDIOBJ, HBRUSH, HPEN, HFONT, HBITMAP, HRGN, HMENU,
    HICON, HCURSOR, HPALETTE, HLOCAL, HGLOBAL, HTASK;
typedef WORD ATOM;
typedef BYTE *LPBYTE;
typedef WORD *LPWORD;
typedef int *LPINT;
typedef long *LPLONG;
typedef DWORD *LPDWORD;
typedef int (*FARPROC)();
typedef LRESULT (*WNDPROC)(HWND, UINT, WPARAM, LPARAM);
typedef BOOL (*DLGPROC)(HWND, UINT, WPARAM, LPARAM);
typedef void (*TIMERPROC)(HWND, UINT, UINT, DWORD);

#define LOBYTE(w) ((BYTE)((w) & 0xff))
#define HIBYTE(w) ((BYTE)(((WORD)(w) >> 8) & 0xff))
#define LOWORD(l) ((WORD)((DWORD)(l) & 0xffff))
#define HIWORD(l) ((WORD)(((DWORD)(l) >> 16) & 0xffff))
#define MAKELONG(a, b) ((LONG)(((WORD)(a)) | ((DWORD)((WORD)(b))) << 16))
#define MAKELPARAM(a, b) MAKELONG(a, b)
#define MAKEWORD(a, b) ((WORD)(((BYTE)(a)) | ((WORD)((BYTE)(b))) << 8))
#define MAKEINTRESOURCE(i) ((LPSTR)((DWORD)(WORD)(i)))
#define max(a, b) (((a) > (b)) ? (a) : (b))
#define min(a, b) (((a) < (b)) ? (a) : (b))

typedef struct tagPOINT { int x, y; } POINT, *PPOINT, *LPPOINT;
typedef struct tagRECT { int left, top, right, bottom; } RECT, *PRECT, *LPRECT;
typedef struct tagSIZE { int cx, cy; } SIZE, *LPSIZE;
#define MAKEPOINT(l) (*((POINT *)&(l)))
typedef struct tagMSG { HWND hwnd; UINT message; WPARAM wParam; LPARAM lParam; DWORD time; POINT pt; } MSG, *LPMSG;
typedef struct tagWNDCLASS {
    UINT style; WNDPROC lpfnWndProc; int cbClsExtra, cbWndExtra; HINSTANCE hInstance;
    HICON hIcon; HCURSOR hCursor; HBRUSH hbrBackground; LPCSTR lpszMenuName, lpszClassName;
} WNDCLASS, *LPWNDCLASS;
typedef struct tagWNDCLASSEX {
    UINT cbSize, style; WNDPROC lpfnWndProc; int cbClsExtra, cbWndExtra; HINSTANCE hInstance;
    HICON hIcon; HCURSOR hCursor; HBRUSH hbrBackground; LPCSTR lpszMenuName, lpszClassName; HICON hIconSm;
} WNDCLASSEX, *LPWNDCLASSEX;
typedef struct tagPAINTSTRUCT {
    HDC hdc; BOOL fErase; RECT rcPaint; BOOL fRestore, fIncUpdate; BYTE rgbReserved[16];
} PAINTSTRUCT, *LPPAINTSTRUCT;
typedef struct tagTEXTMETRIC {
    int tmHeight, tmAscent, tmDescent, tmInternalLeading, tmExternalLeading, tmAveCharWidth, tmMaxCharWidth;
    int tmWeight; BYTE tmItalic, tmUnderline, tmStruckOut, tmFirstChar, tmLastChar, tmDefaultChar, tmBreakChar;
    BYTE tmPitchAndFamily, tmCharSet; int tmOverhang, tmDigitizedAspectX, tmDigitizedAspectY;
} TEXTMETRIC, *LPTEXTMETRIC;
typedef struct tagLOGFONT {
    int lfHeight, lfWidth, lfEscapement, lfOrientation, lfWeight; BYTE lfItalic, lfUnderline, lfStrikeOut,
    lfCharSet, lfOutPrecision, lfClipPrecision, lfQuality, lfPitchAndFamily; char lfFaceName[32];
} LOGFONT, *LPLOGFONT;
typedef struct tagBITMAP { int bmType, bmWidth, bmHeight, bmWidthBytes; BYTE bmPlanes, bmBitsPixel; LPVOID bmBits; } BITMAP;

#include "winconst.h"
#define RGB(r, g, b) ((COLORREF)(((BYTE)(r) | ((WORD)((BYTE)(g)) << 8)) | (((DWORD)(BYTE)(b)) << 16)))
#define GetRValue(c) ((BYTE)(c))
#define GetGValue(c) ((BYTE)(((WORD)(c)) >> 8))
#define GetBValue(c) ((BYTE)((c) >> 16))

/* ---- user32 ---- */
ATOM RegisterClass(const WNDCLASS *c);
ATOM RegisterClassEx(const WNDCLASSEX *c);
BOOL UnregisterClass(LPCSTR name, HINSTANCE inst);
HWND CreateWindow(LPCSTR cls, LPCSTR title, DWORD style, int x, int y, int w, int h, HWND parent, HMENU menu, HINSTANCE inst, LPVOID param);
HWND CreateWindowEx(DWORD ex, LPCSTR cls, LPCSTR title, DWORD style, int x, int y, int w, int h, HWND parent, HMENU menu, HINSTANCE inst, LPVOID param);
BOOL DestroyWindow(HWND h);
BOOL ShowWindow(HWND h, int cmd);
void UpdateWindow(HWND h);
BOOL MoveWindow(HWND h, int x, int y, int w, int hh, BOOL repaint);
BOOL SetWindowPos(HWND h, HWND after, int x, int y, int w, int hh, UINT flags);
void GetWindowRect(HWND h, RECT *r);
/* scroll bars of a window with WS_VSCROLL / WS_HSCROLL. The window gets WM_VSCROLL / WM_HSCROLL with the code in
 * LOWORD(wParam) and, for the thumb, the position in HIWORD(wParam); it then calls SetScrollPos to move the thumb. */
#define SB_HORZ 0
#define SB_VERT 1
#define SB_CTL 2
#define SB_BOTH 3
#define SB_LINEUP 0
#define SB_LINEDOWN 1
#define SB_PAGEUP 2
#define SB_PAGEDOWN 3
#define SB_THUMBPOSITION 4
#define SB_THUMBTRACK 5
#define SB_TOP 6
#define SB_BOTTOM 7
#define SB_ENDSCROLL 8
#define SIF_RANGE 1
#define SIF_PAGE 2
#define SIF_POS 4
#define SIF_DISABLENOSCROLL 8
#define SIF_TRACKPOS 16
#define SIF_ALL 23
typedef struct tagSCROLLINFO { UINT cbSize, fMask; int nMin, nMax; UINT nPage; int nPos, nTrackPos; } SCROLLINFO, *LPSCROLLINFO;
int SetScrollInfo(HWND h, int bar, const SCROLLINFO *si, BOOL redraw);
BOOL GetScrollInfo(HWND h, int bar, SCROLLINFO *si);
int SetScrollPos(HWND h, int bar, int pos, BOOL redraw);
int GetScrollPos(HWND h, int bar);
BOOL SetScrollRange(HWND h, int bar, int min, int max, BOOL redraw);
BOOL GetScrollRange(HWND h, int bar, int *min, int *max);
void GetClientRect(HWND h, RECT *r);
void SetWindowText(HWND h, LPCSTR s);
int GetWindowText(HWND h, LPSTR s, int max);
HWND SetParent(HWND child, HWND parent);
HWND GetParent(HWND h);
HWND GetWindow(HWND h, UINT cmd);
HWND GetDesktopWindow(void);
BOOL IsWindow(HWND h);
BOOL IsWindowVisible(HWND h);
BOOL IsWindowEnabled(HWND h);
BOOL EnableWindow(HWND h, BOOL enable);
HWND SetFocus(HWND h);
HWND GetFocus(void);
HWND SetActiveWindow(HWND h);
HWND GetActiveWindow(void);
HWND SetCapture(HWND h);
void ReleaseCapture(void);
HWND GetCapture(void);
BOOL BringWindowToTop(HWND h);
void InvalidateRect(HWND h, const RECT *r, BOOL erase);
void ValidateRect(HWND h, const RECT *r);
BOOL GetUpdateRect(HWND h, RECT *r, BOOL erase);
HDC BeginPaint(HWND h, PAINTSTRUCT *ps);
void EndPaint(HWND h, const PAINTSTRUCT *ps);
HDC GetDC(HWND h);
HDC GetWindowDC(HWND h);
int ReleaseDC(HWND h, HDC dc);
BOOL GetMessage(MSG *m, HWND h, UINT min, UINT max);
BOOL PeekMessage(MSG *m, HWND h, UINT min, UINT max, UINT remove);
BOOL TranslateMessage(const MSG *m);
LRESULT DispatchMessage(const MSG *m);
BOOL PostMessage(HWND h, UINT msg, WPARAM w, LPARAM l);
LRESULT SendMessage(HWND h, UINT msg, WPARAM w, LPARAM l);
void PostQuitMessage(int code);
LRESULT DefWindowProc(HWND h, UINT msg, WPARAM w, LPARAM l);
LRESULT CallWindowProc(WNDPROC p, HWND h, UINT msg, WPARAM w, LPARAM l);
long GetWindowLong(HWND h, int index);
long SetWindowLong(HWND h, int index, long v);
WORD GetWindowWord(HWND h, int index);
WORD SetWindowWord(HWND h, int index, WORD v);
LONG GetClassLong(HWND h, int index);
UINT SetTimer(HWND h, UINT id, UINT ms, TIMERPROC proc);
BOOL KillTimer(HWND h, UINT id);
void ClientToScreen(HWND h, POINT *p);
void ScreenToClient(HWND h, POINT *p);
HWND WindowFromPoint(POINT p);
int GetSystemMetrics(int index);
COLORREF GetSysColor(int index);
int GetKeyState(int vk);
DWORD GetTickCount(void);
void AdjustWindowRect(RECT *r, DWORD style, BOOL menu);
int MessageBox(HWND owner, LPCSTR text, LPCSTR caption, UINT type);
HWND GetDlgItem(HWND dlg, int id);
HWND FindWindow(LPCSTR cls, LPCSTR title);
HCURSOR LoadCursor(HINSTANCE i, LPCSTR name);
/* resources (see sh4cc/neptune/tc/RC.C): the compiler writes C tables, rc_init() registers them */
typedef struct MENUITEMRES { short kind, id, flags; const char *text; const struct MENUITEMRES *sub; } MENUITEMRES;
typedef struct { const char *cls, *text; short id, x, y, cx, cy; long style; } DLGCTLRES;
/* the first fields have the layout of a Win32 DLGTEMPLATE (style, extended style, item count, x, y, cx, cy) so programs can patch dtItemCount */
typedef struct { long style, exstyle; short nctl, x, y, cx, cy; const char *caption; short height, align; const DLGCTLRES *ctl; } DLGRES;
typedef struct { short w, h; const unsigned short *bits; } ICONRES;
typedef struct { short cell, n; const unsigned short *bits; } BITMAPRES;     /* a strip of n square cells, cell after cell */
typedef struct { short type, id; const void *data; short n; } RESENTRY;      /* type: 1 menu, 2 dialog, 3 string, 4 icon; the table ends with type 0 */
void RegisterResources(const RESENTRY *table);
int LoadString(HINSTANCE inst, UINT id, LPSTR buf, int max);
HMENU LoadMenu(HINSTANCE inst, LPCSTR name);
HICON LoadIcon(HINSTANCE i, LPCSTR name);
HANDLE LoadAccelerators(HINSTANCE i, LPCSTR name);
int TranslateAccelerator(HWND w, HANDLE table, MSG *m);
HANDLE LoadImage(HINSTANCE i, LPCSTR name, UINT type, int cx, int cy, UINT flags);
BOOL DrawIcon(HDC dc, int x, int y, HICON icon);
BOOL DrawStripImage(HDC dc, int x, int y, int bitmap_id, int index);   /* cell `index` of a BITMAP resource */
int GetStripCells(int bitmap_id);
int DialogBox(HINSTANCE inst, LPCSTR name, HWND owner, DLGPROC proc);
int WinExec(LPCSTR path, UINT show);        /* returns > 31 when the program was started */
BOOL EndDialog(HWND dlg, int result);
HWND CreateDialog(HINSTANCE inst, LPCSTR name, HWND owner, DLGPROC proc);

BOOL IsDialogMessage(HWND dlg, MSG *m);
BOOL EnableChildren(HWND dlg, BOOL enable);
void SetRect(RECT *r, int l, int t, int rr, int b);
BOOL PtInRect(const RECT *r, POINT p);
BOOL IntersectRect(RECT *d, const RECT *a, const RECT *b);
BOOL UnionRect(RECT *d, const RECT *a, const RECT *b);
BOOL IsRectEmpty(const RECT *r);
void OffsetRect(RECT *r, int dx, int dy);
void InflateRect(RECT *r, int dx, int dy);
BOOL EqualRect(const RECT *a, const RECT *b);
void CopyRect(RECT *d, const RECT *s);
int DrawText(HDC dc, LPCSTR s, int n, RECT *r, UINT flags);
int FillRect(HDC dc, const RECT *r, HBRUSH b);
int FrameRect(HDC dc, const RECT *r, HBRUSH b);
BOOL InvertRect(HDC dc, const RECT *r);
void DrawFocusRect(HDC dc, const RECT *r);
void ScrollWindow(HWND h, int dx, int dy, const RECT *r, const RECT *clip);
/* Neptune: the screen mode.  Returns the current policy (0: Windows 3.1 style, 1: phone style) */
int SetWindowPolicy(int policy);
int RotateDisplay(void);
/* tiled window manager: TILE_SWAP exchanges the two cells, TILE_RESIZE toggles the active window between a cell and the whole screen */
#define TILE_SWAP 1
#define TILE_RESIZE 2
/* the file browser: path in/out (full path), filter like "*.c;*.h" or 0, save: 1 allows a new name */
/* the clipboard (text only), shared by every program */
BOOL SetClipboardText(const char *text, int n);
int GetClipboardText(char *buf, int max);       /* the number of characters, 0 when it is empty */
BOOL FileDialog(HWND owner, LPCSTR title, LPSTR path, int max, LPCSTR filter, int save);
BOOL PickColor(HWND owner, COLORREF *color);     /* the colour dialog: 48 basic colours and RGB fields */
#define TILE_KEYBOARD 3   /* show or hide the on-screen keyboard (the one the console uses too) */
int TileCommand(int cmd);
/* the on-screen keyboard process: PostKey sends a key to the focused window, ReserveWorkArea keeps the bottom free for it */
int PostKey(UINT vk, UINT ch);
int ReserveWorkArea(int px);
/* dialog placement, after the original GUIDialog: heights 25/35/55/60/75/95 (percent) and an alignment */
#define DLG_TOP 0
#define DLG_CENTER 1
#define DLG_BOTTOM 2
void DialogRect(RECT *r, int heightPct, int align);
BOOL PlaceDialog(HWND dlg, int heightPct, int align);

/* ---- gdi32 ---- */
HGDIOBJ GetStockObject(int i);
HPEN CreatePen(int style, int width, COLORREF c);
HBRUSH CreateSolidBrush(COLORREF c);
HBRUSH CreateHatchBrush(int style, COLORREF c);
HBRUSH CreatePatternBrush(HBITMAP b);          /* the bitmap must outlive the brush */
HFONT CreateFont(int h, int w, int esc, int orient, int weight, DWORD italic, DWORD underline, DWORD strike, DWORD charset, DWORD outp, DWORD clipp, DWORD quality, DWORD pitch, LPCSTR face);
HFONT CreateFontIndirect(const LOGFONT *f);
HBITMAP CreateCompatibleBitmap(HDC dc, int w, int h);
HBITMAP CreateBitmap(int w, int h, UINT planes, UINT bpp, const void *bits);
HRGN CreateRectRgn(int l, int t, int r, int b);
BOOL DeleteObject(HGDIOBJ o);
HGDIOBJ SelectObject(HDC dc, HGDIOBJ o);
HDC CreateCompatibleDC(HDC dc);
BOOL DeleteDC(HDC dc);
COLORREF SetBkColor(HDC dc, COLORREF c);
COLORREF SetTextColor(HDC dc, COLORREF c);
int SetBkMode(HDC dc, int mode);
int SetROP2(HDC dc, int rop);
UINT SetTextAlign(HDC dc, UINT a);
DWORD MoveTo(HDC dc, int x, int y);
BOOL MoveToEx(HDC dc, int x, int y, POINT *old);
BOOL LineTo(HDC dc, int x, int y);
BOOL Rectangle(HDC dc, int l, int t, int r, int b);
BOOL RoundRect(HDC dc, int l, int t, int r, int b, int w, int h);
BOOL Ellipse(HDC dc, int l, int t, int r, int b);
BOOL Polyline(HDC dc, const POINT *p, int n);
BOOL Polygon(HDC dc, const POINT *p, int n);
COLORREF SetPixel(HDC dc, int x, int y, COLORREF c);
COLORREF GetPixel(HDC dc, int x, int y);
BOOL PatBlt(HDC dc, int x, int y, int w, int h, DWORD rop);
BOOL BitBlt(HDC dst, int x, int y, int w, int h, HDC src, int sx, int sy, DWORD rop);
BOOL StretchBlt(HDC dst, int x, int y, int w, int h, HDC src, int sx, int sy, int sw, int sh, DWORD rop);
BOOL TextOut(HDC dc, int x, int y, LPCSTR s, int n);
BOOL ExtTextOut(HDC dc, int x, int y, UINT opt, const RECT *r, LPCSTR s, UINT n, const int *dx);
BOOL GetTextMetrics(HDC dc, TEXTMETRIC *tm);
DWORD GetTextExtent(HDC dc, LPCSTR s, int n);
BOOL GetTextExtentPoint(HDC dc, LPCSTR s, int n, SIZE *sz);
int SelectClipRgn(HDC dc, HRGN r);
int IntersectClipRect(HDC dc, int l, int t, int r, int b);
int ExcludeClipRect(HDC dc, int l, int t, int r, int b);
int GetClipBox(HDC dc, RECT *r);
DWORD SetViewportOrg(HDC dc, int x, int y);
BOOL SetViewportOrgEx(HDC dc, int x, int y, POINT *old);
int GetDeviceCaps(HDC dc, int index);
int SaveDC(HDC dc);
BOOL RestoreDC(HDC dc, int saved);
int GetObject(HGDIOBJ o, int n, void *buf);
DWORD GetCurrentPosition(HDC dc);

/* ---- program entry ---- */
typedef struct tagCREATESTRUCT {
    LPVOID lpCreateParams; HINSTANCE hInstance; HMENU hMenu; HWND hwndParent;
    int cy, cx, y, x; LONG style; LPCSTR lpszName, lpszClass; DWORD dwExStyle;
} CREATESTRUCT, *LPCREATESTRUCT;
typedef void (*LINEDDAPROC)(int x, int y, LPSTR data);
void LineDDA(int x0, int y0, int x1, int y1, LINEDDAPROC proc, LPARAM data);
UINT SetTextAlign(HDC dc, UINT mode);
/* Win16 thunk helpers: flat model, so they are identities */
#define MakeProcInstance(p, inst) ((FARPROC)(p))
#define FreeProcInstance(p) ((void)(p))
#define lstrcpy(d, s) strcpy(d, s)
#define lstrcat(d, s) strcat(d, s)
#define lstrlen(s) ((int)strlen(s))
#define lstrcmp(a, b) strcmp(a, b)
/* menus (menu.c) */
#define MF_STRING 0x0000
#define MF_GRAYED 0x0001
#define MF_DISABLED 0x0002
#define MF_CHECKED 0x0008
#define MF_POPUP 0x0010
#define MF_SEPARATOR 0x0800
HMENU CreateMenu(void);
HMENU CreatePopupMenu(void);
BOOL TrackPopupMenu(HMENU m, UINT flags, int x, int y, int reserved, HWND owner, const RECT *r);
BOOL AppendMenu(HMENU m, UINT flags, UINT id, LPCSTR text);
BOOL SetMenu(HWND h, HMENU m);
HMENU GetMenu(HWND h);
BOOL DestroyMenu(HMENU m);
BOOL CheckMenuItem(HMENU m, UINT id, UINT flags);
int wsprintf(LPSTR out, LPCSTR fmt, ...);
#ifndef strlen
#include <string.h>
#endif
int WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmdline, int show);
#ifdef __cplusplus
}
#endif
/* SVF vector icons (VEC1/VEC2 streams, see tools/svf.py): draw into the w x h box at x,y; returns 1 on success */
int SVFValidate(const void *data, unsigned length);
int SVFDraw(HDC dc, const void *data, unsigned length, int x, int y, int w, int h);
#ifndef WIN32_LEAN_AND_MEAN
#include "winext.h"
#endif
#endif
