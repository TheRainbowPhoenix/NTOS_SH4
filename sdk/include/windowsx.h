/* windowsx.h: the handful of message crackers and helpers the old Windows 3.1 samples use. */
#ifndef _WINDOWSX_H
#define _WINDOWSX_H
#include <windows.h>
#ifndef MAX_PATH
#define MAX_PATH 260
#endif
#define GET_WM_COMMAND_ID(w, l)    LOWORD(w)
#define GET_WM_COMMAND_HWND(w, l)  ((HWND)(l))
#define GET_WM_COMMAND_CMD(w, l)   HIWORD(w)
#define GET_WM_COMMAND_MPS(id, hw, cmd) (WPARAM)MAKELONG(id, cmd), (LPARAM)(hw)
#define GET_WM_VSCROLL_CODE(w, l)  LOWORD(w)
#define GET_WM_VSCROLL_POS(w, l)   HIWORD(w)
#define GET_WM_HSCROLL_CODE(w, l)  LOWORD(w)
#define GET_WM_HSCROLL_POS(w, l)   HIWORD(w)
#define GetWindowInstance(h)       ((HINSTANCE)GetWindowLong(h, GWL_HINSTANCE))
#define SetWindowFont(h, f, r)     SendMessage(h, WM_SETFONT, (WPARAM)(f), MAKELPARAM(r, 0))
#define GetWindowFont(h)           ((HFONT)SendMessage(h, WM_GETFONT, 0, 0))
#define DeleteBrush(b)             DeleteObject((HGDIOBJ)(b))
#define DeletePen(p)               DeleteObject((HGDIOBJ)(p))
#define DeleteFont(f)              DeleteObject((HGDIOBJ)(f))
#define DeleteBitmap(b)            DeleteObject((HGDIOBJ)(b))
#define SelectBrush(dc, b)         ((HBRUSH)SelectObject(dc, (HGDIOBJ)(b)))
#define SelectPen(dc, p)           ((HPEN)SelectObject(dc, (HGDIOBJ)(p)))
#define SelectFont(dc, f)          ((HFONT)SelectObject(dc, (HGDIOBJ)(f)))
#define SelectBitmap(dc, b)        ((HBITMAP)SelectObject(dc, (HGDIOBJ)(b)))
#define GetStockBrush(i)           ((HBRUSH)GetStockObject(i))
#define GetStockPen(i)             ((HPEN)GetStockObject(i))
#define GetStockFont(i)            ((HFONT)GetStockObject(i))
#define SetDlgMsgResult(h, m, r)   ((long)(r))
#define FORWARD_WM_COMMAND(h, id, hc, cmd, fn) (void)(fn)((h), WM_COMMAND, (WPARAM)MAKELONG(id, cmd), (LPARAM)(hc))
#define Edit_GetText(h, s, n)      GetWindowText(h, s, n)
#define Edit_SetText(h, s)         SetWindowText(h, s)
#define ListBox_AddString(h, s)    ((int)SendMessage(h, LB_ADDSTRING, 0, (LPARAM)(s)))
#define ListBox_ResetContent(h)    ((void)SendMessage(h, LB_RESETCONTENT, 0, 0))
#define ListBox_GetCurSel(h)       ((int)SendMessage(h, LB_GETCURSEL, 0, 0))
#define ListBox_SetCurSel(h, i)    ((int)SendMessage(h, LB_SETCURSEL, (WPARAM)(i), 0))
#define ListBox_GetText(h, i, s)   ((int)SendMessage(h, LB_GETTEXT, (WPARAM)(i), (LPARAM)(s)))
#define ListBox_GetCount(h)        ((int)SendMessage(h, LB_GETCOUNT, 0, 0))
#define GlobalAllocPtr(f, n)       calloc(1, n)
#define GlobalFreePtr(p)           free(p)

/* ---- the Win16 / Win32 layer in COMPAT.OBJ (linked automatically when a source includes this header) ---- */
#define ANSI_CHARSET 0
#define OUT_DEFAULT_PRECIS 0
#define CLIP_DEFAULT_PRECIS 0
#define DEFAULT_QUALITY 0
#define FIXED_PITCH 1
#define FF_DONTCARE 0
#define MB_TASKMODAL 0x2000
#include "neptres.h"
#define MB_APPLMODAL 0
#define EM_LIMITTEXT 0x00C5
#define EN_CHANGE 0x0300
#define OF_READ 0
#define GMEM_FIXED 0
#define GMEM_MOVEABLE 2
#define GMEM_ZEROINIT 0x40
#define GHND 0x42
#define GPTR 0x40
#define DDL_DIRECTORY 0x0010
#define DDL_DRIVES 0x4000
#define DDL_EXCLUSIVE 0x8000
#define DRIVE_REMOVABLE 2
#define DRIVE_FIXED 3
#define DRIVE_CDROM 5
#define FILE_ATTRIBUTE_DIRECTORY 0x10
#define HFILE_ERROR (-1)
#define GET_WM_VSCROLL_MPS(code, pos, hwnd) (WPARAM)MAKELONG(code, pos), (LPARAM)(hwnd)
#define GET_WM_HSCROLL_MPS(code, pos, hwnd) (WPARAM)MAKELONG(code, pos), (LPARAM)(hwnd)
#define _export
#define AnsiPrev(s, p) ((p) > (s) ? (p) - 1 : (p))
#define AnsiNext(p) ((p) + 1)
#define _A_SUBDIR 0x10
#ifndef __FLAT__
#define __FLAT__ 1
#endif
#ifndef __WIN32__
#define __WIN32__ 1
#endif
#define MakeProcInstance(p, i) (p)
#define FreeProcInstance(p) ((void)0)
typedef const char *LPCTSTR;
typedef char *LPTSTR;
#ifndef HFILE_DEFINED
#define HFILE_DEFINED
typedef int HFILE;
#endif
HGLOBAL GlobalAlloc(UINT flags, DWORD n);
void *GlobalLock(HGLOBAL h);
BOOL GlobalUnlock(HGLOBAL h);
HGLOBAL GlobalFree(HGLOBAL h);
HFILE _lopen(LPCSTR name, int mode);
HFILE _lcreat(LPCSTR name, int attr);
UINT _lread(HFILE f, void *buf, UINT n);
UINT _lwrite(HFILE f, const void *buf, UINT n);
long _llseek(HFILE f, long off, int origin);
HFILE _lclose(HFILE f);
UINT GetDlgItemText(HWND dlg, int id, LPSTR buf, int max);
BOOL SetDlgItemText(HWND dlg, int id, LPCSTR text);
LRESULT SendDlgItemMessage(HWND dlg, int id, UINT msg, WPARAM w, LPARAM l);
UINT GetDlgItemInt(HWND dlg, int id, BOOL *ok, BOOL sign);
BOOL SetDlgItemInt(HWND dlg, int id, UINT v, BOOL sign);
int DlgDirList(HWND dlg, LPSTR path, int idList, int idStatic, UINT flags);
BOOL DlgDirSelectEx(HWND dlg, LPSTR out, int max, int idList);
UINT GetDriveType(LPCSTR root);
DWORD GetFileAttributes(LPCSTR path);
BOOL MessageBeep(UINT type);
HCURSOR SetCursor(HCURSOR c);

#endif
