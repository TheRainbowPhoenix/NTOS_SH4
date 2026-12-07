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

typedef struct VCON VCON;
typedef struct {
    char *text;                 /* not terminated */
    ULONG length, cursor, capacity;
    VCON *v;                    /* the virtual console it edits on; 0: the screen */
    LONG anchor;                /* selection runs anchor..cursor; -1: none */
    int selecting;              /* movement keys extend the selection */
    ULONG shownLength, shownCursor;
    char shown[CONSOLE_LINE_MAX];       /* what the screen holds ... */
    char lit[CONSOLE_LINE_MAX];         /* ... and which of it is highlighted */
} EDITOR;


/* ---- virtual consoles: a cell grid owned by a host program (conhost.exe) ---- */
#define VC_MAX 4
#define VC_IN 64
#define VC_CLIENTS 8
#define VC_HIST 160
#define VC_HW 100
struct VCON {
    ULONG host;                          /* process id of the host; 0: free */
    int cols, rows, cx, cy, hidden, inverse, savedX, savedY;
    int escState, escCount, escPrivate, param[4];
    UCHAR attr, defAttr;
    USHORT *cells;
    ULONG capacity;                      /* cells allocated */
    USHORT *hist;                        /* scroll-back: VC_HIST rows of VC_HW cells (kept across consoles) */
    ULONG hcount;                        /* rows ever scrolled off the top */
    ULONG version;
    ULONG in[VC_IN], head, tail;
    KEVENT event;
    ULONG clients[VC_CLIENTS];
};
static VCON vcons[VC_MAX];
static const UCHAR ansiColor[8] = { 0, 4, 2, 6, 1, 5, 3, 7 };

