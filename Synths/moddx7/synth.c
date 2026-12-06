/* Mod-DX7 voices, MIDI and render. Runs with interrupts masked and never calls the firmware.
 * Note handling follows Dexed's PluginProcessor. Independent instrument: every bus slot is overwritten and all
 * channel messages are consumed.
 *
 * Dexed renders blocks of 64 samples, the VariOS asks for 32: half of the voices are rendered on even blocks and
 * half on odd ones, each 64 samples ahead into a ring, so the load is even and nothing is delayed. */
#include "nrpn.h"
#include "patch.h"
#include "varios.h"
#include "moddx7.h"
#include "fx.h"
#include "remote_proto.h"

#define N            VA_BLOCK_FRAMES
#define RING         (2 * DX_N)
#define OUT_SCALE    1073741824.0f       /* 2^30: soft clip keeps peaks at -6 dBFS */
#define GAIN         1.0f                /* voice sum -> clipper */
#define CPU_HIGH     (VA_BLOCK_TICKS * 8 / 10)
#define LOAD_BLOCKS  689
#define PREVIEW_VEL  100

struct voice {
    struct dx_note note;
    uint8_t key, velocity, keydown, sustained, live, part;
    uint32_t seq;
};

/* what each of the two parts has of its own */
struct part {
    struct dx_controllers ctl;
    struct dx_lfo lfo;
    int32_t lfo_val, lfo_delay;
    int sustain, bend_cc, bank_select;
    float volume, expr;
    uint8_t cc_volume, cc_expr;
    uint32_t seen_rev, seen_new;
    uint8_t sounding[128];              /* pitch + 1 each MIDI key started, so a changed transpose cannot hang it */
};

static struct voice voices[DY_MAX_VOICES];
static struct part parts[DY_PARTS];
static int current, last_active = -1;
static uint32_t next_seq = 1;
static int voice_limit = DY_DEF_VOICES, voice_setting = DY_DEF_VOICES;
static int mono, play_mode;
static int rpn_msb = 127, rpn_lsb = 127;
static int preview_note = -1, preview_part, last_note = 60;
static float ring[2][RING];             /* left, right */
static int ring_at;
static uint32_t block_count;
static uint32_t load_peak, load_blocks;

volatile uint32_t dy_cpu;
volatile uint8_t dy_voice_limit = DY_DEF_VOICES, dy_active;
uint32_t dy_ticks, dy_ticks_peak, dy_overloads;

static inline int clampi(int x, int lo, int hi) { return x < lo ? lo : x > hi ? hi : x; }

static inline float sat(float x)
{
    if (x > 1.5f) return 1.0f;
    if (x < -1.5f) return -1.0f;
    return x - 0.14814815f * x * x * x;
}

/* ---------- notes ---------- */

static void controllers_update(int which)
{
    struct dx_controllers *c = &parts[which].ctl;
    c->pitch_cc = parts[which].bend_cc;
    c->pitch_up = c->pitch_down = dy_value[P_BEND];
    c->pitch_step = dy_value[P_STEP];
    /* master tune: 64 = A 440, one step = 1/64 semitone; part B adds its detune */
    int tune = (int)dy_value[P_TUNE] - 64;
    if (which) tune += (int)dy_value[P_B_DETUNE] - 64;
    c->master_tune = tune * ((1 << 24) / 12 / 64);
    c->wheel.range = dy_value[P_WHEEL_RANGE];
    c->wheel.assign = dy_value[P_WHEEL_ASSIGN];
    c->at.range = dy_value[P_AT_RANGE];
    c->at.assign = dy_value[P_AT_ASSIGN];
    c->breath.range = dy_value[P_BREATH_RANGE];
    c->breath.assign = dy_value[P_BREATH_ASSIGN];
    c->foot.range = dy_value[P_FOOT_RANGE];
    c->foot.assign = dy_value[P_FOOT_ASSIGN];
    c->porta_on = dy_value[P_PORTA];
    c->porta_cc = dy_value[P_PORTA_TIME];
    c->porta_gliss = dy_value[P_GLISS];
    c->engine = dy_value[P_ENGINE] ? DX_ENGINE_MSFA : DX_ENGINE_MARKI;
    dx_refresh(c);
}

