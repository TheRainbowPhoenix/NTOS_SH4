/* ccdemo: every common control of Neptune on one window - toolbar, tab, tree view, list view (all four views, sortable),
 * trackbar, progress bar, up-down, combo box, status bar - plus the common dialogs.  It doubles as a test bed and is
 * built with sh4cc like any other program (also on the device with TC/CC/SHLINK). */
#include <windows.h>
#include <commctrl.h>
#include <stdio.h>
#include <string.h>
#include "ccdemo.h"

void rc_init(void);

#define TBH 26
#define SBH 18
#define NPAGES 4

static HWND hmain, htool, hstat, htab, htree, hlist, hview, htrack, hprog, hspin, hedit, hcombo, hcheck, hstep, hlab, hlab2;
static HWND hfile, hcolor, hmsg;
static int page;
static COLORREF pick = 0x00C000;

static void status(const char *s) { SendMessage(hstat, SB_SETTEXT, 0, (LPARAM)s); }

/* ---------------------------------------------------------------- page 0: tree */
static int add_node(int parent, const char *text, int img, int has)
{
    TVINSERTSTRUCT t;
    t.hParent = parent; t.hInsertAfter = TVI_LAST; t.pszText = text; t.iImage = img; t.lParam = 0; t.cChildren = has;
    return (int)SendMessage(htree, TVM_INSERTITEM, 0, (LPARAM)&t);
}
static void fill_tree(void)
{
    int root, sys, apps, docs, i;
    static const char *names[] = { "Notepad", "Paint", "Task Manager", "Program Manager", "WinVer", "Controls" };
    SendMessage(htree, TVM_SETIMAGES, IDB_ICONS, 0);
    root = add_node(0, "Neptune", 10, 1);
    sys = add_node(root, "System", 8, 1);
    add_node(sys, "ntoskrnl.exe", 11, 0);
    add_node(sys, "win32k.sys", 11, 0);
    add_node(sys, "drivers", 8, 1);
    apps = add_node(root, "Programs", 8, 1);
    for (i = 0; i < 6; i++) add_node(apps, names[i], 11, 0);
    docs = add_node(root, "Documents", 8, 1);
    add_node(docs, "readme.txt", 12, 0);
    add_node(docs, "notes.txt", 12, 0);
    add_node(root, "Lazy folder (expand me)", 8, 1);   /* filled when it opens: TVN_ITEMEXPANDING */
    SendMessage(htree, TVM_EXPAND, TVE_EXPAND, root);
    SendMessage(htree, TVM_SELECTITEM, root, 0);
}
static void tree_expanding(void)
{
    int it = (int)SendMessage(htree, TVM_GETLASTEXPAND, 0, 0), i;
    char t[40], b[40];
    SendMessage(htree, TVM_GETITEMTEXT, it, (LPARAM)t);
    if (SendMessage(htree, TVM_GETNEXTITEM, TVGN_CHILD, it)) return;
    if (strncmp(t, "Lazy", 4) && strncmp(t, "drivers", 7)) return;
    for (i = 1; i <= 5; i++) { sprintf(b, "%s item %d", t[0] == 'L' ? "lazy" : "driver", i); add_node(it, b, 9, 0); }
}
static void tree_changed(void)
{
    char t[40], m[64];
    int it = (int)SendMessage(htree, TVM_GETNEXTITEM, TVGN_CARET, 0);
    if (!it) return;
    SendMessage(htree, TVM_GETITEMTEXT, it, (LPARAM)t);
    sprintf(m, "Tree: %s", t);
    status(m);
}

