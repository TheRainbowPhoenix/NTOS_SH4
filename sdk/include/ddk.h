/* Neptune driver kit: what a .sys may import from ntoskrnl.exe.
 * Reduced from the WDM model: one IRP per request, no stack locations,
 * requests complete synchronously (a driver may block while serving one). */
#pragma once
#include "hostfs.h"
#include "ntapi.h"
#include "hal.h"
#include "rtl.h"

#define IRP_MJ_CREATE              0
#define IRP_MJ_CLOSE               2
#define IRP_MJ_READ                3
#define IRP_MJ_WRITE               4
#define IRP_MJ_QUERY_INFORMATION   5
#define IRP_MJ_SET_INFORMATION     6
#define IRP_MJ_DIRECTORY_CONTROL  12
#define IRP_MJ_DEVICE_CONTROL     14
#define IRP_MJ_MAXIMUM            15

struct _DRIVER_OBJECT;
typedef struct _DEVICE_OBJECT {
    struct _DRIVER_OBJECT *DriverObject;
    void *DeviceExtension;
} DEVICE_OBJECT, *PDEVICE_OBJECT;

typedef struct _FILE_OBJECT {
    PDEVICE_OBJECT DeviceObject;
    char Name[128];                 /* path below the device */
    void *FsContext;
    ULONG CurrentByteOffset;
    ULONG DirIndex;
    ULONG Options;
} FILE_OBJECT, *PFILE_OBJECT;

typedef struct _IRP {
    UCHAR MajorFunction;
    PFILE_OBJECT FileObject;
    PVOID Buffer, OutBuffer;
    ULONG Length, OutLength, ByteOffset;
    ULONG Code;                     /* IOCTL code or information class */
    ULONG Disposition;
    IO_STATUS_BLOCK IoStatus;
} IRP, *PIRP;

typedef NTSTATUS (*PDRIVER_DISPATCH)(PDEVICE_OBJECT, PIRP);
typedef struct _DRIVER_OBJECT {
    char Name[32];
    PDRIVER_DISPATCH MajorFunction[IRP_MJ_MAXIMUM];
} DRIVER_OBJECT, *PDRIVER_OBJECT;

typedef struct {
    ULONG Signaled, Synchronization;
    LIST_ENTRY Waiters;
} KEVENT, *PKEVENT;

#ifdef NEPTUNE_SIM
#define DRIVER_ENTRY(name) NTSTATUS name##_DriverEntry(PDRIVER_OBJECT Driver)
#else
#define DRIVER_ENTRY(name) NTSTATUS DriverEntry(PDRIVER_OBJECT Driver)
#endif

NTSTATUS IoCreateDevice(PDRIVER_OBJECT Driver, ULONG ExtensionSize, const char *Name, PDEVICE_OBJECT *Device);
NTSTATUS IoCreateSymbolicLink(const char *Link, const char *Target);
NTSTATUS IoCompleteRequest(PIRP Irp, NTSTATUS Status, ULONG_PTR Information);
void IoGetBootImage(const void **Base, ULONG *Size);
/* After ramfs converts all boot-file nodes to immutable storage backing. */
int IoReleaseBootImage(void);
const HOST_BRIDGE *IoGetHostBridge(void);      /* 0 on a bare boot */
void IoPostInput(ULONG Character);
void IoGrabInput(int On);                       /* the window system takes the input from the console */
int IoReadInputGrabbed(ULONG *Input);           /* its reader: never blocks */
ULONG IoReadInput(void);                       /* blocks */
/* 0 if nothing arrived within Ticks (~0u: forever) */
int IoReadInputTimeout(ULONG *Input, ULONG Ticks);
/* the on-screen keyboard registers a view so the console can hide it */
void IoRegisterKeyboardView(void (*Show)(int Visible));
void IoSetKeyboardVisible(int Visible);
int IoQueryKeyboardVisible(void);

void KeInitializeEvent(PKEVENT Event, ULONG Type, ULONG State);
void KeSetEvent(PKEVENT Event);
NTSTATUS KeWaitForSingleObject(PVOID Object, ULONG TimeoutTicks); /* ~0u: forever */
void KeRegisterTickCallback(void (*Callback)(void));
ULONG KeQueryTickCount(void);
#define PS_KILL_ALL 0xFFFFFFFEu                 /* Pid: end everything but smss (smss then starts a fresh shell) */
void PsRequestKill(ULONG Pid);                  /* end a process: Pid, or 0 for the youngest that is not smss/cmd */
ULONG PsCurrentProcessId(void);
ULONG PsDescendants(ULONG Pid, int Kill);       /* live processes below Pid; Kill: ask them to end */
ULONG PsGetParentProcessId(ULONG Pid);          /* ~0u: no such process */
void PsRegisterThreadExit(void (*Callback)(ULONG Tid));   /* called for each thread as it is terminated */
ULONG PsGetCurrentThreadId(void);              /* a unique value per thread */

PVOID ExAllocatePoolWithTag(ULONG Size, ULONG Tag);
void ExFreePool(PVOID p);
void DbgPrint(const char *Format, ...);

/* boot video: the text console and the shared 16-bit frame buffer */
void InbvDisplayString(const char *Text);
void InbvClear(void);
void InbvShowCursor(int On);
void InbvSetInverse(int On);
void InbvSetGraphics(int On);              /* 1: a graphics driver (win32k) owns the screen */
void InbvSetBackBuffer(void *Memory, int Rows);   /* 100-cell rows kept for scroll-back */
int InbvScrollBack(int Rows);            /* >0 older, <0 newer, 0 live; returns the offset */
USHORT *InbvFrameBuffer(void);
void InbvDrawText(int x, int y, const char *Text, USHORT Fg, USHORT Bg);
void InbvFillRect(int x, int y, int w, int h, USHORT Color);
void InbvFlush(int y0, int y1);
void InbvFlushRect(int x0, int y0, int x1, int y1);
void InbvSetBottomReserve(int Pixels);         /* keeps the console above a keyboard */
typedef struct { int Columns, Rows, CursorX, CursorY, Attribute, FontHeight, BottomReserve; } INBV_INFO;
void InbvGetInfo(INBV_INFO *Info);
int InbvSetFont(int Pixels);                   /* 8, 10 or 12 */
void InbvSetColor(int Attribute);              /* <0: the startup colours */
void InbvWriteCells(int X, int Y, int Width, int Height, const USHORT *Cells, int Stride);
void InbvSetCursor(int X, int Y, int Visible);

const HAL_BOARD *HalGetBoard(void);
void HalKeyScan(USHORT words[6]);
int HalTouchRead(int *x, int *y);
int HalDebugGetc(void);
void HalDebugPutc(char c);
int HalLinkPresent(void);
void HalLinkPutc(unsigned char c);
int HalLinkGetc(void);
