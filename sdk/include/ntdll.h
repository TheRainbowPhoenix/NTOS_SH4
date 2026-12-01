/* What programs get from ntdll.dll beyond the system calls. */
#pragma once
#include "ntapi.h"
#include "neptuneio.h"
#include "rtl.h"

/* Creates a process with its first thread suspended (NtResumeThread). */
NTSTATUS RtlCreateUserProcess(PCWSTR ImagePath, PCWSTR CommandLine, PCWSTR CurrentDirectory,
                              RTL_USER_PROCESS_INFORMATION *Information);
NTSTATUS RtlCreateProcessParametersEx(RTL_USER_PROCESS_PARAMETERS **Parameters, PUNICODE_STRING ImagePathName,
                                      PUNICODE_STRING DllPath, PUNICODE_STRING CurrentDirectory,
                                      PUNICODE_STRING CommandLine, PVOID Environment, PUNICODE_STRING WindowTitle,
                                      PUNICODE_STRING DesktopInfo, PUNICODE_STRING ShellInfo,
                                      PUNICODE_STRING RuntimeData, ULONG Flags);
NTSTATUS RtlDestroyProcessParameters(RTL_USER_PROCESS_PARAMETERS *Parameters);

/* heaps */
#define HEAP_ZERO_MEMORY 0x00000008u
PVOID RtlCreateHeap(ULONG Flags, PVOID Base, SIZE_T Reserve, SIZE_T Commit, PVOID Lock, PVOID Parameters);
PVOID RtlAllocateHeap(PVOID Heap, ULONG Flags, SIZE_T Size);
BOOLEAN RtlFreeHeap(PVOID Heap, ULONG Flags, PVOID Memory);
PVOID RtlDestroyHeap(PVOID Heap);

/* counted strings and memory */
typedef struct _STRING { USHORT Length, MaximumLength; char *Buffer; } ANSI_STRING, *PANSI_STRING;
void RtlInitAnsiString(PANSI_STRING s, const char *text);
NTSTATUS RtlAnsiStringToUnicodeString(PUNICODE_STRING to, const ANSI_STRING *from, BOOLEAN allocate);
NTSTATUS RtlUnicodeStringToAnsiString(PANSI_STRING to, const UNICODE_STRING *from, BOOLEAN allocate);
void RtlFreeAnsiString(PANSI_STRING s);
void RtlFreeUnicodeString(PUNICODE_STRING s);
void RtlMoveMemory(void *d, const void *s, SIZE_T n);
void RtlCopyMemory(void *d, const void *s, SIZE_T n);
void RtlZeroMemory(void *d, SIZE_T n);

/* loader */
NTSTATUS LdrLoadDll(PCWSTR SearchPath, PULONG Characteristics, PUNICODE_STRING Name, PVOID *Handle);
NTSTATUS LdrGetProcedureAddress(PVOID Base, const ANSI_STRING *Name, ULONG Ordinal, PVOID *Address);
NTSTATUS LdrUnloadDll(PVOID Base);

/* every program's entry point */
void NtProcessStartup(PEB_LITE *Peb);
