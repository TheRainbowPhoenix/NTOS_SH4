/* win32k: USER.  Window classes, the window tree and z-order, visibility and invalidation,
 * message queues, timers, input routing and the desktop.  Window procedures live in user mode:
 * win32k only stores their addresses and queues messages; user32 calls them (the SendMessage
 * family never enters the kernel).  See wm.c for the look-and-feel policy. */
#include "w32.h"

static Cls classes[MAX_CLS];
static Wnd wnd[MAX_WND];
static Queue queues[MAX_Q];
static Timer timers[MAX_TIMER];
static HND focus_h, active_h, capture_h;
static int metrics[SMX_COUNT];
static KEVENT big_lock;
static int w32_started;
static int created_count;
extern unsigned PsGetCurrentThreadId(void);

/* ------------------------------------------------------------------ handles */
static HND hwnd_of(int i) { return (HND)(wnd[i].seq << 8 | (i + 1)); }
static int idx_of(HND h)
{
    unsigned i = h & 0xFF;
    if (!h || !i || i > MAX_WND) return NONE;
    Wnd *w = &wnd[i - 1];
    return w->used && w->seq == (USHORT)(h >> 8) ? (int)i - 1 : NONE;
}
static Wnd *W(HND h) { int i = idx_of(h); return i == NONE ? 0 : &wnd[i]; }
int w32_menu_of(const Wnd *w) { return !(w->style & WS_CHILD) && w->id != 0; }
static void tile_swap(void);
static int is_child(const Wnd *w) { return (w->style & WS_CHILD) != 0; }

/* ------------------------------------------------------------------ queues */
static Queue *queue_of(unsigned tid, int create)
{
    for (int i = 0; i < MAX_Q; i++)
        if (queues[i].used && queues[i].tid == tid) return &queues[i];
    if (!create) return 0;
    for (int i = 0; i < MAX_Q; i++)
        if (!queues[i].used) {
            memset(&queues[i], 0, sizeof queues[i]);
            queues[i].used = 1;
            queues[i].tid = tid;
            KeInitializeEvent(&queues[i].ev, 1, 0);
            return &queues[i];
        }
    return 0;
}
static void queue_post(Queue *q, HND h, unsigned msg, W32_ARG wp, W32_ARG lp, int px, int py)
{
    if (!q) return;
    if (msg == WM_MOUSEMOVE && q->count) {       /* coalesce mouse moves */
        W32_MSG *last = &q->m[(q->head + q->count - 1) % Q_MSGS];
        if (last->message == WM_MOUSEMOVE && last->hwnd == h) {
            last->wParam = wp; last->lParam = lp; last->ptx = px; last->pty = py;
            return;
        }
    }
    if (q->count >= Q_MSGS) return;
    W32_MSG *m = &q->m[(q->head + q->count) % Q_MSGS];
    q->count++;
    m->hwnd = h; m->message = msg; m->wParam = wp; m->lParam = lp; m->time = KeQueryTickCount() * TICK_MS;
    m->ptx = px; m->pty = py;
    KeSetEvent(&q->ev);
}
static void post_to_window(HND h, unsigned msg, W32_ARG wp, W32_ARG lp)
{
    Wnd *w = W(h);
    if (w) queue_post(queue_of(w->tid, 0), h, msg, wp, lp, 0, 0);
}
static void queue_purge(HND h)
{
    for (int i = 0; i < MAX_Q; i++) {
        Queue *q = &queues[i];
        if (!q->used) continue;
        int n = 0;
        for (int k = 0; k < q->count; k++) {
            W32_MSG m = q->m[(q->head + k) % Q_MSGS];
            if (m.hwnd != h) q->m[(q->head + n++) % Q_MSGS] = m;
        }
        q->count = n;
    }
}

/* ------------------------------------------------------------------ metrics */
static void metrics_refresh(void) { wm->metrics(metrics); }

/* ------------------------------------------------------------------ visibility, regions */
static int visible_chain(int i)
{
    for (; i != NONE && i != DESKTOP; i = wnd[i].parent)
        if (!(wnd[i].style & WS_VISIBLE) || wnd[i].zoom == 1) return 0;
    return 1;
}
static void visible_region(int i, int nc, Rgn *out)
{
    const Wnd *w = &wnd[i];
    out->n = 0;
    if (!visible_chain(i)) return;
    const W32_RECT *r = nc ? &w->rect : &w->client;
    rgn_set(out, r->left, r->top, r->right, r->bottom);
    int cur = i;
    for (;;) {
        int p = wnd[cur].parent;
        if (p == NONE) break;
        if (p != DESKTOP) rgn_intersect_rect(out, &wnd[p].client);
        for (int s = wnd[p].child; s != NONE && s != cur; s = wnd[s].next)
            if ((wnd[s].style & WS_VISIBLE) && wnd[s].zoom != 1) rgn_subtract_rect(out, &wnd[s].rect);
        if (p == DESKTOP) break;
        cur = p;
    }
    if (!nc && (w->style & WS_CLIPCHILDREN))
        for (int c = w->child; c != NONE; c = wnd[c].next)
            if (wnd[c].style & WS_VISIBLE) rgn_subtract_rect(out, &wnd[c].rect);
    W32_RECT scr = { 0, 0, HalGetBoard()->Width, HalGetBoard()->Height };
    rgn_intersect_rect(out, &scr);
}

/* DCs on the screen */
static HND screen_dc(int i, int nc, int window_dc)
{
    HND h = dc_alloc();
    DC *d = dc_get(h);
    if (!d) return 0;
    d->screen = 1;
    d->window = (UCHAR)window_dc;
    d->hwnd = i == NONE ? 0 : hwnd_of(i);
    dc_attach_screen(d);
    if (i == NONE) {
        d->sys = (Rgn){ 1, { { 0, 0, d->sw, d->sh } } };
        d->ox = d->oy = 0;
    } else {
        visible_region(i, nc, &d->sys);
        d->ox = nc ? wnd[i].rect.left : wnd[i].client.left;
        d->oy = nc ? wnd[i].rect.top : wnd[i].client.top;
    }
    d->vx = d->ox;
    d->vy = d->oy;
    dc_reclip(d);
    return h;
}

/* ------------------------------------------------------------------ invalidation and the desktop */
static void inv_add(Wnd *w, const W32_RECT *r, int erase)
{
    W32_RECT t;
    if (!rect_intersect(&t, r, &w->rect)) return;
    rect_union(&w->inv, w->has_inv ? &w->inv : &t, &t);
    w->has_inv = 1;
    if (erase) w->erase = 1;
    W32_RECT in;
    if (!rect_intersect(&in, &t, &w->client) || in.left != t.left || in.top != t.top || in.right != t.right || in.bottom != t.bottom)
        w->inv_nc = 1;
}
static void invalidate_tree(int first, const W32_RECT *r)
{
    for (int i = first; i != NONE; i = wnd[i].next) {
        Wnd *w = &wnd[i];
        if (!(w->style & WS_VISIBLE) || w->zoom == 1) continue;
        W32_RECT t;
        if (!rect_intersect(&t, r, &w->rect)) continue;
        inv_add(w, &t, 1);
        invalidate_tree(w->child, &t);
    }
}
static void desktop_paint(const W32_RECT *r)
{
    HND h = screen_dc(NONE, 0, 0);
    DC *d = dc_get(h);
    if (!d) return;
    Rgn open;
    rgn_set(&open, r->left, r->top, r->right, r->bottom);
    for (int i = wnd[DESKTOP].child; i != NONE; i = wnd[i].next)
        if ((wnd[i].style & WS_VISIBLE) && wnd[i].zoom != 1) rgn_subtract_rect(&open, &wnd[i].rect);
    COLORREF col = 0x808000;        /* teal-ish desktop, as the Windows 3.1 default is */
    for (int k = 0; k < open.n; k++) {
        W32_RECT a = open.r[k];
        fill_clipped(d, &a, RGB565(col), R2_COPYPEN);
    }
    d->used = 0;
}
/* something changed in the region r of the screen: repaint what is there */
static void expose(const W32_RECT *r)
{
    W32_RECT scr = { 0, 0, HalGetBoard()->Width, HalGetBoard()->Height }, t;
    if (!rect_intersect(&t, r, &scr)) return;
    desktop_paint(&t);
    invalidate_tree(wnd[DESKTOP].child, &t);
}

