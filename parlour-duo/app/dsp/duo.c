/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * PARLOUR DUO: ashtonwallen, 2026 */
/* The instrument (duo.h): the voices, the room, the bus, the commands; the composer is duo_comp.c, included at the
 * end (one compilation unit, -O2). The command queue and the render's shape are AMB-1's; the piano is FELT PIANO's.
 */
#include "duo.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Tempo", 36, 110, 60},   {"Density", 0, 100, 50}, {"Trade", 0, 100, 50},  {"Space", 0, 100, 50},
    {"Vibrato", 0, 100, 55},  {"Bow", 0, 100, 45},     {"Slides", 0, 100, 45}, {"Swell", 0, 100, 55},
    {"Rubato", 0, 100, 50},   {"Tone", 0, 100, 45},    {"Length", 0, 4, 1},
    {"Cello", 0, 100, 70},    {"Piano", 0, 100, 70},   {"Bass", 0, 100, 70},   {"Room", 0, 100, 70},
};
const en_param_t *en_param_info(int i) { return (i >= 0 && i < P_NPARAMS) ? &PARAMS[i] : &PARAMS[0]; }
static const uint8_t LEN_MIN[5] = {2, 3, 4, 6, 8};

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

/* a mix level: off at 0, 1 (as designed) at 70, +6 dB at 100: (v / 70) squared */
float en_mix_gain(int v)
{
    float x = (float)(v < 0 ? 0 : v > 100 ? 100 : v) * (1.0f / 70.0f);
    return x * x;
}

void en_param_text(int i, int v, char *buf)
{
    if (i == P_LENGTH) {
        put_s(put_u(buf, LEN_MIN[v < 0 ? 0 : v > 4 ? 4 : v]), " min");
    } else if (i >= P_MCELLO && i <= P_MROOM) {    /* the mix in dB: 40 log10(v / 70) */
        float db;
        int d;
        if (v <= 0) {
            put_s(buf, "Off");
            return;
        }
        db = 40.0f * 0.30103f * fm_log2f((float)v * (1.0f / 70.0f));
        d = (int)(db < 0.0f ? db - 0.5f : db + 0.5f);
        if (d > 0)
            *buf++ = '+';
        else if (d < 0)
            *buf++ = '-', d = -d;
        put_s(put_u(buf, (uint32_t)d), " dB");
    } else {
        put_u(buf, (uint32_t)(v < 0 ? 0 : v));
    }
}

/* -------------------------------------------------------------- modes --- */
enum { M_ION, M_DOR, M_LYD, M_AEO, M_MIX, M_NM };
static const int8_t MODE_ST[M_NM][7] = {
    {0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 9, 10}, {0, 2, 4, 6, 7, 9, 11}, {0, 2, 3, 5, 7, 8, 10}, {0, 2, 4, 5, 7, 9, 10},
};
static const char *const MODE_NAME[M_NM] = {"major", "Dorian", "Lydian", "minor", "Mixolydian"};
const char *en_mode_name(int m) { return MODE_NAME[(unsigned)m < M_NM ? m : 0]; }
static const char *const IDIOM_NAME[ID_N] = {"Elegy", "Romance", "Folk Song", "Sarabande", "Berceuse"};
const char *en_idiom_name(int id) { return IDIOM_NAME[(unsigned)id < ID_N ? id : 0]; }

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
volatile uint8_t en_playing, en_phase, en_repeat_on, en_key, en_mode, en_idiom, en_meter = 4, en_compound, en_bpm = 60;
volatile uint8_t en_lead, en_cello_job;
volatile uint32_t en_track_no, en_track_seed, en_seed_base = 0x4455454Fu, en_track_ms, en_track_len_ms;
volatile uint16_t en_chord_pcs;
volatile uint8_t en_chord_root, en_pedal, en_voices;
volatile float en_vu_l, en_vu_r, en_bow_x;
volatile uint32_t en_now_ms, en_notes_played, en_cello_notes, en_tracks_played;
volatile en_logn_t EN_LOG[EN_NLOG];
volatile uint32_t en_log_w;
volatile en_clog_t EN_CLOG[EN_NCLOG];
volatile uint32_t en_clog_w;
volatile uint32_t EN_PED[EN_NPED];
volatile uint32_t en_ped_w;
#ifdef EN_HOST
void (*en_dbg_note)(int bar, int tick, int note, float vel, int role, int dur_ticks);
void (*en_dbg_chord)(int bar, int tick, int root_pc, uint16_t pcs);
void (*en_dbg_phrase)(int bar, int lead, int job, int what);
#endif

static int16_t par[P_NPARAMS];
static int style_i;
static uint32_t rng = 0x9E3779B9u, nrng = 0x2545F491u, trng = 1u;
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

/* the mix: the four parts' gains, glided toward the knobs a block at a time */
enum { MX_CELLO, MX_PIANO, MX_BASS, MX_ROOM, MX_N };
static float mx[MX_N];
#define PIANO_G 1.7f                           /* the balance: the piano under the cello, about 7 dB in rms */
#define CELLO_G 0.8f
static int mix_of(int role)                      /* a note's part on the Mix page */
{
    return role == R_BASS || role == R_CBASS || role == R_PIZZ ? MX_BASS
         : role == R_CMEL || role == R_PLAYER ? MX_CELLO : MX_PIANO;
}

/* --------------------------------------------------------------- piano --- */
/* a note: up to NM partials, each a two-pole resonator ringing down from a sine's start (y = c y1 - r2 y2). The
 * lowest two partials are doubled, a hair apart and the second slower: the unison strings' beat and the long
 * "aftersound". The voice's envelope is the hammer's felt (a soft rise) and the damper (a fall) */
#define NV 12
#define NM 8
#define BLK 256
typedef struct {
    float y1[NM], y2[NM], c[NM], r2[NM], lvl[NM], rb[NM];
    float env, env_t, env_k, gl, gr;
    float damp_k;                                /* the damper's rate (per sample, toward 0) */
    int32_t gate;                                /* samples the key is held; 0 up */
    uint32_t log, age, cnt;
    uint8_t nm, note, on, nodamp, damped, mixr;
} pv_t;
static pv_t pv[NV];
static uint32_t pv_clock;
static int ped;                                  /* the sustain pedal down */
static float vb[BLK];

