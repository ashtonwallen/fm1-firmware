/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * PINE SNOW: ashtonwallen, 2026 */
/* The place (snow.h). One compilation unit, -O2. The command queue and the render's shape are AMB-1's (by way of
 * FELT PIANO, CAVE and GLASS HARP). */
#include "snow.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Bells", 0, 100, 50},   {"Song", 0, 100, 50},  {"Pace", 0, 100, 50},  {"Glow", 0, 100, 50},
    {"Room", 0, 100, 60},    {"Swell", 0, 100, 50}, {"Wind", 0, 100, 50},  {"Width", 0, 100, 70},
    {"Weather", 0, 100, 50}, {"Events", 0, 100, 50}, {"Touch", 0, 100, 70},
    {"Pad", 0, 100, EN_MIX0}, {"Flakes", 0, 100, EN_MIX0}, {"Forest", 0, 100, 72}, {"Snow", 0, 100, 72},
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
/* Weather: x0.25 .. x4 the natural pace of the snowfall and the light */
static float weather_rate(int v) { return fm_exp2f((float)(v - 50) * (1.0f / 25.0f)); }
void en_param_text(int i, int v, char *buf)
{
    if (i == P_WEATHER) {                        /* the pace, in percent of nature's */
        uint32_t x = (uint32_t)(weather_rate(v) * 100.0f + 0.5f);
        put_s(put_u(buf, x > 100u ? (x + 5u) / 10u * 10u : x), "%");
    } else if (i == P_EVENTS && v == 0) {
        put_s(buf, "None");
    } else if ((i == P_TOUCH || i == P_SONG || i == P_WIND) && v == 0) {
        put_s(buf, "Off");
    } else if (i >= P_MPAD && i <= P_MSNOW) {    /* the mix: in dB */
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

/* ------------------------------------------------------------ presets --- */
/* Each a place, a weather and a time of day. The chords are voiced by hand, four notes low to high, voice-led (common
 * tones held, the others by step where they can); every note in the mode, no two a semitone or a minor ninth apart
 * (tests/host/snow_test.c checks). Two paths: the first for clear or light snow, the second for heavier snowfall. The
 * set (a pentatonic in the mode) gives the bells and the low melody their notes; at each moment only those not a
 * minor ninth over a tone of the chord sound. */
enum { LF_OWL = 1, LF_RAVEN = 2, LF_DEER = 4, LF_CREAK = 8 };
typedef struct {
    const char *name;
    int8_t v[P_NSTYLE];                          /* Bells Song Pace Glow Room Swell Wind Width Weather Events */
    uint8_t tonic;                               /* the key (MIDI) */
    uint16_t mode, set;                          /* pitch classes, a bit each */
    uint8_t ch[2][4][4];                         /* two paths of four chords (MIDI, low to high) */
    uint8_t chord;                               /* a chord's length, seconds at Pace 50 */
    uint8_t mel;                                 /* the melody's presence, % */
    uint8_t mlo;                                 /* its lowest note (it spans 17 semitones) */
    uint8_t blo, bhi;                            /* the bells' range */
    uint8_t bell;                                /* 0 glass, 1 celesta, 2 bowl */
    uint8_t vox;                                 /* the melody's voice: 0 bowed .. 100 breathy */
    uint8_t detune;                              /* the pad's spread, cents */
    uint16_t hour, swing;                        /* the time of day it centres on and how far it swings, minutes */
    uint8_t climate, windy, creek;               /* % */
    uint8_t life;                                /* LF_*: who lives here */
    const char *scale;
} preset_t;

#define B(p) (1u << (p))
#define M7(a, b, c, d, e, f, g) (uint16_t)(B(a) | B(b) | B(c) | B(d) | B(e) | B(f) | B(g))
#define P5(a, b, c, d, e) (uint16_t)(B(a) | B(b) | B(c) | B(d) | B(e))
static const preset_t PRE[EN_NSTYLES] = {
    /*            Bel Son Pac Glo Roo Swe Win Wid Wea Evt */
    {"Hoarfrost", {50, 50, 50, 55, 60, 50, 50, 70, 50, 50}, 50, M7(2, 4, 6, 7, 9, 11, 1), P5(2, 4, 6, 9, 11),
     {{{50, 57, 64, 66}, {47, 57, 62, 64}, {43, 59, 62, 66}, {45, 57, 62, 64}},
      {{50, 57, 64, 66}, {54, 57, 61, 64}, {55, 57, 62, 66}, {52, 59, 62, 66}}},
     18, 70, 55, 74, 93, 0, 30, 7, 600, 60, 35, 30, 40, LF_RAVEN | LF_DEER | LF_CREAK, "D major"},
    {"Lodgepole", {45, 45, 55, 50, 55, 45, 60, 75, 50, 50}, 57, M7(9, 11, 1, 2, 4, 6, 7), P5(9, 11, 1, 4, 6),
     {{{45, 52, 59, 61}, {45, 55, 59, 62}, {45, 54, 57, 62}, {45, 52, 59, 64}},
      {{45, 54, 59, 61}, {40, 55, 59, 62}, {50, 54, 57, 64}, {43, 54, 59, 62}}},
     16, 60, 52, 73, 90, 1, 10, 9, 750, 60, 60, 55, 0, LF_RAVEN | LF_CREAK, "A Mixolydian"},
    {"Deer Yard", {55, 55, 50, 55, 55, 50, 50, 70, 50, 60}, 53, M7(5, 7, 9, 10, 0, 2, 4), P5(5, 7, 9, 0, 2),
     {{{53, 60, 64, 67}, {50, 60, 62, 65}, {46, 57, 62, 65}, {48, 58, 62, 65}},
      {{53, 60, 65, 67}, {45, 60, 64, 67}, {43, 58, 62, 65}, {46, 55, 60, 62}}},
     17, 70, 53, 72, 91, 0, 60, 6, 840, 60, 50, 30, 25, LF_RAVEN | LF_DEER | LF_CREAK, "F major"},
    {"Candle Ice", {40, 50, 45, 60, 65, 55, 40, 65, 50, 50}, 52, M7(4, 6, 7, 9, 11, 1, 2), P5(4, 6, 9, 11, 2),
     {{{52, 59, 62, 66}, {52, 57, 61, 64}, {43, 59, 62, 66}, {45, 57, 59, 64}},
      {{52, 55, 59, 66}, {50, 54, 57, 64}, {47, 54, 57, 62}, {49, 57, 61, 64}}},
     20, 65, 52, 76, 95, 2, 20, 8, 930, 45, 20, 20, 90, LF_RAVEN | LF_OWL | LF_CREAK, "E Dorian"},
    {"Fire Tower", {55, 40, 60, 45, 50, 40, 75, 80, 60, 50}, 48, M7(0, 2, 4, 6, 7, 9, 11), P5(0, 2, 4, 7, 9),
     {{{48, 55, 62, 64}, {48, 57, 62, 66}, {52, 59, 62, 67}, {47, 57, 62, 66}},
      {{45, 55, 59, 64}, {48, 55, 59, 64}, {48, 57, 62, 64}, {52, 55, 62, 66}}},
     15, 55, 55, 72, 91, 1, 40, 10, 720, 90, 80, 85, 0, LF_RAVEN | LF_CREAK, "C Lydian"},
    {"Trapline", {40, 55, 45, 40, 70, 60, 45, 70, 50, 55}, 47, M7(11, 1, 2, 4, 6, 7, 9), P5(11, 2, 4, 6, 9),
     {{{47, 54, 57, 61}, {43, 54, 59, 62}, {52, 55, 59, 66}, {42, 57, 61, 64}},
      {{47, 54, 57, 62}, {50, 54, 57, 61}, {43, 54, 57, 62}, {45, 52, 57, 59}}},
     20, 75, 50, 71, 90, 0, 70, 7, 1020, 75, 45, 35, 50, LF_OWL | LF_DEER | LF_CREAK, "B minor"},
    {"Balsam", {30, 45, 35, 35, 80, 70, 30, 65, 40, 45}, 51, M7(3, 5, 7, 8, 10, 0, 2), P5(3, 5, 7, 10, 0),
     {{{51, 58, 62, 65}, {48, 58, 63, 67}, {44, 55, 60, 63}, {46, 53, 60, 63}},
      {{51, 55, 58, 65}, {43, 58, 62, 65}, {44, 55, 58, 63}, {53, 56, 60, 63}}},
     24, 60, 51, 75, 94, 2, 80, 6, 1410, 90, 75, 15, 0, LF_OWL | LF_CREAK, "Eb major"},
    {"Wolf Tree", {35, 50, 40, 40, 75, 65, 40, 70, 50, 50}, 49, M7(1, 3, 4, 6, 8, 10, 11), P5(1, 4, 6, 8, 11),
     {{{49, 56, 59, 63}, {49, 54, 58, 61}, {52, 56, 59, 63}, {47, 54, 59, 63}},
      {{49, 56, 59, 64}, {44, 54, 59, 63}, {52, 56, 59, 66}, {47, 54, 61, 63}}},
     22, 70, 49, 73, 92, 0, 20, 8, 60, 60, 10, 30, 30, LF_OWL | LF_CREAK, "C# Dorian"},
    {"Pitch Pine", {40, 50, 45, 45, 70, 60, 35, 65, 50, 50}, 56, M7(8, 10, 0, 1, 3, 5, 7), P5(8, 10, 0, 3, 5),
     {{{44, 58, 60, 63}, {49, 56, 60, 63}, {53, 56, 60, 63}, {51, 58, 60, 65}},
      {{53, 56, 60, 67}, {49, 56, 60, 65}, {46, 56, 61, 65}, {51, 56, 61, 65}}},
     20, 65, 56, 72, 92, 1, 90, 7, 405, 60, 30, 20, 35, LF_OWL | LF_DEER | LF_RAVEN, "Ab major"},
    {"Windthrow", {50, 45, 55, 45, 55, 45, 70, 80, 55, 55}, 48, M7(0, 2, 3, 5, 7, 9, 10), P5(0, 3, 5, 7, 10),
     {{{48, 55, 58, 62}, {48, 53, 57, 62}, {51, 55, 58, 62}, {46, 53, 60, 62}},
      {{48, 55, 58, 63}, {46, 53, 57, 62}, {45, 53, 57, 62}, {43, 53, 58, 62}}},
     16, 55, 55, 72, 91, 2, 30, 9, 810, 90, 40, 70, 20, LF_RAVEN | LF_CREAK, "C Dorian"},
    {"Sugar Shack", {55, 55, 50, 60, 55, 45, 45, 70, 50, 55}, 55, M7(7, 9, 11, 0, 2, 4, 6), P5(7, 9, 11, 2, 4),
     {{{43, 50, 57, 59}, {48, 52, 55, 62}, {52, 55, 59, 62}, {50, 55, 57, 62}},
      {{43, 54, 59, 62}, {47, 54, 57, 62}, {48, 55, 59, 62}, {45, 55, 60, 64}}},
     17, 70, 55, 74, 93, 1, 50, 6, 900, 60, 55, 30, 55, LF_RAVEN | LF_DEER, "G major"},
    {"Muskeg", {45, 50, 50, 40, 70, 55, 60, 75, 50, 50}, 46, M7(10, 0, 2, 3, 5, 7, 8), P5(10, 0, 3, 5, 7),
     {{{46, 53, 60, 65}, {46, 51, 56, 60}, {46, 51, 55, 58}, {48, 55, 58, 63}},
      {{43, 53, 58, 62}, {51, 55, 58, 62}, {48, 55, 58, 62}, {53, 58, 60, 63}}},
     19, 65, 53, 70, 89, 0, 60, 8, 1080, 60, 65, 60, 0, LF_OWL | LF_RAVEN | LF_CREAK, "Bb Mixolydian"},
};
static const preset_t *pr(int i) { return &PRE[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return pr(i)->name; }
const char *en_style_scale(int i) { return pr(i)->scale; }
int en_style_tonic(int i) { return pr(i)->tonic; }
uint16_t en_style_mode(int i) { return pr(i)->mode; }
uint16_t en_style_set(int i) { return pr(i)->set; }
int en_style_creek(int i) { return pr(i)->creek; }
int en_style_npath(int i) { (void)i; return 2; }
const uint8_t *en_style_chord(int i, int path, int k) { return pr(i)->ch[path & 1][k & 3]; }
void en_style_recipe(int i, int16_t *par)
{
    int k;
    for (k = 0; k < P_NSTYLE; k++)
        par[k] = pr(i)->v[k];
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

/* the time of day: the preset's hour, swung slowly either way (a six-hour cycle at Weather 50) */
int en_tod_at(int style, uint16_t phase)
{
    const preset_t *p = pr(style);
    int t = (int)p->hour + (int)((float)p->swing * fm_sin_turns((float)phase * (1.0f / 65536.0f)));
    return (t % 1440 + 1440) % 1440;
}
/* winter daylight: up from 6:00 to 8:00, full until 15:00, down to dark by 17:30 */
float en_light_at(int tod)
{
    float t = (float)tod;
    if (t < 360.0f || t >= 1050.0f)
        return 0.0f;
    if (t < 480.0f)
        return (t - 360.0f) * (1.0f / 120.0f);
    if (t <= 900.0f)
        return 1.0f;
    return 1.0f - (t - 900.0f) * (1.0f / 150.0f);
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
volatile uint8_t en_playing, en_style_i, en_chord_pc, en_chord_q, en_section, en_voices, en_mel_note, en_slide_x;
volatile float en_snow, en_gust, en_light = 1.0f, en_flurry, en_clear, en_pad, en_mel, en_vu_l, en_vu_r;
volatile uint16_t en_tod;
volatile uint32_t en_owl_ms, en_raven_ms, en_creak_ms, en_deer_ms, en_deer_len, en_slide_ms;
volatile int8_t en_deer_dir = 1;
volatile uint32_t en_now_ms, en_last_note_ms, en_notes_played;
volatile en_logn_t EN_LOG[EN_NLOG];
volatile uint32_t en_log_w;
#ifdef EN_HOST
void (*en_dbg_note)(uint32_t ms, int note, float vel, int role);
void (*en_dbg_chord)(uint32_t ms, const uint8_t *notes, int section);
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
static inline float mtof(float m) { return 440.0f * fm_exp2f((m - 69.0f) * (1.0f / 12.0f)); }
static inline float tau(float sec) { return fm_expf(-1.0f / (sec * EN_SR)); }
static inline float onepole(float fc) { return 1.0f - fm_expf(-FM_TWO_PI * fc / EN_SR); }

#define BLK 64
static inline float blk(float sec) { return 1.0f - fm_expf(-(float)BLK / (fm_maxf(sec, 0.01f) * EN_SR)); }
/* the buses, a block each: the pad, the melody (mono), the bells, the forest near and far, the snow */
static float padl[BLK], padr[BLK], melb[BLK], bell_l[BLK], bell_r[BLK], forl[BLK], forr[BLK], farl[BLK], farr[BLK];
static float snl[BLK], snr[BLK], rvin[BLK], outl[BLK], outr[BLK];
static float g_pad, g_flake, g_forest, g_snow;   /* the mix, as gains */
static float lightf = 1.0f, snowf, gustf, gust_to, flurryf, clearf;

/* ------------------------------------------------------------ harmony --- */
static uint8_t ch_n[4];                          /* the chord sounding (or last sounded), MIDI */
static uint16_t ch_pcs;
static int pcb(int n) { return 1 << (((n % 12) + 12) % 12); }
static void chord_set(const uint8_t *c)
{
    int k, r, best = -1, bs = -1;
    ch_pcs = 0;
    for (k = 0; k < 4; k++) {
        ch_n[k] = c[k];
        ch_pcs |= (uint16_t)pcb(c[k]);
    }
    for (k = 0; k < 4; k++) {                    /* its root: the tone with a third and a fifth (or seventh) over it */
        int s = 0;
        r = c[k] % 12;
        if (ch_pcs & pcb(r + 4))
            s += 3;
        else if (ch_pcs & pcb(r + 3))
            s += 3;
        if (ch_pcs & pcb(r + 7))
            s += 2;
        if (ch_pcs & (pcb(r + 10) | pcb(r + 11)))
            s += 1;
        if (k == 0)
            s += 2;
        if (s > bs) {
            bs = s;
            best = r;
        }
    }
    en_chord_pc = (uint8_t)best;
    en_chord_q = (ch_pcs & pcb(best + 4)) ? 0 : (ch_pcs & pcb(best + 3)) ? 1 : 2;
}
/* a note may sound over chord tones pcs: not a semitone over any of them (a minor ninth) */
static int fits(int n, uint16_t pcs) { return !(pcs & pcb(n - 1)); }

/* ---------------------------------------------------------- the pad --- */
/* a voice: two sines a few cents apart, a touch of the octave, and a high glass partial (the twelfth) that twinkles;
 * a slow breath on the level; swells in and out in an S (two smoothers) */
#define NPAD 8
typedef struct {
    float ph1, ph2, phg, inc1, inc2, incg;
    float amp, amp1, tgt, ka, kr, out;
    float a2, ag, br, brk, tw, twk;
    float gl, gr;
    uint8_t on, line, note;
} pad_t;
static pad_t pad[NPAD];
static int8_t line_v[4];                         /* the voice holding each line (-1) */

static void pad_tune(pad_t *v)
{
    const preset_t *p = pr(style_i);
    float f = mtof((float)v->note), d = (float)p->detune * (0.8f + 0.4f * frand());
    static const float PAN[4] = {0.0f, -0.7f, 0.7f, -0.3f};
    float pan = PAN[v->line & 3] * (0.15f + 0.85f * pf(P_WIDTH));
    v->inc1 = f * fm_exp2f(d * (1.0f / 1200.0f)) / EN_SR;
    v->inc2 = f * fm_exp2f(-d * (1.0f / 1200.0f)) / EN_SR;
    v->incg = f * 3.0f / EN_SR;
    v->br = frand();
    v->brk = (0.05f + 0.07f * frand()) * (float)BLK / EN_SR;
    v->tw = frand();
    v->twk = (0.07f + 0.1f * frand()) * (float)BLK / EN_SR;
    v->gl = 0.75f * (1.0f - pan);
    v->gr = 0.75f * (1.0f + pan);
    if (v->incg > 9000.0f / EN_SR)
        v->incg = 0.0f;
}
static void pad_on(int line, int note, float lvl, float att)
{
    int i, best = -1;
    float lo = 1e9f;
    pad_t *v;
    for (i = 0; i < NPAD; i++)
        if (!pad[i].on) {
            best = i;
            break;
        }
    if (best < 0)                                /* (all busy: the quietest one going) */
        for (i = 0; i < NPAD; i++)
            if (pad[i].tgt <= 0.0f && pad[i].amp < lo) {
                lo = pad[i].amp;
                best = i;
            }
    if (best < 0)
        return;
    v = &pad[best];
    v->on = 1;
    v->line = (uint8_t)line;
    v->note = (uint8_t)note;
    v->amp = v->amp1 = v->out = 0.0f;
    v->ph1 = frand();
    v->ph2 = frand();
    v->phg = 0.0f;
    pad_tune(v);
    v->tgt = lvl;
    v->ka = blk(att * 0.45f);
    v->kr = blk(3.0f);
    line_v[line] = (int8_t)best;
    en_notes_played++;
    en_last_note_ms = en_now_ms;
    DBG_NOTE(note, lvl, R_PAD);
}
static void pad_off(int line, float rel)
{
    int i = line_v[line];
    if (i < 0)
        return;
    pad[i].tgt = 0.0f;
    pad[i].kr = blk(rel * 0.45f);
    line_v[line] = -1;
}

/* ---------------------------------------------------------- the bells --- */
/* a struck bell or glass: three partials ringing down (two-pole resonators), a tick of the strike */
#define NBELL 6
#define NM 3
typedef struct {
    float y1[NM], y2[NM], c[NM], r2[NM];
    float lvl, rb, nz, nzk, nzlp, nza, gl, gr;
    uint8_t on, nm;
} bv_t;
static bv_t bv[NBELL];
static const float BR[3][NM] = {{1.0f, 2.01f, 3.98f}, {1.0f, 3.0f, 4.02f}, {1.0f, 2.71f, 5.08f}};
static const float BA[3][NM] = {{1.0f, 0.22f, 0.07f}, {1.0f, 0.18f, 0.12f}, {1.0f, 0.3f, 0.1f}};
static const float BD[3][NM] = {{1.0f, 0.5f, 0.25f}, {1.0f, 0.35f, 0.2f}, {1.0f, 0.6f, 0.3f}};

static void bell(int note, float vel, int role)
{
    bv_t *v = 0;
    const preset_t *p = pr(style_i);
    int i, m, t = p->bell % 3;
    float f = mtof((float)note), tone = 0.35f + 0.65f * pf(P_GLOW) * (0.55f + 0.45f * lightf), a, t60, pan, lo = 1e9f;
    volatile en_logn_t *l;
    for (i = 0; i < NBELL; i++)
        if (!bv[i].on) {
            v = &bv[i];
            break;
        }
    if (!v)
        for (i = 0; i < NBELL; i++)
            if (bv[i].lvl < lo) {
                lo = bv[i].lvl;
                v = &bv[i];
            }
    vel = fm_clampf(vel, 0.05f, 1.0f);
    a = 0.11f * fm_powf(vel, 1.2f) * (note > 84 ? fm_exp2f((float)(84 - note) / 18.0f) : 1.0f);
    t60 = (2.2f + 2.4f * pf(P_ROOM)) * fm_clampf(fm_exp2f((float)(80 - note) / 24.0f), 0.6f, 1.5f);
    v->nm = 0;
    for (m = 0; m < NM; m++) {
        float fn = f * BR[t][m], amp = a * BA[t][m] * (m ? tone : 1.0f), tt = t60 * BD[t][m], r, w, s;
        if (fn > 13000.0f)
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
    v->nz = a * 0.12f * tone * vel;
    v->nzk = tau(0.0015f);
    v->nza = onepole(5000.0f);
    v->nzlp = 0.0f;
    pan = (fm_clampf((float)(note - p->blo) / (float)(p->bhi - p->blo + 1), 0.0f, 1.0f) * 2.0f - 1.0f) *
          (0.2f + 0.7f * pf(P_WIDTH)) * (frand() < 0.5f ? -1.0f : 1.0f);
    v->gl = 0.8f * (1.0f - 0.7f * pan);
    v->gr = 0.8f * (1.0f + 0.7f * pan);
    v->on = 1;
    en_notes_played++;
    en_last_note_ms = en_now_ms;
    DBG_NOTE(note, vel, role);
    l = &EN_LOG[en_log_w % EN_NLOG];
    l->on = en_now_ms ? en_now_ms : 1u;
    l->note = (uint8_t)note;
    l->vel = (uint8_t)fm_clampf(vel * 127.0f, 1.0f, 127.0f);
    BARRIER();
    en_log_w = en_log_w + 1u;
}

/* ------------------------------------------------- the low melody voice --- */
/* bowed (more harmonics, a bow's hiss) or breathy (nearly a sine, more breath), by the preset; slurred from note to
 * note, a soft re-bow on each, vibrato fading in on held notes */
static struct {
    float ph, inc, inc_to, amp, amp1, tgt, ka, kr;
    float vib, vibk, vd, held;
    float h2, h3, br, nlp, nhp, lp;
    uint8_t on;
} mv;
static void mel_on(int note, float lvl, float att)
{
    const preset_t *p = pr(style_i);
    float vox = (float)p->vox * 0.01f;
    mv.inc_to = mtof((float)note) / EN_SR;
    if (!mv.on || mv.amp < 1e-4f) {
        mv.inc = mv.inc_to;
        mv.amp = mv.amp1 = 0.0f;
        mv.ph = 0.0f;
    } else {
        mv.amp1 *= 0.55f;                        /* the re-bow: a soft dip into the new note */
    }
    mv.on = 1;
    mv.tgt = lvl;
    mv.ka = blk(att);
    mv.kr = blk(1.4f);
    mv.held = 0.0f;
    mv.vibk = (4.6f + 0.8f * frand()) * (float)BLK / EN_SR;
    mv.h2 = 0.42f - 0.32f * vox;
    mv.h3 = 0.24f - 0.21f * vox;
    mv.br = 0.04f + 0.18f * vox;
    en_mel_note = (uint8_t)note;
    en_notes_played++;
    en_last_note_ms = en_now_ms;
    DBG_NOTE(note, lvl, R_MEL);
}
static void mel_off(void) { mv.tgt = 0.0f; }

/* ------------------------------------------------------- the queue --- */
enum { Q_BELL, Q_MEL, Q_MOFF, Q_HOOT, Q_CROAK, Q_STEP, Q_WHUMP };
#define NPEND 48
static struct {
    int32_t wait;
    float a, b;
    uint8_t type, used;
    int16_t n;
} pend[NPEND];
static void later(float sec, int type, int n, float a, float b)
{
    int i;
    for (i = 0; i < NPEND; i++)
        if (!pend[i].used) {
            pend[i].used = 1;
            pend[i].wait = (int32_t)(sec * EN_SR);
            pend[i].type = (uint8_t)type;
            pend[i].n = (int16_t)n;
            pend[i].a = a;
            pend[i].b = b;
            return;
        }
}
static void unqueue(int type)
{
    int i;
    for (i = 0; i < NPEND; i++)
        if (pend[i].used && pend[i].type == type)
            pend[i].used = 0;
}

/* -------------------------------------------------------- the music --- */
static struct {
    int sec, path, k, nk;
    int32_t left;                                /* samples to the next chord (or the passage, in a gap) */
    float cdur;                                  /* a chord's seconds, this passage */
    int mel_on, prev_mel;
    float dyn;
} cp;

/* the melody's notes: the set over its range, low to high */
static int mset[24], nmset;
static void mel_set(void)
{
    const preset_t *p = pr(style_i);
    int n;
    nmset = 0;
    for (n = p->mlo; n <= p->mlo + 17 && nmset < 24; n++)
        if (p->set & pcb(n))
            mset[nmset++] = n;
}
static uint16_t pcs_of(const uint8_t *c)
{
    int k;
    uint16_t m = 0;
    for (k = 0; k < 4; k++)
        m |= (uint16_t)pcb(c[k]);
    return m;
}
/* the index in mset of a note that fits: a chord tone of pcs nearest to index i (tone), else one that fits fit */
static int mel_pick(int i, uint16_t tone, uint16_t fit, int need_tone)
{
    int d, j;
    for (d = 0; d < nmset; d++)
        for (j = -1; j <= 1; j += 2) {
            int x = i + d * j;
            if (x < 0 || x >= nmset)
                continue;
            if (need_tone ? (tone & pcb(mset[x])) != 0 : fits(mset[x], fit))
                if (fits(mset[x], fit))
                    return x;
        }
    return -1;
}

/* motifs: (step over the set, beats); a beat is a quarter of a chord. Each spans two chords (eight beats); a note on
 * beat 0 or 4 lands on a chord change and is a chord tone there; the answer's last note is a chord tone */
typedef struct {
    int8_t step[5];
    uint8_t beats[5];
    uint8_t n;
} mot_t;
static const mot_t CALL[] = {
    {{0, 1, 1, -1}, {2, 2, 1, 3}, 4},  {{0, 1, -2}, {3, 1, 4}, 3},     {{0, -1, 1, 2}, {2, 1, 1, 4}, 4},
    {{0, 2, -1}, {4, 2, 2}, 3},        {{0, 1, 2, 1}, {3, 1, 2, 2}, 4}, {{0, -1, -1, 2}, {2, 2, 1, 3}, 4},
};
static const mot_t ANSWER[] = {
    {{0, -1, -1}, {3, 1, 4}, 3},       {{0, 1, -1, -1}, {2, 1, 1, 4}, 4}, {{0, -2, 1}, {4, 2, 2}, 3},
    {{0, -1, 0}, {2, 2, 4}, 3},        {{0, 1, 0, -2}, {2, 1, 1, 4}, 4},
};
#define NCALL (int)(sizeof CALL / sizeof CALL[0])
#define NANS (int)(sizeof ANSWER / sizeof ANSWER[0])

/* the melody over chords k .. k+3 of the passage's path (chords c[0..3]): a call over two, an answer over two */
static void melody(const uint8_t (*c)[4])
{
    float beat = cp.cdur * 0.25f, t = 0.0f, lvl = (0.036f + 0.012f * cp.dyn) * (1.0f - 0.25f * (1.0f - lightf));
    float att = 0.35f + 0.9f * pf(P_SWELL);
    int half, i, idx, prev = -1, mid = nmset / 2;
    if (nmset < 4)
        return;
    idx = cp.prev_mel >= 0 ? cp.prev_mel : mid;
    for (half = 0; half < 2; half++) {
        const mot_t *m = half ? &ANSWER[irand(NANS)] : &CALL[irand(NCALL)];
        int b = 0;
        for (i = 0; i < m->n; i++) {
            int b1 = b + m->beats[i], ca = half * 2 + b / 4, cb = half * 2 + (b1 - 1) / 4, x;
            uint16_t tone = pcs_of(c[ca]), fit = (uint16_t)(pcs_of(c[ca]) | pcs_of(c[cb]));
            int strong = (b % 4) == 0, last = half == 1 && i == m->n - 1;
            idx += m->step[i];
            idx = idx < 0 ? 1 : idx >= nmset ? nmset - 2 : idx;
            x = mel_pick(idx, last ? pcs_of(c[cb]) : tone, fit, strong || last);
            if (x < 0)
                x = mel_pick(idx, tone, fit, 0);
            if (x >= 0) {
                if (x != prev)
                    later(t + beat * (float)b + 0.012f, Q_MEL, mset[x], lvl * (strong ? 1.0f : 0.9f), att);
                    /* (just after the chord changes, so a note on the change is heard over its own chord) */
                prev = x;
                idx = x;
            }
            b = b1;
        }
        t += beat * 8.0f;
    }
    later(t - beat * 0.6f, Q_MOFF, 0, 0, 0);
    cp.prev_mel = idx;
}

static void passage_end(float gap)
{
    int l;
    float rel = 3.0f + 7.0f * pf(P_SWELL);
    for (l = 0; l < 4; l++)
        pad_off(l, rel);
    unqueue(Q_MEL);
    mel_off();
    cp.sec = SEC_GAP;
    en_section = SEC_GAP;
    cp.left = (int32_t)(gap * EN_SR);
}

static void passage_start(void)
{
    const preset_t *p = pr(style_i);
    float pace = fm_exp2f((0.5f - pf(P_PACE)) * 1.4f);
    cp.path = snowf > 0.45f ? 1 : 0;
    cp.nk = 4 * 2 + 1;
    cp.k = -1;
    cp.cdur = (float)p->chord * pace * (0.92f + 0.16f * frand());
    cp.mel_on = par[P_SONG] > 0 &&
                frand() * 100.0f < (float)p->mel * (0.25f + 1.3f * pf(P_SONG)) + (cp.mel_on ? 0.0f : 20.0f);
    cp.left = 0;
    cp.sec = SEC_INTRO;
    W.passages++;
    DBG_EVENT(EV_NONE, cp.path ? "passage (snowing path)" : "passage");
}

/* the next chord: each line holds its note if the new chord has it there, else crossfades to the new note */
static void next_chord(void)
{
    const preset_t *p = pr(style_i);
    const uint8_t *c;
    int l, body;
    float lvl, att, rel;
    cp.k++;
    if (cp.k >= cp.nk) {                         /* done: the pad drifts out; a breath of forest */
        float pace = fm_exp2f((0.5f - pf(P_PACE)) * 1.4f);
        passage_end((10.0f + 26.0f * frand()) * pace);
        return;
    }
    body = cp.k < cp.nk - 1;
    cp.sec = cp.k == 0 ? SEC_INTRO : !body ? SEC_END : cp.k < 4 ? SEC_A : SEC_B;
    en_section = (uint8_t)cp.sec;
    c = p->ch[cp.path][body ? cp.k % 4 : 0];
    chord_set(c);
#ifdef EN_HOST
    if (en_dbg_chord)
        en_dbg_chord(en_now_ms, c, cp.sec);
#endif
    cp.dyn = cp.sec == SEC_INTRO ? 0.8f : cp.sec == SEC_B ? 1.08f : cp.sec == SEC_END ? 0.88f : 1.0f;
    att = (1.5f + 6.0f * pf(P_SWELL)) * (cp.sec == SEC_INTRO ? 1.6f : 1.0f);
    rel = 2.0f + 4.0f * pf(P_SWELL);
    lvl = 0.015f * cp.dyn;
    for (l = 0; l < 4; l++) {
        int v = line_v[l];
        float ll = lvl * (l == 0 ? 1.1f : l == 3 ? 0.85f : 1.0f);
        if (v >= 0 && pad[v].note == c[l] && pad[v].tgt > 0.0f) {
            pad[v].tgt = ll;                     /* held */
            continue;
        }
        pad_off(l, rel);
        pad_on(l, c[l], ll, att * (1.0f + 0.25f * (float)l));
    }
    cp.left = (int32_t)(cp.cdur * (cp.sec == SEC_END ? 1.8f : 1.0f) * EN_SR);
    if (cp.mel_on && cp.k == 4)                  /* the second round: the low melody, a call and an answer */
        melody((const uint8_t (*)[4])p->ch[cp.path]);
}

static void music(int32_t k)
{
    if (cp.left > 0)
        cp.left -= k;
    if (cp.left > 0)
        return;
    if (cp.sec == SEC_GAP)
        passage_start();
    next_chord();
}

/* the flakes: now and then a bell from the set over the chord; a few at once when a gust shakes a branch */
static int32_t flake_left;
static int prev_bell;
static int bell_note(void)
{
    const preset_t *p = pr(style_i);
    int cand[24], nc = 0, n, i, tones = frand() < 0.62f;
    for (n = p->blo; n <= p->bhi && nc < 24; n++)
        if ((p->set & pcb(n)) && fits(n, ch_pcs) && n != prev_bell && (!tones || (ch_pcs & pcb(n))))
            cand[nc++] = n;
    if (!nc)
        for (n = p->blo; n <= p->bhi && nc < 24; n++)
            if ((p->set & pcb(n)) && fits(n, ch_pcs) && n != prev_bell)
                cand[nc++] = n;
    if (!nc)
        return -1;
    if (prev_bell > 0) {                         /* near the last one, mostly */
        int best = 0;
        float bs = 1e9f;
        for (i = 0; i < nc; i++) {
            float d = (float)(cand[i] - prev_bell), s = d * d * 0.02f + 6.0f * frand();
            if (s < bs) {
                bs = s;
                best = i;
            }
        }
        return cand[best];
    }
    return cand[irand(nc)];
}
static void flakes(int32_t k)
{
    float rate;
    flake_left -= k;
    if (flake_left > 0)
        return;
    rate = (0.25f + 1.5f * pf(P_BELLS)) * (0.45f + 0.9f * snowf + 0.6f * flurryf) * (0.55f + 0.45f * lightf);
    flake_left = (int32_t)((2.5f + 11.0f * frand() * frand() + 5.0f * frand()) / fm_maxf(rate, 0.05f) * EN_SR);
    if (par[P_BELLS] == 0)
        return;
    {
        int n = bell_note(), i, casc = frand() < 0.1f + 0.35f * gustf * gustf;
        float v = 0.45f + 0.35f * frand();
        if (n < 0)
            return;
        bell(n, v, R_BELL);
        prev_bell = n;
        if (casc) {                              /* a branch shaken: two or three more, falling */
            float t = 0.0f;
            const preset_t *p = pr(style_i);
            int m = 1 + irand(2), x = n;
            for (i = 0; i < m; i++) {
                int y;
                for (y = x - 1; y >= p->blo; y--)
                    if ((p->set & pcb(y)) && fits(y, ch_pcs))
                        break;
                if (y < p->blo)
                    break;
                t += 0.22f + 0.3f * frand();
                later(t, Q_BELL, y, v * (0.8f - 0.12f * (float)i), 0);
                x = y;
            }
        }
    }
}

/* -------------------------------------------------------- the forest --- */
/* the owl: a soft hoot (a sine with a breath, the pitch sagging at the end), tuned to a tone of the chord */
static struct {
    float ph, inc, f0, amp, tgt, t, dur, lp1, lp2, gl, gr, pan;
    uint8_t on;
} owl;
static void hoot(float f, float dur, float lvl, float pan)
{
    owl.gl = 1.0f - 0.7f * pan;
    owl.gr = 1.0f + 0.7f * pan;
    owl.f0 = f;
    owl.inc = f * 0.97f / EN_SR;
    owl.t = 0.0f;
    owl.dur = dur;
    owl.tgt = lvl;
    owl.on = 1;
}
/* the raven: a hoarse croak (phase-modulated, rough), far off */
static struct {
    float pc, pm, inc, amp, tgt, idx, t, dur, rph, lp1, lp2, gl, gr;
    uint8_t on;
} rav;
static void croak(float f, float dur, float lvl)
{
    rav.inc = f / EN_SR;
    rav.t = 0.0f;
    rav.dur = dur;
    rav.tgt = lvl;
    rav.idx = 0.9f;
    rav.on = 1;
}
/* a cold tree creaking: a slow stick-slip (an impulse train gliding) through a wooden resonance */
static struct {
    float ph, r0, r1, t, dur, lvl, y1, y2, c, r2, lp, gl, gr;
    uint8_t on;
} crk;
static void creak(void)
{
    float f = 380.0f + 340.0f * frand(), r = fm_expf(-1.0f / (0.012f * EN_SR)), w = FM_TWO_PI * f / EN_SR;
    crk.c = 2.0f * r * fm_cosf(w);
    crk.r2 = r * r;
    crk.r0 = 14.0f + 14.0f * frand();
    crk.r1 = 45.0f + 50.0f * frand();
    crk.t = 0.0f;
    crk.dur = 1.0f + 1.6f * frand();
    crk.lvl = 0.05f + 0.04f * frand();
    {
        float pan = frand() * 1.6f - 0.8f;
        crk.gl = 1.0f - 0.6f * pan;
        crk.gr = 1.0f + 0.6f * pan;
    }
    crk.on = 1;
    en_creak_ms = en_now_ms ? en_now_ms : 1u;
    DBG_EVENT(EV_CREAK, "a tree creaks");
}
/* a deer's step in the snow: a soft crunch and a thud */
static struct {
    float env, envk, lo, bd, th, lp, gl, gr, pan;
    uint8_t on;
} stp;
static void step(float lvl, float pan)
{
    stp.env = lvl;
    stp.envk = tau(0.03f + 0.02f * frand());
    stp.gl = 1.0f - 0.8f * pan;
    stp.gr = 1.0f + 0.8f * pan;
    stp.on = 1;
}
/* the creek under the ice: a low muffled gurgle and bubbles */
#define NBUB 3
static struct {
    float ph, inc, rise, amp, dec;
} bub[NBUB];
static float ck_lp1, ck_lp2, ck_out, ck_ph1, ck_ph2;
static int32_t bub_left;

/* snow: the hush; a slide (the powder sifting down through the branches, then the whump below) */
static struct {
    float sift, sk, satt, slo, sbd, wh, whk, wl1, wl2, tph, tamp, tk, gl, gr;
    uint8_t on, rising;
} sld;
static void slide(void)
{
    float pan = frand() * 1.6f - 0.8f;
    sld.on = 1;
    sld.rising = 1;
    sld.satt = blk(0.25f);
    sld.sk = fm_expf(-(float)BLK / ((1.1f + 1.2f * frand()) * EN_SR));
    sld.gl = 1.0f - 0.7f * pan;
    sld.gr = 1.0f + 0.7f * pan;
    en_slide_x = (uint8_t)(128.0f + pan * 140.0f);
    en_slide_ms = en_now_ms ? en_now_ms : 1u;
    later(0.45f + 0.5f * frand(), Q_WHUMP, 0, 0.5f + 0.5f * frand(), 0);
    W.slides++;
    DBG_EVENT(EV_SLIDE, "snow slides off a branch");
}

/* calls, on the world's clock: the owl in the dark, the raven by day, a deer now and then, the trees in the cold */
static int32_t owl_left, raven_left, deer_left, creak_left;   /* seconds */
static float life_rate(void) { return par[P_EVENTS] ? fm_exp2f((float)(par[P_EVENTS] - 50) / 25.0f) : 0.0f; }
static int32_t secs(float mean) { return (int32_t)(mean * (0.4f + 1.2f * frand())); }

static void owl_call(void)
{
    static const float T[5] = {0.0f, 0.62f, 0.86f, 1.62f, 2.38f}, D[5] = {0.34f, 0.16f, 0.42f, 0.42f, 0.5f};
    int cand[8], nc = 0, n, i, two = frand() < 0.45f;
    float lvl = 0.05f + 0.025f * frand(), pan = frand() * 1.4f - 0.7f;
    for (n = 60; n <= 70; n++)                   /* a tone of the chord, around 300-450 Hz */
        if ((ch_pcs & pcb(n)) && nc < 8)
            cand[nc++] = n;
    if (!nc)
        return;
    n = cand[irand(nc)];
    owl.pan = pan;
    for (i = (frand() < 0.5f ? 0 : 2); i < 5; i++)
        later(T[i], Q_HOOT, n, D[i], lvl * (i == 3 ? 1.0f : 0.85f));
    if (two) {                                   /* another answers, from further off, a tone lower */
        int m = -1;
        for (i = 0; i < nc; i++)
            if (cand[i] < n)
                m = cand[i];
        if (m < 0)
            for (i = n - 3; i >= 55; i--)
                if (ch_pcs & pcb(i)) {
                    m = i;
                    break;
                }
        if (m > 0) {
            float t0 = 5.0f + 3.0f * frand();
            for (i = 2; i < 5; i++)
                later(t0 + T[i], Q_HOOT, -m, D[i], lvl * 0.6f);
        }
    }
    en_owl_ms = en_now_ms ? en_now_ms : 1u;
    W.calls++;
    en_notes_played++;
    DBG_NOTE(n, lvl, R_OWL);
    DBG_EVENT(EV_OWL, "an owl calls");
}
static void raven_call(void)
{
    int i, n = 2 + irand(2);
    float t = 0.0f, f = 330.0f + 90.0f * frand(), pan = frand() * 1.6f - 0.8f;
    rav.gl = 1.0f - 0.7f * pan;
    rav.gr = 1.0f + 0.7f * pan;
    for (i = 0; i < n; i++) {
        later(t, Q_CROAK, 0, f * (1.0f + 0.04f * (frand() - 0.5f)), 0.22f + 0.1f * frand());
        t += 0.55f + 0.3f * frand();
    }
    en_raven_ms = en_now_ms ? en_now_ms : 1u;
    W.calls++;
    DBG_EVENT(EV_RAVEN, "a raven, far off");
}
static void deer_walk(void)
{
    int i, n = 8 + irand(8);
    float t = 0.0f, dir = frand() < 0.5f ? -1.0f : 1.0f, lvl = 0.06f + 0.03f * frand();
    for (i = 0; i < n; i++) {
        float x = (float)i / (float)(n - 1), pan = dir * (x * 1.4f - 0.7f);
        later(t, Q_STEP, (int)(pan * 100.0f), lvl * (0.75f + 0.25f * fm_sinf(x * FM_PI)), 0);
        t += (i & 1) ? 0.32f + 0.06f * frand() : 0.55f + 0.1f * frand();
    }
    en_deer_ms = en_now_ms ? en_now_ms : 1u;
    en_deer_len = (uint32_t)(t * 1000.0f);
    en_deer_dir = (int8_t)(dir > 0.0f ? 1 : -1);
    W.calls++;
    DBG_EVENT(EV_DEER, "a deer walks by");
}

/* ------------------------------------------------------------- the world --- */
void en_world_fresh(int style, en_world_t *w)
{
    const preset_t *p = pr(style);
    int i;
    for (i = 0; i < (int)sizeof *w; i++)
        ((uint8_t *)w)[i] = 0;
    w->magic = EN_WORLD_MAGIC;
    w->style = (uint8_t)style;
    w->rng = en_hash(0x504E4553u, (uint32_t)style);
    w->snow = (uint16_t)(p->climate * 9);
    w->snow_to = (uint16_t)(p->climate * 8 + wrand(w, 250));
    w->snow_left = (uint16_t)(20 + wrand(w, 30));
    w->load = (uint16_t)(200 + p->climate * 4);
    w->flurry_left = (uint16_t)((50 + wrand(w, 70)) * 16);
    w->clear_left = (uint16_t)((70 + wrand(w, 90)) * 16);
    w->phase = (uint16_t)wrand(w, 65536);
}
int en_world_valid(const en_world_t *w, int style)
{
    return w->magic == EN_WORLD_MAGIC && w->style == style && w->snow <= 1000 && w->snow_to <= 1000 &&
           w->load <= 1000;
}

static int ff_on;                                /* the world runs silently (en_ff) */
static int32_t sec_left;                         /* samples to the world's next second */
static int sec_n;
static int flurry_t = -1, clear_t = -1;          /* seconds into a flurry, a clearing (-1: none) */
static int32_t gust_left;

static void flurry(void)
{
    flurry_t = 0;
    W.flurries++;
    DBG_EVENT(EV_FLURRY, "a flurry");
}
static void clearing(void)
{
    clear_t = 0;
    W.clears++;
    DBG_EVENT(EV_CLEAR, "the sky clears");
}

static void world_minute(void)
{
    const preset_t *p = pr(style_i);
    float rate = weather_rate(par[P_WEATHER]), ev = life_rate();
    uint16_t stepv = (uint16_t)(ev * 16.0f + 0.5f);
    W.minutes++;
    if (W.snow_left > 1)
        W.snow_left = (uint16_t)(W.snow_left - 1);
    else {                                       /* the weather turns */
        int r = wrand(&W, 100), quiet = 45 - p->climate * 2 / 5;
        int s = r < quiet ? wrand(&W, 80) : (int)p->climate * 9 - 250 + wrand(&W, 500);
        W.snow_to = (uint16_t)(s < 0 ? 0 : s > 1000 ? 1000 : s);
        W.snow_left = (uint16_t)((20.0f + (float)wrand(&W, 50)) / rate + 1.0f);
    }
    W.snow = (uint16_t)(snowf * 1000.0f);
    {                                            /* the branches load as it snows; a little melts or blows off */
        int l = (int)W.load + (int)(snowf * 28.0f * rate) - (int)W.load / 150;
        W.load = (uint16_t)(l < 0 ? 0 : l > 1000 ? 1000 : l);
    }
    W.phase = (uint16_t)(W.phase + (uint16_t)(182.0f * rate));   /* (65536 / 360: six hours a swing) */
    if (stepv) {
        if (W.flurry_left > stepv)
            W.flurry_left = (uint16_t)(W.flurry_left - stepv);
        else {
            W.flurry_left = (uint16_t)((60 + wrand(&W, 90) - p->climate / 3) * 16);
            if (flurry_t < 0 && clear_t < 0)
                flurry();
        }
        if (W.clear_left > stepv)
            W.clear_left = (uint16_t)(W.clear_left - stepv);
        else {
            W.clear_left = (uint16_t)((60 + wrand(&W, 100) + p->climate / 2) * 16);
            if (flurry_t < 0 && clear_t < 0)
                clearing();
        }
    }
}

/* a flurry: up over 40 s, held three minutes, down over two; a clearing: up over a minute, held six, down three */
static float flurry_at(int s)
{
    return s < 0 ? 0.0f : s < 40 ? (float)s / 40.0f : s < 220 ? 1.0f : s < 340 ? 1.0f - (float)(s - 220) / 120.0f : 0.0f;
}
static float clear_at(int s)
{
    return s < 0 ? 0.0f : s < 60 ? (float)s / 60.0f : s < 420 ? 1.0f : s < 600 ? 1.0f - (float)(s - 420) / 180.0f : 0.0f;
}

static void world_second(void)
{
    const preset_t *p = pr(style_i);
    float target = (float)W.snow_to * 0.001f, lr = life_rate();
    int tod;
    if (flurry_t >= 0) {
        flurryf = flurry_at(flurry_t);
        target = fm_maxf(target, 0.55f + 0.45f * flurryf);
        if (++flurry_t > 340) {
            flurry_t = -1;
            flurryf = 0.0f;
        }
    }
    if (clear_t >= 0) {
        clearf = clear_at(clear_t);
        target *= 1.0f - clearf;
        if (++clear_t > 600) {
            clear_t = -1;
            clearf = 0.0f;
        }
    }
    snowf += (target - snowf) * (flurry_t >= 0 ? 1.0f / 30.0f : 1.0f / 200.0f);
    en_snow = snowf;
    en_flurry = flurryf;
    en_clear = clearf;
    tod = en_tod_at(style_i, W.phase);
    en_tod = (uint16_t)tod;
    lightf = en_light_at(tod);
    en_light = lightf;
    if (--gust_left <= 0) {                      /* the wind: a new gust or lull every few seconds */
        float base = (float)p->windy * 0.01f * (0.55f + 0.45f * snowf) * (1.0f - 0.35f * clearf);
        float r = frand();
        gust_to = fm_clampf(base * (0.15f + 1.1f * r * r) + 0.5f * flurryf * frand(), 0.0f, 1.0f);
        gust_left = 2 + irand(7);
    }
    if (!ff_on) {
        float slide_p = (float)W.load * 0.001f * (0.004f + 0.03f * gustf * gustf + 0.01f * flurryf);
        if (frand() < slide_p && !sld.on) {
            slide();
            W.load = (uint16_t)(W.load > 140 ? W.load - 60 - irand(80) : W.load / 2);
        }
        if (lr > 0.0f) {
            float dark = 1.0f - lightf;
            if (--owl_left <= 0) {
                owl_left = secs(330.0f / lr);
                if ((p->life & LF_OWL) && dark > 0.4f && en_playing)
                    owl_call();
            }
            if (--raven_left <= 0) {
                raven_left = secs(480.0f / lr);
                if ((p->life & LF_RAVEN) && lightf > 0.45f && en_playing)
                    raven_call();
            }
            if (--deer_left <= 0) {
                deer_left = secs(1300.0f / lr);
                if ((p->life & LF_DEER) && lightf > 0.15f && en_playing)
                    deer_walk();
            }
            if (--creak_left <= 0) {
                creak_left = secs(200.0f / lr / (0.5f + gustf + 0.5f * (1.0f - lightf)));
                if ((p->life & LF_CREAK) && en_playing && !crk.on)
                    creak();
            }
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
    int l, tod;
    snowf = (float)W.snow * 0.001f;
    en_snow = snowf;
    flurry_t = clear_t = -1;
    flurryf = clearf = en_flurry = en_clear = 0.0f;
    tod = en_tod_at(style_i, W.phase);
    en_tod = (uint16_t)tod;
    lightf = en_light = en_light_at(tod);
    gustf = gust_to = (float)pr(style_i)->windy * 0.004f;
    gust_left = 2;
    owl_left = secs(40.0f);
    raven_left = secs(70.0f);
    deer_left = secs(500.0f);
    creak_left = secs(60.0f);
    flake_left = (int32_t)((1.5f + 3.0f * frand()) * EN_SR);
    prev_bell = 0;
    for (l = 0; l < NPAD; l++)
        pad[l].on = 0;
    for (l = 0; l < 4; l++)
        line_v[l] = -1;
    mel_set();
    cp.k = cp.nk = 0;
    cp.sec = SEC_GAP;
    cp.prev_mel = -1;
    cp.left = (int32_t)(0.5f * EN_SR);
    en_section = SEC_GAP;
    chord_set(pr(style_i)->ch[0][0]);
    world_publish();
}

/* a key: a bell at the nearest note of the set */
static void key(int note, int vel)
{
    const preset_t *p = pr(style_i);
    int d, n = -1;
    if (!vel || par[P_TOUCH] == 0)
        return;
    for (d = 0; d < 12 && n < 0; d++) {
        if (p->set & pcb(note + d))
            n = note + d;
        else if (p->set & pcb(note - d))
            n = note - d;
    }
    if (n < 24 || n > 108)
        return;
    bell(n, (0.25f + 0.75f * pf(P_TOUCH)) * (0.5f + 0.5f * (float)vel / 127.0f), R_KEY);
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
    for (i = 0; i < NBELL; i++)
        bv[i].on = 0;
    for (i = 0; i < NPAD; i++) {
        pad[i].on = 0;
        pad[i].amp = pad[i].amp1 = pad[i].tgt = 0.0f;
    }
    for (i = 0; i < 4; i++)
        line_v[i] = -1;
    for (i = 0; i < NPEND; i++)
        pend[i].used = 0;
    mv.on = 0;
    mv.amp = mv.amp1 = mv.tgt = 0.0f;
    owl.on = rav.on = crk.on = stp.on = sld.on = 0;
}

static void play_on(int on)
{
    if (on && !en_playing) {
        en_playing = 1;
        cp.k = cp.nk = 0;
        cp.sec = SEC_GAP;
        cp.left = (int32_t)(0.4f * EN_SR);
        flake_left = (int32_t)((1.0f + 3.0f * frand()) * EN_SR);
    } else if (!on && en_playing) {              /* resting: the pad drifts out; what rings, rings on */
        int i;
        en_playing = 0;
        passage_end(1.0f);
        for (i = 0; i < NPEND; i++)
            if (pend[i].type != Q_WHUMP)
                pend[i].used = 0;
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
                passage_end(2.5f);
                cp.k = cp.nk = 0;
            }
            break;
        case C_FF: ff(b); break;
        case C_EVENT:
            if (a == EV_FLURRY && flurry_t < 0)
                flurry();
            else if (a == EV_CLEAR && clear_t < 0)
                clearing();
            else if (a == EV_OWL)
                owl_call();
            else if (a == EV_RAVEN)
                raven_call();
            else if (a == EV_DEER)
                deer_walk();
            else if (a == EV_SLIDE && !sld.on)
                slide();
            else if (a == EV_CREAK)
                creak();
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
    sec_left = (int32_t)EN_SR;
    sec_n = 0;
    en_world_fresh(0, &W);
    world_take();
}

static float hp_l, hp_r, lev, vu_acc_l, vu_acc_r, musg, natg;
static uint32_t vu_n;
/* the wind: two state-variable filters on noise, one an ear */
static float w_lo[2], w_bd[2], w_ph;
/* the hush */
static float h_lp[2], h_hp[2];

static void render_pad(uint32_t n)
{
    int i, voices = 0;
    uint32_t j;
    float glow = pf(P_GLOW) * (0.45f + 0.55f * lightf), lv = 0.0f;
    for (i = 0; i < NPAD; i++) {
        pad_t *v = &pad[i];
        float a0, a1, da, ph1, ph2, phg, i1, i2, ig, a2, ag, gl, gr, m;
        if (!v->on)
            continue;
        v->amp1 += (v->tgt - v->amp1) * (v->tgt > v->amp1 ? v->ka : v->kr);
        v->amp += (v->amp1 - v->amp) * (v->tgt > v->amp ? v->ka : v->kr);
        if (v->tgt <= 0.0f && v->amp < 2e-5f) {
            v->on = 0;
            continue;
        }
        voices++;
        lv += v->amp;
        v->br = wrap1(v->br + v->brk);
        v->tw = wrap1(v->tw + v->twk);
        m = v->amp * (1.0f + 0.14f * sn(v->br)) * musg;
        a0 = v->out;
        a1 = m;
        v->out = m;
        da = (a1 - a0) / (float)n;
        {
            float tw = sn(v->tw);
            a2 = 0.1f + 0.32f * glow;
            ag = v->incg > 0.0f ? (0.02f + 0.1f * glow) * (0.3f + 0.7f * tw * tw) : 0.0f;
        }
        ph1 = v->ph1, ph2 = v->ph2, phg = v->phg, i1 = v->inc1, i2 = v->inc2, ig = v->incg, gl = v->gl, gr = v->gr;
        for (j = 0; j < n; j++) {
            float p2, s;
            ph1 = wrap1(ph1 + i1);
            ph2 = wrap1(ph2 + i2);
            phg = wrap1(phg + ig);
            p2 = ph1 + ph1;
            p2 = p2 >= 1.0f ? p2 - 1.0f : p2;
            s = (sn(ph1) + sn(ph2) + a2 * sn(p2) + ag * sn(phg)) * a0;
            padl[j] += s * gl;
            padr[j] += s * gr;
            a0 += da;
        }
        v->ph1 = ph1, v->ph2 = ph2, v->phg = phg;
    }
    en_pad = fm_minf(lv * 9.0f, 1.0f);
    en_voices = (uint8_t)voices;
}

static void render_mel(uint32_t n)
{
    uint32_t j;
    float a0, a1, da, ph, inc, vd, h2, h3, br, nlp, nhp, lp, lpa, ba;
    if (!mv.on)
        return;
    mv.amp1 += (mv.tgt - mv.amp1) * (mv.tgt > mv.amp1 ? mv.ka : mv.kr);
    a0 = mv.amp;
    mv.amp += (mv.amp1 - mv.amp) * (mv.tgt > mv.amp ? mv.ka : mv.kr);
    if (mv.tgt <= 0.0f && mv.amp < 2e-5f) {
        mv.on = 0;
        en_mel = 0.0f;
        return;
    }
    en_mel = fm_minf(mv.amp * 14.0f, 1.0f);
    mv.inc += (mv.inc_to - mv.inc) * 0.12f;     /* the slur */
    mv.held += (float)n / EN_SR;
    mv.vib = wrap1(mv.vib + mv.vibk);
    vd = 0.0035f * fm_clampf((mv.held - 0.8f) * 0.6f, 0.0f, 1.0f);
    inc = mv.inc * (1.0f + vd * sn(mv.vib));
    a0 *= musg;
    a1 = mv.amp * musg;
    da = (a1 - a0) / (float)n;
    ph = mv.ph, h2 = mv.h2, h3 = mv.h3, br = mv.br, nlp = mv.nlp, nhp = mv.nhp, lp = mv.lp;
    lpa = onepole(900.0f + 1600.0f * pf(P_GLOW) * (0.5f + 0.5f * lightf));
    ba = onepole(1400.0f);
    for (j = 0; j < n; j++) {
        float p2, p3, s, z;
        ph = wrap1(ph + inc);
        p2 = ph + ph;
        p2 = p2 >= 1.0f ? p2 - 1.0f : p2;
        p3 = p2 + ph;
        p3 = p3 >= 1.0f ? p3 - 1.0f : p3;
        z = noise(&nrng3);
        nlp += (z - nlp) * ba;
        nhp += (nlp - nhp) * 0.08f;
        s = sn(ph) + h2 * sn(p2) + h3 * sn(p3) + br * (nlp - nhp) * 3.0f;
        lp += (s - lp) * lpa;
        melb[j] += lp * a0;
        a0 += da;
    }
    mv.ph = ph, mv.nlp = nlp, mv.nhp = nhp, mv.lp = lp;
}

static void render_bells(uint32_t n)
{
    int i, m, k = 0;
    uint32_t j;
    float vb[BLK];
    for (i = 0; i < NBELL; i++) {
        bv_t *v = &bv[i];
        float nz = v->nz, nzk = v->nzk, nza = v->nza, nlp = v->nzlp, gl, gr;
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
        if (v->nm > 1 && v->lvl < 1.5e-3f)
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
        gl = v->gl, gr = v->gr;
        for (j = 0; j < n; j++) {
            bell_l[j] += vb[j] * gl;
            bell_r[j] += vb[j] * gr;
        }
        if (v->lvl < 4e-5f && v->nz < 1e-5f)
            v->on = 0;
    }
    if (k)
        en_voices = (uint8_t)(en_voices + k);
}

/* the forest: wind in the needles, the creek under the ice, the owl, the raven, a creak, a deer's steps */
static void render_forest(uint32_t n)
{
    const preset_t *p = pr(style_i);
    uint32_t j;
    float wl, fc, f, ql = 1.25f;
    int c;
    gustf += (gust_to - gustf) * fm_minf((float)n / (EN_SR * 2.2f), 1.0f);
    en_gust = gustf;
    /* the wind: the gusts raise its pitch and its level; a slow sway between the ears */
    wl = natg * pf(P_WIND) * 2.0f * (0.05f + 0.95f * gustf) * gustf * (1.0f - 0.35f * (1.0f - lightf)) * 0.24f;
    fc = 380.0f + 1300.0f * gustf;
    f = FM_TWO_PI * fc / EN_SR;
    w_ph = wrap1(w_ph + (float)n * 0.07f / EN_SR);
    if (wl > 1e-6f) {
        float sw = 0.18f * sn(w_ph), gl0 = wl * (1.0f - sw), gr0 = wl * (1.0f + sw);
        for (c = 0; c < 2; c++) {
            float lo = w_lo[c], bd = w_bd[c], g = c ? gr0 : gl0, *o = c ? forr : forl;
            uint32_t *s = c ? &nrng2 : &nrng;
            for (j = 0; j < n; j++) {
                float x = noise(s), hi = x - lo - ql * bd;
                bd += f * hi;
                lo += f * bd;
                o[j] += (bd + 0.35f * lo) * g;
            }
            w_lo[c] = lo, w_bd[c] = bd;
        }
    }
    /* the creek under the ice: a low gurgle that swells and ebbs, bubbles, all muffled */
    if (p->creek && natg > 0.0f) {
        float cl = natg * (float)p->creek * 0.01f * 0.32f, ca = onepole(260.0f), oa = onepole(900.0f), babble;
        ck_ph1 = wrap1(ck_ph1 + (float)n * 0.31f / EN_SR);
        ck_ph2 = wrap1(ck_ph2 + (float)n * 0.083f / EN_SR);
        babble = 0.55f + 0.3f * sn(ck_ph1) + 0.15f * sn(ck_ph2);
        bub_left -= (int32_t)n;
        if (bub_left <= 0) {
            int b;
            for (b = 0; b < NBUB && bub[b].amp > 1e-4f; b++)
                ;
            if (b < NBUB) {
                bub[b].ph = 0.0f;
                bub[b].inc = (260.0f + 520.0f * frand()) / EN_SR;
                bub[b].rise = 1.0f + (2.0f + 6.0f * frand()) / EN_SR;
                bub[b].amp = (0.3f + 0.7f * frand()) * babble;
                bub[b].dec = tau(0.012f + 0.03f * frand());
            }
            bub_left = (int32_t)((0.05f + 0.35f * frand() * frand()) / babble * EN_SR);
        }
        for (j = 0; j < n; j++) {
            float x = noise(&nrng3), s;
            int b;
            ck_lp1 += (x - ck_lp1) * ca;
            ck_lp2 += (ck_lp1 - ck_lp2) * ca;
            s = ck_lp2 * 2.6f * babble;
            for (b = 0; b < NBUB; b++)
                if (bub[b].amp > 1e-4f) {
                    bub[b].ph = wrap1(bub[b].ph + bub[b].inc);
                    bub[b].inc *= bub[b].rise;
                    s += sn(bub[b].ph) * bub[b].amp * 0.35f;
                    bub[b].amp *= bub[b].dec;
                }
            ck_out += (s - ck_out) * oa;
            forl[j] += ck_out * cl * 1.15f;
            forr[j] += ck_out * cl * 0.85f;
        }
    }
    /* the owl */
    if (owl.on) {
        float env, tt = owl.t / owl.dur, sag = tt < 0.15f ? -0.03f * (1.0f - tt / 0.15f) : -0.05f * (tt - 0.15f);
        float inc = owl.f0 * (1.0f + sag) / EN_SR, a0 = owl.amp, a1, lpa = onepole(1300.0f);
        env = tt < 0.12f ? tt / 0.12f : tt < 0.7f ? 1.0f : tt < 1.0f ? (1.0f - tt) / 0.3f : 0.0f;
        owl.amp = owl.tgt * env * env * natg * 0.7f;
        a1 = owl.amp;
        for (j = 0; j < n; j++) {
            float a = a0 + (a1 - a0) * (float)j / (float)n, s;
            owl.ph = wrap1(owl.ph + inc);
            s = sn(owl.ph) + 0.06f * noise(&nrng3);
            owl.lp1 += (s - owl.lp1) * lpa;
            owl.lp2 += (owl.lp1 - owl.lp2) * lpa;
            farl[j] += owl.lp2 * a * owl.gl;
            farr[j] += owl.lp2 * a * owl.gr;
        }
        owl.t += (float)n / EN_SR;
        if (owl.t > owl.dur)
            owl.on = 0;
    }
    /* the raven */
    if (rav.on) {
        float tt = rav.t / rav.dur, env = tt < 0.08f ? tt / 0.08f : tt < 0.75f ? 1.0f : tt < 1.0f ? (1.0f - tt) / 0.25f : 0.0f;
        float a0 = rav.amp, a1, lpa = onepole(1500.0f), idx = 1.6f * (1.0f - 0.5f * tt), inc = rav.inc * (1.0f - 0.06f * tt);
        rav.amp = rav.tgt * env * natg * 0.036f;
        a1 = rav.amp;
        for (j = 0; j < n; j++) {
            float a = a0 + (a1 - a0) * (float)j / (float)n, s, pc;
            rav.pm = wrap1(rav.pm + inc);
            rav.pc = wrap1(rav.pc + inc);
            rav.rph = wrap1(rav.rph + 33.0f / EN_SR);
            pc = rav.pc + idx * 0.16f * sn(rav.pm) + 1.0f;
            pc -= (float)(int32_t)pc;
            s = sn(pc) * (0.75f + 0.25f * sn(rav.rph));
            rav.lp1 += (s - rav.lp1) * lpa;
            rav.lp2 += (rav.lp1 - rav.lp2) * lpa;
            farl[j] += rav.lp2 * a * rav.gl;
            farr[j] += rav.lp2 * a * rav.gr;
        }
        rav.t += (float)n / EN_SR;
        if (rav.t > rav.dur)
            rav.on = 0;
    }
    /* a creak */
    if (crk.on) {
        float tt = crk.t / crk.dur, env = fm_sinf(fm_clampf(tt, 0.0f, 1.0f) * FM_PI), rate, a, lpa = onepole(1700.0f);
        rate = (crk.r0 + (crk.r1 - crk.r0) * env) / EN_SR;
        a = crk.lvl * env * env * natg;
        for (j = 0; j < n; j++) {
            float x = 0.0f, y;
            crk.ph += rate;
            if (crk.ph >= 1.0f) {
                crk.ph -= 1.0f;
                x = a * 0.012f * (0.8f + 0.4f * frand());
            }
            y = crk.c * crk.y1 - crk.r2 * crk.y2 + x;
            crk.y2 = crk.y1;
            crk.y1 = y;
            crk.lp += (y - crk.lp) * lpa;
            farl[j] += crk.lp * crk.gl;
            farr[j] += crk.lp * crk.gr;
        }
        crk.t += (float)n / EN_SR;
        if (crk.t > crk.dur + 0.05f) {
            crk.on = 0;
            crk.y1 = crk.y2 = 0.0f;
        }
    }
    /* a step: a crunch (noise through a soft band) and a thud */
    if (stp.on) {
        float fb = FM_TWO_PI * 1100.0f / EN_SR, ta = onepole(140.0f);
        for (j = 0; j < n; j++) {
            float x = noise(&nrng) * stp.env, hi = x - stp.lo - 1.6f * stp.bd;
            stp.bd += fb * hi;
            stp.lo += fb * stp.bd;
            stp.th += (x - stp.th) * ta;
            {
                float s = (stp.bd * 0.9f + stp.th * 3.0f) * natg;
                forl[j] += s * stp.gl;
                forr[j] += s * stp.gr;
            }
            stp.env *= stp.envk;
        }
        if (stp.env < 1e-5f)
            stp.on = 0;
    }
}

/* the snow: the hush (soft, airy, as thick as the snowfall), the slides */
static void render_snow(uint32_t n)
{
    uint32_t j;
    float hl = fm_sqrtf(snowf) * (0.25f + 0.75f * snowf) * 0.07f * (en_playing ? 1.0f : 0.0f);
    static float hg;
    float la = onepole(5200.0f), ha = onepole(1400.0f);
    hg += (hl - hg) * fm_minf((float)n / (EN_SR * 2.0f), 1.0f);
    if (hg * g_snow > 1e-6f)
        for (j = 0; j < n; j++) {
            float a = noise(&nrng), b = noise(&nrng2);
            h_lp[0] += (a - h_lp[0]) * la;
            h_lp[1] += (b - h_lp[1]) * la;
            h_hp[0] += (h_lp[0] - h_hp[0]) * ha;
            h_hp[1] += (h_lp[1] - h_hp[1]) * ha;
            snl[j] += (h_lp[0] - h_hp[0]) * hg * g_snow;
            snr[j] += (h_lp[1] - h_hp[1]) * hg * g_snow;
        }
    if (sld.on) {
        float fb = FM_TWO_PI * 2600.0f / EN_SR, wa = onepole(150.0f), s0 = sld.sift, s1, w0 = sld.wh, w1;
        float tinc = 52.0f / EN_SR;
        if (sld.rising) {
            sld.sift += (1.0f - sld.sift) * sld.satt;
            if (sld.sift > 0.95f)
                sld.rising = 0;
        } else {
            sld.sift *= sld.sk;
        }
        sld.wh *= sld.whk;
        s1 = sld.sift;
        w1 = sld.wh;
        for (j = 0; j < n; j++) {
            float t = (float)j / (float)n, x = noise(&nrng3), hi, s, sa = (s0 + (s1 - s0) * t) * 0.07f;
            float wa1 = (w0 + (w1 - w0) * t);
            hi = x - sld.slo - 1.5f * sld.sbd;
            sld.sbd += fb * hi;
            sld.slo += fb * sld.sbd;
            sld.wl1 += (x - sld.wl1) * wa;
            sld.wl2 += (sld.wl1 - sld.wl2) * wa;
            sld.tph = wrap1(sld.tph + tinc);
            s = sld.sbd * sa + (sld.wl2 * 1.4f + sn(sld.tph) * 0.05f) * wa1;
            snl[j] += s * sld.gl * g_snow;
            snr[j] += s * sld.gr * g_snow;
        }
        if (!sld.rising && sld.sift < 1e-4f && sld.wh < 1e-4f)
            sld.on = 0;
    }
}

static void render_space(uint32_t n)
{
    uint32_t j;
    float room = pf(P_ROOM), damp = 0.48f - 0.22f * pf(P_GLOW) * lightf + 0.1f * (1.0f - room);
    float wet = 0.3f + 0.55f * room;
    int i;
    float t60 = 1.2f + 5.0f * room;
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
        outl[j] += yl * wet;
        outr[j] += yr * wet;
    }
}

/* the buses into the mix and the room's sends: the music wetter, the forest near nearly dry, the far calls wetter */
static void mix_buses(uint32_t n)
{
    uint32_t j;
    float room = pf(P_ROOM), sp = (0.3f + 0.45f * room) * g_pad, sm = 0.3f * g_pad, sb = (0.45f + 0.3f * room) * g_flake;
    float gp = g_pad, gb = g_flake, gf = g_forest, ml = 0.95f, mr = 0.9f;
    for (j = 0; j < n; j++) {
        float pl = padl[j], pr = padr[j], m = melb[j], bl = bell_l[j], br = bell_r[j];
        float fl = forl[j], fr = forr[j], al = farl[j], ar = farr[j];
        outl[j] = gp * (pl + m * ml) + gb * bl + gf * (fl + al) + snl[j];
        outr[j] = gp * (pr + m * mr) + gb * br + gf * (fr + ar) + snr[j];
        rvin[j] = sp * (pl + pr) + sm * m + sb * (bl + br) + gf * ((fl + fr) * 0.03f + (al + ar) * 0.55f) +
                  (snl[j] + snr[j]) * 0.08f;
    }
}

static void render_bus(int32_t *out, uint32_t n, float gain)
{
    uint32_t j;
    float hp_a = onepole(28.0f), lv_rel = tau(0.6f), lv_att = 1.0f - tau(0.003f);
    for (j = 0; j < n; j++) {
        float l = outl[j], r = outr[j], x, vol;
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
            int nn, type;
            float pa, pb;
            pend[i].wait -= k;
            if (pend[i].wait > 0)
                continue;
            nn = pend[i].n, type = pend[i].type, pa = pend[i].a, pb = pend[i].b;
            pend[i].used = 0;                    /* (free now: what it starts may take its slot) */
            switch (type) {
            case Q_BELL:
                if (fits(nn, ch_pcs))
                    bell(nn, pa, R_BELL);
                break;
            case Q_MEL: mel_on(nn, pa, pb); break;
            case Q_MOFF: mel_off(); break;
            case Q_HOOT:                         /* (a second owl, n < 0: the other side) */
                hoot(mtof((float)(nn < 0 ? -nn : nn)), pa, pb, nn < 0 ? -owl.pan : owl.pan);
                break;
            case Q_CROAK: croak(pa, pb, 1.0f); break;
            case Q_STEP: step(pa, (float)nn * 0.01f); break;
            case Q_WHUMP:
                sld.wh = 0.075f * pa;
                sld.whk = fm_expf(-(float)BLK / (0.22f * EN_SR));
                sld.tph = 0.0f;
                break;
            }
        }
}

void en_render(int32_t *out, uint32_t n, uint32_t gain_q12)
{
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 2.0f;
    static uint32_t pub;
    drain();
    g_pad = en_mix_gain(par[P_MPAD]);
    g_flake = en_mix_gain(par[P_MFLAKE]);
    g_forest = en_mix_gain(par[P_MFOREST]);
    g_snow = en_mix_gain(par[P_MSNOW]);
    while (n) {
        uint32_t k = n > BLK ? BLK : n, j;
        float mt = 1.0f - 0.3f * (1.0f - lightf), nt = en_playing ? 1.0f : 0.0f, kk = (float)k / (EN_SR * 3.0f);
        musg += (mt - musg) * fm_minf(kk, 1.0f);   /* dark: the music a little quieter */
        natg += (nt - natg) * fm_minf(kk, 1.0f);   /* resting: the forest fades too */
        if (en_playing) {
            sec_left -= (int32_t)k;
            while (sec_left <= 0) {
                sec_left += (int32_t)EN_SR;
                world_second();
            }
            music((int32_t)k);
            flakes((int32_t)k);
        }
        pending((int32_t)k);
        clock_ms(k);
        for (j = 0; j < k; j++)
            padl[j] = padr[j] = melb[j] = bell_l[j] = bell_r[j] = forl[j] = forr[j] = farl[j] = farr[j] = snl[j] =
                snr[j] = 0.0f;
        render_pad(k);
        render_mel(k);
        render_bells(k);
        render_forest(k);
        render_snow(k);
        mix_buses(k);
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
