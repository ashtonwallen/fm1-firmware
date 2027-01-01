/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * LONG ORBIT: ashtonwallen, 2027 */
/* The instrument (orbit.h; the written music is score.h). One compilation unit, -O2. The command queue and the
 * render's shape are AMB-1's, by way of FELT PIANO, KANKYO and NIGHT FLIGHT. */
#include "orbit.h"
#include "fastmath.h"
#include "score.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")
#define NA(a) (int)(sizeof a / sizeof a[0])

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Notes", 0, 100, 50},  {"Tone", 0, 100, 45},  {"Space", 0, 100, 60},
    {"Echo", 0, 100, 40},   {"Chorus", 0, 100, 45}, {"Ring", 0, 100, 50},  {"Swell", 0, 100, 45},
    {"Speed", 40, 90, 64},  {"Width", 0, 100, 65},
    {"Lap", 0, 7, 5},       {"Keys", 0, I_N - 1, 0},
    {"Pad", MIX_OFF, 6, 0}, {"Tail", MIX_OFF, 6, 0}, {"Motif", MIX_OFF, 6, 0}, {"Deep", MIX_OFF, 6, 0},
};
const en_param_t *en_param_info(int i) { return (i >= 0 && i < P_NPARAMS) ? &PARAMS[i] : &PARAMS[0]; }
static const uint8_t LAP_MIN[8] = {20, 30, 45, 60, 90, 120, 180, 240};
int en_lap_minutes(int v) { return LAP_MIN[v < 0 ? 0 : v > 7 ? 7 : v]; }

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

static const char *const INST_NAME[I_N] = {"Glass", "Tine", "Harp", "Pluck", "Lead"};
const char *en_inst_name(int i) { return INST_NAME[(unsigned)i < I_N ? i : 0]; }

void en_param_text(int i, int v, char *buf)
{
    if (i == P_LAP) {
        int m = en_lap_minutes(v);
        if (m < 60)
            put_s(put_u(buf, (uint32_t)m), " min");
        else if (m == 90)
            put_s(buf, "1.5 h");
        else
            put_s(put_u(buf, (uint32_t)m / 60u), " h");
    } else if (i == P_KEYS)
        put_s(buf, en_inst_name(v));
    else if (i >= P_PAD && i <= P_DEEP) {
        if (v <= MIX_OFF)
            put_s(buf, "Off");
        else if (v > 0)
            put_s(put_u(put_s(buf, "+"), (uint32_t)v), " dB");
        else if (v == 0)
            put_s(buf, "0 dB");
        else
            put_s(put_u(put_s(buf, "-"), (uint32_t)-v), " dB");
    } else
        put_u(buf, (uint32_t)(v < 0 ? 0 : v));
}
float en_mix_gain(int v) { return v <= MIX_OFF ? 0.0f : fm_db2lin((float)v); }

static const char *const MODE_NAME[M_NM] = {"major", "Lydian", "minor", "Mixolydian", "Dorian"};
const char *en_mode_name(int m) { return MODE_NAME[(unsigned)m < M_NM ? m : 0]; }

/* ------------------------------------------------------------ presets --- */
/* the player's nine (Notes Tone Space, Echo Chorus Ring Swell, Speed Width) and the preset's own: its suites, its
 * orbit, the tail's patterns and what plays them, who has the theme and who answers (an instrument; the lead's voice
 * is its own), octaves for both, where the tail's ladder starts, the pad's wave, the bass pattern near the star, a
 * trim in dB */