static void log_off(pv_t *v)
{
    if (en_log_w - v->log <= EN_NLOG && EN_LOG[v->log % EN_NLOG].off == 0u)
        EN_LOG[v->log % EN_NLOG].off = en_now_ms ? en_now_ms : 1u;
}
static void damp(pv_t *v, float k)
{
    v->env_t = 0.0f;
    v->env_k = k;
    if (!v->damped)
        log_off(v);
    v->damped = 1;
}
static uint32_t log_note(int note, float vel, float tau_s, int who)   /* a note into the screen's log */
{
    volatile en_logn_t *l = &EN_LOG[en_log_w % EN_NLOG];
    uint32_t w = en_log_w;
    l->on = en_now_ms ? en_now_ms : 1u;
    l->off = 0u;
    l->tau = (uint16_t)fm_minf(tau_s * 1000.0f, 60000.0f);
    l->note = (uint8_t)note;
    l->vel = (uint8_t)(vel * 127.0f);
    l->who = (uint8_t)who;
    BARRIER();
    en_log_w = w + 1u;
    return w;
}

/* the mechanics: the hammer's knock, the key's and the dampers' noise, the pedal's thump */
static struct {
    float kamp, kph, kinc, kdec, namp, ndec, nlp, na, pan;
} mech;
static void knock(float amp, float hz, float dec_s, float namp, float ndec_s, float nfc)
{
    mech.kamp += amp * 0.3f;
    mech.kinc = hz / EN_SR;
    mech.kdec = tau(dec_s);
    mech.namp += namp * 0.3f;
    mech.ndec = tau(ndec_s);
    mech.na = onepole(nfc);
}
static float felt_now(void) { return 0.75f - 0.6f * pf(P_TONE); }   /* Tone: the hammers' felt, soft to bright */

static void key_on(int note, float vel, int32_t gate, int role)
{
    pv_t *v = 0;
    int i, m, nm;
    float f0, b, t1, fc, a, felt = felt_now(), lowest = 1e9f, uni;
    static const uint8_t PN[NM] = {1, 1, 2, 2, 3, 4, 5, 6};
    while (note < 21)
        note += 12;
    while (note > 103)
        note -= 12;
    vel = fm_clampf(vel, 0.02f, 1.0f);
    for (i = 0; i < NV; i++)                     /* the same string struck again: the old sound let go, quickly */
        if (pv[i].on && pv[i].note == note && !pv[i].damped)
            damp(&pv[i], 1.0f - tau(0.04f));
    for (i = 0; i < NV; i++)                     /* a free voice, else the quietest (released ones first) */
        if (!pv[i].on) {
            v = &pv[i];
            break;
        }
    if (!v)
        for (i = 0; i < NV; i++) {
            float l = pv[i].lvl[0] * pv[i].env * (pv[i].gate == 0 ? 0.5f : 1.0f);
            if (l < lowest) {
                lowest = l;
                v = &pv[i];
            }
        }
    if (v->on && !v->damped)
        log_off(v);
    uni = 0.006f + 0.012f * frand();             /* the unison's spread, semitones */
    f0 = mtof((float)note);
    b = fm_clampf(2.5e-4f * fm_exp2f(((float)note - 60.0f) * (1.0f / 14.0f)), 6e-5f, 5e-3f);
    t1 = fm_clampf(15.0f * fm_exp2f(-((float)note - 33.0f) * (1.0f / 17.0f)), 0.9f, 16.0f) * (1.0f - 0.2f * felt);
    fc = (850.0f + 3400.0f * (1.0f - felt)) * (0.4f + 0.6f * vel);
    fc = fm_maxf(fc, f0 * 2.3f);
    a = 0.03f + 0.97f * fm_powf(vel, 1.7f);
    nm = note < 60 ? 8 : note < 76 ? 6 : note < 88 ? 5 : 3;
    for (m = 0; m < nm; m++) {
        int n = PN[m], second = (m == 1 || m == 3);
        float fn = (float)n * f0 * fm_sqrtf(1.0f + b * (float)(n * n)), amp, t60, r, w, s;
        if (second)
            fn *= fm_exp2f(uni * (1.0f / 12.0f));
        if (fn > 9000.0f) {
            nm = m;
            break;
        }
        amp = fm_powf((float)n, -0.7f) / (1.0f + (fn / fc) * (fn / fc));
        if (n == 1)
            amp *= fm_clampf(f0 * (1.0f / 120.0f), 0.35f, 1.0f);   /* a bass string's fundamental is weak */
        if (n <= 2)
            amp *= second ? 0.4f : 0.6f;
        t60 = t1 / (1.0f + 0.55f * (float)(n - 1)) * (second ? 2.3f : 1.0f);
        r = fm_expf(-6.9078f / (t60 * EN_SR));
        w = FM_TWO_PI * fn / EN_SR;
        s = fm_sinf(w * 0.5f);
        v->c[m] = 2.0f * r * (1.0f - 2.0f * s * s);
        v->r2[m] = r * r;
        v->y1[m] = a * amp * fm_sinf(w);
        v->y2[m] = 0.0f;
        v->lvl[m] = a * amp;
        v->rb[m] = fm_expf(-6.9078f * (float)BLK / (t60 * EN_SR));
    }
    v->nm = (uint8_t)nm;
    v->env = 0.0f;
    v->env_t = 1.0f;
    v->env_k = 1.0f - tau(0.0012f + 0.0055f * felt + 0.003f * (1.0f - vel));
    v->damp_k = 1.0f - tau(fm_clampf(0.06f + 0.3f * (72.0f - (float)note) / 36.0f, 0.06f, 0.4f));
    {                                            /* the piano a little right of the middle, low to high */
        float p = 0.15f + fm_clampf(((float)note - 62.0f) * (1.0f / 36.0f), -0.6f, 0.6f) * 0.55f;
        v->gl = 0.72f * (1.0f - p);
        v->gr = 0.72f * (1.0f + p);
    }
    v->gate = gate;
    v->note = (uint8_t)note;
    v->on = 1;
    v->mixr = (uint8_t)mix_of(role);
    v->nodamp = note >= 89;                      /* the top strings have no dampers */
    v->damped = 0;
    v->age = pv_clock++;
    v->cnt = 0;
    v->log = log_note(note, vel, t1 * (2.3f / 6.9078f), role == R_BASS ? 1 : 0);
    knock(vel * (0.10f + 0.35f * felt), 70.0f + (float)(note - 21) * 0.6f, 0.035f, vel * (0.05f + 0.10f * felt),
          0.007f, 900.0f + 1200.0f * (1.0f - felt));
    mech.pan = fm_clampf(((float)note - 62.0f) * (1.0f / 40.0f), -0.6f, 0.6f);
    en_notes_played++;
}
static void key_up(pv_t *v)
{
    v->gate = 0;
    if (!ped && !v->nodamp) {
        damp(v, v->damp_k);
        knock(0.0f, 60.0f, 0.02f, 0.012f, 0.004f, 1800.0f);   /* the damper settling */
    }
}
static void pedal(int down)
{
    int i;
    if (down == ped)
        return;
    ped = down;
    en_pedal = (uint8_t)down;
    {                                            /* the log: down at even entries, up at odd */
        uint32_t w = en_ped_w;
        if ((w & 1u) != (down ? 0u : 1u))
            w++;
        EN_PED[w % EN_NPED] = en_now_ms ? en_now_ms : 1u;
        BARRIER();
        en_ped_w = w + 1u;
    }
    if (down) {
        knock(0.05f, 48.0f, 0.12f, 0.025f, 0.08f, 700.0f);   /* the dampers lift: a soft thump, a breath */
        for (i = 0; i < NV; i++)                 /* those still falling are caught */
            if (pv[i].on && pv[i].damped && pv[i].env > 0.05f) {
                pv[i].env_t = pv[i].env;
                pv[i].env_k = 0.0f;
            }
    } else {
        knock(0.035f, 62.0f, 0.06f, 0.018f, 0.03f, 900.0f);
        for (i = 0; i < NV; i++)
            if (pv[i].on && pv[i].gate == 0 && !pv[i].nodamp)
                damp(&pv[i], pv[i].damp_k);
    }
}

