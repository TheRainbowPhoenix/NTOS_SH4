/* sim only: findfirst/findnext over the host directory, same shape as the Neptune libc call (see lib/w32/filedlg.c) */
#include <dirent.h>
#include <fnmatch.h>
#include <string.h>
#include <sys/stat.h>
#include <stdlib.h>
struct fdblk { char ff_reserved[21]; char ff_attrib; unsigned ff_ftime, ff_fdate; long ff_fsize; char ff_name[13]; int ff_handle; };
static DIR *dirs[4];
static char pats[4][64];
static char roots[4][256];
static int fill(struct fdblk *b, int slot)
{
    struct dirent *e;
    while ((e = readdir(dirs[slot]))) {
        struct stat st;
        char full[600];
        if (!fnmatch(pats[slot], e->d_name, 0) && strlen(e->d_name) <= 12) {
            snprintf(full, sizeof full, "%s/%s", roots[slot], e->d_name);
            b->ff_attrib = stat(full, &st) == 0 && S_ISDIR(st.st_mode) ? 0x10 : 0;
            b->ff_fsize = 0;
            strcpy(b->ff_name, e->d_name);
            return 0;
        }
    }
    closedir(dirs[slot]);
    dirs[slot] = 0;
    return -1;
}
int findfirst(const char *pattern, struct fdblk *b, int attrib)
{
    char dir[256], *s;
    int slot;
    (void)attrib;
    for (slot = 0; slot < 4 && dirs[slot]; slot++) ;
    if (slot == 4) return -1;
    strncpy(dir, pattern, sizeof dir - 1); dir[sizeof dir - 1] = 0;
    for (s = dir; *s; s++) if (*s == '\\') *s = '/';
    s = strrchr(dir, '/');
    if (!s) return -1;
    strncpy(pats[slot], s + 1, 63); pats[slot][63] = 0;
    if (!strcmp(pats[slot], "*.*")) strcpy(pats[slot], "*");     /* DOS: *.* is everything */
    *s = 0;
    strcpy(roots[slot], dir[0] ? dir : "/");
    if (!strcmp(roots[slot], "/") || !strncmp(pattern, "\\", 1)) {          /* "\\" paths live under the sim's data directory */
        const char *base = getenv("NEPTUNE_SIM_ROOT");
        snprintf(roots[slot], sizeof roots[slot], "%s%s", base ? base : ".", dir);
    }
    dirs[slot] = opendir(roots[slot]);
    if (!dirs[slot]) return -1;
    b->ff_handle = slot + 1;
    return fill(b, slot);
}
int findnext(struct fdblk *b) { return b->ff_handle >= 1 && dirs[b->ff_handle - 1] ? fill(b, b->ff_handle - 1) : -1; }
