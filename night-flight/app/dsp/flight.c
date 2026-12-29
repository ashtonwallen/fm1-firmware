/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * NIGHT FLIGHT: ashtonwallen, 2026 */
/* The instrument (flight.h). One compilation unit, -O2. The command queue and the render's shape are AMB-1's (by way
 * of FELT PIANO and KANKYO). */
#include "flight.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")
#define NA(a) (int)(sizeof a / sizeof a[0])

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Speed", 40, 90, 58},    {"Towns", 0, 100, 50},   {"Tone", 0, 100, 45},   {"Space", 0, 100, 55},
    {"Echo", 0, 100, 35},     {"Chorus", 0, 100, 45},  {"Glass", 0, 100, 45},  {"Swell", 0, 100, 45},
    {"Width", 0, 100, 60},    {"Length", 0, 4, 1},     {"Keys", 0, I_N - 1, 0},
    {"Pad", MIX_OFF, 6, 0},   {"Lights", MIX_OFF, 6, 0}, {"Bass", MIX_OFF, 6, 0}, {"Cabin", MIX_OFF, 6, 0},
};
const en_param_t *en_param_info(int i) { return (i >= 0 && i < P_NPARAMS) ? &PARAMS[i] : &PARAMS[0]; }
static const uint8_t LEN_MIN[5] = {8, 14, 20, 30, 45};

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

static const char *const INST_NAME[I_N] = {"E.Piano", "Glass", "Lead", "Chime"};
const char *en_inst_name(int i) { return INST_NAME[(unsigned)i < I_N ? i : 0]; }

void en_param_text(int i, int v, char *buf)
{
    if (i == P_LENGTH)
        put_s(put_u(buf, LEN_MIN[v < 0 ? 0 : v > 4 ? 4 : v]), " min");
    else if (i == P_KEYS)
        put_s(buf, en_inst_name(v));
    else if (i >= P_PAD && i <= P_CABIN) {
        if (v <= MIX_OFF)
            put_s(buf, "Off");
        else if (v > 0)
            put_s(put_u(put_s(buf, "+"), (uint32_t)v), " dB");
        else if (v == 0)
            put_s(buf, "0 dB");
        else
            put_s(put_u(put_s(buf, "-"), (uint32_t)-v), " dB");
    } else
        put_u(buf, (uint32_t)(v < 0 ? 0 : v));
}
float en_mix_gain(int v) { return v <= MIX_OFF ? 0.0f : fm_db2lin((float)v); }

/* -------------------------------------------------------------- names --- */
enum { M_ION, M_LYD, M_AEO, M_MIX, M_DOR, M_NM };
static const char *const MODE_NAME[M_NM] = {"major", "Lydian", "minor", "Mixolydian", "Dorian"};
const char *en_mode_name(int m) { return MODE_NAME[(unsigned)m < M_NM ? m : 0]; }
static const char *const MANNER_NAME[MN_N] = {"Towns", "Grid", "Song", "Drift"};
const char *en_manner_name(int m) { return MANNER_NAME[(unsigned)m < MN_N ? m : 0]; }
static const char *const LEG_NAME[LG_N] = {"Climb", "Cloud", "City", "Ocean", "Peaks", "Dawn"};
const char *en_leg_name(int l) { return LEG_NAME[(unsigned)l < LG_N ? l : 0]; }

/* ---------------------------------------------------- harmonic fields --- */
/* a leg's harmony: a few chords and one pentatonic that sits on all of them (no note of it a semitone above a chord's
 * note unless it is one: the tests check). Chords: root and bass (semitones above the tonic), their notes (root first,
 * then third, fifth, seventh, ninth). rel: the field's tonic above the major pentatonic that its notes are, so legs
 * in different modes can share their notes. The first chord is home */
typedef struct {
    int8_t root, bass;
    uint8_t n;
    int8_t pc[6];
} chd_t;
typedef struct {
    uint8_t mode, rel, n;
    chd_t ch[4];
    int8_t pent[5];
} fld_t;
enum { F_DRIFT, F_CIRC, F_RISE, F_LYD, F_MIX, F_DARK, F_LINE, F_DOR, F_STILL, F_STILLM, F_PEDAL, NFIELD };
#define FB(f) (1u << (f))
static const fld_t FIELDS[NFIELD] = {
    /* Imaj9, IVmaj9 */
    {M_ION, 0, 2, {{0, 0, 5, {0, 4, 7, 11, 14}}, {5, 5, 5, {5, 9, 12, 16, 19}}}, {0, 2, 4, 7, 9}},
    /* Imaj9, vi9, IVmaj9, V suspended */
    {M_ION, 0, 4, {{0, 0, 5, {0, 4, 7, 11, 14}}, {9, 9, 5, {9, 12, 16, 19, 23}}, {5, 5, 5, {5, 9, 12, 16, 19}},
                   {7, 7, 4, {7, 12, 14, 21}}}, {0, 2, 4, 7, 9}},
    /* a bass that climbs: Iadd9, I over its third, IVmaj9, V suspended */
    {M_ION, 0, 4, {{0, 0, 4, {0, 4, 7, 14}}, {0, 4, 4, {0, 4, 7, 14}}, {5, 5, 5, {5, 9, 12, 16, 19}},
                   {7, 7, 4, {7, 12, 14, 21}}}, {0, 2, 4, 7, 9}},
    /* Lydian: Imaj9, II over the tonic */
    {M_LYD, 10, 2, {{0, 0, 5, {0, 4, 7, 11, 14}}, {2, 0, 4, {2, 6, 9, 12}}}, {2, 4, 6, 9, 11}},
    /* Iadd9, bVIIadd9 */
    {M_MIX, 0, 2, {{0, 0, 4, {0, 4, 7, 14}}, {10, 10, 4, {10, 14, 17, 24}}}, {0, 2, 4, 7, 9}},
    /* im9, bVImaj9, bIIImaj9, bVII suspended */
    {M_AEO, 9, 4, {{0, 0, 5, {0, 3, 7, 10, 14}}, {8, 8, 5, {8, 12, 15, 19, 22}}, {3, 3, 5, {3, 7, 10, 14, 17}},
                   {10, 10, 4, {10, 15, 17, 24}}}, {0, 3, 5, 7, 10}},
    /* a falling bass: im9, im7 over its seventh, bVImaj9, ivm9 */
    {M_AEO, 9, 4, {{0, 0, 5, {0, 3, 7, 10, 14}}, {0, 10, 4, {0, 3, 7, 10}}, {8, 8, 5, {8, 12, 15, 19, 22}},
                   {5, 5, 5, {5, 8, 12, 15, 19}}}, {0, 3, 5, 7, 10}},
    /* Dorian: im9, IV9 */
    {M_DOR, 2, 2, {{0, 0, 5, {0, 3, 7, 10, 14}}, {5, 5, 5, {5, 9, 12, 15, 19}}}, {0, 2, 3, 7, 9}},
    /* Imaj9, held */
    {M_ION, 0, 1, {{0, 0, 5, {0, 4, 7, 11, 14}}}, {0, 2, 4, 7, 9}},
    /* im11, held */
    {M_AEO, 9, 1, {{0, 0, 6, {0, 3, 7, 10, 14, 17}}}, {0, 3, 5, 7, 10}},
    /* over a tonic that stays: Imaj9, IVadd9, iim7 */
    {M_ION, 0, 3, {{0, 0, 5, {0, 4, 7, 11, 14}}, {5, 0, 4, {5, 9, 12, 19}}, {2, 0, 4, {2, 5, 9, 12}}},
     {0, 2, 4, 7, 9}},
};

/* ------------------------------------------------------------ presets --- */
/* the user's nine (Speed Towns Tone Space, Echo Chorus Glass Swell, Width) and the preset's own: its manner, its
 * route (U climb, K cloud, C city, O ocean, R peaks, D dawn), the harmonic fields for the high legs (climb, cloud),
 * the cities, the open ones (ocean, peaks) and the dawn; who plays the theme and who replies; the pad (0 soft saw,
 * 1 pulse, 2 hollow); the register (0 middle, 1 high, 2 low); the cities' bass pattern; whether the lead flies; a
 * trim in dB */
