/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * RAINFOREST CANOPY: ashtonwallen, 2026 */
/* The place (canopy.h). One compilation unit, -O2. The command queue and the render's shape are AMB-1's (by way of
 * FELT PIANO, CAVE and GLASS HARP). */
#include "canopy.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Showers", 0, 100, 50}, {"Chorus", 0, 100, 50}, {"Leaves", 0, 100, 50}, {"Pulse", 0, 100, 50},
    {"Room", 0, 100, 55},    {"Tone", 0, 100, 50},   {"Width", 0, 100, 70},  {"Pad", 0, 100, 50},
    {"Drift", 0, 100, 50},   {"Calls", 0, 100, 50},  {"Touch", 0, 100, 70},
    {"Rain", 0, 100, EN_MIX0}, {"Frogs", 0, 100, EN_MIX0}, {"Drips", 0, 100, EN_MIX0}, {"Forest", 0, 100, EN_MIX0},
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
    } else if (i == P_CALLS && v == 0) {
        put_s(buf, "None");
    } else if ((i == P_TOUCH || i == P_PAD) && v == 0) {
        put_s(buf, "Off");
    } else if (i >= P_MRAIN && i <= P_MFOREST) {  /* the mix: in dB */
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
/* Sets: cents above the tonic, five an octave, none a semitone apart. The pad's chord paths: four chords of four
 * tones, cents above the tonic (the bass first), every tone in the set (tests/host/canopy_test.c checks), voiced by
 * hand with common tones held. The frogs' choruses and their rhythms are below. */
#define S_MAJ {0, 200, 400, 700, 900}
#define S_MIN {0, 300, 500, 700, 1000}
#define S_SUS {0, 200, 500, 700, 1000}
#define S_SLEN {0, 240, 480, 720, 960}
#define S_JMAJ {0, 204, 386, 702, 884}
static const int16_t PATHS[7][4][4] = {
    /* 0 major: I6/9, V6/9 (no 3rd), vi7, II sus */
    {{0, 700, 1600, 2100}, {-500, 200, 900, 1600}, {-300, 700, 1200, 1600}, {200, 900, 1200, 1600}},
    /* 1 major: Iadd9, II sus, vi7, Vsus2 */
    {{0, 700, 1400, 1600}, {200, 900, 1200, 1600}, {-300, 700, 1200, 1600}, {-500, 200, 900, 1400}},
    /* 2 minor: i7, bIIIadd9, bVIIsus2, IV sus */
    {{0, 700, 1000, 1500}, {300, 1000, 1700, 1900}, {-200, 500, 1200, 1900}, {500, 1200, 1500, 1900}},
    /* 3 minor: i7, IV sus, bVII sus2, bIII */
    {{0, 700, 1000, 1500}, {500, 1200, 1500, 1900}, {-200, 500, 1200, 1700}, {300, 1000, 1500, 1900}},
    /* 4 suspended: I9sus, bVIIadd9, v7, IV6/9 */
    {{0, 700, 1000, 1400}, {-200, 500, 1200, 1400}, {-500, 500, 1000, 1400}, {500, 1200, 1400, 1900}},
    /* 5 slendro */
    {{0, 720, 1440, 1680}, {-480, 240, 960, 1440}, {240, 960, 1200, 1680}, {-240, 480, 1200, 1440}},
    /* 6 just major: as 0, in just intonation */
    {{0, 702, 1586, 2084}, {-498, 204, 884, 1586}, {-316, 702, 1200, 1586}, {204, 884, 1200, 1586}},
};

/* the frogs: a call (its kind, its degree over the chorus's base, a second for co-KEE), a rhythm (PAT), a level
 * (%), a place (-100 left .. 100 right), how wet it must be to call (%) */
enum { CT_PEEP, CT_COQUI, CT_TRILL, CT_TOK, CT_CHUCK };
typedef struct {
    uint8_t type;
    int8_t deg, deg2;
    uint8_t pat, lvl;
    int8_t pan;
    uint8_t thr;
} frog_t;
/* rhythms on the pulse: steps, onsets (bit a step) */
static const struct {
    uint8_t len;
    uint16_t m;
} PAT[16] = {
    {8, 0x49},  /* 0  x..x..x.      */
    {8, 0x22},  /* 1  .x...x..      */
    {8, 0x55},  /* 2  x.x.x.x.      */
    {8, 0xAA},  /* 3  .x.x.x.x      */
    {12, 0x529}, /* 4 x..x.x..x.x.  */
    {7, 0x09},  /* 5  x..x...       */
    {5, 0x01},  /* 6  x....         */
    {9, 0x45},  /* 7  x.x...x..     */
    {16, 0x441}, /* 8 x.....x...x.....  */
    {6, 0x24},  /* 9  ..x..x        */
    {4, 0x01},  /* 10 x...          */
    {3, 0x02},  /* 11 .x.           */
    {10, 0x11}, /* 12 x...x.....    */
    {11, 0x05}, /* 13 x.x........   */
    {8, 0x11},  /* 14 x...x...      */
    {6, 0x09},  /* 15 x..x..        */
};
static const frog_t CHORUS[6][EN_NFROG] = {
    {   /* 0: co-KEEs and peeps */
        {CT_COQUI, 2, 4, 0, 90, -40, 5}, {CT_PEEP, 6, 0, 1, 70, 50, 20}, {CT_TOK, -2, 0, 5, 85, 10, 30},
        {CT_PEEP, 8, 0, 9, 55, -70, 45}, {CT_TRILL, 3, 0, 8, 45, 70, 60}, {CT_COQUI, 1, 3, 7, 65, -15, 75}},
    {   /* 1: bright toks interlocking */
        {CT_TOK, 0, 0, 2, 85, -30, 5}, {CT_TOK, 2, 0, 3, 80, 30, 15}, {CT_PEEP, 5, 0, 4, 60, -60, 30},
        {CT_TOK, -3, 0, 14, 80, 0, 40}, {CT_PEEP, 7, 0, 13, 50, 65, 55}, {CT_TRILL, 4, 0, 12, 40, -10, 70}},
    {   /* 2: sparse, long rhythms */
        {CT_PEEP, 3, 0, 12, 75, -40, 5}, {CT_COQUI, 0, 2, 13, 70, 40, 25}, {CT_TOK, -2, 0, 8, 75, 0, 40},
        {CT_PEEP, 6, 0, 6, 50, 70, 55}, {CT_TRILL, 1, 0, 4, 40, -70, 70}, {CT_TOK, 4, 0, 5, 55, 20, 85}},
    {   /* 3: trills over toks */
        {CT_TRILL, 2, 0, 12, 60, -50, 5}, {CT_TOK, 0, 0, 0, 80, 20, 15}, {CT_TRILL, 4, 0, 13, 50, 60, 30},
        {CT_TOK, 3, 0, 1, 70, -20, 40}, {CT_PEEP, 6, 0, 5, 55, 0, 55}, {CT_TOK, -2, 0, 6, 70, 40, 70}},
    {   /* 4: a gamelan of toks */
        {CT_TOK, 0, 0, 2, 80, -35, 5}, {CT_TOK, 1, 0, 3, 80, 35, 10}, {CT_TOK, 3, 0, 4, 65, -10, 25},
        {CT_TOK, -5, 0, 14, 85, 5, 35}, {CT_PEEP, 5, 0, 5, 50, 60, 50}, {CT_TRILL, 2, 0, 8, 40, -60, 65}},
    {   /* 5: low chucks under peeps */
        {CT_CHUCK, -6, 0, 6, 80, -30, 5}, {CT_PEEP, 4, 0, 0, 60, 40, 15}, {CT_CHUCK, -4, 0, 12, 70, 40, 30},
        {CT_TOK, 0, 0, 15, 70, -10, 40}, {CT_COQUI, 2, 4, 7, 55, -60, 55}, {CT_PEEP, 6, 0, 9, 45, 70, 70}},
};

typedef struct {
    const char *name;
    int8_t v[P_NSTYLE];
    uint8_t tonic;                               /* degree 0 (MIDI): the pad's register */
    int16_t cents[EN_NSET];
    uint8_t path, tod, climate, cycle;           /* the pad's path; time of day; how rainy (%); a weather cycle (min) */
    uint8_t pulse, chorus, mar, river;           /* the frogs' pulse (ms); their chorus; the drips' wood; the river (%) */
    int8_t trim;                                 /* the level, tenths of a dB */
    const char *scale;
} table_t;

static const table_t TABLES[EN_NSTYLES] = {
    /*                 Sho Cho Lea Pul Roo Ton Wid Pad Dri Cal */
    {"Bromeliad",     {50, 50, 50, 50, 55, 50, 70, 50, 50, 50}, 41, S_MAJ, 0, TOD_AFTERNOON, 55, 36, 180, 0, 0, 30, 0,
     "major pentatonic"},
    {"Kapok Crown",   {45, 50, 55, 55, 50, 62, 75, 40, 50, 55}, 50, S_MAJ, 1, TOD_MIDDAY, 40, 30, 150, 1, 1, 15, 0,
     "major pentatonic"},
    {"Epiphyte",      {50, 45, 50, 45, 60, 55, 70, 50, 50, 70}, 43, S_JMAJ, 6, TOD_MORNING, 45, 40, 200, 2, 1, 25, 0,
     "just pentatonic"},
    {"Liana",         {55, 55, 50, 50, 60, 45, 70, 55, 50, 50}, 45, S_MIN, 2, TOD_EVENING, 60, 40, 170, 3, 0, 70, 0,
     "minor pentatonic"},
    {"Blackwater",    {55, 60, 50, 50, 65, 45, 70, 50, 50, 45}, 48, S_SLEN, 5, TOD_NIGHT, 65, 44, 160, 4, 2, 50, 0,
     "slendro"},
    {"Buttress Root", {70, 50, 45, 45, 50, 40, 65, 55, 50, 45}, 50, S_SUS, 4, TOD_AFTERNOON, 80, 34, 210, 5, 0, 40, 0,
     "suspended pentatonic"},
    {"Morpho Blue",   {40, 45, 60, 50, 55, 65, 75, 45, 50, 65}, 52, S_MAJ, 0, TOD_MORNING, 35, 34, 170, 0, 1, 20, 0,
     "major pentatonic"},
    {"Tapir Wallow",  {65, 55, 50, 45, 55, 40, 65, 60, 50, 50}, 47, S_MIN, 3, TOD_EVENING, 75, 38, 190, 5, 2, 60, 0,
     "minor pentatonic"},
    {"Strangler Fig", {50, 40, 40, 35, 70, 40, 70, 55, 50, 40}, 40, S_MIN, 2, TOD_NIGHT, 50, 48, 230, 2, 1, 35, 0,
     "minor pentatonic"},
    {"Heliconia",     {45, 55, 55, 60, 45, 60, 70, 40, 55, 55}, 51, S_MAJ, 1, TOD_MIDDAY, 45, 28, 140, 1, 2, 20, 0,
     "major pentatonic"},
    {"Caiman Bank",   {50, 50, 45, 45, 65, 45, 70, 55, 50, 50}, 43, S_MIN, 3, TOD_PREDAWN, 50, 42, 200, 3, 0, 80, 0,
     "minor pentatonic"},
    {"Sloth Hour",    {60, 45, 45, 30, 60, 45, 65, 60, 40, 40}, 48, S_SUS, 4, TOD_AFTERNOON, 70, 60, 240, 2, 0, 30, 0,
     "suspended pentatonic"},
    {"Cacao Shade",   {55, 50, 55, 50, 55, 55, 70, 50, 50, 60}, 46, S_SLEN, 5, TOD_MORNING, 60, 36, 175, 4, 1, 25, 0,
     "slendro"},
};
static const table_t *tb(int i) { return &TABLES[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return tb(i)->name; }
const char *en_style_scale(int i) { return tb(i)->scale; }
int en_style_tonic(int i) { return tb(i)->tonic; }
int en_style_tod(int i) { return tb(i)->tod; }
const char *en_tod_name(int t)
{
    static const char *const N[6] = {"morning", "midday", "afternoon", "evening", "night", "before sunrise"};
    return N[(unsigned)t % 6u];
}
const char *en_phase_name(int p)
{
    static const char *const N[4] = {"steaming", "first drops", "downpour", "easing"};
    return N[(unsigned)p % 4u];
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
    return t->tonic * 100 + 1200 * (deg / EN_NSET) + t->cents[deg % EN_NSET];
}
int en_cents_pc(int cents) { return ((cents + 50) / 100) % 12; }
int en_chord_tones(int style, int chord, int16_t *c)
{
    const table_t *t = tb(style);
    int k;
    for (k = 0; k < 4; k++)
        c[k] = (int16_t)(t->tonic * 100 + PATHS[t->path][chord & 3][k]);
    return 4;
}
/* the first degree at or above these cents */
static int deg_at(int style, int cents)
{
    int d;
    for (d = 0; d < 60 && en_deg_cents(style, d) < cents; d++)
        ;
    return d;
}
/* is this degree a tone of the chord (any octave)? */
static int deg_in_chord(int style, int chord, int deg)
{
    int16_t c[4];
    int k, x = en_deg_cents(style, deg);
    en_chord_tones(style, chord, c);
    for (k = 0; k < 4; k++) {
        int d = ((x - c[k]) % 1200 + 1200) % 1200;
        if (d < 20 || d > 1180)
            return 1;
    }
    return 0;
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
volatile uint8_t en_playing, en_style_i, en_phase, en_frogs_on, en_chord_pc, en_chord_q, en_voices;
volatile float en_rain, en_wet, en_sheet, en_howl, en_bird, en_cicada, en_vu_l, en_vu_r;
volatile float en_frog_glow[EN_NFROG];
volatile int8_t en_frog_pc[EN_NFROG];
volatile uint32_t en_now_ms, en_last_note_ms, en_notes_played, en_calls, en_drops;
volatile en_logn_t EN_LOG[EN_NLOG];
volatile uint32_t en_log_w;
#ifdef EN_HOST
void (*en_dbg_note)(uint32_t ms, int cents, float vel, int role, int idx);
void (*en_dbg_chord)(uint32_t ms, const int16_t *tones, int n);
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
static uint32_t rng = 0x9E3779B9u, nr1 = 0x2545F491u, nr2 = 0x1B873593u;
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
static float exp_wait(float rate) { return -fm_logf(frand() * 0.9999f + 0.0001f) / rate; }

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
static inline float svf_f(float fc) { return 2.0f * fm_sinf(FM_PI * fm_minf(fc, 9000.0f) / EN_SR); }

#define BLK 64
#define BLK_DT ((float)BLK / EN_SR)
static float bufl[BLK], bufr[BLK], rvin[BLK], nzl[BLK], nzr[BLK];
static float g_rain, g_frog, g_drip, g_forest;   /* the mix, as gains */
static float amb_g;                              /* the place's sounds: up while playing, fading out at rest */

static float pan_l(float p) { return 0.78f * (1.0f - 0.7f * p); }
static float pan_r(float p) { return 0.78f * (1.0f + 0.7f * p); }
static float width(void) { return 0.2f + 0.8f * pf(P_WIDTH); }

/* the weather now (world_second sets them) */
static float rainf, wave = 1.0f, wave_t = 1.0f, wave_left, sheet, sheet_t;
static float rnow;                               /* the rain falling now: rainf x its wave */

/* ------------------------------------------------------- the drips: wood --- */
/* a struck leaf: three modes ringing down (two-pole resonators), a soft mallet of noise. Woods: a marimba's bar, a
 * vibraphone-like glassy one, a short bamboo */
#define NDV 10
#define NM 3
typedef struct {
    float y1[NM], y2[NM], c[NM], r2[NM];
    float lvl, rb, nz, nzk, nzlp, nza, gl, gr;
    uint8_t on, nm;
} dv_t;
static dv_t dv[NDV];
static const float MAR_RATIO[3][NM] = {{1.0f, 3.98f, 9.1f}, {1.0f, 2.76f, 5.4f}, {1.0f, 2.92f, 4.95f}};
static const float MAR_AMP[3][NM] = {{1.0f, 0.2f, 0.05f}, {1.0f, 0.16f, 0.06f}, {1.0f, 0.26f, 0.08f}};
static const float MAR_DEC[3][NM] = {{1.0f, 0.3f, 0.14f}, {1.0f, 0.5f, 0.3f}, {1.0f, 0.25f, 0.12f}};
static const float MAR_T60[3] = {1.2f, 2.1f, 0.75f};

static dv_t *dv_get(void)
{
    int i;
    dv_t *v = &dv[0];
    float lo = 1e9f;
    for (i = 0; i < NDV; i++)
        if (!dv[i].on)
            return &dv[i];
    for (i = 0; i < NDV; i++)
        if (dv[i].lvl < lo) {
            lo = dv[i].lvl;
            v = &dv[i];
        }
    return v;
}

static void strike(int cents, float vel, float pan, int leaf, int role)
{
    const table_t *t = tb(style_i);
    dv_t *v = dv_get();
    float f = ctof((float)cents), tone = pf(P_TONE), a, t60, bright;
    int m, mar = t->mar;
    volatile en_logn_t *l;
    vel = fm_clampf(vel, 0.02f, 1.0f);
    a = 0.17f * fm_powf(vel, 1.3f) * (cents > 7600 ? fm_exp2f((7600.0f - (float)cents) / 2000.0f) : 1.0f);
    bright = (0.35f + 1.1f * tone) * (0.6f + 0.6f * vel);
    t60 = MAR_T60[mar] * fm_clampf(fm_exp2f((7200.0f - (float)cents) / 2400.0f), 0.55f, 1.6f);
    v->nm = 0;
    for (m = 0; m < NM; m++) {
        float fn = f * MAR_RATIO[mar][m], amp = a * MAR_AMP[mar][m] * (m ? bright : 1.0f), tt = t60 * MAR_DEC[mar][m];
        float r, w, s;
        if (fn > 12000.0f)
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
    v->nz = a * (0.05f + 0.12f * tone) * vel;    /* the mallet: soft */
    v->nzk = tau(0.003f);
    v->nza = onepole(900.0f + 1600.0f * tone);
    v->nzlp = 0.0f;
    pan *= width();
    v->gl = pan_l(pan);
    v->gr = pan_r(pan);
    v->on = 1;
    en_notes_played++;
    en_last_note_ms = en_now_ms;
    DBG_NOTE(cents, vel, role, leaf);
    (void)role;
    l = &EN_LOG[en_log_w % EN_NLOG];
    l->on = en_now_ms ? en_now_ms : 1u;
    l->leaf = (uint8_t)(leaf < 0 ? 255 : leaf);
    l->vel = (uint8_t)fm_clampf(vel * 127.0f, 1.0f, 127.0f);
    l->pc = (int8_t)en_cents_pc(cents);
    BARRIER();
    en_log_w = en_log_w + 1u;
}

/* ---- the leaves: each its note and its period. Fast ones high, slow ones low, like drops off small and big leaves */
static const uint16_t LEAF_P[EN_NLEAF] = {3900, 4900, 6300, 7300, 9000, 10400, 12400, 15100};
static const int8_t LEAF_PAN[EN_NLEAF] = {-30, 55, -70, 20, 75, -45, 5, -10};
static int32_t leaf_left[EN_NLEAF];
static uint8_t leaf_was;
static void leaves_tune(int style, en_world_t *w)
{
    int lo = deg_at(style, 6200), hi = deg_at(style, 8700) - 1, i, k;
    uint32_t used = 0;
    for (i = 0; i < EN_NLEAF; i++) {
        int t = hi - (i * (hi - lo) + 3) / 7, best = -1, bs = -1;
        for (k = t - 1; k <= t + 1; k++) {
            int s;
            if (k < lo || k > hi || (used >> (k - lo) & 1u))
                continue;
            s = (deg_in_chord(style, w->chord, k) ? 3 : 1) + wrand(w, 3);
            if (s > bs) {
                bs = s;
                best = k;
            }
        }
        for (k = lo; best < 0 && k <= hi; k++)
            if (!(used >> (k - lo) & 1u))
                best = k;
        if (best < 0)
            best = t;
        used |= 1u << (best - lo);
        w->leaf[i] = (uint8_t)best;
    }
}
static float leaves_f(void) { return fm_exp2f((0.5f - pf(P_LEAVES)) * 2.0f); }   /* x2 .. x0.5 the periods */
static float leaf_thr(int i) { return (0.18f + 0.085f * (float)i) * (1.45f - 0.9f * pf(P_LEAVES)); }
static float leaf_period(int i)                  /* samples */
{
    return (float)LEAF_P[i] * 44.1f * (1.0f + 2.5f * (1.0f - en_wet)) * leaves_f();
}
static void leaves(int32_t k)
{
    int i;
    uint8_t on = 0;
    for (i = 0; i < EN_NLEAF; i++) {
        if (en_wet < leaf_thr(i))
            continue;
        on |= (uint8_t)(1u << i);
        if (!(leaf_was >> i & 1u))
            leaf_left[i] = (int32_t)(leaf_period(i) * (0.2f + 0.8f * frand()));
        leaf_left[i] -= k;
        if (leaf_left[i] <= 0) {
            float v = (0.4f + 0.35f * frand()) * (0.6f + 0.4f * en_wet) * (1.0f - 0.55f * fm_minf(rnow, 1.0f));
            strike(en_deg_cents(style_i, W.leaf[i]), v, (float)LEAF_PAN[i] * 0.01f, i, R_DRIP);
            leaf_left[i] += (int32_t)(leaf_period(i) * (0.95f + 0.1f * frand()));
            if (leaf_left[i] < 4000)
                leaf_left[i] = 4000;
        }
    }
    leaf_was = on;
}

/* ---- things to come: water running down a stack of leaves (a run of drips) */
#define NPEND 12
static struct {
    int32_t wait;
    float v, pan;
    int16_t cents;
    int8_t leaf;
    uint8_t used;
} pend[NPEND];
static void later(float sec, int cents, float v, float pan, int leaf)
{
    int i;
    for (i = 0; i < NPEND; i++)
        if (!pend[i].used) {
            pend[i].used = 1;
            pend[i].wait = (int32_t)(sec * EN_SR);
            pend[i].cents = (int16_t)cents;
            pend[i].v = v;
            pend[i].pan = pan;
            pend[i].leaf = (int8_t)leaf;
            return;
        }
}
static void pending(int32_t k)
{
    int i;
    for (i = 0; i < NPEND; i++)
        if (pend[i].used && (pend[i].wait -= k) <= 0) {
            pend[i].used = 0;
            strike(pend[i].cents, pend[i].v, pend[i].pan, pend[i].leaf, R_RUN);
        }
}
static float run_left = 30.0f;                   /* seconds to the next run */
static void drip_run(void)
{
    int lo = deg_at(style_i, 6600), hi = deg_at(style_i, 8800) - 1, d, n = 3 + irand(3), i, best, j;
    float t = 0.0f, v = 0.62f, pan = frand() * 1.2f - 0.6f;
    d = hi - irand(3);
    for (i = 0; i < 3 && !deg_in_chord(style_i, W.chord, d); i++)   /* from a chord tone */
        d--;
    DBG_EVENT(EV_NONE, "water runs down the leaves");
    for (i = 0; i < n && d >= lo; i++) {
        best = 0;                                /* (the leaf nearest in pitch shows it) */
        for (j = 1; j < EN_NLEAF; j++)
            if ((W.leaf[j] > d ? W.leaf[j] - d : d - W.leaf[j]) < (W.leaf[best] > d ? W.leaf[best] - d : d - W.leaf[best]))
                best = j;
        later(t, en_deg_cents(style_i, d), v, pan, best);
        t += 0.15f + 0.05f * frand() + 0.025f * (float)i;
        v *= 0.86f;
        pan += 0.15f;
        d -= 1 + (frand() < 0.25f);
    }
}

/* ------------------------------------------------------------- the pad --- */
/* a warm low pad: each tone two sines a hair apart and a little octave, breathing slowly. A new chord: tones held in
 * common ring on, the others fade over seconds while the new ones swell in */
#define NPAD 8
typedef struct {
    float ph1, ph2, ph3, inc1, inc2, amp, tgt, lfo, lfok, gl, gr, lv;
    int16_t cents;
    uint8_t on;
} pad_t;
static pad_t pad[NPAD];
static float chord_left = 2.0f;                  /* seconds to the next chord */
static void chord_show(void)
{
    int16_t c[4];
    int k, q = 2;
    en_chord_tones(style_i, W.chord, c);
    en_chord_pc = (uint8_t)en_cents_pc(c[0]);
    for (k = 1; k < 4; k++) {
        int iv = ((c[k] - c[0]) % 1200 + 1200) % 1200;
        if (iv >= 370 && iv <= 410)
            q = 0;
        else if (iv >= 260 && iv <= 330 && q != 0)
            q = 1;
    }
    en_chord_q = (uint8_t)q;
}
static void pad_chord(void)
{
    int16_t c[4];
    int k, i, used[4] = {0, 0, 0, 0};
    en_chord_tones(style_i, W.chord, c);
    chord_show();
#ifdef EN_HOST
    if (en_dbg_chord)
        en_dbg_chord(en_now_ms, c, 4);
#endif
    for (i = 0; i < NPAD; i++) {                 /* held in common, or let go */
        int keep = 0;
        if (!pad[i].on || pad[i].tgt <= 0.0f)
            continue;
        for (k = 0; k < 4; k++)
            if (!used[k] && pad[i].cents == c[k]) {
                used[k] = 1;
                keep = 1;
                pad[i].lv = k == 0 ? 1.0f : k == 3 ? 0.42f : 0.6f;
                pad[i].tgt = pad[i].lv;
            }
        if (!keep)
            pad[i].tgt = 0.0f;
    }
    for (k = 0; k < 4; k++) {                    /* the new ones */
        pad_t *v = 0;
        float f, p;
        if (used[k])
            continue;
        for (i = 0; i < NPAD && !v; i++)
            if (!pad[i].on)
                v = &pad[i];
        for (i = 0; i < NPAD && !v; i++)
            if (pad[i].tgt <= 0.0f && pad[i].amp < 0.05f)
                v = &pad[i];
        if (!v)
            continue;
        f = ctof((float)c[k]);
        v->cents = c[k];
        v->inc1 = f / EN_SR;
        v->inc2 = f * 1.0023f / EN_SR;
        v->ph1 = frand();
        v->ph2 = frand();
        v->ph3 = 0.0f;
        v->amp = 0.0f;
        v->lv = k == 0 ? 1.0f : k == 3 ? 0.42f : 0.6f;
        v->tgt = v->lv;
        v->lfo = frand();
        v->lfok = (0.05f + 0.07f * frand()) * BLK_DT;
        p = (k == 0 ? 0.0f : (k & 1 ? -0.45f : 0.45f)) * width();
        v->gl = pan_l(p);
        v->gr = pan_r(p);
        v->on = 1;
        en_notes_played++;
        DBG_NOTE(c[k], v->lv, R_PAD, k);
    }
}
static void pad_next(void)                       /* along the path, now and then home or holding */
{
    float u = frand();
    int i, any = 0;
    for (i = 0; i < NPAD; i++)
        any |= pad[i].on && pad[i].tgt > 0.0f;
    if (!any)                                    /* (from silence: the chord the world is on) */
        ;
    else if (u < 0.12f)
        W.chord = 0;
    else if (u > 0.9f)
        ;                                        /* (held a while longer) */
    else
        W.chord = (uint8_t)((W.chord + 1) & 3);
    pad_chord();
}

/* ------------------------------------------------------------ the frogs --- */
typedef struct {
    float ph, inc, inct, inc2, env0, am_ph, am_inc, am_d, h2, h3, lvl, gl, gr, tk;
    int32_t t, dur, att, rel, seg2, delay;
    uint8_t type, on;
} fv_t;
static fv_t fv[EN_NFROG];
static struct {
    int8_t deg;                                  /* its note now: a degree */
    uint8_t present, calling, bout, rest;        /* about; in a bout; cycles left in the bout, at rest */
    float g;                                     /* its level: fades in as it joins */
    int16_t off;                                 /* its own timing, samples */
} fr[EN_NFROG];
static int32_t step_left;
static uint32_t step_n;
static int fbase;                                /* the chorus's base degree */
static int16_t pat_gap[16];                      /* each rhythm's shortest gap, steps */

static float step_len(void)                      /* samples a step */
{
    return (float)tb(style_i)->pulse * 44.1f * fm_exp2f((0.5f - pf(P_PULSE)) * 0.9f);
}
static int frog_deg0(int i) { return fbase + CHORUS[tb(style_i)->chorus][i].deg; }

static void call(int i)
{
    const frog_t *s = &CHORUS[tb(style_i)->chorus][i];
    fv_t *v = &fv[i];
    float f = ctof((float)en_deg_cents(style_i, fr[i].deg)), sl = step_len(), maxd, tone = pf(P_TONE), p;
    int gapst = pat_gap[s->pat];
    v->type = s->type;
    v->t = 0;
    v->seg2 = 0;
    v->am_d = 0.0f;
    v->h3 = 0.0f;
    maxd = (float)gapst * sl * 0.8f;
    switch (s->type) {
    case CT_PEEP:
        v->dur = (int32_t)(0.09f * EN_SR), v->att = (int32_t)(0.006f * EN_SR), v->rel = (int32_t)(0.04f * EN_SR);
        v->inc = f * 0.965f / EN_SR, v->inct = f / EN_SR, v->tk = 1.0f - tau(0.02f);
        v->h2 = 0.06f + 0.1f * tone;
        break;
    case CT_COQUI: {
        float f2 = ctof((float)en_deg_cents(style_i, fr[i].deg + s->deg2 - s->deg));
        v->dur = (int32_t)(0.2f * EN_SR), v->att = (int32_t)(0.005f * EN_SR), v->rel = (int32_t)(0.05f * EN_SR);
        v->seg2 = (int32_t)(0.075f * EN_SR);
        v->inc = v->inct = f / EN_SR, v->inc2 = f2 / EN_SR, v->tk = 1.0f - tau(0.012f);
        v->h2 = 0.05f + 0.08f * tone;
        break;
    }
    case CT_TRILL:
        v->dur = (int32_t)(0.32f * EN_SR), v->att = (int32_t)(0.03f * EN_SR), v->rel = (int32_t)(0.06f * EN_SR);
        v->inc = v->inct = f / EN_SR, v->tk = 0.0f;
        v->am_d = 0.85f, v->am_inc = (24.0f + 6.0f * frand()) / EN_SR, v->am_ph = 0.75f;
        v->h2 = 0.04f + 0.06f * tone;
        break;
    case CT_TOK:
        v->dur = (int32_t)(0.11f * EN_SR), v->att = (int32_t)(0.0015f * EN_SR), v->rel = 0;
        v->inc = f * 1.02f / EN_SR, v->inct = f / EN_SR, v->tk = 1.0f - tau(0.01f);
        v->h2 = 0.0f, v->h3 = 0.12f + 0.18f * tone;
        break;
    default:                                     /* CT_CHUCK: a low pulsed call */
        v->dur = (int32_t)(0.16f * EN_SR), v->att = (int32_t)(0.008f * EN_SR), v->rel = (int32_t)(0.05f * EN_SR);
        v->inc = v->inct = f / EN_SR, v->tk = 0.0f;
        v->am_d = 0.7f, v->am_inc = 38.0f / EN_SR, v->am_ph = 0.75f;
        v->h2 = 0.3f, v->h3 = 0.08f + 0.1f * tone;
        break;
    }
    if ((float)v->dur > maxd) {                  /* (never longer than its rhythm allows) */
        float r = maxd / (float)v->dur;
        v->dur = (int32_t)maxd, v->att = (int32_t)((float)v->att * r), v->rel = (int32_t)((float)v->rel * r);
        v->seg2 = (int32_t)((float)v->seg2 * r);
    }
    if (v->rel > v->dur - v->att)
        v->rel = v->dur - v->att;
    v->lvl = 0.06f * (float)s->lvl * 0.01f * fr[i].g * (0.88f + 0.24f * frand()) *
             (f > 1400.0f ? 1400.0f / f : 1.0f);
    p = (float)s->pan * 0.01f * width();
    v->gl = pan_l(p);
    v->gr = pan_r(p);
    v->ph = 0.0f;
    v->env0 = 0.0f;
    v->on = 1;
    en_frog_pc[i] = (int8_t)en_cents_pc(en_deg_cents(style_i, fr[i].deg));
    en_calls++;
    DBG_NOTE(en_deg_cents(style_i, fr[i].deg), fr[i].g, R_FROG, i);
}

static float tod_frogs(void)                     /* the frogs' hour: night calls more */
{
    static const float B[6] = {0.0f, -0.12f, 0.0f, 0.18f, 0.28f, 0.14f};
    return B[tb(style_i)->tod];
}
static void frogs_presence(void)                 /* each second: who is about */
{
    int i;
    float drive = en_wet + tod_frogs(), cf = 1.6f - 1.2f * pf(P_CHORUS);
    uint8_t m = 0;
    for (i = 0; i < EN_NFROG; i++) {
        const frog_t *s = &CHORUS[tb(style_i)->chorus][i];
        fr[i].present = drive * 100.0f >= (float)s->thr * cf + 4.0f && en_playing;
        if (fr[i].present || fr[i].calling)
            m |= (uint8_t)(1u << i);
    }
    en_frogs_on = m;
}
static void frog_bout(int i)                     /* a new bout: how long; now and then a neighbouring note */
{
    int d0 = frog_deg0(i), d = fr[i].deg;
    fr[i].calling = 1;
    fr[i].bout = (uint8_t)(3 + irand(8));
    if (frand() < 0.3f) {                        /* towards a tone of the pad's chord, near its own */
        int c[3] = {d0 - 1, d0, d0 + 1}, k = irand(3), j;
        for (j = 0; j < 3; j++, k = (k + 1) % 3)
            if (deg_in_chord(style_i, W.chord, c[k]))
                break;
        d = c[k];
    }
    fr[i].deg = (int8_t)d;
}
static void frogs_step(void)
{
    int i, ch = tb(style_i)->chorus;
    step_n++;
    for (i = 0; i < EN_NFROG; i++) {
        const frog_t *s = &CHORUS[ch][i];
        uint32_t pos = step_n % PAT[s->pat].len;
        if (pos == 0) {                          /* a cycle ends: the bout goes on, ends, or begins */
            if (fr[i].calling) {
                if (!fr[i].bout || !--fr[i].bout || !fr[i].present) {
                    fr[i].calling = 0;
                    fr[i].rest = (uint8_t)(1 + irand(fr[i].present ? 5 : 1));
                }
            } else if (fr[i].rest) {
                fr[i].rest--;
            } else if (fr[i].present) {
                frog_bout(i);
            }
        }
        if (fr[i].present)
            fr[i].g = fm_minf(fr[i].g + 0.08f, 1.0f);
        if (fr[i].calling && (PAT[s->pat].m >> pos & 1u) && fr[i].g > 0.02f)
            fv[i].delay = (int32_t)(0.012f * EN_SR) + fr[i].off + irand(130);
    }
}
static void frogs(int32_t k)
{
    int i;
    for (i = 0; i < EN_NFROG; i++)
        if (fv[i].delay > 0 && (fv[i].delay -= k) <= 0) {
            fv[i].delay = 0;
            call(i);
        }
    step_left -= k;
    while (step_left <= 0) {
        step_left += (int32_t)step_len();
        frogs_step();
    }
}
static float env_at(const fv_t *v, int32_t t)
{
    float e;
    if (t >= v->dur)
        return 0.0f;
    if (t < v->att)
        return (float)t / (float)v->att;
    if (v->type == CT_TOK)
        return fm_expf(-(float)(t - v->att) * (1.0f / (0.022f * EN_SR)));
    e = t > v->dur - v->rel ? (float)(v->dur - t) / (float)v->rel : 1.0f;
    if (v->seg2 && t > v->seg2 - (int32_t)(0.018f * EN_SR) && t < v->seg2 + (int32_t)(0.006f * EN_SR))
        e *= 0.25f;                              /* co- KEE: the breath between */
    return e;
}

/* ------------------------------------------------------------ the forest --- */
/* birds: a phrase of whistles on the set (the second bird answers it, further off) */
#define NBIRD 2
typedef struct {
    float ph, inc, inct, gk, env, vib, vibk, trem, tremk, lvl, gl, gr, send;
    int16_t note[5];
    uint16_t dur[5];                             /* ms, each note */
    uint8_t n, k, on;
    int32_t t, nlen, delay;
} bird_t;
static bird_t bird[NBIRD];
static float bird_left = 8.0f;
static float calls_f(void) { return par[P_CALLS] ? fm_exp2f((float)(par[P_CALLS] - 50) / 25.0f) : 0.0f; }
static void bird_start(bird_t *b)
{
    b->k = 0;
    b->t = 0;
    b->nlen = (int32_t)((float)b->dur[0] * 44.1f);
    b->inc = b->inct = ctof((float)b->note[0] - 60.0f) / EN_SR;
    b->ph = 0.0f;
    b->env = 0.0f;
    b->on = 1;
    en_notes_played++;
    DBG_NOTE(b->note[0], b->lvl, R_BIRD, (int)(b - bird));
}
static void bird_phrase(void)
{
    static const float GAP[6] = {14.0f, 32.0f, 36.0f, 26.0f, 140.0f, 24.0f};
    bird_t *b = &bird[0];
    int lo = deg_at(style_i, 7600), hi = deg_at(style_i, 9100) - 1, d = lo + irand(hi - lo + 1), kind = irand(4), i;
    float p = (frand() < 0.5f ? -1.0f : 1.0f) * (0.4f + 0.4f * frand()) * width();
    bird_left = exp_wait(1.0f / GAP[tb(style_i)->tod]) / fm_maxf(calls_f(), 0.05f) + 6.0f;
    if (b->on || !par[P_CALLS])
        return;
    while (d > lo && !deg_in_chord(style_i, W.chord, d))
        d--;
    switch (kind) {
    case 0:                                      /* slow, falling: whistles a step apart */
        b->n = (uint8_t)(3 + irand(2));
        for (i = 0; i < b->n; i++)
            b->note[i] = (int16_t)en_deg_cents(style_i, d - i), b->dur[i] = (uint16_t)(420 + irand(120));
        b->tremk = 9.0f * BLK_DT;
        break;
    case 1:                                      /* whee-oo */
        b->n = 2;
        b->note[0] = (int16_t)en_deg_cents(style_i, d), b->dur[0] = 300;
        b->note[1] = (int16_t)en_deg_cents(style_i, d - 2), b->dur[1] = 380;
        b->tremk = 0.0f;
        break;
    case 2:                                      /* three quick, rising */
        b->n = 3;
        for (i = 0; i < 3; i++)
            b->note[i] = (int16_t)en_deg_cents(style_i, d - 2 + i), b->dur[i] = 140;
        b->tremk = 0.0f;
        break;
    default:                                     /* a long whistle, then a short one below */
        b->n = 2;
        b->note[0] = (int16_t)en_deg_cents(style_i, d), b->dur[0] = 700;
        b->note[1] = (int16_t)en_deg_cents(style_i, d - 1), b->dur[1] = 200;
        b->tremk = 6.5f * BLK_DT;
        break;
    }
    b->lvl = 0.036f * (0.8f + 0.4f * frand());
    b->gl = pan_l(p), b->gr = pan_r(p), b->send = 0.5f;
    b->gk = 1.0f - tau(0.035f);
    b->vibk = 5.5f * BLK_DT;
    b->delay = 0;
    bird_start(b);
    en_bird = 1.0f;
    DBG_EVENT(EV_BIRD, "a bird");
    if (frand() < 0.6f && !bird[1].on) {         /* answered, further off */
        bird_t *a = &bird[1];
        *a = *b;
        a->on = 0;
        a->lvl *= 0.5f;
        a->gl = pan_l(-p * 0.8f), a->gr = pan_r(-p * 0.8f), a->send = 0.9f;
        a->delay = (int32_t)((1.4f + 1.4f * frand()) * EN_SR);
        if (frand() < 0.3f)                      /* (now and then a step lower) */
            for (i = 0; i < a->n; i++)
                a->note[i] = (int16_t)en_deg_cents(style_i, deg_at(style_i, a->note[i]) - 1);
    }
}

/* the cicadas (by day) and the crickets (after dark) */
static float cic_t = -1.0f, cic_len, cic_left = 20.0f, cic_pan, cic_ph, cic_lp1, cic_lb1, cic_lp2, cic_lb2;
static const float CIC_DAY[6] = {0.6f, 1.0f, 0.9f, 0.4f, 0.0f, 0.0f};
static const float CRICKET[6] = {0.0f, 0.0f, 0.0f, 0.6f, 1.0f, 0.8f};
typedef struct {
    float ph, inc, gl, gr;
    int32_t t;
    uint8_t on;
} crk_t;
static crk_t crk[2];
static float crk_g;
static void crickets_step(void)                  /* on the frogs' pulse: chirps every four and every six steps */
{
    int i;
    for (i = 0; i < 2; i++) {
        if (crk_g < 0.02f || step_n % (i ? 6u : 4u) != (i ? 3u : 0u))
            continue;
        crk[i].t = 0;
        crk[i].on = 1;
        crk[i].ph = 0.0f;
        crk[i].inc = ctof((float)en_deg_cents(style_i, deg_at(style_i, i ? 9300 : 9600))) / EN_SR;
        crk[i].gl = pan_l((i ? 0.7f : -0.6f) * width()), crk[i].gr = pan_r((i ? 0.7f : -0.6f) * width());
        DBG_NOTE((int)(fm_log2f(crk[i].inc * EN_SR / 440.0f) * 1200.0f + 6900.5f), crk_g, R_CRICKET, i);
    }
}

/* the howler: a far roar, rising out of grunts, falling back */
static float howl_t = -1.0f, howl_len, howl_left, howl_pan, hw_l1, hw_b1, hw_l2, hw_b2, hw_lp, howl_f1, howl_f2;
static void howl_go(void)
{
    howl_t = 0.0f;
    howl_len = 10.0f + 6.0f * frand();
    howl_pan = (frand() < 0.5f ? -0.55f : 0.55f) * width();
    howl_f1 = 330.0f + 80.0f * frand();
    howl_f2 = 760.0f + 120.0f * frand();
    W.howls++;
    DBG_EVENT(EV_HOWL, "a howler, far off");
}
static float howl_env(float t)                   /* 0..1: grunts, the roar swelling, grunts again */
{
    float u = t / howl_len;
    if (u < 0.0f || u >= 1.0f)
        return 0.0f;
    if (u < 0.2f)
        return 0.35f * u / 0.2f;
    if (u < 0.75f)
        return 0.35f + 0.65f * fm_sinf((u - 0.2f) / 0.55f * FM_PI);
    return 0.35f * (1.0f - u) / 0.25f;
}

/* ------------------------------------------------------------ the world --- */
void en_world_fresh(int style, en_world_t *w)
{
    int i;
    for (i = 0; i < (int)sizeof *w; i++)
        ((uint8_t *)w)[i] = 0;
    w->magic = EN_WORLD_MAGIC;
    w->style = (uint8_t)style;
    w->rng = en_hash(0x434E5059u, (uint32_t)style);
    w->phase = PH_EASE;                          /* found as a shower eases: the leaves dripping, the frogs out */
    w->ph_len = w->ph_left = 4;
    w->rain = 380;
    w->wet = 880;
    w->river = 600;
    w->pour = 80;
    w->chord = 0;
    leaves_tune(style, w);
}
int en_world_valid(const en_world_t *w, int style)
{
    int i, hi = deg_at(style, 9000);
    if (w->magic != EN_WORLD_MAGIC || w->style != style || w->phase > PH_EASE || w->rain > 1000 || w->wet > 1000 ||
        w->river > 1000 || w->chord > 3 || w->pour > 120)
        return 0;
    for (i = 0; i < EN_NLEAF; i++)
        if (w->leaf[i] > hi)
            return 0;
    return 1;
}

static int ff_on;                                /* the world runs silently (en_ff) */
static int32_t sec_left;                         /* samples to the world's next second */
static int sec_n;
static float wetf, riverf;

static float climate(void)                       /* how rainy, 0..1 (the preset's, by the Showers knob) */
{
    return fm_clampf((float)tb(style_i)->climate * 0.01f * fm_exp2f((pf(P_SHOWERS) - 0.5f) * 2.4f), 0.04f, 0.97f);
}
static float wet_floor(void) { return 0.12f + 0.3f * climate(); }

static void phase_set(int ph)
{
    const table_t *t = tb(style_i);
    float c = climate(), len, rate = drift_rate(par[P_DRIFT]), cy = (float)t->cycle;
    W.phase = (uint8_t)ph;
    switch (ph) {
    case PH_GATHER: len = cy * 0.09f; break;
    case PH_POUR:
        W.pour = (uint8_t)(frand() < 0.28f ? 45 + irand(20) : 78 + irand(26));   /* (now and then a light one) */
        len = cy * (0.1f + 0.34f * c) * (W.pour < 70 ? 0.55f : 1.0f);
        W.showers++;
        leaves_tune(style_i, &W);                /* the canopy soaked again: the leaves' notes found anew */
        break;
    case PH_EASE: len = cy * 0.11f; break;
    default: len = cy * (0.75f - 0.55f * c); break;
    }
    len = len * (0.7f + 0.6f * frand()) / rate;
    W.ph_len = W.ph_left = (uint16_t)(len < 1.0f ? 1.0f : len > 600.0f ? 600.0f : len);
    en_phase = W.phase;
    DBG_EVENT(ph == PH_POUR ? EV_SHOWER : ph == PH_STEAM ? EV_CLEAR : EV_NONE,
              ph == PH_POUR ? "the downpour" : ph == PH_GATHER ? "first drops" : ph == PH_EASE ? "easing" : "steaming");
}
static float rain_target(void)
{
    float prog = 1.0f - ((float)W.ph_left - (float)sec_n / 60.0f) / (float)(W.ph_len ? W.ph_len : 1), c = climate();
    prog = fm_clampf(prog, 0.0f, 1.0f);
    switch (W.phase) {
    case PH_GATHER: return 0.12f + 0.3f * prog;
    case PH_POUR: return fm_minf((float)W.pour * 0.01f * (0.85f + 0.2f * c), 1.0f);
    case PH_EASE: return 0.34f * (1.0f - prog) + 0.04f;
    default: return c > 0.6f ? 0.05f : 0.0f;
    }
}

static void world_minute(void)
{
    W.minutes++;
    W.wet = (uint16_t)(wetf * 1000.0f);
    W.rain = (uint16_t)(rainf * 1000.0f);
    riverf += (0.2f + 0.8f * wetf - riverf) * (1.0f / 30.0f);
    W.river = (uint16_t)(riverf * 1000.0f);
    if (W.ph_left)
        W.ph_left--;
    if (!W.ph_left)
        phase_set((W.phase + 1) & 3);
}
static void world_second(void)
{
    float tg = rain_target(), up = fm_minf(rainf * 1.25f, 1.0f), dry;
    rainf += (tg - rainf) * (W.phase == PH_POUR ? 1.0f / 16.0f : 1.0f / 30.0f);
    if (up > wetf)                               /* the leaves soak fast, dry slowly */
        wetf += (up - wetf) * (1.0f / 80.0f);
    else {
        dry = tb(style_i)->tod == TOD_MIDDAY ? 1.0f / 900.0f : 1.0f / 1300.0f;
        wetf -= (wetf - wet_floor()) * dry * drift_rate(par[P_DRIFT]);
    }
    wetf = fm_clampf(wetf, 0.0f, 1.0f);
    en_wet = wetf;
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

/* every second while playing: the frogs about, the forest's calls coming due */
static void life_second(void)
{
    const table_t *t = tb(style_i);
    float cf = calls_f();
    frogs_presence();
    bird_left -= 1.0f;
    if (bird_left <= 0.0f) {
        if (rnow < 0.55f || frand() < 0.15f)
            bird_phrase();
        else
            bird_left = 5.0f + 10.0f * frand();
    }
    if (cic_t < 0.0f) {                          /* the cicadas swell now and then, by day, out of the rain */
        cic_left -= 1.0f;
        if (cic_left <= 0.0f) {
            cic_left = 25.0f + 70.0f * frand();
            if (CIC_DAY[t->tod] > frand() && rnow < 0.45f && cf > 0.0f) {
                cic_t = 0.0f;
                cic_len = 14.0f + 16.0f * frand();
                cic_pan = (frand() * 1.6f - 0.8f) * width();
            }
        }
    }
    if (howl_t < 0.0f && cf > 0.0f) {
        howl_left -= cf / 60.0f;                 /* (minutes, faster with Calls) */
        if (howl_left <= 0.0f) {
            howl_left = 9.0f + 22.0f * frand();
            if (rnow < 0.5f)
                howl_go();
        }
    }
    run_left -= 1.0f;
    if (run_left <= 0.0f) {
        run_left = 35.0f + 80.0f * frand();
        if (en_wet > 0.45f && rnow < 0.4f)
            drip_run();
    }
    chord_left -= 1.0f;
    if (chord_left <= 0.0f) {
        chord_left = 48.0f + 45.0f * frand();
        pad_next();
    }
}

static void world_take(void)                     /* after a new world: its derived state */
{
    int i;
    const table_t *t = tb(style_i);
    rainf = (float)W.rain * 0.001f;
    wetf = (float)W.wet * 0.001f;
    riverf = (float)W.river * 0.001f;
    en_wet = wetf;
    en_rain = rnow = rainf;
    en_phase = W.phase;
    wave = wave_t = 1.0f;
    fbase = deg_at(style_i, 6800);
    for (i = 0; i < 16; i++) {                   /* each rhythm's shortest gap */
        int a, b, g = 99, len = PAT[i].len;
        for (a = 0; a < len; a++)
            if (PAT[i].m >> a & 1u)
                for (b = 1; b <= len; b++)
                    if (PAT[i].m >> ((a + b) % len) & 1u) {
                        g = b < g ? b : g;
                        break;
                    }
        pat_gap[i] = (int16_t)(g > 16 ? 16 : g);
    }
    for (i = 0; i < EN_NFROG; i++) {
        fr[i].deg = (int8_t)frog_deg0(i);
        fr[i].present = fr[i].calling = fr[i].bout = 0;
        fr[i].rest = (uint8_t)irand(3);
        fr[i].g = 0.0f;
        fr[i].off = (int16_t)((int)(en_hash(0x46524F47u, (uint32_t)(i + style_i * 8)) % 900u));
        fv[i].on = 0;
        fv[i].delay = 0;
        en_frog_glow[i] = 0.0f;
        en_frog_pc[i] = (int8_t)en_cents_pc(en_deg_cents(style_i, fr[i].deg));
    }
    en_frogs_on = 0;
    step_left = (int32_t)(0.5f * EN_SR);
    leaf_was = 0;
    howl_left = 3.0f + 8.0f * (float)(en_hash(W.rng, 7u) % 100u) * 0.01f;
    bird_left = 4.0f + 6.0f * frand();
    chord_left = 1.0f;
    run_left = 20.0f + 30.0f * frand();
    (void)t;
    chord_show();
    world_publish();
}

/* a key: a drip on the set's note nearest */
static void key(int note, int vel)
{
    int d, best = 0, bd = 1 << 30;
    if (!vel || par[P_TOUCH] == 0)
        return;
    for (d = 0; d < 45; d++) {
        int x = en_deg_cents(style_i, d) - note * 100;
        x = x < 0 ? -x : x;
        if (x < bd) {
            bd = x;
            best = d;
        }
    }
    strike(en_deg_cents(style_i, best), (0.25f + 0.75f * pf(P_TOUCH)) * (0.5f + 0.5f * (float)vel / 127.0f), 0.0f, -1,
           R_KEY);
}

/* -------------------------------------------------------------- spaces --- */
/* the canopy's echo: four delay lines, a Householder mix, damped; three diffusers before */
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
    for (i = 0; i < NDV; i++)
        dv[i].on = 0;
    for (i = 0; i < NPAD; i++)
        pad[i].on = 0, pad[i].amp = pad[i].tgt = 0.0f;
    for (i = 0; i < EN_NFROG; i++)
        fv[i].on = 0, fv[i].delay = 0;
    for (i = 0; i < NBIRD; i++)
        bird[i].on = 0, bird[i].delay = 0;
    for (i = 0; i < NPEND; i++)
        pend[i].used = 0;
    crk[0].on = crk[1].on = 0;
    cic_t = howl_t = -1.0f;
}

static void play_on(int on)
{
    int i;
    if (on && !en_playing) {
        en_playing = 1;
        leaf_was = 0;
        chord_left = 0.5f;
    } else if (!on && en_playing) {              /* resting: no more calls or drips; what rings, rings on */
        en_playing = 0;
        for (i = 0; i < NPAD; i++)
            pad[i].tgt = 0.0f;
        for (i = 0; i < EN_NFROG; i++)
            fv[i].delay = 0, fr[i].calling = 0, fr[i].present = 0, fr[i].g = 0.0f;
        for (i = 0; i < NPEND; i++)
            pend[i].used = 0;
        en_frogs_on = 0;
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
        case C_NEXT: phase_set((W.phase + 1) & 3); break;
        case C_FF: ff(b); break;
        case C_EVENT:
            if (a == EV_SHOWER)
                phase_set(PH_POUR);
            else if (a == EV_CLEAR)
                phase_set(PH_STEAM), rainf *= 0.5f;
            else if (a == EV_HOWL && howl_t < 0.0f)
                howl_go();
            else if (a == EV_BIRD)
                bird_left = 0.0f, bird_phrase();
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
    en_notes_played = en_calls = en_drops = 0;
    amb_g = 0.0f;
    sec_left = (int32_t)EN_SR;
    sec_n = 0;
    en_world_fresh(0, &W);
    world_take();
}

/* ---- the rain: a wash (noise through a broad band and a far roar), and the drops: soft envelopes on noise, each
 * ringing one of a few leaf resonances (shared by every drop: hundreds a second cost no more than a few) */
#define NRES 5                                   /* 0: a broad leaf (the big drops), 1..4 the canopy's small leaves */
#define NGR 48
static const float RES_F[NRES] = {360.0f, 780.0f, 1280.0f, 2050.0f, 3300.0f};
static const float RES_T[NRES] = {0.016f, 0.0065f, 0.005f, 0.0038f, 0.0027f};
static struct {
    float a, peak, up, dec, gl;
    int32_t wait;
    uint8_t k, on;
} gr[NGR];
static struct {
    float y1[2][NRES], y2[2][NRES], c1[2][NRES], c2[NRES], ig[NRES], drift[NRES];
    float lo[2], bd[2], far[2], next, big_next, lvl_g, swl[2], swt[2];
} rr;
static float ex[2][NRES][BLK];
static void drop(float peak, int k, float att, float dec, float pan, int32_t at)
{
    int i, q = 0;
    float lo = 1e9f;
    for (i = 0; i < NGR; i++) {
        if (!gr[i].on) {
            q = i;
            break;
        }
        if (gr[i].a < lo)
            lo = gr[i].a, q = i;
    }
    gr[q].a = 0.0f;
    gr[q].peak = peak;
    gr[q].up = peak / fm_maxf(att * EN_SR, 1.0f);
    gr[q].dec = tau(dec);
    gr[q].k = (uint8_t)k;
    gr[q].gl = pan;
    gr[q].wait = at;
    gr[q].on = 1;
    en_drops++;
}

static void render_rain(uint32_t n)
{
    uint32_t j;
    int c, k, i;
    float r = rnow, g = g_rain * rr.lvl_g, dt = (float)n / EN_SR, rate, tone = pf(P_TONE);
    rr.lvl_g += ((en_playing ? 1.0f : 0.0f) - rr.lvl_g) * fm_minf((float)n / (EN_SR * 4.0f), 1.0f);
    if (g < 1e-6f)
        return;
    for (k = 0; k < NRES; k++) {                 /* the leaves' resonances, each side a little apart, drifting */
        float rad = tau(RES_T[k]), w;
        rr.drift[k] += (noise(&rng) - rr.drift[k]) * 0.002f;
        rr.c2[k] = rad * rad;
        for (c = 0; c < 2; c++) {
            w = FM_TWO_PI * RES_F[k] * (0.85f + 0.3f * tone) * (1.0f + (c ? 0.04f : -0.035f) + 0.25f * rr.drift[k]) /
                EN_SR;
            rr.c1[c][k] = 2.0f * rad * fm_cosf(w);
            if (!c)
                rr.ig[k] = (1.0f - rad) * 2.0f * fm_sinf(w);
        }
    }
    rate = 25.0f + 1500.0f * fm_powf(r, 1.25f);  /* the drops: at random, most very quiet, a few louder */
    if (en_playing) {
        rr.next -= dt;
        while (rr.next <= 0.0f) {
            float u = frand(), v = frand();
            int at = (int)((rr.next + dt) * EN_SR);
            k = v < 0.3f ? 1 : v < 0.6f ? 2 : v < 0.85f ? 3 : 4;
            drop(0.06f + 0.6f * u * u * u * u, k, 0.0005f + 0.0012f * frand(), 0.0012f + 0.0035f * frand(),
                 frand() * 2.0f - 1.0f, at < 0 ? 0 : at);
            rr.next += exp_wait(rate);
        }
        rr.big_next -= dt;                       /* big drops: on the broad leaves, and off the canopy after rain */
        while (rr.big_next <= 0.0f) {
            int at = (int)((rr.big_next + dt) * EN_SR);
            if (r > 0.04f || en_wet > 0.3f)
                drop(0.35f + 0.5f * frand(), frand() < 0.7f ? 0 : 1, 0.0012f, 0.006f + 0.008f * frand(),
                     frand() * 1.8f - 0.9f, at < 0 ? 0 : at);
            rr.big_next += exp_wait(0.25f + 4.0f * r + 0.8f * en_wet * (1.0f - r));
        }
    } else
        rr.next = rr.big_next = 0.05f;
    for (k = 0; k < NRES; k++)
        for (j = 0; j < n; j++)
            ex[0][k][j] = ex[1][k][j] = 0.0f;
    for (i = 0; i < NGR; i++) {                  /* the drops' envelopes, each louder on its side */
        float a, pk, up, dc, gl, grr, *e0, *e1;
        if (!gr[i].on)
            continue;
        a = gr[i].a, pk = gr[i].peak, up = gr[i].up, dc = gr[i].dec;
        gl = 1.0f - 0.8f * gr[i].gl, grr = 1.0f + 0.8f * gr[i].gl;
        e0 = ex[0][gr[i].k], e1 = ex[1][gr[i].k];
        j = (uint32_t)gr[i].wait;
        for (; up > 0.0f && j < n; j++) {
            a += up;
            if (a >= pk)
                a = pk, up = 0.0f;
            e0[j] += a * gl, e1[j] += a * grr;
        }
        for (; j < n; j++) {
            a *= dc;
            e0[j] += a * gl, e1[j] += a * grr;
        }
        gr[i].wait = 0;
        gr[i].a = a, gr[i].up = up;
        if (up == 0.0f && a < pk * 0.02f)
            gr[i].on = 0;
    }
    for (c = 0; c < 2; c++) {                    /* the wash's slow swell, each side on its own */
        if (frand() < dt * 0.3f)
            rr.swt[c] = frand();
        rr.swl[c] += (rr.swt[c] - rr.swl[c]) * dt * 0.4f;
    }
    {
        float wsh = g * fm_powf(r, 0.45f) * 0.12f, dg = g * 1.05f * fm_clampf(fm_powf(300.0f / rate, 0.3f), 0.5f, 1.6f), sh = sheet;
        float fw = svf_f((1300.0f + 1500.0f * r) * (0.75f + 0.5f * tone)), fa = onepole(520.0f + 300.0f * r);
        float wl = wsh * (0.75f + 0.5f * rr.swl[0]) * (1.0f - 0.35f * sh), wr = wsh * (0.75f + 0.5f * rr.swl[1]) * (1.0f + 0.35f * sh);
        float farw = 0.9f + 0.6f * r;
        for (c = 0; c < 2; c++) {
            float *e[NRES], *y1 = rr.y1[c], *y2 = rr.y2[c], *c1 = rr.c1[c], *zz = c ? nzr : nzl, *out = c ? bufr : bufl;
            float lo = rr.lo[c], bd = rr.bd[c], fr_ = rr.far[c], wg = c ? wr : wl;
            float a0 = y1[0], a1 = y1[1], a2 = y1[2], a3 = y1[3], a4 = y1[4];
            float p0 = y2[0], p1 = y2[1], p2 = y2[2], p3 = y2[3], p4 = y2[4];
            for (k = 0; k < NRES; k++)
                e[k] = ex[c][k];
            for (j = 0; j < n; j++) {
                float z = zz[j], y, h, s;
                y = e[0][j] * z * rr.ig[0] + c1[0] * a0 - rr.c2[0] * p0, p0 = a0, a0 = y;
                y = e[1][j] * z * rr.ig[1] + c1[1] * a1 - rr.c2[1] * p1, p1 = a1, a1 = y;
                y = e[2][j] * z * rr.ig[2] + c1[2] * a2 - rr.c2[2] * p2, p2 = a2, a2 = y;
                y = e[3][j] * z * rr.ig[3] + c1[3] * a3 - rr.c2[3] * p3, p3 = a3, a3 = y;
                y = e[4][j] * z * rr.ig[4] + c1[4] * a4 - rr.c2[4] * p4, p4 = a4, a4 = y;
                lo += fw * bd;                   /* the wash: a broad band (Chamberlin), and the far roar */
                h = z - lo - 1.25f * bd;
                bd += fw * h;
                fr_ += (z - fr_) * fa;
                s = (a0 * 1.4f + a1 + a2 + a3 + a4) * dg + (bd + fr_ * farw) * wg;
                out[j] += s;
                rvin[j] += s * 0.12f;
            }
            y1[0] = a0, y1[1] = a1, y1[2] = a2, y1[3] = a3, y1[4] = a4;
            y2[0] = p0, y2[1] = p1, y2[2] = p2, y2[3] = p3, y2[4] = p4;
            rr.lo[c] = lo, rr.bd[c] = bd, rr.far[c] = fr_;
        }
    }
}

static void render_frogs(uint32_t n)
{
    int i;
    uint32_t j;
    float g = g_frog;
    for (i = 0; i < EN_NFROG; i++) {
        fv_t *v = &fv[i];
        float e0, e1, de, ph, inc, inct, tk, h2, h3, amp, am, ami, amd, gl, gr_;
        if (!v->on) {
            en_frog_glow[i] *= 0.8f;
            continue;
        }
        if (v->seg2 && v->t <= v->seg2 && v->t + (int32_t)n > v->seg2)
            v->inct = v->inc2;                   /* co- KEE */
        e0 = v->env0;
        e1 = env_at(v, v->t + (int32_t)n);
        de = (e1 - e0) / (float)n;
        en_frog_glow[i] = fm_maxf(e1, en_frog_glow[i] * 0.8f);
        amp = v->lvl * g;
        ph = v->ph, inc = v->inc, inct = v->inct, tk = v->tk, h2 = v->h2, h3 = v->h3;
        am = v->am_ph, ami = v->am_inc, amd = v->am_d, gl = v->gl * amp, gr_ = v->gr * amp;
        for (j = 0; j < n; j++) {
            float p2, s, m = 1.0f;
            ph = wrap1(ph + inc);
            inc += (inct - inc) * tk;
            p2 = ph + ph;
            p2 = p2 >= 1.0f ? p2 - 1.0f : p2;
            s = sn(ph) + h2 * sn(p2);
            if (h3 > 0.0f) {
                float p3 = p2 + ph;
                s += h3 * sn(p3 >= 1.0f ? p3 - 1.0f : p3);
            }
            if (amd > 0.0f) {
                float x = sn(am);
                am = wrap1(am + ami);
                m = 1.0f - amd + amd * x * x;
            }
            s *= e0 * m;
            e0 += de;
            bufl[j] += s * gl;
            bufr[j] += s * gr_;
            rvin[j] += s * (gl + gr_) * 0.22f;
        }
        v->ph = ph, v->inc = inc, v->am_ph = am;
        v->env0 = e1;
        v->t += (int32_t)n;
        if (v->t >= v->dur)
            v->on = 0;
    }
}

static void render_drips(uint32_t n)
{
    int i, m, k = 0;
    uint32_t j;
    float vb[BLK], g = g_drip;
    for (i = 0; i < NDV; i++) {
        dv_t *v = &dv[i];
        float nz = v->nz, nzk = v->nzk, nza = v->nza, nlp = v->nzlp, gl, gr_;
        if (!v->on)
            continue;
        k++;
        for (j = 0; j < n; j++)
            vb[j] = 0.0f;
        for (m = 0; m < v->nm; m++) {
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
                nlp += (nzl[j] * nz - nlp) * nza;
                nz *= nzk;
                vb[j] += nlp;
            }
            v->nz = nz;
            v->nzlp = nlp;
        }
        gl = v->gl * g, gr_ = v->gr * g;
        for (j = 0; j < n; j++) {
            bufl[j] += vb[j] * gl;
            bufr[j] += vb[j] * gr_;
            rvin[j] += vb[j] * g * 0.42f;
        }
        if (v->lvl < 5e-5f && v->nz < 1e-5f)
            v->on = 0;
    }
    en_voices = (uint8_t)(en_voices + k);
}

static void render_pad(uint32_t n)
{
    int i, k = 0;
    uint32_t j;
    float g = g_drip * (par[P_PAD] ? 0.02f * fm_exp2f((pf(P_PAD) - 0.5f) * 3.0f) : 0.0f) * (1.0f - 0.3f * rnow);
    float ka = 1.0f - fm_expf(-BLK_DT / 3.2f), kr = 1.0f - fm_expf(-BLK_DT / 2.6f);
    for (i = 0; i < NPAD; i++) {
        pad_t *v = &pad[i];
        float a0, a1, da, ph1, ph2, ph3, i1, i2, gl, gr_, br;
        if (!v->on)
            continue;
        a0 = v->amp;
        v->amp += (v->tgt - v->amp) * (v->tgt > v->amp ? ka : kr);
        if (v->tgt <= 0.0f && v->amp < 1e-4f) {
            v->on = 0;
            continue;
        }
        k++;
        v->lfo = wrap1(v->lfo + v->lfok);
        br = 1.0f + 0.16f * sn(v->lfo);
        a1 = v->amp * br * g;
        a0 = a0 * br * g;
        da = (a1 - a0) / (float)n;
        if (a1 < 1e-7f && a0 < 1e-7f)
            continue;
        ph1 = v->ph1, ph2 = v->ph2, ph3 = v->ph3, i1 = v->inc1, i2 = v->inc2, gl = v->gl, gr_ = v->gr;
        for (j = 0; j < n; j++) {
            float s;
            ph1 = wrap1(ph1 + i1);
            ph2 = wrap1(ph2 + i2);
            ph3 = ph1 + ph1;
            ph3 = ph3 >= 1.0f ? ph3 - 1.0f : ph3;
            s = (sn(ph1) + 0.8f * sn(ph2) + 0.14f * sn(ph3)) * a0;
            a0 += da;
            bufl[j] += s * gl;
            bufr[j] += s * gr_;
            rvin[j] += s * 0.5f;
        }
        v->ph1 = ph1, v->ph2 = ph2, v->ph3 = ph3;
    }
    en_voices = (uint8_t)(en_voices + k);
}

static float rv_l1[2], rv_b1[2], rv_lp2[2], rv_flut, rv_flk;
static void render_forest(uint32_t n)
{
    const table_t *t = tb(style_i);
    uint32_t j;
    int i;
    float g = g_forest * amb_g * 1.5f, tone = pf(P_TONE);
    if (g < 1e-6f)
        return;
    /* the river below: a low rush and a babble, its level with the river's swell */
    {
        float lv = g * 0.03f * (0.3f + 0.7f * (float)t->river * 0.01f) * (0.5f + 0.7f * riverf);
        float fb = svf_f(700.0f + 300.0f * rv_flut), fl = onepole(260.0f);
        if (frand() < BLK_DT * 0.8f)
            rv_flk = frand();
        rv_flut += (rv_flk - rv_flut) * BLK_DT * 1.5f;
        for (j = 0; j < n; j++) {
            float h, sl, sr;
            rv_l1[0] += fb * rv_b1[0];
            h = nzr[j] - rv_l1[0] - 1.6f * rv_b1[0];
            rv_b1[0] += fb * h;
            rv_lp2[0] += (nzl[j] - rv_lp2[0]) * fl;
            rv_lp2[1] += (nzr[j] - rv_lp2[1]) * fl;
            sl = (rv_b1[0] * (0.45f + 0.3f * rv_flut) + rv_lp2[0] * 1.6f) * lv;
            sr = (rv_b1[0] * (0.35f + 0.3f * (1.0f - rv_flut)) + rv_lp2[1] * 1.6f) * lv;
            bufl[j] += sl;
            bufr[j] += sr;
            rvin[j] += (sl + sr) * 0.05f;
        }
    }
    /* the cicadas: a band of noise buzzing, swelling in and away */
    en_cicada = 0.0f;
    if (cic_t >= 0.0f) {
        float u = cic_t / cic_len, e = u < 0.3f ? u / 0.3f : u > 0.7f ? (1.0f - u) / 0.3f : 1.0f;
        float f = svf_f((4300.0f + 900.0f * tone)), lv = g * 0.05f * e * e, ami = 21.0f / EN_SR;
        float gl = pan_l(cic_pan) * lv, gr_ = pan_r(cic_pan) * lv, ph = cic_ph;
        cic_t += BLK_DT;
        if (cic_t >= cic_len)
            cic_t = -1.0f;
        en_cicada = e;
        for (j = 0; j < n; j++) {
            float h, x, s;
            cic_lp1 += f * cic_lb1;
            h = nzl[j] - cic_lp1 - 0.35f * cic_lb1;
            cic_lb1 += f * h;
            cic_lp2 += f * cic_lb2;
            h = cic_lb1 - cic_lp2 - 0.35f * cic_lb2;
            cic_lb2 += f * h;
            x = sn(ph);
            ph = wrap1(ph + ami);
            s = cic_lb2 * (0.25f + 0.75f * x * x) * 0.3f;
            bufl[j] += s * gl;
            bufr[j] += s * gr_;
            rvin[j] += s * (gl + gr_) * 0.3f;
        }
        cic_ph = ph;
    }
    /* the crickets: three soft pulses a chirp, tuned */
    {
        float want = CRICKET[t->tod] * (rnow < 0.5f ? 1.0f - rnow * 2.0f : 0.0f) * (par[P_CALLS] ? 1.0f : 0.0f);
        crk_g += (want - crk_g) * BLK_DT * 0.1f;
        for (i = 0; i < 2; i++) {
            crk_t *c = &crk[i];
            int32_t pp = (int32_t)(0.032f * EN_SR), on = (int32_t)(0.016f * EN_SR);
            float lv = g * 0.011f * crk_g, ph = c->ph, inc = c->inc;
            if (!c->on)
                continue;
            for (j = 0; j < n; j++) {
                int32_t pt = c->t % pp;
                float w = pt < on ? sn((float)pt / (float)on * 0.5f) : 0.0f, s;
                ph = wrap1(ph + inc);
                s = sn(ph) * w * w * lv;
                bufl[j] += s * c->gl;
                bufr[j] += s * c->gr;
                rvin[j] += s * 0.4f;
                c->t++;
            }
            c->ph = ph;
            if (c->t >= pp * 3)
                c->on = 0;
        }
    }
    /* the birds */
    en_bird *= 0.995f;
    for (i = 0; i < NBIRD; i++) {
        bird_t *b = &bird[i];
        float e0, e1, de, ph, inc, inct, gk, lv, vb, tr, u;
        if (b->delay > 0) {
            if ((b->delay -= (int32_t)n) <= 0) {
                b->delay = 0;
                bird_start(b);
            }
            continue;
        }
        if (!b->on)
            continue;
        b->t += (int32_t)n;
        if (b->t >= b->nlen + (int32_t)(0.07f * EN_SR)) {   /* (a breath between notes) */
            if (++b->k >= b->n) {
                b->on = 0;
                continue;
            }
            b->t = 0;
            b->nlen = (int32_t)((float)b->dur[b->k] * 44.1f);
            b->inct = ctof((float)b->note[b->k]) / EN_SR;
            b->inc = ctof((float)b->note[b->k] - 70.0f) / EN_SR;
            en_notes_played++;
            DBG_NOTE(b->note[b->k], b->lvl, R_BIRD, i);
        }
        u =(float)b->t / (float)b->nlen;
        e0 = b->env;
        e1 = u >= 1.0f ? 0.0f : u < 0.12f ? u / 0.12f : u > 0.8f ? (1.0f - u) / 0.2f : 1.0f;
        b->env = e1;
        de = (e1 - e0) / (float)n;
        b->vib = wrap1(b->vib + b->vibk);
        b->trem = wrap1(b->trem + b->tremk);
        vb = 1.0f + 0.004f * sn(b->vib);
        tr = b->tremk > 0.0f ? 0.7f + 0.3f * sn(b->trem) : 1.0f;
        lv = b->lvl * g * tr;
        ph = b->ph, inc = b->inc, inct = b->inct * vb, gk = b->gk;
        for (j = 0; j < n; j++) {
            float s;
            ph = wrap1(ph + inc);
            inc += (inct - inc) * gk;
            s = sn(ph) * e0 * lv;
            e0 += de;
            bufl[j] += s * b->gl;
            bufr[j] += s * b->gr;
            rvin[j] += s * b->send;
        }
        b->ph = ph, b->inc = inc;
        en_bird = fm_maxf(en_bird, e1 * (i ? 0.5f : 1.0f));
    }
    /* the howler, far off: noise through two formants, grunting, then roaring */
    en_howl = 0.0f;
    if (howl_t >= 0.0f) {
        float e = howl_env(howl_t), f1 = svf_f(howl_f1 * (0.92f + 0.12f * e)), f2 = svf_f(howl_f2 * (0.9f + 0.15f * e));
        float lv = g * 0.075f * e, lp = onepole(800.0f), gm = howl_t / howl_len;
        float grunt = (gm < 0.2f || gm > 0.75f) ? 0.85f : 0.25f, gi = 2.6f / EN_SR;
        float gl = pan_l(howl_pan) * lv, gr_ = pan_r(howl_pan) * lv;
        static float gph;
        howl_t += BLK_DT;
        if (howl_t >= howl_len)
            howl_t = -1.0f;
        en_howl = e;
        for (j = 0; j < n; j++) {
            float h, x, s, gg;
            hw_l1 += f1 * hw_b1;
            h = nzr[j] - hw_l1 - 0.22f * hw_b1;
            hw_b1 += f1 * h;
            hw_l2 += f2 * hw_b2;
            h = nzr[j] - hw_l2 - 0.3f * hw_b2;
            hw_b2 += f2 * h;
            hw_lp += (hw_b1 + 0.6f * hw_b2 - hw_lp) * lp;
            x = sn(gph);
            gph = wrap1(gph + gi);
            gg = 1.0f - grunt + grunt * x * x * x * x;
            s = hw_lp * gg * 0.18f;
            bufl[j] += s * gl * 0.5f;
            bufr[j] += s * gr_ * 0.5f;
            rvin[j] += s * (gl + gr_) * 0.7f;
        }
    }
}

static void render_space(uint32_t n)
{
    uint32_t j;
    float room = pf(P_ROOM), tone = pf(P_TONE), damp = 0.5f - 0.3f * tone + 0.12f * (1.0f - room);
    float wet = 0.28f + 0.5f * room;
    int i;
    float t60 = 1.1f + 3.6f * room;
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

#define RIDE_MS 0.00108f                         /* the ride's aim: the mean square (-24.5 dB at full MASTER) */
static float hp_l, hp_r, lev, vu_acc_l, vu_acc_r, ride_ms = RIDE_MS, ride_g = 1.0f;
static uint32_t vu_n;
static void render_bus(int32_t *out, uint32_t n, float gain)
{
    uint32_t j;
    float hp_a = onepole(28.0f), lv_rel = tau(0.6f), lv_att = 1.0f - tau(0.003f), ms = 0.0f;
    for (j = 0; j < n; j++)                      /* the ride: a slow hand on the fader, half the way back to the */
        ms += bufl[j] * bufl[j] + bufr[j] * bufr[j];   /* place's level, at most 3.5 dB either way */
    ms *= 0.5f / (float)n;
    if (en_playing && ms > RIDE_MS * 0.002f) {
        float want;
        ride_ms += (ms - ride_ms) * (float)n * (1.0f / (EN_SR * 6.0f));
        want = fm_clampf(fm_powf(RIDE_MS / fm_maxf(ride_ms, 1e-9f), 0.25f), 0.668f, 1.496f);
        ride_g += (want - ride_g) * (float)n * (1.0f / (EN_SR * 2.0f));
    }
    gain *= ride_g * fm_exp2f((float)tb(style_i)->trim * (0.1f / 6.0206f));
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

/* the weather's motion inside a second: the rain's waves, the sheets sweeping across */
static void weather_block(void)
{
    wave_left -= BLK_DT;
    if (wave_left <= 0.0f) {
        float lo = W.phase == PH_POUR ? 0.4f : 0.72f;
        wave_left = 7.0f + 15.0f * frand();
        wave_t = lo + (1.0f - lo) * frand();
        sheet_t = frand() * 1.6f - 0.8f;
    }
    wave += (wave_t - wave) * BLK_DT * 0.2f;
    sheet += (sheet_t - sheet) * BLK_DT * 0.12f;
    rnow = rainf * wave;
    en_rain = rnow;
    en_sheet = sheet;
}

void en_render(int32_t *out, uint32_t n, uint32_t gain_q12)
{
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 2.0f;
    static uint32_t pub;
    drain();
    g_rain = en_mix_gain(par[P_MRAIN]);
    g_frog = en_mix_gain(par[P_MFROG]);
    g_drip = en_mix_gain(par[P_MDRIP]);
    g_forest = en_mix_gain(par[P_MFOREST]);
    while (n) {
        uint32_t k = n > BLK ? BLK : n, j;
        amb_g += ((en_playing ? 1.0f : 0.0f) - amb_g) * fm_minf((float)k / (EN_SR * 3.0f), 1.0f);
        if (en_playing) {
            uint32_t s0 = step_n;
            sec_left -= (int32_t)k;
            while (sec_left <= 0) {
                sec_left += (int32_t)EN_SR;
                world_second();
                life_second();
            }
            weather_block();
            leaves((int32_t)k);
            frogs((int32_t)k);
            if (step_n != s0)
                crickets_step();
        }
        pending((int32_t)k);
        clock_ms(k);
        for (j = 0; j < k; j++) {
            bufl[j] = bufr[j] = rvin[j] = 0.0f;
            nzl[j] = noise(&nr1);
            nzr[j] = noise(&nr2);
        }
        en_voices = 0;
        render_rain(k);
        render_frogs(k);
        render_drips(k);
        render_pad(k);
        render_forest(k);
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
