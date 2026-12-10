/* Mod-Phys factory patches (included by params.c): {parameter, value} pairs over the defaults, ended by 255. */
static const uint8_t f_init[] = { 255 };
static const uint8_t f_1[] = {      /* Nylon Guitar */
    P_VOICES, 7, P_EXCITER, 0, P_POSITION, 30, P_HARDNESS, 62, P_NOISE, 25, P_DECAY, 72, P_RELEASE, 30,
    P_BRIGHT, 55, P_BODY, 1, P_BODYMIX, 70, P_RVTYPE, 3, P_RVSEND, 35, 255,
};
static const uint8_t f_2[] = {      /* Steel Guitar */
    P_VOICES, 7, P_EXCITER, 0, P_POSITION, 16, P_HARDNESS, 100, P_NOISE, 30, P_DECAY, 88, P_RELEASE, 35,
    P_BRIGHT, 92, P_STIFF, 12, P_DETUNE, 45, P_BODY, 1, P_BODYMIX, 45, P_RVTYPE, 4, P_RVSEND, 35, 255,
};
static const uint8_t f_3[] = {      /* Harp */
    P_VOICES, 11, P_EXCITER, 0, P_POSITION, 64, P_HARDNESS, 58, P_NOISE, 5, P_DECAY, 82, P_RELEASE, 70,
    P_BRIGHT, 66, P_BODY, 3, P_BODYMIX, 35, P_SPREAD, 90, P_RVTYPE, 6, P_RVSEND, 55, 255,
};
static const uint8_t f_4[] = {      /* Finger Bass */
    P_VOICES, 3, P_EXCITER, 0, P_POSITION, 35, P_HARDNESS, 55, P_NOISE, 10, P_DECAY, 70, P_RELEASE, 22,
    P_BRIGHT, 58, P_TRANSPOSE, 24, P_BODY, 3, P_BODYMIX, 30, P_SPREAD, 0, 255,
};
static const uint8_t f_5[] = {      /* Clavi */
    P_VOICES, 7, P_EXCITER, 1, P_POSITION, 8, P_HARDNESS, 110, P_NOISE, 20, P_DECAY, 60, P_RELEASE, 12,
    P_BRIGHT, 105, P_STIFF, 6, 255,
};
static const uint8_t f_6[] = {      /* Hammer Str */
    P_VOICES, 7, P_EXCITER, 1, P_POSITION, 14, P_HARDNESS, 72, P_NOISE, 8, P_DECAY, 84, P_RELEASE, 24, P_BRIGHT, 72,
    P_STIFF, 40, P_DETUNE, 28, P_BODY, 3, P_BODYMIX, 35, P_RVTYPE, 5, P_RVSEND, 35, 255,
};
static const uint8_t f_7[] = {      /* Bowed Cello */
    P_VOICES, 3, P_EXCITER, 2, P_POSITION, 35, P_FORCE, 70, P_NOISE, 15, P_VELSENS, 60, P_ATTACK, 28, P_RELEASE, 30,
    P_DECAY, 90, P_BRIGHT, 55, P_BODY, 2, P_BODYMIX, 55, P_VIBDEPTH, 45, P_VIBRATE, 52, P_RVTYPE, 5, P_RVSEND, 45, 255,
};
static const uint8_t f_8[] = {      /* Solo Violin */
    P_VOICES, 0, P_MODE, 1, P_GLIDE, 15, P_EXCITER, 2, P_POSITION, 28, P_FORCE, 80, P_NOISE, 12, P_ATTACK, 20,
    P_RELEASE, 22, P_DECAY, 100, P_BRIGHT, 82, P_BODY, 2, P_BODYMIX, 75, P_VIBDEPTH, 55, P_VIBRATE, 60, P_RVTYPE, 6,
    P_RVSEND, 45, 255,
};
static const uint8_t f_9[] = {      /* Clarinet */
    P_VOICES, 0, P_MODE, 1, P_GLIDE, 5, P_EXCITER, 3, P_HARDNESS, 60, P_FORCE, 60, P_NOISE, 14, P_ATTACK, 12,
    P_RELEASE, 16, P_BRIGHT, 62, P_VIBDEPTH, 20, P_RVTYPE, 4, P_RVSEND, 35, 255,
};
static const uint8_t f_10[] = {      /* Flute */
    P_VOICES, 0, P_MODE, 1, P_EXCITER, 4, P_POSITION, 40, P_FORCE, 55, P_NOISE, 35, P_ATTACK, 14, P_RELEASE, 18,
    P_BRIGHT, 60, P_VIBDEPTH, 35, P_VIBRATE, 55, P_RVTYPE, 6, P_RVSEND, 45, 255,
};
static const uint8_t f_11[] = {      /* Marimba */
    P_VOICES, 7, P_EXCITER, 5, P_STRUCT, 1, P_MODES, 7, P_POSITION, 20, P_HARDNESS, 60, P_DECAY, 75, P_RELEASE, 80,
    P_BRIGHT, 60, P_SPREAD, 70, P_RVTYPE, 4, P_RVSEND, 35, 255,
};
static const uint8_t f_12[] = {      /* Vibraphone */
    P_VOICES, 7, P_EXCITER, 5, P_STRUCT, 2, P_MODES, 9, P_POSITION, 22, P_HARDNESS, 68, P_DECAY, 88, P_RELEASE, 30,
    P_BRIGHT, 75, P_SPREAD, 70, P_RVTYPE, 5, P_RVSEND, 40, 255,
};
static const uint8_t f_13[] = {      /* Church Bell */
    P_VOICES, 3, P_EXCITER, 5, P_STRUCT, 3, P_MODES, 15, P_POSITION, 30, P_HARDNESS, 88, P_DECAY, 100,
    P_RELEASE, 90, P_BRIGHT, 85, P_RVTYPE, 7, P_RVSEND, 55, 255,
};
static const uint8_t f_14[] = {      /* Organ Plenum */
    P_EXCITER, 6, P_VELSENS, 0, P_FORCE, 64, P_VIBDELAY, 0, P_SPREAD, 60, P_VOICES, 9, P_PIPE, 0, P_MODES, 23,
    P_STOP16, 55, P_STOP8, 127, P_STOP4, 105, P_STOP223, 70, P_STOP2, 85, P_MIXTURE, 75, P_ATTACK, 10,
    P_RELEASE, 14, P_BRIGHT, 80, P_HARDNESS, 40, P_NOISE, 15, P_RVTYPE, 7, P_RVSEND, 60, P_SAG, 45, 255,
};
static const uint8_t f_15[] = {      /* Skin Drums */
    P_VOICES, 5, P_EXCITER, 5, P_STRUCT, 5, P_MODES, 19, P_POSITION, 28, P_HARDNESS, 72, P_DECAY, 55, P_RELEASE, 90,
    P_BRIGHT, 70, P_RVTYPE, 3, P_RVSEND, 25, 255,
};
static const char factory_name[VA_FACTORY_BUILTIN][MP_NAME] = {
    "Init", "Nylon Guitar", "Steel Guitar", "Harp", "Finger Bass", "Clavi", "Hammer Str", "Bowed Cello",
    "Solo Violin", "Clarinet", "Flute", "Marimba", "Vibraphone", "Church Bell", "Organ Plenum", "Skin Drums",
};
static const uint8_t *const factory[VA_FACTORY_BUILTIN] = {
    f_init, f_1, f_2, f_3, f_4, f_5, f_6, f_7,
    f_8, f_9, f_10, f_11, f_12, f_13, f_14, f_15,
};
