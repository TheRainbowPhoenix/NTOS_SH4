#ifndef _DIR_H
#define _DIR_H
#include <dos.h>
#define MAXPATH 80
#define MAXDRIVE 3
#define MAXDIR 66
#define MAXFILE 9
#define MAXEXT 5
#define WILDCARDS 0x01
#define EXTENSION 0x02
#define FILENAME 0x04
#define DIRECTORY 0x08
#define DRIVE 0x10
struct ffblk {
    char ff_reserved[21];
    char ff_attrib;
    unsigned ff_ftime;
    unsigned ff_fdate;
    long ff_fsize;
    char ff_name[13];
    int ff_handle;       /* Neptune: the search handle (the 21 reserved bytes are not used) */
};
int findfirst(const char *pattern, struct ffblk *f, int attrib);
int findnext(struct ffblk *f);
int getcwd_drive(void);
char *getcwd(char *buf, int n);
int chdir(const char *path);
int mkdir(const char *path);
int rmdir(const char *path);
int getdisk(void);
int setdisk(int drive);      /* returns the number of drive letters (26); only C: is the current drive */
int fnsplit(const char *path, char *drive, char *dir, char *name, char *ext);
void fnmerge(char *path, const char *drive, const char *dir, const char *name, const char *ext);
#endif
