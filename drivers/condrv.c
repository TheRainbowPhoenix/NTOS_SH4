/* condrv.sys: \Device\Console. Writes go to boot video; reads run a line
 * editor over the input queue that keyboard drivers feed: cursor movement,
 * selection, a clipboard, history, and Tab handed back to the shell. */
#include <ddk.h>
#include <neptuneio.h>

#define HISTORY 8
static char history[HISTORY][CONSOLE_LINE_MAX];
static ULONG historyCount;
static char clipboard[CONSOLE_LINE_MAX];
static ULONG clipLength;

typedef struct {
    char *text;                 /* not terminated */
    ULONG length, cursor, capacity;
    LONG anchor;                /* selection runs anchor..cursor; -1: none */
    int selecting;              /* movement keys extend the selection */
    ULONG shownLength, shownCursor;
    char shown[CONSOLE_LINE_MAX];       /* what the screen holds ... */
    char lit[CONSOLE_LINE_MAX];         /* ... and which of it is highlighted */
} EDITOR;

static void put(const char *s, ULONG n)
{
    char chunk[33];
    while (n) {
        ULONG part = n < 32 ? n : 32;
        memcpy(chunk, s, part);
        chunk[part] = 0;
        InbvDisplayString(chunk);
        s += part;
        n -= part;
    }
}
static void repeat(char c, ULONG n)
{
    while (n--) put(&c, 1);
}
static void selection(const EDITOR *e, ULONG *from, ULONG *to)
{
    *from = *to = e->cursor;
    if (e->anchor < 0) return;
    if ((ULONG)e->anchor < e->cursor) *from = (ULONG)e->anchor;
    else *to = (ULONG)e->anchor;
}
/* rewrites the screen from the first position that differs */
static void redraw(EDITOR *e)
{
    ULONG from, to, first = 0;
    selection(e, &from, &to);
    while (first < e->length && first < e->shownLength && e->shown[first] == e->text[first] &&
           e->lit[first] == (first >= from && first < to)) first++;
    int same = first == e->length && e->length == e->shownLength;
    /* if only the cursor moved, walk it there; else rewrite the tail */
    ULONG start = same ? e->shownCursor : first < e->shownCursor ? first : e->shownCursor;
    ULONG end = same ? e->cursor : e->length;
    InbvShowCursor(0);
    repeat('\b', e->shownCursor - start);
    if (same && e->cursor < start) repeat('\b', start - e->cursor);
    for (ULONG i = start; i < end; i++) {
        InbvSetInverse(i >= from && i < to);
        put(e->text + i, 1);
    }
    InbvSetInverse(0);
    if (!same) {
        ULONG drawn = e->length;
        if (e->shownLength > drawn) {
            repeat(' ', e->shownLength - drawn);
            drawn = e->shownLength;
        }
        repeat('\b', drawn - e->cursor);
    }
    for (ULONG i = 0; i < e->length; i++) {
        e->shown[i] = e->text[i];
        e->lit[i] = i >= from && i < to;
    }
    e->shownCursor = e->cursor;
    e->shownLength = e->length;
    InbvShowCursor(1);
}
/* takes the typed text off the screen, leaving the cursor after the prompt */
static void erase(EDITOR *e)
{
    InbvShowCursor(0);
    repeat('\b', e->shownCursor);
    repeat(' ', e->shownLength);
    repeat('\b', e->shownLength);
    e->shownCursor = e->shownLength = 0;
}
static void unselect(EDITOR *e) { e->anchor = -1; e->selecting = 0; }
static void remove_range(EDITOR *e, ULONG from, ULONG to)
{
    memmove(e->text + from, e->text + to, e->length - to);
    e->length -= to - from;
    e->cursor = from;
}
static int remove_selection(EDITOR *e)
{
    ULONG from, to;
    selection(e, &from, &to);
    unselect(e);
    if (from == to) return 0;
    remove_range(e, from, to);
    return 1;
}
static void insert(EDITOR *e, const char *s, ULONG n)
{
    remove_selection(e);
    if (n > e->capacity - e->length) n = e->capacity - e->length;
    memmove(e->text + e->cursor + n, e->text + e->cursor, e->length - e->cursor);
    memcpy(e->text + e->cursor, s, n);
    e->length += n;
    e->cursor += n;
}
static void move(EDITOR *e, ULONG to)
{
    if (e->selecting) {
        if (e->anchor < 0) e->anchor = (LONG)e->cursor;
    } else e->anchor = -1;
    e->cursor = to;
}
static void copy(EDITOR *e)
{
    ULONG from, to;
    selection(e, &from, &to);
    if (from == to) from = 0, to = e->length;       /* nothing selected: the line */
    clipLength = to - from;
    memcpy(clipboard, e->text + from, clipLength);
}
static void recall(EDITOR *e, ULONG index)
{
    const char *h = index < historyCount ? history[index] : "";
    ULONG n = (ULONG)strlen(h);
    if (n > e->capacity) n = e->capacity;
    memcpy(e->text, h, n);
    e->length = e->cursor = n;
    unselect(e);
}
static void remember(const EDITOR *e)
{
    if (!e->length) return;
    if (historyCount && strlen(history[historyCount - 1]) == e->length &&
        !memcmp(history[historyCount - 1], e->text, e->length)) return;
    if (historyCount == HISTORY) {
        memmove(history[0], history[1], sizeof(history[0]) * (HISTORY - 1));
        historyCount--;
    }
    memcpy(history[historyCount], e->text, e->length);
    history[historyCount++][e->length] = 0;
}

