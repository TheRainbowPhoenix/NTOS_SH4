/* commctrl.h: the common controls of Neptune (lib/w32/commctl.c).  Same ideas as Windows 95's COMCTL32, reduced:
 * notifications arrive as WM_COMMAND with the code in the high word of wParam (like LBN_SELCHANGE), values that
 * need more than a code are read back with a message.  Call InitCommonControls() before creating one; the code is in
 * COMMCTL.OBJ, which CC links when a source includes this header. */
#ifndef NEPTUNE_COMMCTRL_H
#define NEPTUNE_COMMCTRL_H
#include <windows.h>

void InitCommonControls(void);     /* call first: registers the classes below; link COMMCTL.OBJ (CC does it when it sees this header) */

/* ---- toolbar: a row of buttons drawn from a bitmap strip (BITMAP resource, square cells) ---- */
#define TOOLBARCLASSNAME "ToolbarWindow32"
#define TBSTATE_CHECKED 1
#define TBSTATE_ENABLED 4
#define TBSTYLE_BUTTON 0
#define TBSTYLE_SEP 1
#define TBSTYLE_CHECK 2
typedef struct { int iBitmap, idCommand, fsState, fsStyle; } TBBUTTON;
#define TB_SETSTRIP (WM_USER + 0x40)       /* wParam: bitmap resource id */
#define TB_ADDBUTTON (WM_USER + 0x41)      /* lParam: TBBUTTON* */
#define TB_ENABLEBUTTON (WM_USER + 0x42)   /* wParam: command id, lParam: TRUE/FALSE */
#define TB_CHECKBUTTON (WM_USER + 0x43)    /* wParam: command id, lParam: TRUE/FALSE */
#define TB_BUTTONCOUNT (WM_USER + 0x44)
#define TB_ISBUTTONCHECKED (WM_USER + 0x45)

/* ---- tab control ---- */
#define WC_TABCONTROL "SysTabControl32"
typedef struct { UINT mask; const char *pszText; int cchTextMax; int iImage; LPARAM lParam; } TCITEM;
#define TCM_INSERTITEM (WM_USER + 0x50)    /* wParam: index, lParam: TCITEM* */
#define TCM_DELETEITEM (WM_USER + 0x51)
#define TCM_GETCURSEL (WM_USER + 0x52)
#define TCM_SETCURSEL (WM_USER + 0x53)
#define TCM_GETITEMCOUNT (WM_USER + 0x54)
#define TCM_ADJUSTRECT (WM_USER + 0x55)    /* wParam 0: lParam RECT* holds the control's rectangle, becomes the page area */
#define TCM_GETITEMPARAM (WM_USER + 0x56)  /* wParam: index */
#define TCN_SELCHANGE 1

/* ---- tree view ---- */
#define WC_TREEVIEW "SysTreeView32"
typedef int HTREEITEM;                      /* 0: none (also the root when inserting) */
#define TVI_ROOT 0
#define TVI_LAST 0
#define TVI_FIRST (-1)
typedef struct { HTREEITEM hParent, hInsertAfter; const char *pszText; int iImage; LPARAM lParam; int cChildren; } TVINSERTSTRUCT;
#define TVE_COLLAPSE 1
#define TVE_EXPAND 2
#define TVE_TOGGLE 3
#define TVGN_ROOT 0
#define TVGN_NEXT 1
#define TVGN_PARENT 3
#define TVGN_CHILD 4
#define TVGN_CARET 9
#define TVM_INSERTITEM (WM_USER + 0x60)    /* lParam: TVINSERTSTRUCT*; returns the HTREEITEM */
#define TVM_DELETEITEM (WM_USER + 0x61)    /* wParam: item (0: all) */
#define TVM_EXPAND (WM_USER + 0x62)        /* wParam: TVE_*, lParam: item */
#define TVM_GETNEXTITEM (WM_USER + 0x63)   /* wParam: TVGN_*, lParam: item */
#define TVM_SELECTITEM (WM_USER + 0x64)    /* wParam: item */
#define TVM_GETITEMTEXT (WM_USER + 0x65)   /* wParam: item, lParam: char[] (40) */
#define TVM_GETITEMPARAM (WM_USER + 0x66)  /* wParam: item */
#define TVM_SETIMAGES (WM_USER + 0x67)     /* wParam: bitmap strip id (16x16 cells) */
#define TVM_GETLASTEXPAND (WM_USER + 0x68) /* the item of the last TVN_ITEMEXPANDING */
#define TVM_SETITEMTEXT (WM_USER + 0x69)   /* wParam: item, lParam: text */
#define TVM_SETITEMIMAGE (WM_USER + 0x6A)  /* wParam: item, lParam: image */
#define TVM_ENSUREVISIBLE (WM_USER + 0x6B)
#define TVM_EDITLABEL (WM_USER + 0x6C)     /* wParam: item; starts in-place editing of its label */
#define TVS_EDITLABELS 0x0008              /* a tap on the selected item (or F2) edits its label */
#define TVN_BEGINLABELEDIT 4                /* the parent may return nonzero to refuse */
#define TVN_ENDLABELEDIT 5                  /* after Enter or focus loss; the new text is already in the item (TVM_GETITEMTEXT); return nonzero to undo it */
#define TVN_SELCHANGED 1
#define TVN_ITEMEXPANDING 2                 /* sent before an item opens: add its children now */
#define TVN_DBLCLK 3

