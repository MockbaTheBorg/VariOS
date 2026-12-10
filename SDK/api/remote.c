/* See remote.h and remote_proto.h. Integer code only; platform independent (the unit, the PC simulator and
 * the tests share it). */
#include "remote.h"

/* the runtime's LEDs (varios.h; weak: the PC host has none) */
void va_leds(uint8_t out[5]) __attribute__((weak));

/* patch.c's Home knob assignment (weak: a synth without patch.c refuses KNOBS sets) */
int va_patch_knob(int k) __attribute__((weak));
void va_patch_set_knob(int k, int param) __attribute__((weak));

/* tempo.c; weak: instruments without it */
int va_tempo_used(void) __attribute__((weak));
int va_tempo_setting(void) __attribute__((weak));
void va_tempo_set(int v10) __attribute__((weak));
int va_tempo_source(void) __attribute__((weak));

static const struct va_remote_def *R;
static uint8_t staging[VA_REMOTE_MAX_PARAMS];
static uint8_t *out_p;
static int out_n, overflow;

void va_remote_init(const struct va_remote_def *def)
{
    R = def;
    for (int i = 0; i < R->nparams; i++) staging[i] = R->ui->params[i].def;
}

static void put(int b)
{
    if (out_n < VSR_MAX_REPLY - 1) out_p[out_n++] = (uint8_t)(b & 0x7F);
    else overflow = 1;
}
static void put_str(const char *s) { while (*s) put(*s++); put(0); }
/* at most VSR_STR_MAX characters: the end of a long path says more than its start */
static void put_tail(const char *s)
{
    int n = 0;
    while (s[n]) n++;
    for (int i = n > VSR_STR_MAX ? n - VSR_STR_MAX : 0; i < n; i++) put(s[i] & 0x7F ? s[i] : '?');
    put(0);
}
static void put14(uint32_t v) { put((int)v); put((int)(v >> 7)); }
static int ix(const uint8_t *a) { return a[0] | a[1] << 7; }       /* a parameter index (u14) */
static void put28(uint32_t v) { put14(v); put14(v >> 14); }
static void put_name(const char *name) { for (int i = 0; i < VSR_NAME_LEN; i++) put(name[i] ? name[i] : ' '); }

static uint32_t mix(uint32_t h, int b) { return (h ^ (uint32_t)(b & 255)) * 16777619u; }

/* revision numbers are hashes: any change made anywhere (panel, MIDI, here) shows up */
static uint32_t patch_rev(void)
{
    char name[VSR_NAME_LEN];
    int slot = 0;
    R->current(name, &slot);
    uint32_t h = mix(mix(2166136261u, slot), *R->ui->edited);
    for (int i = 0; i < VSR_NAME_LEN; i++) h = mix(h, name[i]);
    for (int i = 0; i < R->nparams; i++) h = mix(h, R->ui->value[i]);
    return h & 0x0FFFFFFF;
}

/* Hash of one user slot's name and values. */
static uint32_t slot_hash(int u)
{
    char name[VSR_NAME_LEN];
    uint8_t v[VA_REMOTE_MAX_PARAMS];
    uint32_t h = 2166136261u;
    R->get_patch(R->nfactory + u, name, v);
    for (int i = 0; i < VSR_NAME_LEN; i++) h = mix(h, name[i]);
    for (int i = 0; i < R->nparams; i++) h = mix(h, v[i]);
    return h;
}

/* The PC asks every 100 ms. Hashing the whole bank each time (128 patches) took the MIDI task long enough to
 * make the audio stutter while notes played. So only a few slots are read per call, round robin; a change made
 * on the panel shows after at most nuser / BANK_SLICE calls. Changes made through this protocol rescan their
 * slot at once. */
#define BANK_SLICE 4
#define BANK_MAX   256
static uint32_t slot_sum[BANK_MAX];
static int slot_next, slots_init;

static void bank_touch(int u) { if (slots_init && u >= 0 && u < R->nuser && u < BANK_MAX) slot_sum[u] = slot_hash(u); }

int va_patch_bank_rev(void) __attribute__((weak));      /* patch.c: another user bank opened */
int va_patch_factory_rev(void) __attribute__((weak));   /* patch.c: the Factory bank read or changed */
int va_patch_bank_open(void) __attribute__((weak));     /* patch.c: the open user bank */
void va_patch_bank_select(int i) __attribute__((weak));
int va_patch_factory_open(int on) __attribute__((weak));   /* patch.c: the Factory bank takes saves (0: refused) */
void va_patch_store_factory(int slot, const char *name) __attribute__((weak));

