#ifndef BARE_NAND_H
#define BARE_NAND_H
#include <stdint.h>
/* The internal flash, drive A:: a 32 MB SmartMedia-type NAND chip (512-byte pages + 16 spare bytes, 32 pages a block,
 * 2048 blocks in two zones of 1024) behind the translation layer Roland's loader and OS use: 2000 logical blocks of
 * 32 sectors (64,000 sectors, the drive's image), each found by the address field in its spare area. A rewritten
 * block goes into a free block of its zone, then the old one is erased. Sectors as ata.h: 0 = ok. */
int nand_present(void);                             /* 1: the chip answered and its blocks were read (the first call does it) */
int nand_read_many(uint32_t lba, uint8_t *buf, unsigned count);
int nand_write_many(uint32_t lba, const uint8_t *buf, unsigned count);
#define NAND_SECTORS 64000u
#endif
