/* ExQlem with the whole development image (GUI apps, Java, net) and a 10 MiB arena, for testing what the 3 MiB A8500
 * cannot hold.  The key mailbox of the test harness (0xACFF0000) lies above it. */
#define EXQ_ARENA_START 0x8C700000u
#define EXQ_ARENA_END 0x8CFE0000u
#include "run_exq.c"
