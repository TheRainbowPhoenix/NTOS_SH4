/* The system layer for the PC simulator (sh4sim): enough to test the portable parts of the library */
#include "sys.h"
__asm__ int sim_call_read(int fd, char *b, int n) { "        mov     #3,r3" "        trapa   #34" "        rts" "        nop" }
__asm__ int sim_call_write(int fd, char *b, int n) { "        mov     #4,r3" "        trapa   #34" "        rts" "        nop" }
__asm__ int sim_call_open(char *p, int f, int m) { "        mov     #5,r3" "        trapa   #34" "        rts" "        nop" }
__asm__ int sim_call_close(int fd) { "        mov     #6,r3" "        trapa   #34" "        rts" "        nop" }
__asm__ int sim_call_unlink(char *p) { "        mov     #7,r3" "        trapa   #34" "        rts" "        nop" }
__asm__ void sim_call_exit(int s) { "        mov     #1,r3" "        trapa   #34" }
int main(int argc, char **argv);
int crt_main(void)
{
    static char *argv[2] = { "test", 0 };
    int r;
    _stdio_init();
    r = main(1, argv);
    exit(r);
    return r;
}
int sys_open(const char *path, int mode) { return sim_call_open((char *)path, mode == SYS_READ ? 0 : 577, 0); }
int sys_read(int h, void *b, int n) { return sim_call_read(h, b, n); }
int sys_write(int h, const void *b, int n) { return sim_call_write(h, (char *)b, n); }
int sys_seek(int h, int p) { return -1; }
int sys_size(int h) { return 0; }
int sys_close(int h) { return sim_call_close(h); }
int sys_unlink(const char *p) { return sim_call_unlink((char *)p); }
int sys_mkdir(const char *p) { return -1; }
int sys_rename(const char *a, const char *b) { return -1; }
void sys_exit(int s) { sim_call_exit(s); }
static char arena[262144];
static int arena_used;
void *sys_alloc(int bytes)
{
    void *p;
    if (arena_used + bytes > sizeof(arena))
        return 0;
    p = arena + arena_used;
    arena_used += bytes;
    return p;
}
int sys_stdio(int which) { return which; }
int sys_readline(char *text, int capacity)
{
    int n = 0;
    char c;
    while (n < capacity && sim_call_read(0, &c, 1) == 1 && c != '\n')
        text[n++] = c;
    return n ? n : -1;
}
int sys_ms(void) { return 0; }
int sys_seconds(void) { return 0; }
void sys_delay(int ms) { }
int sys_getcwd(char *t, int c) { t[0] = 'C'; t[1] = ':'; t[2] = '\\'; t[3] = 0; return 0; }
int sys_chdir(const char *p) { return -1; }
int sys_spawn(const char *p, const char *l, int w) { return -1; }
int sys_find_first(const char *p, struct sys_find *f) { return -1; }
int sys_find_next(struct sys_find *f) { return -1; }
void sys_find_close(struct sys_find *f) { }
void _stdio_init(void);