/* ------------------------------------------------------------------ window tree */
static void unlink_window(int i)
{
    Wnd *w = &wnd[i];
    if (w->parent == NONE) return;
    if (w->prev != NONE) wnd[w->prev].next = w->next;
    else wnd[w->parent].child = w->next;
    if (w->next != NONE) wnd[w->next].prev = w->prev;
    w->next = w->prev = NONE;
}
static void link_top(int i, int parent)
{
    Wnd *w = &wnd[i];
    w->parent = parent;
    w->prev = NONE;
    w->next = wnd[parent].child;
    if (w->next != NONE) wnd[w->next].prev = i;
    wnd[parent].child = i;
}
static void link_bottom(int i, int parent)
{
    Wnd *w = &wnd[i];
    w->parent = parent;
    int last = wnd[parent].child;
    if (last == NONE) { link_top(i, parent); return; }
    while (wnd[last].next != NONE) last = wnd[last].next;
    wnd[last].next = i;
    w->prev = last;
    w->next = NONE;
}
static void link_after(int i, int parent, int after) /* directly below `after` */
{
    Wnd *w = &wnd[i];
    w->parent = parent;
    w->prev = after;
    w->next = wnd[after].next;
    if (w->next != NONE) wnd[w->next].prev = i;
    wnd[after].next = i;
}
static void offset_tree(int i, int dx, int dy)
{
    Wnd *w = &wnd[i];
    w->rect.left += dx; w->rect.right += dx; w->rect.top += dy; w->rect.bottom += dy;
    w->client.left += dx; w->client.right += dx; w->client.top += dy; w->client.bottom += dy;
    if (w->has_inv) { w->inv.left += dx; w->inv.right += dx; w->inv.top += dy; w->inv.bottom += dy; }
    for (int c = w->child; c != NONE; c = wnd[c].next) offset_tree(c, dx, dy);
}
static void set_rect(int i, const W32_RECT *r)
{
    Wnd *w = &wnd[i];
    int dx = r->left - w->rect.left, dy = r->top - w->rect.top;
    int resized = (r->right - r->left) != (w->rect.right - w->rect.left) || (r->bottom - r->top) != (w->rect.bottom - w->rect.top);
    if (dx || dy) offset_tree(i, dx, dy);
    if (resized) {
        w->rect = *r;
        wm->calc_client(w);
        if ((w->style & WS_VISIBLE) && w->cls >= 0 && (classes[w->cls].c.Style & 3))     /* CS_HREDRAW | CS_VREDRAW: a size change repaints it all */
            invalidate_tree(i, &w->rect);
    }
}

static int find_free_window(void)
{
    for (int i = 1; i < MAX_WND; i++)
        if (!wnd[i].used) return i;
    return NONE;
}
static void desktop_init(void)
{
    memset(wnd, 0, sizeof wnd);
    Wnd *d = &wnd[DESKTOP];
    d->used = 1; d->enabled = 1; d->seq = 1;
    d->parent = d->child = d->next = d->prev = NONE;
    d->style = WS_VISIBLE | WS_POPUP;
    d->rect = d->client = (W32_RECT){ 0, 0, HalGetBoard()->Width, HalGetBoard()->Height };
    rtl_strcpy(d->text, "Desktop", sizeof d->text);
}

/* A class of the calling program first (every program registers its own, whose window procedure is in its own image);
 * else one of another program, which only works while that program lives (the system's controls). */
static int cls_lookup(const char *name)
{
    unsigned tid = PsGetCurrentThreadId();
    int other = -1;
    for (int i = 0; i < MAX_CLS; i++) {
        if (!classes[i].used || rtl_stricmp(classes[i].c.Name, name)) continue;
        if (classes[i].tid == tid) return i;
        if (other < 0) other = i;
    }
    return other;
}
static HND create_window(W32_CREATE *c)
{
    int cls = (int)c->ClassAtom - 1;
    if (cls < 0 || cls >= MAX_CLS || !classes[cls].used) return 0;
    int i = find_free_window();
    if (i == NONE) return 0;
    int parent = DESKTOP;
    if (c->Parent) {
        parent = idx_of(c->Parent);
        if (parent == NONE) return 0;
    }
    unsigned tid = PsGetCurrentThreadId();
    queue_of(tid, 1);
    Wnd *w = &wnd[i];
    unsigned seq = w->seq + 1;
    memset(w, 0, sizeof *w);
    w->used = 1; w->enabled = 1;
    w->seq = (USHORT)(seq ? seq : 1);
    w->cls = cls;
    w->style = c->Style;
    w->exstyle = c->ExStyle;
    w->id = c->Menu;
    w->inst = c->Instance;
    w->tid = tid;
    w->wndproc = classes[cls].c.WndProc;
    w->parent = w->child = w->next = w->prev = NONE;
    rtl_strcpy(w->text, c->Title, sizeof w->text);
    int x = c->X, y = c->Y, cx = c->Width, cy = c->Height;
    int top_level = parent == DESKTOP;
    if (top_level) {
        wm->place(w, created_count++, &x, &y, &cx, &cy);
        if (!wm->can_move && !wm->can_size) { /* phone policy: always the work area */ }
        w->rect = (W32_RECT){ x, y, x + cx, y + cy };
    } else {
        if (x == CW_USEDEFAULT) x = 0;
        if (y == CW_USEDEFAULT) y = 0;
        if (cx == CW_USEDEFAULT) cx = 0;
        if (cy == CW_USEDEFAULT) cy = 0;
        w->rect = (W32_RECT){ wnd[parent].client.left + x, wnd[parent].client.top + y, wnd[parent].client.left + x + cx, wnd[parent].client.top + y + cy };
    }
    wm->calc_client(w);
    if (top_level && (c->Style & WS_MAXIMIZE)) { w->restore = w->rect; w->zoom = 2; }
    link_top(i, parent);
    w->style &= ~(unsigned)WS_VISIBLE;          /* ShowWindow does the showing (and sends the messages) */
    w->exstyle = c->ExStyle;
    if (c->Style & WS_VISIBLE) w->style |= 0;   /* remembered by the client, which calls ShowWindow */
    return hwnd_of(i);
}

static void clear_window_refs(int i)
{
    HND h = hwnd_of(i);
    if (focus_h == h) focus_h = 0;
    if (active_h == h) active_h = 0;
    if (capture_h == h) capture_h = 0;
    for (int k = 0; k < MAX_TIMER; k++)
        if (timers[k].used && timers[k].hwnd == h) timers[k].used = 0;
    queue_purge(h);
}
static void destroy_tree(int i)
{
    while (wnd[i].child != NONE) destroy_tree(wnd[i].child);
    clear_window_refs(i);
    unlink_window(i);
    wnd[i].used = 0;
}
static int next_active_candidate(void)
{
    for (int i = wnd[DESKTOP].child; i != NONE; i = wnd[i].next)
        if ((wnd[i].style & WS_VISIBLE) && wnd[i].zoom != 1) return i;
    return NONE;
}

