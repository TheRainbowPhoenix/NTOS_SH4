#include <rtl.h>

void *memcpy(void *d, const void *s, size_t n)
{
    unsigned char *a = d;
    const unsigned char *b = s;
    while (n--) *a++ = *b++;
    return d;
}
void *memmove(void *d, const void *s, size_t n)
{
    unsigned char *a = d;
    const unsigned char *b = s;
    if (a < b) while (n--) *a++ = *b++;
    else while (n--) a[n] = b[n];
    return d;
}
void *memset(void *d, int c, size_t n)
{
    unsigned char *a = d;
    while (n--) *a++ = (unsigned char)c;
    return d;
}
int memcmp(const void *a, const void *b, size_t n)
{
    const unsigned char *x = a, *y = b;
    for (; n; n--, x++, y++)
        if (*x != *y) return *x - *y;
    return 0;
}
size_t strlen(const char *s)
{
    size_t n = 0;
    while (s[n]) n++;
    return n;
}
int strcmp(const char *a, const char *b)
{
    while (*a && *a == *b) a++, b++;
    return (unsigned char)*a - (unsigned char)*b;
}
size_t wcslen(const uint16_t *s)
{
    size_t n = 0;
    while (s[n]) n++;
    return n;
}
static int up(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
int rtl_stricmp(const char *a, const char *b)
{
    while (*a && up(*a) == up(*b)) a++, b++;
    return up((unsigned char)*a) - up((unsigned char)*b);
}
void rtl_strcpy(char *d, const char *s, size_t cap)
{
    if (!cap) return;
    while (--cap && *s) *d++ = *s++;
    *d = 0;
}

static void put(char *out, size_t cap, size_t *at, char c)
{
    if (*at + 1 < cap) out[*at] = c;
    (*at)++;
}
int rtl_vsnprintf(char *out, size_t cap, const char *fmt, va_list ap)
{
    size_t at = 0;
    for (; *fmt; fmt++) {
        if (*fmt != '%') { put(out, cap, &at, *fmt); continue; }
        int left = 0, zero = 0, width = 0;
        fmt++;
        if (*fmt == '-') left = 1, fmt++;
        if (*fmt == '0') zero = 1, fmt++;
        while (*fmt >= '0' && *fmt <= '9') width = width * 10 + (*fmt++ - '0');
        char num[16];
        const char *s = num;
        const uint16_t *w = 0;
        size_t len = 0;
        if (*fmt == 's') {
            s = va_arg(ap, const char *);
            if (!s) s = "(null)";
            len = strlen(s);
        } else if (*fmt == 'S') {
            w = va_arg(ap, const uint16_t *);
            len = w ? wcslen(w) : 0;
        } else if (*fmt == 'c') {
            num[0] = (char)va_arg(ap, int);
            len = 1;
        } else if (*fmt == 'u' || *fmt == 'd' || *fmt == 'x' || *fmt == 'X' || *fmt == 'p') {
            unsigned v;
            unsigned base = (*fmt == 'u' || *fmt == 'd') ? 10 : 16;
            int neg = 0;
            if (*fmt == 'p') v = (unsigned)(uintptr_t)va_arg(ap, void *);
            else v = va_arg(ap, unsigned);
            if (*fmt == 'd' && (int)v < 0) neg = 1, v = 0u - v;
            char rev[16];
            int n = 0;
            do {
                rev[n++] = "0123456789ABCDEF"[v % base];
                v /= base;
            } while (v);
            if (neg) rev[n++] = '-';
            while (len < (size_t)n) num[len] = rev[n - 1 - len], len++;
        } else {
            num[0] = *fmt;
            len = 1;
        }
        size_t pad = (size_t)width > len ? width - len : 0;
        if (!left) while (pad) put(out, cap, &at, zero ? '0' : ' '), pad--;
        for (size_t i = 0; i < len; i++) put(out, cap, &at, w ? (w[i] < 128 ? (char)w[i] : '?') : s[i]);
        while (pad) put(out, cap, &at, ' '), pad--;
    }
    if (cap) out[at < cap ? at : cap - 1] = 0;
    return (int)at;
}
int rtl_snprintf(char *out, size_t cap, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = rtl_vsnprintf(out, cap, fmt, ap);
    va_end(ap);
    return n;
}

void RtlInitUnicodeString(PUNICODE_STRING s, PCWSTR text)
{
    size_t n = text ? wcslen(text) : 0;
    s->Buffer = (PWSTR)text;
    s->Length = (USHORT)(n * 2);
    s->MaximumLength = (USHORT)(text ? n * 2 + 2 : 0);
}
int RtlCompareUnicodeString(const UNICODE_STRING *a, const UNICODE_STRING *b, BOOLEAN ic)
{
    unsigned na = a->Length / 2, nb = b->Length / 2;
    for (unsigned i = 0; i < na && i < nb; i++) {
        int x = a->Buffer[i], y = b->Buffer[i];
        if (ic) x = up(x), y = up(y);
        if (x != y) return x - y;
    }
    return (int)na - (int)nb;
}
BOOLEAN RtlEqualUnicodeString(const UNICODE_STRING *a, const UNICODE_STRING *b, BOOLEAN ic)
{
    return RtlCompareUnicodeString(a, b, ic) == 0;
}
void rtl_wide_to_ansi(char *d, size_t cap, const uint16_t *s, size_t chars)
{
    size_t i = 0;
    if (!cap) return;
    for (; i < chars && i + 1 < cap && s[i]; i++) d[i] = s[i] < 128 ? (char)s[i] : '?';
    d[i] = 0;
}
void rtl_ansi_to_wide(uint16_t *d, size_t cap, const char *s)
{
    size_t i = 0;
    if (!cap) return;
    for (; i + 1 < cap && s[i]; i++) d[i] = (unsigned char)s[i];
    d[i] = 0;
}

/* ---- time ---- */
static ULONG divide64(unsigned long long *value, ULONG by)     /* returns the remainder */
{
    unsigned long long quotient = 0, rest = 0, v = *value;
    for (int i = 0; i < 64; i++) {
        rest = (rest << 1) | (v >> 63);
        v <<= 1;
        quotient <<= 1;
        if (rest >= by) rest -= by, quotient |= 1;
    }
    *value = quotient;
    return (ULONG)rest;
}
static int leap(int y) { return !(y % 4) && (y % 100 || !(y % 400)); }
static int month_days(int y, int m)
{
    static const UCHAR days[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    return days[m - 1] + (m == 2 && leap(y));
}
BOOLEAN RtlTimeFieldsToTime(const TIME_FIELDS *f, LARGE_INTEGER *time)
{
    if (f->Year < 1601 || f->Year > 9999 || f->Month < 1 || f->Month > 12 || f->Day < 1 ||
        f->Day > month_days(f->Year, f->Month)) return FALSE;
    ULONG years = (ULONG)(f->Year - 1601);
    ULONG days = years * 365 + years / 4 - years / 100 + years / 400;
    for (int m = 1; m < f->Month; m++) days += (ULONG)month_days(f->Year, m);
    days += (ULONG)f->Day - 1;
    unsigned long long t = days;
    t = t * 24 + (ULONG)f->Hour;
    t = t * 60 + (ULONG)f->Minute;
    t = t * 60 + (ULONG)f->Second;
    t = t * 1000 + (ULONG)f->Milliseconds;
    time->QuadPart = (long long)(t * 10000);
    return TRUE;
}
void RtlTimeToTimeFields(const LARGE_INTEGER *time, TIME_FIELDS *f)
{
    unsigned long long t = (unsigned long long)time->QuadPart;
    divide64(&t, 10000);
    f->Milliseconds = (short)divide64(&t, 1000);
    f->Second = (short)divide64(&t, 60);
    f->Minute = (short)divide64(&t, 60);
    f->Hour = (short)divide64(&t, 24);
    ULONG days = (ULONG)t;
    f->Weekday = (short)((days + 1) % 7);               /* 0 = Sunday */
    int y = 1601;
    for (;; y++) {
        ULONG n = 365u + (ULONG)leap(y);
        if (days < n) break;
        days -= n;
    }
    int m = 1;
    while (days >= (ULONG)month_days(y, m)) days -= (ULONG)month_days(y, m++);
    f->Year = (short)y;
    f->Month = (short)m;
    f->Day = (short)(days + 1);
}
