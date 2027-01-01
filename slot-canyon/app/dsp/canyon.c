/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * SLOT CANYON: ashtonwallen, 2026 */
/* The instrument (canyon.h). One compilation unit, -O2. The command queue and the render's shape are AMB-1's (by way
 * of FELT PIANO, CAVE, GLASS HARP, WIND ORGAN and WHEAT FIELD). */
#include "canyon.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Wind", 0, 100, 55},   {"Gusts", 0, 100, 50}, {"Light", 1, 4, 2},    {"Day", 0, 100, 50},
    {"Breath", 0, 100, 40}, {"Tone", 0, 100, 50},  {"Lines", 0, 100, 50}, {"Room", 0, 100, 55},
    {"Width", 0, 100, 70},  {"Sand", 0, 100, 30},  {"Touch", 0, 100, 70},
    {"Canyon", 0, 100, EN_MIX0}, {"Deep", 0, 100, EN_MIX0}, {"Wind", 0, 100, 60}, {"Echo", 0, 100, EN_MIX0},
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
int en_day_minutes(int v)                        /* 22 minutes .. 90 .. 6 hours */
{
    int m = (int)(90.0f * fm_exp2f((float)(v - 50) * 0.04f) + 0.5f);
    return m > 100 ? (m + 5) / 10 * 10 : m;
}
void en_param_text(int i, int v, char *buf)
{
    if (i == P_SAND && v == 0) {
        put_s(buf, "None");
    } else if ((i == P_TOUCH || i == P_LINES) && v == 0) {
        put_s(buf, "Off");
    } else if (i == P_LIGHT) {
        put_s(put_u(buf, (uint32_t)v), v == 1 ? " gust" : " gusts");
    } else if (i == P_DAY) {
        put_s(put_u(buf, (uint32_t)en_day_minutes(v)), " min");
    } else if (i >= P_MCANYON && i <= P_MECHO) { /* the mix: in dB */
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

/* ------------------------------------------------------------- presets --- */
/* A place the light falls on, and its chord: the root (a pitch class above the tonic), its kind (KIND), the drone, the
 * six bends low to high, and two lines for the small hollows at the mouth, a call and an answer, each up to four notes
 * (X: no more) with their lengths in beats. All in semitones from the tonic. Written by hand; the bends are voice-led (from a
 * place to the next, the low two move at most a fourth, the others at most a minor third), and within a chord no two notes
 * are a minor second or a minor ninth apart (tests/host/canyon_test.c checks every one). */
#define X 99
typedef struct {
    int8_t root, kind, bass, v[EN_NB], l[2][4];
    uint8_t d[2][4];
} chd_t;
enum { TB_CLAY, TB_BOTTLE, TB_PIPE, TB_STONE };  /* how the hollows sound */
typedef struct {
    const char *name, *scale;
    int8_t v[P_NSTYLE];
    uint8_t tonic, tb, just, hour4, rock;        /* hour4: the hour it is found at, in quarters */
    uint8_t beat, echo;                          /* a line's beat, the far wall's echo: hundredths of a second */
    int8_t trim;                                 /* its level, tenths of a dB */
    chd_t ch[EN_NC];
} preset_t;
static const char *const KIND[12][2] = {
    {"", "major"}, {"add9", "add 9"}, {"6", "6"}, {"6/9", "6 9"}, {"7", "7"}, {"maj7", "major 7"},
    {"maj9", "major 9"}, {"m", "minor"}, {"m7", "minor 7"}, {"m9", "minor 9"}, {"m11", "minor 11"}, {"sus", "sus"}};
const char *en_chord_kind(int q, int spoken) { return KIND[(q % 12 + 12) % 12][spoken != 0]; }

static const preset_t PRESETS[EN_NSTYLES] = {
    /* Wind Gusts Light Day | Breath Tone Lines Room | Width Sand; the tonic, the timbre, just tuning, the hour, the rock,
     * the beat, the echo, the trim */
    {"Desert Varnish", "Dorian", {55, 50, 2, 50, 40, 50, 50, 55, 70, 30}, 48, TB_CLAY, 0, 70, 0, 85, 92, 11,
     {{0, 9, -12, {-5, 0, 3, 7, 10, 14}, {{19, 22, 24, X}, {26, 24, 19, X}}, {{2, 1, 4, 0}, {2, 1, 4, 0}}},
      {5, 3, -12, {-5, 0, 5, 7, 9, 14}, {{21, 24, 26, X}, {24, 21, 19, X}}, {{2, 1, 4, 0}, {2, 1, 4, 0}}},
      {7, 10, -17, {-5, 2, 5, 7, 10, 12}, {{22, 26, 29, X}, {26, 24, 22, X}}, {{2, 1, 4, 0}, {2, 1, 4, 0}}},
      {10, 3, -14, {-7, 2, 5, 7, 10, 12}, {{26, 24, 22, X}, {19, 22, 24, X}}, {{2, 1, 4, 0}, {1, 1, 5, 0}}},
      {3, 6, -9, {-2, 3, 5, 7, 10, 14}, {{19, 22, 29, X}, {26, 24, 22, X}}, {{1, 1, 5, 0}, {2, 1, 4, 0}}},
      {2, 8, -10, {-3, 2, 5, 9, 12, 14}, {{21, 24, 31, 29}, {26, 24, 21, X}}, {{1, 1, 2, 4}, {2, 1, 4, 0}}},
      {7, 8, -17, {-5, 2, 5, 10, 12, 14}, {{22, 26, 31, X}, {29, 26, 24, 22}}, {{1, 1, 5, 0}, {1, 1, 1, 4}}},
      {0, 11, -12, {-5, 0, 5, 7, 10, 14}, {{17, 19, 22, X}, {26, 22, 24, X}}, {{2, 1, 4, 0}, {2, 1, 5, 0}}}}},
    {"Cottonwood Leaf", "major pentatonic", {62, 50, 2, 50, 45, 55, 60, 45, 75, 15}, 50, TB_BOTTLE, 0, 29, 1, 80, 70, 20,
     {{0, 3, -12, {-5, 0, 4, 7, 9, 14}, {{19, 21, 26, X}, {24, 21, 19, X}}, {{1, 1, 4, 0}, {1, 1, 4, 0}}},
      {9, 10, -15, {-3, 4, 7, 9, 12, 14}, {{21, 24, 28, X}, {26, 24, 21, X}}, {{1, 1, 4, 0}, {1, 1, 4, 0}}},
      {2, 11, -10, {-3, 2, 7, 9, 12, 14}, {{21, 26, 31, X}, {26, 24, 21, X}}, {{1, 1, 4, 0}, {1, 1, 4, 0}}},
      {7, 11, -17, {-5, 2, 4, 7, 9, 14}, {{31, 28, 26, X}, {21, 19, 14, X}}, {{1, 1, 4, 0}, {1, 1, 5, 0}}},
      {5, 6, -7, {0, 5, 7, 9, 12, 16}, {{24, 26, 31, X}, {28, 26, 24, X}}, {{1, 1, 4, 0}, {1, 1, 4, 0}}},
      {0, 1, -8, {0, 4, 7, 12, 14, 16}, {{28, 31, 33, 31}, {28, 26, 24, X}}, {{1, 1, 1, 4}, {1, 1, 4, 0}}},
      {2, 8, -10, {-3, 2, 5, 9, 12, 14}, {{26, 29, 33, X}, {29, 26, 24, X}}, {{1, 1, 4, 0}, {1, 1, 4, 0}}},
      {7, 11, -17, {-5, 2, 5, 7, 12, 14}, {{26, 24, 19, X}, {21, 24, 26, X}}, {{2, 1, 4, 0}, {1, 1, 5, 0}}}}},
    {"Petrified Dune", "Aeolian", {60, 35, 2, 60, 45, 35, 45, 85, 60, 45}, 45, TB_STONE, 0, 74, 2, 110, 120, 8,
     {{0, 8, -12, {0, 7, 10, 12, 15, 19}, {{19, 24, 26, 24}, {29, 26, 24, X}}, {{2, 1, 3, 4}, {2, 1, 5, 0}}},
      {8, 6, -4, {3, 8, 10, 12, 15, 19}, {{24, 27, 31, X}, {29, 27, 24, X}}, {{2, 1, 5, 0}, {2, 1, 5, 0}}},
      {3, 1, -14, {-2, 7, 10, 15, 17, 19}, {{22, 27, 29, X}, {31, 29, 27, X}}, {{2, 1, 5, 0}, {2, 1, 5, 0}}},
      {7, 8, -5, {2, 7, 10, 14, 17, 19}, {{29, 26, 22, X}, {24, 22, 19, X}}, {{2, 1, 5, 0}, {1, 1, 5, 0}}},
      {5, 9, -7, {0, 5, 8, 12, 15, 19}, {{29, 27, 24, X}, {27, 29, 31, X}}, {{2, 1, 5, 0}, {1, 1, 5, 0}}},
      {8, 3, -4, {3, 8, 10, 12, 15, 17}, {{27, 29, 34, X}, {32, 29, 27, X}}, {{1, 1, 5, 0}, {1, 1, 5, 0}}},
      {10, 2, -14, {2, 7, 10, 14, 17, 19}, {{29, 31, 34, X}, {31, 29, 26, X}}, {{1, 1, 5, 0}, {1, 1, 5, 0}}},
      {7, 11, -5, {2, 7, 12, 14, 17, 19}, {{26, 24, 19, X}, {29, 26, 24, X}}, {{2, 1, 5, 0}, {2, 1, 5, 0}}}}},
    {"Redbud", "Lydian", {60, 50, 2, 50, 35, 65, 60, 50, 80, 10}, 53, TB_STONE, 0, 38, 3, 75, 80, 36,
     {{0, 6, -12, {-5, 0, 2, 4, 7, 11}, {{19, 23, 26, X}, {23, 21, 19, X}}, {{1, 1, 4, 0}, {1, 1, 4, 0}}},
      {2, 3, -12, {-3, 2, 4, 6, 9, 11}, {{21, 23, 28, X}, {26, 23, 21, X}}, {{1, 1, 4, 0}, {1, 1, 4, 0}}},
      {11, 8, -13, {-6, -1, 2, 6, 9, 11}, {{18, 21, 26, X}, {23, 21, 18, X}}, {{1, 1, 4, 0}, {1, 1, 4, 0}}},
      {4, 10, -20, {-8, -1, 2, 7, 9, 11}, {{23, 21, 19, X}, {14, 16, 23, X}}, {{2, 1, 4, 0}, {1, 1, 5, 0}}},
      {9, 9, -15, {-8, -3, 0, 4, 7, 11}, {{16, 19, 23, X}, {21, 19, 16, X}}, {{1, 1, 4, 0}, {1, 1, 4, 0}}},
      {2, 2, -22, {-10, -3, 2, 6, 9, 11}, {{18, 23, 26, X}, {28, 26, 23, X}}, {{1, 1, 4, 0}, {2, 1, 4, 0}}},
      {7, 1, -13, {-5, -1, 2, 7, 9, 11}, {{26, 23, 21, X}, {19, 21, 23, X}}, {{2, 1, 4, 0}, {1, 1, 4, 0}}},
      {0, 6, -12, {-5, 0, 2, 6, 9, 11}, {{18, 21, 23, X}, {26, 23, 18, X}}, {{1, 1, 4, 0}, {1, 1, 4, 0}}}}},
    {"Tinaja", "just tuning", {50, 40, 3, 50, 35, 45, 55, 65, 60, 15}, 47, TB_STONE, 1, 64, 4, 85, 100, 30,
     {{0, 4, -12, {-5, 0, 4, 10, 12, 16}, {{19, 22, 24, X}, {26, 24, 19, X}}, {{2, 1, 4, 0}, {2, 1, 4, 0}}},
      {0, 1, -12, {-5, 0, 4, 7, 12, 14}, {{28, 26, 24, X}, {19, 24, 26, X}}, {{2, 1, 4, 0}, {2, 1, 5, 0}}},
      {5, 1, -7, {0, 5, 7, 9, 12, 17}, {{21, 24, 29, X}, {31, 29, 24, X}}, {{2, 1, 4, 0}, {2, 1, 4, 0}}},
      {7, 0, -17, {-5, 2, 7, 11, 14, 19}, {{23, 26, 31, X}, {26, 23, 19, X}}, {{2, 1, 4, 0}, {2, 1, 4, 0}}},
      {9, 8, -15, {-3, 4, 7, 12, 16, 19}, {{24, 28, 31, X}, {33, 31, 28, X}}, {{2, 1, 4, 0}, {2, 1, 4, 0}}},
      {5, 6, -7, {0, 5, 9, 12, 16, 19}, {{24, 28, 33, X}, {31, 28, 24, X}}, {{2, 1, 4, 0}, {2, 1, 4, 0}}},
      {4, 8, -8, {-1, 4, 7, 11, 14, 19}, {{23, 26, 28, X}, {31, 28, 23, X}}, {{2, 1, 4, 0}, {2, 1, 4, 0}}},
      {7, 11, -17, {-5, 2, 5, 12, 14, 19}, {{31, 26, 24, X}, {26, 24, 19, X}}, {{2, 1, 4, 0}, {2, 1, 5, 0}}}}},
    {"Two Liters Each", "Mixolydian", {66, 60, 2, 45, 50, 55, 60, 40, 80, 40}, 50, TB_PIPE, 0, 62, 5, 65, 60, -7,
     {{0, 1, -12, {-5, 0, 4, 7, 12, 14}, {{19, 21, 24, X}, {26, 24, 19, X}}, {{1, 1, 4, 0}, {1, 1, 4, 0}}},
      {10, 3, -12, {-5, 2, 5, 7, 10, 14}, {{17, 19, 22, X}, {24, 22, 17, X}}, {{1, 1, 4, 0}, {1, 1, 4, 0}}},
      {5, 3, -19, {0, 5, 7, 9, 12, 14}, {{21, 24, 26, X}, {29, 26, 24, X}}, {{1, 1, 4, 0}, {1, 1, 4, 0}}},
      {0, 1, -12, {-5, 0, 4, 7, 12, 14}, {{28, 26, 24, X}, {19, 24, 26, X}}, {{1, 1, 4, 0}, {1, 1, 4, 0}}},
      {7, 8, -17, {-5, 2, 5, 7, 10, 14}, {{22, 26, 29, X}, {26, 24, 22, X}}, {{1, 1, 4, 0}, {1, 1, 4, 0}}},
      {10, 1, -14, {-7, 2, 5, 10, 12, 14}, {{24, 26, 29, X}, {31, 29, 26, X}}, {{1, 1, 4, 0}, {1, 1, 4, 0}}},
      {5, 2, -19, {-7, 0, 5, 9, 12, 14}, {{29, 26, 24, X}, {21, 24, 26, X}}, {{2, 1, 4, 0}, {1, 1, 4, 0}}},
      {0, 11, -12, {-5, 0, 5, 7, 12, 14}, {{17, 19, 24, X}, {26, 24, 19, X}}, {{1, 1, 4, 0}, {1, 1, 4, 0}}}}},
    {"Pour-Over", "major sevenths", {62, 40, 2, 60, 30, 45, 55, 60, 65, 10}, 52, TB_CLAY, 0, 50, 6, 80, 90, 26,
     {{0, 6, -12, {-5, 0, 2, 4, 7, 11}, {{14, 16, 19, X}, {23, 21, 19, X}}, {{2, 1, 4, 0}, {2, 1, 4, 0}}},
      {9, 9, -15, {-8, -3, 0, 4, 7, 11}, {{16, 19, 23, X}, {26, 23, 21, X}}, {{2, 1, 4, 0}, {2, 1, 4, 0}}},
      {2, 8, -22, {-10, -3, 0, 5, 9, 12}, {{16, 21, 24, X}, {26, 24, 21, X}}, {{2, 1, 4, 0}, {2, 1, 4, 0}}},
      {7, 11, -17, {-10, -3, 0, 5, 7, 9}, {{21, 19, 14, X}, {19, 21, 24, X}}, {{2, 1, 4, 0}, {2, 1, 4, 0}}},
      {5, 6, -19, {-12, -3, 0, 4, 7, 9}, {{24, 21, 19, X}, {16, 19, 21, X}}, {{2, 1, 4, 0}, {2, 1, 4, 0}}},
      {4, 8, -20, {-8, -1, 2, 4, 7, 11}, {{19, 23, 28, X}, {26, 23, 19, X}}, {{1, 1, 5, 0}, {2, 1, 4, 0}}},
      {2, 8, -22, {-10, -3, 0, 5, 9, 12}, {{26, 24, 21, X}, {16, 19, 21, X}}, {{2, 1, 4, 0}, {1, 1, 4, 0}}},
      {7, 11, -17, {-10, -3, 0, 5, 7, 9}, {{19, 21, 26, X}, {24, 21, 19, X}}, {{2, 1, 4, 0}, {2, 1, 5, 0}}}}},
    {"Chockstone", "Dorian", {82, 80, 1, 40, 50, 65, 60, 40, 85, 60}, 51, TB_PIPE, 0, 72, 7, 55, 55, -13,
     {{0, 8, -12, {-5, 0, 3, 7, 10, 12}, {{24, 27, 29, 31}, {29, 27, 24, X}}, {{1, 1, 1, 4}, {1, 1, 4, 0}}},
      {10, 3, -14, {-7, 2, 5, 7, 10, 12}, {{22, 26, 29, X}, {26, 24, 22, X}}, {{1, 1, 4, 0}, {1, 1, 4, 0}}},
      {5, 2, -19, {-7, 0, 5, 9, 12, 14}, {{21, 24, 29, X}, {26, 24, 21, X}}, {{1, 1, 4, 0}, {1, 1, 4, 0}}},
      {0, 11, -12, {-5, 0, 5, 7, 10, 12}, {{22, 24, 19, X}, {17, 22, 24, X}}, {{1, 1, 4, 0}, {1, 1, 5, 0}}},
      {3, 6, -9, {-2, 3, 5, 7, 10, 14}, {{19, 22, 26, X}, {29, 26, 22, X}}, {{1, 1, 4, 0}, {1, 1, 4, 0}}},
      {5, 3, -19, {0, 5, 7, 9, 12, 14}, {{24, 26, 29, 31}, {29, 26, 24, X}}, {{1, 1, 1, 4}, {1, 1, 4, 0}}},
      {7, 10, -17, {-5, 2, 5, 10, 12, 14}, {{22, 26, 31, X}, {29, 26, 24, X}}, {{1, 1, 4, 0}, {1, 1, 4, 0}}},
      {10, 1, -14, {-7, 2, 5, 10, 12, 14}, {{26, 24, 22, X}, {17, 22, 24, X}}, {{1, 1, 4, 0}, {1, 1, 5, 0}}}}},
    {"Crossbedding", "suspended", {52, 35, 2, 55, 65, 35, 40, 75, 60, 25}, 46, TB_BOTTLE, 0, 78, 8, 62, 110, -3,
     {{0, 11, -12, {-5, 0, 5, 7, 12, 14}, {{19, 24, 26, X}, {29, 26, 24, X}}, {{3, 2, 5, 0}, {3, 2, 5, 0}}},
      {10, 3, -14, {-7, 0, 5, 7, 10, 12}, {{17, 22, 24, X}, {26, 24, 19, X}}, {{3, 2, 5, 0}, {3, 2, 5, 0}}},
      {8, 3, -16, {-4, 3, 5, 8, 10, 12}, {{24, 22, 27, X}, {29, 27, 24, X}}, {{3, 2, 5, 0}, {3, 2, 5, 0}}},
      {7, 10, -17, {-5, 2, 5, 7, 10, 12}, {{22, 24, 26, X}, {26, 24, 19, X}}, {{3, 2, 5, 0}, {3, 2, 5, 0}}},
      {3, 6, -9, {-2, 3, 5, 7, 10, 14}, {{19, 22, 26, X}, {29, 26, 22, X}}, {{3, 2, 5, 0}, {3, 2, 5, 0}}},
      {5, 11, -7, {0, 5, 7, 10, 12, 14}, {{24, 26, 31, X}, {29, 26, 24, X}}, {{3, 2, 5, 0}, {3, 2, 5, 0}}},
      {0, 9, -12, {-5, 3, 7, 10, 12, 14}, {{26, 29, 31, X}, {22, 26, 24, X}}, {{3, 2, 5, 0}, {3, 2, 5, 0}}},
      {0, 11, -12, {-5, 2, 5, 10, 12, 14}, {{29, 26, 24, X}, {22, 24, 26, X}}, {{3, 2, 5, 0}, {3, 2, 6, 0}}}}},
    {"Datura", "minor ninths", {45, 40, 3, 70, 50, 30, 45, 80, 55, 10}, 49, TB_CLAY, 0, 82, 9, 75, 130, 33,
     {{0, 9, -12, {-5, 0, 3, 7, 10, 14}, {{12, 19, X, X}, {22, 17, 19, X}}, {{3, 5, 0, 0}, {2, 1, 5, 0}}},
      {8, 6, -16, {-9, 0, 3, 7, 10, 12}, {{15, 22, X, X}, {24, 22, 19, X}}, {{3, 5, 0, 0}, {2, 1, 5, 0}}},
      {5, 10, -19, {-7, 0, 3, 8, 10, 12}, {{17, 24, X, X}, {22, 24, 17, X}}, {{3, 5, 0, 0}, {2, 1, 5, 0}}},
      {7, 8, -17, {-5, 2, 5, 7, 10, 14}, {{19, 26, X, X}, {24, 22, 19, X}}, {{3, 5, 0, 0}, {2, 1, 5, 0}}},
      {3, 6, -9, {-2, 3, 5, 7, 10, 14}, {{22, 17, X, X}, {19, 22, 26, X}}, {{3, 5, 0, 0}, {2, 1, 5, 0}}},
      {10, 3, -14, {-7, 2, 5, 7, 10, 12}, {{26, 24, X, X}, {22, 19, 17, X}}, {{3, 5, 0, 0}, {2, 1, 5, 0}}},
      {5, 8, -19, {-7, 0, 3, 8, 12, 15}, {{24, 27, X, X}, {24, 22, 17, X}}, {{3, 5, 0, 0}, {2, 1, 5, 0}}},
      {7, 11, -17, {-5, 0, 5, 7, 12, 14}, {{24, 19, X, X}, {17, 19, 24, X}}, {{3, 5, 0, 0}, {2, 1, 6, 0}}}}},
    {"Sidewinder", "Phrygian", {64, 50, 2, 50, 45, 55, 50, 55, 75, 60}, 50, TB_PIPE, 0, 67, 10, 75, 85, -4,
     {{0, 8, -12, {-5, 0, 3, 7, 10, 12}, {{19, 24, 22, 19}, {15, 17, 19, X}}, {{1, 3, 1, 4}, {1, 1, 5, 0}}},
      {1, 6, -11, {-4, 1, 3, 5, 8, 12}, {{20, 24, 22, 20}, {17, 20, 15, X}}, {{1, 3, 1, 4}, {1, 1, 5, 0}}},
      {3, 3, -21, {-2, 3, 5, 7, 10, 12}, {{22, 27, 24, 22}, {19, 22, 24, X}}, {{1, 3, 1, 4}, {1, 1, 5, 0}}},
      {5, 10, -19, {-7, 0, 3, 8, 10, 12}, {{24, 22, 20, X}, {17, 20, 22, X}}, {{2, 1, 5, 0}, {1, 1, 5, 0}}},
      {10, 9, -14, {-7, -2, 1, 5, 8, 12}, {{17, 22, 20, 17}, {24, 27, 29, X}}, {{1, 3, 1, 4}, {1, 1, 5, 0}}},
      {8, 1, -16, {-9, 0, 3, 8, 10, 12}, {{27, 24, 22, X}, {20, 22, 24, X}}, {{3, 1, 5, 0}, {1, 1, 5, 0}}},
      {1, 6, -11, {-4, 1, 3, 5, 8, 12}, {{24, 29, 27, 24}, {22, 20, 17, X}}, {{1, 3, 1, 4}, {1, 1, 5, 0}}},
      {0, 11, -12, {-5, 0, 5, 7, 10, 12}, {{19, 17, 24, X}, {22, 17, 19, X}}, {{1, 1, 5, 0}, {1, 1, 5, 0}}}}},
    {"Elbow Room", "major", {58, 65, 2, 45, 40, 65, 75, 45, 85, 15}, 52, TB_CLAY, 0, 34, 11, 55, 65, 31,
     {{0, 1, -12, {-5, 0, 4, 7, 12, 14}, {{28, 26, 24, 19}, {19, 24, 26, X}}, {{1, 1, 1, 4}, {1, 1, 4, 0}}},
      {7, 1, -13, {-5, 2, 7, 9, 11, 14}, {{26, 23, 21, 19}, {21, 23, 26, X}}, {{1, 1, 1, 4}, {1, 1, 4, 0}}},
      {9, 10, -15, {-3, 4, 7, 9, 12, 14}, {{24, 26, 28, 31}, {28, 26, 24, X}}, {{1, 1, 1, 4}, {1, 1, 4, 0}}},
      {5, 3, -7, {0, 5, 7, 9, 12, 14}, {{26, 24, 21, 19}, {21, 24, 26, X}}, {{1, 1, 1, 4}, {1, 1, 4, 0}}},
      {0, 1, -8, {0, 4, 7, 12, 14, 16}, {{31, 28, 26, 28}, {24, 26, 28, X}}, {{1, 1, 1, 4}, {1, 1, 4, 0}}},
      {9, 10, -15, {-3, 4, 7, 12, 14, 16}, {{31, 28, 33, X}, {28, 31, 26, X}}, {{1, 1, 5, 0}, {1, 1, 4, 0}}},
      {5, 6, -7, {0, 5, 7, 9, 12, 16}, {{31, 28, 24, X}, {28, 26, 24, 21}}, {{1, 1, 4, 0}, {1, 1, 1, 4}}},
      {7, 11, -17, {-5, 2, 7, 9, 12, 14}, {{24, 26, 21, X}, {26, 24, 19, X}}, {{1, 1, 4, 0}, {1, 1, 5, 0}}}}},
    {"Canteen", "major", {56, 40, 2, 55, 30, 50, 60, 70, 60, 15}, 49, TB_STONE, 0, 76, 12, 60, 105, 21,
     {{0, 0, -12, {-5, 0, 7, 12, 16, 19}, {{19, 24, 28, X}, {26, 24, 19, X}}, {{2, 2, 5, 0}, {2, 2, 5, 0}}},
      {7, 0, -13, {-5, 2, 7, 11, 14, 19}, {{26, 23, 19, X}, {23, 26, X, X}}, {{2, 2, 5, 0}, {2, 5, 0, 0}}},
      {9, 8, -15, {-3, 4, 7, 12, 16, 19}, {{24, 28, 31, X}, {28, 24, 21, X}}, {{2, 2, 5, 0}, {2, 2, 5, 0}}},
      {5, 1, -7, {0, 5, 9, 12, 17, 19}, {{21, 24, 29, X}, {31, 29, 24, X}}, {{2, 2, 5, 0}, {2, 2, 5, 0}}},
      {0, 0, -8, {0, 4, 7, 12, 16, 19}, {{31, 28, 24, X}, {26, 28, X, X}}, {{2, 2, 5, 0}, {2, 5, 0, 0}}},
      {5, 6, -7, {0, 5, 9, 12, 16, 19}, {{33, 31, 28, X}, {24, 28, X, X}}, {{2, 2, 5, 0}, {2, 5, 0, 0}}},
      {7, 3, -17, {-5, 2, 9, 11, 14, 19}, {{31, 26, 23, X}, {21, 23, 26, X}}, {{2, 2, 5, 0}, {2, 2, 5, 0}}},
      {7, 11, -17, {-5, 2, 7, 12, 14, 19}, {{26, 24, 19, X}, {26, 24, X, X}}, {{2, 2, 5, 0}, {2, 6, 0, 0}}}}},
};
#undef X
#define NONE 99
static const preset_t *ps(int i) { return &PRESETS[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return ps(i)->name; }
const char *en_style_scale(int i) { return ps(i)->scale; }
int en_style_tonic(int i) { return ps(i)->tonic; }
int en_style_rock(int i) { return ps(i)->rock; }
void en_style_recipe(int i, int16_t *par)
{
    int k;
    for (k = 0; k < P_NSTYLE; k++)
        par[k] = ps(i)->v[k];
}
#ifdef EN_HOST
void en_style_chord(int i, int k, en_chord_t *o)
{
    const chd_t *c = &ps(i)->ch[k & 7];
    int j;
    o->root = c->root;
    o->bass = c->bass;
    for (j = 0; j < EN_NB; j++)
        o->v[j] = c->v[j];
    for (j = 0; j < 8; j++) {
        o->l[j >> 2][j & 3] = c->l[j >> 2][j & 3];
        o->d[j >> 2][j & 3] = c->d[j >> 2][j & 3];
    }
}
#endif
/* the keys the nights bring: home, then near ones, and home again; downward for the higher presets */
int en_key_off(int key)
{
    static const int8_t UP[4] = {0, 3, 1, -2}, DN[4] = {0, -3, -5, -1};
    return ps(en_style_i)->tonic <= 50 ? UP[key & 3] : DN[key & 3];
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
enum { C_SET, C_STYLE, C_WORLD, C_PLAY, C_HOLD, C_FF, C_EVENT, C_NOTE, C_PANIC, C_HOUR, C_SEED_HI, C_SEED_LO, C_VISIT };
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
void en_visit(uint32_t seed, int keep_hour)
{
    post(C_SEED_HI, 0, (int)(seed >> 16));
    post(C_SEED_LO, 0, (int)(seed & 0xFFFFu));
    post(C_VISIT, keep_hour, 0);
}
void en_play(int on) { post(C_PLAY, on, 0); }
void en_hold(int on) { post(C_HOLD, on, 0); }
void en_ff(int minutes) { post(C_FF, 0, minutes); }
void en_hour(int h) { post(C_HOUR, h, 0); }
void en_event(int kind) { post(C_EVENT, kind, 0); }
void en_note(int note, int vel) { post(C_NOTE, note, vel); }
void en_panic(void) { post(C_PANIC, 0, 0); }

/* -------------------------------------------------------------- state --- */
volatile uint8_t en_playing, en_style_i, en_held, en_chord_pc, en_chord_q, en_voices, en_b_note[EN_NB], en_v_note[EN_NV], en_v_role[EN_NV];
volatile uint16_t en_chord_pcs;
volatile float en_wind, en_b_amp[EN_NB], en_v_amp[EN_NV], en_v_x[EN_NV], en_light, en_sand, en_sand_x, en_vu_l, en_vu_r;
en_gust_t en_gusts[EN_NG];
volatile uint32_t en_now_ms, en_quiet_ms, en_notes_played, en_chords, en_owl_ms;
#ifdef EN_HOST
void (*en_dbg_note)(uint32_t ms, int note, float vel, int role, int which);
void (*en_dbg_chord)(uint32_t ms, int root_pc, int q, int bass, uint32_t pcs, int place);
void (*en_dbg_event)(uint32_t ms, int kind, const char *what, float v);
#define DBG_EVENT(k, s, v)                                                                                         \
    do {                                                                                                           \
        if (en_dbg_event)                                                                                          \
            en_dbg_event(en_now_ms, (k), (s), (v));                                                                \
    } while (0)
#define DBG_NOTE(m, v, r, x)                                                                                       \
    do {                                                                                                           \
        if (en_dbg_note)                                                                                           \
            en_dbg_note(en_now_ms, (m), (v), (r), (x));                                                            \
    } while (0)
#else
#define DBG_EVENT(k, s, v) ((void)0)
#define DBG_NOTE(m, v, r, x) ((void)0)
#endif

static int16_t par[P_NPARAMS];
static int style_i;
static en_world_t W;                             /* the world playing (the render's) */
static en_world_t WP;                            /* its copy for the UI */
static volatile uint32_t wp_seq;
static uint32_t rng = 0x9E3779B9u, nrng = 0x2545F491u, nrng2 = 0x1B873593u;
static uint32_t ms_rem;

static inline uint32_t xs(uint32_t *s)           /* Marsaglia's xorshift (13, 17, 5) */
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
static float wfrand(en_world_t *w) { return (float)(xs(&w->rng) >> 8) * (1.0f / 16777216.0f); }
static int wrand(en_world_t *w, int n) { return n > 0 ? (int)((xs(&w->rng) >> 8) % (uint32_t)n) : 0; }
static inline float noise(uint32_t *s) { return (float)(int32_t)xs(s) * (1.0f / 2147483648.0f); }
static float pf(int p) { return (float)par[p] * 0.01f; }

#define SN 1024
static float SINT[SN + 1];
static inline __attribute__((always_inline)) float sn(float ph)    /* ph in turns, from 0 up */
{
    float x = ph * (float)SN;
    int32_t i = (int32_t)x;
    float f = x - (float)i;
    i &= SN - 1;
    return SINT[i] + (SINT[i + 1] - SINT[i]) * f;
}
static inline float wrap1(float p) { return p >= 1.0f ? p - 1.0f : p; }
static inline float onepole(float fc) { return 1.0f - fm_expf(-FM_TWO_PI * fc / EN_SR); }
static float smooth01(float x)
{
    x = fm_clampf(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}
static float lerp(float a, float b, float t) { return a + (b - a) * t; }

#define BLK 64
static float bufl[BLK], bufr[BLK], rvin[BLK], ecin[BLK], nz[BLK], nz2[BLK];
static float g_canyon, g_deep, g_wind, g_echo;   /* the mix, as gains */
static float windf, hourf, nightf, noonf;        /* the wind, the hour, how much it is night, midday: finely */
static float play_g;                             /* the place, fading in and out with PLAY */

/* ------------------------------------------------------------- the day --- */
/* the wind through the day, an hour apart: light in the morning, still at midday, best in the evening, hardly any at night */
static float day_wind(float h)
{
    static const uint8_t C[24] = {14, 14, 14, 14, 16, 22, 30, 36, 41, 44, 41, 33, 27, 25, 29, 42, 58, 73, 84, 87, 74, 46, 26, 17};
    int i = (int)h;
    float f = h - (float)i;
    return ((float)C[i % 24] * (1.0f - f) + (float)C[(i + 1) % 24] * f) * 0.01f;
}
float en_night(float h)
{
    if (h < 4.0f || h >= 21.8f)
        return 1.0f;
    if (h < 6.0f)
        return 1.0f - smooth01((h - 4.0f) * 0.5f);
    return h > 20.2f ? smooth01((h - 20.2f) / 1.6f) : 0.0f;
}
float en_noon(float h) { return smooth01((h - 10.3f) / 1.2f) * (1.0f - smooth01((h - 14.2f) / 1.4f)); }
const char *en_part_word(float h)
{
    return h < 4.6f ? "night" : h < 6.2f ? "first light" : h < 10.8f ? "cool morning" : h < 14.9f ? "still midday"
           : h < 16.6f ? "afternoon" : h < 20.3f ? "windy evening" : h < 21.4f ? "last light" : "night";
}

/* ------------------------------------------------------------ the gusts --- */
/* a gust's air at a place p down the canyon (0 the mouth .. 1 the deep end): it arrives, swells, holds and goes; the
 * deeper hollows are bigger, so they take longer to speak and to empty */
static float gust_at(const en_gust_t *g, float p)
{
    float q, u, w, e, r = 1.0f, lv;
    if (g->size <= 0.0f)
        return 0.0f;
    w = 1.0f + 0.7f * p;
    q = g->kind == G_DRAUGHT || g->kind == G_BACK ? 1.0f - p : g->kind == G_NIGHT ? 0.0f : p;
    u = g->t - q * g->travel;
    if (u <= 0.0f)
        return 0.0f;
    if (g->kind == G_AIR)                        /* light air does not reach far down */
        r = smooth01((g->size - 0.05f - 0.62f * q) * 3.4f);
    else if (g->kind == G_BACK)
        r = smooth01((g->size - 0.05f - 0.50f * q) * 3.0f);
    lv = g->kind == G_DRAUGHT ? 0.60f : g->kind == G_NIGHT ? 0.56f : 0.42f + 0.58f * fm_minf(g->size, 1.1f);
    if (u < g->rise * w) {
        e = smooth01(u / (g->rise * w));
    } else {
        u -= (g->rise + g->hold) * w;
        e = u <= 0.0f ? 1.0f : 1.0f - u / (g->fall * w);
        if (e <= 0.0f)
            return 0.0f;
        e = e * e * (0.4f + 0.6f * e);
    }
    return e * r * lv;
}
float en_blow(float p)
{
    float b = 0.0f;
    int i;
    for (i = 0; i < EN_NG; i++)
        b = fm_maxf(b, gust_at(&en_gusts[i], p));
    return b;
}
static void gust_add(int kind, float size, float travel, float rise, float hold, float fall, int mask)
{
    int i, g = 0;
    for (i = 0; i < EN_NG; i++)                  /* a free one, or the oldest */
        if (en_gusts[i].size <= 0.0f) {
            g = i;
            break;
        } else if (en_gusts[i].t > en_gusts[g].t) {
            g = i;
        }
    en_gusts[g].size = 0.0f;
    en_gusts[g].kind = (uint8_t)kind;
    en_gusts[g].mask = (uint8_t)mask;
    en_gusts[g].t = 0.0f;
    en_gusts[g].travel = travel;
    en_gusts[g].rise = rise, en_gusts[g].hold = hold, en_gusts[g].fall = fall;
    en_gusts[g].size = size;
    W.gusts++;
    DBG_EVENT(EV_GUST, kind == G_AIR ? "gust" : kind == G_DRAUGHT ? "draught" : kind == G_NIGHT ? "night" : "back", size);
}

/* ----------------------------------------------------------- the harmony --- */
static const chd_t *chord_now(void) { return &ps(style_i)->ch[W.place & 7]; }
static int base_note(void) { return ps(style_i)->tonic + en_key_off(W.key); }
static float freq_of(int note)                   /* a note, tempered, or pure over the preset's tonic */
{
    static const int8_t JUST[12] = {0, 12, 4, 16, -14, -2, -10, 2, 14, -16, -31, -12};   /* cents off tempered */
    float c = (float)(note - 69) * 100.0f;
    if (ps(style_i)->just)
        c += (float)JUST[((note - base_note()) % 12 + 12) % 12];
    return 440.0f * fm_exp2f(c * (1.0f / 1200.0f));
}

/* ------------------------------------------------------------ the hollows --- */
/* One hollow's sound: the breath (noise through a resonance on the note, and a wider one on its overtone), and inside
 * it the tone: nearly a sine, a twin a hair apart, a little of the second and third partials. Leaned on hard it starts
 * to overblow, to the octave or the twelfth, whichever the chord holds. */
typedef struct {
    float ph, phb, inc, incb;
    float y1, y2, rc, rr, rg;
    float z1, z2, qc, qr, qg;
    float a, b;                                  /* the tone's and the breath's level where the last block ended */
    float gl, gr, send, ech;
    float h2, h3, tw;
} pipe_t;
/* twin, 2nd, 3rd, breath, overtone breath */
static const float TB[4][5] = {{0.16f, 0.055f, 0.075f, 0.80f, 0.55f},     /* clay: round */
                               {0.08f, 0.030f, 0.035f, 1.20f, 0.42f},     /* a blown bottle: a hoot, airy */
                               {0.12f, 0.045f, 0.190f, 0.95f, 0.95f},     /* a stopped pipe: hollow, a chiff */
                               {0.32f, 0.150f, 0.045f, 0.60f, 0.50f}};    /* stone: fuller, slowly beating */

static void res(float f, float bw, float *c, float *rr, float *g)
{
    float r = fm_expf(-FM_PI * bw / EN_SR), w = FM_TWO_PI * f / EN_SR;
    *c = 2.0f * r * fm_cosf(w);
    *rr = r * r;
    *g = fm_sinf(w) * fm_sqrtf(2.0f * (1.0f - r * r)) * 1.7f;
}
static void pipe_tune(pipe_t *p, int note, int over)
{
    float f = freq_of(note), br = pf(P_BREATH);
    p->inc = f / EN_SR;
    p->incb = (f + 0.22f + 0.0011f * f) / EN_SR;
    res(f, f * (0.045f + 0.075f * br) + 12.0f, &p->rc, &p->rr, &p->rg);
    res(f * (float)over, f * 0.55f + 60.0f, &p->qc, &p->qr, &p->qg);
}
/* a place: its side (-1..1), how far off it is (0 at your ear .. 1 deep) */
static void pipe_place(pipe_t *p, float x, float far, float ech)
{
    float pan = x * fm_powf(pf(P_WIDTH) + 0.0001f, 0.6f) * 0.95f, d = 1.0f - 0.62f * far;
    p->gl = fm_sqrtf(1.0f - pan) * d;
    p->gr = fm_sqrtf(1.0f + pan) * d;
    p->send = 0.28f + 0.44f * far;
    p->ech = ech;
}
static void pipe_run(pipe_t *p, uint32_t n, float a1, float b1, float cents, float qb)
{
    uint32_t j;
    float a0 = p->a, b0 = p->b, inv, da, db, ph, phb, inc, incb, y1, y2, z1, z2, k;
    float rc = p->rc, rr = p->rr, rg = p->rg, qc = p->qc, qr = p->qr, qg = p->qg * qb;
    float gl = p->gl, gr = p->gr, sd = p->send, ec = p->ech, h2 = p->h2, h3 = p->h3, tw = p->tw;
    p->a = a1, p->b = b1;
    if (a0 < 1e-6f && a1 < 1e-6f && b0 < 1e-6f && b1 < 1e-6f)
        return;
    inv = 1.0f / (float)n;
    da = (a1 - a0) * inv, db = (b1 - b0) * inv;
    k = 1.0f + cents * 0.00057779f;
    ph = p->ph, phb = p->phb, inc = p->inc * k, incb = p->incb * k;
    y1 = p->y1, y2 = p->y2, z1 = p->z1, z2 = p->z2;
    for (j = 0; j < n; j++) {
        float x = nz[j], y = rc * y1 - rr * y2 + rg * x, z = qc * z1 - qr * z2 + qg * x, s;
        y2 = y1, y1 = y;
        z2 = z1, z1 = z;
        ph = wrap1(ph + inc);
        phb = wrap1(phb + incb);
        s = (sn(ph) + tw * sn(phb) + h2 * sn(ph + ph) + h3 * sn(ph * 3.0f)) * a0 + (y + z) * b0;
        bufl[j] += s * gl;
        bufr[j] += s * gr;
        rvin[j] += s * sd;
        ecin[j] += s * ec;
        a0 += da, b0 += db;
    }
    p->ph = ph, p->phb = phb;
    p->y1 = fm_flush(y1), p->y2 = fm_flush(y2), p->z1 = fm_flush(z1), p->z2 = fm_flush(z2);
}
static float note_lvl(int note)                  /* an even loudness over the range: the low ones stronger */
{
    return fm_exp2f((float)(57 - note) * (1.0f / 12.0f) * 0.42f);
}

/* ---- the bends */
static struct {
    pipe_t p;
    float e, gate, want;                         /* how hard the air blows it now; open, or shut while it changes its note */
    float f1, f2, heard;                         /* the flutter's phases; the strongest since it last was still */
    int note, over;
} bn[EN_NB];
static float bend_p(int i)                       /* how far in each is: not evenly spaced */
{
    static const float P[EN_NB] = {1.0f, 0.82f, 0.59f, 0.42f, 0.17f, 0.0f};
    return P[i];
}

/* ---- the small hollows at the mouth, the keys, the owl */
typedef struct {
    pipe_t p;
    float t, rise, hold, fall, lvl, e, scoop, x;
    int16_t note;
    uint8_t on, held, role;
} vo_t;
static vo_t vo[EN_NV];

static float env_at(const vo_t *v, float t)      /* an S up, held, a long tail */
{
    float u;
    if (t < v->rise)
        return smooth01(t / v->rise);
    if (v->held || t < v->rise + v->hold)
        return 1.0f;
    u = (t - v->rise - v->hold) / v->fall;
    if (u >= 1.0f)
        return 0.0f;
    u = 1.0f - u;
    return u * u * (0.35f + 0.65f * u);
}
static vo_t *vo_get(void)
{
    int i;
    vo_t *v = &vo[0];
    float lo = 1e9f;
    for (i = 0; i < EN_NV; i++)
        if (!vo[i].on)
            return &vo[i];
    for (i = 0; i < EN_NV; i++) {                /* (all busy: the quietest, dying away) */
        float a = vo[i].lvl * vo[i].e + (vo[i].held || vo[i].t < vo[i].rise + vo[i].hold ? 1.0f : 0.0f);
        if (a < lo) {
            lo = a;
            v = &vo[i];
        }
    }
    return v;
}
static void vo_end(vo_t *v, float fall)          /* dying away from where it is, within fall seconds */
{
    float left = v->rise + v->hold + v->fall - v->t;
    if (!v->on || (!v->held && v->t > v->rise + v->hold && left < fall))
        return;
    v->lvl *= env_at(v, v->t);
    v->held = 0;
    v->rise = 0.05f;
    v->hold = 0.0f;
    v->fall = fall;
    v->t = 0.05f;
}
static vo_t *sound(int note, float x, float far, float ech, float lvl, float rise, float hold, float fall, int role)
{
    const float *tb = TB[role == R_OWL ? TB_BOTTLE : ps(style_i)->tb & 3];
    vo_t *v = vo_get();
    float tone = pf(P_TONE) * (1.0f - 0.35f * nightf);
    v->on = 1;
    v->held = 0;
    v->role = (uint8_t)role;
    v->note = (int16_t)note;
    v->x = x;
    v->t = 0.0f;
    v->rise = fm_maxf(rise, 0.05f);
    v->hold = hold;
    v->fall = fm_maxf(fall, 0.1f);
    v->e = 0.0f;
    v->lvl = lvl * note_lvl(note);
    v->scoop = role == R_OWL ? 24.0f : 34.0f;
    pipe_tune(&v->p, note, 3);
    pipe_place(&v->p, x, far, ech);
    v->p.ph = v->p.phb = 0.0f;
    v->p.y1 = v->p.y2 = v->p.z1 = v->p.z2 = 0.0f;
    v->p.a = v->p.b = 0.0f;
    v->p.tw = tb[0] * 0.5f;
    v->p.h2 = tb[1] * (0.4f + 1.2f * tone);
    v->p.h3 = tb[2] * (0.4f + 1.2f * tone);
    en_notes_played++;
    DBG_NOTE(note, lvl, role, 0);
    return v;
}

/* ---- things to come: a short queue, in samples */
#define NPEND 16
static struct {
    int32_t wait;
    float x, far, ech, lvl, rise, hold, fall;
    int16_t note;
    uint8_t role, used;
} pend[NPEND];
static void later(float sec, int note, float x, float far, float ech, float lvl, float rise, float hold, float fall, int role)
{
    int i;
    for (i = 0; i < NPEND; i++)
        if (!pend[i].used) {
            pend[i].used = 1;
            pend[i].wait = (int32_t)(sec * EN_SR);
            pend[i].note = (int16_t)note;
            pend[i].x = x, pend[i].far = far, pend[i].ech = ech, pend[i].lvl = lvl;
            pend[i].rise = rise, pend[i].hold = hold, pend[i].fall = fall;
            pend[i].role = (uint8_t)role;
            return;
        }
}

/* ---- the drone: the whole canyon's lowest note, always there and soft, breathing; two slots crossfade as the chord
 * moves, and it swells when a gust gets down there */
static struct {
    float ph[3], inc[3], amp, tgt;
} gd[2];
static int gd_cur, bass_now;
static float gd_sw, gd_br;
static void drone_to(int note)
{
    int k;
    float f = freq_of(note);
    if (gd[gd_cur].inc[0] == f / EN_SR && gd[gd_cur].tgt > 0.0f)
        return;
    gd[gd_cur].tgt = 0.0f;
    gd_cur ^= 1;
    gd[gd_cur].tgt = 1.0f;
    gd[gd_cur].inc[0] = f / EN_SR;
    gd[gd_cur].inc[1] = (2.0f * f + 0.19f) / EN_SR;
    gd[gd_cur].inc[2] = 3.0f * f / EN_SR;
    for (k = 0; k < 3; k++)
        gd[gd_cur].ph[k] = 0.0f;
}

static int pcs_of(const chd_t *c, int b)
{
    int k;
    uint32_t pcs = 1u << ((b + c->bass + 24) % 12);
    for (k = 0; k < EN_NB; k++)
        pcs |= 1u << ((b + c->v[k]) % 12);
    return (int)pcs;
}
static float gust_wait, chg_wait, back_wait, back_size, light_t, light_len;
static int first_gust, forced;

static void chord_take(int whole)                /* the chord of this place: the bends that change, the drone, the header */
{
    const chd_t *c = chord_now();
    int k, b = base_note(), bass;
    uint32_t pcs = (uint32_t)pcs_of(c, b);
    for (k = 0; k < EN_NB; k++) {
        int m = b + c->v[k];
        float x = (k & 1 ? -1.0f : 1.0f) * (0.16f + 0.13f * (float)k);   /* the canyon winds: left, right, left */
        if (m != bn[k].note || whole) {
            bn[k].note = m;
            bn[k].over = pcs >> ((m + 7) % 12) & 1u ? 3 : 2;
            pipe_tune(&bn[k].p, m, bn[k].over);
        }
        pipe_place(&bn[k].p, x, bend_p(k), k >= 3 ? 0.10f : 0.0f);
        bn[k].want = 1.0f;
        en_b_note[k] = (uint8_t)m;
    }
    bass = b + c->bass;
    while (bass < 31)
        bass += 12;
    while (bass > 42)
        bass -= 12;
    if (b + c->v[0] - bass < 7)                  /* (never crowding the lowest bend) */
        bass -= 12;
    bass_now = bass;
    drone_to(bass);
    en_chord_pc = (uint8_t)((b + c->root) % 12);
    en_chord_q = (uint8_t)c->kind;
    en_chord_pcs = (uint16_t)pcs;
#ifdef EN_HOST
    if (en_dbg_chord)
        en_dbg_chord(en_now_ms, en_chord_pc, c->kind, bass, pcs, W.place | W.form << 4);
#endif
}

/* would this note rub against the chord's bends, its drone or the call? (an answer taken down an octave) */
static int rubs(const chd_t *c, int b, int m)
{
    int k;
    for (k = 0; k < EN_NB; k++) {
        int d = m - (b + c->v[k]);
        d = d < 0 ? -d : d;
        if (d % 12 == 1)
            return 1;
    }
    for (k = 0; k < 8; k++)
        if (c->l[k >> 2][k & 3] != NONE && (b + c->l[k >> 2][k & 3] - m) % 12 == 1)
            return 1;
    return (m - bass_now) % 12 == 1 || m < 48;
}

/* a line on the small hollows at the mouth (the call from the left wall, the answer from the right), or, low, from
 * farther down; returns how long it takes */
static float line(int half, int low, float t0, float size)
{
    const chd_t *c = chord_now();
    float beat = (float)ps(style_i)->beat * 0.01f * (1.0f + 0.14f * nightf + 0.10f * (1.0f - fm_minf(size, 1.0f)));
    float t = t0, side = half ? 0.62f : -0.62f, lv = 0.074f * (0.72f + 0.34f * fm_minf(size, 1.0f));
    int k, n = 0, b = base_note();
    while (n < 4 && c->l[half][n] != NONE)
        n++;
    for (k = 0; k < n && low; k++)
        if (rubs(c, b, b + c->l[half][k] - 12))
            low = 0;
    if (low)
        side *= 0.4f, lv *= 1.05f;
    for (k = 0; k < n; k++) {
        float d = (float)c->d[half][k] * beat * (0.95f + 0.10f * frand()), last = k == n - 1 ? 1.0f : 0.0f;
        float rise = fm_minf(0.16f + 0.10f * d, 0.34f);
        later(t, b + c->l[half][k] - (low ? 12 : 0), side + 0.05f * (float)(c->l[half][k] % 5 - 2), low ? 0.85f : 0.18f,
              low ? 0.22f : 0.42f, lv * (0.84f + 0.04f * fm_minf((float)c->d[half][k], 4.0f)), rise, d * 0.94f - rise * 0.5f,
              1.1f + 0.35f * d + 1.3f * last, R_LINE);
        t += d;
    }
    return t;
}

/* the gust for this place and turn */
static void gust_go(void)
{
    /* the pass's own rise and fall, a call and an answer to each place: strongest at the seventh */
    static const uint8_t ARC[EN_NC][2] = {{84, 92}, {88, 100}, {96, 108}, {88, 80}, {92, 102}, {104, 116}, {122, 110}, {90, 78}};
    static const uint8_t OPEN[8] = {0x3F, 0x3F, 0x3F, 0x3B, 0x37, 0x2F, 0x1F, 0x3F}, DSET[4] = {0x1E, 0x2A, 0x36, 0x1D};
    const int i = W.place & 7, k = W.turn, nt = par[P_LIGHT];
    const int all = forced, half = nt == 1 ? i & 1 : k & 1;
    float size, travel, rise, hold, fall, gk = fm_exp2f((0.5f - pf(P_GUSTS)) * 2.2f), lines = pf(P_LINES), t1 = 0.0f;
    int play, low = 0, kind = G_AIR;
    first_gust = 0;
    size = fm_clampf(windf * 1.12f * (float)ARC[i][half] * 0.01f * (0.91f + 0.18f * frand()), 0.16f, 1.2f);
    if (forced)
        size = fm_maxf(size, 1.05f);
    else if (nightf > 0.6f)
        kind = G_NIGHT;
    else if (noonf > 0.6f && size < 0.52f)
        kind = G_DRAUGHT;
    forced = 0;
    if (kind == G_NIGHT) {                       /* one low note, and time for it to die away */
        gust_add(kind, 0.5f, 0.0f, 3.0f, 1.6f, 5.5f, k & 1 ? 1 : 2);
        gust_wait = (9.5f + 5.0f * frand()) * (0.45f + 0.55f * gk);
        play = 0;
    } else if (kind == G_DRAUGHT) {              /* slow, warm, from the deep end up, a few bends at a time */
        travel = 5.0f + 2.5f * frand();
        gust_add(kind, 0.55f, travel, 2.8f, 2.2f, 6.0f, DSET[irand(4)]);
        gust_wait = travel + 5.0f + (2.0f + 3.0f * frand()) * gk;
        play = half && (i & 1);
        t1 = travel * 0.8f;
    } else {
        /* most take their time; one in five rolls the chord quickly, one in five draws it out */
        int r = irand(5);
        travel = lerp(8.6f, 5.8f, fm_minf(size, 1.0f)) * (r == 0 ? 0.52f : r == 1 ? 1.28f : 0.92f + 0.16f * frand());
        rise = lerp(2.3f, 1.35f, fm_minf(size, 1.0f));
        hold = lerp(0.7f, 1.9f, fm_minf(size, 1.0f));
        fall = lerp(3.6f, 4.8f, fm_minf(size, 1.0f));
        if ((W.form & 1) && i == 4 && !half && !all && size > 0.5f)   /* (once in such a pass it comes up the canyon) */
            kind = G_BACK;
        gust_add(kind, size, travel, rise, hold, fall, all ? 0x3F : OPEN[irand(8)]);
        gust_wait = travel * (0.45f + 0.5f * size) + rise + hold + (2.4f + 5.5f * (1.0f - windf)) * gk * (0.85f + 0.3f * frand());
        if (size > 0.80f && half && (i == 3 || i == 6 || (i == 1 && W.form & 1))) {
            back_wait = travel + 2.5f;           /* the strongest come back up, softly */
            back_size = size * 0.66f;
            gust_wait += 4.5f;
        }
        /* the passes: as written; the calls left to the bends; the answers from farther down; the bends nearly alone */
        play = W.form == 1 ? half : W.form == 3 ? i == 2 || i == 5 || i == 6 : 1;
        low = (W.form == 2 && half) || k == 3;
        if (k == 2)
            play = 0;
        t1 = half ? 0.9f + 1.5f * frand() : 0.3f + 0.5f * frand();   /* (the answer takes its time) */
    }
    if (half && i == 3)                          /* a breath at the half, a longer one at the end */
        gust_wait += 2.0f * gk;
    if (half && i == 7)
        gust_wait += 4.0f * gk;
    play = play ? lines >= 0.5f || frand() < lines * 2.0f : lines > 0.5f && frand() < (lines - 0.5f) * 1.6f;
    if (play) {
        t1 = line(half, low, t1, size);
        gust_wait = fm_maxf(gust_wait, t1 + 1.6f);
    }
    light_t = 0.0f;
    light_len = gust_wait;
}

/* the next gust is due: the light may have moved on to the next place, and then the bends that change fall silent first */
static void gust_next(void)
{
    const chd_t *c;
    int k, b, busy = 0, lines = 0;
    uint32_t pcs;
    if (first_gust) {
        chord_take(1);
        gust_go();
        return;
    }
    if (++W.turn < par[P_LIGHT]) {
        gust_go();
        return;
    }
    W.turn = 0;
    W.place = (uint8_t)((W.place + 1) & 7);
    chg_wait = 0.05f;
    if (!W.place) {
        W.form = (uint8_t)((W.form + 1) & 3);
        if (W.key != W.key_to) {                 /* the key the night brought */
            W.key = W.key_to;
            chg_wait = 3.5f;
            DBG_EVENT(EV_NONE, "a new key", (float)en_key_off(W.key));
        }
    }
    c = chord_now();
    b = base_note();
    pcs = (uint32_t)pcs_of(c, b);
    for (k = 0; k < EN_NB; k++)
        if (bn[k].note != b + c->v[k]) {
            bn[k].want = 0.0f;
            busy |= bn[k].e > 0.015f;
        }
    for (k = 0; k < EN_NV; k++)
        if (vo[k].on && vo[k].role != R_KEY && !(pcs >> (vo[k].note % 12) & 1u))
            lines |= vo[k].e > 0.15f, vo_end(&vo[k], 1.0f);
    if (lines)
        chg_wait = fm_maxf(chg_wait, 0.9f);
    if (busy)
        chg_wait = fm_maxf(chg_wait, 1.7f);
    back_wait = -1.0f;
    en_chords++;
}

/* ------------------------------------------------------------- the world --- */
void en_world_fresh(int style, en_world_t *w)
{
    const preset_t *p = ps(style);
    int i;
    for (i = 0; i < (int)sizeof *w; i++)
        ((uint8_t *)w)[i] = 0;
    w->magic = EN_WORLD_MAGIC;
    w->style = (uint8_t)style;
    w->rng = en_hash(0x534C4F54u, (uint32_t)style);
    w->clock = (uint32_t)p->hour4 * 900u;
    w->wind = (uint16_t)(1000.0f * fm_clampf(day_wind((float)p->hour4 * 0.25f) * (0.30f + 1.1f * (float)p->v[P_WIND] * 0.01f), 0.0f, 1.0f));
    w->wx_left = (uint16_t)(4 + wrand(w, 6));
}
int en_world_valid(const en_world_t *w, int style)
{
    return w->magic == EN_WORLD_MAGIC && w->style == style && w->wind <= 1000 && w->wander >= -300 &&
           w->wander <= 300 && w->clock < 86400u && w->place < EN_NC && w->turn < 4 && w->key < 4 && w->key_to < 4 && w->form < 4;
}

static int32_t sec_left;
static int sec_n;
static float clock_rem;

/* the air's filters, and its two levels (near, deep) where the last block ended */
static struct {
    float l1, l2, lh, r1, r2, rh, dl, dl2, dr, dr2, m1, m2, n1, n2, an, ad;
} wn;
/* sand running down a wall: a soft hiss that sinks as it thins out */
static struct {
    float t, len, lvl, l1, l2, h1, am;
} sd = {-1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
static void sand(void)
{
    if (sd.t >= 0.0f)
        return;
    sd.len = 3.5f + 4.0f * frand();
    sd.lvl = 0.6f + 0.4f * frand();
    en_sand_x = frand() < 0.5f ? -0.75f : 0.75f;
    sd.t = 0.0f;
    W.sands++;
    DBG_EVENT(EV_SAND, "sand", sd.lvl);
}

static float wind_to(void)
{
    return fm_clampf(day_wind(hourf) * (0.30f + 1.1f * pf(P_WIND)) + (float)W.wander * 0.001f * (1.0f - 0.7f * nightf), 0.05f, 1.0f);
}
static void hour_set(float h)
{
    hourf = h;
    nightf = en_night(h);
    noonf = en_noon(h);
}
static void world_minute(void)
{
    W.minutes++;
    if (W.wx_left)
        W.wx_left--;
    if (!W.wx_left) {                            /* the weather: a little more wind than the hour's, or less */
        W.wander = (int16_t)((wfrand(&W) - 0.5f) * 240.0f);
        W.wx_left = (uint16_t)(4 + wrand(&W, 9));
    }
    if (wfrand(&W) < pf(P_SAND) * (0.12f + 0.30f * windf) * (1.0f - 0.6f * nightf))
        sand();
}
static void world_second(void)
{
    float before = hourf;
    if (!en_held) {                              /* (the nights go by at two and a half times the pace) */
        uint32_t whole;
        clock_rem += 86400.0f / ((float)en_day_minutes(par[P_DAY]) * 60.0f) * 0.83f * (1.0f + 1.5f * nightf);
        whole = (uint32_t)clock_rem;
        clock_rem -= (float)whole;
        W.clock = (W.clock + whole) % 86400u;
    }
    hour_set((float)W.clock * (1.0f / 3600.0f));
    if (before < 2.0f && hourf >= 2.0f) {        /* the depth of the night: a near key, at the next pass */
        W.days++;
        W.key_to = (uint8_t)((W.key_to + 1) & 3);
    }
    windf += (wind_to() - windf) * (1.0f / 25.0f);
    W.wind = (uint16_t)(fm_clampf(windf, 0.0f, 1.0f) * 1000.0f);
    en_wind = windf;
    if (++sec_n >= 60) {
        sec_n = 0;
        world_minute();
    }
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

/* an owl a long way off: one soft call, by night, on the chord's root, or on its fifth where a major seventh is */
static float owl_wait = 20.0f;
static void owl(void)
{
    static const float AT[2][5] = {{0.0f, 0.85f, 1.22f, 2.05f, 2.95f}, {0.0f, 1.3f, 1.72f, 2.7f, -1.0f}},
                       LEN[2][5] = {{0.34f, 0.12f, 0.12f, 0.40f, 0.44f}, {0.50f, 0.14f, 0.14f, 0.56f, 0.0f}};
    int k, s = irand(2), m = en_chord_pc;
    float x = frand() < 0.5f ? -0.5f : 0.5f, lv = 0.036f + 0.013f * frand();
    if (en_chord_pcs >> ((m + 11) % 12) & 1u)
        m += 7;
    while (m < 58)
        m += 12;
    for (k = 0; k < 5 && AT[s][k] >= 0.0f; k++)
        later(0.02f + AT[s][k], m, x, 1.0f, 0.5f, lv * (k == 1 || k == 2 ? 0.75f : 1.0f), 0.09f, LEN[s][k], 0.22f, R_OWL);
    en_owl_ms = en_now_ms ? en_now_ms : 1u;
    DBG_EVENT(EV_OWL, "an owl", lv);
}
static void owls(float dt)
{
    if (nightf < 0.5f)
        return;
    owl_wait -= dt;
    if (owl_wait <= 0.0f && gust_wait > 4.5f && chg_wait < 0.0f) {   /* (a whole call to one chord) */
        owl();
        owl_wait = 24.0f + 34.0f * frand();
    }
}

/* ------------------------------------------------------------- the space --- */
/* the canyon's walls: a long reverb (three diffusers, eight damped lines through a Householder mix, two of them moving a
 * little), and one clear echo from the far wall. All of it at half the rate: stone gives back no highs to speak of */
static const int RV_N[8] = {1553, 1777, 2029, 2311, 2617, 2969, 3361, 3803}, AP_N[3] = {151, 233, 379};
static float rv_buf[1553 + 1777 + 2029 + 2311 + 2617 + 2969 + 3361 + 3803 + 151 + 233 + 379] EN_POOL;
static float *rv_d[8], *ap_d[3];
static int rv_p[8], ap_p[3];
static float rv_lp[8], rv_g[8], rv_hp, rv_ol, rv_or, rv_m1, rv_m2;
static float rv_t60 = -1.0f;
static float hp_l, hp_r, lev;                    /* the bus: no rumble; the leveller */
#define EC_N 29000                               /* 1.3 s */
static int16_t ec_buf[EC_N] EN_POOL;
static int ec_w;
static float ec_lp, ec_hp, ec_fb;

/* -------------------------------------------------------------- render --- */
static uint8_t key_v[128];
static void quiet(void)
{
    int i;
    for (i = 0; i < EN_NV; i++)
        vo[i].on = 0;
    for (i = 0; i < NPEND; i++)
        pend[i].used = 0;
    for (i = 0; i < EN_NG; i++)
        en_gusts[i].size = 0.0f;
    for (i = 0; i < 128; i++)
        key_v[i] = 0;
    for (i = 0; i < EN_NB; i++) {
        bn[i].e = 0.0f;
        bn[i].gate = bn[i].want = 1.0f;
        bn[i].note = 0;
        bn[i].heard = 0.0f;
    }
    gd[0].amp = gd[1].amp = gd[0].tgt = gd[1].tgt = 0.0f;
    gd_sw = 0.0f;
    chg_wait = back_wait = -1.0f;
    sd.t = -1.0f;
    en_sand = 0.0f;
}
static void world_take(void)                     /* after a new world: its derived state */
{
    quiet();
    windf = (float)W.wind * 0.001f;
    en_wind = windf;
    hour_set((float)W.clock * (1.0f / 3600.0f));
    clock_rem = 0.0f;
    first_gust = 1;
    W.turn = 0;                                  /* (a place from its call) */
    en_light = (float)W.place;
    light_t = 0.0f, light_len = 10.0f;
    gust_wait = 0.4f;
    forced = 0;
    chord_take(1);
    world_publish();
}

/* a key: the hollow on the chord tone nearest it, while it is held; its side by its pitch */
static void key(int note, int vel)
{
    int m, d, best = -1;
    note &= 127;
    if (key_v[note]) {
        vo_t *v = &vo[key_v[note] - 1];
        if (v->on && v->held && v->role == R_KEY)
            vo_end(v, 2.2f);
        key_v[note] = 0;
    }
    if (!vel || par[P_TOUCH] == 0)
        return;
    for (d = 0; d < 12 && best < 0; d++) {
        m = note + d;
        if (en_chord_pcs >> (m % 12) & 1u)
            best = m;
        else if (note >= d && en_chord_pcs >> ((note - d) % 12) & 1u)
            best = note - d;
    }
    if (best < 24 || best > 100)
        return;
    {
        vo_t *v = sound(best, fm_clampf(((float)note - 66.0f) / 18.0f, -0.9f, 0.9f), 0.2f, 0.3f,
                        (0.022f + 0.07f * pf(P_TOUCH)) * (0.6f + 0.4f * (float)vel / 127.0f), 0.16f, 0.0f, 2.2f, R_KEY);
        v->held = 1;
        key_v[note] = (uint8_t)(v - vo + 1);
    }
}

static void play_on(int on)
{
    if (on && !en_playing) {
        en_playing = 1;
        gust_wait = 0.4f;
    } else if (!on && en_playing) {              /* resting: no new gusts; what sounds, dies away */
        int i;
        en_playing = 0;
        for (i = 0; i < NPEND; i++)
            pend[i].used = 0;
        back_wait = -1.0f;
    }
}
static void ff(int minutes)
{
    int m, s;
    for (m = 0; m < NPEND; m++)
        pend[m].used = 0;
    for (m = 0; m < minutes; m++) {
        for (s = 0; s < 60; s++)
            world_second();
        if (!(m & 1)) {                          /* (a place a minute or two) */
            W.place = (uint8_t)((W.place + 1) & 7);
            if (!W.place) {
                W.form = (uint8_t)((W.form + 1) & 3);
                W.key = W.key_to;
            }
        }
    }
    if (minutes > 0)
        en_chords++;
    world_take();
}
/* a power-on: somewhere else in the day (never the emptiest part), at another place on the walls, in another pass and key */
static void visit(uint32_t seed, int keep_hour)
{
    W.rng = en_hash(0x534C4F54u, seed);
    rng = en_hash(W.rng, 7u);
    if (!keep_hour) {
        float h = wfrand(&W) < 0.3f ? 7.0f + 3.0f * wfrand(&W) : 15.6f + 4.2f * wfrand(&W);
        W.clock = (uint32_t)(h * 3600.0f) % 86400u;
        hour_set(h);
        W.wander = (int16_t)(wfrand(&W) * 120.0f);
        W.wind = (uint16_t)(1000.0f * wind_to());
    }
    W.place = (uint8_t)(wrand(&W, 4) * 2);
    W.form = (uint8_t)(wrand(&W, 2) * 2);
    W.key = W.key_to = (uint8_t)wrand(&W, 4);
    world_take();
}

static uint32_t seed_in;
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
                if (a == P_BREATH || a == P_WIDTH) {   /* (the bends are there all the time) */
                    int i;
                    for (i = 0; i < EN_NB; i++)
                        if (bn[i].note) {
                            pipe_tune(&bn[i].p, bn[i].note, bn[i].over);
                            pipe_place(&bn[i].p, (i & 1 ? -1.0f : 1.0f) * (0.16f + 0.13f * (float)i), bend_p(i), i >= 3 ? 0.10f : 0.0f);
                        }
                }
            }
            break;
        case C_STYLE:
            style_i = a % EN_NSTYLES;
            en_style_i = (uint8_t)style_i;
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
        case C_SEED_HI: seed_in = (seed_in & 0xFFFFu) | (c & 0xFFFFu) << 16; break;
        case C_SEED_LO: seed_in = (seed_in & 0xFFFF0000u) | (c & 0xFFFFu); break;
        case C_VISIT: visit(seed_in, a); break;
        case C_PLAY: play_on(a); break;
        case C_HOLD: en_held = a != 0; break;
        case C_FF: ff(b); break;
        case C_HOUR:
            W.clock = (uint32_t)(a % 24) * 3600u;
            hour_set((float)(a % 24));
            windf = wind_to();
            break;
        case C_EVENT:
            if (a == EV_GUST) {
                if (!en_playing)
                    play_on(1);
                forced = 1;
                gust_wait = fm_minf(gust_wait, 0.25f);
            } else if (a == EV_SAND)
                sand();
            else if (a == EV_OWL)
                owl();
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
    for (i = 0; i <= SN; i++)
        SINT[i] = fm_sinf(FM_TWO_PI * (float)i / (float)SN);
    for (i = 0; i < P_NPARAMS; i++)
        par[i] = PARAMS[i].def;
    for (i = 0; i < 8; i++) {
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
    for (i = 0; i < EC_N; i++)
        ec_buf[i] = 0;
    hp_l = hp_r = lev = wn.an = wn.ad = 0.0f;
    rv_hp = rv_ol = rv_or = rv_m1 = ec_lp = ec_hp = ec_fb = 0.0f;
    rv_m2 = 0.3f;
    ec_w = 0;
    rv_t60 = -1.0f;
    for (i = 0; i < EN_NB; i++) {
        bn[i].f1 = 0.13f * (float)i;
        bn[i].f2 = 0.29f * (float)i;
        bn[i].p.a = bn[i].p.b = 0.0f;
    }
    gd_br = 0.0f;
    q_r = q_w;
    style_i = 0;
    en_style_i = 0;
    en_playing = 0;
    en_held = 0;
    play_g = 0.0f;
    en_notes_played = 0;
    en_chords = 0;
    en_owl_ms = 0;
    sec_left = (int32_t)EN_SR;
    sec_n = 0;
    owl_wait = 20.0f;
    en_world_fresh(0, &W);
    world_take();
}

static float trim_g(void) { return fm_db2lin((float)ps(style_i)->trim * 0.1f - 2.6f); }

/* the bends: what the air does at each, and its sound */
static void render_bends(uint32_t n)
{
    const float *tb = TB[ps(style_i)->tb & 3];
    float dt = (float)n / EN_SR, tone = pf(P_TONE) * (1.0f - 0.35f * nightf), br = 0.04f + 0.46f * pf(P_BREATH), tr = trim_g();
    float steady = smooth01((windf - 0.55f) * 2.4f) * 0.34f * play_g, sum = 0.0f;
    int i, k, voices = 0;
    for (i = 0; i < EN_NB; i++) {
        float p = bend_p(i), x = 0.0f, e, lv, ta, tb1, ob, g = i < 2 ? g_deep : g_canyon;
        for (k = 0; k < EN_NG; k++)
            if (en_gusts[k].mask >> i & 1u)
                x = fm_maxf(x, gust_at(&en_gusts[k], p));
        bn[i].f1 = wrap1(bn[i].f1 + dt * (0.071f - 0.006f * (float)i));
        if (i < 2)                               /* the evening wind keeps the deepest two sounding */
            x = fm_maxf(x, steady * (0.72f + 0.28f * sn(bn[i].f1)));
        bn[i].f2 = wrap1(bn[i].f2 + dt * (0.9f + 0.37f * (float)i));
        x *= 1.0f + 0.055f * sn(bn[i].f2) + 0.045f * sn(bn[i].f2 * 2.0f + bn[i].f1);   /* never quite even */
        bn[i].gate += (bn[i].want - bn[i].gate) * fm_minf(dt / (bn[i].want > 0.5f ? 0.5f : 0.38f), 1.0f);
        e = bn[i].e += (x * bn[i].gate - bn[i].e) * fm_minf(dt / (0.10f + 0.12f * p), 1.0f);
        en_b_amp[i] = e;
        sum += e;
        if (e > 0.02f)
            voices++;
        if (e > 0.25f && bn[i].heard < 0.25f) {
            en_notes_played++;
            DBG_NOTE(bn[i].note, x, R_BEND, i);
            bn[i].heard = 1.0f;
        } else if (e < 0.08f) {
            bn[i].heard = 0.0f;
        }
        lv = 0.064f * note_lvl(bn[i].note) * g * tr;
        ob = smooth01((e - 0.74f) * 3.4f) * (0.25f + 0.75f * tone);
        bn[i].p.tw = tb[0];
        bn[i].p.h2 = tb[1] * (0.35f + 0.65f * e) * (0.4f + 1.2f * tone) + (bn[i].over == 2 ? 0.26f * ob : 0.0f);
        bn[i].p.h3 = tb[2] * (0.25f + 0.75f * e) * (0.4f + 1.2f * tone) + (bn[i].over == 3 ? 0.22f * ob : 0.0f);
        ta = smooth01((e - 0.07f) * 1.22f) * lv * (1.0f - 0.12f * ob);
        tb1 = fm_sqrtf(e) * e * 1.9f * tb[3] * br * lv * (1.0f - 0.35f * fm_minf(e, 1.0f));
        pipe_run(&bn[i].p, n, ta, tb1, -13.0f * (1.0f - fm_minf(e * 2.4f, 1.0f)) + 5.0f * e, tb[4] * (0.4f + 1.1f * tone));
    }
    en_voices = (uint8_t)voices;
    if (sum < 0.22f)
        en_quiet_ms = en_now_ms;
}

/* the small hollows, the keys, the owl */
static void render_voices(uint32_t n)
{
    const float *tb = TB[ps(style_i)->tb & 3];
    float dt = (float)n / EN_SR, g = g_canyon * trim_g(), br = 0.04f + 0.46f * pf(P_BREATH), qb = tb[4] * (0.4f + 1.1f * pf(P_TONE));
    int i;
    for (i = 0; i < EN_NV; i++) {
        vo_t *v = &vo[i];
        float e, lead, vib, c, chiff;
        if (!v->on) {
            en_v_amp[i] = 0.0f;
            continue;
        }
        v->t += dt;
        if (!v->held && v->t > v->rise + v->hold + v->fall) {
            v->on = 0;
            v->e = 0.0f;
            en_v_amp[i] = 0.0f;
            continue;
        }
        e = env_at(v, v->t);
        lead = env_at(v, v->t + 0.05f);          /* the breath comes a moment before the tone */
        v->e = e;
        vib = smooth01((v->t - 0.75f) * 1.1f) * (v->role == R_OWL ? 0.0f : 1.0f);
        c = fm_sinf(v->t * (29.0f + 0.4f * (float)i));
        chiff = fm_expf(-v->t * 8.0f);
        en_voices++;
        en_v_amp[i] = e * fm_minf(v->lvl * 12.0f, 1.0f);
        en_v_x[i] = v->x;
        en_v_note[i] = (uint8_t)v->note;
        en_v_role[i] = v->role;
        pipe_run(&v->p, n, v->lvl * g * e * (1.0f - 0.05f * vib * (1.0f + c)),
                 v->lvl * g * br * tb[3] * (0.62f * lead + 1.1f * chiff * fm_minf(v->t * 40.0f, 1.0f)) * (v->role == R_OWL ? 0.5f : 1.0f),
                 -v->scoop * fm_expf(-v->t * 13.0f) + 6.0f * vib * c - (v->t > v->rise + v->hold && !v->held ? 7.0f * (1.0f - e) : 0.0f), qb);
    }
}

static void render_drone(uint32_t n)
{
    uint32_t j;
    int i;
    float dt = (float)n / EN_SR, deep = en_blow(0.85f), to = smooth01((deep - 0.15f) * 1.5f), lv, br;
    gd_sw += (to - gd_sw) * fm_minf(dt / (to > gd_sw ? 1.0f : 2.8f), 1.0f);
    gd_br = wrap1(gd_br + dt * (1.0f / 15.0f));
    br = 0.80f + 0.20f * sn(gd_br);
    lv = g_deep * trim_g() * play_g * (0.024f * br + 0.042f * gd_sw) * (1.0f + 0.15f * noonf - 0.42f * nightf);
    for (i = 0; i < 2; i++) {
        float a0 = gd[i].amp, a1, da, p0 = gd[i].ph[0], p1 = gd[i].ph[1], p2 = gd[i].ph[2];
        float i0 = gd[i].inc[0], i1 = gd[i].inc[1], i2 = gd[i].inc[2];
        float w1 = 0.50f + 0.12f * gd_sw, w2 = 0.07f + 0.10f * gd_sw;
        a1 = a0 + (gd[i].tgt * lv - a0) * fm_minf(dt / 1.0f, 1.0f);
        gd[i].amp = a1;
        if (a0 < 1e-6f && a1 < 1e-6f)
            continue;
        da = (a1 - a0) / (float)n;
        for (j = 0; j < n; j++) {
            float s, d;
            p0 = wrap1(p0 + i0);
            p1 = wrap1(p1 + i1);
            p2 = wrap1(p2 + i2);
            s = sn(p0) * a0;
            d = (w1 * sn(p1) + w2 * sn(p2)) * a0;
            bufl[j] += s + d;
            bufr[j] += s + d;
            rvin[j] += d * 0.55f;
            a0 += da;
        }
        gd[i].ph[0] = p0, gd[i].ph[1] = p1, gd[i].ph[2] = p2;
    }
}

/* the air: a soft rush that is close and clear at the mouth, then darker as the gust goes down, and a hollow moan in it
 * on the chord's own notes; the sand */
static void render_wind(uint32_t n)
{
    uint32_t j;
    float g = g_wind * play_g, near = en_blow(0.05f), deep = en_blow(0.65f), an, ad, dan, dad, kn, kh, kd, c1, r1, g1, c2, r2, g2;
    float dt = (float)n / EN_SR, inv = 1.0f / (float)n;
    if (sd.t >= 0.0f) {
        sd.t += dt;
        en_sand = smooth01(sd.t * 0.8f) * smooth01((sd.len - sd.t) * 0.45f) * sd.lvl;
        if (sd.t > sd.len) {
            sd.t = -1.0f;
            en_sand = 0.0f;
        }
    }
    an = g * (0.022f + 0.06f * windf + 0.30f * near * fm_sqrtf(near));
    ad = g * (0.10f + 0.14f * windf + 0.55f * deep);
    dan = (an - wn.an) * inv, dad = (ad - wn.ad) * inv;
    an = wn.an, ad = wn.ad;
    if (an < 1e-6f && dan <= 0.0f && ad < 1e-6f && dad <= 0.0f && en_sand <= 0.0f)
        return;
    kn = onepole(900.0f + 1500.0f * near), kh = onepole(260.0f), kd = onepole(190.0f + 230.0f * deep);
    {
        float f = freq_of(bass_now + 24), b = freq_of(bass_now + 31);
        res(f, f * 0.11f, &c1, &r1, &g1);
        res(en_chord_pcs >> ((bass_now + 7) % 12) & 1u ? b : f * 2.0f, f * 0.16f, &c2, &r2, &g2);
    }
    for (j = 0; j < n; j++) {
        float a = nz[j], b = nz2[j], l, r, m, w;
        wn.l1 += (a - wn.l1) * kn;
        wn.l2 += (wn.l1 - wn.l2) * kn;
        wn.lh += (wn.l2 - wn.lh) * kh;
        wn.r1 += (b - wn.r1) * kn;
        wn.r2 += (wn.r1 - wn.r2) * kn;
        wn.rh += (wn.r2 - wn.rh) * kh;
        wn.dl += (a - wn.dl) * kd;
        wn.dl2 += (wn.dl - wn.dl2) * kd;
        wn.dr += (b - wn.dr) * kd;
        wn.dr2 += (wn.dr - wn.dr2) * kd;
        m = c1 * wn.m1 - r1 * wn.m2 + g1 * b;
        wn.m2 = wn.m1, wn.m1 = m;
        w = c2 * wn.n1 - r2 * wn.n2 + g2 * a;
        wn.n2 = wn.n1, wn.n1 = w;
        l = (wn.l2 - wn.lh) * an + (wn.dl2 * 0.9f + m * 0.028f) * ad;
        r = (wn.r2 - wn.rh) * an + (wn.dr2 * 0.9f + w * 0.024f) * ad;
        bufl[j] += l;
        bufr[j] += r;
        rvin[j] += (l + r) * 0.22f;
        an += dan, ad += dad;
    }
    wn.an = an, wn.ad = ad;
    if (en_sand > 0.0f) {
        float u = sd.t / sd.len, kl = onepole(7200.0f - 3800.0f * u), kk = onepole(2100.0f - 900.0f * u), ka = onepole(24.0f);
        float s0 = en_sand * g * 0.20f, gl = 1.0f - 0.8f * en_sand_x, gr = 1.0f + 0.8f * en_sand_x;
        for (j = 0; j < n; j++) {
            float s;
            sd.l1 += (nz2[j] - sd.l1) * kl;
            sd.l2 += (sd.l1 - sd.l2) * kl;
            sd.h1 += (sd.l2 - sd.h1) * kk;
            sd.am += (fm_fabsf(nz[j] * nz2[j]) * 4.0f - sd.am) * ka;   /* grains: its level, restless */
            s = (sd.l2 - sd.h1) * s0 * sd.am;
            bufl[j] += s * gl;
            bufr[j] += s * gr;
            rvin[j] += s * 0.35f;
        }
    }
}

static void render_space(uint32_t n)
{
    uint32_t j;
    float room = pf(P_ROOM), tone = pf(P_TONE), khp = 2.0f * onepole(85.0f), damp = 1.0f - 2.0f * onepole(1500.0f + 1700.0f * tone);
    float wet = g_echo * (0.42f + 0.46f * room), ew = g_echo * 0.62f, t60 = 2.0f + 8.6f * room * room + 2.2f * room;
    float dt = (float)n / EN_SR, m1, m2;
    int i, d1 = (int)((float)ps(style_i)->echo * 220.5f), d2;
    d1 = d1 > EC_N - 4 ? EC_N - 4 : d1;
    d2 = (int)((float)d1 * 0.618f);
    if (t60 != rv_t60) {
        rv_t60 = t60;
        for (i = 0; i < 8; i++)
            rv_g[i] = fm_exp2f(-9.966f * (float)RV_N[i] * 2.0f / (EN_SR * t60));
    }
    rv_m1 = wrap1(rv_m1 + dt * 0.13f);
    rv_m2 = wrap1(rv_m2 + dt * 0.19f);
    m1 = 9.0f + 8.0f * sn(rv_m1), m2 = 9.0f + 8.0f * sn(rv_m2);
    for (j = 0; j + 1 < n; j += 2) {
        float in, ec, el, er, x[8], sum = 0.0f, ol, or;
        int p;
        /* the far wall: two soft echoes, the first on the right, the second on the left, fading round */
        ec = (ecin[j] + ecin[j + 1]) * 0.5f;
        ec_lp += (ec + ec_fb * 0.30f - ec_lp) * 0.34f;
        ec_hp += (ec_lp - ec_hp) * 0.03f;
        ec_buf[ec_w] = (int16_t)(fm_clampf(ec_lp - ec_hp, -1.9f, 1.9f) * 16384.0f);
        p = ec_w - d2;
        er = (float)ec_buf[p < 0 ? p + EC_N : p] * (1.0f / 16384.0f);
        p = ec_w - d1;
        el = ec_fb = (float)ec_buf[p < 0 ? p + EC_N : p] * (1.0f / 16384.0f);
        if (++ec_w >= EC_N)
            ec_w = 0;
        in = (rvin[j] + rvin[j + 1]) * 0.5f + (el + er) * 0.35f;
        rv_hp += (in - rv_hp) * khp;             /* (nothing muddy in it) */
        in -= rv_hp;
        for (i = 0; i < 3; i++) {
            float *d = ap_d[i], v = d[ap_p[i]], w = in + 0.6f * v;
            d[ap_p[i]] = w;
            in = v - 0.6f * w;
            if (++ap_p[i] >= AP_N[i])
                ap_p[i] = 0;
        }
        for (i = 0; i < 8; i++) {
            if (i == 2 || i == 5) {              /* (a little shorter than the line, moving) */
                float m = i == 2 ? m1 : m2, f;
                int a = (int)m, q0 = rv_p[i] + a, q1;
                f = m - (float)a;
                if (q0 >= RV_N[i])
                    q0 -= RV_N[i];
                q1 = q0 + 1 >= RV_N[i] ? 0 : q0 + 1;
                x[i] = rv_d[i][q0] + (rv_d[i][q1] - rv_d[i][q0]) * f;
            } else {
                x[i] = rv_d[i][rv_p[i]];
            }
            sum += x[i];
        }
        sum *= 0.25f;
        for (i = 0; i < 8; i++) {
            float y = (x[i] - sum) * rv_g[i];
            rv_lp[i] += (y - rv_lp[i]) * (1.0f - damp);
            rv_d[i][rv_p[i]] = rv_lp[i] + (i & 1 ? in : -in) * 0.62f;
            if (++rv_p[i] >= RV_N[i])
                rv_p[i] = 0;
        }
        ol = (x[0] - x[3] + x[4] + x[7]) * wet + (el + 0.25f * er) * ew;
        or = (x[1] + x[2] - x[5] + x[6]) * wet + (er + 0.25f * el) * ew;
        bufl[j] += (rv_ol + ol) * 0.5f;
        bufr[j] += (rv_or + or) * 0.5f;
        bufl[j + 1] += ol;
        bufr[j + 1] += or;
        rv_ol = ol, rv_or = or;
    }
    if (n & 1u) {
        bufl[n - 1] += rv_ol;
        bufr[n - 1] += rv_or;
    }
}

static float vu_acc_l, vu_acc_r;
static uint32_t vu_n;
static void render_bus(int32_t *out, uint32_t n, float gain)
{
    uint32_t j;
    float hp_a = onepole(24.0f), lv_rel = fm_expf(-1.0f / (0.6f * EN_SR)), lv_att = 1.0f - fm_expf(-1.0f / (0.003f * EN_SR));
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
        out[2 * j] = (int32_t)(fm_tanhf(l) * 7400000.0f);   /* tanh: never past -1.09 dBFS */
        out[2 * j + 1] = (int32_t)(fm_tanhf(r) * 7400000.0f);
    }
}

static void clock_ms(uint32_t k)
{
    ms_rem += k * 1000u;
    en_now_ms += ms_rem / 44100u;
    ms_rem %= 44100u;
}

static void pending(int32_t k)
{
    int i;
    for (i = 0; i < NPEND; i++)
        if (pend[i].used) {
            pend[i].wait -= k;
            if (pend[i].wait > 0)
                continue;
            pend[i].used = 0;
            sound(pend[i].note, pend[i].x, pend[i].far, pend[i].ech, pend[i].lvl, pend[i].rise, pend[i].hold, pend[i].fall, pend[i].role);
        }
}

static void canyon_step(float dt, int32_t k)     /* the gusts, the light, the owl: a block on */
{
    sec_left -= k;
    while (sec_left <= 0) {
        sec_left += (int32_t)EN_SR;
        world_second();
    }
    light_t += dt;
    {                                            /* the light slides on, and is at the next place as its chord comes */
        float to = (float)W.place + ((float)W.turn + fm_minf(light_t / light_len, 1.0f)) / (float)par[P_LIGHT];
        float d = to - en_light;
        if (d < -4.0f || d > 2.0f)               /* (past the last place: round to the first) */
            en_light = to;
        else
            en_light += d * fm_minf(dt / 1.2f, 1.0f);
    }
    if (chg_wait >= 0.0f) {
        chg_wait -= dt;
        if (chg_wait < 0.0f) {
            chord_take(0);
            gust_go();
        }
    } else {
        gust_wait -= dt;
        if (gust_wait <= 0.0f)
            gust_next();
    }
    if (back_wait >= 0.0f) {
        back_wait -= dt;
        if (back_wait < 0.0f)
            gust_add(G_BACK, back_size, 5.5f, 2.4f, 0.5f, 4.5f, 0x1D);
    }
    owls(dt);
    pending(k);
}

void en_render(int32_t *out, uint32_t n, uint32_t gain_q12)
{
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 2.0f;
    static uint32_t pub;
    drain();
    g_canyon = en_mix_gain(par[P_MCANYON]);
    g_deep = en_mix_gain(par[P_MDEEP]);
    g_wind = en_mix_gain(par[P_MWIND]);
    g_echo = en_mix_gain(par[P_MECHO]);
    while (n) {
        uint32_t k = n > BLK ? BLK : n, j;
        float dt = (float)k / EN_SR;
        int i;
        play_g += ((en_playing ? 1.0f : 0.0f) - play_g) * fm_minf(dt / 2.5f, 1.0f);
        if (!en_playing && play_g < 1e-4f)
            play_g = 0.0f;
        for (i = 0; i < EN_NG; i++)              /* the gusts travel on, and are gone once the last bend is still */
            if (en_gusts[i].size > 0.0f) {
                en_gusts[i].t += dt;
                if (en_gusts[i].t > en_gusts[i].travel + 1.7f * (en_gusts[i].rise + en_gusts[i].hold + en_gusts[i].fall))
                    en_gusts[i].size = 0.0f;
            }
        if (en_playing)
            canyon_step(dt, (int32_t)k);
        clock_ms(k);
        for (j = 0; j < k; j++) {
            bufl[j] = bufr[j] = rvin[j] = ecin[j] = 0.0f;
            nz[j] = noise(&nrng);
            nz2[j] = noise(&nrng2);
        }
        render_bends(k);
        render_voices(k);
        render_drone(k);
        render_wind(k);
        render_space(k);
        render_bus(out, k, gain);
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
