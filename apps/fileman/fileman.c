/* fileman: the Neptune file manager.  A tree of My Computer > drives > folders on the left, the contents of the
 * selected folder on the right (a sortable details list); a double tap on a program starts it, on a text file opens it
 * in Notepad.  Built on the common controls (toolbar, tree view, list view, status bar). */
#include <windows.h>
#include <commctrl.h>
#include <stdio.h>
#include <string.h>
#include "fileman.h"

void rc_init(void);

struct fdblk {
    char ff_reserved[21];
    char ff_attrib;
    unsigned ff_ftime;
    unsigned ff_fdate;
    long ff_fsize;
    char ff_name[13];
    int ff_handle;
};
int findfirst(const char *pattern, struct fdblk *b, int attrib);
int findnext(struct fdblk *b);

#define TBH 26
#define SBH 18
#define MAXENT 300
#define MAXP 200

typedef struct { char name[14]; char dir; long size; unsigned date, time; } Ent;
static Ent ents[MAXENT];
static int nents;
static char paths[MAXP][80];
static int npaths;
static HWND hmain, htool, hstat, htree, hlist;
static int root, cur;                      /* tree items: My Computer and the folder shown */
static char curpath[80];

static void status(int part, const char *s) { SendMessage(hstat, SB_SETTEXT, part, (LPARAM)s); }

/* ---------------------------------------------------------------- reading directories */
static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int cmp(const char *a, const char *b)
{
    while (*a && lower(*a) == lower(*b)) { a++; b++; }
    return lower(*a) - lower(*b);
}
static void join(char *out, const char *dir, const char *name)
{
    strcpy(out, dir);
    if (out[strlen(out) - 1] != '\\') strcat(out, "\\");
    strcat(out, name);
}
static void sort_ents(void)                               /* folders first, then by name */
{
    int i, j;
    for (i = 1; i < nents; i++) {
        Ent t;
        t = ents[i];
        for (j = i - 1; j >= 0; j--) {
            int swap = ents[j].dir == t.dir ? cmp(ents[j].name, t.name) > 0 : (!ents[j].dir && t.dir);
            if (!swap) break;
            ents[j + 1] = ents[j];
        }
        ents[j + 1] = t;
    }
}
static void read_dir(const char *path, int dirs_only)
{
    struct fdblk b;
    char pat[100];
    int r;
    nents = 0;
    join(pat, path, "*.*");
    r = findfirst(pat, &b, 0x10);
    while (r == 0 && nents < MAXENT) {
        int d = (b.ff_attrib & 0x10) != 0;
        if (strcmp(b.ff_name, ".") && strcmp(b.ff_name, "..") && (d || !dirs_only)) {
            strncpy(ents[nents].name, b.ff_name, 13);
            ents[nents].name[13] = 0;
            ents[nents].dir = (char)d; ents[nents].size = b.ff_fsize; ents[nents].date = b.ff_fdate; ents[nents].time = b.ff_ftime;
            nents++;
        }
        r = findnext(&b);
    }
    sort_ents();
}
static int drive_there(int letter)
{
    struct fdblk b;
    char pat[8];
    sprintf(pat, "%c:\\*.*", letter);
    return findfirst(pat, &b, 0x10) == 0;
}

