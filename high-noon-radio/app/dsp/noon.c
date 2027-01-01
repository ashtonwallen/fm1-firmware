/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * HIGH NOON RADIO: ashtonwallen, 2026 */
/* The instrument (noon.h). One compilation unit, -O2: this file (the parameters, the voices, the spring, the echo and
 * the hall, the render), the written themes (noon_tunes.c), the presets (noon_presets.c) and the arranger
 * (noon_band.c). The command queue and the render's shape are AMB-1's; the strings, the echo, the hall, the schedule
 * and the bus began as SLOW FUZZ's. */
#include "noon.h"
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
    {"Tempo", 70, 130, 100}, {"Players", 0, 4, 4},     {"Tremolo", 0, 100, 45}, {"Spring", 0, 100, 50},
    {"Tone", 0, 100, 50},    {"Echo", 0, 100, 35},   {"Hall", 0, 100, 50},    {"Age", 0, 100, 25},
    {"Width", 0, 100, 65},   {"Length", 0, 4, 1},    {"Keys", 0, 3, 0},
    {"Lead", MIX_OFF, 6, 0}, {"Guitars", MIX_OFF, 6, 0}, {"Band", MIX_OFF, 6, 0}, {"Drums", MIX_OFF, 6, 0},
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
    static const char *const KEYS[4] = {"Guitar", "Whistle", "Trumpet", "Bells"};
    static const char *const PLAYERS[5] = {"Two", "Few", "Half", "Most", "All"};
    if (i == P_LENGTH) {
        put_s(put_u(buf, LEN_MIN[v < 0 ? 0 : v > 4 ? 4 : v]), " min");
    } else if (i == P_KEYS) {
        put_s(buf, KEYS[v < 0 ? 0 : v > 3 ? 3 : v]);
    } else if (i == P_PLAYERS) {
        put_s(buf, PLAYERS[v < 0 ? 0 : v > 4 ? 4 : v]);
    } else if (i == P_TEMPO) {
        put_s(put_u(buf, (uint32_t)(v < 0 ? 0 : v)), "%");
    } else if (i >= P_LEAD) {
        if (v <= MIX_OFF)
            put_s(buf, "Off");
        else
            put_s(put_u(put_s(buf, v > 0 ? "+" : v < 0 ? "-" : ""), (uint32_t)(v < 0 ? -v : v)), " dB");
    } else {
        put_u(buf, (uint32_t)(v < 0 ? 0 : v));
    }
}
float en_mix_gain(int v) { return v <= MIX_OFF ? 0.0f : fm_db2lin((float)v); }

static const char *const SECTION_NAME[S_N] = {"Intro", "Theme", "Bridge", "Riff", "Solo", "Everyone", "Last time", "End", "Gap"};
const char *en_section_name(int s) { return SECTION_NAME[(unsigned)s < S_N ? s : 0]; }
static const char *const WHO_NAME[W_N] = {"", "Guitar", "Whistle", "Trumpet", "Harmonica", "Voice", "Choir", "Strings", "Nylon guitar"};
const char *en_who_name(int w) { return WHO_NAME[(unsigned)w < W_N ? w : 0]; }

#include "noon_tunes.c"
int en_nsongs(void) { return SONG_N; }
const char *en_title(int s) { return SONGS[(unsigned)s < (unsigned)SONG_N ? s : 0].name; }

