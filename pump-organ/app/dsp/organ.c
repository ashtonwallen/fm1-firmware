/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * PUMP ORGAN: ashtonwallen, 2026 */
/* The instrument (organ.h). One compilation unit, -O2. The command queue, the event queue and the render's shape
 * are AMB-1's (by way of FELT PIANO, whose composer and part-writing this grew from). */
#include "organ.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Tempo", 36, 132, 76}, {"Stops", 0, EN_NREG - 1, 5}, {"Bellows", 0, 100, 50}, {"Room", 0, 100, 60},
    {"Vox Humana", 0, 100, 0}, {"Sub-bass", 0, 1, 1}, {"Coupler", 0, 1, 0}, {"Rubato", 0, 100, 35},
    {"Age", 0, 100, 20}, {"Width", 0, 100, 50}, {"Length", 0, 4, 1},
    {"Tune", 0, 100, MIX_DEF}, {"Inner", 0, 100, MIX_DEF}, {"Bass", 0, 100, MIX_DEF}, {"Air", 0, 100, MIX_DEF},
};
const en_param_t *en_param_info(int i) { return (i >= 0 && i < P_NPARAMS) ? &PARAMS[i] : &PARAMS[0]; }
static const uint8_t LEN_MIN[5] = {2, 3, 4, 6, 8};

/* the registrations, softest to fullest */
static const uint8_t REG[EN_NREG] = {
    1u << S_DUL, 1u << S_MEL, 1u << S_DUL | 1u << S_MEL, 1u << S_DIA, 1u << S_DIA | 1u << S_DUL,
    1u << S_DIA | 1u << S_MEL, 1u << S_DIA | 1u << S_MEL | 1u << S_DUL};
static const char *const REG_NAME[EN_NREG] = {"Dulciana", "Melodia", "Dul+Mel", "Diapason", "Dia+Dul", "Dia+Mel",
                                              "Full"};
const char *const EN_STOP_NAME[S_N] = {"Diapason", "Melodia", "Dulciana", "Vox Humana", "Sub-bass", "Coupler"};
uint8_t en_reg_stops(int r) { return REG[r < 0 ? 0 : r >= EN_NREG ? EN_NREG - 1 : r]; }

static char *put_u(char *b, uint32_t v)
{
    char t[12];
    int n = 0;
    do {
        t[n++] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v);
    while (n)
        *b++ = t[--n];
    *b = 0;
    return b;
}
static char *put_s(char *b, const char *s)
{
    while ((*b = *s++))
        b++;
    return b;
}

float en_mix_gain(int v)                         /* 0 off, MIX_DEF 1, 100 +6 dB; a squared taper below */
{
    float x;
    if (v <= 0)
        return 0.0f;
    if (v >= MIX_DEF)
        return fm_exp2f((float)(v - MIX_DEF) / (float)(100 - MIX_DEF));
    x = (float)v / (float)MIX_DEF;
    return x * x;
}

void en_param_text(int i, int v, char *buf)
{
    if (i == P_LENGTH)
        put_s(put_u(buf, LEN_MIN[v < 0 ? 0 : v > 4 ? 4 : v]), " min");
    else if (i == P_STOPS)
        put_s(buf, REG_NAME[v < 0 ? 0 : v >= EN_NREG ? EN_NREG - 1 : v]);
    else if (i == P_SUB || i == P_COUPLER)
        put_s(buf, v ? "On" : "Off");
    else if (i == P_TREM && v < 5)
        put_s(buf, "Off");
    else if (i >= P_TUNE) {                      /* the mix: in dB */
        int d;
        if (v <= 0) {
            put_s(buf, "Off");
            return;
        }
        d = v >= MIX_DEF ? (v - MIX_DEF) * 6 / (100 - MIX_DEF)
                         : (int)(12.04f * fm_log2f((float)v / (float)MIX_DEF) - 0.5f);
        if (d > 0)
            put_s(put_u(put_s(buf, "+"), (uint32_t)d), " dB");
        else if (d < 0)
            put_s(put_u(put_s(buf, "-"), (uint32_t)-d), " dB");
        else
            put_s(buf, "0 dB");
    } else
        put_u(buf, (uint32_t)(v < 0 ? 0 : v));
}

/* -------------------------------------------------------------- modes --- */
enum { M_ION, M_DOR, M_AEO, M_MIX, M_NM };
static const int8_t MODE_ST[M_NM][7] = {
    {0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 9, 10}, {0, 2, 3, 5, 7, 8, 10}, {0, 2, 4, 5, 7, 9, 10}};
static const char *const MODE_NAME[M_NM] = {"major", "Dorian", "minor", "Mixolydian"};
const char *en_mode_name(int m) { return MODE_NAME[(unsigned)m < M_NM ? m : 0]; }
static const int8_t MODE_CHAR[M_NM] = {-1, 9, -1, 10};   /* the mode's colour note: the singer leans on it */
static const char *const IDIOM_NAME[ID_N] = {"Hymn", "Shape note", "Gospel", "Voluntary", "Amens"};
const char *en_idiom_name(int id) { return IDIOM_NAME[(unsigned)id < ID_N ? id : 0]; }
/* a key's name as a musician spells it (Db major, G# minor: the fewest sharps or flats), and whether its signature
 * is in flats */
