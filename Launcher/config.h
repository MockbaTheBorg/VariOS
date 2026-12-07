/* The remembered program: one data sector of launcher.cfg, a 512-byte file made on the PC.
 *
 *     0  "VARIOS-LAUNCHER1"
 *    16  file name of the program, 0 terminated
 *   504  "MENU": a program asked to come back to the menu ("Reset unit", bare/instrument_stubs.c); cleared when seen
 *
 * Only that sector is ever written: no FAT or folder changes. The loader has no file write, so the sector is written
 * with plain ATA commands. Before writing, the sector is read with our own commands and must be byte for byte what
 * the loader reads there, and must start with the magic text. Included by main.c. */
#define CONFIG_FILE "launcher.cfg"      /* matched in any case */
#define CONFIG_MAGIC "VARIOS-LAUNCHER1"
#define MAGIC_SIZE 16
#define SECTOR 512

enum { SAVE_OK, SAVE_NO_CARD, SAVE_NO_MAGIC, SAVE_READ_DIFFERS, SAVE_WRITE_FAILED, SAVE_VERIFY_FAILED };

#define ATA_BUSY 0x80
#define ATA_READY 0x40
#define ATA_FAULT 0x20
#define ATA_DRQ 0x08
#define ATA_ERROR 0x01

/* first sector of the file in a folder entry, 0 if it is shorter than a sector */
static uint32_t config_sector(const uint8_t *entry)
{
    uint32_t cluster = entry[26] | entry[27] << 8 | (uint32_t)(entry[20] | entry[21] << 8) << 16;
    uint32_t size = entry[28] | entry[29] << 8 | (uint32_t)(entry[30] | entry[31] << 8) << 16;
    if (cluster < 2 || size < SECTOR)
        return 0;
    return FS_DATA_START + (cluster - 2) * FS_CLUSTER_SIZE;
}

static int has_magic(const uint8_t *data)
{
    for (int i = 0; i < MAGIC_SIZE; i++)
        if (data[i] != (uint8_t)CONFIG_MAGIC[i])
            return 0;
    return 1;
}

#define MENU_AT 504
/* the card must be mounted; returns 1 when the menu mark is there */
static int config_read(uint32_t sector, char name[NAME_SIZE])
{
    const uint8_t *data = read_sector(DIR_FS, sector);
    name[0] = 0;
    if (!data || !has_magic(data))
        return 0;
    memcpy(name, data + MAGIC_SIZE, NAME_SIZE);
    name[NAME_SIZE - 1] = 0;
    return data[MENU_AT] == 'M' && data[MENU_AT + 1] == 'E' && data[MENU_AT + 2] == 'N' && data[MENU_AT + 3] == 'U';
}

/* Wait until not busy and all `want` bits are set. 0 on error or after about 2 s. */
static int ata_wait(uint8_t want)
{
    for (int i = 0; i < 200000; i++) {
        uint8_t status = ata_status();
        if (!(status & ATA_BUSY)) {
            if (status & (ATA_ERROR | ATA_FAULT))
                return 0;
            if ((status & want) == want)
                return 1;
        }
        delay_ns(10000);
    }
    return 0;
}

static int ata_command(uint32_t sector, uint8_t command)
{
    if (!ata_wait(ATA_READY))
        return 0;
    ata_put(6, 0xE0 | (sector >> 24 & 15));      /* LBA, device 0 */
    ata_put(2, 1);
    ata_put(3, sector);
    ata_put(4, sector >> 8);
    ata_put(5, sector >> 16);
    ata_put(7, command);
    delay_ns(10000);
    return ata_wait(ATA_DRQ);
}

static int ata_read(uint32_t sector, uint8_t *data)
{
    if (!ata_command(sector, 0x20))
        return 0;
    for (int i = 0; i < SECTOR; i += 2) {
        uint16_t word = ata_get_word();
        data[i] = (uint8_t)word;
        data[i + 1] = (uint8_t)(word >> 8);
    }
    return ata_wait(ATA_READY);
}

static int ata_write(uint32_t sector, const uint8_t *data)
{
    if (!ata_command(sector, 0x30))
        return 0;
    for (int i = 0; i < SECTOR; i += 2)
        ata_put_word((uint16_t)(data[i] | data[i + 1] << 8));
    delay_ns(10000);
    return ata_wait(ATA_READY);
}

static int same_sector(const uint8_t *a, const uint8_t *b)
{
    for (int i = 0; i < SECTOR; i++)
        if (a[i] != b[i])
            return 0;
    return 1;
}

static int config_save_mounted(uint32_t sector, const char *name)
{
    uint8_t loader[SECTOR], ours[SECTOR], wanted[SECTOR];
    const uint8_t *data = read_sector(DIR_FS, sector);
    if (!data)
        return SAVE_NO_CARD;
    memcpy(loader, data, SECTOR);
    if (!has_magic(loader))
        return SAVE_NO_MAGIC;
    if (!ata_read(sector, ours) || !same_sector(loader, ours))
        return SAVE_READ_DIFFERS;
    memset(wanted, 0, SECTOR);
    memcpy(wanted, CONFIG_MAGIC, MAGIC_SIZE);
    for (int i = 0; i < NAME_SIZE - 1 && name[i]; i++)
        wanted[MAGIC_SIZE + i] = (uint8_t)name[i];
    if (!ata_write(sector, wanted))
        return SAVE_WRITE_FAILED;
    if (!ata_read(sector, ours) || !same_sector(wanted, ours))
        return SAVE_VERIFY_FAILED;
    return SAVE_OK;
}

static int config_save(uint32_t sector, const char *name)
{
    if (!card_mount(CARD) || !card_root(CARD))
        return SAVE_NO_CARD;
    int result = config_save_mounted(sector, name);
    card_close();
    return result;
}
