/* LOADER_PARAMETER_BLOCK: the one contract between a stage0 and ntoskrnl.
 * Also the tables the loader fills in about what it placed in memory. */
#pragma once
#include "ntdef.h"
#include "hostfs.h"

#define LOADER_MAGIC 0x4E505430u /* 'NPT0' */
#define LOADER_MAX_MODULES 24

enum {
    BOARD_QEMU_SH4EB = 1, /* development only */
    BOARD_SIM = 2,        /* host simulator */
    BOARD_CP400 = 10,
    BOARD_EXWORD_A8500 = 20,
    BOARD_EXWORD_D6600 = 21,
};

typedef struct {
    char Name[32];      /* "null.sys" */
    ULONG_PTR Base;
    ULONG Size;
    ULONG_PTR Entry;
} LOADER_MODULE;

typedef struct {
    ULONG Magic, Size;
    ULONG BoardId;
    ULONG_PTR FreeBase, FreeTop;     /* RAM the kernel may allocate */
    ULONG_PTR ImageBase;             /* boot RAM disk (NEPTUNE.IMG) */
    ULONG ImageSize;
    ULONG DebugBoot;                 /* print every step */
    const HOST_BRIDGE *Host;         /* 0: nothing to go back to */
    ULONG_PTR ExtraBase, ExtraTop;
    ULONG ReclaimImage;
    ULONG ModuleCount;
    LOADER_MODULE Modules[LOADER_MAX_MODULES]; /* kernel first, then boot drivers */
} LOADER_PARAMETER_BLOCK;

/* NEPTUNE.IMG: header, entry table, file data. All fields big-endian on
 * the target; tools/mkimage.py writes the host order for the simulator. */
#define NIMG_MAGIC 0x4E494D47u /* 'NIMG' */
typedef struct { ULONG Magic, Count; } NIMG_HEADER;
typedef struct { char Path[56]; ULONG Offset, Size; } NIMG_ENTRY;