static int vc_alive(ULONG pid) { return PsGetParentProcessId(pid) != ~0u; }
/* the console of the calling process: it is a descendant of a host (or was attached to one) */
static VCON *vc_of_caller(void)
{
    ULONG pid = PsCurrentProcessId();
    for (int depth = 0; depth < 12 && pid && pid != ~0u; depth++) {
        for (int i = 0; i < VC_MAX; i++) {
            if (!vcons[i].host) continue;
            if (depth && vcons[i].host == pid) {                     /* an ancestor is the host */
                if (!vc_alive(pid)) {                                 /* ... but it is gone (killed): so is everything in its console */
                    PsDescendants(pid, 1);
                    PsRequestKill(PsCurrentProcessId());
                }
                return &vcons[i];
            }
            for (int k = 0; k < VC_CLIENTS; k++)
                if (vcons[i].clients[k] == pid) return &vcons[i];
        }
        pid = PsGetParentProcessId(pid);
    }
    return 0;
}
static void vc_fill(VCON *v, int from, int to)
{
    for (int i = from; i < to; i++) v->cells[i] = (USHORT)(v->attr << 8 | ' ');
}
static void vc_scroll(VCON *v)
{
    if (v->hist) {                       /* the top row goes to the scroll-back */
        USHORT *d = v->hist + (size_t)(v->hcount % VC_HIST) * VC_HW;
        int n = v->cols < VC_HW ? v->cols : VC_HW;
        memcpy(d, v->cells, (size_t)n * 2);
        for (int i = n; i < VC_HW; i++) d[i] = 0x0720;
        v->hcount++;
    }
    memmove(v->cells, v->cells + v->cols, (size_t)(v->rows - 1) * v->cols * 2);
    vc_fill(v, (v->rows - 1) * v->cols, v->rows * v->cols);
    v->cy--;
}
static void vc_sgr(VCON *v, int p)
{
    int fg = v->attr & 15, bg = v->attr >> 4;
    if (p == 0) fg = v->defAttr & 15, bg = v->defAttr >> 4, v->inverse = 0;
    else if (p == 1) fg |= 8;
    else if (p == 22) fg &= 7;
    else if (p == 5) bg |= 8;
    else if (p == 25) bg &= 7;
    else if (p == 7) v->inverse = 1;
    else if (p == 27) v->inverse = 0;
    else if (p >= 30 && p <= 37) fg = (fg & 8) | ansiColor[p - 30];
    else if (p == 39) fg = v->defAttr & 15;
    else if (p >= 40 && p <= 47) bg = ansiColor[p - 40];
    else if (p == 49) bg = v->defAttr >> 4;
    else if (p >= 90 && p <= 97) fg = 8 | ansiColor[p - 90];
    else if (p >= 100 && p <= 107) bg = 8 | ansiColor[p - 100];
    v->attr = (UCHAR)(bg << 4 | fg);
}
static void vc_csi(VCON *v, char final)
{
    int a = v->escCount ? v->param[0] : 0, b = v->escCount > 1 ? v->param[1] : 0;
    int n = a ? a : 1, w = v->cols, here = v->cy * w + (v->cx < w ? v->cx : w - 1);
    switch (final) {
    case 'm':
        if (!v->escCount) vc_sgr(v, 0);
        for (int i = 0; i < v->escCount; i++) vc_sgr(v, v->param[i]);
        return;
    case 'H': case 'f': v->cy = n - 1; v->cx = b ? b - 1 : 0; break;
    case 'A': v->cy -= n; break;
    case 'B': v->cy += n; break;
    case 'C': v->cx += n; break;
    case 'D': v->cx -= n; break;
    case 'G': v->cx = n - 1; break;
    case 'J':
        vc_fill(v, a == 0 ? here : 0, a == 1 ? here + 1 : v->rows * w);
        if (a == 2) v->cx = v->cy = 0;
        return;
    case 'K': vc_fill(v, a == 0 ? here : v->cy * w, a == 1 ? here + 1 : (v->cy + 1) * w); return;
    case 's': v->savedX = v->cx; v->savedY = v->cy; return;
    case 'u': v->cx = v->savedX; v->cy = v->savedY; break;
    case 'h': case 'l': if (v->escPrivate && a == 25) v->hidden = final == 'l'; return;
    default: return;
    }
    if (v->cx < 0) v->cx = 0;
    if (v->cx >= w) v->cx = w - 1;
    if (v->cy < 0) v->cy = 0;
    if (v->cy >= v->rows) v->cy = v->rows - 1;
}
static void vc_cell(VCON *v, UCHAR c)
{
    if (v->cx >= v->cols) v->cx = 0, v->cy++;
    while (v->cy >= v->rows) vc_scroll(v);
    UCHAR a = v->inverse ? (UCHAR)(v->attr << 4 | v->attr >> 4) : v->attr;
    v->cells[v->cy * v->cols + v->cx] = (USHORT)(a << 8 | c);
    v->cx++;
}
static void vc_put(VCON *v, const char *s, ULONG n)
{
    for (; n; n--, s++) {
        UCHAR c = (UCHAR)*s;
        if (v->escState) {
            if (v->escState == 1) {
                v->escState = c == '[' ? 2 : 0;
                v->escCount = v->escPrivate = 0;
                memset(v->param, 0, sizeof(v->param));
            } else if (c == '?') v->escPrivate = 1;
            else if (c >= '0' && c <= '9') {
                if (!v->escCount) v->escCount = 1;
                if (v->param[v->escCount - 1] < 1000) v->param[v->escCount - 1] = v->param[v->escCount - 1] * 10 + c - '0';
            } else if (c == ';') {
                if (!v->escCount) v->escCount = 1;
                if (v->escCount < 4) v->escCount++;
            } else { v->escState = 0; vc_csi(v, (char)c); }
            continue;
        }
        if (c == 27) { v->escState = 1; continue; }
        if (c == '\n') v->cx = 0, v->cy++;
        else if (c == '\r') v->cx = 0;
        else if (c == '\t') do vc_cell(v, ' '); while (v->cx & 7);
        else if (c == '\b') {
            if (v->cx) v->cx--;
            else if (v->cy) v->cy--, v->cx = v->cols - 1;
        } else if (c == 7) continue;
        else vc_cell(v, c);
        while (v->cy >= v->rows) vc_scroll(v);
    }
    v->version++;
}
static int vc_pop(VCON *v, ULONG *key)
{
    if (v->head == v->tail) return 0;
    *key = v->in[v->tail];
    v->tail = (v->tail + 1) % VC_IN;
    return 1;
}
/* waits for a key of the virtual console; 0 when the host is gone or the time ran out */
static int vc_read(VCON *v, ULONG *key, ULONG ticks)
{
    for (;;) {
        if (vc_pop(v, key)) return 1;
        if (!v->host || !vc_alive(v->host)) return 0;
        ULONG wait = ticks == ~0u || ticks > 25 ? 25 : ticks;         /* wake now and then to see if the host died */
        KeWaitForSingleObject(&v->event, wait);
        if (vc_pop(v, key)) return 1;
        if (ticks != ~0u) { if (ticks <= wait) return 0; ticks -= wait; }
    }
}
static void vc_free(VCON *v)
{
    for (int k = 0; k < VC_CLIENTS; k++)
        if (v->clients[k] && vc_alive(v->clients[k])) PsRequestKill(v->clients[k]);
    PsDescendants(v->host, 1);
    v->host = 0;                                  /* the cells stay allocated (a straggler may still write there) */
    memset(v->clients, 0, sizeof(v->clients));
}
/* hosts that ended without closing: their consoles go, with the programs running in them */
static void vc_sweep(void)
{
    for (int i = 0; i < VC_MAX; i++)
        if (vcons[i].host && !vc_alive(vcons[i].host)) vc_free(&vcons[i]);
}
static VCON *vc_of_host(void)
{
    ULONG pid = PsCurrentProcessId();
    for (int i = 0; i < VC_MAX; i++) if (vcons[i].host == pid) return &vcons[i];
    return 0;
}
static NTSTATUS vc_host_control(PIRP irp)
{
    VCON *v = vc_of_host();
    vc_sweep();
    if (irp->Code == IOCTL_CONSOLE_HOST_CREATE) {
        const CONSOLE_HOST_SIZE *z = irp->Buffer;
        if (!z || irp->Length < sizeof(*z) || z->Columns < 10 || z->Columns > 100 || z->Rows < 4 || z->Rows > 60 || v)
            return IoCompleteRequest(irp, STATUS_INVALID_PARAMETER, 0);
        for (int i = 0; i < VC_MAX; i++) {
            if (vcons[i].host) continue;
            v = &vcons[i];
            {
                USHORT *keep = v->cells, *keepHist = v->hist;
                ULONG keepCap = v->capacity;
                memset(v, 0, sizeof(*v));
                v->cells = keep; v->capacity = keepCap;
                v->hist = keepHist;
                if (!v->hist) v->hist = ExAllocatePoolWithTag(VC_HIST * VC_HW * 2, 0x43764F43);
            }
            if (v->capacity < (ULONG)(z->Columns * z->Rows)) {
                if (v->cells) { ExFreePool(v->cells); v->cells = 0; v->capacity = 0; }
                v->cells = ExAllocatePoolWithTag((ULONG)(z->Columns * z->Rows * 2), 0x43764F43);
                if (!v->cells) return IoCompleteRequest(irp, STATUS_NO_MEMORY, 0);
                v->capacity = (ULONG)(z->Columns * z->Rows);
            }
            v->cols = z->Columns; v->rows = z->Rows;
            v->attr = v->defAttr = 0x07;
            KeInitializeEvent(&v->event, 1, 0);
            vc_fill(v, 0, v->cols * v->rows);
            v->version = 1;
            v->host = PsCurrentProcessId();
            return IoCompleteRequest(irp, STATUS_SUCCESS, 0);
        }
        return IoCompleteRequest(irp, STATUS_INSUFFICIENT_RESOURCES, 0);
    }
    if (!v) return IoCompleteRequest(irp, STATUS_INVALID_PARAMETER, 0);
    switch (irp->Code) {
    case IOCTL_CONSOLE_HOST_ATTACH: {
        ULONG pid = irp->Buffer && irp->Length >= 4 ? (ULONG)*(const int *)irp->Buffer : 0;
        if (!pid || !vc_alive(pid)) break;
        for (int k = 0; k < VC_CLIENTS; k++)
            if (!v->clients[k] || !vc_alive(v->clients[k])) { v->clients[k] = pid; return IoCompleteRequest(irp, STATUS_SUCCESS, 0); }
        return IoCompleteRequest(irp, STATUS_INSUFFICIENT_RESOURCES, 0);
    }
    case IOCTL_CONSOLE_HOST_GET: {
        ULONG need = (ULONG)(sizeof(CONSOLE_HOST_VIEW) + v->cols * v->rows * 2);
        CONSOLE_HOST_VIEW *out = irp->OutBuffer;
        ULONG last = irp->Buffer && irp->Length >= 4 ? *(const ULONG *)irp->Buffer : 0;
        if (!out || irp->OutLength < sizeof(*out)) break;
        out->Version = v->version; out->Columns = v->cols; out->Rows = v->rows;
        out->CursorX = v->cx < v->cols ? v->cx : v->cols - 1; out->CursorY = v->cy;
        out->CursorVisible = !v->hidden;
        out->Clients = (int)PsDescendants(v->host, 0);
        out->Changed = last != v->version;
        out->Scrolled = v->hcount;
        if (out->Changed && irp->OutLength >= need) {
            memcpy(out + 1, v->cells, (size_t)v->cols * v->rows * 2);
            return IoCompleteRequest(irp, STATUS_SUCCESS, need);
        }
        out->Changed = 0;
        return IoCompleteRequest(irp, STATUS_SUCCESS, sizeof(*out));
    }
    case IOCTL_CONSOLE_HOST_HISTORY: {      /* in: first absolute row wanted; out: First, Count, then Count rows of VC_HW cells */
        ULONG from = irp->Buffer && irp->Length >= 4 ? *(const ULONG *)irp->Buffer : 0, *o = irp->OutBuffer;
        ULONG oldest = v->hcount > VC_HIST ? v->hcount - VC_HIST : 0, n, room;
        if (!o || irp->OutLength < 8 + VC_HW * 2 || !v->hist) break;
        if (from < oldest) from = oldest;
        if (from > v->hcount) from = v->hcount;
        room = (irp->OutLength - 8) / (VC_HW * 2);
        n = v->hcount - from;
        if (n > room) n = room;
        o[0] = from; o[1] = n;
        for (ULONG i = 0; i < n; i++) memcpy((USHORT *)(o + 2) + i * VC_HW, v->hist + (size_t)((from + i) % VC_HIST) * VC_HW, VC_HW * 2);
        return IoCompleteRequest(irp, STATUS_SUCCESS, 8 + n * VC_HW * 2);
    }
    case IOCTL_CONSOLE_HOST_KEY: {
        ULONG next = (v->head + 1) % VC_IN;
        if (!irp->Buffer || irp->Length < 4) break;
        if (next != v->tail) { v->in[v->head] = *(const ULONG *)irp->Buffer; v->head = next; KeSetEvent(&v->event); }
        return IoCompleteRequest(irp, STATUS_SUCCESS, 0);
    }
    case IOCTL_CONSOLE_HOST_RESIZE: {
        const CONSOLE_HOST_SIZE *z = irp->Buffer;
        if (!z || irp->Length < sizeof(*z) || z->Columns < 10 || z->Columns > 100 || z->Rows < 4 || z->Rows > 60) break;
        if (z->Columns != v->cols || z->Rows != v->rows) {
            int nc = z->Columns, nr = z->Rows, drop = v->cy >= nr ? v->cy - nr + 1 : 0, keepc = nc < v->cols ? nc : v->cols;
            USHORT *cells = ExAllocatePoolWithTag((ULONG)(nc * nr * 2), 0x43764F43);
            if (!cells) return IoCompleteRequest(irp, STATUS_NO_MEMORY, 0);
            for (int i = 0; i < nc * nr; i++) cells[i] = (USHORT)(v->attr << 8 | ' ');
            for (int r = 0; r + drop < v->rows && r < nr; r++)
                memcpy(cells + r * nc, v->cells + (r + drop) * v->cols, (size_t)keepc * 2);
            if (v->cells) ExFreePool(v->cells);
            v->cells = cells; v->capacity = (ULONG)(nc * nr);
            v->cols = nc; v->rows = nr;
            v->cy -= drop;
            if (v->cx >= nc) v->cx = nc - 1;
            if (v->savedY >= nr) v->savedY = nr - 1;
            if (v->savedX >= nc) v->savedX = nc - 1;
            v->version++;
        }
        return IoCompleteRequest(irp, STATUS_SUCCESS, 0);
    }
    case IOCTL_CONSOLE_HOST_BREAK:
        PsDescendants(v->host, 1);
        return IoCompleteRequest(irp, STATUS_SUCCESS, 0);
    case IOCTL_CONSOLE_HOST_CLOSE:
        vc_free(v);
        return IoCompleteRequest(irp, STATUS_SUCCESS, 0);
    }
    return IoCompleteRequest(irp, STATUS_INVALID_PARAMETER, 0);
}
/* the screen and the keys of a console: the real ones, or a virtual console's */
static void o_cursor(VCON *v, int on) { if (!v) InbvShowCursor(on); }
static void o_inverse(VCON *v, int on) { if (v) v->inverse = on; else InbvSetInverse(on); }
static ULONG i_read(VCON *v)
{
    ULONG key;
    if (!v) return IoReadInput();
    if (!vc_read(v, &key, ~0u)) { PsRequestKill(PsCurrentProcessId()); return 26; }     /* the host is gone: end of input */
    return key;
}

