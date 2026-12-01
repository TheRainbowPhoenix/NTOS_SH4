/* Diagnostic build only (make DIAG=1): the boot stage as a large number in the
 * top left corner of the panel, written straight to the controller so that it
 * needs no frame buffer, font, timer or interrupt. If a device hangs, the
 * last number on screen says where. EX-word: rows start at 40. */
#pragma once

static inline void mark_synco(void) { __asm__ volatile("synco" : : : "memory"); }
static inline void mark_out(unsigned short v)
{
    *(volatile unsigned short *)0xB4000000u = v;
    mark_synco();
}
static inline void mark_command(unsigned short c)
{
    volatile unsigned char *rs = (volatile unsigned char *)0xA405013Cu;
    *rs &= (unsigned char)~0x10;
    mark_synco();
    mark_out(c);
    *rs |= 0x10;
    mark_synco();
}
static inline void mark_box(int x, int y, int w, int h, unsigned short colour)
{
    mark_command(0x2A);
    mark_out((unsigned short)(x >> 8)); mark_out((unsigned short)(x & 255));
    mark_out((unsigned short)((x + w - 1) >> 8)); mark_out((unsigned short)((x + w - 1) & 255));
    mark_command(0x2B);
    mark_out((unsigned short)((y + 40) >> 8)); mark_out((unsigned short)((y + 40) & 255));
    mark_out((unsigned short)((y + h + 39) >> 8)); mark_out((unsigned short)((y + h + 39) & 255));
    mark_command(0x2C);
    for (int i = 0; i < w * h; i++) *(volatile unsigned short *)0xB4000000u = colour;
    mark_synco();
}
/* two digits, 3x5 cells of 10 pixels, black on yellow */
static inline void mark_draw(int n)
{
    static const unsigned short digits[10] = {
        075557, 026227, 071747, 071717, 055711, 074717, 074757, 071111, 075757, 075717,
    };
    mark_box(0, 0, 90, 70, 0xFFE0);
    for (int d = 0; d < 2; d++) {
        unsigned short g = digits[d ? n % 10 : n / 10 % 10];
        for (int row = 0; row < 5; row++)
            for (int col = 0; col < 3; col++)
                if (g & (1u << ((4 - row) * 3 + (2 - col))))
                    mark_box(10 + d * 40 + col * 10, 10 + row * 10, 10, 10, 0);
    }
    mark_command(0x29);
}
/* show it and hold it: redrawn a few times so a late repaint by the host
 * system cannot hide it */
static inline void mark_stage(int n)
{
    for (int k = 0; k < 4; k++) {
        mark_draw(n);
        for (volatile int i = 0; i < 1500000; i++) ;
    }
}
