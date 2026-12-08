/* conhost: the console window of Neptune (the "cmd.exe window" of Windows XP, or MSDOS.EXE of Windows 3.1).
 *
 * A console program has no window of its own.  conhost asks condrv for a virtual console (an in-memory grid of
 * character cells), starts the program as its child, and from then on everything that program - and whatever it
 * starts - writes to or reads from the console goes to that grid instead of the screen.  conhost draws the grid in a
 * window and turns key presses into console input.
 *
 *   CONHOST             runs the command interpreter (the "Command Prompt" of the Program Manager)
 *   CONHOST prog args   runs a console program (the Program Manager and TC32 start console programs this way)
 *
 * Closing the window ends the programs running in it.  A program that was started directly (not the shell) leaves
 * its last output on the screen and waits for a key. */
#include <windows.h>
#include "conhost.h"
#include "../../sdk/include/neptuneio.h"
#include <stdio.h>
#include <string.h>

void rc_init(void);
int NtOpenFile();
int NtDeviceIoControlFile();
int NtClose();
int spawnv(int mode, const char *path, char **argv);

#define CW 8
#define CH 12
#define MAXCELLS (100 * 60)

struct c_iosb { int status; int information; };
struct c_unicode { unsigned short length, maximum; unsigned short *buffer; };
struct c_attr { int length; int root; struct c_unicode *name; int flags; int security, quality; };
static int con;                                  /* \??\CONOUT$ */
static HWND hmain;
static int cols, rows, shell, ended, seen, blink = 1, pendingVk, blinkTick;
static unsigned version, nextCheck;
static struct { CONSOLE_HOST_VIEW view; unsigned short cells[MAXCELLS]; } snap;
#define HMAX 240                                 /* rows of scrollback */
#define HW 100
static unsigned short hist[HMAX][HW];
static unsigned short pcell[MAXCELLS];           /* the cells as last painted: only rows that differ are invalidated */
static int pcols, prows, pcx, pcy;
static int hn, hstart, prev_ok, scroll, sel_a = -1, sel_b = -1, selecting, scheme;
static const COLORREF dos0[16] = {
    0x000000, 0x800000, 0x008000, 0x808000, 0x000080, 0x800080, 0x008080, 0xC0C0C0,
    0x808080, 0xFF0000, 0x00FF00, 0xFFFF00, 0x0000FF, 0xFF00FF, 0x00FFFF, 0xFFFFFF };   /* COLORREF is 0xBBGGRR */

