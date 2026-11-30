/* EX-word OS-world FS bridge. No firmware syscall from gint world.
 * Both native disks are browseable; writes are limited to the content folder. */
#ifndef NTOS_EXWORD_STORAGE_H
#define NTOS_EXWORD_STORAGE_H
#include <stdint.h>
#define NTOS_EXWORD_LIST_MAX 16u
#define NTOS_EXWORD_NAME_MAX 48u
#define NTOS_EXWORD_PATH_MAX 160u
struct ntos_exword_listing {
    unsigned count;
    int result;
    char names[NTOS_EXWORD_LIST_MAX][NTOS_EXWORD_NAME_MAX];
    uint32_t kinds[NTOS_EXWORD_LIST_MAX];
};
static inline const char *ntos_exword_pattern(unsigned volume)
{
    return volume == 0u ? "\\\\drv0\\*" :
           volume == 1u ? "\\\\crd0\\*" : (const char *)0;
}
#ifdef __cplusplus
extern "C" {
#endif
int ntos_exword_scan(unsigned volume, struct ntos_exword_listing *out);
/* Find installed NTOSH/_CONTENT folder on either native disk. */
int ntos_exword_find_content_dir(unsigned volume, char out[NTOS_EXWORD_PATH_MAX]);
/* Find an immediate child directory by native case-correct enumeration. */
int ntos_exword_find_child_dir(const char *parent, const char *name,
                              char out[NTOS_EXWORD_PATH_MAX]);
/* Case-correct lookup for flat EXE/DLL/CPL leaves, after 8.3 truncation. */
int ntos_exword_find_child_file(const char *parent,const char *name,
                               char out[NTOS_EXWORD_PATH_MAX]);
/* One shared temporary enumeration page. Not reentrant; callers must
 * finish a scan before starting another. UI has its own separate page. */
struct ntos_exword_listing *ntos_exword_scratch(void);
/* The UI enumerates only EXE files and directories across any number
 * of 16-entry pages; internal DLL resolution still sees all file types. */
int ntos_exword_scan_exes_page(const char *pattern,unsigned skip,
                              struct ntos_exword_listing *out,unsigned *more);
int ntos_exword_scan_path(const char *pattern, struct ntos_exword_listing *out);
int ntos_exword_scan_page(const char *pattern,unsigned skip,
                         struct ntos_exword_listing *out,unsigned *more);
int ntos_exword_file_size(const char *path, uint32_t *size);
int ntos_exword_read_at(const char *path, uint32_t offset, void *out, uint32_t count);
/* Writing, for guest EXEs that create files (see write_guard.h). Handles are
 * seeked and closed with ntos_exword_seek_fd/close_fd like read handles. */
int ntos_exword_open_write(const char *path, int create);
int ntos_exword_write_fd(int fd, const void *buffer, uint32_t count);
int ntos_exword_remove(const char *path);
/* Read-only WinCE file primitives via OS-world transitions. */
int ntos_exword_open_read(const char *path);
int ntos_exword_read_fd(int fd, void *out, uint32_t count);
int ntos_exword_seek_fd(int fd, int offset, uint32_t method);
int ntos_exword_size_fd(int fd);
int ntos_exword_close_fd(int fd);
#ifdef __cplusplus
}
#endif
#endif
