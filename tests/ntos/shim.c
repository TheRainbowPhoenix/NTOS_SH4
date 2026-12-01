/* Runs an unmodified NTOS_SH4 test payload on Neptune.
 *
 * The payloads are main(api, argv, envp) with a table of kernel services.
 * This file builds that table from Neptune's native calls. What a test proves
 * on Neptune depends on which side implements the slot:
 *   - the kernel: virtual memory and protection, events, handle values,
 *     stale and wrong-type handle refusal, files, teardown at process exit;
 *   - this shim: NTOS's own policies (one open file, 16 events, no release of
 *     committed pages, pointer checks) and the whole tagged pool.
 * pooltest in particular mostly exercises the shim. */
#include <ntdll.h>

typedef unsigned int u32;
int NtosMain(const void *const *api, char **argv, char **envp);

#define CURRENT NtCurrentProcess()
#define WINDOW 0x08100000u
#define IN_WINDOW(p) ((u32)(p) >= 0x08000000u && (u32)(p) < 0x08400000u)
#define STATUS_NTOS_COMMITTED ((NTSTATUS)0xC00000E8)

static const void *table[54];

/* ---- memory ---- */
#define REGIONS 24
static struct { u32 base, pages; } region[REGIONS];

static MEMORY_BASIC_INFORMATION info_of(u32 a)
{
    MEMORY_BASIC_INFORMATION m;
    SIZE_T n;
    memset(&m, 0, sizeof(m));
    NtQueryVirtualMemory(CURRENT, (PVOID)a, 0, &m, sizeof(m), &n);
    return m;
}
static u32 page_rights(u32 a)                  /* 0 none, 1 read, 2 write */
{
    MEMORY_BASIC_INFORMATION m = info_of(a);
    if (m.State != MEM_COMMIT) return 0;
    if (m.Protect == PAGE_READWRITE) return 2;
    return m.Protect == PAGE_NOACCESS ? 0 : 1;
}
static int page_hint(u32 a)                    /* touch it, or say it is not there */
{
    if (!page_rights(a)) return -2;
    (void)*(volatile UCHAR *)a;
    return 0;
}
static u32 span_of(u32 base)                   /* pages in the allocation at base */
{
    u32 n = 0;
    for (;; n++) {
        MEMORY_BASIC_INFORMATION m = info_of(base + n * 4096);
        if (m.State == MEM_FREE || (u32)m.AllocationBase != base) return n;
    }
}
static u32 committed_in(u32 base, u32 pages)
{
    u32 n = 0;
    for (u32 i = 0; i < pages; i++)
        if (info_of(base + i * 4096).State == MEM_COMMIT) n++;
    return n;
}
static void remember(u32 base)
{
    for (u32 i = 0; i < REGIONS; i++)
        if (region[i].base == base) { region[i].pages = span_of(base); return; }
    for (u32 i = 0; i < REGIONS; i++)
        if (!region[i].base) { region[i].base = base; region[i].pages = span_of(base); return; }
}
static void forget(u32 base)
{
    for (u32 i = 0; i < REGIONS; i++)
        if (region[i].base == base) region[i].base = 0;
}
static u32 committed_pages(void)
{
    u32 n = 0;
    for (u32 i = 0; i < REGIONS; i++)
        if (region[i].base) n += committed_in(region[i].base, region[i].pages);
    return n;
}
/* release, NTOS style: refused while anything in the allocation is committed */
static u32 release(u32 base)
{
    if (committed_in(base, span_of(base))) return (u32)STATUS_NTOS_COMMITTED;
    PVOID b = (PVOID)base;
    SIZE_T size = 0;
    NTSTATUS st = NtFreeVirtualMemory(CURRENT, &b, &size, MEM_RELEASE);
    if (NT_SUCCESS(st)) forget(base);
    return (u32)st;
}
static u32 vm_reserve(u32 preferred, u32 pages)
{
    PVOID base = (PVOID)preferred;
    SIZE_T size = pages * 4096;
    if (!NT_SUCCESS(NtAllocateVirtualMemory(CURRENT, &base, 0, &size, MEM_RESERVE, PAGE_READWRITE))) return 0;
    remember((u32)base);
    return (u32)base;
}
static u32 vm_commit(u32 va, u32 pages, u32 rights)
{
    PVOID base = (PVOID)va;
    SIZE_T size = pages * 4096;
    return (u32)NtAllocateVirtualMemory(CURRENT, &base, 0, &size, MEM_COMMIT,
                                        rights == 1 ? PAGE_READONLY : PAGE_READWRITE);
}
static u32 vm_protect(u32 va, u32 pages, u32 rights)
{
    PVOID base = (PVOID)va;
    SIZE_T size = pages * 4096;
    ULONG old;
    return (u32)NtProtectVirtualMemory(CURRENT, &base, &size, rights == 1 ? PAGE_READONLY : PAGE_READWRITE, &old);
}
static u32 nt_alloc(u32 process, u32 *base, u32 zero, u32 *size, u32 type, u32 protect)
{
    UNREFERENCED(zero);
    if (process != 0xFFFFFFFFu || !IN_WINDOW(base) || !IN_WINDOW(size)) return (u32)STATUS_INVALID_PARAMETER;
    PVOID b = (PVOID)*base;
    SIZE_T s = *size;
    NTSTATUS st = NtAllocateVirtualMemory(CURRENT, &b, 0, &s, type, protect);
    if (NT_SUCCESS(st)) {
        *base = (u32)b;
        *size = (u32)s;
        if (type & MEM_RESERVE) remember((u32)b);
    }
    return (u32)st;
}
static u32 nt_protect(u32 process, u32 *base, u32 *size, u32 protect, u32 *old)
{
    if (process != 0xFFFFFFFFu || !IN_WINDOW(base) || !IN_WINDOW(size) || !IN_WINDOW(old))
        return (u32)STATUS_INVALID_PARAMETER;
    PVOID b = (PVOID)*base;
    SIZE_T s = *size;
    ULONG o = 0;
    NTSTATUS st = NtProtectVirtualMemory(CURRENT, &b, &s, protect, &o);
    if (NT_SUCCESS(st)) *base = (u32)b, *size = (u32)s, *old = o;
    return (u32)st;
}
static u32 nt_free(u32 process, u32 *base, u32 *size, u32 type)
{
    if (process != 0xFFFFFFFFu || !IN_WINDOW(base) || !IN_WINDOW(size)) return (u32)STATUS_INVALID_PARAMETER;
    if (type == MEM_RELEASE) {
        if (*size) return (u32)STATUS_INVALID_PARAMETER;
        u32 st = release(*base);
        if (!st) *base = 0;
        return st;
    }
    PVOID b = (PVOID)*base;
    SIZE_T s = *size;
    NTSTATUS st = NtFreeVirtualMemory(CURRENT, &b, &s, type);
    if (NT_SUCCESS(st)) *base = (u32)b, *size = (u32)s;
    return (u32)st;
}