static COLORREF dos[16];
static HBRUSH bgb[16];
/* colour schemes: the default foreground (7) and background (0) are remapped; programs' own colours stay */
static const COLORREF sch_fg[5] = { 0xC0C0C0, 0x40FF40, 0x30B0FF, 0xFFFFFF, 0x000000 };
static const COLORREF sch_bg[5] = { 0x000000, 0x000000, 0x000000, 0x800000, 0xFFFFFF };
static void set_scheme(int n)
{
    int i;
    scheme = n;
    for (i = 0; i < 16; i++) { dos[i] = dos0[i]; if (bgb[i]) { DeleteObject(bgb[i]); bgb[i] = 0; } }
    dos[7] = sch_fg[n]; dos[0] = sch_bg[n];
}
static void blank_row(unsigned short *r) { int i; for (i = 0; i < HW; i++) r[i] = 0x0720; }
static const unsigned short *src_row(int y)
{
    int l = y - scroll;
    if (l >= 0) return snap.cells + l * cols;
    return hist[(hstart + hn + l) % HMAX];
}
static int row_blank(const unsigned short *r) { int i; for (i = 0; i < cols; i++) if ((r[i] & 0xFF) > ' ') return 0; return 1; }
/* the scroll-back lives in condrv; fetch the rows that scrolled off since last time */
static unsigned htotal;
static void fetch_history(unsigned scrolled)
{
    static unsigned buf[2 + 8 * HW / 2];
    int guard;
    for (guard = 0; htotal < scrolled && guard < 40; guard++) {
        unsigned from = htotal, i;
        if (!ioctl(IOCTL_CONSOLE_HOST_HISTORY, &from, 4, buf, sizeof buf)) return;
        if (buf[1] == 0) { htotal = scrolled; return; }
        if (buf[0] > htotal) htotal = buf[0];
        for (i = 0; i < buf[1]; i++) {
            unsigned short *d;
            if (hn < HMAX) d = hist[(hstart + hn++) % HMAX]; else { d = hist[hstart]; hstart = (hstart + 1) % HMAX; }
            memcpy(d, (unsigned short *)(buf + 2) + i * HW, HW * 2);
            if (scroll > 0 && scroll < hn) scroll++;
        }
        htotal += buf[1];
    }
}
static void scroll_bar(void)
{
    SCROLLINFO si;
    si.cbSize = sizeof si; si.fMask = SIF_ALL | SIF_DISABLENOSCROLL; si.nTrackPos = 0;
    si.nMin = 0; si.nMax = hn + rows - 1; si.nPage = (UINT)rows; si.nPos = hn - scroll;
    SetScrollInfo(hmain, SB_VERT, &si, TRUE);
}
static int sel_range(int *a, int *b)
{
    if (sel_a < 0 || sel_b < 0) return 0;
    *a = sel_a < sel_b ? sel_a : sel_b; *b = sel_a < sel_b ? sel_b : sel_a;
    return 1;
}
static void copy_selection(void)
{
    int a, b, y, x;
    static char text[100 * 60 * 2];
    int n = 0;
    if (!sel_range(&a, &b)) return;
    for (y = a / cols; y <= b / cols && y < rows; y++) {
        const unsigned short *r = src_row(y);
        int x0 = y == a / cols ? a % cols : 0, x1 = y == b / cols ? b % cols : cols - 1, last = x0 - 1;
        for (x = x0; x <= x1; x++) if ((r[x] & 0xFF) > ' ') last = x;
        for (x = x0; x <= last; x++) text[n++] = (char)((r[x] & 0xFF) ? (r[x] & 0xFF) : ' ');
        if (y < b / cols) { text[n++] = '\r'; text[n++] = '\n'; }
    }
    SetClipboardText(text, n);
}
static void key(unsigned k);
static void paste_text(void)
{
    char buf[400];
    int n = GetClipboardText(buf, sizeof buf), i;
    for (i = 0; i < n; i++) {
        if (buf[i] == '\r') continue;
        key(buf[i] == '\n' ? 10 : (unsigned char)buf[i]);
    }
}
static int open_console(void)
{
    struct c_attr oa; struct c_unicode name; struct c_iosb io;
    static unsigned short wide[16];
    const char *n = "\\??\\CONOUT$";
    int i;
    for (i = 0; n[i]; i++) wide[i] = n[i];
    name.length = name.maximum = i * 2; name.buffer = wide;
    oa.length = sizeof(oa); oa.root = 0; oa.name = &name; oa.flags = 0x40; oa.security = oa.quality = 0;
    return NtOpenFile(&con, 0xC0000000, &oa, &io, 0, 0) >= 0;
}
static int ioctl(unsigned code, void *in, int inlen, void *out, int outlen)
{
    struct c_iosb io;
    return NtDeviceIoControlFile(con, 0, 0, 0, &io, code, in, inlen, out, outlen) >= 0;
}
static void key(unsigned k) { ioctl(IOCTL_CONSOLE_HOST_KEY, &k, 4, 0, 0); }

