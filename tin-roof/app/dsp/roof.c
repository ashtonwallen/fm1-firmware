/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * TIN ROOF: ashtonwallen, 2026 */
/* The place (roof.h). One compilation unit, -O2. The command queue and the render's shape are AMB-1's (by way of
 * FELT PIANO, CAVE and GLASS HARP). Everything in nature here is noise, grains and a few resonators: no samples. */
#include "roof.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Wind", 0, 100, 50},    {"Pour", 0, 100, 50},   {"Pace", 0, 100, 50},  {"Thunder", 0, 100, 50},
    {"Clapper", 0, 100, 50}, {"Ring", 0, 100, 55},   {"Drone", 0, 100, 45}, {"Room", 0, 100, 50},
    {"Width", 0, 100, 70},   {"Kettle", 0, 100, 40}, {"Touch", 0, 100, 70},
    {"Rain", 0, 100, EN_MIX0}, {"Chimes", 0, 100, EN_MIX0}, {"Storm", 0, 100, EN_MIX0}, {"Cabin", 0, 100, EN_MIX0},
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
/* Pace: a storm's whole round (lull, build, peak, pass), minutes: 100 at 0, 50 at 50, 25 at 100 */
static float cycle_min(int v) { return 50.0f * fm_exp2f((float)(50 - v) * (1.0f / 50.0f)); }
void en_param_text(int i, int v, char *buf)
{
    if (i == P_PACE) {
        put_s(put_u(buf, (uint32_t)(cycle_min(v) + 0.5f)), " min");
    } else if ((i == P_THUNDER || i == P_KETTLE) && v == 0) {
        put_s(buf, "None");
    } else if ((i == P_TOUCH || i == P_DRONE) && v == 0) {
        put_s(buf, "Off");
    } else if (i >= P_MRAIN && i <= P_MCABIN) {  /* the mix: in dB */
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
/* Each preset: a place, a weather, a time of day, and a set of porch chimes. The set: cents above the tonic, an
 * octave's worth, none a semitone from another (tests/host/roof_test.c checks). The rods: degrees of the set, low to
 * high, hung in that order round the ring. The drone's two roots: degrees the whole set fits over (its fifth in the
 * set, or the octave alone). Climate: how wet the lulls are and how hard the storms come. */
enum { M_TUBE, M_BELL, M_GLASS, M_DEEP };
typedef struct {
    const char *name;
    int8_t v[P_NSTYLE];
    uint8_t tonic, n;                            /* degree 0 (MIDI); notes an octave */
    int16_t cents[6];
    uint8_t nrod;
    int8_t rod[EN_NROD];
    uint8_t mat;
    int8_t droot[2];
    uint8_t climate;                             /* % */
    uint8_t fire;                                /* % */
    uint8_t sky;
    const char *scale, *time;
} preset_t;

#define PENT_MAJ {0, 200, 400, 700, 900}
#define PENT_MIN {0, 300, 500, 700, 1000}
static const preset_t PRESETS[EN_NSTYLES] = {
    /*                 Wnd Pou Pac Thu Cla Rin Dro Roo Wid Ket */
    {"Rocking Chair", {50, 55, 50, 50, 50, 55, 45, 50, 70, 40}, 60, 5, PENT_MAJ, 6, {3, 4, 5, 6, 7, 8}, M_TUBE,
     {0, 4}, 55, 60, 0, "major pentatonic", "evening"},
    {"Lightning Rod", {60, 80, 45, 75, 45, 65, 55, 60, 75, 20}, 50, 5, PENT_MIN, 6, {5, 6, 7, 8, 9, 10}, M_TUBE,
     {0, 3}, 80, 50, 1, "minor pentatonic", "midnight"},
    {"Dog Days", {40, 30, 55, 65, 60, 50, 30, 45, 70, 30}, 65, 5, PENT_MAJ, 6, {2, 3, 4, 5, 6, 7}, M_BELL,
     {0, 3}, 20, 0, 2, "major pentatonic", "hot dusk"},
    {"Mason Jar", {35, 35, 60, 25, 40, 40, 30, 40, 65, 75}, 62, 5, PENT_MAJ, 7, {2, 3, 4, 5, 6, 7, 8}, M_TUBE,
     {0, 3}, 70, 40, 3, "major pentatonic", "grey afternoon"},
    {"Bottle Tree", {45, 50, 50, 45, 55, 45, 40, 55, 75, 35}, 64, 5, PENT_MIN, 6, {0, 1, 2, 3, 4, 5}, M_GLASS,
     {0, 2}, 50, 30, 4, "minor pentatonic", "humid evening"},
    {"Tar Paper", {30, 85, 40, 40, 45, 55, 60, 40, 60, 40}, 59, 5, {0, 200, 500, 700, 1000}, 6, {2, 3, 4, 5, 6, 7},
     M_TUBE, {0, 2}, 85, 55, 5, "suspended pentatonic", "small hours"},
    {"Spring House", {30, 25, 55, 20, 40, 60, 25, 55, 70, 50}, 63, 5, {0, 204, 386, 702, 884}, 6, {2, 3, 4, 5, 6, 7},
     M_TUBE, {0, 4}, 45, 25, 6, "just pentatonic", "cool morning"},
    {"Coal Oil", {40, 60, 45, 45, 35, 70, 55, 65, 65, 55}, 58, 5, PENT_MIN, 6, {3, 4, 5, 6, 7, 8}, M_TUBE,
     {0, 3}, 65, 85, 7, "minor pentatonic", "lamplight"},
    {"Storm Cellar", {55, 75, 35, 70, 40, 80, 65, 70, 80, 25}, 43, 4, {0, 386, 702, 969}, 6, {4, 5, 6, 7, 8, 9},
     M_DEEP, {0, 0}, 75, 50, 8, "harmonic series", "green sky"},
    {"Whippoorwill", {35, 40, 60, 30, 50, 60, 35, 60, 70, 30}, 57, 5, PENT_MAJ, 6, {4, 5, 6, 7, 8, 9}, M_TUBE,
     {0, 3}, 35, 35, 9, "major pentatonic", "clearing late"},
    {"Sweet Tea", {55, 60, 70, 55, 60, 50, 40, 45, 70, 45}, 68, 5, PENT_MAJ, 6, {0, 1, 2, 3, 4, 5}, M_BELL,
     {0, 4}, 40, 0, 10, "major pentatonic", "hot afternoon"},
    {"Clothesline", {65, 35, 65, 30, 55, 45, 25, 40, 80, 35}, 64, 6, {0, 200, 400, 600, 800, 1000}, 7,
     {0, 1, 2, 3, 4, 5, 6}, M_GLASS, {0, 2}, 30, 20, 11, "whole tone", "breezy morning"},
    {"June Bug", {45, 45, 55, 40, 50, 55, 40, 50, 70, 35}, 62, 5, {0, 200, 400, 600, 900}, 6, {2, 3, 4, 5, 6, 7},
     M_BELL, {0, 1}, 40, 30, 12, "Lydian pentatonic", "early evening"},
};
static const preset_t *tb(int i) { return &PRESETS[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return tb(i)->name; }
const char *en_style_scale(int i) { return tb(i)->scale; }
const char *en_style_time(int i) { return tb(i)->time; }
int en_style_tonic(int i) { return tb(i)->tonic; }
int en_style_nset(int i) { return tb(i)->n; }
int en_style_sky(int i) { return tb(i)->sky; }
int en_style_nrod(int i) { return tb(i)->nrod; }
void en_style_recipe(int i, int16_t *par)
{
    int k;
    for (k = 0; k < P_NSTYLE; k++)
        par[k] = tb(i)->v[k];
}
static int deg_cents(const preset_t *t, int deg)
{
    int o = 0;
    while (deg < 0) {
        deg += t->n;
        o--;
    }
    return t->tonic * 100 + 1200 * (o + deg / t->n) + t->cents[deg % t->n];
}
int en_rod_cents(int style, int rod)
{
    const preset_t *t = tb(style);
    return deg_cents(t, t->rod[(rod < 0 ? 0 : rod) % t->nrod]);
}
int en_drone_cents(int style, int root)
{
    const preset_t *t = tb(style);
    int c = deg_cents(t, t->droot[root & 1]) - 2400;
    while (c < 3600)
        c += 1200;
    while (c >= 4900)
        c -= 1200;
    return c;
}
int en_cents_pc(int cents) { return ((cents + 50) / 100) % 12; }
static int in_set(const preset_t *t, int rel)    /* cents above the tonic, any octave: in the set? */
{
    int k;
    rel = (rel % 1200 + 1200) % 1200;
    for (k = 0; k < t->n; k++) {
        int d = rel - t->cents[k];
        d = d < 0 ? -d : d;
        if (d < 25 || d > 1175)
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
enum { C_SET, C_STYLE, C_WORLD, C_PLAY, C_GUST, C_FF, C_EVENT, C_NOTE, C_PANIC };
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
void en_gust(void) { post(C_GUST, 0, 0); }
void en_ff(int minutes) { post(C_FF, 0, minutes); }
void en_event(int kind) { post(C_EVENT, kind, 0); }
void en_note(int note, int vel) { post(C_NOTE, note, vel); }
void en_panic(void) { post(C_PANIC, 0, 0); }

/* -------------------------------------------------------------- state --- */
volatile uint8_t en_playing, en_style_i, en_nrod, en_phase, en_voices;
volatile float en_rain, en_wind, en_gutter, en_flash, en_rumble, en_kettle, en_fire, en_drone, en_clap_x, en_clap_y;
volatile float en_vu_l, en_vu_r;
volatile float en_ring[EN_NROD];
volatile uint32_t en_now_ms, en_last_note_ms, en_notes_played, en_gusts;
volatile en_logn_t EN_LOG[EN_NLOG];
volatile uint32_t en_log_w;
#ifdef EN_HOST
void (*en_dbg_note)(uint32_t ms, int cents, float vel, int role, int rod);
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
static uint32_t rng = 0x9E3779B9u, nr1 = 0x2545F491u, nr2 = 0x1B873593u, nr3 = 0x68E31DA4u;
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
#define BLK_DT ((float)BLK / EN_SR)
static float bufl[BLK], bufr[BLK], rvin[BLK];
static float g_rain, g_chime, g_storm, g_cabin;  /* the mix, as gains */

/* ------------------------------------------------------------ the chimes --- */
/* A rod: three or four modes ringing down (two-pole resonators started by the strike), a slow wobble as it swings,
 * the clapper's knock. Tube modes are a free bar's (1 : 2.76 : 5.40 : 8.93); bells and glass their own */
#define NV 8
#define NM 4
typedef struct {
    float y1[NM], y2[NM], c[NM], r2[NM];
    float lvl, rb;
    float wob, wobk, wobd, am;                   /* the swing's wobble: phase, rate, depth; the gain last block */
    float gl, gr;
    uint8_t on, nm, rod;
} cv_t;
static cv_t cv[NV];
static const float MAT_RATIO[4][NM] = {{1.0f, 2.756f, 5.404f, 8.933f}, {1.0f, 2.02f, 3.01f, 4.16f},
                                       {1.0f, 2.32f, 4.25f, 6.63f}, {1.0f, 2.756f, 5.404f, 8.933f}};
static const float MAT_AMP[4][NM] = {{1.0f, 0.42f, 0.22f, 0.09f}, {1.0f, 0.38f, 0.24f, 0.10f},
                                     {1.0f, 0.30f, 0.14f, 0.05f}, {1.0f, 0.50f, 0.26f, 0.10f}};
static const float MAT_DEC[4][NM] = {{1.0f, 0.55f, 0.32f, 0.18f}, {1.0f, 0.55f, 0.38f, 0.2f},
                                     {1.0f, 0.42f, 0.25f, 0.15f}, {1.0f, 0.6f, 0.36f, 0.2f}};
static const float MAT_T60[4] = {1.0f, 0.8f, 0.5f, 1.25f};
static float clk_a, clk_lp, clk_k;               /* the clapper's knock */

static cv_t *cv_get(int rod)
{
    int i;
    cv_t *v = 0;
    float lo = 1e9f;
    for (i = 0; i < NV; i++)                     /* (the same rod struck again: its own voice, rung again) */
        if (cv[i].on && cv[i].rod == rod)
            return &cv[i];
    for (i = 0; i < NV; i++)
        if (!cv[i].on)
            return &cv[i];
    for (i = 0; i < NV; i++)
        if (cv[i].lvl < lo) {
            lo = cv[i].lvl;
            v = &cv[i];
        }
    return v;
}

static float rod_pan[EN_NROD];
static void strike(int rod, float vel, int role)
{
    const preset_t *t = tb(style_i);
    cv_t *v;
    float f, clap = pf(P_CLAPPER), t60, a, bright, p;
    int m, cents, mat = t->mat;
    volatile en_logn_t *l;
    if (rod < 0 || rod >= t->nrod)
        return;
    cents = en_rod_cents(style_i, rod);
    f = ctof((float)cents);
    vel = fm_clampf(vel, 0.03f, 1.0f);
    v = cv_get(rod);
    a = 0.06f * fm_powf(vel, 1.25f) * (cents > 7600 ? fm_exp2f((7600.0f - (float)cents) / 2400.0f) : 1.0f);
    bright = (0.35f + 1.3f * clap) * (0.5f + 0.7f * vel);
    t60 = (2.5f + 13.0f * pf(P_RING)) * MAT_T60[mat] * fm_clampf(fm_sqrtf(700.0f / f), 0.45f, 2.0f);
    for (m = 0; m < NM; m++) {
        float fn = f * MAT_RATIO[mat][m], amp = a * MAT_AMP[mat][m] * (m ? bright : 1.0f), tt = t60 * MAT_DEC[mat][m],
              r, w, s;
        if (fn > 11000.0f)
            break;
        r = fm_expf(-6.9078f / (tt * EN_SR));
        w = FM_TWO_PI * fn / EN_SR;
        s = fm_sinf(w * 0.5f);
        v->c[m] = 2.0f * r * (1.0f - 2.0f * s * s);
        v->r2[m] = r * r;
        if (!v->on || v->rod != rod || m >= v->nm)
            v->y1[m] = v->y2[m] = 0.0f;
        v->y1[m] += amp * fm_sinf(w);            /* (struck again while ringing: the new on the old) */
    }
    v->lvl = (v->on && v->rod == rod ? v->lvl : 0.0f) + a;
    v->nm = (uint8_t)m;
    v->rb = fm_expf(-6.9078f * (float)BLK / (t60 * EN_SR));
    if (!v->on || v->rod != rod) {
        v->wob = frand();
        v->wobk = (1.2f + 2.2f * frand()) * BLK_DT;
        v->am = 1.0f;
    }
    v->wobd = 0.06f + 0.12f * vel;
    p = rod_pan[rod] * (0.15f + 0.85f * pf(P_WIDTH));
    v->gl = 0.85f * (1.0f - 0.7f * p);
    v->gr = 0.85f * (1.0f + 0.7f * p);
    v->rod = (uint8_t)rod;
    v->on = 1;
    clk_a = fm_maxf(clk_a, a * (0.04f + 0.3f * clap) * vel);   /* the knock: wood soft, metal sharp */
    clk_k = onepole(1200.0f + 5000.0f * clap);
    en_ring[rod] = fm_maxf(en_ring[rod], fm_minf(vel * 1.2f, 1.0f));
    en_notes_played++;
    en_last_note_ms = en_now_ms;
    DBG_NOTE(cents, vel, role, rod);
    (void)role;
    l = &EN_LOG[en_log_w % EN_NLOG];
    l->on = en_now_ms ? en_now_ms : 1u;
    l->rod = (uint8_t)rod;
    l->vel = (uint8_t)fm_clampf(vel * 127.0f, 1.0f, 127.0f);
    l->pc = (int8_t)en_cents_pc(cents);
    BARRIER();
    en_log_w = en_log_w + 1u;
}

/* ---- the wind and the clapper. The wind now: the storm's base, a slow sway, gusts (rise, hold, fall). The clapper
 * hangs in the ring of rods: a pendulum the wind pushes (on the sail below it), with turbulence; where it reaches
 * the ring it strikes the rod there, as hard as it was moving, and bounces back. */
static float wind_base, wind_now, sway_ph, wdir, turb_x, turb_y, turb_x2, turb_y2;
static float gust_e, gust_s, gust_rise, gust_fall;
static int32_t gust_hold;                        /* blocks */
static float cl_x, cl_y, cl_vx, cl_vy;
static float rod_ux[EN_NROD], rod_uy[EN_NROD];
static int32_t rod_quiet[EN_NROD];               /* blocks since it was struck */
static int32_t any_quiet;
static float activity;                           /* the storm's activity, 0..1 (lull 0.2 .. peak 1) */
static float dens;                               /* strikes lately */

static float wind_knob(void) { return fm_exp2f((float)(par[P_WIND] - 50) * (1.0f / 70.0f)); }
static void gust_go(float s)
{
    if (gust_e > 0.6f * s && gust_rise == 0.0f && gust_hold > 0)
        return;
    gust_s = fm_maxf(s, gust_e);
    gust_rise = BLK_DT / (1.2f + 2.8f * frand());
    gust_hold = (int32_t)((1.0f + 4.0f * frand()) / BLK_DT);
    gust_fall = BLK_DT / (4.0f + 6.0f * frand());
    {                                            /* the gust's front catches the sail: a shove, downwind */
        float k = fm_minf(wind_knob(), 1.6f) * s * (1.1f + 0.6f * frand());
        cl_vx += k * sn(wdir + 0.25f);
        cl_vy += k * sn(wdir);
    }
    en_gusts++;
    W.gusts++;
    DBG_EVENT(EV_GUST, "gust");
}
static void wind_block(void)
{
    float k = wind_knob(), w, fx, fy, ax, ay, r2;
    int i;
    /* gusts: likelier as the storm works up, and with the Wind knob */
    if (en_playing && frand() < BLK_DT * (0.035f + 0.035f * activity) * fm_minf(k, 2.5f))
        gust_go((0.45f + 0.55f * frand()) * (0.78f + 0.22f * activity));
    if (gust_rise > 0.0f) {
        gust_e += gust_rise;
        if (gust_e >= gust_s) {
            gust_e = gust_s;
            gust_rise = 0.0f;
        }
    } else if (gust_hold > 0) {
        gust_hold--;
    } else if (gust_e > 0.0f) {
        gust_e -= gust_fall * gust_s;
        if (gust_e < 0.0f)
            gust_e = 0.0f;
    }
    sway_ph = wrap1(sway_ph + BLK_DT * 0.031f);
    w = wind_base * (0.8f + 0.2f * sn(sway_ph)) + gust_e * (0.55f + 0.35f * wind_base);
    w *= en_playing ? fm_minf(k, 2.2f) : 0.0f;  /* (resting: the air stills) */
    w = w > 1.0f ? 1.0f + 0.3f * (w - 1.0f) : w;  /* (a gale tops out: the chimes don't thrash) */
    wind_now += (w - wind_now) * 0.01f;
    dens *= 0.99964f;                            /* (strikes lately, over about four seconds) */
    en_wind = wind_now;
    /* turbulence: noise through two smoothers (about a second) */
    turb_x += (noise(&rng) - turb_x) * 0.03f;
    turb_y += (noise(&rng) - turb_y) * 0.03f;
    turb_x2 += (turb_x - turb_x2) * 0.012f;
    turb_y2 += (turb_y - turb_y2) * 0.012f;
    wdir = wrap1(wdir + noise(&rng) * 0.0012f + 1.0f);   /* (the wind veers; the ring turns on its hook) */
    /* the clapper */
    w = fm_powf(fm_maxf(wind_now, 1e-4f), 1.25f) * 27.0f;
    fx = w * (0.3f * sn(wdir + 0.25f) + 10.0f * (1.0f + 0.4f * gust_e) * turb_x2);
    fy = w * (0.3f * sn(wdir) + 10.0f * (1.0f + 0.4f * gust_e) * turb_y2);
    ax = -24.0f * cl_x - 1.0f * cl_vx + fx;
    ay = -24.0f * cl_y - 1.0f * cl_vy + fy;
    cl_vx += ax * BLK_DT;
    cl_vy += ay * BLK_DT;
    cl_x += cl_vx * BLK_DT;
    cl_y += cl_vy * BLK_DT;
    any_quiet++;
    r2 = cl_x * cl_x + cl_y * cl_y;
    if (r2 > 1.0f) {
        float r = fm_sqrtf(r2), nx = cl_x / r, ny = cl_y / r, vr = cl_vx * nx + cl_vy * ny, best = -2.0f;
        int rod = 0, nrod = tb(style_i)->nrod;
        if (vr > 0.0f) {
            for (i = 0; i < nrod; i++) {
                float d = nx * rod_ux[i] + ny * rod_uy[i];
                if (d > best) {
                    best = d;
                    rod = i;
                }
            }
            if (rod_quiet[rod] > (int32_t)(0.12f / BLK_DT) && any_quiet > (int32_t)(0.14f / BLK_DT) && vr > 0.12f) {
                strike(rod, vr * 0.42f / (1.0f + 0.07f * dens), R_CHIME);   /* (busy: each softer) */
                dens += 1.0f;
                rod_quiet[rod] = 0;
                any_quiet = 0;
            }
            cl_vx -= 1.5f * vr * nx;
            cl_vy -= 1.5f * vr * ny;
        }
        cl_x = nx * 0.998f;
        cl_y = ny * 0.998f;
    }
    for (i = 0; i < EN_NROD; i++)
        rod_quiet[i]++;
    en_clap_x = cl_x;
    en_clap_y = cl_y;
}

/* ------------------------------------------------------------ the world --- */
void en_world_fresh(int style, en_world_t *w)
{
    const preset_t *t = tb(style);
    int i;
    for (i = 0; i < (int)sizeof *w; i++)
        ((uint8_t *)w)[i] = 0;
    w->magic = EN_WORLD_MAGIC;
    w->style = (uint8_t)style;
    w->rng = en_hash(0x524F4F46u, (uint32_t)style);
    w->phase = PH_BUILD;                         /* it begins with a storm on its way */
    w->ph_len = (uint16_t)(10 + wrand(w, 6));
    w->ph_left = (uint16_t)(w->ph_len - 3);
    w->peak = (uint16_t)(500 + t->climate * 4 + wrand(w, 150));
    w->rain = (uint16_t)(60 + t->climate * 3);
    w->wind = 250;
    w->gutter = (uint16_t)(w->rain / 2);
    w->kettle_left = (uint16_t)(6 + wrand(w, 10));
    w->droot = 0;
    w->fire = t->fire;
}
int en_world_valid(const en_world_t *w, int style)
{
    return w->magic == EN_WORLD_MAGIC && w->style == style && w->phase <= PH_PASS && w->rain <= 1000 &&
           w->wind <= 1000 && w->gutter <= 1000 && w->peak <= 1000 && w->ph_len >= 1 && w->ph_left <= w->ph_len &&
           w->droot < 2 && w->fire <= 100;
}

static int ff_on;                                /* the world runs silently (en_ff) */
static float rainf, windf, gutf;                 /* the rain, the wind's base, the gutters, finely */
static float rain_wave, rain_wave2;              /* the rain comes in waves */
static int32_t sec_left;                         /* samples to the world's next second */
static int sec_n;
static float fire_l;
/* thunder: a flash far off, then the roll arriving seconds later: a few swells of low rumble */
#define NROLL 6
static struct {
    float t0, a, att, dec;
} roll[NROLL];
static float th_t = -1.0f, th_lvl, th_fc, th_wait = -1.0f, th_close, flash_t = -1.0f;
static float th_mod, th_mod2;
/* the kettle: simmer, then the whistle rising, held, lifted */
static float kt_t = -1.0f, kt_hold, kt_f;

static const char *const PH_NAME[4] = {"lull", "the storm builds", "the storm at its height", "the storm passes"};
static void phase_next(void)
{
    const preset_t *t = tb(style_i);
    float c = cycle_min(par[P_PACE]), f;
    W.phase = (uint8_t)((W.phase + 1) & 3);
    f = W.phase == PH_LULL ? 0.18f + 0.003f * (float)(100 - t->climate) + 0.12f * (float)wrand(&W, 100) * 0.01f :
        W.phase == PH_BUILD ? 0.2f + 0.1f * (float)wrand(&W, 100) * 0.01f :
        W.phase == PH_PEAK ? 0.12f + 0.1f * (float)wrand(&W, 100) * 0.01f :
                             0.24f + 0.12f * (float)wrand(&W, 100) * 0.01f;
    W.ph_len = (uint16_t)fm_maxf(c * f + 0.5f, 2.0f);
    W.ph_left = W.ph_len;
    if (W.phase == PH_BUILD) {                   /* a new storm: how hard it will come */
        W.peak = (uint16_t)(380 + t->climate * 4 + wrand(&W, 260));
        if (W.peak > 1000)
            W.peak = 1000;
        W.storms++;
    }
    if (W.phase == PH_PEAK)
        W.droot = (uint8_t)(W.storms & 1u);      /* the drone's root, this storm */
    DBG_EVENT(EV_STORM, PH_NAME[W.phase]);
}
/* where the storm is, 0..1 through the phase */
static float ph_prog(void) { return fm_clampf(((float)(W.ph_len - W.ph_left) + (float)sec_n / 60.0f) / (float)W.ph_len, 0.0f, 1.0f); }
static float pour(void) { return 0.35f + 1.3f * pf(P_STORM); }
static void targets(float *rt, float *wt, float *act)
{
    const preset_t *t = tb(style_i);
    float p = ph_prog(), lull = 0.04f + 0.0028f * (float)t->climate, pk = fm_minf((float)W.peak * 0.001f * pour(), 1.0f);
    lull = fm_minf(lull, pk * 0.6f);
    switch (W.phase) {
    case PH_LULL:
        *rt = lull;
        *wt = 0.36f;
        *act = 0.15f;
        break;
    case PH_BUILD:
        *rt = lull + (pk - lull) * p * p;
        *wt = 0.2f + 0.55f * p;
        *act = 0.25f + 0.65f * p;
        break;
    case PH_PEAK:
        *rt = pk;
        *wt = 0.75f + 0.1f * pk;
        *act = 1.0f;
        break;
    default:
        *rt = pk + (lull * 0.7f - pk) * fm_sqrtf(p);
        *wt = 0.7f - 0.5f * p;
        *act = 0.85f - 0.7f * p;
        break;
    }
}

static void thunder_go(float close)
{
    int k;
    float t = 0.0f;
    th_close = fm_clampf(close, 0.0f, 1.0f);
    flash_t = 0.0f;
    th_wait = 3.0f + 7.0f * (1.0f - th_close) + 2.0f * frand();   /* (far off: the roll comes seconds after) */
    for (k = 0; k < NROLL; k++) {
        roll[k].t0 = t;
        roll[k].a = (k == 0 ? 0.6f : 0.35f + 0.65f * frand()) * (1.0f - 0.08f * (float)k);
        roll[k].att = 0.3f + 0.9f * frand();
        roll[k].dec = 0.9f + 1.8f * frand();
        t += 0.5f + 1.4f * frand();
    }
    th_lvl = (0.45f + 0.55f * th_close) * fm_minf(pf(P_THUNDER) * 1.6f, 1.2f);
    th_fc = 70.0f + 120.0f * th_close;
    W.thunders++;
    DBG_EVENT(EV_THUNDER, "thunder far off");
}
static void kettle_go(void)
{
    const preset_t *t = tb(style_i);
    int k, best = t->tonic * 100 + 2400;
    kt_t = 0.0f;
    kt_hold = 6.0f + 8.0f * frand();
    for (k = 0; k < t->n * 2; k++) {             /* its whistle: a note of the set near 1.4 kHz */
        int c = deg_cents(t, k) + 1200;
        while (c < 8100)
            c += 1200;
        if (c < 9300 && (best > 9300 || frand() < 0.5f))
            best = c;
    }
    kt_f = ctof((float)best);
    W.kettles++;
    DBG_EVENT(EV_KETTLE, "the kettle");
    DBG_NOTE(best, 0.3f, R_KETTLE, -1);
}

static void world_minute(void)
{
    const preset_t *t = tb(style_i);
    W.minutes++;
    if (W.ph_left)
        W.ph_left--;
    if (!W.ph_left)
        phase_next();
    W.rain = (uint16_t)(rainf * 1000.0f);
    W.wind = (uint16_t)(windf * 1000.0f);
    W.gutter = (uint16_t)(gutf * 1000.0f);
    if (W.kettle_left)
        W.kettle_left--;
    if (!W.kettle_left) {
        float k = pf(P_KETTLE);
        W.kettle_left = (uint16_t)((20.0f + (float)wrand(&W, 30)) * fm_exp2f((0.5f - k) * 3.0f) + 1.0f);
        if (par[P_KETTLE] && !ff_on && kt_t < 0.0f)
            kettle_go();
    }
    {                                            /* the fire burns down slowly, and is fed */
        int f = W.fire - 1 - wrand(&W, 2);
        if (f < (int)t->fire / 2 || wrand(&W, 30) == 0)
            f = t->fire;
        W.fire = (uint8_t)(f < 0 ? 0 : f > 100 ? 100 : f);
    }
}

static void world_second(void)
{
    float rt, wt, act, a;
    targets(&rt, &wt, &act);
    rain_wave += (noise(&W.rng) - rain_wave) * 0.08f;
    rain_wave2 += (rain_wave - rain_wave2) * 0.05f;
    rt = fm_clampf(rt * (1.0f + 1.6f * rain_wave2) + 0.12f * gust_e * rt, 0.0f, 1.0f);
    rainf += (rt - rainf) * (1.0f / 30.0f);
    windf += (wt - windf) * (1.0f / 40.0f);
    activity += (act - activity) * (1.0f / 30.0f);
    gutf += (rainf - gutf) * (rainf > gutf ? 1.0f / 50.0f : 1.0f / 140.0f);
    wind_base = windf;
    en_rain = rainf;
    en_gutter = gutf;
    en_phase = W.phase;
    /* thunder: from late in the build to early in the pass, likelier and nearer at the height */
    a = W.phase == PH_PEAK ? 1.0f : W.phase == PH_BUILD ? ph_prog() * ph_prog() : W.phase == PH_PASS ? 1.0f - ph_prog() : 0.0f;
    a *= fm_minf((float)W.peak * 0.0012f, 1.0f);
    if (par[P_THUNDER] && !ff_on && th_t < 0.0f && th_wait < 0.0f &&
        frand() < a * (0.004f + 0.035f * pf(P_THUNDER) * pf(P_THUNDER)))
        thunder_go(a * (0.5f + 0.5f * frand()));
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
    const preset_t *t = tb(style_i);
    int i;
    rainf = (float)W.rain * 0.001f;
    windf = wind_base = (float)W.wind * 0.001f;
    gutf = (float)W.gutter * 0.001f;
    activity = W.phase == PH_PEAK ? 1.0f : W.phase == PH_LULL ? 0.15f : 0.5f;
    en_rain = rainf;
    en_gutter = gutf;
    en_phase = W.phase;
    en_nrod = t->nrod;
    for (i = 0; i < EN_NROD; i++) {              /* the rods round the ring, low to high */
        float a = (float)i / (float)t->nrod + 0.08f;
        rod_ux[i] = sn(wrap1(a + 0.25f));
        rod_uy[i] = sn(a);
        rod_pan[i] = rod_ux[i];
        rod_quiet[i] = 1000;
        en_ring[i] = 0.0f;
    }
    sec_n = 0;
    world_publish();
}

/* a key: strike the rod nearest its note */
static void key(int note, int vel)
{
    int r, best = -1, bd = 1 << 30, n = tb(style_i)->nrod;
    if (!vel || par[P_TOUCH] == 0)
        return;
    for (r = 0; r < n; r++) {
        int d = en_rod_cents(style_i, r) - (note & 127) * 100;
        d = d < 0 ? -d : d;
        if (d < bd) {
            bd = d;
            best = r;
        }
    }
    strike(best, (0.25f + 0.85f * pf(P_TOUCH)) * (0.45f + 0.55f * (float)vel / 127.0f), R_KEY);
}

/* -------------------------------------------------------------- spaces --- */
/* the porch and the cabin: four delay lines, a Householder mix, damped; three diffusers before */
#define RV0 1913
#define RV1 2389
#define RV2 2917
#define RV3 3517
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
        cv[i].on = 0;
    clk_a = 0.0f;
    kt_t = th_t = flash_t = th_wait = -1.0f;
    gust_e = gust_rise = 0.0f;
    gust_hold = 0;
    cl_x = cl_y = cl_vx = cl_vy = 0.0f;
}

static void play_on(int on)
{
    if (on && !en_playing)
        en_playing = 1;
    else if (!on && en_playing)                  /* resting: the place fades out; what rings, rings on */
        en_playing = 0;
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
        case C_GUST: gust_go(0.85f); break;
        case C_FF: ff(b); break;
        case C_EVENT:
            if (a == EV_GUST)
                gust_go(0.9f);
            else if (a == EV_THUNDER && th_t < 0.0f && th_wait < 0.0f)
                thunder_go(0.7f);
            else if (a == EV_KETTLE && kt_t < 0.0f)
                kettle_go();
            else if (a == EV_STORM) {            /* a storm on its way now */
                W.phase = PH_LULL;
                phase_next();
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
    en_gusts = 0;
    sec_left = (int32_t)EN_SR;
    en_world_fresh(0, &W);
    world_take();
}

/* ---- the rain on the roof. A bed of noise through a slowly moving band carries most of it; on the bed, a great
 * many small drops, each a soft burst of noise (an attack of a ms or two) ringing one of the sheet's resonances,
 * most of them very quiet and a few louder, each at its own place across the roof. Drops come at random times (never
 * a regular train), tens a second in light rain and many hundreds in a downpour, so that they blur into a patter.
 * Heavier rain: more drops, a lower and fuller ring, a brighter bed. Big slow drops off the eave come on their own.
 * The gutters and the downspout: bubbles (a sine that rises as it rings away) and a pour; drips off the eave once
 * the rain eases. */
#define NRES 4
#define NGR 10
static struct {
    float y1[2][NRES], y2[2][NRES], c1[2][NRES], c2[NRES], ig[NRES], drift[NRES];
    float bl[2], bb[2], sw[2], swt[2], dl[2];           /* the bed: band-pass state; its swell */
    float next, eave_next;                       /* the next drop, the next big drop off the eave (s) */
    float lvl_g;                                 /* resting: fades out */
} rr;
static struct {
    float a, up, peak, dec, gl;
    int16_t wait;
    uint8_t k, on;
} drp[NGR];
static float ex[2][NRES][BLK];                    /* each resonance's drops: their envelopes, summed */
static const float RES_F[NRES] = {700.0f, 1240.0f, 2150.0f, 3500.0f};
static const float RES_T[NRES] = {0.048f, 0.036f, 0.026f, 0.018f};   /* ring times (s) */
static void drop(float peak, int k, float att_s, float dec_s, float pan, int wait)
{
    int i, q = 0;
    float lo = 1e9f;
    for (i = 0; i < NGR; i++) {
        if (!drp[i].on) {
            q = i;
            break;
        }
        if (drp[i].peak < lo)
            lo = drp[i].peak, q = i;
    }
    drp[q].a = 0.0f;
    drp[q].peak = peak;
    drp[q].up = peak / (att_s * EN_SR);
    drp[q].dec = tau(dec_s);
    drp[q].gl = pan;                             /* (only the side: -1 left .. 1 right) */
    drp[q].k = (uint8_t)k;
    drp[q].wait = (int16_t)wait;
    drp[q].on = 1;
}
static float exp_wait(float rate) { return -fm_logf(frand() * 0.9999f + 0.0001f) / rate; }

#define NBUB 6
static struct {
    float ph, inc, chirp, a, a0, dec, gl, gr;
    uint8_t on;
} bub[NBUB];
static float pour_lp, pour_bp, pour_lp2;
static void bubble(float f, float a, float dec_s, float pan)
{
    int i, k = 0;
    float lo = 1e9f;
    for (i = 0; i < NBUB; i++) {
        if (!bub[i].on) {
            k = i;
            break;
        }
        if (bub[i].a < lo) {
            lo = bub[i].a;
            k = i;
        }
    }
    bub[k].ph = 0.0f;
    bub[k].inc = f / EN_SR;
    bub[k].chirp = 1.0f + (0.15f + 0.25f * frand()) * f / (EN_SR * 900.0f) * 60.0f / (dec_s * 1000.0f);
    bub[k].a = bub[k].a0 = a;
    bub[k].dec = tau(dec_s);
    bub[k].gl = 1.0f - 0.6f * pan;
    bub[k].gr = 1.0f + 0.6f * pan;
    bub[k].on = 1;
}

static void render_rain(uint32_t n)
{
    uint32_t j;
    int c, k, i;
    float r = rainf, g = g_rain * rr.lvl_g, dt = (float)n / EN_SR, rate, bed, low;
    rr.lvl_g += ((en_playing ? 1.0f : 0.0f) - rr.lvl_g) * fm_minf((float)n / (EN_SR * 4.0f), 1.0f);
    if (g < 1e-5f)
        return;
    /* the sheet's resonances, each side a little apart, drifting; lower as the rain gets heavy */
    for (k = 0; k < NRES; k++) {
        float rad = tau(RES_T[k]), w;
        rr.drift[k] += (noise(&rng) - rr.drift[k]) * 0.002f;
        rr.c2[k] = rad * rad;
        for (c = 0; c < 2; c++) {
            w = FM_TWO_PI * RES_F[k] * (1.0f - 0.22f * r) * (1.0f + (c ? 0.035f : -0.03f) + 0.3f * rr.drift[k]) / EN_SR;
            rr.c1[c][k] = 2.0f * rad * fm_cosf(w);
            if (!c)
                rr.ig[k] = (1.0f - rad) * 2.0f * fm_sinf(w);
        }
    }
    /* the drops: at random (exponential gaps), most very quiet, a few louder */
    rate = 60.0f + 700.0f * fm_powf(r, 1.1f);
    if (en_playing) {
        rr.next -= dt;
        while (rr.next <= 0.0f) {
            float u = frand(), v = frand();
            int at = (int)((rr.next + dt) * EN_SR);
            k = v < 0.18f ? 0 : v < 0.45f ? 1 : v < 0.75f ? 2 : 3;
            drop(0.1f + 0.6f * u * u * u * u, k, 0.0007f + 0.0014f * frand(), 0.0012f + 0.003f * frand(),
                 frand() * 2.0f - 1.0f, at < 0 ? 0 : at);
            rr.next += exp_wait(rate);
        }
        rr.eave_next -= dt;                      /* big slow drops off the eave, at the porch's edges */
        while (rr.eave_next <= 0.0f) {
            int at = (int)((rr.eave_next + dt) * EN_SR);
            if (r > 0.08f)
                drop(0.5f + 0.5f * frand(), frand() < 0.6f ? 0 : 1, 0.002f, 0.012f + 0.012f * frand(),
                     frand() < 0.5f ? -0.75f : 0.75f, at < 0 ? 0 : at);
            rr.eave_next += exp_wait(0.4f + 3.0f * gutf);
        }
    } else
        rr.next = rr.eave_next = 0.05f;
    /* the drops' envelopes (a soft attack, then the ring away), each louder on the side it falls */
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
    /* the bed's swell, each side on its own */
    for (c = 0; c < 2; c++) {
        if (frand() < dt * 0.4f)
            rr.swt[c] = frand();
        rr.sw[c] += (rr.swt[c] - rr.sw[c]) * dt * 0.5f;
    }
    bed = g * (0.4f + 0.6f * r) * fm_powf(r, 0.35f) * 0.06f;
    low = 0.7f * r;
    {                                            /* (both sides, every resonance, in one pass) */
        float dg = g * 1.1f * (0.6f + 0.4f * r), dt2 = dg * 0.14f, da = onepole(2200.0f), kl, kr;
        float lL = rr.bl[0], bL = rr.bb[0], lR = rr.bl[1], bR = rr.bb[1], dL = rr.dl[0], dR = rr.dl[1];
        float baL = bed * (0.65f + 0.7f * rr.sw[0]), baR = bed * (0.65f + 0.7f * rr.sw[1]);
        float a0 = rr.y1[0][0], a1 = rr.y1[0][1], a2 = rr.y1[0][2], a3 = rr.y1[0][3];
        float p0 = rr.y2[0][0], p1 = rr.y2[0][1], p2 = rr.y2[0][2], p3 = rr.y2[0][3];
        float b0 = rr.y1[1][0], b1 = rr.y1[1][1], b2 = rr.y1[1][2], b3 = rr.y1[1][3];
        float q0 = rr.y2[1][0], q1 = rr.y2[1][1], q2 = rr.y2[1][2], q3 = rr.y2[1][3];
        const float ca0 = rr.c1[0][0], ca1 = rr.c1[0][1], ca2 = rr.c1[0][2], ca3 = rr.c1[0][3];
        const float cb0 = rr.c1[1][0], cb1 = rr.c1[1][1], cb2 = rr.c1[1][2], cb3 = rr.c1[1][3];
        const float r0 = rr.c2[0], r1 = rr.c2[1], r2 = rr.c2[2], r3 = rr.c2[3];
        const float g0 = rr.ig[0], g1 = rr.ig[1], g2 = rr.ig[2], g3 = rr.ig[3];
        kl = 2.0f * fm_sinf(FM_PI * (1100.0f + 1500.0f * r) * (0.85f + 0.3f * rr.sw[1]) / EN_SR);
        kr = 2.0f * fm_sinf(FM_PI * (1100.0f + 1500.0f * r) * (0.85f + 0.3f * rr.sw[0]) / EN_SR);
        for (j = 0; j < n; j++) {
            float zl = noise(&nr1), zr = noise(&nr2), x0, x1, x2, x3, y, h, xs_;
            /* the drops: bursts of noise ring the sheet's resonances */
            x0 = ex[0][0][j] * zl, x1 = ex[0][1][j] * zl, x2 = ex[0][2][j] * zl, x3 = ex[0][3][j] * zl;
            y = x0 * g0 + ca0 * a0 - r0 * p0, p0 = a0, a0 = y;
            y = x1 * g1 + ca1 * a1 - r1 * p1, p1 = a1, a1 = y;
            y = x2 * g2 + ca2 * a2 - r2 * p2, p2 = a2, a2 = y;
            y = x3 * g3 + ca3 * a3 - r3 * p3, p3 = a3, a3 = y;
            xs_ = x0 + x1 + x2 + x3;
            dL += (xs_ - dL) * da;               /* (the drops' own tap, softened) */
            lL += kl * bL;                       /* (the bed: Chamberlin state variable) */
            h = zr - lL - 1.3f * bL;
            bL += kl * h;
            y = (a0 + a1 + a2 + a3) * dg + dL * dt2 + (bL + low * lL) * baL;
            bufl[j] += y;
            rvin[j] += y * 0.14f;
            x0 = ex[1][0][j] * zr, x1 = ex[1][1][j] * zr, x2 = ex[1][2][j] * zr, x3 = ex[1][3][j] * zr;
            y = x0 * g0 + cb0 * b0 - r0 * q0, q0 = b0, b0 = y;
            y = x1 * g1 + cb1 * b1 - r1 * q1, q1 = b1, b1 = y;
            y = x2 * g2 + cb2 * b2 - r2 * q2, q2 = b2, b2 = y;
            y = x3 * g3 + cb3 * b3 - r3 * q3, q3 = b3, b3 = y;
            xs_ = x0 + x1 + x2 + x3;
            dR += (xs_ - dR) * da;
            lR += kr * bR;
            h = zl - lR - 1.3f * bR;
            bR += kr * h;
            y = (b0 + b1 + b2 + b3) * dg + dR * dt2 + (bR + low * lR) * baR;
            bufr[j] += y;
            rvin[j] += y * 0.14f;
        }
        rr.y1[0][0] = a0, rr.y1[0][1] = a1, rr.y1[0][2] = a2, rr.y1[0][3] = a3;
        rr.y2[0][0] = p0, rr.y2[0][1] = p1, rr.y2[0][2] = p2, rr.y2[0][3] = p3;
        rr.y1[1][0] = b0, rr.y1[1][1] = b1, rr.y1[1][2] = b2, rr.y1[1][3] = b3;
        rr.y2[1][0] = q0, rr.y2[1][1] = q1, rr.y2[1][2] = q2, rr.y2[1][3] = q3;
        rr.bl[0] = lL, rr.bb[0] = bL, rr.bl[1] = lR, rr.bb[1] = bR, rr.dl[0] = dL, rr.dl[1] = dR;
    }
    /* the gutters trickle, the downspout gurgles and pours, drips fall off the eave after */
    if (en_playing) {
        float gt = gutf, dt = (float)n / EN_SR;
        if (frand() < dt * 22.0f * gt * gt)
            bubble(500.0f + 900.0f * frand(), 0.012f * (0.4f + frand()), 0.006f + 0.01f * frand(), -0.6f + 0.3f * frand());
        if (gt > 0.35f && frand() < dt * 18.0f * (gt - 0.35f))
            bubble(130.0f + 220.0f * frand(), 0.03f * (0.5f + frand()), 0.02f + 0.03f * frand(), -0.85f);
        if (gt > r + 0.05f && frand() < dt * 2.5f * (gt - r) / (gt + 0.1f) * (1.0f + 3.0f * gt))
            bubble(900.0f + 1300.0f * frand(), 0.02f * (0.4f + frand()), 0.02f + 0.02f * frand(), frand() * 1.6f - 0.8f);
    }
    {
        float pl = g * fm_maxf(gutf - 0.35f, 0.0f) * 0.11f, bp = onepole(520.0f), lp2 = onepole(240.0f), bg = g;
        int i;
        for (i = 0; i < NBUB; i++) {
            float ph, inc, ch, a, dc, gl, gr;
            if (!bub[i].on)
                continue;
            ph = bub[i].ph, inc = bub[i].inc, ch = bub[i].chirp, a = bub[i].a * bg, dc = bub[i].dec;
            gl = bub[i].gl, gr = bub[i].gr;
            for (j = 0; j < n; j++) {
                float y;
                ph = wrap1(ph + inc);
                inc *= ch;
                y = sn(ph) * a;
                a *= dc;
                bufl[j] += y * gl;
                bufr[j] += y * gr;
                rvin[j] += y * 0.3f;
            }
            bub[i].ph = ph, bub[i].inc = inc, bub[i].a = a / (bg > 1e-9f ? bg : 1.0f);
            if (bub[i].a < bub[i].a0 * 0.01f || inc > 0.2f)
                bub[i].on = 0;
        }
        if (pl > 1e-6f)                          /* the downspout's pour, at the left corner */
            for (j = 0; j < n; j++) {
                float z = noise(&nr3);
                pour_lp += (z - pour_lp) * bp;
                pour_lp2 += (pour_lp - pour_lp2) * lp2;
                pour_bp = (pour_lp - pour_lp2) * pl;
                bufl[j] += pour_bp * 1.5f;
                bufr[j] += pour_bp * 0.5f;
            }
    }
}

/* ---- the wind round the cabin and in the trees (noise through two swept band-passes, leaves on top), thunder far
 * off (low noise through two smoothers, a few slow swells rolling) */
static float wd_l[2], wd_b[2], lv_hp, lv_lp;
static float th_l1, th_l2, th_r1, th_r2;
static void render_storm(uint32_t n)
{
    uint32_t j;
    float w = wind_now, gs = g_storm * rr.lvl_g;
    if (gs < 1e-5f)
        return;
    if (w > 0.02f) {
        float f1 = 220.0f + 260.0f * w, f2 = 600.0f + 520.0f * w, q1 = 0.42f, q2 = 0.22f;
        float k1 = 2.0f * fm_sinf(FM_PI * f1 / EN_SR), k2 = 2.0f * fm_sinf(FM_PI * f2 / EN_SR);
        float a1 = gs * w * w * 0.07f, a2 = gs * w * w * w * 0.035f, al = gs * gust_e * gust_e * 0.018f;
        float lha = onepole(2500.0f), lla = onepole(6000.0f), p = 0.35f * pf(P_WIDTH);
        float l0 = wd_l[0], b0 = wd_b[0], l1 = wd_l[1], b1 = wd_b[1], hp = lv_hp, lp = lv_lp;
        for (j = 0; j < n; j++) {
            float z = noise(&nr3), h, y1, y2, lf;
            l0 += k1 * b0;                       /* (Chamberlin state variable: band-pass outputs) */
            h = z - l0 - q1 * b0;
            b0 += k1 * h;
            l1 += k2 * b1;
            h = z - l1 - q2 * b1;
            b1 += k2 * h;
            lp += (z - lp) * lla;
            hp += (lp - hp) * lha;
            y1 = b0 * a1;
            y2 = b1 * a2;
            lf = (lp - hp) * al;
            bufl[j] += y1 * (1.0f + p) + y2 * (1.0f - p) + lf;
            bufr[j] += y1 * (1.0f - p) + y2 * (1.0f + p) - lf;
            rvin[j] += (y1 + y2) * 0.12f;
        }
        wd_l[0] = l0, wd_b[0] = b0, wd_l[1] = l1, wd_b[1] = b1, lv_hp = hp, lv_lp = lp;
    }
    if (flash_t >= 0.0f) {                       /* lightning: the sky brightens, flickers, fades */
        float f = flash_t < 0.12f ? 1.0f : flash_t < 0.22f ? 0.4f : flash_t < 0.4f ? 0.85f : fm_expf(-(flash_t - 0.4f) * 3.5f);
        en_flash = f * (0.35f + 0.65f * th_close);
        flash_t += (float)n / EN_SR;
        if (flash_t > 1.5f) {
            flash_t = -1.0f;
            en_flash = 0.0f;
        }
    }
    if (th_wait >= 0.0f) {
        th_wait -= (float)n / EN_SR;
        if (th_wait < 0.0f)
            th_t = 0.0f;
    }
    if (th_t >= 0.0f) {
        float e = 0.0f, e1, a = onepole(th_fc), a2 = onepole(th_fc * 1.3f);
        int k, alive = 0;
        for (k = 0; k < NROLL; k++) {
            float t = th_t - roll[k].t0;
            if (t < 0.0f) {
                alive = 1;
                continue;
            }
            e += roll[k].a * (t < roll[k].att ? t / roll[k].att : fm_expf(-(t - roll[k].att) / roll[k].dec));
            if (t < roll[k].att + 5.0f * roll[k].dec)
                alive = 1;
        }
        th_mod += (noise(&rng) - th_mod) * 0.3f;  /* rolling: a slow wobble in it */
        th_mod2 += (th_mod - th_mod2) * 0.2f;
        e *= 1.0f + 2.5f * th_mod2;
        e = fm_clampf(e, 0.0f, 1.4f);
        en_rumble = e;
        e1 = e * th_lvl * gs * 0.55f;
        for (j = 0; j < n; j++) {
            float zl = noise(&nr1), zr = noise(&nr2), yl, yr;
            th_l1 += (zl - th_l1) * a;
            th_l2 += (th_l1 - th_l2) * a2;
            th_r1 += (zr - th_r1) * a;
            th_r2 += (th_r1 - th_r2) * a2;
            yl = th_l2 * e1;
            yr = th_r2 * e1;
            bufl[j] += yl;
            bufr[j] += yr;
            rvin[j] += (yl + yr) * 0.15f;
        }
        th_t += (float)n / EN_SR;
        if (!alive) {
            th_t = -1.0f;
            en_rumble = 0.0f;
        }
    }
}

/* ---- the cabin, through the open door: the fire (crackles, a soft roar), the kettle (a simmer, then its whistle on
 * a note of the set, lifted off after a while), the room's own quiet */
static float fr_lp, fr_lp2, fr_pop, fr_plp, fr_php, fr_flick, kt_ph, kt_vib, kt_bp, kt_bp2, cab_lp_l;
static void render_cabin(uint32_t n)
{
    uint32_t j;
    float gc = g_cabin * rr.lvl_g, fire = (float)W.fire * 0.01f, dt = (float)n / EN_SR, rate, kw = 0.0f, ks = 0.0f;
    float ra = onepole(180.0f), ra2 = onepole(60.0f), pa = onepole(5500.0f), pha = onepole(900.0f), popd = tau(0.0016f);
    float door = onepole(3800.0f), roar, kinc = 0.0f;
    if (gc < 1e-5f)
        return;
    fr_flick += (noise(&rng) - fr_flick) * 0.05f;
    fire_l = fire * (0.85f + 0.6f * fr_flick);
    en_fire = fm_clampf(fire_l, 0.0f, 1.0f);
    rate = 2.0f + 9.0f * fire * fire;
    if (kt_t >= 0.0f) {                          /* the kettle: 30 s of simmer, the whistle rising 5 s, held, lifted */
        float t = kt_t;
        ks = t < 30.0f ? t / 30.0f : t < 35.0f + kt_hold ? 1.0f : fm_maxf(0.0f, 1.0f - (t - 35.0f - kt_hold) / 1.5f);
        kw = t < 30.0f ? 0.0f : t < 35.0f ? (t - 30.0f) / 5.0f : t < 35.0f + kt_hold ? 1.0f :
                                                                    fm_maxf(0.0f, 1.0f - (t - 35.0f - kt_hold) / 1.5f);
        kt_t += dt;
        if (t > 37.0f + kt_hold) {
            kt_t = -1.0f;
            kw = ks = 0.0f;
        }
        kt_vib = wrap1(kt_vib + dt * 5.3f);
        kinc = kt_f * (0.86f + 0.14f * fm_sqrtf(kw) + 0.002f * sn(kt_vib)) / EN_SR;
    }
    en_kettle = kw;
    roar = gc * fire_l * 0.26f;
    kw *= gc * 0.03f;
    ks *= gc * 0.042f;
    for (j = 0; j < n; j++) {
        float z = noise(&nr3), y, pop;
        if ((xs(&rng) >> 8) < (uint32_t)(rate / EN_SR * 16777216.0f))
            fr_pop = gc * fire * (0.025f + 0.3f * frand() * frand() * frand());
        fr_lp += (z - fr_lp) * ra;
        fr_lp2 += (fr_lp - fr_lp2) * ra2;
        pop = z * fr_pop;
        fr_pop *= popd;
        fr_plp += (pop - fr_plp) * pa;
        fr_php += (fr_plp - fr_php) * pha;
        y = (fr_lp - fr_lp2) * roar + (fr_plp - fr_php) + fr_lp2 * ks * 1.5f;
        if (kinc > 0.0f) {                       /* the whistle, breathy */
            kt_ph = wrap1(kt_ph + kinc);
            kt_bp += (z - kt_bp) * 0.25f;
            kt_bp2 += (kt_bp - kt_bp2) * 0.08f;
            y += kw * (sn(kt_ph) + 0.9f * (kt_bp - kt_bp2));
        }
        cab_lp_l += (y - cab_lp_l) * door;       /* (through the door: no glare) */
        bufl[j] += cab_lp_l * 1.1f;
        bufr[j] += cab_lp_l * 0.7f;
        rvin[j] += cab_lp_l * 0.5f;
    }
}

/* ---- the chimes and the drone */
static float dr_lvl, dr_ph[3], dr_sw[3], dr_inc[3], dr_cents = -1.0f;
static void render_chimes(uint32_t n)
{
    int i, m, k = 0;
    uint32_t j;
    float vb[BLK], g = g_chime;
    for (i = 0; i < NV; i++) {
        cv_t *v = &cv[i];
        float gl, gr, am0, am1, dam;
        if (!v->on)
            continue;
        k++;
        for (j = 0; j < n; j++)
            vb[j] = 0.0f;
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
        v->lvl *= v->rb;
        if (v->nm > 2 && v->lvl < 0.004f)
            v->nm = 2;                           /* the upper modes gone first */
        if (v->nm > 1 && v->lvl < 0.0012f)
            v->nm = 1;
        v->wob = wrap1(v->wob + v->wobk);        /* swinging on its string: a slow wobble */
        am0 = v->am;
        am1 = 1.0f + v->wobd * sn(v->wob);
        v->am = am1;
        dam = (am1 - am0) / (float)n;
        gl = v->gl * g, gr = v->gr * g;
        for (j = 0; j < n; j++) {
            float y = vb[j] * am0;
            am0 += dam;
            bufl[j] += y * gl;
            bufr[j] += y * gr;
            rvin[j] += y * g * 0.55f;
        }
        if (v->lvl < 4e-5f)
            v->on = 0;
    }
    if (clk_a > 1e-6f) {                         /* the clapper's knock */
        float d = tau(0.0015f), c = clk_k, gg = g;
        for (j = 0; j < n; j++) {
            float z = noise(&nr3) * clk_a;
            clk_lp += (z - clk_lp) * c;
            bufl[j] += clk_lp * gg;
            bufr[j] += clk_lp * gg;
            clk_a *= d;
        }
    }
    for (i = 0; i < EN_NROD; i++)                /* the screen's ring: a rod's glow fades over its ring */
        en_ring[i] *= 0.996f;
    for (i = 0; i < NV; i++)
        if (cv[i].on && cv[i].rod < EN_NROD)
            en_ring[cv[i].rod] = fm_maxf(en_ring[cv[i].rod], fm_minf(cv[i].lvl * 18.0f, 1.0f) * 0.5f);
    en_voices = (uint8_t)k;
    /* the drone: only under heavy rain, swelling in and out over twenty seconds; bowed, three slow voices */
    {
        float want = en_playing && par[P_DRONE] ? fm_clampf((rainf - 0.58f) * 4.0f, 0.0f, 1.0f) : 0.0f, a, dt = BLK_DT;
        dr_lvl += (want - dr_lvl) * dt / (want > dr_lvl ? 18.0f : 12.0f);
        en_drone = dr_lvl;
        if (dr_lvl < 1e-4f) {
            dr_cents = -1.0f;
            return;
        }
        if (dr_cents < 0.0f) {                   /* its root this storm: the root, its fifth (or the octave) */
            const preset_t *t = tb(style_i);
            int c = en_drone_cents(style_i, W.droot), up = in_set(t, c - t->tonic * 100 + 700) ? 700 : 1200;
            dr_cents = (float)c;
            dr_inc[0] = ctof((float)c) / EN_SR;
            dr_inc[1] = ctof((float)(c + up)) / EN_SR * 1.0006f;
            dr_inc[2] = ctof((float)(c + 1200)) / EN_SR * 0.9995f;
            DBG_NOTE(c, 0.3f, R_DRONE, W.droot);
        }
        a = dr_lvl * dr_lvl * g * pf(P_DRONE) * 0.028f;
        for (i = 0; i < 3; i++)
            dr_sw[i] = wrap1(dr_sw[i] + dt * (0.07f + 0.03f * (float)i));
        {
            float s0 = a * (0.75f + 0.25f * sn(dr_sw[0])), s1 = a * 0.5f * (0.6f + 0.4f * sn(dr_sw[1])),
                  s2 = a * 0.3f * (0.5f + 0.5f * sn(dr_sw[2]));
            float p0 = dr_ph[0], p1 = dr_ph[1], p2 = dr_ph[2], i0 = dr_inc[0], i1 = dr_inc[1], i2 = dr_inc[2];
            for (j = 0; j < n; j++) {
                float y, q0;
                p0 = wrap1(p0 + i0);
                p1 = wrap1(p1 + i1);
                p2 = wrap1(p2 + i2);
                q0 = p0 + p0;
                y = s0 * (sn(p0) + 0.28f * sn(q0 >= 1.0f ? q0 - 1.0f : q0)) + s1 * sn(p1) + s2 * sn(p2);
                bufl[j] += y;
                bufr[j] += y;
                rvin[j] += y * 0.7f;
            }
            dr_ph[0] = p0, dr_ph[1] = p1, dr_ph[2] = p2;
        }
    }
}

static void render_space(uint32_t n)
{
    uint32_t j;
    float room = pf(P_ROOM), damp = 0.38f + 0.14f * (1.0f - room);
    float wet = 0.3f + 0.5f * room;
    int i;
    float t60 = 0.9f + 3.6f * room;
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
    float hp_a = onepole(28.0f), lv_rel = tau(0.8f), lv_att = 1.0f - tau(0.004f);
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

/* each preset's level over a long run, brought within a few dB of the others (measured by tests/host/roof_test.c) */
static const float TRIM_DB[EN_NSTYLES] = {-0.8f, -4.0f, 3.7f, 2.4f, 2.7f, 0.7f, 4.2f, -2.8f, -4.5f, 3.1f, 1.3f, 1.2f, 1.6f};
void en_render(int32_t *out, uint32_t n, uint32_t gain_q12)
{
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 2.0f * fm_db2lin(TRIM_DB[style_i]);
    static uint32_t pub;
    drain();
    g_rain = en_mix_gain(par[P_MRAIN]);
    g_chime = en_mix_gain(par[P_MCHIME]);
    g_storm = en_mix_gain(par[P_MSTORM]);
    g_cabin = en_mix_gain(par[P_MCABIN]);
    while (n) {
        uint32_t k = n > BLK ? BLK : n, j;
        if (en_playing) {
            sec_left -= (int32_t)k;
            while (sec_left <= 0) {
                sec_left += (int32_t)EN_SR;
                world_second();
            }
        }
        if (en_playing || wind_now > 1e-3f)
            wind_block();
        clock_ms(k);
        for (j = 0; j < k; j++)
            bufl[j] = bufr[j] = rvin[j] = 0.0f;
        render_rain(k);
        render_storm(k);
        render_cabin(k);
        render_chimes(k);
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
