/* MENU.C: a bar menu driven by the arrow keys or the digits, in the Turbo C style. */
#include <conio.h>
#include <stdio.h>

static char *items[4] = { "Hello", "Count to ten", "Show colours", "Quit" };

static void draw(int sel)
{
    int i;
    textbackground(BLUE);
    clrscr();
    textcolor(YELLOW);
    gotoxy(3, 2);
    cprintf("Neptune menu  (arrows + Enter, or 1-4)");
    for (i = 0; i < 4; i++) {
        textbackground(i == sel ? GREEN : BLUE);
        textcolor(i == sel ? BLACK : WHITE);
        gotoxy(5, 4 + i);
        cprintf(" %d. %-16s ", i + 1, items[i]);
    }
    textbackground(BLUE);
}

int main(void)
{
    int sel = 0, key, i;
    for (;;) {
        draw(sel);
        key = getch();
        if (key == 0) {
            key = getch();
            if (key == 72 && sel > 0) sel--;       /* up */
            if (key == 80 && sel < 3) sel++;       /* down */
            continue;
        }
        if (key >= '1' && key <= '4')
            sel = key - '1';
        else if (key != 13)
            continue;
        if (sel == 3)
            break;
        textbackground(BLACK);
        clrscr();
        textcolor(WHITE);
        if (sel == 0)
            cprintf("Hello from the menu!\r\n");
        if (sel == 1)
            for (i = 1; i <= 10; i++)
                cprintf("%d ", i);
        if (sel == 2)
            for (i = 0; i < 16; i++) {
                textcolor(i);
                cprintf("color %2d  ", i);
            }
        textcolor(LIGHTGRAY);
        cprintf("\r\n\r\nPress a key.");
        getch();
    }
    textattr(LIGHTGRAY);
    clrscr();
    return 0;
}