static void paint_row(HDC dc, int y)
{
    int x = 0;
    const unsigned short *row = src_row(y);
    char text[104];
    int dx[104], i;
    for (i = 0; i < 104; i++) dx[i] = CW;
    while (x < cols) {
        int a = row[x] >> 8, n = 0;
        while (x + n < cols && (row[x + n] >> 8) == a) { text[n] = (char)(row[x + n] & 0xFF); if (!text[n]) text[n] = ' '; n++; }
        {   /* the cell background is painted by the program: text output skips blanks, and a cell nobody paints keeps whatever
             * was on the screen before (the desktop, another window) */
            RECT cell;
            int b = (a >> 4) & 15;
            HBRUSH *bg = bgb;
            if (!bg[b]) bg[b] = CreateSolidBrush(dos[b]);
            cell.left = x * CW; cell.right = (x + n) * CW; cell.top = y * CH; cell.bottom = (y + 1) * CH;
            FillRect(dc, &cell, bg[b]);
        }
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, dos[a & 15]);
        ExtTextOut(dc, x * CW, y * CH, 0, 0, text, n, dx);
        x += n;
    }
}
static void paint_cursor(HDC dc)
{
    RECT r;
    HBRUSH b;
    if (!snap.view.CursorVisible || !blink || ended || snap.view.CursorX >= cols || snap.view.CursorY >= rows) return;
    r.left = snap.view.CursorX * CW; r.right = r.left + CW; r.bottom = (snap.view.CursorY + 1) * CH; r.top = r.bottom - 2;
    b = CreateSolidBrush(0xC0C0C0);
    FillRect(dc, &r, b);
    DeleteObject(b);
}
static void poll(void)
{
    unsigned last = version;
    int n = (int)sizeof(CONSOLE_HOST_VIEW) + cols * rows * 2;
    if (prev_ok && pcols == cols && prows == rows) memcpy(pcell, snap.cells, cols * rows * 2);
    else prev_ok = 0;
    if (!ioctl(IOCTL_CONSOLE_HOST_GET, &last, 4, &snap, n)) return;
    if (snap.view.Clients > 0) seen = 1;
    if (snap.view.Scrolled > htotal) fetch_history(snap.view.Scrolled);
    if (snap.view.Changed) {
        version = snap.view.Version;
        scroll_bar();
        if (prev_ok && scroll == 0 && sel_a < 0) {
            int y;
            for (y = 0; y < rows; y++)
                if (memcmp(pcell + y * cols, snap.cells + y * cols, cols * 2)) {
                    RECT r; r.left = 0; r.right = cols * CW; r.top = y * CH; r.bottom = r.top + CH;
                    InvalidateRect(hmain, &r, FALSE);
                }
            if (pcy != snap.view.CursorY && pcy >= 0 && pcy < rows) {      /* the caret left its row */
                RECT r; r.left = 0; r.right = cols * CW; r.top = pcy * CH; r.bottom = r.top + CH;
                InvalidateRect(hmain, &r, FALSE);
            }
        } else InvalidateRect(hmain, 0, FALSE);
        pcx = snap.view.CursorX; pcy = snap.view.CursorY;
        prev_ok = 1; pcols = cols; prows = rows;
    }
    if (seen && snap.view.Clients == 0 && !ended) {
        if (shell) { DestroyWindow(hmain); return; }
        ended = 1;
        SetWindowText(hmain, "Finished - press a key");
        InvalidateRect(hmain, 0, FALSE);
    }
}
static unsigned code_of(unsigned vk)
{
    switch (vk) {
    case VK_LEFT: return NKEY_LEFT;     case VK_RIGHT: return NKEY_RIGHT;
    case VK_UP: return NKEY_UP;         case VK_DOWN: return NKEY_DOWN;
    case VK_HOME: return NKEY_HOME;     case VK_END: return NKEY_END;
    case VK_DELETE: return NKEY_DELETE; case VK_PRIOR: return NKEY_PGUP;
    case VK_NEXT: return NKEY_PGDN;
    }
    if (vk >= VK_F1 && vk <= VK_F10) return NKEY_F1 + (vk - VK_F1);
    return 0;
}
static LRESULT FAR PASCAL ConProc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_TIMER:
        poll();                                         /* every 100 ms; the caret changes every fifth time */
        if (++blinkTick < 5) return 0;
        blinkTick = 0;
        blink = !blink;
        if (snap.view.CursorVisible) { RECT r; r.left = snap.view.CursorX * CW; r.right = r.left + CW; r.top = snap.view.CursorY * CH; r.bottom = r.top + CH; InvalidateRect(h, &r, FALSE); }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        int y;
        HDC dc = BeginPaint(h, &ps);
        SetBkMode(dc, OPAQUE);
        SelectObject(dc, GetStockObject(ANSI_FIXED_FONT));      /* the 8 x 12 cell font: the default (System) font is taller than a row */
        for (y = 0; y < rows; y++) if (y * CH < ps.rcPaint.bottom && (y + 1) * CH > ps.rcPaint.top) paint_row(dc, y);
        {   /* the client area beyond the character grid (the window can be larger than the console it was made for) */
            RECT c, e;
            GetClientRect(h, &c);
            if (c.right > cols * CW) { e = c; e.left = cols * CW; FillRect(dc, &e, bgb[0] ? bgb[0] : GetStockObject(BLACK_BRUSH)); }
            if (c.bottom > rows * CH) { e = c; e.top = rows * CH; e.right = cols * CW; FillRect(dc, &e, bgb[0] ? bgb[0] : GetStockObject(BLACK_BRUSH)); }
        }
        if (scroll == 0) paint_cursor(dc);
        {   /* the marked text, inverted */
            int a, b, y;
            if (sel_range(&a, &b))
                for (y = a / cols; y <= b / cols && y < rows; y++) {
                    int x0 = y == a / cols ? a % cols : 0, x1 = y == b / cols ? b % cols : cols - 1;
                    PatBlt(dc, x0 * CW, y * CH, (x1 - x0 + 1) * CW, CH, DSTINVERT);
                }
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_SIZE: {                     /* tiling or dragging the frame: the character grid follows the window */
        RECT c;
        int nc, nr;
        if (!cols) return 0;            /* not created yet */
        GetClientRect(h, &c);
        nc = c.right / CW; nr = c.bottom / CH;
        if (nc < 20) nc = 20;
        if (nc > 100) nc = 100;
        if (nr < 6) nr = 6;
        if (nr > 60) nr = 60;
        while (nc * nr > MAXCELLS) nr--;
        if (nc != cols || nr != rows) {
            CONSOLE_HOST_SIZE z;
            prev_ok = 0; scroll = 0; sel_a = sel_b = -1;
            z.Columns = nc; z.Rows = nr;
            if (ioctl(IOCTL_CONSOLE_HOST_RESIZE, &z, sizeof z, 0, 0)) { cols = nc; rows = nr; version = 0; poll(); }
        }
        InvalidateRect(h, 0, TRUE);
        return 0;
    }
    case WM_KEYDOWN:
        if (ended) { DestroyWindow(h); return 0; }
        if (scroll && (w == VK_PRIOR || w == VK_NEXT) && 0) return 0;
        if (scroll) { scroll = 0; scroll_bar(); InvalidateRect(h, 0, FALSE); }
        if (sel_a >= 0) { sel_a = sel_b = -1; InvalidateRect(h, 0, FALSE); }
        if (code_of((unsigned)w)) key(code_of((unsigned)w));
        else if ((w >= 'A' && w <= 'Z') || w == VK_BACK || w == VK_TAB || w == VK_RETURN || w == VK_ESCAPE) pendingVk = (int)w;
        return 0;
    case WM_CHAR:
        if (ended) return 0;
        pendingVk = 0;
        key(w == 13 ? 10 : (unsigned)w);
        return 0;
    case WM_KEYUP:
        if (pendingVk && !ended) {           /* a key that made no character: Ctrl+letter (win32k posts none) */
            if (pendingVk >= 'A' && pendingVk <= 'Z') {
                unsigned c = (unsigned)(pendingVk - 'A' + 1);
                if (c == 3) ioctl(IOCTL_CONSOLE_HOST_BREAK, 0, 0, 0, 0);
                key(c);
            }
            pendingVk = 0;
        }
        return 0;
    case WM_VSCROLL: {
        int code = LOWORD(w), top = hn - scroll;
        if (code == SB_LINEUP) top--; else if (code == SB_LINEDOWN) top++;
        else if (code == SB_PAGEUP) top -= rows - 1; else if (code == SB_PAGEDOWN) top += rows - 1;
        else if (code == SB_THUMBTRACK || code == SB_THUMBPOSITION) top = (int)((unsigned)w >> 16);
        if (top < 0) top = 0;
        if (top > hn) top = hn;
        scroll = hn - top;
        sel_a = sel_b = -1;
        scroll_bar();
        InvalidateRect(h, 0, FALSE);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int x = (short)LOWORD(l) / CW, y = (short)HIWORD(l) / CH;
        if (ended) { DestroyWindow(h); return 0; }
        if (x >= cols) x = cols - 1;
        if (y >= rows) y = rows - 1;
        sel_a = sel_b = y * cols + x; selecting = 1;
        SetCapture(h);
        InvalidateRect(h, 0, FALSE);
        return 0;
    }
    case WM_MOUSEMOVE:
        if (selecting && !(w & MK_LBUTTON)) { selecting = 0; ReleaseCapture(); }
        if (selecting) {
            int x = (short)LOWORD(l) / CW, y = (short)HIWORD(l) / CH, nb;
            if (x < 0) x = 0;
            if (y < 0) y = 0;
            if (x >= cols) x = cols - 1;
            if (y >= rows) y = rows - 1;
            nb = y * cols + x;
            if (nb != sel_b) { sel_b = nb; InvalidateRect(h, 0, FALSE); }
        }
        return 0;
    case WM_LBUTTONUP:
        if (selecting) { selecting = 0; ReleaseCapture(); if (sel_a == sel_b) { sel_a = sel_b = -1; InvalidateRect(h, 0, FALSE); } }
        return 0;
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case IDM_BREAK: ioctl(IOCTL_CONSOLE_HOST_BREAK, 0, 0, 0, 0); key(3); break;
        case IDM_CLOSE: DestroyWindow(h); break;
        case IDM_COPY: copy_selection(); sel_a = sel_b = -1; InvalidateRect(h, 0, FALSE); break;
        case IDM_PASTE: paste_text(); break;
        case IDM_SELALL: sel_a = 0; sel_b = cols * rows - 1; InvalidateRect(h, 0, FALSE); break;
        case IDM_BOTTOM: scroll = 0; scroll_bar(); InvalidateRect(h, 0, FALSE); break;
        case IDM_CLEARHIST: hn = hstart = 0; scroll = 0; scroll_bar(); InvalidateRect(h, 0, FALSE); break;
        case IDM_SCHEME: case IDM_SCHEME + 1: case IDM_SCHEME + 2: case IDM_SCHEME + 3: case IDM_SCHEME + 4:
            set_scheme(LOWORD(w) - IDM_SCHEME); InvalidateRect(h, 0, TRUE); break;
        case IDM_SWAP: TileCommand(TILE_SWAP); break;
        case IDM_RESIZE: TileCommand(TILE_RESIZE); break;
        case IDM_KEYBD: TileCommand(TILE_KEYBOARD); break;
        case IDM_ABOUT: MessageBox(h, "Neptune console window 0.3.4", "Console", MB_OK); break;
        }
        return 0;
    case WM_DESTROY:
        KillTimer(h, 1);
        ioctl(IOCTL_CONSOLE_HOST_CLOSE, 0, 0, 0, 0);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(h, msg, w, l);
}

int WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    WNDCLASS wc;
    MSG m;
    RECT r;
    CONSOLE_HOST_SIZE size;
    char *argv[16], line[130], *p;
    int argc = 0;
    const char *program, *title;
    rc_init();
    set_scheme(0);
    while (cmd && (*cmd == ' ' || *cmd == '\t')) cmd++;
    strncpy(line, cmd ? cmd : "", sizeof line - 1); line[sizeof line - 1] = 0;
    p = line;
    /* the command line is the program and its arguments */
    while (*p) {
        while (*p == ' ') p++;
        if (!*p || argc >= 15) break;
        argv[argc++] = p;
        while (*p && *p != ' ') p++;
        if (*p) *p++ = 0;
    }
    shell = argc == 0;
    if (argc) {                                   /* "conhost cmd.exe" is the Command Prompt too */
        const char *b = argv[0] + strlen(argv[0]);
        while (b > argv[0] && b[-1] != '\\' && b[-1] != '/') b--;
        if (!stricmp(b, "cmd.exe") || !stricmp(b, "cmd")) shell = 1;
    }
    program = shell ? "\\Windows\\System32\\cmd.exe" : argv[0];
    title = shell ? "Command Prompt" : argv[0];
    if (shell) { argv[0] = (char *)program; argc = 1; }
    argv[argc] = 0;
    if (!open_console()) return 1;
    wc.style = 0; wc.lpfnWndProc = ConProc; wc.cbClsExtra = wc.cbWndExtra = 0; wc.hInstance = inst;
    wc.hIcon = 0; wc.hCursor = 0; wc.hbrBackground = GetStockObject(BLACK_BRUSH); wc.lpszMenuName = 0; wc.lpszClassName = "NeptuneConsole";
    RegisterClass(&wc);
    hmain = CreateWindow("NeptuneConsole", title, WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_VSCROLL, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, 0, LoadMenu(inst, MAKEINTRESOURCE(IDR_MAIN)), inst, 0);
    if (!hmain) return 1;
    GetClientRect(hmain, &r);
    cols = r.right / CW; rows = r.bottom / CH;
    if (cols < 20) cols = 20;
    if (cols > 100) cols = 100;
    if (rows < 6) rows = 6;
    if (rows > 60) rows = 60;
    while (cols * rows > MAXCELLS) rows--;
    size.Columns = cols; size.Rows = rows;
    if (!ioctl(IOCTL_CONSOLE_HOST_CREATE, &size, sizeof size, 0, 0)) { MessageBox(hmain, "No console available", "Console", MB_OK); return 1; }
    ShowWindow(hmain, show);
    UpdateWindow(hmain);
    if (spawnv(1, program, argv) < 0) {
        MessageBox(hmain, "Cannot start the program", title, MB_OK);
        DestroyWindow(hmain);
    }
    scroll_bar();
    SetTimer(hmain, 1, 100, 0);
    while (GetMessage(&m, 0, 0, 0)) { TranslateMessage(&m); DispatchMessage(&m); }
    return (int)m.wParam;
}
