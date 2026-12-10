/* Mod-DX7 parameters: the DX7 voice (with a selector for the six operators), the instrument's play settings
 * (the DX7's "function" parameters) and the VariOS effects. Integer code only. */
#include "moddx7.h"
#include "fx.h"
#include "patch.h"
#include "nrpn.h"

volatile uint8_t dy_value[NPARAM];
volatile uint8_t dy_channel, dy_voices = DY_DEF_VOICES, dy_jump, dy_cc_edit;
volatile uint8_t dy_preview, dy_panic, dy_edited;
uint8_t dy_voice[DY_PARTS][DX_SIZE];
volatile uint32_t dy_voice_rev[DY_PARTS], dy_voice_new[DY_PARTS];
volatile uint8_t dy_part_edited[DY_PARTS];

/* ---------- the voice ---------- */

static const uint8_t op_max[DX_OP_SIZE] = { 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 3, 3, 7, 3, 7, 99, 1, 31, 99, 14 };
static const uint8_t common_max[19] = { 99, 99, 99, 99, 99, 99, 99, 99, 31, 7, 1, 99, 99, 99, 99, 1, 5, 7, 48 };

void dy_voice_clamp(uint8_t *v)
{
    for (int i = 0; i < 6 * DX_OP_SIZE; i++) {
        int k = i;
        while (k >= DX_OP_SIZE) k -= DX_OP_SIZE;
        if (v[i] > op_max[k]) v[i] = op_max[k];
    }
    for (int i = 0; i < 19; i++) if (v[126 + i] > common_max[i]) v[126 + i] = common_max[i];
    for (int i = DXV_NAME; i < DXV_NAME + DX_NAME_LEN; i++) v[i] &= 127;
    v[DXV_OP_ON] &= 63;
}

/* the 128-byte voice of a 32-voice dump (Dexed: Cartridge::unpackProgram) */
void dy_voice_unpack(uint8_t *v, const uint8_t *p)
{
    for (int op = 0; op < 6; op++) {
        const uint8_t *s = p + op * 17;
        uint8_t *d = v + op * DX_OP_SIZE;
        for (int i = 0; i < 11; i++) d[i] = s[i] & 127;
        d[DXO_LC] = s[11] & 3;
        d[DXO_RC] = (s[11] >> 2) & 3;
        d[DXO_RS] = s[12] & 7;
        d[DXO_DETUNE] = (s[12] >> 3) & 15;
        d[DXO_AMS] = s[13] & 3;
        d[DXO_KVS] = (s[13] >> 2) & 7;
        d[DXO_OL] = s[14] & 127;
        d[DXO_MODE] = s[15] & 1;
        d[DXO_COARSE] = (s[15] >> 1) & 31;
        d[DXO_FINE] = s[16] & 127;
    }
    for (int i = 0; i < 8; i++) v[DXV_PR1 + i] = p[102 + i] & 127;
    v[DXV_ALG] = p[110] & 31;
    v[DXV_FEEDBACK] = p[111] & 7;
    v[DXV_OSC_SYNC] = (p[111] >> 3) & 1;
    for (int i = 0; i < 4; i++) v[DXV_LFO_SPEED + i] = p[112 + i] & 127;
    v[DXV_LFO_SYNC] = p[116] & 1;
    v[DXV_LFO_WAVE] = (p[116] >> 1) & 7;
    v[DXV_PMS] = (p[116] >> 4) & 7;
    v[DXV_TRANSPOSE] = p[117] & 127;
    for (int i = 0; i < DX_NAME_LEN; i++) v[DXV_NAME + i] = p[118 + i] & 127;
    v[DXV_OP_ON] = 0x3F;
    dy_voice_clamp(v);
}

