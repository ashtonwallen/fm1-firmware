/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * WEATHERVANE: ashtonwallen, 2026 */
/* The instrument (vane.h). One compilation unit, -O2. The command queue, the room and the bus are AMB-1's shape, by
 * way of FELT PIANO and GLASS HARP; the wires' voice and their retuning are RIGGING's. */
#include "vane.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Wind", 0, 100, 50},   {"Gusts", 0, 100, 50},  {"Fronts", 0, 100, 50}, {"Day", 0, 100, 50},
    {"Tone", 0, 100, 50},   {"Breath", 0, 100, 35}, {"Whirr", 0, 100, 50},  {"Room", 0, 100, 40},
    {"Width", 0, 100, 60},  {"Pings", 0, 100, 50},  {"Touch", 0, 100, 70},
    {"Wires", 0, 100, 80},  {"Buoy", 0, 100, 80},   {"Station", 0, 100, 80}, {"Weather", 0, 100, 64},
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
/* Day: 30 minutes at the bottom, about 85 in the middle, 4 hours at the top */
float en_day_minutes(int v) { return 30.0f * fm_exp2f((float)(v < 0 ? 0 : v > 100 ? 100 : v) * 0.03f); }

void en_param_text(int i, int v, char *buf)
{
    if (i == P_DAY) {
        uint32_t m = (uint32_t)(en_day_minutes(v) + 0.5f);
        if (m < 120u) {
            put_s(put_u(buf, m), " min");
        } else {
            char *e = put_s(put_u(buf, m / 60u), " h");
            if (m % 60u >= 5u) {
                e = put_s(e, " ");
                put_s(put_u(e, m % 60u / 5u * 5u), " min");
            }
        }
    } else if ((i == P_WHIRR || i == P_TOUCH) && v <= 0) {
        put_s(buf, "Off");
    } else if (i == P_FRONTS && v <= 0) {
        put_s(buf, "None");
    } else if (i >= P_MWIRES && i <= P_MWEATHER) {   /* the mix: in dB */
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

static const char *const PHASE_NAME[PH_N] = {"calm", "front coming", "gale", "clearing", "settling"};
const char *en_phase_name(int ph, float gale)
{
    if (ph == PH_GALE)
        return gale > 0.55f ? "gale" : gale > 0.25f ? "strong wind" : "fresh wind";
    return PHASE_NAME[(unsigned)ph < PH_N ? ph : 0];
}
static const char *const COMPASS[16] = {"N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE",
                                         "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW"};
const char *en_compass(int deg) { return COMPASS[((deg % 360 + 360) % 360 * 2 + 22) / 45 % 16]; }

uint32_t en_hash(uint32_t base, uint32_t no)
{
    uint32_t h = base ^ (no * 0x9E3779B9u);
    h ^= h >> 16;
    h *= 0x7FEB352Du;
    h ^= h >> 15;
    h *= 0x846CA68Bu;
    h ^= h >> 16;
    return h;
}

/* ------------------------------------------------------------- stations --- */
/* a chord: its tones in cents above the station's tonic (the first its root, the next two its "triad", the ones the
 * middle wires may take; the low wires take the root and a fifth above it only; the rest colours) */
typedef struct {
    const char *q;
    uint8_t n;
    int16_t c[5];
} chord_t;
/* a station: the user's ten (Wind Gusts Fronts Day, Tone Breath Whirr Room, Width Pings), its key, its chords, the
 * ring round the compass (ring[0] the sector its prevailing wind blows from; ring[1..3] veered, the brighter
 * chords; ring[7..5] backed, the darker ones), the prevailing wind, the wires' register, the buoy's seconds between
 * pings, how wet its fronts are (tenths), its sky */
typedef struct {
    const char *name, *mode;
    int8_t v[P_NSTYLE];
    uint8_t tonic;
    chord_t ch[6];
    uint8_t ring[8];
    int16_t prev;
    int8_t reg;
    uint8_t buoy, wet, sky;
} style_t;

static const style_t STYLES[EN_NSTYLES] = {
    /*                         Win Gus Fro Day  Ton Bre Whi Roo  Wid Pin */
    {"Copper Cockerel", "Dorian", {50, 50, 50, 50, 50, 35, 50, 40, 60, 50}, 2,
     {{"m9", 5, {0, 300, 700, 1000, 200}}, {"maj9", 5, {300, 700, 1000, 200, 500}},
      {"6/9", 5, {1000, 200, 500, 700, 0}}, {"6/9", 5, {500, 900, 0, 200, 700}},
      {"m11", 5, {200, 500, 900, 0, 700}}, {"m11", 5, {700, 1000, 200, 500, 0}}},
     {0, 1, 2, 3, 4, 5, 4, 5}, 225, 0, 9, 10, 0},
    {"Stevenson Screen", "major pentatonic", {38, 35, 25, 55, 65, 30, 55, 35, 65, 55}, 7,
     {{"6/9", 5, {0, 400, 700, 900, 200}}, {"m11", 5, {900, 0, 400, 700, 200}},
      {"9sus4", 5, {200, 700, 900, 0, 400}}, {"6sus4", 5, {700, 0, 200, 400, 900}},
      {"add9", 4, {0, 400, 700, 200, 0}}, {"add9", 4, {0, 400, 700, 200, 0}}},
     {0, 3, 2, 3, 4, 1, 2, 1}, 270, 3, 7, 6, 1},
    {"Mackerel Sky", "Mixolydian", {45, 45, 40, 50, 60, 40, 50, 45, 60, 45}, 9,
     {{"add9", 4, {0, 400, 700, 200, 0}}, {"m11", 5, {900, 0, 400, 700, 200}},
      {"6/9", 5, {500, 900, 0, 200, 700}}, {"m11", 5, {200, 500, 900, 0, 700}},
      {"maj9", 5, {1000, 200, 500, 900, 0}}, {"m11", 5, {700, 1000, 200, 500, 0}}},
     {0, 2, 4, 5, 3, 5, 3, 1}, 240, 2, 11, 7, 2},
    {"Rising Slowly", "Lydian", {35, 30, 30, 65, 45, 45, 45, 55, 55, 40}, 5,
     {{"maj7#11", 5, {0, 400, 700, 1100, 600}}, {"m9", 5, {400, 700, 1100, 200, 600}},
      {"maj9", 5, {700, 1100, 200, 600, 900}}, {"m11", 5, {1100, 200, 600, 900, 400}},
      {"6/9", 5, {200, 600, 900, 1100, 400}}, {"m7", 4, {900, 0, 400, 700, 0}}},
     {0, 2, 4, 2, 3, 5, 3, 1}, 300, -2, 13, 8, 3},
    {"Squally Later", "Aeolian", {62, 75, 80, 40, 50, 40, 50, 35, 70, 50}, 4,
     {{"m9", 5, {0, 300, 700, 1000, 200}}, {"maj9", 5, {800, 0, 300, 700, 1000}},
      {"m11", 5, {500, 800, 0, 300, 1000}}, {"6/9", 5, {300, 700, 1000, 0, 500}},
      {"add9", 4, {1000, 200, 500, 0, 0}}, {"m11", 5, {700, 1000, 200, 500, 0}}},
     {0, 3, 4, 1, 2, 1, 2, 5}, 200, 0, 8, 13, 4},
    {"Moderate or Good", "major", {55, 40, 45, 50, 55, 30, 55, 35, 60, 60}, 0,
     {{"maj9", 5, {0, 400, 700, 1100, 200}}, {"m9", 5, {900, 0, 400, 700, 1100}},
      {"maj9", 5, {500, 900, 0, 400, 700}}, {"m11", 5, {200, 500, 900, 0, 700}},
      {"6/9", 5, {700, 1100, 200, 400, 900}}, {"m7", 4, {400, 700, 1100, 200, 0}}},
     {0, 2, 4, 3, 1, 5, 1, 5}, 250, 2, 10, 8, 5},
    {"Barograph Ink", "major", {42, 40, 45, 60, 40, 35, 45, 55, 60, 45}, 10,
     {{"maj9", 5, {0, 400, 700, 1100, 200}}, {"m9", 5, {900, 0, 400, 700, 1100}},
      {"maj7#11", 5, {500, 900, 0, 400, 1100}}, {"m9", 5, {200, 500, 900, 0, 400}},
      {"9sus4", 5, {700, 0, 200, 500, 900}}, {"m7", 4, {400, 700, 1100, 200, 0}}},
     {0, 2, 3, 4, 1, 5, 1, 5}, 230, -3, 12, 10, 6},
    {"Isobar", "just tuning", {45, 35, 35, 60, 45, 50, 40, 55, 60, 35}, 0,
     {{"4:5:6:9", 4, {0, 386, 702, 204, 0}}, {"4:6:7:9", 4, {0, 702, 969, 204, 0}},
      {"6:7:9", 3, {702, 969, 204, 0, 0}}, {"4:5:6", 3, {702, 1088, 204, 0, 0}},
      {"8:10:12:15", 4, {0, 386, 702, 1088, 0}}, {"4:5:6:9", 4, {0, 386, 702, 204, 0}}},
     {0, 4, 3, 2, 1, 2, 1, 1}, 270, 0, 14, 8, 7},
    {"Occluded", "Phrygian", {58, 60, 85, 45, 35, 55, 45, 50, 65, 45}, 1,
     {{"m7", 4, {0, 300, 700, 1000, 0}}, {"maj9", 5, {800, 0, 300, 700, 1000}},
      {"m11", 5, {500, 800, 0, 300, 1000}}, {"maj9", 5, {100, 500, 800, 0, 300}},
      {"m9", 5, {1000, 100, 500, 800, 0}}, {"add9", 4, {300, 700, 1000, 500, 0}}},
     {0, 1, 5, 4, 3, 2, 3, 2}, 180, -2, 9, 14, 8},
    {"Sule Skerry", "minor pentatonic", {70, 70, 75, 45, 55, 45, 60, 30, 75, 55}, 11,
     {{"m11", 5, {0, 300, 700, 1000, 500}}, {"6/9", 5, {300, 700, 1000, 0, 500}},
      {"9sus4", 5, {500, 1000, 0, 300, 700}}, {"6sus4", 5, {1000, 300, 500, 700, 0}},
      {"m7sus4", 4, {700, 0, 500, 1000, 0}}, {"m11", 5, {0, 300, 700, 1000, 500}}},
     {0, 1, 3, 1, 2, 4, 2, 4}, 250, 0, 8, 12, 9},
    {"Station Cat", "major", {32, 30, 20, 75, 40, 35, 40, 50, 55, 35}, 8,
     {{"6/9", 5, {0, 400, 700, 900, 200}}, {"m9", 5, {900, 0, 400, 700, 1100}},
      {"maj9", 5, {500, 900, 0, 400, 700}}, {"6/9", 5, {700, 1100, 200, 400, 900}},
      {"m11", 5, {200, 500, 900, 0, 700}}, {"m7", 4, {400, 700, 1100, 200, 0}}},
     {0, 3, 2, 4, 1, 5, 1, 5}, 260, -4, 15, 6, 10},
    {"Wet Bulb", "suspended", {40, 45, 55, 55, 50, 60, 45, 50, 60, 50}, 9,
     {{"5ths", 4, {0, 700, 200, 900, 0}}, {"5ths", 4, {700, 200, 900, 400, 0}},
      {"m7sus4", 5, {900, 200, 400, 700, 0}}, {"9sus4", 4, {200, 700, 900, 400, 0}},
      {"6/9", 5, {0, 400, 700, 900, 200}}, {"sus2", 3, {500, 700, 0, 0, 0}}},
     {0, 4, 1, 3, 2, 3, 0, 5}, 160, 1, 11, 14, 11},
};
static const style_t *sty(int i) { return &STYLES[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return sty(i)->name; }
const char *en_style_mode(int i) { return sty(i)->mode; }
int en_style_tonic(int i) { return sty(i)->tonic; }
int en_style_sky(int i) { return sty(i)->sky; }
void en_style_recipe(int i, int16_t *par)
{
    int k;
    for (k = 0; k < P_NSTYLE; k++)
        par[k] = sty(i)->v[k];
}
int en_style_ring(int i, int sector, int16_t *cents)
{
    const chord_t *c = &sty(i)->ch[sty(i)->ring[(sector % 8 + 8) % 8]];
    int k;
    for (k = 0; k < c->n; k++)
        cents[k] = c->c[k];
    return c->n;
}
static int home_sector(int st) { return ((sty(st)->prev + 22) / 45) % 8; }

/* ------------------------------------------------------------ commands --- */
enum { C_SET, C_STYLE, C_PLAY, C_NEXT, C_HOLD, C_FF, C_EVENT, C_NOTE, C_WORLD, C_PANIC };
#define QN 64u
static uint32_t q[QN];
static volatile uint32_t q_w, q_r;
static void post(uint32_t c, int a, int b)
{
    uint32_t w = q_w;
    if (w - q_r >= QN)
        return;
    q[w % QN] = c << 24 | ((uint32_t)a & 0xFFu) << 16 | ((uint32_t)b & 0xFFFFu);
    BARRIER();
    q_w = w + 1;
}
static const en_world_t *world_in;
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
void en_hold(int on) { post(C_HOLD, on, 0); }
void en_ff(int minutes) { post(C_FF, 0, minutes); }
void en_event(int kind) { post(C_EVENT, kind, 0); }
void en_note(int note, int vel) { post(C_NOTE, note, vel); }
void en_panic(void) { post(C_PANIC, 0, 0); }

/* -------------------------------------------------------------- state --- */
volatile uint8_t en_playing, en_style_i, en_held, en_phase, en_sector, en_beaufort, en_voices;
volatile float en_dir, en_wind, en_gust, en_rot, en_rain, en_press = 1020.0f, en_trend, en_dp, en_gale;
volatile float en_wire_amp[EN_NW];
volatile uint8_t en_wire_pc[EN_NW];
volatile float en_whirr;
volatile uint8_t en_whirr_pc, en_ping_pc;
volatile uint32_t en_ping_ms, en_tick_ms;
volatile float en_tele, en_creak, en_swell_ph, en_swell;
volatile float en_vu_l, en_vu_r;
volatile uint32_t en_now_ms;
volatile uint32_t en_n_chords, en_n_gusts, en_n_pings, en_n_onsets, en_n_ticks, en_n_teles, en_n_creaks;
#ifdef EN_HOST
void (*en_dbg_note)(uint32_t ms, float midi, float vel, int role);
void (*en_dbg_chord)(uint32_t ms, int sector, const int16_t *pcs, int n, unsigned safe);
void (*en_dbg_event)(uint32_t ms, const char *what);
#define DBG_NOTE(m, v, r)                                                                                          \
    do {                                                                                                           \
        en_n_onsets++;                                                                                             \
        if (en_dbg_note)                                                                                           \
            en_dbg_note(en_now_ms, (m), (v), (r));                                                                 \
    } while (0)
#define DBG_EVENT(w)                                                                                               \
    do {                                                                                                           \
        if (en_dbg_event)                                                                                          \
            en_dbg_event(en_now_ms, (w));                                                                          \
    } while (0)
#else
#define DBG_NOTE(m, v, r) (en_n_onsets++)
#define DBG_EVENT(w) ((void)0)
#endif

static int16_t par[P_NPARAMS];
static float ride_ms, ride_g;                    /* the rider (render_bus) */
static int style_i;
static uint32_t wrng = 0x5756414Eu, nr1 = 0x2545F491u, nr2 = 0x9E3779B9u;
static uint32_t ms_rem;
static int ff_on;
static float g_wires, g_buoy, g_station, g_weather, play_g;

static inline uint32_t xs(uint32_t *s)          /* Marsaglia's xorshift (13, 17, 5) */
{
    uint32_t x = *s;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *s = x;
    return x;
}
static float wrand(void) { return (float)(xs(&wrng) >> 8) * (1.0f / 16777216.0f); }   /* the world's own */
static float frand(void) { return (float)(xs(&nr2) >> 8) * (1.0f / 16777216.0f); }    /* the sound's */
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
static inline float mtof(float n) { return 440.0f * fm_exp2f((n - 69.0f) * (1.0f / 12.0f)); }
static inline float onepole(float fc) { return 1.0f - fm_expf(-FM_TWO_PI * fc / EN_SR); }
static inline float tau(float sec) { return fm_expf(-1.0f / (sec * EN_SR)); }
static float kdt(float dt, float t) { return fm_minf(dt / t, 1.0f); }
static float wrap180(float a)
{
    while (a > 180.0f)
        a -= 360.0f;
    while (a <= -180.0f)
        a += 360.0f;
    return a;
}
static float wrap360(float a)
{
    while (a >= 360.0f)
        a -= 360.0f;
    while (a < 0.0f)
        a += 360.0f;
    return a;
}
static float smooth01(float x)
{
    x = fm_clampf(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}
static int cmod(int c)
{
    c %= 1200;
    return c < 0 ? c + 1200 : c;
}
/* a 2-pole resonator's coefficients: frequency (Hz), ring time to -60 dB (s); returns the input's gain for about
 * unity at its peak */
static float res_set(float f, float t60, float *c, float *r2)
{
    float rr = fm_expf(-6.9078f / (t60 * EN_SR)), w = FM_TWO_PI * f / EN_SR;
    *c = 2.0f * rr * fm_cosf(w);
    *r2 = rr * rr;
    return (1.0f - rr) * 2.0f * fm_sinf(w);
}

/* ------------------------------------------------------------- harmony --- */
static int sect;                                 /* the sector the wires are tuned to (absolute: 0 N .. 7 NW) */
static int trans;                                /* a change under way: the leaving wires are fading */
static float trans_t;
static int16_t chord_now[5];                     /* its tones: cents above MIDI 0, mod 1200 */
static int n_now;
static unsigned safe_now;                        /* the tones that make no semitone with another (whirr, buoy) */
static int root_pc_cents;                        /* the root, cents mod 1200 */

static const chord_t *chord_of(int s)
{
    const style_t *st = sty(style_i);
    return &st->ch[st->ring[((s - home_sector(style_i)) % 8 + 8) % 8]];
}

/* the wires, mast to anchor: their natural pitch, the anchor's bearing, height (0 low .. 2 top), the wind they need */
static const struct {
    float base, bear;
    int h;
    float thr;
} WIRE[EN_NW] = {
    {45, 30, 0, 0.10f},  {50, 150, 0, 0.13f}, {53, 270, 0, 0.16f},
    {57, 30, 1, 0.16f},  {60, 150, 1, 0.19f}, {64, 270, 1, 0.22f},
    {67, 30, 2, 0.30f},  {71, 150, 2, 0.34f}, {74, 270, 2, 0.39f},
};
typedef struct {
    float midi, next;                            /* its pitch; the one it takes once quiet */
    float ph[4], inc[4];                         /* two strands, the octave, the twelfth */
    float by1, by2, bc, br2, bg;                 /* the breath: a resonator on the noise */
    float amp, harm, turb, drift, a_prev;
    uint8_t pending, armed, mute, mute_next;
} wire_t;
static wire_t wr[EN_NW];

static void wire_tune(wire_t *r, float midi, int i)
{
    float f = mtof(midi), w = FM_TWO_PI * f / EN_SR, bw = 5.0f + f * 0.008f, rr = fm_expf(-FM_PI * bw / EN_SR);
    float det = 0.0008f + 0.0005f * (float)(i % 3);
    r->midi = midi;
    r->inc[0] = f / EN_SR;
    r->inc[1] = f * (1.0f + det) / EN_SR;
    r->inc[2] = 2.0f * f / EN_SR;
    r->inc[3] = 3.0f * f / EN_SR;
    r->bc = 2.0f * rr * fm_cosf(w);
    r->br2 = rr * rr;
    r->bg = (1.0f - rr) * 2.0f * fm_sinf(w) * fm_sqrtf(EN_SR / (FM_PI * bw)) * 0.35f;
    r->by1 = r->by2 = 0.0f;
    en_wire_pc[i] = (uint8_t)((int)(midi + 0.5f) % 12);
}

static int bad_iv(float a, float b)              /* a semitone or a minor ninth (or two octaves and one) */
{
    float iv = fm_fabsf(a - b);
    return iv < 0.1f || (iv > 0.7f && iv < 1.3f) || (iv > 12.7f && iv < 13.3f) || (iv > 24.7f && iv < 25.3f);
}

/* each wire the chord tone nearest its own pitch: the low wires the root or a fifth, the middle ones the triad, the
 * top ones any; never a semitone or a minor ninth against a wire already tuned, nor the same note twice */
static int semi(int a, int b)
{
    int d = cmod(a - b);
    return (d > 60 && d < 140) || (d > 1060 && d < 1140);
}
static int semi_any(const chord_t *c, int t)     /* tone t a semitone from another of the chord (or the triad) */
{
    int j;
    for (j = 0; j < c->n; j++)
        if (j != t && semi(c->c[t], c->c[j]))
            return 1;
    return 0;
}
static int semi_triad(const chord_t *c, int t)
{
    int j;
    for (j = 0; j < 3 && j < c->n; j++)
        if (j != t && semi(c->c[t], c->c[j]))
            return 1;
    return 0;
}

static void retarget(const chord_t *c, float *nx, uint8_t *mute)
{
    int k = (int)sty(style_i)->tonic * 100, i, j, t, m, fifth = -1;
    float reg = (float)sty(style_i)->reg;
    for (j = 1; j < c->n; j++) {
        int iv = cmod(c->c[j] - c->c[0]);
        if (iv >= 680 && iv <= 720)
            fifth = j;
    }
    for (i = 0; i < EN_NW; i++) {                /* (the table is low to high) */
        float b = WIRE[i].base + reg, cand[16], d[16];
        int nc = 0, best = -1;
        for (t = 0; t < c->n; t++) {
            float pc, x;
            if (WIRE[i].h == 0 ? (t != 0 && t != fifth) : WIRE[i].h == 1 ? t > 2 : (t > 2 && semi_triad(c, t)))
                continue;
            pc = (float)cmod(k + c->c[t]) * 0.01f;
            x = pc + 12.0f * fm_floorf((b - pc) / 12.0f + 0.5f);   /* the octave nearest the wire */
            cand[nc] = x;
            d[nc++] = fm_fabsf(x - b);
            if (fm_fabsf(x + 12.0f - b) < 9.0f) {
                cand[nc] = x + 12.0f;
                d[nc++] = fm_fabsf(x + 12.0f - b);
            }
            if (fm_fabsf(x - 12.0f - b) < 9.0f) {
                cand[nc] = x - 12.0f;
                d[nc++] = fm_fabsf(x - 12.0f - b);
            }
        }
        for (m = 0; m < nc; m++) {               /* nearest first, if it sits well with those tuned */
            int ok = 1;
            if (best >= 0 && d[m] >= d[best])
                continue;
            for (j = 0; j < i; j++)
                if (!mute[j] && bad_iv(cand[m], nx[j]))
                    ok = 0;
            if (ok)
                best = m;
        }
        mute[i] = best < 0;                      /* none sits well: this wire is still for this chord */
        if (best < 0) {
            best = 0;
            for (m = 1; m < nc; m++)
                if (d[m] < d[best])
                    best = m;
        }
        nx[i] = nc ? cand[best] : b;
    }
}

static void harmony(int force)
{
    float nx[EN_NW];
    uint8_t mu[EN_NW];
    int i;
    retarget(chord_of(sect), nx, mu);
    for (i = 0; i < EN_NW; i++) {
        wr[i].next = nx[i];
        wr[i].mute_next = mu[i];
        wr[i].pending = (uint8_t)(force || fm_fabsf(nx[i] - wr[i].midi) > 0.04f || (mu[i] && !wr[i].mute));
    }
    trans = 1;
    trans_t = 0.0f;
}

static void whirr_chord(void);
static void pings_chord(void);
static void hum_chord(void);
/* the leaving wires are quiet: the new tuning in (the common tones never stopped) */
static void harmony_apply(void)
{
    const chord_t *c = chord_of(sect);
    int i, k = (int)sty(style_i)->tonic * 100;
    for (i = 0; i < EN_NW; i++) {
        if (wr[i].pending) {
            wire_tune(&wr[i], wr[i].next, i);
            wr[i].pending = 0;
        }
        wr[i].mute = wr[i].mute_next;
    }
    n_now = c->n;
    safe_now = 0;
    for (i = 0; i < c->n; i++)
        chord_now[i] = (int16_t)cmod(k + c->c[i]);
    /* the safe tones (the whirr's, the buoy's, the bell's): the triad, and a colour a semitone from no other tone
     * (the wires never take a colour a semitone from the triad) */
    for (i = 0; i < c->n; i++)
        if (i < 3 || !semi_any(c, i))
            safe_now |= 1u << i;
    root_pc_cents = chord_now[0];
    trans = 0;
    en_sector = (uint8_t)sect;
    en_n_chords++;
#ifdef EN_HOST
    if (en_dbg_chord)
        en_dbg_chord(en_now_ms, sect, chord_now, n_now, safe_now);
#endif
    whirr_chord();
    pings_chord();
    hum_chord();
}

static const char *const QWORD[][2] = {
    {"m9", " minor nine"},      {"maj9", " major nine"},          {"6/9", " six nine"},
    {"m11", " minor eleven"},   {"9sus4", " nine sus four"},      {"6sus4", " six sus four"},
    {"add9", " add nine"},      {"maj7#11", " major seven sharp eleven"}, {"m7", " minor seven"},
    {"m7sus4", " minor seven sus four"}, {"5ths", " in fifths"},   {"sus2", " sus two"},
};
static int streq(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}
void en_chord_text(char *b)
{
    const chord_t *c = chord_of(sect);
    int r = cmod(sty(style_i)->tonic * 100 + c->c[0] + 50) / 100 % 12, i, colon = 0;
    char *e;
    for (i = 0; c->q[i]; i++)
        colon |= c->q[i] == ':';
    e = put_s(b, EN_NOTE_NAME[r]);
    if (colon)
        e = put_s(e, " ");
    put_s(e, c->q);
}
void en_chord_words(char *b)
{
    const chord_t *c = chord_of(sect);
    int r = cmod(sty(style_i)->tonic * 100 + c->c[0] + 50) / 100 % 12, i;
    char *e = put_s(b, EN_NOTE_NAME[r]);
    for (i = 0; i < (int)(sizeof QWORD / sizeof QWORD[0]); i++)
        if (streq(c->q, QWORD[i][0])) {
            put_s(e, QWORD[i][1]);
            return;
        }
    put_s(put_s(e, ", just, "), c->q);           /* the just chords: their ratios */
}
uint16_t en_chord_pcs(void)
{
    uint16_t m = 0;
    int i;
    for (i = 0; i < n_now; i++)
        m |= (uint16_t)(1u << ((chord_now[i] + 50) / 100 % 12));
    return m;
}

/* ---------------------------------------------------------------- world --- */
static struct {
    float dp, g, back, veer, prevd;              /* the day: where, today's strength, the front's turns, the mean */
    float dir_slow, vane, vane_v;                /* the wind's way (slowly); the vane, its swing (deg/s) */
    float wan1, wan1_t, wan1_w, wan2, wan2_t, wan2_w;   /* the wind's wander */
    float wbase, w, wsm, t1, t1_t, t1_w;         /* the wind: the day's, now, for the cups; turbulence */
    float rain, rwave, rwave_t, rwave_w, shower, shower_w;
    float press, press_prev, trend, pwan;
    float sw_ph, sw_amp, sw_per;
    float gust_wait, hold_t, sec_acc;
    float kick;                                  /* a gust's push on the vane */
    uint32_t minutes, days, fronts, pings;
    int hold, ph_prev;
} wd;
#define NG 4
static struct {
    float t, s, kick;
    uint32_t pick;                               /* which wires it favours (two bits a wire) */
} gu[NG];
static float gust_env(float x) { return x < 0.0f ? 0.0f : x < 2.4f ? smooth01(x * (1.0f / 2.4f)) : fm_expf(-(x - 2.4f) * 0.24f); }

static float curve(const float *X, const float *Y, int n, float x)
{
    int i;
    for (i = 1; i < n; i++)
        if (x <= X[i])
            return Y[i - 1] + (Y[i] - Y[i - 1]) * smooth01((x - X[i - 1]) / (X[i] - X[i - 1]));
    return Y[n - 1];
}
static const float PH_START[PH_N] = {0.0f, 0.30f, 0.48f, 0.66f, 0.84f};
static int phase_of(float dp)
{
    int p = PH_N - 1;
    while (p > 0 && dp < PH_START[p])
        p--;
    return p;
}
static float day_wind(float dp, float g)
{
    static const float X[10] = {0.0f, 0.26f, 0.34f, 0.46f, 0.54f, 0.62f, 0.70f, 0.80f, 0.90f, 1.0f};
    float Y[10] = {0.16f, 0.17f, 0.25f, 0.40f, 0.48f + 0.40f * g, 0.50f + 0.42f * g, 0.42f + 0.16f * g, 0.32f, 0.20f, 0.16f};
    return curve(X, Y, 10, dp);
}
static float day_dir(float dp, float back, float veer)   /* degrees off the day's mean */
{
    static const float X[11] = {0.0f, 0.06f, 0.15f, 0.22f, 0.28f, 0.40f, 0.52f, 0.57f, 0.66f, 0.74f, 0.86f};
    float Y[11] = {0.0f, 0.0f, 48.0f, 46.0f, 0.0f, -0.7f * back, -back, -back, veer, 0.85f * veer, 0.55f * veer};
    if (dp >= 0.86f)                             /* (the morning's sea breeze turns it a sector, then back) */
        return 0.55f * veer * smooth01((1.0f - dp) * (1.0f / 0.14f));
    return curve(X, Y, 11, dp);
}
static float day_rain(float dp, float g)
{
    static const float X[10] = {0.0f, 0.36f, 0.44f, 0.50f, 0.58f, 0.64f, 0.70f, 0.78f, 0.84f, 1.0f};
    float Y[10] = {0.0f, 0.0f, 0.16f, 0.38f + 0.35f * g, 0.5f + 0.45f * g, 0.45f + 0.3f * g, 0.22f, 0.1f, 0.0f, 0.0f};
    return curve(X, Y, 10, dp);
}
static float day_press(float dp)
{
    static const float X[7] = {0.0f, 0.30f, 0.45f, 0.58f, 0.66f, 0.84f, 1.0f};
    static const float Y[7] = {0.0f, 0.08f, 0.5f, 1.0f, 0.85f, 0.25f, 0.0f};
    return curve(X, Y, 7, dp);
}

static int sector_of(float dir) { return ((int)(wrap360(dir) + 22.5f) / 45) % 8; }

static void new_day(void)
{
    const style_t *st = sty(style_i);
    float fr = pf(P_FRONTS);
    wd.days++;
    wd.g = fm_clampf(fr * (0.45f + 0.75f * wrand()), 0.0f, 1.0f);
    wd.back = fr > 0.0f ? 45.0f + 40.0f * wrand() + 20.0f * wd.g : 25.0f;
    wd.veer = fr > 0.0f ? 60.0f + 50.0f * wrand() + 35.0f * wd.g : 40.0f;
    wd.prevd = wrap360((float)st->prev + (wrand() - 0.5f) * 40.0f);
    DBG_EVENT("a new day");
}

void en_world_fresh(int style, en_world_t *w)
{
    const style_t *st = sty(style);
    int i;
    uint8_t *b = (uint8_t *)w;
    for (i = 0; i < (int)sizeof *w; i++)
        b[i] = 0;
    w->magic = EN_WORLD_MAGIC;
    w->rng = en_hash(0x57564E31u, (uint32_t)style) | 1u;
    w->dp = (uint16_t)(0.06f * 65536.0f);
    w->days = 1;
    w->prev = st->prev;
    w->dir = st->prev;
    w->style = (uint8_t)style;
    w->gale = (uint8_t)(st->v[P_FRONTS] * 8 / 10);
    w->back = 25;
    w->veer = 45;
    w->sector = (uint8_t)home_sector(style);
}
int en_world_valid(const en_world_t *w, int style)
{
    return w->magic == EN_WORLD_MAGIC && w->style == style && w->prev >= 0 && w->prev < 360 && w->dir >= 0 &&
           w->dir < 360 && w->gale <= 100 && w->back <= 60 && w->veer <= 100 && w->hold <= 1 && w->sector < 8;
}

static en_world_t WP;                            /* the world as published for the UI */
static volatile uint32_t wp_seq;
static void world_publish(void)
{
    uint32_t s = wp_seq;
    en_world_t *w = &WP;
    wp_seq = s + 1u;
    BARRIER();
    w->magic = EN_WORLD_MAGIC;
    w->minutes = wd.minutes;
    w->rng = wrng;
    w->dp = (uint16_t)(fm_clampf(wd.dp, 0.0f, 0.99998f) * 65536.0f);
    w->days = (uint16_t)wd.days;
    w->prev = (int16_t)((int)wd.prevd % 360);
    w->dir = (int16_t)((int)wrap360(wd.dir_slow) % 360);
    w->style = (uint8_t)style_i;
    w->gale = (uint8_t)(wd.g * 100.0f + 0.5f);
    w->back = (uint8_t)fm_clampf(wd.back * 0.5f, 0.0f, 60.0f);
    w->veer = (uint8_t)fm_clampf(wd.veer * 0.5f, 0.0f, 100.0f);
    w->hold = (uint8_t)wd.hold;
    w->sector = (uint8_t)sect;
    w->rsv[0] = w->rsv[1] = 0;
    w->fronts = (uint16_t)wd.fronts;
    w->rsv2 = 0;
    w->pings = wd.pings;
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

static void world_take(const en_world_t *w)
{
    wd.dp = (float)w->dp * (1.0f / 65536.0f);
    wd.days = w->days;
    wd.g = (float)w->gale * 0.01f;
    wd.back = (float)w->back * 2.0f;
    wd.veer = (float)w->veer * 2.0f;
    wd.prevd = (float)w->prev;
    wd.dir_slow = wd.vane = (float)w->dir;
    wd.vane_v = 0.0f;
    wd.wan1 = wd.wan1_t = wd.wan2 = wd.wan2_t = 0.0f;
    wd.wan1_w = 30.0f;
    wd.wan2_w = 6.0f;
    wd.kick = 0.0f;
    wrng = w->rng ? w->rng : 0x5756414Eu;
    wd.minutes = w->minutes;
    wd.fronts = w->fronts;
    wd.pings = w->pings;
    wd.hold = w->hold;
    en_held = (uint8_t)wd.hold;
    wd.wbase = wd.w = wd.wsm = day_wind(wd.dp, wd.g) * (0.55f + 0.9f * pf(P_WIND));
    wd.rain = day_rain(wd.dp, wd.g) * (float)sty(style_i)->wet * 0.1f;
    wd.press = wd.press_prev = 1021.0f - (6.0f + 22.0f * wd.g) * day_press(wd.dp);
    wd.trend = 0.0f;
    wd.sw_amp = 0.25f + 0.75f * fm_minf(wd.wbase, 1.0f);
    wd.sw_per = 11.0f;
    wd.hold_t = 100.0f;
    wd.ph_prev = phase_of(wd.dp);
    sect = w->sector < 8 ? w->sector : home_sector(style_i);
}

/* the wind's wander: a slow drift (minutes), a quicker swing (seconds), more of both in light airs */
static void wander(float dt)
{
    wd.wan1_w -= dt;
    if (wd.wan1_w <= 0.0f) {
        wd.wan1_t = wrand() * 2.0f - 1.0f;
        wd.wan1_w = 60.0f + 150.0f * wrand();
    }
    wd.wan1 += (wd.wan1_t - wd.wan1) * kdt(dt, 45.0f);
    wd.wan2_w -= dt;
    if (wd.wan2_w <= 0.0f) {
        wd.wan2_t = wrand() * 2.0f - 1.0f;
        wd.wan2_w = 4.0f + 10.0f * wrand();
    }
    wd.wan2 += (wd.wan2_t - wd.wan2) * kdt(dt, 3.5f);
    wd.t1_w -= dt;
    if (wd.t1_w <= 0.0f) {
        wd.t1_t = wrand() * 2.0f - 1.0f;
        wd.t1_w = 0.6f + 1.6f * wrand();
    }
    wd.t1 += (wd.t1_t - wd.t1) * kdt(dt, 1.8f);
}

static void gust_new(float s)
{
    int i, best = 0;
    for (i = 0; i < NG; i++)
        if (gu[i].t > gu[best].t)
            best = i;
    gu[best].t = 0.0f;
    gu[best].s = s;
    gu[best].kick = (wrand() - 0.5f) * 24.0f;
    gu[best].pick = xs(&wrng);
    en_n_gusts++;
}

static void tele_start(void);
static void ticks_start(int n);
static float tick_wait, tele_wait;

/* the world's step: dt seconds (a block, or a second while it runs on silently) */
static void world_step(float dt)
{
    const style_t *st = sty(style_i);
    float wk = 0.55f + 0.9f * pf(P_WIND), light, a1, a2, gsum = 0.0f, kick = 0.0f, dd, tgt;
    int i, ph;
    /* the day (it waits while the station rests) */
    if (!wd.hold && en_playing) {
        wd.dp += dt / (en_day_minutes(par[P_DAY]) * 60.0f);
        if (wd.dp >= 1.0f) {
            wd.dp -= 1.0f;
            new_day();
        }
    }
    ph = phase_of(wd.dp);
    if (ph != wd.ph_prev) {
        if (ph == PH_FRONT) {
            wd.fronts++;
            DBG_EVENT("a front coming");
            if (tele_wait > 20.0f)                /* the forecast comes over the wire */
                tele_wait = 6.0f + 20.0f * wrand();
        }
        wd.ph_prev = ph;
    }
    en_phase = (uint8_t)ph;
    en_dp = wd.dp;
    en_gale = wd.g;
    wd.sec_acc += dt;
    while (wd.sec_acc >= 60.0f) {
        wd.sec_acc -= 60.0f;
        wd.minutes++;
    }
    /* the wind */
    wander(dt);
    wd.wbase = day_wind(wd.dp, wd.g) * wk;
    {
        static const float GPM[PH_N] = {1.0f, 1.8f, 3.2f, 2.4f, 1.2f};   /* gusts a minute */
        float rate = GPM[ph] * (0.15f + 1.7f * pf(P_GUSTS)) * (0.4f + 0.6f * fm_minf(wd.wbase * 2.0f, 1.0f));
        wd.gust_wait -= dt;
        if (wd.gust_wait <= 0.0f) {
            if (en_playing && pf(P_GUSTS) > 0.0f)
                gust_new((0.35f + 0.65f * wrand()) * (0.45f + 0.55f * pf(P_GUSTS)));
            wd.gust_wait = 60.0f / fm_maxf(rate, 0.05f) * (0.3f + 1.4f * wrand());
        }
    }
    en_gust = 0.0f;
    for (i = 0; i < NG; i++)
        if (gu[i].t < 40.0f) {
            float e = gu[i].s * gust_env(gu[i].t);
            gu[i].t += dt;
            gsum += e;
            kick += gu[i].kick * e;
            en_gust = fm_maxf(en_gust, e);
        }
    wd.w = fm_clampf(wd.wbase * (1.0f + 0.55f * gsum) + (0.03f + 0.05f * wd.wbase) * wd.t1, 0.0f, 1.25f);
    wd.wsm += (wd.w - wd.wsm) * kdt(dt, wd.w > wd.wsm ? 2.5f : 5.0f);   /* (the cups' inertia) */
    en_wind = wd.w;
    en_beaufort = (uint8_t)fm_clampf(wd.w * 11.0f + 0.3f, 0.0f, 12.0f);
    /* its way: the day's turns, the wander (more in light airs), a gust's push; the vane swings after it */
    light = 1.0f - fm_clampf(wd.wbase * 2.2f, 0.0f, 1.0f);
    a1 = 10.0f + 22.0f * light;
    a2 = 3.0f + 9.0f * light + 4.0f * wd.wbase;
    wd.dir_slow = wrap360(wd.prevd + day_dir(wd.dp, wd.back, wd.veer) + a1 * wd.wan1);
    tgt = wrap360(wd.dir_slow + a2 * wd.wan2 + kick);
    {
        float k = 0.5f + 2.5f * fm_minf(wd.w, 1.0f), c = 1.1f + 0.8f * fm_minf(wd.w, 1.0f), h = fm_minf(dt, 0.05f);
        float left = dt;
        while (left > 0.0f) {                    /* (a damped spring: it overshoots a little, then settles) */
            float s = fm_minf(left, h);
            wd.vane_v += (wrap180(tgt - wd.vane) * k - wd.vane_v * c) * s;
            wd.vane = wrap360(wd.vane + wd.vane_v * s);
            left -= s;
        }
    }
    en_dir = wd.vane;
    /* the chord: the sector the wind blows from, a step at a time, held a while; never while a change is under way */
    wd.hold_t += dt;
    if (!trans) {
        int s = sector_of(wd.dir_slow);
        dd = wrap180(wd.dir_slow - (float)(sect * 45));
        if (s != sect && fm_fabsf(dd) > 28.5f && wd.hold_t >= (ff_on ? 30.0f : 35.0f)) {
            sect = (sect + (dd > 0.0f ? 1 : 7)) % 8;
            wd.hold_t = 0.0f;
            harmony(0);
            DBG_EVENT(dd > 0.0f ? "the wind veers" : "the wind backs");
        }
    }
    /* the rain: the front's, in waves; showers after */
    wd.rwave_w -= dt;
    if (wd.rwave_w <= 0.0f) {
        wd.rwave_t = wrand();
        wd.rwave_w = 20.0f + 60.0f * wrand();
    }
    wd.rwave += (wd.rwave_t - wd.rwave) * kdt(dt, 25.0f);
    wd.shower_w -= dt;
    if (wd.shower_w <= 0.0f) {
        wd.shower = wd.shower > 0.5f ? 0.0f : 1.0f;
        wd.shower_w = 60.0f + 140.0f * wrand();
    }
    tgt = day_rain(wd.dp, wd.g) * (float)st->wet * 0.1f * (0.65f + 0.35f * wd.rwave);
    tgt *= fm_minf(1.0f, pf(P_FRONTS) * 2.0f);     /* (Fronts none: dry days; half way and up: as the station has them) */
    if (ph == PH_CLEAR || ph == PH_SETTLE)
        tgt *= wd.shower;
    wd.rain += (fm_clampf(tgt, 0.0f, 1.0f) - wd.rain) * kdt(dt, 20.0f);
    en_rain = wd.rain;
    /* the glass */
    wd.pwan += ((wrand() - 0.5f) - wd.pwan) * kdt(dt, 300.0f);
    wd.press = 1021.0f - (6.0f + 22.0f * wd.g) * day_press(wd.dp) + 1.5f * wd.pwan;
    {                                            /* the trend: hPa an hour of the station's day (24 to a day) */
        float d = (day_press(fm_minf(wd.dp + 0.003f, 1.0f)) - day_press(fm_maxf(wd.dp - 0.003f, 0.0f))) / 0.006f;
        wd.trend = -(6.0f + 22.0f * wd.g) * d * (1.0f / 24.0f);
    }
    en_press = wd.press;
    en_trend = wd.trend;
    /* the swell: higher as it blows (slowly) */
    wd.sw_amp += (0.25f + 0.75f * fm_minf(wd.wbase, 1.0f) - wd.sw_amp) * kdt(dt, 90.0f);
    wd.sw_ph += dt / wd.sw_per;
    if (wd.sw_ph >= 1.0f) {
        wd.sw_ph -= 1.0f;
        wd.sw_per = 9.0f + 5.0f * wrand();
    }
    en_swell_ph = wd.sw_ph;
    en_swell = wd.sw_amp;
    /* the station: the barometer ticks as the glass moves; a message over the teleprinter now and then */
    tick_wait -= dt;
    if (tick_wait <= 0.0f) {
        float rate = 0.35f + 0.9f * fm_minf(fm_fabsf(wd.trend), 5.0f);   /* runs a minute */
        if (en_playing && !ff_on)
            ticks_start(2 + (int)(wrand() * 4.0f));
        tick_wait = 60.0f / rate * (0.4f + 1.2f * wrand());
    }
    tele_wait -= dt;
    if (tele_wait <= 0.0f) {
        if (en_playing && !ff_on)
            tele_start();
        tele_wait = (ph == PH_FRONT || ph == PH_GALE ? 150.0f : 300.0f) * (0.6f + 0.9f * wrand());
    }
}

/* ---------------------------------------------------------------- wires --- */
static void wires_step(float dt)
{
    float exc[EN_NW], tg[EN_NW];
    int i, j, cap, loud = 0;
    float ka = 1.0f - fm_expf(-dt / 1.3f), kr = 1.0f - fm_expf(-dt / 3.2f), kp = 1.0f - fm_expf(-dt / 1.1f);
    float w = fm_clampf(wd.w * 1.3f, 0.0f, 1.1f);
    cap = 3 + (int)(wd.w * 3.2f + en_gust * 2.2f);
    if (cap > 6)
        cap = 6;
    for (i = 0; i < EN_NW; i++) {
        /* across the wind they sing; the steady wind holds the low and middle ones, the gusts reach the top */
        float s = fm_sinf((en_dir - WIRE[i].bear) * (FM_PI / 180.0f)), cross = 0.3f + 0.7f * fm_fabsf(s), g = 0.0f;
        float hf = (float)WIRE[i].h * 0.5f;
        for (j = 0; j < NG; j++)
            if (gu[j].t < 40.0f)
                g += gu[j].s * gust_env(gu[j].t - 0.35f * (float)(gu[j].pick >> (2 * i) & 3u)) *
                     (0.3f + 0.3f * (float)(gu[j].pick >> (2 * i + 1) & 3u));
        wr[i].turb += ((frand() - 0.5f) * 2.0f - wr[i].turb) * kdt(dt, 3.0f);
        wr[i].drift += (wr[i].turb - wr[i].drift) * kdt(dt, 14.0f);
        exc[i] = w * cross * (0.85f + 0.12f * hf) * (1.0f + 0.15f * wr[i].drift) + w * g * (0.45f + 0.75f * hf) +
                 0.02f * wr[i].turb;
        tg[i] = wr[i].mute ? -1.0f : exc[i] - WIRE[i].thr;
    }
    for (i = 0; i < EN_NW; i++) {                /* the strongest cap of them */
        int rank = 0;
        for (j = 0; j < EN_NW; j++)
            if (tg[j] > tg[i] || (tg[j] == tg[i] && j < i))
                rank++;
        if (rank >= cap)
            tg[i] = -1.0f;
    }
    if (trans) {                                 /* a change: the leaving wires fade; then the new tuning */
        int all = 1;
        trans_t += dt;
        for (i = 0; i < EN_NW; i++)
            if (wr[i].pending && wr[i].amp > 0.006f)
                all = 0;
        if (all || trans_t > 9.0f || ff_on)
            harmony_apply();
    }
    for (i = 0; i < EN_NW; i++) {
        wire_t *r = &wr[i];
        float t = en_playing && tg[i] > 0.0f ? smooth01(tg[i] * (1.0f / 0.3f)) : 0.0f, h;
        r->a_prev = r->amp;
        if (ff_on)
            r->amp = r->pending ? 0.0f : t;
        else if (r->pending)
            r->amp += (0.0f - r->amp) * (trans_t > 6.0f ? 1.0f - fm_expf(-dt / 0.25f) : kp);
        else
            r->amp += (t - r->amp) * (t > r->amp ? ka : kr);
        if (r->amp < 1e-5f)
            r->amp = 0.0f;
        h = fm_clampf((exc[i] - WIRE[i].thr - 0.25f) * (1.0f / 0.45f), 0.0f, 1.0f);
        r->harm += (h - r->harm) * kdt(dt, 4.0f);
        en_wire_amp[i] = r->amp;
        if (r->amp > 0.02f)
            loud++;
        if (r->armed && r->amp > 0.15f) {        /* (an onset: the tests' ear) */
            r->armed = 0;
            DBG_NOTE(r->midi, t, R_WIRE);
        } else if (r->amp < 0.05f) {
            r->armed = 1;
        }
    }
    en_voices = (uint8_t)loud;
}

/* ---------------------------------------------------------------- whirr --- */
/* the cups spin with the wind (their own inertia); the whirr's pitch follows, snapped to the chord's safe tones */
static struct {
    float ph, ph2, rot_ph, midi, cur, amp, hold, by1, by2, bc, br2;
    int on;
} wh;
static float whirr_target(void) { return 61.0f + (float)sty(style_i)->reg + 20.0f * fm_clampf(wd.wsm, 0.0f, 1.1f); }
static float nearest_safe(float t, float lo, float hi, float avoid)
{
    float best = -1.0f, bd = 1e9f;
    int i, o;
    for (i = 0; i < n_now; i++) {
        if (!(safe_now >> i & 1u))
            continue;
        for (o = 0; o < 11; o++) {
            float m = (float)chord_now[i] * 0.01f + 12.0f * (float)o;
            float d = fm_fabsf(m - t);
            if (m < lo || m > hi || fm_fabsf(m - avoid) < 0.1f)
                continue;
            if (d < bd)
                bd = d, best = m;
        }
    }
    return best < 0.0f ? t : best;
}
static void whirr_chord(void)
{
    float lo = 57.0f + (float)sty(style_i)->reg, hi = 88.0f + (float)sty(style_i)->reg;
    wh.cur = nearest_safe(wh.on ? wh.cur : whirr_target(), lo, hi, -100.0f);
    if (!wh.on) {
        wh.midi = wh.cur;
        wh.on = 1;
    }
    en_whirr_pc = (uint8_t)((int)(wh.cur + 0.5f) % 12);
    if (wh.amp > 0.1f && !ff_on)
        DBG_NOTE(wh.cur, wh.amp, R_WHIRR);
}
static void whirr_step(float dt)
{
    float lo = 57.0f + (float)sty(style_i)->reg, hi = 88.0f + (float)sty(style_i)->reg, t = whirr_target(), n;
    float tg = en_playing ? smooth01((wd.wsm - 0.05f) * (1.0f / 0.35f)) : 0.0f;
    wh.hold += dt;
    wh.amp += (tg - wh.amp) * kdt(dt, tg > wh.amp ? 1.5f : 2.5f);
    en_whirr = wh.amp;
    en_rot = wrap1(en_rot + dt * (0.12f + 3.2f * wd.wsm));
    if (!wh.on || trans)
        return;
    n = nearest_safe(t, lo, hi, -100.0f);
    if (fm_fabsf(n - wh.cur) > 0.1f && fm_fabsf(t - wh.cur) - fm_fabsf(t - n) > 1.0f && wh.hold > 0.9f) {
        wh.cur = n;                              /* a step up or down the chord */
        wh.hold = 0.0f;
        en_whirr_pc = (uint8_t)((int)(wh.cur + 0.5f) % 12);
        if (wh.amp > 0.1f)
            DBG_NOTE(wh.cur, wh.amp, R_WHIRR);
    }
}

/* ----------------------------------------------------------------- buoy --- */
/* a ping every so often, a slow four-note figure on the chord's safe tones high up; now and then two together */
#define NPING 3
static struct {
    float y1[3], y2[3], c[3], r2[3], att, lvl, kill, midi;
    int on;
} pg[NPING];
static struct {
    float wait, two, center;
    int cell, pos, len;
} by;
static const int8_t CELL[8][4] = {{0, 2, 1, 0}, {0, 1, -1, 0}, {2, 1, 0, -1}, {0, -2, -1, 0},
                                  {-1, 1, 2, 0}, {0, 1, 2, 1}, {1, -1, 0, 0}, {2, 0, -1, 0}};
static int buoy_list(float *m)                   /* the safe tones in the buoy's register, low to high */
{
    float lo = 74.0f + (float)sty(style_i)->reg, hi = 92.0f + (float)sty(style_i)->reg;
    int n = 0, i, o, a, b;
    for (o = 5; o < 9; o++)
        for (i = 0; i < n_now; i++) {
            float x = (float)chord_now[i] * 0.01f + 12.0f * (float)o;
            if ((safe_now >> i & 1u) && x >= lo && x <= hi && n < 12)
                m[n++] = x;
        }
    for (a = 1; a < n; a++)
        for (b = a; b > 0 && m[b] < m[b - 1]; b--) {
            float t = m[b];
            m[b] = m[b - 1];
            m[b - 1] = t;
        }
    return n;
}
static void pings_chord(void)
{
    int i, k;
    for (i = 0; i < NPING; i++)                  /* a ping ringing off the new chord: let it go quickly */
        if (pg[i].on) {
            int ok = 0, c = cmod((int)(pg[i].midi * 100.0f + 0.5f));
            for (k = 0; k < n_now; k++) {
                int d = cmod(c - chord_now[k]);
                if (d < 30 || d > 1170)
                    ok = 1;
            }
            if (!ok)
                pg[i].kill = 1.0f;
        }
}
static void ping(float midi, float vel)
{
    static const float RAT[3] = {1.0f, 2.0f, 3.0f}, AMP[3] = {1.0f, 0.16f, 0.05f}, T60[3] = {2.8f, 1.1f, 0.5f};
    int i, k = 0, m;
    float lo = 1e9f, f = mtof(midi);
    for (i = 0; i < NPING; i++) {
        if (!pg[i].on) {
            k = i;
            break;
        }
        if (pg[i].lvl < lo)
            lo = pg[i].lvl, k = i;
    }
    for (m = 0; m < 3; m++) {
        float fn = f * RAT[m];
        res_set(fn, T60[m], &pg[k].c[m], &pg[k].r2[m]);
        pg[k].y1[m] = AMP[m] * vel * fm_sinf(FM_TWO_PI * fn / EN_SR);
        pg[k].y2[m] = 0.0f;
    }
    pg[k].att = 0.0f;
    pg[k].lvl = vel;
    pg[k].kill = 0.0f;
    pg[k].midi = midi;
    pg[k].on = 1;
    en_ping_ms = en_now_ms;
    en_ping_pc = (uint8_t)((int)(midi + 0.5f) % 12);
    en_n_pings++;
    wd.pings++;
    DBG_NOTE(midi, vel, R_BUOY);
}
static void buoy_step(float dt)
{
    float m[12];
    int n, idx;
    if (!en_playing || trans)
        return;
    if (by.two > 0.0f) {                         /* the second of a pair */
        by.two -= dt;
        if (by.two <= 0.0f && (n = buoy_list(m)) > 0) {
            idx = (int)(by.center + 0.5f) + CELL[by.cell][by.pos % 4] + 1;
            ping(m[idx < 0 ? 0 : idx >= n ? n - 1 : idx], 0.6f + 0.15f * frand());
        }
    }
    by.wait -= dt;
    if (by.wait > 0.0f)
        return;
    {                                            /* within a figure: a few seconds apart; after one, a rest */
        float b = (float)sty(style_i)->buoy * fm_exp2f((0.5f - pf(P_PINGS)) * 2.4f);
        by.wait = by.pos + 1 >= by.len ? b * (1.6f + 2.2f * frand()) : b * (0.4f + 0.3f * frand());
    }
    n = buoy_list(m);
    if (!n)
        return;
    if (by.pos >= by.len) {                      /* a new figure (now and then the buoy rests through one); its
                                                  * centre wanders, toward the middle */
        by.pos = 0;
        by.len = 2 + (int)(frand() * 2.99f);
        by.cell = (int)(frand() * 8.0f) & 7;
        if (frand() < 0.2f) {
            by.pos = by.len;
            return;
        }
        by.center += (frand() < 0.5f ? 1.0f : 2.0f) * (frand() < 0.35f + 0.3f * by.center / (float)(n > 1 ? n - 1 : 1) ? -1.0f : 1.0f);
    }
    by.center = fm_clampf(by.center, 0.0f, (float)(n - 1));
    idx = (int)(by.center + 0.5f) + CELL[by.cell][by.pos];
    idx = idx < 0 ? 0 : idx >= n ? n - 1 : idx;
    if (by.pos == by.len - 1) {                  /* a figure ends on the root or the fifth */
        int i, best = idx;
        float bd = 1e9f;
        for (i = 0; i < n; i++) {
            int c = cmod((int)(m[i] * 100.0f + 0.5f)), d = cmod(c - root_pc_cents);
            float dd = fm_fabsf((float)(i - idx));
            if ((d < 30 || d > 1170 || (d > 670 && d < 730)) && dd < bd)
                bd = dd, best = i;
        }
        idx = best;
    }
    ping(m[idx], 0.75f + 0.25f * frand());
    if (by.pos < by.len - 1 && frand() < 0.2f)
        by.two = 0.42f + 0.1f * frand();
    by.pos++;
}

/* -------------------------------------------------------------- station --- */
static struct {
    float y1[2], y2[2], c[2], r2[2], env, up, dec;   /* the barometer's tick: a small brass resonance */
    float next, gap;
    int left;
} tk;
static struct {
    float y1[2], y2[2], c[2], r2[2], env, up, dec, acc;   /* a key striking: wood and a little metal */
    float t, len, next, cr, slide;
    int chars, cr_at;
    float by1[3], by2[3], bc[3], br2[3];          /* the bell at the end */
    int bell;
} tp;
static struct {
    float ph, inc, dinc, amp, y1, y2, c, r2, wait, norm;
} ck;                                           /* the vane's creak: a stick-slip buzz through a tuned resonance */

static void ticks_start(int n)
{
    tk.left = n;
    tk.next = 0.0f;
    tk.gap = 0.85f + 0.3f * wrand();
}
static void tele_start(void)
{
    if (tp.t > 0.0f)
        return;
    tp.len = 5.0f + 7.0f * wrand();
    tp.t = tp.len;
    tp.next = 0.2f;
    tp.chars = 0;
    tp.cr_at = 14 + (int)(wrand() * 16.0f);
    tp.bell = 0;
    en_n_teles++;
    DBG_EVENT("the teleprinter");
}
static float safe_near(float lo, float hi, float t, int stable)   /* a safe tone (the root or fifth if stable) */
{
    float best = t, bd = 1e9f;
    int i, o;
    for (i = 0; i < n_now; i++) {
        int d = cmod(chord_now[i] - root_pc_cents);
        if (!(safe_now >> i & 1u) || (stable && !(d < 30 || (d > 670 && d < 730))))
            continue;
        for (o = 0; o < 11; o++) {
            float m = (float)chord_now[i] * 0.01f + 12.0f * (float)o;
            if (m >= lo && m <= hi && fm_fabsf(m - t) < bd)
                bd = fm_fabsf(m - t), best = m;
        }
    }
    return best;
}
static void bell_ring(void)
{
    static const float RAT[3] = {1.0f, 2.0f, 3.0f}, AMP[3] = {1.0f, 0.3f, 0.12f}, T60[3] = {1.6f, 0.9f, 0.45f};
    float midi = safe_near(84.0f, 96.0f, 88.0f + 4.0f * frand(), 0), f = mtof(midi);
    int m;
    for (m = 0; m < 3; m++) {
        res_set(f * RAT[m], T60[m], &tp.bc[m], &tp.br2[m]);
        tp.by1[m] += AMP[m] * fm_sinf(FM_TWO_PI * f * RAT[m] / EN_SR);
    }
    DBG_NOTE(midi, 0.5f, R_BELL);
}
static void station_step(float dt)
{
    /* the barometer */
    if (tk.left > 0) {
        tk.next -= dt;
        if (tk.next <= 0.0f) {
            tk.env = 0.0f;
            tk.up = 1.0f / (0.0009f * EN_SR);
            tk.dec = tau(0.0035f);
            tk.next = tk.gap * (0.95f + 0.1f * frand());
            tk.left--;
            en_tick_ms = en_now_ms;
            en_n_ticks++;
        }
    }
    /* the teleprinter: keys at a steady eight a second, a carriage return now and then, the bell at the end */
    if (tp.t > 0.0f) {
        tp.t -= dt;
        en_tele = 1.0f;
        tp.next -= dt;
        if (tp.next <= 0.0f) {
            if (tp.chars >= tp.cr_at) {          /* the carriage goes back */
                tp.chars = 0;
                tp.cr_at = 18 + (int)(frand() * 20.0f);
                tp.slide = 1.0f;
                tp.next = 0.5f;
            } else {
                tp.acc = (frand() < 0.12f ? 0.3f : 0.75f + 0.25f * frand()) * (frand() < 0.08f ? 0.0f : 1.0f);
                tp.env = 0.0f;
                tp.up = 1.0f / (0.0016f * EN_SR);
                tp.dec = tau(0.007f + 0.004f * frand());
                tp.chars++;
                tp.next = 0.125f + 0.006f * (frand() - 0.5f);
            }
        }
        if (tp.t <= 0.0f && !tp.bell) {
            tp.bell = 1;
            bell_ring();
        }
    } else {
        en_tele = 0.0f;
    }
    /* the vane creaks as it swings */
    ck.wait -= dt;
    if (ck.wait <= 0.0f && fm_fabsf(wd.vane_v) > 7.0f && en_playing) {
        float f = mtof(safe_near(62.0f, 76.0f, 66.0f + 6.0f * frand(), 1));
        res_set(f, 0.09f, &ck.c, &ck.r2);
        ck.norm = fm_sinf(FM_TWO_PI * f / EN_SR);   /* (an impulse rings at 1/sin(w)) */
        ck.amp = fm_minf(fm_fabsf(wd.vane_v) * (1.0f / 30.0f), 1.0f);
        ck.inc = (38.0f + 30.0f * frand()) / EN_SR;
        ck.dinc = -ck.inc * 0.45f / ((0.4f + 0.6f * frand()) * EN_SR);
        ck.wait = 5.0f + 9.0f * frand();
        en_n_creaks++;
        DBG_NOTE(12.0f * fm_log2f(f / 440.0f) + 69.0f, ck.amp, R_CREAK);
    }
    en_creak = ck.amp;
}

/* -------------------------------------------------------------- mast hum --- */
static struct {
    float ph[2], inc[2], amp;
} hum[2];
static int hum_cur;
static float hum_root = -1.0f;
static void hum_chord(void)
{
    float r = (float)root_pc_cents * 0.01f, f;
    while (r < 36.0f)
        r += 12.0f;
    while (r >= 48.0f)
        r -= 12.0f;
    if (fm_fabsf(r - hum_root) < 0.04f)
        return;
    hum_root = r;
    hum_cur ^= 1;
    f = mtof(r);
    hum[hum_cur].inc[0] = f / EN_SR;
    hum[hum_cur].inc[1] = 2.0f * f / EN_SR;
    hum[hum_cur].amp = 0.0f;
}

/* ----------------------------------------------------------------- keys --- */
#define NKEY 4
static struct {
    float ph[3], inc[3], amp, tgt, midi;
    int note;
} ky[NKEY];
static void key(int note, int vel)
{
    int i, k = -1, t, o;
    float best = 0.0f, bd = 1e9f;
    if (vel <= 0) {
        for (i = 0; i < NKEY; i++)
            if (ky[i].note == note)
                ky[i].tgt = 0.0f, ky[i].note = -1;
        return;
    }
    if (pf(P_TOUCH) <= 0.0f || !n_now)
        return;
    for (t = 0; t < n_now; t++)                  /* the chord tone nearest the key */
        for (o = 0; o < 11; o++) {
            float m = (float)chord_now[t] * 0.01f + 12.0f * (float)o;
            if (fm_fabsf(m - (float)note) < bd)
                bd = fm_fabsf(m - (float)note), best = m;
        }
    for (i = 0; i < NKEY; i++)
        if (ky[i].tgt <= 0.0f && (k < 0 || ky[i].amp < ky[k].amp))
            k = i;
    if (k < 0)
        k = 0;
    ky[k].midi = best;
    ky[k].inc[0] = mtof(best) / EN_SR;
    ky[k].inc[1] = mtof(best) * 1.0009f / EN_SR;
    ky[k].inc[2] = 2.0f * mtof(best) / EN_SR;
    ky[k].tgt = (0.4f + 0.6f * (float)vel / 127.0f);
    ky[k].note = note;
    if (ky[k].amp < 0.01f)
        ky[k].ph[0] = ky[k].ph[1] = ky[k].ph[2] = 0.0f;
    DBG_NOTE(best, ky[k].tgt, R_KEY);
}

/* --------------------------------------------------------------- spaces --- */
/* the air: four delay lines, a Householder mix, damped; three diffusers before. The buoy's echo off the cliffs */
#define RV0 1361
#define RV1 1693
#define RV2 2087
#define RV3 2423
#define AP0 223
#define AP1 337
#define AP2 479
static float rv_buf[RV0 + RV1 + RV2 + RV3 + AP0 + AP1 + AP2] EN_POOL;
static float *rv_d[4], *ap_d[3];
static const int RV_N[4] = {RV0, RV1, RV2, RV3}, AP_N[3] = {AP0, AP1, AP2};
static int rv_p[4], ap_p[3];
static float rv_lp[4], rv_g[4], rv_t60;
#define EN_ECHO 24000
static float echo_buf[EN_ECHO] EN_POOL;
static int echo_p;
static float echo_lp;

/* ----------------------------------------------------------------- init --- */
static void quiet(void)
{
    int i, m;
    for (i = 0; i < EN_NW; i++) {
        wr[i].amp = wr[i].a_prev = 0.0f;
        wr[i].armed = 1;
    }
    for (i = 0; i < NPING; i++) {
        pg[i].on = 0;
        for (m = 0; m < 3; m++)
            pg[i].y1[m] = pg[i].y2[m] = 0.0f;
    }
    for (i = 0; i < NKEY; i++) {
        ky[i].amp = ky[i].tgt = 0.0f;
        ky[i].note = -1;
    }
    wh.amp = 0.0f;
    tk.left = 0;
    tp.t = 0.0f;
    ck.amp = 0.0f;
    hum[0].amp = hum[1].amp = 0.0f;
}

static void apply_world(const en_world_t *w)
{
    int i;
    for (i = 0; i < NG; i++)
        gu[i].t = 100.0f;
    world_take(w);
    by.wait = 1.5f + 2.0f * frand();
    by.pos = 4;
    by.center = 2.0f;
    tick_wait = 20.0f + 30.0f * frand();
    tele_wait = 45.0f + 60.0f * frand();
    wd.gust_wait = 6.0f + 10.0f * frand();
    wh.on = 0;
    harmony(1);
    world_publish();
}

static void ff(int minutes)
{
    int s;
    ff_on = 1;
    for (s = 0; s < minutes * 60; s++) {
        world_step(1.0f);
        wires_step(1.0f);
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
        case C_STYLE: {
            en_world_t w;
            style_i = a % EN_NSTYLES;
            en_style_i = (uint8_t)style_i;
            en_world_fresh(style_i, &w);
            apply_world(&w);
            break;
        }
        case C_WORLD: {
            const en_world_t *w = world_in;
            if (w && en_world_valid(w, style_i))
                apply_world(w);
            break;
        }
        case C_PLAY:
            if (a && !en_playing)               /* (a breath of wind soon after it starts: the wires open with a chord) */
                wd.gust_wait = fm_minf(wd.gust_wait, 1.2f + 1.5f * wrand());
            en_playing = (uint8_t)(a != 0);
            break;
        case C_NEXT: {
            int ph = phase_of(wd.dp);
            wd.dp = ph + 1 < PH_N ? PH_START[ph + 1] + 0.002f : 0.002f;
            if (ph + 1 >= PH_N)
                new_day();
            break;
        }
        case C_HOLD:
            wd.hold = a != 0;
            en_held = (uint8_t)wd.hold;
            break;
        case C_FF: ff(b); break;
        case C_EVENT:
            if (a == EV_GUST)
                gust_new(1.0f);
            else if (a == EV_FRONT) {
                wd.dp = PH_START[PH_FRONT] + 0.002f;
                wd.g = fm_maxf(wd.g, 0.7f);
            } else if (a == EV_TELE) {
                tele_start();
            }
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
    en_world_t w;
    ride_ms = 0.0021f;
    ride_g = 1.0f;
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
    for (i = 0; i < EN_ECHO; i++)
        echo_buf[i] = 0.0f;
    echo_p = 0;
    rv_t60 = -1.0f;
    q_r = q_w;
    for (i = 0; i < EN_NW; i++) {
        wr[i].harm = 0.0f;
        wr[i].mute = wr[i].mute_next = 0;
        wire_tune(&wr[i], WIRE[i].base, i);
    }
    quiet();
    style_i = 0;
    en_style_i = 0;
    en_playing = 0;
    en_now_ms = 0;
    ms_rem = 0;
    play_g = 0.0f;
    hum_root = -1.0f;
    n_now = 0;
    en_n_chords = en_n_gusts = en_n_pings = en_n_onsets = en_n_ticks = en_n_teles = en_n_creaks = 0;
    en_world_fresh(0, &w);
    apply_world(&w);
    harmony_apply();
}

/* --------------------------------------------------------------- render --- */
#define BLK 256
static float bufl[BLK], bufr[BLK], rvin[BLK], ecin[BLK];
static float hp_l, hp_r, lev, tone_l, tone_r, wl[BLK], wrr[BLK];
static float vu_acc_l, vu_acc_r;
static uint32_t vu_n;

/* the wires: two strands, an octave, a twelfth, and the breath; each fading in and out over the block. Then the
 * mast's low hum, the keys, the whirr */
static void render_wires(uint32_t n, float dt)
{
    int i;
    uint32_t j;
    float tone = pf(P_TONE), breath = pf(P_BREATH), width = pf(P_WIDTH) * 0.8f, gw = g_wires;
    float lv = 0.1f * gw, inv = 1.0f / (float)n;
    static const float PAN[3] = {-0.8f, 0.8f, 0.05f};
    for (j = 0; j < n; j++)
        wl[j] = wrr[j] = 0.0f;
    for (i = 0; i < EN_NW; i++) {
        wire_t *r = &wr[i];
        float a0 = r->a_prev, a1 = r->amp, da, w1, w2, w3, wb, p0, p1, p2, p3, y1, y2, gl, gr, pan, lowk;
        float i0, i1, i2, i3, bc, br2, bg, flut;
        if ((a0 < 1e-4f && a1 < 1e-4f) || gw <= 0.0f)
            continue;
        lowk = 0.6f + 0.4f * fm_clampf((r->midi - 45.0f) * (1.0f / 24.0f), 0.0f, 1.0f);   /* the low ones softer */
        a0 *= a0 * lv * lowk;                    /* (by its square: a soft swell) */
        a1 *= a1 * lv * lowk;
        da = (a1 - a0) * inv;
        w1 = (1.0f - 0.55f * r->harm) * (1.0f - 0.45f * breath);
        w2 = (0.16f + 0.5f * r->harm) * (0.4f + 0.8f * tone) * (1.0f - 0.3f * breath);
        w3 = (0.04f + 0.3f * r->harm * tone) * (0.3f + 0.9f * tone);
        wb = breath * (0.7f + 0.5f * r->harm);
        if (r->midi > 72.0f) {                   /* the high ones: thinner */
            w2 *= 0.6f;
            w3 *= 0.4f;
        }
        pan = (PAN[i % 3] + 0.1f * (float)(WIRE[i].h - 1)) * width;
        gl = 1.0f - pan;
        gr = 1.0f + pan;
        flut = 1.0f + 0.0005f * r->turb;
        p0 = r->ph[0], p1 = r->ph[1], p2 = r->ph[2], p3 = r->ph[3];
        i0 = r->inc[0] * flut, i1 = r->inc[1] * flut, i2 = r->inc[2] * flut, i3 = r->inc[3] * flut;
        y1 = r->by1, y2 = r->by2, bc = r->bc, br2 = r->br2, bg = r->bg;
        for (j = 0; j < n; j++) {
            float s, y = bc * y1 - br2 * y2 + bg * noise(&nr1);
            y2 = y1;
            y1 = y;
            s = w1 * (sn(p0) + 0.8f * sn(p1)) * 0.56f + w2 * sn(p2) + w3 * sn(p3) + wb * y;
            p0 = wrap1(p0 + i0);
            p1 = wrap1(p1 + i1);
            p2 = wrap1(p2 + i2);
            p3 = wrap1(p3 + i3);
            s *= a0;
            a0 += da;
            wl[j] += s * gl;
            wrr[j] += s * gr;
        }
        r->ph[0] = p0, r->ph[1] = p1, r->ph[2] = p2, r->ph[3] = p3;
        r->by1 = fm_flush(y1), r->by2 = fm_flush(y2);
    }
    /* the keys: a wire held on */
    for (i = 0; i < NKEY; i++) {
        float a0 = ky[i].amp, a1, da, p0 = ky[i].ph[0], p1 = ky[i].ph[1], p2 = ky[i].ph[2];
        a1 = a0 + (ky[i].tgt - a0) * kdt(dt, ky[i].tgt > a0 ? 0.25f : 1.4f);
        ky[i].amp = a1 < 1e-5f && ky[i].tgt <= 0.0f ? 0.0f : a1;
        if (a0 < 1e-5f && a1 < 1e-5f)
            continue;
        a0 *= 0.09f * pf(P_TOUCH) * gw;
        a1 *= 0.09f * pf(P_TOUCH) * gw;
        da = (a1 - a0) * inv;
        for (j = 0; j < n; j++) {
            float s = ((sn(p0) + 0.8f * sn(p1)) * 0.56f + (0.2f + 0.3f * tone) * sn(p2)) * a0;
            p0 = wrap1(p0 + ky[i].inc[0]);
            p1 = wrap1(p1 + ky[i].inc[1]);
            p2 = wrap1(p2 + ky[i].inc[2]);
            a0 += da;
            wl[j] += s;
            wrr[j] += s;
        }
        ky[i].ph[0] = p0, ky[i].ph[1] = p1, ky[i].ph[2] = p2;
    }
    {                                            /* Tone: the wires' brightness */
        float k = onepole(1500.0f + 7000.0f * tone * tone);
        for (j = 0; j < n; j++) {
            tone_l += (wl[j] - tone_l) * k;
            tone_r += (wrr[j] - tone_r) * k;
            wl[j] = tone_l;
            wrr[j] = tone_r;
        }
    }
    /* the mast's hum: the chord's root, low, by the wind */
    {
        float tgt = gw * 0.045f * (0.3f + 0.7f * fm_minf(wd.w * 1.6f, 1.0f)) * play_g;
        int h;
        for (h = 0; h < 2; h++) {
            float a0 = hum[h].amp, a1, da2, q0 = hum[h].ph[0], q1 = hum[h].ph[1];
            float t = h == hum_cur ? tgt : 0.0f;
            a1 = a0 + (t - a0) * kdt(dt, h == hum_cur && t > a0 ? 3.0f : 1.2f);
            hum[h].amp = a1;
            if (a0 < 1e-5f && a1 < 1e-5f)
                continue;
            da2 = (a1 - a0) * inv;
            for (j = 0; j < n; j++) {
                float s = (sn(q0) + 0.3f * sn(q1)) * a0;
                q0 = wrap1(q0 + hum[h].inc[0]);
                q1 = wrap1(q1 + hum[h].inc[1]);
                a0 += da2;
                wl[j] += s;
                wrr[j] += s;
            }
            hum[h].ph[0] = q0, hum[h].ph[1] = q1;
        }
    }
    /* the whirr: a soft tone gliding to its note, pulsing with the cups, a breath of air round it */
    {
        float wg = gw * 2.0f * pf(P_WHIRR) * wh.amp * 0.05f, f, ia, ib;
        if (wg > 1e-5f && wh.on) {
            float ph = wh.ph, ph2 = wh.ph2, rp = wh.rot_ph, y1 = wh.by1, y2 = wh.by2, bc, br2, bgn;
            float rinc = 3.0f * (0.12f + 3.2f * wd.wsm) / EN_SR, depth = 0.22f;
            wh.midi += (wh.cur - wh.midi) * kdt(dt, 0.12f);
            f = mtof(wh.midi);
            ia = f / EN_SR;
            ib = 2.0f * ia;
            res_set(f, 0.05f, &bc, &br2);
            bgn = 0.012f * (0.3f + breath);
            for (j = 0; j < n; j++) {
                float am = 1.0f - depth * (0.5f + 0.5f * sn(rp)), y = bc * y1 - br2 * y2 + bgn * noise(&nr2), s;
                y2 = y1;
                y1 = y;
                s = (sn(ph) + 0.22f * sn(ph2) + y) * am * wg;
                ph = wrap1(ph + ia);
                ph2 = wrap1(ph2 + ib);
                rp = wrap1(rp + rinc);
                wl[j] += s * 0.9f;
                wrr[j] += s;
            }
            wh.ph = ph, wh.ph2 = ph2, wh.rot_ph = rp, wh.by1 = fm_flush(y1), wh.by2 = fm_flush(y2);
        }
    }
    for (j = 0; j < n; j++) {
        bufl[j] += wl[j];
        bufr[j] += wrr[j];
        rvin[j] += (wl[j] + wrr[j]) * 0.22f;
    }
}

#define ECHO_D 23100                             /* the echo off the cliffs: 0.52 s */
static float pb[BLK];
static void render_buoy(uint32_t n)
{
    int i, m;
    uint32_t j;
    float g = g_buoy * 0.16f * (0.78f + 0.22f * sn(wrap1(wd.sw_ph + 0.25f))) * (1.0f - 0.25f * wd.rain);
    float at = 1.0f - tau(0.004f), kd = fm_expf(-(float)n / (0.12f * EN_SR));
    for (j = 0; j < n; j++)
        ecin[j] = 0.0f;
    for (i = 0; i < NPING; i++) {
        float a;
        if (!pg[i].on)
            continue;
        for (j = 0; j < n; j++)
            pb[j] = 0.0f;
        for (m = 0; m < 3; m++) {
            float y1 = pg[i].y1[m], y2 = pg[i].y2[m], c = pg[i].c[m], r2 = pg[i].r2[m];
            for (j = 0; j < n; j++) {
                float y = c * y1 - r2 * y2;
                y2 = y1;
                y1 = y;
                pb[j] += y;
            }
            if (pg[i].kill > 0.0f)               /* off the new chord: gone in a moment */
                y1 *= kd, y2 *= kd;
            pg[i].y1[m] = fm_flush(y1);
            pg[i].y2[m] = fm_flush(y2);
        }
        a = pg[i].att;                           /* a soft start: a few ms */
        for (j = 0; j < n; j++) {
            a += (1.0f - a) * at;
            ecin[j] += pb[j] * a * g;
        }
        pg[i].att = a;
        pg[i].lvl *= fm_expf(-(float)n / (0.42f * EN_SR)) * (pg[i].kill > 0.0f ? kd : 1.0f);
        if (pg[i].lvl < 0.002f) {
            pg[i].on = 0;
            for (m = 0; m < 3; m++)
                pg[i].y1[m] = pg[i].y2[m] = 0.0f;
        }
    }
    /* far out to the right; into the air, and the echo: fainter and darker each time */
    {
        float k = onepole(2200.0f), lp = echo_lp;
        int p = echo_p;
        for (j = 0; j < n; j++) {
            int rp = p - ECHO_D;
            float s = ecin[j];
            if (rp < 0)
                rp += EN_ECHO;
            lp += (echo_buf[rp] - lp) * k;
            bufl[j] += s * 0.35f + lp * 0.5f;
            bufr[j] += s * 0.65f + lp * 0.25f;
            rvin[j] += s * 0.45f + lp * 0.15f;
            echo_buf[p] = s * 0.55f + lp * 0.33f;
            if (++p >= EN_ECHO)
                p = 0;
        }
        echo_p = p;
        echo_lp = fm_flush(lp);
    }
}

static void render_station(uint32_t n)
{
    uint32_t j;
    int m;
    float g = g_station * play_g;
    if (g < 1e-5f && tp.by1[0] == 0.0f)
        return;
    /* the barometer's tick: a soft brass tock, filtered */
    if (tk.env > 0.0f || tk.up > 0.0f) {
        static float ng0, ng1;
        float e = tk.env, up = tk.up, d = tk.dec, gg = g * 0.09f;
        if (tk.c[0] == 0.0f) {
            ng0 = res_set(1650.0f, 0.035f, &tk.c[0], &tk.r2[0]);
            ng1 = res_set(2900.0f, 0.02f, &tk.c[1], &tk.r2[1]);
        }
        for (j = 0; j < n; j++) {
            float x, y0, y1;
            if (up > 0.0f) {
                e += up;
                if (e >= 1.0f)
                    e = 1.0f, up = 0.0f;
            } else
                e *= d;
            x = noise(&nr1) * e;
            y0 = tk.c[0] * tk.y1[0] - tk.r2[0] * tk.y2[0] + x * ng0;
            tk.y2[0] = tk.y1[0], tk.y1[0] = y0;
            y1 = tk.c[1] * tk.y1[1] - tk.r2[1] * tk.y2[1] + x * ng1;
            tk.y2[1] = tk.y1[1], tk.y1[1] = y1;
            bufl[j] += (y0 + 0.5f * y1) * gg * 0.9f;
            bufr[j] += (y0 + 0.5f * y1) * gg * 0.6f;
        }
        tk.env = e < 1e-4f ? 0.0f : e;
        tk.up = up;
        for (m = 0; m < 2; m++)
            tk.y1[m] = fm_flush(tk.y1[m]), tk.y2[m] = fm_flush(tk.y2[m]);
    }
    /* the teleprinter, through the hut's wall: soft knocks, a carriage's slide */
    if (tp.t > 0.0f || tp.env > 1e-4f || tp.slide > 1e-3f) {
        float e = tp.env, up = tp.up, d = tp.dec, gg = g * 0.07f * tp.acc, k = onepole(1800.0f);
        static float lp, sl, ng0, ng1;
        if (tp.c[0] == 0.0f) {
            ng0 = res_set(420.0f, 0.045f, &tp.c[0], &tp.r2[0]);
            ng1 = res_set(1250.0f, 0.025f, &tp.c[1], &tp.r2[1]);
        }
        for (j = 0; j < n; j++) {
            float x, y0, y1, z = noise(&nr2);
            if (up > 0.0f) {
                e += up;
                if (e >= 1.0f)
                    e = 1.0f, up = 0.0f;
            } else
                e *= d;
            x = z * e;
            y0 = tp.c[0] * tp.y1[0] - tp.r2[0] * tp.y2[0] + x * ng0;
            tp.y2[0] = tp.y1[0], tp.y1[0] = y0;
            y1 = tp.c[1] * tp.y1[1] - tp.r2[1] * tp.y2[1] + x * ng1;
            tp.y2[1] = tp.y1[1], tp.y1[1] = y1;
            lp += ((y0 + 0.4f * y1) * gg - lp) * k;
            sl += (z * tp.slide - sl) * 0.02f;
            tp.slide *= 0.99993f;
            bufl[j] += lp + sl * g * 0.06f;
            bufr[j] += (lp + sl * g * 0.06f) * 0.55f;
            rvin[j] += lp * 0.3f;
        }
        lp = fm_flush(lp);
        tp.env = e < 1e-4f ? 0.0f : e;
        tp.up = up;
        if (tp.slide < 1e-3f)
            tp.slide = 0.0f;
        for (m = 0; m < 2; m++)
            tp.y1[m] = fm_flush(tp.y1[m]), tp.y2[m] = fm_flush(tp.y2[m]);
    }
    /* its bell */
    if (tp.by1[0] != 0.0f || tp.by2[0] != 0.0f) {
        float gg = g * 0.05f;
        for (m = 0; m < 3; m++) {
            float y1 = tp.by1[m], y2 = tp.by2[m], c = tp.bc[m], r2 = tp.br2[m];
            for (j = 0; j < n; j++) {
                float y = c * y1 - r2 * y2;
                y2 = y1;
                y1 = y;
                bufl[j] += y * gg;
                bufr[j] += y * gg * 0.6f;
                rvin[j] += y * gg * 0.6f;
            }
            tp.by1[m] = fm_flush(y1);
            tp.by2[m] = fm_flush(y2);
        }
        if (fm_fabsf(tp.by1[0]) < 1e-6f && fm_fabsf(tp.by2[0]) < 1e-6f)
            for (m = 0; m < 3; m++)
                tp.by1[m] = tp.by2[m] = 0.0f;
    }
    /* the vane's creak, up on the mast */
    if (ck.amp > 1e-4f) {
        float gg = g * 0.5f;
        for (j = 0; j < n; j++) {
            float x = 0.0f, y;
            ck.ph += ck.inc;
            ck.inc += ck.dinc;
            if (ck.ph >= 1.0f) {
                ck.ph -= 1.0f;
                x = ck.amp * (0.7f + 0.3f * frand());
            }
            y = ck.c * ck.y1 - ck.r2 * ck.y2 + x * ck.norm * 0.03f;
            ck.y2 = ck.y1;
            ck.y1 = y;
            bufl[j] += y * gg * 0.6f;
            bufr[j] += y * gg * 0.8f;
            rvin[j] += y * gg * 0.4f;
            if (ck.inc < 9.0f / EN_SR) {
                ck.amp = 0.0f;
                break;
            }
        }
        ck.y1 = fm_flush(ck.y1), ck.y2 = fm_flush(ck.y2);
    }
}

/* ---- the weather: wind across the headland, the sea on the rocks below, rain on the hut's roof. The rain is a
 * bed of noise through a slowly moving band with a great many small drops on it, each a soft burst of noise ringing
 * one of the roof's resonances, at random times (tens a second in a drizzle, hundreds in a downpour): never a
 * regular train of clicks */
#define NRES 3
#define NGR 8
static struct {
    float y1[2][NRES], y2[2][NRES], c1[2][NRES], c2[NRES], ig[NRES], drift[NRES];
    float bl[2], bb[2], next;
} rr;
static struct {
    float a, up, peak, dec, gl;
    int16_t wait;
    uint8_t k, on;
} drp[NGR];
static float ex[2][NRES][BLK];
static const float RES_F[NRES] = {900.0f, 1700.0f, 3100.0f};
static const float RES_T[NRES] = {0.04f, 0.028f, 0.018f};
static void drop(float peak, int k, float att_s, float dec_s, float pan, int wait)
{
    int i, qd = 0;
    float lo = 1e9f;
    for (i = 0; i < NGR; i++) {
        if (!drp[i].on) {
            qd = i;
            break;
        }
        if (drp[i].peak < lo)
            lo = drp[i].peak, qd = i;
    }
    drp[qd].a = 0.0f;
    drp[qd].peak = peak;
    drp[qd].up = peak / (att_s * EN_SR);
    drp[qd].dec = tau(dec_s);
    drp[qd].gl = pan;
    drp[qd].k = (uint8_t)k;
    drp[qd].wait = (int16_t)wait;
    drp[qd].on = 1;
}
static float exp_wait(float rate) { return -fm_logf(frand() * 0.9999f + 0.0001f) / rate; }

static struct {
    float l1, l2, b1, b2, rum;                   /* the wind: two band-passes, a low rumble */
    float s1l, s2l, s1r, s2r, hl, hr, hl2, hr2;  /* the sea */
} wx;
static void render_weather(uint32_t n, float dt)
{
    uint32_t j;
    int c, k, i;
    float g = g_weather * play_g, w = wd.w, r = wd.rain, width = 0.4f + 0.6f * pf(P_WIDTH);
    if (g < 1e-5f)
        return;
    /* the wind: band-passed noise, its band rising with its strength */
    {
        float f = 200.0f + 650.0f * w + 300.0f * en_gust, kf = 2.0f * fm_sinf(FM_PI * f / EN_SR);
        float kf2 = 2.0f * fm_sinf(FM_PI * f * 1.37f / EN_SR), a = g * 0.09f * fm_powf(fm_minf(w, 1.2f), 1.5f);
        float ka = onepole(90.0f), ar = g * 0.12f * fm_maxf(w - 0.45f, 0.0f);
        float l1 = wx.l1, b1 = wx.b1, l2 = wx.l2, b2 = wx.b2, rum = wx.rum;
        for (j = 0; j < n; j++) {
            float zl = noise(&nr1), zr = noise(&nr2), h;
            l1 += kf * b1;
            h = zl - l1 - 0.9f * b1;
            b1 += kf * h;
            l2 += kf2 * b2;
            h = zr - l2 - 0.9f * b2;
            b2 += kf2 * h;
            rum += ((zl + zr) * 0.5f - rum) * ka;
            bufl[j] += (b1 * (0.5f + 0.5f * width) + b2 * (0.5f - 0.5f * width)) * a + rum * ar;
            bufr[j] += (b2 * (0.5f + 0.5f * width) + b1 * (0.5f - 0.5f * width)) * a + rum * ar;
        }
        wx.l1 = fm_flush(l1), wx.b1 = fm_flush(b1), wx.l2 = fm_flush(l2), wx.b2 = fm_flush(b2), wx.rum = fm_flush(rum);
    }
    /* the sea: each wave rises, breaks on the rocks, drains back hissing */
    {
        float ph = wd.sw_ph, e, hs, a = g * 0.16f * (0.35f + 0.65f * wd.sw_amp), ks = onepole(420.0f), kh = onepole(2600.0f);
        e = ph < 0.08f ? smooth01(ph / 0.08f) : fm_expf(-(ph - 0.08f) * 3.2f);
        e = 0.3f + 0.7f * e + (ph > 0.8f ? 0.25f * (ph - 0.8f) / 0.2f : 0.0f);
        hs = ph > 0.1f && ph < 0.6f ? fm_sinf((ph - 0.1f) * (FM_PI / 0.5f)) * 0.5f : (ph < 0.1f ? ph * 4.0f : 0.0f);
        for (j = 0; j < n; j++) {
            float zl = noise(&nr1), zr = noise(&nr2);
            wx.s1l += (zl - wx.s1l) * ks;
            wx.s2l += (wx.s1l - wx.s2l) * ks;
            wx.s1r += (zr - wx.s1r) * ks;
            wx.s2r += (wx.s1r - wx.s2r) * ks;
            wx.hl += (zr - wx.hl) * kh;
            wx.hl2 += (wx.hl - wx.hl2) * 0.06f;
            wx.hr += (zl - wx.hr) * kh;
            wx.hr2 += (wx.hr - wx.hr2) * 0.06f;
            bufl[j] += (wx.s2l * 3.0f * e + (wx.hl - wx.hl2) * hs * 0.5f) * a * 0.85f;
            bufr[j] += (wx.s2r * 3.0f * e + (wx.hr - wx.hr2) * hs * 0.5f) * a;
        }
    }
    /* the rain (resting quiet once it has stopped and the last drop is gone) */
    if (r < 0.004f) {
        int any = 0;
        for (i = 0; i < NGR; i++)
            any |= drp[i].on;
        if (!any) {
            rr.bl[0] = rr.bb[0] = rr.bl[1] = rr.bb[1] = 0.0f;
            return;
        }
    }
    for (k = 0; k < NRES; k++) {
        float rad = tau(RES_T[k]), ww;
        rr.drift[k] += (noise(&nr1) - rr.drift[k]) * 0.002f;
        rr.c2[k] = rad * rad;
        for (c = 0; c < 2; c++) {
            ww = FM_TWO_PI * RES_F[k] * (1.0f - 0.2f * r) * (1.0f + (c ? 0.035f : -0.03f) + 0.3f * rr.drift[k]) / EN_SR;
            rr.c1[c][k] = 2.0f * rad * fm_cosf(ww);
            if (!c)
                rr.ig[k] = (1.0f - rad) * 2.0f * fm_sinf(ww);
        }
    }
    {
        float rate = 40.0f + 650.0f * fm_powf(r, 1.1f);
        if (en_playing && r > 0.01f) {
            rr.next -= dt;
            while (rr.next <= 0.0f) {
                float u = frand(), v = frand();
                int at = (int)((rr.next + dt) * EN_SR);
                k = v < 0.3f ? 0 : v < 0.7f ? 1 : 2;
                drop(0.1f + 0.6f * u * u * u * u, k, 0.0008f + 0.0014f * frand(), 0.0012f + 0.003f * frand(),
                     frand() * 2.0f - 1.0f, at < 0 ? 0 : at);
                rr.next += exp_wait(rate);
            }
        } else
            rr.next = 0.05f;
    }
    for (k = 0; k < NRES; k++)
        for (j = 0; j < n; j++)
            ex[0][k][j] = ex[1][k][j] = 0.0f;
    for (i = 0; i < NGR; i++) {
        float a, pk, up, dc, gl, gr, *e0, *e1;
        if (!drp[i].on)
            continue;
        a = drp[i].a, pk = drp[i].peak, up = drp[i].up, dc = drp[i].dec;
        gl = fm_sqrtf(0.5f - 0.5f * drp[i].gl), gr = fm_sqrtf(0.5f + 0.5f * drp[i].gl);
        e0 = ex[0][drp[i].k], e1 = ex[1][drp[i].k];
        j = (uint32_t)drp[i].wait;
        for (; up > 0.0f && j < n; j++) {
            a += up;
            if (a >= pk)
                a = pk, up = 0.0f;
            e0[j] += a * gl, e1[j] += a * gr;
        }
        for (; j < n; j++) {
            a *= dc;
            e0[j] += a * gl, e1[j] += a * gr;
        }
        drp[i].wait = 0;
        drp[i].a = a, drp[i].up = up;
        if (up == 0.0f && a < pk * 0.03f)
            drp[i].on = 0;
    }
    {
        float dg = g * 0.9f * (0.6f + 0.4f * r), bed = g * (0.4f + 0.6f * r) * fm_powf(r, 0.4f) * 0.05f, low = 0.6f * r;
        float kb = 2.0f * fm_sinf(FM_PI * (1000.0f + 1400.0f * r) / EN_SR);
        float lL = rr.bl[0], bL = rr.bb[0], lR = rr.bl[1], bR = rr.bb[1];
        float a0 = rr.y1[0][0], a1 = rr.y1[0][1], a2 = rr.y1[0][2], p0 = rr.y2[0][0], p1 = rr.y2[0][1], p2 = rr.y2[0][2];
        float b0 = rr.y1[1][0], b1 = rr.y1[1][1], b2 = rr.y1[1][2], q0 = rr.y2[1][0], q1 = rr.y2[1][1], q2 = rr.y2[1][2];
        const float ca0 = rr.c1[0][0], ca1 = rr.c1[0][1], ca2 = rr.c1[0][2];
        const float cb0 = rr.c1[1][0], cb1 = rr.c1[1][1], cb2 = rr.c1[1][2];
        const float r0 = rr.c2[0], r1 = rr.c2[1], r2 = rr.c2[2], g0 = rr.ig[0], g1 = rr.ig[1], g2 = rr.ig[2];
        for (j = 0; j < n; j++) {
            float zl = noise(&nr1), zr = noise(&nr2), y, h;
            y = ex[0][0][j] * zl * g0 + ca0 * a0 - r0 * p0, p0 = a0, a0 = y;
            y = ex[0][1][j] * zl * g1 + ca1 * a1 - r1 * p1, p1 = a1, a1 = y;
            y = ex[0][2][j] * zl * g2 + ca2 * a2 - r2 * p2, p2 = a2, a2 = y;
            lL += kb * bL;
            h = zr - lL - 1.3f * bL;
            bL += kb * h;
            y = (a0 + a1 + a2) * dg + (bL + low * lL) * bed;
            bufl[j] += y;
            rvin[j] += y * 0.1f;
            y = ex[1][0][j] * zr * g0 + cb0 * b0 - r0 * q0, q0 = b0, b0 = y;
            y = ex[1][1][j] * zr * g1 + cb1 * b1 - r1 * q1, q1 = b1, b1 = y;
            y = ex[1][2][j] * zr * g2 + cb2 * b2 - r2 * q2, q2 = b2, b2 = y;
            lR += kb * bR;
            h = zl - lR - 1.3f * bR;
            bR += kb * h;
            y = (b0 + b1 + b2) * dg + (bR + low * lR) * bed;
            bufr[j] += y;
            rvin[j] += y * 0.1f;
        }
        rr.y1[0][0] = fm_flush(a0), rr.y1[0][1] = fm_flush(a1), rr.y1[0][2] = fm_flush(a2);
        rr.y2[0][0] = fm_flush(p0), rr.y2[0][1] = fm_flush(p1), rr.y2[0][2] = fm_flush(p2);
        rr.y1[1][0] = fm_flush(b0), rr.y1[1][1] = fm_flush(b1), rr.y1[1][2] = fm_flush(b2);
        rr.y2[1][0] = fm_flush(q0), rr.y2[1][1] = fm_flush(q1), rr.y2[1][2] = fm_flush(q2);
        rr.bl[0] = fm_flush(lL), rr.bb[0] = fm_flush(bL), rr.bl[1] = fm_flush(lR), rr.bb[1] = fm_flush(bR);
    }
}

static void render_space(uint32_t n)
{
    uint32_t j;
    float room = pf(P_ROOM), tone = pf(P_TONE), damp = 0.5f - 0.3f * tone + 0.12f * (1.0f - room);
    float wet = 0.3f + 0.55f * room, t60 = 1.2f + 4.4f * room;
    int i;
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
            rv_d[i][rv_p[i]] = fm_flush(rv_lp[i]) + in * (i & 1 ? 0.5f : -0.5f);
            if (++rv_p[i] >= RV_N[i])
                rv_p[i] = 0;
        }
        yl = x[0] + x[2] * 0.6f;
        yr = x[1] + x[3] * 0.6f;
        bufl[j] += yl * wet;
        bufr[j] += yr * wet;
    }
}

/* the rider: a slow hand on the level, so a calm morning and a gale are about 5 dB apart (not twelve): it takes
 * away some 60% of how far the last half minute or so sits from the middle level, within -6 and +5 dB; it rests
 * while the station rests (nothing quiet is lifted) */
static float ride_ms = 0.0021f, ride_g = 1.0f;
static void render_bus(int32_t *out, uint32_t n, float gain)
{
    uint32_t j;
    float hp_a = onepole(30.0f), lv_rel = tau(0.6f), lv_att = 1.0f - tau(0.003f), acc = 0.0f, rg0 = ride_g, rgd, rg;
    if (en_playing) {
        for (j = 0; j < n; j++)
            acc += bufl[j] * bufl[j] + bufr[j] * bufr[j];
        ride_ms += (acc * 0.5f / (float)n - ride_ms) * (1.0f - fm_expf(-(float)n / (25.0f * EN_SR)));
        ride_ms = fm_maxf(ride_ms, 1e-6f);
        {
            float t = fm_clampf(fm_expf(fm_logf(0.0021f / ride_ms) * 0.3f), 0.5f, 1.8f);
            ride_g += (t - ride_g) * (1.0f - fm_expf(-(float)n / (6.0f * EN_SR)));
        }
    }
    rgd = (ride_g - rg0) / (float)n;
    rg = rg0;
    for (j = 0; j < n; j++) {
        float l = bufl[j] * rg, r = bufr[j] * rg, x, vol;
        rg += rgd;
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
    hp_l = fm_flush(hp_l), hp_r = fm_flush(hp_r);
}

static void clock_ms(uint32_t k)
{
    ms_rem += k * 1000u;
    en_now_ms += ms_rem / 44100u;
    ms_rem %= 44100u;
}

int en_lull(void)
{
    uint32_t now = en_now_ms;
    if (!en_playing)
        return 1;
    return !trans && tp.t <= 0.0f && now - en_ping_ms > 1500u && by.wait > 1.5f && by.two <= 0.0f &&
           ck.amp < 1e-3f;
}

void en_render(int32_t *out, uint32_t n, uint32_t gain_q12)
{
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 2.0f;
    static uint32_t pub;
    drain();
    g_wires = en_mix_gain(par[P_MWIRES]);
    g_buoy = en_mix_gain(par[P_MBUOY]);
    g_station = en_mix_gain(par[P_MSTATION]);
    g_weather = en_mix_gain(par[P_MWEATHER]);
    while (n) {
        uint32_t k = n > BLK ? BLK : n, j;
        float dt = (float)k / EN_SR;
        play_g += ((en_playing ? 1.0f : 0.0f) - play_g) * fm_minf(dt / 0.8f, 1.0f);
        world_step(dt);
        wires_step(dt);
        whirr_step(dt);
        buoy_step(dt);
        station_step(dt);
        clock_ms(k);
        for (j = 0; j < k; j++)
            bufl[j] = bufr[j] = rvin[j] = 0.0f;
        render_wires(k, dt);
        render_buoy(k);
        render_station(k);
        render_weather(k, dt);
        render_space(k);
        render_bus(out, k, gain);
        if (++vu_n >= 64u) {
            float l = fm_sqrtf(vu_acc_l / (float)(k * 64u)), r = fm_sqrtf(vu_acc_r / (float)(k * 64u));
            en_vu_l = en_vu_l + (fm_minf(l * 4.0f, 1.2f) - en_vu_l) * 0.45f;
            en_vu_r = en_vu_r + (fm_minf(r * 4.0f, 1.2f) - en_vu_r) * 0.45f;
            vu_acc_l = vu_acc_r = 0.0f;
            vu_n = 0;
        }
        if (++pub >= 34u) {                      /* the world for the UI, every 0.2 s */
            pub = 0;
            world_publish();
        }
        out += 2 * k;
        n -= k;
    }
}

#ifdef EN_HOST
int en_dbg_sounding(float *midi, int *role)
{
    int i, n = 0;
    for (i = 0; i < EN_NW; i++)
        if (wr[i].amp > 0.06f && !wr[i].pending) {
            midi[n] = wr[i].midi;
            role[n++] = R_WIRE;
        }
    if (wh.amp > 0.08f && fm_fabsf(wh.midi - wh.cur) < 0.1f) {
        midi[n] = wh.cur;
        role[n++] = R_WHIRR;
    }
    for (i = 0; i < NPING; i++)
        if (pg[i].on && pg[i].lvl > 0.12f && pg[i].kill <= 0.0f) {
            midi[n] = pg[i].midi;
            role[n++] = R_BUOY;
        }
    return n;
}
#endif
#ifdef EN_HOST
float en_dbg_ride(void) { return ride_g; }      /* (the rider's gain now: the tests' dump) */
#endif
