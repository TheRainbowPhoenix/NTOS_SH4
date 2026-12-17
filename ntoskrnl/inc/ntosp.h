/* ntoskrnl private declarations. One header keeps the prototype readable;
 * split per subsystem (ke.h, mm.h, ...) as each grows. */
#pragma once
#include <ddk.h>
#include <loader.h>
#include <peload.h>

#define POOL_TAG(a,b,c,d) ((ULONG)(a)<<24|(b)<<16|(c)<<8|(d))

/* ---- Mm ---- */
void MmInitSystem(ULONG_PTR base, ULONG_PTR top);
int MmAddMemoryRange(ULONG_PTR base, ULONG_PTR top);
void LdrForgetBootImage(void);
void *MmAllocatePages(ULONG pages);            /* contiguous, zeroed */
void MmFreePages(void *p, ULONG pages);
void MmQueryStatistics(ULONG *total, ULONG *freePages);
void *MmAllocatePageColoured(ULONG colour);
struct _EPROCESS;
void *MmAllocateImage(struct _EPROCESS *p, ULONG pages, const UCHAR *map);
void MmProtectImageRange(void *base, ULONG length, ULONG protect);

/* ---- Ob ---- */
typedef struct _OBJECT_TYPE {
    const char *Name;
    void (*Delete)(void *body);
} OBJECT_TYPE;
#define OB_NAME_MAX 40
typedef struct _OBJECT_HEADER {
    const OBJECT_TYPE *Type;
    LONG References;
    ULONG Flags;                               /* OBJ_PERMANENT */
    ULONG HandleCount;
    char Name[OB_NAME_MAX];
    struct _OBJECT_HEADER *Parent;
    LIST_ENTRY Entry;                          /* in the parent directory */
    ULONG OwnerId, Mode;                       /* Se: reduced descriptor */
} OBJECT_HEADER;
typedef struct { LIST_ENTRY Children; } OBJECT_DIRECTORY;
typedef struct { char Target[128]; } OBJECT_SYMLINK;
#define OB_HEADER(body) ((OBJECT_HEADER *)(body) - 1)
#define OB_BODY(header) ((void *)((OBJECT_HEADER *)(header) + 1))

extern const OBJECT_TYPE ObDirectoryType, ObSymlinkType, IoDeviceType, IoFileType,
    ExEventType, PsProcessType, PsThreadType, MmSectionType, CmKeyType, AlpcPortType, SeTokenType;

void ObInitSystem(void);
NTSTATUS ObCreateObject(const OBJECT_TYPE *type, ULONG size, void **body);
NTSTATUS ObInsertObject(void *body, const char *path);   /* path = parent\name */
void ObReferenceObject(void *body);
void ObDereferenceObject(void *body);
/* Resolves links. Stops at a device and returns the rest of the path. */
NTSTATUS ObLookup(const char *path, void **body, char *rest, ULONG restCap, BOOLEAN followLast);
NTSTATUS ObInsertHandle(void *body, PHANDLE handle);     /* takes a reference */
NTSTATUS ObReferenceByHandle(HANDLE h, const OBJECT_TYPE *type, void **body);
NTSTATUS ObCloseHandle(HANDLE h);
void ObReleaseHandle(void *body);           /* a handle table slot was emptied */
NTSTATUS ObCapturePath(POBJECT_ATTRIBUTES oa, char *out, ULONG cap);

/* ---- Ke ---- */
typedef struct _DISPATCHER_HEADER { ULONG Signaled, Synchronization; LIST_ENTRY Waiters; } DISPATCHER_HEADER;
enum { THREAD_SUSPENDED, THREAD_READY, THREAD_RUNNING, THREAD_WAITING, THREAD_TERMINATED };
struct _EPROCESS;
typedef struct _KTHREAD {
    DISPATCHER_HEADER Header;                  /* first: threads are waitable */
    KCONTEXT Context;
    struct _EPROCESS *Process;
    LIST_ENTRY ReadyEntry;                     /* ready queue or reaper */
    LIST_ENTRY WaitEntry;                      /* a dispatcher's waiter list */
    LIST_ENTRY ProcessEntry;
    LIST_ENTRY AllEntry;
    ULONG State, WakeTick, TimedWait;
    NTSTATUS WaitStatus, ExitStatus;
    void *Stack, *StackAlloc;                  /* StackAlloc: Stack and the guard zone below it */
    ULONG StackPages;
    ULONG ThreadId;
} KTHREAD;

