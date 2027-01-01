/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * STAKEOUT RADIO: ashtonwallen, 2027 */
/* The instrument (stake.h). One compilation unit, -O2: this file (the parameters, the voices, the echo and the room,
 * the render), the written tunes (stake_tunes.c), the presets (stake_presets.c) and the arranger (stake_band.c). The
 * command queue and the render's shape are AMB-1's; the plucked strings, the string section, the echo, the room, the
 * schedule and the bus began as HIGH NOON RADIO's, the electric piano as TINE ROOM's, the cymbals as ORGAN TRIO's. */
#include "stake.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")
#define NA(a) (int)(sizeof a / sizeof a[0])
#define INL static inline __attribute__((always_inline))

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Tempo", 75, 125, 100}, {"Players", 0, 4, 4},     {"Wah", 0, 100, 75},   {"Swing", 0, 100, 35},
    {"Tone", 0, 100, 50},    {"Phaser", 0, 100, 30},   {"Echo", 0, 100, 25},  {"Room", 0, 100, 30},
    {"Width", 0, 100, 65},   {"Length", 0, 4, 1},      {"Keys", 0, 3, 0},
    {"Groove", MIX_OFF, 6, 0}, {"Lead", MIX_OFF, 6, 0}, {"Band", MIX_OFF, 6, 0}, {"Rhythm", MIX_OFF, 6, 0},
};
const en_param_t *en_param_info(int i) { return (i >= 0 && i < P_NPARAMS) ? &PARAMS[i] : &PARAMS[0]; }
static const uint8_t LEN_MIN[5] = {2, 3, 4, 5, 6};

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
    static const char *const KEYS[4] = {"E. piano", "Clavinet", "Flute", "Guitar"};
    static const char *const PLAYERS[5] = {"Few", "Some", "Half", "Most", "All"};
    if (i == P_LENGTH) {
        put_s(put_u(buf, LEN_MIN[v < 0 ? 0 : v > 4 ? 4 : v]), " min");
    } else if (i == P_KEYS) {
        put_s(buf, KEYS[v < 0 ? 0 : v > 3 ? 3 : v]);
    } else if (i == P_PLAYERS) {
        put_s(buf, PLAYERS[v < 0 ? 0 : v > 4 ? 4 : v]);
    } else if (i == P_TEMPO) {
        put_s(put_u(buf, (uint32_t)(v < 0 ? 0 : v)), "%");
    } else if (i >= P_GROOVE) {
        if (v <= MIX_OFF)
            put_s(buf, "Off");
        else
            put_s(put_u(put_s(buf, v > 0 ? "+" : v < 0 ? "-" : ""), (uint32_t)(v < 0 ? -v : v)), " dB");
    } else {
        put_u(buf, (uint32_t)(v < 0 ? 0 : v));
    }
}
float en_mix_gain(int v) { return v <= MIX_OFF ? 0.0f : fm_db2lin((float)v); }

static const char *const SECTION_NAME[S_N] = {"Intro", "Theme", "Bridge", "Riff", "Breakdown", "Solo", "Everyone", "Last time", "End", "Gap"};
const char *en_section_name(int s) { return SECTION_NAME[(unsigned)s < S_N ? s : 0]; }
static const char *const WHO_NAME[W_N] = {"", "Flute", "Electric piano", "Guitar", "Strings", "Brass"};
const char *en_who_name(int w) { return WHO_NAME[(unsigned)w < W_N ? w : 0]; }

#include "stake_tunes.c"
int en_nsongs(void) { return SONG_N; }
const char *en_title(int s) { return SONGS[(unsigned)s < (unsigned)SONG_N ? s : 0].name; }

/* ------------------------------------------------------------ presets --- */
/* the user's nine (Tempo Players Wah Swing, Tone Phaser Echo Room, Width) and the preset's own: its tunes and plans (XX
 * ends a list), who takes the tune first, second and when everybody plays, its colours on the screen, and a trim
 * (tenths of a dB) that evens the presets out */
#define XX 255
typedef struct {
    const char *name;
    int16_t v[P_NSTYLE];
    uint8_t song[6], plan[4], cast[3];
    uint8_t look;
    int8_t trim;
} style_t;
#include "stake_presets.c"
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
enum { C_SET, C_STYLE, C_PLAY, C_SKIP, C_ON, C_HOLD, C_TRACK_NO, C_TRACK_SEED_HI, C_TRACK_SEED_LO, C_NOTE, C_PANIC };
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
void en_on(void) { post(C_ON, 0, 0); }
void en_hold(int on) { post(C_HOLD, on, 0); }
void en_note(int note, int vel) { post(C_NOTE, note, vel); }
void en_panic(void) { post(C_PANIC, 0, 0); }
void en_track(uint32_t no, uint32_t seed)
{
    post(C_TRACK_SEED_HI, 0, (int)(seed >> 16));
    post(C_TRACK_SEED_LO, 0, (int)(seed & 0xFFFFu));
    post(C_TRACK_NO, (int)(no >> 16 & 0xFFu), (int)(no & 0xFFFFu));
}

/* -------------------------------------------------------------- state --- */
volatile uint8_t en_playing, en_phase, en_hold_on, en_song, en_kind, en_key, en_minor, en_bpm = 100, en_section;
volatile uint8_t en_nsc, en_sc, en_sckind[EN_MAXSC], en_sclen[EN_MAXSC], en_scforce[EN_MAXSC], en_hits[NHITS], en_who;
volatile uint16_t en_pos, en_chord_pcs;
volatile uint32_t en_track_no, en_seed_base = 0x53544B31u, en_track_ms, en_track_len_ms, en_beats, en_phrase;
volatile float en_lead_pitch = 69.0f, en_lead_amp, en_strings, en_phrase_pos, en_pedal;
volatile float en_beat_pos, en_vu_l, en_vu_r;
volatile uint32_t en_now_ms, en_notes_played, en_tracks_played;
#ifdef EN_HOST
void (*en_dbg_note)(int bar, int step, int note, float vel, int role, int len);
void (*en_dbg_chord)(int bar, int step, const char *name, int root, uint16_t pcs, uint16_t scale);
void (*en_dbg_mark)(int bar, int part, int section, int unit, const char *what);
int en_dbg_only = -1;                            /* one role alone (R_*), for listening to a voice by itself */
double en_dbg_gr, en_dbg_frames;                 /* how much the leveller holds down, summed; ... */
float en_dbg_pre;                                /* ... and the peak it is given */
int en_dbg_lost;                                 /* events there was no room for */
int en_dbg_fast;                                 /* the notes only, no sound (the dump) */
#endif

static int16_t par[P_NPARAMS];
static int style_i;
static uint32_t rng = 0x9E3779B9u, nrng = 0x2545F491u, trng = 1u;
static uint32_t ms_rem, pstart;                  /* pstart: the tune's start on the clock */
enum { MX_GROOVE, MX_LEAD, MX_BAND, MX_RHYTHM };
static float mixg[4] = {1.0f, 1.0f, 1.0f, 1.0f}; /* the mix levels, smoothed */
static float tonek = 1.0f, trimg = 1.0f;         /* Tone, as a factor on the filters; the preset's trim */
static float fade = 1.0f, fade_t = 1.0f, fade_rate;
static float step_len = 5000.0f, beat_x;         /* a sixteenth; samples into the beat (the screen's) */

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
static int tirand(int n) { return n > 0 ? (int)((xs(&trng) >> 8) % (uint32_t)n) : 0; }   /* the tune's own */
INL float noise(void) { return (float)(int32_t)xs(&nrng) * (1.0f / 2147483648.0f); }
static float pf(int p) { return (float)par[p] * 0.01f; }

#define SN 1024
static float SINT[SN + 1];
INL float sn(float ph)
{
    float x = (ph + 8.0f) * (float)SN;
    int32_t i = (int32_t)x;
    float f = x - (float)i;
    i &= SN - 1;
    return SINT[i] + (SINT[i + 1] - SINT[i]) * f;
}
INL float sn32(uint32_t ph)                      /* a sine from a phase that wraps by itself */
{
    uint32_t i = ph >> 22;
    return SINT[i] + (SINT[i + 1] - SINT[i]) * ((float)(int32_t)(ph & 0x3FFFFFu) * (1.0f / 4194304.0f));
}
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
static inline uint32_t step32(float hz) { return (uint32_t)(int32_t)(hz * PHK); }
static inline float htau(float sec) { return tau(sec * 0.5f); }
static inline float honepole(float fc) { return onepole(fc * 2.0f); }

