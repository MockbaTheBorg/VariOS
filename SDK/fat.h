#ifndef BARE_FAT_H
#define BARE_FAT_H
#include <stdint.h>
/* FAT16 / FAT32 on the PC card (B:) and the internal flash (A:, nand.h), with long names (up to 64 characters, read and written; ASCII, other characters read as "?"). Paths like the SDK's: "B:\BNK\MODPHYS.BNK" ("A:" is the
 * flash, any other letter or none the card; "\" or "/" separate). Up to 4 files open at once; a file open for writing is written in order. Every call returns < 0 on error. */
int fat_open(const char *path);                         /* for reading: a descriptor */
int fat_read(int fd, void *buf, int n);                 /* bytes read, 0 at the end */
int fat_seek(int fd, int offset, int whence);           /* whence 0 set, 1 current, 2 end; returns the new position */
int fat_create(const char *path);                       /* for writing; an existing file is emptied first */
int fat_write(int fd, const void *buf, int n);
int fat_close(int fd);                                  /* a written file gets its size here */
int fat_mkdir(const char *path);                        /* 1 = made, 0 = exists already */
int fat_delete(const char *path);                       /* a file, not a folder */
int fat_rmdir(const char *path);                        /* an empty folder; -2 = not empty */
int fat_patch(const char *path, const void *data, int len);   /* the first len bytes of a file, in place (card launcher settings) */
void *fat_opendir(const char *path);                  /* path ends with a backslash; 0 = no such folder */
const uint8_t *fat_readdir(void *dir);                  /* firmware layout: name length at +8, name at +10; 0 = end */
void fat_closedir(void *dir);
#endif