static void nc_invalidate(int i)
{
    Wnd *w = &wnd[i];
    if (!(w->style & WS_VISIBLE)) return;
    inv_add(w, &w->rect, 0);
    w->inv_nc = 1;
}
/* make a top-level window active (and optionally post the notifications) */
static void set_active(int i, int post)
{
    HND old = active_h;
    HND nh = i == NONE ? 0 : hwnd_of(i);
    if (old == nh) return;
    active_h = nh;
    int oi = idx_of(old);
    if (oi != NONE) { nc_invalidate(oi); if (post) post_to_window(old, WM_ACTIVATE, WA_INACTIVE, 0); }
    if (i != NONE) {
        nc_invalidate(i);
        if (post) post_to_window(nh, WM_ACTIVATE, WA_CLICKACTIVE, 0);
    }
}
static void bring_to_top(int i)
{
    if (wnd[i].parent == NONE || wnd[wnd[i].parent].child == i) return;
    int p = wnd[i].parent;
    unlink_window(i);
    link_top(i, p);
    W32_RECT r = wnd[i].rect;
    invalidate_tree(i, &r);
    for (int c = wnd[i].child; c != NONE; c = wnd[c].next) { W32_RECT cr = wnd[c].rect; invalidate_tree(c, &cr); }
}
static void set_focus(HND h, int post)
{
    HND old = focus_h;
    if (old == h) return;
    focus_h = h;
    if (post) {
        if (old) post_to_window(old, WM_KILLFOCUS, h, 0);
        if (h) post_to_window(h, WM_SETFOCUS, old, 0);
    }
}
static int top_level_of(int i)
{
    while (i != NONE && wnd[i].parent != DESKTOP && wnd[i].parent != NONE) i = wnd[i].parent;
    return i;
}

/* ------------------------------------------------------------------ input */
static int window_at(int x, int y)
{
    /* topmost visible window containing the point, children first */
    int found = DESKTOP;
    int level = DESKTOP;
    for (;;) {
        int hit = NONE;
        for (int c = wnd[level].child; c != NONE; c = wnd[c].next) {
            Wnd *w = &wnd[c];
            if ((w->style & WS_VISIBLE) && w->zoom != 1 && x >= w->rect.left && x < w->rect.right && y >= w->rect.top && y < w->rect.bottom) { hit = c; break; }
        }
        if (hit == NONE) break;
        found = hit;
        level = hit;
        /* only descend into the client area */
        Wnd *w = &wnd[hit];
        if (!(x >= w->client.left && x < w->client.right && y >= w->client.top && y < w->client.bottom)) break;
    }
    return found;
}
static void focus_target(HND *h)
{
    int fi = idx_of(focus_h);
    if (fi != NONE) { *h = focus_h; return; }
    *h = active_h;
}
static int vk_of_key(unsigned v, unsigned *vk, int *ch)
{
    *ch = 0;
    if (v >= 0x200) { *vk = v & 0x7F; if (*vk >= 'a' && *vk <= 'z') *vk -= 32; *ch = (int)(v & 0x7F); return 2; } /* Alt+key */
    if (v < 0x100) {
        switch (v) {
        case 8: *vk = VK_BACK; break;
        case 9: *vk = VK_TAB; break;
        case 10: case 13: *vk = VK_RETURN; v = 13; break;
        case 27: *vk = VK_ESCAPE; break;
        default:
            if (v >= 1 && v <= 26) { *vk = 'A' + v - 1; *ch = (int)v; return 3; }  /* Ctrl+letter */
            *vk = v >= 'a' && v <= 'z' ? v - 32 : v;
        }
        *ch = (int)v;
        return 1;
    }
    switch (v) {
    case NKEY_LEFT: *vk = VK_LEFT; break;
    case NKEY_RIGHT: *vk = VK_RIGHT; break;
    case NKEY_UP: *vk = VK_UP; break;
    case NKEY_DOWN: *vk = VK_DOWN; break;
    case NKEY_HOME: *vk = VK_HOME; break;
    case NKEY_END: *vk = VK_END; break;
    case NKEY_DELETE: *vk = VK_DELETE; break;
    case NKEY_PGUP: *vk = VK_PRIOR; break;
    case NKEY_PGDN: *vk = VK_NEXT; break;
    default:
        if (v >= NKEY_F1 && v <= NKEY_F10) { *vk = VK_F1 + (v - NKEY_F1); break; }
        return 0;
    }
    return 1;
}
static void post_system_command(unsigned cmd)
{
    HND t = active_h;
    if (t) post_to_window(t, WM_SYSCOMMAND, cmd, 0);
}
static void route_key(unsigned v)
{
    if (v == NKEY_SWAP && wm == &wm_tile) { tile_swap(); return; }
    if (v == NKEY_SWAP) {         /* cycle the top-level windows (Alt+Esc) */
        int cur = idx_of(active_h), best = NONE;
        for (int i = wnd[DESKTOP].child; i != NONE; i = wnd[i].next)
            if ((wnd[i].style & WS_VISIBLE) && wnd[i].zoom != 1) best = i;     /* the bottom-most */
        if (best != NONE && best != cur) { bring_to_top(best); set_active(best, 1); }
        return;
    }
    if (v == NKEY_FULL) { int a = idx_of(active_h); if (a != NONE) post_system_command(wnd[a].zoom == 2 ? SC_RESTORE : SC_MAXIMIZE); return; }
    if (v == NKEY_MAIN) { int a = idx_of(active_h); if (a != NONE) post_system_command(SC_CLOSE); return; }
    if (v == NKEY_SETTINGS || v == NKEY_MENU || v == NKEY_ROTATE) return;
    unsigned vk;
    int ch;
    int kind = vk_of_key(v, &vk, &ch);
    if (!kind) return;
    HND target;
    focus_target(&target);
    Wnd *w = W(target);
    if (!w) return;
    Queue *q = queue_of(w->tid, 0);
    if (kind == 2) {
        queue_post(q, target, WM_SYSKEYDOWN, vk, 0x20000000, 0, 0);
        queue_post(q, target, WM_SYSCHAR, (unsigned)ch, 0x20000000, 0, 0);
        queue_post(q, target, WM_SYSKEYUP, vk, 0xE0000000, 0, 0);
        return;
    }
    queue_post(q, target, WM_KEYDOWN, vk, 1, 0, 0);
    if (ch && kind != 3) queue_post(q, target, WM_CHAR, (unsigned)ch, 1, 0, 0);
    queue_post(q, target, WM_KEYUP, vk, 0xC0000001, 0, 0);
}
static int mouse_x, mouse_y, mouse_down;
static void route_mouse(int type, int x, int y)
{
    mouse_x = x; mouse_y = y;
    int target_i = NONE;
    int hit = HTCLIENT;
    HND cap = capture_h;
    if (idx_of(cap) != NONE) target_i = idx_of(cap);
    else {
        target_i = window_at(x, y);
        if (target_i == DESKTOP) {
            if (type == CON_EVENT_MOUSE_DOWN) { set_focus(0, 1); }
            return;
        }
        hit = wm->hit(&wnd[target_i], x, y);
        if (type == CON_EVENT_MOUSE_DOWN || type == CON_EVENT_MOUSE_UP) {
            /* a window under a modal dialog (disabled itself, or through a parent) takes no clicks */
            for (int a = target_i; a != NONE && a != DESKTOP; a = wnd[a].parent)
                if (wnd[a].style & WS_DISABLED) { if (type == CON_EVENT_MOUSE_UP) mouse_down = 0; return; }
        }
    }
    Wnd *w = &wnd[target_i];
    HND h = hwnd_of(target_i);
    Queue *q = queue_of(w->tid, 0);
    if (type == CON_EVENT_MOUSE_DOWN) {
        int top = top_level_of(target_i);
        if (top != NONE && hwnd_of(top) != active_h && !(wnd[top].style & WS_DISABLED) && !(wnd[top].exstyle & WS_EX_NOACTIVATE) && idx_of(cap) == NONE) {
            bring_to_top(top);
            set_active(top, 1);
            if (target_i == top || hit != HTCLIENT) set_focus(0, 0);
        }
        mouse_down = 1;
    }
    unsigned wp_keys = mouse_down ? MK_LBUTTON : 0;
    if (hit == HTCLIENT || idx_of(cap) != NONE) {
        int cx = x - w->client.left, cy = y - w->client.top;
        unsigned lp = (unsigned)(cx & 0xFFFF) | (unsigned)cy << 16;
        unsigned msg = type == CON_EVENT_MOUSE_DOWN ? WM_LBUTTONDOWN : type == CON_EVENT_MOUSE_UP ? WM_LBUTTONUP : WM_MOUSEMOVE;
        queue_post(q, h, msg, wp_keys, lp, x, y);
    } else {
        unsigned lp = (unsigned)(x & 0xFFFF) | (unsigned)y << 16;
        unsigned msg = type == CON_EVENT_MOUSE_DOWN ? WM_NCLBUTTONDOWN : type == CON_EVENT_MOUSE_UP ? WM_NCLBUTTONUP : WM_NCMOUSEMOVE;
        queue_post(q, h, msg, (unsigned)hit, lp, x, y);
    }
    if (type == CON_EVENT_MOUSE_UP) mouse_down = 0;
}
/* take whatever the input queue holds; called by every thread that waits for messages */
/* The DOS keyboard (osk.sys) shows or hides itself at any time; the console's row count follows it, and so
 * does the work area. When it changes: new metrics, tiles and dialogs fit the rest, and the strip that
 * changed owner is repainted (a hidden keyboard leaves its pixels behind). */
