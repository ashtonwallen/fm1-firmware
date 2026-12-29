/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * WHEAT FIELD: ashtonwallen, 2026 */
/* The instrument (field.h). One compilation unit, -O2. The command queue and the render's shape are AMB-1's (by way
 * of FELT PIANO, CAVE, GLASS HARP and WIND ORGAN). */
#include "field.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Wind", 0, 100, 55},   {"Gusts", 0, 100, 50}, {"Sweep", 0, 100, 50}, {"Day", 0, 100, 50},
    {"Breath", 0, 100, 40}, {"Tone", 0, 100, 50},  {"Swell", 0, 100, 50}, {"Room", 0, 100, 50},
    {"Width", 0, 100, 65},  {"Storms", 0, 100, 30}, {"Touch", 0, 100, 70},
    {"Field", 0, 100, EN_MIX0}, {"Ground", 0, 100, EN_MIX0}, {"Wind", 0, 100, 64}, {"Night", 0, 100, 64},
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
    if ((i == P_STORMS && v == 0)) {
        put_s(buf, "None");
    } else if (i == P_TOUCH && v == 0) {
        put_s(buf, "Off");
    } else if (i == P_DAY) {
        put_s(put_u(buf, (uint32_t)en_day_minutes(v)), " min");
    } else if (i >= P_MFIELD && i <= P_MNIGHT) { /* the mix: in dB */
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
/* A chord: its root (a pitch class above the tonic), its kind (KIND), the bass, five tones low to high, and the line on
 * top: two fragments of two or three notes, a call and an answer (X: no note). All in semitones from the tonic. The
 * tones are voice-led by hand and by search: from chord to chord no tone moves more than a minor third, and within
 * a chord no two notes are a minor second or a minor ninth apart (tests/host/field_test.c checks every one). */
#define X 99
typedef struct {
    int8_t root, kind, bass, v[5], l[2][3];
} chd_t;
enum { TB_STRAW, TB_HUM, TB_GLASS, TB_REED };    /* how the stalks sound */
typedef struct {
    const char *name, *scale;
    int8_t v[P_NSTYLE];
    uint8_t tonic, tb, just, hour4, sky;         /* hour4: the hour it is found at, in quarters */
    int8_t trim;                                 /* its level, tenths of a dB */
    chd_t ch[2][4];
} preset_t;
static const char *const KIND[12][2] = {
    {"", "major"}, {"add9", "add 9"}, {"6", "6"}, {"6/9", "6 9"}, {"7", "7"}, {"maj7", "major 7"},
    {"maj9", "major 9"}, {"m", "minor"}, {"m7", "minor 7"}, {"m9", "minor 9"}, {"m11", "minor 11"}, {"sus", "sus"}};
const char *en_chord_kind(int q, int spoken) { return KIND[(q % 12 + 12) % 12][spoken != 0]; }

static const preset_t PRESETS[EN_NSTYLES] = {
    /* Wind Gusts Sweep Day | Breath Tone Swell Room | Width Storms */
    {"Red Fife", "major", {55, 50, 50, 50, 40, 50, 50, 45, 65, 30}, 50, TB_STRAW, 0, 40, 0, 0,
     {{{0, 3, -12, {2, 9, 12, 16, 19}, {{24, 26, 28}, {26, 24, 21}}},
       {9, 8, -15, {4, 9, 12, 16, 19}, {{21, 26, 24}, {19, 21, X}}},
       {5, 6, -7, {4, 9, 12, 16, 19}, {{21, 24, 28}, {26, 24, X}}},
       {7, 11, -5, {2, 9, 12, 14, 19}, {{24, 26, X}, {26, 21, 19}}}},
      {{2, 10, -10, {2, 9, 12, 17, 19}, {{29, 26, 24}, {26, 21, X}}},
       {5, 1, -7, {5, 9, 12, 17, 19}, {{24, 26, 29}, {31, 29, 24}}},
       {9, 8, -15, {4, 9, 12, 16, 19}, {{28, 24, 21}, {24, 26, 28}}},
       {7, 11, -5, {2, 7, 12, 17, 19}, {{26, 24, X}, {21, 19, X}}}}}},
    {"Winnow", "major pentatonic", {42, 55, 45, 50, 50, 55, 25, 60, 75, 10}, 55, TB_GLASS, 0, 30, 1, 26,
     {{{0, 1, -12, {2, 7, 12, 16, 19}, {{28, 26, 24}, {26, 28, 31}}},
       {9, 7, -15, {2, 9, 12, 16, 21}, {{31, 28, 26}, {24, 21, X}}},
       {7, 11, -17, {2, 7, 12, 14, 21}, {{26, 24, 21}, {19, 21, 24}}},
       {2, 11, -10, {2, 7, 12, 14, 21}, {{26, 31, 33}, {31, 26, X}}}},
      {{9, 8, -15, {4, 7, 12, 16, 21}, {{28, 31, 33}, {31, 28, 24}}},
       {0, 1, -20, {2, 7, 12, 16, 19}, {{26, 28, X}, {31, 28, 26}}},
       {2, 11, -10, {2, 7, 14, 16, 21}, {{33, 31, 28}, {26, 28, X}}},
       {7, 11, -17, {2, 7, 12, 14, 21}, {{31, 26, 24}, {21, 19, X}}}}}},
    {"Section Line", "Mixolydian", {56, 40, 30, 55, 40, 50, 60, 55, 80, 40}, 52, TB_HUM, 0, 60, 2, -5,
     {{{0, 1, -12, {0, 4, 7, 14, 19}, {{24, 26, 28}, {31, 28, 26}}},
       {10, 1, -14, {0, 5, 10, 14, 17}, {{29, 26, 24}, {22, 24, 26}}},
       {5, 1, -7, {0, 5, 9, 12, 19}, {{24, 21, 19}, {21, 24, 29}}},
       {0, 11, -12, {0, 5, 7, 14, 19}, {{26, 24, 19}, {19, 24, X}}}},
      {{7, 8, -17, {2, 5, 10, 14, 19}, {{26, 29, 31}, {29, 26, 22}}},
       {10, 1, -14, {0, 5, 10, 14, 17}, {{22, 24, 29}, {26, 24, 22}}},
       {5, 1, -7, {0, 5, 9, 12, 19}, {{21, 19, 24}, {29, 24, 21}}},
       {0, 1, -12, {0, 4, 7, 14, 19}, {{28, 26, 24}, {19, 24, X}}}}}},
    {"Grain Elevator", "major", {50, 30, 25, 55, 30, 35, 75, 62, 60, 45}, 46, TB_REED, 0, 68, 3, -7,
     {{{0, 1, -12, {2, 7, 12, 16, 19}, {{19, 24, X}, {26, 24, X}}},
       {5, 1, -12, {5, 9, 12, 17, 19}, {{21, 24, X}, {29, 24, 21}}},
       {9, 8, -3, {4, 9, 12, 16, 19}, {{28, 24, X}, {21, 19, X}}},
       {7, 11, -5, {2, 9, 12, 14, 19}, {{26, X, X}, {24, 26, 19}}}},
      {{5, 1, -7, {5, 9, 12, 17, 19}, {{21, 24, 29}, {31, 29, 24}}},
       {4, 8, -8, {2, 7, 11, 16, 19}, {{26, 23, X}, {19, 23, 26}}},
       {2, 8, -10, {2, 9, 12, 17, 21}, {{24, 21, X}, {29, 26, 24}}},
       {7, 11, -5, {2, 7, 12, 17, 19}, {{26, 24, X}, {19, 24, X}}}}}},
    {"Kernel Panic", "Dorian", {78, 78, 72, 40, 45, 58, 45, 35, 80, 50}, 55, TB_STRAW, 0, 56, 4, -20,
     {{{0, 8, -12, {0, 3, 10, 12, 19}, {{22, 24, 27}, {31, 27, 24}}},
       {5, 1, -19, {0, 5, 9, 12, 19}, {{29, 31, 33}, {29, 24, 21}}},
       {10, 1, -14, {0, 5, 10, 14, 17}, {{24, 26, 29}, {34, 29, 26}}},
       {7, 8, -17, {-2, 5, 10, 14, 19}, {{31, 29, 26}, {22, 26, 29}}}},
      {{3, 2, -21, {0, 3, 10, 12, 19}, {{27, 31, 34}, {31, 27, 24}}},
       {5, 1, -19, {0, 5, 9, 12, 19}, {{33, 29, 24}, {29, 31, 33}}},
       {2, 8, -10, {0, 5, 9, 12, 17}, {{26, 29, 33}, {29, 26, 24}}},
       {0, 11, -12, {0, 5, 10, 12, 19}, {{29, 31, 24}, {22, 24, X}}}}}},
    {"Einkorn", "just tuning", {48, 40, 40, 50, 45, 50, 55, 60, 60, 20}, 49, TB_REED, 1, 48, 5, 5,
     {{{0, 4, -12, {4, 7, 10, 16, 19}, {{24, 28, 31}, {34, 31, 28}}},
       {0, 1, -12, {2, 7, 12, 16, 19}, {{26, 28, X}, {31, 26, 24}}},
       {7, 0, -5, {2, 7, 11, 14, 19}, {{26, 23, 19}, {23, 26, 31}}},
       {0, 1, -12, {2, 7, 12, 16, 19}, {{28, 26, 24}, {24, 19, X}}}},
      {{5, 1, -7, {5, 9, 12, 17, 19}, {{24, 29, X}, {29, 33, 31}}},
       {0, 4, -12, {4, 10, 12, 16, 19}, {{34, 31, 28}, {24, 28, 31}}},
       {7, 0, -5, {2, 7, 11, 14, 19}, {{31, 26, 23}, {19, 23, 26}}},
       {0, 1, -12, {2, 7, 12, 16, 19}, {{26, 24, X}, {19, 24, X}}}}}},
    {"Combine at Rest", "major sevenths", {52, 40, 40, 60, 30, 45, 60, 55, 60, 20}, 53, TB_HUM, 0, 74, 6, 10,
     {{{0, 6, -12, {0, 4, 7, 11, 14}, {{26, 23, 19}, {23, 26, 28}}},
       {9, 8, -15, {0, 4, 7, 12, 16}, {{28, 24, 21}, {24, 26, 28}}},
       {2, 8, -10, {0, 5, 9, 12, 14}, {{29, 26, 24}, {21, 24, 26}}},
       {7, 11, -17, {0, 5, 7, 12, 14}, {{24, 26, X}, {26, 24, 19}}}},
      {{5, 6, -19, {-3, 4, 7, 12, 16}, {{28, 24, 21}, {24, 28, 31}}},
       {4, 8, -8, {-1, 4, 7, 11, 14}, {{31, 26, 23}, {26, 28, X}}},
       {9, 8, -15, {-3, 4, 7, 12, 16}, {{28, 24, X}, {21, 24, 28}}},
       {2, 8, -17, {-3, 5, 9, 12, 14}, {{26, 29, X}, {26, 24, 21}}}}}},
    {"Stook", "Dorian", {42, 35, 50, 50, 55, 45, 40, 45, 60, 25}, 57, TB_REED, 0, 64, 7, 10,
     {{{0, 8, -12, {-2, 3, 7, 10, 12}, {{12, 15, 19}, {22, 19, 15}}},
       {5, 1, -19, {-3, 5, 7, 9, 12}, {{21, 19, 17}, {12, 17, 21}}},
       {0, 8, -12, {-2, 3, 7, 10, 12}, {{19, 15, 12}, {15, 19, X}}},
       {10, 1, -14, {-2, 2, 5, 10, 12}, {{14, 17, 22}, {17, 14, 12}}}},
      {{3, 1, -21, {-2, 3, 5, 7, 10}, {{19, 22, X}, {22, 19, 15}}},
       {10, 1, -14, {-2, 2, 5, 10, 12}, {{17, 14, X}, {14, 17, 22}}},
       {5, 1, -19, {-3, 0, 7, 9, 12}, {{21, 17, 12}, {17, 19, 21}}},
       {7, 7, -17, {-2, 2, 7, 10, 12}, {{19, 14, 12}, {14, 12, X}}}}}},
    {"Volunteer Oats", "Lydian", {50, 55, 55, 50, 45, 60, 35, 55, 75, 15}, 52, TB_GLASS, 0, 44, 8, 10,
     {{{0, 6, -12, {2, 7, 11, 16, 19}, {{26, 28, 31}, {35, 31, 28}}},
       {2, 1, -12, {2, 6, 9, 16, 21}, {{30, 28, 26}, {33, 30, 26}}},
       {11, 8, -13, {2, 6, 9, 18, 21}, {{26, 23, X}, {30, 26, 23}}},
       {2, 1, -10, {2, 6, 9, 16, 21}, {{28, 26, 21}, {26, 28, 30}}}},
      {{9, 8, -15, {4, 7, 12, 16, 21}, {{28, 24, X}, {31, 28, 24}}},
       {4, 8, -8, {2, 7, 11, 16, 19}, {{26, 28, 31}, {28, 26, 23}}},
       {2, 1, -10, {2, 6, 9, 16, 18}, {{30, 33, X}, {28, 26, X}}},
       {0, 1, -12, {2, 7, 12, 16, 19}, {{26, 19, X}, {26, 28, X}}}}}},
    {"Threshing Floor", "Aeolian", {72, 60, 60, 45, 45, 50, 65, 40, 70, 60}, 54, TB_HUM, 0, 60, 9, -25,
     {{{0, 8, -12, {-2, 3, 7, 12, 15}, {{24, 22, 19}, {19, 24, 27}}},
       {8, 5, -16, {-4, 3, 7, 12, 15}, {{27, 24, X}, {31, 27, 24}}},
       {3, 1, -9, {-2, 3, 7, 10, 17}, {{31, 29, 27}, {22, 27, 31}}},
       {10, 1, -14, {-2, 2, 5, 12, 17}, {{26, 29, X}, {29, 26, 22}}}},
      {{5, 8, -19, {-4, 3, 8, 12, 17}, {{27, 24, 20}, {24, 29, 32}}},
       {8, 1, -16, {-2, 3, 8, 12, 15}, {{32, 27, 24}, {24, 27, X}}},
       {10, 1, -14, {-2, 2, 5, 12, 17}, {{24, 26, 29}, {34, 29, 26}}},
       {7, 8, -17, {-2, 2, 7, 10, 17}, {{31, 26, X}, {26, 22, 19}}}}}},
    {"Lark's Tenancy", "yo pentatonic", {46, 50, 55, 60, 45, 60, 30, 50, 70, 5}, 53, TB_STRAW, 0, 26, 10, 17,
     {{{0, 11, -12, {2, 7, 12, 17, 19}, {{24, 26, 29}, {31, 29, 24}}},
       {5, 2, -19, {2, 9, 12, 17, 21}, {{33, 29, 26}, {24, 26, 29}}},
       {2, 8, -10, {2, 9, 12, 17, 21}, {{26, 29, 33}, {29, 26, X}}},
       {7, 11, -17, {2, 7, 12, 19, 21}, {{31, 26, 24}, {21, 24, 26}}}},
      {{9, 10, -15, {2, 7, 12, 19, 21}, {{24, 21, X}, {26, 31, 33}}},
       {5, 1, -19, {5, 7, 12, 17, 21}, {{31, 29, X}, {33, 31, 24}}},
       {7, 11, -17, {2, 7, 12, 17, 19}, {{26, 29, 31}, {29, 26, 24}}},
       {0, 11, -12, {5, 7, 12, 17, 21}, {{24, 21, 19}, {21, 24, X}}}}}},
    {"Far Anvil", "Phrygian", {58, 35, 30, 50, 40, 35, 75, 60, 70, 90}, 49, TB_HUM, 0, 78, 11, -12,
     {{{0, 8, -12, {0, 7, 10, 15, 19}, {{27, 24, 22}, {24, 27, X}}},
       {1, 5, -11, {1, 8, 12, 17, 20}, {{24, 29, X}, {32, 29, 24}}},
       {5, 8, -7, {3, 8, 12, 17, 20}, {{27, 32, X}, {29, 27, 24}}},
       {10, 8, -14, {1, 8, 10, 17, 20}, {{29, 25, 22}, {25, 29, X}}}},
      {{8, 5, -4, {0, 8, 12, 15, 19}, {{27, 31, X}, {31, 27, 24}}},
       {3, 1, -9, {3, 7, 10, 17, 19}, {{31, 29, 27}, {22, 27, X}}},
       {1, 1, -11, {3, 8, 13, 17, 20}, {{32, 29, 25}, {27, 29, X}}},
       {0, 11, -12, {0, 7, 10, 17, 19}, {{24, 22, 19}, {24, X, X}}}}}},
    {"Gleaner's Lamp", "major", {52, 35, 35, 70, 35, 45, 40, 65, 60, 20}, 56, TB_GLASS, 0, 88, 12, 18,
     {{{0, 3, -12, {-5, 0, 4, 9, 14}, {{16, 14, X}, {12, 14, 16}}},
       {5, 1, -19, {-5, 0, 5, 9, 12}, {{21, 19, X}, {17, 12, X}}},
       {4, 8, -20, {-5, -1, 4, 11, 14}, {{19, 14, X}, {14, 16, 19}}},
       {9, 7, -15, {-3, 0, 4, 9, 14}, {{16, 12, X}, {21, 16, 14}}}},
      {{2, 10, -22, {-5, 0, 5, 9, 14}, {{17, 14, X}, {21, 19, 14}}},
       {0, 1, -20, {-5, 0, 4, 7, 14}, {{19, 16, X}, {14, 12, X}}},
       {5, 5, -19, {-3, 0, 5, 9, 16}, {{16, 21, X}, {24, 21, 16}}},
       {7, 11, -17, {-5, 0, 7, 9, 14}, {{14, 12, X}, {14, 19, X}}}}}},
};
#undef X
#define NONE 99
static const preset_t *ps(int i) { return &PRESETS[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return ps(i)->name; }
const char *en_style_scale(int i) { return ps(i)->scale; }
int en_style_tonic(int i) { return ps(i)->tonic; }
int en_style_sky(int i) { return ps(i)->sky; }
void en_style_recipe(int i, int16_t *par)
{
    int k;
    for (k = 0; k < P_NSTYLE; k++)
        par[k] = ps(i)->v[k];
}
#ifdef EN_HOST
int en_style_chord(int i, int k, int *bass, int *v5, int *l6)
{
    const chd_t *c = &ps(i)->ch[k >> 2 & 1][k & 3];
    int j;
    *bass = c->bass;
    for (j = 0; j < 5; j++)
        v5[j] = c->v[j];
    for (j = 0; j < 6; j++)
        l6[j] = c->l[j / 3][j % 3];
    return c->root;
}
#endif
/* the keys the nights bring: home, a fourth, a tone back, then a fifth back, and home again; downward for the higher
 * presets */
int en_key_off(int key)
{
    static const int8_t UP[4] = {0, 5, 3, -2}, DN[4] = {0, -5, -3, 2};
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
enum { C_SET, C_STYLE, C_WORLD, C_PLAY, C_HOLD, C_FF, C_EVENT, C_NOTE, C_PANIC, C_HOUR };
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
void en_play(int on) { post(C_PLAY, on, 0); }
void en_hold(int on) { post(C_HOLD, on, 0); }
void en_ff(int minutes) { post(C_FF, 0, minutes); }
void en_hour(int h) { post(C_HOUR, h, 0); }
void en_event(int kind) { post(C_EVENT, kind, 0); }
void en_note(int note, int vel) { post(C_NOTE, note, vel); }
void en_panic(void) { post(C_PANIC, 0, 0); }

/* -------------------------------------------------------------- state --- */
volatile uint8_t en_playing, en_style_i, en_held, en_chord_pc, en_chord_q, en_voices, en_v_note[EN_NV];
volatile uint16_t en_chord_pcs;
volatile float en_wind, en_gust, en_flash, en_v_amp[EN_NV], en_v_x[EN_NV], en_vu_l, en_vu_r;
volatile en_gust_t en_front[EN_NG];
volatile uint32_t en_now_ms, en_quiet_ms, en_notes_played, en_chords, en_bird_ms;
#ifdef EN_HOST
void (*en_dbg_note)(uint32_t ms, int note, float vel, int role, float x);
void (*en_dbg_chord)(uint32_t ms, int root_pc, int q, int bass, uint32_t pcs, int step);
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
static inline __attribute__((always_inline)) float sn(float ph)    /* ph in turns, 0..1 */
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
static float bufl[BLK], bufr[BLK], rvin[BLK];
static float g_field, g_ground, g_wind, g_night; /* the mix, as gains */
static float windf, hourf, nightf;               /* the wind, the hour, how much it is night: finely */

/* ------------------------------------------------------------- the day --- */
/* the wind through the day, an hour apart: still before dawn, building to mid afternoon, easing at sunset */
static float curve(const uint8_t *c, float h)
{
    int i = (int)h;
    float f = h - (float)i;
    return ((float)c[i % 24] * (1.0f - f) + (float)c[(i + 1) % 24] * f) * 0.01f;
}
static float day_wind(float h)
{
    static const uint8_t C[24] = {28, 26, 24, 22, 20, 18, 20, 26, 36, 46, 54, 60, 66, 72, 77, 80, 78, 70, 60, 50, 42, 36, 32, 30};
    return curve(C, h);
}
float en_night(float h)
{
    if (h < 4.0f || h >= 21.5f)
        return 1.0f;
    if (h < 6.0f)
        return 1.0f - smooth01((h - 4.0f) * 0.5f);
    return h > 19.5f ? smooth01((h - 19.5f) * 0.5f) : 0.0f;
}
static float birds_at(float h)                   /* the birds: early, and a few before sunset */
{
    return h > 4.6f && h < 11.0f ? smooth01((h - 4.6f) * 0.9f) * (1.0f - 0.8f * smooth01((h - 8.0f) / 3.0f))
           : h > 16.5f && h < 20.0f ? 0.45f * smooth01(h - 16.5f) * (1.0f - smooth01(h - 19.0f)) : 0.0f;
}
const char *en_part_word(float h)
{
    return h < 4.5f ? "starry night" : h < 6.0f ? "first light" : h < 9.0f ? "still morning" : h < 12.0f ? "forenoon"
           : h < 17.0f ? "breezy afternoon" : h < 19.8f ? "gold evening" : h < 21.5f ? "last light" : "starry night";
}

/* ------------------------------------------------------------ the gusts --- */
/* a front's curve at a place, u seconds after it gets there: the stalks go over, come back, and sway out */
static float prof(float u)
{
    float e;
    if (u < -0.5f)
        return 0.0f;
    e = smooth01((u + 0.5f) * 0.85f);
    if (u > 0.7f)
        e *= fm_expf((0.7f - u) * 0.5f);
    if (u > 1.0f)
        e *= 1.0f + 0.38f * fm_minf(u - 1.0f, 1.0f) * fm_sinf((u - 1.0f) * 3.3f);
    return e;
}
static float arrive(float cross, float dir, float x) { return (dir * x + 1.0f) * 0.5f * cross; }
float en_bend(float x)
{
    float b = 0.0f;
    int i;
    for (i = 0; i < EN_NG; i++) {
        float s = en_front[i].size, c = en_front[i].cross, d = en_front[i].dir;
        if (s > 0.0f)
            b += d * s * prof(en_front[i].t - arrive(c, d, x));
    }
    return b;
}

/* ----------------------------------------------------------- the harmony --- */
/* the form: a chord takes two gusts, a pass four chords: A, A with its calls left open, B, A; every other form stays
 * with B: A, B with its calls open, B, A */
static const uint8_t PATH[2][4] = {{0, 0, 1, 0}, {0, 1, 1, 0}};
static const chd_t *chord_now(void)
{
    return &ps(style_i)->ch[PATH[W.form & 1][W.step >> 3 & 3]][W.step >> 1 & 3];
}
static int base_note(void) { return ps(style_i)->tonic + en_key_off(W.key); }
static float freq_of(int note)                   /* a note, tempered, or pure over the preset's tonic */
{
    static const int8_t JUST[12] = {0, 12, 4, 16, -14, -2, -10, 2, 14, -16, -31, -12};   /* cents off tempered */
    float c = (float)(note - 69) * 100.0f;
    if (ps(style_i)->just)
        c += (float)JUST[((note - base_note()) % 12 + 12) % 12];
    return 440.0f * fm_exp2f(c * (1.0f / 1200.0f));
}

/* ------------------------------------------------------------- the voices --- */
/* A stand of stalks: the note and a twin a hair apart, a little of the octave and a third partial that open as the
 * wind leans on it, and the air through it (noise in a resonance on the note), strongest as it starts and as it
 * fades. It swells in, holds, dies away, and trembles as the stalks sway back. */
typedef struct {
    float ph, phb, inc, incb;
    float t, rise, hold, fall, lvl, a_prev, e;   /* the envelope: seconds in; its shape; its level; now */
    float h2, h3, m3, tw, br, sway;
    float y1, y2, rc, rr2, rg;
    float gl, gr, send, x;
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
        float a = vo[i].lvl * vo[i].e + (vo[i].t < vo[i].rise + vo[i].hold ? 1.0f : 0.0f);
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

/* the stands sound: a note at a place x (-1..1), its level, the envelope's times (s) */
static vo_t *sound(int note, float x, float lvl, float rise, float hold, float fall, int role)
{
    /*                          twin  2nd    3rd    its multiple, breath */
    static const float TB[4][5] = {{0.30f, 0.10f, 0.20f, 3.0f, 1.25f},     /* straw: hollow, airy */
                                   {0.42f, 0.24f, 0.10f, 3.0f, 0.75f},     /* a warm hum */
                                   {0.38f, 0.10f, 0.07f, 4.0f, 0.55f},     /* glassy */
                                   {0.30f, 0.30f, 0.22f, 3.0f, 0.85f}};    /* reedy */
    const float *tb = TB[ps(style_i)->tb & 3];
    vo_t *v = vo_get();
    float f = freq_of(note), w, r, bw, pan, hi, breath = pf(P_BREATH);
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
    v->a_prev = v->e = 0.0f;
    v->sway = 0.4f + 0.3f * frand();
    v->inc = f / EN_SR;
    v->incb = (f + (ps(style_i)->tb == TB_GLASS ? 0.35f : 0.5f) + 0.5f * frand()) / EN_SR;
    hi = fm_clampf(((float)note - 62.0f) / 26.0f, 0.0f, 1.0f);   /* (high up: thinner, softer) */
    v->lvl = lvl * (1.0f - 0.42f * hi);
    v->tw = tb[0];
    v->h2 = tb[1] * (0.45f + 1.1f * tone) * (1.0f - 0.5f * hi);
    v->h3 = tb[2] * (0.35f + 1.3f * tone) * (1.0f - 0.65f * hi);
    v->m3 = tb[3];
    v->br = tb[4] * (0.10f + 0.62f * breath);
    bw = f * (0.03f + 0.05f * breath) + 8.0f;
    r = fm_expf(-FM_PI * bw / EN_SR);
    w = FM_TWO_PI * f / EN_SR;
    v->rc = 2.0f * r * fm_cosf(w);
    v->rr2 = r * r;
    v->rg = fm_sinf(w) * fm_sqrtf(2.0f * (1.0f - r * r)) * 1.7f;
    v->y1 = v->y2 = 0.0f;
    pan = x * fm_powf(pf(P_WIDTH) + 0.0001f, 0.6f) * 0.97f;
    v->gl = fm_sqrtf(1.0f - pan);
    v->gr = fm_sqrtf(1.0f + pan);
    v->send = role == R_LINE ? 0.55f : 0.45f;
    en_notes_played++;
    DBG_NOTE(note, lvl, role, x);
    return v;
}

/* ---- things to come: a short queue, in samples */
#define NPEND 24
static struct {
    int32_t wait;
    float x, lvl, rise, hold, fall;
    int16_t note;
    uint8_t role, used;
} pend[NPEND];
static void later(float sec, int note, float x, float lvl, float rise, float hold, float fall, int role)
{
    int i;
    for (i = 0; i < NPEND; i++)
        if (!pend[i].used) {
            pend[i].used = 1;
            pend[i].wait = (int32_t)(sec * EN_SR);
            pend[i].note = (int16_t)note;
            pend[i].x = x, pend[i].lvl = lvl, pend[i].rise = rise, pend[i].hold = hold, pend[i].fall = fall;
            pend[i].role = (uint8_t)role;
            return;
        }
}

/* ---- the ground: a low drone on the chord's bass (and its fifth, if the chord has one), two slots crossfading as the
 * chord moves; it swells under a strong gust */
static struct {
    float ph[4], inc[4], amp, tgt, fif;
} gd[2];
static int gd_cur;
static float gd_sw;
static void ground_to(int note, int fifth)
{
    int k;
    float f = freq_of(note);
    if (gd[gd_cur].inc[0] == f / EN_SR && gd[gd_cur].tgt > 0.0f)
        return;
    gd[gd_cur].tgt = 0.0f;
    gd_cur ^= 1;
    gd[gd_cur].tgt = 1.0f;
    gd[gd_cur].fif = fifth ? 1.0f : 0.0f;
    gd[gd_cur].inc[0] = f / EN_SR;
    gd[gd_cur].inc[1] = (2.0f * f + 0.22f) / EN_SR;
    gd[gd_cur].inc[2] = (f * 1.5f * (ps(style_i)->just ? 1.0f : 0.99887f) * 2.0f) / EN_SR;   /* the fifth, an octave up */
    gd[gd_cur].inc[3] = (4.0f * f + 0.31f) / EN_SR;
    for (k = 0; k < 4; k++)
        gd[gd_cur].ph[k] = 0.0f;
}

static void chord_on(void)                       /* the chord of this step: the ground, the header, the ear */
{
    const chd_t *c = chord_now();
    int k, b = base_note(), bass;
    uint32_t pcs = 0;
    for (k = 0; k < 5; k++)
        pcs |= 1u << ((b + c->v[k]) % 12);
    bass = b + c->bass;
    while (bass < 34)
        bass += 12;
    while (bass > 47)
        bass -= 12;
    pcs |= 1u << (bass % 12);
    ground_to(bass, pcs >> ((bass + 7) % 12) & 1u);
    en_chord_pc = (uint8_t)((b + c->root) % 12);
    en_chord_q = (uint8_t)c->kind;
    en_chord_pcs = (uint16_t)pcs;
#ifdef EN_HOST
    if (en_dbg_chord)
        en_dbg_chord(en_now_ms, en_chord_pc, c->kind, bass, pcs, W.step);
#endif
}

static float gust_wait;
static int first_gust, forced;

/* a gust comes: its size from the wind and its place in the pass; the tones it reaches, laid over the field the way
 * it runs; the line on top */
static void gust_start(void)
{
    /* the pass's own rise and fall: strongest at the third chord's answer, easing over the last */
    static const uint8_t ARC[8] = {82, 96, 90, 108, 100, 122, 92, 80};
    static const int8_t ORDER[5][5] = {{0, 1, 2, 3, 4}, {0, 2, 1, 3, 4}, {1, 0, 2, 4, 3}, {4, 3, 2, 1, 0}, {2, 0, 1, 3, 4}};
    /* the line's rhythm over the sweep, in hundredths: even, short-short-long, long-short-long, leaning; for two */
    static const int8_t TIME[7][3] = {{44, 69, 94}, {42, 56, 90}, {38, 74, 92}, {48, 62, 94}, {46, 92, 0}, {60, 90, 0}, {40, 78, 0}};
    const chd_t *c;
    const int8_t *ln, *tm;
    int8_t back[3];
    float size, cross, pace, u, lv, rise, dir;
    int i, g = 0, half, pass, nv, nl = 0, k, b, n;
    int notes[5], nn = 0;
    if (!first_gust)
        W.step = (uint8_t)((W.step + 1) % EN_NSTEP);
    half = W.step & 1;
    pass = W.step >> 3 & 3;
    if ((W.step & 7) == 0 && !first_gust) {      /* a new pass: the wind may turn; a new form: the night's key */
        if (wfrand(&W) < 0.45f) {
            W.dir ^= 1u;
            DBG_EVENT(EV_NONE, "the wind turns", 0.0f);
        }
        if (W.step == 0)
            W.form = (uint8_t)((W.form + 1) % 6);
        if (W.step == 0 && W.key != W.key_to) {
            W.key = W.key_to;
            DBG_EVENT(EV_NONE, "a new key", (float)en_key_off(W.key));
        }
    }
    c = chord_now();
    b = base_note();
    if (!half || first_gust) {                   /* the chord moves on: what is not in it dies away first */
        chord_on();
        if (!first_gust)
            en_chords++;
        for (i = 0; i < EN_NV; i++)
            if (vo[i].on && vo[i].role != R_KEY && !(en_chord_pcs >> (vo[i].note % 12) & 1u))
                vo_end(&vo[i], 1.3f);
    }
    W.gusts++;
    size = windf * 1.12f * (float)ARC[W.step & 7] * 0.01f * (0.88f + 0.24f * frand());
    if (forced)
        size = fm_maxf(size, 1.0f);
    forced = 0;
    size = fm_clampf(size, 0.08f, 1.2f);
    dir = W.dir ? -1.0f : 1.0f;
    pace = fm_exp2f((0.5f - pf(P_SWEEP)) * 1.7f);
    cross = lerp(8.6f, 5.0f, fm_minf(size, 1.0f)) * pace * (0.92f + 0.16f * frand());
    for (i = 0; i < EN_NG; i++)                  /* the front: a free slot, or the oldest */
        if (en_front[i].size <= 0.0f) {
            g = i;
            break;
        } else if (en_front[i].t > en_front[g].t) {
            g = i;
        }
    en_front[g].size = 0.0f;
    en_front[g].t = 0.0f;
    en_front[g].cross = cross;
    en_front[g].dir = dir;
    en_front[g].size = size;
    DBG_EVENT(EV_GUST, dir > 0.0f ? "gust >" : "gust <", size);
    /* the next one: closer together as it blows; a longer breath after a pass, longer still after the form */
    gust_wait = cross + (3.0f + 5.0f * (1.0f - windf)) * fm_exp2f((0.5f - pf(P_GUSTS)) * 2.2f) * (0.8f + 0.4f * frand());
    if ((W.step & 7) == 7)
        gust_wait += (pass == 3 ? 6.0f : 3.0f) * fm_exp2f((0.5f - pf(P_GUSTS)) * 1.4f);
    /* the tones: more of them, from the top down, the stronger it is; the bottom one only in a full gust */
    nv = size < 0.20f ? 0 : size < 0.30f ? 1 : size < 0.42f ? 2 : size < 0.55f ? 3 : size < 0.68f ? 4 : 5;
    ln = c->l[half];
    if (pass == 1 && !half) {                    /* the second pass: the calls left open, chords alone */
        ln = 0;
        nv = nv < 2 ? 2 : nv;
    }
    while (ln && nl < 3 && ln[nl] != NONE)
        nl++;
    if (nl > 1 && W.form % 3 == 2 && en_chord_pcs >> ((b + ln[0]) % 12) & 1u) {
        for (k = 0; k < nl; k++)                 /* every third form the line is sung from its end, if it closes so */
            back[k] = ln[nl - 1 - k];
        ln = back;
    }
    tm = TIME[nl == 3 ? irand(4) : 4 + irand(3)];
    {
        const int8_t *od = ORDER[irand(size > 0.42f ? 5 : 2)];
        for (k = 0; k < 5; k++) {
            int t = od[k], dup = 0;
            if (t < 5 - nv)
                continue;
            for (i = 0; i < nl; i++)
                dup |= ln[i] == c->v[t];
            if (!dup)
                notes[nn++] = c->v[t];
        }
    }
    n = nn + nl;
    lv = 0.125f * (0.62f + 0.42f * fm_minf(size, 1.0f)) * fm_powf((float)(n < 3 ? 3 : n), -0.3f);
    rise = lerp(1.15f, 0.5f, fm_minf(size, 1.0f));
    for (k = 0; k < nn; k++) {                   /* the chord over the first three quarters of the field */
        u = nl ? ((float)k + 0.25f) / (float)nn * 0.74f : ((float)k + 0.4f) / (float)nn * 0.96f;
        u += (frand() - 0.5f) * 0.03f;
        later(u * cross, b + notes[k], dir * (2.0f * u - 1.0f) * 0.94f, lv * 0.82f * (0.92f + 0.16f * frand()),
              rise * 1.25f, 0.5f + 0.5f * pace, (3.6f + 1.6f * size) * fm_sqrtf(pace), R_CHORD);
    }
    for (k = 0; k < nl; k++) {                   /* the line, unhurried, out over the far side */
        u = nl == 1 ? 0.75f : (float)tm[k] * 0.01f;
        if (!nn)                                 /* (light air, the line alone: over the whole field) */
            u = (u - 0.36f) * 1.4f + 0.1f;
        later(u * cross, b + ln[k], dir * (2.0f * u - 1.0f) * 0.94f, lv * (k == nl - 1 ? 1.12f : 1.0f), rise * 0.72f,
              (k == nl - 1 ? 0.9f : 0.35f) * (0.5f + 0.5f * pace), (k == nl - 1 ? 4.2f : 3.0f) * fm_sqrtf(pace), R_LINE);
    }
    first_gust = 0;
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
    w->rng = en_hash(0x464C4431u, (uint32_t)style);
    w->clock = (uint32_t)p->hour4 * 900u;
    w->wind = (uint16_t)(1000.0f * fm_clampf(day_wind((float)p->hour4 * 0.25f) * (0.30f + 1.1f * (float)p->v[P_WIND] * 0.01f), 0.0f, 1.0f));
    w->wx_left = (uint16_t)(4 + wrand(w, 6));
}
int en_world_valid(const en_world_t *w, int style)
{
    return w->magic == EN_WORLD_MAGIC && w->style == style && w->wind <= 1000 && w->wander >= -300 &&
           w->wander <= 300 && w->clock < 86400u && w->step < EN_NSTEP && w->key < 4 && w->key_to < 4 && w->dir < 2 && w->form < 6;
}

static int32_t sec_left;
static int sec_n;
static float clock_rem;

/* thunder, far off: lightning in the thunderhead, then seconds later a few slow swells of low rumble */
#define NROLL 6
static struct {
    float t, wait, flash, lvl, fc, m1, m2;
    struct {
        float t0, a, att, dec;
    } r[NROLL];
    float l1, l2, r1, r2;
} th;
static void thunder(void)
{
    int k;
    float t = 0.0f;
    if (th.t >= 0.0f || th.wait >= 0.0f)
        return;
    th.flash = 0.0f;
    th.wait = 5.0f + 4.0f * frand();
    th.lvl = 0.6f + 0.4f * frand();
    th.fc = 62.0f + 45.0f * frand();
    for (k = 0; k < NROLL; k++) {
        th.r[k].t0 = t;
        th.r[k].a = (0.45f + 0.55f * frand()) * (k == 0 ? 0.7f : 1.0f - 0.1f * (float)k);
        th.r[k].att = 0.6f + 1.0f * frand();
        th.r[k].dec = 1.1f + 1.8f * frand();
        t += 0.7f + 1.5f * frand();
    }
    W.storms++;
    DBG_EVENT(EV_THUNDER, "thunder far off", th.lvl);
}

static void world_minute(void)
{
    W.minutes++;
    if (W.wx_left)
        W.wx_left--;
    if (!W.wx_left) {                            /* the weather: a little more wind than the hour's, or less */
        W.wander = (int16_t)((wfrand(&W) - 0.5f) * 300.0f);
        W.wx_left = (uint16_t)(4 + wrand(&W, 9));
    }
    {                                            /* thunder: from the afternoon into the night */
        float a = hourf > 14.0f || hourf < 2.0f ? 1.0f : 0.12f, s = pf(P_STORMS);
        if (wfrand(&W) < a * s * 0.42f)
            thunder();
    }
}
static void world_second(void)
{
    float t, before = hourf;
    if (!en_held) {
        uint32_t whole;
        clock_rem += 86400.0f / ((float)en_day_minutes(par[P_DAY]) * 60.0f);
        whole = (uint32_t)clock_rem;
        clock_rem -= (float)whole;
        W.clock = (W.clock + whole) % 86400u;
    }
    hourf = (float)W.clock * (1.0f / 3600.0f);
    if (before < 2.0f && hourf >= 2.0f) {        /* the depth of the night: a near key, at the next new form */
        W.days++;
        W.key_to = (uint8_t)((W.key_to + 1) & 3);
    }
    nightf = en_night(hourf);
    t = fm_clampf(day_wind(hourf) * (0.30f + 1.1f * pf(P_WIND)) + (float)W.wander * 0.001f, 0.07f, 1.0f);
    windf += (t - windf) * (1.0f / 30.0f);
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

/* ------------------------------------------------------------- the night --- */
/* a bird far off in the morning: a flute-like phrase of four or five notes from the chord, high, sliding between
 * them (a meadowlark's shape) */
static struct {
    float ph, f, f_to, t, len, amp, pan, lp;
    int n, i, shape, root;
} bd;
static float bird_wait = 14.0f;
static const int8_t BIRD[4][6] = {{4, 2, 3, 1, 0, -1}, {2, 4, 3, 0, -1, 0}, {0, 3, 4, 2, 1, 0}, {3, 3, 1, 2, -1, 0}};
static const uint8_t BLEN[4][6] = {{34, 22, 16, 16, 40, 0}, {26, 18, 30, 44, 0, 0}, {18, 30, 14, 14, 18, 40}, {16, 28, 18, 40, 0, 0}};
static void bird_note(void)
{
    int s = BIRD[bd.shape][bd.i], m;
    m = bd.root + chord_now()->v[s < 0 ? 0 : s];
    while (m < 88)
        m += 12;
    while (m > 101)
        m -= 12;
    bd.f_to = freq_of(m);
    if (bd.i == 0)
        bd.f = bd.f_to * 0.94f;
    bd.len = (float)BLEN[bd.shape][bd.i] * 0.01f;
    bd.t = 0.0f;
}
static void birds(float dt)
{
    float b = birds_at(hourf);
    if (bd.n) {
        if (bd.t >= bd.len) {
            if (++bd.i >= bd.n)
                bd.n = 0;
            else
                bird_note();
        }
        return;
    }
    if (b < 0.05f)
        return;
    bird_wait -= dt * b;
    if (bird_wait <= 0.0f) {
        bd.shape = irand(4);
        bd.n = 0;
        while (bd.n < 6 && BLEN[bd.shape][bd.n])
            bd.n++;
        bd.i = 0;
        bd.root = base_note();
        bd.amp = 0.45f + 0.55f * frand();
        bd.pan = frand() * 1.6f - 0.8f;
        bird_wait = 9.0f + 22.0f * frand();
        en_bird_ms = en_now_ms ? en_now_ms : 1u;
        bird_note();
        DBG_EVENT(EV_BIRD, "a bird", 0.0f);
    }
}

/* the crickets: three that chirp, each at its own pace, and one long soft trill, all high on the key's root or fifth;
 * every pulse a rounded swell, never a click */
#define NCR 4
static struct {
    float ph, pp, t, per, len, e, pan;
} cr[NCR];

/* ------------------------------------------------------------- the space --- */
/* the open field, the sky over it: three diffusers, four long damped lines through a Householder mix */
#define RV0 2377
#define RV1 2969
#define RV2 3617
#define RV3 4409
#define AP0 307
#define AP1 461
#define AP2 743
static float rv_buf[RV0 + RV1 + RV2 + RV3 + AP0 + AP1 + AP2] EN_POOL;
static float *rv_d[4], *ap_d[3];
static const int RV_N[4] = {RV0, RV1, RV2, RV3}, AP_N[3] = {AP0, AP1, AP2};
static int rv_p[4], ap_p[3];
static float rv_lp[4], rv_g[4], rv_hp;
static float rv_t60 = -1.0f;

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
        en_front[i].size = 0.0f;
    for (i = 0; i < 128; i++)
        key_v[i] = 0;
    gd[0].amp = gd[1].amp = gd[0].tgt = gd[1].tgt = 0.0f;
    gd_sw = 0.0f;
    bd.n = 0;
    th.t = th.wait = th.flash = -1.0f;
    en_flash = 0.0f;
}
static void world_take(void)                     /* after a new world: its derived state */
{
    quiet();
    windf = (float)W.wind * 0.001f;
    en_wind = windf;
    hourf = (float)W.clock * (1.0f / 3600.0f);
    nightf = en_night(hourf);
    clock_rem = 0.0f;
    first_gust = 1;
    W.step &= (uint8_t)~1u;                      /* (a chord from its call) */
    gust_wait = 0.4f;
    forced = 0;
    chord_on();
    world_publish();
}

/* a key: the stand on the chord tone nearest it, while it is held; its place in the field by its pitch */
static void key(int note, int vel)
{
    int m, d, best = -1;
    note &= 127;
    if (key_v[note]) {
        vo_t *v = &vo[key_v[note] - 1];
        if (v->on && v->held && v->role == R_KEY)
            vo_end(v, 2.6f);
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
    if (best < 24 || best > 108)
        return;
    {
        vo_t *v = sound(best, fm_clampf(((float)note - 66.0f) / 16.0f, -0.95f, 0.95f),
                        (0.03f + 0.08f * pf(P_TOUCH)) * (0.6f + 0.4f * (float)vel / 127.0f), 0.3f, 0.0f, 2.6f, R_KEY);
        v->held = 1;
        key_v[note] = (uint8_t)(v - vo + 1);
    }
}

static float play_g;                             /* the place, fading in and out with PLAY */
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
        W.step = (uint8_t)((W.step + 5) % EN_NSTEP);   /* (five gusts a minute or so) */
        if (W.step < 5)
            W.key = W.key_to;
    }
    th.t = th.wait = th.flash = -1.0f;
    en_flash = 0.0f;
    W.step &= (uint8_t)~1u;
    first_gust = 1;
    if (minutes > 0)
        en_chords++;
    chord_on();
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
        case C_PLAY: play_on(a); break;
        case C_HOLD: en_held = a != 0; break;
        case C_FF: ff(b); break;
        case C_HOUR:
            W.clock = (uint32_t)(a % 24) * 3600u;
            hourf = (float)(a % 24);
            nightf = en_night(hourf);
            windf = fm_clampf(day_wind(hourf) * (0.30f + 1.1f * pf(P_WIND)), 0.07f, 1.0f);
            break;
        case C_EVENT:
            if (a == EV_GUST) {
                if (!en_playing)
                    play_on(1);
                forced = 1;
                gust_wait = fm_minf(gust_wait, 0.25f);
            } else if (a == EV_THUNDER)
                thunder();
            else if (a == EV_BIRD)
                bird_wait = 0.0f;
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
    for (i = 0; i < NCR; i++) {
        cr[i].ph = 0.0f;
        cr[i].pp = 0.0f;
        cr[i].t = (float)i * 0.31f;
        cr[i].e = 0.0f;
    }
    q_r = q_w;
    style_i = 0;
    en_style_i = 0;
    en_playing = 0;
    en_held = 0;
    play_g = 0.0f;
    en_notes_played = 0;
    en_chords = 0;
    en_bird_ms = 0;
    sec_left = (int32_t)EN_SR;
    sec_n = 0;
    bird_wait = 14.0f;
    en_world_fresh(0, &W);
    world_take();
}

static float trim_g(void) { return fm_db2lin((float)ps(style_i)->trim * 0.1f); }

/* the stands: each voice's envelope a block, its sound a sample */
static void render_voices(uint32_t n)
{
    int i, voices = 0;
    uint32_t j;
    float dt = (float)n / EN_SR, g = g_field * trim_g(), inv = 1.0f / (float)n;
    for (i = 0; i < EN_NV; i++) {
        vo_t *v = &vo[i];
        float a0, a1, da, e, ph, phb, inc, incb, h2, h3, m3, tw, y1, y2, rc, rr2, rg, gl0, gr0, sd, b0, tr;
        if (!v->on) {
            en_v_amp[i] = 0.0f;
            continue;
        }
        v->t += dt;
        e = env_at(v, v->t);
        if (!v->held && v->t > v->rise + v->hold + v->fall) {
            v->on = 0;
            en_v_amp[i] = 0.0f;
            continue;
        }
        voices++;
        v->e = e;
        /* the sway: a slow tremble as the stalks rock back, fading in */
        tr = 1.0f - 0.16f * smooth01((v->t - v->rise) * 0.7f) * (1.0f + fm_sinf(v->t * (3.0f + v->sway)));
        en_v_amp[i] = e * tr * fm_minf(v->lvl * 13.0f, 1.0f);
        en_v_x[i] = v->x;
        en_v_note[i] = (uint8_t)v->note;
        a0 = v->a_prev;
        a1 = v->lvl * e * tr * g;
        v->a_prev = a1;
        if (a0 < 1e-6f && a1 < 1e-6f)
            continue;
        da = (a1 - a0) * inv;
        b0 = v->br * (0.5f + 0.9f * (1.0f - e));
        ph = v->ph, phb = v->phb, inc = v->inc * (1.0f + 0.0016f * e), incb = v->incb * (1.0f + 0.0016f * e);
        h2 = v->h2 * (0.25f + 0.75f * e), h3 = v->h3 * (0.1f + 0.9f * e * e), m3 = v->m3, tw = v->tw;
        y1 = v->y1, y2 = v->y2, rc = v->rc, rr2 = v->rr2, rg = v->rg;
        gl0 = v->gl, gr0 = v->gr, sd = v->send;
        for (j = 0; j < n; j++) {
            float ph2, ph3, s, y = rc * y1 - rr2 * y2 + rg * noise(&nrng);
            y2 = y1;
            y1 = y;
            ph = wrap1(ph + inc);
            phb = wrap1(phb + incb);
            ph2 = ph + ph;                       /* (the table wraps: sn takes any phase from 0 up) */
            ph3 = ph * m3;
            s = (sn(ph) + tw * sn(phb) + h2 * sn(ph2) + h3 * sn(ph3) + b0 * y) * a0;
            bufl[j] += s * gl0;
            bufr[j] += s * gr0;
            rvin[j] += s * sd;
            a0 += da;
        }
        v->ph = ph, v->phb = phb, v->y1 = fm_flush(y1), v->y2 = fm_flush(y2);
    }
    en_voices = (uint8_t)voices;
    if (!voices)
        en_quiet_ms = en_now_ms;
}

/* the ground: the drone, always there and soft, and its swell under a strong gust */
static void render_ground(uint32_t n)
{
    uint32_t j;
    int i;
    float dt = (float)n / EN_SR, mid = fm_fabsf(en_bend(0.0f)), to, sw = pf(P_SWELL), tone = pf(P_TONE), lv;
    en_gust = mid;
    to = smooth01((mid - 0.22f) * 1.5f);
    gd_sw += (to - gd_sw) * fm_minf(dt / (to > gd_sw ? 0.9f : 2.6f), 1.0f);
    lv = g_ground * trim_g() * play_g * sw * (0.050f + 0.165f * gd_sw);
    for (i = 0; i < 2; i++) {
        float a0 = gd[i].amp, a1, da, p0 = gd[i].ph[0], p1 = gd[i].ph[1], p2 = gd[i].ph[2], p3 = gd[i].ph[3];
        float i0 = gd[i].inc[0], i1 = gd[i].inc[1], i2 = gd[i].inc[2], i3 = gd[i].inc[3];
        float w1 = 0.42f + 0.25f * gd_sw, w2 = gd[i].fif * (0.20f + 0.10f * gd_sw), w3 = (0.05f + 0.18f * gd_sw) * tone;
        a1 = a0 + (gd[i].tgt * lv - a0) * fm_minf(dt / 1.1f, 1.0f);
        gd[i].amp = a1;
        if (a0 < 1e-6f && a1 < 1e-6f)
            continue;
        da = (a1 - a0) / (float)n;
        for (j = 0; j < n; j++) {
            float s, d;
            p0 = wrap1(p0 + i0);
            p1 = wrap1(p1 + i1);
            p2 = wrap1(p2 + i2);
            p3 = wrap1(p3 + i3);
            s = (sn(p0) + w1 * sn(p1)) * a0;
            d = (w2 * sn(p2) + w3 * sn(p3)) * a0;
            bufl[j] += s + d * 1.2f;
            bufr[j] += s + d * 0.8f;
            rvin[j] += (s * 0.12f + d * 0.5f);
            a0 += da;
        }
        gd[i].ph[0] = p0, gd[i].ph[1] = p1, gd[i].ph[2] = p2, gd[i].ph[3] = p3;
    }
}

/* the wind through the wheat: a dry hiss with a rustle in it that crosses the field with each front (left and right
 * each follow the bend where they are), and a low rush behind it */
static struct {
    float l1, l2, r1, r2, hl, hl2, hr, hr2, ml, mr, al, ar;
} wn;
static void render_wind(uint32_t n)
{
    uint32_t j;
    float g = g_wind * play_g, bl, br, base = 0.10f + 0.30f * windf, wl, wr, dal, dar, al, ar, ra;
    float kh = onepole(5200.0f + 2200.0f * windf), khp = onepole(1500.0f), km = onepole(38.0f), kl = onepole(150.0f + 260.0f * windf);
    if (g < 1e-6f) {
        wn.al = wn.ar = 0.0f;
        return;
    }
    wl = fm_powf(pf(P_WIDTH) + 0.0001f, 0.6f) * 0.85f;
    bl = fm_fabsf(en_bend(-wl));
    br = fm_fabsf(en_bend(wl));
    al = g * (base * base + 0.85f * bl * fm_sqrtf(bl + 0.02f));
    ar = g * (base * base + 0.85f * br * fm_sqrtf(br + 0.02f));
    wr = 1.0f / (float)n;
    dal = (al - wn.al) * wr;
    dar = (ar - wn.ar) * wr;
    al = wn.al, ar = wn.ar;
    ra = 0.9f;
    for (j = 0; j < n; j++) {
        float a = noise(&nrng), b = noise(&nrng2), hl, hr, rl, rr;
        wn.hl += (a - wn.hl) * kh;
        wn.hl2 += (wn.hl - wn.hl2) * khp;
        wn.hr += (b - wn.hr) * kh;
        wn.hr2 += (wn.hr - wn.hr2) * khp;
        wn.ml += (fm_fabsf(a * b) - wn.ml) * km; /* the rustle: the hiss's level, restless */
        wn.mr += (fm_fabsf(a + b) * 0.375f - wn.mr) * km;
        rl = wn.ml * 4.0f;
        rr = wn.mr * 4.0f;
        hl = (wn.hl - wn.hl2) * rl * rl * rl;
        hr = (wn.hr - wn.hr2) * rr * rr * rr;
        wn.l1 += (a - wn.l1) * kl;
        wn.l2 += (wn.l1 - wn.l2) * kl;
        wn.r1 += (b - wn.r1) * kl;
        wn.r2 += (wn.r1 - wn.r2) * kl;
        bufl[j] += (hl * 0.33f + wn.l2 * ra) * al;
        bufr[j] += (hr * 0.33f + wn.r2 * ra) * ar;
        al += dal;
        ar += dar;
    }
    wn.al = al, wn.ar = ar;
}

/* the NIGHT part: the crickets, the bird, the thunder */
static void render_night(uint32_t n)
{
    uint32_t j;
    int i;
    float dt = (float)n / EN_SR, g = g_night * play_g;
    if (th.flash >= 0.0f) {                      /* lightning inside the cloud: it glows, flickers, fades */
        float t = th.flash;
        en_flash = th.lvl * (t < 0.12f ? t * 8.0f : t < 0.3f ? 0.45f : t < 0.5f ? 0.9f : fm_expf((0.5f - t) * 3.0f));
        th.flash += dt;
        if (th.flash > 2.0f) {
            th.flash = -1.0f;
            en_flash = 0.0f;
        }
    }
    if (th.wait >= 0.0f) {
        th.wait -= dt;
        if (th.wait < 0.0f)
            th.t = 0.0f;
    }
    if (th.t >= 0.0f) {
        float e = 0.0f, a = onepole(th.fc), a2 = onepole(th.fc * 1.4f);
        int k, alive = 0;
        for (k = 0; k < NROLL; k++) {
            float t = th.t - th.r[k].t0;
            if (t < 0.0f) {
                alive = 1;
                continue;
            }
            e += th.r[k].a * (t < th.r[k].att ? smooth01(t / th.r[k].att) : fm_expf(-(t - th.r[k].att) / th.r[k].dec));
            if (t < th.r[k].att + 6.0f * th.r[k].dec)
                alive = 1;
        }
        th.m1 += (noise(&rng) - th.m1) * 0.05f;
        th.m2 += (th.m1 - th.m2) * 0.05f;
        e = fm_clampf(e * (1.0f + 3.0f * th.m2), 0.0f, 1.5f) * th.lvl * g * 2.3f;
        for (j = 0; j < n; j++) {
            float x = noise(&nrng), y = noise(&nrng2);
            th.l1 += (x - th.l1) * a;
            th.l2 += (th.l1 - th.l2) * a2;
            th.r1 += (y - th.r1) * a;
            th.r2 += (th.r1 - th.r2) * a2;
            bufl[j] += th.l2 * e;
            bufr[j] += (th.r2 * 0.8f + th.l2 * 0.2f) * e;
            rvin[j] += th.l2 * e * 0.2f;
        }
        th.t += dt;
        if (!alive)
            th.t = -1.0f;
    }
    if (g < 1e-6f)
        return;
    if (nightf > 0.01f) {
        static const float PAN[NCR] = {-0.75f, 0.6f, 0.15f, -0.2f}, PULSE[NCR] = {27.0f, 31.0f, 24.0f, 41.0f},
                           PER[NCR] = {0.92f, 1.17f, 1.53f, 9.0f}, LEN[NCR] = {0.34f, 0.29f, 0.42f, 6.0f},
                           LV[NCR] = {0.0260f, 0.0220f, 0.0160f, 0.0085f};
        static const int8_t SEMI[NCR] = {0, 7, 12, 7};
        for (i = 0; i < NCR; i++) {
            int m = base_note() + SEMI[i];
            float inc, pi = PULSE[i] / EN_SR, lv = LV[i] * g * nightf * (1.0f - 0.5f * windf), e0 = cr[i].e, e1, de;
            float gl = 1.0f - 0.8f * PAN[i], gr = 1.0f + 0.8f * PAN[i];
            while (m < 95)
                m += 12;
            inc = freq_of(m > 106 ? m - 12 : m) / EN_SR;
            cr[i].t += dt;
            if (cr[i].t > PER[i]) {              /* its next chirp, hardly ever quite even */
                cr[i].t -= PER[i];
                cr[i].pp = 0.0f;
                cr[i].len = LEN[i] * (0.9f + 0.2f * frand());
                if (i < 3 && frand() < 0.12f)    /* (a chirp's rest) */
                    cr[i].len = 0.0f;
            }
            e1 = cr[i].t < cr[i].len ? smooth01(cr[i].t * (i == 3 ? 0.7f : 9.0f)) * smooth01((cr[i].len - cr[i].t) * (i == 3 ? 0.7f : 12.0f)) * lv : 0.0f;
            cr[i].e = e1;
            if (e0 <= 0.0f && e1 <= 0.0f)
                continue;
            de = (e1 - e0) / (float)n;
            for (j = 0; j < n; j++) {
                float p, s;
                cr[i].ph = wrap1(cr[i].ph + inc);
                cr[i].pp = wrap1(cr[i].pp + pi);
                p = sn(cr[i].pp * 0.5f);         /* a pulse: sin squared, 0 at each end */
                s = sn(cr[i].ph) * p * p * e0;
                bufl[j] += s * gl;
                bufr[j] += s * gr;
                rvin[j] += s * 0.7f;
                e0 += de;
            }
        }
    }
    if (bd.n) {
        float k = fm_minf(dt * 38.0f, 1.0f), e0, e1, de, inc, lv = 0.034f * bd.amp * g;
        e0 = smooth01(bd.t * 22.0f) * smooth01((bd.len - bd.t) * 16.0f) * lv;
        bd.t += dt;
        e1 = bd.t < bd.len ? smooth01(bd.t * 22.0f) * smooth01((bd.len - bd.t) * 16.0f) * lv : 0.0f;
        bd.f += (bd.f_to - bd.f) * k;
        inc = bd.f * (1.0f + 0.004f * fm_sinf(bd.t * 60.0f)) / EN_SR;
        de = (e1 - e0) / (float)n;
        for (j = 0; j < n; j++) {
            float s;
            bd.ph = wrap1(bd.ph + inc);
            s = (sn(bd.ph) + 0.06f * sn(bd.ph * 2.0f)) * e0;
            bufl[j] += s * (0.45f - 0.35f * bd.pan);
            bufr[j] += s * (0.45f + 0.35f * bd.pan);
            rvin[j] += s * 1.5f;
            e0 += de;
        }
    }
}

static void render_space(uint32_t n)
{
    uint32_t j;
    float room = pf(P_ROOM), tone = pf(P_TONE), damp = 0.50f - 0.2f * tone + 0.12f * nightf;
    float wet = 0.18f + 0.62f * room, khp = onepole(140.0f);
    int i;
    float t60 = 1.2f + 4.6f * room;
    if (t60 != rv_t60) {
        rv_t60 = t60;
        for (i = 0; i < 4; i++)
            rv_g[i] = fm_exp2f(-9.966f * (float)RV_N[i] / (EN_SR * t60));
    }
    for (j = 0; j < n; j++) {
        float in, x[4], sum;
        rv_hp += (rvin[j] - rv_hp) * khp;        /* (nothing muddy in it) */
        in = rvin[j] - rv_hp;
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
        bufl[j] += (x[0] + x[2] * 0.6f) * wet;
        bufr[j] += (x[1] + x[3] * 0.6f) * wet;
    }
}

static float hp_l, hp_r, lev, vu_acc_l, vu_acc_r;
static uint32_t vu_n;
static void render_bus(int32_t *out, uint32_t n, float gain)
{
    uint32_t j;
    float hp_a = onepole(28.0f), lv_rel = fm_expf(-1.0f / (0.6f * EN_SR)), lv_att = 1.0f - fm_expf(-1.0f / (0.003f * EN_SR));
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

static void pending(int32_t k)
{
    int i;
    for (i = 0; i < NPEND; i++)
        if (pend[i].used) {
            pend[i].wait -= k;
            if (pend[i].wait > 0)
                continue;
            pend[i].used = 0;
            sound(pend[i].note, pend[i].x, pend[i].lvl, pend[i].rise, pend[i].hold, pend[i].fall, pend[i].role);
        }
}

void en_render(int32_t *out, uint32_t n, uint32_t gain_q12)
{
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 2.0f;
    static uint32_t pub;
    drain();
    g_field = en_mix_gain(par[P_MFIELD]);
    g_ground = en_mix_gain(par[P_MGROUND]);
    g_wind = en_mix_gain(par[P_MWIND]);
    g_night = en_mix_gain(par[P_MNIGHT]);
    while (n) {
        uint32_t k = n > BLK ? BLK : n, j;
        float dt = (float)k / EN_SR;
        int i;
        play_g += ((en_playing ? 1.0f : 0.0f) - play_g) * fm_minf(dt / 2.5f, 1.0f);
        for (i = 0; i < EN_NG; i++)              /* the fronts travel on, and are gone once the last stalks are still */
            if (en_front[i].size > 0.0f) {
                en_front[i].t += dt;
                if (en_front[i].t > en_front[i].cross + 11.0f)
                    en_front[i].size = 0.0f;
            }
        if (en_playing) {
            sec_left -= (int32_t)k;
            while (sec_left <= 0) {
                sec_left += (int32_t)EN_SR;
                world_second();
            }
            gust_wait -= dt;
            if (gust_wait <= 0.0f)
                gust_start();
            birds(dt);
            pending((int32_t)k);
        }
        clock_ms(k);
        for (j = 0; j < k; j++)
            bufl[j] = bufr[j] = rvin[j] = 0.0f;
        render_voices(k);
        render_ground(k);
        render_wind(k);
        render_night(k);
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
