/* Device access shared by ntldr and the kernel: serial, caches, LCD, keys,
 * touch. Polled only. NOT yet run on EX-word or ClassPad hardware. */
#include "shdefs.h"

void HalDebugPutc(char c)
{
    ULONG s = HalBoard->ScifBase;
    if (!s) return;
    if (c == '\n') HalDebugPutc('\r');
    while (!(R16(s + 0x10) & 0x20)) ;           /* SCFSR: TDFE */
    R8(s + 0x0C) = (UCHAR)c;
    R16(s + 0x10) &= (USHORT)~0x60;
}
int HalDebugGetc(void)
{
    ULONG s = HalBoard->ScifBase;
    if (!s || !(R16(s + 0x1C) & 0x1F)) return -1; /* SCFDR: receive count */
    int c = R8(s + 0x14);
    R16(s + 0x10) &= (USHORT)~0x03;
    return c;
}
/* The PPP link: a SCIF other than the debug one, set up by whoever owns that board's pins. 0 = none. */
int HalLinkPresent(void) { return HalBoard->LinkBase != 0; }
void HalLinkPutc(unsigned char c)
{
    ULONG s = HalBoard->LinkBase;
    if (!s) return;
    while (!(R16(s + 0x10) & 0x20)) ;
    R8(s + 0x0C) = c;
    R16(s + 0x10) &= (USHORT)~0x60;
}
int HalLinkGetc(void)
{
    ULONG s = HalBoard->LinkBase;
    if (!s || !(R16(s + 0x1C) & 0x1F)) return -1;
    int c = R8(s + 0x14);
    R16(s + 0x10) &= (USHORT)~0x03;
    return c;
}
void HalSweepCache(void *base, ULONG length)
{
    ULONG_PTR a = (ULONG_PTR)base & ~31u, end = (ULONG_PTR)base + length;
    for (; a < end; a += 32) __asm__ volatile("ocbwb @%0\n\ticbi @%0" : : "r"(a) : "memory");
    __asm__ volatile("synco" : : : "memory");
}

/* ---- LCD: data port at 0xB4000000, RS is one bit of port R ---- */
#define LCD_DATA R16(0xB4000000)
#define PRDR     R8(0xA405013C)
static void lcd_command(USHORT cmd)
{
    const UCHAR rs = 0x10;                      /* same bit on both families */
    PRDR &= (UCHAR)~rs;
    __asm__ volatile("synco");
    LCD_DATA = cmd;
    __asm__ volatile("synco");
    PRDR |= rs;
    __asm__ volatile("synco");
}
static void lcd_data(USHORT v)                  /* a window parameter */
{
    LCD_DATA = v;
    __asm__ volatile("synco");
}

static void window(USHORT x0, USHORT x1, USHORT y0, USHORT y1)
{
    lcd_command(0x2A);
    lcd_data(x0 >> 8); lcd_data(x0 & 255); lcd_data(x1 >> 8); lcd_data(x1 & 255);
    lcd_command(0x2B);
    lcd_data(y0 >> 8); lcd_data(y0 & 255); lcd_data(y1 >> 8); lcd_data(y1 & 255);
    lcd_command(0x2C);
}
/* Some ClassPad panels start 40 columns into the controller's memory. The
 * panel says which it is (command 0xDA, one dummy read, then the ID). */
static int cp400_column(void)
{
    static int column = -1;
    if (column < 0) {
        lcd_command(0xDA);
        (void)LCD_DATA;
        int id = LCD_DATA & 0xFF;
        column = (id == 0x16 || id == 0x52) ? 0 : 40;
    }
    return column;
}
#ifdef NEPTUNE_DIAG
#include "mark.h"
static int lastMark;
void HalMark(int n)
{
    if (!HalBoard || HalBoard->Lcd != LCD_EXWORD) return;
    lastMark = n;
    mark_stage(n);
}
static void mark_again(void) { if (lastMark) mark_draw(lastMark); }
#else
static void mark_again(void) {}
#endif
/* The picture is only sent where it differs from what the panel already shows: every 16 x 16 tile of the frame
 * keeps a checksum of what was last sent.  A window that repaints the same pixels (an erase and a redraw that end up
 * equal, a caret that blinked, a clock) makes no transfer at all, and a small change sends only the tiles it touched. */
