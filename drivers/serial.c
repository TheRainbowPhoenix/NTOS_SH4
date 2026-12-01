/* serial.sys: \Device\Serial0 over the board's debug UART; received bytes also
 * feed the console input queue, with the ANSI sequences of a terminal's cursor
 * keys translated. The ClassPad port still needs its own SCIF set-up before
 * ScifBase can be filled in for that board. */
#include <ddk.h>
#include <neptuneio.h>

static int state;               /* 0 plain, 1 after Esc, 2 after Esc [ , 3 after Esc O */
static int params[3], count, mouse, quiet;

/* an xterm mouse report (a program asks for them with ?1000h ?1006h) */
static void pointer(int release)
{
    INBV_INFO i;
    InbvGetInfo(&i);
    int button = params[0], x = params[1] - 1, y = params[2] - 1;
    if ((button & ~32) != 0 || x < 0 || y < 0) return;     /* left button only */
    unsigned type = release ? CON_EVENT_MOUSE_UP : button & 32 ? CON_EVENT_MOUSE_DRAG : CON_EVENT_MOUSE_DOWN;
    IoPostInput(NINPUT_MOUSE(type, x * 8 + 4, y * i.FontHeight + i.FontHeight / 2));
}
static void receive(int c)
{
    quiet = 0;
    if (state == 1) {
        count = mouse = 0;
        params[0] = params[1] = params[2] = 0;
        if (c == '[') { state = 2; return; }
        if (c == 'O') { state = 3; return; }
        state = 0;
        if ((c | 32) >= 'a' && (c | 32) <= 'z') { IoPostInput(NKEY_ALT | (c | 32)); return; }
        IoPostInput(27);
    } else if (state == 3) {
        state = 0;
        if (c >= 'P' && c <= 'S') IoPostInput(NKEY_F1 + (c - 'P'));
        else if (c == 'H' || c == 'F') IoPostInput(c == 'H' ? NKEY_HOME : NKEY_END);
        return;
    } else if (state == 2) {
        if (c >= '0' && c <= '9') { if (params[count] < 1000) params[count] = params[count] * 10 + c - '0'; return; }
        if (c == ';') { if (count < 2) count++; return; }
        if (c == '<') { mouse = 1; return; }
        state = 0;
        if (mouse) { pointer(c == 'm'); return; }
        int n = params[0];
        ULONG key = c == 'A' ? NKEY_UP : c == 'B' ? NKEY_DOWN : c == 'C' ? NKEY_RIGHT :
                    c == 'D' ? NKEY_LEFT : c == 'H' ? NKEY_HOME : c == 'F' ? NKEY_END : 0;
        if (c == '~')
            key = n == 1 || n == 7 ? NKEY_HOME : n == 4 || n == 8 ? NKEY_END : n == 3 ? NKEY_DELETE :
                  n == 5 ? NKEY_PGUP : n == 6 ? NKEY_PGDN :
                  n >= 11 && n <= 15 ? NKEY_F1 + (n - 11) : n >= 17 && n <= 21 ? NKEY_F6 + (n - 17) : 0;
        if (key) IoPostInput(key);
        return;
    }
    if (c == 27) state = 1;
    else IoPostInput(c == '\r' ? '\n' : (ULONG)c);
}
static void poll(void)
{
    /* take only what the queue can hold; the rest stays in the UART */
    int any = 0;
    for (int i = 0; i < 16; i++) {
        int c = HalDebugGetc();
        if (c < 0) break;
        receive(c);
        any = 1;
    }
    /* an Esc with nothing after it for 50 ticks was the Esc key */
    if (!any && state && ++quiet >= 50) {
        if (state == 1) IoPostInput(27);
        state = 0;
    }
}
static NTSTATUS serial_write(PDEVICE_OBJECT d, PIRP irp)
{
    UNREFERENCED(d);
    for (ULONG i = 0; i < irp->Length; i++) HalDebugPutc(((char *)irp->Buffer)[i]);
    return IoCompleteRequest(irp, STATUS_SUCCESS, irp->Length);
}
DRIVER_ENTRY(serial)
{
    PDEVICE_OBJECT dev;
    if (HalGetBoard()->Keys != KEYS_SERIAL) return STATUS_NO_SUCH_DEVICE;
    Driver->MajorFunction[IRP_MJ_WRITE] = serial_write;
    NTSTATUS st = IoCreateDevice(Driver, 0, "\\Device\\Serial0", &dev);
    if (NT_SUCCESS(st)) KeRegisterTickCallback(poll);
    return st;
}
