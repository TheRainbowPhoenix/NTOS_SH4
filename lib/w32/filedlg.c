/* filedlg.c: the file browser dialog (FileDialog).  A modal popup like MessageBox: the current directory on top,
 * a list of ".." / [directories] / files, a name field, OK and Cancel.  Touch friendly: a tap selects, a second
 * tap on the selected row opens it; the ^ and v buttons page the list; the arrow keys work when the list has the
 * focus.  The directory comes from findfirst/findnext (Borland style; the same call on the device and in the sim). */
#include "w32.h"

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

#define FD_MAX 160
#define ID_NAME 5
#define ID_UP 10
#define ID_DOWN 11
#define ID_LIST 20

static char names[FD_MAX][14];
static char isdir[FD_MAX];
static int nent, top, sel, vis, lh;
static char cwd[80];
static const char *flt;
static HWND dlg, lst, edt, lbl;
static int fd_ok, fd_save;
static char *fd_out;
static int fd_max;

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int cmp_names(const char *a, const char *b)
{
    while (*a && lower(*a) == lower(*b)) { a++; b++; }
    return lower(*a) - lower(*b);
}
/* "*.c;*.h" style list; empty or *.* matches everything */
static int fd_match(const char *name)
{
    const char *p = flt, *dot;
    if (!p || !*p || !strcmp(p, "*.*") || !strcmp(p, "*")) return 1;
    dot = strrchr(name, '.');
    while (*p) {
        const char *e = p;
        int n;
        while (*e && *e != ';') e++;
        n = (int)(e - p);
        if (n >= 2 && p[0] == '*' && p[1] == '.') {
            if (dot) {
                int i = 0;
                const char *x = dot + 1, *y = p + 2;
                while (y < e && lower(*x) == lower(*y)) { x++; y++; }
                if (y == e && !*x) return 1;
                (void)i;
            }
        } else if (n == 1 && *p == '*') return 1;
        p = *e ? e + 1 : e;
    }
    return 0;
}
static void fd_load(void)
{
    struct fdblk b;
    char pat[100];
    int r, i, j, first;
    nent = 0;
    if (cwd[1]) { strcpy(names[0], ".."); isdir[0] = 1; nent = 1; }
    first = nent;
    strcpy(pat, cwd);
    if (pat[strlen(pat) - 1] != '\\') strcat(pat, "\\");
    strcat(pat, "*.*");
    r = findfirst(pat, &b, 0x10);
    while (r == 0 && nent < FD_MAX) {
        if (strcmp(b.ff_name, ".") && strcmp(b.ff_name, "..")) {
            int d = (b.ff_attrib & 0x10) != 0;
            if (d || fd_match(b.ff_name)) {
                strncpy(names[nent], b.ff_name, 13);
                names[nent][13] = 0;
                isdir[nent] = (char)d;
                nent++;
            }
        }
        r = findnext(&b);
    }
    for (i = first + 1; i < nent; i++) {        /* directories first, then by name */
        char t[14];
        char td = isdir[i];
        strcpy(t, names[i]);
        for (j = i - 1; j >= first; j--) {
            int swap = isdir[j] == td ? cmp_names(names[j], t) > 0 : (!isdir[j] && td);
            if (!swap) break;
            strcpy(names[j + 1], names[j]);
            isdir[j + 1] = isdir[j];
        }
        strcpy(names[j + 1], t);
        isdir[j + 1] = td;
    }
    top = 0;
    sel = 0;
}
static void fd_show_dir(void)
{
    fd_load();
    SetWindowText(lbl, cwd);
    InvalidateRect(lst, 0, TRUE);
}
static void fd_scroll_to(int i)
{
    if (i < 0) i = 0;
    if (i >= nent) i = nent - 1;
    if (i < 0) i = 0;
    sel = i;
    if (sel < top) top = sel;
    if (sel >= top + vis) top = sel - vis + 1;
    if (top < 0) top = 0;
    InvalidateRect(lst, 0, FALSE);
}
static void fd_page(int dir)
{
    int t = top + dir * (vis > 1 ? vis - 1 : 1);
    if (t > nent - vis) t = nent - vis;
    if (t < 0) t = 0;
    top = t;
    if (sel < top) sel = top;
    if (sel >= top + vis) sel = top + vis - 1;
    if (sel >= nent) sel = nent - 1;
    if (sel < 0) sel = 0;
    InvalidateRect(lst, 0, FALSE);
}
static void fd_finish(const char *name)
{
    int n;
    if (name[0] == '\\' || (name[0] && name[1] == ':')) {
        strncpy(fd_out, name, fd_max - 1);
        fd_out[fd_max - 1] = 0;
    } else {
        n = (int)strlen(cwd);
        strncpy(fd_out, cwd, fd_max - 1);
        fd_out[fd_max - 1] = 0;
        if (n > 0 && cwd[n - 1] != '\\' && n < fd_max - 1) strcat(fd_out, "\\");
        n = (int)strlen(fd_out);
        strncpy(fd_out + n, name, fd_max - 1 - n);
        fd_out[fd_max - 1] = 0;
    }
    fd_ok = 1;
    PostMessage(dlg, WM_CLOSE, 0, 0);
}
/* open the selected row: enter a directory or choose a file */
static void fd_activate(int i)
{
    int n;
    if (i < 0 || i >= nent) return;
    if (!isdir[i]) { fd_finish(names[i]); return; }
    if (!strcmp(names[i], "..")) {
        char *s = strrchr(cwd, '\\');
        if (s && s != cwd) *s = 0; else strcpy(cwd, "\\");
    } else {
        n = (int)strlen(cwd);
        if (n > 0 && cwd[n - 1] != '\\') strcat(cwd, "\\");
        if (strlen(cwd) + strlen(names[i]) < sizeof cwd - 1) strcat(cwd, names[i]);
    }
    fd_show_dir();
}