#define TILE 16
#define TILES_X 33
#define TILES_Y 33
static unsigned *tile_sum;               /* TILES_X * TILES_Y checksums, given by the kernel (HalVideoSetCache); 0: not known yet.  Without it every present sends everything. */
void HalVideoSetCache(unsigned *table) { tile_sum = table; HalVideoInvalidate(); }
static unsigned tile_hash(const USHORT *fb, int w, int h, int tx, int ty)
{
    unsigned a = 0x811C9DC5u, b = 0;
    int x0 = tx * TILE, y0 = ty * TILE, x1 = x0 + TILE, y1 = y0 + TILE;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    for (int y = y0; y < y1; y++) {
        const USHORT *p = fb + y * w;
        for (int x = x0; x < x1; x++) {
            a = (a ^ p[x]) * 16777619u;
            b = b * 31u + p[x] + (unsigned)(x & 3);
        }
    }
    a ^= (b << 7) ^ (b >> 25);
    return a ? a : 1;
}
void HalVideoInvalidate(void)
{
    if (tile_sum) for (int i = 0; i < TILES_X * TILES_Y; i++) tile_sum[i] = 0;
}
/* check the tiles of the rectangle; mark[ty][tx] = 1 for a tile that has to be sent; returns how many */
static int changed_tiles(const USHORT *fb, int x0, int y0, int x1, int y1, unsigned char mark[TILES_Y][TILES_X])
{
    int w = HalBoard->Width, h = HalBoard->Height, n = 0;
    int tx0 = x0 / TILE, tx1 = (x1 + TILE - 1) / TILE, ty0 = y0 / TILE, ty1 = (y1 + TILE - 1) / TILE;
    if (tx1 > TILES_X) tx1 = TILES_X;
    if (ty1 > TILES_Y) ty1 = TILES_Y;
    for (int ty = ty0; ty < ty1; ty++)
        for (int tx = tx0; tx < tx1; tx++) {
            unsigned v = tile_hash(fb, w, h, tx, ty);
            mark[ty][tx] = 0;
            if (tile_sum[ty * TILES_X + tx] != v) {
                mark[ty][tx] = 1;
                tile_sum[ty * TILES_X + tx] = v;
                n++;
            }
        }
    return n;
}
static void cp400_send(const USHORT *fb, int x0, int y0, int x1, int y1)
{
    int w = HalBoard->Width;
    int c = cp400_column();
    window((USHORT)(c + x0), (USHORT)(c + x1 - 1), (USHORT)y0, (USHORT)(y1 - 1));
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) LCD_DATA = fb[y * w + x];
}
static void present_rect(const USHORT *fb, int x0, int y0, int x1, int y1)
{
    unsigned char mark[TILES_Y][TILES_X];
    int w = HalBoard->Width, h = HalBoard->Height;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    if (x1 <= x0 || y1 <= y0) return;
    if (!tile_sum || w > TILES_X * TILE || h > TILES_Y * TILE) {   /* no checksums (a boot stage) or a panel larger than the table: send it all */
        if (HalBoard->Lcd == LCD_CP400) cp400_send(fb, x0, y0, x1, y1);
        else if (HalBoard->Lcd == LCD_EXWORD) {
            window(0, (USHORT)(w - 1), 40, (USHORT)(40 + h - 1));
            for (int i = 0; i < w * h; i++) LCD_DATA = fb[i];
            lcd_command(0x29);
            mark_again();
        }
        return;
    }
    {
        int n = changed_tiles(fb, x0, y0, x1, y1, mark);
        if (!n) return;                                       /* nothing differs: no transfer, no flash */
    }
    if (HalBoard->Lcd == LCD_CP400) {
        int tx0 = x0 / TILE, tx1 = (x1 + TILE - 1) / TILE, ty0 = y0 / TILE, ty1 = (y1 + TILE - 1) / TILE;
        if (tx1 > TILES_X) tx1 = TILES_X;
        if (ty1 > TILES_Y) ty1 = TILES_Y;
        for (int ty = ty0; ty < ty1; ty++)
            for (int tx = tx0; tx < tx1; tx++) {
                int e;
                if (!mark[ty][tx]) continue;
                for (e = tx; e + 1 < tx1 && mark[ty][e + 1]; e++) ;      /* a run of changed tiles on one tile row */
                {
                    int rx1 = (e + 1) * TILE, ry1 = (ty + 1) * TILE;
                    cp400_send(fb, tx * TILE, ty * TILE, rx1 > w ? w : rx1, ry1 > h ? h : ry1);
                }
                tx = e;
            }
    } else if (HalBoard->Lcd == LCD_EXWORD) {
        /* Always the whole frame, as the UPDADN2 key tester does: that is the
         * only transfer proven on this panel. Panel rows start at 40. */
        window(0, (USHORT)(w - 1), 40, (USHORT)(40 + h - 1));
        for (int i = 0; i < w * h; i++) LCD_DATA = fb[i];
        lcd_command(0x29);
        mark_again();
        changed_tiles(fb, 0, 0, w, h, mark);                 /* the whole frame went out: every tile is current */
    }
}
void HalVideoPresent(const USHORT *fb, int y0, int y1)
{
    present_rect(fb, 0, y0, HalBoard->Width, y1);
}

