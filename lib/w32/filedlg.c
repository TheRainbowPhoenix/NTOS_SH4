/* filedlg.c: the file browser dialog (FileDialog).  A modal popup like MessageBox: the current directory on top,
 * a list of ".." / [directories] / files, a name field, OK and Cancel.  Touch friendly: a tap selects, a second
 * tap on the selected row opens it; the ^ and v buttons page the list; the arrow keys work when the list has the
 * focus.  The directory comes from findfirst/findnext (Borland style; the same call on the device and in the sim). */
#include "w32.h"
#include "fileicons.h"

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

#define FD_MAX 400
#define ID_NAME 5
#define ID_UP 10
#define ID_DOWN 11
#define ID_LIST 20

static char names[FD_MAX][14];
static char isdir[FD_MAX];
static int nent, top, sel, vis, lh;
static char cwd[80];             /* "" is My Computer: the list of drives */
static const char *flt;
static HWND dlg, lst, edt, lbl;
static int fd_ok, fd_save;
static char *fd_out;
static int fd_max;

static const unsigned short *icon_of(const char *name, int dir)
{
    const char *e = strrchr(name, '.');
    if (dir) return fi_folder;
    if (!e) return fi_file;
    e++;
    if (!stricmp(e, "c") || !stricmp(e, "cpp") || !stricmp(e, "java")) return fi_c;
    if (!stricmp(e, "h") || !stricmp(e, "hpp") || !stricmp(e, "rc")) return fi_h;
    if (!stricmp(e, "txt") || !stricmp(e, "doc") || !stricmp(e, "md")) return fi_text;
    if (!stricmp(e, "exe") || !stricmp(e, "com") || !stricmp(e, "dll")) return fi_exe;
    if (!stricmp(e, "bmp") || !stricmp(e, "ico")) return fi_bmp;
    return fi_file;
}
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
        if (n >= 1 && p[0] != '*' && p[0] != '.' && !memchr(p, '.', n)) {      /* a bare extension: "BMP" */
            const char *x = dot ? dot + 1 : 0;
            int k = 0;
            if (x) { while (k < n && lower(x[k]) == lower(p[k])) k++; if (k == n && !x[k]) return 1; }
        } else if (n >= 2 && p[0] == '*' && p[1] == '.') {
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
/* The listing is read a few entries per timer tick (the host drive answers one entry per round trip and is slow): the list shows
 * "Loading..." until the first entries are in, the dialog keeps answering, and the sort happens when the last entry is in. */
static int loading, ld_drive, ld_first, ld_more;
static struct fdblk ld_b;
static void fd_sort(void)
{
    int i, j, first = ld_first;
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
}
static void fd_step(void)
{
    int n = 0;
    char pat[8];
    if (!loading) return;
    if (!cwd[0]) {                                   /* My Computer: the drives that answer */
        while (ld_drive <= 'Z' && n < 2) {
            sprintf(pat, "%c:\\*.*", ld_drive);
            if (findfirst(pat, &ld_b, 0x10) == 0) { sprintf(names[nent], "%c:", ld_drive); isdir[nent] = 1; nent++; }
            ld_drive++; n++;
        }
        if (ld_drive > 'Z') loading = 0;
    } else {
        while (ld_more && nent < FD_MAX && n < 10) {
            if (strcmp(ld_b.ff_name, ".") && strcmp(ld_b.ff_name, "..")) {
                int d = (ld_b.ff_attrib & 0x10) != 0;
                if (d || fd_match(ld_b.ff_name)) {
                    strncpy(names[nent], ld_b.ff_name, 13);
                    names[nent][13] = 0;
                    isdir[nent] = (char)d;
                    nent++;
                }
            }
            ld_more = findnext(&ld_b) == 0;
            n++;
        }
        if (!ld_more || nent >= FD_MAX) { loading = 0; fd_sort(); }
    }
    if (!loading) KillTimer(dlg, 1);
    InvalidateRect(lst, 0, FALSE);
}
static void fd_load(void)
{
    char pat[100];
    nent = 0; top = 0; sel = 0;
    ld_first = 1;
    loading = 1;
    if (!cwd[0]) {
        ld_drive = 'C'; ld_first = 0;
    } else {
        strcpy(names[0], ".."); isdir[0] = 1; nent = 1;
        strcpy(pat, cwd);
        if (pat[strlen(pat) - 1] != '\\') strcat(pat, "\\");
        strcat(pat, "*.*");
        ld_more = findfirst(pat, &ld_b, 0x10) == 0;
    }
    SetTimer(dlg, 1, 20, 0);
}
static void fd_show_dir(void)
{
    fd_load();
    SetWindowText(lbl, cwd[0] ? cwd : "My Computer");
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
    if (!cwd[0] && !(name[0] == '\\' || (name[0] && name[1] == ':'))) return;   /* My Computer: no folder to put it in */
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
    if (loading && i > 0) return;                  /* the list is not sorted yet */
    if (!cwd[0]) { strcpy(cwd, names[i]); strcat(cwd, "\\"); }      /* a drive */
    else if (!strcmp(names[i], "..")) {
        int len = (int)strlen(cwd), root = cwd[1] == ':' ? 2 : 0;
        char *sl;
        if (len > root + 1 && cwd[len - 1] == '\\') cwd[--len] = 0;
        sl = strrchr(cwd, '\\');
        if (!sl || len <= root + 1) cwd[0] = 0;                                /* at the root of a drive: My Computer */
        else if (sl == cwd + root) sl[1] = 0;                                  /* "C:\TC" -> "C:\" */
        else *sl = 0;                                                          /* up one folder */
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
            strcpy(t, names[k]);
            CALL6(W32_DrawBits, dc, 3, row.top + (lh - 16) / 2, 16, 16, icon_of(names[k], isdir[k]));
            TextOut(dc, 23, row.top + (lh - 14) / 2 + 1, t, (int)strlen(t));
        }
        if (loading) {
            SetTextColor(dc, GetSysColor(COLOR_GRAYTEXT));
            TextOut(dc, 23, 1 + (nent > 0 ? nent : 0) * lh + (lh - 14) / 2 + 1, "Loading...", 10);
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
    case WM_TIMER:
        fd_step();
        return 0;
    case WM_CLOSE:
        loading = 0;
        KillTimer(h, 1);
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
    lh = th + 3 < 18 ? 18 : th + 3;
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

/* ---- ChooseColor: 48 basic colours and red / green / blue fields; modal like FileDialog ---- */
#define CC_COLS 8
#define CC_ROWS 6
static COLORREF cc_basic[48];
static COLORREF cc_cur;
static HWND cc_dlg, cc_e[3];
static int cc_ok, cc_x, cc_y, cc_cell;
static void cc_init_basic(void)
{
    static const unsigned long rgb[48] = { 0xFF8080,0xFFFF80,0x80FF80,0x00FF80,0x80FFFF,0x0080FF,0xFF80C0,0xFF80FF,0xFF0000,0xFFFF00,0x80FF00,0x00FF40,0x00FFFF,0x0080C0,0x8080C0,0xFF00FF,0x804040,0xFF8040,0x00FF00,0x008080,0x004080,0x8080FF,0x800040,0xFF0080,0x800000,0xFF8000,0x008000,0x008040,0x0000FF,0x0000A0,0x800080,0x8000FF,0x400000,0x804000,0x004000,0x004040,0x000080,0x000040,0x400040,0x400080,0x000000,0x808000,0x808040,0x808080,0x408080,0xC0C0C0,0x400040,0xFFFFFF };
    int i;
    for (i = 0; i < 48; i++) cc_basic[i] = (COLORREF)(((rgb[i] >> 16) & 255) | (rgb[i] & 0xFF00) | ((rgb[i] & 255) << 16));
}
static void cc_set_fields(void)
{
    char t[8];
    wsprintf(t, "%d", (int)(cc_cur & 255)); SetWindowText(cc_e[0], t);
    wsprintf(t, "%d", (int)((cc_cur >> 8) & 255)); SetWindowText(cc_e[1], t);
    wsprintf(t, "%d", (int)((cc_cur >> 16) & 255)); SetWindowText(cc_e[2], t);
}
static void cc_get_fields(void)
{
    int v[3], i;
    for (i = 0; i < 3; i++) { char t[8]; GetWindowText(cc_e[i], t, sizeof t); v[i] = atoi(t); if (v[i] < 0) v[i] = 0; if (v[i] > 255) v[i] = 255; }
    cc_cur = (COLORREF)(v[0] | (v[1] << 8) | (v[2] << 16));
}
static LRESULT cc_proc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        RECT r;
        int i;
        HDC dc = BeginPaint(h, &ps);
        for (i = 0; i < 48; i++) {
            HBRUSH b = CreateSolidBrush(cc_basic[i]);
            r.left = cc_x + (i % CC_COLS) * cc_cell; r.top = cc_y + (i / CC_COLS) * cc_cell; r.right = r.left + cc_cell - 2; r.bottom = r.top + cc_cell - 2;
            FillRect(dc, &r, b);
            FrameRect(dc, &r, w32_sys_brush(COLOR_WINDOWFRAME));
            DeleteObject(b);
        }
        {   /* the colour that OK would give */
            HBRUSH b = CreateSolidBrush(cc_cur);
            r.left = cc_x; r.top = cc_y + CC_ROWS * cc_cell + 4; r.right = r.left + 3 * cc_cell; r.bottom = r.top + cc_cell + 8;
            FillRect(dc, &r, b);
            FrameRect(dc, &r, w32_sys_brush(COLOR_WINDOWFRAME));
            DeleteObject(b);
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int x = (short)LOWORD(l) - cc_x, y = (short)HIWORD(l) - cc_y;
        if (x >= 0 && y >= 0 && x < CC_COLS * cc_cell && y < CC_ROWS * cc_cell) {
            cc_cur = cc_basic[(y / cc_cell) * CC_COLS + x / cc_cell];
            cc_set_fields();
            InvalidateRect(h, 0, FALSE);
        }
        return 0;
    }
    case WM_COMMAND:
        if ((int)(w & 0xFFFF) == IDOK) { cc_get_fields(); cc_ok = 1; DestroyWindow(h); }
        else if ((int)(w & 0xFFFF) == IDCANCEL) DestroyWindow(h);
        else if ((int)(w >> 16) == 0x0300) { cc_get_fields(); InvalidateRect(h, 0, FALSE); }       /* EN_CHANGE */
        return 0;
    case WM_CLOSE: DestroyWindow(h); return 0;
    }
    return DefWindowProc(h, msg, w, l);
}
BOOL PickColor(HWND owner, COLORREF *color)
{
    static int registered;
    WNDCLASS wc;
    MSG m;
    RECT dr, cr;
    TEXTMETRIC tm;
    HDC sdc;
    int th, cw, ch, bw, bh, ey;
    w32_init_controls();
    if (!registered) {
        memset(&wc, 0, sizeof wc);
        wc.lpfnWndProc = cc_proc; wc.hbrBackground = COLOR_BTNFACE + 1; wc.lpszClassName = "NeptuneColorDlg";
        RegisterClass(&wc);
        registered = 1;
    }
    cc_init_basic();
    cc_cur = *color; cc_ok = 0;
    sdc = GetDC(0); GetTextMetrics(sdc, &tm); ReleaseDC(0, sdc);
    th = tm.tmHeight; bw = 8 * tm.tmAveCharWidth + 6; bh = th + 8;
    DialogRect(&dr, 50, DLG_TOP);                 /* the upper half: the on-screen keyboard takes the lower one */
    cc_dlg = CreateWindowEx(WS_EX_DLGMODALFRAME, "NeptuneColorDlg", "Color", WS_POPUP | WS_CAPTION | WS_SYSMENU,
                            dr.left, dr.top, dr.right - dr.left, dr.bottom - dr.top, 0, 0, 0, 0);
    if (!cc_dlg) return FALSE;
    GetClientRect(cc_dlg, &cr);
    cw = cr.right - cr.left; ch = cr.bottom - cr.top;
    cc_cell = (cw - 8) / CC_COLS;
    if (cc_cell > 24) cc_cell = 24;               /* half the size it had: the dialog stays small, OK stays reachable */
    if (cc_cell * (CC_ROWS + 1) + 4 + 8 + bh + th + 20 > ch) cc_cell = (ch - 4 - 8 - bh - th - 20) / (CC_ROWS + 1);
    cc_x = (cw - cc_cell * CC_COLS) / 2; cc_y = 4;
    ey = cc_y + CC_ROWS * cc_cell + 4;
    {
        int ex = cc_x + 3 * cc_cell + 8, ew = (cw - ex - 8 - 3 * 4 - 3 * tm.tmAveCharWidth * 2) / 3, i, x = ex;
        static const char *lab[3] = { "R", "G", "B" };
        for (i = 0; i < 3; i++) {
            CreateWindow("STATIC", lab[i], WS_CHILD | WS_VISIBLE, x, ey + 3, 2 * tm.tmAveCharWidth, th, cc_dlg, (HMENU)0, 0, 0);
            cc_e[i] = CreateWindow("EDIT", "0", WS_CHILD | WS_VISIBLE | WS_TABSTOP, x + 2 * tm.tmAveCharWidth, ey, ew, th + 8, cc_dlg, (HMENU)(50 + i), 0, 0);
            x += 2 * tm.tmAveCharWidth + ew + 4;
        }
    }
    cc_set_fields();
    CreateWindow("BUTTON", "OK", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, cw / 2 - bw - 4, ch - bh - 6, bw, bh, cc_dlg, (HMENU)IDOK, 0, 0);
    CreateWindow("BUTTON", "Cancel", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, cw / 2 + 4, ch - bh - 6, bw, bh, cc_dlg, (HMENU)IDCANCEL, 0, 0);
    ShowWindow(cc_dlg, SW_SHOWNORMAL);
    if (owner) EnableWindow(owner, FALSE);
    while (IsWindow(cc_dlg) && GetMessage(&m, 0, 0, 0)) { TranslateMessage(&m); DispatchMessage(&m); }
    if (owner) EnableWindow(owner, TRUE);
    if (cc_ok) *color = cc_cur;
    return cc_ok ? TRUE : FALSE;
}