static LRESULT list_proc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        RECT r, row;
        int i;
        HDC dc = BeginPaint(h, &ps);
        GetClientRect(h, &r);
        FillRect(dc, &r, w32_sys_brush(COLOR_WINDOW));
        SetBkMode(dc, TRANSPARENT);
        for (i = 0; i < vis + 1 && top + i < nent; i++) {
            char t[20];
            int k = top + i;
            row.left = 1; row.right = r.right - 1; row.top = 1 + i * lh; row.bottom = row.top + lh;
            if (row.top >= r.bottom) break;
            if (k == sel) {
                FillRect(dc, &row, w32_sys_brush(COLOR_HIGHLIGHT));
                SetTextColor(dc, GetSysColor(COLOR_HIGHLIGHTTEXT));
            } else SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
            if (isdir[k] && strcmp(names[k], "..")) { t[0] = '['; strcpy(t + 1, names[k]); strcat(t, "]"); }
            else strcpy(t, names[k]);
            TextOut(dc, 4, row.top + 1, t, (int)strlen(t));
        }
        FrameRect(dc, &r, w32_sys_brush(COLOR_WINDOWFRAME));
        EndPaint(h, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int k = top + ((short)HIWORD(l) - 1) / lh;
        SetFocus(h);
        if (k < 0 || k >= nent) return 0;
        if (k == sel) { fd_activate(k); return 0; }
        fd_scroll_to(k);
        if (!isdir[k]) SetWindowText(edt, names[k]);
        return 0;
    }
    case WM_KEYDOWN:
        if (w == VK_UP) fd_scroll_to(sel - 1);
        else if (w == VK_DOWN) fd_scroll_to(sel + 1);
        else if (w == VK_PRIOR) fd_page(-1);
        else if (w == VK_NEXT) fd_page(1);
        else if (w == VK_HOME) fd_scroll_to(0);
        else if (w == VK_END) fd_scroll_to(nent - 1);
        else if (w == VK_RETURN) fd_activate(sel);
        else return DefWindowProc(h, msg, w, l);
        if (sel >= 0 && sel < nent && !isdir[sel]) SetWindowText(edt, names[sel]);
        return 0;
    }
    return DefWindowProc(h, msg, w, l);
}
static LRESULT dlg_proc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_COMMAND:
        switch ((int)(w & 0xFFFF)) {
        case IDOK: {
            char t[80];
            GetWindowText(edt, t, sizeof t);
            if (t[0]) fd_finish(t);
            else if (sel >= 0 && sel < nent) fd_activate(sel);
            return 0;
        }
        case IDCANCEL: PostMessage(h, WM_CLOSE, 0, 0); return 0;
        case ID_UP: fd_page(-1); return 0;
        case ID_DOWN: fd_page(1); return 0;
        }
        return 0;
    case WM_CLOSE:
        DestroyWindow(h);
        return 0;
    }
    return DefWindowProc(h, msg, w, l);
}

/* Shows the browser.  path holds the starting file (its directory is shown, its name is in the name field) and
 * receives the chosen full path.  filter is like "*.c;*.h" (0: everything).  Returns TRUE for OK. */