typedef struct {
    const char *name;
    int8_t v[P_NSTYLE];
    uint8_t manner;
    const char *route;
    uint16_t fh, fc, fo, fd;
    uint8_t ia, ib, pad, reg, bp, lead;
    float trim;
} style_t;
static const style_t STYLES[EN_NSTYLES] = {
    /*                    Spd Twn Ton Spc  Ech Cho Gls Swl  Wid */
    {"Seat 23A",        {58, 50, 45, 55, 35, 45, 45, 45, 60}, MN_TOWNS, "UKCOCD", FB(F_DRIFT) | FB(F_PEDAL),
     FB(F_CIRC) | FB(F_DARK), FB(F_LYD) | FB(F_STILL), FB(F_RISE), I_EP, I_GLASS, 0, 0, 1, 1, 0.0f},
    {"Sodium Grid",     {74, 55, 50, 40, 40, 40, 35, 35, 70}, MN_GRID, "UCKCRCD", FB(F_DOR) | FB(F_STILLM),
     FB(F_DOR) | FB(F_DARK), FB(F_STILLM), FB(F_LINE) | FB(F_DOR), I_EP, I_GLASS, 1, 0, 2, 0, 0.0f},
    {"Great Circle",    {50, 40, 45, 80, 50, 60, 40, 65, 80}, MN_DRIFT, "KOROD", FB(F_LYD) | FB(F_PEDAL),
     FB(F_LYD), FB(F_LYD) | FB(F_STILL) | FB(F_DRIFT), FB(F_PEDAL), I_EP, I_GLASS, 0, 0, 0, 1, 1.2f},
    {"Muted Headset",   {60, 50, 40, 55, 45, 35, 25, 45, 55}, MN_SONG, "UKCOCD", FB(F_STILLM) | FB(F_LINE),
     FB(F_LINE) | FB(F_DARK), FB(F_DOR) | FB(F_STILLM), FB(F_DARK), I_EP, I_EP, 0, 0, 3, 1, 0.0f},
    {"Reading Lamp",    {52, 45, 30, 30, 20, 25, 20, 30, 45}, MN_TOWNS, "KCKCD", FB(F_LINE) | FB(F_DOR),
     FB(F_LINE) | FB(F_DARK), FB(F_STILLM), FB(F_CIRC), I_EP, I_EP, 2, 2, 1, 0, 0.0f},
    {"Step Climb",      {66, 55, 60, 55, 50, 50, 55, 60, 70}, MN_GRID, "UCKCOD", FB(F_RISE) | FB(F_PEDAL),
     FB(F_MIX) | FB(F_RISE), FB(F_LYD), FB(F_MIX) | FB(F_RISE), I_GLASS, I_EP, 0, 0, 2, 1, 0.0f},
    {"Polar Route",     {46, 35, 35, 90, 45, 30, 80, 50, 85}, MN_DRIFT, "RORKR", FB(F_STILLM) | FB(F_DOR),
     FB(F_DOR), FB(F_STILLM) | FB(F_DOR) | FB(F_DARK), FB(F_STILLM), I_GLASS, I_EP, 2, 0, 0, 0, 0.8f},
    {"Ring Road",       {84, 65, 55, 40, 45, 45, 50, 35, 75}, MN_GRID, "CKCRCD", FB(F_DRIFT) | FB(F_MIX),
     FB(F_CIRC) | FB(F_MIX), FB(F_STILL) | FB(F_LYD), FB(F_CIRC), I_EP, I_GLASS, 1, 1, 2, 0, 0.0f},
    {"Ferry Lights",    {54, 40, 45, 70, 55, 50, 50, 60, 75}, MN_TOWNS, "COROCO", FB(F_PEDAL),
     FB(F_DRIFT) | FB(F_CIRC), FB(F_PEDAL) | FB(F_LYD) | FB(F_DRIFT), FB(F_RISE), I_GLASS, I_EP, 1, 0, 0, 1, 1.0f},
    {"Half a Blanket",  {50, 45, 35, 50, 30, 40, 30, 45, 50}, MN_SONG, "KCKOCD", FB(F_DRIFT) | FB(F_CIRC),
     FB(F_CIRC), FB(F_PEDAL) | FB(F_STILL), FB(F_RISE) | FB(F_CIRC), I_EP, I_EP, 0, 2, 3, 1, 0.0f},
    {"Stratus Deck",    {44, 30, 40, 85, 35, 75, 30, 80, 85}, MN_DRIFT, "UKOKD", FB(F_DRIFT) | FB(F_PEDAL),
     FB(F_DRIFT), FB(F_CIRC) | FB(F_LYD), FB(F_RISE), I_EP, I_EP, 0, 2, 0, 1, 1.0f},
    {"Ginger Ale",      {70, 60, 60, 40, 35, 40, 70, 35, 65}, MN_TOWNS, "UCKCOCD", FB(F_LYD) | FB(F_MIX),
     FB(F_CIRC) | FB(F_LYD) | FB(F_MIX), FB(F_LYD) | FB(F_DRIFT), FB(F_CIRC), I_EP, I_GLASS, 1, 1, 1, 0, 0.0f},
    {"Window Shade Up", {56, 55, 55, 60, 40, 50, 45, 60, 65}, MN_SONG, "ODCKD", FB(F_PEDAL),
     FB(F_CIRC) | FB(F_RISE), FB(F_PEDAL) | FB(F_STILL), FB(F_RISE), I_EP, I_GLASS, 0, 0, 3, 1, 0.0f},
};
static const style_t *sty(int i) { return &STYLES[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return sty(i)->name; }
int en_style_manner(int i) { return sty(i)->manner; }
void en_style_recipe(int i, int16_t *par)
{
    int k;
    for (k = 0; k < P_NSTYLE; k++)
        par[k] = sty(i)->v[k];
}

/* ---------------------------------------------------- written material --- */
/* a phrase: notes as pentatonic steps (5 an octave), onsets and lengths in sixteenths. The last note moves to the
 * nearest one in the chord under it */
typedef struct {
    uint8_t n;
    int8_t d[6];
    uint8_t at[6], len[6];
} mot_t;
/* a theme: its phrase (A), another ending for it (the last two notes), the answer that reaches higher (B), a two-note
 * reply */
typedef struct {
    mot_t a;
    int8_t a2[2];
    mot_t b;
    int8_t r[2];
} theme_t;
static const theme_t THEMES[] = {
    {{4, {3, 2, 1, 2}, {0, 6, 8, 16}, {6, 2, 8, 16}}, {1, 0}, {4, {4, 5, 3, 2}, {0, 6, 12, 20}, {6, 6, 8, 14}}, {5, 3}},
    {{3, {2, 3, 5}, {0, 4, 12}, {4, 8, 20}}, {3, 4}, {4, {6, 5, 3, 4}, {0, 6, 12, 20}, {6, 6, 8, 14}}, {7, 5}},
    {{4, {0, 2, 3, 2}, {0, 4, 8, 20}, {4, 4, 12, 12}}, {3, 4}, {4, {5, 4, 3, 1}, {0, 8, 12, 20}, {8, 4, 8, 14}},
     {4, 3}},
    {{3, {5, 4, 3}, {0, 8, 12}, {8, 4, 20}}, {4, 2}, {4, {6, 7, 5, 4}, {0, 4, 12, 20}, {4, 8, 8, 14}}, {3, 5}},
    {{5, {1, 2, 3, 1, 0}, {0, 4, 8, 16, 22}, {4, 4, 8, 6, 12}}, {2, 3}, {4, {5, 6, 5, 3}, {0, 8, 14, 20},
     {8, 6, 6, 14}}, {5, 7}},
    {{4, {4, 3, 1, 2}, {0, 6, 12, 16}, {6, 6, 4, 16}}, {1, 0}, {4, {4, 5, 7, 6}, {0, 6, 12, 20}, {6, 6, 8, 14}},
     {4, 2}},
    {{3, {2, 1, 3}, {0, 10, 16}, {10, 6, 16}}, {1, 0}, {3, {4, 3, 5}, {0, 10, 16}, {10, 6, 18}}, {5, 6}},
    {{4, {3, 5, 4, 3}, {0, 8, 14, 16}, {8, 6, 2, 16}}, {4, 2}, {4, {7, 6, 5, 3}, {0, 8, 14, 16}, {8, 6, 2, 18}},
     {2, 3}},
    {{3, {0, 1, 3}, {4, 8, 16}, {4, 8, 16}}, {1, 2}, {4, {5, 4, 3, 2}, {0, 8, 16, 24}, {8, 8, 8, 12}}, {3, 1}},
    {{5, {5, 3, 4, 2, 3}, {0, 4, 12, 16, 24}, {4, 8, 4, 8, 10}}, {2, 0}, {4, {6, 5, 6, 7}, {0, 6, 12, 18},
     {6, 6, 6, 16}}, {5, 3}},
    {{3, {2, 4, 3}, {0, 6, 16}, {6, 10, 16}}, {4, 5}, {4, {7, 5, 4, 3}, {0, 6, 12, 20}, {6, 6, 8, 14}}, {4, 3}},
    {{4, {3, 3, 2, 0}, {0, 6, 12, 20}, {5, 6, 8, 14}}, {2, 3}, {4, {5, 5, 4, 2}, {0, 6, 12, 20}, {5, 6, 8, 14}},
     {3, 2}},
};
/* the lead's long lines: four bars */
static const mot_t LONG[] = {
    {4, {5, 4, 3, 2}, {0, 12, 24, 32}, {12, 12, 8, 24}},  {4, {2, 3, 4, 3}, {0, 16, 28, 36}, {16, 12, 8, 22}},
    {3, {7, 6, 5}, {0, 14, 28}, {14, 14, 28}},            {4, {3, 5, 6, 5}, {8, 20, 28, 40}, {12, 8, 12, 18}},
    {2, {4, 3}, {0, 20}, {20, 32}},                       {5, {0, 2, 3, 4, 3}, {0, 8, 16, 28, 36}, {8, 8, 12, 8, 20}},
};
/* a coast road's lights, one after another, slowing */
static const mot_t COAST[] = {
    {6, {7, 6, 5, 4, 3, 2}, {0, 6, 12, 20, 28, 40}, {12, 12, 14, 16, 20, 20}},
    {6, {2, 3, 4, 5, 6, 7}, {0, 6, 12, 20, 28, 40}, {12, 12, 14, 16, 20, 20}},
    {6, {5, 7, 6, 4, 5, 3}, {0, 8, 14, 22, 30, 42}, {12, 12, 14, 16, 20, 18}},
    {5, {8, 7, 5, 6, 4}, {0, 8, 16, 26, 38}, {14, 14, 16, 18, 22}},
};
/* no pulse: short figures with room round them */
static const mot_t FIGS[] = {
    {3, {2, 3, 5}, {0, 9, 20}, {24, 24, 30}},  {2, {4, 3}, {0, 11}, {24, 34}},
    {4, {5, 4, 2, 3}, {0, 7, 16, 30}, {20, 20, 24, 28}}, {3, {6, 5, 3}, {0, 10, 24}, {24, 24, 30}},
    {3, {3, 4, 7}, {0, 8, 19}, {20, 24, 32}},  {2, {5, 7}, {0, 13}, {26, 34}},
    {4, {0, 2, 3, 4}, {0, 6, 13, 26}, {20, 20, 24, 30}}, {2, {3, 2}, {0, 10}, {24, 34}},
};
/* the grids: two bars of eighths, as notes of the voicing (0..3, then an octave up); 9 a rest */
static const uint8_t GRIDS[][16] = {
    {0, 2, 1, 3, 9, 2, 1, 9, 0, 2, 3, 4, 9, 3, 2, 9}, {0, 9, 1, 2, 9, 3, 9, 2, 0, 9, 1, 2, 4, 9, 3, 9},
    {3, 9, 2, 9, 1, 9, 2, 9, 3, 9, 4, 9, 2, 9, 1, 9}, {0, 9, 9, 2, 9, 9, 3, 9, 1, 9, 9, 3, 9, 9, 4, 9},
    {0, 1, 2, 9, 3, 2, 9, 1, 0, 1, 2, 9, 4, 3, 9, 2},
};
/* the cities' bass: two bars; 0 the bass, 1 the fifth or the octave; onsets and lengths in sixteenths */
typedef struct {
    uint8_t n, w[4], at[4], len[4], v[4];
} bas_t;
static const bas_t BASSES[4] = {
    {1, {0}, {0}, {31}, {100}},
    {2, {0, 1}, {0, 24}, {22, 7}, {100, 78}},
    {4, {0, 0, 0, 1}, {0, 10, 16, 26}, {9, 5, 9, 5}, {100, 66, 92, 70}},
    {3, {0, 1, 0}, {0, 16, 28}, {15, 11, 4}, {100, 84, 66}},
};

/* what lies below, a letter a block (four bars):
 *   . nothing      h hamlet (the theme's first two notes)   v a lone light or two (colour tones)
 *   t town (the theme, a reply)    u town (the answer, a reply)   s a coast road   l the lead's long line
 *   A a B C a city's sixteen bars (theme, its other ending, the answer, the close)
 *   L M the lead sings the theme, the answer    g G a grid, a grid with the theme over it
 *   c a chord rolled, a light after it    Z the arrival
 * A leg is made of these units; each list ends with 0 */
static const char *const U_CLIMB[] = {".h.t", "h..t", "..hu", 0}, *const U_CLOUD[] = {".v.l", "..h.", ".v.s", ".t..", 0},
                  *const U_CITY[] = {"AaBC", "tu.h", "AaBC", 0}, *const U_OCEAN[] = {"..v.", ".l..", ".s..", "..h.", 0},
                  *const U_PEAKS[] = {".h..", "..u.", ".v..", 0}, *const U_DAWN[] = {"LMC.", "t.AC", ".LaC", 0};
static const char *const G_CLIMB[] = {".gg.", ".ggh", 0}, *const G_CITY[] = {"gGgG", "gGGg", "gAaC", 0},
                  *const G_DAWN[] = {"gGaC", ".tgC", 0};
static const char *const S_CLIMB[] = {".h.l", "c..t", 0}, *const S_CITY[] = {"LaMC", "LaMC", ".tc.", 0},
                  *const S_CLOUD[] = {".l..", "..h.", ".c.v", 0}, *const S_DAWN[] = {"LMLC", ".LaC", 0};
static const char *const D_HIGH[] = {"f.v.", ".f..", "..l.", "f..v", 0}, *const D_CITY[] = {"f.fv", "ff.v", 0},
                  *const D_OPEN[] = {".f..", "..v.", ".l..", "f..s", 0}, *const D_DAWN[] = {"f.fl", ".ff.", 0};
static const char *const *const UNITS[MN_N][LG_N] = {
    {U_CLIMB, U_CLOUD, U_CITY, U_OCEAN, U_PEAKS, U_DAWN},
    {G_CLIMB, U_CLOUD, G_CITY, U_OCEAN, U_PEAKS, G_DAWN},
    {S_CLIMB, S_CLOUD, S_CITY, U_OCEAN, U_PEAKS, S_DAWN},
    {D_HIGH, D_HIGH, D_CITY, D_OPEN, D_OPEN, D_DAWN},
};
/* how a flight opens: its first two blocks */
static const char *const OPENS[MN_N][6] = {
    {"t.", "hu", "l.", "s.", "ct", "u."},
    {"gG", "tg", "Gg", "cg", "hg", "sg"},
    {"L.", "cl", "t.", "l.", "hL", "cL"},
    {"f.", "l.", "s.", "cf", "v.", "ff"},
};

/* -------------------------------------------------------------- titles --- */
static const char *const T_ADJ[] = {"quiet", "sleeping", "small", "distant", "unlit", "wide", "flat", "scattered",
                                    "unnamed", "northern", "southern", "inland", "low", "far", "silver", "amber",
                                    "narrow", "empty", "gentle", "western"};
static const char *const T_NOUN[] = {"towns", "counties", "rivers", "suburbs", "islands", "valleys", "roads", "harbours",
                                     "plains", "junctions", "reservoirs", "airfields", "bridges", "villages",
                                     "foothills", "orchards", "canals", "causeways", "provinces", "straits"};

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
void en_title(uint32_t seed, char *b)
{
    static const char *const PRE[] = {"over ", "past ", "above ", "between "};
    uint32_t h = en_track_rand(seed, 77u);
    b = put_s(b, PRE[(h >> 20) % 4u]);
    b = put_s(b, T_ADJ[h % (uint32_t)NA(T_ADJ)]);
    b = put_s(b, " ");
    put_s(b, T_NOUN[(h >> 8) % (uint32_t)NA(T_NOUN)]);
}

/* ------------------------------------------------------------ commands --- */
enum { C_SET, C_STYLE, C_PLAY, C_SKIP, C_REPEAT, C_TRACK_NO, C_SEED_HI, C_SEED_LO, C_VISIT, C_NOTE, C_PANIC };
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
static void post_seed(uint32_t seed)
{
    post(C_SEED_HI, 0, (int)(seed >> 16));
    post(C_SEED_LO, 0, (int)(seed & 0xFFFFu));
}
void en_track(uint32_t no, uint32_t seed)
{
    post_seed(seed);
    post(C_TRACK_NO, (int)(no >> 16 & 0xFFu), (int)(no & 0xFFFFu));
}
void en_visit(uint32_t seed)
{
    post_seed(seed);
    post(C_VISIT, 0, 0);
}

/* -------------------------------------------------------------- state --- */
volatile uint8_t en_playing, en_phase, en_repeat_on, en_key, en_mode, en_manner, en_bpm = 58;
volatile uint32_t en_track_no, en_track_seed, en_seed_base = 0x4E464C54u, en_track_ms, en_track_len_ms;
volatile uint8_t en_leg, en_leg_i, en_nlegs, en_route[EN_MAXLEG], en_leg_at[EN_MAXLEG + 1], en_block;
volatile int32_t en_pos;
volatile uint16_t en_chord_pcs;
volatile uint8_t en_chord_root, en_voices;
volatile float en_vu_l, en_vu_r;
volatile uint32_t en_now_ms, en_notes_played, en_tracks_played, en_chimes, en_chime_ms;
volatile en_light_t EN_LIGHT[EN_NLIGHT];
volatile uint32_t en_light_w;
volatile en_town_t EN_TOWN[EN_NTOWN];
volatile uint32_t en_town_w;
volatile uint32_t EN_KLOG_T[EN_NKLOG];
volatile uint8_t EN_KLOG_N[EN_NKLOG];
volatile uint32_t en_klog_w;
#ifdef EN_HOST
void (*en_dbg_note)(int block, int tick, int note, float vel, int src, int inst, int dur);
void (*en_dbg_chord)(int block, int tick, int root_pc, uint16_t pcs, const int8_t *vc, int nvc, int bass);
void (*en_dbg_block)(int block, int leg, char c);
int en_dbg_nfields(void) { return NFIELD; }
int en_dbg_field(int i, uint16_t *chords, int *nch, uint16_t *pent)
{
    const fld_t *f = &FIELDS[i % NFIELD];
    int k, j;
    *nch = f->n;
    for (k = 0; k < f->n; k++) {
        chords[k] = (uint16_t)(1u << (f->ch[k].bass % 12));
        for (j = 0; j < f->ch[k].n; j++)
            chords[k] |= (uint16_t)(1u << (f->ch[k].pc[j] % 12));
    }
    *pent = 0;
    for (j = 0; j < 5; j++)
        *pent |= (uint16_t)(1u << (f->pent[j] % 12));
    return f->mode;
}
#endif

static int16_t par[P_NPARAMS];
static int style_i;
static uint32_t rng = 0x9E3779B9u, nrng = 0x2545F491u, trng = 1u;
static uint32_t ms_rem, pstart;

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
static float trand(void) { return (float)(xs(&trng) >> 8) * (1.0f / 16777216.0f); }   /* the flight's own */
static int tirand(int n) { return n > 0 ? (int)((xs(&trng) >> 8) % (uint32_t)n) : 0; }
static inline float noise(void) { return (float)(int32_t)xs(&nrng) * (1.0f / 2147483648.0f); }
static float pf(int p) { return (float)par[p] * 0.01f; }

#define SN 1024
static float SINT[SN + 1];
static float WAVES[3][SN + 1] EN_POOL;           /* the pads' waves: a soft saw, a pulse, a hollow (odd) one */
static inline __attribute__((always_inline)) float tbl(const float *T, float ph)
{
    float x = (ph + 8.0f) * (float)SN;
    int32_t i = (int32_t)x;
    float f = x - (float)i;
    i &= SN - 1;
    return T[i] + (T[i + 1] - T[i]) * f;
}
#define sn(ph) tbl(SINT, (ph))
static inline float wrap1(float p) { return p >= 1.0f ? p - 1.0f : p; }
static inline float mtof(float n) { return 440.0f * fm_exp2f((n - 69.0f) * (1.0f / 12.0f)); }
static inline float tau(float sec) { return fm_expf(-1.0f / (sec * EN_SR)); }
static inline float onepole(float fc) { return 1.0f - fm_expf(-FM_TWO_PI * fc / EN_SR); }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static int in_rng(int pcl, int lo) { return lo + ((pcl - lo) % 12 + 12) % 12; }   /* a pitch class in lo .. lo+11 */

/* ------------------------------------------------------------- voices --- */
/* a struck note: up to NM modes, each a two-pole resonator ringing down from a sine's start (y = c y1 - r2 y2); the
 * electric piano has one FM pair as well (the index falling: bright, then round), its modes the glassy tine */
#define NV 14
#define NM 4
#define BLK 256
typedef struct {
    float y1[NM], y2[NM], c[NM], r2[NM], lvl[NM], rb[NM];
    float ph, inc, ix, ix_d, ix_f, amp, amp_d;
    float env, env_t, env_k, rel_k, gl, gr;
    int32_t gate;                                /* samples the note is held; < 0 held by the player; 0 let go */
    uint32_t cnt;
    uint8_t on, nm, inst, part, note, damped, player;
} v_t;
static v_t vv[NV];
static float vb[BLK];
static const float IGAIN[I_N] = {0.40f, 0.25f, 0.20f, 0.16f};
static const uint8_t I_LO[I_N] = {40, 60, 48, 60}, I_HI[I_N] = {88, 89, 80, 96};

/* the lead: a mono synth, two of them (the flight's own, the keys'): two detuned saws through a low-pass that opens a
 * little and closes again, a vibrato that fades in, a glide when the notes join */
typedef struct {
    float p1, p2, inc, inc_t, env, amp, fe, lo, bd, vph, vd;
    int32_t gate;
    uint8_t on, note;
} ld_t;
static ld_t ld[2];

static void damp(v_t *v, float k)
{
    v->env_t = 0.0f;
    v->env_k = k;
    v->damped = 1;
}
static void add_mode(v_t *v, float fn, float amp, float t60)
{
    float r, w, s;
    int m = v->nm;
    if (m >= NM || fn > 9500.0f || amp < 1e-5f)
        return;
    r = fm_expf(-6.9078f / (t60 * EN_SR));
    w = FM_TWO_PI * fn / EN_SR;
    s = fm_sinf(w * 0.5f);
    v->c[m] = 2.0f * r * (1.0f - 2.0f * s * s);
    v->r2[m] = r * r;
    v->y1[m] = amp * fm_sinf(w);
    v->y2[m] = 0.0f;
    v->lvl[m] = amp;
    v->rb[m] = fm_expf(-6.9078f * (float)BLK / (t60 * EN_SR));
    v->nm = (uint8_t)(m + 1);
}
static void klog(int note)
{
    EN_KLOG_T[en_klog_w % EN_NKLOG] = en_now_ms ? en_now_ms : 1u;
    EN_KLOG_N[en_klog_w % EN_NKLOG] = (uint8_t)note;
    BARRIER();
    en_klog_w = en_klog_w + 1u;
}

static void lead_on(ld_t *l, int note, float vel, int32_t gate)
{
    int joined = l->on && l->gate != 0;
    l->inc_t = mtof((float)note) / EN_SR;
    if (!joined) {
        if (!l->on || l->env < 0.02f) {
            l->inc = l->inc_t;
            l->lo = l->bd = 0.0f;
        }
        l->vd = 0.0f;
        l->fe = 0.0f;
    } else {
        l->vd *= 0.4f;
        l->fe *= 0.5f;
    }
    l->amp = 0.25f + 0.75f * vel;
    l->gate = gate;
    l->note = (uint8_t)note;
    l->on = 1;
}

static void key_on(int note, float vel, int32_t gate, int inst, int part, float pan)
{
    v_t *v = 0;
    int i;
    float f0, tone = pf(P_TONE), gls = pf(P_GLASS), a, t1, lowest = 1e9f, w = pf(P_WIDTH);
    if ((unsigned)inst >= I_N)
        inst = I_EP;
    while (note < I_LO[inst])
        note += 12;
    while (note > I_HI[inst])
        note -= 12;
    vel = fm_clampf(vel, 0.02f, 1.0f);
    en_notes_played++;
    if (part == PT_KEYS)
        klog(note);
    if (inst == I_LEAD) {
        lead_on(&ld[part == PT_KEYS], note, vel, gate);
        return;
    }
    for (i = 0; i < NV; i++)                     /* the same note struck again: the old sound let go, quickly */
        if (vv[i].on && vv[i].note == note && vv[i].inst == inst && !vv[i].damped)
            damp(&vv[i], 1.0f - tau(0.03f));
    for (i = 0; i < NV; i++)
        if (!vv[i].on) {
            v = &vv[i];
            break;
        }
    if (!v)                                      /* else the quietest (let go ones first) */
        for (i = 0; i < NV; i++) {
            float l = (vv[i].nm ? vv[i].lvl[0] : vv[i].amp) * vv[i].env * (vv[i].gate == 0 ? 0.5f : 1.0f) *
                      (vv[i].player ? 4.0f : 1.0f);
            if (vv[i].inst == I_EP)
                l = fm_maxf(l, vv[i].amp * vv[i].env * (vv[i].gate == 0 ? 0.5f : 1.0f));
            if (l < lowest) {
                lowest = l;
                v = &vv[i];
            }
        }
    f0 = mtof((float)note);
    a = 0.05f + 0.95f * fm_powf(vel, 1.4f);
    v->nm = 0;
    v->amp = 0.0f;
    v->amp_d = 1.0f;
    v->ix = v->ix_f = 0.0f;
    v->ix_d = 1.0f;
    v->env = 0.0f;
    v->env_t = 1.0f;
    v->rel_k = 0.0f;
    v->ph = 0.0f;
    v->inc = f0 / EN_SR;
    if (inst == I_EP) {
        v->ix = (0.05f + 0.17f * tone) * (0.3f + 0.7f * vel);      /* (turns) */
        v->ix_f = 0.03f + 0.03f * tone;
        v->ix_d = tau(0.45f);
        t1 = fm_clampf(8.0f * fm_exp2f(-((float)note - 57.0f) * (1.0f / 20.0f)), 2.0f, 11.0f);
        v->amp = a;
        v->amp_d = fm_expf(-6.9078f / (t1 * EN_SR));
        add_mode(v, f0 * 4.0f, a * (0.03f + 0.13f * gls) * (0.4f + 0.6f * vel), 0.9f);
        add_mode(v, f0 * 7.01f, a * (0.01f + 0.10f * gls) * (0.3f + 0.7f * vel), 0.42f);
        add_mode(v, f0 * 13.96f, a * 0.05f * gls * vel, 0.14f);
        v->env_k = 1.0f - tau(0.0022f);
        v->rel_k = 1.0f - tau(0.30f);
    } else {
        float tl = fm_clampf(fm_exp2f(-((float)note - 72.0f) * (1.0f / 24.0f)), 0.5f, 1.7f);
        if (inst == I_GLASS) {
            add_mode(v, f0, a, 5.5f * tl);
            add_mode(v, f0 * 2.004f, a * 0.34f, 3.2f * tl);
            add_mode(v, f0 * 4.02f, a * (0.05f + 0.20f * gls), 1.3f * tl);
            add_mode(v, f0 * 6.71f, a * (0.02f + 0.09f * gls) * (0.4f + 0.6f * tone), 0.5f * tl);
            v->env_k = 1.0f - tau(0.004f);
        } else {                                 /* the cabin's chime: round, two partials and a trace */
            add_mode(v, f0, a, 2.6f);
            add_mode(v, f0 * 2.0f, a * 0.22f, 1.6f);
            add_mode(v, f0 * 3.0f, a * 0.06f, 0.8f);
            v->env_k = 1.0f - tau(0.006f);
        }
    }
    pan = fm_clampf(pan, -1.0f, 1.0f) * w;
    v->gl = IGAIN[inst] * (1.0f - 0.8f * pan);
    v->gr = IGAIN[inst] * (1.0f + 0.8f * pan);
    v->gate = gate;
    v->note = (uint8_t)note;
    v->inst = (uint8_t)inst;
    v->part = (uint8_t)part;
    v->on = 1;
    v->player = (uint8_t)(part == PT_KEYS);
    v->damped = 0;
    v->cnt = 0;
}
static void key_up(v_t *v)
{
    v->gate = 0;
    if (v->rel_k > 0.0f && !v->damped)
        damp(v, v->rel_k);
}
static void key_off_player(int note)
{
    int i;
    for (i = 0; i < NV; i++)
        if (vv[i].on && vv[i].player && vv[i].gate < 0 && (vv[i].note % 12) == (note % 12))
            key_up(&vv[i]);
    if (ld[1].on && ld[1].gate < 0 && (ld[1].note % 12) == (note % 12))
        ld[1].gate = 0;
}

/* --------------------------------------------------------------- pads --- */
/* a pad note: two waves a few cents apart, one to each side, swelling in and out (the envelope squared: a slow start),
 * through a low-pass that breathes, opens with the leg and swells a little at each chord */
#define NPV 11
typedef struct {
    float p1, p2, i1, i2, env, env_t, env_k, lv;
    int32_t gate;                                /* a line's note: samples left (0: a chord's note) */
    uint8_t on, note, line;
} pd_t;
static pd_t pdv[NPV];
static int pad_type;
static float pf_l[2], pf_b[2], pf_ph, pf_e, pf_et;   /* the filter (left, right), its breathing, its swell */
static float open_, open_t;                      /* how open the leg is */
/* the bass: mono */
static struct {
    float ph, inc, inc_t, env, amp, amp_t, lo;
    int32_t gate;
} bs;

static pd_t *pad_on(int note, float lv, float att)
{
    pd_t *p = 0;
    int i;
    float best = 1e9f, inc = mtof((float)note) / EN_SR;
    for (i = 0; i < NPV; i++)
        if (!pdv[i].on) {
            p = &pdv[i];
            break;
        }
    if (!p)
        for (i = 0; i < NPV; i++)
            if (pdv[i].env_t == 0.0f && pdv[i].env < best) {
                best = pdv[i].env;
                p = &pdv[i];
            }
    if (!p)
        return 0;
    p->on = 1;
    p->line = 0;
    p->gate = 0;
    p->note = (uint8_t)note;
    p->i1 = inc * 1.0032f;
    p->i2 = inc * 0.9968f;
    p->p1 = frand();
    p->p2 = frand();
    p->env = 0.0f;
    p->env_t = 1.0f;
    p->env_k = 1.0f - tau(att);
    p->lv = lv;
    return p;
}
static void pad_line(int note, int32_t gate)     /* a slow high note over the chord */
{
    pd_t *p = pad_on(note, 0.62f, 1.3f);
    if (p) {
        p->line = 1;
        p->gate = gate;
    }
}
static void pad_off(pd_t *p, float rel)
{
    float k = 1.0f - tau(rel);
    if (!p->on || (p->env_t == 0.0f && p->env_k >= k))   /* (letting go already, as fast or faster) */
        return;
    p->env_t = 0.0f;
    p->env_k = k;
}
static void pads_release(float rel)
{
    int i;
    for (i = 0; i < NPV; i++)
        pad_off(&pdv[i], rel);
}
/* a new chord: notes kept that stay, the others let go, the new ones in. The fifth note is the top one's octave, only
 * where it is wide open */
static void pad_chord(const int8_t *vc, int n, float att)
{
    int i, k;
    for (i = 0; i < NPV; i++) {
        pd_t *p = &pdv[i];
        int keep = 0;
        if (!p->on || p->env_t == 0.0f || p->line)
            continue;
        for (k = 0; k < n; k++)
            keep |= p->note == vc[k];
        if (!keep)
            pad_off(p, 1.9f);
    }
    for (k = 0; k < n; k++) {
        int have = 0;
        for (i = 0; i < NPV; i++)
            have |= pdv[i].on && !pdv[i].line && pdv[i].env_t > 0.0f && pdv[i].note == vc[k];
        if (!have)
            pad_on(vc[k], k == 4 ? 0.5f : 1.0f, k == 4 ? att * 1.8f : att);
    }
    pf_et = 1.0f;
}

/* -------------------------------------------------------------- spaces --- */
/* the space: six long delay lines, a Householder mix, damped; three diffusers before */
#define RVN 6
#define RV0 2411
#define RV1 2837
#define RV2 3301
#define RV3 3797
#define RV4 4337
#define RV5 4931
#define AP0 241
#define AP1 389
#define AP2 557
static float rv_buf[RV0 + RV1 + RV2 + RV3 + RV4 + RV5 + AP0 + AP1 + AP2] EN_POOL;
static float *rv_d[RVN], *ap_d[3];
static const int RV_N[RVN] = {RV0, RV1, RV2, RV3, RV4, RV5}, AP_N[3] = {AP0, AP1, AP2};
static int rv_p[RVN], ap_p[3];
static float rv_lp[RVN], rv_hp;
/* the chorus: a short line, two taps swaying in quadrature, a faster shiver on top (an old string machine's) */
#define CH_N 1024
static float ch_buf[CH_N] EN_POOL;
static int ch_w;
static float ch_ph, ch_ph2;
/* the echo: ping-pong, 16-bit, up to 0.74 s */
#define EC_N 32768
static int16_t ec_bl[EC_N] EN_POOL, ec_br[EC_N] EN_POOL;
static int ec_w;
static float ec_lpl, ec_lpr, ec_len = 20000.0f, ec_len_t = 20000.0f;

/* -------------------------------------------------------- the sequence --- */
#define NEV 176
enum { E_KEY, E_CHORD, E_BASS, E_LINE, E_BLOCK };
typedef struct {
    int32_t tick, dur;
    float vel, pan;
    uint16_t pcs;
    uint8_t type, note, used, root, inst, part, nvc;
    int8_t vc[5];
} ev_t;
static ev_t evq[NEV];

#define SIXT (EN_TPB / 4)                        /* a sixteenth, in ticks */
#define HALF (EN_BLOCK / 2)                      /* two bars */
#define NBLK 240                                 /* a plan's blocks at most */

static struct {
    const style_t *s;
    int manner, reg;
    const theme_t *th[2];
    int nleg;
    struct {
        uint8_t type, at, n, hr, th;             /* its first block, its blocks, half-blocks a chord, its theme */
        const fld_t *f;
        uint8_t key;
    } leg[EN_MAXLEG];
    char scr[NBLK];                              /* what lies below, a letter a block */
    int nb;
    int cb;                                      /* the plan's block written last */
    int li;                                      /* its leg */
    int32_t t0, end;                             /* that block's tick; where the flight ends (0: not written yet) */
    int last;                                    /* the last chord written (a tag) */
    int lh[5], nlh;                              /* the pads' last voicing (voice leading) */
    int8_t vc[2][5];                             /* the block's two halves: the voicing, its notes, the bass */
    int nvc[2], bass[2];
    uint16_t pcs[2];
    uint8_t root[2];
    int grid, chime_at, first;
    int c0;                                      /* the block it opened on */
    int pass, dots;                              /* the city's turns so far in this leg; the empty blocks in a row */
    char was;                                    /* the last block's */
    char c;                                      /* what lies below this block, after Towns has thinned it */
} pc;
static int32_t pos_i;                            /* the clock: ticks, and the part of one */
static float pos_f, spt = 1500.0f;               /* samples a tick */

static ev_t *sched(int type, int32_t tick)
{
    int i;
    for (i = 0; i < NEV; i++)
        if (!evq[i].used) {
            evq[i].used = 1;
            evq[i].type = (uint8_t)type;
            evq[i].tick = tick;
            return &evq[i];
        }
    return 0;
}

static const fld_t *fld(void) { return pc.leg[pc.li].f; }
static int fkey(void) { return pc.leg[pc.li].key; }
static int scale_note(int d, int base)           /* a pentatonic step: the note (base: the field's tonic) */
{
    int o = d >= 0 ? d / 5 : -((-d + 4) / 5), i = d - 5 * o;
    return base + fld()->pent[i] + 12 * o;
}
/* the nearest step whose note is in the chord of a half (close: only its root, third or fifth) */
static int chord_step(int d, int h, int close, int not)
{
    int k, j;
    for (k = 0; k < 6; k++)
        for (j = 0; j < 2; j++) {
            int x = j ? d + k : d - k, p = scale_note(x, fkey() + 24) % 12, r = (p - pc.root[h] + 12) % 12;
            if (!(pc.pcs[h] >> p & 1u) || x == not)
                continue;
            if (close && r != 0 && r != 3 && r != 4 && r != 7)
                continue;
            return x;
        }
    return d;
}
static int theme_base(void) { return in_rng(fkey(), pc.reg == 1 ? 60 : pc.reg == 2 ? 50 : 55); }

/* a note written: into the sequence, and the lights */
static void note_at(int32_t t, int note, float vel, int32_t len, int inst, int big, float pan, char src)
{
    ev_t *e;
    volatile en_light_t *l;
    int32_t hum = (int32_t)((frand() * 2.0f - 1.0f) * 6.0f);
    while (note > I_HI[inst])
        note -= 12;
    while (note < I_LO[inst])
        note += 12;
    if (t > 0)
        t += hum;
    if (t < 0)
        t = 0;
#ifdef EN_HOST
    if (en_dbg_note)
        en_dbg_note(pc.cb, (int)t, note, vel, src, inst, (int)len);
#endif
    (void)src;
    e = sched(E_KEY, pc.t0 + t);
    if (!e)
        return;
    e->note = (uint8_t)note;
    e->vel = vel;
    e->dur = len;
    e->inst = (uint8_t)inst;
    e->part = PT_LIGHT;
    e->pan = pan;
    l = &EN_LIGHT[en_light_w % EN_NLIGHT];
    l->tick = pc.t0 + t;
    l->note = (uint8_t)note;
    l->vel = (uint8_t)(fm_minf(vel, 1.0f) * 127.0f);
    l->inst = (uint8_t)inst;
    l->big = (uint8_t)big;
    BARRIER();
    en_light_w = en_light_w + 1u;
}
static void town(int32_t t, int32_t len, int big)
{
    volatile en_town_t *w = &EN_TOWN[en_town_w % EN_NTOWN];
    w->tick = pc.t0 + t;
    w->len = (uint16_t)len;
    w->big = (uint8_t)big;
    w->leg = pc.leg[pc.li].type;
    w->seed = en_track_rand(en_track_seed, (uint32_t)pc.cb + 500u);
    BARRIER();
    en_town_w = en_town_w + 1u;
}

/* voice leading: these pitch classes as a close chord in lo..hi, moving least from the last (FELT PIANO's) */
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
                    int dd = tmp[j] - pc.lh[k];
                    dd = dd < 0 ? -dd : dd;
                    e = dd < e ? dd : e;
                }
                d += pc.nlh ? e : 0;
            }
            m /= n;
            d += 2 * (m > prevm ? m - prevm : prevm - m) / 3;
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