static int last_work;
static void tile_apply(void);
static void work_sync(void)
{
    int w = work_h(), old = last_work;
    if (w == old) return;
    last_work = w;
    metrics_refresh();
    if (!old) return;
    if (wm == &wm_tile) tile_apply();
    for (int i = wnd[DESKTOP].child; i != NONE; i = wnd[i].next) {       /* dialogs and menus stay above it */
        Wnd *p = &wnd[i];
        if (!(p->style & WS_VISIBLE) || !(p->style & WS_POPUP)) continue;
        int h = p->rect.bottom - p->rect.top;
        if (p->rect.bottom > w) {
            W32_RECT r = p->rect, was = p->rect;
            r.bottom = w; r.top = w - h < 0 ? 0 : w - h;
            if (r.bottom - r.top > w) r.bottom = r.top + w;
            set_rect(i, &r);
            expose(&was);
        }
    }
    if (w > old) {
        W32_RECT strip = { 0, old, HalGetBoard()->Width, w };
        expose(&strip);
    }
}
static void pump_input(void)
{
    ULONG v;
    work_sync();
    while (IoReadInputGrabbed(&v)) {
        if (NINPUT_IS_MOUSE(v)) route_mouse(NINPUT_TYPE(v), NINPUT_X(v), NINPUT_Y(v));
        else route_key(v);
    }
}

/* ------------------------------------------------------------------ messages */
static int rect_in_msg_filter(const W32_MSG *m, HND f, unsigned lo, unsigned hi)
{
    if (f && m->hwnd != f) {
        Wnd *w = W(m->hwnd);
        int ok = 0;
        for (int i = w ? idx_of(m->hwnd) : NONE; i != NONE && i != DESKTOP; i = wnd[i].parent)
            if (hwnd_of(i) == f) { ok = 1; break; }
        if (!ok) return 0;
    }
    if (lo || hi) if (m->message < lo || m->message > hi) return 0;
    return 1;
}
/* 1: message returned, 0: WM_QUIT, 2: nothing (nowait) */
static int get_message(W32_MSG *out, HND filter, unsigned lo, unsigned hi, int wait, int remove)
{
    unsigned tid = PsGetCurrentThreadId();
    Queue *q = queue_of(tid, 1);
    if (!q) return 2;
    for (;;) {
        pump_input();
        /* posted messages */
        for (int k = 0; k < q->count; k++) {
            W32_MSG m = q->m[(q->head + k) % Q_MSGS];
            if (!rect_in_msg_filter(&m, filter, lo, hi)) continue;
            if (m.hwnd) {                     /* a message for a window that is gone, or that another thread owns now
                                               * (its slot was reused): drop it, never hand it to a foreign window procedure */
                Wnd *mw = W(m.hwnd);
                if (!mw || mw->tid != tid) {
                    for (int j = k; j > 0; j--) q->m[(q->head + j) % Q_MSGS] = q->m[(q->head + j - 1) % Q_MSGS];
                    q->head = (q->head + 1) % Q_MSGS;
                    q->count--;
                    k = -1;                   /* rescan from the head */
                    continue;
                }
            }
            if (remove) {
                for (int j = k; j > 0; j--) q->m[(q->head + j) % Q_MSGS] = q->m[(q->head + j - 1) % Q_MSGS];
                q->head = (q->head + 1) % Q_MSGS;
                q->count--;
            }
            *out = m;
            return 1;
        }
        if (q->quit && ((!lo && !hi) || (lo <= WM_QUIT && hi >= WM_QUIT))) {
            *out = (W32_MSG){ 0, WM_QUIT, (unsigned)q->quit_code, 0, KeQueryTickCount() * TICK_MS, 0, 0 };
            if (remove) q->quit = 0;
            return 0;
        }
        /* paint */
        if ((!lo && !hi) || (lo <= WM_PAINT && hi >= WM_PAINT)) {
            for (int i = 1; i < MAX_WND; i++) {
                Wnd *w = &wnd[i];
                if (!w->used || w->tid != tid || !w->has_inv || !visible_chain(i)) continue;
                if (filter && hwnd_of(i) != filter) continue;
                *out = (W32_MSG){ hwnd_of(i), WM_PAINT, 0, 0, KeQueryTickCount() * TICK_MS, w->inv_nc ? 1 : 0, 0 };
                return 1;
            }
        }
        /* timers */
        unsigned now = KeQueryTickCount(), nearest = ~0u;
        for (int k = 0; k < MAX_TIMER; k++) {
            Timer *t = &timers[k];
            if (!t->used || t->tid != tid) continue;
            if ((int)(now - t->due) >= 0) {
                if ((!lo && !hi) || (lo <= WM_TIMER && hi >= WM_TIMER)) {
                    t->due = now + t->interval;
                    *out = (W32_MSG){ t->hwnd, WM_TIMER, t->id, t->proc, now * TICK_MS, 0, 0 };
                    return 1;
                }
            } else if (t->due - now < nearest) nearest = t->due - now;
        }
        flush_dirty();                        /* about to idle: present what was drawn, once */
        if (!wait) return 2;
        /* sleep a little (input is polled) or until a post wakes the queue */
        unsigned slice = 3;
        if (nearest < slice) slice = nearest ? nearest : 1;
        KeSetEvent(&big_lock);                /* release while waiting */
        KeWaitForSingleObject(&q->ev, slice);
        KeWaitForSingleObject(&big_lock, ~0u);
    }
}


/* ------------------------------------------------------------------ the tiled policy
 * Each application window (not a popup) has a slot: 0 and 1 are the two cells, 2 is the whole screen,
 * 3 means "running in the background" (it keeps its state, it just is not shown). */
