/* HAL for the host simulator: threads are ucontexts, the clock advances when
 * the system is idle, and a script plays the part of the user.
 *   type TEXT      send TEXT and Enter to the serial input
 *   tap X Y        touch the screen there
 *   shot NAME      save the screen as NAME.ppm
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ucontext.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <termios.h>
#include <hal.h>
#include "sim.h"

#define HOST_STACK (256 * 1024)
static USHORT *shadow;
static FILE *script;
static char typed[256];
static int typedAt, touchTicks, touchX, touchY, settle;
static int dragX, dragY, dragging;
static const char *shotDirectory = ".";

void SimOpenScript(const char *path, const char *shots)
{
    script = path ? fopen(path, "r") : 0;
    if (shots) shotDirectory = shots;
}
void SimScreenshot(const char *name)
{
    char path[512];
    int w = HalBoard->Width, h = HalBoard->Height;
    snprintf(path, sizeof(path), "%s/%s.ppm", shotDirectory, name);
    FILE *f = fopen(path, "wb");
    if (!f || !shadow) return;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int i = 0; i < w * h; i++) {
        USHORT p = shadow[i];
        fputc(((p >> 11) & 31) * 255 / 31, f);
        fputc(((p >> 5) & 63) * 255 / 63, f);
        fputc((p & 31) * 255 / 31, f);
    }
    fclose(f);
}
void HalVideoSetCache(unsigned *table) { (void)table; }
void HalVideoInvalidate(void) {}
void HalVideoPresent(const USHORT *fb, int y0, int y1)
{
    int w = HalBoard->Width;
    if (!shadow) shadow = calloc((size_t)w * HalBoard->Height, 2);
    memcpy(shadow + y0 * w, fb + y0 * w, (size_t)(y1 - y0) * w * 2);
}

unsigned long SimPresentedPixels;
void HalVideoPresentRect(const USHORT *fb, int x0, int y0, int x1, int y1)
{
    int w = HalBoard->Width;
    if (x1 > w) x1 = w;
    if (y1 > HalBoard->Height) y1 = HalBoard->Height;
    if (x1 <= x0 || y1 <= y0) return;
    if (!shadow) shadow = calloc((size_t)w * HalBoard->Height, 2);
    for (int y = y0; y < y1; y++) memcpy(shadow + y * w + x0, fb + y * w + x0, (size_t)(x1 - x0) * 2);
    SimPresentedPixels += (unsigned long)(x1 - x0) * (y1 - y0);
}

struct start { void (*entry)(void *, void *); void *a, *b; };
static void trampoline(unsigned hi, unsigned lo)
{
    struct start *s = (struct start *)(((uintptr_t)hi << 32) | lo);
    s->entry(s->a, s->b);
    abort();
}
void HalContextInit(KCONTEXT *ctx, void *stack, ULONG size, void (*entry)(void *, void *), void *a, void *b)
{
    UNREFERENCED(stack); UNREFERENCED(size);       /* host code needs far more */
    ucontext_t *u = calloc(1, sizeof(*u));
    struct start *s = malloc(sizeof(*s));
    *s = (struct start){ entry, a, b };
    getcontext(u);
    u->uc_stack.ss_sp = malloc(HOST_STACK);
    u->uc_stack.ss_size = HOST_STACK;
    makecontext(u, (void (*)(void))trampoline, 2, (unsigned)((uintptr_t)s >> 32), (unsigned)(uintptr_t)s);
    ctx->Host = u;
}
void HalContextSwitch(KCONTEXT *from, KCONTEXT *to)
{
    if (!from->Host) from->Host = calloc(1, sizeof(ucontext_t));
    swapcontext(from->Host, to->Host);
}

int HalDebugGetc(void)
{
    if (!typed[typedAt]) return -1;
    return (unsigned char)typed[typedAt++];
}
void HalDebugPutc(char c) { putchar(c); }
/* The PPP link of the simulator is a character device named by NEPTUNE_LINK (a pty from socat, or one end
 * of a pppd run on the host); without it there is no link. */
static int linkFd = -2;
static int link_open(void)
{
    if (linkFd == -2) {
        const char *p = getenv("NEPTUNE_LINK");
        linkFd = -1;
        if (p) {
            linkFd = open(p, O_RDWR | O_NOCTTY | O_NONBLOCK);
            if (linkFd >= 0) {
                struct termios t;
                if (tcgetattr(linkFd, &t) == 0) { cfmakeraw(&t); tcsetattr(linkFd, TCSANOW, &t); }
            }
        }
    }
    return linkFd >= 0;
}
int HalLinkPresent(void) { return link_open(); }
void HalLinkPutc(unsigned char c) { if (link_open()) { while (write(linkFd, &c, 1) < 0 && errno == EAGAIN) ; } }
int HalLinkGetc(void)
{
    unsigned char c;
    if (!link_open() || read(linkFd, &c, 1) != 1) return -1;
    return c;
}
int HalTouchRead(int *x, int *y)
{
    *x = touchX;
    *y = touchY;
    return touchTicks > 0;
}
void HalKeyScan(USHORT words[6]) { memset(words, 0, 12); }
int HalReadRtc(HAL_TIME *t)
{
    time_t now = time(0);
    struct tm *m = gmtime(&now);
    *t = (HAL_TIME){ (USHORT)(m->tm_year + 1900), (USHORT)(m->tm_mon + 1), (USHORT)m->tm_mday,
                     (USHORT)m->tm_hour, (USHORT)m->tm_min, (USHORT)m->tm_sec, 0 };
    return 1;
}

static void next_command(void)
{
    char line[256], name[64];
    if (!script || !fgets(line, sizeof(line), script)) {
        fflush(stdout);
        exit(0);
    }
    line[strcspn(line, "\r\n")] = 0;
    if (!strncmp(line, "type ", 5)) {
        snprintf(typed, sizeof(typed), "%.250s\n", line + 5);
        typedAt = 0;
        settle = 8;
    } else if (sscanf(line, "tap %d %d", &touchX, &touchY) == 2) {
        touchTicks = 3;
        settle = 8;
    } else if (sscanf(line, "drag %d %d %d %d", &touchX, &touchY, &dragX, &dragY) == 4) {
        touchTicks = 8;                 /* moves half way through */
        dragging = 1;
        settle = 12;
    } else if (sscanf(line, "shot %63s", name) == 1) SimScreenshot(name);
}
void HalIdle(void)
{
    if (touchTicks) touchTicks--;
    if (dragging && touchTicks == 4) touchX = dragX, touchY = dragY, dragging = 0;
    if (settle) settle--;
    else if (!typed[typedAt]) next_command();
    KiClockInterrupt();
}
void HalInitialize(const LOADER_PARAMETER_BLOCK *b) { HalBoard = HalQueryBoard(b->BoardId); }
void HalEnableInterrupts(void) {}
void HalDisableInterrupts(void) {}
void HalStartClock(ULONG hz) { UNREFERENCED(hz); }
void HalSweepCache(void *base, ULONG length) { UNREFERENCED(base); UNREFERENCED(length); }
void HalHalt(ULONG action)
{
    UNREFERENCED(action);
    SimScreenshot("halt");
    fflush(stdout);
    exit(0);
}
void PspUserThreadStart(void *start, void *argument)
{
    ((void (*)(void *))start)(argument);
    NtTerminateThreadSim();
}