static void all_off(void)
{
    for (int i = 0; i < DY_MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        v->keydown = v->sustained = v->live = 0;
        dx_note_osc_sync(&v->note);
    }
    last_active = -1;
}

static void part_off(int which)
{
    for (int i = 0; i < DY_MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        if (v->part != which) continue;
        v->keydown = v->sustained = v->live = 0;
        dx_note_osc_sync(&v->note);
    }
}

static void forget_keys(void)
{
    for (int p = 0; p < DY_PARTS; p++)
        for (int k = 0; k < 128; k++) parts[p].sounding[k] = 0;
}

static void key_down(int which, int pitch, int velocity)
{
    struct part *pt = &parts[which];
    const uint8_t *patch = dy_voice[which];
    int limit = voice_limit;
    if (current >= limit) current = 0;
    /* the same pass as Dexed: prefer a silent voice, then a released one, then the same pitch, then the oldest.
     * Both parts draw from the one pool. */
    int trigger_lfo = 1, best = current, best_score = -1, note = current;
    for (int i = 0; i < limit; i++) {
        const struct voice *v = &voices[note];
        if (v->keydown && v->part == which) trigger_lfo = 0;
        int score = 0;
        if (!v->live || !dx_note_playing(&v->note)) score += 4;
        if (!v->keydown) score += 2;
        if (v->key == pitch && v->part == which) score += 1;
        if (score > best_score || (score == best_score && v->seq < voices[best].seq)) best = note, best_score = score;
        if (++note == limit) note = 0;
    }
    if (trigger_lfo) dx_lfo_keydown(&pt->lfo);
    note = best;
    current = note + 1 == limit ? 0 : note + 1;

    struct voice *v = &voices[note];
    int stolen = v->live && dx_note_playing(&v->note);
    v->part = (uint8_t)which;
    v->key = (uint8_t)pitch;
    v->velocity = (uint8_t)velocity;
    v->sustained = (uint8_t)pt->sustain;
    v->keydown = 1;
    v->seq = next_seq++;
    dx_note_init(&v->note, patch, pitch, velocity);
    if (patch[DXV_OSC_SYNC] && !stolen) dx_note_osc_sync(&v->note);
    if (last_active >= 0 && voices[last_active].part == which && pt->ctl.porta_on && pt->ctl.porta_cc > 0)
        dx_note_porta_from(&v->note, &voices[last_active].note);

    if (mono) {
        for (int i = 0; i < DY_MAX_VOICES; i++) {
            struct voice *o = &voices[i];
            if (!o->live || o->part != which) continue;
            if (!o->keydown) {                          /* all keys up: only carry the signal over */
                o->live = 0;
                dx_note_transfer_signal(&v->note, &o->note);
                break;
            }
            if (o->key > pitch) {
                o->live = 0;
                dx_note_transfer_state(&v->note, &o->note);
                break;
            }
            return;                                     /* a higher key sounds already */
        }
    } else if (!patch[DXV_OSC_SYNC]) {                  /* the same pitch still sounds: keep its phase */
        for (int i = 0; i < DY_MAX_VOICES; i++) {
            struct voice *o = &voices[i];
            if (o != v && o->live && o->part == which && o->key == pitch && dx_note_playing(&o->note)) {
                dx_note_transfer_phase(&v->note, &o->note);
                break;
            }
        }
    }
    v->live = 1;
    last_active = note;
}

static void key_up(int which, int pitch)
{
    int note;
    for (note = 0; note < DY_MAX_VOICES; note++)
        if (voices[note].keydown && voices[note].part == which && voices[note].key == pitch) break;
    if (note == DY_MAX_VOICES) return;
    voices[note].keydown = 0;
    if (mono) {                                         /* back to the highest key still held */
        int high = -1, target = 0;
        for (int i = 0; i < DY_MAX_VOICES; i++)
            if (voices[i].keydown && voices[i].part == which && voices[i].key > high) target = i, high = voices[i].key;
        if (high >= 0 && voices[note].live) {
            voices[note].live = 0;
            voices[target].live = 1;
            dx_note_transfer_state(&voices[target].note, &voices[note].note);
        }
    }
    if (parts[which].sustain) voices[note].sustained = 1;
    else dx_note_keyup(&voices[note].note);
}

