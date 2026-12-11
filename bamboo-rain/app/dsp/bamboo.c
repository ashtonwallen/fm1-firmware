/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * BAMBOO RAIN: ashtonwallen, 2026 */
/* The garden (bamboo.h). One compilation unit, -O2. The command queue and the render's shape are AMB-1's (by way of
 * FELT PIANO, CAVE and GLASS HARP). Nature is cheap here: grains of filtered noise, short sine chirps and two-pole
 * resonators, no samples. */
#include "bamboo.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Showers", 0, 100, 50}, {"Spout", 0, 100, 50}, {"Drips", 0, 100, 50}, {"Melody", 0, 100, 50},
    {"Room", 0, 100, 50},    {"Tone", 0, 100, 50},  {"Width", 0, 100, 70}, {"Breeze", 0, 100, 40},
    {"Drift", 0, 100, 50},   {"Events", 0, 100, 50}, {"Touch", 0, 100, 70},
    {"Rain", 0, 100, 64},    {"Water", 0, 100, EN_MIX0}, {"Bells", 0, 100, EN_MIX0}, {"Garden", 0, 100, EN_MIX0},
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
    } else if (i == P_EVENTS && v == 0) {
        put_s(buf, "None");
    } else if (i == P_BREEZE && v == 0) {
        put_s(buf, "Still");
    } else if ((i == P_TOUCH || i == P_SPOUT || i == P_MELODY || i == P_DRIPS) && v == 0) {
        put_s(buf, "Off");
    } else if (i >= P_MRAIN && i <= P_MGARDEN) { /* the mix: in dB */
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

/* ------------------------------------------------------------- gardens --- */
/* Tunings: cents above the tonic, five notes an octave, none a semitone from another. Chords: three tones each, cents
 * above the tonic (mod 1200), the root first; two curated paths of four, the first for drier weather, the second for
 * wetter (tests/host/bamboo_test.c checks every tone is in the set). */
#define YO {0, 200, 500, 700, 900}
#define MINYO {0, 300, 500, 700, 1000}
#define MAJ {0, 200, 400, 700, 900}
#define JUST {0, 204, 386, 702, 884}
#define SUS {0, 200, 500, 700, 1000}
#define PATH_YO {{{0, 700, 200}, {500, 900, 0}, {200, 500, 900}, {700, 0, 200}},                                  \
                 {{0, 700, 200}, {200, 500, 900}, {500, 900, 0}, {700, 0, 200}}}
#define PATH_MINYO {{{0, 300, 700}, {300, 700, 1000}, {500, 1000, 0}, {1000, 500, 0}},                            \
                    {{0, 300, 700}, {1000, 500, 0}, {300, 700, 1000}, {500, 1000, 0}}}
#define PATH_MAJ {{{0, 400, 700}, {900, 0, 400}, {200, 700, 900}, {700, 900, 200}},                               \
                  {{0, 400, 700}, {700, 900, 200}, {900, 0, 400}, {200, 700, 900}}}
#define PATH_JUST {{{0, 386, 702}, {884, 0, 386}, {386, 702, 204}, {702, 884, 204}},                              \
                   {{0, 386, 702}, {204, 702, 0}, {884, 0, 386}, {702, 884, 204}}}
#define PATH_SUS {{{0, 500, 700}, {1000, 200, 500}, {500, 700, 0}, {700, 1000, 200}},                             \
                  {{700, 1000, 200}, {1000, 200, 500}, {500, 700, 0}, {0, 500, 700}}}
typedef struct {
    const char *name;
    int8_t v[P_NSTYLE];
    uint8_t tonic;                               /* degree 0 (MIDI) */
    int16_t cents[5];
    int16_t path[2][4][3];
    uint8_t inst, inst2, alt;                    /* the melody's instrument; another, alt % of the phrases */
    uint8_t climate;                             /* how rainy, % */
    uint8_t spout;                               /* the knock's degree (0 the tonic, 3 the fifth) */
    uint8_t birds, frogs, pond;                  /* how often, % */
    uint8_t sky, lamp;                           /* the screen's light; the stone lantern lit */
    int8_t trim;                                 /* its level, dB (the gardens within a few dB of each other) */
    const char *scale, *when;
} table_t;

