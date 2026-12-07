/* The files on this computer that the card view works with: ordinary folders, or the inside of a card image. A path
 * that runs through a file ending in ".img" ("/home/x/.varios/card.img/SYX/a.syx") is a path inside that image.
 * Each call opens the image and closes it again. Functions returning int: 0, or -1 (vsl_error). */
#ifndef VS_LOCAL_H
#define VS_LOCAL_H

#include <glib.h>
#include <stdint.h>

struct vsl_entry { char *name; int dir; uint32_t size; };

/* "~/.varios/<name>" (VARIOS_HOME replaces ~/.varios); the folder is made */
char *vsl_home(const char *name);
const char *vsl_error(void);

/* struct vsl_entry (UTF-8 names), 0 if there is no such folder. Free with g_array_unref */
GArray *vsl_list(const char *path);
int vsl_stat(const char *path, uint32_t *size, int *dir);
int vsl_mkdirs(const char *path);
int vsl_remove(const char *path);
int vsl_rmdir(const char *path);                /* only when empty */

/* a file of this computer holding path's contents: path itself, or a temporary copy. 0 on error */
char *vsl_fetch(const char *path);
/* a file to write path's new contents into, then vsl_store() */
char *vsl_stage(const char *path);
int vsl_store(const char *path, const char *host);
/* done with what vsl_fetch or vsl_stage gave: removes a temporary and frees the name */
void vsl_drop(const char *path, char *host);

#endif