/* ---------------------------------------------------------------- tree */
static int add_node(int parent, const char *text, int img, const char *path)
{
    TVINSERTSTRUCT t;
    int idx = -1;
    if (path && npaths < MAXP) { strcpy(paths[npaths], path); idx = npaths++; }
    t.hParent = parent; t.hInsertAfter = TVI_LAST; t.pszText = text; t.iImage = img; t.lParam = idx; t.cChildren = 1;
    return (int)SendMessage(htree, TVM_INSERTITEM, 0, (LPARAM)&t);
}
static const char *path_of(int item)
{
    long p = item ? (long)SendMessage(htree, TVM_GETITEMPARAM, item, 0) : -1;
    return p >= 0 && p < npaths ? paths[p] : 0;
}
static void fill_drives(void)
{
    int c;
    char name[8], path[8];
    root = add_node(0, "My Computer", 10, 0);
    for (c = 'C'; c <= 'H'; c++) {
        if (!drive_there(c)) continue;
        sprintf(name, "(%c:)", c); sprintf(path, "%c:\\", c);
        add_node(root, name, c == 'C' ? 10 : 15, path);
    }
    SendMessage(htree, TVM_EXPAND, TVE_EXPAND, root);
}
static void tree_expanding(void)
{
    int it = (int)SendMessage(htree, TVM_GETLASTEXPAND, 0, 0), i;
    const char *p = path_of(it);
    char full[80];
    if (!p || SendMessage(htree, TVM_GETNEXTITEM, TVGN_CHILD, it)) return;
    strcpy(full, p);
    read_dir(full, 1);
    for (i = 0; i < nents; i++) {
        char sub[80];
        if (strlen(full) + strlen(ents[i].name) + 2 > 79) continue;
        join(sub, full, ents[i].name);
        add_node(it, ents[i].name, 8, sub);
    }
}