/* Returns '\n' or '\t'. Ctrl+C returns '\n' with an empty line. */
static int edit(EDITOR *e, int tabReturns)
{
    ULONG browse = historyCount;
    redraw(e);
    for (;;) {
        ULONG c = IoReadInput(), from, to;
        if (c == NKEY_PGUP || c == NKEY_PGDN) {     /* scroll-back: Page Up / Page Down on keyboards that have them */
            INBV_INFO i;
            InbvGetInfo(&i);
            InbvScrollBack(c == NKEY_PGUP ? (int)i.Rows - 1 : -((int)i.Rows - 1));
            continue;
        }
        InbvScrollBack(0);
        if (c == '\r' || c == '\n') break;
        if (c == '\t') {
            if (!tabReturns) continue;
            erase(e);
            return '\t';
        }
        switch (c) {
        case 8: case 127:
            if (!remove_selection(e) && e->cursor) remove_range(e, e->cursor - 1, e->cursor);
            break;
        case NKEY_DELETE:
            if (!remove_selection(e) && e->cursor < e->length) remove_range(e, e->cursor, e->cursor + 1);
            break;
        case 27:                                    /* Esc: clear, as cmd.exe does */
            unselect(e);
            e->length = e->cursor = 0;
            break;
        case 3:                                     /* Ctrl+C */
            unselect(e);
            e->cursor = e->length;
            redraw(e);
            InbvShowCursor(0);
            InbvDisplayString("^C\n");
            e->length = e->cursor = 0;
            PsRequestKill(PsCurrentProcessId());     /* a program reading its input ends; the shell ignores it */
            return '\n';
        case 26:                                    /* Ctrl+Z: end of input (DOS), when the line is empty */
            if (e->length) break;
            unselect(e);
            InbvShowCursor(0);
            InbvDisplayString("^Z\n");
            return 26;
        case NKEY_LEFT: move(e, e->cursor ? e->cursor - 1 : 0); break;
        case NKEY_RIGHT: move(e, e->cursor < e->length ? e->cursor + 1 : e->length); break;
        case NKEY_HOME: move(e, 0); break;
        case NKEY_END: move(e, e->length); break;
        case NKEY_UP: if (browse) recall(e, --browse); break;
        case NKEY_DOWN: if (browse < historyCount) recall(e, ++browse); break;
        case NKEY_SELECT_ON: e->selecting = 1; e->anchor = (LONG)e->cursor; break;
        case NKEY_SELECT_OFF: unselect(e); break;
        case 1: case NKEY_SELECT_ALL:               /* Ctrl+A */
            e->anchor = 0;
            e->cursor = e->length;
            e->selecting = 1;
            break;
        case NKEY_COPY:                             /* Ctrl+C stays "break" */
            copy(e);
            unselect(e);
            break;
        case 24:                                    /* Ctrl+X */
            selection(e, &from, &to);
            if (from != to) copy(e), remove_selection(e);
            break;
        case 22: case NKEY_PASTE:                   /* Ctrl+V */
            insert(e, clipboard, clipLength);
            break;
        default:
            if (c >= 32 && c < 127) {   /* pointer events and others drop out */
                char ch = (char)c;
                insert(e, &ch, 1);
            }
        }
        redraw(e);
    }
    unselect(e);
    e->cursor = e->length;
    redraw(e);
    InbvShowCursor(0);
    InbvDisplayString("\n");
    remember(e);
    return '\n';
}

