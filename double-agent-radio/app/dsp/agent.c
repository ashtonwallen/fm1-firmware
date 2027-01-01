/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * DOUBLE AGENT RADIO: ashtonwallen, 2027 */
/* The instrument (agent.h). One compilation unit, -O2: this file (the parameters, the voices, the spring, the echo and
 * the hall, the render), the written themes (agent_tunes.c), the presets (agent_presets.c) and the arranger
 * (agent_band.c). The command queue and the render's shape are AMB-1's; the strings, the echo, the hall, the schedule
 * and the bus began as SLOW FUZZ's, the guitar and the string section as HIGH NOON RADIO's, the vibraphone and the
 * bongos as SPACE-AGE LOUNGE's, the ride cymbal as JAZZ TRIO's. */
#include "agent.h"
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
    {"Tempo", 70, 130, 100}, {"Players", 0, 4, 4},     {"Tremolo", 0, 100, 40}, {"Spring", 0, 100, 45},
    {"Tone", 0, 100, 50},    {"Echo", 0, 100, 25},   {"Hall", 0, 100, 45},    {"Age", 0, 100, 20},
    {"Width", 0, 100, 65},   {"Length", 0, 4, 1},    {"Key sound", 0, KEYS_N - 1, 0},
    {"Lead", MIX_OFF, 6, 0}, {"Keys", MIX_OFF, 6, 0}, {"Band", MIX_OFF, 6, 0}, {"Rhythm", MIX_OFF, 6, 0},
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
    static const char *const KEYS[KEYS_N] = {"Guitar", "Vibraphone", "Cimbalom", "Harpsichord", "Alto flute"};
    static const char *const PLAYERS[5] = {"Two", "Few", "Half", "Most", "All"};
    if (i == P_LENGTH) {
        put_s(put_u(buf, LEN_MIN[v < 0 ? 0 : v > 4 ? 4 : v]), " min");
    } else if (i == P_KEYS) {
        put_s(buf, KEYS[v < 0 ? 0 : v >= KEYS_N ? KEYS_N - 1 : v]);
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

static const char *const SECTION_NAME[S_N] = {"Intro", "Theme", "Middle", "Riff", "Solo", "Everyone", "Last time", "End", "Gap"};
const char *en_section_name(int s) { return SECTION_NAME[(unsigned)s < S_N ? s : 0]; }
static const char *const WHO_NAME[W_N] = {"", "Low guitar", "Alto flute", "Vibraphone", "Cimbalom", "Harpsichord", "Muted trumpet", "Strings", "Low brass"};
const char *en_who_name(int w) { return WHO_NAME[(unsigned)w < W_N ? w : 0]; }

#include "agent_tunes.c"
int en_nsongs(void) { return SONG_N; }
const char *en_title(int s) { return SONGS[(unsigned)s < (unsigned)SONG_N ? s : 0].name; }

/* ------------------------------------------------------------ presets --- */
/* the user's nine (Tempo Players Tremolo Spring, Tone Echo Hall Age, Width) and the preset's own: its tunes and plans (XX
 * ends a list), who takes the tune first, second and when everybody plays, the keyboards behind the theme and behind
 * the middle part, its colours on the screen, and a trim (tenths of a dB) that evens the presets out */
#define XX 255
enum { KI_CIM, KI_HPS, KI_VIB, KI_N };
typedef struct {
    const char *name;
    int16_t v[P_NSTYLE];
    uint8_t song[6], plan[4], cast[3], keys[2];
    uint8_t look;
    int8_t trim;
} style_t;
#include "agent_presets.c"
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
volatile uint8_t en_playing, en_phase, en_hold_on, en_song, en_kind, en_key, en_minor, en_bpm = 100, en_beats_bar = 4, en_section;
volatile uint8_t en_nsc, en_sc, en_sckind[EN_MAXSC], en_sclen[EN_MAXSC], en_scforce[EN_MAXSC], en_hits[NHITS], en_who;
volatile uint16_t en_pos, en_chord_pcs;
volatile uint32_t en_track_no, en_seed_base = 0x44415231u, en_track_ms, en_track_len_ms, en_beats, en_phrase;
volatile float en_lead_pitch = 69.0f, en_lead_amp, en_brass, en_strings, en_phrase_pos;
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
enum { MX_LEAD, MX_KEYS, MX_BAND, MX_RHY };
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
enum { WV_BOW, WV_TP0, WV_TP1, WV_TP2, WV_TP3, WV_TB0, WV_TB1, WV_TB2, WV_TB3, WV_N };
#define WN 512
#define WB 4
static float WT[WV_N][WB][WN + 1] EN_POOL;
static const uint8_t WB_H[WB] = {48, 26, 13, 7};
static float wave_amp(int w, int n, float f0)    /* harmonic n's level; f0: about where the table is played (Hz) */
{
    float x = (float)n, hz = x * f0, a, r;
    if (w == WV_BOW) {                           /* a bowed string and its box: a saw with bumps, soft above 3 kHz */
        a = 1.0f / x;
        r = (hz - 480.0f) * (1.0f / 260.0f);
        a *= 1.0f + 0.5f * fm_expf(-r * r);
        r = (hz - 2600.0f) * (1.0f / 900.0f);
        a *= 1.0f + 0.9f * fm_expf(-r * r);
        r = hz * (1.0f / 4200.0f);
        return a / (1.0f + r * r);
    } else {                                     /* brass, soft to loud: the bell lets the highs out, the lips' push decides how
                                                  * far up they go. A trumpet, a trombone */
        static const float FC[2][4] = {{700.0f, 1250.0f, 2100.0f, 3400.0f}, {330.0f, 720.0f, 1450.0f, 2700.0f}};
        int tb = w >= WV_TB0, l = w - (tb ? WV_TB0 : WV_TP0);
        float lo = hz * (tb ? 1.0f / 520.0f : 1.0f / 1150.0f);
        a = lo < 1.0f ? fm_powf(lo, 0.55f) : 1.0f;
        r = hz / FC[tb][l];
        r *= r;
        return a / fm_sqrtf(1.0f + r * r * r);
    }
}
static void waves_init(void)
{
    static float acc[WN];
    int w, b, n, i;
    for (w = 0; w < WV_N; w++)
        for (b = 0; b < WB; b++) {
            float e = 0.0f, k, f0 = (w >= WV_TB0 ? 92.0f : 131.0f) * (float)(1 << b);
            for (i = 0; i < WN; i++)
                acc[i] = 0.0f;
            for (n = 1; n <= WB_H[b]; n++) {
                float a = wave_amp(w, n, f0) * (1.0f - 0.30f * (float)n / (float)WB_H[b]);   /* (a softer edge) */
                int ofs = w >= WV_TP0 ? (n * n * 7) & (SN - 1) : (n * n * 23) & (SN - 1);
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
static int bband(float note) { return note < 48.0f ? 0 : note < 60.0f ? 1 : note < 72.0f ? 2 : 3; }   /* (the trombones' tables) */
INL float wti(const float *t, uint32_t ph)
{
    uint32_t i = ph >> 23;
    float a = t[i];
    return a + (t[i + 1] - a) * ((float)(int32_t)(ph & 0x7FFFFFu) * (1.0f / 8388608.0f));
}

/* filter settings that only follow the knobs: worked out when one of those changes (coefs) */
static struct {
    float ek, ekh;
    float tw_hp, tw_f, tw_lp, ba_lp, ba_hp, ba_f;
    float ci_hp, ci_b1, ci_b2, ci_lp, hp_hp, hp_b1, hp_b2, hp_lp, vb_lp;
    float st_lp, st_hp, fl_air, fl_ahp, mt_hp, mt_f1, mt_f2, mt_lp, br_f1, br_f2, br_lp, br_hp;
    uint32_t i1, i2, ri[6], rb1, rb2;
    float kp, kd, kck, sd, snd, sf, sh, blp, cyh, cyl, rh, rl, rw, rp, rbd;
    float ec_lp, ec_hp, sp_lp, pr, lv_rel, lv_att, hp_a, ta;
} co;
static int dirty = 1;

#define BLK 256
#define SUB 16                                   /* (at half the rate) */
#define HB (BLK / 2 + 1)
static float bufl[BLK], bufr[BLK], rsend[BLK], tbn[BLK], tbd[BLK];
static float hl[HB], hr[HB], hecho[HB], hhall[HB], hspring[HB], tb0[HB], tb1[HB], tb2[HB];   /* half the rate: out, and into each effect */

/* ------------------------------------------------------------ strings --- */
/* a string: a delay line a period long tuned by an allpass, a two-tap loss filter, started by a pick, a quill or a
 * hammer; heard partway along (a comb: a guitar's pickup) or at the bridge */
#define KG_N 512
#define KB_N 1024
typedef struct {
    float *buf;
    int m;                                       /* its length - 1 (a power of two) */
    int w, k, mp;                                /* the write place; the period's whole samples; the pickup's */
    float c, b, g, prev, s1, ay;                 /* tuning, loss, decay, state */
    float env, last, dk, pg;                     /* the attack; the last output; what is left of a cut note; how much pickup */
    float td;                                    /* a hammer on a string that still rings: how much of it that stops */
    float lvl, note, wire;                       /* wire: a metal string struck or plucked clean: how fast its top goes (each second's, not each turn's) */
    int32_t gate;
    uint8_t on;
} ks_t;
#define NALLSTR 8                                /* the electric guitar: a tune's two, a second line's, the keys' three, its riffs' two */
enum { KS_TW = 0, KS_KY = 3, KS_RF = 6 };
static float kg_buf[NALLSTR][KG_N] EN_POOL;
static float kb_buf[2][KB_N] EN_POOL;
static ks_t gs[NALLSTR], bs[2];
static int bs_cur, tw_cur, rf_cur;

static float ks_tune(ks_t *v, float note, float bright, float t60)   /* the loop for a note; its period */
{
    float f0 = mtof(note), per = HSR / f0, d;
    v->b = v->wire > 0.0f ? fm_clampf(v->wire / f0, 0.003f, 0.050f) : 0.055f - 0.043f * bright;
    d = per - v->b;
    v->k = (int)(d - 0.5f);
    if (v->k > v->m - 1)
        v->k = v->m - 1;
    d -= (float)v->k;
    v->c = (1.0f - d) / (1.0f + d);
    v->g = fm_expf(-6.9078f / (t60 * f0));
    v->note = note;
    return per;
}
/* edge: 0 a displacement (round), 1 as a pickup hears it, its speed (bright) */
static void ks_pluck(ks_t *v, float note, float vel, int32_t gate, float bright, float t60, float pick, float pickup, float edge, float scrape)
{
    float per, a, lp = 0.0f, mean = 0.0f, rq = 1.0f / pick, rp = 1.0f / (1.0f - pick), e1 = 1.0f - edge, e2 = -edge * pick * rp;
    float rper;
    int n, len, M = v->m;
    v->dk = v->on ? v->last : 0.0f;              /* the note it cuts off: let down over a few milliseconds */
    per = ks_tune(v, note, bright, t60);
    rper = 1.0f / per;
    v->prev = v->s1 = v->ay = v->td = 0.0f;
    v->pg = pickup > 0.0f ? 1.0f : 0.0f;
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
    v->on = 1;
    v->lvl = vel;
}
/* a small hammer: two short pushes set off both ways from where it lands. On the same string again, they are added to
 * what still rings */
static void ks_hammer(ks_t *v, float note, float vel, float bright, float t60, float pos, float wid)
{
    int same = v->on && fm_fabsf(v->note - note) < 0.3f, n, len, M = v->m, s, W;
    float per, a;
    if (!same) {
        v->dk = v->on ? v->last : 0.0f;
        v->prev = v->s1 = v->ay = v->td = 0.0f;
        v->env = 0.0f;
        v->lvl = 0.0f;
    } else {
        v->td = 0.16f;
    }
    per = ks_tune(v, note, bright, t60);
    len = (int)per + 1;
    if (!same)
        for (n = 0; n < len; n++)
            v->buf[(v->w - 1 - n) & M] = 0.0f;
    v->pg = 0.0f;
    v->mp = 1;
    W = (int)wid;
    W = W < 3 ? 3 : W > len / 2 ? len / 2 : W;
    a = vel * fm_sqrtf(per * (1.0f / 90.0f)) * fm_sqrtf(8.0f / (float)W);
    for (s = 0; s < 2; s++) {
        int c0 = (int)(per * (s ? 1.0f - 0.5f * pos : 0.5f * pos)) - W / 2;
        for (n = 0; n <= W; n++) {
            float x = (0.5f - 0.5f * fm_cosf(FM_TWO_PI * ((float)n + 0.5f) / (float)(W + 1))) * (s ? -a : a);
            int i = c0 + n;
            i = i < 0 ? i + len : i >= len ? i - len : i;
            v->buf[(v->w - 1 - i) & M] += x;
        }
    }
    v->gate = 0;
    v->on = 1;
    v->lvl = v->lvl > vel ? v->lvl : vel;
}
static void ks_damp(ks_t *v, float sec) { v->g = fm_minf(v->g, fm_expf(-6.9078f / (sec * mtof(v->note)))); }

/* a string's n samples added to out */
static void ks_run(ks_t *v, float *out, uint32_t n, float ek, float rel)
{
    float *buf = v->buf, c = v->c, b = v->b, b1 = 1.0f - b, g = v->g, prev = v->prev, s1 = v->s1, ay = v->ay, env = v->env;
    float dk = v->dk, peak = 0.0f, y = 0.0f, pg = v->pg;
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
    if (v->td > 0.002f) {                        /* (the hammer's touch, over about a period) */
        float x = (float)n / (float)(k + 1);
        g *= 1.0f - v->td * (x < 1.0f ? 1.0f : 1.0f / x);
        v->td *= x < 1.0f ? 1.0f - 0.5f * x : 0.3f;
    }
    b *= g, b1 *= g;
    for (j = 0; j < n; j++) {
        float s = buf[(w - k) & M], ax = c * (s - ay) + s1, o = b1 * ax + b * prev;
        s1 = s;
        prev = ay = ax;
        buf[w] = o;
        o -= buf[(w - mp) & M] * pg;
        w = (w + 1) & M;
        env += (1.0f - env) * ek;
        dk *= 0.985f;
        y = o * env + dk;
        out[j] += y;
        o = fm_fabsf(o);
        peak = o > peak ? o : peak;
    }
    v->w = w, v->prev = prev, v->s1 = s1, v->ay = ay, v->env = env, v->dk = fm_fabsf(dk) < 1e-6f ? 0.0f : dk, v->last = y;
    v->lvl = peak > v->lvl * 0.7f ? peak : v->lvl * 0.7f;
    if (v->lvl < 8e-4f && fm_fabsf(dk) < 2e-4f) {
        v->on = 0;
        v->last = v->dk = 0.0f;
    }
}

/* ------------------------------------------------- the electric guitar --- */
/* the twang: heavy strings low on a baritone neck, picked close to the bridge, a small amp just starting to push, its
 * tremolo, and the arm: a held note is rocked slowly. The bends are made in a short delay after the amp */
typedef struct {
    float hp, s1, s2, lp, vph, held, bend, bdt, dl;
    float b[256];
    int w;
    uint8_t idle;
} amp_t;
static amp_t am[2];                              /* the tunes' amp, the riffs' */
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
            if (gs[KS_KY + k].on && (int)(gs[KS_KY + k].note + 0.5f) == note)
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
            am[0].bdt = 30.0f;
    }
    /* (gates are counted at half the rate) */
    ks_pluck(v, n, vel, gate >> 1, 0.82f + 0.13f * vel, 10.0f - 4.0f * hi, 0.075f + 0.05f * hi, 0.135f + 0.06f * hi, 0.60f, 0.14f);
    en_hits[fig ? HIT_RIFF : HIT_LEAD]++;
    en_notes_played++;
}
static void twang_off(int note)
{
    int k;
    for (k = 0; k < 3; k++)
        if (gs[KS_KY + k].on && (int)(gs[KS_KY + k].note + 0.5f) == note)
            ks_damp(&gs[KS_KY + k], 0.25f);
}
static void render_twang(int i, uint32_t n)
{
    amp_t *a = &am[i];
    int k, k0 = i ? KS_RF : KS_TW, k1 = i ? KS_RF + 2 : KS_KY + 3, any = 0;
    uint32_t j0, j;
    float lv = (i ? 0.92f * mixg[MX_RHY] : 1.18f * mixg[MX_LEAD]) * fade, dep = pf(P_TREM) * (i ? 0.45f : 0.72f), w = pf(P_WIDTH), peak = 0.0f;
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
        en_lead_pitch = gs[KS_TW + tw_cur].note;
        en_lead_amp += (fm_minf(peak * 4.0f, 1.0f) - en_lead_amp) * 0.3f;
    }
}

/* ----------------------------------------------- cimbalom and harpsichord --- */
/* eight keys, two strings each. The cimbalom: a course of strings a hair apart, struck near their end by two small
 * hammers, left to ring; a long note is kept going by striking it fourteen times a second, as its players do. The
 * harpsichord: a quill plucks one string close to the nut, and for a tune a second one an octave up; the key's weight
 * hardly matters, and a damper falls on the string as the key is let go */
#define NKP 8
enum { KB_KEYS, KB_LEAD };                       /* behind the tune, or the tune (and the player's own keys) */
static struct {
    ks_t s[2];
    int32_t gate;
    uint8_t inst, bus, note;
} kp[NKP];
static float kp_buf[NKP * 2][KG_N] EN_POOL;
#define NTRM 3                                   /* long notes struck over and over: the tune's, its second line's, a chord behind it */
static struct {
    int32_t left, next;
    float vel, t, len;
    uint8_t note[4], n, i, bus;
} trm[NTRM];
static struct {
    float hp, a1, a2, b1, b2, l1;
} kf[2];                                         /* the two boxes */
static float jk, jk_s1, jk_s2;                   /* the harpsichord's dampers landing */

static int kp_on(int i) { return kp[i].s[0].on | kp[i].s[1].on; }
static int kp_take(int inst, int bus, int note)  /* the same key again, or a free one, or the faintest */
{
    int i, b = 0;
    float low = 1e9f;
    for (i = 0; i < NKP; i++)
        if (kp_on(i) && kp[i].inst == inst && kp[i].bus == bus && kp[i].note == note)
            return i;
    for (i = 0; i < NKP; i++) {
        float l = kp_on(i) ? kp[i].s[0].lvl + (kp[i].bus == KB_LEAD ? 0.5f : 0.0f) : -1.0f;
        if (l < low)
            low = l, b = i;
    }
    return b;
}
static void cim_on(int bus, int note, float vel, int32_t gate)
{
    int i = kp_take(KI_CIM, bus, note), k;
    float t60 = 6.2f * fm_exp2f(-((float)note - 45.0f) * (1.0f / 27.0f)), wid = HSR * 0.00062f * (1.45f - 0.85f * vel);
    for (k = 0; k < 2; k++) {
        kp[i].s[k].wire = 8.5f - 2.5f * vel;
        ks_hammer(&kp[i].s[k], (float)note + (k ? 0.021f : -0.017f), vel * (k ? 0.92f : 1.0f), 0.70f + 0.24f * vel, t60, k ? 0.128f : 0.112f, wid);
    }
    kp[i].inst = KI_CIM, kp[i].bus = (uint8_t)bus, kp[i].note = (uint8_t)note;
    kp[i].gate = gate >> 1;
}
static void hps_on(int bus, int note, float vel, int32_t gate)
{
    int i = kp_take(KI_HPS, bus, note);
    float t60 = 7.0f * fm_exp2f(-((float)note - 41.0f) * (1.0f / 30.0f)), v = 0.62f + 0.34f * vel;   /* (the quill's own strength) */
    kp[i].s[0].wire = kp[i].s[1].wire = 5.5f;
    ks_pluck(&kp[i].s[0], (float)note, v, 0, 0.93f, t60, 0.120f, 0.0f, 1.0f, 0.10f);
    if (bus == KB_LEAD && note < 92)             /* the octave stop */
        ks_pluck(&kp[i].s[1], (float)note + 12.02f, v * 0.42f, 0, 0.95f, t60 * 0.6f, 0.150f, 0.0f, 1.0f, 0.08f);
    else if (kp[i].s[1].on)
        ks_damp(&kp[i].s[1], 0.05f);
    kp[i].inst = KI_HPS, kp[i].bus = (uint8_t)bus, kp[i].note = (uint8_t)note;
    kp[i].gate = gate >> 1;
}
static void kp_damp(int i)
{
    float sec = kp[i].inst == KI_CIM ? 0.34f : 0.075f;
    int k;
    kp[i].gate = 0;
    for (k = 0; k < 2; k++)
        if (kp[i].s[k].on)
            ks_damp(&kp[i].s[k], sec);
    if (kp[i].inst == KI_HPS)
        jk = fm_minf(jk + 0.035f, 0.07f);
}
static void trem_on(int t, int bus, const uint8_t *note, int n, float vel, int32_t gate)
{
    int k;
    for (k = 0; k < n; k++)
        trm[t].note[k] = note[k];
    trm[t].n = (uint8_t)n, trm[t].i = 0, trm[t].bus = (uint8_t)bus;
    trm[t].vel = vel, trm[t].t = 0.0f;
    trm[t].left = gate >> 1;
    trm[t].len = (float)trm[t].left * (1.0f / HSR);
    trm[t].next = 0;
}
static void trem_step(int t, int32_t m)          /* the hammers' turn */
{
    float x, v;
    if (trm[t].left <= 0)
        return;
    trm[t].left -= m;
    trm[t].next -= m;
    if (trm[t].next > 0 || trm[t].left <= 0)
        return;
    x = fm_minf(trm[t].t / fm_maxf(trm[t].len, 0.1f), 1.0f);
    v = trm[t].bus == KB_LEAD ? 0.56f + 0.40f * fm_sinf(FM_PI * (0.10f + 0.80f * x)) : 0.55f + 0.45f * x;   /* each long note swells */
    if (trm[t].t == 0.0f)
        v = 1.0f;
    cim_on(trm[t].bus, trm[t].note[trm[t].i % trm[t].n], trm[t].vel * v * (trm[t].i & 1 ? 0.90f : 1.0f), 0);
    trm[t].i++;
    trm[t].next += (int32_t)(0.071f * HSR);
    trm[t].t += 0.071f;
}

/* ---------------------------------------------------------- the vibraphone --- */
/* a bar tuned to ring at one, four and ten times its note, the high ones gone at once; a soft mallet; fans turning in
 * the tubes underneath; the pedal lets it ring until the harmony moves */
#define NVB 9
#define VM 3
static struct {
    float c[VM], r2[VM], y1[VM], y2[VM], g[VM], imp, lvl, pan;
    int32_t gate;
    uint8_t on, bus, note;
} vb[NVB];
static float vb_ph;
static void vb_mode(int i, int k, float hz, float t60, float a)
{
    float w = FM_TWO_PI * hz / HSR, r = fm_expf(-6.9078f / (t60 * HSR));
    if (hz > 9000.0f)
        a = 0.0f, w = 1.0f;
    vb[i].c[k] = 2.0f * r * fm_cosf(w);
    vb[i].r2[k] = r * r;
    vb[i].g[k] = a * fm_sinf(w);
}
static void vib_set(int i, float vel, float damp)   /* damp: 1 ringing, less: the felt is on it */
{
    static const float R[VM] = {1.0f, 3.98f, 9.9f}, A[VM] = {1.0f, 0.34f, 0.11f}, T[VM] = {1.0f, 0.24f, 0.07f};
    float f = mtof((float)vb[i].note), t60 = 7.5f * fm_exp2f(-((float)vb[i].note - 53.0f) * (1.0f / 22.0f));
    int k;
    for (k = 0; k < VM; k++)
        vb_mode(i, k, f * R[k], fm_minf(t60 * T[k], 9.0f * damp), A[k] * vel * (k ? 0.25f + 0.95f * vel : 1.0f));
}
static void vib_on(int bus, int note, float vel, int32_t gate)
{
    int i, b = 0;
    float low = 1e9f;
    for (i = 0; i < NVB; i++) {
        float l = !vb[i].on ? -1.0f : vb[i].note == note && vb[i].bus == bus ? -2.0f : vb[i].lvl + (vb[i].bus == KB_LEAD ? 0.3f : 0.0f);
        if (l < low)
            low = l, b = i;
    }
    if (vb[b].on && vb[b].note != note)
        for (i = 0; i < VM; i++)
            vb[b].y1[i] *= 0.1f, vb[b].y2[i] *= 0.1f;
    vb[b].note = (uint8_t)note, vb[b].bus = (uint8_t)bus;
    vib_set(b, vel, 1.0f);
    vb[b].imp = 1.0f;
    vb[b].on = 1;
    vb[b].gate = gate >> 1;
    vb[b].lvl = vel;
    vb[b].pan = fm_clampf(((float)note - 66.0f) * (1.0f / 30.0f), -0.6f, 0.6f);   /* low on the left, as they stand */
}
static void key_on(int inst, int bus, int note, float vel, int32_t gate)
{
    if (inst == KI_CIM)
        cim_on(bus, note, vel, gate);
    else if (inst == KI_HPS)
        hps_on(bus, note, vel, gate);
    else
        vib_on(bus, note, vel, gate);
    en_hits[bus == KB_LEAD ? HIT_LEAD : HIT_KEYS]++;
    en_notes_played++;
}
static void key_off(int bus, int note, int all)  /* (all: every key not in the chord given by a mask) */
{
    int i;
    for (i = 0; i < NKP; i++)
        if (kp_on(i) && kp[i].bus == bus && (all ? !(note >> (kp[i].note % 12) & 1) : kp[i].note == note))
            kp_damp(i);
    for (i = 0; i < NVB; i++)
        if (vb[i].on && vb[i].bus == bus && (all ? !(note >> (vb[i].note % 12) & 1) : vb[i].note == note))
            vib_set(i, 0.0f, all ? 0.045f : 0.030f), vb[i].gate = 0;
}

static void lead_level(float peak)               /* (for the screen) */
{
    en_lead_amp += (fm_minf(peak * 4.0f, 1.0f) - en_lead_amp) * 0.3f;
}
static void render_keys(uint32_t n)
{
    int i, k, t, any[2] = {0, 0};
    uint32_t j0, j;
    float w = pf(P_WIDTH), lk = mixg[MX_KEYS] * fade, ll = mixg[MX_LEAD] * fade;
    for (i = 0; i < NKP; i++)
        if (kp_on(i) && kp[i].inst < 2)
            any[kp[i].inst] = 1;
    for (t = 0; t < NTRM; t++)
        any[KI_CIM] |= trm[t].left > 0;
    for (k = 0; k < 2; k++) {
        float gl, gr, hp, f1, f2, lp, peak = 0.0f, gk, gd;
        float hps = k == KI_HPS ? 1.0f : 0.0f;
        if (!any[k] && fm_fabsf(kf[k].a1) + fm_fabsf(kf[k].b1) < 1e-5f && (!k || jk < 1e-4f))
            continue;
        for (j = 0; j < n; j++)
            tb0[j] = tb1[j] = 0.0f;
        for (j0 = 0; j0 < n;) {
            uint32_t m = n - j0;
            if (!k)
                for (t = 0; t < NTRM; t++)
                    if (trm[t].left > 0 && trm[t].next < (int32_t)m)
                        m = trm[t].next > 1 ? (uint32_t)trm[t].next : 1u;
            for (i = 0; i < NKP; i++) {
                float *o = (kp[i].bus == KB_LEAD ? tb1 : tb0) + j0;
                if (kp[i].inst != k || !kp_on(i))
                    continue;
                if (kp[i].gate > 0 && (kp[i].gate -= (int32_t)m) <= 0)
                    kp_damp(i);
                ks_run(&kp[i].s[0], o, m, k ? co.ekh : co.ek, 0.1f);
                ks_run(&kp[i].s[1], o, m, k ? co.ekh : co.ek, 0.1f);
            }
            if (!k)
                for (t = 0; t < NTRM; t++)
                    trem_step(t, (int32_t)m);
            j0 += m;
        }
        gk = lk * (k ? 0.35f : 0.48f), gd = ll * (k ? 0.74f : 0.88f);
        gl = 1.0f + (k ? -0.42f : 0.36f) * w, gr = 1.0f - (k ? -0.42f : 0.36f) * w;
        hp = k ? co.hp_hp : co.ci_hp, f1 = k ? co.hp_b1 : co.ci_b1, f2 = k ? co.hp_b2 : co.ci_b2, lp = k ? co.hp_lp : co.ci_lp;
        for (j = 0; j < n; j++) {
            float u = tb1[j] * gd, x = tb0[j] * gk + u, y, h, c;
            if (k) {                             /* (the dampers' small clatter) */
                h = noise() * jk - jk_s1 - 0.7f * jk_s2;
                jk_s1 += 0.45f * jk_s2;
                jk_s2 += 0.45f * h;
                x += jk_s2 * (gk + gd) * 0.5f;
                jk *= 0.990f;
            }
            kf[k].hp += (x - kf[k].hp) * hp;
            x -= kf[k].hp;
            kf[k].a1 += f1 * kf[k].a2;
            h = x - kf[k].a1 - 0.45f * kf[k].a2;
            kf[k].a2 += f1 * h;
            kf[k].b1 += f2 * kf[k].b2;
            h = x - kf[k].b1 - 0.60f * kf[k].b2;
            kf[k].b2 += f2 * h;
            y = x * 0.78f + kf[k].a2 * (0.24f - 0.06f * hps) + kf[k].b2 * (0.20f + 0.10f * hps);
            kf[k].l1 += (y - kf[k].l1) * lp;
            y = kf[k].l1;
            h = fm_fabsf(u);
            peak = h > peak ? h : peak;
            c = u * 0.22f;
            hl[j] += y * gl - c * (gl - 1.0f);   /* (a tune nearer the middle) */
            hr[j] += y * gr - c * (gr - 1.0f);
            hhall[j] += y * (0.26f - 0.06f * hps);
            hecho[j] += u * 0.20f;
        }
        if ((en_who == W_CIMB && !k) || (en_who == W_HARPSI && k))
            lead_level(peak);
    }
}
static void render_vibes(uint32_t n)
{
    int i, k, any = 0;
    uint32_t j, j0;
    float w = pf(P_WIDTH), dep = 0.62f * pf(P_TREM) + 0.06f, lk = 0.38f * mixg[MX_KEYS] * fade, ll = 0.66f * mixg[MX_LEAD] * fade, peak = 0.0f;
    for (i = 0; i < NVB; i++)
        any |= vb[i].on;
    if (!any)
        return;
    for (j = 0; j < n; j++)
        tb0[j] = tb1[j] = tb2[j] = 0.0f;
    for (i = 0; i < NVB; i++) {
        float pk = 0.0f, g = vb[i].bus == KB_LEAD ? ll : lk, p = vb[i].pan * w, gl = g * (1.0f - p), gr = g * (1.0f + p), e = vb[i].bus == KB_LEAD ? 0.30f : 0.0f;
        static float t[HB];
        if (!vb[i].on)
            continue;
        if (vb[i].gate > 0 && (vb[i].gate -= (int32_t)n) <= 0)
            vib_set(i, 0.0f, 0.045f);
        for (j = 0; j < n; j++)
            t[j] = 0.0f;
        for (k = 0; k < VM; k++) {
            float c = vb[i].c[k], r2 = vb[i].r2[k], y1 = vb[i].y1[k], y2 = vb[i].y2[k], y;
            y = c * y1 - r2 * y2 + vb[i].g[k] * vb[i].imp;
            t[0] += y;
            y2 = y1, y1 = y;
            for (j = 1; j < n; j++) {
                y = c * y1 - r2 * y2;
                y2 = y1;
                y1 = y;
                t[j] += y;
            }
            pk += fm_fabsf(y1) + fm_fabsf(y2);
            vb[i].y1[k] = y1, vb[i].y2[k] = y2;
        }
        vb[i].imp = 0.0f;
        vb[i].lvl = pk;
        if (vb[i].bus == KB_LEAD)
            peak = pk > peak ? pk : peak;
        for (j = 0; j < n; j++) {
            tb0[j] += t[j] * gl;
            tb1[j] += t[j] * gr;
            tb2[j] += t[j] * g * e;
        }
        if (pk < 1e-3f) {
            vb[i].on = 0;
            for (k = 0; k < VM; k++)
                vb[i].y1[k] = vb[i].y2[k] = 0.0f;
        }
    }
    for (j0 = 0; j0 < n; j0 += SUB) {            /* the fans */
        uint32_t m = n - j0 < SUB ? n - j0 : SUB;
        float a0 = 1.0f - dep * (0.5f + 0.5f * sn(vb_ph)), b0 = 1.0f - dep * (0.5f + 0.5f * sn(vb_ph + 0.16f)), a1, b1;
        vb_ph = wrap1(vb_ph + 4.9f * (float)m / HSR);
        a1 = (1.0f - dep * (0.5f + 0.5f * sn(vb_ph)) - a0) / (float)m, b1 = (1.0f - dep * (0.5f + 0.5f * sn(vb_ph + 0.16f)) - b0) / (float)m;
        for (j = j0; j < j0 + m; j++) {
            float l = tb0[j] * a0, r = tb1[j] * b0;
            a0 += a1;
            b0 += b1;
            hl[j] += l;
            hr[j] += r;
            hhall[j] += (l + r) * 0.17f;
            hecho[j] += tb2[j];
        }
    }
    if (en_who == W_VIBES)
        lead_level(peak * ll);
}

/* -------------------------------------------------------------- bass --- */
/* an upright: a gut string pulled aside by the side of a finger well up the neck, the body's low bump, the finger's thump */
static float ba_lp, ba_l2, ba_hp, ba_b1, ba_b2, ba_th, ba_ts;
static void bass_on(int note, float vel, int32_t gate)
{                                                /* two strings in turn, the last one damped as the next is pulled */
    float lo = fm_clampf(((float)note - 28.0f) * (1.0f / 24.0f), 0.0f, 1.0f);
    if (bs[bs_cur].on)
        ks_damp(&bs[bs_cur], 0.09f);
    bs_cur ^= 1;
    ks_pluck(&bs[bs_cur], (float)note, vel, gate >> 1, 0.20f + 0.30f * vel, 3.7f - 1.7f * lo, 0.20f, 0.0f, 0.10f, 0.05f);
    ba_th = vel;
    en_hits[HIT_BASS]++;
    en_notes_played++;
}
static void render_bass(uint32_t n)
{
    uint32_t j;
    float lv = mixg[MX_RHY] * fade * 1.06f, hp = co.ba_hp, a = co.ba_lp, f = co.ba_f;
    if (!bs[0].on && !bs[1].on && fm_fabsf(ba_l2) < 1e-6f && fm_fabsf(ba_b1) < 1e-5f)
        return;
    for (j = 0; j < n; j++)
        tb0[j] = 0.0f;
    ks_run(&bs[0], tb0, n, co.ek * 0.16f, 0.11f);
    ks_run(&bs[1], tb0, n, co.ek * 0.16f, 0.11f);
    for (j = 0; j < n; j++) {
        float x = tb0[j], h;
        ba_ts += (noise() * ba_th - ba_ts) * 0.10f;
        ba_th *= 0.994f;
        x += ba_ts * 0.30f;
        ba_hp += (x - ba_hp) * hp;
        x = softclip((x - ba_hp) * 1.0f);
        ba_b1 += f * ba_b2;
        h = x - ba_b1 - 0.8f * ba_b2;
        ba_b2 += f * h;
        ba_lp += (x - ba_lp) * a;
        ba_l2 += (ba_lp - ba_l2) * a;
        x = (ba_l2 * 0.80f + ba_lp * 0.14f + ba_b2 * 0.34f) * lv;
        hl[j] += x;
        hr[j] += x;
        hhall[j] += x * 0.05f;
    }
}

/* ------------------------------------------------------- the lone voices --- */
/* whoever stands in front and breathes: the alto flute, the muted trumpet. They share a shape (a pitch that is
 * scooped into and slides between tied notes, a breath that swells on long ones, a vibrato that comes late) and each
 * makes its own sound of it. Three of each: the tune, a second line, the keys */
enum { VT_FL, VT_MT, VT_N };
#define NLN 3
typedef struct {
    uint32_t ph;
    float cur, tgt, gk, env, et, vel, att, rel, held, vph, drift, br, len, chiff;
    float z[8];
    int32_t gate;
    uint8_t on, orn;
} ln_t;
static ln_t ln[VT_N][NLN];

static void lone_on(int t, int i, int note, float vel, int32_t gate, int orn)
{
    static const float SC[VT_N] = {0.35f, 0.55f}, GL[VT_N] = {0.016f, 0.012f}, GS[VT_N] = {0.022f, 0.020f};
    static const float AT[VT_N] = {0.034f, 0.018f}, RL[VT_N] = {0.060f, 0.045f};
    ln_t *v = &ln[t][i];
    int leg = v->on && v->gate > -(int32_t)(0.03f * HSR) && v->env > 0.05f;
    float d;
    v->tgt = (float)note;
    if (!leg) {
        v->cur = (float)note - SC[t] * (gate > (int32_t)(0.3f * EN_SR) ? 1.0f : 0.45f);
        v->gk = 1.0f - fm_expf(-(float)SUB / (GS[t] * HSR));
        v->br = v->env * 0.5f;
        v->chiff = 0.5f + 0.5f * vel;
    } else {
        d = v->tgt - v->cur;
        v->gk = 1.0f - fm_expf(-(float)SUB / (GL[t] * (fm_fabsf(d) > 4.0f ? 1.35f : 1.0f) * HSR));
        v->env *= t == VT_MT ? 0.72f : 0.86f;    /* (tongued softly) */
        v->chiff = 0.30f;
    }
    v->held = 0.0f;
    v->vel = vel;
    v->len = (float)gate * (1.0f / EN_SR);
    v->att = 1.0f - fm_expf(-(float)SUB / (AT[t] * (leg ? 0.8f : 1.0f + 0.6f * (1.0f - vel)) * HSR));
    v->rel = 1.0f - fm_expf(-(float)SUB / (RL[t] * HSR));
    v->gate = gate >> 1;
    v->orn = (uint8_t)orn;
    v->on = 1;
    en_notes_played++;
    if (i != 1)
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
    p = v->cur + v->drift * 1.4f;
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

/* the alto flute: low, dark and close, its octave nearly as strong as the note itself down low, the breath always
 * there; the vibrato is in the breath more than in the pitch */
static void render_flute(uint32_t n)
{
    int i;
    uint32_t j0, j;
    float lv = 0.34f * mixg[MX_LEAD] * fade, w = pf(P_WIDTH), aa = co.fl_air, ah = co.fl_ahp;
    for (i = 0; i < NLN; i++) {
        ln_t *v = &ln[VT_FL][i];
        float gl = 1.0f + (i == 1 ? -0.4f : 0.16f) * w, gr = 1.0f - (i == 1 ? -0.4f : 0.16f) * w;
        if (!v->on)
            continue;
        for (j0 = 0; j0 < n; j0 += SUB) {
            uint32_t m = n - j0 < SUB ? n - j0 : SUB, inc, ph = v->ph;
            float a0, a1, da, p = lone_step(v, m, 4.9f, 0.13f, 0.34f, &a0, &a1), hz = mtof(p), f = 2.0f * fm_sinf(FM_PI * fm_minf(hz * 1.01f, 3200.0f) / HSR);
            float s1 = v->z[0], s2 = v->z[1], air = v->z[2], jt = v->z[3], a_hp = v->z[4];
            float vb_ = fm_clampf((v->held - 0.34f) * 1.6f, 0.0f, 1.0f) * sn(v->vph + 0.1f), lo = fm_clampf((79.0f - p) * (1.0f / 24.0f), 0.0f, 1.0f);
            float b = fm_clampf(v->br * 1.15f + 0.10f * vb_, 0.0f, 1.1f);   /* harder blown: more of the overtones */
            float h2 = (0.16f + 0.62f * lo) * (0.45f + 0.65f * b), h3 = (0.05f + 0.25f * lo) * b * (0.4f + 0.7f * b), h4 = (0.02f + 0.11f * lo) * b * b, h5 = 0.055f * lo * b * b;
            float cf = v->chiff, bn = 0.20f + 0.55f * cf, an = 0.060f + 0.22f * cf;
            da = (a1 - a0) / (float)m;
            inc = step32(hz);
            a0 *= 1.0f + 0.15f * vb_;
            for (j = j0; j < j0 + m; j++) {
                float nz = noise(), y, h;
                ph += inc;
                s1 += f * s2;                    /* the breath, ringing at the note */
                h = nz - s1 - 0.10f * s2;
                s2 += f * h;
                air += (nz - air) * aa;          /* and what blows past the edge */
                a_hp += (air - a_hp) * ah;
                jt += (nz - jt) * 0.005f;
                y = (sn32(ph) + h2 * sn32((ph << 1) + 0x30000000u)) * (0.94f + 2.0f * jt) + h3 * sn32(ph * 3u) + h4 * sn32(ph << 2) + h5 * sn32(ph * 5u);
                y = (y * 0.80f + s2 * bn * 0.10f + (air - a_hp) * an) * a0 * lv;
                a0 += da;
                hl[j] += y * gl;
                hr[j] += y * gr;
                hecho[j] += y * 0.30f;
                hhall[j] += y * 0.44f;
            }
            v->chiff *= 1.0f - fm_minf((float)m * (1.0f / (0.030f * HSR)), 1.0f);
            v->ph = ph, v->z[0] = s1, v->z[1] = s2, v->z[2] = air, v->z[3] = jt, v->z[4] = a_hp;
            if (!i && en_who == W_FLUTE)
                en_lead_pitch = p, en_lead_amp = a1;
        }
    }
}

/* the trumpet with a metal mute in its bell: thin below, a narrow peak near 1700 Hz, and a fizz on top */
static void render_trumpet(uint32_t n)
{
    int i;
    uint32_t j0, j;
    float lv = 0.41f * mixg[MX_LEAD] * fade, w = pf(P_WIDTH), f1 = co.mt_f1, f2 = co.mt_f2, lpk = co.mt_lp, hp = co.mt_hp;
    for (i = 0; i < NLN; i++) {
        ln_t *v = &ln[VT_MT][i];
        float gl = 1.0f - (i == 1 ? -0.34f : 0.16f) * w, gr = 1.0f + (i == 1 ? -0.34f : 0.16f) * w;
        if (!v->on)
            continue;
        for (j0 = 0; j0 < n; j0 += SUB) {
            uint32_t m = n - j0 < SUB ? n - j0 : SUB, inc, ph = v->ph;
            float a0, a1, da, p, hz, b, mx, nzl, dmx;
            const float *t0, *t1;
            int k, bd = wband(v->tgt);
            p = lone_step(v, m, 5.2f, 0.17f, 0.42f, &a0, &a1);
            hz = mtof(p);
            inc = step32(hz);
            /* how bright: the breath a little behind the level, up with long notes' swell and the vibrato */
            b = fm_clampf(0.9f + v->br * v->br * 2.6f + 0.25f * v->vel + 0.12f * fm_clampf((v->held - 0.42f) * 1.8f, 0.0f, 1.0f) * sn(v->vph), 0.0f, 2.98f);
            k = (int)b;
            mx = b - (float)k;
            dmx = 1.0f - mx;
            t0 = WT[WV_TP0 + k][bd];
            t1 = WT[WV_TP0 + k + 1][bd];
            nzl = 0.035f * a1 + 0.14f * v->chiff * v->vel;
            da = (a1 - a0) / (float)m;
            for (j = j0; j < j0 + m; j++) {
                float x, y, h;
                ph += inc;
                x = (wti(t0, ph) * dmx + wti(t1, ph) * mx) * a0;
                a0 += da;
                v->z[4] += (noise() - v->z[4]) * 0.45f;
                x += v->z[4] * nzl;
                v->z[6] += (x - v->z[6]) * hp;   /* the mute lets little of the bottom out */
                y = x - v->z[6];
                v->z[7] += (y - v->z[7]) * hp;
                y = y - v->z[7] * 0.7f + x * 0.10f;
                v->z[0] += f1 * v->z[1];
                h = y - v->z[0] - 0.42f * v->z[1];
                v->z[1] += f1 * h;
                v->z[2] += f2 * v->z[3];
                h = y - v->z[2] - 0.50f * v->z[3];
                v->z[3] += f2 * h;
                y = y * 0.42f + v->z[1] * 0.70f + v->z[3] * 0.22f;
                v->z[5] += (y - v->z[5]) * lpk;
                y = v->z[5] * lv;
                hl[j] += y * gl;
                hr[j] += y * gr;
                hecho[j] += y * 0.26f;
                hhall[j] += y * 0.40f;
            }
            v->chiff *= 1.0f - fm_minf((float)m * (1.0f / (0.016f * HSR)), 1.0f);
            v->ph = ph;
            if (!i && en_who == W_TRUMPET)
                en_lead_pitch = p, en_lead_amp = v->env;
        }
    }
}

/* ------------------------------------------------------------- the brass --- */
/* trombones and a bass trumpet with mutes in, close together and low: four for the harmony, two for a tune in octaves,
 * two players to a note. What they do with a note: hold it, stab it, lean on it, lean and let it fall, or start from
 * nothing and grow until it is cut off. Harder blown is brighter, so a swell opens as it grows */
enum { BR_HOLD, BR_STAB, BR_LEAN, BR_FALL, BR_SWELL };
#define NBV 6
static struct {
    uint32_t p1, p2;
    float cur, tgt, gk, env, vel, held, len, dr, d2, vph, a;
    int32_t gate;
    uint8_t on, how, note;
} bv[NBV];
static float br_z[2][6], br_open;                /* br_open: the mutes come out when everybody plays */
static void brass_on(int i, int note, float vel, int32_t gate, int how)
{
    int leg = bv[i].on && bv[i].gate > -(int32_t)(0.04f * HSR) && (how == BR_HOLD || how == BR_LEAN) && bv[i].env > 0.05f;
    bv[i].tgt = (float)note;
    if (!leg) {
        bv[i].cur = (float)note - (how == BR_SWELL || how == BR_HOLD ? 0.15f : 0.55f);
        bv[i].held = 0.0f;
        bv[i].gk = 1.0f - fm_expf(-(float)SUB / (0.018f * HSR));
    } else {
        bv[i].gk = 1.0f - fm_expf(-(float)SUB / (0.030f * HSR));   /* (a trombone's slide) */
        bv[i].held = 0.1f;
    }
    bv[i].len = (float)gate * (1.0f / EN_SR);
    bv[i].vel = vel;
    bv[i].gate = gate >> 1;
    bv[i].how = (uint8_t)how;
    bv[i].note = (uint8_t)note;
    bv[i].on = 1;
}
static void brass_off(int i, float rel)
{
    (void)rel;
    bv[i].gate = bv[i].gate > 0 ? 0 : bv[i].gate;
}
static void render_brass(uint32_t n)
{
    int i, s, any = 0;
    uint32_t j0, j;
    float w = pf(P_WIDTH), lb = 0.66f * mixg[MX_BAND] * fade, ll = 1.24f * mixg[MX_LEAD] * fade;
    for (i = 0; i < NBV; i++)
        any |= bv[i].on;
    if (!any) {
        en_brass = 0.0f;
        return;
    }
    br_open += ((en_section == S_FULL ? 0.55f : 0.0f) - br_open) * 0.02f;
    for (j0 = 0; j0 < n; j0 += SUB) {
        uint32_t m = n - j0 < SUB ? n - j0 : SUB;
        float dt = (float)m * (1.0f / HSR), sum = 0.0f, pk = 0.0f;
        for (j = 0; j < m; j++)
            tb0[j] = tb1[j] = 0.0f;
        for (i = 0; i < NBV; i++) {
            float et, k, b, mx, dmx, a, a1, da, p, pn, gl, gr;
            const float *t0, *t1;
            uint32_t p1 = bv[i].p1, p2 = bv[i].p2, i1, i2;
            int q, bd, ld = i >= 4 && en_who == W_BRASS;
            if (!bv[i].on)
                continue;
            bv[i].held += dt;
            bv[i].cur += (bv[i].tgt - bv[i].cur) * bv[i].gk;
            bv[i].dr += (noise() - bv[i].dr) * 0.003f;
            bv[i].vph = wrap1(bv[i].vph + 5.0f * dt);
            bv[i].d2 += (noise() - bv[i].d2) * 0.004f;
            p = bv[i].cur + bv[i].dr * 1.2f;
            et = 0.0f, k = 0.045f;
            if (bv[i].gate > 0) {
                float h = bv[i].held, x = fm_minf(h / fm_maxf(bv[i].len, 0.05f), 1.0f);
                switch (bv[i].how) {
                case BR_HOLD: et = 0.86f, k = h < 0.15f ? 0.050f : 0.120f; break;
                case BR_STAB: et = 1.0f - 0.5f * fm_minf(h * 6.0f, 1.0f), k = 0.014f; break;
                case BR_SWELL: et = 0.10f + 0.95f * x * x, k = 0.030f; break;
                default: et = h < 0.09f ? 1.0f : 0.66f, k = h < 0.09f ? 0.016f : 0.090f; break;
                }
                if (bv[i].how == BR_HOLD && bv[i].len > 0.7f)
                    p += 0.09f * fm_clampf((h - 0.5f) * 1.5f, 0.0f, 1.0f) * sn(bv[i].vph);
            } else if (bv[i].how == BR_FALL) {   /* the lip lets go: down, and away */
                float x = (float)(-bv[i].gate) * (1.0f / HSR);
                p -= 30.0f * x * x + 7.0f * x;
                k = 0.17f;
            }
            bv[i].gate -= (int32_t)m;
            bv[i].env += (et * bv[i].vel - bv[i].env) * (1.0f - fm_expf(-dt / k));
            a1 = bv[i].env;
            sum += a1;
            b = fm_clampf(a1 * 2.9f - 0.15f, 0.0f, 2.98f);
            q = (int)b;
            mx = b - (float)q;
            dmx = 1.0f - mx;
            bd = bband(bv[i].tgt);
            t0 = WT[WV_TB0 + q][bd], t1 = WT[WV_TB0 + q + 1][bd];
            i1 = step32(mtof(p + 0.035f)), i2 = step32(mtof(p - 0.045f + bv[i].d2 * 1.6f));
            pn = (i >= 4 ? 0.0f : i & 1 ? 0.55f : -0.35f) * w + 0.12f * w;
            a = bv[i].a * 0.5f, a1 *= ld ? ll : lb;
            bv[i].a = a1;
            da = (a1 * 0.5f - a) / (float)m;
            gl = 1.0f - pn, gr = 1.0f + pn;
            if (ld && i == 4)
                en_lead_pitch = p, en_lead_amp = bv[i].env;
            pk = a1 > pk ? a1 : pk;
            for (j = 0; j < m; j++) {
                float x;
                p1 += i1, p2 += i2;
                x = (wti(t0, p1) + wti(t0, p2)) * dmx + (wti(t1, p1) + wti(t1, p2)) * mx;
                x *= a;
                a += da;
                tb0[j] += x * gl;
                tb1[j] += x * gr;
            }
            bv[i].p1 = p1, bv[i].p2 = p2;
            if (bv[i].gate < 0 && bv[i].env < 4e-4f)
                bv[i].on = 0, bv[i].env = bv[i].a = 0.0f;
        }
        en_brass = fm_minf(sum * 0.35f, 1.0f);
        for (s = 0; s < 2; s++) {
            float *x = s ? tb1 : tb0, *z = br_z[s], *o = (s ? hr : hl) + j0, *h_ = hhall + j0, nl = pk * 0.03f;
            float z0 = z[0], z1 = z[1], z2 = z[2], z3 = z[3], z4 = z[4], z5 = z[5], dry = 0.52f + 0.36f * br_open, wet = 0.48f - 0.28f * br_open;
            for (j = 0; j < m; j++) {            /* a straight mute: less at the bottom, a nose at 1100, an edge at 2600 */
                float u = x[j] + noise() * nl, y, h;
                z5 += (u - z5) * co.br_hp;
                h = u - z5 * (0.58f - 0.4f * br_open);
                z0 += co.br_f1 * z1;
                z1 += co.br_f1 * (h - z0 - 0.62f * z1);
                z2 += co.br_f2 * z3;
                z3 += co.br_f2 * (h - z2 - 0.55f * z3);
                y = h * dry + z1 * wet + z3 * wet * 0.34f;
                z4 += (y - z4) * co.br_lp;
                o[j] += z4;
                h_[j] += z4 * 0.24f;
            }
            z[0] = z0, z[1] = z1, z[2] = z2, z[3] = z3, z[4] = z4, z[5] = z5;
        }
    }
}

/* ----------------------------------------------------------- the strings --- */
/* a section: every note is two players, or three for a line, each with a place, a pitch that wanders a little, a
 * vibrato of its own, and a moment of its own to change notes. Four notes hold the harmony; two more carry a line */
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
            o->vr = 5.1f + 0.9f * frand();
            o->vph = frand();
            o->gk = 0.05f;
        } else {
            o->wait = (int16_t)(1.0f + 0.045f * HSR * frand());
            o->gk = 0.050f;
        }
    }
    if (!leg)
        v->held = 0.0f;
    v->note = (uint8_t)note;
    v->vel = vel;
    v->att = 1.0f - fm_expf(-(float)SUB / (att * HSR));
    v->rel = 1.0f - fm_expf(-(float)SUB / (0.16f * HSR));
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
static float sec_run(sv_t *v, int np, float *const *bus, uint32_t m, float gain)   /* a note's sub-block; its level */
{
    static const float DET[NPL] = {0.0f, -0.10f, 0.11f};
    float et = v->gate > 0 ? v->vel : 0.0f, e0, vd, dt = (float)m * (1.0f / HSR), rm = 1.0f / (float)m;
    const float *t = v->t;
    int k;
    v->held += dt;
    v->gate -= (int32_t)m;
    v->env += (et - v->env) * (et > v->env ? v->att : v->rel);
    e0 = v->env * gain;
    vd = (np == 3 ? 0.15f : 0.09f) * fm_clampf(v->held * 1.6f, 0.0f, 1.0f);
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
        inc = step32(mtof(o->cur + vd * sn(o->vph) + o->dr * 0.8f + DET[k]));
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
static void render_strings(uint32_t n)
{
    int i, s, any = 0;
    uint32_t j0, j;
    float w = pf(P_WIDTH), lb = mixg[MX_BAND] * fade, ll = mixg[MX_LEAD] * fade;
    float *const bus[3] = {tb2, tb0, tb1}, *l = tb0, *r = tb1;
    for (i = 0; i < NST; i++)
        any |= st[i].on;
    if (!any) {
        en_strings = 0.0f;
        return;
    }
    for (j0 = 0; j0 < n; j0 += SUB) {
        uint32_t m = n - j0 < SUB ? n - j0 : SUB;
        float e = 0.0f, lp = co.st_lp, hp = co.st_hp;
        sec_tr += 6.2f * (float)m / HSR;
        sec_tr -= fm_floorf(sec_tr * 0.01f) * 100.0f;
        for (j = 0; j < m; j++)
            l[j] = r[j] = tb2[j] = 0.0f;
        for (i = 0; i < NST; i++)
            if (st[i].on)
                e += sec_run(&st[i], i < 4 ? 2 : 3, bus, m, i >= 4 && en_who == W_STRINGS ? ll * 1.9f : lb);
        spread(bus, m, w);
        en_strings = fm_minf(e * 0.5f, 1.0f);
        lp *= 0.42f + 0.58f * fm_minf(e * 0.6f, 1.0f);   /* (harder bows are brighter) */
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
    if (en_who == W_STRINGS)
        en_lead_pitch = (float)st[4].note, en_lead_amp = st[4].env;
}

/* ------------------------------------------------------------- drums --- */
/* at the full rate. A jazz kit: a soft bass drum, a ride cymbal, a hat closed by the foot, the snare brushed, or tapped
 * with sticks, or its rim; and beside it bongos, a low drum, a shaker, and two people snapping their fingers */
static struct {
    uint32_t ph;
    float f, amp, clk, clp;
} kk;
static struct {
    uint32_t p1, p2;
    float amp, nz, snap, lo, bd, hp;
} sr_;
static struct {
    float crash, ce, sw, h1, h2, lp, swk;
    int32_t swn;
} cy;
static struct {
    uint32_t ph[6], b1, b2;
    float wash, ping, bell, h1, h2, lp;
} rd;
static float dr_lp;
/* skins: two modes, and the hand's slap in a band of noise */
typedef struct {
    float f, r2, t1, a2, t2, bend, nz, nt, nf, gain, pan;
} skin_def_t;
enum { K_BH, K_BL, K_BS, K_BT, K_TOM, K_BODY, K_RIM, K_NSK };
static const skin_def_t SKIN[K_NSK] = {
    /* bongo high */ {436.0f, 1.72f, 0.062f, 0.34f, 0.026f, 0.10f, 0.34f, 0.0050f, 2600.0f, 0.60f, 0.52f},
    /* low */        {306.0f, 1.70f, 0.085f, 0.34f, 0.034f, 0.10f, 0.28f, 0.0055f, 2100.0f, 0.66f, 0.38f},
    /* slap */       {470.0f, 2.10f, 0.022f, 0.50f, 0.014f, 0.05f, 0.80f, 0.0130f, 3100.0f, 0.44f, 0.50f},
    /* fingertip */  {442.0f, 1.72f, 0.016f, 0.30f, 0.010f, 0.05f, 0.30f, 0.0040f, 2400.0f, 0.34f, 0.47f},
    /* low tom */    {88.0f, 1.55f, 0.210f, 0.22f, 0.060f, 0.10f, 0.05f, 0.0080f, 500.0f, 0.82f, -0.30f},
    /* snare, brushed */ {188.0f, 1.62f, 0.040f, 0.40f, 0.022f, 0.06f, 0.10f, 0.0080f, 1500.0f, 0.24f, -0.10f},
    /* its rim */    {610.0f, 2.72f, 0.011f, 0.60f, 0.006f, 0.02f, 0.50f, 0.0030f, 2300.0f, 0.44f, -0.12f},
};
#define NSK 7
static struct {
    uint32_t p1, p2;
    float i1, i2, a1, a2, d1, d2, b, bd, nz, nd, lo, bdp, f, gl, gr;
    uint8_t on;
} sk[NSK];
static int sk_i;
static void skin_on(int k, float v)
{
    const skin_def_t *d = &SKIN[k];
    int i, s = 0;
    float low = 1e9f, g = v * d->gain, p = d->pan;
    for (i = 0; i < NSK; i++) {
        int j = (sk_i + i) % NSK;
        float l = sk[j].on ? sk[j].a1 * (sk[j].gl + sk[j].gr) : -1.0f;
        if (l < low)
            low = l, s = j;
    }
    sk_i = (s + 1) % NSK;
    sk[s].p1 = sk[s].p2 = 0;
    sk[s].i1 = d->f * (4294967296.0f / EN_SR);
    sk[s].i2 = d->f * d->r2 * (4294967296.0f / EN_SR);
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
    sk[s].gl = g * (1.0f - p), sk[s].gr = g * (1.0f + p);
    sk[s].on = 1;
}
/* hisses: one band of noise each, up and down */
enum { Z_TAP, Z_SWEEP, Z_HAT, Z_SHAKE, Z_SNAP, NZ };
static struct {
    float env, tgt, ak, dk, lo, bd, f, q, g, pan;
    int32_t up, wait;                            /* samples it still rises; until it starts */
} hz[NZ];
static void hiss(int z, float amp, float att, float dec, float fc, float pan, float q)
{
    hz[z].tgt = amp;
    hz[z].ak = 1.0f - tau(att);
    hz[z].dk = tau(dec);
    hz[z].up = (int32_t)(att * 2.6f * EN_SR);
    hz[z].f = 2.0f * fm_sinf(FM_PI * fc / EN_SR);
    hz[z].pan = pan;
    hz[z].q = q;
}
static int snap_n, snap_t;
static float snap_v;

static void kick_on(float v)
{
    kk.ph = 0;
    kk.f = 92.0f;
    kk.amp = v;
    kk.clk = v * 0.35f;
    en_hits[HIT_KICK]++;
}
static void snare_on(float v)
{
    sr_.amp = v;
    sr_.nz = v;
    sr_.snap = v;
    sr_.p1 = sr_.p2 = 0;
    en_hits[HIT_SNARE]++;
}
static void ride_on(float v, int bell)
{
    rd.wash = fm_minf(rd.wash * 0.7f + v * 0.50f, 1.0f);
    rd.ping = v;
    if (bell)
        rd.bell = v * 0.6f;
    en_hits[HIT_CYM]++;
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
    int i;
    float lv = mixg[MX_RHY] * fade * 1.05f, w = pf(P_WIDTH), lp_ = lv * 0.34f;
    int kkon = kk.amp > 6e-4f, sron = sr_.nz > 6e-4f || sr_.amp > 6e-4f, rdon = rd.wash > 3e-4f || rd.bell > 3e-4f;
    int cyon = cy.crash > 1e-4f || cy.sw > 1e-4f || fm_fabsf(cy.lp) > 1e-4f, skon = 0, hzon = snap_n;
    for (i = 0; i < NSK; i++)
        skon |= sk[i].on;
    for (i = 0; i < NZ; i++)
        hzon |= hz[i].env > 1e-5f || hz[i].up > 0;
    if (!kkon && !sron && !rdon && !cyon && !skon && !hzon && fm_fabsf(dr_lp) < 1e-6f)
        return;
    for (j = 0; j < n; j++)
        tbd[j] = 0.0f, tbn[j] = noise();         /* tbd: what the drums' own top rolls off; tbn: one noise for all */
    if (kkon) {
        uint32_t ph = kk.ph;
        float f = kk.f, amp = kk.amp, clk = kk.clk, clp = kk.clp, kp_ = co.kp, kd = co.kd, ck = co.kck;
        for (j = 0; j < n; j++) {
            float x;
            f = 57.0f + (f - 57.0f) * kp_;
            x = sn32(ph) * amp;
            ph += (uint32_t)(int32_t)(f * (4294967296.0f / EN_SR));
            clp += (tbn[j] * clk - clp) * ck;
            tbd[j] += softclip(x * 1.2f) * 0.50f + clp * 0.45f;
            rsend[j] += (clp + x * 0.08f) * 0.5f * lv;
            amp *= kd;
            clk *= 0.994f;
        }
        kk.ph = ph, kk.f = f, kk.amp = amp, kk.clk = clk, kk.clp = clp;
    }
    if (sron) {
        float lo = sr_.lo, bd = sr_.bd, nzl = sr_.nz, sp = sr_.snap, amp = sr_.amp, hp = sr_.hp;
        uint32_t p1 = sr_.p1, p2 = sr_.p2;
        float snd = co.snd, sd = co.sd, sf = co.sf, sh = co.sh;
        for (j = 0; j < n; j++) {
            float y;
            lo += sf * bd;
            y = tbn[j] - lo - 1.1f * bd;
            bd += sf * y;
            y = (bd * 0.80f + y * 0.22f) * (nzl + 0.9f * sp) * 0.58f;
            hp += (y - hp) * sh;
            y = (y - hp) * 0.70f + (sn32(p1) + 0.6f * sn32(p2)) * amp * 0.24f;
            p1 += co.i1;
            p2 += co.i2;
            amp *= sd;
            nzl *= snd;
            sp *= 0.9955f;
            tbd[j] += y;
            rsend[j] += y * 0.30f * lv;
        }
        sr_.lo = lo, sr_.bd = bd, sr_.nz = nzl, sr_.snap = sp, sr_.amp = amp, sr_.hp = hp, sr_.p1 = p1, sr_.p2 = p2;
    }
    if (rdon) {                                  /* six squares, out of tune with each other, and a hiss: metal; the stick's ping over its wash */
        float h1 = rd.h1, h2 = rd.h2, lp = rd.lp, wash = rd.wash, ping = rd.ping, bell = rd.bell, gl = lv * (1.0f - 0.34f * w), gr = lv * (1.0f + 0.34f * w);
        float k1 = co.rh, k2 = co.rl, wd = co.rw, pd = co.rp, bd = co.rbd;
        uint32_t *p = rd.ph, b1 = rd.b1, b2 = rd.b2;
        for (j = 0; j < n; j++) {
            int32_t sq = 0;
            float x;
            for (i = 0; i < 6; i++) {
                p[i] += co.ri[i];
                sq += (int32_t)(p[i] >> 31);
            }
            x = (float)(3 - sq) * 0.18f + tbn[j] * 0.45f;
            h1 += (x - h1) * k1;
            x -= h1;
            h2 += (x - h2) * k1;
            x -= h2;
            lp += (x - lp) * k2;
            x = lp * (wash * 0.24f + ping * 0.62f);
            wash *= wd;
            ping *= pd;
            if (bell > 1e-4f) {
                x += (sn32(b1) + 0.6f * sn32(b2)) * bell * 0.13f;
                b1 += co.rb1;
                b2 += co.rb2;
                bell *= bd;
            }
            bufl[j] += x * gl;
            bufr[j] += x * gr;
            rsend[j] += x * 0.16f * lv;
        }
        rd.h1 = h1, rd.h2 = h2, rd.lp = lp, rd.wash = wash, rd.ping = ping, rd.bell = bell, rd.b1 = b1, rd.b2 = b2;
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
            x = lp * e * 0.50f;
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
    for (i = 0; i < NSK && skon; i++) {
        float a1, a2, d1, d2, b, bd, nz, nd, lo, bp, f, gl, gr;
        uint32_t p1, p2;
        if (!sk[i].on)
            continue;
        p1 = sk[i].p1, p2 = sk[i].p2, a1 = sk[i].a1, a2 = sk[i].a2, d1 = sk[i].d1, d2 = sk[i].d2;
        b = sk[i].b, bd = sk[i].bd, nz = sk[i].nz, nd = sk[i].nd, lo = sk[i].lo, bp = sk[i].bdp, f = sk[i].f;
        gl = sk[i].gl * lp_, gr = sk[i].gr * lp_;
        for (j = 0; j < n; j++) {
            float x = sn32(p1) * a1 + sn32(p2) * a2, h;
            p1 += (uint32_t)(int32_t)(sk[i].i1 * (1.0f + b));
            p2 += (uint32_t)(int32_t)(sk[i].i2 * (1.0f + b));
            b *= bd;
            a1 *= d1;
            a2 *= d2;
            lo += f * bp;
            h = tbn[j] * nz - lo - 0.9f * bp;
            bp += f * h;
            nz *= nd;
            x += bp * 1.6f;
            bufl[j] += x * gl;
            bufr[j] += x * gr;
            rsend[j] += x * (gl + gr) * 0.16f;
        }
        sk[i].p1 = p1, sk[i].p2 = p2, sk[i].a1 = a1, sk[i].a2 = a2, sk[i].b = b, sk[i].nz = nz;
        sk[i].lo = fm_flush(lo), sk[i].bdp = fm_flush(bp);
        if (a1 < 1e-3f && nz < 1e-4f)
            sk[i].on = 0;
    }
    if (snap_n) {                                /* a snap is the finger leaving the thumb, then landing; two people, never quite one */
        snap_t -= (int)n;
        if (snap_t <= 0) {
            snap_n--;
            hiss(Z_SNAP, snap_v * (snap_n ? 0.50f : 1.0f), 0.0006f, snap_n ? 0.006f : 0.024f, snap_n ? 2300.0f : 1750.0f, -0.28f, 0.28f);
            snap_t = (int)(0.011f * EN_SR);
        }
    }
    for (i = 0; i < NZ && hzon; i++) {
        float e, t, ak, dk, lo, bd, f, q_, gl, gr;
        int32_t up = hz[i].up;
        if (hz[i].env < 1e-5f && up <= 0)
            continue;
        e = hz[i].env, t = hz[i].tgt, ak = hz[i].ak, dk = hz[i].dk, lo = hz[i].lo, bd = hz[i].bd, f = hz[i].f, q_ = hz[i].q;
        gl = lp_ * (1.0f - hz[i].pan * w * 1.3f), gr = lp_ * (1.0f + hz[i].pan * w * 1.3f);
        for (j = 0; j < n; j++) {
            float h;
            if (up > 0) {
                e += (t - e) * ak;
                up--;
            } else {
                e *= dk;
            }
            lo += f * bd;
            h = tbn[j] - lo - q_ * bd;
            bd += f * h;
            h = (bd + (i == Z_HAT || i == Z_SHAKE ? h * 0.7f : i == Z_SNAP ? 0.0f : h * 0.25f)) * e;
            bufl[j] += h * gl;
            bufr[j] += h * gr;
            rsend[j] += h * lp_ * (i == Z_SNAP ? 0.55f : 0.20f);
        }
        hz[i].env = e, hz[i].lo = fm_flush(lo), hz[i].bd = fm_flush(bd), hz[i].up = up;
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

static float pr_l, pr_r;
static void render_edge(uint32_t n)              /* the band a little brighter from about 2 kHz up, the picks and hammers clear */
{
    uint32_t j;
    float k = co.pr;
    for (j = 0; j < n; j++) {
        pr_l += (hl[j] - pr_l) * k;
        pr_r += (hr[j] - pr_r) * k;
        hl[j] += 0.34f * (hl[j] - pr_l);
        hr[j] += 0.34f * (hr[j] - pr_r);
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
        render_edge(m);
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
enum { E_LEAD, E_FIG, E_BASS, E_KEY, E_TREM, E_KSTOP, E_BRASS, E_BROFF, E_SEC, E_SECOFF, E_DRUM, E_CHORD, E_N };
#define NEV 256
typedef struct {
    int32_t wait, gate;
    float vel;
    uint16_t pcs;
    uint8_t type, used, a, b;
    uint8_t note[4];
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
static void drum_on(int c, float v)
{
    switch (c) {
    case 'K': kick_on(v); break;
    case 'S': snare_on(v); break;
    case 'B':                                    /* the brush slapped down, or only laid on */
        skin_on(K_BODY, v);
        hiss(Z_TAP, 0.44f * v, 0.0030f, 0.055f, 3100.0f, -0.10f, 0.75f);
        en_hits[HIT_SNARE]++;
        break;
    case 'b': hiss(Z_TAP, 0.30f * v, 0.0025f, 0.030f, 3500.0f, -0.10f, 0.75f); break;
    case 'w': hiss(Z_SWEEP, 0.20f * v, 0.060f, 0.110f, 2900.0f, -0.16f, 0.85f); break;   /* and drawn round */
    case 'R': skin_on(K_RIM, v); en_hits[HIT_SNARE]++; break;
    case 'D': ride_on(v, 0); break;
    case 'P': ride_on(v, 1); break;
    case 'h': hiss(Z_HAT, 0.26f * v, 0.0010f, 0.026f, 5200.0f, -0.24f, 0.80f); break;
    case 'q': hiss(Z_SHAKE, 0.17f * v, 0.008f, 0.024f, 5600.0f, 0.40f, 0.90f); break;
    case 'n':
        snap_n = 2, snap_t = 0, snap_v = 1.25f * v;
        en_hits[HIT_SNAP]++;
        break;
    case 'H': skin_on(K_BH, v); en_hits[HIT_BONGO]++; break;
    case 'L': skin_on(K_BL, v); en_hits[HIT_BONGO]++; break;
    case 's': skin_on(K_BS, v); en_hits[HIT_BONGO]++; break;
    case 't': skin_on(K_BT, v); break;
    case 'T': skin_on(K_TOM, v); en_hits[HIT_KICK]++; break;
    case 'C': cym_on(v); break;
    default: break;
    }
}
static void lead_on(int who, int lane, int note, float vel, int32_t gate, int orn)
{
    uint8_t nt = (uint8_t)note;
    if (orn)
        orn_semis = (float)orn;
    switch (who) {
    case W_GTR: twang_on(lane ? TW_SECOND : TW_TUNE, note, vel, gate, gate > (int32_t)(0.5f * EN_SR) && vel > 0.74f); break;
    case W_FLUTE: lone_on(VT_FL, lane, note, vel, gate, orn ? 1 : 0); break;
    case W_TRUMPET: lone_on(VT_MT, lane, note, vel, gate, orn ? 1 : 0); break;
    case W_VIBES: key_on(KI_VIB, KB_LEAD, note, vel, gate + (int32_t)(0.25f * EN_SR)); break;
    case W_HARPSI: key_on(KI_HPS, KB_LEAD, note, vel, gate); break;
    case W_CIMB:                                 /* a long note is kept going */
        trm[lane].left = 0;
        if (gate > (int32_t)(0.40f * EN_SR)) {
            trem_on(lane, KB_LEAD, &nt, 1, vel, gate);
            en_hits[HIT_LEAD]++;
            en_notes_played++;
        } else {
            key_on(KI_CIM, KB_LEAD, note, vel, gate + (int32_t)(0.30f * EN_SR));
        }
        break;
    case W_STRINGS: sec_on(&st[4 + lane], note, vel, gate, 0.060f, 0); break;
    case W_BRASS: brass_on(4 + lane, note, vel, gate, gate > (int32_t)(0.22f * EN_SR) ? BR_LEAN : BR_STAB); break;
    default: break;
    }
    if (who == W_VIBES || who == W_HARPSI || who == W_CIMB || who == W_GTR) {
        if (!lane && who != W_GTR)
            en_lead_pitch = (float)note;
    } else if (who == W_STRINGS || who == W_BRASS) {
        en_notes_played++;
        if (!lane)
            en_hits[HIT_LEAD]++;
    }
}
static void fire(ev_t *e)
{
    int i;
#ifdef EN_HOST
    static const uint8_t ROLE_OF[E_N] = {R_LEAD, R_RIFF, R_BASS, R_KEYS, R_KEYS, R_KEYS, R_BRASS, R_BRASS, R_STRINGS, R_STRINGS, R_DRUM, R_N};
    if (en_dbg_only >= 0 && e->type < E_CHORD) {
        int r = ROLE_OF[e->type];
        r = e->type == E_LEAD && e->b ? R_SECOND : r;
        if (r != en_dbg_only)
            return;
    }
#endif
    switch (e->type) {
    case E_LEAD: lead_on(e->a, e->b, e->note[0], e->vel, e->gate, e->pcs); break;
    case E_FIG: twang_on(TW_FIG, e->note[0], e->vel, e->gate, 0); break;
    case E_BASS: bass_on(e->note[0], e->vel, e->gate); break;
    case E_KEY: key_on(e->a, KB_KEYS, e->note[0], e->vel, e->gate); break;
    case E_TREM:
        trem_on(2, KB_KEYS, e->note, e->b, e->vel, e->gate);
        en_hits[HIT_KEYS]++;
        en_notes_played++;
        break;
    case E_KSTOP:                                /* the harmony moves: what isn't in the new chord is stopped */
        trm[2].left = 0;
        key_off(KB_KEYS, e->pcs, 1);
        break;
    case E_BRASS:
        brass_on(e->b, e->note[0], e->vel, e->gate, e->a);
        if (!e->b)
            en_hits[HIT_BRASS]++, en_notes_played++;
        break;
    case E_BROFF:
        for (i = 0; i < 4; i++)
            brass_off(i, 0.0f);
        break;
    case E_SEC: sec_on(&st[e->b], e->note[0], e->vel, e->gate, (float)e->note[1] * 0.01f, e->note[2]); break;
    case E_SECOFF:
        for (i = e->b; i < e->note[1]; i++)
            sec_off(&st[i], e->vel);
        break;
    case E_DRUM:
        if (e->a == 'W')
            swell_on(e->vel, e->gate);
        else
            drum_on(e->a, e->vel);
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

#include "agent_band.c"

/* ------------------------------------------------------------ control --- */
static void hush(void)                           /* nothing more to come; what sounds is let go */
{
    int i, k;
    for (i = 0; i < NEV; i++)
        evq[i].used = 0;
    for (i = 0; i < NTRM; i++)
        trm[i].left = 0;
    for (i = 0; i < NALLSTR; i++)
        if (gs[i].on)
            ks_damp(&gs[i], 0.45f);
    for (i = 0; i < NKP; i++)
        if (kp_on(i))
            kp_damp(i);
    for (i = 0; i < NVB; i++)
        if (vb[i].on)
            vib_set(i, 0.0f, 0.06f), vb[i].gate = 0;
    for (i = 0; i < 2; i++)
        if (bs[i].on)
            ks_damp(&bs[i], 0.15f);
    for (k = 0; k < VT_N; k++)
        for (i = 0; i < NLN; i++)
            ln[k][i].gate = 0;
    for (i = 0; i < NST; i++)
        sec_off(&st[i], 0.35f);
    for (i = 0; i < NBV; i++)
        bv[i].how = BR_HOLD, bv[i].gate = 0;
    cy.swn = 0;
    snap_n = 0;
}
static void quiet(void)
{
    int i, k;
    hush();
    for (i = 0; i < NALLSTR; i++)
        gs[i].on = 0, gs[i].last = gs[i].dk = 0.0f;
    for (i = 0; i < NKP; i++)
        for (k = 0; k < 2; k++)
            kp[i].s[k].on = 0, kp[i].s[k].last = kp[i].s[k].dk = 0.0f;
    jk = 0.0f;
    for (i = 0; i < NVB; i++) {
        vb[i].on = 0, vb[i].imp = 0.0f;
        for (k = 0; k < VM; k++)
            vb[i].y1[k] = vb[i].y2[k] = 0.0f;
    }
    for (i = 0; i < 2; i++)
        bs[i].on = 0, bs[i].last = bs[i].dk = 0.0f;
    ba_th = 0.0f;
    for (k = 0; k < VT_N; k++)
        for (i = 0; i < NLN; i++)
            ln[k][i].on = 0, ln[k][i].env = ln[k][i].br = 0.0f;
    for (i = 0; i < NST; i++) {
        st[i].on = 0, st[i].env = 0.0f;
        for (k = 0; k < NPL; k++)
            st[i].o[k].amp = 0.0f;
    }
    for (i = 0; i < NBV; i++)
        bv[i].on = 0, bv[i].env = bv[i].a = 0.0f;
    for (i = 0; i < NSK; i++)
        sk[i].on = 0;
    for (i = 0; i < NZ; i++)
        hz[i].env = 0.0f, hz[i].up = 0;
    kk.amp = kk.clk = sr_.amp = sr_.nz = sr_.snap = cy.crash = cy.sw = rd.wash = rd.ping = rd.bell = 0.0f;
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
        rd.wash *= 0.4f;
        bar_left = 0.0f;
    }
}
static void key_note(int note, int vel)          /* the keys: the low guitar, the vibraphone, the cimbalom, the harpsichord, the flute */
{
    static const uint8_t LO[KEYS_N] = {40, 53, 45, 41, 55}, HI[KEYS_N] = {76, 89, 88, 88, 86};
    int k = par[P_KEYS] % KEYS_N;
    float v = 0.45f + 0.45f * (float)vel * (1.0f / 127.0f);
    while (note < LO[k])
        note += 12;
    while (note > HI[k])
        note -= 12;
    if (vel <= 0) {
        twang_off(note);
        key_off(KB_LEAD, note, 0);
        if (ln[VT_FL][2].on && (int)(ln[VT_FL][2].tgt + 0.5f) == note)
            ln[VT_FL][2].gate = 0;
        return;
    }
    switch (k) {
    case KEYS_VIBES: key_on(KI_VIB, KB_LEAD, note, v, 0); break;
    case KEYS_CIMBALOM: key_on(KI_CIM, KB_LEAD, note, v, 0); break;
    case KEYS_HARPSI: key_on(KI_HPS, KB_LEAD, note, v, 0); break;
    case KEYS_FLUTE: lone_on(VT_FL, 2, note, v, 0x7FFFFFF, 0); break;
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
                    tonek = fm_exp2f((pf(P_TONE) - 0.5f) * 1.5f + 0.22f);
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
    tonek = fm_exp2f((pf(P_TONE) - 0.5f) * 1.5f + 0.22f);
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
    for (i = 0; i < NKP * 2; i++) {
        kp[i >> 1].s[i & 1].buf = kp_buf[i];
        kp[i >> 1].s[i & 1].m = KG_N - 1;
        for (k = 0; k < KG_N; k++)
            kp_buf[i][k] = 0.0f;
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
INL float svf(float hz, float sr) { return 2.0f * fm_sinf(FM_PI * hz / sr); }
INL uint32_t fstep(float hz) { return (uint32_t)(int32_t)(hz * (4294967296.0f / EN_SR)); }
static void coefs(void)
{
    static const float RIDE_F[6] = {339.0f, 502.0f, 610.0f, 862.0f, 891.0f, 1320.0f};
    float tk = tonek, age = pf(P_AGE);
    int i;
    dirty = 0;
    co.ek = 1.0f - htau(0.0007f);
    co.ekh = 1.0f - htau(0.0002f);
    co.tw_hp = honepole(75.0f);
    co.tw_f = svf(fm_minf(2150.0f * (0.7f + 0.3f * tk), 3600.0f), HSR);
    co.tw_lp = honepole(fm_minf(4700.0f * tk, 9000.0f));
    co.ci_hp = honepole(95.0f);
    co.ci_b1 = svf(245.0f, HSR);
    co.ci_b2 = svf(560.0f, HSR);
    co.ci_lp = honepole(fm_minf(6000.0f * tk, 9800.0f));
    co.hp_hp = honepole(150.0f);
    co.hp_b1 = svf(340.0f, HSR);
    co.hp_b2 = svf(1450.0f, HSR);
    co.hp_lp = honepole(fm_minf(6800.0f * tk, 10200.0f));
    co.ba_lp = honepole(1150.0f * (0.6f + 0.4f * tk));
    co.ba_hp = honepole(32.0f);
    co.ba_f = svf(105.0f, HSR);
    co.st_lp = honepole(fm_minf(4600.0f * tk, 9500.0f));
    co.st_hp = honepole(150.0f);
    co.fl_air = honepole(fm_minf(3400.0f * tk, 8000.0f));
    co.fl_ahp = honepole(450.0f);
    co.mt_hp = honepole(820.0f);
    co.mt_f1 = svf(1680.0f, HSR);
    co.mt_f2 = svf(3300.0f, HSR);
    co.mt_lp = honepole(fm_minf(5600.0f * tk, 9800.0f));
    co.br_hp = honepole(380.0f);
    co.br_f1 = svf(1080.0f, HSR);
    co.br_f2 = svf(2600.0f, HSR);
    co.br_lp = honepole(fm_minf(4900.0f * tk, 9500.0f));
    co.kp = tau(0.022f);
    co.kd = tau(0.15f);
    co.kck = onepole(1100.0f);
    co.sd = tau(0.050f);
    co.snd = tau(0.070f);
    co.i1 = fstep(205.0f);
    co.i2 = fstep(342.0f);
    co.sf = svf(3100.0f, EN_SR);
    co.sh = onepole(500.0f);
    co.blp = onepole(8200.0f * fm_minf(tk, 1.5f));
    co.cyh = onepole(1900.0f);
    co.cyl = onepole(8000.0f * fm_minf(tk, 1.3f));
    for (i = 0; i < 6; i++)
        co.ri[i] = fstep(RIDE_F[i]);
    co.rb1 = fstep(1210.0f);
    co.rb2 = fstep(2870.0f);
    co.rh = onepole(3000.0f);
    co.rl = onepole(8800.0f * fm_minf(tk, 1.4f));
    co.rw = tau(1.1f);
    co.rp = tau(0.045f);
    co.rbd = tau(0.55f);
    co.ec_lp = honepole(2600.0f * fm_sqrtf(tk));
    co.ec_hp = honepole(260.0f);
    co.sp_lp = 0.62f;
    co.pr = honepole(2300.0f);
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
            render_keys(h);
            render_vibes(h);
            render_twang(0, h);
            render_twang(1, h);
            tr_ph = wrap1(tr_ph + (float)h * (6.1f / HSR));
            render_strings(h);
            render_brass(h);
            render_flute(h);
            render_trumpet(h);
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
void en_dbg_hit(int c, int note, float v)
{
    (void)note;
    if (c == 'W')
        swell_on(v, (int32_t)(1.5f * EN_SR));
    else
        drum_on(c, v);
}
void en_dbg_lead(int who, int note, float vel, float sec, int orn)
{
    en_who = (uint8_t)who;
    lead_on(who, 0, note, vel, (int32_t)(sec * EN_SR), orn);
}
void en_dbg_bass(int note, float vel, float sec) { bass_on(note, vel, (int32_t)(sec * EN_SR)); }
void en_dbg_pad(int brass, const int *notes, int n, float vel, float sec, int how)
{
    int i;
    for (i = 0; i < n && i < 4; i++)
        if (brass)
            brass_on(i, notes[i], vel, (int32_t)(sec * EN_SR), how);
        else
            sec_on(&st[i], notes[i], vel, (int32_t)(sec * EN_SR), 0.12f, how);
}
#endif