void dy_voice_pack(uint8_t *p, const uint8_t *v)
{
    for (int op = 0; op < 6; op++) {
        uint8_t *d = p + op * 17;
        const uint8_t *s = v + op * DX_OP_SIZE;
        for (int i = 0; i < 11; i++) d[i] = s[i];
        d[11] = (uint8_t)(s[DXO_LC] | s[DXO_RC] << 2);
        d[12] = (uint8_t)(s[DXO_RS] | s[DXO_DETUNE] << 3);
        d[13] = (uint8_t)(s[DXO_AMS] | s[DXO_KVS] << 2);
        d[14] = s[DXO_OL];
        d[15] = (uint8_t)(s[DXO_MODE] | s[DXO_COARSE] << 1);
        d[16] = s[DXO_FINE];
    }
    for (int i = 0; i < 8; i++) p[102 + i] = v[DXV_PR1 + i];
    p[110] = v[DXV_ALG];
    p[111] = (uint8_t)(v[DXV_FEEDBACK] | v[DXV_OSC_SYNC] << 3);
    for (int i = 0; i < 4; i++) p[112 + i] = v[DXV_LFO_SPEED + i];
    p[116] = (uint8_t)(v[DXV_LFO_SYNC] | v[DXV_LFO_WAVE] << 1 | v[DXV_PMS] << 4);
    p[117] = v[DXV_TRANSPOSE];
    for (int i = 0; i < DX_NAME_LEN; i++) p[118 + i] = v[DXV_NAME + i];
}

/* the DX7's initial voice: one operator, algorithm 1 */
void dy_voice_init(uint8_t *v)
{
    static const uint8_t op[DX_OP_SIZE] = { 99, 99, 99, 99, 99, 99, 99, 0, 39, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 7 };
    static const uint8_t common[19] = { 99, 99, 99, 99, 50, 50, 50, 50, 0, 0, 1, 35, 0, 0, 0, 1, 0, 3, 24 };
    static const char name[] = "INIT VOICE";
    for (int i = 0; i < 6 * DX_OP_SIZE; i++) {
        int k = i;
        while (k >= DX_OP_SIZE) k -= DX_OP_SIZE;
        v[i] = op[k];
    }
    v[5 * DX_OP_SIZE + DXO_OL] = 99;                    /* OP1 is stored last */
    for (int i = 0; i < 19; i++) v[126 + i] = common[i];
    for (int i = 0; i < DX_NAME_LEN; i++) v[DXV_NAME + i] = (uint8_t)name[i];
    v[DXV_OP_ON] = 0x3F;
}

void dy_voice_name(const uint8_t *name, char *out)
{
    for (int i = 0; i < DX_NAME_LEN; i++) {
        int c = name[i] & 127;
        out[i] = c >= 32 && c < 127 ? (char)c : ' ';
    }
    out[DX_NAME_LEN] = 0;
}

/* ---------- the table ---------- */

enum { F_NUM, F_NAME, F_PLUS1, F_SIGNED7, F_SIGNED24, F_TUNE, F_BP, F_NOTE, F_PAN };

static const char *const n_offon[] = { "Off", "On" };
static const char *const n_wave[] = { "Tri", "SawDn", "SawUp", "Squar", "Sine", "S&H" };
static const char *const n_op[] = { "OP1", "OP2", "OP3", "OP4", "OP5", "OP6" };
static const char *const n_mode[] = { "Ratio", "Fixed" };
static const char *const n_curve[] = { "-Lin", "-Exp", "+Exp", "+Lin" };
static const char *const n_mono[] = { "Poly", "Mono" };
static const char *const n_assign[] = { "Off", "Pitch", "Amp", "P+Amp", "EG", "P+EG", "A+EG", "All" };
static const char *const n_engine[] = { "MarkI", "Modrn" };

static const char *const n_playmode[] = { "Singl", "Dual", "Split", "Multi" };
static const char *const n_part[] = { "A", "B" };
static const char *const n_octave[] = { "-2", "-1", "0", "+1", "+2" };

#define CNT(a)                  (sizeof a / sizeof a[0])
#define SEL(label, cc, def, names)  { label, cc, CNT(names), def, F_NAME, names }
#define RNG(label, cc, count, def)  { label, cc, count, def, F_NUM, 0 }       /* 0 .. count - 1 */
#define VAL(label, cc, def)         { label, cc, 0, def, F_NUM, 0 }           /* 0 .. 127 */

