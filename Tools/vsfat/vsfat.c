#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "ff.h"
#include "diskio.h"
#include "vsfat.h"

#define SECTOR 512

struct vsfat_file { FIL f; struct vsfat_file *next; };
struct vsfat_dir { DIR d; FILINFO info; };

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int fd = -1, mode;
static LBA_t sectors;
static uint8_t **private_sectors;               /* VSFAT_PRIVATE: the sectors written, by number */
static FATFS fs;
static struct vsfat_file *files;
static __thread char message[300];

const char *vsfat_error(void) { return message; }

static int fail(const char *what, FRESULT r)
{
    static const char *const text[] = { "ok", "disk error", "internal error", "card not ready", "no such file",
        "no such folder", "bad name", "denied, or the card or folder is full", "exists already", "invalid object",
        "write protected", "bad drive", "not mounted", "not a FAT card", "format aborted", "timeout", "locked",
        "out of memory", "too many open files", "invalid argument" };
    snprintf(message, sizeof message, "%s: %s", what, (unsigned)r < sizeof text / sizeof *text ? text[r] : "error");
    return -1;
}

/* ---------- the image as FatFs's disk ---------- */

DSTATUS disk_initialize(BYTE drv) { (void)drv; return fd < 0 ? STA_NOINIT : 0; }
DSTATUS disk_status(BYTE drv) { (void)drv; return fd < 0 ? STA_NOINIT : 0; }

DRESULT disk_read(BYTE drv, BYTE *buf, LBA_t at, UINT n)
{
    (void)drv;
    if (at + n > sectors) return RES_PARERR;
    if (pread(fd, buf, (size_t)n * SECTOR, (off_t)at * SECTOR) != (ssize_t)n * SECTOR) return RES_ERROR;
    if (private_sectors)
        for (UINT i = 0; i < n; i++)
            if (private_sectors[at + i]) memcpy(buf + (size_t)i * SECTOR, private_sectors[at + i], SECTOR);
    return RES_OK;
}

DRESULT disk_write(BYTE drv, const BYTE *buf, LBA_t at, UINT n)
{
    (void)drv;
    if (at + n > sectors) return RES_PARERR;
    if (!private_sectors)
        return pwrite(fd, buf, (size_t)n * SECTOR, (off_t)at * SECTOR) == (ssize_t)n * SECTOR ? RES_OK : RES_ERROR;
    for (UINT i = 0; i < n; i++) {
        uint8_t **s = &private_sectors[at + i];
        if (!*s && !(*s = malloc(SECTOR))) return RES_ERROR;
        memcpy(*s, buf + (size_t)i * SECTOR, SECTOR);
    }
    return RES_OK;
}

DRESULT disk_ioctl(BYTE drv, BYTE cmd, void *buf)
{
    (void)drv;
    if (cmd == GET_SECTOR_COUNT) *(LBA_t *)buf = sectors;
    else if (cmd == GET_SECTOR_SIZE) *(WORD *)buf = SECTOR;
    else if (cmd == GET_BLOCK_SIZE) *(DWORD *)buf = 1;
    return RES_OK;
}

static DWORD fat_time(time_t t)
{
    struct tm m;
    localtime_r(&t, &m);
    int year = m.tm_year < 80 ? 0 : m.tm_year - 80;
    return (DWORD)year << 25 | (DWORD)(m.tm_mon + 1) << 21 | (DWORD)m.tm_mday << 16 | m.tm_hour << 11 | m.tm_min << 5 | m.tm_sec / 2;
}

DWORD get_fattime(void) { return fat_time(time(NULL)); }

/* ---------- open and close ---------- */

static void release(void)
{
    if (private_sectors) {
        for (LBA_t i = 0; i < sectors; i++) free(private_sectors[i]);
        free(private_sectors);
        private_sectors = NULL;
    }
    if (fd >= 0) close(fd);
    fd = -1;
}