void HalVideoPresentRect(const USHORT *fb, int x0, int y0, int x1, int y1)
{
    present_rect(fb, x0, y0, x1, y1);
}

/* ---- KEYSC: 96-bit key image ---- */
#define KEYSC 0xA44B0000u
#ifndef EXQ_TEST_MAILBOX
#define EXQ_TEST_MAILBOX 0xACFF0000u
#endif
#define EXQ_KEYS EXQ_TEST_MAILBOX            /* test key image for the EX-word QEMU machine, see HalKeyScan */
void HalKeyScan(USHORT words[6])
{
    int sh7305 = HalBoard->Keys == KEYS_CP400 || HalBoard->Keys == KEYS_EXWORD;
    for (int i = 0; i < 6; i++) words[i] = sh7305 ? R16(KEYSC + 2 * i) : 0;
    if (HalBoard->Keys == KEYS_EXWORD) {
        /* ExQlem has no key input: tools/exq.py writes a key image here over the gdb stub. Two magic words that
         * must match (and a checksum) keep stray firmware data from ever looking like a key press. */
        volatile const unsigned *m = (volatile const unsigned *)EXQ_KEYS;
        if (m[0] == 0x45585131u && m[1] == 0xBA7A7ECEu) {
            unsigned a = m[2], b = m[3], c = m[4];
            if (m[5] == (a ^ b ^ c ^ 0x5A5A5A5Au))
                for (int i = 0; i < 6; i++) words[i] |= (USHORT)(((i < 2 ? a : i < 4 ? b : c) >> ((i & 1) * 16)) & 0xFFFF);
        }
    }
}

/* ---- ClassPad touch: controller on IIC0, address 0x40 ---- */
#define IIC   0xA4470000u
#define ICDR  R8(IIC + 0x00)
#define ICCR  R8(IIC + 0x04)
#define ICSR  R8(IIC + 0x08)
#define ICIC  R8(IIC + 0x0C)
#define ICCL  R8(IIC + 0x10)
#define ICCH  R8(IIC + 0x14)
static int iic_wait(UCHAR mask)
{
    for (int i = 0; i < 20000; i++) {
        if (ICSR & 0x0C) return 0;              /* lost arbitration or no ack */
        if (ICSR & mask) return 1;
    }
    return 0;
}
/* ---- EX-word touch: resistive panel controller on the same IIC0, addresses
 * 0x90/0x91; pen contact is bit 0 of port 0xA4050134, low. The sequence and
 * the calibration defaults follow gint-exword's src/touch/exword.c. ---- */
#define PEN_PORT R8(0xA4050134)
#define PEN_CTRL R16(0xA4050114)
#define FRQCR    R32(0xA4150000)
static int ex_budget;                           /* bounds every wait */