enum { L_FLUTE, L_HORN, L_BOW, L_REED };
#define SB(s) (1u << (s))
typedef struct {
    const char *name;
    int8_t v[P_NSTYLE];
    uint16_t suites;
    float ecc;
    uint8_t arp, ti, ma, mb, lead;
    int8_t oa, ob;
    uint8_t alo, pad, bp;
    float trim;
} style_t;
static const style_t STYLES[EN_NSTYLES] = {
    /*                     Nte Ton Spc  Ech Cho Rng Swl  Spd Wid */
    {"Second Focus",     {50, 45, 60, 40, 45, 50, 45, 64, 65}, SB(S_HOME) | SB(S_LYDIAN) | SB(S_FOURTH) | SB(S_DORIC),
     0.80f, A_WAVE, I_SEQ, I_LEAD, I_GLASS, L_FLUTE, 0, 0, 57, 0, 1, 0.0f},
    {"Vis Viva",         {55, 50, 45, 45, 40, 40, 35, 78, 70}, SB(S_DORIC) | SB(S_TALL) | SB(S_PEDAL),
     0.76f, A_PEDAL, I_SEQ, I_LEAD, I_TINE, L_HORN, -1, 0, 50, 1, 2, 0.0f},
    {"Broom Star",       {45, 50, 80, 50, 35, 70, 55, 56, 80}, SB(S_LYDIAN) | SB(S_AWAY) | SB(S_OPEN),
     0.86f, A_BELLS, I_GLASS, I_GLASS, I_GLASS, L_FLUTE, 0, 1, 64, 2, 0, 0.0f},
    {"Pencil Ellipse",   {50, 50, 50, 30, 30, 60, 45, 60, 60}, SB(S_FOURTH) | SB(S_LAMENT) | SB(S_HOME),
     0.78f, A_ROLLS, I_HARP, I_LEAD, I_HARP, L_BOW, -1, 0, 57, 0, 1, 0.0f},
    {"Borrowed Gravity", {50, 55, 65, 45, 55, 45, 50, 66, 75}, SB(S_THIRDS) | SB(S_LYDIAN) | SB(S_AWAY),
     0.82f, A_THREES, I_SEQ, I_LEAD, I_GLASS, L_REED, 0, 0, 57, 1, 1, 0.0f},
    {"Dirty Snowball",   {40, 30, 70, 45, 55, 55, 65, 52, 70}, SB(S_TALL) | SB(S_PEDAL) | SB(S_DORIC),
     0.72f, A_ROCK, I_TINE, I_LEAD, I_TINE, L_HORN, -1, 0, 52, 2, 0, 0.0f},
    {"Six-Year Regular", {60, 60, 40, 35, 40, 40, 30, 84, 70}, SB(S_OPEN) | SB(S_PEDAL) | SB(S_HOME),
     0.60f, A_WAVE, I_SEQ, I_TINE, I_GLASS, L_FLUTE, 0, 0, 60, 1, 3, 0.0f},
    {"Longhaired Star",  {50, 45, 55, 35, 50, 60, 45, 62, 65}, SB(S_FOURTH) | SB(S_DORIC) | SB(S_AWAY),
     0.79f, A_ROCK, I_TINE, I_TINE, I_TINE, L_FLUTE, 0, 1, 57, 0, 1, 0.0f},
    {"Slow Fall Inward", {45, 40, 65, 30, 40, 65, 60, 54, 60}, SB(S_LAMENT) | SB(S_TALL) | SB(S_THIRDS),
     0.84f, A_THREES, I_HARP, I_LEAD, I_GLASS, L_BOW, -1, 0, 52, 0, 0, 0.0f},
    {"Orrery Crank",     {55, 55, 45, 40, 30, 50, 40, 72, 70}, SB(S_PEDAL) | SB(S_OPEN) | SB(S_LYDIAN),
     0.68f, A_PEDAL, I_HARP, I_LEAD, I_TINE, L_REED, 0, 0, 50, 3, 2, 0.0f},
    {"Sungrazer",        {55, 60, 60, 50, 50, 45, 50, 70, 80}, SB(S_TALL) | SB(S_THIRDS) | SB(S_LAMENT),
     0.90f, A_WAVE, I_SEQ, I_LEAD, I_GLASS, L_HORN, 0, 0, 57, 0, 2, 0.0f},
    {"Lamp on the Ice",  {45, 50, 60, 40, 40, 70, 50, 50, 60}, SB(S_AWAY) | SB(S_FOURTH) | SB(S_LYDIAN),
     0.77f, A_BELLS, I_TINE, I_GLASS, I_TINE, L_FLUTE, 0, 0, 60, 3, 0, 0.0f},
    {"Antitail",         {40, 48, 85, 55, 60, 60, 75, 48, 90}, SB(S_LYDIAN) | SB(S_THIRDS) | SB(S_LAMENT),
     0.83f, A_ROLLS, I_GLASS, I_LEAD, I_HARP, L_FLUTE, 0, 0, 60, 2, 0, 0.0f},
};
static const style_t *sty(int i) { return &STYLES[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return sty(i)->name; }
float en_style_ecc(int i) { return sty(i)->ecc; }
void en_style_recipe(int i, int16_t *par)
{
    int k;
    for (k = 0; k < P_NSTYLE; k++)
        par[k] = sty(i)->v[k];
}

/* the bass near the star: two bars; 0 the bass, 1 the fifth or the octave; onsets and lengths in sixteenths */
typedef struct {
    uint8_t n, w[4], at[4], len[4], v[4];
} bas_t;
static const bas_t BASSES[4] = {
    {1, {0}, {0}, {31}, {100}},
    {2, {0, 1}, {0, 24}, {22, 7}, {100, 74}},
    {4, {0, 0, 0, 1}, {0, 10, 16, 26}, {9, 5, 9, 5}, {100, 64, 90, 68}},
    {3, {0, 1, 0}, {0, 16, 28}, {15, 11, 4}, {100, 80, 62}},
};

/* What each stretch of the lap is made of: three characters a passage.
 *   the chords: m MID at half speed (four blocks)    n o NEAR's halves at half speed (four blocks each)
 *               M MID (two blocks)                   N NEAR (four blocks)
 *   the line:   - none    h the first notes, and an answer at the end    a b x MID's line: its first phrase, its
 *               second, both    t u the theme's halves    T the theme    Q the theme, an octave over it, the second
 *               line under it    c the second line
 *   the tail:   - = + less, as the distance has it, more */
static const char *const FALL_IN[] = {"m-=ma=nh=mx=oc-m-+", "mh=m-+ma=nt-mb=o-=", "n-=mx=oc=ma-m-+nt="},
                  *const FALL_OUT[] = {"mb=m-=nh-mx-o-=mh-", "nt-m-=mb-oc=mh=m--", "oc=mh=m-=mb-nh=m--"},
                  *const BRIGHT_IN[] = {"Mx=M-+Nt=Ma=N-+Nc=", "M-=Mx=Nc+Mb=Nt=M-+", "Nt=M-=Mx+N-=Nu=Mx=", "Ma=Nc=Mx=N-+Nt=M-+"},
                  *const BRIGHT_OUT[] = {"Nu=M-=Mx-Nc=Mb=N-=", "Nc=Mb=M--Nt=Mx=M-=", "Mx-N-=Nu=Mb=Nc-M-="},
                  *const CLOSE_[] = {"NT=N-+NQ=Nc+", "NQ=N-+NT=Nc+", "NT+Nc=NQ=N-+"};
/* how a start opens, by stage */
static const char *const OPEN_FALL[] = {"ma=", "mx=", "nt=", "mh=", "mx+", "nh="},
                  *const OPEN_BRIGHT[] = {"Mx=", "Nt=", "Mx+", "Ma=", "NT=", "Nt+"};
/* far out, a character a block: . nothing but the chord and the hum    s a single note    d two    l a slow high note
 * on the pad    h the theme's first notes    e a single note and a little dust after it */
static const char *const FAR_[] = {".s.d.l.s", ".h.s..d.", "s..l.s.h", ".d.s.h.l", ".l.s.d.h", "h..s.l.d"},
                  *const DRIFT[] = {"hs.dleh.", "e.hsd.le", "shl.edh.", "d.hesl.h", "le.hsd.h"};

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

/* -------------------------------------------------------------- orbit --- */
/* M = E - e sin E, by Newton from a start that always comes home (e up to 0.95) */
float en_kepler(uint32_t u, float e)
{
    float m = (float)(int32_t)(u - 0x80000000u) * (FM_TWO_PI / 4294967296.0f), x = m + (m < 0.0f ? -0.85f : 0.85f) * e;
    int i;
    for (i = 0; i < 7; i++) {
        float s = fm_sinf(x), c = fm_cosf(x), d = (x - e * s - m) / (1.0f - e * c);
        x -= d;
        if (fm_fabsf(d) < 1e-5f)
            break;
    }
    return x;
}
float en_near_of(uint32_t u, float e) { return 0.5f + 0.5f * fm_cosf(en_kepler(u, e)); }
uint32_t en_place(float near_, int out, float e)
{
    uint32_t lo = 0u, hi = 0x80000000u;
    int i;
    for (i = 0; i < 24; i++) {
        uint32_t mid = lo + (hi - lo) / 2u;
        if (en_near_of(mid, e) < near_)
            lo = mid;
        else
            hi = mid;
    }
    return out ? 0u - lo : lo;
}

/* ------------------------------------------------------------ commands --- */
enum { C_SET, C_STYLE, C_PLAY, C_SKIP, C_HOLD, C_GOTO, C_SEED_HI, C_SEED_LO, C_VISIT, C_START, C_NOTE, C_PANIC };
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
void en_skip(void) { post(C_SKIP, 0, 0); }
void en_hold(int on) { post(C_HOLD, on, 0); }
void en_goto(uint32_t u) { post(C_GOTO, 0, (int)(u >> 16)); }
void en_note(int note, int vel) { post(C_NOTE, note, vel); }
void en_panic(void) { post(C_PANIC, 0, 0); }
static void post_seed(uint32_t seed)
{
    post(C_SEED_HI, 0, (int)(seed >> 16));
    post(C_SEED_LO, 0, (int)(seed & 0xFFFFu));
}
void en_visit(uint32_t seed)
{
    post_seed(seed);
    post(C_VISIT, 0, 0);
}
void en_start(uint32_t seed, uint32_t u)
{
    post_seed(seed);
    post(C_START, 0, (int)(u >> 16));
}

/* -------------------------------------------------------------- state --- */
volatile uint8_t en_playing, en_holding, en_fading, en_stage, en_out, en_key, en_mode, en_bpm = 60, en_voices;
volatile uint32_t en_lap_no, en_seed_base = 0x4F524254u, en_u, en_lap_ms = 7200000u;
volatile float en_ecc = 0.8f, en_near, en_vu_l, en_vu_r, en_tail;
volatile uint16_t en_chord_pcs;
volatile uint32_t en_now_ms, en_notes_played, en_met, en_lifts;
volatile en_planet_t EN_PLANET[EN_NPLANET];
volatile en_spark_t EN_SPARK[EN_NSPARK];
volatile uint32_t en_spark_w;
#ifdef EN_HOST
void (*en_dbg_note)(int block, int tick, int note, float vel, int src, int inst, int dur);
void (*en_dbg_chord)(int block, int tick, uint16_t pcs, const int8_t *vc, int nvc, int bass);
void (*en_dbg_block)(int block, int stage, int out, const char *what, float near_, int key);
#endif

static int16_t par[P_NPARAMS];
static int style_i;
static uint32_t rng = 0x9E3779B9u, nrng = 0x2545F491u, trng = 1u;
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
static float trand(void) { return (float)(xs(&trng) >> 8) * (1.0f / 16777216.0f); }   /* the lap's own */
static int tirand(int n) { return n > 0 ? (int)((xs(&trng) >> 8) % (uint32_t)n) : 0; }
static inline float noise(void) { return (float)(int32_t)xs(&nrng) * (1.0f / 2147483648.0f); }
static float pf(int p) { return (float)par[p] * 0.01f; }

#define SN 1024
#define NWAVE 5
static float SINT[SN + 1];
static float WAVES[NWAVE][SN + 1] EN_POOL;       /* a soft saw, a pulse, a hollow (odd) one, a pipe, an organ of glass */
static inline __attribute__((always_inline)) float tbl(const float *T, float ph)
{
    float x = (ph + 8.0f) * (float)SN;
    int32_t i = (int32_t)x;
    float f = x - (float)i;
    i &= SN - 1;
    return T[i] + (T[i + 1] - T[i]) * f;
}
#define sn(ph) tbl(SINT, (ph))
/* the same with the phase a whole number, a turn 2^32: what runs all the time uses this (it wraps by itself) */
static inline __attribute__((always_inline)) float tbu(const float *T, uint32_t ph)
{
    uint32_t i = ph >> 22;
    return T[i] + (T[i + 1] - T[i]) * ((float)(int32_t)(ph & 0x3FFFFFu) * (1.0f / 4194304.0f));
}
static inline uint32_t turns(float x) { return (uint32_t)(int32_t)(x * 2147483648.0f) * 2u; }   /* -1 .. 1 */
static inline float wrap1(float p) { return p >= 1.0f ? p - 1.0f : p; }
static inline float mtof(float n) { return 440.0f * fm_exp2f((n - 69.0f) * (1.0f / 12.0f)); }
static inline float tau(float sec) { return fm_expf(-1.0f / (sec * EN_SR)); }
static inline float onepole(float fc) { return 1.0f - fm_expf(-FM_TWO_PI * fc / EN_SR); }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static int in_rng(int pcl, int lo) { return lo + ((pcl - lo) % 12 + 12) % 12; }   /* a pitch class in lo .. lo+11 */

static void spark(int part, int note, float vel, int who)
{
    volatile en_spark_t *s = &EN_SPARK[en_spark_w % EN_NSPARK];
    s->ms = en_now_ms ? en_now_ms : 1u;
    s->note = (uint8_t)note;
    s->vel = (uint8_t)(fm_clampf(vel, 0.0f, 1.0f) * 127.0f);
    s->part = (uint8_t)part;
    s->who = (uint8_t)who;
    BARRIER();
    en_spark_w = en_spark_w + 1u;
}

/* ------------------------------------------------------------- voices --- */
/* a struck or plucked note. GLASS and TINE: up to NM modes, each a two-pole resonator ringing down from a sine's start
 * (the tine with one FM pair as well, its index falling: bright, then round). HARP and SEQ: a wave through two
 * one-pole low-passes that close after the pluck */
#define NV 16
#define NM 4
#define BLK 256
typedef struct {
    float y1[NM], y2[NM], c[NM], r2[NM], lvl[NM], rb[NM];
    uint32_t ph, inc;
    float ix, ix_d, ix_f, amp, amp_d;
    float l1, l2, ax, axd, ae;
    float env, env_t, env_k, rel_k, gl, gr;
    int32_t gate;                                /* samples the note is held; < 0 held by the player; 0 let go */
    uint32_t cnt;
    uint8_t on, nm, inst, part, note, damped, player;
} v_t;
static v_t vv[NV];
static float vb[BLK];
static const float IGAIN[I_N] = {0.25f, 0.34f, 0.50f, 0.80f, 1.0f};
static const uint8_t I_LO[I_N] = {55, 45, 43, 43, 45}, I_HI[I_N] = {98, 91, 93, 91, 90};

/* the lead: a mono synth, two of them (the lap's own, the keys'): two waves a hair apart through a low-pass that opens
 * with the note, a vibrato that comes late, a glide when the notes join, breath in some */
typedef struct {
    float p1, p2, inc, inc_t, env, amp, fe, lo, bd, vph, vd, vt;
    int32_t gate;
    uint8_t on, note;
} ld_t;
static ld_t ld[2];
typedef struct {
    uint8_t w;
    float det, two, att, rel, vib, rate, late, mul, env, air, g;      /* two: how much of the second wave */
} lp_t;
static const lp_t LEADS[4] = {
    {3, 0.0008f, 0.14f, 0.085f, 0.26f, 0.0042f, 4.8f, 0.55f, 4.0f, 1.5f, 0.045f, 0.120f},    /* flute */
    {0, 0.0019f, 0.45f, 0.110f, 0.32f, 0.0030f, 4.5f, 0.80f, 1.3f, 1.7f, 0.0f, 0.130f},      /* horn */
    {0, 0.0016f, 0.40f, 0.170f, 0.42f, 0.0050f, 5.2f, 0.50f, 2.4f, 1.5f, 0.012f, 0.130f},    /* bow */
    {2, 0.0014f, 0.30f, 0.120f, 0.32f, 0.0040f, 4.7f, 0.70f, 2.6f, 1.6f, 0.010f, 0.115f},    /* reed */
};

static void damp(v_t *v, float k)
{
    v->env_t = 0.0f;
    v->env_k = k;
    v->damped = 1;
}
static void add_mode(v_t *v, float fn, float amp, float t60)
{
    float r, w, s;
    int m = v->nm;
    if (m >= NM || fn > 9500.0f || amp < 1e-5f)
        return;
    r = fm_expf(-6.9078f / (t60 * EN_SR));
    w = FM_TWO_PI * fn / EN_SR;
    s = fm_sinf(w * 0.5f);
    v->c[m] = 2.0f * r * (1.0f - 2.0f * s * s);
    v->r2[m] = r * r;
    v->y1[m] = amp * fm_sinf(w);
    v->y2[m] = 0.0f;
    v->lvl[m] = amp;
    v->rb[m] = fm_expf(-6.9078f * (float)BLK / (t60 * EN_SR));
    v->nm = (uint8_t)(m + 1);
}

static void lead_on(ld_t *l, int note, float vel, int32_t gate)
{
    int joined = l->on && l->gate != 0;
    l->inc_t = mtof((float)note) / EN_SR;
    if (!joined) {
        if (!l->on)
            l->lo = l->bd = 0.0f;
        if (!l->on || l->env < 0.15f)
            l->inc = l->inc_t;
        l->vd = l->vt = 0.0f;
        l->fe = 0.0f;
    } else {
        l->vd *= 0.35f;
        l->vt = 0.0f;
        l->fe *= 0.55f;
    }
    l->amp = 0.25f + 0.75f * vel;
    l->gate = gate;
    l->note = (uint8_t)note;
    l->on = 1;
}

static float open_, open_t;                      /* how open the sound is: with the distance */

static void key_on(int note, float vel, int32_t gate, int inst, int part, float pan, int who)
{
    v_t *v = 0;
    int i;
    float f0, tone = pf(P_TONE), ring = pf(P_RING), a, lowest = 1e9f, w = pf(P_WIDTH), rk = 0.5f + ring;
    if ((unsigned)inst >= I_N)
        inst = I_GLASS;
    while (note < I_LO[inst])
        note += 12;
    while (note > I_HI[inst])
        note -= 12;
    vel = fm_clampf(vel, 0.02f, 1.0f);
    en_notes_played++;
    spark(part, note, vel, who);
    if (inst == I_LEAD) {
        lead_on(&ld[part == PT_KEYS], note, vel, gate);
        return;
    }
    for (i = 0; i < NV; i++)                     /* the same note struck again: the old sound let go, quickly */
        if (vv[i].on && vv[i].note == note && vv[i].inst == inst && !vv[i].damped)
            damp(&vv[i], 1.0f - tau(0.03f));
    for (i = 0; i < NV; i++)
        if (!vv[i].on) {
            v = &vv[i];
            break;
        }
    if (!v)                                      /* else the quietest (let go ones first) */
        for (i = 0; i < NV; i++) {
            float l = (vv[i].nm ? vv[i].lvl[0] : 0.0f);
            l = fm_maxf(l, vv[i].amp) * vv[i].env * (vv[i].gate == 0 ? 0.5f : 1.0f) * (vv[i].player ? 4.0f : 1.0f) *
                (vv[i].part == PT_MOTIF ? 2.0f : 1.0f);
            if (l < lowest) {
                lowest = l;
                v = &vv[i];
            }
        }
    f0 = mtof((float)note);
    a = 0.05f + 0.95f * fm_powf(vel, 1.4f);
    v->nm = 0;
    v->amp = 0.0f;
    v->amp_d = 1.0f;
    v->ix = v->ix_f = 0.0f;
    v->ix_d = 1.0f;
    v->env = 0.0f;
    v->env_t = 1.0f;
    v->rel_k = 0.0f;
    v->ph = 0u;
    v->l1 = v->l2 = 0.0f;
    v->inc = turns(f0 / EN_SR);
    if (inst == I_TINE) {
        float t1 = fm_clampf(7.0f * fm_exp2f(-((float)note - 57.0f) * (1.0f / 20.0f)), 1.6f, 10.0f) * rk;
        v->ix = (0.04f + 0.17f * tone) * (0.3f + 0.7f * vel);      /* (turns) */
        v->ix_f = 0.03f + 0.03f * tone;
        v->ix_d = tau(0.42f);
        v->amp = a;
        v->amp_d = fm_expf(-6.9078f / (t1 * EN_SR));
        add_mode(v, f0 * 4.0f, a * 0.085f * (0.4f + 0.6f * vel), 0.9f);
        add_mode(v, f0 * 7.01f, a * 0.050f * (0.3f + 0.7f * vel), 0.42f);
        v->env_k = 1.0f - tau(0.0025f);
        v->rel_k = 1.0f - tau(0.16f + 0.5f * ring);
    } else if (inst == I_GLASS) {
        float tl = fm_clampf(fm_exp2f(-((float)note - 72.0f) * (1.0f / 24.0f)), 0.5f, 1.7f) * rk;
        add_mode(v, f0, a, 5.2f * tl);
        add_mode(v, f0 * 2.004f, a * 0.30f, 3.0f * tl);
        add_mode(v, f0 * 4.02f, a * (0.06f + 0.14f * tone), 1.2f * tl);
        add_mode(v, f0 * 6.71f, a * (0.02f + 0.06f * tone) * (0.4f + 0.6f * vel), 0.45f * tl);
        v->env_k = 1.0f - tau(0.005f);
    } else {
        float hp = inst == I_HARP, t1, f1, f2;
        t1 = fm_clampf(fm_exp2f(-((float)note - 60.0f) * (1.0f / 22.0f)), 0.35f, 1.9f) * rk * (hp > 0.5f ? 3.6f : 2.1f);
        f1 = f0 * (hp > 0.5f ? 3.0f + 7.0f * tone : 1.6f + 4.5f * tone) * (0.45f + 0.75f * vel) * (0.65f + 1.0f * open_);
        f2 = f0 * (hp > 0.5f ? 1.15f : 0.85f) + 60.0f;
        v->amp = a;
        v->amp_d = fm_expf(-6.9078f / (t1 * EN_SR));
        v->ae = onepole(fm_minf(f2, 5000.0f));
        v->ax = fm_maxf(onepole(fm_minf(f1 + 250.0f, 8000.0f)) - v->ae, 0.0f);
        v->axd = tau((hp > 0.5f ? 0.16f : 0.11f) * (0.6f + 0.8f * ring));
        v->env_k = 1.0f - tau(hp > 0.5f ? 0.0012f : 0.0032f);
        v->rel_k = 0.0f;
    }
    pan = fm_clampf(pan, -1.0f, 1.0f) * w;
    v->gl = IGAIN[inst] * (1.0f - 0.8f * pan);
    v->gr = IGAIN[inst] * (1.0f + 0.8f * pan);
    v->gate = gate;
    v->note = (uint8_t)note;
    v->inst = (uint8_t)inst;
    v->part = (uint8_t)part;
    v->on = 1;
    v->player = (uint8_t)(part == PT_KEYS);
    v->damped = 0;
    v->cnt = 0;
}
static void key_up(v_t *v)
{
    v->gate = 0;
    if (v->rel_k > 0.0f && !v->damped)
        damp(v, v->rel_k);
}
static void key_off_player(int note)
{
    int i;
    for (i = 0; i < NV; i++)
        if (vv[i].on && vv[i].player && vv[i].gate < 0 && (vv[i].note % 12) == (note % 12))
            key_up(&vv[i]);
    if (ld[1].on && ld[1].gate < 0 && (ld[1].note % 12) == (note % 12))
        ld[1].gate = 0;
}

/* --------------------------------------------------------------- pads --- */
/* a pad note: two waves a few cents apart, one to each side, swelling in and out (the envelope squared: a slow start),
 * each note's level drifting on its own so the chord's inside always moves, through a low-pass that breathes, opens
 * with the distance and swells a little at each chord */
#define NPV 15
typedef struct {
    uint32_t p1, p2, i1, i2;
    float env, env_t, env_k, lv, sh, shi, was, pan;
    int32_t gate;                                /* a line's note: samples left (0: a chord's note) */
    uint8_t on, note, line;
} pd_t;
static pd_t pdv[NPV];
static int pad_type;
static float pf_l[2], pf_b[2], pf_ph, pf_e, pf_et;   /* the filter (left, right), its breathing, its swell */
/* the bass: mono */
static struct {
    float ph, inc, inc_t, env, amp, amp_t, lo;
    int32_t gate;
} bs;

static pd_t *pad_on(int note, float lv, float att)
{
    pd_t *p = 0;
    int i;
    float best = 1e9f, inc = mtof((float)note) / EN_SR;
    for (i = 0; i < NPV; i++)
        if (!pdv[i].on) {
            p = &pdv[i];
            break;
        }
    if (!p)
        for (i = 0; i < NPV; i++)
            if (pdv[i].env_t == 0.0f && pdv[i].env < best) {
                best = pdv[i].env;
                p = &pdv[i];
            }
    if (!p)
        return 0;
    p->on = 1;
    p->line = 0;
    p->gate = 0;
    p->note = (uint8_t)note;
    p->i1 = turns(inc * 1.0017f);
    p->i2 = turns(inc * 0.9981f);
    p->p1 = xs(&rng);
    p->p2 = xs(&rng);
    p->env = 0.0f;
    p->env_t = 1.0f;
    p->env_k = 1.0f - tau(att);
    p->lv = lv;
    p->sh = frand();
    p->shi = 0.055f + 0.075f * frand();
    p->was = -1.0f;
    p->pan = 0.55f * (float)((note * 5) % 7 - 3) * (1.0f / 3.0f);
    return p;
}
static void pad_line(int note, int32_t gate, float vel)     /* a slow note over the chord */
{
    pd_t *p = pad_on(note, vel, 1.1f);
    if (p) {
        p->line = 1;
        p->gate = gate;
        p->pan *= 0.4f;
    }
}
static void pad_off(pd_t *p, float rel)
{
    float k = 1.0f - tau(rel);
    if (!p->on || (p->env_t == 0.0f && p->env_k >= k))   /* (letting go already, as fast or faster) */
        return;
    p->env_t = 0.0f;
    p->env_k = k;
}
static void pads_release(float rel, int lines)
{
    int i;
    for (i = 0; i < NPV; i++)
        if (lines || !pdv[i].line)
            pad_off(&pdv[i], rel);
}
/* a new chord: notes kept that stay, the others let go, the new ones in. From the fifth on they are the top ones'
 * octaves, soft, only near the star */
static void pad_chord(const int8_t *vc, int n, float att)
{
    int i, k;
    for (i = 0; i < NPV; i++) {
        pd_t *p = &pdv[i];
        int keep = 0;
        if (!p->on || p->env_t == 0.0f || p->line)
            continue;
        for (k = 0; k < n; k++)
            keep |= p->note == vc[k];
        if (!keep)
            pad_off(p, att * 0.95f);
    }
    for (k = 0; k < n; k++) {
        int have = 0;
        for (i = 0; i < NPV; i++)
            have |= pdv[i].on && !pdv[i].line && pdv[i].env_t > 0.0f && pdv[i].note == vc[k];
        if (!have)
            pad_on(vc[k], k >= 4 ? 0.34f : 1.0f, k >= 4 ? att * 1.8f : att);
    }
    pf_et = 1.0f;
}

/* -------------------------------------------------------------- spaces --- */
/* the space: six long delay lines, a Householder mix, damped; three diffusers before */
#define RVN 6
#define RV0 2687
#define RV1 3163
#define RV2 3697
#define RV3 4271
#define RV4 4931
#define RV5 5623
#define AP0 241
#define AP1 389
#define AP2 557
static float rv_buf[RV0 + RV1 + RV2 + RV3 + RV4 + RV5 + AP0 + AP1 + AP2] EN_POOL;
static float *rv_d[RVN], *ap_d[3];
static const int RV_N[RVN] = {RV0, RV1, RV2, RV3, RV4, RV5}, AP_N[3] = {AP0, AP1, AP2};
static int rv_p[RVN], ap_p[3];
static float rv_lp[RVN], rv_hp;
/* the chorus: a short line, two taps swaying in quadrature, a faster shiver on top (an old string machine's) */
#define CH_N 1024
static float ch_buf[CH_N] EN_POOL;
static int ch_w;
static float ch_ph, ch_ph2;
/* the echo: ping-pong, 16-bit, up to 0.74 s */
#define EC_N 32768
static int16_t ec_bl[EC_N] EN_POOL, ec_br[EC_N] EN_POOL;
static int ec_w;
static float ec_lpl, ec_lpr, ec_len = 20000.0f, ec_len_t = 20000.0f;

/* -------------------------------------------------------- the sequence --- */
#define NEV 260
enum { E_KEY, E_CHORD, E_BASS, E_LINE, E_PADOFF, E_BLOCK };
typedef struct {
    int32_t tick, dur;
    float vel, pan;
    uint16_t pcs;
    uint8_t type, note, used, root, inst, part, nvc, who;
    int8_t vc[6];
} ev_t;
static ev_t evq[NEV];

#define SIXT (EN_TPB / 4)                        /* a sixteenth, in ticks */
#define EIGHTH (EN_TPB / 2)
#define HALF (EN_BLOCK / 2)                      /* two bars: a chord near the star */

static struct {
    const style_t *s;
    const suite_t *su;
    int t, lifted;                               /* the tonic (MIDI, the octave below middle C's); gone up yet */
    uint32_t lap, seed;                          /* the lap the blocks are in; its seed */
    int nsu, sui[NSUITE], suk;                   /* the preset's suites in this start's order; the one now */
    int base[2], lo, hi;                         /* both tunes' zero (the theme, its answer); the written range */
    /* the passage */
    char harm, line, what[5];
    int adj, pb, pn, turn;                       /* the tail's more or less; its block, its blocks; the one that lifts */
    int stage, out, was;                         /* the block's; the last passage's (stage + 8 x out) */
    const char *sc;                              /* the script running, and where in it */
    int sk;
    int fc, fb;                                  /* far out: the chord, its blocks */
    const char *fs;
    int fk;
    int lines, slots;                            /* lines so far (who plays), tail slots so far (which pattern) */
    /* the block's two halves */
    const chd_t *ch[2];
    chd_t sus;                                   /* the chord that leads to the new key */
    int8_t vc[2][4];
    int nv[2], bass[2];
    uint16_t pcs[2];
    uint8_t met[EN_NPLANET];                     /* each planet's phrase: 0 to come, 1 begun, 2 played, 3 done */
    int32_t t0;                                  /* the block's tick */
    int cb;                                      /* blocks written */
    float near_, du, spt;                        /* the block's: how near; how far along the lap it goes; its tempo */
    int first;
} pc;
static uint32_t lap_hi, lap_lo, lap_count, inc_hi, inc_lo;   /* the place on the lap, 2^-64 turns; a millisecond's worth */
static int32_t pos_i;                            /* the clock: ticks, and the part of one */
static float pos_f, spt = 1500.0f;               /* samples a tick */

static ev_t *sched(int type, int32_t t)          /* an event, t ticks into the block */
{
    int i;
    for (i = 0; i < NEV; i++)
        if (!evq[i].used) {
            evq[i].used = 1;
            evq[i].type = (uint8_t)type;
            evq[i].tick = pc.t0 + t;
            evq[i].who = 0;
            return &evq[i];
        }
    return 0;
}

/* a note written */
static void note_at(int32_t t, int note, float vel, int32_t len, int inst, int part, float pan, int who, char src)
{
    ev_t *e;
    while (note > I_HI[inst])
        note -= 12;
    while (note < I_LO[inst])
        note += 12;
    if (t > 0 && inst != I_LEAD)
        t += (int32_t)((frand() * 2.0f - 1.0f) * 5.0f);
#ifdef EN_HOST
    if (en_dbg_note)
        en_dbg_note(pc.cb, (int)t, note, vel, src, inst, (int)len);
#endif
    (void)src;
    e = sched(E_KEY, t);
    if (!e)
        return;
    e->note = (uint8_t)note;
    e->vel = vel;
    e->dur = len;
    e->inst = (uint8_t)inst;
    e->part = (uint8_t)part;
    e->pan = pan;
    e->who = (uint8_t)who;
}
static void line_at(int32_t t, int note, float vel, int32_t len, char src)     /* a slow note on the pad */
{
    ev_t *e;
#ifdef EN_HOST
    if (en_dbg_note)
        en_dbg_note(pc.cb, (int)t, note, vel, src, I_N, (int)len);
#endif
    (void)src;
    e = sched(E_LINE, t);
    if (!e)
        return;
    e->note = (uint8_t)note;
    e->vel = vel;
    e->dur = len;
}
static void bass_at(int32_t t, int note, float vel, int32_t len)
{
    ev_t *e = sched(E_BASS, t);
#ifdef EN_HOST
    if (en_dbg_note)
        en_dbg_note(pc.cb, (int)t, note, vel, 'B', I_N + 1, (int)len);
#endif
    if (!e)
        return;
    e->note = (uint8_t)note;
    e->vel = vel;
    e->dur = len;
}

/* ---------------------------------------------------------------- lap --- */
static void lap_rate(void)
{
    uint32_t ms = (uint32_t)en_lap_minutes(par[P_LAP]) * 60000u;
    float x = 4294967296.0f / (float)ms;
    inc_hi = (uint32_t)x;
    inc_lo = (uint32_t)((x - (float)inc_hi) * 4294967040.0f);
    en_lap_ms = ms;
}
static void lap_tick(void)                       /* a millisecond of it */
{
    uint32_t lo = lap_lo + inc_lo, hi = lap_hi + inc_hi + (lo < lap_lo);
    if (hi < lap_hi)
        lap_count++;
    lap_lo = lo;
    lap_hi = hi;
}
static float ms_turns(float ms) { return ms / (float)en_lap_ms; }

/* both tunes' zero: the written line down whole octaves until it fits its instrument, as high as it will be after the
 * key has gone up (so the lift is heard as one) */
static void bases(void)
{
    int k, i, top;
    pc.lo = 99, pc.hi = 0;
    for (i = 0; i < NT_MAX && pc.su->theme[i].len; i++) {
        pc.lo = pc.su->theme[i].p < pc.lo ? pc.su->theme[i].p : pc.lo;
        pc.hi = pc.su->theme[i].p > pc.hi ? pc.su->theme[i].p : pc.hi;
    }
    top = pc.hi + pc.su->lift;
    for (k = 0; k < 2; k++) {
        int inst = k ? pc.s->mb : pc.s->ma, b = pc.t - (pc.lifted ? pc.su->lift : 0) + 12 * (k ? pc.s->ob : pc.s->oa);
        while (b + top > I_HI[inst])
            b -= 12;
        while (b + pc.lo < 54 && b + 12 + top <= I_HI[inst])     /* (over the pad, not in it) */
            b += 12;
        pc.base[k] = b;
    }
}

/* the planets: how near each is met, from the inside out; in, out, in, ... by the lap's toss. The phrase each has is
 * its own for the whole start */
static void planets(void)
{
    static const float N[EN_NPLANET] = {0.90f, 0.73f, 0.55f, 0.37f, 0.20f, 0.085f};
    static const uint8_t SZ[EN_NPLANET] = {1, 2, 2, 4, 3, 2};
    float e = pc.s->ecc, b = fm_sqrtf(1.0f - e * e);
    int i, toss = tirand(2);
    for (i = 0; i < EN_NPLANET; i++) {
        volatile en_planet_t *p = &EN_PLANET[i];
        float n = N[i] + 0.03f * (2.0f * trand() - 1.0f) * (i == EN_NPLANET - 1 ? 0.4f : 1.0f), x, r;
        uint32_t u = en_place(n, (i + toss) & 1, e);
        x = en_kepler(u, e);
        r = 1.0f - e * fm_cosf(x);
        p->r = r;
        p->u = u;
        p->mx = (fm_cosf(x) - e) / r;
        p->my = b * fm_sinf(x) / r;
        p->size = SZ[i];
        p->kind = (uint8_t)(en_rand(en_seed_base, 900u) + (uint32_t)i * 3u) % NPHRASE;
        pc.met[i] = 0;
    }
}

/* a new lap: the next suite, in a key near the last one's */
static void new_lap(int cold)
{
    static const int8_t NEAR_KEYS[] = {5, 7, 9, 3, 4, 8};  /* (both tonics hum together for a while) */
    int i, k, lo = 45, hi, old = pc.t;
    pc.lap = lap_count;
    pc.seed = en_rand(en_seed_base ^ (uint32_t)style_i * 7919u, en_lap_no + 1u);
    trng = pc.seed;
    for (i = 0; i < 4; i++)
        xs(&trng);
    en_lap_no = en_lap_no + 1u;
    pc.suk = (pc.suk + 1) % pc.nsu;
    pc.su = &SUITES[pc.sui[pc.suk]];
    hi = 53 - pc.su->lift;
    pc.t = lo + tirand(hi - lo + 1);
    if (!cold)
        for (i = 0, k = tirand(NA(NEAR_KEYS)), old %= 12; i <= NA(NEAR_KEYS); i++) {     /* (none in reach: the same key) */
            int t = in_rng(old + (i < NA(NEAR_KEYS) ? NEAR_KEYS[(i + k) % NA(NEAR_KEYS)] : 0), lo);
            if (t <= hi) {
                pc.t = t;
                break;
            }
        }
    pc.lifted = 0;
    pc.lines = tirand(3);
    pc.slots = 0;
    pc.was = -1;
    pc.fc = tirand(2) * 2;
    bases();
    planets();
    en_mode = pc.su->mode;
}

/* --------------------------------------------------------- the passage --- */
static int stage_of(float n) { return n < 0.05f ? ST_FAR : n < 0.22f ? ST_DRIFT : n < 0.45f ? ST_FALL : n < 0.85f ? ST_BRIGHT : ST_CLOSE; }
static void token(const char *t)
{
    static const char ALL[] = "mnoMN";
    static const uint8_t BL[] = {4, 4, 4, 2, 4};
    int i;
    for (i = 0; ALL[i] && ALL[i] != t[0]; i++)
        ;
    pc.harm = t[0];
    pc.line = t[1];
    pc.adj = t[2] == '+' ? 1 : t[2] == '-' ? -1 : 0;
    pc.pn = BL[i];
    for (i = 0; i < 3; i++)
        pc.what[i] = t[i];
    pc.what[3] = 0;
}
#define PICK(a) ((a)[tirand(NA(a))])
static void passage(float turns_)                /* the next one; turns_: the place the block starts, 0..1 */
{
    int st = pc.stage, key = st + 8 * pc.out;
    pc.pb = 0;
    pc.turn = 0;
    if (st <= ST_DRIFT) {
        int two = pc.near_ < 0.12f;
        if (pc.was != key || !pc.fs[pc.fk]) {
            pc.fs = st == ST_FAR ? PICK(FAR_) : PICK(DRIFT);
            pc.fk = 0;
            if (pc.first)
                pc.fk = pc.fs[0] == '.';
        }
        if (pc.was >= 0 && (pc.was & 7) <= ST_DRIFT)
            pc.fc = (pc.fc + 1) & 3;
        pc.harm = 'F';
        pc.line = '-';
        pc.adj = 0;
        pc.pn = two ? 2 : 1;
        pc.was = key;
        return;
    }
    if (st >= ST_BRIGHT && !pc.lifted && !pc.out && !en_holding && turns_ + 4.0f * pc.du >= 0.5f) {
        token("NT=");                            /* the one that goes over the closest point: it ends in the new key */
        pc.turn = 1;
        pc.what[3] = '^';
        pc.what[4] = 0;
        pc.was = ST_CLOSE;
        pc.sc = CLOSE_[1];
        pc.sk = 0;
        return;
    }
    if (pc.was != key && !(pc.was >= 0 && (pc.was & 7) == ST_CLOSE && st == ST_CLOSE)) {
        pc.sc = st == ST_FALL ? (pc.out ? PICK(FALL_OUT) : PICK(FALL_IN))
                : st == ST_BRIGHT ? (pc.out ? PICK(BRIGHT_OUT) : PICK(BRIGHT_IN)) : CLOSE_[tirand(2) * 2];
        pc.sk = 0;
        if (pc.first) {
            token(st == ST_FALL ? PICK(OPEN_FALL) : st == ST_BRIGHT ? PICK(OPEN_BRIGHT) : "NT=");
            pc.was = key;
            return;
        }
    }
    pc.was = key;
    if (!pc.sc[pc.sk]) {                         /* run through: another */
        const char *o = pc.sc;
        int i;
        for (i = 0; i < 4 && pc.sc == o; i++)
            pc.sc = st == ST_FALL ? (pc.out ? PICK(FALL_OUT) : PICK(FALL_IN))
                    : st == ST_BRIGHT ? (pc.out ? PICK(BRIGHT_OUT) : PICK(BRIGHT_IN)) : PICK(CLOSE_);
        pc.sk = 0;
    }
    token(pc.sc + pc.sk);
    pc.sk += 3;
}

/* ------------------------------------------------------------- phrases --- */
static int clash(uint16_t pcs, int note)         /* a semitone over a note of the chord, and not one of its own */
{
    int p = note % 12;
    return !(pcs >> p & 1u) && (pcs >> ((p + 11) % 12) & 1u);
}
/* the chord as a ladder from lo up. Two of its notes a semitone apart would ring on into each other: one goes (the
 * root, which the bass has; else the ninth; else the fifth) */
static int ladder(int h, int lo, int *out, int max)
{
    uint16_t pcs = pc.pcs[h];
    int i, n = 0, root = (pc.t + pc.ch[h]->root) % 12;
    for (i = 0; i < 12; i++)
        if ((pcs >> i & 1u) && (pcs >> ((i + 1) % 12) & 1u)) {
            int a = i, b = (i + 1) % 12, x = a == root || b == root ? root
                                             : a == (root + 2) % 12 || b == (root + 2) % 12 ? (root + 2) % 12 : (root + 7) % 12;
            pcs &= (uint16_t)~(1u << x);
        }
    for (i = lo; n < max; i++)
        if (pcs >> (i % 12) & 1u)
            out[n++] = i;
    return n;
}

/* part of a written line: what of it falls in this block. k: eighths it takes for each written one; from, to: which of
 * it is played (eighths as written); who: 0 the theme's player, 1 the other */
static void tune(const nt_t *t, int k, int from, int to, int who, int up, float vel, char src)
{
    int i, a = pc.pb * 32 / k, b = (pc.pb + 1) * 32 / k, inst = who ? pc.s->mb : pc.s->ma;
    int base = pc.base[who] + (pc.lifted ? pc.su->lift : 0) + 12 * up, cut = pc.turn && t == pc.su->theme ? 112 : 999;
    float pan = who ? 0.35f : -0.08f;
    while (base + pc.hi > I_HI[inst])
        base -= 12;
    for (i = 0; i < NT_MAX && t[i].len; i++) {
        int at = t[i].at, len = t[i].len, p = t[i].p, join = i + 1 < NT_MAX && t[i + 1].len && t[i + 1].at == at + len;
        float v;
        if (at >= cut) {                         /* the turn: into the new key on its second */
            if (i && t[i - 1].at >= cut)
                break;
            at = 112, len = 12, join = 0;
            p = 26 + pc.su->lift;
        }
        if (at < from || at >= to || at < a || at >= b)
            continue;
        v = vel * (0.84f + 0.16f * (float)(p - pc.lo) / (float)(pc.hi - pc.lo + 1)) * (len >= 7 ? 1.0f : 0.93f);
        note_at((at - a) * k * EIGHTH, base + p, v, len * k * EIGHTH + (join ? 24 : -40), inst, PT_MOTIF, pan, 0, src);
    }
}
static void second_line(float vel)               /* the slow line: a note a chord */
{
    int i, h, two = pc.harm == 'N';
    for (h = 0; h <= two; h++) {
        i = two ? pc.pb * 2 + h : pc.harm == 'o' ? 4 + pc.pb : pc.pb;
        if (pc.turn && i == 7)
            continue;
        line_at(h * HALF, pc.t + pc.su->ctr[i], vel, two ? HALF - EN_TPB : EN_BLOCK - 2 * EN_TPB, '2');
    }
}
static void line(void)
{
    const nt_t *m = pc.su->line, *th = pc.su->theme;
    int slow = pc.harm == 'm' || pc.harm == 'n' || pc.harm == 'o', k = slow ? 2 : 1, half = pc.harm == 'o' ? 64 : 0;
    int w = pc.lines % 3, a = w == 2, b = w > 0 && w != 2;   /* who has it: one, the first then the other, the other way */
    float v = pc.stage == ST_FALL ? 0.46f : pc.stage == ST_BRIGHT ? 0.52f : 0.60f;
    if (pc.out)
        v *= 0.90f;
    switch (pc.line) {
    case 'h':
        if (slow && half == 0 && pc.pb == 0)
            tune(pc.harm == 'm' ? m : th, k, 0, 16, a, 0, v * 0.92f, 'h');
        if (pc.harm == 'm' && pc.pb == 3)
            tune(m, k, 48, 64, !a, 0, v * 0.72f, 'r');
        if (pc.harm == 'n' && pc.pb == 3)
            tune(th, k, 48, 64, !a, 0, v * 0.72f, 'r');
        break;
    case 'a': tune(m, k, 0, 32, a, 0, v, 'a'); break;
    case 'b': tune(m, k, 32, 64, a, 0, v, 'b'); break;
    case 'x':
        tune(m, k, 0, 32, a, 0, v, 'a');
        tune(m, k, 32, 64, b, 0, v, 'b');
        break;
    case 't':
        if (pc.harm == 'n')
            tune(th, 2, 0, 64, a, 0, v, 't');
        else if (pc.harm == 'N')
            tune(th, 1, 0, 64, a, 0, v, 't');
        break;
    case 'u':
        if (pc.harm == 'N')
            tune(th, 1, 64, 128, a, 0, v, 'u');
        break;
    case 'T': tune(th, 1, 0, 128, 0, 0, v, 'T'); break;
    case 'Q': {                                  /* the long notes again an octave up, on the other */
        int i, top = pc.hi + pc.su->lift, base = pc.base[1] + (pc.lifted ? pc.su->lift : 0);
        tune(th, 1, 0, 128, 0, 0, v, 'Q');
        if (base + 12 + top - (pc.lifted ? 0 : pc.su->lift) <= I_HI[pc.s->mb] + 2)
            base += 12;
        for (i = 0; i < NT_MAX && th[i].len; i++)
            if (th[i].len >= 7 && th[i].at >= pc.pb * 32 && th[i].at < (pc.pb + 1) * 32)
                note_at((th[i].at - pc.pb * 32 + 2) * EIGHTH, base + th[i].p, v * 0.42f, 6 * EIGHTH, pc.s->mb, PT_MOTIF,
                        0.45f, 0, '8');
        second_line(0.42f);
        break;
    }
    case 'c': second_line(0.52f); break;
    default: break;
    }
}

/* the tail: a half-block's broken chord. How thick it is comes from the distance, the passage and the Notes knob */
static void tail(int h, int busy)
{
    float n = pc.near_ * (pc.out ? 0.94f : 1.0f), lvl, v;
    const style_t *s = pc.s;
    int lad[10], lev, i, lo, alt = pc.slots & 3, flip = pc.out && s->arp != A_PEDAL;
    const char *p;
    lvl = n < 0.22f ? -1.0f : n < 0.34f ? 0.0f : n < 0.52f ? 1.0f : n < 0.80f ? 2.0f : 3.0f;
    lvl += (float)pc.adj + ((float)par[P_NOTES] - 50.0f) * (1.0f / 28.0f) + 0.5f;
    lev = clampi((int)fm_floorf(lvl), -1, 3);
    pc.slots++;
    if (lev < 0)
        return;
    if (pc.harm == 'N' && pc.turn && pc.pb == 3 && h)
        lev = lev > 1 ? lev - 1 : lev;           /* it holds its breath before the lift */
    p = ARPS[s->arp][lev][lev < 2 ? alt & 1 : alt == 3];
    lo = s->alo;
    while (lo + 12 < pc.t + 10)
        lo += 12;
    ladder(h, lo, lad, 10);
    v = (0.29f + 0.19f * n) * (0.86f + 0.14f * sn((float)(pc.slots & 15) * (1.0f / 16.0f))) * (busy ? 0.86f : 1.0f);
    if (lev == 3)
        v *= 0.90f;
    for (i = 0; i < 32; i++) {
        int st = p[i] - '0', part_ = i % 16;
        float a;
        if (p[i] == '.')
            continue;
        if (flip)
            st = 7 - st;
        a = part_ == 0 ? 1.0f : i % 4 == 0 ? 0.90f : i % 2 == 0 ? 0.80f : 0.68f;
        note_at(h * HALF + i * SIXT, lad[st], v * a, (lev < 2 ? 6 : 3) * SIXT, s->ti, PT_TAIL,
                0.62f * sn((float)((pc.slots * 32 + i) & 127) * (1.0f / 128.0f)), 0, '~');
    }
}

static void basses(int h, int32_t len, int held)
{
    int bp = pc.s->bp, k, b = pc.bass[h], up;
    if (pc.stage == ST_FAR)
        return;
    if (held || !(pc.harm == 'N' || pc.harm == 'M') || (pc.harm == 'M' && pc.adj < 0))
        bp = 0;
    up = (pc.pcs[h] >> ((b + 7) % 12) & 1u) ? (b + 7 <= 47 ? b + 7 : b - 5) : b + 12;
    if (up < 33)
        up = b + 7;
    if (!bp) {
        bass_at(h * HALF, b, pc.stage == ST_DRIFT ? 0.62f : 0.80f, len - 2 * SIXT);
        return;
    }
    for (k = 0; k < BASSES[bp].n; k++)
        bass_at(h * HALF + BASSES[bp].at[k] * SIXT, BASSES[bp].w[k] ? up : b, (float)BASSES[bp].v[k] * 0.0088f,
                BASSES[bp].len[k] * SIXT);
}

/* a planet: its phrase on the chord's own ladder. part: 0 the first two notes, as it comes; 1 the whole, twice, as they
 * pass; 2 its end, an octave up, going */
static void planet(int i, int what, int theme)
{
    static const uint8_t INST[3] = {I_GLASS, I_HARP, I_TINE};
    const phr_t *p = &PHRASES[EN_PLANET[i].kind % NPHRASE];
    int k, r, lad[10], inst = INST[(EN_PLANET[i].kind + (pc.s->ma == I_GLASS)) % 3], lo = inst == I_GLASS ? 65 : 60;
    float v = (0.40f + 0.16f * pc.near_) * (theme ? 0.72f : 1.0f);
    for (r = 0; r < (what == 1 && !theme ? 2 : 1); r++) {
        ladder(r, lo, lad, 10);
        for (k = what == 2 && p->n > 2 ? p->n - 2 : 0; k < (what == 0 ? 2 : p->n); k++) {
            int nt = lad[p->st[k]] + (what == 2 && lad[p->st[p->n - 1]] + 12 <= 89 && lad[p->st[k]] + 12 <= 89 ? 12 : 0);
            note_at(r * HALF + (p->at[k] + (theme ? 4 : what == 0 ? 6 : 2)) * EIGHTH, nt,
                    v * (what == 1 ? (r ? 0.78f : 1.0f) : what == 0 ? 0.62f : 0.48f) * (k ? 0.92f : 1.0f), p->len[k] * EIGHTH,
                    inst, PT_MOTIF, what == 0 ? -0.75f : what == 2 ? 0.8f : r ? 0.45f : -0.3f, i + 1, 'p');
        }
    }
}

/* far out */
static int high(int h, int k, int lo)            /* a note of the chord for a single light: the k-th above lo, no root */
{
    int lad[10], root = (pc.t + pc.ch[h]->root) % 12;
    ladder(h, lo, lad, 10);
    k %= 5;
    return lad[k] % 12 == root ? lad[k + 1] : lad[k];
}
static void far_out(char c)
{
    int gl = pc.s->mb, lo = 67, k, n1, n2;
    float v = 0.40f + 0.25f * pc.near_, pan = (trand() - 0.5f) * 1.2f;
    int32_t at = (2 + tirand(4)) * EN_TPB;
    if (par[P_NOTES] < 50 && c != '.' && trand() < (float)(50 - par[P_NOTES]) * 0.016f)
        c = '.';
    if (par[P_NOTES] > 50 && c == '.' && trand() < (float)(par[P_NOTES] - 50) * 0.018f)
        c = 's';
    if (gl == I_LEAD || gl == I_HARP)
        gl = I_GLASS;
    switch (c) {
    case 's':
        note_at(at, high(0, tirand(5), lo), v, 8 * EN_TPB, gl, PT_MOTIF, pan, 0, 's');
        break;
    case 'd':
        k = 1 + tirand(3);
        n1 = high(0, k, lo), n2 = high(0, k + (tirand(2) ? 1 : 4), lo);
        if (n2 == n1)
            n2 = high(0, k + 2, lo);
        note_at(at, n1, v, 8 * EN_TPB, gl, PT_MOTIF, pan, 0, 'd');
        note_at(at + 3 * EN_TPB, n2, v * 0.82f, 8 * EN_TPB, gl, PT_MOTIF, -pan, 0, 'd');
        break;
    case 'l': line_at(at / 2, high(0, tirand(4), pc.t + 19), 0.62f, 9 * EN_TPB, 'l'); break;
    case 'e':
        k = 2 + tirand(3);
        note_at(at, high(0, k, lo), v, 8 * EN_TPB, gl, PT_MOTIF, pan, 0, 's');
        for (n1 = 0; n1 < 3; n1++) {
            int lad[10];
            ladder(0, pc.s->alo < 57 ? 62 : pc.s->alo + 3, lad, 10);
            note_at(at + (int32_t)((2.0f + 1.5f * (float)n1) * (float)EN_TPB), lad[pc.out ? 4 - n1 : 2 + n1],
                    0.26f - 0.04f * (float)n1, 4 * EN_TPB, pc.s->ti, PT_TAIL, 0.5f - 0.5f * (float)n1, 0, '~');
        }
        break;
    case 'h': {                                  /* a beginning that sits on this chord; two that do not clash exist for each */
        static const uint8_t AT[3][3] = {{2, 5, 7}, {2, 6, 8}, {1, 3, 7}};
        const uint8_t *tm = AT[tirand(3)];
        int j = tirand(4), i, ok = 0, who = tirand(2), inst = who ? pc.s->mb : pc.s->ma;
        int base = pc.base[who] + (pc.lifted ? pc.su->lift : 0);
        for (i = 0; i < 4 && !ok; i++, j = (j + 1) & 3) {
            ok = 1;
            for (k = 0; k < 3; k++)
                ok &= !clash(pc.pcs[0], pc.t + pc.su->cell[j][k]);
            if (ok)
                break;
        }
        if (ok)
            for (k = 0; k < 3; k++)
                note_at(tm[k] * EN_TPB, base + pc.su->cell[j][k], v * (k == 2 ? 1.05f : 0.95f),
                        (k < 2 ? tm[k + 1] - tm[k] : 6) * EN_TPB + (k < 2 ? 24 : 0), inst, PT_MOTIF, who ? 0.3f : -0.1f, 0, 'h');
        break;
    }
    default: break;
    }
}

/* -------------------------------------------------------------- blocks --- */
static void chord_take(int h, const chd_t *c)
{
    int i;
    pc.ch[h] = c;
    pc.nv[h] = 4;
    pc.pcs[h] = (uint16_t)(1u << ((pc.t + c->bass) % 12));
    for (i = 0; i < 4; i++) {
        pc.vc[h][i] = (int8_t)(pc.t + c->v[i]);
        pc.pcs[h] |= (uint16_t)(1u << (pc.vc[h][i] % 12));
    }
    pc.bass[h] = in_rng(pc.t + c->bass, 33);
}
static void chord_same(void)                     /* the second half as the first */
{
    int i;
    pc.ch[1] = pc.ch[0], pc.nv[1] = pc.nv[0], pc.bass[1] = pc.bass[0], pc.pcs[1] = pc.pcs[0];
    for (i = 0; i < 4; i++)
        pc.vc[1][i] = pc.vc[0][i];
}
static void chord_at(int h, float att, int glow)
{
    ev_t *e = sched(E_CHORD, h * HALF);
    int i, n = pc.nv[h];
    if (e) {
        for (i = 0; i < n; i++)
            e->vc[i] = pc.vc[h][i];
        if (glow)                                /* near the star: the top two again, an octave up */
            for (i = 2; i < 4; i++)
                if (pc.vc[h][i] + 12 <= 86)
                    e->vc[n++] = (int8_t)(pc.vc[h][i] + 12);
        e->nvc = (uint8_t)n;
        e->pcs = pc.pcs[h];
        e->vel = att;
    }
#ifdef EN_HOST
    if (en_dbg_chord)
        en_dbg_chord(pc.cb, h * HALF, pc.pcs[h], pc.vc[h], pc.nv[h], pc.bass[h]);
#endif
}

static void write_block(float turns_)            /* turns_: where on the lap it begins, 0..1 */
{
    uint32_t u = (uint32_t)(turns_ * 4294967040.0f);
    int h, i, lt = -1, what = 0, two, tuned;
    float sw = 0.75f + pf(P_SWELL);
    ev_t *e;
    pc.near_ = en_near_of(u, pc.s->ecc);
    pc.out = turns_ >= 0.5f;
    pc.stage = stage_of(pc.near_);
    {                                            /* it hurries as it nears */
        float bpm = (float)par[P_SPEED] * (0.80f + 0.20f * fm_powf(pc.near_, 0.7f));
        pc.spt = EN_SR * 60.0f / (bpm * (float)EN_TPB);
    }
    pc.du = en_holding ? 0.0f : ms_turns((float)EN_BLOCK * pc.spt * (1000.0f / EN_SR));
    if (pc.pb >= pc.pn) {
        if (pc.turn) {
            pc.t += pc.su->lift;
            pc.lifted = 1;
            pc.turn = 0;
            en_lifts = en_lifts + 1u;
        }
        passage(turns_);
    }
#ifdef EN_HOST
    if (en_dbg_block)
        en_dbg_block(pc.cb, pc.stage, pc.out, pc.harm == 'F' ? (char[2]){pc.fs[pc.fk], 0} : pc.what, pc.near_, pc.t % 12);
#endif
    e = sched(E_BLOCK, 0);
    if (e) {
        e->note = (uint8_t)pc.stage;
        e->inst = (uint8_t)pc.out;
        e->root = (uint8_t)(pc.t % 12);
        e->vel = pc.near_;
        e->pan = pc.spt;
    }
    /* the planets: each as the lap reaches it */
    for (i = 0; i < EN_NPLANET; i++) {
        float d = (float)EN_PLANET[i].u * (1.0f / 4294967296.0f) - turns_;
        if (pc.du <= 0.0f || pc.met[i] == 3)
            continue;
        if (d < -4.0f * pc.du)
            pc.met[i] = 3;
        else if (pc.met[i] == 0 && d <= 2.0f * pc.du && d > pc.du && lt < 0)
            lt = i, what = 0, pc.met[i] = 1;
        else if (pc.met[i] < 2 && d <= pc.du && lt < 0)
            lt = i, what = 1, pc.met[i] = 2;
        else if (pc.met[i] == 2 && d < 0.0f && lt < 0)
            lt = i, what = 2, pc.met[i] = 3;
    }
    /* the chords */
    if (pc.harm == 'F') {
        const chd_t *c = &pc.su->far[pc.fc];
        chord_take(0, c);
        if (pc.near_ < 0.12f)
            pc.nv[0] = pc.stage == ST_FAR ? 2 : 3;
        chord_same();
        if (pc.pb == 0) {
            chord_at(0, pc.first ? 1.2f : (pc.stage == ST_FAR ? 3.4f : 2.6f) * sw, 0);
            basses(0, pc.pn * EN_BLOCK, 1);
        }
        if (pc.stage == ST_FAR && pc.pb == pc.pn - 1)   /* it ebbs away before the next */
            sched(E_PADOFF, EN_BLOCK - 5 * EN_TPB);
        if (lt < 0 || what == 2)
            far_out(pc.fs[pc.fk]);
        if (pc.fs[pc.fk])
            pc.fk++;
        if (!pc.fs[pc.fk])
            pc.fk = 0, pc.fs = pc.stage == ST_FAR ? PICK(FAR_) : PICK(DRIFT);
    } else {
        two = pc.harm == 'M' || pc.harm == 'N';
        for (h = 0; h <= two; h++) {
            const chd_t *c = pc.harm == 'm' ? &pc.su->mid[pc.pb] : pc.harm == 'M' ? &pc.su->mid[pc.pb * 2 + h]
                             : pc.harm == 'n' ? &pc.su->near[pc.pb] : pc.harm == 'o' ? &pc.su->near[4 + pc.pb]
                                              : &pc.su->near[pc.pb * 2 + h];
            if (pc.turn && pc.pb == 3 && h) {    /* the fifth of the new key, suspended */
                int l = pc.su->lift;
                pc.sus = (chd_t){(int8_t)((7 + l) % 12), (int8_t)((7 + l) % 12),
                                 {(int8_t)(5 + l), (int8_t)(12 + l), (int8_t)(14 + l), (int8_t)(19 + l)}};
                c = &pc.sus;
            }
            chord_take(h, c);
            chord_at(h, pc.first ? 0.8f : (two ? 1.15f : 1.9f) * sw, pc.near_ > 0.62f && pc.adj >= 0);
            pc.first = 0;
        }
        if (!two)
            chord_same();
        for (h = 0; h <= two; h++)
            basses(h, two ? HALF : EN_BLOCK, 0);
        tuned = pc.line == 'T' || pc.line == 'Q' || (pc.line == 't' && pc.pb < 2) || (pc.line == 'u' && pc.pb > 1);
        if (lt < 0 || what != 1 || tuned)
            line();
        for (h = 0; h < 2; h++)
            tail(h, tuned || pc.line == 'x' || lt >= 0);
        if (lt >= 0 && what != 1 && tuned)
            lt = -1;
    }
    if (lt >= 0) {
        planet(lt, what, pc.harm != 'F' && (pc.line == 'T' || pc.line == 'Q' || pc.line == 't' || pc.line == 'u'));
        if (what == 1)
            en_met = en_met + 1u;
    }
    pc.first = 0;
    pc.pb++;
    if (pc.pb >= pc.pn && pc.line != '-')
        pc.lines++;
}

static float place_at(int32_t t0)                /* where the lap will be when that tick comes, in turns from this lap's start */
{
    float ms = ((float)(t0 - pos_i) - pos_f) * spt * (1000.0f / EN_SR);
    return (float)(lap_hi >> 8) * (1.0f / 16777216.0f) + (float)(int32_t)(lap_count - pc.lap) + (en_holding ? 0.0f : ms_turns(ms));
}
static void next_block(void)
{
    float t;
    pc.t0 += EN_BLOCK;
    pc.cb++;
    t = place_at(pc.t0);
    if (t >= 1.0f) {                             /* the far end: a new lap */
        int s = pc.pn;
        t -= fm_floorf(t);
        new_lap(0);
        pc.lap += lap_hi > 0x80000000u;          /* (written before the lap itself gets there) */
        pc.pb = pc.pn = s;
        pc.turn = 0;
    }
    write_block(fm_clampf(t, 0.0f, 0.999999f));
}

/* begin, at a place on a lap: a new lap, or (again) this one */
static void begin(uint32_t u, int fresh)
{
    int i, k;
    if (fresh) {
        uint32_t keep = en_seed_base;
        __builtin_memset(&pc, 0, sizeof pc);
        pc.s = sty(style_i);
        pad_type = pc.s->pad;
        trng = en_rand(keep ^ (uint32_t)style_i * 7919u, 0x53u + en_lap_no);
        for (i = 0; i < NSUITE; i++)
            if (pc.s->suites >> i & 1u) {        /* in an order of this start's own */
                k = tirand(pc.nsu + 1);
                pc.sui[pc.nsu++] = pc.sui[k];
                pc.sui[k] = i;
            }
        pc.suk = tirand(pc.nsu);
        new_lap(1);
    }
    lap_hi = u;
    lap_lo = 0u;
    pc.lap = lap_count;
    for (i = 0; i < EN_NPLANET; i++)
        pc.met[i] = EN_PLANET[i].u < u ? 3 : 0;
    if ((u >= 0x80000000u) != pc.lifted) {       /* past the closest point, or before it again */
        pc.t += pc.lifted ? -pc.su->lift : pc.su->lift;
        pc.lifted = !pc.lifted;
    }
    pc.was = -1;
    pc.pb = pc.pn = 0;
    pc.turn = 0;
    pc.first = 1;
    pc.t0 = 0;
    pc.cb = 0;
    pos_i = 0;
    pos_f = 0.0f;
    pc.fs = "";
    pc.fk = 0;
    en_u = u;
    en_ecc = pc.s->ecc;
    en_near = en_near_of(u, pc.s->ecc);
    en_key = (uint8_t)(pc.t % 12);
    open_ = open_t = en_near;
    write_block((float)(u >> 8) * (1.0f / 16777216.0f));
    spt = pc.spt;
    en_stage = (uint8_t)pc.stage;
    en_out = (uint8_t)pc.out;
}
/* a good place to come in: mostly on the way in, with the closest point still to come; sometimes on the way out */
static uint32_t joining(void)
{
    uint32_t h = en_rand(en_seed_base ^ (uint32_t)style_i * 104729u, 0x4A4Fu + en_lap_no);
    float a = (float)(h & 0xFFFFu) * (1.0f / 65536.0f), b = (float)(h >> 16) * (1.0f / 65536.0f);
    return b < 0.78f ? en_place(0.26f + 0.46f * a, 0, sty(style_i)->ecc) : en_place(0.74f - 0.34f * a, 1, sty(style_i)->ecc);
}

/* -------------------------------------------------------------- render --- */
static float fade = 1.0f, fade_rate;
static int leaving;                              /* fading out to: 1 the next lap, 2 another place on this one */
static uint32_t leave_u;
static int32_t lead_in;                          /* samples of quiet before the first note */

/* the hum: a few low partials of the tonic, each swelling and sinking in its own time, and a dark bowed wave over them.
 * Two of them, so a new key comes up as the old one goes */
#define NHP 5
static struct {
    uint32_t p[NHP], bp;
    float lf[NHP], blp, g, gt, inc, blf;
    uint8_t on, key;
} hm[2];
static int hm_i;
static float hm_near;

static void quiet(void)
{
    int i;
    for (i = 0; i < NV; i++)
        vv[i].on = 0;
    for (i = 0; i < NPV; i++)
        pdv[i].on = 0;
    for (i = 0; i < NEV; i++)
        evq[i].used = 0;
    ld[0].on = ld[1].on = 0;
    bs.gate = 0;
    bs.env = 0.0f;
}
static void hush(float rel)                      /* everything the lap plays let go */
{
    int i;
    for (i = 0; i < NV; i++)
        if (vv[i].on && !vv[i].player)
            damp(&vv[i], 1.0f - tau(rel));
    pads_release(rel * 2.0f, 1);
    ld[0].gate = 0;
    bs.gate = 0;
}
static void hum_key(int key, int now)            /* the hum's tonic */
{
    int i, old = hm_i;
    float f = mtof((float)in_rng(key, 29));
    if (hm[hm_i].on && hm[hm_i].key == key && !now) {
        hm[hm_i].gt = 1.0f;
        return;
    }
    hm_i ^= 1;
    hm[old].gt = 0.0f;
    hm[hm_i].on = 1;
    hm[hm_i].key = (uint8_t)key;
    hm[hm_i].inc = f / EN_SR;
    hm[hm_i].gt = 1.0f;
    hm[hm_i].g = now ? 0.5f : 0.0f;
    if (now)
        hm[old].on = 0;
    for (i = 0; i < NHP; i++)
        hm[hm_i].lf[i] = frand();
}
static void set_out(uint32_t u, int fresh)
{
    quiet();
    leaving = 0;
    en_fading = 0;
    fade = 1.0f;
    begin(u, fresh);
    hum_key(pc.t % 12, 1);
    lead_in = (int32_t)(EN_SR * 0.25f);
}
static void leave(int why, uint32_t u)
{
    leave_u = u;
    if (leaving != 1)                            /* (a new lap once asked for stays asked for) */
        leaving = why;
    en_fading = 1;
    fade_rate = 1.0f / (1.1f * EN_SR);
}

/* a chord missed while resting comes back with the sound */
static ev_t held_chord;
static void play_on(int on)
{
    if (on && !en_playing) {
        en_playing = 1;
        if (held_chord.nvc && pos_i > 0)
            pad_chord(held_chord.vc, held_chord.nvc, 1.2f);
    } else if (!on && en_playing) {              /* resting: the comet waits, what rings is let go */
        en_playing = 0;
        hush(0.25f);
    }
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
                if (a == P_LAP)
                    lap_rate();
            }
            break;
        case C_STYLE: style_i = a % EN_NSTYLES; break;
        case C_PLAY: play_on(a); break;
        case C_SKIP: leave(1, 0u); break;
        case C_HOLD: en_holding = (uint8_t)(a != 0); break;
        case C_GOTO: leave(2, ub << 16); break;
        case C_SEED_HI: en_seed_base = (en_seed_base & 0xFFFFu) | ub << 16; break;
        case C_SEED_LO: en_seed_base = (en_seed_base & 0xFFFF0000u) | ub; break;
        case C_VISIT:
            en_lap_no = 0;
            set_out(joining(), 1);
            break;
        case C_START:
            en_lap_no = 0;
            set_out(ub << 16, 1);
            break;
        case C_NOTE:
            if (b > 0)
                key_on(a, (float)b * (1.0f / 127.0f), -1, par[P_KEYS], PT_KEYS, 0.0f, 0);
            else
                key_off_player(a);
            break;
        case C_PANIC: quiet(); break;
        }
    }
}

