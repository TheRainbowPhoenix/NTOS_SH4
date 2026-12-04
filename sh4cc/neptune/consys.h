/* what conio needs from the system */
#ifndef NEPTUNE_CONSYS_H
#define NEPTUNE_CONSYS_H
/* one argument of cprintf: a machine word */
#ifdef NEPTUNE_SIM
typedef long con_arg;
#else
typedef int con_arg;
#endif
int con_format(const con_arg *arguments);
int con_ioctl(int code, const void *in, int in_length, void *out, int out_length);
void con_write(const char *s, int n);
void con_sleep(int milliseconds);
void con_exit(int status);
#endif
