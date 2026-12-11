/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * CLOCK SHOP: ashtonwallen, 2026 */
/* The instrument (clock.h). One compilation unit, -O2. The command queue and the render's shape are AMB-1's (by way
 * of FELT PIANO, CAVE and GLASS HARP). */
#include "clock.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")

const char *const EN_NOTE_NAME[12] = {"C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Clocks", 0, 100, 80},  {"Phase", 0, 100, 45},  {"Chimes", 0, 2, 2},    {"Boxes", 0, 100, 50},
    {"Room", 0, 100, 55},    {"Tone", 0, 100, 55},   {"Wind", 0, 100, 50},   {"Touch", 0, 100, 70},
    {"Start", 0, 24, 22},
    {"Ticks", 0, 100, EN_MIX0}, {"Chimes", 0, 100, EN_MIX0}, {"Boxes", 0, 100, EN_MIX0}, {"Room", 0, 100, 52},
};
const en_param_t *en_param_info(int i) { return (i >= 0 && i < P_NPARAMS) ? &PARAMS[i] : &PARAMS[0]; }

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

/* a mix level: (v / 80)^3, so 80 is 0 dB, 100 about +5.8 dB, 40 -18 dB, 0 off */
float en_mix_gain(int v)
{
    float r = (float)(v < 0 ? 0 : v > 100 ? 100 : v) * (1.0f / (float)EN_MIX0);
    return v == EN_MIX0 ? 1.0f : r * r * r;
}
void en_time_text(int m, char *buf)              /* "9:41 pm", "12:05 am" */
{
    int h = (m / 60) % 24, h12 = h % 12 ? h % 12 : 12, mm = m % 60;
    buf = put_u(buf, (uint32_t)h12);
    *buf++ = ':';
    *buf++ = (char)('0' + mm / 10);
    *buf++ = (char)('0' + mm % 10);
    put_s(buf, h < 12 ? " am" : " pm");
}
void en_param_text(int i, int v, char *buf)
{
    if (i == P_CHIMES) {
        put_s(buf, v <= 0 ? "Hours" : v == 1 ? "Halves" : "Quarters");
    } else if (i == P_START) {                   /* the time at power-on: as left, or an hour */
        if (v <= EN_START_LEFT)
            put_s(buf, "As left");
        else {
            int h = (v - 1) % 24, h12 = h % 12 ? h % 12 : 12;
            put_s(put_u(buf, (uint32_t)h12), h < 12 ? " am" : " pm");
        }
    } else if ((i == P_BOXES || i == P_WIND) && v == 0) {
        put_s(buf, i == P_WIND ? "Never" : "None");
    } else if (i == P_TOUCH && v == 0) {
        put_s(buf, "Off");
    } else if (i >= P_MTICK && i <= P_MROOM) {   /* the mix: in dB */
        float db;
        int d;
        if (v <= 0) {
            put_s(buf, "Off");
            return;
        }
        db = 60.0f * 0.30103f * fm_log2f((float)v * (1.0f / (float)EN_MIX0));
        d = (int)(db < 0.0f ? db - 0.5f : db + 0.5f);
        if (d > 0)
            *buf++ = '+';
        else if (d < 0)
            *buf++ = '-';
        put_s(put_u(buf, (uint32_t)(d < 0 ? -d : d)), " dB");
    } else {
        put_u(buf, (uint32_t)(v < 0 ? 0 : v));
    }
}

/* -------------------------------------------------------------- chimes --- */
/* A chime: its bells (semitones above the shop's tonic, highest first), its changes (rows of bells), the beats of
 * each note in a change (the last includes the rest after it) and the changes each quarter plays (index 0: the hour;
 * 255 ends a list). All real idioms: Westminster's five changes in their order; rows rung on five bells (rounds,
 * Queens, Tittums, Kings, back rounds) in a pentatonic ring; ting-tang (two bells, once a quarter); and quarter
 * tunes that grow, a phrase a quarter, to the whole tune at the hour. No semitone between any two bells: they ring
 * into each other */
enum { CH_WEST, CH_DOUBLES, CH_TINGTANG, CH_MINOR4, CH_GROW1, CH_GROW2, CH_HOURS, CH_N };
typedef struct {
    uint8_t nb, len, nchg;
    int8_t bell[6];
    uint8_t chg[5][5];
    uint8_t rhy[5];
    uint8_t q[4][6];
    const char *name;
} chime_t;
#define E_ 255
static const chime_t CHIMES[CH_N] = {
    {4, 4, 5, {4, 2, 0, -5}, {{0, 1, 2, 3}, {2, 0, 1, 3}, {2, 1, 0, 2}, {0, 2, 1, 3}, {3, 1, 0, 2}}, {1, 1, 1, 3},
     {{1, 2, 3, 4, E_}, {0, E_}, {1, 2, E_}, {3, 4, 0, E_}}, "Westminster"},
    {5, 5, 5, {9, 7, 4, 2, 0}, {{0, 1, 2, 3, 4}, {0, 2, 4, 1, 3}, {0, 3, 1, 4, 2}, {4, 2, 0, 1, 3}, {4, 3, 2, 1, 0}},
     {1, 1, 1, 1, 2}, {{4, 3, 2, 1, 0, E_}, {1, 0, E_}, {2, 1, 0, E_}, {3, 2, 1, 0, E_}}, "rung on five bells"},
    {2, 2, 1, {4, 0}, {{0, 1}}, {1, 2}, {{0, 0, 0, 0, E_}, {0, E_}, {0, 0, E_}, {0, 0, 0, E_}}, "ting-tang"},
    {4, 4, 5, {7, 5, 3, 0}, {{0, 1, 2, 3}, {3, 2, 1, 0}, {1, 2, 0, 3}, {2, 0, 1, 3}, {3, 1, 0, 2}}, {1, 1, 1, 3},
     {{2, 3, 4, 0, E_}, {0, E_}, {2, 3, E_}, {4, 1, 0, E_}}, "minor quarters"},
    {6, 4, 4, {12, 9, 7, 4, 2, 0}, {{0, 1, 2, 3}, {2, 1, 3, 4}, {3, 2, 4, 1}, {2, 3, 4, 5}}, {1, 1, 1, 3},
     {{0, 1, 2, 3, E_}, {0, E_}, {0, 1, E_}, {0, 1, 2, E_}}, "growing quarters"},
    {6, 4, 4, {12, 9, 7, 4, 2, 0}, {{1, 2, 3, 2}, {0, 1, 2, 4}, {3, 2, 1, 0}, {1, 3, 4, 5}}, {1, 1, 1, 3},
     {{0, 1, 2, 3, E_}, {0, E_}, {0, 1, E_}, {0, 1, 2, E_}}, "growing quarters"},
    {0, 0, 0, {0}, {{0}}, {1}, {{E_}, {E_}, {E_}, {E_}}, "hours only"},
};

/* --------------------------------------------------------------- tunes --- */
/* The music boxes' tunes: original, in the old music-box manner. A melody (semitones above the tonic, eighths), a
 * chord a bar (its root above the tonic and its quality), the metre (eighths a bar). The box adds the bass on the
 * bar's first beat and the chord's fifth and third through the bar; the tests check every melody note on a beat
 * that matters is in its chord */
#define MJ(r) ((uint8_t)(r))
#define MN(r) ((uint8_t)((r) | 0x10))
#define D7(r) ((uint8_t)((r) | 0x20))
#define TE 127
enum { T_WALTZ, T_AIR, T_SIX8, T_CARIL, T_POLKA, T_MINW, T_N };
typedef struct {
    uint8_t bar, six8, nbars, reps;              /* eighths a bar; a 6/8 lilt; bars; times through */
    const uint8_t *chords;
    const int8_t *mel;
    const char *name;
} tune_t;
static const uint8_t C_WALTZ[] = {MJ(0), D7(7), MJ(5), MJ(0), MJ(0), MN(2), D7(7), MJ(7),
                                  MJ(0), D7(7), MJ(5), MJ(0), MJ(5), MJ(0), D7(7), MJ(0)};
static const int8_t M_WALTZ[] = {4, 2, 7, 2, 12, 2,  11, 4, 7, 2,  9, 2, 12, 2, 9, 2,  7, 6,
                                 4, 2, 7, 2, 12, 2,  14, 4, 12, 2,  11, 2, 9, 2, 11, 2,  7, 6,
                                 4, 2, 7, 2, 12, 2,  11, 4, 7, 2,  9, 2, 12, 2, 9, 2,  7, 2, 4, 2, 7, 2,
                                 9, 2, 12, 2, 17, 2,  16, 4, 12, 2,  14, 2, 11, 2, 7, 2,  12, 6, TE};
static const uint8_t C_AIR[] = {MJ(0), MJ(5), MJ(0), D7(7), MJ(0), MJ(5), D7(7), MJ(0)};
static const int8_t M_AIR[] = {12, 3, 11, 1, 12, 2, 7, 2,  9, 3, 7, 1, 9, 2, 12, 2,  7, 4, 4, 2, 7, 2,
                               11, 2, 9, 2, 7, 4,  12, 3, 11, 1, 12, 2, 16, 2,  17, 3, 16, 1, 17, 2, 12, 2,
                               14, 4, 11, 4,  12, 8, TE};
static const uint8_t C_SIX8[] = {MN(0), MN(5), D7(7), MN(0), MN(0), MN(5), D7(7), MN(0)};
static const int8_t M_SIX8[] = {7, 2, 12, 1, 15, 2, 12, 1,  17, 3, 12, 2, 15, 1,  14, 2, 11, 1, 7, 2, 11, 1,  12, 6,
                                15, 2, 19, 1, 24, 2, 19, 1,  20, 3, 17, 2, 15, 1,  14, 2, 17, 1, 11, 2, 14, 1,
                                12, 6, TE};
static const uint8_t C_CARIL[] = {MN(0), MJ(5), MN(0), MN(7), MN(0), MJ(5), MJ(10), MN(0)};
static const int8_t M_CARIL[] = {0, 2, 3, 2, 7, 2, 12, 2,  9, 4, 12, 2, 5, 2,  3, 2, 2, 2, 0, 2, 3, 2,  7, 8,
                                 7, 2, 12, 2, 15, 2, 12, 2,  9, 2, 12, 2, 5, 4,  5, 2, 2, 2, -2, 2, 2, 2,  0, 8, TE};
