/* ansitest: Borland conio calls and ANSI escapes side by side. */
#include <conio.h>

int main(void)
{
    int f, b;
    clrscr();
    textattr(0x1F);
    cputs(" conio colour test ");
    textattr(0x07);
    cputs("\r\n\r\n");
    for (f = 0; f < 16; f++) {
        textcolor(f);
        textbackground(f == 0 ? LIGHTGRAY : BLACK);
        cprintf("%2d %c%c%c ", f, 0xDB, 0xDB, 0xDB);
        if (f % 4 == 3) cputs("\r\n");
    }
    textattr(0x07);
    cputs("\r\n");
    for (b = 0; b < 8; b++) {
        textbackground(b);
        textcolor(WHITE);
        cprintf(" b%d ", b);
    }
    textattr(0x07);
    cputs("\r\n\r\n");
    con_raw("ANSI: \x1b[31mred \x1b[32mgreen \x1b[34mblue \x1b[93myellow\x1b[0m\r\n");
    con_raw("      \x1b[30;47m black on white \x1b[0m \x1b[7m reverse \x1b[0m\r\n");
    return 0;
}
