/* compat.c: Win16 / Win32 calls the Borland samples use, over what Neptune has (GlobalAlloc, _lopen, DlgDirList, GetOpenFileName ...).
 * Not part of WINRT.RSP: CC.C links COMPAT.OBJ when a source includes windowsx.h, commdlg.h or shellapi.h. */
#include "w32.h"
#include <windowsx.h>
#include <commdlg.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <io.h>
#include <dir.h>

HGLOBAL GlobalAlloc(UINT flags, DWORD n) { return (HGLOBAL)(flags & GMEM_ZEROINIT ? calloc(1, n ? n : 1) : malloc(n ? n : 1)); }   /* a handle is the pointer */
void *GlobalLock(HGLOBAL h) { return (void *)h; }
BOOL GlobalUnlock(HGLOBAL h) { return FALSE; }
HGLOBAL GlobalFree(HGLOBAL h) { free((void *)h); return 0; }

HFILE _lopen(LPCSTR name, int mode) { int f = open(name, mode == 1 ? O_WRONLY : mode == 2 ? O_RDWR : O_RDONLY); return f < 0 ? HFILE_ERROR : f; }
HFILE _lcreat(LPCSTR name, int attr) { int f = open(name, O_WRONLY | O_CREAT | O_TRUNC); return f < 0 ? HFILE_ERROR : f; }
UINT _lread(HFILE f, void *buf, UINT n) { int r = read(f, buf, n); return r < 0 ? (UINT)HFILE_ERROR : (UINT)r; }
UINT _lwrite(HFILE f, const void *buf, UINT n) { int r = write(f, buf, n); return r < 0 ? (UINT)HFILE_ERROR : (UINT)r; }
long _llseek(HFILE f, long off, int origin) { return lseek(f, off, origin); }
HFILE _lclose(HFILE f) { return close(f) < 0 ? HFILE_ERROR : 0; }

UINT GetDlgItemText(HWND dlg, int id, LPSTR buf, int max) { HWND c = GetDlgItem(dlg, id); if (!c) { if (max > 0) buf[0] = 0; return 0; } return (UINT)GetWindowText(c, buf, max); }
BOOL SetDlgItemText(HWND dlg, int id, LPCSTR text) { HWND c = GetDlgItem(dlg, id); if (!c) return FALSE; SendMessage(c, WM_SETTEXT, 0, (LPARAM)text); return TRUE; }
LRESULT SendDlgItemMessage(HWND dlg, int id, UINT msg, WPARAM w, LPARAM l) { HWND c = GetDlgItem(dlg, id); return c ? SendMessage(c, msg, w, l) : 0; }
UINT GetDlgItemInt(HWND dlg, int id, BOOL *ok, BOOL sign) { char b[24]; GetDlgItemText(dlg, id, b, sizeof b); if (ok) *ok = b[0] != 0; return (UINT)atoi(b); }
BOOL SetDlgItemInt(HWND dlg, int id, UINT v, BOOL sign) { char b[24]; if (sign) sprintf(b, "%d", (int)v); else sprintf(b, "%u", v); return SetDlgItemText(dlg, id, b); }

/* the drives Neptune has: C: (the system volume) and H: (the files of the host system); anything else is "no root directory" (1)
   on a letter that is not there, so that programs that scan A: to Z: (FFIND) list only the real ones */
UINT GetDriveType(LPCSTR root)
{
    int c = root ? root[0] : 0;
    if (c >= 'a' && c <= 'z') c -= 32;
    if (c == 'C') return DRIVE_FIXED;
    if (c == 'H') return DRIVE_CDROM;
    return 0;
}
DWORD GetFileAttributes(LPCSTR path)
{
    struct ffblk f;
    char p[80];
    int n = (int)strlen(path);
    if (n > 78) return (DWORD)-1;
    strcpy(p, path);
    while (n > 3 && (p[n - 1] == '\\' || p[n - 1] == '/')) p[--n] = 0;
    if (n <= 3 && p[n - 1] == '\\') return FILE_ATTRIBUTE_DIRECTORY;           /* a drive root */
    if (findfirst(p, &f, 0x10 | 0x07) != 0) return (DWORD)-1;
    return (DWORD)(f.ff_attrib & 0x10 ? FILE_ATTRIBUTE_DIRECTORY : 0x20);
}
BOOL MessageBeep(UINT type) { return TRUE; }
HCURSOR SetCursor(HCURSOR c) { return 0; }
void DragAcceptFiles(HWND h, BOOL accept) { }
UINT DragQueryFile(HDROP d, UINT i, LPSTR buf, UINT n) { return 0; }
void DragFinish(HDROP d) { }
BOOL DragQueryPoint(HDROP d, POINT *p) { p->x = p->y = 0; return FALSE; }

