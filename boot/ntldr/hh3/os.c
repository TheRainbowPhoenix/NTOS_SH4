/* Resolution as in wince-classpad's dbt/hhk/os.c: the symbol table HollyHock 3
 * passes in the environment, guarded by the OS build date; otherwise a fixed
 * table for OS 02.01.7002.0001 (hollyhock-3 versions/.../addresses.json),
 * used only when the OS identifies itself as exactly that. */
#include <rtl.h>
#include "os.h"

CASIO_OS os;

static const struct { const char *name; ULONG v7002; } symbols[] = {
    /* same order as CASIO_OS */
    { "Mem_Malloc", 0x800d0ad8u }, { "Mem_Free", 0x800a86acu },
    { "LCD_Refresh", 0x800373acu }, { "LCD_ClearScreen", 0x80039f0cu },
    { "Debug_Printf", 0x8002dbb0u },
    { "File_Open", 0x80058a1cu }, { "File_Close", 0x80058aa2u }, { "File_Fstat", 0x80058aeeu },
    { "File_Lseek", 0x80058b6cu }, { "File_Read", 0x80058a46u }, { "File_Write", 0x80058a74u },
    { "File_Remove", 0x80058ac8u }, { "File_Mkdir", 0x800589f6u },
    { "File_FindFirst", 0x80051eaeu }, { "File_FindNext", 0x80051f1cu }, { "File_FindClose", 0x8005200cu },
};
#define COUNT ARRAYSIZE(symbols)
_Static_assert(sizeof(CASIO_OS) == COUNT * 4, "table and structure disagree");

#define OS_VERSION   ((const char *)0x80020028u)
#define OS_BUILDDATE ((const char *)0x814FFFE0u)

static void set(ULONG i, ULONG address) { ((ULONG *)&os)[i] = address; }
static int readable(ULONG a) { return (a >= 0x8C000000u && a < 0x8D000000u) || (a >= 0x80000000u && a < 0x84000000u); }
static int os_code(ULONG a) { return a >= 0x80000000u && a < 0x81500000u && !(a & 1); }

static int parse_hex(const char *s, ULONG *out)
{
    ULONG v = 0;
    int n = 0;
    if (s[0] == '0' && (s[1] | 32) == 'x') s += 2;
    for (; *s; s++, n++) {
        char c = (char)(*s | 32);
        if (c >= '0' && c <= '9') v = v << 4 | (ULONG)(c - '0');
        else if (c >= 'a' && c <= 'f') v = v << 4 | (ULONG)(c - 'a' + 10);
        else return 0;
    }
    *out = v;
    return n > 0 && n <= 8;
}
/* build date, NUL, then name NUL address(4, big-endian) ... */
static int from_table(const UCHAR *t, ULONG length)
{
    ULONG guard = (ULONG)strlen(OS_BUILDDATE), at = guard + 1, found = 0;
    if (!guard || guard > 31 || memcmp(t, OS_BUILDDATE, guard + 1)) return 0;
    while (at + 5 <= length) {
        const char *name = (const char *)t + at;
        ULONG n = 0;
        while (at + n < length && name[n] >= 0x20 && name[n] < 0x7F) n++;
        if (!n || n > 80 || at + n + 5 > length || name[n]) break;
        at += n + 1;
        ULONG a = (ULONG)t[at] << 24 | (ULONG)t[at + 1] << 16 | (ULONG)t[at + 2] << 8 | t[at + 3];
        at += 4;
        for (ULONG i = 0; i < COUNT; i++)
            if (!((ULONG *)&os)[i] && os_code(a) && !strcmp(name, symbols[i].name)) set(i, a), found++;
    }
    return found == COUNT;
}
static int from_environment(char **envp)
{
    static const char table[] = "HHK_SYMBOL_TABLE=", size[] = "HHK_SYMBOL_TABLE_LEN=";
    ULONG at = 0, length = 0;
    if (!envp || !readable((ULONG)envp)) return 0;
    for (int i = 0; i < 64 && envp[i]; i++) {
        const char *e = envp[i];
        if (!readable((ULONG)e)) return 0;
        if (!memcmp(e, table, sizeof(table) - 1)) {
            if (!parse_hex(e + sizeof(table) - 1, &at)) return 0;
        } else if (!memcmp(e, size, sizeof(size) - 1)) {
            if (!parse_hex(e + sizeof(size) - 1, &length)) return 0;
        }
    }
    if (!readable(at)) return 0;
    if (!length || length > 0x10000) length = 0x10000;
    return from_table((const UCHAR *)at, length);
}
int OsInitialize(char **envp)
{
    memset(&os, 0, sizeof(os));
    if (from_environment(envp)) return 1;
    if (memcmp(OS_VERSION, "02.01.7002", 10) || memcmp(OS_BUILDDATE, "2023.0209.1500", 15)) return 0;
    for (ULONG i = 0; i < COUNT; i++) set(i, symbols[i].v7002);
    return 1;
}