/* ---------------------------------------------------------------- page 1: list view */
static void fill_list(void)
{
    static const char *names[] = { "alpha.c", "beta.h", "gamma.txt", "delta.exe", "epsilon.bmp", "zeta.c", "eta.h", "theta.txt",
                                   "iota.exe", "kappa.bmp", "lambda.c", "mu.h", "nu.txt", "xi.exe", "omicron.bmp", "pi.c" };
    static const char *types[] = { "C source", "Header", "Text", "Program", "Bitmap" };
    static const int img[] = { 9, 9, 12, 11, 9 };
    int i;
    LVCOLUMN c;
    LVITEM it;
    LVSUBTEXT st;
    char b[24];
    SendMessage(hlist, LVM_SETIMAGES, IDB_ICONS, 0);
    c.pszText = "Name"; c.cx = 112; SendMessage(hlist, LVM_INSERTCOLUMN, 0, (LPARAM)&c);
    c.pszText = "Size"; c.cx = 56; SendMessage(hlist, LVM_INSERTCOLUMN, 1, (LPARAM)&c);
    c.pszText = "Type"; c.cx = 80; SendMessage(hlist, LVM_INSERTCOLUMN, 2, (LPARAM)&c);
    c.pszText = "Modified"; c.cx = 120; SendMessage(hlist, LVM_INSERTCOLUMN, 3, (LPARAM)&c);
    for (i = 0; i < 16; i++) {
        it.iItem = -1; it.pszText = names[i]; it.iImage = img[i % 5]; it.lParam = i;
        SendMessage(hlist, LVM_INSERTITEM, 0, (LPARAM)&it);
        sprintf(b, "%d", ((i * 7919) % 97 + 1) * 113);
        st.iSubItem = 1; st.pszText = b; SendMessage(hlist, LVM_SETITEMTEXT, i, (LPARAM)&st);
        st.iSubItem = 2; st.pszText = types[i % 5]; SendMessage(hlist, LVM_SETITEMTEXT, i, (LPARAM)&st);
    }
}
static void set_view(int mode)
{
    long st = GetWindowLong(hlist, GWL_STYLE);
    SetWindowLong(hlist, GWL_STYLE, (st & ~(long)LVS_TYPEMASK) | mode);
    SendMessage(hlist, WM_SIZE, 0, 0);
    InvalidateRect(hlist, 0, TRUE);
    SendMessage(hview, CB_SETCURSEL, mode == LVS_REPORT ? 0 : mode == LVS_LIST ? 1 : mode == LVS_SMALLICON ? 2 : 3, 0);
}
static void list_clicked(void)
{
    char t[64], m[96];
    int i = (int)SendMessage(hlist, LVM_GETNEXTITEM, (WPARAM)-1, LVNI_SELECTED);
    if (i < 0) return;
    SendMessage(hlist, LVM_GETITEMTEXT, i, (LPARAM)t);
    sprintf(m, "List: %s", t);
    status(m);
}
static void list_sort(void)
{
    static int asc = 1, last = -1;
    int c = (int)SendMessage(hlist, LVM_GETLASTCOLUMN, 0, 0);
    asc = (c == last) ? !asc : 1;
    last = c;
    SendMessage(hlist, LVM_SORT, c, asc);
    status(asc ? "Sorted ascending" : "Sorted descending");
}
static void view_changed(void)
{
    int k = (int)SendMessage(hview, CB_GETCURSEL, 0, 0);
    static const int modes[] = { LVS_REPORT, LVS_LIST, LVS_SMALLICON, LVS_ICON };
    if (k < 0 || k > 3) return;
    set_view(modes[k]);
}

/* ---------------------------------------------------------------- page 2: input controls */
static void track_moved(void)
{
    char b[40];
    int v = (int)SendMessage(htrack, TBM_GETPOS, 0, 0);
    SendMessage(hprog, PBM_SETPOS, v, 0);
    sprintf(b, "Trackbar: %d%%", v);
    SetWindowText(hlab, b);
}
static void spin_changed(void)
{
    char b[40];
    sprintf(b, "Spin: %d", (int)SendMessage(hspin, UDM_GETPOS, 0, 0));
    status(b);
}
static void check_toggled(void)
{
    int on = (int)SendMessage(hcheck, BM_GETCHECK, 0, 0);
    SendMessage(htool, TB_ENABLEBUTTON, IDM_CUT, on);
    SendMessage(htool, TB_ENABLEBUTTON, IDM_COPY, on);
    status(on ? "Cut and Copy enabled" : "Cut and Copy disabled");
}
static void combo_changed(void)
{
    char t[40], m[64];
    int i = (int)SendMessage(hcombo, CB_GETCURSEL, 0, 0);
    if (i < 0) return;
    SendMessage(hcombo, CB_GETLBTEXT, i, (LPARAM)t);
    sprintf(m, "Combo: %s", t);
    status(m);
}

