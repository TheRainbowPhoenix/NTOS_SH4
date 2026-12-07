/* winext.h: the Win32 names a Windows 95 SDK sample expects from <windows.h> and Neptune keeps out of the core header (types and constants
 * only, no code).  windows.h includes it unless the program defines WIN32_LEAN_AND_MEAN. */
#ifndef _WINEXT_H
#define _WINEXT_H
#ifndef WM_NOTIFY
#define WM_NOTIFY 0x004E
#endif
#ifndef _NMHDR_DEFINED
#define _NMHDR_DEFINED
typedef struct tagNMHDR { HWND hwndFrom; UINT idFrom; UINT code; } NMHDR, *LPNMHDR;
#endif
#define NM_FIRST 0
#define NM_OUTOFMEMORY (NM_FIRST - 1)
#define NM_CLICK (NM_FIRST - 2)
#define NM_DBLCLK (NM_FIRST - 3)
#define NM_RETURN (NM_FIRST - 4)
#define NM_RCLICK (NM_FIRST - 5)
#define NM_SETFOCUS (NM_FIRST - 7)
#define NM_KILLFOCUS (NM_FIRST - 8)
#ifndef WM_GETMINMAXINFO
#define WM_GETMINMAXINFO 0x0024
#endif
typedef struct tagMINMAXINFO { POINT ptReserved, ptMaxSize, ptMaxPosition, ptMinTrackSize, ptMaxTrackSize; } MINMAXINFO, *LPMINMAXINFO;
#ifndef WM_MEASUREITEM
#define WM_MEASUREITEM 0x002C
#endif
#ifndef WM_DRAWITEM
#define WM_DRAWITEM 0x002B
#endif
typedef struct tagMEASUREITEMSTRUCT { UINT CtlType, CtlID, itemID, itemWidth, itemHeight; DWORD itemData; } MEASUREITEMSTRUCT, *LPMEASUREITEMSTRUCT;
typedef struct tagDRAWITEMSTRUCT { UINT CtlType, CtlID, itemID, itemAction, itemState; HWND hwndItem; HDC hDC; RECT rcItem; DWORD itemData; } DRAWITEMSTRUCT, *LPDRAWITEMSTRUCT;
#ifndef TPM_LEFTALIGN
#define TPM_LEFTALIGN 0
#define TPM_CENTERALIGN 4
#define TPM_RIGHTALIGN 8
#define TPM_LEFTBUTTON 0
#define TPM_RIGHTBUTTON 2
#define TPM_NONOTIFY 0x80
#define TPM_RETURNCMD 0x100
#endif
#ifndef MB_ICONINFORMATION
#define MB_ICONINFORMATION 0x0040
#endif
#ifndef MB_ICONSTOP
#define MB_ICONSTOP 0x0010
#endif
#ifndef GMEM_MOVEABLE
#define GMEM_FIXED 0
#define GMEM_MOVEABLE 2
#define GMEM_ZEROINIT 0x40
#define GHND 0x42
#define GPTR 0x40
#endif
#define HEAP_ZERO_MEMORY 8
#define HEAP_NO_SERIALIZE 1
#ifndef CF_TEXT
#define CF_TEXT 1
#define CF_BITMAP 2
#define CF_OEMTEXT 7
#endif
#define FR_DOWN 1
#define FR_WHOLEWORD 2
#define FR_MATCHCASE 4
#define FR_FINDNEXT 8
#define FR_REPLACE 16
#define FR_REPLACEALL 32
#define FR_DIALOGTERM 64
#define FINDMSGSTRING "commdlg_FindReplace"
typedef struct tagSYSTEMTIME { WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds; } SYSTEMTIME, *LPSYSTEMTIME;
typedef DWORD (*LPTHREAD_START_ROUTINE)(LPVOID);
typedef struct tagDOCINFO { int cbSize; LPCSTR lpszDocName, lpszOutput, lpszDatatype; DWORD fwType; } DOCINFO, *LPDOCINFO;
#define LVNI_ALL 0
#define LVNI_FOCUSED 1
#define LVNI_SELECTED 2
#define TCS_TOOLTIPS 0x4000
#define TCS_TABS 0
#define TCS_BUTTONS 0x0100
#define TCS_MULTILINE 0x0200
#define TCS_FIXEDWIDTH 0x0400
#define TCS_FOCUSONBUTTONDOWN 0x1000
#define TCS_FOCUSNEVER 0x8000
typedef struct tagNMLISTVIEW { NMHDR hdr; int iItem, iSubItem; UINT uNewState, uOldState, uChanged; POINT ptAction; LPARAM lParam; } NMLISTVIEW, *LPNMLISTVIEW;
#ifndef USHORT_DEFINED
#define USHORT_DEFINED
typedef unsigned short USHORT;
#endif
#define CREATE_SUSPENDED 4
#define TPM_TOPALIGN 0
#define TPM_VCENTERALIGN 0x10
#define TPM_BOTTOMALIGN 0x20
#define ODA_DRAWENTIRE 1
#define ODA_SELECT 2
#define ODA_FOCUS 4
#define ODS_SELECTED 1
#define ODS_GRAYED 2
#define ODS_DISABLED 4
#define ODS_CHECKED 8
#define ODS_FOCUS 16
#define ODT_MENU 1
#define ODT_LISTBOX 2
#define ODT_COMBOBOX 3
#define ODT_BUTTON 4
#ifndef MF_ENABLED
#define MF_ENABLED 0
#define MF_GRAYED 1
#define MF_DISABLED 2
#define MF_UNCHECKED 0
#define MF_CHECKED 8
#define MF_STRING 0
#define MF_BYCOMMAND 0
#define MF_BYPOSITION 0x400
#define MF_SEPARATOR 0x800
#define MF_POPUP 0x10
#define MF_OWNERDRAW 0x100
#endif
#define MFT_STRING 0
#define MFT_SEPARATOR 0x800
#define MFT_OWNERDRAW 0x100
#define MFT_RIGHTJUSTIFY 0x4000
#define MFS_ENABLED 0
#define MFS_GRAYED 3
#define MFS_CHECKED 8
#define MIIM_STATE 1
#define MIIM_ID 2
#define MIIM_SUBMENU 4
#define MIIM_CHECKMARKS 8
#define MIIM_TYPE 0x10
#define MIIM_DATA 0x20
typedef struct tagMENUITEMINFO { UINT cbSize, fMask, fType, fState, wID; HMENU hSubMenu; HBITMAP hbmpChecked, hbmpUnchecked; DWORD dwItemData; LPSTR dwTypeData; UINT cch; } MENUITEMINFO, *LPMENUITEMINFO;
#ifndef EM_GETLINE
#define EM_GETLINE 0x00C4
#define EM_GETLINECOUNT 0x00BA
#define EM_LINEINDEX 0x00BB
#define EM_LINELENGTH 0x00C1
#define EM_LINEFROMCHAR 0x00C9
#endif
#define ALTERNATE 1
#define WINDING 2
#ifndef HFILE_DEFINED
#define HFILE_DEFINED
typedef int HFILE;
#endif
#define TC_ITEM TCITEM
#define LV_ITEM LVITEM
#define LV_HITTESTINFO LVHITTESTINFO
#define THREAD_PRIORITY_LOWEST (-2)
#define THREAD_PRIORITY_BELOW_NORMAL (-1)
#define THREAD_PRIORITY_NORMAL 0
#define THREAD_PRIORITY_ABOVE_NORMAL 1
#define THREAD_PRIORITY_HIGHEST 2
#define TCN_KEYDOWN (-550)
#define TPM_HORIZONTAL 0
#define TPM_VERTICAL 0x40
#define MFS_UNCHECKED 0
#define MFS_DISABLED 3
#define MFS_DEFAULT 0x1000
#ifndef LPCTSTR
typedef const char *LPCTSTR;
typedef char *LPTSTR;
#endif
#ifndef OF_READ
#define OF_READ 0
#define OF_WRITE 1
#define OF_READWRITE 2
#define OF_CREATE 0x1000
#endif
#ifndef EN_ERRSPACE
#define EN_ERRSPACE 0x0500
#define EN_MAXTEXT 0x0501
#endif
#define MB_SYSTEMMODAL 0x1000
#define MF_SYSMENU 0x2000
#define MF_MENUBARBREAK 0x20
#define MF_MENUBREAK 0x40
#define NM_LISTVIEW NMLISTVIEW
#define LPNM_LISTVIEW LPNMLISTVIEW
#endif
