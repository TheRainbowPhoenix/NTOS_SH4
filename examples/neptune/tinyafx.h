/* TINYAFX.H   The part of MFC's shape a first Windows program needs, on Neptune's USER and GDI.
 * Written for SH4CPP; the names are MFC's so that small programs move both ways. Nothing in it is
 * Microsoft's code. */
#ifndef TINYAFX_H
#define TINYAFX_H
#include <windows.h>

class CObject {
public:
	virtual ~CObject() {}
};
struct CPoint : POINT {
	CPoint(int px = 0, int py = 0) { x = px; y = py; }
};
struct CRect : RECT {
	CRect() { left = top = right = bottom = 0; }
	int Width() const { return right - left; }
	int Height() const { return bottom - top; }
};
class CDC : public CObject {
public:
	HDC m_hDC;
	CDC(HDC dc = 0) : m_hDC(dc) {}
	BOOL TextOut(int x, int y, const char *s) { return ::TextOut(m_hDC, x, y, s, lstrlen(s)); }
	BOOL Rectangle(int l, int t, int r, int b) { return ::Rectangle(m_hDC, l, t, r, b); }
	int DrawText(const char *s, RECT *r, UINT how) { return ::DrawText(m_hDC, s, -1, r, how); }
};

class CWnd;
typedef void (CWnd::*AFX_PMSG)();
enum AfxSig { AfxSig_end, AfxSig_vv, AfxSig_vwp, AfxSig_vwii, AfxSig_is };
struct AFX_MSGMAP_ENTRY {
	UINT nMessage, nID;
	AfxSig nSig;
	AFX_PMSG pfn;
};
struct AFX_MSGMAP {
	const AFX_MSGMAP *pBaseMap;
	const AFX_MSGMAP_ENTRY *lpEntries;
};
#define DECLARE_MESSAGE_MAP()                          \
	static const AFX_MSGMAP_ENTRY _messageEntries[]; \
	static const AFX_MSGMAP messageMap;               \
	virtual const AFX_MSGMAP *GetMessageMap() const;
#define BEGIN_MESSAGE_MAP(theClass, baseClass)                                                 \
	const AFX_MSGMAP *theClass::GetMessageMap() const { return &theClass::messageMap; }      \
	const AFX_MSGMAP theClass::messageMap = {&baseClass::messageMap, theClass::_messageEntries}; \
	const AFX_MSGMAP_ENTRY theClass::_messageEntries[] = {
#define END_MESSAGE_MAP() {0, 0, AfxSig_end, 0}};
#define ON_COMMAND(id, f)    {WM_COMMAND, id, AfxSig_vv, (AFX_PMSG)&f},
#define ON_WM_PAINT()        {WM_PAINT, 0, AfxSig_vv, (AFX_PMSG)&OnPaint},
#define ON_WM_DESTROY()      {WM_DESTROY, 0, AfxSig_vv, (AFX_PMSG)&OnDestroy},
#define ON_WM_LBUTTONDOWN()  {WM_LBUTTONDOWN, 0, AfxSig_vwp, (AFX_PMSG)(void (CWnd::*)(UINT, CPoint))&OnLButtonDown},
#define ON_WM_SIZE()         {WM_SIZE, 0, AfxSig_vwii, (AFX_PMSG)(void (CWnd::*)(UINT, int, int))&OnSize},
#define afx_msg

class CWnd : public CObject {
public:
	HWND m_hWnd;
	CWnd() : m_hWnd(0) {}
	BOOL Create(const char *title, DWORD style, int x, int y, int w, int h, HWND parent = 0);
	BOOL ShowWindow(int how) { return ::ShowWindow(m_hWnd, how); }
	void UpdateWindow() { ::UpdateWindow(m_hWnd); }
	void Invalidate(BOOL erase = TRUE) { ::InvalidateRect(m_hWnd, 0, erase); }
	void GetClientRect(RECT *r) const { ::GetClientRect(m_hWnd, r); }
	int MessageBox(const char *text, const char *title = 0, UINT how = MB_OK) { return ::MessageBox(m_hWnd, text, title, how); }
	virtual LRESULT WindowProc(UINT message, WPARAM w, LPARAM l);
	afx_msg void OnDestroy() { ::PostQuitMessage(0); }
	DECLARE_MESSAGE_MAP()
};
class CFrameWnd : public CWnd {
public:
	DECLARE_MESSAGE_MAP()
};
class CPaintDC : public CDC {
	PAINTSTRUCT m_ps;
	HWND m_hWnd;
public:
	CPaintDC(CWnd *w) : m_hWnd(w->m_hWnd) { m_hDC = ::BeginPaint(m_hWnd, &m_ps); }
	~CPaintDC() { ::EndPaint(m_hWnd, &m_ps); }
};
class CWinApp : public CObject {
public:
	HINSTANCE m_hInstance;
	char *m_lpCmdLine;
	int m_nCmdShow;
	CWnd *m_pMainWnd;
	CWinApp();
	virtual BOOL InitInstance() { return TRUE; }
	virtual int ExitInstance() { return 0; }
	virtual int Run();
};
CWinApp *AfxGetApp();
#endif
