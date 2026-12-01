/* The system service table, generated from sdk/include/syscalls.def. */
#include <ntosp.h>

typedef NTSTATUS (*SERVICE)(ULONG_PTR, ULONG_PTR, ULONG_PTR, ULONG_PTR, ULONG_PTR, ULONG_PTR,
                            ULONG_PTR, ULONG_PTR, ULONG_PTR, ULONG_PTR, ULONG_PTR);
static const struct { SERVICE fn; UCHAR args; } table[] = {
#define SYSCALL(name, n) { (SERVICE)(void (*)(void))name, n },
#include <syscalls.def>
#undef SYSCALL
};

NTSTATUS KiSystemService(ULONG number, const ULONG_PTR *a)
{
    if (number >= ARRAYSIZE(table)) return STATUS_NOT_IMPLEMENTED;
    /* M4: probe and capture user pointers here before calling. */
    return table[number].fn(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9], a[10]);
}
ULONG KiServiceArguments(ULONG number) { return number < ARRAYSIZE(table) ? table[number].args : 0; }