static void put(VCON *v, const char *s, ULONG n)
{
    char chunk[33];
    if (v) { vc_put(v, s, n); return; }
    while (n) {
        ULONG part = n < 32 ? n : 32;
        memcpy(chunk, s, part);
        chunk[part] = 0;
        InbvDisplayString(chunk);
        s += part;
        n -= part;
    }
}
static void repeat(VCON *v, char c, ULONG n)
{
    while (n--) put(v, &c, 1);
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
    o_cursor(e->v, 0);
    repeat(e->v, '\b', e->shownCursor - start);
    if (same && e->cursor < start) repeat(e->v, '\b', start - e->cursor);
    for (ULONG i = start; i < end; i++) {
        o_inverse(e->v, i >= from && i < to);
        put(e->v, e->text + i, 1);
    }
    o_inverse(e->v, 0);
    if (!same) {
        ULONG drawn = e->length;
        if (e->shownLength > drawn) {
            repeat(e->v, ' ', e->shownLength - drawn);
            drawn = e->shownLength;
        }
        repeat(e->v, '\b', drawn - e->cursor);
    }
    for (ULONG i = 0; i < e->length; i++) {
        e->shown[i] = e->text[i];
        e->lit[i] = i >= from && i < to;
    }
    e->shownCursor = e->cursor;
    e->shownLength = e->length;
    o_cursor(e->v, 1);
}
/* takes the typed text off the screen, leaving the cursor after the prompt */
static void erase(EDITOR *e)
{
    o_cursor(e->v, 0);
    repeat(e->v, '\b', e->shownCursor);
    repeat(e->v, ' ', e->shownLength);
    repeat(e->v, '\b', e->shownLength);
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
        ULONG c = i_read(e->v), from, to;
        if (!e->v && (c == NKEY_PGUP || c == NKEY_PGDN)) {     /* scroll-back: Page Up / Page Down on keyboards that have them */
            INBV_INFO i;
            InbvGetInfo(&i);
            InbvScrollBack(c == NKEY_PGUP ? (int)i.Rows - 1 : -((int)i.Rows - 1));
            continue;
        }
        if (!e->v) InbvScrollBack(0);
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
            o_cursor(e->v, 0);
            put(e->v, "^C\n", 3);
            e->length = e->cursor = 0;
            PsRequestKill(PsCurrentProcessId());     /* a program reading its input ends; the shell ignores it */
            return '\n';
        case 26:                                    /* Ctrl+Z: end of input (DOS), when the line is empty */
            if (e->length) break;
            unselect(e);
            o_cursor(e->v, 0);
            put(e->v, "^Z\n", 3);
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
    o_cursor(e->v, 0);
    put(e->v, "\n", 1);
    remember(e);
    return '\n';
}

