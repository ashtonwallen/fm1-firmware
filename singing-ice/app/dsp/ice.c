/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * SINGING ICE: ashtonwallen, 2026 */
/* The instrument (ice.h). One compilation unit, -O2. The command queue and the render's shape are AMB-1's (by way
 * of FELT PIANO, CAVE and GLASS HARP). */
#include "ice.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Ice", 0, 100, 50},    {"Pace", 0, 100, 50},  {"Booms", 0, 100, 50}, {"Sweep", 0, 100, 50},
    {"Lake", 0, 100, 60},   {"Echo", 0, 100, 50},  {"Tone", 0, 100, 50},  {"Width", 0, 100, 70},
    {"Drift", 0, 100, 50},  {"Events", 0, 100, 50}, {"Touch", 0, 100, 70},
    {"Ice", 0, 100, EN_MIX0}, {"Air", 0, 100, 56}, {"Drone", 0, 100, EN_MIX0}, {"Sky", 0, 100, EN_MIX0},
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
/* Drift: x0.25 .. x4 the weather's natural pace */
static float drift_rate(int v) { return fm_exp2f((float)(v - 50) * (1.0f / 25.0f)); }
void en_param_text(int i, int v, char *buf)
{
    if (i == P_DRIFT) {                          /* the pace, in percent of nature's */
        uint32_t x = (uint32_t)(drift_rate(v) * 100.0f + 0.5f);
        put_s(put_u(buf, x > 100u ? (x + 5u) / 10u * 10u : x), "%");
    } else if ((i == P_EVENTS || i == P_BOOMS || i == P_ECHO) && v == 0) {
        put_s(buf, "None");
    } else if (i == P_TOUCH && v == 0) {
        put_s(buf, "Off");
    } else if (i >= P_MICE && i <= P_MSKY) {     /* the mix: in dB */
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

/* -------------------------------------------------------------- presets --- */
/* Tuning sets: cents above the tonic, an octave's worth; none has a semitone in it. Chords: three tones each, cents
 * above the tonic (mod 1200), the root first; two curated paths, the first for milder hours, the second for the
 * coldest (tests/host/ice_test.c checks every tone is in the set and none sits a minor ninth over its root). */
typedef struct {
    const char *name;
    int8_t v[P_NSTYLE];
    uint8_t tonic, n;                            /* degree 0 (MIDI); notes an octave */
    int16_t cents[6];
    uint8_t npath[2];
    int16_t path[2][4][3];
    uint8_t ice;                                 /* the lowest pew (MIDI) */
    uint8_t chord;                               /* a chord's length, seconds at Pace 50 */
    uint8_t climate, windy, skate, aurora;       /* how cold, how windy; skaters, auroras: how often (%) */
    uint8_t echo;                                /* the far shore's echo, centiseconds */
    uint8_t sky;                                 /* its sky (the screen) */
    uint8_t trim;                                /* its level, % */
    const char *scale;
} table_t;

#define PENT_MAJ {0, 200, 400, 700, 900}
#define PENT_MIN {0, 300, 500, 700, 1000}
static const table_t TABLES[EN_NSTYLES] = {
    /*                 Ice Pac Bmb Swp Lak Ech Ton Wid Dri Evt */
    {"Ice Heave",     {50, 50, 50, 50, 60, 50, 50, 70, 50, 50}, 50, 5, PENT_MAJ, {4, 4},
     {{{0, 400, 700}, {900, 0, 400}, {200, 700, 900}, {700, 900, 200}},
      {{0, 400, 700}, {700, 900, 200}, {900, 0, 400}, {200, 700, 900}}},
     66, 55, 60, 40, 30, 30, 64, 0, 100, "major pentatonic"},
    {"Bob House",     {35, 40, 30, 40, 40, 35, 40, 60, 50, 40}, 45, 5, PENT_MIN, {4, 4},
     {{{0, 300, 700}, {300, 700, 1000}, {500, 1000, 0}, {700, 1000, 500}},
      {{0, 300, 700}, {700, 1000, 500}, {300, 700, 1000}, {500, 1000, 0}}},
     64, 60, 45, 25, 25, 20, 42, 1, 104, "minor pentatonic"},
    {"Forty Below",   {70, 60, 80, 55, 70, 55, 45, 75, 55, 60}, 48, 5, {0, 300, 500, 800, 1000}, {4, 4},
     {{{0, 300, 1000}, {800, 0, 300}, {500, 800, 0}, {1000, 300, 500}},
      {{500, 800, 0}, {0, 300, 1000}, {800, 0, 300}, {300, 1000, 0}}},
     65, 50, 92, 45, 15, 35, 70, 2, 94, "dark pentatonic"},
    {"Chandelier",    {60, 55, 15, 25, 55, 40, 65, 70, 50, 50}, 52, 5, PENT_MAJ, {4, 4},
     {{{0, 400, 700}, {700, 900, 200}, {900, 0, 400}, {200, 700, 900}},
      {{0, 400, 700}, {900, 0, 400}, {700, 900, 200}, {200, 700, 900}}},
     73, 45, 30, 30, 35, 30, 48, 3, 100, "major pentatonic"},
    {"Seiche",        {40, 25, 55, 60, 85, 75, 45, 80, 45, 45}, 53, 5, {0, 200, 500, 700, 1000}, {4, 4},
     {{{0, 500, 700}, {1000, 200, 500}, {500, 700, 0}, {700, 1000, 200}},
      {{700, 1000, 200}, {1000, 200, 500}, {500, 700, 0}, {0, 500, 700}}},
     65, 75, 60, 35, 20, 35, 85, 4, 100, "suspended pentatonic"},
    {"Green Curtain", {40, 35, 35, 45, 75, 55, 55, 85, 50, 70}, 55, 5, {0, 200, 400, 600, 900}, {4, 4},
     {{{0, 400, 900}, {200, 600, 900}, {900, 0, 400}, {600, 900, 200}},
      {{900, 0, 400}, {200, 600, 900}, {0, 400, 900}, {600, 900, 200}}},
     67, 65, 55, 25, 20, 95, 60, 5, 100, "Lydian pentatonic"},
    {"Skate Key",     {55, 60, 40, 45, 55, 45, 55, 70, 50, 55}, 46, 5, {0, 200, 500, 700, 900}, {4, 4},
     {{{0, 200, 700}, {500, 900, 0}, {200, 500, 900}, {700, 900, 200}},
      {{900, 0, 700}, {500, 900, 0}, {0, 200, 700}, {700, 900, 200}}},
     65, 50, 50, 35, 90, 30, 52, 6, 100, "open pentatonic"},
    {"Thermal Crack", {55, 45, 50, 85, 70, 60, 60, 80, 50, 50}, 51, 5, {0, 204, 386, 702, 884}, {4, 4},
     {{{0, 386, 702}, {884, 0, 386}, {386, 702, 204}, {702, 884, 204}},
      {{0, 386, 702}, {204, 702, 0}, {884, 0, 386}, {702, 884, 204}}},
     64, 55, 65, 35, 25, 35, 74, 7, 100, "just pentatonic"},
    {"Auger Hole",    {50, 55, 40, 40, 35, 30, 55, 60, 50, 50}, 52, 5, PENT_MIN, {4, 4},
     {{{0, 300, 700}, {500, 1000, 0}, {300, 700, 1000}, {700, 1000, 500}},
      {{0, 300, 700}, {300, 700, 1000}, {700, 1000, 500}, {500, 1000, 0}}},
     67, 50, 55, 30, 40, 25, 38, 8, 100, "minor pentatonic"},
    {"Cassiopeia",    {35, 30, 25, 55, 80, 60, 65, 90, 45, 50}, 50, 5, {0, 204, 386, 702, 969}, {3, 3},
     {{{0, 386, 702}, {702, 204, 0}, {0, 969, 386}},
      {{0, 969, 386}, {702, 204, 0}, {0, 386, 702}}},
     69, 70, 60, 15, 20, 45, 80, 9, 100, "harmonic series"},
    {"Ice Road",      {50, 40, 60, 65, 90, 85, 45, 85, 50, 50}, 47, 5, {0, 316, 498, 702, 1018}, {4, 4},
     {{{0, 316, 702}, {316, 702, 1018}, {498, 1018, 0}, {702, 1018, 498}},
      {{0, 316, 702}, {702, 1018, 498}, {316, 702, 1018}, {498, 1018, 0}}},
     64, 60, 70, 45, 30, 30, 92, 10, 100, "just minor"},
    {"Wolf Hour",     {30, 25, 50, 50, 75, 60, 35, 75, 40, 40}, 44, 5, PENT_MIN, {4, 4},
     {{{0, 300, 700}, {700, 1000, 500}, {500, 1000, 0}, {300, 700, 1000}},
      {{0, 300, 700}, {500, 1000, 0}, {700, 1000, 500}, {0, 300, 700}}},
     63, 75, 85, 30, 10, 30, 80, 11, 104, "minor pentatonic"},
    {"Open Lead",     {40, 45, 35, 45, 60, 45, 50, 70, 60, 55}, 45, 5, PENT_MAJ, {4, 4},
     {{{0, 400, 700}, {700, 900, 200}, {900, 0, 400}, {200, 700, 900}},
      {{900, 0, 400}, {0, 400, 700}, {200, 700, 900}, {700, 900, 200}}},
     64, 55, 45, 90, 25, 30, 66, 12, 98, "major pentatonic"},
};
static const table_t *tb(int i) { return &TABLES[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return tb(i)->name; }
const char *en_style_scale(int i) { return tb(i)->scale; }
int en_style_tonic(int i) { return tb(i)->tonic; }
int en_style_nset(int i) { return tb(i)->n; }
int en_style_sky(int i) { return tb(i)->sky; }
int en_style_nchord(int i, int path) { return tb(i)->npath[path & 1]; }
void en_style_chord(int i, int path, int k, int16_t *tones)
{
    const table_t *t = tb(i);
    int p = path & 1, j;
    for (j = 0; j < 3; j++)
        tones[j] = t->path[p][k % t->npath[p]][j];
}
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
volatile uint8_t en_playing, en_style_i, en_chord_pc, en_chord_q, en_singing, en_voices;
volatile float en_cold, en_wind, en_aurora, en_snap, en_skate, en_skate_x, en_drone, en_sky, en_vu_l, en_vu_r;
volatile uint32_t en_now_ms, en_last_note_ms, en_notes_played;
volatile en_logn_t EN_LOG[EN_NLOG];
volatile uint32_t en_log_w;
#ifdef EN_HOST
void (*en_dbg_note)(uint32_t ms, int cents, float vel, int role);
void (*en_dbg_chord)(uint32_t ms, const int16_t *tones);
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
static uint32_t rng = 0x9E3779B9u, nrng = 0x2545F491u, nrng2 = 0x1B873593u, nrng3 = 0x68E31DA4u;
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
static inline float blk_k(float sec) { return fm_expf(-64.0f / (sec * EN_SR)); }   /* a decay a block */

#define BLK 64
static float bufl[BLK], bufr[BLK], rvin[BLK], ecin[BLK];
static float g_ice, g_air, g_drone, g_sky, g_trim;   /* the mix, as gains */
static float play_g;                             /* playing (1) or resting (0), smoothed */

/* -------------------------------------------------------------- harmony --- */
static int16_t ch_t[3];                          /* the chord: cents above the tonic, root first */
static int tone_of(int cents)                    /* a tone of the chord? which (0 the root, 1, 2), else -1 */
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
/* a chord tone k placed at or above lo (cents above MIDI 0) */
static int tone_at(int k, int lo)
{
    int c = tb(style_i)->tonic * 100 + ch_t[k % 3];
    while (c < lo)
        c += 1200;
    while (c - 1200 >= lo)
        c -= 1200;
    return c;
}

/* the pews' notes: the set between the preset's lowest pew and 20 semitones over, low to high */
#define NIG 16
static int16_t ig[NIG];
static int ig_n;
static void build_ig(void)
{
    const table_t *t = tb(style_i);
    int d, c;
    ig_n = 0;
    for (d = 0; d < 60 && ig_n < NIG; d++) {
        c = en_deg_cents(style_i, d);
        if (c >= t->ice * 100 && c <= t->ice * 100 + 2000)
            ig[ig_n++] = (int16_t)c;
    }
}
/* the index in ig of the chord tone nearest to cents (home: only the root or the third) */
static int near_tone(int cents, int home)
{
    int i, best = -1, bd = 1 << 30;
    for (i = 0; i < ig_n; i++) {
        int to = tone_of(ig[i]), d = ig[i] - cents;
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

static void log_it(int kind, int cents, float vel, float pan)
{
    volatile en_logn_t *l = &EN_LOG[en_log_w % EN_NLOG];
    l->on = en_now_ms ? en_now_ms : 1u;
    l->kind = (uint8_t)kind;
    l->vel = (uint8_t)fm_clampf(vel * 127.0f, 1.0f, 127.0f);
    l->pc = (int8_t)en_cents_pc(cents);
    l->pan = (int8_t)fm_clampf(pan * 100.0f, -100.0f, 100.0f);
    BARRIER();
    en_log_w = en_log_w + 1u;
}
static void pan_g(float pan, float *gl, float *gr)
{
    float p = fm_clampf(pan, -1.0f, 1.0f) * (0.15f + 0.85f * pf(P_WIDTH));
    *gl = 0.8f * (1.0f - 0.75f * p);
    *gr = 0.8f * (1.0f + 0.75f * p);
}

/* ---- the pews: a sine (and its octave, fading) falling fast from high onto its note, as a flexural wave in the ice
 * arrives highest first; the note rings on. Star glints and the tiny tinkles are pews too */
#define NPW 10
typedef struct {
    float ph, base, d, dk;                       /* phase; the note's step; the step above it, its decay a sample */
    float ea, eak, er, erk, peak, a;             /* attack (1 - ea) and ring envelopes; level; last block's */
    float h, hf, hk;                             /* the octave: now, its floor, its fall a block */
    float gl, gr, send, esend;
    uint8_t on, sky;
} pw_t;
static pw_t pw[NPW];
static pw_t *pw_get(void)
{
    int i;
    pw_t *v = &pw[0];
    float lo = 1e9f;
    for (i = 0; i < NPW; i++)
        if (!pw[i].on)
            return &pw[i];
    for (i = 0; i < NPW; i++) {
        float l = pw[i].peak * pw[i].er;
        if (l < lo) {
            lo = l;
            v = &pw[i];
        }
    }
    return v;
}
static void pew(int cents, float lvl, float pan, int kind, int role)
{
    pw_t *v = pw_get();
    float f = ctof((float)cents), sweep = pf(P_SWEEP), tone = pf(P_TONE), span, tauv, ring, att, f0;
    if (kind == K_GLINT) {
        span = 0.0f, tauv = 0.01f, att = 0.05f, ring = 2.2f;
    } else if (kind == K_TINKLE) {
        span = 0.4f + 1.2f * sweep, tauv = 0.012f + 0.02f * sweep, att = 0.004f, ring = 0.35f + 0.4f * frand();
    } else {
        span = (1.0f + 2.8f * sweep) * (0.8f + 0.4f * frand());
        tauv = (0.03f + 0.12f * sweep) * (0.85f + 0.3f * frand());
        att = 0.006f;
        ring = (2.0f + 1.6f * pf(P_LAKE)) * fm_clampf(fm_exp2f((6800.0f - (float)cents) / 2400.0f), 0.6f, 1.5f);
        if (kind == K_FAR) {
            span *= 0.6f, tauv *= 1.5f, att = 0.015f, ring *= 1.2f;
        }
    }
    f0 = f * fm_exp2f(span);
    if (f0 > 5200.0f)                            /* (the top of a sweep: bright, never piercing) */
        f0 = f > 5200.0f ? f : 5200.0f;
    if (cents > 7600)                            /* (high notes sit back) */
        lvl *= fm_exp2f((7600.0f - (float)cents) / 2000.0f);
    v->ph = 0.0f;
    v->base = f / EN_SR;
    v->d = (f0 - f) / EN_SR;
    v->dk = fm_expf(-1.0f / (tauv * EN_SR));
    v->ea = 1.0f;
    v->eak = blk_k(att);
    v->er = 1.0f;
    v->erk = fm_expf(-6.9078f * (float)BLK / (ring * EN_SR));
    v->peak = lvl;
    v->a = 0.0f;
    v->h = (kind == K_GLINT ? 0.05f : 0.15f + 0.3f * tone) * (kind == K_FAR ? 0.4f : 1.0f);
    v->hf = kind == K_GLINT ? 0.03f : 0.04f + 0.1f * tone;
    v->hk = blk_k(0.15f);
    pan_g(pan, &v->gl, &v->gr);
    v->sky = kind == K_GLINT;
    v->send = kind == K_FAR ? 0.9f : kind == K_GLINT ? 0.8f : 0.3f + 0.35f * pf(P_LAKE);
    v->esend = kind == K_GLINT || kind == K_TINKLE ? 0.0f : kind == K_FAR ? 0.35f : 1.0f;
    v->on = 1;
    en_notes_played++;
    en_last_note_ms = en_now_ms;
    DBG_NOTE(cents, lvl, role);
    (void)role;
    if (kind != K_GLINT)
        log_it(kind, cents, fm_minf(lvl * 6.0f, 1.0f), pan);
}

/* ---- the booms: a deep tuned note that drops onto its pitch, a soft thud of low noise, the sound travelling across
 * the lake (its pan moving). Soft at the start: far off, never a crack at the ear */
#define NBM 3
typedef struct {
    float ph, base, d, dk;
    float ea, eak, er, erk, peak, a;
    float nz, nzk, lp1, lp2;
    float pan, dpan, send;
    uint8_t on;
} bm_t;
static bm_t bm[NBM];
static void boom(int cents, float lvl, float pan)
{
    int i;
    bm_t *v = &bm[0];
    float f = ctof((float)cents), lo = 1e9f, ring = 3.0f + 2.5f * pf(P_LAKE);
    for (i = 0; i < NBM; i++) {
        float l = bm[i].on ? bm[i].peak * bm[i].er : 0.0f;
        if (l < lo) {
            lo = l;
            v = &bm[i];
        }
    }
    v->ph = 0.0f;
    v->base = f / EN_SR;
    v->d = f * 0.19f / EN_SR;                    /* (a drop of three semitones onto the note) */
    v->dk = fm_expf(-1.0f / (0.09f * EN_SR));
    v->ea = 1.0f;
    v->eak = blk_k(0.03f);
    v->er = 1.0f;
    v->erk = fm_expf(-6.9078f * (float)BLK / (ring * EN_SR));
    v->peak = lvl;
    v->a = 0.0f;
    v->nz = lvl * (1.6f + 1.6f * pf(P_TONE));
    v->nzk = blk_k(0.3f);
    v->pan = pan;
    v->dpan = -1.5f * pan * (float)BLK / (ring * 0.6f * EN_SR);
    v->send = 0.25f + 0.4f * pf(P_LAKE);
    v->on = 1;
    W.booms++;
    en_notes_played++;
    en_last_note_ms = en_now_ms;
    DBG_NOTE(cents, lvl, R_BOOM);
    log_it(K_BOOM, cents, fm_minf(lvl * 3.0f, 1.0f), pan);
}

/* ---- the groans: a slow low moan settling onto a chord tone (two-operator FM, its index breathing) */
#define NGR 2
typedef struct {
    float ph, base, d, dk, idx, lfo, lfok;
    float a, at, ka, kr;
    int32_t hold;                                /* blocks to the release */
    float gl, gr, send;
    uint8_t on;
} gr_t;
static gr_t gr[NGR];
static void groan(int cents, float lvl, float pan)
{
    gr_t *v = gr[0].on ? (gr[1].on ? (gr[0].a < gr[1].a ? &gr[0] : &gr[1]) : &gr[1]) : &gr[0];
    float f = ctof((float)cents);
    v->ph = 0.0f;
    v->base = f / EN_SR;
    v->d = f * (fm_exp2f(-45.0f / 1200.0f) - 1.0f) / EN_SR;   /* (settling up onto the note) */
    v->dk = fm_expf(-1.0f / (0.7f * EN_SR));
    v->idx = 0.05f + 0.16f * pf(P_TONE);
    v->lfo = 0.0f;
    v->lfok = (0.25f + 0.35f * frand()) * (float)BLK / EN_SR;
    v->a = 0.0f;
    v->at = lvl;
    v->ka = 1.0f - blk_k(0.9f);
    v->kr = 1.0f - blk_k(1.1f);
    v->hold = (int32_t)((2.5f + 2.5f * frand()) * EN_SR / (float)BLK);
    pan_g(pan, &v->gl, &v->gr);
    v->send = 0.3f + 0.4f * pf(P_LAKE);
    v->on = 1;
    en_notes_played++;
    en_last_note_ms = en_now_ms;
    DBG_NOTE(cents, lvl, R_GROAN);
    log_it(K_GROAN, cents, fm_minf(lvl * 5.0f, 1.0f), pan);
}

/* ---- the drone and the pad: held tones on the chord, each fading in and out on its own as the chord moves */
#define NTV 12
typedef struct {
    float ph, phb, inc, incb, h2;
    float a, at, k;
    float gl, gr;
    int16_t cents;
    uint8_t on, sky;
} tv_t;
static tv_t tv[NTV];
static void hold_tones(int sky, const int *cents, const float *lv, int n)
{
    int i, j;
    uint8_t used[6] = {0};
    for (i = 0; i < NTV; i++) {
        tv_t *v = &tv[i];
        if (!v->on || v->sky != sky)
            continue;
        v->at = 0.0f;
        for (j = 0; j < n; j++)
            if (!used[j] && v->cents == cents[j]) {
                used[j] = 1;
                v->at = lv[j];
            }
    }
    for (j = 0; j < n; j++) {
        float f;
        tv_t *v = 0;
        if (used[j])
            continue;
        for (i = 0; i < NTV && !v; i++)
            if (!tv[i].on)
                v = &tv[i];
        if (!v)
            break;
        f = ctof((float)cents[j]);
        v->on = 1;
        v->sky = (uint8_t)sky;
        v->cents = (int16_t)cents[j];
        v->inc = f / EN_SR;
        v->incb = (f + (sky ? 0.7f + 1.1f * frand() : 0.13f + 0.12f * frand())) / EN_SR;
        v->h2 = sky ? 0.0f : 0.22f;
        v->ph = frand();
        v->phb = frand();
        v->a = 0.0f;
        v->at = lv[j];
        v->k = 1.0f - blk_k(sky ? 3.5f : 2.8f);
        pan_g(sky ? (j & 1 ? 0.7f : -0.7f) * (0.6f + 0.4f * frand()) : (j & 1 ? 0.25f : -0.25f), &v->gl, &v->gr);
        DBG_NOTE(cents[j], lv[j], sky ? R_SKY : R_DRONE);
    }
}
static void chord_voices(void)                   /* the drone and the pad onto the chord */
{
    int c[6], k, n = 4;
    float lv[6];
    c[0] = tone_at(0, 3600);                     /* the root, low (C2 .. B2) */
    c[1] = tone_at(1, c[0] + 100);
    c[2] = tone_at(2, c[0] + 100);
    c[3] = c[0] + 1200;
    lv[0] = 0.026f, lv[1] = 0.012f, lv[2] = 0.012f, lv[3] = 0.009f;
    hold_tones(0, c, lv, 4);
    for (k = 0; k < 3; k++)
        c[k] = tone_at(k, 7500);
    k = c[0] > c[1] ? c[0] : c[1];
    c[3] = tone_at(0, (k > c[2] ? k : c[2]) + 100);
    if (c[3] > 9300)
        n = 3;                                   /* (too high for a fourth) */
    for (k = 0; k < 4; k++)
        lv[k] = 0.012f;
    hold_tones(1, c, lv, n);
}
static void chord_tones(void)
{
    const table_t *t = tb(style_i);
    int k, iv;
    const int16_t *c = t->path[W.path & 1][W.chord % t->npath[W.path & 1]];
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
}

/* ---- things to come: a short queue, in samples */
enum { Q_PEW, Q_BOOM, Q_GROAN };
#define NPEND 32
static struct {
    int32_t wait;
    float a, pan;
    int16_t cents;
    uint8_t type, kind, role, used;
} pend[NPEND];
static void later(float sec, int type, int cents, float a, float pan, int kind, int role)
{
    int i;
    for (i = 0; i < NPEND; i++)
        if (!pend[i].used) {
            pend[i].used = 1;
            pend[i].wait = (int32_t)(sec * EN_SR);
            pend[i].type = (uint8_t)type;
            pend[i].cents = (int16_t)cents;
            pend[i].a = a;
            pend[i].pan = pan;
            pend[i].kind = (uint8_t)kind;
            pend[i].role = (uint8_t)role;
            return;
        }
}

/* ------------------------------------------------------------ the ice --- */
/* Motifs: steps over the pews' notes (low to high), each with its beats. A call starts on a chord tone near the last
 * phrase's end; an answer (often from the far shore) ends on a chord tone */
typedef struct {
    int8_t step[4];
    uint8_t beats[4];
    uint8_t n;
} mot_t;
static const mot_t CALL[] = {
    {{0, 1, 0, 0}, {2, 1, 2, 0}, 3}, {{0, 1, 2, 0}, {1, 1, 3, 0}, 3}, {{0, -1, -2, 0}, {2, 1, 2, 0}, 3},
    {{0, 2, 1, 0}, {1, 2, 2, 0}, 3}, {{0, -2, -1, 0}, {2, 1, 2, 0}, 3}, {{0, 1, 0, -1}, {1, 1, 1, 2}, 4},
    {{0, 2, 3, 2}, {2, 1, 1, 2}, 4}, {{0, 0, 0, 0}, {3, 0, 0, 0}, 1},
};
static const mot_t ANSWER[] = {
    {{0, -1, -2, 0}, {1, 1, 2, 0}, 3}, {{0, 1, 0, 0}, {2, 1, 2, 0}, 3}, {{0, -1, 0, 0}, {2, 2, 0, 0}, 2},
    {{0, 0, 0, 0}, {3, 0, 0, 0}, 1},   {{0, 1, -1, 0}, {1, 1, 2, 0}, 3}, {{0, -2, -1, 0}, {2, 1, 2, 0}, 3},
};
#define NCALL (int)(sizeof CALL / sizeof CALL[0])
#define NANS (int)(sizeof ANSWER / sizeof ANSWER[0])

static int32_t ice_left, boom_left, tink_left, glint_left, ch_left;   /* samples to the next of each */
static int32_t busy;                             /* samples the phrase has still to run (the chord waits) */
static int prev_mel;                             /* the last phrase's last note (cents; 0 none) */
static float coldf, windf;                       /* the cold and the wind, finely */
static int aurora_t = -1, snap_t = -1, skate_t = -1, skate_dur;   /* seconds into each (-1: none) */
static int ff_on;

static float beat_s(void) { return 0.8f * fm_exp2f((0.5f - pf(P_PACE)) * 1.2f); }
static float activity(void)                      /* how busy the ice is now, ~0.2 .. 3 */
{
    return fm_exp2f((pf(P_ICE) - 0.5f) * 2.4f) * (0.45f + 1.2f * coldf) * (1.0f + 1.2f * en_snap);
}


/* a motif over the pews' notes from index a, starting t0 s from now; returns when it ends (s) and its last note. The
 * strong notes: a call's first, an answer's last (onto a chord tone) */
static float motif(const mot_t *m, int a, float t0, float lvl, float pan, int far, int answer, int *last)
{
    float beat = beat_s() * (far ? 1.15f : 1.0f) * (0.92f + 0.16f * frand()), t = t0;
    int i, idx = a, prev = -1;
    for (i = 0; i < m->n; i++) {
        int strong = (!answer && i == 0) || (answer && i == m->n - 1);
        idx = a + m->step[i];
        idx = idx < 0 ? -idx : idx >= ig_n ? 2 * (ig_n - 1) - idx : idx;   /* (past the end: turns back) */
        idx = idx < 0 ? 0 : idx >= ig_n ? ig_n - 1 : idx;
        if (answer && i == m->n - 1) {           /* an answer ends on a chord tone */
            int e = near_tone(ig[idx], 0);
            if (e >= 0)
                idx = e;
        }
        if (idx != prev) {
            float v = lvl * (i == 0 ? 1.0f : 0.88f) * (0.92f + 0.16f * frand());
            later(t, Q_PEW, ig[idx], v, pan + 0.2f * (frand() - 0.5f), far ? K_FAR : K_PEW,
                  far ? (strong ? R_FAR_S : R_FAR) : (strong ? R_PEW_S : R_PEW));
            prev = idx;
        }
        t += beat * (float)(m->beats[i] ? m->beats[i] : 2);
    }
    *last = ig[prev < 0 ? a : prev];
    return t;
}

static int boom_cents(int k) { return tone_at(k, 2800); }   /* E1 .. Eb2: ~41 .. 78 Hz */

/* a phrase: perhaps a boom first, a call over the pews' notes, perhaps an answer (near, or from the far shore) */
static void phrase(void)
{
    float lvl = 0.15f, pan = (frand() * 2.0f - 1.0f) * 0.8f, t = 0.0f;
    int a, last = 0, lone = frand() < 0.3f, far;
    if (ig_n < 3)
        return;
    W.phrases++;
    DBG_EVENT(EV_NONE, "phrase");
    if (par[P_BOOMS] > 0 && frand() < (0.1f + 0.5f * pf(P_BOOMS)) * (0.5f + coldf)) {   /* the lake booms first */
        later(0.0f, Q_BOOM, boom_cents(frand() < 0.75f ? 0 : 2), 0.30f, -pan, K_BOOM, R_BOOM);
        t = 1.0f + 0.8f * frand();
    }
    a = near_tone(prev_mel ? prev_mel + (irand(5) - 2) * 220 : ig[ig_n / 2], 0);   /* (near the last, not on it) */
    if (a < 0)
        return;
    t = motif(lone ? &CALL[NCALL - 1] : &CALL[irand(NCALL - 1)], a, t, lvl, pan, 0, 0, &last);
    prev_mel = last;
    far = par[P_ECHO] > 0 && frand() < 0.2f + 0.7f * pf(P_ECHO);
    if (!lone || far) {                          /* the answer */
        int b = near_tone(last + (frand() < 0.5f ? -250 : 250), 0), endn = 0;
        if (b >= 0) {
            t += (far ? 0.8f : 0.3f) + 1.0f * frand();
            t = motif(&ANSWER[irand(NANS)], b, t, far ? lvl * 0.55f : lvl * 0.85f, far ? -pan * 0.9f : pan, far, 1,
                      &endn);
            if (!far)
                prev_mel = endn;
        }
    }
    busy = (int32_t)((t + 2.0f) * EN_SR);
    en_singing = 1;
}

/* the lake settles on its own: a boom on the root or fifth, or a groan */
static void settle(void)
{
    float pan = (frand() * 2.0f - 1.0f) * 0.9f;
    if (frand() < 0.35f)
        groan(tone_at(frand() < 0.6f ? 0 : 2, 4300), 0.05f + 0.03f * frand(), pan);
    else
        boom(boom_cents(frand() < 0.7f ? 0 : 2), 0.22f + 0.1f * frand(), pan);
    if (busy < (int32_t)(1.5f * EN_SR))
        busy = (int32_t)(1.5f * EN_SR);
}

/* in the hardest cold the ice tinkles: a few tiny pews high up, close together, its ends on the chord */
static void tinkles(void)
{
    int i, n = 3 + irand(3), lo = ig[0] + 2400, c[8], m = 0, d;
    float t = 0.0f, pan = (frand() * 2.0f - 1.0f) * 0.9f;
    for (d = 0; d < 60 && m < 8; d++) {
        int x = en_deg_cents(style_i, d);
        if (x >= lo && x < lo + 1300)
            c[m++] = x;
    }
    if (m < 2)
        return;
    for (i = 0; i < n; i++) {
        int k = irand(m);
        if (i == 0 || i == n - 1) {
            int j, tries;
            for (tries = 0, j = irand(m); tries < m && tone_of(c[j]) < 0; tries++)
                j = (j + 1) % m;
            k = j;
        }
        later(t, Q_PEW, c[k], 0.045f * (0.7f + 0.6f * frand()), pan + 0.3f * (frand() - 0.5f), K_TINKLE, R_TINKLE);
        t += 0.07f + 0.18f * frand();
    }
    if (busy < (int32_t)((t + 0.5f) * EN_SR))
        busy = (int32_t)((t + 0.5f) * EN_SR);
}

/* a cold snap: the lake sings down the chord, the sound running across it, and booms */
static void cascade(void)
{
    int i, n = 0, c[NIG];
    float t = 0.0f, pan = frand() < 0.5f ? -0.9f : 0.9f;
    for (i = ig_n - 1; i >= 0 && n < 6; i--)
        if (tone_of(ig[i]) >= 0)
            c[n++] = ig[i];
    if (!n)
        return;
    for (i = 0; i < n; i++) {
        later(t, Q_PEW, c[i], 0.15f - 0.012f * (float)i, pan * (1.0f - 2.0f * (float)i / (float)(n > 1 ? n - 1 : 1)),
              K_PEW, R_CASCADE);
        t += 0.22f + 0.08f * frand();
    }
    later(t + 0.3f, Q_BOOM, boom_cents(0), 0.3f, -pan, K_BOOM, R_BOOM);
    busy = (int32_t)((t + 3.0f) * EN_SR);
    en_singing = 1;
    prev_mel = c[n - 1];
}

/* the next chord on the path (at the path's end, the cold chooses the next path); the drone and the pad move */
static void next_chord(int first)
{
    const table_t *t = tb(style_i);
    if (!first) {
        W.chord = (uint8_t)((W.chord + 1) % t->npath[W.path & 1]);
        if (W.chord == 0)
            W.path = (uint8_t)(coldf > 0.62f ? 1 : 0);
    }
    chord_tones();
#ifdef EN_HOST
    if (en_dbg_chord)
        en_dbg_chord(en_now_ms, ch_t);
#endif
    if (en_playing)
        chord_voices();
    ch_left = (int32_t)((float)t->chord * fm_exp2f((0.5f - pf(P_PACE)) * 1.4f) * (0.85f + 0.3f * frand()) * EN_SR);
}

static void ice(int32_t k)
{
    float act = activity();
    if (busy > 0)
        busy -= k;
    else
        en_singing = 0;
    ch_left -= k;
    if (ch_left <= 0 && busy <= 0)               /* the chord waits for the ice to finish */
        next_chord(0);
    ice_left -= k;
    if (ice_left <= 0) {
        if (busy <= 0 && ch_left > (int32_t)(6.0f * EN_SR))
            phrase();
        ice_left = (int32_t)((7.0f + 14.0f * frand()) / act * EN_SR);
        if (busy > 0 && ice_left < busy + (int32_t)(2.0f * EN_SR))
            ice_left = busy + (int32_t)((2.0f + 3.0f * frand()) * EN_SR);
    }
    boom_left -= k;
    if (boom_left <= 0) {
        if (busy <= 0 && ch_left > (int32_t)(4.0f * EN_SR) && par[P_BOOMS] > 0)
            settle();
        boom_left = (int32_t)((25.0f + 50.0f * frand()) / (0.3f + 1.4f * pf(P_BOOMS)) / (0.5f + coldf) * EN_SR);
    }
    tink_left -= k;
    if (tink_left <= 0) {
        if ((coldf > 0.62f || en_snap > 0.2f) && busy <= 0 && ch_left > (int32_t)(3.0f * EN_SR))
            tinkles();
        tink_left = (int32_t)((8.0f + 18.0f * frand()) / (0.5f + pf(P_ICE)) * EN_SR);
    }
    glint_left -= k;
    if (glint_left <= 0) {                       /* a star glints: a high chord tone, soft, in the sky */
        if (ch_left > (int32_t)(3.0f * EN_SR))
            pew(tone_at(irand(3), 8400 + 1200 * (frand() < 0.3f)), 0.02f * (1.0f + en_aurora), frand() * 2.0f - 1.0f,
                K_GLINT, R_GLINT);
        glint_left = (int32_t)((5.0f + 9.0f * frand()) * EN_SR);
    }
}

/* ------------------------------------------------------------- the world --- */
void en_world_fresh(int style, en_world_t *w)
{
    const table_t *t = tb(style);
    int i, c;
    for (i = 0; i < (int)sizeof *w; i++)
        ((uint8_t *)w)[i] = 0;
    w->magic = EN_WORLD_MAGIC;
    w->style = (uint8_t)style;
    w->rng = en_hash(0x49434531u, (uint32_t)style);
    w->cold = (uint16_t)(t->climate * 10);
    c = t->climate * 10 - 200 + wrand(w, 400);
    w->cold_to = (uint16_t)(c < 0 ? 0 : c > 1000 ? 1000 : c);
    w->cold_left = (uint16_t)(30 + wrand(w, 50));
    w->wind = (uint16_t)(t->windy * 10);
    w->wind_to = w->wind;
    w->wind_left = (uint16_t)(5 + wrand(w, 20));
    w->aurora_left = (uint16_t)((40 + wrand(w, 80) + (100 - t->aurora) * 2) * 16);
    w->snap_left = (uint16_t)((60 + wrand(w, 90) - t->climate / 2) * 16);
    w->skate_left = (uint16_t)((30 + wrand(w, 60) + (100 - t->skate) * 2) * 16);
    w->chord = 0;
    w->path = (uint8_t)(t->climate > 62 ? 1 : 0);
}
int en_world_valid(const en_world_t *w, int style)
{
    const table_t *t = tb(style);
    if (w->magic != EN_WORLD_MAGIC || w->style != style || w->cold > 1000 || w->cold_to > 1000 || w->wind > 1000 ||
        w->wind_to > 1000 || w->path > 1 || w->chord >= t->npath[w->path])
        return 0;
    return 1;
}

static void aurora(void)
{
    aurora_t = 0;
    W.auroras++;
    DBG_EVENT(EV_AURORA, "aurora");
}
static void snap(void)
{
    snap_t = 0;
    W.snaps++;
    DBG_EVENT(EV_SNAP, "cold snap: the lake sings");
    if (!ff_on && busy <= 0 && en_playing)
        cascade();
}
static void skater(void)
{
    skate_t = 0;
    skate_dur = 70 + irand(80);
    W.skaters++;
    DBG_EVENT(EV_SKATER, "a skater far off");
}

static void world_minute(void)
{
    const table_t *t = tb(style_i);
    float ev = par[P_EVENTS] ? fm_exp2f((float)(par[P_EVENTS] - 50) / 25.0f) : 0.0f;
    uint16_t step = (uint16_t)(ev * 16.0f + 0.5f);
    W.minutes++;
    if (W.cold_left)
        W.cold_left--;
    if (!W.cold_left) {                          /* the night turns colder or milder */
        int c = t->climate * 10 - 320 + wrand(&W, 640);
        W.cold_to = (uint16_t)(c < 0 ? 0 : c > 1000 ? 1000 : c);
        W.cold_left = (uint16_t)(30 + wrand(&W, 70));
    }
    if (W.wind_left)
        W.wind_left--;
    if (!W.wind_left) {
        int c = t->windy * 10 - 300 + wrand(&W, 600);
        W.wind_to = (uint16_t)(c < 30 ? 30 : c > 1000 ? 1000 : c);
        W.wind_left = (uint16_t)(6 + wrand(&W, 30));
    }
    W.cold = (uint16_t)(coldf * 1000.0f);
    W.wind = (uint16_t)(windf * 1000.0f);
    if (step) {
        int busy_ev = aurora_t >= 0 || snap_t >= 0;
        if (W.aurora_left > step)
            W.aurora_left = (uint16_t)(W.aurora_left - step);
        else {
            W.aurora_left = (uint16_t)((60 + wrand(&W, 80) + (100 - t->aurora) * 2) * 16);
            if (!busy_ev)
                aurora();
        }
        if (W.snap_left > step)
            W.snap_left = (uint16_t)(W.snap_left - step);
        else {
            W.snap_left = (uint16_t)((70 + wrand(&W, 100) - t->climate / 2) * 16);
            if (!busy_ev && coldf > 0.3f)
                snap();
        }
        if (W.skate_left > step)
            W.skate_left = (uint16_t)(W.skate_left - step);
        else {
            W.skate_left = (uint16_t)((40 + wrand(&W, 70) + (100 - t->skate) * 2) * 16);
            if (skate_t < 0)
                skater();
        }
    }
}

/* an aurora: up over 40 s, held two minutes, down over 80 s. A cold snap: up in 5 s, held 90, down over a minute */
static float aurora_at(int s)
{
    return s < 0 ? 0.0f : s < 40 ? (float)s / 40.0f : s < 160 ? 1.0f : s < 240 ? 1.0f - (float)(s - 160) / 80.0f : 0.0f;
}
static float snap_at(int s)
{
    return s < 0 ? 0.0f : s < 5 ? (float)s / 5.0f : s < 95 ? 1.0f : s < 155 ? 1.0f - (float)(s - 95) / 60.0f : 0.0f;
}

static int32_t sec_left;                         /* samples to the world's next second */
static int sec_n;
static void world_second(void)
{
    float rate = drift_rate(par[P_DRIFT]);
    coldf += ((float)W.cold_to * 0.001f - coldf) * fm_minf(rate / 1800.0f, 1.0f);
    windf += ((float)W.wind_to * 0.001f - windf) * fm_minf(rate / 300.0f, 1.0f);
    en_cold = coldf;
    en_wind = windf;
    if (aurora_t >= 0) {
        en_aurora = aurora_at(aurora_t);
        if (++aurora_t > 240) {
            aurora_t = -1;
            en_aurora = 0.0f;
        }
    }
    if (snap_t >= 0) {
        en_snap = snap_at(snap_t);
        if (++snap_t > 155) {
            snap_t = -1;
            en_snap = 0.0f;
        }
    }
    if (skate_t >= 0) {                          /* a skater crosses, far off: nearest halfway */
        float x = (float)skate_t / (float)skate_dur;
        en_skate = fm_sinf(x * FM_PI) * 0.7f;
        en_skate_x = (W.skaters & 1 ? 1.0f : -1.0f) * (1.6f * x - 0.8f);
        if (++skate_t > skate_dur) {
            skate_t = -1;
            en_skate = 0.0f;
        }
    }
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

static void world_take(void)                     /* after a new world: its derived state */
{
    coldf = (float)W.cold * 0.001f;
    windf = (float)W.wind * 0.001f;
    en_cold = coldf;
    en_wind = windf;
    aurora_t = snap_t = skate_t = -1;
    en_aurora = en_snap = en_skate = 0.0f;
    build_ig();
    prev_mel = 0;
    busy = 0;
    en_singing = 0;
    ice_left = (int32_t)((2.5f + 2.0f * frand()) * EN_SR);
    boom_left = (int32_t)((14.0f + 20.0f * frand()) * EN_SR);
    tink_left = (int32_t)(6.0f * EN_SR);
    glint_left = (int32_t)(3.0f * EN_SR);
    next_chord(1);
    world_publish();
}

/* a key: a pew onto the set's note nearest to it */
static void key(int note, int vel)
{
    int d, best = 0, bd = 1 << 30;
    if (!vel || par[P_TOUCH] == 0)
        return;
    for (d = 0; d < 60; d++) {
        int c = en_deg_cents(style_i, d), x = c - (note & 127) * 100;
        x = x < 0 ? -x : x;
        if (x < bd) {
            bd = x;
            best = c;
        }
    }
    pew(best, (0.06f + 0.12f * pf(P_TOUCH)) * (0.6f + 0.4f * (float)vel / 127.0f),
        fm_clampf(((float)note - 66.0f) / 20.0f, -0.9f, 0.9f), K_KEY, R_KEY);
}

/* -------------------------------------------------------------- spaces --- */
/* the lake: four delay lines, a Householder mix, damped; three diffusers before */
#define RV0 3121
#define RV1 3989
#define RV2 4703
#define RV3 5413
#define AP0 347
#define AP1 521
#define AP2 773
static float rv_buf[RV0 + RV1 + RV2 + RV3 + AP0 + AP1 + AP2] EN_POOL;
static float *rv_d[4], *ap_d[3];
static const int RV_N[4] = {RV0, RV1, RV2, RV3}, AP_N[3] = {AP0, AP1, AP2};
static int rv_p[4], ap_p[3];
static float rv_lp[4], rv_g[4];
static float rv_t60 = -1.0f;
/* the far shore's echo: one line, two taps (left, right), damped feedback */
#define ED 40000
static float ec_buf[ED] EN_POOL;
static int ec_p;
static float ec_lp;

/* -------------------------------------------------------------- render --- */
static void quiet(void)
{
    int i;
    for (i = 0; i < NPW; i++)
        pw[i].on = 0;
    for (i = 0; i < NBM; i++)
        bm[i].on = 0;
    for (i = 0; i < NGR; i++)
        gr[i].on = 0;
    for (i = 0; i < NTV; i++)
        tv[i].on = 0;
    for (i = 0; i < NPEND; i++)
        pend[i].used = 0;
    busy = 0;
    en_singing = 0;
}

static void play_on(int on)
{
    int i;
    if (on && !en_playing) {
        en_playing = 1;
        ice_left = (int32_t)((2.0f + 2.0f * frand()) * EN_SR);
        chord_voices();
    } else if (!on && en_playing) {              /* resting: what rings, rings away; the drone and pad fade */
        en_playing = 0;
        for (i = 0; i < NPEND; i++)
            pend[i].used = 0;
        for (i = 0; i < NTV; i++)
            tv[i].at = 0.0f;
        for (i = 0; i < NGR; i++)
            gr[i].hold = 0;
        busy = 0;
        en_singing = 0;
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
                int i;
                W = *w;
                for (i = 0; i < NTV; i++)
                    tv[i].on = 0;
                world_take();
            }
            break;
        }
        case C_PLAY: play_on(a); break;
        case C_NEXT:
            if (en_playing && busy <= 0)
                phrase();
            break;
        case C_FF: ff(b); break;
        case C_EVENT:
            if (a == EV_AURORA && aurora_t < 0)
                aurora();
            else if (a == EV_SNAP && snap_t < 0)
                snap();
            else if (a == EV_SKATER && skate_t < 0)
                skater();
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
    for (i = 0; i < ED; i++)
        ec_buf[i] = 0.0f;
    ec_p = 0;
    ec_lp = 0.0f;
    rv_t60 = -1.0f;
    quiet();
    style_i = 0;
    en_style_i = 0;
    en_playing = 0;
    play_g = 0.0f;
    en_notes_played = 0;
    sec_left = (int32_t)EN_SR;
    sec_n = 0;
    en_world_fresh(0, &W);
    world_take();
}

static float hp_l, hp_r, lev;
static float vu_acc_l, vu_acc_r, sky_l[BLK], sky_r[BLK];
static uint32_t vu_n;

static void render_pews(uint32_t n)
{
    int i, k = 0;
    uint32_t j;
    for (i = 0; i < NPW; i++) {
        pw_t *v = &pw[i];
        float a0, a1, da, ph, base, d, dk, h, gl, gr, s1, s2, g;
        float *ol, *orr;
        if (!v->on)
            continue;
        k++;
        g = v->sky ? g_sky : g_ice;
        a0 = v->a;
        a1 = v->peak * (1.0f - v->ea) * v->er;
        v->ea *= v->eak;
        v->er *= v->erk;
        v->a = a1;
        if (v->er * v->peak < 2e-5f) {
            v->on = 0;
            continue;
        }
        a0 *= g, a1 *= g;
        da = (a1 - a0) / (float)n;
        h = v->h;
        ph = v->ph, base = v->base, d = v->d, dk = v->dk, gl = v->gl, gr = v->gr;
        s1 = v->send, s2 = v->esend;
        ol = v->sky ? sky_l : bufl;
        orr = v->sky ? sky_r : bufr;
        for (j = 0; j < n; j++) {
            float p2, x;
            d *= dk;
            ph += base + d;
            ph = ph >= 1.0f ? ph - (float)(int32_t)ph : ph;
            p2 = ph + ph;
            p2 = p2 >= 1.0f ? p2 - 1.0f : p2;
            x = (sn(ph) + h * sn(p2)) * a0;
            ol[j] += x * gl;
            orr[j] += x * gr;
            rvin[j] += x * s1;
            ecin[j] += x * s2;
            a0 += da;
        }
        v->d = d < 1e-9f ? 0.0f : d;
        v->ph = ph;
        v->h = v->hf + (h - v->hf) * v->hk;
    }
    en_voices = (uint8_t)k;
}

static void render_booms(uint32_t n)
{
    int i;
    uint32_t j;
    float na = onepole(130.0f), wd = 0.15f + 0.85f * pf(P_WIDTH);
    for (i = 0; i < NBM; i++) {
        bm_t *v = &bm[i];
        float a0, a1, da, ph, base, d, dk, nz0, nz1, dnz, l1, l2, gl, gr, gl1, gr1, dgl, dgr, p, s;
        if (!v->on)
            continue;
        en_voices++;
        a0 = v->a;
        nz0 = v->nz * (1.0f - v->ea);
        a1 = v->peak * (1.0f - v->ea * v->eak) * v->er * v->erk;
        v->ea *= v->eak;
        v->er *= v->erk;
        v->a = a1;
        v->nz *= v->nzk;
        nz1 = v->nz * (1.0f - v->ea);
        if (v->er * v->peak < 2e-5f) {
            v->on = 0;
            continue;
        }
        p = fm_clampf(v->pan, -1.0f, 1.0f) * wd;
        gl = 0.8f * (1.0f - 0.6f * p), gr = 0.8f * (1.0f + 0.6f * p);
        v->pan += v->dpan;
        p = fm_clampf(v->pan, -1.0f, 1.0f) * wd;
        gl1 = 0.8f * (1.0f - 0.6f * p), gr1 = 0.8f * (1.0f + 0.6f * p);
        a0 *= g_ice, a1 *= g_ice, nz0 *= g_ice, nz1 *= g_ice;
        da = (a1 - a0) / (float)n;
        dnz = (nz1 - nz0) / (float)n;
        dgl = (gl1 - gl) / (float)n, dgr = (gr1 - gr) / (float)n;
        ph = v->ph, base = v->base, d = v->d, dk = v->dk, l1 = v->lp1, l2 = v->lp2, s = v->send;
        for (j = 0; j < n; j++) {
            float p2, p3, x;
            d *= dk;
            ph = wrap1(ph + base + d);
            p2 = ph + ph;
            p2 = p2 >= 1.0f ? p2 - 1.0f : p2;
            p3 = p2 + ph;
            p3 = p3 >= 2.0f ? p3 - 2.0f : p3 >= 1.0f ? p3 - 1.0f : p3;
            l1 += (noise(&nrng3) - l1) * na;
            l2 += (l1 - l2) * na;
            x = (sn(ph) + 0.32f * sn(p2) + 0.12f * sn(p3)) * a0 + l2 * nz0 * 5.0f;
            bufl[j] += x * gl;
            bufr[j] += x * gr;
            rvin[j] += x * s;
            ecin[j] += x * 0.5f;
            a0 += da;
            nz0 += dnz;
            gl += dgl;
            gr += dgr;
        }
        v->ph = ph, v->d = d < 1e-9f ? 0.0f : d, v->lp1 = l1, v->lp2 = l2;
    }
}

static void render_groans(uint32_t n)
{
    int i;
    uint32_t j;
    for (i = 0; i < NGR; i++) {
        gr_t *v = &gr[i];
        float a0, a1, da, ph, base, d, dk, idx, gl, gr2, s, t;
        if (!v->on)
            continue;
        en_voices++;
        if (v->hold > 0)
            v->hold--;
        t = v->hold > 0 ? v->at : 0.0f;
        a0 = v->a;
        v->a += (t - v->a) * (t > v->a ? v->ka : v->kr);
        a1 = v->a;
        if (t <= 0.0f && v->a < 2e-5f) {
            v->on = 0;
            continue;
        }
        v->lfo = wrap1(v->lfo + v->lfok);
        idx = v->idx * (0.55f + 0.45f * sn(v->lfo));
        a0 *= g_ice, a1 *= g_ice;
        da = (a1 - a0) / (float)n;
        ph = v->ph, base = v->base, d = v->d, dk = v->dk, gl = v->gl, gr2 = v->gr, s = v->send;
        for (j = 0; j < n; j++) {
            float p, x;
            d *= dk;
            ph = wrap1(ph + base + d);
            p = ph + idx * (1.0f + sn(ph));
            p = p >= 1.0f ? p - 1.0f : p;
            x = sn(p) * a0;
            bufl[j] += x * gl;
            bufr[j] += x * gr2;
            rvin[j] += x * s;
            a0 += da;
        }
        v->ph = ph, v->d = (d > -1e-9f && d < 1e-9f) ? 0.0f : d;
    }
}

static void render_tones(uint32_t n)
{
    int i;
    uint32_t j;
    float kd = 0.0f, ks = 0.0f, breath;
    static float br_ph;
    br_ph = wrap1(br_ph + (float)n / (EN_SR * 47.0f));
    breath = 0.8f + 0.2f * sn(br_ph);
    for (i = 0; i < NTV; i++) {
        tv_t *v = &tv[i];
        float a0, a1, da, ph, phb, inc, incb, h2, gl, gr, g;
        float *ol, *orr;
        if (!v->on)
            continue;
        a0 = v->a;
        v->a += (v->at * play_g - v->a) * v->k;
        a1 = v->a;
        if (v->at <= 0.0f && v->a < 1e-5f) {
            v->on = 0;
            continue;
        }
        if (v->sky) {
            g = g_sky * (1.0f + 1.6f * en_aurora) * breath;
            ks += v->a;
        } else {
            g = g_drone;
            kd += v->a;
        }
        a0 *= g, a1 *= g;
        da = (a1 - a0) / (float)n;
        ph = v->ph, phb = v->phb, inc = v->inc, incb = v->incb, h2 = v->h2, gl = v->gl, gr = v->gr;
        ol = v->sky ? sky_l : bufl;
        orr = v->sky ? sky_r : bufr;
        if (v->sky) {
            for (j = 0; j < n; j++) {
                float x;
                ph = wrap1(ph + inc);
                phb = wrap1(phb + incb);
                x = (sn(ph) + sn(phb)) * a0;
                ol[j] += x * gl;
                orr[j] += x * gr;
                a0 += da;
            }
        } else {
            for (j = 0; j < n; j++) {
                float x, p2;
                ph = wrap1(ph + inc);
                phb = wrap1(phb + incb);
                p2 = ph + ph;
                p2 = p2 >= 1.0f ? p2 - 1.0f : p2;
                x = (sn(ph) + 0.8f * sn(phb) + h2 * sn(p2)) * a0;
                ol[j] += x * gl;
                orr[j] += x * gr;
                a0 += da;
            }
        }
        v->ph = ph, v->phb = phb;
    }
    en_drone = fm_minf(kd * 9.0f, 1.0f);
    en_sky = fm_minf(ks * 14.0f * (1.0f + en_aurora), 1.0f);
}

/* the air: wind across open ice (a low rush each side, a breathy band that rises with the gusts, a faint hiss of
 * blown crystals), and a skater far off (each stroke a soft band of scraped noise, the far ones darker) */
static float wl1, wl2, wr1, wr2, wb_lo, wb_bd, w_gust = 0.5f, w_gust_to = 0.5f, w_pan, w_ph, hs_lp;
static int32_t gust_left, stroke_left, stroke_len;
static float sk_env, sk_e0, sk_att, sk_lo, sk_bd, sk_lp, sk_fc, sk_side;
static void render_air(uint32_t n)
{
    uint32_t j;
    float w = windf, lr, lb, lh, f, la = onepole(380.0f), lv;
    gust_left -= (int32_t)n;
    if (gust_left <= 0) {                        /* the gusts: a new heading every few seconds */
        w_gust_to = 0.25f + 1.0f * frand() * (0.4f + 0.6f * w);
        gust_left = (int32_t)((1.5f + 4.0f * frand()) * EN_SR);
    }
    w_gust += (w_gust_to - w_gust) * ((float)n / (EN_SR * 1.6f));
    w_ph = wrap1(w_ph + (float)n / (EN_SR * 23.0f));
    w_pan = 0.6f * sn(w_ph);
    lv = g_air * play_g;
    lr = lv * (0.09f + 0.28f * w) * (0.6f + 0.5f * w_gust);
    lb = lv * (0.035f + 0.17f * w * w) * w_gust;
    lh = lv * 0.006f * w * w_gust * w_gust;
    f = 2.0f * fm_sinf(FM_PI * fm_minf((260.0f + 700.0f * w_gust * (0.5f + w) + 120.0f * sn(w_ph)) / EN_SR, 0.2f));
    if (lv > 1e-6f) {
        float bl = lb * (1.0f - 0.6f * w_pan), br = lb * (1.0f + 0.6f * w_pan);
        for (j = 0; j < n; j++) {
            float a = noise(&nrng), b = noise(&nrng2), hi, sl, sr;
            wl1 += (a - wl1) * la;
            wl2 += (wl1 - wl2) * la;
            wr1 += (b - wr1) * la;
            wr2 += (wr1 - wr2) * la;
            hi = (a + b) * 0.5f - wb_lo - 0.35f * wb_bd;   /* the breathy band (a state-variable filter) */
            wb_bd += f * hi;
            wb_lo += f * wb_bd;
            hs_lp += (b - hs_lp) * 0.55f;
            sl = wl2 * lr * 2.2f + wb_bd * bl + (a - hs_lp) * lh;
            sr = wr2 * lr * 2.2f + wb_bd * br + (hs_lp - b) * lh;
            bufl[j] += sl;
            bufr[j] += sr;
            rvin[j] += (sl + sr) * 0.12f;
        }
    }
    /* the skater */
    if (en_skate > 0.01f && lv > 1e-6f) {
        float near = en_skate, e0, e1, de, sf, sa, pl, pr, ga, x0;
        stroke_left -= (int32_t)n;
        if (stroke_left <= 0) {                  /* a stroke: the other foot (now and then a long glide) */
            sk_side = sk_side > 0.0f ? -1.0f : 1.0f;
            sk_att = 1.0f;
            sk_e0 = 0.75f + 0.5f * frand();
            sk_fc = 1700.0f + 1300.0f * frand();
            stroke_len = (int32_t)((1.05f + 0.5f * frand()) * EN_SR * (frand() < 0.12f ? 2.0f : 1.0f));
            stroke_left = stroke_len;
        }
        e0 = sk_env;
        sk_att *= blk_k(0.09f);
        sk_env = sk_e0 * (1.0f - sk_att) * fm_expf(-(float)(stroke_len - stroke_left) / (0.45f * EN_SR));
        e1 = sk_env;
        de = (e1 - e0) / (float)n;
        sf = 2.0f * fm_sinf(FM_PI * sk_fc / EN_SR);
        sa = onepole(900.0f + 2600.0f * near);
        ga = lv * 0.10f * near * near;
        x0 = fm_clampf(en_skate_x + 0.12f * sk_side, -1.0f, 1.0f) * (0.15f + 0.85f * pf(P_WIDTH));
        pl = 1.0f - 0.7f * x0;
        pr = 1.0f + 0.7f * x0;
        for (j = 0; j < n; j++) {
            float x = noise(&nrng3), hi, y;
            hi = x - sk_lo - 1.2f * sk_bd;
            sk_bd += sf * hi;
            sk_lo += sf * sk_bd;
            sk_lp += (sk_bd - sk_lp) * sa;
            y = sk_lp * e0 * ga;
            bufl[j] += y * pl;
            bufr[j] += y * pr;
            rvin[j] += y * 0.6f;
            e0 += de;
        }
    }
}

static void render_space(uint32_t n)
{
    uint32_t j;
    float lake = pf(P_LAKE), tone = pf(P_TONE), damp = 0.42f - 0.25f * tone + 0.1f * (1.0f - lake);
    float wet = 0.3f + 0.5f * lake, eo = 0.55f * pf(P_ECHO), fb = 0.15f + 0.3f * pf(P_ECHO), ea = onepole(2200.0f);
    int i, dl = tb(style_i)->echo * 441, dr = dl * 4 / 5;
    float t60 = 1.8f + 6.0f * lake;
    if (dl >= ED)
        dl = ED - 1;
    if (t60 != rv_t60) {
        rv_t60 = t60;
        for (i = 0; i < 4; i++)
            rv_g[i] = fm_exp2f(-9.966f * (float)RV_N[i] / (EN_SR * t60));
    }
    for (j = 0; j < n; j++) {                    /* the sky's pad and glints: mostly in the lake's air */
        rvin[j] += (sky_l[j] + sky_r[j]) * 0.7f;
        bufl[j] += sky_l[j] * 0.55f;
        bufr[j] += sky_r[j] * 0.55f;
    }
    if (eo > 1e-4f) {
        for (j = 0; j < n; j++) {
            int pl = ec_p - dl, pr = ec_p - dr;
            float x, y;
            pl += pl < 0 ? ED : 0;
            pr += pr < 0 ? ED : 0;
            x = ec_buf[pl];
            y = ec_buf[pr];
            ec_lp += (x - ec_lp) * ea;
            ec_buf[ec_p] = ecin[j] + ec_lp * fb;
            if (++ec_p >= ED)
                ec_p = 0;
            bufl[j] += x * eo;
            bufr[j] += y * eo;
            rvin[j] += (x + y) * eo * 0.3f;
        }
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
    float hp_a = onepole(28.0f), lv_rel = fm_expf(-1.0f / (0.6f * EN_SR));
    float lv_att = 1.0f - fm_expf(-1.0f / (0.003f * EN_SR));
    gain *= g_trim;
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
            pend[i].used = 0;                    /* (free now: what it starts may take its slot) */
            switch (pend[i].type) {
            case Q_PEW: pew(pend[i].cents, pend[i].a, pend[i].pan, pend[i].kind, pend[i].role); break;
            case Q_BOOM: boom(pend[i].cents, pend[i].a, pend[i].pan); break;
            case Q_GROAN: groan(pend[i].cents, pend[i].a, pend[i].pan); break;
            }
        }
}

void en_render(int32_t *out, uint32_t n, uint32_t gain_q12)
{
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 2.0f;
    static uint32_t pub;
    drain();
    g_ice = en_mix_gain(par[P_MICE]);
    g_air = en_mix_gain(par[P_MAIR]);
    g_drone = en_mix_gain(par[P_MDRONE]);
    g_sky = en_mix_gain(par[P_MSKY]);
    g_trim = (float)tb(style_i)->trim * 0.01f;
    while (n) {
        uint32_t k = n > BLK ? BLK : n, j;
        play_g += ((en_playing ? 1.0f : 0.0f) - play_g) * fm_minf((float)k / (EN_SR * 3.0f), 1.0f);
        if (en_playing) {
            sec_left -= (int32_t)k;
            while (sec_left <= 0) {
                sec_left += (int32_t)EN_SR;
                world_second();
            }
            ice((int32_t)k);
        }
        pending((int32_t)k);
        clock_ms(k);
        for (j = 0; j < k; j++)
            bufl[j] = bufr[j] = rvin[j] = ecin[j] = sky_l[j] = sky_r[j] = 0.0f;
        render_pews(k);
        render_booms(k);
        render_groans(k);
        render_tones(k);
        render_air(k);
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
