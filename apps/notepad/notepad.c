/* notepad: the plain text editor.  A multi-line EDIT control fills the window; File, Edit and Search work on it.
 * Text files are read with CR LF turned into LF and written back with CR LF. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "notepad.h"

void rc_init(void);

static HWND hmain, hed, hsb, hdlg;       /* hdlg: the open Find / Replace dialog, or 0 */
static char path[128];
static char find_text[64];
static char repl_text[64];
static int match_case, show_status = 1, goto_line;
#define SBH 16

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
    if (hed) MoveWindow(hed, 0, 0, r.right, r.bottom - (show_status ? SBH : 0), TRUE);
    if (hsb) { MoveWindow(hsb, 0, r.bottom - SBH, r.right, SBH, TRUE); ShowWindow(hsb, show_status ? SW_SHOWNORMAL : SW_HIDE); }
}
static int shown_line = -1, shown_col = -1, shown_len = -1;
static void status_bar(int force)
{
    int sa = 0, sb = 0, line, col, len;
    char t[80];
    if (!show_status || !hed || !hsb) return;
    SendMessage(hed, EM_GETSEL, (WPARAM)&sa, (LPARAM)&sb);
    line = (int)SendMessage(hed, EM_LINEFROMCHAR, (WPARAM)sb, 0);
    col = sb - (int)SendMessage(hed, EM_LINEINDEX, (WPARAM)line, 0);
    len = (int)SendMessage(hed, WM_GETTEXTLENGTH, 0, 0);
    if (!force && line == shown_line && col == shown_col && len == shown_len) return;
    shown_line = line; shown_col = col; shown_len = len;
    wsprintf(t, "Ln %d, Col %d", line + 1, col + 1);
    SendMessage(hsb, SB_SETTEXT, 0, (LPARAM)t);
    wsprintf(t, "%d chars", len);
    SendMessage(hsb, SB_SETTEXT, 1, (LPARAM)t);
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
/* the text of the edit control, caller frees; *n = its length */
static char *get_text(int *n)
{
    char *buf;
    *n = (int)SendMessage(hed, WM_GETTEXTLENGTH, 0, 0);
    buf = (char *)malloc(*n + 2);
    if (buf) SendMessage(hed, WM_GETTEXT, *n + 1, (LPARAM)buf);
    return buf;
}
static int same(const char *a, const char *b, int len)
{
    int i;
    for (i = 0; i < len; i++) {
        char x = a[i], y = b[i];
        if (!match_case) { if (x >= 'A' && x <= 'Z') x += 32; if (y >= 'A' && y <= 'Z') y += 32; }
        if (x != y) return 0;
    }
    return 1;
}
static int find_in(const char *buf, int n, int from)
{
    int len = (int)strlen(find_text), i;
    for (i = from; i + len <= n; i++) if (same(buf + i, find_text, len)) return i;
    return -1;
}
static void do_find(int again)
{
    int n, len = (int)strlen(find_text), i, sa, sb;
    char *buf;
    if (!len) return;
    buf = get_text(&n);
    if (!buf) return;
    SendMessage(hed, EM_GETSEL, (WPARAM)&sa, (LPARAM)&sb);
    i = find_in(buf, n, again ? sb : sa);
    if (i < 0 && (again ? sb : sa) > 0) i = find_in(buf, n, 0);          /* wrap around */
    free(buf);
    if (i >= 0) { SendMessage(hed, EM_SETSEL, i, i + len); SendMessage(hed, EM_SCROLLCARET, 0, 0); }
    else MessageBox(hdlg ? hdlg : hmain, "Cannot find the text.", "Notepad", MB_OK);
}
static void do_replace(int all)
{
    int n, len = (int)strlen(find_text), sa, sb, count = 0, from = 0;
    char *buf;
    if (!len) return;
    if (!all) {                    /* the selection is the match: replace it, then find the next */
        buf = get_text(&n);
        if (!buf) return;
        SendMessage(hed, EM_GETSEL, (WPARAM)&sa, (LPARAM)&sb);
        if (sb - sa == len && same(buf + sa, find_text, len)) SendMessage(hed, EM_REPLACESEL, 0, (LPARAM)repl_text);
        free(buf);
        do_find(1);
        return;
    }
    SendMessage(hed, EM_UNDOGROUP, 1, 0);
    for (;;) {
        int i;
        buf = get_text(&n);
        if (!buf) break;
        i = find_in(buf, n, from);
        free(buf);
        if (i < 0) break;
        SendMessage(hed, EM_SETSEL, i, i + len);
        SendMessage(hed, EM_REPLACESEL, 0, (LPARAM)repl_text);
        from = i + (int)strlen(repl_text);
        count++;
    }
    SendMessage(hed, EM_UNDOGROUP, 0, 0);
    {
        char t[48];
        wsprintf(t, "%d replacement(s) made.", count);
        MessageBox(hdlg ? hdlg : hmain, t, "Notepad", MB_OK);
    }
}
/* Find and Replace are modeless: the dialog stays up while the text is searched and edited, and moves
   between the top and the bottom of the screen so that it does not cover the match. */
static void dodge(void)
{
    RECT dr, er;
    DWORD pos;
    POINT pt;
    int sa, sb, sh = GetSystemMetrics(SM_CYWORK), h;
    if (!hdlg) return;
    SendMessage(hed, EM_GETSEL, (WPARAM)&sa, (LPARAM)&sb);
    pos = (DWORD)SendMessage(hed, EM_POSFROMCHAR, sa, 0);
    pt.x = (short)LOWORD(pos); pt.y = (short)HIWORD(pos);
    ClientToScreen(hed, &pt);
    GetWindowRect(hdlg, &dr);
    GetWindowRect(hed, &er);
    h = dr.bottom - dr.top;
    if (pt.y + 14 > dr.top && pt.y < dr.bottom)           /* the match is under the dialog: swap the half of the screen */
        SetWindowPos(hdlg, 0, dr.left, dr.top < sh / 2 ? sh - h : 0, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}
static void read_fields(HWND d)
{
    GetWindowText(GetDlgItem(d, IDC_FIND), find_text, sizeof find_text);
    if (GetDlgItem(d, IDC_REPL)) GetWindowText(GetDlgItem(d, IDC_REPL), repl_text, sizeof repl_text);
    match_case = (int)SendMessage(GetDlgItem(d, IDC_CASE), BM_GETCHECK, 0, 0);
}
static BOOL FAR PASCAL FindProc(HWND d, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_INITDIALOG:
        SetWindowText(GetDlgItem(d, IDC_FIND), find_text);
        if (GetDlgItem(d, IDC_REPL)) SetWindowText(GetDlgItem(d, IDC_REPL), repl_text);
        SendMessage(GetDlgItem(d, IDC_CASE), BM_SETCHECK, match_case, 0);
        SendMessage(GetDlgItem(d, IDC_FIND), EM_SETSEL, 0, -1);
        SetFocus(GetDlgItem(d, IDC_FIND));
        return 1;
    case WM_COMMAND:
        if (LOWORD(w) == IDOK || LOWORD(w) == IDM_SLEEPREP) {
            read_fields(d);
            if (LOWORD(w) == IDM_SLEEPREP) do_replace(1);
            else if (GetDlgItem(d, IDC_REPL)) do_replace(0);
            else do_find(1);
            dodge();
            return 1;
        }
        return 0;
    case WM_DESTROY:
        if (d == hdlg) { hdlg = 0; SetFocus(hed); }
        return 0;
    }
    return 0;
}
static void open_find(int replace)
{
    if (hdlg) {                                    /* switch between Find and Replace: close the other one */
        int is_repl = GetDlgItem(hdlg, IDC_REPL) != 0;
        if (is_repl == replace) { SetFocus(GetDlgItem(hdlg, IDC_FIND)); return; }
        DestroyWindow(hdlg); hdlg = 0;
    }
    hdlg = CreateDialog(0, MAKEINTRESOURCE(replace ? IDD_REPLACE : IDD_FIND), hmain, FindProc);
}
static BOOL FAR PASCAL GotoProc(HWND d, UINT msg, WPARAM w, LPARAM l)
{
    if (msg == WM_INITDIALOG) { SetFocus(GetDlgItem(d, IDC_LINE)); return 1; }
    if (msg == WM_COMMAND && LOWORD(w) == IDOK) { char t[12]; GetWindowText(GetDlgItem(d, IDC_LINE), t, sizeof t); goto_line = atoi(t); }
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
        hsb = CreateWindow(STATUSCLASSNAME, "", WS_CHILD | WS_VISIBLE, 0, 0, 100, SBH, h, (HMENU)IDC_STATUS, 0, 0);
        {
            int parts[2];
            parts[0] = 150; parts[1] = -1;
            SendMessage(hsb, SB_SETPARTS, 2, (LPARAM)parts);
        }
        return 0;
    case WM_SIZE: layout(); return 0;
    case WM_SETFOCUS: if (hed) SetFocus(hed); return 0;
    case WM_TIMER: status_bar(0); return 0;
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
            if (FileDialog(h, "Open", f, sizeof f, "*.*", 0)) load(f);
            break;
        }
        case IDM_SAVE:
            if (path[0]) { store(path); break; }
            /* fall through */
        case IDM_SAVEAS: {
            char f[128];
            strcpy(f, path);
            if (FileDialog(h, "Save As", f, sizeof f, "*.*", 1)) store(f);
            break;
        }
        case IDM_EXIT: SendMessage(h, WM_CLOSE, 0, 0); break;
        case IDM_CUT: SendMessage(hed, WM_CUT, 0, 0); break;
        case IDM_COPY: SendMessage(hed, WM_COPY, 0, 0); break;
        case IDM_PASTE: SendMessage(hed, WM_PASTE, 0, 0); break;
        case IDM_DELETE: SendMessage(hed, WM_CLEAR, 0, 0); break;
        case IDM_SELALL: SendMessage(hed, EM_SETSEL, 0, -1); break;
        case IDM_DATE: insert_date(); break;
        case IDM_UNDO: SendMessage(hed, EM_UNDO, 0, 0); break;
        case IDM_WRAP: {
            int on = !SendMessage(hed, EM_GETWORDWRAP, 0, 0);
            SendMessage(hed, EM_SETWORDWRAP, on, 0);
            CheckMenuItem(GetMenu(h), IDM_WRAP, on ? MF_CHECKED : 0);
            status_bar(1);
            break;
        }
        case IDM_STATUS: {
            show_status = !show_status;
            CheckMenuItem(GetMenu(h), IDM_STATUS, show_status ? MF_CHECKED : 0);
            layout(); InvalidateRect(h, 0, TRUE); status_bar(1);
            break;
        }
        case IDM_REPLACE: open_find(1); break;
        case IDM_GOTO:
            goto_line = 0;
            if (DialogBox(0, MAKEINTRESOURCE(IDD_GOTO), h, GotoProc) == IDOK && goto_line > 0) {
                int idx = (int)SendMessage(hed, EM_LINEINDEX, goto_line - 1, 0);
                SendMessage(hed, EM_SETSEL, idx, idx);
                SendMessage(hed, EM_SCROLLCARET, 0, 0);
            }
            break;
        case IDM_FIND: open_find(0); break;
        case IDM_FINDNEXT: do_find(1); dodge(); break;
        case IDM_ABOUT: MessageBox(h, "Notepad for Neptune 0.3.4\nFind, Replace, Go To, Undo; the Edit control is Neptune's own.", "About Notepad", MB_OK); break;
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
    CheckMenuItem(GetMenu(hmain), IDM_STATUS, MF_CHECKED);
    SetTimer(hmain, 1, 300, 0);
    SetFocus(hed);
    while (GetMessage(&m, 0, 0, 0)) { TranslateMessage(&m); DispatchMessage(&m); }
    return (int)m.wParam;
}
