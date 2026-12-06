/* res.c: the resource runtime.  RC (sh4cc/neptune/tc/RC.C) writes the resources of a program as constant
 * tables and rc_init() registers them here; menus, strings, icons and dialogs are then loaded by id. */
#include "w32.h"

#define MAX_TABLES 4
static const RESENTRY *tables[MAX_TABLES];

void RegisterResources(const RESENTRY *t)
{
    int i;
    for (i = 0; i < MAX_TABLES; i++) {
        if (tables[i] == t) return;
        if (!tables[i]) { tables[i] = t; return; }
    }
}
static const RESENTRY *find_res(int type, int id)
{
    int i;
    const RESENTRY *e;
    for (i = 0; i < MAX_TABLES && tables[i]; i++)
        for (e = tables[i]; e->type; e++)
            if (e->type == type && e->id == id) return e;
    return 0;
}

int LoadString(HINSTANCE inst, UINT id, LPSTR buf, int max)
{
    const RESENTRY *e = find_res(3, (int)id);
    int n;
    if (!e || max <= 0) { if (max > 0) buf[0] = 0; return 0; }
    n = (int)strlen((const char *)e->data);
    if (n > max - 1) n = max - 1;
    memcpy(buf, e->data, n);
    buf[n] = 0;
    return n;
}

static HMENU build_menu(const MENUITEMRES *it, int popup)
{
    HMENU m = popup ? CreatePopupMenu() : CreateMenu();
    for (; it->kind >= 0; it++) {
        if (it->kind == 2) AppendMenu(m, MF_SEPARATOR, 0, 0);
        else if (it->kind == 1) AppendMenu(m, MF_POPUP, (UINT)build_menu(it->sub, 1), it->text);
        else AppendMenu(m, MF_STRING | ((it->flags & 1) ? MF_GRAYED : 0) | ((it->flags & 2) ? MF_CHECKED : 0), (UINT)it->id, it->text);
    }
    return m;
}
HMENU LoadMenu(HINSTANCE inst, LPCSTR name)
{
    const RESENTRY *e = find_res(1, (int)(long)name);
    return e ? build_menu((const MENUITEMRES *)e->data, 0) : 0;
}

/* the icon handle is just its id: the picture stays in the program's tables */
HICON LoadIcon(HINSTANCE inst, LPCSTR name)
{
    int id = (int)(long)name;
    return find_res(4, id) ? (HICON)id : 0;
}
BOOL DrawIcon(HDC dc, int x, int y, HICON icon)
{
    const RESENTRY *e = find_res(4, (int)icon);
    const ICONRES *ic;
    if (!e) return FALSE;
    ic = (const ICONRES *)e->data;
    return (BOOL)CALL6(W32_DrawBits, dc, x, y, ic->w, ic->h, ic->bits);
}

BOOL DrawStripImage(HDC dc, int x, int y, int id, int index)
{
    const RESENTRY *e = find_res(5, id);
    const BITMAPRES *b;
    if (!e) return FALSE;
    b = (const BITMAPRES *)e->data;
    if (index < 0 || index >= b->n) return FALSE;
    return (BOOL)CALL6(W32_DrawBits, dc, x, y, b->cell, b->cell, b->bits + (long)index * b->cell * b->cell);
}
int GetStripCells(int id)
{
    const RESENTRY *e = find_res(5, id);
    return e ? ((const BITMAPRES *)e->data)->n : 0;
}

/* ---- DialogBox ---- */
#define MAX_DLG 4
static struct { HWND h; DLGPROC proc; int result, done; } dlg[MAX_DLG];
static int ndlg;

