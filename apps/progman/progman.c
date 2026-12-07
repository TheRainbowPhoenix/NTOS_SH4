/* progman: the Program Manager, the desktop of Neptune.  A grid of program icons; touching one starts it as a
 * process of its own (WinExec).  It is an ordinary tiled application: another program takes the second cell,
 * Swap and Resize work as everywhere, and the on-screen keyboard is just another program in the grid. */
#include <windows.h>
#include "progman.h"

void rc_init(void);

typedef struct { const char *name, *path; int icon; } Item;
static const Item items[] = {
    { "TC32",      "\\TC\\BIN\\TC32.EXE", 200 },
    { "JB32",      "\\TC\\BIN\\JB32.EXE", 201 },
    { "TC",        "\\TC\\BIN\\TC.EXE", 202 },
    { "WinHello",  "\\TC\\EXAMPLES\\WIN\\WINHELLO.EXE", 203 },
    { "GUIDemo",   "\\TC\\BIN\\GUIDEMO.EXE", 204 },
    { "CMD",       "\\TC\\BIN\\CONHOST.EXE", 205 },
    { "RC",        "\\TC\\BIN\\RC.EXE", 206 },
    { "Notepad",   "\\TC\\BIN\\NOTEPAD.EXE", 207 },
    { "Paint",     "\\TC\\BIN\\PAINT.EXE", 208 },
    { "Tasks",     "\\TC\\BIN\\TASKMAN.EXE", 209 },
    { "About",     "\\TC\\BIN\\WINVER.EXE", 210 },
    { "Controls",  "\\TC\\BIN\\CCDEMO.EXE", 211 },
    { "Fileman",   "\\TC\\BIN\\FILEMAN.EXE", 212 },
};
#define NITEMS 13
#define CELL_W 96
#define CELL_H 88

static HWND hmain;
static int sel = -1, cols = 3, top;       /* top: the first row shown */
static char status[64];

