/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * LONG STRAIGHT ROAD: ashtonwallen, 2026 */
/* The instrument (road.h). One compilation unit, -O2: this file (the parameters, the presets, the voices, the echo
 * and room, the render), the written music (road_songs.c) and the arranger (road_band.c). The command queue and the
 * render's shape are AMB-1's; the guitar strings began as LOOP GUITAR's. */
#include "road.h"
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
    {"Tempo", 90, 170, 144}, {"Tunes", 0, 100, 55},  {"Fuzz", 0, 100, 25},  {"Layers", 0, 100, 60},
    {"Tone", 0, 100, 55},    {"Echo", 0, 100, 40},   {"Room", 0, 100, 35},  {"Warmth", 0, 100, 30},
    {"Width", 0, 100, 60},   {"Length", 0, 4, 2},    {"Keys", 0, 1, 0},
    {"Guitar", MIX_OFF, 6, 0}, {"Keys", MIX_OFF, 6, 0}, {"Bass", MIX_OFF, 6, 0}, {"Drums", MIX_OFF, 6, 0},
};
const en_param_t *en_param_info(int i) { return (i >= 0 && i < P_NPARAMS) ? &PARAMS[i] : &PARAMS[0]; }
static const uint8_t LEN_MIN[5] = {8, 12, 16, 20, 30};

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
        put_s(buf, v ? "Organ" : "Guitar");
    } else if (i == P_TUNES && v == 0) {
        put_s(buf, "None");
    } else if (i >= P_GUITAR) {
        if (v <= MIX_OFF)
            put_s(buf, "Off");
        else
            put_s(put_u(put_s(buf, v > 0 ? "+" : v < 0 ? "-" : ""), (uint32_t)(v < 0 ? -v : v)), " dB");
    } else {
        put_u(buf, (uint32_t)(v < 0 ? 0 : v));
    }
}
float en_mix_gain(int v) { return v <= MIX_OFF ? 0.0f : fm_db2lin((float)v); }

static const char *const SECTION_NAME[S_N] = {"Start", "Steady", "Tune", "Lift", "Open", "Out", "End", "Gap"};
const char *en_section_name(int s) { return SECTION_NAME[(unsigned)s < S_N ? s : 0]; }

#include "road_songs.c"
int en_nsongs(void) { return SONG_N; }
const char *en_title(int s) { return SONGS[(unsigned)s < (unsigned)SONG_N ? s : 0].name; }

/* ------------------------------------------------------------ presets --- */
/* the user's nine (Tempo Tunes Fuzz Layers, Tone Echo Room Warmth, Width) and the preset's own: its pieces and plans
 * (XX ends a list), the drum kit, the bass, the tune's voice, the sequencer's wave, its light on the screen, and a
 * trim (tenths of a dB) that evens the presets out */
