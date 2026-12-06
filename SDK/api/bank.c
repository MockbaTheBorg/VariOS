/* See bank.h. create/write/close are proven on hardware (SYSDUMP v2); open and read are not yet. */
#include "bank.h"

#include "fs.h"

/* Banks of the drive's root ("B:\MODARP.bnk") live in its BNK folder ("B:\BNK\MODARP.bnk"), so the root holds
 * only programs. 1 if path was moved there (into out), 0 if it is elsewhere and stays as it is. */
static int in_folder(const char *path, char *out, int size)
{
    int n = 0;
    while (path[n]) n++;
    if (n < 4 || path[1] != ':' || path[2] != '\\' || n + 4 >= size) return 0;
    for (int i = 3; i < n; i++) if (path[i] == '\\') return 0;
    for (int i = 0; i < 3; i++) out[i] = path[i];
    out[3] = 'B'; out[4] = 'N'; out[5] = 'K'; out[6] = '\\';
    for (int i = 3; i <= n; i++) out[i + 4] = path[i];
    return 1;
}

/* data is written only after the whole file was read and checked, via the caller's staging buffer */
static int load(const char *path, const uint8_t hdr[8], void *data, int len)
{
    uint8_t h[8];
    int fd = va_fs_open(path);
    if (fd < 0) return -1;
    int ok = va_fs_read(fd, h, 8) == 8;
    for (int i = 0; ok && i < 8; i++) ok = h[i] == hdr[i];
    if (ok) ok = va_fs_read(fd, data, len) == len;
    va_fs_close(fd);
    return ok ? 0 : -2;
}

/* from the BNK folder; a file still in the root (older versions) loads too */
int va_bank_load(const char *path, const uint8_t hdr[8], void *data, int len)
{
    char moved[256];
    if (in_folder(path, moved, sizeof moved) && load(moved, hdr, data, len) == 0) return 0;
    return load(path, hdr, data, len);
}

int va_bank_create(const char *path)
{
    char moved[256];
    if (!in_folder(path, moved, sizeof moved)) return va_fs_create(path);
    char folder[8] = { path[0], ':', '\\', 'B', 'N', 'K', 0 };
    va_fs_mkdir(folder);                           /* "exists" is fine */
    return va_fs_create(moved);
}

int va_bank_put(int fd, const void *data, int n) { return va_fs_write(fd, data, n) == n ? 0 : -2; }

int va_bank_commit(int fd, const char *path, int ok)
{
    char moved[256];
    if (va_fs_close(fd) < 0) ok = 0;
    if (ok && in_folder(path, moved, sizeof moved)) va_fs_delete(path);
    return ok ? 0 : -2;
}

int va_bank_open(const char *path)
{
    char moved[256];
    if (in_folder(path, moved, sizeof moved)) {
        int fd = va_fs_open(moved);
        if (fd >= 0) return fd;
    }
    return va_fs_open(path);
}

int va_bank_next(int fd, void *data, int n) { return va_fs_read(fd, data, n); }

void va_bank_delete(const char *path)
{
    char moved[256];
    if (in_folder(path, moved, sizeof moved)) va_fs_delete(moved);
    va_fs_delete(path);
}
void va_bank_close(int fd) { va_fs_close(fd); }

static int save(const char *path, const uint8_t hdr[8], const void *data, int len)
{
    int fd = va_fs_create(path);
    if (fd < 0) return -1;
    int ok = va_fs_write(fd, hdr, 8) == 8 && va_fs_write(fd, data, len) == len;
    if (va_fs_close(fd) < 0) ok = 0;
    return ok ? 0 : -2;
}

/* into the BNK folder (made when missing); the old file in the root goes once the new one is written */
int va_bank_save(const char *path, const uint8_t hdr[8], const void *data, int len)
{
    char moved[256];
    if (!in_folder(path, moved, sizeof moved)) return save(path, hdr, data, len);
    char folder[8] = { path[0], ':', '\\', 'B', 'N', 'K', 0 };
    va_fs_mkdir(folder);                           /* "exists" is fine */
    int r = save(moved, hdr, data, len);
    if (r == 0) va_fs_delete(path);
    return r;
}