static void sustain_off(int which)
{
    parts[which].sustain = 0;
    for (int i = 0; i < DY_MAX_VOICES; i++)
        if (voices[i].part == which && voices[i].sustained) {
            voices[i].sustained = 0;
            if (!voices[i].keydown) dx_note_keyup(&voices[i].note);
        }
}

/* MIDI note on/off of one part, with the voice's transpose and the part's octave */
static void note_off(int which, int key)
{
    uint8_t *s = &parts[which].sounding[key];
    if (*s) { key_up(which, *s - 1); *s = 0; }
}

static void note_on(int which, int key, int vel)
{
    note_off(which, key);
    int octave = (int)dy_value[which ? P_B_OCTAVE : P_A_OCTAVE] - 2;
    int pitch = clampi(key + dy_voice[which][DXV_TRANSPOSE] - 24 + 12 * octave, 0, 127);
    parts[which].sounding[key] = (uint8_t)(pitch + 1);
    key_down(which, pitch, vel);
}

/* A new or edited voice, another key or play mode. Also run before each MIDI message: a note that follows a program
 * change at once must not be cut by it at the next block. */
static void voice_changes(void)
{
    for (int p = 0; p < DY_PARTS; p++) {
        struct part *pt = &parts[p];
        if (dy_voice_new[p] != pt->seen_new) {              /* another voice */
            pt->seen_new = dy_voice_new[p];
            pt->seen_rev = dy_voice_rev[p];
            part_off(p);
            dx_lfo_reset(&pt->lfo, dy_voice[p] + DXV_LFO_SPEED);
        }
        if (dy_voice_rev[p] != pt->seen_rev) {              /* edited: playing notes follow */
            pt->seen_rev = dy_voice_rev[p];
            for (int i = 0; i < DY_MAX_VOICES; i++)
                if (voices[i].live && voices[i].part == p)
                    dx_note_update(&voices[i].note, dy_voice[p], voices[i].key, voices[i].velocity);
            dx_lfo_reset(&pt->lfo, dy_voice[p] + DXV_LFO_SPEED);
        }
    }
    if (dy_value[P_MONO] != mono || dy_value[P_PLAYMODE] != play_mode) {
        mono = dy_value[P_MONO];
        play_mode = dy_value[P_PLAYMODE];
        all_off();
        forget_keys();
        for (int p = 0; p < DY_PARTS; p++) parts[p].sustain = 0;
    }
}

/* ---------- MIDI ---------- */

/* which parts a channel (0..15) speaks to: bit 0 = A, bit 1 = B */
static int parts_of(int channel)
{
    int a = !dy_channel || channel == dy_channel - 1;
    if (play_mode == DY_SINGLE) return a;
    if (play_mode != DY_MULTI) return a ? 3 : 0;
    if (channel == dy_value[P_B_CHANNEL]) return dy_channel && a ? 3 : 2;      /* omni: A has the others */
    return a;
}

static void select_program(int which, int program)
{
    int p = parts[which].bank_select * DX_BANK + program;
    if (p >= dy_npresets) p = program;
    if (p < dy_npresets) { dy_select_part(which, p); va_service_wake = 1; }
}

static uint8_t patch_msb;               /* CC 0: 126 / 127 = our factory / user patches */

/* controllers each part has for itself; returns 0 for the others */
static int part_control(int which, int cc, int value)
{
    struct part *pt = &parts[which];
    switch (cc) {
    case 0: patch_msb = (uint8_t)value; return 1;
    case 32: pt->bank_select = value; return 1;
    case 1: pt->ctl.modwheel_cc = value; return 1;
    case 2: pt->ctl.breath_cc = value; return 1;
    case 4: pt->ctl.foot_cc = value; return 1;
    case 7: pt->cc_volume = (uint8_t)value; break;
    case 11: pt->cc_expr = (uint8_t)value; break;
    case 64:
        if (value >= 64) pt->sustain = 1;
        else sustain_off(which);
        return 1;
    case 120: part_off(which); pt->sustain = 0; return 1;
    case 121:
        pt->ctl.modwheel_cc = pt->ctl.breath_cc = pt->ctl.foot_cc = pt->ctl.aftertouch_cc = 0;
        pt->bend_cc = 0x2000; pt->cc_expr = 127; pt->expr = 1.0f; sustain_off(which);
        return 1;
    case 123: for (int k = 0; k < 128; k++) note_off(which, k); return 1;
    default: return 0;
    }
    pt->volume = (float)pt->cc_volume * (1.0f / 100.0f);
    pt->volume *= pt->volume;
    pt->expr = (float)pt->cc_expr * (1.0f / 127.0f);
    pt->expr *= pt->expr;
    return 1;
}

