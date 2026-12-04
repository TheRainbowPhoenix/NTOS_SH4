/* BOUNCE.C: a conio animation.  Any key quits. */
#include <conio.h>

int main(void)
{
    int x = 10, y = 5, dx = 1, dy = 1;
    struct con_info info;
    int cols = 80, rows = 25;
    con_getinfo(&info);
    cols = info.columns;
    rows = info.rows;
    textattr(LIGHTGRAY);
    clrscr();
    _setcursortype(_NOCURSOR);
    while (!kbhit()) {
        gotoxy(x, y);
        putch(' ');
        x += dx;
        y += dy;
        if (x <= 1 || x >= cols)
            dx = -dx;
        if (y <= 1 || y >= rows - 1)
            dy = -dy;
        textcolor(YELLOW);
        gotoxy(x, y);
        putch('O');
        delay(40);
    }
    getch();
    _setcursortype(_NORMALCURSOR);
    textattr(LIGHTGRAY);
    clrscr();
    return 0;
}