/* ---------------------------------------------------------------- pages and layout */
static HWND mk(const char *cls, const char *text, long style, int id)
{
    return CreateWindow(cls, text, WS_CHILD | style, 0, 0, 10, 10, hmain, (HMENU)id, 0, 0);
}
static const TBBUTTON tbb[] = {
        { 0, IDM_NEW, TBSTATE_ENABLED, TBSTYLE_BUTTON }, { 1, IDM_OPEN, TBSTATE_ENABLED, TBSTYLE_BUTTON },
        { 2, IDM_SAVE, TBSTATE_ENABLED, TBSTYLE_BUTTON }, { 0, 0, 0, TBSTYLE_SEP },
        { 3, IDM_CUT, TBSTATE_ENABLED, TBSTYLE_BUTTON }, { 4, IDM_COPY, TBSTATE_ENABLED, TBSTYLE_BUTTON },
        { 5, IDM_PASTE, 0, TBSTYLE_BUTTON }, { 0, 0, 0, TBSTYLE_SEP },
        { 6, IDM_UNDO, TBSTATE_ENABLED, TBSTYLE_CHECK }, { 7, IDM_HELP, TBSTATE_ENABLED, TBSTYLE_BUTTON } };
static void make_toolbar(void)
{
    int i;
    htool = mk(TOOLBARCLASSNAME, "", WS_VISIBLE, IDC_TOOL);
    SendMessage(htool, TB_SETSTRIP, IDB_ICONS, 0);
    for (i = 0; i < 10; i++) SendMessage(htool, TB_ADDBUTTON, 0, (LPARAM)&tbb[i]);
}
static void make_pages(void)
{
    static const char *tabs[NPAGES] = { "Tree", "List", "Input", "Dialogs" };
    TCITEM t;
    int i;
    htab = mk(WC_TABCONTROL, "", WS_VISIBLE, IDC_TAB);
    for (i = 0; i < NPAGES; i++) { t.mask = 1; t.pszText = tabs[i]; t.lParam = i; SendMessage(htab, TCM_INSERTITEM, i, (LPARAM)&t); }
    htree = mk(WC_TREEVIEW, "", WS_BORDER | WS_VSCROLL | TVS_EDITLABELS, IDC_TREE);
    hview = mk("COMBOBOX", "", CBS_DROPDOWNLIST, IDC_VIEW);
    hlist = mk(WC_LISTVIEW, "", WS_BORDER | WS_VSCROLL | WS_HSCROLL | LVS_REPORT, IDC_LIST);
    htrack = mk(TRACKBAR_CLASS, "", 0, IDC_TRACK);
    hlab = mk("STATIC", "Trackbar: 30%", 0, IDC_LABEL);
    hprog = mk(PROGRESS_CLASS, "", 0, IDC_PROG);
    hedit = mk("EDIT", "5", WS_BORDER, IDC_EDIT);
    hspin = mk(UPDOWN_CLASS, "", 0, IDC_SPIN);
    hlab2 = mk("STATIC", "Spin box and combo:", 0, IDC_LABEL2);
    hcombo = mk("COMBOBOX", "", CBS_DROPDOWNLIST, IDC_COMBO);
    hcheck = mk("BUTTON", "Cut and Copy enabled", BS_AUTOCHECKBOX, IDC_CHECK);
    hstep = mk("BUTTON", "Step progress", BS_PUSHBUTTON, IDC_STEP);
    hfile = mk("BUTTON", "File dialog...", BS_PUSHBUTTON, IDC_FILE);
    hcolor = mk("BUTTON", "Colour dialog...", BS_PUSHBUTTON, IDC_COLOR);
    hmsg = mk("BUTTON", "Message box...", BS_PUSHBUTTON, IDC_MSG);
}
static void init_pages(void)
{
    static const char *cols[] = { "Report", "List", "Small icons", "Icons" };
    static const char *clr[] = { "Black", "Navy", "Green", "Teal", "Maroon", "Purple", "Olive", "Silver", "Red", "Blue" };
    int i;
    fill_tree();
    fill_list();
    for (i = 0; i < 4; i++) SendMessage(hview, CB_ADDSTRING, 0, (LPARAM)cols[i]);
    for (i = 0; i < 10; i++) SendMessage(hcombo, CB_ADDSTRING, 0, (LPARAM)clr[i]);
    SendMessage(hview, CB_SETCURSEL, 0, 0);
    SendMessage(hcombo, CB_SETCURSEL, 3, 0);
    SendMessage(htrack, TBM_SETRANGE, 0, MAKELONG(0, 100));
    SendMessage(htrack, TBM_SETTICFREQ, 10, 0);
    SendMessage(htrack, TBM_SETPOS, 0, 30);
    SendMessage(hprog, PBM_SETRANGE, 0, MAKELONG(0, 100));
    SendMessage(hprog, PBM_SETPOS, 30, 0);
    SendMessage(hspin, UDM_SETRANGE, 0, MAKELONG(20, 0));
    SendMessage(hspin, UDM_SETBUDDY, (WPARAM)hedit, 0);
    SendMessage(hspin, UDM_SETPOS, 0, 5);
    SendMessage(hcheck, BM_SETCHECK, 1, 0);
}
static void show_page(int p)
{
    int s[NPAGES];
    page = p;
    ShowWindow(htree, p == 0 ? SW_SHOWNORMAL : SW_HIDE);
    ShowWindow(hview, p == 1 ? SW_SHOWNORMAL : SW_HIDE);
    ShowWindow(hlist, p == 1 ? SW_SHOWNORMAL : SW_HIDE);
    ShowWindow(htrack, p == 2 ? SW_SHOWNORMAL : SW_HIDE);
    ShowWindow(hlab, p == 2 ? SW_SHOWNORMAL : SW_HIDE);
    ShowWindow(hprog, p == 2 ? SW_SHOWNORMAL : SW_HIDE);
    ShowWindow(hedit, p == 2 ? SW_SHOWNORMAL : SW_HIDE);
    ShowWindow(hspin, p == 2 ? SW_SHOWNORMAL : SW_HIDE);
    ShowWindow(hlab2, p == 2 ? SW_SHOWNORMAL : SW_HIDE);
    ShowWindow(hcombo, p == 2 ? SW_SHOWNORMAL : SW_HIDE);
    ShowWindow(hcheck, p == 2 ? SW_SHOWNORMAL : SW_HIDE);
    ShowWindow(hstep, p == 2 ? SW_SHOWNORMAL : SW_HIDE);
    ShowWindow(hfile, p == 3 ? SW_SHOWNORMAL : SW_HIDE);
    ShowWindow(hcolor, p == 3 ? SW_SHOWNORMAL : SW_HIDE);
    ShowWindow(hmsg, p == 3 ? SW_SHOWNORMAL : SW_HIDE);
    (void)s;
}
static void layout(void)
{
    RECT r, p;
    int x, y, w;
    if (!htab) return;
    GetClientRect(hmain, &r);
    MoveWindow(htool, 0, 0, r.right, TBH, TRUE);
    MoveWindow(hstat, 0, r.bottom - SBH, r.right, SBH, TRUE);
    p.left = 0; p.top = TBH; p.right = r.right; p.bottom = r.bottom - SBH;
    MoveWindow(htab, p.left, p.top, p.right - p.left, p.bottom - p.top, TRUE);
    p.right -= p.left; p.bottom -= p.top; p.left = 0; p.top = 0;
    SendMessage(htab, TCM_ADJUSTRECT, 0, (LPARAM)&p);
    x = p.left; y = p.top + TBH; w = p.right - p.left;
    MoveWindow(htree, x, y, w, p.bottom - p.top, TRUE);
    MoveWindow(hview, x, y, w, 20, TRUE);
    MoveWindow(hlist, x, y + 24, w, p.bottom - p.top - 24, TRUE);
    MoveWindow(hlab, x, y + 4, w, 16, TRUE);
    MoveWindow(htrack, x, y + 22, w, 32, TRUE);
    MoveWindow(hprog, x, y + 60, w, 16, TRUE);
    MoveWindow(hlab2, x, y + 84, w, 16, TRUE);
    MoveWindow(hedit, x, y + 102, 60, 20, TRUE);
    MoveWindow(hspin, x + 60, y + 102, 16, 20, TRUE);
    MoveWindow(hcombo, x + 88, y + 102, w - 88 > 150 ? 150 : w - 88, 20, TRUE);
    MoveWindow(hcheck, x, y + 130, w, 20, TRUE);
    MoveWindow(hstep, x, y + 156, 130, 26, TRUE);
    MoveWindow(hfile, x + 8, y + 8, 160, 28, TRUE);
    MoveWindow(hcolor, x + 8, y + 44, 160, 28, TRUE);
    MoveWindow(hmsg, x + 8, y + 80, 160, 28, TRUE);
    show_page(page);
}
static void step_progress(void)
{
    int v = (int)SendMessage(hprog, PBM_GETPOS, 0, 0);
    (void)v;
    SendMessage(hprog, PBM_DELTAPOS, 10, 0);
    SendMessage(htrack, TBM_SETPOS, 1, (LPARAM)(SendMessage(htrack, TBM_GETPOS, 0, 0) + 10));
    track_moved();
}
static void do_file(void)
{
    char path[128];
    path[0] = 0;
    if (FileDialog(hmain, "Open", path, sizeof path, "*.*", 0)) { char m[160]; sprintf(m, "File: %s", path); status(m); }
}
static void do_color(void)
{
    char m[48];
    if (PickColor(hmain, &pick)) { sprintf(m, "Colour: %02X%02X%02X", (int)(pick & 255), (int)((pick >> 8) & 255), (int)((pick >> 16) & 255)); status(m); }
}
static void command(int id, int code)
{
    switch (id) {
    case IDC_TREE: if (code == TVN_SELCHANGED) tree_changed(); else if (code == TVN_ITEMEXPANDING) tree_expanding(); return;
    case IDC_LIST:
        if (code == LVN_ITEMCHANGED) list_clicked();
        else if (code == LVN_COLUMNCLICK) list_sort();
        else if (code == LVN_ITEMACTIVATE) { char t[64]; int i = (int)SendMessage(hlist, LVM_GETNEXTITEM, (WPARAM)-1, LVNI_SELECTED); if (i >= 0) { SendMessage(hlist, LVM_GETITEMTEXT, i, (LPARAM)t); MessageBox(hmain, t, "Activated", MB_OK); } }
        return;
    case IDC_VIEW: if (code == CBN_SELCHANGE) view_changed(); return;
    case IDC_COMBO: if (code == CBN_SELCHANGE) combo_changed(); return;
    case IDC_SPIN: spin_changed(); return;
    case IDC_CHECK: check_toggled(); return;
    case IDC_STEP: step_progress(); return;
    case IDC_FILE: do_file(); return;
    case IDC_COLOR: do_color(); return;
    case IDC_MSG: MessageBox(hmain, "A message box from the controls demo.", "Controls", MB_OK | MB_ICONASTERISK); return;
    case IDC_TAB: if (code == TCN_SELCHANGE) { show_page((int)SendMessage(htab, TCM_GETCURSEL, 0, 0)); InvalidateRect(hmain, 0, TRUE); } return;
    case IDM_EXIT: DestroyWindow(hmain); return;
    case IDM_REPORT: set_view(LVS_REPORT); return;
    case IDM_LIST: set_view(LVS_LIST); return;
    case IDM_SMALL: set_view(LVS_SMALLICON); return;
    case IDM_ICON: set_view(LVS_ICON); return;
    case IDM_ABOUT: DialogBox(0, MAKEINTRESOURCE(IDD_ABOUT), hmain, 0); return;
    case IDM_NEW: case IDM_OPEN: case IDM_SAVE: case IDM_CUT: case IDM_COPY: case IDM_PASTE: case IDM_UNDO: case IDM_HELP: {
        char m[48];
        sprintf(m, "Toolbar button %d", id);
        status(m);
        return;
    }
    }
}
static LRESULT FAR PASCAL CcProc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_CREATE:
        hmain = h;
        hstat = mk(STATUSCLASSNAME, "", WS_VISIBLE, IDC_STATUS);
        make_toolbar();
        make_pages();
        init_pages();
        { RECT r; char b[48]; GetClientRect(h, &r); sprintf(b, "Ready %dx%d", r.right, r.bottom); status(b); }
        return 0;
    case WM_SIZE: layout(); return 0;
    case WM_SETFOCUS: if (page == 0 && htree) SetFocus(htree); return 0;
    case WM_HSCROLL: if ((HWND)l == htrack) track_moved(); return 0;
    case WM_COMMAND: command(LOWORD(w), (int)(w >> 16)); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProc(h, msg, w, l);
}

int WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    WNDCLASS wc;
    MSG m;
    rc_init();
    InitCommonControls();
    wc.style = 0; wc.lpfnWndProc = CcProc; wc.cbClsExtra = wc.cbWndExtra = 0; wc.hInstance = inst;
    wc.hIcon = LoadIcon(inst, MAKEINTRESOURCE(IDI_APP)); wc.hCursor = 0; wc.hbrBackground = COLOR_BTNFACE + 1; wc.lpszMenuName = 0; wc.lpszClassName = "CcDemo";
    RegisterClass(&wc);
    hmain = CreateWindow("CcDemo", "Controls", WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                         0, LoadMenu(inst, MAKEINTRESOURCE(IDR_MAIN)), inst, 0);
    if (!hmain) return 1;
    ShowWindow(hmain, show);
    UpdateWindow(hmain);
    layout();
    while (GetMessage(&m, 0, 0, 0)) { TranslateMessage(&m); DispatchMessage(&m); }
    return (int)m.wParam;
}