/* controllers of the instrument as a whole */
static struct va_nrpn nrpn;

static void control(int cc, int value)
{
    int id = va_nrpn(&nrpn, cc, value);
    if (id == VA_NRPN_EATEN) return;
    if (id != VA_NRPN_NONE) cc = id;
    int fx = va_fx_cc(&dy_value[P_FX], cc, &value);          /* CC 91 / 93 sends, 36 / 37 / 39 C1-C3 */
    if (fx >= 0) { dy_set(P_FX + fx, value); return; }
    switch (cc) {
    case 6:
        if (rpn_msb == 0 && rpn_lsb == 0) dy_set(P_BEND, value > 12 ? 12 : value);
        return;
    case 98: case 99: rpn_msb = rpn_lsb = 127; return;
    case 100: rpn_lsb = value; return;
    case 101: rpn_msb = value; return;
    default:
        for (int p = 0; p < NPARAM; p++)
            if (dy_params[p].cc == cc && cc) {
                if (p >= P_VOICE_END || dy_cc_edit) dy_set(p, va_param_scale(&dy_params[p], value));
                return;
            }
    }
}

/* a complete DX7 SysEx message F0 43 .. F7 */
void dy_sysex(const uint8_t *d, int n)
{
    if (n < 7 || d[0] != 0xF0 || d[1] != 0x43 || d[n - 1] != 0xF7) return;
    switch (d[2] >> 4) {
    case 0:
        if (d[3] == 0 && n >= 163) {                    /* one voice -> edit buffer */
            uint8_t *voice = dy_voice[DY_EDIT];
            for (int i = 0; i < 155; i++) voice[i] = d[6 + i] & 127;
            voice[DXV_OP_ON] = 0x3F;
            dy_voice_clamp(voice);
            dy_voice_loaded(DY_EDIT, 1);
        } else if (d[3] == 9 && n >= 4104) {            /* 32 voices -> the bank */
            dy_bank_from_sysex(d + 6, DX_BANK);
        }
        break;
    case 1: {                                           /* parameter change */
        if ((d[3] >> 2) != 0) return;                   /* group 0 = voice */
        int offset = (d[3] & 3) << 7 | d[4];
        if (offset >= DX_SIZE) return;
        uint8_t *voice = dy_voice[DY_EDIT];
        voice[offset] = offset == DXV_OP_ON ? d[5] & 63 : d[5] & 127;
        dy_voice_clamp(voice);
        dy_voice_rev[DY_EDIT]++;
        dy_edited = 1;
        dy_refresh_values();
        break;
    }
    }
}

/* SysEx comes as a pointer to { length, bytes } (VariOS-8 also passed a pointer to that, sdk/monitor.c) */
static void sysex_in(void)
{
#if !defined(VA_HOST) || defined(VA_BARE)     /* the bare runtime passes SysEx this way too */
    uint32_t p = va_midi_ext;
    if (p < 0x8C000000u || p >= 0x90000000u || (p & 3)) return;
    const struct va_sysex *s = (const struct va_sysex *)(uintptr_t)p;
    if (s->len >= 0x8C000000u && s->len < 0x90000000u && !(s->len & 3)) s = (const struct va_sysex *)(uintptr_t)s->len;
    if (s->len >= 7 && s->len <= 4104 && s->data[0] == 0xF0 && s->data[1] == 0x43) {
        va_midi_consume = 1;
        dy_sysex(s->data, (int)s->len);
    }
#endif
}

