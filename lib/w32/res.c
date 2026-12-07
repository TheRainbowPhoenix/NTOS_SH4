/* res.c: the resource runtime.  RC (sh4cc/neptune/tc/RC.C) writes the resources of a program as constant
 * tables and rc_init() registers them here; menus, strings, icons and dialogs are then loaded by id. */
#include "w32.h"
#include "neptres.h"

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
static int lc(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
/* a resource name: an id, or (Win16 style) a string that RC recorded as type 9 */
static int res_id(LPCSTR name)
{
    int i;
    const RESENTRY *e;
    if ((unsigned long)name <= 0xFFFF) return (int)(long)name;
    for (i = 0; i < MAX_TABLES && tables[i]; i++)
        for (e = tables[i]; e->type; e++)
            if (e->type == 9) {
                const char *a = (const char *)e->data, *b = name;
                while (*a && lc(*a) == lc(*b)) { a++; b++; }
                if (!*a && !*b) return e->id;
            }
    return -1;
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
    const RESENTRY *e = find_res(1, res_id(name));
    return e ? build_menu((const MENUITEMRES *)e->data, 0) : 0;
}

/* the icon handle is just its id: the picture stays in the program's tables */
HICON LoadIcon(HINSTANCE inst, LPCSTR name)
{
    int id = res_id(name);
    return find_res(4, id) ? (HICON)id : 0;
}
/* accelerator tables are skipped by RC for now: the menus' own keys still work */
HANDLE LoadAccelerators(HINSTANCE inst, LPCSTR name) { return 0; }
int TranslateAccelerator(HWND w, HANDLE table, MSG *m) { return 0; }
HANDLE LoadImage(HINSTANCE inst, LPCSTR name, UINT type, int cx, int cy, UINT flags)
{
    if (type == 1) return (HANDLE)LoadIcon(inst, name);
    if (type == 2) return (HANDLE)LoadCursor(inst, name);
    return 0;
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

/* ---- DialogBox / CreateDialog ---- */
#define MAX_DLG 16
static struct { HWND h; DLGPROC proc; int result, done, used, modeless; } dlg[MAX_DLG];

static int dlg_find(HWND h)
{
    int i;
    for (i = 0; i < MAX_DLG; i++) if (dlg[i].used && dlg[i].h == h) return i;
    return -1;
}
BOOL EndDialog(HWND h, int result)
{
    int i = dlg_find(h);
    if (i < 0) return FALSE;
    dlg[i].result = result;
    dlg[i].done = 1;
    if (dlg[i].modeless) DestroyWindow(h);
    else PostMessage(h, WM_NULL, 0, 0);          /* wake the modal loop */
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
        if (LOWORD(w) == IDOK || LOWORD(w) == IDCANCEL) {
            if (i >= 0 && dlg[i].modeless == 2) SendMessage(GetParent(h), WM_COMMAND, w, l);     /* a page: the sheet decides */
            else EndDialog(h, LOWORD(w));
        }
        return 0;
    case WM_CLOSE:
        EndDialog(h, IDCANCEL);
        return 0;
    case WM_DESTROY:
        if (i >= 0 && dlg[i].modeless) dlg[i].used = 0;
        break;
    case WM_ERASEBKGND:
        break;
    }
    return DefWindowProc(h, msg, w, l);
}
static const DLGRES *dlg_res(LPCSTR name)
{
    const RESENTRY *e = find_res(2, res_id(name));
    return e ? (const DLGRES *)e->data : 0;
}
/* the controls of a dialog template as children of h; returns the first one that can take the focus */
static HWND dlg_controls(HWND h, const DLGRES *d)
{
    const DLGCTLRES *c;
    HWND first = 0;
    int k;
    for (k = 0, c = d->ctl; c->cls && k < d->nctl; c++, k++) {
        HWND ch = CreateWindow(c->cls, c->text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | (DWORD)c->style, c->x, c->y, c->cx, c->cy, h, (HMENU)(long)c->id, 0, 0);
        if (!first && ch && (c->style & 0x0F) != 7) first = ch;
    }
    return first;
}
/* build the dialog window and its controls from the resource, send WM_INITDIALOG; returns the slot or -1 */
static int dlg_make(const DLGRES *d, DLGPROC proc, int modeless)
{
    static int registered;
    WNDCLASS wc;
    RECT r;
    HWND h, first = 0;
    int slot;
    if (!d) return -1;
    for (slot = 0; slot < MAX_DLG && dlg[slot].used; slot++) ;
    if (slot == MAX_DLG) return -1;
    if (!registered) {
        wc.style = 0; wc.lpfnWndProc = dlg_proc; wc.cbClsExtra = wc.cbWndExtra = 0; wc.hInstance = 0; wc.hIcon = 0; wc.hCursor = 0;
        wc.hbrBackground = COLOR_BTNFACE + 1; wc.lpszMenuName = 0; wc.lpszClassName = "NeptuneDialog";
        RegisterClass(&wc);
        registered = 1;
    }
    DialogRect(&r, d->height, d->align);
    if ((d->exstyle & 1) && d->cx > 0) {                      /* a dialog laid out in dialog units keeps its own width, as far as the screen goes */
        int sw = GetSystemMetrics(SM_CXSCREEN), w = d->cx + 2 * GetSystemMetrics(SM_CXDLGFRAME);
        if (w > sw) w = sw;
        r.left = (sw - w) / 2; r.right = r.left + w;
    }
    h = CreateWindowEx(WS_EX_DLGMODALFRAME, "NeptuneDialog", d->caption, WS_POPUP | WS_CAPTION | WS_SYSMENU,
                       r.left, r.top, r.right - r.left, r.bottom - r.top, 0, 0, 0, 0);
    if (!h) return -1;
    dlg[slot].h = h; dlg[slot].proc = proc; dlg[slot].result = 0; dlg[slot].done = 0; dlg[slot].used = 1; dlg[slot].modeless = modeless;
    first = dlg_controls(h, d);
    if (proc && proc(h, WM_INITDIALOG, (WPARAM)first, 0) == 0 && first) { }
    else if (first && !(GetFocus() && GetParent(GetFocus()) == h)) SetFocus(first);     /* the program already focused a control of its own */
    return slot;
}
int DialogBox(HINSTANCE inst, LPCSTR name, HWND owner, DLGPROC proc)
{
    HWND h;
    MSG m;
    int slot, result;
    slot = dlg_make(dlg_res(name), proc, 0);
    if (slot < 0) return -1;
    h = dlg[slot].h;
    ShowWindow(h, SW_SHOWNORMAL);
    if (owner) EnableWindow(owner, FALSE);
    while (!dlg[slot].done && IsWindow(h) && GetMessage(&m, 0, 0, 0)) {
        TranslateMessage(&m);
        DispatchMessage(&m);
    }
    if (owner) EnableWindow(owner, TRUE);
    result = dlg[slot].result;
    if (IsWindow(h)) DestroyWindow(h);
    dlg[slot].used = 0;
    return result;
}
/* a dialog template as a child window of `parent` at (x, y), for property sheet pages; WM_INITDIALOG gets `init` in lParam.
   *pw, *ph: its size.  IDOK / IDCANCEL inside a page go to the parent (the sheet). */
HWND CreatePageDialog(HINSTANCE inst, LPCSTR name, HWND parent, int x, int y, DLGPROC proc, LPARAM init, int *pw, int *ph)
{
    static int registered;
    const DLGRES *d = dlg_res(name);
    WNDCLASS wc;
    HWND h, first;
    int slot, w, hh;
    if (!d) return 0;
    for (slot = 0; slot < MAX_DLG && dlg[slot].used; slot++) ;
    if (slot == MAX_DLG) return 0;
    if (!registered) {
        wc.style = 0; wc.lpfnWndProc = dlg_proc; wc.cbClsExtra = wc.cbWndExtra = 0; wc.hInstance = 0; wc.hIcon = 0; wc.hCursor = 0;
        wc.hbrBackground = COLOR_BTNFACE + 1; wc.lpszMenuName = 0; wc.lpszClassName = "NeptunePage";
        RegisterClass(&wc);
        registered = 1;
    }
    w = d->cx > 0 ? d->cx : 200; hh = d->cy > 26 ? d->cy - 26 : 100;
    h = CreateWindow("NeptunePage", "", WS_CHILD, x, y, w, hh, parent, (HMENU)0, 0, 0);
    if (!h) return 0;
    dlg[slot].h = h; dlg[slot].proc = proc; dlg[slot].result = 0; dlg[slot].done = 0; dlg[slot].used = 1; dlg[slot].modeless = 2;
    first = dlg_controls(h, d);
    if (proc) proc(h, WM_INITDIALOG, (WPARAM)first, init);
    if (pw) *pw = w;
    if (ph) *ph = hh;
    return h;
}
/* a modeless dialog: returned at once, shown, and driven by the caller's message loop; EndDialog destroys it */
HWND CreateDialog(HINSTANCE inst, LPCSTR name, HWND owner, DLGPROC proc)
{
    int slot = dlg_make(dlg_res(name), proc, 1);
    if (slot < 0) return 0;
    ShowWindow(dlg[slot].h, SW_SHOWNORMAL);
    return dlg[slot].h;
}
HWND CreateDialogIndirect(HINSTANCE inst, LPCDLGTEMPLATE t, HWND owner, DLGPROC proc)
{
    int slot = dlg_make((const DLGRES *)t, proc, 1);
    if (slot < 0) return 0;
    ShowWindow(dlg[slot].h, SW_SHOWNORMAL);
    return dlg[slot].h;
}
int DialogBoxIndirect(HINSTANCE inst, LPCDLGTEMPLATE t, HWND owner, DLGPROC proc)
{
    HWND h;
    MSG m;
    int slot, result;
    slot = dlg_make((const DLGRES *)t, proc, 0);
    if (slot < 0) return -1;
    h = dlg[slot].h;
    ShowWindow(h, SW_SHOWNORMAL);
    if (owner) EnableWindow(owner, FALSE);
    while (!dlg[slot].done && IsWindow(h) && GetMessage(&m, 0, 0, 0)) { TranslateMessage(&m); DispatchMessage(&m); }
    if (owner) EnableWindow(owner, TRUE);
    result = dlg[slot].result;
    if (IsWindow(h)) DestroyWindow(h);
    dlg[slot].used = 0;
    return result;
}
/* resources by type and id: FindResource/LoadResource/LockResource hand out the compiled tables themselves */
HRSRC FindResource(HINSTANCE inst, LPCSTR name, LPCSTR type)
{
    return (HRSRC)(long)find_res((int)(long)type, res_id(name));
}
HGLOBAL LoadResource(HINSTANCE inst, HRSRC r) { return r ? (HGLOBAL)(long)((const RESENTRY *)(long)r)->data : 0; }
LPVOID LockResource(HGLOBAL h) { return (LPVOID)(long)h; }
BOOL FreeResource(HGLOBAL h) { return FALSE; }
DWORD SizeofResource(HINSTANCE inst, HRSRC r)
{
    const RESENTRY *e = (const RESENTRY *)(long)r;
    if (!e) return 0;
    return e->type == 2 ? sizeof(DLGRES) : e->type == 1 ? sizeof(MENUITEMRES) : 0;
}
/* keys for a dialog are delivered to its controls by the window system, so nothing is left to do here */
BOOL IsDialogMessage(HWND dlgwnd, MSG *m) { return FALSE; }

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

/* ---- SVF: small vector icons (VEC1/VEC2 streams; big-endian int16 coordinates, RGB555 colours; see tools/svf.py).
 * Integer only.  SVFDraw scales the stream's view box (32x32 unless it says otherwise) into the w x h rectangle. ---- */
static unsigned svf_w(const unsigned char *p) { return ((unsigned)p[0] << 8) | p[1]; }
static int svf_s(const unsigned char *p) { return (int)(short)svf_w(p); }
static COLORREF svf_c(unsigned c) { return (((c >> 10) & 31) * 255 / 31) | ((((c >> 5) & 31) * 255 / 31) << 8) | (((c & 31) * 255 / 31) << 16); }
static void svf_line(HDC dc, int x0, int y0, int x1, int y1, COLORREF c)
{
    HPEN pen = CreatePen(PS_SOLID, 1, c), old = (HPEN)SelectObject(dc, pen);
    MoveToEx(dc, x0, y0, 0); LineTo(dc, x1, y1); SetPixel(dc, x1, y1, c);
    SelectObject(dc, old); DeleteObject(pen);
}
static void svf_thick(HDC dc, int x0, int y0, int x1, int y1, int wd, COLORREF c)
{
    int i, dx = x1 - x0, dy = y1 - y0, begin = -((wd - 1) / 2);
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    for (i = 0; i < wd; i++) {
        int off = begin + i;
        if (dx >= dy) svf_line(dc, x0, y0 + off, x1, y1 + off, c); else svf_line(dc, x0 + off, y0, x1 + off, y1, c);
    }
}
static void svf_fill(HDC dc, int l, int t, int r, int b, COLORREF c)
{
    RECT q; HBRUSH br = CreateSolidBrush(c);
    q.left = l; q.top = t; q.right = r; q.bottom = b;
    FillRect(dc, &q, br); DeleteObject(br);
}
static void svf_oval(HDC dc, int cx, int cy, int rx, int ry, COLORREF c, int outline)
{
    HBRUSH nb = (HBRUSH)GetStockObject(NULL_BRUSH), ob;
    HPEN pen = CreatePen(PS_SOLID, 1, c), op;
    HBRUSH sb = outline ? 0 : CreateSolidBrush(c);
    ob = (HBRUSH)SelectObject(dc, outline ? nb : sb);
    op = (HPEN)SelectObject(dc, pen);
    Ellipse(dc, cx - rx, cy - ry, cx + rx + 1, cy + ry + 1);
    SelectObject(dc, op); SelectObject(dc, ob);
    DeleteObject(pen);
    if (sb) DeleteObject(sb);
}
static const short svf_cos[32] = {1024,1004,946,851,724,569,392,200,0,-200,-392,-569,-724,-851,-946,-1004,-1024,-1004,-946,-851,-724,-569,-392,-200,0,200,392,569,724,851,946,1004};
static const short svf_sin[32] = {0,200,392,569,724,851,946,1004,1024,1004,946,851,724,569,392,200,0,-200,-392,-569,-724,-851,-946,-1004,-1024,-1004,-946,-851,-724,-569,-392,-200};

int SVFValidate(const void *data, unsigned length)
{
    const unsigned char *b = (const unsigned char *)data;
    unsigned p = 4, cmds = 0, op, need;
    if (!b || length < 5 || length > 4096 || b[0] != 'V' || b[1] != 'E' || b[2] != 'C' || (b[3] != '1' && b[3] != '2')) return 0;
    while (p < length && ++cmds <= 512) {
        op = b[p++];
        if (!op) return 1;
        if (op == 1 || op == 0x60) need = 4;
        else if (op == 0x10 || op == 0x21 || op == 0x30) need = 8;
        else if (op == 0x11 || op == 0x22 || op == 0x31) need = 9;
        else if (op == 0x20) need = 6;
        else if (op == 0x40) { if (p >= length || b[p] < 3) return 0; need = 1u + 4u * b[p]; }
        else if (op == 0x55) { if (p >= length) return 0; need = 1u + b[p]; }
        else if (op == 0x50) { if (length - p < 5) return 0; need = 5u + b[p + 4]; }
        else return 0;
        if (need > length - p) return 0;
        p += need;
    }
    return 0;
}
int SVFDraw(HDC dc, const void *data, unsigned length, int x, int y, int w, int h)
{
    const unsigned char *b = (const unsigned char *)data;
    unsigned p = 4, fill = 0xFFFF, stroke = 0xFFFF, op;
    int vw = 32, vh = 32;
    if (!SVFValidate(data, length) || w < 1 || h < 1) return 0;
#define CX(v) (x + ((v) * w) / vw)
#define CY(v) (y + ((v) * h) / vh)
    while (p < length) {
        int a, c, d, e;
        op = b[p++];
        if (!op) return 1;
        if (op == 1) { fill = svf_w(b + p); stroke = svf_w(b + p + 2); p += 4; continue; }
        if (op == 0x60) { vw = (int)svf_w(b + p); vh = (int)svf_w(b + p + 2); p += 4; continue; }
        if (op == 0x55) { p += 1u + b[p]; continue; }
        if (op == 0x50) {
            char s[256]; unsigned n = b[p + 4], i;
            for (i = 0; i < n; i++) s[i] = (char)b[p + 5 + i];
            if (stroke != 0xFFFF) { SetBkMode(dc, TRANSPARENT); SetTextColor(dc, svf_c(stroke)); TextOut(dc, CX(svf_s(b + p)), CY(svf_s(b + p + 2)), s, (int)n); }
            p += 5 + n; continue;
        }
        if (op == 0x40) {
            unsigned n = b[p++], i, j;
            POINT pt[255];
            for (i = 0; i < n; i++) { pt[i].x = CX(svf_s(b + p)); pt[i].y = CY(svf_s(b + p + 2)); p += 4; }
            if (fill != 0xFFFF) {
                HBRUSH br = CreateSolidBrush(svf_c(fill)), ob = (HBRUSH)SelectObject(dc, br), op2 = (HPEN)SelectObject(dc, GetStockObject(NULL_PEN));
                Polygon(dc, pt, (int)n);
                SelectObject(dc, op2); SelectObject(dc, ob); DeleteObject(br);
            }
            if (stroke != 0xFFFF) for (i = 0, j = n - 1; i < n; j = i++) svf_line(dc, pt[j].x, pt[j].y, pt[i].x, pt[i].y, svf_c(stroke));
            continue;
        }
        a = svf_s(b + p); c = svf_s(b + p + 2); d = svf_s(b + p + 4); e = op != 0x20 ? svf_s(b + p + 6) : 0;
        if (op == 0x31) {
            int wd = (int)b[p + 8] * w / vw; if (wd < 1) wd = 1; if (wd > 8) wd = 8;
            if (stroke != 0xFFFF) svf_thick(dc, CX(a), CY(c), CX(d), CY(e), wd, svf_c(stroke));
            p += 9; continue;
        }
        if (op == 0x22) {
            unsigned st = b[p + 6], cnt = b[p + 7], i;
            int wd = (int)b[p + 8] * w / vw, ox, oy;
            if (wd < 1) wd = 1; if (wd > 8) wd = 8;
            if (stroke != 0xFFFF && cnt && st < 32 && cnt <= 32) {
                ox = CX(a + (d * svf_cos[st]) / 1024); oy = CY(c + (d * svf_sin[st]) / 1024);
                for (i = 1; i <= cnt; i++) {
                    unsigned k = (st + i) & 31u;
                    int nx = CX(a + (d * svf_cos[k]) / 1024), ny = CY(c + (d * svf_sin[k]) / 1024);
                    svf_thick(dc, ox, oy, nx, ny, wd, svf_c(stroke)); ox = nx; oy = ny;
                }
            }
            p += 9; continue;
        }
        if (op == 0x30) { if (stroke != 0xFFFF) svf_line(dc, CX(a), CY(c), CX(d), CY(e), svf_c(stroke)); p += 8; continue; }
        if (op == 0x20 || op == 0x21) {
            int cx, cy, rx, ry;
            if (op == 0x20) { cx = CX(a); cy = CY(c); rx = d * w / vw; ry = d * h / vh; p += 6; }
            else { cx = (CX(a) + CX(d)) >> 1; cy = (CY(c) + CY(e)) >> 1; rx = ((d - a) * w) / (2 * vw); ry = ((e - c) * h) / (2 * vh); p += 8; }
            if (fill != 0xFFFF) svf_oval(dc, cx, cy, rx, ry, svf_c(fill), 0);
            if (stroke != 0xFFFF) svf_oval(dc, cx, cy, rx, ry, svf_c(stroke), 1);
            continue;
        }
        {   /* 0x10 / 0x11: a rectangle, with a border width in the second form */
            int l = CX(a), t = CY(c), rr = CX(d), bb = CY(e), bw = op == 0x11 ? (int)b[p + 8] : 1;
            if (fill != 0xFFFF) svf_fill(dc, l, t, rr, bb, svf_c(fill));
            if (stroke != 0xFFFF) {
                bw = bw * w / vw; if (bw < 1) bw = 1; if (bw > 16) bw = 16;
                svf_fill(dc, l, t, rr, t + bw, svf_c(stroke)); svf_fill(dc, l, bb - bw, rr, bb, svf_c(stroke));
                svf_fill(dc, l, t, l + bw, bb, svf_c(stroke)); svf_fill(dc, rr - bw, t, rr, bb, svf_c(stroke));
            }
            p += op == 0x11 ? 9 : 8;
        }
    }
#undef CX
#undef CY
    return 0;
}
