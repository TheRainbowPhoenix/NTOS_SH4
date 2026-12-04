#ifndef _SIGNAL_H
#define _SIGNAL_H
#define SIGINT 2
#define SIGABRT 22
#define SIG_DFL ((void (*)(int))0)
#define SIG_IGN ((void (*)(int))1)
typedef void (*sighandler_t)(int);
sighandler_t signal(int sig, sighandler_t handler);
#endif
