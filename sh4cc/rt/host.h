/* The few system calls the tools need: from libc on the PC, from the runtime on SH4. */
#ifndef SH4CC_HOST_H
#define SH4CC_HOST_H
#ifndef __SH4CC__
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
#define OUTPUT_FLAGS (O_WRONLY | O_CREAT | O_TRUNC)
#else
#define OUTPUT_FLAGS 577
int unlink(char *path);
int open(char *path, int flags, int mode);
int read(int fd, char *buffer, int count);
int write(int fd, char *buffer, int count);
int close(int fd);
void exit(int status);
#endif
#endif
