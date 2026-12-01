/* The few Casio OS routines the ClassPad loader calls. */
#pragma once
#include <ddk.h>

typedef struct { ULONG length; USHORT type, attributes; ULONG size; UCHAR reserved[8]; } CASIO_FIND;

typedef struct {
    void *(*Mem_Malloc)(unsigned n);
    void (*Mem_Free)(void *p);
    void (*LCD_Refresh)(void);
    void (*LCD_ClearScreen)(void);
    void (*Debug_Printf)(unsigned x, unsigned y, int invert, int zero, const char *fmt, ...);
    int (*File_Open)(const char *path, int flags);          /* 1 read, 2 write, 4 create */
    int (*File_Close)(int fd);
    int (*File_Fstat)(int fd, void *stat);                  /* size at word 1 */
    int (*File_Lseek)(int fd, int offset, int whence);
    int (*File_Read)(int fd, void *buffer, int n);
    int (*File_Write)(int fd, const void *buffer, int n);
    int (*File_Remove)(const char *path);
    int (*File_Mkdir)(const char *path);
    int (*File_FindFirst)(const USHORT *pattern, int *handle, USHORT *name, CASIO_FIND *info);
    int (*File_FindNext)(int handle, USHORT *name, CASIO_FIND *info);
    int (*File_FindClose)(int handle);
} CASIO_OS;

extern CASIO_OS os;
/* 1 if every routine was resolved for the OS that is actually running. */
int OsInitialize(char **envp);
