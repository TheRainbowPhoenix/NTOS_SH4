/* HELLO.CPP   A window with a message map. Click to count. */
#include "tinyafx.h"

class CHelloWindow : public CFrameWnd {
	int m_clicks;
	CPoint m_last;
public:
	CHelloWindow() : m_clicks(0) { Create("Hello, SH4", WS_OVERLAPPEDWINDOW, 20, 20, 240, 120); }
	afx_msg void OnPaint();
	afx_msg void OnLButtonDown(UINT flags, CPoint at) { m_clicks++; m_last = at; Invalidate(); }
	DECLARE_MESSAGE_MAP()
};
BEGIN_MESSAGE_MAP(CHelloWindow, CFrameWnd)
	ON_WM_PAINT()
	ON_WM_LBUTTONDOWN()
END_MESSAGE_MAP()

void CHelloWindow::OnPaint()
{
	CPaintDC dc(this);
	CRect r;
	char text[64];
	GetClientRect(&r);
	wsprintf(text, "C++ on Neptune: %d clicks", m_clicks);
	dc.DrawText(text, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
	if (m_clicks)
		dc.Rectangle(m_last.x - 4, m_last.y - 4, m_last.x + 4, m_last.y + 4);
}
class CHelloApp : public CWinApp {
public:
	BOOL InitInstance()
	{
		m_pMainWnd = new CHelloWindow;
		m_pMainWnd->ShowWindow(m_nCmdShow);
		m_pMainWnd->UpdateWindow();
		return TRUE;
	}
	int ExitInstance() { delete m_pMainWnd; return 0; }
};
CHelloApp theApp;
