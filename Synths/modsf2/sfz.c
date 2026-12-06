/* SFZ reader: one .sfz file is one preset. Samples are WAV files (8 / 16 / 24 / 32 bit PCM or 32-bit float,
 * mono or stereo), converted to 16 bit while loading. Supported opcodes: see README.md. Regions that need
 * an unsupported feature to make sense (release triggers, controller conditions, other keyswitches) are
 * skipped. Integer code only, see loader.h. Numbers are held in thousandths. */
#include "loader.h"

#define TEXT_MAX   (1u << 20)           /* all .sfz text after #include and #define */
#define MAX_DEF    128
#define DEF_NAME   32
#define DEF_VALUE  64
#define MAX_DEPTH  4
#define PAD_FRAMES 8

static char *text;
static uint32_t text_len;
static struct { char name[DEF_NAME]; char value[DEF_VALUE]; } defs[MAX_DEF];
static int ndefs;
static char base_dir[MS_PATH];          /* folder of the .sfz file */

/* ---------- preprocessing: #include, #define, comments ---------- */

static int emit(char c)
{
    if (text_len >= TEXT_MAX - 1) return -1;
    text[text_len++] = c;
    return 0;
}

/* joins base_dir-relative "rel" to dir, resolving "." and ".." and both separators */
static void join(char *out, const char *dir, const char *rel, int len)
{
    ms_copy(out, dir, MS_PATH);
    int n = ms_len(out);
    int i = 0;
    while (i < len) {
        int j = i;
        while (j < len && rel[j] != '/' && rel[j] != '\\') j++;
        int part = j - i;
        if (part == 2 && rel[i] == '.' && rel[i + 1] == '.') {
            if (n > 3) { n--; while (n > 3 && out[n - 1] != '\\') n--; }
        } else if (part && !(part == 1 && rel[i] == '.')) {
            for (int k = 0; k < part && n < MS_PATH - 2; k++) out[n++] = rel[i + k];
            if (j < len && n < MS_PATH - 1) out[n++] = '\\';
        }
        i = j + 1;
    }
    out[n] = 0;
}

static int preprocess(const char *path, int depth);

static int directive(const char *line, int len, int depth)
{
    int i = 0;
    while (i < len && line[i] > ' ') i++;
    int word = i;
    while (i < len && (line[i] == ' ' || line[i] == '\t')) i++;
    if (word == 8 && line[1] == 'i') {                  /* #include "file" */
        if (i >= len || line[i] != '"') return 0;
        int a = ++i;
        while (i < len && line[i] != '"') i++;
        static char p[MS_PATH];                         /* used up by ms_open before any nested include */
        join(p, base_dir, line + a, i - a);
        return preprocess(p, depth + 1);
    }
    if (word == 7 && line[1] == 'd') {                  /* #define $NAME value */
        int a = i;
        while (i < len && line[i] > ' ') i++;
        int nl = i - a;
        while (i < len && (line[i] == ' ' || line[i] == '\t')) i++;
        int b = i;
        while (i < len && line[i] > ' ') i++;
        if (nl < 2 || nl >= DEF_NAME || line[a] != '$') return 0;
        int d = 0;
        for (; d < ndefs; d++) {
            int k = 0;
            while (k < nl && defs[d].name[k] == line[a + k]) k++;
            if (k == nl && !defs[d].name[k]) break;
        }
        if (d == ndefs) {
            if (ndefs >= MAX_DEF) return 0;
            ndefs++;
        }
        for (int k = 0; k < nl; k++) defs[d].name[k] = line[a + k];
        defs[d].name[nl] = 0;
        int k = 0;
        for (; k < i - b && k < DEF_VALUE - 1; k++) defs[d].value[k] = line[b + k];
        defs[d].value[k] = 0;
    }
    return 0;
}

