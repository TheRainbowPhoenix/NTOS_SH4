/* WINDOWS.C: Turbo C-style text windows with conio.
 * Build for the console: it uses window(), textcolor(), textbackground() and cprintf(). */
#include <conio.h>
#include <string.h>

static void frame(int l, int t, int r, int b, int color, char *title)
{
    int x, y;
    textcolor(color);
    gotoxy(l, t);
    putch(201);
    for (x = l + 1; x < r; x++)
        putch(205);
    putch(187);
    for (y = t + 1; y < b; y++) {
        gotoxy(l, y);
        putch(186);
        gotoxy(r, y);
        putch(186);
    }
    gotoxy(l, b);
    putch(200);
    for (x = l + 1; x < r; x++)
        putch(205);
    putch(188);
    if (title) {
        gotoxy(l + 2, t);
        cprintf(" %s ", title);
    }
}

int main(void)
{
    int i;
    textbackground(BLUE);
    clrscr();
    frame(2, 2, 36, 10, YELLOW, "Window one");
    window(3, 3, 35, 9);
    textbackground(BLACK);
    textcolor(LIGHTGREEN);
    clrscr();
    for (i = 1; i <= 6; i++)
        cprintf("Line %d of the first window\r\n", i);
    window(1, 1, 80, 25);
    textbackground(BLUE);
    frame(10, 12, 48, 20, LIGHTCYAN, "Window two");
    window(11, 13, 47, 19);
    textbackground(RED);
    textcolor(WHITE);
    clrscr();
    gotoxy(3, 3);
    cprintf("Press any key to leave");
    getch();
    window(1, 1, 80, 25);
    textattr(LIGHTGRAY);
    clrscr();
    return 0;
}
