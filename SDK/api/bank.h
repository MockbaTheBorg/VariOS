/* Preset bank file on the card (fs.h).
 * Task context only (va_service): never from render or MIDI code. Integer code only. */
#ifndef VA_BANK_H
#define VA_BANK_H

#include <stdint.h>

/* 0 = ok. The file must start with the 8 bytes of hdr and hold exactly len more bytes.
 * A bank named in a drive's root ("B:\\MODARP.bnk") is kept in that drive's BNK folder ("B:\\BNK\\MODARP.bnk"):
 * load also finds it in the root (files of older versions), save moves it out of there. */
int va_bank_load(const char *path, const uint8_t hdr[8], void *data, int len);
int va_bank_save(const char *path, const uint8_t hdr[8], const void *data, int len);

/* A file of any length, read piece by piece (BNK folder first, then the root). open: >= 0, or -1. */
int va_bank_open(const char *path);
int va_bank_next(int fd, void *data, int n);        /* bytes read */
void va_bank_close(int fd);
void va_bank_delete(const char *path);  /* from the BNK folder and the root */

/* A file written piece by piece, into the BNK folder as va_bank_save() does. create: >= 0, or -1. put: 0 = ok.
 * commit closes the file; with ok (every put was) the copy in the root goes. 0 = saved. */
int va_bank_create(const char *path);
int va_bank_put(int fd, const void *data, int n);
int va_bank_commit(int fd, const char *path, int ok);

#endif