const struct va_param dy_params[NPARAM] = {
    [P_ALG] = { "Algo", 21, 32, 0, F_PLUS1, 0 },     [P_FEEDBACK] = RNG("Fdbk", 22, 8, 0),
    [P_TRANSPOSE] = { "Trans", 14, 49, 24, F_SIGNED24, 0 },
    [P_LFO_SPEED] = RNG("Speed", 76, 100, 35),       [P_LFO_DELAY] = RNG("Delay", 78, 100, 0),
    [P_LFO_WAVE] = SEL("Wave", 79, 0, n_wave),       [P_LFO_PMD] = RNG("PMD", 77, 100, 0),
    [P_LFO_AMD] = RNG("AMD", 23, 100, 0),            [P_PMS] = RNG("PMS", 24, 8, 3),
    [P_LFO_SYNC] = SEL("KySyn", 25, 1, n_offon),     [P_OSC_SYNC] = SEL("OscSy", 26, 1, n_offon),
    [P_PR1] = RNG("PR1", 54, 100, 99),               [P_PR2] = RNG("PR2", 55, 100, 99),
    [P_PR3] = RNG("PR3", 56, 100, 99),               [P_PR4] = RNG("PR4", 57, 100, 99),
    [P_PL1] = RNG("PL1", 58, 100, 50),               [P_PL2] = RNG("PL2", 59, 100, 50),
    [P_PL3] = RNG("PL3", 60, 100, 50),               [P_PL4] = RNG("PL4", 61, 100, 50),
    [P_OP] = SEL("Oper", 27, 0, n_op),               [P_OP_ON] = SEL("On", 28, 1, n_offon),
    [P_OL] = RNG("Level", 29, 100, 0),               [P_MODE] = SEL("Mode", 30, 0, n_mode),
    [P_COARSE] = RNG("Coars", 31, 32, 1),            [P_FINE] = RNG("Fine", 42, 100, 0),
    [P_DETUNE] = { "Detun", 43, 15, 7, F_SIGNED7, 0 },
    [P_KVS] = RNG("Veloc", 44, 8, 0),                [P_AMS] = RNG("AMS", 45, 4, 0),
    [P_R1] = RNG("R1", 46, 100, 99),                 [P_R2] = RNG("R2", 47, 100, 99),
    [P_R3] = RNG("R3", 48, 100, 99),                 [P_R4] = RNG("R4", 49, 100, 99),
    [P_L1] = RNG("L1", 50, 100, 99),                 [P_L2] = RNG("L2", 51, 100, 99),
    [P_L3] = RNG("L3", 52, 100, 99),                 [P_L4] = RNG("L4", 53, 100, 0),
    [P_BP] = { "Break", 62, 100, 39, F_BP, 0 },      [P_LD] = RNG("LDpth", 63, 100, 0),
    [P_RD] = RNG("RDpth", 66, 100, 0),               [P_LC] = SEL("LCurv", 67, 0, n_curve),
    [P_RC] = SEL("RCurv", 68, 0, n_curve),           [P_RS] = RNG("RateS", 69, 8, 0),

    [P_MONO] = SEL("Mode", 114, 0, n_mono),           [P_BEND] = RNG("Bend", 16, 13, 2),
    [P_STEP] = RNG("Step", 80, 13, 0),               [P_PORTA] = SEL("Porta", 65, 0, n_offon),
    [P_PORTA_TIME] = VAL("Time", 5, 0),             [P_GLISS] = SEL("Gliss", 81, 0, n_offon),
    [P_WHEEL_RANGE] = RNG("Range", 82, 100, 99),     [P_WHEEL_ASSIGN] = SEL("To", 83, 1, n_assign),
    [P_AT_RANGE] = RNG("Range", 84, 100, 0),         [P_AT_ASSIGN] = SEL("To", 85, 0, n_assign),
    [P_BREATH_RANGE] = RNG("Range", 86, 100, 0),     [P_BREATH_ASSIGN] = SEL("To", 87, 0, n_assign),
    [P_FOOT_RANGE] = RNG("Range", 88, 100, 0),       [P_FOOT_ASSIGN] = SEL("To", 89, 0, n_assign),
    [P_VOLUME] = VAL("Vol", 20, 100),                [P_ENGINE] = SEL("Engin", 90, 0, n_engine),
    [P_TUNE] = { "Tune", 15, 0, 64, F_TUNE, 0 },

    VA_FX_PARAMS(P_FX, F_NUM, F_NAME),

    [P_PLAYMODE] = SEL("Mode", VA_NRPN(32), 0, n_playmode),   [P_EDIT] = SEL("Edit", VA_NRPN(33), 0, n_part),
    [P_SPLIT] = { "Split", VA_NRPN(34), 0, 60, F_NOTE, 0 },   [P_B_CHANNEL] = { "B Ch", VA_NRPN(35), 16, 1, F_PLUS1, 0 },
    [P_A_LEVEL] = VAL("Level", VA_NRPN(36), 100),             [P_A_PAN] = { "Pan", VA_NRPN(37), 0, 64, F_PAN, 0 },
    [P_A_OCTAVE] = SEL("Oct", VA_NRPN(38), 2, n_octave),      [P_B_LEVEL] = VAL("Level", VA_NRPN(39), 100),
    [P_B_PAN] = { "Pan", VA_NRPN(40), 0, 64, F_PAN, 0 },     [P_B_OCTAVE] = SEL("Oct", VA_NRPN(41), 2, n_octave),
    [P_B_DETUNE] = { "Detun", VA_NRPN(42), 0, 64, F_TUNE, 0 },
};

