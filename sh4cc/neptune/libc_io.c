/* stdio.h, io.h, dos.h, dir.h, process.h and time.h over the system layer */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <io.h>
#include <dos.h>
#include <dir.h>
#include <process.h>
#include <time.h>
#include <ctype.h>
#include "sys.h"

enum { F_READ = 1, F_WRITE = 2, F_EOF = 4, F_ERROR = 8, F_CONSOLE = 16, F_OPEN = 32, F_OWNBUF = 64, F_APPEND = 128 };
FILE _streams[3];
static FILE files[FOPEN_MAX];
static int io_ready;
static char stdout_buffer[BUFSIZ];

static void init_io(void)
{
    if (io_ready)
        return;
    io_ready = 1;
    _streams[0].fd = sys_stdio(0);
    _streams[0].flags = F_READ | F_CONSOLE | F_OPEN;
    _streams[0].unget = -1;
    _streams[1].fd = sys_stdio(1);
    _streams[1].flags = F_WRITE | F_CONSOLE | F_OPEN;
    _streams[1].buf = stdout_buffer;
    _streams[1].bufsize = BUFSIZ;
    _streams[1].unget = -1;
    _streams[2].fd = sys_stdio(2);
    _streams[2].flags = F_WRITE | F_CONSOLE | F_OPEN;
    _streams[2].unget = -1;
}
void _stdio_init(void) { init_io(); }
static int flush_buffer(FILE *f)
{
    int done = 0;
    int n;
    if (!(f->flags & F_WRITE) || !f->len)
        return 0;
    while (done < f->len) {
        n = sys_write(f->fd, f->buf + done, f->len - done);
        if (n <= 0) {
            f->flags |= F_ERROR;
            f->len = 0;
            return EOF;
        }
        done += n;
    }
    f->offset += f->len;
    f->len = 0;
    return 0;
}
int fflush(FILE *f)
{
    int i;
    int r = 0;
    init_io();
    if (!f) {
        if (flush_buffer(stdout))
            r = EOF;
        for (i = 0; i < FOPEN_MAX; i++)
            if ((files[i].flags & F_OPEN) && flush_buffer(&files[i]))
                r = EOF;
        return r;
    }
    return flush_buffer(f);
}
void _flush_all(void) { fflush(0); }
static int give_buffer(FILE *f)
{
    if (f->buf)
        return 1;
    f->buf = malloc(BUFSIZ);
    if (!f->buf)
        return 0;
    f->bufsize = BUFSIZ;
    f->flags |= F_OWNBUF;
    return 1;
}
FILE *fopen(const char *name, const char *mode)
{
    int i;
    int plus = strchr(mode, '+') != 0;
    int how;
    FILE *f = 0;
    init_io();
    for (i = 0; i < FOPEN_MAX && !f; i++)
        if (!(files[i].flags & F_OPEN))
            f = &files[i];
    if (!f) {
        errno = EMFILE;
        return 0;
    }
    if (mode[0] == 'r')
        how = plus ? SYS_UPDATE : SYS_READ;
    else if (mode[0] == 'a')
        how = SYS_APPEND;
    else
        how = SYS_WRITE;
    memset(f, 0, sizeof(*f));
    f->fd = sys_open(name, how);
    if (f->fd < 0) {
        errno = ENOENT;
        return 0;
    }
    f->flags = F_OPEN | (mode[0] == 'r' ? F_READ : F_WRITE) | (plus ? F_READ | F_WRITE : 0);
    f->unget = -1;
    if (mode[0] == 'a') {
        f->offset = sys_size(f->fd);
        sys_seek(f->fd, f->offset);
    }
    return f;
}
FILE *freopen(const char *name, const char *mode, FILE *f)
{
    FILE *g;
    fclose(f);
    g = fopen(name, mode);
    return g;
}
int fclose(FILE *f)
{
    int r;
    init_io();
    if (!f || !(f->flags & F_OPEN))
        return EOF;
    r = flush_buffer(f);
    if (!(f->flags & F_CONSOLE))
        sys_close(f->fd);
    if (f->flags & F_OWNBUF)
        free(f->buf);
    if (f >= files && f < files + FOPEN_MAX)
        memset(f, 0, sizeof(*f));
    return r;
}
static int fill(FILE *f)
{
    int n;
    if (flush_buffer(f))
        return 0;
    if (!give_buffer(f))
        return 0;
    if (f->flags & F_CONSOLE) {
        fflush(stdout);
        n = sys_readline(f->buf, f->bufsize - 1);
        if (n < 0)
            n = 0;
        else {
            f->buf[n++] = '\n';
        }
    } else
        n = sys_read(f->fd, f->buf, f->bufsize);
    f->pos = 0;
    f->len = 0;
    if (n <= 0) {
        f->flags |= n < 0 ? F_ERROR : F_EOF;
        return 0;
    }
    f->len = n;
    f->offset += n;
    return 1;
}
int fgetc(FILE *f)
{
    int c;
    init_io();
    if (f->unget >= 0) {
        c = f->unget;
        f->unget = -1;
        return c;
    }
    if (!(f->flags & F_READ))
        return EOF;
    if (f->pos >= f->len && !fill(f))
        return EOF;
    return (unsigned char)f->buf[f->pos++];
}
int ungetc(int c, FILE *f)
{
    if (c == EOF)
        return EOF;
    f->unget = c;
    f->flags &= ~F_EOF;
    return c;
}
int fputc(int c, FILE *f)
{
    init_io();
    if (!(f->flags & F_WRITE))
        return EOF;
    if (!f->buf && !give_buffer(f))
        return EOF;
    if (f->len >= f->bufsize && flush_buffer(f))
        return EOF;
    f->buf[f->len++] = c;
    if (f->len >= f->bufsize || ((f->flags & F_CONSOLE) && (c == '\n' || f == stderr)))
        if (flush_buffer(f))
            return EOF;
    return (unsigned char)c;
}
int getc(FILE *f) { return fgetc(f); }
int putc(int c, FILE *f) { return fputc(c, f); }
int getchar(void) { return fgetc(stdin); }
int putchar(int c) { return fputc(c, stdout); }
size_t fread(void *p, size_t size, size_t n, FILE *f)
{
    char *d = p;
    size_t total = size * n;
    size_t i;
    int c;
    if (!size)
        return 0;
    for (i = 0; i < total; i++) {
        c = fgetc(f);
        if (c == EOF)
            break;
        d[i] = c;
    }
    return i / size;
}
size_t fwrite(const void *p, size_t size, size_t n, FILE *f)
{
    const char *s = p;
    size_t total = size * n;
    size_t i;
    if (!size)
        return 0;
    for (i = 0; i < total; i++)
        if (fputc(s[i], f) == EOF)
            break;
    return i / size;
}
char *fgets(char *s, int n, FILE *f)
{
    int i = 0;
    int c;
    while (i < n - 1) {
        c = fgetc(f);
        if (c == EOF)
            break;
        s[i++] = c;
        if (c == '\n')
            break;
    }
    if (!i)
        return 0;
    s[i] = 0;
    return s;
}
int fputs(const char *s, FILE *f)
{
    for (; *s; s++)
        if (fputc(*s, f) == EOF)
            return EOF;
    return 0;
}
char *gets(char *s)
{
    int i = 0;
    int c;
    for (;;) {
        c = fgetc(stdin);
        if (c == EOF || c == '\n')
            break;
        s[i++] = c;
    }
    s[i] = 0;
    return i || c != EOF ? s : 0;
}
int puts(const char *s)
{
    fputs(s, stdout);
    return fputc('\n', stdout) == EOF ? EOF : 0;
}
long ftell(FILE *f)
{
    if (f->flags & F_WRITE)
        return f->offset + f->len;
    return f->offset - (f->len - f->pos) - (f->unget >= 0);
}
int fseek(FILE *f, long offset, int whence)
{
    long at;
    if (flush_buffer(f))
        return -1;
    if (whence == SEEK_CUR)
        at = ftell(f) + offset;
    else if (whence == SEEK_END)
        at = sys_size(f->fd) + offset;
    else
        at = offset;
    if (at < 0)
        return -1;
    f->pos = f->len = 0;
    f->unget = -1;
    f->flags &= ~F_EOF;
    f->offset = at;
    return sys_seek(f->fd, at) < 0 ? -1 : 0;
}
void rewind(FILE *f) { fseek(f, 0, SEEK_SET); f->flags &= ~F_ERROR; }
int feof(FILE *f) { return (f->flags & F_EOF) != 0; }
int ferror(FILE *f) { return (f->flags & F_ERROR) != 0; }
void clearerr(FILE *f) { f->flags &= ~(F_EOF | F_ERROR); }
void setbuf(FILE *f, char *buf) { }
int remove(const char *name) { return sys_unlink(name) < 0 ? -1 : 0; }
int unlink(const char *name) { return remove(name); }
int rename(const char *from, const char *to) { return sys_rename(from, to) < 0 ? -1 : 0; }
void perror(const char *s)
{
    if (s && *s) {
        fputs(s, stderr);
        fputs(": ", stderr);
    }
    fputs(strerror(errno), stderr);
    fputc('\n', stderr);
}
void _assert_fail(const char *expr, const char *file, int line)
{
    fprintf(stderr, "Assertion failed: %s, file %s, line %d\n", expr, file, line);
    abort();
}

