/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * GLASS HARP: ashtonwallen, 2026 */
/* The instrument (glass.h). One compilation unit, -O2. The command queue and the render's shape are AMB-1's (by way
 * of FELT PIANO and CAVE). */
#include "glass.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Fingers", 0, 100, 50}, {"Pace", 0, 100, 50},  {"Drops", 0, 100, 50},  {"Beat", 0, 100, 45},
    {"Room", 0, 100, 60},    {"Swell", 0, 100, 50}, {"Tone", 0, 100, 55},   {"Width", 0, 100, 70},
    {"Drift", 0, 100, 50},   {"Events", 0, 100, 50}, {"Touch", 0, 100, 70},
    {"Glass", 0, 100, EN_MIX0}, {"Ring", 0, 100, EN_MIX0}, {"Shimmer", 0, 100, EN_MIX0}, {"Rain", 0, 100, 52},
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
/* Drift: x0.25 .. x4 the natural pace (a leaking glass a degree in about an hour of steady rain at x1) */
static float drift_rate(int v) { return fm_exp2f((float)(v - 50) * (1.0f / 25.0f)); }
void en_param_text(int i, int v, char *buf)
{
    if (i == P_DRIFT) {                          /* the pace, in percent of nature's */
        uint32_t x = (uint32_t)(drift_rate(v) * 100.0f + 0.5f);
        put_s(put_u(buf, x > 100u ? (x + 5u) / 10u * 10u : x), "%");
    } else if (i == P_EVENTS && v == 0) {
        put_s(buf, "None");
    } else if (i == P_TOUCH && v == 0) {
        put_s(buf, "Off");
    } else if (i >= P_MGLASS && i <= P_MRAIN) {  /* the mix: in dB */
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

/* -------------------------------------------------------------- tables --- */
/* Tuning sets: cents above the tonic, an octave's worth; none has a semitone in it. Chords: three tones each, cents
 * above the tonic (mod 1200), the root first; two curated paths per table, the first for dry weather, the second for
 * wet (tests/host/glass_test.c checks every tone is in the set and no tone sits a minor ninth over its root). The
 * glasses: how many, the lowest degree a full one sounds, the highest an empty one sounds, how many degrees each
 * spans from full to empty. */
typedef struct {
    const char *name;
    int8_t v[P_NSTYLE];
    uint8_t tonic, n;                            /* degree 0 (MIDI); notes an octave */
    int16_t cents[6];
    uint8_t npath[2];
    int16_t path[2][4][3];
    uint8_t ng, dlo, dhi, span;                  /* the glasses */
    uint8_t chord;                               /* a chord's length, tenths of a second at Pace 50 */
    uint8_t cycles;                              /* times through the path a passage */
    uint8_t mel;                                 /* the melody's presence, % */
    uint8_t climate;                             /* how rainy, % */
    uint8_t nleak;
    uint8_t sky;                                 /* the window's light (the screen) */
    const char *scale;
} table_t;

#define PENT_MAJ {0, 200, 400, 700, 900}
#define PENT_MIN {0, 300, 500, 700, 1000}
static const table_t TABLES[EN_NSTYLES] = {
    /*                 Fin Pac Drp Bea Roo Swe Ton Wid Dri Evt */
    {"Meniscus",      {50, 50, 50, 45, 60, 50, 55, 70, 50, 50}, 53, 5, PENT_MAJ, {4, 4},
     {{{0, 400, 700}, {900, 0, 400}, {200, 700, 900}, {700, 900, 200}},
      {{0, 400, 700}, {400, 700, 200}, {900, 0, 400}, {700, 900, 200}}},
     12, 0, 14, 1, 90, 2, 80, 50, 2, 0, "major pentatonic"},
    {"Armonica",      {55, 35, 35, 35, 75, 35, 50, 65, 50, 40}, 48, 5, {0, 204, 386, 702, 884}, {4, 4},
     {{{0, 386, 702}, {884, 0, 386}, {386, 702, 204}, {702, 884, 204}},
      {{0, 386, 702}, {204, 702, 0}, {884, 0, 386}, {702, 884, 204}}},
     12, 2, 16, 1, 120, 2, 90, 40, 2, 1, "just pentatonic"},
    {"Ullage",        {40, 25, 40, 60, 85, 25, 40, 75, 50, 45}, 55, 5, {0, 204, 386, 702, 969}, {3, 3},
     {{{0, 386, 702}, {702, 204, 0}, {0, 969, 386}},
      {{0, 969, 386}, {702, 204, 0}, {0, 386, 702}}},
     10, 0, 13, 2, 150, 3, 50, 60, 2, 2, "harmonic series"},
    {"Downpipe",      {50, 50, 75, 50, 55, 50, 40, 70, 60, 60}, 50, 5, PENT_MIN, {4, 4},
     {{{0, 300, 700}, {1000, 0, 500}, {300, 700, 1000}, {700, 1000, 500}},
      {{0, 300, 700}, {700, 1000, 500}, {500, 1000, 0}, {300, 700, 1000}}},
     12, 0, 14, 1, 100, 2, 70, 85, 3, 3, "minor pentatonic"},
    {"Leaded Light",  {50, 40, 45, 50, 85, 40, 60, 80, 50, 50}, 52, 5, {0, 240, 480, 720, 960}, {4, 4},
     {{{0, 240, 720}, {720, 960, 240}, {480, 720, 0}, {960, 240, 720}},
      {{0, 480, 720}, {960, 240, 480}, {720, 960, 240}, {240, 480, 960}}},
     11, 0, 13, 1, 110, 2, 60, 55, 2, 4, "slendro"},
    {"Snifter",       {45, 35, 40, 85, 80, 30, 45, 85, 50, 50}, 56, 6, {0, 200, 400, 600, 800, 1000}, {4, 4},
     {{{0, 400, 800}, {200, 600, 1000}, {0, 400, 1000}, {600, 1000, 200}},
      {{200, 600, 1000}, {0, 400, 800}, {1000, 200, 600}, {400, 800, 200}}},
     12, 0, 16, 1, 130, 2, 50, 50, 2, 5, "whole tone"},
    {"Sash Cord",     {50, 65, 45, 40, 50, 60, 60, 65, 50, 50}, 55, 5, {0, 200, 500, 700, 1000}, {4, 4},
     {{{0, 500, 700}, {1000, 200, 500}, {500, 700, 0}, {700, 1000, 200}},
      {{700, 1000, 200}, {1000, 200, 500}, {500, 700, 0}, {0, 500, 700}}},
     12, 0, 14, 1, 75, 2, 100, 45, 2, 6, "suspended pentatonic"},
    {"Teaspoon",      {60, 75, 70, 40, 35, 70, 65, 60, 55, 55}, 58, 5, PENT_MAJ, {4, 4},
     {{{0, 400, 700}, {900, 0, 400}, {200, 700, 900}, {700, 900, 200}},
      {{0, 400, 700}, {700, 900, 200}, {900, 0, 400}, {200, 700, 900}}},
     11, 0, 13, 1, 60, 3, 90, 55, 3, 7, "major pentatonic"},
    {"Bone Dry",      {45, 45, 35, 40, 65, 45, 75, 80, 50, 55}, 57, 5, {0, 200, 400, 600, 900}, {4, 4},
     {{{0, 400, 900}, {200, 600, 900}, {900, 0, 400}, {600, 900, 200}},
      {{900, 0, 400}, {200, 600, 900}, {0, 400, 900}, {600, 900, 200}}},
     11, 2, 15, 1, 100, 2, 70, 12, 1, 8, "Lydian pentatonic"},
    {"Ring Stain",    {40, 30, 45, 55, 65, 30, 30, 70, 50, 45}, 52, 5, {0, 300, 500, 800, 1000}, {4, 4},
     {{{0, 300, 1000}, {800, 0, 300}, {500, 800, 0}, {1000, 300, 500}},
      {{500, 800, 0}, {0, 300, 1000}, {800, 0, 300}, {300, 1000, 0}}},
     11, 0, 13, 1, 140, 2, 50, 70, 2, 9, "dark pentatonic"},
    {"Lace Curtain",  {50, 50, 40, 40, 60, 55, 50, 70, 50, 50}, 50, 5, {0, 200, 500, 700, 900}, {4, 4},
     {{{0, 200, 700}, {500, 900, 0}, {200, 500, 900}, {700, 900, 200}},
      {{900, 0, 700}, {500, 900, 0}, {0, 200, 700}, {700, 900, 200}}},
     12, 2, 16, 1, 90, 2, 80, 50, 2, 10, "open pentatonic"},
    {"Finger Bowl",   {50, 35, 45, 45, 70, 35, 45, 70, 50, 50}, 57, 5, {0, 316, 498, 702, 1018}, {4, 4},
     {{{0, 316, 702}, {316, 702, 1018}, {498, 1018, 0}, {702, 1018, 498}},
      {{0, 316, 702}, {702, 1018, 498}, {316, 702, 1018}, {498, 1018, 0}}},
     12, 0, 14, 1, 120, 2, 85, 65, 2, 11, "just minor"},
};
static const table_t *tb(int i) { return &TABLES[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return tb(i)->name; }
const char *en_style_scale(int i) { return tb(i)->scale; }
int en_style_tonic(int i) { return tb(i)->tonic; }
int en_style_nset(int i) { return tb(i)->n; }
int en_style_sky(int i) { return tb(i)->sky; }
void en_style_recipe(int i, int16_t *par)
{
    int k;
    for (k = 0; k < P_NSTYLE; k++)
        par[k] = tb(i)->v[k];
}
int en_deg_cents(int style, int deg)
{
    const table_t *t = tb(style);
    if (deg < 0)
        deg = 0;
    return t->tonic * 100 + 1200 * (deg / t->n) + t->cents[deg % t->n];
}
int en_cents_pc(int cents) { return ((cents + 50) / 100) % 12; }
int en_glass_deg(const en_glass_t *g)
{
    int s = g->hi - g->lo;
    uint32_t w = g->water > EN_WATER ? EN_WATER : g->water;
    return g->hi - (int)(w * (uint32_t)(s + 1) / (EN_WATER + 1u));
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
volatile uint8_t en_playing, en_style_i, en_chord_pc, en_chord_q, en_section, en_mel_glass = 255, en_voices;
volatile float en_rain, en_squall, en_sun, en_vu_l, en_vu_r;
volatile float en_rub[EN_NGLASS];
volatile int16_t en_cents[EN_NGLASS];
volatile uint32_t en_leak_next[EN_NLEAK];
volatile uint32_t en_now_ms, en_last_note_ms, en_notes_played, en_retunes;
volatile en_logn_t EN_LOG[EN_NLOG];
volatile uint32_t en_log_w;
#ifdef EN_HOST
void (*en_dbg_note)(uint32_t ms, int cents, float vel, int role, int glass);
void (*en_dbg_chord)(uint32_t ms, const int16_t *tones, int section);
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
static inline float ctof(float cents) { return 440.0f * fm_exp2f((cents - 6900.0f) * (1.0f / 1200.0f)); }
static inline float tau(float sec) { return fm_expf(-1.0f / (sec * EN_SR)); }
static inline float onepole(float fc) { return 1.0f - fm_expf(-FM_TWO_PI * fc / EN_SR); }

#define BLK 64
static float bufl[BLK], bufr[BLK], rvin[BLK];
static float g_glass, g_ring, g_shim, g_rain;    /* the mix, as gains */

/* --------------------------------------------------------- the glasses --- */
static int glass_cents(int g) { return en_deg_cents(style_i, en_glass_deg(&W.g[g])); }
/* a tone of the chord? which (0 the root, 1, 2), else -1 */
static int16_t ch_t[3];
static int tone_of(int cents)
{
    int k, rel = ((cents - tb(style_i)->tonic * 100) % 1200 + 1200) % 1200;
    for (k = 0; k < 3; k++) {
        int d = rel - ch_t[k];
        d = d < 0 ? -d : d;
        if (d < 30 || d > 1170)
            return k;
    }
    return -1;
}

/* ---- the rubbed glasses: a voice each. The tone: the glass's mode and its twin a hair apart (the beating, as the
 * finger's pressure breaks the glass's symmetry), a little of the octave and twelfth, a finger's circling and
 * pressure on the level, a rasp of friction as it catches. Its high overtones, twinkling, are the shimmer. The level
 * swells in an S (two smoothers) and rings away when the finger lifts. */
typedef struct {
    float ph, phb, inc, incb;
    float amp, amp1, tc, tk;                     /* level now, its first smoother; the fingers' and the keys' targets */
    float ka, kr;                                /* rise and fall a block */
    float rot, rotk, br, brk, tw1, tw2, twk1, twk2;
    float bd, h2, h3, s2, s4, rg;                /* the twin's depth, the harmonics, the shimmer's, the register's gain */
    float rasp, hp;
    float gl, gr;
    int16_t cents;                               /* sounding: cents above MIDI 0 */
    uint8_t on;
} gv_t;
static gv_t gv[EN_NGLASS];

static void rub_tune(int g)                      /* a glass taken up from silence: its note as it is now */
{
    gv_t *v = &gv[g];
    float f, beat = pf(P_BEAT), tone = pf(P_TONE), p;
    uint32_t h = en_hash(0x52554221u, (uint32_t)(g * 7 + style_i * 31));
    v->cents = (int16_t)glass_cents(g);
    f = ctof((float)v->cents);
    v->inc = f / EN_SR;
    v->incb = (f + (0.12f + 2.6f * beat * fm_sqrtf(beat)) * (0.8f + 0.4f * (float)(h & 255u) / 255.0f)) / EN_SR;
    v->bd = 0.22f + 0.5f * beat;
    v->h2 = 0.05f + 0.16f * tone;
    v->h3 = 0.02f + 0.06f * tone;
    v->s2 = f * 2.0f < 7000.0f ? 0.16f : 0.06f;
    v->s4 = f * 4.0f < 9000.0f ? 0.07f : 0.0f;
    v->rg = (v->cents > 6800 ? fm_exp2f((6800.0f - (float)v->cents) / 1900.0f) : 1.0f) / (1.0f + v->bd);
    v->rotk = (1.3f + 0.9f * (float)(h >> 8 & 255u) / 255.0f) * (float)BLK / EN_SR;
    v->brk = (0.11f + 0.12f * (float)(h >> 16 & 255u) / 255.0f) * (float)BLK / EN_SR;
    v->twk1 = (0.06f + 0.10f * frand()) * (float)BLK / EN_SR;
    v->twk2 = (0.04f + 0.09f * frand()) * (float)BLK / EN_SR;
    p = fm_clampf(((float)W.g[g].x - 120.0f) * (1.0f / 110.0f), -1.0f, 1.0f) * (0.15f + 0.8f * pf(P_WIDTH));
    v->gl = 0.8f * (1.0f - 0.75f * p);
    v->gr = 0.8f * (1.0f + 0.75f * p);
    v->rasp = 0.0f;
    en_cents[g] = (int16_t)(v->cents - tb(style_i)->tonic * 100);
}

/* a finger onto glass g: level (0..1), the swell's time (s). role: the tests' ear */
static void rub(int g, float level, float att, int role)
{
    gv_t *v;
    if (g < 0 || g >= W.nglass)
        return;
    v = &gv[g];
    if (!v->on || v->amp < 2e-3f) {
        rub_tune(g);
        v->amp = v->amp1 = v->on ? v->amp : 0.0f;
    }
    v->on = 1;
    if (role == R_KEY)
        v->tk = level;
    else
        v->tc = level;
    v->ka = 1.0f - fm_expf(-(float)BLK / (fm_maxf(att, 0.05f) * 0.42f * EN_SR));
    v->rasp = fm_maxf(v->rasp, 0.22f + 0.3f * pf(P_TONE));   /* (as the finger catches)*/
    en_notes_played++;
    en_last_note_ms = en_now_ms;
    DBG_NOTE(v->cents, level, role, g);
    (void)role;
}
static void lift(int g, int keys)                /* the finger off: it rings away */
{
    gv_t *v;
    if (g < 0 || g >= W.nglass)
        return;
    v = &gv[g];
    if (keys)
        v->tk = 0.0f;
    else
        v->tc = 0.0f;
}

/* ---- the drops: a struck glass, three or four partials ringing down (two-pole resonators), a tick of the drop */
#define NV 8
#define NM 4
typedef struct {
    float y1[NM], y2[NM], c[NM], r2[NM];
    float lvl, rb;
    float nz, nzk, nzlp, nza;
    float gl, gr;
    uint8_t on, nm;
} pv_t;
static pv_t pv[NV];
static const float PL_RATIO[NM] = {1.0f, 2.004f, 2.76f, 5.1f};
static const float PL_AMP[NM] = {1.0f, 0.26f, 0.11f, 0.05f};
static const float PL_DEC[NM] = {1.0f, 0.55f, 0.38f, 0.22f};

static pv_t *pv_get(void)
{
    int i;
    pv_t *v = 0;
    float lo = 1e9f;
    for (i = 0; i < NV; i++)
        if (!pv[i].on)
            return &pv[i];
    for (i = 0; i < NV; i++)
        if (pv[i].lvl < lo) {
            lo = pv[i].lvl;
            v = &pv[i];
        }
    return v;
}

static void plink(int g, float vel, int role)
{
    pv_t *v;
    float f, tone = pf(P_TONE), t60, a, p, bright;
    int m, cents;
    volatile en_logn_t *l;
    if (g < 0 || g >= W.nglass)
        return;
    cents = glass_cents(g);
    f = ctof((float)cents);
    vel = fm_clampf(vel, 0.02f, 1.0f);
    v = pv_get();
    a = 0.22f * fm_powf(vel, 1.3f) * (cents > 7000 ? fm_exp2f((7000.0f - (float)cents) / 2400.0f) : 1.0f);
    bright = (0.3f + 1.2f * tone) * (0.55f + 0.6f * vel);
    t60 = (1.6f + 2.6f * pf(P_ROOM)) * fm_clampf(fm_exp2f((7000.0f - (float)cents) / 2400.0f), 0.5f, 1.6f) *
          (1.0f - 0.35f * (float)W.g[g].water / (float)EN_WATER);   /* (water damps it) */
    v->nm = 0;
    for (m = 0; m < NM; m++) {
        float fn = f * PL_RATIO[m], amp = a * PL_AMP[m] * (m ? bright : 1.0f), t = t60 * PL_DEC[m], r, w, s;
        if (fn > 12000.0f)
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
    v->nz = a * (0.08f + 0.2f * tone) * vel;     /* the drop's tick */
    v->nzk = tau(0.002f);
    v->nza = onepole(3000.0f + 4000.0f * tone);
    v->nzlp = 0.0f;
    p = fm_clampf(((float)W.g[g].x - 120.0f) * (1.0f / 110.0f), -1.0f, 1.0f) * (0.15f + 0.8f * pf(P_WIDTH));
    v->gl = 0.8f * (1.0f - 0.75f * p);
    v->gr = 0.8f * (1.0f + 0.75f * p);
    v->on = 1;
    en_notes_played++;
    en_last_note_ms = en_now_ms;
    DBG_NOTE(cents, vel, role, g);
    (void)role;
    l = &EN_LOG[en_log_w % EN_NLOG];
    l->on = en_now_ms ? en_now_ms : 1u;
    l->glass = (uint8_t)g;
    l->vel = (uint8_t)fm_clampf(vel * 127.0f, 1.0f, 127.0f);
    l->pc = (int8_t)en_cents_pc(cents);
    BARRIER();
    en_log_w = en_log_w + 1u;
}

/* ---- things to come: a short queue, in samples */
enum { Q_RUB, Q_MEL, Q_LIFT, Q_MLIFT, Q_PLINK };
#define NPEND 40
static struct {
    int32_t wait;
    float a, b;
    uint8_t type, g, role, used;
} pend[NPEND];
static void later(float sec, int type, int g, float a, float b, int role)
{
    int i;
    for (i = 0; i < NPEND; i++)
        if (!pend[i].used) {
            pend[i].used = 1;
            pend[i].wait = (int32_t)(sec * EN_SR);
            pend[i].type = (uint8_t)type;
            pend[i].g = (uint8_t)g;
            pend[i].a = a;
            pend[i].b = b;
            pend[i].role = (uint8_t)role;
            return;
        }
}

/* ------------------------------------------------------------ the fingers --- */
/* Motifs for the melody: steps over the higher glasses (sorted by pitch), each with its beats (a chord is four). The
 * first note of each chord is a chord tone, found near the last note; an answer ends on a chord tone too */
typedef struct {
    int8_t step[3];
    uint8_t beats[3];
    uint8_t n;
} mot_t;
static const mot_t CALL[] = {
    {{0, 1, 0}, {2, 1, 1}, 3}, {{0, 1, 2}, {1, 1, 2}, 3}, {{0, -1, -2}, {2, 1, 1}, 3},
    {{0, 1, 0}, {3, 1, 0}, 2}, {{0, -1, 0}, {2, 2, 0}, 2}, {{0, 2, 1}, {1, 1, 2}, 3},
    {{0, 2, 3}, {1, 1, 2}, 3}, {{0, -2, -1}, {2, 1, 1}, 3},
};
static const mot_t ANSWER[] = {
    {{0, -1, -2}, {1, 1, 2}, 3}, {{0, 1, 0}, {2, 1, 1}, 3}, {{0, -1, 0}, {3, 1, 0}, 2},
    {{0, 0, 0}, {3, 0, 0}, 1}, {{0, 1, -1}, {1, 1, 2}, 3}, {{0, 2, 1}, {2, 1, 1}, 3},
};
#define NCALL (int)(sizeof CALL / sizeof CALL[0])
#define NANS (int)(sizeof ANSWER / sizeof ANSWER[0])

static struct {
    int sec;                                     /* SEC_* */
    int path, k, nk, cycles;                     /* the path; the chord now; chords in the passage */
    int32_t left;                                /* samples to the next chord (or the passage, in a gap) */
    float cdur;                                  /* a chord's seconds, this passage */
    int call, ans, ans2, mel_on;
    int prev_mel;                                /* the melody's last pitch (cents; 0 none) */
    uint16_t held;                               /* glasses the fingers hold for the chord */
    int mel_g;                                   /* the glass the melody is on (-1) */
    float dyn;
} cp;

/* the glasses the fingers can use now: those whose sounding pitch is their pitch now (a glass retuned while it
 * rings waits until it is quiet) */
static int usable(int g) { return !(gv[g].on && gv[g].amp > 0.01f && gv[g].cents != glass_cents(g)); }

/* the chord's voicing: a low glass on the root (or, failing that, another chord tone), then up to n-1 chord tones
 * above, spaced, favouring glasses already sounding (common tones held) and tones not yet covered. 0: can't */
static int voice(int n, uint16_t *out)
{
    const table_t *t = tb(style_i);
    int i, bass = -1, bc = 0, bt = -1, got = 1, cover, k;
    int lowz = t->tonic * 100 + 1900;
    uint16_t m = 0;
    for (k = 0; k < 2 && bass < 0; k++)          /* the root, else any chord tone */
        for (i = 0; i < W.nglass; i++) {
            int c = glass_cents(i), to = tone_of(c);
            if (!usable(i) || i == cp.mel_g || c > lowz || to < 0 || (k == 0 && to != 0) || (k == 1 && to == 2))
                continue;
            if (bass < 0 || c < bc) {
                bass = i;
                bc = c;
                bt = to;
            }
        }
    if (bass < 0)
        return 0;
    m = (uint16_t)(1u << bass);
    cover = 1 << bt;
    while (got < n) {
        int best = -1;
        float bs = -1e9f;
        for (i = 0; i < W.nglass; i++) {
            int c = glass_cents(i), to = tone_of(c), j, ok = 1;
            float s;
            if ((m >> i & 1u) || !usable(i) || i == cp.mel_g || to < 0 || c < bc + 250 ||
                c > t->tonic * 100 + 2500)
                continue;
            for (j = 0; j < W.nglass; j++)
                if ((m >> j & 1u)) {
                    int d = glass_cents(j) - c;
                    if ((d < 0 ? -d : d) < 240)
                        ok = 0;
                }
            if (!ok)
                continue;
            s = ((cp.held >> i & 1u) ? 3.0f : 0.0f) + ((cover >> to & 1) ? 0.0f : 2.2f) - (float)(c - bc) * 0.0012f +
                0.3f * frand();
            if (s > bs) {
                bs = s;
                best = i;
            }
        }
        if (best < 0)
            break;
        m |= (uint16_t)(1u << best);
        cover |= 1 << tone_of(glass_cents(best));
        got++;
    }
    if (cover == (1 << bt))                      /* one tone alone is not a chord */
        return 0;
    *out = m;
    return 1;
}

static void chord_tones(int idx)
{
    const table_t *t = tb(style_i);
    int k, iv;
    const int16_t *c = t->path[cp.path][idx % t->npath[cp.path]];
    for (k = 0; k < 3; k++)
        ch_t[k] = c[k];
    en_chord_pc = (uint8_t)en_cents_pc(t->tonic * 100 + c[0]);
    en_chord_q = 2;
    for (k = 1; k < 3; k++) {
        iv = ((c[k] - c[0]) % 1200 + 1200) % 1200;
        if (iv >= 370 && iv <= 410)
            en_chord_q = 0;
        else if (iv >= 260 && iv <= 330 && en_chord_q != 0)
            en_chord_q = 1;
    }
    for (k = 1; k < 3; k++) {                    /* an augmented triad */
        iv = ((c[k] - c[0]) % 1200 + 1200) % 1200;
        if (iv >= 780 && iv <= 820)
            en_chord_q = 3;
    }
}

/* the melody's glasses for this chord: those not in it, near its top (within reach cents) or above, sorted by pitch
 * (one a pitch) */
static int mel_glasses(uint16_t chord, int *mg, int reach)
{
    int i, j, n = 0, top = 0;
    for (i = 0; i < W.nglass; i++)
        if ((chord >> i & 1u) && glass_cents(i) > top)
            top = glass_cents(i);
    for (i = 0; i < W.nglass; i++) {
        int c = glass_cents(i), dup = 0;
        if ((chord >> i & 1u) || !usable(i) || c < top - reach || c < tb(style_i)->tonic * 100 + 1000)
            continue;
        for (j = 0; j < n; j++)
            if (glass_cents(mg[j]) == c)
                dup = 1;
        if (dup)
            continue;
        mg[n++] = i;
    }
    for (i = 1; i < n; i++)                      /* by pitch */
        for (j = i; j > 0 && glass_cents(mg[j]) < glass_cents(mg[j - 1]); j--) {
            int x = mg[j];
            mg[j] = mg[j - 1];
            mg[j - 1] = x;
        }
    return n;
}
/* the index in mg of the chord tone nearest to cents (only the root or third with home) */
static int near_tone(const int *mg, int n, int cents, int home)
{
    int i, best = -1, bd = 1 << 30;
    for (i = 0; i < n; i++) {
        int c = glass_cents(mg[i]), to = tone_of(c), d = c - cents;
        d = d < 0 ? -d : d;
        if (to < 0 || (home && to == 2))
            continue;
        if (d < bd) {
            bd = d;
            best = i;
        }
    }
    return best;
}

/* the melody over this chord: a motif (a call or an answer) from a chord tone near its last note */
static void melody(uint16_t chord, int pos, int last, int first)
{
    int mg[EN_NGLASS], n = mel_glasses(chord, mg, 300), i, a, idx, prev_idx = -1;
    const mot_t *m;
    float beat = cp.cdur * 0.25f, t = 0.0f, lvl = 0.135f * cp.dyn;
    float att = 0.25f + 0.9f * (1.0f - pf(P_SWELL));
    int target;
    if (n < 3)                                   /* too few over the chord: reach down into it */
        n = mel_glasses(chord, mg, 800);
    if (n < 3) {                                 /* nowhere to sing: the melody rests */
        if (cp.mel_g >= 0)
            later(0.2f, Q_MLIFT, cp.mel_g, 0, 0, 0);
        return;
    }
    if (cp.sec == SEC_END) {                     /* home: one long note on the root or third */
        a = near_tone(mg, n, cp.prev_mel ? cp.prev_mel : glass_cents(mg[n / 2]), 1);
        if (a < 0)
            a = near_tone(mg, n, glass_cents(mg[n / 2]), 0);
        if (a < 0)
            return;
        later(0.0f, Q_MEL, mg[a], lvl * 0.9f, att * 1.3f, R_MEL);
        later(cp.cdur * 0.62f, Q_MLIFT, mg[a], 0, 0, 0);
        cp.prev_mel = glass_cents(mg[a]);
        return;
    }
    m = (pos & 1) ? (last ? &ANSWER[cp.ans2] : &ANSWER[cp.ans]) : &CALL[cp.call];
    target = cp.prev_mel ? cp.prev_mel : glass_cents(mg[(n - 1) / 2]);
    if (cp.sec == SEC_B && pos == 0 && first)
        target += 700;                           /* the second time round: lifted */
    a = near_tone(mg, n, target, 0);
    if (a < 0)
        return;
    for (i = 0; i < m->n; i++) {
        idx = a + m->step[i];
        idx = idx < 0 ? -idx : idx >= n ? 2 * (n - 1) - idx : idx;   /* (past the end: turns back) */
        idx = idx < 0 ? 0 : idx >= n ? n - 1 : idx;
        if (i == m->n - 1 && (pos & 1)) {        /* an answer ends on a chord tone */
            int e = near_tone(mg, n, glass_cents(mg[idx]), 0);
            if (e >= 0)
                idx = e;
        }
        if (idx != prev_idx) {
            float v = lvl * (i == 0 ? 1.0f : 0.92f) * (0.94f + 0.12f * frand());
            later(t, Q_MEL, mg[idx], v, i == 0 ? att : att * 0.8f, R_MEL);
            prev_idx = idx;
        }
        t += beat * (float)m->beats[i];
    }
    cp.prev_mel = glass_cents(mg[prev_idx]);
    if (t < cp.cdur - 0.1f)                      /* a rest at the end: the finger lifts */
        later(t, Q_MLIFT, mg[prev_idx], 0, 0, 0);
}

static void passage_end(float gap)
{
    int i;
    for (i = 0; i < W.nglass; i++)
        lift(i, 0);
    for (i = 0; i < NPEND; i++)
        if (pend[i].used && pend[i].type != Q_PLINK)
            pend[i].used = 0;
    cp.held = 0;
    cp.mel_g = -1;
    en_mel_glass = 255;
    cp.sec = SEC_GAP;
    en_section = SEC_GAP;
    cp.left = (int32_t)(gap * EN_SR);
}

static void passage_start(void)
{
    const table_t *t = tb(style_i);
    float pace = fm_exp2f((0.5f - pf(P_PACE)) * 1.6f);
    cp.path = (W.rain > 450 && t->npath[1]) ? 1 : 0;
    cp.cycles = t->cycles > 2 ? 2 + irand(t->cycles - 1) : t->cycles;
    cp.nk = 1 + cp.cycles * t->npath[cp.path] + 1;
    cp.k = -1;
    cp.cdur = (float)t->chord * 0.1f * pace * (0.92f + 0.16f * frand());
    cp.call = irand(NCALL);
    cp.ans = irand(NANS);
    cp.ans2 = (cp.ans + 1 + irand(NANS - 1)) % NANS;
    cp.mel_on = frand() * 100.0f < (float)t->mel * (0.35f + 0.65f * pf(P_FINGERS)) + (en_sun > 0.3f ? 25.0f : 0.0f) +
                                   (cp.mel_on ? 0.0f : 35.0f);   /* (after a passage without, likelier) */
    cp.prev_mel = 0;
    cp.left = 0;
    cp.sec = SEC_INTRO;
    W.passages++;
    DBG_EVENT(EV_NONE, cp.path ? "passage (wet path)" : "passage");
}

/* the next chord of the passage: its voicing (common tones held, the others lifted, the new ones entering one by
 * one, low to high), the melody over it */
static void next_chord(void)
{
    const table_t *t = tb(style_i);
    int np = t->npath[cp.path], idx, tries, n, i, body;
    uint16_t m = 0, add;
    float att, dt, gap;
    cp.k++;
    if (cp.k >= cp.nk) {                         /* done: a breath of quiet */
        gap = 4.0f + 8.0f * frand() + 6.0f * (1.0f - pf(P_FINGERS));
        passage_end(gap);
        return;
    }
    body = cp.k >= 1 && cp.k < cp.nk - 1;
    cp.sec = cp.k == 0 ? SEC_INTRO : cp.k == cp.nk - 1 ? SEC_END : (cp.k - 1) / np == 0 ? SEC_A : SEC_B;
    en_section = (uint8_t)cp.sec;
    idx = body ? (cp.k - 1) % np : 0;
    cp.dyn = cp.sec == SEC_INTRO ? 0.8f : cp.sec == SEC_B ? 1.12f : cp.sec == SEC_END ? 0.9f : 1.0f;
    n = 2 + (int)(pf(P_FINGERS) * 2.6f + 0.2f);
    if (cp.sec == SEC_INTRO)
        n = 2;
    for (tries = 0; tries < np; tries++) {       /* a chord the glasses can't voice now: the path's next */
        chord_tones(idx + tries);
        if (voice(n, &m))
            break;
    }
    if (!m) {                                    /* (none at all: the voicing as it is) */
        cp.left = (int32_t)(cp.cdur * EN_SR);
        return;
    }
#ifdef EN_HOST
    if (en_dbg_chord)
        en_dbg_chord(en_now_ms, ch_t, cp.sec);
#endif
    for (i = 0; i < W.nglass; i++)               /* lifted: those the new chord doesn't hold */
        if ((cp.held >> i & 1u) && !(m >> i & 1u) && i != cp.mel_g)
            lift(i, 0);
    add = (uint16_t)(m & ~cp.held);
    att = 0.8f + 3.4f * (1.0f - pf(P_SWELL));
    if (cp.sec == SEC_INTRO)
        att *= 1.4f;
    dt = 0.0f;
    for (i = 0; i < W.nglass; i++)               /* (the glasses are in pitch order, low to high) */
        if (add >> i & 1u) {
            int bass = !(m & ((1u << i) - 1u));
            float lv = (bass ? 0.13f : 0.10f) * cp.dyn * (0.92f + 0.16f * frand());
            later(dt, Q_RUB, i, lv, att, bass ? R_BASS : R_CHORD);
            dt += (0.25f + 0.7f * frand()) * (0.5f + 0.8f * (1.0f - pf(P_SWELL)));
        }
    cp.held = m;
    cp.left = (int32_t)(cp.cdur * (cp.sec == SEC_END ? 1.7f : 1.0f) * EN_SR);
    if (cp.mel_on && cp.k >= 1) {
        int pos = body ? (cp.k - 1) % np : 0;
        melody(m, pos, cp.k == cp.nk - 2, pos == 0);
    }
}

static void fingers(int32_t k)
{
    if (cp.left > 0)
        cp.left -= k;
    if (cp.left > 0)
        return;
    if (cp.sec == SEC_GAP && cp.k >= cp.nk - 1)
        passage_start();
    next_chord();
}

/* ------------------------------------------------------------- the world --- */
void en_world_fresh(int style, en_world_t *w)
{
    const table_t *t = tb(style);
    int i, n = t->ng > EN_NGLASS ? EN_NGLASS : t->ng;
    for (i = 0; i < (int)sizeof *w; i++)
        ((uint8_t *)w)[i] = 0;
    w->magic = EN_WORLD_MAGIC;
    w->style = (uint8_t)style;
    w->rng = en_hash(0x474C4153u, (uint32_t)style);
    w->rain = (uint16_t)(t->climate * 8);
    w->rain_to = (uint16_t)(150 + wrand(w, 300) + t->climate * 3);
    w->rain_left = (uint16_t)(20 + wrand(w, 40));
    w->squall_left = (uint16_t)((60 + wrand(w, 90)) * 16);
    w->sun_left = (uint16_t)((40 + wrand(w, 80)) * 16);
    w->nglass = (uint8_t)n;
    for (i = 0; i < n; i++) {                    /* low to high across the table */
        en_glass_t *g = &w->g[i];
        g->hi = (uint8_t)(t->dlo + t->span + (i * (t->dhi - t->dlo - t->span) + (n - 1) / 2) / (n - 1));
        g->lo = (uint8_t)(g->hi - t->span);
        g->x = (uint8_t)(16 + i * 208 / (n - 1));
        g->size = (uint8_t)(15 - i * 15 / (n - 1));
        g->water = (uint16_t)(3000 + wrand(w, 24000));
    }
    w->nleak = (uint8_t)(t->nleak > EN_NLEAK ? EN_NLEAK : t->nleak);
    for (i = 0; i < w->nleak; i++) {             /* the first in the middle, then low, then high */
        en_leak_t *l = &w->leak[i];
        int g = i == 0 ? n / 2 - 1 + wrand(w, 3) : i == 1 ? 1 + wrand(w, n / 3) : n - 2 - wrand(w, n / 3);
        l->target = (uint8_t)(g < 0 ? 0 : g >= n ? n - 1 : g);
        l->thresh = (uint8_t)(i * 45);
        l->period = (uint16_t)(i == 0 ? 3400 + wrand(w, 1200) : 1900 + wrand(w, 2600));
    }
}
int en_world_valid(const en_world_t *w, int style)
{
    int i;
    if (w->magic != EN_WORLD_MAGIC || w->style != style || w->nglass < 2 || w->nglass > EN_NGLASS ||
        w->nleak > EN_NLEAK || w->rain > 1000 || w->rain_to > 1000)
        return 0;
    for (i = 0; i < w->nglass; i++)
        if (w->g[i].lo > w->g[i].hi || w->g[i].hi > 30 || w->g[i].water > EN_WATER)
            return 0;
    for (i = 0; i < w->nleak; i++)
        if (w->leak[i].target >= w->nglass || w->leak[i].period < 500)
            return 0;
    return 1;
}

static int ff_on;                                /* the world runs silently (en_ff) */
static float rainf;                              /* the rain, finely */
static int32_t leak_left[EN_NLEAK];              /* samples to each drop */
static uint8_t leak_was;
static int32_t sec_left;                         /* samples to the world's next second */
static int sec_n;
static int squall_t = -1, sun_t = -1;            /* seconds into a squall, a sunbreak (-1: none) */

static float drops_f(void) { return 2.1f - 1.6f * pf(P_DROPS); }
static float leak_period(const en_leak_t *l)     /* ms, as it rains now */
{
    return (float)l->period * (1.7f - 0.9f * rainf) * drops_f() * (en_squall > 0.2f ? 0.45f : 1.0f);
}
static int leak_on(int i) { return rainf * 1000.0f >= 30.0f + (float)W.leak[i].thresh * 4.0f; }

/* a leak finds a new way: onto the emptiest glass not already under a leak */
static void leak_move(int i)
{
    int g, best = -1, k;
    uint32_t bw = 1u << 30;
    for (g = 0; g < W.nglass; g++) {
        int taken = 0;
        for (k = 0; k < W.nleak; k++)
            if (W.leak[k].target == g)
                taken = 1;
        if (!taken && W.g[g].water + (uint32_t)wrand(&W, 3000) < bw) {
            bw = W.g[g].water;
            best = g;
        }
    }
    if (best >= 0)
        W.leak[i].target = (uint8_t)best;
    DBG_EVENT(EV_LEAK, "the leak moves");
}

/* water in or out of a glass: its note follows (a glass ringing is let go, to be taken up again at its new note) */
static void water(int g, int dw)
{
    en_glass_t *gl = &W.g[g];
    int d0 = en_glass_deg(gl), w = (int)gl->water + dw;
    gl->water = (uint16_t)(w < 0 ? 0 : w > (int)EN_WATER ? (int)EN_WATER : w);
    if (en_glass_deg(gl) != d0) {
        en_retunes++;
        DBG_EVENT(EV_NONE, dw > 0 ? "a glass fills a note lower" : "a glass dries a note higher");
        if (!ff_on && (cp.held >> g & 1u)) {
            lift(g, 0);
            cp.held = (uint16_t)(cp.held & ~(1u << g));
        }
    }
}

/* a squall: the rain rushes for a few minutes, the leaks pour, a cascade of drops down the chord */
static void squall(void)
{
    int i, n = 0, gs[EN_NGLASS];
    float t = 0.0f;
    squall_t = 0;
    W.squalls++;
    DBG_EVENT(EV_SQUALL, "squall");
    if (ff_on)
        return;
    for (i = W.nglass - 1; i >= 0 && n < 7; i--)  /* the chord's glasses, high to low */
        if (tone_of(glass_cents(i)) >= 0)
            gs[n++] = i;
    for (i = 0; i < n; i++) {
        later(t, Q_PLINK, gs[i], 0.55f - 0.04f * (float)i, 0, R_CASCADE);
        t += 0.11f + 0.05f * frand() + 0.02f * (float)i;
    }
}
static void sunbreak(void)
{
    sun_t = 0;
    W.suns++;
    DBG_EVENT(EV_SUN, "sunbreak");
}

static void world_minute(void)
{
    int i;
    const table_t *t = tb(style_i);
    float rate = drift_rate(par[P_DRIFT]), ev = par[P_EVENTS] ? fm_exp2f((float)(par[P_EVENTS] - 50) / 25.0f) : 0.0f;
    uint16_t step = (uint16_t)(ev * 16.0f + 0.5f);
    W.minutes++;
    if (W.rain_left)
        W.rain_left--;
    if (!W.rain_left) {                          /* the weather turns */
        int r = wrand(&W, 100), dry = 60 - t->climate * 11 / 20;
        W.rain_to = (uint16_t)(r < dry ? 0 : r < dry + 40 ? 120 + wrand(&W, 280) : r < 94 ? 400 + wrand(&W, 350) :
                                                                                   750 + wrand(&W, 200));
        W.rain_left = (uint16_t)(25 + wrand(&W, 55));
    }
    W.rain = (uint16_t)(rainf * 1000.0f);
    for (i = 0; i < W.nleak; i++)                /* the leaks fill their glasses */
        if (leak_on(i)) {
            float drops = 60000.0f / leak_period(&W.leak[i]);
            water(W.leak[i].target, (int)(drops * 11.0f * rate * (squall_t >= 0 ? 2.5f : 1.0f)));
            if (W.g[W.leak[i].target].water >= EN_WATER - 200u && wrand(&W, 4) == 0)
                leak_move(i);                    /* brimful: the drip finds another way */
        }
    if (rainf < 0.08f)                           /* dry: they evaporate */
        for (i = 0; i < W.nglass; i++)
            water(i, -(int)(75.0f * rate * (1.0f - rainf / 0.08f) * (sun_t >= 0 ? 1.6f : 1.0f)));
    if (step) {
        if (W.squall_left > step)
            W.squall_left = (uint16_t)(W.squall_left - step);
        else {
            W.squall_left = (uint16_t)((70 + wrand(&W, 110) - t->climate / 3) * 16);
            if (squall_t < 0 && sun_t < 0)
                squall();
        }
        if (W.sun_left > step)
            W.sun_left = (uint16_t)(W.sun_left - step);
        else {
            W.sun_left = (uint16_t)((50 + wrand(&W, 100) + t->climate / 2) * 16);
            if (squall_t < 0 && sun_t < 0)
                sunbreak();
        }
    }
}

/* a squall's strength: up over 30 s, held a minute and a half, down over two minutes */
static float squall_at(int s)
{
    return s < 0 ? 0.0f : s < 30 ? (float)s / 30.0f : s < 120 ? 1.0f : s < 240 ? 1.0f - (float)(s - 120) / 120.0f : 0.0f;
}
/* a sunbreak's: up over 20 s, held a minute and a half, down over a minute */
static float sun_at(int s)
{
    return s < 0 ? 0.0f : s < 20 ? (float)s / 20.0f : s < 110 ? 1.0f : s < 170 ? 1.0f - (float)(s - 110) / 60.0f : 0.0f;
}

static void world_second(void)
{
    float target = (float)W.rain_to * 0.001f;
    if (squall_t >= 0) {
        en_squall = squall_at(squall_t);
        target = fm_maxf(target, 0.45f + 0.55f * en_squall);
        if (++squall_t > 240) {
            squall_t = -1;
            en_squall = 0.0f;
            if (W.nleak)
                leak_move(wrand(&W, W.nleak));   /* the wind has moved the drip */
        }
    }
    if (sun_t >= 0) {
        en_sun = sun_at(sun_t);
        target *= 1.0f - en_sun;
        if (++sun_t > 170) {
            sun_t = -1;
            en_sun = 0.0f;
        }
    }
    rainf += (target - rainf) * (squall_t >= 0 ? 1.0f / 25.0f : 1.0f / 240.0f);
    en_rain = rainf;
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

/* the leaks: each on its own period while it rains enough for it */
static void leaks(int32_t k)
{
    int i;
    uint8_t on = 0;
    for (i = 0; i < W.nleak; i++) {
        en_leak_t *l = &W.leak[i];
        if (!leak_on(i)) {
            en_leak_next[i] = 0;
            continue;
        }
        on |= (uint8_t)(1u << i);
        if (!(leak_was >> i & 1u))               /* it starts: somewhere in its period */
            leak_left[i] = (int32_t)(leak_period(l) * (0.3f + 0.7f * frand()) * 44.1f);
        leak_left[i] -= k;
        if (leak_left[i] <= 0) {
            int g = l->target, c = glass_cents(g);
            float v = (0.42f + 0.3f * frand()) * (0.8f + 0.3f * rainf) * (tone_of(c) >= 0 ? 1.0f : 0.6f);
            plink(g, v, R_DROP);
            leak_left[i] += (int32_t)(leak_period(l) * (0.96f + 0.08f * frand()) * 44.1f);
            if (leak_left[i] < 3000)
                leak_left[i] = 3000;
        }
        en_leak_next[i] = en_now_ms + (uint32_t)(leak_left[i] / 44);
    }
    leak_was = on;
}

static void world_take(void)                     /* after a new world: its derived state */
{
    int i;
    rainf = (float)W.rain * 0.001f;
    en_rain = rainf;
    squall_t = sun_t = -1;
    en_squall = en_sun = 0.0f;
    for (i = 0; i < EN_NLEAK; i++)
        leak_left[i] = (int32_t)((0.5f + 2.0f * frand()) * EN_SR);
    leak_was = 0;
    for (i = 0; i < EN_NGLASS; i++) {
        gv[i].on = 0;
        gv[i].amp = gv[i].amp1 = gv[i].tc = gv[i].tk = 0.0f;
        en_rub[i] = 0.0f;
        en_cents[i] = (int16_t)(i < W.nglass ? glass_cents(i) - tb(style_i)->tonic * 100 : 0);
    }
    cp.held = 0;
    cp.mel_g = -1;
    cp.k = cp.nk = 0;
    cp.sec = SEC_GAP;
    cp.left = (int32_t)(0.6f * EN_SR);
    en_section = SEC_GAP;
    en_mel_glass = 255;
    chord_tones(0);
    world_publish();
}

/* a key: a finger round the glass nearest its note, while it is held */
static uint8_t key_g[128];
static void key(int note, int vel)
{
    int g, best = -1, bd = 1 << 30;
    note &= 127;
    if (!vel) {
        if (key_g[note]) {
            lift(key_g[note] - 1, 1);
            key_g[note] = 0;
        }
        return;
    }
    for (g = 0; g < W.nglass; g++) {
        int d = glass_cents(g) - note * 100;
        d = d < 0 ? -d : d;
        if (d < bd) {
            bd = d;
            best = g;
        }
    }
    if (best < 0 || par[P_TOUCH] == 0)
        return;
    key_g[note] = (uint8_t)(best + 1);
    rub(best, (0.07f + 0.1f * pf(P_TOUCH)) * (0.6f + 0.4f * (float)vel / 127.0f), 0.35f, R_KEY);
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
    for (i = 0; i < NV; i++)
        pv[i].on = 0;
    for (i = 0; i < EN_NGLASS; i++) {
        gv[i].on = 0;
        gv[i].amp = gv[i].amp1 = gv[i].tc = gv[i].tk = 0.0f;
    }
    for (i = 0; i < NPEND; i++)
        pend[i].used = 0;
    for (i = 0; i < 128; i++)
        key_g[i] = 0;
    cp.held = 0;
    cp.mel_g = -1;
}

static void play_on(int on)
{
    int i;
    if (on && !en_playing) {
        en_playing = 1;
        for (i = 0; i < EN_NLEAK; i++)
            leak_left[i] = (int32_t)((0.5f + 1.5f * frand()) * EN_SR);
        leak_was = 0;
        cp.k = cp.nk = 0;
        cp.sec = SEC_GAP;
        cp.left = (int32_t)(0.4f * EN_SR);
    } else if (!on && en_playing) {              /* resting: the fingers lift; what rings, rings on */
        en_playing = 0;
        passage_end(1.0f);
        for (i = 0; i < NPEND; i++)
            pend[i].used = 0;
        for (i = 0; i < EN_NLEAK; i++)
            en_leak_next[i] = 0;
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
                world_take();
            }
            break;
        }
        case C_PLAY: play_on(a); break;
        case C_NEXT:
            if (en_playing) {
                passage_end(2.0f);
                cp.k = cp.nk = 0;
            }
            break;
        case C_FF: ff(b); break;
        case C_EVENT:
            if (a == EV_SQUALL && squall_t < 0)
                squall();
            else if (a == EV_SUN && sun_t < 0)
                sunbreak();
            else if (a == EV_LEAK && W.nleak)
                leak_move(irand(W.nleak));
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
    quiet();
    style_i = 0;
    en_style_i = 0;
    en_playing = 0;
    en_notes_played = 0;
    en_retunes = 0;
    sec_left = (int32_t)EN_SR;
    sec_n = 0;
    en_world_fresh(0, &W);
    world_take();
}

static float hp_l, hp_r, lev, rp_l, rp_r, rp_l2, rp_r2, rb_l, rb_r, tick_a, tick_lp, tick_hp, tick_p, rain_g, gust_ph;
static float vu_acc_l, vu_acc_r, sh_l[BLK], sh_r[BLK];
static uint32_t vu_n;

static void render_glasses(uint32_t n)
{
    int i, voices = 0;
    uint32_t j;
    float tone = pf(P_TONE), sh = g_shim * (1.0f + 1.6f * en_sun), gg = g_glass;
    float kr = 1.0f - fm_expf(-(float)BLK / (1.4f * EN_SR));   /* a lifted glass: rings away over seconds */
    float raspk = fm_expf(-(float)BLK / (0.12f * EN_SR)), hpa = onepole(2600.0f + 2500.0f * tone);
    float rsteady = 0.012f + 0.02f * tone;
    for (j = 0; j < n; j++)
        sh_l[j] = sh_r[j] = 0.0f;
    for (i = 0; i < W.nglass; i++) {
        gv_t *v = &gv[i];
        float t, a0, a1, da, m, ph, phb, ph2, inc, incb, bd, h2, h3, s2, s4, ras, hp, gl, gr, sgl, sgr, tw1, tw2;
        if (!v->on)
            continue;
        t = fm_maxf(v->tc, v->tk);
        if (t > v->amp1)
            v->amp1 += (t - v->amp1) * v->ka;
        else
            v->amp1 += (t - v->amp1) * kr;
        a0 = v->amp;
        v->amp += (v->amp1 - v->amp) * (t > v->amp ? v->ka : kr * 0.6f);
        if (t <= 0.0f && v->amp < 3e-5f) {
            v->on = 0;
            v->amp = v->amp1 = 0.0f;
            en_rub[i] = 0.0f;
            continue;
        }
        voices++;
        en_rub[i] = fm_minf(v->amp * 7.0f, 1.0f);
        v->rot = wrap1(v->rot + v->rotk);
        v->br = wrap1(v->br + v->brk);
        v->tw1 = wrap1(v->tw1 + v->twk1);
        v->tw2 = wrap1(v->tw2 + v->twk2);
        m = (1.0f + 0.09f * sn(v->rot)) * (1.0f + 0.13f * sn(v->br)) * v->rg;
        a1 = v->amp * m;
        a0 = a0 * m;
        da = (a1 - a0) / (float)n;
        tw1 = sn(v->tw1);
        tw2 = sn(v->tw2);
        s2 = v->s2 * (0.25f + 0.75f * tw1 * tw1) * sh;
        s4 = v->s4 * (0.2f + 0.8f * tw2 * tw2) * sh;
        if (gg < 1e-6f && sh < 1e-6f)
            continue;
        ph = v->ph, phb = v->phb, inc = v->inc, incb = v->incb, bd = v->bd, h2 = v->h2, h3 = v->h3;
        ras = v->rasp * gg, hp = v->hp, gl = v->gl, gr = v->gr, sgl = gr * 0.9f, sgr = gl * 0.9f;
        for (j = 0; j < n; j++) {
            float x1, x2, x3, x4, s, z;
            ph = wrap1(ph + inc);
            phb = wrap1(phb + incb);
            ph2 = ph + ph;
            ph2 = ph2 >= 1.0f ? ph2 - 1.0f : ph2;
            x1 = sn(ph);
            x2 = sn(ph2);
            x3 = ph2 + ph;
            x3 = x3 >= 2.0f ? x3 - 2.0f : x3 >= 1.0f ? x3 - 1.0f : x3;
            x3 = sn(x3);
            x4 = ph2 + ph2;
            x4 = sn(x4 >= 1.0f ? x4 - 1.0f : x4);
            s = (x1 + bd * sn(phb) + h2 * x2 + h3 * x3) * a0 * gg;
            z = noise(&nrng) * ras;              /* the friction's rasp */
            hp += (z - hp) * hpa;
            s += (z - hp) * a0 * 1.4f;
            bufl[j] += s * gl;
            bufr[j] += s * gr;
            z = (s2 * x2 + s4 * x4) * a0;        /* the shimmer: its own pan, mostly room */
            sh_l[j] += z * sgl;
            sh_r[j] += z * sgr;
            a0 += da;
        }
        v->ph = ph, v->phb = phb, v->hp = hp;
        v->rasp = rsteady + (v->rasp - rsteady) * raspk;   /* (then a faint grain while it is rubbed) */
    }
    for (j = 0; j < n; j++) {
        float d = bufl[j] + bufr[j];
        rvin[j] += d * (0.22f + 0.32f * pf(P_ROOM)) + (sh_l[j] + sh_r[j]) * 0.9f;
        bufl[j] += sh_l[j] * 0.35f;
        bufr[j] += sh_r[j] * 0.35f;
    }
    en_voices = (uint8_t)voices;
}

static void render_drops(uint32_t n)
{
    int i, m, k = 0;
    uint32_t j;
    float vb[BLK], g = g_ring;
    for (i = 0; i < NV; i++) {
        pv_t *v = &pv[i];
        float nz = v->nz, nzk = v->nzk, nza = v->nza, nlp = v->nzlp, gl, gr;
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
        if (v->nm > 1 && v->lvl < 2e-3f)
            v->nm = 1;                           /* the overtones gone first */
        if (nz > 1e-5f) {
            for (j = 0; j < n; j++) {
                nlp += (noise(&nrng2) * nz - nlp) * nza;
                nz *= nzk;
                vb[j] += nlp;
            }
            v->nz = nz;
            v->nzlp = nlp;
        }
        gl = v->gl * g, gr = v->gr * g;
        for (j = 0; j < n; j++) {
            bufl[j] += vb[j] * gl;
            bufr[j] += vb[j] * gr;
            rvin[j] += vb[j] * g * 0.4f;
        }
        if (v->lvl < 5e-5f && v->nz < 1e-5f)
            v->on = 0;
    }
    if (k > en_voices)
        en_voices = (uint8_t)(en_voices + k);
}

/* the rain on the window (the ambience): a soft patter (band-limited noise, a gust now and then), drops ticking on
 * the pane, a low drum on the sill */
static void render_rain(uint32_t n)
{
    uint32_t j;
    float r = fm_clampf(rainf + 0.25f * en_squall, 0.0f, 1.2f), lvl, gust, la = onepole(5200.0f), ha = onepole(900.0f);
    float ba = onepole(240.0f), tg;
    rain_g += ((en_playing ? 1.0f : 0.0f) - rain_g) * fm_minf((float)n / (EN_SR * 3.0f), 1.0f);
    gust_ph = wrap1(gust_ph + (float)n * 0.043f / EN_SR);
    gust = 0.8f + 0.2f * sn(gust_ph) + 0.25f * en_squall;
    lvl = g_rain * rain_g * fm_sqrtf(r) * r * 0.14f * gust;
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
        rvin[j] += (sl + sr) * lvl * 0.12f;
    }
    /* drops on the pane: little ticks, more as it rains harder */
    tg = g_rain * rain_g;
    if (en_playing && frand() < (float)n * (2.0f + 30.0f * r * r) / EN_SR) {
        tick_a = tg * (0.025f + 0.07f * frand()) * (0.4f + 0.6f * r);
        tick_p = frand() * 2.0f - 1.0f;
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
            rvin[j] += y * 0.2f;
            tick_a *= d;
        }
    }
}

static void render_space(uint32_t n)
{
    uint32_t j;
    float room = pf(P_ROOM), tone = pf(P_TONE), damp = 0.5f - 0.32f * tone + 0.12f * (1.0f - room);
    float wet = 0.32f + 0.55f * room;
    int i;
    float t60 = 1.0f + 4.6f * room;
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
            int g, type, role;
            float pa, pb;
            pend[i].wait -= k;
            if (pend[i].wait > 0)
                continue;
            g = pend[i].g, type = pend[i].type, role = pend[i].role, pa = pend[i].a, pb = pend[i].b;
            pend[i].used = 0;                    /* (free now: what it starts may take its slot) */
            switch (type) {
            case Q_RUB:
                if (cp.held >> g & 1u)
                    rub(g, pa, pb, role);
                break;
            case Q_MEL:                          /* the melody onto a glass; off the one before */
                if (!(cp.held >> g & 1u)) {
                    if (cp.mel_g >= 0 && cp.mel_g != g)
                        later(0.25f, Q_MLIFT, cp.mel_g, 0, 0, 0);
                    rub(g, pa, pb, R_MEL);
                    cp.mel_g = g;
                    en_mel_glass = (uint8_t)g;
                }
                break;
            case Q_MLIFT:
                if (cp.held >> g & 1u)
                    break;
                if (g != cp.mel_g)
                    lift(g, 0);
                else {
                    int j, again = 0;            /* (unless a later note takes it up again) */
                    for (j = 0; j < NPEND; j++)
                        if (pend[j].used && pend[j].type == Q_MEL && pend[j].wait < (int32_t)(0.3f * EN_SR))
                            again = 1;
                    if (!again) {
                        lift(g, 0);
                        cp.mel_g = -1;
                        en_mel_glass = 255;
                    }
                }
                break;
            case Q_LIFT: lift(g, 0); break;
            case Q_PLINK: plink(g, pa, role); break;
            }
        }
}

void en_render(int32_t *out, uint32_t n, uint32_t gain_q12)
{
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 2.0f;
    static uint32_t pub;
    drain();
    g_glass = en_mix_gain(par[P_MGLASS]);
    g_ring = en_mix_gain(par[P_MRING]);
    g_shim = en_mix_gain(par[P_MSHIM]);
    g_rain = en_mix_gain(par[P_MRAIN]);
    while (n) {
        uint32_t k = n > BLK ? BLK : n, j;
        if (en_playing) {
            sec_left -= (int32_t)k;
            while (sec_left <= 0) {
                sec_left += (int32_t)EN_SR;
                world_second();
            }
            leaks((int32_t)k);
            fingers((int32_t)k);
        }
        pending((int32_t)k);
        clock_ms(k);
        for (j = 0; j < k; j++)
            bufl[j] = bufr[j] = rvin[j] = 0.0f;
        render_glasses(k);
        render_drops(k);
        render_rain(k);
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
