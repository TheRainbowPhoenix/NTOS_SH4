/* The operating-system layer under the C library: sys_nt.c (Neptune) and sys_sim.c (the PC
 * simulator, for testing the portable parts). Handles are small integers; -1 means failure. */
#ifndef NEPTUNE_SYS_H
#define NEPTUNE_SYS_H
enum { SYS_READ, SYS_WRITE, SYS_APPEND, SYS_UPDATE, SYS_CREATE_NEW };
int sys_open(const char *path, int mode);
int sys_read(int h, void *buffer, int count);       /* bytes read, 0 at the end, -1 on error */
int sys_write(int h, const void *buffer, int count);
int sys_seek(int h, int position);                  /* absolute; returns it. -1: only report the position */
int sys_size(int h);
int sys_close(int h);
int sys_unlink(const char *path);
int sys_mkdir(const char *path);
int sys_rename(const char *from, const char *to);
void sys_exit(int status);
void *sys_alloc(int bytes);                         /* a fresh zeroed region, 0 when out of memory */
int sys_stdio(int which);                           /* the handle for stdin, stdout, stderr */
int sys_readline(char *text, int capacity);         /* the console's edited line, -1 at the end */
int sys_ms(void);                                   /* milliseconds since the system started */
int sys_seconds(void);                              /* seconds since 1970 (0 when there is no clock) */
void sys_delay(int milliseconds);
int sys_getcwd(char *text, int capacity);           /* "C:\dir" */
int sys_chdir(const char *path);
int sys_spawn(const char *path, const char *command_line, int wait);   /* exit status, or -1 */
struct sys_find {
    int handle, attributes, size;
    char pattern[64], name[64];
};
int sys_find_first(const char *pattern, struct sys_find *f);
int sys_find_next(struct sys_find *f);
void sys_find_close(struct sys_find *f);
#endif