/* the chord of a half-block of the plan (an index into the leg's field): the arrival is home */
static int chord_idx(int cb, int h)
{
    int k;
    if (cb >= pc.nb - 1)
        return 0;
    k = (cb - pc.leg[pc.li].at) * 2 + h;
    if (pc.leg[pc.li].hr == 1 && (k -= 2) < 0)   /* a city opens on its home chord; then its four-bar lines and the */
        return 0;                                /* chords' turn begin together */
    return k / pc.leg[pc.li].hr % fld()->n;
}
/* the chord voiced for the pads: its notes but the bass's (four at most: the fifth goes first), sorted */
static void chord_voice(int h, int k)
{
    const chd_t *c = &fld()->ch[k];
    int cand[6], rel[6], n = 0, i, j, out[5], bpc = (fkey() + c->bass) % 12;
    pc.pcs[h] = (uint16_t)(1u << bpc);
    pc.root[h] = (uint8_t)((fkey() + c->root) % 12);
    for (i = 0; i < c->n; i++) {
        int p = (fkey() + c->pc[i]) % 12;
        pc.pcs[h] |= (uint16_t)(1u << p);
        if (p != bpc || c->n < 4) {
            rel[n] = ((c->pc[i] - c->root) % 12 + 12) % 12;
            cand[n++] = p;
        }
    }
    if (n > 4)
        for (i = 0; i < n; i++)
            if (rel[i] == 7) {
                for (j = i; j < n - 1; j++)
                    cand[j] = cand[j + 1], rel[j] = rel[j + 1];
                n--;
                break;
            }
    if (n > 4)
        n = 4;
    voice_lead(cand, n, 53, 74, out);
    for (i = 0; i < n; i++)
        pc.vc[h][i] = (int8_t)out[i];
    pc.nvc[h] = n;
    pc.bass[h] = in_rng(bpc, 34);
}