/* ------------------------------------------------- sympathetic strings --- */
/* resonators tuned to the harmony's notes, driven by the piano: the pedal's halo (long with it down) */
#define NS 6
static struct {
    float y1, y2, x1, x2, c, r2, g;
} ss[NS];
static float ss_dec = 0.3f;
static void ss_tune(uint16_t pcs)
{
    int i = 0, n;
    float t60 = ped ? 3.2f : 0.35f;
    for (n = 43; n < 75 && i < NS; n++)
        if (pcs >> (n % 12) & 1u) {
            float w = FM_TWO_PI * mtof((float)n) / EN_SR, r = fm_expf(-6.9078f / (t60 * EN_SR)), s = fm_sinf(w * 0.5f);
            ss[i].c = 2.0f * r * (1.0f - 2.0f * s * s);
            ss[i].r2 = r * r;
            ss[i].g = (1.0f - r * r) * 0.5f;
            i++;
        }
    for (; i < NS; i++)
        ss[i].c = ss[i].r2 = ss[i].g = 0.0f;
    ss_dec = t60;
}

/* --------------------------------------------------------------- cello --- */
/* A bowed string, as a source and a body. The source: the Helmholtz motion's sawtooth (its step smoothed, polyBLEP),
 * less a little of a second one a fraction of a period on (the bow's place on the string: a moving comb in the
 * harmonics), the corners rounded by two one-pole filters that open with the bow's force; bow noise, louder in the
 * slip, and a scratch before the tone has caught. Vibrato fades in after the note has settled; legato notes move the
 * same string (a slide on a leap, if the composer asks); a new bow dips a moment. Pizzicato: three decaying
 * partials. All of them into one body: ten tuned resonances and a little of the string direct */
#define NCV 4                                    /* three for the piece, one for the keys */
#define CV_PLAYER 3
enum { ART_NEW, ART_BOW, ART_SLUR, ART_PIZZ, ART_MASK = 3, ART_GLIDE = 4, ART_ACC = 8, ART_DIM = 16, ART_SOFT = 32 };
typedef struct {
    uint8_t on, pizz, role, rel, dim, bass;
    float note, pitch, gk;                       /* the target, where it is now (gliding), the glide's rate a block */
    float ph, inc;                               /* the saw's phase and step */
    float amp, at, ak;                           /* the bow's force and speed as one level: now, target, rate */
    float lvl, dip, dipt;                        /* the note's level; a new bow's dip (now, where it goes) */
    float lp1, lp2;                              /* the corners' rounding */
    float vd, vt, vph, vr;                       /* vibrato: depth now (semitones), its target, phase, rate */
    float burst, nlp, nhp;                       /* the scratch, the bow noise's filter */
    float wob, wobt;                             /* the bow's slow unevenness */
    float beta;                                  /* the bow's place on the string */
    int32_t gate, len, t, vdel, atk;             /* samples to hold; the note's length; since it began; vibrato's
                                                  * wait; the attack's time */
    float py1[3], py2[3], pcf[3], pr2[3];        /* pizzicato's partials */
} cv_t;
static cv_t cv[NCV];
static int cl_line = -1;                         /* the voice singing the piece's line */
static float cbuf[BLK], cbb[BLK];                /* the cello's bus: the singing part, the bass part (for the mix) */
static float cv_ks;                              /* the bow's pace through a note (a rate a sample) */

