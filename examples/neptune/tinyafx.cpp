/* TINYAFX.CPP   Windows' messages become calls of member functions */
#include "tinyafx.h"

static CWinApp *the_app;
static CWnd *being_made;

CWinApp::CWinApp() : m_hInstance(0), m_lpCmdLine(0), m_nCmdShow(0), m_pMainWnd(0) { the_app = this; }
CWinApp *AfxGetApp() { return the_app; }
int CWinApp::Run()
{
	MSG m;
	while (::GetMessage(&m, 0, 0, 0)) {
		::TranslateMessage(&m);
		::DispatchMessage(&m);
	}
	return ExitInstance();
}

const AFX_MSGMAP_ENTRY CWnd::_messageEntries[] = {{WM_DESTROY, 0, AfxSig_vv, (AFX_PMSG)&CWnd::OnDestroy}, {0, 0, AfxSig_end, 0}};
const AFX_MSGMAP CWnd::messageMap = {0, CWnd::_messageEntries};
const AFX_MSGMAP *CWnd::GetMessageMap() const { return &messageMap; }
BEGIN_MESSAGE_MAP(CFrameWnd, CWnd)
END_MESSAGE_MAP()

LRESULT CWnd::WindowProc(UINT message, WPARAM w, LPARAM l)
{
	union {
		AFX_PMSG pfn;
		void (CWnd::*vwp)(UINT, CPoint);
		void (CWnd::*vwii)(UINT, int, int);
	} f;
	for (const AFX_MSGMAP *map = GetMessageMap(); map; map = map->pBaseMap)
		for (const AFX_MSGMAP_ENTRY *e = map->lpEntries; e->nSig != AfxSig_end; e++) {
			if (e->nMessage != message || (message == WM_COMMAND && e->nID != LOWORD(w)))
				continue;
			f.pfn = e->pfn;
			switch (e->nSig) {
			case AfxSig_vv: (this->*f.pfn)(); break;
			case AfxSig_vwp: (this->*f.vwp)(w, CPoint((short)LOWORD(l), (short)HIWORD(l))); break;
			case AfxSig_vwii: (this->*f.vwii)(w, LOWORD(l), HIWORD(l)); break;
			}
			return 0;
		}
	return ::DefWindowProc(m_hWnd, message, w, l);
}
/* the object of a window is kept with it */
static LRESULT CALLBACK AfxWndProc(HWND h, UINT message, WPARAM w, LPARAM l)
{
	CWnd *p = (CWnd *)::GetWindowLong(h, GWL_USERDATA);
	if (!p && being_made) {
		p = being_made;
		being_made = 0;
		p->m_hWnd = h;
		::SetWindowLong(h, GWL_USERDATA, (LONG)p);
	}
	return p ? p->WindowProc(message, w, l) : ::DefWindowProc(h, message, w, l);
}
BOOL CWnd::Create(const char *title, DWORD style, int x, int y, int w, int h, HWND parent)
{
	static BOOL known;
	if (!known) {
		WNDCLASS c;
		c.style = CS_HREDRAW | CS_VREDRAW;
		c.lpfnWndProc = AfxWndProc;
		c.cbClsExtra = c.cbWndExtra = 0;
		c.hInstance = the_app->m_hInstance;
		c.hIcon = ::LoadIcon(0, IDI_APPLICATION);
		c.hCursor = ::LoadCursor(0, IDC_ARROW);
		c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
		c.lpszMenuName = 0;
		c.lpszClassName = "TinyAfx";
		if (!::RegisterClass(&c)) {
			/* Neptune 0.3.4 can keep the class of a program that has ended */
			::UnregisterClass(c.lpszClassName, c.hInstance);
			if (!::RegisterClass(&c))
				return FALSE;
		}
		known = TRUE;
	}
	being_made = this;
	return ::CreateWindow("TinyAfx", title, style, x, y, w, h, parent, 0, the_app->m_hInstance, 0) != 0;
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR line, int show)
{
	the_app->m_hInstance = instance;
	the_app->m_lpCmdLine = line;
	the_app->m_nCmdShow = show;
	return the_app->InitInstance() ? the_app->Run() : the_app->ExitInstance();
}