static uint32_t bank_rev(void)
{
    int n = R->nuser < BANK_MAX ? R->nuser : BANK_MAX;
    uint32_t h = 2166136261u;
    if (va_patch_bank_rev) h = (h ^ (uint32_t)va_patch_bank_rev()) * 16777619u;
    if (!slots_init) {
        for (int u = 0; u < n; u++) slot_sum[u] = slot_hash(u);
        slots_init = 1;
    } else {
        for (int k = 0; k < BANK_SLICE && n; k++) {
            if (slot_next >= n) slot_next = 0;
            slot_sum[slot_next] = slot_hash(slot_next);
            slot_next++;
        }
    }
    for (int u = 0; u < n; u++) h = (h ^ slot_sum[u]) * 16777619u;
    return h & 0x0FFFFFFF;
}

static int clamp_value(int p, int v)
{
    int max = va_param_max(&R->ui->params[p]);
    return v > max ? max : v;
}

static int str_size(const char *s) { int n = 0; while (s[n] && n < VSR_STR_MAX) n++; return n + 1; }

/* file and preset browser; returns 0 to refuse */
static int browse(const struct va_remote_browser *B, int cmd, const uint8_t *a, int n)
{
    struct va_remote_browse b;
    B->status(&b);
    int first = n >= 2 ? a[0] | a[1] << 7 : 0;
    switch (cmd) {
    case VSR_BROWSE:
        put14(b.rev); put14((uint32_t)b.nentries); put14((uint32_t)b.npresets); put14((uint32_t)b.preset);
        put(b.state); put(b.percent); put28(b.used_kb); put28(b.total_kb);
        put_tail(b.dir); put_tail(b.file); put_tail(b.error);
        return 1;
    case VSR_ENTRIES:
    case VSR_PRESETS: {
        int total = cmd == VSR_ENTRIES ? b.nentries : b.npresets;
        if (n != 2 || first > total) return 0;
        put14((uint32_t)first);
        int at = out_n;
        put(0);                                         /* the count, filled in below */
        int count = 0;
        for (int i = first; i < total && count < 127; i++, count++) {
            if (cmd == VSR_ENTRIES) {
                int is_dir = 0;
                const char *name = B->entry(i, &is_dir);
                if (!name || out_n + 2 + str_size(name) >= VSR_MAX_REPLY - 2) break;
                put(is_dir);
                put_tail(name);
            } else {
                char name[24];
                int bank = 0, program = 0;
                name[0] = 0;
                B->preset(i, name, &bank, &program);
                if (out_n + 4 + str_size(name) >= VSR_MAX_REPLY - 2) break;
                put14((uint32_t)bank);
                put(program);
                put_tail(name);
            }
        }
        if (!overflow) out_p[at] = (uint8_t)count;
        return 1;
    }
    case VSR_OPEN:
        if (n != 2 || first >= b.nentries) return 0;
        B->open(first);
        return 1;
    case VSR_SELECT:
        if (n != 2 || first >= b.npresets) return 0;
        B->select(first);
        return 1;
    case VSR_DRIVE:
        if (n != 1 || a[0] > 1) return 0;
        B->drive(a[0]);
        return 1;
    case VSR_SAVE:
        if (n) return 0;
        B->save();
        return 1;
    case VSR_WRITE:
        if (!B->write || n != 2 + VSR_NAME_LEN) return 0;
        B->write(a[0] | a[1] << 7, (const char *)a + 2);
        return 1;
    }
    return 0;
}

/* a PANEL action as the raw packet the front panel sends (panel.h) */
static uint32_t panel_raw(int kind, int arg)
{
    uint32_t a, b, c = 0, cmd;
    if (kind == VSR_PANEL_PRESS || kind == VSR_PANEL_RELEASE) {
        cmd = kind == VSR_PANEL_PRESS ? VA_CMD_PRESS : VA_CMD_RELEASE;
        a = (uint32_t)arg >> 4; b = (uint32_t)arg & 15u;
    } else if (kind == VSR_PANEL_TURN) {
        uint32_t step = (uint32_t)(arg & 64 ? arg - 128 : arg) & 255u;     /* 7-bit to 8-bit two's complement */
        cmd = VA_CMD_ENC; a = 0; b = step & 15u; c = step >> 4;
    } else {
        cmd = VA_CMD_KNOB; a = (uint32_t)(kind - VSR_PANEL_KNOB + 2) << 3; b = (uint32_t)arg & 63u; c = (uint32_t)arg >> 6;
    }
    return c << 24 | b << 16 | a << 8 | cmd;
}