void en_init(void)
{
    int i, h, w;
    float *p = rv_buf;
    for (i = 0; i <= SN; i++)
        SINT[i] = fm_sinf(FM_TWO_PI * (float)i / (float)SN);
    for (w = 0; w < NWAVE; w++) {                /* saw 1/h^1.25; a quarter pulse, softened; hollow (odd, 1/h^1.6); a pipe;
                                                  * an organ of glass */
        static const float PIPE[14] = {1.0f, 0.24f, 0.10f, 0.035f, 0.014f}, ORG[14] = {1.0f, 0.46f, 0.12f, 0.26f, 0.0f, 0.10f, 0.0f, 0.09f};
        float mx = 0.0f;
        for (i = 0; i <= SN; i++) {
            float x = (float)i / (float)SN, s = 0.0f;
            for (h = 1; h <= 14; h++) {
                float a = w == 0 ? fm_powf((float)h, -1.25f)
                          : w == 1 ? fm_sinf(FM_PI * 0.27f * (float)h) * fm_powf((float)h, -1.2f)
                          : w == 2 ? ((h & 1) ? fm_powf((float)h, -1.6f) : 0.0f)
                          : w == 3 ? PIPE[h - 1] : ORG[h - 1];
                if (a != 0.0f)
                    s += a * fm_sinf(FM_TWO_PI * x * (float)h);
            }
            WAVES[w][i] = s;
            mx = fm_maxf(mx, fm_fabsf(s));
        }
        for (i = 0; i <= SN; i++)
            WAVES[w][i] /= mx;
    }
    for (i = 0; i < P_NPARAMS; i++)
        par[i] = PARAMS[i].def;
    for (i = 0; i < RVN; i++) {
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
    for (i = 0; i < NA(rv_buf); i++)
        rv_buf[i] = 0.0f;
    for (i = 0; i < CH_N; i++)
        ch_buf[i] = 0.0f;
    for (i = 0; i < EC_N; i++)
        ec_bl[i] = ec_br[i] = 0;
    ec_w = ch_w = 0;
    rv_hp = ec_lpl = ec_lpr = 0.0f;
    pf_l[0] = pf_l[1] = pf_b[0] = pf_b[1] = pf_e = pf_et = 0.0f;
    __builtin_memset(hm, 0, sizeof hm);
    __builtin_memset(&held_chord, 0, sizeof held_chord);
    __builtin_memset(ld, 0, sizeof ld);
    __builtin_memset(&bs, 0, sizeof bs);
    style_i = 0;
    en_holding = 0;
    en_lap_no = 0;
    en_notes_played = en_met = en_lifts = 0;
    en_spark_w = 0;
    for (i = 0; i < EN_NSPARK; i++)
        EN_SPARK[i].ms = 0;
    en_tail = 0.0f;
    lap_count = 0;
    lap_rate();
    set_out(joining(), 1);
}

/* the parts' buffers (left, right) */
static float pb[PT_N][2][BLK];
static float trem_l[BLK], trem_r[BLK], trem_ph;
static float hp_l, hp_r, lev, gsm[PT_N];
static float vu_acc_l, vu_acc_r;
static uint32_t vu_n;

static void render_voices(uint32_t n)
{
    int i, m, voices = 0, ep = 0;
    uint32_t j;
    for (i = 0; i < NV; i++)
        ep |= vv[i].on && vv[i].inst == I_TINE;
    if (ep) {                                    /* the tine's slow pan */
        float d = 0.10f + 0.16f * pf(P_CHORUS), inc = 2.1f / EN_SR, ph = trem_ph;
        for (j = 0; j < n; j++) {
            float s = d * sn(ph);
            trem_l[j] = 1.0f + s;
            trem_r[j] = 1.0f - s;
            ph = wrap1(ph + inc);
        }
        trem_ph = ph;
    }
    for (i = 0; i < NV; i++) {
        v_t *v = &vv[i];
        float env, et, ek, gl, gr, *ol, *or_, e;
        int alive;
        if (!v->on)
            continue;
        voices++;
        env = v->env, et = v->env_t, ek = v->env_k, gl = v->gl, gr = v->gr;
        ol = pb[v->part][0];
        or_ = pb[v->part][1];
        if (v->inst == I_HARP || v->inst == I_SEQ) {       /* a pluck: the wave, two low-passes closing */
            const float *T = WAVES[v->inst == I_HARP ? 0 : 1];
            uint32_t ph = v->ph, inc = v->inc;
            float l1 = v->l1, l2 = v->l2, ax = v->ax, axd = v->axd, ae = v->ae, amp = v->amp, ad = v->amp_d;
            for (j = 0; j < n; j++) {
                float k = ae + ax, s;
                l1 += (tbu(T, ph) - l1) * k;
                l2 += (l1 - l2) * k;
                ph += inc;
                ax *= axd;
                amp *= ad;
                env += (et - env) * ek;
                s = l2 * amp * env;
                ol[j] += s * gl;
                or_[j] += s * gr;
            }
            v->ph = ph, v->l1 = l1, v->l2 = l2, v->ax = ax, v->amp = amp, v->env = env;
            if (v->gate > 0 && (v->gate -= (int32_t)n) <= 0)
                key_up(v);
            if (v->amp * fm_maxf(env, et) < 2e-4f)
                v->on = 0;
            continue;
        }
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
        if (v->inst == I_TINE) {                 /* the FM pair: the index falls to its floor */
            uint32_t ph = v->ph, inc = v->inc;
            float ix = v->ix, ixd = v->ix_d, ixf = v->ix_f, amp = v->amp, ad = v->amp_d;
            for (j = 0; j < n; j++) {
                float s = vb[j] + tbu(SINT, ph + turns((ixf + ix) * tbu(SINT, ph))) * amp;
                ph += inc;
                ix *= ixd;
                amp *= ad;
                env += (et - env) * ek;
                s *= env;
                ol[j] += s * gl * trem_l[j];
                or_[j] += s * gr * trem_r[j];
            }
            v->ph = ph, v->ix = ix, v->amp = amp;
        } else {
            for (j = 0; j < n; j++) {
                float s;
                env += (et - env) * ek;
                s = vb[j] * env;
                ol[j] += s * gl;
                or_[j] += s * gr;
            }
        }
        v->env = env;
        if (v->gate > 0) {
            v->gate -= (int32_t)n;
            if (v->gate <= 0)
                key_up(v);
        }
        v->cnt += n;
        while (v->cnt >= BLK) {
            v->cnt -= BLK;
            for (m = 0; m < v->nm; m++)
                v->lvl[m] *= v->rb[m];
        }
        e = fm_maxf(env, et);
        while (v->nm && v->lvl[v->nm - 1] * e < 2e-4f)
            v->nm--;
        alive = v->nm > 0;
        if (v->inst == I_TINE)
            alive |= v->amp * e > 2e-4f;
        if (!alive)
            v->on = 0;
    }
    en_voices = (uint8_t)voices;
}

static void render_lead(uint32_t n)
{
    int i;
    uint32_t j;
    float tone = pf(P_TONE);
    const lp_t *L = &LEADS[pc.s->lead & 3];
    const float *T = WAVES[L->w];
    for (i = 0; i < 2; i++) {
        ld_t *l = &ld[i];
        float *ol = pb[i ? PT_KEYS : PT_MOTIF][0], *or_ = pb[i ? PT_KEYS : PT_MOTIF][1];
        float gk = (1.0f - tau(0.050f)) * 0.6f, vk = 1.0f - tau(0.55f), f0, fc, F, et, ek, k, d1 = 1.0f + L->det, d2 = 1.0f - L->det;
        float pan = i ? 0.0f : 0.08f * pf(P_WIDTH);
        if (!l->on)
            continue;
        et = l->gate != 0 ? l->amp : 0.0f;
        ek = 1.0f - tau(l->gate != 0 ? L->att : L->rel);
        k = (float)n / EN_SR;                    /* it opens in half a second, then half closes; the vibrato comes late */
        l->fe += (l->gate != 0 ? 1.0f : 0.0f) * k * 2.4f;
        if (l->fe > 1.0f)
            l->fe += (0.999f - l->fe) * 0.2f;
        l->vt += k;
        f0 = l->inc * EN_SR;
        fc = fm_minf(f0 * (L->mul + L->env * l->fe * (0.45f + tone) * (0.55f + 0.45f * l->amp)) + 220.0f, 5200.0f);
        F = 2.0f * fm_sinf(FM_PI * fc / EN_SR);
        for (j = 0; j < n; j++) {
            float s, hp, x;
            l->env += (et - l->env) * ek;
            l->inc += (l->inc_t - l->inc) * gk;
            l->vd += ((l->vt > L->late ? L->vib : 0.0f) - l->vd) * vk;
            l->vph = wrap1(l->vph + L->rate * (1.0f / EN_SR));
            x = l->inc * (1.0f + l->vd * sn(l->vph));
            l->p1 = wrap1(l->p1 + x * d1);
            l->p2 = wrap1(l->p2 + x * d2);
            s = (tbl(T, l->p1) + L->two * tbl(T, l->p2) + L->air * noise()) * l->env;
            hp = s - l->lo - 0.95f * l->bd;
            l->bd += F * hp;
            l->lo += F * l->bd;
            s = (l->lo * 0.9f + l->bd * 0.25f) * L->g;
            ol[j] += s * (1.0f + pan);
            or_[j] += s * (1.0f - pan);
        }
        l->lo = fm_flush(l->lo), l->bd = fm_flush(l->bd);
        if (l->gate > 0) {
            l->gate -= (int32_t)n;
            if (l->gate < 0)
                l->gate = 0;
        }
        if (l->gate == 0 && l->env < 1e-4f)
            l->on = 0;
    }
}

static void render_deep(uint32_t n)
{
    static const float RAT[NHP] = {1.0f, 1.0f, 2.0f, 3.0f, 4.0f}, DET[NHP] = {0.0f, 0.17f, 0.11f, -0.13f, 0.21f},
                       AMP[NHP] = {0.0200f, 0.0150f, 0.0190f, 0.0070f, 0.0052f},
                       RATE[NHP] = {0.031f, 0.047f, 0.071f, 0.043f, 0.059f};
    uint32_t j;
    int h, i;
    float *ol = pb[PT_DEEP][0], *or_ = pb[PT_DEEP][1], kt = (float)n / EN_SR, go = en_playing ? 1.0f : 0.0f, near_;
    static float play_g;
    if (bs.gate || bs.env >= 1e-4f) {            /* the bass */
        float et = bs.gate ? 1.0f : 0.0f, ek = 1.0f - tau(bs.gate ? 0.055f : 0.30f), gk = 1.0f - tau(0.03f),
              a = onepole(170.0f + 420.0f * pf(P_TONE) + 120.0f * open_);
        for (j = 0; j < n; j++) {
            float s;
            bs.env += (et - bs.env) * ek;
            bs.amp += (bs.amp_t - bs.amp) * gk * 0.5f;
            bs.inc += (bs.inc_t - bs.inc) * gk;
            bs.ph = wrap1(bs.ph + bs.inc);
            bs.lo += (tbl(WAVES[0], bs.ph) - bs.lo) * a;
            s = (sn(bs.ph) * 0.75f + bs.lo * 0.75f) * bs.env * bs.amp * 0.074f;
            ol[j] += s;
            or_[j] += s;
        }
        if (bs.gate > 0) {
            bs.gate -= (int32_t)n;
            if (bs.gate < 0)
                bs.gate = 0;
            bs.amp_t *= fm_expf(-(float)n / (11.0f * EN_SR));   /* a held note settles */
        }
    }
    play_g += (go - play_g) * fm_minf(kt / 0.6f, 1.0f);
    if (play_g < 1e-4f && !en_playing) {
        play_g = 0.0f;
        return;
    }
    hm_near += (en_near - hm_near) * fm_minf(kt / 4.0f, 1.0f);
    near_ = fm_clampf(hm_near, 0.0f, 1.0f);
    for (h = 0; h < 2; h++) {                    /* the hum: less of it, and no fifth, as the chords take over */
        float g0, g1, a, w, all = play_g * (1.0f - 0.72f * fm_sqrtf(near_));
        if (!hm[h].on)
            continue;
        g0 = hm[h].g;
        hm[h].g += (hm[h].gt - hm[h].g) * fm_minf(kt / 3.5f, 1.0f);
        g1 = hm[h].g;
        if (hm[h].gt == 0.0f && g1 < 1e-4f) {
            hm[h].on = 0;
            continue;
        }
        for (i = 0; i < NHP; i++) {
            uint32_t ph = hm[h].p[i], inc = turns(hm[h].inc * RAT[i] + DET[i] / EN_SR);
            float lf = hm[h].lf[i], x, x1, dx, s = i & 1 ? 0.35f : -0.35f, sl, sr;
            float lv = AMP[i] * all * (i == 3 ? fm_clampf(1.0f - 3.2f * near_, 0.0f, 1.0f) : 1.0f);
            x = lv * g0 * (0.58f + 0.42f * sn(lf));
            lf = wrap1(lf + RATE[i] * kt);
            x1 = lv * g1 * (0.58f + 0.42f * sn(lf));
            dx = (x1 - x) / (float)n;
            if (i < 2)
                s = 0.0f;                        /* the lowest stay in the middle */
            hm[h].lf[i] = lf;
            if (lv <= 0.0f)
                continue;
            sl = 1.0f - s, sr = 1.0f + s;
            for (j = 0; j < n; j++) {
                float y = tbu(SINT, ph) * x;
                x += dx;
                ol[j] += y * sl;
                or_[j] += y * sr;
                ph += inc;
            }
            hm[h].p[i] = ph;
        }
        /* the bowed wave: an octave up, its low-pass opening and closing over half a minute */
        w = hm[h].blf;
        hm[h].blf = wrap1(w + 0.027f * kt);
        a = onepole(70.0f + 190.0f * (0.5f + 0.5f * sn(w)) * (0.6f + 0.8f * pf(P_TONE)));
        {
            uint32_t ph = hm[h].bp, inc = turns(hm[h].inc * 2.003f);
            float lp = hm[h].blp, g = 0.030f * all * g1;
            for (j = 0; j < n; j++) {
                float y;
                lp += (tbu(WAVES[0], ph) - lp) * a;
                y = lp * g;
                ol[j] += y;
                or_[j] += y;
                ph += inc;
            }
            hm[h].bp = ph;
            hm[h].blp = fm_flush(lp);
        }
    }
}

static void render_pads(uint32_t n)
{
    int i, c;
    uint32_t j;
    float w = pf(P_WIDTH), tone = pf(P_TONE), sw = pf(P_SWELL), kt = (float)n / EN_SR;
    float plv = 0.0420f, fc, F;
    static const float PG[NWAVE] = {1.0f, 1.42f, 0.74f, 0.90f, 1.0f};
    const float *T = WAVES[pad_type % NWAVE == 3 ? 4 : pad_type % NWAVE];
    static float tl[BLK], tr[BLK];
    open_ += (open_t - open_) * fm_minf(kt / 8.0f, 1.0f);
    plv *= (0.86f + 0.36f * open_) * PG[pad_type % NWAVE];
    for (j = 0; j < n; j++)
        tl[j] = tr[j] = 0.0f;
    for (i = 0; i < NPV; i++) {
        pd_t *p = &pdv[i];
        uint32_t p1 = p->p1, p2 = p->p2, i1 = p->i1, i2 = p->i2;
        float env = p->env, et = p->env_t, ek = p->env_k, l1, l2, r1, r2;
        float lv, lv1, dlv, al, ar, pn;
        if (!p->on)
            continue;
        lv1 = plv * p->lv * (1.0f + 0.34f * sn(p->sh)) * fm_clampf(1.0f - 0.016f * ((float)p->note - 62.0f), 0.55f, 1.15f);
        p->sh = wrap1(p->sh + p->shi * kt);
        lv = p->was < 0.0f ? lv1 : p->was;
        p->was = lv1;
        dlv = (lv1 - lv) / (float)n;
        pn = p->pan * w;                         /* its place, and its two waves either side of that */
        al = 0.5f + 0.30f * w, ar = 0.5f - 0.30f * w;
        l1 = al * (1.0f - pn), l2 = ar * (1.0f - pn), r1 = ar * (1.0f + pn), r2 = al * (1.0f + pn);
        for (j = 0; j < n; j++) {
            float e2, s1, s2;
            env += (et - env) * ek;
            e2 = env * env * lv;
            lv += dlv;
            s1 = tbu(T, p1) * e2;
            s2 = tbu(T, p2) * e2;
            tl[j] += s1 * l1 + s2 * l2;
            tr[j] += s1 * r1 + s2 * r2;
            p1 += i1;
            p2 += i2;
        }
        p->p1 = p1, p->p2 = p2, p->env = env;
        if (p->line && et > 0.0f && (p->gate -= (int32_t)n) <= 0)
            pad_off(p, 1.4f);
        if (p->env_t == 0.0f && env < 0.02f)     /* (squared: under -68 dB of itself) */
            p->on = 0;
    }
    pf_ph = wrap1(pf_ph + kt * 0.043f);
    pf_e += (pf_et - pf_e) * fm_minf(kt / (pf_et > 0.5f ? 1.5f : 4.5f), 1.0f);   /* a chord's swell: up, then away */
    if (pf_e > 0.85f)
        pf_et = 0.0f;
    fc = (300.0f + 1900.0f * tone * tone) * (0.70f + 2.5f * open_ * open_ + 0.5f * open_) * (1.0f + (0.12f + 0.22f * sw) * sn(pf_ph)) *
         (1.0f + 1.3f * sw * pf_e);
    F = 2.0f * fm_sinf(FM_PI * fm_minf(fc, 6500.0f) / EN_SR);
    for (c = 0; c < 2; c++) {
        float lo = pf_l[c], bd = pf_b[c], *in = c ? tr : tl, *o = pb[PT_PAD][c];
        for (j = 0; j < n; j++) {
            float hp = in[j] - lo - 1.0f * bd;
            bd += F * hp;
            lo += F * bd;
            o[j] += lo;
        }
        pf_l[c] = fm_flush(lo), pf_b[c] = fm_flush(bd);
    }
}

/* the mix: the parts at their levels, the chorus on all but the deep one, the echo, the space; the bus */
static void render_mix(int32_t *out, uint32_t n, float gain)
{
    static const float RS[PT_N] = {0.46f, 0.50f, 0.60f, 0.06f, 0.45f};   /* the space's sends */
    static const float ES[PT_N] = {0.04f, 0.62f, 0.46f, 0.0f, 0.40f};    /* the echo's */
    uint32_t j;
    int k;
    float g[PT_N], rs[PT_N], es[PT_N], room = pf(P_SPACE), echo = pf(P_ECHO), chd = pf(P_CHORUS);
    float rg = 0.76f + 0.18f * room, rdamp = 0.28f + 0.30f * (1.0f - pf(P_TONE)), wet = 0.18f + 0.50f * room;
    float send = 0.18f + 0.52f * room, fb = 0.27f + 0.38f * echo, ret = 0.78f * echo;
    float hp_a = onepole(24.0f), lv_rel = tau(0.5f), lv_att = 1.0f - tau(0.003f), ea = onepole(2600.0f);
    float chi = 1.0f - 0.25f * chd, cho = 0.60f * chd, chinc = 0.33f / EN_SR, eck = 1.0f - tau(0.6f);
    float rha = onepole(130.0f), fade_t = leaving ? 0.0f : 1.0f;
    static const int MP[PT_N] = {P_PAD, P_TAIL, P_MOTIF, P_DEEP, -1};
    int eci = (int)ec_len;
    float d1, d2, dd1, dd2, sh = 8.0f * sn(ch_ph2);   /* the chorus's two taps: a straight line across the chunk */
    d1 = 330.0f + 150.0f * sn(ch_ph) + sh;
    d2 = 330.0f + 150.0f * sn(ch_ph + 0.33f) - sh;
    ch_ph = wrap1(ch_ph + chinc * (float)n);
    ch_ph2 = wrap1(ch_ph2 + 4.9f / EN_SR * (float)n);
    sh = 8.0f * sn(ch_ph2);
    dd1 = (330.0f + 150.0f * sn(ch_ph) + sh - d1) / (float)n;
    dd2 = (330.0f + 150.0f * sn(ch_ph + 0.33f) - sh - d2) / (float)n;
    if (leaving) {                               /* on the way elsewhere the space empties too */
        rg = 0.55f;
        fb = 0.2f;
    }
    for (k = 0; k < PT_N; k++) {
        float t = MP[k] < 0 ? 1.0f : en_mix_gain(par[MP[k]]);
        gsm[k] += (t - gsm[k]) * 0.25f;
        if (t == 0.0f && gsm[k] < 1e-4f)
            gsm[k] = 0.0f;
        g[k] = gsm[k];
        rs[k] = RS[k] * send * g[k];
        es[k] = ES[k] * echo * g[k];
    }
    for (j = 0; j < n; j++) {
        float dl, dr, rin, ein, kl, kr, x, vol, l, r;
        float pl = pb[PT_PAD][0][j], pr = pb[PT_PAD][1][j], tl = pb[PT_TAIL][0][j], tr = pb[PT_TAIL][1][j];
        float ml = pb[PT_MOTIF][0][j], mr = pb[PT_MOTIF][1][j], bl = pb[PT_DEEP][0][j], br = pb[PT_DEEP][1][j];
        float yl_ = pb[PT_KEYS][0][j], yr_ = pb[PT_KEYS][1][j];
        float st = tl + tr, sm = ml + mr, sp = pl + pr, sk = yl_ + yr_;
        rin = st * rs[PT_TAIL] + sm * rs[PT_MOTIF] + sp * rs[PT_PAD] + (bl + br) * rs[PT_DEEP] + sk * rs[PT_KEYS];
        ein = st * es[PT_TAIL] + sm * es[PT_MOTIF] + sp * es[PT_PAD] + sk * es[PT_KEYS];
        kl = tl * g[PT_TAIL] + ml * g[PT_MOTIF] + pl * g[PT_PAD] + yl_;
        kr = tr * g[PT_TAIL] + mr * g[PT_MOTIF] + pr * g[PT_PAD] + yr_;
        {
            float rd, fr_, a, b;
            int ri;
            ch_buf[ch_w] = (kl + kr) * 0.5f;
            d1 += dd1;
            d2 += dd2;
            rd = (float)ch_w - d1 + (float)CH_N;
            ri = (int)rd;
            fr_ = rd - (float)ri;
            a = ch_buf[ri & (CH_N - 1)] + (ch_buf[(ri + 1) & (CH_N - 1)] - ch_buf[ri & (CH_N - 1)]) * fr_;
            rd = (float)ch_w - d2 + (float)CH_N;
            ri = (int)rd;
            fr_ = rd - (float)ri;
            b = ch_buf[ri & (CH_N - 1)] + (ch_buf[(ri + 1) & (CH_N - 1)] - ch_buf[ri & (CH_N - 1)]) * fr_;
            ch_w = (ch_w + 1) & (CH_N - 1);
            dl = kl * chi + a * cho;
            dr = kr * chi + b * cho;
        }
        dl += bl * g[PT_DEEP];
        dr += br * g[PT_DEEP];
        /* the echo: ping-pong, darker each time round */
        {
            int ri = (ec_w - eci) & (EC_N - 1);
            float el = (float)ec_bl[ri] * (1.0f / 8192.0f), er = (float)ec_br[ri] * (1.0f / 8192.0f);
            ec_lpl += (el - ec_lpl) * ea;
            ec_lpr += (er - ec_lpr) * ea;
            x = fm_clampf((ein * 0.5f + ec_lpr * fb) * 8192.0f, -32767.0f, 32767.0f);
            ec_bl[ec_w] = (int16_t)x;
            x = fm_clampf(ec_lpl * fb * 8192.0f, -32767.0f, 32767.0f);
            ec_br[ec_w] = (int16_t)x;
            ec_w = (ec_w + 1) & (EC_N - 1);
            dl += el * ret;
            dr += er * ret;
            rin += (el + er) * 0.22f * send;
        }
        /* the space */
        {
            float in, y0, y1, y2, y3, y4, y5, sum;
            float *b0 = &rv_d[0][rv_p[0]], *b1 = &rv_d[1][rv_p[1]], *b2 = &rv_d[2][rv_p[2]], *b3 = &rv_d[3][rv_p[3]],
                  *b4 = &rv_d[4][rv_p[4]], *b5 = &rv_d[5][rv_p[5]];
            int i;
            rv_hp += (rin - rv_hp) * rha;        /* nothing low into it */
            in = rin - rv_hp;
            for (i = 0; i < 3; i++) {
                float *d = &ap_d[i][ap_p[i]], v = *d, w = in + 0.62f * v;
                *d = w;
                in = v - 0.62f * w;
                if (++ap_p[i] >= AP_N[i])
                    ap_p[i] = 0;
            }
            y0 = *b0, y1 = *b1, y2 = *b2, y3 = *b3, y4 = *b4, y5 = *b5;
            sum = (y0 + y1 + y2 + y3 + y4 + y5) * (1.0f / 3.0f);
#define LINE(b, y, i, s)                                                                                           \
    rv_lp[i] += ((y - sum) * rg - rv_lp[i]) * (1.0f - rdamp);                                                      \
    *b = rv_lp[i] s in * 0.42f;                                                                                    \
    if (++rv_p[i] >= RV_N[i])                                                                                      \
        rv_p[i] = 0
            LINE(b0, y0, 0, +);
            LINE(b1, y1, 1, -);
            LINE(b2, y2, 2, +);
            LINE(b3, y3, 3, +);
            LINE(b4, y4, 4, -);
            LINE(b5, y5, 5, -);
#undef LINE
            dl += (y0 + y2 * 0.8f - y4 * 0.8f) * wet;
            dr += (y1 + y3 * 0.8f - y5 * 0.8f) * wet;
        }
        /* the bus */
        fade = fade < fade_t ? fm_minf(fade + fade_rate, fade_t) : fm_maxf(fade - fade_rate, fade_t);
        l = dl * fade;
        r = dr * fade;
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
        out[2 * j] = (int32_t)(fm_tanhf(l) * 8300000.0f);
        out[2 * j + 1] = (int32_t)(fm_tanhf(r) * 8300000.0f);
    }
    ec_len += (ec_len_t - ec_len) * fm_minf((float)n * eck, 1.0f);
    ec_lpl = fm_flush(ec_lpl), ec_lpr = fm_flush(ec_lpr);
    rv_hp = fm_flush(rv_hp);
    for (k = 0; k < RVN; k++)
        rv_lp[k] = fm_flush(rv_lp[k]);
}

static void fire(ev_t *e)
{
    int32_t g = (int32_t)((float)e->dur * spt);
    switch (e->type) {
    case E_KEY:
        key_on(e->note, e->vel, g < 600 ? 600 : g, e->inst, e->part, e->pan, e->who);
        if (e->part == PT_TAIL)
            en_tail = en_tail + (1.0f - en_tail) * 0.085f;
        break;
    case E_CHORD:
        en_chord_pcs = e->pcs;
        pad_chord(e->vc, e->nvc, e->vel);
        held_chord = *e;
        break;
    case E_LINE:
        pad_line(e->note, g, e->vel);
        spark(PT_PAD, e->note, e->vel, 0);
        break;
    case E_PADOFF:
        pads_release(3.0f, 0);
        held_chord.nvc = 0;
        break;
    case E_BASS:
        bs.inc_t = mtof((float)e->note) / EN_SR;
        if (bs.env < 0.03f) {
            bs.inc = bs.inc_t;
            bs.amp = e->vel;
        }
        bs.amp_t = e->vel;
        bs.gate = g < 600 ? 600 : g;
        break;
    default: {                                   /* a block begins */
        float beat, d;
        en_stage = e->note;
        en_out = e->inst;
        en_key = e->root;
        open_t = e->vel;
        spt = e->pan;
        beat = spt * (float)EN_TPB / EN_SR;
        en_bpm = (uint8_t)(60.0f / beat + 0.5f);
        d = beat * 0.75f;
        if (d > 0.72f)
            d = beat * 0.5f;
        ec_len_t = fm_minf(d, 0.72f) * EN_SR;
        hum_key(e->root, 0);
        break;
    }
    }
}

static void clock_ms(uint32_t k)
{
    uint32_t ms;
    ms_rem += k * 1000u;
    ms = ms_rem / 44100u;
    ms_rem %= 44100u;
    en_now_ms += ms;
    en_tail = en_tail * (1.0f - 0.00042f * (float)ms);
    if (en_playing && !leaving) {
        if (!en_holding)
            while (ms--)
                lap_tick();
        en_u = lap_hi;
    }
}

void en_render(int32_t *out, uint32_t n, uint32_t gain_q12)
{
    float gain;
    drain();
    gain = (float)gain_q12 * (1.0f / 4096.0f) * 2.0f * fm_db2lin(pc.s->trim);
    en_near = en_near_of(lap_hi, pc.s->ecc);
    while (n) {
        uint32_t k = n > BLK ? BLK : n, j;
        int i, run = 0, p;
        if (leaving && (fade < 0.002f || !en_playing))     /* faded out: on from the new place */
            set_out(leaving == 1 ? joining() : leave_u, leaving == 1);
        if (en_playing) {
            if (lead_in > 0) {
                k = (int32_t)k > lead_in ? (uint32_t)lead_in : k;
                lead_in -= (int32_t)k;
            } else
                run = 1;
        }
        if (run) {
            float best;
            int32_t to;
            if (pos_i >= pc.t0)                  /* the block written last begins: write the next */
                next_block();
            best = (float)k;
            for (i = 0; i < NEV; i++)            /* events due now fire; the chunk ends at the next one */
                if (evq[i].used) {
                    float w;
                    to = evq[i].tick - pos_i;
                    if (to <= 0) {
                        fire(&evq[i]);
                        evq[i].used = 0;
                    } else if (to < 4096 && (w = ((float)to - pos_f) * spt) < best)
                        best = w;
                }
            if (best < (float)k)
                k = (uint32_t)best + 1u;
        }
        if (k > n)
            k = n;
        if (k == 0)
            k = 1;
        if (run) {                               /* the clock */
            int32_t w;
            pos_f += (float)k / spt;
            w = (int32_t)pos_f;
            pos_i += w;
            pos_f -= (float)w;
        }
        clock_ms(k);
        for (p = 0; p < PT_N; p++)
            for (j = 0; j < k; j++)
                pb[p][0][j] = pb[p][1][j] = 0.0f;
        render_voices(k);
        render_lead(k);
        render_deep(k);
        render_pads(k);
        render_mix(out, k, gain);
        if (++vu_n >= 16u) {
            float l = fm_sqrtf(vu_acc_l / (float)(k * 16u)), r = fm_sqrtf(vu_acc_r / (float)(k * 16u));
            en_vu_l = en_vu_l + (fm_minf(l * 4.0f, 1.2f) - en_vu_l) * 0.45f;
            en_vu_r = en_vu_r + (fm_minf(r * 4.0f, 1.2f) - en_vu_r) * 0.45f;
            vu_acc_l = vu_acc_r = 0.0f;
            vu_n = 0;
        }
        out += 2 * k;
        n -= k;
    }
}

#ifdef EN_HOST
/* the tests' quick run: blocks written one after another, with no sound */
void en_dbg_run(int blocks)
{
    int i;
    drain();
    if (leaving)
        set_out(leaving == 1 ? joining() : leave_u, leaving == 1);
    while (blocks-- > 0) {
        uint32_t d = (uint32_t)(pc.du * 4294967040.0f), hi = lap_hi + d;
        for (i = 0; i < NEV; i++)
            evq[i].used = 0;
        pos_i = pc.t0 + EN_BLOCK;
        pos_f = 0.0f;
        spt = pc.spt;
        lap_count += hi < lap_hi;
        lap_hi = hi;
        next_block();
    }
}
int en_dbg_key(void) { return pc.t; }
int en_dbg_events(void)                          /* events waiting: the queue's fill */
{
    int i, n = 0;
    for (i = 0; i < NEV; i++)
        n += evq[i].used;
    return n;
}
#endif
