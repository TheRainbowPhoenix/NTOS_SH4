/* wintile: three top-level windows in one process, to exercise the tiled window manager
 * (new window -> split, a third replaces the active cell, Swap and Resize through the buttons). */
#include <windows.h>

#define IDB_SWAP 1
#define IDB_FULL 2
#define IDB_DLG  3
static const char *names[3] = { "Notes", "Graph", "Calc" };

static LRESULT FAR PASCAL TileProc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_CREATE:
        CreateWindow("BUTTON", "Swap", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 6, 28, 56, 22, h, (HMENU)IDB_SWAP, 0, 0);
        CreateWindow("BUTTON", "Resize", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 68, 28, 56, 22, h, (HMENU)IDB_FULL, 0, 0);
        CreateWindow("BUTTON", "Dialog", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 130, 28, 56, 22, h, (HMENU)IDB_DLG, 0, 0);
        return 0;
    case WM_COMMAND:
        if (LOWORD(w) == IDB_SWAP) TileCommand(TILE_SWAP);
        else if (LOWORD(w) == IDB_FULL) TileCommand(TILE_RESIZE);
        else if (LOWORD(w) == IDB_DLG) MessageBox(h, "A dialog breaks the tiling and spans the screen.", "Dialog", MB_OKCANCEL);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        char t[64];
        RECT r;
        HDC dc = BeginPaint(h, &ps);
        GetWindowText(h, t, sizeof t);
        SetBkMode(dc, TRANSPARENT);
        TextOut(dc, 6, 6, t, (int)strlen(t));
        GetClientRect(h, &r);
        wsprintf(t, "client %d x %d", r.right, r.bottom);
        TextOut(dc, 6, 60, t, (int)strlen(t));
        EndPaint(h, &ps);
        return 0;
    }
    case WM_SIZE:
        InvalidateRect(h, 0, TRUE);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(h, msg, w, l);
}

int WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    WNDCLASS wc;
    MSG m;
    int i;
    wc.style = 0; wc.lpfnWndProc = TileProc; wc.cbClsExtra = wc.cbWndExtra = 0; wc.hInstance = inst;
    wc.hIcon = 0; wc.hCursor = 0; wc.hbrBackground = COLOR_WINDOW + 1; wc.lpszMenuName = 0; wc.lpszClassName = "WinTile";
    RegisterClass(&wc);
    for (i = 0; i < 3; i++) {
        HWND h = CreateWindow("WinTile", names[i], WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, 0, 0, inst, 0);
        if (!h) return 1;
        ShowWindow(h, show);
        UpdateWindow(h);
        if (i < 2) { /* let the first two settle before the third arrives */ }
    }
    while (GetMessage(&m, 0, 0, 0)) { TranslateMessage(&m); DispatchMessage(&m); }
    return (int)m.wParam;
}
