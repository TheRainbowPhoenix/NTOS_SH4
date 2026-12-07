/* winver: "About Neptune".  Product, version, the signed-in user, memory and uptime. */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "winver.h"
#include "logo.h"

void rc_init(void);
int NtQuerySystemInformation();
typedef struct { unsigned PageSize, PhysicalPages, FreePages, PoolBytes, ProcessCount, TickCount, KernelPages; char BoardName[32]; } BASICINFO;

static HWND hmain, hok, hbar;
static char user[40] = "Administrator";

static void read_user(void)
{
    FILE *f = fopen("\\Windows\\USER.TXT", "rb");
    if (f) {
        int n = (int)fread(user, 1, sizeof user - 1, f);
        fclose(f);
        if (n > 0) { while (n > 0 && (user[n - 1] == '\r' || user[n - 1] == '\n' || user[n - 1] == ' ')) n--; user[n] = 0; }
    }
}
static LRESULT FAR PASCAL VwProc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_CREATE:
        hok = CreateWindow("BUTTON", "OK", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 0, 0, 80, 26, h, (HMENU)IDOKBTN, 0, 0);
        hbar = CreateWindow(PROGRESS_CLASS, "", WS_CHILD | WS_VISIBLE, 14, 204, 200, 14, h, (HMENU)0, 0, 0);
        SendMessage(hbar, PBM_SETRANGE, 0, MAKELONG(0, 100));
        SetTimer(h, 1, 1000, 0);
        return 0;
    case WM_SIZE: {
        RECT r;
        GetClientRect(h, &r);
        MoveWindow(hok, r.right - 92, r.bottom - 36, 80, 26, TRUE);
        MoveWindow(hbar, 14, 204, r.right - 28, 14, TRUE);
        return 0;
    }
    case WM_TIMER: {                    /* only the memory and uptime lines change */
        RECT r;
        GetClientRect(h, &r);
        r.top = 114; r.bottom = 132; r.left = 14; InvalidateRect(h, &r, TRUE);
        GetClientRect(h, &r);
        r.top = 168; r.bottom = 186; r.left = 14; InvalidateRect(h, &r, TRUE);
        return 0;
    }
    case WM_COMMAND: if (LOWORD(w) == IDOKBTN) DestroyWindow(h); return 0;
    case WM_KEYDOWN: if (w == VK_ESCAPE || w == VK_RETURN) DestroyWindow(h); return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        BASICINFO b;
        int used = 0, y = 12, up;
        char t[96];
        memset(&b, 0, sizeof b);
        NtQuerySystemInformation(0, &b, sizeof b, &used);
        SVFDraw(dc, logo_svf, sizeof logo_svf, 12, 10, 64, 64);
        SetBkMode(dc, TRANSPARENT);
        TextOut(dc, 90, y + 6, "Neptune", 7); y += 24;
        TextOut(dc, 90, y, "Operating System", 16); y += 16;
        TextOut(dc, 90, y, "Version 0.3.4 (SH-4)", 20); y += 16;
        TextOut(dc, 90, y, "Copyright (c) Phoebe", 20); y += 28;
        wsprintf(t, "Registered to: %s", user);
        TextOut(dc, 14, y, t, (int)strlen(t)); y += 18;
        wsprintf(t, "Physical memory: %u KiB, free: %u KiB", b.PhysicalPages * (b.PageSize / 1024), b.FreePages * (b.PageSize / 1024));
        TextOut(dc, 14, y, t, (int)strlen(t)); y += 18;
        if (b.PhysicalPages) SendMessage(hbar, PBM_SETPOS, 100 - (int)(b.FreePages * 100 / b.PhysicalPages), 0);
        wsprintf(t, "Board: %s", b.BoardName);
        TextOut(dc, 14, y, t, (int)strlen(t)); y += 18;
        wsprintf(t, "Processes: %u", b.ProcessCount);
        TextOut(dc, 14, y, t, (int)strlen(t)); y += 18;
        up = (int)(GetTickCount() / 1000);
        wsprintf(t, "Uptime: %d:%02d:%02d", up / 3600, up / 60 % 60, up % 60);
        TextOut(dc, 14, y, t, (int)strlen(t));
        EndPaint(h, &ps);
        return 0;
    }
    case WM_DESTROY: KillTimer(h, 1); PostQuitMessage(0); return 0;
    }
    return DefWindowProc(h, msg, w, l);
}
int WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    WNDCLASS wc;
    MSG m;
    rc_init();
    read_user();
    wc.style = 0; wc.lpfnWndProc = VwProc; wc.cbClsExtra = wc.cbWndExtra = 0; wc.hInstance = inst;
    wc.hIcon = 0; wc.hCursor = 0; wc.hbrBackground = COLOR_BTNFACE + 1; wc.lpszMenuName = 0; wc.lpszClassName = "WinVer";
    RegisterClass(&wc);
    hmain = CreateWindow("WinVer", "About Neptune", WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, 0, 0, inst, 0);
    if (!hmain) return 1;
    ShowWindow(hmain, show);
    UpdateWindow(hmain);
    while (GetMessage(&m, 0, 0, 0)) { TranslateMessage(&m); DispatchMessage(&m); }
    return (int)m.wParam;
}
