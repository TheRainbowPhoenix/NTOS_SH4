#ifndef _PROCESS_H
#define _PROCESS_H
#define P_WAIT 0
#define P_NOWAIT 1
#define P_OVERLAY 2
int spawnv(int mode, const char *path, char **argv);
int spawnl(int mode, const char *path, ...);
int system(const char *command);
void exit(int status);
#endif
