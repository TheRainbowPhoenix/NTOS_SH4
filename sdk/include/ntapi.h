/* Neptune native API. Implemented by ntoskrnl, reached through ntdll stubs.
 * Signatures follow NT. Structures marked "reduced" carry fewer fields. */
#pragma once
#include "ntdef.h"
#include "ntstatus.h"

#define NtCurrentProcess() ((HANDLE)(ULONG_PTR)-1)
#define NtCurrentThread()  ((HANDLE)(ULONG_PTR)-2)

#define MEM_COMMIT   0x1000u
#define MEM_RESERVE  0x2000u
#define MEM_RELEASE  0x8000u
#define MEM_DECOMMIT 0x4000u
#define MEM_FREE     0x10000u
#define PAGE_NOACCESS     0x01u
#define PAGE_EXECUTE_READ 0x20u
#define PAGE_READONLY  0x02u
#define PAGE_READWRITE 0x04u

#define GENERIC_READ  0x80000000u
#define GENERIC_WRITE 0x40000000u
#define FILE_SUPERSEDE 0u
#define FILE_OPEN      1u
#define FILE_CREATE    2u
#define FILE_OPEN_IF   3u
#define FILE_OVERWRITE_IF 5u
#define FILE_DIRECTORY_FILE 0x1u
#define FILE_ATTRIBUTE_DIRECTORY 0x10u
#define FILE_ATTRIBUTE_NORMAL 0x80u

enum { FileDirectoryInformation = 1, FileStandardInformation = 5, FileDispositionInformation = 13, FilePositionInformation = 14,
       FileSecurityInformationNeptune = 0x1000 };
typedef struct {
    PVOID BaseAddress, AllocationBase;
    ULONG AllocationProtect;
    SIZE_T RegionSize;                    /* reduced: one page per query */
    ULONG State, Protect, Type;
} MEMORY_BASIC_INFORMATION;
NTSTATUS NtQueryVirtualMemory(HANDLE Process, PVOID Base, ULONG Class, PVOID Buffer, SIZE_T Length, PSIZE_T Result);
typedef struct { ULONG AllocationSize, EndOfFile, Attributes; } FILE_STANDARD_INFORMATION; /* reduced */
typedef struct { BOOLEAN DeleteFile; } FILE_DISPOSITION_INFORMATION;
typedef struct { ULONG CurrentByteOffset; } FILE_POSITION_INFORMATION;
typedef struct { ULONG FileAttributes, EndOfFile, FileNameLength; WCHAR FileName[64]; } FILE_DIRECTORY_INFORMATION; /* reduced, one entry per call */

enum { NotificationEvent = 0, SynchronizationEvent = 1 };
enum { ShutdownNoReboot = 0, ShutdownReboot = 1 };

enum { SystemBasicInformation = 0, SystemTimeOfDayInformation = 3, SystemProcessInformation = 5, SystemModuleInformation = 11 };
typedef struct { ULONG UptimeMilliseconds, HasRealTimeClock; } SYSTEM_TIMEOFDAY_LITE; /* reduced */
/* NtQuery/SetSecurityObject on a file: the rights denied to Everyone */
#define ACL_DENY_READ    1u
#define ACL_DENY_WRITE   2u
#define ACL_DENY_DELETE  4u
#define ACL_DENY_ALL     7u
typedef struct {
    ULONG PageSize, PhysicalPages, FreePages, PoolBytes, ProcessCount, TickCount;
    ULONG KernelPages;
    char BoardName[32];
} SYSTEM_BASIC_INFORMATION; /* reduced */
typedef struct { ULONG ProcessId, ParentId, ThreadCount, PrivatePages; char ImageName[32]; } SYSTEM_PROCESS_ENTRY;
typedef struct { ULONG Base, Size; char Name[32]; ULONG IsDriver; } SYSTEM_MODULE_ENTRY;

enum { ProcessBasicInformation = 0 };
typedef struct { NTSTATUS ExitStatus; ULONG UniqueProcessId, InheritedFromUniqueProcessId; } PROCESS_BASIC_INFORMATION; /* reduced */

enum { TokenUser = 1 };
typedef struct { ULONG UserId; ULONG IsAdmin; } TOKEN_USER_LITE; /* reduced: no SIDs yet */
typedef struct { ULONG OwnerId; ULONG Mode; } SECURITY_DESCRIPTOR_LITE; /* reduced */

enum { REG_SZ = 1, REG_BINARY = 3, REG_DWORD = 4 };
typedef struct { ULONG Type, DataLength; UCHAR Data[128]; } KEY_VALUE_INFO; /* reduced */

typedef struct { USHORT DataLength; USHORT Type; UCHAR Data[60]; } PORT_MESSAGE; /* reduced */

