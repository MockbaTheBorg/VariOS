/* Mod-JP8000 user patches and SysEx, in the JP-8000's own format. Integer code only.
 *
 * A message: F0 41 dev 00 06 cmd a a a a data... sum F7, cmd 12 = data set, 11 = data request (then four size bytes
 * instead of data). Addresses count 7 bits to the byte. 01 00 40 00 is the patch of the upper part, the one that plays
 * here; 02 00 00 00 is user patch 1 and each further one lies 02 00 higher. A patch is 240 bytes: the 160 bytes of the
 * patch image, of which the depths of the controller and velocity assignments take two bytes, high bit first.
 *
 * The user bank is B:\SYX\JP8000\USER.syx, those data set messages one after another, so a dump of the original's user
 * patches can be put there. Only user patches are kept when the file is written again. */
#include "jp.h"
#include "tempo.h"
#include "fs.h"
#include "remote_proto.h"
#include "varios.h"

#define USER_DIR    "B:\\SYX\\JP8000"
#define USER_PATH   USER_DIR "\\USER.syx"
#define SAVE_MS     1500                /* after the last data set of a dump */

uint8_t *jp_user;
volatile uint8_t jp_used[JP_NUSER];
volatile uint32_t jp_user_rev;
volatile uint8_t jp_store_state;
volatile uint32_t jp_stored;

static const uint8_t *empty;
static volatile uint8_t dirty, store_req, send_patch;
static volatile uint32_t dirty_ms;
static volatile int user_slot, send_next, send_left;
static char store_name[JP_NAME];
static volatile uint8_t store_named;

/* image byte i is one byte of the message (the others are two) */
char jp_bank_file[JP_MAX_BANKS][32];
volatile int jp_nbanks, jp_bank_cur = -1;
uint8_t *jp_bank_img;
volatile uint8_t jp_bank_used[JP_NUSER];
static volatile int bank_want = -1;
static volatile uint8_t bank_loading, banks_scanned;

static int single(int i) { return i < 0x4A || i == 0x71 || i == 0x73 || i >= 0x9C; }

/* write n message bytes from offset at into a patch image */
static void unpack(volatile uint8_t *image, uint32_t at, const uint8_t *data, uint32_t n)
{
    uint32_t pos = 0;
    for (int i = 0; i < JP_PATCH; i++)
        for (int k = single(i); k < 2; k++, pos++) {        /* k 0 = high bit, 1 = the low seven (or all) */
            if (pos < at || pos - at >= n) continue;
            const uint8_t v = data[pos - at];
            if (single(i)) image[i] = v;
            else if (!k) image[i] = (uint8_t)((image[i] & 0x7F) | (v & 1) << 7);
            else image[i] = (uint8_t)((image[i] & 0x80) | v);
        }
}

/* the data set message of a patch image */
static void message(uint8_t m[JP_SX_MESSAGE], uint32_t address, const volatile uint8_t *image)
{
    static const uint8_t head[6] = { 0xF0, 0x41, 0x10, 0x00, 0x06, 0x12 };
    uint8_t *p = m;
    for (int i = 0; i < 6; i++) *p++ = head[i];
    for (int s = 21; s >= 0; s -= 7) *p++ = (uint8_t)(address >> s & 127);
    for (int i = 0; i < JP_PATCH; i++) {
        const uint8_t v = image[i];
        if (!single(i)) *p++ = v >> 7;
        *p++ = v & 127;
    }
    uint32_t sum = 0;
    for (const uint8_t *q = m + 6; q < p; q++) sum += *q;
    *p++ = (uint8_t)(-sum & 127);
    *p = 0xF7;
}

/* linear addresses: 7 bits to the byte */
#define ADDRESS(a, b, c, d) ((uint32_t)(a) << 21 | (uint32_t)(b) << 14 | (uint32_t)(c) << 7 | (uint32_t)(d))
#define AT_TEMP     ADDRESS(1, 0, 0x40, 0)
#define AT_PERFORM  ADDRESS(1, 0, 0, 0)     /* the performance's common block: key mode, split point, detune, voice assign and the arpeggiator */
#define PERFORM_LEN 0x24
#define AT_PARTS    ADDRESS(1, 0, 0x10, 0)  /* the upper and the lower part's blocks, 0x80 apart: only the transposition (byte 3) */
#define AT_LOWER    ADDRESS(1, 0, 0x42, 0)  /* the lower part's patch */
#define AT_USER     ADDRESS(2, 0, 0, 0)
#define STRIDE      ADDRESS(0, 0, 2, 0)

