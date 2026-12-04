/* osk32: the on-screen keyboard for graphical programs, a process of its own.  It is the ClassPad layout
 * (a row of Esc / Tab / Ctrl / Home / End / arrows, the letters, Shift, 123, Space, OK), drawn as one
 * non-activating window so the program being typed into keeps the focus; keys go to it through PostKey.
 * While it is up it reserves the bottom of the screen, and the tiled windows shrink above it.
 *   start osk32            toggles nothing: a second copy simply sits on top; closing it gives the space back. */
#include <windows.h>

#define NROW 5
#define MAXK 12
typedef struct { const char *label; int vk, ch, w; } Key;      /* w: relative width; vk -1 = shift, -2 = page, -3 = ctrl */

static const Key page_abc[NROW][MAXK] = {
    { { "Esc", VK_ESCAPE, 27, 2 }, { "Tab", VK_TAB, 9, 2 }, { "Ctrl", -3, 0, 2 }, { "Home", VK_HOME, 0, 2 }, { "End", VK_END, 0, 2 }, { "<", VK_LEFT, 0, 1 }, { ">", VK_RIGHT, 0, 1 } },
    { { "q", 'Q', 'q', 2 }, { "w", 'W', 'w', 2 }, { "e", 'E', 'e', 2 }, { "r", 'R', 'r', 2 }, { "t", 'T', 't', 2 }, { "y", 'Y', 'y', 2 }, { "u", 'U', 'u', 2 }, { "i", 'I', 'i', 2 }, { "o", 'O', 'o', 2 }, { "p", 'P', 'p', 2 } },
    { { "a", 'A', 'a', 2 }, { "s", 'S', 's', 2 }, { "d", 'D', 'd', 2 }, { "f", 'F', 'f', 2 }, { "g", 'G', 'g', 2 }, { "h", 'H', 'h', 2 }, { "j", 'J', 'j', 2 }, { "k", 'K', 'k', 2 }, { "l", 'L', 'l', 2 } },
    { { "^", -1, 0, 3 }, { "z", 'Z', 'z', 2 }, { "x", 'X', 'x', 2 }, { "c", 'C', 'c', 2 }, { "v", 'V', 'v', 2 }, { "b", 'B', 'b', 2 }, { "n", 'N', 'n', 2 }, { "m", 'M', 'm', 2 }, { "<-", VK_BACK, 8, 3 } },
    { { "123", -2, 0, 3 }, { ",", 0xBC, ',', 2 }, { "space", VK_SPACE, ' ', 8 }, { ".", 0xBE, '.', 2 }, { "ok", VK_RETURN, '\r', 3 } },
};
static const Key page_sym[NROW][MAXK] = {
    { { "Esc", VK_ESCAPE, 27, 2 }, { "Tab", VK_TAB, 9, 2 }, { "Ctrl", -3, 0, 2 }, { "Home", VK_HOME, 0, 2 }, { "End", VK_END, 0, 2 }, { "<", VK_LEFT, 0, 1 }, { ">", VK_RIGHT, 0, 1 } },
    { { "1", '1', '1', 2 }, { "2", '2', '2', 2 }, { "3", '3', '3', 2 }, { "4", '4', '4', 2 }, { "5", '5', '5', 2 }, { "6", '6', '6', 2 }, { "7", '7', '7', 2 }, { "8", '8', '8', 2 }, { "9", '9', '9', 2 }, { "0", '0', '0', 2 } },
    { { "(", 0, '(', 2 }, { ")", 0, ')', 2 }, { "{", 0, '{', 2 }, { "}", 0, '}', 2 }, { "[", 0, '[', 2 }, { "]", 0, ']', 2 }, { ";", 0, ';', 2 }, { ":", 0, ':', 2 }, { "\"", 0, '"', 2 } },
    { { "^", -1, 0, 3 }, { "+", 0, '+', 2 }, { "-", 0, '-', 2 }, { "*", 0, '*', 2 }, { "/", 0, '/', 2 }, { "=", 0, '=', 2 }, { "#", 0, '#', 2 }, { "&", 0, '&', 2 }, { "<-", VK_BACK, 8, 3 } },
    { { "abc", -2, 0, 3 }, { "<", 0, '<', 2 }, { "space", VK_SPACE, ' ', 8 }, { ">", 0, '>', 2 }, { "ok", VK_RETURN, '\r', 3 } },
};

static int page, shift, ctrl;
static int kx[NROW][MAXK + 1], ky[NROW + 1];       /* key edges, computed at paint time from the window size */
static int pressed_r = -1, pressed_c = -1, width, height;

static const Key *keyat(int r, int c) { return page ? &page_sym[r][c] : &page_abc[r][c]; }
static int count(int r) { int n = 0; while (n < MAXK && keyat(r, n)->label) n++; return n; }

