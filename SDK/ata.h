#ifndef BARE_ATA_H
#define BARE_ATA_H
#include <stdint.h>
/* PC card in ATA mode (task file at 0xB4000000, area 5, memory mapped, as the card loader uses it). board_init switches the card off
 * (PDTRA); ata_init powers it up again, as OS 1.07 does. 0 = ok. */
void ata_init(void);                                /* power the card up and configure it (about 1.1 s); needed once after board_init */
int ata_read(uint32_t lba, uint8_t *buf);           /* one 512-byte sector */
int ata_write(uint32_t lba, const uint8_t *buf);
#define ATA_MANY_MAX 128                            /* sectors per command in the _many calls (they split longer runs) */
int ata_read_many(uint32_t lba, uint8_t *buf, unsigned count);              /* count sectors from lba on */
int ata_write_many(uint32_t lba, const uint8_t *buf, unsigned count);
#endif