/* the wavetables: a cycle of each wave, with fewer harmonics for each higher octave */
enum { WV_BOW, WV_FL0, WV_FL1, WV_BR0, WV_BR1, WV_BR2, WV_BR3, WV_N };
#define WN 512
#define WB 4
static float WT[WV_N][WB][WN + 1] EN_POOL;
static const uint8_t WB_H[WB] = {48, 26, 13, 7};
static float wave_amp(int w, int b, int n, float f0)   /* harmonic n's level; f0: about where the table is played (Hz) */
{
    /* a flute, played softly and hard, in its four registers: low, the octave is as strong as the note; high, it is
     * nearly a sine */
    static const float FS[WB][6] = {{1.0f, 0.70f, 0.32f, 0.14f, 0.05f, 0.02f}, {1.0f, 0.58f, 0.24f, 0.09f, 0.03f, 0.01f},
                                    {1.0f, 0.34f, 0.12f, 0.035f, 0.010f, 0.0f}, {1.0f, 0.14f, 0.035f, 0.008f, 0.0f, 0.0f}};
    static const float FH[WB][6] = {{0.70f, 1.0f, 0.70f, 0.38f, 0.20f, 0.10f}, {0.80f, 1.0f, 0.62f, 0.30f, 0.15f, 0.07f},
                                    {1.0f, 0.78f, 0.38f, 0.16f, 0.07f, 0.03f}, {1.0f, 0.40f, 0.14f, 0.05f, 0.02f, 0.01f}};
    float x = (float)n, hz = x * f0, a, r;
    switch (w) {
    case WV_BOW:                                 /* a bowed string and its box: a saw with bumps, soft above 3 kHz */
        a = 1.0f / x;
        r = (hz - 480.0f) * (1.0f / 260.0f);
        a *= 1.0f + 0.5f * fm_expf(-r * r);
        r = (hz - 2600.0f) * (1.0f / 900.0f);
        a *= 1.0f + 0.9f * fm_expf(-r * r);
        r = hz * (1.0f / 4200.0f);
        return a / (1.0f + r * r);
    case WV_FL0: return n <= 6 ? FS[b][n - 1] : 0.0f;
    case WV_FL1: return n <= 6 ? FH[b][n - 1] : 0.0f;
    default: {                                   /* brass, soft to loud: the bell lets the highs out, the lips' push decides
                                                  * how far up they go */
        static const float FC[4] = {700.0f, 1350.0f, 2400.0f, 4200.0f};
        float lo = hz * (1.0f / 900.0f);
        a = lo < 1.0f ? fm_powf(lo, 0.45f) : 1.0f;
        r = hz / FC[w - WV_BR0];
        r *= r;
        return a / fm_sqrtf(1.0f + r * r * r);
    }
    }
}
static void waves_init(void)
{
    static float acc[WN];
    int w, b, n, i;
    for (w = 0; w < WV_N; w++)
        for (b = 0; b < WB; b++) {
            float e = 0.0f, k, f0 = 131.0f * (float)(1 << b);
            for (i = 0; i < WN; i++)
                acc[i] = 0.0f;
            for (n = 1; n <= WB_H[b]; n++) {
                float a = wave_amp(w, b, n, f0) * (1.0f - 0.30f * (float)n / (float)WB_H[b]);   /* (a softer edge) */
                int ofs = w == WV_FL0 || w == WV_FL1 ? (n * n * 90) & (SN - 1) : w >= WV_BR0 ? (n * n * 7) & (SN - 1) : (n * n * 23) & (SN - 1);
                e += a * a * 0.5f;
                for (i = 0; i < WN; i++)
                    acc[i] += a * SINT[(i * n * (SN / WN) + ofs) & (SN - 1)];
            }
            k = 0.5f / fm_sqrtf(e);                  /* (rms 0.5, whatever the wave) */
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

/* filter settings that only follow the knobs: worked out when one of those changes (coefs) */
static struct {
    float ek;
    float gt_hp, gt_lp, sc_hp, cl_hp, cl_f, cl_lp, ld_hp, ld_lp, ba_lp, ba_hp, ep_lp, ep_hp;
    float st_lp, st_hp, fl_air, br_f1, br_f2, br_lp;
    float blp, ec_lp, ec_hp, lv_rel, lv_att, hp_a, ta;
} co;
static int dirty = 1;

#define BLK 256
#define SUB 16                                   /* (at half the rate) */
#define HB (BLK / 2 + 1)
static float bufl[BLK], bufr[BLK], rsend[BLK], tbn[BLK], tbd[BLK], tbm[BLK];
static float hl[HB], hr[HB], hecho[HB], hroom[HB], hphase[HB], tb0[HB], tb1[HB], tb2[HB];   /* half the rate: out, and into each effect */

/* ------------------------------------------------------------ strings --- */
/* a plucked string: a delay line a period long tuned by an allpass, a two-tap loss filter, struck with shaped noise;
 * heard partway along (a comb: the pickup) */
#define KG_N 512
typedef struct {
    float *buf;
    int m;                                       /* its length - 1 (a power of two) */
    int w, k, mp;                                /* the write place; the period's whole samples; the pickup's */
    float c, b, g, prev, s1, ay;                 /* tuning, loss, decay, state */
    float env, last, dk;                         /* the attack; the last output; what is left of a cut note */
    float lvl;
    int32_t gate;
    uint8_t on, note;
} ks_t;
#define NGT 4                                    /* the rhythm guitar's four strings; the lead guitar's two pairs; the clavinet */
#define NLD 4
#define NCLV 7
#define NALLSTR (NGT + NLD + NCLV)
enum { KS_GT = 0, KS_LD = NGT, KS_CV = NGT + NLD };
static float kg_buf[NALLSTR][KG_N] EN_POOL;
static ks_t gs[NALLSTR];

/* edge: 0 a displacement (round), 1 as a pickup hears it, its speed (bright) */
static void ks_pluck(ks_t *v, float note, float vel, int32_t gate, float bright, float t60, float pick, float pickup, float edge, float scrape)
{
    float f0 = mtof(note), per = HSR / f0, a, lp = 0.0f, mean = 0.0f, d, rq = 1.0f / pick, rp = 1.0f / (1.0f - pick), e1 = 1.0f - edge, e2 = -edge * pick * rp;
    float rper = 1.0f / per;
    int n, len, M = v->m;
    v->dk = v->on ? v->last : 0.0f;              /* the note it cuts off: let down over a few milliseconds */
    v->b = 0.055f - 0.043f * bright;
    d = per - v->b;
    v->k = (int)(d - 0.5f);
    if (v->k > M - 2)
        v->k = M - 2;
    d -= (float)v->k;
    v->c = (1.0f - d) / (1.0f + d);
    v->g = fm_expf(-6.9078f / (t60 * f0));
    v->prev = v->s1 = v->ay = 0.0f;
    v->mp = (int)(per * pickup) + 1;
    len = (int)per + 1;
    a = 0.20f + 0.72f * bright * (0.35f + 0.65f * vel);
    a = 1.0f - (1.0f - a) * (1.0f - a);
    for (n = 0; n < len; n++) {                  /* drawn aside at the pick's place, a little of its scrape */
        float pos = (float)n * rper, x = pos < pick ? pos * rq * e1 + edge : (1.0f - pos) * rp * e1 + e2;
        x += noise() * scrape * a;
        lp += (x - lp) * a;
        v->buf[(v->w - 1 - n) & M] = lp;
    }
    for (n = 0; n < len; n++) {                  /* (once more round, so the smoothing wraps) */
        float pos = (float)n * rper, x = pos < pick ? pos * rq * e1 + edge : (1.0f - pos) * rp * e1 + e2;
        lp += (x - lp) * a;
        v->buf[(v->w - 1 - n) & M] = lp + noise() * scrape * 0.33f * a;
        mean += lp;
    }
    mean /= (float)len;
    for (n = 0; n < len; n++)
        v->buf[(v->w - 1 - n) & M] = (v->buf[(v->w - 1 - n) & M] - mean) * vel;
    v->env = 0.0f;
    v->gate = gate;
    v->note = (uint8_t)(note + 0.5f);
    v->on = 1;
    v->lvl = vel;
}
static void ks_damp(ks_t *v, float sec) { v->g = fm_minf(v->g, fm_expf(-6.9078f / (sec * mtof((float)v->note)))); }

/* a string's n samples added to out */
static void ks_run(ks_t *v, float *out, uint32_t n, float ek, float rel)
{
    float *buf = v->buf, c = v->c, b = v->b, b1 = 1.0f - b, g = v->g, prev = v->prev, s1 = v->s1, ay = v->ay, env = v->env;
    float dk = v->dk, peak = 0.0f, y = 0.0f;
    int w = v->w, k = v->k, mp = v->mp, M = v->m;
    uint32_t j;
    if (!v->on)
        return;
    if (v->gate > 0) {
        v->gate -= (int32_t)n;
        if (v->gate <= 0) {
            v->gate = 0;
            ks_damp(v, rel);
            g = v->g;
        }
    }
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

/* -------------------------------------------------------------- bass --- */
/* the electric bass: two strings in turn, plucked with a finger or a pick. Its line is read between samples, so a note
 * can slide into the next one */
#define KB_N 1024
enum { BA_PLAIN, BA_SLIDE, BA_DEAD };
typedef struct {
    float *buf;
    int w;
    float d, dt, dk_, b, g, prev, env, last, dk, lvl;
    int32_t gate;
    uint8_t on, note;
} bass_t;
static float kb_buf[2][KB_N] EN_POOL;
static bass_t bs[2];
static int bs_cur, bs_pick;
static float ba_z[4];

static void bass_damp(bass_t *v, float sec) { v->g = fm_minf(v->g, fm_expf(-6.9078f / (sec * mtof((float)v->note)))); }
static void bass_on(int note, float vel, int32_t gate, int how)
{
    bass_t *v;
    float n = (float)note - (how == BA_SLIDE ? 2.0f : 0.0f), per = HSR / mtof(n), a, lp = 0.0f, mean = 0.0f, rq, rp, pick = bs_pick ? 0.11f : 0.19f;
    float bright = bs_pick ? 0.62f + 0.34f * vel : 0.40f + 0.40f * vel, t60 = 4.2f - 0.045f * (float)(note - 28), scr = bs_pick ? 0.12f : 0.05f, edge = bs_pick ? 0.72f : 0.52f;
    int i, len;
    if (bs[bs_cur].on)
        bass_damp(&bs[bs_cur], 0.055f);
    bs_cur ^= 1;
    v = &bs[bs_cur];
    if (how == BA_DEAD)
        t60 = 0.050f, bright = 0.55f, scr = 0.35f;
    v->dk = v->on ? v->last : 0.0f;
    v->b = 0.105f - 0.075f * bright;
    v->d = per - v->b;
    v->dt = HSR / mtof((float)note) - v->b;
    v->g = fm_expf(-6.9078f / (t60 * mtof((float)note)));
    v->prev = 0.0f;
    v->env = 0.0f;
    v->gate = gate >> 1;
    v->note = (uint8_t)note;
    v->on = 1;
    v->lvl = vel;
    len = (int)per + 2;
    rq = 1.0f / pick, rp = 1.0f / (1.0f - pick);
    a = 0.12f + 0.62f * bright * (0.4f + 0.6f * vel);
    for (i = 0; i < len; i++) {                  /* drawn aside at the finger's place */
        float pos = (float)i / per, x = (pos < pick ? pos * rq : (1.0f - pos) * rp) * (1.0f - edge) + (pos < pick ? edge : -edge * pick * rp);
        x += noise() * scr;
        lp += (x - lp) * a;
        v->buf[(v->w - 1 - i) & (KB_N - 1)] = lp;
    }
    for (i = 0; i < len; i++) {
        float pos = (float)i / per, x = (pos < pick ? pos * rq : (1.0f - pos) * rp) * (1.0f - edge) + (pos < pick ? edge : -edge * pick * rp);
        lp += (x - lp) * a;
        v->buf[(v->w - 1 - i) & (KB_N - 1)] = lp;
        mean += lp;
    }
    mean /= (float)len;
    for (i = 0; i < len; i++)
        v->buf[(v->w - 1 - i) & (KB_N - 1)] = (v->buf[(v->w - 1 - i) & (KB_N - 1)] - mean) * vel;
    en_hits[HIT_BASS]++;
    en_notes_played++;
}
static void render_bass(uint32_t n)
{
    int i;
    uint32_t j;
    float lv = mixg[MX_RHYTHM] * fade * 0.92f, hp = co.ba_hp, lp = co.ba_lp * (bs_pick ? 1.6f : 1.0f);
    if (!bs[0].on && !bs[1].on && fm_fabsf(ba_z[2]) < 1e-6f)
        return;
    for (j = 0; j < n; j++)
        tb0[j] = 0.0f;
    for (i = 0; i < 2; i++) {
        bass_t *v = &bs[i];
        float *buf = v->buf, d = v->d, dt = v->dt, g = v->g, b = v->b, b1, prev = v->prev, env = v->env, dk = v->dk, peak = 0.0f, y = 0.0f;
        int w = v->w, mp = (int)(v->dt * 0.17f) + 1;
        if (!v->on)
            continue;
        if (v->gate > 0) {
            v->gate -= (int32_t)n;
            if (v->gate <= 0) {
                v->gate = 0;
                bass_damp(v, 0.075f);
                g = v->g;
            }
        }
        b1 = (1.0f - b) * g, b *= g;
        for (j = 0; j < n; j++) {
            float rd, x, o;
            int k;
            d += (dt - d) * 0.0011f;             /* (a slide takes about 60 ms) */
            k = (int)d;
            rd = d - (float)k;
            x = buf[(w - k) & (KB_N - 1)];
            x += (buf[(w - k - 1) & (KB_N - 1)] - x) * rd;
            o = b1 * x + b * prev;
            prev = x;
            buf[w] = o;
            x = o - 0.85f * buf[(w - mp) & (KB_N - 1)];
            w = (w + 1) & (KB_N - 1);
            env += (1.0f - env) * 0.055f;
            dk *= 0.975f;
            y = x * env + dk;
            tb0[j] += y;
            o = fm_fabsf(o);
            peak = o > peak ? o : peak;
        }
        v->w = w, v->d = d, v->prev = prev, v->env = env, v->dk = fm_fabsf(dk) < 1e-6f ? 0.0f : dk, v->last = y;
        if (peak < 6e-4f && fm_fabsf(dk) < 2e-4f) {
            v->on = 0;
            v->last = v->dk = 0.0f;
        }
    }
    for (j = 0; j < n; j++) {                    /* a small amp: no rumble, the top rolled off, a little squeeze */
        float x = tb0[j];
        ba_z[0] += (x - ba_z[0]) * hp;
        x = softclip((x - ba_z[0]) * 1.25f);
        ba_z[1] += (x - ba_z[1]) * lp;
        ba_z[2] += (ba_z[1] - ba_z[2]) * lp;
        x = (ba_z[2] * 0.72f + ba_z[1] * 0.28f) * lv;
        hl[j] += x;
        hr[j] += x;
        hroom[j] += x * 0.03f;
    }
}

/* -------------------------------------------------- the rhythm guitar --- */
/* four strings of a bright electric guitar. The hand goes up and down in sixteenths without stopping; where it does not
 * press a chord it only scratches the stopped strings. All of it goes through the wah pedal: a peak that follows the
 * foot, whose way through the bar is written beside the strokes */
static struct {
    int16_t wait;
    uint8_t note;
    float vel, br, t60;
    int32_t gate;
} pend[NGT];                                     /* strings about to be struck: the hand takes time to cross them */
static struct {
    float scr, scd, s_hp, s_lp, s_bd;            /* the scratch */
    float ped, pedt, hp, lo, bd, l1, l2;         /* the pedal, the pickup, the wah, the speaker */
    const char *pat;                             /* the pedal's line, two bars: 0-9 a place, '.' stay */
    int at;                                      /* the bar's first step in it */
    uint8_t idle;
} gt;

static void gtr_stroke(const uint8_t *nt, float vel, int up, int32_t gate, int ring)
{
    int k, n = 0;
    for (k = 0; k < NGT; k++) {
        int i = up ? NGT - 1 - k : k;
        if (!nt[i])
            continue;
        pend[i].note = nt[i];
        pend[i].vel = vel * (up ? 0.84f + 0.04f * (float)i : 1.0f - 0.03f * (float)i);
        pend[i].wait = (int16_t)(1.0f + (float)n * (up ? 0.0026f : 0.0034f) * HSR);
        pend[i].gate = gate;
        pend[i].br = 0.74f + 0.20f * vel;
        pend[i].t60 = ring ? 2.2f : 1.3f;
        n++;
    }
    gt.scr = fm_maxf(gt.scr, vel * 0.16f);       /* (the pick is heard crossing them) */
    gt.scd = 0.9952f;
    en_hits[HIT_GTR]++;
    en_notes_played++;
}
static void gtr_scratch(float v, int up)
{
    int k;
    for (k = 0; k < NGT; k++)
        if (gs[KS_GT + k].on)
            ks_damp(&gs[KS_GT + k], 0.022f);
    gt.scr = v;
    gt.scd = up ? 0.9952f : 0.9964f;             /* (10 to 13 ms to 1/e) */
}
static void render_guitar(uint32_t n)
{
    uint32_t j0, j;
    int k, any = gt.scr > 1e-4f;
    float w = pf(P_WIDTH), lv = 0.94f * mixg[MX_GROOVE] * fade, gl = lv * (1.0f + 0.52f * w), gr = lv * (1.0f - 0.52f * w);
    float wk = pf(P_WAH), wet = fm_minf(wk * 1.6f, 1.0f), dry = (1.0f - wet) * 0.36f + 0.11f, dep = fm_minf(0.25f + wk, 1.0f);
    float hp = co.gt_hp, lp = co.gt_lp, shp = co.sc_hp;
    for (k = 0; k < NGT; k++)
        any |= gs[KS_GT + k].on || pend[k].wait > 0;
    if (!any) {
        if (gt.idle > 30)
            return;
        gt.idle++;
    } else {
        gt.idle = 0;
    }
    for (j0 = 0; j0 < n; j0 += SUB) {
        uint32_t m = n - j0 < SUB ? n - j0 : SUB;
        float *t = tb0 + j0, pos, f, q, lo = gt.lo, bd = gt.bd, l1 = gt.l1, l2 = gt.l2, h = gt.hp, scr = gt.scr, scd = gt.scd;
        for (j = 0; j < m; j++)
            t[j] = 0.0f;
        for (k = 0; k < NGT; k++) {
            if (pend[k].wait > 0) {
                pend[k].wait = (int16_t)(pend[k].wait - (int)m);
                if (pend[k].wait <= 0) {
                    pend[k].wait = 0;
                    ks_pluck(&gs[KS_GT + k], (float)pend[k].note, pend[k].vel * 0.55f, pend[k].gate >> 1, pend[k].br, pend[k].t60, 0.13f, 0.20f, 0.62f, 0.22f);
                }
            }
            ks_run(&gs[KS_GT + k], t, m, co.ek, 0.035f);
        }
        gt.ped += (gt.pedt - gt.ped) * ((float)m * (1.0f / (0.034f * HSR)));   /* the foot */
        pos = 0.42f + (gt.ped - 0.42f) * dep;
        f = 2.0f * fm_sinf(FM_PI * 410.0f * fm_exp2f(2.45f * pos) * (0.85f + 0.15f * tonek) / HSR);
        q = 0.25f + 0.12f * pos;
        for (j = 0; j < m; j++) {
            float x = t[j], y, z;
            if (scr > 1e-4f) {                   /* stopped strings: a dull burst, a little of the pick's click */
                z = noise() * scr;
                gt.s_hp += (z - gt.s_hp) * shp;
                z -= gt.s_hp;
                gt.s_lp += (z - gt.s_lp) * 0.80f;
                x += gt.s_lp * 1.25f;
                scr *= scd;
            }
            h += (x - h) * hp;
            x = softclip((x - h) * 1.5f);
            lo += f * bd;
            y = x - lo - q * bd;
            bd += f * y;
            y = (bd * (q * 1.9f) + lo * 0.10f) * wet + x * dry;
            l1 += (y - l1) * lp;
            l2 += (l1 - l2) * lp;
            hl[j0 + j] += l2 * gl;
            hr[j0 + j] += l2 * gr;
            hroom[j0 + j] += l2 * lv * 0.12f;
            hecho[j0 + j] += l2 * lv * 0.06f;
        }
        gt.lo = fm_flush(lo), gt.bd = fm_flush(bd), gt.l1 = l1, gt.l2 = l2, gt.hp = h, gt.scr = scr < 1e-4f ? 0.0f : scr;
    }
    en_pedal = gt.ped;
}

/* -------------------------------------------------------- the clavinet --- */
/* a hammer under each key presses the string on an anvil at its very end, and a pickup sits close by: every harmonic is
 * there and the sound barks. Wool stops it the moment the key is let go */
static uint8_t cv_age[NCLV], cv_n, cv_keyed[NCLV];
static float cl_z[6], cl_thud;
static void clav_on(int note, float vel, int32_t gate, int key)
{
    int k, b = 0;
    uint32_t best = 0;
    ks_t *v;
    float hi = fm_clampf(((float)note - 36.0f) * (1.0f / 48.0f), 0.0f, 1.0f);
    for (k = 0; k < NCLV; k++) {                 /* the same key again, a free string, or the oldest */
        uint32_t a = gs[KS_CV + k].on ? (uint32_t)(uint8_t)(cv_n - cv_age[k]) + 1u : 1000u;
        if (gs[KS_CV + k].on && gs[KS_CV + k].note == note)
            a = 2000u;
        if (a > best)
            best = a, b = k;
    }
    cv_age[b] = ++cv_n;
    cv_keyed[b] = (uint8_t)key;
    v = &gs[KS_CV + b];
    ks_pluck(v, (float)note, vel * 0.62f, gate >> 1, 0.80f + 0.20f * vel, 3.4f - 2.0f * hi, 0.035f + 0.02f * hi, 0.115f + 0.05f * hi, 1.0f, 0.05f);
    cl_thud = fm_maxf(cl_thud, vel * 0.35f);
    en_notes_played++;
}
static void clav_off(int note)
{
    int k;
    for (k = 0; k < NCLV; k++)
        if (gs[KS_CV + k].on && gs[KS_CV + k].note == note && cv_keyed[k])
            ks_damp(&gs[KS_CV + k], 0.05f);
}
static void render_clav(uint32_t n)
{
    int k, any = 0;
    uint32_t j;
    float w = pf(P_WIDTH), lv = 1.30f * mixg[MX_GROOVE] * fade, dry = 1.0f - 0.5f * fm_minf(pf(P_PHASER) * 1.6f, 1.0f), gl = lv * dry * (1.0f - 0.50f * w), gr = lv * dry * (1.0f + 0.50f * w);
    for (k = 0; k < NCLV; k++)
        any |= gs[KS_CV + k].on;
    if (!any && fm_fabsf(cl_z[3]) < 1e-6f && cl_thud < 1e-4f)
        return;
    for (j = 0; j < n; j++)
        tb0[j] = 0.0f;
    for (k = 0; k < NCLV; k++)
        ks_run(&gs[KS_CV + k], tb0, n, 0.30f, 0.030f);
    for (j = 0; j < n; j++) {
        float x = tb0[j], y;
        cl_z[5] += (noise() * cl_thud - cl_z[5]) * 0.12f;
        cl_thud *= 0.990f;
        x += cl_z[5] * 0.5f;
        cl_z[0] += (x - cl_z[0]) * co.cl_hp;
        x = softclip((x - cl_z[0]) * 1.9f);
        cl_z[1] += co.cl_f * cl_z[2];            /* the preamp's bump, about 1.9 kHz */
        y = x - cl_z[1] - 0.9f * cl_z[2];
        cl_z[2] += co.cl_f * y;
        y = x * 0.50f + cl_z[2] * 0.42f;
        cl_z[3] += (y - cl_z[3]) * co.cl_lp;
        cl_z[4] += (cl_z[3] - cl_z[4]) * co.cl_lp;
        y = cl_z[4];
        hphase[j] += y * lv;
        hl[j] += y * gl;
        hr[j] += y * gr;
        hroom[j] += y * lv * 0.11f;
        hecho[j] += y * lv * 0.05f;
    }
}

/* ---------------------------------------------------- the electric piano --- */
/* TINE ROOM's: two-operator FM (the modulator at the note, its index the bark), a bell on the strike, a bloom that
 * settles. Then a small amp and the suitcase's tremolo from side to side */
#define NEP 11
typedef struct {
    float pc, pb, ic, ib, amp, dec, ex, exd, idx, ifl, idd, bell, bd, att, atti, env, ek;
    int32_t gate;
    uint8_t on, note, lead, damped;
} ep_t;
static ep_t ep[NEP];
static float ep_z[3], trm_ph;
static void ep_damp(ep_t *v, float sec)
{
    v->ek = htau(sec);
    v->damped = 1;
}
static void ep_on(int note, float vel, int32_t gate, int lead)   /* lead: 0 the chords, 1 the tune, 2 the keys */
{
    ep_t *v = 0;
    int i;
    float f0, lowest = 1e9f, lo, a;
    vel = fm_clampf(vel, 0.02f, 1.0f);
    for (i = 0; i < NEP; i++)
        if (ep[i].on && ep[i].note == note && !ep[i].damped)
            ep_damp(&ep[i], 0.02f);
    for (i = 0; i < NEP; i++) {
        float l = ep[i].on ? ep[i].amp * ep[i].env * (ep[i].damped ? 0.3f : 1.0f) * (ep[i].lead ? 3.0f : 1.0f) : -1.0f;
        if (l < lowest)
            lowest = l, v = &ep[i];
    }
    f0 = mtof((float)note);
    lo = fm_clampf((60.0f - (float)note) * (1.0f / 30.0f), -0.8f, 1.0f);
    v->ic = f0 / HSR;
    v->pc = v->pb = 0.0f;
    v->dec = htau(fm_clampf(1.35f * fm_exp2f(-((float)note - 36.0f) * (1.0f / 20.0f)), 0.28f, 1.35f) * 1.25f);
    a = 0.06f + 0.94f * fm_powf(vel, 1.5f);
    v->amp = a * (1.0f - 0.20f * fm_maxf(-lo, 0.0f));
    v->ex = 0.35f + 0.5f * vel;
    v->exd = htau(0.09f + 0.08f * fm_maxf(lo, 0.0f));
    v->idx = (0.075f + vel * vel * 0.34f) * (1.0f + 0.5f * fm_maxf(lo, 0.0f)) * (1.0f - 0.35f * fm_maxf(-lo, 0.0f));
    v->ifl = 0.046f + 0.030f * vel + 0.03f * fm_maxf(lo, 0.0f);
    v->idd = htau(0.16f + 0.22f * (1.0f - vel));
    {
        int r = note < 48 ? 9 : note < 60 ? 7 : note < 72 ? 5 : note < 84 ? 3 : 2;
        float fb = f0 * (float)r * 1.004f;
        v->ib = (fb > 5600.0f ? f0 * 2.0f : fb) / HSR;
        v->bell = (0.03f + 0.15f * vel) * a;
        v->bd = htau(0.030f + 0.04f * (1.0f - vel));
    }
    v->att = 0.0f;
    v->atti = 1.0f / ((0.0009f + 0.0030f * (1.0f - vel)) * HSR);
    v->env = 1.0f;
    v->ek = 1.0f;
    v->gate = gate >> 1;
    v->note = (uint8_t)note;
    v->lead = (uint8_t)lead;
    v->on = 1;
    v->damped = 0;
    en_notes_played++;
}
static void ep_off(int note)
{
    int i;
    for (i = 0; i < NEP; i++)
        if (ep[i].on && ep[i].lead == 2 && ep[i].note == note && !ep[i].damped)
            ep_damp(&ep[i], 0.09f);
}
static void render_keys(uint32_t n)
{
    int i, any = 0;
    uint32_t j;
    float pk = 0.0f, t0, t1, dt, dry = 1.0f - 0.5f * fm_minf(pf(P_PHASER) * 1.6f, 1.0f), dep = 0.22f + 0.22f * pf(P_WIDTH);
    for (i = 0; i < NEP; i++)
        any |= ep[i].on;
    if (!any && fm_fabsf(ep_z[1]) < 1e-6f)
        return;
    for (j = 0; j < n; j++)
        tb0[j] = 0.0f;
    for (i = 0; i < NEP; i++) {
        ep_t *v = &ep[i];
        float pc0 = v->pc, pb = v->pb, ic = v->ic, ib = v->ib, amp = v->amp, dec = v->dec, ex = v->ex, exd = v->exd, idx = v->idx, ifl = v->ifl, idd = v->idd;
        float bell = v->bell, bd = v->bd, att = v->att, atti = v->atti, env = v->env, ek = v->ek, g;
        if (!v->on)
            continue;
        g = (v->lead ? 0.80f * mixg[MX_LEAD] : 0.40f * mixg[MX_GROOVE]) * fade;
        amp *= g, bell *= g;
        if (bell > 1e-4f * g || att < 1.0f) {
            for (j = 0; j < n; j++) {
                float s = sn(pc0 + idx * sn(pc0)) * amp * (1.0f + ex) * att + bell * sn(pb);
                tb0[j] += s * env;
                pc0 = wrap1(pc0 + ic);
                pb = wrap1(pb + ib);
                amp *= dec;
                ex *= exd;
                idx = ifl + (idx - ifl) * idd;
                bell *= bd;
                att = fm_minf(att + atti, 1.0f);
                env *= ek;
            }
        } else {
            for (j = 0; j < n; j++) {
                tb0[j] += sn(pc0 + idx * sn(pc0)) * amp * (1.0f + ex) * env;
                pc0 = wrap1(pc0 + ic);
                amp *= dec;
                ex *= exd;
                idx = ifl + (idx - ifl) * idd;
                env *= ek;
            }
            bell = 0.0f;
        }
        if (g > 0.0f) {
            float r = 1.0f / g;
            amp *= r, bell *= r;
        } else {                                 /* (the part is off: let it die) */
            amp = 0.0f;
        }
        v->pc = pc0, v->pb = pb, v->amp = amp, v->ex = ex, v->idx = idx, v->bell = bell, v->att = att, v->env = env;
        if (v->lead == 1 && en_who == W_KEYS) {
            float l = amp * (1.0f + ex) * env;
            if (l > pk) {
                pk = l;
                if (v->gate > 0)
                    en_lead_pitch = (float)v->note;
            }
        }
        if (v->gate > 0) {
            v->gate -= (int32_t)n;
            if (v->gate <= 0)
                ep_damp(v, v->lead == 1 ? 0.10f : 0.07f);
        }
        if (amp * (1.0f + ex) * env < 2e-4f)
            v->on = 0;
    }
    if (en_who == W_KEYS)
        en_lead_amp += (fm_minf(pk * 1.3f, 1.0f) - en_lead_amp) * 0.4f;
    t0 = dep * sn(trm_ph);
    trm_ph = wrap1(trm_ph + 4.6f * (float)n / HSR);
    t1 = dep * sn(trm_ph);
    dt = (t1 - t0) / (float)n;
    for (j = 0; j < n; j++) {
        float x = tb0[j];
        ep_z[2] += (x - ep_z[2]) * co.ep_hp;
        x = x - ep_z[2];
        x = softclip((x + 0.55f * x * x) * 1.6f) * 0.74f;
        ep_z[0] += (x - ep_z[0]) * co.ep_lp;
        ep_z[1] += (ep_z[0] - ep_z[1]) * co.ep_lp;
        x = ep_z[1];
        hphase[j] += x;
        hl[j] += x * dry * (1.0f + t0);
        hr[j] += x * dry * (1.0f - t0);
        t0 += dt;
        hroom[j] += x * 0.16f;
        hecho[j] += x * 0.12f;
    }
}

/* ------------------------------------------------------ the lead guitar --- */
/* a hollow electric guitar, the tune in octaves with the thumb */
static int ld_cur;
static float ld_z[6];
static void octaves_on(int note, float vel, int32_t gate, int single)
{
    int k;
    for (k = 0; k < 2; k++)
        if (gs[KS_LD + 2 * ld_cur + k].on)
            ks_damp(&gs[KS_LD + 2 * ld_cur + k], 0.09f);
    ld_cur ^= 1;
    for (k = single ? 1 : 0; k < 2; k++) {
        float n = (float)note - (k ? 0.0f : 12.0f), hi = fm_clampf((n - 45.0f) * (1.0f / 36.0f), 0.0f, 1.0f);
        ks_pluck(&gs[KS_LD + 2 * ld_cur + k], n, vel * (k ? 0.72f : 0.60f), gate >> 1, 0.52f + 0.22f * vel, 5.0f - 2.4f * hi, 0.24f, 0.21f, 0.18f, 0.06f);
    }
    en_notes_played++;
}
static void octaves_off(int note)
{
    int k;
    for (k = 0; k < NLD; k++)
        if (gs[KS_LD + k].on && (gs[KS_LD + k].note == note || gs[KS_LD + k].note + 12 == note))
            ks_damp(&gs[KS_LD + k], 0.12f);
}
static void render_octaves(uint32_t n)
{
    int k, any = 0;
    uint32_t j;
    float w = pf(P_WIDTH), lv = 1.12f * mixg[MX_LEAD] * fade, gl = lv * (1.0f + 0.14f * w), gr = lv * (1.0f - 0.14f * w), peak = 0.0f;
    for (k = 0; k < NLD; k++)
        any |= gs[KS_LD + k].on;
    if (!any && fm_fabsf(ld_z[2]) < 1e-6f)
        return;
    for (j = 0; j < n; j++)
        tb0[j] = 0.0f;
    for (k = 0; k < NLD; k++)
        ks_run(&gs[KS_LD + k], tb0, n, co.ek * 0.6f, 0.10f);
    for (j = 0; j < n; j++) {
        float x = tb0[j];
        ld_z[0] += (x - ld_z[0]) * co.ld_hp;
        x = softclip((x - ld_z[0]) * 1.5f);
        ld_z[1] += (x - ld_z[1]) * co.ld_lp;
        ld_z[2] += (ld_z[1] - ld_z[2]) * co.ld_lp;
        x = ld_z[2] * 0.8f + ld_z[1] * 0.2f;
        hl[j] += x * gl;
        hr[j] += x * gr;
        hroom[j] += x * lv * 0.24f;
        hecho[j] += x * lv * 0.30f;
        x = fm_fabsf(x);
        peak = x > peak ? x : peak;
    }
    if (en_who == W_GTR) {
        en_lead_pitch = (float)gs[KS_LD + 2 * ld_cur + 1].note;
        en_lead_amp += (fm_minf(peak * 3.0f, 1.0f) - en_lead_amp) * 0.3f;
    }
}

/* ------------------------------------------------------------ the flute --- */
/* breath across the edge: noise that rings at the note's own pitch, a chiff on each tongued note, a tone that gets its
 * octave and twelfth as it is blown harder, a vibrato that comes late and is heard in the loudness as much as in the
 * pitch. Three of it: the tune, a second one, the keys */
#define NFL 3
typedef struct {
    uint32_t ph;
    float cur, tgt, gk, env, vel, att, rel, held, vph, drift, br, len, ot;
    float z[5];
    int32_t gate;
    uint8_t on, orn;
} fl_t;
static fl_t fl[NFL];
static float orn_semis = 2.0f;                   /* the scale's next note up, for a turn (set as the note is) */
static void flute_on(int i, int note, float vel, int32_t gate, int orn)
{
    fl_t *v = &fl[i];
    int leg = v->on && v->gate > -(int32_t)(0.025f * HSR) && v->env > 0.05f;
    v->tgt = (float)note;
    if (!leg) {
        v->cur = (float)note - (gate > (int32_t)(0.35f * EN_SR) ? 0.8f : 0.25f);
        v->gk = 1.0f - fm_expf(-(float)SUB / (0.022f * HSR));
        v->ot = 1.0f;                            /* (the tongue) */
        v->br = v->env * 0.4f;
    } else {
        v->gk = 1.0f - fm_expf(-(float)SUB / (0.0075f * HSR));
        v->ot = 0.30f;
    }
    v->held = 0.0f;
    v->vel = vel;
    v->len = (float)gate * (1.0f / EN_SR);
    v->att = 1.0f - fm_expf(-(float)SUB / ((leg ? 0.012f : 0.020f + 0.020f * (1.0f - vel)) * HSR));
    v->rel = 1.0f - fm_expf(-(float)SUB / (0.045f * HSR));
    v->gate = gate >> 1;
    v->orn = (uint8_t)orn;
    v->on = 1;
    en_notes_played++;
}
static void render_flute(uint32_t n)
{
    int i;
    uint32_t j0, j;
    float lv = 0.52f * mixg[MX_LEAD] * fade, w = pf(P_WIDTH);
    for (i = 0; i < NFL; i++) {
        fl_t *v = &fl[i];
        float pn = (i == 1 ? 0.36f : -0.08f) * w, gl = 1.0f - pn, gr = 1.0f + pn;
        if (!v->on)
            continue;
        for (j0 = 0; j0 < n; j0 += SUB) {
            uint32_t m = n - j0 < SUB ? n - j0 : SUB, inc, ph = v->ph;
            float dt = (float)m * (1.0f / HSR), p, hz, vib, et, sw, a0, a1, da, mx, f, bn, an, s1 = v->z[0], s2 = v->z[1], air = v->z[2], jt = v->z[3], dc = v->z[4];
            const float *t0, *t1;
            int bd;
            v->cur += (v->tgt - v->cur) * v->gk;
            v->held += dt;
            v->vph = wrap1(v->vph + 5.1f * (1.0f + 0.06f * v->drift) * dt);
            v->drift += (noise() - v->drift) * 0.004f;
            vib = fm_clampf((v->held - 0.24f) * 2.0f, 0.0f, 1.0f) * sn(v->vph);
            p = v->cur + v->drift * 1.5f + 0.11f * vib;
            if (v->orn) {                        /* a turn: the note, its neighbour above, the note */
                float q = v->len * 0.25f;
                q = q > 0.075f ? 0.075f : q;
                if (v->held > q && v->held < 2.0f * q)
                    p += orn_semis;
            }
            sw = v->len > 0.6f ? 0.78f + 0.26f * fm_sinf(FM_PI * fm_minf(v->held / v->len, 1.0f) * 0.85f) : 0.95f;
            et = v->gate > 0 ? v->vel * sw : 0.0f;
            v->gate -= (int32_t)m;
            a0 = v->env;
            a1 = a0 + (et - a0) * (et > a0 ? v->att : v->rel);
            v->env = a1;
            v->br += (a1 - v->br) * fm_minf(dt * 22.0f, 1.0f);
            v->ot *= 1.0f - dt * 26.0f;
            hz = mtof(p);
            inc = step32(hz);
            bd = wband(v->tgt - 2.0f);
            t0 = WT[WV_FL0][bd];
            t1 = WT[WV_FL1][bd];
            mx = fm_clampf(0.10f + v->br * v->br * 1.25f + 0.45f * v->ot * v->vel + 0.16f * vib, 0.0f, 1.0f);
            f = 2.0f * fm_sinf(FM_PI * fm_minf(hz * 2.0f, 4600.0f) / HSR);
            bn = (0.055f + 0.05f * a1 + 0.42f * v->ot * v->vel) * 0.62f;
            an = 0.014f + 0.020f * a1 + 0.16f * v->ot * v->vel;
            a0 *= (1.0f + 0.12f * vib) * lv, a1 *= (1.0f + 0.12f * vib) * lv;
            da = (a1 - a0) / (float)m;
            for (j = j0; j < j0 + m; j++) {
                float nz = noise(), y, h, x;
                ph += inc;
                x = wti(t0, ph);
                x += (wti(t1, ph) - x) * mx;
                nz *= 0.75f + 0.5f * x;          /* (the breath comes in puffs, at the note's rate) */
                s1 += f * s2;
                h = nz - s1 - 0.22f * s2;
                s2 += f * h;
                air += (nz - air) * co.fl_air;
                jt += (nz - jt) * 0.005f;
                y = (x * (0.96f + 1.3f * jt) + s2 * bn + (nz - air) * an) * a0;
                dc += (y - dc) * 0.02f;
                y -= dc;
                a0 += da;
                hl[j] += y * gl;
                hr[j] += y * gr;
                hecho[j] += y * 0.42f;
                hroom[j] += y * 0.44f;
            }
            v->ph = ph, v->z[0] = s1, v->z[1] = s2, v->z[2] = air, v->z[3] = jt, v->z[4] = dc;
            if (!i && en_who == W_FLUTE)
                en_lead_pitch = p, en_lead_amp = v->env;
            if (v->gate < 0 && v->env < 3e-4f) {
                v->on = 0;
                break;
            }
        }
    }
}

/* -------------------------------------------------------- the strings --- */
/* sections: every note is two players, or three for a line, each with a place, a pitch that wanders a little, a vibrato of its own, and a
 * moment of its own to change notes. Four notes hold the harmony; two more carry a line */
#define NPL 3
typedef struct {
    uint32_t ph;
    float cur, tgt, gk, dr, vph, vr, amp;
    int16_t wait;
} pl_t;
typedef struct {
    pl_t o[NPL];
    float env, vel, att, rel, held;
    int32_t gate;
    const float *t;
    uint8_t on, note, trem;
} sv_t;
#define NST 6
static sv_t st[NST];
static float st_z[2][3], sec_tr;

static void sec_on(sv_t *v, int note, float vel, int32_t gate, float att, int trem)
{
    float leg_k = att < 0.05f ? 0.20f : 0.060f;   /* (a run goes from note to note, a held chord slides into the next) */
    int k, leg = v->on && v->gate > -(int32_t)(0.05f * HSR) && v->env > 0.02f;
    if (leg && v->note == note && v->gate > (int32_t)(0.02f * HSR) && gate > 0x1000000) {   /* (the same note goes on) */
        v->vel = vel;
        v->trem = (uint8_t)trem;
        v->gate = gate >> 1;
        return;
    }
    for (k = 0; k < NPL; k++) {
        pl_t *o = &v->o[k];
        o->tgt = (float)note;
        if (!leg) {
            o->cur = (float)note - 0.12f * (0.6f + 0.8f * frand());
            o->wait = (int16_t)((float)k * 0.008f * HSR * frand());
            o->vr = 5.3f + 0.9f * frand();
            o->vph = frand();
            o->gk = 0.05f;
        } else {
            o->wait = (int16_t)(1.0f + (att < 0.05f ? 0.006f : 0.040f) * HSR * frand());
            o->gk = leg_k;
        }
    }
    if (!leg)
        v->held = 0.0f;
    v->note = (uint8_t)note;
    v->vel = vel;
    v->att = 1.0f - fm_expf(-(float)SUB / (att * HSR));
    v->rel = 1.0f - fm_expf(-(float)SUB / (0.11f * HSR));
    v->gate = gate >> 1;
    v->trem = (uint8_t)trem;
    v->t = WT[WV_BOW][wband((float)note)];
    v->on = 1;
}
static void sec_off(sv_t *v, float rel)
{
    v->gate = 0;
    v->rel = 1.0f - fm_expf(-(float)SUB / (rel * HSR));
}
static int sec_any(const sv_t *v, int n)
{
    int i, a = 0;
    for (i = 0; i < n; i++)
        a |= v[i].on;
    return a;
}
static float sec_run(sv_t *v, int np, float *const *bus, uint32_t m, float gain)   /* a note's sub-block; its level */
{
    static const float DET[NPL] = {0.0f, -0.11f, 0.13f};
    float et = v->gate > 0 ? v->vel : 0.0f, e0, vd, dt = (float)m * (1.0f / HSR), rm = 1.0f / (float)m;
    const float *t = v->t;
    int k;
    v->held += dt;
    v->gate -= (int32_t)m;
    v->env += (et - v->env) * (et > v->env ? v->att : v->rel);
    e0 = v->env * gain;
    vd = 0.13f * fm_clampf(v->held * 1.6f, 0.0f, 1.0f);
    for (k = 0; k < np; k++) {
        pl_t *o = &v->o[k];
        float a = o->amp, b = e0, da, *x = bus[np == 2 ? k + (v->note & 1 ? 1 : 0) : k], *end = x + m;
        uint32_t ph = o->ph, inc;
        if (o->wait > 0)
            o->wait = (int16_t)(o->wait - (int)m);
        else
            o->cur += (o->tgt - o->cur) * o->gk;
        o->vph = wrap1(o->vph + o->vr * dt);
        o->dr += (noise() - o->dr) * 0.003f;
        if (v->trem)                             /* short fast bows, each player's own */
            b *= 0.40f + 0.75f * fm_fabsf(sn(o->vph * 1.0f + sec_tr * (1.0f + 0.07f * (float)k) + 0.33f * (float)k));
        inc = step32(mtof(o->cur + vd * sn(o->vph) + o->dr * 0.8f + DET[k] * 0.85f));
        da = (b - a) * rm;
        o->amp = b;
        for (; x < end; x++) {
            *x += wti(t, ph) * a;
            ph += inc;
            a += da;
        }
        o->ph = ph;
    }
    if (v->gate < 0 && v->env < 3e-4f) {
        v->on = 0;
        for (k = 0; k < NPL; k++)
            v->o[k].amp = 0.0f;
    }
    return v->env;
}
static void spread(float *const *bus, uint32_t m, float w)   /* the three places, to left and right */
{
    float near_ = 0.40f + 0.30f * w, far_ = 0.40f - 0.30f * w, *c = bus[0], *l = bus[1], *r = bus[2];
    uint32_t j;
    for (j = 0; j < m; j++) {
        float a = l[j], b = r[j], x = c[j] * 1.10f;
        l[j] = x + a * near_ + b * far_;
        r[j] = x + b * near_ + a * far_;
    }
}
static void render_sections(uint32_t n)
{
    int i, s;
    uint32_t j0, j;
    float w = pf(P_WIDTH), lb = mixg[MX_BAND] * fade, ll = 1.19f * mixg[MX_LEAD] * fade;
    float *const bus[3] = {tb2, tb0, tb1}, *l = tb0, *r = tb1;
    if (!sec_any(st, NST)) {
        en_strings = 0.0f;
        return;
    }
    for (j0 = 0; j0 < n; j0 += SUB) {
        uint32_t m = n - j0 < SUB ? n - j0 : SUB;
        float e = 0.0f, lp = co.st_lp, hp = co.st_hp;
        sec_tr += 6.6f * (float)m / HSR;
        sec_tr -= fm_floorf(sec_tr * 0.01f) * 100.0f;
        for (j = 0; j < m; j++)
            l[j] = r[j] = tb2[j] = 0.0f;
        for (i = 0; i < NST; i++)
            if (st[i].on)
                e += sec_run(&st[i], i < 4 ? 2 : 3, bus, m, i >= 4 && en_who == W_STRINGS ? ll * 1.10f : lb);
        spread(bus, m, w);
        en_strings = fm_minf(e * 0.5f, 1.0f);
        lp *= 0.55f + 0.45f * fm_minf(e * 0.7f, 1.0f);   /* (harder bows are brighter) */
        for (s = 0; s < 2; s++) {
            float *x = s ? r : l, z0 = st_z[s][0], z1 = st_z[s][1], z2 = st_z[s][2], *o = (s ? hr : hl) + j0, *h = hroom + j0;
            for (j = 0; j < m; j++) {
                float y;
                z0 += (x[j] - z0) * lp;
                z1 += (z0 - z1) * lp;
                z2 += (z1 - z2) * hp;
                y = (z1 - z2) * 0.22f;
                o[j] += y;
                h[j] += y * 0.40f;
            }
            st_z[s][0] = z0, st_z[s][1] = z1, st_z[s][2] = z2;
        }
        if (en_who == W_STRINGS && st[4].on)
            en_lead_pitch = st[4].o[0].cur, en_lead_amp = st[4].env;
    }
}

/* ---------------------------------------------------------- the brass --- */
/* a small section: each note a player or two. A note begins with a push that is brighter and louder than what follows,
 * slides up into its pitch, and its brightness follows its breath; a fall lets the pitch drop away */
#define NBR 8
enum { BR_STAB, BR_HOLD, BR_FALL, BR_SWELL };
typedef struct {
    uint32_t ph, ph2;
    float tgt, bend, bk, env, vel, att, rel, br, held, len, vph, vr, dr, det, pan;
    int32_t gate;
    int16_t wait;
    uint8_t on, how, lead, bd;
} br_t;
static br_t br[NBR];
static float br_z[2][6];
static void brass_on(int i, int note, float vel, int32_t gate, int how, int lead)
{
    static const float PAN[4] = {0.45f, -0.35f, 0.20f, -0.55f};
    br_t *v = &br[i & (NBR - 1)];
    int leg = lead && v->on && v->gate > -(int32_t)(0.012f * HSR) && v->env > 0.1f;
    v->tgt = (float)note;
    v->bend = leg ? v->bend : -0.7f - 0.3f * frand();
    v->bk = 1.0f - fm_expf(-(float)SUB / ((how == BR_SWELL ? 0.06f : 0.020f) * HSR));
    v->wait = leg ? 0 : (int16_t)(1.0f + 0.010f * (float)(i & 3) * (0.5f + 0.5f * frand()) * HSR);
    v->held = 0.0f;
    v->vel = vel;
    v->att = 1.0f - fm_expf(-(float)SUB / ((how == BR_SWELL ? 0.045f : 0.011f) * HSR));
    v->rel = 1.0f - fm_expf(-(float)SUB / ((how == BR_FALL ? 0.060f : 0.028f) * HSR));
    v->gate = gate >> 1;
    v->len = (float)gate * (1.0f / EN_SR);
    v->how = (uint8_t)how;
    v->lead = (uint8_t)lead;
    v->bd = (uint8_t)wband((float)note - 1.0f);
    v->det = (i & 1 ? 0.06f : -0.05f);
    v->pan = PAN[i & 3];
    if (!v->on) {
        v->vph = frand();
        v->vr = 4.9f + 0.7f * frand();
        v->env = v->br = 0.0f;
    }
    v->on = 1;
}
static void render_brass(uint32_t n)
{
    int i, s, any = 0;
    uint32_t j0, j;
    float w = pf(P_WIDTH), e = 0.0f;
    for (i = 0; i < NBR; i++)
        any |= br[i].on;
    if (!any)
        return;
    for (j0 = 0; j0 < n; j0 += SUB) {
        uint32_t m = n - j0 < SUB ? n - j0 : SUB;
        float *l = tb0, *r = tb1, dt = (float)m * (1.0f / HSR);
        for (j = 0; j < m; j++)
            l[j] = r[j] = 0.0f;
        for (i = 0; i < NBR; i++) {
            br_t *v = &br[i];
            float et, a0, a1, da, lv, gl, gr, p, x, fr, shape;
            const float *t0, *t1;
            uint32_t ph, inc, ph2, inc2;
            int q;
            if (!v->on)
                continue;
            if (v->wait > 0) {
                v->wait = (int16_t)(v->wait - (int)m);
                continue;
            }
            v->held += dt;
            v->vph = wrap1(v->vph + v->vr * dt);
            v->dr += (noise() - v->dr) * 0.004f;
            if (v->how == BR_FALL && v->gate <= (int32_t)(0.05f * HSR))   /* (the pitch slides off as the breath stops) */
                v->bend -= dt * (9.0f + 18.0f * (v->held - v->len + 0.1f));
            else
                v->bend -= v->bend * v->bk;
            shape = v->how == BR_SWELL ? 0.30f + 0.80f * fm_minf(v->held / (v->len * 0.92f), 1.0f) * fm_minf(v->held / (v->len * 0.92f), 1.0f)
                                       : 0.80f + 0.38f * fm_expf(-v->held * 16.0f);
            et = v->gate > 0 ? v->vel * shape : 0.0f;
            v->gate -= (int32_t)m;
            if (v->how == BR_FALL && v->gate <= 0)
                et = v->vel * fm_maxf(0.55f + (float)v->gate * (1.0f / (0.26f * HSR)), 0.0f);
            a0 = v->env;
            a1 = a0 + (et - a0) * (et > a0 ? v->att : v->rel);
            v->env = a1;
            v->br += (a1 * a1 - v->br) * fm_minf(dt * (a1 * a1 > v->br ? 60.0f : 18.0f), 1.0f);
            e = a1 > e ? a1 : e;
            lv = (v->lead ? 0.28f * mixg[MX_LEAD] : 0.24f * mixg[MX_BAND]) * fade;
            a0 *= lv, a1 *= lv;
            da = (a1 - a0) / (float)m;
            p = v->tgt + v->bend + v->dr * 0.9f + 0.16f * fm_clampf((v->held - 0.30f) * 2.5f, 0.0f, 1.0f) * sn(v->vph);
            inc = step32(mtof(p));
            inc2 = step32(mtof(p + (v->det > 0.0f ? 0.11f : -0.10f)));
            x = fm_clampf(0.25f + 2.9f * v->br * tonek, 0.0f, 2.999f);
            q = (int)x;
            fr = x - (float)q;
            t0 = WT[WV_BR0 + q][v->bd];
            t1 = WT[WV_BR0 + q + 1][v->bd];
            gl = 1.0f - v->pan * w, gr = 1.0f + v->pan * w;
            ph = v->ph, ph2 = v->ph2;
            for (j = 0; j < m; j++) {
                float y = wti(t0, ph), z = wti(t0, ph2);
                y += (wti(t1, ph) - y) * fr;
                z += (wti(t1, ph2) - z) * fr;
                ph += inc, ph2 += inc2;
                l[j] += (y * gl + z * gr) * a0;
                r[j] += (y * gr + z * gl) * a0;
                a0 += da;
            }
            v->ph = ph, v->ph2 = ph2;
            if (v->lead && i == 4 && en_who == W_BRASS)
                en_lead_pitch = p, en_lead_amp = v->env;
            if (v->gate < 0 && v->env < 4e-4f)
                v->on = 0;
        }
        for (s = 0; s < 2; s++) {                /* the bells: two soft peaks; no rumble */
            float *x = s ? r : l, *o = (s ? hr : hl) + j0, *z = br_z[s], f1 = co.br_f1, f2 = co.br_f2, lp = co.br_lp;
            for (j = 0; j < m; j++) {
                float y = x[j], h;
                z[4] += (y - z[4]) * 0.045f;
                y -= z[4];
                z[0] += f1 * z[1];
                h = y - z[0] - 0.8f * z[1];
                z[1] += f1 * h;
                z[2] += f2 * z[3];
                h = y - z[2] - 0.7f * z[3];
                z[3] += f2 * h;
                y = y * 0.62f + z[1] * 0.34f + z[3] * 0.26f;
                z[5] += (y - z[5]) * lp;
                o[j] += z[5];
                hroom[j0 + j] += z[5] * 0.22f;
            }
        }
    }
}

/* ------------------------------------------------------------- drums --- */
/* a small kit in a dead room, close to the microphones: the kick damped with a blanket, a tight snare whose quiet notes
 * between the beats matter as much as the loud ones, hats, two toms, a crash; congas, a shaker, a tambourine, a cowbell */
static struct {
    float ph, x, y, amp, clk, c1;
} kk;
static struct {
    float amp, nz, snap, lo, bd, hp, lp, k;
    uint32_t p1, p2;
} sr_;
static struct {
    float ph, x, amp, f, dec, nz;
} tm_[2];
static struct {
    uint32_t ph[6], inc[6];
    float amp, dec, h1, h2, h3, h4, h5, crash, cbr, l1;
} cy;
static struct {
    float sh, she, shd, sl, tb, tbe, bp, lo, bd, lo2, b2;
} sm;
enum { MD_CONGA_H, MD_CONGA_L, MD_SLAP, MD_MUTE, MD_STICK, MD_BELL, MD_N };
#define MM 3
typedef struct { float f, t60, a; } mode_t_;
static const struct {
    uint8_t n;
    float pan, lvl;
    mode_t_ m[MM];
} MDS[MD_N] = {
    {2, -0.20f, 0.46f, {{268.0f, 0.24f, 1.0f}, {431.0f, 0.075f, 0.45f}}},
    {2, -0.34f, 0.54f, {{184.0f, 0.32f, 1.0f}, {297.0f, 0.10f, 0.45f}}},
    {3, -0.20f, 0.40f, {{344.0f, 0.060f, 0.8f}, {890.0f, 0.042f, 0.6f}, {1560.0f, 0.03f, 0.3f}}},
    {2, -0.26f, 0.30f, {{238.0f, 0.055f, 1.0f}, {520.0f, 0.03f, 0.3f}}},
    {3, 0.10f, 0.42f, {{1710.0f, 0.040f, 0.8f}, {815.0f, 0.055f, 0.7f}, {3400.0f, 0.016f, 0.3f}}},
    {3, 0.30f, 0.20f, {{562.0f, 0.15f, 0.9f}, {845.0f, 0.13f, 0.8f}, {2230.0f, 0.05f, 0.25f}}},
};
static struct { float b1, b2, y1, y2, a; } md[MD_N][MM];
static int md_left[MD_N];
static struct {
    float kp, kd, kck, sd, snd, sf, sh, hh, ho, hc, hh_t, ho_t, cr, sf2, tb, tbf;
    uint32_t i1, i2;
} dc;

static void drums_init(void)
{
    static const float MF[6] = {327.0f, 489.0f, 603.0f, 847.0f, 1103.0f, 1327.0f};
    int i, k;
    for (i = 0; i < 6; i++)
        cy.inc[i] = (uint32_t)(int32_t)(MF[i] * 1.52f * (4294967296.0f / EN_SR));
    for (i = 0; i < MD_N; i++) {
        md_left[i] = 0;
        for (k = 0; k < MDS[i].n; k++) {
            float w = FM_TWO_PI * MDS[i].m[k].f / EN_SR, r = fm_expf(-6.9078f / (MDS[i].m[k].t60 * EN_SR));
            md[i][k].b1 = 2.0f * r * fm_cosf(w);
            md[i][k].b2 = r * r;
            md[i][k].a = MDS[i].m[k].a * fm_sinf(w);
            md[i][k].y1 = md[i][k].y2 = 0.0f;
        }
    }
}
static void mode_hit(int d, float v)
{
    int k;
    if (d == MD_SLAP || d == MD_MUTE)            /* the same skin, stopped */
        for (k = 0; k < MDS[MD_CONGA_H].n; k++)
            md[MD_CONGA_H][k].y1 *= 0.25f, md[MD_CONGA_H][k].y2 *= 0.25f;
    for (k = 0; k < MDS[d].n; k++) {
        md[d][k].y1 = md[d][k].y1 * 0.4f + md[d][k].a * v * MDS[d].lvl * (k ? 0.5f + 0.5f * v : 1.0f);
        md[d][k].y2 *= 0.4f;
    }
    md_left[d] = (int)(MDS[d].m[0].t60 * 1.15f * EN_SR);
}
/* K kick  S snare  g a ghost note  X the stick across the rim  h p o hats: shut, by foot, open  T U toms  C crash
 * c d congas, high and low  L a slap  m a muted one  s shaker  t tambourine  b cowbell */
static void drum_on(int c, float v)
{
    switch (c) {
    case 'K':
        kk.ph = 0.0f;
        kk.x = 1.0f;
        kk.amp = v;
        kk.clk = v * v;
        en_hits[HIT_KICK]++;
        break;
    case 'S': case 'g':
        sr_.amp = v * (c == 'g' ? 0.55f : 1.0f);
        sr_.nz = v;
        sr_.snap = c == 'g' ? 0.0f : v * v;
        sr_.k = c == 'g' ? 0.62f : 1.0f;
        sr_.p1 = sr_.p2 = 0;
        en_hits[HIT_SNARE]++;
        break;
    case 'X': mode_hit(MD_STICK, v); en_hits[HIT_SNARE]++; break;
    case 'h': cy.amp = v * 0.8f; cy.dec = dc.hc; en_hits[HIT_HAT]++; break;
    case 'p': cy.amp = fm_maxf(v * 0.5f, cy.amp * 0.4f); cy.dec = dc.hh; en_hits[HIT_HAT]++; break;
    case 'o': cy.amp = v; cy.dec = dc.ho; en_hits[HIT_HAT]++; break;
    case 'T': case 'U': {
        int i = c == 'U';
        tm_[i].ph = 0.0f, tm_[i].x = 1.0f, tm_[i].amp = v, tm_[i].nz = v * 0.5f;
        en_hits[HIT_SNARE]++;
        break;
    }
    case 'C': cy.crash = fm_minf(cy.crash * 0.5f + v, 1.2f); cy.cbr = 1.0f; en_hits[HIT_CRASH]++; break;
    case 'c': mode_hit(MD_CONGA_H, v); sm.sl = fm_maxf(sm.sl, v * 0.07f); en_hits[HIT_CONGA]++; break;
    case 'd': mode_hit(MD_CONGA_L, v); sm.sl = fm_maxf(sm.sl, v * 0.07f); en_hits[HIT_CONGA]++; break;
    case 'L': mode_hit(MD_SLAP, v); sm.sl = fm_maxf(sm.sl, v * 0.42f); en_hits[HIT_CONGA]++; break;
    case 'm': mode_hit(MD_MUTE, v); sm.sl = fm_maxf(sm.sl, v * 0.10f); en_hits[HIT_CONGA]++; break;
    case 's': sm.sh = v, sm.she = 0.0f; break;
    case 't': sm.tb = v, sm.tbe = 1.0f; break;
    case 'b': mode_hit(MD_BELL, v); break;
    default: break;
    }
}
static void render_drums(uint32_t n)
{
    uint32_t j;
    int i, k;
    float lv = mixg[MX_RHYTHM] * fade * 1.65f, w = pf(P_WIDTH);
    for (j = 0; j < n; j++)
        tbd[j] = tbn[j] = tbm[j] = 0.0f;
    if (kk.amp > 1e-4f) {
        float ph = kk.ph, x = kk.x, a = kk.amp, ck = kk.clk;
        for (j = 0; j < n; j++) {
            float s = sn(ph) * a;
            ph = wrap1(ph + (61.0f + 92.0f * x * x + 10.0f * x) / EN_SR);
            x *= dc.kp;
            a *= dc.kd;
            kk.c1 += (noise() * ck - kk.c1) * dc.kck;
            ck *= 0.985f;
            tbd[j] += softclip(s * 1.45f) * 0.72f + kk.c1 * 1.3f;
        }
        kk.ph = ph, kk.x = x, kk.amp = a, kk.clk = ck;
    }
    if (sr_.amp > 1e-4f || sr_.nz > 1e-4f) {
        float a = sr_.amp, z = sr_.nz, sp = sr_.snap, f = dc.sf * (0.75f + 0.25f * sr_.k), nl = 0.66f * (0.5f + 0.5f * sr_.k);
        for (j = 0; j < n; j++) {
            float q = noise(), y, t;
            sr_.p1 += dc.i1;
            sr_.p2 += dc.i2;
            t = (sn32(sr_.p1) * 0.40f + sn32(sr_.p2) * 0.22f) * a;
            a *= dc.sd;
            sr_.lo += f * sr_.bd;
            y = q - sr_.lo - 0.95f * sr_.bd;
            sr_.bd += f * y;
            y = sr_.bd * 0.7f + y * 0.30f;       /* the wires */
            sr_.hp += (y - sr_.hp) * dc.sh;
            y = (y - sr_.hp) * z;
            z *= dc.snd;
            t += y * nl + q * sp * 0.16f;
            sp *= 0.975f;
            tbd[j] += t * 0.92f;
            rsend[j] += t * 0.16f * lv;
        }
        sr_.amp = a, sr_.nz = z, sr_.snap = sp;
    }
    for (i = 0; i < 2; i++)
        if (tm_[i].amp > 1e-4f) {
            float ph = tm_[i].ph, x = tm_[i].x, a = tm_[i].amp, z = tm_[i].nz, f0 = i ? 82.0f : 124.0f, dec = i ? dc.ho_t : dc.hh_t;
            for (j = 0; j < n; j++) {
                float s = sn(ph) * a * 0.62f + noise() * z * 0.10f;
                ph = wrap1(ph + f0 * (1.0f + 0.35f * x) / EN_SR);
                x *= dc.kp;
                a *= dec;
                z *= 0.997f;
                tbd[j] += s;
                rsend[j] += s * 0.12f * lv;
            }
            tm_[i].ph = ph, tm_[i].x = x, tm_[i].amp = a, tm_[i].nz = z;
        }
    if (cy.amp > 1e-4f || cy.crash > 1e-4f) {    /* metal: six square waves that agree on nothing, and some hiss */
        float a = cy.amp, c = cy.crash, d = cy.dec, hh = dc.cr, b = cy.cbr;
        uint32_t p0 = cy.ph[0], p1 = cy.ph[1], p2 = cy.ph[2], p3 = cy.ph[3], p4 = cy.ph[4], p5 = cy.ph[5];
        for (j = 0; j < n; j++) {
            int32_t s;
            float x, y, z;
            p0 += cy.inc[0], p1 += cy.inc[1], p2 += cy.inc[2], p3 += cy.inc[3], p4 += cy.inc[4], p5 += cy.inc[5];
            s = (int32_t)(p0 >> 31) + (int32_t)(p1 >> 31) + (int32_t)(p2 >> 31) + (int32_t)(p3 >> 31) + (int32_t)(p4 >> 31) + (int32_t)(p5 >> 31);
            z = noise();
            x = ((float)s - 3.0f) * 0.20f + z * 0.55f;
            cy.h1 += (x - cy.h1) * hh;           /* two high-passes for the hat */
            y = x - cy.h1;
            cy.h2 += (y - cy.h2) * hh;
            y -= cy.h2;
            cy.h5 += (y - cy.h5) * 0.62f;        /* (old cymbals: not much above 10 kHz) */
            tbn[j] += cy.h5 * a * 1.05f;
            a *= d;
            if (c > 1e-4f) {
                x = x * 0.6f + z * 0.5f;
                cy.h3 += (x - cy.h3) * 0.33f;
                x -= cy.h3;
                cy.l1 += (x - cy.l1) * (0.34f + 0.5f * b);
                tbn[j] += cy.l1 * c * 0.56f;
                rsend[j] += cy.l1 * c * 0.06f * lv;
                c *= 0.99996f;
                b *= 0.99990f;
                c = c < 0.25f ? c * 0.99998f : c;
            }
        }
        cy.ph[0] = p0, cy.ph[1] = p1, cy.ph[2] = p2, cy.ph[3] = p3, cy.ph[4] = p4, cy.ph[5] = p5;
        cy.amp = a, cy.crash = c, cy.cbr = b;
    }
    for (i = 0; i < MD_N; i++) {
        float *o = i == MD_BELL ? tbn : i == MD_STICK ? tbd : tbm;
        if (md_left[i] <= 0)
            continue;
        md_left[i] -= (int)n;
        for (k = 0; k < MDS[i].n; k++) {
            float y1 = md[i][k].y1, y2 = md[i][k].y2, b1 = md[i][k].b1, b2 = md[i][k].b2;
            for (j = 0; j < n; j++) {
                float y = b1 * y1 - b2 * y2;
                o[j] += y;
                y2 = y1;
                y1 = y;
            }
            md[i][k].y1 = y1, md[i][k].y2 = y2;
        }
        if (md_left[i] <= 0)
            for (k = 0; k < MM; k++)
                md[i][k].y1 = md[i][k].y2 = 0.0f;
    }
    if (sm.sl > 1e-4f) {                         /* the hand on the skin */
        float s = sm.sl;
        for (j = 0; j < n; j++) {
            float x = noise() * s, y;
            s *= 0.9985f;
            sm.lo2 += 0.30f * sm.b2;
            y = x - sm.lo2 - 0.9f * sm.b2;
            sm.b2 += 0.30f * y;
            tbm[j] += sm.b2 * 0.8f;
        }
        sm.sl = s < 1e-4f ? 0.0f : s;
    }
    if (sm.sh > 1e-4f || sm.tb > 1e-4f) {        /* beads; jingles */
        float s = sm.sh, e = sm.she, t = sm.tb, f = dc.sf2;
        for (j = 0; j < n; j++) {
            float x = noise(), y;
            e += (1.0f - e) * 0.0016f;
            s *= 1.0f - 0.0017f * e;
            sm.lo += f * sm.bd;
            y = x - sm.lo - 0.8f * sm.bd;
            sm.bd += f * y;
            tbm[j] += sm.bd * s * e * 0.24f;
            if (t > 1e-4f) {
                float jn = x * (0.35f + 0.65f * (float)((xs(&nrng) & 31u) < 6u));
                sm.bp += (jn - sm.bp) * 0.62f;
                tbn[j] += (jn - sm.bp) * t * 0.85f;
                t *= t > 0.25f * sm.tbe ? 0.9986f : 0.9994f;
            }
        }
        sm.sh = s < 1e-4f ? 0.0f : s, sm.she = e, sm.tb = t < 1e-4f ? 0.0f : t;
    }
    {
        float hl_ = 1.55f * (1.0f - 0.34f * w) * lv, hr_ = 1.55f * (1.0f + 0.34f * w) * lv, cl = (1.0f + 0.44f * w) * lv, cr = (1.0f - 0.44f * w) * lv;
        float lp = co.blp, z1 = sr_.lp;
        for (j = 0; j < n; j++) {
            float d, c = tbm[j];
            cy.h4 += (tbn[j] - cy.h4) * co.blp;  /* (Tone closes the top of the cymbals) */
            d = tbd[j] * lv;
            z1 += (d - z1) * lp;
            c *= 1.2f;
            bufl[j] += z1 + cy.h4 * hl_ + c * cl;
            bufr[j] += z1 + cy.h4 * hr_ + c * cr;
            rsend[j] += c * 0.14f * lv;
        }
        sr_.lp = z1;
    }
}

/* ------------------------------------------------------------- space --- */
/* the phaser on the electric piano and the clavinet: four allpasses swept slowly */
static float ph_z[4], ph_lfo, ph_fb;
static void render_phaser(uint32_t n)
{
    uint32_t j;
    int i;
    float k = pf(P_PHASER), a = 0.60f - 0.35f * sn(ph_lfo), a1, da, fb = 0.50f * k, wet = 0.5f * fm_minf(k * 1.6f, 1.0f);
    ph_lfo = wrap1(ph_lfo + (0.22f + 0.30f * k) * (float)n / HSR);
    a1 = 0.60f - 0.35f * sn(ph_lfo);
    da = (a1 - a) / (float)n;
    if (wet < 0.01f) {
        ph_fb = 0.0f;
        return;
    }
    for (j = 0; j < n; j++) {
        float y = hphase[j] + ph_fb * fb;
        for (i = 0; i < 4; i++) {                /* y = -a x + x1 + a y1, in one state */
            float o = ph_z[i] - a * y;
            ph_z[i] = y + a * o;
            y = o;
        }
        ph_fb = y;
        y *= wet;
        hl[j] += y;
        hr[j] += y;
        a += da;
    }
    for (i = 0; i < 4; i++)
        ph_z[i] = fm_flush(ph_z[i]);
}

#define EC_N 12288
static int16_t ec_b[EC_N] EN_POOL;               /* a tape echo: one loop, each pass darker, and a second head at two thirds */
static int ec_w;
static float ec_d = 7000.0f, ec_t = 7000.0f, ec_lp, ec_hp, ec_l2, ec_ph;
#define ECS 16000.0f
INL float ec_read(float d)
{
    float rd = (float)ec_w - d, a;
    int ri, r2;
    if (rd < 0.0f)
        rd += (float)EC_N;
    ri = (int)rd;
    rd -= (float)ri;
    ri = ri >= EC_N ? EC_N - 1 : ri;
    r2 = ri + 1 >= EC_N ? 0 : ri + 1;
    a = (float)ec_b[ri];
    return (a + ((float)ec_b[r2] - a) * rd) * (1.0f / ECS);
}
static void render_echo(uint32_t n)
{
    uint32_t j;
    float fb = 0.20f + 0.30f * pf(P_ECHO), lp = co.ec_lp, hp = co.ec_hp, w = 0.5f * pf(P_WIDTH), in = 1.3f * pf(P_ECHO);
    float a = 0.5f + w, b = 0.5f - w, wob = 3.0f * sn(ec_ph), dw;
    ec_ph = wrap1(ec_ph + 0.33f * (float)n / HSR);
    dw = (3.0f * sn(ec_ph) - wob) / (float)n;
    for (j = 0; j < n; j++) {
        float l, r, x = hecho[j] * in;
        ec_d += (ec_t - ec_d) * 0.0005f;
        wob += dw;
        ec_lp += (ec_read(ec_d + wob) - ec_lp) * lp;
        ec_hp += (ec_lp - ec_hp) * hp;
        l = ec_lp - ec_hp;
        ec_l2 += (ec_read(ec_d * 0.6666667f + wob) - ec_hp - ec_l2) * lp;
        r = ec_l2 * 0.55f;
        ec_b[ec_w] = (int16_t)(fm_clampf(x + l * fb, -2.0f, 2.0f) * ECS);
        if (++ec_w >= EC_N)
            ec_w = 0;
        hl[j] += l * a + r * b;
        hr[j] += l * b + r * a;
        hroom[j] += (l + r) * 0.20f;
    }
}

/* the hall: eight delays, a Householder mix, damped, two of them moving slowly; two diffusers and a short wait before
 * it, so what is near stays near */
#define NL 8
static const int16_t RV_N[NL] = {1049, 1187, 1361, 1543, 1753, 1987, 2179, 2411};
#define RV_TOT (1049 + 1187 + 1361 + 1543 + 1753 + 1987 + 2179 + 2411)
#define AP0 151
#define AP1 263
#define PD 1024
#define PDN 260                                  /* 12 ms */
static float rv_buf[RV_TOT + AP0 + AP1] EN_POOL, pd_b[PD] EN_POOL;
static float *rv_d[NL], *ap_d[2];
static const int AP_N[2] = {AP0, AP1};
static int rv_p[NL], ap_p[2], pd_w;
static float rv_lp[NL], rv_g[NL], rv_hp, rv_ph;
static int rv_room = -1;
static void render_room(uint32_t n)
{
    uint32_t j;
    int i;
    float room = pf(P_ROOM), send = 0.25f + 0.75f * room, damp = 0.66f - 0.14f * room, wet = 0.17f + 0.25f * room;
    float m0, m1, dm0, dm1;
    if (rv_room != par[P_ROOM]) {                /* how long it rings: 0.35 to 3 s */
        float rt = 0.35f + 2.65f * room * room;
        rv_room = par[P_ROOM];
        for (i = 0; i < NL; i++)
            rv_g[i] = fm_expf(-6.9078f * (float)RV_N[i] / (rt * HSR));
    }
    m0 = 9.0f + 8.0f * sn(rv_ph);                /* (two reads ahead of their line's end, drifting) */
    m1 = 9.0f - 8.0f * sn(rv_ph * 2.0f + 0.3f);
    rv_ph = wrap1(rv_ph + 0.19f * (float)n / HSR);
    dm0 = (9.0f + 8.0f * sn(rv_ph) - m0) / (float)n;
    dm1 = (9.0f - 8.0f * sn(rv_ph * 2.0f + 0.3f) - m1) / (float)n;
    for (j = 0; j < n; j++) {
        float in, x[NL], sum = 0.0f;
        pd_b[pd_w] = hroom[j];
        in = pd_b[(pd_w - PDN) & (PD - 1)] * send;
        pd_w = (pd_w + 1) & (PD - 1);
        rv_hp += (in - rv_hp) * 0.045f;          /* nothing much under 160 Hz goes in */
        in -= rv_hp;
        for (i = 0; i < 2; i++) {
            float *d = ap_d[i], v = d[ap_p[i]], w = in + 0.62f * v;
            d[ap_p[i]] = w;
            in = v - 0.62f * w;
            if (++ap_p[i] >= AP_N[i])
                ap_p[i] = 0;
        }
        for (i = 0; i < NL; i++)
            x[i] = rv_d[i][rv_p[i]];
        {
            int k = (int)m0, p = rv_p[3] + k, q2;
            float f = m0 - (float)k;
            p = p >= RV_N[3] ? p - RV_N[3] : p;
            q2 = p + 1 >= RV_N[3] ? 0 : p + 1;
            x[3] = rv_d[3][p] + (rv_d[3][q2] - rv_d[3][p]) * f;
            k = (int)m1, p = rv_p[6] + k;
            f = m1 - (float)k;
            p = p >= RV_N[6] ? p - RV_N[6] : p;
            q2 = p + 1 >= RV_N[6] ? 0 : p + 1;
            x[6] = rv_d[6][p] + (rv_d[6][q2] - rv_d[6][p]) * f;
            m0 += dm0;
            m1 += dm1;
        }
        for (i = 0; i < NL; i++)
            sum += x[i];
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
        render_phaser(m);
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
enum { E_GTR, E_SCR, E_PED, E_CLAV, E_KEYS, E_LEAD, E_BASS, E_SEC, E_SECOFF, E_BRASS, E_DRUM, E_CHORD, E_N };
#define NEV 208
typedef struct {
    int32_t wait, gate;
    float vel;
    uint16_t pcs;
    uint8_t type, used, a, b;
    uint8_t note[6];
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
            for (k = 0; k < 6; k++)
                e->note[k] = 0;
            return e;
        }
#ifdef EN_HOST
    en_dbg_lost++;
#endif
    return 0;
}
static void lead_on(int who, int lane, int note, float vel, int32_t gate, int orn)
{
    if (orn > 0 && orn < 8)
        orn_semis = (float)orn;
    switch (who) {
    case W_FLUTE: flute_on(lane, note, vel, gate, orn > 0 && orn < 8); break;
    case W_KEYS: ep_on(note, vel, gate, 1); break;
    case W_GTR: octaves_on(note, vel, gate, lane); break;
    case W_STRINGS:                              /* the line, and the same an octave up */
        sec_on(&st[4], note, vel, gate, gate < (int32_t)(0.22f * EN_SR) ? 0.022f : 0.050f, 0);
        if (!lane)
            sec_on(&st[5], note + 12, vel * 0.55f, gate, gate < (int32_t)(0.22f * EN_SR) ? 0.022f : 0.050f, 0);
        en_notes_played++;
        break;
    case W_BRASS:                                /* trumpet and tenor, an octave apart */
        brass_on(4, note, vel, gate, orn == 9 ? BR_FALL : gate > (int32_t)(0.9f * EN_SR) ? BR_HOLD : BR_STAB, 1);
        brass_on(5, note - 12, vel * 0.80f, gate, orn == 9 ? BR_FALL : gate > (int32_t)(0.9f * EN_SR) ? BR_HOLD : BR_STAB, 1);
        en_notes_played++;
        break;
    default: break;
    }
    if (!lane)
        en_hits[HIT_LEAD]++;
}
static void fire(ev_t *e)
{
    int i;
#ifdef EN_HOST
    static const uint8_t ROLE_OF[E_N] = {R_GTR, R_GTR, R_GTR, R_CLAV, R_KEYS, R_LEAD, R_BASS, R_STRINGS, R_STRINGS, R_BRASS, R_DRUM, R_N};
    if (en_dbg_only >= 0 && e->type < E_CHORD && e->type != E_PED) {
        int r = ROLE_OF[e->type];
        r = e->type == E_LEAD && e->b ? R_SECOND : e->type == E_DRUM && e->b ? R_PERC : r;
        if (r != en_dbg_only)
            return;
    }
#endif
    switch (e->type) {
    case E_GTR: gtr_stroke(e->note, e->vel, e->a & 1, e->gate, e->a >> 1 & 1); break;
    case E_SCR: gtr_scratch(e->vel, e->a); break;
    case E_PED: gt.pedt = e->vel; break;
    case E_CLAV:
        for (i = 0; i < 6 && e->note[i]; i++)
            clav_on(e->note[i], e->vel, e->gate, 0);
        en_hits[HIT_CLAV]++;
        break;
    case E_KEYS:
        for (i = 0; i < 6 && e->note[i]; i++)
            ep_on(e->note[i], e->vel * (i ? 1.0f : 0.94f), e->gate, 0);
        en_hits[HIT_KEYS]++;
        break;
    case E_LEAD: lead_on(e->a, e->b, e->note[0], e->vel, e->gate, e->pcs); break;
    case E_BASS: bass_on(e->note[0], e->vel, e->gate, e->a); break;
    case E_SEC: sec_on(&st[e->b], e->note[0], e->vel, e->gate, (float)e->note[1] * 0.01f, e->note[2]); en_notes_played++; break;
    case E_SECOFF:
        for (i = e->b; i < e->note[1]; i++)
            sec_off(&st[i], e->vel);
        break;
    case E_BRASS:
        for (i = 0; i < 4 && e->note[i]; i++)
            brass_on(i, e->note[i], e->vel, e->gate, e->a, 0);
        en_hits[HIT_BRASS]++;
        en_notes_played++;
        break;
    case E_DRUM: drum_on(e->a, e->vel); break;
    case E_CHORD: en_chord_pcs = e->pcs; break;
    default: break;
    }
}

static float bar_left;                           /* samples to the next bar */
static int gap_left, ring_left;                  /* the last chord's ringing, the break after: samples */
static int skipping, jump;

static void times(void)                          /* the echo follows the tempo: three sixteenths, or near a third of a second */
{
    float d = step_len * 0.5f * 3.0f;            /* (at half the rate) */
    while (d < 5600.0f)
        d *= 1.3333333f;
    while (d > 11500.0f)
        d *= 0.5f;
    ec_t = fm_minf(d, (float)(EC_N - 64));
}


#include "stake_band.c"

/* ------------------------------------------------------------ control --- */
static void hush(void)                           /* nothing more to come; what sounds is let go */
{
    int i;
    for (i = 0; i < NEV; i++)
        evq[i].used = 0;
    for (i = 0; i < NGT; i++)
        pend[i].wait = 0;
    for (i = 0; i < NALLSTR; i++)
        if (gs[i].on)
            ks_damp(&gs[i], 0.20f);
    for (i = 0; i < 2; i++)
        if (bs[i].on)
            bass_damp(&bs[i], 0.15f);
    for (i = 0; i < NEP; i++)
        if (ep[i].on)
            ep_damp(&ep[i], 0.18f);
    for (i = 0; i < NFL; i++)
        fl[i].gate = 0;
    for (i = 0; i < NST; i++)
        sec_off(&st[i], 0.30f);
    for (i = 0; i < NBR; i++) {
        br[i].gate = br[i].gate > 0 ? 0 : br[i].gate;
        br[i].how = BR_HOLD;
    }
}
static void quiet(void)
{
    int i, k;
    hush();
    for (i = 0; i < NALLSTR; i++) {
        gs[i].on = 0;
        gs[i].last = gs[i].dk = 0.0f;
    }
    for (i = 0; i < 2; i++) {
        bs[i].on = 0;
        bs[i].last = bs[i].dk = 0.0f;
    }
    for (i = 0; i < NEP; i++)
        ep[i].on = 0;
    for (i = 0; i < NFL; i++)
        fl[i].on = 0, fl[i].env = fl[i].br = 0.0f;
    for (i = 0; i < NST; i++) {
        st[i].on = 0, st[i].env = 0.0f;
        for (k = 0; k < NPL; k++)
            st[i].o[k].amp = 0.0f;
    }
    for (i = 0; i < NBR; i++)
        br[i].on = 0, br[i].env = br[i].br = 0.0f;
    for (i = 0; i < MD_N; i++) {
        md_left[i] = 0;
        for (k = 0; k < MM; k++)
            md[i][k].y1 = md[i][k].y2 = 0.0f;
    }
    kk.amp = kk.clk = sr_.amp = sr_.nz = sr_.snap = tm_[0].amp = tm_[1].amp = cy.amp = cy.crash = sm.sh = sm.tb = sm.sl = gt.scr = cl_thud = 0.0f;
}

static void play_on(int on)
{
    if (on && !en_playing) {
        en_playing = 1;
    } else if (!on && en_playing) {              /* resting: nothing new; what sounds rings away */
        en_playing = 0;
        hush();
        cy.crash *= 0.4f;
        bar_left = 0.0f;
    }
}
static void key_note(int note, int vel)          /* the keys: the electric piano, the clavinet, the flute, the guitar */
{
    static const uint8_t LO[4] = {36, 36, 60, 52}, HI[4] = {96, 84, 93, 82};
    int k = par[P_KEYS] & 3;
    float v = 0.40f + 0.50f * (float)vel * (1.0f / 127.0f);
    while (note < LO[k])
        note += 12;
    while (note > HI[k])
        note -= 12;
    if (vel <= 0) {
        ep_off(note);
        clav_off(note);
        octaves_off(note);
        if (fl[2].on && (int)(fl[2].tgt + 0.5f) == note)
            fl[2].gate = 0;
        return;
    }
    switch (k) {
    case KEYS_CLAV: clav_on(note, v, 0x7FFFFFF, 1); break;
    case KEYS_FLUTE: flute_on(2, note, v, 0x7FFFFFF, 0); break;
    case KEYS_GUITAR: octaves_on(note, v, 0x7FFFFFF, 1); break;
    default: ep_on(note, v, 0x7FFFFFF, 2); break;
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
                    tonek = fm_exp2f((pf(P_TONE) - 0.5f) * 1.5f);
                if (a == P_TONE)
                    dirty = 1;
            }
            break;
        case C_STYLE: style_i = a % EN_NSTYLES; break;
        case C_PLAY: play_on(a); break;
        case C_SKIP:
            if (en_phase != PH_GAP && !skipping) {
                skipping = 1;
                fade_t = 0.0f;
                fade_rate = 1.0f / (1.6f * EN_SR);
            }
            break;
        case C_ON: jump = 1; break;
        case C_HOLD: en_hold_on = (uint8_t)(a != 0); break;
        case C_TRACK_SEED_HI: en_seed_base = (en_seed_base & 0xFFFFu) | ub << 16; break;
        case C_TRACK_SEED_LO: en_seed_base = (en_seed_base & 0xFFFF0000u) | ub; break;
        case C_TRACK_NO:
            en_track_no = (uint32_t)a << 16 | ub;
            quiet();
            skipping = 0;
            fade = fade_t = 1.0f;
            last_song = -1;
            new_song();
            bar_left = EN_SR * 0.25f;
            break;
        case C_NOTE: key_note(a, b); break;
        case C_PANIC: quiet(); break;
        }
    }
}

void en_init(void)
{
    int i, k;
    float *p = rv_buf;
    for (i = 0; i <= SN; i++)
        SINT[i] = fm_sinf(FM_TWO_PI * (float)i / (float)SN);
    waves_init();
    drums_init();
    for (i = 0; i < P_NPARAMS; i++)
        par[i] = PARAMS[i].def;
    tonek = fm_exp2f((pf(P_TONE) - 0.5f) * 1.5f);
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
    for (i = 0; i < PD; i++)
        pd_b[i] = 0.0f;
    for (i = 0; i < EC_N; i++)
        ec_b[i] = 0;
    for (i = 0; i < NALLSTR; i++) {
        gs[i].buf = kg_buf[i];
        gs[i].m = KG_N - 1;
        for (k = 0; k < KG_N; k++)
            kg_buf[i][k] = 0.0f;
    }
    for (i = 0; i < 2; i++) {
        bs[i].buf = kb_buf[i];
        for (k = 0; k < KB_N; k++)
            kb_buf[i][k] = 0.0f;
    }
    quiet();
    dirty = 1;
    style_i = 0;
    skipping = jump = 0;
    fade = fade_t = 1.0f;
    gap_left = ring_left = 0;
    en_track_no = 0;
    en_tracks_played = 0;
    en_notes_played = 0;
    en_phrase = 0;
    en_hold_on = 0;
    last_song = -1;
    new_song();
    bar_left = EN_SR * 0.25f;
}

/* -------------------------------------------------------------- render --- */
static void coefs(void)
{
    float tk = tonek;
    dirty = 0;
    co.ek = 1.0f - htau(0.0007f);
    co.gt_hp = honepole(170.0f);
    co.gt_lp = honepole(fm_minf(5200.0f * tk, 9500.0f));
    co.sc_hp = honepole(620.0f);
    co.cl_hp = honepole(165.0f);
    co.cl_f = 2.0f * fm_sinf(FM_PI * 1950.0f / HSR);
    co.cl_lp = honepole(fm_minf(5600.0f * tk, 9500.0f));
    co.ld_hp = honepole(95.0f);
    co.ld_lp = honepole(fm_minf(2700.0f * tk, 8000.0f));
    co.ba_lp = honepole(2400.0f * (0.55f + 0.45f * tk));
    co.ba_hp = honepole(56.0f);
    co.ep_lp = honepole(fm_minf(4200.0f * tk, 9500.0f));
    co.ep_hp = honepole(70.0f);
    co.st_lp = honepole(fm_minf(6800.0f * tk, 9800.0f));
    co.st_hp = honepole(190.0f);
    co.fl_air = honepole(3600.0f);
    co.br_f1 = 2.0f * fm_sinf(FM_PI * 1150.0f / HSR);
    co.br_f2 = 2.0f * fm_sinf(FM_PI * 2350.0f / HSR);
    co.br_lp = honepole(fm_minf(5600.0f * tk, 9500.0f));
    co.blp = onepole(9500.0f * fm_minf(tk, 1.7f));
    dc.kp = tau(0.018f);
    dc.kd = tau(0.078f);
    dc.kck = onepole(2600.0f);
    dc.sd = tau(0.040f);
    dc.snd = tau(0.058f);
    dc.i1 = (uint32_t)(int32_t)(192.0f * (4294967296.0f / EN_SR));
    dc.i2 = (uint32_t)(int32_t)(331.0f * (4294967296.0f / EN_SR));
    dc.sf = 2.0f * fm_sinf(FM_PI * 2900.0f / EN_SR);
    dc.sh = onepole(480.0f);
    dc.hc = tau(0.020f);
    dc.hh = tau(0.030f);
    dc.ho = tau(0.130f);
    dc.cr = onepole(5000.0f);
    dc.hh_t = tau(0.13f);
    dc.ho_t = tau(0.18f);
    dc.sf2 = 2.0f * fm_sinf(FM_PI * 5000.0f / EN_SR);
    co.ec_lp = honepole(2700.0f * fm_sqrtf(tk));
    co.ec_hp = honepole(280.0f);
    co.lv_rel = tau(0.5f);
    co.lv_att = 1.0f - tau(0.003f);
    co.hp_a = onepole(26.0f);
    co.ta = onepole(fm_clampf(15500.0f * tk, 5000.0f, 19500.0f));
}

static float hp_l, hp_r, lev, ms_l, ms_r;
static float vu_acc_l, vu_acc_r;
static uint32_t vu_n;

static void render_bus(int32_t *out, uint32_t n, float gain)
{
    uint32_t j;
    float lv_rel = co.lv_rel, lv_att = co.lv_att, hp_a = co.hp_a, ta = co.ta;
    fade = fade < fade_t ? fm_minf(fade + fade_rate * (float)n, fade_t) : fm_maxf(fade - fade_rate * (float)n, fade_t);
    for (j = 0; j < n; j++) {
        float l = bufl[j], r = bufr[j], x, vol;
        hp_l += (l - hp_l) * hp_a;
        hp_r += (r - hp_r) * hp_a;
        l = softclip((l - hp_l) * 0.45f);
        r = softclip((r - hp_r) * 0.45f);
        ms_l += (l - ms_l) * ta;
        ms_r += (r - ms_r) * ta;
        l = ms_l * trimg;
        r = ms_r * trimg;
        vu_acc_l += l * l;
        vu_acc_r += r * r;
        x = fm_maxf(fm_fabsf(l), fm_fabsf(r)) * gain;   /* the leveller: above -6 dB only */
        lev = x > lev ? lev + (x - lev) * lv_att : lev * lv_rel;
        vol = lev > 0.5f ? 0.5f / lev : 1.0f;
#ifdef EN_HOST
        en_dbg_gr += (double)(1.0f - vol);
        en_dbg_frames += 1.0;
        en_dbg_pre = x > en_dbg_pre ? x : en_dbg_pre;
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
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 1.5f * 0.66f;
    drain();
    while (n) {
        uint32_t k = n > BLK ? BLK : n, j, h;
        int i, seq = 0;
        if (dirty)
            coefs();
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
                gap_left = (int)(EN_SR * 0.8f);
            } else if (en_phase == PH_END && ring_left > 0) {
                if (ring_left <= (int)k) {       /* the last chord has rung: hands off, the gap */
                    hush();
                    ring_left = 0;
                    en_phase = PH_GAP;
                    en_section = S_GAP;
                    gap_left = (int)(EN_SR * (1.2f + 1.0f * frand()));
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
        if (seq) {
            bar_left -= (float)k;
            en_phrase_pos = fm_clampf(ph_at + ph_step * (1.0f - fm_maxf(bar_left, 0.0f) / bar_all), 0.0f, 1.0f);
        }
        if (en_playing && en_phase == PH_GAP)
            gap_left -= (int)k;
        if (en_playing && en_phase == PH_BODY) { /* the beat, for the screen */
            float bl = step_len * 4.0f;
            beat_x += (float)k;
            if (beat_x >= bl) {
                beat_x -= bl;
                en_beats++;
            }
            en_beat_pos = fm_clampf(beat_x / bl, 0.0f, 1.0f);
        }
        clock_ms(k);
        if (en_playing && en_phase != PH_GAP)    /* the tune's time: held while resting */
            en_track_ms = en_now_ms - pstart;
        else
            pstart = en_now_ms - en_track_ms;
        for (i = 0; i < 4; i++) {
            float t = en_mix_gain(par[P_GROOVE + i]);
            mixg[i] += (t - mixg[i]) * fm_minf((float)k * (1.0f / 900.0f), 1.0f);
            if (t == 0.0f && mixg[i] < 1e-4f)
                mixg[i] = 0.0f;
        }
        h = (k + (uint32_t)rs_ph) >> 1;          /* (the samples at half the rate in this chunk) */
        for (j = 0; j < k; j++)
            bufl[j] = bufr[j] = rsend[j] = 0.0f;
        for (j = 0; j < h; j++)
            hl[j] = hr[j] = hecho[j] = hroom[j] = hphase[j] = 0.0f;
#ifdef EN_HOST
        if (en_dbg_fast) {
            fade = fade < fade_t ? fm_minf(fade + fade_rate * (float)k, fade_t) : fm_maxf(fade - fade_rate * (float)k, fade_t);
            out += 2 * k;
            n -= k;
            continue;
        }
#endif
        render_drums(k);
        if (h) {
            en_lead_amp *= 1.0f - fm_minf((float)h * (1.0f / 3000.0f), 1.0f);
            render_bass(h);
            render_guitar(h);
            render_clav(h);
            render_keys(h);
            render_octaves(h);
            render_flute(h);
            render_sections(h);
            render_brass(h);
        }
        render_space(k, h);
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

#ifdef EN_HOST
void en_dbg_hit(int c, float v) { drum_on(c, v); }
void en_dbg_lead(int who, int note, float vel, float sec, int orn)
{
    en_who = (uint8_t)who;
    lead_on(who, 0, note, vel, (int32_t)(sec * EN_SR), orn);
}
void en_dbg_pad(const int *notes, int n, float vel, float sec)
{
    int i;
    for (i = 0; i < n && i < 4; i++)
        sec_on(&st[i], notes[i], vel, (int32_t)(sec * EN_SR), 0.12f, 0);
}
void en_dbg_brass(const int *notes, int n, float vel, float sec, int how)
{
    int i;
    for (i = 0; i < n && i < 4; i++)
        brass_on(i, notes[i], vel, (int32_t)(sec * EN_SR), how, 0);
}
void en_dbg_gtr(const char *pat, const char *wah, const int *notes, float bpm)
{
    int i, k;
    float st_ = EN_SR * 15.0f / bpm;
    for (i = 0; i < 16 && pat[i]; i++) {
        ev_t *e;
        int c = pat[i];
        if (wah[i] != '.' && (e = ev_new(E_PED, (int32_t)((float)i * st_))) != 0)
            e->vel = (float)(wah[i] - '0') * (1.0f / 9.0f);
        if (c == '.' || !(e = ev_new(c == 'x' ? E_SCR : E_GTR, (int32_t)((float)i * st_))))
            continue;
        e->a = (uint8_t)((i & 1) | (c == 'H' ? 2 : 0));
        e->vel = c == 'x' ? 0.24f : c == 'c' ? 0.62f : 0.82f;
        e->gate = (int32_t)(st_ * (c == 'H' ? 7.0f : 0.62f));
        for (k = 0; k < 4 && c != 'x'; k++)
            e->note[k] = (uint8_t)notes[k];
    }
}
void en_dbg_clav(int note, float vel, float sec) { clav_on(note, vel, (int32_t)(sec * EN_SR), 0); }
void en_dbg_keys(const int *notes, int n, float vel, float sec)
{
    int i;
    for (i = 0; i < n; i++)
        ep_on(notes[i], vel, (int32_t)(sec * EN_SR), 0);
}
void en_dbg_bass(int note, float vel, float sec, int how) { bass_on(note, vel, (int32_t)(sec * EN_SR), how); }
#endif