static int ex_wait(UCHAR flags)
{
    while (ex_budget > 0) {
        ex_budget--;
        UCHAR s = ICSR;
        if (s & 8) return 0;                    /* arbitration lost */
        if (s & flags) return 1;
    }
    return 0;
}
static void ex_begin(void)
{
    ICCR |= 0x80;
    int slow = (FRQCR & 15) == 3;
    ICCL = slow ? 0x12 : 0x25;
    ICCH = slow ? 0x0C : 0x19;
    ICSR &= 0xF1;
}
static void ex_end(void)
{
    ICIC = 0;
    ICCL = 0;
    ICCH = 0;
    ICCR &= 0x7F;
}
static int ex_start(void)
{
    ICIC = 3;
    ICCR = 0x94;
    if (!ex_wait(1)) return 0;
    ICIC = 2;
    return 1;
}
static int ex_send(UCHAR byte, UCHAR control)
{
    ICDR = byte;
    if (control) ICCR = control;
    if (control == 0x81) {                      /* turn around to receive */
        ICSR &= (UCHAR)~2;
        if (!ex_wait(0x0A)) return 0;
        ICIC = 3;
    }
    ICSR &= (UCHAR)~2;
    return ex_wait(0x0A);
}
static int ex_command(UCHAR command)
{
    ex_begin();
    if (!ex_start() || !ex_send(0x90, 0) || !ex_send(command, 0x90)) {
        ex_end();
        return 0;
    }
    ICSR &= (UCHAR)~2;
    while (ex_budget > 0 && (ICSR & 0x10)) ex_budget--;     /* bus busy */
    ex_end();
    return ex_budget > 0;
}
static int ex_word(int *out)
{
    int ok = 0;
    ex_begin();
    if (ex_start() && ex_send(0x91, 0x81)) {
        ICSR &= (UCHAR)~2;
        if (ex_wait(1)) {
            int high = ICDR;
            if (ex_wait(0x0A)) {
                ICCR = 0xC0;
                ICSR &= (UCHAR)~2;
                if (ex_wait(1)) {
                    /* let the controller act on the STOP request before ICDR is read: reading the last byte
                     * starts the next receive in ExQlem's I2C model if the stop has not been taken yet */
                    for (int d = 0; d < 300; d++) (void)ICSR;
                    *out = (high << 8) | ICDR;
                    while (ex_budget > 0 && (ICSR & 0x10)) ex_budget--;
                    ok = ex_budget > 0;
                }
            }
        }
    }
    ex_end();
    return ok;
}
/* median of three conversions; they must roughly agree */
static int ex_axis(UCHAR command, int tolerance, int *out)
{
    int discard, v[3];
    if (!ex_command(command) || !ex_word(&discard)) return 0;
    for (int i = 0; i < 3; i++) {
        if (!ex_word(&v[i])) return 0;
        v[i] >>= 4;
    }
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < 2 - pass; i++)
            if (v[i] > v[i + 1]) { int t = v[i]; v[i] = v[i + 1]; v[i + 1] = t; }
    if (v[0] < 10 || v[2] > 0xFF5 || v[2] - v[0] > tolerance) return 0;
    *out = v[1];
    return 1;
}
static int ex_pen_down(void)
{
    for (int i = 0; i < 5; i++)
        if (PEN_PORT & 1) return 0;
    return 1;
}
static int ex_scale(int raw, int offset, int scale, int size)
{
    int p = (raw - offset) * 256 / scale;
    return p < 0 ? 0 : p >= size ? size - 1 : p;
}
static int ex_touch(int *x, int *y)
{
    static int ready, backoff, lastX, lastY, lastGood;
    if (!ready) {
        int discard;
        ex_budget = 60000;
        ex_command(0x72);
        ex_command(0xC0);
        ex_word(&discard);
        PEN_CTRL = (USHORT)((PEN_CTRL & ~3) | 2);
        ready = 1;
    }
    if (!ex_pen_down()) return lastGood = 0;
    /* a controller that does not answer must not cost a timeout every tick */
    if (backoff) { backoff--; return 0; }
    int rawx, rawy, discard;
    ex_budget = 60000;
    int ok = ex_axis(0xC4, 0x50, &rawx) && ex_axis(0xD4, 0x70, &rawy);
    int dead = ex_budget <= 0;
    ex_budget = 100000;
    if (ex_command(0xC0)) ex_word(&discard);    /* power down between reads */
    if (!ex_pen_down()) return lastGood = 0;
    if (!ok) {
        if (dead) backoff = 100;
        if (!lastGood) return 0;
        lastGood--;                             /* ride over a bad sample */
        *x = lastX;
        *y = lastY;
        return 1;
    }
    /* the firmware keeps this panel's calibration in low RAM */
    const volatile LONG *c = (const volatile LONG *)0xAC000054;
    int xo = 0x7E, yo = 0xE9, xs = 0x689, ys = 0xB17;
    if (c[0] >= 0 && c[0] <= 0xFFF && c[1] >= 0 && c[1] <= 0xFFF && c[2] > 0 && c[3] > 0)
        xo = c[0], yo = c[1], xs = c[2], ys = c[3];
    lastX = *x = ex_scale(rawx, xo, xs, HalBoard->Width);
    lastY = *y = ex_scale(rawy, yo, ys, HalBoard->Height);
    lastGood = 2;
    return 1;
}
/* ---- fx-CP400 touch: report 0x84 from the controller at 0x40 on IIC0 ----
 * The transfer follows gint's interrupt state machine (src/touch/i2c_inth.c),
 * polled. The controller holds the clock after every byte until WAIT is
 * cleared, and the two pins have to be set up first. */