/* ------------------------------------------------------------- phrases --- */
/* a phrase from sixteenth `at`: transposed `oct` octaves, `alt` its other ending, its last note in the chord (`close`:
 * on the chord's root, third or fifth) */
static void phrase(int at, const mot_t *m, const int8_t *alt, int oct, float vel, int inst, int big, float pan,
                   int close, float free_, char src)
{
    int k, base = theme_base() + 12 * oct, top = -99, peak = 0, d[6];
    float drift = 0.0f;
    for (k = 0; k < m->n; k++) {
        d[k] = m->d[k];
        if (alt && k >= m->n - 2)
            d[k] = alt[k - (m->n - 2)];
    }
    k = m->n - 1;
    d[k] = chord_step(d[k], (at + m->at[k]) * SIXT >= HALF, close, k > 0 && !close ? d[k - 1] : -99);
    for (k = 0; k < m->n; k++)
        if (d[k] > top)
            top = d[k], peak = k;
    while (scale_note(top, base) > I_HI[inst])   /* the whole phrase down, never one note */
        base -= 12;
    for (k = 0; k < m->n; k++) {
        float v = vel * (k == peak ? 1.08f : k == m->n - 1 ? 0.88f : 0.96f) * (0.96f + 0.08f * frand());
        int32_t t = (at + m->at[k]) * SIXT + (int32_t)drift;
        drift += free_ * trand() * (float)SIXT;
        note_at(t, scale_note(d[k], base), v, m->len[k] * SIXT, inst, big, pan + 0.05f * (float)(k - 1), src);
    }
}
static const theme_t *theme(void) { return pc.th[pc.leg[pc.li].th]; }
static void reply(int at, float vel, int big, float pan)
{
    const theme_t *t = theme();
    mot_t m = {2, {t->r[0], t->r[1]}, {0, 6}, {8, 16}};
    phrase(at, &m, 0, pc.s->ib == I_GLASS ? 1 : 0, vel, pc.s->ib, big, pan, 0, 0.0f, 'r');
}
/* the chords under a tune: rolled, once a half; or the grid */
static void rolled(int h, float vel, float width)
{
    int k, n = pc.nvc[h] > 3 ? 3 : pc.nvc[h];
    for (k = 0; k < n; k++)
        note_at(h * HALF + (int32_t)((float)k * width), pc.vc[h][k], vel * (1.0f - 0.08f * (float)k), 26 * SIXT, I_EP, 3,
                -0.3f + 0.2f * (float)k, 'c');
}
static void broken(int h, float vel)              /* one note at a time, two bars */
{
    static const uint8_t W[4] = {0, 2, 1, 2}, AT[4] = {0, 10, 16, 24};
    int k;
    for (k = 0; k < 4; k++)
        note_at((int32_t)(h * HALF + AT[k] * SIXT), pc.vc[h][W[k] % pc.nvc[h]], vel * (k ? 0.82f : 1.0f), 12 * SIXT, I_EP, 3,
                -0.35f + 0.22f * (float)k, 'c');
}
static int is_grid(int cb) { return cb >= 0 && cb < pc.nb && (pc.scr[cb] == 'g' || pc.scr[cb] == 'G'); }
static void grid(float vel, int rise, int fall)   /* near the city the lights brighten, leaving it they dim */
{
    /* over four blocks: two lights in three, then all, then turned to start a note higher, then the second pattern */
    int i, last = -1, turn_ = (pc.cb - pc.leg[pc.li].at) % 4, hits = 0;
    const uint8_t *G = GRIDS[turn_ == 3 ? (pc.grid + 2) % NA(GRIDS) : pc.grid];
    for (i = 0; i < 32; i++) {
        int s = G[i % 16], h = i >= 16, note;
        float v = vel, x = (float)i * (1.0f / 32.0f);
        if (s == 9 || (turn_ == 0 && hits++ % 3 == 2))
            continue;
        s += turn_ == 2;
        if (rise)
            v *= 0.35f + 0.65f * x;
        if (fall)
            v *= 1.0f - 0.65f * x;
        note = pc.vc[h][s % pc.nvc[h]] + 12 * (s / pc.nvc[h]);
        if (note == last)
            continue;
        last = note;
        note_at(i * 2 * SIXT, note, v * (i % 8 == 0 ? 1.0f : i % 2 ? 0.72f : 0.84f), 5 * SIXT, I_EP, 3,
                i & 1 ? 0.45f : -0.45f, 'g');
    }
}
/* colour tones of the chord, high, on their own */
static void lone(int inst)
{
    static const int8_t PREF[6] = {2, 11, 10, 4, 3, 7};
    int t = 4 * (1 + tirand(5)), k, was = 0, two = trand() < 0.6f;
    for (k = 0; k <= two; k++) {
        int at = t + 24 * k, h = at * SIXT >= HALF, i, n = 0, cand[6], note;
        for (i = 0; i < 6; i++)
            if (pc.pcs[h] >> ((pc.root[h] + PREF[i]) % 12) & 1u)
                cand[n++] = (pc.root[h] + PREF[i]) % 12;
        note = in_rng(cand[(k + tirand(2)) % n], inst == I_GLASS ? 76 : 71);
        for (i = 0; i < n && note == was; i++)
            note = in_rng(cand[i], inst == I_GLASS ? 76 : 71);
        was = note;
        note_at(at * SIXT, note, 0.36f - 0.06f * (float)k, 20 * SIXT, inst, 0, k ? 0.5f : -0.4f, 'v');
    }
    town(t * SIXT, two ? 24 * SIXT : SIXT, 0);
}