/* ---------------------------------------------------------------- list */
static const char *type_of(const Ent *e)
{
    const char *x = strrchr(e->name, '.');
    if (e->dir) return "Folder";
    if (!x) return "File";
    x++;
    if (!stricmp(x, "exe") || !stricmp(x, "com")) return "Program";
    if (!stricmp(x, "txt") || !stricmp(x, "md")) return "Text";
    if (!stricmp(x, "c") || !stricmp(x, "cpp")) return "C source";
    if (!stricmp(x, "h") || !stricmp(x, "rc")) return "Header";
    if (!stricmp(x, "bmp") || !stricmp(x, "ico")) return "Image";
    if (!stricmp(x, "dll") || !stricmp(x, "sys")) return "Library";
    return "File";
}
static int image_of(const Ent *e)
{
    const char *t = type_of(e);
    if (e->dir) return 8;
    if (!strcmp(t, "Program")) return 11;
    if (!strcmp(t, "Text") || !strcmp(t, "C source") || !strcmp(t, "Header")) return 12;
    return 9;
}
static void group(char *out, long n)                       /* 1234567 -> 1,234,567 */
{
    char t[16];
    int len, i, k = 0;
    sprintf(t, "%ld", n);
    len = (int)strlen(t);
    for (i = 0; i < len; i++) {
        if (i && (len - i) % 3 == 0) out[k++] = ',';
        out[k++] = t[i];
    }
    out[k] = 0;
}
static void add_row(int i, const Ent *e)
{
    LVITEM it;
    LVSUBTEXT st;
    char b[24];
    it.iItem = -1; it.pszText = (char *)e->name; it.iImage = image_of(e); it.lParam = i;
    SendMessage(hlist, LVM_INSERTITEM, 0, (LPARAM)&it);
    if (!e->dir) { group(b, e->size); st.iSubItem = 1; st.pszText = b; SendMessage(hlist, LVM_SETITEMTEXT, i, (LPARAM)&st); }
    st.iSubItem = 2; st.pszText = (char *)type_of(e); SendMessage(hlist, LVM_SETITEMTEXT, i, (LPARAM)&st);
    if (e->date) {
        sprintf(b, "%04d-%02d-%02d", (e->date >> 9) + 1980, (e->date >> 5) & 15, e->date & 31);
        st.iSubItem = 3; st.pszText = b; SendMessage(hlist, LVM_SETITEMTEXT, i, (LPARAM)&st);
    }
}
static void show_folder(int item)
{
    const char *p = path_of(item);
    int i, files = 0;
    long bytes = 0;
    char m[64];
    cur = item;
    SendMessage(hlist, LVM_DELETEALLITEMS, 0, 0);
    if (!p) {                                              /* My Computer: the drives */
        int c;
        nents = 0;
        for (c = SendMessage(htree, TVM_GETNEXTITEM, TVGN_CHILD, item); c; c = (int)SendMessage(htree, TVM_GETNEXTITEM, TVGN_NEXT, c)) {
            LVITEM it;
            LVSUBTEXT st;
            char t[40];
            SendMessage(htree, TVM_GETITEMTEXT, c, (LPARAM)t);
            it.iItem = -1; it.pszText = t; it.iImage = 10; it.lParam = nents++;
            SendMessage(hlist, LVM_INSERTITEM, 0, (LPARAM)&it);
            st.iSubItem = 2; st.pszText = "Drive"; SendMessage(hlist, LVM_SETITEMTEXT, nents - 1, (LPARAM)&st);
        }
        curpath[0] = 0;
        SetWindowText(hmain, "Fileman - My Computer");
        sprintf(m, "%d drive(s)", nents);
        status(0, m); status(1, "");
        return;
    }
    strcpy(curpath, p);
    read_dir(curpath, 0);
    for (i = 0; i < nents; i++) {
        add_row(i, &ents[i]);
        if (!ents[i].dir) { files++; bytes += ents[i].size; }
    }
    sprintf(m, "Fileman - %s", curpath);
    SetWindowText(hmain, m);
    sprintf(m, "%d object(s)", nents);
    status(0, m);
    group(m + 0, bytes);
    strcat(m, " bytes in files");
    status(1, m);
}
static void go_item(int item)                              /* make a tree item current and show it */
{
    if (!item) return;
    SendMessage(htree, TVM_SELECTITEM, item, 0);
    show_folder(item);
}
static int find_child(int parent, const char *name)
{
    int c;
    char t[40];
    for (c = (int)SendMessage(htree, TVM_GETNEXTITEM, TVGN_CHILD, parent); c; c = (int)SendMessage(htree, TVM_GETNEXTITEM, TVGN_NEXT, c)) {
        SendMessage(htree, TVM_GETITEMTEXT, c, (LPARAM)t);
        if (!stricmp(t, name)) return c;
    }
    return 0;
}
static void go_up(void)
{
    int p = (int)SendMessage(htree, TVM_GETNEXTITEM, TVGN_PARENT, cur);
    if (p) go_item(p);
}
static void open_entry(int row, int i)                     /* row in the list, i: its index in ents */
{
    char name[40], full[100];
    SendMessage(hlist, LVM_GETITEMTEXT, row, (LPARAM)name);
    if (!curpath[0]) {                                     /* a drive in My Computer */
        int c = find_child(root, name);
        if (c) go_item(c);
        return;
    }
    if (i >= nents) return;
    if (ents[i].dir) {
        int c;
        SendMessage(htree, TVM_EXPAND, TVE_EXPAND, cur);
        c = find_child(cur, name);
        if (c) go_item(c);
        return;
    }
    join(full, curpath, name);
    {
        const char *t = type_of(&ents[i]);
        char cmd[130];
        if (!strcmp(t, "Program")) { strcpy(cmd, full); status(0, WinExec(cmd, SW_SHOWNORMAL) > 31 ? "Started" : "Cannot start that program"); }
        else if (!strcmp(t, "Text") || !strcmp(t, "C source") || !strcmp(t, "Header")) { sprintf(cmd, "\\TC\\BIN\\NOTEPAD.EXE %s", full); WinExec(cmd, SW_SHOWNORMAL); }
        else MessageBox(hmain, "There is no program for this kind of file.", name, MB_OK | MB_ICONASTERISK);
    }
}
static void activate(void)
{
    int i = (int)SendMessage(hlist, LVM_GETNEXTITEM, (WPARAM)-1, LVNI_SELECTED);
    if (i < 0) return;
    {
        char t[64];
        SendMessage(hlist, LVM_GETITEMTEXT, i, (LPARAM)t);
        if (!strcmp(t, "..")) { go_up(); return; }
    }
    open_entry(i, (int)SendMessage(hlist, LVM_GETITEMPARAM, i, 0));
}
static void list_selected(void)
{
    char m[100], t[64];
    int i = (int)SendMessage(hlist, LVM_GETNEXTITEM, (WPARAM)-1, LVNI_SELECTED), e;
    if (i < 0) return;
    e = (int)SendMessage(hlist, LVM_GETITEMPARAM, i, 0);
    SendMessage(hlist, LVM_GETITEMTEXT, i, (LPARAM)t);
    if (curpath[0] && e >= 0 && e < nents && !ents[e].dir) { char g[16]; group(g, ents[e].size); sprintf(m, "%s  %s bytes", t, g); }
    else sprintf(m, "%s", t);
    status(1, m);
}
static void set_view(int mode)
{
    long st = GetWindowLong(hlist, GWL_STYLE);
    SetWindowLong(hlist, GWL_STYLE, (st & ~(long)LVS_TYPEMASK) | mode);
    SendMessage(hlist, WM_SIZE, 0, 0);
    InvalidateRect(hlist, 0, TRUE);
}
static void list_sort(void)
{
    static int asc = 1, last = -1;
    int c = (int)SendMessage(hlist, LVM_GETLASTCOLUMN, 0, 0);
    asc = (c == last) ? !asc : 1;
    last = c;
    SendMessage(hlist, LVM_SORT, c, asc);
}

