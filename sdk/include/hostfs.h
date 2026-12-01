/* Host file bridge: how Neptune reaches the storage of the system that
 * started it (EX-word firmware, ClassPad Casio OS) without owning the file
 * system.
 *
 * THE RULE: one request = open, transfer, close. No host file or search
 * handle ever survives a request, so Neptune code - including a crash, a
 * bugcheck or a power cut while the shell is idle - can never leave a Fugue
 * file open. If a close does not report success the bridge poisons itself and
 * refuses all further host I/O (a descriptor is never closed twice: it may
 * already belong to something else). Same contract as NTOS_SH4 fs_guard.hpp,
 * made stricter by never handing a descriptor out. */
#pragma once
#include "ntdef.h"

enum { HOST_NONE, HOST_TEST, HOST_HH3, HOST_EXWORD };
enum { HOSTOP_STAT, HOSTOP_READ, HOSTOP_WRITE, HOSTOP_CREATE, HOSTOP_DELETE, HOSTOP_LIST, HOSTOP_MKDIR };
#define HOSTFS_FILE 1u
#define HOSTFS_DIR  2u
#define HOSTFS_NAME 64

/* Path and Buffer must be untranslated (P1) addresses: Neptune's own page
 * table is not active while the host runs. */
typedef struct {
    ULONG Op;
    const char *Path;           /* below the Neptune folder, "\" separated */
    ULONG Offset, Length;
    void *Buffer;
    ULONG Index;                /* HOSTOP_LIST */
    ULONG Transferred, Size, Kind;
    char Name[HOSTFS_NAME];
} HOSTFS_REQUEST;

typedef struct {
    ULONG Kind;
    const char *Description;
    NTSTATUS (*Call)(HOSTFS_REQUEST *request);
    void (*Exit)(void);         /* restore the host and return to it; may be 0 */
} HOST_BRIDGE;

/* ---- stage0 side: what a host must provide ---- */
typedef struct {
    /* all return a negative host error on failure */
    int (*open)(const char *path, int write);
    int (*close)(int fd);                       /* only 0 proves success */
    int (*size)(int fd);
    int (*seek)(int fd, int offset);
    int (*read)(int fd, void *buffer, int length);
    int (*write)(int fd, const void *buffer, int length);
    int (*create)(const char *path);
    int (*remove)(const char *path);
    int (*mkdir)(const char *path);
    /* name is ASCII; kind is HOSTFS_FILE or HOSTFS_DIR */
    int (*find_first)(const char *pattern, int *handle, char *name, ULONG *kind, ULONG *size);
    int (*find_next)(int handle, char *name, ULONG *kind, ULONG *size);
    int (*find_close)(int handle);
} HOST_OPS;

typedef struct {
    const HOST_OPS *ops;
    const char *root;           /* "\\drv0\\NEPTU\\_CONTENT" or "\\fls0\\Neptune" (one backslash) */
    int flat;                   /* EX-word: no subfolders */
    char *path;                 /* scratch the host can read: PATH_CAP bytes */
    UCHAR *bounce;              /* scratch the host can use: BOUNCE_CAP bytes */
    int poisoned;
    ULONG opens, closes;        /* every successful open must be matched */
} HOST_VOLUME;
/* HOST_OPS.create returns 0, nonzero for failure, or this: the file was made
 * but could not be closed, which poisons the bridge like any failed close. */
#define HOST_CREATE_UNCLOSED 0x7F
#define HOSTFS_PATH_CAP   160
#define HOSTFS_BOUNCE_CAP 1024

NTSTATUS HostFsExecute(HOST_VOLUME *volume, HOSTFS_REQUEST *request);
