/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * SLOW JAM RADIO: ashtonwallen, 2027 */
/* The instrument (jam.h). One compilation unit, -O2: this file (the parameters, the voices, the effects, the render),
 * the written material (jam_songs.c), the presets (jam_presets.c) and the arranger that plays it, a bar at a time
 * (jam_band.c). The command queue and the render's shape are AMB-1's. */
#include "jam.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")
#define NA(a) (int)(sizeof a / sizeof a[0])
#define INL static inline __attribute__((always_inline))

const char *const EN_NOTE_NAME[12] = {"C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Tempo", 50, 100, 70},  {"Beat", 0, 100, 60},   {"Tone", 0, 100, 50},   {"Glide", 0, 100, 50},
    {"Echo", 0, 100, 30},    {"Room", 0, 100, 40},   {"Swing", 0, 100, 50},  {"Chorus", 0, 100, 50},
    {"Width", 0, 100, 60},   {"Length", 0, 4, 2},    {"Keys", 0, 3, 0},
    {"Lead", MIX_OFF, 6, 0}, {"Keys", MIX_OFF, 6, 0}, {"Bass", MIX_OFF, 6, 0}, {"Drums", MIX_OFF, 6, 0},
};
const en_param_t *en_param_info(int i) { return (i >= 0 && i < P_NPARAMS) ? &PARAMS[i] : &PARAMS[0]; }
static const uint8_t LEN_MIN[5] = {2, 3, 4, 5, 7};
enum { KEYS_EP, KEYS_LEAD, KEYS_GTR, KEYS_PAD };
static const char *const KEYS_NAME[4] = {"E.Piano", "Lead", "Guitar", "Pad"};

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
    if (i >= P_MLEAD && i <= P_MDRUMS) {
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

static const char *const MODE_NAME[MODE_N] = {"major", "minor", "Dorian"};
const char *en_mode_name(int m) { return MODE_NAME[(unsigned)m < MODE_N ? m : 0]; }
static const char *const SECTION_NAME[S_N] = {"Intro", "Verse", "Build", "Chorus", "Bridge", "Outro", "End", "Gap"};
const char *en_section_name(int s) { return SECTION_NAME[(unsigned)s < S_N ? s : 0]; }

#include "jam_songs.c"
int en_ntunes(void) { return T_N; }
const char *en_title(int t) { return SONGS[(unsigned)t < T_N ? t : 0].name; }

#include "jam_presets.c"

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
volatile uint8_t en_playing, en_phase, en_repeat_on, en_tune, en_key, en_mode, en_bpm = 70, en_section;
volatile uint8_t en_nsec = 1, en_sec, en_form[EN_MAXSEC], en_flen[EN_MAXSEC], en_bar, en_nbar = 8, en_step, en_nstep = 16, en_heat;
volatile uint16_t en_chord_pcs;
volatile uint8_t en_mel_note = 72, en_bass_note = 36, en_mel_on, en_hits[NHITS], en_voices;
volatile uint32_t en_track_no, en_seed_base = 0x534A5231u, en_track_ms, en_track_len_ms;
volatile float en_part[4], en_vu_l, en_vu_r;
volatile uint32_t en_now_ms, en_notes_played, en_tracks_played;
#ifdef EN_HOST
void (*en_dbg_note)(int bar, int tick, int note, float vel, int role, int len);
void (*en_dbg_chord)(int bar, int tick, const char *name, const int *n, int k, int bass);
void (*en_dbg_mark)(int bar, int section, int secbar, const char *what);
int en_dbg_lost;
int en_dbg_fast;                                 /* the notes only, no sound (the dump) */
double en_dbg_gr, en_dbg_n;                      /* how much the leveller holds down, summed */
#endif

static int16_t par[P_NPARAMS];
static int style_i;
static uint32_t rng = 0x9E3779B9u, nrng = 0x2545F491u, trng = 1u;
static uint32_t ms_rem, pstart;                  /* pstart: the song's start on the clock */
enum { MX_LEAD, MX_KEYS, MX_BASS, MX_DRUM };
static float mixg[4] = {1.0f, 1.0f, 1.0f, 1.0f}; /* the mix levels, smoothed */
static float tonek = 1.0f;                       /* Tone, as a factor on the filters */
static float fade = 1.0f, fade_t = 1.0f, fade_rate;
static float trimg = 1.0f;                       /* the preset's trim */

INL uint32_t xs(uint32_t *s)                     /* Marsaglia's xorshift (13, 17, 5) */
{
    uint32_t x = *s;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *s = x;
    return x;
}
static float frand(void) { return (float)(xs(&rng) >> 8) * (1.0f / 16777216.0f); }
static int tirand(int n) { return n > 0 ? (int)((xs(&trng) >> 8) % (uint32_t)n) : 0; }   /* the song's own */
INL float noise(void) { return (float)(int32_t)xs(&nrng) * (1.0f / 2147483648.0f); }
static float pf(int p) { return (float)par[p] * 0.01f; }

#define SN 1024
static float SINT[SN + 1];
INL float sn32(uint32_t ph)                      /* a sine from a phase that wraps by itself */
{
    uint32_t i = ph >> 22;
    return SINT[i] + (SINT[i + 1] - SINT[i]) * ((float)(int32_t)(ph & 0x3FFFFFu) * (1.0f / 4194304.0f));
}
INL float sn(float ph) { return sn32((uint32_t)(int32_t)((ph - (float)(int32_t)ph) * 2147483647.0f) << 1); }   /* in turns, slow things only */
static inline float wrap1(float p) { return p >= 1.0f ? p - 1.0f : p; }
static inline float mtof(float n) { return 440.0f * fm_exp2f((n - 69.0f) * (1.0f / 12.0f)); }
static inline float tau(float sec) { return fm_expf(-1.0f / (sec * EN_SR)); }
static inline float onepole(float fc) { return 1.0f - fm_expf(-FM_TWO_PI * fc / EN_SR); }
INL float softclip(float x)                      /* smooth to +-1, straight for small */
{
    x = x < -1.5f ? -1.5f : x > 1.5f ? 1.5f : x;
    return x - x * x * x * (4.0f / 27.0f);
}

/* everything but the drums runs at half the rate: nothing in it has much to say above 9 kHz, and it leaves room */
#define HSR (EN_SR * 0.5f)
#define PHK (4294967296.0f / HSR)                /* Hz -> a phase step */
#define RAD (4294967296.0f / 6.2831853f * 0.5f)  /* radians -> half a phase (doubled as an integer) */
static inline uint32_t step32(float hz) { return (uint32_t)(int32_t)(hz * PHK); }
static inline float htau(float sec) { return tau(sec * 0.5f); }
static inline float hpole(float fc) { return onepole(fc * 2.0f); }
static inline float svf(float fc) { return 2.0f * fm_sinf(FM_PI * fm_clampf(fc, 20.0f, 3600.0f) / HSR); }

/* the wavetables: a cycle of each wave, with fewer harmonics for each higher octave */
enum { W_SAW, W_TALK, W_ROUND, W_STR, W_CHO, W_N };
#define WN 512
#define WB 4
static float WT[W_N][WB][WN + 1] EN_POOL;
static const uint8_t WB_H[WB] = {52, 28, 14, 7};
static float wave_amp(int w, int n, float f0)    /* harmonic n's level; f0: about where the table is played (Hz) */
{
    static const float RND[10] = {1.0f, 0.44f, 0.27f, 0.13f, 0.10f, 0.06f, 0.05f, 0.03f, 0.03f, 0.02f};
    float x = (float)n, r = 1.0f / x, hz = x * f0, a;
    switch (w) {
    case W_SAW: return r;
    case W_TALK:                                 /* the synth that feeds the tube: a narrow pulse on a saw, flat to 3 kHz */
        a = fm_powf(x, -0.48f) * (0.55f + 0.45f * fm_fabsf(fm_sinf(FM_PI * x * 0.31f)));
        return a / (1.0f + hz * hz * (1.0f / 3.0e7f));
    case W_ROUND: return n <= 10 ? RND[n - 1] : 0.0f;
    case W_STR: return r * (n & 1 ? 1.0f : 1.6f) / (1.0f + hz * hz * (1.0f / 2.2e7f));   /* 8' and 4' */
    default:                                     /* "ooh": its vowel stays put as the key moves */
        a = 0.035f + fm_expf(-(hz - 430.0f) * (hz - 430.0f) * (1.0f / 60000.0f)) +
            0.30f * fm_expf(-(hz - 900.0f) * (hz - 900.0f) * (1.0f / 70000.0f)) +
            0.09f * fm_expf(-(hz - 2500.0f) * (hz - 2500.0f) * (1.0f / 260000.0f));
        return a * (n == 1 ? 1.0f : fm_powf(x, -0.35f));
    }
}
static void waves_init(void)
{
    static float acc[WN];
    int w, b, n, i;
    for (w = 0; w < W_N; w++)
        for (b = 0; b < WB; b++) {
            float e = 0.0f, k, f0 = 131.0f * (float)(1 << b);
            for (i = 0; i < WN; i++)
                acc[i] = 0.0f;
            for (n = 1; n <= WB_H[b]; n++) {
                float a = wave_amp(w, n, f0) * (1.0f - 0.35f * (float)n / (float)WB_H[b]);   /* (a softer edge) */
                /* harmonics' phases spread a little for the choir and strings: a lower peak for the same sound */
                int ofs = w == W_CHO || w == W_STR ? (n * n * 37) & (SN - 1) : 0;
                if (a == 0.0f)
                    continue;
                e += a * a * 0.5f;
                for (i = 0; i < WN; i++)
                    acc[i] += a * SINT[(i * n * (SN / WN) + ofs) & (SN - 1)];
            }
            k = 0.5f / fm_sqrtf(e);              /* (rms 0.5, whatever the wave) */
            for (i = 0; i < WN; i++)
                WT[w][b][i] = acc[i] * k;
            WT[w][b][WN] = WT[w][b][0];
        }
}
static int wband(float note) { return note < 54.0f ? 0 : note < 66.0f ? 1 : note < 78.0f ? 2 : 3; }
INL float wti(const float *t, uint32_t ph)
{
    uint32_t i = ph >> 23;
    float a = t[i];
    return a + (t[i + 1] - a) * ((float)(int32_t)(ph & 0x7FFFFFu) * (1.0f / 8388608.0f));
}

#define BLK 256
#define SUB 16                                   /* (at half the rate) */
#define HB (BLK / 2 + 1)
static float bufl[BLK], bufr[BLK], rsend[BLK], tbn[BLK], tbd[BLK];
static float hl[HB], hr[HB], hecho[HB], hroom[HB], hcho[HB], tb0[HB], tb1[HB];   /* half the rate: out, and into each effect */

/* ------------------------------------------------------------- the lead --- */
/* what sings: a pitch that is scooped into and slides between tied notes, a vibrato that comes late, a little swell on
 * long notes. Talkbox: a bright wave through a mouth of three resonances that opens on every note and moves on
 * towards a second vowel; saw: two of them, through a soft filter; round: near a whistle. Lanes: the tune, two
 * behind it, the keys */
enum { LD_TALK, LD_SAW, LD_ROUND, LD_OOH, LD_N };
#define NLD 4
enum { LN_TUNE, LN_B1, LN_B2, LN_KEY };
typedef struct {
    uint32_t ph, ph2;
    float cur, tgt, gk, env, vel, att, rel, held, vph, drift, len, fall;
    float f1, f2, f3, t1, t2, t3, n1, n2, n3, fe, fpk;      /* the mouth: now, the vowel, the one after; the saw's filter */
    float z[8];
    int32_t gate, dip;                           /* dip: the lips shut for a moment between two tied notes */
    uint8_t on, kind, fl, note;
} ld_t;
static ld_t ld[NLD];
static const float LD_LV[LD_N] = {0.470f, 0.305f, 0.305f, 0.190f};
static const float VOWEL[5][3] = {               /* oo, oh, ah, eh, ee */
    {330.0f, 820.0f, 2350.0f}, {470.0f, 920.0f, 2500.0f}, {700.0f, 1180.0f, 2600.0f}, {540.0f, 1680.0f, 2550.0f}, {310.0f, 2150.0f, 2850.0f},
};
enum { LF_SLIDE = 1, LF_FALL = 2 };

/* word: which syllable it sings (the same each time a tune comes round) */
static void lead_on(int i, int kind, int note, float vel, int32_t gate, int fl, int word)
{
    static const float AT[LD_N] = {0.018f, 0.022f, 0.030f, 0.070f}, RL[LD_N] = {0.055f, 0.110f, 0.090f, 0.160f};
    static const float GL[LD_N] = {0.026f, 0.034f, 0.045f, 0.030f};
    static const uint8_t W0[8] = {2, 1, 3, 2, 0, 3, 1, 2}, W1[8] = {1, 0, 2, 4, 2, 4, 2, 3};
    ld_t *v = &ld[i];
    float g = pf(P_GLIDE) * 2.0f;
    int leg = v->on && v->kind == kind && v->gate > -(int32_t)(0.04f * HSR) && v->env > 0.05f;
    if (!v->on || v->kind != kind) {
        int k;
        for (k = 0; k < 8; k++)
            v->z[k] = 0.0f;
        v->env = 0.0f;
        v->drift = 0.0f;
    }
    v->tgt = (float)note;
    if (!leg)
        v->cur = (float)note - (fl & LF_SLIDE ? 2.0f : 0.45f) * fm_minf(g, 1.4f);
    else if (fl & LF_SLIDE && fm_fabsf(v->tgt - v->cur) < 0.5f)
        v->cur -= 1.0f * fm_minf(g, 1.4f);
    v->gk = 1.0f - fm_expf(-(float)SUB / (GL[kind] * (0.05f + 0.95f * g) * (fl & LF_SLIDE ? 1.9f : 1.0f) * HSR));
    v->dip = leg ? (int32_t)((kind == LD_TALK ? 0.020f : kind == LD_SAW ? 0.006f : 0.0f) * HSR) : 0;   /* (each note is a new syllable) */
    v->held = 0.0f;
    v->vel = vel;
    v->len = (float)gate * (1.0f / EN_SR);
    v->att = 1.0f - fm_expf(-(float)SUB / (AT[kind] * (1.3f - 0.5f * vel) * HSR));
    v->rel = 1.0f - fm_expf(-(float)SUB / (RL[kind] * HSR));
    v->gate = gate >> 1;
    v->fl = (uint8_t)fl;
    v->fall = 0.0f;
    v->note = (uint8_t)note;
    v->kind = (uint8_t)kind;
    v->fpk = leg ? 0.45f : 1.0f;
    word &= 7;
    v->t1 = VOWEL[W0[word]][0], v->t2 = VOWEL[W0[word]][1], v->t3 = VOWEL[W0[word]][2];
    v->n1 = VOWEL[W1[word]][0], v->n2 = VOWEL[W1[word]][1], v->n3 = VOWEL[W1[word]][2];
    if (v->f1 < 1.0f || !leg)                    /* the lips closed */
        v->f1 = 290.0f, v->f2 = word & 1 ? 760.0f : 1500.0f, v->f3 = v->t3;
    v->on = 1;
    en_notes_played++;
}

static float lead_lvl;
static void render_lead(uint32_t n)
{
    int i, k;
    uint32_t j0, j;
    float w = pf(P_WIDTH), pk = 0.0f, lg = mixg[MX_LEAD] * fade;
    for (i = 0; i < NLD; i++) {
        ld_t *v = &ld[i];
        int kd = v->kind;
        float lv = LD_LV[kd] * lg, pan = i == LN_B1 ? -0.75f : i == LN_B2 ? 0.75f : 0.0f;
        float gl = 1.0f - 0.5f * pan * w, gr = 1.0f + 0.5f * pan * w;
        float es = i == LN_TUNE || i == LN_KEY ? 0.34f : 0.12f, rs = i == LN_TUNE || i == LN_KEY ? 0.34f : 0.55f;
        if (!v->on)
            continue;
        for (j0 = 0; j0 < n; j0 += SUB) {
            uint32_t m = n - j0 < SUB ? n - j0 : SUB, ph = v->ph, ph2 = v->ph2, inc, inc2;
            float dt = (float)m * (1.0f / HSR), a0, a1, da, p, hz, et, sw, vib;
            const float *t;
            v->cur += (v->tgt - v->cur) * v->gk;
            v->held += dt;
            v->vph = wrap1(v->vph + (5.1f + 0.3f * v->drift) * dt);
            v->drift += (noise() - v->drift) * 0.004f;
            vib = fm_clampf((v->held - 0.30f) * 1.6f, 0.0f, 1.0f) * (kd == LD_ROUND ? 0.34f : kd == LD_OOH ? 0.10f : 0.24f);
            if (v->fl & LF_FALL && v->gate < (int32_t)(0.14f * HSR))
                v->fall += (3.0f - v->fall) * 0.008f * (float)m * 0.25f;
            p = v->cur + v->drift * 1.2f + vib * sn(v->vph) - v->fall;
            sw = v->len > 0.6f ? 0.80f + 0.26f * fm_sinf(FM_PI * fm_minf(v->held / v->len, 1.0f) * 0.85f) : 0.95f;
            et = v->gate > 0 ? v->vel * sw : 0.0f;
            v->gate -= (int32_t)m;
            a0 = v->env;
            if (v->dip > 0) {
                v->dip -= (int32_t)m;
                a1 = a0 + (et * 0.30f - a0) * 0.11f;
            } else {
                a1 = a0 + (et - a0) * (et > a0 ? v->att : v->rel);
            }
            v->env = a1;
            da = (a1 - a0) / (float)m;
            hz = mtof(p);
            inc = step32(hz);
            t = WT[kd == LD_TALK ? W_TALK : kd == LD_SAW ? W_SAW : kd == LD_ROUND ? W_ROUND : W_CHO][wband(p + 3.0f)];
            if (kd == LD_TALK) {
                static const float G[3] = {0.62f, 1.00f, 0.66f}, Q[3] = {0.22f, 0.14f, 0.12f};
                float ff[3], op = fm_minf(v->held * (1.0f / 0.13f), 1.0f), mv = fm_clampf((v->held - 0.20f) * 1.6f, 0.0f, 1.0f), c = fm_minf(dt * 26.0f, 1.0f);
                float *z = v->z;
                if (v->dip > 0)
                    v->f1 += (310.0f - v->f1) * 0.10f;
                else
                    v->f1 += (v->t1 + (v->n1 - v->t1) * mv - v->f1) * c;
                v->f2 += (v->t2 + (v->n2 - v->t2) * mv - v->f2) * c;
                v->f3 += (v->t3 + (v->n3 - v->t3) * mv - v->f3) * c;
                ff[0] = svf(fm_maxf(v->f1, hz * 1.03f));
                ff[1] = svf(fm_maxf(v->f2 * (0.9f + 0.1f * tonek), hz * 1.9f));
                ff[2] = svf(v->f3 * (0.85f + 0.15f * tonek));
                (void)op;
                inc2 = step32(hz * 1.0028f);
                for (j = j0; j < j0 + m; j++) {
                    float x, y = 0.0f, h;
                    ph += inc;
                    ph2 += inc2;
                    x = wti(t, ph) * 0.80f + wti(t, ph2) * 0.45f;
                    x = softclip(x * 0.8f);      /* (the amp that drives the tube) */
                    for (k = 0; k < 3; k++) {
                        z[2 * k] += ff[k] * z[2 * k + 1];
                        h = x - z[2 * k] - Q[k] * z[2 * k + 1];
                        z[2 * k + 1] += ff[k] * h;
                        y += z[2 * k + 1] * G[k] * (Q[k] * 1.55f);
                    }
                    y = (y * 1.15f + (x - z[6]) * 0.09f) * a0;
                    z[6] += (x - z[6]) * 0.35f;
                    z[7] += (y - z[7]) * 0.045f;   /* nothing under about 160 Hz */
                    y = (y - z[7]) * lv * 1.75f;
                    a0 += da;
                    hl[j] += y * gl;
                    hr[j] += y * gr;
                    hecho[j] += y * es;
                    hroom[j] += y * rs;
                }
            } else {
                float det = kd == LD_SAW ? 1.0042f : kd == LD_ROUND ? 1.0016f : 1.0035f, m2 = kd == LD_ROUND ? 0.35f : 0.8f;
                float fc, f, q = kd == LD_SAW ? 0.95f : 1.25f, z0 = v->z[0], z1 = v->z[1], z2 = v->z[2];
                if (v->held < 0.014f)
                    v->fe += (fm_maxf(v->fpk, v->fe) - v->fe) * 0.15f;
                else
                    v->fe *= fm_expf(-dt * 4.0f);
                fc = kd == LD_SAW ? (1350.0f + 1100.0f * v->vel) * (1.0f + 0.9f * v->fe) * (0.6f + 0.4f * fm_minf(v->held * 25.0f, 1.0f)) : kd == LD_ROUND ? 3600.0f + 2200.0f * v->vel : 1500.0f;
                f = svf(fm_maxf(fc * tonek, hz * 1.2f));
                inc2 = step32(hz * det);
                for (j = j0; j < j0 + m; j++) {
                    float x, h;
                    ph += inc;
                    ph2 += inc2;
                    x = wti(t, ph) + wti(t, ph2) * m2;
                    z0 += f * z1;
                    h = x - z0 - q * z1;
                    z1 += f * h;
                    z2 += (z0 - z2) * 0.045f;
                    h = (z0 - z2) * a0 * lv;
                    a0 += da;
                    hl[j] += h * gl;
                    hr[j] += h * gr;
                    hecho[j] += h * es;
                    hroom[j] += h * rs;
                }
                v->z[0] = z0, v->z[1] = z1, v->z[2] = z2;
            }
            v->ph = ph, v->ph2 = ph2;
            if (i == LN_TUNE)
                pk = a1;
            if (v->gate < 0 && v->env < 3e-4f) {
                v->on = 0;
                break;
            }
        }
    }
    lead_lvl = pk;
}

/* ------------------------------------------------------------- guitars --- */
/* a plucked string: a delay line a period long tuned by an allpass, a two-tap loss filter, struck with shaped noise;
 * heard partway along (a comb: the pickup, or the bridge of a wooden guitar). The electric one goes through a little
 * compression, the chorus and, when it has one, a wah that opens on each note; the nylon one through its body */
#define KG_N 512
typedef struct {
    float *buf;
    int w, k, mp;                                /* the write place; the period's whole samples; the pickup's */
    float c, b, g, prev, s1, ay;                 /* tuning, loss, decay, state */
    float env, last, dk, lvl;                    /* the attack; the last output; what is left of a cut note */
    float per, pick_up;
    int32_t gate, ham;                           /* ham: samples to a hammered note */
    uint8_t on, note, hnote;
} ks_t;
#define NGS 5                                    /* the licks' three strings in turn; two for the keys */
static float kg_buf[NGS][KG_N] EN_POOL;
static ks_t gs[NGS];
static int gs_cur, gk_cur, gtr_kind;
enum { GT_CLEAN, GT_WAH, GT_NYLON, GT_N };
static struct {
    float z0, z1, wv, hp, cp, b0, b1, b2, b3, lp;
} ga;

static void ks_tune(ks_t *v, float note)         /* the delay for a note: whole samples and the allpass's part */
{
    float per = HSR / mtof(note), d = per - v->b;
    v->per = per;
    v->k = (int)(d - 0.5f);
    if (v->k > KG_N - 3)
        v->k = KG_N - 3;
    d -= (float)v->k;
    v->c = (1.0f - d) / (1.0f + d);
    v->mp = (int)(per * v->pick_up) + 1;
}
static void ks_pluck(ks_t *v, float note, float vel, int32_t gate, float bright, float t60, float pick, float pickup, float edge, float scrape)
{
    const int M = KG_N - 1;
    float f0 = mtof(note), per = HSR / f0, rper = 1.0f / per, a, lp = 0.0f, mean = 0.0f;
    float rp = 1.0f / pick, rq = 1.0f / (1.0f - pick);
    int n, len = (int)per + 1, pass;
    v->dk = v->on ? v->last : 0.0f;              /* the note it cuts off: let down over a few milliseconds */
    v->b = 0.055f - 0.043f * bright;
    v->pick_up = pickup;
    ks_tune(v, note);
    v->g = fm_expf(-6.9078f / (t60 * f0));
    v->prev = v->s1 = v->ay = 0.0f;
    a = 0.20f + 0.72f * bright * (0.35f + 0.65f * vel);
    a = 1.0f - (1.0f - a) * (1.0f - a);
    for (pass = 0; pass < 2; pass++)             /* drawn aside at the pick's place, a little of its scrape (twice round, so */
        for (n = 0; n < len; n++) {              /* the smoothing wraps) */
            float pos = (float)n * rper, x = pos < pick ? pos * rp : (1.0f - pos) * rq;
            x = x * (1.0f - edge) + (pos < pick ? edge : -edge * pick * rq);
            x += noise() * scrape * a;
            lp += (x - lp) * a;
            v->buf[(v->w - 1 - n) & M] = lp;
            if (pass)
                mean += lp;
        }
    mean /= (float)len;
    for (n = 0; n < len; n++)
        v->buf[(v->w - 1 - n) & M] = (v->buf[(v->w - 1 - n) & M] - mean) * vel;
    v->env = 0.0f;
    v->gate = gate;
    v->note = (uint8_t)(note + 0.5f);
    v->ham = 0;
    v->on = 1;
    v->lvl = vel;
}
static void ks_damp(ks_t *v, float sec) { v->g = fm_minf(v->g, fm_expf(-6.9078f / (sec * mtof((float)v->note)))); }

/* a string's n samples added to out */
static void ks_run(ks_t *v, float *out, uint32_t n, float ek, float rel)
{
    const int M = KG_N - 1;
    float *buf = v->buf, c, b = v->b, b1 = 1.0f - b, g, prev = v->prev, s1 = v->s1, ay = v->ay, env = v->env;
    float dk = v->dk, peak = 0.0f, y = 0.0f;
    int w = v->w, k, mp;
    uint32_t j;
    if (!v->on)
        return;
    if (v->ham > 0) {                            /* hammered on, or slid: the same string, a fret or two up */
        v->ham -= (int32_t)n;
        if (v->ham <= 0) {
            v->note = v->hnote;
            ks_tune(v, (float)v->note);
        }
    }
    if (v->gate > 0) {
        v->gate -= (int32_t)n;
        if (v->gate <= 0) {
            v->gate = 0;
            ks_damp(v, rel);
        }
    }
    c = v->c, g = v->g, k = v->k, mp = v->mp;
    b *= g, b1 *= g;
    for (j = 0; j < n; j++) {
        float s = buf[(w - k) & M], ax = c * (s - ay) + s1, o = b1 * ax + b * prev;
        s1 = s;
        prev = ay = ax;
        buf[w] = o;
        o -= buf[(w - mp) & M];
        w = (w + 1) & M;
        env += (1.0f - env) * ek;
        dk *= 0.985f;
        y = o * env + dk;
        out[j] += y;
        o = fm_fabsf(o);
        peak = o > peak ? o : peak;
    }
    v->w = w, v->prev = prev, v->s1 = s1, v->ay = ay, v->env = env, v->dk = fm_fabsf(dk) < 1e-6f ? 0.0f : dk, v->last = y;
    v->lvl = peak;
    if (peak < 8e-4f && fm_fabsf(dk) < 2e-4f) {
        v->on = 0;
        v->last = v->dk = 0.0f;
    }
}

static void gtr_on(int key, int note, float vel, int32_t gate, int slide)
{
    ks_t *v;
    int nt = note;
    while (nt < 45)
        nt += 12;
    while (nt > 88)
        nt -= 12;
    note = nt;
    if (!key) {
        if (gs[gs_cur].on)                       /* one line: the note before is let go as the next comes */
            ks_damp(&gs[gs_cur], gtr_kind == GT_NYLON ? 0.30f : 0.14f);
        gs_cur = (gs_cur + 1) % 3;
        v = &gs[gs_cur];
        en_hits[HIT_GTR]++;
    } else {
        gk_cur ^= 1;
        v = &gs[3 + gk_cur];
    }
    if (slide && pf(P_GLIDE) > 0.05f)
        nt = note - 2;
    if (gtr_kind == GT_NYLON)
        ks_pluck(v, (float)nt, vel, gate >> 1, 0.34f + 0.22f * vel, fm_clampf(3.4f * fm_exp2f(-((float)note - 45.0f) * (1.0f / 18.0f)), 0.9f, 3.4f), 0.22f, 0.10f, 0.20f, 0.12f);
    else
        ks_pluck(v, (float)nt, vel, gate >> 1, 0.42f + 0.28f * vel, fm_clampf(4.5f * fm_exp2f(-((float)note - 45.0f) * (1.0f / 20.0f)), 1.3f, 4.5f), 0.19f, 0.13f, 0.45f, 0.06f);
    if (nt != note) {
        v->hnote = (uint8_t)note;
        v->ham = (int32_t)(0.075f * HSR);
    }
    ga.wv = 1.0f;
    en_notes_played++;
}
static float gtr_lvl;
static void render_gtr(uint32_t n)
{
    int s, any = 0, nylon = gtr_kind == GT_NYLON;
    uint32_t j0, j;
    float w = pf(P_WIDTH), lv = (nylon ? 1.55f : 0.92f) * mixg[MX_LEAD] * fade, pk = 0.0f, ek = nylon ? 0.10f : 0.16f;
    float gl = 1.0f + 0.42f * w, gr = 1.0f - 0.42f * w, lp = hpole((nylon ? 4200.0f : 6800.0f) * tonek);
    for (s = 0; s < NGS; s++)
        any |= gs[s].on;
    if (!any && fm_fabsf(ga.z1) + fm_fabsf(ga.lp) < 1e-5f) {
        gtr_lvl = 0.0f;
        return;
    }
    for (j0 = 0; j0 < n; j0 += SUB) {
        uint32_t m = n - j0 < SUB ? n - j0 : SUB;
        float *t = tb0 + j0, f, f2;
        for (j = 0; j < m; j++)
            t[j] = 0.0f;
        for (s = 0; s < NGS; s++)
            ks_run(&gs[s], t, m, ek, nylon ? 0.12f : 0.09f);
        if (nylon) {                             /* the body: two bumps, the top let down */
            f = svf(205.0f), f2 = svf(410.0f);
            for (j = 0; j < m; j++) {
                float x = t[j], h;
                ga.b0 += f * ga.b1;
                h = x - ga.b0 - 0.30f * ga.b1;
                ga.b1 += f * h;
                ga.b2 += f2 * ga.b3;
                h = x - ga.b2 - 0.34f * ga.b3;
                ga.b3 += f2 * h;
                x = x * 0.80f + ga.b1 * 0.20f + ga.b3 * 0.16f;
                ga.lp += (x - ga.lp) * lp;
                ga.hp += (ga.lp - ga.hp) * 0.030f;
                x = (ga.lp - ga.hp) * lv;
                t[j] = x;
            }
        } else {
            float wah = gtr_kind == GT_WAH ? 0.75f : 0.0f, dry = 1.0f - 0.55f * wah;
            ga.wv *= fm_expf(-(float)m / (0.22f * HSR));
            ga.z0 *= 1.0f;
            f = svf(480.0f + 1500.0f * ga.wv * (1.0f - 0.75f * ga.wv) * 2.6f);   /* open and shut again */
            for (j = 0; j < m; j++) {
                float x = t[j], h, a = fm_fabsf(x);
                ga.cp += (a - ga.cp) * (a > ga.cp ? 0.02f : 0.0006f);   /* evened out, as a compressor pedal does */
                x *= 1.0f / (0.22f + 1.5f * ga.cp) * 0.45f;
                ga.z0 += f * ga.z1;
                h = x - ga.z0 - 0.32f * ga.z1;
                ga.z1 += f * h;
                x = x * dry + ga.z1 * wah;
                ga.lp += (x - ga.lp) * lp;
                ga.hp += (ga.lp - ga.hp) * 0.050f;
                t[j] = (ga.lp - ga.hp) * lv * 0.75f;
            }
        }
        for (j = 0; j < m; j++) {
            float x = t[j];
            hl[j0 + j] += x * gl;
            hr[j0 + j] += x * gr;
            hecho[j0 + j] += x * 0.42f;
            hroom[j0 + j] += x * 0.38f;
            if (!nylon)
                hcho[j0 + j] += x * 0.45f;
            pk = fm_maxf(pk, fm_fabsf(x));
        }
    }
    gtr_lvl = pk;
}

/* ------------------------------------------------------ electric pianos --- */
/* two FM pairs a note: the body, its own frequency bent by itself (the bark: up with the velocity, falling to a floor),
 * and beside it, a hair sharp, one struck by a high partial that is gone in a moment (the glass, or the tine). The
 * first instant is louder and settles; the low notes ring longest */
typedef struct {
    const char *name;
    float ba, bv, bf, bd;                        /* the bark: at rest, by velocity, its floor, its time (s) */
    float g2, ta, tv, td;                        /* the second pair's level; the strike: base, by velocity, time */
    uint8_t r1, r2, r3;                          /* the strike's partial: low, middle, high notes */
    float t60, bloom, cho, trem, lp, gain;
} ep_t;
enum { EP_GLASS, EP_TINE, EP_DARK, EP_N };
static const ep_t EPS[EP_N] = {
    {"glass", 0.34f, 1.25f, 0.27f, 0.85f, 0.85f, 0.42f, 1.95f, 0.130f, 14, 14, 7, 7.0f, 0.25f, 0.85f, 0.0f, 9500.0f, 0.92f},
    {"tine", 0.42f, 1.85f, 0.36f, 0.42f, 0.22f, 0.20f, 1.60f, 0.040f, 9, 7, 5, 8.0f, 0.60f, 0.35f, 0.20f, 6200.0f, 1.20f},
    {"dark", 0.32f, 1.00f, 0.26f, 0.50f, 0.30f, 0.08f, 0.55f, 0.060f, 5, 4, 3, 8.5f, 0.40f, 0.55f, 0.34f, 3400.0f, 1.32f},
};
#define NKV 12
typedef struct {
    uint32_t ph, ph2, inc, inc2;
    float amp, dec, ex, exd, idx, ifl, idd, st, std, att, atti, env, ek, gl, gr;
    int32_t gate;                                /* samples the key is held; < 0: by the player; 0 up */
    uint8_t note, on, player, r;
} kv_t;
static kv_t kv[NKV];
static int ep_i;
static float ep_trem, ep_hl, ep_hr, ep_ll, ep_lr, ep_lvl;

static void key_on(int note, float vel, int32_t gate, int player)
{
    const ep_t *e = &EPS[ep_i];
    kv_t *v = 0;
    int i;
    float f, t60, lo, lowest = 1e9f, p;
    vel = fm_clampf(vel, 0.03f, 1.0f);
    for (i = 0; i < NKV; i++)                    /* the same key again: its old sound let go quickly */
        if (kv[i].on && kv[i].note == note)
            kv[i].ek = fm_minf(kv[i].ek, htau(0.03f));
    for (i = 0; i < NKV && !v; i++)
        if (!kv[i].on)
            v = &kv[i];
    if (!v)
        for (i = 0; i < NKV; i++) {              /* else the quietest */
            float l = kv[i].amp * kv[i].env * (kv[i].gate == 0 ? 0.4f : 1.0f) * (kv[i].player ? 4.0f : 1.0f);
            if (l < lowest) {
                lowest = l;
                v = &kv[i];
            }
        }
    f = mtof((float)note);
    lo = fm_clampf((60.0f - (float)note) * (1.0f / 24.0f), -1.0f, 1.0f);   /* 1 low, 0 middle C */
    v->inc = step32(f);
    v->inc2 = step32(f * 1.0018f);
    v->ph = v->ph2 = 0;
    t60 = fm_clampf(e->t60 * fm_exp2f(-((float)note - 40.0f) * (1.0f / 20.0f)), 1.4f, 9.0f);
    v->dec = fm_expf(-6.9078f / (t60 * HSR));
    v->amp = (0.10f + 0.90f * fm_powf(vel, 1.35f)) * (1.0f - 0.18f * fm_maxf(-lo, 0.0f)) * 0.20f;
    v->ex = e->bloom * (0.5f + vel);
    v->exd = htau(0.10f + 0.06f * fm_maxf(lo, 0.0f));
    v->idx = (e->ba + e->bv * vel * vel) * (1.0f + 0.35f * lo) * (0.75f + 0.25f * tonek) * RAD;
    v->ifl = e->bf * (1.0f + 0.5f * lo) * RAD;
    v->idd = htau(e->bd);
    v->r = note < 54 ? e->r1 : note < 70 ? e->r2 : e->r3;
    if (f * (float)v->r > 7500.0f)
        v->r = (uint8_t)(f * 7.0f > 7500.0f ? 4 : 7);
    v->st = (e->ta + e->tv * vel * vel) * (0.65f + 0.35f * tonek) * (1.0f - 0.25f * fm_maxf(-lo, 0.0f)) * RAD * 0.80f;
    v->std = htau(e->td * (1.0f + 0.5f * (1.0f - vel)));
    v->att = 0.0f;
    v->atti = 1.0f / ((0.0011f + 0.0040f * (1.0f - vel)) * HSR);
    v->env = 1.0f;
    v->ek = 1.0f;
    p = fm_clampf(((float)note - 62.0f) * (1.0f / 48.0f), -0.3f, 0.3f) * (0.4f + pf(P_WIDTH));
    v->gl = 1.0f - p;
    v->gr = 1.0f + p;
    v->gate = gate < 0 ? -1 : gate >> 1;
    v->note = (uint8_t)note;
    v->player = (uint8_t)player;
    v->on = 1;
    en_notes_played++;
}
static void key_up(kv_t *v)
{
    v->gate = 0;
    v->ek = fm_minf(v->ek, htau(fm_clampf(0.07f + 0.05f * (72.0f - (float)v->note) * (1.0f / 30.0f), 0.05f, 0.13f)));
}
static void render_keys(uint32_t n)
{
    const ep_t *e = &EPS[ep_i];
    int i;
    uint32_t j;
    float lv = e->gain * 0.95f * mixg[MX_KEYS] * fade, sum = 0.0f, t, hp = hpole(95.0f), lp = hpole(fm_minf(e->lp * tonek, 9500.0f)), dc = e->cho;
    for (j = 0; j < n; j++)
        tb0[j] = tb1[j] = 0.0f;
    for (i = 0; i < NKV; i++) {
        kv_t *v = &kv[i];
        uint32_t ph = v->ph, ph2 = v->ph2, inc = v->inc, inc2 = v->inc2, r = v->r;
        float amp = v->amp, dec = v->dec, ex = v->ex, exd = v->exd, idx = v->idx, ifl = v->ifl, idd = v->idd, st = v->st, std = v->std;
        float att = v->att, atti = v->atti, env = v->env, ek = v->ek, gl = v->gl, gr = v->gr, g2 = e->g2;
        if (!v->on)
            continue;
        for (j = 0; j < n; j++) {
            float a = amp * (1.0f + ex) * env * att, y;
            y = sn32(ph + ((uint32_t)(int32_t)(idx * sn32(ph)) << 1));
            if (st > 1e5f)
                y += g2 * sn32(ph2 + ((uint32_t)(int32_t)(st * sn32(ph * r)) << 1));
            else
                y += g2 * sn32(ph2);
            y *= a;
            tb0[j] += y * gl;
            tb1[j] += y * gr;
            ph += inc;
            ph2 += inc2;
            amp *= dec;
            ex *= exd;
            idx = ifl + (idx - ifl) * idd;
            st *= std;
            env *= ek;
            att += atti;
            att = att > 1.0f ? 1.0f : att;
        }
        v->ph = ph, v->ph2 = ph2, v->amp = amp, v->ex = ex, v->idx = idx, v->st = st, v->att = att, v->env = env;
        sum += amp * env;
        if (v->gate > 0) {
            v->gate -= (int32_t)n;
            if (v->gate <= 0)
                key_up(v);
        }
        if (amp * env < 4e-5f || (ek < 1.0f && env < 1e-3f))
            v->on = 0;
    }
    ep_lvl = sum;
    if (sum == 0.0f && fm_fabsf(ep_ll) + fm_fabsf(ep_lr) < 1e-6f)
        return;
    t = e->trem * sn(ep_trem);                   /* the suitcase's tremolo: left and right in turn */
    ep_trem = wrap1(ep_trem + 4.4f * (float)n / HSR);
    for (j = 0; j < n; j++) {
        float l = tb0[j] * (1.0f - t), r = tb1[j] * (1.0f + t);
        ep_hl += (l - ep_hl) * hp;
        ep_hr += (r - ep_hr) * hp;
        ep_ll += (l - ep_hl - ep_ll) * lp;
        ep_lr += (r - ep_hr - ep_lr) * lp;
        l = ep_ll * lv;
        r = ep_lr * lv;
        hl[j] += l * (1.0f - 0.3f * dc);
        hr[j] += r * (1.0f - 0.3f * dc);
        r = (l + r) * 0.5f;
        hcho[j] += r * dc;
        hroom[j] += r * 0.30f;
        hecho[j] += r * 0.05f;
    }
}

/* --------------------------------------------------------------- the pad --- */
typedef struct {
    const char *name;
    uint8_t w;
    float det, fc, lfo, a, r, gain;
} pad_t;
enum { PD_WARM, PD_STRINGS, PD_OOH, PD_N };
static const pad_t PADS[PD_N] = {
    {"warm pad", W_SAW, 0.0052f, 1000.0f, 0.40f, 0.55f, 1.10f, 0.150f},
    {"strings", W_STR, 0.0035f, 2900.0f, 0.20f, 0.34f, 0.80f, 0.100f},
    {"oohs", W_CHO, 0.0048f, 2600.0f, 0.15f, 0.42f, 0.90f, 0.130f},
};
#define NPV 9
typedef struct {
    uint32_t ph, ph2;
    float env, vel, amt, pan;
    int32_t gate;
    uint8_t on, note, player;
} pv_t;
static pv_t pv[NPV];
static int pad_i;
static float pad_z[6], pad_lfo, pad_open = 1.0f, pad_open_t = 1.0f, pad_lvl;
static void pad_on(int note, float vel, int player)
{
    int i;
    pv_t *v = 0;
    float lowest = 1e9f;
    for (i = 0; i < NPV; i++)                    /* a note both chords share is held through */
        if (pv[i].on && pv[i].note == note && pv[i].player == player) {
            pv[i].gate = -1;
            pv[i].vel = vel;
            return;
        }
    for (i = 0; i < NPV && !v; i++)
        if (!pv[i].on)
            v = &pv[i];
    if (!v)
        for (i = 0; i < NPV; i++)
            if (pv[i].env < lowest) {
                lowest = pv[i].env;
                v = &pv[i];
            }
    if (!v->on)
        v->env = 0.0f;
    v->ph = xs(&rng);
    v->ph2 = xs(&rng);
    v->note = (uint8_t)note;
    v->vel = vel;
    v->gate = -1;
    v->pan = (note & 1 ? 0.45f : -0.45f);
    v->player = (uint8_t)player;
    v->on = 1;
}
static void pads_lift(const uint8_t *keep)       /* the chord before: what the next one doesn't want */
{
    int i, k;
    for (i = 0; i < NPV; i++) {
        int hold = 0;
        for (k = 0; keep && k < 4; k++)
            hold |= keep[k] == pv[i].note;
        if (pv[i].on && !pv[i].player && !hold)
            pv[i].gate = 0;
    }
}
static void render_pad(uint32_t n)
{
    const pad_t *p = &PADS[pad_i];
    int i, any = 0;
    uint32_t j;
    float lv = p->gain * mixg[MX_KEYS] * fade, f, q = 1.15f, sum = 0.0f, aa, rr, w = pf(P_WIDTH);
    for (i = 0; i < NPV; i++)
        any |= pv[i].on;
    if (!any && fm_fabsf(pad_z[1]) + fm_fabsf(pad_z[3]) < 1e-5f) {
        pad_lvl = 0.0f;
        return;
    }
    for (j = 0; j < n; j++)
        tb0[j] = tb1[j] = 0.0f;
    aa = 1.0f - fm_expf(-(float)n / (p->a * HSR));
    rr = 1.0f - fm_expf(-(float)n / (p->r * 0.45f * HSR));
    for (i = 0; i < NPV; i++) {
        pv_t *v = &pv[i];
        const float *t;
        float a0, a1, da, hz, gl, gr;
        uint32_t ph = v->ph, ph2 = v->ph2, inc, inc2;
        if (!v->on)
            continue;
        t = WT[p->w][wband((float)v->note + 2.0f)];
        hz = mtof((float)v->note);
        inc = step32(hz * (1.0f - p->det * 0.5f));
        inc2 = step32(hz * (1.0f + p->det * 0.5f));
        a0 = v->env;
        a1 = v->gate < 0 ? a0 + (v->vel - a0) * aa : a0 - a0 * rr;
        da = (a1 - a0) / (float)n;
        gl = 1.0f - v->pan * w, gr = 1.0f + v->pan * w;
        for (j = 0; j < n; j++) {
            float x = wti(t, ph) * a0, y = wti(t, ph2) * a0;
            tb0[j] += x * gl + y * 0.6f;
            tb1[j] += y * gr + x * 0.6f;
            ph += inc;
            ph2 += inc2;
            a0 += da;
        }
        v->ph = ph, v->ph2 = ph2, v->env = a1;
        sum += a1;
        if (v->gate == 0 && a1 < 1e-3f)
            v->on = 0;
    }
    pad_lvl = sum;
    pad_lfo = wrap1(pad_lfo + 0.09f * (float)n / HSR);
    pad_open += (pad_open_t - pad_open) * fm_minf((float)n * (1.0f / (1.4f * HSR)), 1.0f);
    f = svf(p->fc * tonek * pad_open * fm_exp2f(p->lfo * sn(pad_lfo)));
    for (j = 0; j < n; j++) {
        float h, l, r;
        pad_z[0] += f * pad_z[1];
        h = tb0[j] - pad_z[0] - q * pad_z[1];
        pad_z[1] += f * h;
        pad_z[2] += f * pad_z[3];
        h = tb1[j] - pad_z[2] - q * pad_z[3];
        pad_z[3] += f * h;
        pad_z[4] += (pad_z[0] - pad_z[4]) * 0.055f;   /* nothing under about 200 Hz */
        pad_z[5] += (pad_z[2] - pad_z[5]) * 0.055f;
        l = (pad_z[0] - pad_z[4]) * lv;
        r = (pad_z[2] - pad_z[5]) * lv;
        h = (l - r) * 0.35f * w;                 /* wide */
        hl[j] += l * 0.8f + h;
        hr[j] += r * 0.8f - h;
        hcho[j] += (l + r) * 0.20f;
        hroom[j] += (l + r) * 0.34f;
    }
}

/* -------------------------------------------------------------- the bass --- */
/* a sine an octave under its own saw, through a filter that shuts after each note; a little saturation so it is heard
 * on small speakers. One voice: tied notes slide */
typedef struct {
    const char *name;
    float sub, oct, saw, fc, fenv, fdec, dec, sus, drive, gain;
} bass_t;
enum { BS_SUB, BS_SYNTH, BS_ROUND, BS_N };
static const bass_t BASSES[BS_N] = {
    {"sub", 1.0f, 0.20f, 0.38f, 440.0f, 1.0f, 0.12f, 2.6f, 0.80f, 1.5f, 0.225f},
    {"synth", 0.85f, 0.14f, 0.55f, 360.0f, 2.2f, 0.20f, 1.5f, 0.66f, 1.6f, 0.235f},
    {"round", 0.90f, 0.32f, 0.34f, 440.0f, 1.3f, 0.10f, 1.1f, 0.55f, 1.35f, 0.265f},
};
static struct {
    uint32_t ph, ph2;
    float cur, tgt, gk, env, vel, fe, dk, z0, z1, lp, held;
    int32_t gate;
    uint8_t on;
} bs;
static int bass_i;
static void bass_on(int note, float vel, int32_t gate, int slide)
{
    int leg = bs.on && bs.gate > -(int32_t)(0.03f * HSR) && bs.env > 0.05f;
    float g = pf(P_GLIDE) * 2.0f;
    bs.tgt = (float)note;
    if (!bs.on) {
        bs.ph = bs.ph2 = 0;
        bs.env = 0.0f;
    }
    if (slide && leg && g > 0.05f) {
        bs.gk = 1.0f - fm_expf(-(float)SUB / ((0.012f + 0.040f * g) * HSR));
    } else {
        bs.cur = leg ? bs.cur : bs.tgt;
        bs.gk = 1.0f - fm_expf(-(float)SUB / (0.006f * HSR));
        bs.fe = 1.0f;
        bs.dk = 1.0f;
        bs.held = 0.0f;
    }
    bs.vel = vel;
    bs.gate = gate >> 1;
    bs.on = 1;
    en_bass_note = (uint8_t)note;
    en_hits[HIT_BASS]++;
    en_notes_played++;
}
static void render_bass(uint32_t n)
{
    const bass_t *b = &BASSES[bass_i];
    uint32_t j0, j;
    float lv = b->gain * mixg[MX_BASS] * fade, hp = hpole(30.0f);
    if (!bs.on)
        return;
    for (j0 = 0; j0 < n; j0 += SUB) {
        uint32_t m = n - j0 < SUB ? n - j0 : SUB, ph = bs.ph, ph2 = bs.ph2, inc;
        float a0 = bs.env, a1, da, et, f, hz, dt = (float)m * (1.0f / HSR), z0 = bs.z0, z1 = bs.z1, lp = bs.lp;
        bs.cur += (bs.tgt - bs.cur) * bs.gk;
        bs.held += dt;
        bs.fe *= fm_expf(-dt / b->fdec);
        bs.dk = b->sus + (bs.dk - b->sus) * fm_expf(-dt / b->dec);
        et = bs.gate > 0 ? bs.vel * bs.dk : 0.0f;
        bs.gate -= (int32_t)m;
        a1 = a0 + (et - a0) * (et > a0 ? 1.0f - fm_expf(-dt * 260.0f) : 1.0f - fm_expf(-dt * 28.0f));
        bs.env = a1;
        da = (a1 - a0) / (float)m;
        hz = mtof(bs.cur);
        inc = step32(hz);
        f = svf(b->fc * tonek * (1.0f + b->fenv * bs.fe * (0.5f + bs.vel)));
        for (j = j0; j < j0 + m; j++) {
            float x, h;
            ph += inc;
            ph2 += inc;
            z0 += f * z1;
            h = wti(WT[W_SAW][0], ph2) - z0 - 1.1f * z1;
            z1 += f * h;
            x = sn32(ph) * b->sub + sn32(ph << 1) * b->oct + z0 * b->saw;
            x = softclip(x * a0 * b->drive) * lv;
            a0 += da;
            lp += (x - lp) * hp;
            x -= lp;
            hl[j] += x;
            hr[j] += x;
        }
        bs.ph = ph, bs.ph2 = ph2, bs.z0 = z0, bs.z1 = z1, bs.lp = lp;
        if (bs.gate < 0 && bs.env < 3e-4f) {
            bs.on = 0;
            break;
        }
    }
}

/* ------------------------------------------------------------- the drums --- */
/* the machine, at the full rate */
typedef struct {
    const char *name;
    float kf0, kf1, kpd, kad, kcl, kg;           /* kick: from, to (Hz), the sweep's time, the decay, the click */
    uint8_t back;                                /* the backbeat: BK_* */
    float bg;                                    /* ... its level */
    float hf, hcd, hod, hmet, hg;                /* hats: band, closed and open decays, metal against noise */
} kit_t;
enum { BK_SNAP, BK_CLAP, BK_SNARE, BK_RIM };
enum { KT_SNAP, KT_LONG, KT_CRISP, KT_RIM, KT_SOFT, KT_N };
static const kit_t KIT[KT_N] = {
    {"snaps", 128.0f, 50.0f, 0.022f, 0.34f, 0.16f, 0.94f, BK_SNAP, 1.00f, 7200.0f, 0.022f, 0.16f, 0.50f, 0.30f},
    {"long kick", 132.0f, 45.0f, 0.026f, 0.62f, 0.14f, 0.98f, BK_CLAP, 0.80f, 7700.0f, 0.018f, 0.14f, 0.60f, 0.28f},
    {"crisp", 165.0f, 54.0f, 0.018f, 0.24f, 0.30f, 0.94f, BK_SNARE, 0.84f, 7500.0f, 0.020f, 0.15f, 0.55f, 0.30f},
    {"rim", 120.0f, 51.0f, 0.022f, 0.30f, 0.08f, 0.88f, BK_RIM, 0.95f, 6800.0f, 0.024f, 0.18f, 0.35f, 0.25f},
    {"soft", 118.0f, 48.0f, 0.026f, 0.36f, 0.05f, 0.90f, BK_SNAP, 0.85f, 6400.0f, 0.026f, 0.18f, 0.25f, 0.25f},
};
static int kit_i;
#define DSTEP(hz) ((uint32_t)(int32_t)((hz) * (4294967296.0f / EN_SR)))
static struct {
    float f, f1, pd, amp, ad, click;
    uint32_t ph;
} kick;
typedef struct {                                 /* snaps, claps, snares: hands or wires through two bands */
    float v, amp, dec, tail, tdec, lo, bd, lo2, bd2, f, f2, q, mix2, body, bdec, hp, att;
    uint32_t ph, inc;
    int n, t, gap;
    uint8_t kind;
} back_t;
static back_t bk[2];
static int bk_cur;
static struct {
    float amp, dec, nz;
    uint32_t ph, ph2, i1, i2;
} rim;
static struct {
    float amp, dec, f, lo, bd, met, att;
    uint32_t ph[5], inc[5];
    int r;                                       /* strokes still to come in a roll */
    int32_t rt, rgap;
    float rv, rd;
} hat;
static struct {
    float amp, t, lo, bd;
} shk;
static struct {
    float amp, dec, bend;
    uint32_t ph, ph2;
    float hz, nz;
} cng[2];
#define NCH 6
static struct {                                  /* the bar chimes: a hand drawn along them */
    float amp[NCH], dec[NCH];
    uint32_t ph[NCH], ph2[NCH], inc[NCH], inc2[NCH];
    int left, n, dir, cur;
    int32_t wait;
    float vel;
} chm;
static const float HAT_R[5] = {1.0f, 1.3420f, 1.2312f, 1.6532f, 1.9523f};

static void hat_hit(float v, float dec)
{
    const kit_t *k = &KIT[kit_i];
    int i;
    hat.amp = v;
    hat.dec = tau(dec);
    hat.att = 0.0f;
    hat.f = 2.0f * fm_sinf(FM_PI * fm_minf(k->hf * (0.8f + 0.2f * tonek), 9000.0f) / (2.0f * EN_SR));
    for (i = 0; i < 5; i++)
        hat.inc[i] = DSTEP(k->hf * 0.52f * HAT_R[i]);
}
static void drum_on(int c, float v, int32_t gate)
{
    const kit_t *k = &KIT[kit_i];
    switch (c) {
    case 'K':
        kick.f = k->kf0 * (0.9f + 0.2f * v);
        kick.f1 = k->kf1;
        kick.pd = tau(k->kpd);
        kick.ad = tau(k->kad * (0.75f + 0.25f * v));
        if (kick.amp < 0.08f)
            kick.ph = 0;
        kick.amp = v * k->kg;
        kick.click = k->kcl * v * v;
        en_hits[HIT_KICK]++;
        break;
    case 'S': case 'g': {                        /* the backbeat: the kit's; g a ghost of it */
        back_t *b = &bk[bk_cur ^= 1];
        if (k->back == BK_RIM) {
            drum_on('c', v, 0);
            break;
        }
        b->kind = k->back;
        b->amp = b->v = v * k->bg;
        b->tail = 0.0f;
        b->body = 0.0f;
        b->att = 0.0f;
        b->t = 0;
        b->hp = 0.0f;
        if (k->back == BK_SNAP) {                /* two or three people, not quite together: a dry knock near 1.7 kHz */
            b->f = 2.0f * fm_sinf(FM_PI * 1750.0f / EN_SR), b->f2 = 2.0f * fm_sinf(FM_PI * 3300.0f / EN_SR);
            b->q = 0.16f, b->mix2 = 0.55f;
            b->dec = tau(0.0055f), b->tdec = tau(0.060f);
            b->n = c == 'g' ? 0 : 2, b->gap = (int)(0.0062f * EN_SR);
        } else if (k->back == BK_CLAP) {
            b->f = 2.0f * fm_sinf(FM_PI * 1150.0f / EN_SR), b->f2 = 2.0f * fm_sinf(FM_PI * 2600.0f / EN_SR);
            b->q = 0.50f, b->mix2 = 0.50f;
            b->dec = tau(0.0060f), b->tdec = tau(0.085f);
            b->n = c == 'g' ? 0 : 3, b->gap = (int)(0.0098f * EN_SR);
        } else {
            b->f = 2.0f * fm_sinf(FM_PI * 2100.0f / EN_SR), b->f2 = 2.0f * fm_sinf(FM_PI * 5200.0f / EN_SR);
            b->q = 0.95f, b->mix2 = 0.75f;
            b->dec = tau(0.014f), b->tdec = tau(0.125f);
            b->n = 0, b->gap = 200;
            b->tail = 0.55f * b->amp;
            b->body = 0.8f * b->amp;
            b->bdec = tau(0.055f);
            b->inc = DSTEP(192.0f);
            b->ph = 0;
        }
        en_hits[HIT_SNAP]++;
        break;
    }
    case 'c':                                    /* a rim: two knocks of wood */
        rim.amp = v * 0.95f;
        rim.nz = v * 0.5f;
        rim.dec = tau(0.020f);
        rim.ph = rim.ph2 = 0;
        rim.i1 = DSTEP(1730.0f), rim.i2 = DSTEP(465.0f);
        en_hits[HIT_SNAP]++;
        break;
    case 'x': hat.r = 0; hat_hit(v, k->hcd); en_hits[HIT_HAT]++; break;
    case 'o': hat.r = 0; hat_hit(v, k->hod); en_hits[HIT_HAT]++; break;
    case 'r': case 't':                          /* a roll: two, or three, strokes in the time it is given */
        hat.r = c == 't' ? 2 : 1;
        hat.rgap = gate / (c == 't' ? 3 : 2);
        hat.rt = hat.rgap;
        hat.rv = v;
        hat.rd = k->hcd * 0.8f;
        hat_hit(v, hat.rd);
        en_hits[HIT_HAT]++;
        break;
    case 's': shk.amp = v; shk.t = 0.0f; en_hits[HIT_PERC]++; break;
    case 'h': case 'l': {
        int i = c == 'l';
        cng[i].hz = i ? 188.0f : 262.0f;
        cng[i].amp = v;
        cng[i].bend = 0.16f * v;
        cng[i].dec = tau(i ? 0.16f : 0.11f);
        cng[i].nz = v;
        cng[i].ph = cng[i].ph2 = 0;
        en_hits[HIT_PERC]++;
        break;
    }
    case 'w': case 'W':                          /* chimes, up or down */
        chm.left = 20;
        chm.n = 0;
        chm.dir = c == 'w';
        chm.wait = 0;
        chm.vel = v;
        en_hits[HIT_PERC]++;
        break;
    default: break;
    }
}

#define DR_OFF 1.2e-3f                           /* a drum this quiet is over */
static void render_drums(uint32_t n)             /* adds to bufl, bufr and rsend */
{
    const kit_t *k = &KIT[kit_i];
    uint32_t j;
    int i;
    float lv = 0.42f * mixg[MX_DRUM] * fade, w = pf(P_WIDTH), hlw = 1.0f - 0.30f * w, hrw = 1.0f + 0.30f * w;
    int noisy = bk[0].amp + bk[0].tail > DR_OFF || bk[1].amp + bk[1].tail > DR_OFF || hat.amp > DR_OFF || hat.r || shk.amp > DR_OFF;
    for (j = 0; j < n; j++)
        rsend[j] = 0.0f;
    if (kick.amp > DR_OFF)
        for (j = 0; j < n; j++) {
            float x;
            kick.f = kick.f1 + (kick.f - kick.f1) * kick.pd;
            kick.ph += DSTEP(kick.f);
            x = softclip(sn32(kick.ph) * kick.amp * 1.3f);
            x += noise() * kick.click * 0.5f;
            kick.amp *= kick.ad;
            kick.click *= 0.984f;
            x *= lv * 1.05f;
            bufl[j] += x;
            bufr[j] += x;
        }
    if (noisy)
        for (j = 0; j < n; j++)
            tbn[j] = noise();
    for (i = 0; i < 2; i++) {
        back_t *b = &bk[i];
        float g = b->kind == BK_SNAP ? 1.75f : b->kind == BK_CLAP ? 1.12f : 0.74f, rs = b->kind == BK_SNARE ? 0.30f : 0.46f;
        if (b->amp + b->tail + b->body < DR_OFF)
            continue;
        for (j = 0; j < n; j++) {
            float x = tbn[j], h, y;
            b->att = fm_minf(b->att + 1.0f / 14.0f, 1.0f);
            x *= (b->amp + b->tail * 0.5f) * b->att;
            b->lo += b->f * b->bd;
            h = x - b->lo - b->q * b->bd;
            b->bd += b->f * h;
            b->lo2 += b->f2 * b->bd2;
            h = x - b->lo2 - b->q * 1.3f * b->bd2;
            b->bd2 += b->f2 * h;
            y = (b->bd + b->bd2 * b->mix2) * (0.35f + 0.65f * b->q) + h * (b->kind == BK_SNARE ? 0.34f : 0.10f);
            b->amp *= b->dec;
            b->tail *= b->tdec;
            if (b->n > 0 && ++b->t >= b->gap) {  /* the next pair of hands */
                b->t = 0;
                b->n--;
                b->amp = b->v * (b->n ? 0.72f : 0.95f);
                if (!b->n)
                    b->tail = b->amp * (b->kind == BK_SNAP ? 0.35f : 0.60f);
            }
            if (b->body > DR_OFF) {
                y += sn32(b->ph) * b->body * 0.9f;
                b->ph += b->inc;
                b->body *= b->bdec;
            }
            b->hp += (y - b->hp) * 0.022f;
            y = (y - b->hp) * lv * g;
            bufl[j] += y * (i ? 0.97f : 1.03f);
            bufr[j] += y * (i ? 1.03f : 0.97f);
            rsend[j] += y * rs;
        }
    }
    if (rim.amp > DR_OFF)
        for (j = 0; j < n; j++) {
            float y = (sn32(rim.ph) * 0.55f + sn32(rim.ph2) * 0.45f + noise() * rim.nz * 0.5f) * rim.amp * lv * 0.80f;
            rim.ph += rim.i1;
            rim.ph2 += rim.i2;
            rim.nz *= 0.985f;
            rim.amp *= rim.dec;
            bufl[j] += y * 1.08f;
            bufr[j] += y * 0.92f;
            rsend[j] += y * 0.42f;
        }
    if (hat.amp > DR_OFF || hat.r) {
        float f = hat.f, met = hat.met = k->hmet * 0.30f, nz = 1.0f - k->hmet * 0.6f, g = k->hg * lv * 3.1f;
        for (j = 0; j < n; j++) {
            float x, h;
            if (hat.r && --hat.rt <= 0) {
                hat.rt = hat.rgap;
                hat.r--;
                hat_hit(hat.rv * (hat.r ? 0.80f : 0.92f), hat.rd);
                f = hat.f;
            }
            x = tbn[j] * nz;
            for (i = 0; i < 5; i++) {
                hat.ph[i] += hat.inc[i];
                x += (int32_t)hat.ph[i] < 0 ? met : -met;
            }
            hat.lo += f * hat.bd;
            h = x - hat.lo - 0.9f * hat.bd;
            hat.bd += f * h;
            hat.lo += f * hat.bd;                /* (twice a sample: it sits high) */
            h = x - hat.lo - 0.9f * hat.bd;
            hat.bd += f * h;
            hat.att = fm_minf(hat.att + 1.0f / 16.0f, 1.0f);
            x = (h * 0.62f + hat.bd * 0.62f) * hat.amp * hat.att * g;
            hat.amp *= hat.dec;
            bufl[j] += x * hlw;
            bufr[j] += x * hrw;
            rsend[j] += x * 0.10f;
        }
    }
    if (shk.amp > DR_OFF)
        for (j = 0; j < n; j++) {
            float e, x = tbn[j], h;
            shk.t += 1.0f / EN_SR;
            e = shk.t < 0.022f ? shk.t * (1.0f / 0.022f) : 1.0f;
            shk.lo += 0.78f * shk.bd;
            h = x - shk.lo - 1.0f * shk.bd;
            shk.bd += 0.78f * h;
            x = (shk.bd * 0.4f + h * 0.5f) * shk.amp * e * e * 0.40f * lv;
            if (shk.t > 0.022f)
                shk.amp *= 0.99905f;
            bufl[j] += x * hrw;
            bufr[j] += x * hlw;
        }
    for (i = 0; i < 2; i++)
        if (cng[i].amp > DR_OFF)
            for (j = 0; j < n; j++) {
                float y = (sn32(cng[i].ph) + 0.16f * sn32(cng[i].ph2) + noise() * cng[i].nz * 0.35f) * cng[i].amp * lv * 0.55f;
                cng[i].ph += DSTEP(cng[i].hz * (1.0f + cng[i].bend));
                cng[i].ph2 += DSTEP(cng[i].hz * 1.83f * (1.0f + cng[i].bend));
                cng[i].bend *= 0.9988f;
                cng[i].nz *= 0.992f;
                cng[i].amp *= cng[i].dec;
                bufl[j] += y * (i ? 1.0f + 0.35f * w : 1.0f - 0.35f * w);
                bufr[j] += y * (i ? 1.0f - 0.35f * w : 1.0f + 0.35f * w);
                rsend[j] += y * 0.35f;
            }
    if (chm.left > 0) {
        chm.wait -= (int32_t)n;
        if (chm.wait <= 0) {                     /* the next bar of the row */
            int at = chm.dir ? chm.n : 19 - chm.n;
            float hz = 2150.0f * fm_exp2f((float)at * (1.55f / 20.0f) + 0.01f * noise());
            i = chm.cur = (chm.cur + 1) % NCH;
            chm.amp[i] = chm.vel * (0.5f + 0.5f * frand()) * (0.4f + 0.6f * fm_sinf(FM_PI * ((float)chm.n + 1.0f) * (1.0f / 21.0f)));
            chm.dec[i] = tau(0.34f);
            chm.ph[i] = chm.ph2[i] = 0;
            chm.inc[i] = DSTEP(hz);
            chm.inc2[i] = DSTEP(hz * 2.756f * 0.5f);
            chm.wait = (int32_t)((0.036f + 0.030f * (float)chm.n * (1.0f / 20.0f)) * EN_SR);
            chm.n++;
            chm.left--;
        }
    }
    for (i = 0; i < NCH; i++)
        if (chm.amp[i] > DR_OFF) {
            float p = (float)(i - 2) * 0.16f * w, a = chm.amp[i], d = chm.dec[i], g = lv * 0.085f;
            for (j = 0; j < n; j++) {
                float y = (sn32(chm.ph[i]) + 0.5f * sn32(chm.ph2[i])) * a * g;
                chm.ph[i] += chm.inc[i];
                chm.ph2[i] += chm.inc2[i];
                a *= d;
                bufl[j] += y * (1.0f - p);
                bufr[j] += y * (1.0f + p);
                rsend[j] += y * 0.8f;
            }
            chm.amp[i] = a;
        }
    (void)tbd;
}

/* ------------------------------------------------------------- space --- */
/* the chorus: one dark delay read in two places that swing against each other */
#define CH_N 1024
static float ch_b[CH_N] EN_POOL;
static int ch_w;
static float ch_ph, ch_dl = 250.0f, ch_dr = 250.0f;
static void render_chorus(uint32_t n)
{
    uint32_t j0, j;
    float am = pf(P_CHORUS), g = 1.75f * fm_minf(am * 1.6f, 1.0f) * (0.55f + 0.45f * am), sw = 34.0f + 50.0f * am, w = 0.4f + 0.6f * pf(P_WIDTH);
    for (j0 = 0; j0 < n; j0 += SUB) {
        uint32_t m = n - j0 < SUB ? n - j0 : SUB;
        float tl, tr, dl, dr, l0 = ch_dl, r0 = ch_dr;
        ch_ph = wrap1(ch_ph + 0.62f * (float)m * (1.0f / HSR));
        tl = 230.0f + sw * sn(ch_ph);
        tr = 262.0f + sw * sn(ch_ph + 0.27f);
        dl = (tl - l0) * (1.0f / (float)SUB), dr = (tr - r0) * (1.0f / (float)SUB);
        for (j = j0; j < j0 + m; j++) {
            int i;
            float f, a, b, x = hcho[j];
            ch_b[ch_w] = x;
            l0 += dl, r0 += dr;
            i = (int)l0, f = l0 - (float)i;
            a = ch_b[(ch_w - i) & (CH_N - 1)];
            a += (ch_b[(ch_w - i - 1) & (CH_N - 1)] - a) * f;
            i = (int)r0, f = r0 - (float)i;
            b = ch_b[(ch_w - i) & (CH_N - 1)];
            b += (ch_b[(ch_w - i - 1) & (CH_N - 1)] - b) * f;
            x = (a + b) * 0.5f * (1.0f - w);
            hl[j] += (a * w + x) * g;
            hr[j] += (b * w + x) * g;
            ch_w = (ch_w + 1) & (CH_N - 1);
        }
        ch_dl = l0, ch_dr = r0;
    }
}

/* the echo: dotted eighths (or eighths when slow), from side to side, each pass darker */
#define EC_N 16384
static int16_t ec_b[2][EC_N] EN_POOL;
static int ec_w;
static float ec_d = 9000.0f, ec_t = 9000.0f, ec_lp[2], ec_hp[2];
#define ECS 15000.0f
static void render_echo(uint32_t n)
{
    uint32_t j;
    float k = pf(P_ECHO), send = k * 1.10f, fb = 0.22f + 0.34f * k, lp = hpole(3400.0f * fm_sqrtf(tonek)), hp = hpole(330.0f);
    float w = 0.5f + 0.5f * pf(P_WIDTH);
    for (j = 0; j < n; j++) {
        float rd, fr, l, r, x = hecho[j] * send;
        int ri, r2;
        ec_d += (ec_t - ec_d) * 0.0005f;
        rd = (float)ec_w - ec_d;
        if (rd < 0.0f)
            rd += (float)EC_N;
        ri = (int)rd;
        fr = rd - (float)ri;
        ri &= EC_N - 1;
        r2 = (ri + 1) & (EC_N - 1);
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
        ec_w = (ec_w + 1) & (EC_N - 1);
        x = (l + r) * 0.5f * (1.0f - w);
        hl[j] += l * w + x;
        hr[j] += r * w + x;
        hroom[j] += (l + r) * 0.14f;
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
    float room = pf(P_ROOM), send = 0.24f + 0.66f * room, damp = 0.66f - 0.16f * room, wet = 0.26f + 0.34f * room;
    if (room <= 0.0f)
        send = 0.0f;
    if (rv_room != par[P_ROOM]) {                /* how long it rings: 0.7 to 4 s */
        float rt = 0.7f + 3.3f * room * room;
        rv_room = par[P_ROOM];
        for (i = 0; i < NL; i++)
            rv_g[i] = fm_expf(-6.9078f * (float)RV_N[i] / (rt * HSR));
    }
    for (j = 0; j < n; j++) {
        float in = hroom[j] * send, x[NL], sum = 0.0f;
        rv_hp += (in - rv_hp) * 0.060f;          /* nothing under 210 Hz goes in */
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
        hl[j] += (x[0] - x[2] + x[4] - x[6]) * wet;
        hr[j] += (x[1] - x[3] + x[5] - x[7]) * wet;
    }
}

static float rs_r, rs_l[3], rs_q[3];
static int rs_ph;
static void render_space(uint32_t n, uint32_t m) /* the drums' send down to half the rate; the effects; all of it back up */
{
    uint32_t j, i;
    int ph = rs_ph;
    for (j = i = 0; j < n; j++) {
        if (rs_ph)
            hroom[i++] += 0.5f * (rs_r + rsend[j]);
        else
            rs_r = rsend[j];
        rs_ph ^= 1;
    }
    if (m) {
        render_chorus(m);
        render_echo(m);
        render_room(m);
    }
    for (j = i = 0; j < n; j++) {
        if (ph) {                                /* between two samples: a cubic through four */
            float l = hl[i], r = hr[i++];
            bufl[j] += 0.5625f * (rs_l[1] + rs_l[0]) - 0.0625f * (rs_l[2] + l);
            bufr[j] += 0.5625f * (rs_q[1] + rs_q[0]) - 0.0625f * (rs_q[2] + r);
            rs_l[2] = rs_l[1], rs_l[1] = rs_l[0], rs_l[0] = l;
            rs_q[2] = rs_q[1], rs_q[1] = rs_q[0], rs_q[0] = r;
        } else {
            bufl[j] += rs_l[1];
            bufr[j] += rs_q[1];
        }
        ph ^= 1;
    }
}

/* -------------------------------------------------------- the schedule --- */
/* what is to come: written a bar at a time, fired on its sample */
enum { E_LEAD, E_GTR, E_KEY, E_PAD, E_PADOFF, E_BASS, E_DRUM, E_CHORD };
#define NEV 192
typedef struct {
    int32_t wait, gate;
    float vel;
    uint16_t pcs;
    uint8_t type, used, a, b, note[4];
} ev_t;
static ev_t evq[NEV];
static ev_t *ev_new(int type, int32_t wait)
{
    int i, k;
    for (i = 0; i < NEV; i++)
        if (!evq[i].used) {
            ev_t *e = &evq[i];
            e->used = 1;
            e->type = (uint8_t)type;
            e->wait = wait < 0 ? 0 : wait;
            e->gate = 0;
            e->vel = 0.0f;
            e->pcs = 0;
            e->a = e->b = 0;
            for (k = 0; k < 4; k++)
                e->note[k] = 0;
            return e;
        }
#ifdef EN_HOST
    en_dbg_lost++;
#endif
    return 0;
}

static void fire(ev_t *e)
{
    int i;
    switch (e->type) {
    case E_LEAD:                                 /* a: the lane; b: its sound; note[1]: how it is sung; note[2]: the word */
        lead_on(e->a, e->b, e->note[0], e->vel, e->gate, e->note[1], e->note[2]);
        if (e->a == LN_TUNE) {
            en_mel_note = e->note[0];
            en_hits[HIT_LEAD]++;
        }
        break;
    case E_GTR: gtr_on(0, e->note[0], e->vel, e->gate, e->note[1]); break;
    case E_KEY:
        key_on(e->note[0], e->vel, e->gate, 0);
        if (e->a)
            en_hits[HIT_KEYS]++;
        break;
    case E_PAD:
        pads_lift(e->note);
        for (i = 0; i < 4 && e->note[i]; i++)
            pad_on(e->note[i], e->vel, 0);
        en_hits[HIT_PAD]++;
        break;
    case E_PADOFF: pads_lift(0); break;
    case E_BASS: bass_on(e->note[0], e->vel, e->gate, e->a); break;
    case E_DRUM: drum_on(e->a, e->vel, e->gate); break;
    case E_CHORD: en_chord_pcs = e->pcs; break;
    default: break;
    }
}

static float bar_left;                           /* samples to the next bar */
static float tick_len = 600.0f, step_len = 9000.0f, step_pos;   /* a tick, a step, and where in the bar (the screen's step) */
static int gap_left, ring_left;                  /* the last chord's ringing, the break after: samples */
static int skipping;

static void tempo_set(void)
{
    float b = 60.0f / (float)par[P_TEMPO] * EN_SR;   /* a beat: a quarter, or a dotted one */
    en_bpm = (uint8_t)par[P_TEMPO];
    tick_len = b * (en_nstep == 12 ? 1.0f / 18.0f : 1.0f / 24.0f);
    step_len = tick_len * 6.0f;
    b = step_len * 0.5f * (en_nstep == 12 ? 2.0f : 3.0f);   /* (the echo's own samples) */
    while (b > (float)(EC_N - 64))
        b *= 0.5f;
    ec_t = b;
}

#include "jam_band.c"

/* ------------------------------------------------------------ control --- */
static void hush(void)                           /* nothing more to come; what sounds is let go */
{
    int i;
    for (i = 0; i < NEV; i++)
        evq[i].used = 0;
    for (i = 0; i < NLD; i++)
        if (i != LN_KEY && ld[i].gate > 0)
            ld[i].gate = 0;
    for (i = 0; i < 3; i++)
        if (gs[i].on)
            ks_damp(&gs[i], 0.35f);
    for (i = 0; i < NKV; i++)
        if (kv[i].on && !kv[i].player && kv[i].gate != 0)
            key_up(&kv[i]);
    pads_lift(0);
    if (bs.gate > 0)
        bs.gate = 0;
    chm.left = 0;
    hat.r = 0;
}
static void quiet(void)
{
    int i;
    hush();
    for (i = 0; i < NLD; i++) {
        ld[i].on = 0;
        ld[i].env = 0.0f;
        ld[i].gate = 0;
    }
    for (i = 0; i < NGS; i++) {
        gs[i].on = 0;
        gs[i].last = gs[i].dk = 0.0f;
    }
    for (i = 0; i < NKV; i++)
        kv[i].on = 0;
    for (i = 0; i < NPV; i++)
        pv[i].on = 0;
    bs.on = 0;
    bs.env = 0.0f;
    bs.gate = 0;
    kick.amp = kick.click = hat.amp = rim.amp = shk.amp = cng[0].amp = cng[1].amp = 0.0f;
    for (i = 0; i < 2; i++)
        bk[i].amp = bk[i].tail = bk[i].body = 0.0f, bk[i].n = 0;
    for (i = 0; i < NCH; i++)
        chm.amp[i] = 0.0f;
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
static void player_note(int note, int vel)
{
    int i, k = par[P_KEYS] & 3;
    float v = 0.20f + 0.75f * (float)vel * (1.0f / 127.0f);
    if (vel <= 0) {
        for (i = 0; i < NKV; i++)
            if (kv[i].on && kv[i].player && kv[i].note == note && kv[i].gate < 0)
                key_up(&kv[i]);
        if (ld[LN_KEY].on && ld[LN_KEY].note == note)
            ld[LN_KEY].gate = 0;
        for (i = 3; i < NGS; i++)
            if (gs[i].on && gs[i].note == note)
                ks_damp(&gs[i], 0.15f);
        for (i = 0; i < NPV; i++)
            if (pv[i].on && pv[i].player && pv[i].note == note)
                pv[i].gate = 0;
        return;
    }
    switch (k) {
    case KEYS_LEAD: lead_on(LN_KEY, sty(style_i)->lead, note, 0.35f + 0.5f * v, 0x7FFFFFFE, 0, note + vel); break;
    case KEYS_GTR: gtr_on(1, note, v, 0x7FFFFFFE, 0); break;
    case KEYS_PAD: pad_on(note, 0.35f + 0.5f * v, 1); break;
    default: key_on(note, v, -1, 1); break;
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
            last_song = last_key = -1;           /* (a new set: any song can open it) */
            new_song();
            bar_left = EN_SR * 0.25f;
            break;
        case C_NOTE: player_note(a, b); break;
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
    for (i = 0; i < NA(rv_buf); i++)
        rv_buf[i] = 0.0f;
    for (i = 0; i < EC_N; i++)
        ec_b[0][i] = ec_b[1][i] = 0;
    for (i = 0; i < CH_N; i++)
        ch_b[i] = 0.0f;
    for (i = 0; i < NGS; i++) {
        int j;
        gs[i].buf = kg_buf[i];
        for (j = 0; j < KG_N; j++)
            kg_buf[i][j] = 0.0f;
    }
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
    last_song = last_key = -1;
    new_song();
    bar_left = EN_SR * 0.25f;
}

/* -------------------------------------------------------------- render --- */
static float hp_l, hp_r, lev, sh_l, sh_r;
static float vu_acc_l, vu_acc_r;
static uint32_t vu_n;

static void render_bus(int32_t *out, uint32_t n, float gain)
{
    uint32_t j;
    float lv_rel = tau(0.5f), lv_att = 1.0f - tau(0.003f), hp_a = onepole(24.0f), tr = trimg * 0.38f, sh = onepole(2500.0f), air = 0.90f * fm_sqrtf(tonek);
    for (j = 0; j < n; j++) {
        float l = bufl[j], r = bufr[j], x, vol;
        fade = fade < fade_t ? fm_minf(fade + fade_rate, fade_t) : fm_maxf(fade - fade_rate, fade_t);
        hp_l += (l - hp_l) * hp_a;
        hp_r += (r - hp_r) * hp_a;
        l -= hp_l;
        r -= hp_r;
        sh_l += (l - sh_l) * sh;                 /* the desk's top end: a shelf from 2.5 kHz */
        sh_r += (r - sh_r) * sh;
        l += (l - sh_l) * air;
        r += (r - sh_r) * air;
        l = softclip(l * tr * 1.15f) * 0.87f;
        r = softclip(r * tr * 1.15f) * 0.87f;
        vu_acc_l += l * l;
        vu_acc_r += r * r;
        x = fm_maxf(fm_fabsf(l), fm_fabsf(r)) * gain;   /* the leveller: above -6 dB only */
        lev = x > lev ? lev + (x - lev) * lv_att : lev * lv_rel;
        vol = lev > 0.5f ? 0.5f / lev : 1.0f;
#ifdef EN_HOST
        en_dbg_gr += (double)vol, en_dbg_n += 1.0;
#endif
        l *= gain * vol;
        r *= gain * vol;
        out[2 * j] = (int32_t)(softclip(l) * 7400000.0f);   /* never past -1.1 dBFS */
        out[2 * j + 1] = (int32_t)(softclip(r) * 7400000.0f);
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
        uint32_t k = n > BLK ? BLK : n, j, m;
        int i, seq = 0;
        if (en_playing) {
            if (en_phase == PH_GAP) {
                if (gap_left <= 0) {
                    fade = fade_t = 1.0f;
                    new_song();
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
                    gap_left = (int)(EN_SR * (1.6f + 1.0f * frand()));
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
        if (en_playing && en_phase != PH_GAP)    /* the song's time: held while resting */
            en_track_ms = en_now_ms - pstart;
        else
            pstart = en_now_ms - en_track_ms;
        for (i = 0; i < 4; i++) {
            float t = en_mix_gain(par[P_MLEAD + i]);
            mixg[i] += (t - mixg[i]) * fm_minf((float)k * (1.0f / 900.0f), 1.0f);
            if (t == 0.0f && mixg[i] < 1e-4f)
                mixg[i] = 0.0f;
        }
#ifdef EN_HOST
        if (en_dbg_fast) {
            fade = fade_t;
            for (j = 0; j < 2 * k; j++)
                out[j] = 0;
            out += 2 * k;
            n -= k;
            continue;
        }
#endif
        m = (k + (uint32_t)rs_ph) >> 1;          /* this chunk's samples at half the rate */
        for (j = 0; j < k; j++)
            bufl[j] = bufr[j] = 0.0f;
        for (j = 0; j < m; j++)
            hl[j] = hr[j] = hecho[j] = hroom[j] = hcho[j] = 0.0f;
        if (m) {
            render_lead(m);
            render_gtr(m);
            render_keys(m);
            render_pad(m);
            render_bass(m);
        }
        render_drums(k);
        render_space(k, m);
        render_bus(out, k, gain);
        en_mel_on = (uint8_t)(ld[LN_TUNE].on && ld[LN_TUNE].gate > 0);
        vu_n += k;
        if (vu_n >= 1024u) {
            float l = fm_sqrtf(vu_acc_l / (float)vu_n), r = fm_sqrtf(vu_acc_r / (float)vu_n), a = 0.0f, t[4];
            int vo = 0;
            en_vu_l = en_vu_l + (fm_minf(l * 4.0f, 1.2f) - en_vu_l) * 0.28f;   /* a needle's weight */
            en_vu_r = en_vu_r + (fm_minf(r * 4.0f, 1.2f) - en_vu_r) * 0.28f;
            vu_acc_l = vu_acc_r = 0.0f;
            vu_n = 0;
            for (i = 0; i < 2; i++)
                a = fm_maxf(a, bk[i].amp + bk[i].tail);
            t[0] = fm_maxf(lead_lvl, gtr_lvl * 4.0f) * fm_minf(mixg[0], 1.0f);
            t[1] = (ep_lvl * 2.2f + pad_lvl * 0.14f) * fm_minf(mixg[1], 1.0f);
            t[2] = bs.env * fm_minf(mixg[2], 1.0f);
            t[3] = fm_maxf(kick.amp, a) * fm_minf(mixg[3], 1.0f);
            for (i = 0; i < 4; i++) {
                float x = fm_clampf(t[i], 0.0f, 1.0f);
                en_part[i] = en_part[i] + (x - en_part[i]) * (x > en_part[i] ? 0.6f : 0.12f);
            }
            for (i = 0; i < NLD; i++) vo += ld[i].on;
            for (i = 0; i < NGS; i++) vo += gs[i].on;
            for (i = 0; i < NKV; i++) vo += kv[i].on;
            for (i = 0; i < NPV; i++) vo += pv[i].on;
            en_voices = (uint8_t)(vo + bs.on);
        }
        out += 2 * k;
        n -= k;
    }
}