static void cv_release(cv_t *v)
{
    if (!v->on || v->rel)
        return;
    v->rel = 1;
    v->at = 0.0f;
    v->ak = 1.0f - tau(0.07f + 0.16f * fm_clampf((60.0f - v->note) * (1.0f / 24.0f), 0.0f, 1.0f));
}
static void cv_vib_start(cv_t *v, float lenf, int fresh)
{
    float vib = pf(P_VIBRATO), deep = fm_clampf(lenf * (1.0f / 1.2f), 0.45f, 1.0f);
    v->vt = (0.05f + 0.25f * vib) * deep * (v->bass ? 0.6f : 1.0f);
    v->vdel = (int32_t)((fresh ? 0.22f + 0.12f * frand() : 0.10f + 0.06f * frand()) * EN_SR);
    if (!fresh)
        v->vd *= 0.45f;
    v->vr = 5.1f + 0.8f * frand();
}
static void cv_pitch_to(cv_t *v, float note, int glide, int from_new)
{
    float iv = fm_fabsf(note - v->pitch), gs;
    v->note = note;
    if (from_new) {
        v->pitch = note;
        v->gk = 1.0f;
        return;
    }
    gs = glide ? (0.05f + 0.10f * pf(P_SLIDES)) * (0.7f + 0.06f * fm_minf(iv, 10.0f)) : 0.010f;
    v->gk = 1.0f - fm_expf(-32.0f / (gs * 0.33f * EN_SR));   /* per 32-sample step */
}
static void cel_on(int note, float vel, int32_t gate, int art, int role)
{
    cv_t *v = 0;
    int i, kind = art & ART_MASK, player = role == R_PLAYER;
    float lvl, bowp = pf(P_BOW), lenf = (float)gate * (1.0f / EN_SR);
    while (note < 36)
        note += 12;
    while (note > 84)
        note -= 12;
    vel = fm_clampf(vel, 0.03f, 1.0f);
    lvl = fm_powf(vel, 0.8f);
    if (kind == ART_PIZZ) {                      /* a free voice that isn't singing; else the quietest */
        float lo = 1e9f;
        for (i = 0; i < CV_PLAYER; i++)
            if (!cv[i].on && i != cl_line) {
                v = &cv[i];
                break;
            }
        if (!v)
            for (i = 0; i < CV_PLAYER; i++)
                if (i != cl_line && cv[i].amp < lo)
                    lo = cv[i].amp, v = &cv[i];
        if (!v)
            v = &cv[(cl_line + 1) % CV_PLAYER];
        __builtin_memset(v, 0, sizeof *v);
        v->on = 1;
        v->pizz = 1;
        v->role = (uint8_t)role;
        v->note = v->pitch = (float)note;
        v->amp = 0.0f;
        v->at = lvl;
        v->ak = 1.0f - tau(0.0025f);
        {
            float f0 = mtof((float)note), t60 = fm_clampf(1.7f * fm_exp2f(-((float)note - 40.0f) / 24.0f), 0.4f, 1.8f);
            static const float PA[3] = {1.0f, 0.42f, 0.2f};
            for (i = 0; i < 3; i++) {
                float fn = f0 * (float)(i + 1) * (1.0f + 0.0015f * (float)(i * i)), w = FM_TWO_PI * fn / EN_SR;
                float r = fm_expf(-6.9078f / (t60 / (1.0f + 0.6f * (float)i) * EN_SR)), s = fm_sinf(w * 0.5f);
                v->pcf[i] = 2.0f * r * (1.0f - 2.0f * s * s);
                v->pr2[i] = r * r;
                v->py1[i] = PA[i] * fm_sinf(w) * (1.0f + 0.4f * vel * (float)i);
                v->py2[i] = 0.0f;
            }
            log_note(note, vel, t60 * (1.0f / 6.9078f), 2);
        }
        en_notes_played++;
        en_cello_notes++;
        return;
    }
    if (player) {
        v = &cv[CV_PLAYER];
        if (!(v->on && !v->rel && !v->pizz))
            kind = ART_NEW;
    } else if (kind != ART_NEW && cl_line >= 0 && cv[cl_line].on && !cv[cl_line].rel && !cv[cl_line].pizz) {
        v = &cv[cl_line];
    } else {
        kind = ART_NEW;
    }
    if (kind == ART_NEW) {
        if (!player) {
            if (cl_line >= 0)
                cv_release(&cv[cl_line]);
            for (i = 0; i < CV_PLAYER; i++)      /* a free voice; else the quietest */
                if (!cv[i].on) {
                    v = &cv[i];
                    break;
                }
            if (!v) {
                float lo = 1e9f;
                for (i = 0; i < CV_PLAYER; i++)
                    if (cv[i].amp < lo)
                        lo = cv[i].amp, v = &cv[i];
            }
            cl_line = (int)(v - cv);
        }
        if (player && v->on) {                   /* the keys' voice still ringing: the same string, no click */
            float ph = v->ph, inc = v->inc, amp = v->amp, l1 = v->lp1, l2 = v->lp2;
            __builtin_memset(v, 0, sizeof *v);
            v->ph = ph, v->inc = inc, v->amp = amp, v->lp1 = l1, v->lp2 = l2;
        } else {
            __builtin_memset(v, 0, sizeof *v);
            v->ph = frand();
        }
        v->on = 1;
        v->beta = 0.11f + 0.06f * frand();
        cv_pitch_to(v, (float)note, 0, 1);
        v->wobt = 0.0f;
        /* the attack: a scratch first; the tone catches by the bow's speed (soft: slowly, an accent: at once) */
        v->burst = (0.10f + 0.22f * bowp) * lvl * (art & ART_ACC ? 1.6f : art & ART_SOFT ? 0.45f : 1.0f);
        {
            float at_s = art & ART_ACC ? 0.022f : art & ART_SOFT ? 0.24f : 0.075f;
            v->ak = 1.0f - tau(at_s);
            v->atk = (int32_t)(2.5f * at_s * EN_SR);
        }
        cv_vib_start(v, player ? 2.0f : lenf, 1);
    } else {
        int glide = (art & ART_GLIDE) != 0;
        cv_pitch_to(v, (float)note, glide, 0);
        if (kind == ART_BOW) {                   /* a new bow: a dip, a little noise */
            v->dipt = 0.42f;
            v->burst += (0.04f + 0.08f * bowp) * lvl;
        } else {
            v->burst += 0.015f * lvl;
        }
        cv_vib_start(v, lenf, 0);
    }
    v->role = (uint8_t)role;
    v->bass = role == R_CBASS;
    v->lvl = lvl * (art & ART_ACC ? 1.08f : 1.0f);
    v->dim = (art & ART_DIM) != 0;
    v->rel = 0;
    v->at = v->lvl;
    v->gate = gate;
    v->len = gate > 0 ? gate : (int32_t)(4.0f * EN_SR);
    v->t = 0;
    en_notes_played++;
    en_cello_notes++;
}
static void cel_off_player(int note)
{
    cv_t *v = &cv[CV_PLAYER];
    if (v->on && !v->rel && !v->pizz && (int)(v->note + 0.5f) == note)
        cv_release(v);
}

