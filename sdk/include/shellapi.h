/* shellapi.h: the shell calls the old samples make; Neptune has no drag and drop, so these do nothing. */
#ifndef _SHELLAPI_H
#define _SHELLAPI_H
#include <windowsx.h>
typedef HANDLE HDROP;
#define WM_DROPFILES 0x0233
void DragAcceptFiles(HWND h, BOOL accept);
UINT DragQueryFile(HDROP d, UINT i, LPSTR buf, UINT n);
void DragFinish(HDROP d);
BOOL DragQueryPoint(HDROP d, POINT *p);
#endif