static int tileable(int i) { return wm == &wm_tile && i != NONE && i != DESKTOP && !is_child(&wnd[i]) && !(wnd[i].style & WS_POPUP) && wnd[i].parent == DESKTOP; }
static unsigned bg_counter;
static void tile_cell(int slot, W32_RECT *r)
{
    int W = HalGetBoard()->Width, H = work_h();                  /* above the on-screen keyboard */
    int portrait = HalGetBoard()->Height >= W;                   /* the panel's orientation, not the leftover area's */
    if (slot == 2) { *r = (W32_RECT){ 0, 0, W, H }; return; }
    if (portrait) *r = slot == 0 ? (W32_RECT){ 0, 0, W, H / 2 } : (W32_RECT){ 0, H / 2, W, H };     /* portrait: top, bottom */
    else *r = slot == 0 ? (W32_RECT){ 0, 0, W / 2, H } : (W32_RECT){ W / 2, 0, W, H };            /* landscape: left, right */
}
static void tile_set_slot(int i, int slot)
{
    Wnd *w = &wnd[i];
    if (slot == 3) { if (w->slot != 3) w->bgseq = ++bg_counter; }
    w->slot = (UCHAR)slot;
}
/* make the windows' rectangles agree with their slots, repainting only what changed */
static void tile_apply(void)
{
    for (int i = wnd[DESKTOP].child; i != NONE; i = wnd[i].next) {
        Wnd *w = &wnd[i];
        if (!tileable(i) || !(w->style & WS_VISIBLE)) continue;
        W32_RECT old = w->rect, r, all;
        int was_bg = w->zoom == 1;
        if (w->slot == 3) {
            if (!was_bg) { w->zoom = 1; expose(&old); }
            continue;
        }
        tile_cell(w->slot, &r);
        w->zoom = w->slot == 2 ? 2 : 0;
        int moved = r.left != old.left || r.top != old.top || r.right != old.right || r.bottom != old.bottom;
        if (moved) {
            set_rect(i, &r);                  /* moves the children with it; the program re-lays them out on WM_SIZE */
            post_to_window(hwnd_of(i), WM_SIZE, w->zoom == 2 ? SIZE_MAXIMIZED : SIZE_RESTORED,
                           (unsigned)((w->client.right - w->client.left) & 0xFFFF) | (unsigned)(w->client.bottom - w->client.top) << 16);
            rect_union(&all, &old, &r);
            if (was_bg) all = r;
            expose(&all);
        } else if (was_bg) expose(&r);
    }
}
static int tile_shown(int skip, int *list)
{
    int n = 0;
    for (int i = wnd[DESKTOP].child; i != NONE; i = wnd[i].next)
        if (i != skip && tileable(i) && (wnd[i].style & WS_VISIBLE) && wnd[i].slot != 3) list[n++] = i;
    return n;
}
static int tile_latest_background(int skip)
{
    int best = NONE;
    for (int i = wnd[DESKTOP].child; i != NONE; i = wnd[i].next)
        if (i != skip && tileable(i) && (wnd[i].style & WS_VISIBLE) && wnd[i].slot == 3 && (best == NONE || wnd[i].bgseq > wnd[best].bgseq)) best = i;
    return best;
}
/* a window has just become visible */
static void tile_show(int i)
{
    int sh[MAX_WND];
    int n = tile_shown(i, sh);
    if (n == 0) tile_set_slot(i, 2);
    else if (n == 1) {
        if (wnd[sh[0]].slot == 2) tile_set_slot(sh[0], 0);
        tile_set_slot(i, wnd[sh[0]].slot == 0 ? 1 : 0);
    } else {                      /* both cells busy: the new window takes the active one's place */
        int a = idx_of(active_h), victim = sh[0];
        for (int k = 0; k < n; k++) if (sh[k] == a) victim = a;
        tile_set_slot(i, wnd[victim].slot);
        tile_set_slot(victim, 3);
    }
    tile_apply();
}
/* a window went away (closed or hidden) */
static void tile_removed(void)
{
    int sh[MAX_WND];
    int n = tile_shown(NONE, sh);
    if (n == 0) { int b = tile_latest_background(NONE); if (b != NONE) tile_set_slot(b, 2); }
    else if (n == 1) {
        int b = tile_latest_background(NONE);
        if (b != NONE && wnd[sh[0]].slot != 2) tile_set_slot(b, wnd[sh[0]].slot == 0 ? 1 : 0);
        else tile_set_slot(sh[0], 2);
    }
    tile_apply();
    if (active_h == 0) { int a = next_active_candidate(); if (a != NONE) set_active(a, 1); }
}
/* Resize: one cell <-> the whole screen */
static void tile_toggle_full(int i)
{
    int sh[MAX_WND];
    Wnd *w = &wnd[i];
    if (w->slot == 2) {
        int b = tile_latest_background(i);
        if (b == NONE) return;
        tile_set_slot(i, 0);
        tile_set_slot(b, 1);
    } else {
        int n = tile_shown(i, sh);
        for (int k = 0; k < n; k++) tile_set_slot(sh[k], 3);
        tile_set_slot(i, 2);
    }
    tile_apply();
}
/* Swap: exchange the two cells; with a single full window, bring the next background one forward */
static void tile_swap(void)
{
    int sh[MAX_WND];
    int n = tile_shown(NONE, sh);
    if (n == 2) {
        int s0 = wnd[sh[0]].slot;
        tile_set_slot(sh[0], wnd[sh[1]].slot);
        tile_set_slot(sh[1], s0);
    } else if (n == 1) {
        int b = tile_latest_background(NONE);
        if (b == NONE) return;
        int s = wnd[sh[0]].slot;
        tile_set_slot(sh[0], 3);
        tile_set_slot(b, s);
    } else return;
    tile_apply();
    int f = tile_shown(NONE, sh) ? sh[0] : NONE;
    (void)f;
}
int w32_tile_arrange(void)
{
    int n = 0;
    for (int i = wnd[DESKTOP].child; i != NONE; i = wnd[i].next)
        if (tileable(i) && (wnd[i].style & WS_VISIBLE)) { wnd[i].slot = 3; wnd[i].zoom = 1; n++; }
    int sh[MAX_WND];
    for (int i = wnd[DESKTOP].child; i != NONE; i = wnd[i].next)
        if (tileable(i) && (wnd[i].style & WS_VISIBLE)) { wnd[i].zoom = 0; tile_show(i); }
    (void)sh; (void)n;
    return 1;
}

/* ------------------------------------------------------------------ the USER services */
static void get_ncinfo(int i, W32_NCINFO *n)
{
    wm->layout(&wnd[i], n);
    n->Active = hwnd_of(i) == active_h || (is_child(&wnd[i]) && 0);
}
static int sys_metric(int k) { return k >= 0 && k < SMX_COUNT ? metrics[k] : 0; }

