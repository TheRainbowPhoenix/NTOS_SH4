/* Device control codes and structures shared by drivers and programs. */
#pragma once
#define IOCTL_CONSOLE_CLEAR    0x00010001u
/* in/out: CONSOLE_LINE. Edits a line that starts as Text[0..Length]; returns on
 * Enter, or on Tab so that the caller can complete a name and call again. */
#define IOCTL_CONSOLE_READLINE 0x00010002u
#define CONSOLE_LINE_MAX 128
typedef struct { unsigned Length, Cursor, Terminator; char Text[CONSOLE_LINE_MAX]; } CONSOLE_LINE;

/* Input queue values. Below 0x100 they are ASCII (Esc 27, Tab 9, Enter '\n',
 * Backspace 8, Ctrl+letter 1..26). Keyboards post these for the rest. */
enum {
    NKEY_LEFT = 0x100, NKEY_RIGHT, NKEY_UP, NKEY_DOWN, NKEY_HOME, NKEY_END, NKEY_DELETE,
    NKEY_SELECT_ON, NKEY_SELECT_OFF, NKEY_SELECT_ALL, NKEY_COPY, NKEY_PASTE,
    NKEY_PGUP, NKEY_PGDN,
    NKEY_F1, NKEY_F2, NKEY_F3, NKEY_F4, NKEY_F5, NKEY_F6, NKEY_F7, NKEY_F8, NKEY_F9, NKEY_F10,
    NKEY_RESIZE,                       /* the text grid changed size */
    /* ClassPad icon strip below the screen (tap = press and release on the icon) */
    NKEY_SETTINGS, NKEY_MENU, NKEY_MAIN, NKEY_FULL /* "Resize" icon */, NKEY_SWAP, NKEY_ROTATE,
    NKEY_ALT = 0x200                   /* NKEY_ALT | 'f': Alt+F */
};

/* Text-mode interface for full-screen programs (see sdk/include/conio.h).
 * A cell is a code page 437 character in the low byte and an attribute
 * (background << 4 | foreground) in the high byte. */
#define IOCTL_CONSOLE_GET_INFO     0x00010003u  /* out: CONSOLE_INFO */
#define IOCTL_CONSOLE_SET_COLOR    0x00010004u  /* in: int attribute, <0: startup */
#define IOCTL_CONSOLE_SET_FONT     0x00010005u  /* in: int height: 8, 10, 12 */
#define IOCTL_CONSOLE_WRITE_CELLS  0x00010006u  /* in: CONSOLE_CELLS */
#define IOCTL_CONSOLE_SET_CURSOR   0x00010007u  /* in: CONSOLE_CURSOR */
#define IOCTL_CONSOLE_READ_EVENT   0x00010008u  /* in: unsigned ms (~0u: forever), out: CONSOLE_EVENT */
#define IOCTL_CONSOLE_SET_KEYBOARD 0x00010009u  /* in: int visible */
typedef struct {
    int Columns, Rows, CursorX, CursorY, Attribute, FontHeight;
    int HasTouch, KeyboardVisible;
} CONSOLE_INFO;
/* Stride: cells from one row of the source to the next (0: Width) */
typedef struct { int X, Y, Width, Height; const unsigned short *Cells; int Stride; } CONSOLE_CELLS;
typedef struct { int X, Y, Visible; } CONSOLE_CURSOR;
enum { CON_EVENT_NONE, CON_EVENT_KEY, CON_EVENT_MOUSE_DOWN, CON_EVENT_MOUSE_DRAG, CON_EVENT_MOUSE_UP };
typedef struct { unsigned Type, Key; int X, Y; } CONSOLE_EVENT;   /* X, Y: cells */

/* Virtual consoles ("conhost"). A GUI program creates one, then every console call of the processes attached to it
 * (and of their descendants) goes to its cell grid instead of the screen; the host draws the grid and feeds it keys. */