/* DlgDirList: fill a list box with the files of a directory (and [subdirectories] and [-x-] drives), show the directory in a static */
int DlgDirList(HWND dlg, LPSTR path, int idList, int idStatic, UINT flags)
{
    HWND lb = GetDlgItem(dlg, idList);
    char mask[80], dirp[80], *sl, line[24];
    struct ffblk f;
    int r;
    if (!lb) return 0;
    strncpy(dirp, path ? path : "*.*", 79); dirp[79] = 0;
    {                                                                 /* only a search path, a directory or a drive is a list request: a file name is not */
        int n = (int)strlen(dirp);
        int wild = strchr(dirp, '*') || strchr(dirp, '?');
        int tail = n > 0 && (dirp[n - 1] == '\\' || dirp[n - 1] == ':');
        if (!wild && !tail && !(GetFileAttributes(dirp) & FILE_ATTRIBUTE_DIRECTORY) ) return 0;
        if (!wild && !tail && n < 76) strcat(dirp, "\\*.*");
        else if (!wild && tail) strcat(dirp, "*.*");
    }
    sl = strrchr(dirp, '\\');
    if (!sl) sl = strrchr(dirp, '/');
    if (sl) { strcpy(mask, sl + 1); if (sl == dirp || sl[-1] == ':') sl[1] = 0; else *sl = 0; if (dirp[0]) chdir(dirp); }
    else if (strchr(dirp, ':') == dirp + 1 && dirp[2] == 0) { mask[0] = 0; }
    else strcpy(mask, dirp);
    if (!mask[0]) strcpy(mask, "*.*");
    if (path) strcpy(path, mask);                                     /* callers show what is left of the name */
    SendMessage(lb, LB_RESETCONTENT, 0, 0);
    r = findfirst(mask, &f, 0x07);
    while (r == 0) { if (!(f.ff_attrib & 0x10)) SendMessage(lb, LB_ADDSTRING, 0, (LPARAM)f.ff_name); r = findnext(&f); }
    if (flags & DDL_DIRECTORY) {
        r = findfirst("*.*", &f, 0x10);
        while (r == 0) { if ((f.ff_attrib & 0x10) && strcmp(f.ff_name, ".")) { sprintf(line, "[%s]", f.ff_name); SendMessage(lb, LB_ADDSTRING, 0, (LPARAM)line); } r = findnext(&f); }
    }
    if (flags & DDL_DRIVES) { SendMessage(lb, LB_ADDSTRING, 0, (LPARAM)"[-c-]"); SendMessage(lb, LB_ADDSTRING, 0, (LPARAM)"[-h-]"); }
    if (idStatic) { char cwd[80]; if (getcwd(cwd, sizeof cwd)) SetDlgItemText(dlg, idStatic, cwd); }
    return 1;
}
BOOL DlgDirSelectEx(HWND dlg, LPSTR out, int max, int idList)
{
    HWND lb = GetDlgItem(dlg, idList);
    char t[40];
    int i = lb ? (int)SendMessage(lb, LB_GETCURSEL, 0, 0) : -1, n;
    if (i < 0) { if (max > 0) out[0] = 0; return FALSE; }
    SendMessage(lb, LB_GETTEXT, i, (LPARAM)t);
    n = (int)strlen(t);
    if (t[0] == '[' && t[n - 1] == ']') {                               /* a directory: "name\" ; a drive: "c:" */
        t[n - 1] = 0;
        if (t[1] == '-') { out[0] = t[2]; out[1] = ':'; out[2] = 0; }
        else { strncpy(out, t + 1, max - 2); out[max - 2] = 0; strcat(out, "\\"); }
        return TRUE;
    }
    strncpy(out, t, max - 1); out[max - 1] = 0;
    return FALSE;
}

/* the common dialogs over FileDialog / PickColor: lpstrFilter is "Text\0*.txt\0All\0*.*\0\0" */
static BOOL ofn(OPENFILENAME *o, int save)
{
    char flt[64] = "", path[260];
    const char *f = o->lpstrFilter;
    int idx = (int)o->nFilterIndex > 0 ? (int)o->nFilterIndex : 1;
    if (f) while (*f && --idx > 0) { f += strlen(f) + 1; f += strlen(f) + 1; }
    if (f && *f) { f += strlen(f) + 1; strncpy(flt, f, 63); flt[63] = 0; }
    strncpy(path, o->lpstrFile ? o->lpstrFile : "", sizeof path - 1); path[sizeof path - 1] = 0;
    if (!FileDialog(o->hwndOwner, o->lpstrTitle ? o->lpstrTitle : (save ? "Save As" : "Open"), path, sizeof path, flt, save)) return FALSE;
    if (o->lpstrFile) { strncpy(o->lpstrFile, path, o->nMaxFile ? o->nMaxFile - 1 : 0); o->lpstrFile[o->nMaxFile ? o->nMaxFile - 1 : 0] = 0; }
    {
        char *b = strrchr(path, '\\');
        o->nFileOffset = (WORD)(b ? b - path + 1 : 0);
        if (o->lpstrFileTitle) { strncpy(o->lpstrFileTitle, path + o->nFileOffset, o->nMaxFileTitle ? o->nMaxFileTitle - 1 : 0); o->lpstrFileTitle[o->nMaxFileTitle ? o->nMaxFileTitle - 1 : 0] = 0; }
    }
    return TRUE;
}
BOOL GetOpenFileName(OPENFILENAME *o) { return ofn(o, 0); }
BOOL GetSaveFileName(OPENFILENAME *o) { return ofn(o, 1); }
BOOL ChooseColor(CHOOSECOLOR *c)
{
    COLORREF col = (c->Flags & CC_RGBINIT) ? c->rgbResult : 0;
    if (!PickColor(c->hwndOwner, &col)) return FALSE;
    c->rgbResult = col;
    return TRUE;
}
static DWORD cd_err;
BOOL ChooseFont(CHOOSEFONT *c)       /* the screen has one face (the 8 x 12 fixed font), so there is nothing to choose: report it */
{
    if (c->lpLogFont) { memset(c->lpLogFont, 0, sizeof(LOGFONT)); c->lpLogFont->lfHeight = 12; c->lpLogFont->lfWeight = FW_NORMAL; c->lpLogFont->lfPitchAndFamily = FIXED_PITCH; strcpy(c->lpLogFont->lfFaceName, "Fixed"); }
    c->iPointSize = 90; c->nFontType = SCREEN_FONTTYPE;
    MessageBox(c->hwndOwner, "This screen has one font: Fixed 8 x 12.", "Font", MB_OK);
    return TRUE;
}
DWORD CommDlgExtendedError(void) { return cd_err; }

