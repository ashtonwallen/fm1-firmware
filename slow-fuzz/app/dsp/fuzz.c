/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * SLOW FUZZ: ashtonwallen, 2026 */
/* The instrument (fuzz.h). One compilation unit, -O2: this file (the parameters, the presets, the voices, the swell,
 * echo and hall, the render), the written songs (fuzz_songs.c) and the arranger (fuzz_band.c). The command queue and
 * the render's shape are AMB-1's; the strings, the schedule and the bus began as LONG STRAIGHT ROAD's. */
#include "fuzz.h"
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
    {"Tempo", 50, 120, 84},  {"Drive", 0, 100, 55},  {"Sway", 0, 100, 45},  {"Melody", 0, 100, 60},
    {"Tone", 0, 100, 50},    {"Bloom", 0, 100, 50},  {"Hall", 0, 100, 50},  {"Chorus", 0, 100, 50},
    {"Width", 0, 100, 70},   {"Length", 0, 4, 2},    {"Keys", 0, 2, 0},
    {"Fuzz", MIX_OFF, 6, 0}, {"Lead", MIX_OFF, 6, 0}, {"Bass", MIX_OFF, 6, 0}, {"Drums", MIX_OFF, 6, 0},
};
const en_param_t *en_param_info(int i) { return (i >= 0 && i < P_NPARAMS) ? &PARAMS[i] : &PARAMS[0]; }
static const uint8_t LEN_MIN[5] = {3, 4, 5, 7, 10};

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
    if (i == P_LENGTH) {
        put_s(put_u(buf, LEN_MIN[v < 0 ? 0 : v > 4 ? 4 : v]), " min");
    } else if (i == P_KEYS) {
        put_s(buf, v == KEYS_VOICE ? "Voice" : v == KEYS_FUZZ ? "Fuzz" : "Guitar");
    } else if (i == P_MELODY && v == 0) {
        put_s(buf, "None");
    } else if (i >= P_FUZZ) {
        if (v <= MIX_OFF)
            put_s(buf, "Off");
        else
            put_s(put_u(put_s(buf, v > 0 ? "+" : v < 0 ? "-" : ""), (uint32_t)(v < 0 ? -v : v)), " dB");
    } else {
        put_u(buf, (uint32_t)(v < 0 ? 0 : v));
    }
}
float en_mix_gain(int v) { return v <= MIX_OFF ? 0.0f : fm_db2lin((float)v); }

static const char *const SECTION_NAME[S_N] = {"Intro", "Verse", "Chorus", "Hook", "Break", "Outro", "End", "Gap"};
const char *en_section_name(int s) { return SECTION_NAME[(unsigned)s < S_N ? s : 0]; }

#include "fuzz_songs.c"
int en_nsongs(void) { return SONG_N; }
int en_beats_bar(int s) { return SONGS[(unsigned)s < (unsigned)SONG_N ? s : 0].six ? 2 : 4; }
const char *en_title(int s) { return SONGS[(unsigned)s < (unsigned)SONG_N ? s : 0].name; }

/* ------------------------------------------------------------ presets --- */
/* the user's nine (Tempo Drive Sway Melody, Tone Bloom Hall Chorus, Width) and the preset's own: its songs and plans
 * (XX ends a list), the drum kit, who sings (the voice's vowel, 0 dark .. 10 open), its colours on the screen, and a
 * trim (tenths of a dB) that evens the presets out */
enum { KT_BIG, KT_SOFT, KT_BOX, KT_N };
#define XX 255
typedef struct {
    const char *name;
    int16_t v[P_NSTYLE];
    uint8_t song[5], plan[4];
    uint8_t kit, vowel, look;
    int8_t trim;
} style_t;
#include "fuzz_presets.c"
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
volatile uint8_t en_playing, en_phase, en_hold_on, en_song, en_key, en_minor, en_bpm = 84, en_section;
volatile uint8_t en_nsc, en_sc, en_sckind[EN_MAXSC], en_sclen[EN_MAXSC], en_scwall[EN_MAXSC], en_hits[NHITS];
volatile uint8_t en_chord, en_chord_tr;
volatile uint16_t en_pos, en_chord_pcs;
volatile uint32_t en_track_no, en_seed_base = 0x534C465Au, en_track_ms, en_track_len_ms, en_beats;
volatile float en_wall_l, en_wall_r, en_sway, en_vox_pitch = 69.0f, en_lead_pitch = 69.0f, en_vox_amp, en_lead_amp;
volatile float en_beat_pos, en_vu_l, en_vu_r;
volatile uint32_t en_now_ms, en_notes_played, en_tracks_played;
#ifdef EN_HOST
void (*en_dbg_note)(int bar, int step, int note, float vel, int role, int len);
void (*en_dbg_chord)(int bar, int step, const char *name, int root, uint16_t pcs);
void (*en_dbg_mark)(int bar, int part, int section, int unit, const char *what);
int en_dbg_only = -1;                            /* one role alone (R_*), for listening to a voice by itself */
double en_dbg_gr, en_dbg_frames;                /* how much the leveller holds down, summed; ... */
float en_dbg_pre;                                /* ... and the peak it is given */
int en_dbg_fast;                                 /* the notes only, no sound (the dump) */
#endif

static int16_t par[P_NPARAMS];
static int style_i;
static uint32_t rng = 0x9E3779B9u, nrng = 0x2545F491u, trng = 1u;
static uint32_t ms_rem, pstart;                  /* pstart: the song's start on the clock */
static float mixg[4] = {1.0f, 1.0f, 1.0f, 1.0f}; /* the mix levels, smoothed: fuzz, lead, bass, drums */
static float tonek = 1.0f, trimg = 1.0f;         /* Tone, as a factor on the filters; the preset's trim */
static float fade = 1.0f, fade_t = 1.0f, fade_rate;
static float step_len = 7875.0f, beat_x;         /* a sixteenth; samples into the beat (the screen's) */
static int beat_steps = 4;                       /* sixteenths in a beat: 4, or 6 in 6/8 */
static float duck;                               /* the kick leaning on the wall */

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
static int tirand(int n) { return n > 0 ? (int)((xs(&trng) >> 8) % (uint32_t)n) : 0; }   /* the song's own */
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
static inline __attribute__((always_inline)) float softclip(float x)   /* smooth to +-1, straight for small */
{
    x = x < -1.5f ? -1.5f : x > 1.5f ? 1.5f : x;
    return x - x * x * x * (4.0f / 27.0f);
}