typedef struct { PUNICODE_STRING ImagePathName; PUNICODE_STRING CommandLine; PUNICODE_STRING CurrentDirectory; } RTL_USER_PROCESS_PARAMETERS;
typedef struct { HANDLE Process, Thread; ULONG ProcessId; } RTL_USER_PROCESS_INFORMATION;

/* What a new process receives as its argument. */
typedef struct _PEB_LITE {
    ULONG ProcessId, ParentProcessId;
    WCHAR ImagePath[128];
    WCHAR CommandLine[128];
    WCHAR CurrentDirectory[128];
} PEB_LITE;

/* One prototype per service. */
NTSTATUS NtClose(HANDLE Handle);
NTSTATUS NtDuplicateObject(HANDLE SourceProcess, HANDLE Source, HANDLE TargetProcess, PHANDLE Target, ACCESS_MASK Access, ULONG Attributes, ULONG Options);
NTSTATUS NtCreateDirectoryObject(PHANDLE Handle, ACCESS_MASK Access, POBJECT_ATTRIBUTES Oa);
NTSTATUS NtOpenDirectoryObject(PHANDLE Handle, ACCESS_MASK Access, POBJECT_ATTRIBUTES Oa);
NTSTATUS NtQueryDirectoryObject(HANDLE Handle, PVOID Buffer, ULONG Length, ULONG ReturnSingle, ULONG Restart, PULONG Context, PULONG ReturnLength);
NTSTATUS NtCreateSymbolicLinkObject(PHANDLE Handle, ACCESS_MASK Access, POBJECT_ATTRIBUTES Oa, PUNICODE_STRING Target);
NTSTATUS NtAllocateVirtualMemory(HANDLE Process, PVOID *Base, ULONG ZeroBits, PSIZE_T Size, ULONG Type, ULONG Protect);
NTSTATUS NtFreeVirtualMemory(HANDLE Process, PVOID *Base, PSIZE_T Size, ULONG FreeType);
NTSTATUS NtProtectVirtualMemory(HANDLE Process, PVOID *Base, PSIZE_T Size, ULONG NewProtect, PULONG OldProtect);
NTSTATUS NtCreateSection(PHANDLE Handle, ACCESS_MASK Access, POBJECT_ATTRIBUTES Oa, PLARGE_INTEGER MaximumSize, ULONG Protect, ULONG Attributes, HANDLE File);
NTSTATUS NtMapViewOfSection(HANDLE Section, HANDLE Process, PVOID *Base, ULONG ZeroBits, SIZE_T CommitSize, PLARGE_INTEGER Offset, PSIZE_T ViewSize, ULONG Inherit, ULONG AllocationType, ULONG Protect);
NTSTATUS NtUnmapViewOfSection(HANDLE Process, PVOID Base);
NTSTATUS NtCreatePagingFile(PUNICODE_STRING Name, PLARGE_INTEGER Min, PLARGE_INTEGER Max, ULONG Priority);
NTSTATUS NtCreateUserProcess(PHANDLE Process, PHANDLE Thread, const RTL_USER_PROCESS_PARAMETERS *Parameters, PULONG ProcessId);
NTSTATUS NtOpenProcess(PHANDLE Handle, ACCESS_MASK Access, POBJECT_ATTRIBUTES Oa, PULONG ProcessId);
NTSTATUS NtTerminateProcess(HANDLE Process, NTSTATUS ExitStatus);
NTSTATUS NtQueryInformationProcess(HANDLE Process, ULONG Class, PVOID Buffer, ULONG Length, PULONG ReturnLength);
NTSTATUS NtCreateThreadEx(PHANDLE Thread, ACCESS_MASK Access, POBJECT_ATTRIBUTES Oa, HANDLE Process, PVOID Start, PVOID Argument, ULONG Flags, SIZE_T ZeroBits, SIZE_T StackSize, SIZE_T MaxStackSize, PVOID AttributeList);
NTSTATUS NtResumeThread(HANDLE Thread, PULONG PreviousCount);
NTSTATUS NtTerminateThread(HANDLE Thread, NTSTATUS ExitStatus);
NTSTATUS NtCreateEvent(PHANDLE Handle, ACCESS_MASK Access, POBJECT_ATTRIBUTES Oa, ULONG Type, ULONG InitialState);
NTSTATUS NtSetEvent(HANDLE Event, PULONG Previous);
NTSTATUS NtResetEvent(HANDLE Event, PULONG Previous);
NTSTATUS NtWaitForSingleObject(HANDLE Handle, ULONG Alertable, PLARGE_INTEGER Timeout);
NTSTATUS NtDelayExecution(ULONG Alertable, PLARGE_INTEGER Interval);
NTSTATUS NtQuerySystemTime(PLARGE_INTEGER Time);
NTSTATUS NtCreateFile(PHANDLE Handle, ACCESS_MASK Access, POBJECT_ATTRIBUTES Oa, PIO_STATUS_BLOCK Iosb, PLARGE_INTEGER AllocationSize, ULONG FileAttributes, ULONG ShareAccess, ULONG Disposition, ULONG Options, PVOID Ea, ULONG EaLength);
NTSTATUS NtOpenFile(PHANDLE Handle, ACCESS_MASK Access, POBJECT_ATTRIBUTES Oa, PIO_STATUS_BLOCK Iosb, ULONG ShareAccess, ULONG Options);
NTSTATUS NtReadFile(HANDLE File, HANDLE Event, PVOID Apc, PVOID ApcContext, PIO_STATUS_BLOCK Iosb, PVOID Buffer, ULONG Length, PLARGE_INTEGER Offset, PULONG Key);
NTSTATUS NtWriteFile(HANDLE File, HANDLE Event, PVOID Apc, PVOID ApcContext, PIO_STATUS_BLOCK Iosb, PVOID Buffer, ULONG Length, PLARGE_INTEGER Offset, PULONG Key);
NTSTATUS NtQueryDirectoryFile(HANDLE File, HANDLE Event, PVOID Apc, PVOID ApcContext, PIO_STATUS_BLOCK Iosb, PVOID Buffer, ULONG Length, ULONG Class, ULONG ReturnSingle, PUNICODE_STRING Pattern, ULONG Restart);
NTSTATUS NtQueryInformationFile(HANDLE File, PIO_STATUS_BLOCK Iosb, PVOID Buffer, ULONG Length, ULONG Class);
NTSTATUS NtSetInformationFile(HANDLE File, PIO_STATUS_BLOCK Iosb, PVOID Buffer, ULONG Length, ULONG Class);
NTSTATUS NtDeviceIoControlFile(HANDLE File, HANDLE Event, PVOID Apc, PVOID ApcContext, PIO_STATUS_BLOCK Iosb, ULONG Code, PVOID In, ULONG InLength, PVOID Out, ULONG OutLength);
NTSTATUS NtLoadDriver(PUNICODE_STRING ServiceName);
NTSTATUS NtInitializeRegistry(ULONG Flag);
NTSTATUS NtCreateKey(PHANDLE Handle, ACCESS_MASK Access, POBJECT_ATTRIBUTES Oa, ULONG TitleIndex, PUNICODE_STRING Class, ULONG Options, PULONG Disposition);
NTSTATUS NtOpenKey(PHANDLE Handle, ACCESS_MASK Access, POBJECT_ATTRIBUTES Oa);
NTSTATUS NtSetValueKey(HANDLE Key, PUNICODE_STRING Name, ULONG TitleIndex, ULONG Type, PVOID Data, ULONG Size);
NTSTATUS NtQueryValueKey(HANDLE Key, PUNICODE_STRING Name, ULONG Class, PVOID Info, ULONG Length, PULONG ResultLength);
NTSTATUS NtAlpcCreatePort(PHANDLE Port, POBJECT_ATTRIBUTES Oa, PVOID Attributes);
NTSTATUS NtConnectPort(PHANDLE Port, PUNICODE_STRING Name, PVOID Qos, PVOID ClientView, PVOID ServerView, PULONG MaxMessage, PVOID Info, PULONG InfoLength);
NTSTATUS NtRequestPort(HANDLE Port, PORT_MESSAGE *Message);
NTSTATUS NtReplyWaitReceivePort(HANDLE Port, PVOID *Context, PORT_MESSAGE *Reply, PORT_MESSAGE *Receive);
NTSTATUS NtSetSecurityObject(HANDLE Handle, ULONG Information, SECURITY_DESCRIPTOR_LITE *Descriptor);
NTSTATUS NtQuerySecurityObject(HANDLE Handle, ULONG Information, SECURITY_DESCRIPTOR_LITE *Descriptor, ULONG Length, PULONG Needed);
NTSTATUS NtFlushInstructionCache(HANDLE Process, PVOID Base, SIZE_T Length);
NTSTATUS NtOpenProcessToken(HANDLE Process, ACCESS_MASK Access, PHANDLE Token);
NTSTATUS NtQueryInformationToken(HANDLE Token, ULONG Class, PVOID Buffer, ULONG Length, PULONG ReturnLength);
NTSTATUS NtDisplayString(PUNICODE_STRING String);
NTSTATUS NtQuerySystemInformation(ULONG Class, PVOID Buffer, ULONG Length, PULONG ReturnLength);
NTSTATUS NtShutdownSystem(ULONG Action);