void instrument_midi(const uint8_t *m)
{
    uint8_t st = m[0];
    if (st == 0x01) {
        if (va_remote_midi(m)) va_midi_consume = 1;     /* remote control (PC) */
        else sysex_in();                                /* DX7 voices and parameter changes */
        return;
    }
    if (st < 0x80 || st >= 0xF0) return;        /* other system messages: leave to the firmware */
    va_midi_consume = 1;                        /* channel messages are ours: Roland stays idle */
    voice_changes();
    int mask = parts_of(st & 0x0F);
    if (!mask) return;
    for (int p = 0; p < DY_PARTS; p++) controllers_update(p);
    int type = st & 0xF0, d1 = m[1] & 127, d2 = m[2] & 127;
    if (type == 0x90 && d2) {
        last_note = d1;
        if (play_mode == DY_SPLIT) mask = d1 < dy_value[P_SPLIT] ? 1 : 2;   /* A below the split point */
    }
    if (type == 0xB0) {
        int handled = 0;
        for (int p = 0; p < DY_PARTS; p++)
            if (mask >> p & 1) handled |= part_control(p, d1, d2);
        if (!handled) control(d1, d2);
        return;
    }
    for (int p = 0; p < DY_PARTS; p++) {
        if (!(mask >> p & 1)) continue;
        switch (type) {
        case 0x90:
            if (d2) { note_on(p, d1, d2); break; }
            /* velocity 0 = note off */
        /* fall through */
        case 0x80: note_off(p, d1); break;         /* both parts in a split: only the one that played it */
        case 0xC0:
            /* two parts on one channel: program changes pick part A's voice */
            if (patch_msb >= 126) {
                if (p == 0 || mask == 2) va_patch_program(patch_msb - 126, d1);
            } else if (p == 0 || mask == 2) {
                select_program(p, d1);
            }
            break;
        case 0xD0: parts[p].ctl.aftertouch_cc = d1; break;
        case 0xE0: parts[p].bend_cc = d1 | d2 << 7; break;
        }
    }
}

/* ---------- render ---------- */

static void load_meter(uint32_t ticks)
{
    if (ticks > load_peak) load_peak = ticks;
    uint32_t now = ticks * 100u / VA_BLOCK_TICKS;
    if (now > dy_cpu) dy_cpu = now;
    if (++load_blocks >= LOAD_BLOCKS) {
        dy_cpu = load_peak * 100u / VA_BLOCK_TICKS;
        load_peak = load_blocks = 0;
    }
}

static void requests(void)
{
    voice_changes();
    if (dy_panic) {
        dy_panic = 0; preview_note = -1; all_off(); forget_keys();
        for (int p = 0; p < DY_PARTS; p++) {
            parts[p].sustain = 0;
            parts[p].bend_cc = 0x2000;
            parts[p].ctl.modwheel_cc = parts[p].ctl.aftertouch_cc = 0;
        }
        voice_limit = voice_setting; dy_ticks_peak = 0;
    }
    if (dy_voices != voice_setting) {
        voice_setting = voice_limit = clampi(dy_voices, DY_MIN_VOICES, DY_MAX_VOICES);
        for (int i = voice_limit; i < DY_MAX_VOICES; i++) voices[i].live = voices[i].keydown = 0;
    }
    /* PREVIEW plays the part being edited */
    if (dy_preview && preview_note < 0) {
        preview_note = last_note;
        preview_part = play_mode == DY_SINGLE ? 0 : DY_EDIT;
        note_on(preview_part, preview_note, PREVIEW_VEL);
    } else if (!dy_preview && preview_note >= 0) {
        note_off(preview_part, preview_note);
        preview_note = -1;
    }
}

/* one block of 64 samples of every other voice, added into the rings from the read position */
static void render_group(int group)
{
    static int32_t buf[DX_N];
    float gain_l[DY_PARTS], gain_r[DY_PARTS];
    for (int p = 0; p < DY_PARTS; p++) {
        float level = (float)dy_value[p ? P_B_LEVEL : P_A_LEVEL] * (1.0f / 100.0f);
        float g = level * level * parts[p].volume * parts[p].expr * (1.0f / 16777216.0f);
        int pan = dy_value[p ? P_B_PAN : P_A_PAN];      /* a balance: the middle is full level on both sides */
        gain_l[p] = pan > 64 ? g * (float)(127 - pan) * (1.0f / 63.0f) : g;
        gain_r[p] = pan < 64 ? g * (float)pan * (1.0f / 64.0f) : g;
    }
    for (int i = group; i < DY_MAX_VOICES; i += 2) {
        struct voice *v = &voices[i];
        if (!v->live) continue;
        struct part *pt = &parts[v->part];
        for (int k = 0; k < DX_N; k++) buf[k] = 0;
        dx_note_compute(&v->note, buf, pt->lfo_val, pt->lfo_delay, &pt->ctl);
        float l = gain_l[v->part], r = gain_r[v->part];
        for (int k = 0; k < DX_N; k++) {
            int32_t s = buf[k] >> 4;                    /* Dexed's output stage, without its 16-bit rounding */
            s = s < -(1 << 24) ? -(1 << 24) : s >= (1 << 24) ? (1 << 24) - 1 : s;
            int at = (ring_at + k) & (RING - 1);
            ring[0][at] += (float)s * l;
            ring[1][at] += (float)s * r;
        }
        if (!v->keydown && !v->sustained && !dx_note_playing(&v->note)) v->live = 0;
    }
}

