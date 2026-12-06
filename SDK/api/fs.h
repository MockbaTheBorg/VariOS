/* File API (B: = PC card). The bare runtime implements it on its FAT code (bare/instrument_stubs.c, bare/fat.c); PC
 * builds in sdk/host/hostfs.c. The names and the directory entry layout are the ones of VariOS-8's file functions,
 * which the synths were written for. Task context only (va_service): never from render or MIDI code. */
#ifndef VA_FS_H
#define VA_FS_H

#include <stdint.h>

#define VA_SEEK_SET 0
#define VA_SEEK_CUR 1
#define VA_SEEK_END 2

/* Directory entry returned by readdir (one static buffer; "." and ".." are not listed), in VariOS-8's layout.
 * Layout seen on hardware (FSPROBE): u32 slot, u32 next slot, u16 name length, long name at +10, 8.3 name at
 * +0x10A, a name-flag byte at +0x117. It holds no attribute: to find folders, try va_fs_opendir().
 * The volume label is listed too. */
#define VA_DE_NAMELEN(e) ((uint32_t)(e)[8] | (uint32_t)(e)[9] << 8)
#define VA_DE_NAME(e)    ((const char *)(e) + 10)

int va_fs_open(const char *path);                   /* for reading; < 0 = error */
int va_fs_read(int fd, void *buf, int n);           /* bytes read */
int va_fs_seek(int fd, int off, int whence);        /* new position, < 0 = error */
int va_fs_create(const char *path);
int va_fs_write(int fd, const void *buf, int n);
int va_fs_close(int fd);
void *va_fs_opendir(const char *path);              /* path ends with a backslash */
const uint8_t *va_fs_readdir(void *dir);            /* 0 = end */
void va_fs_closedir(void *dir);
void *va_fw_malloc(uint32_t n);
int va_fs_delete(const char *path);                 /* < 0 = error */
int va_fs_mkdir(const char *path);
int va_fs_rmdir(const char *path);

#endif