/* the wavetables: a cycle of each wave, with fewer harmonics for each higher octave */
enum { W_STR, W_GLOT, W_SLIDE, W_N };
#define WN 512
#define WB 4
static int16_t WT[W_N][WB][WN + 1] EN_POOL;
static const uint8_t WB_H[WB] = {24, 16, 9, 5};
#define WSCALE (1.0f / 12000.0f)                 /* the tables' rms 0.5 */
static float wave_amp(int w, int n, float f0)    /* harmonic n's level; f0: about where the table is played (Hz) */
{
    float x = (float)n, hz = x * f0, a, r;
    switch (w) {
    case W_STR:                                  /* a string over a neck pickup: the comb of pick and pickup */
        a = fm_powf(x, -1.05f);
        r = fm_fabsf(fm_sinf(FM_PI * x * 0.21f)) * 0.75f + 0.25f;
        return a * r;
    case W_GLOT: return fm_powf(x, -1.45f);      /* the throat, before the mouth shapes it */
    default:                                     /* a squashed string through a guitar speaker */
        a = fm_powf(x, -0.75f) * (n & 1 ? 1.0f : 0.70f);
        r = hz * (1.0f / 3400.0f);
        r *= r;
        return a / (1.0f + r * r);
    }
}
static void waves_init(void)
{
    static float acc[WN];
    int w, b, n, i;
    for (w = 0; w < W_N; w++)
        for (b = 0; b < WB; b++) {
            float e = 0.0f, k, f0 = 130.0f * (float)(1 << b);
            for (i = 0; i < WN; i++)
                acc[i] = 0.0f;
            for (n = 1; n <= WB_H[b]; n++) {
                float a = wave_amp(w, n, f0) * (1.0f - 0.35f * (float)n / (float)WB_H[b]);   /* (a softer edge) */
                int ofs = w == W_GLOT ? 0 : (n * n * 23) & (SN - 1);   /* (phases spread: a lower peak) */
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
static int wband(float note) { return note < 54.0f ? 0 : note < 66.0f ? 1 : note < 78.0f ? 2 : 3; }
static inline __attribute__((always_inline)) float wti(const int16_t *t, uint32_t ph)   /* a phase that wraps by itself */
{
    uint32_t i = ph >> 23;
    float a = (float)t[i];
    return a + ((float)t[i + 1] - a) * ((float)(int32_t)(ph & 0x7FFFFFu) * (1.0f / 8388608.0f));
}
#define PHK (4294967296.0f / 44100.0f)           /* Hz -> a phase step */
/* the guitars, the voice, the echo, the swell and the hall run at half the rate: none of them has anything to say above
 * 8 kHz, and it leaves room for the rest. The bass and the drums run at the whole one */
#define HSR (EN_SR * 0.5f)
static inline uint32_t step32h(float hz) { return (uint32_t)(int32_t)(hz * (2.0f * PHK)); }
static inline float htau(float sec) { return tau(sec * 0.5f); }
static inline float honepole(float fc) { return onepole(fc * 2.0f); }

/* filter settings that only follow the knobs and the kit: worked out when one of those changes (coefs) */
static struct {
    float ek07, ek12;
    float w_hp, w_c, w_dc, w_f1, w_f2, w_f3, w_hp2;      /* the wall */
    float ch_hp, ch_a, ch_b, ch_pr;
    float ba_hp, ba_a, ba_b;
    float kp, kd, kck, sd, snd, i1, i2, sf, sh, hha, cya, pd, wd, cd, cca, td, tf, blp, ha, t1, t2, tl;
    float ec_lp, ec_hp, bl_lp, bl_hp, lv_rel, lv_att, hp_a, ta;
} co;
static int dirty = 1;

#define BLK 256
#define SUB 16                                   /* (at half the rate) */
#define HB (BLK / 2 + 1)
static float bufl[BLK], bufr[BLK], rsend[BLK], tb0[BLK], tb1[BLK];
static float hl[HB], hr[HB], hecho[HB], hhall[HB], hswell[HB], vxb[HB];   /* half the rate: out, and into each effect */

/* ------------------------------------------------------------ strings --- */
/* a plucked string: a delay line a period long tuned by an allpass, a two-tap loss filter, struck with shaped noise;
 * heard by a pickup partway along (a comb). The clean guitar has six, two more for its tunes, two for the keys; the
 * bass two */
#define KG_N 512
#define KB_N 2048
typedef struct {
    float *buf;
    int m;                                       /* its length - 1 (a power of two) */
    int w, k, mp;                                /* the write place; the period's whole samples; the pickup's */
    float c, b, g, g1, prev, s1, ay;             /* tuning, loss, decay now and as it rings, state */
    float env, last, dk;                         /* the attack; the last output; what is left of a cut note */
    float lvl;
    int32_t gate;
    uint8_t on, note;
} ks_t;
#define NSTR 6
#define NTUNESTR 2
#define NKEYSTR 2
#define NALLSTR (NSTR + NTUNESTR + NKEYSTR)
static float kg_buf[NALLSTR][KG_N] EN_POOL;
static float kb_buf[2][KB_N] EN_POOL;
static ks_t gs[NALLSTR], bs[2];
static int bs_cur;

static void ks_pluck(ks_t *v, float note, float vel, int32_t gate, float bright, float t60, float pick, float pickup, float edge, int half)
{
    float f0 = mtof(note), per = (half ? HSR : EN_SR) / f0, a, lp = 0.0f, mean = 0.0f, d, rq = 1.0f / pick, rp = 1.0f / (1.0f - pick), e1 = 1.0f - edge, e2 = -edge * pick * rp;
    float rper = 1.0f / per;
    int n, len, M = v->m;
    v->dk = v->last;                             /* the note it cuts off: let down over a few milliseconds */
    v->b = half ? 0.055f - 0.041f * bright : 0.30f - 0.24f * bright;   /* (the same loss at either rate) */
    d = per - v->b;
    v->k = (int)(d - 0.5f);
    if (v->k > M - 2)
        v->k = M - 2;
    d -= (float)v->k;
    v->c = (1.0f - d) / (1.0f + d);
    v->g = v->g1 = fm_expf(-6.9078f / (t60 * f0));
    v->prev = v->s1 = v->ay = 0.0f;
    v->mp = (int)(per * pickup) + 1;
    len = (int)per + 1;
    a = 0.22f + 0.70f * bright * (0.35f + 0.65f * vel);
    if (half)
        a = 1.0f - (1.0f - a) * (1.0f - a);
    for (n = 0; n < len; n++) {                  /* drawn aside at the pick's place (edge: as a pickup hears it, its
                                                  * speed), a little of its scrape */
        float pos = (float)n * rper, x = pos < pick ? pos * rq * e1 + edge : (1.0f - pos) * rp * e1 + e2;
        x += noise() * 0.30f * a;
        lp += (x - lp) * a;
        v->buf[(v->w - 1 - n) & M] = lp;
    }
    for (n = 0; n < len; n++) {                  /* (once more round, so the smoothing wraps) */
        float pos = (float)n * rper, x = pos < pick ? pos * rq * e1 + edge : (1.0f - pos) * rp * e1 + e2;
        lp += (x - lp) * a;
        v->buf[(v->w - 1 - n) & M] = lp + noise() * 0.10f * a;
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
    if (env > 0.9995f && fm_fabsf(dk) < 1e-5f) { /* past the pluck: nothing left to fade in or out */
        env = 1.0f, dk = 0.0f;
        for (j = 0; j < n; j++) {
            float s = buf[(w - k) & M], ax = c * (s - ay) + s1, o = b1 * ax + b * prev;
            s1 = s;
            prev = ay = ax;
            buf[w] = o;
            o -= buf[(w - mp) & M];
            w = (w + 1) & M;
            out[j] += o;
            y = o;
            o = fm_fabsf(o);
            peak = o > peak ? o : peak;
        }
    } else
    for (j = 0; j < n; j++) {
        float s = buf[(w - k) & M], ax = c * (s - ay) + s1, o;
        s1 = s;
        ay = ax;
        o = b1 * ax + b * prev;
        prev = ax;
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
    v->w = w, v->prev = prev, v->s1 = s1, v->ay = ay, v->env = env, v->dk = dk, v->last = y;
    v->lvl = peak;
    if (peak < 4e-4f && fm_fabsf(dk) < 1e-4f) {
        v->on = 0;
        v->last = v->dk = 0.0f;
    }
}


/* -------------------------------------------------------------- wall --- */
/* the wall of guitars: two players, left and right, the same shape a hair apart. A string is a wave with its own
 * swell and decay; every string bends with the tremolo arm. Low and high strings are pressed apart, so a chord stays
 * a chord: each pair goes through a low cut, a high cut, a soft stage, a high cut, a second soft stage. Both stages
 * are cubic and their input is already dark, so what they add stays under the top of hearing and nothing folds back */
#define WS 6
#define WKEY 3
typedef struct {
    uint32_t ph;
    float hz, hzt, nhz;                          /* the pitch now, where it slides to, the next strike's */
    float amp, et, nv;                           /* how loud, where that is going, the next strike's */
    const int16_t *t, *nt;
    int16_t wait, mute;                          /* samples to the strike; the sub-blocks an old note takes to stop */
    uint8_t on, held;                            /* held: a key */
} wv_t;
static wv_t wv[2][WS + WKEY];
static struct {
    float hp, l1, l2, m1, dc;
} wg[2][2];                                      /* a side's low and high strings */
static struct {
    float sw, c1, c2, hp, bend, env;
} wt_[2];
static float w_lev, w_levt, w_open, w_scr, w_scl, sw_ph, sw_len = 60000.0f, w_mute;
#define CW_N 512
static float cw_b[2][CW_N] EN_POOL;              /* the wall's chorus */
static int cw_w;
static float cw_ph;
static struct {
    float ph, amp, hz, t;
} fbk;                                           /* the amp singing by itself when a chord is left to ring */

static void wall_string(int side, int s, float note, float vel, int wait)
{
    wv_t *v = &wv[side][s];
    static const float DET[2][WS + WKEY] = {{-0.030f, 0.022f, -0.016f, 0.034f, -0.026f, 0.018f, -0.03f, 0.02f, -0.02f},
                                            {0.026f, -0.030f, 0.020f, -0.022f, 0.032f, -0.028f, 0.03f, -0.02f, 0.02f}};
    if (side && s == 0)                          /* the right one plays its lowest note an octave up */
        note += 12.0f;
    v->nhz = mtof(note + DET[side][s]);
    v->nt = WT[W_STR][wband(note)];
    v->nv = vel;
    v->wait = (int16_t)(wait < 1 ? 1 : wait);
}
static void wall_strum(const uint8_t *nt, float vel, int up, int soft)   /* soft: only the top four */
{
    int side, k;
    for (side = 0; side < 2; side++)
        for (k = 0; k < WS; k++) {
            int i = up ? WS - 1 - k : k;
            if (!nt[i] || (soft && i < 2))
                continue;
            wall_string(side, i, (float)nt[i], vel * (0.92f + 0.03f * (float)(k & 3)), k * (up ? 95 : 130) + side * 210);
        }
    w_open = fm_maxf(w_open, vel);
    w_scr = vel * 0.5f;
    en_notes_played++;
}
static void wall_stop(float sec)                 /* the hands laid on the strings */
{
    w_mute = 1.0f - fm_expf(-(float)SUB / (sec * HSR));
}
static void wall_key(int note, float vel)
{
    int i, b = WS, side;
    for (i = WS; i < WS + WKEY; i++) {
        if (wv[0][i].held == note) {
            b = i;
            break;
        }
        if (wv[0][i].amp < wv[0][b].amp)
            b = i;
    }
    for (side = 0; side < 2; side++) {
        wall_string(side, b, (float)note, vel, 1);
        wv[side][b].held = (uint8_t)note;
    }
    w_open = fm_maxf(w_open, vel);
    en_notes_played++;
}

/* the arm: it sinks just before each half bar and comes back up as the chord is struck */
static float arm(float ph)
{
    float d = ph - 0.86f;
    d -= fm_floorf(d + 0.5f);
    d = fm_fabsf(d) * 2.9f;
    if (d >= 1.0f)
        return 0.0f;
    d = 1.0f - d * d;
    return d * d;
}

static void render_wall(uint32_t n)
{
    int side, s, g;
    uint32_t j0, j;
    float dr = pf(P_DRIVE), swd = fm_powf(pf(P_SWAY) + 1e-4f, 1.3f) * 0.95f, w = pf(P_WIDTH);
    float hp = co.w_hp, wc = co.w_c, wdc = co.w_dc, f1 = co.w_f1, f2 = co.w_f2, f3 = co.w_f3, hp2 = co.w_hp2, any = 0.0f;
    float chd = pf(P_CHORUS), dl[2], ds[2], el[2] = {0.0f, 0.0f};
    for (side = 0; side < 2; side++)
        for (s = 0; s < WS + WKEY; s++)
            any += wv[side][s].amp + (float)wv[side][s].wait;
    w_lev += (w_levt - w_lev) * fm_minf((float)n * (1.0f / (0.12f * HSR)), 1.0f);
    sw_ph += (float)n / sw_len;
    sw_ph -= fm_floorf(sw_ph);
    if (any < 1e-4f && fbk.amp < 1e-4f && wt_[0].env < 1e-5f && wt_[1].env < 1e-5f) {
        cw_w = (cw_w + (int)n) & (CW_N - 1);
        en_wall_l = en_wall_r = 0.0f;
        return;
    }
    for (side = 0; side < 2; side++) {           /* the chorus: straight lines over so short a block */
        float dep = 12.0f + 75.0f * chd, r = side ? 0.31f : 0.23f, p0 = cw_ph * r, c = side ? 235.0f : 195.0f, a, b;
        a = c + dep * sn(p0 - fm_floorf(p0));
        p0 += r * (float)n / HSR;
        b = c + dep * sn(p0 - fm_floorf(p0));
        dl[side] = a;
        ds[side] = (b - a) / (float)n;
    }
    cw_ph += (float)n / HSR;
    if (cw_ph > 1000.0f)
        cw_ph -= 1000.0f;                        /* (both rates come round together) */
    for (j0 = 0; j0 < n; j0 += SUB) {
        uint32_t m = n - j0 < SUB ? n - j0 : SUB;
        float lv = w_lev, d1, d2, kb, mk;
        /* more wall, more push: each stage's drive, and what makes up for it */
        float push = dr * (0.35f + 0.65f * lv);
        d1 = 0.55f + 3.6f * push * push + 1.2f * push;
        d2 = 1.0f + 1.5f * push;
        mk = 0.212f / (0.42f + 0.58f * push);
        w_open *= 1.0f - (float)m * (1.0f / (0.55f * HSR));
        kb = honepole((1150.0f + 1500.0f * w_open + 900.0f * lv) * tonek);
        w_scr *= 1.0f - (float)m * (1.0f / (0.012f * HSR));
        for (side = 0; side < 2; side++) {
            float bend, rat, mix_ = mk * fm_sqrtf(lv) * mixg[0] * fade * (1.0f - 0.16f * duck), e = 0.0f;
            float gl = side ? 0.5f - 0.5f * w : 0.5f + 0.5f * w, gr = side ? 0.5f + 0.5f * w : 0.5f - 0.5f * w;
            bend = swd * (0.26f - arm(sw_ph - (side ? 0.07f : 0.0f)) * (side ? 0.86f : 1.0f));
            wt_[side].bend += (bend - wt_[side].bend) * 0.10f;
            rat = fm_exp2f(wt_[side].bend * (1.0f / 12.0f));
            for (g = 0; g < 2; g++) {
                float x, hpz = wg[side][g].hp, l1 = wg[side][g].l1, l2 = wg[side][g].l2, m1 = wg[side][g].m1, dc = wg[side][g].dc;
                int s0 = g ? 3 : 0, s1 = g ? WS + WKEY : 3, used = 0;
                for (j = 0; j < m; j++)
                    tb0[j] = 0.0f;
                for (s = s0; s < s1; s++) {
                    wv_t *v = &wv[side][s];
                    float a0, a1, da;
                    uint32_t ph, inc;
                    const int16_t *t;
                    if (v->wait > 0) {           /* the pick gets to this string */
                        v->wait = (int16_t)(v->wait - (int)m);
                        if (v->wait <= 0) {
                            float r = v->hz > 0.0f ? v->nhz / v->hz : 0.0f;
                            v->wait = 0;
                            if (v->on && v->amp > 0.03f && r > 0.885f && r < 1.13f) {
                                v->hzt = v->nhz; /* a near note: slid into, still ringing */
                                v->et = v->nv;
                            } else if (v->on && v->amp > 0.03f) {
                                v->mute = 7;     /* a far one: stopped first */
                                v->et = 0.0f;
                            } else {
                                v->hz = v->hzt = v->nhz;
                                v->t = v->nt;
                                v->et = v->nv;
                                v->on = 1;
                            }
                        }
                    }
                    if (!v->on)
                        continue;
                    used = 1;
                    if (v->mute && --v->mute == 0) {
                        v->hz = v->hzt = v->nhz;
                        v->t = v->nt;
                        v->et = v->nv;
                    }
                    v->hz += (v->hzt - v->hz) * 0.035f;
                    a0 = v->amp;
                    a1 = a0 + (v->et - a0) * (v->et > a0 ? 0.11f : v->mute ? 0.45f : 0.06f);
                    v->et *= 1.0f - (float)m * (s < 3 ? 1.0f / (2.6f * HSR) : 1.0f / (2.0f * HSR));
                    if (w_mute > 0.0f && !v->held)
                        v->et *= 1.0f - w_mute;
                    v->amp = a1;
                    if (a1 < 3e-4f && v->et < 3e-4f) {
                        v->on = 0;
                        v->amp = 0.0f;
                        v->held = 0;
                        continue;
                    }
                    da = (a1 - a0) * WSCALE / (float)m;
                    a0 *= WSCALE;
                    inc = step32h(v->hz * rat);
                    ph = v->ph;
                    t = v->t;
                    for (j = 0; j < m; j++) {
                        tb0[j] += wti(t, ph) * a0;
                        ph += inc;
                        a0 += da;
                    }
                    v->ph = ph;
                    e += a1;
                }
                if (!used && fm_fabsf(m1) < 1e-6f && fm_fabsf(dc) < 1e-6f) {
                    if (!g)
                        for (j = 0; j < m; j++)
                            tb1[j] = 0.0f;
                    continue;
                }
                for (j = 0; j < m; j++) {
                    x = tb0[j];
                    if (g) {                     /* the pick across the strings: a soft brush, no click */
                        w_scl += (noise() * w_scr - w_scl) * 0.28f;
                        x += w_scl;
                    }
                    hpz += (x - hpz) * hp;
                    l1 += (x - hpz - l1) * kb;
                    l2 += (l1 - l2) * kb;
                    x = softclip(l2 * d1 + 0.10f);
                    m1 += (x - m1) * wc;
                    x = softclip(m1 * d2);
                    dc += (x - dc) * wdc;
                    x -= dc;
                    tb1[j] = g ? tb1[j] + x : x;
                }
                wg[side][g].hp = hpz, wg[side][g].l1 = l1, wg[side][g].l2 = l2, wg[side][g].m1 = m1, wg[side][g].dc = dc;
            }
            {                                    /* the speaker, the chorus, and out */
                float bs_ = 1.40f - 0.70f * lv, c1 = wt_[side].c1, c2 = wt_[side].c2, h = wt_[side].hp, d = dl[side], dd = ds[side], wet = 0.30f + 0.40f * chd, dry = 0.95f - 0.35f * chd;
                float *b = cw_b[side], x, y, fr;
                int ri, wp = (cw_w + (int)j0) & (CW_N - 1);
                for (j = 0; j < m; j++) {
                    float v3 = tb1[j] - c2, v1 = f1 * c1 + f2 * v3, v2 = c2 + f2 * c1 + f3 * v3;
                    c1 = 2.0f * v1 - c1;         /* a low pass with a little bump where the speaker honks */
                    c2 = 2.0f * v2 - c2;
                    h += (v2 - h) * hp2;
                    x = (v2 - h) * mix_;
                    b[wp] = x;
                    d += dd;
                    ri = (int)d;
                    fr = d - (float)ri;
                    y = b[(wp - ri) & (CW_N - 1)];
                    y += (b[(wp - ri - 1) & (CW_N - 1)] - y) * fr;
                    wp = (wp + 1) & (CW_N - 1);
                    x = x * dry + y * wet;
                    hl[j0 + j] += x * gl;
                    hr[j0 + j] += x * gr;
                    hswell[j0 + j] += x * bs_;
                    hhall[j0 + j] += x * 0.22f;
                }
                wt_[side].c1 = c1, wt_[side].c2 = c2, wt_[side].hp = h;
                dl[side] = d;
                wt_[side].env = e * fm_sqrtf(lv);
                el[side] = e;
            }
        }
        if (fbk.amp > 1e-4f || fbk.t > 0.0f) {   /* the amp's own note */
            float a = fbk.amp, inc = fbk.hz * (1.0f / HSR), k = mixg[0] * fade * 0.20f;
            fbk.amp += (fbk.t - fbk.amp) * (float)m * (fbk.t > fbk.amp ? 1.0f / (2.2f * HSR) : 1.0f / (0.8f * HSR));
            for (j = 0; j < m; j++) {
                float y = sn(fbk.ph) * a * k;
                fbk.ph = wrap1(fbk.ph + inc);
                hl[j0 + j] += y * 0.7f;
                hr[j0 + j] += y * 0.7f;
                hhall[j0 + j] += y * 0.8f;
                hswell[j0 + j] += y * 0.5f;
            }
        }
    }
    cw_w = (cw_w + (int)n) & (CW_N - 1);
    en_wall_l = fm_minf(el[0] * 0.30f * fm_sqrtf(w_lev), 1.0f);
    en_wall_r = fm_minf(el[1] * 0.30f * fm_sqrtf(w_lev), 1.0f);
    en_sway = wt_[0].bend;
}

/* ------------------------------------------------------------- voice --- */
/* a breathy voice: a throat's wave, doubled, through the mouth's three resonances (the lowest follows the note up, as
 * singers let it), and air. Notes run into each other; the vibrato comes late and small */
typedef struct {
    uint32_t ph, ph2;
    float cur, tgt, gk, env, vel, att, rel, held, vph, drift, vow, vowt;
    int32_t gate;
    const int16_t *t;
    uint8_t on;
} vx_t;
static vx_t vx[3];                               /* the tune, its harmony, the keys */
static float vf[3][2], vb_l, vb_h;         /* the mouth's filters; the air's */
static int vowel_i = 4;

static void vox_on(int i, int note, float vel, int32_t gate)
{
    vx_t *v = &vx[i];
    int leg = v->on && v->gate > -(int32_t)(0.06f * EN_SR) && v->env > 0.05f;
    v->tgt = (float)note;
    if (!leg) {
        v->cur = (float)note - (gate > (int32_t)(0.5f * EN_SR) ? 0.45f : 0.2f);   /* (scooped into, gently) */
        v->held = 0.0f;
        v->vow = 0.1f * (float)vowel_i - 0.25f;
    }
    v->gk = 1.0f - fm_expf(-(float)SUB / ((leg ? 0.045f : 0.060f) * HSR));
    v->vel = vel;
    v->att = 1.0f - fm_expf(-(float)SUB / ((leg ? 0.05f : 0.075f) * HSR));
    v->rel = 1.0f - fm_expf(-(float)SUB / (0.13f * HSR));
    v->vowt = 0.1f * (float)vowel_i + (gate > (int32_t)(0.9f * EN_SR) ? 0.25f : 0.0f) + 0.012f * (float)(note - 69);
    v->gate = gate;
    v->t = WT[W_GLOT][wband((float)note)];
    v->on = 1;
    en_hits[HIT_LEAD]++;
    en_notes_played++;
}
static void render_vox(uint32_t n)               /* into vxb: the clean guitar's chorus takes it from there */
{
    static const float F[3][3] = {{330.0f, 640.0f, 860.0f}, {820.0f, 1180.0f, 1320.0f}, {2450.0f, 2600.0f, 2750.0f}};   /* oo, uh, ah */
    static const float G[3] = {1.0f, 0.62f, 0.17f}, BWQ[3] = {0.42f, 0.26f, 0.10f};
    uint32_t j0, j;
    int i, k;
    float lv = mixg[1] * fade;
    for (j = 0; j < n; j++)
        vxb[j] = 0.0f;
    if (!vx[0].on && !vx[1].on && !vx[2].on) {
        en_vox_amp = 0.0f;
        return;
    }
    for (j0 = 0; j0 < n; j0 += SUB) {
        uint32_t m = n - j0 < SUB ? n - j0 : SUB;
        float air = 0.0f, vow = 0.0f, top = 0.0f, fr = 0.0f, ff[3], g[3], al, ah;
        for (j = 0; j < m; j++)
            tb0[j] = 0.0f;
        for (i = 0; i < 3; i++) {
            vx_t *v = &vx[i];
            float et, p, a0, a1, da, hz, gg = (i == 1 ? 0.62f : 1.0f) * WSCALE;
            uint32_t inc, inc2, ph, ph2;
            const int16_t *t = v->t;
            if (!v->on)
                continue;
            v->cur += (v->tgt - v->cur) * v->gk;
            v->held += (float)m * (1.0f / HSR);
            v->vph = wrap1(v->vph + 4.9f * (float)m / HSR);
            v->drift += (noise() - v->drift) * 0.004f;
            p = v->cur + 0.17f * fm_clampf((v->held - 0.55f) * 1.3f, 0.0f, 1.0f) * sn(v->vph) + v->drift * 0.5f;
            et = v->gate > 0 ? v->vel * (0.80f + 0.20f * fm_minf(v->held * 1.4f, 1.0f)) : 0.0f;
            v->gate -= 2 * (int32_t)m;
            a0 = v->env;
            a1 = a0 + (et - a0) * (et > a0 ? v->att : v->rel);
            v->env = a1;
            if (v->gate < 0 && a1 < 3e-4f)
                v->on = 0;
            v->vow += (v->vowt - v->vow) * 0.006f;
            hz = mtof(p);
            inc = step32h(hz * 0.9979f);
            inc2 = step32h(hz * 1.0021f);
            ph = v->ph, ph2 = v->ph2;
            da = (a1 - a0) * gg / (float)m;
            a0 *= gg;
            for (j = 0; j < m; j++) {
                tb0[j] += (wti(t, ph) * 1.25f + wti(t, ph2) * 0.45f) * a0;
                ph += inc;
                ph2 += inc2;
                a0 += da;
            }
            v->ph = ph, v->ph2 = ph2;
            air += a1 * (0.20f + 0.45f * fm_expf(-v->held * 9.0f));   /* more air as a note begins */
            if (a1 > top) {
                top = a1;
                vow = v->vow;
                fr = hz;
            }
            if (i == 0) {
                en_vox_pitch = p;
                en_vox_amp = a1;
            }
        }
        vow = fm_clampf(vow, 0.0f, 1.0f) * 2.0f;
        for (k = 0; k < 3; k++) {
            int a = vow >= 1.0f;
            float x = vow - (float)a, hz = F[k][a] + (F[k][a + 1] - F[k][a]) * x;
            if (k == 0 && hz < fr * 1.03f)
                hz = fr * 1.03f;
            if (k == 1 && hz < fr * 1.9f)
                hz = fr * 1.9f;
            ff[k] = 2.0f * fm_sinf(FM_PI * fm_minf(hz * (0.92f + 0.08f * tonek), 4200.0f) / HSR);
            g[k] = G[k] * BWQ[k];
        }
        al = honepole(2300.0f);
        ah = honepole(5200.0f * (0.6f + 0.4f * tonek));
        for (j = 0; j < m; j++) {
            float x = tb0[j], y = 0.0f, a = noise() * 0.72f * air, h;
            vb_l += (a - vb_l) * al;             /* the air: a soft band between */
            a -= vb_l;
            vb_h += (a - vb_h) * ah;
            a = vb_h;
            x += a * 0.25f;
            for (k = 0; k < 3; k++) {
                vf[k][0] += ff[k] * vf[k][1];
                h = x - vf[k][0] - BWQ[k] * vf[k][1];
                vf[k][1] += ff[k] * h;
                y += vf[k][1] * g[k];
            }
            vxb[j0 + j] = (y * 0.42f + x * 0.05f + a * 0.30f) * lv;
        }
    }
    if (!vx[0].on)
        en_vox_amp = 0.0f;
}

/* ------------------------------------------------------------- clean --- */
/* the clean guitar's amp: a low cut, a touch of drive, a speaker with some air left on it; then the slow, deep chorus
 * the voice shares */
static float ch_hp, ch_lp1, ch_lp2, ch_pr, ch_ph, ch_hpp;
#define CB_N 1024
static float ch_b[CB_N] EN_POOL;
static int cb_w;
static float ch_sw;                              /* the picking hand moves slowly between the bridge and the neck */
static int tstr;

static void clean_on(int s, int note, float vel, int tune)
{
    float br = 0.34f + 0.56f * pf(P_TONE) + 0.10f * sn(ch_sw) + (tune ? 0.24f : 0.0f);
    if (!note)
        return;
    if (tune) {                                  /* the tune has two strings of its own, in turn */
        int i = NSTR + tstr;
        if (gs[i].on)
            ks_damp(&gs[i], 0.35f);
        tstr ^= 1;
        s = NSTR + tstr;
    }
    if (s < 0 || s >= NALLSTR)
        return;
    ks_pluck(&gs[s], (float)note, vel, 0, fm_clampf(br, 0.0f, 1.0f),
             fm_clampf(7.0f * fm_exp2f(-((float)note - 40.0f) * (1.0f / 20.0f)), 2.4f, 7.0f), 0.17f + 0.03f * sn(ch_sw), 0.25f, 0.72f, 1);
    en_notes_played++;
}
static void render_clean(uint32_t n)
{
    int i;
    uint32_t j;
    float lv = 0.86f * mixg[1] * fade, ek = co.ek07, hp = co.ch_hp, ca = co.ch_a, cb = co.ch_b, pra = co.ch_pr, c = pf(P_CHORUS);
    float w = pf(P_WIDTH), wet = 0.25f + 0.50f * c, dep = 30.0f + 65.0f * c, any = 0.0f, d0, d1, s0, s1, voc = 0.0f;
    ch_sw = wrap1(ch_sw + (float)n * (1.0f / (26.0f * HSR)));
    for (j = 0; j < n; j++)
        tb0[j] = 0.0f;
    for (i = 0; i < NALLSTR; i++)
        if (gs[i].on) {
            ks_run(&gs[i], tb0, n, ek, 0.25f);
            any = 1.0f;
        }
    for (i = 0; i < 3; i++)
        voc += (float)vx[i].on;
    any += voc;
    if (any == 0.0f && ch_hpp > 3.0f * HSR) {
        cb_w = (cb_w + (int)n) & (CB_N - 1);
        return;
    }
    ch_hpp = any > 0.0f ? 0.0f : ch_hpp + (float)n;
    d0 = 210.0f + dep * sn(ch_ph);               /* (straight lines over so short a block) */
    d1 = 265.0f - dep * sn(ch_ph + 0.13f);
    ch_ph = wrap1(ch_ph + 0.42f / HSR * (float)n);
    s0 = (210.0f + dep * sn(ch_ph) - d0) / (float)n;
    s1 = (265.0f - dep * sn(ch_ph + 0.13f) - d1) / (float)n;
    for (j = 0; j < n; j++) {
        float x = tb0[j], y, v = vxb[j], d, l, r, fr;
        int ri;
        ch_hp += (x - ch_hp) * hp;
        x = softclip((x - ch_hp) * 0.70f) * 0.9f;
        ch_lp1 += (x - ch_lp1) * ca;
        ch_lp2 += (ch_lp1 - ch_lp2) * cb;
        ch_pr += (ch_lp2 - ch_pr) * pra;
        y = (ch_lp2 + (ch_lp2 - ch_pr) * 0.55f) * lv;
        ch_b[cb_w] = y + v;
        d = d0 += s0;
        ri = (int)d;
        fr = d - (float)ri;
        l = ch_b[(cb_w - ri) & (CB_N - 1)];
        l += (ch_b[(cb_w - ri - 1) & (CB_N - 1)] - l) * fr;
        d = d1 += s1;
        ri = (int)d;
        fr = d - (float)ri;
        r = ch_b[(cb_w - ri) & (CB_N - 1)];
        r += (ch_b[(cb_w - ri - 1) & (CB_N - 1)] - r) * fr;
        cb_w = (cb_w + 1) & (CB_N - 1);
        hl[j] += y * (0.74f + 0.14f * w) + v * 0.72f + l * wet;
        hr[j] += y * (0.74f - 0.22f * w) + v * 0.72f + r * wet;
        hecho[j] += y * 0.55f + v * 0.34f;
        hhall[j] += y * 0.34f + v * 0.62f;
        hswell[j] += y * 0.10f + v * 0.30f;
    }
}

/* ------------------------------------------------------------- slide --- */
/* the long notes of the outros: a guitar brought in with its volume, slid between notes, its octave blooming as the
 * amp catches it; the second one plays in harmony */
typedef struct {
    uint32_t ph, ph2;
    float cur, tgt, gk, env, vel, att, rel, lp1, lp2, bl, vph, drift, held;
    int32_t gate;
    const int16_t *t;
    uint8_t on;
} sl_t;
static sl_t sl_[2];
static inline float psin(uint32_t ph)            /* near enough a sine, from a phase that wraps by itself */
{
    float x = (float)(int32_t)ph * (1.0f / 2147483648.0f);
    return 4.0f * x * (1.0f - fm_fabsf(x));
}
static void slide_on(int i, int note, float vel, int32_t gate)
{
    sl_t *v = &sl_[i];
    int leg = v->on && v->gate > -(int32_t)(0.05f * EN_SR) && v->env > 0.03f;
    v->tgt = (float)note;
    if (!leg) {
        v->cur = (float)note - 0.8f;
        v->held = v->bl = 0.0f;
    }
    v->gk = 1.0f - fm_expf(-(float)SUB / (0.065f * HSR));
    v->vel = vel;
    v->att = 1.0f - htau(leg ? 0.06f : 0.11f);
    v->rel = 1.0f - htau(0.28f);
    v->gate = gate;
    v->t = WT[W_SLIDE][wband((float)note)];
    v->on = 1;
    en_hits[HIT_LEAD]++;
    en_notes_played++;
}
static void render_slide(uint32_t n)
{
    int i;
    uint32_t j0, j;
    float lv = mixg[1] * fade * 0.24f, w = pf(P_WIDTH), dr = pf(P_DRIVE);
    for (i = 0; i < 2; i++) {
        sl_t *v = &sl_[i];
        float gl, gr;
        if (!v->on)
            continue;
        gl = (i ? 1.0f - 0.45f * w : 1.0f + 0.12f * w) * (i ? 0.66f : 1.0f);
        gr = (i ? 1.0f + 0.45f * w : 1.0f - 0.12f * w) * (i ? 0.66f : 1.0f);
        for (j0 = 0; j0 < n; j0 += SUB) {
            uint32_t m = n - j0 < SUB ? n - j0 : SUB;
            float p, et, ek, hz, a, env = v->env, l1 = v->lp1, l2 = v->lp2;
            uint32_t ph = v->ph, ph2 = v->ph2, inc, i2;
            const int16_t *t = v->t;
            v->cur += (v->tgt - v->cur) * v->gk;
            v->held += (float)m * (1.0f / HSR);
            v->vph = wrap1(v->vph + 4.6f * (float)m / HSR);
            v->drift += (noise() - v->drift) * 0.004f;
            p = v->cur + 0.16f * fm_clampf((v->held - 0.45f) * 1.4f, 0.0f, 1.0f) * sn(v->vph) + v->drift * 0.5f + 0.25f * wt_[0].bend;
            et = v->gate > 0 ? v->vel : 0.0f;
            v->gate -= 2 * (int32_t)m;
            if (v->gate < 0 && env < 2e-4f)
                v->on = 0;
            ek = et > env ? v->att : v->rel;
            hz = mtof(p);
            inc = step32h(hz);
            i2 = step32h(hz * 1.0028f);
            a = honepole(fm_clampf((1100.0f + 1500.0f * env + 900.0f * dr) * tonek, 500.0f, 6000.0f));
            v->bl += ((et > 0.0f && v->held > 0.7f ? 0.26f : 0.0f) - v->bl) * fm_minf((float)m / (1.2f * HSR), 1.0f);
            for (j = j0; j < j0 + m; j++) {
                float y = (wti(t, ph) * 1.25f + 0.45f * wti(t, ph2)) * WSCALE + v->bl * psin(ph << 1);
                ph += inc;
                ph2 += i2;
                l1 += (y - l1) * a;
                l2 += (l1 - l2) * a;
                env += (et - env) * ek;
                y = l2 * env * lv;
                hl[j] += y * gl;
                hr[j] += y * gr;
                hecho[j] += y * 0.45f;
                hhall[j] += y * 0.60f;
                hswell[j] += y * 0.40f;
            }
            v->ph = ph, v->ph2 = ph2, v->lp1 = l1, v->lp2 = l2, v->env = env;
            if (!i) {
                en_lead_pitch = p;
                en_lead_amp = env;
            }
        }
    }
    if (!sl_[0].on)
        en_lead_amp = 0.0f;
}

/* -------------------------------------------------------------- bass --- */
static float ba_lp1, ba_lp2, ba_hp;
static void bass_on(int note, float vel, int32_t gate)
{                                                /* two strings in turn, the last one damped as the next is picked */
    if (bs[bs_cur].on)
        ks_damp(&bs[bs_cur], 0.07f);
    bs_cur ^= 1;
    ks_pluck(&bs[bs_cur], (float)note, vel, gate, 0.38f + 0.36f * vel * (0.5f + 0.5f * tonek), 4.2f, 0.15f, 0.17f, 0.40f, 0);
    en_hits[HIT_BASS]++;
    en_notes_played++;
}
static void render_bass(uint32_t n)
{
    uint32_t j;
    float lv = mixg[2] * fade * 1.34f, drive = 1.35f + 0.9f * pf(P_DRIVE), id = 0.86f / fm_sqrtf(drive), hp = co.ba_hp, ek = co.ek12;
    float a = co.ba_a, b = co.ba_b;
    if (!bs[0].on && !bs[1].on && fm_fabsf(ba_lp2) < 1e-6f)
        return;
    for (j = 0; j < n; j++)
        tb0[j] = 0.0f;
    ks_run(&bs[0], tb0, n, ek, 0.09f);
    ks_run(&bs[1], tb0, n, ek, 0.09f);
    for (j = 0; j < n; j++) {
        float x = tb0[j];
        ba_hp += (x - ba_hp) * hp;
        x = softclip((x - ba_hp) * drive * 0.55f) * id;
        ba_lp1 += (x - ba_lp1) * b;
        ba_lp2 += (ba_lp1 - ba_lp2) * a;
        x = (ba_lp2 * 0.70f + ba_lp1 * 0.30f) * lv;
        bufl[j] += x;
        bufr[j] += x;
        rsend[j] += x * 0.05f;
    }
}

/* ------------------------------------------------------------- drums --- */
/* the kit: a deep slow kick, a fat snare with its room, dark hats, a ride and crashes that wash, two toms. The soft kit
 * has a side-stick and a shaker; the box is an early drum machine */
static int kit_i;
typedef struct {
    float kf0, kf1, kpd, kdec, kclk;             /* kick: from, to (Hz), the fall, the length (s), the beater */
    float sf, sdec, stone, snz, sndec, sbp, srm; /* snare: pitch, body (s, how much), wires (how much, s, colour), room */
    float hdec, hodec, hmet;                     /* hats: shut, open (s), how much metal */
    float top;                                   /* how bright the kit is */
} kit_t;
static const kit_t KIT[KT_N] = {
    {126.0f, 49.0f, 0.021f, 0.125f, 0.80f, 184.0f, 0.070f, 0.27f, 1.75f, 0.120f, 1700.0f, 0.50f, 0.034f, 0.26f, 0.30f, 9500.0f},
    {104.0f, 50.0f, 0.020f, 0.090f, 0.35f, 410.0f, 0.024f, 0.28f, 0.62f, 0.055f, 2300.0f, 0.34f, 0.024f, 0.18f, 0.20f, 8500.0f},
    {148.0f, 55.0f, 0.013f, 0.105f, 0.30f, 232.0f, 0.045f, 0.22f, 1.05f, 0.085f, 2500.0f, 0.42f, 0.022f, 0.16f, 0.60f, 9000.0f},
};
static struct {
    float ph, f, amp, clk, clp, d2;
} kk;
static struct {
    float p1, p2, amp, nz, snap, lo, bd, hp;
} sr_;
static struct {
    float amp, dec, hp1, hp2, env, lp;
    uint32_t ph[4];
} hh;
static struct {
    float ping, wash, crash, ce, hp1, hp2, clp;
    uint32_t p[2];
} cy;
static struct {
    float amp, lo, bd;
} tm;
static struct {
    float ph, f, f1, amp, nz, lp;
} to[2];
#define HZ32(f) (uint32_t)((f) * (4294967296.0 / 44100.0))
static const uint32_t MET[4] = {HZ32(4133), HZ32(5212), HZ32(6467), HZ32(8011)}, RID[2] = {HZ32(2910), HZ32(4187)};
static float dr_lp;

static void drum_on(int c, float v)
{
    const kit_t *k = &KIT[kit_i];
    switch (c) {
    case 'K':
        kk.ph = 0.0f;
        kk.f = k->kf0;
        kk.amp = v;
        kk.clk = v * k->kclk;
        duck = fm_maxf(duck, v);
        en_hits[HIT_KICK]++;
        break;
    case 'S':
        sr_.amp = v;
        sr_.nz = v;
        sr_.snap = v;
        sr_.p1 = sr_.p2 = 0.0f;
        en_hits[HIT_SNARE]++;
        break;
    case 'h': case 'o':                          /* shut, open */
        hh.amp = v;
        hh.env = 0.0f;
        hh.dec = tau(c == 'o' ? k->hodec : k->hdec * (0.7f + 0.6f * v));
        en_hits[HIT_CYM]++;
        break;
    case 'r':
        cy.ping = v;
        cy.wash = fm_minf(cy.wash + v * 0.34f, 1.0f);
        en_hits[HIT_CYM]++;
        break;
    case 'c':
        cy.crash = v;
        cy.ce = 0.0f;
        en_hits[HIT_CYM]++;
        break;
    case 'F': case 'T': {
        int i = c == 'T';
        to[i].ph = 0.0f;
        to[i].f1 = i ? 112.0f : 70.0f;
        to[i].f = to[i].f1 * 1.5f;
        to[i].amp = v;
        to[i].nz = v;
        duck = fm_maxf(duck, v * 0.5f);
        en_hits[HIT_KICK]++;
        break;
    }
    case 't': tm.amp = v; break;                 /* tambourine, or the soft kit's shaker */
    default: break;
    }
}
#ifdef EN_HOST
void en_dbg_hit(int kit, int c, float v) { kit_i = kit, dirty = 1, drum_on(c, v); }
#endif
static void render_drums(uint32_t n)
{
    const kit_t *k = &KIT[kit_i];
    uint32_t j;
    float lv = mixg[3] * fade * 1.36f, w = pf(P_WIDTH);
    float kp = co.kp, kd = co.kd, ck = co.kck, sd = co.sd, snd = co.snd, i1 = co.i1, i2 = co.i2, sf = co.sf, sh = co.sh;
    float hha = co.hha, cya = co.cya, pd = co.pd, wd = co.wd, cd = co.cd, ca = co.cca, td = co.td, tf = co.tf, blp = co.blp;
    float ha = co.ha, hm = k->hmet * 0.25f, hn = 1.0f - 0.5f * k->hmet, t1 = co.t1, t2 = co.t2, tl = co.tl;
    float hhl = 0.92f - 0.16f * w, hhr = 0.92f + 0.20f * w, rl = 0.92f + 0.22f * w, rr = 0.92f - 0.18f * w, fl = 0.75f + 0.30f * w, fr = 0.75f - 0.25f * w;
    int cyon = cy.ping > 1e-4f || cy.wash > 1e-4f || cy.crash > 1e-4f, hhon = hh.amp > 1e-4f, sron = sr_.nz > 1e-4f || sr_.amp > 1e-4f;
    int kkon = kk.amp > 1e-4f, tmon = tm.amp > 1e-4f, toon = to[0].amp > 1e-4f || to[1].amp > 1e-4f;
    duck *= fm_expf(-(float)n * (1.0f / (0.16f * EN_SR)));
    if (!cyon && !hhon && !sron && !kkon && !tmon && !toon)
        return;
    for (j = 0; j < n; j++)
        tb0[j] = 0.0f, tb1[j] = noise();         /* tb0: what the kit's own top rolls off; tb1: one noise for all */
    if (kkon) {
        float ph = kk.ph, f = kk.f, amp = kk.amp, clk = kk.clk, clp = kk.clp, f1 = k->kf1;
        for (j = 0; j < n; j++) {
            f = f1 + (f - f1) * kp;
            ph = wrap1(ph + f * (1.0f / EN_SR));
            clp += (tb1[j] * clk - clp) * ck;
            tb0[j] += softclip(sn(ph) * amp * 1.35f) * 0.56f + clp * 0.40f;
            rsend[j] += clp * 0.10f * lv;
            amp *= kd;
            clk *= 0.988f;
        }
        kk.ph = ph, kk.f = f, kk.amp = amp, kk.clk = clk, kk.clp = clp;
    }
    if (toon)
        for (j = 0; j < n; j++) {
            float tt = softclip(sn(to[0].ph) * to[0].amp * 1.3f) * 0.46f, tu = softclip(sn(to[1].ph) * to[1].amp * 1.3f) * 0.42f;
            to[0].ph = wrap1(to[0].ph + to[0].f * (1.0f / EN_SR));
            to[1].ph = wrap1(to[1].ph + to[1].f * (1.0f / EN_SR));
            to[0].f = to[0].f1 + (to[0].f - to[0].f1) * 0.9991f;
            to[1].f = to[1].f1 + (to[1].f - to[1].f1) * 0.9991f;
            to[0].lp += (tb1[j] * (to[0].nz + to[1].nz) - to[0].lp) * tl;
            tt += to[0].lp * 0.30f;
            to[0].amp *= t1;
            to[1].amp *= t2;
            to[0].nz *= 0.9978f;
            to[1].nz *= 0.9978f;
            bufl[j] += (tt * fl + tu * fr) * lv;
            bufr[j] += (tt * fr + tu * fl) * lv;
            rsend[j] += (tt + tu) * 0.36f * lv;
        }
    if (sron) {
        float lo = sr_.lo, bd = sr_.bd, nzl = sr_.nz, sp = sr_.snap, amp = sr_.amp, hp = sr_.hp, p1 = sr_.p1, p2 = sr_.p2;
        float snz = k->snz, st = k->stone, rm = k->srm * lv;
        for (j = 0; j < n; j++) {
            float y;
            lo += sf * bd;
            y = tb1[j] - lo - 1.2f * bd;
            bd += sf * y;
            y = (bd * 0.95f + y * 0.16f) * (nzl + 0.6f * sp) * snz;
            hp += (y - hp) * sh;
            y = (y - hp) * 0.66f + (sn(p1) + 0.55f * sn(p2)) * amp * st;
            p1 = wrap1(p1 + i1);
            p2 = wrap1(p2 + i2);
            amp *= sd;
            nzl *= snd;
            sp *= 0.9960f;
            tb0[j] += y;
            rsend[j] += y * rm;
        }
        sr_.lo = lo, sr_.bd = bd, sr_.nz = nzl, sr_.snap = sp, sr_.amp = amp, sr_.hp = hp, sr_.p1 = p1, sr_.p2 = p2;
    }
    if (hhon) {
        uint32_t q0 = hh.ph[0], q1 = hh.ph[1], q2 = hh.ph[2], q3 = hh.ph[3];
        float h1 = hh.hp1, h2 = hh.hp2, env = hh.env, amp = hh.amp, dec = hh.dec, g = 0.40f * lv;
        for (j = 0; j < n; j++) {
            float x, h;
            q0 += MET[0], q1 += MET[1], q2 += MET[2], q3 += MET[3];
            x = tb1[j] * hn + hm * (float)((int)(q0 >> 31) + (int)(q1 >> 31) + (int)(q2 >> 31) + (int)(q3 >> 31) - 2) * 2.0f;
            h1 += (x - h1) * hha;
            x -= h1;
            h2 += (x - h2) * hha;
            env += (1.0f - env) * ha;
            h = (x - h2) * amp * env * g;
            amp *= dec;
            bufl[j] += h * hhl;
            bufr[j] += h * hhr;
            rsend[j] += h * 0.10f;
        }
        hh.ph[0] = q0, hh.ph[1] = q1, hh.ph[2] = q2, hh.ph[3] = q3;
        hh.hp1 = h1, hh.hp2 = h2, hh.env = env, hh.amp = amp;
    }
    if (cyon) {
        uint32_t q0 = cy.p[0], q1 = cy.p[1];
        float h1 = cy.hp1, h2 = cy.hp2, cl = cy.clp, ce = cy.ce, pg = cy.ping, wa = cy.wash, cr = cy.crash;
        for (j = 0; j < n; j++) {
            float x = tb1[j], r, e = cr * ce;
            h1 += (x - h1) * cya;
            x -= h1;
            h2 += (x - h2) * cya;
            x -= h2;
            cl += (x - cl) * ca;
            ce += (1.0f - ce) * 0.004f;
            r = ((psin(q0) + 0.8f * psin(q1)) * (pg * 0.022f + wa * 0.006f + e * 0.008f) + cl * (wa * 0.130f + e * 0.44f + pg * 0.100f)) * lv;
            q0 += RID[0];
            q1 += RID[1];
            pg *= pd;
            wa *= wd;
            cr *= cd;
            bufl[j] += r * rl;
            bufr[j] += r * rr;
            rsend[j] += r * 0.26f;
        }
        cy.p[0] = q0, cy.p[1] = q1;
        cy.hp1 = h1, cy.hp2 = h2, cy.clp = cl, cy.ce = ce, cy.ping = pg, cy.wash = wa, cy.crash = cr;
    }
    if (tmon)
        for (j = 0; j < n; j++) {
            float y;
            tm.lo += tf * tm.bd;
            y = tb1[j] - tm.lo - 0.9f * tm.bd;
            tm.bd += tf * y;
            y = tm.bd * tm.amp * 0.16f * lv;
            tm.amp *= td;
            bufl[j] += y * hhl;
            bufr[j] += y * hhr;
            rsend[j] += y * 0.16f;
        }
    for (j = 0; j < n; j++) {
        float y;
        dr_lp += (tb0[j] - dr_lp) * blp;
        y = dr_lp * lv;
        bufl[j] += y;
        bufr[j] += y;
    }
}

/* ------------------------------------------------------------- space --- */
#define EC_N 12288
static int16_t ec_b[2][EC_N] EN_POOL;            /* a tape echo: dotted eighths, side to side, each pass darker */
static int ec_w;
static float ec_d = 7000.0f, ec_t = 7000.0f, ec_lp[2], ec_hp[2], ec_ph;
#define ECS 16000.0f
static void render_echo(uint32_t n)
{
    uint32_t j;
    float fb = 0.34f, lp = co.ec_lp, hp = co.ec_hp, w = 0.5f + 0.5f * pf(P_WIDTH);
    ec_ph = wrap1(ec_ph + 0.33f * (float)n / HSR);
    for (j = 0; j < n; j++) {
        float rd, fr, l, r, x = hecho[j] * 0.60f, d;
        int ri, r2;
        ec_d += (ec_t - ec_d) * 0.0005f;
        d = ec_d + 3.5f * sn(ec_ph + (float)j * (0.33f / HSR));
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
        hl[j] += l * w + x;
        hr[j] += r * w + x;
        hhall[j] += (l + r) * 0.22f;
    }
}

/* the swell: what goes in comes back louder and louder over one beat and then stops, as a tape turned over does. Twelve
 * taps that grow, six a side, smeared by two diffusers each, on their way to the hall */
#define BL_N 16384
#define NTAP 12
static int16_t bl_b[BL_N] EN_POOL;
#define D0 241
#define D1 389
#define D2 277
#define D3 347
static float df_b[D0 + D1 + D2 + D3] EN_POOL;
static float *df_d[4];
static const int DF_N[4] = {D0, D1, D2, D3};
static int df_p[4], bl_w, bl_tap[NTAP];
static float bl_g[NTAP], bl_len = 14000.0f, bl_lp[2], bl_hp[2], bl_was;
static void bloom_taps(void)
{
    static const float AT[NTAP] = {0.060f, 0.125f, 0.215f, 0.290f, 0.395f, 0.470f, 0.560f, 0.655f, 0.745f, 0.825f, 0.905f, 0.985f};
    int i;
    float e = 0.0f;
    bl_was = bl_len;
    for (i = 0; i < NTAP; i++) {
        bl_tap[i] = (int)(AT[i] * bl_len);
        bl_g[i] = fm_powf(AT[i], 1.7f) * ((i >> 1) & 1 ? -1.0f : 1.0f);
        e += bl_g[i] * bl_g[i];
    }
    e = 1.0f / fm_sqrtf(e * 0.5f);
    for (i = 0; i < NTAP; i++)
        bl_g[i] *= e;
}
static inline float diffuse(int i, float in)
{
    float *d = df_d[i], v = d[df_p[i]], w = in + 0.60f * v;
    d[df_p[i]] = w;
    if (++df_p[i] >= DF_N[i])
        df_p[i] = 0;
    return v - 0.60f * w;
}
static void render_bloom(uint32_t n)
{
    uint32_t j;
    int i;
    float bl = pf(P_BLOOM), wet = 1.45f * bl, to_hall = 0.60f * bl, lp = co.bl_lp, hp = co.bl_hp, w = pf(P_WIDTH);
    float a = 0.5f + 0.5f * w, b = 0.5f - 0.5f * w;
    if (bl_len != bl_was)
        bloom_taps();
    for (j = 0; j < n; j++) {
        float l = 0.0f, r = 0.0f;
        bl_b[bl_w] = (int16_t)(fm_clampf(hswell[j], -2.0f, 2.0f) * ECS);
        for (i = 0; i < NTAP; i += 2) {
            l += (float)bl_b[(bl_w - bl_tap[i]) & (BL_N - 1)] * bl_g[i];
            r += (float)bl_b[(bl_w - bl_tap[i + 1]) & (BL_N - 1)] * bl_g[i + 1];
        }
        bl_w = (bl_w + 1) & (BL_N - 1);
        l = diffuse(1, diffuse(0, l * (1.0f / ECS)));
        r = diffuse(3, diffuse(2, r * (1.0f / ECS)));
        bl_lp[0] += (l - bl_lp[0]) * lp;
        bl_lp[1] += (r - bl_lp[1]) * lp;
        bl_hp[0] += (bl_lp[0] - bl_hp[0]) * hp;
        bl_hp[1] += (bl_lp[1] - bl_hp[1]) * hp;
        l = bl_lp[0] - bl_hp[0];
        r = bl_lp[1] - bl_hp[1];
        hl[j] += (l * a + r * b) * wet;
        hr[j] += (r * a + l * b) * wet;
        hhall[j] += (l + r) * to_hall;
    }
}

/* the hall: eight delays, a Householder mix, damped, two of them moving slowly; two diffusers before it */
#define NL 8
static const int16_t RV_N[NL] = {1049, 1187, 1361, 1543, 1753, 1987, 2179, 2411};
#define RV_TOT (1049 + 1187 + 1361 + 1543 + 1753 + 1987 + 2179 + 2411)
#define AP0 151
#define AP1 263
static float rv_buf[RV_TOT + AP0 + AP1] EN_POOL;
static float *rv_d[NL], *ap_d[2];
static const int AP_N[2] = {AP0, AP1};
static int rv_p[NL], ap_p[2];
static float rv_lp[NL], rv_g[NL], rv_hp, rv_ph;
static int rv_room = -1;
static void render_hall(uint32_t n)
{
    uint32_t j;
    int i;
    float room = pf(P_HALL), send = 0.20f + 0.85f * room, damp = 0.62f - 0.22f * room, wet = 0.20f + 0.30f * room;
    float m0, m1, dm0, dm1;
    if (rv_room != par[P_HALL]) {                /* how long it rings: 1.2 to 8 s */
        float rt = 1.2f + 6.8f * room * room;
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
        float in = hhall[j] * send, x[NL], sum = 0.0f;
        rv_hp += (in - rv_hp) * 0.055f;          /* nothing under 200 Hz goes in */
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

static float sp_r, sp_l[3], sp_q[3];
static int sp_ph;
static void render_space(uint32_t n, uint32_t m) /* the drums' and the bass's send down to half the rate; the effects; all of it back up */
{
    uint32_t j, i;
    int ph = sp_ph;
    for (j = i = 0; j < n; j++) {
        if (sp_ph)
            hhall[i++] += 0.5f * (sp_r + rsend[j]);
        else
            sp_r = rsend[j];
        sp_ph ^= 1;
    }
    if (m) {
        render_echo(m);
        render_bloom(m);
        render_hall(m);
    }
    for (j = i = 0; j < n; j++) {
        if (ph) {                                /* between two samples: a cubic through four */
            float l = hl[i], r = hr[i++];
            bufl[j] += 0.5625f * (sp_l[1] + sp_l[0]) - 0.0625f * (sp_l[2] + l);
            bufr[j] += 0.5625f * (sp_q[1] + sp_q[0]) - 0.0625f * (sp_q[2] + r);
            sp_l[2] = sp_l[1], sp_l[1] = sp_l[0], sp_l[0] = l;
            sp_q[2] = sp_q[1], sp_q[1] = sp_q[0], sp_q[0] = r;
        } else {
            bufl[j] += sp_l[1];
            bufr[j] += sp_q[1];
        }
        ph ^= 1;
    }
}

/* -------------------------------------------------------- the schedule --- */
#define NEV 128
enum { E_STRUM, E_WSTOP, E_FEED, E_CLEAN, E_SILENCE, E_TUNE, E_VOX, E_SLIDE, E_BASS, E_DRUM, E_CHORD };
typedef struct {
    int32_t wait, gate;
    float vel;
    uint16_t pcs;
    uint8_t type, used, a;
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
            e->a = 0;
            for (k = 0; k < 6; k++)
                e->note[k] = 0;
            return e;
        }
    return 0;
}
static void fire(ev_t *e)
{
    int i, k;
#ifdef EN_HOST
    static const uint8_t ROLE_OF[] = {R_WALL, R_WALL, R_WALL, R_CLEAN, R_CLEAN, R_LEAD, R_LEAD, R_LEAD, R_BASS, R_DRUM};
    if (en_dbg_only >= 0 && e->type < E_CHORD && ROLE_OF[e->type] != en_dbg_only)
        return;
#endif
    switch (e->type) {
    case E_STRUM:                                /* a: bit 0 up, bit 1 only the top four */
        w_mute = 0.0f;
        wall_strum(e->note, e->vel, e->a & 1, e->a >> 1 & 1);
        en_hits[HIT_WALL]++;
        break;
    case E_WSTOP: wall_stop(e->vel); break;
    case E_FEED:
        fbk.t = e->vel;
        if (e->note[0])
            fbk.hz = mtof((float)e->note[0]);
        break;
    case E_CLEAN:
        clean_on(e->a, e->note[0], e->vel, 0);
        en_hits[HIT_CLEAN]++;
        break;
    case E_SILENCE:                              /* the shape changes: strings that aren't in the new one are stopped */
        for (i = 0; i < NSTR; i++) {
            int keep = 0;
            for (k = 0; k < 6; k++)
                keep |= gs[i].note == e->note[k];
            if (gs[i].on && !keep)
                ks_damp(&gs[i], e->a ? 0.6f : 0.28f);
        }
        break;
    case E_TUNE:
        clean_on(0, e->note[0], e->vel, 1);
        en_hits[HIT_LEAD]++;
        break;
    case E_VOX: vox_on(e->a, e->note[0], e->vel, e->gate); break;
    case E_SLIDE: slide_on(e->a, e->note[0], e->vel, e->gate); break;
    case E_BASS: bass_on(e->note[0], e->vel, e->gate); break;
    case E_DRUM: drum_on(e->a, e->vel); break;
    case E_CHORD:
        en_chord_pcs = e->pcs;
        en_chord = e->a;
        break;
    default: break;
    }
}

static float bar_left;                           /* samples to the next bar */
static int gap_left, ring_left;                  /* the last chord's ringing, the break after: samples */
static int skipping, jump;

static void times(void)                          /* what follows the tempo: the echo, the swell, the arm */
{
    float beat = step_len * (float)beat_steps, d = step_len * 1.5f;   /* (at half the rate) */
    if (beat_steps == 6)
        d = step_len * 2.0f;
    if (d > (float)(EC_N - 64))
        d = step_len;
    ec_t = fm_minf(d, (float)(EC_N - 64));
    bl_len = fm_minf(beat * 0.5f, (float)(BL_N - 64));
    sw_len = beat * (beat_steps == 6 ? 1.0f : 2.0f);
}

#include "fuzz_band.c"

/* ------------------------------------------------------------ control --- */
static void hush(void)                           /* nothing more to come; what sounds is let go */
{
    int i;
    for (i = 0; i < NEV; i++)
        evq[i].used = 0;
    for (i = 0; i < NSTR + NTUNESTR; i++)
        if (gs[i].on)
            ks_damp(&gs[i], 0.45f);
    for (i = 0; i < 2; i++)
        if (bs[i].on)
            ks_damp(&bs[i], 0.15f);
    vx[0].gate = vx[1].gate = sl_[0].gate = sl_[1].gate = 0;
    wall_stop(0.30f);
    fbk.t = 0.0f;
}
static void quiet(void)
{
    int i, s;
    hush();
    for (i = 0; i < NALLSTR; i++) {
        gs[i].on = 0;
        gs[i].last = gs[i].dk = 0.0f;
    }
    for (i = 0; i < 2; i++) {
        bs[i].on = 0;
        bs[i].last = bs[i].dk = 0.0f;
    }
    for (i = 0; i < 2; i++)
        for (s = 0; s < WS + WKEY; s++) {
            wv[i][s].on = wv[i][s].held = 0;
            wv[i][s].amp = wv[i][s].et = 0.0f;
            wv[i][s].wait = wv[i][s].mute = 0;
        }
    fbk.amp = 0.0f;
    for (i = 0; i < 3; i++) {
        vx[i].on = 0;
        vx[i].env = 0.0f;
    }
    sl_[0].on = sl_[1].on = 0;
    sl_[0].env = sl_[1].env = 0.0f;
    kk.amp = kk.clk = sr_.amp = sr_.nz = sr_.snap = hh.amp = 0.0f;
    cy.ping = cy.wash = cy.crash = tm.amp = to[0].amp = to[1].amp = to[0].nz = to[1].nz = duck = 0.0f;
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
static void key_note(int note, int vel)          /* the keys: the clean guitar, the fuzz, or the voice */
{
    int i, b = NSTR + NTUNESTR;
    float v = 0.35f + 0.55f * (float)vel * (1.0f / 127.0f);
    if (vel <= 0) {
        for (i = NSTR + NTUNESTR; i < NALLSTR; i++)
            if (gs[i].on && gs[i].note == note)
                ks_damp(&gs[i], 0.5f);
        for (i = WS; i < WS + WKEY; i++)
            if (wv[0][i].held == note) {
                wv[0][i].et = wv[1][i].et = 0.0f;
                wv[0][i].held = wv[1][i].held = 0;
            }
        if (vx[2].on && (int)(vx[2].tgt + 0.5f) == note)
            vx[2].gate = 0;
        return;
    }
    if (par[P_KEYS] == KEYS_FUZZ) {
        w_levt = fm_maxf(w_levt, 0.55f);
        wall_key(note, v);
        return;
    }
    if (par[P_KEYS] == KEYS_VOICE) {
        vox_on(2, note, v, 0x7FFFFFF);
        return;
    }
    while (note < 40)
        note += 12;
    for (i = NSTR + NTUNESTR; i < NALLSTR; i++) { /* the same string again, or the quieter */
        if (gs[i].on && gs[i].note == note) {
            b = i;
            break;
        }
        if ((gs[i].on ? gs[i].lvl : 0.0f) < (gs[b].on ? gs[b].lvl : 0.0f))
            b = i;
    }
    clean_on(b, note, v, 0);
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
                if (a == P_TONE) {
                    tonek = fm_exp2f((pf(P_TONE) - 0.5f) * 1.5f);
                    dirty = 1;
                }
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
    p = df_b;
    for (i = 0; i < 4; i++) {
        df_d[i] = p;
        p += DF_N[i];
        df_p[i] = 0;
    }
    for (i = 0; i < NA(df_b); i++)
        df_b[i] = 0.0f;
    for (i = 0; i < EC_N; i++)
        ec_b[0][i] = ec_b[1][i] = 0;
    for (i = 0; i < BL_N; i++)
        bl_b[i] = 0;
    for (i = 0; i < CB_N; i++)
        ch_b[i] = 0.0f;
    for (i = 0; i < CW_N; i++)
        cw_b[0][i] = cw_b[1][i] = 0.0f;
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
    style_i = 0;
    skipping = jump = 0;
    fade = fade_t = 1.0f;
    gap_left = ring_left = 0;
    en_track_no = 0;
    en_tracks_played = 0;
    en_notes_played = 0;
    en_hold_on = 0;
    last_song = -1;
    new_song();
    bar_left = EN_SR * 0.25f;
}

/* -------------------------------------------------------------- render --- */
static void coefs(void)
{
    const kit_t *k = &KIT[kit_i];
    float tk = tonek;
    dirty = 0;
    co.ek07 = 1.0f - htau(0.0007f);
    co.ek12 = 1.0f - tau(0.0012f);
    co.w_hp = honepole(95.0f);
    co.w_c = honepole(3600.0f * tk);
    co.w_dc = honepole(70.0f);
    {                                            /* (a trapezoidal filter: shut at the top whatever Tone says) */
        float g = fm_tanf(FM_PI * fm_minf(3300.0f * tk, 5400.0f) / HSR), q_ = 1.0f / (1.0f + g * (g + 0.95f));
        co.w_f1 = q_;
        co.w_f2 = g * q_;
        co.w_f3 = g * g * q_;
    }
    co.w_hp2 = honepole(115.0f);
    co.ch_hp = honepole(140.0f);
    co.ch_a = honepole(4600.0f * tk);
    co.ch_b = honepole(7000.0f * tk);
    co.ch_pr = honepole(1700.0f);
    co.ba_hp = onepole(32.0f);
    co.ba_a = onepole(1100.0f * (0.6f + 0.4f * tk));
    co.ba_b = onepole(2400.0f * tk);
    co.kp = tau(k->kpd);
    co.kd = tau(k->kdec);
    co.kck = onepole(2600.0f);
    co.sd = tau(k->sdec);
    co.snd = tau(k->sndec);
    co.i1 = k->sf / EN_SR;
    co.i2 = k->sf * 1.72f / EN_SR;
    co.sf = 2.0f * fm_sinf(FM_PI * k->sbp / EN_SR);
    co.sh = onepole(420.0f);
    co.hha = onepole(5600.0f);
    co.cya = onepole(3200.0f);
    co.pd = tau(0.20f);
    co.wd = tau(0.80f);
    co.cd = tau(1.15f);
    co.cca = onepole(7500.0f * fm_minf(tk, 1.3f));
    co.td = tau(kit_i == KT_SOFT ? 0.030f : 0.050f);
    co.tf = 2.0f * fm_sinf(FM_PI * 6200.0f / EN_SR);
    co.blp = onepole(k->top * fm_minf(tk, 1.3f));
    co.ha = 1.0f - tau(0.0008f);
    co.t1 = tau(0.20f);
    co.t2 = tau(0.15f);
    co.tl = onepole(900.0f);
    co.ec_lp = honepole(2800.0f * fm_sqrtf(tk));
    co.ec_hp = honepole(300.0f);
    co.bl_lp = honepole(2800.0f * fm_sqrtf(tk));
    co.bl_hp = honepole(210.0f);
    co.lv_rel = tau(0.5f);
    co.lv_att = 1.0f - tau(0.003f);
    co.hp_a = onepole(24.0f);
    co.ta = onepole(fm_clampf(14500.0f * tk, 4000.0f, 19500.0f));
}

static float hp_l, hp_r, lev, ms_l, ms_r;
static float vu_acc_l, vu_acc_r;
static uint32_t vu_n;

static void render_bus(int32_t *out, uint32_t n, float gain)
{
    uint32_t j;
    float lv_rel = co.lv_rel, lv_att = co.lv_att, hp_a = co.hp_a, ta = co.ta;
    for (j = 0; j < n; j++) {
        float l = bufl[j], r = bufr[j], x, vol;
        fade = fade < fade_t ? fm_minf(fade + fade_rate, fade_t) : fm_maxf(fade - fade_rate, fade_t);
        hp_l += (l - hp_l) * hp_a;
        hp_r += (r - hp_r) * hp_a;
        l = softclip((l - hp_l) * 1.15f) * 0.90f;
        r = softclip((r - hp_r) * 1.15f) * 0.90f;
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
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 1.5f * 0.37f;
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
                    gap_left = (int)(EN_SR * (1.6f + 1.2f * frand()));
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
        if (en_playing && en_phase != PH_GAP)    /* the song's time: held while resting */
            en_track_ms = en_now_ms - pstart;
        else
            pstart = en_now_ms - en_track_ms;
        for (i = 0; i < 4; i++) {
            float t = en_mix_gain(par[P_FUZZ + i]);
            mixg[i] += (t - mixg[i]) * fm_minf((float)k * (1.0f / 900.0f), 1.0f);
            if (t == 0.0f && mixg[i] < 1e-4f)
                mixg[i] = 0.0f;
        }
        h = (k + (uint32_t)sp_ph) >> 1;          /* (the samples at half the rate in this chunk) */
        for (j = 0; j < k; j++)
            bufl[j] = bufr[j] = rsend[j] = 0.0f;
        for (j = 0; j < h; j++)
            hl[j] = hr[j] = hecho[j] = hhall[j] = hswell[j] = 0.0f;
#ifdef EN_HOST
        if (en_dbg_fast) {
            fade = fade < fade_t ? fm_minf(fade + fade_rate * (float)k, fade_t) : fm_maxf(fade - fade_rate * (float)k, fade_t);
            out += 2 * k;
            n -= k;
            continue;
        }
#endif
        render_drums(k);
        render_bass(k);
        if (h) {
            render_wall(h);
            render_vox(h);
            render_clean(h);
            render_slide(h);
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
