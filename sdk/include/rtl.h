/* Runtime routines shared by the loader, the kernel and ntdll (lib/rtl.c). */
#pragma once
#include "ntdef.h"
#include "ntstatus.h"

void *memcpy(void *d, const void *s, size_t n);
void *memmove(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n);
int memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);
int strcmp(const char *a, const char *b);
size_t wcslen(const uint16_t *s);

int rtl_stricmp(const char *a, const char *b);
void rtl_strcpy(char *d, const char *s, size_t cap);
/* %s %S(wide) %u %d %x %c %p with width and zero padding */
int rtl_vsnprintf(char *out, size_t cap, const char *fmt, va_list ap);
int rtl_snprintf(char *out, size_t cap, const char *fmt, ...);

void RtlInitUnicodeString(PUNICODE_STRING s, PCWSTR text);

/* time: 100 ns units since 1601-01-01, as NT counts it */
typedef struct { short Year, Month, Day, Hour, Minute, Second, Milliseconds, Weekday; } TIME_FIELDS;
void RtlTimeToTimeFields(const LARGE_INTEGER *time, TIME_FIELDS *fields);
BOOLEAN RtlTimeFieldsToTime(const TIME_FIELDS *fields, LARGE_INTEGER *time);
int RtlCompareUnicodeString(const UNICODE_STRING *a, const UNICODE_STRING *b, BOOLEAN ignoreCase);
BOOLEAN RtlEqualUnicodeString(const UNICODE_STRING *a, const UNICODE_STRING *b, BOOLEAN ignoreCase);
void rtl_wide_to_ansi(char *d, size_t cap, const uint16_t *s, size_t chars);
void rtl_ansi_to_wide(uint16_t *d, size_t cap, const char *s);
