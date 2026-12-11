/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * BEEHIVE: ashtonwallen, 2026 */
/* The instrument (hive.h). One compilation unit, -O2. The command queue, the room and the render's shape are AMB-1's
 * (by way of FELT PIANO, CAVE and GLASS HARP). */
#include "hive.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Colony", 0, 100, 50}, {"Pace", 0, 100, 50},  {"Foragers", 0, 100, 50}, {"Buzz", 0, 100, 45},
    {"Room", 0, 100, 55},   {"Glide", 0, 100, 50}, {"Tone", 0, 100, 50},     {"Width", 0, 100, 70},
    {"Day", 0, 100, 50},    {"Events", 0, 100, 50}, {"Touch", 0, 100, 70},
    {"Hum", 0, 100, EN_MIX0}, {"Flight", 0, 100, EN_MIX0}, {"Dance", 0, 100, EN_MIX0}, {"Garden", 0, 100, 50},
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
/* Day: a hive day lasts 24 hours at 0 (the real day's pace), 96 minutes at 50, 20 minutes at 100 */
float en_day_minutes(int v)
{
    v = v < 0 ? 0 : v > 100 ? 100 : v;
    if (v <= 50)
        return 1440.0f * fm_exp2f(-3.9069f * (float)v * 0.02f);
    return 96.0f * fm_exp2f(-2.2630f * (float)(v - 50) * 0.02f);
}
void en_param_text(int i, int v, char *buf)
{
    if (i == P_DAY) {                            /* the day's length */
        uint32_t m = (uint32_t)(en_day_minutes(v) + 0.5f);
        if (m >= 600u)
            put_s(put_u(buf, (m + 30u) / 60u), "h");
        else if (m >= 120u) {
            uint32_t t = (m * 10u + 30u) / 60u;
            buf = put_u(buf, t / 10u);
            *buf++ = '.';
            put_s(put_u(buf, t % 10u), "h");
        } else
            put_s(put_u(buf, m), "m");
    } else if (i == P_EVENTS && v == 0) {
        put_s(buf, "None");
    } else if (i == P_TOUCH && v == 0) {
        put_s(buf, "Off");
    } else if (i >= P_MHUM && i <= P_MGARDEN) {  /* the mix: in dB */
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

/* -------------------------------------------------------------- hives --- */
/* Flowers: the species a hive's garden grows (and, after them, the kinds a key plants) */
static const char *const SPECIES[EN_NSPECIES + EN_NPLANTK] = {
    "Crocus", "Blackthorn", "Willow", "Dandelion", "Apple", "Hawthorn", "Clover", "Lime", "Bramble", "Lavender",
    "Borage", "Phacelia", "Thyme", "Heather", "Ivy", "Sunflower", "Rosemary", "Poppy", "Fireweed", "Aster",
    "Snowdrop", "Sainfoin",
    "Cosmos", "Foxglove", "Salvia", "Marigold", "Catmint", "Allium",
};
const char *en_species_name(int k) { return SPECIES[(k % (EN_NSPECIES + EN_NPLANTK) + EN_NSPECIES + EN_NPLANTK) %
                                                     (EN_NSPECIES + EN_NPLANTK)]; }

/* A hive: its own knobs; its key; a ring of five chords, each voiced by hand for the hum (six notes, MIDI, in the
 * order they join as the hive grows busy: the bass, its fifth, the third, then the colours) with the set of pitch
 * classes the foragers and the dancers may use over it (no note of it a semitone over any of the hum's, none a
 * semitone from another: tests/host/hive_test.c checks); the flower that brings each chord, when it blooms (its peak
 * and half width, in 256ths of the year); where its year and day begin; its colony and weather. */
#define PM(a, b, c, d, e) (uint16_t)(1u << (a) | 1u << (b) | 1u << (c) | 1u << (d) | 1u << (e))
typedef struct {
    const char *name;
    uint8_t v[6];
    uint16_t mel;
} chord_t;
typedef struct {
    const char *name;
    int8_t k[P_NSTYLE];
    uint8_t key;
    const char *mode;
    uint8_t bpm;
    chord_t ch[EN_NCH];
    uint8_t fl[EN_NCH][3];                       /* species, peak, half width */
    uint8_t season0, hour0;                      /* where its year begins (256ths), the hour its day does */
    uint8_t pop0;                                /* the colony at first, % */
    uint8_t climate, wind;                       /* how rainy, how breezy, % */
    uint8_t sky;
} hive_t;

static const hive_t HIVES[EN_NSTYLES] = {
    /*                Col Pac For Buz Roo Gli Ton Wid Day Evt */
    {"Straw Skep", {55, 50, 55, 45, 55, 50, 50, 70, 50, 50}, 5, "Ionian", 72,
     {{"Fadd9", {41, 48, 57, 67, 60, 69}, PM(5, 7, 9, 0, 2)},
      {"Bbmaj9", {46, 53, 62, 57, 60, 65}, PM(5, 7, 9, 0, 2)},
      {"Dm9", {38, 45, 53, 64, 60, 69}, PM(0, 2, 4, 7, 9)},
      {"Gm9", {43, 50, 58, 65, 69, 62}, PM(5, 7, 9, 0, 2)},
      {"C9sus", {36, 43, 53, 62, 58, 67}, PM(5, 7, 9, 0, 2)}},
     {{3, 56, 56}, {4, 52, 22}, {0, 14, 24}, {14, 205, 32}, {6, 125, 45}}, 40, 8, 60, 40, 30, 0},
    {"Lime Walk", {70, 62, 75, 50, 50, 40, 62, 75, 50, 45}, 2, "Lydian", 84,
     {{"Dadd9", {38, 45, 54, 64, 57, 66}, PM(2, 4, 6, 9, 11)},
      {"E/D", {38, 52, 56, 59, 64, 66}, PM(1, 4, 6, 8, 11)},
      {"Bm11", {47, 54, 62, 57, 64, 69}, PM(11, 2, 4, 6, 9)},
      {"Gmaj9", {43, 50, 59, 66, 61, 69}, PM(9, 11, 1, 4, 6)},
      {"A9sus", {45, 52, 62, 59, 67, 64}, PM(9, 11, 2, 4, 6)}},
     {{7, 140, 28}, {8, 150, 40}, {6, 122, 45}, {15, 175, 30}, {3, 50, 50}}, 140, 9, 85, 25, 20, 1},
    {"Ling Heather", {50, 40, 50, 40, 70, 65, 45, 90, 50, 50}, 9, "Dorian", 64,
     {{"Am9", {45, 52, 60, 55, 64, 71}, PM(9, 11, 2, 4, 7)},
      {"Dadd9", {38, 45, 54, 64, 57, 69}, PM(2, 4, 6, 9, 11)},
      {"G6/9", {43, 50, 59, 64, 57, 67}, PM(7, 9, 11, 2, 4)},
      {"Em11", {40, 47, 55, 62, 57, 66}, PM(4, 6, 9, 11, 2)},
      {"Cmaj7", {48, 55, 64, 59, 62, 67}, PM(4, 7, 9, 11, 2)}},
     {{13, 175, 32}, {12, 140, 35}, {8, 150, 30}, {2, 20, 30}, {18, 165, 25}}, 172, 10, 70, 55, 75, 2},
    {"Bee Bole", {45, 38, 45, 55, 35, 55, 40, 55, 50, 45}, 4, "Aeolian", 60,
     {{"Em9", {40, 47, 55, 62, 66, 71}, PM(4, 6, 9, 11, 2)},
      {"Cmaj7", {36, 43, 52, 59, 62, 67}, PM(4, 7, 9, 11, 2)},
      {"Am7", {45, 52, 60, 55, 64, 69}, PM(9, 11, 2, 4, 7)},
      {"D6/9", {38, 45, 54, 64, 59, 69}, PM(2, 4, 6, 9, 11)},
      {"Bm7", {47, 54, 62, 57, 64, 66}, PM(11, 2, 4, 6, 9)}},
     {{5, 86, 30}, {4, 55, 25}, {8, 150, 35}, {14, 210, 30}, {3, 45, 40}}, 88, 8, 55, 50, 25, 3},
    {"Phacelia", {80, 65, 85, 50, 50, 35, 60, 80, 50, 50}, 7, "Mixolydian", 88,
     {{"Gadd9", {43, 50, 59, 57, 62, 67}, PM(7, 9, 11, 2, 4)},
      {"F/G", {43, 50, 57, 60, 65, 69}, PM(7, 9, 0, 2, 5)},
      {"Cadd9", {36, 43, 52, 62, 55, 64}, PM(0, 2, 4, 7, 9)},
      {"Am7", {45, 52, 60, 55, 64, 69}, PM(9, 0, 2, 4, 7)},
      {"Dm7", {38, 45, 53, 60, 57, 64}, PM(0, 2, 4, 7, 9)}},
     {{11, 135, 30}, {10, 130, 40}, {17, 125, 25}, {9, 155, 30}, {6, 115, 50}}, 134, 10, 90, 20, 25, 4},
    {"Ivy Flow", {50, 30, 40, 40, 65, 70, 40, 70, 50, 45}, 0, "Dorian", 56,
     {{"Cm9", {36, 43, 51, 58, 62, 67}, PM(0, 2, 5, 7, 10)},
      {"F6/9", {41, 48, 57, 62, 55, 65}, PM(0, 2, 5, 7, 9)},
      {"Bb6/9", {46, 53, 62, 60, 67, 65}, PM(10, 0, 2, 5, 7)},
      {"Ebmaj9", {39, 46, 55, 62, 58, 65}, PM(10, 0, 2, 5, 7)},
      {"Gm7", {43, 50, 58, 65, 62, 69}, PM(0, 2, 5, 7, 9)}},
     {{14, 208, 30}, {19, 195, 25}, {18, 175, 25}, {16, 238, 32}, {20, 248, 20}}, 204, 12, 65, 45, 40, 5},
    {"Cut Comb", {85, 45, 25, 70, 25, 50, 45, 50, 50, 40}, 3, "Ionian", 66,
     {{"Ebadd9", {39, 46, 55, 65, 58, 67}, PM(3, 5, 7, 10, 0)},
      {"Abmaj9", {44, 51, 60, 55, 58, 63}, PM(10, 0, 3, 5, 7)},
      {"Cm9", {36, 43, 51, 58, 62, 67}, PM(0, 2, 5, 7, 10)},
      {"Fm9", {41, 48, 56, 63, 67, 60}, PM(0, 3, 5, 7, 10)},
      {"Bb9sus", {46, 53, 63, 60, 56, 65}, PM(10, 0, 3, 5, 7)}},
     {{6, 125, 60}, {7, 140, 25}, {8, 150, 30}, {5, 85, 25}, {3, 45, 40}}, 120, 9, 85, 35, 10, 6},
    {"Blackthorn Week", {35, 40, 35, 35, 60, 60, 55, 70, 50, 60}, 10, "Aeolian", 68,
     {{"Bbm9", {46, 53, 61, 56, 65, 72}, PM(10, 0, 3, 5, 8)},
      {"Gbmaj7", {42, 49, 58, 53, 61, 65}, PM(1, 3, 5, 8, 10)},
      {"Ebm9", {39, 46, 54, 61, 65, 70}, PM(1, 3, 5, 8, 10)},
      {"Db6/9", {37, 44, 53, 58, 63, 65}, PM(1, 3, 5, 8, 10)},
      {"Fm7", {41, 48, 56, 63, 60, 70}, PM(0, 3, 5, 8, 10)}},
     {{1, 18, 18}, {0, 10, 18}, {2, 26, 20}, {3, 48, 35}, {20, 250, 16}}, 14, 10, 35, 45, 50, 7},
    {"Play Flight", {55, 58, 90, 40, 55, 80, 60, 85, 50, 40}, 9, "Ionian", 78,
     {{"Aadd9", {45, 52, 61, 59, 64, 69}, PM(9, 11, 1, 4, 6)},
      {"Dmaj9", {38, 45, 54, 61, 64, 69}, PM(9, 11, 1, 4, 6)},
      {"F#m11", {42, 49, 57, 64, 59, 66}, PM(9, 11, 1, 4, 6)},
      {"E9sus", {40, 47, 57, 62, 66, 64}, PM(9, 11, 1, 4, 6)},
      {"Bm11", {47, 54, 62, 57, 64, 71}, PM(9, 11, 1, 4, 6)}},
     {{21, 110, 35}, {10, 125, 35}, {6, 130, 45}, {9, 140, 30}, {3, 55, 50}}, 112, 14, 75, 15, 20, 8},
    {"Clover Ley", {60, 48, 60, 45, 60, 55, 50, 75, 50, 50}, 8, "Ionian", 70,
     {{"Ab6/9", {44, 51, 60, 58, 65, 63}, PM(8, 10, 0, 3, 5)},
      {"Dbmaj9", {37, 44, 53, 60, 63, 68}, PM(8, 10, 0, 3, 5)},
      {"Fm9", {41, 48, 56, 63, 67, 60}, PM(0, 3, 5, 7, 10)},
      {"Bbm11", {46, 53, 61, 56, 63, 65}, PM(8, 10, 0, 3, 5)},
      {"Eb9sus", {39, 46, 56, 61, 65, 63}, PM(8, 10, 0, 3, 5)}},
     {{6, 125, 50}, {21, 105, 30}, {17, 130, 25}, {10, 145, 30}, {5, 85, 25}}, 124, 9, 75, 35, 35, 9},
    {"Thyme Bank", {45, 52, 55, 55, 40, 50, 65, 70, 50, 45}, 6, "Aeolian", 76,
     {{"F#m9", {42, 49, 57, 64, 68, 61}, PM(11, 1, 4, 6, 8)},
      {"Dmaj9", {38, 45, 54, 61, 64, 69}, PM(9, 11, 1, 4, 6)},
      {"E6/9", {40, 47, 56, 61, 66, 64}, PM(11, 1, 4, 6, 8)},
      {"Bm11", {47, 54, 62, 57, 64, 69}, PM(9, 11, 1, 4, 6)},
      {"C#m7", {37, 44, 52, 59, 61, 66}, PM(11, 1, 4, 6, 8)}},
     {{12, 146, 40}, {16, 40, 40}, {9, 155, 30}, {10, 140, 30}, {15, 175, 30}}, 150, 11, 70, 8, 45, 10},
    {"Queen Cup", {75, 55, 60, 50, 60, 50, 55, 75, 50, 75}, 4, "Lydian", 74,
     {{"Emaj9", {40, 47, 56, 63, 66, 59}, PM(11, 1, 3, 6, 8)},
      {"F#/E", {40, 54, 58, 61, 66, 68}, PM(1, 3, 6, 8, 10)},
      {"C#m9", {37, 44, 52, 59, 63, 68}, PM(11, 1, 3, 6, 8)},
      {"G#m7", {44, 51, 59, 66, 63, 70}, PM(1, 3, 6, 8, 10)},
      {"B9sus", {47, 54, 64, 61, 66, 68}, PM(11, 1, 4, 6, 8)}},
     {{5, 88, 30}, {4, 60, 25}, {21, 105, 30}, {3, 55, 45}, {6, 125, 40}}, 96, 10, 96, 30, 25, 11},
};
static const hive_t *hv(int i) { return &HIVES[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return hv(i)->name; }
const char *en_style_mode(int i) { return hv(i)->mode; }
int en_style_key(int i) { return hv(i)->key; }
int en_style_sky(int i) { return hv(i)->sky; }
void en_style_recipe(int i, int16_t *par)
{
    int k;
    for (k = 0; k < P_NSTYLE; k++)
        par[k] = hv(i)->k[k];
}
const char *en_chord_name(int s, int c) { return hv(s)->ch[(c % EN_NCH + EN_NCH) % EN_NCH].name; }
const uint8_t *en_chord_voices(int s, int c) { return hv(s)->ch[(c % EN_NCH + EN_NCH) % EN_NCH].v; }
uint16_t en_chord_mel(int s, int c) { return hv(s)->ch[(c % EN_NCH + EN_NCH) % EN_NCH].mel; }
int en_flower_kind(int s, int c) { return hv(s)->fl[(c % EN_NCH + EN_NCH) % EN_NCH][0]; }
float en_flower_bloom(int s, int c, float season)
{
    const uint8_t *f = hv(s)->fl[(c % EN_NCH + EN_NCH) % EN_NCH];
    float d = season * 256.0f - (float)f[1], x;
    while (d > 128.0f)
        d -= 256.0f;
    while (d < -128.0f)
        d += 256.0f;
    x = 1.0f - fm_fabsf(d) / (float)f[2];
    return x <= 0.0f ? 0.0f : x * x * (3.0f - 2.0f * x);
}
const char *en_season_name(float s)
{
    static const char *const N[8] = {"early spring", "spring", "late spring", "early summer", "midsummer",
                                     "late summer", "autumn", "winter"};
    int i = (int)(s * 8.0f);
    return N[i < 0 ? 0 : i > 7 ? 7 : i];
}
int en_tod_minutes(uint32_t hsec) { return (int)(hsec % EN_DAY_S / 60u); }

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
enum { C_SET, C_STYLE, C_WORLD, C_PLAY, C_NEXT, C_FF, C_EVENT, C_NOTE, C_PANIC };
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
void en_next(void) { post(C_NEXT, 0, 0); }
void en_ff(int minutes) { post(C_FF, 0, minutes); }
void en_event(int kind) { post(C_EVENT, kind, 0); }
void en_note(int note, int vel) { post(C_NOTE, note, vel); }
void en_panic(void) { post(C_PANIC, 0, 0); }

/* -------------------------------------------------------------- state --- */
volatile uint8_t en_playing, en_style_i, en_mode, en_chord, en_voices;
volatile float en_light, en_tod, en_season, en_busy, en_forage, en_rain, en_cold, en_swarm, en_waggle;
volatile float en_vu_l, en_vu_r;
volatile float en_hum[EN_NHUM];
volatile uint8_t en_hum_note[EN_NHUM];
volatile en_fly_t en_fly[EN_NFLY];
volatile uint8_t en_dance_on, en_dance_flower, en_dance_side, en_dance_rep, en_dance_note;
volatile uint32_t en_dance_ms;
volatile uint32_t en_now_ms, en_last_note_ms, en_notes_played, en_flights;
#ifdef EN_HOST
void (*en_dbg_note)(uint32_t ms, int note, float vel, int role);
void (*en_dbg_chord)(uint32_t ms, int chord, const uint8_t *hum, int nhum);
void (*en_dbg_event)(uint32_t ms, int kind, const char *what);
#define DBG_EVENT(k, s)                                                                                           \
    do {                                                                                                           \
        if (en_dbg_event)                                                                                          \
            en_dbg_event(en_now_ms, (k), (s));                                                                     \
    } while (0)
#define DBG_NOTE(n, v, r)                                                                                          \
    do {                                                                                                           \
        if (en_dbg_note)                                                                                           \
            en_dbg_note(en_now_ms, (n), (v), (r));                                                                 \
    } while (0)
#else
#define DBG_EVENT(k, s) ((void)0)
#define DBG_NOTE(n, v, r) ((void)0)
#endif

static int16_t par[P_NPARAMS];
static int style_i;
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
static inline float mtof(float m) { return 440.0f * fm_exp2f((m - 69.0f) * (1.0f / 12.0f)); }
static inline float tau(float sec) { return fm_expf(-1.0f / (sec * EN_SR)); }
static inline float onepole(float fc) { return 1.0f - fm_expf(-FM_TWO_PI * fc / EN_SR); }
static float smooth01(float x) { x = fm_clampf(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }

#define BLK 64
static float bufl[BLK], bufr[BLK], rvin[BLK];
static float g_hum, g_fly, g_dance, g_garden;    /* the mix, as gains */

/* ------------------------------------------------------------ the notes --- */
static int cur_ch;                               /* the chord now */
static const chord_t *chd(int c) { return &hv(style_i)->ch[(c % EN_NCH + EN_NCH) % EN_NCH]; }
static uint16_t hum_mask(int c)                  /* the hum's pitch classes */
{
    int i;
    uint16_t m = 0;
    for (i = 0; i < 6; i++)
        m |= (uint16_t)(1u << (chd(c)->v[i] % 12));
    return m;
}
static uint16_t stable_mask(int c)               /* the melody's notes that are the chord's own */
{
    uint16_t m = chd(c)->mel & hum_mask(c);
    return m ? m : chd(c)->mel;
}
static int in_mask(uint16_t m, int note) { return m >> (((note % 12) + 12) % 12) & 1u; }
/* the n-th note of mask m from note (n > 0 up, n < 0 down; n == 0: note itself if in m, else the next up) */
static int step_in(uint16_t m, int note, int n)
{
    int k = 0;
    if (!m)
        return note;
    if (n >= 0) {
        while (!in_mask(m, note))
            note++;
        while (k < n) {
            note++;
            if (in_mask(m, note))
                k++;
        }
    } else {
        while (!in_mask(m, note))
            note--;
        while (k < -n) {
            note--;
            if (in_mask(m, note))
                k++;
        }
    }
    return note;
}
static int near_in(uint16_t m, int note)         /* the nearest note of m (up first on a tie) */
{
    int d;
    if (!m)
        return note;
    for (d = 0; d < 12; d++) {
        if (in_mask(m, note + d))
            return note + d;
        if (in_mask(m, note - d))
            return note - d;
    }
    return note;
}

/* ---------------------------------------------------------- the hum --- */
/* a voice: two band-limited saws a few cents apart through a soft low-pass (the buzz, tuned), the wings' flutter on
 * its level, a slow breath. Its note glides to the next chord's (a step or less), or breathes out and in at a leap */
typedef struct {
    float t1, t2, s1, s2;                        /* the saws' phases, the filter's state */
    float note, tgt, pend;                       /* MIDI now, where it glides, where it goes after a breath out */
    float gk;                                    /* the glide's pace a block */
    float amp, m, am;                            /* the level now; the breath (0..1); the flutter, last block */
    float fl, flk, br, brk;                      /* flutter and breath phases, their steps a block */
    float gl, gr;
    int32_t delay;                               /* samples before it moves */
    uint8_t dip;
} hum_t;
static hum_t hm[EN_NHUM];
static int hum_n = 2;                            /* voices sounding */
static float hum_env = 1.0f, hum_env_to = 1.0f, hum_env_k = 0.001f;   /* the whole hum (a swarm takes it away) */
static float hum_lift;                           /* a swarm's brightening, 0..1 */
static float busy_s;                             /* how busy, smoothed: the hum's size */
static float pop_f, honey_f;                     /* the colony, its stores, finely */

static void hum_pan(int i)
{
    static const float P[EN_NHUM] = {0.0f, -0.35f, 0.4f, -0.7f, 0.65f, -0.15f};
    float p = P[i] * (0.2f + 0.8f * pf(P_WIDTH));
    hm[i].gl = 0.75f * (1.0f - 0.8f * p);
    hm[i].gr = 0.75f * (1.0f + 0.8f * p);
}
static void hum_set(int c, int now)              /* the hum to chord c: now (a jump) or as voices do */
{
    int i;
    const chord_t *h = chd(c);
    float gl = 1.4f + 4.5f * pf(P_GLIDE);        /* a glide's time constant, s */
    for (i = 0; i < EN_NHUM; i++) {
        hum_t *v = &hm[i];
        float n = (float)h->v[i], d = n - v->tgt;
        hum_pan(i);
        en_hum_note[i] = h->v[i];
        if (now) {
            v->note = v->tgt = v->pend = n;
            v->dip = 0;
            v->m = 1.0f;
            v->delay = 0;
            continue;
        }
        if (d == 0.0f && !v->dip)
            continue;
        v->delay = (int32_t)((0.15f + 0.55f * (float)i + 0.4f * frand()) * EN_SR);
        v->gk = 1.0f - fm_expf(-(float)BLK / (gl * EN_SR));
        if (fm_fabsf(n - v->note) <= 2.5f) {     /* a step: it glides */
            v->tgt = n;
            v->dip = 0;
        } else {                                 /* a leap: it breathes out, and in on the new note */
            v->pend = n;
            v->dip = 1;
        }
    }
}
static void hum_rise(int semis)                  /* the whole hum glides (a swarm lifting) */
{
    int i;
    for (i = 0; i < EN_NHUM; i++) {
        hm[i].tgt = hm[i].note + (float)semis;
        hm[i].dip = 0;
        hm[i].delay = (int32_t)((0.3f * (float)i) * EN_SR);
        hm[i].gk = 1.0f - fm_expf(-(float)BLK / (6.0f * EN_SR));
    }
}

static void render_hum(uint32_t n)
{
    int i, voices = 0;
    uint32_t j;
    float buzz = pf(P_BUZZ), busy = busy_s, gg = g_hum;
    float bright = fm_clampf(0.15f + 0.85f * busy + 0.6f * hum_lift, 0.0f, 1.4f);
    float det = (0.0012f + 0.0035f * buzz) * (0.6f + 0.6f * busy);   /* the twin, a few cents */
    float flt = (0.025f + 0.085f * buzz) * (0.4f + 0.6f * busy);
    float kq = 1.45f - 0.6f * buzz;              /* the filter's damping (lower: a reedier buzz) */
    float lvl0 = 0.085f * (0.45f + 0.55f * busy) * hum_env;
    float din = (float)n / (1.6f * EN_SR), dout = (float)n / (1.1f * EN_SR), send = 0.18f + 0.22f * pf(P_ROOM);
    hum_env += (hum_env_to - hum_env) * hum_env_k;
    for (i = 0; i < EN_NHUM; i++) {
        hum_t *v = &hm[i];
        float f, dt1, dt2, idt1, idt2, fc, g, a1, a2, a3, t1, t2, s1, s2, a0, aa, da, am, tg, gl, gr, kk;
        int twin = i < 3;
        /* its note: waits its turn, then glides, or breathes out and in */
        if (v->delay > 0)
            v->delay -= (int32_t)n;
        else if (v->dip) {
            v->m -= dout;
            if (v->m <= 0.0f) {
                v->m = 0.0f;
                v->note = v->tgt = v->pend;
                v->dip = 0;
            }
        } else {
            v->note += (v->tgt - v->note) * v->gk;
            if (v->m < 1.0f)
                v->m = fm_minf(v->m + din, 1.0f);
        }
        tg = i < hum_n ? lvl0 * (i == 0 ? 1.15f : i == 1 ? 0.95f : 0.8f) : 0.0f;
        tg *= v->m * v->m * (3.0f - 2.0f * v->m);
        tg *= (v->note > 64.0f ? fm_exp2f((64.0f - v->note) / 24.0f) : 1.0f);   /* (the high voices a little under) */
        a0 = v->amp;
        v->amp += (tg - v->amp) * fm_minf((float)n / ((tg > v->amp ? 0.5f : 0.8f) * EN_SR), 1.0f);
        en_hum[i] = fm_minf(v->amp * 9.0f, 1.0f);
        if (v->amp < 1e-5f && a0 < 1e-5f)
            continue;
        voices++;
        v->fl = wrap1(v->fl + v->flk);
        v->br = wrap1(v->br + v->brk);
        am = (1.0f + flt * sn(v->fl)) * (1.0f + 0.16f * sn(v->br));
        aa = a0 * (v->am > 0.0f ? v->am : am) * gg;
        v->am = am;
        da = (v->amp * am * gg - aa) / (float)n;
        if (gg < 1e-6f)
            continue;
        f = mtof(v->note);
        dt1 = f * (1.0f + det) * (1.0f / EN_SR);
        dt2 = f * (1.0f - det) * (1.0f / EN_SR);
        idt1 = 1.0f / dt1;
        idt2 = 1.0f / dt2;
        fc = f * (1.5f + 4.2f * bright + 1.5f * buzz) * (i == 0 ? 0.6f : 1.0f);
        fc = fm_minf(fc, 4200.0f);
        g = fm_tanf(FM_PI * fc / EN_SR);
        kk = kq;
        a1 = 1.0f / (1.0f + g * (g + kk));
        a2 = g * a1;
        a3 = g * a2;
        t1 = v->t1, t2 = v->t2, s1 = v->s1, s2 = v->s2, gl = v->gl, gr = v->gr;
        for (j = 0; j < n; j++) {
            float x, y1, y2, v1, v2, v3;
            t1 += dt1;
            t1 = t1 >= 1.0f ? t1 - 1.0f : t1;
            t2 += dt2;
            t2 = t2 >= 1.0f ? t2 - 1.0f : t2;
            y1 = t1 + t1 - 1.0f;                 /* the saws, their steps smoothed (polyBLEP) */
            if (t1 < dt1) {
                float u = t1 * idt1;
                y1 -= u + u - u * u - 1.0f;
            } else if (t1 > 1.0f - dt1) {
                float u = (t1 - 1.0f) * idt1;
                y1 -= u * u + u + u + 1.0f;
            }
            y2 = y1;
            if (twin) {                          /* (the low three: a twin a few cents off, beating) */
                y2 = t2 + t2 - 1.0f;
                if (t2 < dt2) {
                    float u = t2 * idt2;
                    y2 -= u + u - u * u - 1.0f;
                } else if (t2 > 1.0f - dt2) {
                    float u = (t2 - 1.0f) * idt2;
                    y2 -= u * u + u + u + 1.0f;
                }
            }
            x = (y1 + y2) * aa;
            v3 = x - s2;                         /* the filter (a state-variable low-pass, trapezoidal) */
            v1 = a1 * s1 + a2 * v3;
            v2 = s2 + a2 * s1 + a3 * v3;
            s1 = v1 + v1 - s1;
            s2 = v2 + v2 - s2;
            bufl[j] += v2 * gl;
            bufr[j] += v2 * gr;
            rvin[j] += v2 * send;
            aa += da;
        }
        v->t1 = t1, v->t2 = t2, v->s1 = fm_flush(s1), v->s2 = fm_flush(s2);
    }
    en_voices = (uint8_t)voices;
}

/* ------------------------------------------------------- the flights --- */
/* a forager: a soft tone (a sine, a little of its octave) gliding from one note of the set to another as it leaves
 * or lands, a flutter of wings on its pitch, panned from the hive (left) to the flowers (right) or back. A queen's
 * piping: the same voice, reedier, short toots */
typedef struct {
    float ph, note, n0, n1, gpos, gstep;
    float amp, lvl, atk, rel;
    float h2, h3, vph, vk, vd;
    float pan, pan0, pan1;
    float age, life;                             /* s since it began, its whole flight (s): where it is */
    int32_t hold;
    uint8_t on, dir, flower, stage;              /* stage: 0 gliding in, 1 holding, 2 going */
} fly_t;
static fly_t fv[EN_NFLY];

static fly_t *fly_get(void)
{
    int i;
    fly_t *v = &fv[0];
    float lo = 1e9f;
    for (i = 0; i < EN_NFLY; i++)
        if (!fv[i].on)
            return &fv[i];
    for (i = 0; i < EN_NFLY; i++) {
        float s = fv[i].amp + (fv[i].stage == 2 ? 0.0f : 1.0f);
        if (s < lo) {
            lo = s;
            v = &fv[i];
        }
    }
    return v;
}
/* a flight: from note n0 gliding to n1 over glide s, held hold s, then away over rel s. dir 0 out, 1 home, 2 a
 * queen piping */
static void fly(int n0, int n1, float glide, float hold, float lvl, int dir, int flower)
{
    fly_t *v = fly_get();
    float w = 0.2f + 0.8f * pf(P_WIDTH);
    v->ph = frand();
    v->note = v->n0 = (float)n0;
    v->n1 = (float)n1;
    v->gpos = 0.0f;
    v->gstep = (float)BLK / (fm_maxf(glide, 0.03f) * EN_SR);
    v->amp = 0.0f;
    v->lvl = lvl;
    v->dir = (uint8_t)dir;
    v->flower = (uint8_t)flower;
    if (dir == 2) {                              /* a toot: quick in, quick out, reedy */
        v->atk = (float)BLK / (0.025f * EN_SR);
        v->rel = (float)BLK / (0.06f * EN_SR);
        v->h2 = 0.32f + 0.2f * pf(P_TONE);
        v->h3 = 0.16f + 0.12f * pf(P_TONE);
        v->vd = 0.0f;
        v->pan0 = v->pan1 = (frand() * 1.2f - 0.6f) * w;
    } else {
        v->atk = (float)BLK / ((0.12f + 0.3f * glide) * EN_SR);
        v->rel = (float)BLK / ((1.0f + 1.2f * pf(P_GLIDE)) * EN_SR);
        v->h2 = 0.08f + 0.22f * pf(P_TONE);
        v->h3 = 0.0f;
        v->vd = 0.05f + 0.06f * frand();         /* the wings' flutter on its pitch, semitones */
        v->pan0 = (dir ? 0.75f : -0.55f) * w;
        v->pan1 = (dir ? -0.55f : 0.75f) * w;
    }
    v->vk = (4.5f + 2.5f * frand()) * (float)BLK / EN_SR;
    v->vph = frand();
    v->age = 0.0f;
    v->life = fm_maxf(glide, (float)BLK / (v->atk * EN_SR)) + hold + (float)BLK / (v->rel * EN_SR);
    v->pan = v->pan0;
    v->hold = (int32_t)(hold * EN_SR);
    v->stage = 0;
    v->on = 1;
    en_flights++;
    en_notes_played++;
    en_last_note_ms = en_now_ms;
    DBG_NOTE(n1, lvl, dir == 2 ? R_PIPE : dir ? R_HOME : R_FLY);
}
static void fly_retarget(void)                   /* the chord moved: those in the air glide to its nearest notes */
{
    int i;
    uint16_t m = chd(cur_ch)->mel;
    for (i = 0; i < EN_NFLY; i++) {
        fly_t *v = &fv[i];
        int to;
        if (!v->on || v->dir == 2)
            continue;
        to = near_in(m, (int)(v->n1 + 0.5f));
        if ((float)to == v->n1)
            continue;
        v->n0 = v->note;
        v->n1 = (float)to;
        v->gpos = 0.0f;
        v->gstep = (float)BLK / (1.2f * EN_SR);
    }
}

static void render_fly(uint32_t n)
{
    int i, k = 0;
    uint32_t j;
    float g = g_fly, room = 0.3f + 0.35f * pf(P_ROOM);
    for (i = 0; i < EN_NFLY; i++) {
        fly_t *v = &fv[i];
        volatile en_fly_t *e = &en_fly[i];
        float a0, a1, da, inc, s, ph, h2, h3, gl, gr, p, x;
        if (!v->on) {
            e->on = 0;
            continue;
        }
        k++;
        if (v->gpos < 1.0f) {                    /* the glide: an S from n0 to n1 */
            v->gpos = fm_minf(v->gpos + v->gstep, 1.0f);
            x = v->gpos;
            v->note = v->n0 + (v->n1 - v->n0) * x * x * (3.0f - 2.0f * x);
        }
        a0 = v->amp;
        if (v->stage == 0) {
            v->amp = fm_minf(v->amp + v->atk * v->lvl, v->lvl);
            if (v->amp >= v->lvl && v->gpos >= 1.0f)
                v->stage = 1;
        } else if (v->stage == 1) {
            v->hold -= (int32_t)n;
            if (v->hold <= 0)
                v->stage = 2;
        } else {
            v->amp -= v->rel * v->lvl;
            if (v->amp <= 0.0f) {
                v->amp = 0.0f;
                v->on = 0;
                e->on = 0;
                continue;
            }
        }
        a1 = v->amp;
        v->vph = wrap1(v->vph + v->vk);
        inc = mtof(v->note + v->vd * sn(v->vph)) * (1.0f / EN_SR);
        v->age += (float)n / EN_SR;
        p = fm_minf(v->age / v->life, 1.0f);     /* where it is along its way (the screen, the pan) */
        s = v->pan0 + (v->pan1 - v->pan0) * p;
        v->pan += (s - v->pan) * 0.05f;
        gl = (1.0f - 0.8f * v->pan) * g;
        gr = (1.0f + 0.8f * v->pan) * g;
        e->on = 1;
        e->dir = v->dir;
        e->flower = v->flower;
        e->note = (uint8_t)(v->note + 0.5f);
        e->lvl = fm_minf(v->amp / fm_maxf(v->lvl, 1e-4f), 1.0f);
        e->prog = p;
        e->glide = v->gpos < 1.0f;
        if (g < 1e-6f)
            continue;
        da = (a1 - a0) / (float)n;
        ph = v->ph, h2 = v->h2, h3 = v->h3;
        if (h3 > 0.0f)
            for (j = 0; j < n; j++) {
                float y;
                ph = wrap1(ph + inc);
                y = (sn(ph) + h2 * sn(wrap1(ph + ph >= 1.0f ? ph + ph - 1.0f : ph + ph)) +
                     h3 * sn(ph * 3.0f - (float)(int)(ph * 3.0f))) * a0;
                bufl[j] += y * gl;
                bufr[j] += y * gr;
                rvin[j] += y * g * room;
                a0 += da;
            }
        else
            for (j = 0; j < n; j++) {
                float y, p2;
                ph = wrap1(ph + inc);
                p2 = ph + ph;
                p2 = p2 >= 1.0f ? p2 - 1.0f : p2;
                y = (sn(ph) + h2 * sn(p2)) * a0;
                bufl[j] += y * gl;
                bufr[j] += y * gr;
                rvin[j] += y * g * room;
                a0 += da;
            }
        v->ph = ph;
    }
    en_voices = (uint8_t)(en_voices + k);
}

/* -------------------------------------------------------- the dance --- */
/* a dancer's note: a soft mallet on a tuned bar (four partials ringing down: two-pole resonators), with the
 * waggle's tremolo (13 a second, as the dancer's body shakes) on the notes of the run */
#define ND 6
#define NM 4
typedef struct {
    float y1[NM], y2[NM], c[NM], r2[NM];
    float lvl, rb, damp;
    float tph, tk, td, tdt;                      /* the tremolo: phase, step, depth now, depth to */
    float gl, gr;
    uint8_t on, nm;
} dv_t;
static dv_t dv[ND];
static const float DM_RATIO[NM] = {1.0f, 2.0f, 3.98f, 9.2f};
static const float DM_AMP[NM] = {1.0f, 0.10f, 0.26f, 0.05f};
static const float DM_DEC[NM] = {1.0f, 0.55f, 0.32f, 0.12f};

static dv_t *dv_get(void)
{
    int i;
    dv_t *v = &dv[0];
    float lo = 1e9f;
    for (i = 0; i < ND; i++)
        if (!dv[i].on)
            return &dv[i];
    for (i = 0; i < ND; i++)
        if (dv[i].lvl < lo) {
            lo = dv[i].lvl;
            v = &dv[i];
        }
    return v;
}
static void strike(int note, float vel, float t60, int waggle, float pan)
{
    dv_t *v = dv_get();
    float f = mtof((float)note), tone = pf(P_TONE), a, bright;
    int m;
    vel = fm_clampf(vel, 0.02f, 1.0f);
    a = 0.31f * fm_powf(vel, 1.2f) * (note > 79 ? fm_exp2f((79.0f - (float)note) / 18.0f) : 1.0f);
    bright = (0.45f + 1.1f * tone) * (0.6f + 0.5f * vel);
    v->nm = 0;
    for (m = 0; m < NM; m++) {
        float fn = f * DM_RATIO[m], amp = a * DM_AMP[m] * (m > 1 ? bright : 1.0f), t = t60 * DM_DEC[m], r, w, s;
        if (fn > 11000.0f)
            break;
        r = fm_expf(-6.9078f / (t * EN_SR));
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
    v->damp = 1.0f;
    v->tph = 0.25f;
    v->tk = 13.0f * (float)BLK / EN_SR;
    v->td = 0.0f;
    v->tdt = waggle ? 0.62f : 0.0f;
    pan *= 0.2f + 0.8f * pf(P_WIDTH);
    v->gl = 0.8f * (1.0f - 0.75f * pan);
    v->gr = 0.8f * (1.0f + 0.75f * pan);
    v->on = 1;
    en_notes_played++;
    en_last_note_ms = en_now_ms;
}
static void dance_damp(void)                     /* the chord moves: the bars still ringing are stopped quickly */
{
    int i;
    for (i = 0; i < ND; i++)
        if (dv[i].on)
            dv[i].damp = fm_expf(-6.9078f * (float)BLK / (0.25f * EN_SR));
}

static void render_dance(uint32_t n)
{
    int i, m, k = 0;
    uint32_t j;
    float vb[BLK], g = g_dance, wag = 0.0f, send = 0.32f + 0.3f * pf(P_ROOM);
    for (i = 0; i < ND; i++) {
        dv_t *v = &dv[i];
        float t0, t1, dt, gl, gr;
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
            v->y1[m] = a1 * v->damp, v->y2[m] = a2 * v->damp, v->y1[m + 1] = b1 * v->damp, v->y2[m + 1] = b2 * v->damp;
        }
        if (m < v->nm) {
            float a1 = v->y1[m], a2 = v->y2[m], ca = v->c[m], ra = v->r2[m];
            for (j = 0; j < n; j++) {
                float ya = ca * a1 - ra * a2;
                a2 = a1;
                a1 = ya;
                vb[j] += ya;
            }
            v->y1[m] = a1 * v->damp, v->y2[m] = a2 * v->damp;
        }
        v->lvl *= v->rb * v->damp;
        if (v->nm > 2 && v->lvl < 2e-3f)
            v->nm = 2;                           /* the overtones gone first */
        /* the waggle: a tremolo that comes in fast, then the note rings on still */
        v->td += (v->tdt - v->td) * 0.25f;
        if (v->tdt > 0.0f && v->lvl < 0.02f)
            v->tdt *= 0.9f;
        t0 = 1.0f - v->td * (0.5f + 0.5f * sn(v->tph));
        v->tph = wrap1(v->tph + v->tk);
        t1 = 1.0f - v->td * (0.5f + 0.5f * sn(v->tph));
        dt = (t1 - t0) / (float)n;
        wag = fm_maxf(wag, v->td * fm_minf(v->lvl * 12.0f, 1.0f));
        gl = v->gl * g, gr = v->gr * g;
        for (j = 0; j < n; j++) {
            float y = vb[j] * t0;
            bufl[j] += y * gl;
            bufr[j] += y * gr;
            rvin[j] += y * g * send;
            t0 += dt;
        }
        if (v->lvl < 4e-5f)
            v->on = 0;
    }
    en_waggle = wag;
    en_voices = (uint8_t)(en_voices + k);
}

/* ---- things to come: a short queue, in samples */
enum { Q_FLY, Q_DANCE, Q_PIPE, Q_CHORD, Q_MODE, Q_SWARM, Q_COMB };
#define NPEND 96
static struct {
    int32_t wait;
    float lvl, dur, gl;
    uint8_t type, n0, n1, aux, used;
} pend[NPEND];
static void later(float sec, int type, int n0, int n1, float lvl, float dur, float gl, int aux)
{
    int i;
    for (i = 0; i < NPEND; i++)
        if (!pend[i].used) {
            pend[i].used = 1;
            pend[i].wait = (int32_t)(sec * EN_SR);
            pend[i].type = (uint8_t)type;
            pend[i].n0 = (uint8_t)n0;
            pend[i].n1 = (uint8_t)n1;
            pend[i].lvl = lvl;
            pend[i].dur = dur;
            pend[i].gl = gl;
            pend[i].aux = (uint8_t)aux;
            return;
        }
}
static void unqueue(int keep_type)               /* what was to come, forgotten (but keep_type's) */
{
    int i;
    for (i = 0; i < NPEND; i++)
        if (pend[i].used && pend[i].type != keep_type)
            pend[i].used = 0;
}

/* ---------------------------------------------------------- the colony --- */
static int mode;                                 /* M_* */
static int32_t hb_left;                          /* samples to the next half-beat */
static float hb_sec;                             /* a half-beat, s */
static int32_t mode_left;                        /* foraging: to the next dance; inside: to the next chord (half-beats) */
static int32_t phrase_hb;                        /* half-beats until a new flight phrase may start */
static int32_t comb_hb;                          /* half-beats until the comb may sing again (inside) */
static float forage_s;                           /* how many forage, smoothed */
static int quote_left;                           /* phrases left that quote the last dance's figure */
static uint8_t fig_n[6], fig_hb[6], fig_len;     /* the last dance's figure: notes, half-beats */
static int flower_now;                           /* the flower the colony works (5+: one planted) */

/* the flowers' pull: each chord's weight now (the bloom of its flower, the home chord a little always, the flowers
 * planted for it) */
static float plant_pull(int c, int *which)
{
    int i;
    float w = 0.0f, best = 0.0f;
    for (i = 0; i < W.nplant && i < EN_NPLANT; i++)
        if (W.plant[i].life && W.plant[i].chord == c) {
            float x = 0.55f * fm_minf((float)W.plant[i].life / 60.0f, 1.0f);
            w += x;
            if (x > best) {
                best = x;
                if (which)
                    *which = i;
            }
        }
    return w;
}
static float season_now(void) { return (float)W.hsec / (float)(EN_DAY_S * EN_YEAR_DAYS); }
static int pick_chord(int avoid)
{
    float w[EN_NCH], sum = 0.0f, s = season_now(), r;
    int c;
    for (c = 0; c < EN_NCH; c++) {
        float b = en_flower_bloom(style_i, c, s);
        w[c] = (b > 0.0f ? 0.1f : 0.03f) + b * b * 1.2f + (c == 0 && b > 0.0f ? 0.22f : 0.0f) + plant_pull(c, 0);
        if (c == avoid)
            w[c] *= 0.12f;
        sum += w[c];
    }
    r = frand() * sum;
    for (c = 0; c < EN_NCH; c++) {
        r -= w[c];
        if (r <= 0.0f)
            return c;
    }
    return 0;
}
static void chord_to(int c)
{
    int pl = -1;
    float bl;
    cur_ch = (c % EN_NCH + EN_NCH) % EN_NCH;
    en_chord = (uint8_t)cur_ch;
    W.chord = (uint8_t)cur_ch;
    bl = en_flower_bloom(style_i, cur_ch, season_now());
    flower_now = (plant_pull(cur_ch, &pl) > bl && pl >= 0) ? EN_NCH + pl : cur_ch;
    hum_set(cur_ch, 0);
    fly_retarget();
    dance_damp();
#ifdef EN_HOST
    if (en_dbg_chord)
        en_dbg_chord(en_now_ms, cur_ch, chd(cur_ch)->v, hum_n);
#endif
    DBG_NOTE(chd(cur_ch)->v[0], 1.0f, R_HUM);
}

/* ---- the foragers' phrases: little arpeggios of glides over the chord's set, anchored on its own notes: out, rising
 * (from a note under the first); home, falling to a note of the chord */
static const int8_t OUT_PH[][4] = {
    {0, 1, 2, 99}, {0, 2, 1, 99}, {0, 1, 3, 99}, {0, 2, 4, 99}, {0, 1, 99, 99}, {0, 3, 99, 99}, {0, 2, 3, 99},
};
static const int8_t HOME_PH[][4] = {
    {0, -1, -2, 99}, {0, -2, -1, 99}, {1, 0, -2, 99}, {0, -1, 99, 99}, {2, 0, 99, 99}, {0, -2, 99, 99},
};
#define NOUT (int)(sizeof OUT_PH / sizeof OUT_PH[0])
#define NHOME (int)(sizeof HOME_PH / sizeof HOME_PH[0])

static float fly_lvl(void) { return 0.075f * (0.75f + 0.35f * forage_s); }
static float glide_s(void) { return 0.35f + 1.1f * pf(P_GLIDE); }

static void phrase(int home)
{
    uint16_t m = chd(cur_ch)->mel, st = stable_mask(cur_ch);
    const int8_t *sh;
    int a, prev, j, n = 0, steps[4];
    float t = 0.0f, gl = glide_s();
    if (!home && quote_left > 0 && fig_len >= 2 && frand() < 0.45f) {   /* the figure taken up, quoted */
        quote_left--;
        a = fig_n[0] + (fig_n[0] < 72 ? 12 : 0);
        prev = step_in(m, near_in(m, a), -2);
        for (j = 0; j < fig_len && j < 3; j++) {
            int to = near_in(m, fig_n[j] + (fig_n[0] < 72 ? 12 : 0));
            later(t, Q_FLY, prev, to, fly_lvl(), (float)fig_hb[j] * hb_sec * 1.6f + 0.6f, gl, flower_now);
            prev = to;
            t += (float)fig_hb[j] * hb_sec * 2.0f;
        }
        return;
    }
    sh = home ? HOME_PH[irand(NHOME)] : OUT_PH[irand(NOUT)];
    for (j = 0; j < 4 && sh[j] != 99; j++)
        steps[n++] = sh[j];
    if (home) {                                  /* home: from high, down to a note of the chord */
        a = near_in(st, 76 + irand(6));
        prev = step_in(m, a, steps[0] + 2);
    } else {                                     /* out: from a low note, up */
        a = near_in(st, 71 + irand(5));
        prev = step_in(m, a, steps[0] - 2);
    }
    for (j = 0; j < n; j++) {
        int to = step_in(m, a, steps[j]);
        if (j == n - 1 && home)
            to = near_in(st, to);
        later(t, Q_FLY, prev, to, fly_lvl() * (j == 0 ? 1.0f : 0.9f), 0.8f + 1.6f * frand(), gl * (0.8f + 0.4f * frand()),
              (home ? 0x80 : 0) | flower_now);
        prev = to;
        t += hb_sec * (float)(2 + irand(2));
    }
}

/* ---- the dance: a motif over the flower's notes (steps over its set from a note of the chord, half-beats each,
 * which notes waggle), run three to five times, the return loops left and right; the last note of each run on a
 * note of the chord, the last run's on the root or fifth */
typedef struct {
    int8_t st[6];
    uint8_t hb[6];
    uint8_t n, wag;
} motif_t;
static const motif_t MOTIF[] = {
    {{0, 1, 2, 1}, {2, 1, 1, 4}, 4, 0x7},
    {{0, 0, 2, 1}, {1, 1, 2, 4}, 4, 0x3},
    {{2, 1, 0, -1, 0}, {1, 1, 1, 1, 4}, 5, 0xF},
    {{0, 2, 4, 3}, {1, 1, 2, 4}, 4, 0x7},
    {{0, -1, 0, 2}, {2, 1, 1, 4}, 4, 0x3},
    {{0, 1, 0, 1, 3, 2}, {1, 1, 1, 1, 2, 4}, 6, 0x0F},
    {{4, 2, 3, 1}, {2, 1, 1, 4}, 4, 0x7},
    {{0, 3, 2}, {2, 2, 4}, 3, 0x3},
    {{1, 0, 1, 2, 0}, {1, 1, 1, 1, 4}, 5, 0x7},
    {{0, 2, 1, -1}, {2, 1, 1, 4}, 4, 0x7},
};
#define NMOTIF (int)(sizeof MOTIF / sizeof MOTIF[0])

static void dance(void)
{
    int c = pick_chord(frand() < 0.15f ? -1 : cur_ch), reps = 3 + irand(3), r, j, a, note, dist, home;
    const motif_t *mo;
    uint16_t m, st, fin;
    float t, lv;
    uint32_t h;
    unqueue(Q_SWARM);
    mode = M_DANCE;
    en_mode = M_DANCE;
    W.dances++;
    DBG_EVENT(EV_NONE, "a scout dances");
    /* she lands (a glide home), and the colony turns to her flower: its chord */
    home = near_in(stable_mask(cur_ch), 74 + irand(4));
    fly(step_in(chd(cur_ch)->mel, home, 2), home, glide_s(), 0.6f, fly_lvl(), 1, flower_now);
    t = 0.8f;
    if (c != cur_ch) {
        chord_to(c);
        t = 3.2f + 2.0f * pf(P_GLIDE);
    } else {
        int pl = -1;
        flower_now = plant_pull(c, &pl) > en_flower_bloom(style_i, c, season_now()) && pl >= 0 ? EN_NCH + pl : c;
    }
    en_dance_flower = (uint8_t)flower_now;
    h = en_hash(0x44414E43u, (uint32_t)(style_i * 16 + flower_now));
    mo = &MOTIF[(h + W.dances / 3u) % (uint32_t)NMOTIF];   /* (its direction picks the figure) */
    dist = (int)(h >> 12 & 3u) > 1 ? 1 : 0;      /* (a far flower: a longer first run) */
    m = chd(cur_ch)->mel;
    st = stable_mask(cur_ch);
    fin = (uint16_t)((1u << (chd(cur_ch)->v[0] % 12) | 1u << (chd(cur_ch)->v[1] % 12)) & m);
    fin = fin ? fin : st;                        /* (the root and fifth, if the set has them) */
    a = near_in(st, 69 + irand(4));
    fig_len = mo->n;
    for (r = 0; r < reps; r++) {
        lv = (r == 0 ? 0.8f : r == reps - 1 ? 0.85f : 1.0f) * (0.9f + 0.15f * frand());
        for (j = 0; j < mo->n; j++) {
            int hb = mo->hb[j] + (j == 0 ? dist : 0);
            note = step_in(m, a, mo->st[j]);
            if (j == mo->n - 1)                  /* each run ends on the chord; the last on its root or fifth */
                note = near_in(r == reps - 1 ? fin : st, note);
            later(t, Q_DANCE, note, (r & 1) | (j == 0 ? 2 : 0), lv * (j == 0 ? 1.0f : 0.88f),
                  (float)hb * hb_sec, 0.0f, (mo->wag >> j & 1u) ? r + 1 : 0);
            if (r == 0) {
                fig_n[j] = (uint8_t)note;
                fig_hb[j] = (uint8_t)hb;
            }
            t += (float)hb * hb_sec;
        }
        t += hb_sec * (float)(2 + (r & 1));      /* the return loop */
    }
    later(t + 0.4f, Q_MODE, M_RECRUIT, 0, 0, 0, 0, 0);
}

/* the colony takes the figure up: foragers fly it out, gliding from note to note, at half speed, twice (the second
 * softer), then quote it now and then */
static void recruit(void)
{
    uint16_t m = chd(cur_ch)->mel;
    int r, j, prev, up = fig_n[0] < 72 ? 12 : 0;
    float t = 0.3f;
    mode = M_RECRUIT;
    en_mode = M_RECRUIT;
    en_dance_on = 0;
    for (r = 0; r < 2; r++) {
        prev = step_in(m, near_in(m, fig_n[0] + up), -2);
        for (j = 0; j < fig_len; j++) {
            int to = near_in(m, fig_n[j] + up - (r ? 12 : 0) + (r && fig_n[0] + up - 12 < 64 ? 12 : 0));
            float d = (float)fig_hb[j] * hb_sec * 2.0f;
            later(t, Q_FLY, prev, to, fly_lvl() * (r ? 0.75f : 1.0f), d * 0.7f + 0.3f, fm_minf(glide_s(), d * 0.6f),
                  flower_now);
            prev = to;
            t += d;
        }
        t += hb_sec * 4.0f;
    }
    later(t, Q_MODE, M_FORAGE, 0, 0, 0, 0, 0);
    quote_left = 1 + irand(2);
}

/* a young queen pipes: a long toot and short ones on a high note of the chord; another answers, lower, quacking */
static void piping(float t0)
{
    uint16_t st = stable_mask(cur_ch), m = chd(cur_ch)->mel;
    int toot = near_in(st, 81 + irand(4)), quack = step_in(m, toot, -(2 + irand(2))), r, k, nr = 2 + irand(2);
    float t = t0;
    W.pipings++;
    DBG_EVENT(EV_PIPE, "a queen pipes");
    for (r = 0; r < nr; r++) {
        int ns = 3 + irand(4);
        later(t, Q_PIPE, toot, 0, 0.085f, 0.9f + 0.3f * frand(), 0, 0);
        t += 1.25f;
        for (k = 0; k < ns; k++) {
            later(t, Q_PIPE, toot, 0, 0.075f, 0.16f, 0, 0);
            t += 0.36f;
        }
        t += 0.7f;
        ns = 3 + irand(3);
        for (k = 0; k < ns; k++) {
            later(t, Q_PIPE, quack, 1, 0.06f, 0.11f, 0, 1);
            t += 0.27f;
        }
        t += 1.6f + frand();
    }
}

/* a swarm: piping, then the hum rises an octave and swells as foragers pour out, then it lifts away and fades; after
 * a breath, a new colony begins, small */
static void swarm(void)
{
    float t;
    uint16_t m;
    int k = 0;
    unqueue(-1);
    mode = M_SWARM;
    en_mode = M_SWARM;
    en_dance_on = 0;
    W.swarms++;
    W.pipe_in = (uint16_t)(30 + wrand(&W, 60));   /* (a young queen will pipe, later) */
    DBG_EVENT(EV_SWARM, "swarm");
    piping(0.0f);
    m = chd(cur_ch)->mel;
    later(7.0f, Q_SWARM, 1, 0, 0, 0, 0, 0);
    for (t = 9.0f; t < 40.0f; t += hb_sec * (float)(1 + irand(2)), k++) {
        int to = step_in(m, 79, irand(6)), from = step_in(m, to, -(2 + irand(3)));
        later(t, Q_FLY, from, to, fly_lvl() * (0.7f + 0.3f * frand()), 1.0f + frand(), 0.6f + 0.6f * frand(), 0);
    }
    later(30.0f, Q_SWARM, 2, 0, 0, 0, 0, 0);
    later(72.0f, Q_SWARM, 3, 0, 0, 0, 0, 0);
    later(80.0f, Q_MODE, M_INSIDE, 0, 0, 0, 0, 0);
}
static float swarm_t = -1.0f;                    /* seconds into a swarm (-1 none) */
static void swarm_stage(int s)
{
    if (s == 1) {                                /* it rises */
        hum_rise(12);
        hum_env_to = 1.25f;
        hum_env_k = 1.0f - fm_expf(-(float)BLK / (8.0f * EN_SR));
    } else if (s == 2) {                         /* it lifts away */
        hum_env_to = 0.0f;
        hum_env_k = 1.0f - fm_expf(-(float)BLK / (9.0f * EN_SR));
    } else if (s == 3) {                         /* a new colony, small, at home */
        W.pop = 300;
        pop_f = 300.0f;
        busy_s = 0.2f;
        cur_ch = 0;
        en_chord = 0;
        W.chord = 0;
        flower_now = 0;
        hum_set(0, 1);
        hum_n = 2;
        hum_env_to = 1.0f;
        hum_env_k = 1.0f - fm_expf(-(float)BLK / (12.0f * EN_SR));
        DBG_EVENT(EV_NONE, "a new colony");
#ifdef EN_HOST
        if (en_dbg_chord)
            en_dbg_chord(en_now_ms, 0, chd(0)->v, hum_n);
#endif
    }
}

static void mode_to(int md)
{
    mode = md;
    en_mode = (uint8_t)md;
    if (md == M_FORAGE) {
        mode_left = (int32_t)((50.0f + 90.0f * frand()) * fm_exp2f((0.5f - pf(P_PACE)) * 1.6f) / hb_sec);
        phrase_hb = 2;
        swarm_t = -1.0f;
        en_swarm = 0.0f;
    } else if (md == M_INSIDE) {
        mode_left = (int32_t)((80.0f + 110.0f * frand()) * fm_exp2f((0.5f - pf(P_PACE)) * 1.6f) / hb_sec);
        swarm_t = -1.0f;
        en_swarm = 0.0f;
    }
}

/* a half-beat: the colony's next move */
/* the comb at night or in the rain: a bee walks the cells, a few soft mallet steps on the chord's own notes, low
 * and slow, rising or falling a step at a time */
static void comb_song(void)
{
    uint16_t st = stable_mask(cur_ch), m = chd(cur_ch)->mel;
    int n = 2 + irand(3), i, note = near_in(st, 62 + irand(8)), dir = frand() < 0.5f ? 1 : -1, pan = 40 + irand(48);
    float t = 0.0f, lv = 0.22f + 0.1f * frand();
    for (i = 0; i < n; i++) {
        later(t, Q_COMB, note, pan, lv * (i == n - 1 ? 0.8f : 1.0f), 0.0f, 0.0f, 0);
        t += hb_sec * (float)(2 + irand(2));
        note = i == n - 2 ? near_in(st, step_in(m, note, dir)) : step_in(m, note, dir);
    }
}

static void half_beat(void)
{
    if (mode == M_FORAGE) {
        if (forage_s < 0.07f) {                  /* evening, rain, cold: everyone in */
            mode_to(M_INSIDE);
            return;
        }
        if (--phrase_hb <= 0) {
            float p = (0.25f + 0.75f * forage_s) * (0.25f + 1.1f * pf(P_FORAGERS));
            if (frand() < p * 0.55f)
                phrase(frand() < 0.45f);
            phrase_hb = 4 + irand(5) + (int)((1.0f - pf(P_FORAGERS)) * 6.0f);
        }
        if (--mode_left <= 0)
            dance();
    } else if (mode == M_INSIDE) {
        if (forage_s > 0.12f) {                  /* out they go */
            mode_to(M_FORAGE);
            phrase(0);
            return;
        }
        if (--comb_hb <= 0) {                    /* inside: now and then the comb sings, two to four soft steps */
            comb_hb = 24 + irand(28);
            if (frand() < 0.75f)
                comb_song();
        }
        if (--mode_left <= 0) {                  /* inside, the harmony still moves, slowly */
            chord_to(pick_chord(cur_ch));
            mode_to(M_INSIDE);
        }
    }
}

static void colony(int32_t k)
{
    hb_left -= k;
    while (hb_left <= 0) {
        float bpm = (float)hv(style_i)->bpm * (0.8f + 0.4f * pf(P_PACE));
        hb_sec = 30.0f / bpm;
        hb_left += (int32_t)(hb_sec * EN_SR);
        half_beat();
    }
    if (swarm_t >= 0.0f) {
        swarm_t += (float)k / EN_SR;
        en_swarm = fm_clampf(swarm_t / 80.0f, 0.0f, 1.0f);
    }
}

/* ------------------------------------------------------------- the world --- */
void en_world_fresh(int style, en_world_t *w)
{
    const hive_t *h = hv(style);
    uint32_t day;
    int i;
    for (i = 0; i < (int)sizeof *w; i++)
        ((uint8_t *)w)[i] = 0;
    w->magic = EN_WORLD_MAGIC;
    w->style = (uint8_t)style;
    w->rng = en_hash(0x48495645u, (uint32_t)style);
    day = (uint32_t)h->season0 * (EN_DAY_S * EN_YEAR_DAYS / 256u) / EN_DAY_S;
    w->hsec = day * EN_DAY_S + (uint32_t)h->hour0 * 3600u;
    w->pop = (uint16_t)(h->pop0 * 10);
    w->honey = (uint16_t)(150 + h->season0 * 2);
    w->rain = 0;
    w->rain_to = (uint16_t)(h->climate * 3);
    w->rain_left = (uint16_t)(25 + wrand(w, 40));
    w->ev_left = (uint16_t)((30 + wrand(w, 60)) * 16);
    w->chord = 0;
}
int en_world_valid(const en_world_t *w, int style)
{
    int i;
    if (w->magic != EN_WORLD_MAGIC || w->style != style || w->pop > 1000 || w->honey > 1000 || w->rain > 1000 ||
        w->rain_to > 1000 || w->cold > 1000 || w->chord >= EN_NCH || w->nplant > EN_NPLANT ||
        w->hsec >= EN_DAY_S * EN_YEAR_DAYS)
        return 0;
    for (i = 0; i < w->nplant; i++)
        if (w->plant[i].pc > 11 || w->plant[i].chord >= EN_NCH || w->plant[i].kind >= EN_NPLANTK)
            return 0;
    return 1;
}

static int ff_on;                                /* the world runs silently (en_ff) */
static float rainf, coldf, hs_acc, light_s;
static int sec_n;
static int32_t sec_left;

static void cold_spell(void)
{
    W.cold_left = (uint16_t)(50 + wrand(&W, 120));
    DBG_EVENT(EV_COLD, "a cold spell");
}
static void shower(void)
{
    int k;
    W.rain_to = (uint16_t)(600 + wrand(&W, 350));
    W.rain_left = (uint16_t)(12 + wrand(&W, 25));
    DBG_EVENT(EV_RAIN, "a shower");
    if (ff_on || mode == M_SWARM || mode == M_INSIDE)
        return;
    for (k = 0; k < 2; k++)                      /* they hurry home */
        later(0.5f + (float)k * hb_sec * 5.0f, Q_MODE, 200 + k, 0, 0, 0, 0, 0);
}

static float warmth(float s)                     /* the season's warmth, 0..1 */
{
    static const float T[9] = {0.48f, 0.62f, 0.76f, 0.9f, 1.0f, 0.94f, 0.68f, 0.22f, 0.48f};
    float x = s * 8.0f;
    int i = (int)x;
    i = i < 0 ? 0 : i > 7 ? 7 : i;
    return T[i] + (T[i + 1] - T[i]) * (x - (float)i);
}

static void swarm_now(void);
static void world_minute(void)
{
    int i;
    const hive_t *h = hv(style_i);
    float s = season_now(), rate = 1440.0f / en_day_minutes(par[P_DAY]) / 1440.0f;   /* hive days a minute */
    float ev = par[P_EVENTS] ? fm_exp2f((float)(par[P_EVENTS] - 50) / 25.0f) : 0.0f, g;
    uint16_t step = (uint16_t)(ev * 16.0f + 0.5f);
    W.minutes++;
    /* the weather: rain wanders, as the hive's climate has it; cold spells pass */
    if (W.rain_left)
        W.rain_left--;
    if (!W.rain_left) {
        int r = wrand(&W, 100), dry = 72 - h->climate * 6 / 10;
        W.rain_to = (uint16_t)(r < dry ? 0 : r < dry + 18 ? 150 + wrand(&W, 250) : 450 + wrand(&W, 450));
        W.rain_left = (uint16_t)(20 + wrand(&W, 50));
    }
    W.rain = (uint16_t)(rainf * 1000.0f);
    if (W.cold_left)
        W.cold_left--;
    W.cold = (uint16_t)(coldf * 1000.0f);
    /* the colony: grows in spring and early summer, dwindles in autumn and winter; honey in, honey eaten */
    g = s < 0.375f ? 200.0f : s < 0.5f ? 90.0f : s < 0.625f ? 0.0f : s < 0.875f ? -110.0f : -70.0f;
    pop_f = fm_clampf(pop_f + g * rate, 150.0f, 1000.0f);
    W.pop = (uint16_t)pop_f;
    honey_f = fm_clampf(honey_f + forage_s * 260.0f * rate - (s > 0.85f ? 80.0f * rate : 0.0f), 0.0f, 1000.0f);
    W.honey = (uint16_t)honey_f;
    for (i = 0; i < W.nplant; i++)               /* what was planted blooms, then goes over */
        if (W.plant[i].life)
            W.plant[i].life--;
    if (W.pipe_in && !--W.pipe_in && step && !ff_on && mode != M_SWARM && light_s > 0.5f)
        piping(0.5f);                            /* (after a swarm, a young queen) */
    /* now and then: a swarm (a strong colony in its season, on a fine day), a queen piping, a shower, a cold spell */
    if (!step)
        return;
    if (W.ev_left > step)
        W.ev_left = (uint16_t)(W.ev_left - step);
    else {
        int r = wrand(&W, 100);
        int can_swarm = W.pop >= 760 && s > 0.2f && s < 0.62f && forage_s > 0.3f && rainf < 0.1f && mode != M_SWARM;
        W.ev_left = (uint16_t)((45 + wrand(&W, 100)) * 16);
        if (can_swarm && r < 45)
            swarm_now();
        else if (r < 62 && light_s > 0.5f && mode != M_SWARM) {
            if (!ff_on)
                piping(0.2f);
            else
                W.pipings++;
        } else if (r < 84)
            shower();
        else if (s < 0.3f || s > 0.7f)
            cold_spell();
        else
            shower();
        return;
    }
    if (W.pop >= 990 && s > 0.2f && s < 0.62f && forage_s > 0.4f && rainf < 0.1f && mode != M_SWARM &&
        wrand(&W, 240) < (int)step)
        swarm_now();                             /* (crowded: it swarms soon, whatever the dice) */
}
static void swarm_now(void)
{
    if (!ff_on)
        swarm();
    else {
        W.swarms++;
        W.pop = 300;
        pop_f = 300.0f;
    }
}

static void world_second(void)
{
    float hps = 1440.0f / en_day_minutes(par[P_DAY]), s, f, lt, tmp, fo, bz, inside, temp, tday;
    hs_acc += hps;
    if (hs_acc >= 1.0f) {
        uint32_t a = (uint32_t)hs_acc;
        hs_acc -= (float)a;
        W.hsec = (W.hsec + a) % (EN_DAY_S * EN_YEAR_DAYS);
    }
    s = season_now();
    f = (float)(W.hsec % EN_DAY_S) * (1.0f / (float)EN_DAY_S);
    /* daylight: sunrise a little before six, sunset after eight */
    lt = smooth01((f - 0.215f) * 20.0f) * smooth01((0.86f - f) * 20.0f);
    light_s += (lt - light_s) * 0.05f;
    /* the warmth now: the season's, coolest before dawn, warmest mid-afternoon; a cold spell takes it away */
    tday = 0.5f - 0.5f * fm_cosf(FM_TWO_PI * (f - 0.12f));
    coldf += ((W.cold_left ? 0.8f : 0.0f) - coldf) * (1.0f / 400.0f);
    temp = warmth(s) * (0.5f + 0.5f * tday) * (1.0f - 0.75f * coldf);
    /* the rain heads where it heads */
    rainf += ((float)W.rain_to * 0.001f - rainf) * (1.0f / 150.0f);
    /* who forages: a strong colony, a warm dry day */
    tmp = smooth01((temp - 0.28f) * 3.3f);
    fo = (0.3f + 0.7f * (float)W.pop * 0.001f) * tmp * light_s * (1.0f - smooth01(rainf * 3.0f));
    forage_s += (fo - forage_s) * (1.0f / 45.0f);
    /* how busy the hive is: the hum's size (a murmur at night, in the cold, kept in) */
    inside = 0.12f + 0.22f * light_s * (0.4f + 0.6f * tmp);
    bz = (0.35f + 0.65f * (float)W.pop * 0.001f) * (0.18f + 0.82f * fm_maxf(forage_s, inside)) * (1.0f - 0.35f * coldf);
    busy_s += (bz - busy_s) * (1.0f / 30.0f);
    hum_n = 2 + (int)(busy_s * 4.6f * (0.45f + 1.1f * pf(P_COLONY)) + 0.25f);
    hum_n = hum_n > EN_NHUM ? EN_NHUM : hum_n;
    en_light = light_s;
    en_tod = f;
    en_season = s;
    en_busy = busy_s;
    en_forage = forage_s;
    en_rain = rainf;
    en_cold = coldf;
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

static void quiet(void);
static void world_take(void)                     /* after a new world: its derived state, settled */
{
    int i;
    style_i = W.style;
    rainf = (float)W.rain * 0.001f;
    pop_f = (float)W.pop;
    honey_f = (float)W.honey;
    coldf = (float)W.cold * 0.001f;
    hs_acc = 0.0f;
    cur_ch = W.chord % EN_NCH;
    en_chord = (uint8_t)cur_ch;
    flower_now = cur_ch;
    light_s = 0.0f;
    forage_s = busy_s = 0.0f;
    for (i = 0; i < 90; i++) {                   /* (the derived state, settled: a minute and a half, the time
                                                    standing still) */
        uint32_t keep = W.hsec;
        uint16_t m = (uint16_t)W.minutes;
        sec_n = 1;
        world_second();
        W.hsec = keep;
        W.minutes = m;
    }
    sec_n = 0;
    hum_env = hum_env_to = 1.0f;
    hum_lift = 0.0f;
    for (i = 0; i < EN_NHUM; i++) {
        hm[i].amp = 0.0f;
        hm[i].fl = frand();
        hm[i].br = frand();
        hm[i].flk = (8.5f + 3.5f * frand()) * (float)BLK / EN_SR;
        hm[i].brk = (0.05f + 0.08f * frand()) * (float)BLK / EN_SR;
    }
    hum_set(cur_ch, 1);
    mode_to(forage_s > 0.1f ? M_FORAGE : M_INSIDE);
    mode_left = (int32_t)((14.0f + 12.0f * frand()) / fm_maxf(hb_sec, 0.2f));   /* (the first dance, soon) */
    swarm_t = -1.0f;
    en_swarm = 0.0f;
    quote_left = 0;
    fig_len = 0;
    world_publish();
}

/* a key: a flower planted, its note (the nearest of the chord's set) chiming; a forager goes to it */
static void key(int note, int vel)
{
    uint16_t m = chd(cur_ch)->mel;
    int n, i, c, best = 0, slot;
    float bs = -1.0f;
    if (!vel || par[P_TOUCH] == 0)
        return;
    note &= 127;
    while (note < 67)
        note += 12;
    while (note > 86)
        note -= 12;
    n = near_in(m, note);
    strike(n, (0.3f + 0.7f * pf(P_TOUCH)) * (0.5f + 0.5f * (float)vel / 127.0f), 1.6f + 1.4f * pf(P_ROOM), 0,
           ((float)(n % 12) - 5.5f) / 7.0f);
    DBG_NOTE(n, (float)vel / 127.0f, R_CHIME);
    for (c = 0; c < EN_NCH; c++) {               /* the chord it leans to: one that has it, best as its root */
        float s = (chd(c)->v[0] % 12 == n % 12 ? 2.0f : 0.0f) + (in_mask(hum_mask(c), n) ? 1.0f : 0.0f) +
                  (in_mask(chd(c)->mel, n) ? 0.5f : 0.0f) + 0.1f * frand();
        if (s > bs) {
            bs = s;
            best = c;
        }
    }
    slot = W.nplant < EN_NPLANT ? W.nplant++ : 0;
    if (slot == 0 && W.nplant == EN_NPLANT) {    /* full: the one closest to going over makes way */
        uint16_t lo = 0xFFFFu;
        for (i = 0; i < EN_NPLANT; i++)
            if (W.plant[i].life < lo) {
                lo = W.plant[i].life;
                slot = i;
            }
    }
    W.plant[slot].pc = (uint8_t)(n % 12);
    W.plant[slot].kind = (uint8_t)((n % 12) % EN_NPLANTK);
    W.plant[slot].chord = (uint8_t)best;
    W.plant[slot].x = (uint8_t)(20 + (n % 12) * 18 + irand(10));
    {
        float life = en_day_minutes(par[P_DAY]) * 3.0f;
        W.plant[slot].life = (uint16_t)(life > 60000.0f ? 60000.0f : life < 20.0f ? 20.0f : life);
    }
    if (en_playing)
        later(1.2f, Q_FLY, step_in(m, n, -2) + 12 * (n < 72), n + 12 * (n < 72), fly_lvl(), 1.5f, glide_s(),
              EN_NCH + slot);
    world_publish();
}

/* -------------------------------------------------------------- the garden --- */
/* the ambience: a breeze in the grass and leaves (band-passed noise, gusting), birds by day (little chirps: a sine
 * swept fast), rain (patter on leaves, drips) and crickets on summer nights */
static float br_lp, br_lp2, br_hp, br_lpr, br_lp2r, br_hpr, gust, gust_ph, gust_to, gar_g;
static float rp_l, rp_r, rp_l2, rp_r2, drip_a, drip_lp, drip_p;
static struct {
    float ph, f, f0, fk, a, pan;
    int32_t left, len, gap;
    int8_t n;
} bird;
static float crk_ph, crk_a, crk_pulse;
static int32_t crk_left;

static void render_garden(uint32_t n)
{
    uint32_t j;
    const hive_t *h = hv(style_i);
    float g = g_garden, wind, lr, r = fm_clampf(rainf, 0.0f, 1.0f), la, ha, birds, night, crickets;
    gar_g += ((en_playing ? 1.0f : 0.0f) - gar_g) * fm_minf((float)n / (EN_SR * 3.0f), 1.0f);
    g *= gar_g;
    if (g < 1e-6f)
        return;
    /* the breeze */
    gust_ph = wrap1(gust_ph + (float)n * 0.031f / EN_SR);
    if (frand() < (float)n / (EN_SR * 6.0f))
        gust_to = frand();
    gust += (gust_to - gust) * (float)n / (EN_SR * 2.5f);
    wind = (0.25f + 0.75f * (float)h->wind * 0.01f) * (0.45f + 0.35f * sn(gust_ph) + 0.4f * gust) * (1.0f + 0.5f * r);
    lr = g * wind * 0.15f;
    la = onepole(700.0f + 900.0f * gust);
    ha = onepole(180.0f);
    for (j = 0; j < n; j++) {
        float a = noise(&nrng), b = noise(&nrng2), sl, sr;
        br_lp += (a - br_lp) * la;
        br_lpr += (b - br_lpr) * la;
        br_lp2 += (br_lp - br_lp2) * la;
        br_lp2r += (br_lpr - br_lp2r) * la;
        br_hp += (br_lp2 - br_hp) * ha;
        br_hpr += (br_lp2r - br_hpr) * ha;
        sl = (br_lp2 - br_hp) * lr;
        sr = (br_lp2r - br_hpr) * lr;
        bufl[j] += sl;
        bufr[j] += sr;
    }
    /* the rain: patter on the leaves, drips from them */
    if (r > 0.01f) {
        float lv = g * fm_sqrtf(r) * r * 0.3f, pa = onepole(4800.0f), pb = onepole(1100.0f);
        for (j = 0; j < n; j++) {
            float a = noise(&nrng), b = noise(&nrng2);
            rp_l += (a - rp_l) * pa;
            rp_r += (b - rp_r) * pa;
            rp_l2 += (rp_l - rp_l2) * pb;
            rp_r2 += (rp_r - rp_r2) * pb;
            bufl[j] += (rp_l - rp_l2) * lv;
            bufr[j] += (rp_r - rp_r2) * lv;
            rvin[j] += (rp_l - rp_l2 + rp_r - rp_r2) * lv * 0.1f;
        }
        if (en_playing && frand() < (float)n * (1.0f + 14.0f * r) / EN_SR) {
            drip_a = g * (0.03f + 0.05f * frand()) * (0.5f + 0.5f * r);
            drip_p = frand() * 1.6f - 0.8f;
        }
    }
    if (drip_a > 1e-6f) {
        float d = tau(0.0016f), pl = 0.6f - 0.4f * drip_p, pr = 0.6f + 0.4f * drip_p;
        for (j = 0; j < n; j++) {
            float x = noise(&nrng) * drip_a;
            drip_lp += (x - drip_lp) * 0.35f;
            bufl[j] += drip_lp * pl;
            bufr[j] += drip_lp * pr;
            rvin[j] += drip_lp * 0.15f;
            drip_a *= d;
        }
    }
    /* birds: a dawn chorus, fewer by day, a few at dusk, none at night or in rain */
    night = 1.0f - light_s;
    birds = (light_s > 0.05f ? 1.0f : 0.0f) * (0.25f + 1.6f * smooth01(1.0f - fm_fabsf(en_tod - 0.26f) * 14.0f) +
                                                0.5f * smooth01(1.0f - fm_fabsf(en_tod - 0.83f) * 16.0f)) *
            (1.0f - 0.85f * r) * (en_season > 0.875f ? 0.3f : 1.0f);
    if (bird.n <= 0 && en_playing && frand() < (float)n * birds * 0.12f / EN_SR) {
        bird.n = (int8_t)(3 + irand(5));
        bird.gap = 0;
        bird.pan = frand() * 1.6f - 0.8f;
        bird.f0 = 2600.0f + 2200.0f * frand();
    }
    if (bird.n > 0 && bird.left <= 0) {
        bird.gap -= (int32_t)n;
        if (bird.gap <= 0) {                     /* the next chirp: a quick sweep, down or up */
            float dur = 0.035f + 0.08f * frand();
            int up = frand() < 0.4f;
            bird.ph = 0.0f;
            bird.f = bird.f0 * (0.85f + 0.3f * frand());
            bird.fk = fm_exp2f((up ? 0.6f : -0.8f) * (float)BLK / (dur * EN_SR));
            bird.a = g * (0.02f + 0.02f * frand());
            bird.len = bird.left = (int32_t)(dur * EN_SR);
            bird.gap = (int32_t)((0.06f + 0.18f * frand()) * EN_SR);
            bird.n--;
        }
    }
    if (bird.left > 0) {                         /* a chirp: a sine swept, under a half-sine */
        float inc = bird.f / EN_SR, e0, e1, de, pl = 0.7f - 0.5f * bird.pan, pr = 0.7f + 0.5f * bird.pan;
        float il = 1.0f / (float)bird.len;
        e0 = fm_sinf(FM_PI * (1.0f - (float)bird.left * il));
        bird.left -= (int32_t)n;
        e1 = bird.left <= 0 ? 0.0f : fm_sinf(FM_PI * (1.0f - (float)bird.left * il));
        de = (e1 - e0) / (float)n;
        for (j = 0; j < n; j++) {
            float y;
            bird.ph = wrap1(bird.ph + inc);
            y = sn(bird.ph) * e0 * bird.a;
            bufl[j] += y * pl;
            bufr[j] += y * pr;
            rvin[j] += y * 0.25f;
            e0 += de;
        }
        bird.f *= bird.fk;
    }
    /* crickets: warm nights */
    crickets = smooth01(night * 1.4f - 0.3f) * smooth01((warmth(en_season) - 0.7f) * 4.0f) * (1.0f - r);
    crk_a += (crickets * g * 0.006f - crk_a) * 0.002f * (float)n;
    if (crk_a > 1e-6f) {
        float inc = 4400.0f / EN_SR, pk = 3.0f * 30.0f / EN_SR;
        crk_left -= (int32_t)n;
        if (crk_left <= 0)
            crk_left = (int32_t)((0.45f + 0.2f * frand()) * EN_SR);
        for (j = 0; j < n; j++) {
            float y, e;
            crk_ph = wrap1(crk_ph + inc);
            crk_pulse = wrap1(crk_pulse + pk * 0.33f);
            e = crk_left > (int32_t)(0.3f * EN_SR) ? sn(crk_pulse) : 0.0f;
            e = e > 0.0f ? e : 0.0f;
            y = sn(crk_ph) * e * crk_a;
            bufl[j] += y * 0.8f;
            bufr[j] += y * 1.1f;
            rvin[j] += y * 0.3f;
        }
    }
}

/* -------------------------------------------------------------- spaces --- */
/* the room: four delay lines, a Householder mix, damped; three diffusers before */
#define RV0 2203
#define RV1 2689
#define RV2 3217
#define RV3 3889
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
    for (i = 0; i < ND; i++)
        dv[i].on = 0;
    for (i = 0; i < EN_NFLY; i++) {
        fv[i].on = 0;
        en_fly[i].on = 0;
    }
    for (i = 0; i < EN_NHUM; i++)
        hm[i].amp = 0.0f;
    for (i = 0; i < NPEND; i++)
        pend[i].used = 0;
    en_dance_on = 0;
}

static void play_on(int on)
{
    if (on && !en_playing) {
        en_playing = 1;
        hum_env_to = 1.0f;
        hum_env_k = 1.0f - fm_expf(-(float)BLK / (2.0f * EN_SR));
        mode_to(forage_s > 0.1f ? M_FORAGE : M_INSIDE);
        if (mode == M_FORAGE)
            mode_left = (int32_t)((12.0f + 10.0f * frand()) / fm_maxf(hb_sec, 0.2f));
    } else if (!on && en_playing) {              /* resting: the hum settles away, what rings, rings on */
        en_playing = 0;
        unqueue(-1);
        if (mode == M_SWARM)
            swarm_stage(3);
        mode = M_INSIDE;
        en_mode = M_INSIDE;
        en_dance_on = 0;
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
            quiet();
            en_world_fresh(style_i, &W);
            world_take();
            break;
        case C_WORLD: {
            const en_world_t *w = world_in;
            if (w && en_world_valid(w, style_i)) {
                W = *w;
                quiet();
                world_take();
            }
            break;
        }
        case C_PLAY: play_on(a); break;
        case C_NEXT:
            if (!en_playing)
                play_on(1);
            if (mode != M_SWARM && mode != M_DANCE)
                dance();
            break;
        case C_FF: ff(b); break;
        case C_EVENT:
            if (mode == M_SWARM)
                break;
            if (a == EV_SWARM)
                swarm();
            else if (a == EV_PIPE)
                piping(0.1f);
            else if (a == EV_RAIN)
                shower();
            else if (a == EV_COLD)
                cold_spell();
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
    for (i = 0; i < EN_NHUM; i++)
        hm[i].t1 = hm[i].t2 = hm[i].s1 = hm[i].s2 = 0.0f;
    quiet();
    style_i = 0;
    en_style_i = 0;
    en_playing = 0;
    en_notes_played = 0;
    en_flights = 0;
    hb_sec = 0.4f;
    hb_left = 0;
    sec_left = (int32_t)EN_SR;
    sec_n = 0;
    bird.n = 0;
    bird.left = 0;
    en_world_fresh(0, &W);
    world_take();
}

static float hp_l, hp_r, lev;
static float vu_acc_l, vu_acc_r;
static uint32_t vu_n;

static void render_space(uint32_t n)
{
    uint32_t j;
    float room = pf(P_ROOM), tone = pf(P_TONE), damp = 0.45f - 0.28f * tone + 0.12f * (1.0f - room);
    float wet = 0.3f + 0.55f * room;
    int i;
    float t60 = 0.9f + 4.4f * room;
    if (t60 != rv_t60) {
        rv_t60 = t60;
        for (i = 0; i < 4; i++)
            rv_g[i] = fm_exp2f(-9.966f * (float)RV_N[i] / (EN_SR * t60));
    }
    {
        float *a0 = ap_d[0], *a1 = ap_d[1], *a2 = ap_d[2], *d0 = rv_d[0], *d1 = rv_d[1], *d2 = rv_d[2], *d3 = rv_d[3];
        int p0 = ap_p[0], p1 = ap_p[1], p2 = ap_p[2], q0 = rv_p[0], q1 = rv_p[1], q2 = rv_p[2], q3 = rv_p[3];
        float l0 = rv_lp[0], l1 = rv_lp[1], l2 = rv_lp[2], l3 = rv_lp[3], g0 = rv_g[0], g1 = rv_g[1], g2 = rv_g[2];
        float g3 = rv_g[3], kd = 1.0f - damp;
        for (j = 0; j < n; j++) {
            float in = rvin[j], v, w, x0, x1, x2, x3, sum;
            v = a0[p0], w = in + 0.6f * v, a0[p0] = w, in = v - 0.6f * w, p0 = p0 + 1 >= AP0 ? 0 : p0 + 1;
            v = a1[p1], w = in + 0.6f * v, a1[p1] = w, in = v - 0.6f * w, p1 = p1 + 1 >= AP1 ? 0 : p1 + 1;
            v = a2[p2], w = in + 0.6f * v, a2[p2] = w, in = v - 0.6f * w, p2 = p2 + 1 >= AP2 ? 0 : p2 + 1;
            x0 = d0[q0], x1 = d1[q1], x2 = d2[q2], x3 = d3[q3];
            sum = (x0 + x1 + x2 + x3) * 0.5f;
            in *= 0.5f;
            l0 += ((x0 - sum) * g0 - l0) * kd;   /* (the Householder mix, each line damped) */
            l1 += ((x1 - sum) * g1 - l1) * kd;
            l2 += ((x2 - sum) * g2 - l2) * kd;
            l3 += ((x3 - sum) * g3 - l3) * kd;
            d0[q0] = l0 - in, d1[q1] = l1 + in, d2[q2] = l2 - in, d3[q3] = l3 + in;
            q0 = q0 + 1 >= RV0 ? 0 : q0 + 1;
            q1 = q1 + 1 >= RV1 ? 0 : q1 + 1;
            q2 = q2 + 1 >= RV2 ? 0 : q2 + 1;
            q3 = q3 + 1 >= RV3 ? 0 : q3 + 1;
            bufl[j] += (x0 + x2 * 0.6f) * wet;
            bufr[j] += (x1 + x3 * 0.6f) * wet;
        }
        ap_p[0] = p0, ap_p[1] = p1, ap_p[2] = p2, rv_p[0] = q0, rv_p[1] = q1, rv_p[2] = q2, rv_p[3] = q3;
        rv_lp[0] = fm_flush(l0), rv_lp[1] = fm_flush(l1), rv_lp[2] = fm_flush(l2), rv_lp[3] = fm_flush(l3);
    }
}

static float soft(float x)                       /* tanh's shape (a Pade fit), 1 at 3 and past */
{
    x = fm_clampf(x, -3.0f, 3.0f);
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}
static void render_bus(int32_t *out, uint32_t n, float gain)
{
    uint32_t j;
    float hp_a = onepole(30.0f), lv_rel = tau(0.6f), lv_att = 1.0f - tau(0.003f);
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
        out[2 * j] = (int32_t)(soft(l) * 7600000.0f);   /* a soft clip: never past -0.8 dBFS */
        out[2 * j + 1] = (int32_t)(soft(r) * 7600000.0f);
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
            int type, n0, n1, aux;
            float lvl, dur, gl;
            uint16_t m;
            pend[i].wait -= k;
            if (pend[i].wait > 0)
                continue;
            type = pend[i].type, n0 = pend[i].n0, n1 = pend[i].n1, aux = pend[i].aux;
            lvl = pend[i].lvl, dur = pend[i].dur, gl = pend[i].gl;
            pend[i].used = 0;                    /* (free now: what it starts may take its slot) */
            m = chd(cur_ch)->mel;
            switch (type) {
            case Q_FLY:                          /* (the chord may have moved since: its nearest notes) */
                fly(near_in(m, n0), near_in(m, n1), gl, dur, lvl, aux >> 7 & 1, aux & 0x7F);
                break;
            case Q_DANCE: {
                int note = near_in(m, n0);
                en_dance_on = 1;
                en_dance_side = (uint8_t)(n1 & 1);
                en_dance_rep = (uint8_t)(aux ? aux - 1 : en_dance_rep);
                en_dance_ms = en_now_ms ? en_now_ms : 1u;
                en_dance_note = (uint8_t)note;
                strike(note, lvl, 1.1f + 1.0f * pf(P_ROOM) + 0.4f * dur, aux != 0, (n1 & 1) ? 0.45f : -0.45f);
                DBG_NOTE(note, lvl, R_DANCE);
                break;
            }
            case Q_PIPE: {
                int note = near_in(m, n0);
                fly(note - (n1 ? 0 : 1), note, n1 ? 0.03f : 0.06f, dur, lvl * (0.7f + 0.3f * pf(P_EVENTS)), 2, 0);
                break;
            }
            case Q_COMB: {                       /* (the comb: a soft step, no waggle) */
                int note = near_in(m, n0);
                strike(note, lvl, 1.4f + 1.2f * pf(P_ROOM), 0, (float)(n1 - 64) / 64.0f);
                DBG_NOTE(note, lvl, R_COMB);
                break;
            }
            case Q_CHORD: chord_to(n0); break;
            case Q_MODE:
                if (n0 == M_RECRUIT)
                    recruit();
                else if (n0 >= 200) {            /* (a shower: home they come) */
                    if (mode == M_FORAGE || mode == M_RECRUIT)
                        phrase(1);
                } else
                    mode_to(n0);
                break;
            case Q_SWARM:
                if (n0 == 1)
                    swarm_t = 7.0f;
                swarm_stage(n0);
                break;
            }
        }
}

void en_render(int32_t *out, uint32_t n, uint32_t gain_q12)
{
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 1.42f;   /* MASTER (3 dB under 2x: headroom) */
    static uint32_t pub;
    drain();
    g_hum = en_mix_gain(par[P_MHUM]);
    g_fly = en_mix_gain(par[P_MFLIGHT]);
    g_dance = en_mix_gain(par[P_MDANCE]);
    g_garden = en_mix_gain(par[P_MGARDEN]);
    while (n) {
        uint32_t k = n > BLK ? BLK : n, j;
        if (en_playing) {
            sec_left -= (int32_t)k;
            while (sec_left <= 0) {
                sec_left += (int32_t)EN_SR;
                world_second();
            }
            colony((int32_t)k);
        } else {                                 /* resting: the hum settles away */
            hum_env_to = 0.0f;
            hum_env_k = 1.0f - fm_expf(-(float)BLK / (2.5f * EN_SR));
        }
        hum_lift += ((mode == M_SWARM && hum_env_to > 1.0f ? 1.0f : 0.0f) - hum_lift) * 0.002f;
        pending((int32_t)k);
        clock_ms(k);
        for (j = 0; j < k; j++)
            bufl[j] = bufr[j] = rvin[j] = 0.0f;
        render_hum(k);
        render_fly(k);
        render_dance(k);
        render_garden(k);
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
