/* A PC card image (FAT16 or FAT32, no partition table) read and written in place, on top of FatFs. Shared by the card
 * tool (libvsfat.so, through ctypes), Vemu and the PC program.
 *
 * One image is open at a time per volume in a process: vsfat_open waits for another thread's vsfat_close. Volume 0
 * is the default; a second image opens as volume 1 (vsfat_open_volume), its paths start with "1:" ("1:SYX/DX7").
 * Across processes the file is locked (flock), so two programs never write one card at once.
 *
 * Paths are UTF-8 with '/' separators, relative to the card's root ("" is the root); case does not matter.
 * Functions return 0, or a negative value: vsfat_error() says why. */
#ifndef VSFAT_H
#define VSFAT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    VSFAT_READ,         /* nothing is written; others may read too */
    VSFAT_WRITE,        /* writes go to the image; nobody else may open it */
    VSFAT_PRIVATE,      /* writes are kept in memory and dropped at close */
    VSFAT_PEEK,         /* as VSFAT_READ but without the lock: to list a card another program has open */
};

struct vsfat_stat { uint64_t size; int64_t mtime; int dir; };
struct vsfat_file;
struct vsfat_dir;

#define VSFAT_VOLUMES 2
int vsfat_open(const char *image, int mode);
void vsfat_close(void);                         /* closes the files still open too */
int vsfat_open_volume(int vol, const char *image, int mode);    /* vsfat_open: volume 0 */
void vsfat_close_volume(int vol);
const char *vsfat_error(void);

int vsfat_stat(const char *path, struct vsfat_stat *st);
struct vsfat_dir *vsfat_opendir(const char *path);
/* the next name (UTF-8, valid until the next call), 0 at the end */
const char *vsfat_readdir(struct vsfat_dir *d, struct vsfat_stat *st);
void vsfat_closedir(struct vsfat_dir *d);

struct vsfat_file *vsfat_fopen(const char *path, const char *mode);      /* "rb", "wb", "r+b", "w+b" */
long vsfat_fread(struct vsfat_file *f, void *buf, long n);
long vsfat_fwrite(struct vsfat_file *f, const void *buf, long n);
long long vsfat_fseek(struct vsfat_file *f, long long offset, int whence);   /* the new position */
int vsfat_fclose(struct vsfat_file *f);

int vsfat_mkdirs(const char *path);             /* the folder and the ones above it */
int vsfat_remove(const char *path);             /* a file or an empty folder */
int vsfat_rename(const char *from, const char *to);     /* also a change of case alone */
int vsfat_get(const char *path, const char *host);
int vsfat_put(const char *host, const char *path);      /* makes the folders above; keeps the file time */

#ifdef __cplusplus
}
#endif
#endif