static int preprocess(const char *path, int depth)
{
    static struct ms_stream s;
    if (depth >= MAX_DEPTH) return 0;
    if (ms_open(&s, path)) { ms_fail(depth ? "Include missing" : "Cannot open"); return -1; }
    /* read to the end, one allocation after another: they are contiguous */
    char *raw = 0;
    int size = 0;
    for (;;) {
        char *part = ms_alloc(0x1000);
        if (!part || size >= (int)TEXT_MAX) { ms_close(&s); ms_fail("SFZ too big"); return -1; }
        if (!raw) raw = part;
        int got = va_fs_read(s.fd, part, 0x1000);
        if (got < 0) { ms_close(&s); ms_fail("Read error"); return -1; }
        size += got;
        if (got < 0x1000) break;
    }
    ms_close(&s);
    int comment = 0;
    for (int i = 0; i < size;) {
        int e = i;
        while (e < size && raw[e] != '\n' && raw[e] != '\r') e++;
        int a = i;
        while (a < e && (raw[a] == ' ' || raw[a] == '\t')) a++;
        if (!comment && a < e && raw[a] == '#') {
            if (directive(raw + a, e - a, depth)) return -1;
        } else {
            for (int k = i; k < e; k++) {
                if (comment) {
                    if (raw[k] == '*' && k + 1 < e && raw[k + 1] == '/') comment = 0, k++;
                    continue;
                }
                if (raw[k] == '/' && k + 1 < e && raw[k + 1] == '/') break;
                if (raw[k] == '/' && k + 1 < e && raw[k + 1] == '*') { comment = 1; k++; continue; }
                if (raw[k] == '$') {                    /* longest matching #define */
                    int best = -1, best_len = 0;
                    for (int d = 0; d < ndefs; d++) {
                        int n = 0;
                        while (defs[d].name[n] && k + n < e && defs[d].name[n] == raw[k + n]) n++;
                        if (!defs[d].name[n] && n > best_len) best = d, best_len = n;
                    }
                    if (best >= 0) {
                        for (const char *v = defs[best].value; *v; v++) if (emit(*v)) goto full;
                        k += best_len - 1;
                        continue;
                    }
                }
                if (emit(raw[k])) goto full;
            }
            if (emit('\n')) goto full;
        }
        i = e + 1;
    }
    return 0;
full:
    ms_fail("SFZ too big");
    return -1;
}

/* ---------- values ---------- */

/* decimal number in thousandths, saturating */
static int32_t milli(const char *s, int len)
{
    int i = 0, neg = 0;
    if (i < len && (s[i] == '-' || s[i] == '+')) neg = s[i++] == '-';
    int32_t v = 0;
    while (i < len && s[i] >= '0' && s[i] <= '9') {
        if (v < 200000) v = v * 10 + (s[i] - '0');
        i++;
    }
    v *= 1000;
    if (i < len && s[i] == '.') {
        int scale = 100;
        for (i++; i < len && s[i] >= '0' && s[i] <= '9'; i++) {
            v += (s[i] - '0') * scale;
            scale = scale == 100 ? 10 : scale == 10 ? 1 : 0;
        }
    }
    return neg ? -v : v;
}

/* integer, for values that do not fit in thousandths (sample positions) */
static int32_t whole(const char *s, int len)
{
    int i = 0, neg = 0;
    if (i < len && (s[i] == '-' || s[i] == '+')) neg = s[i++] == '-';
    int32_t v = 0;
    while (i < len && s[i] >= '0' && s[i] <= '9') {
        if (v < 100000000) v = v * 10 + (s[i] - '0');
        i++;
    }
    return neg ? -v : v;
}

