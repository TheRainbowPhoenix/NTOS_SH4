/* psheet.c: PropertySheet() -- tabbed property sheets and wizards (Windows 95 API) over the Neptune dialog resources.
 * Pages are the dialog resources of the program shown as child windows ("NeptunePage", res.c); a page is created the first time it
 * is shown and gets WM_INITDIALOG with its PROPSHEETPAGE.  Notifications go to the page as WM_NOTIFY(NMHDR) and the answer
 * comes back through the page's DWL_MSGRESULT.  One sheet at a time (it is modal). */
#include <windows.h>
#include "prsht.h"
#include <string.h>

#define MAXPG 16
#define ID_BACK 0x3023
#define ID_NEXT 0x3024
#define ID_FINISH 0x3025
#define ID_TAB 0x3020

static HWND sh, tab, bback, bnext, bfinish, bcancel, bok;
static HWND pgw[MAXPG];
static int npg, cur, wizard, done, result, wbtn;
static const PROPSHEETPAGE *psp0;
static int pgw_w, pgw_h, pg_x, pg_y;

static const PROPSHEETPAGE *page(int i) { return (const PROPSHEETPAGE *)((const char *)psp0 + (long)i * (long)psp0->dwSize); }

/* send a notification to page i; returns the page's DWL_MSGRESULT (0 when the page does not handle it) */
static long notify(int i, UINT code)
{
    NMHDR n;
    if (i < 0 || i >= npg || !pgw[i]) return 0;
    n.hwndFrom = sh; n.idFrom = 0; n.code = code;
    SetWindowLong(pgw[i], DWL_MSGRESULT, 0);
    if (!SendMessage(pgw[i], WM_NOTIFY, 0, (LPARAM)&n)) return 0;
    return GetWindowLong(pgw[i], DWL_MSGRESULT);
}
static void make_page(int i)
{
    int w, h;
    const PROPSHEETPAGE *p = page(i);
    if (pgw[i]) return;
    pgw[i] = CreatePageDialog(p->hInstance, p->DUMMYUNIONNAME.pszTemplate, sh, pg_x, pg_y, p->pfnDlgProc, (LPARAM)p, &w, &h);
}
static void buttons(int flags)
{
    wbtn = flags;
    EnableWindow(bback, (flags & PSWIZB_BACK) != 0);
    EnableWindow(bnext, (flags & PSWIZB_NEXT) != 0);
    if (flags & (PSWIZB_FINISH | PSWIZB_DISABLEDFINISH)) {
        ShowWindow(bnext, SW_HIDE); ShowWindow(bfinish, SW_SHOWNORMAL);
        EnableWindow(bfinish, (flags & PSWIZB_FINISH) != 0);
    } else { ShowWindow(bfinish, SW_HIDE); ShowWindow(bnext, SW_SHOWNORMAL); }
}
/* show page i (the old one is asked first with PSN_KILLACTIVE); returns 0 when the old page refused */
static int select_page(int i)
{
    int j;
    if (i < 0 || i >= npg) return 0;
    if (i != cur && pgw[cur] && notify(cur, PSN_KILLACTIVE)) return 0;     /* a page that answers TRUE (invalid input) stays */
    make_page(i);
    for (j = 0; j < npg; j++) if (pgw[j]) ShowWindow(pgw[j], j == i ? SW_SHOWNORMAL : SW_HIDE);
    cur = i;
    if (wizard) buttons(PSWIZB_NEXT | (i > 0 ? PSWIZB_BACK : 0));          /* until the page says otherwise in PSN_SETACTIVE */
    else if (tab) SendMessage(tab, TCM_SETCURSEL, i, 0);
    if (notify(i, PSN_SETACTIVE) < 0) { }                                   /* -1 would mean "go to another page"; keep this one */
    return 1;
}
static void finish(int ok)
{
    int j;
    if (ok) {
        if (!wizard) {
            if (notify(cur, PSN_KILLACTIVE)) return;
            for (j = 0; j < npg; j++) notify(j, PSN_APPLY);
        }
        result = 1;
    } else {
        if (notify(cur, PSN_QUERYCANCEL)) return;
        for (j = 0; j < npg; j++) notify(j, PSN_RESET);
        result = 0;
    }
    done = 1;
    PostMessage(sh, WM_NULL, 0, 0);
}
static LRESULT FAR PASCAL sheet_proc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_COMMAND: {
        int id = LOWORD(w), code = HIWORD(w);
        if (id == ID_TAB && code == TCN_SELCHANGE) {
            int i = (int)SendMessage(tab, TCM_GETCURSEL, 0, 0);
            if (!select_page(i)) SendMessage(tab, TCM_SETCURSEL, cur, 0);     /* refused: back to the old tab */
            return 0;
        }
        if (id == ID_BACK) {
            long r = notify(cur, PSN_WIZBACK);
            if (r == -1) return 0;
            select_page(r > 0 ? (int)r - 1 : cur - 1);
            return 0;
        }
        if (id == ID_NEXT) {
            long r = notify(cur, PSN_WIZNEXT);
            if (r == -1) return 0;
            select_page(r > 0 ? (int)r - 1 : cur + 1);
            return 0;
        }
        if (id == ID_FINISH) {
            if (notify(cur, PSN_WIZFINISH) == 0) finish(1);
            return 0;
        }
        if (id == IDOK) { finish(1); return 0; }
        if (id == IDCANCEL) { finish(0); return 0; }
        return 0;
    }
    case PSM_SETWIZBUTTONS: buttons((int)l); return 0;
    case PSM_SETCURSEL: select_page((int)w); return 0;
    case PSM_PRESSBUTTON:
        SendMessage(h, WM_COMMAND, w == PSBTN_BACK ? ID_BACK : w == PSBTN_NEXT ? ID_NEXT : w == PSBTN_FINISH ? ID_FINISH : w == PSBTN_OK ? IDOK : IDCANCEL, 0);
        return 0;
    case PSM_SETFINISHTEXT: SetWindowText(bfinish, (LPCSTR)l); ShowWindow(bfinish, SW_SHOWNORMAL); ShowWindow(bnext, SW_HIDE); return 0;
    case WM_CLOSE: finish(0); return 0;
    }
    return DefWindowProc(h, msg, w, l);
}