/* ---- bits the Win32 SDK samples use that the screen or the system do not really have ---- */
static const int sine16[17] = { 0, 25, 50, 74, 98, 121, 142, 162, 181, 198, 213, 226, 237, 245, 251, 255, 256 };
static int sn64(int i)                          /* sine of i/64 of a turn, scaled by 256 */
{
    int q, k;
    i &= 63; q = i >> 4; k = i & 15;
    return q == 0 ? sine16[k] : q == 1 ? sine16[16 - k] : q == 2 ? -sine16[k] : -sine16[16 - k];
}
static int ang64(int u, int v)                  /* the vertex direction (cos, -sin) that points most nearly along (u, v) */
{
    int i, best = 0, bd = -0x7FFFFFFF;
    for (i = 0; i < 64; i++) {
        int d = u * sn64(i + 16) - v * sn64(i);
        if (d > bd) { bd = d; best = i; }
    }
    return best;
}
BOOL Arc(HDC dc, int l, int t, int r, int b, int xs, int ys, int xe, int ye)
{
    int cx = (l + r) / 2, cy = (t + b) / 2, rx = (r - l) / 2, ry = (b - t) / 2, s, e, n, i;
    if (rx <= 0 || ry <= 0) return FALSE;
    s = ang64((xs - cx) * 256 / rx, (ys - cy) * 256 / ry);
    e = ang64((xe - cx) * 256 / rx, (ye - cy) * 256 / ry);
    n = (e - s) & 63;
    if (!n) n = 64;
    for (i = 0; i <= n; i++) {
        int x = cx + rx * sn64(s + i + 16) / 256, y = cy - ry * sn64(s + i) / 256;
        if (i == 0) MoveToEx(dc, x, y, 0); else LineTo(dc, x, y);
    }
    return TRUE;
}
LRESULT DefFrameProc(HWND h, HWND client, UINT msg, WPARAM w, LPARAM l) { return DefWindowProc(h, msg, w, l); }
LRESULT DefMDIChildProc(HWND h, UINT msg, WPARAM w, LPARAM l) { return DefWindowProc(h, msg, w, l); }
DWORD GetFileVersionInfoSize(LPCSTR name, DWORD *handle) { if (handle) *handle = 0; return 0; }     /* no version resources */
BOOL GetFileVersionInfo(LPCSTR name, DWORD handle, DWORD len, void *data) { return FALSE; }
BOOL VerQueryValue(const void *block, LPCSTR sub, void **buf, UINT *len) { return FALSE; }
BOOL Pie(HDC dc, int l, int t, int r, int b, int xs, int ys, int xe, int ye)    /* the outline only: no fill */
{
    int cx = (l + r) / 2, cy = (t + b) / 2;
    Arc(dc, l, t, r, b, xs, ys, xe, ye);
    MoveToEx(dc, xe, ye, 0); LineTo(dc, cx, cy); LineTo(dc, xs, ys);
    return TRUE;
}
BOOL Chord(HDC dc, int l, int t, int r, int b, int xs, int ys, int xe, int ye)
{
    Arc(dc, l, t, r, b, xs, ys, xe, ye);
    MoveToEx(dc, xe, ye, 0); LineTo(dc, xs, ys);
    return TRUE;
}
LRESULT DefDlgProc(HWND h, UINT msg, WPARAM w, LPARAM l) { return DefWindowProc(h, msg, w, l); }
DWORD GetModuleFileName(HINSTANCE inst, char *buf, DWORD n) { if (n) buf[0] = 0; return 0; }
int MulDiv(int a, int b, int c) { return c ? (int)(((long)a * b + (c > 0 ? c / 2 : -(c / 2))) / c) : -1; }
BOOL CheckRadioButton(HWND dlg, int first, int last, int check)
{
    int id;
    for (id = first; id <= last; id++) SendDlgItemMessage(dlg, id, BM_SETCHECK, id == check, 0);
    return TRUE;
}
