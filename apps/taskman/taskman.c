/* taskman: the Task Manager.  Applications = the top-level windows (Switch To, End Task); Processes = what the
 * kernel runs (End Process).  The lists refresh every two seconds and keep their selection. */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "taskman.h"

void rc_init(void);
int NtQuerySystemInformation();
int NtOpenProcess();
int NtTerminateProcess();
int NtClose();

typedef struct { unsigned ProcessId, ParentId, ThreadCount, PrivatePages; char ImageName[32]; } PROCENT;
#define SystemProcessInformation 5

static HWND hmain, htasks, hprocs, hswitch, hend, htile, hkill, hl1, hl2;
static unsigned sel_pid;
static HWND sel_task;

static void refresh_tasks(void)
{
    HWND w;
    int idx, want = -1;
    SendMessage(htasks, LB_RESETCONTENT, 0, 0);
    for (w = GetWindow(GetDesktopWindow(), GW_CHILD); w; w = GetWindow(w, GW_HWNDNEXT)) {
        char t[80];
        if (w == hmain || !IsWindowVisible(w) || (GetWindowLong(w, GWL_STYLE) & WS_CHILD)) continue;
        t[0] = 0;
        GetWindowText(w, t, sizeof t);
        if (!t[0]) continue;
        idx = (int)SendMessage(htasks, LB_ADDSTRING, 0, (LPARAM)t);
        SendMessage(htasks, LB_SETITEMDATA, idx, (LPARAM)w);
        if (w == sel_task) want = idx;
    }
    if (want >= 0) SendMessage(htasks, LB_SETCURSEL, want, 0);
}
static void refresh_procs(void)
{
    static PROCENT p[24];
    int used = 0, n, i, want = -1;
    SendMessage(hprocs, LB_RESETCONTENT, 0, 0);
    NtQuerySystemInformation(SystemProcessInformation, p, sizeof p, &used);
    n = used / (int)sizeof(p[0]);
    for (i = 0; i < n; i++) {
        char t[80];
        int idx;
        wsprintf(t, "%4u %-12s %5uK %u", p[i].ProcessId, p[i].ImageName, p[i].PrivatePages * 4, p[i].ThreadCount);
        idx = (int)SendMessage(hprocs, LB_ADDSTRING, 0, (LPARAM)t);
        SendMessage(hprocs, LB_SETITEMDATA, idx, (LPARAM)p[i].ProcessId);
        if (p[i].ProcessId == sel_pid) want = idx;
    }
    if (want >= 0) SendMessage(hprocs, LB_SETCURSEL, want, 0);
}
static void refresh(void) { refresh_tasks(); refresh_procs(); }
static void layout(void)
{
    RECT r;
    int W, H, bh = 24, lh = 16, gap = 4;
    GetClientRect(hmain, &r);
    W = r.right; H = r.bottom;
    if (W >= 400) {                                  /* side by side */
        int cw = (W - 3 * gap) / 2, lx = gap, rx = 2 * gap + cw, ly = gap + lh, lbh = H - ly - bh - 2 * gap;
        MoveWindow(hl1, lx, gap, cw, lh, TRUE);
        MoveWindow(htasks, lx, ly, cw, lbh, TRUE);
        MoveWindow(hswitch, lx, ly + lbh + gap, cw / 3 - 2, bh, TRUE);
        MoveWindow(hend, lx + cw / 3, ly + lbh + gap, cw / 3 - 2, bh, TRUE);
        MoveWindow(htile, lx + 2 * (cw / 3), ly + lbh + gap, cw - 2 * (cw / 3), bh, TRUE);
        MoveWindow(hl2, rx, gap, cw, lh, TRUE);
        MoveWindow(hprocs, rx, ly, cw, lbh, TRUE);
        MoveWindow(hkill, rx, ly + lbh + gap, cw / 2, bh, TRUE);
    } else {                                         /* stacked: the tiled half screen */
        int half = (H - 4 * gap - 2 * lh - 2 * bh) / 2, y = gap, cw = W - 2 * gap;
        MoveWindow(hl1, gap, y, cw, lh, TRUE); y += lh;
        MoveWindow(htasks, gap, y, cw, half, TRUE); y += half + gap;
        MoveWindow(hswitch, gap, y, cw / 3 - 2, bh, TRUE);
        MoveWindow(hend, gap + cw / 3, y, cw / 3 - 2, bh, TRUE);
        MoveWindow(htile, gap + 2 * (cw / 3), y, cw - 2 * (cw / 3), bh, TRUE); y += bh + gap;
        MoveWindow(hl2, gap, y, cw, lh, TRUE); y += lh;
        MoveWindow(hprocs, gap, y, cw, half, TRUE); y += half + gap;
        MoveWindow(hkill, gap, y, cw / 2, bh, TRUE);
    }
}
static HWND child(const char *cls, const char *text, DWORD style, int id, HWND parent)
{
    return CreateWindow(cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, parent, (HMENU)id, 0, 0);
}
static LRESULT FAR PASCAL TmProc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_CREATE:
        hl1 = child("STATIC", "Applications", 0, IDC_LTASKS, h);
        hl2 = child("STATIC", "Processes", 0, IDC_LPROCS, h);
        htasks = child("LISTBOX", "", WS_BORDER | WS_VSCROLL | LBS_NOTIFY, IDC_TASKS, h);
        hprocs = child("LISTBOX", "", WS_BORDER | WS_VSCROLL | LBS_NOTIFY | 0x8000L, IDC_PROCS, h);
        hswitch = child("BUTTON", "Switch To", BS_PUSHBUTTON, IDC_SWITCH, h);
        hend = child("BUTTON", "End Task", BS_PUSHBUTTON, IDC_ENDTASK, h);
        htile = child("BUTTON", "Swap", BS_PUSHBUTTON, IDC_TILE, h);
        hkill = child("BUTTON", "End Process", BS_PUSHBUTTON, IDC_KILL, h);
        SetTimer(h, 1, 2000, 0);
        return 0;
    case WM_SIZE: layout(); return 0;
    case WM_TIMER: refresh(); return 0;
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case IDC_TASKS:
            if (HIWORD(w) == LBN_SELCHANGE || HIWORD(w) == LBN_DBLCLK) {
                int i = (int)SendMessage(htasks, LB_GETCURSEL, 0, 0);
                sel_task = i >= 0 ? (HWND)SendMessage(htasks, LB_GETITEMDATA, i, 0) : 0;
                if (HIWORD(w) == LBN_DBLCLK && sel_task) { BringWindowToTop(sel_task); SetActiveWindow(sel_task); }
            }
            break;
        case IDC_PROCS:
            if (HIWORD(w) == LBN_SELCHANGE) {
                int i = (int)SendMessage(hprocs, LB_GETCURSEL, 0, 0);
                sel_pid = i >= 0 ? (unsigned)SendMessage(hprocs, LB_GETITEMDATA, i, 0) : 0;
            }
            break;
        case IDC_SWITCH: if (sel_task && IsWindow(sel_task)) { BringWindowToTop(sel_task); SetActiveWindow(sel_task); } break;
        case IDC_ENDTASK: if (sel_task && IsWindow(sel_task)) PostMessage(sel_task, WM_CLOSE, 0, 0); refresh_tasks(); break;
        case IDC_TILE: TileCommand(TILE_SWAP); break;
        case IDC_KILL:
            if (sel_pid > 4 && MessageBox(h, "Ending a process can lose its unsaved work. End it?", "Task Manager", MB_YESNO) == IDYES) {
                int hp = 0;
                unsigned pid = sel_pid;
                if (NtOpenProcess(&hp, 0, 0, &pid) >= 0) { NtTerminateProcess(hp, 1); NtClose(hp); }
                sel_pid = 0;
                refresh_procs();
            }
            break;
        case IDM_REFRESH: refresh(); break;
        case IDM_EXIT: DestroyWindow(h); break;
        case IDM_ABOUT: MessageBox(h, "Task Manager for Neptune 0.3.4", "About Task Manager", MB_OK); break;
        }
        return 0;
    case WM_DESTROY: KillTimer(h, 1); PostQuitMessage(0); return 0;
    }
    return DefWindowProc(h, msg, w, l);
}
int WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    WNDCLASS wc;
    MSG m;
    rc_init();
    wc.style = 0; wc.lpfnWndProc = TmProc; wc.cbClsExtra = wc.cbWndExtra = 0; wc.hInstance = inst;
    wc.hIcon = LoadIcon(inst, MAKEINTRESOURCE(IDI_APP)); wc.hCursor = 0; wc.hbrBackground = COLOR_BTNFACE + 1; wc.lpszMenuName = 0; wc.lpszClassName = "TaskManager";
    RegisterClass(&wc);
    hmain = CreateWindow("TaskManager", "Task Manager", WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                         0, LoadMenu(inst, MAKEINTRESOURCE(IDR_MAIN)), inst, 0);
    if (!hmain) return 1;
    ShowWindow(hmain, show);
    UpdateWindow(hmain);
    layout();
    refresh();
    while (GetMessage(&m, 0, 0, 0)) { TranslateMessage(&m); DispatchMessage(&m); }
    return (int)m.wParam;
}