/* ------------------------------------------------------------ presets --- */
/* the user's nine (Tempo Players Tremolo Spring, Tone Echo Hall Age, Width) and the preset's own: its tunes and plans (XX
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
#include "noon_presets.c"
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
volatile uint32_t en_track_no, en_seed_base = 0x484E5233u, en_track_ms, en_track_len_ms, en_beats, en_phrase;
volatile float en_lead_pitch = 69.0f, en_lead_amp, en_choir, en_strings, en_phrase_pos;
volatile float en_beat_pos, en_vu_l, en_vu_r;
volatile uint32_t en_now_ms, en_notes_played, en_tracks_played;
#ifdef EN_HOST
void (*en_dbg_note)(int bar, int step, int note, float vel, int role, int len);
void (*en_dbg_chord)(int bar, int step, const char *name, int root, uint16_t pcs);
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
enum { MX_LEAD, MX_GTR, MX_BAND, MX_DRUM };
static float mixg[4] = {1.0f, 1.0f, 1.0f, 1.0f}; /* the mix levels, smoothed */
static float tonek = 1.0f, trimg = 1.0f;         /* Tone, as a factor on the filters; the preset's trim */
static float fade = 1.0f, fade_t = 1.0f, fade_rate;
static float step_len = 5000.0f, beat_x;         /* a sixteenth; samples into the beat (the screen's) */
static int beat_steps = 4;                       /* sixteenths in a beat: 4, or 6 in 6/8 */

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
enum { WV_BOW, WV_GLOT, WV_REED, WV_TP0, WV_TP1, WV_TP2, WV_TP3, WV_JAW, WV_N };
#define WN 512
#define WB 4
static float WT[WV_N][WB][WN + 1] EN_POOL;
static const uint8_t WB_H[WB] = {48, 26, 13, 7};
static float wave_amp(int w, int n, float f0)    /* harmonic n's level; f0: about where the table is played (Hz) */
{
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
    case WV_GLOT: return fm_powf(x, -1.30f);     /* the throat, before the mouth shapes it */
    case WV_REED:                                /* a free reed: a narrow pulse, the octave strong */
        a = fm_powf(x, -0.55f) * (n == 1 ? 0.75f : n == 2 ? 1.15f : 1.0f) * (0.65f + 0.35f * fm_fabsf(fm_sinf(x * 1.1f)));
        r = hz * (1.0f / 3600.0f);
        return a / (1.0f + r * r);
    case WV_JAW:
        return fm_powf(x, -0.25f);
    default: {                                   /* a trumpet, soft to loud: the bell lets the highs out, the lips' push
                                                  * decides how far up they go */
        static const float FC[4] = {700.0f, 1250.0f, 2100.0f, 3400.0f};
        float lo = hz * (1.0f / 1150.0f);
        a = lo < 1.0f ? fm_powf(lo, 0.55f) : 1.0f;
        r = hz / FC[w - WV_TP0];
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
                float a = wave_amp(w, n, f0) * (1.0f - 0.30f * (float)n / (float)WB_H[b]);   /* (a softer edge) */
                int ofs = w == WV_GLOT || w == WV_JAW ? 0 : w >= WV_TP0 ? (n * n * 7) & (SN - 1) : (n * n * 23) & (SN - 1);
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
    float tw_hp, tw_f, tw_lp, ny_lp, ny_hp, ny_b1, ny_b2, ba_lp, ba_hp;
    float st_lp, st_hp, wh_air, tp_f1, tp_f2, tp_lp;
    uint32_t i1, i2;
    float kp, kd, kck, sd, snd, sf, sh, blp, ta1, ta2, cyh, cyl, caf;
    float ec_lp, ec_hp, sp_lp, lv_rel, lv_att, hp_a, ta;
} co;
static int dirty = 1;

#define BLK 256
#define SUB 16                                   /* (at half the rate) */
#define HB (BLK / 2 + 1)
static float bufl[BLK], bufr[BLK], rsend[BLK], tbn[BLK], tbd[BLK];
static float hl[HB], hr[HB], hecho[HB], hhall[HB], hspring[HB], tb0[HB], tb1[HB], tb2[HB];   /* half the rate: out, and into each effect */

/* ------------------------------------------------------------ strings --- */
/* a plucked string: a delay line a period long tuned by an allpass, a two-tap loss filter, struck with shaped noise;
 * heard partway along (a comb: the pickup, or the bridge of a wooden guitar) */
#define KG_N 512
#define KB_N 1024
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
#define NNY 6                                    /* the nylon guitar; three more for its tunes; the electric's tunes, the keys, its figures */
#define NNYT 3
#define NALLSTR (NNY + NNYT + 3 + 3 + 2)
enum { KS_NY = 0, KS_NYT = NNY, KS_TW = NNY + NNYT, KS_KY = KS_TW + 3, KS_RF = KS_KY + 3 };
static float kg_buf[NALLSTR][KG_N] EN_POOL;
static float kb_buf[2][KB_N] EN_POOL;
static ks_t gs[NALLSTR], bs[2];
static int bs_cur, nyt_cur, tw_cur, rf_cur;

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

/* ------------------------------------------------- the electric guitars --- */
/* the twang: a heavy string picked close to the bridge, a small amp just starting to push, its tremolo, and the arm:
 * a held note is rocked slowly. The bends are made in a short delay after the amp */
typedef struct {
    float hp, s1, s2, lp, vph, held, bend, bdt, dl;
    float b[256];
    int w;
    uint8_t idle;
} amp_t;
static amp_t am[2];                              /* the tunes' amp, the figures' */
static float tr_ph;                              /* the amps' tremolo */

enum { TW_TUNE, TW_SECOND, TW_FIG, TW_KEY };
static void twang_on(int as, int note, float vel, int32_t gate, int scoop)   /* as: TW_* */
{
    ks_t *v;
    int fig = as == TW_FIG, k;
    float n = (float)note, hi = fm_clampf((n - 40.0f) * (1.0f / 36.0f), 0.0f, 1.0f);
    if (fig) {
        if (gs[KS_RF + rf_cur].on)
            ks_damp(&gs[KS_RF + rf_cur], 0.10f);
        rf_cur ^= 1;
        v = &gs[KS_RF + rf_cur];
    } else if (as == TW_KEY) {                   /* the quietest of the keys' three, or the same note again */
        v = &gs[KS_KY];
        for (k = 1; k < 3; k++)
            if ((gs[KS_KY + k].on ? gs[KS_KY + k].lvl : 0.0f) < (v->on ? v->lvl : 0.0f))
                v = &gs[KS_KY + k];
        for (k = 0; k < 3; k++)
            if (gs[KS_KY + k].on && gs[KS_KY + k].note == note)
                v = &gs[KS_KY + k];
    } else if (as == TW_SECOND) {
        v = &gs[KS_TW + 2];
    } else {
        if (gs[KS_TW + tw_cur].on)
            ks_damp(&gs[KS_TW + tw_cur], 0.14f);
        tw_cur ^= 1;
        v = &gs[KS_TW + tw_cur];
        am[0].held = 0.0f;
        am[0].vph = 0.0f;
        if (scoop)
            am[0].bdt = 34.0f;
    }
    /* (gates are counted at half the rate) */
    ks_pluck(v, n, vel, gate >> 1, 0.84f + 0.12f * vel, 11.0f - 4.5f * hi, 0.085f + 0.05f * hi, 0.155f + 0.06f * hi, 0.55f, 0.16f);
    en_hits[fig ? HIT_RIFF : HIT_LEAD]++;
    en_notes_played++;
}
static void twang_off(int note)
{
    int k;
    for (k = 0; k < 3; k++)
        if (gs[KS_KY + k].on && gs[KS_KY + k].note == note)
            ks_damp(&gs[KS_KY + k], 0.25f);
}
static void render_twang(int i, uint32_t n)
{
    amp_t *a = &am[i];
    int k, k0 = i ? KS_RF : KS_TW, k1 = i ? KS_RF + 2 : KS_KY + 3, any = 0;
    uint32_t j0, j;
    float lv = (i ? 0.84f * mixg[MX_GTR] : 1.0f * mixg[MX_LEAD]) * fade, dep = pf(P_TREM) * (i ? 0.45f : 0.72f), w = pf(P_WIDTH), peak = 0.0f;
    float pn = i ? -0.34f * w : 0.10f * w, gl = 1.0f - pn, gr = 1.0f + pn, sp = i ? 0.55f : 0.80f;
    float hp = co.tw_hp, f = co.tw_f, lp = co.tw_lp, s1 = a->s1, s2 = a->s2, l = a->lp, h = a->hp;
    for (k = k0; k < k1; k++)
        any |= gs[k].on;
    if (!any) {
        if (a->idle > 40)
            return;
        a->idle++;
    } else {
        a->idle = 0;
    }
    for (j = 0; j < n; j++)
        tb0[j] = 0.0f;
    for (k = k0; k < k1; k++)
        ks_run(&gs[k], tb0, n, co.ek, i ? 0.16f : 0.34f);
    for (j0 = 0; j0 < n; j0 += SUB) {
        uint32_t m = n - j0 < SUB ? n - j0 : SUB;
        float vib, d0 = a->dl, d1, dd, t0, t1, dt;
        a->held += (float)m * (1.0f / HSR);
        a->vph = wrap1(a->vph + 4.7f * (float)m / HSR);
        vib = i ? 0.0f : 7.5f * fm_clampf((a->held - 0.35f) * 1.6f, 0.0f, 1.0f);
        if (a->bdt > 0.0f) {                     /* a scoop: the note starts flat and is let up; the delay creeps back */
            a->bend += (a->bdt - a->bend) * fm_minf((float)m / (0.030f * HSR), 1.0f);
            if (a->bend > a->bdt * 0.96f)
                a->bdt = 0.0f;
        } else {
            a->bend = fm_maxf(a->bend - (float)m * (34.0f / HSR), 0.0f);
        }
        d1 = 10.0f + vib * (1.0f - sn(a->vph + 0.25f)) + a->bend;
        dd = (d1 - d0) / (float)m;
        a->dl = d1;
        t0 = sn(tr_ph + (float)j0 * (6.1f / HSR));
        t1 = sn(tr_ph + (float)(j0 + m) * (6.1f / HSR));
        t0 = 1.0f - dep * (0.5f - 0.5f * t0 * (1.5f - 0.5f * t0 * t0));
        t1 = 1.0f - dep * (0.5f - 0.5f * t1 * (1.5f - 0.5f * t1 * t1));
        dt = (t1 - t0) / (float)m;
        for (j = j0; j < j0 + m; j++) {
            float x = tb0[j], y, fr;
            int ri;
            h += (x - h) * hp;
            x = softclip((x - h) * 1.25f);
            s1 += f * s2;                        /* the speaker's honk ... */
            y = x - s1 - 0.95f * s2;
            s2 += f * y;
            x = x * 0.50f + s2 * 0.85f;
            l += (x - l) * lp;                   /* ... and its top */
            a->b[a->w] = l;
            d0 += dd;
            ri = (int)d0;
            fr = d0 - (float)ri;
            y = a->b[(a->w - ri) & 255];
            y += (a->b[(a->w - ri - 1) & 255] - y) * fr;
            a->w = (a->w + 1) & 255;
            y *= t0 * lv;
            t0 += dt;
            x = fm_fabsf(y);
            peak = x > peak ? x : peak;
            hl[j] += y * gl;
            hr[j] += y * gr;
            hspring[j] += y * sp;
            hecho[j] += y * (i ? 0.08f : 0.34f);
            hhall[j] += y * (i ? 0.10f : 0.20f);
        }
    }
    a->s1 = fm_flush(s1), a->s2 = fm_flush(s2), a->lp = fm_flush(l), a->hp = fm_flush(h);
    if (!i && en_who == W_GTR) {
        en_lead_pitch = (float)gs[KS_TW + tw_cur].note;
        en_lead_amp += (fm_minf(peak * 4.0f, 1.0f) - en_lead_amp) * 0.3f;
    }
}

/* -------------------------------------------------------- the nylon guitar --- */
static struct {
    int16_t wait;
    uint8_t note;
    float vel, br;
    int32_t gate;
} pend[NNY];                                     /* strings about to be struck: the hand takes time to cross them */
static struct {
    float hp, l1, a1, a2, b1, b2, c1, c2;
} nb;

static float ny_t60(int note) { return fm_clampf(3.6f * fm_exp2f(-((float)note - 40.0f) * (1.0f / 18.0f)), 1.0f, 3.6f); }
static void nylon_pluck(int s, int note, float vel, int32_t gate, float br)
{
    ks_pluck(&gs[s], (float)note, vel, gate >> 1, br, ny_t60(note), 0.24f, 0.10f, 0.20f, 0.14f);
}
static void nylon_strum(const uint8_t *nt, float vel, int up, int top, int32_t gate, float spread)   /* top: only the upper strings */
{
    int k, n = 0;
    for (k = 0; k < NNY; k++) {
        int i = up ? NNY - 1 - k : k;
        if (!nt[i] || (top && i < 2))
            continue;
        pend[i].note = nt[i];
        pend[i].vel = vel * (up ? 0.86f + 0.02f * (float)i : 0.94f);
        pend[i].wait = (int16_t)(1.0f + (float)n * spread * HSR);
        pend[i].gate = gate;
        pend[i].br = 0.36f + 0.24f * vel;
        n++;
    }
    en_hits[HIT_NYLON]++;
    en_notes_played++;
}
static struct {                                  /* a long note of the tune, kept going with quick strokes, as a bandurria does */
    int32_t left, next;
    float vel, t;
    uint8_t note;
} trm;
static void nylon_tune(int lane, int note, float vel, int32_t gate)
{
    if (lane) {
        nylon_pluck(KS_NYT + 2, note, vel * 1.05f, gate, 0.46f + 0.18f * vel);
        en_notes_played++;
        return;
    }
    if (gs[KS_NYT + nyt_cur].on)
        ks_damp(&gs[KS_NYT + nyt_cur], 0.20f);
    nyt_cur ^= 1;
    nylon_pluck(KS_NYT + nyt_cur, note, vel * 1.15f, gate, 0.50f + 0.20f * vel);
    trm.left = 0;
    if (gate > (int32_t)(0.42f * EN_SR)) {
        trm.left = (gate >> 1) - (int32_t)(0.05f * HSR);
        trm.next = (int32_t)(0.11f * HSR);
        trm.vel = vel;
        trm.note = (uint8_t)note;
        trm.t = 0.0f;
    }
    en_hits[HIT_LEAD]++;
    en_notes_played++;
}
static void render_nylon(uint32_t n)
{
    int s, any = 0;
    uint32_t j0, j;
    float w = pf(P_WIDTH), lg = 0.58f * mixg[MX_GTR] * fade, ll = 1.80f * mixg[MX_LEAD] * fade, hp = co.ny_hp, lp = co.ny_lp, fa = co.ny_b1, fb = co.ny_b2;
    float gl = 1.0f + 0.30f * w, gr = 1.0f - 0.34f * w, peak = 0.0f;
    for (s = 0; s < NNY + NNYT; s++)
        any |= gs[s].on | (s < NNY && pend[s].wait > 0);
    if (trm.left > 0) {
        trm.left -= (int32_t)n;
        trm.next -= (int32_t)n;
        trm.t += (float)n * (1.0f / HSR);
        if (trm.next <= 0 && trm.left > 0) {     /* softer after the first stroke, then a swell */
            float v = trm.vel * (0.62f + 0.34f * fm_minf(trm.t * 0.8f, 1.0f));
            trm.next += (int32_t)(0.070f * HSR);
            nyt_cur ^= 1;
            nylon_pluck(KS_NYT + nyt_cur, trm.note, v * (nyt_cur ? 1.0f : 0.88f), (int32_t)(0.16f * EN_SR), 0.46f + 0.16f * v);
        }
    }
    if (!any && fm_fabsf(nb.a1) + fm_fabsf(nb.b1) < 1e-5f)
        return;
    for (j0 = 0; j0 < n; j0 += SUB) {
        uint32_t m = n - j0 < SUB ? n - j0 : SUB;
        float *t = tb0 + j0, *u = tb1 + j0;
        for (j = 0; j < m; j++)
            t[j] = u[j] = 0.0f;
        for (s = 0; s < NNY; s++) {
            if (pend[s].wait > 0) {
                pend[s].wait = (int16_t)(pend[s].wait - (int)m);
                if (pend[s].wait <= 0) {
                    pend[s].wait = 0;
                    nylon_pluck(s, pend[s].note, pend[s].vel, pend[s].gate, pend[s].br);
                }
            }
            ks_run(&gs[s], t, m, co.ek, 0.10f);
        }
        for (s = 0; s < NNYT; s++)
            ks_run(&gs[KS_NYT + s], u, m, co.ek, 0.20f);
    }
    for (j = 0; j < n; j++) {                    /* the box: two low bumps, one higher, the top rolled off */
        float u = tb1[j] * ll, x = tb0[j] * lg + u, y, h;
        nb.hp += (x - nb.hp) * hp;
        x -= nb.hp;
        nb.a1 += fa * nb.a2;
        h = x - nb.a1 - 0.30f * nb.a2;
        nb.a2 += fa * h;
        nb.b1 += fb * nb.b2;
        h = x - nb.b1 - 0.40f * nb.b2;
        nb.b2 += fb * h;
        y = x * 0.80f + nb.a2 * 0.34f + nb.b2 * 0.26f;
        nb.l1 += (y - nb.l1) * lp;
        y = nb.l1;
        h = fm_fabsf(u);
        peak = h > peak ? h : peak;
        hl[j] += y * gl;
        hr[j] += y * gr;
        hhall[j] += y * 0.16f;
        hecho[j] += u * 0.20f;
    }
    if (en_who == W_NYLON) {
        en_lead_pitch = (float)gs[KS_NYT + nyt_cur].note;
        en_lead_amp += (fm_minf(peak * 4.0f, 1.0f) - en_lead_amp) * 0.3f;
    }
}

/* -------------------------------------------------------------- bass --- */
static float ba_lp, ba_l2, ba_hp;
static void bass_on(int note, float vel, int32_t gate)
{                                                /* two strings in turn, the last one damped as the next is picked */
    if (bs[bs_cur].on)
        ks_damp(&bs[bs_cur], 0.07f);
    bs_cur ^= 1;
    ks_pluck(&bs[bs_cur], (float)note, vel, gate >> 1, 0.45f + 0.20f * vel, 2.6f, 0.16f, 0.24f, 0.18f, 0.10f);
    en_hits[HIT_BASS]++;
    en_notes_played++;
}
static void render_bass(uint32_t n)
{
    uint32_t j;
    float lv = mixg[MX_GTR] * fade * 0.90f, hp = co.ba_hp, a = co.ba_lp;
    if (!bs[0].on && !bs[1].on && fm_fabsf(ba_l2) < 1e-6f)
        return;
    for (j = 0; j < n; j++)
        tb0[j] = 0.0f;
    ks_run(&bs[0], tb0, n, co.ek * 0.7f, 0.09f);
    ks_run(&bs[1], tb0, n, co.ek * 0.7f, 0.09f);
    for (j = 0; j < n; j++) {
        float x = tb0[j];
        ba_hp += (x - ba_hp) * hp;
        x = softclip((x - ba_hp) * 1.1f);
        ba_lp += (x - ba_lp) * a;
        ba_l2 += (ba_lp - ba_l2) * a;
        x = (ba_l2 * 0.82f + ba_lp * 0.18f) * lv;
        hl[j] += x;
        hr[j] += x;
        hhall[j] += x * 0.04f;
    }
}

/* ------------------------------------------------------- the lone voices --- */
/* whoever stands in front: the whistler, the trumpet, the harmonica, the voice. They share a shape (a pitch that is
 * scooped into and slides between tied notes, a breath that swells on long ones, a vibrato that comes late) and each
 * makes its own sound of it. Three of each: the tune, a second line, the keys */
enum { VT_WH, VT_TP, VT_HC, VT_VO, VT_N };
#define NLN 3
typedef struct {
    uint32_t ph, ph2;
    float cur, tgt, gk, env, et, vel, att, rel, held, vph, drift, br, len;
    float z[6];
    int32_t gate;
    uint8_t on, orn, oi;
    float ot;
} ln_t;
static ln_t ln[VT_N][NLN];

static void lone_on(int t, int i, int note, float vel, int32_t gate, int orn)
{
    static const float SC[VT_N] = {1.3f, 0.45f, 0.9f, 0.7f}, GL[VT_N] = {0.034f, 0.010f, 0.022f, 0.050f}, GS[VT_N] = {0.040f, 0.016f, 0.050f, 0.050f};
    static const float AT[VT_N] = {0.030f, 0.022f, 0.035f, 0.060f}, RL[VT_N] = {0.050f, 0.050f, 0.060f, 0.110f};
    ln_t *v = &ln[t][i];
    int leg = v->on && v->gate > -(int32_t)(0.03f * HSR) && v->env > 0.05f;
    float d;
    v->tgt = (float)note;
    if (!leg) {
        v->cur = (float)note - SC[t] * (gate > (int32_t)(0.3f * EN_SR) ? 1.0f : 0.45f);
        v->gk = 1.0f - fm_expf(-(float)SUB / (GS[t] * HSR));
        v->br = v->env * 0.5f;
    } else {
        d = v->tgt - v->cur;
        v->gk = 1.0f - fm_expf(-(float)SUB / (GL[t] * (fm_fabsf(d) > 4.0f ? 1.35f : 1.0f) * HSR));
        if (t == VT_TP)
            v->env *= 0.72f;                     /* (tongued softly) */
    }
    v->held = 0.0f;
    v->vel = vel;
    v->len = (float)gate * (1.0f / EN_SR);
    v->att = 1.0f - fm_expf(-(float)SUB / (AT[t] * (leg ? 0.8f : 1.0f + 0.6f * (1.0f - vel)) * HSR));
    v->rel = 1.0f - fm_expf(-(float)SUB / (RL[t] * HSR));
    v->gate = gate >> 1;
    v->orn = (uint8_t)orn;
    v->oi = 0;
    v->ot = 0.0f;
    v->on = 1;
    en_notes_played++;
    if (!i)
        en_hits[HIT_LEAD]++;
}
static float orn_semis = 2.0f;                   /* the scale's next note up, for a turn (set as the note is) */

/* the shared part, each sub-block: the pitch (a MIDI note), the level's two ends */
static float lone_step(ln_t *v, uint32_t m, float vr, float vd, float vdel, float *a0, float *a1)
{
    float p, et, sw, dt = (float)m * (1.0f / HSR);
    v->cur += (v->tgt - v->cur) * v->gk;
    v->held += dt;
    v->vph = wrap1(v->vph + vr * (1.0f + 0.05f * v->drift) * dt);
    v->drift += (noise() - v->drift) * 0.004f;
    p = v->cur + v->drift * 1.8f;
    p += vd * fm_clampf((v->held - vdel) * 1.8f, 0.0f, 1.0f) * sn(v->vph);
    if (v->orn) {                                /* a turn: the note, its neighbour above, the note */
        float w = v->len * 0.25f;
        w = w > 0.085f ? 0.085f : w;
        if (v->held > w && v->held < 2.0f * w)
            p += v->orn == 1 ? orn_semis : 0.0f;
    }
    sw = v->len > 0.7f ? 0.72f + 0.32f * fm_sinf(FM_PI * fm_minf(v->held / v->len, 1.0f) * 0.80f) : 0.95f;   /* long notes swell */
    et = v->gate > 0 ? v->vel * sw : 0.0f;
    v->gate -= (int32_t)m;
    *a0 = v->env;
    *a1 = v->env + (et - v->env) * (et > v->env ? v->att : v->rel);
    v->env = *a1;
    v->br += (v->env - v->br) * fm_minf(dt * 16.0f, 1.0f);
    if (v->gate < 0 && v->env < 3e-4f)
        v->on = 0;
    return p;
}

static void render_whistle(uint32_t n)
{
    int i;
    uint32_t j0, j;
    float lv = 0.30f * mixg[MX_LEAD] * fade, w = pf(P_WIDTH);
    for (i = 0; i < NLN; i++) {
        ln_t *v = &ln[VT_WH][i];
        float gl = 1.0f + (i == 1 ? -0.4f : 0.12f) * w, gr = 1.0f - (i == 1 ? -0.4f : 0.12f) * w;
        if (!v->on)
            continue;
        for (j0 = 0; j0 < n; j0 += SUB) {
            uint32_t m = n - j0 < SUB ? n - j0 : SUB, inc, ph = v->ph;
            float a0, a1, da, p = lone_step(v, m, 5.4f, 0.32f, 0.32f, &a0, &a1), hz = mtof(p), f = 2.0f * fm_sinf(FM_PI * fm_minf(hz, 4200.0f) / HSR);
            float s1 = v->z[0], s2 = v->z[1], air = v->z[2], jt = v->z[3], onset = 0.35f * fm_expf(-v->held * 22.0f);
            float bn = (0.34f + onset) * 0.9f, an = 0.010f + 0.05f * onset, aa = co.wh_air;
            da = (a1 - a0) / (float)m;
            inc = step32(hz);
            a0 *= 1.0f + 0.05f * sn(v->vph + 0.2f);
            for (j = j0; j < j0 + m; j++) {      /* a sine whose breath rings in the same mouth, and a little air */
                float nz = noise(), y, h;
                ph += inc;
                s1 += f * s2;
                h = nz - s1 - 0.070f * s2;
                s2 += f * h;
                air += (nz - air) * aa;
                jt += (nz - jt) * 0.006f;        /* (the breath is never quite steady) */
                y = sn32(ph) * (0.92f + 2.4f * jt) + 0.030f * sn32(ph << 1) + 0.006f * sn32(ph * 3u);
                y = (y + s2 * bn * 0.10f + (nz - air) * an) * a0 * lv;
                a0 += da;
                hl[j] += y * gl;
                hr[j] += y * gr;
                hecho[j] += y * 0.42f;
                hhall[j] += y * 0.50f;
                hspring[j] += y * 0.10f;
            }
            v->ph = ph, v->z[0] = s1, v->z[1] = s2, v->z[2] = air, v->z[3] = jt;
            if (!i && en_who == W_WHISTLE)
                en_lead_pitch = p, en_lead_amp = a1;
        }
    }
}

static void render_trumpet(uint32_t n)
{
    int i;
    uint32_t j0, j;
    float lv = 0.52f * mixg[MX_LEAD] * fade, w = pf(P_WIDTH), f1 = co.tp_f1, f2 = co.tp_f2, lpk = co.tp_lp;
    for (i = 0; i < NLN; i++) {
        ln_t *v = &ln[VT_TP][i];
        float gl = 1.0f - (i == 1 ? -0.34f : 0.16f) * w, gr = 1.0f + (i == 1 ? -0.34f : 0.16f) * w;
        if (!v->on)
            continue;
        for (j0 = 0; j0 < n; j0 += SUB) {
            uint32_t m = n - j0 < SUB ? n - j0 : SUB, inc, ph = v->ph;
            float a0, a1, da, p, hz, b, mx, nzl, dmx;
            const float *t0, *t1;
            int k, bd = wband(v->tgt);
            p = lone_step(v, m, 5.1f, 0.20f, 0.48f, &a0, &a1);
            hz = mtof(p);
            inc = step32(hz);
            /* how bright: the breath a little behind the level, up with long notes' swell and the vibrato */
            b = fm_clampf(v->br * v->br * 3.5f + 0.20f * v->vel + 0.10f * fm_clampf((v->held - 0.48f) * 1.8f, 0.0f, 1.0f) * sn(v->vph), 0.0f, 2.98f);
            k = (int)b;
            mx = b - (float)k;
            dmx = 1.0f - mx;
            t0 = WT[WV_TP0 + k][bd];
            t1 = WT[WV_TP0 + k + 1][bd];
            nzl = 0.030f * a1 + 0.16f * fm_expf(-v->held * 60.0f) * v->vel * (v->gate > 0 ? 1.0f : 0.0f);
                        da = (a1 - a0) / (float)m;
            for (j = j0; j < j0 + m; j++) {
                float x, y, h;
                ph += inc;
                x = (wti(t0, ph) * dmx + wti(t1, ph) * mx) * a0;
                a0 += da;
                v->z[4] += (noise() - v->z[4]) * 0.35f;
                x += v->z[4] * nzl;
                v->z[0] += f1 * v->z[1];         /* the bell's two bumps */
                h = x - v->z[0] - 0.70f * v->z[1];
                v->z[1] += f1 * h;
                v->z[2] += f2 * v->z[3];
                h = x - v->z[2] - 0.60f * v->z[3];
                v->z[3] += f2 * h;
                y = x * 0.62f + v->z[1] * 0.55f + v->z[3] * 0.20f;
                v->z[5] += (y - v->z[5]) * lpk;
                y = v->z[5] * lv;
                hl[j] += y * gl;
                hr[j] += y * gr;
                hecho[j] += y * 0.20f;
                hhall[j] += y * 0.46f;
            }
            v->ph = ph;
            if (!i && en_who == W_TRUMPET)
                en_lead_pitch = p, en_lead_amp = v->env;
        }
    }
}

static void render_harp(uint32_t n)
{
    int i;
    uint32_t j0, j;
    float lv = 0.50f * mixg[MX_LEAD] * fade;
    for (i = 0; i < NLN; i++) {
        ln_t *v = &ln[VT_HC][i];
        if (!v->on)
            continue;
        for (j0 = 0; j0 < n; j0 += SUB) {
            uint32_t m = n - j0 < SUB ? n - j0 : SUB, inc, inc2, ph = v->ph, ph2 = v->ph2;
            float a0, a1, da, p, hz, vb, fc, f, nzl;
            const float *t = WT[WV_REED][wband(v->tgt)];
            p = lone_step(v, m, 4.8f, 0.10f, 0.35f, &a0, &a1);
            hz = mtof(p);
            inc = step32(hz * 0.9992f);          /* two reeds, a hair apart */
            inc2 = step32(hz * 1.0030f);
            vb = fm_clampf((v->held - 0.30f) * 1.5f, 0.0f, 1.0f) * sn(v->vph + 0.25f);   /* the hands opening and closing */
            fc = (1150.0f + 1500.0f * v->br) * (1.0f + 0.34f * vb) * (0.75f + 0.25f * tonek);
            f = 2.0f * fm_sinf(FM_PI * fm_clampf(fc, 300.0f, 3600.0f) / HSR);
            nzl = 0.05f * a1 + 0.05f * v->vel * fm_expf(-v->held * 30.0f) * (v->gate > 0 ? 1.0f : 0.0f);
            a0 *= 1.0f + 0.16f * vb, a1 *= 1.0f + 0.16f * vb;
            da = (a1 - a0) / (float)m;
            for (j = j0; j < j0 + m; j++) {
                float x, y, h;
                ph += inc;
                ph2 += inc2;
                x = (wti(t, ph) * 0.80f + wti(t, ph2) * 0.55f) * a0 + noise() * nzl;
                a0 += da;
                v->z[0] += f * v->z[1];
                h = x - v->z[0] - 0.62f * v->z[1];
                v->z[1] += f * h;
                y = v->z[0] * 0.85f + v->z[1] * 0.55f;
                v->z[2] += (y - v->z[2]) * 0.06f;
                y = (y - v->z[2] * 0.6f) * lv;
                hl[j] += y * 1.04f;
                hr[j] += y * 0.96f;
                hecho[j] += y * 0.34f;
                hhall[j] += y * 0.34f;
                hspring[j] += y * 0.14f;
            }
            v->ph = ph, v->ph2 = ph2;
            if (!i && en_who == W_HARP)
                en_lead_pitch = p, en_lead_amp = v->env;
        }
    }
}

/* a woman's voice on "ah": the throat's wave, doubled a little, through the mouth's resonances; the lowest follows the
 * note up, as singers let it */
static void render_voice(uint32_t n)
{
    int i, k;
    uint32_t j0, j;
    float lv = 0.40f * mixg[MX_LEAD] * fade;
    static const float G[3] = {1.0f, 0.58f, 0.50f}, Q[3] = {0.30f, 0.20f, 0.13f};
    for (i = 0; i < NLN; i++) {
        ln_t *v = &ln[VT_VO][i];
        if (!v->on)
            continue;
        for (j0 = 0; j0 < n; j0 += SUB) {
            uint32_t m = n - j0 < SUB ? n - j0 : SUB, inc, ph = v->ph;
            float a0, a1, da, p, hz, ff[3], air, op;
            const float *t = WT[WV_GLOT][wband(v->tgt)];
            p = lone_step(v, m, 5.6f, 0.34f, 0.28f, &a0, &a1);
            hz = mtof(p);
            inc = step32(hz);
            op = fm_clampf(v->br * 1.3f, 0.0f, 1.0f);   /* the mouth opens with the breath: oh to ah */
            ff[0] = fm_maxf(480.0f + 300.0f * op, hz * 1.04f);
            ff[1] = fm_maxf(920.0f + 280.0f * op, hz * 1.9f);
            ff[2] = 2850.0f;
            for (k = 0; k < 3; k++)
                ff[k] = 2.0f * fm_sinf(FM_PI * fm_minf(ff[k], 4200.0f) / HSR);
            air = 0.05f * a1 + 0.10f * v->vel * fm_expf(-v->held * 12.0f) * (v->gate > 0 ? 1.0f : 0.0f);
                        da = (a1 - a0) / (float)m;
            for (j = j0; j < j0 + m; j++) {
                float x, y = 0.0f, h;
                ph += inc;
                x = wti(t, ph) * a0;
                a0 += da;
                x += noise() * air * 0.5f;
                for (k = 0; k < 3; k++) {
                    v->z[2 * k] += ff[k] * v->z[2 * k + 1];
                    h = x - v->z[2 * k] - Q[k] * v->z[2 * k + 1];
                    v->z[2 * k + 1] += ff[k] * h;
                    y += v->z[2 * k + 1] * G[k] * Q[k];
                }
                y = (y * 1.9f + x * 0.10f) * lv;
                hl[j] += y;
                hr[j] += y;
                hecho[j] += y * 0.22f;
                hhall[j] += y * 0.80f;
            }
            v->ph = ph;
            if (!i && en_who == W_VOICE)
                en_lead_pitch = p, en_lead_amp = v->env;
        }
    }
}

/* ----------------------------------------------- the strings and the choir --- */
/* sections: every note is two players, or three for a line, each with a place, a pitch that wanders a little, a vibrato of its own, and a
 * moment of its own to change notes. Four notes hold the harmony; two more (one in the choir) carry a line */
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
#define NCV 6
static sv_t st[NST], cv_[NCV];
static float st_z[2][3], ch_z[2][6], ch_open, sec_tr;

static void sec_on(sv_t *v, int choir, int note, float vel, int32_t gate, float att, int trem)
{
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
            o->cur = (float)note - (choir ? 0.35f : 0.12f) * (0.6f + 0.8f * frand());
            o->wait = (int16_t)((float)k * (choir ? 0.012f : 0.008f) * HSR * frand());
            o->vr = (choir ? 5.0f : 5.3f) + 0.9f * frand();
            o->vph = frand();
            o->gk = 0.05f;
        } else {
            o->wait = (int16_t)(1.0f + 0.045f * HSR * frand());
            o->gk = choir ? 0.040f : 0.060f;
        }
    }
    if (!leg)
        v->held = 0.0f;
    v->note = (uint8_t)note;
    v->vel = vel;
    v->att = 1.0f - fm_expf(-(float)SUB / (att * HSR));
    v->rel = 1.0f - fm_expf(-(float)SUB / ((choir ? 0.20f : 0.16f) * HSR));
    v->gate = gate >> 1;
    v->trem = (uint8_t)trem;
    v->t = WT[choir ? WV_GLOT : WV_BOW][wband((float)note)];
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
static float sec_run(sv_t *v, int choir, int np, float *const *bus, uint32_t m, float gain)   /* a note's sub-block; its level */
{
    static const float DET[NPL] = {0.0f, -0.11f, 0.13f};
    float et = v->gate > 0 ? v->vel : 0.0f, e0, vd, dt = (float)m * (1.0f / HSR), rm = 1.0f / (float)m;
    const float *t = v->t;
    int k;
    v->held += dt;
    v->gate -= (int32_t)m;
    v->env += (et - v->env) * (et > v->env ? v->att : v->rel);
    e0 = v->env * gain;
    vd = (choir ? 0.17f : 0.13f) * fm_clampf(v->held * 1.6f, 0.0f, 1.0f);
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
        inc = step32(mtof(o->cur + vd * sn(o->vph) + o->dr * (choir ? 1.1f : 0.8f) + DET[k] * (choir ? 1.0f : 0.85f)));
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
    int i, k, s;
    uint32_t j0, j;
    float w = pf(P_WIDTH), lb = mixg[MX_BAND] * fade, ll = mixg[MX_LEAD] * fade;
    float *const bus[3] = {tb2, tb0, tb1}, *l = tb0, *r = tb1;
    int son = sec_any(st, NST), con = sec_any(cv_, NCV);
    static const float G[3] = {1.0f, 0.60f, 0.30f}, Q[3] = {0.26f, 0.20f, 0.14f};
    if (!son)
        en_strings = 0.0f;
    if (!con)
        en_choir = 0.0f;
    for (j0 = 0; j0 < n && (son || con); j0 += SUB) {
        uint32_t m = n - j0 < SUB ? n - j0 : SUB;
        float e = 0.0f, eg;
        sec_tr += 6.2f * (float)m / HSR;
        sec_tr -= fm_floorf(sec_tr * 0.01f) * 100.0f;
        if (son) {
            float lp = co.st_lp, hp = co.st_hp;
            for (j = 0; j < m; j++)
                l[j] = r[j] = tb2[j] = 0.0f;
            for (i = 0; i < NST; i++)
                if (st[i].on)
                    e += sec_run(&st[i], 0, i < 4 ? 2 : 3, bus, m, i >= 4 && en_who == W_STRINGS ? ll * 1.9f : lb);
            spread(bus, m, w);
            en_strings = fm_minf(e * 0.5f, 1.0f);
            lp *= 0.55f + 0.45f * fm_minf(e * 0.7f, 1.0f);   /* (harder bows are brighter) */
            for (s = 0; s < 2; s++) {
                float *x = s ? r : l, z0 = st_z[s][0], z1 = st_z[s][1], z2 = st_z[s][2], *o = (s ? hr : hl) + j0, *h = hhall + j0;
                for (j = 0; j < m; j++) {
                    float y;
                    z0 += (x[j] - z0) * lp;
                    z1 += (z0 - z1) * lp;
                    z2 += (z1 - z2) * hp;
                    y = (z1 - z2) * 0.18f;
                    o[j] += y;
                    h[j] += y * 0.34f;
                }
                st_z[s][0] = z0, st_z[s][1] = z1, st_z[s][2] = z2;
            }
        }
        if (con) {
            float ff[3], op;
            e = eg = 0.0f;
            for (j = 0; j < m; j++)
                l[j] = r[j] = tb2[j] = 0.0f;
            for (i = 0; i < NCV; i++)
                if (cv_[i].on) {
                    float g = i >= 4 && en_who == W_CHOIR ? ll * 1.8f : lb, x = sec_run(&cv_[i], 1, i < 4 ? 2 : 3, bus, m, g);
                    e += x;
                    eg += x * g;
                }
            spread(bus, m, w);
            en_choir = fm_minf(e * 0.5f, 1.0f);
            ch_open += (fm_clampf(e * 0.50f, 0.0f, 1.0f) - ch_open) * 0.02f;
            op = ch_open;                        /* soft: "oo"; loud: "ah" */
            ff[0] = 400.0f + 330.0f * op;
            ff[1] = 820.0f + 330.0f * op;
            ff[2] = 2750.0f;
            for (k = 0; k < 3; k++)
                ff[k] = 2.0f * fm_sinf(FM_PI * ff[k] * (0.94f + 0.06f * tonek) / HSR);
            for (s = 0; s < 2; s++) {
                float *x = s ? r : l, *z = ch_z[s], *o = (s ? hr : hl) + j0, *h_ = hhall + j0, br = 0.006f * eg;
                float a0 = z[0], a1 = z[1], b0 = z[2], b1 = z[3], c0 = z[4], c1 = z[5];
                for (j = 0; j < m; j++) {
                    float u = x[j] + noise() * br, y;
                    a0 += ff[0] * a1;
                    a1 += ff[0] * (u - a0 - Q[0] * a1);
                    b0 += ff[1] * b1;
                    b1 += ff[1] * (u - b0 - Q[1] * b1);
                    c0 += ff[2] * c1;
                    c1 += ff[2] * (u - c0 - Q[2] * c1);
                    y = (a1 * (G[0] * Q[0]) + b1 * (G[1] * Q[1]) + c1 * (G[2] * Q[2])) * 0.42f + u * 0.021f;
                    o[j] += y;
                    h_[j] += y * 0.46f;
                }
                z[0] = a0, z[1] = a1, z[2] = b0, z[3] = b1, z[4] = c0, z[5] = c1;
            }
        }
    }
    if (en_who == W_STRINGS)
        en_lead_pitch = (float)st[4].note, en_lead_amp = st[4].env;
    if (en_who == W_CHOIR)
        en_lead_pitch = (float)cv_[4].note, en_lead_amp = cv_[4].env;
}

