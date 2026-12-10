/* Mod-Virus data: B:\ROM\VIRUS\VIRUS.DAT (virusrom.py) and the sound that plays. Integer code only. */
#include "modvirus.h"
#include "fs.h"
#include "tempo.h"

#define HEAD 32

const int16_t *mv_waves, *mv_shapers;
const uint8_t *mv_patches, *mv_patterns;
volatile int mv_ready;
volatile uint8_t mv_state;
const char *volatile mv_error = "";
volatile uint8_t mv_patch[MV_PATCH];
volatile int mv_sound = -1;
volatile uint32_t mv_loads;
static volatile int want = 0;

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void fail(const char *why) { mv_error = why; mv_state = MV_ERROR; }

static void load(void)
{
    const uint32_t patches = MV_NPATCHES * MV_PATCH;
    const uint32_t waves = (uint32_t)MV_NWAVES * MV_LEVELS * MV_TSIZE * 2u;
    const uint32_t shapers = (uint32_t)MV_NSHAPERS * MV_SHAPE_SIZE * 2u;
    const uint32_t total = HEAD + patches + waves + shapers + MV_NPATTERNS * MV_PATTERN;
    mv_state = MV_LOADING;
    int fd = va_fs_open(MV_DATA_FILE);
    if (fd < 0) { fail("No VIRUS.DAT"); return; }
    uint8_t *buf = va_fw_malloc(total);
    if (!buf) { va_fs_close(fd); fail("No memory"); return; }
    uint32_t got = 0;
    while (got < total) {
        uint32_t n = total - got;
        if (n > 0x8000u) n = 0x8000u;
        int r = va_fs_read(fd, buf + got, (int)n);
        if (r <= 0) break;
        got += (uint32_t)r;
    }
    va_fs_close(fd);
    if (got != total || le32(buf) != 0x31524956u /* "VIR1" */ || le32(buf + 4) != MV_NPATCHES ||
        le32(buf + 8) != MV_NWAVES || le32(buf + 12) != MV_LEVELS || le32(buf + 16) != MV_TSIZE ||
        le32(buf + 20) != MV_NSHAPERS || le32(buf + 24) != MV_SHAPE_SIZE || le32(buf + 28) != MV_NPATTERNS) {
        fail("Bad VIRUS.DAT");
        return;
    }
    mv_patches = buf + HEAD;
    mv_waves = (const int16_t *)(const void *)(buf + HEAD + patches);
    mv_shapers = (const int16_t *)(const void *)(buf + HEAD + patches + waves);
    mv_patterns = buf + HEAD + patches + waves + shapers;
    mv_state = MV_OK;
}

static void take(const uint8_t *p)
{
    for (int i = 0; i < MV_PATCH; i++) mv_patch[i] = p[i] & 127;
    va_tempo_set((63 + mv_patch[B_TEMPO]) * 10);
    mv_from_patch();
    mv_edited = 0;
    mv_loads++;
}

void mv_select(int sound)
{
    if (sound < 0 || sound >= MV_NPATCHES) return;
    mv_user = 0;
    if (!mv_patches) { want = sound; return; }
    mv_sound = sound;
    take(mv_patches + (uint32_t)sound * MV_PATCH);
}

void mv_receive(const uint8_t *p)
{
    if (!mv_patches) return;
    mv_user = 0;
    mv_sound = -1;
    take(p);
}

void mv_service(void)
{
    static uint8_t tried;
    if (!tried) {
        tried = 1;
        load();
        if (mv_state == MV_OK) {
            mv_select(want);
            mv_ready = 1;
        }
    }
}

int mv_busy(void) { return mv_state == MV_IDLE || mv_state == MV_LOADING; }

void mv_patch_name(const volatile uint8_t *p, char *out)
{
    int i = 0;
    for (; i < 10; i++) {
        int c = p[B_NAME + i];
        out[i] = c >= 32 && c < 127 ? (char)c : ' ';
    }
    while (i > 0 && out[i - 1] == ' ') i--;
    out[i] = 0;
}

void mv_sound_name(int sound, char *out)
{
    if (!mv_patches || sound < 0 || sound >= MV_NPATCHES) { out[0] = 0; return; }
    mv_patch_name(mv_patches + (uint32_t)sound * MV_PATCH, out);
}
