/* host/gate.c on a PC, with every host call able to fail. The properties:
 *   - after any request, no descriptor and no search handle is open;
 *   - no descriptor is closed twice;
 *   - after a failed close nothing else reaches the host.
 * make test */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <hostfs.h>
#include <ntstatus.h>

static int calls, failAt, openFiles, openFinds, badClose, hostCalls, findAt, closeFailed, afterPoison;
static int fail(void)
{
    hostCalls++;
    if (closeFailed) afterPoison++;
    return failAt && ++calls == failAt;
}
static int lower_case;
static int m_open(const char *p, int w) {
    (void)w;
    if (fail()) return -1;
    if (lower_case && strcmp(p, "R:\\one.txt")) return -1;
    openFiles++;
    return 3;
}
static int m_close(int fd)
{
    (void)fd;
    if (!openFiles) badClose++;
    else openFiles--;
    if (fail()) { closeFailed = 1; return -9; }
    return 0;
}
static int m_size(int fd) { (void)fd; return fail() ? -1 : 3000; }
static int m_seek(int fd, int at) { (void)fd; return fail() ? -1 : at; }
static int m_read(int fd, void *b, int n) { (void)fd; if (fail()) return -1; memset(b, 'r', (size_t)n); return n; }
static int m_write(int fd, const void *b, int n) { (void)fd; (void)b; return fail() ? -1 : n; }
static int m_create(const char *p) { (void)p; return fail() ? -1 : 0; }
static int m_remove(const char *p) { (void)p; return fail() ? -1 : 0; }
static int m_mkdir(const char *p) { (void)p; return fail() ? -1 : 0; }
static int entry(char *name, ULONG *kind, ULONG *size)
{
    static const char *names[] = { ".", "..", "ONE.TXT", "TWO.TXT" };
    if (findAt >= 4) return -1;
    strcpy(name, lower_case && findAt == 2 ? "one.txt" : names[findAt]);
    findAt++;
    *kind = HOSTFS_FILE;
    *size = lower_case ? 0 : 7;
    return 0;
}
static int m_find_first(const char *p, int *h, char *name, ULONG *kind, ULONG *size)
{
    (void)p;
    if (fail()) return -1;
    findAt = 0;
    openFinds++;
    *h = 1;
    return entry(name, kind, size);
}
static int m_find_next(int h, char *name, ULONG *kind, ULONG *size) { (void)h; return fail() ? -1 : entry(name, kind, size); }
static int m_find_close(int h)
{
    (void)h;
    if (!openFinds) badClose++;
    else openFinds--;
    if (fail()) { closeFailed = 1; return -9; }
    return 0;
}
static const HOST_OPS ops = { m_open, m_close, m_size, m_seek, m_read, m_write, m_create, m_remove, m_mkdir,
                              m_find_first, m_find_next, m_find_close };

static UCHAR buffer[3000], bounce[HOSTFS_BOUNCE_CAP];
static char path[HOSTFS_PATH_CAP];
static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

static void fresh(HOST_VOLUME *v)
{
    memset(v, 0, sizeof(*v));
    v->ops = &ops;
    v->root = "R:";
    v->flat = 1;
    v->path = path;
    v->bounce = bounce;
    calls = openFiles = openFinds = badClose = hostCalls = closeFailed = afterPoison = 0;
}
static NTSTATUS run(HOST_VOLUME *v, ULONG op, const char *name, ULONG length, ULONG index)
{
    HOSTFS_REQUEST r;
    memset(&r, 0, sizeof(r));
    r.Op = op;
    r.Path = (char *)name;
    r.Length = length;
    r.Buffer = length ? buffer : 0;
    r.Index = index;
    return HostFsExecute(v, &r);
}

int main(void)
{
    HOST_VOLUME v;
    static const struct { ULONG op; const char *name; ULONG length, index; } cases[] = {
        { HOSTOP_READ, "ONE.TXT", 3000, 0 }, { HOSTOP_WRITE, "ONE.TXT", 3000, 0 },
        { HOSTOP_STAT, "TWO.TXT", 0, 0 },    { HOSTOP_STAT, "NONE", 0, 0 },
        { HOSTOP_LIST, "", 0, 0 },           { HOSTOP_LIST, "", 0, 1 },
        { HOSTOP_LIST, "", 0, 99 },          { HOSTOP_CREATE, "NEW", 0, 0 },
        { HOSTOP_DELETE, "NEW", 0, 0 },
    };
    int runs = 0;
    for (unsigned c = 0; c < sizeof(cases) / sizeof(cases[0]); c++)
        for (failAt = 0; failAt <= 24; failAt++, runs++) {
            fresh(&v);
            NTSTATUS st = run(&v, cases[c].op, cases[c].name, cases[c].length, cases[c].index);
            CHECK(openFiles == 0);
            CHECK(openFinds == 0);
            CHECK(badClose == 0);
            if (closeFailed) {
                CHECK(v.poisoned);
                CHECK(!NT_SUCCESS(st));
                int before = hostCalls;
                CHECK(run(&v, HOSTOP_READ, "ONE.TXT", 16, 0) == STATUS_DEVICE_DATA_ERROR);
                CHECK(hostCalls == before && !afterPoison);
            } else CHECK(v.opens == v.closes);
        }
    /* refused before anything reaches the host */
    failAt = 0;
    static const char *refused[] = { "x.d01", "X.HH3", "a.htm", "a.cji", "NEPTUNE.IMG", "TCPACK.IMG", ".hidden", ".", "..", "a\\b", "c:d", "a*", "" };
    for (unsigned i = 0; i < sizeof(refused) / sizeof(refused[0]); i++) {
        fresh(&v);
        CHECK(!NT_SUCCESS(run(&v, HOSTOP_DELETE, refused[i], 0, 0)));
        CHECK(!NT_SUCCESS(run(&v, HOSTOP_WRITE, refused[i], 8, 0)));
        CHECK(hostCalls == 0);
    }
    lower_case = 1;
    fresh(&v);
    CHECK(run(&v, HOSTOP_STAT, "ONE.TXT", 0, 0) == STATUS_SUCCESS);
    CHECK(!strcmp(path, "R:\\one.txt"));
    CHECK(run(&v, HOSTOP_READ, "ONE.TXT", 3000, 0) == STATUS_SUCCESS);
    CHECK(!openFiles && !openFinds && v.opens == v.closes);
    lower_case = 0;
    printf("hostfs_test: %d injected-failure runs, %d failures\n", runs, failures);
    return failures != 0;
}