/* note name (c4 = 60, c#4, db4) or number */
static int note(const char *s, int len)
{
    static const int8_t semi[7] = { 9, 11, 0, 2, 4, 5, 7 };     /* a b c d e f g */
    if (!len) return -1;
    int c = ms_lower(s[0]);
    if (c < 'a' || c > 'g') return (int)whole(s, len);
    int n = semi[c - 'a'], i = 1;
    if (i < len && s[i] == '#') n++, i++;
    else if (i < len && ms_lower(s[i]) == 'b') n--, i++;
    int octave = (int)whole(s + i, len - i);
    return (octave + 1) * 12 + n;
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* seconds (thousandths) -> timecents */
static int16_t timecents(int32_t ms_)
{
    if (ms_ <= 0) return -12000;
    return (int16_t)clampi(ms_cents((uint32_t)ms_, 1000), -12000, 8000);
}

/* Hz (thousandths) -> absolute cents (0 = 8.176 Hz) */
static int16_t hz_cents(int32_t mhz)
{
    if (mhz <= 0) return -16000;
    return (int16_t)clampi(ms_cents((uint32_t)mhz, 8176), -16000, 13500);
}

/* ---------- region template ---------- */

struct state {
    struct ms_region r;
    const char *sample;
    int sample_len;
    const char *path;                   /* default_path */
    int path_len;
    int32_t volume, offset, end, loop_start, loop_end;      /* -1 = from the file (volume: milli dB) */
    int32_t amp_sustain;                /* thousandths of percent */
    int16_t fil_env[6], pit_env[6];     /* delay, attack, hold, decay (timecents), sustain (0.1 %), release */
    int16_t transpose, tune;
    uint8_t loop_set, root_set, root_from_file, skip, has_cutoff, has_filenv, has_pitchenv;
    int16_t sw_last, sw_lokey, sw_hikey;
};

static struct state s_global, s_master, s_group, s_region;
static int sw_default, sw_lowest;
static const char *def_path;
static int def_path_len, note_offset, octave_offset;

static void state_init(struct state *s)
{
    ms_zero(s, sizeof *s);
    ms_region_defaults(&s->r);
    s->offset = s->end = s->loop_start = s->loop_end = -1;
    s->amp_sustain = 100000;
    for (int i = 0; i < 6; i++) s->fil_env[i] = s->pit_env[i] = -12000;
    s->fil_env[4] = s->pit_env[4] = 0;
    s->sw_last = -1;
    s->r.gen[G_VOL_RELEASE] = -12000;
}

static int is(const char *name, int len, const char *want)
{
    int i = 0;
    while (i < len && want[i] && name[i] == want[i]) i++;
    return i == len && !want[i];
}

static int starts(const char *name, int len, const char *prefix)
{
    int i = 0;
    while (prefix[i]) {
        if (i >= len || name[i] != prefix[i]) return 0;
        i++;
    }
    return 1;
}

static int env_index(const char *s, int len)
{
    static const char *const stage[6] = { "delay", "attack", "hold", "decay", "sustain", "release" };
    for (int i = 0; i < 6; i++) if (is(s, len, stage[i])) return i;
    return -1;
}

/* linear percent (thousandths) -> centibels of attenuation */
static int sustain_cb(int32_t pct)
{
    if (pct >= 100000) return 0;
    if (pct <= 0) return 1440;
    /* -200 log10(x) = -cents(x) * 200 / (1200 log10 2) */
    return clampi((-ms_cents((uint32_t)pct, 100000) * 5537) / 10000, 0, 1440);
}

static void opcode(struct state *s, const char *n, int nl, const char *v, int vl)
{
    struct ms_region *r = &s->r;
    if (is(n, nl, "sample")) { s->sample = v; s->sample_len = vl; return; }
    if (is(n, nl, "default_path")) { def_path = v; def_path_len = vl; return; }
    if (is(n, nl, "note_offset")) { note_offset = (int)whole(v, vl); return; }
    if (is(n, nl, "octave_offset")) { octave_offset = (int)whole(v, vl); return; }
    if (is(n, nl, "sw_default")) { sw_default = note(v, vl); return; }
    if (is(n, nl, "sw_last")) { s->sw_last = (int16_t)note(v, vl); return; }
    if (is(n, nl, "key")) {
        int k = clampi(note(v, vl), 0, 127);
        r->lokey = r->hikey = r->root = (uint8_t)k;
        s->root_set = 1;
        return;
    }
    if (is(n, nl, "lokey")) { r->lokey = (uint8_t)clampi(note(v, vl), 0, 127); return; }
    if (is(n, nl, "hikey")) {
        int k = note(v, vl);
        if (k < 0) s->skip = 1;                         /* hikey=-1: not played from the keyboard */
        r->hikey = (uint8_t)clampi(k, 0, 127);
        return;
    }
    if (is(n, nl, "pitch_keycenter")) {
        if (is(v, vl, "sample")) s->root_from_file = 1, s->root_set = 0;
        else r->root = (uint8_t)clampi(note(v, vl), 0, 127), s->root_set = 1, s->root_from_file = 0;
        return;
    }
    int32_t m = milli(v, vl);
    int i = (int)(m / 1000);
    if (is(n, nl, "lovel")) r->lovel = (uint8_t)clampi(i, 0, 127);
    else if (is(n, nl, "hivel")) r->hivel = (uint8_t)clampi(i, 0, 127);
    else if (is(n, nl, "pitch_keytrack")) r->gen[G_SCALE] = (int16_t)clampi(i, -1200, 1200);
    else if (is(n, nl, "tune") || is(n, nl, "pitch")) s->tune = (int16_t)clampi(i, -9600, 9600);
    else if (is(n, nl, "transpose")) s->transpose = (int16_t)clampi(i, -127, 127);
    else if (is(n, nl, "volume") || is(n, nl, "group_volume") || is(n, nl, "master_volume") ||
             is(n, nl, "global_volume")) s->volume = m;
    else if (is(n, nl, "pan")) r->gen[G_PAN] = (int16_t)clampi(m / 200, -500, 500);     /* -100..100 */
    else if (is(n, nl, "offset")) s->offset = whole(v, vl);
    else if (is(n, nl, "end")) { if (whole(v, vl) < 0) s->skip = 1; else s->end = whole(v, vl); }
    else if (is(n, nl, "loop_start") || is(n, nl, "loopstart")) s->loop_start = whole(v, vl);
    else if (is(n, nl, "loop_end") || is(n, nl, "loopend")) s->loop_end = whole(v, vl);
    else if (is(n, nl, "loop_mode") || is(n, nl, "loopmode")) {
        s->loop_set = 1;
        r->loop_mode = (uint8_t)(is(v, vl, "loop_continuous") ? MS_LOOP_ALWAYS : is(v, vl, "loop_sustain")
                                 ? MS_LOOP_RELEASE : is(v, vl, "one_shot") ? MS_ONESHOT : MS_LOOP_NONE);
    }
    else if (is(n, nl, "trigger")) { if (!is(v, vl, "attack") && !is(v, vl, "first")) s->skip = 1; }
    else if (is(n, nl, "amp_veltrack")) r->veltrack = (uint8_t)clampi(i, 0, 100);
    else if (is(n, nl, "seq_length")) r->seq_len = (uint8_t)clampi(i, 1, 100);
    else if (is(n, nl, "seq_position")) r->seq_pos = (uint8_t)clampi(i - 1, 0, 99);
    else if (is(n, nl, "lorand")) r->lorand = (uint8_t)clampi((m * 256) / 1000, 0, 255);
    else if (is(n, nl, "hirand")) r->hirand = (uint8_t)clampi((m * 256) / 1000 - 1, 0, 255);
    else if (is(n, nl, "group")) r->group = (uint16_t)clampi(i, 0, 65535);
    else if (is(n, nl, "off_by") || is(n, nl, "offby")) r->off_by = (uint16_t)clampi(i, 0, 65535);
    else if (is(n, nl, "cutoff")) { r->gen[G_FC] = hz_cents(m); s->has_cutoff = m > 0; }
    else if (is(n, nl, "resonance")) r->gen[G_Q] = (int16_t)clampi(m / 100, 0, 400);    /* dB -> cB */
    else if (is(n, nl, "fil_type"))
        r->filter = (uint8_t)(starts(v, vl, "hpf") ? MS_FILTER_HP : starts(v, vl, "bpf") ? MS_FILTER_BP : MS_FILTER_LP);
    else if (is(n, nl, "ampeg_sustain")) s->amp_sustain = m;
    else if (starts(n, nl, "ampeg_")) {
        int e = env_index(n + 6, nl - 6);
        static const uint8_t g[6] = { G_VOL_DELAY, G_VOL_ATTACK, G_VOL_HOLD, G_VOL_DECAY, G_VOL_SUSTAIN,
                                      G_VOL_RELEASE };
        if (e >= 0) r->gen[g[e]] = timecents(m);
    }
    else if (starts(n, nl, "fileg_") || starts(n, nl, "pitcheg_")) {
        int fil = n[0] == 'f', skip = fil ? 6 : 8;
        int16_t *env = fil ? s->fil_env : s->pit_env;
        if (is(n + skip, nl - skip, "depth")) {
            r->gen[fil ? G_MODENV_FC : G_MODENV_PITCH] = (int16_t)clampi(i, -12000, 12000);
            if (fil) s->has_filenv = i != 0;
            else s->has_pitchenv = i != 0;
        } else {
            int e = env_index(n + skip, nl - skip);
            if (e == 4) env[4] = (int16_t)clampi(1000 - m / 100, 0, 1000);     /* percent -> 0.1 % below full */
            else if (e >= 0) env[e] = timecents(m);
        }
    }
    else if (is(n, nl, "pitchlfo_freq")) r->gen[G_VIBLFO_FREQ] = hz_cents(m);
    else if (is(n, nl, "pitchlfo_depth")) r->gen[G_VIBLFO_PITCH] = (int16_t)clampi(i, -1200, 1200);
    else if (is(n, nl, "pitchlfo_delay")) r->gen[G_VIBLFO_DELAY] = timecents(m);
    else if (is(n, nl, "fillfo_freq") || is(n, nl, "amplfo_freq")) r->gen[G_MODLFO_FREQ] = hz_cents(m);
    else if (is(n, nl, "fillfo_delay") || is(n, nl, "amplfo_delay")) r->gen[G_MODLFO_DELAY] = timecents(m);
    else if (is(n, nl, "fillfo_depth")) r->gen[G_MODLFO_FC] = (int16_t)clampi(i, -12000, 12000);
    else if (is(n, nl, "amplfo_depth")) r->gen[G_MODLFO_VOL] = (int16_t)clampi(m / 100, -960, 960);
    else if (starts(n, nl, "locc")) { if (i > 0) s->skip = 1; }         /* controllers start at 0 */
    else if (starts(n, nl, "on_locc") || starts(n, nl, "on_hicc") || starts(n, nl, "start_locc")) s->skip = 1;
    else if (starts(n, nl, "xfin_locc")) { if (i > 0) s->skip = 1; }    /* crossfade layer silent at CC 0 */
}

/* ---------- WAV ---------- */

struct wav {
    uint32_t frames, rate, data_pos, loop_start, loop_end;
    uint16_t format, channels, bits, align;
    uint8_t has_loop, root;
};

static struct sample {
    const char *name, *path;            /* in the text: sample opcode and default_path */
    int name_len, path_len;
    const int16_t *data, *data_r;
    struct wav w;
} samples[MS_MAX_SAMPLES];
static int nsamples;
static uint8_t staging[0x8000 + 8];

static int tag(const uint8_t *p, const char *t) { return p[0] == (uint8_t)t[0] && p[1] == (uint8_t)t[1] &&
                                                         p[2] == (uint8_t)t[2] && p[3] == (uint8_t)t[3]; }

static int wav_header(struct ms_stream *s, struct wav *w)
{
    uint8_t h[64];
    ms_zero(w, sizeof *w);
    w->root = 60;
    if (ms_read(s, h, 12) || !tag(h, "RIFF") || !tag(h + 8, "WAVE")) return -1;
    uint32_t pos = 12, bytes = 0;
    for (int guard = 0; guard < 32; guard++) {
        if (ms_goto(s, pos) || ms_read(s, h, 8)) break;
        uint32_t len = le32(h + 4);
        if (tag(h, "fmt ") && len >= 16) {
            uint32_t k = len > 40 ? 40 : len;
            if (ms_read(s, h, k)) return -1;
            w->format = (uint16_t)le16(h);
            w->channels = (uint16_t)le16(h + 2);
            w->rate = le32(h + 4);
            w->align = (uint16_t)le16(h + 12);
            w->bits = (uint16_t)le16(h + 14);
            if (w->format == 0xFFFE && k >= 26) w->format = (uint16_t)le16(h + 24);
        } else if (tag(h, "data")) {
            w->data_pos = pos + 8;
            bytes = len > (128u << 20) ? 0 : len;          /* a truncated file shows as a read error */
        } else if (tag(h, "smpl") && len >= 36) {
            uint32_t k = len > 60 ? 60 : len;
            if (ms_read(s, h, k)) return -1;
            w->root = (uint8_t)(le32(h + 12) & 127);
            if (le32(h + 28) && k >= 60) {
                w->loop_start = le32(h + 44);
                w->loop_end = le32(h + 48) + 1;         /* the file stores the last frame of the loop */
                w->has_loop = 1;
            }
        }
        if (len > 0x7FFFFFF0u - pos) break;
        pos += 8 + len + (len & 1);
    }
    int pcm = w->format == 1 && (w->bits == 8 || w->bits == 16 || w->bits == 24 || w->bits == 32);
    int fl = w->format == 3 && w->bits == 32;
    if (!bytes || (!pcm && !fl) || w->channels < 1 || w->channels > 2 || w->align != w->channels * (w->bits >> 3) ||
        w->rate < 400 || w->rate > 384000)
        return -1;
    w->frames = ms_udiv(bytes, w->align);
    return w->frames >= 2 && w->frames <= (32u << 20) ? 0 : -1;
}

/* one source sample -> 16 bit */
static int16_t convert(const uint8_t *p, int format, int bits)
{
    if (format == 3) {                                  /* IEEE float, without the FPU */
        uint32_t u = le32(p);
        int exp = (int)((u >> 23) & 0xFF) - 127;
        int32_t v;
        if (exp >= 0) v = 32767;
        else if (exp < -15) v = 0;
        else v = (int32_t)(((u & 0x7FFFFFu) | 0x800000u) >> (8 - exp));
        if (v > 32767) v = 32767;
        return (int16_t)(u >> 31 ? -v : v);
    }
    switch (bits) {
    case 8: return (int16_t)((p[0] - 128) * 256);
    case 16: return (int16_t)le16(p);
    case 24: return (int16_t)le16(p + 1);
    default: return (int16_t)le16(p + 2);
    }
}

static int load_wav(struct sample *sm, uint32_t index, uint32_t count)
{
    static struct ms_stream s;
    static char path[MS_PATH], rel[MS_PATH];
    int n = 0;
    for (int i = 0; i < sm->path_len && n < MS_PATH - 1; i++) rel[n++] = sm->path[i];
    for (int i = 0; i < sm->name_len && n < MS_PATH - 1; i++) rel[n++] = sm->name[i];
    join(path, base_dir, rel, n);
    if (ms_open(&s, path)) { ms_fail("Sample missing"); return MS_FAILED; }
    struct wav *w = &sm->w;
    int r = MS_FAILED;
    if (wav_header(&s, w)) { ms_fail("Bad WAV"); goto out; }
    int16_t *l = ms_alloc((w->frames + PAD_FRAMES) * 2);
    int16_t *rt = l && w->channels == 2 ? ms_alloc((w->frames + PAD_FRAMES) * 2) : 0;
    if (!l || (w->channels == 2 && !rt)) { ms_fail("Too big"); goto out; }
    if (ms_goto(&s, w->data_pos)) { ms_fail("Seek error"); goto out; }
    uint32_t chunk = ms_udiv(0x8000u, w->align);
    int bytes = w->bits >> 3;
    for (uint32_t done = 0; done < w->frames;) {
        uint32_t k = w->frames - done > chunk ? chunk : w->frames - done;
        if (ms_read(&s, staging, k * w->align)) { ms_fail("Read error"); goto out; }
        const uint8_t *p = staging;
        for (uint32_t i = 0; i < k; i++, p += w->align) {
            l[done + i] = convert(p, w->format, w->bits);
            if (rt) rt[done + i] = convert(p + bytes, w->format, w->bits);
        }
        done += k;
        uint32_t part = count ? ms_udiv(100u, count) : 0;          /* percent per file */
        if (ms_progress(index * part + ms_udiv((done >> 8) * part, (w->frames >> 8) + 1), 100)) {
            r = MS_CANCEL;
            goto out;
        }
    }
    ms_zero(l + w->frames, PAD_FRAMES * 2);
    if (rt) ms_zero(rt + w->frames, PAD_FRAMES * 2);
    sm->data = l;
    sm->data_r = rt;
    r = 0;
out:
    ms_close(&s);
    return r;
}

/* ---------- parsing ---------- */

static int16_t region_sample[MS_MAX_REGIONS];
static struct { int32_t offset, end, loop_start, loop_end; uint8_t loop_set, root_from_file; }
    pending[MS_MAX_REGIONS];
static int count;

static void finish_region(void)
{
    struct state *s = &s_region;
    if (s->skip || !s->sample_len || count >= MS_MAX_REGIONS) return;
    if (s->sample[0] == '*') return;                    /* built-in oscillator: not supported */
    if (s->sw_last >= 0 && s->sw_last != (sw_default >= 0 ? sw_default : sw_lowest)) return;
    struct ms_region *r = &ms_regions[count];
    int k = 0;
    for (; k < nsamples; k++) {
        struct sample *m = &samples[k];
        if (m->name_len != s->sample_len || m->path_len != def_path_len || m->path != def_path) continue;
        int i = 0;
        while (i < m->name_len && m->name[i] == s->sample[i]) i++;
        if (i == m->name_len) break;
    }
    if (k == nsamples) {
        if (nsamples >= MS_MAX_SAMPLES) return;
        samples[k].name = s->sample;
        samples[k].name_len = s->sample_len;
        samples[k].path = def_path;
        samples[k].path_len = def_path_len;
        nsamples++;
    }
    int shift = note_offset + 12 * octave_offset;
    int lo = clampi(s->r.lokey + shift, 0, 127), hi = clampi(s->r.hikey + shift, 0, 127);
    if (s->has_filenv || s->has_pitchenv) {             /* one modulation envelope for both */
        const int16_t *e = s->has_filenv ? s->fil_env : s->pit_env;
        static const uint8_t g[6] = { G_MOD_DELAY, G_MOD_ATTACK, G_MOD_HOLD, G_MOD_DECAY, G_MOD_SUSTAIN,
                                      G_MOD_RELEASE };
        for (int i = 0; i < 6; i++) s->r.gen[g[i]] = e[i];
    }
    s->r.gen[G_VOL_SUSTAIN] = (int16_t)sustain_cb(s->amp_sustain);
    s->r.gen[G_ATTEN] = (int16_t)clampi(-s->volume / 100, -400, 1440);      /* dB -> centibels */
    int cents = s->transpose * 100 + s->tune;
    s->r.gen[G_COARSE] = (int16_t)(cents / 100);
    s->r.gen[G_FINE] = (int16_t)(cents % 100);
    if (!s->has_cutoff) s->r.gen[G_FC] = 13500;
    ms_bytes(r, &s->r, sizeof *r);
    r->lokey = (uint8_t)lo;
    r->hikey = (uint8_t)hi;
    if (s->root_set) r->root = (uint8_t)clampi(r->root + shift, 0, 127);
    region_sample[count] = (int16_t)k;
    pending[count].offset = s->offset;
    pending[count].end = s->end;
    pending[count].loop_start = s->loop_start;
    pending[count].loop_end = s->loop_end;
    pending[count].loop_set = s->loop_set;
    pending[count].root_from_file = s->root_from_file;
    count++;
}

enum { H_CONTROL, H_GLOBAL, H_MASTER, H_GROUP, H_REGION, H_OTHER };

/* the end of an opcode value: the next header, the line end, or the blank before the next "name=" */
static uint32_t value_end(uint32_t i)
{
    uint32_t e = i;
    while (e < text_len && text[e] != '\n' && text[e] != '<') {
        if (text[e] == ' ' || text[e] == '\t') {
            uint32_t k = e;
            while (k < text_len && (text[k] == ' ' || text[k] == '\t')) k++;
            uint32_t w = k;
            while (w < text_len && text[w] > ' ' && text[w] != '=' && text[w] != '<') w++;
            if (w < text_len && text[w] == '=' && w > k) break;
            if (k >= text_len || text[k] == '\n' || text[k] == '<') break;
            e = k;
            continue;
        }
        e++;
    }
    return e;
}

/* first pass finds the lowest keyswitch, used when there is no sw_default */
static void parse(void)
{
    int level = H_OTHER;
    count = nsamples = 0;
    def_path = "";
    def_path_len = note_offset = octave_offset = 0;
    state_init(&s_global); state_init(&s_master); state_init(&s_group); state_init(&s_region);
    for (uint32_t i = 0; i < text_len;) {
        char c = text[i];
        if ((unsigned char)c <= ' ') { i++; continue; }
        if (c == '<') {
            uint32_t a = ++i;
            while (i < text_len && text[i] != '>' && text[i] != '\n') i++;
            const char *h = text + a;
            int hl = (int)(i - a);
            if (i < text_len) i++;
            if (level == H_REGION) finish_region();
            if (is(h, hl, "region")) { level = H_REGION; ms_bytes(&s_region, &s_group, sizeof s_region); }
            else if (is(h, hl, "group")) { level = H_GROUP; ms_bytes(&s_group, &s_master, sizeof s_group); }
            else if (is(h, hl, "master")) {
                level = H_MASTER;
                ms_bytes(&s_master, &s_global, sizeof s_master);
                ms_bytes(&s_group, &s_global, sizeof s_group);
                ms_bytes(&s_group, &s_master, sizeof s_group);
            } else if (is(h, hl, "global")) {
                level = H_GLOBAL;
                state_init(&s_global); state_init(&s_master); state_init(&s_group);
            } else if (is(h, hl, "control")) level = H_CONTROL;
            else level = H_OTHER;                       /* <curve>, <effect>, ... */
            continue;
        }
        uint32_t a = i;
        while (i < text_len && text[i] > ' ' && text[i] != '=' && text[i] != '<') i++;
        if (i >= text_len || text[i] != '=') continue;
        int nl = (int)(i - a);
        uint32_t v = ++i;
        uint32_t e = value_end(v);
        i = e;
        while (e > v && (unsigned char)text[e - 1] <= ' ') e--;
        if (level == H_OTHER) continue;
        struct state *s = level == H_REGION ? &s_region : level == H_GROUP ? &s_group :
                          level == H_MASTER ? &s_master : &s_global;
        opcode(s, text + a, nl, text + v, (int)(e - v));
        if (s->sw_last >= 0 && s->sw_last < sw_lowest) sw_lowest = s->sw_last;
        /* values set at an outer level reach the levels below, which are copied at their headers */
        if (level == H_GLOBAL) { ms_bytes(&s_master, &s_global, sizeof s_master); ms_bytes(&s_group, &s_global, sizeof s_group); }
        if (level == H_MASTER) ms_bytes(&s_group, &s_master, sizeof s_group);
    }
    if (level == H_REGION) finish_region();
}

/* offsets, loops and root key need the WAV header */
static void apply_wav(int i)
{
    struct ms_region *r = &ms_regions[i];
    const struct sample *m = &samples[region_sample[i]];
    const struct wav *w = &m->w;
    uint32_t end = w->frames;
    if (pending[i].end >= 0 && (uint32_t)pending[i].end + 1 < end) end = (uint32_t)pending[i].end + 1;
    uint32_t start = pending[i].offset > 0 ? (uint32_t)pending[i].offset : 0;
    if (start + 2 > end) start = 0;
    uint32_t ls = w->has_loop ? w->loop_start : 0, le_ = w->has_loop ? w->loop_end : end;
    if (pending[i].loop_start >= 0) ls = (uint32_t)pending[i].loop_start;
    if (pending[i].loop_end >= 0) le_ = (uint32_t)pending[i].loop_end + 1;
    if (!pending[i].loop_set) r->loop_mode = w->has_loop ? MS_LOOP_ALWAYS : MS_LOOP_NONE;
    if (le_ > end) le_ = end;
    if (ls < start) ls = start;
    if (le_ < ls + 2) {
        if (r->loop_mode == MS_LOOP_ALWAYS || r->loop_mode == MS_LOOP_RELEASE) r->loop_mode = MS_LOOP_NONE;
        ls = start;
        le_ = end;
    }
    r->data = m->data + start;
    r->data_r = m->data_r ? m->data_r + start : 0;
    r->end = end - start;
    r->loop_start = ls - start;
    r->loop_end = le_ - start;
    r->rate = w->rate;
    if (pending[i].root_from_file) r->root = w->root;
}

int sfz_load(const char *path, int *nregions)
{
    *nregions = 0;
    ms_copy(base_dir, path, MS_PATH);
    int n = ms_len(base_dir);
    while (n > 0 && base_dir[n - 1] != '\\') n--;
    base_dir[n] = 0;
    ndefs = 0;
    text_len = 0;
    text = ms_alloc(TEXT_MAX);
    if (!text) { ms_fail("Out of memory"); return MS_FAILED; }
    if (preprocess(path, 0)) return MS_FAILED;
    sw_default = -1;
    sw_lowest = 128;
    parse();
    if (sw_default < 0 && sw_lowest < 128) parse();     /* again, now that the lowest keyswitch is known */
    if (!count) { ms_fail("No regions"); return MS_FAILED; }
    for (int k = 0; k < nsamples; k++) {
        int r = load_wav(&samples[k], (uint32_t)k, (uint32_t)nsamples);
        if (r) return r;
    }
    for (int i = 0; i < count; i++) apply_wav(i);
    *nregions = count;
    return 0;
}
