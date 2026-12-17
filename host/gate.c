/* The only code that is allowed to hold a host descriptor, and only for the
 * duration of one HostFsExecute call. Portable: tests/hostfs_test.c runs it
 * on a PC with injected failures. */
#include <hostfs.h>
#include <ntstatus.h>

static ULONG length_of(const char *s) { ULONG n = 0; while (s[n]) n++; return n; }
static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
static int ends_with(const char *s, const char *suffix)
{
    ULONG n = length_of(s), m = length_of(suffix);
    if (n < m) return 0;
    for (ULONG i = 0; i < m; i++)
        if (lower(s[n - m + i]) != lower(suffix[i])) return 0;
    return 1;
}
/* The add-in, its installer metadata and the boot image are never writable. */
static int protected_name(const char *path)
{
    static const char *suffix[] = { ".d01", ".htm", ".cji", ".hh3", "neptune.img", "tcpack.img" };
    for (ULONG i = 0; i < sizeof(suffix) / sizeof(suffix[0]); i++)
        if (ends_with(path, suffix[i])) return 1;
    return 0;
}
/* root + relative -> volume->path. No "..", no wildcards, no drive letters. */
static NTSTATUS build_path(HOST_VOLUME *v, const char *relative, const char *pattern)
{
    ULONG n = 0;
    for (const char *p = v->root; *p; p++) {
        if (n + 1 >= HOSTFS_PATH_CAP) return STATUS_OBJECT_NAME_INVALID;
        v->path[n++] = *p;
    }
    while (*relative == '\\') relative++;
    if (*relative) {
        if (n + 1 >= HOSTFS_PATH_CAP) return STATUS_OBJECT_NAME_INVALID;
        v->path[n++] = '\\';
    }
    ULONG start = n;
    for (const char *p = relative; *p; p++) {
        char c = *p;
        if ((UCHAR)c < 32 || c == '/' || c == ':' || c == '*' || c == '?' || c == '"') return STATUS_OBJECT_NAME_INVALID;
        if (c == '.' && p[1] == '.' && (n == start || v->path[n - 1] == '\\')) return STATUS_OBJECT_NAME_INVALID;
        if (c == '\\' && v->flat) return STATUS_OBJECT_PATH_NOT_FOUND;
        if (n + 1 >= HOSTFS_PATH_CAP) return STATUS_OBJECT_NAME_INVALID;
        v->path[n++] = c;
    }
    for (const char *p = pattern; p && *p; p++) {
        if (n + 1 >= HOSTFS_PATH_CAP) return STATUS_OBJECT_NAME_INVALID;
        v->path[n++] = *p;
    }
    v->path[n] = 0;
    return STATUS_SUCCESS;
}
static int open_file(HOST_VOLUME *v, int write)
{
    int fd = v->ops->open(v->path, write);
    if (fd >= 0) v->opens++;
    return fd;
}
/* Exactly one close per successful open, and never a retry. */
static NTSTATUS close_file(HOST_VOLUME *v, int fd)
{
    if (v->ops->close(fd) == 0) {
        v->closes++;
        return STATUS_SUCCESS;
    }
    v->poisoned = 1;
    return STATUS_DEVICE_DATA_ERROR;
}
/* A transfer utility may lowercase the flat EX-word filenames. Resolve
 * the actual spelling through the firmware directory before retrying an open.
 * Keep the open/close poisoning contract, including failed search closes. */