static const uint8_t C_POLKA[] = {MJ(0), MJ(0), D7(7), D7(7), D7(7), D7(7), MJ(0), MJ(0),
                                  MJ(0), MJ(0), MJ(5), MJ(5), MJ(0), D7(7), D7(7), MJ(0)};
static const int8_t M_POLKA[] = {12, 1, 7, 1, 4, 1, 7, 1,  12, 2, 16, 2,  14, 1, 11, 1, 7, 1, 11, 1,  14, 2, 19, 2,
                                 17, 1, 16, 1, 14, 1, 12, 1,  11, 2, 14, 2,  12, 1, 16, 1, 19, 1, 16, 1,  12, 4,
                                 16, 1, 14, 1, 12, 1, 16, 1,  19, 2, 16, 2,  17, 1, 21, 1, 17, 1, 12, 1,  9, 2, 12, 2,
                                 7, 1, 12, 1, 16, 1, 12, 1,  14, 2, 11, 2,  14, 1, 17, 1, 11, 1, 14, 1,  12, 4, TE};
static const uint8_t C_MINW[] = {MN(0), MN(0), MN(5), D7(7), MJ(8), MN(5), D7(7), MN(0)};
static const int8_t M_MINW[] = {7, 2, 12, 2, 15, 2,  19, 4, 15, 2,  17, 2, 20, 2, 17, 2,  19, 6,
                                15, 2, 20, 2, 24, 2,  20, 4, 17, 2,  14, 2, 11, 2, 7, 2,  12, 6, TE};
static const tune_t TUNES[T_N] = {
    {6, 0, 16, 1, C_WALTZ, M_WALTZ, "waltz"},
    {8, 0, 8, 2, C_AIR, M_AIR, "air"},
    {6, 1, 8, 2, C_SIX8, M_SIX8, "barcarolle"},
    {8, 0, 8, 2, C_CARIL, M_CARIL, "carillon air"},
    {4, 0, 16, 1, C_POLKA, M_POLKA, "polka"},
    {6, 0, 8, 2, C_MINW, M_MINW, "minor waltz"},
};

/* -------------------------------------------------------------- shops --- */
/* A clock: its place on the wall (the screen), its tick in ms (half its pendulum's swing), its tick's and tock's
 * notes (semitones above the tonic: root, second, fifth or sixth in a major key; root, fourth, fifth or seventh in
 * a minor one), what it is made of, its level, and its strike (semitones above the tonic: a chord tone; NS none, CU
 * the cuckoo). The first is the chiming clock: it never runs down */
enum { M_WOOD, M_BRASS, M_TINY, M_IRON };
enum { V_ROD, V_BELL, V_GONG };
enum { MODE_MAJ, MODE_MIN, MODE_DOR };
#define NS (-128)
#define CU 100
typedef struct {
    uint8_t slot;
    uint16_t ms;
    int8_t tick, tock;
    uint8_t mat, lvl;
    int8_t strike;
} clockdef_t;
typedef struct {
    const char *name;
    int8_t v[P_NSTYLE];
    uint8_t tonic, mode;                         /* MIDI; MODE_* */
    uint8_t chime, cvoice;                       /* CH_*, V_* */
    int8_t coct;                                 /* the chime's bells: semitones above the tonic */
    uint8_t cbeat;                               /* the chime's beat, 10 ms */
    uint8_t bimbam;                              /* the hour struck as bim-bam (two bells a stroke) */
    uint8_t carillon;                            /* a carillon clock: its tune + 1 (0 none) */
    uint8_t carbox;                              /* the boxes are the carillon's (no music box) */
    uint8_t tunes[3];                            /* the music box's tunes + 1 */
    int8_t boct;                                 /* the boxes' melody: semitones above the tonic */
    uint8_t bpm;                                 /* the boxes' tempo (crotchets) */
    uint8_t climate;                             /* how rainy, % */
    uint8_t wall;                                /* the wallpaper (the screen) */
    uint8_t nc;
    clockdef_t c[EN_NCLOCK];
} shop_t;

