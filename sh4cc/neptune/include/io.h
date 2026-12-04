#ifndef _IO_H
#define _IO_H
int open(const char *path, int flags, ...);
int creat(const char *path, int mode);
int close(int fd);
int read(int fd, void *buf, unsigned n);
int write(int fd, const void *buf, unsigned n);
long lseek(int fd, long offset, int whence);
long filelength(int fd);
long tell(int fd);
int eof(int fd);
int access(const char *path, int mode);
int unlink(const char *path);
int setmode(int fd, int mode);
#endif