BOOL FileDialog(HWND owner, LPCSTR title, LPSTR path, int max, LPCSTR filter, int save)
{
    static int registered;
    WNDCLASS wc;
    MSG m;
    RECT dr, cr;
    TEXTMETRIC tm;
    HDC sdc;
    int th, bw, bh, cw, ch, sb, ly, lhgt, ny, i;
    char *slash;
    w32_init_controls();
    if (!registered) {
        memset(&wc, 0, sizeof wc);
        wc.lpfnWndProc = dlg_proc; wc.hbrBackground = COLOR_BTNFACE + 1; wc.lpszClassName = "NeptuneFileDlg";
        RegisterClass(&wc);
        wc.lpfnWndProc = list_proc; wc.hbrBackground = 0; wc.lpszClassName = "NeptuneFileList";
        RegisterClass(&wc);
        registered = 1;
    }
    flt = filter;
    fd_out = path;
    fd_max = max;
    fd_ok = 0;
    fd_save = save;
    /* start directory: the directory of the given path, else the current directory */
    strcpy(cwd, "\\");
    if (path[0]) {
        strncpy(cwd, path, sizeof cwd - 1);
        cwd[sizeof cwd - 1] = 0;
        slash = strrchr(cwd, '\\');
        if (slash) { if (slash == cwd) cwd[1] = 0; else *slash = 0; }
        else getcwd(cwd, sizeof cwd);
    } else getcwd(cwd, sizeof cwd);
    if (!cwd[0]) strcpy(cwd, "\\");
    sdc = GetDC(0);
    GetTextMetrics(sdc, &tm);
    ReleaseDC(0, sdc);
    th = tm.tmHeight;
    lh = th + 3;
    bw = 8 * tm.tmAveCharWidth + 6; bh = th + 8;
    DialogRect(&dr, 95, DLG_TOP);
    dlg = CreateWindowEx(WS_EX_DLGMODALFRAME, "NeptuneFileDlg", title ? title : "Open", WS_POPUP | WS_CAPTION | WS_SYSMENU,
                         dr.left, dr.top, dr.right - dr.left, dr.bottom - dr.top, 0, 0, 0, 0);
    if (!dlg) return FALSE;
    GetClientRect(dlg, &cr);
    cw = cr.right - cr.left; ch = cr.bottom - cr.top;
    sb = 3 * tm.tmAveCharWidth + 4;
    ly = th + 8;
    ny = ch - bh - 8 - (th + 8) - 4;
    lhgt = ny - 4 - ly;
    vis = (lhgt - 2) / lh;
    lbl = CreateWindow("STATIC", cwd, WS_CHILD | WS_VISIBLE, 4, 3, cw - 8, th + 2, dlg, (HMENU)0, 0, 0);
    lst = CreateWindow("NeptuneFileList", "", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 4, ly, cw - 12 - sb, lhgt, dlg, (HMENU)ID_LIST, 0, 0);
    CreateWindow("BUTTON", "^", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, cw - 4 - sb, ly, sb, lhgt / 2 - 1, dlg, (HMENU)ID_UP, 0, 0);
    CreateWindow("BUTTON", "v", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, cw - 4 - sb, ly + lhgt / 2 + 1, sb, lhgt - lhgt / 2 - 1, dlg, (HMENU)ID_DOWN, 0, 0);
    edt = CreateWindow("EDIT", "", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 4, ny, cw - 8, th + 8, dlg, (HMENU)ID_NAME, 0, 0);
    CreateWindow("BUTTON", "OK", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, cw / 2 - bw - 4, ch - bh - 6, bw, bh, dlg, (HMENU)IDOK, 0, 0);
    CreateWindow("BUTTON", "Cancel", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, cw / 2 + 4, ch - bh - 6, bw, bh, dlg, (HMENU)IDCANCEL, 0, 0);
    fd_load();
    slash = strrchr(path, '\\');
    SetWindowText(edt, slash ? slash + 1 : path);
    (void)i;
    ShowWindow(dlg, SW_SHOWNORMAL);
    if (lst) SetFocus(lst);
    if (owner) EnableWindow(owner, FALSE);
    while (IsWindow(dlg) && GetMessage(&m, 0, 0, 0)) {
        TranslateMessage(&m);
        DispatchMessage(&m);
    }
    if (owner) EnableWindow(owner, TRUE);
    return fd_ok ? TRUE : FALSE;
}