static void cell_rect(int i, RECT *r)
{
    r->left = 8 + (i % cols) * CELL_W; r->top = 8 + (i / cols - top) * CELL_H;
    r->right = r->left + CELL_W - 8; r->bottom = r->top + CELL_H - 8;
}
static void draw_icon(HDC dc, const Item *it, int x, int y)
{
    HICON ic = LoadIcon(0, MAKEINTRESOURCE(it->icon));
    if (ic) DrawIcon(dc, x + 4, y, ic);
}
static void draw_cell(HDC dc, int i)
{
    RECT r, lab;
    int hot = i == sel;
    cell_rect(i, &r);
    FillRect(dc, &r, hot ? GetStockObject(BLACK_BRUSH) : GetStockObject(WHITE_BRUSH));
    draw_icon(dc, &items[i], r.left + (r.right - r.left - 40) / 2, r.top + 6);
    lab = r; lab.top = r.top + 44;
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, hot ? 0xFFFFFF : 0);
    DrawText(dc, items[i].name, -1, &lab, DT_CENTER | DT_SINGLELINE | DT_NOPREFIX);
}
static void launch(int i)
{
    int ok = WinExec(items[i].path, SW_SHOWNORMAL) > 31;
    if (!ok) {                                         /* the lean ClassPad image keeps the demos next to NEPTUNE.IMG: H:\NAME.EXE */
        char alt[40];
        const char *b = items[i].path, *q;
        for (q = b; *q; q++) if (*q == '\\') b = q + 1;
        wsprintf(alt, "H:\\%s", b);
        ok = WinExec(alt, SW_SHOWNORMAL) > 31;
    }
    if (ok) wsprintf(status, "Started %s", items[i].name);
    else wsprintf(status, "Cannot start %s", items[i].name);
    {
        RECT r = { 8, 0, 300, 0 };
        GetClientRect(hmain, &r);
        r.top = r.bottom - 20;
        InvalidateRect(hmain, &r, FALSE);
    }
}
static BOOL FAR PASCAL RunProc(HWND d, UINT msg, WPARAM w, LPARAM l)
{
    if (msg == WM_INITDIALOG) { SetFocus(GetDlgItem(d, IDC_CMD)); return 1; }
    if (msg == WM_COMMAND && LOWORD(w) == IDOK) {
        char cmd[96];
        GetWindowText(GetDlgItem(d, IDC_CMD), cmd, sizeof cmd);
        if (cmd[0]) WinExec(cmd, SW_SHOWNORMAL);
    }
    return 0;
}
static int rows_all(void) { return (NITEMS + cols - 1) / cols; }
static int rows_vis(HWND h) { RECT r; int n; GetClientRect(h, &r); n = (r.bottom - 20 - 8) / CELL_H; return n < 1 ? 1 : n; }
static void bars(HWND h)
{
    SCROLLINFO si;
    int rv = rows_vis(h), ra = rows_all();
    if (top > ra - rv) top = ra - rv;
    if (top < 0) top = 0;
    si.cbSize = sizeof si; si.fMask = SIF_ALL | SIF_DISABLENOSCROLL; si.nMin = 0; si.nMax = ra - 1; si.nPage = (UINT)rv; si.nPos = top; si.nTrackPos = 0;
    SetScrollInfo(h, SB_VERT, &si, TRUE);
}
static LRESULT FAR PASCAL PmProc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_SIZE: {
        RECT r;
        GetClientRect(h, &r);
        cols = r.right / CELL_W;
        if (cols < 1) cols = 1;
        bars(h);
        InvalidateRect(h, 0, TRUE);
        return 0;
    }
    case WM_VSCROLL: {
        int code = LOWORD(w), t = top, rv = rows_vis(h);
        if (code == SB_LINEUP) t--; else if (code == SB_LINEDOWN) t++;
        else if (code == SB_PAGEUP) t -= rv; else if (code == SB_PAGEDOWN) t += rv;
        else if (code == SB_THUMBTRACK || code == SB_THUMBPOSITION) t = (int)((unsigned)w >> 16);
        top = t;
        bars(h);
        InvalidateRect(h, 0, TRUE);
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        RECT r, u;
        int i;
        HDC dc = BeginPaint(h, &ps);
        for (i = 0; i < NITEMS; i++) {
            cell_rect(i, &r);
            if (IntersectRect(&u, &r, &ps.rcPaint)) draw_cell(dc, i);
        }
        GetClientRect(h, &r);
        r.top = r.bottom - 20;
        if (IntersectRect(&u, &r, &ps.rcPaint)) {
            SetBkMode(dc, OPAQUE);
            SetBkColor(dc, GetSysColor(COLOR_WINDOW));
            TextOut(dc, 8, r.top + 2, status, (int)strlen(status));
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int i, old = sel;
        POINT p;
        RECT r;
        p.x = (short)LOWORD(l); p.y = (short)HIWORD(l);
        sel = -1;
        for (i = 0; i < NITEMS; i++) { cell_rect(i, &r); if (PtInRect(&r, p)) sel = i; }
        if (old >= 0) { cell_rect(old, &r); InvalidateRect(h, &r, FALSE); }
        if (sel >= 0) { cell_rect(sel, &r); InvalidateRect(h, &r, FALSE); }
        return 0;
    }
    case WM_LBUTTONUP: {
        int i = sel;
        RECT r;
        if (i >= 0) {
            sel = -1;
            cell_rect(i, &r);
            InvalidateRect(h, &r, FALSE);
            UpdateWindow(h);
            launch(i);
        }
        return 0;
    }
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case IDM_RUN: DialogBox(0, MAKEINTRESOURCE(IDD_RUN), h, RunProc); break;
        case IDM_LOGOFF:
            if (MessageBox(h, "Log off this session?", "Log Off", MB_YESNO) == IDYES) { WinExec("\\TC\\BIN\\LOGON.EXE", 1); DestroyWindow(h); }
            break;
        case IDM_EXIT: DestroyWindow(h); break;
        case IDM_SWAP: TileCommand(TILE_SWAP); break;
        case IDM_RESIZE: TileCommand(TILE_RESIZE); break;
        case IDM_KEYBD: TileCommand(TILE_KEYBOARD); break;
        case IDM_ABOUT: MessageBox(h, "Neptune Program Manager 0.3.4", "Program Manager", MB_OK); break;
        }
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
    rc_init();
    wc.style = 0; wc.lpfnWndProc = PmProc; wc.cbClsExtra = wc.cbWndExtra = 0; wc.hInstance = inst;
    wc.hIcon = 0; wc.hCursor = 0; wc.hbrBackground = COLOR_WINDOW + 1; wc.lpszMenuName = 0; wc.lpszClassName = "Progman";
    RegisterClass(&wc);
    hmain = CreateWindow("Progman", "Program Manager", WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_VSCROLL, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, 0, LoadMenu(inst, MAKEINTRESOURCE(IDR_MAIN)), inst, 0);
    if (!hmain) return 1;
    ShowWindow(hmain, show);
    UpdateWindow(hmain);
    while (GetMessage(&m, 0, 0, 0)) { TranslateMessage(&m); DispatchMessage(&m); }
    return (int)m.wParam;
}