/* ---- list view (report and list styles) ---- */
#define WC_LISTVIEW "SysListView32"
#define LVS_ICON 0
#define LVS_REPORT 1
#define LVS_SMALLICON 2
#define LVS_LIST 3
#define LVS_TYPEMASK 3
#define LVNI_SELECTED 2
typedef struct { const char *pszText; int cx; } LVCOLUMN;
typedef struct { int iItem; const char *pszText; int iImage; LPARAM lParam; } LVITEM;
typedef struct { int iSubItem; const char *pszText; } LVSUBTEXT;
#define LVM_INSERTCOLUMN (WM_USER + 0x70)  /* lParam: LVCOLUMN*; returns the column */
#define LVM_INSERTITEM (WM_USER + 0x71)    /* lParam: LVITEM* (iItem -1: at the end); returns the index */
#define LVM_SETITEMTEXT (WM_USER + 0x72)   /* wParam: item, lParam: LVSUBTEXT* */
#define LVM_GETITEMCOUNT (WM_USER + 0x73)
#define LVM_DELETEALLITEMS (WM_USER + 0x74)
#define LVM_DELETEITEM (WM_USER + 0x75)
#define LVM_GETNEXTITEM (WM_USER + 0x76)   /* wParam: start index (-1), lParam: LVNI_SELECTED; returns index or -1 */
#define LVM_SETSELECTION (WM_USER + 0x77)  /* wParam: item (-1: none) */
#define LVM_GETITEMPARAM (WM_USER + 0x78)
#define LVM_GETITEMTEXT (WM_USER + 0x79)   /* wParam: item | sub << 16, lParam: char[] (64) */
#define LVM_SORT (WM_USER + 0x7A)          /* wParam: column, lParam: 1 ascending / 0 descending */
#define LVM_GETLASTCOLUMN (WM_USER + 0x7B) /* the column of the last LVN_COLUMNCLICK */
#define LVM_SETCOLUMNWIDTH (WM_USER + 0x8A) /* wParam column, lParam width (pixels) */
#define LVM_GETCOLUMNWIDTH (WM_USER + 0x8B)
#define LVM_SETIMAGES (WM_USER + 0x7C)     /* wParam: bitmap strip id (16x16 cells) */
#define LVM_ENSUREVISIBLE (WM_USER + 0x7D)
#define LVM_SETITEMIMAGE (WM_USER + 0x7E)  /* wParam: item, lParam: image */
#define LVN_ITEMCHANGED 1                   /* the selection changed */
#define LVN_ITEMACTIVATE 2                  /* double tap or Enter */
#define LVN_COLUMNCLICK 3

/* ---- trackbar (horizontal) ---- */
#define TRACKBAR_CLASS "msctls_trackbar32"
#define TBM_SETRANGE (WM_USER + 0x80)      /* lParam: MAKELONG(min, max) */
#define TBM_SETPOS (WM_USER + 0x81)
#define TBM_GETPOS (WM_USER + 0x82)
#define TBM_SETTICFREQ (WM_USER + 0x83)    /* wParam: distance of the tick marks (0: none) */
/* the position changes are sent to the parent as WM_HSCROLL (SB_THUMBTRACK / SB_THUMBPOSITION, position in the high word) */

/* ---- up-down (spin) control ---- */
#define UPDOWN_CLASS "msctls_updown32"
#define UDM_SETRANGE (WM_USER + 0x90)      /* lParam: MAKELONG(max, min) as in Windows: low = upper limit */
#define UDM_SETPOS (WM_USER + 0x91)
#define UDM_GETPOS (WM_USER + 0x92)
#define UDM_SETBUDDY (WM_USER + 0x93)      /* wParam: HWND of an EDIT that shows the number */
#define UDN_CHANGE 1                        /* WM_COMMAND code: the value changed */

/* ---- combo box (drop-down list) ---- */
#define CBS_DROPDOWNLIST 3
#define CB_GETCOUNT 0x0146
#define CB_GETCURSEL 0x0147
#define CB_GETLBTEXT 0x0148      /* wParam: index, lParam: buffer */
#define CB_RESETCONTENT 0x014B
#define CB_ADDSTRING 0x0143
#define CB_SETCURSEL 0x014E
#define CBN_SELCHANGE 1

#endif