/* sequencer patterns; the stored layout is patch.h's: 8 setting bytes, then a u32 per step */
static int pattern_command(int cmd, const uint8_t *a, int n)
{
    const struct va_remote_patterns *P = R->patterns;
    if (!P) return 0;
    if (cmd == VSR_PATTERNS) {
        if (n) return 0;
        put(P->count); put(P->steps);
        return 1;
    }
    if (cmd == VSR_PATGET) {
        if (n != 5) return 0;
        int slot = a[0] | a[1] << 7, pattern = a[2], first = a[3], count = a[4];
        if (pattern >= P->count || first + count > P->steps) return 0;
        if (slot != VSR_CURRENT && slot >= R->nfactory + R->nuser) return 0;
        const uint8_t *d = P->get(slot == VSR_CURRENT ? -1 : slot, pattern);
        put14((uint32_t)slot); put(pattern); put(first); put(count);
        for (int i = 0; i < 8; i++) put(d ? d[i] : 0);
        for (int s = first; s < first + count; s++) {
            const uint8_t *x = d ? d + 8 + 4 * s : 0;
            uint32_t w = x ? (uint32_t)x[0] | (uint32_t)x[1] << 8 | (uint32_t)x[2] << 16 | (uint32_t)x[3] << 24 : 0;
            put28(w & 0x1FFFFFF);
            put(x ? (int)(w >> 25 & 7) : 2);
            put((int)(w >> 28 & 3));
        }
        return 1;
    }
    if (n < 11) return 0;
    int pattern = a[0], length = a[1], first = a[9], count = a[10];
    if (pattern >= P->count || length > P->steps || count > VSR_PUT_STEPS || first + count > P->steps ||
        n != 11 + 6 * count) return 0;
    uint8_t *d = P->edit(pattern);
    if (!d) return 0;
    for (int i = 0; i < 8; i++) d[i] = a[1 + i];
    for (int s = 0; s < count; s++) {
        const uint8_t *x = a + 11 + 6 * s;
        uint32_t w = ((uint32_t)x[0] | (uint32_t)x[1] << 7 | (uint32_t)x[2] << 14 | (uint32_t)x[3] << 21) & 0x1FFFFFF;
        w |= (uint32_t)(x[4] > 4 ? 2 : x[4]) << 25 | (uint32_t)(x[5] & 3) << 28;
        uint8_t *to = d + 8 + 4 * (first + s);
        to[0] = (uint8_t)w; to[1] = (uint8_t)(w >> 8); to[2] = (uint8_t)(w >> 16); to[3] = (uint8_t)(w >> 24);
    }
    for (int i = 8 + 4 * length; i < 8 + 4 * P->steps; i++) d[i] = 0;
    return 1;
}