/* the body: ten resonances of a cello's box (the air at 100 Hz, the wood above, the bridge's hill at 1.6 kHz), each
 * a two-pole band-pass (y = c y1 - r2 y2 + g (x - x2)), and the string direct, through a gentle low-pass */
#define NB_BODY 10
static const float BODY[NB_BODY][3] = {        /* Hz, Q, gain */
    {102.0f, 9.0f, 1.0f},  {150.0f, 11.0f, 0.55f}, {206.0f, 13.0f, 1.0f},  {280.0f, 12.0f, 0.85f}, {392.0f, 11.0f, 0.7f},
    {545.0f, 10.0f, 0.6f}, {765.0f, 9.0f, 0.5f},   {1100.0f, 8.0f, 0.45f}, {1650.0f, 6.5f, 0.55f}, {2600.0f, 5.0f, 0.3f},
};
static struct {
    float c[NB_BODY], r2[NB_BODY], g[NB_BODY], y1[NB_BODY], y2[NB_BODY];
    float x1, x2, dlp, b1, b2;
} body;
static void body_init(void)
{
    int i;
    for (i = 0; i < NB_BODY; i++) {
        float f = BODY[i][0], r = fm_expf(-FM_PI * (f / BODY[i][1]) / EN_SR), w = FM_TWO_PI * f / EN_SR;
        body.c[i] = 2.0f * r * fm_cosf(w);
        body.r2[i] = r * r;
        body.g[i] = BODY[i][2] * (1.0f - r * r) * 0.5f;
        body.y1[i] = body.y2[i] = 0.0f;
    }
    body.x1 = body.x2 = body.dlp = body.b1 = body.b2 = 0.0f;
}

/* the clog: the bowed line's pitch and loudness for the screen, every EN_CLOG_MS */
static uint32_t clog_next;