/* the bass under a block: held through the open legs, a pattern in the cities */
static void bass_note(int32_t t, int note, float vel, int32_t len)
{
    ev_t *e = sched(E_BASS, pc.t0 + t);
#ifdef EN_HOST
    if (en_dbg_note)
        en_dbg_note(pc.cb, (int)t, note, vel, 'b', I_N, (int)len);
#endif
    if (!e)
        return;
    e->note = (uint8_t)note;
    e->vel = vel;
    e->dur = len;
}
static void basses(int h, int change, int32_t chord_len)
{
    int lt = pc.leg[pc.li].type, bp = pc.s->bp, k, b = pc.bass[h], up;
    char c = pc.c;
    if (!(lt == LG_CITY || lt == LG_DAWN || is_grid(pc.cb)) || c == '.' || c == 'Z')
        bp = 0;
    up = (pc.pcs[h] >> ((b + 7) % 12) & 1u) ? (b + 7 <= 46 ? b + 7 : b - 5) : b + 12;
    if (up < 33)
        up = b + 7;
    if (!bp) {
        if (change)
            bass_note(h * HALF, b, 0.8f, chord_len - 2 * SIXT);
        return;
    }
    for (k = 0; k < BASSES[bp].n; k++)
        bass_note(h * HALF + BASSES[bp].at[k] * SIXT, BASSES[bp].w[k] ? up : b, (float)BASSES[bp].v[k] * 0.0095f,
                  BASSES[bp].len[k] * SIXT);
}

/* over the dark the pads sing: two slow notes high in the chord, now and then */
static void pad_sings(void)
{
    static const int8_t S[][2] = {{4, 5}, {5, 4}, {7, 6}, {5, 7}, {3, 4}, {7, 5}, {2, 3}, {6, 5}};
    int i = tirand(NA(S)), k, base = theme_base(), d = 99;
    if (base < 59)
        base += 12;
    if (trand() < 0.25f)
        return;
    for (k = 0; k < 2; k++) {
        int note;
        ev_t *e;
        d = chord_step(S[i][k], k, 0, d);
        note = scale_note(d, base);
        while (note > 84)
            note -= 12;
#ifdef EN_HOST
        if (en_dbg_note)
            en_dbg_note(pc.cb, k * HALF + 2 * SIXT, note, 0.3f, 'p', I_N + 1, 26 * SIXT);
#endif
        e = sched(E_LINE, pc.t0 + k * HALF + 2 * SIXT);
        if (!e)
            return;
        e->note = (uint8_t)note;
        e->dur = 26 * SIXT;
    }
}

/* --------------------------------------------------------------- plan --- */
static const float LEG_OPEN[LG_N] = {0.35f, 0.70f, 0.25f, 1.0f, 0.85f, 0.60f};   /* how open the pads are */
static char thin(char c)                         /* Towns: fewer places below, or more */
{
    float d = pf(P_TOWNS), u = trand();
    if (d < 0.5f && u < (0.5f - d) * 1.5f)
        switch (c) {
        case 't': case 'u': case 'f': return 'h';
        case 'h': return 'v';
        case 'v': case 'l': case 's': case 'c': return '.';
        case 'G': return 'g';
        default: return c;
        }
    if (d > 0.5f && u < (d - 0.5f) * 1.3f)
        switch (c) {
        case '.': return trand() < 0.5f ? 'h' : 'v';
        case 'h': return 't';
        case 'v': return 's';
        default: return c;
        }
    return c;
}
static int pick_field(unsigned set)
{
    int k, n = 0, ok[NFIELD];
    for (k = 0; k < NFIELD; k++)
        if (set >> k & 1u)
            ok[n++] = k;
    return n ? ok[tirand(n)] : F_DRIFT;
}

static void speed_set(void)
{
    int bpm = par[P_SPEED];
    float beat = 60.0f / (float)bpm, d = beat * 0.75f;
    en_bpm = (uint8_t)bpm;
    spt = EN_SR * beat / (float)EN_TPB;
    if (pc.manner == MN_DRIFT)
        d = 0.62f;
    else if (d > 0.72f)
        d = beat * 0.5f;
    ec_len_t = fm_minf(d, 0.72f) * EN_SR;
}

static void plan(void)
{
    static const uint8_t W[LG_N] = {7, 9, 13, 10, 7, 10};   /* the legs' lengths, against each other */
    const style_t *s = pc.s;
    const char *r = s->route;
    int i, k, tot = 0, at = 0, coll = tirand(12), seen_open = 0;
    float bs_ = 16.0f * 60.0f / (float)par[P_SPEED];
    int want = (int)((float)LEN_MIN[clampi(par[P_LENGTH], 0, 4)] * 60.0f * (0.92f + 0.16f * trand()) / bs_);
    want = clampi(want, 20, NBLK - 12);
    pc.nleg = 0;
    for (i = 0; r[i] && i < EN_MAXLEG; i++) {
        static const char LL[] = "UKCORD";
        for (k = 0; k < LG_N; k++)
            if (LL[k] == r[i])
                pc.leg[i].type = (uint8_t)k;
        tot += W[pc.leg[i].type];
        pc.nleg++;
    }
    for (i = 0; i < pc.nleg; i++) {
        int t = pc.leg[i].type, n = want * W[t] / tot, open = t == LG_OCEAN || t == LG_PEAKS, j = 0, lastu = -1, nu, f;
        const char *const *un = UNITS[pc.manner][t];
        n = n < (t == LG_CITY || t == LG_DAWN ? 5 : 3) ? (t == LG_CITY || t == LG_DAWN ? 5 : 3) : n;
        /* the key: the same notes mostly; out over open country, or at dawn, a fourth or a fifth away */
        if (i > 0 && (open || t == LG_DAWN) && trand() < 0.7f)
            coll = (coll + (tirand(2) ? 5 : 7)) % 12;
        f = pick_field(open ? s->fo : t == LG_CITY ? s->fc : t == LG_DAWN ? s->fd : s->fh);
        pc.leg[i].f = &FIELDS[f];
        pc.leg[i].key = (uint8_t)((coll + FIELDS[f].rel) % 12);
        pc.leg[i].hr = (uint8_t)(t == LG_CITY || t == LG_DAWN ? 1 : 2);
        if (pc.manner == MN_DRIFT)
            pc.leg[i].hr = 3;
        else if (pc.manner == MN_GRID && t == LG_CLIMB)
            pc.leg[i].hr = 1;
        pc.leg[i].th = (uint8_t)(seen_open && t != LG_DAWN);   /* a second theme after the first open country */
        seen_open |= open;
        pc.leg[i].at = (uint8_t)at;
        for (nu = 0; un[nu]; nu++)
            ;
        if (t == LG_CITY || t == LG_DAWN)        /* the pads first, then the lights */
            pc.scr[at + j++] = pc.manner == MN_GRID ? 'g' : '.';
        while (j < n) {
            int u = j < 2 && (t == LG_CITY || t == LG_DAWN) ? 0 : tirand(nu), len = 0;
            if (u == lastu && nu > 1)
                u = (u + 1) % nu;
            lastu = u;
            while (un[u][len])
                len++;
            if (j + len > n) {                   /* no room for a whole unit: a quiet end */
                while (j < n)
                    pc.scr[at + j] = j == n - 2 ? 'h' : '.', j++;
                break;
            }
            for (k = 0; k < len; k++)
                pc.scr[at + j++] = un[u][k];
        }
        if (!s->lead)                            /* no lead on this one: a coast road or a hamlet */
            for (j = 0; j < n; j++)
                if (pc.scr[at + j] == 'l')
                    pc.scr[at + j] = tirand(2) ? 's' : 'h';
        pc.leg[i].n = (uint8_t)n;
        at += n;
    }
    pc.scr[at] = 'Z';                            /* the arrival belongs to the last leg */
    pc.leg[pc.nleg - 1].n++;
    pc.nb = at + 1;
    en_track_len_ms = (uint32_t)((float)pc.nb * bs_ * 1000.0f) + 14000u;
}