/* ---------------------------------------------- bells, timpani, wood blocks --- */
/* struck things: a few modes each, ringing by themselves; struck again while they ring, they take the blow on top */
#define MM 5
typedef struct {
    float c[MM], r2[MM], y1[MM], y2[MM], g[MM];
    float imp, gl, gr, hs, peak;
    uint8_t on, n, bus, note;
} md_t;
enum { MD_BELL = 0, MD_TIMP = 3, MD_WOOD = 5, MD_N = 7 };
static md_t md[MD_N];
static int bell_i;
static void mode_set(md_t *v, int k, float hz, float t60, float a)
{
    float w = FM_TWO_PI * hz / HSR, r = fm_expf(-6.9078f / (t60 * HSR));
    if (hz > 9500.0f)
        a = 0.0f, w = 1.0f;
    v->c[k] = 2.0f * r * fm_cosf(w);
    v->r2[k] = r * r;
    v->g[k] = a * fm_sinf(w);
}
static void bell_on(int note, float vel)         /* a tubular bell: what is heard as its note is an octave under its
                                                  * strongest mode, and isn't there */
{
    static const float R[MM] = {2.0f, 2.99f, 4.17f, 5.56f, 1.21f}, A[MM] = {0.34f, 0.30f, 0.20f, 0.11f, 0.16f};
    static const float T[MM] = {6.5f, 5.0f, 3.2f, 1.8f, 7.0f};
    md_t *v = &md[MD_BELL + bell_i];
    float f = mtof((float)note);
    int k;
    bell_i = (bell_i + 1) % 3;
    for (k = 0; k < MM; k++) {
        mode_set(v, k, f * R[k], T[k], A[k] * vel * (k == 3 ? 0.4f + 0.6f * vel : 1.0f));
        v->y1[k] *= 0.3f;
        v->y2[k] *= 0.3f;
    }
    v->n = MM, v->imp = 1.0f, v->on = 1, v->bus = MX_BAND, v->gl = 0.50f, v->gr = 0.74f, v->hs = 0.42f, v->note = (uint8_t)note;
    en_hits[HIT_BELL]++;
    en_notes_played++;
}
static void timp_on(int note, float vel)
{
    static const float R[5] = {1.0f, 1.504f, 1.99f, 2.44f, 2.89f}, A[5] = {0.66f, 0.42f, 0.24f, 0.13f, 0.08f}, T[5] = {1.9f, 1.5f, 1.0f, 0.7f, 0.5f};
    int i = md[MD_TIMP].on && md[MD_TIMP].note != note ? 1 : 0, k;
    md_t *v = &md[MD_TIMP + i];
    float f = mtof((float)note);
    if (v->on && v->note != note)
        for (k = 0; k < 5; k++)
            v->y1[k] *= 0.2f, v->y2[k] *= 0.2f;
    for (k = 0; k < 5; k++)
        mode_set(v, k, f * R[k], T[k], A[k] * vel * (k ? 0.45f + 0.55f * vel : 1.0f) * 1.5f);
    v->n = 5, v->imp = 1.0f, v->on = 1, v->bus = MX_DRUM, v->gl = 0.72f, v->gr = 0.62f, v->hs = 0.15f, v->note = (uint8_t)note;
    en_hits[HIT_LOW]++;
}
static void wood_on(int hi, float vel)           /* two hollow blocks */
{
    md_t *v = &md[MD_WOOD + hi];
    float f = hi ? 830.0f : 610.0f;
    mode_set(v, 0, f, 0.090f, 0.50f * vel);
    mode_set(v, 1, f * 1.62f, 0.050f, 0.24f * vel * (0.4f + 0.6f * vel));
    mode_set(v, 2, f * 3.3f, 0.018f, 0.22f * vel * vel);
    v->n = 3, v->imp = 1.0f, v->on = 1, v->bus = MX_DRUM, v->gl = hi ? 0.42f : 0.64f, v->gr = hi ? 0.64f : 0.44f, v->hs = 0.11f;
    en_hits[HIT_WOOD]++;
}
static void render_modes(uint32_t n)
{
    int i, k;
    uint32_t j;
    for (i = 0; i < MD_N; i++) {
        md_t *v = &md[i];
        float lv, pk = 0.0f, gl, gr, hs;
        if (!v->on)
            continue;
        for (j = 0; j < n; j++)
            tb0[j] = 0.0f;
        for (k = 0; k < v->n; k++) {
            float c = v->c[k], r2 = v->r2[k], y1 = v->y1[k], y2 = v->y2[k], y = y1;
            tb0[0] += y = c * y1 - r2 * y2 + v->g[k] * v->imp;
            y2 = y1, y1 = y;
            for (j = 1; j < n; j++) {
                y = c * y1 - r2 * y2;
                y2 = y1;
                y1 = y;
                tb0[j] += y;
            }
            pk += fm_fabsf(y1) + fm_fabsf(y2);
            v->y1[k] = y1, v->y2[k] = y2;
        }
        v->imp = 0.0f;
        lv = mixg[v->bus] * fade;
        gl = lv * v->gl, gr = lv * v->gr, hs = lv * v->hs;
        for (j = 0; j < n; j++) {
            float y = tb0[j];
            hl[j] += y * gl;
            hr[j] += y * gr;
            hhall[j] += y * hs;
        }
        if (pk < 1.5e-3f) {
            v->on = 0;
            for (k = 0; k < MM; k++)
                v->y1[k] = v->y2[k] = 0.0f;
        }
    }
}