/* a data set to a patch of a bank (JP_NUSER patches of JP_PATCH bytes at base) */
static void slot_write(uint8_t *base, volatile uint8_t *used, uint32_t address, const uint8_t *data, uint32_t n)
{
    const uint32_t slot = (address - AT_USER) / STRIDE, at = (address - AT_USER) % STRIDE;
    if (slot >= JP_NUSER || !base) return;
    uint8_t *image = base + slot * JP_PATCH;
    if (!used[slot])
        for (int i = 0; i < JP_PATCH; i++) image[i] = empty[i];
    unpack(image, at, data, n);
    used[slot] = 1;
}

static void user_write(uint32_t address, const uint8_t *data, uint32_t n)
{
    slot_write(jp_user, jp_used, address, data, n);
    jp_user_rev++;
}

/* a whole, correct message of the JP-8000 -> its command, address and data; 0 = not one */
static int parse(const uint8_t *m, uint32_t n, int *cmd, uint32_t *address, const uint8_t **data, uint32_t *len)
{
    if (n < 13 || m[0] != 0xF0 || m[1] != 0x41 || m[3] != 0 || m[4] != 0x06 || m[n - 1] != 0xF7) return 0;
    uint32_t sum = 0;
    for (uint32_t i = 6; i < n - 1; i++) {
        if (m[i] > 127) return 0;
        sum += m[i];
    }
    if (sum & 127) return 0;
    *cmd = m[5];
    *address = ADDRESS(m[6], m[7], m[8], m[9]);
    *data = m + 10;
    *len = n - 12;
    return 1;
}

/* switch, mode, beat pattern, range, hold at 17..1B; the tempo in two bytes at 22 */
static void perform(uint32_t at, const uint8_t *data, uint32_t n)
{
    static uint8_t tempo_high;
    static const uint8_t param[5] = { P_ARP, P_ARPMODE, P_ARPPAT, P_ARPRANGE, P_ARPHOLD };
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t o = at + i;
        if (o == 0x10) jp_set(P_KEYMODE, data[i]);
        else if (o == 0x11) jp_set(P_SPLIT, data[i]);
        else if (o == 0x13) jp_set(P_DETUNE, data[i]);
        else if (o == 0x15) jp_set(P_ARPDEST, data[i]);
        else if (o == 0x16) jp_set(P_VASSIGN, data[i]);
        else if (o >= 0x17 && o <= 0x1B) {
            if (o != 0x18 || data[i] < 4) jp_set(param[o - 0x17], data[i]);     /* mode 4 (RPS) is not there */
        } else if (o == 0x22) tempo_high = data[i];
        else if (o == 0x23) va_tempo_set((tempo_high << 7 | data[i]) * 10);
    }
    va_service_wake = 1;
}

void jp_sysex(const uint8_t *m, uint32_t n)
{
    int cmd;
    uint32_t address, len;
    const uint8_t *data;
    if (!jp_ready || !parse(m, n, &cmd, &address, &data, &len)) return;
    if (cmd == 0x12) {
        if (address >= AT_PERFORM && address < AT_PERFORM + PERFORM_LEN) {
            perform(address - AT_PERFORM, data, len);
        } else if (address >= AT_PARTS && address < AT_PARTS + 2 * 0x80) {
            for (uint32_t i = 0; i < len; i++) {
                const uint32_t o = address - AT_PARTS + i;
                if (o == 3) jp_set(P_UTRANS, data[i]);
                else if (o == 0x80 + 3) jp_set(P_LTRANS, data[i]);
            }
        } else if (address >= AT_LOWER && address < AT_LOWER + JP_SX_PATCH) {
            unpack(jp_patch_lo, address - AT_LOWER, data, len);
            jp_from_patch();
            jp_edited = 1;
            jp_edits++;
        } else if (address >= AT_TEMP && address < AT_TEMP + JP_SX_PATCH) {
            unpack(jp_patch, address - AT_TEMP, data, len);
            jp_from_patch();
            jp_edited = 1;
            jp_edits++;
        } else if (address >= AT_USER && address < AT_USER + JP_NUSER * STRIDE) {
            user_write(address, data, len);
            dirty = 1;
            dirty_ms = va_ms();
        }
    } else if (cmd == 0x11 && len == 4) {
        const uint32_t size = ADDRESS(data[0], data[1], data[2], data[3]);
        if (address == AT_TEMP) send_patch = 1;
        else if (address == AT_LOWER) send_patch = 2;
        else if (address >= AT_USER && address < AT_USER + JP_NUSER * STRIDE) {
            const int first = (int)((address - AT_USER) / STRIDE);
            int count = (int)((size + STRIDE - 1) / STRIDE);
            if (count > JP_NUSER - first) count = JP_NUSER - first;
            send_next = first;
            send_left = count;
        }
        va_service_wake = 1;
    }
}