/* the bowed voices and pizzicato into cbuf (the singing part) and cbb (the bass part), 32 samples a step */
static void render_cello(uint32_t n)
{
    int i;
    uint32_t j0, j;
    float bowp = pf(P_BOW), sw = pf(P_SWELL), best_amp = 0.0f, best_pitch = 0.0f;
    int best_bass = 0, voices = 0;
    for (j = 0; j < n; j++)
        cbuf[j] = cbb[j] = 0.0f;
    for (i = 0; i < NCV; i++) {
        cv_t *v = &cv[i];
        float *o = v->bass || v->role == R_PIZZ ? cbb : cbuf;
        if (!v->on)
            continue;
        voices++;
        if (v->pizz) {                           /* three partials, a soft finger's start */
            float a = v->amp, at = v->at, ak = v->ak, y;
            int k;
            for (j = 0; j < n; j++) {
                y = 0.0f;
                for (k = 0; k < 3; k++) {
                    float x = v->pcf[k] * v->py1[k] - v->pr2[k] * v->py2[k];
                    v->py2[k] = v->py1[k];
                    v->py1[k] = x;
                    y += x;
                }
                a += (at - a) * ak;
                o[j] += y * a * 0.9f;
            }
            v->amp = a;
            if (fm_fabsf(v->py1[0]) + fm_fabsf(v->py2[0]) < 2e-5f)
                v->on = 0;
            continue;
        }
        for (j0 = 0; j0 < n; j0 += 32u) {
            uint32_t m = n - j0 < 32u ? n - j0 : 32u;
            float p = v->len > 0 ? (float)v->t / (float)v->len : 0.0f, shape, f, inc1, dinc, a, fc, nb;
            float ph = v->ph, inc = v->inc, amp = v->amp, l1 = v->lp1, l2 = v->lp2, nlp = v->nlp, nhp = v->nhp;
            float beta = v->beta, burst = v->burst, kb = 0.0f, dg0, ddg;
            /* the note's shape: a swell through long notes (by Swell), a fall where it dies away */
            if (v->rel)
                shape = 0.0f;
            else if (v->dim)
                shape = 1.0f - 0.7f * fm_clampf(p, 0.0f, 1.0f);
            else if (v->len > (int32_t)(0.5f * EN_SR))
                shape = 1.0f + sw * (0.32f * fm_sinf(FM_PI * fm_clampf(p * 1.15f, 0.0f, 1.0f)) - 0.12f * fm_minf(p, 1.0f)) -
                        0.05f;
            else
                shape = 1.0f;
            if (!v->rel)
                v->at = v->lvl * shape * (1.0f + 0.07f * v->wob);
            dg0 = 1.0f - v->dip;                 /* a new bow's dip: quick down, back in some 25 ms */
            v->dipt *= 0.965f;
            v->dip += (v->dipt - v->dip) * 0.5f;
            ddg = ((1.0f - v->dip) - dg0) / (float)m;
            /* the bow's unevenness: a slow wander in force and a hair in pitch */
            if ((v->t & 2047) < 32)
                v->wobt = noise();
            v->wob += (v->wobt - v->wob) * 0.012f;
            /* pitch: the glide, the vibrato */
            v->pitch += (v->note - v->pitch) * v->gk;
            if (v->t >= v->vdel)
                v->vd += (v->vt - v->vd) * 0.002f;
            v->vph = wrap1(v->vph + v->vr * (float)m / EN_SR);
            f = mtof(v->pitch + v->vd * sn(v->vph) + 0.025f * v->wob);
            inc1 = f / EN_SR;
            if (inc == 0.0f)
                inc = inc1;
            dinc = (inc1 - inc) / (float)m;
            /* the corners: rounder with less force, brighter near the bridge (Bow) */
            fc = fm_clampf(f * (2.0f + 10.0f * bowp) * (0.35f + 0.9f * fm_minf(amp / (v->lvl + 1e-3f), 1.2f)) +
                               250.0f + 900.0f * bowp, 200.0f, 7500.0f);
            a = onepole(fc);
            nb = (0.010f + 0.035f * bowp) * amp;     /* the bow noise under the tone */
            if (burst > 1e-5f)
                kb = 1.0f - 32.0f / (0.045f * EN_SR);
            for (j = 0; j < m; j++) {
                float s, s2, p2, t, w, x, g;
                inc += dinc;
                ph += inc;
                if (ph >= 1.0f)
                    ph -= 1.0f;
                s = 2.0f * ph - 1.0f;
                if (ph < inc) {
                    t = ph / inc;
                    s -= t + t - t * t - 1.0f;
                } else if (ph > 1.0f - inc) {
                    t = (ph - 1.0f) / inc;
                    s -= t * t + t + t + 1.0f;
                }
                p2 = ph + beta;
                if (p2 >= 1.0f)
                    p2 -= 1.0f;
                s2 = 2.0f * p2 - 1.0f;
                if (p2 < inc) {
                    t = p2 / inc;
                    s2 -= t + t - t * t - 1.0f;
                } else if (p2 > 1.0f - inc) {
                    t = (p2 - 1.0f) / inc;
                    s2 -= t * t + t + t + 1.0f;
                }
                x = s - 0.32f * s2;
                l1 += (x - l1) * a;
                l2 += (l1 - l2) * a;
                w = noise();
                nlp += (w - nlp) * 0.45f;
                nhp += (nlp - nhp) * 0.10f;
                g = ph < 0.18f ? 1.7f : 0.5f;    /* the slip: the noise there */
                amp += (v->at - amp) * v->ak;
                dg0 += ddg;
                o[j0 + j] += l2 * amp * dg0 + (nlp - nhp) * (nb * g + burst);
            }
            if (kb > 0.0f)
                burst *= kb;
            v->ph = ph, v->inc = inc, v->amp = amp, v->lp1 = l1, v->lp2 = l2, v->nlp = nlp, v->nhp = nhp;
            v->burst = burst;
            v->beta += (0.13f + 0.05f * sn((float)v->t * (0.13f / EN_SR)) - v->beta) * 0.01f;
            if (!v->rel && v->t > v->atk)
                v->ak = cv_ks;                   /* past the attack: the bow's own pace */
            v->t += (int32_t)m;
            if (v->gate > 0) {
                v->gate -= (int32_t)m;
                if (v->gate <= 0)
                    cv_release(v);
            }
        }
        if (v->rel && v->amp < 1e-4f && v->burst < 1e-4f)
            v->on = 0;
        if (v->amp > best_amp)
            best_amp = v->amp, best_pitch = v->pitch, best_bass = v->bass;
    }
    (void)voices;
    /* the line for the screen */
    if ((int32_t)(en_now_ms - clog_next) >= 0) {
        volatile en_clog_t *c = &EN_CLOG[en_clog_w % EN_NCLOG];
        float a = fm_minf(best_amp * 360.0f, 255.0f);
        c->pitch = (uint16_t)(a > 3.0f ? best_pitch * 64.0f : 0.0f);
        c->amp = (uint8_t)a;
        c->bass = (uint8_t)best_bass;
        BARRIER();
        en_clog_w = en_clog_w + 1u;
        clog_next += EN_CLOG_MS;
        if ((int32_t)(en_now_ms - clog_next) > 200)
            clog_next = en_now_ms;
        {
            static float bx, bd = 1.0f;          /* the bow's travel: to and fro, faster when louder */
            bx += bd * (0.02f + 0.06f * fm_minf(best_amp * 4.0f, 1.0f));
            if (bx > 1.0f)
                bx = 1.0f, bd = -1.0f;
            if (bx < -1.0f)
                bx = -1.0f, bd = 1.0f;
            en_bow_x = bx;
        }
    }
}

/* the body over the two cello buses (each at its mix level), into the bus: the cello left of the middle */
static float bufl[BLK], bufr[BLK], bufs[BLK];  /* the bus, and the room's send */
static void render_body(uint32_t n, float gc, float gb)
{
    uint32_t j;
    int i;
    float da = onepole(4200.0f), ba = onepole(9000.0f);
    if (gc + gb < 1e-6f)
        return;
    for (j = 0; j < n; j++) {
        float x = (cbuf[j] * gc + cbb[j] * gb) * (0.5f * CELLO_G), y = 0.0f;
        for (i = 0; i < NB_BODY; i++) {
            float o = body.c[i] * body.y1[i] - body.r2[i] * body.y2[i] + body.g[i] * (x - body.x2);
            body.y2[i] = body.y1[i];
            body.y1[i] = o;
            y += o;
        }
        body.x2 = body.x1;
        body.x1 = x;
        body.dlp += (x - body.dlp) * da;
        y = y * 2.2f + body.dlp * 0.55f;
        body.b1 += (y - body.b1) * ba;          /* (a last smoothing of the top) */
        y = body.b1;
        bufl[j] += y * 0.86f;
        bufr[j] += y * 0.62f;
        bufs[j] += y * 0.55f;
    }
}

/* -------------------------------------------------------------- spaces --- */
/* the room: four delay lines, a Householder mix, damped; three diffusers before */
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
static float rv_lp[4];

