/* The interface between win32k.sys (GDI engine + window manager) and its clients
 * (user32/gdi32 in lib/w32).  Programs never include this file; they use <windows.h>.
 *
 * One device, \Device\Win32k (\??\WIN32K), one IOCTL: a "system service" number and up to
 * eight word arguments.  This is the shape of NT's shadow service table (NtUser*, NtGdi*)
 * without a second trap table.  Pointers in arguments are user addresses the driver reads
 * and writes directly (one address space). */
#pragma once
#define IOCTL_W32_CALL 0x00030001u

/* pointer-sized words: 32 bits on the SH4, 64 on the host simulator */
typedef unsigned long W32_ARG;
typedef long W32_RES;
typedef struct { unsigned Service; W32_RES Result; W32_ARG Arg[8]; } W32_CALL;

typedef struct { int left, top, right, bottom; } W32_RECT;
typedef struct { int x, y; } W32_POINT;
/* the message record handed to the client: the Win16/Win32 MSG layout */
typedef struct { unsigned hwnd, message; W32_ARG wParam, lParam; unsigned time; int ptx, pty; } W32_MSG;

typedef struct {
    unsigned Style, ExStyle;
    unsigned ClassAtom;
    int X, Y, Width, Height;
    unsigned Parent, Menu, Instance;
    W32_ARG WndProc;                /* user-mode address of the class window procedure */
    char Title[48];
} W32_CREATE;

typedef struct {                    /* RegisterClass */
    unsigned Style;
    W32_ARG WndProc;
    int ClsExtra, WndExtra;
    unsigned Instance, Icon, Cursor, Background;
    char Name[32];
} W32_CLASS;

typedef struct { unsigned Hdc; int Erase; W32_RECT Paint; } W32_PAINT;
typedef struct {                    /* GetTextMetrics */
    int Height, Ascent, Descent, InternalLeading, ExternalLeading, AveCharWidth, MaxCharWidth;
} W32_TEXTMETRIC;

/* non-client geometry, relative to the window's top-left corner (the window DC's origin) */
typedef struct {
    W32_RECT Window, Client;       /* Window: 0,0,w,h */
    W32_RECT Caption, SysMenu, MinBox, MaxBox, MenuBar, VScroll, HScroll;
    int Frame, Border, Active, Zoomed, Iconic, Style, ExStyle, HasMenu, CanMove, CanSize;
} W32_NCINFO;

enum {
    W32_Nop = 0,
    /* ---- GDI (NtGdi*) ---- */
    W32_GetStockObject, W32_CreatePen, W32_CreateSolidBrush, W32_CreatePatternBrush, W32_CreateFont,
    W32_CreateCompatibleBitmap, W32_CreateBitmap, W32_CreateRectRgn, W32_DeleteObject, W32_SelectObject,
    W32_CreateCompatibleDC, W32_DeleteDC, W32_SetBkColor, W32_SetTextColor, W32_SetBkMode, W32_SetROP2,
    W32_SetTextAlign, W32_MoveTo, W32_LineTo, W32_Rectangle, W32_Ellipse, W32_SetPixel, W32_GetPixel,
    W32_PatBlt, W32_BitBlt, W32_StretchBlt, W32_FillRect, W32_FrameRect, W32_InvertRect,
    W32_TextOut, W32_ExtTextOut, W32_GetTextMetrics, W32_GetTextExtent, W32_SelectClipRect,
    W32_IntersectClipRect, W32_ExcludeClipRect, W32_GetClipBox, W32_SetViewportOrg, W32_GetViewportOrg,
    W32_GetDeviceCaps, W32_GetCurrentPosition, W32_SaveDC, W32_RestoreDC, W32_Polyline, W32_Polygon,
    W32_GetBitmapInfo, W32_SetBitmapBits, W32_RoundRect, W32_GetObjectInfo,
    /* ---- USER (NtUser*) ---- */
    W32_RegisterClass, W32_UnregisterClass, W32_FindClass, W32_GetClassInfo,
    W32_CreateWindow, W32_DestroyWindow, W32_ShowWindow, W32_SetWindowPos, W32_GetWindowRect,
    W32_GetClientRect, W32_SetWindowText, W32_GetWindowText, W32_SetParent, W32_GetWindow,
    W32_IsWindow, W32_EnableWindow, W32_SetFocus, W32_GetFocus, W32_SetActiveWindow,
    W32_GetActiveWindow, W32_SetCapture, W32_ReleaseCapture, W32_InvalidateRect, W32_ValidateRect,
    W32_BeginPaint, W32_EndPaint, W32_GetDC, W32_ReleaseDC, W32_GetUpdateRect,
    W32_GetMessage, W32_PostMessage, W32_PostQuit, W32_GetWindowLong, W32_SetWindowLong,
    W32_GetClassLong, W32_SetTimer, W32_KillTimer, W32_ClientToScreen, W32_ScreenToClient,
    W32_WindowFromPoint, W32_GetSystemMetrics, W32_GetWindowInfo, W32_HitTest, W32_ScrollWindow,
    W32_GetKeyState, W32_GetTickCount, W32_SetDisplayMode, W32_WindowThread, W32_GetCurrentThread,
    W32_GetDesktopWindow, W32_BringToTop, W32_SetCursorPos, W32_MapPoint, W32_TileCommand, W32_DrawBits, W32_GetCharWidths, W32_PostKey, W32_ReserveWorkArea,
    W32_Count
};

/* system metrics (the SM_* of windows.h come from here) */
enum {
    SMX_CXSCREEN, SMX_CYSCREEN, SMX_CXVSCROLL, SMX_CYHSCROLL, SMX_CYCAPTION, SMX_CXBORDER,
    SMX_CYBORDER, SMX_CXDLGFRAME, SMX_CYDLGFRAME, SMX_CYVTHUMB, SMX_CXHTHUMB, SMX_CXICON, SMX_CYICON,
    SMX_CXCURSOR, SMX_CYCURSOR, SMX_CYMENU, SMX_CXFULLSCREEN, SMX_CYFULLSCREEN, SMX_CXFRAME,
    SMX_CYFRAME, SMX_CXMIN, SMX_CYMIN, SMX_CXSIZE, SMX_CYSIZE, SMX_PORTRAIT, SMX_WORKX, SMX_WORKY,
    SMX_COUNT
};
/* what the window manager policy decides for a window (see win32k/wm.h) */
enum { W32_POLICY_WIN31, W32_POLICY_PHONE, W32_POLICY_TILE };
