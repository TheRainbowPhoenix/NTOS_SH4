/* How a program enters the kernel.
 *
 * A load from this never-mapped address raises a TLB read miss, and the fault
 * handler treats that miss as a system call (Windows CE enters its kernel the
 * same way). TRAPA is the textbook instruction, but clemu does not raise an
 * exception for it on SH4A, while MMU faults work on clemu, QEMU and the chip.
 * Usable from C and from assembly. */
#define NEPTUNE_SYSCALL_GATE 0x6E740000
