/* Internals of the user32/gdi32 client libraries (written in the C subset that sh4cc accepts,
 * so the same sources build with gcc for the system and with SH4CC on the device). */
#ifndef W32_CLIENT_H
#define W32_CLIENT_H
#include <windows.h>
#include <w32k.h>
#include <string.h>
#include <stdlib.h>

long w32_call(unsigned svc, W32_ARG a0, W32_ARG a1, W32_ARG a2, W32_ARG a3, W32_ARG a4, W32_ARG a5, W32_ARG a6, W32_ARG a7);
#define CALL0(s) w32_call(s, 0, 0, 0, 0, 0, 0, 0, 0)
#define CALL1(s, a) w32_call(s, (W32_ARG)(a), 0, 0, 0, 0, 0, 0, 0)
#define CALL2(s, a, b) w32_call(s, (W32_ARG)(a), (W32_ARG)(b), 0, 0, 0, 0, 0, 0)
#define CALL3(s, a, b, c) w32_call(s, (W32_ARG)(a), (W32_ARG)(b), (W32_ARG)(c), 0, 0, 0, 0, 0)
#define CALL4(s, a, b, c, d) w32_call(s, (W32_ARG)(a), (W32_ARG)(b), (W32_ARG)(c), (W32_ARG)(d), 0, 0, 0, 0)
#define CALL5(s, a, b, c, d, e) w32_call(s, (W32_ARG)(a), (W32_ARG)(b), (W32_ARG)(c), (W32_ARG)(d), (W32_ARG)(e), 0, 0, 0)
#define CALL6(s, a, b, c, d, e, f) w32_call(s, (W32_ARG)(a), (W32_ARG)(b), (W32_ARG)(c), (W32_ARG)(d), (W32_ARG)(e), (W32_ARG)(f), 0, 0)
#define CALL7(s, a, b, c, d, e, f, g) w32_call(s, (W32_ARG)(a), (W32_ARG)(b), (W32_ARG)(c), (W32_ARG)(d), (W32_ARG)(e), (W32_ARG)(f), (W32_ARG)(g), 0)



void w32_init_controls(void);              /* registers BUTTON, STATIC, ... (idempotent) */
void w32_draw_frame3d(HDC dc, const RECT *r, int pressed);
void w32_nc_paint(HWND h);
LRESULT w32_def_nc_mouse(HWND h, UINT msg, WPARAM w, LPARAM l);
HBRUSH w32_sys_brush(int color_index);
BOOL w32_menu_click(HWND h, const RECT *bar, int x, int y);   /* menu.c */
void w32_draw_menubar(HDC dc, HWND h, const RECT *bar);       /* menu.c */
#endif
