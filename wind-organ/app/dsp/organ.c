/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * WIND ORGAN: ashtonwallen, 2026 */
/* The instrument (organ.h). One compilation unit, -O2. The command queue and the render's shape are AMB-1's (by way
 * of FELT PIANO, CAVE and GLASS HARP). */
#include "organ.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Swell", 0, 100, 50},  {"Breeze", 0, 100, 50}, {"Pace", 0, 100, 50},  {"Weather", 0, 100, 50},
    {"Breath", 0, 100, 45}, {"Tone", 0, 100, 50},   {"Reach", 0, 100, 60}, {"Room", 0, 100, 50},
    {"Width", 0, 100, 65},  {"Gulls", 0, 100, 40},  {"Touch", 0, 100, 70},
    {"Pipes", 0, 100, EN_MIX0}, {"Waves", 0, 100, 68}, {"Wind", 0, 100, 62}, {"Air", 0, 100, EN_MIX0},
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
/* Reach: the most pipes one wave sounds (the deep pipe besides) */
static int reach_n(int v) { return 2 + (v * 5 + 50) / 101; }
void en_param_text(int i, int v, char *buf)
{
    if (i == P_WEATHER && v == 0) {
        put_s(buf, "Steady");
    } else if (i == P_GULLS && v == 0) {
        put_s(buf, "None");
    } else if (i == P_TOUCH && v == 0) {
        put_s(buf, "Off");
    } else if (i == P_REACH) {
        put_s(put_u(buf, (uint32_t)reach_n(v)), " pipes");
    } else if (i >= P_MPIPES && i <= P_MAIR) {   /* the mix: in dB */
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

static const char *const SEA_WORD[5] = {"calm", "slight", "moderate", "rough", "very rough"};
const char *en_sea_word(float sea)
{
    return SEA_WORD[sea < 0.2f ? 0 : sea < 0.4f ? 1 : sea < 0.62f ? 2 : sea < 0.82f ? 3 : 4];
}

/* ------------------------------------------------------------- presets --- */
/* A tuning set: cents above the tonic, an octave's worth, no semitone in it. Chords: up to four tones (cents above
 * the tonic, the root first; -1 ends one), every tone in the set; two curated paths, the first for calm water, the
 * second for a big swell (tests/host/organ_test.c checks them). lo: the lowest chord pipe (MIDI); the deep pipe
 * sounds the root in the octave under it, the small pipes the set an octave and more above. near: the key the tide
 * brings at high water (cents). period: the swell's, tenths of a second at Pace 50. climate: how often it blows,
 * mel: how often the wind sings across the small pipes (%). */
typedef struct {
    const char *name, *scale;
    int8_t v[P_NSTYLE];
    uint8_t tonic, lo, n;
    int16_t set[5];
    uint8_t nch[2];
    int16_t ch[2][4][4];
    int16_t near;
    uint8_t period, climate, mel, sky;
} preset_t;

#define PENT_MAJ {0, 200, 400, 700, 900}
#define PENT_MIN {0, 300, 500, 700, 1000}
static const preset_t PRESETS[EN_NSTYLES] = {
    /*                                 Swe Bre Pac Wea Bth Ton Rch Roo Wid Gul */
    {"Salt Lung", "major pentatonic", {50, 45, 50, 50, 45, 50, 60, 50, 65, 40}, 50, 50, 5, PENT_MAJ, {4, 4},
     {{{0, 400, 700, 200}, {900, 0, 400, 700}, {700, 900, 200, 400}, {200, 700, 900, 0}},
      {{900, 0, 400, 700}, {700, 900, 200, 400}, {0, 400, 700, 200}, {200, 700, 900, 400}}},
     700, 95, 40, 60, 0},
    {"Breakwater", "minor pentatonic", {72, 70, 55, 65, 50, 55, 75, 40, 75, 25}, 52, 50, 5, PENT_MIN, {4, 4},
     {{{0, 300, 700, 1000}, {300, 700, 1000, 0}, {500, 1000, 0, 300}, {1000, 300, 500, 0}},
      {{0, 300, 700, 1000}, {1000, 300, 500, 0}, {500, 1000, 0, 300}, {300, 700, 1000, 0}}},
     500, 80, 80, 40, 1},
    {"Riprap", "harmonic series", {50, 40, 45, 50, 40, 45, 60, 55, 65, 30}, 48, 50, 5, {0, 204, 386, 702, 969}, {4, 4},
     {{{0, 386, 702, 204}, {386, 702, 969, 204}, {702, 0, 204, 386}, {0, 386, 702, 969}},
      {{0, 386, 702, 969}, {702, 0, 204, 969}, {386, 702, 969, 204}, {0, 702, 204, 386}}},
     702, 110, 55, 35, 2},
    {"Groundswell", "just pentatonic", {66, 48, 45, 40, 40, 40, 70, 60, 75, 20}, 45, 49, 5, {0, 204, 386, 702, 884},
     {4, 4},
     {{{0, 386, 702, 204}, {884, 0, 386, 702}, {702, 884, 204, 386}, {204, 702, 884, 0}},
      {{884, 0, 386, 702}, {0, 386, 702, 204}, {204, 702, 884, 0}, {702, 884, 204, 386}}},
     702, 140, 50, 50, 3},
    {"Neap", "Lydian pentatonic", {25, 35, 45, 30, 50, 55, 45, 55, 60, 50}, 53, 52, 5, {0, 200, 400, 600, 900}, {4, 4},
     {{{0, 400, 900, 200}, {200, 600, 900, 400}, {900, 0, 400, 200}, {200, 600, 900, 0}},
      {{900, 0, 400, 200}, {0, 400, 900, 200}, {200, 600, 900, 400}, {0, 400, 900, 600}}},
     700, 100, 20, 75, 4},
    {"Cormorant", "minor pentatonic", {48, 50, 50, 50, 50, 45, 60, 55, 65, 40}, 55, 51, 5, PENT_MIN, {4, 4},
     {{{0, 300, 700, 1000}, {300, 700, 1000, 0}, {500, 1000, 0, 700}, {1000, 300, 500, 0}},
      {{300, 700, 1000, 0}, {0, 300, 700, 1000}, {1000, 300, 500, 0}, {500, 1000, 0, 300}}},
     500, 90, 55, 55, 5},
    {"Blowhole", "suspended pentatonic", {60, 62, 60, 60, 55, 60, 65, 40, 70, 45}, 57, 50, 5,
     {0, 200, 500, 700, 1000}, {4, 4},
     {{{0, 500, 700, 200}, {1000, 200, 500, 700}, {700, 1000, 0, 500}, {500, 700, 1000, 200}},
      {{1000, 200, 500, 700}, {0, 500, 700, 200}, {500, 700, 1000, 200}, {700, 1000, 0, 500}}},
     500, 70, 65, 45, 6},
    {"Mooring Ring", "slendro", {40, 40, 50, 40, 50, 40, 55, 65, 65, 15}, 50, 50, 5, {0, 240, 480, 720, 960}, {4, 4},
     {{{0, 240, 720, -1}, {720, 960, 240, -1}, {480, 720, 0, -1}, {960, 240, 720, -1}},
      {{0, 480, 720, -1}, {960, 240, 480, -1}, {720, 960, 240, -1}, {240, 480, 960, -1}}},
     480, 110, 35, 50, 7},
    {"Undertow", "dark pentatonic", {55, 40, 40, 55, 45, 35, 60, 60, 70, 20}, 49, 49, 5, {0, 300, 500, 800, 1000},
     {4, 4},
     {{{800, 0, 300, 1000}, {500, 800, 0, 300}, {300, 500, 1000, 800}, {0, 500, 1000, 300}},
      {{500, 800, 0, 300}, {800, 0, 300, 1000}, {1000, 300, 500, 0}, {0, 300, 500, 1000}}},
     500, 125, 60, 35, 8},
    {"Slipway", "yo pentatonic", {42, 45, 50, 45, 45, 60, 55, 45, 65, 55}, 46, 51, 5, {0, 200, 500, 700, 900}, {4, 4},
     {{{500, 900, 0, 700}, {200, 500, 900, 0}, {700, 0, 200, 500}, {0, 700, 200, 900}},
      {{200, 500, 900, 0}, {500, 900, 0, 700}, {0, 700, 200, 900}, {700, 0, 200, 500}}},
     500, 85, 40, 70, 9},
    {"Spume", "major pentatonic", {52, 74, 60, 55, 60, 62, 55, 40, 80, 50}, 55, 52, 5, PENT_MAJ, {4, 4},
     {{{0, 400, 700, 200}, {700, 900, 200, 400}, {900, 0, 400, 700}, {200, 700, 900, 0}},
      {{900, 0, 400, 700}, {0, 400, 700, 200}, {200, 700, 900, 400}, {700, 900, 200, 400}}},
     500, 75, 70, 80, 10},
    {"Bladderwrack", "just minor", {50, 45, 50, 50, 50, 45, 60, 55, 65, 35}, 47, 50, 5, {0, 316, 498, 702, 1018},
     {4, 4},
     {{{0, 316, 702, 1018}, {316, 702, 1018, 0}, {498, 1018, 0, 702}, {1018, 316, 498, 0}},
      {{316, 702, 1018, 0}, {0, 316, 702, 1018}, {1018, 316, 498, 0}, {498, 1018, 0, 316}}},
     498, 105, 50, 50, 11},
    {"Long Fetch", "dominant pentatonic", {55, 40, 35, 45, 40, 50, 65, 60, 85, 25}, 53, 50, 5,
     {0, 200, 400, 700, 1000}, {4, 4},
     {{{0, 400, 700, 200}, {700, 1000, 200, 0}, {1000, 200, 700, 0}, {0, 700, 1000, 200}},
      {{700, 1000, 200, 0}, {1000, 200, 700, 0}, {0, 400, 700, 200}, {0, 700, 1000, 400}}},
     700, 130, 45, 40, 12},
};
static const preset_t *ps(int i) { return &PRESETS[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return ps(i)->name; }
const char *en_style_scale(int i) { return ps(i)->scale; }
int en_style_tonic(int i) { return ps(i)->tonic; }
int en_style_nset(int i) { return ps(i)->n; }
int en_style_set(int i, int k) { return ps(i)->set[(k % ps(i)->n + ps(i)->n) % ps(i)->n]; }
int en_style_sky(int i) { return ps(i)->sky; }
void en_style_recipe(int i, int16_t *par)
{
    int k;
    for (k = 0; k < P_NSTYLE; k++)
        par[k] = ps(i)->v[k];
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
enum { C_SET, C_STYLE, C_WORLD, C_PLAY, C_SETIN, C_FF, C_EVENT, C_NOTE, C_PANIC };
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
void en_set_in(void) { post(C_SETIN, 0, 0); }
void en_ff(int minutes) { post(C_FF, 0, minutes); }
void en_event(int kind) { post(C_EVENT, kind, 0); }
void en_note(int note, int vel) { post(C_NOTE, note, vel); }
void en_panic(void) { post(C_PANIC, 0, 0); }

/* -------------------------------------------------------------- state --- */
volatile uint8_t en_playing, en_style_i, en_chord_pc, en_chord_q, en_key, en_voices, en_set_i, en_set_n;
volatile float en_sea, en_wind, en_tide, en_gust, en_wave_ph, en_wave_size, en_wave_T = 9.0f, en_gull_x;
volatile int8_t en_wave_dir = 1;
volatile float en_mouth_amp[EN_NMOUTH], en_whis_amp[EN_NWHIS];
volatile int16_t en_mouth_cents[EN_NMOUTH], en_whis_cents[EN_NWHIS];
volatile float en_vu_l, en_vu_r;
volatile uint32_t en_now_ms, en_quiet_ms, en_notes_played, en_chords, en_gull_ms;
#ifdef EN_HOST
void (*en_dbg_note)(uint32_t ms, int cents, float vel, int role, int pipe);
void (*en_dbg_chord)(uint32_t ms, const int16_t *tones, int n, int key_cents);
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
static inline float ctof(float cents) { return 440.0f * fm_exp2f((cents - 6900.0f) * (1.0f / 1200.0f)); }
static inline float onepole(float fc) { return 1.0f - fm_expf(-FM_TWO_PI * fc / EN_SR); }
static float smooth01(float x)
{
    x = fm_clampf(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

#define BLK 64
static float bufl[BLK], bufr[BLK], rvin[BLK];
static float g_pipes, g_waves, g_wind, g_air;    /* the mix, as gains */
static float seaf, windf;                        /* the sea state and the wind, finely */

/* ----------------------------------------------------------- the harmony --- */
static int16_t ch_t[4];                          /* the chord's tones: cents above the tonic, mod 1200, root first */
static int ch_n;
static int mouth_c[EN_NMOUTH], whis_c[EN_NWHIS]; /* the pipes' notes: cents above MIDI 0 */
static int key_off(void) { return W.key ? ps(style_i)->near : 0; }
static int rel_of(int cents) { return ((cents - ps(style_i)->tonic * 100) % 1200 + 1200) % 1200; }
static int tone_of(int cents)                    /* a tone of the chord? which (0 the root), else -1 */
{
    int k, rel = rel_of(cents);
    for (k = 0; k < ch_n; k++) {
        int d = rel - ch_t[k];
        d = d < 0 ? -d : d;
        if (d < 30 || d > 1170)
            return k;
    }
    return -1;
}

static void sort_i(int *a, int n)
{
    int i, j;
    for (i = 1; i < n; i++)
        for (j = i; j > 0 && a[j] < a[j - 1]; j--) {
            int x = a[j];
            a[j] = a[j - 1];
            a[j - 1] = x;
        }
}

/* the pipes to the chord: the deep pipe on its root under the lowest chord pipe; the chord pipes its tones going up
 * from there, each at least a whole tone and a bit over the one below; the small pipes the set, higher up */
static void tune(void)
{
    const preset_t *p = ps(style_i);
    int base = p->tonic * 100, lo = p->lo * 100, cand[24], nc = 0, o, k, m, prev, c;
    const int16_t *t = p->ch[W.path][W.chord % p->nch[W.path]];
    ch_n = 0;
    for (k = 0; k < 4 && t[k] >= 0; k++)
        ch_t[ch_n++] = (int16_t)((t[k] + key_off()) % 1200);
    c = base + ch_t[0];                          /* the deep pipe */
    while (c >= lo - 100)
        c -= 1200;
    while (c < lo - 1300)
        c += 1200;
    mouth_c[0] = c;
    for (o = -2; o <= 3; o++)
        for (k = 0; k < ch_n; k++) {
            int v = base + ch_t[k] + 1200 * o;
            if (v >= lo && nc < 24)
                cand[nc++] = v;
        }
    sort_i(cand, nc);
    prev = -100000;
    m = 1;
    for (k = 0; k < nc && m < EN_NMOUTH; k++)   /* (a whole tone apart only an octave up: low, wider) */
        if (cand[k] - prev >= (cand[k] >= lo + 1000 ? 190 : 290)) {
            mouth_c[m++] = cand[k];
            prev = cand[k];
        }
    while (m < EN_NMOUTH) {                      /* (a set too small for the row: the octave over) */
        mouth_c[m] = mouth_c[m - 4 > 0 ? m - 4 : 1] + 1200;
        m++;
    }
    nc = 0;                                      /* the small pipes: the set from a ninth over the chord pipes' foot */
    for (o = 0; o <= 3; o++)
        for (k = 0; k < p->n; k++) {
            int v = base + (p->set[k] + key_off()) % 1200 + 1200 * o;
            if (v >= lo + 1400 && nc < 24)
                cand[nc++] = v;
        }
    sort_i(cand, nc);
    for (k = 0; k < EN_NWHIS; k++)
        whis_c[k] = cand[k < nc ? k : nc - 1];
    for (k = 0; k < EN_NMOUTH; k++)
        en_mouth_cents[k] = (int16_t)(mouth_c[k] - base);
    for (k = 0; k < EN_NWHIS; k++)
        en_whis_cents[k] = (int16_t)(whis_c[k] - base);
    en_chord_pc = (uint8_t)en_cents_pc(base + ch_t[0]);
    en_chord_q = 2;
    for (k = 1; k < ch_n; k++) {
        int iv = ((ch_t[k] - ch_t[0]) % 1200 + 1200) % 1200;
        if (iv >= 370 && iv <= 410)
            en_chord_q = 0;
        else if (iv >= 260 && iv <= 330 && en_chord_q != 0)
            en_chord_q = 1;
    }
    en_key = W.key;
#ifdef EN_HOST
    if (en_dbg_chord)
        en_dbg_chord(en_now_ms, ch_t, ch_n, key_off());
#endif
}

/* ------------------------------------------------------------- the voices --- */
/* A pipe's breath: the pipe's note and a twin a hair apart (the air's unsteadiness), a little of the octave and the
 * twelfth (more as the air pushes harder), and the breath itself (noise through a resonance on the note). Its level
 * swells in, holds while the wave's air pushes, and sighs away; a hair sharp at the height of the push. The small
 * pipes (the wind's) are purer and airier, with a slow vibrato fading in. */
enum { K_PIPE, K_WHIS, K_KEY };
#define NVO 14
typedef struct {
    float ph, phb, inc, incb, inc0;
    float t, rise, hold, fall, lvl, a_prev, e;   /* the envelope: seconds in; its shape; its level; now */
    float h2, h3, tw, br;
    float y1, y2, rc, rr2, rg;
    float vib, vibk;
    float gl, gr, send;
    int16_t cents;
    uint8_t on, kind, pipe, held;
} vo_t;
static vo_t vo[NVO];

static vo_t *vo_get(void)
{
    int i;
    vo_t *v = &vo[0];
    float lo = 1e9f;
    for (i = 0; i < NVO; i++)
        if (!vo[i].on)
            return &vo[i];
    for (i = 0; i < NVO; i++) {                  /* (all busy: the quietest, falling away) */
        float a = vo[i].lvl * vo[i].e + (vo[i].t < vo[i].rise + vo[i].hold ? 1.0f : 0.0f);
        if (a < lo) {
            lo = a;
            v = &vo[i];
        }
    }
    return v;
}

/* a breath: kind K_*, its note (cents above MIDI 0), level, the envelope's times (s), the pipe (its place) */
static vo_t *breathe(int kind, int cents, float lvl, float rise, float hold, float fall, int pipe, int role)
{
    vo_t *v = vo_get();
    float f = ctof((float)cents), w, r, bw, x, tone = pf(P_TONE), breath = pf(P_BREATH), width = pf(P_WIDTH);
    uint32_t h = xs(&rng);
    v->on = 1;
    v->kind = (uint8_t)kind;
    v->pipe = (uint8_t)pipe;
    v->held = kind == K_KEY;
    v->cents = (int16_t)cents;
    v->t = 0.0f;
    v->rise = fm_maxf(rise, 0.05f);
    v->hold = hold;
    v->fall = fm_maxf(fall, 0.1f);
    v->lvl = lvl;
    v->a_prev = 0.0f;
    v->e = 0.0f;
    v->inc0 = f / EN_SR;
    v->inc = v->inc0;
    v->incb = (f + (kind == K_WHIS ? 0.25f : 0.45f + 0.5f * (float)(h & 255u) / 255.0f)) / EN_SR;
    v->tw = kind == K_WHIS ? 0.12f : 0.32f;
    if (kind == K_WHIS) {
        v->h2 = 0.04f + 0.06f * tone;
        v->h3 = 0.0f;
        v->br = 0.30f + 0.55f * breath;
    } else {
        float hi = fm_clampf(((float)cents - 6000.0f) / 1800.0f, 0.0f, 1.0f);   /* (the high pipes thinner) */
        v->h2 = (0.12f + 0.26f * tone) * (1.0f - 0.5f * hi);
        v->h3 = (0.04f + 0.16f * tone) * (1.0f - 0.7f * hi);
        v->br = 0.12f + 0.5f * breath;
    }
    if (f * 3.0f > 15000.0f)
        v->h3 = 0.0f;
    if (f * 2.0f > 15000.0f)
        v->h2 = 0.0f;
    /* the breath's resonance: a band on the note, a little wider in a breathier pipe */
    bw = f * (0.035f + 0.05f * breath) + 8.0f;
    r = fm_expf(-FM_PI * bw / EN_SR);
    w = FM_TWO_PI * f / EN_SR;
    v->rc = 2.0f * r * fm_cosf(w);
    v->rr2 = r * r;
    v->rg = fm_sinf(w) * fm_sqrtf(2.0f * (1.0f - r * r)) * 1.7f;
    v->y1 = v->y2 = 0.0f;
    v->vib = 0.0f;
    v->vibk = (4.6f + 0.8f * (float)(h >> 8 & 255u) / 255.0f) * (float)BLK / EN_SR;
    x = kind == K_WHIS ? (float)pipe / (float)(EN_NWHIS - 1) : (float)pipe / (float)(EN_NMOUTH - 1);
    x = (x * 2.0f - 1.0f) * (0.1f + 0.85f * width);
    v->gl = 0.85f * (1.0f - 0.7f * x);
    v->gr = 0.85f * (1.0f + 0.7f * x);
    v->send = kind == K_WHIS ? 0.75f : 0.45f;
    en_notes_played++;
    DBG_NOTE(cents, lvl, role, pipe);
    (void)role;
    return v;
}

/* the envelope at t seconds: a soft swell in (an S), held, a sigh away (an S down, a long tail) */
static float env_at(const vo_t *v, float t)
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
    return u * u * (0.4f + 0.6f * u);
}

/* ---- things to come: a short queue, in samples */
enum { Q_PIPE, Q_WHIS, Q_GULL };
#define NPEND 40
static struct {
    int32_t wait;
    float a, b, c, d;
    int16_t cents;
    uint8_t type, idx, role, used;
} pend[NPEND];
static void later(float sec, int type, int idx, int cents, float a, float b, float c, float d, int role)
{
    int i;
    for (i = 0; i < NPEND; i++)
        if (!pend[i].used) {
            pend[i].used = 1;
            pend[i].wait = (int32_t)(sec * EN_SR);
            pend[i].type = (uint8_t)type;
            pend[i].idx = (uint8_t)idx;
            pend[i].cents = (int16_t)cents;
            pend[i].a = a, pend[i].b = b, pend[i].c = c, pend[i].d = d;
            pend[i].role = (uint8_t)role;
            return;
        }
}

/* ------------------------------------------------------------- the waves --- */
static struct {
    float t, T, size;                            /* seconds into this wave, its period, its size */
    int dir, set_i, set_n, top, guard, forced;   /* the way it runs; its place in the set; the line's top pipe */
    int mel_on, call, ans, prev_mel;             /* the wind's phrase this set */
} wv;
static float gust_t = -1.0f, gust_pk, gust_len, gust_wait = 10.0f;

static float period_s(void)
{
    return (float)ps(style_i)->period * 0.1f * fm_exp2f((0.5f - pf(P_PACE)) * 0.9f);
}

/* the chord moves on (once a set): along the path the sea picks; at high water the near key, at low water home */
static void chord_next(void)
{
    const preset_t *p = ps(style_i);
    float tl = en_tide;
    int path = seaf > 0.56f ? 1 : seaf < 0.40f ? 0 : W.path;
    int key = tl > 0.56f ? 1 : tl < 0.44f ? 0 : W.key;
    if (key != W.key) {                          /* a new key: from its home chord, after a breath of quiet */
        W.key = (uint8_t)key;
        W.path = (uint8_t)path;
        W.chord = 0;
        wv.guard = 1;
        DBG_EVENT(EV_NONE, key ? "the tide brings the near key" : "the tide brings the home key");
    } else {
        if (path != W.path)
            W.path = (uint8_t)path;
        if (frand() < 0.82f)                     /* (now and then a chord holds for a second set) */
            W.chord = (uint8_t)((W.chord + 1) % p->nch[W.path]);
        else
            W.chord = (uint8_t)(W.chord % p->nch[W.path]);
    }
    {                                            /* the line carries on: the top pipe nearest the old top note */
        int old = wv.top >= 1 ? mouth_c[wv.top] : 0, k, best = 5, bd = 1 << 30;
        tune();
        for (k = 1; k < EN_NMOUTH && old; k++) {
            int d = mouth_c[k] - old;
            d = d < 0 ? -d : d;
            if (d < bd) {
                bd = d;
                best = k;
            }
        }
        wv.top = best;
    }
    en_chords++;
}

/* the motifs the wind plays across the small pipes: steps over them (they are the set, low to high), each with its
 * beats; the first note of a call is a chord tone near the last note, an answer ends on a chord tone */
typedef struct {
    int8_t step[4];
    uint8_t beats[4];
    uint8_t n;
} mot_t;
static const mot_t CALL[] = {
    {{0, 1, 0, 0}, {2, 1, 3, 0}, 3}, {{0, 1, 2, 0}, {1, 1, 4, 0}, 3}, {{0, -1, -2, 0}, {2, 1, 3, 0}, 3},
    {{0, 1, 0, 0}, {3, 3, 0, 0}, 2}, {{0, 2, 1, 0}, {1, 2, 3, 0}, 3}, {{0, 1, 2, 1}, {1, 1, 1, 3}, 4},
    {{0, -1, 0, 0}, {2, 4, 0, 0}, 2},
};
static const mot_t ANSWER[] = {
    {{0, -1, -2, 0}, {1, 1, 4, 0}, 3}, {{0, 1, 0, 0}, {2, 1, 3, 0}, 3}, {{0, -1, 0, 0}, {3, 3, 0, 0}, 2},
    {{0, 0, 0, 0}, {5, 0, 0, 0}, 1}, {{0, 1, -1, 0}, {1, 1, 4, 0}, 3}, {{0, -1, -1, -2}, {1, 1, 1, 3}, 4},
};
#define NCALL (int)(sizeof CALL / sizeof CALL[0])
#define NANS (int)(sizeof ANSWER / sizeof ANSWER[0])

static int near_tone(int cents, int home)        /* the small pipe nearest cents on a chord tone (home: root or 3rd) */
{
    int k, best = -1, bd = 1 << 30;
    for (k = 0; k < EN_NWHIS; k++) {
        int to = tone_of(whis_c[k]), d = whis_c[k] - cents;
        d = d < 0 ? -d : d;
        if (to < 0 || (home && to >= 2))
            continue;
        if (d < bd) {
            bd = d;
            best = k;
        }
    }
    return best;
}

/* the wind's phrase in the lull after this wave's crest: a call or an answer, from a chord tone near the last note */
static void phrase(int answer, int last, float t0, float beat)
{
    const mot_t *m = answer ? &ANSWER[last ? (wv.ans + 2) % NANS : wv.ans] : &CALL[wv.call];
    float lvl = 0.07f * (0.55f + 0.6f * fm_minf(windf * 1.4f, 1.0f)), t = t0;
    int target = wv.prev_mel ? wv.prev_mel : whis_c[EN_NWHIS / 2 - 1], a, i, idx = 0;
    if (!answer && last)
        target += 400;
    DBG_EVENT(EV_NONE, answer ? "the wind answers" : "the wind calls");                           /* (the second call a little higher) */
    a = near_tone(target, 0);
    if (a < 0)
        return;
    for (i = 0; i < m->n; i++) {
        float len;
        idx = a + m->step[i];
        idx = idx < 0 ? -idx : idx >= EN_NWHIS ? 2 * (EN_NWHIS - 1) - idx : idx;
        idx = idx < 0 ? 0 : idx >= EN_NWHIS ? EN_NWHIS - 1 : idx;
        if (i == m->n - 1 && answer) {           /* an answer ends on a chord tone (the last one, at home) */
            int e = near_tone(whis_c[idx], last);
            if (e >= 0)
                idx = e;
        }
        len = beat * (float)m->beats[i];
        later(t, Q_WHIS, idx, whis_c[idx], lvl * (i == 0 ? 1.0f : 0.9f) * (0.94f + 0.12f * frand()),
              fm_minf(0.35f, len * 0.4f), fm_maxf(len - 0.3f, 0.1f), 0.9f + 0.4f * frand(), R_MEL);
        t += len;
    }
    wv.prev_mel = whis_c[idx];
}

/* a wave arrives: its size from the sea and its place in the set; the pipes it blows, one after another along the
 * row the way it runs; the line's top pipe a step on; the wind's phrase in the lull after it */
static void wave_start(void)
{
    const preset_t *p = ps(style_i);
    float base, fac, size, stagger, rise, hold, fall, T;
    int n, nmax, k, lo, bass, order[EN_NMOUTH], nm = 0, big, pos;
    wv.t = 0.0f;
    T = period_s() * (0.86f + 0.28f * frand());
    wv.T = T;
    W.waves++;
    if (++wv.set_i >= wv.set_n) {                /* a new set: the chord moves on */
        wv.set_i = 0;
        wv.set_n = 6 + irand(3);
        chord_next();
        wv.mel_on = windf > 0.12f && frand() * 100.0f < (float)p->mel * fm_clampf(0.15f + 1.5f * windf, 0.0f, 1.3f);
        wv.call = irand(NCALL);
        wv.ans = irand(NANS);
    }
    if (wv.forced) {                             /* EDIT: the set now */
        wv.set_i = wv.set_n - 3 > wv.set_i ? wv.set_n - 3 : wv.set_i;
        wv.forced = 0;
    }
    pos = wv.set_i - (wv.set_n - 3);             /* 0, 1, 2: the set's three big waves */
    big = pos >= 0;
    base = 0.22f + 0.78f * seaf;
    fac = big ? (pos == 1 ? 1.32f : pos == 0 ? 1.12f : 1.18f) : 0.62f + 0.22f * frand();
    size = fm_clampf(base * fac * (0.9f + 0.2f * frand()), 0.05f, 1.3f);
    wv.size = size;
    if (frand() < 0.15f)                         /* the waves come in mostly the same way, now and then the other */
        wv.dir = -wv.dir;
    en_wave_T = T;
    en_wave_size = size;
    en_wave_dir = (int8_t)wv.dir;
    en_set_i = (uint8_t)wv.set_i;
    en_set_n = (uint8_t)wv.set_n;
    DBG_EVENT(EV_NONE, big ? "wave (the set)" : "wave");
    if (wv.guard) {                              /* a new key: this wave sounds no pipes while the old ones ring */
        int i, ringing = 0;
        for (i = 0; i < NVO; i++)
            if (vo[i].on && vo[i].lvl * vo[i].e > 0.002f)
                ringing = 1;
        if (ringing)
            return;
        wv.guard = 0;
    }
    /* the pipes: how many by the size (Reach the most); the deep pipe under a big one */
    nmax = reach_n(par[P_REACH]);
    n = (int)(0.55f + size * (float)nmax * 0.82f);
    n = n < 1 ? 1 : n > nmax ? nmax : n;
    bass = size > 0.62f && nmax >= 3;
    /* the line: up toward the set's crest, down after it, a step at most */
    {
        float r = frand();
        int d = big ? (pos < 2 ? 1 : -1) : r < 0.32f ? 1 : r < 0.6f ? -1 : 0;
        if (wv.set_i == 0)
            d = r < 0.5f ? -1 : 0;
        wv.top += d;
    }
    lo = 1;
    if (wv.top < n)
        wv.top = n;
    if (wv.top > EN_NMOUTH - 1)
        wv.top = EN_NMOUTH - 1;
    if (wv.top < 3 + (big ? 1 : 0))              /* (not down in the mud) */
        wv.top = 3 + (big ? 1 : 0);
    lo = wv.top - n + 1;
    if (lo < 1)
        lo = 1;
    for (k = lo; k <= wv.top; k++)
        if (!bass || mouth_c[k] - mouth_c[0] >= 500)
            order[nm++] = k;
    if (bass)
        order[nm++] = 0;
    sort_i(order, nm);
    /* along the row, the way the wave runs */
    stagger = (0.16f + 0.22f * frand()) * (1.25f - 0.35f * fm_minf(size, 1.0f));
    rise = T * (0.24f + 0.06f * frand()) * (0.85f + 0.3f * (1.0f - pf(P_PACE)));
    hold = T * (0.06f + 0.05f * size);
    fall = T * (0.36f + 0.1f * frand());
    for (k = 0; k < nm; k++) {
        int m = wv.dir > 0 ? order[k] : order[nm - 1 - k];
        float lv = 0.105f * (0.62f + 0.42f * fm_minf(size, 1.1f)) * fm_powf((float)nm, -0.28f) * (1.16f - 0.32f * seaf), d;
        if (m == 0)
            lv *= 1.25f;                         /* the deep pipe: a groan under the chord */
        else if (m == wv.top)
            lv *= 1.08f;                         /* the line's note, a little out */
        else
            lv *= 0.9f + 0.15f * frand();
        lv *= 1.0f - 0.25f * fm_clampf(((float)mouth_c[m] - 6600.0f) / 1500.0f, 0.0f, 1.0f);
        d = (float)k * stagger;
        later(d, Q_PIPE, m, mouth_c[m], lv, rise * (0.9f + 0.2f * frand()), hold, fall * (m == 0 ? 1.25f : 1.0f),
              m == 0 ? R_BASS : R_PIPE);
    }
    /* the wind across the small pipes, in the lull after the crest */
    if (wv.mel_on && !big && wv.set_i >= 1) {
        int ph = wv.set_i - 1, nsmall = wv.set_n - 3 - 1;   /* the small waves after the first */
        float beat = T * 0.115f;
        if (ph < nsmall)
            phrase(ph & 1, ph >= 2, T * 0.42f, beat);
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
    w->rng = en_hash(0x57524731u, (uint32_t)style);
    w->sea = w->sea_to = (uint16_t)(p->v[P_SWELL] * 10);
    w->wind = w->wind_to = (uint16_t)(p->v[P_BREEZE] * 10);
    w->wx_left = (uint16_t)(15 + wrand(w, 25));
    w->tide = (uint16_t)(wrand(w, (int)EN_TIDE_MIN));
    w->key = (uint8_t)(fm_cosf(FM_TWO_PI * (float)w->tide / (float)EN_TIDE_MIN) > 0.0f);   /* (the tide's key) */
}
int en_world_valid(const en_world_t *w, int style)
{
    const preset_t *p = ps(style);
    return w->magic == EN_WORLD_MAGIC && w->style == style && w->sea <= 1000 && w->sea_to <= 1000 &&
           w->wind <= 1000 && w->wind_to <= 1000 && w->tide < EN_TIDE_MIN && w->path < 2 && w->key < 2 &&
           w->chord < p->nch[w->path];
}

static int ff_on;
static int32_t sec_left;
static int sec_n;

static float tide_level(void)
{
    return 0.5f + 0.5f * fm_cosf(FM_TWO_PI * (float)W.tide / (float)EN_TIDE_MIN);
}

static void blow(void)
{
    W.blow_left = (uint8_t)(8 + wrand(&W, 14));
    W.calm_left = 0;
    W.blows++;
    DBG_EVENT(EV_BLOW, "a blow");
}
static void calm(void)
{
    W.calm_left = (uint8_t)(10 + wrand(&W, 16));
    W.blow_left = 0;
    W.calms++;
    DBG_EVENT(EV_CALM, "a flat calm");
}

/* a minute of weather: the tide; now and then the weather turns (a new heading for the sea and the wind, round the
 * knobs, as far as Weather lets it); a blow or a flat calm */
static void world_minute(void)
{
    const preset_t *p = ps(style_i);
    float wx = pf(P_WEATHER);
    W.minutes++;
    W.tide = (uint16_t)((W.tide + 1u) % EN_TIDE_MIN);
    en_tide = tide_level();
    if (W.wx_left)
        W.wx_left--;
    if (!W.wx_left) {
        float d = (wfrand(&W) * 2.0f - 1.0f) * (0.08f + 0.42f * wx);
        float s = fm_clampf(pf(P_SWELL) + d, 0.03f, 0.95f);
        float b = fm_clampf(pf(P_BREEZE) + 0.6f * d + (wfrand(&W) - 0.5f) * 0.4f * wx, 0.03f, 0.95f);
        W.sea_to = (uint16_t)(s * 1000.0f);
        W.wind_to = (uint16_t)(b * 1000.0f);
        W.wx_left = (uint16_t)(12 + wrand(&W, 30));
    }
    if (W.blow_left) {
        if (!--W.blow_left)
            DBG_EVENT(EV_NONE, "the blow eases");
    } else if (W.calm_left) {
        if (!--W.calm_left)
            DBG_EVENT(EV_NONE, "the calm ends");
    } else if (wx > 0.0f) {                      /* a blow: a few a day in a rough place; a calm in a quiet one */
        float r = wfrand(&W), pb = (float)p->climate * wx * (1.0f / 9000.0f), pc = (float)(100 - p->climate) * wx * (1.0f / 11000.0f);
        if (r < pb)
            blow();
        else if (r < pb + pc)
            calm();
    }
}

/* a second: the sea and the wind ease toward where they head (a blow's or a calm's first) */
static void world_second(void)
{
    float st = (float)W.sea_to * 0.001f, wt = (float)W.wind_to * 0.001f, ks = 1.0f / 200.0f, kw = 1.0f / 70.0f;
    if (W.blow_left) {
        st = fm_maxf(st, 0.88f);
        wt = fm_maxf(wt, 0.85f);
        ks = 1.0f / 120.0f;
        kw = 1.0f / 40.0f;
    } else if (W.calm_left) {
        st = 0.05f;
        wt = fm_minf(wt, 0.08f);
    }
    seaf += (st - seaf) * ks;
    windf += (wt - windf) * kw;
    W.sea = (uint16_t)(fm_clampf(seaf, 0.0f, 1.0f) * 1000.0f);
    W.wind = (uint16_t)(fm_clampf(windf, 0.0f, 1.0f) * 1000.0f);
    en_sea = seaf;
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

/* gusts: a few a minute as it blows, a swell and a fall of the wind over seconds */
static void gusts(float dt)
{
    float e = 0.0f;
    gust_wait -= dt;
    if (gust_wait <= 0.0f && gust_t < 0.0f) {
        gust_t = 0.0f;
        gust_pk = (0.3f + 0.7f * frand()) * (0.4f + 0.8f * windf);
        gust_len = 3.0f + 6.0f * frand();
        gust_wait = (6.0f + 30.0f * frand()) * (1.4f - windf);
    }
    if (gust_t >= 0.0f) {
        float u = gust_t / gust_len;
        e = u < 0.3f ? smooth01(u / 0.3f) : 1.0f - smooth01((u - 0.3f) / 0.7f);
        gust_t += dt;
        if (gust_t > gust_len)
            gust_t = -1.0f;
    }
    en_gust = e * gust_pk;
}

/* gulls far off: now and then one calls, two to five cries along a falling glide */
static struct {
    float ph, inc, dinc, amp, env, envk, pan, lp1, lp2;
    int left;
    float gap, next;
} gl;
static float gull_wait = 20.0f;
static void gull_cry(void)
{
    float f = (1150.0f + 500.0f * frand());
    gl.inc = f * 1.22f / EN_SR;
    gl.dinc = -(f * 0.42f / EN_SR) / (0.30f * EN_SR);
    gl.env = 1.0f;
    gl.envk = fm_expf(-1.0f / (0.11f * EN_SR));
}
static void gulls(float dt)
{
    if (gl.left > 0) {
        gl.next -= dt;
        if (gl.next <= 0.0f) {
            gull_cry();
            gl.left--;
            gl.next = gl.gap * (0.9f + 0.25f * frand());
        }
        return;
    }
    if (!pf(P_GULLS))
        return;
    gull_wait -= dt;
    if (gull_wait <= 0.0f) {
        gl.left = 2 + irand(4);
        gl.gap = 0.32f + 0.18f * frand();
        gl.next = 0.0f;
        gl.amp = 0.5f + 0.5f * frand();
        gl.pan = frand() * 2.0f - 1.0f;
        en_gull_x = gl.pan;
        en_gull_ms = en_now_ms ? en_now_ms : 1u;
        gull_wait = (15.0f + 70.0f * frand()) / (0.2f + 1.6f * pf(P_GULLS)) * (0.7f + 0.8f * seaf);
        DBG_EVENT(EV_GULL, "gulls");
    }
}

static void world_take(void)                     /* after a new world: its derived state */
{
    int i;
    seaf = (float)W.sea * 0.001f;
    windf = (float)W.wind * 0.001f;
    en_sea = seaf;
    en_wind = windf;
    en_tide = tide_level();
    for (i = 0; i < NVO; i++)
        vo[i].on = 0;
    for (i = 0; i < NPEND; i++)
        pend[i].used = 0;
    wv.t = 0.0f;
    wv.T = 1.5f;                                 /* the first wave soon */
    wv.set_n = 7;
    wv.set_i = 1;
    wv.dir = 1;
    wv.top = 5;
    wv.guard = 0;
    wv.mel_on = 0;
    wv.prev_mel = 0;
    tune();
    world_publish();
}

/* a key: blow the pipe whose note is nearest, while it is held */
static uint8_t key_v[128];
static void key(int note, int vel)
{
    int k, best = 0, kind = K_PIPE, bd = 1 << 30;
    note &= 127;
    if (!vel) {
        if (key_v[note]) {                       /* let go: it sighs away from where it is */
            vo_t *v = &vo[key_v[note] - 1];
            if (v->on && v->held) {
                v->lvl *= env_at(v, v->t);
                v->held = 0;
                v->hold = 0.0f;
                v->t = v->rise;
            }
            key_v[note] = 0;
        }
        return;
    }
    if (par[P_TOUCH] == 0)
        return;
    for (k = 0; k < EN_NMOUTH; k++) {
        int d = mouth_c[k] - note * 100;
        d = d < 0 ? -d : d;
        if (d < bd) {
            bd = d;
            best = k;
        }
    }
    for (k = 0; k < EN_NWHIS; k++) {
        int d = whis_c[k] - note * 100;
        d = d < 0 ? -d : d;
        if (d < bd) {
            bd = d;
            best = k;
            kind = K_WHIS;
        }
    }
    if (key_v[note])
        key(note, 0);
    {
        vo_t *v = breathe(kind == K_WHIS ? K_WHIS : K_KEY, kind == K_WHIS ? whis_c[best] : mouth_c[best],
                          (0.05f + 0.09f * pf(P_TOUCH)) * (0.6f + 0.4f * (float)vel / 127.0f), 0.45f, 0.0f, 1.4f, best,
                          R_KEY);
        v->held = 1;
        key_v[note] = (uint8_t)(v - vo + 1);
    }
}

/* -------------------------------------------------------------- spaces --- */
/* the air: four delay lines, a Householder mix, damped; three diffusers before (stone walls, open water) */
#define RV0 1693
#define RV1 2087
#define RV2 2621
#define RV3 3229
#define AP0 307
#define AP1 461
#define AP2 659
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
    for (i = 0; i < NVO; i++)
        vo[i].on = 0;
    for (i = 0; i < NPEND; i++)
        pend[i].used = 0;
    for (i = 0; i < 128; i++)
        key_v[i] = 0;
    gl.left = 0;
    gl.env = 0.0f;
}

static float play_g;                             /* the place, fading in and out with PLAY */
static void play_on(int on)
{
    if (on && !en_playing) {
        en_playing = 1;
        wv.t = 0.0f;
        wv.T = 1.2f;
    } else if (!on && en_playing) {              /* resting: no new breaths; what sounds, sighs away */
        int i;
        en_playing = 0;
        for (i = 0; i < NPEND; i++)
            pend[i].used = 0;
    }
}

static void ff(int minutes)
{
    int m, s;
    ff_on = 1;
    for (m = 0; m < NPEND; m++)                  /* (what was to come is gone) */
        pend[m].used = 0;
    for (m = 0; m < minutes; m++) {
        for (s = 0; s < 60; s++)
            world_second();
        if (m % 2 == 0)                          /* (a set every two minutes or so: the chord moves on) */
            chord_next();
    }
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
        case C_SETIN:
            if (!en_playing)
                play_on(1);
            wv.forced = 1;
            if (wv.T - wv.t > 2.5f)              /* (the set's first wave comes in a moment) */
                wv.T = wv.t + 2.5f;
            DBG_EVENT(EV_SET, "a set rolls in");
            break;
        case C_FF: ff(b); break;
        case C_EVENT:
            if (a == EV_BLOW)
                blow();
            else if (a == EV_CALM)
                calm();
            else if (a == EV_SET) {
                wv.forced = 1;
                if (wv.T - wv.t > 2.5f)
                    wv.T = wv.t + 2.5f;
            } else if (a == EV_GULL)
                gull_wait = 0.0f;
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
    gust_t = -1.0f;
    gust_wait = 10.0f;
    gull_wait = 20.0f;
    en_world_fresh(0, &W);
    world_take();
}

/* the pipes and the small pipes: each voice's envelope a block, its sound a sample */
static void render_voices(uint32_t n)
{
    int i, voices = 0;
    uint32_t j;
    float dt = (float)n / EN_SR, g = g_pipes, inv = 1.0f / (float)n;
    float mo[EN_NMOUTH], wh[EN_NWHIS];
    for (i = 0; i < EN_NMOUTH; i++)
        mo[i] = 0.0f;
    for (i = 0; i < EN_NWHIS; i++)
        wh[i] = 0.0f;
    for (i = 0; i < NVO; i++) {
        vo_t *v = &vo[i];
        float a0, a1, da, e, ph, phb, inc, incb, h2, h3, tw, y1, y2, rc, rr2, rg, gl0, gr0, sd, b0;
        if (!v->on)
            continue;
        v->t += dt;
        e = env_at(v, v->t);
        if (!v->held && v->t > v->rise + v->hold + v->fall) {
            v->on = 0;
            continue;
        }
        voices++;
        v->e = e;
        if (v->kind == K_WHIS) {
            float vd = 0.0028f * fm_clampf((v->t - 0.4f) * 0.8f, 0.0f, 1.0f);   /* the vibrato, fading in */
            v->vib = wrap1(v->vib + v->vibk);
            v->inc = v->inc0 * (1.0f + vd * sn(v->vib) + 0.0012f * en_gust);
            if (v->pipe < EN_NWHIS)
                wh[v->pipe] = fm_maxf(wh[v->pipe], e * fm_minf(v->lvl * 16.0f, 1.0f));
        } else {
            v->inc = v->inc0 * (1.0f + 0.0035f * e);   /* pushed harder, a hair sharp */
            if (v->pipe < EN_NMOUTH)
                mo[v->pipe] = fm_maxf(mo[v->pipe], e * fm_minf(v->lvl * 10.0f, 1.0f));
        }
        a0 = v->a_prev;
        a1 = v->lvl * e * g;
        v->a_prev = a1;
        if (a0 < 1e-6f && a1 < 1e-6f)
            continue;
        da = (a1 - a0) * inv;
        /* the breath: strongest as the air starts and as it fades; the tone, at the push's height */
        b0 = v->br * (0.55f + 0.9f * (1.0f - e));
        ph = v->ph, phb = v->phb, inc = v->inc, incb = v->incb + (v->inc - v->inc0);
        h2 = v->h2 * (0.45f + 0.55f * e), h3 = v->h3 * (0.3f + 0.7f * e), tw = v->tw;
        y1 = v->y1, y2 = v->y2, rc = v->rc, rr2 = v->rr2, rg = v->rg;
        gl0 = v->gl, gr0 = v->gr, sd = v->send;
        if (h3 > 0.0f) {
            for (j = 0; j < n; j++) {
                float ph2, ph3, s, y = rc * y1 - rr2 * y2 + rg * noise(&nrng);
                y2 = y1;
                y1 = y;
                ph = wrap1(ph + inc);
                phb = wrap1(phb + incb);
                ph2 = ph + ph;
                ph2 = ph2 >= 1.0f ? ph2 - 1.0f : ph2;
                ph3 = ph2 + ph;
                ph3 = ph3 >= 1.0f ? ph3 - 1.0f : ph3;
                s = (sn(ph) + tw * sn(phb) + h2 * sn(ph2) + h3 * sn(ph3) + b0 * y) * a0;
                bufl[j] += s * gl0;
                bufr[j] += s * gr0;
                rvin[j] += s * sd;
                a0 += da;
            }
        } else {
            for (j = 0; j < n; j++) {
                float ph2, s, y = rc * y1 - rr2 * y2 + rg * noise(&nrng);
                y2 = y1;
                y1 = y;
                ph = wrap1(ph + inc);
                phb = wrap1(phb + incb);
                ph2 = ph + ph;
                ph2 = ph2 >= 1.0f ? ph2 - 1.0f : ph2;
                s = (sn(ph) + tw * sn(phb) + h2 * sn(ph2) + b0 * y) * a0;
                bufl[j] += s * gl0;
                bufr[j] += s * gr0;
                rvin[j] += s * sd;
                a0 += da;
            }
        }
        v->ph = ph, v->phb = phb, v->y1 = fm_flush(y1), v->y2 = fm_flush(y2);
    }
    for (i = 0; i < EN_NMOUTH; i++)
        en_mouth_amp[i] = mo[i];
    for (i = 0; i < EN_NWHIS; i++)
        en_whis_amp[i] = wh[i];
    en_voices = (uint8_t)voices;
    if (!voices)
        en_quiet_ms = en_now_ms;
}

/* the sea (the WAVES part): a far wash always; each wave's surge up the steps (a roar opening as it comes), the foam
 * fizzing as it breaks and spreads, the water sucking back through the slots and off the stone (a gurgle, falling) */
static struct {
    float b1l, b2l, b1r, b2r, bm, bmk;           /* the far wash */
    float s1, s2, s1r, s2r;                      /* the surge */
    float f1, f2, f1r, f2r, fb, fbr;             /* the foam */
    float dy1, dy2, dm, dyr1, dyr2;              /* the drain */
    float lvl;
} sea;
static void render_waves(uint32_t n)
{
    uint32_t j;
    float ph = wv.t / wv.T, sz = wv.size, g = g_waves * play_g, su, fo, dr, fc, ks, kb, cx, pl, pr, w, r, sl;
    float kf1 = onepole(1900.0f), kf2 = onepole(6200.0f), kbub = onepole(22.0f), km = onepole(9.0f);
    if (g < 1e-6f)
        return;
    /* the shape of a wave, by its phase: the surge rising to the crest at 0.33, the foam after it, the drain */
    su = sz * (ph < 0.33f ? smooth01((ph - 0.04f) / 0.29f) : 1.0f - smooth01((ph - 0.33f) / 0.3f));
    fo = sz * (ph < 0.3f ? 0.0f : ph < 0.42f ? smooth01((ph - 0.3f) / 0.12f) : 1.0f - smooth01((ph - 0.42f) / 0.45f));
    dr = sz * (ph < 0.45f ? 0.0f : ph < 0.6f ? smooth01((ph - 0.45f) / 0.15f) : 1.0f - smooth01((ph - 0.6f) / 0.38f));
    fc = 220.0f + 1500.0f * su;
    ks = onepole(fc);
    kb = onepole(330.0f + 120.0f * seaf);
    /* the drain's band falls as the water goes back */
    r = 0.985f;
    w = 2.0f * r * fm_cosf(FM_TWO_PI * (950.0f - 520.0f * fm_clampf((ph - 0.45f) / 0.5f, 0.0f, 1.0f)) / EN_SR);
    cx = (float)wv.dir * fm_clampf((ph - 0.33f) * 3.0f, -1.0f, 1.0f) * (0.25f + 0.6f * pf(P_WIDTH));   /* along */
    pl = 1.0f - 0.45f * cx;
    pr = 1.0f + 0.45f * cx;
    sl = 0.55f + 0.45f * seaf;
    for (j = 0; j < n; j++) {
        float a = noise(&nrng), b = noise(&nrng2), bed, s, sr, f, fr, d, bub, bubr, m;
        sea.b1l += (a - sea.b1l) * kb;
        sea.b2l += (sea.b1l - sea.b2l) * kb;
        sea.b1r += (b - sea.b1r) * kb;
        sea.b2r += (sea.b1r - sea.b2r) * kb;
        sea.s1 += (a - sea.s1) * ks;
        sea.s2 += (sea.s1 - sea.s2) * ks;
        sea.s1r += (b - sea.s1r) * ks;
        sea.s2r += (sea.s1r - sea.s2r) * ks;
        /* the foam: a high band of noise, its level bubbling */
        sea.f1 += (a - sea.f1) * kf2;
        sea.f2 += (sea.f1 - sea.f2) * kf1;
        sea.f1r += (b - sea.f1r) * kf2;
        sea.f2r += (sea.f1r - sea.f2r) * kf1;
        sea.fb += (fm_fabsf(a * b) - sea.fb) * kbub;
        sea.fbr += (fm_fabsf(a + b) * 0.5f - sea.fbr) * kbub;
        bub = sea.fb * 4.0f;
        bubr = sea.fbr * 2.6f;
        f = (sea.f1 - sea.f2) * bub * bub;
        fr = (sea.f1r - sea.f2r) * bubr * bubr;
        /* the drain: a band falling, gurgling */
        sea.dm += (fm_fabsf(b) - sea.dm) * km;
        m = sea.dm * 2.6f;
        d = w * sea.dy1 - r * r * sea.dy2 + a * 0.03f;
        sea.dy2 = sea.dy1;
        sea.dy1 = d;
        d *= m * m;
        bed = sea.b2l * 2.4f;
        s = sea.s2 * 3.0f * su;
        sr = sea.s2r * 3.0f * su;
        bufl[j] += (bed * sl + s * pl + f * fo * 1.5f + d * dr * 0.9f * pl) * g * 0.12f;
        bufr[j] += (sea.b2r * 2.4f * sl + sr * pr + fr * fo * 1.5f + d * dr * 0.9f * pr) * g * 0.12f;
        rvin[j] += (s + sr + (f + fr) * fo) * g * 0.025f;
    }
    sea.dy1 = fm_flush(sea.dy1);
    sea.dy2 = fm_flush(sea.dy2);
}

/* the wind (the WIND part): a low rush and a hiss over the stone, rising with the wind and its gusts */
static struct {
    float l1, l2, r1, r2, h1l, h2l, h1r, h2r, mod, modk;
} wd;
static void render_wind(uint32_t n)
{
    uint32_t j;
    float w = fm_clampf(windf * (1.0f + 0.6f * en_gust) + 0.5f * en_gust, 0.0f, 1.4f), g = g_wind * play_g;
    float kl = onepole(110.0f + 330.0f * w), kh = onepole(700.0f + 1900.0f * w), khl = onepole(500.0f);
    float al, ah;
    if (g < 1e-6f)
        return;
    wd.mod += ((frand() - 0.5f) * 0.6f - wd.mod) * 0.02f;   /* (the air's own unsteadiness, a block at a time) */
    al = g * 0.20f * fm_powf(w, 1.3f) * (1.0f + wd.mod);
    ah = g * 0.055f * w * w * (1.0f + 0.8f * en_gust) * (1.0f - wd.mod);
    for (j = 0; j < n; j++) {
        float a = noise(&nrng), b = noise(&nrng2);
        wd.l1 += (a - wd.l1) * kl;
        wd.l2 += (wd.l1 - wd.l2) * kl;
        wd.r1 += (b - wd.r1) * kl;
        wd.r2 += (wd.r1 - wd.r2) * kl;
        wd.h1l += (b - wd.h1l) * kh;
        wd.h2l += (wd.h1l - wd.h2l) * khl;
        wd.h1r += (a - wd.h1r) * kh;
        wd.h2r += (wd.h1r - wd.h2r) * khl;
        bufl[j] += wd.l2 * al * 3.0f + (wd.h1l - wd.h2l) * ah;
        bufr[j] += wd.r2 * al * 3.0f + (wd.h1r - wd.h2r) * ah;
    }
}

/* the gulls (the AIR part, with the room): far off, mostly heard in the air */
static void render_gulls(uint32_t n)
{
    uint32_t j;
    float g = g_air * play_g * pf(P_GULLS) * 0.05f * gl.amp, ka = onepole(2600.0f);
    if (gl.env < 1e-4f || g < 1e-7f)
        return;
    for (j = 0; j < n; j++) {
        float x, s, e = gl.env;
        gl.ph = wrap1(gl.ph + gl.inc);
        gl.inc = fm_maxf(gl.inc + gl.dinc, 300.0f / EN_SR);
        x = gl.ph + gl.ph;
        x = x >= 1.0f ? x - 1.0f : x;
        s = sn(gl.ph) + 0.55f * sn(x) + 0.15f * noise(&nrng2);
        e = e < 0.0f ? 0.0f : e;
        s *= (1.0f - e) * e * 4.0f * g;          /* (a fast rise, then away) */
        gl.env *= gl.envk;
        gl.lp1 += (s - gl.lp1) * ka;
        gl.lp2 += (gl.lp1 - gl.lp2) * ka;
        bufl[j] += gl.lp2 * (0.3f - 0.2f * gl.pan);
        bufr[j] += gl.lp2 * (0.3f + 0.2f * gl.pan);
        rvin[j] += gl.lp2 * 1.2f;
    }
}

static void render_space(uint32_t n)
{
    uint32_t j;
    float room = pf(P_ROOM), tone = pf(P_TONE), damp = 0.42f - 0.2f * tone + 0.12f * (1.0f - room);
    float wet = (0.25f + 0.6f * room) * g_air;
    int i;
    float t60 = 0.9f + 3.4f * room;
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
            pend[i].used = 0;                    /* (free now: what it starts may take its slot) */
            switch (pend[i].type) {
            case Q_PIPE:
                breathe(K_PIPE, pend[i].cents, pend[i].a, pend[i].b, pend[i].c, pend[i].d, pend[i].idx, pend[i].role);
                break;
            case Q_WHIS:
                breathe(K_WHIS, pend[i].cents, pend[i].a, pend[i].b, pend[i].c, pend[i].d, pend[i].idx, pend[i].role);
                break;
            }
        }
}

void en_render(int32_t *out, uint32_t n, uint32_t gain_q12)
{
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 2.0f;
    static uint32_t pub;
    drain();
    g_pipes = en_mix_gain(par[P_MPIPES]);
    g_waves = en_mix_gain(par[P_MWAVES]);
    g_wind = en_mix_gain(par[P_MWIND]);
    g_air = en_mix_gain(par[P_MAIR]);
    while (n) {
        uint32_t k = n > BLK ? BLK : n, j;
        float dt = (float)k / EN_SR;
        play_g += ((en_playing ? 1.0f : 0.0f) - play_g) * fm_minf(dt / 2.5f, 1.0f);
        if (en_playing) {
            sec_left -= (int32_t)k;
            while (sec_left <= 0) {
                sec_left += (int32_t)EN_SR;
                world_second();
            }
            wv.t += dt;
            if (wv.t >= wv.T)
                wave_start();
            gusts(dt);
            gulls(dt);
            pending((int32_t)k);
        } else if (play_g > 1e-4f) {
            wv.t = fm_minf(wv.t + dt, wv.T);     /* (the last wave runs out) */
        }
        en_wave_ph = wv.t / wv.T;
        clock_ms(k);
        for (j = 0; j < k; j++)
            bufl[j] = bufr[j] = rvin[j] = 0.0f;
        render_voices(k);
        render_waves(k);
        render_wind(k);
        render_gulls(k);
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
