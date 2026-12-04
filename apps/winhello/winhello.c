/* winhello: the first GUI program on Neptune.  Windows 3.1 style: a framed window with caption,
 * menu bar, push buttons, a check box, a timer and a MessageBox.  Plain Win16/Win32 source. */
#include <windows.h>

#define IDM_HELLO 100
#define IDM_ABOUT 101
#define IDM_EXIT  102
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
    case WM_TIMER:
        ticks++;
        InvalidateRect(h, 0, FALSE);
        return 0;
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case IDB_CLICK: case IDM_HELLO: clicks++; InvalidateRect(h, 0, TRUE); break;
        case IDB_BOX: case IDM_ABOUT: MessageBox(h, "Neptune OS 0.2.8\nGDI + windowing base", "About winhello", MB_OK); break;
        case IDM_EXIT: DestroyWindow(h); break;
        }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        char buf[64];
        RECT r;
        HDC dc = BeginPaint(h, &ps);
        SetBkMode(dc, TRANSPARENT);
        TextOut(dc, 10, 8, "Hello from Neptune!", 19);
        wsprintf(buf, "clicks: %d   seconds: %d", clicks, ticks);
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
    HMENU bar, file, help;
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN), W = 200, H = 190;
    if (W > sw) W = sw;
    if (H > sh) H = sh;
    wc.style = 0; wc.lpfnWndProc = WndProc; wc.cbClsExtra = wc.cbWndExtra = 0; wc.hInstance = inst;
    wc.hIcon = 0; wc.hCursor = 0; wc.hbrBackground = COLOR_WINDOW + 1; wc.lpszMenuName = 0; wc.lpszClassName = "WinHello";
    RegisterClass(&wc);
    bar = CreateMenu(); file = CreatePopupMenu(); help = CreatePopupMenu();
    AppendMenu(file, MF_STRING, IDM_HELLO, "Hello");
    AppendMenu(file, MF_SEPARATOR, 0, 0);
    AppendMenu(file, MF_STRING, IDM_EXIT, "Exit");
    AppendMenu(help, MF_STRING, IDM_ABOUT, "About...");
    AppendMenu(bar, MF_POPUP, (UINT)file, "File");
    AppendMenu(bar, MF_POPUP, (UINT)help, "Help");
    hmain = CreateWindow("WinHello", "WinHello", WS_OVERLAPPEDWINDOW | WS_VISIBLE, (sw - W) / 2, (sh - H) / 4, W, H, 0, bar, inst, 0);
    if (!hmain) return 1;
    ShowWindow(hmain, show);
    UpdateWindow(hmain);
    while (GetMessage(&m, 0, 0, 0)) { TranslateMessage(&m); DispatchMessage(&m); }
    return (int)m.wParam;
}