static W32_RES user_service(unsigned svc, W32_ARG *a, int *handled)
{
    *handled = 1;
    switch (svc) {
    case W32_RegisterClass: {
        const W32_CLASS *c = (const W32_CLASS *)a[0];
        for (int i = 0; i < MAX_CLS; i++)
            if (classes[i].used && classes[i].tid == PsGetCurrentThreadId() && !rtl_stricmp(classes[i].c.Name, c->Name)) return 0;
        for (int i = 0; i < MAX_CLS; i++)
            if (!classes[i].used) { classes[i].used = 1; classes[i].tid = PsGetCurrentThreadId(); classes[i].c = *c; return i + 1; }
        return 0;
    }
    case W32_UnregisterClass: {
        for (int i = cls_lookup((const char *)a[0]); i >= 0; i = -1)
            {
                for (int w = 1; w < MAX_WND; w++) if (wnd[w].used && wnd[w].cls == i) return 0;
                classes[i].used = 0;
                return 1;
            }
        return 0;
    }
    case W32_FindClass: {                /* name, W32_CLASS out (optional) -> atom */
        for (int i = cls_lookup((const char *)a[0]); i >= 0; i = -1)
            {
                if (a[1]) *(W32_CLASS *)a[1] = classes[i].c;
                return i + 1;
            }
        return 0;
    }
    case W32_GetClassLong: {             /* hwnd, index */
        Wnd *w = W(a[0]);
        if (!w) return 0;
        const W32_CLASS *c = &classes[w->cls].c;
        switch ((int)a[1]) {
        case GCL_STYLE: return (int)c->Style;
        case GCL_WNDPROC: return (int)c->WndProc;
        case GCL_HBRBACKGROUND: return (int)c->Background;
        }
        return 0;
    }
    case W32_CreateWindow: return (int)create_window((W32_CREATE *)a[0]);
    case W32_DestroyWindow: {
        int i = idx_of(a[0]);
        if (i == NONE || i == DESKTOP) return 0;
        W32_RECT r = wnd[i].rect;
        int was_visible = visible_chain(i);
        int top = top_level_of(i) == i;
        HND h = hwnd_of(i);
        int tiled_gone = tileable(i);
        destroy_tree(i);
        if (tiled_gone) { if (was_visible) expose(&r); was_visible = 0; if (active_h == hwnd_of(i)) active_h = 0; tile_removed(); }
        if (top && active_h == 0) { int n = next_active_candidate(); if (n != NONE) set_active(n, 1); }
        (void)h;
        if (was_visible) expose(&r);
        return 1;
    }
    case W32_ShowWindow: {               /* hwnd, SW_* -> bit0 previously visible, bit1 moved/sized, bit2 now visible */
        int i = idx_of(a[0]);
        if (i == NONE || i == DESKTOP) return 0;
        Wnd *w = &wnd[i];
        int prev = (w->style & WS_VISIBLE) != 0, changed = 0, cmd = (int)a[1];
        W32_RECT old = w->rect;
        if (cmd == SW_HIDE) {
            if (prev) {
                int tiled = tileable(i);
                w->style &= ~(unsigned)WS_VISIBLE; expose(&old);
                if (active_h == hwnd_of(i)) { active_h = 0; int n = next_active_candidate(); if (n != NONE) set_active(n, 1); }
                if (tiled) tile_removed();
            }
            return prev;
        }
        if (tileable(i)) {                    /* tiled policy: slots decide everything */
            if (!prev) { w->style |= WS_VISIBLE; tile_show(i); }
            if (cmd == SW_MAXIMIZE || cmd == SW_SHOWMAXIMIZED) { if (w->slot != 2) tile_toggle_full(i); }
            else if (cmd == SW_RESTORE && w->slot == 2) tile_toggle_full(i);
            if (cmd != SW_SHOWNA && cmd != SW_SHOWNOACTIVATE && w->slot != 3 && hwnd_of(i) != active_h) set_active(i, 0);
            return prev | 2 | 4;
        }
        if (cmd == SW_MAXIMIZE || cmd == SW_SHOWMAXIMIZED) {
            if (w->zoom != 2 && !is_child(w) && (w->style & WS_MAXIMIZEBOX || wm == &wm_phone)) {
                W32_RECT z;
                w->restore = w->rect;
                w->zoom = 2;
                wm->zoom_rect(w, &z);
                set_rect(i, &z);
                changed = 1;
            }
        } else if (cmd == SW_MINIMIZE || cmd == SW_SHOWMINIMIZED || cmd == SW_SHOWMINNOACTIVE) {
            if (w->zoom != 1 && !is_child(w) && (w->style & WS_MINIMIZEBOX)) {
                if (w->zoom == 0) w->restore = w->rect;
                w->zoom = 1;
                changed = 1;
            }
        } else if (cmd == SW_RESTORE || cmd == SW_SHOWNORMAL || cmd == SW_SHOWDEFAULT) {
            if (w->zoom) { W32_RECT r = w->restore; w->zoom = 0; set_rect(i, &r); changed = 1; }
        }
        w->style |= WS_VISIBLE;
        W32_RECT all;
        rect_union(&all, &old, &w->rect);
        if (changed || !prev) {
            if (w->zoom == 1) { expose(&old); }
            else { bring_to_top(i); invalidate_tree(i, &w->rect); if (changed) expose(&all); }
        }
        if (!is_child(w) && cmd != SW_SHOWNA && cmd != SW_SHOWNOACTIVATE && cmd != SW_SHOWMINNOACTIVE && w->zoom != 1 && !(w->style & WS_DISABLED)) {
            if (hwnd_of(i) != active_h) set_active(i, 0);
        }
        return prev | (changed ? 2 : 0) | 4;
    }
    case W32_SetWindowPos: {             /* hwnd, after, x, y, cx, cy, flags -> bit0 moved, bit1 sized */
        int i = idx_of(a[0]);
        if (i == NONE || i == DESKTOP) return 0;
        Wnd *w = &wnd[i];
        unsigned flags = a[6];
        W32_RECT old = w->rect, r = old;
        int x = (int)a[2], y = (int)a[3], cx = (int)a[4], cy = (int)a[5];
        if (is_child(w)) { x += wnd[w->parent].client.left; y += wnd[w->parent].client.top; }
        if (!(flags & SWP_NOMOVE)) { r.right = x + (r.right - r.left); r.left = x; r.bottom = y + (r.bottom - r.top); r.top = y; }
        if (!(flags & SWP_NOSIZE)) { r.right = r.left + cx; r.bottom = r.top + cy; }
        int moved = r.left != old.left || r.top != old.top;
        int sized = (r.right - r.left) != (old.right - old.left) || (r.bottom - r.top) != (old.bottom - old.top);
        if (w->zoom == 2 && (moved || sized)) w->zoom = 0;
        if (moved || sized) set_rect(i, &r);
        if (!(flags & SWP_NOZORDER) && w->parent != NONE) {
            unlink_window(i);
            if (a[1] == 1) link_bottom(i, w->parent);
            else if (a[1] != 0 && a[1] != (unsigned)-1 && idx_of(a[1]) != NONE) link_after(i, w->parent, idx_of(a[1]));
            else link_top(i, w->parent);
        }
        if (flags & SWP_SHOWWINDOW) w->style |= WS_VISIBLE;
        if (flags & SWP_HIDEWINDOW) w->style &= ~(unsigned)WS_VISIBLE;
        if (moved || sized || !(flags & SWP_NOZORDER) || (flags & (SWP_SHOWWINDOW | SWP_HIDEWINDOW))) {
            W32_RECT all;
            rect_union(&all, &old, &w->rect);
            if (w->style & WS_VISIBLE) { if (!(flags & SWP_NOREDRAW)) { expose(&all); invalidate_tree(i, &w->rect); } }
            else expose(&all);
        }
        return (moved ? 1 : 0) | (sized ? 2 : 0);
    }
    case W32_GetWindowRect: {
        Wnd *w = W(a[0]);
        if (!w) return 0;
        *(W32_RECT *)a[1] = w->rect;
        return 1;
    }
    case W32_GetClientRect: {
        Wnd *w = W(a[0]);
        if (!w) return 0;
        *(W32_RECT *)a[1] = (W32_RECT){ 0, 0, w->client.right - w->client.left, w->client.bottom - w->client.top };
        return 1;
    }
    case W32_SetWindowText: {
        Wnd *w = W(a[0]);
        if (!w) return 0;
        rtl_strcpy(w->text, (const char *)a[1], sizeof w->text);
        int i = idx_of(a[0]);
        if ((w->style & WS_CAPTION) == WS_CAPTION) nc_invalidate(i);
        return 1;
    }
    case W32_GetWindowText: {
        Wnd *w = W(a[0]);
        if (!w || !a[1] || !a[2]) return 0;
        rtl_strcpy((char *)a[1], w->text, a[2]);
        return (int)strlen((char *)a[1]);
    }
    case W32_SetParent: {
        int i = idx_of(a[0]), p = a[1] ? idx_of(a[1]) : DESKTOP;
        if (i == NONE || p == NONE || i == DESKTOP) return 0;
        HND oldp = wnd[i].parent == DESKTOP ? 0 : hwnd_of(wnd[i].parent);
        W32_RECT old = wnd[i].rect;
        unlink_window(i);
        link_top(i, p);
        expose(&old);
        invalidate_tree(i, &wnd[i].rect);
        return (int)oldp;
    }
    case W32_GetWindow: {                /* hwnd, GW_* */
        int i = idx_of(a[0]);
        if (i == NONE) return 0;
        int r = NONE;
        switch (a[1]) {
        case GW_CHILD: r = wnd[i].child; break;
        case GW_HWNDNEXT: r = wnd[i].next; break;
        case GW_HWNDPREV: r = wnd[i].prev; break;
        case GW_HWNDFIRST: r = wnd[wnd[i].parent == NONE ? i : wnd[i].parent].child; break;
        case GW_HWNDLAST: { r = i; while (wnd[r].next != NONE) r = wnd[r].next; break; }
        case GW_OWNER: r = wnd[i].parent == DESKTOP ? NONE : wnd[i].parent; break;
        }
        return r == NONE || r == DESKTOP ? 0 : (int)hwnd_of(r);
    }
    case W32_IsWindow: return idx_of(a[0]) != NONE;
    case W32_EnableWindow: {
        Wnd *w = W(a[0]);
        if (!w) return 0;
        int was = w->enabled;
        w->enabled = a[1] != 0;
        if (a[1]) w->style &= ~(unsigned)WS_DISABLED; else w->style |= WS_DISABLED;
        return was;
    }
    case W32_SetFocus: { HND old = focus_h; Wnd *w = W(a[0]); if (a[0] && !w) return 0; set_focus(a[0], 0); return (int)old; }
    case W32_GetFocus: return (int)focus_h;
    case W32_SetActiveWindow: {
        HND old = active_h;
        int i = idx_of(a[0]);
        if (i == NONE) return (int)old;
        int top = top_level_of(i);
        if (top != NONE) { bring_to_top(top); set_active(top, 0); }
        return (int)old;
    }
    case W32_GetActiveWindow: return (int)active_h;
    case W32_BringToTop: { int i = idx_of(a[0]); if (i == NONE) return 0; bring_to_top(i); return 1; }
    case W32_SetCapture: { HND old = capture_h; capture_h = a[0]; return (int)old; }
    case W32_ReleaseCapture: capture_h = 0; return 1;
    case W32_InvalidateRect: {           /* hwnd, rect* or 0 (client coords), erase */
        int i = idx_of(a[0]);
        if (i == NONE) return 0;
        Wnd *w = &wnd[i];
        W32_RECT r = w->client;
        if (a[1]) {
            const W32_RECT *c = (const W32_RECT *)a[1];
            r = (W32_RECT){ c->left + w->client.left, c->top + w->client.top, c->right + w->client.left, c->bottom + w->client.top };
            W32_RECT t;
            if (!rect_intersect(&t, &r, &w->client)) return 1;
            r = t;
        }
        if (!(w->style & WS_VISIBLE)) return 1;
        inv_add(w, &r, a[2]);
        for (int c = w->child; c != NONE; c = wnd[c].next) { W32_RECT t; if (wnd[c].style & WS_VISIBLE) { if (rect_intersect(&t, &r, &wnd[c].rect)) invalidate_tree(c, &t); } }
        return 1;
    }
    case W32_ValidateRect: {
        Wnd *w = W(a[0]);
        if (!w) return 0;
        if (!a[1]) { w->has_inv = 0; w->erase = 0; w->inv_nc = 0; return 1; }
        const W32_RECT *c = (const W32_RECT *)a[1];
        W32_RECT r = { c->left + w->client.left, c->top + w->client.top, c->right + w->client.left, c->bottom + w->client.top }, t;
        if (w->has_inv && rect_intersect(&t, &r, &w->inv) && t.left == w->inv.left && t.top == w->inv.top && t.right == w->inv.right && t.bottom == w->inv.bottom)
            w->has_inv = w->erase = 0;
        return 1;
    }
    case W32_GetUpdateRect: {
        Wnd *w = W(a[0]);
        if (!w || !w->has_inv) return 0;
        W32_RECT t;
        if (!rect_intersect(&t, &w->inv, &w->client)) return 0;
        if (a[1]) *(W32_RECT *)a[1] = (W32_RECT){ t.left - w->client.left, t.top - w->client.top, t.right - w->client.left, t.bottom - w->client.top };
        return 1;
    }
    case W32_BeginPaint: {
        int i = idx_of(a[0]);
        W32_PAINT *ps = (W32_PAINT *)a[1];
        if (i == NONE) return 0;
        Wnd *w = &wnd[i];
        HND h = screen_dc(i, 0, 1);
        DC *d = dc_get(h);
        if (!d) return 0;
        W32_RECT t = w->client;
        if (w->has_inv) rect_intersect(&t, &w->inv, &w->client);
        d->has_app = 1;
        rgn_set(&d->app, t.left, t.top, t.right, t.bottom);
        dc_reclip(d);
        if (w->erase)                    /* the background is about to be erased under the children: they must repaint */
            for (int c = w->child; c != NONE; c = wnd[c].next) {
                W32_RECT u;
                if ((wnd[c].style & WS_VISIBLE) && rect_intersect(&u, &t, &wnd[c].rect)) invalidate_tree(c, &u);
            }
        ps->Hdc = h;
        ps->Erase = w->erase;
        ps->Paint = (W32_RECT){ t.left - w->client.left, t.top - w->client.top, t.right - w->client.left, t.bottom - w->client.top };
        w->has_inv = w->erase = 0;
        return 1;
    }
    case W32_GetDC: {                    /* hwnd (0: whole screen), flags: 1 window DC (non-client too) */
        if (!a[0]) return (int)screen_dc(NONE, 0, 1);
        int i = idx_of(a[0]);
        if (i == NONE) return 0;
        return (int)screen_dc(i, a[1] & 1, 1);
    }
    case W32_ReleaseDC: {
        DC *d = dc_get(a[0]);
        if (!d || !d->window) return 0;
        d->used = 0;
        return 1;
    }
    case W32_GetMessage: {               /* msg*, filter hwnd, min, max, flags (1 wait, 2 remove) */
        int r = get_message((W32_MSG *)a[0], a[1], a[2], a[3], (a[4] & 1) != 0, (a[4] & 2) != 0);
        return r;
    }
    case W32_PostMessage: {              /* hwnd, msg, wp, lp */
        if (!a[0]) { queue_post(queue_of(PsGetCurrentThreadId(), 1), 0, a[1], a[2], a[3], 0, 0); return 1; }
        Wnd *w = W(a[0]);
        if (!w) return 0;
        queue_post(queue_of(w->tid, 1), a[0], a[1], a[2], a[3], 0, 0);
        return 1;
    }
    case W32_PostQuit: {
        Queue *q = queue_of(PsGetCurrentThreadId(), 1);
        if (!q) return 0;
        q->quit = 1; q->quit_code = (int)a[0];
        KeSetEvent(&q->ev);
        return 1;
    }
    case W32_GetWindowLong: {            /* hwnd, index */
        Wnd *w = W(a[0]);
        if (!w) return 0;
        int ix = (int)a[1];
        switch (ix) {
        case GWL_WNDPROC: return (W32_RES)w->wndproc;
        case GWL_STYLE: return (int)w->style;
        case GWL_EXSTYLE: return (int)w->exstyle;
        case GWL_ID: return (int)w->id;
        case GWL_HINSTANCE: return (int)w->inst;
        case GWL_USERDATA: return (W32_RES)w->udata;
        case GWL_HWNDPARENT: return w->parent == DESKTOP || w->parent == NONE ? 0 : (int)hwnd_of(w->parent);
        }
        if (ix >= 0 && ix + 4 <= (int)sizeof w->extra) { int v; memcpy(&v, w->extra + ix, 4); return v; }
        return 0;
    }
    case W32_SetWindowLong: {            /* hwnd, index, value -> old */
        Wnd *w = W(a[0]);
        if (!w) return 0;
        int ix = (int)a[1], old = 0;
        switch (ix) {
        case GWL_WNDPROC: { W32_RES o = (W32_RES)w->wndproc; w->wndproc = a[2]; return o; }
        case GWL_STYLE: {
            old = (int)w->style;
            w->style = a[2];
            if ((old ^ (int)a[2]) & (WS_CAPTION | WS_THICKFRAME | WS_VSCROLL | WS_HSCROLL | WS_SYSMENU)) wm->calc_client(w);
            return old;
        }
        case GWL_EXSTYLE: old = (int)w->exstyle; w->exstyle = a[2]; return old;
        case GWL_ID: old = (int)w->id; w->id = a[2]; wm->calc_client(w); return old;
        case GWL_USERDATA: { W32_RES o = (W32_RES)w->udata; w->udata = a[2]; return o; }
        }
        if (ix >= 0 && ix + 4 <= (int)sizeof w->extra) { memcpy(&old, w->extra + ix, 4); memcpy(w->extra + ix, &a[2], 4); return old; }
        return 0;
    }
    case W32_SetTimer: {                 /* hwnd, id, ms, proc */
        unsigned tid = PsGetCurrentThreadId();
        unsigned ticks = a[2] / TICK_MS;
        if (!ticks) ticks = 1;
        queue_of(tid, 1);
        for (int k = 0; k < MAX_TIMER; k++)
            if (timers[k].used && timers[k].tid == tid && timers[k].hwnd == a[0] && timers[k].id == a[1] && a[0]) {
                timers[k].interval = ticks; timers[k].due = KeQueryTickCount() + ticks; timers[k].proc = a[3];
                return (int)a[1];
            }
        for (int k = 0; k < MAX_TIMER; k++)
            if (!timers[k].used) {
                unsigned id = a[1];
                if (!a[0]) id = 1000 + k;
                timers[k] = (Timer){ 1, tid, a[0], id, ticks, KeQueryTickCount() + ticks, a[3] };
                return (int)id;
            }
        return 0;
    }
    case W32_KillTimer: {
        for (int k = 0; k < MAX_TIMER; k++)
            if (timers[k].used && timers[k].hwnd == a[0] && timers[k].id == a[1]) { timers[k].used = 0; return 1; }
        return 0;
    }
    case W32_ClientToScreen: case W32_ScreenToClient: {   /* hwnd, point* */
        Wnd *w = W(a[0]);
        W32_POINT *p = (W32_POINT *)a[1];
        if (!w) return 0;
        int s = svc == W32_ClientToScreen ? 1 : -1;
        p->x += s * w->client.left;
        p->y += s * w->client.top;
        return 1;
    }
    case W32_WindowFromPoint: {
        int i = window_at((int)a[0], (int)a[1]);
        return i == DESKTOP ? 0 : (int)hwnd_of(i);
    }
    case W32_HitTest: {                  /* hwnd, x, y (screen) */
        int i = idx_of(a[0]);
        if (i == NONE) return HTNOWHERE;
        return wm->hit(&wnd[i], (int)a[1], (int)a[2]);
    }
    case W32_GetWindowInfo: {            /* hwnd, W32_NCINFO* */
        int i = idx_of(a[0]);
        if (i == NONE) return 0;
        get_ncinfo(i, (W32_NCINFO *)a[1]);
        return 1;
    }
    case W32_GetSystemMetrics: work_sync(); return sys_metric((int)a[0]);
    case W32_ScrollWindow: {             /* hwnd, dx, dy */
        int i = idx_of(a[0]);
        if (i == NONE) return 0;
        Wnd *w = &wnd[i];
        HND h = screen_dc(i, 0, 1);
        DC *d = dc_get(h);
        if (!d) return 0;
        int cw = w->client.right - w->client.left, ch = w->client.bottom - w->client.top;
        gdi_blt(d, (int)a[1] > 0 ? (int)a[1] : 0, (int)a[2] > 0 ? (int)a[2] : 0, cw - ((int)a[1] < 0 ? -(int)a[1] : (int)a[1]),
                ch - ((int)a[2] < 0 ? -(int)a[2] : (int)a[2]), d, (int)a[1] < 0 ? -(int)a[1] : 0, (int)a[2] < 0 ? -(int)a[2] : 0,
                cw - ((int)a[1] < 0 ? -(int)a[1] : (int)a[1]), ch - ((int)a[2] < 0 ? -(int)a[2] : (int)a[2]), SRCCOPY);
        d->used = 0;
        return 1;
    }
    case W32_GetKeyState: return 0;
    case W32_GetTickCount: return (int)(KeQueryTickCount() * TICK_MS);
    case W32_SetDisplayMode: {           /* policy */
        const WmPolicy *p = a[0] == W32_POLICY_PHONE ? &wm_phone : a[0] == W32_POLICY_TILE ? &wm_tile : &wm_win31;
        int old = wm == &wm_phone ? W32_POLICY_PHONE : wm == &wm_tile ? W32_POLICY_TILE : W32_POLICY_WIN31;
        wm = p;
        metrics_refresh();
        for (int i = 1; i < MAX_WND; i++) if (wnd[i].used) wm->calc_client(&wnd[i]);
        if (wm->arrange) wm->arrange();
        W32_RECT all = { 0, 0, HalGetBoard()->Width, HalGetBoard()->Height };
        expose(&all);
        return old;
    }
    case W32_WindowThread: { Wnd *w = W(a[0]); return w ? (int)w->tid : 0; }
    case W32_GetCurrentThread: return (int)PsGetCurrentThreadId();
    case W32_GetDesktopWindow: return (int)hwnd_of(DESKTOP);
    case W32_PostKey: {                  /* vk, char: a key press for the window that has the focus (the on-screen keyboard) */
        HND target;
        focus_target(&target);
        Wnd *w = W(target);
        if (!w) return 0;
        Queue *q = queue_of(w->tid, 0);
        queue_post(q, target, WM_KEYDOWN, (unsigned)a[0], 1, 0, 0);
        if (a[1]) queue_post(q, target, WM_CHAR, (unsigned)a[1], 1, 0, 0);
        queue_post(q, target, WM_KEYUP, (unsigned)a[0], 0xC0000001, 0, 0);
        return 1;
    }
    case W32_ReserveWorkArea: {          /* pixels at the bottom: the tiles shrink to the rest */
        int px = (int)a[0];
        if (px < 0) px = 0;
        if (px > HalGetBoard()->Height / 2) px = HalGetBoard()->Height / 2;
        if (px == w32_reserved_bottom) return px;
        w32_reserved_bottom = px;
        metrics_refresh();
        if (wm == &wm_tile) tile_apply();
        { W32_RECT all = { 0, HalGetBoard()->Height - (px > 0 ? px : 1) - 1, HalGetBoard()->Width, HalGetBoard()->Height }; expose(&all); }
        return px;
    }
    case W32_TileCommand: {              /* 1 swap, 2 resize the active window */
        if (wm != &wm_tile && a[0] != 3) return 0;
        if (a[0] == 3) { IoSetKeyboardVisible(!IoQueryKeyboardVisible()); work_sync(); return 1; }
        if (a[0] == 1) { tile_swap(); return 1; }
        int ai = idx_of(active_h);
        if (a[0] == 2 && tileable(ai)) { tile_toggle_full(ai); return 1; }
        return 0;
    }
    case W32_SetCursorPos: return 1;
    case W32_MapPoint: return 0;
    }
    *handled = 0;
    return 0;
}
int w32_phone_arrange(void)
{
    /* every top-level window fills the work area; the active one is on top */
    for (int i = wnd[DESKTOP].child; i != NONE; i = wnd[i].next) {
        W32_RECT z;
        wm->zoom_rect(&wnd[i], &z);
        wnd[i].restore = wnd[i].rect;
        wnd[i].zoom = 2;
        set_rect(i, &z);
    }
    return 1;
}