/* ---------------------------------------------------------------- window */
/* cells of tools.bmp: the Windows NT 3.5 File Manager toolbar (0-13) and an "up one level" arrow (14) */
#define TB_NEWWIN 10
#define TB_NAMES 4
#define TB_DETAILS 5
#define TB_SORTN 6
#define TB_SORTT 7
#define TB_SORTS 8
#define TB_SORTD 9
#define TB_UP 14
static const TBBUTTON tbb[] = {
    { TB_UP, IDM_UP, TBSTATE_ENABLED, TBSTYLE_BUTTON }, { TB_NEWWIN, IDM_OPEN, TBSTATE_ENABLED, TBSTYLE_BUTTON },
    { 0, 0, 0, TBSTYLE_SEP },
    { TB_NAMES, IDM_LIST, TBSTATE_ENABLED, TBSTYLE_BUTTON }, { TB_DETAILS, IDM_REPORT, TBSTATE_ENABLED, TBSTYLE_BUTTON },
    { 0, 0, 0, TBSTYLE_SEP },
    { TB_SORTN, IDM_BYNAME, TBSTATE_ENABLED, TBSTYLE_BUTTON }, { TB_SORTT, IDM_BYTYPE, TBSTATE_ENABLED, TBSTYLE_BUTTON },
    { TB_SORTS, IDM_BYSIZE, TBSTATE_ENABLED, TBSTYLE_BUTTON }, { TB_SORTD, IDM_BYDATE, TBSTATE_ENABLED, TBSTYLE_BUTTON } };