int vsfat_open(const char *image, int how)
{
    pthread_mutex_lock(&lock);
    mode = how;
    struct stat st;
    fd = open(image, (how == VSFAT_WRITE ? O_RDWR : O_RDONLY) | O_CLOEXEC);
    if (fd < 0 || fstat(fd, &st)) snprintf(message, sizeof message, "%s: %s", image, strerror(errno));
    else if (how != VSFAT_PEEK && flock(fd, (how == VSFAT_WRITE ? LOCK_EX : LOCK_SH) | LOCK_NB))
        snprintf(message, sizeof message, "%s is in use (Vemu, the PC program or a card tool has it open)", image);
    else {
        sectors = (LBA_t)(st.st_size / SECTOR);
        if (how == VSFAT_PRIVATE && !(private_sectors = calloc(sectors, sizeof *private_sectors)))
            snprintf(message, sizeof message, "out of memory");
        else {
            FRESULT r = f_mount(&fs, "", 1);
            if (r == FR_OK) return 0;
            fail(image, r);
        }
    }
    release();
    pthread_mutex_unlock(&lock);
    return -1;
}

void vsfat_close(void)
{
    if (fd < 0) return;
    while (files) vsfat_fclose(files);
    f_unmount("");
    if (mode == VSFAT_WRITE) fsync(fd);
    release();
    pthread_mutex_unlock(&lock);
}

/* ---------- names and folders ---------- */

static void fill(struct vsfat_stat *st, const FILINFO *i)
{
    struct tm m = { .tm_year = (i->fdate >> 9) + 80, .tm_mon = ((i->fdate >> 5) & 15) - 1, .tm_mday = i->fdate & 31,
                    .tm_hour = i->ftime >> 11, .tm_min = (i->ftime >> 5) & 63, .tm_sec = (i->ftime & 31) * 2, .tm_isdst = -1 };
    st->size = i->fsize;
    st->mtime = mktime(&m);
    st->dir = (i->fattrib & AM_DIR) != 0;
}

int vsfat_stat(const char *path, struct vsfat_stat *st)
{
    if (!*path) { st->size = 0; st->mtime = 0; st->dir = 1; return 0; }
    FILINFO i;
    FRESULT r = f_stat(path, &i);
    if (r) return fail(path, r);
    fill(st, &i);
    return 0;
}

struct vsfat_dir *vsfat_opendir(const char *path)
{
    struct vsfat_dir *d = calloc(1, sizeof *d);
    FRESULT r = d ? f_opendir(&d->d, path) : FR_NOT_ENOUGH_CORE;
    if (r) { fail(path, r); free(d); return NULL; }
    return d;
}

const char *vsfat_readdir(struct vsfat_dir *d, struct vsfat_stat *st)
{
    if (f_readdir(&d->d, &d->info) || !d->info.fname[0]) return NULL;
    if (st) fill(st, &d->info);
    return d->info.fname;
}

void vsfat_closedir(struct vsfat_dir *d)
{
    if (!d) return;
    f_closedir(&d->d);
    free(d);
}

/* ---------- files ---------- */

struct vsfat_file *vsfat_fopen(const char *path, const char *how)
{
    BYTE flags = how[0] == 'w' ? FA_CREATE_ALWAYS | FA_WRITE : FA_READ;
    if (strchr(how, '+')) flags |= FA_READ | FA_WRITE;
    struct vsfat_file *f = calloc(1, sizeof *f);
    FRESULT r = f ? f_open(&f->f, path, flags) : FR_NOT_ENOUGH_CORE;
    if (r) { fail(path, r); free(f); return NULL; }
    f->next = files;
    files = f;
    return f;
}

long vsfat_fread(struct vsfat_file *f, void *buf, long n)
{
    UINT done = 0;
    FRESULT r = f_read(&f->f, buf, (UINT)n, &done);
    return r ? fail("read", r) : (long)done;
}

