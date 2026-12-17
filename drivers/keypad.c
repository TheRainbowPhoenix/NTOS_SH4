/* keypad.sys: scans the key matrix from the clock tick and posts characters.
 * One driver, one table per keyboard. Positions are row (byte of the matrix
 * image) and column (bit).
 * ClassPad positions are from wince-classpad's BSP, EX-word positions from
 * gint-exword. Not yet run on hardware. */
#include <ddk.h>
#include <neptuneio.h>

typedef struct { UCHAR row, col; USHORT normal, shifted; } KEY;   /* USHORT: the D-pad codes are 0x1xx */
/* ClassPad: "code" ab means row b, column a-1 */
#define CP(code, n, s) { (code) % 10, (code) / 10 - 1, n, s }
static const KEY cp400[] = {
    CP(20, 27, 27), CP(82, 8, 8), CP(31, '\n', '\n'),
    CP(76, 'x', 'X'), CP(75, 'y', 'Y'), CP(63, 'z', 'Z'),
    CP(86, '=', '='), CP(66, '(', '('), CP(56, ')', ')'), CP(46, ',', ','),
    CP(65, '7', '7'), CP(64, '8', '8'), CP(62, '9', '9'), CP(71, '/', '\\'),
    CP(55, '4', '4'), CP(54, '5', '5'), CP(52, '6', '6'), CP(61, '*', '*'),
    CP(45, '1', '1'), CP(44, '2', '2'), CP(42, '3', '3'), CP(51, '-', '_'),
    CP(35, '0', '0'), CP(34, '.', ':'), CP(32, ' ', ' '), CP(41, '+', '+'),
    CP(72, '^', '^'), CP(36, '-', '-'),
    /* the D-pad: positions as wince-classpad's fx-CP400 layout */
    CP(73, NKEY_LEFT, NKEY_HOME), CP(84, NKEY_UP, NKEY_UP), CP(74, NKEY_DOWN, NKEY_DOWN),
    CP(83, NKEY_RIGHT, NKEY_END),
};
#define CP_KEYBOARD_ROW 5                       /* the "Keyboard" key, code 85 */
#define CP_KEYBOARD_COL 7
#define CP_SHIFT_ROW 1
#define CP_SHIFT_COL 7
/* EX-word: row and column from gint-exword's matrix table (src/keysc/keydev.c).
 * ALPHA turns Q..P into digits and A into a dot. */
static const KEY exword[] = {
    {3,1,'q','Q'}, {3,2,'w','W'}, {4,1,'e','E'}, {5,1,'r','R'}, {5,2,'t','T'},
    {7,4,'y','Y'}, {6,1,'u','U'}, {6,2,'i','I'}, {7,1,'o','O'}, {8,1,'p','P'},
    {3,3,'a','A'}, {4,2,'s','S'}, {4,3,'d','D'}, {5,3,'f','F'}, {7,5,'g','G'},
    {6,5,'h','H'}, {6,3,'j','J'}, {7,2,'k','K'}, {8,2,'l','L'},
    {3,5,'z','Z'}, {4,4,'x','X'}, {5,4,'c','C'}, {5,5,'v','V'}, {5,7,'b','B'},
    {6,4,'n','N'}, {7,3,'m','M'},
};
/* keys that do not produce a letter */
static const struct { UCHAR row, col; USHORT code; } exwordKeys[] = {
    {8,4,8},          /* DEL */          {6,6,'\n'},        /* EXE */
    {5,6,27},         /* EXIT */         {4,5,' '},          /* ZOOM: space */
    {8,6,'\t'},       /* JUMP: tab */    {3,6,NKEY_UP},      /* HISTORY */
    {7,6,NKEY_UP},    {6,7,NKEY_DOWN},   {7,7,NKEY_LEFT},    {8,7,NKEY_RIGHT},
    {3,7,NKEY_PGUP},  {4,7,NKEY_PGDN},
    {1,1,NKEY_F1},    {1,2,NKEY_F2},     {1,3,NKEY_F3},      {1,4,NKEY_F4},
    {1,5,NKEY_F5},    {1,6,NKEY_F6},     {1,7,NKEY_F7},      {2,1,NKEY_F10},
};
#define EX_SHIFT_ROW 3
#define EX_SHIFT_COL 4
#define EX_ALPHA_ROW 8
#define EX_ALPHA_COL 3
#define EX_AUDIO_ROW 8          /* the AUDIO and LAYOUT keys: touch keyboard */
#define EX_AUDIO_COL 5
#define EX_LAYOUT_ROW 4
#define EX_LAYOUT_COL 6

static USHORT previous[6];
static ULONG phase;