/* -------------------------------------------------------------- blocks --- */
static void write_block(void)
{
    char c = pc.c = pc.cb < pc.c0 + 2 ? pc.scr[pc.cb] : thin(pc.scr[pc.cb]);
    const theme_t *th = theme();
    int h, lt = pc.leg[pc.li].type, city = 0, i, up;
    float pan = (trand() - 0.5f) * 0.7f;
    ev_t *e;
    if (pc.cb == pc.leg[pc.li].at)
        pc.pass = 0;
    pc.dots = c == '.' ? pc.dots + 1 : 0;        /* the dark is part of it, but not for minutes */
    if (pc.dots > (par[P_TOWNS] < 35 ? 3 : 2))
        c = pc.c = pc.manner == MN_DRIFT ? 'f' : 'v', pc.dots = 0;
    if (c == 'h' && pc.was == 'h')               /* (not the same hamlet twice running) */
        c = pc.c = 'v';
    pc.was = c;
    if (c == 'A' || c == 'L')
        pc.pass++;
    up = pc.pass > 1 && !(pc.pass & 1) && (c == 'A' || c == 'a');   /* the city's second turn: an octave up, softer */
#ifdef EN_HOST
    if (en_dbg_block)
        en_dbg_block(pc.cb, lt, c);
#endif
    e = sched(E_BLOCK, pc.t0);
    if (e) {
        e->note = (uint8_t)pc.cb;
        e->root = (uint8_t)fkey();
        e->inst = fld()->mode;
        e->nvc = (uint8_t)pc.li;
        e->vel = LEG_OPEN[lt] + (lt == LG_CLIMB || lt == LG_DAWN
                                     ? 0.35f * (float)(pc.cb - pc.leg[pc.li].at) / (float)pc.leg[pc.li].n : 0.0f);
    }
    for (h = 0; h < 2; h++) {                    /* the harmony */
        int k = chord_idx(pc.cb, h), tag = pc.li * 256 + k * 4 + 1, change;
        int32_t len = HALF;
        if (pc.cb == pc.nb - 1)
            tag += 2;                            /* the arrival: struck again */
        change = tag != pc.last;
        if (change) {
            int j = pc.cb * 2 + h + 1, end = (pc.leg[pc.li].at + pc.leg[pc.li].n) * 2;
            chord_voice(h, k);
            pc.last = tag;
            for (; j < end && len < 8 * HALF; j++, len += HALF)
                if (chord_idx(j / 2, j & 1) != k || (j / 2 == pc.nb - 1 && pc.cb != pc.nb - 1))
                    break;
            e = sched(E_CHORD, pc.t0 + h * HALF);
            if (e) {
                int n = pc.nvc[h];
                for (i = 0; i < n; i++)
                    e->vc[i] = pc.vc[h][i];
                if (LEG_OPEN[lt] > 0.55f && n == 4 && pc.vc[h][3] <= 70)
                    e->vc[n++] = (int8_t)(pc.vc[h][3] + 12);
                e->nvc = (uint8_t)n;
                e->pcs = pc.pcs[h];
                e->root = pc.root[h];
                e->vel = pc.first ? 0.8f : pc.manner == MN_GRID ? 1.3f : pc.manner == MN_DRIFT ? 2.6f : 1.8f;
                pc.first = 0;
            }
#ifdef EN_HOST
            if (en_dbg_chord)
                en_dbg_chord(pc.cb, h * HALF, pc.root[h], pc.pcs[h], pc.vc[h], pc.nvc[h], pc.bass[h]);
#endif
        } else if (h) {
            for (i = 0; i < 5; i++)
                pc.vc[1][i] = pc.vc[0][i];
            pc.nvc[1] = pc.nvc[0], pc.bass[1] = pc.bass[0], pc.pcs[1] = pc.pcs[0], pc.root[1] = pc.root[0];
        } else {
            for (i = 0; i < 5; i++)
                pc.vc[0][i] = pc.vc[1][i];
            pc.nvc[0] = pc.nvc[1], pc.bass[0] = pc.bass[1], pc.pcs[0] = pc.pcs[1], pc.root[0] = pc.root[1];
        }
        basses(h, change, len);
    }
    switch (c) {                                 /* what lies below */
    case 'h': {
        static const uint8_t AT[4] = {4, 8, 16, 24};
        int at = AT[tirand(pc.cb ? 4 : 2)];
        mot_t m = {2, {th->a.d[0], th->a.d[1]}, {0, th->a.at[1] - th->a.at[0]}, {th->a.len[0], 18}};
        phrase(at, &m, 0, 0, 0.40f, pc.s->ia, 1, pan, 0, 0.0f, 'h');
        if (trand() < 0.45f) {                   /* its light on the water: the second note, an octave up, softly */
            mot_t e2 = {1, {th->a.d[1]}, {0}, {18}};
            phrase(at + 20, &e2, 0, 1, 0.24f, pc.s->ib, 1, -pan, 0, 0.0f, 'e');
        }
        town(at * SIXT, 12 * SIXT, 1);
        break;
    }
    case 't': case 'u': {
        int at = 4 * tirand(3);
        phrase(at, c == 't' ? &th->a : &th->b, 0, 0, 0.48f, pc.s->ia, 2, pan, 0, 0.0f, c);
        reply(at + 40, 0.32f, 2, -pan);
        town(at * SIXT, 52 * SIXT, 2);
        break;
    }
    case 'A': case 'a': case 'B': case 'C':
        city = 1;
        phrase(0, c == 'B' ? &th->b : &th->a, c == 'a' ? th->a2 : 0, up, c == 'B' ? 0.56f : up ? 0.42f : 0.50f, pc.s->ia, 3, pan,
               c == 'C', 0.0f, c);
        if (c == 'A' || c == 'B')
            reply(40, 0.32f, 3, -pan);
        else if (c == 'C') {                     /* the close: its last note again, home, an octave below */
            mot_t m = {1, {th->a.d[th->a.n - 1] - 5}, {0}, {20}};
            if (scale_note(m.d[0], theme_base()) < 50)
                m.d[0] += 5;
            phrase(38, &m, 0, 0, 0.34f, pc.s->ia, 3, pan, 1, 0.0f, 'd');
        }
        break;
    case 'L': case 'M':
        city = 1;
        phrase(0, c == 'L' ? &th->a : &th->b, 0, pc.reg == 2 ? 1 : 0, 0.55f, I_LEAD, 3, 0.1f, 0, 0.0f, c);
        reply(40, 0.34f, 3, -0.3f);
        break;
    case 'l':
        phrase(4 * tirand(2), &LONG[tirand(NA(LONG))], 0, 0, 0.45f, I_LEAD, 0, 0.1f, 0, 0.0f, 'l');
        break;
    case 's':
        phrase(4 * tirand(3), &COAST[tirand(NA(COAST))], 0, pc.s->ib == I_GLASS ? 1 : 0, 0.32f, pc.s->ib, 4, pan, 0,
               0.0f, 's');
        town(0, 52 * SIXT, 4);
        break;
    case 'f':
        phrase(2 * tirand(8), &FIGS[tirand(NA(FIGS))], 0, 0, 0.44f, tirand(3) ? pc.s->ia : pc.s->ib, 1, pan, 0, 2.2f,
               'f');
        town(8 * SIXT, 30 * SIXT, 1);
        break;
    case 'v': lone(pc.manner == MN_DRIFT || pc.s->ib == I_GLASS ? I_GLASS : I_EP); break;
    case 'g': case 'G':
        grid(0.34f, !is_grid(pc.cb - 1) && pc.cb > pc.leg[pc.li].at, !is_grid(pc.cb + 1));
        if (c == 'G')
            phrase(0, trand() < 0.6f ? &th->a : &th->b, 0, pc.s->ia == I_GLASS ? 1 : 0, 0.50f, pc.s->ia, 3, pan, 0,
                   0.0f, 'G');
        town(0, EN_BLOCK - SIXT, 3);
        break;
    case 'c':
        rolled(0, 0.44f, 70.0f);
        phrase(24, &(mot_t){1, {5}, {0}, {24}}, 0, 0, 0.32f, pc.s->ib, 1, 0.3f, 0, 0.0f, 'c');
        town(0, 26 * SIXT, 1);
        break;
    case 'Z': {                                  /* the arrival: the chord, the theme's head, home */
        mot_t m = {3, {th->a.d[0], th->a.d[1], th->a.d[th->a.n - 1]}, {8, 16, 28}, {8, 10, 32}};
        rolled(0, 0.40f, 90.0f);
        phrase(0, &m, 0, 0, 0.38f, pc.s->ia, 2, 0.1f, 1, 0.0f, 'Z');
        town(0, 40 * SIXT, 2);
        break;
    }
    case '.':
        if (lt != LG_CITY && pc.cb > pc.c0)
            pad_sings();
        break;
    default: break;
    }
    if (city) {                                  /* a city's chords: rolled, or the grid under the tune */
        if (pc.manner == MN_GRID)
            grid(0.26f, 0, c == 'C');
        else if (pc.pass > 1 && !(pc.pass & 1) && c != 'C') {
            broken(0, 0.27f);
            broken(1, 0.25f);
        } else {
            rolled(0, 0.27f, 34.0f);
            if (c != 'C')
                rolled(1, 0.24f, 34.0f);
        }
        town(0, EN_BLOCK - SIXT, 3);
    }
    if (pc.cb == pc.chime_at) {                  /* the cabin's chime: two notes of the chord, the lower one second */
        int f = -1, n1, n2 = in_rng(pc.root[1], 72);
        for (i = 3; i <= 9; i++)
            if (pc.pcs[1] >> ((n2 + i) % 12) & 1u && f < 0)
                f = i;
        n1 = n2 + (f > 0 ? f : 12);
        for (i = 0; i < 2; i++) {
            e = sched(E_KEY, pc.t0 + HALF + 8 * SIXT + i * (int32_t)(0.62f * EN_SR / spt));
            if (!e)
                break;
            e->note = (uint8_t)(i ? n2 : n1);
            e->vel = i ? 0.44f : 0.5f;
            e->dur = 16 * SIXT;
            e->inst = I_CHIME;
            e->part = PT_CABIN;
            e->pan = -0.1f;
#ifdef EN_HOST
            if (en_dbg_note)
                en_dbg_note(pc.cb, HALF + (8 + 5 * i) * SIXT, e->note, e->vel, 'x', I_CHIME, 16 * SIXT);
#endif
        }
        pc.chime_at = -1;
    }
}

/* on to the plan's next block: the leg again while circling */
static void next_block(void)
{
    int n = pc.cb + 1;
    if (n >= pc.nb) {
        pc.end = pc.t0 + EN_BLOCK;
        return;
    }
    if (en_repeat_on && (n == pc.nb - 1 || (pc.li + 1 < pc.nleg && n == pc.leg[pc.li + 1].at))) {
        n = pc.leg[pc.li].at;
        pc.last = -1;
    }
    pc.cb = n;
    while (pc.li + 1 < pc.nleg && n >= pc.leg[pc.li + 1].at)
        pc.li++;
    pc.t0 += EN_BLOCK;
    write_block();
}

static void new_piece(int join)
{
    int i, k, c0;
    uint32_t seed;
    en_track_no++;
    seed = en_track_rand(en_seed_base, en_track_no);
    en_track_seed = seed;
    trng = seed;
    for (i = 0; i < 4; i++)
        xs(&trng);
    __builtin_memset(&pc, 0, sizeof pc);
    pc.s = sty(style_i);
    pc.manner = pc.s->manner;
    pc.reg = pc.s->reg;
    pad_type = pc.s->pad;
    i = tirand(NA(THEMES));
    k = tirand(NA(THEMES) - 1);
    pc.th[0] = &THEMES[i];
    pc.th[1] = &THEMES[k >= i ? k + 1 : k];
    pc.grid = tirand(NA(GRIDS));
    speed_set();
    plan();
    pc.li = join ? tirand(pc.nleg - 1) : 0;      /* a power-on joins the flight at one of its legs */
    pc.c0 = c0 = pc.leg[pc.li].at;
    {
        const char *o = OPENS[pc.manner][tirand(6)];
        for (k = 0; k < 2; k++) {
            char c = o[k];
            if (!pc.s->lead && (c == 'l' || c == 'L'))
                c = c == 'L' ? 'A' : 's';
            if (k && pc.manner != MN_GRID && pc.leg[pc.li].hr == 1)
                break;                           /* (the city's first line starts in its second block) */
            pc.scr[c0 + k] = c;
        }
    }
    pc.chime_at = trand() < 0.75f ? c0 + 2 + tirand(pc.nb - c0 - 4) : -1;
    pc.last = -1;
    pc.first = 1;
    pc.cb = c0;
    pc.t0 = 0;
    pos_i = 0;
    pos_f = 0.0f;
    en_pos = 0;
    en_manner = (uint8_t)pc.manner;
    en_nlegs = (uint8_t)pc.nleg;
    for (i = 0; i < pc.nleg; i++) {
        en_route[i] = pc.leg[i].type;
        en_leg_at[i] = pc.leg[i].at;
    }
    en_leg_at[pc.nleg] = (uint8_t)pc.nb;
    for (i = 0; i < EN_NLIGHT; i++)
        EN_LIGHT[i].vel = 0;
    for (i = 0; i < EN_NTOWN; i++)
        EN_TOWN[i].len = 0;
    en_leg_i = (uint8_t)pc.li;
    en_leg = pc.leg[pc.li].type;
    en_block = (uint8_t)c0;
    en_key = (uint8_t)fkey();
    en_mode = fld()->mode;
    open_t = LEG_OPEN[en_leg];
    en_track_ms = 0;
    pstart = en_now_ms;
    en_phase = PH_FLY;
    en_tracks_played++;
    write_block();                               /* two blocks ahead, always */
    next_block();
}

/* -------------------------------------------------------------- render --- */
static int gap_left, ring_left;                  /* the close's ringing, the quiet after: samples */
static float fade = 1.0f, fade_t = 1.0f, fade_rate;
static int skipping;
static int32_t lead_in;                          /* samples of quiet before the first note */

static void quiet(void)
{
    int i;
    for (i = 0; i < NV; i++)
        vv[i].on = 0;
    for (i = 0; i < NPV; i++)
        pdv[i].on = 0;
    for (i = 0; i < NEV; i++)
        evq[i].used = 0;
    ld[0].on = ld[1].on = 0;
    bs.gate = 0;
    bs.env = 0.0f;
}
static void hush(float rel)                      /* everything the flight plays let go */
{
    int i;
    for (i = 0; i < NV; i++)
        if (vv[i].on && !vv[i].player)
            damp(&vv[i], 1.0f - tau(rel));
    pads_release(rel * 2.0f);
    ld[0].gate = 0;
    bs.gate = 0;
}
static void depart(int join)
{
    quiet();
    skipping = 0;
    fade = fade_t = 1.0f;
    gap_left = ring_left = 0;
    new_piece(join);
    lead_in = (int32_t)(EN_SR * 0.3f);
}

/* a chord missed while resting comes back with the sound */
static ev_t held_chord;
static void play_on(int on)
{
    if (on && !en_playing) {
        en_playing = 1;
        if (held_chord.nvc && en_phase == PH_FLY && pos_i > 0)
            pad_chord(held_chord.vc, held_chord.nvc, 1.2f);
    } else if (!on && en_playing) {              /* resting: the clock stops, what rings is let go */
        en_playing = 0;
        hush(0.25f);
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
                if (a == P_SPEED)
                    speed_set();
            }
            break;
        case C_STYLE: style_i = a % EN_NSTYLES; break;
        case C_PLAY: play_on(a); break;
        case C_SKIP:
            if (en_phase == PH_GAP)
                gap_left = gap_left > 4000 ? 4000 : gap_left;
            else if (!skipping) {
                skipping = 1;
                fade_t = 0.0f;
                fade_rate = 1.0f / (1.5f * EN_SR);
            }
            break;
        case C_REPEAT: en_repeat_on = (uint8_t)(a != 0); break;
        case C_SEED_HI: en_seed_base = (en_seed_base & 0xFFFFu) | ub << 16; break;
        case C_SEED_LO: en_seed_base = (en_seed_base & 0xFFFF0000u) | ub; break;
        case C_TRACK_NO:
            en_track_no = (uint32_t)a << 16 | ub;
            depart(0);
            break;
        case C_VISIT:
            en_track_no = 0;
            depart(1);
            break;
        case C_NOTE:
            if (b > 0)
                key_on(a, (float)b * (1.0f / 127.0f), -1, par[P_KEYS], PT_KEYS, 0.0f);
            else
                key_off_player(a);
            break;
        case C_PANIC: quiet(); break;
        }
    }
}

/* the cabin: steady noise in two bands, a very low hum on the key's tonic */
static struct {
    float r1[2], r2[2], m1[2], m2[2], g, h1, h2, inc, drift, dph;
} cab;