/* ---- io.h: file handles used directly ---- */
/* flags: Borland's (fcntl.h) and also Linux's O_CREAT 0x40 / O_TRUNC 0x200, which the tools use */
#ifdef __GNUC__
int open(const char *path, int flags, ...)
{
    int mode = 0x180;
    if (flags & 0x40) { __builtin_va_list ap; __builtin_va_start(ap, flags); mode = __builtin_va_arg(ap, int); __builtin_va_end(ap); }
#else
int open(const char *path, int flags, int mode)
{
#endif
    int how;
    int h;
    int create = flags & (O_CREAT | 0x40);
    if ((flags & 3) == O_RDONLY && !create)
        how = SYS_READ;
    else if (flags & O_APPEND || flags & 0x400)
        how = SYS_APPEND;
    else if (create && (flags & O_TRUNC))
        how = SYS_WRITE;
    else if (create)
        how = sys_open(path, SYS_UPDATE) >= 0 ? SYS_UPDATE : SYS_WRITE;
    else
        how = SYS_UPDATE;
    h = sys_open(path, how);
    if (h < 0)
        errno = ENOENT;
    return h;
}
int creat(const char *path, int mode) { return sys_open(path, SYS_WRITE); }
int close(int fd) { return sys_close(fd); }
int read(int fd, void *buf, unsigned n)
{
    if (fd == sys_stdio(0)) {
        int r = sys_readline(buf, n > 1 ? n - 1 : 0);
        if (r < 0)
            return 0;
        ((char *)buf)[r++] = '\n';
        return r;
    }
    return sys_read(fd, buf, n);
}
int write(int fd, const void *buf, unsigned n) { return sys_write(fd, buf, n); }
long lseek(int fd, long offset, int whence)
{
    long at = whence == SEEK_END ? sys_size(fd) + offset : offset;
    if (whence == SEEK_CUR)
        at = tell(fd) + offset;
    return sys_seek(fd, at);
}
long tell(int fd) { return sys_seek(fd, -1); }
long filelength(int fd) { return sys_size(fd); }
int fileno(FILE *f) { return f ? f->fd : -1; }
int eof(int fd) { return tell(fd) >= sys_size(fd); }
int access(const char *path, int mode)
{
    int h = sys_open(path, SYS_READ);
    if (h < 0)
        return -1;
    sys_close(h);
    return 0;
}

/* ---- dos.h ---- */
void sleep(unsigned seconds) { sys_delay(seconds * 1000); }
void sound(unsigned frequency) { }
void nosound(void) { }

/* ---- time.h ---- */
time_t time(time_t *t)
{
    time_t now = sys_seconds();
    if (t)
        *t = now;
    return now;
}
clock_t clock(void) { return sys_ms(); }
double difftime(time_t a, time_t b) { return (double)(a - b); }
static struct tm broken;
struct tm *gmtime(const time_t *t)
{
    long days = *t / 86400;
    long rest = *t % 86400;
    int year = 1970;
    int month;
    static const int length[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int leap;
    int len;
    broken.tm_hour = rest / 3600;
    broken.tm_min = rest % 3600 / 60;
    broken.tm_sec = rest % 60;
    broken.tm_wday = (days + 4) % 7;
    for (;;) {
        leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
        if (days < 365 + leap)
            break;
        days -= 365 + leap;
        year++;
    }
    broken.tm_year = year - 1900;
    broken.tm_yday = days;
    for (month = 0; month < 12; month++) {
        len = length[month] + (month == 1 && leap);
        if (days < len)
            break;
        days -= len;
    }
    broken.tm_mon = month;
    broken.tm_mday = days + 1;
    broken.tm_isdst = 0;
    return &broken;
}
struct tm *localtime(const time_t *t) { return gmtime(t); }
char *asctime(const struct tm *t)
{
    static char text[32];
    static const char days[] = "SunMonTueWedThuFriSat";
    static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    sprintf(text, "%.3s %.3s %2d %02d:%02d:%02d %d\n", days + t->tm_wday * 3, months + t->tm_mon * 3, t->tm_mday,
            t->tm_hour, t->tm_min, t->tm_sec, t->tm_year + 1900);
    return text;
}
char *ctime(const time_t *t) { return asctime(localtime(t)); }
void getdate(struct date *d)
{
    time_t now = time(0);
    struct tm *t = gmtime(&now);
    d->da_year = t->tm_year + 1900;
    d->da_mon = t->tm_mon + 1;
    d->da_day = t->tm_mday;
}
void gettime(struct time *t)
{
    time_t now = time(0);
    struct tm *b = gmtime(&now);
    t->ti_hour = b->tm_hour;
    t->ti_min = b->tm_min;
    t->ti_sec = b->tm_sec;
    t->ti_hund = 0;
}

/* ---- dir.h ---- */
static struct sys_find searches[16];
static void fill_block(struct ffblk *b, struct sys_find *f)
{
    b->ff_attrib = f->attributes;
    b->ff_fsize = f->size;
    b->ff_ftime = b->ff_fdate = 0;
    strncpy(b->ff_name, f->name, 12);
    b->ff_name[12] = 0;
}
int findfirst(const char *pattern, struct ffblk *b, int attrib)
{
    int slot;
    struct sys_find *f;
    char directory[80];
    char *slash;
    for (slot = 0; slot < 16 && searches[slot].handle; slot++)
        ;
    if (slot == 16) {
        errno = EMFILE;
        return -1;
    }
    f = &searches[slot];
    memset(f, 0, sizeof(*f));
    if (sys_find_first(pattern, f) < 0)
        return -1;
    b->ff_handle = slot + 1;
    fill_block(b, f);
    return 0;
}
int findnext(struct ffblk *b)
{
    struct sys_find *f = &searches[b->ff_handle - 1];
    if (b->ff_handle < 1 || sys_find_next(f) < 0) {
        if (b->ff_handle >= 1) {
            sys_find_close(f);
            f->handle = 0;
        }
        return -1;
    }
    fill_block(b, f);
    return 0;
}
char *getcwd(char *buf, int n)
{
    if (!buf)
        buf = malloc(n > 0 ? n : 80);
    if (sys_getcwd(buf, n > 0 ? n : 80) < 0)
        return 0;
    return buf;
}
int chdir(const char *path) { return sys_chdir(path); }
int mkdir(const char *path) { return sys_mkdir(path); }
int rmdir(const char *path) { return sys_unlink(path); }
int getdisk(void) { return 2; }
int setdisk(int drive) { return 26; }
int fnsplit(const char *path, char *drive, char *dir, char *name, char *ext)
{
    const char *p = path;
    const char *slash = strrchr(path, '\\');
    const char *dot;
    const char *base;
    int n;
    if (drive)
        drive[0] = 0;
    if (dir)
        dir[0] = 0;
    if (name)
        name[0] = 0;
    if (ext)
        ext[0] = 0;
    if (p[0] && p[1] == ':') {
        if (drive) {
            drive[0] = p[0];
            drive[1] = ':';
            drive[2] = 0;
        }
        p += 2;
    }
    if (strrchr(p, '/') > slash)
        slash = strrchr(p, '/');
    base = slash && slash >= p ? slash + 1 : p;
    if (slash && slash >= p && dir) {
        n = base - p;
        strncpy(dir, p, n);
        dir[n] = 0;
    }
    dot = strrchr(base, '.');
    n = dot ? dot - base : strlen(base);
    if (name) {
        strncpy(name, base, n);
        name[n] = 0;
    }
    if (dot && ext)
        strcpy(ext, dot);
    return 0;
}
void fnmerge(char *path, const char *drive, const char *dir, const char *name, const char *ext)
{
    path[0] = 0;
    if (drive)
        strcat(path, drive);
    if (dir)
        strcat(path, dir);
    if (name)
        strcat(path, name);
    if (ext)
        strcat(path, ext);
}

/* ---- process.h ---- */
int spawnv(int mode, const char *path, char **argv)
{
    char line[200];
    int i;
    line[0] = 0;
    for (i = 0; argv[i]; i++) {
        if (i)
            strcat(line, " ");
        strncat(line, argv[i], 190 - strlen(line));
    }
    /* the kernel keeps 127 characters of a command line; a longer one would arrive cut in the middle of an argument */
    if (strlen(line) > 124) {
        errno = 7;       /* E2BIG: use a response file (@name) */
        return -1;
    }
    return sys_spawn(path, line, mode == P_WAIT);
}
int spawnl_args(const int *a)
{
    char *argv[16];
    int i;
    for (i = 0; i < 15 && a[2 + i]; i++)
        argv[i] = (char *)a[2 + i];
    argv[i] = 0;
    return spawnv(a[0], (const char *)a[1], argv);
}
int execl_args(const int *a) { return -1; }
int system(const char *command)
{
    char line[200];
    if (!command)
        return 1;
    sprintf(line, "cmd /c %s", command);
    return sys_spawn("C:\\Windows\\System32\\cmd.exe", line, 1);
}
typedef void (*sighandler_t)(int);
sighandler_t signal(int sig, sighandler_t handler) { return 0; }

/* every file is binary here; the text translation lives in the FILE layer */
int setmode(int fd, int mode) { return 0x8000; }
