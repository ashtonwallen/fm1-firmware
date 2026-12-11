/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * LOON LAKE: ashtonwallen, 2026 */
/* The place (loon.h). One compilation unit, -O2. The command queue, the world's save and the room are GLASS HARP's
 * (by way of CAVE, FELT PIANO and AMB-1). Everything natural here is cheap: filtered noise, short resonators, a few
 * sines. No samples. */
#include "loon.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Calls", 0, 100, 50},  {"Chorus", 0, 100, 50}, {"Breeze", 0, 100, 40}, {"Pace", 0, 100, 50},
    {"Space", 0, 100, 60},  {"Echo", 0, 100, 45},   {"Tone", 0, 100, 50},   {"Width", 0, 100, 70},
    {"Night", 0, 100, 50},  {"Events", 0, 100, 50}, {"Touch", 0, 100, 70},
    {"Water", 0, 100, 66},  {"Loons", 0, 100, EN_MIX0}, {"Frogs", 0, 100, EN_MIX0}, {"Drone", 0, 100, EN_MIX0},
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
/* Night: x0.25 .. x4 the night's natural pace (dusk to dusk in two and a half hours at x1) */
static float night_rate(int v) { return fm_exp2f((float)(v - 50) * (1.0f / 25.0f)); }
void en_param_text(int i, int v, char *buf)
{
    if (i == P_NIGHT) {                          /* the pace, in percent of nature's */
        uint32_t x = (uint32_t)(night_rate(v) * 100.0f + 0.5f);
        put_s(put_u(buf, x > 100u ? (x + 5u) / 10u * 10u : x), "%");
    } else if (i == P_EVENTS && v == 0) {
        put_s(buf, "None");
    } else if (i == P_TOUCH && v == 0) {
        put_s(buf, "Off");
    } else if (i >= P_MWATER && i <= P_MDRONE) { /* the mix: in dB */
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

/* -------------------------------------------------------------- lakes --- */
/* Tuning sets: cents above the tonic, an octave's worth, none with a semitone in it. Chords: up to four tones of the
 * set (-1: none), cents above the tonic, the root first and the colour last; every chord is built from the set alone,
 * so every note of the set fits every chord. Two paths a lake: one for dusk and dawn, one for the dark hours
 * (tests/host/loon_test.c checks all of it). */
typedef struct {
    const char *name;
    int8_t v[P_NSTYLE];
    uint8_t tonic, n;                            /* degree 0 (a pitch class); notes an octave */
    int16_t cents[5];
    uint8_t npath[2];
    int16_t path[2][4][4];
    uint8_t loon_lo, loon_hi;                    /* the loons' register (MIDI) */
    uint16_t start;                              /* the clock at first, per mille of the night */
    uint8_t breeze;                              /* how windy, % */
    uint8_t peep, bull;                          /* the frogs: how many peepers, how keen the bullfrogs, % */
    uint8_t moon;                                /* a moon on a night, % */
    uint16_t echo;                               /* the lake's echo, ms */
    uint8_t chord;                               /* a chord's length, tenths of a minute at Pace 50 */
    uint8_t answer;                              /* the far loon answers, % */
    uint8_t hull;                                /* laps knock the canoe's hull, % */
    int8_t trim;                                 /* the level, half dB */
    uint16_t look;                               /* F_*: what the screen shows */
    const char *scale;
} lake_t;

#define PENT_MAJ {0, 200, 400, 700, 900}
#define PENT_MIN {0, 300, 500, 700, 1000}
/* the major pentatonic's chords: I6/9, I6, vi7, II7sus4, V6sus4 */
#define MJ_I69 {0, 400, 700, 200}
#define MJ_I6 {0, 400, 700, 900}
#define MJ_VI7 {900, 0, 400, 700}
#define MJ_II {200, 700, 900, 0}
#define MJ_V {700, 0, 200, 400}
/* the minor pentatonic's: i7, bIII6, IV7sus4, bVII6sus4 */
#define MN_I7 {0, 300, 700, 1000}
#define MN_III {300, 700, 1000, 0}
#define MN_IV {500, 1000, 0, 300}
#define MN_VII {1000, 300, 500, 700}
static const lake_t LAKES[EN_NSTYLES] = {
    /*                  Cal Cho Bre Pac Spa Ech Ton Wid Nig Evt */
    {"Cedar Strip",    {50, 50, 40, 50, 55, 45, 50, 70, 50, 50}, 2, 5, PENT_MAJ, {4, 4},
     {{MJ_I69, MJ_VI7, MJ_II, MJ_V}, {MJ_VI7, MJ_II, MJ_I6, {700, 0, 200, -1}}},
     74, 88, 40, 25, 70, 35, 70, 460, 35, 80, 70, 0, F_CANOE, "major pentatonic"},
    {"Ice-Out",        {55, 70, 45, 50, 60, 40, 60, 75, 50, 40}, 4, 5, {0, 200, 500, 700, 1000}, {4, 4},
     {{{0, 700, 200, 1000}, {1000, 200, 500, 700}, {700, 1000, 200, 500}, {500, 1000, 0, 200}},
      {{700, 1000, 200, 500}, {1000, 200, 500, 700}, {0, 700, 1000, 200}, {500, 1000, 0, 200}}},
     71, 86, 60, 40, 100, 0, 50, 420, 40, 75, 25, 0, F_ICE, "suspended pentatonic"},
    {"Jug-o-Rum",      {45, 65, 25, 45, 65, 50, 40, 70, 50, 50}, 9, 5, PENT_MIN, {4, 4},
     {{MN_I7, MN_III, MN_IV, MN_VII}, {MN_I7, MN_IV, MN_I7, MN_III}},
     69, 84, 280, 15, 35, 100, 60, 520, 40, 80, 30, 0, F_FLIES, "minor pentatonic"},
    {"Perseids",       {40, 40, 15, 55, 75, 55, 50, 80, 45, 45}, 0, 5, {0, 200, 400, 600, 900}, {4, 4},
     {{{0, 400, 900, 200}, {200, 600, 900, 0}, {900, 0, 400, -1}, {200, 600, 900, 0}},
      {{900, 0, 400, -1}, {0, 400, 900, 600}, {200, 600, 900, 0}, {0, 400, 900, 200}}},
     72, 88, 470, 10, 40, 40, 0, 580, 45, 75, 25, 0, F_METEORS, "Lydian pentatonic"},
    {"Lee Shore",      {45, 40, 75, 50, 50, 35, 55, 80, 55, 50}, 5, 5, PENT_MAJ, {4, 4},
     {{MJ_I69, MJ_V, MJ_VI7, MJ_II}, {MJ_VI7, MJ_V, MJ_II, MJ_I6}},
     72, 86, 180, 80, 30, 20, 60, 380, 30, 70, 60, 0, F_WAVES, "major pentatonic"},
    {"Pictograph",     {50, 45, 25, 45, 70, 80, 45, 75, 50, 50}, 11, 5, PENT_MIN, {4, 4},
     {{MN_I7, MN_VII, MN_IV, MN_III}, {MN_I7, MN_III, MN_I7, MN_IV}},
     70, 85, 140, 20, 50, 40, 80, 700, 45, 90, 20, 0, F_CLIFF, "minor pentatonic"},
    {"Pitcher Plant",  {45, 75, 20, 50, 60, 40, 40, 70, 50, 55}, 1, 5, {0, 300, 500, 700, 900}, {4, 4},
     {{{0, 300, 700, 900}, {500, 900, 0, 300}, {0, 300, 500, 700}, {500, 0, 300, 700}},
      {{0, 300, 700, -1}, {500, 900, 0, 300}, {0, 300, 700, 900}, {500, 0, 300, 700}}},
     68, 83, 240, 10, 90, 80, 40, 400, 40, 75, 0, 0, F_FLIES, "Dorian pentatonic"},
    {"Big Dipper",     {30, 30, 10, 60, 80, 60, 45, 80, 40, 35}, 3, 5, {0, 204, 386, 702, 884}, {4, 4},
     {{{0, 386, 702, 204}, {884, 0, 386, 702}, {204, 702, 884, 0}, {702, 0, 204, 386}},
      {{884, 0, 386, 702}, {0, 386, 702, 884}, {204, 702, 884, 0}, {884, 0, 386, 702}}},
     73, 87, 560, 5, 20, 25, 0, 600, 55, 70, 15, 0, F_DIPPER, "just pentatonic"},
    {"Thermos Lid",    {60, 40, 30, 50, 55, 45, 60, 70, 55, 45}, 7, 5, PENT_MAJ, {4, 4},
     {{MJ_I6, MJ_II, MJ_I69, MJ_V}, {MJ_VI7, MJ_I69, MJ_V, MJ_VI7}},
     74, 88, 780, 20, 40, 15, 50, 450, 35, 80, 40, 0, F_DOCK, "major pentatonic"},
    {"Woodsmoke",      {50, 55, 20, 50, 55, 45, 45, 65, 50, 50}, 10, 5, PENT_MAJ, {4, 4},
     {{MJ_I69, MJ_VI7, MJ_I6, MJ_II}, {MJ_VI7, MJ_II, MJ_I69, MJ_V}},
     70, 86, 90, 15, 60, 50, 80, 500, 40, 80, 50, 0, F_FIRE, "major pentatonic"},
    {"Spruce Gum",     {30, 30, 5, 65, 75, 60, 35, 75, 45, 30}, 8, 5, {0, 316, 498, 702, 1018}, {4, 4},
     {{{0, 316, 702, 1018}, {498, 1018, 0, 316}, {316, 702, 1018, 0}, {1018, 316, 498, 702}},
      {{0, 316, 702, 1018}, {316, 702, 1018, 0}, {498, 1018, 0, 316}, {0, 316, 702, 1018}}},
     68, 84, 400, 0, 25, 30, 100, 640, 60, 85, 10, 0, 0, "just minor"},
    {"The Narrows",    {70, 50, 35, 45, 55, 55, 55, 85, 55, 50}, 6, 5, PENT_MAJ, {4, 4},
     {{MJ_VI7, MJ_I69, MJ_II, MJ_I6}, {MJ_II, MJ_VI7, MJ_V, MJ_I69}},
     73, 87, 200, 30, 55, 35, 60, 360, 35, 95, 40, 0, F_ISLE, "major pentatonic"},
};
static const lake_t *lk(int i) { return &LAKES[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return lk(i)->name; }
const char *en_style_scale(int i) { return lk(i)->scale; }
int en_style_tonic(int i) { return lk(i)->tonic; }
int en_style_nset(int i) { return lk(i)->n; }
int en_style_set(int i, int k) { return lk(i)->cents[(k % lk(i)->n + lk(i)->n) % lk(i)->n]; }
int en_style_look(int i) { return lk(i)->look; }
void en_style_recipe(int i, int16_t *par)
{
    int k;
    for (k = 0; k < P_NSTYLE; k++)
        par[k] = lk(i)->v[k];
}
int en_cents_pc(int cents) { return ((cents + 50) / 100) % 12; }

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

/* ---- the night: where the clock is (per mille): dusk 0, the first stars 150, the moon's rising (or the dark) 350,
 * deep night 450, the hour before light 750, dawn 880, and round again */
static const uint16_t PH_AT[6] = {0, 150, 350, 450, 750, 880};
int en_phase_of(uint32_t clock)
{
    uint32_t pm = clock % EN_CYCLE / 60u;
    int i;
    for (i = 5; i > 0; i--)
        if (pm >= PH_AT[i])
            return i;
    return 0;
}
const char *en_phase_name(int ph)
{
    static const char *const N[6] = {"dusk", "first stars", "moonrise", "deep night", "before light", "dawn"};
    return N[ph < 0 || ph > 5 ? 0 : ph];
}
/* a curve over the night: eight points at 0, 1/8 .. 7/8, joined straight, round again */
static float curve(const uint8_t *c, float x)
{
    float p = x * 8.0f;
    int i = (int)p;
    float f = p - (float)i;
    i &= 7;
    return ((float)c[i] + ((float)c[(i + 1) & 7] - (float)c[i]) * f) * 0.01f;
}
static const uint8_t C_LIGHT[8] = {55, 10, 0, 0, 0, 0, 8, 70};          /* the sky's light */
static const uint8_t C_LOONS[8] = {100, 95, 70, 55, 55, 50, 70, 100};   /* how keen the loons are */
static const uint8_t C_PEEP[8] = {45, 100, 95, 70, 55, 40, 25, 15};     /* the peepers */
static const uint8_t C_BULL[8] = {15, 45, 80, 100, 95, 75, 35, 15};     /* the bullfrogs */
float en_light_at(uint32_t clock) { return curve(C_LIGHT, (float)(clock % EN_CYCLE) * (1.0f / (float)EN_CYCLE)); }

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
volatile uint8_t en_playing, en_style_i, en_chord_pc, en_chord_n, en_phase, en_voices, en_calling;
volatile float en_light, en_moon, en_breeze, en_lap, en_bull, en_hush, en_vu_l, en_vu_r;
volatile float en_loon[EN_NLOON], en_peep[EN_NPEEP];
volatile int16_t en_chord_t[4];
volatile uint32_t en_slap_ms, en_now_ms, en_last_note_ms, en_notes_played, en_chords;
#ifdef EN_HOST
void (*en_dbg_note)(uint32_t ms, int cents, float vel, int role);
void (*en_dbg_chord)(uint32_t ms, const int16_t *tones, int n);
void (*en_dbg_event)(uint32_t ms, int kind, const char *what);
#define DBG_EVENT(k, s)                                                                                           \
    do {                                                                                                           \
        if (en_dbg_event)                                                                                          \
            en_dbg_event(en_now_ms, (k), (s));                                                                     \
    } while (0)
#define DBG_NOTE(c, v, r)                                                                                          \
    do {                                                                                                           \
        if (en_dbg_note)                                                                                           \
            en_dbg_note(en_now_ms, (c), (v), (r));                                                                 \
    } while (0)
#else
#define DBG_EVENT(k, s) ((void)0)
#define DBG_NOTE(c, v, r) ((void)0)
#endif

static int16_t par[P_NPARAMS];
static int style_i;
static en_world_t W;                             /* the world playing (the render's) */
static en_world_t WP;                            /* its copy for the UI */
static volatile uint32_t wp_seq;
static uint32_t rng = 0x9E3779B9u, n1 = 0x2545F491u, n2 = 0x1B873593u, n3 = 0x68E31DA4u;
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
static inline float ctof(float cents) { return 440.0f * fm_exp2f((cents - 6900.0f) * (1.0f / 1200.0f)); }
static inline float onepole(float fc) { return 1.0f - fm_expf(-FM_TWO_PI * fc / EN_SR); }
static inline float blk_k(float sec) { return 1.0f - fm_expf(-64.0f / (fm_maxf(sec, 0.002f) * EN_SR)); }

#define BLK 64
static float bufl[BLK], bufr[BLK], rvin[BLK], ecin[BLK];
static float g_water, g_loons, g_frogs, g_drone;   /* the mix, as gains */
static float trim = 1.0f;

/* ------------------------------------------------------------- harmony --- */
static int16_t ch_t[4];
static int ch_n;
static int tonic100(void) { return lk(style_i)->tonic * 100; }
/* a pitch (cents above MIDI 0) as a tone of the chord: 0 the root .. n-1, else -1 */
static int tone_of(int cents)
{
    int k, rel = ((cents - tonic100()) % 1200 + 1200) % 1200;
    for (k = 0; k < ch_n; k++) {
        int d = rel - ch_t[k];
        d = d < 0 ? -d : d;
        if (d < 20 || d > 1180)
            return k;
    }
    return -1;
}
/* tone k of the chord in the octave from lo (cents above MIDI 0) up */
static int tone_at(int k, int lo)
{
    int c = tonic100() + ch_t[k % ch_n];
    while (c < lo)
        c += 1200;
    while (c >= lo + 1200)
        c -= 1200;
    return c;
}
static void chord_take(void)                     /* the world's chord into play */
{
    const lake_t *t = lk(style_i);
    int p = W.path & 1, k;
    const int16_t *c = t->path[p][W.chord % t->npath[p]];
    ch_n = 0;
    for (k = 0; k < 4; k++)
        if (c[k] >= 0)
            ch_t[ch_n++] = c[k];
    for (k = 0; k < 4; k++)
        en_chord_t[k] = (int16_t)(k < ch_n ? ch_t[k] : -1);
    en_chord_n = (uint8_t)ch_n;
    en_chord_pc = (uint8_t)en_cents_pc(tonic100() + ch_t[0]);
}

/* ------------------------------------------------------------- the drone --- */
/* A voice a note: a sine and its octave, swelling and breathing, its level beating slowly and differently left and
 * right (two detuned strings, as heard from across the water). The root low in the middle; the others above, spread. */
#define NDRONE 7
typedef struct {
    float ph, inc, bph, binc, lph, linc;
    float amp, at, ak;
    float gl, gr;
    int16_t cents;
    uint8_t on, bass;
} dv_t;
static dv_t dv[NDRONE];

static void drone_start(int c, int bass, float lvl)
{
    int i, best = -1;
    float lo = 1e9f;
    dv_t *v;
    for (i = 0; i < NDRONE; i++)                 /* a free voice, else the quietest fading one */
        if (!dv[i].on) {
            best = i;
            break;
        } else if (dv[i].at == 0.0f && dv[i].amp < lo) {
            lo = dv[i].amp;
            best = i;
        }
    if (best < 0)
        return;
    v = &dv[best];
    v->cents = (int16_t)c;
    v->inc = ctof((float)c) / EN_SR;
    v->binc = (0.11f + 0.12f * frand()) * (float)BLK / EN_SR;
    v->linc = (0.025f + 0.04f * frand()) * (float)BLK / EN_SR;
    v->lph = frand();
    v->bph = frand();
    if (!v->on)
        v->amp = 0.0f;
    v->at = lvl;
    v->ak = blk_k(3.2f);
    v->bass = (uint8_t)bass;
    {
        float p = bass ? 0.0f : ((float)((c / 100) % 5) - 2.0f) * 0.22f * (0.3f + 0.7f * pf(P_WIDTH));
        v->gl = 1.0f - p;
        v->gr = 1.0f + p;
    }
    v->on = 1;
    en_notes_played++;
    en_last_note_ms = en_now_ms;
    DBG_NOTE(c, lvl, bass ? R_BASS : R_DRONE);
}

/* the drone onto the chord: the root low, n voices above (common tones held), the rest let go */
static void drone_voice(void)
{
    int want[6], nw = 0, i, k, n = 3;
    int bass = tone_at(0, 3600);
    float lt = en_light;
    if (en_phase == PH_BEFORE)
        n = 2;
    if (en_moon > 0.25f)
        n = 4;
    want[nw++] = bass;
    {                                            /* the upper voices: chord tones E3..A4, spread, held ones first */
        int cand[16], nc = 0, chosen = 0, c, used = 0;
        for (k = 0; k < ch_n; k++)
            for (c = tone_at(k, 5200); c <= 6900; c += 1200)
                cand[nc++] = c;
        while (chosen < n && nc) {
            int bi = -1;
            float bs = -1e9f;
            for (i = 0; i < nc; i++) {
                int j, ok = !(used >> i & 1), held = 0;
                float s;
                for (j = 1; j < nw && ok; j++) {
                    int d = cand[i] - want[j];
                    if ((d < 0 ? -d : d) < 250)
                        ok = 0;
                }
                if (!ok)
                    continue;
                for (j = 0; j < NDRONE; j++)
                    if (dv[j].on && dv[j].at > 0.0f && dv[j].cents == cand[i])
                        held = 1;
                s = (held ? 3.0f : 0.0f) - (float)(cand[i] > 6000 ? cand[i] - 6000 : 6000 - cand[i]) * 0.002f +
                    (tone_of(cand[i]) == ch_n - 1 && ch_n > 3 ? -0.6f + 0.8f * lt : 0.0f) + 0.4f * frand();
                if (s > bs) {
                    bs = s;
                    bi = i;
                }
            }
            if (bi < 0)
                break;
            used |= 1 << bi;
            want[nw++] = cand[bi];
            chosen++;
        }
    }
    for (i = 0; i < NDRONE; i++) {               /* let go what the chord doesn't hold */
        int keep = 0;
        if (!dv[i].on || dv[i].at == 0.0f)
            continue;
        for (k = 0; k < nw; k++)
            if (dv[i].cents == want[k])
                keep = 1;
        if (!keep) {
            dv[i].at = 0.0f;
            dv[i].ak = blk_k(4.5f);
        }
    }
    for (k = 0; k < nw; k++) {                   /* and take up the new */
        int have = 0;
        for (i = 0; i < NDRONE; i++)
            if (dv[i].on && dv[i].at > 0.0f && dv[i].cents == want[k])
                have = 1;
        if (!have)
            drone_start(want[k], k == 0, k == 0 ? 0.021f : 0.011f);
    }
}

/* ------------------------------------------------------------- the loons --- */
/* A call: a curated shape, its notes steps through the chord's tones in the loons' register, so every held note is a
 * tone of the chord and the glides between them are the loon's own. Wails (two or three notes, the high one held
 * with vibrato), tremolos (the loon's laugh, a quick warble on a tone), yodels (rising, a two-note figure again and
 * again), hoots (short and soft). */
enum { MOD_PLAIN, MOD_VIB, MOD_TREM, MOD_REST };
enum { CT_WAIL, CT_TREM, CT_YODEL, CT_HOOT };
typedef struct {
    int8_t step;
    uint8_t dur;                                 /* tenths of a second */
    uint8_t mod, lvl;
} seg_t;
typedef struct {
    uint8_t type, n;
    seg_t s[8];
} shape_t;
#define P_ MOD_PLAIN
#define V_ MOD_VIB
#define T_ MOD_TREM
#define R_ MOD_REST
static const shape_t SHAPES[] = {
    {CT_WAIL, 3, {{0, 10, V_, 80}, {1, 19, V_, 100}, {0, 11, P_, 70}}},
    {CT_WAIL, 3, {{0, 9, P_, 80}, {2, 23, V_, 100}, {1, 12, V_, 75}}},
    {CT_WAIL, 4, {{0, 10, P_, 80}, {1, 7, P_, 90}, {2, 21, V_, 100}, {1, 9, P_, 70}}},
    {CT_WAIL, 1, {{0, 26, V_, 100}}},
    {CT_WAIL, 2, {{1, 11, P_, 90}, {0, 22, V_, 100}}},
    {CT_WAIL, 3, {{0, 10, P_, 85}, {3, 20, V_, 100}, {2, 10, P_, 75}}},
    {CT_TREM, 1, {{0, 16, T_, 90}}},
    {CT_TREM, 2, {{0, 8, T_, 85}, {1, 11, T_, 100}}},
    {CT_TREM, 3, {{0, 8, T_, 85}, {0, 3, R_, 0}, {0, 9, T_, 95}}},
    {CT_YODEL, 8, {{0, 5, P_, 80}, {1, 9, V_, 100}, {0, 2, P_, 80}, {1, 6, P_, 95}, {0, 2, P_, 80}, {1, 6, P_, 95},
                   {0, 2, P_, 80}, {2, 12, V_, 100}}},
    {CT_HOOT, 1, {{0, 4, P_, 60}}},
    {CT_HOOT, 3, {{0, 3, P_, 60}, {0, 2, R_, 0}, {1, 4, P_, 55}}},
};
#define NSHAPE (int)(sizeof SHAPES / sizeof SHAPES[0])
/* which calls, as the night goes (dusk, stars, moonrise, deep, before light, dawn): wail, tremolo, yodel, hoot */
static const uint8_t CALL_W[6][4] = {{60, 15, 5, 20}, {55, 15, 20, 10}, {50, 15, 25, 10},
                                      {50, 15, 25, 10}, {45, 20, 10, 25}, {30, 40, 5, 25}};

typedef struct {
    float ph, cents, tc, gk;                     /* phase; pitch now and where it heads (cents), glide a block */
    float amp, at, ak, dip;
    float vph, vinc, vd, vdt;                    /* vibrato */
    float tph, tinc, td, tdt;                    /* tremolo */
    float inc0, a0;                              /* the last block's end */
    float lp, lpa, hp;                           /* the far loon's darkness; the breath */
    float gl, gr, rv, ec, lvl;
    int32_t left;                                /* samples left in this segment */
    int16_t note[8];
    uint8_t mod[8], slvl[8], dur[8];
    uint8_t n, si, on, held, role;
} lv_t;
static lv_t lv[EN_NLOON];

/* the chord's tones in the loons' register, low to high */
static int ct_list(int *ct)
{
    const lake_t *t = lk(style_i);
    int n = 0, k, c, i, j;
    for (k = 0; k < ch_n; k++)
        for (c = tone_at(k, t->loon_lo * 100); c <= t->loon_hi * 100; c += 1200)
            ct[n++] = c;
    for (i = 1; i < n; i++)
        for (j = i; j > 0 && ct[j] < ct[j - 1]; j--) {
            int x = ct[j];
            ct[j] = ct[j - 1];
            ct[j - 1] = x;
        }
    return n;
}

static void loon_pan(int i)
{
    lv_t *v = &lv[i];
    float w = 0.3f + 0.7f * pf(P_WIDTH), p = i == 0 ? -0.3f : i == 1 ? 0.55f : -0.65f;
    p *= w;
    v->gl = 1.0f - p;
    v->gr = 1.0f + p;
}

/* loon i sings: the notes are set; off it goes from a scoop below the first */
static void loon_go(int i, float lvl, int role)
{
    lv_t *v = &lv[i];
    if (!v->n)
        return;
    if (!v->on || v->amp < 1e-4f) {
        v->cents = (float)v->note[0] - 150.0f;
        v->ph = 0.0f;
        v->amp = 0.0f;
        v->vd = v->td = 0.0f;
        v->inc0 = ctof(v->cents) / EN_SR;
        v->a0 = 0.0f;
    }
    v->on = 1;
    v->si = 0;
    v->lvl = lvl;
    v->role = (uint8_t)role;
    v->tc = (float)v->note[0];
    v->gk = blk_k(0.07f);
    v->at = v->mod[0] == MOD_REST ? 0.0f : lvl * (float)v->slvl[0] * 0.01f;
    v->ak = blk_k(0.09f);
    v->dip = 0.0f;
    v->vdt = v->mod[0] == MOD_VIB ? 1.0f : 0.0f;
    v->tdt = v->mod[0] == MOD_TREM ? 1.0f : 0.0f;
    v->left = (int32_t)((float)v->dur[0] * 0.1f * EN_SR);
    v->vinc = (5.0f + 0.7f * frand()) * (float)BLK / EN_SR;
    v->tinc = (9.0f + 1.6f * frand()) * (float)BLK / EN_SR;
    v->lpa = i == 1 ? onepole(1400.0f + 900.0f * pf(P_TONE)) : 1.0f;
    v->rv = i == 1 ? 0.75f : i == 2 ? 0.3f : 0.32f;
    v->ec = i == 1 ? 0.5f : i == 2 ? 0.25f : 0.2f;
    loon_pan(i);
    en_notes_played++;
    en_last_note_ms = en_now_ms;
    DBG_NOTE(v->note[0], lvl, role);
}

/* a call of shape s on loon i, from the chord tone at index a of ct; cadence: the last held note a root or a third */
static int call_fit(int s, int nct, int *lo, int *hi)
{
    int k, mn = 0, mx = 0;
    for (k = 0; k < SHAPES[s].n; k++) {
        mn = SHAPES[s].s[k].step < mn ? SHAPES[s].s[k].step : mn;
        mx = SHAPES[s].s[k].step > mx ? SHAPES[s].s[k].step : mx;
    }
    *lo = -mn;
    *hi = nct - 1 - mx;
    return *hi >= *lo;
}
static int last_held(int s)                      /* the shape's last sung step */
{
    int k;
    for (k = SHAPES[s].n - 1; k > 0; k--)
        if (SHAPES[s].s[k].mod != MOD_REST)
            break;
    return SHAPES[s].s[k].step;
}
static float call_len(int s)
{
    int k;
    float t = 0.0f;
    for (k = 0; k < SHAPES[s].n; k++)
        t += (float)SHAPES[s].s[k].dur * 0.1f;
    return t;
}
/* the notes of a call into loon i; near: the pitch (cents) it should start near; returns its last held note */
static int call_set(int i, int s, int near, int cadence)
{
    int ct[16], nct = ct_list(ct), lo, hi, a, k, best = -1, bd = 1 << 30;
    lv_t *v = &lv[i];
    v->n = 0;
    if (!call_fit(s, nct, &lo, &hi))
        return 0;
    for (a = lo; a <= hi; a++) {                 /* the anchor nearest where the singing was */
        int d = ct[a] - near, last = ct[a + last_held(s)], to = tone_of(last);
        d = d < 0 ? -d : d;
        if (cadence && !(to == 0 || to == 1))    /* (to end on the root or the next tone up) */
            d += 2000;
        d += irand(250);
        if (d < bd) {
            bd = d;
            best = a;
        }
    }
    a = best;
    for (k = 0; k < SHAPES[s].n; k++) {
        v->note[k] = (int16_t)ct[a + SHAPES[s].s[k].step];
        v->mod[k] = SHAPES[s].s[k].mod;
        v->slvl[k] = SHAPES[s].s[k].lvl;
        v->dur[k] = SHAPES[s].s[k].dur;
    }
    v->n = SHAPES[s].n;
    v->held = 0;
    return ct[a + last_held(s)];
}

static int pick_shape(int type)
{
    int k, n = 0, pick;
    for (k = 0; k < NSHAPE; k++)
        n += SHAPES[k].type == type;
    pick = irand(n);
    for (k = 0; k < NSHAPE; k++)
        if (SHAPES[k].type == type && pick-- == 0)
            return k;
    return 0;
}
static int pick_type(void)
{
    const uint8_t *w = CALL_W[en_phase % 6];
    int r = irand(w[0] + w[1] + w[2] + w[3]), k;
    for (k = 0; k < 3; k++) {
        if (r < w[k])
            return k;
        r -= w[k];
    }
    return 3;
}

/* the exchanges: jobs (a call on a loon after a wait). An exchange is planned whole as it begins, on one chord: the
 * chord waits for the loons to finish */
#define NJOB 8
static struct {
    int32_t wait;
    uint8_t loon, shape, cadence, used;
    float lvl;
} job[NJOB];
static int sing_last;                            /* where the singing was: a pitch (cents) */
static int32_t call_left;                        /* samples to the next exchange */

static void job_add(float sec, int loon, int shape, int cadence, float lvl)
{
    int i;
    for (i = 0; i < NJOB; i++)
        if (!job[i].used) {
            job[i].used = 1;
            job[i].wait = (int32_t)(sec * EN_SR);
            job[i].loon = (uint8_t)loon;
            job[i].shape = (uint8_t)shape;
            job[i].cadence = (uint8_t)cadence;
            job[i].lvl = lvl;
            return;
        }
}
static int jobs_pending(void)
{
    int i;
    for (i = 0; i < NJOB; i++)
        if (job[i].used)
            return 1;
    return 0;
}

#define LOON_NEAR 0.15f
#define LOON_FAR 0.085f
/* an exchange: the near loon calls, the far one answers (mostly the same kind of call, a little lower or higher),
 * and now and then the near one has the last word, ending on a root or a third */
static void exchange(void)
{
    const lake_t *t = lk(style_i);
    int type = pick_type(), s1 = pick_shape(type), s2, s3, reply = frand() < 0.3f;
    float t1 = call_len(s1), at;
    s2 = frand() < 0.7f ? pick_shape(type) : pick_shape(CT_WAIL);
    job_add(0.0f, 0, s1, 0, LOON_NEAR * (0.85f + 0.2f * frand()));
    at = t1 + 1.4f + 2.6f * frand();
    if (frand() * 100.0f < (float)t->answer) {
        job_add(at, 1, s2, !reply, LOON_FAR * (0.85f + 0.25f * frand()));
        at += call_len(s2) + 1.2f + 2.0f * frand();
        if (reply) {
            s3 = frand() < 0.5f ? pick_shape(CT_HOOT) : (frand() < 0.5f ? 3 : 4);
            job_add(at, 0, s3, 1, LOON_NEAR * 0.8f);
        }
    }
    W.calls++;
    DBG_EVENT(EV_NONE, "the loons");
}
/* a loon chorus: three loons trading tremolos and wails for a while */
static void loon_chorus(void)
{
    static const uint8_t WHO[7] = {0, 1, 2, 0, 1, 2, 0};
    float at = 0.0f;
    int k;
    for (k = 0; k < 7; k++) {
        int type = k == 6 ? CT_WAIL : (k & 1) ? CT_WAIL : CT_TREM, s = pick_shape(type);
        job_add(at, WHO[k], s, k == 6, WHO[k] == 1 ? LOON_FAR : LOON_NEAR * (WHO[k] == 2 ? 0.55f : 0.9f));
        at += call_len(s) * (0.45f + 0.3f * frand()) + 0.3f;
    }
    W.choruses++;
    DBG_EVENT(EV_CHORUS, "a loon chorus");
}

static uint8_t key_note;                         /* the key holding loon 2 (0 none) */
static void jobs_run(int32_t k)
{
    int i;
    for (i = 0; i < NJOB; i++)
        if (job[i].used) {
            int l = job[i].loon;
            job[i].wait -= k;
            if (job[i].wait > 0)
                continue;
            if (l == 2 && key_note) {            /* (the keys have that loon) */
                job[i].used = 0;
                continue;
            }
            if (lv[l].on && lv[l].at > 0.0f) {   /* still singing: a little later */
                job[i].wait = (int32_t)(0.25f * EN_SR);
                continue;
            }
            job[i].used = 0;
            {
                int last = call_set(l, job[i].shape, sing_last ? sing_last : lk(style_i)->loon_lo * 100 + 600,
                                    job[i].cadence);
                if (last) {
                    sing_last = last;
                    loon_go(l, job[i].lvl, l == 1 ? R_FAR : R_LOON);
                }
            }
        }
}

/* the keys: loon 2 wails the set's note nearest the key, the key's octave moved into the loons' register */
static void key(int note, int vel)
{
    const lake_t *t = lk(style_i);
    lv_t *v = &lv[2];
    int n = note & 127, k, best = 0, bd = 1 << 30, c;
    if (!vel) {
        if (key_note == (uint8_t)(n + 1) && v->on) {
            v->at = 0.0f;
            v->ak = blk_k(0.35f);
            v->held = 0;
            key_note = 0;
            if (!jobs_pending())                 /* the far loon answers */
                job_add(1.8f + 1.5f * frand(), 1, frand() < 0.6f ? 3 : 4, 1, LOON_FAR);
        }
        return;
    }
    if (par[P_TOUCH] == 0)
        return;
    while (n < t->loon_lo - 2)
        n += 12;
    while (n > t->loon_hi + 4)
        n -= 12;
    for (k = 0; k < t->n * 3; k++) {             /* the nearest note of the set */
        int d;
        c = t->tonic * 100 + (k / t->n - 1) * 1200 + t->cents[k % t->n] + (n / 12) * 1200;
        d = c - n * 100;
        d = d < 0 ? -d : d;
        if (d < bd) {
            bd = d;
            best = c;
        }
    }
    for (k = 0; k < NJOB; k++)                   /* the keys take that loon */
        if (job[k].used && job[k].loon == 2)
            job[k].used = 0;
    v->note[0] = (int16_t)best;
    v->mod[0] = MOD_VIB;
    v->slvl[0] = 100;
    v->dur[0] = 255;
    v->n = 1;
    key_note = (uint8_t)((note & 127) + 1);
    loon_go(2, (0.06f + 0.12f * pf(P_TOUCH)) * (0.6f + 0.4f * (float)vel / 127.0f), R_KEY);
    v->held = 1;
    sing_last = best;
}

/* a block of loon i: segments, glides, vibrato, tremolo, level; returns 1 while it sounds */
static float lb[BLK];
static int loon_block(int i, uint32_t n)
{
    lv_t *v = &lv[i];
    uint32_t j;
    float c, inc1, a1, dinc, da, ph, lp, lpa, hp, br, tone = pf(P_TONE);
    if (!v->on)
        return 0;
    if (v->left > 0 && !v->held)
        v->left -= (int32_t)n;
    if (v->left <= 0 && !v->held && v->at > 0.0f) {   /* the next segment, or the end */
        if (v->si + 1 < v->n) {
            int s = ++v->si;
            float dur = (float)v->dur[s] * 0.1f;
            if (v->mod[s] != MOD_REST && v->note[s] != (int16_t)v->tc) {
                v->tc = (float)v->note[s];
                v->gk = blk_k(fm_minf(0.06f, dur * 0.12f));
                v->dip = 0.3f;                   /* the loon's break between notes */
                DBG_NOTE(v->note[s], v->lvl * (float)v->slvl[s] * 0.01f, v->role);
            }
            v->at = v->mod[s] == MOD_REST ? 1e-6f : v->lvl * (float)v->slvl[s] * 0.01f;
            v->ak = blk_k(v->mod[s] == MOD_REST ? 0.03f : 0.08f);
            v->vdt = v->mod[s] == MOD_VIB ? 1.0f : 0.0f;
            v->tdt = v->mod[s] == MOD_TREM ? 1.0f : 0.0f;
            v->left = (int32_t)(dur * EN_SR);
        } else {
            v->at = 0.0f;
            v->ak = blk_k(0.3f);
        }
    }
    v->cents += (v->tc - v->cents) * v->gk;
    v->amp += (v->at - v->amp) * v->ak;
    v->dip *= 0.93f;
    v->vd += (v->vdt * (i == 1 ? 12.0f : 17.0f) - v->vd) * blk_k(0.7f);
    v->td += (v->tdt - v->td) * blk_k(0.05f);
    v->vph = wrap1(v->vph + v->vinc);
    v->tph = wrap1(v->tph + v->tinc);
    {
        float ts = sn(v->tph);
        c = v->cents + v->vd * sn(v->vph) + v->td * 28.0f * ts;
        a1 = v->amp * (1.0f - v->dip) * (1.0f - 0.6f * v->td * (0.5f + 0.5f * ts));
    }
    if (v->at == 0.0f && v->amp < 2e-5f) {
        v->on = 0;
        v->amp = 0.0f;
        en_loon[i] = 0.0f;
        return 0;
    }
    en_loon[i] = fm_minf(v->amp * 9.0f, 1.0f);
    inc1 = ctof(c) * (1.0f / EN_SR);
    dinc = (inc1 - v->inc0) / (float)n;
    da = (a1 - v->a0) / (float)n;
    ph = v->ph, lp = v->lp, lpa = v->lpa, hp = v->hp;
    br = (0.25f + 0.5f * tone) * (0.55f + 0.45f * fm_minf(v->amp * 7.0f, 1.0f));
    {
        float inc = v->inc0, a = v->a0, b2 = 0.3f * br, b3 = 0.11f * br;
        for (j = 0; j < n; j++) {
            float ph2, ph3, s, z;
            ph = wrap1(ph + inc);
            ph2 = ph + ph;
            ph2 = ph2 >= 1.0f ? ph2 - 1.0f : ph2;
            ph3 = ph2 + ph;
            ph3 = ph3 >= 1.0f ? ph3 - 1.0f : ph3;
            s = sn(ph) + b2 * sn(ph2) + b3 * sn(ph3);
            z = noise(&n3);                      /* a little breath */
            hp += (z - hp) * 0.25f;
            s += (z - hp) * 0.05f;
            lp += (s - lp) * lpa;
            lb[j] = lp * a;
            inc += dinc;
            a += da;
        }
    }
    v->ph = ph, v->lp = lp, v->hp = hp;
    v->inc0 = inc1;
    v->a0 = a1;
    return 1;
}

/* ------------------------------------------------------------- the frogs --- */
/* Spring peepers: each on its own period (the lake's own, a little longer for each frog), so the chorus drifts in and
 * out of step; each peep a short rising whistle onto a tone of the chord, high up. They call in bouts. */
typedef struct {
    float ph, inc0, inc1, amp, lvl, gl, gr;
    int32_t t, len, left, period, bout;
    uint8_t on, calling, tone;
} pp_t;
static pp_t pp[EN_NPEEP];
static int32_t peep_base;

/* bullfrogs: two frogs, low buzzing calls in bouts, on the chord's root and its next tone */
typedef struct {
    float ph, inc, inc1, amp, at, y1, y2, c1, c2, lp, gl, gr;
    int32_t t, len;
    uint8_t on;
} bf_t;
static bf_t bf[2];
static int32_t bull_left, bull_gap;
static int bull_calls, bull_frog;

static float act_peep, act_bull, act_loon;       /* how keen, now (the night, the lake, the knob, the hush) */

static void peep(int i)
{
    pp_t *p = &pp[i];
    int c = tone_at(p->tone % ch_n, 9700);
    float f = ctof((float)c);
    p->inc1 = f / EN_SR;
    p->inc0 = ctof((float)c - 140.0f - 40.0f * frand()) / EN_SR;
    p->t = 0;
    p->len = (int32_t)((0.1f + 0.04f * frand()) * EN_SR);
    p->amp = p->lvl * (0.75f + 0.25f * frand()) * (0.55f + 0.45f * act_peep);
    p->on = 1;
    DBG_NOTE(c, p->amp, R_PEEP);
}
static void frogs_tick(int32_t k)
{
    int i, nact = (int)(1.5f + 8.5f * act_peep);
    for (i = 0; i < EN_NPEEP; i++) {
        pp_t *p = &pp[i];
        p->bout -= k;
        if (p->bout <= 0) {                      /* a bout begins or ends */
            p->calling = (uint8_t)(i < nact && frand() < 0.35f + 0.6f * act_peep);
            p->bout = (int32_t)((p->calling ? 15.0f + 50.0f * frand() : 4.0f + 25.0f * frand()) * EN_SR);
        }
        p->left -= k;
        if (p->left <= 0) {
            p->left += p->period;
            if (p->calling && i < nact && act_peep > 0.02f)
                peep(i);
        }
    }
    if (bull_calls > 0) {                        /* a bout going: the next call */
        bull_gap -= k;
        if (bull_gap <= 0) {
            bf_t *b = &bf[bull_frog];
            int c = tone_at(bull_frog ? (ch_n > 2 ? 2 : 1) : 0, 4100);
            float f = ctof((float)c);
            b->inc1 = f / EN_SR;
            b->inc = ctof((float)c + 45.0f) / EN_SR;
            b->t = 0;
            b->len = (int32_t)((0.55f + 0.25f * frand()) * EN_SR);
            b->at = 0.05f * (0.7f + 0.3f * frand()) * (bull_frog ? 0.7f : 1.0f);
            {
                float fc = f * 2.6f, r = 0.985f, w = FM_TWO_PI * fc / EN_SR;
                b->c1 = 2.0f * r * fm_cosf(w);
                b->c2 = r * r;
            }
            b->on = 1;
            bull_calls--;
            bull_gap = (int32_t)((0.95f + 0.4f * frand()) * EN_SR);
            en_notes_played++;
            en_last_note_ms = en_now_ms;
            DBG_NOTE(c, b->at, R_BULL);
        }
    } else {
        bull_left -= k;
        if (bull_left <= 0) {
            float a = act_bull;
            bull_left = (int32_t)((18.0f + 50.0f * frand()) / fm_maxf(a, 0.08f) * EN_SR);
            if (a > 0.05f && frand() < a * 1.3f) {
                bull_calls = 2 + irand(3 + (int)(a * 2.0f));
                bull_frog = frand() < 0.3f ? 1 : 0;
                bull_gap = 0;
            }
        }
    }
}

/* -------------------------------------------------------------- the water --- */
/* The lapping: one noise each side, through a band for the slosh and a higher one for the trickle after it, swelled
 * by laps that come every few seconds (more, and bigger, in a breeze). The breeze: low noise, gusting. The hull's
 * knock (two resonators on the chord's root), a fish rising now and then, a beaver's slap rarely. */
static float lapT_l, lapT_r, lapE_l, lapE_r, trT, trE, tr_g;
static int32_t lap_left, tr_wait, plip_left;
static float tr_amt;
static float sA_l, sB_l, sA_r, sB_r, hA_l, hB_l, hA_r, hB_r, w1, w2, gust, gust_to, ws_g, wt_g;
static int32_t gust_left;
typedef struct {
    float y1[2], y2[2], c[2], r2[2], in[2], ex, exk, exlp, lvl, rb, gl, gr;
    uint8_t on;
} kn_t;
static kn_t kn[2];
static struct {
    float ph, inc, k, amp, ad, env, gl, gr;
    uint8_t on;
} pl;
static struct {
    float y1, y2, c, r2, sp, spk, splp, sp2, gl, gr;
    int32_t t;
    uint8_t on;
} bv;
static float hushf;                              /* the frogs hushed by a slap */
static float water_g;                            /* the bed's fade in and out (playing, resting) */

static void knock(float a)
{
    kn_t *v = kn[0].on && !kn[1].on ? &kn[1] : &kn[0];
    int c = tone_at(frand() < 0.65f ? 0 : (ch_n > 2 ? 2 : 1), 4300), m;
    float dec = 0.1f + 0.16f * frand();          /* (each knock its own: the hull struck in another place) */
    static const float RAT[2] = {1.0f, 2.0f}, AMP[2] = {1.0f, 0.4f};
    for (m = 0; m < 2; m++) {
        float f = ctof((float)c) * RAT[m], r = fm_expf(-6.9078f / (dec * (m ? 0.55f : 1.0f) * EN_SR));
        float w = FM_TWO_PI * f / EN_SR, s = fm_sinf(w * 0.5f);
        v->c[m] = 2.0f * r * (1.0f - 2.0f * s * s);
        v->r2[m] = r * r;
        v->in[m] = AMP[m] * (1.0f - r) * 2.0f * fm_sinf(w) * 3.0f;   /* (driven by a soft burst of water noise, never an impulse) */
        v->y1[m] = v->y2[m] = 0.0f;
    }
    v->ex = a * (0.6f + 0.4f * frand());
    v->exk = fm_expf(-1.0f / ((0.006f + 0.01f * frand()) * EN_SR));
    v->exlp = 0.0f;
    v->lvl = a;
    v->rb = fm_expf(-6.9078f * (float)BLK / ((dec + 0.05f) * EN_SR));
    {
        float p = (frand() - 0.5f) * 0.6f;
        v->gl = 1.0f - p;
        v->gr = 1.0f + p;
    }
    v->on = 1;
    DBG_NOTE(c, a, R_KNOCK);
}

static void water_tick(int32_t k)
{
    float b = en_breeze;
    lap_left -= k;
    if (lap_left <= 0) {                         /* a lap */
        float a = (0.45f + 0.55f * frand()) * (0.35f + 0.65f * b), p = (frand() - 0.5f) * 1.4f;
        lapT_l += a * (1.0f - p) * 0.5f;
        lapT_r += a * (1.0f + p) * 0.5f;
        tr_wait = (int32_t)((0.2f + 0.2f * frand()) * EN_SR);
        tr_amt = a;
        lap_left = (int32_t)((1.3f + 2.4f * frand()) * (1.5f - 0.8f * b) * EN_SR);
        if (frand() * 100.0f < (float)lk(style_i)->hull * 0.12f * (0.3f + 0.7f * b))
            knock(0.035f * a);
    }
    if (tr_wait > 0) {
        tr_wait -= k;
        if (tr_wait <= 0)
            trT += tr_amt * 0.8f;
    }
    plip_left -= k;
    if (plip_left <= 0) {                        /* a fish rising, a drip off the paddle */
        plip_left = (int32_t)((6.0f + 28.0f * frand()) * EN_SR);
        if (!pl.on) {
            float p = (frand() - 0.5f) * 1.2f;
            pl.inc = (520.0f + 400.0f * frand()) / EN_SR;
            pl.k = fm_exp2f(1.0f / (0.03f * EN_SR));   /* (a bubble's note rises) */
            pl.amp = 0.012f + 0.012f * frand();
            pl.ad = fm_expf(-1.0f / ((0.025f + 0.04f * frand()) * EN_SR));
            pl.env = 0.0f;   /* (a soft start: a bubble, not a click) */
            pl.ph = 0.0f;
            pl.gl = 1.0f - p;
            pl.gr = 1.0f + p;
            pl.on = 1;
        }
    }
    gust_left -= k;
    if (gust_left <= 0) {                        /* the breeze's gusts */
        gust_to = 0.4f + 0.6f * frand() * frand() + 0.3f * frand();
        gust_left = (int32_t)((1.5f + 4.0f * frand()) * EN_SR);
    }
}

static void beaver(void)
{
    float f = 68.0f, r = fm_expf(-6.9078f / (0.38f * EN_SR)), w = FM_TWO_PI * f / EN_SR, p = (frand() - 0.5f) * 1.2f;
    bv.c = 2.0f * r * fm_cosf(w);
    bv.r2 = r * r;
    bv.y1 = 0.16f * fm_sinf(w);
    bv.y2 = 0.0f;
    bv.sp = 0.16f;
    bv.spk = fm_expf(-1.0f / (0.25f * EN_SR));
    bv.sp2 = 0.0f;
    bv.t = 0;
    bv.gl = 1.0f - p;
    bv.gr = 1.0f + p;
    bv.on = 1;
    en_slap_ms = en_now_ms ? en_now_ms : 1u;
    hushf = 1.0f;
    en_hush = 1.0f;
    W.beavers++;
    DBG_EVENT(EV_BEAVER, "a beaver's slap");
}

/* ------------------------------------------------------------- the world --- */
void en_world_fresh(int style, en_world_t *w)
{
    const lake_t *t = lk(style);
    int i;
    for (i = 0; i < (int)sizeof *w; i++)
        ((uint8_t *)w)[i] = 0;
    w->magic = EN_WORLD_MAGIC;
    w->style = (uint8_t)style;
    w->rng = en_hash(0x4C4F4F4Eu, (uint32_t)style);
    w->clock = (uint16_t)(t->start * 60u);
    w->moonrise = (uint16_t)(wrand(w, 100) < t->moon ? 21000 + wrand(w, 5000) : 0);
    w->breeze = (uint16_t)(t->breeze * 8);
    w->breeze_to = (uint16_t)(100 + wrand(w, 200) + t->breeze * 6);
    w->breeze_left = (uint16_t)(15 + wrand(w, 30));
    w->beaver_left = (uint16_t)((40 + wrand(w, 60)) * 16);
    w->chorus_left = (uint16_t)((50 + wrand(w, 70)) * 16);
    w->path = (uint8_t)(en_phase_of(w->clock) == PH_DUSK || en_phase_of(w->clock) == PH_DAWN ? 0 : 1);
    w->chord = 0;
    w->chord_left = (uint16_t)(t->chord * 6);
}
int en_world_valid(const en_world_t *w, int style)
{
    return w->magic == EN_WORLD_MAGIC && w->style == style && w->clock < EN_CYCLE && w->breeze <= 1000 &&
           w->breeze_to <= 1000 && w->path < 2 && w->chord < 4 && w->moonrise < EN_CYCLE;
}

static int ff_on;
static float clockf, breezef;
static int32_t sec_left;
static int sec_n;

static void moon_now(void)                       /* the moon's height: up over a third of the night after it rises */
{
    float m = 0.0f;
    if (W.moonrise) {
        float x = ((float)W.clock - (float)W.moonrise) * (1.0f / 30000.0f);
        if (x > 0.0f && x < 1.0f)
            m = fm_sinf(x * FM_PI);
    }
    en_moon = m;
}

static void chord_next(void)
{
    const lake_t *t = lk(style_i);
    int ph = en_phase, path = (ph == PH_DUSK || ph == PH_DAWN) ? 0 : 1;
    float pace = fm_exp2f((0.5f - pf(P_PACE)) * 1.6f);
    if (path != W.path)
        W.path = (uint8_t)path;
    W.chord = (uint8_t)((W.chord + 1) % t->npath[W.path]);
    W.chord_left = (uint16_t)fm_clampf((float)t->chord * 6.0f * pace * (0.85f + 0.3f * frand()), 30.0f, 3000.0f);
    chord_take();
    en_chords++;
#ifdef EN_HOST
    if (en_dbg_chord)
        en_dbg_chord(en_now_ms, ch_t, ch_n);
#endif
    DBG_EVENT(EV_CHORD, "the chord moves");
    if (!ff_on)
        drone_voice();
}

static void world_minute(void)
{
    const lake_t *t = lk(style_i);
    float ev = par[P_EVENTS] ? fm_exp2f((float)(par[P_EVENTS] - 50) / 25.0f) : 0.0f;
    uint16_t step = (uint16_t)(ev * 16.0f + 0.5f);
    W.minutes++;
    if (W.breeze_left)
        W.breeze_left--;
    if (!W.breeze_left) {                        /* the breeze turns */
        int r = wrand(&W, 100), calm = 45 - t->breeze * 2 / 5;
        W.breeze_to = (uint16_t)(r < calm ? wrand(&W, 120) : r < 85 ? 150 + wrand(&W, 300) + t->breeze * 3 :
                                                                  400 + wrand(&W, 300) + t->breeze * 3);
        if (W.breeze_to > 1000)
            W.breeze_to = 1000;
        W.breeze_left = (uint16_t)(12 + wrand(&W, 40));
    }
    W.breeze = (uint16_t)(breezef * 1000.0f);
    if (step) {
        int ph = en_phase_of(W.clock);
        if (W.beaver_left > step)
            W.beaver_left = (uint16_t)(W.beaver_left - step);
        else {
            W.beaver_left = (uint16_t)((45 + wrand(&W, 90)) * 16);
            if (!ff_on)
                beaver();
            else
                W.beavers++;
        }
        if (W.chorus_left > step)
            W.chorus_left = (uint16_t)(W.chorus_left - step);
        else if (ph != PH_DUSK && ph != PH_DAWN) {   /* (choruses in the dark) */
            W.chorus_left = (uint16_t)((60 + wrand(&W, 90)) * 16);
            if (!ff_on && !jobs_pending())
                loon_chorus();
            else if (ff_on)
                W.choruses++;
        }
    }
}

static void world_second(void)
{
    float rate = night_rate(par[P_NIGHT]);
    clockf += (float)EN_CYCLE / (150.0f * 60.0f) * rate;
    if (clockf >= (float)EN_CYCLE) {             /* round again: a new night, a moon or not */
        clockf -= (float)EN_CYCLE;
        W.nights++;
        W.moonrise = (uint16_t)(wrand(&W, 100) < lk(style_i)->moon ? 21000 + wrand(&W, 5000) : 0);
    }
    W.clock = (uint16_t)clockf;
    en_light = en_light_at(W.clock);
    en_phase = (uint8_t)en_phase_of(W.clock);
    moon_now();
    breezef += ((float)W.breeze_to * 0.001f - breezef) * (1.0f / 150.0f);
    en_breeze = fm_clampf(breezef * (0.25f + 1.5f * pf(P_BREEZE)), 0.0f, 1.0f);
    hushf *= 0.955f;                             /* (a slap's hush: half gone in fifteen seconds) */
    en_hush = hushf > 0.0f ? hushf : 0.0f;
    if (W.chord_left)
        W.chord_left--;
    if (!W.chord_left && (ff_on || (!en_calling && !jobs_pending())))
        chord_next();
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

static void keen(void)                           /* how keen each is now */
{
    const lake_t *t = lk(style_i);
    float x = (float)W.clock * (1.0f / (float)EN_CYCLE), ch = 0.2f + 1.6f * pf(P_CHORUS), h = 1.0f - en_hush;
    float wind = 1.0f - 0.45f * en_breeze;       /* (a breeze quietens the frogs) */
    act_loon = curve(C_LOONS, x) * (0.75f + 0.25f * en_moon);
    act_peep = fm_clampf(curve(C_PEEP, x) * (float)t->peep * 0.01f * ch * wind * h, 0.0f, 1.0f);
    act_bull = fm_clampf(curve(C_BULL, x) * (float)t->bull * 0.01f * ch * wind * h, 0.0f, 1.0f);
}

static void world_take(void)                     /* after a new world: its derived state */
{
    const lake_t *t = lk(style_i);
    int i;
    clockf = (float)W.clock;
    breezef = (float)W.breeze * 0.001f;
    hushf = 0.0f;
    en_hush = 0.0f;
    en_light = en_light_at(W.clock);
    en_phase = (uint8_t)en_phase_of(W.clock);
    moon_now();
    en_breeze = fm_clampf(breezef * (0.25f + 1.5f * pf(P_BREEZE)), 0.0f, 1.0f);
    chord_take();
    peep_base = (int32_t)((0.92f + 0.003f * (float)(style_i * 7 % 13)) * EN_SR);
    for (i = 0; i < EN_NPEEP; i++) {
        uint32_t h = en_hash(0x50454550u, (uint32_t)(i + style_i * 16));
        pp_t *p = &pp[i];
        float pan = ((float)(h & 255u) / 127.5f - 1.0f) * 0.85f;
        p->period = (int32_t)((float)peep_base * (1.0f + 0.017f * (float)i + 0.004f * (float)(h >> 8 & 7u)));
        p->left = (int32_t)((float)p->period * (float)(h >> 12 & 255u) / 255.0f);
        p->bout = (int32_t)((float)(h >> 20 & 255u) * 0.02f * EN_SR);
        p->calling = 0;
        p->lvl = 0.02f * (0.4f + 0.6f * (float)(h >> 4 & 15u) / 15.0f);
        p->gl = 1.0f - pan;
        p->gr = 1.0f + pan;
        p->tone = (uint8_t)(i * 3 % 4);
        p->on = 0;
        en_peep[i] = 0.0f;
    }
    bull_left = (int32_t)((6.0f + 10.0f * frand()) * EN_SR);
    bull_calls = 0;
    for (i = 0; i < 2; i++) {
        bf[i].on = 0;
        bf[i].gl = i ? 1.35f : 0.75f;
        bf[i].gr = i ? 0.65f : 1.25f;
    }
    for (i = 0; i < NDRONE; i++)
        dv[i].on = 0;
    for (i = 0; i < EN_NLOON; i++) {
        lv[i].on = 0;
        lv[i].amp = 0.0f;
        en_loon[i] = 0.0f;
    }
    for (i = 0; i < NJOB; i++)
        job[i].used = 0;
    key_note = 0;
    sing_last = 0;
    call_left = (int32_t)((4.0f + 6.0f * frand()) * EN_SR);
    lap_left = (int32_t)(0.5f * EN_SR);
    plip_left = (int32_t)((5.0f + 10.0f * frand()) * EN_SR);
    trim = fm_db2lin((float)t->trim * 0.5f);
    keen();
    world_publish();
}

/* -------------------------------------------------------------- spaces --- */
/* the lake and the trees round it: four delay lines, a Householder mix, damped; three diffusers before. The echo off
 * the far shore: one line (16-bit), read twice for the two sides, darkened each time round */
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
#define EC_N 34000
static int16_t ec_buf[EC_N] EN_POOL;
static int ec_p;
static float ec_lp, ec_hp;

/* -------------------------------------------------------------- render --- */
static void quiet(void)
{
    int i;
    for (i = 0; i < EN_NLOON; i++) {
        lv[i].on = 0;
        lv[i].amp = 0.0f;
        en_loon[i] = 0.0f;
    }
    for (i = 0; i < NDRONE; i++)
        dv[i].on = 0;
    for (i = 0; i < EN_NPEEP; i++)
        pp[i].on = 0;
    bf[0].on = bf[1].on = 0;
    kn[0].on = kn[1].on = 0;
    pl.on = 0;
    bv.on = 0;
    for (i = 0; i < NJOB; i++)
        job[i].used = 0;
    key_note = 0;
    bull_calls = 0;
}

static void play_on(int on)
{
    int i;
    if (on && !en_playing) {
        en_playing = 1;
        call_left = (int32_t)((3.0f + 5.0f * frand()) * EN_SR);
        drone_voice();
    } else if (!on && en_playing) {              /* resting: everything lets go and rings away */
        en_playing = 0;
        for (i = 0; i < NJOB; i++)
            job[i].used = 0;
        for (i = 0; i < NDRONE; i++)
            if (dv[i].on) {
                dv[i].at = 0.0f;
                dv[i].ak = blk_k(1.5f);
            }
        for (i = 0; i < 2; i++)
            if (!lv[i].held) {
                lv[i].at = 0.0f;
                lv[i].ak = blk_k(0.4f);
            }
        bull_calls = 0;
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
    keen();
    if (en_playing)
        drone_voice();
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
            if (en_playing)
                drone_voice();
            break;
        case C_WORLD: {
            const en_world_t *w = world_in;
            if (w && en_world_valid(w, style_i)) {
                quiet();
                W = *w;
                world_take();
                if (en_playing)
                    drone_voice();
            }
            break;
        }
        case C_PLAY: play_on(a); break;
        case C_NEXT:
            if (en_playing && !jobs_pending() && !(lv[0].on && lv[0].at > 0.0f))
                exchange();
            break;
        case C_FF: ff(b); break;
        case C_EVENT:
            if (a == EV_BEAVER)
                beaver();
            else if (a == EV_CHORUS) {           /* (it takes over from an exchange planned) */
                int j;
                for (j = 0; j < NJOB; j++)
                    job[j].used = 0;
                loon_chorus();
            }
            else if (a == EV_CHORD)
                chord_next();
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
    for (i = 0; i < EC_N; i++)
        ec_buf[i] = 0;
    ec_p = 0;
    ec_lp = ec_hp = 0.0f;
    rv_t60 = -1.0f;
    quiet();
    style_i = 0;
    en_style_i = 0;
    en_playing = 0;
    en_notes_played = 0;
    en_chords = 0;
    en_slap_ms = 0;
    sec_left = (int32_t)EN_SR;
    sec_n = 0;
    lapT_l = lapT_r = lapE_l = lapE_r = trT = trE = 0.0f;
    water_g = 0.0f;
    gust = gust_to = 0.6f;
    en_world_fresh(0, &W);
    world_take();
}

static float hp_l, hp_r, lev;
static float vu_acc_l, vu_acc_r;
static uint32_t vu_n;

static void render_drone(uint32_t n)
{
    int i, voices = 0;
    uint32_t j;
    float tone = pf(P_TONE), g = g_drone * trim, lt = en_light;
    float h2 = 0.08f + (0.14f + 0.18f * lt) * tone * 1.6f;
    for (i = 0; i < NDRONE; i++) {
        dv_t *v = &dv[i];
        float a0, a1, l0, l1, r0, r1, dl, dr, ph, inc, bl, br, br2, h;
        if (!v->on)
            continue;
        a0 = v->amp;
        v->amp += (v->at - v->amp) * v->ak;
        if (v->at == 0.0f && v->amp < 2e-5f) {
            v->on = 0;
            continue;
        }
        voices++;
        a1 = v->amp;
        v->bph = wrap1(v->bph + v->binc);
        v->lph = wrap1(v->lph + v->linc);
        bl = 1.0f + 0.45f * sn(v->bph);
        br2 = v->bph + 0.25f;
        br = 1.0f + 0.45f * sn(br2 >= 1.0f ? br2 - 1.0f : br2);
        h = (1.0f + 0.2f * sn(v->lph)) * g;
        l0 = a0 * h * bl * v->gl, l1 = a1 * h * bl * v->gl;
        r0 = a0 * h * br * v->gr, r1 = a1 * h * br * v->gr;
        dl = (l1 - l0) / (float)n, dr = (r1 - r0) / (float)n;
        ph = v->ph, inc = v->inc;
        {
            float hh = v->bass ? h2 * 0.8f + 0.12f : h2;
            for (j = 0; j < n; j++) {
                float p2, s;
                ph = wrap1(ph + inc);
                p2 = ph + ph;
                p2 = p2 >= 1.0f ? p2 - 1.0f : p2;
                s = sn(ph) + hh * sn(p2);
                bufl[j] += s * l0;
                bufr[j] += s * r0;
                rvin[j] += s * (l0 + r0) * 0.25f;
                l0 += dl;
                r0 += dr;
            }
        }
        v->ph = ph;
    }
    en_voices = (uint8_t)voices;
}

static void render_loons(uint32_t n)
{
    int i;
    uint32_t j;
    float g = g_loons * trim, room = 0.6f + 0.8f * pf(P_SPACE), ech = 0.4f + 1.2f * pf(P_ECHO);
    for (i = 0; i < EN_NLOON; i++) {
        lv_t *v = &lv[i];
        float gl, gr, rv, ec;
        if (!loon_block(i, n))
            continue;
        en_voices++;
        gl = v->gl * g, gr = v->gr * g, rv = v->rv * g * room, ec = v->ec * g * ech;
        for (j = 0; j < n; j++) {
            float x = lb[j];
            bufl[j] += x * gl;
            bufr[j] += x * gr;
            rvin[j] += x * rv;
            ecin[j] += x * ec;
        }
    }
}

static void render_frogs(uint32_t n)
{
    int i;
    uint32_t j;
    float g = g_frogs * trim;
    for (i = 0; i < EN_NPEEP; i++) {
        pp_t *p = &pp[i];
        float e0, e1, t0, t1, i0, i1, de, di, ph, gl, gr;
        if (!p->on) {
            en_peep[i] *= 0.8f;
            continue;
        }
        t0 = (float)p->t / (float)p->len;
        p->t += (int32_t)n;
        t1 = (float)p->t / (float)p->len;
        if (t0 >= 1.0f) {
            p->on = 0;
            continue;
        }
        /* its shape: up in a hundredth of a second, held, down over the last third; the pitch rising over 60% */
        e0 = (t0 < 0.08f ? t0 / 0.08f : t0 > 0.66f ? (1.0f - t0) / 0.34f : 1.0f) * p->amp;
        e1 = (t1 < 0.08f ? t1 / 0.08f : t1 > 0.66f ? fm_maxf(1.0f - t1, 0.0f) / 0.34f : 1.0f) * p->amp;
        i0 = p->inc0 + (p->inc1 - p->inc0) * fm_minf(t0 / 0.6f, 1.0f);
        i1 = p->inc0 + (p->inc1 - p->inc0) * fm_minf(t1 / 0.6f, 1.0f);
        de = (e1 - e0) / (float)n;
        di = (i1 - i0) / (float)n;
        ph = p->ph;
        gl = p->gl * g, gr = p->gr * g;
        en_peep[i] = fm_minf(e0 / 0.018f, 1.0f);
        for (j = 0; j < n; j++) {
            float s;
            ph = wrap1(ph + i0);
            s = sn(ph) * e0;
            bufl[j] += s * gl;
            bufr[j] += s * gr;
            rvin[j] += s * g * 0.9f;
            e0 += de;
            i0 += di;
        }
        p->ph = ph;
        en_voices++;
    }
    {
        float bsum = 0.0f;
        for (i = 0; i < 2; i++) {
            bf_t *b = &bf[i];
            float a0, a1, da, ph, inc, y1, y2, lp, c1, c2, gl, gr, t;
            if (!b->on)
                continue;
            t = (float)b->t / (float)b->len;
            b->t += (int32_t)n;
            a0 = b->amp;
            /* its shape: up in 60 ms, held, down over the last 30%; the pitch settling from a little above */
            b->amp = b->at * (t < 0.1f ? t / 0.1f : t > 0.7f ? fm_maxf(1.0f - t, 0.0f) / 0.3f : 1.0f);
            if (t >= 1.0f && b->amp < 1e-5f) {
                b->on = 0;
                continue;
            }
            a1 = b->amp;
            bsum += a1;
            b->inc += (b->inc1 - b->inc) * blk_k(0.12f);
            da = (a1 - a0) / (float)n;
            ph = b->ph, inc = b->inc, y1 = b->y1, y2 = b->y2, lp = b->lp, c1 = b->c1, c2 = b->c2;
            gl = b->gl * g, gr = b->gr * g;
            for (j = 0; j < n; j++) {
                float x, y, s;
                ph = wrap1(ph + inc);
                x = ph * ph * 2.0f - 1.0f;       /* (a buzzing, rounded saw) */
                y = c1 * y1 - c2 * y2 + x * 0.006f;
                y2 = y1;
                y1 = y;
                lp += (x - lp) * 0.035f;
                s = (y * 1.3f + lp * 0.9f) * a0;
                bufl[j] += s * gl;
                bufr[j] += s * gr;
                rvin[j] += s * g * 0.5f;
                a0 += da;
            }
            b->ph = ph, b->y1 = y1, b->y2 = y2, b->lp = lp;
            en_voices++;
        }
        en_bull = fm_minf(bsum * 14.0f, 1.0f);
    }
}

static void render_water(uint32_t n)
{
    uint32_t j;
    int i;
    float b = en_breeze, g = g_water * trim * water_g;
    float a9 = onepole(900.0f), a18 = onepole(180.0f), a45 = onepole(4800.0f), a14 = onepole(1500.0f);
    float bed = 0.18f + 0.25f * b, sl0, sl1, sr0, sr1, t0, t1, w0, w1g, r0, r1, dsl, dsr, dt, dw, dru;
    float wa;
    water_g += ((en_playing ? 1.0f : 0.0f) - water_g) * fm_minf((float)n / (EN_SR * 2.5f), 1.0f);
    /* the laps' swell: up in a seventh of a second, away over most of a second */
    lapT_l *= 0.9965f;
    lapT_r *= 0.9965f;
    trT *= 0.993f;
    sl0 = (bed + lapE_l) * g;
    sr0 = (bed + lapE_r) * g;
    t0 = tr_g;
    lapE_l += (lapT_l - lapE_l) * 0.12f;
    lapE_r += (lapT_r - lapE_r) * 0.12f;
    trE += (trT - trE) * 0.2f;
    sl1 = (bed + lapE_l) * g * 0.26f;
    sr1 = (bed + lapE_r) * g * 0.26f;
    sl0 *= 0.26f;
    sr0 *= 0.26f;
    {
        static float gu = 0.5f, gu_to = 0.5f;   /* (the trickle's level wandering, smoothly: water, not crackle) */
        if (frand() < 0.04f)
            gu_to = 0.2f + 0.8f * frand();
        gu += (gu_to - gu) * 0.08f;
        tr_g = (0.06f * bed + trE * gu) * g * 0.12f;
    }
    t1 = tr_g;
    en_lap = fm_minf((lapE_l + lapE_r) * 1.2f, 1.0f);
    gust += (gust_to - gust) * 0.004f;
    w0 = ws_g;
    ws_g = g * 0.16f * b * fm_sqrtf(b) * gust;
    w1g = ws_g;
    r0 = wt_g;
    wt_g = g * 0.035f * b * b * gust * gust;
    r1 = wt_g;
    wa = onepole(220.0f + 380.0f * gust * b);
    dsl = (sl1 - sl0) / (float)n, dsr = (sr1 - sr0) / (float)n, dt = (t1 - t0) / (float)n;
    dw = (w1g - w0) / (float)n, dru = (r1 - r0) / (float)n;
    if (g > 1e-7f)
        for (j = 0; j < n; j++) {
            float nl = noise(&n1), nr = noise(&n2), l, r;
            sA_l += (nl - sA_l) * a9;
            sB_l += (sA_l - sB_l) * a18;
            sA_r += (nr - sA_r) * a9;
            sB_r += (sA_r - sB_r) * a18;
            hA_l += (nl - hA_l) * a45;
            hB_l += (hA_l - hB_l) * a14;
            hA_r += (nr - hA_r) * a45;
            hB_r += (hA_r - hB_r) * a14;
            w1 += ((nl + nr) * 0.5f - w1) * wa;
            w2 += (w1 - w2) * wa;
            l = (sA_l - sB_l) * sl0 + (hA_l - hB_l) * t0 + w2 * w0 + (nl - hA_l) * r0;
            r = (sA_r - sB_r) * sr0 + (hA_r - hB_r) * t0 + w2 * w0 + (nr - hA_r) * r0;
            bufl[j] += l;
            bufr[j] += r;
            rvin[j] += (l + r) * 0.15f;
            sl0 += dsl, sr0 += dsr, t0 += dt, w0 += dw, r0 += dru;
        }
    /* the hull's knocks */
    for (i = 0; i < 2; i++) {
        kn_t *v = &kn[i];
        int m;
        if (!v->on)
            continue;
        for (j = 0; j < n; j++) {
            float s = 0.0f, x;
            v->exlp += (noise(&n3) * v->ex - v->exlp) * 0.12f;
            v->ex *= v->exk;
            x = v->exlp;
            for (m = 0; m < 2; m++) {
                float y = v->c[m] * v->y1[m] - v->r2[m] * v->y2[m] + x * v->in[m];
                v->y2[m] = v->y1[m];
                v->y1[m] = y;
                s += y;
            }
            s = (s + x * 0.15f) * g;
            bufl[j] += s * v->gl;
            bufr[j] += s * v->gr;
            rvin[j] += s * 0.4f;
        }
        v->lvl *= v->rb;
        if (v->lvl < 2e-5f)
            v->on = 0;
    }
    /* a fish rising */
    if (pl.on) {
        float ph = pl.ph, inc = pl.inc, a = pl.amp, e = pl.env;
        for (j = 0; j < n; j++) {
            float s;
            ph = wrap1(ph + inc);
            e += (1.0f - e) * 0.02f;
            s = sn(ph) * a * e * g;
            inc = inc < 0.07f ? inc * pl.k : inc;   /* (the rise stops by 3 kHz) */
            a *= pl.ad;
            bufl[j] += s * pl.gl;
            bufr[j] += s * pl.gr;
            rvin[j] += s * 0.6f;
        }
        pl.ph = ph, pl.inc = inc, pl.amp = a, pl.env = e;
        if (a < 1e-5f)
            pl.on = 0;
    }
    /* a beaver's slap: a low thump, the splash and the water falling back, far into the room and the echo */
    if (bv.on) {
        float y1 = bv.y1, y2 = bv.y2, sp = bv.sp, lp = bv.splp, sp2 = bv.sp2;
        for (j = 0; j < n; j++) {
            float y = bv.c * y1 - bv.r2 * y2, z;
            y2 = y1;
            y1 = y;
            if (bv.t == (int32_t)(0.14f * EN_SR))
                sp2 = 0.07f;
            bv.t++;
            z = noise(&n3) * (sp + sp2);
            lp += (z - lp) * 0.22f;
            sp *= bv.spk;
            sp2 *= bv.spk;
            z = (y + lp) * g;
            bufl[j] += z * bv.gl * 0.6f;
            bufr[j] += z * bv.gr * 0.6f;
            rvin[j] += z * 1.1f;
            ecin[j] += z * 0.5f;
        }
        bv.y1 = y1, bv.y2 = y2, bv.sp = sp, bv.splp = lp, bv.sp2 = sp2;
        if (bv.t > (int32_t)(1.5f * EN_SR))
            bv.on = 0;
    }
}

static void render_space(uint32_t n)
{
    uint32_t j;
    int i;
    float room = pf(P_SPACE), tone = pf(P_TONE), damp = 0.55f - 0.3f * tone + 0.1f * (1.0f - room);
    float wet = 0.3f + 0.6f * room, t60 = 1.4f + 5.0f * room;
    int d = (int)((float)lk(style_i)->echo * 44.1f), d2 = d + d / 7;
    float fb = fm_minf(0.12f + 0.5f * pf(P_ECHO), 0.6f), ecl = onepole(2600.0f);
    if (d2 >= EC_N)
        d2 = EC_N - 1;
    if (t60 != rv_t60) {
        rv_t60 = t60;
        for (i = 0; i < 4; i++)
            rv_g[i] = fm_exp2f(-9.966f * (float)RV_N[i] / (EN_SR * t60));
    }
    for (j = 0; j < n; j++) {
        float in, x[4], sum, yl, yr, e1, e2;
        int p1 = ec_p - d, p2 = ec_p - d2;
        p1 += p1 < 0 ? EC_N : 0;
        p2 += p2 < 0 ? EC_N : 0;
        e1 = (float)ec_buf[p1] * (1.0f / 32768.0f);
        e2 = (float)ec_buf[p2] * (1.0f / 32768.0f);
        ec_lp += (e1 - ec_lp) * ecl;             /* (darker each time round, and no rumble) */
        ec_hp += (ec_lp - ec_hp) * 0.006f;
        {
            float w = ecin[j] + (ec_lp - ec_hp) * fb;
            w = w > 0.99f ? 0.99f : w < -0.99f ? -0.99f : w;
            ec_buf[ec_p] = (int16_t)(w * 32767.0f);
        }
        if (++ec_p >= EC_N)
            ec_p = 0;
        bufl[j] += e1 * 0.55f;
        bufr[j] += e2 * 0.55f;
        in = rvin[j] + (e1 + e2) * 0.2f;
        for (i = 0; i < 3; i++) {
            float *dd = ap_d[i], v = dd[ap_p[i]], w = in + 0.6f * v;
            dd[ap_p[i]] = w;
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

void en_render(int32_t *out, uint32_t n, uint32_t gain_q12)
{
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 2.0f;
    static uint32_t pub;
    drain();
    g_water = en_mix_gain(par[P_MWATER]);
    g_loons = en_mix_gain(par[P_MLOONS]);
    g_frogs = en_mix_gain(par[P_MFROGS]);
    g_drone = en_mix_gain(par[P_MDRONE]);
    while (n) {
        uint32_t k = n > BLK ? BLK : n, j;
        if (en_playing) {
            sec_left -= (int32_t)k;
            while (sec_left <= 0) {
                sec_left += (int32_t)EN_SR;
                world_second();
                keen();
            }
            call_left -= (int32_t)k;
            if (call_left <= 0) {                /* an exchange, unless the chord is about to move */
                float gap = 55.0f * fm_exp2f((0.5f - pf(P_CALLS)) * 2.4f) / fm_maxf(act_loon, 0.2f);
                call_left = (int32_t)(gap * (0.5f + frand()) * EN_SR);
                if (W.chord_left > 2 && !jobs_pending() && !(lv[0].on && lv[0].at > 0.0f))
                    exchange();
            }
            jobs_run((int32_t)k);
            frogs_tick((int32_t)k);
            water_tick((int32_t)k);
        }
        en_calling = (uint8_t)(jobs_pending() || (lv[0].on && !lv[0].held) || lv[1].on);
        clock_ms(k);
        for (j = 0; j < k; j++)
            bufl[j] = bufr[j] = rvin[j] = ecin[j] = 0.0f;
        render_drone(k);
        render_loons(k);
        render_frogs(k);
        render_water(k);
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