static void layout(int W, int H)
{
    int r, c, tot, x, rows = NROW;
    width = W; height = H;
    for (r = 0; r <= rows; r++) ky[r] = r * H / rows;
    for (r = 0; r < rows; r++) {
        int n = count(r);
        tot = 0;
        for (c = 0; c < n; c++) tot += keyat(r, c)->w;
        x = 0;
        for (c = 0; c < n; c++) { kx[r][c] = x * W / tot; x += keyat(r, c)->w; }
        kx[r][n] = W;
    }
}
static void key_rect(int r, int c, RECT *k)
{
    k->left = kx[r][c]; k->right = kx[r][c + 1]; k->top = ky[r]; k->bottom = ky[r + 1];
}
static void bevel(HDC dc, const RECT *k, int down)
{
    HBRUSH face = CreateSolidBrush(GetSysColor(COLOR_BTNFACE)), hi = CreateSolidBrush(down ? GetSysColor(COLOR_BTNSHADOW) : GetSysColor(COLOR_WINDOW));
    HBRUSH lo = CreateSolidBrush(down ? GetSysColor(COLOR_WINDOW) : GetSysColor(COLOR_BTNSHADOW)), fr = CreateSolidBrush(GetSysColor(COLOR_WINDOWFRAME));
    RECT r = *k, t;
    FillRect(dc, &r, face);
    t = r; t.right = t.left + 1; FillRect(dc, &t, hi);                     /* the NT 3.5 two-line bevel */
    t = r; t.bottom = t.top + 1; FillRect(dc, &t, hi);
    t = r; t.left = t.right - 1; FillRect(dc, &t, lo);
    t = r; t.top = t.bottom - 1; FillRect(dc, &t, lo);
    FrameRect(dc, &r, fr);
    DeleteObject(face); DeleteObject(hi); DeleteObject(lo); DeleteObject(fr);
}
static void draw_key(HDC dc, int r, int c)
{
    const Key *k = keyat(r, c);
    RECT kr, tr;
    char lab[8];
    int down = r == pressed_r && c == pressed_c;
    key_rect(r, c, &kr);
    InflateRect(&kr, 0, 0);
    kr.right -= 0; kr.bottom -= 0;
    bevel(dc, &kr, down || (k->vk == -1 && shift) || (k->vk == -3 && ctrl));
    strcpy(lab, k->label);
    if (shift && lab[0] >= 'a' && lab[0] <= 'z' && lab[1] == 0) lab[0] -= 32;
    tr = kr;
    if (down) OffsetRect(&tr, 1, 1);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(COLOR_BTNTEXT));
    DrawText(dc, lab, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
}
static void invalidate_key(HWND h, int r, int c)
{
    RECT kr;
    key_rect(r, c, &kr);
    InvalidateRect(h, &kr, FALSE);                  /* just the one key: partial repaint */
}
static int hit(int x, int y, int *rr, int *cc)
{
    int r, c;
    for (r = 0; r < NROW; r++) {
        if (y < ky[r] || y >= ky[r + 1]) continue;
        for (c = 0; c < count(r); c++)
            if (x >= kx[r][c] && x < kx[r][c + 1]) { *rr = r; *cc = c; return 1; }
    }
    return 0;
}
static void press(HWND h, const Key *k)
{
    int ch = k->ch;
    if (k->vk == -1) { shift = !shift; InvalidateRect(h, 0, FALSE); return; }
    if (k->vk == -2) { page = !page; layout(width, height); InvalidateRect(h, 0, TRUE); return; }
    if (k->vk == -3) { ctrl = !ctrl; InvalidateRect(h, 0, FALSE); return; }
    if (shift && ch >= 'a' && ch <= 'z') ch -= 32;
    if (ctrl && ch >= 'a' && ch <= 'z') ch -= 96;                          /* Ctrl+letter is a control code */
    if (ctrl && ch >= 'A' && ch <= 'Z') ch -= 64;
    PostKey((UINT)k->vk, (UINT)ch);
    if (shift || ctrl) { shift = ctrl = 0; InvalidateRect(h, 0, FALSE); }   /* one-shot, like a phone */
}

static LRESULT FAR PASCAL OskProc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_SIZE: {
        RECT r;
        GetClientRect(h, &r);
        layout(r.right, r.bottom);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        int r, c;
        HDC dc = BeginPaint(h, &ps);
        for (r = 0; r < NROW; r++)
            for (c = 0; c < count(r); c++) {
                RECT kr, u;
                key_rect(r, c, &kr);
                if (IntersectRect(&u, &kr, &ps.rcPaint)) draw_key(dc, r, c);
            }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int r, c;
        if (hit((short)LOWORD(l), (short)HIWORD(l), &r, &c)) {
            pressed_r = r; pressed_c = c;
            invalidate_key(h, r, c);
            SetCapture(h);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        int r, c, pr = pressed_r, pc = pressed_c;
        if (pr < 0) return 0;
        ReleaseCapture();
        pressed_r = pressed_c = -1;
        invalidate_key(h, pr, pc);
        if (hit((short)LOWORD(l), (short)HIWORD(l), &r, &c) && r == pr && c == pc) press(h, keyat(pr, pc));
        return 0;
    }
    case WM_DESTROY:
        ReserveWorkArea(0);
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
    HWND h;
    int kh;
    DialogRect(&r, 45, DLG_BOTTOM);
    r.top += 6; r.bottom = GetSystemMetrics(SM_CYSCREEN);               /* the keyboard sits flush on the bottom edge */
    kh = r.bottom - r.top;
    wc.style = 0; wc.lpfnWndProc = OskProc; wc.cbClsExtra = wc.cbWndExtra = 0; wc.hInstance = inst;
    wc.hIcon = 0; wc.hCursor = 0; wc.hbrBackground = COLOR_BTNFACE + 1; wc.lpszMenuName = 0; wc.lpszClassName = "NeptuneKeyboard";
    RegisterClass(&wc);
    h = CreateWindowEx(WS_EX_NOACTIVATE | WS_EX_TOPMOST, "NeptuneKeyboard", "Keyboard", WS_POPUP | WS_BORDER, r.left, r.top, r.right - r.left, r.bottom - r.top, 0, 0, inst, 0);
    if (!h) return 1;
    GetClientRect(h, &r);
    layout(r.right, r.bottom);
    ReserveWorkArea(kh);
    ShowWindow(h, SW_SHOWNOACTIVATE);
    UpdateWindow(h);
    while (GetMessage(&m, 0, 0, 0)) { TranslateMessage(&m); DispatchMessage(&m); }
    return (int)m.wParam;
}