static void make_controls(void)
{
    int i, parts[2];
    LVCOLUMN c;
    htool = CreateWindow(TOOLBARCLASSNAME, "", WS_CHILD | WS_VISIBLE, 0, 0, 10, TBH, hmain, (HMENU)IDC_TOOL, 0, 0);
    SendMessage(htool, TB_SETSTRIP, IDB_TOOLS, 0);
    for (i = 0; i < 10; i++) SendMessage(htool, TB_ADDBUTTON, 0, (LPARAM)&tbb[i]);
    hstat = CreateWindow(STATUSCLASSNAME, "", WS_CHILD | WS_VISIBLE, 0, 0, 10, SBH, hmain, (HMENU)IDC_STATUS, 0, 0);
    parts[0] = 160; parts[1] = -1;
    SendMessage(hstat, SB_SETPARTS, 2, (LPARAM)parts);
    htree = CreateWindow(WC_TREEVIEW, "", WS_CHILD | WS_VISIBLE | WS_BORDER | WS_VSCROLL, 0, 0, 10, 10, hmain, (HMENU)IDC_TREE, 0, 0);
    hlist = CreateWindow(WC_LISTVIEW, "", WS_CHILD | WS_VISIBLE | WS_BORDER | WS_VSCROLL | WS_HSCROLL | LVS_REPORT, 0, 0, 10, 10, hmain, (HMENU)IDC_LIST, 0, 0);
    SendMessage(htree, TVM_SETIMAGES, IDB_ICONS, 0);
    SendMessage(hlist, LVM_SETIMAGES, IDB_ICONS, 0);
    c.pszText = "Name"; c.cx = 120; SendMessage(hlist, LVM_INSERTCOLUMN, 0, (LPARAM)&c);
    c.pszText = "Size"; c.cx = 66; SendMessage(hlist, LVM_INSERTCOLUMN, 1, (LPARAM)&c);
    c.pszText = "Type"; c.cx = 72; SendMessage(hlist, LVM_INSERTCOLUMN, 2, (LPARAM)&c);
    c.pszText = "Modified"; c.cx = 96; SendMessage(hlist, LVM_INSERTCOLUMN, 3, (LPARAM)&c);
    fill_drives();
    go_item(root);
}
static void layout(void)
{
    RECT r;
    int tw, h;
    if (!htree) return;
    GetClientRect(hmain, &r);
    tw = r.right * 2 / 5;
    if (tw < 96) tw = 96;
    if (tw > 170) tw = 170;
    h = r.bottom - TBH - SBH;
    MoveWindow(htool, 0, 0, r.right, TBH, TRUE);
    MoveWindow(htree, 0, TBH, tw, h, TRUE);
    MoveWindow(hlist, tw, TBH, r.right - tw, h, TRUE);
    MoveWindow(hstat, 0, r.bottom - SBH, r.right, SBH, TRUE);
}
static void command(int id, int code)
{
    switch (id) {
    case IDC_TREE:
        if (code == TVN_ITEMEXPANDING) tree_expanding();
        else if (code == TVN_SELCHANGED) show_folder((int)SendMessage(htree, TVM_GETNEXTITEM, TVGN_CARET, 0));
        return;
    case IDC_LIST:
        if (code == LVN_ITEMACTIVATE) activate();
        else if (code == LVN_ITEMCHANGED) list_selected();
        else if (code == LVN_COLUMNCLICK) list_sort();
        return;
    case IDM_OPEN: activate(); return;
    case IDM_UP: go_up(); return;
    case IDM_ROOT: go_item(root); return;
    case IDM_REFRESH: show_folder(cur); return;
    case IDM_REPORT: set_view(LVS_REPORT); return;
    case IDM_LIST: set_view(LVS_LIST); return;
    case IDM_SMALL: set_view(LVS_SMALLICON); return;
    case IDM_BYNAME: SendMessage(hlist, LVM_SORT, 0, 1); return;
    case IDM_BYSIZE: SendMessage(hlist, LVM_SORT, 1, 1); return;
    case IDM_BYTYPE: SendMessage(hlist, LVM_SORT, 2, 1); return;
    case IDM_BYDATE: SendMessage(hlist, LVM_SORT, 3, 1); return;
    case IDM_ICON: set_view(LVS_ICON); return;
    case IDM_ABOUT: DialogBox(0, MAKEINTRESOURCE(IDD_ABOUT), hmain, 0); return;
    case IDM_EXIT: DestroyWindow(hmain); return;
    }
}
static LRESULT FAR PASCAL FmProc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_CREATE: hmain = h; make_controls(); return 0;
    case WM_SIZE: layout(); return 0;
    case WM_SETFOCUS: if (htree) SetFocus(htree); return 0;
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
    wc.style = 0; wc.lpfnWndProc = FmProc; wc.cbClsExtra = wc.cbWndExtra = 0; wc.hInstance = inst;
    wc.hIcon = LoadIcon(inst, MAKEINTRESOURCE(IDI_APP)); wc.hCursor = 0; wc.hbrBackground = COLOR_BTNFACE + 1; wc.lpszMenuName = 0; wc.lpszClassName = "Fileman";
    RegisterClass(&wc);
    hmain = CreateWindow("Fileman", "Fileman", WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                         0, LoadMenu(inst, MAKEINTRESOURCE(IDR_MAIN)), inst, 0);
    if (!hmain) return 1;
    ShowWindow(hmain, show);
    UpdateWindow(hmain);
    layout();
    while (GetMessage(&m, 0, 0, 0)) { TranslateMessage(&m); DispatchMessage(&m); }
    return (int)m.wParam;
}