#define PJCR R16(0xA4050110)
#define PRCR R16(0xA405011C)
/* wait for a status flag; WAIT is left for the caller to clear */
static int cp_wait(UCHAR flag) { return iic_wait(flag); }
static int cp_next(UCHAR byte)                  /* send a byte at a WAIT */
{
    if (!cp_wait(0x02)) return 0;
    ICDR = byte;
    ICSR &= (UCHAR)~0x02;
    return 1;
}
/* The host may leave any of these as it likes between two runs, and the pen
 * line cannot be trusted until PR5 is an input: set up before looking at it. */
static void cp_pins(void)
{
    R32(0xA4150038) &= ~(1u << 11);             /* MSTPCR2: clock IIC0 */
    PJCR &= (USHORT)~0x0F00;                    /* PJ4, PJ5: the I2C lines */
    PRCR = (USHORT)((PRCR & ~0x0C00) | 0x0C00); /* PR5: the pen line, input */
}
static int cp_report(UCHAR b[16])
{
    int got = 0;
    ICCR = 0;                                   /* whatever was going on, drop it */
    ICDR = 0;
    ICCL = 0;
    ICCH = 0;
    ICSR = 0;
    ICIC = 0;
    ICCR = 0x80;
    for (int i = 0; i < 20000 && (ICSR & 0x10); i++) ;      /* bus busy */
    ICCL = 0x29;                                /* clock timing as the OS's */
    ICCH = 0x22;
    ICIC = 0x0D;
    ICCR = 0x94;                                /* start */
    if (!cp_wait(0x01)) goto stop;
    ICIC = 0x0E;
    ICDR = 0x40 << 1;                           /* address, write */
    if (!cp_next(0x84)) goto stop;              /* register */
    if (!cp_wait(0x02)) goto stop;
    ICCR = 0x94;                                /* repeated start */
    ICIC = 0x0F;
    ICSR &= (UCHAR)~0x02;
    if (!cp_wait(0x01)) goto stop;
    ICIC = 0x0E;
    ICDR = (0x40 << 1) | 1;                     /* address, read */
    if (!cp_wait(0x02)) goto stop;
    ICCR = 0x81;                                /* receive */
    ICSR &= (UCHAR)~0x02;
    for (int idle = 0; got < 16 && idle < 20000; idle++) {
        UCHAR status = ICSR;
        if (status & 0x0C) break;               /* lost arbitration, no ack */
        if (status & 0x02) {                    /* WAIT comes first */
            if (16 - got > 1 && (ICSR & 0x01)) b[got++] = ICDR, idle = 0;
            if (16 - got == 1) ICCR = 0xC0;     /* last: no ack, then stop */
            ICIC |= 0x01;
            ICSR &= (UCHAR)~0x02;
        } else if ((status & 0x01) && (ICIC & 0x01)) {
            ICIC &= (UCHAR)~0x01;
            if (got == 15)      /* let the stop go out first, or reading the
                                 * last byte can start another one */
                for (int i = 0; i < 2000 && (ICSR & 0x10); i++) ;
            b[got++] = ICDR;
            idle = 0;
        }
    }
stop:
    if (got < 16) ICCR = 0x90;
    for (int i = 0; i < 20000 && (ICSR & 0x10); i++) ;
    ICIC = 0;
    ICSR = 0;
    ICCR = 0;
    return got == 16;
}
int HalTouchRead(int *x, int *y)
{
    if (HalBoard->Lcd == LCD_EXWORD) return ex_touch(x, y);
    if (HalBoard->Lcd != LCD_CP400) return 0;
    cp_pins();
    if (PRDR & 0x20) return 0;                  /* no contact */
    UCHAR b[16];
    int ok = cp_report(b);
    if (!ok) return 0;
    int rawx = (b[0] << 8 | b[1]) >> 4, rawy = (b[2] << 8 | b[3]) >> 4;
    int px = (rawx - 0x20B) * 256 / 0x9B6, py = (rawy - 0xF4) * 256 / 0x66F;
    *x = px < 0 ? 0 : px > 319 ? 319 : px;
    *y = py < 0 ? 0 : py > 575 ? 575 : py;    /* 528..575: the icon strip under the screen */
    return 1;
}

