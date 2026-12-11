/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * CARAVAN: ashtonwallen, 2026 */
/* The instrument (caravan.h). One compilation unit, -O2. The command queue and the render's shape are AMB-1's (by
 * way of FELT PIANO, CAVE and GLASS HARP). */
#include "caravan.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
const char *const EN_IQA_NAME[IQ_N] = {"free", "ayyub", "wahda", "maqsum", "baladi", "saidi", "malfuf", "heartbeat"};
const char *const EN_STAGE_NAME[ST_NSTAGE] = {"night", "first light", "walking", "the heat", "oasis", "camp",
                                              "sandstorm"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Pace", 0, 100, 50},   {"Day", 0, 100, 33},    {"Oases", 0, 100, 50},  {"Storms", 0, 100, 40},
    {"Space", 0, 100, 50},  {"Tone", 0, 100, 55},   {"Width", 0, 100, 60},  {"Ornament", 0, 100, 50},
    {"Desert", 0, 100, 60}, {"Touch", 0, 100, 70},
    {"Oud", 0, 100, EN_MIX0}, {"Ney", 0, 100, EN_MIX0}, {"Drums", 0, 100, EN_MIX0}, {"Drone", 0, 100, EN_MIX0},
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
/* Day: a whole caravan day in real minutes, 24 minutes .. 24 hours (60^(v/100)) */
static float day_minutes(int v) { return 24.0f * fm_exp2f((float)v * 0.01f * 5.9068906f); }
void en_param_text(int i, int v, char *buf)
{
    if (i == P_DAY) {
        uint32_t m = (uint32_t)(day_minutes(v) + 0.5f);
        if (m >= 1430u)
            put_s(buf, "24 h");
        else if (m >= 120u) {
            char *e = put_u(buf, m / 60u);
            *e++ = 'h';
            if (m % 60u >= 5u) {
                *e++ = (char)('0' + m % 60u / 10u);
                *e++ = (char)('0' + m % 10u);
            }
            *e = 0;
        } else
            put_s(put_u(buf, m), "m");
    } else if (i == P_STORMS && v == 0) {
        put_s(buf, "None");
    } else if (i == P_TOUCH && v == 0) {
        put_s(buf, "Off");
    } else if (i == P_DESERT || (i >= P_MOUD && i <= P_MDRONE)) {   /* levels: in dB */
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

/* -------------------------------------------------------------- maqamat --- */
/* Seven degrees, in cents above the tonic (quarter tones where the maqam has them: Bayati's and Saba's second at 150,
 * Rast's third at 350 and seventh at 1050). rest: the degrees a phrase may end on, as a mask of degree mod 7 (the
 * tonic, the ghammaz where the upper jins begins, the third where it is stable) */
typedef struct {
    const char *name;
    int16_t c[7];
    uint8_t rest;
} maqam_t;
enum { MQ_HIJAZ, MQ_BAYATI, MQ_RAST, MQ_KURD, MQ_NAHAWAND, MQ_SABA, MQ_NIKRIZ, MQ_AJAM, MQ_HIJAZKAR, MQ_N };
#define RM(a, b, c) (uint8_t)((1u << (a)) | (1u << (b)) | (1u << (c)))
static const maqam_t MAQ[MQ_N] = {
    {"Hijaz", {0, 100, 400, 500, 700, 800, 1000}, RM(0, 3, 4)},
    {"Bayati", {0, 150, 300, 500, 700, 800, 1000}, RM(0, 2, 3) | RM(4, 4, 4)},
    {"Rast", {0, 200, 350, 500, 700, 900, 1050}, RM(0, 2, 4)},
    {"Kurd", {0, 100, 300, 500, 700, 800, 1000}, RM(0, 2, 3) | RM(4, 4, 4)},
    {"Nahawand", {0, 200, 300, 500, 700, 800, 1100}, RM(0, 2, 4)},
    {"Saba", {0, 150, 300, 400, 700, 800, 1000}, RM(0, 2, 4)},
    {"Nikriz", {0, 200, 300, 600, 700, 900, 1000}, RM(0, 4, 4)},
    {"Ajam", {0, 200, 400, 500, 700, 900, 1100}, RM(0, 2, 4)},
    {"Hijazkar", {0, 100, 400, 500, 700, 800, 1100}, RM(0, 3, 4)},
};

/* -------------------------------------------------------------- routes --- */
/* each route: its knobs' recipe, its two maqamat (the day's, the evening's: same tonic, so the drone holds), the
 * oud's tonic (MIDI, octave 3), a walking tempo, its rhythms (walking, oasis), how stormy, its palette */
typedef struct {
    const char *name;
    int8_t v[P_NSTYLE];
    uint8_t mq[2];
    uint8_t tonic;
    uint8_t tempo;                               /* beats a minute at the walk */
    uint8_t iq_walk, iq_oasis, iq_camp;
    uint8_t climate;                             /* storms (scales the Storms knob's interval), % */
    uint8_t sky;
} route_t;

static const route_t ROUTES[EN_NSTYLES] = {
    /*                  Pac Day Oas Stm Spa Ton Wid Orn */
    {"Salt Road",      {50, 33, 50, 40, 50, 55, 60, 50}, {MQ_HIJAZ, MQ_KURD}, 50, 92, IQ_AYYUB, IQ_MAQSUM, IQ_BALADI, 50, 0},
    {"Barchan",        {45, 33, 50, 35, 55, 50, 65, 55}, {MQ_BAYATI, MQ_SABA}, 50, 84, IQ_AYYUB, IQ_BALADI, IQ_WAHDA, 40, 1},
    {"Tamarisk",       {55, 33, 60, 30, 45, 60, 60, 50}, {MQ_RAST, MQ_NAHAWAND}, 48, 100, IQ_MALFUF, IQ_MAQSUM, IQ_BALADI, 35, 2},
    {"Indigo Veil",    {40, 36, 45, 40, 65, 45, 70, 40}, {MQ_KURD, MQ_HIJAZ}, 52, 76, IQ_WAHDA, IQ_BALADI, IQ_WAHDA, 45, 3},
    {"Waterskin",      {50, 33, 75, 30, 50, 55, 60, 55}, {MQ_NAHAWAND, MQ_KURD}, 48, 96, IQ_AYYUB, IQ_MAQSUM, IQ_SAIDI, 30, 4},
    {"Hamada",         {35, 38, 35, 70, 60, 45, 70, 45}, {MQ_SABA, MQ_BAYATI}, 50, 72, IQ_WAHDA, IQ_SAIDI, IQ_WAHDA, 90, 5},
    {"Frankincense",   {50, 33, 50, 35, 60, 55, 60, 60}, {MQ_NIKRIZ, MQ_NAHAWAND}, 48, 88, IQ_AYYUB, IQ_BALADI, IQ_BALADI, 40, 6},
    {"Five Wells",     {60, 30, 80, 25, 45, 65, 60, 55}, {MQ_AJAM, MQ_NAHAWAND}, 58, 104, IQ_MALFUF, IQ_MAQSUM, IQ_SAIDI, 25, 7},
    {"Khamsin",        {55, 33, 45, 80, 55, 50, 70, 50}, {MQ_HIJAZKAR, MQ_HIJAZ}, 48, 90, IQ_AYYUB, IQ_SAIDI, IQ_BALADI, 100, 8},
    {"Hobble Rope",    {35, 40, 40, 35, 70, 40, 65, 40}, {MQ_KURD, MQ_BAYATI}, 57, 70, IQ_WAHDA, IQ_BALADI, IQ_WAHDA, 40, 9},
    {"Saddle Blanket", {45, 33, 50, 40, 55, 50, 60, 50}, {MQ_HIJAZ, MQ_NAHAWAND}, 55, 80, IQ_AYYUB, IQ_MAQSUM, IQ_BALADI, 50, 10},
    {"Date Stone",     {60, 30, 60, 35, 45, 60, 60, 55}, {MQ_RAST, MQ_NAHAWAND}, 55, 98, IQ_MALFUF, IQ_SAIDI, IQ_BALADI, 35, 11},
};
static const route_t *rt(int i) { return &ROUTES[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return rt(i)->name; }
const char *en_style_maqam(int i, int mode) { return MAQ[rt(i)->mq[mode & 1]].name; }
int en_style_tonic(int i, int mode) { (void)mode; return rt(i)->tonic; }
int en_style_sky(int i) { return rt(i)->sky; }
void en_style_recipe(int i, int16_t *par)
{
    int k;
    for (k = 0; k < P_NSTYLE; k++)
        par[k] = rt(i)->v[k];
}
static int fdiv7(int d) { return d >= 0 ? d / 7 : -((-d + 6) / 7); }
int en_deg_cents(int style, int mode, int deg)
{
    const maqam_t *m = &MAQ[rt(style)->mq[mode & 1]];
    int o = fdiv7(deg);
    return rt(style)->tonic * 100 + 1200 * o + m->c[deg - 7 * o];
}
int en_in_mode(int style, int mode, int cents)
{
    const maqam_t *m = &MAQ[rt(style)->mq[mode & 1]];
    int k, rel = ((cents - rt(style)->tonic * 100) % 1200 + 1200) % 1200;
    for (k = 0; k < 7; k++) {
        int d = rel - m->c[k];
        if (d > -8 && d < 8)
            return 1;
    }
    return rel > 1192;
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

/* -------------------------------------------------------- the phrase book --- */
/* Two-bar phrases in degrees of the maqam (0 the tonic, 7 its octave), each note's length in eighths (sixteen to a
 * phrase); RST is a rest. Written as an oud or ney player would play them: steps and turns, repeated notes, a held
 * note to end. Kinds: OPEN (low, ends away from home), CAD (comes home to the tonic), MID (round the ghammaz), HIGH
 * (the upper jins, to the octave), DESC (down from the top). A phrase is used only where the maqam may rest on its
 * last note. */
#define RST 99
enum { PK_OPEN, PK_CAD, PK_MID, PK_HIGH, PK_DESC, PK_N };
typedef struct {
    uint8_t kind, n;
    int8_t d[10];
    uint8_t l[10];
} phr_t;
static const phr_t BOOK[] = {
    {PK_OPEN, 8, {0, 1, 2, 3, 2, 1, 2, 3}, {2, 1, 1, 4, 1, 1, 2, 4}},
    {PK_OPEN, 8, {RST, 0, 1, 2, 3, 4, 3, RST}, {2, 1, 1, 2, 2, 4, 2, 2}},
    {PK_OPEN, 8, {0, 2, 1, 3, 2, 1, 2, 3}, {4, 2, 2, 3, 1, 1, 1, 2}},
    {PK_OPEN, 10, {0, 1, 2, 3, 2, 1, 2, 3, 1, 2}, {2, 1, 1, 2, 2, 1, 1, 1, 1, 4}},
    {PK_OPEN, 9, {-1, 0, 1, 2, 4, 3, 2, 3, 4}, {1, 1, 2, 2, 2, 1, 1, 2, 4}},
    {PK_OPEN, 7, {0, 0, 1, 0, 2, 3, 4}, {3, 1, 2, 2, 3, 1, 4}},
    {PK_CAD, 9, {2, 3, 2, 1, 0, 1, 0, -1, 0}, {2, 1, 1, 2, 2, 3, 1, 2, 2}},
    {PK_CAD, 9, {4, 3, 2, 1, 2, 3, 2, 1, 0}, {3, 1, 2, 1, 1, 2, 1, 1, 4}},
    {PK_CAD, 8, {3, 2, 1, 2, 1, 0, 1, 0}, {2, 1, 1, 2, 1, 1, 2, 6}},
    {PK_CAD, 7, {4, 3, 2, 1, 2, 1, 0}, {2, 2, 2, 2, 1, 1, 6}},
    {PK_CAD, 10, {2, 3, 2, 1, 0, 1, -1, -2, -1, 0}, {1, 1, 1, 1, 2, 2, 2, 1, 1, 4}},
    {PK_CAD, 10, {5, 4, 3, 4, 3, 2, 1, 2, 1, 0}, {2, 1, 1, 2, 1, 1, 2, 1, 1, 4}},
    {PK_MID, 9, {3, 4, 5, 4, 3, 4, 3, 2, 3}, {2, 2, 2, 2, 1, 1, 1, 1, 4}},
    {PK_MID, 8, {4, 4, 5, 6, 5, 4, 3, 4}, {2, 1, 1, 2, 2, 4, 2, 2}},
    {PK_MID, 9, {RST, 2, 3, 4, 5, 4, 3, 2, 3}, {1, 1, 1, 1, 2, 2, 2, 2, 4}},
    {PK_MID, 9, {4, 5, 4, 3, 2, 3, 2, 1, 2}, {3, 1, 2, 2, 2, 1, 1, 1, 3}},
    {PK_HIGH, 7, {5, 6, 7, 8, 7, 6, 7}, {2, 2, 4, 2, 1, 1, 4}},
    {PK_HIGH, 9, {4, 5, 6, 7, 8, 7, 6, 5, 4}, {1, 1, 1, 1, 2, 2, 2, 2, 4}},
    {PK_HIGH, 7, {7, 8, 9, 8, 7, 6, 7}, {4, 2, 2, 2, 1, 1, 4}},
    {PK_HIGH, 7, {6, 7, 8, 7, 6, 7, RST}, {2, 2, 1, 1, 2, 4, 4}},
    {PK_DESC, 8, {7, 6, 5, 4, 5, 6, 5, 4}, {3, 1, 2, 2, 2, 1, 1, 4}},
    {PK_DESC, 9, {8, 7, 6, 5, 6, 5, 4, 3, 4}, {1, 1, 2, 2, 1, 1, 2, 2, 4}},
    {PK_DESC, 9, {7, 5, 6, 5, 4, 3, 2, 3, 3}, {2, 2, 1, 1, 2, 2, 1, 1, 4}},
};
#define NBOOK (int)(sizeof BOOK / sizeof BOOK[0])
/* the oud's walking figures: one bar each, low on the tonic, the lower ghammaz below */
static const phr_t OST[] = {
    {PK_OPEN, 4, {0, 0, -3, 0}, {3, 1, 2, 2}},
    {PK_OPEN, 5, {0, 1, 0, -1, 0}, {2, 1, 1, 2, 2}},
    {PK_OPEN, 4, {0, 2, 1, 0}, {3, 1, 2, 2}},
    {PK_OPEN, 4, {0, RST, 0, -3}, {2, 2, 2, 2}},
    {PK_OPEN, 5, {0, -3, -2, -1, 0}, {3, 1, 1, 1, 2}},
};
#define NOST (int)(sizeof OST / sizeof OST[0])

static int phr_end(const phr_t *p)               /* its last sounding degree */
{
    int k;
    for (k = p->n - 1; k >= 0; k--)
        if (p->d[k] != RST)
            return p->d[k];
    return 0;
}

/* ------------------------------------------------------------ commands --- */
enum { C_SET, C_STYLE, C_WORLD, C_PLAY, C_NEXT, C_HOUR, C_FF, C_EVENT, C_NOTE, C_PANIC };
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
void en_hour(int clock) { post(C_HOUR, 0, clock); }
void en_ff(int minutes) { post(C_FF, 0, minutes); }
void en_event(int kind) { post(C_EVENT, kind, 0); }
void en_note(int note, int vel) { post(C_NOTE, note, vel); }
void en_panic(void) { post(C_PANIC, 0, 0); }

/* -------------------------------------------------------------- state --- */
volatile uint8_t en_playing, en_style_i, en_stage, en_ney_on, en_oud_on, en_beat16, en_iqa, en_voices, en_section;
volatile float en_pace, en_walk, en_storm, en_oud, en_ney, en_drum, en_dronev, en_vu_l, en_vu_r;
volatile int16_t en_tempo, en_last_cents;
volatile uint32_t en_now_ms, en_last_note_ms, en_notes_played;
#ifdef EN_HOST
void (*en_dbg_note)(uint32_t ms, int cents, float vel, int role, int what);
void (*en_dbg_event)(uint32_t ms, int kind, const char *what);
#define DBG_EVENT(k, s)                                                                                           \
    do {                                                                                                           \
        if (en_dbg_event)                                                                                          \
            en_dbg_event(en_now_ms, (k), (s));                                                                     \
    } while (0)
#define DBG_NOTE(c, v, r, w)                                                                                       \
    do {                                                                                                           \
        if (en_dbg_note)                                                                                           \
            en_dbg_note(en_now_ms, (c), (v), (r), (w));                                                            \
    } while (0)
#else
#define DBG_EVENT(k, s) ((void)0)
#define DBG_NOTE(c, v, r, w) ((void)0)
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
static inline float tau(float sec) { return fm_expf(-1.0f / (sec * EN_SR)); }
static inline float onepole(float fc) { return 1.0f - fm_expf(-FM_TWO_PI * fc / EN_SR); }

/* a state-variable filter (Zavalishin's TPT): the coefficients for f, Q */
typedef struct {
    float g, k, a1, a2, a3;
} svfc_t;
typedef struct {
    float ic1, ic2;
} svf_t;
static void svf_set(svfc_t *c, float f, float qq)
{
    c->g = fm_tanf(FM_PI * fm_clampf(f, 20.0f, 18000.0f) / EN_SR);
    c->k = 1.0f / qq;
    c->a1 = 1.0f / (1.0f + c->g * (c->g + c->k));
    c->a2 = c->g * c->a1;
    c->a3 = c->g * c->a2;
}
static inline float svf_bp(svf_t *s, const svfc_t *c, float x, float *lp)
{
    float v3 = x - s->ic2, v1 = c->a1 * s->ic1 + c->a2 * v3, v2 = s->ic2 + c->a2 * s->ic1 + c->a3 * v3;
    s->ic1 = 2.0f * v1 - s->ic1;
    s->ic2 = 2.0f * v2 - s->ic2;
    if (lp)
        *lp = v2;
    return v1;
}

#define BLK 64
static float bufl[BLK], bufr[BLK], rvin[BLK], oudb[BLK], oudr_[BLK];
static float g_oud, g_ney, g_drum, g_drone, g_desert;   /* the mix, as gains */
static int mode_i;                               /* the maqam playing (0 the day's, 1 the evening's) */

static int deg_cents(int deg) { return en_deg_cents(style_i, mode_i, deg); }

/* ------------------------------------------------------------ the oud --- */
/* Two strings a course (a hair apart), each a plucked string loop (Karplus and Strong: a delay a period long, a
 * gentle low-pass in the loop, a loss a pass), started from a burst of noise shaped by the pick: brighter for a
 * harder stroke, a notch where the risha strikes. The course rings until the next note damps it. Then a body (a
 * resonance low in the wood, a little nasal bite) on the oud's bus. */
#define KSN 1024
#define KSM (KSN - 1)
#define NOUD 6
static float ks_buf[NOUD * 2 * KSN] EN_POOL;
typedef struct {
    float *b[2];
    int w;
    float d[2], dt[2];                           /* the delay now, its target (a slide) */
    float z[2];                                  /* the loop filter's last input */
    float s, g, gd;                              /* the loop filter; the loss a sample; damped */
    float a, lp[2], comp;                        /* the loop's low-pass (one pole), its state; their delay */
    float lvl, lk;                               /* a level estimate (its fall a block) */
    float gl, gr;
    int16_t cents;
    uint8_t on, key, damp;
    uint32_t age;
} oud_t;
static oud_t oud[NOUD];
static uint32_t oud_age;
static float oud_line_gain = 1.0f;               /* the line's level (the stage's) */


static void ks_excite(oud_t *v, int k, float vel, float bright, int add)
{
    float *b = v->b[k], lp = 0.0f, a = 0.12f + 0.78f * bright;
    int n = (int)v->d[k] + 2, i, P = (int)(v->d[k] * (0.12f + 0.04f * (float)k)) + 1;
    if (n > KSM)
        n = KSM;
    for (i = 0; i < n; i++) {                    /* noise, low-passed by the stroke's brightness */
        int at = (v->w - n + i) & KSM;
        lp += (noise(&nrng) - lp) * a;
        b[at] = add ? b[at] * 0.55f + lp * vel : lp * vel;
    }
    for (i = n - 1; i >= P; i--) {               /* the pick's place: a comb notch */
        int at = (v->w - n + i) & KSM, bt = (v->w - n + i - P) & KSM;
        b[at] -= 0.55f * b[bt];
    }
}

static oud_t *oud_get(void)
{
    int i;
    oud_t *v = 0;
    uint32_t old = 0xFFFFFFFFu;
    for (i = 0; i < NOUD; i++)
        if (!oud[i].on)
            return &oud[i];
    for (i = 0; i < NOUD; i++)                   /* the quietest of the older ones */
        if (oud[i].age < old && !oud[i].key) {
            old = oud[i].age;
            v = &oud[i];
        }
    return v ? v : &oud[0];
}

/* a note on the oud: cents, level 0..1; slide_from: a pitch to slide up or down from (0: none). Returns the voice */
static oud_t *pluck(int cents, float vel, int slide_from, int key, int role)
{
    oud_t *v = oud_get();
    float tone = pf(P_TONE), f = ctof((float)cents), t60, p;
    int k;
    v->cents = (int16_t)cents;
    v->s = 0.5f;
    v->a = 0.4f + 0.36f * tone * (0.7f + 0.3f * vel);
    v->comp = v->s + (1.0f - v->a) / v->a;
    t60 = 2.6f * fm_clampf(fm_exp2f((5000.0f - (float)cents) / 1800.0f), 0.55f, 1.6f);
    v->g = fm_expf(-6.9078f / (t60 * f));
    v->gd = fm_expf(-6.9078f / (0.45f * f));
    for (k = 0; k < 2; k++) {
        float c = (float)cents + (k ? 3.5f : -1.5f);
        v->dt[k] = EN_SR / ctof(c) - v->comp;
        v->d[k] = slide_from ? EN_SR / ctof((float)slide_from + (k ? 3.5f : -1.5f)) - v->comp : v->dt[k];
        if (v->d[k] > (float)(KSN - 4))
            v->d[k] = (float)(KSN - 4);
        v->z[k] = 0.0f;
        v->lp[k] = 0.0f;
    }
    for (k = 0; k < 2; k++)
        ks_excite(v, k, vel * (k ? 0.85f : 1.0f) * 0.62f, (0.3f + 0.5f * vel) * (0.4f + 0.7f * tone), 0);
    p = ((float)(cents - 5000) / 1600.0f) * (0.2f + 0.6f * pf(P_WIDTH));
    p = fm_clampf(p, -0.7f, 0.7f) - 0.12f * pf(P_WIDTH);
    v->gl = 0.75f * (1.0f - 0.7f * p);
    v->gr = 0.75f * (1.0f + 0.7f * p);
    v->lvl = vel;
    v->lk = 1.0f;
    v->on = 1;
    v->key = (uint8_t)key;
    v->damp = 0;
    v->age = ++oud_age;
    en_notes_played++;
    en_last_note_ms = en_now_ms;
    DBG_NOTE(cents, vel, role, mode_i);
    (void)role;
    return v;
}
static void oud_damp(oud_t *v)
{
    if (v && v->on)
        v->damp = 1;
}
static void oud_retrem(oud_t *v, float vel)     /* the tremolo: the same course struck again */
{
    int k;
    if (!v || !v->on || v->damp)
        return;
    for (k = 0; k < 2; k++)
        ks_excite(v, k, vel * 0.42f, 0.4f + 0.4f * pf(P_TONE), 1);
    v->lvl = fm_maxf(v->lvl, vel * 0.8f);
}

/* ------------------------------------------------------------ the ney --- */
/* One reed flute: a fundamental with soft second and third harmonics, breath (noise through a narrow band at the
 * note, and a little air above), a chiff at the start of a breath, a scoop up into a tongued note, a glide between
 * slurred ones, vibrato that comes in on a held note. */
typedef struct {
    float ph, f, ft, gk;                         /* phase; Hz now, target; glide a block */
    float amp, at, ka, kr;                       /* level, target, rise and fall a block */
    float vph, vdep, vk;                         /* vibrato: phase, depth (0..1), its rate */
    float held;                                  /* seconds into the note */
    float chiff;
    float pan_l, pan_r;
    svf_t bp;
    float air_lp, air_hp;
    uint8_t on;
} ney_t;
static ney_t ney;
static float ney_line_gain = 1.0f;

static void ney_note(int cents, float vel, int tongued)
{
    float f = ctof((float)cents);
    ney.ft = f;
    if (tongued || !ney.on || ney.amp < 0.01f) {
        ney.f = f * fm_exp2f(-38.0f / 1200.0f);  /* the scoop up into it */
        ney.gk = 1.0f - fm_expf(-(float)BLK / (0.07f * EN_SR));
        ney.chiff = 0.6f + 0.4f * vel;
        ney.ka = 1.0f - fm_expf(-(float)BLK / ((0.06f + 0.1f * (1.0f - vel)) * EN_SR));
        ney.vdep = 0.0f;
        ney.held = 0.0f;
    } else {                                     /* slurred: a glide */
        ney.gk = 1.0f - fm_expf(-(float)BLK / (0.035f * EN_SR));
        ney.chiff = fm_maxf(ney.chiff, 0.12f);
        ney.held = 0.0f;
        ney.vdep *= 0.4f;
    }
    ney.at = (0.55f + 0.45f * vel) * ney_line_gain;
    ney.on = 1;
    en_notes_played++;
    en_last_note_ms = en_now_ms;
    en_last_cents = (int16_t)(cents - rt(style_i)->tonic * 100);
    DBG_NOTE(cents, vel, R_NEY, mode_i);
    (void)tongued;
}
static void ney_off(float sec)
{
    ney.at = 0.0f;
    ney.kr = 1.0f - fm_expf(-(float)BLK / (fm_maxf(sec, 0.03f) * EN_SR));
}

/* ---------------------------------------------------------- the drums --- */
/* The bendir (a big frame drum with a snare under the skin: a low dum, an edge tek, ghost ka's, all with the
 * snare's buzz) and the riq (a small skin and its jingles). Each hit: up to three decaying membrane modes (the dum's
 * falling a little in pitch), a noise part through a band (the slap, the buzz, the jingles) */
enum { H_DUM, H_TEK, H_KA, H_RIQ, H_RIQS, H_SOFT };
/* noise buses shared by every hit: the dum's thump, the edge's slap, the snare's buzz, the riq's jingles (each hit
 * adds its own envelope to them) */
enum { NB_THUMP, NB_SLAP, NB_BUZZ, NB_JING, NB_N };
#define NDRUM 8
typedef struct {
    float y1[3], y2[3], c[3], r2[3];             /* membrane modes: two-pole resonators */
    float lvl, rb;                               /* a level estimate, its fall a block */
    float nz[NB_N], nzb[NB_N];                   /* its part of each noise bus; their fall a block */
    float gl, gr;
    uint8_t on, nm;
} drum_t;
static drum_t dr[NDRUM];
static svfc_t nb_c[NB_N + 1];
static svf_t nb_s[NB_N + 1];

static float drum_line_gain = 1.0f, riq_gain;

static drum_t *drum_get(void)
{
    int i, b = 0;
    float lo = 1e9f;
    for (i = 0; i < NDRUM; i++)
        if (!dr[i].on)
            return &dr[i];
    for (i = 0; i < NDRUM; i++)
        if (dr[i].lvl < lo) {
            lo = dr[i].lvl;
            b = i;
        }
    return &dr[b];
}
static void drum_mode(drum_t *v, int m, float f, float amp, float t60)
{
    float r = fm_expf(-6.9078f / (t60 * EN_SR)), w = FM_TWO_PI * f / EN_SR, s = fm_sinf(w * 0.5f);
    v->c[m] = 2.0f * r * (1.0f - 2.0f * s * s);
    v->r2[m] = r * r;
    v->y1[m] = amp * fm_sinf(w);
    v->y2[m] = 0.0f;
}
static void drum_noise(drum_t *v, int b, float amp, float t)
{
    v->nz[b] = amp;
    v->nzb[b] = fm_expf(-(float)BLK / (t * EN_SR));
}
static void drum_hit(int h, float vel)
{
    drum_t *v;
    float tone = pf(P_TONE), w = pf(P_WIDTH), p = 0.0f;
    int k;
    if (vel <= 0.0f)
        return;
    v = drum_get();
    for (k = 0; k < NB_N; k++)
        v->nz[k] = 0.0f;
    v->nm = 0;
    switch (h) {
    case H_DUM: case H_SOFT: {                   /* the dum: low and round; the snare buzzes */
        float s = h == H_SOFT ? 0.55f : 1.0f, d = h == H_SOFT ? 1.25f : 1.0f;
        drum_mode(v, 0, 63.0f, vel * 0.55f * s, 0.55f * d);
        drum_mode(v, 1, 101.0f, vel * 0.2f * s, 0.3f * d);
        drum_mode(v, 2, 137.0f, vel * 0.08f * s, 0.18f * d);
        v->nm = 3;
        drum_noise(v, NB_THUMP, vel * 0.3f * s, 0.014f);
        drum_noise(v, NB_BUZZ, vel * (0.05f + 0.05f * tone) * s, 0.12f);
        p = -0.05f;
        break;
    }
    case H_TEK: case H_KA: {                     /* the edge: higher modes, short; a slap of noise; the buzz */
        float s = h == H_KA ? 0.4f : 1.0f;
        drum_mode(v, 0, 340.0f, vel * 0.17f * s, 0.11f);
        drum_mode(v, 1, 545.0f, vel * 0.12f * s, 0.07f);
        v->nm = 2;
        drum_noise(v, NB_SLAP, vel * (0.2f + 0.14f * tone) * s, 0.016f);
        drum_noise(v, NB_BUZZ, vel * (0.05f + 0.06f * tone) * s, 0.09f);
        p = 0.32f;
        break;
    }
    case H_RIQ: case H_RIQS: {                   /* the jingles: a bright ring of brass */
        float s = h == H_RIQS ? 0.38f : 1.0f;
        drum_noise(v, NB_JING, vel * (0.12f + 0.06f * tone) * s, h == H_RIQS ? 0.05f : 0.1f);
        if (h == H_RIQ) {
            drum_mode(v, 0, 610.0f, vel * 0.05f, 0.05f);   /* its small skin */
            v->nm = 1;
        }
        p = -0.42f;
        break;
    }
    }
    p *= 0.3f + 0.9f * w;
    v->gl = 0.8f * (1.0f - p);
    v->gr = 0.8f * (1.0f + p);
    v->lvl = vel;
    v->rb = fm_expf(-(float)BLK / (0.25f * EN_SR));
    v->on = 1;
    DBG_NOTE(h, vel, R_DRUM, h);
}
/* -------------------------------------------------------------- the drone --- */
/* A reed drone: the tonic two octaves under the oud's, its fifth and octave, each two saws a few cents apart, through
 * a soft low-pass that breathes */
typedef struct {
    float ph[6], inc[6];
    float lvl[3], tg[3];
    svf_t f[2];
    float lfo;
    int16_t cents;
} drone_t;
static drone_t drn;
static float drone_gain = 1.0f;

static void drone_tune(void)
{
    static const int IV[3] = {0, 700, 1200};
    int k;
    drn.cents = (int16_t)(rt(style_i)->tonic * 100 - 2400);
    while (drn.cents < 3500)
        drn.cents = (int16_t)(drn.cents + 1200);
    drn.inc[0] = ctof((float)drn.cents - 2.8f) / EN_SR;
    drn.inc[1] = ctof((float)drn.cents + 3.2f) / EN_SR;
    drn.inc[2] = ctof((float)(drn.cents + IV[1]) + 1.0f) / EN_SR;
    drn.inc[3] = ctof((float)(drn.cents + IV[2]) - 1.5f) / EN_SR;
    for (k = 0; k < 3; k++)
        DBG_NOTE(drn.cents + IV[k], 0.5f, R_DRONE, k);
}
static inline float blep(float t, float dt)     /* polyBLEP */
{
    if (t < dt) {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt) {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}

/* ------------------------------------------------------------ the desert --- */
/* wind (two bands of noise, their centres wandering, gusts), sand underfoot on the beat, camel bells (tuned to the
 * tonic and fifth, far up), the fire at camp, water at an oasis */
#define NBELL 3
typedef struct {
    float y1[3], y2[3], c[3], r2[3];
    float lvl, rb, gl, gr;
    uint8_t on;
} bell_t;
static bell_t bell[NBELL];
static svf_t wind_s[2];
static float wind_ph, wind_g, step_nz, step_lp, step_pan, fire_a, fire_lp, drip_ph, drip_inc, drip_a;
static float amb_walk, amb_fire, amb_water, amb_hiss, amb_on;

static void bell_ring(float vel)
{
    bell_t *b = 0;
    int i, m, c;
    float lo = 1e9f;
    static const float R[3] = {1.0f, 2.42f, 4.18f}, A[3] = {1.0f, 0.45f, 0.2f};
    for (i = 0; i < NBELL; i++)
        if (!bell[i].on || bell[i].lvl < lo) {
            lo = bell[i].on ? bell[i].lvl : -1.0f;
            b = &bell[i];
        }
    c = rt(style_i)->tonic * 100 + (frand() < 0.6f ? 2400 : 1900);
    for (m = 0; m < 3; m++) {
        float f = ctof((float)c) * R[m], r = fm_expf(-6.9078f / ((0.9f - 0.2f * (float)m) * EN_SR)), w = FM_TWO_PI * f / EN_SR;
        float s = fm_sinf(w * 0.5f);
        b->c[m] = 2.0f * r * (1.0f - 2.0f * s * s);
        b->r2[m] = r * r;
        b->y1[m] = vel * 0.05f * A[m] * fm_sinf(w);
        b->y2[m] = 0.0f;
    }
    b->lvl = vel;
    b->rb = fm_expf(-6.9078f * (float)BLK / (0.9f * EN_SR));
    {
        float p = (frand() * 2.0f - 1.0f) * 0.7f;
        b->gl = 1.0f - p;
        b->gr = 1.0f + p;
    }
    b->on = 1;
    DBG_NOTE(c, vel, R_BELL, 0);
}

/* ------------------------------------------------------------- pending --- */
/* things to come, in samples: a note a few ms behind the grid (each player's own small lean), a tremolo stroke */
enum { Q_OUD, Q_NEY, Q_NEYOFF, Q_DRUM, Q_TREM, Q_BELL };
#define NPEND 32
static struct {
    int32_t wait;
    int16_t c;
    uint8_t type, used, flag;
    float v;
} pend[NPEND];
static void later(float sec, int type, int c, float v, int flag)
{
    int i;
    for (i = 0; i < NPEND; i++)
        if (!pend[i].used) {
            pend[i].used = 1;
            pend[i].wait = (int32_t)(sec * EN_SR);
            pend[i].type = (uint8_t)type;
            pend[i].c = (int16_t)c;
            pend[i].v = v;
            pend[i].flag = (uint8_t)flag;
            return;
        }
}

/* -------------------------------------------------------------- lines --- */
/* A line is what one player has to play: notes (a degree, a length in sixteenths, flags) one after another. In
 * metered time the conductor steps them on the rhythm's sixteenths; in free time (a taqsim) each note lasts its
 * length at the line's own slow pace, held longer at a phrase's end. */
#define LN 160
#define F_NEW 1                                  /* a phrase begins (a breath; a place to stop) */
#define F_END 2                                  /* a phrase's last note (held in free time) */
#define F_TREM 4                                 /* the oud's tremolo */
#define F_ACC 8                                  /* an accent */
#define F_SLIDE 16                               /* slide into it */
typedef struct {
    int8_t d[LN];
    uint8_t l[LN], f[LN];
    int n, pos;
    int32_t left;                                /* sixteenths (metered) or samples (free) left of the note */
    float sp16;                                  /* free time: a sixteenth's seconds */
    int oct;                                     /* degrees added (7: an octave up) */
    float lvl;
    uint8_t metered, cut, inst;                  /* cut: stop at the next phrase start */
    int last_deg;
    oud_t *v;                                    /* the oud's course sounding */
} line_t;
enum { L_OUD, L_NEY };
static line_t ln[2];

static void line_clear(line_t *L)
{
    L->n = L->pos = 0;
    L->left = 0;
    L->cut = 0;
}
static int line_busy(const line_t *L) { return L->pos < L->n || L->left > 0; }
static void line_push(line_t *L, int d, int len16, int fl)
{
    if (L->n >= LN)
        return;
    if (L->n == 0 && L->pos == 0)
        fl |= F_NEW;
    L->d[L->n] = (int8_t)d;
    L->l[L->n] = (uint8_t)(len16 > 255 ? 255 : len16 < 1 ? 1 : len16);
    L->f[L->n] = (uint8_t)fl;
    L->n++;
}
static void line_rest(line_t *L, int len16)
{
    while (len16 > 0) {
        int k = len16 > 64 ? 64 : len16;
        line_push(L, RST, k, 0);
        len16 -= k;
    }
}

/* a phrase onto a line: shifted by sh degrees; trem: the oud's tremolo on long notes; het: the ney's way with a tune
 * the oud plays (short notes on weak eighths melt into the note before); orn: a turn into some long notes */
static void line_phrase(line_t *L, const phr_t *p, int sh, int trem, int het, float orn)
{
    int k, at = 0, first = 1;
    for (k = 0; k < p->n; k++) {
        int d = p->d[k], len = p->l[k] * 2, fl = 0;
        if (first) {
            fl |= F_NEW;
            first = 0;
        }
        if (k == p->n - 1 || (k == p->n - 2 && p->d[p->n - 1] == RST))
            fl |= F_END;
        if (at % 8 == 0)
            fl |= F_ACC;
        if (d == RST) {
            line_push(L, RST, len, fl & F_NEW);
            at += p->l[k];
            continue;
        }
        if (het && p->l[k] == 1 && (at & 1) && L->n > 0 && L->d[L->n - 1] != RST && !(fl & F_END)) {
            L->l[L->n - 1] = (uint8_t)(L->l[L->n - 1] + len);   /* held through */
            at += p->l[k];
            continue;
        }
        if (orn > 0.0f && p->l[k] >= 3 && !(fl & F_NEW) && k > 0 && p->d[k - 1] != d + 1 && p->d[k - 1] != RST &&
            frand() < orn) {   /* a turn: the note above, then it */
            line_push(L, d + sh + 1, 1, fl & ~F_END);
            len -= 1;
            fl &= ~F_ACC;
        } else if (orn > 0.0f && L->inst == L_OUD && p->l[k] >= 2 && k > 0 && p->d[k - 1] != RST &&
                   (p->d[k - 1] - d == 1 || d - p->d[k - 1] == 1) && frand() < orn * 0.35f)
            fl |= F_SLIDE;
        if (trem && p->l[k] >= 3)
            fl |= F_TREM;
        line_push(L, d + sh, len, fl);
        at += p->l[k];
    }
}

/* ---------------------------------------------------------- the conductor --- */
/* scenes: what the music is doing (the stage, as the musicians have caught up with it) */
enum { SC_NONE, SC_WALK, SC_HEAT, SC_OASIS, SC_CAMP, SC_NIGHT, SC_DAWN, SC_STORM };
static struct {
    int scene, want;
    int iqa;
    float tempo, tempo_t;                        /* beats a minute: now, heading */
    float step_s;                                /* samples a sixteenth */
    float step_acc;
    int step, bar;
    int walk_k;                                  /* the walk's plan: where in its cycle */
    int tunes_here;
    int fill;                                    /* this bar ends in a fill */
    int32_t rest;                                /* free time: samples of silence before the next taqsim */
    int sayr;
    float pace;
    int wait_bars;                               /* metered: bars of drums alone before the lines go on */
    int brk;                                     /* a tune just ended: a break first */
    int answered;                                /* night: the oud has answered this taqsim */
} cd;

static int pick_phrase(int kind, int avoid)       /* a phrase of the kind that may end where the maqam may rest */
{
    const maqam_t *m = &MAQ[rt(style_i)->mq[mode_i]];
    int i, n = 0, cand[NBOOK];
    for (i = 0; i < NBOOK; i++) {
        int e = phr_end(&BOOK[i]), r = ((e % 7) + 7) % 7;
        if (BOOK[i].kind != kind || i == avoid)
            continue;
        if (kind != PK_HIGH && !(m->rest >> r & 1u))
            continue;
        if (kind == PK_OPEN && e == 0)
            continue;
        cand[n++] = i;
    }
    if (!n)
        for (i = 0; i < NBOOK; i++)
            if (BOOK[i].kind == kind && (kind != PK_OPEN || phr_end(&BOOK[i]) != 0) &&
                (kind == PK_HIGH || (m->rest >> (((phr_end(&BOOK[i]) % 7) + 7) % 7) & 1u)))
                cand[n++] = i;
    if (!n)                                      /* (a cadence always fits) */
        for (i = 0; i < NBOOK; i++)
            if (BOOK[i].kind == PK_CAD)
                cand[n++] = i;
    return cand[irand(n)];
}

/* a tune in A A' B A: an opening and a cadence, the opening and another cadence, the high phrase and the way down,
 * the opening and the first cadence again */
static int tune_p[8];
static void tune_make(void)
{
    int o = pick_phrase(PK_OPEN, -1), c = pick_phrase(PK_CAD, -1), c2 = pick_phrase(PK_CAD, c);
    int h = pick_phrase(frand() < 0.5f ? PK_HIGH : PK_MID, -1), d = pick_phrase(PK_DESC, -1);
    tune_p[0] = o, tune_p[1] = c, tune_p[2] = o, tune_p[3] = c2;
    tune_p[4] = h, tune_p[5] = d, tune_p[6] = o, tune_p[7] = c;
    W.tunes++;
    DBG_EVENT(EV_TUNE, "a tune");
}

static void set_iqa(int iq) { cd.iqa = iq; en_iqa = (uint8_t)iq; }

/* the plan for the next stretch of a metered scene: what each line will play (and the rhythm) */
static void plan_walk(int heat)
{
    line_t *o = &ln[L_OUD], *n = &ln[L_NEY];
    float orn = 0.35f * pf(P_ORNAMENT);
    int k = cd.walk_k++ % 4;
    set_iqa(heat ? IQ_WAHDA : rt(style_i)->iq_walk);
    if (k == 0 || k == 2) {                      /* two bars of the walking figure */
        int f = irand(NOST), b;
        for (b = 0; b < 2; b++)
            line_phrase(o, &OST[b == 0 ? f : (f + 1 + irand(NOST - 1)) % NOST], 0, 0, 0, 0.0f);
        if (!heat && k == 0 && frand() < 0.3f + 0.2f * pf(P_ORNAMENT)) {   /* the ney calls over it */
            line_phrase(n, &BOOK[pick_phrase(frand() < 0.5f ? PK_MID : PK_HIGH, -1)], 7, 0, 0, orn);
        } else
            line_rest(n, 32);
    } else {                                     /* the oud's phrase: a call, then its answer home */
        const phr_t *p = &BOOK[pick_phrase(k == 1 ? (frand() < 0.7f ? PK_OPEN : PK_MID) : PK_CAD, -1)];
        line_phrase(o, p, 0, 0, 0, orn);
        if (!heat && k == 3 && frand() < 0.35f)  /* the ney doubles the answer an octave up */
            line_phrase(n, p, 7, 0, 1, orn * 0.5f);
        else
            line_rest(n, 32);
        if (heat && frand() < 0.5f) {            /* in the heat, more air between */
            line_rest(o, 32);
            line_rest(n, 32);
        }
    }
}

static void plan_tune(int camp)
{
    line_t *o = &ln[L_OUD], *n = &ln[L_NEY];
    float orn = 0.4f * pf(P_ORNAMENT);
    int i, trem = !camp && pf(P_ORNAMENT) > 0.3f;
    tune_make();
    set_iqa(camp ? rt(style_i)->iq_camp : rt(style_i)->iq_oasis);
    for (i = 0; i < 8; i++) {
        const phr_t *p = &BOOK[tune_p[i]];
        if (camp && (i == 4 || i == 5)) {        /* at camp the ney takes the B alone over the oud's figure */
            int b;
            for (b = 0; b < 2; b++)
                line_phrase(o, &OST[irand(NOST)], 0, 0, 0, 0.0f);
            line_phrase(n, p, 7, 0, 0, orn);
            continue;
        }
        line_phrase(o, p, 0, trem, 0, orn);
        if (i < 2)                               /* the ney comes in the second time round */
            line_rest(n, 32);
        else
            line_phrase(n, p, 7, 0, 1, orn * 0.6f);
    }
    cd.tunes_here++;
}

/* a taqsim: the sayr up through the maqam and home (in free time) */
static void plan_taqsim(line_t *L, int len)
{
    static const uint8_t SAYR[6] = {PK_OPEN, PK_OPEN, PK_MID, PK_HIGH, PK_DESC, PK_CAD};
    int i, sh = L->inst == L_NEY ? 7 : 0;
    float orn = 0.45f * pf(P_ORNAMENT);
    for (i = 0; i < len; i++) {
        int s = len >= 6 ? i : i == 0 ? 0 : i == len - 1 ? 5 : 1 + irand(4);
        const phr_t *p = &BOOK[pick_phrase(SAYR[s], -1)];
        line_phrase(L, p, sh, 0, 0, orn);
        if (i < len - 1)
            line_rest(L, 2 + irand(5));          /* a breath between */
    }
    W.tunes++;
}

/* --------------------------------------------------------- the line player --- */
static void line_note(line_t *L, int k, float sec_len)
{
    int d = L->d[k], fl = L->f[k], c;
    float vel;
    if (d == RST) {
        if (L->inst == L_NEY)
            ney_off(0.12f);
        else if (L->v)
            later(0.08f, Q_OUD, 0, 0.0f, 0xFF);  /* (a damp) */
        return;
    }
    c = deg_cents(d + L->oct);
    vel = (fl & F_ACC ? 0.9f : 0.74f) * (fl & F_NEW ? 1.05f : 1.0f) * (0.94f + 0.1f * frand());
    vel = fm_clampf(vel, 0.1f, 1.0f);
    if (L->inst == L_OUD) {
        later(0.006f, Q_OUD, c, vel, fl);
        if ((fl & F_TREM) && sec_len > 0.0f) {   /* the tremolo: struck again each sixteenth, softer */
            float t = cd.scene >= SC_NIGHT ? 0.09f : sec_len, at = t;
            int i;
            for (i = 0; i < 12 && at < sec_len * (float)L->l[k] - 0.01f; i++, at += t)
                later(0.006f + at, Q_TREM, 0, vel * (0.62f - 0.03f * (float)i), 0);
        }
    } else {
        int tongued = (fl & F_NEW) || (k > 0 && L->d[k - 1] == RST) || (k > 0 && L->d[k - 1] + L->oct == d + L->oct);
        later(0.0f, Q_NEY, c, vel, tongued);
    }
    L->last_deg = d;
}

/* metered: one sixteenth on */
static void line_tick(line_t *L)
{
    if (L->left > 0)
        L->left--;
    if (L->left > 0)
        return;
    if (L->pos >= L->n) {                        /* done: the line falls quiet */
        if (L->n) {
            if (L->inst == L_NEY)
                ney_off(0.2f);
            line_clear(L);
        }
        return;
    }
    if (L->cut && (L->f[L->pos] & F_NEW)) {     /* stopped at a phrase's start */
        if (L->inst == L_NEY)
            ney_off(0.3f);
        line_clear(L);
        return;
    }
    line_note(L, L->pos, cd.step_s / EN_SR);
    L->left = L->l[L->pos];
    L->pos++;
}

/* free time: k samples on */
static void line_free(line_t *L, int32_t k)
{
    if (L->left > 0) {
        L->left -= k;
        if (L->left > 0)
            return;
    }
    if (L->pos >= L->n) {
        if (L->n) {
            if (L->inst == L_NEY)
                ney_off(0.6f);
            line_clear(L);
        }
        return;
    }
    if (L->cut && (L->f[L->pos] & F_NEW)) {
        if (L->inst == L_NEY)
            ney_off(0.5f);
        line_clear(L);
        return;
    }
    {
        int i = L->pos, fl = L->f[i];
        float s = (float)L->l[i] * L->sp16 * (0.9f + 0.2f * frand());
        if (fl & F_END)
            s *= 2.2f;                           /* the phrase's last note: held */
        else if (L->l[i] >= 6)
            s *= 1.3f;
        else if (L->l[i] == 1)
            s *= 1.15f;                          /* (quick notes not rushed) */
        line_note(L, i, L->sp16);
        L->left = (int32_t)(s * EN_SR);
        L->pos++;
    }
}

/* -------------------------------------------------------------- rhythms --- */
/* each iqa' over a bar of sixteenths: D dum, T tek, k ka (ghost), d a soft dum, . nothing. The riq's jingles follow
 * the strokes (J on a dum or tek, j between) */
static const char *const IQA[IQ_N] = {
    "................", "D..DT.k.D..DT.k.", "D.....k.T...k...", "D.T...T.D...T...",
    "D.D...T.D...T...", "D.T...D.D...T...", "D..T..T.D..T..T.", "D.......d.......",
};
static const char *const IQA_ORN[IQ_N] = {
    "................", "D.kDT.k.D.kDT.kk", "D...k.k.T.k.k.k.", "D.T.k.T.D.k.T.k.",
    "D.D.k.T.D.k.T.k.", "D.T.k.D.D.k.T.k.", "D.kT.kT.D.kT.kT.", "D.......d.......",
};
static const char FILL[] = "TkTkT.k.";           /* the last half bar of a tune's last bar */

static void drums_step(int s)
{
    char c;
    float acc = s == 0 ? 1.0f : (s % 4 == 0 ? 0.86f : 0.8f), g = drum_line_gain, rq = riq_gain;
    int orn = cd.scene == SC_OASIS || (cd.scene == SC_WALK && (cd.bar & 3) == 3);
    if (cd.iqa == IQ_NONE || g < 0.003f)
        return;
    c = (cd.fill && s >= 8) ? FILL[s - 8] : (orn ? IQA_ORN : IQA)[cd.iqa][s];
    g *= 0.94f + 0.12f * frand();
    switch (c) {
    case 'D': later(0.0f, Q_DRUM, H_DUM, acc * g, 0); break;
    case 'd': later(0.0f, Q_DRUM, H_SOFT, 0.7f * g, 0); break;
    case 'T': later(0.003f, Q_DRUM, H_TEK, acc * 0.85f * g, 0); break;
    case 'k': later(0.004f, Q_DRUM, H_KA, 0.8f * g, 0); break;
    default: break;
    }
    if (rq > 0.003f) {
        if (c == 'D' || c == 'T')
            later(0.002f, Q_DRUM, H_RIQ, acc * rq, 0);
        else if (!(s & 1))
            later(0.005f, Q_DRUM, H_RIQS, (0.7f + 0.3f * frand()) * rq, 0);
    }
    if (c == 'D' && (s & 7) == 0 && cd.scene == SC_WALK && frand() < 0.12f && amb_walk > 0.3f)   /* a camel's bell on the beat */
        later(0.01f + 0.04f * frand(), Q_BELL, 0, 0.5f + 0.5f * frand(), 0);
    if (c == 'D' || c == 'T')
        en_drum = 1.0f;
}

/* --------------------------------------------------------------- the world --- */
int en_stage_of(const en_world_t *w)
{
    int h = w->clock;
    if (w->storm_on)
        return ST_STORM;
    if (h >= 21 * 60 + 30 || h < 5 * 60)
        return ST_NIGHT;
    if (h < 6 * 60 + 30)
        return ST_DAWN;
    if (w->oasis_left)
        return ST_OASIS;
    if (h >= 19 * 60)
        return ST_CAMP;
    if (h >= 12 * 60 + 30 && h < 14 * 60 + 30)
        return ST_HEAT;
    return ST_WALK;
}

void en_world_fresh(int style, en_world_t *w)
{
    int i;
    for (i = 0; i < (int)sizeof *w; i++)
        ((uint8_t *)w)[i] = 0;
    w->magic = EN_WORLD_MAGIC;
    w->style = (uint8_t)style;
    w->rng = en_hash(0x43525631u, (uint32_t)style);
    w->clock = 5 * 60 + 40;                      /* first light: the oud warms up, then the caravan sets off */
    w->day = 1;
    w->leg = (uint16_t)(500 + wrand(w, 300));
    w->storm_left = (uint16_t)(300 + wrand(w, 900));
    w->camels = (uint8_t)(4 + wrand(w, 3));
}
int en_world_valid(const en_world_t *w, int style)
{
    return w->magic == EN_WORLD_MAGIC && w->style == style && w->clock < 1440 && w->leg <= 1000 &&
           w->camels >= 3 && w->camels <= 9 && w->mode < 2 && w->oasis_left <= 400 && w->storm_on <= 200;
}

static int ff_on;
static float cmin_acc;                           /* caravan minutes owed */
static int32_t sec_left;
static int sec_n;

static float storm_interval(void)                /* caravan minutes between sandstorms */
{
    float v = (float)par[P_STORMS], c = (float)rt(style_i)->climate * 0.01f;
    return 900.0f * fm_exp2f((50.0f - v) / 22.0f) / (0.4f + 0.9f * c);
}

static void storm_start(void)
{
    W.storm_on = (uint16_t)(45 + wrand(&W, 45));
    W.storms++;
    W.storm_left = (uint16_t)fm_minf(storm_interval() * (0.6f + 0.8f * (float)wrand(&W, 1000) * 0.001f), 60000.0f);
    DBG_EVENT(EV_STORM, "a sandstorm");
}

static void world_cmin(void)                     /* a caravan minute */
{
    int st = en_stage_of(&W), was = st;
    W.clock = (uint16_t)(W.clock + 1u);
    if (W.clock >= 1440u) {
        W.clock = 0;
        W.day++;
    }
    if (W.oasis_left) {
        W.oasis_left--;
        if (!W.oasis_left) {                     /* the caravan moves on: the next leg */
            W.leg = (uint16_t)(700 + wrand(&W, 300));
            DBG_EVENT(EV_NONE, "leaves the oasis");
        }
    }
    if (W.storm_on) {
        W.storm_on--;
        if (!W.storm_on)
            DBG_EVENT(EV_NONE, "the storm passes");
    }
    if (st == ST_WALK || st == ST_HEAT) {
        float hours = 8.0f * fm_exp2f((50.0f - (float)par[P_OASES]) / 30.0f);   /* walking hours a leg */
        float step = 1000.0f / (hours * 60.0f) * (st == ST_HEAT ? 0.7f : 1.0f) * (0.85f + 0.3f * pf(P_PACE));
        int dl = (int)step + ((float)wrand(&W, 1000) * 0.001f < step - (float)(int)step ? 1 : 0);
        W.leg = (uint16_t)(W.leg > dl ? W.leg - dl : 0);
        if (!W.leg) {                            /* an oasis */
            W.oasis_left = (uint16_t)(80 + wrand(&W, 60));
            W.oases++;
            if (wrand(&W, 3) == 0 && W.camels < 9)
                W.camels++;
            else if (wrand(&W, 4) == 0 && W.camels > 3)
                W.camels--;
            DBG_EVENT(EV_OASIS, "an oasis");
        }
        if (par[P_STORMS] > 0) {
            if (W.storm_left)
                W.storm_left--;
            if (!W.storm_left)
                storm_start();
        } else if (!W.storm_left)
            W.storm_left = 600;
    }
    st = en_stage_of(&W);
    if (st != was) {
        if (st == ST_CAMP)
            DBG_EVENT(EV_CAMP, "makes camp");
        else if (st == ST_DAWN)
            DBG_EVENT(EV_DAWN, "first light");
    }
    en_stage = (uint8_t)st;
}

static void world_second(void)
{
    float rate = 1440.0f / (day_minutes(par[P_DAY]) * 60.0f);
    cmin_acc += rate;
    while (cmin_acc >= 1.0f) {
        cmin_acc -= 1.0f;
        world_cmin();
    }
    if (++sec_n >= 60) {
        sec_n = 0;
        W.minutes++;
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

/* ------------------------------------------------------------- the stage's mix --- */
/* what each stage asks of the band: levels (oud, ney, drums, riq, drone), the drone's brightness, the desert's
 * parts, how the camels walk */
typedef struct {
    float oud, ney, drum, riq, drone, bright, wind, walk, fire, water, pace;
} look_t;
static const look_t LOOK[ST_NSTAGE] = {
    /*            oud   ney  drum  riq   drone brt  wind  walk  fire water pace */
    /* night */ {0.7f, 0.85f, 0.0f, 0.0f, 0.45f, 0.25f, 0.35f, 0.0f, 0.5f, 0.0f, 0.0f},
    /* dawn  */ {1.35f, 0.9f, 0.0f, 0.0f, 0.85f, 0.35f, 0.4f, 0.0f, 0.2f, 0.0f, 0.0f},
    /* walk  */ {1.25f, 0.85f, 1.1f, 0.0f, 0.9f, 0.45f, 0.55f, 1.0f, 0.0f, 0.0f, 1.0f},
    /* heat  */ {1.15f, 0.8f, 0.75f, 0.0f, 0.8f, 0.55f, 0.4f, 0.6f, 0.0f, 0.0f, 0.65f},
    /* oasis */ {1.0f, 1.0f, 1.0f, 0.75f, 0.95f, 0.5f, 0.25f, 0.0f, 0.0f, 1.0f, 0.0f},
    /* camp  */ {1.05f, 0.95f, 0.8f, 0.0f, 0.9f, 0.35f, 0.3f, 0.0f, 1.0f, 0.0f, 0.0f},
    /* storm */ {0.0f, 0.0f, 0.7f, 0.0f, 1.4f, 0.2f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f},
};
static look_t lk;                                /* the levels now (slid toward the stage's) */

static int scene_of(int st)
{
    static const uint8_t S[ST_NSTAGE] = {SC_NIGHT, SC_DAWN, SC_WALK, SC_HEAT, SC_OASIS, SC_CAMP, SC_STORM};
    return S[st];
}
static int metered(int sc) { return sc == SC_WALK || sc == SC_HEAT || sc == SC_OASIS || sc == SC_CAMP || sc == SC_STORM; }

static float base_tempo(int sc)
{
    float t = (float)rt(style_i)->tempo * (0.84f + 0.32f * pf(P_PACE));
    switch (sc) {
    case SC_HEAT: return t * 0.86f;
    case SC_OASIS: return t * 1.1f;
    case SC_CAMP: return t * 0.92f;
    case SC_STORM: return t * 0.5f;
    default: return t;
    }
}

/* the musicians catch up with the world: a new scene once the lines have stopped at a phrase's end */
static void scene_start(int sc)
{
    int i;
    cd.scene = sc;
    cd.walk_k = 0;
    cd.tunes_here = 0;
    cd.fill = 0;
    for (i = 0; i < 2; i++)
        line_clear(&ln[i]);
    cd.brk = 0;
    cd.answered = 1;
    i = (sc == SC_CAMP || sc == SC_NIGHT) ? 1 : 0;
    if (i != mode_i) {                           /* the other maqam: what rings of the old one is let go */
        int v;
        for (v = 0; v < NOUD; v++)
            if (!oud[v].key)
                oud_damp(&oud[v]);
        ney_off(0.15f);
        DBG_EVENT(EV_NONE, "the maqam changes");
    }
    mode_i = i;
    W.mode = (uint8_t)mode_i;
    ln[L_OUD].oct = 0;
    ln[L_NEY].oct = 0;
    if (metered(sc)) {
        cd.tempo_t = base_tempo(sc);
        if (cd.iqa == IQ_NONE)                   /* from free time: start at the new tempo */
            cd.tempo = cd.tempo_t;
        cd.step = 0;
        cd.step_acc = 0.0f;
        cd.wait_bars = sc == SC_STORM ? 1000000 : (sc == SC_OASIS || sc == SC_CAMP) ? 2 : 1;
        set_iqa(sc == SC_STORM ? IQ_HEART : sc == SC_OASIS ? rt(style_i)->iq_oasis :
                sc == SC_CAMP ? rt(style_i)->iq_camp : sc == SC_HEAT ? IQ_WAHDA : rt(style_i)->iq_walk);
        ln[L_OUD].metered = ln[L_NEY].metered = 1;
    } else {
        set_iqa(IQ_NONE);
        ln[L_OUD].metered = ln[L_NEY].metered = 0;
        ln[L_NEY].sp16 = 0.19f + 0.05f * (1.0f - pf(P_PACE));
        ln[L_OUD].sp16 = 0.13f + 0.04f * (1.0f - pf(P_PACE));
        cd.rest = (int32_t)((sc == SC_DAWN ? 1.5f : 3.0f) * EN_SR);
        cd.sayr = 0;
    }
    en_section = metered(sc) ? SEC_WALK : SEC_TAQSIM;
    DBG_EVENT(EV_NONE, sc == SC_WALK ? "scene: walking" : sc == SC_HEAT ? "scene: the heat" : sc == SC_OASIS ?
              "scene: the oasis band" : sc == SC_CAMP ? "scene: camp" : sc == SC_NIGHT ? "scene: the ney alone" :
              sc == SC_DAWN ? "scene: the oud alone" : "scene: the storm");
}

/* a bar begins (metered scenes) */
static void bar_start(void)
{
    line_t *o = &ln[L_OUD], *n = &ln[L_NEY];
    cd.bar++;
    cd.tempo += (cd.tempo_t - cd.tempo) * 0.3f;  /* the pace changes a little each bar */
    cd.tempo_t = base_tempo(cd.scene) * (cd.scene == SC_WALK ? 0.9f + 0.1f * fm_clampf(cd.pace, 0.0f, 1.0f) : 1.0f);
    en_tempo = (int16_t)(cd.tempo + 0.5f);
    cd.fill = 0;
    if (cd.wait_bars > 0) {
        cd.wait_bars--;
        return;
    }
    if (line_busy(o) || line_busy(n)) {
        /* a tune's last bar: the drums fill */
        if ((cd.scene == SC_OASIS || cd.scene == SC_CAMP) && o->pos < o->n) {
            int left = 0, i;
            for (i = o->pos; i < o->n; i++)
                left += o->l[i];
            if (left <= 16 && left > 0 && cd.scene == SC_OASIS)
                cd.fill = 1;
        }
        return;
    }
    if (scene_of(en_stage) != cd.scene)          /* the stage has moved on: no new plans here */
        return;
    switch (cd.scene) {
    case SC_WALK: plan_walk(0); break;
    case SC_HEAT: plan_walk(1); break;
    case SC_OASIS: case SC_CAMP:
        if (cd.brk) {                            /* between tunes: a bar of drums alone (two at the oasis) */
            cd.brk = 0;
            cd.wait_bars = cd.scene == SC_OASIS ? 1 : 0;
            return;
        }
        plan_tune(cd.scene == SC_CAMP);
        cd.brk = 1;
        break;
    default: break;
    }
    en_section = cd.scene == SC_OASIS || cd.scene == SC_CAMP ? SEC_A : SEC_WALK;
}

static void conductor(int32_t k)
{
    int st = en_stage, want = scene_of(st), i;
    line_t *o = &ln[L_OUD], *n = &ln[L_NEY];
    cd.pace += (LOOK[st].pace * (0.8f + 0.4f * pf(P_PACE)) - cd.pace) * fm_minf((float)k / (EN_SR * 6.0f), 1.0f);
    en_pace = cd.pace;
    if (want != cd.scene) {                      /* catch up: stop at the next phrase's start, then the new scene */
        int busy = line_busy(o) || line_busy(n);
        o->cut = n->cut = 1;
        if (want == SC_STORM || cd.scene == SC_NONE) {
            line_clear(o);
            line_clear(n);
            ney_off(0.8f);
            busy = 0;
        }
        if (!busy && (!metered(cd.scene) || cd.step == 0))
            scene_start(want);
    }
    if (metered(cd.scene)) {
        cd.step_s = EN_SR * 60.0f / (fm_maxf(cd.tempo, 30.0f) * 4.0f);
        cd.step_acc += (float)k;
        while (cd.step_acc >= cd.step_s) {
            cd.step_acc -= cd.step_s;
            if (cd.step == 0)
                bar_start();
            en_beat16 = (uint8_t)cd.step;
            drums_step(cd.step);
            for (i = 0; i < 2; i++)
                line_tick(&ln[i]);
            cd.step = (cd.step + 1) & 15;
            if (want != cd.scene && !line_busy(o) && !line_busy(n) && cd.step == 0)
                scene_start(want);
        }
        en_walk = wrap1(en_walk + (float)k / cd.step_s / 16.0f * cd.pace);   /* a stride a bar */
    } else if (cd.scene == SC_NIGHT || cd.scene == SC_DAWN) {
        line_t *L = cd.scene == SC_NIGHT ? n : o;
        if (!line_busy(o) && !line_busy(n) && want == cd.scene) {
            if (!cd.answered) {                  /* now and then the oud answers the ney, softly, homeward */
                cd.answered = 1;
                if (cd.scene == SC_NIGHT && frand() < 0.3f) {
                    line_rest(o, 6);
                    line_phrase(o, &BOOK[pick_phrase(PK_CAD, -1)], 0, 0, 0, 0.0f);
                    return;
                }
            }
            if (cd.rest > 0)
                cd.rest -= k;
            else {                               /* the next taqsim */
                plan_taqsim(L, cd.scene == SC_NIGHT ? 4 + irand(3) : 3 + irand(2));
                cd.answered = 0;
                cd.rest = (int32_t)((cd.scene == SC_NIGHT ? 8.0f + 14.0f * frand() : 3.0f + 5.0f * frand()) * EN_SR);
                en_section = SEC_TAQSIM;
            }
        }
        for (i = 0; i < 2; i++)
            line_free(&ln[i], k);
        en_walk = wrap1(en_walk + (float)k / EN_SR * 0.3f * cd.pace);
    }
    en_oud_on = (uint8_t)line_busy(o);
    en_ney_on = (uint8_t)line_busy(n);
}

/* -------------------------------------------------------------- keys --- */
static oud_t *key_v[128];
static void key(int note, int vel)
{
    int d, best = 0, bd = 1 << 30, c;
    note &= 127;
    if (!vel) {
        if (key_v[note]) {
            if (key_v[note]->key)
                key_v[note]->key = 0;
            oud_damp(key_v[note]);
            key_v[note] = 0;
        }
        return;
    }
    if (par[P_TOUCH] == 0)
        return;
    for (d = -21; d <= 28; d++) {                /* the nearest note of the maqam */
        int x = deg_cents(d) - note * 100;
        x = x < 0 ? -x : x;
        if (x < bd) {
            bd = x;
            best = d;
        }
    }
    c = deg_cents(best);
    while (c < 4000)
        c += 1200;
    key_v[note] = pluck(c, (0.35f + 0.6f * pf(P_TOUCH)) * (0.55f + 0.45f * (float)vel / 127.0f), 0, 1, R_KEY);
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
    for (i = 0; i < NOUD; i++)
        oud[i].on = 0;
    for (i = 0; i < NDRUM; i++)
        dr[i].on = 0;
    for (i = 0; i < NBELL; i++)
        bell[i].on = 0;
    ney.on = 0;
    ney.amp = ney.at = 0.0f;
    for (i = 0; i < NPEND; i++)
        pend[i].used = 0;
    for (i = 0; i < 128; i++)
        key_v[i] = 0;
    for (i = 0; i < 2; i++) {
        line_clear(&ln[i]);
        ln[i].v = 0;
    }
}

static void world_take(void)                     /* after a new world: its derived state */
{
    en_stage = (uint8_t)en_stage_of(&W);
    mode_i = W.mode & 1;
    cd.scene = SC_NONE;
    cd.iqa = IQ_NONE;
    cd.pace = LOOK[en_stage].pace;
    cd.tempo = cd.tempo_t = base_tempo(SC_WALK);
    lk = LOOK[en_stage];
    drone_tune();
    world_publish();
}

static void play_on(int on)
{
    if (on && !en_playing) {
        en_playing = 1;
        cd.scene = SC_NONE;
    } else if (!on && en_playing) {              /* halted: the players stop; what rings, rings on */
        en_playing = 0;
        line_clear(&ln[L_OUD]);
        line_clear(&ln[L_NEY]);
        ney_off(0.5f);
        set_iqa(IQ_NONE);
        cd.scene = SC_NONE;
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
    en_stage = (uint8_t)en_stage_of(&W);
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
            ln[L_OUD].cut = ln[L_NEY].cut = 1;
            if (!metered(cd.scene))
                cd.rest = 0;
            break;
        case C_HOUR:
            if (b >= 0 && b < 1440) {
                W.clock = (uint16_t)b;
                if (W.storm_on && en_stage_of(&W) != ST_STORM)
                    W.storm_on = 0;
                en_stage = (uint8_t)en_stage_of(&W);
                world_publish();
            }
            break;
        case C_FF: ff(b); break;
        case C_EVENT:
            if (a == EV_STORM && !W.storm_on)
                storm_start();
            else if (a == EV_OASIS && !W.oasis_left) {
                W.leg = 0;
                W.oasis_left = 160;
                W.oases++;
                DBG_EVENT(EV_OASIS, "an oasis");
            }
            en_stage = (uint8_t)en_stage_of(&W);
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
    for (i = 0; i < NOUD * 2 * KSN; i++)
        ks_buf[i] = 0.0f;
    for (i = 0; i < NOUD; i++) {
        oud[i].b[0] = &ks_buf[(2 * i) * KSN];
        oud[i].b[1] = &ks_buf[(2 * i + 1) * KSN];
        oud[i].w = 0;
    }
    ln[L_OUD].inst = L_OUD;
    ln[L_NEY].inst = L_NEY;
    rv_t60 = -1.0f;
    quiet();
    style_i = 0;
    en_style_i = 0;
    en_playing = 0;
    en_notes_played = 0;
    sec_left = (int32_t)EN_SR;
    sec_n = 0;
    svf_set(&nb_c[NB_THUMP], 260.0f, 0.8f);
    svf_set(&nb_c[NB_BUZZ], 3100.0f, 1.3f);
    svf_set(&nb_c[NB_JING], 7400.0f, 1.4f);
    svf_set(&nb_c[NB_N], 5200.0f, 2.0f);
    en_world_fresh(0, &W);
    world_take();
}

static float hp_l, hp_r, lev, vu_acc_l, vu_acc_r;
static svf_t body_s[2];
static svfc_t body_c, nasal_c;
static uint32_t vu_n;

static void render_oud(uint32_t n)
{
    int i, voices = 0;
    uint32_t j;
    float gk = 1.0f - fm_expf(-(float)BLK / (0.02f * EN_SR)), tone = pf(P_TONE), lvl = 0.0f;
    float g = g_oud * oud_line_gain * 0.59f;
    for (j = 0; j < n; j++)
        oudb[j] = oudr_[j] = 0.0f;
    for (i = 0; i < NOUD; i++) {
        oud_t *v = &oud[i];
        float *b0 = v->b[0], *b1 = v->b[1], d0, d1, s = v->s, z0 = v->z[0], z1 = v->z[1], gg, sum = 0.0f;
        float la = v->a, l0 = v->lp[0], l1 = v->lp[1];
        float gv = v->key ? 0.59f : g, gl, gr;
        int w = v->w, k;
        if (!v->on)
            continue;
        voices++;
        for (k = 0; k < 2; k++)                  /* a slide: the string's length glides */
            v->d[k] += (v->dt[k] - v->d[k]) * gk;
        d0 = v->d[0], d1 = v->d[1];
        gg = v->damp ? v->gd : v->g;
        gl = v->gl * gv, gr = v->gr * gv;
        {
            int32_t i0 = (int32_t)d0, i1 = (int32_t)d1;
            float f0 = d0 - (float)i0, f1 = d1 - (float)i1;
            for (j = 0; j < n; j++) {
                int a0 = (w - i0) & KSM, a1 = (w - i1) & KSM;
                float r0 = b0[a0] + (b0[(a0 - 1) & KSM] - b0[a0]) * f0;
                float r1 = b1[a1] + (b1[(a1 - 1) & KSM] - b1[a1]) * f1;
                float y0 = (1.0f - s) * r0 + s * z0, y1 = (1.0f - s) * r1 + s * z1, x;
                l0 += (y0 - l0) * la;
                l1 += (y1 - l1) * la;
                y0 = l0 * gg;
                y1 = l1 * gg;
                z0 = r0;
                z1 = r1;
                b0[w] = y0;
                b1[w] = y1;
                w = (w + 1) & KSM;
                x = r0 + r1;
                sum += x * x;
                oudb[j] += x * gl;
                oudr_[j] += x * gr;
            }
        }
        v->w = w;
        v->z[0] = z0, v->z[1] = z1;
        v->lp[0] = l0, v->lp[1] = l1;
        sum = fm_sqrtf(sum / (float)n);
        if (sum > lvl)
            lvl = sum;
        if (sum < 2e-5f && (v->damp || v->age + NOUD * 3 < oud_age)) {
            v->on = 0;
            continue;
        }
        if (sum < 6e-6f)
            v->on = 0;
    }
    /* the body: a resonance in the bowl, a little nasal bite */
    for (j = 0; j < n; j++) {
        float m = (oudb[j] + oudr_[j]) * 0.5f, lp, b1 = svf_bp(&body_s[0], &body_c, m, &lp), b2 = svf_bp(&body_s[1], &nasal_c, m, 0);
        float add = b1 * 0.55f + b2 * (0.1f + 0.15f * tone);
        oudb[j] += add;
        oudr_[j] += add;
        bufl[j] += oudb[j];
        bufr[j] += oudr_[j];
        rvin[j] += (oudb[j] + oudr_[j]) * (0.16f + 0.22f * pf(P_SPACE));
    }
    en_oud = fm_minf(lvl * 6.0f, 1.0f) * fm_minf(g * 2.0f, 1.0f);
    en_voices = (uint8_t)voices;
}

static void render_ney(uint32_t n)
{
    uint32_t j;
    float g = g_ney, a0, a1, da, f0, f1, vib, inc0, inc1, dinc, ph, tone = pf(P_TONE), br, h2, h3;
    svfc_t bc;
    if (!ney.on)
        return;
    a0 = ney.amp;
    if (ney.at > ney.amp)
        ney.amp += (ney.at - ney.amp) * ney.ka;
    else
        ney.amp += (ney.at - ney.amp) * (ney.kr > 0.0f ? ney.kr : 0.05f);
    a1 = ney.amp;
    if (ney.at <= 0.0f && ney.amp < 1e-4f) {
        ney.on = 0;
        ney.amp = 0.0f;
        en_ney = 0.0f;
        return;
    }
    ney.held += (float)n / EN_SR;
    f0 = ney.f;
    ney.f += (ney.ft - ney.f) * ney.gk;
    f1 = ney.f;
    /* vibrato: comes in after half a second, 5 Hz, wavering a little */
    ney.vdep += ((ney.held > 0.45f ? 1.0f : 0.0f) - ney.vdep) * fm_minf((float)n / (0.8f * EN_SR), 1.0f);
    ney.vph = wrap1(ney.vph + (float)n * (4.8f + 0.6f * sn(wrap1(ney.vph * 0.13f + 0.5f))) / EN_SR);
    vib = 1.0f + ney.vdep * 0.0105f * sn(ney.vph);
    /* a held note swells a little, then eases */
    {
        float sw = ney.held < 1.2f ? 1.0f + 0.12f * ney.held : 1.14f - 0.03f * fm_minf(ney.held - 1.2f, 3.0f);
        a1 *= sw;
        a0 *= sw;
    }
    inc0 = f0 * vib / EN_SR;
    inc1 = f1 * vib / EN_SR;
    dinc = (inc1 - inc0) / (float)n;
    da = (a1 - a0) / (float)n;
    svf_set(&bc, f1, 9.0f);
    ph = ney.ph;
    br = 0.16f + 0.14f * (1.0f - tone);          /* breath */
    h2 = 0.14f + 0.12f * tone;
    h3 = 0.05f + 0.06f * tone;
    for (j = 0; j < n; j++) {
        float x, z, ph2, ph3, bp, air;
        ph = wrap1(ph + inc0);
        ph2 = ph + ph;
        ph2 = ph2 >= 1.0f ? ph2 - 1.0f : ph2;
        ph3 = ph2 + ph;
        ph3 = ph3 >= 1.0f ? ph3 - 1.0f : ph3;
        z = noise(&nrng3);
        bp = svf_bp(&ney.bp, &bc, z, 0);
        ney.air_lp += (z - ney.air_lp) * 0.35f;
        air = z - ney.air_lp;
        x = (sn(ph) + h2 * sn(ph2) + h3 * sn(ph3)) * a0 + bp * br * 1.6f * a0 + air * a0 * 0.05f + z * ney.chiff * 0.12f * a0;
        ney.chiff *= 0.9985f;
        x *= 0.068f * g;
        bufl[j] += x * ney.pan_l;
        bufr[j] += x * ney.pan_r;
        rvin[j] += x * (0.5f + 0.6f * pf(P_SPACE)) * (cd.scene == SC_NIGHT ? 1.5f : 1.0f);
        a0 += da;
        inc0 += dinc;
    }
    ney.ph = ph;
    en_ney = fm_minf(ney.amp * 1.4f, 1.0f) * fm_minf(g * 2.0f, 1.0f);
}

static void render_drums(uint32_t n)
{
    int i, k, b;
    uint32_t j;
    float g = g_drum * 0.355f, e0[NB_N], e1[NB_N], live = 0.0f;
    static const float PL[NB_N] = {0.8f, 0.55f, 0.75f, 1.05f}, PR[NB_N] = {0.8f, 1.05f, 0.85f, 0.55f};
    for (b = 0; b < NB_N; b++)
        e0[b] = e1[b] = 0.0f;
    for (i = 0; i < NDRUM; i++) {
        drum_t *v = &dr[i];
        float gl, gr;
        if (!v->on)
            continue;
        gl = v->gl * g, gr = v->gr * g;
        for (k = 0; k < v->nm; k++) {
            float y1 = v->y1[k], y2 = v->y2[k], c = v->c[k], r2 = v->r2[k];
            for (j = 0; j < n; j++) {
                float y = c * y1 - r2 * y2;
                y2 = y1;
                y1 = y;
                bufl[j] += y * gl;
                bufr[j] += y * gr;
            }
            v->y1[k] = y1, v->y2[k] = y2;
        }
        for (b = 0; b < NB_N; b++)
            if (v->nz[b] > 1e-6f) {
                e0[b] += v->nz[b];
                v->nz[b] *= v->nzb[b];
                e1[b] += v->nz[b];
            }
        v->lvl *= v->rb;
        if (v->lvl < 2e-3f) {
            v->on = 0;
            v->nm = 0;
        }
        live += v->lvl;
    }
    for (b = 0; b < NB_N; b++) {
        float a = e0[b] * g, da = (e1[b] - e0[b]) * g / (float)n, pl = PL[b], pr = PR[b];
        if (a < 1e-6f && e1[b] < 1e-6f)
            continue;
        for (j = 0; j < n; j++) {
            float z = noise(&nrng2), y;
            if (b == NB_BUZZ)                    /* the snare: a rattle, not a hiss */
                z *= z > 0.25f || z < -0.25f ? 1.0f : 0.25f;
            y = svf_bp(&nb_s[b], &nb_c[b], z, 0);
            if (b == NB_JING)                    /* the jingles: two bands of brass */
                y += 0.7f * svf_bp(&nb_s[NB_N], &nb_c[NB_N], z, 0);
            y *= a;
            bufl[j] += y * pl;
            bufr[j] += y * pr;
            rvin[j] += y * 0.15f;
            a += da;
        }
    }
    en_drum = en_drum * 0.9f;
    (void)live;
}
static void render_drone(uint32_t n)
{
    uint32_t j;
    int k;
    float g = g_drone * drone_gain, cut, a0, a1, a2;
    svfc_t c;
    static const float LV[3] = {0.5f, 0.3f, 0.2f};
    if (g < 1e-5f && drn.lvl[0] < 1e-5f)
        return;
    drn.lfo = wrap1(drn.lfo + (float)n * 0.071f / EN_SR);
    for (k = 0; k < 3; k++) {
        float t = g * LV[k] * (k == 1 ? fm_clampf(lk.bright * 1.6f, 0.15f, 1.0f) : 1.0f);
        drn.lvl[k] += (t - drn.lvl[k]) * fm_minf((float)n / ((t > 0.0f ? 2.5f : 0.7f) * EN_SR), 1.0f);   /* (off: sooner) */
    }
    a0 = drn.lvl[0], a1 = drn.lvl[1] * 0.5f, a2 = drn.lvl[2] * 0.5f;
    cut = (220.0f + 900.0f * lk.bright * (0.5f + 0.7f * pf(P_TONE))) * (1.0f + 0.25f * sn(drn.lfo));
    svf_set(&c, cut, 0.9f);
    for (j = 0; j < n; j++) {
        float s[4], lp, x, sl, sr;
        for (k = 0; k < 4; k++) {               /* the tonic twice (a hair apart, one each side), the fifth, the octave */
            float t = drn.ph[k] + drn.inc[k];
            t -= (float)(int)t;
            drn.ph[k] = t;
            s[k] = (2.0f * t - 1.0f) - blep(t, drn.inc[k]);
        }
        x = s[2] * a1 + s[3] * a2;
        sl = s[0] * a0 + x;
        sr = s[1] * a0 + x;
        svf_bp(&drn.f[0], &c, sl, &lp);
        x = lp;
        svf_bp(&drn.f[1], &c, sr, &lp);
        bufl[j] += (x * 0.8f + lp * 0.2f) * 0.086f;
        bufr[j] += (lp * 0.8f + x * 0.2f) * 0.086f;
        rvin[j] += (x + lp) * 0.04f;
    }
    en_dronev = fm_minf((drn.lvl[0] + drn.lvl[1]) * 2.0f, 1.0f);
}

static void render_desert(uint32_t n)
{
    uint32_t j;
    int i, m;
    float g = g_desert * 0.56f * amb_on, storm = en_storm, wl, f0, f1;
    svfc_t c0, c1;
    if (g < 1e-5f)
        return;
    wind_ph = wrap1(wind_ph + (float)n * 0.031f / EN_SR);
    wind_g += ((0.75f + 0.25f * sn(wind_ph) + 0.35f * (frand() - 0.5f)) - wind_g) * 0.02f;
    wl = g * (lk.wind * 0.06f * wind_g + storm * 0.11f);
    f0 = 380.0f + 260.0f * wind_g + 900.0f * storm;
    f1 = 900.0f + 500.0f * sn(wrap1(wind_ph * 2.3f)) * 0.5f + 1800.0f * storm;
    svf_set(&c0, f0, 1.4f);
    svf_set(&c1, f1, 1.2f + storm);
    for (j = 0; j < n; j++) {
        float a = noise(&nrng), b = noise(&nrng2), l = svf_bp(&wind_s[0], &c0, a, 0), r = svf_bp(&wind_s[1], &c1, b, 0);
        float h = (a - b) * amb_hiss;
        bufl[j] += (l * 0.8f + r * 0.4f) * wl + h * g;
        bufr[j] += (r * 0.8f + l * 0.4f) * wl + h * g;
    }
    amb_hiss = storm * 0.012f;
    /* sand underfoot, a step on each beat as they walk */
    if (amb_walk > 0.05f && cd.iqa != IQ_NONE && (en_beat16 & 3) == 0 && step_nz < 1e-4f && frand() < 0.5f) {
        step_nz = 0.035f * amb_walk * (0.6f + 0.4f * frand());
        step_pan = frand() * 1.2f - 0.6f;
    }
    if (step_nz > 1e-6f) {
        float d = tau(0.05f);
        for (j = 0; j < n; j++) {
            float z = noise(&nrng3) * step_nz;
            step_lp += (z - step_lp) * 0.12f;
            bufl[j] += step_lp * g * (1.0f - step_pan);
            bufr[j] += step_lp * g * (1.0f + step_pan);
            step_nz *= d;
        }
    }
    /* the fire at camp: crackles */
    if (amb_fire > 0.05f && frand() < (float)n * 9.0f / EN_SR)
        fire_a = 0.05f * amb_fire * (0.3f + frand());
    if (fire_a > 1e-5f) {
        float d = tau(0.004f);
        for (j = 0; j < n; j++) {
            float z = noise(&nrng3) * fire_a;
            fire_lp += (z - fire_lp) * 0.5f;
            bufl[j] += (z - fire_lp) * g * 0.8f;
            bufr[j] += (z - fire_lp) * g * 0.6f;
            fire_a *= d;
        }
    }
    /* water at an oasis: little rising blips */
    if (amb_water > 0.05f && drip_a < 1e-4f && frand() < (float)n * 2.2f / EN_SR) {
        drip_a = 0.03f * amb_water * (0.4f + 0.6f * frand());
        drip_inc = (900.0f + 1500.0f * frand()) / EN_SR;
    }
    if (drip_a > 1e-6f) {
        float d = tau(0.03f);
        for (j = 0; j < n; j++) {
            drip_ph = wrap1(drip_ph + drip_inc);
            drip_inc *= 1.00012f;
            bufl[j] += sn(drip_ph) * drip_a * g * 0.7f;
            bufr[j] += sn(drip_ph) * drip_a * g;
            drip_a *= d;
        }
    }
    /* camel bells */
    for (i = 0; i < NBELL; i++) {
        bell_t *b = &bell[i];
        if (!b->on)
            continue;
        for (m = 0; m < 3; m++) {
            float y1 = b->y1[m], y2 = b->y2[m], cc = b->c[m], r2 = b->r2[m];
            for (j = 0; j < n; j++) {
                float y = cc * y1 - r2 * y2;
                y2 = y1;
                y1 = y;
                bufl[j] += y * b->gl * g;
                bufr[j] += y * b->gr * g;
                rvin[j] += y * g * 0.3f;
            }
            b->y1[m] = y1, b->y2[m] = y2;
        }
        b->lvl *= b->rb;
        if (b->lvl < 1e-3f)
            b->on = 0;
    }
}

static void render_space(uint32_t n)
{
    uint32_t j;
    float space = pf(P_SPACE), tone = pf(P_TONE), damp = 0.5f - 0.3f * tone + 0.1f * (1.0f - space);
    float wet = (0.22f + 0.5f * space) * (cd.scene == SC_NIGHT ? 1.3f : 1.0f);
    int i;
    float t60 = 0.8f + 3.6f * space;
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
    float hp_a = onepole(28.0f), lv_rel = tau(0.6f), lv_att = 1.0f - tau(0.003f);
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
        out[2 * j] = (int32_t)(fm_tanhf(l) * 7300000.0f);   /* tanh: never past -1.2 dBFS */
        out[2 * j + 1] = (int32_t)(fm_tanhf(r) * 7300000.0f);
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
            int type, c, fl;
            float v;
            pend[i].wait -= k;
            if (pend[i].wait > 0)
                continue;
            type = pend[i].type, c = pend[i].c, v = pend[i].v, fl = pend[i].flag;
            pend[i].used = 0;
            switch (type) {
            case Q_OUD:
                if (fl == 0xFF) {                /* a rest: the course damped */
                    oud_damp(ln[L_OUD].v);
                    ln[L_OUD].v = 0;
                    break;
                }
                {
                    oud_t *prev = ln[L_OUD].v;
                    int from = (fl & F_SLIDE) && prev ? prev->cents : 0;
                    ln[L_OUD].v = pluck(c, v, from, 0, R_OUD);
                    if (prev && prev != ln[L_OUD].v)
                        oud_damp(prev);
                }
                break;
            case Q_TREM: oud_retrem(ln[L_OUD].v, v); break;
            case Q_NEY: ney_note(c, v, fl); break;
            case Q_NEYOFF: ney_off(v); break;
            case Q_DRUM: drum_hit(c, v); break;
            case Q_BELL: bell_ring(v); break;
            }
        }
}

/* the levels slide toward the stage's (over seconds) */
static void look_step(uint32_t k)
{
    const look_t *t = &LOOK[en_stage];
    float a = fm_minf((float)k / (EN_SR * 4.0f), 1.0f), *p = &lk.oud;
    const float *q = &t->oud;
    int i;
    for (i = 0; i < (int)(sizeof(look_t) / sizeof(float)); i++)
        p[i] += (q[i] - p[i]) * a;
    if (!en_playing) {
        lk.walk *= 0.99f;
    }
    oud_line_gain = lk.oud;
    ney_line_gain = lk.ney;
    drum_line_gain = lk.drum;
    riq_gain = lk.riq * 0.8f;
    drone_gain = lk.drone * (en_playing ? 1.0f : 0.0f);
    en_storm += ((en_stage == ST_STORM ? 1.0f : 0.0f) - en_storm) * fm_minf((float)k / (EN_SR * 12.0f), 1.0f);
    amb_walk = lk.walk * (en_playing ? 1.0f : 0.0f);
    amb_on += ((en_playing ? 1.0f : 0.0f) - amb_on) * fm_minf((float)k / (EN_SR * 3.0f), 1.0f);
    amb_fire = lk.fire;
    amb_water = lk.water;
}

#ifdef EN_PROF                                   /* the host's cost per part (tests: caravan_test prof) */
#include <time.h>
double en_prof[8];
static double prof_now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}
#define PROF(i, x)                                                                                                 \
    do {                                                                                                           \
        double t0_ = prof_now();                                                                                   \
        x;                                                                                                         \
        en_prof[i] += prof_now() - t0_;                                                                            \
    } while (0)
#else
#define PROF(i, x) x
#endif

void en_render(int32_t *out, uint32_t n, uint32_t gain_q12)
{
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 2.0f;
    static uint32_t pub;
    drain();
    g_oud = en_mix_gain(par[P_MOUD]);
    g_ney = en_mix_gain(par[P_MNEY]);
    g_drum = en_mix_gain(par[P_MDRUMS]);
    g_drone = en_mix_gain(par[P_MDRONE]);
    g_desert = en_mix_gain(par[P_DESERT]);
    {
        float tone = pf(P_TONE);
        svf_set(&body_c, 230.0f, 1.6f);
        svf_set(&nasal_c, 1500.0f + 900.0f * tone, 2.2f);
        svf_set(&nb_c[NB_SLAP], 1900.0f + 1400.0f * tone, 1.1f);
        ney.pan_l = 0.85f + 0.25f * pf(P_WIDTH);
        ney.pan_r = 0.85f - 0.25f * pf(P_WIDTH);
    }
    while (n) {
        uint32_t k = n > BLK ? BLK : n, j;
        if (en_playing) {
            sec_left -= (int32_t)k;
            while (sec_left <= 0) {
                sec_left += (int32_t)EN_SR;
                world_second();
            }
            conductor((int32_t)k);
        }
        look_step(k);
        pending((int32_t)k);
        clock_ms(k);
        for (j = 0; j < k; j++)
            bufl[j] = bufr[j] = rvin[j] = 0.0f;
        PROF(0, render_oud(k));
        PROF(1, render_ney(k));
        PROF(2, render_drums(k));
        PROF(3, render_drone(k));
        PROF(4, render_desert(k));
        PROF(5, render_space(k));
        PROF(6, render_bus(out, k, gain));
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
