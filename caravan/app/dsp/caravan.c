/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * CARAVAN: ashtonwallen, 2026 */
/* The instrument (caravan.h). One compilation unit, -O2. The command queue and the render's shape are AMB-1's (by
 * way of FELT PIANO, CAVE and GLASS HARP). Release 1.1 rewrote the music and the voices: hand-written tunes,
 * walking figures and taqsim gestures per maqam family, played by an oud, a ney and a frame drum and darbuka as
 * players would, in a day with a shape. */
#include "caravan.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
const char *const EN_IQA_NAME[IQ_N] = {"free", "ayyub", "wahda", "maqsum", "baladi", "saidi", "malfuf", "heartbeat",
                                       "sama'i"};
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
/* Seven degrees in cents above the tonic, tuned as played rather than as the quarter-tone grid: Bayati's and Saba's
 * second a little above a quarter tone (160), Rast's third at 355 and its seventh at 1060 going up, Hijaz's second
 * low and its third a little low (the augmented second wide). alt6: the seventh degree on the way down where the
 * practice changes it (Rast's B half-flat to B flat, Nahawand's leading note to the minor seventh), 0 if none.
 * fam: which book of written material fits (the lower jins a tetrachord, a pentachord, or Saba); gh: the ghammaz,
 * the degree where the upper jins begins and phrases rest */
enum { FAM_T, FAM_P, FAM_S, FAM_N };
typedef struct {
    const char *name;
    int16_t c[7];
    int16_t alt6;
    uint8_t fam, gh;
} maqam_t;
enum { MQ_HIJAZ, MQ_BAYATI, MQ_RAST, MQ_KURD, MQ_NAHAWAND, MQ_SABA, MQ_NIKRIZ, MQ_AJAM, MQ_HIJAZKAR, MQ_N };
static const maqam_t MAQ[MQ_N] = {
    {"Hijaz", {0, 90, 390, 500, 700, 800, 1000}, 0, FAM_T, 3},
    {"Bayati", {0, 160, 300, 500, 700, 800, 1000}, 0, FAM_T, 3},
    {"Rast", {0, 200, 355, 500, 700, 900, 1060}, 1000, FAM_P, 4},
    {"Kurd", {0, 100, 300, 500, 700, 800, 1000}, 0, FAM_T, 3},
    {"Nahawand", {0, 200, 300, 500, 700, 800, 1100}, 1000, FAM_P, 4},
    {"Saba", {0, 160, 300, 400, 700, 800, 1000}, 0, FAM_S, 2},
    {"Nikriz", {0, 200, 300, 600, 700, 900, 1000}, 0, FAM_P, 4},
    {"Ajam", {0, 200, 400, 500, 700, 900, 1100}, 0, FAM_P, 4},
    {"Hijazkar", {0, 100, 400, 500, 700, 800, 1100}, 0, FAM_P, 4},
};