/* the payload of one command; returns 0 to refuse */
static int command(int cmd, const uint8_t *a, int n)
{
    const struct va_ui_def *ui = R->ui;
    int total = R->nfactory + R->nuser, i;
    switch (cmd) {
    case VSR_INFO:
        put(VSR_VERSION); put14((uint32_t)R->nparams); put(ui->npages); put14((uint32_t)R->nfactory); put14((uint32_t)R->nuser);
        put_str(R->synth); put_str(R->version);
        if (R->browser) put(1);
        return 1;
    case VSR_PARAM: {
        if (n != 2 || ix(a) >= R->nparams) return 0;
        const struct va_param *p = &ui->params[ix(a)];
        put14((uint32_t)ix(a)); put14(p->cc); put(p->choices); put(p->def); put_str(p->label);
        for (i = 0; p->choices <= VSR_MAX_CHOICE_NAMES && i < p->choices; i++) {
            if (p->names) { put_str(p->names[i]); continue; }
            char s[8] = { 0 };                          /* a list of numbers: as the unit shows them */
            ui->format(ix(a), i, s);
            put_str(s);
        }
        return 1;
    }
    case VSR_PAGE: {
        if (n != 1 || a[0] >= ui->npages) return 0;
        const struct va_page *g = &ui->pages[a[0]];
        int home = g->param[0] == VA_PAGE_HOME;     /* the unit's own screen: no controls */
        put(a[0]); put(home ? 1 : g->n);
        for (int k = 0; k < (home ? 1 : g->n); k++) put14(g->param[k]);
        put_str(g->title);
        return 1;
    }
    case VSR_TEXT: {
        if (n != 4 || ix(a) >= R->nparams) return 0;
        int max = va_param_max(&ui->params[ix(a)]), count = a[3];
        if (a[2] > max) return 0;
        if (count > max + 1 - a[2]) count = max + 1 - a[2];
        if (count > VSR_CHUNK) count = VSR_CHUNK;
        put14((uint32_t)ix(a)); put(a[2]); put(count);
        for (i = 0; i < count; i++) {
            char s[8] = { 0 };
            ui->format(ix(a), a[2] + i, s);
            put_str(s);
        }
        return 1;
    }
    case VSR_STATE: {
        char name[VSR_NAME_LEN];
        int slot = 0;
        struct va_remote_status s;
        R->current(name, &slot);
        s.active = VSR_NOT_COUNTED;
        R->status(&s);
        put28(patch_rev()); put28(bank_rev()); put14((uint32_t)slot); put(*ui->edited);
        put14(s.cpu); put(s.voice_limit); put(s.voices); put(s.channel); put(s.save);
        put_name(name);
        put(s.active);
        put14(va_patch_factory_rev ? (uint32_t)va_patch_factory_rev() : 0);
        put(va_patch_bank_open && R->nuser ? (uint32_t)va_patch_bank_open() : VSR_NO_USER_BANK);
        return 1;
    }
    case VSR_VALUES:
        if (n != 3 || a[2] > VSR_CHUNK || ix(a) + a[2] > R->nparams) return 0;
        put14((uint32_t)ix(a)); put(a[2]);
        for (i = 0; i < a[2]; i++) put(ui->value[ix(a) + i]);
        return 1;
    case VSR_SET:
        if (!n || n % 3 || n > 3 * VSR_MAX_PAIRS) return 0;
        for (i = 0; i < n; i += 3) if (ix(a + i) >= R->nparams) return 0;
        for (i = 0; i < n; i += 3) {
            int v = clamp_value(ix(a + i), a[i + 2]);
            if (v != ui->value[ix(a + i)]) ui->set(ix(a + i), v);
        }
        return 1;
    case VSR_PATCH: {
        char name[VSR_NAME_LEN];
        uint8_t v[VA_REMOTE_MAX_PARAMS];
        if (n != 5) return 0;
        int slot = a[0] | a[1] << 7, first = ix(a + 2), count = a[4];
        if (slot >= total || count > VSR_CHUNK || first + count > R->nparams) return 0;
        R->get_patch(slot, name, v);
        put14((uint32_t)slot); put14((uint32_t)first); put(count); put_name(name);
        for (i = 0; i < count; i++) put(v[first + i]);
        return 1;
    }
    case VSR_PUT:
        if (n < 3 || a[2] > VSR_CHUNK || n != 3 + a[2] || ix(a) + a[2] > R->nparams) return 0;
        for (i = 0; i < a[2]; i++) staging[ix(a) + i] = (uint8_t)clamp_value(ix(a) + i, a[3 + i]);
        return 1;
    case VSR_COMMIT:
    case VSR_STORE:
        if (n != 2 + VSR_NAME_LEN || (a[0] | a[1] << 7) >= R->nuser) return 0;
        if (cmd == VSR_COMMIT) R->put_patch(a[0] | a[1] << 7, (const char *)a + 2, staging);
        else R->store(a[0] | a[1] << 7, (const char *)a + 2);
        bank_touch(a[0] | a[1] << 7);
        return 1;
    case VSR_FACTORY:
        if (n != 1 || !va_patch_factory_open || !R->nfactory) return 0;
        return va_patch_factory_open(a[0] & 1);
    case VSR_FSTORE:
        if (n != 2 + VSR_NAME_LEN || (a[0] | a[1] << 7) >= R->nfactory || !va_patch_store_factory) return 0;
        va_patch_store_factory(a[0] | a[1] << 7, (const char *)a + 2);
        return 1;
    case VSR_LOAD:
        if (n != 2 || (a[0] | a[1] << 7) >= total) return 0;
        R->load(a[0] | a[1] << 7);
        return 1;
    case VSR_NAME:
        if (n != VSR_NAME_LEN) return 0;
        R->rename((const char *)a);
        return 1;
    case VSR_LCD: {
        char row[2][16];
        int mode, col, line;
        if (n) return 0;
        va_lcd_read(row, &mode, &col, &line);
        put(mode); put(col); put(line);
        for (int r = 0; r < 2; r++) for (i = 0; i < 16; i++) put(row[r][i]);
        uint8_t g[8][8];                                /* version 4: the custom characters */
        va_ui_glyphs(g);
        for (int c = 0; c < 8; c++) for (i = 0; i < 8; i++) put(g[c][i] & 31);
        if (va_leds) {                                  /* then the LEDs (any version: the PC reads them when present) */
            uint8_t l[5];
            va_leds(l);
            for (i = 0; i < 5; i++) put(l[i] & 3);
        }
        return 1;
    }
    case VSR_KNOBS:
        if (n != 0 && n != 3) return 0;
        if (n == 3) {
            int k = a[0], p = ix(a + 1);
            if (k > 2 || !va_patch_set_knob || p > R->nparams) return 0;
            va_patch_set_knob(k, p == R->nparams ? -1 : p);
        }
        for (i = 0; i < 3; i++) {
            int own = va_patch_knob ? va_patch_knob(i) : -1, used = va_ui_home_param(i);
            put14((uint32_t)(own < 0 ? R->nparams : own));
            put14((uint32_t)(used < 0 ? R->nparams : used));
        }
        return 1;
    case VSR_UBANK:
        if (n != 1 || a[0] > 9 || !va_patch_bank_select || !R->nuser) return 0;
        va_patch_bank_select(a[0]);
        return 1;
    case VSR_TEMPO:
        if ((n != 0 && n != 2) || !va_tempo_used || !va_tempo_used()) return 0;
        if (n == 2) va_tempo_set(a[0] | a[1] << 7);
        put14((uint32_t)va_tempo_setting()); put(va_tempo_source());
        return 1;
    case VSR_PANEL:
        if (!n || n & 1 || n > 2 * VSR_MAX_PANEL) return 0;
        for (i = 0; i < n; i += 2) if (a[i] > VSR_PANEL_TURN) return 0;
        for (i = 0; i < n; i += 2) va_ui_remote(panel_raw(a[i], a[i + 1]));
        va_ui_flush();
        return 1;
    }
    if (cmd == VSR_PATTERNS || cmd == VSR_PATGET || cmd == VSR_PATPUT) return pattern_command(cmd, a, n);
    if (cmd == VSR_WAVE) {
        static uint8_t pts[2 * VSR_WAVE_POINTS];
        uint8_t kind = 0, from = 0, to = 0;
        if (n != 3 || ix(a) >= R->nparams || !R->wave || !R->wave(ix(a), a[2], &kind, &from, &to, pts)) return 0;
        put14((uint32_t)ix(a)); put(a[2]); put(kind); put(from); put(to);
        for (i = 0; i < 2 * VSR_WAVE_POINTS; i++) put(pts[i] & 127);
        return 1;
    }
    if (cmd == VSR_SHOW) {
        static char lines[VSR_SHOW_LINES][VSR_SHOW_LEN];
        if (n || !R->show) return 0;
        int k = R->show(lines);
        if (k < 0) k = 0;
        if (k > VSR_SHOW_LINES) k = VSR_SHOW_LINES;
        put(k);
        for (int j = 0; j < k; j++) {
            lines[j][VSR_SHOW_LEN - 1] = 0;
            for (i = 0; lines[j][i]; i++) put(lines[j][i] & 0x7F ? lines[j][i] : '?');
            put(0);
        }
        return 1;
    }
    if (cmd >= VSR_BROWSE && R->browser) return browse(R->browser, cmd, a, n);
    return 0;
}