/* the jaw harp: a steel tongue's buzz on one low note, the mouth sweeping over it */
static struct {
    uint32_t ph;
    float hz, amp, f0, f1, t, s1, s2, e;
    uint8_t on;
} jw;
static void jaw_on(int note, float vel, int shape)
{
    static const float A[3] = {650.0f, 1900.0f, 900.0f}, B[3] = {1900.0f, 620.0f, 1300.0f};
    jw.hz = mtof((float)note);
    jw.amp = vel;
    jw.f0 = A[shape % 3];
    jw.f1 = B[shape % 3];
    jw.t = 0.0f;
    jw.on = 1;
    en_hits[HIT_JAW]++;
}
static void render_jaw(uint32_t n)
{
    uint32_t j0, j;
    float lv = 0.22f * mixg[MX_DRUM] * fade;
    if (!jw.on)
        return;
    for (j0 = 0; j0 < n; j0 += SUB) {
        uint32_t m = n - j0 < SUB ? n - j0 : SUB, inc = step32(jw.hz);
        float x = fm_minf(jw.t * (1.0f / 0.20f), 1.0f), fc = jw.f0 + (jw.f1 - jw.f0) * x * (2.0f - x), f = 2.0f * fm_sinf(FM_PI * fc / HSR), a = jw.amp;
        const float *t = WT[WV_JAW][0];
        jw.t += (float)m * (1.0f / HSR);
        jw.amp *= 1.0f - (float)m * (1.0f / (0.16f * HSR));
        for (j = j0; j < j0 + m; j++) {
            float y, h;
            jw.ph += inc;
            jw.e += (a - jw.e) * 0.02f;
            y = wti(t, jw.ph) * jw.e;
            jw.s1 += f * jw.s2;
            h = y - jw.s1 - 0.14f * jw.s2;
            jw.s2 += f * h;
            y = (jw.s2 * 0.34f + y * 0.16f) * lv;
            hl[j] += y * 1.14f;
            hr[j] += y * 0.84f;
            hspring[j] += y * 0.20f;
            hhall[j] += y * 0.10f;
        }
        if (jw.amp < 1e-3f) {
            jw.on = 0;
            jw.e = 0.0f;
        }
    }
}

