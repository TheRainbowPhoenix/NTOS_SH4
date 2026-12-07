/* commdlg.h: the Win32 common dialog structures over Neptune's own file and colour dialogs (COMPAT.OBJ). */
#ifndef _COMMDLG_H
#define _COMMDLG_H
#include <windowsx.h>
typedef struct tagOPENFILENAME {
    DWORD lStructSize; HWND hwndOwner; HINSTANCE hInstance;
    LPCSTR lpstrFilter; LPSTR lpstrCustomFilter; DWORD nMaxCustFilter, nFilterIndex;
    LPSTR lpstrFile; DWORD nMaxFile; LPSTR lpstrFileTitle; DWORD nMaxFileTitle;
    LPCSTR lpstrInitialDir, lpstrTitle; DWORD Flags; WORD nFileOffset, nFileExtension;
    LPCSTR lpstrDefExt; LPARAM lCustData; LPVOID lpfnHook; LPCSTR lpTemplateName;
} OPENFILENAME, *LPOPENFILENAME;
#define OFN_READONLY 0x0001
#define OFN_OVERWRITEPROMPT 0x0002
#define OFN_HIDEREADONLY 0x0004
#define OFN_PATHMUSTEXIST 0x0800
#define OFN_FILEMUSTEXIST 0x1000
typedef struct tagCHOOSECOLOR {
    DWORD lStructSize; HWND hwndOwner; HWND hInstance; COLORREF rgbResult; COLORREF *lpCustColors; DWORD Flags;
    LPARAM lCustData; LPVOID lpfnHook; LPCSTR lpTemplateName;
} CHOOSECOLOR, *LPCHOOSECOLOR;
#define CC_RGBINIT 0x0001
#define CC_FULLOPEN 0x0002
#define CC_PREVENTFULLOPEN 0x0004
typedef struct tagCHOOSEFONT {
    DWORD lStructSize; HWND hwndOwner; HDC hDC; LOGFONT *lpLogFont; int iPointSize; DWORD Flags; COLORREF rgbColors;
    LPARAM lCustData; LPVOID lpfnHook; LPCSTR lpTemplateName; HINSTANCE hInstance; LPSTR lpszStyle; WORD nFontType;
    int nSizeMin, nSizeMax;
} CHOOSEFONT, *LPCHOOSEFONT;
#define CF_SCREENFONTS 0x0001
#define CF_EFFECTS 0x0100
#define CF_INITTOLOGFONTSTRUCT 0x0040
#define CF_FORCEFONTEXIST 0x10000
#define SCREEN_FONTTYPE 0x2000
#define MB_ICONSTOP 0x10
#define CDERR_DIALOGFAILURE 0xFFFF
BOOL GetOpenFileName(OPENFILENAME *o);
BOOL GetSaveFileName(OPENFILENAME *o);
BOOL ChooseColor(CHOOSECOLOR *c);
BOOL ChooseFont(CHOOSEFONT *c);
DWORD CommDlgExtendedError(void);
#endif