int PropertySheet(LPCPROPSHEETHEADER psh)
{
    static int registered;
    WNDCLASS wc;
    RECT r, cr;
    MSG m;
    TEXTMETRIC tm;
    HDC dc;
    int i, sw = GetSystemMetrics(SM_CXSCREEN), sch = GetSystemMetrics(SM_CYWORK), w, hh, bw, bh, th, maxw = 0, maxh = 0, tabh = 0, x, y, cw, ch;
    if (!psh || !(psh->dwFlags & PSH_PROPSHEETPAGE) || !psh->nPages || psh->nPages > MAXPG) return -1;
    InitCommonControls();
    if (!registered) {
        wc.style = 0; wc.lpfnWndProc = sheet_proc; wc.cbClsExtra = wc.cbWndExtra = 0; wc.hInstance = 0; wc.hIcon = 0; wc.hCursor = 0;
        wc.hbrBackground = COLOR_BTNFACE + 1; wc.lpszMenuName = 0; wc.lpszClassName = "NeptuneSheet";
        RegisterClass(&wc);
        registered = 1;
    }
    psp0 = psh->DUMMYUNIONNAME3.ppsp;
    npg = (int)psh->nPages; wizard = (psh->dwFlags & PSH_WIZARD) != 0;
    memset(pgw, 0, sizeof pgw);
    for (i = 0; i < npg; i++) {                                     /* the sheet is as large as its largest page */
        int pw = 0, ph = 0;
        const DLGRES *d = (const DLGRES *)FindResource(page(i)->hInstance, page(i)->DUMMYUNIONNAME.pszTemplate, RT_DIALOG);
        if (d) { d = (const DLGRES *)LoadResource(0, (HRSRC)(long)d); }
        if (d) { pw = d->cx; ph = d->cy - 26; }
        if (pw > maxw) maxw = pw;
        if (ph > maxh) maxh = ph;
    }
    dc = GetDC(0); GetTextMetrics(dc, &tm); ReleaseDC(0, dc);
    th = tm.tmHeight; bh = th + 8; bw = 9 * tm.tmAveCharWidth;
    if (!wizard) tabh = th + 14;
    w = maxw + 16; if (w < 3 * bw + 32) w = 3 * bw + 32;
    if (w > sw) w = sw;
    hh = maxh + tabh + bh + 4 * 4 + 22 + 12;                       /* page, tabs, buttons, gaps, caption and frame */
    if (hh > sch) hh = sch;
    sh = CreateWindowEx(WS_EX_DLGMODALFRAME, "NeptuneSheet", psh->pszCaption ? psh->pszCaption : "", WS_POPUP | WS_CAPTION | WS_SYSMENU,
                        (sw - w) / 2, (sch - hh) / 2, w, hh, 0, 0, 0, 0);
    if (!sh) return -1;
    GetClientRect(sh, &cr);
    cw = cr.right - cr.left; ch = cr.bottom - cr.top;
    pg_x = (cw - maxw) / 2; if (pg_x < 0) pg_x = 0;
    tab = 0;
    if (!wizard) {
        TCITEM it;
        tab = CreateWindow(WC_TABCONTROL, "", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 4, 4, cw - 8, ch - bh - 20, sh, (HMENU)ID_TAB, 0, 0);
        for (i = 0; i < npg; i++) {
            it.mask = 1; it.pszText = page(i)->pszTitle ? page(i)->pszTitle : "Page"; it.cchTextMax = 0; it.iImage = -1; it.lParam = i;
            SendMessage(tab, TCM_INSERTITEM, i, (LPARAM)&it);
        }
        r.left = 4; r.top = 4; r.right = cw - 4; r.bottom = ch - bh - 16;
        SendMessage(tab, TCM_ADJUSTRECT, 0, (LPARAM)&r);
        pg_x = r.left; pg_y = r.top;
    } else pg_y = 6;
    y = ch - bh - 6;
    x = cw - 3 * (bw + 6) - 2;
    if (wizard) {
        bback = CreateWindow("BUTTON", "< Back", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, x, y, bw, bh, sh, (HMENU)ID_BACK, 0, 0);
        bnext = CreateWindow("BUTTON", "Next >", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, x + bw + 6, y, bw, bh, sh, (HMENU)ID_NEXT, 0, 0);
        bfinish = CreateWindow("BUTTON", "Finish", WS_CHILD | WS_TABSTOP | BS_DEFPUSHBUTTON, x + bw + 6, y, bw, bh, sh, (HMENU)ID_FINISH, 0, 0);
        bcancel = CreateWindow("BUTTON", "Cancel", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, x + 2 * (bw + 6), y, bw, bh, sh, (HMENU)IDCANCEL, 0, 0);
    } else {
        bok = CreateWindow("BUTTON", "OK", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, cw - 2 * (bw + 6) - 2, y, bw, bh, sh, (HMENU)IDOK, 0, 0);
        bcancel = CreateWindow("BUTTON", "Cancel", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, cw - (bw + 6) - 2, y, bw, bh, sh, (HMENU)IDCANCEL, 0, 0);
        bback = bnext = bfinish = 0;
    }
    done = 0; result = 0; cur = 0;
    pgw_w = maxw; pgw_h = maxh;
    ShowWindow(sh, SW_SHOWNORMAL);
    if (psh->hwndParent) EnableWindow(psh->hwndParent, FALSE);
    select_page(psh->DUMMYUNIONNAME2.nStartPage < (UINT)npg ? (int)psh->DUMMYUNIONNAME2.nStartPage : 0);
    while (!done && IsWindow(sh) && GetMessage(&m, 0, 0, 0)) { TranslateMessage(&m); DispatchMessage(&m); }
    if (psh->hwndParent) EnableWindow(psh->hwndParent, TRUE);
    for (i = 0; i < npg; i++) if (pgw[i] && IsWindow(pgw[i])) DestroyWindow(pgw[i]);
    if (IsWindow(sh)) DestroyWindow(sh);
    sh = 0;
    (void)bok; (void)pgw_w; (void)pgw_h;
    return result;
}
