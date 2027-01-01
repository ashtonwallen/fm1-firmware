/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * WARM CIRCUITS: ashtonwallen, 2026 */
/* The instrument (warm.h). One compilation unit, -O2: this file (the parameters, the sounds, the presets, the voices,
 * the effects, the render), the written material (warm_tunes.c) and the arranger that plays it, a bar at a time
 * (warm_band.c). The command queue and the render's shape are AMB-1's. */
#include "warm.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")
#define NA(a) (int)(sizeof a / sizeof a[0])

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Tempo", 60, 140, 90},  {"Beat", 0, 100, 60},   {"Tone", 0, 100, 50},   {"Drift", 0, 100, 40},
    {"Echo", 0, 100, 35},    {"Room", 0, 100, 40},   {"Swing", 0, 100, 50},  {"Warmth", 0, 100, 40},
    {"Width", 0, 100, 60},   {"Length", 0, 4, 2},    {"Keys", 0, 3, 0},
    {"Melody", MIX_OFF, 6, 0}, {"Pads", MIX_OFF, 6, 0}, {"Bass", MIX_OFF, 6, 0}, {"Drums", MIX_OFF, 6, 0},
};
const en_param_t *en_param_info(int i) { return (i >= 0 && i < P_NPARAMS) ? &PARAMS[i] : &PARAMS[0]; }
static const uint8_t LEN_MIN[5] = {2, 3, 4, 6, 8};
static const char *const KEYS_NAME[4] = {"Melody", "Second", "Bell", "E.Piano"};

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
    if (i >= P_MELODY && i <= P_DRUMS) {
        if (v <= MIX_OFF) {
            put_s(buf, "Off");
            return;
        }
        if (v)
            *buf++ = v < 0 ? '-' : '+';
        put_s(put_u(buf, (uint32_t)(v < 0 ? -v : v)), " dB");
    } else if (i == P_LENGTH) {
        put_s(put_u(buf, LEN_MIN[v < 0 ? 0 : v > 4 ? 4 : v]), " min");
    } else if (i == P_KEYS) {
        put_s(buf, KEYS_NAME[v & 3]);
    } else if (i == P_BEAT && v == 0) {
        put_s(buf, "None");
    } else {
        put_u(buf, (uint32_t)(v < 0 ? 0 : v));
    }
}
float en_mix_gain(int v) { return v <= MIX_OFF ? 0.0f : fm_db2lin((float)v); }

static const char *const MODE_NAME[MODE_N] = {"Lydian", "Dorian", "minor", "major", "Mixolydian"};
const char *en_mode_name(int m) { return MODE_NAME[(unsigned)m < MODE_N ? m : 0]; }
static const char *const SECTION_NAME[S_N] = {"Intro", "Tune", "Answer", "Groove", "Break", "Out", "End", "Gap"};
const char *en_section_name(int s) { return SECTION_NAME[(unsigned)s < S_N ? s : 0]; }

#include "warm_tunes.c"
int en_ntunes(void) { return T_N; }
const char *en_title(int t) { return TUNES[(unsigned)t < T_N ? t : 0].name; }

/* ------------------------------------------------------------- sounds --- */
enum { W_TRI, W_SAW, W_SQR, W_PUL, W_REED, W_STR, W_CHO, W_ORG, W_N };
/* a lead's sound. kern 0: two wavetable oscillators (r2: the second's ratio, det: cents apart) through a low-pass
 * with its own envelope (fatt, fdec: seconds; fenv: octaves); kern 1: two detuned sines under one modulator (ratio,
 * idx falling to isus), and a small high partial (tr, tl, td) at the strike */
typedef struct {
    const char *name;
    uint8_t kern, w1, w2;
    int8_t oct;
    float m2, det, r2;
    float fc, fenv, fatt, fdec, k;
    float a, d, s, r;
    float vib, vdel, glide, noise;
    float ratio, idx, isus, idec, tr, tl, td;
    float gain, ech, rev;
} patch_t;
enum { L_SQUARE, L_SAW, L_BOX, L_TINE, L_FLUTE, L_GLASS, L_REED, L_PLUCK, L_SINE, L_HORN, L_THUMB, L_N };
static const patch_t PATCH[L_N] = {
    {"square", 0, W_SQR, W_SQR, 0, 0.45f, 6.0f, 1.0f, 1300.0f, 1.3f, 0.004f, 0.30f, 1.25f, 0.012f, 0.5f, 0.62f, 0.22f,
     9.0f, 0.35f, 0.028f, 0.0f, 0, 0, 0, 0, 0, 0, 0, 0.50f, 0.40f, 0.30f},
    {"saw", 0, W_SAW, W_SAW, 0, 0.50f, 8.0f, 1.0f, 950.0f, 1.6f, 0.010f, 0.45f, 1.15f, 0.018f, 0.8f, 0.58f, 0.28f,
     8.0f, 0.40f, 0.036f, 0.0f, 0, 0, 0, 0, 0, 0, 0, 0.46f, 0.36f, 0.34f},
    {"music box", 1, 0, 0, 1, 0.40f, 4.0f, 1.0f, 0, 0, 0, 0, 1.0f, 0.002f, 1.3f, 0.0f, 0.50f,
     0.0f, 0.0f, 0.0f, 0.0f, 4.0f, 0.55f, 0.05f, 0.10f, 6.27f, 0.10f, 0.045f, 0.49f, 0.42f, 0.42f},
    {"tines", 1, 0, 0, 0, 0.45f, 5.0f, 1.0f, 0, 0, 0, 0, 1.0f, 0.003f, 1.7f, 0.0f, 0.22f,
     0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.25f, 0.30f, 0.55f, 14.0f, 0.045f, 0.07f, 0.63f, 0.34f, 0.32f},
    {"flute", 0, W_TRI, W_TRI, 0, 0.16f, 3.0f, 2.0f, 2600.0f, 0.5f, 0.030f, 0.50f, 1.4f, 0.045f, 0.4f, 0.86f, 0.15f,
     13.0f, 0.30f, 0.020f, 0.035f, 0, 0, 0, 0, 0, 0, 0, 0.48f, 0.36f, 0.42f},
    {"glass", 1, 0, 0, 0, 0.45f, 4.0f, 1.0f, 0, 0, 0, 0, 1.0f, 0.005f, 1.9f, 0.0f, 0.45f,
     0.0f, 0.0f, 0.0f, 0.0f, 3.0f, 0.60f, 0.12f, 0.45f, 7.0f, 0.04f, 0.10f, 0.52f, 0.42f, 0.44f},
    {"reed", 0, W_REED, W_REED, 0, 0.40f, 5.0f, 1.0f, 2000.0f, 0.5f, 0.020f, 0.60f, 1.3f, 0.030f, 0.5f, 0.82f, 0.13f,
     8.0f, 0.25f, 0.0f, 0.012f, 0, 0, 0, 0, 0, 0, 0, 0.42f, 0.34f, 0.34f},
    {"pluck", 0, W_SAW, W_SQR, 0, 0.45f, 6.0f, 1.0f, 420.0f, 2.7f, 0.001f, 0.15f, 0.95f, 0.003f, 0.42f, 0.10f, 0.20f,
     0.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0, 0, 0, 0, 0, 0.69f, 0.46f, 0.30f},
    {"sine", 1, 0, 0, 0, 0.35f, 5.0f, 1.0f, 0, 0, 0, 0, 1.0f, 0.035f, 0.6f, 0.85f, 0.26f,
     11.0f, 0.35f, 0.055f, 0.0f, 2.0f, 0.28f, 0.22f, 0.40f, 0.0f, 0.0f, 0.1f, 0.49f, 0.40f, 0.44f},
    {"horn", 0, W_SAW, W_SAW, 0, 0.50f, 6.0f, 1.0f, 480.0f, 1.7f, 0.110f, 0.90f, 1.2f, 0.050f, 0.9f, 0.72f, 0.26f,
     7.0f, 0.45f, 0.030f, 0.0f, 0, 0, 0, 0, 0, 0, 0, 0.47f, 0.30f, 0.40f},
    {"thumb piano", 1, 0, 0, 0, 0.35f, 4.0f, 1.0f, 0, 0, 0, 0, 1.0f, 0.002f, 0.85f, 0.0f, 0.25f,
     0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 0.42f, 0.08f, 0.09f, 5.40f, 0.15f, 0.05f, 0.64f, 0.36f, 0.34f},
};

/* the pads: two waves a key, one filter for the lot, the ensemble (at half the rate: nothing of theirs is above
 * 6 kHz) */
typedef struct {
    const char *name;
    uint8_t w1, w2;
    float m2, det, fc, lfo, a, r, ens, trem, gain;
} pad_t;
enum { PD_STRINGS, PD_SAWS, PD_CHOIR, PD_ORGAN, PD_HOLLOW, PD_N };
static const pad_t PADS[PD_N] = {
    {"strings", W_STR, W_STR, 0.9f, 4.0f, 2600.0f, 0.30f, 0.32f, 0.90f, 1.0f, 0.0f, 0.55f},
    {"soft saws", W_SAW, W_SAW, 1.0f, 11.0f, 760.0f, 0.55f, 0.55f, 1.20f, 0.5f, 0.0f, 0.62f},
    {"choir", W_CHO, W_CHO, 1.0f, 8.0f, 3400.0f, 0.20f, 0.45f, 1.10f, 0.8f, 0.0f, 0.52f},
    {"organ", W_ORG, W_TRI, 0.7f, 3.0f, 2300.0f, 0.20f, 0.10f, 0.55f, 0.6f, 0.22f, 0.50f},
    {"hollow", W_SQR, W_SQR, 0.9f, 8.0f, 900.0f, 0.45f, 0.50f, 1.20f, 0.6f, 0.0f, 0.70f},
};

typedef struct {
    const char *name;
    float sub, wl;
    uint8_t w;
    float fc, fenv, fdec, d, s, drive, gain;
} bpatch_t;
enum { BS_ROUND, BS_RUBBER, BS_SQUARE, BS_HUM, BS_N };
static const bpatch_t BPATCH[BS_N] = {
    {"round", 1.0f, 0.36f, W_SQR, 300.0f, 0.9f, 0.20f, 1.8f, 0.75f, 1.2f, 0.60f},
    {"rubber", 0.85f, 0.50f, W_SAW, 210.0f, 1.9f, 0.16f, 0.9f, 0.55f, 1.4f, 0.58f},
    {"square", 0.80f, 0.45f, W_SQR, 260.0f, 1.1f, 0.30f, 1.4f, 0.70f, 1.3f, 0.56f},
    {"hum", 1.0f, 0.35f, W_ORG, 330.0f, 0.9f, 0.50f, 2.4f, 0.80f, 1.3f, 0.56f},
};

