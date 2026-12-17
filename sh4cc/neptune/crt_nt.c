/* Neptune: program entry, argc/argv, and the system layer of the C library (sys.h) over the
 * native system calls (stubs: nsys.c, made by gen_sys.py). No ntdll import is needed. */
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>
#include "sys.h"
#include "consys.h"

/* NT structures as the kernel lays them out (32-bit, big-endian) */
struct iosb { int status; int information; };
struct unicode { unsigned short length, maximum; unsigned short *buffer; };
struct attributes { int length; int root; struct unicode *name; int flags; int security, quality; };
struct peb { int pid, parent; unsigned short image[128], command[128], directory[128]; };
struct process_parameters { struct unicode *image, *command, *directory; };
struct dirinfo { int attributes, size, name_length; unsigned short name[64]; };
struct console_line { unsigned length, cursor, terminator; char text[128]; };

int NtClose();
int NtCreateFile();
int NtOpenFile();
int NtReadFile();
int NtWriteFile();
int NtQueryInformationFile();
int NtSetInformationFile();
int NtQueryDirectoryFile();
int NtDeviceIoControlFile();
int NtDelayExecution();
int NtTerminateProcess();
int NtAllocateVirtualMemory();
int NtCreateUserProcess();
int NtResumeThread();
int NtWaitForSingleObject();
int NtQueryInformationProcess();
int NtQuerySystemTime();
int NtQuerySystemInformation();
int main(int argc, char **argv);
void _stdio_init(void);

#define MAX_HANDLES 40
#define GENERIC_RW 0xC0000000
#define OBJ_CI 0x40
enum { FILE_SUPERSEDE_, FILE_OPEN_, FILE_CREATE_, FILE_OPEN_IF_, FILE_OVERWRITE_, FILE_OVERWRITE_IF_ };
#define DIRECTORY_FILE 1

static int handles[MAX_HANDLES];   /* NT handles; 0: free */
static int positions[MAX_HANDLES];
static char cwd[160] = "C:\\";
static int console_in, console_out;

static int ok(int status) { return status >= 0; }

