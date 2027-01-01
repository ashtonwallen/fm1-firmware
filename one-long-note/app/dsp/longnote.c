/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * ONE LONG NOTE: ashtonwallen, 2026 */
/* The instrument (longnote.h). One compilation unit, -O2. The command queue and the render's shape are AMB-1's (by way
 * of FELT PIANO, KANKYO and NIGHT FLIGHT). */
#include "longnote.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")
#define NA(a) (int)(sizeof a / sizeof a[0])
#define NH EN_NH

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Pace", 0, 100, 50},     {"Tunes", 0, 100, 50},   {"Tone", 0, 100, 50},   {"Breath", 0, 100, 50},
    {"Beats", 0, 100, 40},    {"Buzz", 0, 100, 40},    {"Fifth", 0, 100, 50},  {"Air", 0, 100, 40},
    {"Width", 0, 100, 60},    {"Length", 0, 4, 2},     {"Pitch", -7, 7, 0},
    {"Ground", MIX_OFF, 6, 0}, {"Overtones", MIX_OFF, 6, 0}, {"Shimmer", MIX_OFF, 6, 0}, {"Room", MIX_OFF, 6, 0},
};
const en_param_t *en_param_info(int i) { return (i >= 0 && i < P_NPARAMS) ? &PARAMS[i] : &PARAMS[0]; }
static const uint8_t LEN_MIN[5] = {6, 10, 15, 20, 30};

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
void en_param_text(int i, int v, char *buf)
{
    if (i == P_LENGTH)
        put_s(put_u(buf, LEN_MIN[v < 0 ? 0 : v > 4 ? 4 : v]), " min");
    else if (i == P_PITCH || (i >= P_GROUND && i <= P_ROOM)) {
        const char *u = i == P_PITCH ? " st" : " dB";
        if (i != P_PITCH && v <= MIX_OFF)
            put_s(buf, "Off");
        else if (v == 0)
            put_s(put_s(buf, "0"), u);
        else
            put_s(put_u(put_s(buf, v > 0 ? "+" : "-"), (uint32_t)(v < 0 ? -v : v)), u);
    } else
        put_u(buf, (uint32_t)(v < 0 ? 0 : v));
}
float en_mix_gain(int v) { return v <= MIX_OFF ? 0.0f : fm_db2lin((float)v); }

static const char *const SCENE_NAME[SC_N] = {"Still", "Lights", "Pairs", "Song", "Wide", "Steps", "Turn"};
const char *en_scene_name(int s) { return SCENE_NAME[(unsigned)s < SC_N ? s : 0]; }

#include "material.h"

/* ------------------------------------------------------------ presets --- */
/* what the ground is made of; what the overtones are played on */
enum { G_BOW, G_STRING, G_VOICE, G_REED, G_PIPE, G_WIRE, G_N };
enum { OV_VOICE, OV_REED, OV_PIPE, OV_GLASS, OV_BOW, OV_TOUCH, OV_N };
/* the user's nine (Pace Tunes Tone Breath, Beats Buzz Fifth Air, Width) and the preset's own: its home (a MIDI note), the
 * ground, the overtones, the colour; the fifth's ratio (0: 3/2, 1: 3, for the bright grounds); the shimmer (1 cells,
 * 2 the sweep, 3 both); the round of grounds; whether it slides or hands over; whether a song for two is a duet or has a
 * held note; the arc; its tunes; the room's length in seconds; the trim in dB */