long vsfat_fwrite(struct vsfat_file *f, const void *buf, long n)
{
    UINT done = 0;
    FRESULT r = f_write(&f->f, buf, (UINT)n, &done);
    if (r) return fail("write", r);
    if (done != (UINT)n) { snprintf(message, sizeof message, "the card is full"); return -1; }
    return (long)done;
}

long long vsfat_fseek(struct vsfat_file *f, long long offset, int whence)
{
    long long at = offset + (whence == SEEK_CUR ? (long long)f_tell(&f->f) : whence == SEEK_END ? (long long)f_size(&f->f) : 0);
    if (at < 0) return -1;
    FRESULT r = f_lseek(&f->f, (FSIZE_t)at);
    return r ? fail("seek", r) : (long long)f_tell(&f->f);
}

int vsfat_fclose(struct vsfat_file *f)
{
    for (struct vsfat_file **p = &files; *p; p = &(*p)->next)
        if (*p == f) { *p = f->next; break; }
    FRESULT r = f_close(&f->f);
    free(f);
    return r ? fail("close", r) : 0;
}

/* ---------- whole operations ---------- */

int vsfat_mkdirs(const char *path)
{
    char *p = strdup(path);
    FRESULT r = FR_OK;
    for (char *s = p; *p && r == FR_OK; s++) {
        if (*s && *s != '/') continue;
        char was = *s;
        *s = 0;
        r = f_mkdir(p);
        if (r == FR_EXIST) r = FR_OK;
        *s = was;
        if (!was) break;
    }
    free(p);
    return r ? fail(path, r) : 0;
}

int vsfat_remove(const char *path)
{
    FRESULT r = f_unlink(path);
    return r ? fail(path, r) : 0;
}

int vsfat_rename(const char *from, const char *to)
{
    FRESULT r;
    if (!strcasecmp(from, to)) {                /* FAT sees one name: by way of another */
        char tmp[600];
        snprintf(tmp, sizeof tmp, "%s.recase", from);
        r = f_rename(from, tmp);
        if (r == FR_OK) r = f_rename(tmp, to);
    } else {
        r = f_rename(from, to);
    }
    return r ? fail(from, r) : 0;
}

int vsfat_get(const char *path, const char *host)
{
    struct vsfat_file *f = vsfat_fopen(path, "rb");
    if (!f) return -1;
    FILE *out = fopen(host, "wb");
    char buf[65536];
    long n = 0;
    int r = 0;
    if (!out) r = -1;
    while (!r && (n = vsfat_fread(f, buf, sizeof buf)) > 0) r = fwrite(buf, 1, (size_t)n, out) == (size_t)n ? 0 : -1;
    if (out && fclose(out)) r = -1;
    if (r) snprintf(message, sizeof message, "%s: %s", host, strerror(errno));
    vsfat_fclose(f);
    return r || n < 0 ? -1 : 0;
}

int vsfat_put(const char *host, const char *path)
{
    FILE *in = fopen(host, "rb");
    struct stat st;
    if (!in || fstat(fileno(in), &st)) {
        snprintf(message, sizeof message, "%s: %s", host, strerror(errno));
        if (in) fclose(in);
        return -1;
    }
    char *folder = strdup(path), *slash = strrchr(folder, '/');
    int r = 0;
    if (slash) { *slash = 0; r = vsfat_mkdirs(folder); }
    free(folder);
    struct vsfat_file *f = r ? NULL : vsfat_fopen(path, "wb");
    char buf[65536];
    size_t n;
    if (!f) r = -1;
    while (!r && (n = fread(buf, 1, sizeof buf, in)) > 0) r = vsfat_fwrite(f, buf, (long)n) < 0 ? -1 : 0;
    if (!r && ferror(in)) { snprintf(message, sizeof message, "%s: %s", host, strerror(errno)); r = -1; }
    if (f && vsfat_fclose(f)) r = -1;
    fclose(in);
    if (!r) {
        DWORD t = fat_time(st.st_mtime);
        FILINFO i = { .fdate = (WORD)(t >> 16), .ftime = (WORD)t };
        f_utime(path, &i);
    }
    return r;
}