static NTSTATUS con_write(PDEVICE_OBJECT d, PIRP irp)
{
    UNREFERENCED(d);
    put(vc_of_caller(), irp->Buffer, irp->Length);
    return IoCompleteRequest(irp, STATUS_SUCCESS, irp->Length);
}
static NTSTATUS con_read(PDEVICE_OBJECT d, PIRP irp)
{
    UNREFERENCED(d);
    char line[CONSOLE_LINE_MAX];
    if (!irp->Length) return IoCompleteRequest(irp, STATUS_SUCCESS, 0);
    EDITOR e = { .text = line, .anchor = -1, .v = vc_of_caller() };
    e.capacity = irp->Length - 1 < sizeof(line) - 1 ? irp->Length - 1 : sizeof(line) - 1;
    if (edit(&e, 0) == 26) return IoCompleteRequest(irp, STATUS_SUCCESS, 0);      /* EOF */
    memcpy(irp->Buffer, line, e.length);
    ((char *)irp->Buffer)[e.length] = '\n';
    return IoCompleteRequest(irp, STATUS_SUCCESS, e.length + 1);
}
static void read_event(VCON *v, CONSOLE_EVENT *e, ULONG ms)
{
    ULONG c, ticks = ms == ~0u ? ~0u : (ms + 9) / 10;
    memset(e, 0, sizeof(*e));
    if (v) {
        if (!vc_read(v, &c, ticks)) { if (!v->host || !vc_alive(v->host)) PsRequestKill(PsCurrentProcessId()); return; }
        if (NINPUT_IS_MOUSE(c)) {
            e->Type = NINPUT_TYPE(c);
            e->X = NINPUT_X(c) / 8; e->Y = NINPUT_Y(c) / 12;
            if (e->X >= v->cols) e->X = v->cols - 1;
            if (e->Y >= v->rows) e->Y = v->rows - 1;
            return;
        }
        e->Type = CON_EVENT_KEY; e->Key = c;
        return;
    }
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
    VCON *v = vc_of_caller();
    int value = irp->Buffer && irp->Length >= sizeof(int) ? *(const int *)irp->Buffer : 0;
    switch (irp->Code) {
    case IOCTL_CONSOLE_GET_INFO: {
        INBV_INFO i;
        if (!irp->OutBuffer || irp->OutLength < sizeof(CONSOLE_INFO)) break;
        if (v) {
            CONSOLE_INFO *o = irp->OutBuffer;
            o->Columns = v->cols; o->Rows = v->rows; o->CursorX = v->cx; o->CursorY = v->cy;
            o->Attribute = v->defAttr; o->FontHeight = 12; o->HasTouch = 0; o->KeyboardVisible = 0;
            return IoCompleteRequest(irp, STATUS_SUCCESS, sizeof(*o));
        }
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
        if (v) {
            UCHAR a = value < 0 ? 0x07 : (UCHAR)value;
            v->defAttr = v->attr = a;
            for (int i = 0; i < v->cols * v->rows; i++) v->cells[i] = (USHORT)((v->cells[i] & 0xFF) | a << 8);
            v->version++;
            return IoCompleteRequest(irp, STATUS_SUCCESS, 0);
        }
        InbvSetColor(value);
        return IoCompleteRequest(irp, STATUS_SUCCESS, 0);
    case IOCTL_CONSOLE_SET_FONT:
        if (v) return IoCompleteRequest(irp, STATUS_SUCCESS, 0);          /* the host picks its own font */
        if (!InbvSetFont(value)) break;
        return IoCompleteRequest(irp, STATUS_SUCCESS, 0);
    case IOCTL_CONSOLE_WRITE_CELLS: {
        const CONSOLE_CELLS *c = irp->Buffer;
        if (!c || irp->Length < sizeof(*c) || !c->Cells || c->Width < 0 || c->Width > 100 ||
            c->Height < 0 || c->Height > 100 || c->Stride < 0 || c->Stride > 200) break;
        if (v) {
            int st = c->Stride ? c->Stride : c->Width;
            for (int j = 0; j < c->Height; j++)
                for (int i = 0; i < c->Width; i++) {
                    int x = c->X + i, y = c->Y + j;
                    if (x >= 0 && x < v->cols && y >= 0 && y < v->rows) v->cells[y * v->cols + x] = c->Cells[j * st + i];
                }
            v->version++;
            return IoCompleteRequest(irp, STATUS_SUCCESS, 0);
        }
        InbvWriteCells(c->X, c->Y, c->Width, c->Height, c->Cells, c->Stride);
        return IoCompleteRequest(irp, STATUS_SUCCESS, 0);
    }
    case IOCTL_CONSOLE_SET_CURSOR: {
        const CONSOLE_CURSOR *c = irp->Buffer;
        if (!c || irp->Length < sizeof(*c)) break;
        if (v) { v->cx = c->X; v->cy = c->Y; v->hidden = !c->Visible; v->version++; return IoCompleteRequest(irp, STATUS_SUCCESS, 0); }
        InbvSetCursor(c->X, c->Y, c->Visible);
        return IoCompleteRequest(irp, STATUS_SUCCESS, 0);
    }
    case IOCTL_CONSOLE_READ_EVENT:
        if (!irp->OutBuffer || irp->OutLength < sizeof(CONSOLE_EVENT)) break;
        read_event(v, irp->OutBuffer, irp->Length >= sizeof(int) ? (ULONG)value : ~0u);
        return IoCompleteRequest(irp, STATUS_SUCCESS, sizeof(CONSOLE_EVENT));
    case IOCTL_CONSOLE_SET_KEYBOARD:
        if (!v) IoSetKeyboardVisible(value);
        return IoCompleteRequest(irp, STATUS_SUCCESS, 0);
    default:
        return IoCompleteRequest(irp, STATUS_INVALID_DEVICE_REQUEST, 0);
    }
    return IoCompleteRequest(irp, STATUS_INVALID_PARAMETER, 0);
}
static NTSTATUS con_control(PDEVICE_OBJECT d, PIRP irp)
{
    UNREFERENCED(d);
    if (irp->Code >= IOCTL_CONSOLE_HOST_CREATE && irp->Code <= IOCTL_CONSOLE_HOST_HISTORY) return vc_host_control(irp);
    if (irp->Code == IOCTL_CONSOLE_CLEAR) {
        VCON *v = vc_of_caller();
        if (v) { vc_fill(v, 0, v->cols * v->rows); v->cx = v->cy = 0; v->version++; return IoCompleteRequest(irp, STATUS_SUCCESS, 0); }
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
    EDITOR e = { .text = line, .length = in->Length, .cursor = in->Cursor, .capacity = sizeof(line) - 1, .anchor = -1, .v = vc_of_caller() };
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
