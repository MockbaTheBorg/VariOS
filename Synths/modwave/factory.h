/* MOD-WAVE factory patches (included by ../modcz/params.c). The wave numbers are positions in the card set that
 * card.py writes to B:\WAV (name order). */
enum {
    W_SAW, W_SQUARE, W_TRI, W_SAWBR, W_DRAWB, W_VOICE, W_BELL, W_TINE, W_CLAV, W_CHIP, W_CELLO, W_FLUTE, W_SINEH,
    W_ORGLP, W_EPLP, W_GTRLP, W_VIOLP, W_SAXLP, W_AAHLP, W_SPECT, W_NOILP,
    W_MARIM, W_VIBES, W_LPNO, W_MPNO, W_NYLON, W_PBASS, W_CLRNT, W_PIZZ, W_MALLT, W_VTINE, W_THUMP,
};
static const char factory_name[VA_FACTORY_BUILTIN][NAME_LEN + 1] = {
    "Init", "LA Piano", "Choir Pad", "Organ", "Pick Bass", "Mallet Bell", "Nylon", "Strings",
    "E.Piano", "Sax Lead", "Clav", "Marimba", "Vibes", "Flute", "Chip Tune", "Thump Bass",
};
static const uint8_t f_init[] = { 255 };
static const uint8_t f_piano[] = {
    P_W1, W_MPNO, P_W2, W_EPLP, P_L2, 80, P_T2, 65,
    P_CUTOFF, 75, P_CONTOUR, 50, P_FA, 0, P_FD, 80, P_FS, 20, P_LA, 0, P_LD, 88, P_LS, 30,
    P_KBDTR, 2, P_VELF, 35, P_VELL, 60, P_REVERB, 35, P_VOLUME, 80, 255,
};
static const uint8_t f_choir[] = {
    P_W1, W_AAHLP, P_W2, W_VOICE, P_L2, 100, P_T2, 66, P_W3, W_AAHLP, P_R3, 4, P_L3, 50, P_T3, 62,
    P_CUTOFF, 75, P_CONTOUR, 25, P_FA, 55, P_FD, 85, P_FS, 80, P_LA, 45, P_LD, 85, P_LS, 115,
    P_BOARD, 40, P_REVERB, 85, P_CHTYPE, 2, P_VOLUME, 56, 255,
};
static const uint8_t f_organ[] = {
    P_W1, W_ORGLP, P_W2, W_DRAWB, P_R2, 4, P_L2, 70,
    P_CUTOFF, 105, P_LA, 0, P_LD, 40, P_LS, 127, P_REVERB, 30, P_CHTYPE, 2, P_VOLUME, 66, 255,
};
static const uint8_t f_bass[] = {
    P_W1, W_PBASS, P_R1, 3, P_W2, W_SAW, P_R2, 2, P_L2, 80,
    P_CUTOFF, 30, P_EMPH, 25, P_CONTOUR, 80, P_FA, 0, P_FD, 60, P_FS, 25, P_LA, 0, P_LD, 70, P_LS, 105,
    P_KBDTR, 1, P_VELF, 35, P_VMODE, VM_MONO, P_VOLUME, 76, 255,
};
static const uint8_t f_bell[] = {
    P_W1, W_MALLT, P_W2, W_BELL, P_L2, 75, P_W3, W_SINEH, P_R3, 4, P_L3, 45, P_T3, 66,
    P_CUTOFF, 85, P_CONTOUR, 25, P_FD, 85, P_FS, 0, P_LA, 0, P_LD, 92, P_LS, 0,
    P_VELF, 40, P_VELL, 60, P_REVERB, 70, P_VOLUME, 72, 255,
};
static const uint8_t f_nylon[] = {      /* velocity moves the start of the pluck: soft notes skip the attack */
    P_W1, W_NYLON, P_W2, W_GTRLP, P_L2, 75, P_SPLIT, 50, P_SLOT1, S_VEL, P_SLOT1 + 1, D_SHP1, P_SLOT1 + 2, 15,
    P_CUTOFF, 65, P_CONTOUR, 55, P_FA, 0, P_FD, 75, P_FS, 20, P_LA, 0, P_LD, 85, P_LS, 25,
    P_KBDTR, 2, P_VELF, 30, P_VELL, 55, P_REVERB, 40, P_VOLUME, 80, 255,
};
static const uint8_t f_strings[] = {
    P_W1, W_VIOLP, P_W2, W_CELLO, P_L2, 100, P_T2, 66, P_W3, W_SAW, P_L3, 60, P_T3, 62, P_SPREAD, 50,
    P_CUTOFF, 65, P_CONTOUR, 30, P_FA, 55, P_FD, 85, P_FS, 80, P_LA, 45, P_LD, 85, P_LS, 115,
    P_KBDTR, 1, P_BOARD, 35, P_REVERB, 75, P_CHTYPE, 2, P_VOLUME, 54, 255,
};
static const uint8_t f_epiano[] = {
    P_W1, W_LPNO, P_W2, W_TINE, P_L2, 70, P_T2, 65,
    P_CUTOFF, 70, P_CONTOUR, 45, P_FA, 0, P_FD, 80, P_FS, 30, P_LA, 0, P_LD, 86, P_LS, 35,
    P_KBDTR, 2, P_VELF, 40, P_VELL, 55, P_CHTYPE, 2, P_REVERB, 30, P_VOLUME, 80, 255,
};
static const uint8_t f_sax[] = {
    P_W1, W_SAXLP, P_W2, W_CLRNT, P_L2, 45,
    P_CUTOFF, 60, P_EMPH, 20, P_CONTOUR, 55, P_FA, 35, P_FD, 70, P_FS, 60, P_LA, 25, P_LS, 115,
    P_VMODE, VM_LEGATO, P_GLIDE, 15, P_REVERB, 40, P_VOLUME, 78,
    P_MFTYPE, 12, P_MF + 4, 40, P_MF + 9, 15, 255,
};
static const uint8_t f_clavi[] = {
    P_W1, W_CLAV, P_W2, W_CLAV, P_R2, 4, P_L2, 60, P_T2, 65,
    P_CUTOFF, 55, P_EMPH, 40, P_CONTOUR, 80, P_FA, 0, P_FD, 55, P_FS, 15, P_LA, 0, P_LD, 70, P_LS, 20,
    P_KBDTR, 2, P_VELF, 50, P_VOLUME, 80,
    P_RVTYPE, 3, P_RVSEND, 25, 255,
};
static const uint8_t f_marimba[] = {
    P_W1, W_MARIM, P_W2, W_SINEH, P_R2, 4, P_L2, 40,
    P_CUTOFF, 85, P_FD, 70, P_FS, 0, P_LA, 0, P_LD, 75, P_LS, 0, P_VELL, 60, P_REVERB, 45, P_VOLUME, 90, 255,
};
static const uint8_t f_vibes[] = {
    P_W1, W_VIBES, P_W2, W_VTINE, P_L2, 55,
    P_CUTOFF, 90, P_FD, 88, P_FS, 0, P_LA, 0, P_LD, 95, P_LS, 0, P_VELL, 55, P_REVERB, 60, P_VOLUME, 80, 255,
};
static const uint8_t f_flute[] = {
    P_W1, W_FLUTE, P_W2, W_SINEH, P_L2, 40, P_NOISE, 8,
    P_CUTOFF, 70, P_CONTOUR, 30, P_FA, 40, P_FS, 80, P_LA, 35, P_LS, 115, P_VMODE, VM_LEGATO, P_REVERB, 55,
    P_VOLUME, 82,
    P_MFTYPE, 12, P_MF + 4, 40, P_MF + 9, 18, 255,
};
static const uint8_t f_chip[] = {
    P_W1, W_CHIP, P_W2, W_SQUARE, P_R2, 4, P_L2, 60,
    P_CUTOFF, 110, P_LA, 0, P_LD, 40, P_LS, 120, P_VMODE, VM_MONO, P_VOLUME, 60,
    P_MFTYPE, 12, P_MF + 4, 50, P_MF + 9, 25, 255,
};
static const uint8_t f_thump[] = {
    P_W1, W_THUMP, P_R1, 3, P_W2, W_TRI, P_R2, 2, P_L2, 90,
    P_CUTOFF, 40, P_CONTOUR, 60, P_FA, 0, P_FD, 55, P_FS, 15, P_LA, 0, P_LD, 70, P_LS, 100,
    P_VMODE, VM_MONO, P_VOLUME, 90, 255,
};
static const uint8_t *const factory[VA_FACTORY_BUILTIN] = {
    f_init, f_piano, f_choir, f_organ, f_bass, f_bell, f_nylon, f_strings,
    f_epiano, f_sax, f_clavi, f_marimba, f_vibes, f_flute, f_chip, f_thump,
};
