/* LdrLoadDll: user-mode loading of a DLL whose only imports are ntdll's.
 * Every load is a private copy that the process owns; there is no module
 * list and no reference count yet, and no DllMain is called. */
#include <ntdll.h>
#include <peload.h>

static ULONG_PTR ntdll_base(void)
{
    SYSTEM_MODULE_ENTRY m[32];
    ULONG used = 0;
    if (!NT_SUCCESS(NtQuerySystemInformation(SystemModuleInformation, m, sizeof(m), &used))) return 0;
    for (ULONG i = 0; i < used / sizeof(m[0]); i++)
        if (!rtl_stricmp(m[i].Name, "ntdll.dll")) return m[i].Base;
    return 0;
}
static ULONG_PTR resolve(void *ctx, const char *module, const char *name)
{
    return rtl_stricmp(module, "ntdll.dll") ? 0 : pe_export(*(ULONG_PTR *)ctx, name);
}
static void release(void *base)
{
    SIZE_T size = 0;
    NtFreeVirtualMemory(NtCurrentProcess(), &base, &size, MEM_RELEASE);
}
static PVOID allocate(SIZE_T bytes)
{
    PVOID base = 0;
    SIZE_T size = bytes;
    return NT_SUCCESS(NtAllocateVirtualMemory(NtCurrentProcess(), &base, 0, &size,
                                              MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)) ? base : 0;
}
/* Name is an object path, e.g. \??\C:\Windows\System32\x.dll */
NTSTATUS LdrLoadDll(PCWSTR SearchPath, PULONG Characteristics, PUNICODE_STRING Name, PVOID *Handle)
{
    UNREFERENCED(SearchPath); UNREFERENCED(Characteristics);
    if (!Name || !Handle) return STATUS_INVALID_PARAMETER;
    OBJECT_ATTRIBUTES oa;
    IO_STATUS_BLOCK io;
    HANDLE file;
    InitializeObjectAttributes(&oa, Name, OBJ_CASE_INSENSITIVE, 0, 0);
    NTSTATUS st = NtOpenFile(&file, GENERIC_READ, &oa, &io, 0, 0);
    if (!NT_SUCCESS(st)) return st;
    FILE_STANDARD_INFORMATION info;
    st = NtQueryInformationFile(file, &io, &info, sizeof(info), FileStandardInformation);
    PVOID raw = 0, image = 0;
    if (NT_SUCCESS(st) && !(raw = allocate(info.EndOfFile ? info.EndOfFile : 1))) st = STATUS_NO_MEMORY;
    if (NT_SUCCESS(st)) st = NtReadFile(file, 0, 0, 0, &io, raw, info.EndOfFile, 0, 0);
    NtClose(file);
    if (NT_SUCCESS(st)) {
        ULONG need = pe_image_size(raw, info.EndOfFile);
        if (!need) st = STATUS_INVALID_IMAGE_FORMAT;
        else if (!(image = allocate(need))) st = STATUS_NO_MEMORY;
        else {
            ULONG_PTR ntdll = ntdll_base(), entry;
            st = pe_load(raw, info.EndOfFile, image, resolve, &ntdll, &entry);
            if (NT_SUCCESS(st)) NtFlushInstructionCache(NtCurrentProcess(), image, need);
        }
    }
    if (raw) release(raw);
    if (!NT_SUCCESS(st)) {
        if (image) release(image);
        return st;
    }
    *Handle = image;
    return STATUS_SUCCESS;
}
NTSTATUS LdrGetProcedureAddress(PVOID Base, const ANSI_STRING *Name, ULONG Ordinal, PVOID *Address)
{
    UNREFERENCED(Ordinal);                      /* by name only */
    if (!Base || !Name || !Name->Buffer || !Address) return STATUS_INVALID_PARAMETER;
    ULONG_PTR a = pe_export((ULONG_PTR)Base, Name->Buffer);
    *Address = (PVOID)a;
    return a ? STATUS_SUCCESS : STATUS_PROCEDURE_NOT_FOUND;
}
NTSTATUS LdrUnloadDll(PVOID Base)
{
    if (!Base) return STATUS_INVALID_PARAMETER;
    release(Base);
    return STATUS_SUCCESS;
}
