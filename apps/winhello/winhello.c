/* winhello: the first GUI program on Neptune.  Windows 3.1 style: a framed window with caption,
 * menu bar, push buttons, a check box, a timer and a MessageBox.  Plain Win16/Win32 source. */
#include <windows.h>
#include "winhello.h"

void rc_init(void);                     /* from winhelloRC.c, written by RC from winhello.rc */
#define IDB_CLICK 201
#define IDB_BOX   202
#define IDB_CHECK 203

static int clicks, ticks;
static HWND hmain;

static LRESULT FAR PASCAL WndProc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_CREATE:
        CreateWindow("BUTTON", "Click me", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 10, 70, 80, 24, h, (HMENU)IDB_CLICK, 0, 0);
        CreateWindow("BUTTON", "Message", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 100, 70, 80, 24, h, (HMENU)IDB_BOX, 0, 0);
        CreateWindow("BUTTON", "Check me", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 10, 100, 100, 18, h, (HMENU)IDB_CHECK, 0, 0);
        SetTimer(h, 1, 1000, 0);
        return 0;
    case WM_TIMER: {
        RECT r;
        ticks++;
        r.left = 10; r.top = 28; r.right = 190; r.bottom = 44;     /* only the counter line is repainted */
        InvalidateRect(h, &r, FALSE);
        return 0;
    }
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case IDB_CLICK: case IDM_HELLO: clicks++; InvalidateRect(h, 0, TRUE); break;
        case IDB_BOX: MessageBox(h, "A message box spans the screen and breaks the tiling.", "winhello", MB_OKCANCEL); break;
        case IDM_ABOUT: DialogBox(0, MAKEINTRESOURCE(IDD_ABOUT), h, 0); break;
        case IDM_EXIT: DestroyWindow(h); break;
        }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        char buf[64];
        RECT r;
        HDC dc = BeginPaint(h, &ps);
        SetBkMode(dc, OPAQUE);                       /* opaque text overwrites its old self: no erase needed */
        SetBkColor(dc, GetSysColor(COLOR_WINDOW));
        LoadString(0, IDS_HELLO, buf, sizeof buf);
        strcat(buf, "   ");
        TextOut(dc, 10, 8, buf, (int)strlen(buf));
        DrawIcon(dc, GetSystemMetrics(SM_CXSCREEN) - 40, 6, LoadIcon(0, MAKEINTRESOURCE(IDI_APP)));
        wsprintf(buf, "clicks: %d   seconds: %d          ", clicks, ticks);
        TextOut(dc, 10, 28, buf, (int)strlen(buf));
        r.left = 10; r.top = 46; r.right = 170; r.bottom = 62;
        Rectangle(dc, r.left, r.top, r.right, r.bottom);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_DESTROY:
        KillTimer(h, 1);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(h, msg, w, l);
}

int WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    WNDCLASS wc;
    MSG m;
    HMENU bar;
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN), W = 200, H = 190;
    if (W > sw) W = sw;
    if (H > sh) H = sh;
    wc.style = 0; wc.lpfnWndProc = WndProc; wc.cbClsExtra = wc.cbWndExtra = 0; wc.hInstance = inst;
    wc.hIcon = 0; wc.hCursor = 0; wc.hbrBackground = COLOR_WINDOW + 1; wc.lpszMenuName = 0; wc.lpszClassName = "WinHello";
    RegisterClass(&wc);
    rc_init();
    bar = LoadMenu(inst, MAKEINTRESOURCE(IDR_MAIN));
    hmain = CreateWindow("WinHello", "WinHello", WS_OVERLAPPEDWINDOW | WS_VISIBLE, (sw - W) / 2, (sh - H) / 4, W, H, 0, bar, inst, 0);
    if (!hmain) return 1;
    ShowWindow(hmain, show);
    UpdateWindow(hmain);
    while (GetMessage(&m, 0, 0, 0)) { TranslateMessage(&m); DispatchMessage(&m); }
    return (int)m.wParam;
}
