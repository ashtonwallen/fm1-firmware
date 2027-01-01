/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * SPACE-AGE LOUNGE: ashtonwallen, 2027 */
/* The instrument (space.h). One compilation unit, -O2: this file (the parameters, the presets, the voices, the room,
 * the render), the written material (space_tunes.c) and the arranger that plays it, a bar at a time (space_band.c).
 * The command queue and the render's shape are AMB-1's. */
#include "space.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")
#define NA(a) (int)(sizeof a / sizeof a[0])

const char *const EN_NOTE_NAME[12] = {"C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Tempo", 80, 120, 100}, {"Sparkle", 0, 100, 50}, {"Stereo", 0, 100, 70}, {"Room", 0, 100, 45},
    {"Mallets", 0, 100, 45}, {"Vibrato", 0, 100, 55}, {"Mute", 0, 100, 55}, {"Choir", 0, 100, 50},
    {"Warmth", 0, 100, 40},  {"Length", 0, 3, 1},     {"Keys", 0, 4, 0},
    {"Lead", MIX_OFF, 6, 0}, {"Strings", MIX_OFF, 6, 0}, {"Rhythm", MIX_OFF, 6, 0}, {"Percussion", MIX_OFF, 6, 0},
};
const en_param_t *en_param_info(int i) { return (i >= 0 && i < P_NPARAMS) ? &PARAMS[i] : &PARAMS[0]; }
static const uint8_t LEN_MIN[4] = {2, 3, 4, 5};
static const char *const KEYS_NAME[5] = {"Vibes", "Marimba", "Celesta", "Piano", "Theremin"};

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
    if (i >= P_LEAD && i <= P_PERC) {
        if (v <= MIX_OFF) {
            put_s(buf, "Off");
            return;
        }
        if (v)
            *buf++ = v < 0 ? '-' : '+';
        put_s(put_u(buf, (uint32_t)(v < 0 ? -v : v)), " dB");
    } else if (i == P_LENGTH) {
        put_s(put_u(buf, LEN_MIN[v < 0 ? 0 : v > 3 ? 3 : v]), " min");
    } else if (i == P_KEYS) {
        put_s(buf, KEYS_NAME[v < 0 || v > 4 ? 0 : v]);
    } else if (i == P_TEMPO) {
        put_s(put_u(buf, (uint32_t)(v < 0 ? 0 : v)), "%");
    } else if (v == 0 && (i == P_SPARKLE || i == P_CHOIR)) {
        put_s(buf, "Off");
    } else {
        put_u(buf, (uint32_t)(v < 0 ? 0 : v));
    }
}
float en_mix_gain(int v) { return v <= MIX_OFF ? 0.0f : fm_db2lin((float)v); }

static const char *const SECTION_NAME[S_N] = {"Intro", "Tune", "Middle", "Solo", "Key change", "Ending", "End", "Gap"};
const char *en_section_name(int s) { return SECTION_NAME[(unsigned)s < S_N ? s : 0]; }

#include "space_tunes.c"
int en_ntunes(void) { return T_N; }
const char *en_title(int t) { return TUNES[(unsigned)t < T_N ? t : 0].name; }
int en_nrhythms(void) { return G_N; }
const char *en_rhythm_name(int r) { return RHY[(unsigned)r < G_N ? r : 0].name; }

/* ------------------------------------------------------------- presets --- */
/* who is in the studio: the first chair (A), a second one that answers, the middle part's, two solos; then what else
 * there is */