enum { KT_DRY, KT_SOFT, KT_BOX, KT_N };
enum { BS_PICK, BS_SYNTH };
enum { TV_FLUTE, TV_SOFT, TV_REED, TV_N };
enum { SQ_SAW, SQ_PULSE };
#define XX 255
typedef struct {
    const char *name;
    int16_t v[P_NSTYLE];
    uint8_t song[5], plan[4];
    uint8_t kit, bass, tune, seq, look;
    int8_t trim;
} style_t;
static const style_t STYLES[EN_NSTYLES] = {
    {"Rapeseed", {144, 55, 25, 60, 58, 40, 35, 30, 60},
     {SG_FIELDS, SG_POSTS, SG_LARKS, SG_BALES, XX}, {PL_GUITAR, PL_CLIMB, PL_GUITAR, PL_BEAT},
     KT_DRY, BS_PICK, TV_FLUTE, SQ_SAW, 0, 0},
    {"Concrete Joints", {132, 50, 10, 60, 52, 50, 35, 25, 65},
     {SG_SLIP, SG_VERGES, SG_WIRES, SG_PUMP, XX}, {PL_SEQ, PL_SEQ, PL_ORGAN, XX},
     KT_BOX, BS_SYNTH, TV_SOFT, SQ_SAW, 2, 0},
    {"Fourth Gear", {162, 45, 70, 60, 62, 35, 25, 45, 55},
     {SG_OVERTAKE, SG_LAMPS, SG_SILO, SG_TOLL, XX}, {PL_BEAT, PL_CLIMB, PL_GUITAR, XX},
     KT_DRY, BS_PICK, TV_REED, SQ_PULSE, 3, 0},
    {"Milk Churns", {120, 50, 10, 55, 50, 35, 45, 25, 60},
     {SG_LARKS, SG_FLASK, SG_WINDOW, SG_BEET, XX}, {PL_GUITAR, PL_CLIMB, XX, XX},
     KT_SOFT, BS_PICK, TV_FLUTE, SQ_SAW, 1, 0},
    {"Pylon Choir", {138, 45, 55, 60, 50, 45, 55, 35, 65},
     {SG_WIRES, SG_GRAVEL, SG_TOLL, SG_GRADIENT, XX}, {PL_ORGAN, PL_ORGAN, PL_CLIMB, XX},
     KT_DRY, BS_PICK, TV_REED, SQ_SAW, 4, 0},
    {"Kestrel", {128, 65, 20, 55, 55, 50, 60, 25, 65},
     {SG_FLAT, SG_CANAL, SG_BEET, XX, XX}, {PL_HALF, XX, XX, XX},
     KT_SOFT, BS_PICK, TV_FLUTE, SQ_SAW, 1, 0},
    {"Elbow Out", {150, 60, 30, 65, 64, 30, 30, 35, 60},
     {SG_WINDOW, SG_BALES, SG_POSTS, SG_TOLL, XX}, {PL_BEAT, PL_GUITAR, XX, XX},
     KT_DRY, BS_PICK, TV_FLUTE, SQ_PULSE, 0, 0},
    {"Cat's Eyes", {140, 45, 40, 60, 44, 55, 50, 35, 70},
     {SG_GRADIENT, SG_LAMPS, SG_VERGES, SG_PUMP, XX}, {PL_SEQ, PL_CLIMB, PL_ORGAN, XX},
     KT_BOX, BS_SYNTH, TV_SOFT, SQ_PULSE, 5, 0},
    {"Hard Shoulder", {112, 45, 15, 55, 48, 60, 65, 25, 75},
     {SG_PUMP, SG_SLIP, SG_FLAT, SG_WATER, XX}, {PL_STILL2, XX, XX, XX},
     KT_SOFT, BS_SYNTH, TV_SOFT, SQ_SAW, 5, 0},
    {"Lorry Wake", {156, 40, 85, 55, 52, 35, 30, 55, 50},
     {SG_GRAVEL, SG_OVERTAKE, SG_SILO, SG_KM41, XX}, {PL_BEAT, PL_ORGAN, XX, XX},
     KT_DRY, BS_PICK, TV_REED, SQ_PULSE, 3, 0},
    {"Half Tank", {118, 55, 45, 55, 46, 45, 50, 45, 60},
     {SG_WATER, SG_CANAL, SG_FLASK, XX, XX}, {PL_HALF2, PL_HALF, XX, XX},
     KT_DRY, BS_PICK, TV_SOFT, SQ_SAW, 4, 0},
    {"Picnic Blanket", {100, 60, 0, 50, 58, 40, 55, 15, 65},
     {SG_LARKS, SG_WATER, SG_BEET, SG_POSTS, XX}, {PL_STILL, XX, XX, XX},
     KT_SOFT, BS_PICK, TV_FLUTE, SQ_SAW, 1, 0},
    {"Border Stones", {126, 50, 20, 65, 54, 45, 40, 30, 65},
     {SG_KM41, SG_VERGES, SG_SLIP, SG_LAMPS, XX}, {PL_CLIMB, PL_SEQ, PL_GUITAR, XX},
     KT_DRY, BS_SYNTH, TV_REED, SQ_SAW, 2, 0},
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
volatile uint8_t en_playing, en_phase, en_hold_on, en_song, en_key, en_minor, en_bpm = 144, en_half, en_section;
volatile uint8_t en_nsc, en_sc, en_sckind[EN_MAXSC], en_sclen[EN_MAXSC], en_layer[NLY], en_hits[NHITS];
volatile uint16_t en_pos, en_chord_pcs;
volatile uint32_t en_track_no, en_seed_base = 0x4C535231u, en_track_ms, en_track_len_ms, en_beats;
volatile float en_lead_pitch = 69.0f, en_tune_pitch = 72.0f, en_lead_amp, en_tune_amp, en_beat_pos, en_vu_l, en_vu_r;
volatile uint32_t en_now_ms, en_notes_played, en_tracks_played;
#ifdef EN_HOST
void (*en_dbg_note)(int bar, int step, int note, float vel, int role, int len);
void (*en_dbg_chord)(int bar, const char *name, int root, uint16_t pcs);
void (*en_dbg_mark)(int bar, int part, int section, int unit, const char *what);
int en_dbg_only = -1;                            /* one role alone (R_*), for listening to a voice by itself */
int en_dbg_fast;                                 /* the notes only, no sound (the dump) */
#endif

static int16_t par[P_NPARAMS];
static int style_i;
static uint32_t rng = 0x9E3779B9u, nrng = 0x2545F491u, trng = 1u;
static uint32_t ms_rem, pstart;                  /* pstart: the piece's start on the clock */
static float mixg[4] = {1.0f, 1.0f, 1.0f, 1.0f}; /* the mix levels, smoothed: guitar, keys, bass, drums */
static float tonek = 1.0f, trimg = 1.0f;         /* Tone, as a factor on the filters; the preset's trim */
static float fade = 1.0f, fade_t = 1.0f, fade_rate;
static float lg[NLY], lgt[NLY], lgk[NLY];        /* how far in each layer is, where it is going, how fast (a block) */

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
enum { W_SAW, W_PUL, W_FUZZ, W_BOW, W_ORG, W_FLUTE, W_SOFT, W_REED, W_N };
#define WN 512
#define WB 4
static int16_t WT[W_N][WB][WN + 1] EN_POOL;
static const uint8_t WB_H[WB] = {40, 20, 10, 5};
#define WSCALE (1.0f / 12000.0f)                 /* the tables' rms 0.5 */
static float wave_amp(int w, int n, float f0)    /* harmonic n's level; f0: about where the table is played (Hz) */
{
    static const float BOW[6] = {1.0f, 0.52f, 0.33f, 0.19f, 0.12f, 0.08f};
    static const float ORG[10] = {1.0f, 0.72f, 0.40f, 0.36f, 0.14f, 0.20f, 0.07f, 0.15f, 0.03f, 0.05f};
    static const float FLU[5] = {1.0f, 0.36f, 0.19f, 0.06f, 0.03f};
    static const float RED[9] = {1.0f, 0.55f, 0.70f, 0.30f, 0.38f, 0.16f, 0.15f, 0.08f, 0.06f};
    float x = (float)n, r = 1.0f / x, hz = x * f0, a;
    int odd = n & 1;
    switch (w) {
    case W_SAW: return r;
    case W_PUL: return r * fm_sinf(FM_PI * x * 0.31f);
    case W_FUZZ:                                 /* a squashed string through a guitar speaker */
        a = fm_powf(x, -0.54f) * (odd ? 1.0f : 0.62f);
        a *= 1.0f + 0.7f * fm_expf(-(hz - 1500.0f) * (hz - 1500.0f) * (1.0f / 900000.0f));
        r = hz * (1.0f / 4200.0f);
        r *= r;
        return a / (1.0f + r * r);
    case W_BOW: return n <= 6 ? BOW[n - 1] : 0.0f;
    case W_ORG: return n <= 10 ? ORG[n - 1] : 0.0f;
    case W_FLUTE: return n <= 5 ? FLU[n - 1] : 0.0f;
    case W_SOFT: return odd ? r * fm_sqrtf(r) : 0.12f * r;
    default: return n <= 9 ? RED[n - 1] : 0.0f;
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
                float a = wave_amp(w, n, f0) * (1.0f - 0.35f * (float)n / (float)WB_H[b]);   /* (a softer edge) */
                int ofs = w == W_FUZZ ? (n * n * 23) & (SN - 1) : 0;   /* (phases spread: a lower peak) */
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

/* filter settings that only follow the knobs and the kit: worked out when one of those changes (coefs) */
static struct {
    float ch_hp, ch_a, ch_b, ch_pr, ek07, ek12;
    float org_a, org_r, org_hp;
    float ba_hp, ba_a, ba_b;
    float kp, kd, kck, sd, snd, i1, i2, sf, sh, hha, cya, pd, wd, cd, cca, td, tf, blp, ha;
    float ec_lp, ec_hp, lv_rel, lv_att, hp_a, ta;
} co;
static int dirty = 1;

#define BLK 256
#define SUB 32
static float bufl[BLK], bufr[BLK], rsend[BLK], esend[BLK], tb0[BLK];

/* ------------------------------------------------------------ strings --- */
/* a plucked string: a delay line a period long tuned by an allpass, a two-tap loss filter, struck with shaped noise;
 * heard by a pickup partway along (a comb). The chiming guitar has six, three more for the keys; the bass two */
#define KG_N 1024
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
#define NKEYSTR 3
static float kg_buf[NSTR + NKEYSTR][KG_N] EN_POOL;
static float kb_buf[2][KB_N] EN_POOL;
static ks_t gs[NSTR + NKEYSTR], bs[2];
static int bs_cur;

static void ks_pluck(ks_t *v, float note, float vel, int32_t gate, float bright, float t60, float pick, float pickup, float edge)
{
    float f0 = mtof(note), per = EN_SR / f0, a, lp = 0.0f, mean = 0.0f, d, rq = 1.0f / pick, rp = 1.0f / (1.0f - pick), e1 = 1.0f - edge, e2 = -edge * pick * rp;
    float rper = 1.0f / per;
    int n, len, M = v->m;
    v->dk = v->last;                             /* the note it cuts off: let down over a few milliseconds */
    v->b = 0.30f - 0.24f * bright;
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

/* ------------------------------------------------------------- chime --- */
/* the chiming guitar's amp: a low cut, a touch of drive, a speaker with some air left on it; then a slow chorus */
static float ch_hp, ch_lp1, ch_lp2, ch_pr, ch_ph, ch_hpp;
#define CB_N 1024
static float ch_b[CB_N] EN_POOL, org_b[CB_N] EN_POOL;
static int cb_w;

static float ch_sw;                              /* the picking hand moves slowly between the bridge and the neck */
static void chime_on(int s, int note, float vel)
{
    float br = 0.36f + 0.60f * pf(P_TONE) + 0.12f * sn(ch_sw);
    if (s < 0 || s >= NSTR || !note)
        return;
    ks_pluck(&gs[s], (float)note, vel, 0, fm_clampf(br, 0.0f, 1.0f),
             fm_clampf(7.5f * fm_exp2f(-((float)note - 40.0f) * (1.0f / 20.0f)), 1.8f, 7.5f), 0.15f + 0.03f * sn(ch_sw), 0.23f, 0.75f);
    en_notes_played++;
}
static void render_chime(uint32_t n)
{
    int i;
    uint32_t j;
    float lv = 0.70f * mixg[0] * fade, ek = co.ek07, hp = co.ch_hp, ca = co.ch_a, cb = co.ch_b, pra = co.ch_pr;
    float w = pf(P_WIDTH), dep = 0.55f * w + 0.15f, any = 0.0f, d0, d1, s0, s1;
    ch_sw = wrap1(ch_sw + (float)n * (1.0f / (26.0f * EN_SR)));
    for (j = 0; j < n; j++)
        tb0[j] = 0.0f;
    for (i = 0; i < NSTR + NKEYSTR; i++)
        if (gs[i].on) {
            ks_run(&gs[i], tb0, n, ek, 0.25f);
            any = 1.0f;
        }
    if (any == 0.0f && fm_fabsf(ch_lp2) < 1e-6f && ch_hpp > 3.0f * EN_SR) {
        cb_w = (cb_w + (int)n) & (CB_N - 1);
        return;
    }
    ch_hpp = any > 0.0f ? 0.0f : ch_hpp + (float)n;
    d0 = 330.0f + 92.0f * sn(ch_ph);             /* (the chorus: straight lines over so short a block) */
    d1 = 380.0f - 92.0f * sn(ch_ph + 0.13f);
    ch_ph = wrap1(ch_ph + 0.55f / EN_SR * (float)n);
    s0 = (330.0f + 92.0f * sn(ch_ph) - d0) / (float)n;
    s1 = (380.0f - 92.0f * sn(ch_ph + 0.13f) - d1) / (float)n;
    for (j = 0; j < n; j++) {
        float x = tb0[j], y, d, l, r, fr;
        int ri;
        ch_hp += (x - ch_hp) * hp;
        x = softclip((x - ch_hp) * 0.62f) * 0.9f;
        ch_lp1 += (x - ch_lp1) * ca;
        ch_lp2 += (ch_lp1 - ch_lp2) * cb;
        ch_pr += (ch_lp2 - ch_pr) * pra;
        y = (ch_lp2 + (ch_lp2 - ch_pr) * 0.8f) * lv;
        ch_b[cb_w] = y;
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
        bufl[j] += y * (0.84f + 0.10f * w) + l * dep;
        bufr[j] += y * (0.84f - 0.26f * w) + r * dep;
        esend[j] += y * 0.50f;
        rsend[j] += y * 0.38f;
    }
}

/* -------------------------------------------------------------- lead --- */
/* the other guitar: a held note, slid into, from a clean bowed sound to fuzz (Fuzz), its octave blooming as the amp
 * catches it; the second voice plays in harmony. The tune's voice is a third of the same kind, with breath */
typedef struct {
    float ph, ph2, cur, tgt, gk;                 /* phases; the pitch now, where it goes, the glide (a sub-block) */
    float env, vel, att, rel, lp1, lp2, bl;      /* bl: the bloom */
    float vph, drift, held;
    float nb, nl;                                /* the breath's band */
    int32_t gate;
    const int16_t *t0;
    uint8_t on;
} sv_t;
static sv_t ld[2], tv;
static int16_t LMIX[WB][WN + 1] EN_POOL;         /* the lead's wave: bowed and fuzz, mixed by Fuzz */
static float lmix_g;
static void lead_wave(void)
{
    int b, i;
    float mz = fm_sqrtf(pf(P_FUZZ)), a = 1.0f - 0.8f * mz, c = 0.95f * mz;
    lmix_g = 1.0f / fm_sqrtf(1.0f + 0.55f * mz);
    for (b = 0; b < WB; b++)
        for (i = 0; i <= WN; i++)
            LMIX[b][i] = (int16_t)fm_clampf((float)WT[W_BOW][b][i] * a + (float)WT[W_FUZZ][b][i] * c, -32000.0f, 32000.0f);
}
static int tune_i;

static void sv_note(sv_t *v, int note, float vel, int32_t gate, float glide, float att, float rel, int w0)
{
    int b = wband((float)note), leg = v->on && v->gate > -(int32_t)(0.03f * EN_SR) && v->env > 0.02f;
    v->tgt = (float)note;
    if (!leg) {
        if (!v->on || v->env < 0.01f)
            v->env = 0.0f;
        v->cur = (float)note - (glide > 0.07f ? 0.7f : 0.0f);   /* (a long note scooped into from just below) */
        v->held = 0.0f;
        v->bl = 0.0f;
    }
    v->gk = 1.0f - fm_expf(-(float)SUB / (fm_maxf(glide, 0.004f) * EN_SR));
    v->vel = vel;
    v->att = 1.0f - tau(leg ? att * 0.5f : att);
    v->rel = 1.0f - tau(rel);
    v->gate = gate;
    v->t0 = WT[w0][b];
    v->on = 1;
    en_notes_played++;
}
static void lead_on(int i, int note, float vel, int32_t gate)
{
    int longish = gate > (int32_t)(0.42f * EN_SR);
    sv_note(&ld[i], note, vel, gate, longish ? 0.055f : 0.018f, 0.045f - 0.025f * pf(P_FUZZ), 0.22f, W_BOW);
    ld[i].t0 = LMIX[wband((float)note)];
}
static void tune_on(int note, float vel, int32_t gate)
{
    if (tune_i == TV_FLUTE)
        sv_note(&tv, note, vel, gate, 0.010f, 0.035f, 0.10f, W_FLUTE);
    else if (tune_i == TV_SOFT)
        sv_note(&tv, note, vel, gate, 0.022f, 0.022f, 0.20f, W_SOFT);
    else
        sv_note(&tv, note, vel, gate, 0.012f, 0.028f, 0.12f, W_REED);
}
/* the envelope and pitch for a sub-block: the amplitude's target, the phase step */
static float sv_step(sv_t *v, uint32_t m, float vib, float *et)
{
    float p;
    v->cur += (v->tgt - v->cur) * v->gk;
    v->held += (float)m * (1.0f / EN_SR);
    v->vph = wrap1(v->vph + 5.1f * (float)m / EN_SR);
    v->drift += (noise() - v->drift) * 0.004f;
    p = v->cur + vib * fm_clampf((v->held - 0.35f) * 1.6f, 0.0f, 1.0f) * sn(v->vph) + v->drift * 0.5f;
    *et = v->gate > 0 ? v->vel : 0.0f;
    v->gate -= (int32_t)m;
    if (v->gate < 0 && v->env < 2e-4f)
        v->on = 0;
    return p;
}

static void render_lead(uint32_t n)
{
    int i;
    uint32_t j0, j;
    float fz = pf(P_FUZZ), lv = mixg[0] * fade, w = pf(P_WIDTH);
    for (i = 0; i < 2; i++) {
        sv_t *v = &ld[i];
        float gl, gr, mz = fm_sqrtf(fz);
        if (!v->on)
            continue;
        gl = (i ? 1.0f - 0.40f * w : 1.0f + 0.10f * w) * (i ? 0.66f : 1.0f);
        gr = (i ? 1.0f + 0.40f * w : 1.0f - 0.10f * w) * (i ? 0.66f : 1.0f);
        for (j0 = 0; j0 < n; j0 += SUB) {
            uint32_t m = n - j0 < SUB ? n - j0 : SUB;
            float et, p = sv_step(v, m, 0.15f, &et), inc = mtof(p) * (1.0f / EN_SR), env = v->env, a;
            float ek = et > env ? v->att : v->rel, i2 = inc * 1.0026f, ph = v->ph, ph2 = v->ph2, l1 = v->lp1, l2 = v->lp2;
            float bt = et > 0.0f && v->held > 0.6f ? 0.30f + 0.15f * fz : 0.0f, g = lv * lmix_g * 0.235f;
            const int16_t *t0 = v->t0;
            a = onepole(fm_clampf((1500.0f + 2600.0f * env + 5000.0f * fz) * tonek, 500.0f, 9000.0f));
            v->bl += (bt - v->bl) * fm_minf((float)m / (1.1f * EN_SR), 1.0f);
            g *= 1.0f - 0.22f * fm_clampf(v->held * 0.3f, 0.0f, 1.0f);   /* (a held note sinks back a little) */
            for (j = j0; j < j0 + m; j++) {
                float y = (wt(t0, ph) + mz * 0.7f * wt(t0, ph2)) * WSCALE;
                y += v->bl * sn(2.0f * ph);
                ph = wrap1(ph + inc);
                ph2 = wrap1(ph2 + i2);
                l1 += (y - l1) * a;
                l2 += (l1 - l2) * a;
                env += (et - env) * ek;
                y = l2 * env * g;
                bufl[j] += y * gl;
                bufr[j] += y * gr;
                esend[j] += y * 0.55f;
                rsend[j] += y * 0.55f;
            }
            v->ph = ph, v->ph2 = ph2, v->lp1 = l1, v->lp2 = l2, v->env = env;
            if (!i) {
                en_lead_pitch = p;
                en_lead_amp = env;
            }
        }
    }
    if (!ld[0].on)
        en_lead_amp = 0.0f;
}
static void render_tune(uint32_t n)
{
    uint32_t j0, j;
    sv_t *v = &tv;
    int fl = tune_i == TV_FLUTE;
    float lv = mixg[1] * fade * (fl ? 0.31f : tune_i == TV_SOFT ? 0.26f : 0.24f), w = pf(P_WIDTH);
    float gl = 1.0f - 0.22f * w, gr = 1.0f + 0.22f * w;
    if (!v->on) {
        en_tune_amp = 0.0f;
        return;
    }
    for (j0 = 0; j0 < n; j0 += SUB) {
        uint32_t m = n - j0 < SUB ? n - j0 : SUB;
        float et, p = sv_step(v, m, fl ? 0.13f : 0.09f, &et), hz = mtof(p), inc = hz * (1.0f / EN_SR), env = v->env;
        float ek = et > env ? v->att : v->rel, ph = v->ph, ph2 = v->ph2, l1 = v->lp1, l2 = v->lp2, br, f, i2 = inc * 1.0031f;
        float a = onepole(fm_clampf((fl ? 3600.0f : 1500.0f + 2400.0f * env) * tonek, 600.0f, 9000.0f));
        float trem = 1.0f - (fl ? 0.14f : 0.05f) * fm_clampf((v->held - 0.35f) * 1.6f, 0.0f, 1.0f) * (0.5f + 0.5f * sn(v->vph + 0.2f));
        br = fl ? 0.060f + 0.26f * fm_expf(-v->held * 24.0f) : 0.0f;   /* the breath: a chiff, then a little air */
        f = 2.0f * fm_sinf(FM_PI * fm_clampf(hz * 2.0f, 300.0f, 5000.0f) / EN_SR);
        for (j = j0; j < j0 + m; j++) {
            float y = (wt(v->t0, ph) + (fl ? 0.0f : 0.7f * wt(v->t0, ph2))) * WSCALE;
            ph = wrap1(ph + inc);
            ph2 = wrap1(ph2 + i2);
            if (br > 0.0f) {
                v->nl += f * v->nb;
                v->nb += f * (noise() - v->nl - 0.5f * v->nb);
                y += v->nb * br;
            }
            l1 += (y - l1) * a;
            l2 += (l1 - l2) * a;
            env += (et - env) * ek;
            y = l2 * env * lv * trem;
            bufl[j] += y * gl;
            bufr[j] += y * gr;
            esend[j] += y * 0.50f;
            rsend[j] += y * 0.55f;
        }
        v->ph = ph, v->ph2 = ph2, v->lp1 = l1, v->lp2 = l2, v->env = env;
        en_tune_pitch = p;
        en_tune_amp = env;
    }
}

/* ------------------------------------------------------------- organ --- */
/* a transistor organ: a voice a note, one filter for all (the swell pedal), a rotary speaker: slow, and quick in the
 * lifts */
#define NOV 9
typedef struct {
    float ph, inc, env, et;
    const int16_t *t;
    uint8_t on, note, player;
} ov_t;
static ov_t ov[NOV];
static float org_open = 0.3f, org_opent = 0.3f, org_l1, org_l2, org_hp, rot_ph, rot_sp = 0.8f, rot_t = 0.8f;
static float chop = 1.0f, chop_t = 1.0f;         /* the chords chopped in eighths */

static void organ_key(int note, int player)
{
    int i, b = -1;
    for (i = 0; i < NOV; i++)
        if (ov[i].on && ov[i].note == note && ov[i].player == player) {
            ov[i].et = 1.0f;
            return;
        }
    for (i = 0; i < NOV && b < 0; i++)
        if (!ov[i].on)
            b = i;
    for (i = 0; i < NOV && b < 0; i++)
        if (ov[i].et == 0.0f)
            b = i;
    if (b < 0)
        return;
    ov[b].note = (uint8_t)note;
    ov[b].player = (uint8_t)player;
    ov[b].inc = mtof((float)note) * (1.0f / EN_SR);
    ov[b].t = WT[W_ORG][wband((float)note)];
    ov[b].et = 1.0f;
    if (!ov[b].on)
        ov[b].env = 0.0f;
    ov[b].on = 1;
    en_notes_played++;
}
static void organ_chord(const uint8_t *nt)       /* the fingers move to the new chord; notes in both are held */
{
    int i, k;
    for (i = 0; i < NOV; i++)
        if (ov[i].on && !ov[i].player) {
            int keep = 0;
            for (k = 0; k < 4; k++)
                keep |= nt[k] == ov[i].note;
            if (!keep)
                ov[i].et = 0.0f;
        }
    for (k = 0; k < 4; k++)
        if (nt[k])
            organ_key(nt[k], 0);
}
static void organ_up(int player, int note)       /* note < 0: all of them */
{
    int i;
    for (i = 0; i < NOV; i++)
        if (ov[i].on && ov[i].player == player && (note < 0 || ov[i].note == note))
            ov[i].et = 0.0f;
}
static void render_organ(uint32_t n)
{
    int i, any = 0;
    uint32_t j;
    float lv = 0.100f * mixg[1] * fade, a = co.org_a, r = co.org_r, lay = lg[LY_ORGAN], w = pf(P_WIDTH);
    float fc = onepole(fm_clampf((900.0f + 4600.0f * org_open * org_open) * tonek, 300.0f, 9000.0f)), hp = co.org_hp;
    float ck = 1.0f - tau(chop_t > chop ? 0.004f : 0.035f), am = 0.10f + 0.12f * w;
    org_open += (org_opent - org_open) * fm_minf((float)n / (3.0f * EN_SR), 1.0f);
    rot_sp += (rot_t - rot_sp) * fm_minf((float)n / (1.1f * EN_SR), 1.0f);
    for (j = 0; j < n; j++)
        tb0[j] = 0.0f;
    for (i = 0; i < NOV; i++) {
        ov_t *v = &ov[i];
        float env = v->env, et = v->et, ek = et > env ? a : r, ph = v->ph, inc = v->inc;
        float g = v->player ? WSCALE * 1.3f : WSCALE * lay;
        const int16_t *t = v->t;
        if (!v->on)
            continue;
        any = 1;
        for (j = 0; j < n; j++) {
            env += (et - env) * ek;
            tb0[j] += wt(t, ph) * env * g;
            ph = wrap1(ph + inc);
        }
        v->ph = ph, v->env = env;
        if (et == 0.0f && env < 1e-4f)
            v->on = 0;
    }
    if (!any && fm_fabsf(org_l2) < 1e-6f)
        return;
    for (j = 0; j < n; j++) {
        float y, d, l, rr, fr, s;
        int ri, k = (int)(j + 1u);
        chop += (chop_t - chop) * ck;
        org_l1 += (tb0[j] - org_l1) * fc;
        org_l2 += (org_l1 - org_l2) * fc;
        org_hp += (org_l2 - org_hp) * hp;
        y = (org_l2 - org_hp) * lv * chop;
        k = (cb_w + k - (int)n - 1) & (CB_N - 1);  /* (the chorus's write place, this block's) */
        org_b[k] = y;
        rot_ph = wrap1(rot_ph + rot_sp / EN_SR);
        s = sn(rot_ph);
        d = 46.0f + 20.0f * s;
        ri = (int)d;
        fr = d - (float)ri;
        l = org_b[(k - ri) & (CB_N - 1)];
        l += (org_b[(k - ri - 1) & (CB_N - 1)] - l) * fr;
        d = 46.0f - 20.0f * s;
        ri = (int)d;
        fr = d - (float)ri;
        rr = org_b[(k - ri) & (CB_N - 1)];
        rr += (org_b[(k - ri - 1) & (CB_N - 1)] - rr) * fr;
        bufl[j] += l * (0.70f + am * s) + y * 0.55f;
        bufr[j] += rr * (0.70f - am * s) + y * 0.55f;
        rsend[j] += y * 0.60f;
        esend[j] += y * 0.08f;
    }
}

/* --------------------------------------------------------- sequencer --- */
static struct {
    float ph, ps, cur, tgt, inc, gk, env, fe, adec, fdec, vel, z1, z2;
    int32_t gate;
    const int16_t *t;
    uint8_t on;
} sq;
static float seq_cut = 0.2f, seq_cutt = 0.2f, seq_lfo;   /* how far its filter is open, 0..1 */
static int seq_w = W_SAW;

static void seq_on(int note, float vel, int32_t gate, int slide)
{
    sq.tgt = (float)note;
    if (!sq.on || !slide)
        sq.cur = sq.tgt;
    sq.gk = slide ? 0.25f : 1.0f;
    sq.t = WT[seq_w][wband((float)note + 3.0f)];
    sq.vel = vel;
    sq.fe = 1.0f;
    sq.gate = gate;
    sq.on = 1;
    sq.adec = 1.0f - tau(0.16f);
    sq.fdec = tau(0.075f + 0.10f * seq_cut);
    en_notes_played++;
}
static void render_seq(uint32_t n)
{
    uint32_t j0, j;
    float lv = 0.24f * mixg[1] * fade * lg[LY_SEQ], w = pf(P_WIDTH), gl = 1.0f - 0.42f * w, gr = 1.0f + 0.42f * w;
    seq_lfo = wrap1(seq_lfo + 0.045f * (float)n / EN_SR);
    seq_cut += (seq_cutt - seq_cut) * fm_minf((float)n / (7.0f * EN_SR), 1.0f);
    if (!sq.on)
        return;
    for (j0 = 0; j0 < n; j0 += SUB) {
        uint32_t m = n - j0 < SUB ? n - j0 : SUB;
        float et = sq.gate > 0 ? sq.vel : 0.0f, ek = et > sq.env ? 1.0f - tau(0.0022f) : sq.gate > 0 ? sq.adec : 1.0f - tau(0.045f);
        float open = fm_clampf(seq_cut + 0.07f * sn(seq_lfo), 0.0f, 1.0f), fc, g, k, a1, a2, a3, inc;
        sq.cur += (sq.tgt - sq.cur) * sq.gk;
        inc = mtof(sq.cur) * (1.0f / EN_SR);
        fc = fm_clampf(190.0f * fm_exp2f(3.6f * open + (1.1f + 1.3f * open) * sq.fe) * (0.6f + 0.4f * tonek), 120.0f, 9500.0f);
        g = fm_tanf(FM_PI * fc / EN_SR);         /* a state-variable low pass (trapezoidal), a little resonance */
        k = 0.95f - 0.35f * open;
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
        if (sq.gate > 0)
            et *= 0.55f + 0.45f * sq.fe;
        for (j = j0; j < j0 + m; j++) {
            float x = wt(sq.t, sq.ph) * WSCALE + 0.30f * sn(sq.ps), v1, v2, v3, y;
            sq.ph = wrap1(sq.ph + inc);
            sq.ps = wrap1(sq.ps + inc * 0.5f);
            v3 = x - sq.z2;
            v1 = a1 * sq.z1 + a2 * v3;
            v2 = sq.z2 + a2 * sq.z1 + a3 * v3;
            sq.z1 = 2.0f * v1 - sq.z1;
            sq.z2 = 2.0f * v2 - sq.z2;
            sq.env += (et - sq.env) * ek;
            sq.fe *= sq.fdec;
            y = v2 * sq.env * lv;
            bufl[j] += y * gl;
            bufr[j] += y * gr;
            esend[j] += y * 0.38f;
            rsend[j] += y * 0.22f;
        }
        sq.gate -= (int32_t)m;
        if (sq.gate < 0 && sq.env < 1e-4f) {
            sq.on = 0;
            return;
        }
    }
}

/* -------------------------------------------------------------- bass --- */
static int bass_i;
static struct {
    float ph, ps, inc, env, fe, vel, l1, l2;
    int32_t gate;
    const int16_t *t;
    uint8_t on;
} sb;
static float ba_lp1, ba_lp2, ba_hp;

static void bass_on(int note, float vel, int32_t gate)
{
    while (note < 28)
        note += 12;
    while (note > 55)
        note -= 12;
    if (bass_i == BS_PICK) {                     /* two strings in turn, the last one damped as the next is picked */
        if (bs[bs_cur].on)
            ks_damp(&bs[bs_cur], 0.05f);
        bs_cur ^= 1;
        ks_pluck(&bs[bs_cur], (float)note, vel, gate, 0.42f + 0.40f * vel * (0.5f + 0.5f * tonek), 3.2f, 0.14f, 0.15f, 0.40f);
    } else {
        sb.inc = mtof((float)note) * (1.0f / EN_SR);
        sb.t = WT[W_SAW][0];
        sb.vel = vel;
        sb.fe = 1.0f;
        sb.gate = gate;
        sb.on = 1;
    }
    en_hits[HIT_BASS]++;
    en_notes_played++;
}
static void render_bass(uint32_t n)
{
    uint32_t j;
    float lv = mixg[2] * fade, drive = 1.0f + 1.6f * pf(P_WARMTH) + 0.8f * pf(P_FUZZ), id, hp = co.ba_hp, ek = co.ek12;
    if (bass_i == BS_PICK) {
        float a = co.ba_a, b = co.ba_b;
        if (!bs[0].on && !bs[1].on && fm_fabsf(ba_lp2) < 1e-6f)
            return;
        for (j = 0; j < n; j++)
            tb0[j] = 0.0f;
        ks_run(&bs[0], tb0, n, ek, 0.07f);
        ks_run(&bs[1], tb0, n, ek, 0.07f);
        id = 0.86f / fm_sqrtf(drive);
        for (j = 0; j < n; j++) {
            float x = tb0[j];
            ba_hp += (x - ba_hp) * hp;
            x = softclip((x - ba_hp) * drive * 0.55f) * id;
            ba_lp1 += (x - ba_lp1) * b;
            ba_lp2 += (ba_lp1 - ba_lp2) * a;
            x = (ba_lp2 * 0.72f + ba_lp1 * 0.28f) * lv * 1.05f;
            bufl[j] += x;
            bufr[j] += x;
            rsend[j] += x * 0.03f;
        }
    } else {
        float fd = tau(0.11f), rel = 1.0f - tau(0.03f), at = 1.0f - tau(0.003f), sus = 1.0f - tau(0.25f);
        if (!sb.on)
            return;
        id = 1.0f / fm_sqrtf(drive);
        for (j = 0; j < n; j++) {
            float et = sb.gate > 0 ? sb.vel * (0.72f + 0.28f * sb.fe) : 0.0f, x, c;
            sb.gate--;
            sb.env += (et - sb.env) * (et > sb.env ? at : sb.gate > 0 ? sus : rel);
            sb.fe *= fd;
            c = 0.030f + 0.11f * sb.fe * (0.5f + 0.5f * tonek);
            x = wt(sb.t, sb.ph) * WSCALE;
            sb.l1 += (x - sb.l1) * c;
            sb.l2 += (sb.l1 - sb.l2) * c;
            x = (sb.l2 * 0.95f + 0.55f * sn(sb.ph)) * sb.env;
            sb.ph = wrap1(sb.ph + sb.inc);
            x = softclip(x * drive * 0.7f) * id * lv * 0.33f;
            bufl[j] += x;
            bufr[j] += x;
            rsend[j] += x * 0.03f;
        }
        if (sb.gate < 0 && sb.env < 1e-4f)
            sb.on = 0;
    }
}

/* ------------------------------------------------------------- drums --- */
/* the kit: dry and close, as it was recorded then: a damped kick, a short flat snare, straight hats, a ride with a
 * clear stick; the soft kit has a side-stick and a shaker, the box an early rhythm machine's thin sounds */
static int kit_i;
typedef struct {
    float kf0, kf1, kpd, kdec, kclk;             /* kick: from, to (Hz), the fall, the length (s), the beater */
    float sf, sdec, snz, sndec, sbp;             /* snare: pitch, body (s), its wires: how much, how long (s), colour */
    float hdec, hodec, hmet;                     /* hats: shut, open (s), how much metal */
} kit_t;
static const kit_t KIT[KT_N] = {
    {132.0f, 56.0f, 0.015f, 0.062f, 1.30f, 196.0f, 0.060f, 1.05f, 0.080f, 1900.0f, 0.030f, 0.20f, 0.42f},
    {108.0f, 52.0f, 0.020f, 0.080f, 0.60f, 420.0f, 0.022f, 0.45f, 0.042f, 2600.0f, 0.022f, 0.16f, 0.25f},
    {150.0f, 60.0f, 0.012f, 0.055f, 0.50f, 236.0f, 0.045f, 0.85f, 0.060f, 2900.0f, 0.020f, 0.14f, 0.60f},
};
static struct {
    float ph, f, amp, clk, clp;
} kk;
static struct {
    float p1, p2, amp, nz, snap, lo, bd, hp;
} sr_;
static struct {
    float amp, dec, hp1, hp2, env;
    uint32_t ph[4];
} hh;
static struct {
    float ping, wash, crash, hp1, hp2, clp;
    uint32_t p[3];
} cy;
static struct {
    float amp, lo, bd;
} tm;
#define HZ32(f) (uint32_t)((f) * (4294967296.0 / 44100.0))
static const uint32_t MET[4] = {HZ32(5233), HZ32(6412), HZ32(7867), HZ32(9011)}, RID[3] = {HZ32(3310), HZ32(4787), HZ32(6283)};
static inline float psin(uint32_t ph)            /* near enough a sine, from a phase that wraps by itself */
{
    float x = (float)(int32_t)ph * (1.0f / 2147483648.0f);
    return 4.0f * x * (1.0f - fm_fabsf(x));
}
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
        en_hits[HIT_HAT]++;
        break;
    case 'r':
        cy.ping = v;
        cy.wash = fm_minf(cy.wash + v * 0.30f, 0.9f);
        en_hits[HIT_HAT]++;
        break;
    case 'c': cy.crash = v; break;
    case 't': tm.amp = v; break;                 /* tambourine, or the soft kit's shaker */
    default: break;
    }
}
static void render_drums(uint32_t n)
{
    const kit_t *k = &KIT[kit_i];
    uint32_t j;
    float lv = mixg[3] * fade, w = pf(P_WIDTH);
    float kp = co.kp, kd = co.kd, ck = co.kck, sd = co.sd, snd = co.snd, i1 = co.i1, i2 = co.i2, sf = co.sf, sh = co.sh;
    float hha = co.hha, cya = co.cya, pd = co.pd, wd = co.wd, cd = co.cd, ca = co.cca, td = co.td, tf = co.tf, blp = co.blp;
    float ha = co.ha, hm = k->hmet * 0.25f, hn = 1.0f - 0.5f * k->hmet;
    float hl = 0.92f - 0.16f * w, hr = 0.92f + 0.20f * w, rl = 0.92f + 0.22f * w, rr = 0.92f - 0.18f * w;
    int cyon = cy.ping > 1e-4f || cy.wash > 1e-4f || cy.crash > 1e-4f, hhon = hh.amp > 1e-4f, sron = sr_.nz > 1e-4f || sr_.amp > 1e-4f;
    int kkon = kk.amp > 1e-4f, tmon = tm.amp > 1e-4f;
    if (!cyon && !hhon && !sron && !kkon && !tmon)
        return;
    for (j = 0; j < n; j++) {
        float c = 0.0f, h = 0.0f, r = 0.0f, rs = 0.0f, x, y, nz = noise();
        if (kkon) {
            kk.f = k->kf1 + (kk.f - k->kf1) * kp;
            kk.ph = wrap1(kk.ph + kk.f * (1.0f / EN_SR));
            kk.clp += (nz * kk.clk - kk.clp) * ck;
            c += softclip(sn(kk.ph) * kk.amp * 1.25f) * 0.52f + kk.clp * 0.40f;
            kk.amp *= kd;
            kk.clk *= 0.988f;
        }
        if (sron) {
            x = noise();
            sr_.lo += sf * sr_.bd;
            y = x - sr_.lo - 1.3f * sr_.bd;
            sr_.bd += sf * y;
            y = (sr_.bd * 0.95f + y * 0.15f) * (sr_.nz + 0.7f * sr_.snap) * k->snz;
            sr_.hp += (y - sr_.hp) * sh;
            y = (y - sr_.hp) * 0.80f + (sn(sr_.p1) + 0.6f * sn(sr_.p2)) * sr_.amp * 0.36f;
            sr_.p1 = wrap1(sr_.p1 + i1);
            sr_.p2 = wrap1(sr_.p2 + i2);
            sr_.amp *= sd;
            sr_.nz *= snd;
            sr_.snap *= 0.9965f;
            c += y;
            rs += y * 0.26f;
        }
        if (hhon) {
            float m = 0.0f;
            int i;
            for (i = 0; i < 4; i++) {
                hh.ph[i] += MET[i];
                m += hh.ph[i] >> 31 ? hm : -hm;
            }
            x = nz * hn + m;
            hh.hp1 += (x - hh.hp1) * hha;
            x -= hh.hp1;
            hh.hp2 += (x - hh.hp2) * hha;
            hh.env += (1.0f - hh.env) * ha;
            h = (x - hh.hp2) * hh.amp * hh.env * 0.40f;
            hh.amp *= hh.dec;
            rs += h * 0.05f;
        }
        if (cyon) {
            float p = psin(cy.p[0]) + 0.8f * psin(cy.p[1]) + 0.55f * psin(cy.p[2]);
            cy.p[0] += RID[0];
            cy.p[1] += RID[1];
            cy.p[2] += RID[2];
            x = nz;
            cy.hp1 += (x - cy.hp1) * cya;
            x -= cy.hp1;
            cy.hp2 += (x - cy.hp2) * cya;
            x -= cy.hp2;
            cy.clp += (x - cy.clp) * ca;
            r = p * (cy.ping * 0.062f + cy.wash * 0.010f) + cy.clp * (cy.wash * 0.080f + cy.crash * 0.34f + cy.ping * 0.035f);
            cy.ping *= pd;
            cy.wash *= wd;
            cy.crash *= cd;
            rs += r * 0.18f;
        }
        if (tmon) {
            x = nz;
            tm.lo += tf * tm.bd;
            y = x - tm.lo - 0.9f * tm.bd;
            tm.bd += tf * y;
            y = tm.bd * tm.amp * 0.20f;
            tm.amp *= td;
            h += y;
            rs += y * 0.12f;
        }
        dr_lp += (c - dr_lp) * blp;
        bufl[j] += (dr_lp + h * hl + r * rl) * lv;
        bufr[j] += (dr_lp + h * hr + r * rr) * lv;
        rsend[j] += rs * lv;
    }
}

/* ------------------------------------------------------------- space --- */
/* the echo and the room run at half the rate: both are dark */
#define HSR (EN_SR * 0.5f)
static float he[BLK / 2 + 1], hr_[BLK / 2 + 1], sl[BLK / 2 + 1], srr[BLK / 2 + 1];
#define EC_N 12288
static int16_t ec_b[2][EC_N] EN_POOL;            /* a tape echo: dotted eighths, side to side, each pass darker */
static int ec_w;
static float ec_d = 7000.0f, ec_t = 7000.0f, ec_lp[2], ec_hp[2], ec_ph;
#define ECS 16000.0f
static void render_echo(uint32_t n)
{
    uint32_t j;
    float k = pf(P_ECHO), send = k * 1.10f, fb = 0.25f + 0.38f * k, lp = co.ec_lp, hp = co.ec_hp;
    float w = 0.5f + 0.5f * pf(P_WIDTH);
    ec_ph = wrap1(ec_ph + 0.33f * (float)n / HSR);
    for (j = 0; j < n; j++) {
        float rd, fr, l, r, x = he[j] * send, d;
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
        sl[j] = l * w + x;
        srr[j] = r * w + x;
        hr_[j] += (l + r) * 0.15f;
    }
}

/* the room: eight delays, a Householder mix, damped; two diffusers before it */
#define NL 8
static const int16_t RV_N[NL] = {563, 677, 797, 907, 1019, 1117, 1249, 1373};
#define RV_TOT (563 + 677 + 797 + 907 + 1019 + 1117 + 1249 + 1373)
#define AP0 127
#define AP1 211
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
    float room = pf(P_ROOM), send = 0.26f + 0.80f * room, damp = 0.74f - 0.16f * room, wet = 0.26f + 0.36f * room;
    if (rv_room != par[P_ROOM]) {                /* how long it rings: 0.6 to 4.2 s */
        float rt = 0.6f + 3.6f * room * room;
        rv_room = par[P_ROOM];
        for (i = 0; i < NL; i++)
            rv_g[i] = fm_expf(-6.9078f * (float)RV_N[i] / (rt * HSR));
    }
    for (j = 0; j < n; j++) {
        float in = hr_[j] * send, x[NL], sum = 0.0f;
        rv_hp += (in - rv_hp) * 0.05f;           /* nothing under 180 Hz goes in */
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
        srr[j] += (x[1] - x[3] + x[5] - x[7]) * wet;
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
            hr_[m++] = 0.5f * (sp_r + rsend[j]);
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
            float l = sl[m], r = srr[m++];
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
#define NEV 144
enum { E_STRING, E_SILENCE, E_LEAD, E_TUNE, E_ORGAN, E_ORGUP, E_CHOP, E_SEQ, E_BASS, E_DRUM, E_CHORD };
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
    int i;
#ifdef EN_HOST
    static const uint8_t ROLE_OF[] = {R_CHIME, R_CHIME, R_LEAD, R_TUNE, R_ORGAN, R_ORGAN, R_ORGAN, R_SEQ, R_BASS, R_DRUM};
    if (en_dbg_only >= 0 && e->type < E_CHORD && ROLE_OF[e->type] != en_dbg_only)
        return;
#endif
    switch (e->type) {
    case E_STRING:
        chime_on(e->a, e->note[0], e->vel);
        en_hits[HIT_CHIME]++;
        break;
    case E_SILENCE:                              /* the shape changes: strings that aren't in the new one are stopped */
        for (i = 0; i < NSTR; i++)
            if (gs[i].on && gs[i].note != e->note[i])
                ks_damp(&gs[i], e->a ? 0.5f : 0.22f);
        break;
    case E_LEAD:
        lead_on(e->a, e->note[0], e->vel, e->gate);
        if (!e->a)
            en_hits[HIT_LEAD]++;
        break;
    case E_TUNE:
        tune_on(e->note[0], e->vel, e->gate);
        en_hits[HIT_TUNE]++;
        break;
    case E_ORGAN: organ_chord(e->note); break;
    case E_ORGUP: organ_up(0, -1); break;
    case E_CHOP: chop_t = e->vel; break;
    case E_SEQ:
        seq_on(e->note[0], e->vel, e->gate, e->a);
        en_hits[HIT_SEQ]++;
        break;
    case E_BASS: bass_on(e->note[0], e->vel, e->gate); break;
    case E_DRUM: drum_on(e->a, e->vel); break;
    case E_CHORD: en_chord_pcs = e->pcs; break;
    default: break;
    }
}

static float bar_left;                           /* samples to the next bar */
static float step_len = 4600.0f, beat_x;         /* a sixteenth; samples into the beat (the screen's) */
static int gap_left, ring_left;                  /* the last chord's ringing, the break after: samples */
static int skipping, jump;

static void echo_time(void)                      /* three sixteenths, or two when that would be too long */
{
    float d = step_len * 1.5f;
    if (d > (float)(EC_N - 64))
        d = step_len;
    ec_t = fm_minf(d, (float)(EC_N - 64));
}

#include "road_band.c"

/* ------------------------------------------------------------ control --- */
static void hush(void)                           /* nothing more to come; what sounds is let go */
{
    int i;
    for (i = 0; i < NEV; i++)
        evq[i].used = 0;
    for (i = 0; i < NSTR; i++)
        if (gs[i].on)
            ks_damp(&gs[i], 0.45f);
    for (i = 0; i < 2; i++)
        if (bs[i].on)
            ks_damp(&bs[i], 0.15f);
    ld[0].gate = ld[1].gate = tv.gate = 0;
    sq.gate = 0;
    sb.gate = 0;
    organ_up(0, -1);
    chop_t = 1.0f;
}
static void quiet(void)
{
    int i;
    hush();
    for (i = 0; i < NSTR + NKEYSTR; i++) {
        gs[i].on = 0;
        gs[i].last = gs[i].dk = 0.0f;
    }
    for (i = 0; i < 2; i++) {
        bs[i].on = 0;
        bs[i].last = bs[i].dk = 0.0f;
    }
    for (i = 0; i < NOV; i++)
        ov[i].on = 0;
    ld[0].on = ld[1].on = tv.on = 0;
    ld[0].env = ld[1].env = tv.env = 0.0f;
    sq.on = sb.on = 0;
    sq.env = sb.env = 0.0f;
    kk.amp = kk.clk = sr_.amp = sr_.nz = sr_.snap = hh.amp = 0.0f;
    cy.ping = cy.wash = cy.crash = tm.amp = 0.0f;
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
static void key_note(int note, int vel)          /* the keys: on the guitar, or the organ */
{
    int i, b = NSTR;
    if (vel <= 0) {
        organ_up(1, note);
        for (i = NSTR; i < NSTR + NKEYSTR; i++)
            if (gs[i].on && gs[i].note == note)
                ks_damp(&gs[i], 0.4f);
        return;
    }
    if (par[P_KEYS] == 1) {
        organ_key(note, 1);
        return;
    }
    while (note < 40)
        note += 12;
    for (i = NSTR; i < NSTR + NKEYSTR; i++) {    /* the same string again, or the quietest */
        if (gs[i].on && gs[i].note == note) {
            b = i;
            break;
        }
        if ((gs[i].on ? gs[i].lvl : 0.0f) < (gs[b].on ? gs[b].lvl : 0.0f))
            b = i;
    }
    ks_pluck(&gs[b], (float)note, 0.35f + 0.55f * (float)vel * (1.0f / 127.0f), 0, fm_clampf(0.38f + 0.62f * pf(P_TONE), 0.0f, 1.0f),
             fm_clampf(7.5f * fm_exp2f(-((float)note - 40.0f) * (1.0f / 20.0f)), 1.8f, 7.5f), 0.15f, 0.23f, 0.75f);
    en_notes_played++;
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
                    tonek = fm_exp2f((pf(P_TONE) - 0.5f) * 1.7f);
                if (a == P_TONE || a == P_WARMTH || a == P_FUZZ)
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
            new_piece();
            bar_left = EN_SR * 0.25f;
            break;
        case C_NOTE: key_note(a, b); break;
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
    tonek = fm_exp2f((pf(P_TONE) - 0.5f) * 1.7f);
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
    for (i = 0; i < CB_N; i++)
        ch_b[i] = org_b[i] = 0.0f;
    for (i = 0; i < NSTR + NKEYSTR; i++) {
        int k;
        gs[i].buf = kg_buf[i];
        gs[i].m = KG_N - 1;
        for (k = 0; k < KG_N; k++)
            kg_buf[i][k] = 0.0f;
    }
    for (i = 0; i < 2; i++) {
        int k;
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
    new_piece();
    bar_left = EN_SR * 0.25f;
}

/* -------------------------------------------------------------- render --- */
static void coefs(void)
{
    const kit_t *k = &KIT[kit_i];
    float tk = tonek;
    dirty = 0;
    co.ek07 = 1.0f - tau(0.0007f);
    co.ek12 = 1.0f - tau(0.0012f);
    co.ch_hp = onepole(125.0f);
    co.ch_a = onepole(5200.0f * tk);
    co.ch_b = onepole(7600.0f * tk);
    co.ch_pr = onepole(1700.0f);
    co.org_a = 1.0f - tau(0.020f);
    co.org_r = 1.0f - tau(0.09f);
    co.org_hp = onepole(150.0f);
    co.ba_hp = onepole(32.0f);
    co.ba_a = onepole(1500.0f * (0.6f + 0.4f * tk));
    co.ba_b = onepole(2600.0f * tk);
    co.kp = tau(k->kpd);
    co.kd = tau(k->kdec);
    co.kck = onepole(3200.0f);
    co.sd = tau(k->sdec);
    co.snd = tau(k->sndec);
    co.i1 = k->sf / EN_SR;
    co.i2 = k->sf * 1.63f / EN_SR;
    co.sf = 2.0f * fm_sinf(FM_PI * k->sbp / EN_SR);
    co.sh = onepole(480.0f);
    co.hha = onepole(7200.0f);
    co.cya = onepole(4200.0f);
    co.pd = tau(0.16f);
    co.wd = tau(0.55f);
    co.cd = tau(0.85f);
    co.cca = onepole(9000.0f);
    co.td = tau(kit_i == KT_SOFT ? 0.028f : 0.050f);
    co.tf = 2.0f * fm_sinf(FM_PI * 7000.0f / EN_SR);
    co.blp = onepole(11500.0f * fm_minf(tk, 1.3f));
    co.ha = 1.0f - tau(0.0006f);
    co.ec_lp = onepole(6400.0f * fm_sqrtf(tk));
    co.ec_hp = onepole(560.0f);
    co.lv_rel = tau(0.5f);
    co.lv_att = 1.0f - tau(0.003f);
    co.hp_a = onepole(24.0f);
    co.ta = onepole(fm_clampf(15000.0f * tk * (1.15f - 0.5f * pf(P_WARMTH)), 3000.0f, 19500.0f));
    lead_wave();
}

static float hp_l, hp_r, lev, ms_l, ms_r;
static float vu_acc_l, vu_acc_r;
static uint32_t vu_n;

static void render_bus(int32_t *out, uint32_t n, float gain)
{
    uint32_t j;
    float warm = pf(P_WARMTH), dr = 1.0f + 2.0f * warm * warm, idr = (1.0f / dr) * (1.0f + 0.25f * warm);
    float lv_rel = co.lv_rel, lv_att = co.lv_att, hp_a = co.hp_a, ta = co.ta;
    for (j = 0; j < n; j++) {
        float l = bufl[j], r = bufr[j], x, vol;
        fade = fade < fade_t ? fm_minf(fade + fade_rate, fade_t) : fm_maxf(fade - fade_rate, fade_t);
        hp_l += (l - hp_l) * hp_a;
        hp_r += (r - hp_r) * hp_a;
        l = softclip((l - hp_l) * dr) * idr;     /* Warmth: a gentle push, the very top softened */
        r = softclip((r - hp_r) * dr) * idr;
        ms_l += (l - ms_l) * ta;
        ms_r += (r - ms_r) * ta;
        l = ms_l * trimg;
        r = ms_r * trimg;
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
}

static void clock_ms(uint32_t k)
{
    ms_rem += k * 1000u;
    en_now_ms += ms_rem / 44100u;
    ms_rem %= 44100u;
}

void en_render(int32_t *out, uint32_t n, uint32_t gain_q12)
{
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 1.5f * 0.43f;
    drain();
    while (n) {
        uint32_t k = n > BLK ? BLK : n, j;
        int i, seq = 0;
        if (dirty)
            coefs();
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
                gap_left = (int)(EN_SR * 0.8f);
            } else if (en_phase == PH_END && ring_left > 0) {
                if (ring_left <= (int)k) {       /* the last chord has rung: hands off, the gap */
                    hush();
                    ring_left = 0;
                    en_phase = PH_GAP;
                    en_section = S_GAP;
                    gap_left = (int)(EN_SR * (1.4f + 1.0f * frand()));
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
            beat_x += (float)k;
            if (beat_x >= step_len * 4.0f) {
                beat_x -= step_len * 4.0f;
                en_beats++;
            }
            en_beat_pos = fm_clampf(beat_x / (step_len * 4.0f), 0.0f, 1.0f);
        }
        clock_ms(k);
        if (en_playing && en_phase != PH_GAP)    /* the piece's time: held while resting */
            en_track_ms = en_now_ms - pstart;
        else
            pstart = en_now_ms - en_track_ms;
        for (i = 0; i < 4; i++) {
            float t = en_mix_gain(par[P_GUITAR + i]);
            mixg[i] += (t - mixg[i]) * fm_minf((float)k * (1.0f / 900.0f), 1.0f);
            if (t == 0.0f && mixg[i] < 1e-4f)
                mixg[i] = 0.0f;
        }
        for (i = 0; i < NLY; i++)
            lg[i] += (lgt[i] - lg[i]) * fm_minf((float)k * lgk[i], 1.0f);
        for (j = 0; j < k; j++)
            bufl[j] = bufr[j] = 0.0f;
#ifdef EN_HOST
        if (en_dbg_fast) {
            fade = fade < fade_t ? fm_minf(fade + fade_rate * (float)k, fade_t) : fm_maxf(fade - fade_rate * (float)k, fade_t);
            out += 2 * k;
            n -= k;
            continue;
        }
#endif
        render_chime(k);
        render_lead(k);
        render_organ(k);
        render_seq(k);
        render_tune(k);
        render_bass(k);
        render_drums(k);
        render_space(k);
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
