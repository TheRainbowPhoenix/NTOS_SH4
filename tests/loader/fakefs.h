/* A RAM stand-in for a host file system, with its open handles counted, used
 * to run the real hh3 and EX-word loader code under QEMU. */
#pragma once
#include <ddk.h>
void FakeAdd(const char *path, const void *data, ULONG size);
int FakeOpen(const char *path, int write);
int FakeClose(int fd);
int FakeSize(int fd);
int FakeSeek(int fd, int at);
int FakeRead(int fd, void *b, int n);
int FakeWrite(int fd, const void *b, int n);
int FakeCreate(const char *path);
int FakeRemove(const char *path);
int FakeFindFirst(const char *pattern, int *handle, const char **leaf, ULONG *size);
int FakeFindNext(int handle, const char **leaf, ULONG *size);
int FakeFindClose(int handle);
void FakeReport(void);          /* "N handles still open" on the serial port */
extern const UCHAR boot_image[], boot_image_end[];
