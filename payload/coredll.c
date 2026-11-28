#include "ntapi_caps.h"
/* coredll.c -- COREDLL for NTOS, big-endian SH4 (machine 0x01A8).
 *
 * Modeled on WinCE's coredll.dll: the single module every EXE imports its
 * base services from. NTOS copy-loads it into the heap, UTLB-maps its
 * 4 KiB pages at the preferred base 0x00800000 and resolves payload
 * imports against the PE export directory elf2ntx.py builds.
 *
 * Exports (tools/coredll_exports.txt, parsed from WinCE 4.2
 * coredll.def, ~1900 names): a handful are really implemented below,
 * everything else shares one `coredll_stub` (returns 0) so programs can
 * be compiled against the full WinCE API surface and get implementations
 * filled in one by one.
 *
 * The real ones reach NTOS services the way an OS330 C1A add-in reaches
 * the Casio OS: through the API window at VA 0x08100000, whose first
 * word points at the syscall table (NTOS rebuilds that window in UTLB
 * slots 0x37..0x3A before the payload runs).
 */
#include "ugui_font.h"
typedef unsigned int u32;
#ifdef NTOS_EXWORD
#define NTOS_SCREEN_W 528
#define NTOS_SCREEN_H 320
#else
#define NTOS_SCREEN_W 320
#define NTOS_SCREEN_H 528
#endif

/* OS330 C1A API window contract: *(0x08100000) = syscall table pointer. */
#define API_WINDOW ((const void *const *)0x08100000u)

/* NtosApi field order == table order:
 *   [0] puts(s) [1] printf [2] refresh [3] malloc(n) [4] free(p)
 *   [5] get_key() [6] clear [7] pixel [8] line [9] fillrect [10] input
 */
#ifdef NTOS_CORE_HOST_TEST
extern const void *ntos_host_table[28];
static const void **ntapi(void)
{
    return ntos_host_table;
}
#else
static const void **ntapi(void)
{
    const void *tbl = *API_WINDOW;
    return (const void **)(tbl != 0 ? tbl : 0);
}

#endif

void coredll_puts(const char *s)
{
    const void **api = ntapi();
    if (api != 0 && api[0] != 0)
        ((void (*)(const char *))api[0])(s);
}

u32 coredll_getkey(void)
{
    const void **api = ntapi();
    if (api != 0 && api[5] != 0)
        return ((u32(*)(void))api[5])();
    return 0;
}

/* The pixel and rectangle gates write immediately, but an HWND paint
 * transaction presents the completed frame only once. */
static unsigned g_nt_paint_depth, g_nt_paint_pending;
void coredll_refresh(void)
{
    if(g_nt_paint_depth) {g_nt_paint_pending=1u;return;}
    const void **api = ntapi();
    if (api != 0 && api[2] != 0)
        ((void (*)(void))api[2])();
}

void *coredll_malloc(u32 n)
{
    const void **api = ntapi();
    if (api != 0 && api[3] != 0)
        return ((void *(*)(u32))api[3])(n);
    return 0;
}

void coredll_free(void *p)
{
    const void **api = ntapi();
    if (api != 0 && api[4] != 0)
        ((void (*)(void *))api[4])(p);
}

/* ---------------------------------------------------------------------------
 * Really-implemented WinCE APIs
 * ------------------------------------------------------------------------- */

/* WinCE MEMORYSTATUS (GlobalMemoryStatus) */
typedef struct {
    u32 dwLength;
    u32 dwMemLoad;
    u32 dwTotalPhys;
    u32 dwAvailPhys;
    u32 dwTotalPageFile;
    u32 dwAvailPageFile;
    u32 dwTotalVirtual;
    u32 dwAvailVirtual;
} MEMSTATUS;

/* WinCE NKDbgPrintfW is a wide-string API. Convert to a bounded, NUL-
 * terminated byte buffer before crossing into the NTOS console service.
 * Never interpret a UTF-16 pointer as char* (the old ABI was wrong). */
void NKDbgPrintfW(const unsigned short *wide)
{
    char out[80];
    unsigned i = 0;
    if (wide == 0)
        return;
    while (i + 1 < sizeof(out) && wide[i] != 0) {
        unsigned short ch = wide[i];
        out[i++] = (ch >= 32 && ch < 127) ? (char)ch : '?';
    }
    out[i] = 0;
    coredll_puts(out);
}

/* Kernel-mode toggles: NTOS payloads run privileged already, so both are
 * acknowledgements that preserve the original return contracts. */
u32 SetKMode(u32 enable)
{
    (void)enable;
    return 1; /* previous mode: kernel */
}

u32 SetProcPermissions(u32 newperms)
{
    (void)newperms;
    return 0xFFFFFFFFu; /* previous permissions: everything */
}

void *LocalAlloc(u32 flags, u32 bytes)
{
    (void)flags; /* LMEM_FIXED semantics only */
    return coredll_malloc(bytes);
}

u32 LocalFree(void *p)
{
    coredll_free(p);
    return 0; /* NO_ERROR */
}

void *VirtualAlloc(u32 base, u32 size, u32 type, u32 protection)
{
    (void)base;
    (void)type;
    (void)protection; /* MEM_COMMIT + PAGE_READWRITE semantics only */
    return coredll_malloc(size);
}

u32 VirtualFree(void *base, u32 size, u32 freetype)
{
    (void)size;
    (void)freetype;
    coredll_free((void *)base);
    return 1;
}

/* GlobalMemoryStatus with *real* numbers: total = the known HH3 heap
 * size, avail = the largest contiguous block we can actually obtain by
 * descending probe (which doubles as the kernel-memory exercise). */