static int dlg_find(HWND h)
{
    int i;
    for (i = 0; i < ndlg; i++) if (dlg[i].h == h) return i;
    return -1;
}
BOOL EndDialog(HWND h, int result)
{
    int i = dlg_find(h);
    if (i < 0) return FALSE;
    dlg[i].result = result;
    dlg[i].done = 1;
    PostMessage(h, WM_NULL, 0, 0);               /* wake the modal loop */
    return TRUE;
}
static LRESULT FAR PASCAL dlg_proc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    int i = dlg_find(h);
    if (i >= 0 && dlg[i].proc) {
        LRESULT r = (LRESULT)dlg[i].proc(h, msg, w, l);
        if (r) return r;
    }
    switch (msg) {
    case WM_COMMAND:
        if (LOWORD(w) == IDOK || LOWORD(w) == IDCANCEL) EndDialog(h, LOWORD(w));
        return 0;
    case WM_CLOSE:
        EndDialog(h, IDCANCEL);
        return 0;
    case WM_ERASEBKGND:
        break;
    }
    return DefWindowProc(h, msg, w, l);
}
int DialogBox(HINSTANCE inst, LPCSTR name, HWND owner, DLGPROC proc)
{
    static int registered;
    const RESENTRY *e = find_res(2, (int)(long)name);
    const DLGRES *d;
    const DLGCTLRES *c;
    WNDCLASS wc;
    RECT r;
    HWND h, first = 0;
    MSG m;
    int slot, result, fx, fy, cap;
    if (!e || ndlg >= MAX_DLG) return -1;
    d = (const DLGRES *)e->data;
    if (!registered) {
        wc.style = 0; wc.lpfnWndProc = dlg_proc; wc.cbClsExtra = wc.cbWndExtra = 0; wc.hInstance = 0; wc.hIcon = 0; wc.hCursor = 0;
        wc.hbrBackground = COLOR_BTNFACE + 1; wc.lpszMenuName = 0; wc.lpszClassName = "NeptuneDialog";
        RegisterClass(&wc);
        registered = 1;
    }
    DialogRect(&r, d->height, d->align);
    h = CreateWindowEx(WS_EX_DLGMODALFRAME, "NeptuneDialog", d->caption, WS_POPUP | WS_CAPTION | WS_SYSMENU,
                       r.left, r.top, r.right - r.left, r.bottom - r.top, 0, 0, 0, 0);
    if (!h) return -1;
    fx = GetSystemMetrics(SM_CXDLGFRAME); fy = GetSystemMetrics(SM_CYDLGFRAME);
    (void)fx; (void)fy; (void)cap;
    slot = ndlg++;
    dlg[slot].h = h; dlg[slot].proc = proc; dlg[slot].result = 0; dlg[slot].done = 0;
    for (c = d->ctl; c->cls; c++) {
        HWND ch = CreateWindow(c->cls, c->text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | (DWORD)c->style, c->x, c->y, c->cx, c->cy, h, (HMENU)(long)c->id, 0, 0);
        if (!first && ch && (c->style & 0x0F) != 7) first = ch;
    }
    if (proc && proc(h, WM_INITDIALOG, (WPARAM)first, 0) == 0 && first) { }
    else if (first) SetFocus(first);
    ShowWindow(h, SW_SHOWNORMAL);
    if (owner) EnableWindow(owner, FALSE);
    while (!dlg[slot].done && IsWindow(h) && GetMessage(&m, 0, 0, 0)) {
        TranslateMessage(&m);
        DispatchMessage(&m);
    }
    if (owner) EnableWindow(owner, TRUE);
    result = dlg[slot].result;
    if (IsWindow(h)) DestroyWindow(h);
    ndlg--;
    return result;
}

/* ---- WinExec: start a program without waiting for it (a program of its own, like progman starting an application) ---- */
#ifdef __NEPTUNE__
#include <process.h>
#endif
#ifdef __NEPTUNE__
#include <stdio.h>
#include <string.h>
/* the Subsystem field of a program's PE header: 9 (GUI), 3 (console); 0 when it cannot be read */
static int pe_subsystem(const char *path)
{
    unsigned char hdr[0x100];
    FILE *f = fopen(path, "rb");
    int pe, sub = 0;
    if (!f) return 0;
    if (fread(hdr, 1, 64, f) == 64 && hdr[0] == 'M' && hdr[1] == 'Z') {
        pe = hdr[0x3C] | hdr[0x3D] << 8;                       /* e_lfanew (little-endian) */
        if (pe < 0x1B0 && fseek(f, pe + 24 + 68, 0) == 0 && fread(hdr, 1, 2, f) == 2) sub = hdr[0] | hdr[1] << 8;
    }
    fclose(f);
    return sub;
}
#endif
int WinExec(LPCSTR cmdline, UINT show)
{
#ifdef __NEPTUNE__
    char line[130], *argv[16], *p;
    int argc = 0, i;
    strncpy(line, cmdline, sizeof line - 1); line[sizeof line - 1] = 0;
    p = line;
    while (*p && argc < 14) {
        while (*p == ' ') p++;
        if (!*p) break;
        argv[argc++] = p;
        while (*p && *p != ' ') p++;
        if (*p) *p++ = 0;
    }
    if (!argc) return 2;
    if (pe_subsystem(argv[0]) == 3) {                 /* a console program runs in a console window */
        for (i = argc; i > 0; i--) argv[i] = argv[i - 1];
        argv[0] = "\\TC\\BIN\\CONHOST.EXE";
        argc++;
        argv[argc] = 0;
        return spawnv(P_NOWAIT, argv[0], argv) >= 0 ? 33 : 2;
    }
    argv[argc] = 0;
    return spawnv(P_NOWAIT, argv[0], argv) >= 0 ? 33 : 2;
#else
    return 2;               /* the host simulator cannot start other programs */
#endif
}