/* -------------------------------------------------------- the sequence --- */
#define NEV 128
enum { E_KEY, E_PEDDN, E_PEDUP, E_CHORD, E_CEL, E_LEAD };
typedef struct {
    int32_t wait, gate;
    float vel;
    uint16_t pcs;
    uint8_t type, note, used, root, art, role;
} ev_t;
static ev_t evq[NEV];
static int ev_n;
static void sched(int type, int32_t wait, int note, float vel, int32_t gate, uint16_t pcs, int root, int art, int role)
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
            evq[i].pcs = pcs;
            evq[i].root = (uint8_t)root;
            evq[i].art = (uint8_t)art;
            evq[i].role = (uint8_t)role;
            ev_n++;
            return;
        }
}

#include "duo_comp.c"

/* -------------------------------------------------------------- render --- */
static float bar_left;                           /* samples to the next bar */
static int gap_left, ring_left;                  /* the close's ringing, the quiet after: samples */
static float fade = 1.0f, fade_t = 1.0f, fade_rate;
static int skipping;

static void compose(void)
{
    int b = pc.bar;
    if (en_repeat_on && b >= pc.coda && b < pc.nbars)
        b = pc.intro;                            /* repeat: the body again, no close */
    if (b >= pc.nbars) {
        en_phase = PH_END;
        ring_left = (int)(EN_SR * (5.0f + 4.0f * pf(P_SPACE)));
        pc.bar = b;
        return;
    }
    cur_bar = b;
    if (b % 8 == 0)                              /* the tempo wanders a little */
        pc.drift = pf(P_RUBATO) * 0.035f * (trand() * 2.0f - 1.0f);
    en_phase = (uint8_t)(b < pc.intro ? PH_INTRO : b < pc.coda ? PH_BODY : PH_END);
    play_bar(b);
    bar_left += (float)at_tick((float)pc.tbar);
    pc.bar = b + 1;
}

static void quiet(void)
{
    int i;
    for (i = 0; i < NV; i++)
        pv[i].on = 0;
    for (i = 0; i < NCV; i++)
        cv[i].on = 0;
    cl_line = -1;
    for (i = 0; i < NEV; i++)
        evq[i].used = 0;
    ev_n = 0;
    pedal(0);
    mech.kamp = mech.namp = 0.0f;
}

