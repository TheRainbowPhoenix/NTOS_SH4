/* Shared by the two halves of the EX-word loader. The .d01 runs where the
 * firmware maps it (0x70000000 code, 0x74000000 data); stage1 runs from
 * physical-mapped RAM because Neptune replaces that mapping with its own. */
#pragma once
#include <ddk.h>

typedef struct {
    ULONG Board, ArenaStart, ArenaEnd;
    /* scratch in the add-in's own data area, for the firmware to read and
     * write; it is only touched while the firmware's mapping is in force */
    char *Path;                 /* HOSTFS_PATH_CAP bytes */
    UCHAR *Bounce;              /* HOSTFS_BOUNCE_CAP bytes */
    char *Name;                 /* EXWORD_NAME_CAP bytes */
    /* a progress line on the panel, drawn by the .d01 (firmware mapping only);
     * may be 0 */
    void (*Say)(int row, const char *text);
    ULONG StageBase;            /* 0: legacy stage1 at ArenaStart; otherwise explicit */
    ULONG ExtraBase, ExtraTop;   /* optional checked discontiguous RAM */
} EXWORD_ARGS;
#define EXWORD_NAME_CAP 512     /* findfirst may write this much */

/* stage1's entry; 0, or why Neptune could not start */
typedef const char *(*STAGE1)(const EXWORD_ARGS *args);
