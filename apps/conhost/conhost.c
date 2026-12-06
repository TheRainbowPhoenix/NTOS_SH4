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
static int cols, rows, shell, ended, seen, blink = 1, pendingVk;
static unsigned version, nextCheck;
static struct { CONSOLE_HOST_VIEW view; unsigned short cells[MAXCELLS]; } snap;
static const COLORREF dos[16] = {
    0x000000, 0x800000, 0x008000, 0x808000, 0x000080, 0x800080, 0x008080, 0xC0C0C0,
    0x808080, 0xFF0000, 0x00FF00, 0xFFFF00, 0x0000FF, 0xFF00FF, 0x00FFFF, 0xFFFFFF };   /* COLORREF is 0xBBGGRR */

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
    const unsigned short *row = snap.cells + y * cols;
    char text[104];
    int dx[104], i;
    for (i = 0; i < 104; i++) dx[i] = CW;
    while (x < cols) {
        int a = row[x] >> 8, n = 0;
        while (x + n < cols && (row[x + n] >> 8) == a) { text[n] = (char)(row[x + n] & 0xFF); if (!text[n]) text[n] = ' '; n++; }
        {   /* the cell background is painted by the program: text output skips blanks, and a cell nobody paints keeps whatever
             * was on the screen before (the desktop, another window) */
            static HBRUSH bg[16];
            RECT cell;
            int b = (a >> 4) & 15;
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
    if (!ioctl(IOCTL_CONSOLE_HOST_GET, &last, 4, &snap, n)) return;
    if (snap.view.Clients > 0) seen = 1;
    if (snap.view.Changed) { version = snap.view.Version; InvalidateRect(hmain, 0, FALSE); }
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
        blink = !blink;
        poll();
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
            if (c.right > cols * CW) { e = c; e.left = cols * CW; FillRect(dc, &e, GetStockObject(BLACK_BRUSH)); }
            if (c.bottom > rows * CH) { e = c; e.top = rows * CH; e.right = cols * CW; FillRect(dc, &e, GetStockObject(BLACK_BRUSH)); }
        }
        paint_cursor(dc);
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
            z.Columns = nc; z.Rows = nr;
            if (ioctl(IOCTL_CONSOLE_HOST_RESIZE, &z, sizeof z, 0, 0)) { cols = nc; rows = nr; version = 0; poll(); }
        }
        InvalidateRect(h, 0, TRUE);
        return 0;
    }
    case WM_KEYDOWN:
        if (ended) { DestroyWindow(h); return 0; }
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
    case WM_LBUTTONDOWN:
        if (ended) DestroyWindow(h);
        return 0;
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case IDM_BREAK: ioctl(IOCTL_CONSOLE_HOST_BREAK, 0, 0, 0, 0); key(3); break;
        case IDM_CLOSE: DestroyWindow(h); break;
        case IDM_SWAP: TileCommand(TILE_SWAP); break;
        case IDM_RESIZE: TileCommand(TILE_RESIZE); break;
        case IDM_KEYBD: TileCommand(TILE_KEYBOARD); break;
        case IDM_ABOUT: MessageBox(h, "Neptune console window 0.3.2", "Console", MB_OK); break;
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
    hmain = CreateWindow("NeptuneConsole", title, WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, 0, LoadMenu(inst, MAKEINTRESOURCE(IDR_MAIN)), inst, 0);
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
    SetTimer(hmain, 1, 100, 0);
    while (GetMessage(&m, 0, 0, 0)) { TranslateMessage(&m); DispatchMessage(&m); }
    return (int)m.wParam;
}
