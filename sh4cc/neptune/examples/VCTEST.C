/* VCTEST: tests the virtual console (what conhost.exe uses) without a window.
 *   vctest          is the host: it creates a console, runs "vctest child" in it, types a name, prints the screen
 *   vctest child    the program inside the console: prints, asks a question, answers, exits */
#include <stdio.h>
#include <string.h>
#include <process.h>
#include <dos.h>

int NtOpenFile();
int NtDeviceIoControlFile();
struct iosb { int status; int information; };
struct ustr { unsigned short length, maximum; unsigned short *buffer; };
struct oattr { int length; int root; struct ustr *name; int flags; int security, quality; };
struct view { unsigned version; int cols, rows, cx, cy, curvis, clients, changed; };

int con;
int ioctl(unsigned code, void *in, int inlen, void *out, int outlen)
{
    struct iosb io;
    return NtDeviceIoControlFile(con, 0, 0, 0, &io, code, in, inlen, out, outlen);
}
static unsigned short wide[16];
static unsigned short cells[40 * 10 + 20];
void dump(void)
{
    static unsigned last;
    struct view *v = (struct view *)cells;
    int r, c;
    char line[48];
    if (ioctl(0x1000C, &last, 4, cells, 40 * 10 * 2 + 32) < 0) { printf("get failed\n"); return; }
    if (!v->changed) return;
    last = v->version;
    printf("--- v%u cursor %d,%d clients %d\n", v->version, v->cx, v->cy, v->clients);
    for (r = 0; r < v->rows; r++) {
        for (c = 0; c < v->cols; c++) line[c] = (char)(cells[16 + r * v->cols + c] & 255);
        line[v->cols] = 0;
        for (c = v->cols - 1; c >= 0 && line[c] == ' '; c--) line[c] = 0;
        if (line[0]) printf("|%s\n", line);
    }
}
int main(int argc, char **argv)
{
    struct oattr oa;
    struct ustr name;
    struct iosb io;
    int size[2], i, k, pid;
    char *args[3], *name_s = "\\??\\CONOUT$";
    char buf[40];
    if (argc > 1 && !strcmp(argv[1], "child")) {
        printf("hello from the child\n");
        printf("name? ");
        fflush(stdout);
        gets(buf);
        printf("hi %s\n", buf);
        return 0;
    }
    for (i = 0; name_s[i]; i++) wide[i] = name_s[i];
    name.length = name.maximum = i * 2; name.buffer = wide;
    oa.length = sizeof oa; oa.root = 0; oa.name = &name; oa.flags = 0x40; oa.security = oa.quality = 0;
    if (NtOpenFile(&con, 0xC0000000, &oa, &io, 0, 0) < 0) { printf("cannot open the console\n"); return 1; }
    size[0] = 40; size[1] = 10;
    if (ioctl(0x1000A, size, 8, 0, 0) < 0) { printf("create failed\n"); return 1; }
    args[0] = "VCTEST.EXE"; args[1] = "child"; args[2] = 0;
    pid = spawnv(P_NOWAIT, "VCTEST.EXE", args);
    printf("child started: %d\n", pid);
    for (k = 0; k < 20; k++) { sleep(1); dump(); if (k == 3) { char *t = "bob\n"; int j; for (j = 0; t[j]; j++) { unsigned key = (unsigned)t[j]; ioctl(0x1000D, &key, 4, 0, 0); } } }
    ioctl(0x1000E, 0, 0, 0, 0);
    printf("closed\n");
    return 0;
}