static const table_t TABLES[EN_NSTYLES] = {
    /*                  Sho Spo Dri Mel Roo Ton Wid Bre Dri Evt */
    {"Hollow Culm",     {50, 50, 50, 50, 50, 50, 70, 40, 50, 50}, 50, YO, PATH_YO,
     INST_KOTO, INST_FLUTE, 20, 60, 0, 50, 40, 40, 0, 0, 0, "yo", "afternoon"},
    {"Engawa",          {40, 40, 55, 55, 45, 60, 70, 35, 50, 50}, 53, MAJ, PATH_MAJ,
     INST_RIN, INST_KOTO, 25, 35, 3, 90, 25, 30, 1, 0, 0, "major pentatonic", "morning"},
    {"Moss Lantern",    {50, 45, 45, 45, 60, 40, 70, 30, 50, 50}, 52, MINYO, PATH_MINYO,
     INST_FLUTE, INST_KOTO, 20, 55, 0, 25, 60, 40, 2, 1, 0, "min'yo", "evening"},
    {"Oiled Paper",     {70, 60, 60, 45, 45, 55, 75, 55, 50, 60}, 55, SUS, PATH_SUS,
     INST_KOTO, INST_RIN, 20, 80, 3, 20, 50, 40, 3, 0, 0, "suspended pentatonic", "midday"},
    {"Sixth Month",     {65, 50, 50, 50, 55, 45, 70, 40, 50, 50}, 48, YO, PATH_YO,
     INST_FLUTE, INST_KOTO, 35, 75, 3, 30, 70, 50, 4, 0, 0, "yo", "afternoon"},
    {"Koi Shadow",      {40, 45, 45, 50, 50, 60, 70, 30, 50, 50}, 51, JUST, PATH_JUST,
     INST_RIN, INST_FLUTE, 20, 40, 0, 50, 30, 90, 5, 0, 0, "just pentatonic", "late morning"},
    {"Cedar Bath",      {50, 40, 40, 40, 65, 35, 70, 25, 50, 45}, 57, MINYO, PATH_MINYO,
     INST_KOTO, INST_FLUTE, 30, 60, 0, 5, 90, 40, 6, 1, 0, "min'yo", "night"},
    {"Swept Moss",      {30, 45, 40, 55, 45, 65, 65, 45, 55, 55}, 55, YO, PATH_YO,
     INST_RIN, INST_KOTO, 30, 25, 0, 85, 20, 30, 7, 0, 0, "yo", "early morning"},
    {"Sumi Wash",       {80, 55, 60, 40, 55, 35, 75, 60, 50, 55}, 50, MINYO, PATH_MINYO,
     INST_FLUTE, INST_FLUTE, 0, 85, 3, 10, 40, 30, 8, 0, 0, "min'yo", "afternoon"},
    {"Teahouse Eaves",  {50, 50, 75, 50, 50, 50, 70, 30, 50, 50}, 58, MAJ, PATH_MAJ,
     INST_KOTO, INST_RIN, 25, 55, 0, 30, 50, 40, 9, 1, 0, "major pentatonic", "evening"},
    {"Ajisai Blue",     {60, 50, 55, 50, 50, 55, 70, 35, 50, 50}, 53, SUS, PATH_SUS,
     INST_RIN, INST_FLUTE, 40, 65, 3, 40, 50, 40, 10, 0, 0, "suspended pentatonic", "morning"},
    {"Stepping Stones", {35, 50, 45, 55, 50, 55, 70, 40, 50, 50}, 48, JUST, PATH_JUST,
     INST_KOTO, INST_FLUTE, 25, 30, 0, 70, 60, 50, 11, 0, 0, "just pentatonic", "late afternoon"},
};
static const table_t *tb(int i) { return &TABLES[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return tb(i)->name; }
const char *en_style_scale(int i) { return tb(i)->scale; }
const char *en_style_when(int i) { return tb(i)->when; }
int en_style_tonic(int i) { return tb(i)->tonic; }
int en_style_inst(int i) { return tb(i)->inst; }
int en_style_sky(int i) { return tb(i)->sky; }
int en_style_lamp(int i) { return tb(i)->lamp; }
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
    return t->tonic * 100 + 1200 * (deg / 5) + t->cents[deg % 5];
}
int en_in_set(int style, int cents)
{
    const table_t *t = tb(style);
    int k, rel = ((cents - t->tonic * 100) % 1200 + 1200) % 1200;
    for (k = 0; k < 5; k++) {
        int d = rel - t->cents[k];
        d = d < 0 ? -d : d;
        if (d <= 3 || d >= 1197)
            return 1;
    }
    return 0;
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
volatile uint8_t en_playing, en_style_i, en_chord_pc, en_chord_q, en_section, en_inst, en_voices;
volatile float en_rain, en_wet, en_shower, en_lull, en_gust, en_fill, en_tip, en_bell, en_bird, en_frog;
volatile float en_vu_l, en_vu_r;
volatile uint32_t en_drip_next[EN_NDRIP], en_knock_next;
volatile uint16_t en_chord_pcs;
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
static uint32_t rng = 0x9E3779B9u, nA = 0x2545F491u, nB = 0x1B873593u, nC = 0x68E31DA4u, kk = 0x5851F42Du,
                kk2 = 0x14057B7Eu;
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
enum { B_RAIN, B_WATER, B_BELLS, B_GARDEN, NBUS };
static float gbus[NBUS];                         /* the mix, as gains */
static float amb_g;                              /* the ambience fading in when playing, out when resting */

static int ff_on;                                /* the world runs silently (en_ff) */
static float rainf, wetf, fillf;                 /* the rain, the eaves, the spout, finely */

/* ----------------------------------------------------------- the chord --- */
static int16_t ch_t[3];
static int dc(int d) { return en_deg_cents(style_i, d); }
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
static int deg_near(int cents)                   /* the set's degree nearest a pitch */
{
    int d = (cents - tb(style_i)->tonic * 100) / 1200 * 5 - 5, best = 0, bd = 1 << 30, k;
    for (k = 0; k < 16; k++, d++) {
        int x;
        if (d < 0)
            continue;
        x = dc(d) - cents;
        x = x < 0 ? -x : x;
        if (x < bd) {
            bd = x;
            best = d;
        }
    }
    return best;
}
static int tone_in(int k, int lo)                /* chord tone k placed in [lo, lo + 1200) */
{
    int c = tb(style_i)->tonic * 100 + ch_t[k % 3];
    while (c < lo)
        c += 1200;
    while (c >= lo + 1200)
        c -= 1200;
    return c;
}
static void chord_set(void)
{
    const table_t *t = tb(style_i);
    const int16_t *c = t->path[W.path & 1][W.chord & 3];
    int k, iv;
    en_chord_pcs = 0;
    for (k = 0; k < 3; k++) {
        ch_t[k] = c[k];
        en_chord_pcs = (uint16_t)(en_chord_pcs | 1u << en_cents_pc(t->tonic * 100 + c[k]));
    }
    en_chord_pc = (uint8_t)en_cents_pc(t->tonic * 100 + c[0]);
    en_chord_q = 2;
    for (k = 1; k < 3; k++) {
        iv = ((c[k] - c[0]) % 1200 + 1200) % 1200;
        if (iv >= 370 && iv <= 410)
            en_chord_q = 0;
        else if (iv >= 260 && iv <= 330 && en_chord_q != 0)
            en_chord_q = 1;
    }
#ifdef EN_HOST
    if (en_dbg_chord && !ff_on)
        en_dbg_chord(en_now_ms, ch_t);
#endif
}

/* ---------------------------------------------------- struck resonators --- */
/* every tuned strike: a few two-pole resonators ringing down (the drips' jar, the koto, the bowl bells, the spout's
 * knock, the stalks, the temple bell), with a short burst of filtered noise for the strike */
#define NV 14
#define NM 6
typedef struct {
    float y1[NM], y2[NM], c[NM], r2[NM];
    float lvl, rb, damp;
    float nz, nzk, nza, nzlp;
    float gl, gr, send;
    uint8_t on, nm, bus, bell;
} mv_t;
static mv_t mv[NV];
typedef struct {
    uint8_t n;
    float ratio[NM], amp[NM], t60[NM];
} modes_t;
static const modes_t M_DRIP = {4, {1.0f, 2.01f, 3.02f, 4.7f}, {1.0f, 0.26f, 0.1f, 0.04f}, {2.2f, 1.2f, 0.7f, 0.35f}};
static const modes_t M_KOTO = {6, {1.0f, 2.003f, 3.008f, 4.015f, 5.025f, 6.04f},
                               {1.0f, 0.55f, 0.36f, 0.22f, 0.12f, 0.07f}, {3.0f, 2.1f, 1.4f, 0.95f, 0.65f, 0.45f}};
static const modes_t M_RIN = {5, {1.0f, 1.0016f, 2.71f, 2.716f, 5.15f}, {1.0f, 0.6f, 0.3f, 0.18f, 0.06f},
                              {5.0f, 5.0f, 2.4f, 2.4f, 1.1f}};
static const modes_t M_KNOCK = {3, {1.0f, 2.92f, 4.8f}, {1.0f, 0.3f, 0.12f}, {0.3f, 0.13f, 0.06f}};
static const modes_t M_CLACK = {3, {1.0f, 2.65f, 4.4f}, {1.0f, 0.4f, 0.18f}, {0.18f, 0.08f, 0.045f}};
static const modes_t M_BELL = {6, {1.0f, 1.0f, 2.0f, 2.0f, 2.988f, 4.07f}, {1.0f, 0.8f, 0.3f, 0.24f, 0.07f, 0.03f},
                               {18.0f, 18.0f, 9.0f, 9.0f, 4.0f, 2.0f}};

static mv_t *mv_get(void)
{
    int i;
    mv_t *v = &mv[0];
    float lo = 1e9f;
    for (i = 0; i < NV; i++)
        if (!mv[i].on)
            return &mv[i];
    for (i = 0; i < NV; i++)
        if (mv[i].lvl < lo) {
            lo = mv[i].lvl;
            v = &mv[i];
        }
    return v;
}
static void pan_gains(float p, float dry, float *gl, float *gr)
{
    p = fm_clampf(p, -1.0f, 1.0f) * (0.15f + 0.85f * pf(P_WIDTH));
    *gl = dry * 0.8f * (1.0f - 0.75f * p);
    *gr = dry * 0.8f * (1.0f + 0.75f * p);
}
/* modes md at f (Hz), level a, brightness (the upper modes' scale, each one step further), length (x the t60s), pan,
 * dry level, reverb send, bus; the strike's noise (level, cutoff, decay); a beat (Hz) on the second and fourth modes */
static void strike(const modes_t *md, float f, float a, float bright, float len, float pan, float dry, float send,
                   int bus, float nzamt, float nzfc, float nzdec, float beat)
{
    mv_t *v = mv_get();
    int m;
    float t0 = 0.05f, bm = 1.0f;
    v->nm = 0;
    for (m = 0; m < md->n; m++) {
        float fn = f * md->ratio[m] + (m == 1 ? beat : m == 3 ? beat * 1.5f : 0.0f), t = md->t60[m] * len, r, w, s;
        if (fn > 15000.0f)
            break;
        r = fm_expf(-6.9078f / (t * EN_SR));
        w = FM_TWO_PI * fn / EN_SR;
        s = fm_sinf(w * 0.5f);
        v->c[m] = 2.0f * r * (1.0f - 2.0f * s * s);
        v->r2[m] = r * r;
        v->y1[m] = a * md->amp[m] * bm * fm_sinf(w);
        v->y2[m] = 0.0f;
        v->nm = (uint8_t)(m + 1);
        bm *= bright;
        if (t > t0)
            t0 = t;
    }
    v->lvl = a;
    v->rb = fm_expf(-6.9078f * (float)BLK / (t0 * EN_SR));
    v->damp = 1.0f;
    v->nz = a * nzamt;
    v->nzk = tau(nzdec);
    v->nza = onepole(nzfc);
    v->nzlp = 0.0f;
    pan_gains(pan, dry, &v->gl, &v->gr);
    v->send = send;
    v->bus = (uint8_t)bus;
    v->bell = (uint8_t)(md == &M_BELL);
    v->on = 1;
}

/* ---- plips: a short sine chirp, the sound of a drop into water (rain on the pond, bubbles, a carp turning) */
#define NPL 8
typedef struct {
    float ph, inc, k, a, ad, gl, gr;
    int32_t left;
    uint8_t bus;
} pl_t;
static pl_t pl[NPL];
static void plip(float f0, float f1, float dur, float a, float pan, int bus)
{
    int i;
    pl_t *p = 0;
    float n = dur * EN_SR;
    for (i = 0; i < NPL; i++)
        if (pl[i].left <= 0) {
            p = &pl[i];
            break;
        }
    if (!p)
        return;
    p->ph = 0.0f;
    p->inc = f0 / EN_SR;
    p->k = fm_exp2f(fm_log2f(f1 / f0) / n);
    p->a = a;
    p->ad = tau(dur * 0.26f);
    p->left = (int32_t)n;
    pan_gains(pan, 1.0f, &p->gl, &p->gr);
    p->bus = (uint8_t)bus;
}

/* ---- the note log and the tests' ear */
static void note_on(int cents, float vel, int role, int kind, int spot)
{
    volatile en_logn_t *l;
    en_notes_played++;
    if (role == R_MEL || role == R_STRONG || role == R_BELL || role == R_KNOCK || role == R_KEY)
        en_last_note_ms = en_now_ms;
    DBG_NOTE(cents, vel, role);
    (void)role;
    if (kind < 0)                                /* (the animals: not on the screen's log) */
        return;
    l = &EN_LOG[en_log_w % EN_NLOG];
    l->on = en_now_ms ? en_now_ms : 1u;
    l->kind = (uint8_t)kind;
    l->spot = (uint8_t)spot;
    l->vel = (uint8_t)fm_clampf(vel * 127.0f, 1.0f, 127.0f);
    l->pc = (int8_t)en_cents_pc(cents);
    BARRIER();
    en_log_w = en_log_w + 1u;
}

/* ------------------------------------------------------- the instruments --- */
static float reg(int cents, int top)             /* high notes a little softer */
{
    return cents > top ? fm_exp2f((float)(top - cents) / 2400.0f) : 1.0f;
}
static void koto(int cents, float vel, int role)
{
    float tone = pf(P_TONE), f = ctof((float)cents);
    float bright = (0.5f + 0.55f * tone) * (0.75f + 0.3f * vel);
    strike(&M_KOTO, f, 0.17f * vel * reg(cents, 7200), fm_minf(bright, 0.98f), 1.0f, 0.2f, 1.0f, 0.28f, B_BELLS,
           0.35f + 0.3f * tone, 2600.0f + 3000.0f * tone, 0.004f, 0.0f);
    note_on(cents, vel, role, role == R_KEY ? L_KEY : L_MEL, 0);
}
static void rin(int cents, float vel, int role)
{
    float tone = pf(P_TONE), f = ctof((float)cents);
    strike(&M_RIN, f, 0.10f * vel * reg(cents, 7800), 0.55f + 0.4f * tone, 1.0f, 0.3f, 1.0f, 0.4f, B_BELLS, 0.06f,
           1800.0f, 0.006f, 0.0f);
    note_on(cents, vel, role, role == R_KEY ? L_KEY : L_MEL, 0);
}

/* ---- the flute: one breathy voice, a sine and two harmonics over band-passed breath; each note scoops up into its
 * pitch from a little below (as a bamboo flute is played), a slur between notes, vibrato that comes in late */
static struct {
    float ph, inc, tinc, gk;
    float amp, tamp, ka, kr;
    float vph, vd;
    float blp, bhp, br, bla, bha;
    float gl, gr;
    int32_t hold, age;
    uint8_t on;
} fl;
static void flute_note(int cents, float dur, float vel, int role)
{
    float f = ctof((float)cents);
    int fresh = !fl.on || fl.amp < 0.02f;
    fl.tinc = f / EN_SR;
    if (fresh) {
        fl.inc = fl.tinc * fm_exp2f(-45.0f / 1200.0f);   /* (the scoop) */
        fl.gk = 1.0f - fm_expf(-(float)BLK / (0.11f * EN_SR));
        fl.br = 0.9f;
        fl.amp = 0.0f;
        fl.vd = 0.0f;
    } else {
        fl.gk = 1.0f - fm_expf(-(float)BLK / (0.05f * EN_SR));
        fl.br = fm_maxf(fl.br, 0.35f);
    }
    fl.tamp = 0.075f * vel * reg(cents, 7600);
    fl.ka = 1.0f - fm_expf(-(float)BLK / ((fresh ? 0.16f : 0.06f) * EN_SR));
    fl.kr = 1.0f - fm_expf(-(float)BLK / (0.3f * EN_SR));
    fl.bla = onepole(fm_minf(f * 2.5f, 9000.0f));
    fl.bha = onepole(f * 0.6f);
    fl.hold = (int32_t)(dur * EN_SR);
    fl.age = 0;
    pan_gains(-0.15f, 1.0f, &fl.gl, &fl.gr);
    fl.on = 1;
    note_on(cents, vel, role, role == R_KEY ? L_KEY : L_MEL, 0);
}

/* ---- the temple bell, far off: a low tone and its octave each beating slowly against a twin, a little of the
 * upper partials, a soft thump of the log striker; mostly heard through the air (the reverb) */
static void bell_strike(float vel)
{
    int c = tb(style_i)->tonic * 100;
    while (c >= 5500)
        c -= 1200;
    while (c < 4300)
        c += 1200;
    strike(&M_BELL, ctof((float)c), 0.15f * vel, 0.8f, 1.0f, -0.3f, 0.42f, 0.75f, B_BELLS, 0.35f, 300.0f, 0.03f,
           0.7f + 0.3f * frand());
    note_on(c, vel, R_BELL, L_BELL, 0);
}

/* ---- the spout's knock: the bamboo's end back on its stone, tuned to the garden's tonic or fifth */
static void knock(void)
{
    const table_t *t = tb(style_i);
    int c = dc(t->spout), tone = (int)par[P_TONE];
    float v = 0.88f + 0.12f * frand();
    while (c >= 6800)
        c -= 1200;
    while (c < 5600)
        c += 1200;
    strike(&M_KNOCK, ctof((float)c), 0.19f * v, 0.7f + 0.003f * (float)tone, 1.0f, -0.5f, 1.0f, 0.3f, B_WATER, 0.5f,
           2200.0f + 15.0f * (float)tone, 0.003f, 0.0f);
    W.knocks++;
    note_on(c, v, R_KNOCK, L_KNOCK, 0);
}

/* ---- bamboo stalks knocking in a gust, tuned to the chord */
static void clack(float vel)
{
    int c = tone_in(irand(3), tb(style_i)->tonic * 100 + 2000);
    strike(&M_CLACK, ctof((float)c), 0.05f * vel, 0.7f, 1.0f, frand() < 0.5f ? -0.8f : 0.8f, 1.0f, 0.35f, B_GARDEN,
           0.4f, 3200.0f, 0.002f, 0.0f);
    note_on(c, vel, R_CLACK, L_CLACK, 0);
}

/* ---- a drip from the eaves into the buried jar: a clear ringing note (a tone of the chord), and the drop's plip */
static void drip(int k)
{
    const en_drip_t *d = &W.drip[k];
    int c = tone_in(d->tone, tb(style_i)->tonic * 100 + 1900) + (d->oct ? 1200 : 0);
    float vel = (0.6f + 0.4f * frand()) * (0.75f + 0.25f * wetf), f = ctof((float)c);
    strike(&M_DRIP, f, 0.06f * vel * reg(c, 8000), 0.6f + 0.4f * pf(P_TONE), 0.8f + 0.5f * pf(P_ROOM),
           0.25f + 0.15f * (float)k, 1.0f, 0.55f, B_WATER, 0.06f, 4000.0f, 0.002f, 0.0f);
    plip(900.0f + 500.0f * frand(), 1900.0f + 600.0f * frand(), 0.022f, 0.012f * vel, 0.3f + 0.15f * (float)k,
         B_WATER);
    note_on(c, vel, R_DRIP, L_DRIP, k);
}

/* ---- the bush warbler: a long whistle on a tone of the chord, then "ho-ke-kyo" (the notes of the set over it);
 * now and then the quick "kekyo kekyo" of a bird crossing the valley. Notes of segments: frequency and level, each
 * gliding */
#define NSEG 48
typedef struct {
    float dur, f0, f1, a0, a1;
} seg_t;
static struct {
    seg_t s[NSEG];
    int n, i;
    int32_t t, len;
    float ph, gl, gr, lvl;
    uint8_t on;
} bird;
static void bseg(float dur, float f0, float f1, float a0, float a1)
{
    seg_t *s;
    if (bird.n >= NSEG)
        return;
    s = &bird.s[bird.n++];
    s->dur = dur, s->f0 = f0, s->f1 = f1, s->a0 = a0, s->a1 = a1;
}
static void bnote(float dur, float f0, float f1, float a)   /* a note: a quick swell, held, a quick fade */
{
    float fm = f0 + (f1 - f0) * 0.1f, fn = f0 + (f1 - f0) * 0.9f;
    bseg(0.012f, f0, fm, 0.0f, a);
    bseg(dur - 0.024f, fm, fn, a, a * 0.85f);
    bseg(0.012f, fn, f1, a * 0.85f, 0.0f);
}
static void sing(void)
{
    int c = tone_in(irand(3), 8300), d = deg_near(c), k;
    float p1 = ctof((float)c);
    if (bird.on)
        return;
    bird.n = bird.i = 0;
    bird.t = 0;
    bird.lvl = 0.05f * (0.8f + 0.2f * frand());
    pan_gains(frand() < 0.5f ? -0.6f - 0.3f * frand() : 0.6f + 0.3f * frand(), 1.0f, &bird.gl, &bird.gr);
    if (frand() < 0.15f) {                       /* across the valley: kekyo kekyo ... */
        int n = 5 + irand(5);
        float a = 0.8f;
        for (k = 0; k < n; k++) {
            bnote(0.07f, ctof((float)dc(d + 3)), ctof((float)dc(d + 2)), a);
            bseg(0.04f, 0, 0, 0, 0);
            bnote(0.13f, ctof((float)dc(d + 1)), ctof((float)dc(d + 2)), a * 0.9f);
            bseg(0.11f + 0.03f * frand(), 0, 0, 0, 0);
            a *= 0.94f;
        }
    } else {                                     /* hoooo ... ho-ke-kyo */
        bnote(0.9f + 0.4f * frand(), p1 * 0.985f, p1, 0.75f);
        bseg(0.16f + 0.06f * frand(), 0, 0, 0, 0);
        bnote(0.1f, ctof((float)dc(d + 2)), ctof((float)dc(d + 2)), 0.9f);
        bseg(0.035f, 0, 0, 0, 0);
        bnote(0.07f, ctof((float)dc(d + 4)), ctof((float)dc(d + 3)), 0.85f);
        bseg(0.03f, 0, 0, 0, 0);
        bnote(0.34f, ctof((float)dc(d + 2)), ctof((float)dc(d + 3)), 1.0f);
    }
    bird.len = (int32_t)(bird.s[0].dur * EN_SR);
    bird.on = 1;
    note_on(c, bird.lvl * 15.0f, R_BIRD, -1, 0);
    DBG_EVENT(EV_BIRD, "the warbler");
}

/* ---- tree frogs: two, each a train of buzzy pulses ("kerokero") on a tone of the chord, a little apart in speed
 * so they fall in and out of step */
typedef struct {
    float ph, inc, bph, binc, a, gl, gr, e;
    int32_t pt, plen, per, wait;
    int pulses;
} frog_t;
static frog_t fr[2];
static int32_t frog_bout;                        /* samples left in a bout */
static void frog_train(int k)
{
    frog_t *f = &fr[k];
    int c = tone_in(k == 0 ? 0 : 2, 9150);
    float hz = ctof((float)c);
    f->inc = hz / EN_SR;
    f->binc = hz * 0.25f / EN_SR;
    f->per = (int32_t)(EN_SR / (k ? 8.4f : 7.3f) * (0.97f + 0.06f * frand()));
    f->plen = (int32_t)(0.042f * EN_SR);
    f->pt = 0;
    f->pulses = 6 + irand(10);
    f->a = 0.022f * (0.7f + 0.3f * frand());
    pan_gains(k ? 0.55f : -0.35f, 1.0f, &f->gl, &f->gr);
    note_on(c, f->a * 30.0f, R_FROG, -1, 0);
}
static void frogs(float sec)
{
    frog_bout = (int32_t)(sec * EN_SR);
    fr[0].wait = (int32_t)(0.1f * EN_SR);
    fr[1].wait = (int32_t)((0.6f + 1.2f * frand()) * EN_SR);
    DBG_EVENT(EV_FROGS, "frogs");
}

/* ---- things to come: a short queue, in samples */
enum { Q_KOTO, Q_RIN, Q_FLUTE, Q_BELL, Q_END, Q_CLACK };
#define NPEND 48
static struct {
    int32_t wait;
    float a, b;
    int16_t cents;
    uint8_t type, role, used;
} pend[NPEND];
static void later(float sec, int type, int cents, float a, float b, int role)
{
    int i;
    for (i = 0; i < NPEND; i++)
        if (!pend[i].used) {
            pend[i].used = 1;
            pend[i].wait = (int32_t)(sec * EN_SR);
            pend[i].type = (uint8_t)type;
            pend[i].cents = (int16_t)cents;
            pend[i].a = a;
            pend[i].b = b;
            pend[i].role = (uint8_t)role;
            return;
        }
}

/* ------------------------------------------------------------ the melody --- */
/* Motifs: steps over the set's notes (one step a note of the pentatonic), each with its length in half beats. A call
 * starts on a tone of the chord near the last note sung; its answer starts on a chord tone near the call's end and
 * ends on one. A call is kept for a few phrases (stated, answered, answered again, lifted), then a new one */
typedef struct {
    int8_t step[5];
    uint8_t len[5];
    uint8_t n;
} mot_t;
static const mot_t CALL[] = {
    {{0, 1, 2, 1}, {2, 1, 1, 4}, 4}, {{0, -1, 0}, {2, 2, 4}, 3},          {{0, 2, 1, 0}, {1, 1, 2, 4}, 4},
    {{0, 1, 0, -1, 0}, {2, 1, 1, 2, 4}, 5}, {{0, 3, 2}, {2, 2, 4}, 3},    {{0, -2, -1}, {3, 1, 4}, 3},
    {{0, 1, 3, 2}, {2, 1, 1, 4}, 4},
};
static const mot_t ANSWER[] = {
    {{0, -1, -2}, {2, 2, 5}, 3}, {{0, 1, 0, -1}, {1, 1, 2, 5}, 4}, {{0, -1, 0, -2}, {2, 1, 1, 5}, 4},
    {{0, 0, -1}, {2, 2, 5}, 3},  {{0, 2, 1}, {2, 2, 5}, 3},        {{0, -1, 1, 0}, {2, 1, 1, 5}, 4},
};
#define NCALL (int)(sizeof CALL / sizeof CALL[0])
#define NANS (int)(sizeof ANSWER / sizeof ANSWER[0])

static struct {
    int32_t left;                                /* seconds to the next phrase */
    int call, uses, prev;                        /* the call kept; phrases on it; the last pitch sung */
} mel;
static int chord_left;                           /* seconds to the next chord */

static int mel_degs(int inst, int *mg)           /* the melody's notes: degrees in its register, low to high */
{
    int lo = tb(style_i)->tonic * 100 + (inst == INST_RIN ? 2400 : 1200), hi = lo + (inst == INST_FLUTE ? 1700 : 1900);
    int d = deg_near(lo), n = 0;
    if (dc(d) < lo)
        d++;
    while (dc(d) <= hi && n < 12)
        mg[n++] = d++;
    return n;
}
static int near_tone(const int *mg, int n, int cents, int stable)   /* index of the chord tone nearest (stable: no
                                                                       third) */
{
    int i, best = -1, bd = 1 << 30;
    for (i = 0; i < n; i++) {
        int c = dc(mg[i]), to = tone_of(c), d = c - cents;
        d = d < 0 ? -d : d;
        if (to < 0 || (stable && to == 1 && en_chord_q != 2))
            continue;
        if (d < bd) {
            bd = d;
            best = i;
        }
    }
    return best;
}
static void play_note(int inst, int cents, float vel, float dur, float at, int role)
{
    later(at, inst == INST_KOTO ? Q_KOTO : inst == INST_RIN ? Q_RIN : Q_FLUTE, cents, vel, dur, role);
}
/* a motif from index a: its notes into the queue from t; the last pitch's index */
static int motif(int inst, const mot_t *m, const int *mg, int n, int a, float *t, float hb, float vel, int answer)
{
    int i, idx = a;
    for (i = 0; i < m->n; i++) {
        int role = i == 0 ? R_STRONG : R_MEL;
        float d = hb * (float)m->len[i];
        idx = a + m->step[i];
        idx = idx < 0 ? -idx : idx >= n ? 2 * (n - 1) - idx : idx;   /* (past the end: turns back) */
        idx = idx < 0 ? 0 : idx >= n ? n - 1 : idx;
        if (answer && i == m->n - 1) {          /* an answer comes home on a stable chord tone */
            int e = near_tone(mg, n, dc(mg[idx]), 1);
            if (e < 0)
                e = near_tone(mg, n, dc(mg[idx]), 0);
            if (e >= 0)
                idx = e;
            role = R_STRONG;
            d *= 1.3f;
        }
        play_note(inst, dc(mg[idx]), vel * (i == 0 ? 1.0f : 0.86f + 0.1f * frand()), d * 0.96f, *t, role);
        if (inst == INST_KOTO && answer && i == m->n - 1 && idx >= 5)   /* the koto's last note with its octave */
            play_note(inst, dc(mg[idx - 5]), vel * 0.55f, d, *t + 0.02f, R_MEL);
        *t += d;
    }
    return idx;
}
static void phrase(void)
{
    const table_t *t = tb(style_i);
    int inst = frand() * 100.0f < (float)t->alt ? t->inst2 : t->inst, mg[12], n, a, ans, last;
    float tt = 0.0f, hb = inst == INST_FLUTE ? 0.5f + 0.1f * frand() : inst == INST_RIN ? 0.42f : 0.33f + 0.06f * frand();
    float vel = 0.78f + 0.12f * frand();
    int target;
    n = mel_degs(inst, mg);
    if (n < 5)
        return;
    if (mel.uses >= 3 || mel.uses == 0) {        /* a new call */
        mel.call = irand(NCALL);
        mel.uses = 0;
    }
    target = mel.prev ? mel.prev : dc(mg[n / 2]);
    if (mel.uses == 2)
        target += 500;                           /* the third time: lifted */
    a = near_tone(mg, n, target, 0);
    if (a < 0)
        return;
    if (inst == INST_KOTO && frand() < 0.3f && a >= 4) {   /* a glissando up into the first note */
        int k;
        for (k = 4; k >= 1; k--) {
            play_note(inst, dc(mg[a - k]), 0.32f + 0.04f * (float)(4 - k), 0.3f, tt, R_GRACE);
            tt += 0.075f;
        }
    }
    last = motif(inst, &CALL[mel.call], mg, n, a, &tt, hb, vel, 0);
    tt += hb * (float)(2 + irand(2));
    {                                            /* the answer: from another chord tone near the call's end */
        int i, bd = 1 << 30;
        ans = last;
        for (i = 0; i < n; i++) {
            int d = dc(mg[i]) - dc(mg[last]);
            d = (d < 0 ? -d : d) + (i < last ? 0 : 40);   /* (a little likelier below: answers fall) */
            if (i != last && tone_of(dc(mg[i])) >= 0 && d < bd) {
                bd = d;
                ans = i;
            }
        }
    }
    last = motif(inst, &ANSWER[irand(NANS)], mg, n, ans, &tt, hb, vel * 0.9f, 1);
    mel.prev = dc(mg[last]);
    mel.uses++;
    W.phrases++;
    en_inst = (uint8_t)inst;
    en_section = SEC_PHRASE;
    later(tt + 1.5f, Q_END, 0, 0, 0, 0);
    DBG_EVENT(EV_NONE, "phrase");
}
static void mel_next(void)                       /* the gap to the next phrase */
{
    float m = pf(P_MELODY);
    mel.left = (int32_t)((24.0f + 40.0f * frand()) * fm_exp2f((0.5f - m) * 2.6f));
}

/* ------------------------------------------------------------- the world --- */
void en_world_fresh(int style, en_world_t *w)
{
    const table_t *t = tb(style);
    int i;
    for (i = 0; i < (int)sizeof *w; i++)
        ((uint8_t *)w)[i] = 0;
    w->magic = EN_WORLD_MAGIC;
    w->style = (uint8_t)style;
    w->rng = en_hash(0x42414D42u, (uint32_t)style);
    w->rain = (uint16_t)(150 + t->climate * 6);
    w->rain_to = w->rain;
    w->wet = w->rain;
    w->rain_left = (uint16_t)(10 + wrand(w, 20));
    w->shower_left = (uint16_t)((20 + wrand(w, 40)) * 16);
    w->lull_left = (uint16_t)((30 + wrand(w, 50)) * 16);
    w->bell_left = (uint16_t)((5 + wrand(w, 8)) * 16);
    w->fill = (uint16_t)wrand(w, 800);
    for (i = 0; i < EN_NDRIP; i++) {             /* four drip spots: slow, slower, ... each on its own beat */
        static const uint16_t P0[EN_NDRIP] = {2600, 3700, 5200, 7100};
        static const uint8_t TONE[EN_NDRIP] = {0, 2, 1, 0};
        w->drip[i].period = (uint16_t)(P0[i] + wrand(w, P0[i] / 3));
        w->drip[i].tone = TONE[i];
        w->drip[i].oct = (uint8_t)(i == 3);
    }
}
int en_world_valid(const en_world_t *w, int style)
{
    int i;
    if (w->magic != EN_WORLD_MAGIC || w->style != style || w->rain > 1000 || w->rain_to > 1000 || w->wet > 1000 ||
        w->fill > 1000 || w->chord > 3 || w->path > 1)
        return 0;
    for (i = 0; i < EN_NDRIP; i++)
        if (w->drip[i].period < 800 || w->drip[i].period > 20000 || w->drip[i].tone > 2 || w->drip[i].oct > 1)
            return 0;
    return 1;
}

static int32_t sec_left;                         /* samples to the world's next second */
static int sec_n;
static int shower_t = -1, lull_t = -1;           /* seconds into a shower, a lull (-1: none) */
static int32_t bird_s, frog_s, first_bell;       /* seconds to the next song, frog bout, the first bell */

static void shower(void)
{
    shower_t = 0;
    lull_t = -1;
    en_lull = 0.0f;
    W.showers++;
    DBG_EVENT(EV_SHOWER, "a shower");
}
static void lull(void)
{
    lull_t = 0;
    shower_t = -1;
    en_shower = 0.0f;
    W.lulls++;
    DBG_EVENT(EV_LULL, "a lull");
}
static void toll(void)
{
    W.bells++;
    DBG_EVENT(EV_BELL, "the temple bell");
    if (ff_on)
        return;
    bell_strike(0.9f + 0.1f * frand());
    if (frand() < 0.45f) {                       /* struck again, slowly */
        later(17.0f + 5.0f * frand(), Q_BELL, 0, 0.85f, 0, 0);
        if (frand() < 0.35f)
            later(36.0f + 6.0f * frand(), Q_BELL, 0, 0.8f, 0, 0);
    }
}

static void world_minute(void)
{
    const table_t *t = tb(style_i);
    float rate = drift_rate(par[P_DRIFT]), ev = par[P_EVENTS] ? fm_exp2f((float)(par[P_EVENTS] - 50) / 25.0f) : 0.0f;
    uint16_t step = (uint16_t)(ev * 16.0f + 0.5f);
    W.minutes++;
    if (W.rain_left)
        W.rain_left--;
    if (!W.rain_left) {                          /* the weather turns */
        float w = fm_clampf((float)t->climate * 0.01f + (pf(P_SHOWERS) - 0.5f) * 0.9f, 0.0f, 1.0f);
        float u = (float)wrand(&W, 1000) * 0.001f;
        W.rain_to = (uint16_t)(fm_clampf(0.06f + 0.8f * w * (0.45f + 0.75f * u), 0.04f, 0.92f) * 1000.0f);
        W.rain_left = (uint16_t)fm_clampf((14.0f + (float)wrand(&W, 36)) / rate, 3.0f, 200.0f);
    }
    W.rain = (uint16_t)(rainf * 1000.0f);
    W.wet = (uint16_t)(wetf * 1000.0f);
    W.fill = (uint16_t)(fm_clampf(fillf, 0.0f, 1.0f) * 1000.0f);
    if (step) {
        int busy = shower_t >= 0 || lull_t >= 0;
        if (W.shower_left > step)
            W.shower_left = (uint16_t)(W.shower_left - step);
        else {
            W.shower_left = (uint16_t)((25 + wrand(&W, 50) - t->climate / 5) * 16);
            if (!busy) {
                shower();
                busy = 1;
            }
        }
        if (W.lull_left > step)
            W.lull_left = (uint16_t)(W.lull_left - step);
        else {
            W.lull_left = (uint16_t)((30 + wrand(&W, 60) + t->climate / 3) * 16);
            if (!busy)
                lull();
        }
        if (W.bell_left > step)
            W.bell_left = (uint16_t)(W.bell_left - step);
        else {
            W.bell_left = (uint16_t)((6 + wrand(&W, 10)) * 16);
            toll();
        }
    }
}

/* a shower: up over 45 s, held four minutes, down over two and a half; a lull: down over a minute, held seven, back
 * over two */
static float shower_at(int s)
{
    return s < 0 ? 0.0f : s < 45 ? (float)s / 45.0f : s < 285 ? 1.0f : s < 435 ? 1.0f - (float)(s - 285) / 150.0f : 0.0f;
}
static float lull_at(int s)
{
    return s < 0 ? 0.0f : s < 60 ? (float)s / 60.0f : s < 480 ? 1.0f : s < 600 ? 1.0f - (float)(s - 480) / 120.0f : 0.0f;
}

static void world_second(void)
{
    const table_t *t = tb(style_i);
    float target = (float)W.rain_to * 0.001f, rate = drift_rate(par[P_DRIFT]);
    if (shower_t >= 0) {
        en_shower = shower_at(shower_t);
        target = fm_maxf(target, 0.45f + 0.47f * en_shower);
        if (++shower_t > 435) {
            shower_t = -1;
            en_shower = 0.0f;
        }
    }
    if (lull_t >= 0) {
        en_lull = lull_at(lull_t);
        target *= 1.0f - 0.9f * en_lull;
        if (++lull_t > 600) {
            lull_t = -1;
            en_lull = 0.0f;
        }
    }
    rainf += (target - rainf) * (shower_t >= 0 || lull_t >= 0 ? 1.0f / 35.0f : fm_minf(rate / 200.0f, 0.1f));
    wetf += (rainf - wetf) * (rainf > wetf ? 1.0f / 15.0f : fm_minf(rate / 320.0f, 0.1f));
    en_rain = rainf;
    en_wet = wetf;
    if (!ff_on) {
        if (--chord_left <= 0) {                 /* the chord moves on (never under a phrase) */
            if (en_section == SEC_PHRASE)
                chord_left = 4;
            else {
                W.chord = (uint8_t)((W.chord + 1u) & 3u);
                if (!W.chord)
                    W.path = (uint8_t)(wetf > 0.45f);
                chord_set();
                chord_left = 40 + irand(40);
            }
        }
        if (par[P_MELODY] && en_section == SEC_GAP && --mel.left <= 0) {
            phrase();
            mel_next();
        }
        {                                        /* the warbler: between showers */
            float b = (float)t->birds * 0.01f * (rainf < 0.25f ? 1.0f : rainf < 0.5f ? 0.3f : 0.04f) * (1.0f + en_lull);
            if (--bird_s <= 0) {
                if (b > 0.005f && !bird.on)
                    sing();
                bird_s = (int32_t)fm_clampf((10.0f + 28.0f * frand()) / fm_maxf(b, 0.02f), 8.0f, 900.0f);
            }
        }
        {                                        /* the frogs: in the wet, less in a downpour */
            float f = (float)t->frogs * 0.01f * (wetf > 0.22f ? 1.0f : 0.15f) * (rainf > 0.8f ? 0.4f : 1.0f);
            if (--frog_s <= 0) {
                if (f > 0.01f)
                    frogs(3.0f + 6.0f * frand());
                frog_s = (int32_t)fm_clampf((14.0f + 36.0f * frand()) / fm_maxf(f, 0.03f), 10.0f, 900.0f);
            }
        }
        if (en_gust > 0.6f && frand() < (en_gust - 0.6f) * 0.8f) {   /* stalks knocking in a gust */
            int k, nk = 1 + irand(3);
            for (k = 0; k < nk; k++)
                later(0.12f * (float)k + 0.05f * frand(), Q_CLACK, 0, 0.6f + 0.4f * frand(), 0, 0);
        }
        if (frand() < (float)t->pond * 0.0001f * 1.4f) {   /* a carp turns */
            plip(240.0f + 60.0f * frand(), 520.0f, 0.09f, 0.05f, 0.1f, B_WATER);
            plip(700.0f, 1300.0f, 0.03f, 0.015f, 0.15f, B_WATER);
            note_on(dc(0), 0.4f, R_GRACE, L_PLOP, 0);
        }
        if (first_bell > 0 && --first_bell == 0)
            toll();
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

/* ---- the drips: each spot on its own steady beat while the eaves are wet enough for it */
static int32_t drip_left[EN_NDRIP];
static uint8_t drip_was;
static float drip_period(int i)                  /* samples */
{
    return (float)W.drip[i].period * 52.0f * (1.9f - 1.2f * wetf) * (1.7f - 1.2f * pf(P_DRIPS));
}
static void drips(int32_t k)
{
    int i, nd = par[P_DRIPS] ? 1 + (int)(pf(P_DRIPS) * 3.2f + 0.9f) : 0;
    uint8_t on = 0;
    for (i = 0; i < EN_NDRIP; i++) {
        if (i >= nd || wetf < 0.06f + 0.1f * (float)i) {
            en_drip_next[i] = 0;
            continue;
        }
        on |= (uint8_t)(1u << i);
        if (!(drip_was >> i & 1u))
            drip_left[i] = (int32_t)(drip_period(i) * (0.3f + 0.7f * frand()));
        drip_left[i] -= k;
        if (drip_left[i] <= 0) {
            drip(i);
            drip_left[i] += (int32_t)(drip_period(i) * (0.97f + 0.06f * frand()));
            if (drip_left[i] < 4000)
                drip_left[i] = 4000;
        }
        en_drip_next[i] = en_now_ms + (uint32_t)(drip_left[i] / 44);
    }
    drip_was = on;
}

/* ---- the spout: fills from its pipe (faster in the rain), tips, pours, knocks back on its stone */
static int32_t tip_n = -1;                       /* samples since it tipped (-1: filling) */
static int knocked;
static float spout_j = 1.0f, pour_e;
static void spout(int32_t k)
{
    if (tip_n < 0) {
        float r;
        if (!par[P_SPOUT]) {
            en_knock_next = 0;
            return;
        }
        r = (0.03f + 0.08f * wetf) * fm_exp2f((pf(P_SPOUT) - 0.5f) * 2.8f) * spout_j;
        fillf += r * (float)k / EN_SR;
        en_knock_next = fillf > 0.7f ? en_now_ms + (uint32_t)((1.0f - fillf) / r * 1000.0f) + 670u : 0u;
        if (fillf >= 1.0f) {
            fillf = 1.0f;
            tip_n = 0;
            knocked = 0;
            pour_e = 1.0f;
            DBG_EVENT(EV_KNOCK, "the spout tips");
        }
    } else {
        float t;
        tip_n += k;
        t = (float)tip_n / EN_SR;
        en_tip = t < 0.18f ? t / 0.18f : t < 0.55f ? 1.0f : t < 0.67f ? 1.0f - (t - 0.55f) / 0.12f : 0.0f;
        fillf = t < 0.5f ? 1.0f - t / 0.5f : 0.0f;
        if (t >= 0.67f && !knocked) {
            knock();
            knocked = 1;
            en_knock_next = 0;
        }
        if (t >= 1.0f) {
            tip_n = -1;
            en_tip = 0.0f;
            spout_j = 0.8f + 0.4f * frand();
        }
    }
    en_fill = fillf;
}

static void world_take(void)                     /* after a new world: its derived state */
{
    int i;
    rainf = (float)W.rain * 0.001f;
    wetf = (float)W.wet * 0.001f;
    fillf = (float)W.fill * 0.001f;
    en_rain = rainf;
    en_wet = wetf;
    en_fill = fillf;
    shower_t = lull_t = -1;
    en_shower = en_lull = 0.0f;
    tip_n = -1;
    en_tip = 0.0f;
    for (i = 0; i < EN_NDRIP; i++)
        en_drip_next[i] = 0;
    drip_was = 0;
    chord_set();
    chord_left = 30 + irand(30);
    mel.left = 9 + irand(8);
    mel.uses = 0;
    mel.prev = 0;
    bird_s = 12 + irand(25);
    frog_s = 20 + irand(30);
    first_bell = 40 + irand(30);
    en_section = SEC_GAP;
    world_publish();
}

/* ---- a key: the garden's instrument on the nearest note of the set */
static int key_fl = -1;
static void key(int note, int vel)
{
    int c;
    float lv;
    note &= 127;
    if (!vel) {
        if (key_fl == note) {
            fl.hold = 0;
            key_fl = -1;
        }
        return;
    }
    if (!par[P_TOUCH])
        return;
    c = dc(deg_near(note * 100));
    lv = (0.35f + 0.65f * pf(P_TOUCH)) * (0.6f + 0.4f * (float)vel / 127.0f);
    switch (tb(style_i)->inst) {
    case INST_RIN: rin(c, lv, R_KEY); break;
    case INST_FLUTE:
        flute_note(c, 60.0f, lv, R_KEY);
        key_fl = note;
        break;
    default: koto(c, lv, R_KEY); break;
    }
}

/* -------------------------------------------------------------- spaces --- */
/* the air: four delay lines, a Householder mix, damped; three diffusers before */
#define RV0 1913
#define RV1 2381
#define RV2 2939
#define RV3 3571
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
static void air_init(void);
static void quiet(void)
{
    int i;
    for (i = 0; i < NV; i++)
        mv[i].on = 0;
    for (i = 0; i < NPL; i++)
        pl[i].left = 0;
    for (i = 0; i < NPEND; i++)
        pend[i].used = 0;
    fl.on = 0;
    fl.amp = fl.tamp = 0.0f;
    bird.on = 0;
    fr[0].pulses = fr[1].pulses = 0;
    frog_bout = 0;
    key_fl = -1;
    en_section = SEC_GAP;
}

static void play_on(int on)
{
    int i;
    if (on && !en_playing) {
        en_playing = 1;
        drip_was = 0;
        mel.left = 6 + irand(6);
    } else if (!on && en_playing) {              /* resting: what rings, rings away; the place fades out */
        en_playing = 0;
        for (i = 0; i < NPEND; i++)
            pend[i].used = 0;
        for (i = 0; i < NV; i++)
            mv[i].damp = fm_expf(-(float)BLK / (1.2f * EN_SR));
        if (key_fl < 0)
            fl.hold = 0;
        bird.on = 0;
        fr[0].pulses = fr[1].pulses = 0;
        frog_bout = 0;
        en_section = SEC_GAP;
        for (i = 0; i < EN_NDRIP; i++)
            en_drip_next[i] = 0;
        en_knock_next = 0;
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
            if (en_playing && en_section == SEC_GAP) {
                phrase();
                mel_next();
            } else if (en_playing) {
                mel.left = 1;                    /* (one playing: the next right after it) */
            }
            break;
        case C_FF: ff(b); break;
        case C_EVENT:
            if (a == EV_SHOWER)
                shower();
            else if (a == EV_LULL)
                lull();
            else if (a == EV_BELL)
                toll();
            else if (a == EV_BIRD)
                sing();
            else if (a == EV_FROGS)
                frogs(6.0f);
            else if (a == EV_KNOCK && tip_n < 0)
                fillf = 0.999f;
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
    air_init();
    quiet();
    style_i = 0;
    en_style_i = 0;
    en_playing = 0;
    en_notes_played = 0;
    amb_g = 0.0f;
    sec_left = (int32_t)EN_SR;
    sec_n = 0;
    en_world_fresh(0, &W);
    world_take();
}

static float hp_l, hp_r, lev;
static float vu_acc_l, vu_acc_r;
static uint32_t vu_n;

static void render_strikes(uint32_t n)
{
    int i, m, k = 0;
    uint32_t j;
    float vb[BLK];
    for (i = 0; i < NV; i++) {
        mv_t *v = &mv[i];
        float nz = v->nz, nzk = v->nzk, nza = v->nza, nlp = v->nzlp, g, gl, gr, sd;
        if (!v->on)
            continue;
        g = gbus[v->bus];
        if (g < 1e-6f) {                         /* its part off: gone */
            v->on = 0;
            continue;
        }
        k++;
        for (j = 0; j < n; j++)
            vb[j] = 0.0f;
        if (v->damp < 1.0f)                      /* resting: rung away sooner */
            for (m = 0; m < v->nm; m++) {
                v->y1[m] *= v->damp;
                v->y2[m] *= v->damp;
            }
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
        v->lvl *= v->rb * v->damp;
        if (v->nm > 2 && v->lvl < 1e-3f)
            v->nm = 2;                           /* the upper modes gone first */
        if (nz > 1e-5f) {
            for (j = 0; j < n; j++) {
                nlp += (noise(&nC) * nz - nlp) * nza;
                nz *= nzk;
                vb[j] += nlp;
            }
            v->nz = nz;
            v->nzlp = nlp;
        }
        gl = v->gl * g, gr = v->gr * g, sd = v->send * g;
        for (j = 0; j < n; j++) {
            bufl[j] += vb[j] * gl;
            bufr[j] += vb[j] * gr;
            rvin[j] += vb[j] * sd;
        }
        if (v->lvl < 4e-5f && v->nz < 1e-5f)
            v->on = 0;
        if (v->bell)                             /* the temple bell, for the screen */
            en_bell = fm_minf(v->lvl * 9.0f, 1.0f);
    }
    en_voices = (uint8_t)k;
}

static void render_plips(uint32_t n)
{
    int i;
    uint32_t j;
    for (i = 0; i < NPL; i++) {
        pl_t *p = &pl[i];
        float ph = p->ph, inc = p->inc, kk_ = p->k, a = p->a, ad = p->ad, g = gbus[p->bus], gl, gr;
        uint32_t m;
        if (p->left <= 0)
            continue;
        if (p->bus != B_WATER)
            g *= amb_g;
        gl = p->gl * g, gr = p->gr * g;
        m = (uint32_t)p->left < n ? (uint32_t)p->left : n;
        for (j = 0; j < m; j++) {
            float x;
            ph = wrap1(ph + inc);
            inc *= kk_;
            x = sn(ph) * a;
            a *= ad;
            bufl[j] += x * gl;
            bufr[j] += x * gr;
            rvin[j] += x * g * 0.3f;
        }
        p->ph = ph, p->inc = inc, p->a = a;
        p->left -= (int32_t)n;
    }
}

static void render_flute(uint32_t n)
{
    uint32_t j;
    float a0, a1, da, inc0, g = gbus[B_BELLS], gl, gr, vib, br0, brk;
    if (!fl.on)
        return;
    if (fl.hold > 0)
        fl.hold -= (int32_t)n;
    else
        fl.tamp = 0.0f;
    fl.age += (int32_t)n;
    a0 = fl.amp;
    fl.amp += (fl.tamp - fl.amp) * (fl.tamp > fl.amp ? fl.ka : fl.kr);
    a1 = fl.amp;
    if (fl.tamp <= 0.0f && fl.amp < 2e-5f) {
        fl.on = 0;
        return;
    }
    if (g < 1e-6f)
        return;
    da = (a1 - a0) / (float)n;
    inc0 = fl.inc;
    fl.inc += (fl.tinc - fl.inc) * fl.gk;
    fl.vd += (((float)fl.age > 0.6f * EN_SR ? 0.0085f : 0.0f) - fl.vd) * 0.008f;
    fl.vph = wrap1(fl.vph + 5.1f * (float)n / EN_SR);
    vib = 1.0f + fl.vd * sn(fl.vph);
    br0 = fl.br;
    brk = fm_expf(-(float)n / (0.12f * EN_SR));
    fl.br = 0.16f + (fl.br - 0.16f) * brk;
    {
        float ph = fl.ph, inc = inc0 * vib, dinc = (fl.inc - inc0) * vib / (float)n, blp = fl.blp, bhp = fl.bhp;
        float bla = fl.bla, bha = fl.bha, dbr = (fl.br - br0) / (float)n, br = br0;
        gl = fl.gl * g, gr = fl.gr * g;
        for (j = 0; j < n; j++) {
            float p2, x, b;
            ph = wrap1(ph + inc);
            inc += dinc;
            p2 = ph + ph;
            p2 = p2 >= 1.0f ? p2 - 1.0f : p2;
            x = sn(ph) + 0.2f * sn(p2) + 0.06f * sn(wrap1(p2 + ph >= 1.0f ? p2 + ph - 1.0f : p2 + ph));
            blp += (noise(&nC) - blp) * bla;
            bhp += (blp - bhp) * bha;
            b = (blp - bhp) * br * 2.2f;
            x = (x + b) * a0;
            bufl[j] += x * gl;
            bufr[j] += x * gr;
            rvin[j] += x * g * 0.4f;
            a0 += da;
            br += dbr;
        }
        fl.ph = ph, fl.blp = blp, fl.bhp = bhp;
    }
}

static void render_bird(uint32_t n)
{
    uint32_t j;
    const seg_t *s;
    float fr0, fr1, f0, f1, a0, a1, inc, dinc, da, g = gbus[B_GARDEN] * amb_g, gl, gr, ph;
    if (!bird.on) {
        en_bird *= 0.95f;
        return;
    }
    s = &bird.s[bird.i];
    fr0 = (float)bird.t / (float)bird.len;
    fr1 = fm_minf((float)(bird.t + (int32_t)n) / (float)bird.len, 1.0f);
    a0 = (s->a0 + (s->a1 - s->a0) * fr0) * bird.lvl;
    a1 = (s->a0 + (s->a1 - s->a0) * fr1) * bird.lvl;
    en_bird = fm_minf(fm_maxf(a1 * 25.0f, en_bird * 0.95f), 1.0f);
    if (s->f0 > 0.0f && g > 1e-6f) {
        float lr = fm_log2f(s->f1 / s->f0);
        f0 = s->f0 * fm_exp2f(lr * fr0);
        f1 = s->f0 * fm_exp2f(lr * fr1);
        inc = f0 / EN_SR;
        dinc = (f1 - f0) / EN_SR / (float)n;
        da = (a1 - a0) / (float)n;
        gl = bird.gl * g, gr = bird.gr * g;
        ph = bird.ph;
        for (j = 0; j < n; j++) {
            float p2, x;
            ph = wrap1(ph + inc);
            inc += dinc;
            p2 = ph + ph;
            x = (sn(ph) + 0.1f * sn(p2 >= 1.0f ? p2 - 1.0f : p2)) * a0;
            a0 += da;
            bufl[j] += x * gl;
            bufr[j] += x * gr;
            rvin[j] += x * g * 0.45f;
        }
        bird.ph = ph;
    }
    bird.t += (int32_t)n;
    if (bird.t >= bird.len) {
        bird.t = 0;
        if (++bird.i >= bird.n)
            bird.on = 0;
        else
            bird.len = (int32_t)(bird.s[bird.i].dur * EN_SR);
        if (bird.len < 1)
            bird.len = 1;
    }
}

static void render_frogs(uint32_t n)
{
    int k;
    uint32_t j;
    float g = gbus[B_GARDEN] * amb_g, lvl = 0.0f;
    if (frog_bout > 0)
        frog_bout -= (int32_t)n;
    for (k = 0; k < 2; k++) {
        frog_t *f = &fr[k];
        float e0, e1, de, ph, bph, gl, gr;
        int32_t att = (int32_t)(0.008f * EN_SR);
        if (f->pulses <= 0) {
            if (frog_bout > 0 && en_playing) {
                f->wait -= (int32_t)n;
                if (f->wait <= 0) {
                    frog_train(k);
                    f->wait = (int32_t)((0.5f + 1.6f * frand()) * EN_SR);
                }
            }
            continue;
        }
        e0 = f->e;
        f->pt += (int32_t)n;
        if (f->pt >= f->per) {
            f->pt -= f->per;
            f->pulses--;
        }
        e1 = f->pt < att ? (float)f->pt / (float)att : f->pt < f->plen ? 1.0f - (float)(f->pt - att) / (float)(f->plen - att) : 0.0f;
        e1 = f->pulses > 0 ? e1 * e1 : 0.0f;
        f->e = e1;
        lvl = fm_maxf(lvl, e1);
        if (g < 1e-6f || (e0 < 1e-4f && e1 < 1e-4f))
            continue;
        de = (e1 - e0) / (float)n;
        ph = f->ph, bph = f->bph, gl = f->gl * g * f->a, gr = f->gr * g * f->a;
        for (j = 0; j < n; j++) {
            float b, x;
            ph = wrap1(ph + f->inc);
            bph = wrap1(bph + f->binc);
            b = 0.5f + 0.5f * sn(bph);
            x = sn(ph) * (0.3f + 0.7f * b * b) * e0;
            e0 += de;
            bufl[j] += x * gl;
            bufr[j] += x * gr;
            rvin[j] += x * g * f->a * 0.5f;
        }
        f->ph = ph, f->bph = bph;
    }
    en_frog = en_frog * 0.9f + lvl * 0.1f;
}

/* the rain (RAIN): mostly a dense wash of filtered noise; over it very many quiet drops, each a soft swell of noise
 * through a short resonance (its own pitch, level and length), so they blur together; fewer, lower taps on the
 * stones; now and then a heavier drop off a leaf that stands out; plips on the pond. The spout's pipe trickling and
 * its pour (WATER). The wind in the bamboo: a low breath and the leaves' rustle in the gusts (GARDEN) */
#define NRF 16
static float RF[NRF], RDK[8];                    /* resonances 1.1 .. 6.4 kHz (state-variable f); drop decays */
typedef struct {
    float tgt, env, dk, lo, bd, f;
} grain_t;
static grain_t gL, gR, gS, gD, gT;
static inline void grain_kick(grain_t *g, float amp, uint32_t h, int flo, int fn)
{
    g->tgt = fm_maxf(g->tgt, amp);
    g->f = RF[flo + (int)((h >> 4) % (uint32_t)fn)];
    g->dk = RDK[(h >> 12) & 7u];
}
static inline float grain(grain_t *g, float x, float att)   /* a soft swell (never a bare click), then its ring */
{
    float hp;
    g->tgt *= g->dk;
    g->env += (g->tgt - g->env) * att;
    g->lo += g->f * g->bd;
    hp = x * g->env - g->lo - 0.45f * g->bd;
    g->bd += g->f * hp;
    return g->bd;
}
static void air_init(void)
{
    int i;
    for (i = 0; i < NRF; i++)
        RF[i] = 2.0f * fm_sinf(FM_PI * 1100.0f * fm_exp2f((float)i * (2.55f / (float)NRF)) / EN_SR);
    for (i = 0; i < 8; i++)
        RDK[i] = tau(0.003f + 0.0012f * (float)i);
}
static float rw_l, rw_l2, rw_l3, rw_r, rw_r2, rw_r3, st_p, dp_p;
static float tr_1, tr_2, po_1, wd_1, wd_2, ru_l1, ru_l2, ru_r1, ru_r2;
static float g_ph1, g_ph2, gust_ev, gust_go;
#ifdef EN_HOST
int en_dbg_rain;                                 /* (tests: 1 the wash alone, 2 the drops alone) */
#endif
static void render_air(uint32_t n)
{
    uint32_t j;
    float r = fm_clampf(rainf + 0.15f * en_shower, 0.0f, 1.1f), gr_ = gbus[B_RAIN] * amb_g, gw = gbus[B_WATER] * amb_g;
    float gg = gbus[B_GARDEN] * amb_g, tone = pf(P_TONE), breeze = pf(P_BREEZE);
    float wash = gr_ * 0.17f * fm_sqrtf(r) * (0.3f + 0.7f * r), leaf = gr_ * 0.075f * (0.5f + 0.5f * r);
    float stone = gr_ * 0.06f, drop = gr_ * 0.11f, trick = gw * 0.05f * (0.55f + 0.45f * wetf), pour = gw * 0.11f;
    float wind, rustle, gust, p0;
    uint32_t th_l = (uint32_t)((40.0f + 720.0f * r) * (65536.0f / EN_SR));
    uint32_t th_s = (uint32_t)((5.0f + 150.0f * r) * (65536.0f / EN_SR));
    uint32_t th_d = (uint32_t)((0.4f + 5.0f * r) * (65536.0f / EN_SR));
    uint32_t th_t = (uint32_t)((90.0f + 120.0f * wetf) * (65536.0f / EN_SR));
    float la = onepole(1800.0f + 1600.0f * tone), la2 = onepole(5000.0f + 3000.0f * tone), ha = onepole(220.0f);
    float att = onepole(400.0f), datt = onepole(150.0f);
    float t1 = onepole(3200.0f), t2 = onepole(800.0f);
    float pa = onepole(1700.0f), pdk = fm_expf(-(float)n / (0.28f * EN_SR));
    float wa = onepole(520.0f), wb = onepole(110.0f), ra = onepole(7000.0f), rb = onepole(2200.0f);
    float stl = 0.6f - 0.4f * st_p, str = 0.6f + 0.4f * st_p, dpl = 0.6f - 0.4f * dp_p, dpr = 0.6f + 0.4f * dp_p;
#ifdef EN_HOST
    if (en_dbg_rain == 1)
        leaf = stone = drop = 0.0f;
    else if (en_dbg_rain == 2)
        wash = 0.0f;
#endif
    amb_g += ((en_playing ? 1.0f : 0.0f) - amb_g) * fm_minf((float)n / (EN_SR * 3.0f), 1.0f);
    /* the wind: two slow swells and a gust now and then (more in a shower) */
    g_ph1 = wrap1(g_ph1 + (float)n * 0.021f / EN_SR);
    g_ph2 = wrap1(g_ph2 + (float)n * 0.0067f / EN_SR);
    if (en_playing && frand() < (float)n * (0.03f + 0.08f * en_shower) / EN_SR)
        gust_go = 0.25f + 0.35f * frand();
    gust_ev += (gust_go - gust_ev) * fm_minf((float)n / (EN_SR * 1.5f), 1.0f);
    gust_go *= fm_expf(-(float)n / (EN_SR * 2.5f));
    gust = breeze * (0.42f + 0.22f * sn(g_ph1) + 0.14f * sn(g_ph2) + gust_ev + 0.25f * en_shower);
    gust = fm_clampf(gust, 0.0f, 1.2f);
    en_gust = fm_minf(gust, 1.0f);
    wind = gg * 0.11f * gust;
    rustle = gg * 0.06f * gust * gust;
    p0 = pour_e;
    pour_e = pour_e > 1e-4f ? pour_e * pdk : 0.0f;
    if (gr_ > 1e-6f && en_playing && frand() < (float)n * (0.5f + 6.0f * r) / EN_SR)   /* plips on the pond */
        plip(700.0f + 700.0f * frand(), 1500.0f + 1000.0f * frand(), 0.02f + 0.02f * frand(),
             (0.003f + 0.006f * frand()) * (0.5f + 0.5f * r), frand() * 1.6f - 0.8f, B_RAIN);
    if (gw > 1e-6f && en_playing && frand() < (float)n * (2.5f + 30.0f * pour_e) / EN_SR)   /* the pipe's bubbles */
        plip(500.0f + 500.0f * frand(), 900.0f + 700.0f * frand(), 0.03f, 0.006f + 0.02f * pour_e, -0.45f, B_WATER);
    if (gr_ < 1e-6f && gw < 1e-6f && gg < 1e-6f)
        return;
    for (j = 0; j < n; j++) {
        uint32_t u = xs(&kk), u2 = xs(&kk2);
        float a = noise(&nA), b = noise(&nB), c = noise(&nC), y, yl, yr;
        /* the wash: band-passed noise, a little brighter on top, left and right apart */
        rw_l += (a - rw_l) * la;
        rw_l2 += (rw_l - rw_l2) * ha;
        rw_l3 += (a - rw_l3) * la2;
        rw_r += (b - rw_r) * la;
        rw_r2 += (rw_r - rw_r2) * ha;
        rw_r3 += (b - rw_r3) * la2;
        yl = ((rw_l - rw_l2) + 0.35f * (rw_l3 - rw_l)) * wash;
        yr = ((rw_r - rw_r2) + 0.35f * (rw_r3 - rw_r)) * wash;
        /* drops on the leaves: hundreds a second when it pours, most of them small */
        if ((u & 0xFFFFu) < th_l) {
            float s = fm_fabsf(c);
            grain_kick(&gL, 0.08f + 0.92f * s * s * s, u2, 3, 13);
        }
        if ((u >> 16) < th_l) {
            float s = fm_fabsf(b);
            grain_kick(&gR, 0.08f + 0.92f * s * s * s, u2 >> 8, 3, 13);
        }
        yl += grain(&gL, c, att) * leaf;
        yr += grain(&gR, a, att) * leaf;
        /* on the stones (lower) and heavier drops off a leaf (lower still, longer, now and then) */
        if ((u2 & 0xFFFFu) < th_s) {
            grain_kick(&gS, 0.3f + 0.7f * fm_fabsf(a), u, 0, 6);
            st_p = b;
            stl = 0.6f - 0.4f * st_p, str = 0.6f + 0.4f * st_p;
        }
        if ((u2 >> 16) < th_d) {
            grain_kick(&gD, 0.6f + 0.4f * fm_fabsf(b), u, 0, 4);
            gD.dk = tau(0.012f + 0.01f * fm_fabsf(c));
            dp_p = a;
            dpl = 0.6f - 0.4f * dp_p, dpr = 0.6f + 0.4f * dp_p;
        }
        y = grain(&gS, b, att) * stone;
        yl += y * stl;
        yr += y * str;
        y = grain(&gD, a, datt) * drop;
        yl += y * dpl;
        yr += y * dpr;
        /* the pipe's trickle and the pour, at the left */
        if (((u ^ u2) & 0xFFFFu) < th_t)
            grain_kick(&gT, 0.3f + 0.7f * fm_fabsf(a), u2 >> 3, 2, 8);
        tr_1 += (c - tr_1) * t1;
        tr_2 += (tr_1 - tr_2) * t2;
        po_1 += (b - po_1) * pa;
        y = grain(&gT, c, att) * trick * 1.6f + (tr_1 - tr_2) * trick * 0.25f + po_1 * pour * p0;
        yl += y * 0.85f;
        yr += y * 0.45f;
        /* the wind in the bamboo */
        wd_1 += (c - wd_1) * wa;
        wd_2 += (wd_1 - wd_2) * wb;
        y = (wd_1 - wd_2) * wind;
        ru_l1 += (a - ru_l1) * ra;
        ru_l2 += (ru_l1 - ru_l2) * rb;
        ru_r1 += (b - ru_r1) * ra;
        ru_r2 += (ru_r1 - ru_r2) * rb;
        yl += y + (ru_l1 - ru_l2) * rustle;
        yr += y + (ru_r1 - ru_r2) * rustle;
        bufl[j] += yl;
        bufr[j] += yr;
        rvin[j] += (yl + yr) * 0.12f;
    }
}

static void render_space(uint32_t n)
{
    uint32_t j;
    float room = pf(P_ROOM), tone = pf(P_TONE), damp = 0.45f - 0.3f * tone + 0.15f * (1.0f - room);
    float wet = 0.3f + 0.5f * room;
    int i;
    float t60 = 0.9f + 3.0f * room;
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
            pend[i].wait -= k;
            if (pend[i].wait > 0)
                continue;
            pend[i].used = 0;                    /* (free now: what it starts may take its slot) */
            switch (pend[i].type) {
            case Q_KOTO: koto(pend[i].cents, pend[i].a, pend[i].role); break;
            case Q_RIN: rin(pend[i].cents, pend[i].a, pend[i].role); break;
            case Q_FLUTE: flute_note(pend[i].cents, pend[i].b, pend[i].a, pend[i].role); break;
            case Q_BELL: bell_strike(pend[i].a); break;
            case Q_CLACK: clack(pend[i].a); break;
            case Q_END: en_section = SEC_GAP; break;
            }
        }
}

void en_render(int32_t *out, uint32_t n, uint32_t gain_q12)
{
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 2.0f * fm_db2lin((float)tb(style_i)->trim);
    static uint32_t pub;
    drain();
    gbus[B_RAIN] = en_mix_gain(par[P_MRAIN]);
    gbus[B_WATER] = en_mix_gain(par[P_MWATER]);
    gbus[B_BELLS] = en_mix_gain(par[P_MBELLS]);
    gbus[B_GARDEN] = en_mix_gain(par[P_MGARDEN]);
    while (n) {
        uint32_t k = n > BLK ? BLK : n, j;
        if (en_playing) {
            sec_left -= (int32_t)k;
            while (sec_left <= 0) {
                sec_left += (int32_t)EN_SR;
                world_second();
            }
            drips((int32_t)k);
            spout((int32_t)k);
        }
        pending((int32_t)k);
        clock_ms(k);
        for (j = 0; j < k; j++)
            bufl[j] = bufr[j] = rvin[j] = 0.0f;
        en_bell *= 0.995f;
        render_strikes(k);
        render_plips(k);
        render_flute(k);
        render_bird(k);
        render_frogs(k);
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
            W.fill = (uint16_t)(fm_clampf(fillf, 0.0f, 1.0f) * 1000.0f);
            world_publish();
        }
        out += 2 * k;
        n -= k;
    }
}
