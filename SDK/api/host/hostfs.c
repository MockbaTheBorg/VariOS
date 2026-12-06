/* PC stand-in for sdk/fs.h: "B:\..." is the folder $VA_ROOT (default "."). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <dirent.h>

static FILE *files[16];
int host_seek_broken;                   /* tests: seek always fails */

static void host_path(char *out, size_t size, const char *p)
{
    const char *root = getenv("VA_ROOT");
    if (p[0] && p[1] == ':') p += 3;
    snprintf(out, size, "%s/%s", root ? root : ".", p);
    for (char *c = out; *c; c++) if (*c == '\\') *c = '/';
}

static int take(FILE *f)
{
    if (!f) return -1;
    for (int i = 0; i < 16; i++) if (!files[i]) { files[i] = f; return i; }
    fclose(f);
    return -2;
}

int va_fs_open(const char *path) { char p[1024]; host_path(p, sizeof p, path); return take(fopen(p, "rb")); }
int va_fs_create(const char *path) { char p[1024]; host_path(p, sizeof p, path); return take(fopen(p, "wb")); }
int va_fs_read(int fd, void *buf, int n) { return (int)fread(buf, 1, (size_t)n, files[fd]); }
int va_fs_write(int fd, const void *buf, int n) { return (int)fwrite(buf, 1, (size_t)n, files[fd]); }
int va_fs_seek(int fd, int off, int whence)
{
    if (host_seek_broken || fseek(files[fd], off, whence)) return -1;
    return (int)ftell(files[fd]);
}
int va_fs_close(int fd) { int r = fclose(files[fd]); files[fd] = 0; return r ? -1 : 0; }

struct hdir { DIR *d; char path[1024]; };
void *va_fs_opendir(const char *path)
{
    struct hdir *h = malloc(sizeof *h);
    host_path(h->path, sizeof h->path, path);
    h->d = opendir(h->path);
    if (!h->d) { free(h); return 0; }
    return h;
}

const uint8_t *va_fs_readdir(void *dir)
{
    static uint8_t e[0x120];
    struct hdir *h = dir;
    struct dirent *de = readdir(h->d);
    if (!de) return 0;
    size_t n = strlen(de->d_name);
    if (n > 255) n = 255;
    memset(e, 0, sizeof e);
    e[8] = (uint8_t)n;
    memcpy(e + 10, de->d_name, n);
    e[0x117] = 3;                       /* as on the unit: no attribute byte */
    return e;
}

void va_fs_closedir(void *dir) { struct hdir *h = dir; closedir(h->d); free(h); }
void *va_fw_malloc(uint32_t n) { return malloc(n); }
#include <sys/stat.h>
#include <unistd.h>
int va_fs_mkdir(const char *path) { char p[1024]; host_path(p, sizeof p, path); return mkdir(p, 0755) ? -66 : 1; }
int va_fs_rmdir(const char *path) { char p[1024]; host_path(p, sizeof p, path); return rmdir(p) ? -57 : 1; }
int va_fs_delete(const char *path) { char p[1024]; host_path(p, sizeof p, path); return remove(p) ? -1 : 0; }
