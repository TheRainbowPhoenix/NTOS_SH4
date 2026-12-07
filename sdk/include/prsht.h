/* prsht.h: property sheets and wizards (Windows 95 style API).  PropertySheet() is in PSHEET.OBJ, which CC links when a source includes this
 * header (together with COMPAT.OBJ and COMMCTL.OBJ).  Pages are dialog resources (RC), shown as child windows of the sheet; notifications
 * reach a page as WM_NOTIFY with an NMHDR, the answer goes in the page's DWL_MSGRESULT. */
#ifndef _PRSHT_H
#define _PRSHT_H
#include <windows.h>
#include <commctrl.h>
#include "neptres.h"

#ifndef WM_NOTIFY
#define WM_NOTIFY 0x004E
#endif
#ifndef DWL_MSGRESULT
#define DWL_MSGRESULT 0
#define DWL_DLGPROC 4
#define DWL_USER 8
#endif
#ifndef _NMHDR_DEFINED
#define _NMHDR_DEFINED
typedef struct tagNMHDR { HWND hwndFrom; UINT idFrom; UINT code; } NMHDR;
#endif

#define PSP_DEFAULT 0
#define PSP_USETITLE 0x0008
#define PSP_USECALLBACK 0x0080
#define PSH_DEFAULT 0
#define PSH_PROPTITLE 0x0001
#define PSH_USEICONID 0x0004
#define PSH_PROPSHEETPAGE 0x0008
#define PSH_WIZARD 0x0020
#define PSH_USEPSTARTPAGE 0x0040
#define PSH_NOAPPLYNOW 0x0080
#define PSH_USECALLBACK 0x0100
#define PSH_HASHELP 0x0200

/* (UINT)-200 - n, as plain numbers: the device compiler does not fold casts in case labels */
#define PSN_SETACTIVE 0xFFFFFF38UL
#define PSN_KILLACTIVE 0xFFFFFF37UL
#define PSN_APPLY 0xFFFFFF36UL
#define PSN_RESET 0xFFFFFF35UL
#define PSN_HELP 0xFFFFFF33UL
#define PSN_WIZBACK 0xFFFFFF32UL
#define PSN_WIZNEXT 0xFFFFFF31UL
#define PSN_WIZFINISH 0xFFFFFF30UL
#define PSN_QUERYCANCEL 0xFFFFFF2FUL

#define PSM_SETCURSEL (WM_USER + 101)
#define PSM_CHANGED (WM_USER + 104)
#define PSM_SETWIZBUTTONS (WM_USER + 112)
#define PSM_PRESSBUTTON (WM_USER + 113)
#define PSM_SETFINISHTEXT (WM_USER + 119)
#define PSWIZB_BACK 1
#define PSWIZB_NEXT 2
#define PSWIZB_FINISH 4
#define PSWIZB_DISABLEDFINISH 8
#define PSBTN_BACK 0
#define PSBTN_NEXT 1
#define PSBTN_FINISH 2
#define PSBTN_OK 3
#define PSBTN_CANCEL 5

#define PropSheet_SetWizButtons(h, f) PostMessage(h, PSM_SETWIZBUTTONS, 0, (LPARAM)(f))
#define PropSheet_PressButton(h, b) PostMessage(h, PSM_PRESSBUTTON, (WPARAM)(b), 0)
#define PropSheet_SetCurSel(h, p, i) SendMessage(h, PSM_SETCURSEL, (WPARAM)(i), (LPARAM)(p))
#define PropSheet_Changed(h, page) PostMessage(h, PSM_CHANGED, (WPARAM)(page), 0)
#define PropSheet_SetFinishText(h, t) SendMessage(h, PSM_SETFINISHTEXT, 0, (LPARAM)(t))

typedef struct _PROPSHEETPAGE {
    DWORD dwSize, dwFlags;
    HINSTANCE hInstance;
    union { LPCSTR pszTemplate; LPCDLGTEMPLATE pResource; } DUMMYUNIONNAME;
    union { HICON hIcon; LPCSTR pszIcon; } DUMMYUNIONNAME2;
    LPCSTR pszTitle;
    DLGPROC pfnDlgProc;
    LPARAM lParam;
    void *pfnCallback;
    UINT *pcRefParent;
} PROPSHEETPAGE, *LPPROPSHEETPAGE;
typedef const PROPSHEETPAGE *LPCPROPSHEETPAGE;
typedef struct _PROPSHEETHEADER {
    DWORD dwSize, dwFlags;
    HWND hwndParent;
    HINSTANCE hInstance;
    union { HICON hIcon; LPCSTR pszIcon; } DUMMYUNIONNAME;
    LPCSTR pszCaption;
    UINT nPages;
    union { UINT nStartPage; LPCSTR pStartPage; } DUMMYUNIONNAME2;
    union { LPCPROPSHEETPAGE ppsp; void *phpage; } DUMMYUNIONNAME3;
    void *pfnCallback;
} PROPSHEETHEADER, *LPPROPSHEETHEADER;
typedef const PROPSHEETHEADER *LPCPROPSHEETHEADER;

int PropertySheet(LPCPROPSHEETHEADER psh);       /* modal; returns > 0 when finished (OK / Finish), 0 on Cancel */
#endif