/* ------------------------------------------------------------- drums --- */
/* at the full rate: a concert bass drum, a small snare played with light sticks (or brushes), cymbals struck and
 * rolled up, and a hand of small things: tambourine, shaker, castanets */
static struct {
    uint32_t ph;
    float f, amp, clk, clp;
} kk;
static struct {
    uint32_t p1, p2;
    float amp, nz, snap, lo, bd, hp, br;
} sr_;
static struct {
    float amp, dec, env, h1, h2;
    uint8_t kind;
    float y1, y2;
} tm;
static struct {
    float crash, ce, sw, swk, h1, h2, lp;
    int32_t swn;
} cy;
static float dr_lp;

static void low_on(float v)
{
    kk.ph = 0;
    kk.f = 86.0f;
    kk.amp = v;
    kk.clk = v * 0.5f;
    en_hits[HIT_LOW]++;
}
static void snare_on(float v, float brush)
{
    sr_.amp = v * (1.0f - 0.6f * brush);
    sr_.nz = v;
    sr_.snap = v * (1.0f - 0.7f * brush);
    sr_.br = brush;
    sr_.p1 = sr_.p2 = 0;
    en_hits[HIT_SNARE]++;
}
static void small_on(int kind, float v)          /* 't' tambourine, 's' shaker, 'c' castanets */
{
    tm.kind = (uint8_t)kind;
    tm.amp = v;
    tm.env = 0.0f;
    tm.dec = tau(kind == 't' ? 0.060f : kind == 's' ? 0.028f : 0.012f);
}
static void cym_on(float v)
{
    cy.crash = v;
    cy.ce = 0.0f;
    en_hits[HIT_CYM]++;
}
static void swell_on(float v, int32_t len)       /* a cymbal rolled up over len samples */
{
    cy.sw = v * 0.02f;
    cy.swk = fm_expf(3.9f / (float)(len > 1000 ? len : 1000));
    cy.swn = len;
}
static void render_drums(uint32_t n)
{
    uint32_t j;
    float lv = mixg[MX_DRUM] * fade * 0.82f, w = pf(P_WIDTH);
    int kkon = kk.amp > 6e-4f, sron = sr_.nz > 6e-4f || sr_.amp > 6e-4f, tmon = tm.amp > 6e-4f;
    int cyon = cy.crash > 1e-4f || cy.sw > 1e-4f || fm_fabsf(cy.lp) > 1e-4f;
    if (!kkon && !sron && !tmon && !cyon && fm_fabsf(dr_lp) < 1e-6f)
        return;
    for (j = 0; j < n; j++)
        tbd[j] = 0.0f, tbn[j] = noise();         /* tbd: what the drums' own top rolls off; tbn: one noise for all */
    if (kkon) {
        uint32_t ph = kk.ph;
        float f = kk.f, amp = kk.amp, clk = kk.clk, clp = kk.clp, kp = co.kp, kd = co.kd, ck = co.kck;
        for (j = 0; j < n; j++) {
            float x;
            f = 52.0f + (f - 52.0f) * kp;
            x = sn32(ph) * amp;
            ph += (uint32_t)(int32_t)(f * (4294967296.0f / EN_SR));
            clp += (tbn[j] * clk - clp) * ck;
            tbd[j] += softclip(x * 1.2f) * 0.62f + clp * 0.55f;
            rsend[j] += (clp + x * 0.10f) * 0.5f * lv;
            amp *= kd;
            clk *= 0.994f;
        }
        kk.ph = ph, kk.f = f, kk.amp = amp, kk.clk = clk, kk.clp = clp;
    }
    if (sron) {
        float lo = sr_.lo, bd = sr_.bd, nzl = sr_.nz, sp = sr_.snap, amp = sr_.amp, hp = sr_.hp;
        uint32_t p1 = sr_.p1, p2 = sr_.p2;
        float snd = co.snd, sd = co.sd, sf = co.sf, sh = co.sh, nl = 0.72f + 0.25f * sr_.br;
        for (j = 0; j < n; j++) {
            float y;
            lo += sf * bd;
            y = tbn[j] - lo - 1.1f * bd;
            bd += sf * y;
            y = (bd * 0.80f + y * 0.22f) * (nzl + 0.9f * sp) * nl;
            hp += (y - hp) * sh;
            y = (y - hp) * 0.70f + (sn32(p1) + 0.6f * sn32(p2)) * amp * 0.24f;
            p1 += co.i1;
            p2 += co.i2;
            amp *= sd;
            nzl *= snd;
            sp *= 0.9955f;
            tbd[j] += y;
            rsend[j] += y * 0.34f * lv;
        }
        sr_.lo = lo, sr_.bd = bd, sr_.nz = nzl, sr_.snap = sp, sr_.amp = amp, sr_.hp = hp, sr_.p1 = p1, sr_.p2 = p2;
    }
    if (tmon) {
        float h1 = tm.h1, h2 = tm.h2, amp = tm.amp, env = tm.env, dec = tm.dec, y1 = tm.y1, y2 = tm.y2, k1 = co.ta1, k2 = co.ta2;
        float gl = (1.0f - 0.34f * w) * lv, gr = (1.0f + 0.30f * w) * lv, at = tm.kind == 's' ? 0.004f : 0.06f;
        if (tm.kind == 'c') {                    /* castanets: two shells' click */
            float f = co.caf;
            for (j = 0; j < n; j++) {
                float y;
                env += (1.0f - env) * 0.1f;
                y1 += f * y2;
                y = tbn[j] * amp - y1 - 0.22f * y2;
                y2 += f * y;
                amp *= dec;
                y = y2 * 0.42f;
                bufl[j] += y * gl;
                bufr[j] += y * gr;
                rsend[j] += y * 0.2f * lv;
            }
            tm.y1 = y1, tm.y2 = y2;
        } else {
            float g = tm.kind == 't' ? 0.34f : 0.30f;
            for (j = 0; j < n; j++) {
                float x = tbn[j], y;
                h1 += (x - h1) * k1;
                x -= h1;
                h2 += (x - h2) * k2;
                env += (1.0f - env) * at;
                y = h2 * amp * env * g;
                amp *= dec;
                bufl[j] += y * gl;
                bufr[j] += y * gr;
                rsend[j] += y * 0.18f * lv;
            }
        }
        tm.h1 = h1, tm.h2 = h2, tm.amp = amp, tm.env = env;
    }
    if (cyon) {
        float h1 = cy.h1, h2 = cy.h2, lp = cy.lp, ce = cy.ce, cr = cy.crash, sw = cy.sw, k1 = co.cyh, k2 = co.cyl, br;
        float cd = 0.99997f, sd = cy.swn > 0 ? cy.swk : 0.99994f, gl = (1.0f + 0.25f * w) * lv, gr = (1.0f - 0.20f * w) * lv;
        for (j = 0; j < n; j++) {
            float x = tbn[j], e;
            ce += (1.0f - ce) * 0.006f;
            e = cr * ce + sw;
            h1 += (x - h1) * k1;
            x -= h1;
            h2 += (x - h2) * k1;
            x -= h2;
            br = k2 * (0.25f + 0.75f * (e > 1.0f ? 1.0f : e));
            lp += (x - lp) * br;
            x = lp * e * 0.60f;
            cr *= cd;
            sw *= sd;
            bufl[j] += x * gl;
            bufr[j] += x * gr;
            rsend[j] += x * 0.26f * lv;
        }
        if (cy.swn > 0)
            cy.swn -= (int32_t)n;
        cy.h1 = h1, cy.h2 = h2, cy.lp = fm_flush(lp), cy.ce = ce, cy.crash = cr < 1.5e-3f ? 0.0f : cr, cy.sw = sw < 1.5e-3f && cy.swn <= 0 ? 0.0f : sw;
    }
    for (j = 0; j < n; j++) {
        float y;
        dr_lp += (tbd[j] - dr_lp) * co.blp;
        y = dr_lp * lv;
        bufl[j] += y;
        bufr[j] += y;
    }
    dr_lp = fm_flush(dr_lp);
}