const struct va_page dy_pages[NPAGES] = {
    VA_PAGE("VOICE", VA_PAGE_HOME),
    VA_PAGE("PARTS", P_PLAYMODE, P_EDIT, P_SPLIT),
    VA_PAGE("PART A", P_A_LEVEL, P_A_PAN, P_A_OCTAVE),
    VA_PAGE("PART B", P_B_LEVEL, P_B_PAN, P_B_OCTAVE, P_B_DETUNE, P_B_CHANNEL),
    VA_PAGE("ALGORITHM", P_ALG, P_FEEDBACK, P_OSC_SYNC, P_TRANSPOSE),
    VA_PAGE("OPERATOR", P_OP, P_OP_ON, P_OL, P_MODE, P_COARSE, P_FINE, P_DETUNE,
            P_R1, P_R2, P_R3, P_R4, P_L1, P_L2, P_L3, P_L4,
            P_BP, P_LD, P_RD, P_LC, P_RC, P_RS, P_KVS, P_AMS),
    VA_PAGE("LFO", P_LFO_WAVE, P_LFO_SPEED, P_LFO_DELAY, P_LFO_PMD, P_LFO_AMD, P_PMS, P_LFO_SYNC),
    VA_PAGE("PITCH EG", P_PR1, P_PR2, P_PR3, P_PR4, P_PL1, P_PL2, P_PL3, P_PL4),
    VA_PAGE("PLAY", P_MONO, P_BEND, P_STEP, P_PORTA, P_PORTA_TIME, P_GLISS),
    VA_PAGE("WHEEL", P_WHEEL_RANGE, P_WHEEL_ASSIGN),
    VA_PAGE("AFTERTOUCH", P_AT_RANGE, P_AT_ASSIGN),
    VA_PAGE("BREATH", P_BREATH_RANGE, P_BREATH_ASSIGN),
    VA_PAGE("FOOT", P_FOOT_RANGE, P_FOOT_ASSIGN),
    VA_PAGE("GLOBAL", P_VOLUME, P_ENGINE, P_TUNE),
    VA_FX_PAGES(P_FX, P_VOLUME),
};

/* where each voice parameter lives in the voice; operator parameters: offset within the selected operator */
static const uint8_t common_at[P_OP] = {
    DXV_ALG, DXV_FEEDBACK, DXV_TRANSPOSE, DXV_LFO_SPEED, DXV_LFO_DELAY, DXV_LFO_WAVE, DXV_LFO_PMD, DXV_LFO_AMD,
    DXV_PMS, DXV_LFO_SYNC, DXV_OSC_SYNC, DXV_PR1, DXV_PR1 + 1, DXV_PR1 + 2, DXV_PR1 + 3, DXV_PL1, DXV_PL1 + 1,
    DXV_PL1 + 2, DXV_PL1 + 3
};
static const uint8_t op_at[P_VOICE_END - P_OL] = {
    DXO_OL, DXO_MODE, DXO_COARSE, DXO_FINE, DXO_DETUNE, DXO_KVS, DXO_AMS, DXO_R1, DXO_R2, DXO_R3, DXO_R4, DXO_L1,
    DXO_L2, DXO_L3, DXO_L4, DXO_BP, DXO_LD, DXO_RD, DXO_LC, DXO_RC, DXO_RS
};

