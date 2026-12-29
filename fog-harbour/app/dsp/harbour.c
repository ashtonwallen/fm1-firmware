/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * FOG HARBOUR: ashtonwallen, 2026 */
/* The instrument (harbour.h). One compilation unit, -O2. The command queue and the render's shape are AMB-1's (by way
 * of FELT PIANO, CAVE, GLASS HARP and WIND ORGAN). */
#include "harbour.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Fog", 0, 100, 50},    {"Swell", 0, 100, 50},  {"Pace", 0, 100, 50},  {"Weather", 0, 100, 60},
    {"Horn", 0, 100, 40},   {"Bell", 0, 100, 45},   {"Ring", 0, 100, 55},  {"Room", 0, 100, 55},
    {"Width", 0, 100, 70},  {"Passing", 0, 100, 45}, {"Touch", 0, 100, 65},
    {"Bells", 0, 100, EN_MIX0}, {"Horns", 0, 100, EN_MIX0}, {"Fog", 0, 100, EN_MIX0}, {"Water", 0, 100, 66},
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
void en_param_text(int i, int v, char *buf)
{
    if (i == P_WEATHER && v == 0) {
        put_s(buf, "Steady");
    } else if (i == P_PASSING && v == 0) {
        put_s(buf, "None");
    } else if (i == P_TOUCH && v == 0) {
        put_s(buf, "Off");
    } else if (i >= P_MBELLS && i <= P_MWATER) { /* the mix: in dB */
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

static const char *const FOG_WORD[5] = {"clear", "haze", "banks", "thick", "dense"};
const char *en_fog_word(float f) { return FOG_WORD[f < 0.2f ? 0 : f < 0.4f ? 1 : f < 0.6f ? 2 : f < 0.8f ? 3 : 4]; }

/* ------------------------------------------------------------- presets --- */
/* A mode; eight chords in it (A: four, B: four), each four voices written out in semitones from the tonic: the bass,
 * two inner voices and the top, moved by step or held. The buoys' and the chimes' notes are the five of the mode with
 * no mode note a semitone under them, so they fit every chord (an octave up from the voices' tonic). The phrases, one a
 * chord: "note.beats", a call then its answer, the fourth and the eighth closing. near: the key slack water may bring.
 * bell: 0 bronze, 1 gong, 2 glass, 3 tube. horn: 0 reed, 1 diaphone, 2 whistle. beat, dur: a beat and a chord at Pace
 * 50, in hundredths of a second and in seconds. water: 0 open, 1 pilings, 2 a mooring with halyards. */
typedef struct {
    const char *name, *mode;
    int8_t v[P_NSTYLE];
    uint8_t tonic;
    int8_t near;
    uint8_t deg[7], bell, horn, beat, dur, water, light;
    int8_t ch[8][4];
    int8_t buoy[EN_NBUOY];
    const char *ph[8];
} preset_t;

#define IONIAN {0, 2, 4, 5, 7, 9, 11}
#define DORIAN {0, 2, 3, 5, 7, 9, 10}
#define LYDIAN {0, 2, 4, 6, 7, 9, 11}
#define MIXO {0, 2, 4, 5, 7, 9, 10}
#define AEOLIAN {0, 2, 3, 5, 7, 8, 10}
static const preset_t PRESETS[EN_NSTYLES] = {
    /*                          Fog Swe Pac Wea Hrn Bel Rng Roo Wid Pas */
    {"Nun and Can", "major", {46, 52, 50, 60, 40, 45, 55, 55, 70, 45}, 50, 5, MIXO, 0, 0, 105, 36, 1, 0,
     {{-12, 4, 7, 14}, {-3, 4, 7, 12}, {-7, 2, 9, 12}, {-5, 4, 9, 14},
      {-10, 5, 9, 14}, {-8, 7, 12, 16}, {-7, 5, 9, 14}, {-5, 4, 9, 12}},
     {0, 7, 4, 9, 14, 16},
     {"7.1 12.1 16.3", "14.1 12.1 9.4", "7.1 9.1 14.1 12.4", "16.1 14.5",
      "16.1 19.1 14.4", "21.1 19.1 16.4", "14.1 16.1 12.1 9.3", "7.1 9.1 12.4"}},
    {"Old Diaphone", "minor", {72, 40, 38, 45, 30, 35, 65, 65, 70, 30}, 52, 5, AEOLIAN, 1, 1, 125, 42, 0, 1,
     {{-12, 3, 7, 12}, {-4, 3, 7, 12}, {-7, 3, 8, 12}, {-5, 2, 10, 14},
      {-9, 7, 10, 15}, {-2, 5, 10, 14}, {-4, 3, 10, 12}, {-5, 5, 10, 12}},
     {0, 7, -2, 10, 5, 14},
     {"7.2 12.4", "14.1 12.1 7.4", "5.2 7.1 12.4", "14.2 10.4",
      "10.1 14.1 19.4", "17.1 14.4", "12.1 14.1 7.4", "10.2 7.4"}},
    {"Leading Lights", "Lydian", {22, 55, 52, 50, 45, 55, 60, 50, 80, 55}, 53, -5, LYDIAN, 3, 2, 95, 34, 0, 2,
     {{-12, 4, 7, 11}, {-12, 2, 6, 9}, {-8, 2, 7, 11}, {-13, 2, 6, 9},
      {-3, 4, 7, 11}, {-5, 2, 6, 11}, {-10, 6, 9, 14}, {-10, 4, 9, 14}},
     {4, 11, -1, 9, 14, 18},
     {"11.1 14.1 16.3", "18.1 14.1 9.4", "11.1 16.1 14.1 11.3", "9.1 14.1 11.4",
      "21.2 16.4", "23.1 18.1 14.4", "14.1 16.1 21.4", "16.1 14.1 9.4"}},
    {"Lobster Twine", "Dorian", {38, 66, 62, 60, 50, 50, 45, 42, 70, 60}, 50, 5, DORIAN, 0, 0, 82, 30, 2, 3,
     {{-12, 3, 10, 14}, {-7, 2, 9, 12}, {-5, 2, 10, 12}, {-9, 2, 7, 10},
      {-2, 2, 7, 14}, {-10, 5, 9, 17}, {-9, 3, 7, 15}, {-7, 3, 10, 12}},
     {0, 7, 2, 12, 9, 17},
     {"7.1 12.1 14.1 12.3", "9.1 14.1 12.3", "7.1 9.1 12.1 14.3", "12.1 9.1 7.4",
      "14.1 17.1 19.3", "21.1 19.1 17.4", "17.1 14.1 19.4", "14.1 12.1 7.1 12.3"}},
    {"Eelgrass", "major", {48, 30, 40, 50, 25, 30, 60, 62, 60, 45}, 55, -5, IONIAN, 2, 2, 118, 38, 0, 4,
     {{-12, 4, 11, 14}, {-3, 4, 11, 14}, {-7, 4, 9, 12}, {-5, 2, 9, 11},
      {-8, 2, 7, 11}, {-7, 4, 7, 12}, {-10, 5, 9, 16}, {-5, 5, 9, 14}},
     {2, -1, 9, 7, 14, 16},
     {"14.1 16.4", "16.1 19.1 14.1 16.3", "16.1 19.1 21.4", "23.1 21.1 14.4",
      "19.1 14.1 11.4", "16.1 14.1 9.4", "14.1 16.1 21.4", "19.1 16.1 14.4"}},
    {"Dead Slow", "minor", {88, 34, 28, 30, 25, 28, 70, 72, 75, 35}, 53, 3, AEOLIAN, 1, 1, 140, 46, 1, 5,
     {{-12, 0, 3, 7}, {-12, 0, 3, 8}, {-12, 2, 5, 10}, {-12, 0, 3, 8},
      {-9, 7, 10, 15}, {-10, 5, 10, 14}, {-4, 3, 8, 12}, {-5, 2, 5, 10}},
     {-5, 0, 5, 7, -2, 10},
     {"7.3 12.4", "7.1 5.1 0.4", "10.2 14.4", "12.4",
      "12.1 14.1 19.4", "17.1 14.4", "14.1 12.4", "10.1 7.4"}},
    {"Isophase", "major", {34, 48, 55, 40, 35, 60, 70, 60, 85, 25}, 57, -5, IONIAN, 2, 2, 90, 30, 0, 6,
     {{-12, -1, 4, 7}, {-15, 0, 4, 7}, {-7, 0, 4, 9}, {-17, -1, 4, 11},
      {-8, -1, 7, 11}, {-7, 2, 4, 9}, {-10, 0, 5, 9}, {-17, 2, 5, 9}},
     {2, 7, 11, 4, 14, 19},
     {"16.1 14.1 16.1 19.3", "16.1 14.1 9.4", "14.1 16.1 21.4", "23.1 21.1 19.4",
      "16.1 19.1 23.4", "21.1 23.1 21.4", "19.1 21.1 14.4", "16.1 14.1 19.4"}},
    {"Herring Scales", "Mixolydian", {18, 68, 66, 55, 50, 50, 45, 40, 75, 75}, 55, 5, MIXO, 0, 0, 78, 28, 1, 7,
     {{-12, 4, 7, 12}, {-14, 2, 5, 12}, {-7, 2, 9, 12}, {-8, 0, 7, 14},
      {-3, 7, 12, 16}, {-5, 5, 10, 14}, {-7, 5, 9, 12}, {-14, 2, 9, 12}},
     {0, 7, 4, 12, 14, 9},
     {"7.1 9.1 12.1 7.2", "9.1 12.1 14.3", "16.1 14.1 12.1 9.3", "7.1 14.1 12.3",
      "16.1 19.1 16.1 21.2", "19.1 21.1 14.3", "21.1 19.1 16.1 12.3", "14.1 12.1 9.1 12.3"}},
    {"Cold Bollard", "minor", {55, 42, 44, 55, 35, 42, 65, 60, 70, 30}, 49, 5, AEOLIAN, 3, 0, 112, 38, 2, 8,
     {{-12, 3, 10, 14}, {-4, 3, 7, 12}, {-7, 3, 8, 12}, {-5, 2, 5, 10},
      {-9, 2, 7, 10}, {-2, 2, 5, 14}, {-4, 3, 10, 12}, {-5, 3, 10, 12}},
     {0, 7, 2, 10, 5, 14},
     {"14.2 12.4", "10.1 7.1 12.4", "17.1 14.1 12.4", "10.1 5.1 7.4",
      "7.1 10.1 14.1 10.3", "17.1 19.1 14.4", "12.1 14.1 12.4", "10.1 7.5"}},
    {"Creosote", "Mixolydian", {42, 46, 46, 50, 45, 40, 50, 48, 65, 50}, 53, -5, MIXO, 1, 0, 100, 35, 1, 9,
     {{-12, 4, 9, 14}, {-2, 2, 9, 12}, {-7, 2, 9, 12}, {-8, 0, 7, 12},
      {-5, 2, 10, 14}, {-7, 5, 9, 16}, {-10, 5, 9, 14}, {-5, 5, 9, 12}},
     {0, 9, 4, 7, 14, 12},
     {"16.1 14.1 12.1 9.3", "9.1 12.1 14.3", "16.1 14.1 9.4", "7.1 9.1 12.4",
      "19.2 14.4", "21.1 19.1 16.1 21.3", "19.1 16.1 14.4", "12.1 14.1 7.4"}},
    {"Pilot Cutter", "major", {30, 74, 60, 65, 52, 55, 50, 45, 80, 85}, 52, 5, MIXO, 3, 0, 85, 31, 0, 10,
     {{-12, 7, 12, 16}, {-7, 9, 12, 14}, {-3, 7, 12, 16}, {-5, 5, 9, 14},
      {-10, 5, 9, 16}, {-8, 7, 12, 19}, {-7, 5, 9, 16}, {-5, 5, 9, 14}},
     {4, 0, 7, 9, 16, 14},
     {"12.1 16.1 19.3", "21.1 19.1 16.1 21.2", "19.1 16.1 12.3", "14.1 16.1 14.1 7.3",
      "16.1 21.1 19.1 14.3", "24.1 21.1 19.3", "16.1 19.1 21.3", "19.1 16.1 14.4"}},
    {"Haar", "Mixolydian", {66, 50, 42, 60, 55, 38, 60, 58, 70, 35}, 57, -2, MIXO, 1, 0, 115, 38, 0, 11,
     {{-12, -5, 2, 4}, {-14, -7, 2, 5}, {-7, 0, 2, 9}, {-17, -2, 2, 7},
      {-10, 0, 5, 9}, {-8, 0, 7, 12}, {-14, 2, 5, 10}, {-17, 0, 5, 9}},
     {-5, 0, 2, 7, 4, 9},
     {"0.1 2.1 4.2 7.3", "2.1 0.1 2.4", "9.1 7.1 4.1 9.3", "7.1 4.1 2.4",
      "9.1 12.1 9.1 2.3", "12.1 14.1 16.1 12.3", "14.1 12.1 7.1 14.3", "9.1 7.1 2.1 7.3"}},
    {"One Prolonged", "major", {76, 26, 22, 40, 38, 32, 75, 80, 90, 20}, 51, 5, IONIAN, 1, 1, 145, 48, 0, 12,
     {{-12, 7, 11, 14}, {-3, 4, 11, 14}, {-7, 4, 9, 12}, {-5, 2, 5, 12},
      {-8, 2, 7, 11}, {-7, 4, 9, 16}, {-10, 5, 9, 16}, {-5, 5, 9, 14}},
     {-5, 2, -1, 9, 7, 14},
     {"14.3 19.5", "14.2 16.5", "16.2 21.5", "19.2 14.5",
      "11.2 19.5", "21.6", "19.2 21.5", "21.2 14.5"}},
};
static const preset_t *ps(int i) { return &PRESETS[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return ps(i)->name; }
const char *en_style_scale(int i) { return ps(i)->mode; }
int en_style_tonic(int i) { return ps(i)->tonic; }
int en_style_near(int i) { return ps(i)->near; }
int en_style_mode(int i, int k) { return ps(i)->deg[(k % 7 + 7) % 7]; }
int en_style_chord(int i, int c, int v) { return ps(i)->ch[c & 7][v & 3]; }
int en_style_buoy(int i, int b) { return ps(i)->buoy[b % EN_NBUOY] + 12; }
int en_style_light(int i) { return ps(i)->light; }
void en_style_recipe(int i, int16_t *par)
{
    int k;
    for (k = 0; k < P_NSTYLE; k++)
        par[k] = ps(i)->v[k];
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
enum { C_SET, C_STYLE, C_WORLD, C_VISIT, C_PLAY, C_FOG, C_FF, C_EVENT, C_NOTE, C_PANIC };
#define QN 64u
static uint32_t q[QN];
static volatile uint32_t q_w, q_r;
static const en_world_t *volatile world_in;
static volatile uint32_t visit_in;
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
void en_visit(uint32_t seed)
{
    visit_in = seed;
    BARRIER();
    post(C_VISIT, 0, 0);
}
void en_play(int on) { post(C_PLAY, on, 0); }
void en_fog_turn(void) { post(C_FOG, 0, 0); }
void en_ff(int minutes) { post(C_FF, 0, minutes); }
void en_event(int kind) { post(C_EVENT, kind, 0); }
void en_note(int note, int vel) { post(C_NOTE, note, vel); }
void en_panic(void) { post(C_PANIC, 0, 0); }

/* -------------------------------------------------------------- state --- */
volatile uint8_t en_playing, en_style_i, en_chord_pc, en_chord_q, en_voices, en_fog_going = 2, en_slack;
volatile float en_fog, en_boat = -1.0f, en_wake, en_lap, en_gull_x;
volatile int8_t en_boat_dir = 1;
volatile float en_buoy_ang[EN_NBUOY], en_buoy_amp[EN_NBUOY], en_buoy_on[EN_NBUOY], en_chime_amp[2], en_horn_amp[EN_NHORN];
volatile uint8_t en_buoy_pc[EN_NBUOY], en_chime_pc[2], en_horn_pc[EN_NHORN];
volatile float en_vu_l, en_vu_r;
volatile uint32_t en_now_ms, en_hush_ms, en_notes_played, en_chords, en_gull_ms;
#ifdef EN_HOST
void (*en_dbg_note)(uint32_t ms, int midi, float vel, int role, int who, float sec);
void (*en_dbg_chord)(uint32_t ms, const int *v, int pos, int key, float sec);
void (*en_dbg_event)(uint32_t ms, int kind, const char *what);
#define DBG_EVENT(k, s)                                                                                            \
    do {                                                                                                           \
        if (en_dbg_event)                                                                                          \
            en_dbg_event(en_now_ms, (k), (s));                                                                     \
    } while (0)
#define DBG_NOTE(m, v, r, w, s)                                                                                    \
    do {                                                                                                           \
        if (en_dbg_note)                                                                                           \
            en_dbg_note(en_now_ms, (m), (v), (r), (w), (s));                                                       \
    } while (0)
#else
#define DBG_EVENT(k, s) ((void)0)
#define DBG_NOTE(m, v, r, w, s) ((void)0)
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
static inline float noise(uint32_t *s) { return (float)(int32_t)xs(s) * (1.0f / 2147483648.0f); }
static float pf(int p) { return (float)par[p] * 0.01f; }
static inline float wrap1(float p) { return p >= 1.0f ? p - 1.0f : p; }
static inline float mtof(float m) { return 440.0f * fm_exp2f((m - 69.0f) * (1.0f / 12.0f)); }
static inline float onepole(float fc) { return 1.0f - fm_expf(-FM_TWO_PI * fc / EN_SR); }
static float smooth01(float x)
{
    x = fm_clampf(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

#define BLK 64
static float bufl[BLK], bufr[BLK], rvin[BLK], ecin[BLK], padb[2][BLK];
static float g_bells, g_horns, g_fog, g_water;   /* the mix, as gains */
static float fogf;                               /* the fog, finely */
static float play_g;                             /* the place, fading in and out with PLAY */

/* one-cycle waves: each horn soft and full, and the pad's */
#define TN 512
enum { T_REED0, T_REED1, T_DIA0, T_DIA1, T_WHI0, T_WHI1, T_PAD, NTAB };
static float TAB[NTAB][TN + 1] EN_POOL;
static const float HARM[NTAB][10] = {
    {1.0f, 0.42f, 0.22f, 0.08f, 0.03f, 0, 0, 0, 0, 0},
    {0.9f, 0.62f, 0.50f, 0.34f, 0.22f, 0.13f, 0.08f, 0.05f, 0.03f, 0.02f},
    {1.0f, 0.24f, 0.26f, 0.05f, 0.06f, 0, 0, 0, 0, 0},
    {0.9f, 0.45f, 0.52f, 0.20f, 0.28f, 0.09f, 0.12f, 0.03f, 0.04f, 0},
    {1.0f, 0.16f, 0.05f, 0, 0, 0, 0, 0, 0, 0},
    {1.0f, 0.36f, 0.18f, 0.08f, 0.03f, 0, 0, 0, 0, 0},
    {1.0f, 0.30f, 0.16f, 0.09f, 0.04f, 0.02f, 0, 0, 0, 0},
};
static inline __attribute__((always_inline)) float tab(const float *t, float ph)
{
    float x = ph * (float)TN;
    int32_t i = (int32_t)x;
    float f = x - (float)i;
    i &= TN - 1;
    return t[i] + (t[i + 1] - t[i]) * f;
}

/* ----------------------------------------------------------- the bells --- */
/* A bell: decaying partials (two-pole resonators set ringing at once), the strike note doubled a hair apart so it
 * beats slowly as cast bells do, and a soft mallet: the level rises over a few milliseconds, never a click. Fog and
 * distance take the high partials first. */
#define NMODE 7
#define NBV 9
typedef struct {
    float c[NMODE], r2[NMODE], y1[NMODE], y2[NMODE];
    float gl, gr, send, echo, at, atk, amp, dec;
    float age, life;
    uint8_t on, n, who, role, water, pc;
} bell_t;
static bell_t bv[NBV];
/* {ratio, level, seconds to -60 dB} */
static const float BELL[4][NMODE][3] = {
    {{1.0f, 1.0f, 7.0f}, {0.5f, 0.34f, 9.0f}, {1.0f, 0.34f, 6.4f}, {2.0f, 0.46f, 4.0f}, {3.0f, 0.20f, 2.4f},
     {4.12f, 0.12f, 1.3f}, {5.43f, 0.07f, 0.7f}},
    {{1.0f, 1.0f, 8.5f}, {0.5f, 0.50f, 11.0f}, {1.0f, 0.40f, 7.5f}, {2.0f, 0.26f, 4.4f}, {2.99f, 0.16f, 3.0f},
     {4.01f, 0.06f, 1.4f}, {5.2f, 0.03f, 0.7f}},
    {{1.0f, 1.0f, 6.0f}, {1.0f, 0.42f, 5.0f}, {2.0f, 0.14f, 3.0f}, {3.01f, 0.24f, 2.2f}, {5.18f, 0.09f, 1.2f},
     {0.5f, 0.12f, 5.0f}, {8.1f, 0.025f, 0.5f}},
    {{1.0f, 0.9f, 7.0f}, {1.0f, 0.36f, 6.2f}, {2.0f, 0.50f, 5.0f}, {3.01f, 0.30f, 3.4f}, {4.17f, 0.15f, 1.9f},
     {5.43f, 0.09f, 1.1f}, {0.5f, 0.18f, 8.0f}},
};

static bell_t *bell_get(void)
{
    int i;
    bell_t *b = &bv[0];
    float lo = 1e9f;
    for (i = 0; i < NBV; i++)
        if (!bv[i].on)
            return &bv[i];
    for (i = 0; i < NBV; i++) {                  /* (all ringing: the faintest) */
        float a = bv[i].amp;
        if (a < lo) {
            lo = a;
            b = &bv[i];
        }
    }
    return b;
}

/* far 0..1: how much air is between; x -1..1: where */
static void strike(int midi, float lvl, float far, float x, int role, int who)
{
    const preset_t *p = ps(style_i);
    bell_t *b = bell_get();
    float f = mtof((float)midi), ring = fm_exp2f((pf(P_RING) - 0.55f) * 2.0f), br = pf(P_BELL), sum = 0.0f, w;
    int k;
    b->on = 1;
    b->n = 0;
    b->water = 0;
    b->who = (uint8_t)who;
    b->role = (uint8_t)role;
    b->pc = (uint8_t)(midi % 12);
    far = fm_clampf(far, 0.0f, 1.0f);
    ring *= fm_exp2f((72.0f - (float)midi) * (1.0f / 26.0f));   /* (a small bell rings shorter) */
    for (k = 0; k < NMODE; k++) {
        const float *m = BELL[p->bell][k];
        float fk = f * m[0] + (k && m[0] == 1.0f ? 0.32f + 0.4f * frand() : 0.0f), t60 = m[2] * ring, a, r;
        float hi = m[0] > 1.0f ? m[0] - 1.0f : 0.0f;
        if (fk > 9500.0f)
            continue;
        a = m[1] * fm_expf(-hi * (0.38f - 0.34f * br + 0.42f * far + 0.20f * (1.0f - fm_minf(lvl * 7.0f, 1.0f))));
        if (a < 0.004f)
            continue;
        r = fm_expf(-6.9078f / (t60 * EN_SR));
        w = FM_TWO_PI * fk / EN_SR;
        b->c[b->n] = 2.0f * r * fm_cosf(w);
        b->r2[b->n] = r * r;
        b->y1[b->n] = 0.0f;
        b->y2[b->n] = -a * fm_sinf(w) / (r * r);   /* (rings as a * sin from 0) */
        sum += a;
        b->n++;
    }
    lvl *= 1.0f / (0.6f + 0.4f * sum);
    b->at = 0.0f;
    b->atk = onepole(60.0f + 260.0f * br * (1.0f - 0.6f * far));
    x *= 0.15f + 0.85f * pf(P_WIDTH);
    w = lvl * (1.0f - 0.45f * far);
    b->gl = w * (1.0f - 0.62f * x);
    b->gr = w * (1.0f + 0.62f * x);
    b->send = lvl * (0.30f + 0.65f * far);
    b->echo = lvl * (0.10f + 0.35f * far);
    b->amp = lvl;
    b->dec = fm_expf(-6.9078f * (float)BLK / (BELL[p->bell][0][2] * ring * EN_SR));
    b->age = 0.0f;
    b->life = 11.0f * ring * 1.05f;
    en_notes_played++;
    DBG_NOTE(midi, lvl, role, who, 0.0f);
}

/* a halyard's tap on its mast: two short tuned partials, soft (the WATER part) */
static void tap(float f, float lvl, float x)
{
    bell_t *b = bell_get();
    int k;
    static const float M[2][3] = {{1.0f, 1.0f, 0.22f}, {2.42f, 0.35f, 0.10f}};
    for (k = 0; k < 2; k++) {
        float r = fm_expf(-6.9078f / (M[k][2] * EN_SR)), w = FM_TWO_PI * f * M[k][0] / EN_SR;
        b->c[k] = 2.0f * r * fm_cosf(w);
        b->r2[k] = r * r;
        b->y1[k] = 0.0f;
        b->y2[k] = -M[k][1] * fm_sinf(w) / (r * r);
    }
    b->on = 1;
    b->n = 2;
    b->water = 1;
    b->role = R_KEY;
    b->who = 0;
    b->at = 0.0f;
    b->atk = onepole(420.0f);
    b->gl = lvl * (1.0f - 0.6f * x);
    b->gr = lvl * (1.0f + 0.6f * x);
    b->send = lvl * 0.8f;
    b->echo = 0.0f;
    b->amp = lvl * 0.2f;
    b->dec = 0.97f;
    b->age = 0.0f;
    b->life = 0.4f;
}

static void render_bells(uint32_t n)
{
    int i, k;
    uint32_t j;
    float bu[EN_NBUOY] = {0}, chm[2] = {0};
    for (i = 0; i < NBV; i++) {
        bell_t *b = &bv[i];
        float t[BLK], g, at, atk;
        if (!b->on)
            continue;
        b->age += (float)n / EN_SR;
        b->amp *= b->dec;
        if (b->age > b->life || !b->n) {
            b->on = 0;
            continue;
        }
        if (!b->water) {
            float a = fm_minf(b->amp * 9.0f, 1.0f) * play_g;
            if (b->role == R_BUOY && b->who < EN_NBUOY)
                bu[b->who] = fm_maxf(bu[b->who], a);
            else if (b->role == R_CHIME) {
                if (a > chm[b->who & 1])
                    en_chime_pc[b->who & 1] = b->pc;
                chm[b->who & 1] = fm_maxf(chm[b->who & 1], a);
            }
        }
        for (j = 0; j < n; j++)
            t[j] = 0.0f;
        for (k = 0; k < b->n; k++) {
            float c = b->c[k], r2 = b->r2[k], y1 = b->y1[k], y2 = b->y2[k];
            for (j = 0; j < n; j++) {
                float y = c * y1 - r2 * y2;
                y2 = y1;
                y1 = y;
                t[j] += y;
            }
            b->y1[k] = y1;
            b->y2[k] = y2;
            if (b->age > 0.2f && fm_fabsf(y1) + fm_fabsf(y2) < 4e-4f) {   /* (a partial died away: the last in its place) */
                int e = --b->n;
                b->c[k] = b->c[e];
                b->r2[k] = b->r2[e];
                b->y1[k] = b->y1[e];
                b->y2[k] = b->y2[e];
                k--;
            }
        }
        g = b->water ? g_water * play_g : g_bells;
        at = b->at;
        atk = b->atk;
        for (j = 0; j < n; j++) {
            float s;
            at += (1.0f - at) * atk;
            s = t[j] * at * g;
            bufl[j] += s * b->gl;
            bufr[j] += s * b->gr;
            rvin[j] += s * b->send;
            ecin[j] += s * b->echo;
        }
        b->at = at;
    }
    for (i = 0; i < EN_NBUOY; i++)
        en_buoy_amp[i] = bu[i];
    en_chime_amp[0] = chm[0];
    en_chime_amp[1] = chm[1];
}

/* ----------------------------------------------------------- the horns --- */
/* A horn: two readings of its wave a hair apart, soft to full as it swells, a breath of air on the note, darkened by
 * distance. It eases up to its note from a few cents under while it is still quiet, holds, and dies away. */
#define NHV 6
typedef struct {
    float ph, phb, inc, incb, t, len, rise, fall, lvl, a_prev, lp, lp2, lpk, gl, gr, send, echo, bri, airy;
    const float *t0, *t1;
    uint8_t on, who, pc, midi;
} horn_t;
static horn_t hv[NHV];
static const float HORN_X[EN_NHORN] = {-0.15f, 0.55f, -0.75f};
static const float HORN_FAR[EN_NHORN] = {0.40f, 0.18f, 0.80f};

static void blow(int who, int midi, float lvl, float len)
{
    const preset_t *p = ps(style_i);
    horn_t *h = &hv[0];
    int i, kind = who == H_LOW && p->horn != 2 ? 1 : p->horn;
    float f = mtof((float)midi), far = fm_clampf(HORN_FAR[who] + 0.25f * (fogf - 0.4f), 0.0f, 1.0f), x, bri = pf(P_HORN);
    for (i = 0; i < NHV; i++)
        if (!hv[i].on) {
            h = &hv[i];
            break;
        } else if (hv[i].t > h->t) {
            h = &hv[i];
        }
    h->on = 1;
    h->who = (uint8_t)who;
    h->pc = (uint8_t)(midi % 12);
    h->midi = (uint8_t)midi;
    h->ph = 0.0f;
    h->phb = 0.37f;
    h->inc = f / EN_SR;
    h->incb = (f + 0.22f + 0.0011f * f) / EN_SR;
    h->t = 0.0f;
    h->len = len;
    h->rise = fm_minf(who == H_LOW ? 1.3f : 0.9f, len * 0.35f);
    h->fall = who == H_LOW ? 1.8f : 1.4f;
    h->a_prev = 0.0f;
    h->lp = h->lp2 = 0.0f;
    h->lpk = onepole((850.0f + 3200.0f * bri) * (1.0f - 0.55f * far) * (1.0f - 0.35f * fogf) + f);
    h->bri = fm_clampf(0.15f + 0.95f * bri - 0.3f * far, 0.05f, 1.0f);
    h->airy = kind == 2 ? 0.10f : 0.035f;
    h->t0 = TAB[T_REED0 + 2 * kind];
    h->t1 = TAB[T_REED1 + 2 * kind];
    /* the ear's own curve: a low note needs more, a high one less */
    lvl *= fm_exp2f((57.0f - (float)midi) * (1.0f / 34.0f));
    h->lvl = lvl;
    x = HORN_X[who] * (0.15f + 0.85f * pf(P_WIDTH));
    h->gl = (1.0f - 0.55f * far) * (1.0f - 0.6f * x);
    h->gr = (1.0f - 0.55f * far) * (1.0f + 0.6f * x);
    h->send = 0.22f + 0.6f * far;
    h->echo = 0.12f + 0.32f * far;
    en_horn_pc[who] = h->pc;
    en_notes_played++;
    DBG_NOTE(midi, lvl, R_HORN, who, len);
}

static void render_horns(uint32_t n)
{
    int i;
    uint32_t j;
    float am[EN_NHORN] = {0}, dt = (float)n / EN_SR;
    for (i = 0; i < NHV; i++) {
        horn_t *h = &hv[i];
        float e, a0, a1, da, m, bend, inc, incb, airg;
        if (!h->on)
            continue;
        h->t += dt;
        if (h->t > h->len + h->fall) {
            h->on = 0;
            continue;
        }
        e = smooth01(h->t / h->rise);
        if (h->t > h->len) {
            float u = 1.0f - (h->t - h->len) / h->fall;
            e *= u * u * (3.0f - 2.0f * u);
        }
        e *= 0.88f + 0.12f * smooth01((h->t - h->rise) / (h->len * 0.5f + 0.1f));   /* (a long note still grows) */
        am[h->who] = fm_maxf(am[h->who], e * play_g);
        a0 = h->a_prev;
        a1 = h->lvl * e * g_horns;
        h->a_prev = a1;
        da = (a1 - a0) / (float)n;
        m = h->bri * e * e;
        bend = 1.0f - 0.0045f * (1.0f - smooth01(h->t / (h->rise * 0.7f)));
        inc = h->inc * bend;
        incb = h->incb * bend;
        airg = h->airy;
        for (j = 0; j < n; j++) {
            float s, d, u;
            h->ph = wrap1(h->ph + inc);
            h->phb = wrap1(h->phb + incb);
            s = tab(h->t0, h->ph);
            u = tab(h->t1, h->phb);
            s = s * (1.0f - 0.5f * m) + u * (0.35f + 0.65f * m) + noise(&nrng) * airg * (0.6f + s);
            h->lp += (s - h->lp) * h->lpk;
            h->lp2 += (h->lp - h->lp2) * h->lpk;
            d = h->lp2 * a0;
            a0 += da;
            bufl[j] += d * h->gl;
            bufr[j] += d * h->gr;
            rvin[j] += d * h->send;
            ecin[j] += d * h->echo;
        }
        h->lp = fm_flush(h->lp);
        h->lp2 = fm_flush(h->lp2);
    }
    for (i = 0; i < EN_NHORN; i++)
        en_horn_amp[i] = am[i];
}

/* ------------------------------------------------------------- the fog --- */
/* The pad: the chord's voices, a tone common to two chords held through; each a wave a side, a hair apart, breathing at
 * its own slow rate; all of it darkened as the fog thickens. With it, the air: a very soft band of noise. */
#define NPV 9
typedef struct {
    float pl, pr, il, ir, a, lvl, lfo, lfok;
    int16_t midi;
    uint8_t on, held;
} pad_t;
static pad_t pv[NPV];
static float pad_l1, pad_l2, pad_r1, pad_r2, air_1, air_2, air_3, air_4, pad_dark = 0.5f;

static void pad_note(int midi, float lvl)
{
    int i, k = -1;
    float lo = 1e9f, f = mtof((float)midi);
    for (i = 0; i < NPV; i++)
        if (pv[i].on && pv[i].midi == midi) {
            pv[i].held = 1;
            pv[i].lvl = lvl;
            return;
        }
    for (i = 0; i < NPV && k < 0; i++)
        if (!pv[i].on)
            k = i;
    if (k < 0)
        for (i = 0; i < NPV; i++)
            if (!pv[i].held && pv[i].a < lo) {
                lo = pv[i].a;
                k = i;
            }
    if (k < 0)
        return;
    pv[k].on = 1;
    pv[k].held = 1;
    pv[k].midi = (int16_t)midi;
    pv[k].a = 0.0f;
    pv[k].lvl = lvl;
    pv[k].pl = frand();
    pv[k].pr = frand();
    pv[k].il = (f - 0.16f - 0.0009f * f) / EN_SR;
    pv[k].ir = (f + 0.16f + 0.0009f * f) / EN_SR;
    pv[k].lfo = frand();
    pv[k].lfok = (0.05f + 0.05f * frand()) * (float)BLK / EN_SR;
}
static void pad_release(void)
{
    int i;
    for (i = 0; i < NPV; i++)
        pv[i].held = 0;
}

static void render_fog(uint32_t n)
{
    int i;
    uint32_t j;
    float dt = (float)n / EN_SR, k, g = g_fog * play_g, wet = 0.35f + 0.25f * fogf, inv = 1.0f / (float)n;
    float ag = g * (0.004f + 0.011f * fogf), k1, k2;
    for (j = 0; j < n; j++)
        padb[0][j] = padb[1][j] = 0.0f;
    for (i = 0; i < NPV; i++) {
        pad_t *v = &pv[i];
        float a0, a1, da, to;
        if (!v->on)
            continue;
        to = v->held ? v->lvl : 0.0f;
        v->lfo = wrap1(v->lfo + v->lfok);
        a0 = v->a;
        a1 = a0 + (to - a0) * fm_minf(dt / (v->held ? 3.2f : 2.2f), 1.0f);
        if (!v->held && a1 < 1e-5f) {
            v->on = 0;
            continue;
        }
        v->a = a1;
        k = 0.72f + 0.28f * fm_sin_turns(v->lfo);
        a0 *= k;
        da = (a1 * k - a0) * inv;
        for (j = 0; j < n; j++) {
            v->pl = wrap1(v->pl + v->il);
            v->pr = wrap1(v->pr + v->ir);
            padb[0][j] += tab(TAB[T_PAD], v->pl) * a0;
            padb[1][j] += tab(TAB[T_PAD], v->pr) * a0;
            a0 += da;
        }
    }
    pad_dark += (fogf - pad_dark) * fm_minf(dt, 1.0f);
    k = onepole(2300.0f - 1700.0f * pad_dark);
    g *= 0.92f + 0.35f * pad_dark;
    k1 = onepole(900.0f - 350.0f * fogf);
    k2 = onepole(220.0f);
    for (j = 0; j < n; j++) {
        float l, r, a = noise(&nrng), b = noise(&nrng2);
        pad_l1 += (padb[0][j] - pad_l1) * k;
        pad_l2 += (pad_l1 - pad_l2) * k;
        pad_r1 += (padb[1][j] - pad_r1) * k;
        pad_r2 += (pad_r1 - pad_r2) * k;
        air_1 += (a - air_1) * k1;
        air_2 += (air_1 - air_2) * k2;
        air_3 += (b - air_3) * k1;
        air_4 += (air_3 - air_4) * k2;
        l = pad_l2 * g + (air_1 - air_2) * ag;
        r = pad_r2 * g + (air_3 - air_4) * ag;
        bufl[j] += l;
        bufr[j] += r;
        rvin[j] += (l + r) * 0.5f * wet;
    }
    pad_l2 = fm_flush(pad_l2);
    pad_r2 = fm_flush(pad_r2);
}

/* ---- things to come: a short queue */
enum { Q_HORN, Q_CHIME, Q_TAP };
#define NPEND 32
static struct {
    float wait, lvl, len, x;
    int16_t midi;
    uint8_t type, who, used;
} pend[NPEND];
static void later(float sec, int type, int who, int midi, float lvl, float len, float x)
{
    int i;
    for (i = 0; i < NPEND; i++)
        if (!pend[i].used) {
            pend[i].used = 1;
            pend[i].wait = sec;
            pend[i].type = (uint8_t)type;
            pend[i].who = (uint8_t)who;
            pend[i].midi = (int16_t)midi;
            pend[i].lvl = lvl;
            pend[i].len = len;
            pend[i].x = x;
            return;
        }
}

/* --------------------------------------------------------- the harmony --- */
/* the horns' exchanges, in sixteenths of a chord: which horn, which voice, when, how long; when the chimes speak */
typedef struct {
    int8_t horn, voice;
    float at, len;
} call_t;
typedef struct {
    call_t c[4];
    uint8_t n;
    float chime;
} exch_t;
static const exch_t EXCH[6] = {
    /* the low horn, the headland, then the pier */
    {{{H_LOW, 0, 0.3f, 3.0f}, {H_FAR, 3, 4.2f, 2.4f}, {H_NEAR, 2, 11.6f, 2.3f}, {0, 0, 0, 0}}, 3, 7.6f},
    /* the pier's two notes; the headland gives back the second */
    {{{H_NEAR, 2, 0.2f, 1.3f}, {H_NEAR, 3, 1.7f, 2.4f}, {H_LOW, 0, 3.6f, 2.8f}, {H_FAR, 3, 11.2f, 2.4f}}, 4, 7.4f},
    /* all three, one over another: a chord */
    {{{H_LOW, 0, 0.2f, 3.6f}, {H_NEAR, 2, 1.0f, 2.9f}, {H_FAR, 3, 1.9f, 2.7f}, {H_FAR, 1, 11.5f, 2.2f}}, 4, 6.6f},
    /* the low horn alone, the headland long after */
    {{{H_LOW, 0, 0.5f, 3.2f}, {H_FAR, 3, 9.8f, 2.5f}, {0, 0, 0, 0}, {0, 0, 0, 0}}, 2, 5.4f},
    /* from the top down */
    {{{H_FAR, 3, 0.2f, 2.4f}, {H_NEAR, 2, 3.0f, 2.4f}, {H_LOW, 0, 5.8f, 3.2f}, {0, 0, 0, 0}}, 3, 10.6f},
    /* the pier's two notes falling, the low horn under */
    {{{H_NEAR, 3, 0.3f, 1.4f}, {H_NEAR, 1, 1.9f, 2.4f}, {H_LOW, 0, 4.4f, 3.2f}, {0, 0, 0, 0}}, 3, 9.2f},
};
/* the form: A, A thinner, B, A: which chord, which exchange */
static const uint8_t FORM_CH[EN_NFORM] = {0, 1, 2, 3, 0, 1, 2, 3, 4, 5, 6, 7, 0, 1, 2, 3};
static const uint8_t FORM_EX[2][EN_NFORM] = {{0, 4, 1, 3, 3, 1, 0, 4, 2, 0, 5, 3, 2, 4, 1, 3},
                                             {4, 0, 5, 3, 1, 3, 4, 0, 2, 1, 0, 4, 0, 5, 2, 3}};

static struct {
    float t, D;                                  /* seconds into this chord, its length */
    int v[4];                                    /* its voices, MIDI */
    int slack, first;                            /* slack water now; the first chord after a start */
} cl;
static float hush_t;                             /* bells held back this long (a new key coming) */
static int tonic_now(void) { return ps(style_i)->tonic + (W.key ? ps(style_i)->near : 0); }

static float beat_s(void) { return (float)ps(style_i)->beat * 0.01f * fm_exp2f((0.5f - pf(P_PACE)) * 0.8f); }
static float dur_s(void) { return (float)ps(style_i)->dur * fm_exp2f((0.5f - pf(P_PACE)) * 1.3f); }

/* a chime buoy's phrase: "7.1 12.1 16.3" from t0; thin: only its last two notes */
static void phrase(const char *s, float t0, float lvl, int who, int thin)
{
    float t = t0, bt = beat_s();
    int n = 0, k = 0, tn = tonic_now() + 12;
    const char *c;
    for (c = s; *c; c++)
        n += *c == '.';
    while (*s) {
        int v = 0, b = 0;
        while (*s >= '0' && *s <= '9')
            v = v * 10 + (*s++ - '0');
        s++;                                     /* the dot */
        while (*s >= '0' && *s <= '9')
            b = b * 10 + (*s++ - '0');
        while (*s == ' ')
            s++;
        if (!thin || k >= n - 2) {
            /* the first note leans, the last is laid down */
            later(t, Q_CHIME, who, tn + v, lvl * (k == 0 ? 1.0f : k == n - 1 ? 0.92f : 0.8f), 0.0f, 0.0f);
            t += bt * (float)b;
        }
        k++;
    }
}

static void chord_publish(void)
{
    int k, b = cl.v[0], q3 = 2;
    for (k = 1; k < 4; k++) {
        int iv = ((cl.v[k] - b) % 12 + 12) % 12;
        if (iv == 4)
            q3 = 0;
        else if (iv == 3 && q3 != 0)
            q3 = 1;
    }
    en_chord_pc = (uint8_t)(b % 12);
    en_chord_q = (uint8_t)q3;
}

static void chord_voices(int c)
{
    int k;
    for (k = 0; k < 4; k++)
        cl.v[k] = tonic_now() + ps(style_i)->ch[c][k];
    chord_publish();
}

static void pad_chord(float lv)
{
    pad_release();
    /* the bass an octave up when it is very low, the inner voices, the top a little under */
    pad_note(cl.v[0] < 43 ? cl.v[0] + 12 : cl.v[0], 0.050f * lv);
    pad_note(cl.v[1], 0.042f * lv);
    pad_note(cl.v[2], 0.038f * lv);
    pad_note(cl.v[3], 0.030f * lv);
}

/* a chord begins: its pad, its horns' exchange, its chimes. open 0: as the form has it; else how a visit opens */
static void chord_begin(int open)
{
    const preset_t *p = ps(style_i);
    int pos = W.pos % EN_NFORM, c = FORM_CH[pos], k, thin = pos >= 4 && pos < 8;
    const exch_t *x = &EXCH[FORM_EX[W.passes & 1u][pos]];
    float u, hl = 0.080f + 0.028f * fogf, off = 0.0f, pc, tch;
    int close = (c & 3) == 3;
    cl.t = 0.0f;
    cl.slack = 0;
    en_slack = 0;
    cl.D = dur_s() * (0.94f + 0.12f * frand());
    u = cl.D * (1.0f / 16.0f);
    chord_voices(c);
    en_chords++;
#ifdef EN_HOST
    if (en_dbg_chord)
        en_dbg_chord(en_now_ms, cl.v, pos, W.key, cl.D);
#endif
    pad_chord(1.0f);
    if (open) {
        static const uint8_t OPEN_EX[5][2] = {{0, 2}, {1, 5}, {4, 5}, {3, 1}, {2, 4}};
        x = &EXCH[OPEN_EX[open - 1][irand(2)]];
        off = open >= 4 ? 2.4f * u : 0.0f;       /* (the bells, or the chimes, have it to themselves first) */
        thin = 0;
    }
    for (k = 0; k < x->n; k++) {
        int h = x->c[k].horn, v = x->c[k].voice;
        float at, len, lv = hl * (h == H_LOW ? 1.05f : h == H_FAR ? 1.0f : 0.82f);
        if (k == x->n - 1 && k >= 2 && h != H_LOW && fogf < 0.30f)   /* (clear: a last answer is not needed) */
            continue;
        if (thin && h == H_NEAR)
            lv *= 0.75f;
        at = x->c[k].at * u + off;
        len = fm_minf(fm_clampf(x->c[k].len * u, 2.0f, 9.0f), cl.D - 1.2f - at);
        lv *= 0.94f + 0.12f * frand();
        if (len >= 1.8f)                         /* (over before the next chord's first call) */
            later(at, Q_HORN, h, cl.v[v], lv, len, 0.0f);
    }
    /* the chimes: often when it is clear; in thick fog the closing phrases alone, from the far one */
    pc = close ? 1.0f - 0.35f * fogf : 1.1f - 1.1f * fogf;
    tch = open == 5 ? 0.8f : x->chime * u + off;
    if (open == 5 || frand() < pc)
        phrase(p->ph[c], tch, 0.138f * (1.0f - 0.25f * fogf), (c & 1) || fogf > 0.7f, thin);
}

static void slack_begin(void)
{
    cl.t = 0.0f;
    cl.D = 26.0f + 14.0f * frand();
    cl.slack = 1;
    en_slack = 1;
    chord_voices(0);
    pad_chord(0.75f);
    DBG_EVENT(EV_SLACK, "slack water");
#ifdef EN_HOST
    if (en_dbg_chord)
        en_dbg_chord(en_now_ms, cl.v, 0, W.key, cl.D);   /* (the pad goes home; the horns are silent) */
#endif
}

static void chord_next(void)
{
    if (cl.slack) {                              /* after slack water: a near key, or home; the form again */
        if (W.key || (W.passes & 1u) || frand() < 0.5f)   /* (never home three times running) */
            W.key ^= 1u;
        W.pos = 0;
        chord_begin(0);
        return;
    }
    if (++W.pos >= EN_NFORM) {
        W.pos = 0;
        W.passes++;
        slack_begin();
        return;
    }
    chord_begin(0);
}

/* ----------------------------------------------------------- the buoys --- */
static struct {
    float ph, k, grp, grpk, x, far;              /* its rocking, its period; the swell's groups; where it lies */
    int side;
} bu[EN_NBUOY];
static const float BUOY_T[EN_NBUOY] = {13.1f, 9.7f, 16.9f, 11.3f, 19.7f, 14.9f};
static const float BUOY_X[EN_NBUOY] = {-0.20f, 0.42f, -0.70f, 0.78f, 0.08f, -0.45f};
static const float BUOY_FAR[EN_NBUOY] = {0.15f, 0.25f, 0.45f, 0.55f, 0.80f, 0.70f};
/* the fog each is lost in: the first is always heard */
static const float BUOY_FOG[EN_NBUOY] = {2.0f, 0.95f, 0.70f, 0.58f, 0.44f, 0.32f};
static float wake;

static void buoys_scatter(void)                  /* a visit finds them anywhere in their swing */
{
    int i;
    for (i = 0; i < EN_NBUOY; i++) {
        bu[i].ph = frand();
        bu[i].side = bu[i].ph > 0.25f && bu[i].ph < 0.75f;
        bu[i].grp = frand();
        bu[i].grpk = 1.0f / (75.0f + 80.0f * frand());
        bu[i].k = (0.95f + 0.1f * frand()) / BUOY_T[i];
    }
}
static int buoy_midi(int i) { return tonic_now() + 12 + ps(style_i)->buoy[i]; }

static int buoy_clash(int m)                     /* a semitone or a minor ninth with the chord, or with a horn or the pad still fading */
{
    int k;
    for (k = 0; k < 4; k++) {
        int d = m - cl.v[k];
        if (d > 0 ? d % 12 == 1 : (-d) % 12 == 1)
            return 1;
    }
    for (k = 0; k < NHV; k++) {
        int d = m - hv[k].midi;
        if (hv[k].on && (d > 0 ? d : -d) % 12 == 1)
            return 1;
    }
    for (k = 0; k < NPV; k++) {
        int d = m - pv[k].midi;
        if (pv[k].on && pv[k].a > 0.12f * pv[k].lvl && (d > 0 ? d : -d) % 12 == 1)
            return 1;
    }
    return 0;
}

static void buoys(float dt)
{
    int i;
    float sw = pf(P_SWELL), rate = fm_exp2f((sw - 0.5f) * 0.9f) * (1.0f + 0.35f * wake);
    if (hush_t > 0.0f)
        hush_t -= dt;
    for (i = 0; i < EN_NBUOY; i++) {
        float a = 0.5f + 0.5f * fm_sin_turns(bu[i].grp), on, amp;
        int m = buoy_midi(i), side;
        bu[i].grp = wrap1(bu[i].grp + bu[i].grpk * dt);
        bu[i].ph = wrap1(bu[i].ph + bu[i].k * rate * dt);
        amp = fm_clampf(0.25f + 0.55f * a + 0.35f * (sw - 0.5f) + 0.4f * wake, 0.08f, 1.0f);
        en_buoy_ang[i] = amp * fm_sin_turns(bu[i].ph);
        on = fm_clampf((BUOY_FOG[i] - fogf) * 8.0f + 0.5f, 0.0f, 1.0f);
        en_buoy_on[i] = on;
        en_buoy_pc[i] = (uint8_t)(m % 12);
        side = bu[i].ph > 0.25f && bu[i].ph < 0.75f;
        if (side == bu[i].side)
            continue;
        bu[i].side = side;
        /* leaning right: the stroke, unless the swell has gone quiet; leaning back: a softer one in a good swell */
        if (on < 0.5f || hush_t > 0.0f || amp < (side ? 0.36f : 0.80f) || (cl.slack && i > 1) || buoy_clash(m))
            continue;
        strike(m, 0.155f * (side ? 1.0f : 0.5f) * (0.45f + 0.55f * amp) * (1.0f - 0.28f * BUOY_FAR[i]) *
                      (0.94f + 0.12f * frand()),
               BUOY_FAR[i] * 0.75f + 0.45f * fogf, BUOY_X[i], R_BUOY, i);
    }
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
    w->rng = en_hash(0x464F4748u, (uint32_t)style);
    w->fog = w->fog_to = (uint16_t)(p->v[P_FOG] * 10);
    w->wx_left = 6;
}
int en_world_valid(const en_world_t *w, int style)
{
    return w->magic == EN_WORLD_MAGIC && w->style == style && w->fog <= 1000 && w->fog_to <= 1000 &&
           w->pos < EN_NFORM && w->key < 2 && w->side < 2;
}

static int32_t sec_left;
static int sec_n;
static float fog_fast;                           /* seconds the fog still moves quickly (EDIT) */

/* a minute of weather: the fog turns now and then, thicker and clearer by turns, round the knob, as far as Weather
 * lets it */
static void world_minute(void)
{
    float wx = pf(P_WEATHER), c = pf(P_FOG), d;
    W.minutes++;
    if (W.wx_left)
        W.wx_left--;
    if (W.wx_left)
        return;
    W.side ^= 1u;
    d = (0.10f + 0.42f * wfrand(&W)) * wx * 1.25f;
    c = fm_clampf(W.side ? c + d : c - d, 0.02f, 0.98f);
    W.fog_to = (uint16_t)(c * 1000.0f);
    W.wx_left = (uint16_t)(8 + (int)(wfrand(&W) * 13.0f));
    DBG_EVENT(W.side ? EV_THICK : EV_CLEAR, W.side ? "the fog thickens" : "the fog thins");
}
static void world_second(void)
{
    float to = (float)W.fog_to * 0.001f;
    fogf += (to - fogf) * (fog_fast > 0.0f ? 1.0f / 14.0f : 1.0f / 210.0f);
    if (fog_fast > 0.0f)
        fog_fast -= 1.0f;
    W.fog = (uint16_t)(fm_clampf(fogf, 0.0f, 1.0f) * 1000.0f);
    en_fog = fogf;
    en_fog_going = to > fogf + 0.05f ? 1 : to < fogf - 0.05f ? 0 : 2;
    if (++sec_n >= 60) {
        sec_n = 0;
        world_minute();
    }
}
static void fog_turn(int thick)
{
    W.side = (uint8_t)thick;
    W.fog_to = thick ? 860 : 120;
    W.wx_left = 14;
    fog_fast = 70.0f;
    DBG_EVENT(thick ? EV_THICK : EV_CLEAR, thick ? "the fog rolls in" : "the fog lifts");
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

/* ---- the water: a wash that is always there, laps on the pilings, a halyard, gulls, a boat */
#define NLAP 4
static struct {
    float t, len, y1, y2, f0, f1, r, lvl, x, glug, gph;
    int on;
} lap[NLAP];
static float lap_wait = 1.0f, lap_group = 0.0f, hal_wait = 12.0f, gull_wait = 40.0f, boat_wait = 120.0f;
static int lap_left;
static struct {
    float t, T, ph, ph2, put, f, fto, lp;
    int on, dir;
} bt;
static struct {
    float ph, inc, dinc, env, envk, amp, pan, lp1, lp2, gap, next;
    int left;
} gl;

static void lap_new(float big)
{
    int i, w = ps(style_i)->water;
    for (i = 0; i < NLAP; i++)
        if (!lap[i].on) {
            float s = 0.4f + 0.6f * frand();
            lap[i].on = 1;
            lap[i].t = 0.0f;
            lap[i].len = (w == 0 ? 0.75f : 0.45f) * (0.7f + 0.7f * frand());
            lap[i].y1 = lap[i].y2 = 0.0f;
            lap[i].f0 = (w == 0 ? 330.0f : 430.0f) * (0.75f + 0.6f * frand());
            lap[i].f1 = lap[i].f0 * (frand() < 0.5f ? 1.55f : 0.7f);
            lap[i].r = w == 0 ? 0.955f : 0.972f;
            lap[i].lvl = s * big;
            lap[i].x = frand() * 1.4f - 0.7f;
            lap[i].glug = w && frand() < 0.45f ? 0.10f + 0.10f * frand() : 0.0f;
            lap[i].gph = 0.0f;
            return;
        }
}
static void boat_go(void)
{
    if (bt.on)
        return;
    bt.on = 1;
    bt.t = 0.0f;
    bt.T = 75.0f + 30.0f * frand();
    bt.dir = frand() < 0.5f ? 1 : -1;
    bt.f = bt.fto = 0.0f;
    en_boat_dir = (int8_t)bt.dir;
    W.boats++;
    DBG_EVENT(EV_BOAT, "a boat goes by");
}
static void gull_cry(void)
{
    float f = 1050.0f + 450.0f * frand();
    gl.inc = f * 1.22f / EN_SR;
    gl.dinc = -(f * 0.42f / EN_SR) / (0.30f * EN_SR);
    gl.env = 1.0f;
    gl.envk = fm_expf(-1.0f / (0.11f * EN_SR));
}
static void shore(float dt)
{
    float pass = pf(P_PASSING), sw = pf(P_SWELL);
    int i;
    lap_wait -= dt;
    if (lap_wait <= 0.0f) {                      /* laps come a few at a time, then the water draws breath */
        if (lap_left <= 0) {
            lap_left = 2 + irand(4);
            lap_group = 0.45f + 0.55f * frand();
        }
        lap_new(lap_group * (0.6f + 0.6f * sw + 0.6f * wake));
        lap_left--;
        lap_wait = lap_left > 0 ? 0.35f + 0.55f * frand() : (1.8f + 3.6f * frand()) * (1.35f - 0.7f * sw - 0.4f * wake);
    }
    hal_wait -= dt;
    if (hal_wait <= 0.0f) {                      /* a halyard: a handful of taps, easing off */
        int n = 3 + irand(4), m = tonic_now() + 36 + (irand(2) ? 7 : 2);
        float t = 0.0f, x = 0.35f + 0.5f * frand(), gap = 0.55f + 0.35f * frand(), lv = 0.020f + 0.014f * frand();
        for (i = 0; i < n; i++) {
            later(t, Q_TAP, 0, m, lv * (i & 1 ? 0.6f : 1.0f) * (1.0f - 0.12f * (float)i), 0.0f, x);
            t += gap * (i & 1 ? 1.12f : 0.88f);
            gap *= 1.07f;
        }
        hal_wait = (ps(style_i)->water == 2 ? 14.0f : 45.0f) * (0.7f + 1.2f * frand()) * (1.5f - sw);
    }
    if (gl.left > 0) {
        gl.next -= dt;
        if (gl.next <= 0.0f) {
            gull_cry();
            gl.left--;
            gl.next = gl.gap * (0.9f + 0.25f * frand());
        }
    } else if (pass > 0.0f && fogf < 0.55f) {    /* gulls when it clears */
        gull_wait -= dt * (1.2f - 2.0f * fogf);
        if (gull_wait <= 0.0f) {
            gl.left = 2 + irand(4);
            gl.gap = 0.34f + 0.18f * frand();
            gl.next = 0.0f;
            gl.amp = 0.5f + 0.5f * frand();
            gl.pan = frand() * 2.0f - 1.0f;
            en_gull_x = gl.pan;
            en_gull_ms = en_now_ms ? en_now_ms : 1u;
            gull_wait = (35.0f + 90.0f * frand()) / (0.3f + 1.4f * pass);
            DBG_EVENT(EV_GULL, "gulls");
        }
    }
    if (!bt.on && pass > 0.0f) {
        boat_wait -= dt;
        if (boat_wait <= 0.0f) {
            boat_go();
            boat_wait = (240.0f + 480.0f * frand()) / (0.3f + 1.4f * pass);
        }
    }
    if (bt.on) {                                 /* its engine hums the chord's root, easing to the next one's */
        float to = mtof((float)(cl.v[0] < 40 ? cl.v[0] + 12 : cl.v[0]));
        if (bt.f <= 0.0f)
            bt.f = to;
        bt.f += (to - bt.f) * fm_minf(dt * 1.6f, 1.0f);
        bt.t += dt;
        if (bt.t >= bt.T)
            bt.on = 0;
        en_boat = bt.on ? bt.t / bt.T : -1.0f;
    } else {
        en_boat = -1.0f;
    }
    /* the wake reaches the buoys as the boat passes and dies over half a minute after it */
    {
        float to = bt.on && bt.t > 0.45f * bt.T && bt.t < 0.8f * bt.T ? 1.0f : 0.0f;
        wake += (to - wake) * dt / (to > wake ? 5.0f : 16.0f);
        en_wake = wake;
    }
}

static struct {
    float l1, l2, r1, r2, h1, h2, h3, h4, sw, sw2;
} wt;
static void render_water(uint32_t n)
{
    int i;
    uint32_t j;
    float g = g_water * play_g, near = 1.0f - 0.35f * fogf, sw = pf(P_SWELL), k, kh, kl, la = 0.0f, a, hi;
    if (g < 1e-6f) {
        en_lap = 0.0f;
        return;
    }
    wt.sw = wrap1(wt.sw + (float)n / EN_SR / 9.3f);
    wt.sw2 = wrap1(wt.sw2 + (float)n / EN_SR / 14.1f);
    a = 0.62f + 0.22f * fm_sin_turns(wt.sw) + 0.16f * fm_sin_turns(wt.sw2);   /* the wash, rising and falling */
    k = onepole(260.0f + 260.0f * sw + 160.0f * a);
    kh = onepole(2400.0f - 1300.0f * fogf);
    kl = onepole(700.0f);
    hi = g * 0.060f * (0.3f + 0.7f * a) * near * (0.5f + 0.5f * sw);
    a *= g * 0.60f * (0.5f + 0.7f * sw);
    for (j = 0; j < n; j++) {
        float x = noise(&nrng), y = noise(&nrng2);
        wt.l1 += (x - wt.l1) * k;
        wt.l2 += (wt.l1 - wt.l2) * k;
        wt.r1 += (y - wt.r1) * k;
        wt.r2 += (wt.r1 - wt.r2) * k;
        wt.h1 += (y - wt.h1) * kh;
        wt.h2 += (wt.h1 - wt.h2) * kl;
        wt.h3 += (x - wt.h3) * kh;
        wt.h4 += (wt.h3 - wt.h4) * kl;
        bufl[j] += wt.l2 * a + (wt.h1 - wt.h2) * hi;
        bufr[j] += wt.r2 * a + (wt.h3 - wt.h4) * hi;
    }
    for (i = 0; i < NLAP; i++) {                 /* a lap: a swell of noise through a hollow, its note sliding */
        float u, e, c, r2, rg, y1, y2, l, r, gg, f, gf, gv;
        if (!lap[i].on)
            continue;
        u = lap[i].t / lap[i].len;
        lap[i].t += (float)n / EN_SR;
        if (u >= 1.0f) {
            lap[i].on = 0;
            continue;
        }
        e = u < 0.3f ? smooth01(u / 0.3f) : 1.0f - smooth01((u - 0.3f) / 0.7f);
        la = fm_maxf(la, e * lap[i].lvl);
        f = lap[i].f0 + (lap[i].f1 - lap[i].f0) * u;
        c = 2.0f * lap[i].r * fm_cosf(FM_TWO_PI * f / EN_SR);
        r2 = lap[i].r * lap[i].r;
        rg = fm_sinf(FM_TWO_PI * f / EN_SR) * fm_sqrtf(2.0f * (1.0f - r2)) * 0.40f;
        y1 = lap[i].y1;
        y2 = lap[i].y2;
        gg = g * e * lap[i].lvl * 0.28f * near;
        l = gg * (1.0f - 0.6f * lap[i].x);
        r = gg * (1.0f + 0.6f * lap[i].x);
        gf = f * 0.9f / EN_SR;
        gv = lap[i].glug * e;
        for (j = 0; j < n; j++) {
            float y = c * y1 - r2 * y2 + rg * noise(&nrng2), s;
            y2 = y1;
            y1 = y;
            s = y;
            if (lap[i].glug > 0.0f) {
                lap[i].gph = wrap1(lap[i].gph + gf);
                s += gv * tab(TAB[T_WHI0], lap[i].gph);
            }
            bufl[j] += s * l;
            bufr[j] += s * r;
            rvin[j] += s * gg * 0.25f;
        }
        lap[i].y1 = fm_flush(y1);
        lap[i].y2 = fm_flush(y2);
    }
    en_lap = fm_minf(la, 1.0f);
    if (bt.on && bt.f > 0.0f) {                  /* the boat: a round low hum with the engine's slow beat in it */
        float u = bt.t / bt.T, e = smooth01(u / 0.4f) * smooth01((1.0f - u) / 0.4f), x = (float)bt.dir * (2.0f * u - 1.0f);
        float ge = g * 0.16f * e, inc = bt.f / EN_SR, kk = onepole(420.0f - 180.0f * fogf), m0, m1;
        x *= 0.2f + 0.8f * pf(P_WIDTH);
        m0 = 0.72f + 0.28f * fm_sin_turns(bt.put);
        bt.put = wrap1(bt.put + 4.4f * (float)n / EN_SR);
        m1 = (0.72f + 0.28f * fm_sin_turns(bt.put) - m0) / (float)n;
        for (j = 0; j < n; j++) {
            float s;
            bt.ph = wrap1(bt.ph + inc);
            bt.ph2 = wrap1(bt.ph2 + inc * 1.0035f);
            s = (tab(TAB[T_DIA0], bt.ph) + 0.6f * tab(TAB[T_REED0], bt.ph2)) * m0;
            m0 += m1;
            bt.lp += (s - bt.lp) * kk;
            bufl[j] += bt.lp * ge * (1.0f - 0.6f * x);
            bufr[j] += bt.lp * ge * (1.0f + 0.6f * x);
            rvin[j] += bt.lp * ge * 0.3f;
        }
    }
    if (gl.env > 1e-4f) {                        /* gulls, far off, mostly heard in the air */
        float gg = g * 0.050f * gl.amp * (1.0f - 0.6f * fogf), ka = onepole(2300.0f);
        for (j = 0; j < n; j++) {
            float x, s, e = gl.env;
            gl.ph = wrap1(gl.ph + gl.inc);
            gl.inc = fm_maxf(gl.inc + gl.dinc, 300.0f / EN_SR);
            x = gl.ph + gl.ph;
            x = x >= 1.0f ? x - 1.0f : x;
            s = (tab(TAB[T_WHI0], gl.ph) + 0.5f * tab(TAB[T_WHI0], x)) * (1.0f - e) * e * 4.0f * gg;
            gl.env *= gl.envk;
            gl.lp1 += (s - gl.lp1) * ka;
            gl.lp2 += (gl.lp1 - gl.lp2) * ka;
            bufl[j] += gl.lp2 * (0.3f - 0.2f * gl.pan);
            bufr[j] += gl.lp2 * (0.3f + 0.2f * gl.pan);
            rvin[j] += gl.lp2 * 1.1f;
        }
    }
}

/* -------------------------------------------------------------- spaces --- */
/* the harbour's echo: the far shore gives back horns and bells, once a side and fainter again (half rate, dark) */
#define EC_N 19000
static float ec_buf[EC_N] EN_POOL;
static int ec_p;
static float ec_acc, ec_lp, ec_l0, ec_l1, ec_r0, ec_r1;
static int ec_half;
/* the open air: four long delay lines, a Householder mix, damped; three diffusers before */
#define RV0 2411
#define RV1 3163
#define RV2 3877
#define RV3 4691
#define AP0 307
#define AP1 461
#define AP2 659
static float rv_buf[RV0 + RV1 + RV2 + RV3 + AP0 + AP1 + AP2] EN_POOL;
static float *rv_d[4], *ap_d[3];
static const int RV_N[4] = {RV0, RV1, RV2, RV3}, AP_N[3] = {AP0, AP1, AP2};
static int rv_p[4], ap_p[3];
static float rv_lp[4], rv_g[4];
static float rv_t60 = -1.0f;

static void render_space(uint32_t n)
{
    uint32_t j;
    float room = pf(P_ROOM), damp = 0.30f + 0.32f * fogf, wet = 0.24f + 0.55f * room + 0.16f * fogf;
    float eg = 0.30f + 0.5f * room, t60 = 1.6f + 4.6f * room;
    int i;
    if (t60 != rv_t60) {
        rv_t60 = t60;
        for (i = 0; i < 4; i++)
            rv_g[i] = fm_exp2f(-9.966f * (float)RV_N[i] / (EN_SR * t60));
    }
    for (j = 0; j < n; j++) {
        float in, x[4], sum, yl, yr, el, er;
        ec_acc += ecin[j];
        if (ec_half) {
            int a = ec_p - 13900, b = ec_p - 18700;
            a = a < 0 ? a + EC_N : a;
            b = b < 0 ? b + EC_N : b;
            ec_l0 = ec_l1;
            ec_r0 = ec_r1;
            ec_l1 = ec_buf[a];
            ec_r1 = ec_buf[b];
            ec_lp += (ec_acc * 0.5f + 0.26f * ec_r1 - ec_lp) * 0.22f;
            ec_buf[ec_p] = fm_flush(ec_lp);
            if (++ec_p >= EC_N)
                ec_p = 0;
            ec_acc = 0.0f;
            el = ec_l0;
            er = ec_r0;
        } else {
            el = 0.5f * (ec_l0 + ec_l1);
            er = 0.5f * (ec_r0 + ec_r1);
        }
        ec_half ^= 1;
        in = rvin[j] + 0.35f * (el + er) * eg;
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
        bufl[j] += yl * wet + el * eg;
        bufr[j] += yr * wet + er * eg;
    }
    for (i = 0; i < 4; i++)
        rv_lp[i] = fm_flush(rv_lp[i]);
}

static float hp_l, hp_r, lev, vu_acc_l, vu_acc_r;
static uint32_t vu_n;
static void render_bus(int32_t *out, uint32_t n, float gain)
{
    uint32_t j;
    float hp_a = onepole(30.0f), lv_rel = fm_expf(-1.0f / (0.6f * EN_SR)), lv_att = 1.0f - fm_expf(-1.0f / (0.003f * EN_SR));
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
        out[2 * j] = (int32_t)(fm_tanhf(l) * 7400000.0f);   /* tanh: never past -1.1 dBFS */
        out[2 * j + 1] = (int32_t)(fm_tanhf(r) * 7400000.0f);
    }
}

/* -------------------------------------------------------------- render --- */
static void quiet(void)
{
    int i;
    for (i = 0; i < NBV; i++)
        bv[i].on = 0;
    for (i = 0; i < NHV; i++)
        hv[i].on = 0;
    for (i = 0; i < NPV; i++)
        pv[i].on = 0;
    for (i = 0; i < NPEND; i++)
        pend[i].used = 0;
    for (i = 0; i < NLAP; i++)
        lap[i].on = 0;
    gl.left = 0;
    gl.env = 0.0f;
    bt.on = 0;
    wake = 0.0f;
}

/* how it opens: 1 the low horn, 2 the pier's two notes, 3 the headland, 4 the bells alone first, 5 a chime phrase */
static int opening = 1;
static void start_here(void)                     /* the chord at the form's place, from its beginning */
{
    int i;
    for (i = 0; i < NPEND; i++)
        pend[i].used = 0;
    if (opening == 4 && fogf > 0.6f)             /* (thick fog has too few bells to open with: a chime phrase) */
        opening = 5;
    chord_begin(opening);
    if (opening != 4) {                          /* one bell of the ones in hearing, a few seconds in */
        int a = irand(2);
        bu[a].side = 0;
        bu[a].grp = 0.2f;
        bu[a].ph = fogf < BUOY_FOG[a] - 0.1f ? 0.20f - 0.12f * frand() : 0.05f;
        bu[1 - a].side = 1;
        bu[1 - a].ph = 0.30f + 0.15f * frand();
    } else {                          /* two of the buoys lean over in the first seconds */
        int a = irand(3), b = (a + 1 + irand(2)) % 3, k;
        for (i = 0; i < 3; i++) {
            bu[i].side = 0;
            bu[i].grp = 0.2f;
        }
        k = 3 - a - b;
        bu[0].ph = 0.0f;
        bu[a].ph = a == 0 || fogf < BUOY_FOG[a] - 0.1f ? 0.21f : 0.05f;
        bu[b].ph = 0.12f - 0.08f * frand();
        bu[k].ph = k == 0 ? 0.17f : 0.02f;
    }
    if (opening == 3)
        gull_wait = 9.0f + 10.0f * frand();
}
static void world_take(void)                     /* after a new world: its derived state */
{
    fogf = (float)W.fog * 0.001f;
    en_fog = fogf;
    fog_fast = 0.0f;
    hush_t = 0.0f;
    quiet();
    buoys_scatter();
    lap_wait = 0.4f;
    hal_wait = 8.0f + 20.0f * frand();
    gull_wait = 15.0f + 40.0f * frand();
    boat_wait = 70.0f + 200.0f * frand();
    opening = 1 + irand(5);
    if (en_playing)
        start_here();
    else
        chord_voices(FORM_CH[W.pos % EN_NFORM]);
    world_publish();
}

/* a power-on: the fog a little either way, home or the near key, a place in the form, a way in */
static void visit(uint32_t seed)
{
    static const uint8_t AT[8] = {0, 8, 2, 10, 1, 9, 3, 11};
    int f;
    rng = en_hash(seed, 1u);
    W.rng = en_hash(seed, 2u);
    W.pos = AT[irand(8)];
    W.passes += (uint32_t)irand(2);
    W.key = (uint8_t)irand(2);
    f = (int)W.fog + (int)((frand() - 0.5f) * 280.0f * (0.3f + pf(P_WEATHER)));
    W.fog = (uint16_t)(f < 20 ? 20 : f > 980 ? 980 : f);
    W.wx_left = (uint16_t)(3 + irand(8));
    world_take();
}

static void play_on(int on)
{
    if (on && !en_playing) {
        en_playing = 1;
        start_here();
    } else if (!on && en_playing) {              /* resting: no more calls; what sounds, dies away */
        int i;
        en_playing = 0;
        for (i = 0; i < NPEND; i++)
            pend[i].used = 0;
        for (i = 0; i < NHV; i++)
            if (hv[i].on && hv[i].t < hv[i].len)
                hv[i].len = fm_maxf(hv[i].t, hv[i].rise);
        pad_release();
        opening = 1 + irand(5);
    }
}

static void ff(int minutes)
{
    int m, s, i;
    float acc = 0.0f;
    for (i = 0; i < NPEND; i++)
        pend[i].used = 0;
    for (m = 0; m < minutes; m++) {
        for (s = 0; s < 60; s++)
            world_second();
        for (acc += 60.0f; acc >= dur_s(); acc -= dur_s())
            if (++W.pos >= EN_NFORM) {
                W.pos = 0;
                W.passes++;
                W.key ^= 1u;
            }
    }
    pad_release();
    if (en_playing)
        chord_begin(0);
    world_publish();
}

/* a key: the bell nearest it, of the ones that fit every chord */
static void key(int note, int vel)
{
    const preset_t *p = ps(style_i);
    int d, best = -1, tn = tonic_now();
    if (!vel || par[P_TOUCH] == 0)
        return;
    note = note < 50 ? note + 12 : note;
    for (d = 0; d < 6 && best < 0; d++) {
        int s, k, a;
        for (s = -1; s <= 1 && best < 0; s += 2) {
            int m = note + s * d, rel = ((m - tn) % 12 + 12) % 12, in = 0, rub = 0;
            for (k = 0; k < 7; k++) {
                a = p->deg[k];
                in |= a == rel;
                rub |= (a + 1) % 12 == rel;
            }
            if (in && !rub && !buoy_clash(m))
                best = m;
        }
    }
    if (best >= 0)
        strike(best, (0.04f + 0.13f * pf(P_TOUCH)) * (0.4f + 0.6f * (float)vel / 127.0f), 0.12f + 0.3f * fogf,
               fm_clampf((float)(best - 72) / 20.0f, -0.8f, 0.8f), R_KEY, 0);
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
                b = b < p->lo ? p->lo : b > p->hi ? p->hi : b;
                if (a == P_FOG && b != par[a]) { /* the knob: the fog moves with it, soon */
                    int t = (int)W.fog_to + (b - par[a]) * 10;
                    W.fog_to = (uint16_t)(t < 20 ? 20 : t > 980 ? 980 : t);
                    if (en_playing)
                        fog_fast = 40.0f;
                }
                par[a] = (int16_t)b;
            }
            break;
        case C_STYLE: {
            int k;
            style_i = a % EN_NSTYLES;
            en_style_i = (uint8_t)style_i;
            for (k = 0; k < P_NSTYLE; k++)       /* (its recipe, until its own settings come) */
                par[k] = ps(style_i)->v[k];
            en_world_fresh(style_i, &W);
            world_take();
            break;
        }
        case C_WORLD: {
            const en_world_t *w = world_in;
            if (w && en_world_valid(w, style_i)) {
                W = *w;
                world_take();
            }
            break;
        }
        case C_VISIT: visit(visit_in); break;
        case C_PLAY: play_on(a); break;
        case C_FOG:
            if (!en_playing)
                play_on(1);
            fog_turn(W.fog_to < 500);
            break;
        case C_FF: ff(b); break;
        case C_EVENT:
            if (a == EV_THICK || a == EV_CLEAR)
                fog_turn(a == EV_THICK);
            else if (a == EV_BOAT)
                boat_go();
            else if (a == EV_GULL)
                gull_wait = 0.0f;
            else if (a == EV_SLACK && !cl.slack) {   /* the pass is over at the next chord */
                W.pos = EN_NFORM - 1;
                cl.t = cl.D;
            }
            break;
        case C_NOTE: key(a & 127, b); break;
        case C_PANIC: quiet(); break;
        }
    }
}

void en_init(void)
{
    int i, k, h;
    float *p = rv_buf;
    for (k = 0; k < NTAB; k++) {
        float pk = 0.0f;
        for (i = 0; i <= TN; i++) {
            float s = 0.0f;
            for (h = 0; h < 10; h++)
                if (HARM[k][h] > 0.0f)
                    s += HARM[k][h] * fm_sinf(FM_TWO_PI * (float)((i * (h + 1)) % TN) / (float)TN);
            TAB[k][i] = s;
            pk = fm_maxf(pk, fm_fabsf(s));
        }
        for (i = 0; i <= TN; i++)
            TAB[k][i] /= pk;
    }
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
    for (i = 0; i < EC_N; i++)
        ec_buf[i] = 0.0f;
    ec_p = ec_half = 0;
    ec_acc = ec_lp = ec_l0 = ec_l1 = ec_r0 = ec_r1 = 0.0f;
    rv_t60 = -1.0f;
    rng = 0x9E3779B9u;
    quiet();
    q_r = q_w;
    style_i = 0;
    en_style_i = 0;
    en_playing = 0;
    play_g = 0.0f;
    en_notes_played = 0;
    en_chords = 0;
    en_gull_ms = 0;
    sec_left = (int32_t)EN_SR;
    sec_n = 0;
    en_world_fresh(0, &W);
    world_take();
}

static void clock_ms(uint32_t k)
{
    ms_rem += k * 1000u;
    en_now_ms += ms_rem / 44100u;
    ms_rem %= 44100u;
}

static void pending(float dt)
{
    int i;
    for (i = 0; i < NPEND; i++)
        if (pend[i].used) {
            pend[i].wait -= dt;
            if (pend[i].wait > 0.0f)
                continue;
            pend[i].used = 0;
            switch (pend[i].type) {
            case Q_HORN: blow(pend[i].who, pend[i].midi, pend[i].lvl, pend[i].len); break;
            case Q_CHIME:
                strike(pend[i].midi, pend[i].lvl * (0.95f + 0.1f * frand()), (pend[i].who ? 0.55f : 0.10f) + 0.4f * fogf,
                       pend[i].who ? -0.6f : 0.3f, R_CHIME, pend[i].who);
                break;
            case Q_TAP: tap(mtof((float)pend[i].midi), pend[i].lvl, pend[i].x); break;
            }
        }
}

void en_render(int32_t *out, uint32_t n, uint32_t gain_q12)
{
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 2.0f;
    static uint32_t pub;
    drain();
    g_bells = en_mix_gain(par[P_MBELLS]);
    g_horns = en_mix_gain(par[P_MHORNS]);
    g_fog = en_mix_gain(par[P_MFOG]);
    g_water = en_mix_gain(par[P_MWATER]);
    while (n) {
        uint32_t k = n > BLK ? BLK : n, j;
        float dt = (float)k / EN_SR;
        int i, v = 0, busy = 0;
        play_g += ((en_playing ? 1.0f : 0.0f) - play_g) * fm_minf(dt / (en_playing ? 1.2f : 2.5f), 1.0f);
        if (en_playing) {
            sec_left -= (int32_t)k;
            while (sec_left <= 0) {
                sec_left += (int32_t)EN_SR;
                world_second();
            }
            cl.t += dt;
            if (cl.slack && cl.t > cl.D - 7.0f && hush_t <= 0.0f) {   /* a new key may come: all rings away first */
                hush_t = 8.0f;
                pad_release();
            }
            if (cl.t >= cl.D)
                chord_next();
            buoys(dt);
            shore(dt);
            pending(dt);
        }
        clock_ms(k);
        for (j = 0; j < k; j++)
            bufl[j] = bufr[j] = rvin[j] = ecin[j] = 0.0f;
        render_bells(k);
        render_horns(k);
        render_fog(k);
        render_water(k);
        render_space(k);
        render_bus(out, k, gain);
        for (i = 0; i < NBV; i++) {
            v += bv[i].on;
            busy |= bv[i].on && bv[i].age < 1.5f;
        }
        for (i = 0; i < NHV; i++) {
            v += hv[i].on;
            busy |= hv[i].on;
        }
        en_voices = (uint8_t)v;
        if (!busy)
            en_hush_ms = en_now_ms;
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
