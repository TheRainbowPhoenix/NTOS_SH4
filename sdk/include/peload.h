/* Minimal PE32 (SH4 big-endian) loading, shared by ntldr and the kernel. */
#pragma once
#include "ntdef.h"
#include "ntstatus.h"

typedef ULONG_PTR (*PE_RESOLVE)(void *ctx, const char *module, const char *name);
/* Read exactly length bytes at offset, or return an error. May block. */
typedef NTSTATUS (*PE_READ)(void *ctx, ULONG offset, void *dest, ULONG length);

ULONG pe_image_size(const void *file, ULONG length); /* 0 if not acceptable */
/* map: one bit per page of the image, set where the file has data (headers, sections); returns how many. 0: no PE or too big */
ULONG pe_image_live(const void *file, ULONG length, UCHAR *map, ULONG mapBytes);
int pe_section(const void *file, ULONG length, ULONG index, ULONG *rva, ULONG *size, int *writable);
ULONG_PTR pe_export(ULONG_PTR base, const char *name);
/* Copy sections to dest, relocate, bind imports. */
NTSTATUS pe_load(const void *file, ULONG length, void *dest, PE_RESOLVE resolve,
                 void *ctx, ULONG_PTR *entry);
NTSTATUS pe_load_live(const void *file, ULONG length, void *dest, PE_RESOLVE resolve, void *ctx, ULONG_PTR *entry,
                      const UCHAR *map);

/* Load with only a bounded header buffer; section bytes go straight to their
 * final addresses via the reader, without a temporary full-file allocation. */
NTSTATUS pe_load_stream(const void *header, ULONG headerLength, ULONG fileLength,
                        void *dest, PE_RESOLVE resolve, void *ctx, ULONG_PTR *entry,
                        const UCHAR *map, PE_READ read, void *readCtx);