/* ---- paths ---- */
static char upper(char c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
/* "name", "dir\name", "C:\dir\name", "..\x" -> "C:\a\b" (no trailing backslash except for the root) */
static void normalize(const char *path, char *out, int cap)
{
    char work[200];
    char drive = cwd[0];
    int n = 0;
    int i;
    int len = 0;
    int start;
    if (path[0] && path[1] == ':') {
        drive = upper(path[0]);
        path += 2;
    } else if ((path[0] == '\\' || path[0] == '/') && (path[1] | 32) == 't' && (path[2] | 32) == 'c' && (path[3] == '\\' || path[3] == '/' || !path[3]))
        drive = 'C';                   /* the toolchain (\TC\BIN, INCLUDE, LIB) lives on the system drive, whatever drive is current */
    if (path[0] == '\\' || path[0] == '/')
        work[0] = 0;
    else {
        strcpy(work, cwd + 2);
        if (drive != cwd[0])
            work[0] = 0;
    }
    n = strlen(work);
    if (n && work[n - 1] != '\\')
        work[n++] = '\\';
    for (i = 0; path[i] && n < 190; i++)
        work[n++] = path[i] == '/' ? '\\' : path[i];
    work[n] = 0;
    out[len++] = drive;
    out[len++] = ':';
    start = len;
    for (i = 0; work[i];) {
        int j;
        while (work[i] == '\\')
            i++;
        for (j = i; work[j] && work[j] != '\\'; j++)
            ;
        if (j == i)
            break;
        if (j - i == 1 && work[i] == '.')
            ;
        else if (j - i == 2 && work[i] == '.' && work[i + 1] == '.') {
            while (len > start && out[len - 1] != '\\')
                len--;
            if (len > start)
                len--;
        } else if (len + (j - i) + 2 < cap) {
            out[len++] = '\\';
            memcpy(out + len, work + i, j - i);
            len += j - i;
        }
        i = j;
    }
    if (len == start)
        out[len++] = '\\';
    out[len] = 0;
}
/* the object-manager name of a DOS-style path */
static void nt_name(const char *path, unsigned short *wide, struct unicode *name, struct attributes *oa)
{
    char full[200];
    char text[210];
    int n;
    normalize(path, full, sizeof(full));
    strcpy(text, "\\??\\");
    strcat(text, full);
    for (n = 0; text[n]; n++)
        wide[n] = (unsigned char)text[n];
    wide[n] = 0;
    name->length = n * 2;
    name->maximum = n * 2 + 2;
    name->buffer = wide;
    oa->length = sizeof(*oa);
    oa->root = 0;
    oa->name = name;
    oa->flags = OBJ_CI;
    oa->security = 0;
    oa->quality = 0;
}
static int open_nt(const char *path, int access, int disposition, int options)
{
    unsigned short wide[210];
    struct unicode name;
    struct attributes oa;
    struct iosb io;
    int h = 0;
    int st;
    nt_name(path, wide, &name, &oa);
    st = NtCreateFile(&h, access, &oa, &io, 0, 0, 0, disposition, options, 0, 0);
    return ok(st) ? h : 0;
}

/* ---- files ---- */
static int slot_for(int h)
{
    int i;
    for (i = 3; i < MAX_HANDLES; i++)
        if (!handles[i]) {
            handles[i] = h;
            positions[i] = 0;
            return i;
        }
    NtClose(h);
    return -1;
}
int sys_open(const char *path, int mode)
{
    int disposition = FILE_OPEN_;
    int h;
    if (mode == SYS_WRITE)
        disposition = FILE_OVERWRITE_IF_;
    else if (mode == SYS_APPEND)
        disposition = FILE_OPEN_IF_;
    else if (mode == SYS_CREATE_NEW)
        disposition = FILE_CREATE_;
    h = open_nt(path, GENERIC_RW, disposition, 0);
    if (!h)
        return -1;
    return slot_for(h);
}
static int native(int fd)
{
    if (fd == 0)
        return console_in;
    if (fd == 1 || fd == 2)
        return console_out;
    return fd >= 3 && fd < MAX_HANDLES ? handles[fd] : 0;
}
int sys_read(int fd, void *buffer, int count)
{
    struct iosb io;
    int st;
    int h = native(fd);
    if (!h)
        return -1;
    if (count > 4096)
        count = 4096;
    st = NtReadFile(h, 0, 0, 0, &io, buffer, count, 0, 0);
    if (!ok(st))
        return (unsigned)st == 0xC0000011u ? 0 : -1;
    if (fd >= 3)
        positions[fd] += io.information;
    return io.information;
}
int sys_write(int fd, const void *buffer, int count)
{
    struct iosb io;
    int done = 0;
    int n;
    int h = native(fd);
    if (!h)
        return -1;
    while (done < count) {
        n = count - done > 4096 ? 4096 : count - done;
        if (!ok(NtWriteFile(h, 0, 0, 0, &io, (char *)buffer + done, n, 0, 0)))
            return done ? done : -1;
        done += io.information ? io.information : n;
    }
    if (fd >= 3)
        positions[fd] += done;
    return done;
}
int sys_seek(int fd, int position)
{
    struct iosb io;
    int h = native(fd);
    if (!h || fd < 3)
        return -1;
    if (position < 0)
        return positions[fd];
    if (!ok(NtSetInformationFile(h, &io, &position, 4, 14)))
        return -1;
    positions[fd] = position;
    return position;
}
int sys_size(int fd)
{
    struct iosb io;
    int info[3];
    int h = native(fd);
    if (!h || !ok(NtQueryInformationFile(h, &io, info, 12, 5)))
        return -1;
    return info[1];
}
int sys_close(int fd)
{
    if (fd < 3 || fd >= MAX_HANDLES || !handles[fd])
        return -1;
    NtClose(handles[fd]);
    handles[fd] = 0;
    return 0;
}
int sys_unlink(const char *path)
{
    struct iosb io;
    char remove = 1;
    int h = open_nt(path, GENERIC_RW, FILE_OPEN_, 0);
    int st;
    if (!h)
        h = open_nt(path, GENERIC_RW, FILE_OPEN_, DIRECTORY_FILE);
    if (!h)
        return -1;
    st = NtSetInformationFile(h, &io, &remove, 1, 13);
    NtClose(h);
    return ok(st) ? 0 : -1;
}
int sys_mkdir(const char *path)
{
    int h = open_nt(path, GENERIC_RW, FILE_CREATE_, DIRECTORY_FILE);
    if (!h)
        return -1;
    NtClose(h);
    return 0;
}
int sys_rename(const char *from, const char *to)
{
    char block[512];
    int in = sys_open(from, SYS_READ);
    int out;
    int n;
    if (in < 0)
        return -1;
    out = sys_open(to, SYS_WRITE);
    if (out < 0) {
        sys_close(in);
        return -1;
    }
    while ((n = sys_read(in, block, sizeof(block))) > 0)
        sys_write(out, block, n);
    sys_close(in);
    sys_close(out);
    return sys_unlink(from);
}
int sys_getcwd(char *text, int capacity)
{
    if (strlen(cwd) >= capacity)
        return -1;
    strcpy(text, cwd);
    return 0;
}
int sys_chdir(const char *path)
{
    char full[200];
    int h;
    normalize(path, full, sizeof(full));
    h = open_nt(full, GENERIC_RW, FILE_OPEN_, DIRECTORY_FILE);
    if (!h)
        return -1;
    NtClose(h);
    strncpy(cwd, full, sizeof(cwd) - 1);
    return 0;
}

/* ---- directory searches: the pattern's last part may hold * and ? ---- */
static int wild(const char *p, const char *name)
{
    for (;; p++, name++) {
        if (*p == '*') {
            while (*p == '*')
                p++;
            if (!*p)
                return 1;
            for (; *name; name++)
                if (wild(p, name))
                    return 1;
            return wild(p, name);
        }
        if (!*name && p[0] == '.' && p[1] == '*' && !p[2])      /* DOS: "*.*" and "name.*" also match names without an extension */
            return 1;
        if (!*name || !*p)
            return *name == *p;
        if (*p != '?' && upper(*p) != upper(*name))
            return 0;
    }
}
static int next_entry(struct sys_find *f, int restart)
{
    struct iosb io;
    struct dirinfo d;
    int i;
    for (;;) {
        if (!ok(NtQueryDirectoryFile(f->handle, 0, 0, 0, &io, &d, sizeof(d), 1, 1, 0, restart)))
            return -1;
        restart = 0;
        for (i = 0; i < d.name_length / 2 && i < 63; i++)
            f->name[i] = d.name[i];
        f->name[i] = 0;
        f->attributes = d.attributes & 0x10 ? 0x10 : 0;
        f->size = d.size;
        if (wild(f->pattern, f->name))
            return 0;
    }
}
int sys_find_first(const char *pattern, struct sys_find *f)
{
    char full[200];
    char *slash;
    normalize(pattern, full, sizeof(full));
    slash = strrchr(full, '\\');
    strncpy(f->pattern, slash + 1, 63);
    f->pattern[63] = 0;
    if (slash == full + 2)
        slash++;
    *slash = 0;
    f->handle = open_nt(full, GENERIC_RW, FILE_OPEN_, DIRECTORY_FILE);
    if (!f->handle)
        return -1;
    if (next_entry(f, 1) < 0) {
        NtClose(f->handle);
        f->handle = 0;
        return -1;
    }
    return 0;
}
int sys_find_next(struct sys_find *f) { return f->handle ? next_entry(f, 0) : -1; }
void sys_find_close(struct sys_find *f)
{
    if (f->handle)
        NtClose(f->handle);
    f->handle = 0;
}

/* ---- "> file" and ">> file" on a command line: standard output (and error) go to the file, as in DOS.
 * The shell does not do it; every program does it for itself when it starts, so an IDE can run a program
 * with its output captured (prog > OUT.TXT). ---- */
static void redirect_output(char *line)
{
    char *p = line;
    int quote = 0;
    for (; *p; p++) {
        if (*p == '"')
            quote = !quote;
        else if (*p == '>' && !quote)
            break;
    }
    if (*p == '>') {
        char name[80];
        char *start = p;
        char *q = p + 1;
        int append = 0, n = 0, h;
        if (*q == '>') {
            append = 1;
            q++;
        }
        while (*q == ' ' || *q == '\t')
            q++;
        while (*q && *q != ' ' && *q != '\t' && n < 79)
            name[n++] = *q++;
        name[n] = 0;
        strcpy(start, q);                    /* the rest of the line stays */
        if (name[0]) {
            h = sys_open(name, append ? SYS_APPEND : SYS_WRITE);
            if (h >= 0) {
                console_out = handles[h];
                if (append) {
                    int info[3];
                    struct iosb io;
                    if (ok(NtQueryInformationFile(console_out, &io, info, 12, 5))) {
                        int end = info[1];
                        NtSetInformationFile(console_out, &io, &end, 4, 14);
                    }
                }
            }
        }
    }
}
/* ---- processes, memory, time ---- */
void sys_exit(int status)
{
    NtTerminateProcess(-1, status);
    for (;;)
        ;
}
void *sys_alloc(int bytes)
{
    int base = 0;
    int size = bytes;
    if (!ok(NtAllocateVirtualMemory(-1, &base, 0, &size, 0x3000, 4)))
        return 0;
    return (void *)base;
}
int sys_stdio(int which) { return which; }
int sys_readline(char *text, int capacity)
{
    struct console_line line;
    struct iosb io;
    int n;
    line.length = line.cursor = 0;
    for (;;) {
        if (!ok(NtDeviceIoControlFile(console_in, 0, 0, 0, &io, 0x00010002, &line, sizeof(line), &line, sizeof(line))))
            return -1;
        if (line.terminator != '\t')
            break;
    }
    n = line.length < capacity ? line.length : capacity;
    memcpy(text, line.text, n);
    return n;
}
int sys_ms(void)
{
    int info[2];
    int length;
    if (!ok(NtQuerySystemInformation(3, info, 8, &length)))
        return 0;
    return info[0];
}
void sys_delay(int milliseconds)
{
    int interval[2];
    interval[0] = milliseconds ? -1 : 0;
    interval[1] = 0 - milliseconds * 10000;
    NtDelayExecution(0, interval);
}
int sys_seconds(void)
{
    int time[2]; /* 100 ns units since 1601: high word first */
    unsigned bytes[8];
    unsigned rem = 0;
    unsigned q[8];
    unsigned result = 0;
    int i;
    if (!ok(NtQuerySystemTime(time)))
        return 0;
    for (i = 0; i < 4; i++) {
        bytes[i] = ((unsigned)time[0] >> (24 - 8 * i)) & 255;
        bytes[4 + i] = ((unsigned)time[1] >> (24 - 8 * i)) & 255;
    }
    for (i = 0; i < 8; i++) {
        rem = rem * 256 + bytes[i];
        q[i] = rem / 10000000u;
        rem %= 10000000u;
    }
    for (i = 4; i < 8; i++)
        result = result * 256 + q[i];
    return result - 11644473600u;
}
static void to_wide(const char *s, unsigned short *w, int cap)
{
    int n;
    for (n = 0; s[n] && n < cap - 1; n++)
        w[n] = (unsigned char)s[n];
    w[n] = 0;
}
int sys_spawn_status;          /* the NTSTATUS of the last failed sys_spawn (what a program that cannot start can tell the user) */
int sys_free_kib(void)         /* free physical memory in KiB, or -1 */
{
    int info[16];
    int length = 0;
    memset(info, 0, sizeof(info));
    if (!ok(NtQuerySystemInformation(0, info, sizeof(info), &length))) return -1;
    return (int)((unsigned)info[2] * (unsigned)info[0] / 1024u);      /* FreePages * PageSize */
}
static int spawn_retry;
static int spawn_missing(int status)
{
    /* A flat EX-word H: has no TC/BIN directories at all. */
    return (unsigned)status == 0xC0000034u || (unsigned)status == 0xC000003Au;
}
static int spawn_common(const char *path, const char *command_line, int *pprocess, int *pthread, int *ppid)
{
    static unsigned short image_text[200];
    static unsigned short command_text[200];
    static unsigned short dir_text[200];
    struct unicode image;
    struct unicode command;
    struct unicode directory;
    struct process_parameters parameters;
    char full[200];
    char text[210];
    normalize(path, full, sizeof(full));
    strcpy(text, "\\??\\");
    strcat(text, full);
    to_wide(text, image_text, 200);
    to_wide(command_line, command_text, 130);
    strcpy(text, "\\??\\");
    strcat(text, cwd);
    if (text[strlen(text) - 1] != '\\')
        strcat(text, "\\");
    to_wide(text, dir_text, 128);
    image.length = wcs_length(image_text) * 2;
    image.maximum = image.length + 2;
    image.buffer = image_text;
    command.length = wcs_length(command_text) * 2;
    command.maximum = command.length + 2;
    command.buffer = command_text;
    directory.length = wcs_length(dir_text) * 2;
    directory.maximum = directory.length + 2;
    directory.buffer = dir_text;
    parameters.image = &image;
    parameters.command = &command;
    parameters.directory = &directory;
    sys_spawn_status = NtCreateUserProcess(pprocess, pthread, &parameters, ppid);
    if (spawn_missing(sys_spawn_status) && !spawn_retry) {
        /* not found: look for the same file name on the host drive (H:\, H:\TC\BIN), where tools too big for the image live */
        static const char *const dirs[] = { "C:\\TC\\BIN\\", "H:\\", "H:\\TC\\BIN\\", "H:\\NEPTUNE\\", 0 };
        const char *base = full, *c;
        char alt[200];
        int i, original_status = sys_spawn_status;
        for (c = full; *c; c++)
            if (*c == '\\' || *c == ':')
                base = c + 1;
        spawn_retry = 1;
        if (full[1] == ':' && full[2] == '\\' && (full[0] | 32) != 'c') {      /* \TC\BIN\X.EXE asked from H:\...: the same path on the system drive */
            strcpy(alt, "C:");
            strcat(alt, full + 2);
            if (spawn_common(alt, command_line, pprocess, pthread, ppid)) {
                spawn_retry = 0;
                return 1;
            }
            if (!spawn_missing(sys_spawn_status)) { spawn_retry = 0; return 0; }
        }
        for (i = 0; dirs[i]; i++) {
            strcpy(alt, dirs[i]);
            strcat(alt, base);
            if (spawn_common(alt, command_line, pprocess, pthread, ppid)) {
                spawn_retry = 0;
                return 1;
            }
            /* Do not hide a real load error by trying a different executable. */
            if (!spawn_missing(sys_spawn_status)) { spawn_retry = 0; return 0; }
        }
        spawn_retry = 0;
        sys_spawn_status = original_status;
        return 0;
    }
    return ok(sys_spawn_status);
}
int sys_spawn(const char *path, const char *command_line, int wait)
{
    int process = 0, thread = 0, pid = 0, info[3], length;
    if (!spawn_common(path, command_line, &process, &thread, &pid))
        return -1;
    NtResumeThread(thread, 0);
    if (!wait) {
        NtClose(thread);
        NtClose(process);
        return pid;
    }
    NtWaitForSingleObject(process, 0, 0);
    info[0] = 0;
    NtQueryInformationProcess(process, 0, info, sizeof(info), &length);
    NtClose(thread);
    NtClose(process);
    return info[0];
}
/* a process that runs while the caller goes on: the handle comes back and stays open until sys_proc_close */
int sys_spawn_h(const char *path, const char *command_line)
{
    int process = 0, thread = 0, pid = 0;
    if (!spawn_common(path, command_line, &process, &thread, &pid))
        return -1;
    NtResumeThread(thread, 0);
    NtClose(thread);
    return process;
}
/* the exit code of a process started by sys_spawn_h; with wait == 0 and the process still running: -2000000 */
int sys_proc_exit(int handle, int wait)
{
    int info[3], length, st;
    int zero[2];
    zero[0] = 0; zero[1] = 0;
    st = NtWaitForSingleObject(handle, 0, wait ? 0 : zero);
    if (!wait && st != 0)
        return -2000000;
    info[0] = 0;
    NtQueryInformationProcess(handle, 0, info, sizeof(info), &length);
    return info[0];
}
void sys_proc_kill(int handle) { NtTerminateProcess(handle, 1); }
void sys_proc_close(int handle) { NtClose(handle); }
/* ---- the network driver (\??\NET): one ioctl per call, see NET_CALL in sdk/include/neptuneio.h ---- */
static int net_handle;
int sys_net_call(void *call, int size)
{
    unsigned short wide[16];
    struct unicode name;
    struct attributes oa;
    struct iosb io;
    const char *text = "\\??\\NET";
    int i;
    if (!net_handle) {
        for (i = 0; text[i]; i++)
            wide[i] = text[i];
        wide[i] = 0;
        name.length = i * 2;
        name.maximum = i * 2 + 2;
        name.buffer = wide;
        oa.length = sizeof(oa);
        oa.root = 0;
        oa.name = &name;
        oa.flags = OBJ_CI;
        oa.security = oa.quality = 0;
        if (!ok(NtOpenFile(&net_handle, GENERIC_RW, &oa, &io, 0, 0))) {
            net_handle = 0;
            return -1;
        }
    }
    return ok(NtDeviceIoControlFile(net_handle, 0, 0, 0, &io, 0x00070001, call, size, call, size)) ? 0 : -1;
}
int wcs_length(unsigned short *w)
{
    int n = 0;
    while (w[n])
        n++;
    return n;
}

/* ---- the console, for conio ---- */
int con_ioctl(int code, const void *in, int in_length, void *out, int out_length)
{
    struct iosb io;
    return NtDeviceIoControlFile(console_out, 0, 0, 0, &io, code, in, in_length, out, out_length);
}
void con_write(const char *s, int n) { sys_write(1, s, n); }
void con_sleep(int milliseconds) { sys_delay(milliseconds); }
void con_exit(int status) { exit(status); }

/* ---- entry ---- */
static char argument_text[2048];
static char *arguments[64];
static int argument_count;
static int argument_used;
static void add_argument(const char *text, int length)
{
    if (argument_count >= 63 || argument_used + length + 1 > sizeof(argument_text))
        return;
    memcpy(argument_text + argument_used, text, length);
    argument_text[argument_used + length] = 0;
    arguments[argument_count++] = argument_text + argument_used;
    argument_used += length + 1;
}
/* split text into arguments: spaces separate, "..." groups, @name reads more from a file */
static void split_arguments(const char *text, int depth)
{
    char word[260];
    int n;
    int quoted;
    for (;;) {
        while (*text == ' ' || *text == '\t' || *text == '\r' || *text == '\n')
            text++;
        if (!*text)
            return;
        n = 0;
        quoted = 0;
        while (*text && (quoted || !(*text == ' ' || *text == '\t' || *text == '\r' || *text == '\n'))) {
            if (*text == '"')
                quoted = !quoted;
            else if (n < 255)
                word[n++] = *text;
            text++;
        }
        word[n] = 0;
        if (word[0] == '@' && depth < 2 && argument_count > 0) {
            int fd = sys_open(word + 1, SYS_READ);
            if (fd >= 0) {
                static char file[1500];
                int got = sys_read(fd, file, sizeof(file) - 1);
                sys_close(fd);
                if (got > 0) {
                    file[got] = 0;
                    split_arguments(file, depth + 1);
                }
                continue;
            }
        }
        add_argument(word, n);
    }
}
void ntos_entry(struct peb *peb)
{
    char line[260];
    char folder[160];
    int i;
    struct attributes oa;
    struct unicode name;
    static unsigned short wide[16];
    struct iosb io;
    const char *in_name = "\\??\\CONIN$";
    const char *out_name = "\\??\\CONOUT$";
    for (i = 0; in_name[i]; i++)
        wide[i] = in_name[i];
    name.length = name.maximum = i * 2;
    name.buffer = wide;
    oa.length = sizeof(oa);
    oa.root = 0;
    oa.name = &name;
    oa.flags = OBJ_CI;
    oa.security = oa.quality = 0;
    NtOpenFile(&console_in, GENERIC_RW, &oa, &io, 0, 0);
    for (i = 0; out_name[i]; i++)
        wide[i] = out_name[i];
    name.length = name.maximum = i * 2;
    NtOpenFile(&console_out, GENERIC_RW, &oa, &io, 0, 0);
    for (i = 0; i < 159 && peb->directory[i]; i++)
        folder[i] = peb->directory[i];
    folder[i] = 0;
    {
        char *d = folder;
        if (d[0] == '\\' && d[1] == '?' && d[2] == '?' && d[3] == '\\')
            d += 4;
        if (d[0] && d[1] == ':') {
            strncpy(cwd, d, sizeof(cwd) - 1);
            i = strlen(cwd);
            if (i > 3 && cwd[i - 1] == '\\')
                cwd[i - 1] = 0;
        }
    }
    for (i = 0; i < 259 && peb->command[i]; i++)
        line[i] = peb->command[i];
    line[i] = 0;
    redirect_output(line);
    split_arguments(line, 0);
    if (!argument_count)
        add_argument("program", 7);
    arguments[argument_count] = 0;
    _stdio_init();
    exit(main(argument_count, arguments));
}