/* The PC sends a request again, byte for byte, when no reply reached it. OPEN (an entry of a list that has changed
 * since) and PANEL (VALUE steps, key presses) must not act twice: such a repeat is only answered. */
static int repeated(const uint8_t *in, int n)
{
    static uint8_t last[VSR_MAX_REQUEST];
    static int last_n;
    int same = n == last_n;
    for (int i = 0; same && i < n; i++) same = last[i] == in[i];
    for (int i = 0; i < n; i++) last[i] = in[i];
    last_n = n;
    return same && (in[3] == VSR_OPEN || in[3] == VSR_PANEL);
}

int va_remote_handle(const uint8_t *in, int n, uint8_t *out)
{
    if (!R || n < 6 || in[0] != 0xF0 || in[1] != VSR_ID0 || in[2] != VSR_ID1 || in[n - 1] != 0xF7) return 0;
    if (n > VSR_MAX_REQUEST) return 0;
    for (int i = 3; i < n - 1; i++) if (in[i] & 0x80) return 0;
    out_p = out;
    out_n = 0;
    overflow = 0;
    put(0); put(VSR_ID0); put(VSR_ID1); put(in[3] | VSR_REPLY); put(in[4]);
    out[0] = 0xF0;
    /* a refused OPEN or PANEL did nothing, and is refused again: it is not taken as done */
    static int last_ok;
    int again = repeated(in, n) && last_ok;
    last_ok = again || (command(in[3], in + 5, n - 6) && !overflow);
    if (!last_ok) {
        out_n = 3;
        put(VSR_REFUSED); put(in[4]); put(in[3]);
    }
    out[out_n++] = 0xF7;
    return out_n;
}