static int clamp_param(int p, int v)
{
    int max = va_param_max(&dy_params[p]);
    return v < 0 ? 0 : v > max ? max : v;
}

void dy_refresh_values(void)
{
    const uint8_t *voice = dy_voice[DY_EDIT];
    for (int p = 0; p < P_OP; p++) dy_value[p] = (uint8_t)clamp_param(p, voice[common_at[p]]);
    int op = 5 - dy_value[P_OP];                /* OP1 is stored last */
    dy_value[P_OP_ON] = (voice[DXV_OP_ON] >> op) & 1;
    for (int p = P_OL; p < P_VOICE_END; p++)
        dy_value[p] = (uint8_t)clamp_param(p, voice[op * DX_OP_SIZE + op_at[p - P_OL]]);
}

void dy_patch_name_from_voice(void)
{
    char n[DX_NAME_LEN + 1];
    dy_voice_name(dy_voice[DY_EDIT] + DXV_NAME, n);
    int k = 0;
    for (; k < DX_NAME_LEN && n[k]; k++) dy_name[k] = n[k];
    while (k > 0 && dy_name[k - 1] == ' ') k--;
    for (; k <= VA_PATCH_NAME; k++) dy_name[k] = 0;
}

void dy_voice_loaded(int part, int edited)
{
    dy_voice_new[part]++;
    dy_part_edited[part] = (uint8_t)edited;
    if (part == DY_EDIT) {
        dy_edited = (uint8_t)edited;
        dy_refresh_values();
        dy_patch_name_from_voice();
    }
}

void dy_set(int param, int value)
{
    if (param < 0 || param >= NPARAM) return;
    value = clamp_param(param, value);
    if (param == P_OP || param == P_EDIT) {     /* only what is shown changes */
        if (param == P_EDIT) {
            dy_part_edited[DY_EDIT] = dy_edited;
            dy_edited = dy_part_edited[value];
        }
        dy_value[param] = (uint8_t)value;
        dy_refresh_values();
        return;
    }
    if (param >= P_FX && param < P_FX + VA_FXP_COUNT) { va_fx_set(&dy_value[P_FX], param - P_FX, value); return; }
    dy_value[param] = (uint8_t)value;
    if (param < P_VOICE_END) {
        int op = 5 - dy_value[P_OP];
        uint8_t *voice = dy_voice[DY_EDIT];
        if (param < P_OP) voice[common_at[param]] = (uint8_t)value;
        else if (param == P_OP_ON)
            voice[DXV_OP_ON] = (uint8_t)((voice[DXV_OP_ON] & ~(1 << op)) | value << op);
        else voice[op * DX_OP_SIZE + op_at[param - P_OL]] = (uint8_t)value;
        dy_voice_rev[DY_EDIT]++;
        dy_edited = 1;
    }
}

static void defaults(void)
{
    for (int p = P_VOICE_END; p < NPARAM; p++) dy_value[p] = dy_params[p].def;
    dy_value[P_OP] = 0;
}

/* ---------- patches ---------- */

char dy_name[VA_PATCH_NAME + 1] = "Init";
#define VOICES_BYTES    (DY_PARTS * DX_SIZE)