/* Before the panel changes hands: wait until nothing touches it, reading the
 * reports meanwhile so that the controller is not left holding one. The other
 * side then starts from "pen up" with an idle bus. Bounded: a pen line stuck
 * low must not hang a shutdown. ClassPad only. */
void HalTouchRelease(void)
{
    if (!HalBoard || HalBoard->Lcd != LCD_CP400) return;
    cp_pins();
    UCHAR b[16];
    int quiet = 0;
    for (int reads = 0, turns = 0; quiet < 3000 && reads < 3000 && turns < 200000; turns++) {
        if (PRDR & 0x20) quiet++;
        else quiet = 0, reads++, cp_report(b);
        for (volatile int i = 0; i < 100; i++) ;
    }
}

/* The SH7305 RTC: R64CNT, then second, minute, hour, weekday, day, month as
 * bytes and the year as a word, two bytes apart, all BCD. Read only: Neptune
 * never sets or stops the clock the host OS owns. */
static ULONG bcd(ULONG v) { return (v >> 12) * 1000 + ((v >> 8) & 15) * 100 + ((v >> 4) & 15) * 10 + (v & 15); }
int HalReadRtc(HAL_TIME *t)
{
    ULONG base = HalBoard->RtcBase;
    if (!base) return 0;
    volatile UCHAR *r = (volatile UCHAR *)base;
    ULONG second, sub;
    for (int attempt = 0;; attempt++) {          /* no carry while reading */
        second = r[2];
        sub = r[0] & 127;
        t->Minute = (USHORT)bcd(r[4] & 0x7F);
        t->Hour = (USHORT)bcd(r[6] & 0x3F);
        t->Day = (USHORT)bcd(r[10] & 0x3F);
        t->Month = (USHORT)bcd(r[12] & 0x1F);
        t->Year = (USHORT)bcd(*(volatile USHORT *)(base + 14));
        if (r[2] == second || attempt == 3) break;
    }
    t->Second = (USHORT)bcd(second & 0x7F);
    t->Milliseconds = (USHORT)(sub * 1000 / 128);
    return t->Year >= 1980 && t->Year < 2100 && t->Month - 1u < 12 && t->Day - 1u < 31 &&
           t->Hour < 24 && t->Minute < 60 && t->Second < 60;
}
