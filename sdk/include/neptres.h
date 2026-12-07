#ifndef _NEPTRES_H
#define _NEPTRES_H
/* resource and indirect-dialog calls (windowsx.h includes this; kept out of windows.h to save the device compiler's name pool) */
typedef struct { DWORD dtStyle, dtExtStyle; WORD dtItemCount; SHORT dtX, dtY, dtCX, dtCY; } DLGTEMPLATE;
typedef const DLGTEMPLATE *LPCDLGTEMPLATE, *LPCDLGTEMPLATEA;
typedef HANDLE HRSRC;
HWND CreateDialogIndirect(HINSTANCE inst, LPCDLGTEMPLATE t, HWND owner, DLGPROC proc);
int DialogBoxIndirect(HINSTANCE inst, LPCDLGTEMPLATE t, HWND owner, DLGPROC proc);
typedef HANDLE HRSRC;
HRSRC FindResource(HINSTANCE inst, LPCSTR name, LPCSTR type);
HGLOBAL LoadResource(HINSTANCE inst, HRSRC r);
LPVOID LockResource(HGLOBAL h);
BOOL FreeResource(HGLOBAL h);
DWORD SizeofResource(HINSTANCE inst, HRSRC r);
#define UnlockResource(h) (0)
/* resource types in Neptune's tables */
#define RT_MENU ((LPCSTR)1)
#define RT_DIALOG ((LPCSTR)2)
#define RT_STRING ((LPCSTR)3)
#define RT_ICON ((LPCSTR)4)
#define RT_BITMAP ((LPCSTR)5)
HWND CreatePageDialog(HINSTANCE inst, LPCSTR name, HWND parent, int x, int y, DLGPROC proc, LPARAM init, int *pw, int *ph);
#ifndef MAX_PATH
#define MAX_PATH 260
#endif
#ifndef TEXT
#define TEXT(s) s
typedef char TCHAR;
typedef char *LPTSTR;
typedef const char *LPCTSTR;
#endif
#define CreateDialogParam(i, n, o, p, x) CreateDialog(i, n, o, p)
#endif