void en_init(void)
{
    int i, h, w;
    float *p = rv_buf;
    for (i = 0; i <= SN; i++)
        SINT[i] = fm_sinf(FM_TWO_PI * (float)i / (float)SN);
    for (w = 0; w < 3; w++) {                    /* saw 1/h^1.25; a quarter pulse, softened; hollow (odd, 1/h^1.6) */
        float mx = 0.0f;
        for (i = 0; i <= SN; i++) {
            float x = (float)i / (float)SN, s = 0.0f;
            for (h = 1; h <= 14; h++) {
                float a = w == 0 ? fm_powf((float)h, -1.25f)
                          : w == 1 ? fm_sinf(FM_PI * 0.27f * (float)h) * fm_powf((float)h, -1.2f)
                                   : (h & 1) ? fm_powf((float)h, -1.6f) : 0.0f;
                s += a * fm_sinf(FM_TWO_PI * x * (float)h);
            }
            WAVES[w][i] = s;
            mx = fm_maxf(mx, fm_fabsf(s));
        }
        for (i = 0; i <= SN; i++)
            WAVES[w][i] /= mx;
    }
    for (i = 0; i < P_NPARAMS; i++)
        par[i] = PARAMS[i].def;
    for (i = 0; i < RVN; i++) {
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
    for (i = 0; i < NA(rv_buf); i++)
        rv_buf[i] = 0.0f;
    for (i = 0; i < CH_N; i++)
        ch_buf[i] = 0.0f;
    for (i = 0; i < EC_N; i++)
        ec_bl[i] = ec_br[i] = 0;
    ec_w = ch_w = 0;
    rv_hp = ec_lpl = ec_lpr = 0.0f;
    pf_l[0] = pf_l[1] = pf_b[0] = pf_b[1] = pf_e = pf_et = 0.0f;
    open_ = open_t = 0.4f;
    __builtin_memset(&cab, 0, sizeof cab);
    __builtin_memset(&held_chord, 0, sizeof held_chord);
    __builtin_memset(ld, 0, sizeof ld);
    __builtin_memset(&bs, 0, sizeof bs);
    style_i = 0;
    en_repeat_on = 0;
    en_track_no = 0;
    en_tracks_played = 0;
    en_notes_played = 0;
    en_chimes = 0;
    depart(0);
    ec_len = ec_len_t;
}

/* the parts' buffers (left, right) */
static float pb[PT_N][2][BLK];
static float trem_l[BLK], trem_r[BLK], trem_ph;
static float hp_l, hp_r, lev, gsm[PT_N];
static float vu_acc_l, vu_acc_r;
static uint32_t vu_n;

static void render_voices(uint32_t n)
{
    int i, m, voices = 0, ep = 0;
    uint32_t j;
    for (i = 0; i < NV; i++)
        ep |= vv[i].on && vv[i].inst == I_EP;
    if (ep) {                                    /* the electric piano's slow pan */
        float d = 0.10f + 0.16f * pf(P_CHORUS), inc = 2.3f / EN_SR, ph = trem_ph;
        for (j = 0; j < n; j++) {
            float s = d * sn(ph);
            trem_l[j] = 1.0f + s;
            trem_r[j] = 1.0f - s;
            ph = wrap1(ph + inc);
        }
        trem_ph = ph;
    }
    for (i = 0; i < NV; i++) {
        v_t *v = &vv[i];
        float env, et, ek, gl, gr, *ol, *or_, e;
        int alive;
        if (!v->on)
            continue;
        voices++;
        for (j = 0; j < n; j++)
            vb[j] = 0.0f;
        for (m = 0; m + 1 < v->nm; m += 2) {     /* two modes at a time */
            float a1 = v->y1[m], a2 = v->y2[m], b1 = v->y1[m + 1], b2 = v->y2[m + 1];
            float ca = v->c[m], ra = v->r2[m], cb = v->c[m + 1], rb = v->r2[m + 1];
            for (j = 0; j < n; j++) {
                float ya = ca * a1 - ra * a2, yb = cb * b1 - rb * b2;
                a2 = a1;
                a1 = ya;
                b2 = b1;
                b1 = yb;
                vb[j] += ya + yb;
            }
            v->y1[m] = a1, v->y2[m] = a2, v->y1[m + 1] = b1, v->y2[m + 1] = b2;
        }
        if (m < v->nm) {
            float a1 = v->y1[m], a2 = v->y2[m], ca = v->c[m], ra = v->r2[m];
            for (j = 0; j < n; j++) {
                float ya = ca * a1 - ra * a2;
                a2 = a1;
                a1 = ya;
                vb[j] += ya;
            }
            v->y1[m] = a1, v->y2[m] = a2;
        }
        env = v->env, et = v->env_t, ek = v->env_k, gl = v->gl, gr = v->gr;
        ol = pb[v->part][0];
        or_ = pb[v->part][1];
        if (v->inst == I_EP) {                   /* the FM pair: the index falls to its floor */
            float ph = v->ph, inc = v->inc, ix = v->ix, ixd = v->ix_d, ixf = v->ix_f, amp = v->amp, ad = v->amp_d;
            for (j = 0; j < n; j++) {
                float s = (vb[j] + sn(ph + (ixf + ix) * sn(ph)) * amp);
                ph = wrap1(ph + inc);
                ix *= ixd;
                amp *= ad;
                env += (et - env) * ek;
                s *= env;
                ol[j] += s * gl * trem_l[j];
                or_[j] += s * gr * trem_r[j];
            }
            v->ph = ph, v->ix = ix, v->amp = amp;
        } else {
            for (j = 0; j < n; j++) {
                float s;
                env += (et - env) * ek;
                s = vb[j] * env;
                ol[j] += s * gl;
                or_[j] += s * gr;
            }
        }
        v->env = env;
        if (v->gate > 0) {
            v->gate -= (int32_t)n;
            if (v->gate <= 0)
                key_up(v);
        }
        v->cnt += n;
        while (v->cnt >= BLK) {
            v->cnt -= BLK;
            for (m = 0; m < v->nm; m++)
                v->lvl[m] *= v->rb[m];
        }
        e = fm_maxf(env, et);
        while (v->nm && v->lvl[v->nm - 1] * e < 5e-5f)
            v->nm--;
        alive = v->nm > 0;
        if (v->inst == I_EP)
            alive |= v->amp * e > 5e-5f;
        if (!alive)
            v->on = 0;
    }
    en_voices = (uint8_t)voices;
}

static void render_lead(uint32_t n)
{
    int i;
    uint32_t j;
    float tone = pf(P_TONE);
    for (i = 0; i < 2; i++) {
        ld_t *l = &ld[i];
        float *ol = pb[i ? PT_KEYS : PT_LIGHT][0], *or_ = pb[i ? PT_KEYS : PT_LIGHT][1];
        float gk = 1.0f - tau(0.045f), vk = 1.0f - tau(0.9f), f0, fc, F, et, ek, g = IGAIN[I_LEAD], k;
        if (!l->on)
            continue;
        et = l->gate != 0 ? l->amp : 0.0f;
        ek = 1.0f - tau(l->gate != 0 ? 0.075f : 0.28f);
        k = (float)n / EN_SR;                    /* the mute: opens in a third of a second, then half closes */
        l->fe += (l->gate != 0 ? 1.0f : 0.0f) * k * 3.0f;
        if (l->fe > 1.0f)
            l->fe += (0.999f - l->fe) * 0.2f;
        f0 = l->inc * EN_SR;
        fc = fm_minf(f0 * (1.3f + 1.6f * l->fe * (0.5f + tone)) + 260.0f, 3200.0f);
        F = 2.0f * fm_sinf(FM_PI * fc / EN_SR);
        for (j = 0; j < n; j++) {
            float s, hp, x;
            l->env += (et - l->env) * ek;
            l->inc += (l->inc_t - l->inc) * gk * 0.6f;
            l->vd += (0.0042f - l->vd) * vk;
            l->vph = wrap1(l->vph + 4.7f / EN_SR);
            x = l->inc * (1.0f + l->vd * sn(l->vph));
            l->p1 = wrap1(l->p1 + x * 1.0018f);
            l->p2 = wrap1(l->p2 + x * 0.9982f);
            s = (tbl(WAVES[0], l->p1) + tbl(WAVES[0], l->p2)) * l->env;
            hp = s - l->lo - 0.85f * l->bd;
            l->bd += F * hp;
            l->lo += F * l->bd;
            s = (l->lo * 0.8f + l->bd * 0.35f) * g;
            ol[j] += s;
            or_[j] += s;
        }
        if (l->gate > 0) {
            l->gate -= (int32_t)n;
            if (l->gate < 0)
                l->gate = 0;
        }
        if (l->gate == 0 && l->env < 1e-4f)
            l->on = 0;
    }
}

static void render_bass(uint32_t n)
{
    uint32_t j;
    float *ol = pb[PT_BASS][0], *or_ = pb[PT_BASS][1], et = bs.gate ? 1.0f : 0.0f;
    float ek = 1.0f - tau(bs.gate ? 0.045f : 0.28f), gk = 1.0f - tau(0.03f), a = onepole(190.0f + 420.0f * pf(P_TONE));
    if (!bs.gate && bs.env < 1e-4f)
        return;
    for (j = 0; j < n; j++) {
        float s;
        bs.env += (et - bs.env) * ek;
        bs.amp += (bs.amp_t - bs.amp) * gk * 0.5f;
        bs.inc += (bs.inc_t - bs.inc) * gk;
        bs.ph = wrap1(bs.ph + bs.inc);
        bs.lo += (tbl(WAVES[0], bs.ph) - bs.lo) * a;
        s = (sn(bs.ph) * 0.75f + bs.lo * 0.75f) * bs.env * bs.amp * 0.100f;
        ol[j] += s;
        or_[j] += s;
    }
    if (bs.gate > 0) {
        bs.gate -= (int32_t)n;
        if (bs.gate < 0)
            bs.gate = 0;
        bs.amp_t *= fm_expf(-(float)n / (9.0f * EN_SR));   /* a held note settles */
    }
}

static void render_pads(uint32_t n)
{
    int i, c;
    uint32_t j;
    float w = pf(P_WIDTH), tone = pf(P_TONE), sw = pf(P_SWELL), kt = (float)n / EN_SR;
    float al = 0.5f + 0.35f * w, ar = 0.5f - 0.35f * w, plv = 0.0335f, fc, F;
    const float *T = WAVES[pad_type % 3];
    static float tl[BLK], tr[BLK];
    open_ += (open_t - open_) * fm_minf(kt / 9.0f, 1.0f);
    plv *= 0.80f + 0.42f * open_;
    for (j = 0; j < n; j++)
        tl[j] = tr[j] = 0.0f;
    for (i = 0; i < NPV; i++) {
        pd_t *p = &pdv[i];
        float p1 = p->p1, p2 = p->p2, i1 = p->i1, i2 = p->i2, env = p->env, et = p->env_t, ek = p->env_k;
        float lv = plv * p->lv;
        if (!p->on)
            continue;
        for (j = 0; j < n; j++) {
            float e2, s1, s2;
            env += (et - env) * ek;
            e2 = env * env * lv;
            s1 = tbl(T, p1) * e2;
            s2 = tbl(T, p2) * e2;
            tl[j] += s1 * al + s2 * ar;
            tr[j] += s1 * ar + s2 * al;
            p1 = wrap1(p1 + i1);
            p2 = wrap1(p2 + i2);
        }
        p->p1 = p1, p->p2 = p2, p->env = env;
        if (p->line && et > 0.0f && (p->gate -= (int32_t)n) <= 0)
            pad_off(p, 1.6f);
        if (p->env_t == 0.0f && env < 1e-3f)
            p->on = 0;
    }
    pf_ph = wrap1(pf_ph + kt * 0.047f);
    pf_e += (pf_et - pf_e) * fm_minf(kt / (pf_et > 0.5f ? 1.6f : 5.0f), 1.0f);   /* a chord's swell: up, then away */
    if (pf_e > 0.85f)
        pf_et = 0.0f;
    fc = (330.0f + 1900.0f * tone * tone) * (0.75f + 0.95f * open_) * (1.0f + (0.12f + 0.25f * sw) * sn(pf_ph)) *
         (1.0f + 1.5f * sw * pf_e);
    F = 2.0f * fm_sinf(FM_PI * fm_minf(fc, 5200.0f) / EN_SR);
    for (c = 0; c < 2; c++) {
        float lo = pf_l[c], bd = pf_b[c], *in = c ? tr : tl, *o = pb[PT_PAD][c];
        for (j = 0; j < n; j++) {
            float hp = in[j] - lo - 0.95f * bd;
            bd += F * hp;
            lo += F * bd;
            o[j] += lo;
        }
        pf_l[c] = fm_flush(lo), pf_b[c] = fm_flush(bd);
    }
}

static void render_cabin(uint32_t n)
{
    int c;
    uint32_t j;
    float g, a1 = onepole(95.0f), a2 = onepole(520.0f), a3 = onepole(300.0f), kt = (float)n / EN_SR, inc;
    cab.g += ((en_playing ? 1.0f : 0.0f) - cab.g) * fm_minf(kt / 0.7f, 1.0f);
    if (cab.g < 1e-4f && !en_playing) {
        cab.g = 0.0f;
        return;
    }
    cab.dph = wrap1(cab.dph + kt * 0.021f);
    g = cab.g * (1.0f + 0.10f * sn(cab.dph)) * (en_leg == LG_CLIMB ? 1.12f : 1.0f);
    for (c = 0; c < 2; c++) {
        float r1 = cab.r1[c], r2 = cab.r2[c], m1 = cab.m1[c], m2 = cab.m2[c], *o = pb[PT_CABIN][c];
        for (j = 0; j < n; j++) {
            float x = noise();
            r1 += (x - r1) * a1;
            r2 += (r1 - r2) * a1;
            m1 += (x - m1) * a2;
            m2 += (m1 - m2) * a3;
            o[j] += (r2 * 0.36f + m2 * 0.085f + x * 0.0004f) * g;
        }
        cab.r1[c] = fm_flush(r1), cab.r2[c] = fm_flush(r2), cab.m1[c] = fm_flush(m1), cab.m2[c] = fm_flush(m2);
    }
    inc = mtof((float)in_rng(en_key, 36)) / EN_SR;   /* the engines: two tones a slow beat apart */
    if (cab.inc == 0.0f)
        cab.inc = inc;
    cab.inc += (inc - cab.inc) * fm_minf(kt / 2.5f, 1.0f);
    for (j = 0; j < n; j++) {
        float s = (sn(cab.h1) + sn(cab.h2)) * 0.0030f * g;
        cab.h1 = wrap1(cab.h1 + cab.inc);
        cab.h2 = wrap1(cab.h2 + cab.inc + 0.23f / EN_SR);
        pb[PT_CABIN][0][j] += s;
        pb[PT_CABIN][1][j] += s;
    }
}

/* the mix: the parts at their levels, the chorus on the pads and lights, the echo, the space; the bus */
static void render_mix(int32_t *out, uint32_t n, float gain)
{
    static const float RS[PT_N] = {0.46f, 0.52f, 0.05f, 0.02f, 0.45f};   /* the space's sends */
    static const float ES[PT_N] = {0.05f, 0.60f, 0.0f, 0.0f, 0.40f};     /* the echo's */
    uint32_t j;
    int k;
    float g[PT_N], rs[PT_N], es[PT_N], room = pf(P_SPACE), echo = pf(P_ECHO), chd = pf(P_CHORUS);
    float rg = 0.74f + 0.19f * room, rdamp = 0.30f + 0.32f * (1.0f - pf(P_TONE)), wet = 0.18f + 0.50f * room;
    float send = 0.18f + 0.52f * room, fb = 0.25f + 0.37f * echo, ret = 0.75f * echo;
    float hp_a = onepole(28.0f), lv_rel = tau(0.5f), lv_att = 1.0f - tau(0.003f), ea = onepole(2700.0f);
    float chi = 1.0f - 0.25f * chd, cho = 0.60f * chd, chinc = 0.37f / EN_SR, eck = 1.0f - tau(0.25f);
    float rha = onepole(130.0f);
    static const int MP[PT_N] = {P_PAD, P_LIGHTS, P_BASS, P_CABIN, -1};
    int eci = (int)ec_len;
    for (k = 0; k < PT_N; k++) {
        float t = MP[k] < 0 ? 1.0f : en_mix_gain(par[MP[k]]);
        gsm[k] += (t - gsm[k]) * 0.25f;
        if (t == 0.0f && gsm[k] < 1e-4f)
            gsm[k] = 0.0f;
        g[k] = gsm[k];
        rs[k] = RS[k] * send * g[k];
        es[k] = ES[k] * echo * g[k];
    }
    for (j = 0; j < n; j++) {
        float dl, dr, rin, ein, kl, kr, x, vol, l, r;
        float pl = pb[PT_PAD][0][j], pr = pb[PT_PAD][1][j], ml = pb[PT_LIGHT][0][j], mr = pb[PT_LIGHT][1][j];
        float bl = pb[PT_BASS][0][j], cl = pb[PT_CABIN][0][j], cr = pb[PT_CABIN][1][j];
        float yl_ = pb[PT_KEYS][0][j], yr_ = pb[PT_KEYS][1][j];
        float sm = ml + mr, sp = pl + pr, sk = yl_ + yr_;
        rin = sm * rs[PT_LIGHT] + sp * rs[PT_PAD] + 2.0f * bl * rs[PT_BASS] + (cl + cr) * rs[PT_CABIN] + sk * rs[PT_KEYS];
        ein = sm * es[PT_LIGHT] + sp * es[PT_PAD] + sk * es[PT_KEYS];
        kl = ml * g[PT_LIGHT] + pl * g[PT_PAD] + yl_;
        kr = mr * g[PT_LIGHT] + pr * g[PT_PAD] + yr_;
        {
            float d1, d2, rd, fr_, a, b, sh;
            int ri;
            ch_buf[ch_w] = (kl + kr) * 0.5f;
            sh = 9.0f * sn(ch_ph2);
            d1 = 330.0f + 150.0f * sn(ch_ph) + sh;
            d2 = 330.0f + 150.0f * sn(wrap1(ch_ph + 0.33f)) - sh;
            ch_ph = wrap1(ch_ph + chinc);
            ch_ph2 = wrap1(ch_ph2 + 5.1f / EN_SR);
            rd = (float)ch_w - d1 + (float)CH_N;
            ri = (int)rd;
            fr_ = rd - (float)ri;
            a = ch_buf[ri & (CH_N - 1)] + (ch_buf[(ri + 1) & (CH_N - 1)] - ch_buf[ri & (CH_N - 1)]) * fr_;
            rd = (float)ch_w - d2 + (float)CH_N;
            ri = (int)rd;
            fr_ = rd - (float)ri;
            b = ch_buf[ri & (CH_N - 1)] + (ch_buf[(ri + 1) & (CH_N - 1)] - ch_buf[ri & (CH_N - 1)]) * fr_;
            ch_w = (ch_w + 1) & (CH_N - 1);
            dl = kl * chi + a * cho;
            dr = kr * chi + b * cho;
        }
        dl += bl * g[PT_BASS] + cl * g[PT_CABIN];
        dr += bl * g[PT_BASS] + cr * g[PT_CABIN];
        /* the echo: ping-pong, darker each time round */
        {
            int ri = (ec_w - eci) & (EC_N - 1);
            float el = (float)ec_bl[ri] * (1.0f / 8192.0f), er = (float)ec_br[ri] * (1.0f / 8192.0f);
            ec_lpl += (el - ec_lpl) * ea;
            ec_lpr += (er - ec_lpr) * ea;
            x = fm_clampf((ein * 0.5f + ec_lpr * fb) * 8192.0f, -32767.0f, 32767.0f);
            ec_bl[ec_w] = (int16_t)x;
            x = fm_clampf(ec_lpl * fb * 8192.0f, -32767.0f, 32767.0f);
            ec_br[ec_w] = (int16_t)x;
            ec_w = (ec_w + 1) & (EC_N - 1);
            dl += el * ret;
            dr += er * ret;
            rin += (el + er) * 0.22f * send;
        }
        /* the space */
        {
            float in, y0, y1, y2, y3, y4, y5, sum;
            float *b0 = &rv_d[0][rv_p[0]], *b1 = &rv_d[1][rv_p[1]], *b2 = &rv_d[2][rv_p[2]], *b3 = &rv_d[3][rv_p[3]],
                  *b4 = &rv_d[4][rv_p[4]], *b5 = &rv_d[5][rv_p[5]];
            int i;
            rv_hp += (rin - rv_hp) * rha;        /* nothing low into it */
            in = rin - rv_hp;
            for (i = 0; i < 3; i++) {
                float *d = &ap_d[i][ap_p[i]], v = *d, w = in + 0.62f * v;
                *d = w;
                in = v - 0.62f * w;
                if (++ap_p[i] >= AP_N[i])
                    ap_p[i] = 0;
            }
            y0 = *b0, y1 = *b1, y2 = *b2, y3 = *b3, y4 = *b4, y5 = *b5;
            sum = (y0 + y1 + y2 + y3 + y4 + y5) * (1.0f / 3.0f);
#define LINE(b, y, i, s)                                                                                           \
    rv_lp[i] += ((y - sum) * rg - rv_lp[i]) * (1.0f - rdamp);                                                      \
    *b = rv_lp[i] s in * 0.42f;                                                                                    \
    if (++rv_p[i] >= RV_N[i])                                                                                      \
        rv_p[i] = 0
            LINE(b0, y0, 0, +);
            LINE(b1, y1, 1, -);
            LINE(b2, y2, 2, +);
            LINE(b3, y3, 3, +);
            LINE(b4, y4, 4, -);
            LINE(b5, y5, 5, -);
#undef LINE
            dl += (y0 + y2 * 0.8f - y4 * 0.8f) * wet;
            dr += (y1 + y3 * 0.8f - y5 * 0.8f) * wet;
        }
        /* the bus */
        fade = fade < fade_t ? fm_minf(fade + fade_rate, fade_t) : fm_maxf(fade - fade_rate, fade_t);
        l = dl * fade;
        r = dr * fade;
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
    ec_len += (ec_len_t - ec_len) * fm_minf((float)n * eck, 1.0f);
    ec_lpl = fm_flush(ec_lpl), ec_lpr = fm_flush(ec_lpr);
    rv_hp = fm_flush(rv_hp);
    for (k = 0; k < RVN; k++)
        rv_lp[k] = fm_flush(rv_lp[k]);
}

static void fire(ev_t *e)
{
    int32_t g = (int32_t)((float)e->dur * spt);
    switch (e->type) {
    case E_KEY:
        key_on(e->note, e->vel, g < 600 ? 600 : g, e->inst, e->part, e->pan);
        if (e->inst == I_CHIME) {
            en_chimes++;
            en_chime_ms = en_now_ms ? en_now_ms : 1u;
        }
        break;
    case E_CHORD:
        en_chord_pcs = e->pcs;
        en_chord_root = e->root;
        pad_chord(e->vc, e->nvc, e->vel);
        held_chord = *e;
        break;
    case E_LINE: pad_line(e->note, g); break;
    case E_BASS:
        bs.inc_t = mtof((float)e->note) / EN_SR;
        if (bs.env < 0.03f) {
            bs.inc = bs.inc_t;
            bs.amp = e->vel;
        }
        bs.amp_t = e->vel;
        bs.gate = g < 600 ? 600 : g;
        break;
    default:                                     /* a block begins */
        en_block = e->note;
        en_key = e->root;
        en_mode = e->inst;
        en_leg_i = e->nvc;
        en_leg = en_route[e->nvc % EN_MAXLEG];
        open_t = e->vel;
        break;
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
    float gain;
    drain();
    gain = (float)gain_q12 * (1.0f / 4096.0f) * 2.0f * fm_db2lin(pc.s->trim);
    while (n) {
        uint32_t k = n > BLK ? BLK : n, j;
        int i, run = 0, p;
        if (en_playing) {
            if (en_phase == PH_GAP) {
                if (gap_left <= 0)
                    depart(0);
                else if ((int)k > gap_left)
                    k = (uint32_t)gap_left;
            } else if (skipping && fade < 0.002f) {   /* skipped: faded out, a short quiet */
                quiet();
                skipping = 0;
                fade = fade_t = 1.0f;
                en_phase = PH_GAP;
                gap_left = (int)(EN_SR * 1.0f);
            } else if (en_phase == PH_END) {
                if (ring_left <= 0) {            /* the last chord has rung: let go, the cabin alone */
                    hush(1.2f);
                    en_phase = PH_GAP;
                    gap_left = (int)(EN_SR * 6.0f);
                } else {
                    ring_left -= (int)k;
                }
            }
            if (en_phase == PH_FLY) {
                if (lead_in > 0) {
                    k = (int32_t)k > lead_in ? (uint32_t)lead_in : k;
                    lead_in -= (int32_t)k;
                } else
                    run = 1;
            }
        }
        if (run) {
            float best;
            int32_t to;
            if (!pc.end && pos_i >= pc.t0)       /* the block written last begins: write the next */
                next_block();
            if (pc.end && pos_i >= pc.end) {
                en_phase = PH_END;
                ring_left = (int)(EN_SR * 5.0f);
                run = 0;
            }
            best = (float)k;
            for (i = 0; run && i < NEV; i++)     /* events due now fire; the chunk ends at the next one */
                if (evq[i].used) {
                    float w;
                    to = evq[i].tick - pos_i;
                    if (to <= 0) {
                        fire(&evq[i]);
                        evq[i].used = 0;
                    } else if (to < 4096 && (w = ((float)to - pos_f) * spt) < best)
                        best = w;
                }
            if (best < (float)k)
                k = (uint32_t)best + 1u;
        }
        if (k > n)
            k = n;
        if (k == 0)
            k = 1;
        if (run) {                               /* the clock */
            int32_t w;
            pos_f += (float)k / spt;
            w = (int32_t)pos_f;
            pos_i += w;
            pos_f -= (float)w;
            en_pos = pos_i;
        }
        if (en_playing && en_phase == PH_GAP)
            gap_left -= (int)k;
        clock_ms(k);
        if (en_playing && en_phase != PH_GAP)    /* the flight's time: held while resting */
            en_track_ms = en_now_ms - pstart;
        else
            pstart = en_now_ms - en_track_ms;
        for (p = 0; p < PT_N; p++)
            for (j = 0; j < k; j++)
                pb[p][0][j] = pb[p][1][j] = 0.0f;
        render_voices(k);
        render_lead(k);
        render_bass(k);
        render_pads(k);
        render_cabin(k);
        render_mix(out, k, gain);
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
