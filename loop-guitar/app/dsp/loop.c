/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * LOOP GUITAR: ashtonwallen, 2026 */
/* The instrument (loop.h). One compilation unit, -O2. The command queue, the event queue and the render's shape are
 * AMB-1's by way of FELT PIANO. */
#include "loop.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Pace", 0, 100, 45},    {"Sustain", 0, 100, 70}, {"Loop", 30, 80, 60},  {"Wear", 0, 100, 35},
    {"Swell", 0, 100, 60},   {"Tone", 0, 100, 50},    {"Drive", 0, 100, 20}, {"Room", 0, 100, 55},
    {"Vibrato", 0, 100, 35}, {"Width", 0, 100, 60},   {"Length", 0, 4, 1},
    {"Guitar", 0, 100, EN_MIX_UNITY}, {"Loop", 0, 100, EN_MIX_UNITY}, {"Drone", 0, 100, EN_MIX_UNITY},
    {"Tape", 0, 100, EN_MIX_UNITY},
};
const en_param_t *en_param_info(int i) { return (i >= 0 && i < P_NPARAMS) ? &PARAMS[i] : &PARAMS[0]; }
static const uint8_t LEN_MIN[5] = {3, 5, 7, 10, 14};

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

/* a mix level: 0 off, EN_MIX_UNITY 0 dB, 100 about +6 dB (the gain is (v / 70) squared) */
static float mix_gain(int v)
{
    float x = (float)v * (1.0f / (float)EN_MIX_UNITY);
    return v <= 0 ? 0.0f : x * x;
}

void en_param_text(int i, int v, char *buf)
{
    if (i == P_LENGTH)
        put_s(put_u(buf, LEN_MIN[v < 0 ? 0 : v > 4 ? 4 : v]), " min");
    else if (i == P_LOOP) {
        char *e = put_u(buf, (uint32_t)(v / 10));
        *e++ = '.';
        *e++ = (char)('0' + v % 10);
        put_s(e, " s");
    } else if (i >= P_MGTR) {
        if (v <= 0)
            put_s(buf, "Off");
        else {
            float db = 40.0f * fm_log2f((float)v * (1.0f / (float)EN_MIX_UNITY)) * 0.30103f;
            int d = (int)(db < 0.0f ? db - 0.5f : db + 0.5f);
            char *e = buf;
            if (d > 0)
                *e++ = '+';
            else if (d < 0)
                *e++ = '-', d = -d;
            put_s(put_u(e, (uint32_t)d), " dB");
        }
    } else
        put_u(buf, (uint32_t)(v < 0 ? 0 : v));
}

/* -------------------------------------------------------------- modes --- */
enum { M_ION, M_DOR, M_LYD, M_AEO, M_MIX, M_NM };
static const char *const MODE_NAME[M_NM] = {"major", "Dorian", "Lydian", "minor", "Mixolydian"};
const char *en_mode_name(int m) { return MODE_NAME[(unsigned)m < M_NM ? m : 0]; }

/* ------------------------------------------------------------- fields --- */
/* a harmonic field: a chord's worth of notes over a root, every one of them good with every other (so whatever the
 * loop still holds, it sounds as one chord). Roots and notes in semitones above the piece's key */
typedef struct {
    int8_t root;
    uint8_t n;
    int8_t iv[6];
    const char *suf;
} field_t;
enum { F_I_MAJ9, F_I_69, F_I_LYD, F_IV_MAJ9, F_IV_69, F_VI_M9, F_II_M9, F_II_LYD, F_V_LYD, F_I_SUS, F_BVII_MAJ9,
       F_i_M9, F_i_M11, F_bVI_MAJ9, F_bIII_69, F_bVII_69, F_iv_M9, F_N };
static const field_t FIELDS[F_N] = {
    {0, 5, {0, 4, 7, 11, 14}, "maj9"},      {0, 5, {0, 2, 4, 7, 9}, "6/9"},   {0, 6, {0, 4, 7, 11, 14, 18}, "maj7#11"},
    {5, 5, {0, 4, 7, 11, 14}, "maj9"},      {5, 5, {0, 2, 4, 7, 9}, "6/9"},   {9, 5, {0, 3, 7, 10, 14}, "m9"},
    {2, 5, {0, 3, 7, 10, 14}, "m9"},        {2, 5, {0, 4, 7, 10, 14}, "9"},   {7, 5, {0, 4, 7, 11, 14}, "maj9"},
    {0, 5, {0, 2, 5, 7, 10}, "9sus"},       {10, 5, {0, 4, 7, 11, 14}, "maj9"},
    {0, 5, {0, 3, 7, 10, 14}, "m9"},        {0, 6, {0, 3, 7, 10, 14, 17}, "m11"}, {8, 5, {0, 4, 7, 11, 14}, "maj9"},
    {3, 5, {0, 2, 4, 7, 9}, "6/9"},         {10, 5, {0, 2, 4, 7, 9}, "6/9"},  {5, 5, {0, 3, 7, 10, 14}, "m9"},
};
/* journeys: the field it builds, the one it drifts to, the one it settles in (all in the mode) */
typedef struct {
    uint8_t mode, f[3];
} journey_t;
static const journey_t JOURNEYS[] = {
    {M_ION, {F_I_MAJ9, F_IV_MAJ9, F_I_69}},   {M_ION, {F_I_69, F_VI_M9, F_I_MAJ9}},
    {M_ION, {F_I_MAJ9, F_II_M9, F_I_69}},     {M_ION, {F_I_69, F_IV_69, F_I_MAJ9}},
    {M_LYD, {F_I_LYD, F_II_LYD, F_I_LYD}},    {M_LYD, {F_I_LYD, F_V_LYD, F_I_MAJ9}},
    {M_MIX, {F_I_SUS, F_BVII_MAJ9, F_I_SUS}}, {M_MIX, {F_I_SUS, F_IV_69, F_I_SUS}},
    {M_DOR, {F_i_M11, F_IV_69, F_i_M9}},      {M_DOR, {F_i_M9, F_bVII_69, F_i_M11}},
    {M_DOR, {F_i_M11, F_bIII_69, F_i_M9}},
    {M_AEO, {F_i_M9, F_bVI_MAJ9, F_i_M9}},    {M_AEO, {F_i_M9, F_iv_M9, F_i_M11}},
    {M_AEO, {F_i_M11, F_bVI_MAJ9, F_i_M9}},   {M_AEO, {F_i_M9, F_bIII_69, F_i_M9}},
};
#define NA(a) (int)(sizeof a / sizeof a[0])
#define NJ NA(JOURNEYS)

void en_field_name(int f, int root, char *b)
{
    put_s(put_s(b, EN_NOTE_NAME[((root % 12) + 12) % 12]), FIELDS[(unsigned)f < F_N ? f : 0].suf);
}

/* ------------------------------------------------------------- styles --- */
/* the user's ten (Pace Sustain Loop Wear, Swell Tone Drive Room, Vibrato Width) and the style's own: its modes
 * (bit M_*), register (0 middle, 1 high, 2 low), the loop's slots (the guitarist's grid), how the guitarist builds
 * (0 swells, 1 picked figures, 2 swells and a singing lead), how much it sings over the top, the drone (how loud,
 * and 0 root and fifth, 1 root and octave) */