void instrument_render(va_bus_t bus)
{
    uint32_t t0 = va_timer();
    requests();
    for (int p = 0; p < DY_PARTS; p++) controllers_update(p);

    int group = (int)(block_count++ & 1u);
    if (!group)
        for (int p = 0; p < DY_PARTS; p++) {
            parts[p].lfo_val = dx_lfo_sample(&parts[p].lfo);
            parts[p].lfo_delay = dx_lfo_delay(&parts[p].lfo);
        }
    render_group(group);

    int active = 0;
    for (int i = 0; i < DY_MAX_VOICES; i++) active += voices[i].live;
    dy_active = (uint8_t)active;

    float vol = (float)dy_value[P_VOLUME] * (1.0f / 100.0f);
    float gain = vol * vol * GAIN;
    float reverb = (float)dy_value[P_REVERB] * (1.0f / 127.0f);
    float chorus = dy_value[P_CHTYPE] >= 2 ? (float)dy_value[P_CHSEND] * (1.0f / 127.0f) : 0.0f;
    /* into the multi-effect only once the effects task has it running */
    int out = dy_value[P_MFTYPE] && va_fx_mfx_active >= 0 ? VA_MFX_LEFT : VA_OUT_L;
    for (int i = 0; i < N; i++) {
        float l = sat(ring[0][ring_at + i] * gain) * OUT_SCALE;
        float r = sat(ring[1][ring_at + i] * gain) * OUT_SCALE;
        ring[0][ring_at + i] = ring[1][ring_at + i] = 0.0f;
        float mid = (l + r) * 0.5f;
        for (int c = 0; c < VA_BUS_CHANNELS; c++) bus[i][c] = 0.0f;
        bus[i][out] = l;
        bus[i][out + 1] = r;
        bus[i][VA_SEND_REVERB] = mid * reverb;
        bus[i][VA_SEND_CHORUS] = mid * chorus;
    }
    ring_at = (ring_at + N) & (RING - 1);

    /* CPU guard: if this block took too long, drop a voice and lower the limit */
    uint32_t t = va_ticks_since(t0);
    dy_ticks = t;
    if (t > dy_ticks_peak) dy_ticks_peak = t;
    load_meter(t);
    if (t > CPU_HIGH && voice_limit > DY_MIN_VOICES) {
        dy_overloads++;
        voice_limit--;
        voices[voice_limit].live = voices[voice_limit].keydown = voices[voice_limit].sustained = 0;
    }
    dy_voice_limit = (uint8_t)voice_limit;
}

void instrument_init(void)
{
    for (int i = 0; i < DY_MAX_VOICES; i++) dx_note_reset(&voices[i].note);
    for (int i = 0; i < RING; i++) ring[0][i] = ring[1][i] = 0.0f;
    dy_params_init();
    for (int p = 0; p < DY_PARTS; p++) {
        struct part *pt = &parts[p];
        pt->bend_cc = 0x2000;
        pt->volume = pt->expr = 1.0f;
        pt->cc_volume = 100;
        pt->cc_expr = 127;
        dy_voice_init(dy_voice[p]);
        dx_lfo_reset(&pt->lfo, dy_voice[p] + DXV_LFO_SPEED);
        controllers_update(p);
    }
    dy_refresh_values();
    dy_panel_init();
}

/* installs the CHLD-task hook (va_service); the LCD is drawn by the panel code */
int instrument_status(char *line) { (void)line; return 0; }