enum { B_STR = 1, B_CHO = 2, B_HARP = 4, B_PIZZ = 8, B_PNO = 16, B_GTR = 32, B_ARP = 64, B_PING = 128 };
#define NT 6
typedef struct {
    const char *name;
    uint8_t v[P_NSTYLE];                         /* Tempo Sparkle Stereo Room, Mallets Vibrato Mute Choir, Warmth */
    uint8_t tunes[NT][2];                        /* T_* and its rhythm (XX: as written); XX ends it */
    uint8_t lead, ans, brg, solo[2];
    uint8_t band;
    uint8_t look;                                /* the sleeve's colours */
} style_t;
#define XX 255
static const style_t STYLES[EN_NSTYLES] = {
    {"Olive and Ice", {100, 60, 70, 50, 40, 60, 55, 35, 40},
     {{T_PHONE, XX}, {T_GLOVES, XX}, {T_CHAIR, XX}, {T_ZODIAC, XX}, {T_TIETACK, G_BOLERO}, {T_GARDENIA, G_BOLERO}},
     I_VIBES, I_CELESTA, I_STRINGS, {I_VIBES, I_PIANO}, B_STR | B_CHO | B_HARP | B_PNO | B_ARP, 0},
    {"Swizzle Stick", {100, 40, 75, 35, 60, 45, 45, 0, 40},
     {{T_PARAKEET, XX}, {T_OLIVES, XX}, {T_APOGEE, XX}, {T_TABLE, G_CHACHA}, {T_MONORAIL, G_CHACHA}, {XX, XX}},
     I_MARIMBA, I_VIBES, I_VIBES, {I_PIANO, I_VIBES}, B_STR | B_PNO, 1},
    {"Kidney Pool", {100, 50, 75, 60, 35, 50, 65, 50, 45},
     {{T_CANOE, XX}, {T_SWITCH, XX}, {T_GARDENIA, XX}, {T_CHAIR, G_LAGOON}, {T_PHONE, G_LAGOON}, {XX, XX}},
     I_MARIMBA, I_VIBES, I_VIBES, {I_VIBES, I_MARIMBA}, B_CHO | B_HARP | B_GTR | B_ARP, 2},
    {"Conversation Pit", {100, 35, 60, 40, 35, 60, 60, 0, 50},
     {{T_FORMICA, XX}, {T_RADIO, XX}, {T_STORIES, XX}, {T_TABLE, G_FOX}, {T_CHAIR, G_FOX}, {XX, XX}},
     I_VIBES, I_PIANO, I_STRINGS, {I_PIANO, I_VIBES}, B_STR | B_GTR, 3},
    {"Lucite Heels", {100, 70, 70, 50, 45, 55, 45, 30, 40},
     {{T_TABLE, XX}, {T_TIETACK, XX}, {T_PHONE, G_BEGUINE}, {T_CHAIR, G_BEGUINE}, {T_GLOVES, G_BEGUINE}, {XX, XX}},
     I_STRINGS, I_VIBES, I_PIANO, {I_VIBES, I_PIANO}, B_STR | B_CHO | B_HARP | B_PNO, 4},
    {"Woofer Test", {100, 35, 100, 35, 60, 40, 50, 0, 35},
     {{T_PINEAPPLE, XX}, {T_VENUS, XX}, {T_MONORAIL, XX}, {T_PARAKEET, G_BOUNCE}, {T_OLIVES, G_BOUNCE}, {XX, XX}},
     I_VIBES, I_MARIMBA, I_XYLO, {I_MARIMBA, I_VIBES}, B_PIZZ | B_STR | B_PNO | B_PING, 5},
    {"Antenna Ballet", {100, 60, 65, 65, 35, 60, 65, 55, 45},
     {{T_COUNT, XX}, {T_GLOVES, G_BALLAD}, {T_GARDENIA, G_BALLAD}, {T_ZODIAC, G_BALLAD}, {T_CANOE, G_BALLAD}, {XX, XX}},
     I_THEREMIN, I_CELESTA, I_STRINGS, {I_VIBES, I_CELESTA}, B_STR | B_CHO | B_HARP | B_PNO | B_ARP, 0},
    {"Canape Tray", {100, 55, 70, 45, 45, 45, 50, 0, 40},
     {{T_GANTRY, XX}, {T_FLAMINGO, XX}, {T_GYRO, XX}, {T_BATH, XX}, {T_ESCALATOR, XX}, {XX, XX}},
     I_CELESTA, I_VIBES, I_STRINGS, {I_VIBES, I_CELESTA}, B_STR | B_PIZZ | B_HARP | B_GTR, 1},
    {"Wicker Telescope", {100, 30, 65, 40, 50, 45, 55, 0, 50},
     {{T_CHAIR, XX}, {T_APOGEE, XX}, {T_ZODIAC, XX}, {T_PARAKEET, XX}, {T_SWITCH, XX}, {T_TABLE, G_BOLERO}},
     I_MARIMBA, I_VIBES, I_VIBES, {I_VIBES, I_MARIMBA}, B_GTR, 2},
    {"Ocelot Throw", {92, 50, 70, 70, 30, 55, 70, 75, 50},
     {{T_SWITCH, XX}, {T_CANOE, XX}, {T_COUNT, G_LAGOON}, {T_GARDENIA, XX}, {T_PHONE, G_LAGOON}, {XX, XX}},
     I_CHOIR, I_VIBES, I_VIBES, {I_VIBES, I_MARIMBA}, B_CHO | B_HARP | B_GTR | B_ARP, 3},
    {"Jetliner Buffet", {104, 65, 80, 45, 55, 50, 35, 35, 40},
     {{T_TIETACK, XX}, {T_MONORAIL, XX}, {T_TABLE, XX}, {T_PINEAPPLE, XX}, {T_OLIVES, XX}, {XX, XX}},
     I_PIANO, I_VIBES, I_STRINGS, {I_VIBES, I_XYLO}, B_STR | B_CHO | B_HARP | B_PNO, 4},
    {"Perfume Counter", {94, 65, 65, 65, 35, 50, 65, 40, 50},
     {{T_STORIES, G_BALLAD}, {T_FLAMINGO, XX}, {T_FORMICA, G_BALLAD}, {T_COUNT, XX}, {T_PHONE, G_BALLAD}, {XX, XX}},
     I_CELESTA, I_STRINGS, I_STRINGS, {I_PIANO, I_VIBES}, B_STR | B_CHO | B_HARP | B_PNO | B_ARP, 0},
    {"Tailfin", {108, 35, 80, 30, 70, 35, 40, 0, 35},
     {{T_VENUS, XX}, {T_MONORAIL, XX}, {T_APOGEE, XX}, {T_PINEAPPLE, XX}, {T_PARAKEET, XX}, {XX, XX}},
     I_XYLO, I_PIANO, I_VIBES, {I_PIANO, I_XYLO}, B_PNO | B_PIZZ | B_STR, 5},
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
volatile uint8_t en_playing, en_phase, en_repeat_on, en_tune, en_key, en_minor, en_rhythm, en_bpm = 92, en_section;
volatile uint8_t en_nsec = 1, en_sec, en_form[EN_MAXSEC], en_bar, en_nbar = 8;
volatile uint16_t en_chord_pcs;
volatile uint8_t en_side_hit[2], en_side_note[2] = {67, 67}, en_side_inst[2], en_hits[NHITS];
volatile uint8_t en_str_note[5], en_nstr, en_harp_n, en_voices;
volatile float en_str_lvl, en_cho_lvl, en_ther_lvl, en_ther_pitch = 72.0f, en_harp_x;
volatile uint32_t en_track_no, en_seed_base = 0x53414C31u, en_track_ms, en_track_len_ms;
volatile float en_vu_l, en_vu_r;
volatile uint32_t en_now_ms, en_notes_played, en_tracks_played;
#ifdef EN_HOST
void (*en_dbg_note)(int bar, int tick, int note, float vel, int role, int len);
void (*en_dbg_chord)(int bar, int tick, int root, int bass, uint16_t pcs, uint16_t scale, const char *name);
void (*en_dbg_mark)(int bar, int section, int secbar, const char *what);
#endif

static int16_t par[P_NPARAMS];
static int style_i;
static uint32_t rng = 0x9E3779B9u, nrng = 0x2545F491u, trng = 1u;
static uint32_t ms_rem, pstart;                  /* pstart: the piece's start on the clock */
static float mixg[5] = {1.0f, 1.0f, 1.0f, 1.0f, 1.0f};   /* the mix levels, smoothed; the keys' own stays 1 */
enum { GR_LEAD, GR_STR, GR_RHY, GR_PERC, GR_KEYS };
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

#define BLK 256
#define HBLK (BLK / 2 + 2)
#define SUB 32
#define HSR (EN_SR * 0.5f)
static float bufl[BLK], bufr[BLK], rsend[BLK], vb[BLK], nzb[BLK];

/* a place between the speakers, -1 .. 1, as the Stereo knob allows it; never quite one ear alone */
static void pan_set(float pan, float *gl, float *gr)
{
    pan = fm_clampf(pan * pf(P_STEREO), -1.0f, 1.0f) * 0.72f;
    *gl = 1.0f - pan;
    *gr = 1.0f + pan;
}

/* ------------------------------------------------------ struck bars, piano --- */
/* A bar is struck and rings in a few partials, each a two-pole resonator from a sine's start: a vibraphone's and a
 * marimba's are tuned two octaves and about three octaves and a third over the note, a xylophone's an octave and a
 * fifth, a celesta's plates as they fall. A harder mallet wakes the high ones more. The piano is the same thing with
 * strings' partials, the lowest two in pairs. */
#define NM 6
#define NMV 20
typedef struct {
    float y1[NM], y2[NM], c[NM], r2[NM], lvl[NM], rb[NM];
    float env, env_t, ek, dk;                    /* the strike's rounding, and the damper */
    float gl, gr, send;
    float nz, nd, nlp, na;                       /* the mallet's own sound */
    int32_t gate;                                /* samples till the damper; < 0 held by the player; 0 let go */
    uint32_t cnt;
    uint8_t nm, on, inst, grp, note, damped;
} mv_t;
static mv_t mv[NMV];
typedef struct {
    float ratio[4], amp[4], ring[4];             /* partials; ring: their time over the lowest's */
    float fc0, fc1;                              /* where the mallet stops waking them, soft and hard */
    float t60, toct, tmin;                       /* the lowest's ring at middle C, how many semitones halve it, its least */
    float damp;                                  /* the damper's time */
    float att, nz, nt, nf;                       /* the strike: rounding (s), noise, its length, its colour */
    float gain, send;
} bar_t;
static const bar_t BARS[4] = {
    /* vibes */ {{1.0f, 4.0f, 10.0f, 0.0f}, {1.0f, 0.42f, 0.16f, 0.0f}, {1.0f, 0.30f, 0.10f, 0.0f}, 700.0f, 4200.0f,
                 5.0f, 20.0f, 1.8f, 0.11f, 0.0011f, 0.05f, 0.004f, 1400.0f, 0.60f, 0.34f},
    /* marimba */ {{1.0f, 3.93f, 9.2f, 0.0f}, {1.0f, 0.50f, 0.20f, 0.0f}, {1.0f, 0.28f, 0.12f, 0.0f}, 650.0f, 3600.0f,
                 0.95f, 13.0f, 0.16f, 0.09f, 0.0009f, 0.16f, 0.006f, 900.0f, 0.92f, 0.30f},
    /* celesta */ {{1.0f, 2.76f, 5.40f, 0.0f}, {1.0f, 0.20f, 0.14f, 0.0f}, {1.0f, 0.22f, 0.10f, 0.0f}, 2600.0f, 5200.0f,
                 3.4f, 22.0f, 0.9f, 0.10f, 0.0012f, 0.06f, 0.005f, 1600.0f, 0.74f, 0.44f},
    /* xylo */  {{1.0f, 3.0f, 6.1f, 0.0f}, {1.0f, 0.55f, 0.28f, 0.0f}, {1.0f, 0.45f, 0.22f, 0.0f}, 2200.0f, 8000.0f,
                 0.75f, 14.0f, 0.13f, 0.08f, 0.0005f, 0.22f, 0.003f, 2600.0f, 0.62f, 0.30f},
};

static mv_t *mallet_for(int inst, int note, int grp)
{
    int i;
    float low = 1e9f;
    mv_t *v = &mv[0];
    for (i = 0; i < NMV; i++)                    /* the same bar again: its old sound let go under the new */
        if (mv[i].on && mv[i].inst == inst && mv[i].note == note && !mv[i].damped) {
            mv[i].env_t = 0.0f;
            mv[i].ek = 1.0f - tau(0.02f);
            mv[i].damped = 1;
        }
    for (i = 0; i < NMV; i++)
        if (!mv[i].on)
            return &mv[i];
    for (i = 0; i < NMV; i++) {                  /* else the quietest */
        float l = mv[i].lvl[0] * mv[i].env * (mv[i].gl + mv[i].gr) * (mv[i].damped ? 0.4f : 1.0f) * (mv[i].grp == GR_KEYS && grp != GR_KEYS ? 4.0f : 1.0f);
        if (l < low) {
            low = l;
            v = &mv[i];
        }
    }
    return v;
}
static void mallet_on(int inst, int note, float vel, int32_t gate, float pan, int grp)
{
    mv_t *v;
    int m, nm = 0;
    float a, f0, gl, gr;
    vel = fm_clampf(vel, 0.03f, 1.0f);
    while (note > 108)
        note -= 12;
    v = mallet_for(inst, note, grp);
    a = 0.08f + 0.92f * fm_powf(vel, 1.5f);
    f0 = mtof((float)note);
    pan_set(pan, &gl, &gr);
    if (inst != I_PIANO) {
        const bar_t *b = &BARS[inst == I_VIBES ? 0 : inst == I_MARIMBA ? 1 : inst == I_CELESTA ? 2 : 3];
        float hard = fm_clampf(0.65f * pf(P_MALLETS) + 0.55f * vel - 0.1f, 0.0f, 1.2f);
        float fc = b->fc0 * fm_exp2f(hard * fm_log2f(b->fc1 / b->fc0));
        float t1 = fm_maxf(b->t60 * fm_exp2f(-((float)note - 60.0f) / b->toct), b->tmin);
        fc = fm_maxf(fc, f0 * 1.2f);
        for (m = 0; m < 3; m++) {
            float fn = f0 * b->ratio[m], w, s, r, amp, t60 = t1 * b->ring[m];
            if (fn > 13000.0f)
                break;
            amp = b->amp[m] / (1.0f + (fn / fc) * (fn / fc));
            if (m == 0)
                amp = 1.0f;
            r = fm_expf(-6.9078f / (t60 * EN_SR));
            w = FM_TWO_PI * fn / EN_SR;
            s = fm_sinf(w * 0.5f);
            v->c[m] = 2.0f * r * (1.0f - 2.0f * s * s);
            v->r2[m] = r * r;
            v->y1[m] = a * amp * fm_sinf(w);
            v->y2[m] = 0.0f;
            v->lvl[m] = a * amp;
            v->rb[m] = fm_expf(-6.9078f * (float)BLK / (t60 * EN_SR));
            nm = m + 1;
        }
        v->ek = 1.0f - tau(b->att * (1.5f - 0.8f * hard));
        v->dk = 1.0f - tau(b->damp);
        v->nz = a * b->nz * (0.4f + 1.1f * hard);
        v->nd = tau(b->nt);
        v->na = onepole(b->nf * (0.7f + 0.8f * hard));
        /* the ear hears the low bars less */
        a = b->gain * fm_clampf(1.0f + (67.0f - (float)note) * 0.012f, 0.72f, 1.35f);
        v->send = b->send;
    } else {
        static const uint8_t PN[NM] = {1, 1, 2, 2, 3, 4};
        float bb = fm_clampf(2.5e-4f * fm_exp2f(((float)note - 60.0f) * (1.0f / 14.0f)), 6e-5f, 5e-3f);
        float t1 = fm_clampf(11.0f * fm_exp2f(-((float)note - 33.0f) * (1.0f / 17.0f)), 0.7f, 12.0f);
        float fc = fm_maxf((900.0f + 3000.0f * vel) , f0 * 2.2f);
        for (m = 0; m < NM; m++) {
            int n = PN[m], second = m == 1 || m == 3;
            float fn = (float)n * f0 * fm_sqrtf(1.0f + bb * (float)(n * n)), amp, t60, r, w, s;
            if (second)
                fn *= 1.0006f;
            if (fn > 10000.0f)
                break;
            amp = fm_powf((float)n, -0.75f) / (1.0f + (fn / fc) * (fn / fc));
            if (n == 1)
                amp *= fm_clampf(f0 * (1.0f / 120.0f), 0.35f, 1.0f);
            if (n <= 2)
                amp *= second ? 0.4f : 0.6f;
            t60 = t1 / (1.0f + 0.55f * (float)(n - 1)) * (second ? 2.0f : 1.0f);
            r = fm_expf(-6.9078f / (t60 * EN_SR));
            w = FM_TWO_PI * fn / EN_SR;
            s = fm_sinf(w * 0.5f);
            v->c[m] = 2.0f * r * (1.0f - 2.0f * s * s);
            v->r2[m] = r * r;
            v->y1[m] = a * amp * fm_sinf(w);
            v->y2[m] = 0.0f;
            v->lvl[m] = a * amp;
            v->rb[m] = fm_expf(-6.9078f * (float)BLK / (t60 * EN_SR));
            nm = m + 1;
        }
        v->ek = 1.0f - tau(0.0016f + 0.002f * (1.0f - vel));
        v->dk = 1.0f - tau(fm_clampf(0.05f + 0.10f * (72.0f - (float)note) / 36.0f, 0.05f, 0.16f));
        v->nz = a * 0.10f;
        v->nd = tau(0.006f);
        v->na = onepole(1200.0f);
        a = 0.52f;
        v->send = 0.24f;
    }
    v->nm = (uint8_t)nm;
    v->env = 0.0f;
    v->env_t = 1.0f;
    v->gl = gl * a;
    v->gr = gr * a;
    v->nlp = 0.0f;
    v->gate = gate;
    v->cnt = 0;
    v->inst = (uint8_t)inst;
    v->grp = (uint8_t)grp;
    v->note = (uint8_t)note;
    v->damped = 0;
    v->on = 1;
    en_notes_played++;
}
static void mallet_off_player(int note)
{
    int i;
    for (i = 0; i < NMV; i++)
        if (mv[i].on && mv[i].grp == GR_KEYS && mv[i].note == note && mv[i].gate < 0)
            mv[i].gate = 1;
}

static float motor;                              /* the vibraphone's fans, all on one shaft */
static int render_mallets(uint32_t n)
{
    int i, m, voices = 0;
    uint32_t j;
    float dep = 0.42f * pf(P_VIBRATO), m2 = motor + 4.7f * (float)n / EN_SR, rn = 1.0f / (float)n;
    float tl0 = 1.0f + dep * (sn(motor) - 0.3f), tr0 = 1.0f + dep * (sn(motor + 0.17f) - 0.3f);
    float tl1 = 1.0f + dep * (sn(m2) - 0.3f), tr1 = 1.0f + dep * (sn(m2 + 0.17f) - 0.3f);
    motor = m2 - fm_floorf(m2);
    for (i = 0; i < NMV; i++) {
        mv_t *v = &mv[i];
        float env, et, ek, gl, gr, dl = 0.0f, dr = 0.0f, lv, se;
        if (!v->on)
            continue;
        voices++;
        for (j = 0; j < n; j++)
            vb[j] = 0.0f;
        for (m = 0; m + 1 < v->nm; m += 2) {     /* two partials at a time */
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
        if (v->nz > 1e-4f) {                     /* the mallet's touch */
            float z = v->nz, nd = v->nd, lp = v->nlp, na = v->na;
            for (j = 0; j < n; j++) {
                lp += (nzb[j] * z - lp) * na;
                z *= nd;
                vb[j] += lp * 2.0f;
            }
            v->nz = z;
            v->nlp = lp;
        }
        lv = 0.42f * mixg[v->grp] * fade;
        env = v->env, et = v->env_t, ek = v->ek, gl = v->gl * lv, gr = v->gr * lv, se = v->send * 0.5f;
        if (v->inst == I_VIBES) {
            dl = gl * (tl1 - tl0) * rn;
            dr = gr * (tr1 - tr0) * rn;
            gl *= tl0;
            gr *= tr0;
        }
        for (j = 0; j < n; j++) {
            float s, l, r;
            env += (et - env) * ek;
            s = vb[j] * env;
            l = s * gl;
            r = s * gr;
            gl += dl;
            gr += dr;
            bufl[j] += l;
            bufr[j] += r;
            rsend[j] += (l + r) * se;
        }
        v->env = env;
        if (v->gate > 0) {
            v->gate -= (int32_t)n;
            if (v->gate <= 0) {
                v->gate = 0;
                v->env_t = 0.0f;
                v->ek = v->dk;
                v->damped = 1;
            }
        }
        v->cnt += n;
        while (v->cnt >= BLK) {
            v->cnt -= BLK;
            for (m = 0; m < v->nm; m++)
                v->lvl[m] *= v->rb[m];
        }
        while (v->nm > 1 && v->lvl[v->nm - 1] < 1.5e-4f)
            v->nm--;
        if (v->lvl[0] * fm_maxf(env, et) < 2e-4f || (et == 0.0f && env < 2e-3f))
            v->on = 0;
    }
    return voices;
}

/* ------------------------------------------------------------ plucked strings --- */
/* harp, guitar, pizzicato, the upright bass: each a loop a period long with a one-pole loss, tuned by an all-pass. The
 * pluck fills the loop with the string's shape as the finger leaves it. */
enum { PK_HARP, PK_GTR, PK_PIZZ, PK_BASS };
#define NPK 11
#define NBS 2
#define PL 1024
#define BL 2048
typedef struct {
    float *d;
    float a, ax, ay, c, g, lp;                   /* the all-pass, the loss, the loop's gain */
    float gl, gr, send, amp, lvl;
    int32_t gate;
    uint16_t w, n, mask;
    uint8_t on, kind, note, damped, grp;
} pk_t;
static pk_t pk[NPK + NBS];
static float pk_mem[NPK * PL + NBS * BL] EN_POOL;
static float shp[BL + 128] EN_POOL;
static float bs_hp, bs_lp;

static void pk_damp(pk_t *v, float t)            /* a hand on the string: silent in about 2 t */
{
    v->g = fm_minf(v->g, fm_expf(-(float)(v->n + 1) / (t * EN_SR)));
    v->damped = 1;
    v->gate = 0;
}
static void pluck(int kind, int note, float vel, int32_t gate, float pan, int grp)
{
    /*                                 harp     guitar   pizz     bass */
    static const float KL[4] = {2.6f, 4.2f, 9.0f, 7.0f};         /* how fast the highs go */
    static const float T60[4] = {4.2f, 3.2f, 0.42f, 2.6f};       /* the ring at middle C (the bass: at E1) */
    static const float BETA[4] = {0.31f, 0.22f, 0.24f, 0.21f};   /* where it is plucked */
    static const float FC[4] = {2300.0f, 1900.0f, 1500.0f, 820.0f};   /* how round the finger is */
    static const float GAIN[4] = {0.48f, 0.48f, 1.00f, 0.32f};
    static const float SEND[4] = {0.50f, 0.20f, 0.42f, 0.05f};
    pk_t *v = 0;
    int i, lo = kind == PK_BASS ? NPK : 0, hi = kind == PK_BASS ? NPK + NBS : NPK, n, k, k0, pkp;
    float low = 1e9f, f0, r, a, w, cw, sw, den, x, pd, hg, t60, len, cs, s1, s2, beta, e = 0.0f, mean = 0.0f, gl, gr;
    vel = fm_clampf(vel, 0.03f, 1.0f);
    for (i = lo; i < hi; i++)                    /* the same string again: stopped first */
        if (pk[i].on && !pk[i].damped && (kind == PK_BASS || (pk[i].kind == kind && pk[i].note == note)))
            pk_damp(&pk[i], kind == PK_BASS ? 0.03f : 0.012f);
    for (i = lo; i < hi && !v; i++)
        if (!pk[i].on)
            v = &pk[i];
    if (!v)
        for (i = lo; i < hi; i++) {
            float l = pk[i].lvl * (pk[i].damped ? 0.3f : 1.0f);
            if (l < low) {
                low = l;
                v = &pk[i];
            }
        }
    f0 = mtof((float)note);
    r = KL[kind] / f0;                           /* the loss filter: its pole, gain and delay at the note */
    a = ((2.0f * r + 1.0f) - fm_sqrtf(4.0f * r + 1.0f)) / (2.0f * r);
    w = FM_TWO_PI * f0 / EN_SR;
    cw = fm_cosf(w), sw = fm_sinf(w), den = 1.0f - a * cw;
    hg = (1.0f - a) / fm_sqrtf(1.0f - 2.0f * a * cw + a * a);
    x = a * sw / den;
    pd = (x - x * x * x * (1.0f / 3.0f) + x * x * x * x * x * 0.2f) / w;
    t60 = kind == PK_BASS ? T60[3] * fm_exp2f(-((float)note - 28.0f) * (1.0f / 30.0f))
                          : T60[kind] * fm_exp2f(-((float)note - 60.0f) * (1.0f / 20.0f));
    t60 = fm_clampf(t60, 0.2f, 9.0f);
    len = EN_SR / f0 - pd;
    n = (int)(len - 0.35f);
    if (n > (kind == PK_BASS ? BL : PL) - 4)
        n = (kind == PK_BASS ? BL : PL) - 4;
    if (n < 4)
        n = 4;
    len -= (float)n;                             /* .35 to 1.35 samples: the all-pass's share, right at the note */
    x = (1.0f - len) * 0.5f * w, r = (1.0f + len) * 0.5f * w;
    v->a = fm_clampf((x - x * x * x * (1.0f / 6.0f)) / fm_sinf(r), -0.3f, 0.6f);
    v->c = 1.0f - a;
    v->g = fm_expf(-6.9078f / (t60 * f0)) / hg;
    v->n = (uint16_t)n;
    v->lp = v->ax = v->ay = 0.0f;
    v->w = 0;
    /* the string as the finger leaves it: two slopes, heard at the bridge as a pulse, rounded. It is written from where
     * the wave crosses nothing, with the loop's filters already running, so neither the start nor the seam ticks */
    beta = BETA[kind] + 0.015f * frand();
    cs = onepole(FC[kind] * (0.6f + 0.8f * vel));
    s1 = s2 = -beta;
    len = EN_SR / f0;
    pkp = kind == PK_GTR ? (int)(0.22f * (float)n) : kind == PK_BASS ? (int)(0.30f * (float)n) : 0;
    for (k = 0, k0 = -1; k < n + (k0 < 0 ? 0 : k0); k++) {
        float y = fm_clampf(beta * len - (float)k, 0.0f, 1.0f) + fm_clampf((float)(k + 1) - len, 0.0f, 1.0f);
        s1 += (y - beta + 0.05f * vel * noise() - s1) * cs;
        s2 += (s1 - s2) * cs;
        shp[k] = s2;
        if (k < n) {                             /* (a guitar's pickup sits under the string) */
            y = s2 - (pkp ? 0.55f * (k >= pkp ? shp[k - pkp] : -beta) : 0.0f);
            mean += y;
            e += y * y;
        }
        if (k == n - 1) {
            mean /= (float)n;
            e = 1.0f / (fm_sqrtf(fm_maxf(e / (float)n - mean * mean, 1e-9f)));
            for (k0 = 0; k0 < 120 && k0 < n - 1 && shp[k0] - (pkp ? 0.55f * (k0 >= pkp ? shp[k0 - pkp] : -beta) : 0.0f) < mean; k0++)
                ;
        }
    }
    v->lp = ((pkp ? -0.45f * beta : -beta) - mean) * e;
    v->ax = v->ay = v->lp * v->g;
    for (k = 0; k < n + k0; k++) {
        float y = (shp[k] - (pkp ? 0.55f * (k >= pkp ? shp[k - pkp] : -beta) : 0.0f) - mean) * e;
        if (k >= k0) {
            v->d[k - k0] = y;
        } else {
            v->lp += (y - v->lp) * v->c;
            x = v->lp * v->g;
            v->ay = v->a * (x - v->ay) + v->ax;
            v->ax = x;
        }
    }
    v->w = (uint16_t)n;
    v->mask = (uint16_t)((kind == PK_BASS ? BL : PL) - 1);
    a = (0.08f + 0.92f * fm_powf(vel, 1.4f)) * GAIN[kind];
    if (kind != PK_BASS)
        a *= fm_clampf(1.0f + (64.0f - (float)note) * 0.011f, 0.6f, 1.25f);
    pan_set(pan, &gl, &gr);
    v->amp = a * 0.34f;
    v->gl = v->amp * gl;
    v->gr = v->amp * gr;
    v->send = SEND[kind];
    v->lvl = a;
    v->gate = gate;
    v->kind = (uint8_t)kind;
    v->note = (uint8_t)note;
    v->grp = (uint8_t)grp;
    v->damped = 0;
    v->on = 1;
    en_notes_played++;
}
static int render_plucks(uint32_t n)
{
    int i, voices = 0;
    uint32_t j;
    float ah = onepole(34.0f), al = onepole(1500.0f);
    for (i = 0; i < NPK + NBS; i++) {
        pk_t *v = &pk[i];
        float *d = v->d, a, ax, ay, c, g, lp, gl, gr, m = 0.0f, lv, se;
        uint16_t w, r, mask;
        if (!v->on)
            continue;
        voices++;
        a = v->a, ax = v->ax, ay = v->ay, c = v->c, g = v->g, lp = v->lp;
        mask = v->mask, w = v->w, r = (uint16_t)((w - v->n) & mask);
        lv = mixg[v->grp] * fade;
        gl = v->gl * lv, gr = v->gr * lv, se = v->send * 0.5f;
        if (i < NPK) {
            for (j = 0; j < n; j++) {
                float y = d[r], x;
                r = (uint16_t)((r + 1u) & mask);
                lp += (y - lp) * c;
                x = lp * g;
                ay = a * (x - ay) + ax;
                ax = x;
                d[w] = ay;
                w = (uint16_t)((w + 1u) & mask);
                x = y * gl;
                bufl[j] += x;
                rsend[j] += x * se;
                x = y * gr;
                bufr[j] += x;
                rsend[j] += x * se;
                y = fm_fabsf(y);
                m = y > m ? y : m;
            }
        } else {                                 /* the bass: through its own body */
            for (j = 0; j < n; j++) {
                float y = d[r], x;
                r = (uint16_t)((r + 1u) & mask);
                lp += (y - lp) * c;
                x = lp * g;
                ay = a * (x - ay) + ax;
                ax = x;
                d[w] = ay;
                w = (uint16_t)((w + 1u) & mask);
                m = fm_maxf(m, fm_fabsf(y));
                y *= gl;
                bs_hp += (y - bs_hp) * ah;
                y -= bs_hp;
                bs_lp += (y - bs_lp) * al;
                x = y * 0.45f + bs_lp * 0.75f;
                bufl[j] += x;
                bufr[j] += x;
                rsend[j] += x * se;
            }
        }
        v->w = w;
        v->ax = fm_flush(ax), v->ay = fm_flush(ay), v->lp = fm_flush(lp);
        v->lvl = m * v->amp * 3.0f;
        if (v->gate > 0) {
            v->gate -= (int32_t)n;
            if (v->gate <= 0)
                pk_damp(v, v->kind == PK_BASS ? 0.07f : 0.06f);
        }
        if (m * v->amp < 1.2e-4f)
            v->on = 0;
    }
    bs_hp = fm_flush(bs_hp), bs_lp = fm_flush(bs_lp);
    return voices;
}

/* ------------------------------------------------- the strings and the choir --- */
/* five desks of muted strings, high to low from left to right, three players each, and four pairs of singers. A desk
 * plays one line: it slides to its next note, its players' vibratos their own. All at half the rate. */
#define WN 512
#define STB 4                                    /* the strings' tables, an octave each */
#define CHB 7                                    /* the choir's, four semitones each: its vowel stays where it is */
static int16_t WT[STB + CHB][WN + 1] EN_POOL;
#define WSCALE (1.0f / 12000.0f)
static inline __attribute__((always_inline)) float wt(const int16_t *t, float ph)
{
    float x = ph * (float)WN;
    int32_t i = (int32_t)x;
    float a = (float)t[i];
    return a + ((float)t[i + 1] - a) * (x - (float)i);
}
static float bump(float hz, float f, float bw)
{
    float x = (hz - f) / bw;
    return fm_expf(-x * x);
}
static void waves_init(void)
{
    static float acc[WN];
    int b, n, i;
    for (b = 0; b < STB + CHB; b++) {
        int cho = b >= STB, nh = cho ? 40 : 40 >> b;
        float f0 = cho ? mtof(53.0f + 4.0f * (float)(b - STB)) : 175.0f * (float)(1 << b), e = 0.0f, k;
        if (cho)
            nh = (int)(5200.0f / f0);
        for (i = 0; i < WN; i++)
            acc[i] = 0.0f;
        for (n = 1; n <= nh; n++) {
            float hz = f0 * (float)n, a;
            if (cho)                             /* "ooh" on the way to "ah" */
                a = (0.05f + bump(hz, 480.0f, 260.0f) + 0.50f * bump(hz, 920.0f, 260.0f) + 0.10f * bump(hz, 2600.0f, 420.0f) +
                     0.045f * bump(hz, 3300.0f, 500.0f)) * fm_powf((float)n, -0.25f);
            else                                 /* a bowed string, and a fiddle's body */
                a = (0.75f + 0.5f * bump(hz, 480.0f, 160.0f) + 0.45f * bump(hz, 1150.0f, 350.0f) + 0.35f * bump(hz, 2700.0f, 700.0f)) *
                    fm_powf((float)n, -1.05f);
            a *= 1.0f - 0.35f * (float)n / (float)nh;
            e += a * a * 0.5f;
            for (i = 0; i < WN; i++)             /* (the partials' starts spread: a lower peak for the same sound) */
                acc[i] += a * SINT[(i * n * (SN / WN) + n * n * 37) & (SN - 1)];
        }
        k = 0.5f / fm_sqrtf(e) * 12000.0f;
        for (i = 0; i < WN; i++)
            WT[b][i] = (int16_t)fm_clampf(acc[i] * k, -32000.0f, 32000.0f);
        WT[b][WN] = WT[b][0];
    }
}
#define NSEAT 9
#define CH0 5                                    /* the choir's first */
typedef struct {
    float ph[3], vp[3];
    float cur, tgt, gk;
    float env, env_t, ek, rk, lvl, lvl_t, lk;    /* the bow; and the swell on a long note */
    float xf, age;
    const int16_t *t, *t0;                       /* the table, and the one it comes from */
    int32_t gate;
    uint8_t on, note;
} seat_t;
static seat_t seat[NSEAT];
static const float SEAT_PAN[NSEAT] = {-0.62f, -0.34f, 0.10f, 0.45f, 0.66f, -0.50f, 0.50f, -0.20f, 0.22f};
static float sec_g[2];                           /* how loud the section is asked to be, strings and choir */
static const int16_t *table_for(int s, int note)
{
    int b;
    if (s < CH0) {
        b = note < 59 ? 0 : note < 71 ? 1 : note < 83 ? 2 : 3;
    } else {
        b = (note - 51) / 4;
        b = STB + (b < 0 || note < 51 ? 0 : b > CHB - 1 ? CHB - 1 : b);
    }
    return WT[b];
}
/* a desk's next note. slide: seconds; swell: how much louder it grows */
static void seat_on(int s, int note, float vel, int32_t gate, float att, float slide, float swell)
{
    seat_t *v = &seat[s];
    const int16_t *t = table_for(s, note);
    int leg = v->on && v->env > 0.15f && v->env_t > 0.0f, k;
    if (!v->on) {
        for (k = 0; k < 3; k++) {
            v->ph[k] = frand();
            v->vp[k] = frand();
        }
        v->env = 0.0f;
        v->t = t;
        v->xf = 1.0f;
    } else if (t != v->t) {
        v->t0 = v->t;
        v->t = t;
        v->xf = 0.0f;
    }
    if (!leg) {
        v->cur = (float)note - (v->on ? 0.0f : 0.25f);
        v->gk = 1.0f - fm_expf(-(float)SUB / (0.045f * HSR));
    } else {
        v->gk = 1.0f - fm_expf(-(float)SUB / (slide * 0.5f * HSR));
        if (v->note != note)
            v->env *= 0.80f;                     /* the bow turns */
    }
    if (!leg || v->note != note)
        v->age = 0.0f;
    v->tgt = (float)note;
    v->note = (uint8_t)note;
    v->env_t = 1.0f;
    v->ek = 1.0f - fm_expf(-(float)SUB / (att * 0.5f * HSR));
    v->rk = 1.0f - fm_expf(-(float)SUB / ((s < CH0 ? 0.085f : 0.15f) * HSR));
    v->lvl = leg ? v->lvl : vel;
    v->lvl_t = vel * (1.0f + swell);
    v->lk = 1.0f - fm_expf(-(float)SUB / (0.7f * HSR));
    v->gate = gate >> 1;
    v->on = 1;
}
static float hb[4][HBLK];                        /* strings left, right, choir left, right */
static float mu_s[4], mu_h[2], ch_l[2], ch_h[2];
static float pad_l, pad_r, pad_l2, pad_r2, pad_s, pad_s2;
static int pad_ph;
static void render_sections(uint32_t nf)
{
    uint32_t j, j0, n = (nf + 1u - (uint32_t)pad_ph) / 2u;   /* (how many of its samples this block needs) */
    int s, any[2] = {0, 0};
    float lv[2], vibs = 0.16f + 0.10f * pf(P_VIBRATO), str = 0.0f, cho = 0.0f;
    if (!n) {                                    /* one frame, between two of its samples */
        bufl[0] += 0.5f * (pad_l2 + pad_l);
        bufr[0] += 0.5f * (pad_r2 + pad_r);
        rsend[0] += 0.5f * (pad_s2 + pad_s);
        pad_ph = 0;
        return;
    }
    for (j = 0; j < n; j++)
        hb[0][j] = hb[1][j] = hb[2][j] = hb[3][j] = 0.0f;
    lv[0] = 0.034f * mixg[GR_STR] * fade * sec_g[0];
    lv[1] = 0.047f * mixg[GR_STR] * fade * sec_g[1] * (pf(P_CHOIR) * 1.5f + 0.25f) * (par[P_CHOIR] ? 1.0f : 0.0f);
    for (s = 0; s < NSEAT; s++) {
        static const float DET[3] = {-0.045f, 0.052f, 0.006f};
        static const float VR[3] = {5.2f, 5.75f, 5.45f};
        seat_t *v = &seat[s];
        int c = s >= CH0, np = c ? 2 : 3, k;
        float *ol = hb[c * 2], *orr = hb[c * 2 + 1], gl, gr, pan;
        if (!v->on)
            continue;
        any[c] = 1;
        pan = fm_clampf(SEAT_PAN[s] * (0.35f + 0.65f * pf(P_STEREO)), -1.0f, 1.0f) * 0.8f;
        gl = (1.0f - pan) * WSCALE * lv[c];
        gr = (1.0f + pan) * WSCALE * lv[c];
        for (j0 = 0; j0 < n; j0 += SUB) {
            uint32_t m = n - j0 < SUB ? n - j0 : SUB;
            float fr = (float)m * (1.0f / (float)SUB), inc[3], e0 = v->env * v->lvl, e1, de, vb_, rm = 1.0f / (float)m;
            float p0 = v->ph[0], p1 = v->ph[1], p2 = v->ph[2];
            const int16_t *t = v->t;
            v->cur += (v->tgt - v->cur) * v->gk * fr;
            v->env += (v->env_t - v->env) * (v->env_t > 0.0f ? v->ek : v->rk) * fr;
            v->lvl += (v->lvl_t - v->lvl) * v->lk * fr;
            v->age += (float)m * (1.0f / HSR);
            vb_ = fm_clampf((v->age - (c ? 0.30f : 0.10f)) * 3.0f, 0.15f, 1.0f) * vibs * (c ? 0.9f : 1.0f);
            for (k = 0; k < np; k++) {
                v->vp[k] = wrap1(v->vp[k] + (VR[k] + 0.13f * (float)s) * (float)m * (1.0f / HSR));
                inc[k] = mtof(v->cur + DET[k] * (c ? 1.3f : 1.0f) + vb_ * sn(v->vp[k])) * (1.0f / HSR);
            }
            e1 = v->env * v->lvl;
            de = (e1 - e0) * rm;
            if (v->xf < 1.0f) {                  /* from the old table to the new */
                const int16_t *t0 = v->t0;
                float x = v->xf, dx = 1.0f / 220.0f;
                for (j = j0; j < j0 + m; j++) {
                    float a = wt(t, p0) * x + wt(t0, p0) * (1.0f - x), b = wt(t, p1) * x + wt(t0, p1) * (1.0f - x), d = 0.0f;
                    if (np > 2) {
                        d = wt(t, p2) * x + wt(t0, p2) * (1.0f - x);
                        p2 = wrap1(p2 + inc[2]);
                    }
                    p0 = wrap1(p0 + inc[0]);
                    p1 = wrap1(p1 + inc[1]);
                    x = fm_minf(x + dx, 1.0f);
                    e0 += de;
                    d *= 0.75f;
                    ol[j] += (a + 0.45f * b + d) * e0 * gl;
                    orr[j] += (b + 0.45f * a + d) * e0 * gr;
                }
                v->xf = x;
            } else if (np > 2) {
                for (j = j0; j < j0 + m; j++) {
                    float a = wt(t, p0), b = wt(t, p1), d = wt(t, p2) * 0.75f;
                    p0 = wrap1(p0 + inc[0]);
                    p1 = wrap1(p1 + inc[1]);
                    p2 = wrap1(p2 + inc[2]);
                    e0 += de;
                    ol[j] += (a + 0.45f * b + d) * e0 * gl;
                    orr[j] += (b + 0.45f * a + d) * e0 * gr;
                }
            } else {
                for (j = j0; j < j0 + m; j++) {
                    float a = wt(t, p0), b = wt(t, p1);
                    p0 = wrap1(p0 + inc[0]);
                    p1 = wrap1(p1 + inc[1]);
                    e0 += de;
                    ol[j] += (a + 0.45f * b) * e0 * gl;
                    orr[j] += (b + 0.45f * a) * e0 * gr;
                }
            }
            v->ph[0] = p0, v->ph[1] = p1, v->ph[2] = p2;
            if (v->gate > 0) {
                v->gate -= (int32_t)m;
                if (v->gate <= 0) {
                    v->gate = 0;
                    v->env_t = 0.0f;
                }
            }
        }
        if (c)
            cho = fm_maxf(cho, v->env * v->lvl);
        else
            str = fm_maxf(str, v->env * v->lvl);
        if (v->env_t == 0.0f && v->env < 1e-3f)
            v->on = 0;
    }
    en_str_lvl = str;
    en_cho_lvl = par[P_CHOIR] ? cho : 0.0f;
    if (any[0] || fm_fabsf(mu_s[1]) + fm_fabsf(mu_s[3]) > 1e-6f) {   /* the mute: two poles; no mud under 170 */
        float fc = 850.0f * fm_exp2f(2.5f * (1.0f - pf(P_MUTE))), g = fm_tanf(FM_PI * fc / HSR), k = 1.25f, a1 = 1.0f / (1.0f + g * (g + k));
        float a2 = g * a1, a3 = g * a2, ha = 1.0f - fm_expf(-FM_TWO_PI * 170.0f / HSR), mk = 0.90f + 0.45f * pf(P_MUTE);
        int c;
        for (c = 0; c < 2; c++) {
            float s1 = mu_s[c * 2], s2 = mu_s[c * 2 + 1], h = mu_h[c], *b = hb[c];
            for (j = 0; j < n; j++) {
                float v3 = b[j] - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
                s1 = 2.0f * v1 - s1;
                s2 = 2.0f * v2 - s2;
                v2 = (v2 + 0.06f * b[j]) * mk;
                h += (v2 - h) * ha;
                b[j] = v2 - h * 0.8f;
            }
            mu_s[c * 2] = fm_flush(s1), mu_s[c * 2 + 1] = fm_flush(s2), mu_h[c] = fm_flush(h);
        }
    }
    if (any[1] || fm_fabsf(ch_l[0]) + fm_fabsf(ch_l[1]) > 1e-6f) {
        float la = 1.0f - fm_expf(-FM_TWO_PI * 3000.0f / HSR), ha = 1.0f - fm_expf(-FM_TWO_PI * 190.0f / HSR);
        int c;
        for (c = 0; c < 2; c++) {
            float l = ch_l[c], h = ch_h[c], *b = hb[2 + c];
            for (j = 0; j < n; j++) {
                l += (b[j] - l) * la;
                h += (l - h) * ha;
                b[j] = l - h;
            }
            ch_l[c] = fm_flush(l), ch_h[c] = fm_flush(h);
        }
    }
    for (j = j0 = 0; j < nf; j++) {              /* back to the full rate */
        float l, r, e;
        if (!pad_ph) {
            pad_l2 = pad_l;
            pad_r2 = pad_r;
            pad_s2 = pad_s;
            pad_l = hb[0][j0] + hb[2][j0];
            pad_r = hb[1][j0] + hb[3][j0];
            pad_s = (hb[0][j0] + hb[1][j0]) * 0.26f + (hb[2][j0] + hb[3][j0]) * 0.40f;
            j0++;
            l = pad_l2, r = pad_r2, e = pad_s2;
        } else {
            l = 0.5f * (pad_l2 + pad_l);
            r = 0.5f * (pad_r2 + pad_r);
            e = 0.5f * (pad_s2 + pad_s);
        }
        pad_ph ^= 1;
        bufl[j] += l;
        bufr[j] += r;
        rsend[j] += e;
    }
}

/* ---------------------------------------------------------- the theremin --- */
/* a hand in the air: one tone, nearly a sine, that slides everywhere it goes, its vibrato growing on a held note, and
 * the other hand on the loudness. The second is the player's. */
typedef struct {
    float ph, vp, cur, tgt, gk, env, lvl, lvl_t, age, g;
    int32_t gate;
    uint8_t on, grp, note;
} th_t;
static th_t th[2];
static void ther_on(int i, int note, float vel, int32_t gate)
{
    th_t *v = &th[i];
    int leg = v->on && v->gate != 0;
    if (!v->on)
        v->env = v->g = 0.0f, v->cur = (float)note - 0.8f;
    v->gk = 1.0f - fm_expf(-(float)SUB / ((leg ? 0.052f : 0.040f) * EN_SR));
    if (!leg)
        v->lvl = 0.55f * vel;
    v->tgt = (float)note;
    v->note = (uint8_t)note;
    v->lvl_t = vel;
    v->age = 0.0f;
    v->gate = gate;
    v->grp = i ? GR_KEYS : GR_LEAD;
    v->on = 1;
    en_notes_played++;
}
static void render_ther(uint32_t n)
{
    int i;
    for (i = 0; i < 2; i++) {
        th_t *v = &th[i];
        uint32_t j, j0;
        float lv;
        if (!v->on)
            continue;
        lv = 0.106f * mixg[v->grp] * fade;
        for (j0 = 0; j0 < n; j0 += SUB) {
            uint32_t m = n - j0 < SUB ? n - j0 : SUB;
            float fr = (float)m * (1.0f / (float)SUB), vib, inc, g0 = v->g, g1, dg, p = v->ph, h2, h3, pit;
            v->cur += (v->tgt - v->cur) * v->gk * fr;
            v->age += (float)m * (1.0f / EN_SR);
            v->vp = wrap1(v->vp + 5.7f * (float)m * (1.0f / EN_SR));
            vib = fm_clampf((v->age - 0.16f) * 2.2f, 0.12f, 1.0f) * (0.10f + 0.42f * pf(P_VIBRATO));
            pit = v->cur + vib * sn(v->vp);
            inc = mtof(pit) * (1.0f / EN_SR);
            v->env += ((v->gate ? 1.0f : 0.0f) - v->env) * (1.0f - fm_expf(-(float)m / ((v->gate ? 0.060f : 0.085f) * EN_SR)));
            v->lvl += (v->lvl_t * (1.0f + 0.16f * sn(v->vp + 0.2f) * vib) - v->lvl) * (1.0f - fm_expf(-(float)m / (0.22f * EN_SR)));
            g1 = v->env * v->lvl * lv;
            v->g = g1;
            dg = (g1 - g0) / (float)m;
            h2 = 0.20f * fm_clampf(1.7f - v->cur * (1.0f / 90.0f), 0.2f, 1.0f);
            h3 = h2 * 0.45f;
            for (j = j0; j < j0 + m; j++) {
                float s = sn(p), c2 = s * s, x = s + h2 * (1.0f - 2.0f * c2) + h3 * s * (3.0f - 4.0f * c2);
                p = wrap1(p + inc);
                g0 += dg;
                x *= g0;
                bufl[j] += x * 1.06f;
                bufr[j] += x * 0.94f;
                rsend[j] += x * 0.55f;
            }
            v->ph = p;
            if (v->gate > 0) {
                v->gate -= (int32_t)m;
                if (v->gate < 0)
                    v->gate = 0;
            }
            if (!i) {
                en_ther_pitch = pit;
                en_ther_lvl = v->env * v->lvl;
            }
        }
        if (v->gate == 0 && v->env < 1e-3f)
            v->on = 0;
    }
    if (!th[0].on)
        en_ther_lvl = 0.0f;
}

/* ---------------------------------------------------------- percussion --- */
/* skins: two modes and the hand's slap; wood and small bells: ringing partials; maracas, guiro, brushes, cymbals: one
 * hiss through a band each */
typedef struct {
    float f, r2, t1, a2, t2, bend, nz, nt, nf, gain, pan;
} skin_def_t;
enum { K_BH, K_BL, K_BS, K_BT, K_CH, K_CL, K_CS, K_CM, K_TOM, K_KICK, K_BODY, K_NSK };
static const skin_def_t SKIN[K_NSK] = {
    /* bongo high */ {436.0f, 1.72f, 0.062f, 0.34f, 0.026f, 0.10f, 0.34f, 0.0050f, 2600.0f, 0.60f, 0.52f},
    /* low */        {306.0f, 1.70f, 0.085f, 0.34f, 0.034f, 0.10f, 0.28f, 0.0055f, 2100.0f, 0.66f, 0.40f},
    /* slap */       {470.0f, 2.10f, 0.022f, 0.50f, 0.014f, 0.05f, 0.80f, 0.0130f, 3100.0f, 0.44f, 0.50f},
    /* fingertip */  {442.0f, 1.72f, 0.016f, 0.30f, 0.010f, 0.05f, 0.30f, 0.0040f, 2400.0f, 0.34f, 0.47f},
    /* conga high */ {226.0f, 1.58f, 0.120f, 0.30f, 0.040f, 0.07f, 0.16f, 0.0060f, 1500.0f, 0.70f, -0.44f},
    /* low */        {166.0f, 1.58f, 0.150f, 0.30f, 0.046f, 0.07f, 0.14f, 0.0060f, 1300.0f, 0.78f, -0.34f},
    /* slap */       {345.0f, 2.05f, 0.026f, 0.55f, 0.016f, 0.04f, 0.90f, 0.0140f, 2200.0f, 0.40f, -0.44f},
    /* heel */       {118.0f, 1.90f, 0.026f, 0.40f, 0.012f, 0.04f, 0.16f, 0.0070f, 900.0f, 0.40f, -0.42f},
    /* low tom */    {88.0f, 1.55f, 0.210f, 0.22f, 0.060f, 0.10f, 0.05f, 0.0080f, 500.0f, 0.82f, 0.18f},
    /* bass drum */  {58.0f, 1.80f, 0.105f, 0.18f, 0.030f, 0.45f, 0.05f, 0.0050f, 700.0f, 0.85f, 0.0f},
    /* snare, brushed */ {188.0f, 1.62f, 0.040f, 0.40f, 0.022f, 0.06f, 0.10f, 0.0080f, 1500.0f, 0.26f, 0.12f},
};
#define NSK 8
static struct {
    float p1, p2, i1, i2, a1, a2, d1, d2, b, bd, nz, nd, lo, bdp, f, gl, gr;
    uint8_t on;
} sk[NSK];
static int sk_i;
static void skin_on(int k, float v)
{
    const skin_def_t *d = &SKIN[k];
    int i, s = -1;
    float low = 1e9f, g = v * d->gain;
    for (i = 0; i < NSK; i++) {
        int j = (sk_i + i) % NSK;
        float l = sk[j].on ? sk[j].a1 * (sk[j].gl + sk[j].gr) : -1.0f;
        if (l < low) {
            low = l;
            s = j;
        }
    }
    sk_i = (s + 1) % NSK;
    sk[s].p1 = sk[s].p2 = 0.0f;
    sk[s].i1 = d->f / EN_SR;
    sk[s].i2 = d->f * d->r2 / EN_SR;
    sk[s].a1 = 1.0f;
    sk[s].a2 = d->a2 * (0.6f + 0.5f * v);
    sk[s].d1 = tau(d->t1 * (0.75f + 0.25f * v));
    sk[s].d2 = tau(d->t2);
    sk[s].b = d->bend * (0.5f + 0.5f * v);
    sk[s].bd = tau(0.018f);
    sk[s].nz = d->nz * (0.4f + 0.6f * v);
    sk[s].nd = tau(d->nt);
    sk[s].lo = sk[s].bdp = 0.0f;
    sk[s].f = 2.0f * fm_sinf(FM_PI * d->nf / EN_SR);
    pan_set(d->pan, &sk[s].gl, &sk[s].gr);
    sk[s].gl *= g;
    sk[s].gr *= g;
    sk[s].on = 1;
}
/* wood and bells */
#define NPG 14
static struct {
    float y1, y2, c, r2, lvl, rb, gl, gr;
    uint32_t cnt;
} pg[NPG];
static int pg_i;
static void ping(float f, float t60, float amp, float pan)
{
    float r = fm_expf(-6.9078f / (t60 * EN_SR)), w = FM_TWO_PI * f / EN_SR, s = fm_sinf(w * 0.5f);
    int i, b = pg_i;
    for (i = 0; i < NPG; i++)
        if (pg[(pg_i + i) % NPG].lvl < pg[b].lvl)
            b = (pg_i + i) % NPG;
    pg_i = (b + 1) % NPG;
    pg[b].c = 2.0f * r * (1.0f - 2.0f * s * s);
    pg[b].r2 = r * r;
    pg[b].y1 = amp * fm_sinf(w);
    pg[b].y2 = 0.0f;
    pg[b].lvl = amp;
    pg[b].rb = fm_expf(-6.9078f * (float)BLK / (t60 * EN_SR));
    pg[b].cnt = 0;
    pan_set(pan, &pg[b].gl, &pg[b].gr);
}
/* hisses */
enum { Z_SHAKE, Z_TAP, Z_HAT, Z_RIDE, Z_SWELL, Z_SWEEP, Z_GUIRO, NZ };
static struct {
    float env, tgt, ak, dk, lo, bd, f, k, gl, gr, hp;
    int32_t up;                                  /* samples it still rises */
} hz[NZ];
static struct {
    float ph, r0, r1, t, len, lo2, bd2;
} gu;                                            /* the guiro's stick: over how many ridges a second, for how long */
static void hiss(int z, float amp, float att, float dec, float fc, float pan)
{
    hz[z].tgt = amp;
    hz[z].ak = 1.0f - tau(att);
    hz[z].dk = tau(dec);
    hz[z].up = (int32_t)(att * 2.6f * EN_SR);
    hz[z].f = 2.0f * fm_sinf(FM_PI * fc / EN_SR);
    pan_set(pan, &hz[z].gl, &hz[z].gr);
}
static void perc_on(int row, int c, float v, int32_t len)
{
    switch (row) {
    case 'b':
        skin_on(c == 'B' ? K_BH : c == 'b' ? K_BL : c == 's' ? K_BS : K_BT, v);
        en_hits[c == 'b' ? HIT_BONGO_L : HIT_BONGO_H]++;
        break;
    case 'c':
        skin_on(c == 'H' ? K_CH : c == 'L' ? K_CL : c == 's' ? K_CS : K_CM, v);
        en_hits[c == 'L' || c == 'h' ? HIT_CONGA_L : HIT_CONGA_H]++;
        break;
    case 'm': skin_on(K_TOM, v); en_hits[HIT_CONGA_L]++; break;
    case 'k':
        if (c == 'h') {
            hiss(Z_HAT, 0.15f * v, 0.0008f, 0.022f, 5900.0f, 0.30f);
            en_hits[HIT_BRUSH]++;
        } else {
            skin_on(K_KICK, v);
        }
        break;
    case 's':
        hiss(Z_SHAKE, 0.155f * v, c == 'X' ? 0.006f : 0.010f, c == 'X' ? 0.030f : 0.020f, 5600.0f, 0.58f);
        en_hits[HIT_SHAKER]++;
        break;
    case 'g':                                    /* down the gourd, or back in one short scratch */
        gu.ph = gu.t = 0.0f;
        gu.len = (c == 'L' ? 0.21f : 0.055f) * EN_SR;
        gu.r0 = (c == 'L' ? 74.0f : 125.0f) / EN_SR;
        gu.r1 = (c == 'L' ? 128.0f : 150.0f) / EN_SR;
        hz[Z_GUIRO].tgt = v * (c == 'L' ? 0.17f : 0.15f);
        pan_set(-0.58f, &hz[Z_GUIRO].gl, &hz[Z_GUIRO].gr);
        en_hits[HIT_GUIRO]++;
        break;
    case 'w':
        if (c == 'c') {                          /* claves */
            ping(2480.0f, 0.13f, 0.26f * v, -0.50f);
            ping(3900.0f, 0.05f, 0.05f * v, -0.50f);
        } else {                                 /* blocks */
            float f = c == 'W' ? 905.0f : 640.0f;
            ping(f, 0.10f, 0.34f * v, 0.56f);
            ping(f * 2.57f, 0.045f, 0.11f * v, 0.56f);
        }
        en_hits[HIT_WOOD]++;
        break;
    case 'r':
        if (c == 'S') {
            skin_on(K_BODY, v);
            hiss(Z_TAP, 0.40f * v, 0.0030f, 0.055f, 3100.0f, 0.14f);
        } else {
            hiss(Z_TAP, 0.29f * v, 0.0025f, 0.030f, 3500.0f, 0.14f);
        }
        en_hits[HIT_BRUSH]++;
        break;
    case 'y':
        hiss(Z_RIDE, 0.072f * v, 0.0012f, 0.19f, 6300.0f, -0.32f);
        ping(3350.0f, 0.55f, 0.022f * v, -0.32f);
        ping(4870.0f, 0.40f, 0.018f * v, -0.32f);
        en_hits[HIT_CYMBAL]++;
        break;
    case 'f':                                    /* a finger cymbal */
        ping(2790.0f, 2.1f, 0.045f * v, -0.46f);
        ping(5230.0f, 1.5f, 0.032f * v, -0.46f);
        ping(7450.0f, 0.9f, 0.018f * v, -0.46f);
        en_hits[HIT_BELL]++;
        break;
    case 'C':                                    /* a cymbal, swelling under soft mallets */
        hiss(Z_SWELL, 0.10f * v, (float)len / EN_SR * 0.55f, 0.55f, 4600.0f, 0.24f);
        hz[Z_SWELL].up = len;
        en_hits[HIT_CYMBAL]++;
        break;
    default: break;
    }
}
static float sweep_t, sweep_ph, sweep_inc;       /* the brushes' circling: level, where, how fast */
static void render_perc(uint32_t n)
{
    uint32_t j;
    int i;
    float lv = 0.32f * mixg[GR_PERC] * fade;
    static float pl[BLK], pr[BLK];
    int any = 0;
    for (j = 0; j < n; j++)
        pl[j] = pr[j] = 0.0f;
    for (i = 0; i < NSK; i++) {
        float p1, p2, i1, i2, a1, a2, d1, d2, b, bd, nz, nd, lo, bp, f, gl, gr;
        if (!sk[i].on)
            continue;
        any = 1;
        p1 = sk[i].p1, p2 = sk[i].p2, i1 = sk[i].i1, i2 = sk[i].i2, a1 = sk[i].a1, a2 = sk[i].a2, d1 = sk[i].d1, d2 = sk[i].d2;
        b = sk[i].b, bd = sk[i].bd, nz = sk[i].nz, nd = sk[i].nd, lo = sk[i].lo, bp = sk[i].bdp, f = sk[i].f;
        gl = sk[i].gl, gr = sk[i].gr;
        for (j = 0; j < n; j++) {
            float x = sn(p1) * a1 + sn(p2) * a2, h;
            p1 = wrap1(p1 + i1 * (1.0f + b));
            p2 = wrap1(p2 + i2 * (1.0f + b));
            b *= bd;
            a1 *= d1;
            a2 *= d2;
            lo += f * bp;
            h = nzb[j] * nz - lo - 0.9f * bp;
            bp += f * h;
            nz *= nd;
            x += bp * 1.6f;
            pl[j] += x * gl;
            pr[j] += x * gr;
        }
        sk[i].p1 = p1, sk[i].p2 = p2, sk[i].a1 = a1, sk[i].a2 = a2, sk[i].b = b, sk[i].nz = nz;
        sk[i].lo = fm_flush(lo), sk[i].bdp = fm_flush(bp);
        if (a1 * (gl + gr) < 1e-4f && nz < 1e-4f)
            sk[i].on = 0;
    }
    for (i = 0; i < NPG; i++) {
        float y1, y2, c, r2, gl, gr;
        if (pg[i].lvl < 1e-4f)
            continue;
        any = 1;
        y1 = pg[i].y1, y2 = pg[i].y2, c = pg[i].c, r2 = pg[i].r2, gl = pg[i].gl, gr = pg[i].gr;
        for (j = 0; j < n; j++) {
            float y = c * y1 - r2 * y2;
            y2 = y1;
            y1 = y;
            pl[j] += y * gl;
            pr[j] += y * gr;
        }
        pg[i].y1 = y1, pg[i].y2 = y2;
        pg[i].cnt += n;
        while (pg[i].cnt >= BLK) {
            pg[i].cnt -= BLK;
            pg[i].lvl *= pg[i].rb;
        }
    }
    for (i = 0; i < Z_GUIRO; i++) {
        float e, t, ak, dk, lo, bd, f, k = i == Z_SHAKE || i == Z_HAT || i == Z_RIDE ? 0.9f : 0.75f, gl, gr;
        if (i == Z_SWEEP) {                      /* round and round on the snare, twice as loud on the far side */
            float s;
            if (sweep_t < 1e-3f && hz[i].env < 1e-4f)
                continue;
            sweep_ph = wrap1(sweep_ph + sweep_inc * (float)n);
            s = 0.5f + 0.5f * sn(sweep_ph);
            hz[i].tgt = 0.090f * sweep_t * (0.35f + 0.65f * s * s);
            hz[i].ak = onepole(9.0f);
            hz[i].up = (int32_t)n + 1;
            hz[i].f = 2.0f * fm_sinf(FM_PI * (2500.0f + 900.0f * s) / EN_SR);
            pan_set(0.14f + 0.12f * (s - 0.5f), &hz[i].gl, &hz[i].gr);
        }
        if (hz[i].env < 1e-5f && hz[i].up <= 0)
            continue;
        any = 1;
        e = hz[i].env, t = hz[i].tgt, ak = hz[i].ak, dk = hz[i].dk, lo = hz[i].lo, bd = hz[i].bd, f = hz[i].f;
        gl = hz[i].gl, gr = hz[i].gr;
        for (j = 0; j < n; j++) {
            float h;
            if (hz[i].up > 0) {
                e += (t - e) * ak;
                hz[i].up--;
            } else {
                e *= dk;
            }
            lo += f * bd;
            h = nzb[j] - lo - k * bd;
            bd += f * h;
            h = (i == Z_SHAKE || i == Z_HAT || i == Z_RIDE ? bd * 1.15f + h * 0.10f : bd) * e;
            pl[j] += h * gl;
            pr[j] += h * gr;
        }
        hz[i].env = fm_flush(e), hz[i].lo = fm_flush(lo), hz[i].bd = fm_flush(bd);
    }
    if (gu.t < gu.len || hz[Z_GUIRO].env > 1e-5f) {   /* a stick over ridges: a rasp with the gourd around it */
        float e = hz[Z_GUIRO].env, lo = hz[Z_GUIRO].lo, bd = hz[Z_GUIRO].bd, lo2 = gu.lo2, bd2 = gu.bd2;
        float f1 = 2.0f * fm_sinf(FM_PI * 2150.0f / EN_SR), f2 = 2.0f * fm_sinf(FM_PI * 4700.0f / EN_SR), t = hz[Z_GUIRO].tgt;
        float au = onepole(70.0f), ad = onepole(26.0f), il = 1.0f / fm_maxf(gu.len, 1.0f);
        any = 1;
        for (j = 0; j < n; j++) {
            float x = gu.t * il, r, h, w, y;
            if (x < 1.0f) {
                e += (t * (0.55f + 0.45f * x) - e) * au;
                gu.ph = wrap1(gu.ph + gu.r0 + (gu.r1 - gu.r0) * x);
                gu.t += 1.0f;
            } else {
                e -= e * ad;
            }
            r = 1.0f - gu.ph;                    /* each ridge: a knock that falls away before the next */
            w = (0.22f + 0.78f * r * r) * e;
            lo += f1 * bd;
            h = nzb[j] * w - lo - 0.28f * bd;
            bd += f1 * h;
            lo2 += f2 * bd2;
            h = nzb[j] * w - lo2 - 0.5f * bd2;
            bd2 += f2 * h;
            y = bd * 1.5f + bd2 * 0.45f;
            pl[j] += y * hz[Z_GUIRO].gl;
            pr[j] += y * hz[Z_GUIRO].gr;
        }
        hz[Z_GUIRO].env = fm_flush(e), hz[Z_GUIRO].lo = fm_flush(lo), hz[Z_GUIRO].bd = fm_flush(bd);
        gu.lo2 = fm_flush(lo2), gu.bd2 = fm_flush(bd2);
    }
    if (!any)
        return;
    for (j = 0; j < n; j++) {
        float l = pl[j] * lv, r = pr[j] * lv;
        bufl[j] += l;
        bufr[j] += r;
        rsend[j] += (l + r) * 0.085f;
    }
}

/* --------------------------------------------------------------- the room --- */
/* an echo chamber: a short wait, two diffusers, eight delays and a Householder mix, damped; at half the rate */
#define NL 8
static const int16_t RV_N[NL] = {563, 677, 797, 907, 1013, 1129, 1231, 1373};
#define RV_TOT (563 + 677 + 797 + 907 + 1013 + 1129 + 1231 + 1373)
#define AP0 109
#define AP1 211
#define PRE 420
static float rv_buf[RV_TOT + AP0 + AP1 + PRE] EN_POOL;
static float *rv_d[NL], *ap_d[2], *pre_d;
static const int AP_N[2] = {AP0, AP1};
static int rv_p[NL], ap_p[2], pre_p;
static float rv_lp[NL], rv_g[NL], rv_hp, sp_r, sp_l0, sp_r0;
static int rv_room = -1, sp_ph;
static float hr[HBLK], sl[HBLK], sr[HBLK];
static void render_room(uint32_t nf)
{
    uint32_t j, n = 0;
    int i, ph = sp_ph;
    float room = pf(P_ROOM), send = 0.35f + 0.75f * room, damp = 0.70f - 0.12f * room, wet = 0.34f + 0.40f * room;
    for (j = 0; j < nf; j++) {
        if (sp_ph)
            hr[n++] = 0.5f * (sp_r + rsend[j]);
        else
            sp_r = rsend[j];
        sp_ph ^= 1;
        rsend[j] = 0.0f;
    }
    if (rv_room != par[P_ROOM]) {                /* how long it rings: 0.8 to 3.6 s */
        float rt = 0.8f + 2.8f * room * room;
        rv_room = par[P_ROOM];
        for (i = 0; i < NL; i++)
            rv_g[i] = fm_expf(-6.9078f * (float)RV_N[i] / (rt * HSR));
    }
    for (j = 0; j < n; j++) {
        float in = pre_d[pre_p], x[NL], sum = 0.0f;
        pre_d[pre_p] = hr[j] * send;
        if (++pre_p >= PRE)
            pre_p = 0;
        rv_hp += (in - rv_hp) * 0.050f;          /* nothing under 175 Hz goes in */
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
        sl[j] = (x[0] - x[2] + x[4] - x[6]) * wet;
        sr[j] = (x[1] - x[3] + x[5] - x[7]) * wet;
    }
    for (i = 0; i < NL; i++)
        rv_lp[i] = fm_flush(rv_lp[i]);
    rv_hp = fm_flush(rv_hp);
    for (j = n = 0; j < nf; j++) {
        if (ph) {
            float l = sl[n], r = sr[n++];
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
#define NEV 224
enum { E_NOTE, E_PLUCK, E_SEAT, E_LIFT, E_THER, E_BASS, E_PERC, E_GLISS, E_SEC, E_SWEEP };
typedef struct {
    int32_t wait, gate;
    float vel, pan, x;                           /* x: a slide, a swell, a roll's step (samples) */
    uint16_t mask;                               /* a glissando's strings */
    uint8_t type, used, inst, grp, note, note2, left, ans;
} ev_t;
static ev_t evq[NEV];
static ev_t *ev_new(int type, int32_t wait)
{
    static ev_t none;
    int i;
    for (i = 0; i < NEV; i++)
        if (!evq[i].used) {
            evq[i] = none;
            evq[i].used = 1;
            evq[i].type = (uint8_t)type;
            evq[i].wait = wait < 0 ? 0 : wait;
            return &evq[i];
        }
    return 0;
}
static void shown(int inst, int note, float pan, int ans)   /* the tune and its answers, for the screen */
{
    int s = pan > 0.02f ? 1 : pan < -0.02f ? 0 : ans ? 1 : 0;
    en_side_note[s] = (uint8_t)note;
    en_side_inst[s] = (uint8_t)inst;
    en_side_hit[s]++;
}
static int fire(ev_t *e)                         /* 1: it comes again */
{
    switch (e->type) {
    case E_NOTE:
        mallet_on(e->inst, e->note, e->vel, e->gate, e->pan, e->grp);
        if (e->grp == GR_LEAD) {
            if (!e->left || (e->left & 3) == 0)
                shown(e->inst, e->note, e->pan, e->ans);
        } else if (e->grp == GR_RHY) {
            en_hits[HIT_COMP]++;
        }
        if (e->left) {                           /* a roll: the other mallet's turn */
            uint8_t t = e->note;
            e->note = e->note2;
            e->note2 = t;
            e->left--;
            e->wait = (int32_t)e->x;
            return 1;
        }
        break;
    case E_PLUCK:
        pluck(e->inst, e->note, e->vel, e->gate, e->pan, e->grp);
        if (e->inst == PK_HARP) {
            en_harp_n++;
            en_harp_x = e->pan;
        } else if (e->inst == PK_GTR) {
            en_hits[HIT_COMP]++;
        } else if (e->ans) {
            shown(I_PIZZ, e->note, e->pan, 1);
        }
        break;
    case E_SEAT:
        seat_on(e->inst, e->note, e->vel, e->gate, e->pan, 0.11f, e->x);
        if (e->inst < CH0) {
            en_str_note[e->inst] = e->note;
            en_nstr = 5;
            if (e->inst == 0)
                en_hits[HIT_STRINGS]++;
        } else if (e->inst == CH0) {
            en_hits[HIT_CHOIR]++;
        }
        if (e->ans)
            shown(e->inst < CH0 ? I_STRINGS : I_CHOIR, e->note, e->ans == 2 ? 1.0f : -1.0f, 0);
        break;
    case E_LIFT: {
        int s;
        for (s = e->note; s < e->note2; s++)
            seat[s].env_t = 0.0f, seat[s].gate = 0;
        break;
    }
    case E_THER:
        ther_on(0, e->note, e->vel, e->gate);
        shown(I_THEREMIN, e->note, e->pan, 0);
        break;
    case E_BASS:
        pluck(PK_BASS, e->note, e->vel, e->gate, 0.0f, GR_RHY);
        en_hits[HIT_BASS]++;
        break;
    case E_PERC: perc_on(e->inst, e->note, e->vel, e->gate); break;
    case E_SEC: sec_g[e->inst] = e->vel; break;
    case E_SWEEP:
        sweep_t = e->vel;
        sweep_inc = e->x;
        sweep_ph = 0.0f;
        break;
    case E_GLISS: {                              /* the harp: every string on the way */
        int up = e->note2 > e->note, n = e->note;
        pluck(PK_HARP, n, e->vel, 0, e->pan, GR_STR);
        en_harp_n++;
        en_harp_x = e->pan;
        do
            n += up ? 1 : -1;
        while (!(e->mask >> (n % 12) & 1) && n != e->note2);
        if (n == e->note2)
            break;
        e->note = (uint8_t)n;
        e->vel = fm_minf(e->vel * 1.03f, 0.9f);
        e->pan += (float)e->gate * 0.001f;
        e->wait = (int32_t)e->x;
        return 1;
    }
    default: break;
    }
    return 0;
}

static float bar_left;                           /* samples to the next bar */
static int gap_left, ring_left;                  /* the last chord's ringing, the break after: samples */
static int skipping;

#include "space_band.c"

/* ------------------------------------------------------------ control --- */
static void hush(void)                           /* nothing more to come; what sounds is let go */
{
    int i;
    for (i = 0; i < NEV; i++)
        evq[i].used = 0;
    for (i = 0; i < NMV; i++)
        if (mv[i].on && mv[i].grp != GR_KEYS && !mv[i].damped)
            mv[i].gate = 1;
    for (i = 0; i < NPK + NBS; i++)
        if (pk[i].on && !pk[i].damped)
            pk_damp(&pk[i], 0.12f);
    for (i = 0; i < NSEAT; i++)
        seat[i].env_t = 0.0f, seat[i].gate = 0;
    th[0].gate = 0;
    sweep_t = 0.0f;
    hz[Z_SWELL].up = 0;
}
static void quiet(void)
{
    int i;
    hush();
    for (i = 0; i < NMV; i++)
        mv[i].on = 0;
    for (i = 0; i < NPK + NBS; i++)
        pk[i].on = 0;
    for (i = 0; i < NSEAT; i++)
        seat[i].on = 0, seat[i].env = 0.0f;
    for (i = 0; i < NSK; i++)
        sk[i].on = 0;
    for (i = 0; i < NPG; i++)
        pg[i].lvl = 0.0f;
    for (i = 0; i < NZ; i++)
        hz[i].env = 0.0f, hz[i].up = 0;
    gu.t = gu.len = 0.0f;
    th[0].on = th[1].on = 0;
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
static void key_on(int note, int vel)
{
    static const uint8_t KI[4] = {I_VIBES, I_MARIMBA, I_CELESTA, I_PIANO};
    float v = (float)vel * (0.85f / 127.0f);
    if (par[P_KEYS] == 4) {
        ther_on(1, note, v, -1);
    } else {
        int k = KI[par[P_KEYS] & 3];
        mallet_on(k, k == I_CELESTA ? note + 12 : note, v, -1, 0.0f, GR_KEYS);
    }
}
static void key_off(int note)
{
    mallet_off_player(note);
    mallet_off_player(note + 12);
    if (th[1].on && th[1].note == note)
        th[1].gate = 0;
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
                fade_rate = 1.0f / (0.9f * EN_SR);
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
            if (b > 0)
                key_on(a, b);
            else
                key_off(a);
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
    pre_d = p;
    pre_p = 0;
    for (i = 0; i < NA(rv_buf); i++)
        rv_buf[i] = 0.0f;
    for (i = 0; i < NPK; i++)
        pk[i].d = pk_mem + i * PL;
    for (i = 0; i < NBS; i++)
        pk[NPK + i].d = pk_mem + NPK * PL + i * BL;
    for (i = 0; i < 4; i++)
        mu_s[i] = 0.0f;
    for (i = 0; i < 2; i++)
        mu_h[i] = ch_l[i] = ch_h[i] = 0.0f;
    pad_l = pad_r = pad_l2 = pad_r2 = pad_s = pad_s2 = 0.0f;
    bs_hp = bs_lp = rv_hp = 0.0f;
    sec_g[0] = sec_g[1] = 1.0f;
    rv_room = -1;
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
static float hp_l, hp_r, lev, ms_l, ms_r, pr_l, pr_r;
static float vu_acc_l, vu_acc_r;
static uint32_t vu_n;

static void render_bus(int32_t *out, uint32_t n, float gain)
{
    uint32_t j;
    float warm = pf(P_WARMTH), dr = 1.0f + 2.0f * warm * warm, idr = (1.0f / dr) * (1.0f + 0.25f * warm);
    float lv_rel = tau(0.6f), lv_att = 1.0f - tau(0.004f), hp_a = onepole(28.0f);
    float ta = fm_clampf(onepole(fm_clampf(15500.0f * (1.1f - 0.60f * warm), 2500.0f, 19000.0f)), 0.05f, 1.0f);
    float pr_a = onepole(1900.0f), pr = 1.05f * (1.0f - 0.55f * warm);
    for (j = 0; j < n; j++) {
        float l = bufl[j], r = bufr[j], x, vol;
        fade = fade < fade_t ? fm_minf(fade + fade_rate, fade_t) : fm_maxf(fade - fade_rate, fade_t);
        hp_l += (l - hp_l) * hp_a;
        hp_r += (r - hp_r) * hp_a;
        l -= hp_l;
        r -= hp_r;
        pr_l += (l - pr_l) * pr_a;               /* the hi-fi part: a lift above 2 kHz, less of it with Warmth */
        pr_r += (r - pr_r) * pr_a;
        l += (l - pr_l) * pr;
        r += (r - pr_r) * pr;
        l = softclip(l * dr) * idr;              /* Warmth: a gentle push, the very top softened */
        r = softclip(r * dr) * idr;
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
    }
    hp_l = fm_flush(hp_l), hp_r = fm_flush(hp_r), pr_l = fm_flush(pr_l), pr_r = fm_flush(pr_r), ms_l = fm_flush(ms_l), ms_r = fm_flush(ms_r);
}

static void clock_ms(uint32_t k)
{
    ms_rem += k * 1000u;
    en_now_ms += ms_rem / 44100u;
    ms_rem %= 44100u;
}

#define SLOP 16                                  /* an event this close is now (a third of a millisecond) */
void en_render(int32_t *out, uint32_t n, uint32_t gain_q12)
{
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 1.9f;
    drain();
    while (n) {
        uint32_t k = n > BLK ? BLK : n, j;
        int i, seq = 0, voices;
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
                gap_left = (int)(EN_SR * 0.7f);
            } else if (en_phase == PH_END && ring_left > 0) {
                if (ring_left <= (int)k) {       /* the last chord has rung: hands off, the gap */
                    hush();
                    ring_left = 0;
                    en_phase = PH_GAP;
                    en_section = S_GAP;
                    gap_left = (int)(EN_SR * (1.5f + 1.2f * frand()));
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
                while (evq[i].used && evq[i].wait < SLOP)
                    evq[i].used = (uint8_t)fire(&evq[i]);
                if (evq[i].used && (uint32_t)evq[i].wait < k)
                    k = (uint32_t)evq[i].wait;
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
        clock_ms(k);
        if (en_playing && en_phase != PH_GAP)    /* the piece's time: held while resting */
            en_track_ms = en_now_ms - pstart;
        else
            pstart = en_now_ms - en_track_ms;
        for (i = 0; i < 4; i++) {
            float t = en_mix_gain(par[P_LEAD + i]);
            mixg[i] += (t - mixg[i]) * fm_minf((float)k * (1.0f / 900.0f), 1.0f);
            if (t == 0.0f && mixg[i] < 1e-4f)
                mixg[i] = 0.0f;
        }
        for (j = 0; j < k; j++) {
            bufl[j] = bufr[j] = 0.0f;
            nzb[j] = noise();
        }
        voices = render_mallets(k);
        voices += render_plucks(k);
        render_sections(k);
        render_ther(k);
        render_perc(k);
        render_room(k);
        render_bus(out, k, gain);
        en_voices = (uint8_t)voices;
        vu_n += k;
        if (vu_n >= 2048u) {
            float l = fm_sqrtf(vu_acc_l / (float)vu_n), r = fm_sqrtf(vu_acc_r / (float)vu_n);
            en_vu_l = en_vu_l + (fm_minf(l * 5.0f, 1.2f) - en_vu_l) * 0.45f;
            en_vu_r = en_vu_r + (fm_minf(r * 5.0f, 1.2f) - en_vu_r) * 0.45f;
            vu_acc_l = vu_acc_r = 0.0f;
            vu_n = 0;
        }
        out += 2 * k;
        n -= k;
    }
}

#ifdef EN_HOST
/* one sound alone: a struck bar, the piano, a plucked string (100 + PK_*), a desk (200), a singer (201), the theremin,
 * a stroke on the percussion (its row and letter: 300 + row, note the letter) */
void en_solo_voice(int inst, int note, float vel, float sec)
{
    int32_t gate = (int32_t)(sec * EN_SR);
    drain();
    if (inst >= 300) {
        perc_on(inst - 300, note, vel, gate);
    } else if (inst >= 200) {
        seat_on(inst == 200 ? 0 : CH0, note, vel, gate, 0.12f, 0.1f, 0.1f);
        if (inst == 200)
            seat_on(1, note, vel, gate, 0.12f, 0.1f, 0.1f);
        else
            seat_on(CH0 + 1, note, vel, gate, 0.12f, 0.1f, 0.1f);
    } else if (inst >= 100) {
        pluck(inst - 100, note, vel, gate, 0.0f, inst == 103 ? GR_RHY : GR_STR);
    } else if (inst == I_THEREMIN) {
        ther_on(0, note, vel, gate);
    } else {
        mallet_on(inst, note, vel, gate, 0.0f, GR_LEAD);
    }
}
#endif