static NTSTATUS open_read(HOST_VOLUME *v, HOSTFS_REQUEST *r, int *fd);
static NTSTATUS do_read(HOST_VOLUME *v, HOSTFS_REQUEST *r)
{
    int fd;
    NTSTATUS opened = open_read(v, r, &fd);
    if (!NT_SUCCESS(opened)) return opened;
    NTSTATUS st = STATUS_SUCCESS;
    int size = v->ops->size(fd);
    if (size < 0) st = STATUS_DEVICE_DATA_ERROR;
    else {
        r->Size = (ULONG)size;
        ULONG want = r->Offset >= (ULONG)size ? 0 : (ULONG)size - r->Offset;
        if (want > r->Length) want = r->Length;
        if (want && v->ops->seek(fd, (int)r->Offset) < 0) st = STATUS_DEVICE_DATA_ERROR;
        while (NT_SUCCESS(st) && r->Transferred < want) {
            ULONG part = want - r->Transferred;
            if (part > HOSTFS_BOUNCE_CAP) part = HOSTFS_BOUNCE_CAP;
            int n = v->ops->read(fd, v->bounce, (int)part);
            if (n <= 0 || (ULONG)n > part) st = STATUS_DEVICE_DATA_ERROR;
            else {
                UCHAR *to = (UCHAR *)r->Buffer + r->Transferred;
                for (int i = 0; i < n; i++) to[i] = v->bounce[i];
                r->Transferred += (ULONG)n;
            }
        }
    }
    NTSTATUS closed = close_file(v, fd);
    return NT_SUCCESS(st) ? closed : st;
}
static NTSTATUS do_write(HOST_VOLUME *v, HOSTFS_REQUEST *r)
{
    int fd = open_file(v, 1);
    if (fd < 0) return STATUS_OBJECT_NAME_NOT_FOUND;
    NTSTATUS st = STATUS_SUCCESS;
    if (v->ops->seek(fd, (int)r->Offset) < 0) st = STATUS_DEVICE_DATA_ERROR;
    while (NT_SUCCESS(st) && r->Transferred < r->Length) {
        ULONG part = r->Length - r->Transferred;
        if (part > HOSTFS_BOUNCE_CAP) part = HOSTFS_BOUNCE_CAP;
        const UCHAR *from = (const UCHAR *)r->Buffer + r->Transferred;
        for (ULONG i = 0; i < part; i++) v->bounce[i] = from[i];
        int n = v->ops->write(fd, v->bounce, (int)part);
        /* a short write is reported, never blindly retried */
        if (n <= 0 || (ULONG)n > part) st = STATUS_DISK_FULL;
        else r->Transferred += (ULONG)n;
    }
    NTSTATUS closed = close_file(v, fd);
    return NT_SUCCESS(st) ? closed : st;
}
static void copy_name(char *to, const char *from)
{
    ULONG i = 0;
    while (from[i] && i + 1 < HOSTFS_NAME) to[i] = from[i], i++;
    to[i] = 0;
}
static int same(const char *a, const char *b)
{
    while (*a && lower(*a) == lower(*b)) a++, b++;
    return !*a && !*b;
}
/* Walks the folder of v->path. want >= 0: return that entry; leaf != 0: find
 * the entry of that name. The search handle is closed before returning. */