/* ---- events and the one file: real handles ---- */
static u32 eventCount, fileCount;
static HANDLE theFile;

static int event_create(u32 manual, u32 initial)
{
    HANDLE h;
    if (eventCount == 16) return (int)STATUS_INSUFFICIENT_RESOURCES;
    NTSTATUS st = NtCreateEvent(&h, 0, 0, manual ? NotificationEvent : SynchronizationEvent, initial != 0);
    if (!NT_SUCCESS(st)) return (int)st;
    eventCount++;
    return (int)h;
}
static u32 event_set(u32 h) { return (u32)NtSetEvent((HANDLE)h, 0); }
static u32 event_reset(u32 h) { return (u32)NtResetEvent((HANDLE)h, 0); }
static u32 event_wait(u32 h, u32 timeout)
{
    LARGE_INTEGER zero;
    zero.QuadPart = 0;
    if (timeout) return (u32)STATUS_NOT_SUPPORTED;
    return (u32)NtWaitForSingleObject((HANDLE)h, FALSE, &zero);
}
static u32 event_close(u32 h)
{
    NTSTATUS st = NtClose((HANDLE)h);
    if (NT_SUCCESS(st) && eventCount) eventCount--;
    return (u32)st;
}
static u32 handle_count(void) { return eventCount + fileCount; }

/* "\fls0\NAME" is "\??\C:\Tests\NAME" here */
static int file_open(const char *path, u32 mode)
{
    if (mode != 1) return -1;
    if (fileCount) return -16;
    const char *leaf = path;
    for (const char *p = path; *p; p++)
        if (*p == '\\') leaf = p + 1;
    char full[96];
    WCHAR wide[96];
    rtl_snprintf(full, sizeof(full), "\\??\\C:\\Tests\\%s", leaf);
    rtl_ansi_to_wide(wide, ARRAYSIZE(wide), full);
    UNICODE_STRING name;
    OBJECT_ATTRIBUTES oa;
    IO_STATUS_BLOCK io;
    RtlInitUnicodeString(&name, wide);
    InitializeObjectAttributes(&oa, &name, OBJ_CASE_INSENSITIVE, 0, 0);
    HANDLE h;
    if (!NT_SUCCESS(NtCreateFile(&h, GENERIC_READ, &oa, &io, 0, 0, 0, FILE_OPEN, 0, 0, 0))) return -1;
    theFile = h;
    fileCount = 1;
    return (int)h;
}
static int file_read(int h, void *buffer, u32 n)
{
    IO_STATUS_BLOCK io;
    NTSTATUS st = NtReadFile((HANDLE)h, 0, 0, 0, &io, buffer, n, 0, 0);
    if (st == STATUS_END_OF_FILE) return 0;
    return NT_SUCCESS(st) ? (int)io.Information : -2;
}
static int file_close(int h)
{
    if (!fileCount || (HANDLE)h != theFile) return -2;
    if (!NT_SUCCESS(NtClose(theFile))) return -1;
    fileCount = 0;
    theFile = 0;
    return 0;
}
static int file_size(int h)
{
    FILE_STANDARD_INFORMATION s;
    IO_STATUS_BLOCK io;
    if (!NT_SUCCESS(NtQueryInformationFile((HANDLE)h, &io, &s, sizeof(s), FileStandardInformation))) return -2;
    return (int)s.EndOfFile;
}
static int file_seek(int h, int offset, u32 whence)
{
    ULONG at = (ULONG)offset;
    IO_STATUS_BLOCK io;
    if (whence) return -1;
    return NT_SUCCESS(NtSetInformationFile((HANDLE)h, &io, &at, sizeof(at), FilePositionInformation)) ? offset : -2;
}