static int down(const USHORT *w, int row, int col)
{
    /* word w, bit b <-> row 2w + b/8, column b%8 */
    return (w[row >> 1] >> ((row & 1) * 8 + col)) & 1;
}
static int pressed(const USHORT *now, int row, int col)
{
    return down(now, row, col) && !down(previous, row, col);
}
static void exword_poll(const USHORT *now)
{
    int shift = down(now, EX_SHIFT_ROW, EX_SHIFT_COL), alpha = down(now, EX_ALPHA_ROW, EX_ALPHA_COL);
    for (ULONG i = 0; i < ARRAYSIZE(exword); i++) {
        if (!pressed(now, exword[i].row, exword[i].col)) continue;
        UCHAR c = (UCHAR)(shift ? exword[i].shifted : exword[i].normal);
        if (alpha) {
            if (i < 10) c = (UCHAR)(shift ? "!@#$%^&*()"[i] : "1234567890"[i]);
            else if (exword[i].normal == 'a') c = shift ? ':' : '.';
        }
        IoPostInput(c);
    }
    if (shift && down(now, 6, 6) && pressed(now, 8, 4)) { PsRequestKill(PS_KILL_ALL); memcpy(previous, now, sizeof(previous)); return; }   /* Shift + EXE + DEL: soft reboot */
    if (shift && pressed(now, 8, 4)) { PsRequestKill(0); return; }       /* Shift + DEL */
    for (ULONG i = 0; i < ARRAYSIZE(exwordKeys); i++)
        if (pressed(now, exwordKeys[i].row, exwordKeys[i].col)) IoPostInput(exwordKeys[i].code);
    if (pressed(now, EX_AUDIO_ROW, EX_AUDIO_COL) || pressed(now, EX_LAYOUT_ROW, EX_LAYOUT_COL)) {
        IoSetKeyboardVisible(!IoQueryKeyboardVisible());
        IoPostInput(NKEY_RESIZE);
    }
}
/* ExQlem has no key input: tools/exq.py queues characters here over the gdb stub (two magic words must match, so
 * stray firmware data is never taken for input) */
typedef struct { unsigned magic1, magic2, head, tail; unsigned char buf[128]; } EXQ_CHARS;
#ifndef EXQ_TEST_MAILBOX
#define EXQ_TEST_MAILBOX 0xACFF0000u
#endif
static void exq_chars(void)
{
    volatile EXQ_CHARS *q = (volatile EXQ_CHARS *)(EXQ_TEST_MAILBOX + 0x100u);
    if (q->magic1 != 0x45585132u || q->magic2 != 0xC4A25EEDu) return;
    for (int n = 0; q->tail != q->head && n < 16; n++, q->tail++) IoPostInput(q->buf[q->tail & 127]);
}
static void poll(void)
{
    static int started;
    if (++phase & 1) return;                    /* 20 ms: also the debounce */
    USHORT now[6];
    HalKeyScan(now);
    /* what is down, or stuck, at the first look is not a press */
    if (!started) memcpy(previous, now, sizeof(previous)), started = 1;
    if (HalGetBoard()->Keys == KEYS_EXWORD) { exword_poll(now); exq_chars(); }
    else {
        int shift = down(now, CP_SHIFT_ROW, CP_SHIFT_COL);
        if (shift && down(now, 1, 2) && pressed(now, 2, 7)) {          /* Shift + EXE (code 31: row 1, column 2) + Clear: soft reboot */
            PsRequestKill(PS_KILL_ALL);
            memcpy(previous, now, sizeof(previous));
            return;
        }
        if (shift && pressed(now, 2, 7)) {                  /* Shift + Clear (code 82: row 2, column 7): end the running program */
            PsRequestKill(0);
            memcpy(previous, now, sizeof(previous));
            return;
        }
        for (ULONG i = 0; i < ARRAYSIZE(cp400); i++)
            if (pressed(now, cp400[i].row, cp400[i].col))
                IoPostInput(shift ? cp400[i].shifted : cp400[i].normal);
        if (pressed(now, CP_KEYBOARD_ROW, CP_KEYBOARD_COL)) {
            IoSetKeyboardVisible(!IoQueryKeyboardVisible());
            IoPostInput(NKEY_RESIZE);
        }
    }
    memcpy(previous, now, sizeof(previous));
}
DRIVER_ENTRY(keypad)
{
    UNREFERENCED(Driver);
    ULONG keys = HalGetBoard()->Keys;
    if (keys != KEYS_CP400 && keys != KEYS_EXWORD) return STATUS_NO_SUCH_DEVICE;
    KeRegisterTickCallback(poll);
    return STATUS_SUCCESS;
}
