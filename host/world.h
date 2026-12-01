/* stage0 side of the host bridge: take the machine over, lend it back for one
 * file request, give it back for good on exit. */
#pragma once
#include <hostfs.h>
#include <loader.h>

#define HW_SH7305 1u            /* has the fx-CP400 / EX-word INTC and TMU */
#define HW_CP_PEN 4u            /* ClassPad: the touch controller's pins and I2C */
#define HW_EXWORD_PEN 2u        /* the touch controller's port and I2C setup too */

/* Runs main() on `stack` (top address) after recording the host state and
 * masking its interrupts. Returns only through HostLeave(), with the host
 * machine restored. */
void HostEnter(void (*main)(void *), void *argument, void *stack, ULONG hardware);
void HostLeave(void) __attribute__((noreturn));
/* Executes one request in the host's world, on the host's stack. */
NTSTATUS HostCallRequest(HOSTFS_REQUEST *request);
void HostSetVolume(HOST_VOLUME *volume);
HOST_VOLUME *HostVolume(void);