static const shop_t SHOPS[EN_NSTYLES] = {
    /* Clk Pha Chi Box Roo Ton Win */
    {"Mainspring", {80, 45, 2, 50, 55, 55, 50}, 64, MODE_MAJ, CH_WEST, V_ROD, 0, 66, 0, 0, 0, {T_WALTZ + 1, T_AIR + 1, 0},
     0, 76, 25, 0, 6,
     {{0, 1000, -12, -17, M_WOOD, 80, -24}, {4, 1500, 7, 2, M_BRASS, 50, -17}, {1, 750, 0, -5, M_WOOD, 65, -8},
      {5, 500, 12, 7, M_BRASS, 45, -5}, {3, 667, 9, 2, M_WOOD, 55, NS}, {6, 250, 19, 24, M_BRASS, 28, 4}}},
    {"Ting Tang", {90, 30, 2, 55, 40, 65, 45}, 70, MODE_MAJ, CH_TINGTANG, V_BELL, 0, 55, 0, 0, 0,
     {T_POLKA + 1, T_AIR + 1, 0}, 0, 92, 10, 1, 6,
     {{5, 400, 0, -5, M_BRASS, 55, -12}, {6, 250, 7, 12, M_BRASS, 32, 4}, {1, 600, -12, -17, M_WOOD, 70, -5},
      {3, 300, 9, 2, M_WOOD, 45, NS}, {7, 200, 19, 24, M_TINY, 22, NS}, {0, 1200, -24, -17, M_WOOD, 70, -24}}},
    {"Tittums", {100, 25, 2, 50, 55, 60, 50}, 65, MODE_MAJ, CH_DOUBLES, V_BELL, 12, 30, 0, T_AIR + 1, 0,
     {T_WALTZ + 1, T_POLKA + 1, 0}, 0, 80, 35, 2, 5,
     {{0, 900, -12, -5, M_WOOD, 75, -24}, {1, 600, 0, -5, M_WOOD, 60, -12}, {3, 450, 7, 2, M_WOOD, 55, -8},
      {5, 360, 14, 9, M_WOOD, 45, 0}, {4, 1800, -10, -17, M_BRASS, 45, 4}}},
    {"Pinecone Weights", {85, 40, 2, 55, 45, 50, 50}, 67, MODE_MAJ, CH_TINGTANG, V_ROD, 0, 60, 0, 0, 0,
     {T_WALTZ + 1, T_POLKA + 1, 0}, 0, 80, 20, 3, 5,
     {{5, 750, 0, -5, M_BRASS, 45, -12}, {2, 500, 7, 0, M_WOOD, 70, CU}, {1, 1000, -12, -5, M_WOOD, 65, -17},
      {0, 1500, -24, -17, M_WOOD, 70, -24}, {3, 375, 9, 14, M_WOOD, 40, NS}}},
    {"Rack Strike", {80, 50, 2, 40, 75, 40, 55}, 57, MODE_MIN, CH_MINOR4, V_ROD, 0, 85, 0, 0, 0,
     {T_SIX8 + 1, T_MINW + 1, 0}, 12, 66, 70, 4, 5,
     {{0, 1200, -12, -17, M_WOOD, 80, -24}, {4, 1800, 7, 0, M_BRASS, 50, -12}, {1, 900, 5, 0, M_WOOD, 55, -5},
      {5, 600, 10, 5, M_BRASS, 40, 3}, {3, 1600, 12, 7, M_WOOD, 40, 7}}},
    {"Hairspring", {90, 40, 2, 75, 45, 65, 45}, 66, MODE_MAJ, CH_GROW1, V_BELL, 12, 42, 0, 0, 0,
     {T_AIR + 1, T_POLKA + 1, T_WALTZ + 1}, 0, 84, 15, 5, 5,
     {{6, 400, 12, 7, M_BRASS, 40, 0}, {7, 200, 24, 19, M_TINY, 22, NS}, {3, 300, 14, 9, M_WOOD, 35, 4},
      {5, 600, 0, 7, M_BRASS, 45, 7}, {1, 800, -12, -5, M_WOOD, 55, -12}}},
    {"Fusee Chain", {100, 45, 2, 30, 80, 45, 40}, 61, MODE_MAJ, CH_WEST, V_ROD, 0, 90, 0, 0, 0, {T_AIR + 1, 0, 0}, 12,
     60, 40, 6, 4,
     {{0, 1000, -12, -17, M_WOOD, 80, -24}, {4, 2000, 7, 0, M_BRASS, 45, -17}, {5, 1500, 2, -5, M_BRASS, 40, -8},
      {1, 750, -5, -10, M_WOOD, 45, NS}}},
    {"Deadbeat", {100, 80, 2, 45, 60, 50, 50}, 55, MODE_MIN, CH_MINOR4, V_BELL, 12, 60, 0, 0, 0,
     {T_MINW + 1, T_SIX8 + 1, 0}, 12, 70, 50, 7, 5,
     {{4, 1000, 12, 7, M_BRASS, 55, -12}, {0, 1000, 0, -5, M_WOOD, 70, -5}, {1, 1000, 17, 12, M_WOOD, 55, 3},
      {3, 500, 22, 19, M_WOOD, 40, 7}, {5, 1000, 10, 5, M_BRASS, 40, NS}}},
    {"Verge and Foliot", {100, 40, 0, 50, 85, 40, 55}, 50, MODE_DOR, CH_HOURS, V_BELL, 0, 60, 0, T_CARIL + 1, 1,
     {T_CARIL + 1, 0, 0}, 12, 66, 55, 8, 4,
     {{0, 2000, 0, 7, M_IRON, 70, -12}, {4, 1333, 12, 5, M_IRON, 50, -5}, {1, 1000, 14, 7, M_WOOD, 50, 0},
      {5, 667, 19, 12, M_BRASS, 35, NS}}},
    {"Count Wheel", {85, 45, 2, 50, 60, 55, 50}, 56, MODE_MAJ, CH_DOUBLES, V_ROD, 12, 38, 1, 0, 0,
     {T_WALTZ + 1, T_POLKA + 1, 0}, 12, 78, 30, 9, 5,
     {{4, 1000, 12, 7, M_BRASS, 50, 0}, {1, 800, 0, -5, M_WOOD, 60, -12}, {0, 1250, -12, -5, M_WOOD, 70, -5},
      {3, 500, 14, 19, M_WOOD, 40, 4}, {6, 625, 24, 19, M_BRASS, 30, NS}}},
    {"Lantern Pinion", {100, 50, 2, 55, 55, 55, 55}, 60, MODE_MAJ, CH_WEST, V_BELL, 12, 60, 0, T_AIR + 1, 0,
     {T_WALTZ + 1, T_AIR + 1, T_POLKA + 1}, 12, 80, 20, 10, 8,
     {{0, 1000, -12, -5, M_WOOD, 75, -24}, {2, 500, 7, 2, M_WOOD, 60, CU}, {4, 1500, 7, 0, M_BRASS, 45, -17},
      {1, 750, 0, -5, M_WOOD, 55, -8}, {5, 600, 14, 9, M_BRASS, 40, -5}, {3, 667, 12, 7, M_WOOD, 40, 4},
      {6, 300, 19, 24, M_BRASS, 28, 12}, {7, 200, 26, 31, M_TINY, 18, NS}}},
    {"Warning Wheel", {80, 50, 2, 45, 65, 45, 50}, 63, MODE_MAJ, CH_GROW2, V_ROD, 0, 62, 0, 0, 0,
     {T_AIR + 1, T_WALTZ + 1, 0}, 12, 70, 85, 11, 5,
     {{0, 1100, -12, -5, M_WOOD, 75, -24}, {1, 825, 0, -5, M_WOOD, 55, -17}, {4, 1650, 7, 2, M_BRASS, 45, -8},
      {5, 550, 9, 14, M_BRASS, 35, 0}, {6, 275, 19, 12, M_TINY, 22, NS}}},
};
static const shop_t *sh(int i) { return &SHOPS[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return sh(i)->name; }
const char *en_style_chime(int i) { return CHIMES[sh(i)->chime].name; }
const char *en_style_mode(int i) { return sh(i)->mode == MODE_MIN ? "minor" : sh(i)->mode == MODE_DOR ? "Dorian" : "major"; }
int en_style_tonic(int i) { return sh(i)->tonic; }
int en_style_wall(int i) { return sh(i)->wall; }
int en_style_nclock(int i) { return sh(i)->nc; }
int en_style_slot(int i, int k) { return k >= 0 && k < sh(i)->nc ? sh(i)->c[k].slot : -1; }
int en_style_cuckoo(int i)
{
    int k;
    for (k = 0; k < sh(i)->nc; k++)
        if (sh(i)->c[k].strike == CU)
            return 1;
    return 0;
}
int en_style_carillon(int i) { return sh(i)->carillon != 0; }
int en_style_carbox(int i) { return sh(i)->carbox != 0; }
void en_style_recipe(int i, int16_t *par)
{
    int k;
    for (k = 0; k < P_NSTYLE; k++)
        par[k] = sh(i)->v[k];
}
static const uint8_t SCALE[3][7] = {{0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 8, 10}, {0, 2, 3, 5, 7, 9, 10}};
int en_scale_has(int style, int pc)
{
    int k, rel = ((pc - sh(style)->tonic) % 12 + 12) % 12;
    for (k = 0; k < 7; k++)
        if (SCALE[sh(style)->mode][k] == rel)
            return 1;
    return sh(style)->mode == MODE_MIN && rel == 11;   /* (the minor's raised seventh, in its dominant) */
}

uint32_t en_hash(uint32_t base, uint32_t no)
{
    uint32_t h = base ^ (no * 0x9E3779B9u);
    h ^= h >> 16;
    h *= 0x7FEB352Du;
    h ^= h >> 15;
    h *= 0x846CA68Bu;
    h ^= h >> 16;
    return h ? h : 1u;
}

/* ------------------------------------------------------------ commands --- */
enum { C_SET, C_STYLE, C_WORLD, C_TIME, C_PLAY, C_BOX, C_FF, C_EVENT, C_NOTE, C_PANIC };
#define QN 64u
static uint32_t q[QN];
static volatile uint32_t q_w, q_r;
static const en_world_t *volatile world_in;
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
void en_world_put(const en_world_t *w)
{
    world_in = w;
    BARRIER();
    post(C_WORLD, 0, 0);
}
void en_time(int minutes, int sec) { post(C_TIME, sec, minutes); }
void en_play(int on) { post(C_PLAY, on, 0); }
void en_box(void) { post(C_BOX, 0, 0); }
void en_ff(int minutes) { post(C_FF, 0, minutes); }
void en_event(int kind) { post(C_EVENT, kind, 0); }
void en_note(int note, int vel) { post(C_NOTE, note, vel); }
void en_panic(void) { post(C_PANIC, 0, 0); }

/* -------------------------------------------------------------- state --- */
volatile uint8_t en_playing, en_style_i, en_tod_sec, en_cuckoo, en_carillon, en_chiming, en_voices;
volatile uint16_t en_tod;
volatile float en_rain, en_comb, en_vu_l, en_vu_r;
volatile uint8_t en_going[EN_NCLOCK], en_tick_side[EN_NCLOCK];
volatile float en_swing[EN_NCLOCK], en_ring[EN_NCLOCK];
volatile uint32_t en_tick_ms[EN_NCLOCK];
volatile uint16_t en_tick_per[EN_NCLOCK];
volatile int8_t en_bell_pc = -1;
volatile uint32_t en_now_ms, en_last_note_ms, en_notes_played, en_ticks, en_strikes, en_quarters, en_boxes_played;
#ifdef EN_HOST
void (*en_dbg_note)(uint32_t ms, int cents, float vel, int role, int clock);
void (*en_dbg_chord)(uint32_t ms, int root_pc, int quality, int bar);
void (*en_dbg_event)(uint32_t ms, int kind, const char *what);
#define DBG_EVENT(k, s)                                                                                           \
    do {                                                                                                           \
        if (en_dbg_event)                                                                                          \
            en_dbg_event(en_now_ms, (k), (s));                                                                     \
    } while (0)
#define DBG_NOTE(c, v, r, g)                                                                                       \
    do {                                                                                                           \
        if (en_dbg_note)                                                                                           \
            en_dbg_note(en_now_ms, (c), (v), (r), (g));                                                            \
    } while (0)
#else
#define DBG_EVENT(k, s) ((void)0)
#define DBG_NOTE(c, v, r, g) ((void)0)
#endif

static int16_t par[P_NPARAMS];
static int style_i;
static const shop_t *S = &SHOPS[0];
static en_world_t W;                             /* the world playing (the render's) */
static en_world_t WP;                            /* its copy for the UI */
static volatile uint32_t wp_seq;
static uint32_t rng = 0x9E3779B9u, nrng = 0x2545F491u, nrng2 = 0x1B873593u;
static uint32_t ms_rem;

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
static int irand(int n) { return n > 0 ? (int)((xs(&rng) >> 8) % (uint32_t)n) : 0; }
static int wrand(en_world_t *w, int n) { return n > 0 ? (int)((xs(&w->rng) >> 8) % (uint32_t)n) : 0; }
static inline float noise(uint32_t *s) { return (float)(int32_t)xs(s) * (1.0f / 2147483648.0f); }
static float pf(int p) { return (float)par[p] * 0.01f; }

static inline float mtof(float m) { return 440.0f * fm_exp2f((m - 69.0f) * (1.0f / 12.0f)); }
static inline float tau(float sec) { return fm_expf(-1.0f / (sec * EN_SR)); }
static inline float onepole(float fc) { return 1.0f - fm_expf(-FM_TWO_PI * fc / EN_SR); }

#define BLK 64
static float bufl[BLK], bufr[BLK], rvin[BLK];
static float g_tick, g_chime, g_box, g_room;     /* the mix, as gains */

/* the wall's places, left to right (the screen draws them there): for the pan */
static const uint8_t SLOT_X[EN_NCLOCK] = {26, 76, 124, 168, 214, 80, 158, 190};
static float slot_pan(int slot) { return fm_clampf(((float)SLOT_X[slot & 7] - 120.0f) * (1.0f / 100.0f), -1.0f, 1.0f); }

/* ------------------------------------------------------------- voices --- */
/* One modal voice for everything struck or plucked: up to four partials (two-pole resonators, rung by setting their
 * state), a little click of noise for the hammer, pin or pallet. Three pools, one a part of the mix, so a part
 * never steals another's voices */
#define NM 4
typedef struct {
    float y1[NM], y2[NM], c[NM], r2[NM];
    float lvl, rb;                               /* the level now (a guess, for stealing), its fall a block */
    float nz, nzk, nza, nzlp;                    /* the click */
    float gl, gr, send;
    int8_t clock;                                /* the clock it rings for (-1) */
    uint8_t on, nm;
} mv_t;
typedef struct {
    const float *ratio, *amp, *dec;
    uint8_t n;
} timbre_t;
/* ticks: wood (a block, quick), brass (a ring), tiny (a watch), iron (old, dark) */
static const float TW_R[] = {1.0f, 2.57f, 4.08f}, TW_A[] = {1.0f, 0.30f, 0.10f}, TW_D[] = {1.0f, 0.55f, 0.3f};
static const float TB_R[] = {1.0f, 2.74f, 5.18f}, TB_A[] = {1.0f, 0.26f, 0.08f}, TB_D[] = {1.0f, 0.45f, 0.2f};
static const float TT_R[] = {1.0f, 2.4f}, TT_A[] = {1.0f, 0.18f}, TT_D[] = {1.0f, 0.5f};
static const float TI_R[] = {1.0f, 2.0f, 3.02f}, TI_A[] = {1.0f, 0.45f, 0.16f}, TI_D[] = {1.0f, 0.6f, 0.35f};
static const timbre_t T_TICK[4] = {{TW_R, TW_A, TW_D, 3}, {TB_R, TB_A, TB_D, 3}, {TT_R, TT_A, TT_D, 2},
                                   {TI_R, TI_A, TI_D, 3}};
static const float TICK_T60[4] = {0.11f, 0.38f, 0.05f, 0.30f};
/* chimes: a rod (its fundamental and a twin a hair apart, the octave, a faint high mode), a bell (hum, prime,
 * tierce, nominal), the hour gong (a coiled wire: a beating pair and two inharmonic modes) */
static const float CR_R[] = {1.0f, 1.0011f, 2.005f, 4.16f}, CR_A[] = {1.0f, 0.42f, 0.2f, 0.05f},
                   CR_D[] = {1.0f, 0.9f, 0.5f, 0.16f};
static const float CB_R[] = {1.0f, 0.5f, 1.195f, 2.0f}, CB_A[] = {1.0f, 0.28f, 0.16f, 0.4f},
                   CB_D[] = {1.0f, 1.4f, 0.65f, 0.42f};
static const float CG_R[] = {1.0f, 1.0034f, 2.41f, 3.93f}, CG_A[] = {1.0f, 0.62f, 0.22f, 0.08f},
                   CG_D[] = {1.0f, 0.95f, 0.45f, 0.25f};
static const timbre_t T_CHIME[3] = {{CR_R, CR_A, CR_D, 4}, {CB_R, CB_A, CB_D, 4}, {CG_R, CG_A, CG_D, 4}};
/* the music box's comb: a tine and its twin (the sublime harmonie comb), its high cantilever mode, quick */
static const float BX_R[] = {1.0f, 1.0016f, 6.27f}, BX_A[] = {1.0f, 0.55f, 0.14f}, BX_D[] = {1.0f, 0.95f, 0.1f};
static const timbre_t T_COMB = {BX_R, BX_A, BX_D, 3};

#define NTV 10
#define NCV 16
#define NBV 12
static mv_t tv[NTV], cv[NCV], bv[NBV];

static mv_t *mv_get(mv_t *pool, int n)
{
    int i;
    mv_t *v = &pool[0];
    float lo = 1e9f;
    for (i = 0; i < n; i++)
        if (!pool[i].on)
            return &pool[i];
    for (i = 0; i < n; i++)
        if (pool[i].lvl < lo) {
            lo = pool[i].lvl;
            v = &pool[i];
        }
    return v;
}

/* ring a voice: f the pitch, a the level, t60 the fundamental's ring (s), bright 0..1.5 (the upper partials), click
 * the hammer's noise (level, its colour in Hz), pan -1..1, send to the room */
static void mv_strike(mv_t *v, const timbre_t *t, float f, float a, float t60, float bright, float click, float cfc,
                      float pan, float send, int clock)
{
    int m;
    v->nm = 0;
    for (m = 0; m < t->n && m < NM; m++) {
        float fn = f * t->ratio[m], amp = a * t->amp[m] * (t->ratio[m] > 1.01f ? bright : 1.0f);
        float tt = t60 * t->dec[m], r, w, s;
        if (fn > 15000.0f)
            break;
        r = fm_expf(-6.9078f / (tt * EN_SR));
        w = FM_TWO_PI * fn / EN_SR;
        s = fm_sinf(w * 0.5f);
        v->c[m] = 2.0f * r * (1.0f - 2.0f * s * s);
        v->r2[m] = r * r;
        v->y1[m] = amp * fm_sinf(w);
        v->y2[m] = 0.0f;
        v->nm = (uint8_t)(m + 1);
    }
    v->lvl = a;
    v->rb = fm_expf(-6.9078f * (float)BLK / (t60 * EN_SR));
    v->nz = a * click;
    v->nzk = tau(0.0015f);
    v->nza = onepole(cfc);
    v->nzlp = 0.0f;
    v->gl = 0.85f * (1.0f - 0.7f * pan);
    v->gr = 0.85f * (1.0f + 0.7f * pan);
    v->send = send;
    v->clock = (int8_t)clock;
    v->on = 1;
}

/* the level of a note by its pitch: the high ones a little softer */
static float reg_gain(float midi, float knee) { return midi > knee ? fm_exp2f((knee - midi) * (1.0f / 24.0f)) : 1.0f; }

static void note_log(float midi, float vel, int role, int clock)
{
    int c = (int)(midi * 100.0f + 0.5f);
    en_notes_played++;
    en_last_note_ms = en_now_ms;
    en_bell_pc = (int8_t)(((int)(midi + 0.5f)) % 12);
    DBG_NOTE(c, vel, role, clock);
    (void)c, (void)vel, (void)role, (void)clock;
}

/* a tick: a soft knock on the clock's case */
static void tick_voice(int k, float midi, float vel, int role)
{
    const clockdef_t *d = &S->c[k];
    float tone = pf(P_TONE), f = mtof(midi), t60 = TICK_T60[d->mat] * (0.8f + 0.5f * tone) * reg_gain(midi, 66.0f);
    float a = 0.1f * (float)d->lvl * 0.01f * vel * reg_gain(midi, 72.0f);
    mv_t *v = mv_get(tv, NTV);
    mv_strike(v, &T_TICK[d->mat], f, a, fm_maxf(t60, 0.03f), (0.35f + 0.9f * tone) * (0.7f + 0.3f * vel),
              0.25f + 0.35f * tone, 1800.0f + 3200.0f * tone, slot_pan(d->slot) * 0.9f, 0.16f, k);
    en_ticks++;
    DBG_NOTE((int)(midi * 100.0f + 0.5f), vel, role, k);
    (void)role;
}

/* a bell, rod or gong for the chimes and strikes: the CHIMES part */
static void bell(float midi, float vel, int voice, int clock, int role)
{
    float tone = pf(P_TONE), f = mtof(midi), t60, a, br;
    int slot = clock >= 0 ? S->c[clock].slot : 0;
    mv_t *v = mv_get(cv, NCV);
    t60 = (voice == V_GONG ? 7.5f : voice == V_BELL ? 3.6f : 5.2f) * fm_clampf(fm_exp2f((60.0f - midi) / 30.0f), 0.45f, 1.7f);
    a = (voice == V_GONG ? 0.16f : voice == V_BELL ? 0.12f : 0.13f) * vel * reg_gain(midi, 74.0f);
    br = (0.45f + 0.85f * tone) * (0.7f + 0.3f * vel);
    mv_strike(v, &T_CHIME[voice], f, a, t60, br, 0.08f + 0.12f * tone, 2500.0f + 3000.0f * tone,
              slot_pan(slot) * 0.75f, 0.5f, clock);
    note_log(midi, vel, role, clock);
}

/* the comb: a music box's tine (the BOXES part; the keys too) */
static void tine(float midi, float vel, int role)
{
    float tone = pf(P_TONE), f = mtof(midi), t60 = 2.6f * fm_clampf(fm_exp2f((72.0f - midi) / 18.0f), 0.35f, 1.8f);
    float a = 0.11f * vel * reg_gain(midi, 80.0f);
    mv_t *v = mv_get(bv, NBV);
    mv_strike(v, &T_COMB, f, a, t60, (0.5f + 0.9f * tone) * (0.6f + 0.4f * vel), 0.1f + 0.15f * tone,
              4000.0f + 3000.0f * tone, (midi - 72.0f) * 0.025f, 0.32f, -1);
    note_log(midi, vel, role, -1);
}

/* the carillon's small bells (the BOXES part, from its clock's place) */
static void carillon_bell(float midi, float vel, int role)
{
    float tone = pf(P_TONE), f = mtof(midi), t60 = 3.0f * fm_clampf(fm_exp2f((62.0f - midi) / 30.0f), 0.5f, 1.5f);
    float a = 0.11f * vel * reg_gain(midi, 76.0f);
    mv_t *v = mv_get(bv, NBV);
    mv_strike(v, &T_CHIME[V_BELL], f, a, t60, (0.5f + 0.8f * tone) * (0.7f + 0.3f * vel), 0.08f + 0.1f * tone,
              3000.0f + 2500.0f * tone, slot_pan(S->c[0].slot) * 0.5f, 0.55f, -1);
    note_log(midi, vel, role, -1);
}

/* ---- the cuckoo: two wooden pipes on a bellows each, a falling third (a sine and its octave, a breath of noise) */
static struct {
    float ph, inc, env, tgt, k, br, lp;
    int32_t left[2];                             /* samples to its two notes */
    float f[2];
    int32_t hold;                                /* samples the note sounds */
    uint8_t n;
    int clock;
} ck_c;
static void cuckoo_call(int clock, float delay)
{
    float tonic = (float)S->tonic;
    ck_c.f[0] = mtof(tonic + 12.0f + 7.0f);      /* the fifth, then the third below it */
    ck_c.f[1] = mtof(tonic + 12.0f + 4.0f);
    ck_c.left[0] = (int32_t)(delay * EN_SR);
    ck_c.left[1] = (int32_t)((delay + 0.36f) * EN_SR);
    ck_c.n = 2;
    ck_c.clock = clock;
}

/* -------------------------------------------------------------- clocks --- */
typedef struct {
    float left;                                  /* samples to the next tick */
    float amp;                                   /* the swing, 0..1 */
    float stretch;                               /* a running-down clock's slower tick */
    float drift;                                 /* its own rate, a hair off the ratio (Phase) */
    int32_t hold;                                /* samples before a wound clock starts (its winding) */
    uint8_t side, going, active, winding;
} rk_t;
static rk_t rk[EN_NCLOCK];
static int ff_on;
static int n_active(void)
{
    int n = S->nc, a = 2 + (int)(pf(P_CLOCKS) * (float)(n - 2) + 0.5f);
    return a > n ? n : a < 2 ? 2 : a;
}
static float drift_of(int k)                     /* -1..1, the clock's own, fixed */
{
    uint32_t h = en_hash(0x44524654u, (uint32_t)(style_i * 16 + k));
    return k == 0 ? 0.0f : ((float)(h & 1023u) / 511.5f - 1.0f);
}
static void clocks_state(void)                   /* which clocks go: active (Clocks) and wound */
{
    int k, na = n_active();
    float ph = pf(P_PHASE);
    for (k = 0; k < EN_NCLOCK; k++) {
        rk[k].active = (uint8_t)(k < S->nc && k < na);
        rk[k].going = (uint8_t)(rk[k].active && (k == 0 || W.c[k].reserve > 0));
        rk[k].drift = 1.0f + drift_of(k) * ph * ph * 0.008f;
    }
}

static void ticks(int32_t n)
{
    int k;
    float up = 1.0f - fm_expf(-(float)n / (4.0f * EN_SR)), dn = 1.0f - fm_expf(-(float)n / (22.0f * EN_SR));
    float off = 1.0f - fm_expf(-(float)n / (1.5f * EN_SR));
    for (k = 0; k < S->nc; k++) {
        rk_t *r = &rk[k];
        const clockdef_t *d = &S->c[k];
        float per;
        int slot = d->slot;
        if (r->hold > 0) {                       /* being wound: the ratchet, then it starts */
            r->hold -= n;
            continue;
        }
        if (r->going)
            r->amp += (1.0f - r->amp) * up;
        else
            r->amp -= r->amp * (r->active ? dn : off);
        r->stretch = r->going ? 1.0f : 1.0f + 0.3f * (1.0f - r->amp);
        en_swing[slot] = r->amp;
        en_going[slot] = r->going;
        if (r->amp < 0.12f) {
            if (!r->going)
                r->amp = 0.0f;
            continue;
        }
        per = (float)d->ms * 0.001f * EN_SR * r->drift * r->stretch;
        en_tick_per[slot] = (uint16_t)((float)d->ms * r->drift * r->stretch);
        r->left -= (float)n;
        if (r->left <= 0.0f) {
            float midi = (float)S->tonic + (float)(r->side ? d->tock : d->tick);
            tick_voice(k, midi, (r->side ? 0.78f : 1.0f) * r->amp * r->amp, R_TICK);
            en_tick_ms[slot] = en_now_ms;
            en_tick_side[slot] = r->side;
            r->side ^= 1u;
            r->left += per;
            if (r->left < 0.0f)
                r->left = per;
        }
    }
}

/* winding: the key's ratchet, a few soft clicks on the clock's own note an octave up, then the pendulum swings */
static struct {
    int k, n;
    int32_t left;
} wnd;
static void wind_clock(int k)
{
    if (ff_on || !rk[k].active || wnd.n > 0) {
        rk[k].hold = 0;
        return;
    }
    wnd.k = k;
    wnd.n = 6 + irand(4);
    wnd.left = (int32_t)(0.3f * EN_SR);
    rk[k].hold = (int32_t)((0.3f + 0.17f * (float)wnd.n + 0.8f) * EN_SR);
    DBG_EVENT(EV_WIND, "a clock is wound");
}
static void winding(int32_t n)
{
    if (wnd.n <= 0)
        return;
    wnd.left -= n;
    if (wnd.left <= 0) {
        const clockdef_t *d = &S->c[wnd.k];
        tick_voice(wnd.k, (float)S->tonic + (float)d->tick + 12.0f, 0.22f + 0.06f * frand(), R_WIND);
        wnd.left += (int32_t)((0.15f + 0.04f * frand()) * EN_SR);
        wnd.n--;
    }
}

/* ------------------------------------------------------------- chimes --- */
static struct {
    const uint8_t *list;                         /* the changes to play (E_ ends) */
    int ci, ni;                                  /* the change, the note in it */
    int32_t left;                                /* samples to the next note */
    int hour;                                    /* strike after (1..12; 0 none) */
    int on;
} cp;
#define NSTRK EN_NCLOCK
static struct {
    int n;                                       /* strokes left */
    int32_t left, gap;                           /* samples to the next; between strokes */
    float midi, vel;
    int voice, bimbam;
} stk[NSTRK];
static int32_t stk_end;                          /* samples until the strike is done (en_chiming) */
static int q_wait = -1;                          /* a quarter waiting for a box to end */
static int car_wait;                             /* the carillon waiting for the strike to end */
static int32_t after_box;                        /* samples since the box ended */

static float beat_s(void) { return (float)S->cbeat * 0.01f; }

static void strike_start(int hour)
{
    int k, j = 0;
    float off = 0.0f;
    W.hours++;
    stk_end = 0;
    DBG_EVENT(EV_HOUR, "the hour strikes");
    for (k = 0; k < S->nc && k < NSTRK; k++) {
        const clockdef_t *d = &S->c[k];
        uint32_t h = en_hash(0x5354524Bu, (uint32_t)(style_i * 16 + k));
        float gap;
        stk[k].n = 0;
        if (d->strike == NS || !rk[k].going)
            continue;
        if (d->strike == CU) {                   /* the cuckoo: the hour in calls */
            stk[k].n = hour;
            gap = 1.45f;
            off = k == 0 ? 0.0f : 0.6f + 0.55f * (float)j + 0.3f * frand();
            stk[k].midi = 0.0f;
        } else {
            stk[k].n = hour;
            gap = k == 0 ? 2.1f : 1.55f + 0.9f * (float)(h & 255u) / 255.0f;   /* each its own, a little out */
            off = k == 0 ? 0.0f : 0.45f + 0.62f * (float)j + 0.35f * frand();
            stk[k].midi = (float)S->tonic + (float)d->strike;
        }
        if (k == 0 && S->bimbam)
            gap = 2.6f;
        stk[k].gap = (int32_t)(gap * EN_SR);
        stk[k].left = (int32_t)(off * EN_SR);
        stk[k].vel = k == 0 ? 1.0f : 0.72f / (1.0f + 0.12f * (float)j);
        stk[k].voice = k == 0 && d->strike <= -12 ? V_GONG : S->cvoice == V_ROD && d->strike < 0 ? V_ROD : V_BELL;
        stk[k].bimbam = k == 0 && S->bimbam;
        if (k)
            j++;
        {
            int32_t e = stk[k].left + stk[k].gap * hour;
            if (e > stk_end)
                stk_end = e;
        }
    }
    stk_end += (int32_t)(2.0f * EN_SR);
    en_chiming = EV_HOUR;
}

static void chime_start(int quarter)             /* quarter 0: the hour */
{
    const chime_t *c = &CHIMES[S->chime];
    int h = en_tod / 60 % 12;
    cp.hour = quarter == 0 ? (h ? h : 12) : 0;
    en_quarters++;
    if (!c->nchg) {                              /* hours only: the strike at once */
        if (cp.hour)
            strike_start(cp.hour);
        cp.on = 0;
        return;
    }
    cp.list = c->q[quarter & 3];
    cp.ci = 0;
    cp.ni = 0;
    cp.left = 0;
    cp.on = 1;
    en_chiming = quarter ? EV_QUARTER : EV_HOUR;
    DBG_EVENT(quarter ? EV_QUARTER : EV_HOUR, quarter ? "a quarter chimes" : "the hour chimes");
}

static void chimes(int32_t n)
{
    int k;
    if (cp.on) {
        cp.left -= n;
        if (cp.left <= 0) {
            const chime_t *c = &CHIMES[S->chime];
            int chg = cp.list[cp.ci], b = c->chg[chg][cp.ni];
            float midi = (float)S->tonic + (float)S->coct + (float)c->bell[b];
            float vel = (cp.ni == 0 ? 0.95f : 0.85f) * (0.95f + 0.08f * frand());
            bell(midi, vel, S->cvoice, 0, R_CHIME);
            cp.left += (int32_t)(beat_s() * (float)c->rhy[cp.ni] * EN_SR);
            if (++cp.ni >= c->len) {
                cp.ni = 0;
                if (cp.list[++cp.ci] == E_) {    /* the chime is done: the strike follows (the hour) */
                    cp.on = 0;
                    if (cp.hour) {
                        int32_t wait = cp.left + (int32_t)(beat_s() * 1.5f * EN_SR);
                        strike_start(cp.hour);
                        for (k = 0; k < NSTRK; k++)
                            stk[k].left += wait;
                        stk_end += wait;
                    } else {
                        stk_end = cp.left + (int32_t)(2.5f * EN_SR);
                    }
                }
            }
        }
    }
    for (k = 0; k < NSTRK; k++) {
        if (stk[k].n <= 0)
            continue;
        stk[k].left -= n;
        if (stk[k].left > 0)
            continue;
        if (stk[k].bimbam == 1) {                /* bim-bam: the fifth, then the root a moment on */
            bell(stk[k].midi + 7.0f, stk[k].vel * 0.85f, stk[k].voice, k, R_STRIKE);
            stk[k].bimbam = 2;
            stk[k].left += (int32_t)(0.62f * EN_SR);
            continue;
        }
        if (S->c[k].strike == CU)
            cuckoo_call(k, 0.0f);
        else
            bell(stk[k].midi, stk[k].vel * (0.94f + 0.08f * frand()), stk[k].voice, k, R_STRIKE);
        en_strikes++;
        stk[k].n--;
        if (stk[k].bimbam == 2) {
            stk[k].bimbam = 1;
            stk[k].left += stk[k].gap - (int32_t)(0.62f * EN_SR);
        } else
            stk[k].left += stk[k].gap;
    }
    if (!cp.on && stk_end > 0) {
        stk_end -= n;
        if (stk_end <= 0)
            en_chiming = 0;
    }
}

/* --------------------------------------------------------------- boxes --- */
static struct {
    const tune_t *t;
    int carillon;                                /* played on the carillon's bells */
    int bar, pos, mi, rep;                       /* the bar, the eighth in it, the melody's next note, the time round */
    int mpos;                                    /* the eighth the melody's next note starts on (in its pass) */
    float left, eighth;                          /* samples to the next eighth; an eighth now */
    float root;                                  /* the melody's tonic (MIDI) */
    int on, last;
} bx;

static int tune_eighths(const tune_t *t) { return t->bar * t->nbars; }
static float tune_sec(const tune_t *t, int bpm, int car)
{
    return (float)(tune_eighths(t) * t->reps) * 30.0f / ((float)bpm * (car ? 0.8f : 1.0f)) * 1.08f + 4.0f;
}

static int box_pick(void)
{
    int n = 0, k, pick;
    for (k = 0; k < 3; k++)
        if (S->tunes[k])
            n++;
    if (!n)
        return -1;
    pick = irand(n);
    if (n > 1 && S->tunes[pick] - 1 == bx.last)
        pick = (pick + 1) % n;
    return S->tunes[pick] - 1;
}
static void box_start(int tune, int carillon)
{
    if (tune < 0 || tune >= T_N || bx.on)
        return;
    bx.t = &TUNES[tune];
    bx.carillon = carillon;
    bx.bar = bx.pos = bx.mi = bx.rep = bx.mpos = 0;
    bx.eighth = 30.0f / ((float)S->bpm * (carillon ? 0.8f : 1.0f)) * EN_SR;
    bx.left = 0.4f * EN_SR;
    bx.root = (float)S->tonic + (float)S->boct;
    bx.on = 1;
    bx.last = tune;
    W.boxes++;
    en_boxes_played++;
    en_carillon = (uint8_t)carillon;
    DBG_EVENT(EV_BOX, carillon ? "the carillon plays" : "a music box plays");
}

/* the box's accompaniment at this eighth: 0 none, else 1 the bass root, 2 the fifth, 3 the third */
static int acc_at(const tune_t *t, int pos)
{
    if (t->bar == 6 && !t->six8)                 /* 3/4: bass, fifth, third */
        return pos == 0 ? 1 : pos == 2 ? 2 : pos == 4 ? 3 : 0;
    if (t->bar == 6)                             /* 6/8: bass, third, fifth, third */
        return pos == 0 ? 1 : pos == 2 ? 3 : pos == 3 ? 2 : pos == 5 ? 3 : 0;
    if (t->bar == 8)                             /* 4/4: bass, fifth, third, fifth */
        return pos == 0 ? 1 : pos == 2 ? 2 : pos == 4 ? 3 : pos == 6 ? 2 : 0;
    return pos == 0 ? 1 : pos == 2 ? 2 : 0;      /* 2/4: bass, fifth */
}

static void box_note(float midi, float vel, int role)
{
    if (bx.carillon)
        carillon_bell(midi, vel, role);
    else
        tine(midi, vel, role);
}

static void boxes(int32_t n)
{
    const tune_t *t = bx.t;
    if (!bx.on)
        return;
    bx.left -= (float)n;
    while (bx.on && bx.left <= 0.0f) {
        int total = tune_eighths(t), e = bx.bar * t->bar + bx.pos, a, last = bx.rep == t->reps - 1;
        uint8_t ch = t->chords[bx.bar];
        int root = ch & 15, q = ch >> 4, third = q == 1 ? 3 : 4;
        float prog, rit;
        if (bx.pos == 0) {
#ifdef EN_HOST
            if (en_dbg_chord)
                en_dbg_chord(en_now_ms, ((int)bx.root + root) % 12, q, bx.bar + bx.rep * t->nbars);
#endif
        }
        while (t->mel[bx.mi] != TE && bx.mpos == e) {   /* the melody */
            float v = (bx.pos == 0 ? 0.92f : (bx.pos % (t->bar == 4 ? 2 : t->six8 ? 3 : 2)) == 0 ? 0.8f : 0.68f);
            box_note(bx.root + (float)t->mel[bx.mi], v * (0.95f + 0.08f * frand()), R_BOX_MEL);
            bx.mpos += t->mel[bx.mi + 1];
            bx.mi += 2;
        }
        a = acc_at(t, bx.pos);                   /* the bass and the broken chord */
        if (a) {
            float base = bx.root - 12.0f, m;
            if (a == 1)
                m = base - 12.0f + (float)root;
            else
                m = base + (float)((root + (a == 2 ? 7 : third)) % 12);
            if (a == 1 && m < 47.0f)
                m += 12.0f;
            box_note(m, a == 1 ? 0.6f : 0.42f, R_BOX_ACC);
        }
        /* the spring: a little slower as it goes, and slower again in the last two bars */
        prog = (float)(e + bx.rep * total) / (float)(total * t->reps);
        rit = 1.0f + 0.05f * prog;
        if (last && e >= total - 2 * t->bar)
            rit *= 1.0f + 0.45f * (float)(e - (total - 2 * t->bar)) / (float)(2 * t->bar);
        bx.left += bx.eighth * rit;
        if (++bx.pos >= t->bar) {
            bx.pos = 0;
            if (++bx.bar >= t->nbars) {
                bx.bar = 0;
                bx.mi = 0;
                bx.mpos = 0;
                if (++bx.rep >= t->reps) {       /* the end: the last notes ring on */
                    bx.on = 0;
                    en_carillon = 0;
                }
            }
        }
    }
}

/* ------------------------------------------------------------- the world --- */
void en_world_fresh(int style, en_world_t *w)
{
    const shop_t *s = sh(style);
    int i;
    for (i = 0; i < (int)sizeof *w; i++)
        ((uint8_t *)w)[i] = 0;
    w->magic = EN_WORLD_MAGIC;
    w->style = (uint8_t)style;
    w->rng = en_hash(0x434C4F43u, (uint32_t)style);
    w->rain = (uint16_t)(s->climate * 6);
    w->rain_to = (uint16_t)(s->climate * 7);
    w->rain_left = (uint16_t)(20 + wrand(w, 40));
    w->box_left = (uint16_t)(2 + wrand(w, 4));
    w->nclock = s->nc;
    for (i = 0; i < s->nc; i++) {
        w->c[i].reserve = (uint16_t)(i == 0 ? 60000 : 90 + wrand(w, 540));
        w->c[i].stopped = 0;
    }
}
int en_world_valid(const en_world_t *w, int style)
{
    int i;
    if (w->magic != EN_WORLD_MAGIC || w->style != style || w->nclock != sh(style)->nc || w->rain > 1000 ||
        w->rain_to > 1000)
        return 0;
    for (i = 0; i < w->nclock; i++)
        if (w->c[i].stopped >= 1440 || (w->c[i].reserve == 0 && w->c[i].wait > 2000))
            return 0;
    return 1;
}

static float rainf;                              /* the rain, finely */
static int32_t sec_left;                         /* samples to the shop's next second */
static float wind_acc;
static int tod_min, tod_sec;

static float wind_rate(void) { return par[P_WIND] ? pf(P_WIND) * pf(P_WIND) * 4.0f : 0.0f; }
static float box_rate(void) { return par[P_BOXES] ? fm_exp2f((pf(P_BOXES) - 0.5f) * 3.2f) : 0.0f; }

static int going_count(void)
{
    int k, n = 0;
    for (k = 0; k < S->nc; k++)
        if (rk[k].active && (k == 0 || W.c[k].reserve > 0))
            n++;
    return n;
}

static void world_minute(void)
{
    int k;
    float br;
    W.minutes++;
    if (W.rain_left)                             /* the weather */
        W.rain_left--;
    if (!W.rain_left) {
        int r = wrand(&W, 100), dry = 85 - S->climate * 3 / 4;
        W.rain_to = (uint16_t)(r < dry ? 0 : r < dry + (100 - dry) / 2 ? 200 + wrand(&W, 300) : 450 + wrand(&W, 450));
        W.rain_left = (uint16_t)(25 + wrand(&W, 70));
        if (W.rain_to > 150 && W.rain < 100)
            DBG_EVENT(EV_RAIN, "rain sets in");
    }
    W.rain = (uint16_t)(rainf * 1000.0f);
    /* winding: the clocks run down, and are wound again in a while */
    wind_acc += wind_rate();
    while (wind_acc >= 1.0f) {
        wind_acc -= 1.0f;
        for (k = 1; k < S->nc; k++)
            if (W.c[k].reserve > 0) {
                if (W.c[k].reserve == 1 && going_count() <= 2 && rk[k].active) {
                    W.c[k].reserve = 30;        /* (never fewer than two going) */
                    continue;
                }
                if (--W.c[k].reserve == 0) {
                    W.c[k].wait = (uint16_t)(8 + wrand(&W, 50));
                    W.c[k].stopped = (uint16_t)tod_min;
                    DBG_EVENT(EV_RUNDOWN, "a clock runs down");
                }
            }
    }
    for (k = 1; k < S->nc; k++)
        if (W.c[k].reserve == 0 && W.c[k].wait) {
            if (--W.c[k].wait == 0) {
                W.c[k].reserve = (uint16_t)(120 + wrand(&W, 600));
                W.windings++;
                wind_clock(k);
            }
        } else if (W.c[k].reserve == 0 && !W.c[k].wait) {
            W.c[k].wait = 10;
        }
    clocks_state();
    /* the boxes: now and then, between the chimes, rarer in the small hours */
    br = box_rate();
    if (br > 0.0f && !ff_on) {
        int h = tod_min / 60, span = S->chime == CH_HOURS || par[P_CHIMES] == 0 ? 60 : par[P_CHIMES] == 1 ? 30 : 15;
        if (W.box_left)
            W.box_left--;
        if (!W.box_left && !bx.on && !cp.on && !en_chiming && tod_min % span) {   /* (never on a chime's minute) */
            int to_q = span - tod_min % span, tune = box_pick();
            int car = S->carbox;
            if (tune >= 0) {
                float need = tune_sec(&TUNES[tune], S->bpm, car) / 60.0f + 0.4f;
                if ((float)to_q > need) {
                    box_start(tune, car);
                    W.box_left = (uint16_t)((7.0f + (float)wrand(&W, 14)) / br * (h >= 1 && h < 6 ? 1.6f : 1.0f) + 1.0f);
                }
            }
        }
    } else if (br > 0.0f && W.box_left) {
        W.box_left--;
    }
}

/* the shop's time: a second on; a minute on brings the quarters */
static void time_second(void)
{
    if (++tod_sec < 60) {
        en_tod_sec = (uint8_t)tod_sec;
        return;
    }
    tod_sec = 0;
    tod_min = (tod_min + 1) % 1440;
    en_tod = (uint16_t)tod_min;
    en_tod_sec = 0;
    if (!en_playing && !ff_on)
        return;
    world_minute();
    if (ff_on)
        return;
    if (tod_min % 15 == 0) {
        int qn = tod_min % 60 / 15;
        if (qn == 0 || (qn == 2 && par[P_CHIMES] >= 1) || par[P_CHIMES] >= 2) {
            if (bx.on)                           /* a box still playing (EDIT): the chime waits for its end */
                q_wait = qn;
            else
                chime_start(qn);
        }
        if (qn == 2 && par[P_CHIMES] >= 1) {     /* the cuckoo calls the half */
            int k;
            for (k = 0; k < S->nc; k++)
                if (S->c[k].strike == CU && rk[k].going)
                    cuckoo_call(k, CHIMES[S->chime].nchg ? 0.4f + beat_s() * 12.0f : 0.4f);
        }
        if (qn == 0 && S->carillon && par[P_BOXES] && (tod_min / 60) % 3 == 0)
            car_wait = 1;                        /* the carillon clock plays after the strike, every third hour */
    }
}

static void world_second(void)
{
    float target = (float)W.rain_to * 0.001f;
    rainf += (target - rainf) * (1.0f / 240.0f);
    en_rain = rainf;
    time_second();
}

static void world_publish(void)
{
    uint32_t s = wp_seq;
    wp_seq = s + 1u;
    BARRIER();
    WP = W;
    BARRIER();
    wp_seq = s + 2u;
}
int en_world_get(en_world_t *w)
{
    int tries;
    for (tries = 0; tries < 50; tries++) {
        uint32_t s = wp_seq;
        BARRIER();
        if (s & 1u)
            continue;
        *w = *(const en_world_t *)&WP;
        BARRIER();
        if (wp_seq == s)
            return 0;
    }
    return -1;
}

static void world_take(void)                     /* after a new world: its derived state */
{
    int k;
    rainf = (float)W.rain * 0.001f;
    en_rain = rainf;
    clocks_state();
    for (k = 0; k < EN_NCLOCK; k++) {
        rk[k].amp = rk[k].going ? 1.0f : 0.0f;
        rk[k].left = (float)(k < S->nc ? S->c[k].ms : 1000) * 0.001f * EN_SR * (0.2f + 0.8f * frand());
        rk[k].side = 0;
        rk[k].hold = 0;
        en_swing[k] = 0.0f;
        en_going[k] = 0;
        en_ring[k] = 0.0f;
    }
    for (k = 0; k < S->nc; k++) {
        en_swing[S->c[k].slot] = rk[k].amp;
        en_going[S->c[k].slot] = rk[k].going;
        en_tick_per[S->c[k].slot] = S->c[k].ms;
    }
    world_publish();
}

/* a key: the comb, on the key's nearest note */
static void key(int note, int vel)
{
    int m = note & 127, d;
    if (!vel || par[P_TOUCH] == 0)
        return;
    for (d = 0; d < 6; d++) {                    /* the nearest in the key: down first */
        if (en_scale_has(style_i, m - d) && (S->mode != MODE_MIN || ((m - d - S->tonic) % 12 + 12) % 12 != 11)) {
            m -= d;
            break;
        }
        if (en_scale_has(style_i, m + d) && (S->mode != MODE_MIN || ((m + d - S->tonic) % 12 + 12) % 12 != 11)) {
            m += d;
            break;
        }
    }
    {
        float tone = pf(P_TONE), f = mtof((float)m), t60 = 2.6f * fm_clampf(fm_exp2f((72.0f - (float)m) / 18.0f), 0.35f, 1.8f);
        float a = 0.11f * (0.4f + 0.9f * pf(P_TOUCH)) * (0.6f + 0.4f * (float)vel / 127.0f) * reg_gain((float)m, 80.0f);
        mv_t *v = mv_get(bv, NBV);
        mv_strike(v, &T_COMB, f, a, t60, 0.5f + 0.9f * tone, 0.1f + 0.15f * tone, 4000.0f + 3000.0f * tone,
                  ((float)m - 72.0f) * 0.025f, 0.32f, -1);
        v->clock = -2;                           /* (the keys: heard even when the boxes are off) */
        note_log((float)m, (float)vel / 127.0f, R_KEY, -1);
    }
}

/* -------------------------------------------------------------- spaces --- */
/* the room: four delay lines, a Householder mix, damped; three diffusers before */
#define RV0 1913
#define RV1 2389
#define RV2 2917
#define RV3 3491
#define AP0 347
#define AP1 521
#define AP2 773
static float rv_buf[RV0 + RV1 + RV2 + RV3 + AP0 + AP1 + AP2] EN_POOL;
static float *rv_d[4], *ap_d[3];
static const int RV_N[4] = {RV0, RV1, RV2, RV3}, AP_N[3] = {AP0, AP1, AP2};
static int rv_p[4], ap_p[3];
static float rv_lp[4], rv_g[4];
static float rv_t60 = -1.0f;

/* -------------------------------------------------------------- render --- */
static void quiet(void)
{
    int i;
    for (i = 0; i < NTV; i++)
        tv[i].on = 0;
    for (i = 0; i < NCV; i++)
        cv[i].on = 0;
    for (i = 0; i < NBV; i++)
        bv[i].on = 0;
    for (i = 0; i < NSTRK; i++)
        stk[i].n = 0;
    cp.on = 0;
    bx.on = 0;
    ck_c.n = 0;
    ck_c.env = ck_c.tgt = 0.0f;
    wnd.n = 0;
    en_chiming = 0;
    en_carillon = 0;
    en_cuckoo = 0;
    stk_end = 0;
    q_wait = -1;
    car_wait = 0;
}

static void play_on(int on)
{
    if (on && !en_playing) {
        en_playing = 1;
        clocks_state();
    } else if (!on && en_playing) {              /* resting: the clocks stop ticking; what rings, rings on */
        int k;
        en_playing = 0;
        cp.on = 0;
        bx.on = 0;
        en_carillon = 0;
        ck_c.n = 0;
        wnd.n = 0;
        for (k = 0; k < NSTRK; k++)
            stk[k].n = 0;
        stk_end = 0;
        en_chiming = 0;
        q_wait = -1;
        car_wait = 0;
    }
}

static void ff(int minutes)
{
    int m, s;
    ff_on = 1;
    for (m = 0; m < minutes; m++)
        for (s = 0; s < 60; s++)
            world_second();
    ff_on = 0;
    clocks_state();
    world_publish();
}

static void drain(void)
{
    while (q_r != q_w) {
        uint32_t c = q[q_r % QN];
        int a = (int)(c >> 16 & 0xFFu), b = (int)(int16_t)(c & 0xFFFFu);
        BARRIER();
        q_r++;
        switch (c >> 24) {
        case C_SET:
            if (a < P_NPARAMS) {
                const en_param_t *p = &PARAMS[a];
                par[a] = (int16_t)(b < p->lo ? p->lo : b > p->hi ? p->hi : b);
                if (a == P_CLOCKS || a == P_PHASE)
                    clocks_state();
            }
            break;
        case C_STYLE:
            style_i = a % EN_NSTYLES;
            S = sh(style_i);
            en_style_i = (uint8_t)style_i;
            quiet();
            en_world_fresh(style_i, &W);
            world_take();
            break;
        case C_WORLD: {
            const en_world_t *w = world_in;
            if (w && en_world_valid(w, style_i)) {
                W = *w;
                world_take();
            }
            break;
        }
        case C_TIME:
            tod_min = (b % 1440 + 1440) % 1440;
            tod_sec = a % 60;
            sec_left = (int32_t)EN_SR;
            en_tod = (uint16_t)tod_min;
            en_tod_sec = (uint8_t)tod_sec;
            break;
        case C_PLAY: play_on(a); break;
        case C_BOX:
            if (en_playing && !bx.on) {
                int t = S->carbox ? S->carillon - 1 : box_pick();
                if (t < 0 && S->carillon)
                    t = S->carillon - 1;
                box_start(t, S->carbox || (S->carillon && t == S->carillon - 1 && !S->tunes[0]));
            }
            break;
        case C_FF: ff(b); break;
        case C_EVENT:
            if (a == EV_QUARTER)
                chime_start(1 + irand(3));
            else if (a == EV_HOUR) {
                tod_min = (tod_min / 60) * 60;
                en_tod = (uint16_t)tod_min;
                chime_start(0);
            } else if (a == EV_RUNDOWN) {        /* the first going clock that may stop, stops */
                int k;
                for (k = S->nc - 1; k > 0; k--)
                    if (rk[k].going && going_count() > 2) {
                        W.c[k].reserve = 0;
                        W.c[k].wait = 3;
                        W.c[k].stopped = (uint16_t)tod_min;
                        clocks_state();
                        break;
                    }
            } else if (a == EV_WIND) {
                int k;
                for (k = 1; k < S->nc; k++)
                    if (!W.c[k].reserve) {
                        W.c[k].reserve = 300;
                        W.c[k].wait = 0;
                        W.windings++;
                        clocks_state();
                        wind_clock(k);
                        break;
                    }
            }
            break;
        case C_NOTE: key(a, b); break;
        case C_PANIC: quiet(); break;
        }
    }
}

void en_init(void)
{
    int i;
    float *p = rv_buf;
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
    for (i = 0; i < (int)(sizeof rv_buf / sizeof rv_buf[0]); i++)
        rv_buf[i] = 0.0f;
    rv_t60 = -1.0f;
    quiet();
    style_i = 0;
    S = sh(0);
    en_style_i = 0;
    en_playing = 0;
    en_notes_played = en_ticks = en_strikes = en_quarters = en_boxes_played = 0;
    bx.last = -1;
    sec_left = (int32_t)EN_SR;
    tod_min = 20 * 60 + 59;
    tod_sec = 30;
    en_tod = (uint16_t)tod_min;
    en_tod_sec = (uint8_t)tod_sec;
    wind_acc = 0.0f;
    en_world_fresh(0, &W);
    world_take();
}

static float hp_l, hp_r, lev, rp_l, rp_r, rp_l2, rp_r2, rb_l, rb_r, tick_a, tick_lp, tick_hp, tick_p, rain_g, gust_ph;
static float rt_l, rt_r, rt2_l, rt2_r;
static float vu_acc_l, vu_acc_r;
static uint32_t vu_n;

/* a pool of voices into the mix: g its part's gain (the keys' voices at their own) */
static int render_pool(mv_t *pool, int nv, uint32_t n, float g, float gkey)
{
    int i, m, k = 0;
    uint32_t j;
    float vb[BLK];
    for (i = 0; i < nv; i++) {
        mv_t *v = &pool[i];
        float nz = v->nz, nzk = v->nzk, nza = v->nza, nlp = v->nzlp, gl, gr, gg, sd;
        if (!v->on)
            continue;
        k++;
        for (j = 0; j < n; j++)
            vb[j] = 0.0f;
        for (m = 0; m + 1 < v->nm; m += 2) {     /* two partials at a time */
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
        v->lvl *= v->rb;
        if (v->nm > 2 && v->lvl < 0.012f)
            v->nm = 2;                           /* the upper partials gone first */
        if (v->nm > 1 && v->lvl < 2.5e-3f)
            v->nm = 1;
        if (nz > 1e-5f) {
            for (j = 0; j < n; j++) {
                nlp += (noise(&nrng2) * nz - nlp) * nza;
                nz *= nzk;
                vb[j] += nlp;
            }
            v->nz = nz;
            v->nzlp = nlp;
        }
        gg = v->clock == -2 ? gkey : g;
        gl = v->gl * gg, gr = v->gr * gg, sd = v->send * gg;
        for (j = 0; j < n; j++) {
            bufl[j] += vb[j] * gl;
            bufr[j] += vb[j] * gr;
            rvin[j] += vb[j] * sd;
        }
        if (v->clock >= 0 && v->clock < EN_NCLOCK && pool != tv) {   /* its clock's bell glows */
            float r = fm_minf(v->lvl * 12.0f, 1.0f);
            int s = S->c[v->clock].slot;
            if (r > en_ring[s])
                en_ring[s] = r;
        }
        if (v->lvl < 8e-5f && v->nz < 1e-5f)
            v->on = 0;
    }
    return k;
}

/* the cuckoo's pipes */
static void render_cuckoo(uint32_t n)
{
    uint32_t j;
    int i;
    float g = g_chime, bw = onepole(1400.0f);
    for (i = 0; i < 2; i++)
        if (ck_c.n && ck_c.left[i] > 0) {
            ck_c.left[i] -= (int32_t)n;
            if (ck_c.left[i] <= 0) {             /* a note: the bellows push */
                ck_c.inc = ck_c.f[i] / EN_SR;
                ck_c.tgt = i ? 0.075f : 0.085f;
                ck_c.hold = (int32_t)((i ? 0.34f : 0.2f) * EN_SR);
                ck_c.k = 1.0f - fm_expf(-(float)BLK / (0.018f * EN_SR));
                en_cuckoo = 1;
                note_log(69.0f + 12.0f * fm_log2f(ck_c.f[i] / 440.0f), 0.8f, R_CUCKOO, ck_c.clock);
                if (i == 1)
                    ck_c.n = 0;
            }
        }
    if (ck_c.hold > 0) {
        ck_c.hold -= (int32_t)n;
        if (ck_c.hold <= 0) {
            ck_c.tgt = 0.0f;
            ck_c.k = 1.0f - fm_expf(-(float)BLK / (0.05f * EN_SR));
        }
    }
    if (ck_c.env < 1e-5f && ck_c.tgt <= 0.0f) {
        ck_c.env = 0.0f;
        if (!ck_c.n)
            en_cuckoo = 0;
        return;
    }
    {
        float e0 = ck_c.env, e1 = e0 + (ck_c.tgt - e0) * ck_c.k, de = (e1 - e0) / (float)n, ph = ck_c.ph, inc = ck_c.inc;
        float lp = ck_c.lp, pan = slot_pan(2) * 0.6f, gl = (1.0f - 0.6f * pan) * g, gr = (1.0f + 0.6f * pan) * g;
        ck_c.env = e1;
        for (j = 0; j < n; j++) {
            float s, z;
            ph += inc;
            ph = ph >= 1.0f ? ph - 1.0f : ph;
            z = noise(&nrng);
            lp += (z - lp) * bw;
            s = (fm_sin_turns(ph) + 0.12f * fm_sin_turns(ph * 2.0f >= 1.0f ? ph * 2.0f - 1.0f : ph * 2.0f) +
                 0.35f * lp) * e0;
            bufl[j] += s * gl;
            bufr[j] += s * gr;
            rvin[j] += s * g * 0.3f;
            e0 += de;
        }
        ck_c.ph = ph;
        ck_c.lp = lp;
    }
}

/* the room (the ambience): a faint room tone always, and rain on the window when it rains: a soft patter, a low
 * drum on the sill, drops ticking on the pane */
static void render_room(uint32_t n)
{
    uint32_t j;
    float r = fm_clampf(rainf, 0.0f, 1.0f), lvl, gust, la = onepole(5200.0f), ha = onepole(900.0f);
    float ba = onepole(240.0f), tg, ta = onepole(320.0f), rtl;
    rain_g += ((en_playing ? 1.0f : 0.0f) - rain_g) * fm_minf((float)n / (EN_SR * 3.0f), 1.0f);
    gust_ph += (float)n * 0.043f / EN_SR;
    gust_ph = gust_ph >= 1.0f ? gust_ph - 1.0f : gust_ph;
    gust = 0.8f + 0.2f * fm_sin_turns(gust_ph);
    lvl = g_room * rain_g * fm_sqrtf(r) * r * 0.13f * gust;
    rtl = g_room * rain_g * 0.022f;              /* the room's own tone: warm, low, barely there */
    if (rtl > 1e-7f)
        for (j = 0; j < n; j++) {
            float a = noise(&nrng), b = noise(&nrng2);
            rt_l += (a - rt_l) * ta;
            rt_r += (b - rt_r) * ta;
            rt2_l += (rt_l - rt2_l) * ta;
            rt2_r += (rt_r - rt2_r) * ta;
            bufl[j] += rt2_l * rtl * 3.0f;
            bufr[j] += rt2_r * rtl * 3.0f;
        }
    if (lvl < 1e-6f)
        return;
    for (j = 0; j < n; j++) {
        float a = noise(&nrng), b = noise(&nrng2), sl, sr;
        rp_l += (a - rp_l) * la;
        rp_r += (b - rp_r) * la;
        rp_l2 += (rp_l - rp_l2) * ha;
        rp_r2 += (rp_r - rp_r2) * ha;
        rb_l += (a - rb_l) * ba;
        rb_r += (b - rb_r) * ba;
        sl = (rp_l - rp_l2) + rb_l * 0.9f;
        sr = (rp_r - rp_r2) + rb_r * 0.9f;
        bufl[j] += sl * lvl;
        bufr[j] += sr * lvl;
        rvin[j] += (sl + sr) * lvl * 0.1f;
    }
    tg = g_room * rain_g;
    if (en_playing && frand() < (float)n * (1.5f + 22.0f * r * r) / EN_SR) {
        tick_a = tg * (0.02f + 0.05f * frand()) * (0.4f + 0.6f * r);
        tick_p = 0.4f + 0.6f * frand();          /* (the window is on the right) */
    }
    if (tick_a > 1e-6f) {
        float d = tau(0.0012f), pl = 0.6f - 0.4f * tick_p, pr = 0.6f + 0.4f * tick_p;
        for (j = 0; j < n; j++) {
            float x = noise(&nrng) * tick_a, y;
            tick_lp += (x - tick_lp) * 0.6f;
            tick_hp += (tick_lp - tick_hp) * 0.08f;
            y = (tick_lp - tick_hp) * 1.6f;
            bufl[j] += y * pl;
            bufr[j] += y * pr;
            rvin[j] += y * 0.15f;
            tick_a *= d;
        }
    }
}

static void render_space(uint32_t n)
{
    uint32_t j;
    float room = pf(P_ROOM), tone = pf(P_TONE), damp = 0.46f - 0.28f * tone + 0.14f * (1.0f - room);
    float wet = 0.28f + 0.5f * room;
    int i;
    float t60 = 0.8f + 3.0f * room;
    if (t60 != rv_t60) {
        rv_t60 = t60;
        for (i = 0; i < 4; i++)
            rv_g[i] = fm_exp2f(-9.966f * (float)RV_N[i] / (EN_SR * t60));
    }
    for (j = 0; j < n; j++) {
        float in = rvin[j], x[4], sum, yl, yr;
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
    float hp_a = onepole(28.0f), lv_rel = tau(0.6f), lv_att = 1.0f - tau(0.003f);
    for (j = 0; j < n; j++) {
        float l = bufl[j], r = bufr[j], x, vol;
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
        out[2 * j] = (int32_t)(fm_tanhf(l) * 7600000.0f);   /* tanh: never past -0.8 dBFS */
        out[2 * j + 1] = (int32_t)(fm_tanhf(r) * 7600000.0f);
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
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 2.0f;
    static uint32_t pub;
    drain();
    g_tick = en_mix_gain(par[P_MTICK]);
    g_chime = en_mix_gain(par[P_MCHIME]);
    g_box = en_mix_gain(par[P_MBOX]);
    g_room = en_mix_gain(par[P_MROOM]);
    while (n) {
        uint32_t k = n > BLK ? BLK : n, j;
        int nv, s;
        sec_left -= (int32_t)k;
        while (sec_left <= 0) {                  /* the shop's clock: always on, as the device's uptime is */
            sec_left += (int32_t)EN_SR;
            if (en_playing)
                world_second();
            else
                time_second();
        }
        if (en_playing) {
            ticks((int32_t)k);
            winding((int32_t)k);
            chimes((int32_t)k);
            boxes((int32_t)k);
            after_box = bx.on ? 0 : after_box + (int32_t)k;
            if (q_wait >= 0 && after_box > (int32_t)(1.5f * EN_SR)) {
                chime_start(q_wait);
                q_wait = -1;
            }
            if (car_wait && !cp.on && !en_chiming && !bx.on) {
                car_wait = 0;
                box_start(S->carillon - 1, 1);
            }
        }
        clock_ms(k);
        for (j = 0; j < k; j++)
            bufl[j] = bufr[j] = rvin[j] = 0.0f;
        for (s = 0; s < EN_NCLOCK; s++)
            en_ring[s] *= 0.97f;
        nv = render_pool(tv, NTV, k, g_tick, g_tick);
        nv += render_pool(cv, NCV, k, g_chime, g_chime);
        nv += render_pool(bv, NBV, k, g_box, 1.0f);
        en_comb = bx.on ? fm_minf(en_comb + 0.05f, 1.0f) : en_comb * 0.985f;
        render_cuckoo(k);
        render_room(k);
        render_space(k);
        render_bus(out, k, gain);
        en_voices = (uint8_t)nv;
        if (++vu_n >= 64u) {
            float l = fm_sqrtf(vu_acc_l / (float)(k * 64u)), r = fm_sqrtf(vu_acc_r / (float)(k * 64u));
            en_vu_l = en_vu_l + (fm_minf(l * 4.0f, 1.2f) - en_vu_l) * 0.45f;
            en_vu_r = en_vu_r + (fm_minf(r * 4.0f, 1.2f) - en_vu_r) * 0.45f;
            vu_acc_l = vu_acc_r = 0.0f;
            vu_n = 0;
        }
        if (++pub >= 128u) {                     /* the world for the UI, every 0.2 s */
            pub = 0;
            world_publish();
        }
        out += 2 * k;
        n -= k;
    }
}
