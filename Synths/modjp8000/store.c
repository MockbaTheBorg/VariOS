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
const uint16_t *jp_arp_first;           /* JP_NPATTERNS + 1 event numbers */
const uint8_t *jp_arp_events, *jp_arp_names;
static volatile int want = 0;

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void fail(const char *why) { jp_error = why; jp_state = JP_ERROR; }

static void load(void)
{
    const uint32_t words = sizeof(struct jp_tables) / 2;
    const uint32_t fixed = HEAD + sizeof(struct jp_tables) + JP_NPATCHES * JP_PATCH;
    const uint32_t first = (JP_NPATTERNS + 1) * 2, names = JP_NPATTERNS * JP_PATTERN_NAME;
    const uint32_t total = fixed + first + JP_MAX_EVENTS * 4 + names;       /* the most it can be */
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
    const uint16_t *arp = (const uint16_t *)(const void *)(buf + fixed);
    const uint32_t events = got >= fixed + first ? arp[JP_NPATTERNS] : 0;
    if (!events || events > JP_MAX_EVENTS || got != fixed + first + events * 4 + names ||
        le32(buf) != 0x3244504Au /* "JPD2" */ || le32(buf + 4) != words ||
        le32(buf + 8) != JP_NPATCHES || le32(buf + 12) != JP_PATCH) {
        fail("Bad JP8000.DAT");
        return;
    }
    jp_tab = (const struct jp_tables *)(const void *)(buf + HEAD);
    presets = buf + HEAD + sizeof(struct jp_tables);
    jp_arp_first = arp;
    jp_arp_events = buf + fixed + first;
    jp_arp_names = jp_arp_events + events * 4;
    jp_user_load(presets + (JP_NPATCHES - 1) * JP_PATCH);
    jp_state = JP_OK;
}

static const uint8_t *stored(int sound)
{
    return sound < JP_NPATCHES ? presets + (uint32_t)sound * JP_PATCH : jp_user + (uint32_t)(sound - JP_NPATCHES) * JP_PATCH;
}

int jp_sound_used(int sound)
{
    if (sound < 0 || sound >= JP_NPATCHES + JP_NUSER || !presets) return 0;
    return sound < JP_NPATCHES || (jp_user && jp_used[sound - JP_NPATCHES]);
}

void jp_select(int sound)
{
    if (sound < 0 || sound >= JP_NPATCHES + JP_NUSER) return;
    if (!presets) { want = sound; return; }
    if (!jp_sound_used(sound)) return;
    const uint8_t *from = stored(sound);
    jp_sound = sound;
    for (int i = 0; i < JP_PATCH; i++) jp_patch[i] = from[i];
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
            jp_select(jp_sound_used(want) ? want : 0);
            jp_ready = 1;
        }
    }
    if (jp_ready) jp_user_service();
}

int jp_busy(void) { return jp_state == JP_IDLE || jp_state == JP_LOADING; }

void jp_sound_name(int sound, char *out)
{
    if (sound != jp_sound && !jp_sound_used(sound)) {
        const char *s = "---";
        while ((*out++ = *s++)) { }
        return;
    }
    /* the playing sound by its own bytes: an edit or a dump may have changed them */
    const uint8_t *p = sound == jp_sound ? (const uint8_t *)jp_patch : stored(sound);
    int n = JP_NAME;
    for (int i = 0; i < JP_NAME; i++) out[i] = (char)p[i];
    while (n && out[n - 1] == ' ') n--;
    if (p[J_WAVE1] == 3 || p[J_WAVE2] > 2) {
        out[n++] = ' ';
        out[n++] = '~';
    }
    out[n] = 0;
}