void GlobalMemoryStatus(MEMSTATUS *ms)
{
    const u32 total = 12u * 1024u * 1024u;
    u32 avail = 0;
    u32 lo = 0x1000, hi = total;
    if (ms == 0)
        return;
    /* binary-probe the largest successful malloc */
    while (lo <= hi) {
        const u32 mid = (lo + hi) / 2u;
        void *p = coredll_malloc(mid);
        if (p != 0) {
            coredll_free(p);
            avail = mid;
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    ms->dwLength = sizeof(MEMSTATUS);
    ms->dwMemLoad = 100 - (u32)((unsigned long long)avail * 100 / total);
    ms->dwTotalPhys = total;
    ms->dwAvailPhys = avail;
    ms->dwTotalPageFile = total;
    ms->dwAvailPageFile = avail;
    ms->dwTotalVirtual = total;
    ms->dwAvailVirtual = avail;
}

/* COREDLL's GDI compatibility layer. NTOS is the kernel behind this API:
 * handles are synthetic, colors are Win32 COLORREF (0x00BBGGRR), and
 * the NTOS gates accept 16-bit RGB565. This is not a full window manager. */
typedef unsigned short u16;
typedef struct {
    int left, top, right, bottom;
} NT_RECT;
typedef struct {
    void *hdc;
    int erase;
    NT_RECT rcPaint;
    int restore, incUpdate;
    unsigned char reserved[32];
} NT_PAINT;
typedef struct {
    int x, y;
} NT_POINT;

static u32 rgb565(u32 colorref)
{
    u32 r = colorref & 255u;
    u32 g = (colorref >> 8) & 255u;
    u32 b = (colorref >> 16) & 255u;
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
}

static void ntos_clear(u32 colorref)
{
    const void **a = ntapi();
    if (a && a[6])
        ((void (*)(u32))a[6])(rgb565(colorref));
}

static void ntos_pixel(u32 x, u32 y, u32 colorref)
{
    const void **a = ntapi();
    if (a && a[7])
        ((void (*)(u32, u32, u32))a[7])(x, y, rgb565(colorref));
}

static void ntos_line(u32 x1, u32 y1, u32 x2, u32 y2, u32 colorref)
{
    const void **a = ntapi();
    if (a && a[8])
        ((void (*)(u32, u32, u32, u32, u32))a[8])(x1, y1, x2, y2, rgb565(colorref));
}

static void ntos_fillrect(u32 l, u32 t, u32 r, u32 b, u32 colorref)
{
    const void **a = ntapi();
    if (a && a[9])
        ((void (*)(u32, u32, u32, u32, u32))a[9])(l, t, r, b, rgb565(colorref));
}

/* Blocking. Returns 1 on touch and 2 on CLEAR, with touch coordinates. */
static u32 ntos_touch(u32 *x, u32 *y)
{
    const void **a = ntapi();
    if (a && a[10])
        return ((u32(*)(u32 *, u32 *))a[10])(x, y);
    return 2;
}

/* WinCE MSG layout (32-bit SH4 ABI). Touch arrives as WM_LBUTTONDOWN;
 * CLEAR produces WM_QUIT. This is a minimal message-pump adapter, not
 * a complete WinCE desktop or window manager. */
typedef struct {
    void *hwnd;
    u32 message;
    u32 wParam;
    u32 lParam;
    u32 time;
    NT_POINT pt;
} NT_MSG;
/* One full-screen WinCE window and a small posted-message FIFO.
 * This is intentionally an explicitly bounded USER32 subset; it allows
 * WNDCLASSW/WNDPROC apps to run without pretending to offer multi-window
 * z-order, compositing, timers or a complete OS message subsystem. */
typedef int (*NT_WNDPROC)(void *, u32, u32, u32);
typedef struct {
    u32 style;
    NT_WNDPROC wndproc;
    int class_extra, window_extra;
    void *instance, *icon, *cursor, *background;
    const u16 *menu_name, *class_name;
} NT_WNDCLASS;
typedef struct {
    u32 magic;
    NT_WNDPROC proc;
    int visible, invalidated;
    NT_RECT bounds;
    u16 title[48];
} NT_WINDOW;

#include "wince/ntgwes_model.h"
#include "wince/nt_touchkb.h"
#include "wince/nt_gwes_dialog.h"
#include "wince/nt_common_controls.h"
static NT_WINDOW g_window;
static NT_GWES g_nt_gwes;
static unsigned g_nt_gwes_initialized;
static NT_TOUCHKB g_nt_keyboard;
static NT_DIALOGS g_nt_dialogs;
static unsigned g_nt_dialogs_initialized;
static int nt_dialog_active(void);
static int nt_dialog_capture(const NT_MSG *);
static void nt_dialog_paint(void);
static void nt_controls_paint(void);
int UpdateWindow(void *hwnd);
static u32 nt_sip_flags = 2u; /* docked, on = bit zero */
static unsigned g_nt_sip_silent; /* modal transition, presenter handles paint */
static void nt_sip_paint(void);
static void nt_present_overlays(void) {
    /* Final z-order: app, native controls, dialogs, SIP. */
    nt_controls_paint();
    nt_dialog_paint();
    nt_sip_paint();
}
static void nt_finish_paint(void) {
    if(!g_nt_paint_depth)return;
    --g_nt_paint_depth;
    if(g_nt_paint_depth || !g_nt_paint_pending)return;
    g_nt_paint_pending=0u;
    nt_present_overlays();
    coredll_refresh();
}
int SipShowIM(u32 flags);
static NT_WNDPROC g_class_proc;
static u16 g_class_name[48];
static NT_MSG g_messages[16];
static u32 g_qhead, g_qtail;
/* CE's built-in EDIT class: bounded child text field. One foreground
 * process, one native Edit control until the general HWND manager exists. */
typedef struct {
    u32 magic;
    NT_WINDOW *parent;
    NT_RECT bounds;
    NT_KB_EDIT value;
    int visible,focused;
} NT_EDITCTRL;
static NT_EDITCTRL g_edit;
static u32 g_control_pressed;
static void nt_edit_paint(void);
static int is_edit_hwnd(void *h) {
    return h==(void *)&g_edit && g_edit.magic==0x45444954u;
}
static int nt_edit_class(const u16 *name) {
    if(!name)return 0;
    const char *s="Edit";
    for(unsigned i=0;i<4u;++i) {
        unsigned a=name[i],c=(unsigned char)s[i];
        if(a>='A' && a<='Z')a+=32u;
        if(c>='A' && c<='Z')c+=32u;
        if(a!=c)return 0;
    }
    return name[4]==0u;
}


static int same_wstr(const u16 *a, const u16 *b)
{
    u32 i = 0;
    if (!a || !b)
        return 0;
    while (i < 47u && a[i] && b[i] && a[i] == b[i])
        ++i;
    return a[i] == 0 && b[i] == 0;
}
static void copy_wstr(u16 *dest, const u16 *src, u32 cap)
{
    u32 i = 0;
    if (src)
        while (i + 1 < cap && src[i]) {
            dest[i] = src[i];
            ++i;
        }
    dest[i] = 0;
}
static int is_hwnd(void *hwnd)
{
    return hwnd == (void *)&g_window && g_window.magic == 0x4E57494Eu;
}
static int enqueue(void *hwnd, u32 type, u32 wp, u32 lp)
{
    u32 next = (g_qtail + 1u) % 16u;
    NT_MSG *msg;
    if (next == g_qhead)
        return 0;
    msg = &g_messages[g_qtail];
    msg->hwnd = hwnd;
    msg->message = type;
    msg->wParam = wp;
    msg->lParam = lp;
    msg->time = 0;
    msg->pt.x = (short)(lp & 0xFFFFu);
    msg->pt.y = (short)((lp >> 16) & 0xFFFFu);
    g_qtail = next;
    return 1;
}
static void copy_msg(NT_MSG *out, const NT_MSG *from)
{
    out->hwnd = from->hwnd;
    out->message = from->message;
    out->wParam = from->wParam;
    out->lParam = from->lParam;
    out->time = from->time;
    out->pt.x = from->pt.x;
    out->pt.y = from->pt.y;
}
static int is_phone_shell(void);
static int is_hosted_phone(void);
static int legacy_nav_input(NT_MSG *);
static void legacy_nav_paint(void);
u32 RegisterClassW(const NT_WNDCLASS *wc)
{
    if (!wc || !wc->wndproc || !wc->class_name)
        return 0;
    g_class_proc = wc->wndproc;
    copy_wstr(g_class_name, wc->class_name, 48);
    return 1; /* atom representing the one registered class */
}
void *CreateWindowExW(u32 exstyle, const u16 *class_name, const u16 *title, u32 style, int x, int y,
                      int w, int h, void *parent, void *menu, void *instance, void *param)
{
    void *hwnd;
    (void)exstyle;
    (void)style;
    (void)parent;
    (void)menu;
    (void)instance;
    unsigned control_kind=nt_ctl_kind(class_name,style);
    if(control_kind && !(control_kind==NT_CTL_EDIT && !g_edit.magic)) {
        NT_COMMON_CTL *control;
        if(!is_hwnd(parent))return 0;
        control=nt_ctl_create(control_kind,parent,(u32)(uintptr_t)menu,
                              style,x,y,w,h,title);
        return control?(void *)(uintptr_t)control->handle:0;
    }
    if(nt_edit_class(class_name)) {
        if(!is_hwnd(parent) || g_edit.magic ||
           w<=0 || h<=0 || x<0 || y<0 || x>=NTOS_SCREEN_W || y>=NTOS_SCREEN_H)
            return 0;
        if(w>NTOS_SCREEN_W-x)w=NTOS_SCREEN_W-x;
        if(h>NTOS_SCREEN_H-y)h=NTOS_SCREEN_H-y;
        g_edit.magic=0x45444954u;
        g_edit.parent=&g_window;
        g_edit.bounds=(NT_RECT){x,y,x+w,y+h};
        nt_kb_edit_init(&g_edit.value);
        g_edit.visible=0;g_edit.focused=0;
        if(title)
            for(unsigned i=0u;i<NT_KB_TEXT_MAX-1u && title[i];++i)
                if(!nt_kb_edit_char(&g_edit.value,title[i]))break;
        return (void *)&g_edit;
    }
    if (!g_class_proc || !same_wstr(class_name, g_class_name) || g_window.magic)
        return 0;
#ifdef NTOS_EXWORD
    /* Existing WinCE apps request 320x528 portrait. Give them an actual
     * 528x320 client region on native Exword without changing HH3. */
    if(x==0 && y==0 && w==320 && h==528) {
        w=NTOS_SCREEN_W;h=NTOS_SCREEN_H;
    }
#endif
    /* This environment has one pen-oriented LCD window. WinCE
     * CW_USEDEFAULT and unspecified dimensions mean a full-screen window;
     * explicit smaller dimensions are preserved in GetClientRect. */
    if (w <= 0)
        w = NTOS_SCREEN_W;
    if (h <= 0)
        h = NTOS_SCREEN_H;
    if (x < 0)
        x = 0;
    if (y < 0)
        y = 0;
    if (x >= NTOS_SCREEN_W || y >= NTOS_SCREEN_H)
        return 0;
    if (w > NTOS_SCREEN_W - x)
        w = NTOS_SCREEN_W - x;
    if (h > NTOS_SCREEN_H - y)
        h = NTOS_SCREEN_H - y;
    g_window.magic = 0x4E57494Eu;
    g_window.proc = g_class_proc;
    g_window.visible = 0;
    g_window.invalidated = 1;
    g_window.bounds.left = x;
    g_window.bounds.top = y;
    g_window.bounds.right = x + w;
    g_window.bounds.bottom = y + h;
    copy_wstr(g_window.title, title, 48);
    hwnd = (void *)&g_window;
    g_window.proc(hwnd, 0x0001u, 0, (u32)param); /* WM_CREATE */
    return hwnd;
}
int ShowWindow(void *hwnd, int cmd)
{
    int was;
    NT_COMMON_CTL *control=nt_ctl_find(hwnd);
    if(control) {
        was=(int)control->visible;
        control->visible=(cmd!=0);
        if(is_hwnd(control->parent))g_window.invalidated=1;
        return was;
    }
    if(is_edit_hwnd(hwnd)) {
        was=g_edit.visible;g_edit.visible=(cmd!=0);
        if(g_edit.visible)nt_edit_paint();
        return was;
    }
    if (!is_hwnd(hwnd))
        return 0;
    was = g_window.visible;
    g_window.visible = (cmd != 0);
    return was;
}
int PostMessageW(void *hwnd, u32 msg, u32 wp, u32 lp)
{
    if (hwnd && !is_hwnd(hwnd) && !is_edit_hwnd(hwnd) && !nt_ctl_find(hwnd))
        return 0;
    return enqueue(hwnd, msg, wp, lp);
}
void PostQuitMessage(int exitcode)
{
    enqueue(0, 0x0012u, (u32)exitcode, 0);
}
int DefWindowProcW(void *hwnd, u32 msg, u32 wp, u32 lp)
{
    (void)hwnd;
    (void)wp;
    (void)lp;
    if (msg == 0x000Fu)
        coredll_refresh(); /* WM_PAINT */
    return 0;
}
/* Native WinCE common-control message contract. Handle values are
 * generation-tagged IDs, never pointers to app-owned or kernel memory. */
int SendMessageW(void *hwnd,u32 message,u32 wp,u32 lp)
{
    NT_COMMON_CTL *c=nt_ctl_find(hwnd);
    if(c) {
        switch(message) {
        case 0x000Cu: /* WM_SETTEXT */
            nt_ctl_copy(c->title,NT_CTL_TEXT_MAX,(const u16 *)(uintptr_t)lp);
            g_window.invalidated=1;
            return 1;
        case 0x000Du: { /* WM_GETTEXT */
            u16 *buffer=(u16 *)(uintptr_t)lp;
            if(!buffer || !wp)return 0;
            unsigned n=0u;
            while(n+1u<wp && c->title[n]) {
                buffer[n]=c->title[n];++n;
            }
            buffer[n]=0;
            return (int)n;
        }
        case 0x0102u: { /* WM_CHAR delivered to focused EDIT HWND */
            int changed=nt_ctl_edit_char(c,wp);
            if(changed) {
                g_window.invalidated=1;
                if(changed==1 && is_hwnd(c->parent) && g_window.proc)
                    g_window.proc(c->parent,0x0111u,
                                  (0x0300u<<16u)|(c->id&0xffffu),c->handle);
            }
            return changed!=0;
        }
        case 0x000Eu: { /* WM_GETTEXTLENGTH */
            unsigned n=0;
            while(c->title[n] && n<NT_CTL_TEXT_MAX)++n;
            return (int)n;
        }
        case 0x000Au: /* WM_ENABLE */
            c->enabled=wp!=0u;
            g_window.invalidated=1;
            return 0;
        case 0x00F0u: /* BM_GETCHECK */
            return c->role==NT_CTL_CHECKBOX?(int)c->checked:0;
        case 0x00F1u: /* BM_SETCHECK */
            if(c->role!=NT_CTL_CHECKBOX)return 0;
            c->checked=wp?1u:0u;
            g_window.invalidated=1;
            return 0;
        case 0x00F5u: /* BM_CLICK */
            if(nt_ctl_command(c) && is_hwnd(c->parent) && g_window.proc) {
                g_window.invalidated=1;
                g_window.proc(c->parent,0x0111u,c->id&0xffffu,(u32)(uintptr_t)hwnd);
            }
            return 0;
        case 0x0401u: { /* PBM_SETRANGE */
            if(c->role!=NT_CTL_PROGRESS)return 0;
            unsigned low=lp&0xffffu,high=(lp>>16)&0xffffu;
            if(high<=low)return 0;
            c->minimum=low;c->maximum=high;
            if(c->value<low)c->value=low;
            if(c->value>high)c->value=high;
            g_window.invalidated=1;
            return 1;
        }
        case 0x0402u: { /* PBM_SETPOS */
            if(c->role!=NT_CTL_PROGRESS)return 0;
            int old=(int)c->value;
            c->value=wp<c->minimum?c->minimum:
                     wp>c->maximum?c->maximum:wp;
            g_window.invalidated=1;
            return old;
        }
        case 0x0180u: /* LB_ADDSTRING */
        case 0x0143u: /* CB_ADDSTRING */
            if(c->role!=NT_CTL_LISTBOX && c->role!=NT_CTL_COMBOBOX)return -1;
            return nt_ctl_add_string(c,(const u16 *)(uintptr_t)lp);
        case 0x0184u: /* LB_RESETCONTENT */
        case 0x014Bu: /* CB_RESETCONTENT */
            c->line_count=0;c->selected=0xffffffffu;
            g_window.invalidated=1;return 0;
        case 0x018Bu: /* LB_GETCOUNT */
        case 0x0146u: /* CB_GETCOUNT */
            return nt_ctl_count(c);
        case 0x0188u: /* LB_GETCURSEL */
        case 0x0147u: /* CB_GETCURSEL */
            return c->selected==0xffffffffu?-1:(int)c->selected;
        case 0x0186u: /* LB_SETCURSEL */
        case 0x014Eu: /* CB_SETCURSEL */
            return nt_ctl_select(c,(int)wp);
        case 0x0189u: /* LB_GETTEXT */
        case 0x0148u: { /* CB_GETLBTEXT */
            if((c->role!=NT_CTL_LISTBOX && c->role!=NT_CTL_COMBOBOX) ||
               wp>=c->line_count || !lp)return -1;
            u16 *dst=(u16 *)(uintptr_t)lp;
            unsigned n=0;
            while(c->lines[wp][n] && n<NT_CTL_LIST_TEXT-1u) {
                dst[n]=c->lines[wp][n];++n;
            }
            dst[n]=0;return (int)n;
        }
        default:
            return 0;
        }
    }
    if(is_hwnd(hwnd) && g_window.proc)
        return g_window.proc(hwnd,message,wp,lp);
    return 0;
}
int DispatchMessageW(const NT_MSG *msg)
{
    if (!msg)
        return 0;
    if(nt_dialog_capture(msg))return 1; /* modal owns focus over every HWND */
    if(nt_ctl_find(msg->hwnd)) {
        if(msg->message==0x000Fu) {nt_controls_paint();return 1;}
        return SendMessageW(msg->hwnd,msg->message,msg->wParam,msg->lParam);
    }
    if(is_edit_hwnd(msg->hwnd)) {
        if(msg->message==0x0102u) {
            int changed=nt_kb_edit_char(&g_edit.value,msg->wParam);
            if(changed==1) {
                nt_edit_paint();
                /* A normal top-half Edit does not touch SIP pixels. */
                if((nt_sip_flags&1u) &&
                   g_edit.bounds.bottom>NT_GWES_SIP_TOP)nt_sip_paint();
                coredll_refresh();
            }
            if(changed && g_window.proc)
                g_window.proc((void *)&g_window,0x0111u,0u,0u);
            return changed!=0;
        }
        if(msg->message==0x000Fu) {nt_edit_paint();return 1;}
    }
    if(g_edit.magic && g_edit.visible &&
       msg->message==0x0102u && g_edit.focused) {
        int changed=nt_kb_edit_char(&g_edit.value,msg->wParam);
        if(changed==1) {
            nt_edit_paint();
            if((nt_sip_flags&1u) &&
               g_edit.bounds.bottom>NT_GWES_SIP_TOP)nt_sip_paint();
            coredll_refresh();
        }
        if(changed && g_window.proc)
            g_window.proc((void *)&g_window,0x0111u,0u,0u);
        return changed!=0;
    }
    if(msg->message==0x0102u) {
        for(unsigned i=0;i<NT_CTL_MAX;++i) {
            NT_COMMON_CTL *c=&g_common_controls[i];
            if(c->handle && c->role==NT_CTL_EDIT && c->focus &&
               c->visible && c->enabled)
                return SendMessageW((void *)(uintptr_t)c->handle,0x0102u,
                                    msg->wParam,msg->lParam);
        }
    }
    if(g_edit.magic && g_edit.visible &&
       msg->message==0x0201u &&
       msg->pt.x>=g_edit.bounds.left &&
       msg->pt.x<g_edit.bounds.right &&
       msg->pt.y>=g_edit.bounds.top &&
       msg->pt.y<g_edit.bounds.bottom) {
        g_edit.focused=1;
        SipShowIM(1u);
        nt_edit_paint();
        return 1;
    }
    /* Real child HWND hit testing precedes the parent's WNDPROC.
     * HWND focus, BN_CLICKED and LBN_SELCHANGE use standard WM_COMMAND. */
    if(is_hwnd(msg->hwnd) &&
       (msg->message==0x0201u || msg->message==0x0202u)) {
        NT_COMMON_CTL *hit=nt_ctl_hit(msg->hwnd,msg->pt.x,msg->pt.y);
        if(msg->message==0x0201u) {
            g_control_pressed=hit?hit->handle:0u;
            if(hit) {
                nt_ctl_focus(hit);g_edit.focused=0;
                if(hit->role==NT_CTL_EDIT) {
                    SipShowIM(1u);
                    g_window.invalidated=1;
                    return 1;
                }
                if(hit->role==NT_CTL_LISTBOX || hit->role==NT_CTL_COMBOBOX) {
                    int row=(msg->pt.y-hit->bounds.top-3)/20;
                    if(row>=0 && (unsigned)row<hit->line_count) {
                        nt_ctl_select(hit,row);
                        g_window.invalidated=1;
                        if(g_window.proc)
                            g_window.proc(msg->hwnd,0x0111u,
                                (hit->id&0xffffu)|(1u<<16u),hit->handle);
                    }
                }
                return 1;
            }
        } else {
            if(g_control_pressed) {
                NT_COMMON_CTL *pressed=nt_ctl_find((void *)(uintptr_t)g_control_pressed);
                g_control_pressed=0u;
                if(pressed && pressed==hit && nt_ctl_command(pressed)) {
                    g_window.invalidated=1;
                    if(g_window.proc)
                        g_window.proc(msg->hwnd,0x0111u,
                                      pressed->id&0xffffu,pressed->handle);
                }
                return 1;
            }
        }
    }
    if(is_hwnd(msg->hwnd) && msg->message==0x0100u &&
       (msg->wParam==13u || msg->wParam==32u)) {
        for(unsigned i=0;i<NT_CTL_MAX;++i) {
            NT_COMMON_CTL *c=&g_common_controls[i];
            if(c->handle && c->visible && c->focus &&
               nt_ctl_command(c)) {
                g_window.invalidated=1;
                if(g_window.proc)
                    g_window.proc(msg->hwnd,0x0111u,c->id&0xffffu,c->handle);
                return 1;
            }
        }
    }
    /* Close belongs to shared chrome, not to individual app WNDPROCs. */
    if (is_hwnd(msg->hwnd) && !is_phone_shell() && !is_hosted_phone() && msg->message == 0x0202u && msg->pt.x >= NTOS_SCREEN_W-32 &&
        msg->pt.y < 24 && msg->pt.y >= 0) {
        PostQuitMessage(0);
        return 0;
    }
    if(is_hwnd(msg->hwnd) && g_window.proc) {
        if(msg->message==0x000Fu) {
            /* Normal GetMessageW -> DispatchMessageW paints must batch too.
             * Otherwise GWESLAB's child Edit and parent ReleaseDC each
             * refresh the complete hardware LCD separately. */
            ++g_nt_paint_depth;
            int result=g_window.proc(msg->hwnd,msg->message,
                                     msg->wParam,msg->lParam);
            g_nt_paint_pending=1u;
            nt_finish_paint();
            return result;
        }
        return g_window.proc(msg->hwnd,msg->message,msg->wParam,msg->lParam);
    }
    return DefWindowProcW(msg->hwnd, msg->message, msg->wParam, msg->lParam);
}
int TranslateMessage(const NT_MSG *msg)
{
    /* No Unicode keyboard map yet; retain WM_KEYDOWN for the caller. */
#ifndef NTOS_EXWORD
    return msg != 0 && msg->message == 0x0100u;
#else
    /* The Exword physical bridge emits text as WM_CHAR directly below.
     * Do not enqueue a SECOND character for a single hardware key:
     * several CE applications consume both WM_KEYDOWN and WM_CHAR. */
    return msg && msg->message==0x0100u;
#endif
}
int DestroyWindow(void *hwnd)
{
    if(nt_ctl_find(hwnd)) {
        int ok=nt_ctl_destroy(hwnd);
        if(ok && g_control_pressed==(u32)(uintptr_t)hwnd)
            g_control_pressed=0u;
        g_window.invalidated=1;
        return ok;
    }
    if(is_edit_hwnd(hwnd)) {
        g_edit.magic=0u;g_edit.visible=g_edit.focused=0;
        nt_kb_edit_init(&g_edit.value);
        return 1;
    }
    if (!is_hwnd(hwnd))
        return 0;
    if (g_window.proc)
        g_window.proc(hwnd, 0x0002u, 0, 0); /* WM_DESTROY */
    if(g_edit.magic)DestroyWindow((void *)&g_edit);
    nt_ctl_destroy_parent(hwnd);
    g_control_pressed=0;
    g_window.magic = 0;
    g_window.proc = 0;
    return 1;
}
int SetWindowTextW(void *hwnd, const u16 *text)
{
    NT_COMMON_CTL *control=nt_ctl_find(hwnd);
    if(control) {
        nt_ctl_copy(control->title,NT_CTL_TEXT_MAX,text);
        g_window.invalidated=1;
        return 1;
    }
    if(is_edit_hwnd(hwnd)) {
        nt_kb_edit_init(&g_edit.value);
        if(text)
            for(unsigned i=0u;i<NT_KB_TEXT_MAX-1u && text[i];++i)
                if(!nt_kb_edit_char(&g_edit.value,text[i]))break;
        if(g_edit.visible)nt_edit_paint();
        return 1;
    }
    if (!is_hwnd(hwnd))
        return 0;
    copy_wstr(g_window.title, text, 48);
    return 1;
}
int GetWindowTextW(void *hwnd, u16 *buffer, int capacity)
{
    int n = 0;
    NT_COMMON_CTL *control=nt_ctl_find(hwnd);
    if(control) {
        if(!buffer || capacity<=0)return 0;
        while(n+1<capacity && control->title[n]) {
            buffer[n]=control->title[n];
            ++n;
        }
        buffer[n]=0;
        return n;
    }
    if(is_edit_hwnd(hwnd)) {
        if(!buffer || capacity<=0)return 0;
        while(n+1<capacity && n<(int)g_edit.value.length) {
            buffer[n]=g_edit.value.text[n];++n;
        }
        buffer[n]=0u;return n;
    }
    if (!is_hwnd(hwnd) || !buffer || capacity <= 0)
        return 0;
    while (n + 1 < capacity && g_window.title[n]) {
        buffer[n] = g_window.title[n];
        ++n;
    }
    buffer[n] = 0;
    return n;
}
int GetMessageW(NT_MSG *msg, void *hwnd, u32 min_filter, u32 max_filter)
{
    u32 x = 0, y = 0, direction = 0, ev;
    const void **a = ntapi();
    (void)min_filter;
    (void)max_filter; /* filters not implemented */
    if (!msg || !a || !a[15])
        return -1;
    if (g_qhead != g_qtail) {
        copy_msg(msg, &g_messages[g_qhead]);
        g_qhead = (g_qhead + 1u) % 16u;
        return msg->message == 0x0012u ? 0 : 1;
    }
    if (g_window.invalidated && g_window.visible && g_window.magic) {
        msg->hwnd = (void *)&g_window;
        msg->message = 0x000fu; /* one coalesced WM_PAINT */
        msg->wParam = msg->lParam = msg->time = 0;
        msg->pt.x = msg->pt.y = 0;
        g_window.invalidated = 0;
        return 1;
    }
sip_next_event:
    do {
        ev = ((u32(*)(u32 *, u32 *, u32 *))a[15])(&x, &y, &direction);
    } while (ev == 0);
    /* The SIP owns the bottom panel: don't forward its key touches to
       the underlying app. Deliver Basic Latin UTF-16 via WM_CHAR. */
    if (ev==1u && (nt_sip_flags&1u) &&
        y>=NT_KB_TOP && y<NT_KB_BOTTOM) {
        unsigned ch=0u;
        if(direction!=2u && direction!=0x40u) {
            const unsigned shift=g_nt_keyboard.shift;
            const unsigned caps=g_nt_keyboard.caps;
            const unsigned numbers=g_nt_keyboard.numbers;
            ch=nt_kb_press(&g_nt_keyboard,(int)x,(int)y);
            /* Most key taps do not alter the key labels. Avoid redrawing
             * all 40 keys after each typed character. */
            if(shift!=g_nt_keyboard.shift || caps!=g_nt_keyboard.caps ||
               numbers!=g_nt_keyboard.numbers) {
                nt_sip_paint();
                coredll_refresh();
            }
        }
        if(!ch)goto sip_next_event;
        msg->hwnd=is_hwnd(hwnd)?hwnd:
                  (g_window.magic?(void *)&g_window:0);
        msg->message=0x0102u; /* WM_CHAR */
        msg->wParam=ch;msg->lParam=1u;msg->time=0u;
        msg->pt.x=msg->pt.y=0;
        return 1;
    }
    msg->hwnd = is_hwnd(hwnd) ? hwnd : (g_window.magic ? (void *)&g_window : 0);
    msg->wParam = 0;
    msg->time = 0;
    msg->pt.x = 0;
    msg->pt.y = 0;
    msg->lParam = 0;
    if (ev == 2) {
        msg->message = 0x0100u; /* Physical Clear is Back, not WM_QUIT. */
        msg->wParam = 0x1Bu;
        static const u16 shell_class[] = {'S', 't', 'a', 'r', 't', 'H', 'o', 's', 't', 0};
        if (!nt_dialog_active() && !same_wstr(g_class_name, shell_class)) {
            msg->message = 0x12u;
            return 0;
        }
        return 1;
    }
    if(ev==7u) { /* actual ClassPad action-bar ESC */
        msg->message=0x0100u;
        msg->wParam=0x1Bu;return 1;
    }
    if(ev==4u || ev==5u || ev==6u) {
        /* Physical ClassPad bar: RESIZE toggles full/split, SWAP retains
           pane state, ROTATE toggles stacked vs side-by-side halves.
           This is layout orientation only, never LCD register rotation. */
        if(nt_dialog_active())goto sip_next_event;
        if(g_nt_gwes_initialized) {
            if(ev==4u) {
                nt_gwes_setmode(&g_nt_gwes,
                    g_nt_gwes.mode==NT_GWES_FULL?
                    NT_GWES_STACK:NT_GWES_FULL);
            } else if(ev==5u) {
                nt_gwes_swap(&g_nt_gwes);
            } else {
                nt_gwes_setmode(&g_nt_gwes,
                    g_nt_gwes.mode==NT_GWES_COLUMNS?
                    NT_GWES_STACK:NT_GWES_COLUMNS);
            }
        }
        msg->message=0x0005u; /* WM_SIZE remeasure/repaint */
        msg->wParam=g_nt_gwes_initialized?g_nt_gwes.mode:0u;
        msg->lParam=((u32)NTOS_SCREEN_H<<16u)|(u32)NTOS_SCREEN_W;
        return 1;
    }
    if (ev == 3) {
#ifdef NTOS_EXWORD
        /* Classify the native hardware event BEFORE converting to WinCE
         * VK codes. VK_LEFT=0x25 etc. overlap printable ASCII punctuation
         * and must not be mistaken for WM_CHAR. */
        const int navigation =
            (x>=0x90u && x<=0x94u) || x==0x80u || x==0xB3u;
#endif
        msg->message = 0x0100u; /* WM_KEYDOWN */
        if (x == 0x0090u)
            x = 0x26u; /* VK_UP */
        else if (x == 0x0091u)
            x = 0x28u; /* VK_DOWN */
        else if (x == 0x0092u)
            x = 0x25u; /* VK_LEFT */
        else if (x == 0x0093u)
            x = 0x27u; /* VK_RIGHT */
        else if (x == 0x0094u)
            x = 0x0Du; /* VK_RETURN */
        if (x == 0x00B3u) {
            /* Hardware keyboard button toggles WinCE SIP and still
               reaches the client as VK_F2 for compatibility. */
            SipShowIM((nt_sip_flags&1u)?0u:1u);
            x = 0x71u;
        }
        else if (x == 0x0080u)
            x = 0x1Bu; /* Raw Clear -> VK_ESCAPE/Back. */
#ifdef NTOS_EXWORD
        /* One text action per key press. Text, digits and Backspace
         * enter via WM_CHAR only; arrows, Escape and Enter retain the
         * WM_KEYDOWN navigation contract. Virtual controls also receive
         * the physical Shift state already encoded by the host. */
        if(!navigation && ((x>=32u && x<=126u) || x==8u))
            msg->message=0x0102u; /* WM_CHAR */
#endif
        msg->wParam = x;
        return 1;
    }
    msg->message = direction == 0x40u ? 0x0202u
                   : direction == 2u  ? 0x0200u
                                      : 0x0201u; /* UP/MOVE/DOWN */
    msg->pt.x = (int)x;
    msg->pt.y = (int)y;
    msg->lParam = ((y & 0xFFFFu) << 16) | (x & 0xFFFFu);
    if(!nt_dialog_active())legacy_nav_input(msg);
    return 1;
}

#include "wince/gdi_memory.inc"
#include "wince/ntgwes_api.inc"

void *GetDC(void *hwnd)
{
    (void)hwnd;
    return (void *)1;
}

int ReleaseDC(void *hwnd, void *hdc)
{
    (void)hwnd;
    if(hdc) {
        if(!g_nt_paint_depth)nt_present_overlays();
        coredll_refresh();
    }
    return hdc ? 1 : 0;
}

void *BeginPaint(void *hwnd, NT_PAINT *paint)
{
    (void)hwnd;
    if (paint) {
        paint->hdc = (void *)1;
        paint->erase = 0;
        paint->restore = 0;
        paint->incUpdate = 0;
    }
    return (void *)1;
}

/* Single title chrome shared by calculator, Control Panel and native CE apps.
 * The UIX phone home paints its own shell so it is deliberately excluded.
 * Keep named Win32 exports and their ABI unchanged.
 */
static int is_phone_shell(void);
int TextOutW(void *hdc, int x, int y, const u16 *text, int n);
u32 SetTextColor(void *hdc, u32 color);
static void ntos_paint_titlebar(void)
{
    if (!g_window.title[0] || is_phone_shell() || is_hosted_phone())
        return;
    /* Shared light system title bar; app windows never draw another bar.
     * RGB565 path retains gentle slate colors without a black screen edge. */
    ntos_fillrect(0,0,NTOS_SCREEN_W,24,0x00f4e9dau);
    ntos_fillrect(NTOS_SCREEN_W-31,2,NTOS_SCREEN_W-4,22,0x00e6d6c5u);
    ntos_line(NTOS_SCREEN_W-23,7,NTOS_SCREEN_W-12,17,0x002a1d16u);
    ntos_line(NTOS_SCREEN_W-12,7,NTOS_SCREEN_W-23,17,0x002a1d16u);
    u32 previous = SetTextColor((void *)1, 0x003a2a1du);
    int count = 0;
    while (g_window.title[count] && count < 34)
        ++count;
    TextOutW((void *)1, 7, 5, g_window.title, count);
    SetTextColor((void *)1, previous);
}
int EndPaint(void *hwnd, const NT_PAINT *paint)
{
    (void)paint;
    if (is_hwnd(hwnd))
        g_window.invalidated = 0;
    ntos_paint_titlebar();
    legacy_nav_paint();
    nt_edit_paint();
    if(!g_nt_paint_depth)nt_present_overlays();
    coredll_refresh();
    return 1;
}

u32 SetPixel(void *hdc, int x, int y, u32 colorref)
{
    GDI_BITMAP *b=gdi_selected(hdc);
    if(b) {
        if(x<0 || y<0 || x>=b->w || y>=b->h)
            return GDI_INVALID_COLOR;
        b->pixels[(u32)y*(u32)b->w+(u32)x]=(u16)rgb565(colorref);
        return colorref;
    }
    if(gdi_device_dc(hdc) && x>=0 && y>=0 && x<NTOS_SCREEN_W && y<NTOS_SCREEN_H) {
        ntos_pixel((u32)x,(u32)y,colorref);
        return colorref;
    }
    return GDI_INVALID_COLOR;
}

void *CreateSolidBrush(u32 colorref)
{
    /* Color is encoded in the synthetic brush handle, bit 24 marks validity. */
    return (void *)(0x01000000u | rgb565(colorref));
}

int DeleteObject(void *object)
{
    u32 tag=(u32)(uintptr_t)object & 0xFF000000u;
    if(tag==GDI_BITMAP_TAG)return gdi_delete_bitmap(object);
    /* Synthetic font/brush handles have no heap ownership. */
    if(tag==0x01000000u || tag==0x02000000u)return 1;
    return 0;
}

static int nt_gdi_clip_rect(int *l, int *t, int *r, int *b)
{
    if (*r <= *l || *b <= *t)
        return 0;
    if (*l < 0)
        *l = 0;
    if (*t < 0)
        *t = 0;
    if (*r > 320)
        *r = 320;
    if (*b > 528)
        *b = 528;
    return *r > *l && *b > *t;
}

int FillRect(void *hdc, const NT_RECT *rect, void *brush)
{
    int l,t,r,b;
    if (!hdc || !rect || !brush ||
        (((u32)(uintptr_t)brush & 0xFF000000u)!=0x01000000u))
        return 0;
    u32 color=(u32)(uintptr_t)brush & 0xFFFFu;
    if(gdi_dc(hdc))return gdi_fill_bitmap(hdc,rect,color);
    if(!gdi_device_dc(hdc))return 0;
    const void **a=ntapi();
    if(!a || !a[9])return 0;
    l=rect->left;t=rect->top;r=rect->right;b=rect->bottom;
    if(!nt_gdi_clip_rect(&l,&t,&r,&b))return 0;
    ((void (*)(u32,u32,u32,u32,u32))a[9])((u32)l,(u32)t,(u32)r,(u32)b,color);
    return 1;
}

/* DimRect: host-side scrims blend live framebuffer content toward black
 * (level/255). The device kernel API has no framebuffer read-back slot,
 * so the SH4 build approximates with a flat grey of the same luminance
 * the blend produces over a white page (the common case). */
int DimRect(void *hdc, const NT_RECT *rect, unsigned level)
{
    if (!hdc || !rect || level > 255)
        return 0;
    u32 v = 255u * (255u - level) / 255u;
    u32 grey = rgb565((v << 16) | (v << 8) | v);
    const void **a = ntapi();
    if (a && a[9] && rect->left >= 0 && rect->top >= 0 && rect->right > rect->left &&
        rect->bottom > rect->top) {
        ((void (*)(u32, u32, u32, u32, u32))a[9])((u32)rect->left, (u32)rect->top, (u32)rect->right,
                                                  (u32)rect->bottom, grey);
        return 1;
    }
    return 0;
}

static int pen_x, pen_y;
int MoveToEx(void *hdc, int x, int y, NT_POINT *previous)
{
    if (!hdc)
        return 0;
    if (previous) {
        previous->x = pen_x;
        previous->y = pen_y;
    }
    pen_x = x;
    pen_y = y;
    return 1;
}

/* Fully visible lines retain the fast kernel line gate. Lines crossing
 * the screen edge are rasterized with clipped pixels rather than passing
 * a negative or out-of-range coordinate to the SH7305 framebuffer gate. */
int LineTo(void *hdc, int x, int y)
{
    int x0 = pen_x, y0 = pen_y;
    if (!hdc)
        return 0;
    pen_x = x;
    pen_y = y;
    if (gdi_device_dc(hdc) && x0 >= 0 && y0 >= 0 && x >= 0 && y >= 0 &&
        x0 < 320 && y0 < 528 && x < 320 && y < 528) {
        ntos_line((u32)x0, (u32)y0, (u32)x, (u32)y, 0x00FFFFFFu);
    } else if (x0 >= -2048 && x0 <= 2368 && x >= -2048 && x <= 2368 &&
               y0 >= -2048 && y0 <= 2576 && y >= -2048 && y <= 2576) {
        int dx = x0 < x ? x - x0 : x0 - x;
        int dy = y0 < y ? y - y0 : y0 - y;
        int sx = x0 < x ? 1 : -1;
        int sy = y0 < y ? 1 : -1;
        int err = dx - dy;
        for (;;) {
            SetPixel(hdc, x0, y0, 0x00FFFFFFu);
            if (x0 == x && y0 == y)
                break;
            int e2 = err * 2;
            if (e2 > -dy) {
                err -= dy;
                x0 += sx;
            }
            if (e2 < dx) {
                err += dx;
                y0 += sy;
            }
        }
    }
    return 1;
}

/* WinCE Polyline leaves the pen's current position unchanged. */
int Polyline(void *hdc, const NT_POINT *points, int count)
{
    NT_POINT saved;
    if (!hdc || !points || count < 2 || count > 1024)
        return 0;
    MoveToEx(hdc, points[0].x, points[0].y, &saved);
    for (int i = 1; i < count; ++i)
        LineTo(hdc, points[i].x, points[i].y);
    MoveToEx(hdc, saved.x, saved.y, 0);
    return 1;
}

/* Outline primitive: clipped one-pixel strips, no temporary surface. */
int Rectangle(void *hdc, int l, int t, int r, int b)
{
    if (!hdc || r <= l || b <= t)
        return 0;
    NT_RECT edge = {l, t, r, t + 1};
    void *white = CreateSolidBrush(0x00FFFFFFu);
    int painted = FillRect(hdc, &edge, white);
    edge.top = b - 1;
    edge.bottom = b;
    painted |= FillRect(hdc, &edge, white);
    edge.left = l;
    edge.top = t;
    edge.right = l + 1;
    edge.bottom = b;
    painted |= FillRect(hdc, &edge, white);
    edge.left = r - 1;
    edge.right = r;
    painted |= FillRect(hdc, &edge, white);
    return painted != 0;
}

/* WinCE Ellipse outline, entirely integer-based. A symmetric binary search
 * finds the first covered pixel on each scanline; O(height * log(width)),
 * constant RAM, no antialiasing, and no floating point. Reject enormous
 * geometries so malformed application coordinates cannot stall the LCD. */
int Ellipse(void *hdc, int l, int t, int r, int b)
{
    if (!hdc || l >= r || t >= b || l < -2048 || t < -2048 ||
        r > 2368 || b > 2576)
        return 0;
    if (r - l > 2048 || b - t > 2048)
        return 0;
    const int w = r - l, h = b - t;
    const int cx2 = l + r - 1, cy2 = t + b - 1;
    const unsigned long long w2 = (unsigned long long)w * (unsigned)w;
    const unsigned long long h2 = (unsigned long long)h * (unsigned)h;
    const unsigned long long limit = w2 * h2;
    int y0 = t < 0 ? 0 : t;
    int y1 = b > 528 ? 528 : b;
    for (int y = y0; y < y1; ++y) {
        long long dy = (long long)y * 2 - cy2;
        unsigned long long vy = (unsigned long long)(dy * dy) * w2;
        if (vy > limit)
            continue;
        int lo = l, hi = (l + r - 1) / 2;
        if (hi < lo)
            continue;
        while (lo < hi) {
            int mid = lo + (hi - lo) / 2;
            long long dx = (long long)mid * 2 - cx2;
            unsigned long long v = (unsigned long long)(dx * dx) * h2 + vy;
            if (v <= limit)
                hi = mid;
            else
                lo = mid + 1;
        }
        long long dx = (long long)lo * 2 - cx2;
        if ((unsigned long long)(dx * dx) * h2 + vy <= limit) {
            SetPixel(hdc, lo, y, 0x00FFFFFFu);
            SetPixel(hdc, cx2 - lo, y, 0x00FFFFFFu);
        }
    }
    return 1;
}

void OutputDebugStringW(const u16 *wide)
{
    char buf[64];
    unsigned i = 0;
    if (!wide)
        return;
    while (i < sizeof(buf) - 1 && wide[i]) {
        buf[i] = (wide[i] < 128) ? (char)wide[i] : '?';
        ++i;
    }
    buf[i] = 0;
    coredll_puts(buf);
}

/* Working WinCE-compatible display helpers (single full-screen DC). */
int GetClientRect(void *hwnd, NT_RECT *rect)
{
    if (!rect)
        return 0;
    NT_COMMON_CTL *control=nt_ctl_find(hwnd);
    if(control) {
        rect->left=rect->top=0;
        rect->right=control->bounds.right-control->bounds.left;
        rect->bottom=control->bounds.bottom-control->bounds.top;
        return 1;
    }
    if(is_edit_hwnd(hwnd)) {
        rect->left=rect->top=0;
        rect->right=g_edit.bounds.right-g_edit.bounds.left;
        rect->bottom=g_edit.bounds.bottom-g_edit.bounds.top;
        return 1;
    }
    rect->left = 0;
    rect->top = 0;
    if (is_hwnd(hwnd)) {
        rect->right = g_window.bounds.right - g_window.bounds.left;
        rect->bottom = g_window.bounds.bottom - g_window.bounds.top;
    } else {
        rect->right = NTOS_SCREEN_W;
        rect->bottom = NTOS_SCREEN_H;
    }
    return 1;
}

int GetSystemMetrics(int index)
{
    if (index == 0)
        return NTOS_SCREEN_W; /* SM_CXSCREEN */
    if (index == 1)
        return NTOS_SCREEN_H; /* SM_CYSCREEN */
    return 0;
}
/* Fixed-size public-domain bitmap font. No debug console or FPU. WinCE
 * GDI names and COLORREF contracts; one synthetic framebuffer HDC only. */
static u32 g_text_color = 0x00000000u;
static u32 g_bk_color = 0x00FFFFFFu;
static int g_bk_mode = 1; /* TRANSPARENT */
static int g_font_height = 14;
/* 8x14 UGUI bitmap point size expressed in whole output pixels.
 * Font handles retain requested heights, not an arbitrary 1x/2x flag. */
#define NTOS_FONT_HANDLE 0x02000000u
typedef struct {
    int lfHeight, lfWidth, lfEscapement, lfOrientation, lfWeight;
    unsigned char lfItalic, lfUnderline, lfStrikeOut, lfCharSet;
    unsigned char lfOutPrecision, lfClipPrecision, lfQuality, lfPitchAndFamily;
    u16 lfFaceName[32];
} NT_LOGFONTW;
void *CreateFontIndirectW(const NT_LOGFONTW *font)
{
    int h;
    if (!font)
        return 0;
    h = font->lfHeight;
    if (h < 0)
        h = -h;
    if (h < 9)
        h = 9;
    if (h > 32)
        h = 32;
    return (void *)(NTOS_FONT_HANDLE | (u32)h);
}
void *SelectObject(void *hdc, void *object)
{
    u32 v = (u32)(uintptr_t)object;
    if(gdi_dc(hdc) &&
       (((v & 0xFF000000u)==GDI_BITMAP_TAG) ||
        object==GDI_STOCK_BITMAP))
        return gdi_select_bitmap(hdc,object);
    if (!gdi_valid_dc(hdc) || (v & 0xFF000000u) != NTOS_FONT_HANDLE)
        return 0;
    int h = (int)(v & 0xffu);
    if (h < 9 || h > 32)
        return 0;
    void *old = (void *)(NTOS_FONT_HANDLE | (u32)g_font_height);
    g_font_height = h;
    return old;
}
u32 SetTextColor(void *hdc, u32 color)
{
    u32 old = g_text_color;
    if (hdc)
        g_text_color = color;
    return old;
}
u32 SetBkColor(void *hdc, u32 color)
{
    u32 old = g_bk_color;
    if (hdc)
        g_bk_color = color;
    return old;
}
int SetBkMode(void *hdc, int mode)
{
    int old = g_bk_mode;
    if (hdc && (mode == 1 || mode == 2))
        g_bk_mode = mode;
    return old;
}
/* Proven 8x14 monochrome UGUI atlas. A glyph owns exactly 14
 * scanline bytes (MSB-left), eliminating the previous packed bitstream
 * offset error that mixed adjacent glyphs and produced glitchy text.
 * Integer-only GDI renderer; transparent/opaque background supported. */
/* IMPORTANT: UGUI bitmap scanline bytes are LSB-LEFT, not MSB-left.
 * The previous 7-col bit lookup mirrored every glyph on the hardware.
 * Scale is a genuine integer pixel height (9..32), not just 1x/2x.
 * All interpolation is nearest-neighbour, without antialiasing or FPU. */
/* Local unsigned shift/subtract divider: SH4 freestanding builds cannot
 * rely on __sdivsi3_i4i emitted by variable or signed divisions. */
static unsigned nt_glyph_div(unsigned numerator, unsigned denominator)
{
    unsigned q = 0, r = 0;
    if (!denominator)
        return 0;
    for (int i = 31; i >= 0; --i) {
        unsigned top = r >> 31;
        r = (r << 1) | ((numerator >> (unsigned)i) & 1u);
        if (top || r >= denominator) {
            r -= denominator;
            q |= 1u << (unsigned)i;
        }
    }
    return q;
}
static int nt_fontwidth(u16 ch)
{
    int raw = (ch >= 32 && ch < 127) ? nt_font_advance[ch - 32] : 8;
    if(g_font_height==14)return raw; /* native atlas needs no divide */
    return (int)nt_glyph_div((unsigned)(raw * g_font_height + 7), 14u);
}
static int nt_glyph(void *hdc, int x, int y, u16 ch)
{
    const void **api = ntapi();
    u32 fg = rgb565(g_text_color), bg = rgb565(g_bk_color);
    int h = g_font_height;
    GDI_BITMAP *bitmap=gdi_selected(hdc);
    if (!hdc || (!bitmap &&
         (!gdi_device_dc(hdc) || !api || !api[7])))
        return 0;
    if (ch < 32 || ch >= 127)
        ch = '?';
    if(h==14) {
        /* The stock TouchKB/dialog font is exactly 8x14. The generic
         * scaler ran a 32-bit software divider per glyph plus hundreds
         * of shift/threshold operations even at native size. */
        for(int yy=0;yy<14;++yy) {
            const unsigned bits=nt_font_rows[ch-32][yy];
            for(int xx=0;xx<8;++xx) {
                const int active=(bits>>xx)&1;
                if(active || g_bk_mode!=1) {
                    const int px=x+xx,py=y+yy;
                    if(bitmap) {
                        if(px>=0 && px<bitmap->w &&
                           py>=0 && py<bitmap->h)
                            bitmap->pixels[(u32)py*(u32)bitmap->w+
                                           (u32)px]=(u16)(active?fg:bg);
                    } else if(px>=0 && px<NTOS_SCREEN_W && py>=0 && py<NTOS_SCREEN_H) {
                        ((void (*)(u32,u32,u32))api[7])
                            ((u32)px,(u32)py,active?fg:bg);
                    }
                }
            }
        }
        return 1;
    }
    const int w=(int)nt_glyph_div((unsigned)(8*h+7),14u);
    int sr = 0, ry = 0;
    for (int yy = 0; yy < h; ++yy) {
        unsigned bits = nt_font_rows[ch - 32][sr];
        int sc = 0, rx = 0;
        for (int xx = 0; xx < w; ++xx) {
            int src = sc > 7 ? 7 : sc;
            int active = (bits >> src) & 1; /* LSB at the LEFT */
            if (active || g_bk_mode != 1) {
                int px = x + xx, py = y + yy;
                if(bitmap) {
                    if(px>=0 && px<bitmap->w &&
                       py>=0 && py<bitmap->h)
                        bitmap->pixels[(u32)py*(u32)bitmap->w+
                                       (u32)px]=(u16)(active?fg:bg);
                } else if (px>=0 && px<NTOS_SCREEN_W && py>=0 && py<NTOS_SCREEN_H)
                    ((void (*)(u32, u32, u32))api[7])
                        ((u32)px,(u32)py,active?fg:bg);
            }
            rx += 14;
            while (rx >= h) {
                rx -= h;
                ++sc;
            }
        }
        ry += 14;
        while (ry >= h) {
            ry -= h;
            ++sr;
        }
        if (sr > 13)
            sr = 13;
    }
    return 1;
}
int TextOutW(void *hdc, int x, int y, const u16 *text, int n)
{
    if (!hdc || !text || n < 0)
        return 0;
    for (int i = 0; i < n && text[i] && x < NTOS_SCREEN_W; ++i) {
        nt_glyph(hdc, x, y, text[i]);
        x += nt_fontwidth(text[i]);
    }
    return 1;
}
int DrawTextW(void *hdc, const u16 *text, int count, NT_RECT *rect, u32 flags)
{
    int n = 0, w = 0, x, y, h = g_font_height;
    if (!hdc || !text || !rect)
        return 0;
    while ((count < 0 || n < count) && n < 255 && text[n]) {
        w += nt_fontwidth(text[n]);
        ++n;
    }
    x = rect->left;
    if (flags & 1u)
        x += (rect->right - rect->left - w) / 2;
    if (flags & 2u)
        x += rect->right - rect->left - w;
    y = rect->top;
    if (flags & 4u)
        y += (rect->bottom - rect->top - h) / 2;
    if (!(flags & 0x400u))
        TextOutW(hdc, x, y, text, n);
    else {
        rect->right = rect->left + w;
        rect->bottom = rect->top + h;
    }
    return h;
}

int InvalidateRect(void *hwnd, const NT_RECT *rect, int erase)
{
    (void)rect;
    (void)erase;
    if(nt_ctl_find(hwnd)) {
        g_window.invalidated=1;
        return 1;
    }
    if (is_hwnd(hwnd)) {
        /* Paint requests are coalesced, not queued. A queued WM_PAINT plus
         * UpdateWindow previously redrew the whole LCD twice. */
        g_window.invalidated = 1;
        return 1;
    }
    return hwnd == 0;
}
int UpdateWindow(void *hwnd)
{
    if(nt_ctl_find(hwnd)) {
        nt_controls_paint();
        if(!g_nt_paint_depth)nt_present_overlays();
        coredll_refresh();
        return 1;
    }
    if(is_edit_hwnd(hwnd)) {
        nt_edit_paint();
        if(!g_nt_paint_depth)nt_present_overlays();
        coredll_refresh();
        return 1;
    }
    if(is_hwnd(hwnd) && g_window.invalidated) {
        g_window.invalidated=0;
        ++g_nt_paint_depth;
        if(g_window.proc)g_window.proc(hwnd,0x000Fu,0,0);
        /* Nested UpdateWindow(Edit), ReleaseDC and EndPaint must not
         * upload incomplete frames to the slow physical LCD. */
        g_nt_paint_pending=1u;
        nt_finish_paint();
        return 1;
    }
    if(nt_dialog_active()) {
        nt_present_overlays();
        coredll_refresh();
    }
    return 1;
}

/* EX-word's P0 0x08100000 is not the ClassPad API window. */
#ifdef NTOS_EXWORD
static int ntos_core_has_slot(u32 slot) {
    const void **api=ntapi();
    return slot<28u && api && api[slot];
}
#else
static int ntos_core_has_slot(u32 slot) {
    return ntos_api_has_slot((const volatile uint32_t *)0x08100000u,slot);
}
#endif

/* WinCE file-handle bridge. Handles are tagged SDK file descriptors.
 * Strings from apps are UTF-16; Hollyhock File_Open takes an ANSI path.
 * Only the existing WinCE function names are exposed to PE clients. */
#define NT_INVALID_FILE ((void *)-1)
/* COREDLL handles never encode a reusable slot index. Kernel-side NtosApi
 * handles are separate; neither exposes a raw SDK/Fugue descriptor. */
#define NT_HANDLE_TAG 0x20000000u
static u32 nt_next_file_token = 1u; /* never reset within this DLL lifetime */
static struct {
    int used, fd;
    u32 token;
} nt_files[32];
#define NT_GENERIC_READ 0x80000000u
#define NT_GENERIC_WRITE 0x40000000u
#define NT_CREATE_ALWAYS 2u
#define NT_OPEN_EXISTING 3u
#define NT_OPEN_ALWAYS 4u
#define NT_FILE_READ 1u
#define NT_FILE_WRITE 2u
#define NT_FILE_CREATE 4u

static int narrow_path(const u16 *src, char *dest, u32 capacity)
{
    u32 i = 0, j = 0;
    if (!src || capacity < 12u)
        return 0;
    /* Fugue needs one leading slash; two give an empty volume name.
     * Accept either input spelling and normalize to one. */
    while (src[i] == '\\' && i < 2u)
        ++i;
    if (i == 0 ||
        !((src[i] == 'f' || src[i] == 'F') && (src[i + 1] == 'l' || src[i + 1] == 'L') &&
          (src[i + 2] == 's' || src[i + 2] == 'S') && src[i + 3] == '0' && src[i + 4] == '\\'))
        return 0;
    dest[j++] = '\\';
    while (src[i] && j + 1 < capacity) {
        if (src[i] > 127u)
            return 0;
        dest[j++] = (char)src[i++];
    }
    if (src[i] != 0)
        return 0;
    dest[j] = 0;
    return 1;
}

static int handle_slot(void *handle)
{
    u32 value = (u32)handle;
    if ((value & 0xE0000000u) != NT_HANDLE_TAG)
        return -1;
    for (unsigned i = 0; i < 32u; ++i)
        if (nt_files[i].used && nt_files[i].token == value)
            return (int)i;
    return -1;
}
static int handle_fd(void *handle)
{
    int slot = handle_slot(handle);
    return slot < 0 ? -1 : nt_files[slot].fd;
}

static u32 g_last_error;
u32 GetLastError(void)
{
    return g_last_error;
}
void SetLastError(u32 err)
{
    g_last_error = err;
}
static u32 nt_file_error(int err)
{
    if (err == -14)
        return 2; /* FILE_ENOENT -> ERROR_FILE_NOT_FOUND */
    if (err == -5)
        return 5; /* FILE_EACCES -> ERROR_ACCESS_DENIED */
    if (err == -16)
        return 32; /* FILE_ESHARE -> ERROR_SHARING_VIOLATION */
    if (err == -2)
        return 87; /* FILE_EINVAL -> ERROR_INVALID_PARAMETER */
    return 1;      /* ERROR_INVALID_FUNCTION / generic failure */
}

void *CreateFileW(const u16 *path, u32 access, u32 share, void *security, u32 creation,
                  u32 attributes, void *template_file)
{
    const void **a = ntapi();
    char narrow[96];
    u32 flags = 0;
    int fd;
    (void)share;
    (void)security;
    (void)attributes;
    (void)template_file;
    if (!a || !a[11] || !narrow_path(path, narrow, sizeof(narrow))) {
        g_last_error = 123;
        return NT_INVALID_FILE;
    }
    if (access & NT_GENERIC_READ)
        flags |= NT_FILE_READ;
    if (access & NT_GENERIC_WRITE)
        flags |= NT_FILE_WRITE;
    if (creation == NT_CREATE_ALWAYS || creation == NT_OPEN_ALWAYS)
        flags |= NT_FILE_CREATE;
    else if (creation != NT_OPEN_EXISTING) {
        g_last_error = 87;
        return NT_INVALID_FILE;
    }
    if (!(flags & (NT_FILE_READ | NT_FILE_WRITE))) {
        g_last_error = 87;
        return NT_INVALID_FILE;
    }
    /* CREATE_ALWAYS must replace a shorter preferences file, not leave
     * stale trailing bytes. The SDK CREATE flag alone does not truncate. */
    if (creation == NT_CREATE_ALWAYS && a[19]) {
        int removed = ((int (*)(const char *))a[19])(narrow);
        if (removed < 0 && removed != -14 && removed != -8) {
            g_last_error = nt_file_error(removed);
            return NT_INVALID_FILE;
        }
    }
    fd = ((int (*)(const char *, u32))a[11])(narrow, flags);
    if (fd < 0) {
        g_last_error = nt_file_error(fd);
        return NT_INVALID_FILE;
    }
    g_last_error = 0;
    unsigned slot = 0;
    while (slot < 32u && nt_files[slot].used)
        ++slot;
    if (slot == 32u || nt_next_file_token == 0u ||
        nt_next_file_token > 0x1fffffffu) {
        if (a[14])
            ((int (*)(int))a[14])(fd); /* at most one close attempt */
        g_last_error = 4;
        return NT_INVALID_FILE;
    }
    nt_files[slot].used = 1;
    nt_files[slot].fd = fd;
    nt_files[slot].token = NT_HANDLE_TAG | nt_next_file_token++;
    return (void *)nt_files[slot].token;
}

u32 GetFileSize(void *handle, u32 *high)
{
    const void **a = ntapi();
    int fd = handle_fd(handle);
    int size;
    if (high)
        *high = 0;
    if (fd < 0 || !a || !a[17]) {
        g_last_error = 87;
        return 0xFFFFFFFFu;
    }
    size = ((int (*)(int))a[17])(fd);
    g_last_error = size < 0 ? nt_file_error(size) : 0;
    return size < 0 ? 0xFFFFFFFFu : (u32)size;
}

int ReadFile(void *handle, void *buffer, u32 count, u32 *done, void *overlapped)
{
    const void **a = ntapi();
    int fd = handle_fd(handle), n;
    u32 total = 0;
    if (done)
        *done = 0;
    if (fd < 0 || !buffer || !a || !a[12] || overlapped) {
        g_last_error = 87;
        return 0;
    }
    while (total < count) {
        u32 chunk = count - total;
        if (chunk > 4096u)
            chunk = 4096u;
        n = ((int (*)(int, void *, u32))a[12])(fd, (unsigned char *)buffer + total, chunk);
        if (n < 0) {
            if (done)
                *done = total;
            g_last_error = nt_file_error(n);
            return 0;
        }
        total += (u32)n;
        if ((u32)n < chunk)
            break;
    }
    if (done)
        *done = total;
    g_last_error = 0;
    return 1;
}

int WriteFile(void *handle, const void *buffer, u32 count, u32 *done, void *overlapped)
{
    const void **a = ntapi();
    int fd = handle_fd(handle), n;
    if (done)
        *done = 0;
    if (fd < 0 || !buffer || !a || !a[13] || overlapped || count > 4096u) {
        g_last_error = 87;
        return 0;
    }
    n = ((int (*)(int, const void *, u32))a[13])(fd, buffer, count);
    if (n < 0) {
        g_last_error = nt_file_error(n);
        return 0;
    }
    if (done)
        *done = (u32)n;
    g_last_error = 0;
    return 1;
}

int CloseHandle(void *handle)
{
    const void **a = ntapi();
    int slot = handle_slot(handle);
    int fd = slot < 0 ? -1 : nt_files[slot].fd;
    if (fd < 0 || !a || !a[14]) {
        g_last_error = 87;
        return 0;
    }
    int result = ((int (*)(int))a[14])(fd);
    /* Preserve the synthetic handle if the SDK did not actually close it;
     * the kernel filesystem gate remains locked and CloseHandle can retry. */
    if (result == 0) {
        nt_files[slot].used = 0;
        nt_files[slot].fd = -1;
        nt_files[slot].token = 0u;
    }
    g_last_error = result < 0 ? nt_file_error(result) : 0;
    return result == 0;
}

/* Additional WinCE filesystem calls. NTOS only exposes the FLS0 volume;
 * these don't emulate WinCE sharing, ACLs or asynchronous I/O. */
u32 SetFilePointer(void *handle, int offset, int *high, u32 move_method)
{
    const void **a = ntapi();
    int fd = handle_fd(handle), result;
    if (fd < 0 || !a || !a[18] || move_method > 2 || (high && *high != 0)) {
        g_last_error = 87;
        return 0xFFFFFFFFu;
    }
    result = ((int (*)(int, int, u32))a[18])(fd, offset, move_method);
    if (result < 0) {
        g_last_error = nt_file_error(result);
        return 0xFFFFFFFFu;
    }
    if (high)
        *high = 0;
    g_last_error = 0;
    return (u32)result;
}

int DeleteFileW(const u16 *path)
{
    const void **a = ntapi();
    char name[96];
    int result;
    if (!a || !a[19] || !narrow_path(path, name, sizeof(name))) {
        g_last_error = 123;
        return 0;
    }
    result = ((int (*)(const char *))a[19])(name);
    g_last_error = result < 0 ? nt_file_error(result) : 0;
    return result == 0;
}

int MoveFileW(const u16 *oldpath, const u16 *newpath)
{
    const void **a = ntapi();
    char from[96], to[96];
    int result;
    if (!a || !a[20] || !narrow_path(oldpath, from, sizeof(from)) ||
        !narrow_path(newpath, to, sizeof(to))) {
        g_last_error = 123;
        return 0;
    }
    result = ((int (*)(const char *, const char *))a[20])(from, to);
    g_last_error = result < 0 ? nt_file_error(result) : 0;
    return result == 0;
}

int CreateDirectoryW(const u16 *name, void *security)
{
    const void **a = ntapi();
    char path[96];
    int result;
    (void)security;
    if (!a || !a[21] || !narrow_path(name, path, sizeof(path))) {
        g_last_error = 123;
        return 0;
    }
    result = ((int (*)(const char *))a[21])(path);
    g_last_error = result < 0 ? nt_file_error(result) : 0;
    return result == 0;
}

u32 GetFileAttributesW(const u16 *name)
{
    const void **a = ntapi();
    char path[96];
    int result;
    if (!a || !a[22] || !narrow_path(name, path, sizeof(path))) {
        g_last_error = 123;
        return 0xFFFFFFFFu;
    }
    result = ((int (*)(const char *))a[22])(path);
    g_last_error = result < 0 ? nt_file_error(result) : 0;
    return result == 0 ? 0x80u : 0xFFFFFFFFu; /* FILE_ATTRIBUTE_NORMAL */
}

/* ---------------------------------------------------------------------------
 * Stub fallback: every remaining export in tools/coredll_exports.txt is
 * redirected here by the packer (--exports-file + --stub-symbol).
 * ------------------------------------------------------------------------- */
int coredll_stub(void)
{
    return 0;
}

/* WinCE DllMain(HINSTANCE,reason,reserved): detach releases any GDI
 * surfaces still live when an EXE exits without calling DeleteObject. */
int main(void *module,u32 reason,void *reserved)
{
    (void)module;(void)reserved;
    if(reason==0u)gdi_release_all(); /* DLL_PROCESS_DETACH */
#ifdef NTOS_EXWORD
    if(reason==0u) {
        /* Here COREDLL is built into D01 instead of reloaded per EXE.
         * Close the guest's remaining WinCE descriptors and reset its
         * synthetic window/keyboard state before the next test EXE. */
        const void **api=ntapi();
        for(unsigned i=0u;i<32u;++i)if(nt_files[i].used) {
            if(api && api[14])
                ((int (*)(int))api[14])(nt_files[i].fd);
            nt_files[i].used=0;
            nt_files[i].fd=-1;
            nt_files[i].token=0u;
        }
        g_window.magic=0u;
        g_edit.magic=0u;
        g_nt_gwes_initialized=0u;
        g_nt_dialogs_initialized=0u;
        nt_sip_flags=2u;
        g_qhead=g_qtail=0u;
        g_nt_paint_depth=g_nt_paint_pending=0u;
    }
#endif
    return 1;
}

/* NTOS_PHONE_SIP_FINDER: WinCE public APIs over bounded native services. */
typedef struct {
    u32 attr, size;
    u16 name[128];
} NT_FIND_NATIVE;
typedef struct {
    u32 attrs, times[6], size_hi, size_lo, oid;
    u16 name[260];
} NT_FIND_DATA;
static u32 nt_next_find_token=1u;
static struct {
    int used, fd;
    u32 token;
} nt_finds[8];
static int find_slot(void *handle)
{
    const u32 value=(u32)handle;
    if((value&0xF0000000u)!=0x30000000u)return -1;
    for(unsigned i=0u;i<8u;++i)
        if(nt_finds[i].used && nt_finds[i].token==value)
            return (int)i;
    return -1;
}
static void nt_copy_find(NT_FIND_DATA *out, const NT_FIND_NATIVE *in)
{
    out->attrs = in->attr;
    for (unsigned i = 0; i < 6; ++i)
        out->times[i] = 0;
    out->size_hi = 0;
    out->size_lo = in->size;
    out->oid = 0;
    unsigned i = 0;
    for (; i < 127 && in->name[i]; ++i)
        out->name[i] = in->name[i];
    out->name[i] = 0;
}
void *FindFirstFileW(const u16 *pattern, NT_FIND_DATA *out)
{
    const void **a = ntapi();
    char path[96];
    NT_FIND_NATIVE found;
    int fd = -1;
    if (!ntos_core_has_slot(24u)) {
        g_last_error = 50;
        return NT_INVALID_FILE;
    }
    if (!out || !a || !a[24] || !narrow_path(pattern, path, sizeof(path)))
        return NT_INVALID_FILE;
    unsigned i = 0;
    while (i < 8 && nt_finds[i].used)
        ++i;
    if (i == 8) {
        g_last_error = 4;
        return NT_INVALID_FILE;
    }
    if (((int (*)(const char *, int *, NT_FIND_NATIVE *))a[24])(path, &fd, &found) < 0) {
        g_last_error = 2;
        return NT_INVALID_FILE;
    }
    if(nt_next_find_token==0u || nt_next_find_token>0x0FFFFFFFu) {
        if(a[26])((int (*)(int))a[26])(fd); // one attempt, gate poisons on failure
        g_last_error=4;
        return NT_INVALID_FILE;
    }
    nt_finds[i].used = 1;
    nt_finds[i].fd = fd;
    nt_finds[i].token = 0x30000000u | nt_next_find_token++;
    nt_copy_find(out, &found);
    g_last_error = 0;
    return (void *)nt_finds[i].token;
}
int FindNextFileW(void *search, NT_FIND_DATA *out)
{
    const int slot = find_slot(search);
    const void **a = ntapi();
    NT_FIND_NATIVE found;
    if (!ntos_core_has_slot(25u)) {
        g_last_error = 50;
        return 0;
    }
    if (slot < 0 || !out || !a || !a[25]) {
        g_last_error = 6;
        return 0;
    }
    if (((int (*)(int, NT_FIND_NATIVE *))a[25])(nt_finds[slot].fd, &found) < 0) {
        g_last_error = 18;
        return 0;
    }
    nt_copy_find(out, &found);
    g_last_error = 0;
    return 1;
}
int FindClose(void *search)
{
    const int slot = find_slot(search);
    const void **a = ntapi();
    if (!ntos_core_has_slot(26u)) {
        g_last_error = 50;
        return 0;
    }
    if (slot < 0 || !a || !a[26])
        return 0;
    int result = ((int (*)(int))a[26])(nt_finds[slot].fd);
    if (result == 0) {
        nt_finds[slot].used = 0;
        nt_finds[slot].fd = -1;
        nt_finds[slot].token = 0u;
    }
    return result == 0;
}
typedef struct {
    u32 size, flags;
    NT_RECT desktop, sip;
    u32 data_size;
    void *data;
} NT_SIP_INFO;
int SipShowIM(u32 flags)
{
    if (flags > 1u) {
        g_last_error = 87;
        return 0;
    }
#ifdef NTOS_EXWORD
    /* Hardware QWERTY replaces CP400's portrait SIP. */
    if(flags)return 1;
#endif
    if((nt_sip_flags&1u)==flags)return 1;
    nt_sip_flags = 2u | flags;
    if(g_nt_gwes_initialized)
        nt_gwes_sip(&g_nt_gwes,flags);
    if(g_window.magic && !g_nt_sip_silent) {
        g_window.invalidated=1;
        enqueue((void *)&g_window,0x001Au,0,0); /* WM_SETTINGCHANGE */
    }
    /* HWNDs redraw after WM_SETTINGCHANGE. Painting the SIP first
     * wastes an LCD refresh and lets the parent erase it afterwards. */
    if(flags && !g_window.magic && !g_nt_sip_silent) {
        nt_sip_paint();
        coredll_refresh();
    }
    return 1;
}
int SipGetInfo(NT_SIP_INFO *info)
{
    if (!info || info->size != sizeof(*info)) {
        g_last_error = 87;
        return 0;
    }
    info->flags = nt_sip_flags;
    info->desktop.left = info->desktop.top = 0;
    info->desktop.right = NTOS_SCREEN_W;
    info->desktop.bottom = (nt_sip_flags & 1u) ? NT_GWES_SIP_TOP : NTOS_SCREEN_H;
    info->sip.left = 0;
    info->sip.top = NT_GWES_SIP_TOP;
    info->sip.right = NTOS_SCREEN_W;
    info->sip.bottom = NTOS_SCREEN_H;
    info->data_size = 0;
    info->data = 0;
    return 1;
}
int SipSetInfo(const NT_SIP_INFO *info)
{
    if (!info || info->size != sizeof(*info)) {
        g_last_error = 87;
        return 0;
    }
    return SipShowIM(info->flags & 1u);
}
#include "wince/nt_touchkb_render.inc"
#include "wince/nt_gwes_dialog_api.inc"
/* WinCE EDIT control: one bounded UTF-16 line, caller-visible HWND,
 * keyboard focus and WM_CHAR editing. The actual WinCE EDIT class has far
 * more behaviors (selection, undo, IME, multiline); none are implied.
 */
static void nt_edit_paint(void)
{
    if(!g_edit.magic || !g_edit.visible)return;
    const NT_RECT *r=&g_edit.bounds;
    if(r->right<=r->left+4 || r->bottom<=r->top+4)return;
    ntos_fillrect((u32)r->left,(u32)r->top,(u32)r->right,
                  (u32)r->bottom,0x00A0A0A0u);
    ntos_fillrect((u32)(r->left+1),(u32)(r->top+1),
                  (u32)(r->right-1),(u32)(r->bottom-1),
                  0x00FFFFFFu);
    const void **api=ntapi();
    if(!api || !api[7])return;
    const int old_h=g_font_height;
    g_font_height=14;
    const u32 old=SetTextColor((void *)1,0x00101010u);
    const int opaque=SetBkMode((void *)1,1);
    unsigned available=(unsigned)((r->right-r->left-8)/8);
    unsigned len=g_edit.value.length;
    unsigned skip=len>available?len-available:0u;
    if(available>0u)
        TextOutW((void *)1,r->left+4,r->top+5,
                 g_edit.value.text+skip,(int)(len-skip));
    g_font_height=old_h;
    SetTextColor((void *)1,old);
    SetBkMode((void *)1,opaque);
}


/* Native common controls share the existing flat white theme.
 * Every operation is integer-only, paints directly to the final framebuffer
 * and is repainted before modal dialogs and the system SIP are composed. */
static void nt_controls_paint(void)
{
    if(!g_window.magic || !g_window.visible)return;
    const int old_height=g_font_height;
    const u32 old_color=SetTextColor((void *)(uintptr_t)1u,0x002E281Fu);
    const int old_bk=SetBkMode((void *)(uintptr_t)1u,1);
    g_font_height=14;
    for(unsigned i=0;i<NT_CTL_MAX;++i) {
        NT_COMMON_CTL *c=&g_common_controls[i];
        if(!c->handle || !c->visible || c->parent!=(void *)&g_window)continue;
        int l=c->bounds.left,t=c->bounds.top;
        int r=c->bounds.right,b=c->bounds.bottom;
        if(r-l<5 || b-t<5)continue;
        if(c->role==NT_CTL_STATIC) {
            ntos_fillrect((u32)l,(u32)t,(u32)r,(u32)b,0x00FFFFFFu);
        } else {
            ntos_fillrect((u32)l,(u32)t,(u32)r,(u32)b,0x00B7B0A5u);
            ntos_fillrect((u32)(l+1),(u32)(t+1),(u32)(r-1),(u32)(b-1),
                           c->enabled?0x00F7F8FAu:0x00E1E1E1u);
        }
        if(c->role==NT_CTL_PROGRESS) {
            int w=r-l-4;
            u32 span=c->maximum-c->minimum;
            u32 range=c->value-c->minimum;
            /* Avoid SH4 freestanding ___udivsi3_i4i: at most 320
             * integer comparisons per paint, no software division. */
            int filled=0;
            u32 target=range*(u32)w;
            while(filled<w && (u32)(filled+1)*span<=target)
                ++filled;
            if(filled>0)
                ntos_fillrect((u32)(l+2),(u32)(t+2),
                              (u32)(l+2+filled),(u32)(b-2),0x00C77735u);
            continue;
        }
        if(c->role==NT_CTL_EDIT) {
            ntos_fillrect((u32)(l+1),(u32)(t+1),
                          (u32)(r-1),(u32)(b-1),0x00FFFFFFu);
        }
        if(c->role==NT_CTL_CHECKBOX && r-l>=24 && b-t>=22) {
            ntos_fillrect((u32)(l+4),(u32)(t+5),
                          (u32)(l+18),(u32)(t+19),0x00E0D3BEu);
            ntos_fillrect((u32)(l+5),(u32)(t+6),
                          (u32)(l+17),(u32)(t+18),0x00FFFFFFu);
            if(c->checked) {
                ntos_line((u32)(l+7),(u32)(t+12),
                          (u32)(l+10),(u32)(t+15),0x00519E32u);
                ntos_line((u32)(l+10),(u32)(t+15),
                          (u32)(l+15),(u32)(t+7),0x00519E32u);
            }
            l+=23;
        }
        if(c->role==NT_CTL_LISTBOX || c->role==NT_CTL_COMBOBOX) {
            const unsigned rows=c->role==NT_CTL_COMBOBOX?1u:c->line_count;
            for(unsigned row=0;row<rows;++row) {
                unsigned index=c->role==NT_CTL_COMBOBOX?
                    (c->selected==0xffffffffu?0u:c->selected):row;
                if(index>=c->line_count)break;
                int y=t+3+(int)row*20;
                if(y+18>b-2)break;
                if(index==c->selected)
                    ntos_fillrect((u32)(l+2),(u32)y,
                                  (u32)(r-2),(u32)(y+18),0x00EEE0CEu);
                unsigned n=0u,cap=(unsigned)(r-l-10)/8u;
                if(cap>NT_CTL_LIST_TEXT-1u)cap=NT_CTL_LIST_TEXT-1u;
                while(n<cap && c->lines[index][n])++n;
                if(n)TextOutW((void *)(uintptr_t)1u,l+5,y+2,c->lines[index],(int)n);
            }
            continue;
        }
        unsigned n=0u,cap=(unsigned)(r-l-10)/8u;
        if(cap>=NT_CTL_TEXT_MAX)cap=NT_CTL_TEXT_MAX-1u;
        while(n<cap && c->title[n])++n;
        if(n)TextOutW((void *)(uintptr_t)1u,l+5,t+(b-t-14)/2,c->title,(int)n);
    }
    g_font_height=old_height;
    SetTextColor((void *)(uintptr_t)1u,old_color);
    SetBkMode((void *)(uintptr_t)1u,old_bk);
}

/* Private serial launcher; unavailable on old firmware, never calls beyond its table. */
int coredll_launch(const char *path)
{
    const void **a = ntapi();
#ifdef NTOS_CORE_HOST_TEST
    /* the host test has no mapped API window at 0x08100000: the table
     * pointer (slot 27) is the whole contract */
    if (!path || !a || !a[27])
        return 0;
#else
    if (!path || !ntos_api_has_slot((const volatile uint32_t *)0x08100000u, 27u) || !a || !a[27])
        return 0;
#endif
    return ((int (*)(const char *))a[27])(path);
}

/* ---------------------------------------------------------------------------
 * File Explorer file-model services (stubs until now): CopyFileW composites
 * from the CreateFileW/ReadFile/WriteFile services, RemoveDirectoryW reuses
 * the kernel unlink on the (empty) directory path, and the CreateProcessW /
 * GetCommandLineW pair carries a launch argument across the foreground
 * hand-off through the \fls0\intent.dat file — the same private channel
 * StartHost uses (\fls0\next.dat).
 * ------------------------------------------------------------------------- */
static const u16 intent_path[] = {'\\', 'f', 'l', 's', '0', '\\', 'i', 'n',
                                  't',  'e',  'n', 't', '.', 'd', 'a', 't', 0};

int CopyFileW(const u16 *from, const u16 *to, int fail_if_exists)
{
    void *src, *dst;
    u32 total = 0;
    if (!from || !to)
        return 0;
    if (fail_if_exists) {
        src = CreateFileW(to, NT_GENERIC_READ, 1, 0, 3, 0, 0);
        if (src != NT_INVALID_FILE) {
            CloseHandle(src);
            return 0;
        }
    }
    src = CreateFileW(from, NT_GENERIC_READ, 1, 0, 3, 0, 0);
    if (src == NT_INVALID_FILE)
        return 0;
    dst = CreateFileW(to, NT_GENERIC_WRITE, 1, 0, 2 /*CREATE_ALWAYS*/, 0, 0);
    if (dst == NT_INVALID_FILE) {
        CloseHandle(src);
        return 0;
    }
    u32 srclen = GetFileSize(src, 0);
    for (;;) {
        unsigned char buf[512];
        u32 got = 0, done = 0;
        if (!ReadFile(src, buf, sizeof(buf), &got, 0))
            break;
        if (!got)
            break;
        if (!WriteFile(dst, buf, got, &done, 0) || done != got)
            break;
        total += done;
    }
    CloseHandle(src);
    CloseHandle(dst);
    return total == srclen; /* full copy only */
}

int RemoveDirectoryW(const u16 *name)
{
    const void **a = ntapi();
    char path[96];
    if (!a || !a[19] || !narrow_path(name, path, sizeof(path)))
        return 0;
    /* the kernel unlink service removes an empty directory on this
     * firmware, exactly like the native shell's folder delete */
    return ((int (*)(const char *))a[19])(path) == 0;
}

static u16 g_cmdline[256];
static int g_cmdline_read;

const u16 *GetCommandLineW(void)
{
    if (!g_cmdline_read) {
        u32 got = 0;
        g_cmdline_read = 1;
        g_cmdline[0] = 0;
        void *h = CreateFileW(intent_path, NT_GENERIC_READ, 1, 0, 3, 0, 0);
        if (h != NT_INVALID_FILE) {
            unsigned char buf[200];
            if (ReadFile(h, buf, sizeof(buf) - 1, &got, 0) && got) {
                u32 i;
                for (i = 0; i < got && i < 254; ++i)
                    g_cmdline[i] = buf[i];
                g_cmdline[i] = 0;
            }
            CloseHandle(h);
        }
        DeleteFileW(intent_path); /* consume: one launch, one argument */
    }
    return g_cmdline;
}

int CreateProcessW(const u16 *image, const u16 *cmdline, void *pa, void *ta,
                   int inherit, u32 flags, void *env, const u16 *cwd,
                   void *si, void *pi)
{
    char narrow[128];
    u32 i = 0;
    (void)pa; (void)ta; (void)inherit; (void)flags; (void)env;
    (void)cwd; (void)si; (void)pi;
    if (!image || !narrow_path(image, narrow, sizeof(narrow)))
        return 0;
    /* persist the launch argument, then hand the foreground over */
    if (cmdline && cmdline[0]) {
        void *h = CreateFileW(intent_path, NT_GENERIC_WRITE, 1, 0, 2, 0, 0);
        if (h != NT_INVALID_FILE) {
            unsigned char buf[200];
            u32 n = 0, done = 0;
            while (cmdline[n] && n < sizeof(buf) - 1) {
                buf[n] = (unsigned char)cmdline[n];
                ++n;
            }
            WriteFile(h, buf, n, &done, 0);
            CloseHandle(h);
        }
        /* a fresh process reads the intent once at startup */
        g_cmdline_read = 0;
        g_cmdline[0] = 0;
        (void)i;
    }
    return coredll_launch(narrow);
}

/* Legacy WinCE EXEs share the same optional soft keys as UIX apps. */
static int legacy_nav = 1, legacy_nav_loaded, legacy_touch, legacy_key, legacy_x, legacy_y;
static int is_phone_shell(void)
{
    static const u16 name[] = {'S', 't', 'a', 'r', 't', 'H', 'o', 's', 't', 0};
    return same_wstr(g_class_name, name);
}
static int is_hosted_phone(void)
{
    static const u16 edge[] = {'E','d','g','e','M','o','b','i','l','e',0};
    static const u16 calc[] = {'C','a','l','c','u','l','a','t','o','r',0};
    static const u16 files[] = {'F','i','l','e','E','x','p','l','o','r','e','r',0};
    static const u16 cortana[] = {'C','o','r','t','a','n','a',0};
    return same_wstr(g_class_name, edge) || same_wstr(g_class_name, calc) ||
           same_wstr(g_class_name, files) || same_wstr(g_class_name, cortana);
}
static const u16 legacy_pref[] = {'\\', 'f', 'l', 's', '0', '\\', 'n',
                                  'a',  'v', '.', 'd', 'a', 't',  0};
static int legacy_enabled(void)
{
    if (is_phone_shell() || is_hosted_phone())
        return 0;
    if (!legacy_nav_loaded) {
        legacy_nav_loaded = 1;
        void *f = CreateFileW(legacy_pref, NT_GENERIC_READ, 1, 0, 3, 0, 0);
        if (f != NT_INVALID_FILE) {
            unsigned char value = 1;
            u32 got = 0;
            if (ReadFile(f, &value, 1, &got, 0) && got == 1 && value <= 1)
                legacy_nav = value;
            CloseHandle(f);
        }
    }
    return legacy_nav;
}
static void legacy_nav_paint(void)
{
    if (!legacy_enabled())
        return;
    /* Keep native apps and StartHost on exactly the same shell chrome:
     * pale background, nearly-black Back/Windows/Search glyphs. */
    const u32 c = 0x0016100cu; /* RGB(12,16,22): same as phone NAV_INK */
    ntos_fillrect(0, 488, 320, 528, 0x00f4e9dau);
    ntos_line(55, 508, 75, 508, c);
    ntos_line(55, 508, 63, 500, c);
    ntos_line(55, 508, 63, 516, c);
    ntos_fillrect(151, 499, 159, 507, c);
    ntos_fillrect(161, 499, 169, 507, c);
    ntos_fillrect(151, 509, 159, 517, c);
    ntos_fillrect(161, 509, 169, 517, c);
    ntos_line(255, 498, 260, 497, c);
    ntos_line(260, 497, 265, 500, c);
    ntos_line(265, 500, 266, 505, c);
    ntos_line(266, 505, 262, 510, c);
    ntos_line(262, 510, 257, 511, c);
    ntos_line(257, 511, 252, 507, c);
    ntos_line(252, 507, 252, 502, c);
    ntos_line(252, 502, 255, 498, c);
    ntos_line(253, 510, 246, 518, c);
}
static int legacy_nav_input(NT_MSG *msg)
{
    if (!legacy_enabled())
        return 0;
    int x = msg->pt.x, y = msg->pt.y;
    if (legacy_touch && msg->message == 0x201u) {
        if (x - legacy_x > 10 || legacy_x - x > 10 || y - legacy_y > 10 || legacy_y - y > 10)
            legacy_key = -1;
        msg->message = 0;
        return 1;
    }
    if (msg->message == 0x201u && y >= 488) {
        legacy_touch = 1;
        legacy_x = x;
        legacy_y = y;
        legacy_key = x < 106 ? 0 : x < 213 ? 1 : 2;
        msg->message = 0;
        return 1;
    }
    if (!legacy_touch)
        return 0;
    if (msg->message == 0x200u) {
        if (x - legacy_x > 10 || legacy_x - x > 10 || y - legacy_y > 10 || legacy_y - y > 10)
            legacy_key = -1;
        msg->message = 0;
        return 1;
    }
    if (msg->message != 0x202u)
        return 0;
    legacy_touch = 0;
    msg->message = 0;
    if (x - legacy_x > 10 || legacy_x - x > 10 || y - legacy_y > 10 || legacy_y - y > 10)
        legacy_key = -1;
    if (legacy_key == 0) {
        msg->message = 0x100u;
        msg->wParam = 0x1bu;
        return 1;
    }
    if (legacy_key > 0 && coredll_launch("\\fls0\\STARTHOST.EXE")) {
        if (legacy_key == 2) {
            static const u16 intent[] = {'\\', 'f', 'l', 's', '0', '\\', 'n', 'e',
                                         'x',  't', '.', 'd', 'a', 't',  0};
            void *f = CreateFileW(intent, NT_GENERIC_WRITE, 1, 0, 2, 0, 0);
            if (f != NT_INVALID_FILE) {
                unsigned char value = 1;
                u32 done = 0;
                WriteFile(f, &value, 1, &done, 0);
                CloseHandle(f);
            }
        }
        PostQuitMessage(0);
    }
    return 1;
}

#if defined(NTOS_EXWORD) && !defined(NTOS_EXWORD_HOST_TEST)
/* The SH4 static export table stores 32-bit SH function addresses.
 * A 64-bit native host test exercises COREDLL logic without this table. */
#include "../exword/ntos_exword_core_exports.inc"
#endif
