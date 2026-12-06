/* logon: the graphical session manager.  Pick a user, type the password, and the desktop (progman) starts for that
   user; the name goes to \Windows\USER.TXT, which About and Notepad read.  Accounts live in \Windows\USERS.TXT,
   one "name:password" per line, created with defaults on first run.  This is session bookkeeping, not kernel
   security: the kernel still runs everything as the one built-in token. */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "logon.h"

void rc_init(void);
#define MAXU 8
static char uname[MAXU][24], upass[MAXU][24];
static int nu;
static HWND hmain, hlist, hpass, hok, hshut;
static char msg[48];

static void load_users(void)
{
    FILE *f = fopen("\\Windows\\USERS.TXT", "rb");
    char buf[400];
    int n = 0, i = 0;
    nu = 0;
    if (f) { n = (int)fread(buf, 1, sizeof buf - 1, f); fclose(f); }
    if (n <= 0) {
        strcpy(buf, "Administrator:\nPhoebe:neptune\nGuest:\n");
        n = (int)strlen(buf);
        f = fopen("\\Windows\\USERS.TXT", "wb");
        if (f) { fwrite(buf, 1, n, f); fclose(f); }
    }
    buf[n] = 0;
    while (i < n && nu < MAXU) {
        int a = 0, b = 0;
        while (i < n && buf[i] != ':' && buf[i] != '\n' && a < 23) uname[nu][a++] = buf[i++];
        if (i < n && buf[i] == ':') { i++; while (i < n && buf[i] != '\n' && buf[i] != '\r' && b < 23) upass[nu][b++] = buf[i++]; }
        uname[nu][a] = 0; upass[nu][b] = 0;
        while (i < n && buf[i] != '\n') i++;
        i++;
        if (a) nu++;
    }
}
static void try_login(HWND h)
{
    char p[40];
    int s = (int)SendMessage(hlist, LB_GETCURSEL, 0, 0);
    FILE *f;
    if (s < 0 || s >= nu) { strcpy(msg, "Select a user."); InvalidateRect(h, 0, TRUE); return; }
    GetWindowText(hpass, p, sizeof p);
    if (strcmp(p, upass[s]) != 0) {
        strcpy(msg, "Incorrect password.");
        SetWindowText(hpass, "");
        InvalidateRect(h, 0, TRUE);
        return;
    }
    f = fopen("\\Windows\\USER.TXT", "wb");
    if (f) { fwrite(uname[s], 1, strlen(uname[s]), f); fclose(f); }
    WinExec("\\TC\\BIN\\PROGMAN.EXE", SW_SHOWNORMAL);
    DestroyWindow(h);
}
static LRESULT FAR PASCAL LgProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    switch (m) {
    case WM_CREATE: {
        int i;
        hlist = CreateWindow("LISTBOX", "", WS_CHILD | WS_VISIBLE | WS_BORDER, 0, 0, 10, 10, h, (HMENU)IDC_USERS, 0, 0);
        hpass = CreateWindow("EDIT", "", WS_CHILD | WS_VISIBLE | ES_PASSWORD, 0, 0, 10, 10, h, (HMENU)IDC_PASS, 0, 0);
        hok = CreateWindow("BUTTON", "Log On", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 0, 0, 10, 10, h, (HMENU)IDM_OK, 0, 0);
        hshut = CreateWindow("BUTTON", "Shut Down", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 10, 10, h, (HMENU)IDM_SHUT, 0, 0);
        for (i = 0; i < nu; i++) SendMessage(hlist, LB_ADDSTRING, 0, (LPARAM)uname[i]);
        SendMessage(hlist, LB_SETCURSEL, 0, 0);
        return 0;
    }
    case WM_SIZE: {
        RECT r;
        GetClientRect(h, &r);
        MoveWindow(hlist, 10, 54, r.right - 20, r.bottom - 150 > 40 ? r.bottom - 150 : 40, TRUE);
        MoveWindow(hpass, 90, r.bottom - 84, r.right - 100, 20, TRUE);
        MoveWindow(hok, 10, r.bottom - 50, r.right / 2 - 15, 26, TRUE);
        MoveWindow(hshut, r.right / 2 + 5, r.bottom - 50, r.right / 2 - 15, 26, TRUE);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(w) == IDM_OK || LOWORD(w) == IDOK) try_login(h);
        else if (LOWORD(w) == IDM_SHUT) DestroyWindow(h);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        RECT r;
        HDC dc = BeginPaint(h, &ps);
        GetClientRect(h, &r);
        SetBkMode(dc, TRANSPARENT);
        DrawIcon(dc, 10, 8, LoadIcon(0, MAKEINTRESOURCE(IDI_APP)));
        TextOut(dc, 54, 10, "Welcome to Neptune", 18);
        TextOut(dc, 54, 28, "Select a user and log on", 24);
        TextOut(dc, 10, r.bottom - 82, "Password:", 9);
        if (msg[0]) TextOut(dc, 10, r.bottom - 18, msg, (int)strlen(msg));
        EndPaint(h, &ps);
        return 0;
    }
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProc(h, m, w, l);
}
int WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    WNDCLASS wc;
    MSG m;
    rc_init();
    load_users();
    wc.style = 0; wc.lpfnWndProc = LgProc; wc.cbClsExtra = wc.cbWndExtra = 0; wc.hInstance = inst;
    wc.hIcon = 0; wc.hCursor = 0; wc.hbrBackground = COLOR_BTNFACE + 1; wc.lpszMenuName = 0; wc.lpszClassName = "Logon";
    RegisterClass(&wc);
    hmain = CreateWindow("Logon", "Log On to Neptune", WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, 0, 0, inst, 0);
    if (!hmain) return 1;
    ShowWindow(hmain, show);
    UpdateWindow(hmain);
    while (GetMessage(&m, 0, 0, 0)) { TranslateMessage(&m); DispatchMessage(&m); }
    return (int)m.wParam;
}