static NTSTATUS scan(HOST_VOLUME *v, HOSTFS_REQUEST *r, int want, const char *leaf)
{
    int handle = -1, index = 0, steps = 0;
    char name[HOSTFS_NAME];
    ULONG kind = 0, size = 0;
    if (v->ops->find_first(v->path, &handle, name, &kind, &size) != 0)
        return want >= 0 ? STATUS_NO_MORE_FILES : STATUS_OBJECT_NAME_NOT_FOUND;
    v->opens++;
    NTSTATUS st = want >= 0 ? STATUS_NO_MORE_FILES : STATUS_OBJECT_NAME_NOT_FOUND;
    do {
        if (same(name, ".") || same(name, "..")) continue;
        if (leaf ? same(name, leaf) : index++ == want) {
            copy_name(r->Name, name);
            r->Kind = kind;
            r->Size = size;
            st = STATUS_SUCCESS;
            break;
        }
    } while (++steps < 4096 && v->ops->find_next(handle, name, &kind, &size) == 0);
    if (v->ops->find_close(handle) != 0) {
        v->poisoned = 1;
        return STATUS_DEVICE_DATA_ERROR;
    }
    v->closes++;
    return st;
}
static NTSTATUS open_read(HOST_VOLUME *v, HOSTFS_REQUEST *r, int *fd)
{
    *fd = open_file(v, 0);
    if (*fd >= 0) return STATUS_SUCCESS;
    if (!v->flat) return STATUS_OBJECT_NAME_NOT_FOUND;
    const char *leaf = r->Path;
    while (*leaf == '\\') leaf++;
    NTSTATUS st = build_path(v, "", "\\*");
    if (NT_SUCCESS(st)) st = scan(v, r, -1, leaf);
    if (!NT_SUCCESS(st)) return st;
    if (r->Kind != HOSTFS_FILE) return STATUS_FILE_IS_A_DIRECTORY;
    st = build_path(v, r->Name, 0);
    if (!NT_SUCCESS(st)) return st;
    *fd = open_file(v, 0);
    return *fd < 0 ? STATUS_OBJECT_NAME_NOT_FOUND : STATUS_SUCCESS;
}
static NTSTATUS do_stat(HOST_VOLUME *v, HOSTFS_REQUEST *r)
{
    const char *relative = r->Path;
    while (*relative == '\\') relative++;
    if (!*relative) {
        r->Kind = HOSTFS_DIR;
        r->Size = 0;
        return STATUS_SUCCESS;
    }
    /* look the leaf up in its parent folder */
    const char *leaf = relative;
    for (const char *p = relative; *p; p++)
        if (*p == '\\') leaf = p + 1;
    char parent[HOSTFS_PATH_CAP];
    ULONG n = (ULONG)(leaf - relative);
    if (n >= sizeof(parent)) return STATUS_OBJECT_NAME_INVALID;
    for (ULONG i = 0; i < n; i++) parent[i] = relative[i];
    if (n) n--;                         /* drop the separator */
    parent[n] = 0;
    NTSTATUS st = build_path(v, parent, "\\*");
    if (NT_SUCCESS(st)) st = scan(v, r, -1, leaf);
    if (!NT_SUCCESS(st) || r->Kind != HOSTFS_FILE || r->Size) return st;
    /* Some listings carry no sizes (EX-word): ask an open file, then close it.
     * A file that cannot be opened keeps the size 0 of its listing. */
    st = build_path(v, v->flat ? r->Name : relative, 0);
    if (!NT_SUCCESS(st)) return st;
    int fd = open_file(v, 0);
    if (fd < 0) return STATUS_SUCCESS;
    int size = v->ops->size(fd);
    if (size > 0) r->Size = (ULONG)size;
    return close_file(v, fd);
}

NTSTATUS HostFsExecute(HOST_VOLUME *v, HOSTFS_REQUEST *r)
{
    r->Transferred = r->Size = r->Kind = 0;
    r->Name[0] = 0;
    if (v->poisoned) return STATUS_DEVICE_DATA_ERROR;
    if (!r->Path || (r->Length && !r->Buffer) || r->Offset > 0x7FFFFFFFu || r->Length > 0x200000u)
        return STATUS_INVALID_PARAMETER;
    NTSTATUS st = build_path(v, r->Path, 0);
    if (!NT_SUCCESS(st)) return st;
    int mutates = r->Op == HOSTOP_WRITE || r->Op == HOSTOP_CREATE || r->Op == HOSTOP_DELETE || r->Op == HOSTOP_MKDIR;
    if (mutates) {
        const char *relative = r->Path;
        while (*relative == '\\') relative++;
        if (!*relative || (v->flat && *relative == '.') || protected_name(relative)) return STATUS_ACCESS_DENIED;
    }
    switch (r->Op) {
    case HOSTOP_STAT:
        return do_stat(v, r);
    case HOSTOP_READ:
        return do_read(v, r);
    case HOSTOP_WRITE:
        return do_write(v, r);
    case HOSTOP_CREATE: {
        int rc = v->ops->create(v->path);
        if (rc == HOST_CREATE_UNCLOSED) {
            v->poisoned = 1;
            return STATUS_DEVICE_DATA_ERROR;
        }
        return rc == 0 ? STATUS_SUCCESS : STATUS_OBJECT_NAME_COLLISION;
    }
    case HOSTOP_DELETE:
        return v->ops->remove(v->path) == 0 ? STATUS_SUCCESS : STATUS_ACCESS_DENIED;
    case HOSTOP_MKDIR:
        if (v->flat) return STATUS_NOT_SUPPORTED;
        return v->ops->mkdir(v->path) == 0 ? STATUS_SUCCESS : STATUS_OBJECT_NAME_COLLISION;
    case HOSTOP_LIST:
        st = build_path(v, r->Path, "\\*");
        return NT_SUCCESS(st) ? scan(v, r, (int)r->Index, 0) : st;
    }
    return STATUS_INVALID_PARAMETER;
}
