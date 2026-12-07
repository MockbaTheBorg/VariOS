#include <errno.h>
#include <string.h>
#include <unistd.h>
#include <glib/gstdio.h>
#include "vs_local.h"
#include "vsfat.h"

static __thread char message[300];

const char *vsl_error(void) { return message; }

static int fail(const char *what)
{
    g_snprintf(message, sizeof message, "%s", what);
    return -1;
}

char *vsl_home(const char *name)
{
    const char *set = g_getenv("VARIOS_HOME");
    char *home = set ? g_strdup(set) : g_build_filename(g_get_home_dir(), ".varios", NULL);
    g_mkdir_with_parents(home, 0755);
    char *p = g_build_filename(home, name, NULL);
    g_free(home);
    return p;
}

/* path inside an image: the image file and the path in it ("" = its root). 0: an ordinary path */
static char *image_of(const char *path, const char **inside)
{
    for (const char *p = path; (p = strstr(p, ".img")); p += 4) {
        if (p[4] && p[4] != '/') continue;
        char *image = g_strndup(path, (gsize)(p + 4 - path));
        if (g_file_test(image, G_FILE_TEST_IS_REGULAR)) {
            *inside = p[4] ? p + 5 : "";
            return image;
        }
        g_free(image);
    }
    return 0;
}

static int open_image(char *image, int mode)
{
    int r = vsfat_open(image, mode);
    if (r) fail(vsfat_error());
    g_free(image);
    return r;
}

static int done(int r)
{
    if (r) fail(vsfat_error());
    vsfat_close();
    return r ? -1 : 0;
}

static void entry_clear(gpointer p) { g_free(((struct vsl_entry *)p)->name); }

GArray *vsl_list(const char *path)
{
    GArray *a = g_array_new(FALSE, TRUE, sizeof(struct vsl_entry));
    g_array_set_clear_func(a, entry_clear);
    const char *inside, *name;
    char *image = image_of(path, &inside);
    if (image) {
        struct vsfat_stat st;
        struct vsfat_dir *d = 0;
        if (!open_image(image, VSFAT_PEEK)) {
            if ((d = vsfat_opendir(inside))) {
                while ((name = vsfat_readdir(d, &st))) {
                    struct vsl_entry e = { g_strdup(name), st.dir, (uint32_t)st.size };
                    g_array_append_val(a, e);
                }
                vsfat_closedir(d);
            } else fail(vsfat_error());
            vsfat_close();
        }
        if (d) return a;
    } else {
        GDir *d = g_dir_open(path, 0, 0);
        if (d) {
            while ((name = g_dir_read_name(d))) {
                char *full = g_build_filename(path, name, NULL);
                GStatBuf st;
                if (!g_stat(full, &st)) {
                    struct vsl_entry e = { g_strdup(name), S_ISDIR(st.st_mode), (uint32_t)st.st_size };
                    g_array_append_val(a, e);
                }
                g_free(full);
            }
            g_dir_close(d);
            return a;
        }
        fail("no such folder");
    }
    g_array_unref(a);
    return 0;
}

int vsl_stat(const char *path, uint32_t *size, int *dir)
{
    const char *inside;
    char *image = image_of(path, &inside);
    uint64_t n = 0;
    int is_dir = 0;
    if (image) {
        struct vsfat_stat st;
        if (open_image(image, VSFAT_PEEK)) return -1;
        if (done(vsfat_stat(inside, &st))) return -1;
        n = st.size;
        is_dir = st.dir;
    } else {
        GStatBuf st;
        if (g_stat(path, &st)) return fail(g_strerror(errno));
        n = (uint64_t)st.st_size;
        is_dir = S_ISDIR(st.st_mode);
    }
    if (size) *size = (uint32_t)n;
    if (dir) *dir = is_dir;
    return 0;
}

int vsl_mkdirs(const char *path)
{
    const char *inside;
    char *image = image_of(path, &inside);
    if (!image) return g_mkdir_with_parents(path, 0755) ? fail(g_strerror(errno)) : 0;
    return open_image(image, VSFAT_WRITE) ? -1 : done(vsfat_mkdirs(inside));
}

static int take_away(const char *path, int folder)
{
    const char *inside;
    char *image = image_of(path, &inside);
    if (!image) return (folder ? g_rmdir(path) : g_remove(path)) ? fail(g_strerror(errno)) : 0;
    if (!*inside) { g_free(image); return fail("the card itself"); }
    return open_image(image, VSFAT_WRITE) ? -1 : done(vsfat_remove(inside));
}

int vsl_remove(const char *path) { return take_away(path, 0); }
int vsl_rmdir(const char *path) { return take_away(path, 1); }

static char *temporary(void)
{
    char *name = g_build_filename(g_get_tmp_dir(), "varios-card-XXXXXX", NULL);
    int fd = g_mkstemp(name);
    if (fd < 0) { fail(g_strerror(errno)); g_free(name); return 0; }
    close(fd);
    return name;
}

char *vsl_fetch(const char *path)
{
    const char *inside;
    char *image = image_of(path, &inside);
    if (!image) return g_strdup(path);
    char *tmp = temporary();
    if (!tmp || open_image(image, VSFAT_READ)) { if (tmp) g_remove(tmp); else g_free(image); g_free(tmp); return 0; }
    if (done(vsfat_get(inside, tmp))) { g_remove(tmp); g_free(tmp); return 0; }
    return tmp;
}

char *vsl_stage(const char *path)
{
    const char *inside;
    char *image = image_of(path, &inside);
    if (image) { g_free(image); return temporary(); }
    char *dir = g_path_get_dirname(path);
    int r = vsl_mkdirs(dir);
    g_free(dir);
    return r ? 0 : g_strdup(path);
}

int vsl_store(const char *path, const char *host)
{
    const char *inside;
    char *image = image_of(path, &inside);
    if (!image) return 0;
    return open_image(image, VSFAT_WRITE) ? -1 : done(vsfat_put(host, inside));
}

void vsl_drop(const char *path, char *host)
{
    if (host && strcmp(path, host)) g_remove(host);
    g_free(host);
}
