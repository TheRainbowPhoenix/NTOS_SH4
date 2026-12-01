/* Minimal PE32 (SH4 big-endian) loading, shared by ntldr and the kernel. */
#pragma once
#include "ntdef.h"
#include "ntstatus.h"

typedef ULONG_PTR (*PE_RESOLVE)(void *ctx, const char *module, const char *name);

ULONG pe_image_size(const void *file, ULONG length); /* 0 if not acceptable */
int pe_section(const void *file, ULONG length, ULONG index, ULONG *rva, ULONG *size, int *writable);
ULONG_PTR pe_export(ULONG_PTR base, const char *name);
/* Copy sections to dest, relocate, bind imports. */
NTSTATUS pe_load(const void *file, ULONG length, void *dest, PE_RESOLVE resolve,
                 void *ctx, ULONG_PTR *entry);