static const char *const KEY_MAJ[12] = {"C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
static const char *const KEY_MIN[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "G#", "A", "Bb", "B"};
const char *en_key_name(int key, int mode)
{
    key = (key % 12 + 12) % 12;
    return (mode == M_AEO || mode == M_DOR ? KEY_MIN : KEY_MAJ)[key];
}
int en_key_flats(int key, int mode)
{
    static const int8_t REL[M_NM] = {0, 10, 3, 5};   /* the mode's tonic to its major's */
    int maj = ((key + REL[(unsigned)mode < M_NM ? mode : 0]) % 12 + 12) % 12;
    if (maj == 6)
        return en_key_name(key, mode)[1] == 'b';
    return maj == 5 || maj == 10 || maj == 3 || maj == 8 || maj == 1;
}

/* chord types: semitones above the root */
enum { T_MAJ, T_MIN, T_MAJ7, T_M7, T_DOM7, T_6, T_M6, T_M7B5, T_DIM7, T_DIM, T_SUS4, T_5, T_N };
static const uint8_t CT_N[T_N] = {3, 3, 4, 4, 4, 4, 4, 4, 4, 3, 3, 2};
static const int8_t CT_IV[T_N][4] = {
    {0, 4, 7}, {0, 3, 7}, {0, 4, 7, 11}, {0, 3, 7, 10}, {0, 4, 7, 10}, {0, 4, 7, 9}, {0, 3, 7, 9},
    {0, 3, 6, 10}, {0, 3, 6, 9}, {0, 3, 6}, {0, 5, 7}, {0, 7},
};
typedef struct {
    int8_t root;                                 /* semitones above the tonic */
    uint8_t t, inv;                              /* the type; the bass (0 root, 1 third, 2 fifth, 3 seventh) */
} ch_t;
static int has_sev(int t) { return CT_N[t] == 4 && CT_IV[t][3] != 9; }

/* ------------------------------------------------------------- styles --- */
/* the user's ten (Tempo Stops Bellows Room, Vox Sub Coupler Rubato, Age Width) and the style's own: its idiom, the
 * tunes it plays (bit i of its idiom's list), its modes (Voluntary and Amens: bit M_*), and how it plays them
 * (F_*) */
enum { F_CPL = 1, F_SOFT1 = 2, F_WALK = 4, F_ALT = 8, F_DENSE = 16, F_TRAVEL = 32 };
typedef struct {
    const char *name;
    int8_t v[P_NSTYLE];
    uint8_t idiom, tunes, modes, fl;
} style_t;
#define MB(m) (1u << (m))
static const style_t STYLES[EN_NSTYLES] = {
    /*                  Tem Sto Bel Roo  Vox Sub Cpl Rub  Age Wid  idiom        tunes modes        flags */
    {"Hymn Board",     {80, 5, 50, 60, 0, 1, 0, 30, 20, 50}, ID_HYMN, 0x07, 0, F_CPL},
    {"Hassock",        {66, 2, 60, 70, 45, 0, 0, 45, 30, 55}, ID_HYMN, 0x0F, 0, F_SOFT1},
    {"Black Crepe",    {58, 4, 55, 75, 20, 1, 0, 40, 35, 50}, ID_HYMN, 0x08, 0, F_SOFT1},
    {"Fa Sol La",      {104, 6, 40, 70, 0, 1, 1, 15, 25, 45}, ID_SHAPE, 0x07, 0, F_SOFT1},
    {"Tuning Fork",    {92, 3, 55, 60, 0, 1, 0, 25, 45, 50}, ID_SHAPE, 0x05, 0, F_CPL},
    {"Altar Call",     {84, 6, 55, 55, 0, 1, 0, 30, 25, 55}, ID_GOSPEL, 0x05, 0, F_WALK | F_ALT | F_CPL},
    {"Brush Arbor",    {96, 5, 50, 60, 25, 1, 0, 30, 30, 55}, ID_GOSPEL, 0x02, 0, F_ALT | F_CPL},
    {"Cardboard Fan",  {70, 2, 60, 65, 40, 1, 0, 40, 40, 50}, ID_GOSPEL, 0x07, 0, F_WALK},
    {"Offertory Plate", {58, 2, 55, 75, 35, 1, 0, 50, 20, 60}, ID_VOLUNTARY, 0, MB(M_ION), 0},
    {"Bell Rope",      {52, 4, 60, 80, 0, 1, 0, 45, 30, 60}, ID_VOLUNTARY, 0, MB(M_AEO) | MB(M_ION), F_DENSE},
    {"Sevenfold",      {46, 0, 60, 85, 50, 0, 0, 40, 20, 55}, ID_AMEN, 0, MB(M_ION), F_TRAVEL},
    {"Lych Gate",      {44, 5, 65, 90, 0, 1, 0, 35, 40, 60}, ID_AMEN, 0, MB(M_ION) | MB(M_AEO), F_TRAVEL},
    {"Harmonium Shed", {72, 3, 70, 45, 30, 1, 0, 35, 70, 45}, ID_HYMN, 0x0F, 0, F_CPL},
};
static const style_t *sty(int i) { return &STYLES[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return sty(i)->name; }
int en_style_idiom(int i) { return sty(i)->idiom; }
void en_style_recipe(int i, int16_t *par)
{
    int k;
    for (k = 0; k < P_NSTYLE; k++)
        par[k] = sty(i)->v[k];
}

/* ---------------------------------------------------- curated material --- */
/* Every tune is written in C and moved into a key that suits its range. A step: eighths, the soprano, the bass, the
 * chord (a Roman numeral: upper case major, lower case minor, o diminished, % half-diminished, 7 a seventh, M7 a
 * major seventh, s4 a suspended fourth, 5 an open fifth, b and # before it chromatic roots). "pD:N" a passing note
 * in the soprano alone, "qD:N" in the bass alone. The alto and tenor are found as it plays (hy_solve). */
typedef struct {
    uint8_t meter, mode;
    const char *ph[4];                           /* the phrases, as they are sung: often A B C B */
} tune_t;

/* hymns: four-bar phrases (an opening to the half close, a closing one, a middle one away, a closing one) */
static const tune_t HYMNS[] = {
    {4, M_ION,
     {"2:G4:C3:I 2:C5:E3:I 2:B4:G3:V 2:A4:F3:IV 4:G4:E3:I 4:E4:C#3:VI7 2:F4:D3:ii 2:A4:D3:ii 2:G4:E3:I 2:F4:D3:V7 "
      "4:E4:C3:I 4:D4:G2:V",
      "2:G4:C3:I 2:C5:E3:I 2:B4:G3:V 2:A4:F3:IV 4:G4:E3:I 4:C5:A2:vi 2:A4:F3:IV 2:G4:E3:I 2:F4:F3:ii 2:D4:G3:V7 "
      "8:C4:C3:I",
      "2:E5:C3:I 2:D5:B2:V 2:C5:A2:vi 2:G4:E3:I 4:A4:F#3:II7 4:B4:G3:V 2:C5:E3:I 2:D5:F3:ii 2:E5:G3:I 2:C5:A3:vi "
      "8:D5:G3:V",
      "2:C5:A2:vi 2:B4:G2:V 2:A4:F2:IV 2:G4:C3:I 4:A4:F3:IV 4:F4:D3:ii 2:E4:C3:I 2:G4:E3:I 2:F4:F3:ii 2:D4:G3:V7 "
      "8:C4:C3:I"}},
    {3, M_ION,
     {"4:E4:C3:I 2:F4:D3:ii 4:G4:E3:I 2:C5:A2:vi 4:B4:G2:V 2:A4:F#3:II7 6:G4:G3:V",
      "4:E4:C3:I 2:F4:D3:ii 4:G4:E3:I 2:C5:A2:vi 4:D5:G2:V 2:B4:G2:V7 6:C5:C3:I",
      "4:E5:C3:I 2:D5:B2:V 4:C5:A2:vi 2:B4:G#2:III7 4:A4:A2:vi 2:G#4:E3:III 6:A4:A2:vi",
      "4:F4:D3:ii 2:G4:B2:V 4:A4:C3:vi 2:F4:D3:ii 4:E4:G2:I 2:D4:G2:V7 6:C4:C3:I"}},
    {4, M_ION,
     {"3:G4:C3:I p1:A4 2:B4:G2:V 2:C5:A2:vi 4:A4:F3:IV 4:G4:E3:I 3:E4:C3:I p1:F4 2:G4:B2:V 2:E4:C3:I 8:D4:G2:V",
      "3:G4:C3:I p1:A4 2:B4:G2:V 2:C5:A2:vi 4:D5:F3:ii 4:C5:E3:I 3:A4:F3:IV p1:G4 2:F4:D3:ii 2:D4:G3:V7 8:C4:C3:I",
      "3:E5:C3:I p1:D5 2:C5:A2:vi 2:A4:F3:IV 4:B4:G3:V 4:G4:E3:iii 3:C5:A2:vi p1:B4 2:A4:D3:II 2:F#4:D3:II7 "
      "8:G4:G2:V",
      "3:G4:C3:I p1:A4 2:B4:G2:V 2:C5:A2:vi 4:A4:F3:IV 4:G4:E3:I 3:F4:D3:ii p1:E4 2:D4:B2:V 2:D4:G2:V7 "
      "8:C4:C3:I"}},
    {4, M_AEO,
     {"2:C5:C3:i 2:C5:Ab2:bVI 2:Eb5:C3:i 2:D5:B2:V 4:C5:C3:i 4:G4:Eb3:i 2:Ab4:F3:iv 2:G4:Eb3:i 2:F4:D3:iio "
      "2:Eb4:C3:i 8:D4:G2:V",
      "2:C5:C3:i 2:C5:Ab2:bVI 2:Eb5:C3:i 2:D5:B2:V 4:C5:Ab2:bVI 4:Bb4:Eb3:bIII 2:Ab4:F3:iv 2:G4:Eb3:i "
      "2:F4:Ab2:iv 2:D4:B2:V7 8:C4:C3:i",
      "2:G4:Eb3:bIII 2:Bb4:Eb3:bIII 2:Eb5:C3:i 2:D5:Bb2:bVII 4:C5:Ab2:bVI 4:Bb4:G2:bIII 2:Ab4:F3:iv "
      "2:G4:Eb3:bIII 2:F4:Bb2:bVII 2:F4:Bb2:bVII7 8:Eb4:Eb3:bIII",
      0}},
};
#define NHYMN (int)(sizeof HYMNS / sizeof HYMNS[0])

/* shape-note tunes: modal, open fifths and bare octaves, the tune on top */
static const tune_t SHAPES[] = {
    {4, M_AEO,
     {"4:G4:C3:i5 2:C5:Ab2:bVI 2:C5:F3:iv5 2:Bb4:Eb3:bIII 2:G4:Eb3:bIII 4:C5:C3:i5 2:Eb5:C3:i 2:D5:Bb2:bVII "
      "2:C5:Ab2:bVI 2:Bb4:G2:v 8:G4:G2:v5",
      "4:C5:C3:i5 2:Bb4:Eb3:bIII 2:C5:Ab2:bVI 2:G4:C3:i5 2:F4:F3:iv5 4:Eb4:C3:i 2:F4:Bb2:bVII 2:G4:Eb3:bIII "
      "4:Bb4:G2:v 8:C5:C3:i5",
      "4:Bb4:Eb3:bIII5 2:G4:Eb3:bIII 2:Bb4:G2:v 4:C5:Ab2:bVI 4:Eb5:C3:i 2:D5:Bb2:bVII 2:C5:F3:iv5 2:Bb4:G3:v "
      "2:G4:Eb3:bIII 8:Bb4:Eb3:bIII5",
      0}},
    {3, M_ION,
     {"4:C5:C3:I5 2:A4:F3:IV 4:G4:C3:I5 2:E4:C3:I 2:G4:E3:iii 2:A4:F3:IV 2:C5:A2:vi 6:D5:G2:V5",
      "4:C5:C3:I5 2:A4:F3:IV 4:G4:C3:I5 2:E4:C3:I 2:G4:E3:I 2:E4:C3:I 2:D4:G2:V5 6:C4:C3:I5",
      "4:E5:C3:I 2:D5:G2:V5 4:C5:A2:vi 2:A4:F2:IV 2:C5:A2:vi 2:D5:G2:V5 2:E5:C3:I 6:D5:G2:V5",
      0}},
    {4, M_DOR,
     {"4:C5:C3:i5 2:Bb4:G2:v 2:G4:Eb3:bIII 2:A4:F3:IV 2:Bb4:G3:v 4:C5:C3:i5 2:G4:Eb3:bIII 2:F4:F3:IV5 2:Eb4:C3:i "
      "2:F4:D3:ii 8:G4:G2:v5",
      "4:C5:C3:i5 2:Bb4:G2:v 2:G4:Eb3:bIII 2:A4:F3:IV 2:Bb4:G3:v 4:C5:C3:i5 2:Bb4:G2:v 2:A4:F2:IV 2:G4:Eb3:bIII "
      "2:Bb4:G3:v 8:C5:C3:i5",
      "4:Eb5:C3:i 2:D5:Bb2:bVII 2:C5:F3:IV 4:D5:Bb2:bVII 4:A4:F3:IV 2:C5:C3:i5 2:Bb4:G2:v 2:A4:F2:IV 2:F4:D3:ii "
      "8:G4:G2:v5",
      0}},
};
#define NSHAPE (int)(sizeof SHAPES / sizeof SHAPES[0])

/* amens: short cadences (in C), major and minor */
static const char *const AMEN_MAJ[] = {
    "8:A4:F3:IV 8:G4:C3:I",
    "4:C5:F3:IV 4:C5:F3:iv 8:C5:C3:I",
    "4:E5:C3:I 4:D5:F3:ii 4:C5:G2:Vs4 4:B4:G2:V 8:C5:C3:I",
    "4:G4:E3:I 4:A4:F3:IV 4:A4:F#3:#ivo7 4:G4:G3:I 4:F4:G2:V7 12:E4:C3:I",
    "4:C5:A2:vi 4:A4:F2:IV 8:B4:G2:V 8:C5:C3:I",
    "8:G4:C3:I 8:A4:C3:IV 8:G4:C3:I",
    "4:D5:B2:V 4:C5:A2:vi 4:C5:F3:IV 4:B4:G2:V 8:C5:C3:I",
    "6:E4:C3:I 2:F4:D3:ii 4:G4:E3:I 4:A4:F3:IV 8:G4:C3:I",
};
static const char *const AMEN_MIN[] = {
    "8:Ab4:F3:iv 8:G4:C3:I",
    "8:C5:Ab2:bVI 4:C5:F3:iv 4:B4:G2:V 8:C5:C3:i",
    "4:Eb5:C3:i 4:D5:D3:iio 4:C5:G2:Vs4 4:B4:G2:V 8:C5:C3:I",
    "4:G4:Eb3:i 4:Ab4:F3:iv 4:G4:C3:i 4:F4:G2:V7 8:Eb4:C3:i",
};
#define NAMAJ (int)(sizeof AMEN_MAJ / sizeof AMEN_MAJ[0])
#define NAMIN (int)(sizeof AMEN_MIN / sizeof AMEN_MIN[0])

/* gospel tunes: the melody ("eighths:note", r a rest) and a chord a beat ("-" the last one held on; /3 /5 the
 * bass on its third or fifth) */
typedef struct {
    uint8_t meter;
    const char *mel[4], *chd[4];
} gtune_t;
static const gtune_t GOSPEL[] = {
    {4,
     {"3:E4 1:D4 2:C4 2:E4 4:G4 2:A4 2:G4 3:E4 1:D4 2:C4 2:A3 8:D4",
      "3:E4 1:D4 2:C4 2:E4 4:G4 2:A4 2:G4 3:E4 1:D4 2:C4 2:D4 8:C4",
      "3:A4 1:A4 2:C5 2:A4 4:G4 2:E4 2:C4 3:D4 1:E4 2:D4 2:C4 8:D4",
      "3:E4 1:D4 2:C4 2:E4 4:G4 2:A4 2:G4 3:E4 1:D4 2:C4 2:D4 8:C4"},
     {"I - - - I - IV I I - vi - V - - V7", "I - - - I - IV I I - I/5 V7 I - - -",
      "IV - - - I - - - II7 - - - V - - V7", "I - - - I - IV I I - I/5 V7 I - - -"}},
    {3,
     {"4:G4 2:E4 4:C5 2:A4 4:G4 2:E4 6:D4", "4:G4 2:E4 4:C5 2:A4 4:G4 2:D4 6:C4",
      "2:E4 2:F4 2:G4 4:A4 2:A4 2:G4 2:A4 2:G4 6:E4", "4:A4 2:G4 4:F4 2:D4 4:E4 2:D4 6:C4"},
     {"I - - IV - - I - - V - -", "I - - IV - - I - V7 I - -", "I - - IV - - I - - III7 - -",
      "vi - vi7 ii - - I/5 - V7 I - -"}},
    {4,
     {"3:C5 1:A4 4:G4 2:A4 2:F4 4:Ab4 3:G4 1:E4 2:D4 2:C4 8:D4",
      "3:C5 1:A4 4:G4 2:A4 2:F4 4:Ab4 3:G4 1:E4 2:D4 2:B3 8:C4",
      "2:E4 2:G4 2:C5 2:E5 4:D5 4:C5 2:A4 2:C5 2:A4 2:G4 8:E4",
      "3:C5 1:A4 4:G4 2:A4 2:F4 4:Ab4 3:G4 1:E4 2:D4 2:B3 8:C4"},
     {"I - I7 - IV - iv - I/5 - II7 - V - - V7", "I - I7 - IV - iv - I/5 - V7 - I - - -",
      "I - - - II7 - - - IV - - - I - - -", "I - I7 - IV - iv - I/5 - V7 - I - - -"}},
};
#define NGOSPEL (int)(sizeof GOSPEL / sizeof GOSPEL[0])

/* Voluntary: four-bar phrases, a chord a bar or two (root 99: the bar's chord held), over a pedal point or not */
typedef struct {
    ch_t c[4][2];
    int8_t ped;                                  /* the pedal's note above the tonic, -1 none */
} vphr_t;
#define VH {99, 0, 0}
#define CH(r, t) {r, t, 0}
enum { V_ANT, V_CON, V_SEQ, V_DOM, V_TON, V_INTRO, V_NK };
static const vphr_t VMAJ[V_NK][2] = {
    {{{{CH(0, T_MAJ), VH}, {CH(9, T_MIN), VH}, {CH(2, T_M7), VH}, {CH(7, T_MAJ), VH}}, -1},
     {{{CH(0, T_MAJ), VH}, {CH(5, T_MAJ), VH}, {CH(0, T_MAJ), CH(4, T_MIN)}, {CH(7, T_MAJ), VH}}, -1}},
    {{{{CH(0, T_MAJ), VH}, {CH(5, T_MAJ), CH(2, T_M7)}, {CH(7, T_DOM7), VH}, {CH(0, T_MAJ), VH}}, -1},
     {{{CH(9, T_MIN), VH}, {CH(2, T_MIN), VH}, {CH(7, T_DOM7), VH}, {CH(0, T_MAJ), VH}}, -1}},
    {{{{CH(9, T_MIN), CH(2, T_MIN)}, {CH(7, T_MAJ), CH(0, T_MAJ)}, {CH(5, T_MAJ), CH(11, T_M7B5)}, {CH(4, T_MIN), CH(9, T_MIN)}}, -1},
     {{{CH(2, T_M7), CH(7, T_DOM7)}, {CH(0, T_MAJ7), CH(5, T_MAJ7)}, {CH(11, T_M7B5), CH(4, T_DOM7)}, {CH(9, T_MIN), VH}}, -1}},
    {{{{CH(0, T_MAJ), VH}, {CH(7, T_DOM7), VH}, {CH(5, T_MAJ), VH}, {CH(7, T_DOM7), VH}}, 7},
     {{{CH(0, T_MAJ), VH}, {CH(2, T_M7), VH}, {CH(7, T_DOM7), VH}, {CH(7, T_MAJ), VH}}, 7}},
    {{{{CH(0, T_MAJ), VH}, {CH(5, T_MAJ), VH}, {CH(5, T_MIN), VH}, {CH(0, T_MAJ), VH}}, 0},
     {{{CH(0, T_MAJ), VH}, {CH(5, T_MAJ7), VH}, {CH(5, T_M6), VH}, {CH(0, T_MAJ), VH}}, 0}},
    {{{{CH(0, T_MAJ), VH}, {CH(5, T_MAJ), VH}, {CH(7, T_DOM7), VH}, {CH(0, T_MAJ), VH}}, 0},
     {{{CH(0, T_MAJ), VH}, {CH(9, T_MIN), VH}, {CH(5, T_MAJ), VH}, {CH(7, T_MAJ), VH}}, 0}},
};
static const vphr_t VMIN[V_NK][2] = {
    {{{{CH(0, T_MIN), VH}, {CH(5, T_MIN), VH}, {CH(0, T_MIN), VH}, {CH(7, T_MAJ), VH}}, -1},
     {{{CH(0, T_MIN), VH}, {CH(8, T_MAJ), VH}, {CH(5, T_MIN), VH}, {CH(7, T_MAJ), VH}}, -1}},
    {{{{CH(0, T_MIN), VH}, {CH(5, T_MIN), VH}, {CH(7, T_DOM7), VH}, {CH(0, T_MIN), VH}}, -1},
     {{{CH(8, T_MAJ), VH}, {CH(5, T_MIN), VH}, {CH(2, T_M7B5), CH(7, T_DOM7)}, {CH(0, T_MIN), VH}}, -1}},
    {{{{CH(0, T_MIN), CH(5, T_MIN)}, {CH(10, T_MAJ), CH(3, T_MAJ)}, {CH(8, T_MAJ), CH(2, T_M7B5)}, {CH(7, T_MAJ), VH}}, -1},
     {{{CH(5, T_M7), CH(10, T_DOM7)}, {CH(3, T_MAJ7), CH(8, T_MAJ7)}, {CH(2, T_M7B5), CH(7, T_DOM7)}, {CH(0, T_MIN), VH}}, -1}},
    {{{{CH(0, T_MIN), VH}, {CH(7, T_DOM7), VH}, {CH(5, T_MIN), VH}, {CH(7, T_DOM7), VH}}, 7},
     {{{CH(0, T_MIN), VH}, {CH(8, T_MAJ), VH}, {CH(7, T_DOM7), VH}, {CH(7, T_MAJ), VH}}, 7}},
    {{{{CH(0, T_MIN), VH}, {CH(5, T_MIN), VH}, {CH(0, T_MIN), VH}, {CH(0, T_MAJ), VH}}, 0},
     {{{CH(0, T_MIN), VH}, {CH(5, T_M6), VH}, {CH(5, T_MIN), VH}, {CH(0, T_MAJ), VH}}, 0}},
    {{{{CH(0, T_MIN), VH}, {CH(5, T_MIN), VH}, {CH(7, T_DOM7), VH}, {CH(0, T_MIN), VH}}, 0},
     {{{CH(0, T_MIN), VH}, {CH(8, T_MAJ), VH}, {CH(5, T_MIN), VH}, {CH(7, T_MAJ), VH}}, 0}},
};
#undef VH
#undef CH

/* the singing line's bars: notes as (onset, length) in ticks, 12 a beat */
typedef struct {
    uint8_t n;
    uint8_t on[5], du[5];
} rhy_t;
static const rhy_t R44[] = {
    {1, {0}, {48}}, {2, {0, 24}, {24, 24}}, {2, {0, 36}, {36, 12}}, {3, {0, 12, 24}, {12, 12, 24}},
    {3, {0, 18, 24}, {18, 6, 24}}, {3, {0, 24, 36}, {24, 12, 12}}, {2, {12, 24}, {12, 24}},
    {4, {0, 12, 24, 36}, {12, 12, 12, 12}}, {2, {0, 12}, {12, 36}},
};
#define NA(a) (int)(sizeof a / sizeof a[0])

/* -------------------------------------------------------------- titles --- */
/* hymn tunes are named for places (and their metre); singing-school tunes too; gospel songs have a line */
static const char *const T_PRE[] = {"Ash", "Elm", "Holly", "Brook", "Stan", "Wil", "Marl", "Fen", "Corn", "Bran",
                                    "Haw", "Thorn", "Lan", "Rye", "Carr", "Dun", "Kel", "Ivy", "Mill", "Pen",
                                    "Oak", "Wren", "Tal", "Ard"};
static const char *const T_SUF[] = {"ford", "ton", "wick", "bury", "dale", "field", "stead", "more", "ley", "worth",
                                    "combe", "well", "by", "holm", "hurst", "gate"};
static const char *const T_METRE[] = {"L.M.", "C.M.", "S.M.", "8.7.8.7", "7.6.7.6", "6.6.8.6", "10.10", "8.8.8"};
static const char *const T_ADJ[] = {"sweet", "old", "quiet", "far", "high", "low", "green", "bright", "narrow",
                                    "golden", "little", "open", "shining", "lonesome", "humble", "evening"};
static const char *const T_NOUN[] = {"valley", "river", "meadow", "harvest", "lantern", "highway", "shore", "hill",
                                     "orchard", "country", "mountain", "pasture", "morning", "station", "ferry",
                                     "fields", "homestead", "furrow", "chapel", "wayside"};

uint32_t en_track_rand(uint32_t base, uint32_t no)
{
    uint32_t h = base ^ (no * 0x9E3779B9u);
    h ^= h >> 16;
    h *= 0x7FEB352Du;
    h ^= h >> 15;
    h *= 0x846CA68Bu;
    h ^= h >> 16;
    return h ? h : 1u;
}

static char *place(char *b, uint32_t h)
{
    return put_s(put_s(b, T_PRE[h % (uint32_t)NA(T_PRE)]), T_SUF[(h >> 6) % (uint32_t)NA(T_SUF)]);
}
void en_title(uint32_t seed, int idiom, char *b)
{
    uint32_t h = en_track_rand(seed, 77u);
    const char *a = T_ADJ[(h >> 10) % (uint32_t)NA(T_ADJ)], *n = T_NOUN[(h >> 15) % (uint32_t)NA(T_NOUN)];
    int f = (int)((h >> 22) % 4u);
    char *e;
    switch (idiom) {
    case ID_HYMN:
        e = place(b, h);
        put_s(put_s(e, " "), T_METRE[(h >> 25) % (uint32_t)NA(T_METRE)]);
        break;
    case ID_SHAPE:
        if (f == 0)
            place(put_s(b, "New "), h);
        else if (f == 1)
            place(put_s(b, "Mount "), h);
        else
            put_s(place(b, h), f == 2 ? " Chapel" : "");
        break;
    case ID_GOSPEL:
        if (f == 0)
            put_s(put_s(put_s(put_s(b, "the "), a), " "), n);
        else if (f == 1)
            put_s(put_s(b, "down by the "), n);
        else if (f == 2)
            put_s(put_s(b, "over in the "), n);
        else
            put_s(put_s(put_s(put_s(b, "my "), a), " "), n);
        break;
    case ID_VOLUNTARY:
        if (f == 0)
            put_s(put_s(b, "voluntary for the "), n);
        else if (f == 1)
            place(put_s(b, "prelude on "), h);
        else if (f == 2)
            put_s(put_s(put_s(put_s(b, "an "), (h >> 20) & 1 ? "offertory" : "interlude"), ", "), a);
        else
            put_s(put_s(put_s(b, a), " "), "voluntary");
        break;
    default:
        if (f == 0)
            put_s(put_s(b, "amens for the "), n);
        else if (f == 1)
            put_s(put_s(b, a), " amens");
        else if (f == 2)
            put_s(b, (h >> 20) & 1 ? "threefold amen" : "sevenfold amen");
        else
            place(put_s(b, "amens at "), h);
        break;
    }
}

/* ------------------------------------------------------------ commands --- */
enum { C_SET, C_STYLE, C_PLAY, C_SKIP, C_REPEAT, C_TRACK_NO, C_TRACK_SEED_HI, C_TRACK_SEED_LO, C_NOTE, C_PANIC };
#define QN 64u
static uint32_t q[QN];
static volatile uint32_t q_w, q_r;
static void post(uint32_t c, int a, int b)
{
    uint32_t w = q_w;
    if (w - q_r >= QN)
        return;
    q[w % QN] = c << 24 | ((uint32_t)a & 0xFFu) << 16 | ((uint32_t)b & 0xFFFFu);
    BARRIER();
    q_w = w + 1;
}
void en_set(int p, int v) { post(C_SET, p, v); }
void en_style(int i) { post(C_STYLE, i, 0); }
void en_play(int on) { post(C_PLAY, on, 0); }
void en_skip(void) { post(C_SKIP, 0, 0); }
void en_repeat(int on) { post(C_REPEAT, on, 0); }
void en_note(int note, int vel) { post(C_NOTE, note, vel); }
void en_panic(void) { post(C_PANIC, 0, 0); }
void en_track(uint32_t no, uint32_t seed)
{
    post(C_TRACK_SEED_HI, 0, (int)(seed >> 16));
    post(C_TRACK_SEED_LO, 0, (int)(seed & 0xFFFFu));
    post(C_TRACK_NO, (int)(no >> 16 & 0xFFu), (int)(no & 0xFFFFu));
}

/* -------------------------------------------------------------- state --- */
volatile uint8_t en_playing, en_phase, en_repeat_on, en_key, en_mode, en_idiom, en_meter = 4, en_bpm = 76, en_verse;
volatile uint32_t en_track_no, en_track_seed, en_seed_base = 0x504D5031u, en_track_ms, en_track_len_ms;
volatile uint16_t en_chord_pcs;
volatile uint8_t en_chord_root, en_stops, en_voices;
volatile float en_wind = 1.0f, en_reservoir = 0.7f, en_treadle, en_vu_l, en_vu_r;
volatile uint32_t en_now_ms, en_notes_played, en_tracks_played;
volatile en_logn_t EN_LOG[EN_NLOG];
volatile uint32_t en_log_w;
#ifdef EN_HOST
void (*en_dbg_note)(int bar, int tick, int note, int role, int dur_ticks);
void (*en_dbg_chord)(int bar, int tick, int root_pc, uint16_t pcs);
void (*en_dbg_satb)(int bar, int tick, const int *satb, int open);
#endif

static int16_t par[P_NPARAMS];
static int style_i;
static uint32_t rng = 0x9E3779B9u, nrng = 0x2545F491u, trng = 1u;
static uint32_t ms_rem, pstart;                  /* pstart: the piece's start on the clock */

static inline uint32_t xs(uint32_t *s)          /* Marsaglia's xorshift (13, 17, 5) */
{
    uint32_t x = *s;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *s = x;
    return x;
}
static float frand(void) { return (float)(xs(&rng) >> 8) * (1.0f / 16777216.0f); }
static float trand(void) { return (float)(xs(&trng) >> 8) * (1.0f / 16777216.0f); }   /* the piece's own */
static int tirand(int n) { return n > 0 ? (int)((xs(&trng) >> 8) % (uint32_t)n) : 0; }
static inline float noise(void) { return (float)(int32_t)xs(&nrng) * (1.0f / 2147483648.0f); }
static float pf(int p) { return (float)par[p] * 0.01f; }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static int iabs(int v) { return v < 0 ? -v : v; }
static int in_rng(int pcl, int lo) { return lo + ((pcl - lo) % 12 + 12) % 12; }   /* a pitch class in lo .. lo+11 */

#define SN 1024
static float SINT[SN + 1];
static inline __attribute__((always_inline)) float sn(float ph)
{
    float x = (ph + 8.0f) * (float)SN;
    int32_t i = (int32_t)x;
    float f = x - (float)i;
    i &= SN - 1;
    return SINT[i] + (SINT[i + 1] - SINT[i]) * f;
}
static inline float wrap1(float p) { return p >= 1.0f ? p - 1.0f : p; }
static inline float mtof(float n) { return 440.0f * fm_exp2f((n - 69.0f) * (1.0f / 12.0f)); }
static inline float tau(float sec) { return fm_expf(-1.0f / (sec * EN_SR)); }
static inline float onepole(float fc) { return 1.0f - fm_expf(-FM_TWO_PI * fc / EN_SR); }

/* --------------------------------------------------------------- reeds --- */
/* The reed's tone: band-limited single cycles, one table an octave of fundamentals (so a table's top harmonic stays
 * under 16 kHz). Diapason: full and buzzy, the odd harmonics a little up; Melodia: round, a flute's; Dulciana: thin
 * and string-like; Sub-bass: a broad 16'; and the Diapason and Dulciana drawn together */
#define TBL 512
#define NBAND 8
enum { TB_DIA, TB_MEL, TB_DUL, TB_SUB, TB_DD, TB_N };
static float tab[TB_N][NBAND][TBL + 1] EN_POOL;
static float harm(int t, int n)
{
    float x = (float)n;
    switch (t) {
    case TB_DIA: return fm_powf(x, -0.92f) * (n & 1 ? 1.0f : 0.72f) * (n >= 3 && n <= 7 ? 1.25f : 1.0f);
    case TB_MEL: {
        static const float M[6] = {1.0f, 0.42f, 0.26f, 0.11f, 0.07f, 0.04f};
        return n <= 6 ? M[n - 1] : 0.5f * fm_powf(x, -2.4f);
    }
    case TB_DUL: return n == 1 ? 0.5f : 0.62f * fm_powf(x, -0.78f) * (n & 1 ? 0.85f : 1.0f);
    default: {
        static const float B[4] = {1.0f, 0.55f, 0.4f, 0.24f};
        return n <= 4 ? B[n - 1] : fm_powf(x, -1.5f);
    }
    }
}
static void tables(void)
{
    int t, b, i, n;
    for (t = 0; t < TB_DD; t++)
        for (b = 0; b < NBAND; b++) {
            float fmax = 55.0f * (float)(1 << b), rms = 0.0f, g;
            int nh = (int)(16000.0f / fmax);
            float *w = tab[t][b];
            nh = nh > TBL / 2 - 1 ? TBL / 2 - 1 : nh < 1 ? 1 : nh;
            for (i = 0; i < TBL; i++)
                w[i] = 0.0f;
            for (n = 1; n <= nh; n++) {
                float a = harm(t, n);
                /* the top few harmonics fade, so a note doesn't change colour as it moves to the next table */
                if (n > nh * 3 / 4)
                    a *= (float)(nh - n + 1) / (float)(nh - nh * 3 / 4 + 1);
                rms += a * a;
                for (i = 0; i < TBL; i++)
                    w[i] += a * SINT[(2 * n * i) & (SN - 1)];
            }
            g = 1.0f / fm_sqrtf(rms * 0.5f + 1e-9f);   /* the tables at the same loudness */
            for (i = 0; i < TBL; i++)
                w[i] *= g * 0.5f;
            w[TBL] = w[0];
        }
    for (b = 0; b < NBAND; b++)
        for (i = 0; i <= TBL; i++)
            tab[TB_DD][b][i] = 0.8f * tab[TB_DIA][b][i] + 0.5f * tab[TB_DUL][b][i];
}
static int band(float f)
{
    int b = 0;
    float e = 55.0f;
    while (b < NBAND - 1 && f >= e)
        b++, e *= 2.0f;
    return b;
}

/* a note: up to three oscillators (the 8' ranks, the coupler's octave or the Sub-bass), a low-pass that opens with
 * the wind, the reed's slow speech and quick stop */
#define NV 14
#define NO 3
#define BLK 256
typedef struct {
    float ph[NO], inc[NO], g[NO];
    const float *tb[NO];
    uint8_t no;
    float lp, lp2, br;                           /* the tone's filter; the stops' brightness */
    float env, att_k, rel_k, lvl, mix, f0;
    float gl, gr, trem;
    int32_t gate;                                /* samples held; < 0 held by the player; 0 let go */
    uint32_t log;
    uint8_t note, role, on, player;
} ov_t;
static ov_t ov[NV];
static float vb[BLK];
static float role_g[4] = {1.0f, 1.0f, 1.0f, 1.0f}, role_gt[4] = {1.0f, 1.0f, 1.0f, 1.0f};
static float air_g = 1.0f, air_gt = 1.0f, hiss_on;
static uint8_t last_stops;
static float hp_l, hp_r, lev, hiss_lp, hiss_hp, trem_ph;
static uint8_t stops_x;                          /* the piece's own stops (the last verse's coupler) */

static uint8_t stops_now(void)
{
    uint8_t s = REG[clampi(par[P_STOPS], 0, EN_NREG - 1)] | stops_x;
    if (par[P_TREM] >= 5)
        s |= 1u << S_VOX;
    if (par[P_SUB])
        s |= 1u << S_SUB;
    if (par[P_COUPLER])
        s |= 1u << S_CPL;
    return s;
}

/* the wind and the noises: treadles, reservoir, the keys' clatter, a stop drawn */
static struct {
    float res, p, swell, swell_t, sp, srate, last_s;
    float kamp, kph, kinc, kdec, namp, ndec, nlp, na;   /* a knock: a low thump and a click */
    float wamp, wlp, wbp;                        /* a treadle's breath */
} wind = {0.7f, 1.0f, 0.7f, 0.7f, 0.0f, 0.8f, 0.0f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
static void knock(float amp, float hz, float dec_s, float namp, float ndec_s, float nfc)
{
    wind.kamp += amp;
    wind.kinc = hz / EN_SR;
    wind.kdec = tau(dec_s);
    wind.namp += namp;
    wind.ndec = tau(ndec_s);
    wind.na = onepole(nfc);
}

static void log_off(ov_t *v)
{
    if (en_log_w - v->log <= EN_NLOG && EN_LOG[v->log % EN_NLOG].off == 0u)
        EN_LOG[v->log % EN_NLOG].off = en_now_ms ? en_now_ms : 1u;
}
static void key_up(ov_t *v)
{
    if (v->gate == 0)
        return;
    v->gate = 0;
    log_off(v);
    knock(0.0f, 120.0f, 0.01f, 0.004f, 0.004f, 2600.0f);   /* the key back up */
}

static void key_on(int note, int32_t gate, int role, int player)
{
    ov_t *v = 0;
    int i, k;
    uint8_t st = stops_now();
    float f0, age = pf(P_AGE), lowest = 1e9f, det, tune, bright;
    while (note < 24)
        note += 12;
    while (note > 96)
        note -= 12;
    if (!player)                                 /* the same note held on in the same part: one note, longer */
        for (i = 0; i < NV; i++)
            if (ov[i].on && !ov[i].player && ov[i].gate > 0 && ov[i].note == note && ov[i].role == role) {
                if (gate > ov[i].gate)
                    ov[i].gate = gate;
                return;
            }
    if (!player && role_gt[role] <= 0.0f)        /* a part at Off plays nothing */
        return;
    for (i = 0; i < NV; i++)                     /* a free voice, else the quietest (let-go ones first) */
        if (!ov[i].on) {
            v = &ov[i];
            break;
        }
    if (!v)
        for (i = 0; i < NV; i++) {
            float l = ov[i].env * (ov[i].gate == 0 ? 0.3f : 1.0f) * (ov[i].player ? 4.0f : 1.0f);
            if (l < lowest) {
                lowest = l;
                v = &ov[i];
            }
        }
    if (v->on && v->gate)
        log_off(v);
    /* the reeds: this note's tuning (an old organ's reeds a little apart), its ranks */
    {
        uint32_t h = (uint32_t)note * 2654435761u;
        tune = ((float)((h >> 12) & 255u) / 255.0f - 0.5f) * age * 0.12f;   /* +-6 cents at Age 100 */
    }
    det = (0.035f + 0.07f * age) * (frand() < 0.5f ? -1.0f : 1.0f) / 12.0f;   /* the second rank's beat */
    f0 = mtof((float)note + tune);
    v->no = 0;
    bright = 0.0f;
    {
        int ta = TB_DUL, tb = -1, dia = st >> S_DIA & 1u, mel = st >> S_MEL & 1u, dul = st >> S_DUL & 1u, bn = band(f0);
        float ga = 0.62f, gb = 0.0f, ba = 0.8f, bb = 0.0f;
        if (dia && dul && mel)
            ta = TB_DD, ga = 1.0f, ba = 1.0f, tb = TB_MEL, gb = 0.62f, bb = 0.55f;
        else if (dia && mel)
            ta = TB_DIA, ga = 1.0f, ba = 1.0f, tb = TB_MEL, gb = 0.7f, bb = 0.55f;
        else if (dia && dul)
            ta = TB_DIA, ga = 0.95f, ba = 1.0f, tb = TB_DUL, gb = 0.55f, bb = 0.8f;
        else if (dia)
            ta = TB_DIA, ga = 1.0f, ba = 1.0f;
        else if (mel && dul)
            ta = TB_DUL, ga = 0.55f, ba = 0.8f, tb = TB_MEL, gb = 0.75f, bb = 0.55f;
        else if (mel)
            ta = TB_MEL, ga = 0.85f, ba = 0.55f;
        v->tb[0] = tab[ta][bn], v->g[0] = ga, v->inc[0] = f0 / EN_SR, v->ph[0] = frand();
        v->no = 1;
        bright = ba * ga;
        if (tb >= 0) {
            v->tb[1] = tab[tb][bn], v->g[1] = gb, v->inc[1] = f0 * fm_exp2f(det) / EN_SR, v->ph[1] = frand();
            v->no = 2;
            bright += bb * gb;
        }
        if (role == R_BASS && !player && (st >> S_SUB & 1u) && note - 12 >= 28) {
            v->tb[v->no] = tab[TB_SUB][band(f0 * 0.5f)], v->g[v->no] = 0.8f, v->inc[v->no] = f0 * 0.5f / EN_SR;
            v->ph[v->no] = frand();
            v->no++;
            bright += 0.3f;
        } else if (role != R_BASS && (st >> S_CPL & 1u) && note + 12 <= 98) {
            v->tb[v->no] = tab[ta == TB_DD ? TB_DIA : ta][band(f0 * 2.0f)];   /* the octave coupler: the front rank */
            v->g[v->no] = 0.5f;
            v->inc[v->no] = f0 * 2.0f * fm_exp2f(0.025f * (0.5f + age) / 12.0f) / EN_SR;
            v->ph[v->no] = frand();
            v->no++;
            bright += 0.35f;
        }
    }
    {                                            /* the level: the ranks together about as loud as one, a little more */
        float s = 0.0f;
        for (k = 0; k < v->no; k++)
            s += v->g[k] * v->g[k];
        s = fm_sqrtf(s);
        v->lvl = (0.55f + 0.45f * s) / s;
    }
    v->br = fm_clampf(bright / (v->no ? (float)v->no * 0.8f : 1.0f), 0.3f, 1.2f);
    v->f0 = f0;
    v->lp = v->lp2 = 0.0f;
    v->env = 0.0f;
    {                                            /* a reed speaks slowly, a low one slower */
        float sp = 0.018f + 0.05f * fm_clampf((72.0f - (float)note) / 40.0f, 0.0f, 1.0f);
        v->att_k = 1.0f - tau(sp * (1.35f - 0.45f * wind.p));
        v->rel_k = 1.0f - tau(0.045f + 0.03f * fm_clampf((60.0f - (float)note) / 24.0f, 0.0f, 1.0f));
    }
    {
        float p = fm_clampf(((float)note - 60.0f) * (1.0f / 30.0f), -0.8f, 0.8f) * pf(P_WIDTH);
        if (role == R_BASS)
            p *= 0.3f;
        v->gl = 0.72f * (1.0f - p);
        v->gr = 0.72f * (1.0f + p);
    }
    v->trem = note >= 55 ? 1.0f : 0.45f;
    v->mix = role_g[player ? R_PLAYER : role];
    v->gate = gate;
    v->note = (uint8_t)note;
    v->role = (uint8_t)(player ? R_PLAYER : role);
    v->on = 1;
    v->player = (uint8_t)player;
    {                                            /* the note into the screen's log */
        volatile en_logn_t *l = &EN_LOG[en_log_w % EN_NLOG];
        l->on = en_now_ms ? en_now_ms : 1u;
        l->off = 0u;
        l->note = (uint8_t)note;
        l->role = v->role;
        l->key = en_key;
        l->mode = en_mode;
        v->log = en_log_w;
        BARRIER();
        en_log_w = en_log_w + 1u;
    }
    knock(0.006f + 0.004f * frand(), 140.0f + (float)(note - 36), 0.025f, 0.008f + 0.004f * frand(), 0.006f, 3000.0f);
    en_notes_played++;
}
static void key_off_player(int note)
{
    int i;
    for (i = 0; i < NV; i++)
        if (ov[i].on && ov[i].player && ov[i].note == note && ov[i].gate < 0)
            key_up(&ov[i]);
}

/* -------------------------------------------------------------- spaces --- */
/* the church: a pre-delay, three diffusers, four long lines with a Householder mix, the highs damped */
#define RV0 1777
#define RV1 2371
#define RV2 2953
#define RV3 3613
#define AP0 223
#define AP1 337
#define AP2 479
#define PD_N 1024
static float rv_buf[RV0 + RV1 + RV2 + RV3 + AP0 + AP1 + AP2 + PD_N] EN_POOL;
static float *rv_d[4], *ap_d[3], *pd_d;
static const int RV_N[4] = {RV0, RV1, RV2, RV3}, AP_N[3] = {AP0, AP1, AP2};
static int rv_p[4], ap_p[3], pd_p;
static float rv_lp[4], rv_g[4], rv_rt = -1.0f;

/* -------------------------------------------------------- the sequence --- */
#define NEV 112
enum { E_KEY, E_CHORD, E_DYN, E_STOPS };
typedef struct {
    int32_t wait, gate;
    float val;
    uint16_t pcs;
    uint8_t type, note, used, root;
} ev_t;
static ev_t evq[NEV];
static int ev_n;

#define TPB 12                                   /* ticks a beat */
static int cur_bar;                              /* (the tests' ear) */
static void sched(int type, int32_t wait, int note, int32_t gate, uint16_t pcs, int root, float val)
{
    int i;
    for (i = 0; i < NEV; i++)
        if (!evq[i].used) {
            evq[i].used = 1;
            evq[i].type = (uint8_t)type;
            evq[i].wait = wait < 0 ? 0 : wait;
            evq[i].note = (uint8_t)note;
            evq[i].gate = gate;
            evq[i].pcs = pcs;
            evq[i].root = (uint8_t)root;
            evq[i].val = val;
            ev_n++;
            return;
        }
}

/* ------------------------------------------------------------ the piece --- */
/* A piece is a run of units, each a few bars: a phrase of a tune (steps), a gospel phrase, a voluntary's phrase, a
 * rest. compose() plays the bar it is in */
enum { U_STEPS, U_GOSPEL, U_VOL, U_REST, U_KEYNOTE };
enum { UF_INTRO = 1, UF_BREATH = 2, UF_VERSE_END = 4, UF_FINAL = 8, UF_CPL = 16, UF_CODA = 32, UF_SOFT = 64 };
typedef struct {
    const char *s, *c;                           /* steps (or a gospel phrase's melody), the gospel chords */
    const vphr_t *vp;                            /* a voluntary's phrase */
    uint8_t kind, nb, verse, x, fl, mel;         /* mel: the voluntary's line (0 new theme, 1 theme, 2 theme with a new
                                                  * end, 3 free); */
    int8_t tr, end;                              /* an extra key (semitones); the line's close (1 half, 2 home) */
    int16_t b0;                                  /* its first bar */
} unit_t;
#define NU 48

#define NST 18
typedef struct {
    uint8_t d, s, b, pass;                       /* eighths; soprano, bass (MIDI, in C); 1 soprano alone, 2 bass alone */
    ch_t c;
} hst_t;

static struct {
    int idiom, mode, tune, open, fl;
    uint16_t scale;                              /* pitch classes (absolute) */
    int meter, tbar, epb;                        /* beats a bar, ticks a bar, eighths a bar */
    float spt;                                   /* samples a tick (at the piece's tempo) */
    int bar, nbars, intro, coda;                 /* bars: the coda starts at coda; the piece ends at nbars */
    float drift;                                 /* the tempo's slow wander */
    int key0, htr, tr;                           /* the key; the tunes' move from C; now (with a unit's) */
    unit_t u[NU];
    int nu, ui, body0;                           /* units; the one playing; the first of the body */
    /* the harmony of this bar: up to two chords (the second from tick at2) */
    ch_t ch[2];
    int at2;
    int lh[4], nlh;                              /* the inner voices' last chord (voice leading) */
    /* a steps phrase: its steps, where they start, the inner parts found */
    hst_t st[NST];
    int nst, st_at[NST], hv[NST][4], satb[4], has_satb;
    ch_t hlast;
    /* a gospel phrase: its melody and its chords, a beat each */
    int gn, g_at[20], g_d[20], g_n[20], gbeats;
    ch_t gc[24];
    int gtop;                                    /* the last chord note the melody held (the voicing's top) */
    /* the singing line (voluntary) */
    int mlo, mhi, mprev, mprev2, mleap, mres;
    int theme_r[4], theme_n[4][5], theme_ok;
    int shape;
    float centre, dens;
    int ended;
} pc;

static int scale_has(int n) { return (pc.scale >> ((n % 12 + 12) % 12)) & 1; }
static uint16_t ch_pcs(ch_t c)
{
    uint16_t m = 0;
    int i;
    for (i = 0; i < CT_N[c.t]; i++)
        m |= (uint16_t)(1u << ((en_key + c.root + CT_IV[c.t][i]) % 12));
    return m;
}
static int ch_rootpc(ch_t c) { return (en_key + c.root) % 12; }
static uint16_t eff_scale(uint16_t chord)        /* the scale with the chord's own notes in it */
{
    uint16_t s = pc.scale;
    int p;
    for (p = 0; p < 12; p++)
        if ((chord >> p & 1u) && !(s >> p & 1u)) {
            if (s >> ((p + 11) % 12) & 1u)
                s &= (uint16_t)~(1u << ((p + 11) % 12));
            else
                s &= (uint16_t)~(1u << ((p + 1) % 12));
            s |= (uint16_t)(1u << p);
        }
    return s;
}

/* the bar's time: samples from its start to a tick, the bar slowing through (rit) */
static float bar_spt, bar_rit;
static int32_t at_tick(float t) { return (int32_t)((t + bar_rit * t * t / (2.0f * (float)pc.tbar)) * bar_spt); }
static int32_t dur(float from, float len) { return at_tick(from + len) - at_tick(from); }
static int32_t hum(float ms) { return (int32_t)((frand() * 2.0f - 1.0f) * ms * 44.1f * (0.3f + pf(P_RUBATO))); }

static void note_at(float tick, int note, float len_ticks, int role, int32_t extra)
{
    int32_t a = at_tick(tick) + extra, g = dur(tick, len_ticks);
#ifdef EN_HOST
    if (en_dbg_note)
        en_dbg_note(cur_bar, (int)tick, note, role, (int)len_ticks);
#endif
    sched(E_KEY, a, note, g < 600 ? 600 : g, 0, role, 0.0f);
}
static void chord_at(float tick, ch_t c)
{
    uint16_t m = ch_pcs(c);
#ifdef EN_HOST
    if (en_dbg_chord)
        en_dbg_chord(cur_bar, (int)tick, ch_rootpc(c), m);
#endif
    sched(E_CHORD, at_tick(tick), 0, 0, m, ch_rootpc(c), 0.0f);
}
static void dyn_at(float tick, float x) { sched(E_DYN, at_tick(tick), 0, 0, 0, 0, fm_clampf(x, 0.0f, 1.0f)); }

/* the phrase's push and pull: a bar's tempo (x the base) */
static float bar_tempo(int bip, int plen)
{
    float r = pf(P_RUBATO);
    static const float PUSH[4] = {0.01f, 0.04f, 0.02f, -0.05f};
    return 1.0f + r * PUSH[(bip * 4 / (plen > 0 ? plen : 4)) & 3] + pc.drift;
}

/* voice leading: these pitch classes as a close chord in lo..hi, moving least from the last */
static void voice_lead(const int *pcs, int n, int lo, int hi, int *out)
{
    int r, j, best = 1 << 30, prevm = 0, tmp[5];
    for (j = 0; j < pc.nlh; j++)
        prevm += pc.lh[j];
    prevm = pc.nlh ? prevm / pc.nlh : (lo + hi) / 2;
    for (r = 0; r < n; r++) {
        int base = lo + ((pcs[r] - lo) % 12 + 12) % 12, oct;
        for (oct = 0; oct < 2; oct++) {
            int d = 0, m = 0;
            tmp[0] = base + 12 * oct;
            for (j = 1; j < n; j++) {
                int x = tmp[j - 1] + ((pcs[(r + j) % n] - tmp[j - 1]) % 12 + 12) % 12;
                if (x == tmp[j - 1])
                    x += 12;
                tmp[j] = x;
            }
            for (j = 0; j < n; j++) {
                int k, e = 99;
                m += tmp[j];
                for (k = 0; k < pc.nlh; k++) {
                    int dd = iabs(tmp[j] - pc.lh[k]);
                    e = dd < e ? dd : e;
                }
                d += pc.nlh ? e : 0;
            }
            m /= n;
            d += 2 * iabs(m - prevm) / 3;
            if (tmp[n - 1] > hi)
                d += 30 + 4 * (tmp[n - 1] - hi);
            for (j = 1; j < n; j++)
                if (tmp[j] - tmp[j - 1] == 1)    /* no seconds rubbing in the middle */
                    d += 12;
            if (d < best) {
                best = d;
                for (j = 0; j < n; j++)
                    out[j] = tmp[j];
            }
        }
    }
    for (j = 0; j < n; j++)
        pc.lh[j] = out[j];
    pc.nlh = n;
}

/* --------------------------------------------------------- the melody --- */
/* (the voluntary's singing line) a note for this moment: near the last (steps above all, a leap turned back), on the
 * chord's notes where it leans, passing notes between, never a semitone above a chord note held long; toward the
 * phrase's contour. end: 1 a chord note, 2 home */
static int mel_pick(uint16_t chord, int root, int strong, int longn, float target, int end)
{
    float w[40], tot = 0.0f, r;
    int n, k = 0, cand[40], ch_char = MODE_CHAR[pc.mode];
    uint16_t sc = eff_scale(chord);
    for (n = pc.mlo; n <= pc.mhi && k < 40; n++) {
        int pcl = n % 12, iv = n - pc.mprev, a = iabs(iv), in = chord >> pcl & 1u;
        int above = !in && (chord >> ((pcl + 11) % 12) & 1u);
        float x;
        if (!(sc >> pcl & 1u))
            continue;
        x = a == 0 ? 0.35f : a <= 2 ? 3.0f : a <= 4 ? 1.5f : a == 5 ? 0.7f : a == 7 ? 0.5f : a <= 9 && a != 6 ? 0.12f
            : a == 12 ? 0.08f : 0.0f;
        if (pc.mleap >= 5 || pc.mleap <= -5) {
            if (iv != 0 && (iv > 0) == (pc.mleap > 0))
                x *= 0.08f;
            else if (a <= 2 && a > 0)
                x *= 2.5f;
        }
        if (pc.mres && (a == 0 || a > 2))
            x *= 0.06f;
        if (in)
            x *= strong ? 3.0f : 1.3f;
        else if (above)
            x *= (strong || longn) ? 0.015f : 0.35f;
        else
            x *= strong ? 0.06f : longn ? 0.15f : 1.0f;
        if (ch_char >= 0 && pcl == (en_key + ch_char) % 12 && !above)
            x *= strong ? 1.2f : 1.8f;
        if (end == 1 && !in)
            x = 0.0f;
        if (end == 2)
            x *= pcl == root ? 4.0f : in && (pcl == (root + 3) % 12 || pcl == (root + 4) % 12) ? 1.5f : in ? 0.4f : 0.0f;
        if (n == pc.mprev && pc.mprev == pc.mprev2)
            x *= 0.05f;
        else if (n == pc.mprev2 && n != pc.mprev)
            x *= 0.4f;
        {
            float d = ((float)n - target) * 0.25f;
            x *= 1.0f / (1.0f + d * d);
        }
        if (x <= 0.0f)
            continue;
        x *= x;
        cand[k] = n;
        w[k++] = x;
        tot += x;
    }
    if (!k || tot <= 0.0f) {
        int best = pc.mprev, bd = 99;
        for (n = pc.mlo; n <= pc.mhi; n++)
            if ((chord >> (n % 12) & 1u) && iabs(n - pc.mprev) < bd) {
                bd = iabs(n - pc.mprev);
                best = n;
            }
        n = best;
    } else {
        r = trand() * tot;
        n = cand[k - 1];
        for (k = 0; k < 40; k++) {
            r -= w[k];
            if (r <= 0.0f) {
                n = cand[k];
                break;
            }
        }
    }
    pc.mleap = n - pc.mprev;
    pc.mprev2 = pc.mprev;
    pc.mprev = n;
    pc.mres = !(chord >> (n % 12) & 1u);
    return n;
}
static float contour(float pos)                  /* -1 .. 1 over a phrase */
{
    switch (pc.shape) {
    case 0: return -0.5f + 1.3f * fm_sinf(FM_PI * pos);
    case 1: return 0.8f - 1.5f * pos;
    default: return -0.6f + 1.4f * fm_sinf(FM_PI * fm_minf(pos * 1.3f, 1.0f)) - 0.3f * pos;
    }
}
static int pick_rhy(const rhy_t *R, int nr, int last)
{
    float w[12], tot = 0.0f, want = 1.2f + 2.2f * pc.dens, r;
    int i;
    for (i = 0; i < nr; i++) {
        float d = (float)R[i].n - want;
        int ln = R[i].du[R[i].n - 1];
        w[i] = fm_expf(-d * d * 0.5f);
        if (last && (ln < 24 || R[i].n > 3))
            w[i] = 0.0f;
        if (last && R[i].n == 1)
            w[i] += 0.5f;
        tot += w[i];
    }
    r = trand() * tot;
    for (i = 0; i < nr; i++) {
        r -= w[i];
        if (r <= 0.0f)
            return i;
    }
    return 0;
}
static ch_t bar_ch(int tick) { return (pc.at2 > 0 && tick >= pc.at2) ? pc.ch[1] : pc.ch[0]; }
/* one bar of the line: new (kept as the theme), the theme again (refitted), the theme with a new end, or free.
 * mode 0 new (kept), 1 replay, 2 replay with a new cadence, 3 free; end 0, 1 half close, 2 home */
static void melody_bar(int bip, int plen, int mode, int end, int32_t lag)
{
    int ri, i, replay = (mode == 1 || (mode == 2 && bip < plen / 2)) && pc.theme_ok;
    const rhy_t *rh;
    ri = replay ? pc.theme_r[bip] : pick_rhy(R44, NA(R44), end != 0);
    if (end == 2 && mode == 3 && bip == plen - 1)
        ri = 0;
    rh = &R44[ri];
    if (!replay && mode == 0 && bip < 4)
        pc.theme_r[bip] = ri;
    for (i = 0; i < rh->n; i++) {
        int on = rh->on[i], du = rh->du[i], strong = on % 24 == 0 || du >= 24, last = end && i == rh->n - 1, n;
        ch_t c = bar_ch(on);
        float pos = ((float)(bip * pc.tbar + on)) / (float)(plen * pc.tbar);
        float target = pc.centre + 6.0f * contour(pos);
        if (replay) {
            n = pc.theme_n[bip][i];
            if ((strong || du >= 18) && !(ch_pcs(c) >> (n % 12) & 1u)) {
                pc.mprev = n;
                pc.mleap = 0;
                pc.mres = 0;
                n = mel_pick(ch_pcs(c), ch_rootpc(c), 1, 1, (float)n, last ? end : 0);
            } else {
                pc.mleap = n - pc.mprev;
                pc.mprev2 = pc.mprev;
                pc.mprev = n;
                pc.mres = 0;
            }
        } else {
            n = mel_pick(ch_pcs(c), ch_rootpc(c), strong, du >= 18, target, last ? end : 0);
            if (mode == 0 && bip < 4)
                pc.theme_n[bip][i] = n;
        }
        note_at((float)on, n, (float)du + 0.4f, R_TUNE, lag + hum(10.0f));
    }
    if (mode == 0 && bip == plen - 1)
        pc.theme_ok = 1;
}

/* ------------------------------------------------- the tunes' tables --- */
static int p_note(const char **pp)
{
    static const int8_t L[7] = {9, 11, 0, 2, 4, 5, 7};
    const char *p = *pp;
    int n;
    if (*p < 'A' || *p > 'G')
        return -1;
    n = L[*p - 'A'];
    p++;
    if (*p == '#')
        n++, p++;
    else if (*p == 'b')
        n--, p++;
    if (*p < '0' || *p > '9')
        return -1;
    n += 12 * (*p - '0' + 1);
    *pp = p + 1;
    return n;
}
static int lc(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int p_chord(const char **pp, ch_t *c)
{
    static const char *const RN[7] = {"vii", "iii", "vi", "iv", "ii", "v", "i"};
    static const int8_t RD[7] = {11, 4, 9, 5, 2, 7, 0};
    const char *p = *pp;
    int acc = 0, k, up, t;
    if (*p == 'b')
        acc = -1, p++;
    else if (*p == '#')
        acc = 1, p++;
    for (k = 0; k < 7; k++) {
        const char *r = RN[k];
        int j = 0;
        while (r[j] && lc(p[j]) == r[j])
            j++;
        if (!r[j])
            break;
    }
    if (k == 7)
        return -1;
    up = p[0] == 'I' || p[0] == 'V';
    while (*p == 'I' || *p == 'V' || *p == 'i' || *p == 'v')
        p++;
    if (p[0] == 'o' && p[1] == '7')
        t = T_DIM7, p += 2;
    else if (p[0] == 'o')
        t = T_DIM, p++;
    else if (p[0] == '%' && p[1] == '7')
        t = T_M7B5, p += 2;
    else if (p[0] == 'M' && p[1] == '7')
        t = T_MAJ7, p += 2;
    else if (p[0] == 's' && p[1] == '4')
        t = T_SUS4, p += 2;
    else if (p[0] == '+' && p[1] == '6')
        t = up ? T_6 : T_M6, p += 2;
    else if (p[0] == '5')
        t = T_5, p++;
    else if (p[0] == '7')
        t = up ? T_DOM7 : T_M7, p++;
    else
        t = up ? T_MAJ : T_MIN;
    c->root = (int8_t)((RD[k] + acc + 12) % 12);
    c->t = (uint8_t)t;
    c->inv = 0;
    if (*p == '/') {
        int d = p[1] - '0';
        c->inv = (uint8_t)(d == 3 ? 1 : d == 5 ? 2 : d == 7 ? 3 : 0);
        p += 2;
    }
    *pp = p;
    return 0;
}
static int p_int(const char **pp)
{
    int v = 0;
    while (**pp >= '0' && **pp <= '9')
        v = v * 10 + (*(*pp)++ - '0');
    return v;
}
static int parse_steps(const char *p, hst_t *st, int max)
{
    int n = 0;
    while (p && *p && n < max) {
        hst_t *s = &st[n];
        while (*p == ' ')
            p++;
        if (!*p)
            break;
        s->pass = 0;
        if (*p == 'p')
            s->pass = 1, p++;
        else if (*p == 'q')
            s->pass = 2, p++;
        s->d = (uint8_t)p_int(&p);
        if (*p++ != ':')
            return -1;
        if (s->pass == 2) {
            s->b = (uint8_t)p_note(&p);
            s->s = 0;
        } else {
            s->s = (uint8_t)p_note(&p);
            if (s->pass == 0) {
                if (*p++ != ':')
                    return -1;
                s->b = (uint8_t)p_note(&p);
                if (*p++ != ':' || p_chord(&p, &s->c) < 0)
                    return -1;
            }
        }
        n++;
    }
    return n;
}

/* ------------------------------------------------------ the part-writing --- */
/* the alto and tenor for a phrase, chord by chord: chord notes in range, the chord complete, the right doubling, the
 * least motion, no parallel fifths or octaves between any two parts (open: the singing school's bare fifths are
 * welcome), sevenths down, the leading note up */
static int hy_pen(const int *v, const int *p, ch_t c, ch_t pch, int has_prev)
{
    int i, j, pen = 0, cnt[12] = {0}, n = CT_N[c.t], root = ch_rootpc(c), lt = (en_key + 11) % 12, open = pc.open;
    for (i = 0; i < 4; i++)
        cnt[v[i] % 12]++;
    for (i = 0; i < n; i++)
        if (!cnt[(root + CT_IV[c.t][i]) % 12])
            pen += i == 1 && n >= 3 && open ? 5 : i < 2 ? 60 : i == 3 ? 40 : 4;
    if (n >= 3) {
        int third = (root + CT_IV[c.t][1]) % 12, fifth = (root + CT_IV[c.t][2]) % 12;
        if (cnt[third] > 1)
            pen += (c.t == T_MIN || c.t == T_DIM) && third != lt ? 3 : 30;
        if (n == 4 && cnt[(root + CT_IV[c.t][3]) % 12] > 1)
            pen += 50;
        if (cnt[lt] > 1 && (c.root == 7 || c.root == 11 || c.root == 4) && !open)
            pen += 50;
        if (cnt[fifth] > 1)
            pen += open ? 0 : 2;
    }
    if (v[1] < 55)                               /* the alto and tenor low in their voices: muddy */
        pen += 4 * (55 - v[1]);
    if (v[2] < 48)
        pen += 3 * (48 - v[2]);
    if (!has_prev)
        return pen + iabs(v[1] - (v[0] - 4)) + iabs(v[2] - (v[1] + v[3]) / 2) / 2;
    for (i = 1; i < 3; i++) {
        int d = iabs(v[i] - p[i]);
        pen += d > 7 ? 4 * d + 20 : d > 4 ? d + 2 : d;
    }
    for (i = 0; i < 4; i++)
        for (j = i + 1; j < 4; j++) {
            int a = v[i] - v[j], q = p[i] - p[j], mi = v[i] - p[i], mj = v[j] - p[j];
            if (a % 12 == q % 12 && (a % 12 == 0 || a % 12 == 7) && mi && mj) {
                if (open)
                    pen += a % 12 == 7 ? 3 : (mi > 0) == (mj > 0) ? 20 : 4;
                else
                    pen += (mi > 0) == (mj > 0) ? 200 : 60;
            }
        }
    if (v[1] < p[2] || v[2] > p[1])
        pen += 15;
    if (pch.root != c.root || pch.t != c.t) {
        if (has_sev(pch.t)) {                    /* the last chord's seventh: down a step */
            int sev = (en_key + pch.root + CT_IV[pch.t][3]) % 12;
            for (i = 1; i < 3; i++)
                if (p[i] % 12 == sev && !(v[i] == p[i] - 1 || v[i] == p[i] - 2))
                    pen += 40;
        }
        if (pch.t == T_SUS4) {                   /* a suspension: its fourth down to the third */
            int f4 = (en_key + pch.root + 5) % 12;
            for (i = 1; i < 3; i++)
                if (p[i] % 12 == f4 && !(v[i] == p[i] - 1 || v[i] == p[i] - 2))
                    pen += 40;
        }
        if (pch.root == 7 && (c.root == 0 || c.root == 9 || c.root == 8) && !open)   /* the leading note: up */
            for (i = 1; i < 3; i++)
                if (p[i] % 12 == lt && v[i] != p[i] + 1)
                    pen += 12;
    }
    return pen;
}
#define HY_NC 24
static uint8_t hy_a[NST][HY_NC], hy_t[NST][HY_NC], hy_n[NST], hy_back[NST][HY_NC];
static int hy_cands(int k, const hst_t *st)
{
    int a, t, n = 0, s = st->s + pc.tr, bs = st->b + pc.tr, wide;
    uint16_t m = ch_pcs(st->c);
    for (wide = 0; wide < 2 && !n; wide++)
        for (a = s - 1; a >= s - 12 - 4 * wide && a > bs + 1 - wide; a--) {
            if (!(m >> (a % 12) & 1u) || a < 52 - 3 * wide)
                continue;
            for (t = a - 1; t >= a - 12 - 4 * wide && t > bs - wide; t--)
                if (m >> (t % 12) & 1u && t >= 45 - 3 * wide && t <= 67 + 2 * wide && n < HY_NC) {
                    hy_a[k][n] = (uint8_t)a;
                    hy_t[k][n] = (uint8_t)t;
                    n++;
                }
        }
    if (!n) {
        hy_a[k][0] = (uint8_t)(s - 3);
        hy_t[k][0] = (uint8_t)((s + bs) / 2);
        n = 1;
    }
    return hy_n[k] = (uint8_t)n;
}
/* every chord step's alto and tenor (the cheapest path through the phrase); hv[k] the step's four parts (pass steps
 * keep the last chord's) */
static void hy_solve(void)
{
    int idx[NST], m = 0, k, i, j, cost[HY_NC], nc[HY_NC], v[4], p[4];
    for (k = 0; k < pc.nst; k++)
        if (!pc.st[k].pass)
            idx[m++] = k;
    if (!m)
        return;
    for (k = 0; k < m; k++) {
        const hst_t *st = &pc.st[idx[k]];
        ch_t c = st->c, pch = k ? pc.st[idx[k - 1]].c : pc.hlast;
        int n = hy_cands(k, st);
        v[0] = st->s + pc.tr;
        v[3] = st->b + pc.tr;
        for (i = 0; i < n; i++) {
            v[1] = hy_a[k][i];
            v[2] = hy_t[k][i];
            if (!k) {
                nc[i] = hy_pen(v, pc.satb, c, pch, pc.has_satb);
                continue;
            }
            p[0] = pc.st[idx[k - 1]].s + pc.tr;
            p[3] = pc.st[idx[k - 1]].b + pc.tr;
            nc[i] = 1 << 30;
            for (j = 0; j < hy_n[k - 1]; j++) {
                int qq;
                p[1] = hy_a[k - 1][j];
                p[2] = hy_t[k - 1][j];
                qq = cost[j] + hy_pen(v, p, c, pch, 1);
                if (qq < nc[i])
                    nc[i] = qq, hy_back[k][i] = (uint8_t)j;
            }
        }
        for (i = 0; i < n; i++)
            cost[i] = nc[i];
    }
    for (j = 0, i = 1; i < hy_n[m - 1]; i++)
        if (cost[i] < cost[j])
            j = i;
    for (k = m - 1; k >= 0; k--) {
        int s = idx[k];
        pc.hv[s][0] = pc.st[s].s + pc.tr;
        pc.hv[s][1] = hy_a[k][j];
        pc.hv[s][2] = hy_t[k][j];
        pc.hv[s][3] = pc.st[s].b + pc.tr;
        if (k)
            j = hy_back[k][j];
    }
    for (k = 1; k < pc.nst; k++)                 /* the passing steps: the chord's parts held */
        if (pc.st[k].pass)
            for (i = 0; i < 4; i++)
                pc.hv[k][i] = pc.hv[k - 1][i];
    for (i = 0; i < 4; i++)
        pc.satb[i] = pc.hv[idx[m - 1]][i];
    pc.has_satb = 1;
    pc.hlast = pc.st[idx[m - 1]].c;
}

/* ------------------------------------------------------- the idioms --- */
static void key_for(const unit_t *u)             /* the unit's key (an amen section can move to the subdominant) */
{
    int i;
    pc.tr = pc.htr + u->tr;
    en_key = (uint8_t)((pc.key0 + u->tr + 12) % 12);
    pc.scale = 0;
    for (i = 0; i < 7; i++)
        pc.scale |= (uint16_t)(1u << ((en_key + MODE_ST[pc.mode][i]) % 12));
}
static float unit_x(const unit_t *u, int bib)
{
    static const float PX[4] = {0.9f, 1.0f, 1.04f, 0.94f};
    return (float)u->x * 0.01f * PX[bib & 3];
}
static void bar_time(const unit_t *u, int bib)
{
    int last = bib == u->nb - 1;
    bar_spt = pc.spt / bar_tempo(bib, u->nb);
    bar_rit = 0.0f;
    if (last && u->kind != U_REST)
        bar_rit = (u->fl & UF_FINAL) ? 0.35f + 0.35f * pf(P_RUBATO)
                  : (u->fl & UF_VERSE_END) ? 0.12f + 0.2f * pf(P_RUBATO) : 0.05f + 0.15f * pf(P_RUBATO);
    if (u->kind == U_VOL && last && !(u->fl & UF_FINAL) && u->end != 2)
        bar_rit *= 0.5f;
}

/* a phrase of steps (hymn, shape note, amen): the four parts as solved, ties for the inner parts held over, the
 * soprano and bass struck again on a repeated note, a breath at the phrase's end */
static void steps_bar(const unit_t *u, int bib)
{
    int k, i, b0 = bib * pc.epb, b1 = b0 + pc.epb, lastk, lasts = -1, lastb = -1, first = -1;
    if (bib == 0) {
        pc.nst = parse_steps(u->s, pc.st, NST);
        if (pc.nst <= 0) {
            pc.nst = 0;
            return;
        }
        for (k = 0, i = 0; k < pc.nst; k++)
            pc.st_at[k] = i, i += pc.st[k].d;
        hy_solve();
    }
    if (!pc.nst)
        return;
    lastk = pc.nst - 1;
    for (k = 0; k < pc.nst; k++) {
        if (!pc.st[k].pass && first < 0)
            first = k;
        if (pc.st[k].pass != 2)
            lasts = k;
        if (pc.st[k].pass != 1)
            lastb = k;
    }
    dyn_at(0.0f, unit_x(u, bib));
    for (k = 0; k < pc.nst; k++) {
        const hst_t *st = &pc.st[k];
        float on, len;
        int nn, j;
        if (pc.st_at[k] < b0 || pc.st_at[k] >= b1)
            continue;
        on = (float)((pc.st_at[k] - b0) * 6);
        len = (float)(st->d * 6);
        if (!st->pass) {
            chord_at(on, st->c);
#ifdef EN_HOST
            if (en_dbg_satb)
                en_dbg_satb(cur_bar, (int)on, pc.hv[k], pc.open | (k == first ? 2 : 0));
#endif
        }
        /* the soprano */
        if (st->pass != 2) {
            float l = len;
            nn = st->s + pc.tr;
            for (j = k + 1; j < pc.nst && pc.st[j].pass == 2; j++)
                l += (float)(pc.st[j].d * 6);
            if (j < pc.nst && pc.st[j].s + pc.tr == nn)
                l -= 3.0f;                       /* a repeated note: struck again */
            else
                l += 0.5f;
            if (k == lasts)
                l += (u->fl & UF_FINAL) ? 30.0f : (u->fl & UF_VERSE_END) ? -12.0f : (u->fl & UF_BREATH) ? -6.0f : 0.0f;
            note_at(on, nn, l, R_TUNE, hum(5.0f));
        }
        /* the bass */
        if (st->pass != 1) {
            float l = len;
            nn = st->b + pc.tr;
            for (j = k + 1; j < pc.nst && pc.st[j].pass == 1; j++)
                l += (float)(pc.st[j].d * 6);
            if (j < pc.nst && pc.st[j].b + pc.tr == nn)
                l -= 3.0f;
            else
                l += 0.5f;
            if (k == lastb)
                l += (u->fl & UF_FINAL) ? 30.0f : (u->fl & UF_VERSE_END) ? -12.0f : (u->fl & UF_BREATH) ? -6.0f : 0.0f;
            note_at(on, nn, l, R_BASS, hum(5.0f) + 60);
        }
        /* the alto and tenor: held over a common tone, else struck */
        if (!st->pass)
            for (i = 1; i < 3; i++) {
                int prev = -1, ends = 0;
                float l = len;
                nn = pc.hv[k][i];
                for (j = k - 1; j >= 0; j--)
                    if (!pc.st[j].pass) {
                        prev = pc.hv[j][i];
                        break;
                    }
                if (k > 0 && prev == nn)
                    continue;
                for (j = k + 1; j < pc.nst && (pc.st[j].pass || pc.hv[j][i] == nn); j++)
                    l += (float)(pc.st[j].d * 6);
                ends = j >= pc.nst;
                if (ends)
                    l += (u->fl & UF_FINAL) ? 30.0f : (u->fl & UF_VERSE_END) ? -12.0f : (u->fl & UF_BREATH) ? -6.0f
                         : 0.0f;
                else
                    l += 0.5f;
                note_at(on, nn, l, R_INNER, hum(5.0f) + 30 * i);
            }
    }
    (void)lastk;
}

/* a gospel phrase: the tune on top of block chords (a chord note in the tune: the three below it, close), a bass on
 * the beats (root and fifth, a walk into the next chord), and while the tune holds at a close, a turnaround */
static void gch_put(int beat, const char *tok, ch_t *last)
{
    ch_t c;
    const char *p = tok;
    if (*tok == '-' || p_chord(&p, &c) < 0)
        c = *last;
    pc.gc[beat] = c;
    *last = c;
}
static int gtone(ch_t c, int note) { return ch_pcs(c) >> (note % 12) & 1u; }
static void gospel_parse(const unit_t *u)
{
    const char *p = u->s;
    int n = 0, at = 0, b = 0, i;
    ch_t last = {0, T_MAJ, 0};
    while (*p && n < 20) {
        while (*p == ' ')
            p++;
        if (!*p)
            break;
        pc.g_d[n] = p_int(&p);
        p++;
        pc.g_at[n] = at;
        if (*p == 'r')
            pc.g_n[n] = -1, p++;
        else
            pc.g_n[n] = p_note(&p) + pc.tr;
        at += pc.g_d[n];
        n++;
    }
    pc.gn = n;
    p = u->c;
    while (*p && b < 24) {
        char tok[12];
        int k = 0;
        while (*p == ' ')
            p++;
        if (!*p)
            break;
        while (*p && *p != ' ' && k < 11)
            tok[k++] = *p++;
        tok[k] = 0;
        gch_put(b++, tok, &last);
    }
    for (; b < 24; b++)
        pc.gc[b] = last;
    pc.gbeats = u->nb * pc.meter;
    /* a held close: a turnaround under it (the tune's note in every chord) */
    if (n) {
        int lb = pc.g_at[n - 1] / 2, hold = pc.g_d[n - 1] / 2, w = pc.g_n[n - 1] - pc.tr, rel = (w % 12 + 12) % 12;
        ch_t c = pc.gc[lb];
        static const char *const F4[4][4] = {{"I", "IV", "#ivo7", "I/5"}, {"V", "ii7", "II7", "V7"},
                                             {"V", "V", "I/5", "V7"}, {"V", "V", "iii", "V7"}};
        static const char *const F3[4][3] = {{"I", "IV", "#ivo7"}, {"V", "ii7", "V7"}, {"V", "I/5", "V7"},
                                             {"V", "iii", "V7"}};
        int f = -1, same = 1;
        for (i = lb + 1; i < lb + hold && i < 24; i++)
            same &= pc.gc[i].root == c.root && pc.gc[i].t == c.t;
        if (c.root == 0 && rel == 0)
            f = 0;
        else if (c.root == 7 && rel == 2)
            f = 1;
        else if (c.root == 7 && rel == 7)
            f = 2;
        else if (c.root == 7 && rel == 11)
            f = 3;
        if (u->fl & UF_FINAL) {                  /* the last close: a plagal amen under the held tonic */
            static const char *const A4[8] = {"I", "IV", "#ivo7", "I/5", "IV", "iv", "I", "I"};
            static const char *const A3[6] = {"I", "IV", "#ivo7", "IV", "iv", "I"};
            ch_t l2 = c;
            if (c.root == 0 && rel == 0)
                for (i = 0; i < pc.meter * 2 && lb + i < 24; i++)
                    gch_put(lb + i, pc.meter == 4 ? A4[i] : A3[i], &l2);
        } else if (f >= 0 && same && hold >= pc.meter) {
            ch_t l2 = c;
            for (i = 0; i < pc.meter && lb + i < 24; i++)
                gch_put(lb + i, pc.meter == 4 ? F4[f][i] : F3[f][i], &l2);
        }
    }
}
static int gbass(ch_t c)                         /* a chord's bass: its root (or the third or fifth asked) */
{
    int iv = c.inv == 1 ? CT_IV[c.t][1] : c.inv == 2 ? CT_IV[c.t][2] : c.inv == 3 && CT_N[c.t] > 3 ? CT_IV[c.t][3] : 0;
    return in_rng((en_key + c.root + iv) % 12, 36);
}
static void gvoice(ch_t c, int top, int *out, int *n)   /* the block chord under a top note */
{
    int x, k = 0;
    uint16_t m = ch_pcs(c);
    for (x = top - 1; x >= top - 12 && k < 3; x--)
        if ((m >> (x % 12) & 1u) && x >= 50)
            out[k++] = x;
    *n = k;
}
static void gospel_bar(const unit_t *u, int bib)
{
    int b0 = bib * pc.epb, b1 = b0 + pc.epb, j, k, pts[24], np = 0, i;
    if (bib == 0) {
        gospel_parse(u);
        pc.gtop = -1;
    }
    dyn_at(0.0f, unit_x(u, bib));
    /* the chords and the bass, a beat at a time */
    for (j = 0; j < pc.meter; j++) {
        int beat = bib * pc.meter + j, chg = j == 0 || pc.gc[beat].root != pc.gc[beat - 1].root ||
                                                 pc.gc[beat].t != pc.gc[beat - 1].t || pc.gc[beat].inv != pc.gc[beat - 1].inv;
        ch_t c = pc.gc[beat];
        int bn = gbass(c), from = beat;
        float t = (float)(j * TPB);
        if (chg)
            chord_at(t, c);
        while (from > 0 && pc.gc[from - 1].root == c.root && pc.gc[from - 1].t == c.t && pc.gc[from - 1].inv == c.inv)
            from--;
        if (!chg && (pc.fl & (F_ALT | F_WALK)) && pc.meter == 4 && (beat - from) % 4 == 2 && c.inv == 0)
            bn = in_rng((en_key + c.root + 7) % 12, 31);   /* the fifth, below: the old two-beat bass */
        if (j == pc.meter - 1 && (pc.fl & F_WALK) && beat - from >= 2 && beat + 1 < pc.gbeats + (u->fl & UF_FINAL ? 0 : 1)) {
            ch_t nx = beat + 1 < 24 ? pc.gc[beat + 1] : c;
            int iv = ((nx.root - c.root) % 12 + 12) % 12, r = gbass(c), nr = gbass(nx), w = -1;
            if (beat + 1 >= pc.gbeats)           /* the next phrase: back to the tonic */
                nr = in_rng(en_key, 36), iv = ((0 - c.root) % 12 + 12) % 12;
            if (iv == 5)
                w = nr - 1 > r ? nr - 1 : nr + 1;
            else if (iv == 7)
                w = nr + 2;
            else if (iv == 2 || iv == 10 || iv == 8)
                w = iv == 2 ? nr - 1 : nr + 1;
            else if (iv == 9 || iv == 3 || iv == 4)
                w = iv == 9 ? nr + 2 : nr - 2;
            if (w >= 0 && !(iv == 2 || iv == 10 || iv == 8) && !scale_has(w))
                w = -1;
            if (w >= 0)
                bn = w;
        }
        /* a revival bass pulses a beat at a time; a slower one holds (the same note on: one note); a waltz: the bass
         * on the downbeat, the chords on two and three */
        if (pc.meter == 3 && (pc.fl & F_ALT) && j && !chg)
            continue;
        note_at(t, bn, ((pc.fl & (F_WALK | F_ALT)) ? (float)TPB - 2.5f : (float)TPB + 0.5f) +
                           ((u->fl & UF_FINAL) && beat == pc.gbeats - 1 ? (float)pc.tbar - 6.0f : 0.0f),
                R_BASS, hum(4.0f) + 50);
    }
    /* the tune; the points where the block chord is found again (each tune note, each chord change) */
    for (k = 0; k < pc.gn; k++)
        if (pc.g_at[k] >= b0 && pc.g_at[k] < b1) {
            int nn = pc.g_n[k];
            float on = (float)((pc.g_at[k] - b0) * 6), l = (float)(pc.g_d[k] * 6);
            pts[np++] = pc.g_at[k];
            if (nn < 0)
                continue;
            if (k + 1 < pc.gn && pc.g_n[k + 1] == nn)
                l -= 3.0f;
            else if (k + 1 < pc.gn)
                l += 0.5f;
            if (k == pc.gn - 1)
                l += (u->fl & UF_FINAL) ? (float)(pc.tbar * 2) - 6.0f : (u->fl & UF_VERSE_END) ? -10.0f : -4.0f;
            note_at(on, nn, l, R_TUNE, hum(6.0f));
        }
    for (j = 0; j < pc.meter; j++) {
        int beat = bib * pc.meter + j, e = b0 + j * 2, have = 0, waltz = pc.meter == 3 && (pc.fl & F_ALT);
        if (j && !waltz && pc.gc[beat].root == pc.gc[beat - 1].root && pc.gc[beat].t == pc.gc[beat - 1].t)
            continue;
        for (i = 0; i < np; i++)
            have |= pts[i] == e;
        if (!have && np < 24)
            pts[np++] = e;
    }
    for (i = 1; i < np; i++)                     /* in order */
        for (j = i; j > 0 && pts[j] < pts[j - 1]; j--) {
            int t = pts[j];
            pts[j] = pts[j - 1];
            pts[j - 1] = t;
        }
    for (i = 1, j = 1; i < np; i++) {            /* a passing note in the tune over the same chord: the chord held */
        int e = pts[i], pe = pts[j - 1], top = -1;
        ch_t c = pc.gc[e / 2 < 24 ? e / 2 : 23], pc0 = pc.gc[pe / 2 < 24 ? pe / 2 : 23];
        for (k = pc.gn - 1; k >= 0; k--)
            if (pc.g_at[k] <= e) {
                top = pc.g_n[k];
                break;
            }
        if ((top < 0 || !gtone(c, top)) && c.root == pc0.root && c.t == pc0.t && c.inv == pc0.inv &&
            !(pc.meter == 3 && (pc.fl & F_ALT) && !(e & 1)))   /* (a waltz keeps its beats) */
            continue;
        pts[j++] = e;
    }
    np = np ? j : 0;
    for (i = 0; i < np; i++) {
        int e = pts[i], to = i + 1 < np ? pts[i + 1] : b1, top = -1, v[3], nv, x;
        ch_t c = pc.gc[e / 2 < 24 ? e / 2 : 23];
        for (k = pc.gn - 1; k >= 0; k--)         /* the tune's note sounding here */
            if (pc.g_at[k] <= e) {
                top = pc.g_n[k];
                break;
            }
        if (top < 0)                             /* a rest in the tune: under the last note */
            top = pc.gtop >= 0 ? pc.gtop : 67 + pc.tr;
        pc.gtop = top;
        (void)x;
        gvoice(c, top, v, &nv);                  /* the chord's notes under the tune's (a passing note on top) */
        for (k = 0; k < nv; k++) {
            float l = (float)((to - e) * 6) + (pc.meter == 3 && (pc.fl & F_ALT) ? -2.5f : 0.5f);
            if (to >= pc.gbeats * 2 && (u->fl & UF_FINAL))
                l += (float)(pc.tbar) - 6.0f;
            note_at((float)((e - b0) * 6), v[k], l, R_INNER, hum(4.0f) + 25 * k);
        }
    }
}

/* a voluntary's bar: held chords (close, voice-led), the bass or a pedal point under them, the singing line */
static void vol_bar(const unit_t *u, int bib)
{
    const vphr_t *ph = u->vp;
    int j, i, last = bib == u->nb - 1, fin = (u->fl & UF_FINAL) && last;
    pc.ch[0] = ph->c[bib][0];
    pc.at2 = ph->c[bib][1].root == 99 ? -1 : pc.tbar / 2;
    if (pc.at2 > 0)
        pc.ch[1] = ph->c[bib][1];
    dyn_at(0.0f, (float)u->x * 0.01f * (0.92f + 0.12f * (float)(bib & 1)));
    for (j = 0; j < (pc.at2 > 0 ? 2 : 1); j++) {
        ch_t c = pc.ch[j];
        int pcs[4], up[4], n = 0, from = j ? pc.at2 : 0, len = pc.at2 > 0 ? pc.tbar / 2 : pc.tbar;
        float l = (float)len + 0.5f + (fin ? (float)pc.tbar : 0.0f);
        chord_at((float)from, c);
        for (i = 1; i < CT_N[c.t] && n < 3; i++)
            pcs[n++] = (en_key + c.root + CT_IV[c.t][i]) % 12;
        if (n < 3)
            pcs[n++] = ch_rootpc(c);
        voice_lead(pcs, n, 53, 70, up);
        for (i = 0; i < n; i++)
            note_at((float)from, up[i], l, R_INNER, hum(6.0f) + 40 * i);
        if (ph->ped < 0)
            note_at((float)from, in_rng((en_key + c.root) % 12, 36), l, R_BASS, hum(5.0f));
    }
    if (ph->ped >= 0)
        note_at(0.0f, in_rng((en_key + ph->ped) % 12, 36), (float)pc.tbar + 0.5f + (fin ? (float)pc.tbar : 0.0f),
                R_BASS, 0);
    if (u->fl & UF_INTRO)
        return;
    if (bib == 0) {
        pc.shape = u->mel == 3 ? tirand(3) : u->end == 2 ? 1 : 0;
        pc.centre = (float)(pc.mlo + pc.mhi) * 0.5f + (u->mel == 3 ? 2.0f : -1.0f);
        if (u->mel == 0)
            pc.theme_ok = 0;
    }
    if (fin) {                                   /* the last word: one long note home */
        int n = mel_pick(ch_pcs(pc.ch[0]), ch_rootpc(pc.ch[0]), 1, 1, (float)pc.mprev, 2);
        note_at(0.0f, n, (float)pc.tbar * 2.0f, R_TUNE, 0);
        return;
    }
    {
        int mode = u->mel, end = last ? u->end : 0;
        if (mode != 3 && !pc.theme_ok)
            mode = mode == 0 ? 0 : 3;
        if ((u->fl & UF_CODA) && bib >= 2 && !fin)
            return;                              /* the close: the line rests, the chords sing */
        melody_bar(bib, u->nb, mode, end, (int32_t)(0.01f * EN_SR));
    }
}

/* --------------------------------------------------------- the plan --- */
static unit_t *add(int kind, const char *s, int nb, int x, int fl)
{
    unit_t *u;
    if (pc.nu >= NU)
        return &pc.u[NU - 1];
    u = &pc.u[pc.nu++];
    __builtin_memset(u, 0, sizeof *u);
    u->kind = (uint8_t)kind;
    u->s = s;
    u->nb = (uint8_t)nb;
    u->x = (uint8_t)x;
    u->fl = (uint8_t)fl;
    return u;
}
static int steps_bars(const char *s)             /* a phrase's bars */
{
    static hst_t t[NST];
    int n = parse_steps(s, t, NST), e = 0, k;
    for (k = 0; k < n; k++)
        e += t[k].d;
    return (e + pc.epb - 1) / pc.epb;
}
/* the tunes' key: a transposition from C that keeps the soprano under G5 and the bass over D2 */
static int pick_tr(const char *const *ph, int n)
{
    static hst_t t[NST];
    int k, i, hi = 0, lo = 127, slo = 127, ok[12], m = 0, tr, best = 0, bd = 1 << 20;
    for (k = 0; k < n; k++) {
        int c = parse_steps(ph[k], t, NST);
        for (i = 0; i < c; i++) {
            if (t[i].pass != 2 && t[i].s > hi)
                hi = t[i].s;
            if (t[i].pass != 2 && t[i].s < slo)
                slo = t[i].s;
            if (t[i].pass != 1 && t[i].b < lo)
                lo = t[i].b;
        }
    }
    for (tr = -5; tr <= 6; tr++) {               /* the soprano between B3 and G5, the bass over D2 */
        int d = (hi + tr > 79 ? hi + tr - 79 : 0) + (slo + tr < 59 ? 59 - slo - tr : 0) + (lo + tr < 38 ? 38 - lo - tr : 0);
        if (!d)
            ok[m++] = tr;
        if (d < bd)
            bd = d, best = tr;
    }
    return m ? ok[tirand(m)] : best;
}
static int tune_pick(int mask, int n)
{
    int k, c = 0, ok[8];
    for (k = 0; k < n && k < 8; k++)
        if (mask >> k & 1)
            ok[c++] = k;
    return c ? ok[tirand(c)] : 0;
}

static void plan_hymn(const style_t *s, float want_bars)
{
    const tune_t *t;
    int nph, k, v, nv, nb = 0, cpl;
    if (pc.idiom == ID_HYMN) {
        pc.tune = tune_pick(s->tunes, NHYMN);
        t = &HYMNS[pc.tune];
    } else {
        pc.tune = tune_pick(s->tunes, NSHAPE);
        t = &SHAPES[pc.tune];
        pc.open = 1;
    }
    pc.mode = t->mode;
    pc.meter = t->meter;
    pc.epb = pc.meter * 2;
    nph = t->ph[3] ? 4 : 3;
    {
        const char *list[4] = {t->ph[0], t->ph[1], t->ph[2], t->ph[3] ? t->ph[3] : t->ph[1]};
        pc.htr = pick_tr(list, 4);
    }
    pc.key0 = (pc.htr + 12) % 12;
    for (k = 0; k < nph; k++)
        nb += steps_bars(t->ph[k]);
    if (nph == 3)
        nb += steps_bars(t->ph[1]);
    nv = clampi((int)((want_bars - 8.0f) / (float)nb + 0.4f), 1, 5);
    cpl = (s->fl & F_CPL) && nv > 1;
    if (pc.idiom == ID_HYMN) {                   /* the organist gives out the last line */
        const char *lp = t->ph[3] ? t->ph[3] : t->ph[1];
        add(U_STEPS, lp, steps_bars(lp), 45, UF_INTRO | UF_VERSE_END);
    } else {                                     /* the singing school: the keynote, a bare fifth */
        add(U_KEYNOTE, 0, 2, 40, UF_INTRO);
    }
    pc.body0 = pc.nu;
    for (v = 0; v < nv; v++) {
        static const uint8_t VX[5] = {62, 55, 68, 58, 64};
        int last = v == nv - 1, x = last && nv > 1 ? 80 : VX[v];
        if (v == 0 && (s->fl & F_SOFT1) && nv > 1)
            x = 46;
        for (k = 0; k < 4; k++) {
            const char *p = k < nph ? t->ph[k] : t->ph[1];
            unit_t *u;
            if (nph == 3 && k == 3)
                p = t->ph[1];
            u = add(U_STEPS, p, steps_bars(p), x, (k == 3 ? UF_VERSE_END : UF_BREATH) | (last && cpl ? UF_CPL : 0));
            u->verse = (uint8_t)(v + 1);
            if (last && k == 3 && pc.idiom == ID_SHAPE)
                u->fl = (uint8_t)((u->fl & ~UF_VERSE_END) | UF_FINAL), u->nb++;
        }
    }
    if (pc.idiom == ID_HYMN) {
        const char *a = pc.mode == M_AEO ? AMEN_MIN[0] : AMEN_MAJ[tirand(2)];
        unit_t *u = add(U_STEPS, a, steps_bars(a) + 1, 42, UF_FINAL | UF_CODA);
        (void)u;
    } else {
        pc.u[pc.nu - 1].fl |= UF_CODA;
    }
}

static void plan_gospel(const style_t *s, float want_bars)
{
    const gtune_t *g;
    int k, v, nv, nb;
    pc.tune = tune_pick(s->tunes, NGOSPEL);
    g = &GOSPEL[pc.tune];
    pc.mode = M_ION;
    pc.meter = g->meter;
    pc.epb = pc.meter * 2;
    pc.htr = tirand(8) - 4;
    pc.htr = pc.htr > 3 ? 3 : pc.htr;
    pc.key0 = (pc.htr + 12) % 12;
    nb = 16;
    nv = clampi((int)((want_bars - 9.0f) / (float)nb + 0.4f), 1, 4);
    {
        unit_t *u = add(U_GOSPEL, g->mel[3], 4, 48, UF_INTRO | UF_VERSE_END);
        u->c = g->chd[3];
    }
    pc.body0 = pc.nu;
    for (v = 0; v < nv; v++) {
        int last = v == nv - 1, x = last && nv > 1 ? 78 : v & 1 ? 66 : 60;
        for (k = 0; k < 4; k++) {
            unit_t *u = add(U_GOSPEL, g->mel[k], 4, x, (k == 3 ? UF_VERSE_END : UF_BREATH) |
                                                      (last && (s->fl & F_CPL) && nv > 1 ? UF_CPL : 0));
            u->c = g->chd[k];
            u->verse = (uint8_t)(v + 1);
        }
    }
    {                                            /* the tag: the last line again, slower, an amen under its end */
        unit_t *u = add(U_GOSPEL, g->mel[3], 5, 58, UF_FINAL | UF_CODA);
        u->c = g->chd[3];
    }
}

static void plan_vol(const style_t *s, float want_bars)
{
    int minor = (s->modes & MB(M_AEO)) && (!(s->modes & MB(M_ION)) || trand() < 0.5f), cyc, c;
    const vphr_t (*V)[2] = minor ? VMIN : VMAJ;
    unit_t *u;
    pc.mode = minor ? M_AEO : M_ION;
    pc.meter = 4;
    pc.epb = 8;
    pc.key0 = tirand(12);
    pc.htr = 0;
    pc.dens = s->fl & F_DENSE ? 0.6f : 0.35f;
    cyc = clampi((int)((want_bars - 12.0f) / 16.0f + 0.5f), 1, 6);
    u = add(U_VOL, 0, 4, 40, UF_INTRO);
    u->vp = &V[V_INTRO][tirand(2)];
    pc.body0 = pc.nu;
    for (c = 0; c < cyc; c++) {
        int a = tirand(2);
        u = add(U_VOL, 0, 4, 55, UF_BREATH);
        u->vp = &V[V_ANT][a], u->mel = 0, u->end = 1;
        u = add(U_VOL, 0, 4, 60, UF_BREATH);
        u->vp = &V[V_CON][tirand(2)], u->mel = 2, u->end = 2;
        u = add(U_VOL, 0, 4, 72, UF_BREATH);
        u->vp = &V[V_SEQ][tirand(2)], u->mel = 3, u->end = 1;
        u = add(U_VOL, 0, 4, 66, UF_BREATH);
        u->vp = &V[V_DOM][tirand(2)], u->mel = 3, u->end = 1;
        u = add(U_VOL, 0, 4, 58, UF_BREATH);
        u->vp = &V[V_ANT][a], u->mel = 1, u->end = 1;
        u = add(U_VOL, 0, 4, 52, UF_BREATH | UF_VERSE_END);
        u->vp = &V[V_CON][tirand(2)], u->mel = 2, u->end = 2;
    }
    u = add(U_VOL, 0, 4, 42, UF_FINAL | UF_CODA);
    u->vp = &V[V_TON][tirand(2)], u->mel = 3, u->end = 2;
}

static void plan_amen(const style_t *s, float want_bars)
{
    int minor = (s->modes & MB(M_AEO)) && (!(s->modes & MB(M_ION)) || trand() < 0.4f), n, k, prev = -1, bars = 0;
    int travel = 0, sub;
    pc.mode = minor ? M_AEO : M_ION;
    pc.meter = 4;
    pc.epb = 8;
    {
        const char *const *L = minor ? AMEN_MIN : AMEN_MAJ;
        pc.htr = pick_tr(L, minor ? NAMIN : NAMAJ);
    }
    pc.key0 = (pc.htr + 12) % 12;
    sub = pc.htr <= 0 ? 5 : -5;                  /* the subdominant up, or the dominant down: the range kept */
    add(U_STEPS, minor ? AMEN_MIN[3] : AMEN_MAJ[5], 3, 36, UF_INTRO | UF_VERSE_END);
    add(U_REST, 0, 1, 30, 0);
    pc.body0 = pc.nu;
    n = 0;
    while (bars < (int)want_bars - 8 && pc.nu < NU - 4) {
        const char *p;
        unit_t *u;
        int np = minor ? NAMIN : NAMAJ;
        do
            k = tirand(np);
        while (k == prev && np > 1);
        prev = k;
        p = minor ? AMEN_MIN[k] : AMEN_MAJ[k];
        if ((s->fl & F_TRAVEL) && n >= 3 && !travel && trand() < 0.4f && !minor)
            travel = 3 + tirand(2);              /* a few amens in the subdominant, then home */
        u = add(U_STEPS, p, steps_bars(p), 44 + tirand(26), UF_VERSE_END);
        if (travel > 0) {
            u->tr = (int8_t)sub;
            if (--travel == 0)
                travel = -1;
        }
        bars += u->nb;
        u = add(U_REST, 0, 1 + (tirand(3) == 0), 30, 0);
        bars += u->nb;
        n++;
    }
    {
        const char *p = minor ? AMEN_MIN[2] : AMEN_MAJ[1];
        add(U_STEPS, p, steps_bars(p) + 1, 38, UF_FINAL | UF_CODA);
    }
}

static void plan(void)
{
    const style_t *s = sty(style_i);
    float want, bar_s;
    int k, b = 0;
    pc.nu = 0;
    pc.fl = s->fl;
    want = (float)LEN_MIN[clampi(par[P_LENGTH], 0, 4)] * 60.0f * (0.9f + 0.2f * trand());
    /* the bar's seconds at the style's own metre come after the tune is chosen: assume 4/4 first */
    bar_s = 4.0f * 60.0f / (float)par[P_TEMPO];
    switch (pc.idiom) {
    case ID_HYMN:
    case ID_SHAPE: plan_hymn(s, want / bar_s); break;
    case ID_GOSPEL: plan_gospel(s, want / bar_s); break;
    case ID_VOLUNTARY: plan_vol(s, want / bar_s); break;
    default: plan_amen(s, want / bar_s); break;
    }
    pc.intro = -1;
    pc.coda = -1;
    for (k = 0; k < pc.nu; k++) {
        pc.u[k].b0 = (int16_t)b;
        if (k == pc.body0)
            pc.intro = b;
        if ((pc.u[k].fl & UF_CODA) && pc.coda < 0)
            pc.coda = b;
        b += pc.u[k].nb;
    }
    pc.nbars = b;
    if (pc.intro < 0)
        pc.intro = 0;
    if (pc.coda < 0)
        pc.coda = b;
    bar_s = (float)pc.meter * 60.0f / (float)par[P_TEMPO];
    en_track_len_ms = (uint32_t)((float)pc.nbars * bar_s * 1000.0f + 6000.0f);
}

static void tempo_set(void)
{
    int bpm = par[P_TEMPO];
    if (pc.idiom == ID_GOSPEL && pc.meter == 3)
        bpm = bpm * 5 / 4;                       /* a gospel waltz: a little quicker a beat */
    en_bpm = (uint8_t)bpm;
    pc.spt = EN_SR * 60.0f / ((float)bpm * (float)TPB);
}

static void new_piece(void)
{
    uint32_t seed;
    const style_t *s = sty(style_i);
    int i;
    en_track_no++;
    seed = en_track_rand(en_seed_base, en_track_no);
    en_track_seed = seed;
    trng = seed;
    __builtin_memset(&pc, 0, sizeof pc);
    pc.idiom = s->idiom;
    pc.meter = 4;
    pc.epb = 8;
    plan();
    en_key = (uint8_t)pc.key0;
    pc.scale = 0;
    for (i = 0; i < 7; i++)
        pc.scale |= (uint16_t)(1u << ((en_key + MODE_ST[pc.mode][i]) % 12));
    en_mode = (uint8_t)pc.mode;
    en_idiom = (uint8_t)pc.idiom;
    en_meter = (uint8_t)pc.meter;
    en_verse = 0;
    pc.tbar = pc.meter * TPB;
    pc.drift = 0.0f;
    tempo_set();
    pc.mlo = pc.mode == M_AEO ? 64 : 65;         /* the voluntary's line: about G4 to C6, in the key */
    pc.mhi = pc.mlo + 17;
    pc.mprev = pc.mprev2 = (pc.mlo + pc.mhi) / 2;
    pc.centre = (float)pc.mprev;
    pc.nlh = 0;
    pc.ui = 0;
    stops_x = 0;
    cur_bar = 0;
    en_track_ms = 0;
    pstart = en_now_ms;
    en_phase = PH_INTRO;
    en_tracks_played++;
}

/* -------------------------------------------------------------- render --- */
static float bar_left;                           /* samples to the next bar */
static int gap_left, ring_left;                  /* the close's ringing, the quiet after: samples */
static float fade = 1.0f, fade_t = 1.0f, fade_rate;
static int skipping;

static void compose(void)
{
    int b = pc.bar;
    const unit_t *u;
    if (en_repeat_on && b >= pc.coda && b < pc.nbars) {   /* repeat: the body again, no close */
        b = pc.intro;
        pc.ui = pc.body0;
    }
    if (b >= pc.nbars) {
        en_phase = PH_END;
        ring_left = (int)(EN_SR * (2.5f + 3.0f * pf(P_ROOM)));
        pc.bar = b;
        return;
    }
    cur_bar = b;
    while (pc.ui + 1 < pc.nu && b >= pc.u[pc.ui + 1].b0)
        pc.ui++;
    while (pc.ui > 0 && b < pc.u[pc.ui].b0)
        pc.ui--;
    u = &pc.u[pc.ui];
    if (b % 8 == 0)                              /* the tempo wanders a little */
        pc.drift = pf(P_RUBATO) * 0.03f * (trand() * 2.0f - 1.0f);
    en_phase = (uint8_t)(b < pc.intro ? PH_INTRO : b < pc.coda ? PH_BODY : PH_END);
    key_for(u);
    bar_time(u, b - u->b0);
    if (b == u->b0) {
        uint8_t x = (u->fl & UF_CPL) ? (uint8_t)(1u << S_CPL) : 0u;
        en_verse = u->verse;
        if (x != stops_x)                        /* the organist draws (or puts back) a stop between verses */
            sched(E_STOPS, 0, 0, 0, x, 0, 0.0f);
    }
    switch (u->kind) {
    case U_STEPS: steps_bar(u, b - u->b0); break;
    case U_GOSPEL: gospel_bar(u, b - u->b0); break;
    case U_VOL: vol_bar(u, b - u->b0); break;
    case U_KEYNOTE:
        if (b == u->b0) {                        /* the keynote: a bare fifth and its octave, held */
            ch_t c = {0, T_5, 0};
            chord_at(0.0f, c);
            dyn_at(0.0f, 0.4f);
            note_at(0.0f, in_rng(en_key, 43), (float)(pc.tbar * u->nb) - 8.0f, R_BASS, 0);
            note_at(2.0f, in_rng((en_key + 7) % 12, 55), (float)(pc.tbar * u->nb) - 10.0f, R_INNER, 0);
            note_at(4.0f, in_rng(en_key, 60), (float)(pc.tbar * u->nb) - 12.0f, R_TUNE, 0);
        }
        break;
    default: break;                              /* a rest: the room rings */
    }
    bar_left += (float)at_tick((float)pc.tbar);
    pc.bar = b + 1;
}

static void quiet(void)
{
    int i;
    for (i = 0; i < NV; i++)
        ov[i].on = 0;
    for (i = 0; i < NEV; i++)
        evq[i].used = 0;
    ev_n = 0;
    wind.kamp = wind.namp = wind.wamp = 0.0f;
}
static void release_all(void)
{
    int i;
    for (i = 0; i < NV; i++)
        if (ov[i].on && !ov[i].player)
            key_up(&ov[i]);
}

static void play_on(int on)
{
    int i;
    if (on && !en_playing) {
        en_playing = 1;
    } else if (!on && en_playing) {              /* resting: nothing new; the keys let go */
        en_playing = 0;
        for (i = 0; i < NEV; i++)
            evq[i].used = 0;
        ev_n = 0;
        release_all();
        bar_left = 0.0f;
    }
}

static void drain(void)
{
    while (q_r != q_w) {
        uint32_t c = q[q_r % QN];
        int a = (int)(c >> 16 & 0xFFu), b = (int)(int16_t)(c & 0xFFFFu);
        uint32_t ub = c & 0xFFFFu;
        BARRIER();
        q_r++;
        switch (c >> 24) {
        case C_SET:
            if (a < P_NPARAMS) {
                const en_param_t *p = &PARAMS[a];
                par[a] = (int16_t)(b < p->lo ? p->lo : b > p->hi ? p->hi : b);
                if (a == P_TEMPO)
                    tempo_set();
            }
            break;
        case C_STYLE: style_i = a % EN_NSTYLES; break;
        case C_PLAY: play_on(a); break;
        case C_SKIP:
            if (en_phase != PH_GAP && !skipping) {
                skipping = 1;
                fade_t = 0.0f;
                fade_rate = 1.0f / (1.5f * EN_SR);
            }
            break;
        case C_REPEAT: en_repeat_on = (uint8_t)(a != 0); break;
        case C_TRACK_SEED_HI: en_seed_base = (en_seed_base & 0xFFFFu) | ub << 16; break;
        case C_TRACK_SEED_LO: en_seed_base = (en_seed_base & 0xFFFF0000u) | ub; break;
        case C_TRACK_NO:
            en_track_no = (uint32_t)a << 16 | ub;
            quiet();
            new_piece();
            bar_left = EN_SR * 0.5f;
            break;
        case C_NOTE:
            if (b > 0)
                key_on(a, -1, R_TUNE, 1);
            else
                key_off_player(a);
            break;
        case C_PANIC: quiet(); break;
        }
    }
}

void en_init(void)
{
    int i;
    float *p = rv_buf;
    for (i = 0; i <= SN; i++)
        SINT[i] = fm_sinf(FM_TWO_PI * (float)i / (float)SN);
    tables();
    for (i = 0; i < P_NPARAMS; i++)
        par[i] = PARAMS[i].def;
    for (i = 0; i < 4; i++) {
        rv_d[i] = p;
        p += RV_N[i];
        rv_p[i] = 0;
        rv_lp[i] = 0.0f;
    }
    for (i = 0; i < 3; i++) {
        ap_d[i] = p;
        p += AP_N[i];
        ap_p[i] = 0;
    }
    pd_d = p;
    pd_p = 0;
    rv_rt = -1.0f;
    for (i = 0; i < (int)(sizeof rv_buf / sizeof rv_buf[0]); i++)
        rv_buf[i] = 0.0f;
    quiet();
    role_g[R_BASS] = role_gt[R_BASS] = en_mix_gain(par[P_BASS]);
    role_g[R_INNER] = role_gt[R_INNER] = en_mix_gain(par[P_INNER]);
    role_g[R_TUNE] = role_gt[R_TUNE] = en_mix_gain(par[P_TUNE]);
    role_g[R_PLAYER] = role_gt[R_PLAYER] = 1.0f;
    air_g = air_gt = en_mix_gain(par[P_AIR]);
    last_stops = 0;
    hiss_on = 0.0f;
    hp_l = hp_r = lev = 0.0f;
    en_playing = 0;
    wind.res = 0.7f;
    wind.p = 1.0f;
    wind.swell = wind.swell_t = 0.6f;
    wind.sp = 0.0f;
    wind.srate = 0.8f;
    style_i = 0;
    skipping = 0;
    fade = fade_t = 1.0f;
    gap_left = ring_left = 0;
    en_track_no = 0;
    en_tracks_played = 0;
    en_notes_played = 0;
    stops_x = 0;
    new_piece();
    bar_left = EN_SR * 0.3f;
}

static float bufl[BLK], bufr[BLK], tl[BLK];
static float vu_acc_l, vu_acc_r;
static uint32_t vu_n;

/* the bellows, a block at a time: the reservoir drawn on by what sounds, refilled by the treadles; the pressure
 * follows the music's swell (by Bellows) and breathes with the strokes */
static void bellows(uint32_t n, float demand)
{
    float dt = (float)n / EN_SR, b = pf(P_BELLOWS), s0 = wind.sp, ph, push, target;
    wind.swell += (wind.swell_t - wind.swell) * fm_minf(dt / 1.2f, 1.0f);
    /* the player treads faster as the reservoir empties, and rests when it is full */
    target = 0.62f + 0.2f * wind.swell;
    wind.srate += ((0.45f + 1.4f * fm_clampf((target - wind.res) * 3.0f + demand * 0.5f, 0.0f, 1.0f)) - wind.srate) *
                  fm_minf(dt / 0.8f, 1.0f);
    if (en_playing || wind.res < 0.5f)
        wind.sp = wrap1(wind.sp + wind.srate * dt * 0.5f);
    ph = wind.sp;
    push = fm_fabsf(sn(ph));                     /* each stroke fills while the foot goes down */
    wind.res += (push * 0.55f * wind.srate - demand * 0.9f - 0.03f) * dt;
    wind.res = fm_clampf(wind.res, 0.05f, 1.0f);
    if (((int)((s0 + 0.75f) * 2.0f) & 1) != ((int)((ph + 0.75f) * 2.0f) & 1)) {
        wind.wamp += (0.006f + 0.006f * wind.srate) * (0.6f + 0.4f * frand());   /* the stroke's breath */
        knock(0.012f + 0.01f * b, 52.0f, 0.09f, 0.0f, 0.01f, 600.0f);   /* the treadle's bottom */
    }
    {
        float p = 1.0f - b * 0.42f * (1.0f - wind.swell);
        p *= 1.0f + b * 0.07f * (wind.res - 0.62f) + b * 0.03f * (push - 0.6f);
        wind.p += (p - wind.p) * fm_minf(dt / 0.12f, 1.0f);
    }
    en_wind = wind.p;
    en_reservoir = wind.res;
    en_treadle = sn(ph);
}

static void render_reeds(uint32_t n)
{
    int i, k;
    uint32_t j;
    float lv = 0.16f, demand = 0.0f, trem = pf(P_TREM) >= 0.05f ? pf(P_TREM) : 0.0f, wp = wind.p;
    float amp = wp * fm_sqrtf(wp), pitch;
    int voices = 0;
    /* the Vox Humana: a fan turning in front of the reeds */
    for (j = 0; j < n; j++) {
        tl[j] = sn(trem_ph);
        trem_ph = wrap1(trem_ph + 5.6f / EN_SR);
    }
    pitch = 1.0f + 0.0016f * trem * tl[0] - 0.0012f * (wp - 1.0f);   /* (a free reed sags a hair flat with more wind) */
    for (i = 0; i < 4; i++)
        role_g[i] += (role_gt[i] - role_g[i]) * 0.2f;
    for (i = 0; i < NV; i++) {
        ov_t *v = &ov[i];
        float env, ak, g, gl, gr, fc, lk, lp, lp2, td;
        if (!v->on)
            continue;
        voices++;
        for (j = 0; j < n; j++)
            vb[j] = 0.0f;
        for (k = 0; k < v->no; k++) {
            const float *t = v->tb[k];
            float ph = v->ph[k], inc = v->inc[k] * pitch, gk = v->g[k];
            for (j = 0; j < n; j++) {
                float x = ph * (float)TBL;
                int32_t ii = (int32_t)x;
                float f = x - (float)ii;
                vb[j] += (t[ii] + (t[ii + 1] - t[ii]) * f) * gk;
                ph += inc;
                if (ph >= 1.0f)
                    ph -= 1.0f;
            }
            v->ph[k] = ph;
        }
        /* the tone opens with the wind and as the reed speaks */
        fc = v->f0 * (1.4f + 9.0f * v->br * wp * wp * (0.35f + 0.65f * v->env)) * (1.0f + 0.25f * trem * v->trem * tl[0]);
        fc = fm_minf(fc, 15000.0f);
        lk = fm_minf(FM_TWO_PI * fc / EN_SR, 0.95f);
        env = v->env;
        ak = v->gate != 0 ? v->att_k : v->rel_k;
        g = v->gate != 0 ? 1.0f : 0.0f;
        v->mix = v->player ? 1.0f : role_g[v->role];
        td = trem * 0.3f * v->trem;
        gl = v->gl * lv * v->lvl * v->mix * amp;
        gr = v->gr * lv * v->lvl * v->mix * amp;
        lp = v->lp, lp2 = v->lp2;
        for (j = 0; j < n; j++) {
            float s;
            env += (g - env) * ak;
            lp += (vb[j] - lp) * lk;
            lp2 += (lp - lp2) * fm_minf(lk * 2.0f, 0.98f);
            s = lp2 * env * (1.0f + td * tl[j]);
            bufl[j] += s * gl;
            bufr[j] += s * gr;
        }
        v->lp = lp, v->lp2 = lp2;
        v->env = env;
        demand += env * (float)v->no * 0.06f;
        if (v->gate > 0) {
            v->gate -= (int32_t)n;
            if (v->gate <= 0) {
                v->gate = 1;
                key_up(v);
            }
        }
        if (v->gate == 0 && env < 2e-4f) {
            v->on = 0;
        }
    }
    en_voices = (uint8_t)voices;
    bellows(n, demand);
}

/* the wind's own sounds: the air in the reeds, the treadles' breath, the knocks; Age a little more wheeze */
static void render_air(uint32_t n)
{
    uint32_t j;
    float ag = air_g, hiss = (0.0012f + 0.0018f * pf(P_AGE)) * wind.p * (0.4f + 0.12f * (float)en_voices) * ag;
    float ka = ag * 0.9f, wa = onepole(500.0f), wb = onepole(140.0f);
    air_g += (air_gt - air_g) * 0.2f;
    hiss_on += ((en_playing || en_voices ? 1.0f : 0.0f) - hiss_on) * fm_minf((float)n / (1.5f * EN_SR), 1.0f);
    hiss *= hiss_on;                             /* resting: the wind dies away */
    for (j = 0; j < n; j++) {
        float nz = noise(), k = 0.0f, w;
        hiss_lp += (nz - hiss_lp) * 0.35f;
        hiss_hp += (hiss_lp - hiss_hp) * 0.08f;
        w = (hiss_lp - hiss_hp) * hiss;
        if (wind.wamp > 1e-5f) {                 /* a stroke's breath: a soft band of noise */
            wind.wlp += (nz * wind.wamp - wind.wlp) * wa;
            wind.wbp += (wind.wlp - wind.wbp) * wb;
            w += (wind.wlp - wind.wbp) * 1.6f * ag;
            wind.wamp *= 0.99985f;
        }
        if (wind.kamp > 1e-6f || wind.namp > 1e-6f) {
            k = sn(wind.kph) * wind.kamp;
            wind.kph = wrap1(wind.kph + wind.kinc);
            wind.kamp *= wind.kdec;
            wind.nlp += (noise() * wind.namp - wind.nlp) * wind.na;
            wind.namp *= wind.ndec;
            k += wind.nlp;
        }
        bufl[j] += w + k * ka * 0.9f;
        bufr[j] += w * 0.92f + k * ka;
    }
}

static void render_room(uint32_t n)
{
    uint32_t j;
    float room = pf(P_ROOM), rt = 1.6f + 3.2f * room, send = 0.35f + 0.25f * room;
    float wet = (0.28f + 0.5f * room) * air_g, damp = 0.32f, pd = 300.0f + 600.0f * room;
    int i, pdn = (int)pd;
    if (fm_fabsf(rt - rv_rt) > 0.01f) {          /* each line's loss for this reverberation time */
        for (i = 0; i < 4; i++)
            rv_g[i] = fm_exp2f(-3.0f * 3.321928f * (float)RV_N[i] / (rt * EN_SR));
        rv_rt = rt;
    }
    for (j = 0; j < n; j++) {
        float in, x[4], sum, yl, yr;
        int r = pd_p - pdn;
        pd_d[pd_p] = (bufl[j] + bufr[j]) * 0.5f * send;
        if (r < 0)
            r += PD_N;
        in = pd_d[r];
        if (++pd_p >= PD_N)
            pd_p = 0;
        for (i = 0; i < 3; i++) {
            float *d = ap_d[i], v = d[ap_p[i]], w = in + 0.6f * v;
            d[ap_p[i]] = w;
            in = v - 0.6f * w;
            if (++ap_p[i] >= AP_N[i])
                ap_p[i] = 0;
        }
        for (i = 0; i < 4; i++)
            x[i] = rv_d[i][rv_p[i]];
        sum = (x[0] + x[1] + x[2] + x[3]) * 0.5f;
        for (i = 0; i < 4; i++) {
            float y = (x[i] - sum) * rv_g[i];
            rv_lp[i] += (y - rv_lp[i]) * (1.0f - damp);
            rv_d[i][rv_p[i]] = rv_lp[i] + in * (i & 1 ? 0.5f : -0.5f);
            if (++rv_p[i] >= RV_N[i])
                rv_p[i] = 0;
        }
        yl = x[0] + x[2] * 0.6f;
        yr = x[1] + x[3] * 0.6f;
        bufl[j] += yl * wet;
        bufr[j] += yr * wet;
    }
}

static void render_bus(int32_t *out, uint32_t n, float gain)
{
    uint32_t j;
    float hp_a = onepole(28.0f), lv_rel = tau(0.6f), lv_att = 1.0f - tau(0.004f);
    for (j = 0; j < n; j++) {
        float l = bufl[j] * fade, r = bufr[j] * fade, x, vol;
        fade = fade < fade_t ? fm_minf(fade + fade_rate, fade_t) : fm_maxf(fade - fade_rate, fade_t);
        hp_l += (l - hp_l) * hp_a;
        hp_r += (r - hp_r) * hp_a;
        l -= hp_l;
        r -= hp_r;
        vu_acc_l += l * l;
        vu_acc_r += r * r;
        x = fm_maxf(fm_fabsf(l), fm_fabsf(r)) * gain;   /* the leveller: above -6 dB only */
        lev = x > lev ? lev + (x - lev) * lv_att : lev * lv_rel;
        vol = lev > 0.5f ? 0.5f / lev : 1.0f;
        l *= gain * vol;
        r *= gain * vol;
        out[2 * j] = (int32_t)(fm_tanhf(l) * 8300000.0f);
        out[2 * j + 1] = (int32_t)(fm_tanhf(r) * 8300000.0f);
    }
}

static void fire(ev_t *e)
{
    switch (e->type) {
    case E_KEY: key_on(e->note, e->gate, e->root, 0); break;
    case E_CHORD:
        en_chord_pcs = e->pcs;
        en_chord_root = e->root;
        break;
    case E_DYN: wind.swell_t = e->val; break;
    case E_STOPS:
        if ((uint8_t)e->pcs != stops_x) {
            stops_x = (uint8_t)e->pcs;
            knock(0.05f, 210.0f, 0.03f, 0.03f, 0.012f, 1800.0f);   /* a draw knob pulled: a wooden thock */
        }
        break;
    default: break;
    }
}

static void clock_ms(uint32_t k)
{
    ms_rem += k * 1000u;
    en_now_ms += ms_rem / 44100u;
    ms_rem %= 44100u;
}

void en_render(int32_t *out, uint32_t n, uint32_t gain_q12)
{
    static const float IG[ID_N] = {1.0f, 1.0f, 1.0f, 1.05f, 1.15f};
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 1.45f * IG[(unsigned)pc.idiom < ID_N ? pc.idiom : 0];
    drain();
    {                                            /* the mix's levels; a stop drawn by hand: its thock */
        static const uint8_t RP[3] = {P_BASS, P_INNER, P_TUNE};
        int i;
        uint8_t s;
        for (i = 0; i < 3; i++)
            role_gt[i] = en_mix_gain(par[RP[i]]);
        role_gt[R_PLAYER] = 1.0f;
        air_gt = en_mix_gain(par[P_AIR]);
        s = stops_now();
        if (s != last_stops && last_stops)
            knock(0.04f, 230.0f, 0.03f, 0.025f, 0.012f, 1900.0f);
        last_stops = s;
        en_stops = s;
    }
    while (n) {
        uint32_t k = n > BLK ? BLK : n, j;
        int i, seq = 0;
        if (en_playing) {
            if (en_phase == PH_GAP) {
                if (gap_left <= 0) {
                    fade = fade_t = 1.0f;
                    new_piece();
                    bar_left = EN_SR * 0.2f;
                } else if ((int)k > gap_left) {
                    k = (uint32_t)gap_left;
                }
            } else if (skipping && fade < 0.002f) {   /* skipped: faded out, a short quiet */
                quiet();
                skipping = 0;
                en_phase = PH_GAP;
                gap_left = (int)(EN_SR * 1.2f);
            } else if (en_phase == PH_END && ring_left > 0 && pc.bar >= pc.nbars) {
                if (ring_left <= (int)k) {       /* the last chord has rung: the quiet */
                    release_all();
                    ring_left = 0;
                    en_phase = PH_GAP;
                    gap_left = (int)(EN_SR * 3.0f);
                } else {
                    ring_left -= (int)k;
                }
            } else {
                if (bar_left <= 0.0f)
                    compose();
                if (en_phase != PH_GAP && !(en_phase == PH_END && ring_left > 0)) {
                    seq = 1;
                    if ((float)k > bar_left)
                        k = (uint32_t)bar_left + 1u;
                }
            }
        }
        for (i = 0; i < NEV; i++)                /* events due now fire; the chunk ends at the next one */
            if (evq[i].used) {
                if (evq[i].wait <= 0) {
                    fire(&evq[i]);
                    evq[i].used = 0;
                    ev_n--;
                } else if ((uint32_t)evq[i].wait < k) {
                    k = (uint32_t)evq[i].wait;
                }
            }
        if (k > n)
            k = n;
        if (k == 0)
            k = 1;
        for (i = 0; i < NEV; i++)
            if (evq[i].used)
                evq[i].wait -= (int32_t)k;
        if (seq)
            bar_left -= (float)k;
        if (en_playing && en_phase == PH_GAP)
            gap_left -= (int)k;
        clock_ms(k);
        if (en_playing && en_phase != PH_GAP)    /* the piece's time: held while resting */
            en_track_ms = en_now_ms - pstart;
        else
            pstart = en_now_ms - en_track_ms;
        for (j = 0; j < k; j++)
            bufl[j] = bufr[j] = 0.0f;
        render_reeds(k);
        render_air(k);
        render_room(k);
        render_bus(out, k, gain);
        if (++vu_n >= 16u) {
            float l = fm_sqrtf(vu_acc_l / (float)(k * 16u)), r = fm_sqrtf(vu_acc_r / (float)(k * 16u));
            en_vu_l = en_vu_l + (fm_minf(l * 4.0f, 1.2f) - en_vu_l) * 0.45f;
            en_vu_r = en_vu_r + (fm_minf(r * 4.0f, 1.2f) - en_vu_r) * 0.45f;
            vu_acc_l = vu_acc_r = 0.0f;
            vu_n = 0;
        }
        out += 2 * k;
        n -= k;
    }
}

#ifdef EN_HOST
/* every phrase of every tune (hymns, shape-note tunes, amens), parsed as the player reads it, for the tests */
static const char *dbg_list(int i, int *n, int *kind, int *meter)
{
    int k, c = 0;
    for (k = 0; k < NHYMN * 4; k++)
        if (HYMNS[k / 4].ph[k % 4] && c++ == i)
            return *kind = 0, *meter = HYMNS[k / 4].meter, HYMNS[k / 4].ph[k % 4];
    for (k = 0; k < NSHAPE * 4; k++)
        if (SHAPES[k / 4].ph[k % 4] && c++ == i)
            return *kind = 1, *meter = SHAPES[k / 4].meter, SHAPES[k / 4].ph[k % 4];
    for (k = 0; k < NAMAJ; k++)
        if (c++ == i)
            return *kind = 2, *meter = 4, AMEN_MAJ[k];
    for (k = 0; k < NAMIN; k++)
        if (c++ == i)
            return *kind = 2, *meter = 4, AMEN_MIN[k];
    *n = c;
    return 0;
}
int en_dbg_phrases(void)
{
    int n = 0, k, m;
    dbg_list(1 << 20, &n, &k, &m);
    return n;
}
int en_dbg_phrase(int i, int *kind, int *meter, int *eighths, int *outer_par)
{
    static hst_t t[NST];
    int n = 0, c, k, e = 0, par = 0, ps = -1, pb = -1;
    const char *p = dbg_list(i, &n, kind, meter);
    if (!p)
        return -1;
    c = parse_steps(p, t, NST);
    if (c <= 0)
        return -2;
    for (k = 0; k < c; k++) {
        e += t[k].d;
        if (t[k].s > 100 || t[k].b > 100 || (t[k].pass != 2 && t[k].s < 40) || (t[k].pass != 1 && t[k].b < 24))
            return -3;
        if (!t[k].pass) {
            if (ps >= 0) {
                int a = (t[k].s - t[k].b) % 12, q = (ps - pb) % 12, ms = t[k].s - ps, mb = t[k].b - pb;
                if (a == q && (a == 0 || a == 7) && ms && mb && (ms > 0) == (mb > 0))
                    par++;
            }
            ps = t[k].s, pb = t[k].b;
        }
    }
    *eighths = e;
    *outer_par = par;
    return c;
}
#endif
