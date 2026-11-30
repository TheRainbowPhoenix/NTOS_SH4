/* Runs asmsh_c.c as a program: provides the shell_api it expects.
 * usage: sh4cc examples/asmsh_harness.c -I <dir of asmsh_c.c> -I <dir of edl.h, shell_*.h> -o h.bin
 */
#include "asmsh_c.c"
#ifdef __SH4CC__
int write(int fd, const void *buffer, unsigned count);
#else
#include <unistd.h>
#endif
static int host_write(const void *bytes, unsigned length)
{
    return write(1, bytes, length);
}
static struct shell_api api;
int main(void)
{
    api.edl.size = sizeof(api);
    api.shell_magic = SHELL_SERVICE_MAGIC;
    api.shell_version = SHELL_SERVICE_VERSION;
    api.console_write = host_write;
    return edl_main(&api.edl);
}
