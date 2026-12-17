#include "fakefs.h"
#include <rtl.h>

#ifdef EXQ_TEST_MAILBOX
#define FILES 40
#else
#define FILES 32
#endif
#define CAPACITY 2048
static struct { char path[160]; const UCHAR *data; ULONG size; int used; UCHAR own[CAPACITY]; } files[FILES];
static struct { int used, file; ULONG at; } fds[4];
static struct { int used, at; char dir[160]; } finder;
static ULONG opens, closes, bad;

/* the EX-word file system is case-sensitive, so is the fake one */
static int same(const char *a, const char *b)
{
    while (*a && *a == *b) a++, b++;
    return *a == *b;
}
static int lookup(const char *path)
{
    for (int i = 0; i < FILES; i++)
        if (files[i].used && same(files[i].path, path)) return i;
    return -1;
}
static int slot(const char *path)
{
    for (int i = 0; i < FILES; i++)
        if (!files[i].used) {
            files[i].used = 1;
            files[i].size = 0;
            files[i].data = files[i].own;
            rtl_strcpy(files[i].path, path, sizeof(files[i].path));
            return i;
        }
    return -1;
}
void FakeAdd(const char *path, const void *data, ULONG size)
{
    int f = slot(path);
    if (f < 0) return;
    files[f].data = data;
    files[f].size = size;
}
int FakeOpen(const char *path, int write)
{
    UNREFERENCED(write);
    int f = lookup(path);
    for (int i = 0; f >= 0 && i < 4; i++)
        if (!fds[i].used) { fds[i].used = 1; fds[i].file = f; fds[i].at = 0; opens++; return i + 3; }
    return -1;
}
static int valid(int fd)
{
    if (fd >= 3 && fd < 7 && fds[fd - 3].used) return 1;
    bad++;
    return 0;
}
int FakeClose(int fd)
{
    if (!valid(fd)) return -1;
    fds[fd - 3].used = 0;
    closes++;
    return 0;
}
int FakeSize(int fd) { return valid(fd) ? (int)files[fds[fd - 3].file].size : -1; }
int FakeSeek(int fd, int at)
{
    if (!valid(fd) || at < 0) return -1;
    fds[fd - 3].at = (ULONG)at;
    return at;
}
int FakeRead(int fd, void *b, int n)
{
    if (!valid(fd)) return -1;
    ULONG f = (ULONG)fds[fd - 3].file, at = fds[fd - 3].at;
    ULONG left = files[f].size > at ? files[f].size - at : 0;
    if ((ULONG)n > left) n = (int)left;
    memcpy(b, files[f].data + at, (size_t)n);
    fds[fd - 3].at += (ULONG)n;
    return n;
}
#ifdef EXQ_TEST_MAILBOX
/* Publish actual guest-written evidence to a reserved uncached test page. */
static void report_file(ULONG f)
{
    static const char *const names[] = {
        "BOOT.TXT", "SH4CC.TXT", "SHLINK.TXT", "P1.TXT", "RUN1.TXT",
        "CC.TXT", "P2.TXT", "TC.TXT", "MEM.TXT", "LOW.TXT",
        "P3.TXT", "CC2.TXT", "BINDEL.TXT"
    };
    const char *leaf = files[f].path;
    for (const char *p = leaf; *p; p++) if (*p == '\\') leaf = p + 1;
    for (unsigned i = 0; i < sizeof(names)/sizeof(names[0]); i++) {
        if (rtl_stricmp(leaf, names[i])) continue;
        volatile ULONG *slot = (volatile ULONG *)(EXQ_TEST_MAILBOX + 0x200u + i*0x100u);
        volatile UCHAR *bytes = (volatile UCHAR *)(slot + 1);
        ULONG size = files[f].size;
        if (size > 252) size = 252;
        *slot = 0;
        for (ULONG j = 0; j < size; j++) bytes[j] = files[f].data[j];
        __asm__ volatile("synco" ::: "memory");
        *slot = size;
    }
}
#endif

int FakeWrite(int fd, const void *b, int n)
{
    if (!valid(fd)) return -1;
    ULONG f = (ULONG)fds[fd - 3].file, at = fds[fd - 3].at;
    if (files[f].data != files[f].own || at + (ULONG)n > CAPACITY) return -1;
    memcpy(files[f].own + at, b, (size_t)n);
    if (at + (ULONG)n > files[f].size) files[f].size = at + (ULONG)n;
#ifdef EXQ_TEST_MAILBOX
    report_file(f);
#endif
    fds[fd - 3].at += (ULONG)n;
    return n;
}
int FakeCreate(const char *path) { return lookup(path) < 0 && slot(path) >= 0 ? 0 : -1; }
int FakeRemove(const char *path)
{
    int f = lookup(path);
    if (f < 0) return -1;
    files[f].used = 0;
    return 0;
}
static int emit(const char **leaf, ULONG *size)
{
    ULONG n = strlen(finder.dir);
    for (; finder.at < FILES; finder.at++) {
        const char *p = files[finder.at].path;
        if (!files[finder.at].used || strlen(p) <= n + 1 || memcmp(p, finder.dir, n) || p[n] != '\\') continue;
        const char *rest = p + n + 1;
        int deeper = 0;
        for (const char *q = rest; *q; q++) deeper |= *q == '\\';
        if (deeper) continue;
        *leaf = rest;
        *size = files[finder.at].size;
        finder.at++;
        return 0;
    }
    return -1;
}
/* pattern: "folder\*" */
int FakeFindFirst(const char *pattern, int *handle, const char **leaf, ULONG *size)
{
    ULONG n = strlen(pattern);
    if (finder.used || n < 2 || n >= sizeof(finder.dir)) return -1;
    rtl_strcpy(finder.dir, pattern, sizeof(finder.dir));
    finder.dir[n - 2] = 0;
    finder.at = 0;
    if (emit(leaf, size)) return -1;
    finder.used = 1;
    *handle = 9;
    opens++;
    return 0;
}
int FakeFindNext(int handle, const char **leaf, ULONG *size)
{
    return handle == 9 && finder.used ? emit(leaf, size) : -1;
}
int FakeFindClose(int handle)
{
    if (handle != 9 || !finder.used) { bad++; return -1; }
    finder.used = 0;
    closes++;
    return 0;
}
void FakeReport(void)
{
    char line[120];
    rtl_snprintf(line, sizeof(line), "fake host: %u opens, %u closes, %u bad calls%s\r\n", opens, closes, bad,
                 opens == closes && !bad ? " (nothing left open)" : " FAILED");
    for (const char *p = line; *p; p++) HalDebugPutc(*p);
}
