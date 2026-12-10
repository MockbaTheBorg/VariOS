/* Mod-Nord data: B:\ROM\NORD\NORD.DAT (nordrom.py) and the sound that plays. Integer code only. */
#include "modnord.h"
#include "fs.h"

#define HEAD 16

const uint8_t *mn_patches;
volatile int mn_ready;
volatile int mn_npatches = MN_NPATCHES;
volatile uint8_t mn_state;
const char *volatile mn_error = "";
volatile uint8_t mn_patch[MN_PATCH];
volatile int mn_sound = -1;
volatile uint32_t mn_loads;
static volatile int want = 0;

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void fail(const char *why) { mn_error = why; mn_state = MN_ERROR; }

static void load(void)
{
    uint8_t head[HEAD];
    mn_state = MN_LOADING;
    int fd = va_fs_open(MN_DATA_FILE);
    if (fd < 0) { fail("No NORD.DAT"); return; }
    if (va_fs_read(fd, head, HEAD) != HEAD) { va_fs_close(fd); fail("Bad NORD.DAT"); return; }
    const uint32_t n = le32(head + 4);
    if (le32(head) != 0x3144524Eu /* "NRD1" */ || n < MN_NPATCHES || n > MN_MAX_BANKS * MN_PER_BANK ||
        n % MN_PER_BANK || le32(head + 8) != MN_PATCH) {
        va_fs_close(fd);
        fail("Bad NORD.DAT");
        return;
    }
    const uint32_t total = HEAD + n * MN_PATCH;
    uint8_t *buf = va_fw_malloc(total);
    if (!buf) { va_fs_close(fd); fail("No memory"); return; }
    va_fs_close(fd);                    /* read the whole file again from its start, as before the header was looked at first */
    fd = va_fs_open(MN_DATA_FILE);
    if (fd < 0) { fail("No NORD.DAT"); return; }
    uint32_t got = 0;
    while (got < total) {
        int r = va_fs_read(fd, buf + got, (int)(total - got));
        if (r <= 0) break;
        got += (uint32_t)r;
    }
    va_fs_close(fd);
    if (got != total) {
        fail("Bad NORD.DAT");
        return;
    }
    mn_npatches = (int)n;
    mn_patches = buf + HEAD;
    mn_state = MN_OK;
}

static void take(const uint8_t *p)
{
    for (int i = 0; i < MN_PATCH; i++) mn_patch[i] = p[i];
    mn_from_patch();
    mn_edited = 0;
    mn_loads++;
}

void mn_select(int sound)
{
    if (sound < 0 || sound >= mn_npatches) return;
    mn_user = 0;
    if (!mn_patches) { want = sound; return; }
    mn_sound = sound;
    take(mn_patches + (uint32_t)sound * MN_PATCH);
}

void mn_receive(const uint8_t *p)
{
    if (!mn_patches) return;
    mn_user = 0;
    mn_sound = -1;
    take(p);
}

void mn_service(void)
{
    static uint8_t tried;
    if (!tried) {
        tried = 1;
        load();
        if (mn_state == MN_OK) {
            mn_select(want);
            mn_ready = 1;
        }
    }
}

int mn_busy(void) { return mn_state == MN_IDLE || mn_state == MN_LOADING; }

/* Nord Lead sounds have no names: bank letter and program number as the original shows them */
void mn_sound_name(int sound, char *out)
{
    if (sound < 0 || sound >= mn_npatches) {
        const char *s = "SysEx";
        while ((*out++ = *s++)) { }
        return;
    }
    int program = sound % MN_PER_BANK + 1;
    out[0] = 'N';
    out[1] = 'o';
    out[2] = 'r';
    out[3] = 'd';
    out[4] = ' ';
    out[5] = (char)('A' + sound / MN_PER_BANK);   /* E onward: Tools/rom/jmj */
    out[6] = (char)('0' + program / 10);
    out[7] = (char)('0' + program % 10);
    out[8] = 0;
}