void jp_user_store(int user, const char *name)
{
    if (user < 0 || user >= JP_NUSER) return;
    user_slot = user;
    store_named = name != 0;
    for (int i = 0; name && i < JP_NAME; i++) store_name[i] = name[i] >= 32 && name[i] < 127 ? name[i] : ' ';
    jp_store_state = VSR_SAVE_BUSY;
    store_req = 1;
    va_service_wake = 1;
}

/* the data sets of a SysEx file to the patches of a bank, message by message, whatever else the file holds */
static void read_syx(const char *path, uint8_t *base, volatile uint8_t *used, int user)
{
    int fd = va_fs_open(path);
    if (fd < 0) return;
    static uint8_t buf[512], m[JP_SX_MESSAGE + 8];
    uint32_t n = 0;
    int r;
    if (!user) {                                /* a bank file: "Loading... NN%" */
        const int size = va_fs_seek(fd, 0, VA_SEEK_END);
        va_fs_seek(fd, 0, VA_SEEK_SET);
        va_load_begin(size > 0 ? (uint32_t)size : JP_NUSER * (uint32_t)JP_SX_MESSAGE);
    }
    while ((r = va_fs_read(fd, buf, sizeof buf)) > 0) {
        if (!user) va_load_add((uint32_t)r);
        for (int i = 0; i < r; i++) {
            if (buf[i] == 0xF0) n = 0;
            if (n < sizeof m) m[n] = buf[i];
            n++;
            int cmd;
            uint32_t address, len;
            const uint8_t *data;
            if (buf[i] == 0xF7 && n <= sizeof m && parse(m, n, &cmd, &address, &data, &len) && cmd == 0x12 && address >= AT_USER &&
                address < AT_USER + JP_NUSER * STRIDE) {
                if (user) user_write(address, data, len);
                else slot_write(base, used, address, data, len);
            }
        }
    }
    va_fs_close(fd);
}

void jp_user_load(const uint8_t *init)
{
    empty = init;
    jp_user = va_fw_malloc(JP_NUSER * JP_PATCH);
    if (!jp_user) return;
    read_syx(USER_PATH, 0, 0, 1);
}

/* ---------- bank files: the other .syx files of the folder ---------- */
static int is_syx(const char *name, int len)
{
    if (len < 5 || len > 31) return 0;
    const char *e = name + len - 4;
    return e[0] == '.' && (e[1] | 32) == 's' && (e[2] | 32) == 'y' && (e[3] | 32) == 'x';
}

/* the name a (NUL ended) sorts before b (len characters), upper and lower case alike */
static int name_before(const char *a, const char *b, int len)
{
    for (int i = 0; i < len; i++) {
        if (!a[i]) return 1;
        if ((a[i] | 32) != (b[i] | 32)) return (a[i] | 32) < (b[i] | 32);
    }
    return 0;
}

static int same_name(const char *a, int len, const char *b)
{
    for (int i = 0; i < len; i++)
        if ((a[i] | 32) != (b[i] | 32)) return 0;
    return !b[len];
}

static void scan_banks(void)
{
    banks_scanned = 1;
    void *d = va_fs_opendir(USER_DIR "\\");
    if (!d) return;
    const uint8_t *e;
    int n = 0;
    while ((e = va_fs_readdir(d)) && n < JP_MAX_BANKS) {
        const int len = (int)VA_DE_NAMELEN(e);
        const char *name = VA_DE_NAME(e);
        if (!is_syx(name, len) || same_name(name, len, "USER.syx")) continue;
        int k, at = 0;
        while (at < n && name_before(jp_bank_file[at], name, len)) at++;      /* by name */
        for (k = n; k > at; k--)
            for (int j = 0; j < 32; j++) jp_bank_file[k][j] = jp_bank_file[k - 1][j];
        for (k = 0; k < len; k++) jp_bank_file[at][k] = name[k];
        jp_bank_file[at][len] = 0;
        n++;
    }
    va_fs_closedir(d);
    jp_nbanks = n;
}