typedef struct {
    const char *name;
    int8_t v[P_NSTYLE];
    uint8_t home, ground, over, mode, hi5, shim, route, slide, duet;
    const char *arc;
    uint8_t tune[3];
    float t60, trim;
} style_t;
static const style_t STYLES[EN_NSTYLES] = {
    /*                     Pac Tun Ton Brt  Bea Buz Fif Air  Wid */
    {"Raking Light",     {50, 50, 50, 50, 40, 35, 50, 45, 60}, 36, G_BOW, OV_VOICE, MO_PENT, 0, 3, R_A, 1, 0,
     "glhpslgpSwhl", {T_P1, T_P2, T_P4}, 7.0f, 0.0f},
    {"Cotton Thread",    {55, 50, 55, 35, 35, 75, 55, 20, 65}, 38, G_STRING, OV_TOUCH, MO_PENT, 1, 1, R_C, 0, 0,
     "glhcpslcgSwh", {T_P3, T_P1, T_P5}, 4.5f, 0.7f},
    {"Two Throats",      {58, 65, 50, 45, 45, 35, 45, 55, 45}, 33, G_VOICE, OV_VOICE, MO_PENT, 0, 2, R_F, 1, 0,
     "hlsghpsgShgs", {T_P5, T_P2, T_P6}, 2.8f, 1.2f},
    {"Paper Bellows",    {56, 60, 50, 60, 45, 30, 50, 45, 50}, 43, G_REED, OV_REED, MO_TRIAD, 0, 1, R_D, 0, 1,
     "lhpsgSplhSgh", {T_T1, T_T2, T_T3}, 2.4f, 1.0f},
    {"Ear to the Rail",  {32, 30, 35, 75, 25, 45, 60, 35, 80}, 30, G_WIRE, OV_BOW, MO_FIFTHS, 0, 2, R_C, 1, 0,
     "glhpwlgspwgh", {T_F3, T_F2, T_F1}, 12.0f, 0.0f},
    {"Spirit Level",     {36, 20, 45, 35, 20, 10, 40, 30, 70}, 41, G_PIPE, OV_GLASS, MO_TRIAD, 0, 1, R_A, 0, 0,
     "glphgpwlgsph", {T_T1, T_T3, T_T1}, 9.0f, 0.0f},
    {"Long Division",    {66, 45, 60, 40, 35, 30, 45, 20, 75}, 40, G_BOW, OV_TOUCH, MO_PENT, 0, 1, R_B, 1, 0,
     "clcphcslcShc", {T_P5, T_P3, T_P1}, 6.0f, 0.0f},
    {"No Wolves Here",   {48, 65, 50, 50, 50, 20, 50, 40, 60}, 39, G_VOICE, OV_PIPE, MO_TRIAD, 0, 0, R_B, 1, 1,
     "phSgpSwplSgp", {T_T2, T_T3, T_T1}, 5.5f, 0.8f},
    {"Seventh Stranger", {46, 55, 45, 55, 40, 45, 65, 50, 60}, 34, G_BOW, OV_BOW, MO_SEVENTH, 1, 2, R_H, 1, 0,
     "glhpgsplSwgh", {T_S1, T_S2, T_S3}, 6.0f, 0.4f},
    {"Fence Wire",       {50, 45, 65, 70, 50, 55, 45, 65, 85}, 37, G_WIRE, OV_VOICE, MO_HIGH, 0, 3, R_G, 1, 0,
     "wlhgpwslSwgh", {T_H1, T_H2, T_P6}, 8.0f, 0.0f},
    {"Empty Silo",       {34, 50, 40, 60, 35, 20, 55, 55, 75}, 31, G_VOICE, OV_VOICE, MO_FIFTHS, 0, 2, R_F, 0, 0,
     "glhgpsglSwgh", {T_F1, T_F2, T_F3}, 14.0f, 0.8f},
    {"Wasp Paper",       {44, 15, 70, 50, 55, 100, 50, 25, 80}, 35, G_STRING, OV_GLASS, MO_PENT, 1, 2, R_C, 0, 0,
     "gwlgwpclwgwp", {T_P4, T_P1, T_P4}, 5.0f, 0.0f},
    {"Left Foot Down",   {45, 55, 45, 45, 35, 15, 45, 45, 55}, 32, G_PIPE, OV_PIPE, MO_MED, 0, 1, R_D, 0, 0,
     "glhspgSlphSh", {T_M1, T_M2, T_M3}, 5.0f, 0.3f},
};
static const style_t *sty(int i) { return &STYLES[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return sty(i)->name; }
void en_style_recipe(int i, int16_t *par)
{
    int k;
    for (k = 0; k < P_NSTYLE; k++)
        par[k] = sty(i)->v[k];
}
uint32_t en_rand(uint32_t base, uint32_t no)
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
enum { C_SET, C_STYLE, C_PLAY, C_TURN, C_HOLD, C_OCT, C_SEED_HI, C_SEED_LO, C_START, C_KEY, C_NOTE, C_PANIC };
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
void en_set(int p, int v) { post(C_SET, p, v); }
void en_style(int i) { post(C_STYLE, i, 0); }
void en_play(int on) { post(C_PLAY, on, 0); }
void en_turn(void) { post(C_TURN, 0, 0); }
void en_hold(int on) { post(C_HOLD, on, 0); }
void en_octave(int o) { post(C_OCT, o + 1, 0); }
void en_key(int h, int vel) { post(C_KEY, h, vel); }
void en_note(int note, int vel) { post(C_NOTE, note, vel); }
void en_panic(void) { post(C_PANIC, 0, 0); }
void en_start(uint32_t seed, int visit)
{
    post(C_SEED_HI, 0, (int)(seed >> 16));
    post(C_SEED_LO, 0, (int)(seed & 0xFFFFu));
    post(C_START, visit, 0);
}

/* -------------------------------------------------------------- state --- */
volatile uint8_t en_playing, en_hold_on, en_scene, en_voices;
volatile uint32_t en_ground_no, en_seed = 1u, en_left_s, en_now_ms, en_notes_played, en_turns;
volatile float en_f0 = 65.4f, en_fb = 65.4f, en_flow = 65.4f, en_fnext, EN_AMP[NH + 1], EN_AMPK[NH + 1], en_level, en_vu;
#ifdef EN_HOST
void (*en_dbg_note)(char scene, char kind, int h, float t, float len, float vel);
void (*en_dbg_scene)(char scene, float t, const char *what);
void (*en_dbg_turn)(float f_old, float f_new, int h_old, int h_new);
char en_dbg_c;
int en_dbg_ntunes(void) { return NTUNE; }
int en_dbg_tune(int i, int phrase, uint8_t *h, uint8_t *d, int *under)
{
    const phr_t *p = &TUNES[i % NTUNE].p[phrase & 3];
    int k;
    for (k = 0; k < p->n; k++) {
        h[k] = p->h[k];
        d[k] = p->d[k];
    }
    *under = p->under;
    return p->n | TUNES[i % NTUNE].mode << 8;
}
const char *en_dbg_arc(int style) { return sty(style)->arc; }
#define DBG_NOTE(k, h, t, len, v) do { if (en_dbg_note) en_dbg_note(sq.c, (k), (h), sq.el + (t), (len), (v)); } while (0)
#define DBG_SCENE(w) do { en_dbg_c = sq.c; if (en_dbg_scene) en_dbg_scene(sq.c, sq.el, (w)); } while (0)
#else
#define DBG_NOTE(k, h, t, len, v) (void)0
#define DBG_SCENE(w) (void)0
#endif

static int16_t par[P_NPARAMS];
static int style_i, octave;
static uint32_t nrng = 0x2545F491u, trng = 1u, ms_rem;

static inline uint32_t xs(uint32_t *s)          /* Marsaglia's xorshift (13, 17, 5) */
{
    uint32_t x = *s;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *s = x;
    return x;
}
static float trand(void) { return (float)(xs(&trng) >> 8) * (1.0f / 16777216.0f); }
static int tirand(int n) { return n > 0 ? (int)((xs(&trng) >> 8) % (uint32_t)n) : 0; }
static inline float noise(void) { return (float)(int32_t)xs(&nrng) * (1.0f / 2147483648.0f); }
static float pf(int p) { return (float)par[p] * 0.01f; }

#define SN 2048
static float SINT[SN + 1] EN_POOL;
static float WAVE[SN + 1] EN_POOL;               /* the ground's wave: made when a preset comes in */
static inline __attribute__((always_inline)) float tbl(const float *T, float ph)
{
    float x = ph * (float)SN, f;
    int32_t i = (int32_t)x;
    f = x - (float)i;
    i &= SN - 1;
    return T[i] + (T[i + 1] - T[i]) * f;
}
#define sn(ph) tbl(SINT, (ph))
static inline float wrap1(float p) { return p >= 1.0f ? p - 1.0f : p; }
static inline float mtof(float n) { return 440.0f * fm_exp2f((n - 69.0f) * (1.0f / 12.0f)); }
static inline float onepole(float fc) { return 1.0f - fm_expf(-FM_TWO_PI * fc / EN_SR); }
static inline float smooth(float x) { x = fm_clampf(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }
static inline float ease(float v, float t, float k) { return v + (t - v) * (k < 1.0f ? k : 1.0f); }
static inline float svf_f(float fc) { return 2.0f * fm_sinf(FM_PI * fm_minf(fc, 6500.0f) / EN_SR); }
int en_note_of(float hz)
{
    float n = 69.0f + 12.0f * fm_log2f(fm_maxf(hz, 8.0f) * (1.0f / 440.0f));
    return (int)(n + 0.5f);
}
#define BLK 256

/* -------------------------------------------------------------- banks --- */
/* a bank: harmonics of one ground, each a pair of sines a little apart (left and right lean on one each, so a held
 * overtone moves slowly between the ears) */
enum { BK_OVER, BK_SHIM, BK_KEYS, BK_INNER, BK_N };
typedef struct {
    float f;
    float a[NH + 1], t[NH + 1], pl[NH + 1], pan[NH + 1], p1[NH + 1], p2[NH + 1];
} bank_t;
static bank_t bk[BK_N];
static float eq_h[NH + 1];                       /* how loud harmonic h should be to sound level with the others */

static void eq_set(float f)
{
    int h;
    for (h = 1; h <= NH; h++)
        eq_h[h] = fm_clampf(fm_powf(420.0f / (f * (float)h), 0.55f), 0.25f, 1.5f);
}

static int bank_render(bank_t *b, float *ol, float *or_, uint32_t n, float beat, float width, float tr, int pair)
{
    int h, on = 0;
    uint32_t j;
    float k = (float)n * (1.0f / (EN_SR * 0.0075f)), rn = 1.0f / (float)n;
    k = k > 1.0f ? 1.0f : k;
    for (h = 1; h <= NH; h++) {
        float a0 = b->a[h], a1 = a0 + (b->t[h] - a0) * k, inc, d, i1, i2, p1, p2, g1, g2, x, pn, w0, w1, l1, r1, dl1, dr1;
        if (a0 < 3e-4f && a1 < 3e-4f) {            /* (under -85 dBFS: nothing) */
            b->a[h] = a1;
            continue;
        }
        on++;
        inc = (float)h * b->f * tr / EN_SR;
        x = (float)h * 0.618034f;
        d = beat * (0.55f + 0.9f * (x - (float)(int)x)) * (0.5f / EN_SR);
        i1 = inc + d, i2 = inc - d, p1 = b->p1[h], p2 = b->p2[h];
        pn = fm_clampf(b->pan[h], -1.0f, 1.0f) * width;
        g1 = 1.0f - 0.72f * pn, g2 = 1.0f + 0.72f * pn;
        x = 0.28f + 0.22f * (1.0f - width);      /* how much of each sine is in the other ear */
        /* a quiet one is a single sine; its slowly beating twin comes in as it grows */
        w0 = pair ? fm_clampf((a0 - 0.012f) * 36.0f, 0.0f, 1.0f) : 0.0f;
        w1 = pair ? fm_clampf((a1 - 0.012f) * 36.0f, 0.0f, 1.0f) : 0.0f;
        l1 = a0 * g1 * (0.75f - 0.03f * w0), dl1 = (a1 * g1 * (0.75f - 0.03f * w1) - l1) * rn;
        r1 = a0 * g2 * (0.75f + (x - 0.75f) * w0), dr1 = (a1 * g2 * (0.75f + (x - 0.75f) * w1) - r1) * rn;
        if (w0 <= 0.0f && w1 <= 0.0f)
            for (j = 0; j < n; j++) {
                float s1 = sn(p1);
                ol[j] += s1 * l1;
                or_[j] += s1 * r1;
                l1 += dl1;
                r1 += dr1;
                p1 = wrap1(p1 + i1);
            }
        else {
            float l2 = a0 * g1 * x * w0, dl2 = (a1 * g1 * x * w1 - l2) * rn;
            float r2 = a0 * g2 * 0.72f * w0, dr2 = (a1 * g2 * 0.72f * w1 - r2) * rn;
            for (j = 0; j < n; j++) {
                float s1 = sn(p1), s2 = sn(p2);
                ol[j] += s1 * l1 + s2 * l2;
                or_[j] += s1 * r1 + s2 * r2;
                l1 += dl1, l2 += dl2, r1 += dr1, r2 += dr2;
                p1 = wrap1(p1 + i1);
                p2 = wrap1(p2 + i2);
            }
        }
        b->p1[h] = p1, b->p2[h] = p2, b->a[h] = a1;
    }
    return on;
}
/* the turn's hinge: harmonic h of the old ground goes on, the same tone, as harmonic h2 of the new one */
static void bank_flip(bank_t *b, float f, int h, int h2)
{
    static float a[5], p1[5], p2[5];
    int m, i;
    for (m = 1; m <= 4; m++) {
        i = h * m;
        a[m] = i <= NH ? b->a[i] : 0.0f;
        p1[m] = i <= NH ? b->p1[i] : 0.0f;
        p2[m] = i <= NH ? b->p2[i] : 0.0f;
    }
    for (i = 0; i <= NH; i++)
        b->a[i] = b->t[i] = b->pl[i] = 0.0f;
    for (m = 1; m <= 4; m++) {
        i = h2 * m;
        if (i <= NH) {
            b->a[i] = a[m];
            b->p1[i] = p1[m];
            b->p2[i] = p2[m];
        }
    }
    b->f = f;
}

/* ------------------------------------------------------------- lights --- */
/* a light: a place in the series with a narrow window round it, so what slides from 8 to 10 goes through 9 */
#define NLT 9
enum { LT_MEL, LT_MEL2, LT_UNDER, LT_UNDER2, LT_HELD, LT_FREE };
typedef struct {
    float pos, pos_t, gk, turn;                  /* the place, where it goes, how fast (s); where it slips off to */
    float env, up, down, hold;                   /* 0..1; seconds */
    float lv, pan, dip, age, dur;                /* its level, its side; a note's re-start, its age, its length (0: none) */
    uint8_t on, held;
} lt_t;
static lt_t lt[NLT];
typedef struct {
    float w;                                     /* the window's width, harmonics */
    float p[4];                                  /* the note's own partials: 1 2 3 4 */
    float glide, att, rel;                       /* seconds: the slide (0: notes hand over), a note's start, its end */
    float lv, air;
} ov_t;
static const ov_t OV[OV_N] = {
    /* voice */ {0.52f, {1.0f, 0.050f, 0.016f, 0.0f}, 0.085f, 0.30f, 0.90f, 1.0f, 1.0f},
    /* reed  */ {0.30f, {0.80f, 0.34f, 0.20f, 0.11f}, 0.0f, 0.085f, 0.15f, 0.85f, 0.35f},
    /* pipe  */ {0.30f, {1.0f, 0.13f, 0.075f, 0.018f}, 0.0f, 0.075f, 0.20f, 1.0f, 1.0f},
    /* glass */ {0.30f, {1.0f, 0.035f, 0.045f, 0.0f}, 0.0f, 0.42f, 1.30f, 1.0f, 0.30f},
    /* bow   */ {0.36f, {0.88f, 0.26f, 0.15f, 0.08f}, 0.16f, 0.34f, 0.80f, 0.92f, 0.85f},
    /* touch */ {0.30f, {1.0f, 0.24f, 0.12f, 0.05f}, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f},
};

static void light_on(int i, float h, float up, float hold, float down, float v, float pan, float turn)
{
    lt_t *l = &lt[i];
    if (l->env < 0.03f || !l->on) {
        l->env = 0.0f;
        l->pos = h - turn;
    }
    l->pos_t = h;
    l->gk = turn != 0.0f ? up * 0.45f : 0.05f;
    l->turn = turn;
    l->up = fm_maxf(up, 0.03f);
    l->down = fm_maxf(down, 0.05f);
    l->hold = hold;
    l->lv = v;
    l->pan = pan;
    l->dip = 0.0f;
    l->age = 0.0f;
    l->dur = 0.0f;
    l->on = l->held = 1;
}
static void light_off(lt_t *l, float down)
{
    if (l->held) {
        l->held = 0;
        l->down = down;
        if (l->turn != 0.0f) {                   /* slips on a little as it goes */
            l->pos_t += l->turn;
            l->gk = down * 0.6f;
        }
    }
}
static void lights_off(float down, int but)
{
    int i;
    for (i = 0; i < NLT; i++)
        if (i != but)
            light_off(&lt[i], down);
}

/* a touched harmonic: it rings, its upper partials shorter */
static void touch(bank_t *b, int h, float v, float pan, const float *p)
{
    int m;
    for (m = 1; m <= 4; m++) {
        int i = h * m;
        float a;
        if (i > NH)
            break;
        a = v * p[m - 1] * eq_h[i];
        if (b->pl[i] + b->a[i] < 1e-4f)
            b->pan[i] = pan;
        else
            b->pan[i] = ease(b->pan[i], pan, 0.5f);
        b->pl[i] = fm_maxf(b->pl[i], a);
    }
}

/* -------------------------------------------------------------- ground --- */
typedef struct {
    float lp, lpk, buzz, air, bloom, sub, tw, twl, octl, gain;
} gnd_t;
static const gnd_t GND[G_N] = {
    /*           lp   lpk     buzz   air    bloom  sub    twin  lv     oct    gain */
    /* bow    */ {210.0f, 1500.0f, 0.55f, 0.30f, 0.60f, 0.30f, 2.0f, 0.22f, 0.50f, 1.00f},
    /* string */ {260.0f, 1100.0f, 1.05f, 0.00f, 0.30f, 0.34f, 2.0f, 0.60f, 0.62f, 1.00f},
    /* voice  */ {420.0f, 1700.0f, 0.40f, 0.14f, 0.35f, 0.26f, 1.0f, 0.55f, 0.34f, 1.00f},
    /* reed   */ {520.0f, 2300.0f, 0.35f, 0.22f, 0.22f, 0.18f, 2.0f, 0.34f, 0.50f, 1.00f},
    /* pipe   */ {420.0f, 1500.0f, 0.15f, 0.30f, 0.45f, 0.40f, 4.0f, 0.20f, 0.50f, 1.00f},
    /* wire   */ {190.0f, 1100.0f, 0.90f, 0.26f, 1.25f, 0.34f, 1.0f, 0.34f, 0.42f, 1.00f},
};
#define NST 4
typedef struct {
    float f, rat, lv;                            /* its ground, its ratio to it, its level */
    float p1, p2;
    float l1, b1, l2, b2, lz, bz;                /* low-passes left and right; the buzz's resonance */
    float amp, ho, ho_t, sph, str, sw, pan;      /* now; hand-over; the swell's phase; a string's ring; the sweep */
} st_t;
static st_t st[NST];
static const gnd_t *gt;
static int gtype, stroke_i;
static float g_f, g_dip = 1.0f, g_dip_t = 1.0f, g_open = 1.0f, g_open_t = 1.0f, g_tr = 1.0f, sub_ph, stroke_in, vow_ph,
    vow_s[2][4], sing, bloom_t, drift_ph;
static struct {
    float from, to, t, dur;
    int on;
} sl;                                            /* a slide */
static float nz[2][BLK];                         /* the air: noise, left and right, for all the strands */

static void wave_make(int type)                  /* the ground's wave, its partials' phases spread so that it stays smooth */
{
    static const float PIPE[8] = {1.0f, 0.42f, 0.30f, 0.13f, 0.06f, 0.06f, 0.02f, 0.03f};
    int h, i, hn = type == G_PIPE ? 8 : type == G_WIRE ? 16 : type == G_REED ? 26 : type == G_BOW ? 34 : 44;
    float e = 0.0f, g;
    for (i = 0; i <= SN; i++)
        WAVE[i] = 0.0f;
    for (h = 1; h <= hn; h++) {
        float a, fh = (float)h;
        uint32_t ph = (uint32_t)(h * h) * (uint32_t)(SN / 2) / (uint32_t)hn;
        switch (type) {
        case G_BOW: a = fm_powf(fh, -1.05f) * (0.55f + 0.45f * fm_fabsf(fm_sinf(fh * 0.41f))); break;
        case G_STRING: a = fm_powf(fh, -0.85f); break;
        case G_VOICE: a = fm_powf(fh, -0.95f); break;
        case G_REED: a = fm_powf(fh, -0.72f) * (h & 1 ? 1.0f : 0.72f); break;
        case G_PIPE: a = PIPE[h - 1]; break;
        default: a = fm_powf(fh, -1.5f); break;
        }
        e += a * a * 0.5f;
        for (i = 0; i <= SN; i++)
            WAVE[i] += a * SINT[((uint32_t)(i * h) + ph) & (SN - 1)];
    }
    g = 0.35f * fm_rsqrtf(e);
    for (i = 0; i <= SN; i++)
        WAVE[i] *= g;
}

static float hz_of(const style_t *s, int ri)     /* a ground of the preset's round */
{
    const route_t *r = &ROUTES[s->route];
    return mtof((float)s->home) * (float)r->r[ri][0] / (float)r->r[ri][1];
}

/* ------------------------------------------------------------ the room --- */
#define RVN 8
#define RV_SUM (3001 + 3593 + 4079 + 4733 + 5303 + 5927 + 6661 + 7349)
#define AP0 241
#define AP1 389
#define AP2 557
static float rv_buf[RV_SUM + AP0 + AP1 + AP2] EN_POOL;
static float *rv_d[RVN], *ap_d[3];
static const int RV_N[RVN] = {3001, 3593, 4079, 4733, 5303, 5927, 6661, 7349}, AP_N[3] = {AP0, AP1, AP2};
static int rv_p[RVN], ap_p[3];
static float rv_lp[RVN], rv_hp, rv_m[RVN], rv_mph;

/* -------------------------------------------------------- the sequence --- */
#define NEV 72
enum { E_ON, E_TO, E_OFF, E_TOUCH, E_CELL };
typedef struct {
    int32_t in;                                  /* samples till it is due */
    float a, b, c, v, pan, turn, dur;
    uint8_t type, slot, h, used;
} ev_t;
static ev_t evq[NEV];

static struct {
    const style_t *s;
    int ri, dir;                                 /* the place in the round of grounds, which way round */
    float vary, el, len;                             /* seconds into this ground, how long it lasts */
    int ai, part, nparts, first, turning, want;  /* the arc's letter; the scene's part; this ground's first lights; turn */
    char c;                                      /* the scene */
    const tune_t *tn;
    int llast[2], plast[2];                      /* the last two rows of lights, of pairs */
    int tni, row, lrow, free, side, still, half;  /* ... the ground alone so many times running; which half of the tune */
    float wait, sh_wait, sheen, sheen_t, sh_pos, sh_dir;
    int h, h2;                                   /* a turn's shared overtone, in the old ground, in the new */
    float fnew;
    uint32_t cnt;
} sq;
static float fade, fade_t;                       /* playing, resting, a change of preset */
static int swap_to = -1;                         /* a preset waiting for the dip */

static float half(void) { return 0.62f * fm_exp2f((50.0f - (float)par[P_PACE]) * (1.0f / 62.0f)); }   /* half a beat, s */
static ev_t *ev(int type, int slot, int h, float t, float v, float pan)
{
    int i;
    for (i = 0; i < NEV; i++)
        if (!evq[i].used) {
            ev_t *e = &evq[i];
            e->used = 1;
            e->in = (int32_t)(t * EN_SR);
            e->type = (uint8_t)type;
            e->slot = (uint8_t)slot;
            e->h = (uint8_t)h;
            e->v = v;
            e->pan = pan;
            e->a = e->b = e->c = e->turn = e->dur = 0.0f;
            return e;
        }
    return 0;
}
static ev_t *ev_on(int slot, int h, float t, float up, float hold, float down, float v, float pan, float turn)
{
    ev_t *e = ev(E_ON, slot, h, t, v, pan);
    if (e) {
        e->a = up;
        e->b = hold;
        e->c = down;
        e->turn = turn;
    }
    return e;
}
static void lasts(ev_t *e, float d)               /* a note of a tune swells and eases over its length */
{
    if (e)
        e->dur = d;
}
static void evs_clear(void)
{
    int i;
    for (i = 0; i < NEV; i++)
        evq[i].used = 0;
}

/* one overtone by itself: it turns into place, stays, turns away */
static void single(int h, float t, float v, float scale, char kind)
{
    const ov_t *o = &OV[sq.s->over];
    float b = half() * 2.0f * scale, pan;
    sq.side = -sq.side;
    pan = (float)sq.side * (0.25f + 0.45f * trand());
    if (sq.s->over == OV_TOUCH) {                /* touched, and again more softly */
        ev(E_TOUCH, 0, h, t, v, pan);
        ev(E_TOUCH, 0, h, t + 2.0f * b, v * 0.42f, -pan);
    } else {
        int slot = LT_FREE + sq.free;
        sq.free = (sq.free + 1) % (NLT - LT_FREE);
        ev_on(slot, h, t, 2.1f * b, 1.5f * b, 3.1f * b, v, pan, o->glide > 0.0f ? (float)sq.side * 0.42f : 0.0f);
    }
    DBG_NOTE(kind, h, t, 6.0f * b, v);
}

/* a written phrase, sung. Returns its length in seconds */
static float phrase(const phr_t *p, float v, int second)
{
    const ov_t *o = &OV[sq.s->over];
    int i, last = p->n - 1, top = 0, lo = 99, ph = 0;
    float t = 0.0f, hb = half(), pan = 0.10f * (float)sq.side;
    for (i = 0; i <= last; i++) {
        top = p->h[i] > top ? p->h[i] : top;
        lo = p->h[i] < lo ? p->h[i] : lo;
    }
    for (i = 0; i <= last; i++) {
        /* a little slower in and out, as a breath is */
        float d = (float)p->d[i] * hb * (i == 0 ? 1.06f : i == last ? 1.0f : 0.97f);
        float vn = v * (0.80f + 0.20f * (float)(p->h[i] - lo) / (float)(top > lo ? top - lo : 1));
        int h = p->h[i], u = second && sq.s->duet ? duet_of(h) : 0;
        if (i == last)
            vn *= 0.94f;
        if (sq.s->over == OV_TOUCH) {
            ev(E_TOUCH, 0, h, t, vn, pan);
            if (u && u != ph)
                ev(E_TOUCH, 0, u, t, vn * 0.6f, -0.4f);
        } else if (o->glide > 0.0f) {
            if (i == 0)
                lasts(ev_on(LT_MEL, h, t, o->att, 1e6f, o->rel, vn, pan, 0.0f), d);
            else
                lasts(ev(E_TO, LT_MEL, h, t, vn, pan), d);
            if (u) {
                if (i == 0)
                    ev_on(LT_UNDER, u, t, o->att * 1.3f, 1e6f, o->rel, vn * 0.62f, -0.5f, 0.0f);
                else if (u != ph)
                    ev(E_TO, LT_UNDER, u, t, vn * 0.62f, -0.5f);
            }
        } else {                                 /* each note hands over to the next */
            lasts(ev_on(LT_MEL + (i & 1), h, t, o->att, d - o->att * 0.4f, o->rel * (i == last ? 2.2f : 1.0f), vn, pan, 0.0f), d);
            if (u)
                ev_on(LT_UNDER + (i & 1), u, t, o->att * 1.2f, d - o->att * 0.4f, o->rel * (i == last ? 2.2f : 1.0f),
                      vn * 0.62f, -0.5f, 0.0f);
        }
        DBG_NOTE('m', h, t, d, vn);
        if (u)
            DBG_NOTE('2', u, t, d, vn * 0.62f);
        ph = u;
        t += d;
    }
    if (o->glide > 0.0f) {
        ev(E_OFF, LT_MEL, 0, t - 0.25f * hb, o->rel * 1.5f, 0.0f);
        if (second && sq.s->duet)
            ev(E_OFF, LT_UNDER, 0, t - 0.25f * hb, o->rel * 1.5f, 0.0f);
    }
    if (second && !sq.s->duet && p->under) {     /* one overtone held under the whole phrase */
        float u = fm_minf(t * 0.25f, 1.6f);
        if (sq.s->over == OV_TOUCH) {
            ev(E_TOUCH, 0, p->under, 0.0f, v * 0.55f, -0.45f);
            ev(E_TOUCH, 0, p->under, t * 0.5f, v * 0.45f, -0.45f);
        } else
            ev_on(LT_UNDER, p->under, 0.0f, u, t - u, 2.2f, v * 0.40f, -0.45f, 0.0f);
        DBG_NOTE('u', p->under, 0.0f, t, v * 0.5f);
    }
    return t;
}

static int row_len(const uint8_t *r, int max)
{
    int n = 0;
    while (n < max && r[n])
        n++;
    return n;
}
static int pick_row(int n, int *last)            /* none of the last two again */
{
    int r = tirand(n);
    while (r == last[0] || r == last[1])
        r = (r + 1) % n;
    last[1] = last[0];
    last[0] = r;
    return r;
}

static const float OPEN[SC_N] = {1.15f, 1.0f, 0.95f, 0.80f, 1.30f, 0.90f, 1.0f};
static int scene_of(char c)
{
    switch (c) {
    case 'l': return SC_LIGHTS;
    case 'p': return SC_PAIRS;
    case 'h': case 's': case 'S': return SC_SONG;
    case 'w': return SC_WIDE;
    case 'c': return SC_CASCADE;
    case 't': return SC_TURN;
    default: return SC_STILL;
    }
}
static void scene_begin(char c)
{
    int m = sq.s->mode;
    sq.still = c == 'g' ? sq.still + 1 : 0;
    sq.c = c;
    sq.part = 0;
    en_scene = (uint8_t)scene_of(c);
    g_open_t = OPEN[en_scene];
    switch (c) {
    case 'l':
        sq.lrow = sq.first ? -1 : pick_row(NROW, sq.llast);   /* (the first lights of a ground are its tune's notes) */
        sq.nparts = sq.first ? sq.tn->p[0].n : row_len(LIGHTS[m][sq.lrow], 7);
        break;
    case 'p':
        sq.row = pick_row(NROW, sq.plast);
        sq.nparts = 0;
        while (sq.nparts < 6 && PAIRS[m][sq.row][sq.nparts][0])
            sq.nparts++;
        break;
    case 'h':                                    /* half the tune: its first two phrases, the next time its last two */
        sq.part = sq.half;
        sq.nparts = sq.half + 2;
        sq.half ^= 2;
        break;
    case 's': case 'S':
        sq.nparts = 4;
        sq.half = 2;
        break;
    case 'w':
        sq.row = tirand(NWIDE);
        sq.nparts = 2;
        break;
    case 'c':
        sq.row = tirand(NA(CASC));
        sq.nparts = 2;
        break;
    default: sq.nparts = 1; break;
    }
    sq.sheen_t = !(sq.s->shim & 2) ? 0.0f : c == 'w' ? 1.0f : c == 'S' ? 0.65f : c == 'g' ? 0.18f : c == 'p' ? 0.45f : 0.30f;
    DBG_SCENE(c == 'h' || c == 's' || c == 'S' ? "tune" : "");
}

static void arc_next(void)                       /* the next scene, by how far through this ground is */
{
    const char *a = sq.s->arc;
    int n = 0, i, sung = sq.c == 'h' || sq.c == 's' || sq.c == 'S';
    float u;
    char c;
    while (a[n])
        n++;
    i = (int)(sq.el * (float)n / sq.len);
    if (i >= n)                                  /* (held: round again from a third of the way in) */
        i = n / 3 + tirand(n - n / 3);
    c = a[i];
    if (i == sq.ai)                              /* a long ground: the same place in the arc again, another way */
        c = c == 'g' ? 'l' : c == 'l' ? 'p' : c == 'p' ? 'l' : c == 's' || c == 'S' || c == 'h' ? 'g' : c == 'w' ? 'p' : 'g';
    sq.ai = i;
    if (c == 'g' && sq.still >= 2)               /* the ground alone twice running, no more; and never a tune after a tune */
        c = tirand(2) ? 'l' : 'p';
    /* Tunes: below the middle some songs become lights or pairs, above it some lights and pairs become songs */
    u = trand();
    if ((c == 'h' || c == 's' || c == 'S') && u > pf(P_TUNES) * 2.0f)
        c = c == 'h' ? 'l' : 'p';
    else if ((c == 'l' || c == 'p') && !sq.first && u < (pf(P_TUNES) - 0.5f) * 1.2f)
        c = c == 'l' ? 'h' : 's';
    if (sung && (c == 'h' || c == 's' || c == 'S'))
        c = 'g';
    scene_begin(c);
}

static void turn_begin(void)
{
    const route_t *r = &ROUTES[sq.s->route];
    int ni = (sq.ri + sq.dir + r->n) % r->n, a, b, k, g, kb = 1;
    a = r->r[ni][0] * r->r[sq.ri][1];            /* new over old, in its lowest terms */
    b = r->r[ni][1] * r->r[sq.ri][0];
    for (g = a < b ? a : b; g > 1; g--)
        if (a % g == 0 && b % g == 0) {
            a /= g;
            b /= g;
        }
    for (k = 1; k * (a > b ? a : b) <= 12; k++)  /* the overtone they share: up where it sings */
        kb = k;
    sq.h = a * kb;
    sq.h2 = b * kb;
    sq.ri = ni;
    sq.fnew = hz_of(sq.s, ni);
    en_fnext = sq.fnew * g_tr;
    sq.turning = 1;
    sq.want = 0;
    sq.part = 0;
    sq.c = 't';
    en_scene = SC_TURN;
    sq.sheen_t = 0.0f;
    evs_clear();
#ifdef EN_HOST
    if (en_dbg_turn)
        en_dbg_turn(sq.s ? g_f : 0.0f, sq.fnew, sq.h, sq.h2);
#endif
    DBG_SCENE("turn");
}
static void ground_begin(void)
{
    int t, i;
    static const int8_t ORD[6][3] = {{0, 1, 2}, {1, 2, 0}, {2, 0, 1}, {0, 2, 1}, {1, 0, 2}, {2, 1, 0}};
    sq.turning = 0;
    en_fnext = 0.0f;
    sq.el = 0.0f;
    sq.ai = -1;
    sq.first = 1;
    sq.half = 0;
    sq.cnt++;
    sq.vary = 0.86f + 0.28f * trand();           /* no two stay quite as long */
    sq.len = (float)LEN_MIN[par[P_LENGTH]] * 60.0f * sq.vary;
    en_ground_no++;
    t = sq.s->tune[ORD[en_rand(en_seed, 9u) % 6u][sq.cnt % 3u]];
    sq.tni = t;
    sq.tn = &TUNES[t];
    for (i = 0; i < NEV; i++)
        if (evq[i].used && evq[i].type == E_CELL)
            evq[i].used = 0;
}

/* the turn, in five parts: the shared overtone alone; the ground thins; it moves under the held tone; the new ground opens,
 * touched from the bottom up; the held tone goes */
static void turn_step(void)
{
    static const uint8_t UP[9] = {3, 4, 5, 6, 8, 10, 12, 16, 24};
    float hb = half();
    int i, k;
    switch (sq.part++) {
    case 0:
        lights_off(3.0f, LT_HELD);
        for (i = 0; i < BK_N; i++)               /* what still rings is gone before the ground moves */
            for (k = 0; k <= NH; k++)
                bk[i].pl[k] *= 0.7f;
        light_on(LT_HELD, (float)sq.h, 3.6f, 1e6f, 5.0f, 0.95f, 0.0f, 0.0f);
        en_notes_played++;
        DBG_NOTE('t', sq.h, 0.0f, 30.0f, 0.95f);
        sq.wait = 7.0f;
        break;
    case 1:
        g_dip_t = 0.34f;
        g_open_t = 0.55f;
        sq.wait = 5.5f;
        break;
    case 2:
        bank_flip(&bk[BK_OVER], sq.fnew, sq.h, sq.h2);
        bank_flip(&bk[BK_SHIM], sq.fnew, 1, 1);
        bk[BK_SHIM].a[1] = 0.0f;
        lt[LT_HELD].pos = lt[LT_HELD].pos_t = (float)sq.h2;
        eq_set(sq.fnew);
        en_fb = sq.fnew * g_tr;
        if (sq.s->slide) {
            sl.from = g_f;
            sl.to = sq.fnew;
            sl.t = 0.0f;
            sl.dur = 10.0f;
            sl.on = 1;
            sq.wait = 10.5f;
        } else {                                 /* strand by strand: the octave, the fifth, the twin, the note itself */
            sq.wait = 11.5f;
            sl.to = sq.fnew;
            st[2].ho_t = -1.0f;
            sl.t = 0.0f;
            sl.on = 2;
        }
        break;
    case 3:
        g_dip_t = 1.0f;
        g_open_t = 1.25f;
        if (sq.s->shim != 0 || sq.s->over == OV_TOUCH)
            for (i = 0; i < 9; i++)
                if (has(sq.s->mode, UP[i]))
                    ev(E_CELL, 0, UP[i], 1.5f + (float)i * hb * (1.1f + 0.05f * (float)i), 0.55f - 0.03f * (float)i,
                       (i & 1 ? 0.5f : -0.5f));
        sq.wait = 8.0f + 9.0f * hb;
        break;
    default:
        light_off(&lt[LT_HELD], 5.5f);
        en_turns++;
        ground_begin();
        scene_begin('g');
        sq.part = 1;
        sq.wait = 9.0f;
        break;
    }
}

static void step(void)                           /* what comes next */
{
    float hb = half(), b = 2.0f * hb, t, v;
    int m = sq.s->mode, i, k, n;
    if (sq.turning) {
        turn_step();
        return;
    }
    if (sq.part >= sq.nparts) {
        if (sq.c == 'l')
            sq.first = 0;
        if (sq.want || (sq.el >= sq.len && !en_hold_on)) {
            turn_begin();
            turn_step();
            return;
        }
        arc_next();
    }
    switch (sq.c) {
    case 'g':                                    /* the ground; perhaps one low light in it */
        if (trand() < 0.6f)
            single(m == MO_FIFTHS ? 3 : 3 + tirand(3), 3.0f * b, 0.55f, 1.5f, 'l');
        sq.wait = 10.0f * b;
        break;
    case 'l': {
        int h;
        if (sq.first && sq.lrow < 0)
            h = sq.tn->p[0].h[sq.part];
        else
            h = LIGHTS[m][sq.lrow][sq.part];
        single(h, 0.0f, 0.74f + 0.14f * (float)(sq.part & 1), 1.0f, 'l');
        sq.wait = (sq.part == sq.nparts - 1 ? 8.5f : sq.part & 1 ? 5.6f : 4.7f) * b;
        break;
    }
    case 'p': {
        const uint8_t *p = PAIRS[m][sq.row][sq.part];
        for (k = 0; k < 2; k++) {
            float pan = k ? 0.5f : -0.5f;
            if (sq.s->over == OV_TOUCH) {
                ev(E_TOUCH, 0, p[k], (float)k * hb, 0.72f, pan);
                ev(E_TOUCH, 0, p[k], (float)k * hb + 2.5f * b, 0.36f, pan);
            } else {
                int slot = LT_FREE + sq.free;
                sq.free = (sq.free + 1) % (NLT - LT_FREE);
                ev_on(slot, p[k], (float)k * 0.7f * hb, 1.6f * b, 2.6f * b, 2.2f * b, k ? 0.72f : 0.66f, pan, 0.0f);
            }
            DBG_NOTE('p', p[k], (float)k * 0.7f * hb, 6.0f * b, 0.7f);
        }
        sq.wait = (sq.part == sq.nparts - 1 ? 8.5f : 5.2f) * b;
        break;
    }
    case 'h': case 's': case 'S':
        v = sq.part == 2 ? 1.0f : sq.part == 3 ? 0.88f : 0.92f;
        t = phrase(&sq.tn->p[sq.part], v, sq.c == 'S');
        sq.wait = t + (sq.c == 'h' ? (sq.part & 1 ? 9.0f : 6.0f) : sq.part == 3 ? 10.0f : sq.part == 1 ? 5.0f : 3.0f) * hb;
        break;
    case 'w': {
        const uint8_t *w = WIDES[m][(sq.row + sq.part) % NWIDE];
        for (k = 0; k < 3; k++) {
            static const float PN[3] = {0.0f, -0.65f, 0.65f};
            if (sq.s->over == OV_TOUCH) {
                ev(E_TOUCH, 0, w[k], (float)k * hb, 0.68f, PN[k]);
                ev(E_TOUCH, 0, w[k], (float)k * hb + 4.0f * b, 0.42f, PN[k]);
            } else
                ev_on(LT_FREE + (sq.free + k) % (NLT - LT_FREE), w[k], (float)k * 1.4f * hb, 2.6f * b, 4.5f * b, 3.4f * b, 0.62f,
                      PN[k], 0.0f);
            DBG_NOTE('w', w[k], (float)k * 1.4f * hb, 10.0f * b, 0.62f);
        }
        sq.free = (sq.free + 3) % (NLT - LT_FREE);
        sq.wait = 10.0f * b;
        break;
    }
    case 'c': {
        const uint8_t *c = CASC[(sq.row + sq.part * 3) % NA(CASC)];
        t = 0.0f;
        for (i = n = 0; c[i]; i++) {
            float pan = (n & 1 ? 0.45f : -0.45f);
            if (!has(m, c[i]))
                continue;
            v = 0.80f - 0.035f * (float)n;
            ev(E_TOUCH, 0, c[i], t, v, pan);
            DBG_NOTE('c', c[i], t, 2.0f * b, v);
            t += hb * (1.0f + 0.06f * (float)n);
            n++;
        }
        sq.wait = t + (sq.part ? 6.0f : 3.5f) * b;
        break;
    }
    }
    sq.part++;
}

static void shimmer_step(void)                   /* the small cells, by themselves, more of them as it opens */
{
    static const float GAP[SC_N] = {44.0f, 30.0f, 26.0f, 34.0f, 12.0f, 40.0f, 0.0f};
    int i, side = tirand(2) ? 1 : -1;
    const uint8_t *c = CELLS[sq.s->mode][tirand(NCELL)];
    float t = 0.0f, hb = half(), v = 0.38f + 0.2f * trand();
    sq.sh_wait = (GAP[en_scene] + 22.0f * trand()) * hb * 1.5f;
    if (!(sq.s->shim & 1) || sq.turning)
        return;
    for (i = 0; c[i]; i++) {
        ev(E_CELL, 0, c[i], t, v, (float)side * (0.75f - 0.3f * (float)i));
        DBG_NOTE('s', c[i], t, 2.0f, v);
        v *= 0.84f;
        t += hb * (i & 1 ? 1.5f : 1.0f);
    }
}

static void fire(ev_t *e)
{
    const ov_t *o = &OV[sq.s->over];
    lt_t *l = &lt[e->slot % NLT];
    switch (e->type) {
    case E_ON:
        light_on(e->slot % NLT, (float)e->h, e->a, e->b, e->c, e->v, e->pan, e->turn);
        l->dur = e->dur;
        en_notes_played++;
        break;
    case E_TO:
        l->dip = l->pos_t == (float)e->h ? 0.75f : 0.32f;   /* (the same note again: said again) */
        l->pos_t = (float)e->h;
        l->gk = o->glide;
        l->lv = e->v;
        l->dur = e->dur;
        l->age = 0.0f;
        en_notes_played++;
        break;
    case E_OFF: light_off(l, e->v); break;
    case E_TOUCH:
        touch(&bk[BK_OVER], e->h, e->v * 1.9f, e->pan, OV[OV_TOUCH].p);
        en_notes_played++;
        break;
    default: {
        static const float P[4] = {1.0f, 0.10f, 0.03f, 0.0f};
        touch(&bk[BK_SHIM], e->h, e->v, e->pan, P);
        en_notes_played++;
        break;
    }
    }
}

/* a preset comes in (the dry sound is down; the room still rings) */
static void load(int i, int visit)
{
    const style_t *s = sty(i);
    int k, n = ROUTES[s->route].n, h;
    trng = en_rand(en_seed, 1u + en_ground_no);
    sq.s = s;
    gtype = s->ground;
    gt = &GND[gtype];
    wave_make(gtype);
    evs_clear();
    sq.ri = visit ? tirand(n) : 0;
    sq.dir = visit && tirand(2) ? -1 : 1;
    sq.cnt = (uint32_t)(visit ? tirand(3) : 2);
    sq.side = 1;
    sq.row = sq.lrow = sq.llast[0] = sq.llast[1] = sq.plast[0] = sq.plast[1] = -1;
    sq.free = 0;
    sq.want = 0;
    en_ground_no = en_ground_no ? en_ground_no : 0u;
    g_f = hz_of(s, sq.ri);
    en_fb = g_f * g_tr;
    sl.on = 0;
    en_flow = g_f;
    for (k = 0; k < n; k++)
        en_flow = fm_minf(en_flow, hz_of(s, k));
    eq_set(g_f);
    for (k = 0; k < NLT; k++)
        lt[k].on = lt[k].held = 0, lt[k].env = 0.0f;
    for (k = 0; k < BK_N; k++) {
        bk[k].f = g_f;
        for (h = 0; h <= NH; h++)
            bk[k].a[h] = bk[k].t[h] = bk[k].pl[h] = 0.0f;
    }
    for (k = 0; k < NST; k++) {
        static const float SP[NST] = {0.15f, 0.62f, 0.36f, 0.85f};
        st[k].f = g_f;
        st[k].ho = st[k].ho_t = 1.0f;
        st[k].sph = SP[k];
        st[k].str = 0.0f;
        st[k].sw = 20.0f;
        st[k].amp = 0.0f;
        st[k].l1 = st[k].b1 = st[k].l2 = st[k].b2 = st[k].lz = st[k].bz = 0.0f;
    }
    __builtin_memset(vow_s, 0, sizeof vow_s);
    st[0].rat = 1.0f;
    st[1].rat = s->hi5 ? 3.0f : 1.5f;
    st[2].rat = 2.0f;
    st[3].rat = gt->tw;
    stroke_i = 3;
    stroke_in = 0.0f;
    g_dip = g_dip_t = 1.0f;
    sq.sheen = sq.sheen_t = 0.0f;
    sq.sh_pos = 14.0f;
    sq.sh_dir = 1.0f;
    sq.sh_wait = 8.0f + 6.0f * trand();
    ground_begin();
    if (visit) {                                 /* joined where there is something to hear */
        static const float AT[5] = {0.10f, 0.26f, 0.42f, 0.58f, 0.74f};
        const char *a = s->arc;
        int i0;
        for (n = 0; a[n]; n++)
            ;
        i0 = (int)(AT[tirand(5)] * (float)n);
        while (a[i0] == 'g')
            i0 = (i0 + 1) % n;
        sq.el = ((float)i0 + 0.2f) * sq.len / (float)n;
        sq.first = i0 < 2;
        sq.ai = i0;
        scene_begin(a[i0]);
        sq.wait = 1.1f;
        g_open = g_open_t;
    } else {
        scene_begin('g');
        sq.ai = 0;
        sq.wait = 1.0f;
    }
}

static void quiet(void)
{
    int i, h;
    evs_clear();
    for (i = 0; i < NLT; i++)
        lt[i].on = lt[i].held = 0;
    for (i = 0; i < BK_N; i++)
        for (h = 0; h <= NH; h++)
            bk[i].a[h] = bk[i].t[h] = bk[i].pl[h] = 0.0f;
    for (i = 0; i < NA(rv_buf); i++)
        rv_buf[i] = 0.0f;
    for (i = 0; i < RVN; i++)
        rv_lp[i] = 0.0f;
    fade = 0.0f;
}

static float key_t[NH + 1], key_v[NH + 1];
static void key(int h, int vel)
{
    if (h < 1 || h > NH)
        return;
    key_t[h] = vel > 0 ? 0.35f + 0.65f * (float)vel * (1.0f / 127.0f) : 0.0f;
    if (vel > 0)
        en_notes_played++;
}
static void drain(void)
{
    while (q_r != q_w) {
        uint32_t c = q[q_r % QN];
        int a = (int)(c >> 16 & 0xFFu), b = (int)(int16_t)(c & 0xFFFFu);
        uint32_t ub = c & 0xFFFFu;
        BARRIER();
        q_r++;
        switch (c >> 24) {
        case C_SET:
            if (a < P_NPARAMS) {
                const en_param_t *p = &PARAMS[a];
                par[a] = (int16_t)(b < p->lo ? p->lo : b > p->hi ? p->hi : b);
                if (a == P_LENGTH) {             /* the same part of the way through, at the new length */
                    float l = (float)LEN_MIN[par[P_LENGTH]] * 60.0f * (sq.vary > 0.0f ? sq.vary : 1.0f);
                    sq.el *= l / fm_maxf(sq.len, 1.0f);
                    sq.len = l;
                }
            }
            break;
        case C_STYLE:
            if (a % EN_NSTYLES != style_i) {
                style_i = a % EN_NSTYLES;
                swap_to = style_i;
            }
            break;
        case C_PLAY: en_playing = (uint8_t)(a != 0); break;
        case C_TURN:
            if (!sq.turning && !sq.want) {
                sq.want = 1;
                evs_clear();                     /* this scene ends here */
                lights_off(2.5f, -1);
                sq.part = sq.nparts;
                sq.wait = fm_minf(sq.wait, 1.2f);
            }
            break;
        case C_HOLD: en_hold_on = (uint8_t)(a != 0); break;
        case C_OCT: octave = a - 1; break;
        case C_SEED_HI: en_seed = (en_seed & 0xFFFFu) | ub << 16; break;
        case C_SEED_LO: en_seed = (en_seed & 0xFFFF0000u) | ub; break;
        case C_START:
            en_ground_no = 0;
            en_turns = 0;
            swap_to = -1;
            load(style_i, a);
            break;
        case C_KEY: key(a, b); break;
        case C_NOTE: {
            int h = (int)(mtof((float)a) / fm_maxf(en_fb, 10.0f) + 0.5f);
            key(h < 1 ? 1 : h > 32 ? 32 : h, b);
            break;
        }
        case C_PANIC: quiet(); break;
        }
    }
}

void en_init(void)
{
    int i, h;
    float *p = rv_buf;
    for (i = 0; i <= SN; i++)
        SINT[i] = fm_sinf(FM_TWO_PI * (float)i / (float)SN);
    for (i = 0; i < P_NPARAMS; i++)
        par[i] = PARAMS[i].def;
    for (i = 0; i < RVN; i++) {
        rv_d[i] = p;
        p += RV_N[i];
        rv_p[i] = 0;
        rv_m[i] = 4.0f;
    }
    for (i = 0; i < 3; i++) {
        ap_d[i] = p;
        p += AP_N[i];
        ap_p[i] = 0;
    }
    rv_hp = 0.0f;
    for (i = 0; i < BK_N; i++)
        for (h = 0; h <= NH; h++) {
            uint32_t r = en_rand((uint32_t)h * 31u + 7u, (uint32_t)i);
            bk[i].p1[h] = (float)(r & 1023u) * (1.0f / 1024.0f);
            bk[i].p2[h] = (float)(r >> 10 & 1023u) * (1.0f / 1024.0f);
            bk[i].pan[h] = 0.0f;
        }
    for (h = 0; h <= NH; h++)
        key_t[h] = key_v[h] = 0.0f;
    for (i = 0; i < NST; i++) {
        st[i].p1 = 0.13f * (float)i;
        st[i].p2 = 0.37f + 0.17f * (float)i;
    }
    quiet();
    fade_t = 1.0f;
    g_tr = 1.0f;
    octave = 0;
    style_i = 0;
    swap_to = -1;
    en_hold_on = 0;
    en_ground_no = en_turns = en_notes_played = 0;
    en_seed = 1u;
    load(0, 0);
}

/* -------------------------------------------------------------- render --- */
static float pb[PT_N][2][BLK];                   /* the parts' buffers (left, right) */
static float wet_acc, wet_g = 1.0f, room_g, hp_l, hp_r, lev, gsm[PT_N + 1], vu_acc;
static uint32_t vu_n;
static float air_s[2][4];                        /* the breath's two resonances */

/* the lights, the keys, what was touched and the sweep: how loud each harmonic should be now */
static void control(float dt)
{
    const style_t *s = sq.s;
    const ov_t *o = &OV[s->over];
    bank_t *b = &bk[BK_OVER], *c = &bk[BK_SHIM], *y = &bk[BK_KEYS], *in = &bk[BK_INNER];
    float tone = pf(P_TONE), pt = 0.35f + 1.3f * tone, k, m;
    static float pn[NH + 1], pd[NH + 1], wob;
    int i, h;
    wob = wrap1(wob + dt * 5.1f);
    for (h = 1; h <= NH; h++) {
        float f = (float)h * b->f, t6 = fm_clampf(7.5f * fm_powf(300.0f / f, 0.62f), 1.1f, 11.0f);
        if (b->pl[h] > 0.0f)
            b->pl[h] = b->pl[h] < 3e-6f ? 0.0f : b->pl[h] * fm_expf(-6.9078f * dt / t6);
        if (c->pl[h] > 0.0f)
            c->pl[h] = c->pl[h] < 3e-6f ? 0.0f : c->pl[h] * fm_expf(-6.9078f * dt / (t6 * 1.1f));
        b->t[h] = b->pl[h];
        c->t[h] = c->pl[h];
        pn[h] = b->pan[h] * b->pl[h];
        pd[h] = b->pl[h];
    }
    m = 0.0f;
    for (i = 0; i < NLT; i++) {
        lt_t *l = &lt[i];
        float e, v, d, kw = 1.0f / (o->w * o->w), pos;
        if (!l->on)
            continue;
        l->age += dt;
        if (l->held) {
            l->env = fm_minf(l->env + dt / l->up, 1.0f);
            if (l->env >= 1.0f && (l->hold -= dt) <= 0.0f)
                light_off(l, l->down);
        } else if ((l->env -= dt / l->down) <= 0.0f) {
            l->env = 0.0f;
            l->on = 0;
            continue;
        }
        l->pos = ease(l->pos, l->pos_t, dt / fm_maxf(l->gk, 0.004f));
        l->dip = ease(l->dip, 0.0f, dt / 0.16f);
        e = smooth(l->env);
        v = e * l->lv * (1.0f - l->dip) * o->lv;
        if (l->dur > 0.0f) {                     /* the swell of a sung note: fullest a third of the way in */
            float x = l->age / l->dur, y = x < 0.35f ? (0.35f - x) * 1.1f : fm_minf((x - 0.35f) * 0.62f, 0.62f);
            v *= 1.0f - y * fm_minf(l->dur * 0.5f, 1.0f);
        }
        pos = l->pos;
        if (s->over == OV_VOICE) {               /* a throat's flutter, once a note has settled */
            float vb = fm_clampf((l->age - 0.7f) * 0.8f, 0.0f, 1.0f);
            v *= 1.0f + 0.075f * vb * sn(wob);
            pos += 0.045f * vb * sn(wob);
        }
        if (i == LT_MEL || i == LT_MEL2)
            m = fm_maxf(m, e);
        for (h = (int)pos - 1; h <= (int)pos + 2; h++) {
            float g, w;
            int j;
            if (h < 1 || h > 32)
                continue;
            d = (float)h - pos;
            w = has(s->mode, h) ? 1.0f : 0.45f;  /* what it only passes through stays back */
            if (fm_fabsf(d) < 0.3f && l->pos_t == (float)h)
                w = 1.0f;
            g = v * w * fm_expf(-d * d * kw);
            if (g < 3e-4f)
                continue;
            for (j = 1; j <= 4 && h * j <= NH; j++) {
                float a = g * o->p[j - 1] * (j == 1 ? 1.0f : pt) * eq_h[h * j];
                b->t[h * j] += a;
                pn[h * j] += a * l->pan;
                pd[h * j] += a;
            }
        }
    }
    sing = ease(sing, m, dt / 0.8f);
    for (h = 1; h <= NH; h++)
        if (pd[h] > 1e-5f)
            b->pan[h] = ease(b->pan[h], pn[h] / pd[h], dt / 0.12f);
    /* the sweep: a soft place that climbs slowly along the top of the series and comes down again */
    sq.sheen = ease(sq.sheen, sq.sheen_t, dt / 5.0f);
    if (sq.sheen > 1e-3f) {
        float sp = sq.sh_dir > 0.0f ? 0.62f : 0.95f;
        sq.sh_pos += sq.sh_dir * sp * dt * (0.5f + 0.6f * sq.sh_pos * (1.0f / 20.0f));
        if (sq.sh_pos > 34.0f)
            sq.sh_dir = -1.0f;
        if (sq.sh_pos < 11.0f)
            sq.sh_dir = 1.0f;
        for (h = 10; h <= 40; h++) {
            float d = ((float)h - sq.sh_pos) * (1.0f / (1.2f + 0.07f * sq.sh_pos)), a;
            if (d > 2.6f || d < -2.6f || !has(s->mode, h))
                continue;
            a = 0.34f * sq.sheen * fm_expf(-d * d) * eq_h[h];
            c->t[h] += a;
            c->pan[h] = ease(c->pan[h], (h * 7 % 5) * 0.4f - 0.8f, dt);
        }
    }
    /* the keys */
    for (h = 1; h <= NH; h++) {
        key_v[h] = ease(key_v[h], key_t[h], dt / (key_t[h] > key_v[h] ? 0.07f : 0.55f));
        if (key_v[h] < 1e-4f && key_t[h] == 0.0f)
            key_v[h] = 0.0f;
        y->t[h] = 0.0f;
    }
    for (h = 1; h <= NH; h++)
        if (key_v[h] > 0.0f) {
            y->t[h] += 0.9f * key_v[h] * eq_h[h];
            if (2 * h <= NH)
                y->t[2 * h] += 0.08f * key_v[h] * eq_h[2 * h];
            if (3 * h <= NH)
                y->t[3 * h] += 0.04f * key_v[h] * eq_h[3 * h];
        }
    /* the glimmer inside the ground: its own partials coming and going, each in its own time */
    bloom_t += dt;
    if (bloom_t > 40000.0f)
        bloom_t = 0.0f;
    k = gt->bloom * (0.35f + 0.9f * pf(P_BREATH)) * (0.5f + tone) * g_open * (1.0f - 0.45f * sing) * g_dip;
    for (h = 2; h <= 16; h++) {
        float per = 15.0f + (float)(h * 29 % 17), x = bloom_t / per + (float)(h * 5 % 8) * 0.125f, a;
        x -= (float)(int)x;
        a = sn(x);
        in->t[h] = a > 0.0f && has(s->mode, h) ? 0.30f * k * a * a * fm_rsqrtf((float)h) * eq_h[h] : 0.0f;
        in->pan[h] = (h * 3 % 7) * 0.25f - 0.75f;
    }
    y->f = ease(y->f, b->f, dt / 0.8f);
}

static void render_air(uint32_t n)               /* breath in what sings: noise through the same place in the series */
{
    const ov_t *o = &OV[sq.s->over];
    int c;
    uint32_t j;
    float ga = pf(P_AIR) * o->air;
    for (c = 0; c < 2; c++) {
        float best = 0.0f, pos = 0.0f, f, d = 0.16f, lo = air_s[c][0], bd = air_s[c][1], a = air_s[c][2], t, da, gl, gr, pan = 0.0f;
        int i;
        for (i = c ? LT_UNDER : LT_MEL; i < (c ? NLT : LT_UNDER); i++)
            if (lt[i].on) {
                float e = smooth(lt[i].env) * lt[i].lv * (1.0f - lt[i].dip * 0.5f);
                if (e > best) {
                    best = e;
                    pos = lt[i].pos;
                    pan = lt[i].pan;
                }
            }
        t = best * ga * 0.16f;
        if (t < 1e-6f && a < 1e-6f) {
            air_s[c][0] = air_s[c][1] = air_s[c][2] = 0.0f;
            continue;
        }
        if (pos < 1.0f)
            pos = air_s[c][3];
        air_s[c][3] = pos;
        f = svf_f(pos * bk[BK_OVER].f * g_tr);
        da = (t - a) * fm_minf((float)n / (0.03f * EN_SR), 1.0f) / (float)n;
        gl = 1.0f - 0.6f * pan, gr = 1.0f + 0.6f * pan;
        for (j = 0; j < n; j++) {
            float x = noise(), hp = x - lo - d * bd, s;
            bd += f * hp;
            lo += f * bd;
            a += da;
            s = (bd * d * 2.0f + x * 0.03f) * a;
            pb[PT_OVER][0][j] += s * gl;
            pb[PT_OVER][1][j] += s * gr;
        }
        air_s[c][0] = fm_flush(lo), air_s[c][1] = fm_flush(bd), air_s[c][2] = a;
    }
}

static void render_ground(uint32_t n)
{
    static float xl[BLK], xr[BLK];
    int i;
    uint32_t j;
    float dt = (float)n / EN_SR, tone = pf(P_TONE), br = pf(P_BREATH), bz = pf(P_BUZZ), full = 0.0f, tr = g_tr;
    float bt = 0.05f + 1.1f * pf(P_BEATS) * pf(P_BEATS), *ol = pb[PT_GROUND][0], *or_ = pb[PT_GROUND][1];
    static const float BT[NST] = {1.0f, 1.31f, 1.72f, 0.77f}, PER[NST] = {17.3f, 11.9f, 14.3f, 20.9f};
    if (sl.on == 1) {                            /* the slide */
        sl.t += dt;
        g_f = sl.from * fm_exp2f(fm_log2f(sl.to / sl.from) * smooth(sl.t / sl.dur));
        for (i = 0; i < NST; i++)
            st[i].f = g_f;
        if (sl.t >= sl.dur)
            sl.on = 0;
    } else if (sl.on == 2) {                     /* handing over: each strand goes, and comes back on the new ground */
        static const float AT[NST] = {6.0f, 2.0f, 0.0f, 3.6f};
        sl.t += dt;
        for (i = 0; i < NST; i++) {
            float u = sl.t - AT[i];
            st[i].ho_t = u < 0.0f || u >= 1.9f ? 1.0f : 0.0f;
            if (u >= 1.9f)
                st[i].f = sl.to;
        }
        g_f = sl.t > AT[0] ? g_f * fm_exp2f(fm_log2f(sl.to / g_f) * fm_minf(dt / 0.9f, 1.0f)) : g_f;
        if (sl.t > 11.0f) {
            sl.on = 0;
            g_f = sl.to;
        }
    }
    g_dip = ease(g_dip, g_dip_t, dt / 2.2f);
    g_open = ease(g_open, g_open_t, dt / 4.0f);
    if (gtype == G_STRING && en_playing && (stroke_in -= dt) <= 0.0f) {   /* the strings, plucked round and round */
        static const uint8_t ORD[4] = {1, 2, 3, 0};
        float tp = fm_clampf(half() * 2.1f, 0.95f, 1.9f);
        stroke_i = (stroke_i + 1) & 3;
        st[ORD[stroke_i]].str = 1.0f;
        st[ORD[stroke_i]].sw = stroke_i == 3 ? 30.0f : 21.0f;   /* (the low one has further to come down) */
        stroke_in = stroke_i == 3 ? tp * 1.75f : tp;
    }
    for (j = 0; j < n; j++)
        xl[j] = xr[j] = 0.0f;
    if (gt->air > 0.0f)
        for (j = 0; j < n; j++) {
            nz[0][j] = noise();
            nz[1][j] = noise();
        }
    for (i = 0; i < NST; i++) {
        st_t *s = &st[i];
        static const float AL[NST] = {0.60f, 0.82f, 0.80f, 0.72f};
        float f = s->f * s->rat * tr, inc = f / EN_SR, d = bt * BT[i] * 0.5f / EN_SR, i1 = inc + d, i2 = inc - d;
        float lv, sw, a0, da, fc, F, al, ar, F2, gb, gn, p1 = s->p1, p2 = s->p2;
        float l1 = s->l1, b1 = s->b1, l2 = s->l2, b2 = s->b2, lz = s->lz, bzz = s->bz, pl, pr, dz;
        lv = i == 0 ? 1.0f : i == 1 ? 1.1f * pf(P_FIFTH) * (sq.s->hi5 ? 0.62f : 1.0f) : i == 2 ? gt->octl : gt->twl;
        s->sph = wrap1(s->sph + dt / PER[i]);
        /* the swell: each strand breathes in its own time; the note itself never far down */
        sw = 0.5f - 0.5f * sn(wrap1(s->sph + 0.25f));
        sw = 1.0f - br * (i == 0 ? 0.55f : gtype == G_VOICE ? 0.95f : 0.85f) * (1.0f - sw);
        s->ho = ease(s->ho, s->ho_t, dt / (s->ho_t > s->ho ? 1.3f : 0.55f));
        if (gtype == G_STRING) {
            s->str *= fm_expf(-dt * 6.9078f / (i == 0 ? 17.0f : 13.0f));
            lv *= 0.10f + 1.25f * s->str;
            /* the buzz runs down the series as the string rings */
            s->sw = 4.5f + (s->sw - 4.5f) * fm_expf(-dt / 1.55f);
            sw = 0.75f + 0.25f * sw;
        } else {
            s->sw = 8.5f + 4.5f * sn(wrap1(s->sph * 2.0f >= 1.0f ? s->sph * 2.0f - 1.0f : s->sph * 2.0f));
        }
        full += lv * sw * s->ho * (i == 0 ? 0.6f : 0.25f);
        a0 = s->amp;
        da = (lv * sw * s->ho * g_dip * (1.0f - 0.13f * sing) - a0);
        da *= fm_minf(dt / (gtype == G_STRING ? 0.014f : 0.006f), 1.0f) / (float)n;
        fc = (gt->lp + gt->lpk * tone * tone) * (0.42f + 0.78f * sw) * g_open * (1.0f - 0.22f * sing) + f * 0.9f;
        if (gtype == G_STRING)
            fc *= 0.65f + 0.9f * s->str;
        F = svf_f(fc);
        F2 = svf_f(fm_clampf(f * s->sw, 180.0f, 3600.0f));
        dz = 0.085f;
        gb = gt->buzz * bz * (i == 0 && gtype != G_STRING ? 0.55f : 1.0f) * 0.62f * (gtype == G_STRING ? 0.25f + 0.75f * s->str : sw);
        gn = gt->air * pf(P_AIR) * 0.11f * sw;
        al = 0.5f + (AL[i] - 0.5f) * pf(P_WIDTH) * 1.4f;
        ar = 1.0f - al;
        pl = 1.0f + (i == 1 ? 0.35f : i == 3 ? -0.35f : 0.0f) * pf(P_WIDTH);
        pr = 2.0f - pl;
        for (j = 0; j < n; j++) {
            float s1 = tbl(WAVE, p1), s2 = tbl(WAVE, p2), xa, xb, hp, z;
            a0 += da;
            xa = s1 * al + s2 * ar;
            xb = s1 * ar + s2 * al;
            xa += nz[0][j] * gn;
            xb += nz[1][j] * gn;
            hp = xa - l1 - 1.05f * b1;
            b1 += F * hp;
            l1 += F * b1;
            hp = xb - l2 - 1.05f * b2;
            b2 += F * hp;
            l2 += F * b2;
            hp = (xa + xb) * 0.5f - lz - dz * bzz;
            bzz += F2 * hp;
            lz += F2 * bzz;
            z = bzz * gb;
            xl[j] += (l1 + z) * a0 * pl;
            xr[j] += (l2 + z) * a0 * pr;
            p1 = wrap1(p1 + i1);
            p2 = wrap1(p2 + i2);
        }
        s->p1 = p1, s->p2 = p2, s->amp = a0;
        s->l1 = fm_flush(l1), s->b1 = fm_flush(b1), s->l2 = fm_flush(l2), s->b2 = fm_flush(b2);
        s->lz = fm_flush(lz), s->bz = fm_flush(bzz);
    }
    if (gtype == G_VOICE) {                      /* two throats: a vowel that changes as slowly as a breath */
        float v, f1, f2, F1, F2;
        int c;
        vow_ph = wrap1(vow_ph + dt / 23.0f);
        v = 0.5f - 0.5f * sn(wrap1(vow_ph + 0.25f));
        v = v * (0.35f + 0.65f * tone) * (0.6f + 0.4f * g_open);
        f1 = 310.0f + 330.0f * v;
        f2 = 690.0f + 460.0f * v;
        F1 = svf_f(f1), F2 = svf_f(f2);
        for (c = 0; c < 2; c++) {
            float *x = c ? xr : xl, l = vow_s[c][0], b = vow_s[c][1], m = vow_s[c][2], e = vow_s[c][3];
            for (j = 0; j < n; j++) {
                float in = x[j], hp = in - l - 0.20f * b;
                b += F1 * hp;
                l += F1 * b;
                hp = in - m - 0.15f * e;
                e += F2 * hp;
                m += F2 * e;
                x[j] = 0.42f * in + 0.34f * b + 0.20f * e;
            }
            vow_s[c][0] = fm_flush(l), vow_s[c][1] = fm_flush(b), vow_s[c][2] = fm_flush(m), vow_s[c][3] = fm_flush(e);
        }
    }
    {                                            /* under it all, the bare note */
        float inc = g_f * tr / EN_SR, g = gt->sub * (0.45f + 0.55f * g_dip) * 0.34f;
        for (j = 0; j < n; j++) {
            float s = sn(sub_ph) * g;
            sub_ph = wrap1(sub_ph + inc);
            ol[j] += xl[j] * gt->gain + s;
            or_[j] += xr[j] * gt->gain + s;
        }
    }
    en_level = ease(en_level, full * g_dip * fade, dt / 0.15f);
}

/* the mix: the parts at their levels, the room, the bus */
static void render_mix(int32_t *out, uint32_t n, float gain)
{
    static const float RS[PT_N] = {0.20f, 0.62f, 0.85f, 0.55f};   /* the room's sends */
    static const int MP[PT_N] = {P_GROUND, P_OVER, P_SHIM, -1};
    uint32_t j;
    int k;
    float g[PT_N], rs[PT_N], room, t60 = sq.s->t60 * (fade_t > 0.5f ? 1.0f : 0.4f), dt = (float)n / EN_SR, rg[RVN], mi[RVN];
    float rd1 = 0.80f - 0.30f * (1.0f - pf(P_TONE)), hp_a = onepole(26.0f), lv_rel = fm_expf(-1.0f / (0.6f * EN_SR));
    float room_d, lv_att = 1.0f - fm_expf(-1.0f / (0.003f * EN_SR)), rha = onepole(95.0f), f0 = fade, df;
    for (k = 0; k < PT_N; k++) {
        float t = MP[k] < 0 ? 1.0f : en_mix_gain(par[MP[k]]);
        gsm[k] = ease(gsm[k], t, 0.25f);
        if (t == 0.0f && gsm[k] < 1e-4f)
            gsm[k] = 0.0f;
        g[k] = gsm[k];
        rs[k] = RS[k] * g[k];
    }
    gsm[PT_N] = ease(gsm[PT_N], en_mix_gain(par[P_ROOM]), 0.25f);
    if (par[P_ROOM] <= MIX_OFF && gsm[PT_N] < 1e-4f)
        gsm[PT_N] = 0.0f;
    room = 0.50f * gsm[PT_N] * fm_sqrtf(6.0f / sq.s->t60);
    {                                            /* long tones pile up in a long room: above a level it is held back */
        float w = fm_sqrtf(wet_acc / (float)(2u * n)), t = w > 0.030f ? fm_powf(0.030f / w, 0.7f) : 1.0f;
        wet_acc = 0.0f;
        wet_g = ease(wet_g, t, dt * (t < wet_g ? 2.5f : 0.7f));
        room_d = (room * wet_g - room_g) / (float)n;
    }
    rv_mph = wrap1(rv_mph + dt * 0.13f);
    for (k = 0; k < RVN; k++) {
        float m = 9.0f + 7.5f * sn(wrap1(rv_mph + 0.25f * (float)(k & 3)));
        rg[k] = fm_expf(-6.9078f * (float)RV_N[k] / (t60 * EN_SR));
        mi[k] = (m - rv_m[k]) / (float)n;
    }
    fade = ease(fade, fade_t, dt / (fade_t > fade ? 0.9f : 0.28f));
    df = (fade - f0) / (float)n;
    for (j = 0; j < n; j++) {
        float l, r, rin, x, vol;
        float ql = pb[PT_GROUND][0][j], qr = pb[PT_GROUND][1][j], ml = pb[PT_OVER][0][j], mr = pb[PT_OVER][1][j];
        float sl_ = pb[PT_SHIM][0][j], sr = pb[PT_SHIM][1][j], kl = pb[PT_KEYS][0][j], kr = pb[PT_KEYS][1][j];
        f0 += df;
        rin = (ql + qr) * rs[PT_GROUND] + (ml + mr) * rs[PT_OVER] + (sl_ + sr) * rs[PT_SHIM];
        rin = rin * f0 + (kl + kr) * rs[PT_KEYS];
        l = (ql * g[PT_GROUND] + ml * g[PT_OVER] + sl_ * g[PT_SHIM]) * f0 + kl;
        r = (qr * g[PT_GROUND] + mr * g[PT_OVER] + sr * g[PT_SHIM]) * f0 + kr;
        {
            float in, y[RVN], sum;
            int i;
            rv_hp += (rin - rv_hp) * rha;        /* nothing low into it */
            in = rin - rv_hp;
            for (i = 0; i < 3; i++) {
                float *d = &ap_d[i][ap_p[i]], v = *d, w = in + 0.6f * v;
                *d = w;
                in = v - 0.6f * w;
                if (++ap_p[i] >= AP_N[i])
                    ap_p[i] = 0;
            }
#define STILL(i) y[i] = rv_d[i][rv_p[i]]
#define DRIFT(i)                                                                                                   \
    do {                                                                                                           \
        float m = rv_m[i] += mi[i], fr;                                                                            \
        int a = (int)m, p = rv_p[i] + a, p2;                                                                       \
        fr = m - (float)a;                                                                                         \
        p = p >= RV_N[i] ? p - RV_N[i] : p;                                                                        \
        p2 = p + 1 >= RV_N[i] ? 0 : p + 1;                                                                         \
        y[i] = rv_d[i][p] + (rv_d[i][p2] - rv_d[i][p]) * fr;                                                       \
    } while (0)
#define LINE(i, s)                                                                                                 \
    rv_lp[i] += ((y[i] - sum) * rg[i] - rv_lp[i]) * rd1;                                                           \
    rv_d[i][rv_p[i]] = rv_lp[i] s in;                                                                              \
    if (++rv_p[i] >= RV_N[i])                                                                                      \
        rv_p[i] = 0
            STILL(0);                            /* four still lines, four that drift: nothing in it stands still */
            STILL(1);
            STILL(2);
            STILL(3);
            DRIFT(4);
            DRIFT(5);
            DRIFT(6);
            DRIFT(7);
            sum = (y[0] + y[1] + y[2] + y[3] + y[4] + y[5] + y[6] + y[7]) * 0.25f;
            in *= 0.36f;
            LINE(0, +);
            LINE(1, -);
            LINE(2, +);
            LINE(3, -);
            LINE(4, +);
            LINE(5, -);
            LINE(6, +);
            LINE(7, -);
#undef STILL
#undef DRIFT
#undef LINE
            sum = y[0] - y[2] + y[4] - y[6];
            in = y[1] - y[3] + y[5] - y[7];
            wet_acc += (sum * sum + in * in) * room * room;
            room_g += room_d;
            l += (0.8f * sum + 0.2f * in) * room_g;   /* (not too wide: one loudspeaker must hear it too) */
            r += (0.2f * sum + 0.8f * in) * room_g;
        }
        hp_l += (l - hp_l) * hp_a;
        hp_r += (r - hp_r) * hp_a;
        l -= hp_l;
        r -= hp_r;
        vu_acc += l * l + r * r;
        x = fm_maxf(fm_fabsf(l), fm_fabsf(r)) * gain;   /* the leveller: above -6 dB only */
        lev = x > lev ? lev + (x - lev) * lv_att : lev * lv_rel;
        vol = lev > 0.5f ? 0.5f / lev : 1.0f;
        l *= gain * vol;
        r *= gain * vol;
        out[2 * j] = (int32_t)(fm_tanhf(l) * 8300000.0f);
        out[2 * j + 1] = (int32_t)(fm_tanhf(r) * 8300000.0f);
    }
    rv_hp = fm_flush(rv_hp);
    for (k = 0; k < RVN; k++)
        rv_lp[k] = fm_flush(rv_lp[k]);
}

static void clock_ms(uint32_t k)
{
    ms_rem += k * 1000u;
    en_now_ms += ms_rem / 44100u;
    ms_rem %= 44100u;
}

static void look(void)                           /* what the screen sees */
{
    int h;
    for (h = 1; h <= NH; h++) {
        float e = 1.0f / eq_h[h], k = bk[BK_KEYS].a[h] * e;
        float a = bk[BK_OVER].a[h] * fade * gsm[PT_OVER] + 1.4f * bk[BK_SHIM].a[h] * fade * gsm[PT_SHIM];
        EN_AMPK[h] = k;
        EN_AMP[h] = a * e + k;
    }
    en_f0 = g_f * g_tr;
    en_fb = bk[BK_OVER].f * g_tr;
    en_left_s = sq.turning || sq.el >= sq.len ? 0u : (uint32_t)(sq.len - sq.el);
}

void en_render(int32_t *out, uint32_t n, uint32_t gain_q12)
{
    float gain;
    drain();
    while (n) {
        uint32_t k = n > BLK ? BLK : n, j;
        int i, p, voices;
        float dt = (float)k / EN_SR, tt, width = pf(P_WIDTH), bt;
        gain = (float)gain_q12 * (1.0f / 4096.0f) * 1.9f * fm_db2lin(sq.s->trim);
        fade_t = en_playing && swap_to < 0 ? 1.0f : 0.0f;
        if (swap_to >= 0 && fade < 0.01f) {      /* a new preset: down, and its own note comes in */
            en_seed = en_rand(en_seed, 0x51u + (uint32_t)swap_to);
            load(swap_to, 1);
            swap_to = -1;
        }
        tt = fm_exp2f(((float)par[P_PITCH] + 12.0f * (float)octave) * (1.0f / 12.0f));
        drift_ph = wrap1(drift_ph + dt / 41.0f);
        tt *= 1.0f + 0.0011f * sn(drift_ph) + 0.0006f * sn(wrap1(drift_ph * 3.0f - (float)(int)(drift_ph * 3.0f)));   /* an old
                                                  * instrument's drift, two or three cents, all of it together */
        g_tr = ease(g_tr, tt, dt / 0.5f);
        if (en_playing && swap_to < 0) {         /* the clock, the events due */
            sq.el += dt;
            if ((sq.wait -= dt) <= 0.0f)
                step();
            if ((sq.sh_wait -= dt) <= 0.0f)
                shimmer_step();
            for (i = 0; i < NEV; i++)
                if (evq[i].used && (evq[i].in -= (int32_t)k) <= 0) {
                    evq[i].used = 0;
                    fire(&evq[i]);
                }
        }
        clock_ms(k);
        for (p = 0; p < PT_N; p++)
            for (j = 0; j < k; j++)
                pb[p][0][j] = pb[p][1][j] = 0.0f;
        control(dt);
        render_ground(k);
        bt = 0.04f + 0.8f * pf(P_BEATS) * pf(P_BEATS);
        bk[BK_INNER].f = g_f;
        voices = bank_render(&bk[BK_INNER], pb[PT_GROUND][0], pb[PT_GROUND][1], k, bt, width, g_tr, 0);
        voices += bank_render(&bk[BK_OVER], pb[PT_OVER][0], pb[PT_OVER][1], k, bt, width, g_tr, 1);
        voices += bank_render(&bk[BK_SHIM], pb[PT_SHIM][0], pb[PT_SHIM][1], k, bt * 1.6f, width, g_tr, 0);
        voices += bank_render(&bk[BK_KEYS], pb[PT_KEYS][0], pb[PT_KEYS][1], k, bt, width, g_tr, 1);
        render_air(k);
        for (j = 0; j < k; j++) {                /* the parts' own levels */
            pb[PT_GROUND][0][j] *= 0.155f;
            pb[PT_GROUND][1][j] *= 0.155f;
            pb[PT_OVER][0][j] *= 0.080f;
            pb[PT_OVER][1][j] *= 0.080f;
            pb[PT_SHIM][0][j] *= 0.095f;
            pb[PT_SHIM][1][j] *= 0.095f;
            pb[PT_KEYS][0][j] *= 0.080f;
            pb[PT_KEYS][1][j] *= 0.080f;
        }
        en_voices = (uint8_t)voices;
        render_mix(out, k, gain);
        look();
        vu_n += k;
        if (vu_n >= 4096u) {
            float v = fm_sqrtf(vu_acc / (float)(2u * vu_n));
            en_vu = ease(en_vu, fm_minf(v * 4.0f, 1.2f), 0.45f);
            vu_acc = 0.0f;
            vu_n = 0;
        }
        out += 2 * k;
        n -= k;
    }
}