static NTSTATUS con_write(PDEVICE_OBJECT d, PIRP irp)
{
    UNREFERENCED(d);
    put(irp->Buffer, irp->Length);
    return IoCompleteRequest(irp, STATUS_SUCCESS, irp->Length);
}
static NTSTATUS con_read(PDEVICE_OBJECT d, PIRP irp)
{
    UNREFERENCED(d);
    char line[CONSOLE_LINE_MAX];
    if (!irp->Length) return IoCompleteRequest(irp, STATUS_SUCCESS, 0);
    EDITOR e = { .text = line, .anchor = -1 };
    e.capacity = irp->Length - 1 < sizeof(line) - 1 ? irp->Length - 1 : sizeof(line) - 1;
    if (edit(&e, 0) == 26) return IoCompleteRequest(irp, STATUS_SUCCESS, 0);      /* EOF */
    memcpy(irp->Buffer, line, e.length);
    ((char *)irp->Buffer)[e.length] = '\n';
    return IoCompleteRequest(irp, STATUS_SUCCESS, e.length + 1);
}
static void read_event(CONSOLE_EVENT *e, ULONG ms)
{
    ULONG c, ticks = ms == ~0u ? ~0u : (ms + 9) / 10;
    memset(e, 0, sizeof(*e));
    if (!IoReadInputTimeout(&c, ticks)) return;
    if (NINPUT_IS_MOUSE(c)) {
        INBV_INFO i;
        InbvGetInfo(&i);
        e->Type = NINPUT_TYPE(c);
        e->X = NINPUT_X(c) / 8;
        e->Y = NINPUT_Y(c) / i.FontHeight;
        if (e->X >= i.Columns) e->X = i.Columns - 1;
        if (e->Y >= i.Rows) e->Y = i.Rows - 1;
        return;
    }
    e->Type = CON_EVENT_KEY;
    e->Key = c;
}
static NTSTATUS full_screen(PIRP irp)
{
    int value = irp->Buffer && irp->Length >= sizeof(int) ? *(const int *)irp->Buffer : 0;
    switch (irp->Code) {
    case IOCTL_CONSOLE_GET_INFO: {
        INBV_INFO i;
        if (!irp->OutBuffer || irp->OutLength < sizeof(CONSOLE_INFO)) break;
        InbvGetInfo(&i);
        CONSOLE_INFO *out = irp->OutBuffer;
        out->Columns = i.Columns;
        out->Rows = i.Rows;
        out->CursorX = i.CursorX;
        out->CursorY = i.CursorY;
        out->Attribute = i.Attribute;
        out->FontHeight = i.FontHeight;
        out->HasTouch = HalGetBoard()->HasTouch || HalGetBoard()->Keys == KEYS_SERIAL;
        out->KeyboardVisible = IoQueryKeyboardVisible();
        return IoCompleteRequest(irp, STATUS_SUCCESS, sizeof(*out));
    }
    case IOCTL_CONSOLE_SET_COLOR:
        if (value > 255) break;
        InbvSetColor(value);
        return IoCompleteRequest(irp, STATUS_SUCCESS, 0);
    case IOCTL_CONSOLE_SET_FONT:
        if (!InbvSetFont(value)) break;
        return IoCompleteRequest(irp, STATUS_SUCCESS, 0);
    case IOCTL_CONSOLE_WRITE_CELLS: {
        const CONSOLE_CELLS *c = irp->Buffer;
        if (!c || irp->Length < sizeof(*c) || !c->Cells || c->Width < 0 || c->Width > 100 ||
            c->Height < 0 || c->Height > 100 || c->Stride < 0 || c->Stride > 200) break;
        InbvWriteCells(c->X, c->Y, c->Width, c->Height, c->Cells, c->Stride);
        return IoCompleteRequest(irp, STATUS_SUCCESS, 0);
    }
    case IOCTL_CONSOLE_SET_CURSOR: {
        const CONSOLE_CURSOR *c = irp->Buffer;
        if (!c || irp->Length < sizeof(*c)) break;
        InbvSetCursor(c->X, c->Y, c->Visible);
        return IoCompleteRequest(irp, STATUS_SUCCESS, 0);
    }
    case IOCTL_CONSOLE_READ_EVENT:
        if (!irp->OutBuffer || irp->OutLength < sizeof(CONSOLE_EVENT)) break;
        read_event(irp->OutBuffer, irp->Length >= sizeof(int) ? (ULONG)value : ~0u);
        return IoCompleteRequest(irp, STATUS_SUCCESS, sizeof(CONSOLE_EVENT));
    case IOCTL_CONSOLE_SET_KEYBOARD:
        IoSetKeyboardVisible(value);
        return IoCompleteRequest(irp, STATUS_SUCCESS, 0);
    default:
        return IoCompleteRequest(irp, STATUS_INVALID_DEVICE_REQUEST, 0);
    }
    return IoCompleteRequest(irp, STATUS_INVALID_PARAMETER, 0);
}
static NTSTATUS con_control(PDEVICE_OBJECT d, PIRP irp)
{
    UNREFERENCED(d);
    if (irp->Code == IOCTL_CONSOLE_CLEAR) {
        InbvClear();
        return IoCompleteRequest(irp, STATUS_SUCCESS, 0);
    }
    if (irp->Code != IOCTL_CONSOLE_READLINE) return full_screen(irp);
    const CONSOLE_LINE *in = irp->Buffer;
    CONSOLE_LINE *out = irp->OutBuffer;
    if (!in || !out || irp->Length < sizeof(*in) || irp->OutLength < sizeof(*out) ||
        in->Length >= CONSOLE_LINE_MAX || in->Cursor > in->Length)
        return IoCompleteRequest(irp, STATUS_INVALID_PARAMETER, 0);
    char line[CONSOLE_LINE_MAX];
    memcpy(line, in->Text, in->Length);
    EDITOR e = { .text = line, .length = in->Length, .cursor = in->Cursor, .capacity = sizeof(line) - 1, .anchor = -1 };
    out->Terminator = (unsigned)edit(&e, 1);
    out->Length = e.length;
    out->Cursor = e.cursor;
    memcpy(out->Text, line, e.length);
    out->Text[e.length] = 0;
    return IoCompleteRequest(irp, STATUS_SUCCESS, sizeof(*out));
}
DRIVER_ENTRY(condrv)
{
    static const char *links[] = { "\\??\\CON", "\\??\\CONIN$", "\\??\\CONOUT$" };
    PDEVICE_OBJECT dev;
    {   /* scroll-back: 100 rows of 100 cells (20 KB), fewer if memory is short */
        PVOID memory = ExAllocatePoolWithTag(100 * 200, 0x42676F43);
        if (memory) InbvSetBackBuffer(memory, 100);
    }
    Driver->MajorFunction[IRP_MJ_READ] = con_read;
    Driver->MajorFunction[IRP_MJ_WRITE] = con_write;
    Driver->MajorFunction[IRP_MJ_DEVICE_CONTROL] = con_control;
    NTSTATUS st = IoCreateDevice(Driver, 0, "\\Device\\Console", &dev);
    for (ULONG i = 0; NT_SUCCESS(st) && i < ARRAYSIZE(links); i++)
        st = IoCreateSymbolicLink(links[i], "\\Device\\Console");
    return st;
}