/* ---- tagged pool: shim only ---- */
#define BLOCKS 128
static struct { u32 base, bytes, tag; } block[BLOCKS];
static u32 poolLive, poolPeak;

static void *pool_alloc(u32 bytes, u32 tag)
{
    if (!bytes || bytes > 512u * 1024 || poolLive + bytes > 512u * 1024) return 0;
    for (u32 i = 0; i < BLOCKS; i++) {
        if (block[i].base) continue;
        PVOID base = 0;
        SIZE_T size = bytes;
        if (!NT_SUCCESS(NtAllocateVirtualMemory(CURRENT, &base, 0, &size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)))
            return 0;
        block[i].base = (u32)base;
        block[i].bytes = bytes;
        block[i].tag = tag;
        poolLive += bytes;
        if (poolLive > poolPeak) poolPeak = poolLive;
        return base;
    }
    return 0;
}
static u32 pool_free(void *p, u32 tag)
{
    for (u32 i = 0; p && i < BLOCKS; i++) {
        if (block[i].base != (u32)p) continue;
        if (block[i].tag != tag) break;
        PVOID base = p;
        SIZE_T size = 0;
        NtFreeVirtualMemory(CURRENT, &base, &size, MEM_RELEASE);
        poolLive -= block[i].bytes;
        block[i].base = 0;
        return 0;
    }
    return (u32)STATUS_INVALID_PARAMETER;
}
static u32 pool_peak(void) { return poolPeak; }
static u32 pool_live(void) { return poolLive; }

/* ---- serial hand-off: NTTEST.EXE starts the named program after we exit ---- */
static int launched;
static int launch(const char *path)
{
    UNICODE_STRING name, value;
    OBJECT_ATTRIBUTES oa;
    HANDLE key;
    if (launched) return -1;
    RtlInitUnicodeString(&name, L"\\Registry\\Machine\\System\\Control\\NtosLaunch");
    InitializeObjectAttributes(&oa, &name, 0, 0, 0);
    if (!NT_SUCCESS(NtCreateKey(&key, 0, &oa, 0, 0, 0, 0))) return -1;
    RtlInitUnicodeString(&value, L"Next");
    NTSTATUS st = NtSetValueKey(key, &value, 0, REG_SZ, (PVOID)path, (ULONG)strlen(path) + 1);
    NtClose(key);
    if (!NT_SUCCESS(st)) return -1;
    launched = 1;
    return 1;
}

void NtProcessStartup(PEB_LITE *Peb)
{
    UNREFERENCED(Peb);
    PVOID base = (PVOID)WINDOW;
    SIZE_T size = 4096;
    if (!NT_SUCCESS(NtAllocateVirtualMemory(CURRENT, &base, 0, &size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)))
        NtTerminateProcess(CURRENT, STATUS_CONFLICTING_ADDRESSES);
    table[11] = (const void *)file_open;
    table[12] = (const void *)file_read;
    table[14] = (const void *)file_close;
    table[17] = (const void *)file_size;
    table[18] = (const void *)file_seek;
    table[23] = (const void *)page_hint;
    table[27] = (const void *)launch;
    table[28] = (const void *)event_create;
    table[29] = (const void *)event_set;
    table[30] = (const void *)event_reset;
    table[31] = (const void *)event_wait;
    table[32] = (const void *)event_close;
    table[33] = (const void *)pool_alloc;
    table[34] = (const void *)pool_free;
    table[35] = (const void *)pool_peak;
    table[36] = (const void *)pool_live;
    table[37] = (const void *)handle_count;
    table[38] = (const void *)page_rights;
    table[41] = (const void *)vm_reserve;
    table[42] = (const void *)vm_commit;
    table[43] = (const void *)vm_protect;
    table[44] = (const void *)page_rights;
    table[45] = (const void *)release;
    table[46] = (const void *)committed_pages;
    table[51] = (const void *)nt_alloc;
    table[52] = (const void *)nt_protect;
    table[53] = (const void *)nt_free;
    volatile u32 *window = (volatile u32 *)WINDOW;
    window[0] = (u32)table;
    window[1] = 0x4E415049u;                    /* "NAPI" */
    window[2] = 1;
    window[3] = ARRAYSIZE(table);
    int result = NtosMain(table, 0, 0);
    NtTerminateProcess(CURRENT, (NTSTATUS)result);
}
