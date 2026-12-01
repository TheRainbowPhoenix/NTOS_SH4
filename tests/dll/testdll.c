/* A DLL to prove LdrLoadDll: an export, an import from ntdll, relocated data. */
#include <ntdll.h>

static const char *const names[] = { "zero", "one", "two", "three" };

ULONG TestAdd(ULONG a, ULONG b) { return a + b; }
ULONG TestNameLength(ULONG n) { return n < 4 ? (ULONG)strlen(names[n]) : 0; }
int DllEntry(void) { return 1; }