/* the kits */
typedef struct {
    const char *name;
    float kf0, kf1, kpd, kad, kcl, kg;           /* kick: from, to (Hz), the sweep's time, the decay, the click */
    float sf, std, snf, snd, stn, snn, sg;       /* snare: its skin, its wires' band, their decays and levels */
    float hf, hcd, hod, hmet, hg;                /* hats: band, closed and open decays, metal against noise */
    uint8_t clap;                                /* "c" is a clap, else a rim */
    float bf;                                    /* the blips' octave */
    float lp;                                    /* the whole kit's top (Hz) */
} kit_t;
enum { KT_SOFT, KT_BOX, KT_ELEC, KT_DARK, KT_N };
static const kit_t KIT[KT_N] = {
    {"soft", 150.0f, 49.0f, 0.030f, 0.30f, 0.20f, 0.92f, 196.0f, 0.075f, 2400.0f, 0.110f, 0.50f, 0.70f, 0.52f, 6600.0f,
     0.026f, 0.16f, 0.45f, 0.32f, 0, 1.0f, 14000.0f},
    {"box", 175.0f, 56.0f, 0.022f, 0.19f, 0.34f, 0.90f, 214.0f, 0.060f, 2000.0f, 0.135f, 0.60f, 0.85f, 0.56f, 5900.0f,
     0.032f, 0.20f, 0.25f, 0.33f, 0, 1.0f, 13000.0f},
    {"electro", 210.0f, 52.0f, 0.026f, 0.24f, 0.38f, 0.90f, 186.0f, 0.090f, 2900.0f, 0.120f, 0.45f, 0.80f, 0.50f,
     7400.0f, 0.022f, 0.15f, 0.55f, 0.25f, 1, 2.0f, 15000.0f},
    {"dark", 130.0f, 46.0f, 0.036f, 0.36f, 0.06f, 0.95f, 172.0f, 0.090f, 1500.0f, 0.160f, 0.65f, 0.70f, 0.58f, 4800.0f,
     0.034f, 0.18f, 0.20f, 0.32f, 0, 0.5f, 10000.0f},
};

