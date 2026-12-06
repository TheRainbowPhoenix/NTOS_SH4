/* notepad: the plain text editor.  A multi-line EDIT control fills the window; File, Edit and Search work on it.
 * Text files are read with CR LF turned into LF and written back with CR LF. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "notepad.h"

void rc_init(void);

static HWND hmain, hed;
static char path[128];
static char find_text[64];
static int find_from;

static void set_title(void)
{
    char t[160];
    const char *n = path[0] ? path : "(Untitled)";
    const char *s = strrchr(n, '\\');
    wsprintf(t, "Notepad - %s", s ? s + 1 : n);
    SetWindowText(hmain, t);
}
static int dirty(void) { return (int)SendMessage(hed, EM_GETMODIFY, 0, 0); }
static void layout(void)
{
    RECT r;
    GetClientRect(hmain, &r);
    if (hed) MoveWindow(hed, 0, 0, r.right, r.bottom, TRUE);
}
/* 1 = go on, 0 = the user cancelled */
static int save_changes(void)
{
    int a;
    if (!dirty()) return 1;
    a = MessageBox(hmain, "The text has changed. Save the changes?", "Notepad", MB_YESNOCANCEL);
    if (a == IDCANCEL) return 0;
    if (a == IDYES) {
        SendMessage(hmain, WM_COMMAND, IDM_SAVE, 0);
        return !dirty();
    }
    return 1;
}
static int load(const char *name)
{
    FILE *f = fopen(name, "rb");
    long n;
    char *buf;
    if (!f) { MessageBox(hmain, "The file could not be opened.", "Notepad", MB_OK); return 0; }
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n > 59000L) n = 59000L;
    buf = (char *)malloc(n + 1);
    if (!buf) { fclose(f); return 0; }
    n = (long)fread(buf, 1, n, f);
    fclose(f);
    buf[n] = 0;
    SendMessage(hed, WM_SETTEXT, 0, (LPARAM)buf);        /* the control drops the CRs */
    free(buf);
    strncpy(path, name, sizeof path - 1);
    set_title();
    return 1;
}
static int store(const char *name)
{
    FILE *f;
    int n = (int)SendMessage(hed, WM_GETTEXTLENGTH, 0, 0), i;
    char *buf = (char *)malloc(n + 2);
    if (!buf) return 0;
    SendMessage(hed, WM_GETTEXT, n + 1, (LPARAM)buf);
    f = fopen(name, "wb");
    if (!f) { free(buf); MessageBox(hmain, "The file could not be saved.", "Notepad", MB_OK); return 0; }
    for (i = 0; i < n; i++) {
        if (buf[i] == '\n') fputc('\r', f);
        fputc(buf[i], f);
    }
    fclose(f);
    free(buf);
    strncpy(path, name, sizeof path - 1);
    SendMessage(hed, EM_SETMODIFY, 0, 0);
    set_title();
    return 1;
}
static void do_find(int again)
{
    int n, len = (int)strlen(find_text), i, sa, sb;
    char *buf;
    if (!len) return;
    n = (int)SendMessage(hed, WM_GETTEXTLENGTH, 0, 0);
    buf = (char *)malloc(n + 2);
    if (!buf) return;
    SendMessage(hed, WM_GETTEXT, n + 1, (LPARAM)buf);
    SendMessage(hed, EM_GETSEL, (WPARAM)&sa, (LPARAM)&sb);
    for (i = again ? sb : sa; i + len <= n; i++)
        if (!strnicmp(buf + i, find_text, len)) {
            SendMessage(hed, EM_SETSEL, i, i + len);
            SendMessage(hed, EM_SCROLLCARET, 0, 0);
            free(buf);
            return;
        }
    free(buf);
    MessageBox(hmain, "Cannot find the text.", "Notepad", MB_OK);
}
static BOOL FAR PASCAL FindProc(HWND d, UINT msg, WPARAM w, LPARAM l)
{
    if (msg == WM_INITDIALOG) {
        SetWindowText(GetDlgItem(d, IDC_FIND), find_text);
        SetFocus(GetDlgItem(d, IDC_FIND));
        return 1;
    }
    if (msg == WM_COMMAND && LOWORD(w) == IDOK) GetWindowText(GetDlgItem(d, IDC_FIND), find_text, sizeof find_text);
    return 0;
}
static void insert_date(void)
{
    char t[40];
    unsigned long s = GetTickCount() / 1000;
    wsprintf(t, "%02d:%02d:%02d", (int)(s / 3600 % 24), (int)(s / 60 % 60), (int)(s % 60));
    SendMessage(hed, EM_REPLACESEL, 0, (LPARAM)t);
}
static LRESULT FAR PASCAL NpProc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_CREATE:
        hed = CreateWindow("EDIT", "", WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL,
                           0, 0, 100, 100, h, (HMENU)IDC_EDIT, 0, 0);
        return 0;
    case WM_SIZE: layout(); return 0;
    case WM_SETFOCUS: if (hed) SetFocus(hed); return 0;
    case WM_CLOSE:
        if (save_changes()) DestroyWindow(h);
        return 0;
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case IDM_NEW:
            if (!save_changes()) break;
            SendMessage(hed, WM_SETTEXT, 0, (LPARAM)"");
            path[0] = 0;
            set_title();
            break;
        case IDM_OPEN: {
            char f[128];
            if (!save_changes()) break;
            f[0] = 0;
            if (FileDialog(h, "Open", f, sizeof f, "TXT", 0)) load(f);
            break;
        }
        case IDM_SAVE:
            if (path[0]) { store(path); break; }
            /* fall through */
        case IDM_SAVEAS: {
            char f[128];
            strcpy(f, path);
            if (FileDialog(h, "Save As", f, sizeof f, "TXT", 1)) store(f);
            break;
        }
        case IDM_EXIT: SendMessage(h, WM_CLOSE, 0, 0); break;
        case IDM_CUT: SendMessage(hed, WM_CUT, 0, 0); break;
        case IDM_COPY: SendMessage(hed, WM_COPY, 0, 0); break;
        case IDM_PASTE: SendMessage(hed, WM_PASTE, 0, 0); break;
        case IDM_DELETE: SendMessage(hed, WM_CLEAR, 0, 0); break;
        case IDM_SELALL: SendMessage(hed, EM_SETSEL, 0, -1); break;
        case IDM_DATE: insert_date(); break;
        case IDM_FIND: if (DialogBox(0, MAKEINTRESOURCE(IDD_FIND), h, FindProc) == IDOK) do_find(0); break;
        case IDM_FINDNEXT: do_find(1); break;
        case IDM_ABOUT: MessageBox(h, "Notepad for Neptune 0.3.4", "About Notepad", MB_OK); break;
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
    wc.style = 0; wc.lpfnWndProc = NpProc; wc.cbClsExtra = wc.cbWndExtra = 0; wc.hInstance = inst;
    wc.hIcon = LoadIcon(inst, MAKEINTRESOURCE(IDI_APP)); wc.hCursor = 0; wc.hbrBackground = COLOR_WINDOW + 1; wc.lpszMenuName = 0; wc.lpszClassName = "Notepad";
    RegisterClass(&wc);
    hmain = CreateWindow("Notepad", "Notepad - (Untitled)", WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                         0, LoadMenu(inst, MAKEINTRESOURCE(IDR_MAIN)), inst, 0);
    if (!hmain) return 1;
    ShowWindow(hmain, show);
    UpdateWindow(hmain);
    layout();
    if (cmd && cmd[0]) {                    /* "notepad file.txt" */
        while (*cmd == ' ') cmd++;
        if (cmd[0]) load(cmd);
    }
    SetFocus(hed);
    while (GetMessage(&m, 0, 0, 0)) { TranslateMessage(&m); DispatchMessage(&m); }
    return (int)m.wParam;
}
