/* WINMOCK.C   USER32 as far as examples/neptune/hello.cpp calls it: a clicked window, on paper */
int printf(char *f, ...);
int vsprintf(char *s, char *f, char *a);
struct Class { int style; int (*proc)(int, int, int, int); int rest[8]; };
struct Msg { int h, m, w, l, t, x, y; };
int (*proc)(int, int, int, int), data, step;
int RegisterClass(struct Class *c) { proc = c->proc; return 1; }
int CreateWindow(char *c, char *title, int style, int x, int y, int w, int h, int p, int m, int i, int o)
{
	printf("window '%s' %d x %d\n", title, w, h);
	proc(7, 1, 0, 0);
	return 7;
}
int CreateWindowEx(int ex, char *c, char *title, int style, int x, int y, int w, int h, int p, int m, int i, int o) { return CreateWindow(c, title, style, x, y, w, h, p, m, i, o); }
int GetWindowLong(int h, int i) { return data; }
int SetWindowLong(int h, int i, int v) { data = v; return 0; }
int DefWindowProc(int h, int m, int w, int l) { printf("default %04x\n", m); return 0; }
int GetMessage(struct Msg *m, int h, int a, int b)
{
	static int what[] = {15, 0x201, 15, 0x201, 15, 5, 2, 0};
	m->h = 7;
	m->m = what[step];
	m->l = 10 * step << 16 | 5 * step;
	return what[step++] != 0;
}
int TranslateMessage(struct Msg *m) { return 0; }
int DispatchMessage(struct Msg *m) { return proc(m->h, m->m, m->w, m->l); }
void PostQuitMessage(int c) { printf("quit\n"); }
int BeginPaint(int h, int *p) { return 9; }
int EndPaint(int h, int *p) { return 1; }
int GetClientRect(int h, int *r) { r[0] = r[1] = 0; r[2] = 240; r[3] = 120; return 1; }
int InvalidateRect(int h, int *r, int e) { printf("invalidate\n"); return 1; }
int ShowWindow(int h, int s) { printf("show %d\n", s); return 1; }
int UpdateWindow(int h) { return 1; }
int LoadIcon(int i, char *n) { return 1; }
int LoadCursor(int i, char *n) { return 1; }
int DrawText(int dc, char *s, int n, int *r, int how) { printf("text '%s' in %d x %d\n", s, r[2], r[3]); return 1; }
int Rectangle(int dc, int l, int t, int r, int b) { printf("box %d %d %d %d\n", l, t, r, b); return 1; }
int TextOut(int dc, int x, int y, char *s, int n) { return 1; }
int lstrlen(char *s) { int n = 0; while (s[n]) n++; return n; }
int wsprintf(char *s, char *f, ...) { return vsprintf(s, f, __va_next); }
int WinMain(int i, int p, char *line, int show);
int main(void) { return WinMain(1, 0, "", 5); }