/* the voices first, then the settings (the voice's own parameters are a view of the voices) */
static void apply_patch(const uint8_t *v, const uint8_t *extra, int extra_len)
{
    for (int p = P_VOICE_END; p < NPARAM; p++) dy_value[p] = v[p];
    if (extra_len >= VOICES_BYTES) {
        char name[VA_PATCH_NAME];
        for (int i = 0; i < VA_PATCH_NAME; i++) name[i] = dy_name[i];
        for (int part = 0; part < DY_PARTS; part++) {
            for (int i = 0; i < DX_SIZE; i++) dy_voice[part][i] = extra[part * DX_SIZE + i];
            dy_voice_clamp(dy_voice[part]);
            dy_voice_loaded(part, 0);
        }
        for (int i = 0; i < VA_PATCH_NAME; i++) dy_name[i] = name[i];   /* the patch's name, not the voice's */
    }
    dy_part_edited[0] = dy_part_edited[1] = 0;
    dy_user = va_patch_slot >= VA_NFACTORY;
    dy_cart = 0;
    dy_refresh_values();
}

volatile uint8_t dy_user;

static int capture(uint8_t *extra)
{
    for (int part = 0; part < DY_PARTS; part++)
        for (int i = 0; i < DX_SIZE; i++) extra[part * DX_SIZE + i] = dy_voice[part][i];
    dy_cart = 0;                        /* saved: it is one of ours now */
    dy_user = 1;
    return VOICES_BYTES;
}

/* a new name goes into the edit part's voice too (its first 10 characters): Store syx keeps it */
static void renamed(void)
{
    int end = 0;
    for (int i = 0; i < DX_NAME_LEN; i++) {
        if (!dy_name[i]) end = 1;
        dy_voice[DY_EDIT][DXV_NAME + i] = end ? ' ' : (uint8_t)(dy_name[i] & 127);
    }
    dy_voice_rev[DY_EDIT]++;
}

static uint8_t bank_image[VA_BANK_BYTES(NPARAM, VOICES_BYTES)];

/* the Init sound: INIT VOICE in both parts, the defaults with the effect types' own settings */
static void init_patch(uint8_t *values, uint8_t *extra)
{
    for (int part = 0; part < DY_PARTS; part++) dy_voice_init(extra + part * DX_SIZE);
    va_fx_factory(&values[P_FX]);
}

static int is_slot(void) { return !dy_cart; }

static const struct va_patch_def patch_def = {
    "B:\\Mod-DX7.bnk", dy_params, NPARAM, VOICES_BYTES, bank_image, dy_value, dy_name, &dy_edited,
    0, apply_patch, capture, 1, 0, init_patch, is_slot,         /* the SysEx files are the factory sounds: no Factory bank */
};

void dy_params_init(void)
{
    defaults();
    va_patch_init(&patch_def);
    va_patch_on_rename(renamed);
}

void dy_settings_reset(void) { defaults(); }

static void number(char *out, int v)
{
    if (v < 0) *out++ = '-', v = -v;
    *va_dec(out, (uint32_t)v) = 0;
}

void dy_format(int param, int v, char *out)
{
    const struct va_param *d = &dy_params[param];
    switch (d->fmt) {
    case F_NAME: *va_str(out, d->names[v]) = 0; break;
    case F_PLUS1: number(out, v + 1); break;
    case F_SIGNED7: if (v > 7) *out++ = '+'; number(out, v - 7); break;
    case F_SIGNED24: if (v > 24) *out++ = '+'; number(out, v - 24); break;
    case F_TUNE: if (v > 64) *out++ = '+'; number(out, v - 64); break;
    case F_NOTE: {                              /* MIDI note, 60 = C4 */
        static const char names[12][3] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        int octave = -1, k = v;
        while (k >= 12) k -= 12, octave++;
        out = va_str(out, names[k]);
        number(out, octave);
        break;
    }
    case F_PAN:
        if (v == 64) { *va_str(out, "Mid") = 0; break; }
        *out++ = v < 64 ? 'L' : 'R';
        number(out, v < 64 ? 64 - v : v - 64);
        break;
    case F_BP: {                                /* break point as a note, 0 = A-1 (the DX7's own numbering) */
        static const char names[12][3] = { "A", "A#", "B", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#" };
        int octave = -1, k = v;
        while (k >= 12) k -= 12, octave++;
        if (k >= 3) octave++;
        out = va_str(out, names[k]);
        number(out, octave);
        break;
    }
    default: number(out, v); break;
    }
}
