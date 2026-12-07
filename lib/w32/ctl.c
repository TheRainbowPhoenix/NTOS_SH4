/* Built-in window classes.  BUTTON and STATIC are real; EDIT, LISTBOX, SCROLLBAR and COMBOBOX are
 * registered as structured stubs (they draw their frame and accept the messages) so applications that
 * create them still run, and the real implementations can slot in later. */
#include "w32.h"
#include <stdio.h>
#include <stdlib.h>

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
        COLORREF back = GetPixel(dc, r.left, r.top);          /* what the parent drew behind the rounded corners */
        HBRUSH cb = CreateSolidBrush(back);
        RECT px;
        def = style == BS_DEFPUSHBUTTON;
        FillRect(dc, &r, w32_sys_brush(COLOR_BTNFACE));
        FrameRect(dc, &r, black);
        t = r; t.left += 1; t.top += 1; t.right -= 1; t.bottom -= 1;
        if (def) { FrameRect(dc, &t, black); t.left++; t.top++; t.right--; t.bottom--; }
        /* the Windows 3.1 / NT 3.5 push button: one white line top and left, two gray lines bottom and right */
        if (!pushed) {
            px = t; px.bottom = px.top + 1; FillRect(dc, &px, w32_sys_brush(COLOR_BTNHIGHLIGHT));
            px = t; px.right = px.left + 1; FillRect(dc, &px, w32_sys_brush(COLOR_BTNHIGHLIGHT));
            px = t; px.top = px.bottom - 2; px.left++; FillRect(dc, &px, w32_sys_brush(COLOR_BTNSHADOW));
            px = t; px.left = px.right - 2; px.top++; FillRect(dc, &px, w32_sys_brush(COLOR_BTNSHADOW));
        } else {
            px = t; px.bottom = px.top + 2; FillRect(dc, &px, w32_sys_brush(COLOR_BTNSHADOW));
            px = t; px.right = px.left + 2; FillRect(dc, &px, w32_sys_brush(COLOR_BTNSHADOW));
        }
        px.left = r.left; px.top = r.top; px.right = r.left + 1; px.bottom = r.top + 1; FillRect(dc, &px, cb);
        px.left = r.right - 1; px.right = r.right; FillRect(dc, &px, cb);
        px.top = r.bottom - 1; px.bottom = r.bottom; FillRect(dc, &px, cb);
        px.left = r.left; px.right = r.left + 1; FillRect(dc, &px, cb);
        DeleteObject(cb);
        t.left += 1; t.top += 1;
        t.left += 1; t.top += 1; if (pushed) { t.left++; t.top++; }
        DrawText(dc, txt, -1, &t, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        if (GetFocus() == h) { RECT f = r; f.left += 4; f.top += 4; f.right -= 4; f.bottom -= 4; DrawFocusRect(dc, &f); }
    } else if (style == BS_GROUPBOX) {
        TEXTMETRIC tm;
        GetTextMetrics(dc, &tm);
        t = r; t.top += tm.tmHeight / 2;
        FrameRect(dc, &t, black);                 /* NT 3.5: a plain black frame */
        t = r; t.left += 8; t.bottom = t.top + tm.tmHeight; t.right = t.left + (int)strlen(txt) * tm.tmAveCharWidth + 4;
        FillRect(dc, &t, w32_sys_brush(COLOR_WINDOW == COLOR_BTNFACE ? COLOR_WINDOW : COLOR_BTNFACE));
        t.left += 2;
        DrawText(dc, txt, -1, &t, DT_LEFT | DT_SINGLELINE);
    } else {                                /* check box and radio button */
        RECT bx;
        int sz = 12, cy = (r.bottom - r.top - sz) / 2;
        int radio = style == BS_RADIOBUTTON || style == BS_AUTORADIOBUTTON;
        bx.left = r.left + 1; bx.top = r.top + cy; bx.right = bx.left + sz; bx.bottom = bx.top + sz;
        if (radio) {                                  /* a round button: white inside, a black ring */
            HGDIOBJ ob = SelectObject(dc, w32_sys_brush(COLOR_WINDOW)), op = SelectObject(dc, CreatePen(PS_SOLID, 1, 0));
            Ellipse(dc, bx.left, bx.top, bx.right, bx.bottom);
            DeleteObject(SelectObject(dc, op));
            SelectObject(dc, ob);
            if (d && d->check) {
                ob = SelectObject(dc, black); op = SelectObject(dc, GetStockObject(NULL_PEN));
                Ellipse(dc, bx.left + 3, bx.top + 3, bx.right - 2, bx.bottom - 2);
                SelectObject(dc, op); SelectObject(dc, ob);
            }
        } else {
            FillRect(dc, &bx, w32_sys_brush(COLOR_WINDOW));
            FrameRect(dc, &bx, black);
            if (d && d->check) {
                HPEN pen = CreatePen(PS_SOLID, 1, 0), op = SelectObject(dc, pen);
                MoveToEx(dc, bx.left + 2, bx.top + 5, 0); LineTo(dc, bx.left + 5, bx.top + 8);
                LineTo(dc, bx.right - 2, bx.top + 2);
                MoveToEx(dc, bx.left + 2, bx.top + 6, 0); LineTo(dc, bx.left + 5, bx.top + 9);
                LineTo(dc, bx.right - 2, bx.top + 3);
                SelectObject(dc, op); DeleteObject(pen);
            }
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

/* ---- EDIT: a single-line text box (the text is the window text) ---- */
#define MAX_EDIT 8
static struct { HWND h; int caret, anchor, scroll; } edits[MAX_EDIT];   /* caret must stay first: edit_state returns its address */
static int *edit_state(HWND h, int create)
{
    int i, free_slot = -1;
    for (i = 0; i < MAX_EDIT; i++) {
        if (edits[i].h == h) return &edits[i].caret;
        if (!edits[i].h && free_slot < 0) free_slot = i;
    }
    if (!create || free_slot < 0) return 0;
    edits[free_slot].h = h; edits[free_slot].caret = 0; edits[free_slot].anchor = 0; edits[free_slot].scroll = 0;
    return &edits[free_slot].caret;
}
static int edit_x(HDC dc, const char *t, int n)
{
    SIZE z;
    GetTextExtentPoint(dc, t, n, &z);
    return z.cx;
}
static LRESULT FAR PASCAL medit_proc(HWND h, UINT msg, WPARAM w, LPARAM l);
static LRESULT FAR PASCAL edit_proc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    int *st, *an, a, b;
    if (GetWindowLong(h, GWL_STYLE) & ES_MULTILINE) return medit_proc(h, msg, w, l);
    st = edit_state(h, 1);
    char t[96];
    int n;
    if (!st) return DefWindowProc(h, msg, w, l);
    GetWindowText(h, t, sizeof t);
    n = (int)strlen(t);
    an = st + 1;
    if (*st > n) *st = n;
    if (*an > n) *an = n;
    a = *an < *st ? *an : *st; b = *an < *st ? *st : *an;
    switch (msg) {
    case WM_SETTEXT:                                      /* a program set the text: show it, caret at the end, tell the parent (EN_CHANGE) as Windows does */
        SetWindowText(h, (LPCSTR)l);
        *st = *an = (int)strlen((const char *)l) < 90 ? (int)strlen((const char *)l) : 90;
        InvalidateRect(h, 0, TRUE);
        if (GetWindowLong(h, GWL_STYLE) & WS_CHILD) SendMessage(GetParent(h), WM_COMMAND, MAKELONG(GetWindowLong(h, GWL_ID), 0x0300), (LPARAM)h);
        return TRUE;
    case EM_SETSEL: *an = (int)w < 0 ? 0 : (int)w > n ? n : (int)w; *st = (int)l < 0 || (int)l > n ? n : (int)l; InvalidateRect(h, 0, FALSE); return 0;
    case EM_GETSEL: if (w) *(int *)w = a; if (l) *(int *)l = b; return MAKELONG(a, b);
    case WM_COPY: case WM_CUT:
        if (b > a) {
            SetClipboardText(t + a, b - a);
            if (msg == WM_CUT) { memmove(t + a, t + b, n - b + 1); *st = *an = a; SetWindowText(h, t); InvalidateRect(h, 0, FALSE); SendMessage(GetParent(h), WM_COMMAND, MAKELONG(GetWindowLong(h, GWL_ID), 0x0300), (LPARAM)h); }
        }
        return 0;
    case WM_PASTE: {
        char c[96];
        int k = GetClipboardText(c, sizeof c), j;
        for (j = 0; j < k && c[j] >= 32; j++) { }
        k = j;
        if (k > 0 && n - (b - a) + k < 90) {
            memmove(t + a + k, t + b, n - b + 1); memcpy(t + a, c, k); *st = *an = a + k; SetWindowText(h, t);
            InvalidateRect(h, 0, FALSE); SendMessage(GetParent(h), WM_COMMAND, MAKELONG(GetWindowLong(h, GWL_ID), 0x0300), (LPARAM)h);
        }
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        RECT r;
        HDC dc = BeginPaint(h, &ps);
        TEXTMETRIC tm;
        int cx;
        GetClientRect(h, &r);
        FillRect(dc, &r, w32_sys_brush(COLOR_WINDOW));
        FrameRect(dc, &r, w32_sys_brush(COLOR_WINDOWFRAME));
        GetTextMetrics(dc, &tm);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
        {
            char sh[96];
            const char *vis = t;
            if (GetWindowLong(h, GWL_STYLE) & ES_PASSWORD) { memset(sh, '*', n); sh[n] = 0; vis = sh; }
            if (b > a) {                                   /* the selection */
                RECT sr;
                sr.left = 3 + edit_x(dc, vis, a); sr.right = 3 + edit_x(dc, vis, b); sr.top = (r.bottom - tm.tmHeight) / 2; sr.bottom = sr.top + tm.tmHeight;
                FillRect(dc, &sr, w32_sys_brush(COLOR_HIGHLIGHT));
                TextOut(dc, 3, sr.top, vis, a);
                SetTextColor(dc, GetSysColor(COLOR_HIGHLIGHTTEXT));
                TextOut(dc, sr.left, sr.top, vis + a, b - a);
                SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
                TextOut(dc, sr.right, sr.top, vis + b, n - b);
            } else TextOut(dc, 3, (r.bottom - tm.tmHeight) / 2, vis, n);
            if (GetFocus() == h && b == a) {                       /* the caret */
                RECT c;
                cx = 3 + edit_x(dc, vis, *st);
                c.left = cx; c.right = cx + 1; c.top = (r.bottom - tm.tmHeight) / 2; c.bottom = c.top + tm.tmHeight;
                FillRect(dc, &c, w32_sys_brush(COLOR_WINDOWTEXT));
            }
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_SETFOCUS: case WM_KILLFOCUS: InvalidateRect(h, 0, FALSE); return 0;
    case WM_LBUTTONDOWN: case WM_MOUSEMOVE: {
        HDC dc;
        int x = (short)LOWORD(l) - 3, i;
        if (msg == WM_LBUTTONDOWN) { SetFocus(h); SetCapture(h); }
        else if (GetCapture() != h) return 0;
        dc = GetDC(h);
        for (i = 0; i < n && edit_x(dc, t, i + 1) <= x + 3; i++) { }
        *st = i;
        if (msg == WM_LBUTTONDOWN && GetKeyState(VK_SHIFT) >= 0) *an = i;
        ReleaseDC(h, dc);
        InvalidateRect(h, 0, FALSE);
        return 0;
    }
    case WM_LBUTTONUP: if (GetCapture() == h) ReleaseCapture(); return 0;
    case WM_CHAR:
        if (w == 13) { SendMessage(GetParent(h), WM_COMMAND, IDOK, (LPARAM)h); return 0; }   /* Enter: the dialog's default button */
        if (w == 8) {
            if (b > a) { memmove(t + a, t + b, n - b + 1); *st = a; SetWindowText(h, t); }
            else if (*st > 0) { memmove(t + *st - 1, t + *st, n - *st + 1); (*st)--; SetWindowText(h, t); }
        } else if (w >= 32 && w < 256 && n - (b - a) < 90) {
            if (b > a) { memmove(t + a, t + b, n - b + 1); n -= b - a; *st = a; }
            memmove(t + *st + 1, t + *st, n - *st + 1); t[*st] = (char)w; (*st)++; SetWindowText(h, t);
        } else return 0;
        *an = *st;
        InvalidateRect(h, 0, FALSE);
        SendMessage(GetParent(h), WM_COMMAND, MAKELONG(GetWindowLong(h, GWL_ID), 0x0300), (LPARAM)h);   /* EN_CHANGE */
        return 0;
    case WM_KEYDOWN: {
        int sh = GetKeyState(VK_SHIFT) < 0;
        if (w == VK_LEFT && *st > 0) (*st)--;
        else if (w == VK_RIGHT && *st < n) (*st)++;
        else if (w == VK_HOME) *st = 0;
        else if (w == VK_END) *st = n;
        else if (w == VK_DELETE && (b > a || *st < n)) {
            if (b > a) { memmove(t + a, t + b, n - b + 1); *st = a; }
            else memmove(t + *st, t + *st + 1, n - *st);
            SetWindowText(h, t);
        }
        else return DefWindowProc(h, msg, w, l);
        if (!sh || w == VK_DELETE) *an = *st;
        InvalidateRect(h, 0, FALSE);
        return 0;
    }
    case WM_DESTROY: {
        int i;
        for (i = 0; i < MAX_EDIT; i++) if (edits[i].h == h) edits[i].h = 0;
        return 0;
    }
    }
    return DefWindowProc(h, msg, w, l);
}

/* ---- the clipboard: one text file on the RAM disk, so it is shared between programs ---- */
BOOL SetClipboardText(const char *text, int n)
{
    FILE *f = fopen("\\CLIPBRD.DAT", "wb");
    if (!f) return FALSE;
    if (n > 0) fwrite(text, 1, n, f);
    fclose(f);
    return TRUE;
}
int GetClipboardText(char *buf, int max)
{
    FILE *f = fopen("\\CLIPBRD.DAT", "rb");
    int n;
    if (!f) return 0;
    n = (int)fread(buf, 1, max - 1, f);
    fclose(f);
    if (n < 0) n = 0;
    buf[n] = 0;
    return n;
}

/* ---- EDIT with ES_MULTILINE: the text lives here (WM_GETTEXT / WM_SETTEXT / EM_*), lines end with \n ---- */
typedef struct { HWND h; char *buf; int len, cap, caret, anchor, top, xoff, want, ro, mod, drag; char *ubuf; int ulen, ucaret, ucap, lastend, nundo, grp; int wrap, dirty, ww, *vl, nvl, vcap; } MEdit;
static MEdit med[MAX_EDIT];
#define MED_MAX 60000
static MEdit *med_of(HWND h)
{
    int i, fr = -1;
    for (i = 0; i < MAX_EDIT; i++) {
        if (med[i].h == h) return &med[i];
        if (!med[i].h && fr < 0) fr = i;
    }
    if (fr < 0) return 0;
    memset(&med[fr], 0, sizeof med[fr]);
    med[fr].h = h; med[fr].cap = 256; med[fr].buf = (char *)calloc(1, 256);
    med[fr].want = -1;
    if (!med[fr].buf) { med[fr].h = 0; return 0; }
    if (GetWindowLong(h, GWL_STYLE) & ES_READONLY) med[fr].ro = 1;
    return &med[fr];
}
static int ml_start(MEdit *m, int i) { while (i > 0 && m->buf[i - 1] != '\n') i--; return i; }
static int ml_end(MEdit *m, int i) { while (i < m->len && m->buf[i] != '\n') i++; return i; }
static int ml_lines(MEdit *m) { int i, n = 1; for (i = 0; i < m->len; i++) if (m->buf[i] == '\n') n++; return n; }
static int ml_line_of(MEdit *m, int pos) { int i, n = 0; for (i = 0; i < pos && i < m->len; i++) if (m->buf[i] == '\n') n++; return n; }
static int ml_index(MEdit *m, int line)             /* the first character of a line */
{
    int i = 0;
    while (line > 0 && i < m->len) { if (m->buf[i++] == '\n') line--; }
    return i;
}
/* the text [a, b) with tabs expanded to the next multiple of 4 columns, at most 400 characters */
static int expand(const char *t, int n, char *out)
{
    int i, k = 0;
    for (i = 0; i < n && k < 399; i++) {
        if (t[i] == '\t') { do out[k++] = ' '; while ((k & 3) && k < 399); }
        else out[k++] = t[i];
    }
    return k;
}
static int ml_x(HDC dc, MEdit *m, int ls, int pos)   /* pixel offset of `pos` inside its line */
{
    char tmp[400];
    SIZE z;
    int n = expand(m->buf + ls, pos - ls, tmp);
    if (!n) return 0;
    GetTextExtentPoint(dc, tmp, n, &z);
    return z.cx;
}
static int ml_lh(HDC dc) { TEXTMETRIC tm; GetTextMetrics(dc, &tm); return tm.tmHeight + 1; }
/* visual lines: vl[k] is the first character of row k.  Without word wrap a row is a logical line; with it, long lines break after the last
   blank that fits (or in the middle of a word that is wider than the window).  Rebuilt lazily when the text or the width changes. */
static void vl_push(MEdit *m, int i)
{
    if (m->nvl >= m->vcap) {
        int nc = m->vcap ? m->vcap * 2 : 128;
        int *nv = (int *)realloc(m->vl, nc * sizeof(int));
        if (!nv) return;
        m->vl = nv; m->vcap = nc;
    }
    if (m->nvl < m->vcap) m->vl[m->nvl++] = i;
}
static void vl_build(MEdit *m)
{
    HDC dc = GetDC(m->h);
    RECT r;
    int i = 0, ww;
    GetClientRect(m->h, &r);
    ww = r.right - r.left - 6;
    if (ww < 16) ww = 16;
    m->nvl = 0; m->ww = ww;
    for (;;) {
        int le = ml_end(m, i), nx = le + 1;
        vl_push(m, i);
        if (m->wrap && ml_x(dc, m, i, le) > ww) {
            int lo = i + 1, hi = le - 1, e, k;     /* the largest e in (i, le) whose text fits */
            while (lo < hi) { int mid = (lo + hi + 1) / 2; if (ml_x(dc, m, i, mid) <= ww) lo = mid; else hi = mid - 1; }
            e = lo;
            for (k = e - 1; k > i; k--) if (m->buf[k] == ' ') { e = k + 1; break; }
            nx = e;
        }
        if (nx > m->len) break;
        i = nx;
    }
    m->dirty = 0;
    if (m->top >= m->nvl) m->top = m->nvl - 1;
    ReleaseDC(m->h, dc);
}
static void vl_ensure(MEdit *m)
{
    RECT r;
    GetClientRect(m->h, &r);
    if (m->dirty || !m->nvl || (m->wrap && m->ww != (r.right - r.left - 6 < 16 ? 16 : r.right - r.left - 6))) vl_build(m);
}
static int vl_row_of(MEdit *m, int pos)                /* the row holding pos (a break position belongs to the row it starts) */
{
    int lo = 0, hi = m->nvl - 1;
    while (lo < hi) { int mid = (lo + hi + 1) / 2; if (m->vl[mid] <= pos) lo = mid; else hi = mid - 1; }
    return lo;
}
static int vl_start(MEdit *m, int pos) { return m->vl[vl_row_of(m, pos)]; }
static int vl_end(MEdit *m, int pos)                   /* the end of that row's text */
{
    int k = vl_row_of(m, pos), e;
    if (k + 1 >= m->nvl) return m->len;
    e = m->vl[k + 1];
    return m->buf[e - 1] == '\n' ? e - 1 : e;
}
static int vl_cend(MEdit *m, int pos)                   /* where End puts the caret: before the newline, or before the blank that was wrapped */
{
    int e = vl_end(m, pos);
    return e < m->len && m->buf[e] != '\n' && e > vl_start(m, pos) ? e - 1 : e;
}
static int vl_index(MEdit *m, int row) { return m->vl[row < 0 ? 0 : row >= m->nvl ? m->nvl - 1 : row]; }
static int vl_at_x(HDC dc, MEdit *m, int ls, int x)
{
    int le = vl_cend(m, ls), i;
    for (i = ls; i < le; i++) {
        int a = ml_x(dc, m, ls, i), b = ml_x(dc, m, ls, i + 1);
        if (x < (a + b) / 2) return i;
    }
    return le;
}
static void ml_notify(MEdit *m)
{
    SendMessage(GetParent(m->h), WM_COMMAND, MAKELONG(GetWindowLong(m->h, GWL_ID), 0x0300), (LPARAM)m->h);
}
static void ml_bars(MEdit *m, HDC dc)
{
    SCROLLINFO si;
    RECT r;
    int lh = ml_lh(dc), n = m->nvl;
    GetClientRect(m->h, &r);
    si.cbSize = sizeof si; si.fMask = SIF_ALL | SIF_DISABLENOSCROLL;
    si.nMin = 0; si.nMax = n - 1; si.nPage = (UINT)((r.bottom - r.top - 4) / lh); si.nPos = m->top; si.nTrackPos = 0;
    if (GetWindowLong(m->h, GWL_STYLE) & WS_VSCROLL) SetScrollInfo(m->h, SB_VERT, &si, TRUE);
}
static void ml_show_caret(MEdit *m)                   /* scroll so that the caret is on screen */
{
    HDC dc = GetDC(m->h);
    RECT r;
    int lh = ml_lh(dc), rows, line, ls, x;
    vl_ensure(m);
    line = vl_row_of(m, m->caret); ls = m->vl[line];
    GetClientRect(m->h, &r);
    rows = (r.bottom - r.top - 4) / lh;
    if (rows < 1) rows = 1;
    if (line < m->top) m->top = line;
    if (line >= m->top + rows) m->top = line - rows + 1;
    x = ml_x(dc, m, ls, m->caret);
    if (m->wrap) m->xoff = 0;
    else if (x < m->xoff) m->xoff = x > 20 ? x - 20 : 0;
    if (!m->wrap && x > m->xoff + (r.right - r.left) - 12) m->xoff = x - (r.right - r.left) + 40;
    ml_bars(m, dc);
    ReleaseDC(m->h, dc);
}
static void ml_snap(MEdit *m)                          /* remember the text for Undo */
{
    if (m->len + 1 > m->ucap) { char *nu = (char *)realloc(m->ubuf, m->len + 64); if (nu) { m->ubuf = nu; m->ucap = m->len + 64; } }
    if (m->ubuf && m->len + 1 <= m->ucap) { memcpy(m->ubuf, m->buf, m->len + 1); m->ulen = m->len; m->ucaret = m->caret; m->nundo = 1; }
}
static int ml_replace(MEdit *m, int a, int b, const char *t, int n)   /* replace [a, b) by t */
{
    char *nb;
    int nl;
    if (a > b) { int x = a; a = b; b = x; }
    if (a < 0) a = 0;
    if (b > m->len) b = m->len;
    nl = m->len - (b - a) + n;
    if (nl > MED_MAX) return 0;
    if (!m->grp && !(n == 1 && a == b && m->lastend == a && m->nundo))  /* one undo step per run of typing / per group */
        ml_snap(m);
    m->lastend = a + n;
    if (nl + 1 > m->cap) {
        int nc = m->cap;
        while (nc < nl + 1) nc *= 2;
        nb = (char *)realloc(m->buf, nc);
        if (!nb) return 0;
        m->buf = nb; m->cap = nc;
    }
    memmove(m->buf + a + n, m->buf + b, m->len - b + 1);
    if (n) memcpy(m->buf + a, t, n);
    m->len = nl;
    m->buf[m->len] = 0;
    m->caret = m->anchor = a + n;
    m->want = -1;
    m->mod = 1; m->dirty = 1;
    return 1;
}
static void ml_set_text(MEdit *m, const char *t)
{
    int n = 0, i;
    char *c;
    for (i = 0; t[i]; i++) n++;
    c = (char *)malloc(n + 1);
    if (!c) return;
    for (i = n = 0; t[i]; i++) if (t[i] != '\r') c[n++] = t[i];
    c[n] = 0;
    m->len = 0; m->buf[0] = 0;
    ml_replace(m, 0, 0, c, n);
    free(c);
    m->caret = m->anchor = 0; m->top = m->xoff = 0; m->mod = 0; m->nundo = 0; m->lastend = -1;
}
static void ml_copy(MEdit *m, int cut)
{
    int a = m->anchor < m->caret ? m->anchor : m->caret, b = m->anchor < m->caret ? m->caret : m->anchor;
    if (a == b) return;
    SetClipboardText(m->buf + a, b - a);
    if (cut && !m->ro) ml_replace(m, a, b, 0, 0);
}
static void ml_paste(MEdit *m)
{
    static char clip[8192];
    char *c;
    int n = GetClipboardText(clip, sizeof clip), i, k = 0;
    if (m->ro || n <= 0) return;
    c = clip;
    for (i = 0; i < n; i++) if (c[i] != '\r') c[k++] = c[i];
    ml_replace(m, m->anchor, m->caret, c, k);
}
static LRESULT FAR PASCAL medit_proc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    MEdit *m = med_of(h);
    int shift = GetKeyState(VK_SHIFT) < 0;
    if (!m) return DefWindowProc(h, msg, w, l);
    if (msg == WM_SIZE) m->dirty = 1;
    if (msg != WM_DESTROY) vl_ensure(m);
    switch (msg) {
    case EM_SETWORDWRAP: m->wrap = w != 0; m->dirty = 1; m->xoff = 0; vl_ensure(m); ml_show_caret(m); InvalidateRect(h, 0, TRUE); return 0;
    case EM_GETWORDWRAP: return m->wrap;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        RECT r, sel;
        HDC dc = BeginPaint(h, &ps);
        int lh = ml_lh(dc), row = 0, line, ls, le, y, a = m->anchor < m->caret ? m->anchor : m->caret, b = m->anchor < m->caret ? m->caret : m->anchor;
        GetClientRect(h, &r);
        FillRect(dc, &r, w32_sys_brush(COLOR_WINDOW));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
        ls = vl_index(m, m->top);
        for (line = m->top; line < m->nvl; line++, row++) {
            char tmp[400];
            int n;
            y = 2 + row * lh;
            if (y > r.bottom) break;
            ls = m->vl[line]; le = vl_end(m, ls);
            n = expand(m->buf + ls, le - ls, tmp);
            if (n) TextOut(dc, 2 - m->xoff, y, tmp, n);
            if (b > a && b > ls && a <= le) {                 /* the part of the selection on this line */
                int sa = a > ls ? a : ls, sb = b < le ? b : le;
                int x0 = ml_x(dc, m, ls, sa), x1 = ml_x(dc, m, ls, sb);
                if (b > le && le < m->len && m->buf[le] == '\n') x1 += 6;                          /* the newline is selected too */
                sel.left = 2 - m->xoff + x0; sel.right = 2 - m->xoff + x1; sel.top = y; sel.bottom = y + lh;
                FillRect(dc, &sel, w32_sys_brush(COLOR_HIGHLIGHT));
                if (sb > sa) {
                    char t2[400];
                    int n2 = expand(m->buf + sa, sb - sa, t2);
                    SetTextColor(dc, GetSysColor(COLOR_HIGHLIGHTTEXT));
                    TextOut(dc, 2 - m->xoff + x0, y, t2, n2);
                    SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
                }
            }
            if (GetFocus() == h && a == b && m->caret >= ls && (m->caret < le || (m->caret == le && (le >= m->len || m->buf[le] == '\n')))) {
                RECT c;
                c.left = 2 - m->xoff + ml_x(dc, m, ls, m->caret); c.right = c.left + 1; c.top = y; c.bottom = y + lh;
                FillRect(dc, &c, w32_sys_brush(COLOR_WINDOWTEXT));
            }
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_SETFOCUS: case WM_KILLFOCUS: InvalidateRect(h, 0, FALSE); return 0;
    case WM_GETDLGCODE: return 4;
    case WM_SETTEXT: ml_set_text(m, (const char *)l); ml_show_caret(m); InvalidateRect(h, 0, TRUE); return TRUE;
    case WM_GETTEXTLENGTH: return m->len;
    case WM_GETTEXT: {
        int n = m->len < (int)w - 1 ? m->len : (int)w - 1;
        if (n < 0) n = 0;
        if (w > 0) { memcpy((char *)l, m->buf, n); ((char *)l)[n] = 0; }
        return n;
    }
    case EM_GETSEL: {
        int a = m->anchor < m->caret ? m->anchor : m->caret, b = m->anchor < m->caret ? m->caret : m->anchor;
        if (w) *(int *)w = a;
        if (l) *(int *)l = b;
        return MAKELONG(a, b);
    }
    case EM_SETSEL:
        m->anchor = (int)w < 0 ? 0 : (int)w > m->len ? m->len : (int)w;
        m->caret = (int)l < 0 || (int)l > m->len ? m->len : (int)l;
        InvalidateRect(h, 0, FALSE);
        return 0;
    case EM_REPLACESEL:
        if (!m->ro) { ml_replace(m, m->anchor, m->caret, (const char *)l, (int)strlen((const char *)l)); ml_show_caret(m); InvalidateRect(h, 0, FALSE); ml_notify(m); }
        return 0;
    case EM_POSFROMCHAR: {                                         /* client position (x, y) of the character at index w */
        HDC dc = GetDC(h);
        int lh = ml_lh(dc), row, ls, pos = (int)w < 0 ? 0 : (int)w > m->len ? m->len : (int)w, x;
        vl_ensure(m);
        row = vl_row_of(m, pos); ls = m->vl[row];
        x = 2 - m->xoff + ml_x(dc, m, ls, pos);
        ReleaseDC(h, dc);
        return MAKELONG(x, 2 + (row - m->top) * lh);
    }
    case EM_GETLINECOUNT: return ml_lines(m);
    case EM_LINEFROMCHAR: return ml_line_of(m, (int)w < 0 ? m->caret : (int)w);
    case EM_LINEINDEX: return ml_index(m, (int)w < 0 ? ml_line_of(m, m->caret) : (int)w);
    case EM_LINELENGTH: { int ls = ml_start(m, (int)w < 0 ? m->caret : (int)w); return ml_end(m, ls) - ls; }
    case EM_SETREADONLY: m->ro = w != 0; return TRUE;
    case 0x00C6: return m->nundo != 0;                              /* EM_CANUNDO */
    case EM_UNDOGROUP: if (w) { ml_snap(m); m->grp = 1; } else { m->grp = 0; m->lastend = -1; } return 0;   /* Replace All is one undo step */
    case 0x00C7:                                                   /* EM_UNDO: swap with the saved text, so a second undo redoes */
        if (m->nundo && m->ubuf) {
            char *t = (char *)malloc(m->len + 1);
            int tl = m->len, tc = m->caret;
            if (!t) return FALSE;
            memcpy(t, m->buf, m->len + 1);
            if (m->ulen + 1 > m->cap) { char *nb = (char *)realloc(m->buf, m->ulen + 64); if (!nb) { free(t); return FALSE; } m->buf = nb; m->cap = m->ulen + 64; }
            memcpy(m->buf, m->ubuf, m->ulen + 1); m->len = m->ulen;
            if (tl + 1 > m->ucap) { char *nu = (char *)realloc(m->ubuf, tl + 64); if (nu) { m->ubuf = nu; m->ucap = tl + 64; } }
            if (tl + 1 <= m->ucap) { memcpy(m->ubuf, t, tl + 1); m->ulen = tl; }
            free(t);
            m->caret = m->anchor = m->ucaret < m->len ? m->ucaret : m->len; m->ucaret = tc;
            m->mod = 1; m->lastend = -1; m->dirty = 1;
            ml_show_caret(m); InvalidateRect(h, 0, TRUE); ml_notify(m);
            return TRUE;
        }
        return FALSE;
    case EM_GETMODIFY: return m->mod;
    case EM_SETMODIFY: m->mod = w != 0; return 0;
    case EM_SCROLLCARET: ml_show_caret(m); InvalidateRect(h, 0, FALSE); return 0;
    case WM_COPY: ml_copy(m, 0); return 0;
    case WM_CUT: ml_copy(m, 1); ml_show_caret(m); InvalidateRect(h, 0, FALSE); ml_notify(m); return 0;
    case WM_CLEAR:
        if (!m->ro && m->anchor != m->caret) { ml_replace(m, m->anchor, m->caret, 0, 0); ml_show_caret(m); InvalidateRect(h, 0, FALSE); ml_notify(m); }
        return 0;
    case WM_PASTE: ml_paste(m); ml_show_caret(m); InvalidateRect(h, 0, FALSE); ml_notify(m); return 0;
    case WM_SIZE: {
        HDC dc = GetDC(h);
        RECT cr;
        int ls;
        vl_ensure(m);
        ls = m->vl[vl_row_of(m, m->caret)];
        GetClientRect(h, &cr);
        if (!m->wrap && m->xoff && ml_x(dc, m, ls, m->caret) < cr.right - cr.left - 12) m->xoff = 0;   /* made wider: the text fits again */
        ml_bars(m, dc);
        ReleaseDC(h, dc);
        InvalidateRect(h, 0, TRUE);
        return 0;
    }
    case WM_VSCROLL: {
        HDC dc = GetDC(h);
        RECT r;
        int lh = ml_lh(dc), page, n = m->nvl, t = m->top, code = LOWORD(w);
        GetClientRect(h, &r);
        page = (r.bottom - r.top - 4) / lh - 1;
        if (page < 1) page = 1;
        if (code == SB_LINEUP) t--;
        else if (code == SB_LINEDOWN) t++;
        else if (code == SB_PAGEUP) t -= page;
        else if (code == SB_PAGEDOWN) t += page;
        else if (code == SB_THUMBTRACK || code == SB_THUMBPOSITION) t = (int)((unsigned)w >> 16);
        if (t > n - 1) t = n - 1;
        if (t < 0) t = 0;
        m->top = t;
        ml_bars(m, dc);
        ReleaseDC(h, dc);
        InvalidateRect(h, 0, FALSE);
        return 0;
    }
    case WM_LBUTTONDOWN: case WM_MOUSEMOVE: {
        HDC dc;
        int line, ls, y = (short)HIWORD(l), x = (short)LOWORD(l), lh, pos, n;
        if (msg == WM_LBUTTONDOWN) { SetFocus(h); SetCapture(h); m->drag = 1; }
        else if (!m->drag) return 0;
        dc = GetDC(h);
        lh = ml_lh(dc);
        n = m->nvl;
        line = m->top + (y - 2) / lh;
        if (y < 2) line = m->top - 1;
        if (line < 0) line = 0;
        if (line >= n) line = n - 1;
        ls = vl_index(m, line);
        pos = vl_at_x(dc, m, ls, x - 2 + m->xoff);
        ReleaseDC(h, dc);
        m->caret = pos;
        if (msg == WM_LBUTTONDOWN && !shift) m->anchor = pos;
        m->want = -1;
        ml_show_caret(m);
        InvalidateRect(h, 0, FALSE);
        return 0;
    }
    case WM_LBUTTONUP:
        if (m->drag) { m->drag = 0; ReleaseCapture(); }
        return 0;
    case WM_CHAR:
        if (m->ro) return 0;
        if (w == 8) {
            if (m->anchor != m->caret) ml_replace(m, m->anchor, m->caret, 0, 0);
            else if (m->caret > 0) ml_replace(m, m->caret - 1, m->caret, 0, 0);
            else return 0;
        } else if (w == 13) { ml_replace(m, m->anchor, m->caret, "\n", 1); }
        else if (w == 9) { ml_replace(m, m->anchor, m->caret, "\t", 1); }
        else if (w >= 32 && w < 256) { char c = (char)w; ml_replace(m, m->anchor, m->caret, &c, 1); }
        else return 0;
        ml_show_caret(m);
        InvalidateRect(h, 0, FALSE);
        ml_notify(m);
        return 0;
    case WM_KEYDOWN: {
        HDC dc = GetDC(h);
        int c = m->caret, ls = vl_start(m, c), line = vl_row_of(m, c), rows, ok = 1;
        RECT r;
        GetClientRect(h, &r);
        rows = (r.bottom - r.top - 4) / ml_lh(dc);
        if (rows < 2) rows = 2;
        if (w == VK_LEFT) { if (c > 0) c--; }
        else if (w == VK_RIGHT) { if (c < m->len) c++; }
        else if (w == VK_HOME) c = ls;
        else if (w == VK_END) c = vl_cend(m, c);
        else if (w == VK_UP || w == VK_DOWN || w == VK_PRIOR || w == VK_NEXT) {
            int d = w == VK_UP ? -1 : w == VK_DOWN ? 1 : w == VK_PRIOR ? -(rows - 1) : rows - 1, to = line + d, n = m->nvl;
            if (m->want < 0) m->want = ml_x(dc, m, ls, c);
            if (to < 0) to = 0;
            if (to >= n) to = n - 1;
            c = vl_at_x(dc, m, vl_index(m, to), m->want);
            ReleaseDC(h, dc);
            m->caret = c;
            if (!shift) m->anchor = c;
            ml_show_caret(m);
            InvalidateRect(h, 0, FALSE);
            return 0;
        } else if (w == VK_DELETE && !m->ro) {
            if (m->anchor != m->caret) ml_replace(m, m->anchor, m->caret, 0, 0);
            else if (c < m->len) ml_replace(m, c, c + 1, 0, 0);
            ml_show_caret(m);
            InvalidateRect(h, 0, FALSE);
            ReleaseDC(h, dc);
            ml_notify(m);
            return 0;
        } else ok = 0;
        ReleaseDC(h, dc);
        if (!ok) return DefWindowProc(h, msg, w, l);
        m->caret = c;
        if (!shift) m->anchor = c;
        m->want = -1;
        ml_show_caret(m);
        InvalidateRect(h, 0, FALSE);
        return 0;
    }
    case WM_DESTROY:
        free(m->buf); free(m->ubuf); free(m->vl);
        m->buf = 0; m->h = 0;
        return 0;
    }
    return DefWindowProc(h, msg, w, l);
}

/* ---- LISTBOX: a single-selection list of strings, scrolled by its own scroll bar ---- */
/* LBS_FIXEDFONT (0x8000): rows in the 8 x 12 fixed font, for columns of text */
static HDC lb_dc(HWND h)
{
    HDC dc = GetDC(h);
    if (GetWindowLong(h, GWL_STYLE) & 0x8000L) SelectObject(dc, GetStockObject(ANSI_FIXED_FONT));
    return dc;
}
typedef struct { HWND h; char **s; long *data; int n, cap, sel, top; DWORD lastclick; int lastitem; } LBox;
static LBox lbs[MAX_EDIT];
static LBox *lb_of(HWND h)
{
    int i, fr = -1;
    for (i = 0; i < MAX_EDIT; i++) {
        if (lbs[i].h == h) return &lbs[i];
        if (!lbs[i].h && fr < 0) fr = i;
    }
    if (fr < 0) return 0;
    memset(&lbs[fr], 0, sizeof lbs[fr]);
    lbs[fr].h = h; lbs[fr].sel = -1; lbs[fr].lastitem = -1;
    return &lbs[fr];
}
static int lb_ih(HDC dc) { TEXTMETRIC tm; GetTextMetrics(dc, &tm); return tm.tmHeight + 2; }
static int lb_rows(LBox *b, HDC dc) { RECT r; GetClientRect(b->h, &r); return (r.bottom - r.top) / lb_ih(dc); }
static void lb_bars(LBox *b, HDC dc)
{
    SCROLLINFO si;
    si.cbSize = sizeof si; si.fMask = SIF_ALL | SIF_DISABLENOSCROLL;
    si.nMin = 0; si.nMax = b->n > 0 ? b->n - 1 : 0; si.nPage = (UINT)lb_rows(b, dc); si.nPos = b->top; si.nTrackPos = 0;
    if (GetWindowLong(b->h, GWL_STYLE) & WS_VSCROLL) SetScrollInfo(b->h, SB_VERT, &si, TRUE);
}
static void lb_notify(LBox *b, int code) { SendMessage(GetParent(b->h), WM_COMMAND, MAKELONG(GetWindowLong(b->h, GWL_ID), code), (LPARAM)b->h); }
static void lb_fix(LBox *b)                          /* keep the selection in view and the top in range */
{
    HDC dc = lb_dc(b->h);
    int rows = lb_rows(b, dc);
    if (rows < 1) rows = 1;
    if (b->sel >= 0 && b->sel < b->top) b->top = b->sel;
    if (b->sel >= b->top + rows) b->top = b->sel - rows + 1;
    if (b->top > b->n - rows) b->top = b->n - rows;
    if (b->top < 0) b->top = 0;
    lb_bars(b, dc);
    ReleaseDC(b->h, dc);
    InvalidateRect(b->h, 0, FALSE);
}
static int lb_insert(LBox *b, int at, const char *t)
{
    char *c;
    if (at < 0 || at > b->n) at = b->n;
    if (b->n >= b->cap) {
        int nc = b->cap ? b->cap * 2 : 16;
        char **ns = (char **)realloc(b->s, nc * sizeof *ns);
        long *nd = (long *)realloc(b->data, nc * sizeof *nd);
        if (!ns || !nd) return LB_ERR;
        b->s = ns; b->data = nd; b->cap = nc;
    }
    c = (char *)malloc(strlen(t) + 1);
    if (!c) return LB_ERR;
    strcpy(c, t);
    memmove(b->s + at + 1, b->s + at, (b->n - at) * sizeof *b->s);
    memmove(b->data + at + 1, b->data + at, (b->n - at) * sizeof *b->data);
    b->s[at] = c; b->data[at] = 0;
    b->n++;
    if (b->sel >= at) b->sel++;
    return at;
}
static LRESULT FAR PASCAL lb_proc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    LBox *b = lb_of(h);
    int i;
    if (!b) return DefWindowProc(h, msg, w, l);
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        RECT r, row;
        HDC dc = BeginPaint(h, &ps);
        int ih;
        if (GetWindowLong(h, GWL_STYLE) & 0x8000L) SelectObject(dc, GetStockObject(ANSI_FIXED_FONT));
        ih = lb_ih(dc);
        GetClientRect(h, &r);
        FillRect(dc, &r, w32_sys_brush(COLOR_WINDOW));
        SetBkMode(dc, TRANSPARENT);
        for (i = b->top; i < b->n; i++) {
            row.left = 0; row.right = r.right; row.top = (i - b->top) * ih; row.bottom = row.top + ih;
            if (row.top >= r.bottom) break;
            if (i == b->sel) {
                FillRect(dc, &row, w32_sys_brush(COLOR_HIGHLIGHT));
                SetTextColor(dc, GetSysColor(COLOR_HIGHLIGHTTEXT));
            } else SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
            TextOut(dc, 3, row.top + 1, b->s[i], (int)strlen(b->s[i]));
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: lb_fix(b); return 0;
    case LB_ADDSTRING: case LB_INSERTSTRING: {
        int r = lb_insert(b, msg == LB_ADDSTRING ? b->n : (int)w, (const char *)l);
        lb_fix(b);
        return r;
    }
    case LB_DELETESTRING:
        if ((int)w < 0 || (int)w >= b->n) return LB_ERR;
        free(b->s[w]);
        memmove(b->s + w, b->s + w + 1, (b->n - w - 1) * sizeof *b->s);
        memmove(b->data + w, b->data + w + 1, (b->n - w - 1) * sizeof *b->data);
        b->n--;
        if (b->sel == (int)w) b->sel = -1; else if (b->sel > (int)w) b->sel--;
        lb_fix(b);
        return b->n;
    case LB_RESETCONTENT:
        for (i = 0; i < b->n; i++) free(b->s[i]);
        b->n = 0; b->sel = -1; b->top = 0;
        lb_fix(b);
        return 0;
    case LB_GETCOUNT: return b->n;
    case LB_GETCURSEL: return b->sel;
    case LB_SETCURSEL:
        b->sel = (int)w >= 0 && (int)w < b->n ? (int)w : -1;
        lb_fix(b);
        return b->sel >= 0 ? b->sel : LB_ERR;
    case LB_GETTEXT:
        if ((int)w < 0 || (int)w >= b->n) return LB_ERR;
        strcpy((char *)l, b->s[w]);
        return (LRESULT)strlen(b->s[w]);
    case LB_GETTEXTLEN: return (int)w >= 0 && (int)w < b->n ? (LRESULT)strlen(b->s[w]) : LB_ERR;
    case LB_GETTOPINDEX: return b->top;
    case LB_SETTOPINDEX: b->top = (int)w; lb_fix(b); return 0;
    case LB_GETITEMDATA: return (int)w >= 0 && (int)w < b->n ? b->data[w] : LB_ERR;
    case LB_SETITEMDATA: if ((int)w < 0 || (int)w >= b->n) return LB_ERR; b->data[w] = (long)l; return 0;
    case LB_FINDSTRING: {
        int n = (int)strlen((const char *)l);
        for (i = (int)w + 1; i < b->n; i++) if (!strnicmp(b->s[i], (const char *)l, n)) return i;
        return LB_ERR;
    }
    case WM_SETFOCUS: case WM_KILLFOCUS: return 0;
    case WM_GETDLGCODE: return 4;
    case WM_VSCROLL: {
        int t = b->top, rows, code = LOWORD(w);
        HDC dc = lb_dc(h);
        rows = lb_rows(b, dc);
        ReleaseDC(h, dc);
        if (code == SB_LINEUP) t--;
        else if (code == SB_LINEDOWN) t++;
        else if (code == SB_PAGEUP) t -= rows - 1;
        else if (code == SB_PAGEDOWN) t += rows - 1;
        else if (code == SB_THUMBTRACK || code == SB_THUMBPOSITION) t = (int)((unsigned)w >> 16);
        if (t > b->n - rows) t = b->n - rows;
        if (t < 0) t = 0;
        b->top = t;
        lb_fix(b);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        HDC dc = lb_dc(h);
        int idx = b->top + (short)HIWORD(l) / lb_ih(dc);
        DWORD now = GetTickCount();
        ReleaseDC(h, dc);
        SetFocus(h);
        if (idx >= b->n) return 0;
        if (idx == b->lastitem && now - b->lastclick < 700) { b->lastitem = -1; lb_notify(b, LBN_DBLCLK); return 0; }
        b->lastitem = idx; b->lastclick = now;
        if (idx != b->sel) { b->sel = idx; lb_fix(b); lb_notify(b, LBN_SELCHANGE); }
        return 0;
    }
    case WM_KEYDOWN: {
        int s = b->sel, rows;
        HDC dc = lb_dc(h);
        rows = lb_rows(b, dc);
        ReleaseDC(h, dc);
        if (w == VK_UP) s = s > 0 ? s - 1 : 0;
        else if (w == VK_DOWN) s = s < b->n - 1 ? s + 1 : s;
        else if (w == VK_HOME) s = 0;
        else if (w == VK_END) s = b->n - 1;
        else if (w == VK_PRIOR) s = s - rows + 1 > 0 ? s - rows + 1 : 0;
        else if (w == VK_NEXT) s = s + rows - 1 < b->n - 1 ? s + rows - 1 : b->n - 1;
        else if (w == VK_RETURN) { if (b->sel >= 0) lb_notify(b, LBN_DBLCLK); return 0; }
        else return DefWindowProc(h, msg, w, l);
        if (s != b->sel && s >= 0) { b->sel = s; lb_fix(b); lb_notify(b, LBN_SELCHANGE); }
        return 0;
    }
    case WM_DESTROY:
        for (i = 0; i < b->n; i++) free(b->s[i]);
        free(b->s); free(b->data);
        b->h = 0;
        return 0;
    }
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

/* ---- common controls: the status bar and the progress bar ---- */
#define SB_MAXP 4
static struct { HWND h; int n, right[SB_MAXP]; char text[SB_MAXP][64]; } sbars[4];
static int sb_of(HWND h, int make)
{
    int i, fr = -1;
    for (i = 0; i < 4; i++) { if (sbars[i].h == h) return i; if (!sbars[i].h && fr < 0) fr = i; }
    if (!make || fr < 0) return -1;
    memset(&sbars[fr], 0, sizeof sbars[fr]);
    sbars[fr].h = h; sbars[fr].n = 1; sbars[fr].right[0] = -1;
    return fr;
}
static LRESULT FAR PASCAL status_proc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    int k = sb_of(h, 1);
    if (k < 0) return DefWindowProc(h, msg, w, l);
    switch (msg) {
    case WM_SETTEXT: strncpy(sbars[k].text[0], (const char *)l, 63); sbars[k].text[0][63] = 0; InvalidateRect(h, 0, FALSE); return TRUE;
    case WM_GETTEXT: strncpy((char *)l, sbars[k].text[0], (size_t)w); return (LRESULT)strlen(sbars[k].text[0]);
    case 0x0401: {                                    /* SB_SETTEXT: part in the low byte of wParam */
        int p = (int)(w & 0xFF);
        if (p < 0 || p >= SB_MAXP) return FALSE;
        strncpy(sbars[k].text[p], (const char *)l, 63); sbars[k].text[p][63] = 0;
        InvalidateRect(h, 0, FALSE);
        return TRUE;
    }
    case 0x0404: {                                    /* SB_SETPARTS: w = count, l = int right edges (-1 = to the end) */
        const int *r = (const int *)l;
        int i;
        sbars[k].n = (int)w > SB_MAXP ? SB_MAXP : (int)w;
        for (i = 0; i < sbars[k].n; i++) sbars[k].right[i] = r[i];
        InvalidateRect(h, 0, TRUE);
        return TRUE;
    }
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        RECT c, p;
        int i, x = 0;
        HDC dc = BeginPaint(h, &ps);
        GetClientRect(h, &c);
        FillRect(dc, &c, w32_sys_brush(COLOR_BTNFACE));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, GetSysColor(COLOR_BTNTEXT));
        for (i = 0; i < sbars[k].n; i++) {
            int r = sbars[k].right[i] < 0 || i == sbars[k].n - 1 ? c.right : sbars[k].right[i];
            p.left = x + 1; p.right = r - 1; p.top = 2; p.bottom = c.bottom - 1;
            w32_draw_frame3d(dc, &p, 1);                   /* the sunken panel */
            TextOut(dc, p.left + 4, p.top + 1, sbars[k].text[i], (int)strlen(sbars[k].text[i]));
            x = r;
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_DESTROY: sbars[k].h = 0; return 0;
    }
    return DefWindowProc(h, msg, w, l);
}
static struct { HWND h; int lo, hi, pos, step; } pbars[4];
static int pb_of(HWND h)
{
    int i, fr = -1;
    for (i = 0; i < 4; i++) { if (pbars[i].h == h) return i; if (!pbars[i].h && fr < 0) fr = i; }
    if (fr < 0) return -1;
    pbars[fr].h = h; pbars[fr].lo = 0; pbars[fr].hi = 100; pbars[fr].pos = 0; pbars[fr].step = 10;
    return fr;
}
static LRESULT FAR PASCAL progress_proc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    int k = pb_of(h);
    if (k < 0) return DefWindowProc(h, msg, w, l);
    switch (msg) {
    case 0x0401: pbars[k].lo = (int)(short)LOWORD(l); pbars[k].hi = (int)(short)HIWORD(l); if (pbars[k].hi <= pbars[k].lo) pbars[k].hi = pbars[k].lo + 1; InvalidateRect(h, 0, FALSE); return 0;   /* PBM_SETRANGE */
    case 0x0402: pbars[k].pos = (int)w; InvalidateRect(h, 0, FALSE); return 0;                                         /* PBM_SETPOS */
    case 0x0403: pbars[k].pos += (int)w; InvalidateRect(h, 0, FALSE); return 0;                                        /* PBM_DELTAPOS */
    case 0x0408: return pbars[k].pos;                                                                                  /* PBM_GETPOS */
    case 0x0404: pbars[k].step = (int)w; return 0;                                                                     /* PBM_SETSTEP */
    case 0x0405: pbars[k].pos += pbars[k].step; if (pbars[k].pos > pbars[k].hi) pbars[k].pos = pbars[k].lo; InvalidateRect(h, 0, FALSE); return 0;   /* PBM_STEPIT */
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        RECT c, b;
        int range = pbars[k].hi - pbars[k].lo, pos = pbars[k].pos - pbars[k].lo, wd, x, n;
        HDC dc = BeginPaint(h, &ps);
        GetClientRect(h, &c);
        FillRect(dc, &c, w32_sys_brush(COLOR_BTNFACE));
        w32_draw_frame3d(dc, &c, 1);
        if (pos < 0) pos = 0;
        if (pos > range) pos = range;
        wd = c.right - c.left - 4;
        n = wd * pos / range;
        for (x = 0; x + 8 <= n; x += 10) {                 /* blocks 8 wide with a 2 pixel gap, as in Windows 95 */
            b.left = c.left + 2 + x; b.right = b.left + 8; b.top = c.top + 2; b.bottom = c.bottom - 2;
            FillRect(dc, &b, w32_sys_brush(COLOR_HIGHLIGHT));
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_DESTROY: pbars[k].h = 0; return 0;
    }
    return DefWindowProc(h, msg, w, l);
}
void w32_init_controls(void)
{
    static int done;
    if (done) return;
    done = 1;
    reg("BUTTON", button_proc, 0);
    reg("STATIC", static_proc, COLOR_BTNFACE + 1);
    reg("EDIT", edit_proc, COLOR_WINDOW + 1);
    reg("LISTBOX", lb_proc, COLOR_WINDOW + 1);
    reg("SCROLLBAR", stub_proc, 0);
    reg("msctls_statusbar32", status_proc, 0);
    reg("msctls_progress32", progress_proc, 0);
}