typedef struct _VAD { LIST_ENTRY Entry; void *Base; ULONG Pages, Protect; void *Section; } VAD;
#define PROCESS_HANDLES 64
typedef struct _EPROCESS {
    DISPATCHER_HEADER Header;                  /* signalled on exit */
    ULONG ProcessId, ParentId;
    char ImageName[32];
    void *Handles[PROCESS_HANDLES];
    ULONG HandleValues[PROCESS_HANDLES];   /* the cookie each slot was given */
    LIST_ENTRY Vads, Threads, AllEntry;
    ULONG UserId, IsAdmin;
    ULONG PrivatePages;
    PEB_LITE *Peb;
    NTSTATUS ExitStatus;
    BOOLEAN Exiting;
} EPROCESS;

extern KTHREAD *KiCurrentThread;
extern EPROCESS *PsInitialSystemProcess;
#define PsGetCurrentProcess() (KiCurrentThread->Process)

void KiInitScheduler(void);
int KiStackOverflow(ULONG sp);                 /* the interrupted thread's stack pointer is in its guard zone */
void KiReadyThread(KTHREAD *t);
void KiSchedule(void);                         /* interrupts must be off */
void KiIdleLoop(void);
void KiSignalObject(DISPATCHER_HEADER *h);
void KiUnwaitThread(KTHREAD *t, NTSTATUS status);
void KiInitializeDispatcher(DISPATCHER_HEADER *h, ULONG type, ULONG state);
KTHREAD *KiCreateThread(EPROCESS *p, void (*start)(void *, void *), void *a, void *b, ULONG stackPages);
void KiReapThreads(void);
void KiTerminateThread(KTHREAD *t, NTSTATUS status);
NTSTATUS KiSystemService(ULONG number, const ULONG_PTR *args);
int IoEnumerateDrivers(ULONG n, const char **name, ULONG_PTR *entry);
__attribute__((noreturn)) void KeBugCheck(ULONG code, ULONG_PTR p1, ULONG_PTR p2, ULONG_PTR p3);

/* ---- Ex, Io, Ps, Cm, Ldr ---- */
void ExInitSystem(void);
void IoInitSystem(const LOADER_PARAMETER_BLOCK *block);
NTSTATUS IoLoadDriver(const char *name, ULONG_PTR entry);
NTSTATUS IoReadWholeFile(const char *path, void **data, ULONG *size, ULONG *pages);
NTSTATUS IoOpenImage(const char *path, FILE_OBJECT **file, ULONG *size);
NTSTATUS IoReadImageAt(void *file, ULONG offset, void *dest, ULONG length);
void PsInitSystem(void);
NTSTATUS PsCreateProcess(const char *imagePath, const char *commandLine, const char *currentDir,
                         EPROCESS **process, KTHREAD **thread);
void PsTerminateProcess(EPROCESS *p, NTSTATUS status);
void PsStartReaper(void);
void CmInitSystem(const void *hive, ULONG size);
NTSTATUS CmReadString(const char *key, const char *value, char *out, ULONG cap);
void LdrInitSystem(const LOADER_PARAMETER_BLOCK *block);
ULONG_PTR LdrKernelExport(const char *name);
/* owner 0: untranslated memory (drivers, ntdll); else the pager window */
extern ULONG LdrStackReserve;
NTSTATUS LdrLoadImage(const char *path, struct _EPROCESS *owner, void **base, ULONG *pages, ULONG_PTR *entry);
ULONG_PTR LdrNtdllExport(const char *name);
int LdrIsNtdllAddress(ULONG_PTR address);
void LdrRecordModule(const char *name, ULONG_PTR base, ULONG size, BOOLEAN driver);
ULONG LdrQueryModules(SYSTEM_MODULE_ENTRY *out, ULONG max);
void *LdrFindBootFile(const char *path, ULONG *size);
