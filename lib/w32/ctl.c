/* Built-in window classes.  BUTTON and STATIC are real; EDIT, LISTBOX, SCROLLBAR and COMBOBOX are
 * registered as structured stubs (they draw their frame and accept the messages) so applications that
 * create them still run, and the real implementations can slot in later. */
#include "w32.h"

typedef struct { int state; int check; int pushed; } BtnData;   /* stored in the window's extra long */

static BtnData *bd(HWND h)
{
    BtnData *d = (BtnData *)GetWindowLong(h, GWL_USERDATA);
    if (!d) {
        d = (BtnData *)calloc(1, sizeof *d);
        SetWindowLong(h, GWL_USERDATA, (long)d);
    }
    return d;
}
static void notify_parent(HWND h, int code)
{
    HWND p = GetParent(h);
    if (p) SendMessage(p, WM_COMMAND, (WPARAM)(GetWindowLong(h, GWL_ID) & 0xFFFF) | ((WPARAM)code << 16), (LPARAM)h);
}
static void paint_button(HWND h)
{
    PAINTSTRUCT ps;
    RECT r, t;
    char txt[48];
    int style = (int)(GetWindowLong(h, GWL_STYLE) & 0x0F), pushed, dis = !IsWindowEnabled(h), def;
    HDC dc = BeginPaint(h, &ps);
    BtnData *d = bd(h);
    HBRUSH black = w32_sys_brush(COLOR_WINDOWFRAME);
    GetClientRect(h, &r);
    GetWindowText(h, txt, sizeof txt);
    pushed = d && d->pushed;
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(dis ? COLOR_GRAYTEXT : COLOR_BTNTEXT));
    if (style == BS_PUSHBUTTON || style == BS_DEFPUSHBUTTON) {
        def = style == BS_DEFPUSHBUTTON;
        FillRect(dc, &r, w32_sys_brush(COLOR_BTNFACE));
        FrameRect(dc, &r, black);
        t = r; t.left += 1; t.top += 1; t.right -= 1; t.bottom -= 1;
        if (def) { FrameRect(dc, &t, black); t.left++; t.top++; t.right--; t.bottom--; }
        w32_draw_frame3d(dc, &t, pushed);
        t.left += 2; t.top += 2; if (pushed) { t.left++; t.top++; }
        DrawText(dc, txt, -1, &t, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        if (GetFocus() == h) { RECT f = r; f.left += 4; f.top += 4; f.right -= 4; f.bottom -= 4; DrawFocusRect(dc, &f); }
    } else if (style == BS_GROUPBOX) {
        TEXTMETRIC tm;
        GetTextMetrics(dc, &tm);
        t = r; t.top += tm.tmHeight / 2;
        FrameRect(dc, &t, w32_sys_brush(COLOR_BTNSHADOW));
        t = r; t.left += 8; t.bottom = t.top + tm.tmHeight; t.right = t.left + (int)strlen(txt) * tm.tmAveCharWidth + 4;
        FillRect(dc, &t, w32_sys_brush(COLOR_WINDOW == COLOR_BTNFACE ? COLOR_WINDOW : COLOR_BTNFACE));
        t.left += 2;
        DrawText(dc, txt, -1, &t, DT_LEFT | DT_SINGLELINE);
    } else {                                /* check box and radio button */
        RECT bx;
        int sz = 12, cy = (r.bottom - r.top - sz) / 2;
        int radio = style == BS_RADIOBUTTON || style == BS_AUTORADIOBUTTON;
        bx.left = r.left + 1; bx.top = r.top + cy; bx.right = bx.left + sz; bx.bottom = bx.top + sz;
        FillRect(dc, &bx, w32_sys_brush(COLOR_WINDOW));
        FrameRect(dc, &bx, black);
        if (d && d->check) {
            HGDIOBJ ob = SelectObject(dc, black), op = SelectObject(dc, GetStockObject(NULL_PEN));
            if (radio) Rectangle(dc, bx.left + 4, bx.top + 4, bx.right - 3, bx.bottom - 3);
            else {
                HPEN pen = CreatePen(PS_SOLID, 1, 0);
                SelectObject(dc, pen);
                MoveToEx(dc, bx.left + 2, bx.top + 5, 0); LineTo(dc, bx.left + 5, bx.top + 8);
                LineTo(dc, bx.right - 2, bx.top + 2);
                SelectObject(dc, op); DeleteObject(pen); op = 0;
            }
            if (op) SelectObject(dc, op);
            SelectObject(dc, ob);
        }
        t = r; t.left = bx.right + 4;
        DrawText(dc, txt, -1, &t, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        if (GetFocus() == h) { t.left -= 2; DrawFocusRect(dc, &t); }
    }
    EndPaint(h, &ps);
}
static void click(HWND h)
{
    int style = (int)(GetWindowLong(h, GWL_STYLE) & 0x0F);
    BtnData *d = bd(h);
    if (style == BS_AUTOCHECKBOX) d->check = !d->check;
    else if (style == BS_AUTORADIOBUTTON) {
        HWND s;
        for (s = GetWindow(h, GW_HWNDNEXT); s; s = GetWindow(s, GW_HWNDNEXT)) {      /* simple: siblings of the same kind */
            if ((GetWindowLong(s, GWL_STYLE) & 0x0F) == BS_AUTORADIOBUTTON) { BtnData *o = bd(s); if (o->check) { o->check = 0; InvalidateRect(s, 0, TRUE); } }
        }
        d->check = 1;
    }
    InvalidateRect(h, 0, FALSE);
    notify_parent(h, BN_CLICKED);
}
static LRESULT button_proc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    BtnData *d;
    switch (msg) {
    case WM_NCDESTROY: d = (BtnData *)GetWindowLong(h, GWL_USERDATA); if (d) { free(d); SetWindowLong(h, GWL_USERDATA, 0); } break;
    case WM_PAINT: paint_button(h); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK:
        if (!IsWindowEnabled(h)) return 0;
        SetFocus(h); SetCapture(h);
        bd(h)->pushed = 1; InvalidateRect(h, 0, FALSE);
        return 0;
    case WM_MOUSEMOVE:
        if (GetKeyState(VK_LBUTTON) & 0x8000 && bd(h)->pushed == 0) return 0;
        return 0;
    case WM_LBUTTONUP: {
        POINT p; RECT r;
        BtnData *b = bd(h);
        int was = b->pushed;
        b->pushed = 0;
        ReleaseCapture();
        InvalidateRect(h, 0, FALSE);
        p.x = (short)(l & 0xFFFF); p.y = (short)((l >> 16) & 0xFFFF);
        GetClientRect(h, &r);
        if (was && p.x >= 0 && p.y >= 0 && p.x < r.right && p.y < r.bottom) click(h);
        return 0;
    }
    case WM_KEYDOWN:
        if (w == VK_SPACE || w == VK_RETURN) { bd(h)->pushed = 1; InvalidateRect(h, 0, FALSE); }
        return 0;
    case WM_KEYUP:
        if (w == VK_SPACE || w == VK_RETURN) { bd(h)->pushed = 0; InvalidateRect(h, 0, FALSE); click(h); }
        return 0;
    case WM_SETFOCUS: case WM_KILLFOCUS: InvalidateRect(h, 0, FALSE); return 0;
    case WM_ENABLE: InvalidateRect(h, 0, TRUE); return 0;
    case BM_GETCHECK: return bd(h)->check;
    case BM_SETCHECK: bd(h)->check = (int)w; InvalidateRect(h, 0, FALSE); return 0;
    case BM_GETSTATE: return bd(h)->pushed;
    case BM_SETSTATE: bd(h)->pushed = w != 0; InvalidateRect(h, 0, FALSE); return 0;
    }
    return DefWindowProc(h, msg, w, l);
}
static LRESULT static_proc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        RECT r;
        char txt[48];
        int style = (int)(GetWindowLong(h, GWL_STYLE) & 0x1F);
        HDC dc = BeginPaint(h, &ps);
        GetClientRect(h, &r);
        GetWindowText(h, txt, sizeof txt);
        switch (style) {
        case SS_BLACKRECT: FillRect(dc, &r, w32_sys_brush(COLOR_WINDOWFRAME)); break;
        case SS_GRAYRECT: FillRect(dc, &r, w32_sys_brush(COLOR_BTNSHADOW)); break;
        case SS_WHITERECT: FillRect(dc, &r, w32_sys_brush(COLOR_WINDOW)); break;
        case SS_BLACKFRAME: FrameRect(dc, &r, w32_sys_brush(COLOR_WINDOWFRAME)); break;
        case SS_GRAYFRAME: FrameRect(dc, &r, w32_sys_brush(COLOR_BTNSHADOW)); break;
        case SS_WHITEFRAME: FrameRect(dc, &r, w32_sys_brush(COLOR_WINDOW)); break;
        default:
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
            DrawText(dc, txt, -1, &r, DT_WORDBREAK | (style == SS_CENTER ? DT_CENTER : style == SS_RIGHT ? DT_RIGHT : DT_LEFT));
        }
        EndPaint(h, &ps);
        return 0;
    }
    if (msg == WM_ERASEBKGND) { RECT r; GetClientRect(h, &r); FillRect((HDC)w, &r, w32_sys_brush(COLOR_BTNFACE)); return 1; }
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    return DefWindowProc(h, msg, w, l);
}
/* stubs: a white sunken box that swallows its messages (see docs/GUI.md for the plan) */
static LRESULT stub_proc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        RECT r;
        HDC dc = BeginPaint(h, &ps);
        GetClientRect(h, &r);
        FillRect(dc, &r, w32_sys_brush(COLOR_WINDOW));
        FrameRect(dc, &r, w32_sys_brush(COLOR_WINDOWFRAME));
        EndPaint(h, &ps);
        return 0;
    }
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_LBUTTONDOWN) { SetFocus(h); return 0; }
    return DefWindowProc(h, msg, w, l);
}
static void reg(LPCSTR name, WNDPROC p, unsigned bg)
{
    WNDCLASS wc;
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = p;
    wc.hbrBackground = bg;
    wc.lpszClassName = name;
    RegisterClass(&wc);
}
void w32_init_controls(void)
{
    static int done;
    if (done) return;
    done = 1;
    reg("BUTTON", button_proc, 0);
    reg("STATIC", static_proc, COLOR_BTNFACE + 1);
    reg("EDIT", stub_proc, 0);
    reg("LISTBOX", stub_proc, 0);
    reg("SCROLLBAR", stub_proc, 0);
    reg("COMBOBOX", stub_proc, 0);
}
