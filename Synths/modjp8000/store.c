/* Mod-JP8000 data: B:\ROM\JP8000\JP8000.DAT (jp8000rom.py) and the patch that plays. Integer code only. */
#include "jp.h"
#include "control_tables.h"
#include "fs.h"

#define HEAD 16

const struct jp_tables *jp_tab;
volatile int jp_ready;
volatile uint8_t jp_state;
const char *volatile jp_error = "";
volatile uint8_t jp_patch[JP_PATCH];
volatile int jp_sound = -1;
volatile uint32_t jp_loads, jp_edits;
static const uint8_t *presets;
static volatile int want = 0;

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void fail(const char *why) { jp_error = why; jp_state = JP_ERROR; }

static void load(void)
{
    const uint32_t words = sizeof(struct jp_tables) / 2;
    const uint32_t total = HEAD + sizeof(struct jp_tables) + JP_NPATCHES * JP_PATCH;
    jp_state = JP_LOADING;
    int fd = va_fs_open(JP_DATA_FILE);
    if (fd < 0) { fail("No JP8000.DAT"); return; }
    uint8_t *buf = va_fw_malloc(total);
    if (!buf) { va_fs_close(fd); fail("No memory"); return; }
    uint32_t got = 0;
    while (got < total) {
        int r = va_fs_read(fd, buf + got, (int)(total - got));
        if (r <= 0) break;
        got += (uint32_t)r;
    }
    va_fs_close(fd);
    if (got != total || le32(buf) != 0x3144504Au /* "JPD1" */ || le32(buf + 4) != words ||
        le32(buf + 8) != JP_NPATCHES || le32(buf + 12) != JP_PATCH) {
        fail("Bad JP8000.DAT");
        return;
    }
    jp_tab = (const struct jp_tables *)(const void *)(buf + HEAD);
    presets = buf + HEAD + sizeof(struct jp_tables);
    jp_state = JP_OK;
}

void jp_select(int sound)
{
    if (sound < 0 || sound >= JP_NPATCHES) return;
    if (!presets) { want = sound; return; }
    jp_sound = sound;
    for (int i = 0; i < JP_PATCH; i++) jp_patch[i] = presets[(uint32_t)sound * JP_PATCH + i];
    jp_from_patch();
    jp_edited = 0;
    jp_loads++;
}

void jp_service(void)
{
    static uint8_t tried;
    if (!tried) {
        tried = 1;
        load();
        if (jp_state == JP_OK) {
            jp_select(want);
            jp_ready = 1;
        }
    }
}

int jp_busy(void) { return jp_state == JP_IDLE || jp_state == JP_LOADING; }

void jp_sound_name(int sound, char *out)
{
    if (sound < 0 || sound >= JP_NPATCHES || !presets) {
        const char *s = "---";
        while ((*out++ = *s++)) { }
        return;
    }
    const uint8_t *p = presets + (uint32_t)sound * JP_PATCH;
    int n = JP_NAME;
    for (int i = 0; i < JP_NAME; i++) out[i] = (char)p[i];
    while (n && out[n - 1] == ' ') n--;
    if (p[J_WAVE1] == 3 || p[J_WAVE2] > 2) {
        out[n++] = ' ';
        out[n++] = '~';
    }
    out[n] = 0;
}