/* ------------------------------------------------------------- presets --- */
#define NT 7
typedef struct {
    const char *name;
    uint8_t v[P_NSTYLE];                         /* Tempo Beat Tone Drift, Echo Room Swing Warmth, Width */
    uint8_t tunes[NT];                           /* T_*, the first its own; 255 ends it */
    uint8_t beats[3];
    uint8_t lead[3], second[3], arp[2], pad[2], bass[2], kit;
    uint8_t forms;                               /* which plans (bits, warm_band.c) */
    uint8_t arpch;                               /* how often an arpeggio joins, % */
    uint8_t look;                                /* the screen's light */
} style_t;
#define XX 255
static const style_t STYLES[EN_NSTYLES] = {
    {"Lemon Battery", {88, 60, 50, 40, 35, 40, 50, 40, 60},
     {T_HERON, T_BRIDGE, T_CURTAIN, T_TERM, T_SHEEP, T_GLOW, XX}, {G_DESK, G_DESK, G_CLAVE},
     {L_SQUARE, L_SAW, L_FLUTE}, {L_BOX, L_TINE, L_BOX}, {L_BOX, L_PLUCK}, {PD_STRINGS, PD_SAWS}, {BS_ROUND, BS_RUBBER},
     KT_BOX, 0x07, 50, 0},
    {"Library Van", {80, 50, 45, 55, 30, 45, 50, 55, 55},
     {T_SCHOOL, T_HORSE, T_MONEY, T_CURTAIN, T_BUTTON, T_HERON, XX}, {G_LAZY, G_MARCH, G_LAZY},
     {L_FLUTE, L_REED, L_HORN}, {L_TINE, L_GLASS, L_REED}, {L_THUMB, L_BOX}, {PD_STRINGS, PD_ORGAN},
     {BS_ROUND, BS_HUM}, KT_DARK, 0x0B, 30, 1},
    {"Double Maths", {114, 70, 60, 30, 40, 30, 50, 30, 65},
     {T_DYNAMO, T_ROBOT, T_MINNOW, T_HOP, T_LOCK, T_EXT, XX}, {G_ELEC, G_ELEC, G_FOUR},
     {L_SQUARE, L_PLUCK, L_SQUARE}, {L_GLASS, L_BOX, L_SAW}, {L_PLUCK, L_SQUARE}, {PD_STRINGS, PD_HOLLOW},
     {BS_RUBBER, BS_SQUARE}, KT_ELEC, 0x07, 70, 2},
    {"Ribbon Cable", {104, 75, 55, 35, 40, 35, 50, 35, 65},
     {T_LOCK, T_MINNOW, T_STAIR, T_TERM, T_EXT, T_SHEEP, XX}, {G_BROKE, G_CLAVE, G_BROKE},
     {L_TINE, L_REED, L_SQUARE}, {L_SAW, L_FLUTE, L_BOX}, {L_GLASS, L_THUMB}, {PD_SAWS, PD_STRINGS},
     {BS_RUBBER, BS_ROUND}, KT_BOX, 0x07, 45, 2},
    {"Wobbly Tooth", {84, 40, 55, 60, 40, 50, 50, 30, 60},
     {T_BUTTON, T_HORSE, T_GLOW, T_HOP, T_FERRY, T_ATLAS, XX}, {G_TOY, G_TOY, G_PULSE},
     {L_BOX, L_THUMB, L_BOX}, {L_FLUTE, L_SINE, L_REED}, {L_THUMB, L_GLASS}, {PD_ORGAN, PD_CHOIR},
     {BS_ROUND, BS_HUM}, KT_SOFT, 0x0D, 20, 3},
    {"Balsa Glider", {122, 55, 55, 30, 50, 55, 50, 30, 80},
     {T_PYLON, T_DYNAMO, T_ROBOT, T_UNDER, T_WET, XX, XX}, {G_FOUR, G_FOUR, G_STEP},
     {L_SAW, L_SINE, L_HORN}, {L_BOX, L_GLASS, L_PLUCK}, {L_PLUCK, L_GLASS}, {PD_SAWS, PD_STRINGS},
     {BS_ROUND, BS_RUBBER}, KT_SOFT, 0x06, 90, 1},
    {"Fuse Wire", {126, 65, 42, 45, 50, 55, 50, 55, 65},
     {T_UNDER, T_LEVEL, T_WET, T_STAIR, T_EXT, XX, XX}, {G_HALF, G_HALF, G_HALF},
     {L_SINE, L_HORN, L_SAW}, {L_GLASS, L_TINE, L_FLUTE}, {L_GLASS, L_PLUCK}, {PD_HOLLOW, PD_CHOIR},
     {BS_SQUARE, BS_ROUND}, KT_DARK, 0x07, 35, 1},
    {"Overhead Light", {75, 0, 45, 50, 45, 70, 50, 40, 80},
     {T_BATHS, T_ATLAS, T_CEIL, T_BUNK, T_GLOW, T_SCHOOL, XX}, {G_PULSE, G_PULSE, G_DUB},
     {L_TINE, L_HORN, L_SINE}, {L_SINE, L_BOX, L_FLUTE}, {L_GLASS, L_BOX}, {PD_STRINGS, PD_SAWS},
     {BS_HUM, BS_ROUND}, KT_SOFT, 0x10, 40, 3},
    {"Anorak", {128, 65, 50, 40, 45, 45, 50, 35, 70},
     {T_WET, T_LEVEL, T_PYLON, T_STAIR, T_UNDER, XX, XX}, {G_STEP, G_STEP, G_BROKE},
     {L_SQUARE, L_TINE, L_SAW}, {L_TINE, L_SINE, L_BOX}, {L_THUMB, L_PLUCK}, {PD_STRINGS, PD_HOLLOW},
     {BS_ROUND, BS_SQUARE}, KT_ELEC, 0x07, 45, 1},
    {"Satchel", {94, 70, 55, 40, 30, 30, 60, 45, 55},
     {T_MONEY, T_SHEEP, T_BRIDGE, T_LOCK, T_HERON, T_HOP, XX}, {G_SWUNG, G_DESK, G_SWUNG},
     {L_REED, L_TINE, L_SAW}, {L_THUMB, L_SQUARE, L_TINE}, {L_THUMB, L_BOX}, {PD_ORGAN, PD_SAWS},
     {BS_RUBBER, BS_SQUARE}, KT_BOX, 0x07, 30, 0},
    {"Gerbil Wheel", {118, 75, 65, 25, 45, 35, 50, 25, 75},
     {T_MINNOW, T_HOP, T_DYNAMO, T_STAIR, T_ROBOT, T_EXT, XX}, {G_BROKE, G_ELEC, G_HALF},
     {L_PLUCK, L_THUMB, L_BOX}, {L_SINE, L_SQUARE, L_HORN}, {L_BOX, L_PLUCK}, {PD_HOLLOW, PD_STRINGS},
     {BS_SQUARE, BS_RUBBER}, KT_ELEC, 0x06, 85, 2},
    {"Solder Smoke", {76, 50, 42, 50, 65, 60, 50, 50, 65},
     {T_BUNK, T_BRIDGE, T_FERRY, T_CEIL, T_BATHS, T_SCHOOL, XX}, {G_DUB, G_SLOW, G_DUB},
     {L_SAW, L_TINE, L_SINE}, {L_FLUTE, L_GLASS, L_THUMB}, {L_GLASS, L_THUMB}, {PD_SAWS, PD_HOLLOW},
     {BS_ROUND, BS_SQUARE}, KT_DARK, 0x0B, 30, 3},
    {"Conkers", {96, 60, 60, 50, 30, 50, 50, 40, 60},
     {T_FERRY, T_BUTTON, T_TERM, T_HORSE, T_SCHOOL, T_MONEY, XX}, {G_CLAVE, G_MARCH, G_TOY},
     {L_THUMB, L_FLUTE, L_TINE}, {L_REED, L_BOX, L_SINE}, {L_THUMB, L_GLASS}, {PD_CHOIR, PD_STRINGS},
     {BS_ROUND, BS_HUM}, KT_SOFT, 0x07, 35, 0},
};
static const style_t *sty(int i) { return &STYLES[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return sty(i)->name; }
int en_style_look(int i) { return sty(i)->look; }
void en_style_recipe(int i, int16_t *par)
{
    int k;
    for (k = 0; k < P_NSTYLE; k++)
        par[k] = sty(i)->v[k];
}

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
volatile uint8_t en_playing, en_phase, en_repeat_on, en_tune, en_key, en_mode, en_bpm = 90, en_section;
volatile uint8_t en_nsec = 1, en_sec, en_form[EN_MAXSEC], en_bar, en_nbar = 8, en_step, en_nstep = 16;
volatile uint16_t en_pat[4], en_chord_pcs;
volatile uint8_t en_mel_note = 72, en_ctr_note = 60, en_bass_note = 36, en_mel_on, en_ctr_on, en_pad_note[4], en_npad;
volatile uint8_t en_hits[NHITS], en_voices, en_scope_w;
volatile int8_t en_scope[EN_SCOPE];
volatile uint32_t en_track_no, en_seed_base = 0x57415231u, en_track_ms, en_track_len_ms;
volatile float en_vu_l, en_vu_r;
volatile uint32_t en_now_ms, en_notes_played, en_tracks_played;
#ifdef EN_HOST
void (*en_dbg_note)(int bar, int step, int note, float vel, int role, int len);
void (*en_dbg_chord)(int bar, int bass, const int *n, int k);
void (*en_dbg_mark)(int bar, int section, int secbar, const char *what);
#endif

static int16_t par[P_NPARAMS];
static int style_i;
static uint32_t rng = 0x9E3779B9u, nrng = 0x2545F491u, trng = 1u;
static uint32_t ms_rem, pstart;                  /* pstart: the piece's start on the clock */
static float mixg[4] = {1.0f, 1.0f, 1.0f, 1.0f}; /* the mix levels, smoothed */
static float tonek = 1.0f;                       /* Tone, as a factor on the filters */
static float fade = 1.0f, fade_t = 1.0f, fade_rate;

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
static int tirand(int n) { return n > 0 ? (int)((xs(&trng) >> 8) % (uint32_t)n) : 0; }   /* the piece's own */
static inline float noise(void) { return (float)(int32_t)xs(&nrng) * (1.0f / 2147483648.0f); }
static float pf(int p) { return (float)par[p] * 0.01f; }

#define SN 1024
static float SINT[SN + 1];
static inline __attribute__((always_inline)) float sn(float ph)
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
static inline float onepole(float fc) { return 1.0f - fm_expf(-FM_TWO_PI * fc / EN_SR); }
static inline float softclip(float x)            /* smooth to +-1, straight for small */
{
    x = fm_clampf(x, -1.5f, 1.5f);
    return x - x * x * x * (4.0f / 27.0f);
}

/* the wavetables: a cycle of each wave, with fewer harmonics for each higher octave */
#define WN 512
#define WB 4
static int16_t WT[W_N][WB][WN + 1] EN_POOL;
static const uint8_t WB_H[WB] = {40, 20, 10, 5};
#define WSCALE (1.0f / 12000.0f)                 /* the tables' rms 0.5 */
static float wave_amp(int w, int n, float f0)    /* harmonic n's level; f0: about where the table is played (Hz) */
{
    static const float ORG[8] = {1.0f, 0.55f, 0.32f, 0.18f, 0.0f, 0.10f, 0.0f, 0.06f};
    static const float REED[8] = {1.0f, 0.62f, 0.85f, 0.44f, 0.55f, 0.30f, 0.26f, 0.14f};
    float x = (float)n, r = 1.0f / x, hz = x * f0, a;
    int odd = n & 1;
    switch (w) {
    case W_TRI: return odd ? r * r * ((n & 2) ? -1.0f : 1.0f) : 0.0f;
    case W_SAW: return r;
    case W_SQR: return odd ? r : 0.03f * r;
    case W_PUL: return r * fm_sinf(FM_PI * x * 0.27f);
    case W_REED: return n <= 8 ? REED[n - 1] : 0.14f * fm_expf(-(x - 8.0f) * 0.22f);
    case W_STR: return r * (odd ? 1.0f : 1.75f) * (1.0f / (1.0f + hz * hz * (1.0f / 3.6e7f)));   /* 8' and 4' */
    case W_CHO:                                  /* "ah", sung into an old sampler: its vowel moves with the key */
        a = 0.06f + fm_expf(-(hz - 620.0f) * (hz - 620.0f) * (1.0f / 52000.0f)) +
            0.62f * fm_expf(-(hz - 1080.0f) * (hz - 1080.0f) * (1.0f / 60000.0f)) +
            0.20f * fm_expf(-(hz - 2650.0f) * (hz - 2650.0f) * (1.0f / 160000.0f)) +
            0.08f * fm_expf(-(hz - 3400.0f) * (hz - 3400.0f) * (1.0f / 200000.0f));
        return a * (n == 1 ? 1.0f : fm_powf(x, -0.35f));
    default: return n <= 8 ? ORG[n - 1] : 0.0f;
    }
}
static void waves_init(void)
{
    static float acc[WN];
    int w, b, n, i;
    for (w = 0; w < W_N; w++)
        for (b = 0; b < WB; b++) {
            float e = 0.0f, k, f0 = 175.0f * (float)(1 << b);
            for (i = 0; i < WN; i++)
                acc[i] = 0.0f;
            for (n = 1; n <= WB_H[b]; n++) {
                float a = wave_amp(w, n, f0), roll = 1.0f - 0.35f * (float)n / (float)WB_H[b];   /* (a softer edge) */
                /* harmonics' phases spread a little for the choir and strings: a lower peak for the same sound */
                int ofs = w == W_CHO || w == W_STR ? (n * n * 37) & (SN - 1) : 0;
                a *= roll;
                if (a == 0.0f)
                    continue;
                e += a * a * 0.5f;
                for (i = 0; i < WN; i++)
                    acc[i] += a * SINT[(i * n * (SN / WN) + ofs) & (SN - 1)];
            }
            k = 0.5f / fm_sqrtf(e) * 12000.0f;
            for (i = 0; i < WN; i++)
                WT[w][b][i] = (int16_t)fm_clampf(acc[i] * k, -32000.0f, 32000.0f);
            WT[w][b][WN] = WT[w][b][0];
        }
}
static int wband(float note) { return note < 59.0f ? 0 : note < 71.0f ? 1 : note < 83.0f ? 2 : 3; }
static inline __attribute__((always_inline)) float wt(const int16_t *t, float ph)
{
    float x = ph * (float)WN;
    int32_t i = (int32_t)x;
    float a = (float)t[i];
    return a + ((float)t[i + 1] - a) * (x - (float)i);
}

#define BLK 256
#define SUB 32
static float bufl[BLK], bufr[BLK], rsend[BLK], esend[BLK], tb0[BLK], tb1[BLK];

/* ------------------------------------------------------------- drift --- */
/* each synth wanders by itself: two slow waves and a little flutter, in cents (Drift) */
enum { PT_MEL, PT_CTR, PT_ARP, PT_KEY, PT_PADS, PT_BASS, NPT };
static float dr_a[NPT], dr_b[NPT], dr_f, drift_st[NPT];   /* drift_st: semitones */
static void drift_tick(uint32_t n)
{
    static const float RA[NPT] = {0.071f, 0.093f, 0.113f, 0.071f, 0.053f, 0.061f};
    static const float RB[NPT] = {0.37f, 0.43f, 0.31f, 0.37f, 0.23f, 0.29f};
    static const float DEP[NPT] = {1.0f, 1.0f, 0.9f, 1.0f, 0.8f, 0.35f};
    float d = pf(P_DRIFT), t = (float)n / EN_SR;
    int i;
    d = 0.17f * d * (0.35f + 0.65f * d);         /* up to about 17 cents */
    dr_f = wrap1(dr_f + 4.7f * t);
    for (i = 0; i < NPT; i++) {
        dr_a[i] = wrap1(dr_a[i] + RA[i] * t);
        dr_b[i] = wrap1(dr_b[i] + RB[i] * t);
        drift_st[i] = d * DEP[i] * (0.60f * sn(dr_a[i]) + 0.34f * sn(dr_b[i]) + 0.06f * sn(dr_f));
    }
}

/* ------------------------------------------------------------- leads --- */
#define NV 14
typedef struct {
    const patch_t *p;
    const int16_t *t1, *t2;
    float ph1, ph2, phm, pht;
    float cur, tgt, gk;                          /* the pitch now, where it goes, the glide a sub-block */
    float env, g, vel, fe, s1, s2, tl, idx;
    float gl, gr;
    int32_t gate;                                /* samples the note is held; < 0 by the player; 0 let go */
    uint32_t age;
    uint8_t on, part, rising, note;
} sv_t;
static sv_t sv[NV];

static sv_t *voice_for(int part, const patch_t *p)
{
    int i;
    float low = 1e9f;
    sv_t *v = &sv[0];
    if (p->glide > 0.0f)                         /* a lead that glides: one voice, as long as it is held */
        for (i = 0; i < NV; i++)
            if (sv[i].on && sv[i].part == part && sv[i].p == p && sv[i].gate > 0)
                return &sv[i];
    for (i = 0; i < NV; i++)
        if (!sv[i].on)
            return &sv[i];
    for (i = 0; i < NV; i++) {
        float l = sv[i].env * sv[i].vel * (sv[i].gate == 0 ? 0.3f : 1.0f) * (sv[i].part == PT_ARP ? 0.5f : 1.0f);
        if (l < low) {
            low = l;
            v = &sv[i];
        }
    }
    v->on = 0;
    return v;
}

static void lead_on(int part, const patch_t *p, int note, float vel, int32_t gate, float pan)
{
    sv_t *v;
    int i, b, leg;
    if (!(p->glide > 0.0f))                      /* the same note struck again: the old one let go */
        for (i = 0; i < NV; i++)
            if (sv[i].on && sv[i].part == part && sv[i].note == note && sv[i].gate)
                sv[i].gate = 0;
    v = voice_for(part, p);
    leg = v->on;
    b = wband((float)note + (p->r2 > 1.5f ? 6.0f : 0.0f));
    v->t1 = WT[p->w1][b];
    v->t2 = WT[p->w2][b];
    v->tgt = (float)note;
    if (!leg) {
        v->cur = v->tgt;
        v->env = v->g = v->s1 = v->s2 = 0.0f;
        v->ph1 = frand();
        v->ph2 = wrap1(v->ph1 + 0.12f * frand());   /* (the two begin together: a note never starts hollow) */
        v->phm = v->pht = 0.0f;
        if (p->kern)
            v->ph1 = 0.0f, v->ph2 = 0.12f * frand();
        v->fe = 0.0f;
        v->age = 0;
    } else {
        v->fe *= 0.5f;
        v->age = (uint32_t)(p->fatt * EN_SR);    /* (the swell and vibrato begin again, softer) */
        v->fe = fm_maxf(v->fe, 0.6f);
    }
    v->gk = leg ? 1.0f - fm_expf(-(float)SUB / (p->glide * 0.5f * EN_SR)) : 1.0f;
    v->p = p;
    v->vel = fm_clampf(vel, 0.05f, 1.0f);
    v->idx = 1.0f;
    v->tl = p->tl * (0.5f + 0.7f * v->vel);
    v->gate = gate;
    v->rising = 1;
    v->on = 1;
    v->part = (uint8_t)part;
    v->note = (uint8_t)note;
    pan *= pf(P_WIDTH);
    v->gl = fm_sqrtf(fm_clampf(0.5f - 0.5f * pan, 0.0f, 1.0f)) * 1.414f;
    v->gr = fm_sqrtf(fm_clampf(0.5f + 0.5f * pan, 0.0f, 1.0f)) * 1.414f;
    en_notes_played++;
}
static void lead_off_player(int note)
{
    int i;
    for (i = 0; i < NV; i++)
        if (sv[i].on && sv[i].part == PT_KEY && sv[i].note == note && sv[i].gate < 0)
            sv[i].gate = 0;
}

static void render_leads(uint32_t n)
{
    uint32_t j0, j;
    int i, voices = 0;
    for (i = 0; i < NV; i++) {
        sv_t *v = &sv[i];
        const patch_t *p = v->p;
        float lv, es, rs, ka, kd, kr, kf, kid, ktd, track, kv, gl, gr;
        int one;
        if (!v->on)
            continue;
        voices++;
        lv = 0.33f * p->gain * v->vel * (v->part == PT_KEY ? 1.0f : mixg[0]) * fade;
        es = p->ech * (v->part == PT_MEL ? 0.8f : 1.0f);
        rs = p->rev;
        ka = (float)SUB / (p->a * EN_SR);
        kd = 1.0f - fm_expf(-(float)SUB / (p->d * 0.45f * EN_SR));
        kr = fm_expf(-(float)SUB / (p->r * 0.35f * EN_SR));
        kf = p->kern ? 1.0f : fm_expf(-(float)SUB / (p->fdec * EN_SR));
        kid = p->kern ? fm_expf(-(float)SUB / (p->idec * EN_SR)) : 1.0f;
        ktd = p->kern ? fm_expf(-(float)SUB / (p->td * EN_SR)) : 1.0f;
        track = 1.2f * fm_exp2f((v->tgt - 64.0f) * (0.45f / 12.0f)) * tonek;
        kv = 0.55f + 0.45f * v->vel;
        one = v->part == PT_ARP;                 /* (the arpeggio's notes are too short to hear the two apart) */
        gl = v->gl, gr = v->gr;
        for (j0 = 0; j0 < n; j0 += SUB) {
            uint32_t m = n - j0 < SUB ? n - j0 : SUB;
            float frac = (float)m * (1.0f / (float)SUB), held = (float)v->age * (1.0f / EN_SR), pi, f, i1, i2, g0, g1, dg;
            float rm = 1.0f / (float)m;
            v->cur += (v->tgt - v->cur) * v->gk;
            pi = v->cur + drift_st[v->part];
            if (p->vib > 0.0f) {                 /* vibrato, once a note has settled */
                float vb = fm_clampf((held - p->vdel) * 2.5f, 0.0f, 1.0f);
                if (vb > 0.0f)
                    pi += vb * p->vib * 0.01f * sn(held * 5.1f - (float)(int)(held * 5.1f));
            }
            f = mtof(pi) * (1.0f / EN_SR);
            i1 = f;
            i2 = f * p->r2 * (1.0f + p->det * 5.78e-4f);
            /* the envelope */
            if (v->gate == 0)
                v->env *= m == SUB ? kr : 1.0f - (1.0f - kr) * frac;
            else if (v->rising) {
                v->env += ka * frac;
                if (v->env >= 1.0f) {
                    v->env = 1.0f;
                    v->rising = 0;
                }
            } else {
                v->env += (p->s - v->env) * kd * frac;
            }
            g0 = v->g;
            g1 = v->env * lv;
            v->g = g1;
            dg = (g1 - g0) * rm;
            if (!p->kern) {
                const int16_t *t1 = v->t1, *t2 = v->t2;
                float a1, a2, a3, g, k = p->k, fc, p1 = v->ph1, p2 = v->ph2, s1 = v->s1, s2 = v->s2, m2 = p->m2 * WSCALE;
                float nz = p->noise;
                if (held < p->fatt)
                    v->fe = fm_maxf(v->fe, held / p->fatt);
                else
                    v->fe = v->fe < 0.999f && held < p->fatt + 0.002f ? 1.0f : v->fe * kf;
                fc = fm_clampf(p->fc * track * fm_exp2f(p->fenv * v->fe * kv), 120.0f, 9500.0f);
                g = fm_tanf(FM_PI * fc * (1.0f / EN_SR));
                a1 = 1.0f / (1.0f + g * (g + k));
                a2 = g * a1;
                a3 = g * a2;
                for (j = j0; j < j0 + m; j++) {
                    float x = wt(t1, p1) * WSCALE, v3, v1, v2;
                    p1 = wrap1(p1 + i1);
                    if (!one) {
                        x += wt(t2, p2) * m2;
                        p2 = wrap1(p2 + i2);
                    }
                    if (nz > 0.0f)
                        x += noise() * nz;
                    v3 = x - s2;
                    v1 = a1 * s1 + a2 * v3;
                    v2 = s2 + a2 * s1 + a3 * v3;
                    s1 = 2.0f * v1 - s1;
                    s2 = 2.0f * v2 - s2;
                    g0 += dg;
                    x = v2 * g0;
                    bufl[j] += x * gl;
                    bufr[j] += x * gr;
                    esend[j] += x * es;
                    rsend[j] += x * rs;
                }
                v->ph1 = p1, v->ph2 = p2, v->s1 = s1, v->s2 = s2;
            } else {
                float p1 = v->ph1, p2 = v->ph2, pm = v->phm, pt = v->pht, m2 = p->m2, im = f * p->ratio, it = f * p->tr;
                float idx, tl = v->tl, hi;
                v->idx *= kid;
                v->tl *= ktd;
                hi = fm_clampf(1.35f - v->cur * (1.0f / 200.0f) - fm_maxf(v->cur - 84.0f, 0.0f) * 0.04f, 0.3f, 1.0f);
                idx = (p->isus + (p->idx - p->isus) * v->idx) * kv * hi * fm_clampf(tonek, 0.5f, 1.6f) * (1.0f / FM_TWO_PI);
                if (it > 0.4f)
                    it = 0.4f, tl = 0.0f;
                for (j = j0; j < j0 + m; j++) {
                    float mo = sn(pm) * idx, x = sn(p1 + mo);
                    if (!one) {
                        x += sn(p2 + mo) * m2;
                        p2 = wrap1(p2 + i2);
                    }
                    if (tl > 1e-3f) {
                        x += sn(pt) * tl;
                        pt = wrap1(pt + it);
                    }
                    p1 = wrap1(p1 + i1);
                    pm = wrap1(pm + im);
                    g0 += dg;
                    x *= g0 * 0.62f;
                    bufl[j] += x * gl;
                    bufr[j] += x * gr;
                    esend[j] += x * es;
                    rsend[j] += x * rs;
                }
                v->ph1 = p1, v->ph2 = p2, v->phm = pm, v->pht = pt;
            }
            v->age += m;
            if (v->gate > 0) {
                v->gate -= (int32_t)m;
                if (v->gate < 0)
                    v->gate = 0;
            }
        }
        if (p->s <= 0.0f && v->env < 0.016f && !v->rising && v->gate > 0)
            v->gate = 0;                         /* struck, and nearly rung out: let go */
        if (v->gate == 0 && v->env < 1.5e-3f && !v->rising)
            v->on = 0;
    }
    en_voices = (uint8_t)voices;
}

/* -------------------------------------------------------------- pads --- */
#define NP 9
typedef struct {
    float ph1, ph2, env, gain;
    uint8_t on, held, note, patch;
} ppv_t;
static ppv_t pv[NP];
static int pad_i;                                /* the piece's pad */
static float pad_open = 0.5f, pad_open_t = 0.5f, pad_lfo, pad_s[4], pad_hl, pad_hr, pad_trem;
#define HSR (EN_SR * 0.5f)
#define ENS_N 512
static float ens_b[ENS_N] EN_POOL;
static int ens_w;
static float ens_a, ens_f, ens_d[3];
static float pad_l, pad_r, pad_l2, pad_r2;       /* the last two of its samples */
static int pad_ph;

static void pad_on(int note, float vel)
{
    int i, b = 0;
    float low = 1e9f;
    for (i = 0; i < NP; i++)                     /* a key still down: it stays down */
        if (pv[i].on && pv[i].note == note && pv[i].patch == pad_i) {
            pv[i].held = 1;
            pv[i].gain = vel;
            return;
        }
    for (i = 0; i < NP; i++) {
        float l = !pv[i].on ? -1.0f : pv[i].env + (pv[i].held ? 1.0f : 0.0f);
        if (l < low) {
            low = l;
            b = i;
        }
    }
    pv[b].on = pv[b].held = 1;
    pv[b].note = (uint8_t)note;
    pv[b].patch = (uint8_t)pad_i;
    pv[b].env = 0.0f;
    pv[b].gain = vel;
    pv[b].ph1 = frand();
    pv[b].ph2 = frand();
}
static void pads_lift(void)
{
    int i;
    for (i = 0; i < NP; i++)
        pv[i].held = 0;
}

static void render_pads(uint32_t nf)
{
    const pad_t *p = &PADS[pad_i];
    uint32_t j, j0, n = (nf + 1u - (uint32_t)pad_ph) / 2u;   /* (how many of its samples this block needs) */
    int i, any = 0;
    float lv, w = pf(P_WIDTH), fc, g, k = 1.3f, a1, a2, a3, hpa = onepole(300.0f), tr0, tr1, trl, trr;
    pad_open += (pad_open_t - pad_open) * fm_minf((float)n / (HSR * 1.4f), 1.0f);
    if (!n) {                                    /* one frame, the middle of two of its samples */
        bufl[0] += 0.5f * (pad_l2 + pad_l);
        bufr[0] += 0.5f * (pad_r2 + pad_r);
        rsend[0] += 0.15f * (pad_l2 + pad_l + pad_r2 + pad_r);
        pad_ph = 0;
        return;
    }
    for (j = 0; j < n; j++)
        tb0[j] = tb1[j] = 0.0f;
    for (i = 0; i < NP; i++) {
        ppv_t *v = &pv[i];
        const pad_t *q = &PADS[v->patch];
        const int16_t *t1, *t2;
        float f, i1, i2, e0, e1, de, p1, p2, m2;
        int b;
        if (!v->on)
            continue;
        any = 1;
        b = wband((float)v->note);
        t1 = WT[q->w1][b];
        t2 = WT[q->w2][b];
        f = mtof((float)v->note + drift_st[PT_PADS]) * (1.0f / HSR);
        i1 = f * (1.0f - q->det * 2.89e-4f);
        i2 = f * (1.0f + q->det * 2.89e-4f);
        e0 = v->env;
        if (v->held)
            v->env += (1.0f - v->env) * (1.0f - fm_expf(-(float)n / (q->a * 0.6f * HSR)));
        else
            v->env *= fm_expf(-(float)n / (q->r * 0.4f * HSR));
        e0 *= v->gain * WSCALE;
        e1 = v->env * v->gain * WSCALE;
        de = (e1 - e0) / (float)n;
        m2 = q->m2;
        p1 = v->ph1, p2 = v->ph2;
        for (j = 0; j < n; j++) {
            float a = wt(t1, p1) * e0, c = wt(t2, p2) * e0 * m2;
            e0 += de;
            p1 = wrap1(p1 + i1);
            p2 = wrap1(p2 + i2);
            tb0[j] += a + 0.25f * c;
            tb1[j] += c + 0.25f * a;
        }
        v->ph1 = p1, v->ph2 = p2;
        if (!v->held && v->env < 4e-4f)
            v->on = 0;
    }
    pad_lfo = wrap1(pad_lfo + 0.085f * (float)n / HSR);
    if (!any && fm_fabsf(pad_s[1]) < 1e-5f && fm_fabsf(ens_b[(ens_w - 1) & (ENS_N - 1)]) < 1e-5f &&
        fm_fabsf(pad_l) < 1e-6f) {
        pad_ph = (pad_ph + (int)nf) & 1;
        return;
    }
    fc = p->fc * tonek * fm_exp2f(p->lfo * sn(pad_lfo) + 1.5f * (pad_open - 0.75f));
    g = fm_tanf(FM_PI * fm_clampf(fc, 150.0f, 7500.0f) * (1.0f / HSR));
    a1 = 1.0f / (1.0f + g * (g + k));
    a2 = g * a1;
    a3 = g * a2;
    lv = 0.128f * p->gain * mixg[1] * fade * (0.66f + 0.34f * pad_open);
    tr0 = pad_trem;
    pad_trem = wrap1(pad_trem + 4.3f * (float)n / HSR);
    tr1 = p->trem;
    trl = 1.0f + tr1 * sn(tr0);
    trr = 1.0f + tr1 * sn(tr0 + 0.33f);
    {
        float e = p->ens, dry = 1.0f - 0.45f * e;
        for (j0 = 0; j0 < n; j0 += SUB) {
            uint32_t m = n - j0 < SUB ? n - j0 : SUB;
            float d[3], dd[3], wl;
            int h;
            ens_a = wrap1(ens_a + 0.57f * (float)m / HSR);
            ens_f = wrap1(ens_f + 5.9f * (float)m / HSR);
            for (h = 0; h < 3; h++) {            /* three delays, a third of a turn apart: slow and fast together */
                float ph = (float)h * 0.3333f;
                float t = 210.0f + 31.0f * sn(ens_a + ph) + 3.5f * sn(ens_f + ph);
                d[h] = ens_d[h];
                dd[h] = (t - ens_d[h]) / (float)m;
                ens_d[h] = t;
            }
            wl = e * 0.62f;
            for (j = j0; j < j0 + m; j++) {
                float x, v3, v1, v2, l, r, t[3];
                x = tb0[j];
                v3 = x - pad_s[1];
                v1 = a1 * pad_s[0] + a2 * v3;
                v2 = pad_s[1] + a2 * pad_s[0] + a3 * v3;
                pad_s[0] = 2.0f * v1 - pad_s[0];
                pad_s[1] = 2.0f * v2 - pad_s[1];
                pad_hl += (v2 - pad_hl) * hpa;
                l = (v2 - pad_hl) * trl;
                x = tb1[j];
                v3 = x - pad_s[3];
                v1 = a1 * pad_s[2] + a2 * v3;
                v2 = pad_s[3] + a2 * pad_s[2] + a3 * v3;
                pad_s[2] = 2.0f * v1 - pad_s[2];
                pad_s[3] = 2.0f * v2 - pad_s[3];
                pad_hr += (v2 - pad_hr) * hpa;
                r = (v2 - pad_hr) * trr;
                ens_b[ens_w] = (l + r) * 0.5f;
                for (h = 0; h < 3; h++) {
                    float rd = (float)(ens_w + ENS_N) - d[h], fr;
                    int ri = (int)rd;
                    fr = rd - (float)ri;
                    d[h] += dd[h];
                    t[h] = ens_b[ri & (ENS_N - 1)] + (ens_b[(ri + 1) & (ENS_N - 1)] - ens_b[ri & (ENS_N - 1)]) * fr;
                }
                ens_w = (ens_w + 1) & (ENS_N - 1);
                x = (l + r) * 0.5f * (1.0f - w);
                l = (l * w + x) * dry + (t[0] + 0.5f * t[2]) * wl;
                r = (r * w + x) * dry + (t[1] + 0.5f * t[2]) * wl;
                tb0[j] = l * lv;
                tb1[j] = r * lv;
            }
        }
    }
    for (j = j0 = 0; j < nf; j++) {              /* back to the full rate */
        float l, r;
        if (!pad_ph) {
            pad_l2 = pad_l;
            pad_r2 = pad_r;
            pad_l = tb0[j0];
            pad_r = tb1[j0++];
            l = pad_l2;
            r = pad_r2;
        } else {
            l = 0.5f * (pad_l2 + pad_l);
            r = 0.5f * (pad_r2 + pad_r);
        }
        pad_ph ^= 1;
        bufl[j] += l;
        bufr[j] += r;
        rsend[j] += (l + r) * 0.30f;
        esend[j] += (l + r) * 0.05f;
    }
}

/* -------------------------------------------------------------- bass --- */
static struct {
    float ph, ph2, cur, tgt, gk, env, g, fe, s1, s2, vel, hp;
    int32_t gate;
    const int16_t *t;
    uint8_t on, rising;
} bs;
static int bass_i;
static void bass_on(int note, float vel, int32_t gate)
{
    int leg = bs.on && bs.gate > 0;
    while (note < 26)
        note += 12;
    while (note > 52)
        note -= 12;
    bs.tgt = (float)note;
    if (!bs.on || bs.env < 0.01f) {
        bs.cur = bs.tgt;
        bs.gk = 1.0f;
        bs.ph = bs.ph2 = 0.0f;
        bs.env = bs.g = bs.s1 = bs.s2 = 0.0f;
    } else {
        bs.gk = 1.0f - fm_expf(-(float)SUB / ((leg ? 0.022f : 0.008f) * EN_SR));
    }
    bs.t = WT[BPATCH[bass_i].w][0];
    bs.fe = 1.0f;
    bs.vel = fm_clampf(vel, 0.05f, 1.0f);
    bs.gate = gate;
    bs.on = bs.rising = 1;
    en_bass_note = (uint8_t)note;
    en_hits[HIT_BASS]++;
}
static void render_bass(uint32_t n)
{
    const bpatch_t *p = &BPATCH[bass_i];
    uint32_t j0, j;
    float lv, kd, kf, hpa = onepole(24.0f);
    if (!bs.on)
        return;
    lv = 0.128f * p->gain * mixg[2] * fade * (0.45f + 0.55f * bs.vel);
    kd = 1.0f - fm_expf(-(float)SUB / (p->d * 0.5f * EN_SR));
    kf = fm_expf(-(float)SUB / (p->fdec * EN_SR));
    for (j0 = 0; j0 < n; j0 += SUB) {
        uint32_t m = n - j0 < SUB ? n - j0 : SUB;
        float inc, g0, g1, dg, g, k = 1.1f, a1, a2, a3, fc;
        bs.cur += (bs.tgt - bs.cur) * bs.gk;
        inc = mtof(bs.cur + drift_st[PT_BASS]) * (1.0f / EN_SR);
        if (bs.gate <= 0)
            bs.env *= fm_expf(-(float)m / (0.045f * EN_SR));
        else if (bs.rising) {
            bs.env += (float)m / (0.007f * EN_SR);
            if (bs.env >= 1.0f) {
                bs.env = 1.0f;
                bs.rising = 0;
            }
        } else {
            bs.env += (p->s - bs.env) * kd;
        }
        bs.fe *= kf;
        fc = fm_clampf(p->fc * fm_sqrtf(tonek) * fm_exp2f(p->fenv * bs.fe * bs.vel + (bs.cur - 36.0f) * (0.5f / 12.0f)), 60.0f, 3000.0f);
        g = fm_tanf(FM_PI * fc * (1.0f / EN_SR));
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
        g0 = bs.g;
        g1 = bs.env;
        bs.g = g1;
        dg = (g1 - g0) / (float)m;
        for (j = j0; j < j0 + m; j++) {
            float x = wt(bs.t, bs.ph) * (WSCALE * p->wl), v3 = x - bs.s2, v1, v2;
            v1 = a1 * bs.s1 + a2 * v3;
            v2 = bs.s2 + a2 * bs.s1 + a3 * v3;
            bs.s1 = 2.0f * v1 - bs.s1;
            bs.s2 = 2.0f * v2 - bs.s2;
            g0 += dg;
            x = softclip((sn(bs.ph) * p->sub * 0.8f + v2 * 1.6f) * g0 * p->drive);
            bs.ph = wrap1(bs.ph + inc);
            bs.hp += (x - bs.hp) * hpa;
            x = (x - bs.hp) * lv;
            bufl[j] += x;
            bufr[j] += x;
            rsend[j] += x * 0.03f;
        }
        if (bs.gate > 0) {
            bs.gate -= (int32_t)m;
            if (bs.gate < 0)
                bs.gate = 0;
        }
    }
    if (bs.gate <= 0 && bs.env < 3e-4f)
        bs.on = 0;
}

/* ------------------------------------------------------------- drums --- */
static int kit_i;
static struct {
    float ph, f, f1, pd, amp, ad, click, out, res;   /* res: where the one before was, let down in a few ms */
} kick;
static struct {
    float ph1, ph2, i1, i2, ta, td, na, nd, att, lo, bd, f, hp, tn, nn;
} snr[2];
static int snr_cur;
static struct {
    float amp, dec, ph[4], lo, bd, f, met, lp, att;
} hat;
static struct {
    float amp, dec, ph, inc, ph2, inc2, nz, pre;   /* the rim, or a clap's three strokes */
    int clap, n, t;
    float lo, bd, f;
} rim;
static struct {
    float amp, dec, ph, inc, pm, im, idx, gl, gr;
} blip[2];
static struct {
    float amp, lp, t, lo, bd;
} shk;
static int blip_cur;
static float dr_lpl, dr_lpr;
static const float HAT_R[4] = {1.0f, 1.4471f, 1.6170f, 1.9265f};

static void drum_on(int c, float v)
{
    const kit_t *k = &KIT[kit_i];
    switch (c) {
    case 'K':
        kick.res = kick.out;
        kick.ph = 0.0f;
        kick.f = k->kf0 * (0.8f + 0.2f * v);
        kick.f1 = k->kf1;
        kick.pd = tau(k->kpd);
        kick.ad = tau(k->kad * (0.6f + 0.4f * v));
        kick.amp = v * k->kg;
        kick.click = v * v * k->kcl;
        en_hits[HIT_KICK]++;
        break;
    case 'S': {
        int s = snr_cur ^= 1;
        snr[s].ph1 = snr[s].ph2 = 0.0f;
        snr[s].i1 = k->sf / EN_SR;
        snr[s].i2 = k->sf * 1.62f / EN_SR;
        snr[s].ta = v * k->stn;
        snr[s].na = v * k->snn;
        snr[s].td = tau(k->std * (0.5f + 0.5f * v));
        snr[s].nd = tau(k->snd * (0.35f + 0.65f * v));
        snr[s].f = 2.0f * fm_sinf(FM_PI * k->snf * (0.8f + 0.3f * v) / EN_SR);
        snr[s].att = 0.0f;
        en_hits[HIT_SNARE]++;
        break;
    }
    case 'C':                                    /* a rim's tick, or a clap */
        rim.clap = k->clap;
        rim.amp = v;
        if (k->clap) {
            rim.n = 3;
            rim.t = 0;
            rim.dec = tau(0.006f);
            rim.f = 2.0f * fm_sinf(FM_PI * 1350.0f / EN_SR);
        } else {
            rim.ph = rim.ph2 = 0.0f;
            rim.inc = 1720.0f / EN_SR;
            rim.inc2 = 468.0f / EN_SR;
            rim.dec = tau(0.011f);
            rim.nz = 0.35f;
        }
        en_hits[HIT_SNARE]++;
        break;
    case 'H': case 'O':
        hat.amp = v * (c == 'O' ? 0.9f : 1.0f);
        hat.dec = tau(c == 'O' ? k->hod : k->hcd * (0.6f + 0.7f * v));
        hat.f = 2.0f * fm_sinf(FM_PI * k->hf / EN_SR);
        hat.met = k->hmet;
        hat.att = 0.0f;
        en_hits[HIT_HAT]++;
        break;
    case 's':
        shk.amp = v;
        shk.t = 0.0f;
        en_hits[HIT_PERC]++;
        break;
    default: break;
    }
}
static void blip_on(float note, float v, float pan)
{
    int b = blip_cur ^= 1;
    blip[b].inc = mtof(note) / EN_SR;
    blip[b].im = blip[b].inc * 2.76f;
    blip[b].ph = blip[b].pm = 0.0f;
    blip[b].idx = 0.28f;
    blip[b].amp = v;
    blip[b].dec = tau(0.042f);
    pan *= pf(P_WIDTH);
    blip[b].gl = 1.0f - 0.6f * pan;
    blip[b].gr = 1.0f + 0.6f * pan;
    en_hits[HIT_PERC]++;
}

#define DR_OFF 1.5e-3f                           /* a drum this quiet is over */
static void render_drums(uint32_t n)
{
    const kit_t *k = &KIT[kit_i];
    uint32_t j;
    int i;
    float lv = 0.20f * mixg[3] * fade, w = pf(P_WIDTH), lp = onepole(fm_minf(k->lp * tonek, 16000.0f));
    float hl = 1.0f - 0.35f * w, hr = 1.0f + 0.35f * w;
    if (kick.amp < DR_OFF && snr[0].na + snr[0].ta < DR_OFF && snr[1].na + snr[1].ta < DR_OFF && hat.amp < DR_OFF &&
        rim.amp < DR_OFF && blip[0].amp < DR_OFF && blip[1].amp < DR_OFF && shk.amp < DR_OFF &&
        fm_fabsf(dr_lpl) + fm_fabsf(dr_lpr) < 1e-5f)
        return;
    for (j = 0; j < n; j++)
        tb0[j] = tb1[j] = 0.0f;
    if (kick.amp > DR_OFF)
        for (j = 0; j < n; j++) {
            float x;
            kick.f = kick.f1 + (kick.f - kick.f1) * kick.pd;
            kick.ph = wrap1(kick.ph + kick.f * (1.0f / EN_SR));
            x = softclip(sn(kick.ph) * kick.amp * 1.25f) * 0.95f + kick.res;
            kick.out = x;
            kick.res *= 0.985f;
            x += noise() * kick.click;
            kick.amp *= kick.ad;
            kick.click *= 0.985f;
            tb0[j] += x;
            tb1[j] += x;
        }
    for (i = 0; i < 2; i++) {
        float ta = snr[i].ta, na = snr[i].na, f = snr[i].f, lo = snr[i].lo, bd = snr[i].bd, hp = snr[i].hp;
        float at = snr[i].att, p1 = snr[i].ph1, p2 = snr[i].ph2;
        if (ta + na < DR_OFF)
            continue;
        for (j = 0; j < n; j++) {
            float x = noise(), h, y;
            lo += f * bd;
            h = x - lo - 1.05f * bd;
            bd += f * h;
            at = fm_minf(at + 1.0f / 30.0f, 1.0f);
            y = (bd * 0.9f + h * 0.28f) * na * at;
            if (ta > 1e-3f) {
                y += (sn(p1) + 0.55f * sn(p2)) * ta * at;
                p1 = wrap1(p1 + snr[i].i1 * (1.0f + 0.5f * ta));
                p2 = wrap1(p2 + snr[i].i2);
            }
            ta *= snr[i].td;
            na *= snr[i].nd;
            hp += (y - hp) * 0.018f;
            y = (y - hp) * k->sg;
            tb0[j] += y * 1.04f;
            tb1[j] += y * 0.96f;
            rsend[j] += y * lv * 0.22f;
        }
        snr[i].ta = ta, snr[i].na = na, snr[i].lo = lo, snr[i].bd = bd, snr[i].hp = hp;
        snr[i].att = at, snr[i].ph1 = p1, snr[i].ph2 = p2;
    }
    if (rim.amp > DR_OFF)
        for (j = 0; j < n; j++) {
            float y;
            if (rim.clap) {
                float x = noise(), h;
                rim.lo += rim.f * rim.bd;
                h = x - rim.lo - 0.7f * rim.bd;
                rim.bd += rim.f * h;
                y = rim.bd * rim.amp * 0.55f;
                rim.amp *= rim.dec;
                if (rim.n > 0 && ++rim.t > 430) {   /* the hands, one after another, then the tail */
                    rim.t = 0;
                    rim.n--;
                    rim.amp = fm_maxf(rim.amp, 0.72f - 0.05f * (float)rim.n);
                    if (!rim.n)
                        rim.dec = tau(0.060f);
                }
            } else {
                y = (sn(rim.ph) * 0.5f + sn(rim.ph2) * 0.5f + noise() * rim.nz) * rim.amp * 0.42f;
                rim.ph = wrap1(rim.ph + rim.inc);
                rim.ph2 = wrap1(rim.ph2 + rim.inc2);
                rim.nz *= 0.97f;
                rim.amp *= rim.dec;
            }
            tb0[j] += y * 1.1f;
            tb1[j] += y * 0.9f;
            rsend[j] += y * lv * 0.35f;
            esend[j] += y * lv * 0.18f;
        }
    if (hat.amp > DR_OFF) {
        float f = hat.f, lo = hat.lo, bd = hat.bd, met = hat.met * 0.5f, nz = 1.0f - hat.met * 0.75f, g = k->hg;
        float b0 = k->hf * 0.62f / EN_SR;
        for (j = 0; j < n; j++) {
            float x = noise() * nz, h;
            for (i = 0; i < 4; i++) {
                hat.ph[i] = wrap1(hat.ph[i] + b0 * HAT_R[i]);
                x += hat.ph[i] < 0.5f ? met : -met;
            }
            lo += f * bd;
            h = x - lo - 1.0f * bd;
            bd += f * h;
            hat.att = fm_minf(hat.att + 1.0f / 24.0f, 1.0f);
            x = (h * 0.34f + bd * 0.62f) * hat.amp * hat.att * g;
            hat.amp *= hat.dec;
            tb0[j] += x * hl;
            tb1[j] += x * hr;
        }
        hat.lo = lo, hat.bd = bd;
    }
    if (shk.amp > DR_OFF)
        for (j = 0; j < n; j++) {
            float e, x = noise(), h;
            shk.t += 1.0f / EN_SR;
            e = shk.t < 0.018f ? shk.t * (1.0f / 0.018f) : 1.0f;
            shk.lo += 0.62f * shk.bd;
            h = x - shk.lo - 1.1f * shk.bd;
            shk.bd += 0.62f * h;
            x = (shk.bd * 0.5f + h * 0.3f) * shk.amp * e * 0.16f;
            if (shk.t > 0.018f)
                shk.amp *= 0.99925f;
            tb0[j] += x * hr;
            tb1[j] += x * hl;
        }
    for (i = 0; i < 2; i++)
        if (blip[i].amp > DR_OFF)
            for (j = 0; j < n; j++) {
                float y = sn(blip[i].ph + sn(blip[i].pm) * blip[i].idx) * blip[i].amp * 0.30f;
                blip[i].ph = wrap1(blip[i].ph + blip[i].inc);
                blip[i].pm = wrap1(blip[i].pm + blip[i].im);
                blip[i].idx *= 0.9985f;
                blip[i].amp *= blip[i].dec;
                tb0[j] += y * blip[i].gl;
                tb1[j] += y * blip[i].gr;
                esend[j] += y * lv * 0.5f;
                rsend[j] += y * lv * 0.35f;
            }
    for (j = 0; j < n; j++) {                    /* the machine's own output: its top rounded off */
        dr_lpl += (tb0[j] - dr_lpl) * lp;
        dr_lpr += (tb1[j] - dr_lpr) * lp;
        bufl[j] += dr_lpl * lv;
        bufr[j] += dr_lpr * lv;
        rsend[j] += (dr_lpl + dr_lpr) * lv * 0.035f;
    }
}

/* ------------------------------------------------------------- space --- */
/* the echo and the room run at half the rate: both are dark */
static float he[BLK / 2 + 1], hr[BLK / 2 + 1], sl[BLK / 2 + 1], sr[BLK / 2 + 1];
/* the echo: dotted eighths (an eighth when slow), from side to side, each pass darker */
#define EC_N 13824
static int16_t ec_b[2][EC_N] EN_POOL;
static int ec_w;
static float ec_d = 10000.0f, ec_t = 10000.0f, ec_lp[2], ec_hp[2], ec_ph;
#define ECS 16000.0f
static void render_echo(uint32_t n)
{
    uint32_t j;
    float k = pf(P_ECHO), send = k * 1.15f, fb = 0.28f + 0.34f * k, lp = onepole(5800.0f * fm_sqrtf(tonek)), hp = onepole(520.0f);
    float w = 0.5f + 0.5f * pf(P_WIDTH);
    ec_ph = wrap1(ec_ph + 0.21f * (float)n / HSR);
    for (j = 0; j < n; j++) {
        float rd, fr, l, r, x = he[j] * send, d;
        int ri, r2;
        ec_d += (ec_t - ec_d) * 0.0005f;
        d = ec_d + 4.5f * sn(ec_ph + (float)j * (0.21f / HSR));
        rd = (float)ec_w - d;
        if (rd < 0.0f)
            rd += (float)EC_N;
        ri = (int)rd;
        fr = rd - (float)ri;
        if (ri >= EC_N)
            ri = EC_N - 1;
        r2 = ri + 1 >= EC_N ? 0 : ri + 1;
        l = ((float)ec_b[0][ri] + (float)(ec_b[0][r2] - ec_b[0][ri]) * fr) * (1.0f / ECS);
        r = ((float)ec_b[1][ri] + (float)(ec_b[1][r2] - ec_b[1][ri]) * fr) * (1.0f / ECS);
        ec_lp[0] += (l - ec_lp[0]) * lp;
        ec_lp[1] += (r - ec_lp[1]) * lp;
        ec_hp[0] += (ec_lp[0] - ec_hp[0]) * hp;
        ec_hp[1] += (ec_lp[1] - ec_hp[1]) * hp;
        l = ec_lp[0] - ec_hp[0];
        r = ec_lp[1] - ec_hp[1];
        ec_b[0][ec_w] = (int16_t)(fm_clampf(x + r * fb, -2.0f, 2.0f) * ECS);
        ec_b[1][ec_w] = (int16_t)(fm_clampf(l * fb * 1.1f, -2.0f, 2.0f) * ECS);
        if (++ec_w >= EC_N)
            ec_w = 0;
        x = (l + r) * 0.5f * (1.0f - w);
        sl[j] = l * w + x;
        sr[j] = r * w + x;
        hr[j] += (l + r) * 0.16f;
    }
}

/* the room: eight delays, a Householder mix, damped; two diffusers before it */
#define NL 8
static const int16_t RV_N[NL] = {557, 683, 787, 911, 1009, 1123, 1237, 1361};
#define RV_TOT (557 + 683 + 787 + 911 + 1009 + 1123 + 1237 + 1361)
#define AP0 113
#define AP1 199
static float rv_buf[RV_TOT + AP0 + AP1] EN_POOL;
static float *rv_d[NL], *ap_d[2];
static const int AP_N[2] = {AP0, AP1};
static int rv_p[NL], ap_p[2];
static float rv_lp[NL], rv_g[NL], rv_hp;
static int rv_room = -1;
static void render_room(uint32_t n)
{
    uint32_t j;
    int i;
    float room = pf(P_ROOM), send = 0.30f + 0.75f * room, damp = 0.77f - 0.18f * room, wet = 0.30f + 0.38f * room;
    if (rv_room != par[P_ROOM]) {                /* how long it rings: 0.7 to 4.5 s */
        float rt = 0.7f + 3.8f * room * room;
        rv_room = par[P_ROOM];
        for (i = 0; i < NL; i++)
            rv_g[i] = fm_expf(-6.9078f * (float)RV_N[i] / (rt * HSR));
    }
    for (j = 0; j < n; j++) {
        float in = hr[j] * send, x[NL], sum = 0.0f;
        rv_hp += (in - rv_hp) * 0.043f;          /* nothing under 150 Hz goes in */
        in -= rv_hp;
        for (i = 0; i < 2; i++) {
            float *d = ap_d[i], v = d[ap_p[i]], w = in + 0.62f * v;
            d[ap_p[i]] = w;
            in = v - 0.62f * w;
            if (++ap_p[i] >= AP_N[i])
                ap_p[i] = 0;
        }
        for (i = 0; i < NL; i++) {
            x[i] = rv_d[i][rv_p[i]];
            sum += x[i];
        }
        sum *= 0.25f;
        for (i = 0; i < NL; i++) {
            float y = (x[i] - sum) * rv_g[i];
            rv_lp[i] += (y - rv_lp[i]) * damp;
            rv_d[i][rv_p[i]] = rv_lp[i] + ((i & 2) ? -in : in) * 0.5f;
            if (++rv_p[i] >= RV_N[i])
                rv_p[i] = 0;
        }
        sl[j] += (x[0] - x[2] + x[4] - x[6]) * wet;
        sr[j] += (x[1] - x[3] + x[5] - x[7]) * wet;
    }
}

static float sp_e, sp_r, sp_l0, sp_r0;
static int sp_ph;
static void render_space(uint32_t n)             /* the sends down to half the rate, the two, and back up */
{
    uint32_t j, m = 0;
    int ph = sp_ph;
    for (j = 0; j < n; j++) {
        if (sp_ph) {
            he[m] = 0.5f * (sp_e + esend[j]);
            hr[m++] = 0.5f * (sp_r + rsend[j]);
        } else {
            sp_e = esend[j];
            sp_r = rsend[j];
        }
        sp_ph ^= 1;
        esend[j] = rsend[j] = 0.0f;
    }
    render_echo(m);
    render_room(m);
    for (j = m = 0; j < n; j++) {
        if (ph) {
            float l = sl[m], r = sr[m++];
            bufl[j] += 0.5f * (sp_l0 + l);
            bufr[j] += 0.5f * (sp_r0 + r);
            sp_l0 = l;
            sp_r0 = r;
        } else {
            bufl[j] += sp_l0;
            bufr[j] += sp_r0;
        }
        ph ^= 1;
    }
}

/* -------------------------------------------------------- the schedule --- */
#define NEV 160
enum { E_LEAD, E_PADS, E_PADLIFT, E_BASS, E_DRUM, E_BLIP, E_OPEN };
typedef struct {
    int32_t wait, gate;
    float vel, pan;
    uint8_t type, used, part, box;               /* box: a lead's sound, if not the part's own (+ 1) */
    uint8_t note[4];
} ev_t;
static ev_t evq[NEV];
static ev_t *ev_new(int type, int32_t wait)
{
    int i;
    for (i = 0; i < NEV; i++)
        if (!evq[i].used) {
            ev_t *e = &evq[i];
            e->used = 1;
            e->type = (uint8_t)type;
            e->wait = wait < 0 ? 0 : wait;
            e->gate = 0;
            e->vel = e->pan = 0.0f;
            e->part = e->box = 0;
            e->note[0] = e->note[1] = e->note[2] = e->note[3] = 0;
            return e;
        }
    return 0;
}
static const patch_t *part_p[PT_KEY + 1] = {&PATCH[0], &PATCH[0], &PATCH[0], &PATCH[0]};

static void fire(ev_t *e)
{
    int i;
    switch (e->type) {
    case E_LEAD:
        lead_on(e->part, e->box ? &PATCH[e->box - 1] : part_p[e->part], e->note[0], e->vel, e->gate, e->pan);
        if (e->part == PT_MEL) {
            en_mel_note = e->note[1];
            en_hits[HIT_MEL]++;
        } else if (e->part == PT_CTR) {
            en_ctr_note = e->note[1];
            en_hits[HIT_CTR]++;
        } else {
            en_hits[HIT_ARP]++;
        }
        break;
    case E_PADS:
        pads_lift();
        for (i = 0; i < 4 && e->note[i]; i++) {
            pad_on(e->note[i], e->vel);
            en_pad_note[i] = e->note[i];
        }
        en_npad = (uint8_t)i;
        en_hits[HIT_PAD]++;
        break;
    case E_PADLIFT:
        pads_lift();
        en_npad = 0;
        break;
    case E_BASS: bass_on(e->note[0], e->vel, e->gate); break;
    case E_DRUM: drum_on(e->note[0], e->vel); break;
    case E_BLIP: blip_on((float)e->note[0], e->vel, e->pan); break;
    case E_OPEN: pad_open_t = e->vel; break;
    default: break;
    }
}

static float bar_left;                           /* samples to the next bar */
static float step_len = 7000.0f, step_pos;       /* a sixteenth, and where in the bar (the screen's step) */
static int gap_left, ring_left;                  /* the last chord's ringing, the break after: samples */
static int skipping;

static void echo_time(void)                      /* three sixteenths, or two when that would be too long */
{
    float s = 60.0f / (float)en_bpm * 0.25f * EN_SR;
    s *= 0.5f;                                   /* (in the echo's own samples) */
    ec_t = s * 3.0f < (float)(EC_N - 20) ? s * 3.0f : s * 2.0f;
}

#include "warm_band.c"

/* ------------------------------------------------------------ control --- */
static void hush(void)                           /* nothing more to come; what sounds is let go */
{
    int i;
    for (i = 0; i < NEV; i++)
        evq[i].used = 0;
    for (i = 0; i < NV; i++)
        if (sv[i].on && sv[i].part != PT_KEY)
            sv[i].gate = 0;
    pads_lift();
    bs.gate = 0;
    en_npad = 0;
}
static void quiet(void)
{
    int i;
    hush();
    for (i = 0; i < NV; i++)
        sv[i].on = 0;
    for (i = 0; i < NP; i++)
        pv[i].on = 0;
    bs.on = 0;
    bs.env = bs.g = 0.0f;
    kick.out = kick.res = 0.0f;
    kick.amp = hat.amp = rim.amp = shk.amp = blip[0].amp = blip[1].amp = 0.0f;
    snr[0].ta = snr[0].na = snr[1].ta = snr[1].na = 0.0f;
}
static void play_on(int on)
{
    if (on && !en_playing) {
        en_playing = 1;
    } else if (!on && en_playing) {              /* resting: nothing new, what sounds rings away */
        en_playing = 0;
        hush();
        bar_left = 0.0f;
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
                if (a == P_TONE)
                    tonek = fm_exp2f((float)(par[P_TONE] - 50) * (1.25f / 50.0f));
                if (a == P_TEMPO)
                    tempo_set();
            }
            break;
        case C_STYLE: style_i = a % EN_NSTYLES; break;
        case C_PLAY: play_on(a); break;
        case C_SKIP:
            if (en_phase != PH_GAP && !skipping) {
                skipping = 1;
                fade_t = 0.0f;
                fade_rate = 1.0f / (1.2f * EN_SR);
            }
            break;
        case C_REPEAT: en_repeat_on = (uint8_t)(a != 0); break;
        case C_TRACK_SEED_HI: en_seed_base = (en_seed_base & 0xFFFFu) | ub << 16; break;
        case C_TRACK_SEED_LO: en_seed_base = (en_seed_base & 0xFFFF0000u) | ub; break;
        case C_TRACK_NO:
            en_track_no = (uint32_t)a << 16 | ub;
            quiet();
            new_piece();
            bar_left = EN_SR * 0.25f;
            break;
        case C_NOTE:
            if (b > 0) {
                static const uint8_t KP[4] = {0, 0, L_BOX, L_TINE};
                const patch_t *p = par[P_KEYS] == 0 ? part_p[PT_MEL] : par[P_KEYS] == 1 ? part_p[PT_CTR]
                                                                                       : &PATCH[KP[par[P_KEYS] & 3]];
                lead_on(PT_KEY, p, a, (float)b * (0.8f / 127.0f), -1, 0.0f);
            } else {
                lead_off_player(a);
            }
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
    waves_init();
    for (i = 0; i < P_NPARAMS; i++)
        par[i] = PARAMS[i].def;
    for (i = 0; i < NL; i++) {
        rv_d[i] = p;
        p += RV_N[i];
        rv_p[i] = 0;
        rv_lp[i] = 0.0f;
    }
    for (i = 0; i < 2; i++) {
        ap_d[i] = p;
        p += AP_N[i];
        ap_p[i] = 0;
    }
    for (i = 0; i < (int)NA(rv_buf); i++)
        rv_buf[i] = 0.0f;
    for (i = 0; i < EC_N; i++)
        ec_b[0][i] = ec_b[1][i] = 0;
    for (i = 0; i < ENS_N; i++)
        ens_b[i] = 0.0f;
    for (i = 0; i < 3; i++)
        ens_d[i] = 210.0f;
    for (i = 0; i < NPT; i++) {
        dr_a[i] = (float)i * 0.173f;
        dr_b[i] = (float)i * 0.311f;
        dr_b[i] -= (float)(int)dr_b[i];
    }
    for (i = 0; i < 4; i++)
        pad_s[i] = 0.0f;
    rv_room = -1;
    tonek = 1.0f;
    quiet();
    style_i = 0;
    skipping = 0;
    fade = fade_t = 1.0f;
    gap_left = ring_left = 0;
    en_track_no = 0;
    en_tracks_played = 0;
    en_notes_played = 0;
    en_repeat_on = 0;
    last_tune = last_key = -1;
    new_piece();
    bar_left = EN_SR * 0.25f;
}

/* -------------------------------------------------------------- render --- */
static float hp_l, hp_r, lev, ms_l, ms_r;
static float vu_acc_l, vu_acc_r;
static uint32_t vu_n, sc_n;

static void render_bus(int32_t *out, uint32_t n, float gain)
{
    uint32_t j;
    float warm = pf(P_WARMTH), dr = 1.0f + 2.2f * warm * warm, idr = (1.0f / dr) * (1.0f + 0.25f * warm);
    float lv_rel = tau(0.5f), lv_att = 1.0f - tau(0.003f), hp_a = onepole(24.0f);
    float ta = fm_clampf(onepole(fm_clampf(13000.0f * tonek * (1.15f - 0.55f * warm), 2500.0f, 19000.0f)), 0.05f, 1.0f);
    for (j = 0; j < n; j++) {
        float l = bufl[j], r = bufr[j], x, vol;
        fade = fade < fade_t ? fm_minf(fade + fade_rate, fade_t) : fm_maxf(fade - fade_rate, fade_t);
        hp_l += (l - hp_l) * hp_a;
        hp_r += (r - hp_r) * hp_a;
        l = softclip((l - hp_l) * dr) * idr;     /* Warmth: a gentle push, the very top softened */
        r = softclip((r - hp_r) * dr) * idr;
        ms_l += (l - ms_l) * ta;
        ms_r += (r - ms_r) * ta;
        l = ms_l;
        r = ms_r;
        vu_acc_l += l * l;
        vu_acc_r += r * r;
        x = fm_maxf(fm_fabsf(l), fm_fabsf(r)) * gain;   /* the leveller: above -6 dB only */
        lev = x > lev ? lev + (x - lev) * lv_att : lev * lv_rel;
        vol = lev > 0.5f ? 0.5f / lev : 1.0f;
        l *= gain * vol;
        r *= gain * vol;
        out[2 * j] = (int32_t)(softclip(l) * 7400000.0f);   /* never past -1.1 dBFS */
        out[2 * j + 1] = (int32_t)(softclip(r) * 7400000.0f);
        if (++sc_n >= 6u) {
            sc_n = 0;
            en_scope[en_scope_w] = (int8_t)fm_clampf((ms_l + ms_r) * 210.0f, -120.0f, 120.0f);
            en_scope_w++;                        /* (wraps at 256) */
        }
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
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 2.0f;
    drain();
    while (n) {
        uint32_t k = n > BLK ? BLK : n, j;
        int i, seq = 0;
        if (en_playing) {
            if (en_phase == PH_GAP) {
                if (gap_left <= 0) {
                    fade = fade_t = 1.0f;
                    new_piece();
                    bar_left = 1.0f;
                } else if ((int)k > gap_left) {
                    k = (uint32_t)gap_left;
                }
            } else if (skipping && fade < 0.002f) {   /* skipped: faded out, a short break */
                quiet();
                skipping = 0;
                en_phase = PH_GAP;
                en_section = S_GAP;
                gap_left = (int)(EN_SR * 0.9f);
            } else if (en_phase == PH_END && ring_left > 0) {
                if (ring_left <= (int)k) {       /* the last chord has rung: hands off, the gap */
                    hush();
                    ring_left = 0;
                    en_phase = PH_GAP;
                    en_section = S_GAP;
                    gap_left = (int)(EN_SR * (1.6f + 1.4f * frand()));
                } else {
                    ring_left -= (int)k;
                }
            } else {
                if (bar_left <= 0.0f)
                    compose();
                if (en_phase == PH_BODY) {
                    seq = 1;
                    if ((float)k > bar_left)
                        k = (uint32_t)bar_left + 1u;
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
            bar_left -= (float)k;
        if (en_playing && en_phase == PH_GAP)
            gap_left -= (int)k;
        if (en_playing && en_phase == PH_BODY) { /* the step, for the screen */
            step_pos += (float)k;
            i = (int)(step_pos / step_len);
            en_step = (uint8_t)(i >= en_nstep ? en_nstep - 1 : i);
        }
        clock_ms(k);
        if (en_playing && en_phase != PH_GAP)    /* the piece's time: held while resting */
            en_track_ms = en_now_ms - pstart;
        else
            pstart = en_now_ms - en_track_ms;
        for (i = 0; i < 4; i++) {
            float t = en_mix_gain(par[P_MELODY + i]);
            mixg[i] += (t - mixg[i]) * fm_minf((float)k * (1.0f / 900.0f), 1.0f);
            if (t == 0.0f && mixg[i] < 1e-4f)
                mixg[i] = 0.0f;
        }
        for (j = 0; j < k; j++)
            bufl[j] = bufr[j] = 0.0f;
        drift_tick(k);
        render_leads(k);
        render_pads(k);
        render_bass(k);
        render_drums(k);
        render_space(k);
        render_bus(out, k, gain);
        {                                        /* whether the two lines sound (the screen's keys) */
            uint8_t a = 0, b = 0;
            for (i = 0; i < NV; i++)
                if (sv[i].on && sv[i].gate) {
                    a |= sv[i].part == PT_MEL;
                    b |= sv[i].part == PT_CTR;
                }
            en_mel_on = a;
            en_ctr_on = b;
        }
        vu_n += k;
        if (vu_n >= 2048u) {
            float l = fm_sqrtf(vu_acc_l / (float)vu_n), r = fm_sqrtf(vu_acc_r / (float)vu_n);
            en_vu_l = en_vu_l + (fm_minf(l * 4.0f, 1.2f) - en_vu_l) * 0.45f;
            en_vu_r = en_vu_r + (fm_minf(r * 4.0f, 1.2f) - en_vu_r) * 0.45f;
            vu_acc_l = vu_acc_r = 0.0f;
            vu_n = 0;
        }
        out += 2 * k;
        n -= k;
    }
}