#define IOCTL_CONSOLE_HOST_CREATE  0x0001000Au  /* in: CONSOLE_HOST_SIZE; the caller becomes the host (one per process) */
#define IOCTL_CONSOLE_HOST_ATTACH  0x0001000Bu  /* in: int pid of a process (usually the host's own child) */
#define IOCTL_CONSOLE_HOST_GET     0x0001000Cu  /* in: unsigned last version; out: CONSOLE_HOST_VIEW then cols*rows cells */
#define IOCTL_CONSOLE_HOST_KEY     0x0001000Du  /* in: unsigned key (the input queue encoding) */
#define IOCTL_CONSOLE_HOST_CLOSE   0x0001000Eu  /* no input: ends the clients, frees the console */
#define IOCTL_CONSOLE_HOST_BREAK   0x0001000Fu  /* Ctrl+C: the programs running in the console are ended (the shell stays) */
#define IOCTL_CONSOLE_HOST_RESIZE  0x00010010u  /* in: CONSOLE_HOST_SIZE; the window changed size: the grid follows, the text is kept */
typedef struct { int Columns, Rows; } CONSOLE_HOST_SIZE;
#define IOCTL_CONSOLE_HOST_HISTORY 0x00010011u  /* in: unsigned first row; out: unsigned First, Count, then Count rows of 100 cells (scroll-back) */
typedef struct { unsigned Version; int Columns, Rows, CursorX, CursorY, CursorVisible, Clients, Changed; unsigned Scrolled; } CONSOLE_HOST_VIEW;

/* Pointer events travel in the input queue next to keys, in pixels */
#define NINPUT_MOUSE(type, x, y) (0x80000000u | (unsigned)(type) << 28 | (unsigned)(x) << 14 | (unsigned)(y))
#define NINPUT_IS_MOUSE(v) (((v) & 0x80000000u) != 0)
#define NINPUT_TYPE(v) (((v) >> 28) & 7)
#define NINPUT_X(v) ((int)(((v) >> 14) & 0x3FFF))
#define NINPUT_Y(v) ((int)((v) & 0x3FFF))

#define IOCTL_LCD_GET_INFO    0x00020001u   /* out: LCD_INFO */
#define IOCTL_LCD_BLIT        0x00020002u   /* in: LCD_BLIT */
typedef struct { unsigned Width, Height, BitsPerPixel; } LCD_INFO;
typedef struct { int X, Y, Width, Height; const unsigned short *Pixels; } LCD_BLIT;
typedef struct { int X, Y, Pressed; } TOUCH_STATE;   /* \Device\Touch0 read */

/* net.sys: \Device\Net0 (\??\NET). One IOCTL; every operation is non-blocking and returns NS_AGAIN (-1) while it
 * would wait, so the caller sleeps and tries again. Results < 0 are the NS_* codes of drivers/net/netstack.h. */
#define IOCTL_NET_CALL 0x00070001u
enum {
    NETOP_SOCKET = 1,   /* A: 1 tcp, 2 udp -> Result: socket */
    NETOP_BIND,         /* Sock, A: ip, B: port (0: pick one) */
    NETOP_LISTEN,       /* Sock, A: backlog */
    NETOP_ACCEPT,       /* Sock -> Result: new socket, A: peer ip, B: peer port */
    NETOP_CONNECT,      /* Sock, A: ip, B: port (TCP starts the handshake) */
    NETOP_CSTATUS,      /* Sock -> Result: 0 connected, -1 pending, or an error */
    NETOP_SEND,         /* Sock, Length, Data -> Result: bytes taken */
    NETOP_RECV,         /* Sock, Length (max) -> Result: bytes (0: closed by the peer), Data */
    NETOP_SENDTO,       /* Sock, A: ip, B: port, Length, Data */
    NETOP_RECVFROM,     /* Sock, Length (max) -> Result, A: ip, B: port, Data */
    NETOP_AVAIL,        /* Sock -> Result: bytes that can be read now */
    NETOP_SHUTDOWN,     /* Sock: no more sending */
    NETOP_CLOSE,        /* Sock */
    NETOP_INFO,         /* Sock -> A: local ip, B: local port, C: peer ip, D: peer port */
    NETOP_RESOLVE,      /* Data: host name (zero-terminated) -> Result 0 and A: ip, or -1 pending, or an error */
    NETOP_STATUS,       /* -> A: 1 when the link is up, B: our ip, C: dns, D: 1 when a link device exists */
    NETOP_CONFIG,       /* A: our ip, B: the peer's ip (0: take what the peer assigns), C: dns */
    NETOP_PING          /* A: ip, B: sequence -> Result; Length: echo replies seen so far */
};
#define NET_DATA_MAX 1024
typedef struct { int Op, Sock, Result; unsigned A, B, C, D; int Length; unsigned char Data[NET_DATA_MAX]; } NET_CALL;