/* ------------------------------------------------------------- space --- */
/* the spring tank in the guitar amp: two springs. In a spring the high notes travel slower than the low ones, so each
 * bounce is a short chirp: a row of allpasses in a loop, at a quarter of the rate */
#define NSP 2
#define NAP 12
static const int16_t SPN[NSP] = {293, 379};
static float sp_b[NSP][512] EN_POOL, sp_a[NSP][NAP];
static int sp_w, sp_half;
static float sp_in, sp_out[NSP], sp_was[NSP], sp_lp[NSP], sp_dc[NSP], sp_lin;
static void render_spring(uint32_t n)
{
    uint32_t j;
    int s, k;
    float wet = pf(P_SPRING), g = 1.9f * wet * fm_sqrtf(wet) + 0.25f * wet, w = pf(P_WIDTH), a = 0.5f + 0.5f * w, b = 0.5f - 0.5f * w, lp = co.sp_lp;
    for (j = 0; j < n; j++) {
        float l, r;
        sp_lin += (hspring[j] - sp_lin) * 0.60f;
        if (!sp_half) {
            sp_in = sp_lin;
            l = sp_was[0], r = sp_was[1];
        } else {
            float in = 0.5f * (sp_in + sp_lin);
            l = 0.5f * (sp_was[0] + sp_out[0]), r = 0.5f * (sp_was[1] + sp_out[1]);
            for (s = 0; s < NSP; s++) {
                float x = sp_b[s][(sp_w - SPN[s]) & 511], *z = sp_a[s];
                sp_lp[s] += (x - sp_lp[s]) * lp;
                sp_dc[s] += (sp_lp[s] - sp_dc[s]) * 0.06f;
                x = in * (s ? -0.8f : 0.8f) - 0.64f * (sp_lp[s] - sp_dc[s]);
                for (k = 0; k < NAP; k++) {      /* y = a x + x1 - a y1, one state each */
                    float y = 0.70f * x + z[k];
                    z[k] = x - 0.70f * y;
                    x = y;
                }
                sp_b[s][sp_w] = x + 1e-20f;
                sp_was[s] = sp_out[s];
                sp_out[s] = sp_lp[s] - sp_dc[s];
            }
            sp_w = (sp_w + 1) & 511;
        }
        sp_half ^= 1;
        l *= g, r *= g;
        hl[j] += l * a + r * b;
        hr[j] += r * a + l * b;
        hhall[j] += (l + r) * 0.10f;
    }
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
    float fb = 0.26f + 0.26f * pf(P_ECHO), lp = co.ec_lp, hp = co.ec_hp, w = 0.5f * pf(P_WIDTH), in = 1.3f * pf(P_ECHO);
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
        hhall[j] += (l + r) * 0.20f;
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
#define PDN 620                                  /* 28 ms */
static float rv_buf[RV_TOT + AP0 + AP1] EN_POOL, pd_b[PD] EN_POOL;
static float *rv_d[NL], *ap_d[2];
static const int AP_N[2] = {AP0, AP1};
static int rv_p[NL], ap_p[2], pd_w;
static float rv_lp[NL], rv_g[NL], rv_hp, rv_ph;
static int rv_room = -1;
static void render_hall(uint32_t n)
{
    uint32_t j;
    int i;
    float room = pf(P_HALL), send = 0.15f + 0.90f * room, damp = 0.60f - 0.18f * room, wet = 0.20f + 0.26f * room;
    float m0, m1, dm0, dm1;
    if (rv_room != par[P_HALL]) {                /* how long it rings: 0.9 to 5.5 s */
        float rt = 0.9f + 4.6f * room * room;
        rv_room = par[P_HALL];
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
        pd_b[pd_w] = hhall[j];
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

/* Age: the film's own sound: the pitch wavers a little (the ends of the band go in the bus) */
#define AG_N 256
static float ag_b[2][AG_N], ag_p1, ag_p2, ag_d = 40.0f;
static int ag_w;
static void render_age(uint32_t n)
{
    uint32_t j;
    float k = pf(P_AGE), d1, d = ag_d, dd;
    if (par[P_AGE] < 3 && ag_d <= 40.0f) {       /* (nothing to do: keep the line filled) */
        for (j = 0; j < n; j++) {
            ag_b[0][ag_w] = hl[j], ag_b[1][ag_w] = hr[j];
            ag_w = (ag_w + 1) & (AG_N - 1);
        }
        k = 0.0f;
    }
    ag_p1 = wrap1(ag_p1 + 0.62f * (float)n / HSR);
    ag_p2 = wrap1(ag_p2 + 4.3f * (float)n / HSR);
    d1 = 40.0f + k * (22.0f * (1.0f + sn(ag_p1)) + 1.3f * sn(ag_p2));
    dd = (d1 - d) / (float)n;
    if (k > 0.0f || d > 40.0f) {
        for (j = 0; j < n; j++) {
            float fr;
            int ri, a, b;
            ag_b[0][ag_w] = hl[j], ag_b[1][ag_w] = hr[j];
            d += dd;
            ri = (int)d;
            fr = d - (float)ri;
            a = (ag_w - ri) & (AG_N - 1), b = (a - 1) & (AG_N - 1);
            hl[j] = ag_b[0][a] + (ag_b[0][b] - ag_b[0][a]) * fr;
            hr[j] = ag_b[1][a] + (ag_b[1][b] - ag_b[1][a]) * fr;
            ag_w = (ag_w + 1) & (AG_N - 1);
        }
        ag_d = d1;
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
            hhall[i++] += 0.5f * (rs_r + rsend[j]);
        else
            rs_r = rsend[j];
        rs_ph ^= 1;
    }
    if (m) {
        render_spring(m);
        render_echo(m);
        render_hall(m);
        render_age(m);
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
enum { E_PLUCK, E_STRUM, E_NSTOP, E_LEAD, E_FIG, E_BASS, E_BELL, E_SEC, E_SECOFF, E_DRUM, E_CHORD, E_N };
#define NEV 176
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
static void drum_on(int c, int note, float v)
{
    switch (c) {
    case 'K': low_on(v); break;
    case 'S': snare_on(v, 0.0f); break;
    case 'B': snare_on(v, 1.0f); break;          /* with brushes */
    case 'T': timp_on(note, v); break;
    case 'h': wood_on(1, v); break;
    case 'l': wood_on(0, v); break;
    case 't': case 's': case 'c': small_on(c, v); break;
    case 'C': cym_on(v); break;
    case 'J': jaw_on(note, v, (int)(xs(&rng) >> 8) % 3); break;
    default: break;
    }
}
static void lead_on(int who, int lane, int note, float vel, int32_t gate, int orn)
{
    static const int8_t VT[W_N] = {-1, -1, VT_WH, VT_TP, VT_HC, VT_VO, -1, -1, -1};
    if (orn)
        orn_semis = (float)orn;
    switch (who) {
    case W_GTR: twang_on(lane ? TW_SECOND : TW_TUNE, note, vel, gate, gate > (int32_t)(0.5f * EN_SR) && vel > 0.74f); break;
    case W_NYLON: nylon_tune(lane, note, vel, gate); break;
    case W_CHOIR: sec_on(&cv_[4 + lane], 1, note, vel, gate, 0.055f, 0); break;
    case W_STRINGS: sec_on(&st[4 + lane], 0, note, vel, gate, 0.060f, 0); break;
    case W_WHISTLE: case W_TRUMPET: case W_HARP: case W_VOICE: lone_on(VT[who], lane, note, vel, gate, orn ? 1 : 0); break;
    default: break;
    }
    if (who == W_CHOIR || who == W_STRINGS) {
        en_notes_played++;
        if (!lane)
            en_hits[HIT_LEAD]++;
    }
}
static void fire(ev_t *e)
{
    int i, k;
#ifdef EN_HOST
    static const uint8_t ROLE_OF[E_N] = {R_NYLON, R_NYLON, R_NYLON, R_LEAD, R_RIFF, R_BASS, R_BELL, R_CHOIR, R_CHOIR, R_DRUM, R_N};
    if (en_dbg_only >= 0 && e->type < E_CHORD) {
        int r = ROLE_OF[e->type];
        r = e->type == E_LEAD && e->b ? R_SECOND : (e->type == E_SEC || e->type == E_SECOFF) && e->a ? R_STRINGS : r;
        if (r != en_dbg_only)
            return;
    }
#endif
    switch (e->type) {
    case E_PLUCK:
        pend[e->a].wait = 0;
        nylon_pluck(e->a, e->note[0], e->vel, e->gate, 0.36f + 0.26f * e->vel);
        en_hits[HIT_NYLON]++;
        en_notes_played++;
        break;
    case E_STRUM:                                /* a: bit 0 up, bit 1 only the upper strings; b: the hand's time across, ms */
        nylon_strum(e->note, e->vel, e->a & 1, e->a >> 1 & 1, e->gate, (float)e->b * 0.0002f);
        break;
    case E_NSTOP:                                /* the chord changes: strings that aren't in the new one are stopped */
        for (i = 0; i < NNY; i++) {
            int keep = 0;
            for (k = 0; k < 6; k++)
                keep |= gs[i].note == e->note[k];
            if (gs[i].on && !keep)
                ks_damp(&gs[i], e->a ? 0.7f : 0.22f);
        }
        break;
    case E_LEAD: lead_on(e->a, e->b, e->note[0], e->vel, e->gate, e->pcs); break;
    case E_FIG: twang_on(TW_FIG, e->note[0], e->vel, e->gate, 0); break;
    case E_BASS: bass_on(e->note[0], e->vel, e->gate); break;
    case E_BELL: bell_on(e->note[0], e->vel); break;
    case E_SEC: sec_on(e->a ? &st[e->b] : &cv_[e->b], !e->a, e->note[0], e->vel, e->gate, (float)e->note[1] * 0.01f, e->note[2]); break;
    case E_SECOFF:
        for (i = e->b; i < e->note[1]; i++)
            sec_off(e->a ? &st[i] : &cv_[i], e->vel);
        break;
    case E_DRUM:
        if (e->a == 'W')
            swell_on(e->vel, e->gate);
        else
            drum_on(e->a, e->note[0], e->vel);
        break;
    case E_CHORD: en_chord_pcs = e->pcs; break;
    default: break;
    }
}

static float bar_left;                           /* samples to the next bar */
static int gap_left, ring_left;                  /* the last chord's ringing, the break after: samples */
static int skipping, jump;

static void times(void)                          /* the echo follows the tempo: about a third of a second */
{
    float d = step_len * 0.5f * 3.0f;            /* (at half the rate) */
    while (d < 5600.0f)
        d *= 1.3333333f;
    while (d > 11500.0f)
        d *= 0.5f;
    ec_t = fm_minf(d, (float)(EC_N - 64));
}

#include "noon_band.c"

/* ------------------------------------------------------------ control --- */
static void hush(void)                           /* nothing more to come; what sounds is let go */
{
    int i, k;
    for (i = 0; i < NEV; i++)
        evq[i].used = 0;
    for (i = 0; i < NNY; i++)
        pend[i].wait = 0;
    trm.left = 0;
    for (i = 0; i < NALLSTR; i++)
        if (gs[i].on)
            ks_damp(&gs[i], 0.45f);
    for (i = 0; i < 2; i++)
        if (bs[i].on)
            ks_damp(&bs[i], 0.15f);
    for (k = 0; k < VT_N; k++)
        for (i = 0; i < NLN; i++)
            ln[k][i].gate = 0;
    for (i = 0; i < NST; i++)
        sec_off(&st[i], 0.35f);
    for (i = 0; i < NCV; i++)
        sec_off(&cv_[i], 0.40f);
    cy.swn = 0;
}
static void quiet(void)
{
    int i, k, j;
    hush();
    for (i = 0; i < NALLSTR; i++) {
        gs[i].on = 0;
        gs[i].last = gs[i].dk = 0.0f;
    }
    for (i = 0; i < 2; i++) {
        bs[i].on = 0;
        bs[i].last = bs[i].dk = 0.0f;
    }
    for (k = 0; k < VT_N; k++)
        for (i = 0; i < NLN; i++) {
            ln[k][i].on = 0;
            ln[k][i].env = ln[k][i].br = 0.0f;
        }
    for (i = 0; i < NST; i++) {
        st[i].on = 0, st[i].env = 0.0f;
        for (k = 0; k < NPL; k++)
            st[i].o[k].amp = 0.0f;
    }
    for (i = 0; i < NCV; i++) {
        cv_[i].on = 0, cv_[i].env = 0.0f;
        for (k = 0; k < NPL; k++)
            cv_[i].o[k].amp = 0.0f;
    }
    for (i = 0; i < MD_N; i++) {
        md[i].on = 0, md[i].imp = 0.0f;
        for (j = 0; j < MM; j++)
            md[i].y1[j] = md[i].y2[j] = 0.0f;
    }
    jw.on = 0;
    kk.amp = kk.clk = sr_.amp = sr_.nz = sr_.snap = tm.amp = cy.crash = cy.sw = 0.0f;
}

static void play_on(int on)
{
    if (on && !en_playing) {
        en_playing = 1;
    } else if (!on && en_playing) {              /* resting: nothing new; what sounds rings away */
        en_playing = 0;
        hush();
        cy.crash *= 0.4f;
        cy.sw *= 0.4f;
        bar_left = 0.0f;
    }
}
static void key_note(int note, int vel)          /* the keys: the electric guitar, the whistle, the trumpet, the bells */
{
    static const uint8_t LO[4] = {40, 72, 55, 60}, HI[4] = {76, 98, 86, 84};
    int k = par[P_KEYS] & 3;
    float v = 0.45f + 0.45f * (float)vel * (1.0f / 127.0f);
    while (note < LO[k])
        note += 12;
    while (note > HI[k])
        note -= 12;
    if (vel <= 0) {
        int i;
        twang_off(note);
        for (i = 0; i < VT_N; i++)
            if (ln[i][2].on && (int)(ln[i][2].tgt + 0.5f) == note)
                ln[i][2].gate = 0;
        return;
    }
    switch (k) {
    case KEYS_WHISTLE: lone_on(VT_WH, 2, note, v, 0x7FFFFFF, 0); break;
    case KEYS_TRUMPET: lone_on(VT_TP, 2, note, v, 0x7FFFFFF, 0); break;
    case KEYS_BELLS: bell_on(note, v); break;
    default: twang_on(TW_KEY, note, v, 0x7FFFFFF, 0); break;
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
                if (a == P_TONE || a == P_AGE)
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
    for (k = 0; k < NSP; k++) {
        for (i = 0; i < 512; i++)
            sp_b[k][i] = 0.0f;
        for (i = 0; i < NAP; i++)
            sp_a[k][i] = 0.0f;
    }
    for (i = 0; i < NALLSTR; i++) {
        gs[i].buf = kg_buf[i];
        gs[i].m = KG_N - 1;
        for (k = 0; k < KG_N; k++)
            kg_buf[i][k] = 0.0f;
    }
    for (i = 0; i < 2; i++) {
        bs[i].buf = kb_buf[i];
        bs[i].m = KB_N - 1;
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
    float tk = tonek, age = pf(P_AGE);
    dirty = 0;
    co.ek = 1.0f - htau(0.0007f);
    co.tw_hp = honepole(75.0f);
    co.tw_f = 2.0f * fm_sinf(FM_PI * fm_minf(2350.0f * (0.7f + 0.3f * tk), 3600.0f) / HSR);
    co.tw_lp = honepole(fm_minf(4300.0f * tk, 9000.0f));
    co.ny_hp = honepole(70.0f);
    co.ny_lp = honepole(fm_minf(4300.0f * tk, 9500.0f));
    co.ny_b1 = 2.0f * fm_sinf(FM_PI * 108.0f / HSR);
    co.ny_b2 = 2.0f * fm_sinf(FM_PI * 228.0f / HSR);
    co.ba_lp = honepole(900.0f * (0.6f + 0.4f * tk));
    co.ba_hp = honepole(32.0f);
    co.st_lp = honepole(fm_minf(5200.0f * tk, 9500.0f));
    co.st_hp = honepole(150.0f);
    co.wh_air = honepole(3800.0f);
    co.tp_f1 = 2.0f * fm_sinf(FM_PI * 1180.0f / HSR);
    co.tp_f2 = 2.0f * fm_sinf(FM_PI * 2450.0f / HSR);
    co.tp_lp = honepole(fm_minf(6500.0f * tk, 9800.0f));
    co.kp = tau(0.030f);
    co.kd = tau(0.20f);
    co.kck = onepole(1400.0f);
    co.sd = tau(0.060f);
    co.snd = tau(0.085f);
    co.i1 = (uint32_t)(int32_t)(205.0f * (4294967296.0f / EN_SR));
    co.i2 = (uint32_t)(int32_t)(342.0f * (4294967296.0f / EN_SR));
    co.sf = 2.0f * fm_sinf(FM_PI * 3100.0f / EN_SR);
    co.sh = onepole(500.0f);
    co.blp = onepole(8200.0f * fm_minf(tk, 1.5f));
    co.ta1 = onepole(5200.0f);
    co.ta2 = onepole(9500.0f * fm_minf(tk, 1.3f));
    co.cyh = onepole(1900.0f);
    co.cyl = onepole(8000.0f * fm_minf(tk, 1.3f));
    co.caf = 2.0f * fm_sinf(FM_PI * 2500.0f / EN_SR);
    co.ec_lp = honepole(2600.0f * fm_sqrtf(tk));
    co.ec_hp = honepole(260.0f);
    co.sp_lp = 0.62f;
    co.lv_rel = tau(0.5f);
    co.lv_att = 1.0f - tau(0.003f);
    co.hp_a = onepole(24.0f + 110.0f * age * age);   /* (an old print has neither the lows nor the highs) */
    co.ta = onepole(fm_clampf((15500.0f - 11500.0f * fm_sqrtf(age) * (0.4f + 0.6f * age)) * tk, 3000.0f, 19500.0f));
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
        l = softclip((l - hp_l) * 0.85f);
        r = softclip((r - hp_r) * 0.85f);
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
            float bl = step_len * (float)beat_steps;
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
            float t = en_mix_gain(par[P_LEAD + i]);
            mixg[i] += (t - mixg[i]) * fm_minf((float)k * (1.0f / 900.0f), 1.0f);
            if (t == 0.0f && mixg[i] < 1e-4f)
                mixg[i] = 0.0f;
        }
        h = (k + (uint32_t)rs_ph) >> 1;          /* (the samples at half the rate in this chunk) */
        for (j = 0; j < k; j++)
            bufl[j] = bufr[j] = rsend[j] = 0.0f;
        for (j = 0; j < h; j++)
            hl[j] = hr[j] = hecho[j] = hhall[j] = hspring[j] = 0.0f;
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
            render_nylon(h);
            render_twang(0, h);
            render_twang(1, h);
            tr_ph = wrap1(tr_ph + (float)h * (6.1f / HSR));
            render_sections(h);
            render_whistle(h);
            render_trumpet(h);
            render_harp(h);
            render_voice(h);
            render_modes(h);
            render_jaw(h);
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
void en_dbg_hit(int c, int note, float v) { drum_on(c, note, v); }
void en_dbg_lead(int who, int note, float vel, float sec, int orn)
{
    en_who = (uint8_t)who;
    lead_on(who, 0, note, vel, (int32_t)(sec * EN_SR), orn);
}
void en_dbg_pad(int strings, const int *notes, int n, float vel, float sec)
{
    int i;
    for (i = 0; i < n && i < 4; i++)
        sec_on(strings ? &st[i] : &cv_[i], !strings, notes[i], vel, (int32_t)(sec * EN_SR), 0.12f, 0);
}
#endif
