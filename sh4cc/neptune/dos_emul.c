/* dos_emul.c: the corner of Borland's DOS interface that old programs poke directly.
 * geninterrupt(0x21) and friends are answered by the runtime instead of a DOS kernel. */
#include <dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <conio.h>

unsigned int _AX, _BX, _CX, _DX, _SI, _DI, _ES, _DS, _FLAGS;

void geninterrupt(int number)
{
    int service;
    if (number != 0x21) {
        _FLAGS = 1;
        return;
    }
    service = _AH;
    _FLAGS = 0;
    switch (service) {
    case 0x02: /* write character in DL */
        putchar(_DL);
        break;
    case 0x07: /* read character, no echo */
    case 0x08:
        _AX = getch();
        break;
    case 0x0B: /* keyboard status */
        _AX = kbhit() ? 0xFF : 0;
        break;
    case 0x30: /* DOS version: report 5.0 so version checks pass */
        _AX = 0x0005;
        _BX = 0;
        _CX = 0;
        break;
    case 0x37: /* switch character: '/' */
        if (_AL == 0)
            _DX = '/';
        break;
    case 0x4C: /* terminate with return code */
        exit(_AL);
        break;
    default:
        _FLAGS = 1;
        break;
    }
}
int _osmajor_value(void) { return 5; }

/* BIOS/DOS through int86: video (0x10), keyboard (0x16) and the DOS calls of geninterrupt() */
int int86(int number, union REGS *in, union REGS *out)
{
    int ah = in->h.ah;
    if (out != in)
        *out = *in;
    out->x.cflag = 0;
    if (number == 0x10) {
        if (ah == 0x00) {               /* set video mode */
            clrscr();
        } else if (ah == 0x01) {        /* cursor shape: bit 5 of CH hides it */
            _setcursortype((in->h.ch & 0x20) ? _NOCURSOR : _NORMALCURSOR);
        } else if (ah == 0x02) {        /* cursor position */
            gotoxy(in->h.dl + 1, in->h.dh + 1);
        } else if (ah == 0x0F) {        /* current mode */
            out->h.al = 3;
            out->h.ah = 80;
            out->h.bh = 0;
        } else
            out->x.cflag = 1;
    } else if (number == 0x16) {
        if (ah == 0x00 || ah == 0x10) {
            out->x.ax = getch();
        } else if (ah == 0x01 || ah == 0x11) {
            out->x.flags = kbhit() ? 0 : 0x40;
        } else
            out->x.cflag = 1;
    } else if (number == 0x21) {
        _AX = in->x.ax; _BX = in->x.bx; _CX = in->x.cx; _DX = in->x.dx;
        geninterrupt(0x21);
        out->x.ax = _AX; out->x.bx = _BX; out->x.cx = _CX; out->x.dx = _DX;
        out->x.cflag = _FLAGS & 1;
    } else
        out->x.cflag = 1;
    return out->x.ax;
}
int int86x(int number, union REGS *in, union REGS *out, struct SREGS *seg) { return int86(number, in, out); }
int intdos(union REGS *in, union REGS *out) { return int86(0x21, in, out); }

void gettextinfo(struct text_info *info)
{
    struct con_info c;
    con_getinfo(&c);
    info->winleft = 1;
    info->wintop = 1;
    info->winright = c.columns;
    info->winbottom = c.rows;
    info->attribute = c.attribute;
    info->normattr = 7;
    info->currmode = 3;
    info->screenheight = c.rows;
    info->screenwidth = c.columns;
    info->curx = c.cursor_x + 1;
    info->cury = c.cursor_y + 1;
}