typedef struct {
    const char *name;
    int8_t v[P_NSTYLE];
    uint8_t modes, reg, grid, flavor, lead, drone, dtype;
} style_t;
#define MB(m) (1u << (m))
static const style_t STYLES[EN_NSTYLES] = {
    /*                    Pac Sus Lop Wea  Swe Ton Drv Roo  Vib Wid   modes                  reg grid fl lead drone */
    {"Splicing Block",   {45, 70, 60, 35, 60, 58, 20, 55, 35, 60}, MB(M_ION) | MB(M_LYD), 0, 8, 0, 50, 50, 0},
    {"Print-Through",    {35, 82, 75, 70, 75, 30, 25, 70, 25, 70}, MB(M_AEO), 0, 8, 0, 35, 70, 0},
    {"Idler Wheel",      {65, 72, 36, 25, 20, 62, 15, 45, 20, 60}, MB(M_LYD) | MB(M_ION), 1, 6, 1, 40, 30, 1},
    {"Capstan Hum",      {45, 75, 50, 40, 55, 45, 70, 55, 45, 55}, MB(M_DOR), 0, 8, 2, 65, 90, 0},
    {"Ferric Oxide",     {45, 72, 65, 80, 55, 48, 45, 55, 30, 60}, MB(M_MIX), 0, 8, 0, 45, 60, 0},
    {"Quarter Inch",     {60, 65, 44, 20, 20, 70, 10, 35, 15, 55}, MB(M_ION), 1, 8, 1, 40, 25, 1},
    {"Bias Current",     {35, 88, 80, 30, 80, 65, 15, 85, 40, 85}, MB(M_LYD), 1, 12, 0, 30, 40, 1},
    {"Erase Head",       {40, 50, 55, 45, 50, 40, 20, 50, 35, 50}, MB(M_AEO), 2, 8, 2, 70, 55, 0},
    {"Varispeed",        {45, 75, 60, 100, 60, 52, 25, 55, 30, 65}, MB(M_ION), 0, 8, 0, 45, 50, 0},
    {"Empty Spool",      {15, 80, 70, 40, 85, 48, 15, 80, 25, 75}, MB(M_AEO) | MB(M_DOR), 0, 8, 0, 30, 35, 0},
    {"Volume Pedal",     {45, 72, 60, 30, 100, 30, 10, 60, 40, 60}, MB(M_ION), 2, 8, 0, 50, 60, 0},
    {"Third Generation", {55, 70, 50, 55, 45, 55, 85, 55, 55, 60}, MB(M_DOR) | MB(M_AEO), 1, 8, 2, 85, 70, 0},
    {"Demagnetizer",     {70, 68, 40, 30, 15, 60, 20, 45, 15, 60}, MB(M_MIX) | MB(M_LYD), 0, 8, 1, 40, 40, 1},
};
/* each style output trim, in half-dB: sparse ones up, driven and droning ones down, so they sit together */
static const int8_t TRIM_DB2[EN_NSTYLES] = {3, 0, -2, -7, -2, -1, 7, 0, 2, 8, 3, -6, -4};
static const style_t *sty(int i) { return &STYLES[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return sty(i)->name; }
void en_style_recipe(int i, int16_t *par)
{
    int k;
    for (k = 0; k < P_NSTYLE; k++)
        par[k] = sty(i)->v[k];
}

/* ---------------------------------------------------- curated material --- */
/* a gesture: a few notes, each at a half-slot of the loop's grid, a number of field-steps from its anchor (a
 * chosen note of the field), lasting some half-slots, swelled (0) or picked (1) */
typedef struct {
    int8_t at, step, dur, kind;
} gn_t;
typedef struct {
    uint8_t n;
    gn_t g[5];
} gest_t;
enum { G_HELD, G_TWO, G_FALL, G_RISE, G_LEAN, G_BELLS, G_DYAD, G_TURN, G_CELL, G_PULSE, G_N };
static const gest_t GEST[G_N] = {
    {1, {{0, 0, 10, 0}}},                                        /* one long swell */
    {2, {{0, 0, 5, 0}, {4, 1, 9, 0}}},                           /* two swells, a step apart */
    {3, {{0, 2, 2, 1}, {2, 1, 2, 1}, {4, 0, 9, 0}}},             /* down two steps to a held note */
    {3, {{0, 0, 2, 1}, {2, 1, 2, 1}, {4, 2, 9, 0}}},             /* up two steps to a held note */
    {2, {{0, 1, 3, 1}, {3, 0, 8, 0}}},                           /* a lean onto the note */
    {3, {{0, 0, 2, 1}, {4, 2, 2, 1}, {8, 1, 4, 1}}},             /* three picked bells, spaced */
    {2, {{0, 0, 9, 0}, {3, 2, 9, 0}}},                           /* a held pair, the upper one later */
    {4, {{0, 1, 1, 1}, {1, 2, 1, 1}, {2, 1, 2, 1}, {4, 0, 8, 0}}},   /* a turn, settling */
    {3, {{0, 0, 1, 1}, {1, 1, 1, 1}, {2, 0, 4, 1}}},             /* a little picked cell */
    {4, {{0, 0, 1, 1}, {2, 0, 1, 1}, {4, 1, 1, 1}, {6, 0, 2, 1}}},   /* a pulse: a figure that becomes a rhythm */
};
/* how a piece is built, pass by pass: which gesture, on which note of the field (root, fifth, third, a colour),
 * in which register band */
enum { RO_R, RO_F, RO_T, RO_C };
enum { BA_LOW, BA_MID, BA_HIGH, BA_TOP };
typedef struct {
    uint8_t g, role, band;
} bstep_t;
#define NBUILD 8
static const bstep_t BUILD[3][NBUILD] = {
    {{G_HELD, RO_R, BA_LOW}, {G_HELD, RO_F, BA_MID}, {G_TWO, RO_T, BA_MID}, {G_HELD, RO_C, BA_HIGH},
     {G_LEAN, RO_F, BA_HIGH}, {G_DYAD, RO_R, BA_MID}, {G_FALL, RO_C, BA_TOP}, {G_HELD, RO_T, BA_HIGH}},
    {{G_HELD, RO_R, BA_LOW}, {G_CELL, RO_R, BA_MID}, {G_BELLS, RO_F, BA_HIGH}, {G_PULSE, RO_T, BA_MID},
     {G_HELD, RO_C, BA_HIGH}, {G_TURN, RO_F, BA_TOP}, {G_CELL, RO_C, BA_HIGH}, {G_HELD, RO_F, BA_MID}},
    {{G_HELD, RO_R, BA_LOW}, {G_DYAD, RO_F, BA_MID}, {G_RISE, RO_T, BA_MID}, {G_HELD, RO_C, BA_HIGH},
     {G_TWO, RO_F, BA_HIGH}, {G_FALL, RO_C, BA_TOP}, {G_HELD, RO_F, BA_MID}, {G_LEAN, RO_T, BA_HIGH}},
};
/* after a shift to a new field: its root below (in the shift itself), then these */
static const bstep_t REBUILD[3][2] = {
    {{G_TWO, RO_F, BA_MID}, {G_HELD, RO_C, BA_HIGH}},
    {{G_CELL, RO_F, BA_MID}, {G_BELLS, RO_C, BA_HIGH}},
    {{G_DYAD, RO_F, BA_MID}, {G_LEAN, RO_C, BA_HIGH}},
};
/* the sung phrases over the top, softer into the loop: a call, and later its answer */
static const gest_t LEAD[] = {
    {3, {{0, 2, 2, 1}, {2, 1, 2, 1}, {4, 0, 8, 0}}},                       /* 0: a fall home */
    {4, {{0, 0, 1, 1}, {1, 1, 1, 1}, {2, 2, 3, 0}, {6, 1, 7, 0}}},         /* 1: up, and a step back */
    {4, {{0, 3, 3, 0}, {3, 2, 1, 1}, {4, 1, 2, 1}, {6, 0, 8, 0}}},         /* 2: a long fall */
    {4, {{0, 0, 2, 1}, {2, 1, 2, 1}, {4, 2, 2, 1}, {6, 1, 8, 0}}},         /* 3: a climb */
    {3, {{0, 2, 6, 0}, {6, 1, 2, 1}, {8, 0, 8, 0}}},                       /* 4: held high, then down */
    {4, {{0, 0, 2, 1}, {3, 1, 1, 1}, {4, 0, 2, 1}, {6, -1, 8, 0}}},        /* 5: round the note, down below it */
};
static const uint8_t CALL_ANS[][2] = {{1, 0}, {3, 2}, {4, 5}, {1, 2}, {3, 0}, {4, 0}};

/* --------------------------------------------------------------- titles --- */
static const char *const T_ADJ[] = {
    "amber", "slow", "copper", "pale", "distant", "turning", "grey", "warm", "hollow", "folded", "patient", "faded",
    "second", "wide", "lilac", "quiet", "kindled", "salt", "linen", "drifting", "open", "brass", "low", "long"};
static const char *const T_NOUN[] = {
    "lanterns", "rooms", "bridges", "kites", "fields", "letters", "rivers", "stairways", "orchards", "clouds",
    "windows", "chapels", "hills", "ferries", "bells", "rafters", "meadows", "valleys", "towers", "pylons",
    "ploughs", "islands", "pastures", "skylines"};

uint32_t en_track_rand(uint32_t base, uint32_t no)
{
    uint32_t h = base ^ (no * 0x9E3779B9u);
    h ^= h >> 16;
    h *= 0x7FEB352Du;
    h ^= h >> 15;
    h *= 0x846CA68Bu;
    h ^= h >> 16;
    return h ? h : 1u;
}

void en_title(uint32_t seed, char *b)
{
    uint32_t h = en_track_rand(seed, 77u);
    const char *a = T_ADJ[h % (uint32_t)NA(T_ADJ)], *n = T_NOUN[(h >> 8) % (uint32_t)NA(T_NOUN)];
    switch ((h >> 20) % 6u) {
    case 0: put_s(put_s(put_s(b, a), " "), n); break;
    case 1: put_s(put_s(b, n), ", overdubbed"); break;
    case 2: put_s(put_s(b, "a loop for "), n); break;
    case 3: put_s(put_s(put_s(put_s(b, "the "), a), " "), n); break;
    case 4: put_s(put_s(b, n), " going round"); break;
    default: put_s(put_s(put_s(put_s(b, "for "), a), " "), n); break;
    }
}

/* ------------------------------------------------------------ commands --- */
enum { C_SET, C_STYLE, C_PLAY, C_SKIP, C_REPEAT, C_TRACK_NO, C_TRACK_SEED_HI, C_TRACK_SEED_LO, C_NOTE, C_PANIC };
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
void en_repeat(int on) { post(C_REPEAT, on, 0); }
void en_note(int note, int vel) { post(C_NOTE, note, vel); }
void en_panic(void) { post(C_PANIC, 0, 0); }
void en_track(uint32_t no, uint32_t seed)
{
    post(C_TRACK_SEED_HI, 0, (int)(seed >> 16));
    post(C_TRACK_SEED_LO, 0, (int)(seed & 0xFFFFu));
    post(C_TRACK_NO, (int)(no >> 16 & 0xFFu), (int)(no & 0xFFFFu));
}

/* -------------------------------------------------------------- state --- */
volatile uint8_t en_playing, en_phase, en_repeat_on, en_key, en_mode, en_field, en_chord_root, en_voices;
volatile uint32_t en_track_no, en_track_seed, en_seed_base = 0x4C4F4F50u, en_track_ms, en_track_len_ms;
volatile uint16_t en_chord_pcs, en_loop_ms = 6000, en_loop_pos, en_pass;
volatile float en_loop_lg, en_loop_level, en_gtr_level, en_vu_l, en_vu_r;
volatile uint32_t en_now_ms, en_notes_played, en_tracks_played;
volatile en_logn_t EN_LOG[EN_NLOG];
volatile uint32_t en_log_w;
#ifdef EN_HOST
void (*en_dbg_note)(int pass, int half, int note, float vel, int role, int dur_half);
void (*en_dbg_field)(int pass, int field, int root_pc, uint16_t pcs);
volatile float en_dbg_fb;
#endif

static int16_t par[P_NPARAMS];
static int style_i;
static uint32_t rng = 0x9E3779B9u, nrng = 0x2545F491u, nrng2 = 0x6C8E9CF5u, trng = 1u;
static uint32_t ms_rem, pstart;                  /* pstart: the piece's start on the clock */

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
static float trand(void) { return (float)(xs(&trng) >> 8) * (1.0f / 16777216.0f); }   /* the piece's own */
static int tirand(int n) { return n > 0 ? (int)((xs(&trng) >> 8) % (uint32_t)n) : 0; }
static inline float noise(uint32_t *s) { return (float)(int32_t)xs(s) * (1.0f / 2147483648.0f); }
static float pf(int p) { return (float)par[p] * 0.01f; }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

#define SN 1024
static float SINT[SN + 1];
static inline __attribute__((always_inline)) float sn(float ph)    /* sin(2 pi ph), ph in turns (> -8) */
{
    float x = (ph + 8.0f) * (float)SN;
    int32_t i = (int32_t)x;
    float f = x - (float)i;
    i &= SN - 1;
    return SINT[i] + (SINT[i + 1] - SINT[i]) * f;
}
static inline float wrap1(float p) { return p >= 1.0f ? p - 1.0f : p; }
static inline float mtof(float n) { return 440.0f * fm_exp2f((n - 69.0f) * (1.0f / 12.0f)); }
static inline float tau(float sec) { return fm_expf(-1.0f / (sec * EN_SR)); }
static inline float onepole(float fc, float sr) { return 1.0f - fm_expf(-FM_TWO_PI * fc / sr); }

/* -------------------------------------------------------------- guitar --- */
/* a string: a delay line a period long, a two-tap loss filter (its weight on the older tap: the tone), plucked with
 * shaped noise (the pick's position a comb); the voice's envelope a pick's quick rise or a volume pedal's swell. The
 * strings sum into one amp: drive, then a speaker's roll-off */
#define NV 6
#define KS_N 1024
#define KS_M (KS_N - 1)
#define BLK 256
typedef struct {
    float *buf;
    float dl, b, g, prev, s1, ay;
    int mp;                                      /* the pickup: samples between its two looks at the wave */
    float env, env_t, atk_k, rel_k;
    float vph, vinc, vamt, vt;                   /* vibrato: phase, rate, depth now, its depth to come */
    int32_t gate, vwait;                         /* samples held (< 0: by the player; 0 up); until the vibrato */
    float lvl;
    uint32_t age;
    int w;
    uint8_t on, note, player;
} gv_t;
static float ks_buf[NV][KS_N] EN_POOL;
static gv_t gv[NV];
static uint32_t gv_clock;
static float gb[BLK];

static uint16_t loop_pos_now(void);
static void gtr_on(int note, float vel, int32_t gate, float atk, int player)
{
    gv_t *v = 0;
    int i, n, len;
    float f0, per, a, lp = 0.0f, mean = 0.0f, tone = pf(P_TONE), t60, best = 1e9f;
    while (note < 40)
        note += 12;
    while (note > 90)
        note -= 12;
    vel = fm_clampf(vel, 0.05f, 1.0f);
    for (i = 0; i < NV; i++)                     /* the same string again: the old one let go */
        if (gv[i].on && gv[i].note == note && gv[i].env_t > 0.0f) {
            gv[i].env_t = 0.0f;
            gv[i].rel_k = 1.0f - tau(0.05f);
        }
    for (i = 0; i < NV; i++)
        if (!gv[i].on) {
            v = &gv[i];
            break;
        }
    if (!v)                                      /* the quietest (the player's kept) */
        for (i = 0; i < NV; i++) {
            float l = gv[i].lvl * gv[i].env * (gv[i].env_t > 0.0f ? 1.0f : 0.4f) * (gv[i].player ? 4.0f : 1.0f);
            if (l < best) {
                best = l;
                v = &gv[i];
            }
        }
    if (v->on)                                   /* (a stolen string: its old sound gone) */
        for (n = 0; n < KS_N; n++)
            v->buf[n] = 0.0f;
    f0 = mtof((float)note);
    per = EN_SR / f0;
    v->b = 0.26f - 0.2f * tone * (0.7f + 0.3f * vel);   /* the loss filter's weight on the older sample */
    v->dl = per - v->b;
    t60 = fm_clampf(14.0f * fm_exp2f(-((float)note - 40.0f) * (1.0f / 22.0f)), 3.0f, 14.0f) * (1.0f + pf(P_DRIVE));
    v->g = fm_expf(-6.9078f / (t60 * f0));
    v->prev = v->s1 = v->ay = 0.0f;
    v->mp = (int)(per * (0.25f - 0.13f * tone)) + 1;     /* (the neck pickup a quarter along; brighter: nearer the bridge) */
    /* the pluck: the string drawn aside at the pick's place (a triangle: a strong fundamental), smoothed for a soft
     * touch, a little noise for the pick's scrape */
    len = (int)per + 1;
    a = 0.35f + 0.6f * (0.45f * tone + 0.55f * vel) * (atk > 0.1f ? 0.6f : 1.0f);
    {
        float q = 0.14f + 0.1f * frand(), pos, x;
        for (n = 0; n < len; n++) {
            pos = (float)n / per;
            x = pos < q ? pos / q : (1.0f - pos) / (1.0f - q);
            x += noise(&rng) * 0.35f * a;
            lp += (x - lp) * a;
            v->buf[(v->w - 1 - n) & KS_M] = lp;
            mean += lp;
        }
        for (n = 0; n < len; n++) {              /* (once more round, so the smoothing wraps) */
            pos = (float)n / per;
            x = pos < q ? pos / q : (1.0f - pos) / (1.0f - q);
            lp += (x - lp) * a;
            v->buf[(v->w - 1 - n) & KS_M] = lp + noise(&rng) * 0.12f * a;
        }
        mean /= (float)len;
        for (n = 0; n < len; n++)
            v->buf[(v->w - 1 - n) & KS_M] = (v->buf[(v->w - 1 - n) & KS_M] - mean) * 1.1f * vel;
    }
    v->env = 0.0f;
    v->env_t = 1.0f;
    v->atk_k = 1.0f - tau(fm_maxf(atk, 0.002f) * 0.4f);
    v->rel_k = 1.0f - tau(atk > 0.1f ? 0.35f + 0.5f * pf(P_SWELL) : 0.18f);
    v->vph = frand();
    v->vinc = (4.4f + 1.0f * frand()) / EN_SR;
    v->vamt = 0.0f;
    v->vt = pf(P_VIBRATO) * 0.0075f;
    v->vwait = (int32_t)(EN_SR * (0.45f + atk * 0.6f));
    v->gate = gate;
    v->note = (uint8_t)note;
    v->on = 1;
    v->player = (uint8_t)player;
    v->lvl = vel;
    v->age = gv_clock++;
    {                                            /* the note into the screen's log */
        volatile en_logn_t *l = &EN_LOG[en_log_w % EN_NLOG];
        float d = gate > 0 ? (float)gate * (1000.0f / EN_SR) : 2000.0f;
        l->on = en_now_ms ? en_now_ms : 1u;
        l->lg = en_loop_lg;
        l->pos = loop_pos_now();
        l->dur = (uint16_t)fm_minf(d + 300.0f, 20000.0f);
        l->note = (uint8_t)note;
        l->lvl = (uint8_t)fm_clampf(vel * 255.0f, 1.0f, 255.0f);
        l->piece = (uint8_t)en_track_no;
        BARRIER();
        en_log_w = en_log_w + 1u;
    }
    en_notes_played++;
}
static void gtr_up(gv_t *v) { v->gate = 0, v->env_t = 0.0f; }
static void gtr_off_player(int note)
{
    int i;
    for (i = 0; i < NV; i++)
        if (gv[i].on && gv[i].player && gv[i].note == note && gv[i].gate < 0)
            gtr_up(&gv[i]);
}

/* ---------------------------------------------------------------- loop --- */
/* the two decks: the loop at a quarter of the rate (11 kHz), 16 bits; the record head writes at lw, the playback
 * head reads a loop behind it, wavering with the transport */
#define DEC 4
#define FS3 (EN_SR / (float)DEC)
#define LB 88800                                 /* 8 s at 11 kHz, and room for the second head and the wow */
static int16_t loop_buf[LB] EN_POOL;
static int lw;                                   /* the record head */
static int ld, ld_next;                          /* the loop: samples (at 11 kHz); the next piece's */
static int lctr;                                 /* where in the loop: 0 .. ld-1 */
static float l_aa, l_lp, l_hp, l_prevL, l_curL, l_prevR, l_curR, l_upL, l_upR, rec_acc;
static float wph1, wph2, wph3, wph4;
static float fb_base, ride = 1.0f, ride_t = 1.0f, rec_g = 1.0f, rec_t = 1.0f, lofade = 1.0f, lofade_t = 1.0f;
static float lev_acc;
static int lev_n, dec_i;
static uint16_t loop_pos_now(void) { return (uint16_t)(ld > 0 ? (uint32_t)lctr * 65535u / (uint32_t)ld : 0u); }
static void loop_clear(void)
{
    int i;
    for (i = 0; i < LB; i++)
        loop_buf[i] = 0;
    l_aa = l_lp = l_hp = l_prevL = l_curL = l_prevR = l_curR = l_upL = l_upR = rec_acc = 0.0f;
    en_loop_level = 0.0f;
}
static inline float loop_read(float rd)
{
    int i;
    float f, a, b;
    while (rd < 0.0f)
        rd += (float)LB;
    i = (int)rd;
    f = rd - (float)i;
    if (i >= LB)
        i -= LB;
    a = (float)loop_buf[i];
    b = (float)loop_buf[i + 1 < LB ? i + 1 : 0];
    return (a + (b - a) * f) * (1.0f / 20000.0f);
}

/* --------------------------------------------------------------- drone --- */
/* two slots, so a new root fades in as the old one goes: each a root and its fifth (or octave), a soft FM tone */
static struct {
    float ph[3], inc[3], amp, amp_t;
} dr[2];
static int dr_cur;
static float dr_lvl, dr_lvl_t, dr_iph, dr_lp;
static void drone_root(int pc, int dtype)
{
    int r = 36 + ((pc % 12) + 12) % 12;          /* C2 .. B2 */
    float f = mtof((float)r), k;
    if (r > 43)
        f *= 0.5f;                               /* (G#2 and up: an octave down, still above 40 Hz) */
    if (f < 41.0f)
        f *= 2.0f;
    dr[dr_cur].amp_t = 0.0f;
    dr_cur ^= 1;
    k = dtype ? 2.0f : 1.4983f;
    dr[dr_cur].inc[0] = f / EN_SR;
    dr[dr_cur].inc[1] = f * k / EN_SR;
    dr[dr_cur].inc[2] = f * 1.0021f / EN_SR;     /* a hair sharp: a slow beat with the root */
    dr[dr_cur].amp_t = 1.0f;
}

/* -------------------------------------------------------------- spaces --- */
/* the room: four delay lines, a Householder mix, damped; three diffusers before */
#define RV0 2179
#define RV1 2711
#define RV2 3343
#define RV3 3881
#define AP0 223
#define AP1 337
#define AP2 479
static float rv_buf[RV0 + RV1 + RV2 + RV3 + AP0 + AP1 + AP2] EN_POOL;
static float *rv_d[4], *ap_d[3];
static const int RV_N[4] = {RV0, RV1, RV2, RV3}, AP_N[3] = {AP0, AP1, AP2};
static int rv_p[4], ap_p[3];
static float rv_lp[4];
static float bufl[BLK], bufr[BLK], rvin[BLK];

/* -------------------------------------------------------- the sequence --- */
#define NEV 64
enum { E_NOTE, E_FIELD, E_RIDE, E_REC, E_DRONE };
typedef struct {
    int32_t wait, gate;
    float vel, f;
    uint8_t type, note, used;
} ev_t;
static ev_t evq[NEV];
static void sched(int type, int32_t wait, int note, float vel, int32_t gate, float f)
{
    int i;
    for (i = 0; i < NEV; i++)
        if (!evq[i].used) {
            evq[i].used = 1;
            evq[i].type = (uint8_t)type;
            evq[i].wait = wait < 0 ? 0 : wait;
            evq[i].note = (uint8_t)note;
            evq[i].vel = vel;
            evq[i].gate = gate;
            evq[i].f = f;
            return;
        }
}

/* ------------------------------------------------------------ the piece --- */
static struct {
    int mode, jour, jf, field, froot;
    uint16_t fpcs;
    int G, nh;                                   /* slots, half-slots a pass */
    float hs, pass_s;                            /* samples a half-slot, a pass */
    int reg, flavor, leadp, dramt, dtype;
    int pass, build_end, shift1, shift2, decay, ended, bstep, rebuild, rest;
    int call, answer, lband;                     /* the lead: an answer owed (its phrase), its anchor, its band */
    float occ[24];
    float trim;                                  /* the style output level */
} pc;

static int in_field(int n) { return (pc.fpcs >> (((n % 12) + 12) % 12)) & 1; }
static int fstep(int n, int k)                   /* k notes of the field up (or down) from n */
{
    while (k > 0) {
        n++;
        while (!in_field(n))
            n++;
        k--;
    }
    while (k < 0) {
        n--;
        while (!in_field(n))
            n--;
        k++;
    }
    return n;
}
static void set_field(int f)
{
    const field_t *F = &FIELDS[f];
    int i;
    pc.field = f;
    pc.froot = (en_key + F->root) % 12;
    pc.fpcs = 0;
    for (i = 0; i < F->n; i++)
        pc.fpcs |= (uint16_t)(1u << ((pc.froot + F->iv[i]) % 12));
}
static int role_pc(int role)                     /* the field's root, fifth, third (or fourth), or a colour */
{
    const field_t *F = &FIELDS[pc.field];
    int i, n = 0, c[6];
    switch (role) {
    case RO_R: return pc.froot;
    case RO_F: return (pc.froot + 7) % 12;
    case RO_T:
        for (i = 0; i < F->n; i++)
            if (F->iv[i] == 3 || F->iv[i] == 4)
                return (pc.froot + F->iv[i]) % 12;
        return (pc.froot + 5) % 12;              /* (sus: the fourth) */
    default:
        for (i = 0; i < F->n; i++)
            if (F->iv[i] != 0 && F->iv[i] != 7 && F->iv[i] != 3 && F->iv[i] != 4)
                c[n++] = (pc.froot + F->iv[i]) % 12;
        return n ? c[tirand(n)] : (pc.froot + 7) % 12;
    }
}
static int band_lo(int band)
{
    static const int8_t LO[4] = {40, 50, 59, 66};
    int lo = LO[band] + (pc.reg == 1 ? 5 : pc.reg == 2 ? -4 : 0);
    return lo < 40 ? 40 : lo;
}
static int anchor(int role, int band)
{
    int lo = band_lo(band);
    return lo + ((role_pc(role) - lo) % 12 + 12) % 12;
}

static int32_t hum(void) { return (int32_t)((trand() - 0.5f) * 0.024f * EN_SR); }   /* +-12 ms */

static void note_at(float half, int note, float vel, float dur_half, int kind, int role)
{
    float sw = pf(P_SWELL), gate = dur_half * pc.hs, atk;
#ifdef EN_HOST
    if (en_dbg_note)
        en_dbg_note(pc.pass, (int)half, note, vel, role, (int)dur_half);
#endif
    (void)role;
    if (kind == 0)
        atk = fm_minf((0.25f + 2.1f * sw) * (0.6f + 0.4f * trand()), gate / EN_SR * 0.75f);
    else
        atk = 0.004f + 0.05f * sw * sw;
    sched(E_NOTE, (int32_t)(half * pc.hs) + hum() + (int32_t)(0.012f * EN_SR), note, vel, (int32_t)gate, atk);
}

/* a gesture from an anchor at a half-slot (where the loop has the most room); into the occupancy */
static float occ_at(const gest_t *g, int s)
{
    float o = 0.0f;
    int k;
    for (k = 0; k < g->n; k++)
        o += pc.occ[(s + g->g[k].at) % pc.nh];
    return o;
}
static int best_start(const gest_t *g, int first)
{
    int s, best = 0;
    float bo = 1e9f;
    if (first)
        return 0;
    for (s = 0; s < pc.nh; s += 2) {
        float o = occ_at(g, s) + 0.25f * trand();
        if (o < bo)
            bo = o, best = s;
    }
    return best;
}
static void play_gest(const gest_t *g, int anc, int s, float vel, int role)
{
    int k, notes[5], lo = 99, hi = 0, sh = 0;
    for (k = 0; k < g->n; k++) {
        notes[k] = fstep(anc, g->g[k].step);
        lo = notes[k] < lo ? notes[k] : lo;
        hi = notes[k] > hi ? notes[k] : hi;
    }
    if (hi > 88)
        sh = -12;
    else if (lo < 40)
        sh = 12;
    for (k = 0; k < g->n; k++) {
        const gn_t *n = &g->g[k];
        float v = vel * (n->kind ? 0.92f : 1.0f) * (0.94f + 0.08f * trand());
        note_at((float)(s + n->at), notes[k] + sh, v, (float)n->dur, n->kind, role);
        pc.occ[(s + n->at) % pc.nh] += v * (n->kind ? 0.6f : 1.0f);
    }
}
static void build_step(const bstep_t *b, int first)
{
    const gest_t *g = &GEST[b->g];
    int role = b->band == BA_LOW ? R_LOW : b->band == BA_MID ? R_MID : R_HIGH;
    float vel = b->band == BA_LOW ? 0.6f : b->band == BA_TOP ? 0.55f : 0.62f;
    play_gest(g, anchor(b->role, b->band), best_start(g, first), vel + 0.1f * trand(), role);
}

static void plan(void)
{
    float L = (float)ld / FS3, want;
    int np, span;
    want = (float)LEN_MIN[clampi(par[P_LENGTH], 0, 4)] * 60.0f * (0.9f + 0.2f * trand());
    np = (int)(want / L);
    np = np < 16 ? 16 : np;
    pc.build_end = clampi(np * 3 / 10, 6, 14);
    pc.decay = np * 8 / 10;
    if (pc.decay < pc.build_end + 6)
        pc.decay = pc.build_end + 6;
    span = pc.decay - pc.build_end;
    pc.shift1 = span >= 6 ? pc.build_end + span * 33 / 100 : -1;
    pc.shift2 = span >= 10 ? pc.build_end + span * 72 / 100 : -1;
    en_track_len_ms = (uint32_t)(((float)pc.decay + 8.0f) * L * 1000.0f);
}

static void new_piece(void)
{
    uint32_t seed;
    const style_t *s = sty(style_i);
    int k, n, ok[NJ];
    en_track_no++;
    seed = en_track_rand(en_seed_base, en_track_no);
    en_track_seed = seed;
    trng = seed;
    __builtin_memset(&pc, 0, sizeof pc);
    {                                            /* a guitar's keys */
        static const uint8_t GK[8] = {4, 9, 2, 7, 0, 5, 11, 6};
        en_key = GK[tirand(8)];
    }
    for (k = n = 0; k < NJ; k++)
        if (s->modes >> JOURNEYS[k].mode & 1u)
            ok[n++] = k;
    pc.jour = n ? ok[tirand(n)] : 0;
    pc.mode = JOURNEYS[pc.jour].mode;
    pc.jf = 0;
    set_field(JOURNEYS[pc.jour].f[0]);
    pc.reg = s->reg;
    pc.flavor = s->flavor;
    pc.leadp = s->lead;
    pc.dramt = s->drone;
    pc.dtype = s->dtype;
    pc.trim = fm_db2lin((float)TRIM_DB2[(style_i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES] * 0.5f);
    pc.G = s->grid;
    pc.nh = 2 * pc.G;
    pc.call = -1;
    pc.answer = RO_T;
    ld = ld_next = clampi((int)((float)par[P_LOOP] * 0.1f * FS3), (int)(3.0f * FS3), (int)(8.0f * FS3));
    lctr = 0;
    pc.pass_s = (float)ld * (float)DEC;
    pc.hs = pc.pass_s / (float)pc.nh;
    en_loop_ms = (uint16_t)((float)ld * 1000.0f / FS3);
    en_mode = (uint8_t)pc.mode;
    en_pass = 0;
    en_loop_lg = 0.0f;
    plan();
    loop_clear();
    ride = ride_t = 1.0f;
    rec_g = rec_t = 1.0f;
    lofade = lofade_t = 1.0f;
    dr_lvl_t = 0.0f;
    en_track_ms = 0;
    pstart = en_now_ms;
    en_phase = PH_INTRO;
    en_tracks_played++;
}

/* -------------------------------------------------------------- render --- */
static float pass_left;                          /* samples to the next pass */
static int gap_left, ring_left;                  /* the close's ringing, the quiet after: samples */
static float fade = 1.0f, fade_t = 1.0f, fade_rate;
static int skipping;

static void lead_phrase(int ph, int role)
{
    const gest_t *g = &LEAD[ph];
    int s = best_start(g, 0), last = s + g->g[g->n - 1].at + g->g[g->n - 1].dur;
    sched(E_REC, (int32_t)((float)s * pc.hs), 0, 0.0f, 0, 0.42f);
    sched(E_REC, (int32_t)((float)last * pc.hs), 0, 0.0f, 0, 1.0f);
    play_gest(g, anchor(role, pc.lband), s, 0.74f + 0.1f * trand(), R_LEAD);
}

static void shift_to(int f)
{
    set_field(f);
    sched(E_FIELD, 0, 0, 0.0f, 0, (float)f);
    sched(E_RIDE, 0, 0, 0.0f, 0, 0.5f);          /* the old layers ridden down a while */
    sched(E_RIDE, (int32_t)(pc.pass_s * 1.3f), 0, 0.0f, 0, 1.0f);
#ifdef EN_HOST
    if (en_dbg_field)
        en_dbg_field(pc.pass, pc.field, pc.froot, pc.fpcs);
#endif
    play_gest(&GEST[G_HELD], anchor(RO_R, BA_LOW), 0, 0.74f, R_LOW);
    pc.rebuild = 2;
}

/* a pass of the loop: what the guitarist does in it */
static void compose(void)
{
    int p = pc.pass, k;
    float pace = pf(P_PACE), fbn = fb_base * ride;
    if (pc.ended)
        return;
    for (k = 0; k < pc.nh; k++)
        pc.occ[k] *= fbn;
    if (p == 0) {
        sched(E_FIELD, 0, 0, 0.0f, 0, (float)pc.field);
#ifdef EN_HOST
        if (en_dbg_field)
            en_dbg_field(0, pc.field, pc.froot, pc.fpcs);
#endif
    }
    if (p == 1)
        sched(E_DRONE, 0, 0, 0.0f, 0, 1.0f);
    if (en_repeat_on && p >= pc.decay - 1) {     /* repeat: no fade; on to the next field and round again */
        int span = pc.decay - pc.build_end;
        span = span < 8 ? 8 : span;
        pc.decay = p + span + 1;
        pc.shift1 = p;
        pc.shift2 = p + span / 2;
    }
    en_phase = (uint8_t)(p < pc.build_end ? PH_INTRO : p < pc.decay ? PH_BODY : PH_END);
    if (p == pc.shift1 || p == pc.shift2) {     /* to the next field (a short piece: straight to the last) */
        pc.jf = (p == pc.shift2 || pc.shift2 < 0) ? 2 : 1;
        if (JOURNEYS[pc.jour].f[pc.jf] != pc.field)
            shift_to(JOURNEYS[pc.jour].f[pc.jf]);
    } else if (pc.rebuild > 0) {
        build_step(&REBUILD[pc.flavor][2 - pc.rebuild], 0);
        pc.rebuild--;
    } else if (p < pc.build_end) {
        int skip = p >= 3 && (trand() < 0.5f * (1.0f - pace) || en_loop_level > 0.30f);
        if (!skip) {
            build_step(&BUILD[pc.flavor][pc.bstep % NBUILD], p == 0);
            pc.bstep++;
        }
    } else if (p < pc.decay) {                   /* the plateau: a call, its answer, a refresh, or a rest */
        float r = trand(), lp = fm_clampf((0.25f + 0.6f * pace) * (float)pc.leadp * 0.010f, 0.05f, 0.9f);
        if (pc.rest > 0) {
            pc.rest--;
        } else if (pc.call >= 0 && r < 0.85f) {
            lead_phrase(CALL_ANS[pc.call][1], pc.answer);
            pc.call = -1;
            pc.rest = 2 + (pace < 0.5f);
        } else if (r < lp) {
            pc.call = tirand(NA(CALL_ANS));
            pc.answer = tirand(2) ? RO_T : RO_F;
            pc.lband = trand() < 0.6f ? BA_TOP : BA_HIGH;
            lead_phrase(CALL_ANS[pc.call][0], pc.answer);
        } else if (r < lp + 0.15f + 0.35f * pace && en_loop_level < 0.30f) {
            static const bstep_t RF[4] = {{G_HELD, RO_C, BA_HIGH}, {G_HELD, RO_T, BA_MID}, {G_LEAN, RO_F, BA_HIGH},
                                          {G_HELD, RO_R, BA_LOW}};
            build_step(&RF[tirand(4)], 0);
        }
    } else if (p == pc.decay) {                  /* the fade: a last fall home, the drone away, the loop let go */
        play_gest(&GEST[G_FALL], anchor(RO_R, BA_MID), 0, 0.6f, R_MID);
        sched(E_DRONE, (int32_t)(pc.pass_s * 0.5f), 0, 0.0f, 0, 0.0f);
        sched(E_RIDE, 0, 0, 0.0f, 0, 0.92f);
    } else {
        float r = 0.92f - 0.045f * (float)(p - pc.decay);
        int minp = (int)(45.0f * EN_SR / pc.pass_s) + 1;      /* about 45 s of letting go, unless it has gone */
        sched(E_RIDE, 0, 0, 0.0f, 0, r < 0.6f ? 0.6f : r);
        if ((p >= pc.decay + minp && en_loop_level < 0.006f) || p >= pc.decay + minp + 6) {
            pc.ended = 1;
            en_phase = PH_END;
            ring_left = (int)(EN_SR * 4.0f);
            lofade_t = 0.0f;
            ride_t = 0.0f;
            return;
        }
    }
    pc.pass = p + 1;
    en_pass = (uint16_t)pc.pass;
}

static void quiet(void)
{
    int i;
    for (i = 0; i < NV; i++)
        gv[i].on = 0;
    for (i = 0; i < NEV; i++)
        evq[i].used = 0;
    dr[0].amp = dr[1].amp = dr[0].amp_t = dr[1].amp_t = 0.0f;
    dr_lvl = dr_lvl_t = 0.0f;
    loop_clear();
}

static void play_on(int on)
{
    int i;
    if (on && !en_playing) {                     /* the piece anew */
        en_playing = 1;
        en_track_no--;
        quiet();
        new_piece();
        pass_left = EN_SR * 0.3f;
    } else if (!on && en_playing) {              /* resting: nothing new; the strings let go, the loop erased */
        en_playing = 0;
        for (i = 0; i < NEV; i++)
            evq[i].used = 0;
        for (i = 0; i < NV; i++)
            if (gv[i].on && !gv[i].player) {
                gv[i].env_t = 0.0f;
                gv[i].gate = 0;
                gv[i].rel_k = 1.0f - tau(0.3f);
            }
        ride_t = 0.0f;
        lofade_t = 0.0f;
        dr_lvl_t = 0.0f;
        pass_left = 0.0f;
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
            }
            break;
        case C_STYLE: style_i = a % EN_NSTYLES; break;
        case C_PLAY: play_on(a); break;
        case C_SKIP:
            if (en_phase != PH_GAP && !skipping) {
                skipping = 1;
                fade_t = 0.0f;
                fade_rate = 1.0f / (1.5f * EN_SR);
            }
            break;
        case C_REPEAT: en_repeat_on = (uint8_t)(a != 0); break;
        case C_TRACK_SEED_HI: en_seed_base = (en_seed_base & 0xFFFFu) | ub << 16; break;
        case C_TRACK_SEED_LO: en_seed_base = (en_seed_base & 0xFFFF0000u) | ub; break;
        case C_TRACK_NO:
            en_track_no = (uint32_t)a << 16 | ub;
            quiet();
            new_piece();
            pass_left = EN_SR * 0.4f;
            break;
        case C_NOTE:
            if (b > 0)
                gtr_on(a, (float)b * (1.0f / 127.0f), -1, 0.006f + 1.2f * pf(P_SWELL) * pf(P_SWELL), 1);
            else
                gtr_off_player(a);
            break;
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
    for (i = 0; i < NV; i++) {
        int k;
        __builtin_memset(&gv[i], 0, sizeof gv[i]);
        gv[i].buf = ks_buf[i];
        for (k = 0; k < KS_N; k++)
            ks_buf[i][k] = 0.0f;
    }
    quiet();
    style_i = 0;
    skipping = 0;
    fade = fade_t = 1.0f;
    gap_left = ring_left = 0;
    en_track_no = 0;
    en_tracks_played = 0;
    en_notes_played = 0;
    en_repeat_on = 0;
    lw = 0;
    new_piece();
    pass_left = EN_SR * 0.3f;
}

static float hp_l, hp_r, lev, c1, c2, pr, ghp, hs_l1, hs_l2, hs_r1, hs_r2, airg;
static float vu_acc_l, vu_acc_r, gl_acc;
static uint32_t vu_n;

static void render_guitar(uint32_t n)
{
    int i;
    uint32_t j;
    int voices = 0;
    for (j = 0; j < n; j++)
        gb[j] = 0.0f;
    for (i = 0; i < NV; i++) {
        gv_t *v = &gv[i];
        float *buf = v->buf, dl = v->dl, b = v->b, g = v->g, prev = v->prev, env = v->env, et = v->env_t;
        float s1 = v->s1, ay = v->ay, ax;
        float ek = et > env ? v->atk_k : v->rel_k, vph = v->vph, vinc = v->vinc, va = v->vamt, peak = 0.0f;
        float dv = 1.0f + 7.0f * pf(P_DRIVE) * fm_sqrtf(pf(P_DRIVE)), dn = 0.75f / fm_sqrtf(dv);
        int w = v->w, mp = v->mp;
        if (!v->on)
            continue;
        voices++;
        if (v->vwait > 0)
            v->vwait -= (int32_t)n;
        else if (v->gate != 0)                   /* the finger's vibrato, coming in on a held note */
            v->vamt = va + (v->vt - va) * 0.02f;
        for (j = 0; j < n; j++) {
            float dd = dl * (1.0f + va * sn(vph)), d, c, s, y;   /* the period: whole samples, and an allpass */
            int k = (int)(dd - 0.5f);
            d = dd - (float)k;
            c = (1.0f - d) / (1.0f + d);
            s = buf[(w - k) & KS_M];
            ax = c * (s - ay) + s1;
            s1 = s;
            ay = ax;
            y = g * ((1.0f - b) * ax + b * prev);
            prev = ax;
            buf[w] = y;
            y -= buf[(w - mp) & KS_M];          /* the pickup, partway along the string */
            w = (w + 1) & KS_M;
            vph = wrap1(vph + vinc);
            env += (et - env) * ek;
            s = y * dv;                          /* the fuzz before the volume pedal: a soft clip */
            s = s > 1.0f ? 1.0f : s < -1.0f ? -1.0f : s * (1.5f - 0.5f * s * s);
            s *= dn * env * env;
            gb[j] += s;
            peak = fm_maxf(peak, fm_fabsf(y));
        }
        v->w = w, v->prev = prev, v->env = env, v->vph = vph, v->s1 = s1, v->ay = ay;
        v->lvl = peak;
        if (v->gate > 0) {
            v->gate -= (int32_t)n;
            if (v->gate <= 0)
                gtr_up(v);
        }
        if ((et == 0.0f && env < 3e-3f) || peak < 2e-5f) {
            v->on = 0;
            for (j = 0; j < KS_N; j++)
                buf[j] = 0.0f;
        }
    }
    en_voices = (uint8_t)voices;
}

/* the amp, the loop, the drone, the hiss: into the dry buffers and the room's send */
static void render_parts(uint32_t n)
{
    uint32_t j;
    float drive = pf(P_DRIVE), dg = 1.0f + 5.0f * drive * drive, dn = 1.0f / fm_sqrtf(dg);
    float ca = onepole(3200.0f + 5500.0f * pf(P_TONE) - 800.0f * drive, EN_SR), gha = onepole(85.0f, EN_SR);
    float cb = onepole(fm_minf(1.7f * (3200.0f + 5500.0f * pf(P_TONE)), 15000.0f), EN_SR);
    float gG = mix_gain(par[P_MGTR]), gL = mix_gain(par[P_MLOOP]), gD = mix_gain(par[P_MDRONE]);
    float gT = mix_gain(par[P_MTAPE]), wear = pf(P_WEAR), room = pf(P_ROOM), wd = pf(P_WIDTH);
    float send = 0.18f + 0.55f * room, sendL = send * 1.15f;
    float wob = (1.0f + 22.0f * wear * wear + 4.0f * wear) * 0.75f, flut = (0.15f + 1.4f * wear) * 0.75f;   /* (samples) */
    float la = onepole(7000.0f - 3800.0f * fm_powf(wear, 0.7f), FS3), lha = onepole(95.0f + 60.0f * wear, FS3);
    float upa = onepole(4800.0f, EN_SR), aaa = onepole(4600.0f, EN_SR), lsat = 1.0f + 0.6f * wear;
    float hiss = 0.0016f * (0.6f + 0.8f * wear) * gT * airg, hiss_in = 0.00045f * wear * gT;
    float dlp = onepole(700.0f, EN_SR), dramt = (float)pc.dramt * 0.01f;
    float pan = -0.2f * wd, gl = 0.75f * (1.0f - pan) * gG, gr = 0.75f * (1.0f + pan) * gG;
    float offR = 0.019f * FS3, rk = 1.0f - tau(0.6f), fk = 1.0f - tau(0.5f), rck = 1.0f - tau(0.08f);
    float lofk = 1.0f - tau(lofade_t > lofade ? 0.3f : en_playing ? 0.9f : 0.4f), dk = 1.0f - tau(4.0f), dlk = 1.0f - tau(en_playing ? 2.5f : 0.4f);
    float gpeak = 0.0f, pra = onepole(1400.0f, EN_SR), prs = 0.3f + 0.9f * pf(P_TONE);
    fb_base = 0.55f + 0.41f * fm_powf(pf(P_SUSTAIN), 0.6f);
    for (j = 0; j < n; j++) {
        float x = gb[j], y, lo_l, lo_r, d = 0.0f, hl, hr, fr;
        /* the amp: a low cut, the drive, the speaker */
        ghp += (x - ghp) * gha;
        x -= ghp;
        y = fm_tanhf(x * dg * 1.6f) * dn * 0.62f;
        c1 += (y - c1) * ca;
        c2 += (c1 - c2) * cb;
        pr += (c2 - pr) * pra;                   /* presence: the top lifted */
        y = c2 + (c2 - pr) * prs;
        gpeak = fm_maxf(gpeak, fm_fabsf(y));
        /* into the loop at a quarter of the rate (a low pass first) */
        ride += (ride_t - ride) * (ride_t < ride ? fk : rk);
        rec_g += (rec_t - rec_g) * rck;
        l_aa += (y * rec_g - l_aa) * aaa;
        rec_acc += l_aa;
        if (++dec_i >= DEC) {
            float in = rec_acc * (1.0f / (float)DEC), wv, rd, r, r2, fb;
            dec_i = 0;
            rec_acc = 0.0f;
            /* the transport: wow (two slow), flutter (fast); the second head a little behind, wavering apart */
            wv = wob * (1.0f + 0.62f * sn(wph1) + 0.38f * sn(wph2)) + flut * (1.0f + sn(wph3));
            wph1 = wrap1(wph1 + 0.31f / FS3);
            wph2 = wrap1(wph2 + 0.73f / FS3);
            wph3 = wrap1(wph3 + 6.1f / FS3);
            wph4 = wrap1(wph4 + 0.23f / FS3);
            rd = (float)lw - (float)ld - wv;
            r = loop_read(rd);
            r2 = loop_read(rd - offR - wob * 0.7f * (1.0f + sn(wph4)));
            /* the tape: highs and lows lost each pass */
            l_lp += (r - l_lp) * la;
            l_hp += (l_lp - l_hp) * lha;
            r = l_lp - l_hp;
            fb = fb_base * ride;
            x = in + r * fb + noise(&nrng) * hiss_in;
            x = fm_tanhf(x * lsat) / lsat;
            {
                int32_t q = (int32_t)(x * 20000.0f);
                loop_buf[lw] = (int16_t)(q > 32767 ? 32767 : q < -32767 ? -32767 : q);
            }
            if (++lw >= LB)
                lw = 0;
            if (++lctr >= ld)
                lctr = 0;
            lofade += (lofade_t - lofade) * lofk * (float)DEC;
            l_prevL = l_curL;
            l_prevR = l_curR;
            l_curL = r * lofade;
            l_curR = (r2 - (r2 - r) * (1.0f - wd)) * lofade;
            lev_acc += r * r;
            if (++lev_n >= 2048) {
                en_loop_level = fm_sqrtf(lev_acc * (1.0f / 2048.0f)) * 2.0f;
                lev_acc = 0.0f;
                lev_n = 0;
            }
        }
        fr = (float)dec_i * (1.0f / (float)DEC);
        l_upL += (l_prevL + (l_curL - l_prevL) * fr - l_upL) * upa;
        l_upR += (l_prevR + (l_curR - l_prevR) * fr - l_upR) * upa;
        lo_l = l_upL * gL * 0.95f;
        lo_r = l_upR * gL * 0.95f;
        /* the drone */
        if (dr_lvl > 1e-4f || dr_lvl_t > 0.0f) {
            int s;
            float ix = 0.10f + 0.06f * sn(dr_iph);
            for (s = 0; s < 2; s++)
                if (dr[s].amp > 1e-4f || dr[s].amp_t > 0.0f) {
                    float a = dr[s].ph[0], b2 = dr[s].ph[1], c = dr[s].ph[2];
                    d += dr[s].amp * (sn(a + ix * sn(a)) + 0.55f * sn(b2 + ix * 0.7f * sn(b2)) + 0.45f * sn(c));
                    dr[s].ph[0] = wrap1(a + dr[s].inc[0]);
                    dr[s].ph[1] = wrap1(b2 + dr[s].inc[1]);
                    dr[s].ph[2] = wrap1(c + dr[s].inc[2]);
                    dr[s].amp += (dr[s].amp_t - dr[s].amp) * dk;
                }
            dr_iph = wrap1(dr_iph + 0.05f / EN_SR);
            dr_lvl += (dr_lvl_t - dr_lvl) * dlk;
            dr_lp += (d * dr_lvl * dramt * 0.045f - dr_lp) * dlp;
            d = dr_lp * gD;
        }
        /* the hiss in the room: two noises, a little band */
        {
            float a = noise(&nrng), b2 = noise(&nrng2);
            hs_l1 += (a - hs_l1) * 0.55f;
            hs_l2 += (hs_l1 - hs_l2) * 0.06f;
            hs_r1 += (b2 - hs_r1) * 0.55f;
            hs_r2 += (hs_r1 - hs_r2) * 0.06f;
            hl = (hs_l1 - hs_l2) * hiss;
            hr = (hs_r1 - hs_r2) * hiss;
        }
        bufl[j] = y * gl + lo_l + d + hl;
        bufr[j] = y * gr + lo_r + d + hr;
        rvin[j] = y * gG * send + (lo_l + lo_r) * 0.5f * sendL + d * 0.4f * send;
    }
    gl_acc = gpeak;
}

static void render_room(uint32_t n)
{
    uint32_t j;
    float room = pf(P_ROOM), g = 0.62f + 0.33f * room, damp = 0.2f + 0.25f * (1.0f - pf(P_TONE)), wet = 0.55f;
    for (j = 0; j < n; j++) {
        float in = rvin[j], x[4], sum, yl, yr;
        int i;
        for (i = 0; i < 3; i++) {
            float *d = ap_d[i], v = d[ap_p[i]], w = in + 0.62f * v;
            d[ap_p[i]] = w;
            in = v - 0.62f * w;
            if (++ap_p[i] >= AP_N[i])
                ap_p[i] = 0;
        }
        for (i = 0; i < 4; i++)
            x[i] = rv_d[i][rv_p[i]];
        sum = (x[0] + x[1] + x[2] + x[3]) * 0.5f;
        for (i = 0; i < 4; i++) {
            float y = (x[i] - sum) * g;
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
    float hp_a = onepole(28.0f, EN_SR), lv_rel = tau(0.6f), lv_att = 1.0f - tau(0.001f);
    for (j = 0; j < n; j++) {
        float l = bufl[j] * fade, r = bufr[j] * fade, x, vol;
        fade = fade < fade_t ? fm_minf(fade + fade_rate, fade_t) : fm_maxf(fade - fade_rate, fade_t);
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
        out[2 * j] = (int32_t)(fm_tanhf(l) * 7350000.0f);
        out[2 * j + 1] = (int32_t)(fm_tanhf(r) * 7350000.0f);
    }
}

static void fire(ev_t *e)
{
    switch (e->type) {
    case E_NOTE: gtr_on(e->note, e->vel, e->gate, e->f, 0); break;
    case E_FIELD:
        en_field = (uint8_t)e->f;
        en_chord_root = (uint8_t)pc.froot;
        en_chord_pcs = pc.fpcs;
        if (en_field == pc.field)
            drone_root(pc.froot, pc.dtype);
        break;
    case E_RIDE: ride_t = e->f; break;
    case E_REC: rec_t = e->f; break;
    case E_DRONE: dr_lvl_t = e->f; break;
    default: break;
    }
}

static void clock_ms(uint32_t k)
{
    ms_rem += k * 1000u;
    en_now_ms += ms_rem / 44100u;
    ms_rem %= 44100u;
}

void en_render(int32_t *out, uint32_t n, uint32_t gain_q12)
{
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 1.5f * pc.trim;
    drain();
    while (n) {
        uint32_t k = n > BLK ? BLK : n;
        int i, seq = 0;
        if (en_playing) {
            if (en_phase == PH_GAP) {
                if (gap_left <= 0) {
                    fade = fade_t = 1.0f;
                    new_piece();
                    pass_left = EN_SR * 0.3f;
                } else if ((int)k > gap_left) {
                    k = (uint32_t)gap_left;
                }
            } else if (skipping && fade < 0.002f) {   /* skipped: faded out, a short quiet */
                quiet();
                skipping = 0;
                en_phase = PH_GAP;
                gap_left = (int)(EN_SR * 1.2f);
            } else if (pc.ended) {
                if (ring_left <= (int)k) {       /* the loop has gone: the quiet */
                    ring_left = 0;
                    en_phase = PH_GAP;
                    gap_left = (int)(EN_SR * 2.0f);
                } else {
                    ring_left -= (int)k;
                }
            } else {
                if (pass_left <= 0.0f) {
                    compose();
                    pass_left += pc.pass_s;
                }
                if (!pc.ended) {
                    seq = 1;
                    if ((float)k > pass_left)
                        k = (uint32_t)pass_left + 1u;
                }
            }
        }
        for (i = 0; i < NEV; i++)                /* events due now fire; the chunk ends at the next one */
            if (evq[i].used) {
                if (evq[i].wait <= 0) {
                    fire(&evq[i]);
                    evq[i].used = 0;
                } else if ((uint32_t)evq[i].wait < k) {
                    k = (uint32_t)evq[i].wait;
                }
            }
        if (k > n)
            k = n;
        if (k == 0)
            k = 1;
        for (i = 0; i < NEV; i++)
            if (evq[i].used)
                evq[i].wait -= (int32_t)k;
        if (seq)
            pass_left -= (float)k;
        if (en_playing && en_phase == PH_GAP)
            gap_left -= (int)k;
        clock_ms(k);
        if (en_playing && en_phase != PH_GAP)    /* the piece's time: held while resting */
            en_track_ms = en_now_ms - pstart;
        else
            pstart = en_now_ms - en_track_ms;
        airg += ((en_playing ? 1.0f : 0.0f) - airg) * fm_minf((float)k / (EN_SR * 0.8f), 1.0f);
        render_guitar(k);
        render_parts(k);
        render_room(k);
        render_bus(out, k, gain);
        {                                        /* the loop's gain so far, and where the tape is */
            float fb = fb_base * ride;
            en_loop_lg = en_loop_lg + fm_logf(fm_maxf(fb, 0.01f)) * (float)k / (pc.pass_s > 1.0f ? pc.pass_s : 1.0f);
            en_loop_pos = loop_pos_now();
#ifdef EN_HOST
            en_dbg_fb = fb;
#endif
        }
        en_gtr_level = en_gtr_level + (fm_minf(gl_acc * 3.0f, 1.0f) - en_gtr_level) * 0.2f;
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