static void play_on(int on)
{
    int i;
    if (on && !en_playing) {
        en_playing = 1;
    } else if (!on && en_playing) {              /* resting: nothing new; the keys up, the pedal up, the bow off */
        en_playing = 0;
        for (i = 0; i < NEV; i++)
            evq[i].used = 0;
        ev_n = 0;
        for (i = 0; i < NV; i++)
            if (pv[i].on && pv[i].gate > 0)
                pv[i].gate = 0;
        pedal(0);
        for (i = 0; i < NV; i++)                 /* (and the top strings let go too) */
            if (pv[i].on)
                damp(&pv[i], 1.0f - tau(0.25f));
        for (i = 0; i < CV_PLAYER; i++)
            cv_release(&cv[i]);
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
            bar_left = EN_SR * 0.5f;
            break;
        case C_NOTE:
            if (b > 0)
                cel_on(a, 0.25f + 0.6f * (float)b * (1.0f / 127.0f), -1, ART_SLUR | ART_GLIDE, R_PLAYER);
            else
                cel_off_player(a);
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
    for (i = 0; i < NS; i++)
        ss[i].y1 = ss[i].y2 = ss[i].x1 = ss[i].x2 = 0.0f;
    for (i = 0; i < MX_N; i++)
        mx[i] = 1.0f;
    body_init();
    cv_ks = 1.0f - tau(0.05f);
    rng = 0x9E3779B9u;
    nrng = 0x2545F491u;
    ped = 0;
    en_pedal = 0;
    quiet();
    style_i = 0;
    skipping = 0;
    fade = fade_t = 1.0f;
    gap_left = ring_left = 0;
    en_track_no = 0;
    en_tracks_played = 0;
    en_notes_played = 0;
    en_cello_notes = 0;
    clog_next = en_now_ms;
    new_piece();
    bar_left = EN_SR * 0.3f;
    ss_tune(0);
}

static float hp_l, hp_r, lev, air_lp, air_hp;
static float vu_acc_l, vu_acc_r;
static uint32_t vu_n;

static void render_piano(uint32_t n)
{
    int i, m;
    uint32_t j;
    float lv = 0.36f;
    int voices = 0;
    for (i = 0; i < NV; i++) {
        pv_t *v = &pv[i];
        float env, et, ek, gl, gr, g = mx[v->mixr] * PIANO_G;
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
        env = v->env, et = v->env_t, ek = v->env_k, gl = v->gl * lv * g, gr = v->gr * lv * g;
        for (j = 0; j < n; j++) {
            float s;
            env += (et - env) * ek;
            s = vb[j] * env;
            bufl[j] += s * gl;
            bufr[j] += s * gr;
            bufs[j] += s * (gl + gr) * 0.5f;
        }
        v->env = env;
        /* the key's time; the partials' levels (approximately, a block's worth); the ones gone, dropped */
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
        while (v->nm && v->lvl[v->nm - 1] * fm_maxf(env, et) < 8e-5f)
            v->nm--;
        if (!v->nm || (et == 0.0f && env < 5e-5f)) {
            v->on = 0;
            if (!v->damped)
                log_off(v);
        }
    }
    for (i = 0; i < NCV; i++)
        voices += cv[i].on;
    en_voices = (uint8_t)voices;
}

/* the piano's mechanics and sympathetic strings (at the piano's level), the room's air (at the room's) */
static void render_mech(uint32_t n)
{
    uint32_t j;
    int i;
    float pl = 0.5f - 0.5f * mech.pan, pr = 0.5f + 0.5f * mech.pan, sg = 0.30f * (0.25f + 0.75f * (float)ped);
    float gp = mx[MX_PIANO], air = 0.0009f * mx[MX_ROOM], aa = onepole(2500.0f);
    static float airg;                           /* the room's air: there while playing */
    airg += ((en_playing ? 1.0f : 0.0f) - airg) * fm_minf((float)n / (EN_SR * 0.8f), 1.0f);
    air *= airg;
    if ((ped ? 3.2f : 0.35f) != ss_dec)
        ss_tune(en_chord_pcs);
    for (j = 0; j < n; j++) {
        float in = (bufl[j] + bufr[j]) * 0.5f, y = 0.0f, k = 0.0f, nz;
        for (i = 0; i < NS; i++) {
            float o = ss[i].c * ss[i].y1 - ss[i].r2 * ss[i].y2 + ss[i].g * (in - ss[i].x2) * sg;
            ss[i].y2 = ss[i].y1;
            ss[i].y1 = o;
            ss[i].x2 = ss[i].x1;
            ss[i].x1 = in;
            y += o;
        }
        if (mech.kamp > 1e-5f || mech.namp > 1e-5f) {
            k = sn(mech.kph) * mech.kamp;
            mech.kph = wrap1(mech.kph + mech.kinc);
            mech.kamp *= mech.kdec;
            mech.nlp += (noise() * mech.namp - mech.nlp) * mech.na;
            mech.namp *= mech.ndec;
            k += mech.nlp;
            k *= gp;
        }
        nz = noise();                            /* the room's air: a soft hiss, darker */
        air_lp += (nz - air_lp) * aa;
        air_hp += (air_lp - air_hp) * 0.02f;
        nz = (air_lp - air_hp) * air;
        bufl[j] += y * 0.8f + k * pl * 0.7f + nz;
        bufr[j] += y * 0.8f + k * pr * 0.7f + nz * 0.9f;
        bufs[j] += y * 0.8f;
    }
}

static void render_room(uint32_t n)
{
    uint32_t j;
    float room = pf(P_SPACE), send = 0.14f + 0.5f * room, g = 0.55f + 0.38f * room, damp = 0.30f + 0.25f * felt_now();
    float wet = (0.35f + 0.55f * room) * mx[MX_ROOM];
    for (j = 0; j < n; j++) {
        float in = bufs[j] * send, x[4], sum, yl, yr;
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
    float hp_a = onepole(30.0f), lv_rel = tau(0.5f), lv_att = 1.0f - tau(0.003f);
    float dry = 1.0f - 0.35f * pf(P_SPACE) * pf(P_SPACE);
    for (j = 0; j < n; j++) {
        float l = bufl[j] * fade * dry, r = bufr[j] * fade * dry, x, vol;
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
        out[2 * j] = (int32_t)(fm_tanhf(l) * 7400000.0f);   /* tanh: never past -1.1 dBFS */
        out[2 * j + 1] = (int32_t)(fm_tanhf(r) * 7400000.0f);
    }
}

static void fire(ev_t *e)
{
    switch (e->type) {
    case E_KEY: key_on(e->note, e->vel, e->gate, e->role); break;
    case E_CEL: cel_on(e->note, e->vel, e->gate, e->art, e->role); break;
    case E_PEDDN: pedal(1); break;
    case E_PEDUP: pedal(0); break;
    case E_CHORD:
        en_chord_pcs = e->pcs;
        en_chord_root = e->root;
        ss_tune(e->pcs);
        break;
    case E_LEAD:
        en_lead = e->note;
        en_cello_job = e->art;
        break;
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
    /* MASTER; sparse idioms a little up (a few notes at a time read quieter) */
    static const float IG[ID_N] = {1.0f, 1.0f, 1.1f, 1.15f, 1.1f};
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 2.0f * IG[(unsigned)pc.idiom < ID_N ? pc.idiom : 0];
    int i;
    drain();
    for (i = 0; i < MX_N; i++) {                 /* the mix glides to the knobs (a block's step) */
        float t = en_mix_gain(par[P_MCELLO + i]);
        mx[i] += (t - mx[i]) * 0.15f;
        if (fm_fabsf(t - mx[i]) < 1e-4f)
            mx[i] = t;
    }
    while (n) {
        uint32_t k = n > BLK ? BLK : n, j;
        int seq = 0;
        if (en_playing) {
            if (en_phase == PH_GAP) {
                if (gap_left <= 0) {
                    fade = fade_t = 1.0f;
                    new_piece();
                    bar_left = EN_SR * 0.2f;
                } else if ((int)k > gap_left) {
                    k = (uint32_t)gap_left;
                }
            } else if (skipping && fade < 0.002f) {   /* skipped: faded out, a short quiet */
                quiet();
                skipping = 0;
                en_phase = PH_GAP;
                gap_left = (int)(EN_SR * 1.2f);
            } else if (en_phase == PH_END && ring_left > 0 && pc.bar >= pc.nbars) {
                if (ring_left <= (int)k) {       /* the last chord has rung: the pedal up, the quiet */
                    for (i = 0; i < NV; i++)
                        if (pv[i].on) {
                            pv[i].gate = 0;
                            damp(&pv[i], 1.0f - tau(0.5f));
                        }
                    for (i = 0; i < CV_PLAYER; i++)
                        cv_release(&cv[i]);
                    pedal(0);
                    ring_left = 0;
                    en_phase = PH_GAP;
                    gap_left = (int)(EN_SR * 3.0f);
                } else {
                    ring_left -= (int)k;
                }
            } else {
                if (bar_left <= 0.0f)
                    compose();
                if (en_phase != PH_GAP && !(en_phase == PH_END && ring_left > 0)) {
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
                    ev_n--;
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
        clock_ms(k);
        if (en_playing && en_phase != PH_GAP)    /* the piece's time: held while resting */
            en_track_ms = en_now_ms - pstart;
        else
            pstart = en_now_ms - en_track_ms;
        for (j = 0; j < k; j++)
            bufl[j] = bufr[j] = bufs[j] = 0.0f;
        render_piano(k);
        render_mech(k);
        render_cello(k);
        render_body(k, mx[MX_CELLO], mx[MX_BASS]);
        render_room(k);
        render_bus(out, k, gain);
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