void jp_bank_request(int i)
{
    if (i < 0 || i >= jp_nbanks) return;
    bank_want = i;
    va_service_wake = 1;
}

int jp_bank_loading(void) { return bank_want >= 0 || bank_loading; }

static void bank_service(void)
{
    if (!banks_scanned) scan_banks();
    if (bank_want < 0) return;
    const int i = bank_want;
    bank_want = -1;
    bank_loading = 1;
    static uint8_t image[JP_NUSER * JP_PATCH];      /* not from the firmware's heap: the unit's has no room left for it */
    jp_bank_img = image;
    for (int k = 0; k < JP_NUSER; k++) jp_bank_used[k] = 0;
    char path[48 + 8] = USER_DIR "\\";
    int p = 0;
    while (path[p]) p++;
    for (int k = 0; jp_bank_file[i][k]; k++) path[p++] = jp_bank_file[i][k];
    path[p] = 0;
    read_syx(path, jp_bank_img, jp_bank_used, 0);
    jp_bank_cur = i;
    bank_loading = 0;
    int first = 0;
    while (first < JP_NUSER && !jp_bank_used[first]) first++;
    if (first < JP_NUSER) { jp_panic = 1; jp_select(JP_BANK_BASE + first); }
}

static int save(void)
{
    static uint8_t m[JP_SX_MESSAGE];
    va_fs_mkdir("B:\\SYX");                 /* "exists" is fine */
    va_fs_mkdir(USER_DIR);
    int fd = va_fs_create(USER_PATH);
    if (fd < 0) return -1;
    int bad = 0;
    for (uint32_t s = 0; s < JP_NUSER && !bad; s++) {
        if (!jp_used[s]) continue;
        message(m, AT_USER + s * STRIDE, jp_user + s * JP_PATCH);
        bad = va_fs_write(fd, m, sizeof m) != (int)sizeof m;
    }
    return va_fs_close(fd) < 0 || bad ? -1 : 0;
}

static void send(void)
{
    static struct { uint32_t len; uint8_t data[JP_SX_MESSAGE]; } out;
    if (va_tx_midi.pending) return;
    if (send_patch) {
        message(out.data, send_patch == 2 ? AT_LOWER : AT_TEMP, send_patch == 2 ? jp_patch_lo : jp_patch);
        send_patch = 0;
    } else {
        while (send_left > 0 && !jp_used[send_next]) { send_next++; send_left--; }
        if (send_left <= 0) return;
        message(out.data, AT_USER + (uint32_t)send_next * STRIDE, jp_user + (uint32_t)send_next * JP_PATCH);
        send_next++;
        send_left--;
    }
    out.len = sizeof out.data;
    va_tx_midi.cable = 0;
    va_tx_midi.sysex = (struct va_sysex *)(void *)&out;
    va_tx_midi.pending = 1;
}

void jp_user_service(void)
{
    bank_service();
    if (!jp_user) {
        if (store_req) { store_req = 0; jp_store_state = VSR_SAVE_ERROR; }
        return;
    }
    if (store_req) {
        store_req = 0;
        const int s = user_slot;
        uint8_t *image = jp_user + (uint32_t)s * JP_PATCH;
        if (store_named)
            for (int i = 0; i < JP_NAME; i++) jp_patch[i] = (uint8_t)store_name[i];
        for (int i = 0; i < JP_PATCH; i++) image[i] = jp_patch[i];
        jp_used[s] = 1;
        jp_sound = JP_NPATCHES + s;
        jp_edited = 0;
        jp_user_rev++;
        const int bad = save();
        dirty = 0;
        if (!store_req) jp_store_state = bad ? VSR_SAVE_ERROR : VSR_SAVE_OK;
        jp_stored++;
    }
    if (dirty && va_ms() - dirty_ms >= SAVE_MS) {
        dirty = 0;
        if (save()) jp_store_state = VSR_SAVE_ERROR;
    }
    send();
}