/* -------------------------------------------------------------- routes --- */
/* each route: its knobs' recipe, its two maqamat (the day's, the evening's: same tonic, so the drone holds), the
 * oud's tonic (MIDI, octave 3), a walking tempo, its rhythms (walking, oasis, camp), how stormy, its palette */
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
    {"Indigo Veil",    {40, 36, 45, 40, 65, 45, 70, 40}, {MQ_KURD, MQ_HIJAZ}, 52, 76, IQ_AYYUB, IQ_BALADI, IQ_WAHDA, 45, 3},
    {"Waterskin",      {50, 33, 75, 30, 50, 55, 60, 55}, {MQ_NAHAWAND, MQ_KURD}, 48, 96, IQ_AYYUB, IQ_MAQSUM, IQ_SAIDI, 30, 4},
    {"Hamada",         {35, 38, 35, 70, 60, 45, 70, 45}, {MQ_SABA, MQ_BAYATI}, 50, 72, IQ_AYYUB, IQ_SAIDI, IQ_WAHDA, 90, 5},
    {"Frankincense",   {50, 33, 50, 35, 60, 55, 60, 60}, {MQ_NIKRIZ, MQ_NAHAWAND}, 48, 88, IQ_AYYUB, IQ_BALADI, IQ_BALADI, 40, 6},
    {"Five Wells",     {60, 30, 80, 25, 45, 65, 60, 55}, {MQ_AJAM, MQ_NAHAWAND}, 53, 104, IQ_MALFUF, IQ_MAQSUM, IQ_SAIDI, 25, 7},
    {"Khamsin",        {55, 33, 45, 80, 55, 50, 70, 50}, {MQ_HIJAZKAR, MQ_HIJAZ}, 48, 90, IQ_AYYUB, IQ_SAIDI, IQ_BALADI, 100, 8},
    {"Hobble Rope",    {35, 40, 40, 35, 70, 40, 65, 40}, {MQ_KURD, MQ_BAYATI}, 55, 70, IQ_AYYUB, IQ_BALADI, IQ_WAHDA, 40, 9},
    {"Saddle Blanket", {45, 33, 50, 40, 55, 50, 60, 50}, {MQ_HIJAZ, MQ_NAHAWAND}, 53, 80, IQ_AYYUB, IQ_MAQSUM, IQ_BALADI, 50, 10},
    {"Date Stone",     {60, 30, 60, 35, 45, 60, 60, 55}, {MQ_RAST, MQ_NAHAWAND}, 53, 98, IQ_MALFUF, IQ_SAIDI, IQ_BALADI, 35, 11},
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
static int deg_cents_of(int style, int mode, int deg, int desc)
{
    const maqam_t *m = &MAQ[rt(style)->mq[mode & 1]];
    int o = fdiv7(deg), r = deg - 7 * o;
    return rt(style)->tonic * 100 + 1200 * o + (desc && r == 6 && m->alt6 ? m->alt6 : m->c[r]);
}
int en_deg_cents(int style, int mode, int deg) { return deg_cents_of(style, mode, deg, 0); }
int en_in_mode(int style, int mode, int cents)
{
    const maqam_t *m = &MAQ[rt(style)->mq[mode & 1]];
    int k, rel = ((cents - rt(style)->tonic * 100) % 1200 + 1200) % 1200;
    for (k = 0; k < 7; k++) {
        int d = rel - m->c[k];
        if (d > -8 && d < 8)
            return 1;
    }
    if (m->alt6 && rel - m->alt6 > -8 && rel - m->alt6 < 8)
        return 1;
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

/* ------------------------------------------------------ the written music --- */
/* Everything the musicians play is written here, in degrees of the maqam (0 the qarar, the tonic; 7 its octave;
 * negative below), one token a note: the degree, then its length (s a sixteenth, e an eighth, d a dotted eighth,
 * q a quarter, Q a dotted quarter, h a half, H a dotted half, w a whole), r a rest; '|' a bar line (checked).
 * Three books, one per maqam family: T (the lower jins a tetrachord, ghammaz on the fourth degree: Hijaz, Bayati,
 * Kurd), P (a pentachord, ghammaz on the fifth: Rast, Nahawand, Nikriz, Ajam, Hijazkar) and S (Saba, which rests
 * on its third, F over D, and never reaches its octave). The players add the ornaments, fresh each time.
 *
 * Tunes have a refrain (the taslim) and two verses (khanat), played R R K1 R K2 R: the refrain ends on the qarar,
 * a verse rises into the upper jins and rests on the ghammaz or comes home. Meters: 8 (2/4: longa-like, played
 * over malfuf), 16 (4/4: maqsum, baladi, saidi, wahda), 20 (10/8: sama'i thaqil). */
enum { U_OASIS = 1, U_CAMP = 2, U_WALK = 4, U_HEAT = 8, U_FREE = 16 };
typedef struct {
    uint8_t fam, meter, iq, use;
    const char *sec[3];                          /* the refrain, the first verse, the second */
} tune_t;
static const tune_t TUNES[] = {
    /* ---- T: Hijaz, Bayati, Kurd (on D: 0 D, 1 Eb/E-half-flat/Eb, 2 F#/F/F, 3 G, 4 A, 5 Bb, 6 C) */
    {FAM_T, 16, IQ_MAQSUM, U_OASIS | U_WALK,
     {"4q 3e 4e 5q 4q | 3e 2e 3e 4e 3q 2q | 2e 3e 2e 1e 2q 1e 2e | 3e 2e 1e 2e 0h",
      "3q 4e 5e 6q 5e 4e | 5e 6e 7q 6e 5e 4q | 4e 5e 4e 3e 2e 3e 4q | 3e 4e 3e 2e 3h",
      "7q 6e 5e 6q 5e 4e | 5e 4e 3e 4e 5q 4q | 3e 2e 3e 4e 3e 2e 1e 2e | 1e 2e 1e -1e 0h"}},
    {FAM_T, 20, IQ_SAMAI, U_CAMP,
     {"0Q 1q 2q 3Q | 4Q 3q 2q 3e 2e 1e | 2Q 3q 4q 3e 2e 1e | 3e 2e 1q 2e 1e 0h",
      "3Q 4q 5q 4Q | 5e 6e 7q 6q 5e 4e 5e 4e | 4Q 5e 4e 3q 2e 3e 4e | 4q 2e 4e 3H",
      "7Q 6q 5q 6Q | 7e 6e 5e 4e 5q 4q 3e 4e | 3Q 2e 1e 2q 3Q | 3e 2e 1q 2e 1e 0h"}},
    {FAM_T, 8, IQ_MALFUF, U_OASIS | U_WALK,
     {"0e 1e 2e 3e | 4q 3e 2e | 3e 4e 3e 2e | 3h | 4e 5e 4e 3e | 2q 3e 2e | 1e 2e 1e -1e | 0h",
      "3e 4e 5e 6e | 7q 6e 5e | 6e 5e 4e 5e | 4h | 3e 4e 5e 4e | 3q 2e 3e | 2e 3e 4e 2e | 3h",
      "7e 7e 6e 5e | 6q 5e 4e | 5e 4e 3e 4e | 5h | 4e 3e 2e 3e | 4q 3e 2e | 1e 2e 1e -1e | 0h"}},
    {FAM_T, 16, IQ_WAHDA, U_HEAT | U_CAMP | U_WALK | U_FREE,
     {"0q 1e 2e 3h | 4e 3e 2e 1e 2h | 3e 2e 1e 2e 1q -1q | 0w",
      "3q 4e 5e 4h | 5e 6e 5e 4e 3h | 4e 3e 2e 3e 4q 2q | 3w",
      "7h 6e 5e 4q | 5e 4e 3e 2e 3h | 2e 1e 2e 3e 2q 1q | 0w"}},
    {FAM_T, 16, IQ_BALADI, U_OASIS | U_WALK,
     {"3e 3s 3s 4e 3e 2q 1q | 2e 3e 2e 1e 2h | 3e 3s 3s 4e 5e 4q 3q | 2e 3e 2e 1e 0h",
      "4q 5e 6e 7q 6q | 5e 6e 5e 4e 5h | 4e 5e 4e 3e 4q 2q | 3w",
      "7e 7s 7s 6e 5e 6q 4q | 5e 6e 5e 4e 3h | 3e 2e 3e 4e 2q 1q | 0w"}},
    /* ---- P: Rast, Nahawand, Nikriz, Ajam, Hijazkar (on C: 0 C, 1 D, 2 E-half-flat/Eb/E, 3 F/F#, 4 G, 5 A/Ab, 6 B) */
    {FAM_P, 16, IQ_MAQSUM, U_OASIS | U_WALK,
     {"0e 1e 2e 3e 4q 4q | 5e 4e 3e 4e 5q 4q | 3e 2e 3e 4e 3e 2e 1q | 2e 3e 2e 1e 0h",
      "4q 5e 6e 7q 6e 5e | 6e 7e 6e 5e 4q 5q | 4e 5e 4e 3e 2e 3e 4q | 5e 4e 3e 5e 4h",
      "7h 6e 5e 6e 7e | 8e 7e 6e 5e 4h | 3e 4e 3e 2e 1e 2e 3q | 1e 2e 1e -1e 0h"}},
    {FAM_P, 20, IQ_SAMAI, U_CAMP,
     {"0Q 1q 2q 3Q | 4Q 5e 4e 3q 2e 3e 4e | 3Q 2e 1e 2q 3e 2e 1e | 2e 1e 0q 1e -1e 0h",
      "4Q 5q 6q 7Q | 7e 6e 5e 6e 5q 4q 5e 4e | 3Q 4e 5e 4q 3e 2e 3e | 3e 2e 3e 5e 4H",
      "7Q 8q 7q 6Q | 5e 6e 5e 4e 5q 4e 3e 4e 3e | 2Q 3e 2e 1q 2Q | 2e 1e 0q 1e -1e 0h"}},
    {FAM_P, 8, IQ_MALFUF, U_OASIS | U_WALK,
     {"0e 2e 4e 2e | 3e 2e 1e 2e | 3e 4e 5e 4e | 3e 2e 1q | 0e 2e 4e 5e | 6e 5e 4e 3e | 2e 3e 2e 1e | 0h",
      "4e 5e 6e 7e | 6e 5e 4q | 5e 6e 7e 6e | 5e 4e 3q | 4e 5e 4e 3e | 2e 3e 4q | 5e 4e 3e 5e | 4h",
      "7e 8e 7e 6e | 5e 6e 7q | 6e 5e 4e 3e | 2e 3e 4q | 3e 2e 3e 4e | 3e 2e 1q | 1e 2e 1e -1e | 0h"}},
    {FAM_P, 16, IQ_WAHDA, U_HEAT | U_CAMP | U_WALK | U_FREE,
     {"0q 1e 2e 3e 2e 1q | 2h 3e 2e 1q | 0e 1e 2e 3e 4q 2q | 1e 2e 1e -1e 0h",
      "4h 5e 4e 3q | 4e 5e 6e 5e 4h | 3e 4e 5e 4e 3q 2q | 3e 2e 3e 5e 4h",
      "7h 6e 5e 4q | 5e 6e 5e 4e 3h | 2e 3e 4e 3e 2q 1q | 0w"}},
    {FAM_P, 16, IQ_SAIDI, U_OASIS | U_WALK,
     {"4e 4s 4s 5e 4e 3q 2q | 3e 4e 3e 2e 1h | 2e 2s 2s 3e 2e 1q 2e 1e | 0w",
      "4q 5e 6e 7q 7q | 6e 7e 6e 5e 4h | 5e 6e 5e 4e 3q 2e 3e | 4w",
      "7e 7s 7s 8e 7e 6q 5q | 6e 5e 4e 3e 4h | 3e 2e 3e 4e 2q 1q | 0w"}},
    /* ---- S: Saba (on D: 0 D, 1 E-half-flat, 2 F, 3 Gb, 4 A, 5 Bb, 6 C) */
    {FAM_S, 20, IQ_SAMAI, U_CAMP,
     {"2Q 3q 2q 1Q | 2Q 1e 0e 1q 2e 1e 2e | 3Q 4q 3q 2e 1e 2e | 1e 2e 1q 0e -1e 0h",
      "2Q 4q 5q 4Q | 5e 6e 5e 4e 3q 4q 3e 2e | 3Q 2e 3e 4q 3e 2e 1e | 2e 3e 2e 1e 2H",
      "4Q 5q 6q 5Q | 4e 5e 4e 3e 2q 3q 2e 1e | 2Q 3e 2e 1q 2Q | 1e 2e 1q 0e -1e 0h"}},
    {FAM_S, 16, IQ_MAQSUM, U_OASIS | U_WALK | U_HEAT,
     {"2e 2e 3e 2e 1q 2q | 3e 2e 1e 0e 1h | 2e 3e 4e 3e 2e 1e 2q | 1e 2e 1e -1e 0h",
      "4q 5e 4e 3q 2q | 3e 4e 5e 4e 3h | 2e 3e 2e 1e 2q 3q | 2w",
      "5q 6e 5e 4q 3e 4e | 5e 4e 3e 2e 3h | 2e 1e 2e 3e 2q 1q | 0w"}},
    {FAM_S, 16, IQ_WAHDA, U_HEAT | U_CAMP | U_WALK | U_OASIS | U_FREE,
     {"0q 1e 2e 3h | 2e 1e 2e 3e 2h | 1e 2e 1e 0e 1q -1q | 0w",
      "2q 3e 4e 5h | 4e 3e 4e 3e 2h | 3e 2e 1e 2e 3q 2q | 2w",
      "4h 5e 4e 3q | 2e 3e 2e 1e 2h | 1e 2e 1e 0e 1q -1q | 0w"}},
};
#define NTUNES (int)(sizeof TUNES / sizeof TUNES[0])

/* walking figures: the oud's two bars of 2/4 low on the qarar, looped under the gait */
static const char *const FIG_T[] = {"0q -3e 0e | 1e 0e -1e 0e", "0e 1e 2e 1e | 0q -3q", "3e 2e 1e 2e | 0q 0e -1e",
                                    "0e -3e 0e 1e | 2e 1e 0q", "0q 2e 1e | 0e -1e 0q", "3q 2e 1e | 2e 1e 0q"};
static const char *const FIG_P[] = {"0q -3e 0e | 1e 0e -1e 0e", "0e 1e 2e 1e | 0q -3q", "0e -3e 0e 2e | 1e 0e -1q",
                                    "4e 3e 2e 1e | 0q -3q", "0q 2e 1e | 0e -1e 0q", "2e 1e 0e 1e | 2e 1e 0q"};
static const char *const FIG_S[] = {"0q -1e 0e | 1e 2e 1e 0e", "2e 1e 0e 1e | 2q 0q", "0e 1e 2e 3e | 2e 1e 0q",
                                    "2q 1e 0e | -1e 0e 0q"};
static const char *const *const FIGS[FAM_N] = {FIG_T, FIG_P, FIG_S};
static const uint8_t NFIG[FAM_N] = {6, 6, 4};

/* taqsim gestures (free time: the lengths are proportions), by their place in the sayr: an opening on the qarar,
 * the lower jins, the rise to the ghammaz and a rest there, the upper jins, the peak, the descent, the qafla home */
enum { G_OPEN, G_LOW, G_GHAM, G_UP, G_PEAK, G_DESC, G_QAFLA, G_N };
#define GMAX 5
static const char *const GEST[FAM_N][G_N][GMAX] = {
    {   /* T */
        {"0q 1e 2e 1e 0h", "-1e 0e 1e 2q 1e 0e 1e 0H", "0e 0e 1e 2e 3q 2e 1e 0h", "2q 1e 0e -1e 0h", 0},
        {"0e 1e 2e 3e 2e 1e 2q 1e 0h", "2e 3e 2e 1e 2e 1e 0e -1e 0H", "1e 2e 3q 2e 1e 2h", "3e 2e 1e 0e 1e 2e 1h 0h", 0},
        {"0e 1e 2e 3H", "2e 3e 4e 3e 2e 3H", "1e 2e 3e 4q 3H", "4e 3e 2e 3q 4e 3H", 0},
        {"3e 4e 5e 4e 3e 4H", "4e 5e 6e 5q 4e 3h", "3e 4e 5e 6e 5e 4e 5e 4H", "5q 4e 3e 4e 5e 4e 3H", 0},
        {"4e 5e 6e 7H", "5e 6e 7q 8e 7e 6e 7H", "6e 7e 6e 5e 6e 7H", "7q 8e 9e 8e 7e 6e 7H", 0},
        {"7e 6e 5e 4e 3H", "6e 5e 4e 5e 4e 3e 4e 3H", "7q 6e 5e 6e 5e 4q 3H", "5e 4e 3e 4e 5e 4e 3H", 0},
        {"3e 2e 1e 2e 1e 0w", "4e 3e 2e 1e 0w", "2e 3e 2e 1e -1e 0w", "3e 2e 3e 1e 2e 1e 0w", "1e 2e 1e 0e -1e 0w"},
    },
    {   /* P */
        {"0q 1e 2e 1e 0h", "-1e 0e 1e 2q 1e 0e -1e 0H", "0e 0e 1e 2e 3q 2e 1e 0h", "2q 1e 0e -1e 0h", 0},
        {"0e 1e 2e 3e 2e 1e 2q 1e 0h", "2e 3e 4q 3e 2e 1e 2h", "1e 2e 3e 2e 1e 2e 0H", "3e 2e 1e 0e 1e 2e 1e 0h", 0},
        {"0e 1e 2e 3e 4H", "2e 3e 4e 5e 4e 3e 4H", "3e 4e 5q 4H", "5e 4e 3e 4q 5e 4H", 0},
        {"4e 5e 6e 5e 4H", "5e 6e 7q 6e 5e 4h", "4e 5e 6e 7e 6e 5e 6e 5e 4H", "6q 5e 4e 5e 6e 5e 4H", 0},
        {"5e 6e 7H", "6e 7e 8q 9e 8e 7H", "7e 8e 7e 6e 7H", "7q 8e 9e 8e 7e 6e 7H", 0},
        {"7e 6e 5e 4H", "8e 7e 6e 5e 6e 5e 4H", "7q 6e 5e 6e 5e 4q 3e 4H", "6e 5e 4e 5e 6e 5e 4H", 0},
        {"4e 3e 2e 1e 0w", "3e 2e 1e 2e 1e 0w", "2e 3e 2e 1e -1e 0w", "4e 3e 2e 3e 2e 1e 0w", "1e 2e 1e 0e -1e 0w"},
    },
    {   /* S: Saba circles F and G flat and comes home; its peak is the upper A and B flat */
        {"0q 1e 2e 1e 0h", "-1e 0e 1e 2H", "0e 1e 2e 3q 2e 1e 2H", 0, 0},
        {"2e 3e 2e 1e 2H", "1e 2e 3e 2e 1e 0h", "3q 2e 1e 2e 3e 2H", 0, 0},
        {"0e 1e 2e 3e 2H", "3e 2e 3e 4e 3e 2H", "1e 2e 3q 2H", 0, 0},
        {"2e 3e 4e 5e 4e 3e 4H", "4e 5e 6e 5e 4H", "3e 4e 5q 4e 3e 2H", 0, 0},
        {"4e 5e 6q 5e 4H", "5e 6e 5e 4e 3e 4H", 0, 0, 0},
        {"5e 4e 3e 2H", "6e 5e 4e 3e 2e 3e 2H", "4e 3e 2e 3e 2H", 0, 0},
        {"3e 2e 1e 0w", "2e 1e 2e 1e 0w", "1e 2e 1e -1e 0w", "3e 2e 3e 1e 2e 1e 0w", 0},
    },
};

/* ---- reading it */
#define F_NEW 1                                  /* a phrase begins (tongued, a breath before) */
#define F_END 2                                  /* a phrase's last note */
#define F_TREM 4                                 /* the oud's tremolo (risha) */
#define F_ACC 8                                  /* an accent */
#define F_SLIDE 16                               /* slid (oud) or bent (ney) into */
#define F_TURN 32                                /* a grace from the note above */
#define F_DESC 64                                /* on the way down (the seventh's lower form) */
#define RST 99
typedef struct {
    int8_t d;
    uint8_t l, f;
} nt_t;
static int tok_len(char c)
{
    switch (c) {
    case 's': return 1;
    case 'e': return 2;
    case 'd': return 3;
    case 'q': return 4;
    case 'Q': return 6;
    case 'h': return 8;
    case 'H': return 12;
    case 'w': return 16;
    default: return 0;
    }
}
/* the notes of a written line; bars: the length of each bar (sixteenths), if asked */
static int parse(const char *s, nt_t *o, int max, int *bars, int *nbars)
{
    int n = 0, b = 0, nb = 0, k;
    while (s && *s) {
        int neg = 0, d = 0, any = 0, l;
        while (*s == ' ')
            s++;
        if (!*s)
            break;
        if (*s == '|') {
            if (bars && nb < 32)
                bars[nb] = b;
            nb++;
            b = 0;
            s++;
            continue;
        }
        if (*s == 'r') {
            d = RST;
            any = 1;
            s++;
        } else {
            if (*s == '-') {
                neg = 1;
                s++;
            }
            while (*s >= '0' && *s <= '9') {
                d = d * 10 + (*s++ - '0');
                any = 1;
            }
            if (neg)
                d = -d;
        }
        l = tok_len(*s);
        if (!any || !l)                          /* (a fault: the material check reports it) */
            return -1;
        s++;
        if (n < max) {
            o[n].d = (int8_t)d;
            o[n].l = (uint8_t)l;
            o[n].f = 0;
            n++;
        }
        b += l;
    }
    if (bars && nb < 32)
        bars[nb] = b;
    if (nbars)
        *nbars = nb + 1;
    for (k = 0; k < n; k++) {                    /* the shape: where phrases start and end, which notes go down */
        if (k == 0 || o[k - 1].d == RST)
            o[k].f |= F_NEW;
        if (k == n - 1 || o[k + 1].d == RST)
            o[k].f |= F_END;
        if (k < n - 1 && o[k + 1].d != RST && o[k + 1].d < o[k].d)
            o[k].f |= F_DESC;
        if (k == n - 1 && k > 0 && o[k - 1].d > o[k].d)
            o[k].f |= F_DESC;
    }
    return n;
}
static int len16(const nt_t *o, int n)
{
    int k, t = 0;
    for (k = 0; k < n; k++)
        t += o[k].l;
    return t;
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
/* a band-pass biquad (RBJ, 0 dB peak) */
typedef struct {
    float b0, a1, a2, x1, x2, y1, y2;
} bq_t;
static void bq_bp(bq_t *b, float f, float Q)
{
    float w = FM_TWO_PI * f / EN_SR, al = fm_sinf(w) / (2.0f * Q), a0 = 1.0f + al;
    b->b0 = al / a0;
    b->a1 = -2.0f * fm_cosf(w) / a0;
    b->a2 = (1.0f - al) / a0;
}
static inline float bq(bq_t *b, float x)
{
    float y = b->b0 * (x - b->x2) - b->a1 * b->y1 - b->a2 * b->y2;
    b->x2 = b->x1;
    b->x1 = x;
    b->y2 = b->y1;
    b->y1 = y;
    return y;
}

#define BLK 64
static float bufl[BLK], bufr[BLK], rvin[BLK], oudb[BLK];
static float g_oud, g_ney, g_drum, g_drone, g_desert;   /* the mix, as gains */
static int mode_i;                               /* the maqam playing (0 the day's, 1 the evening's) */
static const maqam_t *mq(void) { return &MAQ[rt(style_i)->mq[mode_i & 1]]; }
static int deg_c(int deg, int desc) { return deg_cents_of(style_i, mode_i, deg, desc); }

/* ------------------------------------------------------------ the oud --- */
/* A course of two strings a few cents apart, each a plucked-string loop (Karplus and Strong: a delay a period long
 * read between samples, so it can slide; a one-pole low-pass in the loop, so the highs die first, as on gut and
 * nylon; a loss a period from the note's ring, the low-pass's own loss allowed for). The risha's stroke fills the
 * loop with the string's shape under the plectrum (a triangle peaked near the bridge, rounded by the stroke: harder
 * is brighter), never noise, plus a short soft tick of the quill. The course rings on until the next note damps it
 * (a finger lifted); a slide carries the ringing course to the next note. The tremolo restrikes the same course.
 * Then the bowl: its air (a low resonance) and its belly, and a knock of wood with each stroke. */
#define KSN 1024
#define KSM (KSN - 1)
#define NOUD 5
static float ks_buf[NOUD * 2 * KSN] EN_POOL;
static float shp[KSN];
typedef struct {
    float *b[2];
    int w;
    float d[2], dt[2], gk;                       /* the delays now, their targets (a slide), the glide a block */
    float lp[2], a, comp, xp;                    /* the loop's low-pass: state, coefficient, its delay; the last out */
    float g, gd;                                 /* the loss a period: ringing, damped */
    float snap, sh;                              /* the quill's tick */
    float gl, gr;
    float lvl, vel, bright;
    int32_t trem_cnt, trem_per;
    int16_t trem_n, cents;
    uint8_t on, key, damp, trem_up;
    uint32_t age;
} oud_t;
static oud_t oud[NOUD];
static uint32_t oud_age;
static float oud_line_gain = 1.0f, oud_knock, knock_lp;

static float oud_loss(float f0, float a, float t60)   /* the loss a period, the low-pass's own allowed for */
{
    float w = FM_TWO_PI * f0 / EN_SR, b = 1.0f - a;
    float hm = a / fm_sqrtf(1.0f - 2.0f * b * fm_cosf(w) + b * b);
    return fm_minf(fm_expf(-6.9078f / (t60 * f0)) / hm, 0.9995f);
}

/* the shape into loop k; keep: what is left of the ringing string (a restrike), else 0 */
static void oud_excite(oud_t *v, int k, float amp, float bright, float keep)
{
    float *b = v->b[k], lp = 0.0f, lp2 = 0.0f, sum = 0.0f, a, f0 = EN_SR / (v->dt[k] + v->comp);
    int n = (int)(v->d[k] + v->comp), i, K;
    if (n > KSM - 2)
        n = KSM - 2;
    if (n < 8)
        n = 8;
    K = (int)((0.12f + 0.05f * frand() + 0.025f * (float)k) * (float)n);
    if (K < 1)
        K = 1;
    a = onepole(fm_clampf(1500.0f + 9000.0f * bright + 3.0f * f0, 600.0f, 16000.0f));
    for (i = 0; i < n; i++) {
        float tri = i < K ? (float)i / (float)K : (float)(n - i) / (float)(n - K);
        tri += 0.7f * (i < K ? 1.0f : -(float)K / (float)(n - K));   /* the quill's push: brighter than the shape alone */
        lp += (tri + 0.02f * noise(&nrng) - lp) * a;
        lp2 += (lp - lp2) * a;                   /* (two poles: the stroke rounded) */
        shp[i] = lp2;
        sum += lp2;
    }
    sum /= (float)n;
    for (i = 0; i < n; i++) {
        int at = (v->w - n + i) & KSM;
        float x = (shp[i] - sum) * amp;
        if (keep > 0.0f) {                       /* restruck: the old ring touched, faded across the join */
            float kk = i < 24 ? 1.0f - (1.0f - keep) * (float)i / 24.0f : keep;
            b[at] = b[at] * kk + x;
        } else
            b[at] = x;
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
    for (i = 0; i < NOUD; i++)                   /* the oldest that is not a key held */
        if (oud[i].age < old && !oud[i].key) {
            old = oud[i].age;
            v = &oud[i];
        }
    return v ? v : &oud[0];
}

static void oud_tune(oud_t *v, int cents, int now)
{
    int k;
    for (k = 0; k < 2; k++) {
        float c = (float)cents + (k ? 2.2f : -1.3f);
        v->dt[k] = fm_minf(EN_SR / ctof(c) - v->comp, (float)(KSN - 8));
        if (now)
            v->d[k] = v->dt[k];
    }
}

/* a note on the oud: cents, level 0..1. Returns the voice */
static oud_t *pluck(int cents, float vel, int key, int role)
{
    oud_t *v = oud_get();
    float tone = pf(P_TONE), f = ctof((float)cents), t60, hi = fm_clampf(((float)cents - 4800.0f) / 1500.0f, -1.0f, 1.0f);
    int k;
    v->cents = (int16_t)cents;
    v->a = fm_clampf(0.5f + 0.3f * tone + 0.1f * hi + 0.1f * vel, 0.3f, 0.92f);
    v->comp = (1.0f - v->a) / v->a;
    t60 = fm_clampf(3.2f * fm_exp2f(-((float)cents - 4800.0f) / 1500.0f), 1.1f, 4.5f);
    v->g = oud_loss(f, v->a, t60);
    v->gd = oud_loss(f, v->a, 0.09f);
    v->gk = 1.0f - fm_expf(-(float)BLK / (0.035f * EN_SR));
    oud_tune(v, cents, 1);
    v->vel = vel;
    v->bright = fm_clampf((0.25f + 0.55f * vel) * (0.45f + 0.8f * tone), 0.05f, 1.0f);
    for (k = 0; k < 2; k++) {
        v->lp[k] = 0.0f;
        oud_excite(v, k, (0.06f + 0.94f * vel * vel) * (k ? 0.8f : 1.0f), v->bright, 0.0f);
    }
    v->snap = (0.02f + 0.05f * v->bright) * vel;
    v->xp = 0.0f;
    {
        float p = fm_clampf(((float)cents - 5000.0f) / 2400.0f, -0.4f, 0.4f) * (0.3f + 0.7f * pf(P_WIDTH));
        p -= 0.15f * pf(P_WIDTH);
        v->gl = 0.8f * (1.0f - p);
        v->gr = 0.8f * (1.0f + p);
    }
    oud_knock += 0.05f * vel * vel;
    v->lvl = vel;
    v->trem_n = 0;
    v->on = 1;
    v->key = (uint8_t)key;
    v->damp = 0;
    v->age = ++oud_age;
    en_notes_played++;
    en_last_note_ms = en_now_ms;
    en_last_cents = (int16_t)(cents - rt(style_i)->tonic * 100);
    DBG_NOTE(cents, vel, role, mode_i);
    (void)role;
    return v;
}
/* the left hand slides the ringing course to the next note: a touch of the risha with it */
static void oud_slide(oud_t *v, int cents, float vel, float sec)
{
    int k;
    v->cents = (int16_t)cents;
    v->gk = 1.0f - fm_expf(-(float)BLK / (sec * EN_SR));
    oud_tune(v, cents, 0);
    for (k = 0; k < 2; k++)
        oud_excite(v, k, 0.25f * vel, v->bright * 0.7f, 0.8f);
    v->damp = 0;
    v->trem_n = 0;
    en_notes_played++;
    en_last_note_ms = en_now_ms;
    en_last_cents = (int16_t)(cents - rt(style_i)->tonic * 100);
    DBG_NOTE(cents, vel, R_OUD, mode_i);
}
static void oud_damp(oud_t *v)
{
    if (v && v->on)
        v->damp = 1;
}
/* the tremolo: down and up strokes on the same course, sec long */
static void oud_trem(oud_t *v, float sec)
{
    float rate = 10.5f + 2.0f * pf(P_ORNAMENT);
    if (!v || !v->on)
        return;
    v->trem_per = (int32_t)(EN_SR / rate);
    v->trem_cnt = v->trem_per;
    v->trem_n = (int16_t)fm_clampf(sec * rate - 1.5f, 0.0f, 60.0f);
    v->trem_up = 1;
}

/* ------------------------------------------------------------ the ney --- */
/* An end-blown reed flute. The breath comes first: noise through a resonance tuned to the bore (a comb at the
 * note's period, so the breath itself is pitched and hollow), a little air above it; then the tone grows out of
 * it, a fundamental with soft harmonics that brighten as the player blows harder. A tongued note bends up into its
 * pitch from below; a slurred one glides. Vibrato comes late on a held note, in pitch and in breath. */
#define NCB 512
typedef struct {
    float ph, f, ft, gk;                         /* phase; Hz now, target; the glide a block */
    float amp, at, ka, kr;                       /* the tone: level, target, rise and fall a block */
    float br, brs, bk;                           /* the breath: level, its sustain, its fall a block */
    float press;                                 /* how hard it is blown (brightness) */
    float vph, vdep, held;
    float pan_l, pan_r;
    float cb[NCB];
    int cw;
    float clp, alp;
    uint8_t on;
} ney_t;
static ney_t ney;
static float ney_line_gain = 1.0f;

static void ney_note(int cents, float vel, int tongued, int bend)
{
    float f = ctof((float)cents);
    ney.ft = f;
    ney.press = 0.45f + 0.5f * vel;
    if (tongued || !ney.on || ney.amp < 0.02f) {
        float sc = bend ? 85.0f : 35.0f + 20.0f * frand();
        ney.f = f * fm_exp2f(-sc / 1200.0f);     /* from below, up into it */
        ney.gk = 1.0f - fm_expf(-(float)BLK / ((bend ? 0.22f : 0.08f) * EN_SR));
        ney.ka = 1.0f - fm_expf(-(float)BLK / ((0.07f + 0.08f * (1.0f - vel) + (ney.on ? 0.0f : 0.05f)) * EN_SR));
        ney.br = fm_maxf(ney.br, 0.7f + 0.3f * vel);   /* the breath's push */
        ney.vdep = 0.0f;
        ney.held = 0.0f;
        if (!ney.on)
            ney.amp = 0.0f;
    } else {                                     /* slurred: a glide, the breath steady */
        ney.gk = 1.0f - fm_expf(-(float)BLK / ((bend ? 0.16f : 0.045f) * EN_SR));
        ney.held = 0.0f;
        ney.vdep *= 0.3f;
        ney.br = fm_maxf(ney.br, 0.45f);
    }
    ney.brs = 0.3f + 0.15f * (1.0f - vel);
    ney.bk = 1.0f - fm_expf(-(float)BLK / (0.18f * EN_SR));
    ney.at = (0.55f + 0.45f * vel) * ney_line_gain;
    ney.on = 1;
    en_notes_played++;
    en_last_note_ms = en_now_ms;
    en_last_cents = (int16_t)(cents - rt(style_i)->tonic * 100);
    DBG_NOTE(cents, vel, R_NEY, mode_i);
}
static void ney_off(float sec)
{
    ney.at = 0.0f;
    ney.brs = 0.0f;
    ney.kr = 1.0f - fm_expf(-(float)BLK / (fm_maxf(sec, 0.03f) * EN_SR));
}

/* ---------------------------------------------------------- the drums --- */
/* The frame drum (a big bendir, a snare under the skin: a deep doum, an edge tek, finger ka's), the darbuka (a
 * goblet drum: a round doum, a ringing rim tek) and the riq's jingles. Every stroke is a soft strike (a half-sine
 * pulse a millisecond or three long, never an impulse) into the skin's modes, so it has a body and no click; noise
 * (the slap, the snare's buzz, the jingles) rises over a millisecond on its shared bands. */
enum { H_FDUM, H_FTEK, H_FKA, H_BDUM, H_BTEK, H_BKA, H_RIQ, H_RIQS, H_HEART, H_N };
const char *const EN_HIT_NAME[H_N] = {"doum", "tek", "ka", "DOUM", "TEK", "ka'", "riq", "riq.", "beat"};
enum { NB_THUMP, NB_SLAP, NB_BUZZ, NB_RIM, NB_JING, NB_N };
#define NDRUM 10
#define NMODE 4
typedef struct {
    float y1[NMODE], y2[NMODE], c[NMODE], r2[NMODE], gm[NMODE];
    float ex_amp, ex_w;                          /* the strike: its height, its phase step */
    int32_t ex_n, ex_i;
    float nz[NB_N], nzb[NB_N], nzr[NB_N];        /* each noise band: level, its fall a block, rising (0..1) */
    float lvl, rb, gl, gr;
    float f0, fdrop, fdk, t0, tmax;              /* the first mode's pitch fall (a doum); the longest ring */
    uint8_t on, nm;
} drum_t;
static drum_t dr[NDRUM];
static svfc_t nb_c[NB_N + 1];
static svf_t nb_s[NB_N + 1];
static float drum_line_gain = 1.0f;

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
static void mode_coef(drum_t *v, int m, float f, float t60)
{
    float r = fm_expf(-6.9078f / (t60 * EN_SR)), w = FM_TWO_PI * f / EN_SR;
    v->c[m] = 2.0f * r * fm_cosf(w);
    v->r2[m] = r * r;
}
/* a mode of the skin: a peak near amp after a strike of len seconds */
static void drum_mode(drum_t *v, float f, float amp, float t60, float len)
{
    int m = v->nm++;
    float w = FM_TWO_PI * f / EN_SR;
    mode_coef(v, m, f, t60);
    v->tmax = fm_maxf(v->tmax, t60);
    v->gm[m] = amp * fm_sinf(w) * FM_PI / (2.0f * len * EN_SR);
    v->y1[m] = v->y2[m] = 0.0f;
}
static void drum_noise(drum_t *v, int b, float amp, float t)
{
    v->nz[b] = amp;
    v->nzr[b] = 0.0f;
    v->nzb[b] = fm_expf(-(float)BLK / (t * EN_SR));
    v->tmax = fm_maxf(v->tmax, t * 6.9f);
}
static void drum_hit(int h, float vel)
{
    drum_t *v;
    float tone = pf(P_TONE), w = pf(P_WIDTH), p = 0.0f, len = 0.002f;
    int k;
    if (vel <= 0.0f)
        return;
    v = drum_get();
    for (k = 0; k < NB_N; k++)
        v->nz[k] = 0.0f;
    v->nm = 0;
    v->tmax = 0.02f;
    v->fdrop = 0.0f;
    switch (h) {
    case H_FDUM: case H_HEART: {                 /* the frame drum's doum: deep, round; the snare stirs */
        float s = h == H_HEART ? 0.6f : 1.0f;
        len = h == H_HEART ? 0.006f : 0.0035f;
        drum_mode(v, 76.0f, vel * 0.55f * s, 0.45f, len);
        drum_mode(v, 121.0f, vel * 0.3f * s, 0.28f, len);
        drum_mode(v, 166.0f, vel * 0.16f * s, 0.2f, len);
        v->f0 = 76.0f, v->fdrop = 0.07f, v->t0 = 0.5f;
        drum_noise(v, NB_THUMP, vel * 0.35f * s, 0.012f);
        if (h != H_HEART)
            drum_noise(v, NB_BUZZ, vel * (0.035f + 0.03f * tone), 0.07f);
        p = -0.12f;
        break;
    }
    case H_FTEK: case H_FKA: {                   /* its edge: higher, short; a slap; the snare */
        float s = h == H_FKA ? 0.38f : 1.0f;
        len = h == H_FKA ? 0.0016f : 0.0011f;
        drum_mode(v, 238.0f, vel * 0.42f * s, 0.12f, len);
        drum_mode(v, 392.0f, vel * 0.32f * s, 0.08f, len);
        drum_mode(v, 561.0f, vel * 0.2f * s, 0.055f, len);
        drum_noise(v, NB_SLAP, vel * (0.16f + 0.1f * tone) * s, 0.016f);
        drum_noise(v, NB_BUZZ, vel * (0.03f + 0.03f * tone) * s, 0.06f);
        p = -0.3f;
        break;
    }
    case H_BDUM: {                               /* the darbuka's doum: round, a little longer, its pitch falls */
        len = 0.0024f;
        drum_mode(v, 98.0f, vel * 0.6f, 0.38f, len);
        drum_mode(v, 162.0f, vel * 0.32f, 0.22f, len);
        drum_mode(v, 221.0f, vel * 0.22f, 0.15f, len);
        drum_mode(v, 296.0f, vel * 0.1f, 0.1f, len);
        v->f0 = 98.0f, v->fdrop = 0.09f, v->t0 = 0.42f;
        drum_noise(v, NB_THUMP, vel * 0.25f, 0.01f);
        p = 0.15f;
        break;
    }
    case H_BTEK: case H_BKA: {                   /* its rim: a ring of high modes, a dry crack of noise */
        float s = h == H_BKA ? 0.42f : 1.0f;
        len = h == H_BKA ? 0.0007f : 0.00045f;
        drum_mode(v, 760.0f, vel * 0.34f * s, 0.075f, len);
        drum_mode(v, 1210.0f, vel * 0.26f * s, 0.055f, len);
        drum_mode(v, 1830.0f, vel * 0.17f * s, 0.04f, len);
        drum_mode(v, 2540.0f, vel * 0.1f * s, 0.03f, len);
        drum_noise(v, NB_RIM, vel * (0.1f + 0.06f * tone) * s, 0.008f);
        p = 0.22f;
        break;
    }
    case H_RIQ: case H_RIQS: {                   /* the jingles: a shimmer of small brass cymbals, its small skin */
        float s = h == H_RIQS ? 0.35f : 1.0f;
        len = 0.0004f;
        drum_noise(v, NB_JING, vel * (0.06f + 0.03f * tone) * s, h == H_RIQS ? 0.045f : 0.085f);
        if (h == H_RIQ)
            drum_mode(v, 520.0f, vel * 0.06f, 0.05f, 0.0008f);
        p = 0.45f;
        break;
    }
    }
    v->ex_amp = 1.0f;
    v->ex_n = (int32_t)(len * EN_SR);
    if (v->ex_n < 4)
        v->ex_n = 4;
    v->ex_i = 0;
    v->ex_w = 0.5f / (float)v->ex_n;
    p *= 0.3f + 0.9f * w;
    v->gl = 0.8f * (1.0f - p);
    v->gr = 0.8f * (1.0f + p);
    v->lvl = vel;
    v->lvl = 1.0f;
    v->rb = fm_expf(-6.9078f * (float)BLK / (v->tmax * EN_SR));
    v->on = 1;
    DBG_NOTE(h, vel, R_DRUM, h);
}

/* -------------------------------------------------------------- the drone --- */
/* A warm hum: the tonic low, its fifth and octave, each a sine with a soft second harmonic, two copies a hair apart
 * (one each side, beating slowly), each breathing on its own slow swell. It comes and goes: it is never on for long */
typedef struct {
    float phl[3], phr[3], inl[3], inr[3];
    float lfo[3], lfi[3];
    float lvl, at;
    int16_t cents;
} drone_t;
static drone_t drn;
static float drone_gain = 1.0f;

static void drone_tune(void)
{
    static const int IV[3] = {0, 700, 1200};
    int k;
    drn.cents = (int16_t)(rt(style_i)->tonic * 100 - 1200);
    while (drn.cents > 4100)
        drn.cents = (int16_t)(drn.cents - 1200);
    for (k = 0; k < 3; k++) {
        float c = (float)(drn.cents + IV[k]);
        drn.inl[k] = ctof(c - 1.1f) / EN_SR;
        drn.inr[k] = ctof(c + 1.3f) / EN_SR;
        drn.lfi[k] = (0.031f + 0.017f * (float)k) * (float)BLK / EN_SR;
        DBG_NOTE(drn.cents + IV[k], 0.5f, R_DRONE, k);
    }
}

/* ------------------------------------------------------------ the desert --- */
#define NBELL 3
typedef struct {
    float y1[3], y2[3], c[3], r2[3], gm[3];
    int32_t ex_n, ex_i;
    float ex_w, lvl, rb, gl, gr;
    uint8_t on;
} bell_t;
static bell_t bell[NBELL];
static svf_t wind_s[4];
static float wind_g, wind_t, wind_lp[4], wind_hs, sand_e, gust_tl;
static float step_e, step_lp, step_pan, fire_lp, fire_rum, fire_fl;
static float pop_e, pop_rise, pop_pk, pop_lp, pop_pan, drip_ph, drip_inc, drip_a, drip_e;
static float amb_walk, amb_fire, amb_water, amb_on, amb_wind;
static svf_t pop_s, trick_s;
static svfc_t pop_c;
static int32_t bell_wait, bell_cl;
static int bell_lastk;

static void bell_ring(float vel, int which)
{
    bell_t *b = 0;
    int i, m, c;
    float lo = 1e9f;
    static const float R[3] = {1.0f, 2.32f, 4.25f}, A[3] = {1.0f, 0.35f, 0.12f}, T[3] = {1.6f, 0.9f, 0.45f};
    for (i = 0; i < NBELL; i++)
        if (!bell[i].on || bell[i].lvl < lo) {
            lo = bell[i].on ? bell[i].lvl : -1.0f;
            b = &bell[i];
        }
    c = rt(style_i)->tonic * 100 + (which ? 2400 + 700 : 2400);
    b->ex_n = (int32_t)(0.0025f * EN_SR);
    b->ex_i = 0;
    b->ex_w = 0.5f / (float)b->ex_n;
    for (m = 0; m < 3; m++) {
        float f = ctof((float)c) * R[m], r = fm_expf(-6.9078f / (T[m] * EN_SR)), w = FM_TWO_PI * f / EN_SR;
        b->c[m] = 2.0f * r * fm_cosf(w);
        b->r2[m] = r * r;
        b->gm[m] = vel * 0.022f * A[m] * fm_sinf(w) * FM_PI / (2.0f * (float)b->ex_n);
        b->y1[m] = b->y2[m] = 0.0f;
    }
    b->lvl = vel;
    b->rb = fm_expf(-6.9078f * (float)BLK / (1.6f * EN_SR));
    {
        float p = (which ? 0.45f : -0.35f) + 0.2f * (frand() - 0.5f);
        b->gl = 1.0f - p;
        b->gr = 1.0f + p;
    }
    b->on = 1;
    DBG_NOTE(c, vel, R_BELL, 0);
}

/* ------------------------------------------------------------- pending --- */
/* things to come, in samples. Every note is played LAT behind the grid, so a grace can come before the beat; each
 * player leans a few ms (the darbuka a hair early, the frame drum late) */
#define LAT 0.06f
enum { Q_OUD, Q_OUDG, Q_OUDOFF, Q_NEY, Q_NEYG, Q_NEYOFF, Q_DRUM, Q_BELL };
#define NPEND 48
static struct {
    int32_t wait;
    int16_t c;
    uint8_t type, used, flag;
    float v, s;
} pend[NPEND];
static void later(float sec, int type, int c, float v, int flag, float s)
{
    int i;
    for (i = 0; i < NPEND; i++)
        if (!pend[i].used) {
            pend[i].used = 1;
            pend[i].wait = (int32_t)(fm_maxf(sec, 0.0f) * EN_SR);
            pend[i].type = (uint8_t)type;
            pend[i].c = (int16_t)c;
            pend[i].v = v;
            pend[i].s = s;
            pend[i].flag = (uint8_t)flag;
            return;
        }
}

/* -------------------------------------------------------------- lines --- */
/* A line is what one player has to play: notes (a degree, a length in sixteenths, flags) one after another. In
 * metered time the conductor steps them on the rhythm's sixteenths; in free time (a taqsim) each note lasts its
 * length at the player's own slow pace, shaped like speech: a phrase starts unhurried, moves, and its last note is
 * held. */
#define LN 200
typedef struct {
    int8_t d[LN];
    uint8_t l[LN], f[LN];
    int n, pos;
    int32_t left;                                /* sixteenths (metered) or samples (free) left of the note */
    int t16;                                     /* sixteenths since the line's section began (where in the bar) */
    float sp16;                                  /* free time: a sixteenth's seconds */
    float lvl;                                   /* the part's level for this stretch */
    uint8_t inst, cut;                           /* cut: stop at the next phrase start */
    oud_t *v;                                    /* the oud's course sounding */
} line_t;
enum { L_OUD, L_NEY };
static line_t ln[2];

static void line_clear(line_t *L)
{
    L->n = L->pos = 0;
    L->left = 0;
    L->cut = 0;
    L->t16 = 0;
}
static int line_busy(const line_t *L) { return L->pos < L->n || L->left > 0; }
static void line_push(line_t *L, int d, int len, int fl)
{
    if (L->n >= LN)
        return;
    L->d[L->n] = (int8_t)d;
    L->l[L->n] = (uint8_t)(len > 255 ? 255 : len < 1 ? 1 : len);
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

/* written notes onto a line, shifted by sh degrees, ornamented afresh.
 *   how: 0 as written; 1 heterophony (the second player: quick notes on weak sixteenths melt into the note
 *   before); 2 only the long notes (a held line under the other's tune); free: a taqsim's freedom (longer
 *   ornaments, the ney bends into long notes) */
static int line_add(line_t *L, const char *s, int sh, int how, int free)
{
    nt_t o[64];
    int n = parse(s, o, 64, 0, 0), k, at = 0;
    float orn = pf(P_ORNAMENT);
    int oud = L->inst == L_OUD;
    if (n <= 0)
        return 0;
    for (k = 0; k < n; k++) {
        int d = o[k].d, len = o[k].l, fl = o[k].f;
        if (d == RST) {
            line_push(L, RST, len, 0);
            at += len;
            continue;
        }
        if (how == 1 && len <= 2 && (at & 3) && k > 0 && L->n > 0 && L->d[L->n - 1] != RST && !(fl & (F_END | F_NEW))) {
            L->l[L->n - 1] = (uint8_t)(L->l[L->n - 1] + len);
            at += len;
            continue;
        }
        if (how == 2 && len < 6 && !(fl & F_END)) {
            if (L->n > 0 && L->d[L->n - 1] != RST && !(fl & F_NEW))
                L->l[L->n - 1] = (uint8_t)(L->l[L->n - 1] + len);
            else
                line_push(L, RST, len, 0);
            at += len;
            continue;
        }
        if (at % 16 == 0 || (at % 4 == 0 && len >= 4))
            fl |= F_ACC;
        if (k > 0 && o[k - 1].d != RST && !(fl & F_NEW)) {
            int step = d - o[k - 1].d;
            if (oud && (step == 1 || step == -1) && len >= 3 && frand() < (free ? 0.35f : 0.18f) * orn)
                fl |= F_SLIDE;
            else if (!oud && len >= 8 && free && frand() < 0.5f * orn)
                fl |= F_SLIDE;               /* the ney bends into a long note */
            if (len >= 4 && step != -1 && !(fl & F_SLIDE) && frand() < (free ? 0.4f : 0.22f) * orn)
                fl |= F_TURN;
        }
        if (oud && len >= (free ? 8 : 6) && frand() < 0.25f + 0.6f * orn)
            fl |= F_TREM;
        line_push(L, d + sh, len, fl);
        at += len;
    }
    return at;
}

/* ---------------------------------------------------------- the conductor --- */
enum { SC_NONE, SC_WALK, SC_HEAT, SC_OASIS, SC_CAMP, SC_NIGHT, SC_DAWN, SC_STORM };
/* a plan: steps one after another. SEC a written section (who plays what), FIG the oud's walking figure, DRUMS the
 * drums alone, GAP silence, FREE a taqsim (or a song in free time) */
enum { PS_SEC, PS_FIG, PS_DRUMS, PS_GAP, PS_FREE };
enum { RO_REST, RO_MEL, RO_HET, RO_LONG, RO_FIG };
#define PF_FILL 1                                /* the drums fill into the next */
#define PF_LAST 2                                /* a tune's last section: a fill, a ritardando, a final stroke */
#define PF_BRK 4                                 /* a place the band can stop (a new scene) */
#define PF_TUNE 8                                /* a tune begins here */
typedef struct {
    uint8_t kind, oud, ney, fl;
    int16_t len;
    const char *s;
} pstep_t;
#define NPLAN 16
static pstep_t plan[NPLAN];
static int plan_n, plan_i;

static struct {
    int scene;
    int iqa, cyc;                                /* the rhythm, its cycle in sixteenths */
    float tempo, tempo_t;                        /* beats a minute: now, heading */
    float step_s, step_acc, rit;
    int s16;                                     /* where in the cycle */
    int bar;                                     /* cycles so far (the drummer's phrase) */
    int left;                                    /* sixteenths left of the plan step */
    int free;                                    /* a free step running */
    int band;                                    /* the drums: 0 none, 1 frame drum, 2 the band, 3 soft frame drum */
    int orn;                                     /* the drummer's ornamented variant for this phrase */
    int final_hit;
    int leaving, skip;
    int32_t leave_s;                             /* samples since leaving began */
    int32_t rest;                                /* free scenes: silence before the next taqsim */
    int answered;
    int tune, recent[3], tunes_here;
    float pace;
} cd;

static int tune_ok(const tune_t *t, int use) { return t->fam == mq()->fam && (t->use & use); }
static int pick_tune(int use)
{
    int i, n = 0, cand[NTUNES], k;
    for (k = 0; k < 2 && !n; k++)
        for (i = 0; i < NTUNES; i++)
            if (tune_ok(&TUNES[i], use) && (k || (i != cd.recent[0] && i != cd.recent[1])))
                cand[n++] = i;
    if (!n)
        for (i = 0; i < NTUNES; i++)
            if (TUNES[i].fam == mq()->fam)
                cand[n++] = i;
    i = cand[irand(n)];
    cd.recent[2] = cd.recent[1];
    cd.recent[1] = cd.recent[0];
    cd.recent[0] = i;
    return i;
}
static int iq_cyc(int iq) { return iq == IQ_AYYUB || iq == IQ_MALFUF ? 8 : iq == IQ_SAMAI ? 20 : 16; }
static void set_iqa(int iq)
{
    cd.iqa = iq;
    cd.cyc = iq_cyc(iq);
    en_iqa = (uint8_t)iq;
}

static void plan_add(int kind, int oud_r, int ney_r, int fl, int len, const char *s)
{
    pstep_t *p;
    if (plan_n >= NPLAN)
        return;
    p = &plan[plan_n++];
    p->kind = (uint8_t)kind, p->oud = (uint8_t)oud_r, p->ney = (uint8_t)ney_r, p->fl = (uint8_t)fl;
    p->len = (int16_t)len;
    p->s = s;
}
static int sec_len(const char *s)
{
    nt_t o[64];
    int n = parse(s, o, 64, 0, 0);
    return n > 0 ? len16(o, n) : 16;
}

static float base_tempo(int sc)
{
    float t = (float)rt(style_i)->tempo * (0.84f + 0.32f * pf(P_PACE));
    switch (sc) {
    case SC_HEAT: return t * 0.78f;
    case SC_OASIS: return t * 1.06f;
    case SC_CAMP: return t * 0.9f;
    case SC_STORM: return t * 0.55f;
    default: return t;
    }
}

/* the walk: long stretches of the oud's figure over the frame drum; now and then a song (a tune's refrain or
 * verse), sometimes on the ney as an event; now and then the oud rests and only the drum and the camels walk */
static void plan_walk(void)
{
    int t = pick_tune(U_WALK), f = 8 * (8 + irand(8)), song = 0;
    const tune_t *tu = &TUNES[t];
    plan_n = plan_i = 0;
    set_iqa(rt(style_i)->iq_walk);
    plan_add(PS_FIG, RO_FIG, RO_REST, PF_BRK, f, 0);
    if (frand() < 0.3f) {                        /* the ney comes in over the figure: an event */
        plan_add(PS_SEC, RO_FIG, RO_MEL, PF_BRK | PF_FILL | PF_TUNE, sec_len(tu->sec[0]), tu->sec[0]);
        song = 1;
    } else
        plan_add(PS_SEC, RO_MEL, RO_REST, PF_BRK | PF_FILL | PF_TUNE, sec_len(tu->sec[0]), tu->sec[0]);
    plan_add(PS_FIG, RO_FIG, RO_REST, PF_BRK, 8 * (6 + irand(6)), 0);
    if (frand() < 0.55f) {                       /* the song's verse, and its refrain again */
        plan_add(PS_SEC, RO_MEL, song && frand() < 0.5f ? RO_HET : RO_REST, PF_FILL, sec_len(tu->sec[1]), tu->sec[1]);
        plan_add(PS_SEC, RO_MEL, RO_REST, PF_BRK | PF_FILL, sec_len(tu->sec[0]), tu->sec[0]);
    }
    if (frand() < 0.35f)                         /* the oud rests: the drum and the camels */
        plan_add(PS_DRUMS, RO_REST, RO_REST, PF_BRK, 8 * (4 + irand(5)), 0);
}

/* the heat: slower, the frame drum barely there, the oud's slow song with space between its phrases */
static void plan_heat(void)
{
    int t = pick_tune(U_HEAT);
    const tune_t *tu = &TUNES[t];
    plan_n = plan_i = 0;
    set_iqa(IQ_WAHDA);
    plan_add(PS_DRUMS, RO_REST, RO_REST, PF_BRK, 32, 0);
    plan_add(PS_SEC, RO_MEL, RO_REST, PF_BRK | PF_TUNE, sec_len(tu->sec[0]), tu->sec[0]);
    plan_add(PS_DRUMS, RO_REST, RO_REST, PF_BRK, 32, 0);
    plan_add(PS_SEC, RO_MEL, frand() < 0.25f ? RO_LONG : RO_REST, PF_BRK, sec_len(tu->sec[1]), tu->sec[1]);
    plan_add(PS_DRUMS, RO_REST, RO_REST, PF_BRK, 16, 0);
    plan_add(PS_SEC, RO_MEL, RO_REST, PF_BRK, sec_len(tu->sec[0]), tu->sec[0]);
    plan_add(PS_DRUMS, RO_REST, RO_REST, PF_BRK, 48, 0);
}

/* a tune with the band: R R K1 R K2 R. The oud leads; the ney comes in the second time, rests in a verse, leads
 * the other; the drums fill into the verses and end it with a ritardando and a last stroke. An oasis opens with a
 * short ney taqsim now and then; camp with the oud's */
static void plan_tune(int camp)
{
    int t = pick_tune(camp ? U_CAMP : U_OASIS), nk1, nk2, iq;
    const tune_t *tu = &TUNES[t];
    const char *R = tu->sec[0], *K1 = tu->sec[1], *K2 = tu->sec[2];
    int lr = sec_len(R), l1 = sec_len(K1), l2 = sec_len(K2);
    plan_n = plan_i = 0;
    if (tu->meter == 16)
        iq = camp ? (iq_cyc(rt(style_i)->iq_camp) == 16 ? rt(style_i)->iq_camp : IQ_WAHDA) : rt(style_i)->iq_oasis;
    else
        iq = tu->iq;
    if (tu->iq == IQ_WAHDA && !camp)
        iq = IQ_WAHDA;
    set_iqa(iq);
    if ((camp || cd.tunes_here > 0) && frand() < (camp ? 0.65f : 0.5f))
        plan_add(PS_FREE, camp ? 1 : 0, camp ? 0 : 1, PF_BRK, camp ? 4 + irand(2) : 3 + irand(2), 0);
    plan_add(PS_DRUMS, RO_REST, RO_REST, PF_TUNE, cd.cyc * (tu->meter == 8 ? 4 : camp ? 1 : 2), 0);
    nk1 = frand() < 0.5f;                        /* which verse the ney leads */
    nk2 = !nk1;
    plan_add(PS_SEC, RO_MEL, RO_REST, 0, lr, R);
    plan_add(PS_SEC, RO_MEL, RO_HET, PF_FILL, lr, R);
    plan_add(PS_SEC, nk1 ? (tu->meter == 20 ? RO_LONG : RO_FIG) : RO_MEL, nk1 ? RO_MEL : RO_REST, PF_FILL, l1, K1);
    plan_add(PS_SEC, RO_MEL, RO_HET, PF_FILL, lr, R);
    plan_add(PS_SEC, RO_MEL, nk2 ? RO_MEL : RO_LONG, PF_FILL, l2, K2);
    plan_add(PS_SEC, RO_MEL, RO_HET, PF_LAST | PF_BRK, lr, R);
    plan_add(PS_GAP, RO_REST, RO_REST, PF_BRK, cd.cyc * 2, 0);
    cd.tune = t;
    cd.tunes_here++;
}

static void tune_begins(void)
{
    W.tunes++;
    DBG_EVENT(EV_TUNE, "a tune");
}

/* the oud's figure for len sixteenths */
static void figure(line_t *L, int len)
{
    int fam = mq()->fam, a = irand(NFIG[fam]), b = (a + 1 + irand(NFIG[fam] - 1)) % NFIG[fam], k = 0;
    while (len >= 16) {
        int i = (k / 2) & 1 ? b : a;             /* each figure twice, then the other */
        line_add(L, FIGS[fam][i], 0, 0, 0);
        len -= 16;
        k++;
    }
    if (len > 0)
        line_add(L, "0q -1e 0e", 0, 0, 0);
    if (len > 0)
        len -= 8;
    if (len > 0)
        line_rest(L, len);
}

/* a taqsim: the sayr up through the maqam and home (n gestures, 3..7), in free time */
static void taqsim(line_t *L, int n)
{
    static const uint8_t S3[3] = {G_OPEN, G_GHAM, G_QAFLA}, S4[4] = {G_OPEN, G_LOW, G_GHAM, G_QAFLA},
                         S5[5] = {G_OPEN, G_GHAM, G_UP, G_DESC, G_QAFLA},
                         S6[6] = {G_OPEN, G_LOW, G_GHAM, G_UP, G_DESC, G_QAFLA},
                         S7[7] = {G_OPEN, G_LOW, G_GHAM, G_UP, G_PEAK, G_DESC, G_QAFLA};
    const uint8_t *S = n <= 3 ? S3 : n == 4 ? S4 : n == 5 ? S5 : n == 6 ? S6 : S7;
    int i, fam = mq()->fam, sh = L->inst == L_NEY ? 7 : 0;
    if (n < 3)
        n = 3;
    if (n > 7)
        n = 7;
    for (i = 0; i < n; i++) {
        int g = S[i], c = 0, k;
        while (c < GMAX && GEST[fam][g][c])
            c++;
        k = irand(c);
        line_add(L, GEST[fam][g][k], sh, 0, 1);
        if (i < n - 1)
            line_rest(L, g == G_GHAM ? 6 + irand(5) : 3 + irand(4));   /* a breath (longer after the ghammaz) */
    }
    tune_begins();
}

/* a song in free time: a slow tune's refrain, sung out of time */
static void free_song(line_t *L)
{
    int t = pick_tune(U_FREE), sh = L->inst == L_NEY ? 7 : 0;
    line_add(L, TUNES[t].sec[0], sh, 0, 1);
    tune_begins();
}

static int metered(int sc) { return sc == SC_WALK || sc == SC_HEAT || sc == SC_OASIS || sc == SC_CAMP || sc == SC_STORM; }

static void plan_make(void)
{
    switch (cd.scene) {
    case SC_WALK: plan_walk(); break;
    case SC_HEAT: plan_heat(); break;
    case SC_OASIS: plan_tune(0); break;
    case SC_CAMP: plan_tune(1); break;
    case SC_STORM:
        plan_n = plan_i = 0;
        set_iqa(IQ_HEART);
        plan_add(PS_DRUMS, RO_REST, RO_REST, PF_BRK, 16 * 8, 0);
        break;
    default: plan_n = plan_i = 0; break;
    }
}

/* a step of the plan begins: the lines filled for its length */
static void step_begin(void)
{
    pstep_t *p;
    line_t *o = &ln[L_OUD], *n = &ln[L_NEY];
    int len;
    if (plan_i >= plan_n)
        plan_make();
    if (plan_n == 0)
        return;
    p = &plan[plan_i];
    line_clear(o);
    line_clear(n);

    len = p->len;
    if (p->fl & PF_TUNE)
        tune_begins();
    switch (p->kind) {
    case PS_FREE:
        cd.free = 1;
        cd.band = 0;
        if (p->oud)
            taqsim(o, p->len);
        else
            taqsim(n, p->len);
        en_section = SEC_TAQSIM;
        return;
    case PS_SEC:
        if (p->oud == RO_FIG)
            figure(o, len);
        else if (p->oud != RO_REST)
            line_add(o, p->s, 0, p->oud == RO_MEL ? 0 : p->oud == RO_HET ? 1 : 2, 0);
        if (p->ney != RO_REST)
            line_add(n, p->s, 7, p->ney == RO_MEL ? 0 : p->ney == RO_HET ? 1 : 2, 0);
        en_section = p->oud == RO_MEL ? SEC_A : SEC_B;
        break;
    case PS_FIG:
        figure(o, len);
        en_section = SEC_WALK;
        break;
    default:
        en_section = SEC_REST;
        break;
    }
    if (o->n == 0 && p->kind != PS_FIG && p->oud == RO_REST && o->v) {   /* the oud rests: its last note let go */
        later(LAT + 0.2f, Q_OUDOFF, 0, 0.0f, 0, 0.0f);
    }
    cd.left = len;
    cd.free = 0;
    cd.band = p->kind == PS_GAP ? 0 : cd.scene == SC_OASIS ? 2 : cd.scene == SC_HEAT || cd.scene == SC_STORM ? 3 : 1;
    cd.rit = 1.0f;
}

/* --------------------------------------------------------- the line player --- */
/* a note: the degree's pitch (its lower seventh on the way down), a level from the bar and the phrase */
static void line_note(line_t *L, int k, float sec16, int metered_)
{
    int d = L->d[k], fl = L->f[k], c, desc = fl & F_DESC ? 1 : 0;
    float vel, sec = sec16 * (float)L->l[k], lat = metered_ ? LAT : 0.0f;
    if (d == RST) {
        if (L->inst == L_NEY)
            later(lat, Q_NEYOFF, 0, 0.12f, 0, 0.0f);
        else
            later(lat + 0.03f, Q_OUDOFF, 0, 0.0f, 0, 0.0f);
        return;
    }
    c = deg_c(d, desc);
    vel = 0.66f + (fl & F_ACC ? 0.1f : 0.0f) + 0.012f * (float)(d - 3) - (fl & F_END && !(fl & F_NEW) ? 0.04f : 0.0f);
    if (metered_ && L->t16 % 16 == 0)
        vel += 0.06f;
    vel = fm_clampf(vel * (0.95f + 0.1f * frand()) * L->lvl, 0.08f, 1.0f);
    if (L->inst == L_OUD) {
        float lean = metered_ ? 0.004f : 0.0f;
        if (fl & F_TURN) {                       /* a grace from above, just before */
            later(lat + lean - 0.05f, Q_OUDG, deg_c(d + 1, 0), vel * 0.7f, 0, 0.0f);
            lean += 0.012f;
        }
        later(lat + lean, Q_OUD, c, vel, fl, (fl & F_TREM) ? sec : 0.0f);
    } else {
        int tongued = (fl & F_NEW) || (k > 0 && L->d[k - 1] == d);
        if (fl & F_TURN) {
            later(lat - 0.07f, Q_NEYG, deg_c(d + 1, 0), vel, tongued, 0.0f);
            tongued = 0;
        }
        later(lat, Q_NEY, c, vel, tongued | ((fl & F_SLIDE) ? 2 : 0), 0.0f);
        if ((fl & F_END) && metered_)            /* a breath at the phrase's end */
            later(lat + fm_maxf(sec - sec16 * 1.2f, 0.1f), Q_NEYOFF, 0, 0.15f, 0, 0.0f);
    }
}

/* metered: one sixteenth on */
static void line_tick(line_t *L)
{
    if (L->left > 0) {
        L->left--;
        L->t16++;
    }
    if (L->left > 0)
        return;
    if (L->pos >= L->n) {
        if (L->n) {
            if (L->inst == L_NEY)
                later(LAT, Q_NEYOFF, 0, 0.25f, 0, 0.0f);
            L->n = L->pos = 0;
        }
        return;
    }
    line_note(L, L->pos, cd.step_s / EN_SR, 1);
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
                ney_off(0.5f);
            line_clear(L);
        }
        return;
    }
    if (L->cut && (L->f[L->pos] & F_NEW)) {
        if (L->inst == L_NEY)
            ney_off(0.4f);
        line_clear(L);
        return;
    }
    {
        int i = L->pos, fl = L->f[i];
        float s = (float)L->l[i] * L->sp16 * (0.92f + 0.16f * frand());
        if (L->d[i] == RST)
            s *= 1.4f;
        else if (fl & F_END)
            s *= 2.4f;                           /* the phrase's last note: held */
        else if (fl & F_NEW)
            s *= 1.25f;                          /* its first: unhurried */
        else if (L->l[i] >= 8)
            s *= 1.3f;
        else if (L->l[i] <= 1)
            s *= 1.2f;
        line_note(L, i, s / (float)L->l[i], 0);
        L->left = (int32_t)(s * EN_SR);
        L->pos++;
    }
}

/* -------------------------------------------------------------- rhythms --- */
/* each iqa' over its cycle of sixteenths: D doum, T tek, k ka (a ghost), d a soft doum, . nothing; a plain form
 * and the drummer's ornamented one. Fills take the last half cycle into a new section */
static const char *const IQA[IQ_N] = {
    "", "D..TD.T.", "D.....k.T.......", "D.T...T.D...T...", "D.D...T.D...T...", "D.T...D.D...T...", "D..T..T.",
    "D.......d.......", "D.....T...D.D.T.....",
};
static const char *const IQA_ORN[IQ_N] = {
    "", "D.kTD.Tk", "D...k.k.T...k.k.", "D.Tk.kT.D.kkT.k.", "D.D.k.TkD.k.T.k.", "D.Tk.kD.D.k.T.k.", "D.kT.kT.",
    "D.......d.......", "D.k.k.T.k.D.D.T.k.k.",
};
static const char *const FILL8[2] = {"TkTk", "T.Tk"};
static const char *const FILL16[3] = {"TkTkT.k.", "k.TkT.Tk", "TkTkTkTk"};
static const char *const FILL20[2] = {"TkTkT.k.Tk", "D.TkT.TkTk"};

static void stroke(char c, float vel, int s)
{
    int band = cd.band;
    float g = drum_line_gain * vel;
    if (band == 0 || g < 0.003f)
        return;
    if (band == 3)
        g *= 0.55f;
    switch (c) {
    case 'D':
        if (band == 2) {
            later(LAT - 0.002f, Q_DRUM, H_BDUM, g, 0, 0.0f);
            later(LAT + 0.006f, Q_DRUM, H_FDUM, g * 0.4f, 0, 0.0f);
        } else
            later(LAT + 0.005f, Q_DRUM, cd.scene == SC_STORM ? H_HEART : H_FDUM, g, 0, 0.0f);
        break;
    case 'd': later(LAT + 0.005f, Q_DRUM, H_HEART, g * 0.6f, 0, 0.0f); break;
    case 'T': later(LAT + (band == 2 ? -0.002f : 0.005f), Q_DRUM, band == 2 ? H_BTEK : H_FTEK, g * 0.8f, 0, 0.0f); break;
    case 'k': later(LAT + (band == 2 ? -0.001f : 0.006f), Q_DRUM, band == 2 ? H_BKA : H_FKA, g * 0.75f, 0, 0.0f); break;
    default: break;
    }
    if (band == 2) {                             /* the riq: on the strokes, shaken between */
        if (c == 'D' || c == 'T')
            later(LAT + 0.002f, Q_DRUM, H_RIQ, g * 0.75f, 0, 0.0f);
        else if (!(s & 1))
            later(LAT + 0.003f, Q_DRUM, H_RIQS, g * (0.6f + 0.3f * frand()), 0, 0.0f);
    }
    if (c == 'D' || c == 'T')
        en_drum = 1.0f;
}

static void drums_step(int s)
{
    char c;
    const pstep_t *p = plan_i < plan_n ? &plan[plan_i] : 0;
    float acc, vel;
    int half = cd.cyc / 2, fill = p && (p->fl & (PF_FILL | PF_LAST)) && cd.left <= half && p->kind == PS_SEC;
    if (cd.iqa == IQ_NONE || cd.band == 0)
        return;
    if (fill) {
        int i = half - cd.left;
        const char *F = cd.cyc == 8 ? FILL8[cd.bar & 1] : cd.cyc == 20 ? FILL20[cd.bar & 1] : FILL16[cd.bar % 3];
        c = i >= 0 && i < half ? F[i] : '.';
    } else
        c = (cd.orn ? IQA_ORN : IQA)[cd.iqa][s];
    acc = s == 0 ? 1.0f : (s % 4 == 0 ? 0.88f : 0.8f);
    switch (c) {
    case 'D': vel = 0.92f; break;
    case 'T': vel = 0.8f; break;
    case 'k': vel = 0.34f; break;
    case 'd': vel = 0.6f; break;
    default: return;
    }
    if (fill)
        vel *= 0.85f + 0.35f * (float)(half - cd.left) / (float)half;   /* a crescendo into the next */
    vel *= acc * (0.94f + 0.12f * frand());
    vel *= 0.86f + 0.14f * cd.pace;              /* the drummer walks with the camels */
    stroke(c, vel, s);
}

/* ------------------------------------------------------------- the world --- */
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
    w->clock = 6 * 60 + 8;                       /* first light: the oud warms up, then the caravan sets off */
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
/* what each stage asks: the parts' levels, the drone (how much of its coming and going), the desert's parts, how
 * the camels walk */
typedef struct {
    float oud, ney, drum, drone, wind, walk, fire, water, pace;
} look_t;
static const look_t LOOK[ST_NSTAGE] = {
    /*            oud   ney  drum drone wind  walk  fire water pace */
    /* night */ {0.75f, 1.0f, 0.0f, 0.8f, 0.55f, 0.0f, 0.55f, 0.0f, 0.0f},
    /* dawn  */ {1.0f, 0.9f, 0.0f, 0.55f, 0.6f, 0.0f, 0.25f, 0.0f, 0.0f},
    /* walk  */ {1.0f, 0.9f, 0.85f, 0.0f, 0.75f, 1.0f, 0.0f, 0.0f, 1.0f},
    /* heat  */ {1.0f, 0.85f, 0.7f, 0.25f, 0.55f, 0.6f, 0.0f, 0.0f, 0.65f},
    /* oasis */ {0.95f, 0.9f, 0.85f, 0.0f, 0.35f, 0.0f, 0.0f, 1.0f, 0.0f},
    /* camp  */ {1.0f, 0.95f, 0.75f, 0.4f, 0.4f, 0.0f, 1.0f, 0.0f, 0.0f},
    /* storm */ {0.0f, 0.0f, 0.6f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f},
};
static look_t lk;                                /* the levels now (slid toward the stage's) */
static float drone_want;                         /* the drone's coming and going: 0..1 now heading */
static int32_t drone_left;

static int scene_of(int st)
{
    static const uint8_t S[ST_NSTAGE] = {SC_NIGHT, SC_DAWN, SC_WALK, SC_HEAT, SC_OASIS, SC_CAMP, SC_STORM};
    return S[st];
}

static void stop_all(float ney_s)
{
    line_clear(&ln[L_OUD]);
    line_clear(&ln[L_NEY]);
    ney_off(ney_s);
    oud_damp(ln[L_OUD].v);
    ln[L_OUD].v = 0;
}

/* the musicians catch up with the world */
static void scene_start(int sc)
{
    int i;
    cd.scene = sc;
    cd.leaving = 0;
    cd.skip = 0;
    cd.free = 0;
    for (i = 0; i < 2; i++)
        line_clear(&ln[i]);
    cd.answered = 1;
    cd.tunes_here = 0;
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
    ln[L_OUD].lvl = ln[L_NEY].lvl = 1.0f;
    if (metered(sc)) {
        cd.tempo_t = base_tempo(sc) * (0.97f + 0.06f * frand());
        if (cd.iqa == IQ_NONE)                   /* from free time: start at the new tempo */
            cd.tempo = cd.tempo_t;
        cd.s16 = 0;
        cd.step_acc = 0.0f;
        cd.bar = 0;
        plan_n = plan_i = 0;
        plan_make();
        step_begin();
    } else {
        set_iqa(IQ_NONE);
        cd.band = 0;
        ln[L_NEY].sp16 = 0.17f + 0.05f * (1.0f - pf(P_PACE));
        ln[L_OUD].sp16 = 0.12f + 0.04f * (1.0f - pf(P_PACE));
        cd.rest = (int32_t)((sc == SC_DAWN ? 1.0f : 3.0f) * EN_SR);
        en_section = SEC_TAQSIM;
    }
    DBG_EVENT(EV_NONE, sc == SC_WALK ? "scene: walking" : sc == SC_HEAT ? "scene: the heat" : sc == SC_OASIS ?
              "scene: the oasis band" : sc == SC_CAMP ? "scene: camp" : sc == SC_NIGHT ? "scene: the ney alone" :
              sc == SC_DAWN ? "scene: the oud alone" : "scene: the storm");
}

/* a cycle of the rhythm begins */
static void cycle_start(void)
{
    cd.bar++;
    if ((cd.bar & 3) == 0)                       /* the drummer's choice, a phrase at a time */
        cd.orn = frand() < (cd.scene == SC_OASIS ? 0.65f : cd.scene == SC_CAMP ? 0.45f : cd.scene == SC_WALK ? 0.3f : 0.1f);
    cd.tempo += (cd.tempo_t - cd.tempo) * 0.25f;
    cd.tempo_t = base_tempo(cd.scene) * (cd.scene == SC_WALK ? 0.92f + 0.08f * fm_clampf(cd.pace, 0.0f, 1.0f) : 1.0f);
    en_tempo = (int16_t)(cd.tempo + 0.5f);
}

static void step_end(void)
{
    const pstep_t *p = &plan[plan_i];
    int want = scene_of(en_stage);
    if (p->fl & PF_LAST)
        cd.final_hit = 1;
    plan_i++;
    if (cd.skip) {                               /* EDIT: the next tune now */
        cd.skip = 0;
        plan_n = plan_i = 0;
    }
    if (want != cd.scene && ((p->fl & PF_BRK) || cd.leave_s > (int32_t)(75.0f * EN_SR))) {
        scene_start(want);
        return;
    }
    step_begin();
}

static void conductor(int32_t k)
{
    int st = en_stage, want = scene_of(st), i;
    line_t *o = &ln[L_OUD], *n = &ln[L_NEY];
    cd.pace += (LOOK[st].pace * (0.8f + 0.4f * pf(P_PACE)) - cd.pace) * fm_minf((float)k / (EN_SR * 6.0f), 1.0f);
    en_pace = cd.pace;
    if (want != cd.scene) {
        if (want == SC_STORM || cd.scene == SC_NONE || cd.scene == SC_STORM) {   /* at once */
            if (want == SC_STORM)
                stop_all(1.0f);
            scene_start(want);
        } else if (!metered(cd.scene)) {         /* free time: at the next phrase */
            o->cut = n->cut = 1;
            if (!line_busy(o) && !line_busy(n))
                scene_start(want);
        } else {
            if (!cd.leaving)
                cd.leave_s = 0;
            cd.leaving = 1;
            cd.leave_s += k;
            if (cd.free) {
                o->cut = n->cut = 1;
                if (!line_busy(o) && !line_busy(n))
                    scene_start(want);
            }
        }
    }
    if (metered(cd.scene) && cd.free) {          /* a taqsim inside a metered scene */
        for (i = 0; i < 2; i++)
            line_free(&ln[i], k);
        if (!line_busy(o) && !line_busy(n) && cd.free) {
            cd.free = 0;
            plan_i++;
            cd.s16 = 0;
            cd.step_acc = 0.0f;
            if (want != cd.scene)
                scene_start(want);
            else
                step_begin();
        }
    } else if (metered(cd.scene)) {
        cd.step_s = EN_SR * 60.0f / (fm_maxf(cd.tempo, 30.0f) * 4.0f) * cd.rit;
        cd.step_acc += (float)k;
        while (cd.step_acc >= cd.step_s && metered(cd.scene) && !cd.free) {
            const pstep_t *p = plan_i < plan_n ? &plan[plan_i] : 0;
            cd.step_acc -= cd.step_s;
            if (cd.s16 == 0) {
                cycle_start();
                if (cd.leaving && p && p->kind != PS_SEC && want != cd.scene) {   /* no tune to finish: go */
                    cd.step_acc += cd.step_s;
                    scene_start(want);
                    continue;
                }
                if (cd.final_hit) {              /* the tune's last stroke, on the downbeat */
                    cd.final_hit = 0;
                    if (cd.band || cd.scene == SC_OASIS || cd.scene == SC_CAMP) {
                        int b = cd.band;
                        cd.band = cd.scene == SC_OASIS ? 2 : 1;
                        stroke('D', 1.0f, 0);
                        cd.band = b;
                    }
                }
            }
            if (p && (p->fl & PF_LAST) && cd.left <= cd.cyc)   /* the last bar slows */
                cd.rit = fm_minf(cd.rit * 1.012f, 1.25f);
            en_beat16 = (uint8_t)cd.s16;
            drums_step(cd.s16);
            for (i = 0; i < 2; i++)
                line_tick(&ln[i]);
            cd.s16++;
            if (cd.s16 >= cd.cyc)
                cd.s16 = 0;
            if (--cd.left <= 0 && plan_n)
                step_end();
        }
        en_walk = wrap1(en_walk + (float)k / cd.step_s / 16.0f * cd.pace);   /* a stride a bar */
    } else if (cd.scene == SC_NIGHT || cd.scene == SC_DAWN) {
        line_t *L = cd.scene == SC_NIGHT ? n : o;
        if (!line_busy(o) && !line_busy(n) && want == cd.scene) {
            if (!cd.answered) {                  /* now and then the oud answers the ney, softly, homeward */
                cd.answered = 1;
                if (cd.scene == SC_NIGHT && frand() < 0.35f) {
                    int c = 0, g;
                    while (c < GMAX && GEST[mq()->fam][G_QAFLA][c])
                        c++;
                    g = irand(c);
                    line_rest(o, 8);
                    o->lvl = 0.8f;
                    line_add(o, GEST[mq()->fam][G_QAFLA][g], 0, 0, 1);
                    return;
                }
            }
            if (cd.rest > 0)
                cd.rest -= k;
            else {                               /* the next taqsim, or a song out of time */
                L->lvl = 1.0f;
                o->lvl = 1.0f;
                if (frand() < 0.3f)
                    free_song(L);
                else
                    taqsim(L, cd.scene == SC_NIGHT ? 5 + irand(3) : 3 + irand(3));
                cd.answered = 0;
                cd.rest = (int32_t)((cd.scene == SC_NIGHT ? 9.0f + 16.0f * frand() : 3.0f + 4.0f * frand()) * EN_SR);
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
            key_v[note]->key = 0;
            oud_damp(key_v[note]);
            key_v[note] = 0;
        }
        return;
    }
    if (par[P_TOUCH] == 0)
        return;
    for (d = -21; d <= 28; d++) {                /* the nearest note of the maqam */
        int x = en_deg_cents(style_i, mode_i, d) - note * 100;
        x = x < 0 ? -x : x;
        if (x < bd) {
            bd = x;
            best = d;
        }
    }
    c = en_deg_cents(style_i, mode_i, best);
    while (c < 4000)
        c += 1200;
    while (c > 7400)
        c -= 1200;
    key_v[note] = pluck(c, (0.35f + 0.6f * pf(P_TOUCH)) * (0.55f + 0.45f * (float)vel / 127.0f), 1, R_KEY);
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
    ney.amp = ney.at = ney.br = 0.0f;
    for (i = 0; i < NPEND; i++)
        pend[i].used = 0;
    for (i = 0; i < 128; i++)
        key_v[i] = 0;
    for (i = 0; i < 2; i++) {
        line_clear(&ln[i]);
        ln[i].v = 0;
    }
    plan_n = plan_i = 0;
    cd.free = 0;
    cd.final_hit = 0;
}

static void world_take(void)                     /* after a new world: its derived state */
{
    en_stage = (uint8_t)en_stage_of(&W);
    mode_i = W.mode & 1;
    cd.scene = SC_NONE;
    set_iqa(IQ_NONE);
    cd.pace = LOOK[en_stage].pace;
    cd.tempo = cd.tempo_t = base_tempo(SC_WALK);
    cd.recent[0] = cd.recent[1] = cd.recent[2] = -1;
    lk = LOOK[en_stage];
    drone_want = 1.0f;
    drone_left = (int32_t)(50.0f * EN_SR);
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
        cd.band = 0;
        cd.scene = SC_NONE;
        plan_n = plan_i = 0;
    }
}

static void ff(int minutes)
{
    int m, s;
    for (m = 0; m < minutes; m++)
        for (s = 0; s < 60; s++)
            world_second();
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
            if (metered(cd.scene) && !cd.free) {
                cd.skip = 1;
                cd.left = (cd.left - 1) % cd.cyc + 1;   /* to the end of this cycle */
                ln[L_OUD].n = ln[L_OUD].pos = 0;
                ln[L_NEY].n = ln[L_NEY].pos = 0;
                later(LAT, Q_NEYOFF, 0, 0.3f, 0, 0.0f);
            } else {
                ln[L_OUD].cut = ln[L_NEY].cut = 1;
                cd.rest = 0;
            }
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

static float hp_l, hp_r, lev, vu_acc_l, vu_acc_r;
static bq_t body_air, body_top, body_nas, knock_bp;
static uint32_t vu_n;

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
    ln[L_OUD].lvl = ln[L_NEY].lvl = 1.0f;
    rv_t60 = -1.0f;
    quiet();
    style_i = 0;
    en_style_i = 0;
    en_playing = 0;
    en_notes_played = 0;
    sec_left = (int32_t)EN_SR;
    sec_n = 0;
    svf_set(&nb_c[NB_THUMP], 180.0f, 0.7f);
    svf_set(&nb_c[NB_BUZZ], 2600.0f, 1.4f);
    svf_set(&nb_c[NB_RIM], 3600.0f, 1.6f);
    svf_set(&nb_c[NB_JING], 6800.0f, 1.6f);
    svf_set(&nb_c[NB_N], 9800.0f, 2.0f);
    svf_set(&nb_c[NB_SLAP], 1700.0f, 1.2f);
    bq_bp(&body_air, 112.0f, 2.4f);
    bq_bp(&body_top, 265.0f, 2.0f);
    bq_bp(&knock_bp, 180.0f, 1.2f);
    en_world_fresh(0, &W);
    world_take();
}

static void render_oud(uint32_t n)
{
    int i, voices = 0;
    uint32_t j;
    float tone = pf(P_TONE), lvl = 0.0f, g = g_oud * oud_line_gain * 0.5f, sp = 0.14f + 0.2f * pf(P_SPACE);
    float kd = tau(0.012f), nas = 0.15f + 0.25f * tone;
    float outl[BLK], outr[BLK];
    for (j = 0; j < n; j++)
        oudb[j] = outl[j] = outr[j] = 0.0f;
    for (i = 0; i < NOUD; i++) {
        oud_t *v = &oud[i];
        float *b0 = v->b[0], *b1 = v->b[1], d0, d1, gg, sum = 0.0f, la = v->a, l0 = v->lp[0], l1 = v->lp[1];
        float gv = v->key ? 0.5f : g, gl, gr, snap = v->snap, sh = v->sh;
        int w = v->w, k;
        if (!v->on)
            continue;
        voices++;
        if (v->trem_n > 0 && !v->damp) {         /* the tremolo: the next stroke of the risha */
            v->trem_cnt -= (int32_t)n;
            if (v->trem_cnt <= 0) {
                float a = v->vel * (v->trem_up ? 0.42f : 0.55f);
                v->trem_cnt += v->trem_per;
                v->trem_n--;
                v->trem_up ^= 1;
                for (k = 0; k < 2; k++)
                    oud_excite(v, k, a, v->bright * (v->trem_up ? 0.8f : 0.95f), 0.55f);
                snap = fm_maxf(snap, 0.01f * v->vel);
            }
        }
        for (k = 0; k < 2; k++)                  /* a slide: the string's length glides */
            v->d[k] += (v->dt[k] - v->d[k]) * v->gk;
        d0 = v->d[0], d1 = v->d[1];
        gg = v->damp ? v->gd : v->g;
        gl = v->gl * gv, gr = v->gr * gv;
        {
            int32_t i0 = (int32_t)d0, i1 = (int32_t)d1;
            float f0 = d0 - (float)i0, f1 = d1 - (float)i1, sd = tau(0.0015f), xp = v->xp, br = 1.1f + 1.2f * tone;
            for (j = 0; j < n; j++) {
                int a0 = (w - i0) & KSM, a1 = (w - i1) & KSM;
                float r0 = b0[a0] + (b0[(a0 - 1) & KSM] - b0[a0]) * f0;
                float r1 = b1[a1] + (b1[(a1 - 1) & KSM] - b1[a1]) * f1, x;
                l0 += (r0 - l0) * la;
                l1 += (r1 - l1) * la;
                b0[w] = l0 * gg;
                b1[w] = l1 * gg;
                w = (w + 1) & KSM;
                x = r0 + r1;
                x += br * (x - xp);              /* heard at the bridge: the slope too */
                xp = r0 + r1;
                if (snap > 1e-5f) {              /* the quill's tick */
                    sh += (noise(&nrng) - sh) * 0.35f;
                    x += sh * snap;
                    snap *= sd;
                }
                sum += x * x;
                outl[j] += x * gl;
                outr[j] += x * gr;
            }
            v->xp = xp;
        }
        v->w = w;
        v->lp[0] = l0, v->lp[1] = l1;
        v->snap = snap < 1e-5f ? 0.0f : snap, v->sh = sh;
        sum = fm_sqrtf(sum / (float)n);
        if (sum > lvl)
            lvl = sum;
        if ((sum < 3e-5f && (v->damp || v->age + NOUD * 3 < oud_age)) || sum < 5e-6f) {
            v->on = 0;
            continue;
        }
    }
    /* the bowl: its air and its belly ring with the strings, a knock of wood with each stroke, a little nose */
    {
        float kn = oud_knock * g * 2.0f;
        for (j = 0; j < n; j++) {
            float m = (outl[j] + outr[j]) * 0.5f, z, add;
            knock_lp += (noise(&nrng2) - knock_lp) * 0.08f;
            z = knock_lp * kn;
            kn *= kd;
            add = bq(&body_air, m + z) * 0.35f + bq(&body_top, m + z * 0.6f) * 0.3f + bq(&body_nas, m) * nas;
            outl[j] += add;
            outr[j] += add;
            bufl[j] += outl[j];
            bufr[j] += outr[j];
            rvin[j] += (outl[j] + outr[j]) * sp;
        }
        oud_knock = g > 1e-6f ? kn / (g * 2.0f) : 0.0f;
    }
    en_oud = fm_minf(lvl * 5.0f, 1.0f) * fm_minf(g * 2.0f, 1.0f);
    en_voices = (uint8_t)voices;
}

static void render_ney(uint32_t n)
{
    uint32_t j;
    float g = g_ney, a0, a1, da, f0, f1, vib, vamp, inc0, inc1, dinc, ph, br0, br1, dbr, h2, h3, cdl, cdl1, dcd;
    float tone = pf(P_TONE), room = (0.45f + 0.55f * pf(P_SPACE)) * (cd.scene == SC_NIGHT ? 1.4f : 1.0f);
    int cw;
    if (!ney.on)
        return;
    a0 = ney.amp;
    if (ney.at > ney.amp)
        ney.amp += (ney.at - ney.amp) * ney.ka;
    else
        ney.amp += (ney.at - ney.amp) * (ney.kr > 0.0f ? ney.kr : 0.05f);
    a1 = ney.amp;
    br0 = ney.br;
    ney.br += (ney.brs - ney.br) * (ney.at > 0.0f ? ney.bk : ney.kr);
    br1 = ney.br;
    if (ney.at <= 0.0f && ney.amp < 1e-4f && ney.br < 1e-3f) {
        ney.on = 0;
        ney.amp = ney.br = 0.0f;
        en_ney = 0.0f;
        return;
    }
    ney.held += (float)n / EN_SR;
    f0 = ney.f;
    ney.f += (ney.ft - ney.f) * ney.gk;
    f1 = ney.f;
    /* vibrato: none for half a second, then it grows, about 5 Hz, wavering */
    ney.vdep += ((ney.held > 0.55f ? 1.0f : 0.0f) - ney.vdep) * fm_minf((float)n / (0.9f * EN_SR), 1.0f);
    ney.vph = wrap1(ney.vph + (float)n * (4.9f + 0.5f * sn(wrap1(ney.vph * 0.11f + 0.5f))) / EN_SR);
    vib = 1.0f + ney.vdep * (0.0045f + 0.003f * pf(P_ORNAMENT)) * sn(ney.vph);
    vamp = 1.0f + ney.vdep * 0.07f * sn(wrap1(ney.vph + 0.2f));
    inc0 = f0 * vib / EN_SR;
    inc1 = f1 * vib / EN_SR;
    dinc = (inc1 - inc0) / (float)n;
    da = (a1 - a0) * vamp / (float)n;
    a0 *= vamp;
    dbr = (br1 - br0) / (float)n;
    cdl = EN_SR / f0;                            /* the bore's resonance follows the pitch */
    cdl1 = EN_SR / f1;
    if (cdl > (float)(NCB - 4))
        cdl = (float)(NCB - 4);
    if (cdl1 > (float)(NCB - 4))
        cdl1 = (float)(NCB - 4);
    dcd = (cdl1 - cdl) / (float)n;
    ph = ney.ph;
    cw = ney.cw;
    h2 = (0.1f + 0.2f * ney.press) * (0.6f + 0.6f * tone);
    h3 = (0.04f + 0.12f * ney.press) * (0.5f + 0.7f * tone);
    for (j = 0; j < n; j++) {
        float x, z, ph2, ph3, c, ff;
        int32_t di;
        int r0;
        ph = wrap1(ph + inc0);
        ph2 = ph + ph;
        ph2 = ph2 >= 1.0f ? ph2 - 1.0f : ph2;
        ph3 = ph2 + ph;
        ph3 = ph3 >= 1.0f ? ph3 - 1.0f : ph3;
        z = noise(&nrng3);
        di = (int32_t)cdl;
        ff = cdl - (float)di;
        r0 = (cw - di) & (NCB - 1);
        c = ney.cb[r0] + (ney.cb[(r0 - 1) & (NCB - 1)] - ney.cb[r0]) * ff;
        ney.clp += (c - ney.clp) * 0.42f;
        ney.cb[cw] = z * br0 + 0.62f * ney.clp;  /* the breath in the bore */
        cw = (cw + 1) & (NCB - 1);
        ney.alp += (z - ney.alp) * 0.12f;
        x = (sn(ph) + h2 * sn(ph2) + h3 * sn(ph3)) * a0 + ney.clp * br0 * (0.2f + 0.1f * a0) +
            (z - ney.alp) * br0 * (0.07f + 0.05f * a0);
        x *= 0.11f * g;
        bufl[j] += x * ney.pan_l;
        bufr[j] += x * ney.pan_r;
        rvin[j] += x * room;
        a0 += da;
        inc0 += dinc;
        br0 += dbr;
        cdl += dcd;
    }
    ney.ph = ph;
    ney.cw = cw;
    en_ney = fm_minf(ney.amp * 1.4f, 1.0f) * fm_minf(g * 2.0f, 1.0f);
}

static void render_drums(uint32_t n)
{
    int i, k, b;
    uint32_t j;
    float g = g_drum * 0.5f, e0[NB_N], e1[NB_N];
    static const float PL[NB_N] = {0.9f, 1.0f, 0.85f, 0.7f, 0.6f}, PR[NB_N] = {0.9f, 0.7f, 0.85f, 1.0f, 1.1f};
    for (b = 0; b < NB_N; b++)
        e0[b] = e1[b] = 0.0f;
    for (i = 0; i < NDRUM; i++) {
        drum_t *v = &dr[i];
        float gl, gr;
        if (!v->on)
            continue;
        gl = v->gl * g, gr = v->gr * g;
        if (v->fdrop > 0.0f && v->nm) {          /* the doum's pitch settles */
            v->fdrop *= fm_expf(-(float)BLK / (0.035f * EN_SR));
            mode_coef(v, 0, v->f0 * (1.0f + v->fdrop), v->t0);
        }
        for (k = 0; k < v->nm; k++) {
            float y1 = v->y1[k], y2 = v->y2[k], c = v->c[k], r2 = v->r2[k], gm = v->gm[k];
            int32_t ei = v->ex_i, en = v->ex_n;
            for (j = 0; j < n; j++) {
                float x = 0.0f, y;
                if (ei < en) {                   /* the strike: a half-sine */
                    x = gm * sn((float)ei * v->ex_w);
                    ei++;
                }
                y = c * y1 - r2 * y2 + x;
                y2 = y1;
                y1 = y;
                bufl[j] += y * gl;
                bufr[j] += y * gr;
                rvin[j] += y * (gl + gr) * 0.06f;
            }
            v->y1[k] = y1, v->y2[k] = y2;
        }
        v->ex_i = v->ex_i + (int32_t)n > v->ex_n ? v->ex_n : v->ex_i + (int32_t)n;
        for (b = 0; b < NB_N; b++)
            if (v->nz[b] > 1e-6f) {
                if (v->nzr[b] < 1.0f) {          /* rising over the first block */

                    v->nzr[b] = 1.0f;
                    e1[b] += v->nz[b];
                } else {
                    e0[b] += v->nz[b];
                    v->nz[b] *= v->nzb[b];
                    e1[b] += v->nz[b];
                }
            }
        v->lvl *= v->rb;
        if (v->lvl < 4e-3f && v->ex_i >= v->ex_n) {
            v->on = 0;
            v->nm = 0;
        }
    }
    for (b = 0; b < NB_N; b++) {
        float a = e0[b] * g, da = (e1[b] - e0[b]) * g / (float)n, pl = PL[b], pr = PR[b];
        if (a < 1e-6f && e1[b] < 1e-6f)
            continue;
        for (j = 0; j < n; j++) {
            float z = noise(&nrng2), y, lp;
            if (b == NB_BUZZ)                    /* the snare: a rattle, not a hiss */
                z *= z > 0.3f || z < -0.3f ? 1.0f : 0.2f;
            y = svf_bp(&nb_s[b], &nb_c[b], z, &lp);
            if (b == NB_THUMP)
                y = lp;
            else if (b == NB_JING)               /* two bands of brass */
                y += 0.6f * svf_bp(&nb_s[NB_N], &nb_c[NB_N], z, 0);
            y *= a;
            bufl[j] += y * pl;
            bufr[j] += y * pr;
            rvin[j] += y * 0.1f;
            a += da;
        }
    }

    en_drum = en_drum * 0.9f;
}

static void render_drone(uint32_t n)
{
    uint32_t j;
    int k;
    float g = g_drone * drone_gain, a[3], da[3], t;
    static const float LV[3] = {0.55f, 0.22f, 0.16f};
    t = g * drone_want;
    drn.lvl += (t - drn.lvl) * fm_minf((float)n / ((t > drn.lvl ? 6.0f : 8.0f) * EN_SR), 1.0f);
    if (drn.lvl < 1e-5f)
        return;
    for (k = 0; k < 3; k++) {
        float l0, l1;
        l0 = drn.lvl * LV[k] * (0.7f + 0.3f * sn(drn.lfo[k]));
        drn.lfo[k] = wrap1(drn.lfo[k] + drn.lfi[k] * (float)n / (float)BLK);
        l1 = drn.lvl * LV[k] * (0.7f + 0.3f * sn(drn.lfo[k]));
        a[k] = l0;
        da[k] = (l1 - l0) / (float)n;
    }
    for (j = 0; j < n; j++) {
        float sl, sr, p, f, o;
        /* the tonic: a pair, one each side, with its second harmonic */
        drn.phl[0] = wrap1(drn.phl[0] + drn.inl[0]);
        drn.phr[0] = wrap1(drn.phr[0] + drn.inr[0]);
        p = drn.phl[0] + drn.phl[0];
        sl = (sn(drn.phl[0]) + 0.18f * sn(p >= 1.0f ? p - 1.0f : p)) * a[0];
        p = drn.phr[0] + drn.phr[0];
        sr = (sn(drn.phr[0]) + 0.18f * sn(p >= 1.0f ? p - 1.0f : p)) * a[0];
        /* the fifth a little left, the octave a little right: one each */
        drn.phl[1] = wrap1(drn.phl[1] + drn.inl[1]);
        drn.phr[2] = wrap1(drn.phr[2] + drn.inr[2]);
        p = drn.phl[1] + drn.phl[1];
        f = (sn(drn.phl[1]) + 0.12f * sn(p >= 1.0f ? p - 1.0f : p)) * a[1];
        o = sn(drn.phr[2]) * a[2];
        sl += f * 1.2f + o * 0.8f;
        sr += f * 0.8f + o * 1.2f;
        for (k = 0; k < 3; k++)
            a[k] += da[k];
        bufl[j] += sl * 0.05f;
        bufr[j] += sr * 0.05f;
        rvin[j] += (sl + sr) * 0.012f;
    }
    en_dronev = fm_minf(drn.lvl * 3.0f, 1.0f);
}

/* the desert: wind as slow filtered noise (a low body and a soft moving band, gusting), sand hissing only in a
 * storm, the camels' soft steps in the sand, their bells, the fire at camp, water at an oasis */
static void render_desert(uint32_t n)
{
    uint32_t j;
    int i, m;
    float g = g_desert * amb_on, storm = en_storm, wl, wb, f0, f1, fl, a, sd;
    svfc_t c0, c1;
    if (g < 1e-5f)
        return;
    /* gusts: a slow target, wandering */
    gust_tl -= (float)n / EN_SR;
    if (gust_tl <= 0.0f) {
        wind_t = 0.35f + 0.65f * frand() * frand() + storm * 0.4f;
        gust_tl = 3.0f + 7.0f * frand();
    }
    wind_g += (wind_t - wind_g) * fm_minf((float)n / (2.5f * EN_SR), 1.0f);
    wl = g * amb_wind * (0.07f * (0.6f + wind_g) + storm * 0.3f);
    wb = g * amb_wind * (0.02f * wind_g * wind_g + storm * 0.04f);
    f0 = 260.0f + 220.0f * wind_g + 400.0f * storm;
    f1 = 520.0f + 500.0f * wind_g + 700.0f * storm;
    fl = onepole(f0);
    svf_set(&c0, f1, 1.8f);
    svf_set(&c1, f1 * 1.37f, 2.2f);
    sd = storm * storm * g * 0.02f;             /* sand: a dense hiss of grains, only in a storm */
    for (j = 0; j < n; j++) {
        float zl = noise(&nrng), zr = noise(&nrng2), l, r, hl, hr;
        wind_lp[0] += (zl - wind_lp[0]) * fl;
        wind_lp[1] += (wind_lp[0] - wind_lp[1]) * fl;
        wind_lp[2] += (zr - wind_lp[2]) * fl;
        wind_lp[3] += (wind_lp[2] - wind_lp[3]) * fl;
        l = wind_lp[1] * wl * 3.0f + svf_bp(&wind_s[0], &c0, zl, 0) * wb;
        r = wind_lp[3] * wl * 3.0f + svf_bp(&wind_s[1], &c1, zr, 0) * wb;
        if (sd > 1e-6f) {
            float s = noise(&nrng3);
            sand_e += ((s > 0.6f ? 1.0f : 0.3f) - sand_e) * 0.02f;
            hl = svf_bp(&wind_s[2], &c1, zl - zr, 0);
            hr = svf_bp(&wind_s[3], &c0, zr + zl * 0.3f, 0);
            wind_hs += ((zl + zr) * 0.5f - wind_hs) * 0.45f;
            l += (hl * 0.3f + wind_hs * 0.5f) * sd * sand_e;
            r += (hr * 0.3f + wind_hs * 0.5f) * sd * sand_e;
        }
        bufl[j] += l;
        bufr[j] += r;
        rvin[j] += (l + r) * 0.08f;
    }
    /* the camels' steps: a soft push of sand on the beats */
    if (amb_walk > 0.05f && cd.iqa != IQ_NONE && (en_beat16 & 3) == 0 && step_e < 0.002f && frand() < 0.25f) {
        step_e = 0.02f * amb_walk * (0.5f + 0.5f * frand());
        step_pan = frand() * 1.2f - 0.6f;
    }
    if (step_e > 1e-6f) {
        float d = tau(0.07f);
        for (j = 0; j < n; j++) {
            float z = noise(&nrng3) * step_e;
            step_lp += (z - step_lp) * 0.06f;
            bufl[j] += step_lp * g * (1.0f - step_pan);
            bufr[j] += step_lp * g * (1.0f + step_pan);
            step_e *= d;
        }
    }
    /* the bells: a swing of one or two now and then, with the gait */
    if (amb_walk > 0.3f && en_playing) {
        bell_wait -= (int32_t)n;
        if (bell_wait <= 0) {
            if (bell_cl <= 0) {
                bell_cl = 1 + irand(3);
                bell_lastk = irand(2);
            }
            bell_ring(0.4f + 0.5f * frand(), bell_lastk);
            bell_lastk ^= frand() < 0.35f;
            if (--bell_cl > 0)
                bell_wait = (int32_t)((0.22f + 0.15f * frand()) * EN_SR);
            else
                bell_wait = (int32_t)((5.0f + 9.0f * frand()) * EN_SR);
        }
    }
    for (i = 0; i < NBELL; i++) {
        bell_t *b = &bell[i];
        float gl = b->gl * g, gr = b->gr * g;
        if (!b->on)
            continue;
        for (m = 0; m < 3; m++) {
            float y1 = b->y1[m], y2 = b->y2[m], cc = b->c[m], r2 = b->r2[m];
            int32_t ei = b->ex_i;
            for (j = 0; j < n; j++) {
                float x = 0.0f, y;
                if (ei < b->ex_n) {
                    x = b->gm[m] * sn((float)ei * b->ex_w);
                    ei++;
                }
                y = cc * y1 - r2 * y2 + x;
                y2 = y1;
                y1 = y;
                bufl[j] += y * gl;
                bufr[j] += y * gr;
                rvin[j] += y * (gl + gr) * 0.35f;
            }
            b->y1[m] = y1, b->y2[m] = y2;
        }
        b->ex_i = b->ex_i + (int32_t)n > b->ex_n ? b->ex_n : b->ex_i + (int32_t)n;
        b->lvl *= b->rb;
        if (b->lvl < 1e-3f)
            b->on = 0;
    }
    /* the fire at camp: its low breath, flickering, and soft pops */
    if (amb_fire > 0.02f) {
        float fg = g * amb_fire;
        fire_fl += ((0.6f + 0.8f * frand()) - fire_fl) * 0.05f;
        if (pop_e < 1e-4f && frand() < (float)n * 4.0f / EN_SR) {
            pop_pk = 0.012f * (0.2f + frand() * frand());
            pop_rise = 0.0f;
            pop_pan = frand() * 1.0f - 0.5f;
            svf_set(&pop_c, 700.0f + 1300.0f * frand(), 1.6f);
        }
        for (j = 0; j < n; j++) {
            float z = noise(&nrng3), y;
            fire_rum += (z - fire_rum) * 0.012f;
            fire_lp += (fire_rum - fire_lp) * 0.012f;
            y = fire_lp * 0.5f * fire_fl;
            if (pop_pk > 1e-6f || pop_e > 1e-6f) {
                if (pop_rise < 1.0f) {           /* a pop rises over two milliseconds, then dies */
                    pop_rise += 1.0f / 90.0f;
                    pop_e = pop_pk * pop_rise;
                    if (pop_rise >= 1.0f)
                        pop_pk = 0.0f;
                } else
                    pop_e *= 0.998f;
                pop_lp += (svf_bp(&pop_s, &pop_c, z, 0) - pop_lp) * 0.22f;
                bufl[j] += pop_lp * pop_e * fg * (1.0f - pop_pan);
                bufr[j] += pop_lp * pop_e * fg * (1.0f + pop_pan);
            }
            bufl[j] += y * fg;
            bufr[j] += y * fg;
        }
    }
    /* water at an oasis: a trickle and a drip now and then */
    if (amb_water > 0.02f) {
        float wg = g * amb_water;
        a = 0.005f * wg;
        svf_set(&c1, 1500.0f + 600.0f * sn(wrap1(drip_ph * 0.001f)), 3.0f);
        if (drip_e < 1e-5f && frand() < (float)n * 0.8f / EN_SR) {
            drip_a = 0.03f * (0.4f + 0.6f * frand());
            drip_inc = (700.0f + 900.0f * frand()) / EN_SR;
            drip_e = 1e-5f;
        }
        for (j = 0; j < n; j++) {
            float t = svf_bp(&trick_s, &c1, noise(&nrng), 0) * a;
            if (drip_a > 1e-6f) {
                drip_ph = wrap1(drip_ph + drip_inc);
                drip_inc *= 1.00008f;
                drip_e += (drip_a - drip_e) * 0.02f;   /* (a soft start) */
                drip_a *= 0.9993f;
                t += sn(drip_ph) * drip_e * wg;
            } else
                drip_e = 0.0f;
            bufl[j] += t;
            bufr[j] += t * 0.8f;
            rvin[j] += t * 0.4f;
        }
    }
}

static void render_space(uint32_t n)
{
    uint32_t j;
    float space = pf(P_SPACE), tone = pf(P_TONE), damp = 0.45f - 0.25f * tone + 0.1f * (1.0f - space);
    float wet = (0.25f + 0.5f * space) * (cd.scene == SC_NIGHT ? 1.25f : 1.0f);
    int i;
    float t60 = 0.9f + 3.2f * space;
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
    float hp_a = onepole(30.0f), lv_rel = tau(0.8f), lv_att = 1.0f - tau(0.003f);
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
            float v, s;
            pend[i].wait -= k;
            if (pend[i].wait > 0)
                continue;
            type = pend[i].type, c = pend[i].c, v = pend[i].v, fl = pend[i].flag, s = pend[i].s;
            pend[i].used = 0;
            switch (type) {
            case Q_OUDOFF:
                oud_damp(ln[L_OUD].v);
                ln[L_OUD].v = 0;
                break;
            case Q_OUDG: {                       /* a grace: quick, its course stopped by the note after */
                oud_t *prev = ln[L_OUD].v;
                ln[L_OUD].v = pluck(c, v, 0, R_OUD);
                if (prev && prev != ln[L_OUD].v)
                    oud_damp(prev);
                break;
            }
            case Q_OUD: {
                oud_t *prev = ln[L_OUD].v;
                if ((fl & F_SLIDE) && prev && prev->on && !prev->damp)
                    oud_slide(prev, c, v, 0.06f);
                else {
                    ln[L_OUD].v = pluck(c, v, 0, R_OUD);
                    if (prev && prev != ln[L_OUD].v)
                        oud_damp(prev);
                }
                if (s > 0.25f)
                    oud_trem(ln[L_OUD].v, s);
                break;
            }
            case Q_NEYG: ney_note(c, v * 0.85f, fl, 0); break;
            case Q_NEY: ney_note(c, v, fl & 1, fl & 2); break;
            case Q_NEYOFF: ney_off(v); break;
            case Q_DRUM: drum_hit(c, v); break;
            case Q_BELL: bell_ring(v, c); break;
            }
        }
}

/* the levels slide toward the stage's (over seconds); the drone comes and goes */
static void look_step(uint32_t k)
{
    const look_t *t = &LOOK[en_stage];
    float a = fm_minf((float)k / (EN_SR * 4.0f), 1.0f), *p = &lk.oud;
    const float *qq = &t->oud;
    int i;
    for (i = 0; i < (int)(sizeof(look_t) / sizeof(float)); i++)
        p[i] += (qq[i] - p[i]) * a;
    oud_line_gain = lk.oud;
    ney_line_gain = lk.ney;
    drum_line_gain = t->drum;
    drone_left -= (int32_t)k;
    if (drone_left <= 0) {                       /* the drone: a while on, a while off */
        int on = drone_want < 0.5f && frand() < 0.7f;
        drone_want = on ? 1.0f : 0.0f;
        drone_left = (int32_t)((on ? 35.0f + 55.0f * frand() : 20.0f + 40.0f * frand()) * EN_SR);
    }
    drone_gain = lk.drone * (en_playing ? 1.0f : 0.0f) * (en_stage == ST_STORM ? 1.0f : 1.0f);
    if (en_stage == ST_STORM)
        drone_want = 1.0f;
    en_storm += ((en_stage == ST_STORM ? 1.0f : 0.0f) - en_storm) * fm_minf((float)k / (EN_SR * 12.0f), 1.0f);
    amb_walk = lk.walk * (en_playing ? 1.0f : 0.0f) * fm_minf(cd.pace * 1.5f, 1.0f);
    amb_on += ((en_playing ? 1.0f : 0.0f) - amb_on) * fm_minf((float)k / (EN_SR * 3.0f), 1.0f);
    amb_fire = lk.fire;
    amb_water = lk.water;
    amb_wind = lk.wind;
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
        bq_bp(&body_nas, 1150.0f + 500.0f * tone, 1.8f);
        svf_set(&nb_c[NB_SLAP], 1500.0f + 900.0f * tone, 1.2f);
        ney.pan_l = 0.85f + 0.2f * pf(P_WIDTH);
        ney.pan_r = 0.85f - 0.2f * pf(P_WIDTH);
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

/* ------------------------------------------------------------ the checks --- */
#ifdef EN_HOST
#include <stdio.h>
/* every bar the right length, every refrain home on the qarar, every verse on a resting note, every figure two
 * bars of 2/4, every gesture ending where its place in the sayr says, nothing out of the instruments' reach */
static int ends_on(const char *s)
{
    nt_t o[64];
    int n = parse(s, o, 64, 0, 0), k;
    for (k = n - 1; k >= 0; k--)
        if (o[k].d != RST)
            return o[k].d;
    return -99;
}
static int check_one(const char *what, const char *s, int meter, int lo, int hi)
{
    nt_t o[64];
    int bars[32], nb = 0, n = parse(s, o, 64, bars, &nb), k, bad = 0;
    if (n <= 0) {
        printf("  material: %s does not parse\n", what);
        return 1;
    }
    if (meter)
        for (k = 0; k < nb && k < 32; k++)
            if (bars[k] != meter) {
                printf("  material: %s bar %d is %d sixteenths, not %d\n", what, k + 1, bars[k], meter);
                bad++;
            }
    for (k = 0; k < n; k++)
        if (o[k].d != RST && (o[k].d < lo || o[k].d > hi)) {
            printf("  material: %s degree %d out of reach\n", what, o[k].d);
            bad++;
        }
    return bad;
}
int en_check_material(void)
{
    int bad = 0, i, f, g, k;
    char w[48];
    for (i = 0; i < NTUNES; i++) {
        const tune_t *t = &TUNES[i];
        int gh = t->fam == FAM_P ? 4 : t->fam == FAM_S ? 2 : 3, hi = t->fam == FAM_S ? 6 : 9;
        for (k = 0; k < 3; k++) {
            int e = ends_on(t->sec[k]);
            snprintf(w, sizeof w, "tune %d section %d", i, k);
            bad += check_one(w, t->sec[k], t->meter, -3, hi);
            if (k == 0 && e != 0) {
                printf("  material: %s (a refrain) ends on %d\n", w, e);
                bad++;
            }
            if (k && e != 0 && e != gh && e != 7) {
                printf("  material: %s ends on %d (ghammaz %d)\n", w, e, gh);
                bad++;
            }
        }
        if (iq_cyc(t->iq) != t->meter && !(t->meter == 16 && iq_cyc(t->iq) == 16)) {
            printf("  material: tune %d meter %d under a %d cycle\n", i, t->meter, iq_cyc(t->iq));
            bad++;
        }
    }
    for (f = 0; f < FAM_N; f++) {
        int gh = f == FAM_P ? 4 : f == FAM_S ? 2 : 3, hi = f == FAM_S ? 6 : 9;
        for (k = 0; k < NFIG[f]; k++) {
            snprintf(w, sizeof w, "figure %d.%d", f, k);
            bad += check_one(w, FIGS[f][k], 8, -3, 4);
        }
        for (g = 0; g < G_N; g++)
            for (k = 0; k < GMAX && GEST[f][g][k]; k++) {
                int e = ends_on(GEST[f][g][k]), ok;
                snprintf(w, sizeof w, "gesture %d.%d.%d", f, g, k);
                bad += check_one(w, GEST[f][g][k], 0, -2, hi);
                switch (g) {
                case G_OPEN: case G_LOW: ok = e == 0 || e == 1 || e == 2; break;
                case G_GHAM: case G_DESC: ok = e == gh; break;
                case G_UP: ok = e == gh || e == gh + 1 || (f == FAM_S && e == 4); break;
                case G_PEAK: ok = e == 7 || (f == FAM_S && e == 4); break;
                default: ok = e == 0; break;
                }
                if (!ok) {
                    printf("  material: %s ends on %d\n", w, e);
                    bad++;
                }
            }
    }
    return bad;
}
#endif
