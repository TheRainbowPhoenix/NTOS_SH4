/* Counted strings and the memory routines under their Rtl names. Code page:
 * bytes widen to the same code point and back; others become '?'.
 * Allocating conversions use whole pages (there is no process heap yet). */
#include <ntdll.h>

void RtlInitAnsiString(PANSI_STRING s, const char *text)
{
    SIZE_T n = text ? strlen(text) : 0;
    if (n > 0xFFFE) n = 0xFFFE;
    s->Buffer = (char *)text;
    s->Length = (USHORT)n;
    s->MaximumLength = (USHORT)(text ? n + 1 : 0);
}
static void *allocate(SIZE_T bytes)
{
    PVOID base = 0;
    SIZE_T size = bytes;
    return NT_SUCCESS(NtAllocateVirtualMemory(NtCurrentProcess(), &base, 0, &size,
                                              MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)) ? base : 0;
}
static void release(void *base)
{
    SIZE_T size = 0;
    if (base) NtFreeVirtualMemory(NtCurrentProcess(), &base, &size, MEM_RELEASE);
}
NTSTATUS RtlAnsiStringToUnicodeString(PUNICODE_STRING to, const ANSI_STRING *from, BOOLEAN allocateIt)
{
    ULONG need = (ULONG)from->Length * 2 + 2;
    if (need > 0xFFFF) return STATUS_INVALID_PARAMETER;
    if (allocateIt) {
        to->Buffer = allocate(need);
        if (!to->Buffer) return STATUS_NO_MEMORY;
        to->MaximumLength = (USHORT)need;
    } else if (to->MaximumLength < need) return STATUS_BUFFER_OVERFLOW;
    for (ULONG i = 0; i < from->Length; i++) to->Buffer[i] = (UCHAR)from->Buffer[i];
    to->Buffer[from->Length] = 0;
    to->Length = (USHORT)(from->Length * 2);
    return STATUS_SUCCESS;
}
NTSTATUS RtlUnicodeStringToAnsiString(PANSI_STRING to, const UNICODE_STRING *from, BOOLEAN allocateIt)
{
    ULONG chars = from->Length / 2u, need = chars + 1;
    if (allocateIt) {
        to->Buffer = allocate(need);
        if (!to->Buffer) return STATUS_NO_MEMORY;
        to->MaximumLength = (USHORT)need;
    } else if (to->MaximumLength < need) return STATUS_BUFFER_OVERFLOW;
    for (ULONG i = 0; i < chars; i++) to->Buffer[i] = from->Buffer[i] < 256 ? (char)from->Buffer[i] : '?';
    to->Buffer[chars] = 0;
    to->Length = (USHORT)chars;
    return STATUS_SUCCESS;
}
void RtlFreeAnsiString(PANSI_STRING s)
{
    release(s->Buffer);
    memset(s, 0, sizeof(*s));
}
void RtlFreeUnicodeString(PUNICODE_STRING s)
{
    release(s->Buffer);
    memset(s, 0, sizeof(*s));
}
void RtlMoveMemory(void *d, const void *s, SIZE_T n) { memmove(d, s, n); }
void RtlCopyMemory(void *d, const void *s, SIZE_T n) { memcpy(d, s, n); }
void RtlZeroMemory(void *d, SIZE_T n) { memset(d, 0, n); }
