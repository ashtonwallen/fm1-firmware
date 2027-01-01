/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * CAMPFIRE RADIO: ashtonwallen, 2026 */
/* The instrument (campfire.h). One compilation unit, -O2, with cf_songs.c (the written music) and cf_band.c (the
 * players and the arrangement). The command queue, the render's shape and the room are AMB-1's by way of HIGHLIFE
 * VERANDA; the plucked string began in SLACK KEY PORCH and the spring in HIGH NOON RADIO. The songs, the rhythms, the
 * fingers' touches, the amps, the hands, the drums and the fire are CAMPFIRE RADIO's. */
#include "campfire.h"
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
    {"Tempo", 50, 150, 108}, {"Players", 1, 8, 6},     {"Lope", 0, 100, 40},   {"Dynamics", 0, 100, 55},
    {"Tone", 0, 100, 50},    {"Edge", 0, 100, 40},     {"Answers", 0, 100, 60}, {"Bends", 0, 100, 60},
    {"Room", 0, 100, 35},    {"Fire", 0, 100, 0},      {"Length", 0, 4, 1},
    {"Lead", 0, 36, EN_MIX_0DB}, {"Rhythm", 0, 36, EN_MIX_0DB}, {"Bass", 0, 36, EN_MIX_0DB},
    {"Drums", 0, 36, EN_MIX_0DB},
};
const en_param_t *en_param_info(int i) { return (i >= 0 && i < P_NPARAMS) ? &PARAMS[i] : &PARAMS[0]; }
static const uint8_t LEN_MIN[5] = {3, 4, 5, 6, 8};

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
    if (i == P_LENGTH)
        put_s(put_u(buf, LEN_MIN[v < 0 ? 0 : v > 4 ? 4 : v]), " min");
    else if (i >= P_LEAD && i <= P_PERC) {       /* a mix level: Off, or dB */
        if (v <= 0)
            put_s(buf, "Off");
        else if (v == EN_MIX_0DB)
            put_s(buf, "0 dB");
        else {
            char *e = buf;
            *e++ = v > EN_MIX_0DB ? '+' : '-';
            put_s(put_u(e, (uint32_t)(v > EN_MIX_0DB ? v - EN_MIX_0DB : EN_MIX_0DB - v)), " dB");
        }
    } else if (i == P_LOPE && v <= 0)
        put_s(buf, "Even");
    else if (i == P_EDGE && v <= 0)
        put_s(buf, "Clean");
    else if ((i == P_ANS || i == P_BEND || i == P_ROOM || i == P_FIRE) && v <= 0)
        put_s(buf, "Off");
    else
        put_u(buf, (uint32_t)(v < 0 ? 0 : v));
}

#include "cf_songs.c"

void en_chord_name(int root, int minor, char *b)
{
    int r = (root % 12 + 12) % 12, flat = en_key == 5 || en_key == 10 || en_key == 3 || en_key == 8;
    put_s(put_s(b, r == 1 && flat ? "Db" : EN_NOTE_NAME[r]), minor ? "m" : "");
}
int en_ntunes(void) { return S_N; }
const char *en_tune_title(int t) { return SONGS[(unsigned)t < S_N ? t : 0].title; }

/* ------------------------------------------------------------- presets --- */
/* the user's nine, and the preset's own. Who joins, in order, as Players goes up: r the riff guitar, l the lead, g the
 * second guitar, b the bass, c the calabash, h the hands, d the hand drum, s the shaker, k the kit. Without l the riff
 * guitar plays the tune too. Its songs, keys and rhythms; the guitars (0 acoustic, 1 a bright amp, 2 a round one, 3 a
 * hard-pushed one); the sky on the screen; its level */
typedef struct {
    const char *name;
    uint8_t v[P_NSTYLE];
    const char *who;
    uint8_t song[4], key[3], grv[2];
    uint8_t gt, look;
    float trim;
} style_t;
#define XX S_NONE
static const style_t STYLES[EN_NSTYLES] = {
    /*                     Tem Pla Lop Dyn  Ton Edg Ans Ben  Roo */
    {"Three Glasses",    {108, 6, 40, 55, 52, 38, 60, 60, 32}, "rlbchgks",
     {S_SUGAR, S_WELL, S_TENT, S_GOATS}, {9, 7, 5}, {G_LOPE, G_LOPE}, 1, 0, 0.85f},
    {"Paraffin Lamp",    {64, 2, 35, 50, 42, 26, 50, 70, 50}, "rhcbldgs",
     {S_RAIN, S_FIRE, S_STARS, XX}, {9, 7, 4}, {G_SLOW, G_SLOW}, 2, 1, 1.47f},
    {"Fan Belt",         {130, 7, 25, 60, 60, 58, 50, 55, 25}, "rlbkghcs",
     {S_ROAD, S_TYRES, S_RADIO, XX}, {4, 9, 7}, {G_RUN, G_RUN}, 3, 2, 0.71f},
    {"Salt Slab",        {84, 5, 55, 55, 45, 34, 60, 65, 38}, "rcblhgds",
     {S_LOAD, S_SHADE, S_KNOT, XX}, {7, 9, 2}, {G_GAIT, G_GAIT}, 2, 3, 1.08f},
    {"Sugar Cone",       {114, 7, 35, 55, 62, 30, 65, 50, 28}, "rlbdhgsk",
     {S_EAST, S_MINT, S_TEACH, XX}, {7, 2, 9}, {G_LOPE, G_HANDS}, 1, 4, 0.87f},
    {"Tyre Sandals",     {122, 5, 30, 60, 55, 45, 65, 60, 30}, "rldhgbsc",
     {S_RADIO, S_TENT, S_GOATS, XX}, {9, 7, 4}, {G_HANDS, G_HANDS}, 1, 5, 0.96f},
    {"Generator Off",    {76, 3, 40, 50, 50, 0, 60, 45, 35}, "rlcbhdgs",
     {S_LETTER, S_FIRE, S_WELL, XX}, {9, 7, 2}, {G_SLOW, G_SLOW}, 0, 6, 1.81f},
    {"Pickup Bed",       {90, 6, 45, 65, 50, 72, 55, 75, 25}, "rlbkghcs",
     {S_SAND, S_KNOT, S_ROAD, XX}, {9, 4, 7}, {G_STOMP, G_STOMP}, 3, 7, 0.89f},
    {"Forty Metre Well", {60, 3, 30, 45, 34, 32, 40, 75, 58}, "rbdlhcgs",
     {S_FIRE, S_RAIN, S_LOAD, XX}, {4, 2, 5}, {G_SLOW, G_SLOW}, 2, 8, 1.17f},
    {"Spare Inner Tube", {112, 7, 45, 50, 48, 42, 50, 50, 36}, "rlbcshgk",
     {S_GOATS, S_SUGAR, S_WELL, XX}, {7, 4, 9}, {G_SIX, G_SIX}, 2, 9, 0.83f},
    {"Tent Peg",         {100, 6, 50, 55, 46, 48, 80, 65, 30}, "rlgbchds",
     {S_KNOT, S_TENT, S_SUGAR, XX}, {2, 9, 4}, {G_LOPE, G_HANDS}, 1, 10, 0.89f},
    {"Dry Riverbed",     {86, 5, 50, 50, 50, 22, 60, 50, 42}, "rlbchdgs",
     {S_SHADE, S_STARS, S_TEACH, XX}, {7, 9, 2}, {G_GAIT, G_LOPE}, 1, 11, 1.07f},
    {"Wire Strings",     {116, 5, 35, 55, 55, 0, 60, 45, 30}, "rlhcbgds",
     {S_EAST, S_SUGAR, S_RADIO, XX}, {9, 7, 4}, {G_LOPE, G_HANDS}, 0, 12, 0.99f},
    {"Sand Ladder",      {104, 7, 40, 60, 54, 62, 55, 65, 34}, "rlbkghsc",
     {S_TYRES, S_WELL, S_ROAD, S_SAND}, {9, 2, 7}, {G_LOPE, G_STOMP}, 3, 13, 0.81f},
};
#undef XX
static const style_t *sty(int i) { return &STYLES[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return sty(i)->name; }
int en_style_kind(int i) { return !sty(i)->gt ? KD_ACOUSTIC : sty(i)->v[P_FULL] <= 3 ? KD_ONE : KD_BAND; }
void en_style_recipe(int i, int16_t *par)
{
    int k;
    for (k = 0; k < P_NSTYLE; k++)
        par[k] = sty(i)->v[k];
}
const char *en_kind_name(int k)
{
    static const char *const N[KD_N] = {"One guitar", "Electric band", "Acoustic guitars"};
    return N[(unsigned)k < KD_N ? k : 0];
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
enum { Q_SET, Q_STYLE, Q_PLAY, Q_SKIP, Q_REPEAT, Q_TRACK_NO, Q_TRACK_SEED_HI, Q_TRACK_SEED_LO, Q_NOTE, Q_PANIC };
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
void en_set(int p, int v) { post(Q_SET, p, v); }
void en_style(int i) { post(Q_STYLE, i, 0); }
void en_play(int on) { post(Q_PLAY, on, 0); }
void en_skip(void) { post(Q_SKIP, 0, 0); }
void en_repeat(int on) { post(Q_REPEAT, on, 0); }
void en_note(int note, int vel) { post(Q_NOTE, note, vel); }
void en_panic(void) { post(Q_PANIC, 0, 0); }
void en_track(uint32_t no, uint32_t seed)
{
    post(Q_TRACK_SEED_HI, 0, (int)(seed >> 16));
    post(Q_TRACK_SEED_LO, 0, (int)(seed & 0xFFFFu));
    post(Q_TRACK_NO, (int)(no >> 16 & 0xFFu), (int)(no & 0xFFFFu));
}

/* -------------------------------------------------------------- state --- */
volatile uint8_t en_playing, en_phase, en_repeat_on, en_key, en_major, en_tune, en_bpm = 108, en_look;
volatile uint8_t en_section = 'I', en_ch_root, en_ch_minor;
volatile uint32_t en_track_no, en_track_seed, en_seed_base = 0x43465231u, en_track_ms, en_track_len_ms;
volatile uint16_t en_chord_pcs;
volatile uint8_t en_voices;
volatile float en_vu_l, en_vu_r;
volatile float en_part_peak[4];
volatile uint32_t en_now_ms, en_notes_played, en_tracks_played;
volatile en_logn_t EN_LOG[EN_NLOG];
volatile uint32_t en_log_w;
#ifdef EN_HOST
void (*en_dbg_note)(int bar, int tick, int lane, int note, float vel, int dur, int orn);
void (*en_dbg_bar)(int bar, int root_pc, int minor, uint16_t pcs, uint16_t scale, int section, int ib);
int en_force_tune = -1;
#else
enum { ORN_NONE, ORN_HAMMER, ORN_PULL, ORN_SLUR, ORN_BEND, ORN_SLIDE };
#endif

static int16_t par[P_NPARAMS];
static int style_i;
static uint32_t rng = 0x9E3779B9u, nrng = 0x2545F491u, trng = 1u;
static uint32_t ms_rem, pstart;                  /* pstart: the piece's start on the clock */

static inline uint32_t xs(uint32_t *s)           /* Marsaglia's xorshift (13, 17, 5) */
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
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static inline float mtof(float n) { return 440.0f * fm_exp2f((n - 69.0f) * (1.0f / 12.0f)); }
static inline float tau(float sec) { return fm_expf(-1.0f / (sec * EN_SR)); }
static inline float onepole(float fc) { return 1.0f - fm_expf(-FM_TWO_PI * fc / EN_SR); }

#define BLK 256
static float bufl[BLK], bufr[BLK], snd[BLK], spr[BLK];   /* the mix, what goes to the room, to the spring */
static float gb[3][BLK];                         /* each guitar on its way to its amp */
static float pbl[BLK], pbr[BLK];                 /* one part on its way in */

static void log_note(int lane, int note, float vel, int len_ms, int x)
{
    volatile en_logn_t *l = &EN_LOG[en_log_w % EN_NLOG];
    en_notes_played++;
    if (lane >= L_N)
        return;
    l->on = en_now_ms ? en_now_ms : 1u;
    l->len = (uint16_t)clampi(len_ms, 1, 60000);
    l->lane = (uint8_t)lane;
    l->note = (uint8_t)note;
    l->vel = (uint8_t)(fm_clampf(vel, 0.0f, 1.0f) * 127.0f);
    l->x = (uint8_t)x;
    BARRIER();
    en_log_w = en_log_w + 1u;
}

/* ------------------------------------------------------------ the strings --- */
/* A plucked string is a delay line a period long, read between samples, through a one-pole loss filter and a gain that
 * sets its ring. An acoustic guitar has a second line, the string's other plane, a hair off in pitch, duller and slower
 * to fade. The pluck fills the line with the string's shape as the finger leaves it: where it was plucked, how hard,
 * and, on an electric, where the pickup sits. A new note on a string stops what it was ringing; a hammer-on or a
 * pull-off moves it to the new length and taps it. */
#define NV 14
#define NBV 2                                    /* the bass's own two lines, longer */
#define DL 1024
#define BDL 2048
enum { TN_ACOU, TN_THUMB, TN_FING, TN_LEAD, TN_MUTE, TN_CHORD, TN_BASS, TN_N };
enum { GT_RIFF, GT_LEAD, GT_SEC };
typedef struct {
    float len, len_t, glide;                     /* the line's length, where it glides to, and how fast (per sample) */
    float r2, c2, g2, lp2;                       /* the second plane: its length over the first's, loss, gain, state */
    float c, g, lp;                              /* the loss filter (1 - pole), the loop's gain */
    float amp;
    float vph, vinc, vdep, vamt;                 /* vibrato on the long notes */
    float lvl;
    int32_t gate;                                /* samples held; < 0 till told; 0 let go */
    uint16_t w;
    uint8_t on, chan, note, acou, player, damped, tone, gt;
} gv_t;
static gv_t gv[NV], bv[NBV];
static float gdl[NV][DL] EN_POOL;
static float gd2[NV][DL] EN_POOL;
static float bdl[NBV][BDL] EN_POOL;
static float shp[BDL] EN_POOL;
static int guitar_t;                             /* the piece's guitars: 0 acoustic, 1 .. 3 electric */

static void damp(gv_t *v, float t)               /* stopped: the loops' gains down (t s to 1/e), the tone darker */
{
    float k = fm_expf(-v->len / (t * EN_SR));
    v->g = fm_minf(v->g, k);
    v->g2 = fm_minf(v->g2, k);
    v->c *= 0.8f;
    v->damped = 1;
    v->gate = 0;
}
/* the loss filter's pole for a pitch (k: how fast the highs go), its gain and phase delay at the fundamental */
static void loss(float f0, float k, float *c_out, float *gain_out, float *pd_out)
{
    float r = k / f0, a = ((2.0f * r + 1.0f) - fm_sqrtf(4.0f * r + 1.0f)) / (2.0f * r), w = FM_TWO_PI * f0 / EN_SR;
    float cw = fm_cosf(w), sw = fm_sinf(w), den = 1.0f - a * cw, x;
    *c_out = 1.0f - a;
    *gain_out = (1.0f - a) / fm_sqrtf(1.0f - 2.0f * a * cw + a * a);
    x = a * sw / den;                            /* atan(x) / w: the filter's delay at f0 */
    *pd_out = (x - x * x * x * (1.0f / 3.0f) + x * x * x * x * x * 0.2f) / w;
}
/* a voice's lines for a pitch and a touch: lengths, losses, gains */
static float string_set(gv_t *v, float note, int tone)
{
    static const float KL[TN_N] = {3.0f, 3.6f, 2.8f, 2.4f, 22.0f, 7.0f, 6.0f};
    float f0 = mtof(note), t60, kl = KL[tone] * (1.35f - 0.7f * pf(P_TONE)), pd, hg, len;
    int dl = tone == TN_BASS ? BDL : DL;
    t60 = fm_clampf(7.0f * fm_exp2f(-(note - 45.0f) * (1.0f / 26.0f)), 2.2f, 8.0f);
    if (tone == TN_MUTE)
        t60 = 0.13f;
    else if (tone == TN_CHORD)
        t60 = 0.6f;
    else if (tone == TN_BASS)
        t60 = 3.4f;
    loss(f0, kl, &v->c, &hg, &pd);
    len = fm_clampf(EN_SR / f0 - pd, 4.0f, (float)(dl - 4));
    v->g = fm_expf(-6.9078f / (t60 * f0)) / hg;
    if (v->acou) {
        float pd2, hg2;
        v->g = fm_expf(-6.9078f / (t60 * 0.85f * f0)) / hg;
        loss(f0, kl * 2.2f, &v->c2, &hg2, &pd2);
        v->g2 = fm_expf(-6.9078f / (t60 * 1.6f * f0)) / hg2;
        v->r2 = fm_clampf((EN_SR / f0 * 0.99945f - pd2) / len, 0.5f, 2.0f);
    }
    return len;
}
/* the shape let go by the finger: two slopes (which the bridge and a pickup hear as a pulse), rounded by the finger's
 * width, with what the pickup's place takes out. Into shp, n long, at a set loudness, its mean out */
static int excite(float len, float vel, int tone, int dl)
{
    static const float BETA[TN_N] = {0.17f, 0.21f, 0.18f, 0.17f, 0.15f, 0.16f, 0.22f};
    static const float FC[TN_N] = {5200.0f, 2600.0f, 5000.0f, 6000.0f, 3200.0f, 4600.0f, 1150.0f};
    static const float PK[TN_N] = {0.0f, 0.20f, 0.22f, 0.27f, 0.20f, 0.20f, 0.3f};
    float beta = BETA[tone] + 0.02f * frand(), tn = pf(P_TONE), e = 0.0f, mean = 0.0f, s1, s2;
    float cs = onepole(FC[tone] * (0.55f + 0.9f * tn) * (0.50f + 0.95f * vel));
    float nz = tone == TN_BASS ? 0.01f : tone == TN_ACOU ? 0.10f * vel : 0.05f * vel;
    int n = (int)len + 2, k, pk;
    if (n > dl - 2)
        n = dl - 2;
    s1 = s2 = -beta;
    pk = (int)(PK[tone] * (guitar_t == 2 && tone != TN_BASS ? 1.4f : 1.0f) * (float)n);
    for (k = 0; k < n; k++) {
        float x = ((float)k + 0.5f) / (float)n, y = x < beta ? 1.0f - beta : -beta;
        s1 += (y + nz * noise() - s1) * cs;
        s2 += (s1 - s2) * cs;
        shp[k] = s2;
    }
    if (pk) {                                    /* (the comb, from the end back so that it is done in place) */
        for (k = n - 1; k >= pk; k--)
            shp[k] -= 0.46f * shp[k - pk];
    }
    for (k = 0; k < n; k++)
        mean += shp[k], e += shp[k] * shp[k];
    mean /= (float)n;
    e = 1.0f / (fm_sqrtf(fm_maxf(e / (float)n - mean * mean, 0.0f)) + 1e-6f);
    for (k = 0; k < n; k++)
        shp[k] = (shp[k] - mean) * e;
    return n;
}
static float loudness(float vel, int note)
{
    return (0.1f + 0.9f * fm_powf(vel, 1.4f)) * (1.0f - 0.22f * fm_clampf(((float)note - 67.0f) / 24.0f, 0.0f, 1.0f));
}
static void glide_to(gv_t *v, float len, float ms)
{
    v->len_t = len;
    v->glide = (len - v->len) / (ms * 0.001f * EN_SR);
}
static void vib_set(gv_t *v, int32_t gate)
{
    v->vdep = v->tone == TN_LEAD && gate > (int32_t)(0.42f * EN_SR) ? 0.0030f : 0.0f;
    if (v->acou)
        v->vdep *= v->gt == GT_LEAD ? 0.7f : 0.0f;
    v->vamt = 0.0f;
}

/* a note on a guitar. chan: which string of which guitar (the keys: 32 and up); from: where it starts, in semitones
 * under its pitch (a bend or a slide, over ms) */
static void pluck(int chan, int note, float vel, int32_t gate, int tone, int from, float ms, int player)
{
    gv_t *v = 0;
    int i, n, a;
    float lo = 1e9f, len, *d;
    for (i = 0; i < NV; i++)                     /* the string plucked again: what it rang, stopped */
        if (gv[i].on && gv[i].chan == chan && (!player || gv[i].note == note) && !gv[i].damped)
            damp(&gv[i], 0.008f);
    for (i = 0; i < NV; i++)
        if (!gv[i].on) {
            v = &gv[i];
            break;
        }
    if (!v)                                      /* else the quietest (stopped ones first) */
        for (i = 0; i < NV; i++) {
            float l = gv[i].lvl * (gv[i].damped ? 0.3f : 1.0f) * (gv[i].player ? 4.0f : 1.0f);
            if (l < lo) {
                lo = l;
                v = &gv[i];
            }
        }
    i = (int)(v - gv);
    vel = fm_clampf(vel, 0.02f, 1.0f);
    v->tone = (uint8_t)tone;
    v->gt = (uint8_t)(chan < 6 ? GT_RIFF : chan < 8 || player ? GT_LEAD : GT_SEC);
    v->acou = (uint8_t)(!guitar_t && tone != TN_MUTE);
    v->note = (uint8_t)note;
    len = string_set(v, (float)note, tone);
    v->len = v->len_t = len;
    v->glide = 0.0f;
    if (from) {
        v->len = fm_clampf(len * fm_exp2f((float)from * (1.0f / 12.0f)), 4.0f, (float)(DL - 4));
        glide_to(v, len, ms);
    }
    v->lp = v->lp2 = 0.0f;
    a = v->acou ? TN_ACOU : tone;
    n = excite(v->len, vel, a, DL);
    d = gdl[i];
    for (a = 0; a < n; a++)
        d[(uint16_t)(v->w - n + a) & (DL - 1)] = shp[a];
    if (v->acou)
        for (a = 0, d = gd2[i]; a < n; a++)
            d[(uint16_t)(v->w - n + a) & (DL - 1)] = shp[a];
    v->amp = loudness(vel, note) * (v->acou && tone == TN_THUMB ? 0.8f : 1.0f);
    v->vph = frand();
    v->vinc = (4.9f + 0.7f * frand()) / EN_SR;
    v->gate = gate;
    vib_set(v, gate);
    v->lvl = v->amp;
    v->chan = (uint8_t)chan;
    v->player = (uint8_t)player;
    v->damped = 0;
    v->on = 1;
}
/* the same string, its note moved by a finger: hammered on or pulled off */
static void slur(int chan, int note, float vel, int32_t gate)
{
    gv_t *v = 0;
    int i, k, n;
    float len, *d, a;
    for (i = 0; i < NV; i++)
        if (gv[i].on && gv[i].chan == chan && !gv[i].damped)
            v = &gv[i];
    if (!v) {                                    /* (it has faded: plucked after all) */
        pluck(chan, note, vel * 0.85f, gate, TN_LEAD, 0, 0.0f, 0);
        return;
    }
    i = (int)(v - gv);
    len = string_set(v, (float)note, v->tone);
    v->note = (uint8_t)note;
    glide_to(v, len, 5.0f);
    n = excite(fm_minf(len, v->len), vel * 0.8f, v->acou ? TN_ACOU : TN_FING, DL);
    a = 0.42f * loudness(vel, note) / fm_maxf(v->amp, 0.05f);
    d = gdl[i];
    for (k = 0; k < n; k++)
        d[(uint16_t)(v->w - n + k) & (DL - 1)] = d[(uint16_t)(v->w - n + k) & (DL - 1)] * 0.94f + shp[k] * a;
    v->gate = gate;
    vib_set(v, gate);
}
static void key_off_player(int note)
{
    int i;
    for (i = 0; i < NV; i++)
        if (gv[i].on && gv[i].player && gv[i].note == note && !gv[i].damped)
            damp(&gv[i], 0.10f);
}
static int bass_i;
static void bass_on(int note, float vel, int32_t gate)
{
    gv_t *v;
    int n, k;
    float *d;
    if (bv[bass_i].on)
        damp(&bv[bass_i], 0.012f);
    bass_i ^= 1;
    v = &bv[bass_i];
    d = bdl[bass_i];
    v->acou = 0;
    v->tone = TN_BASS;
    v->note = (uint8_t)note;
    v->len = v->len_t = string_set(v, (float)note, TN_BASS);
    v->lp = 0.0f;
    n = excite(v->len, vel, TN_BASS, BDL);
    for (k = 0; k < n; k++)
        d[(uint16_t)(v->w - n + k) & (BDL - 1)] = shp[k];
    v->amp = 0.35f + 0.65f * vel;
    v->gate = gate;
    v->damped = 0;
    v->lvl = v->amp;
    v->on = 1;
}

/* ------------------------------------------------------------ the drums --- */
/* skins: two sines falling to their notes, with the fingers' noise. Struck wood: a few ringing modes. Hands: four
 * people, never quite together, each pair its own short band of noise */
enum { D_FIST, D_LOW, D_HIGH, D_KICK, D_BODY, D_NSKIN,
       D_TAP = D_NSKIN, D_TAP2, D_RIM, D_NMODAL_END,
       D_SLAP = D_NMODAL_END, D_CLAP, D_SHAKER, D_HAT, D_OPEN, D_SNARE, D_N };
#define D_NWOOD (D_NMODAL_END - D_NSKIN)
typedef struct { float f0, fe, fet, t, r2, a2, t2, nz, lvl, pan; } skin_t;
static const skin_t SKIN[D_NSKIN] = {
    /* note  falls from, in  rings  second skin mode  fingers level  pan */
    {76.0f, 44.0f, 0.016f, 0.085f, 2.17f, 0.34f, 0.030f, 0.26f, 0.52f, -0.06f},    /* the calabash, the fist */
    {98.0f, 30.0f, 0.022f, 0.095f, 1.59f, 0.42f, 0.050f, 0.34f, 0.52f, 0.20f},     /* the hand drum, low */
    {262.0f, 26.0f, 0.012f, 0.050f, 1.60f, 0.60f, 0.030f, 0.42f, 0.37f, 0.26f},    /* and high */
    {55.0f, 72.0f, 0.016f, 0.100f, 2.00f, 0.10f, 0.020f, 0.10f, 0.66f, 0.0f},      /* the kick */
    {188.0f, 40.0f, 0.010f, 0.045f, 1.72f, 0.40f, 0.030f, 0.0f, 0.20f, 0.05f},     /* the snare's body */
};
static struct { float p1, p2, fe, a, b; } sk[D_NSKIN];
typedef struct { float f, t60, a; } mode_t_;
static const struct { float lvl, pan; mode_t_ m[3]; } WOOD[D_NWOOD] = {
    {0.38f, -0.16f, {{610.0f, 0.055f, 1.0f}, {1130.0f, 0.036f, 0.7f}, {2240.0f, 0.020f, 0.4f}}},   /* fingers on the gourd */
    {0.32f, -0.22f, {{840.0f, 0.040f, 1.0f}, {1510.0f, 0.026f, 0.55f}, {2900.0f, 0.014f, 0.25f}}},
    {0.30f, 0.08f, {{790.0f, 0.050f, 0.8f}, {1690.0f, 0.036f, 0.8f}, {3100.0f, 0.018f, 0.25f}}},   /* the stick on the rim */
};
static struct { float b1, b2, y1, y2, a; } wd[D_NWOOD][3];
static int wd_left[D_NWOOD];
#define NCL 4
static struct { float b0, a1, a2, z1, z2, e, t, gl, gr; int wait; float v; } cl[NCL];
static float cl_f;                               /* clap decay, per sample */
static struct {
    float sh_a, sh_e, sh_t, sh_lp, sh_bp;        /* the shaker */
    float ha, hd, h1, h2;                        /* the hat */
    float sl, sl_d, sl_lp, sl_hp;                /* fingers on a skin, the slap */
    float sn, sn_lp, sn_hp;                      /* the snare's wires */
} dr;
static void drums_init(void)
{
    int i, k;
    for (i = 0; i < D_NWOOD; i++) {
        for (k = 0; k < 3; k++) {
            float w = FM_TWO_PI * WOOD[i].m[k].f / EN_SR, r = fm_expf(-6.9078f / (WOOD[i].m[k].t60 * EN_SR));
            wd[i][k].b1 = 2.0f * r * fm_cosf(w);
            wd[i][k].b2 = r * r;
            wd[i][k].a = WOOD[i].m[k].a * fm_sinf(w);
            wd[i][k].y1 = wd[i][k].y2 = 0.0f;
        }
        wd_left[i] = 0;
    }
    __builtin_memset(sk, 0, sizeof sk);
    __builtin_memset(cl, 0, sizeof cl);
    __builtin_memset(&dr, 0, sizeof dr);
    cl_f = tau(0.0075f);
}
static void clap(float v, int all)
{
    static const float F[NCL] = {1180.0f, 1420.0f, 960.0f, 1680.0f}, PAN[NCL] = {-0.45f, 0.35f, -0.10f, 0.60f};
    int i, n = all ? NCL : 2, o = all ? 0 : (int)(xs(&rng) & 1u) * 2;
    for (i = 0; i < n; i++) {
        int c = (i + o) % NCL;
        float f = F[c] * (0.93f + 0.14f * frand()), w = FM_TWO_PI * f / EN_SR, al = fm_sinf(w) / (2.0f * 1.5f), a0 = 1.0f / (1.0f + al);
        cl[c].b0 = al * a0, cl[c].a1 = -2.0f * fm_cosf(w) * a0, cl[c].a2 = (1.0f - al) * a0;
        cl[c].wait = 1 + (int)((float)i * 0.0035f * EN_SR * (0.6f + 0.9f * frand()));   /* (within about 15 ms) */
        cl[c].v = v * (0.75f + 0.35f * frand());
        cl[c].gl = 1.0f - PAN[c], cl[c].gr = 1.0f + PAN[c];
    }
}
static void drum_hit(int d, float v)
{
    int k;
    if (d < D_NSKIN) {
        sk[d].fe = 1.0f;
        if (sk[d].a < 0.02f)
            sk[d].p1 = sk[d].p2 = 0.0f;
        sk[d].a = v, sk[d].b = v * (0.5f + 0.5f * v);
        if (SKIN[d].nz > 0.0f && dr.sl < v * SKIN[d].nz)
            dr.sl = v * SKIN[d].nz, dr.sl_d = tau(0.007f);
        if (d == D_FIST)                         /* (the gourd knocks as it booms) */
            drum_hit(D_TAP, v * 0.34f);
        return;
    }
    if (d < D_NMODAL_END) {
        d -= D_NSKIN;
        for (k = 0; k < 3; k++) {
            wd[d][k].y1 = wd[d][k].y1 * 0.4f + wd[d][k].a * v * WOOD[d].lvl * (k ? 0.4f + 0.6f * v : 1.0f);
            wd[d][k].y2 *= 0.4f;
        }
        wd_left[d] = (int)(WOOD[d].m[0].t60 * 1.15f * EN_SR);
        return;
    }
    switch (d) {
    case D_SLAP:                                 /* the high skin, stopped by the hand that hits it */
        dr.sl = fm_maxf(dr.sl, v * 0.55f), dr.sl_d = tau(0.018f);
        sk[D_HIGH].fe = 3.0f, sk[D_HIGH].a = v * 0.42f, sk[D_HIGH].b = v * 0.6f;
        break;
    case D_CLAP: clap(v, v > 0.45f); break;
    case D_SHAKER: dr.sh_a = v, dr.sh_t = 1.0f; break;
    case D_HAT: dr.ha = v * 0.8f, dr.hd = tau(0.020f); break;
    case D_OPEN: dr.ha = v, dr.hd = tau(0.085f); break;
    case D_SNARE: dr.sn = v; drum_hit(D_BODY, v); break;
    default: break;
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
/* the amps' spring: two of them. In a spring the high notes travel slower than the low ones, so each bounce is a short
 * chirp: a row of allpasses in a loop, at a quarter of the rate */
#define NSP 2
#define NAP 12
static const int16_t SPN[NSP] = {293, 379};
static float sp_b[NSP][512] EN_POOL;
static float sp_a[NSP][NAP];
static struct { float l1, l2, acc, out[NSP], was[NSP], lp[NSP], dc[NSP]; int w, k; } sp;

/* -------------------------------------------------------- the sequence --- */
#define NEV 224
enum { E_STR, E_SLUR, E_BASS, E_DRUM, E_BAR };
typedef struct {
    int32_t wait, gate;
    float vel, ms;
    uint16_t lms, pcs;
    uint8_t type, note, chan, tone, lane, x;
    int8_t from;
} ev_t;
static ev_t evq[NEV];                            /* (packed: the first ev_n are waiting) */
static int ev_n;
static ev_t *sched(int type, int32_t wait)
{
    ev_t *e;
    if (ev_n >= NEV)
        return 0;
    e = &evq[ev_n++];
    __builtin_memset(e, 0, sizeof *e);
    e->type = (uint8_t)type;
    e->wait = wait < 0 ? 0 : wait;
    return e;
}

#include "cf_band.c"

/* -------------------------------------------------------------- render --- */
static float bar_left;                           /* samples to the next bar */
static int gap_left, ring_left;                  /* the close's ringing, the quiet after: samples */
static float fade = 1.0f, fade_t = 1.0f, fade_rate;
static int skipping;

static void quiet(void)
{
    int i;
    for (i = 0; i < NV; i++)
        gv[i].on = 0;
    for (i = 0; i < NBV; i++)
        bv[i].on = 0;
    for (i = 0; i < D_NSKIN; i++)
        sk[i].a = sk[i].b = 0.0f;
    for (i = 0; i < D_NWOOD; i++)
        wd_left[i] = 0;
    for (i = 0; i < NCL; i++)
        cl[i].wait = 0, cl[i].e = cl[i].t = 0.0f;
    dr.sh_a = dr.ha = dr.sl = dr.sn = 0.0f;
    ev_n = 0;
}
static void hush(float t)                        /* everyone stops: the strings by the palm */
{
    int i;
    ev_n = 0;
    for (i = 0; i < NV; i++)
        if (gv[i].on && !gv[i].player)
            damp(&gv[i], t);
    for (i = 0; i < NBV; i++)
        if (bv[i].on)
            damp(&bv[i], t * 0.6f);
}

static void play_on(int on)
{
    if (on && !en_playing) {
        en_playing = 1;
    } else if (!on && en_playing) {              /* resting */
        en_playing = 0;
        hush(0.15f);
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
        case Q_SET:
            if (a < P_NPARAMS) {
                const en_param_t *p = &PARAMS[a];
                par[a] = (int16_t)(b < p->lo ? p->lo : b > p->hi ? p->hi : b);
                if (a == P_TEMPO)
                    tempo_set();
            }
            break;
        case Q_STYLE: style_i = a % EN_NSTYLES; break;
        case Q_PLAY: play_on(a); break;
        case Q_SKIP:
            if (en_phase != PH_GAP && !skipping) {
                skipping = 1;
                fade_t = 0.0f;
                fade_rate = 1.0f / (1.2f * EN_SR);
            }
            break;
        case Q_REPEAT: en_repeat_on = (uint8_t)(a != 0); break;
        case Q_TRACK_SEED_HI: en_seed_base = (en_seed_base & 0xFFFFu) | ub << 16; break;
        case Q_TRACK_SEED_LO: en_seed_base = (en_seed_base & 0xFFFF0000u) | ub; break;
        case Q_TRACK_NO:
            en_track_no = (uint32_t)a << 16 | ub;
            quiet();
            new_piece();
            bar_left = EN_SR * 0.4f;
            break;
        case Q_NOTE:
            if (b > 0) {
                float v = (float)b * (1.0f / 127.0f);
                pluck(32, a, v, -1, TN_LEAD, 0, 0.0f, 1);
                log_note(L_KEYS, a, v, 400, 0);
            } else
                key_off_player(a);
            break;
        case Q_PANIC: quiet(); break;
        }
    }
}

static float hp_l, hp_r, lev;
static float part_gs[4] = {1.0f, 1.0f, 1.0f, 1.0f};
static float vu_acc_l, vu_acc_r;
static uint32_t vu_n;
static float ba_lp, ba_lp2, ba_hp, ba_mid;
typedef struct {
    float hp, p1, p2, s1, s2, l, dc;             /* low cut, the presence, the speaker, its top, the stage's offset */
    float z[4][2], pr;                           /* an acoustic guitar's body */
    int idle;
} amp_t;
static amp_t am[3];
static struct { float b0, a1, a2, g; } bq[4];    /* the steel-string's body: band-passes */
static struct { float a, a_t, b, b_t, n1, n2, n3, n4, cr, crt, c1, c2, g; int32_t next; } fi;   /* the fire */

static float mix_g(int p) { return par[p] <= 0 ? 0.0f : fm_db2lin((float)(par[p] - EN_MIX_0DB)); }

static void filters_set(void)
{
    static const float F[4] = {108.0f, 205.0f, 430.0f, 2900.0f}, Q[4] = {4.0f, 5.5f, 4.0f, 1.2f};
    static const float G[4] = {0.42f, 0.42f, 0.36f, 0.50f};
    int i;
    for (i = 0; i < 4; i++) {
        float w = FM_TWO_PI * F[i] / EN_SR, al = fm_sinf(w) / (2.0f * Q[i]), a0 = 1.0f + al;
        bq[i].b0 = al / a0, bq[i].a1 = -2.0f * fm_cosf(w) / a0, bq[i].a2 = (1.0f - al) / a0, bq[i].g = G[i];
    }
    __builtin_memset(am, 0, sizeof am);
}

void en_init(void)
{
    int i, k;
    float *p = rv_buf;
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
    for (i = 0; i < NA(rv_buf); i++)
        rv_buf[i] = 0.0f;
    for (i = 0; i < NSP; i++) {
        for (k = 0; k < 512; k++)
            sp_b[i][k] = 0.0f;
        for (k = 0; k < NAP; k++)
            sp_a[i][k] = 0.0f;
    }
    __builtin_memset(&sp, 0, sizeof sp);
    __builtin_memset(&fi, 0, sizeof fi);
    for (i = 0; i < 4; i++) {
        part_gs[i] = 1.0f;
        en_part_peak[i] = 0.0f;
    }
    for (i = 0; i < NV; i++) {
        gv[i].w = 0;
        for (k = 0; k < DL; k++)
            gdl[i][k] = gd2[i][k] = 0.0f;
    }
    for (i = 0; i < NBV; i++) {
        bv[i].w = 0;
        for (k = 0; k < BDL; k++)
            bdl[i][k] = 0.0f;
    }
    drums_init();
    filters_set();
    ba_lp = ba_lp2 = ba_hp = ba_mid = 0.0f;
    hp_l = hp_r = lev = 0.0f;
    rng = 0x9E3779B9u, nrng = 0x2545F491u;
    quiet();
    style_i = 0;
    skipping = 0;
    fade = fade_t = 1.0f;
    gap_left = ring_left = 0;
    en_track_no = 0;
    en_tracks_played = 0;
    en_notes_played = 0;
    band_init();
    new_piece();
    bar_left = EN_SR * 0.3f;
}

/* the guitars' strings, each into its own guitar's buffer; the bits of any[] say which guitars sound */
static int render_strings(uint32_t n, int *any)
{
    int i, voices = 0;
    uint32_t j;
    for (i = 0; i < NV; i++) {
        gv_t *v = &gv[i];
        float *d = gdl[i], *d2 = gd2[i], *o, L0, L1, dL, Lc, lp, lp2, c, g, c2, g2, r2, ga, m = 0.0f, ph;
        uint16_t w;
        if (!v->on)
            continue;
        voices++;
        *any |= 1 << v->gt;
        o = gb[v->gt];
        L0 = v->len * (1.0f - v->vdep * v->vamt * (0.5f + 0.5f * fm_sin_turns(v->vph)));   /* (a finger's vibrato only pulls up) */
        if (v->glide != 0.0f) {                  /* a bend, a slide, or a finger landing */
            float nl = v->len + v->glide * (float)n;
            if ((v->glide > 0.0f && nl >= v->len_t) || (v->glide < 0.0f && nl <= v->len_t)) {
                nl = v->len_t;
                v->glide = 0.0f;
            }
            v->len = nl;
        }
        if (v->vdep > 0.0f) {
            ph = v->vph + v->vinc * (float)n;
            v->vph = ph - fm_floorf(ph);
            if (v->gate > 0)
                v->vamt = fm_minf(v->vamt + (float)n * (1.0f / (0.55f * EN_SR)), 1.0f);
        }
        L1 = v->len * (1.0f - v->vdep * v->vamt * (0.5f + 0.5f * fm_sin_turns(v->vph)));
        dL = (L1 - L0) / (float)n;
        Lc = L0;
        w = v->w;
        lp = v->lp, lp2 = v->lp2, c = v->c, g = v->g, c2 = v->c2, g2 = v->g2, r2 = v->r2;
        ga = v->amp;
        for (j = 0; j < n; j++) {
            float rp = (float)w - Lc + (float)DL, fr, y;
            int32_t ip = (int32_t)rp;
            float xm, x0, x1, x2, t1, t2;
            fr = rp - (float)ip;                 /* (cubic Lagrange: linear would dull the highs at every pass) */
            xm = d[(ip - 1) & (DL - 1)], x0 = d[ip & (DL - 1)], x1 = d[(ip + 1) & (DL - 1)], x2 = d[(ip + 2) & (DL - 1)];
            t1 = fr - 1.0f, t2 = fr - 2.0f;
            y = (fr + 1.0f) * (t1 * t2 * 0.5f * x0 - fr * t2 * 0.5f * x1 + fr * t1 * (1.0f / 6.0f) * x2) -
                fr * t1 * t2 * (1.0f / 6.0f) * xm;
            lp += (y - lp) * c;
            d[w] = lp * g;
            if (v->acou) {                       /* the other plane: linear, it is dull anyway */
                float y2;
                rp = (float)w - Lc * r2 + (float)DL;
                ip = (int32_t)rp;
                fr = rp - (float)ip;
                y2 = d2[ip & (DL - 1)];
                y2 += (d2[(ip + 1) & (DL - 1)] - y2) * fr;
                lp2 += (y2 - lp2) * c2;
                d2[w] = lp2 * g2;
                y = y * 0.74f + y2 * 0.34f;
            }
            w = (uint16_t)((w + 1u) & (DL - 1u));
            o[j] += y * ga;
            m = fm_maxf(m, fm_fabsf(y));
            Lc += dL;
        }
        v->w = w;
        v->lp = fm_flush(lp), v->lp2 = fm_flush(lp2);
        v->lvl = m * v->amp;
        if (v->gate > 0) {                       /* the note's time: let go, stopped by the finger */
            v->gate -= (int32_t)n;
            if (v->gate <= 0)
                damp(v, v->tone == TN_LEAD ? 0.09f : 0.07f);
        }
        if (v->lvl < 2e-4f)
            v->on = 0;
    }
    return voices;
}
static inline float softclip(float x)            /* a cubic: only third harmonics, up to where it is flat */
{
    x = fm_clampf(x, -1.5f, 1.5f);
    return x - 0.148148f * x * x * x;
}
/* what a guitar goes through: its small amp, or its own wooden body */
static void guitar_tone(int i, uint32_t n)
{
    amp_t *a = &am[i];
    float *b = gb[i];
    uint32_t j;
    if (!guitar_t) {
        float pr = a->pr;
        for (j = 0; j < n; j++) {
            float x = b[j], y = 0.0f;
            int k;
            for (k = 0; k < 4; k++) {
                float o = bq[k].b0 * x + a->z[k][0];   /* (b1 = 0, b2 = -b0) */
                a->z[k][0] = -bq[k].a1 * o + a->z[k][1];
                a->z[k][1] = -bq[k].b0 * x - bq[k].a2 * o;
                y += o * bq[k].g;
            }
            pr += (x - pr) * 0.15f;              /* (about 1.1 kHz) */
            b[j] = x * 0.80f + y + (x - pr) * 0.40f;
        }
        a->pr = fm_flush(pr);
        if (par[P_EDGE] > 0) {                   /* turned up: its pickup through a small amp (Clean: the wood alone) */
            float e = pf(P_EDGE), pre = 0.5f * fm_exp2f(3.3f * e), post = 2.0f * fm_exp2f((1.07f * e - 3.3f) * e);
            float l = a->l, h = a->hp, lc = onepole(9000.0f - 2500.0f * e), hc = onepole(320.0f), w = fm_minf(1.0f, 4.0f * e);
            for (j = 0; j < n; j++) {
                h += (b[j] - h) * hc;            /* (less of the low end, so the grit is on top) */
                l += (softclip((b[j] - 0.75f * e * h) * pre) * post - l) * lc;
                b[j] += (l - b[j]) * w;
            }
            a->l = fm_flush(l), a->hp = fm_flush(h);
        }
        return;
    }
    {
        static const float HP[4] = {0, 120.0f, 85.0f, 110.0f}, PF[4] = {0, 2700.0f, 1900.0f, 2200.0f};
        static const float PG[4] = {0, 1.15f, 0.65f, 1.0f}, FC[4] = {0, 5600.0f, 4200.0f, 4900.0f}, DR[4] = {0, 1.0f, 0.9f, 1.3f};
        float edge = pf(P_EDGE), hp = onepole(HP[guitar_t]), pk = 2.0f * fm_sinf(FM_PI * PF[guitar_t] / EN_SR), pg = PG[guitar_t];
        float pre = 0.22f * DR[guitar_t] * fm_exp2f(4.2f * edge) * (i == GT_SEC ? 0.9f : 1.0f);
        float post = 1.0f / (0.16f + 0.80f * fm_powf(pre, 0.80f)), bias = 0.10f + 0.10f * edge, b0 = softclip(bias);
        float fc = 2.0f * fm_sinf(FM_PI * fm_clampf(FC[guitar_t] * (0.62f + 0.76f * pf(P_TONE)), 1500.0f, 7000.0f) / EN_SR);
        float lt = onepole(7500.0f), h = a->hp, p1 = a->p1, p2 = a->p2, s1 = a->s1, s2 = a->s2, l = a->l;
        for (j = 0; j < n; j++) {
            float x = b[j], y;
            h += (x - h) * hp;
            x -= h;
            p1 += pk * p2;                       /* the pickup's own peak */
            y = x - p1 - 0.9f * p2;
            p2 += pk * y;
            x += p2 * pg;
            x = (softclip(x * pre + bias) - b0) * post;
            s1 += fc * s2;                       /* the speaker: a bump, then not much above it */
            y = x - s1 - 0.95f * s2;
            s2 += fc * y;
            l += (s1 - l) * lt;
            b[j] = l;
        }
        a->hp = fm_flush(h), a->p1 = fm_flush(p1), a->p2 = fm_flush(p2), a->s1 = fm_flush(s1), a->s2 = fm_flush(s2), a->l = fm_flush(l);
    }
}
static int render_bass(uint32_t n)
{
    int i, voices = 0;
    uint32_t j;
    float a = onepole(1500.0f + 1300.0f * pf(P_TONE)), h = onepole(34.0f), mk = onepole(260.0f);
    for (i = 0; i < NBV; i++) {
        gv_t *v = &bv[i];
        float *d = bdl[i], lp, c, g, m = 0.0f, L;
        uint16_t w;
        if (!v->on)
            continue;
        voices++;
        w = v->w, lp = v->lp, c = v->c, g = v->g, L = v->len;
        for (j = 0; j < n; j++) {
            float rp = (float)w - L + (float)BDL, fr, y;
            int32_t ip = (int32_t)rp;
            fr = rp - (float)ip;
            y = d[ip & (BDL - 1)];
            y += (d[(ip + 1) & (BDL - 1)] - y) * fr;
            lp += (y - lp) * c;
            d[w] = lp * g;
            w = (uint16_t)((w + 1u) & (BDL - 1u));
            pbl[j] += y * v->amp;
            m = fm_maxf(m, fm_fabsf(y));
        }
        v->w = w;
        v->lp = fm_flush(lp);
        v->lvl = m * v->amp;
        if (v->gate > 0) {
            v->gate -= (int32_t)n;
            if (v->gate <= 0)
                damp(v, 0.045f);
        }
        if (v->lvl < 2e-4f)
            v->on = 0;
    }
    if (!voices && fm_fabsf(ba_lp2) < 1e-6f)
        return 0;
    for (j = 0; j < n; j++) {
        float x = pbl[j] * 0.62f;
        ba_hp += (x - ba_hp) * h;
        x -= ba_hp;
        ba_mid += (x - ba_mid) * mk;             /* (the low end a little up) */
        x = softclip(x + 0.55f * ba_mid);
        ba_lp += (x - ba_lp) * a;
        ba_lp2 += (ba_lp - ba_lp2) * a;
        pbl[j] = pbr[j] = ba_lp2;
    }
    ba_lp = fm_flush(ba_lp), ba_lp2 = fm_flush(ba_lp2), ba_hp = fm_flush(ba_hp), ba_mid = fm_flush(ba_mid);
    return voices;
}

static void render_drums(uint32_t n)
{
    int i, k;
    uint32_t j;
    for (i = 0; i < D_NSKIN; i++) {
        const skin_t *s = &SKIN[i];
        float a = sk[i].a, b = sk[i].b, fe = sk[i].fe, p1 = sk[i].p1, p2 = sk[i].p2, da, db_, df, gl, gr;
        if (a < 1e-3f && b < 1e-3f)
            continue;
        da = tau(s->t), db_ = tau(s->t2), df = tau(s->fet);
        gl = s->lvl * (1.0f - s->pan), gr = s->lvl * (1.0f + s->pan);
        for (j = 0; j < n; j++) {
            float f = (s->f0 + s->fe * fe) * (1.0f / EN_SR), y;
            p1 += f, p2 += f * s->r2;
            p1 -= p1 >= 1.0f ? 1.0f : 0.0f, p2 -= p2 >= 1.0f ? 1.0f : 0.0f;
            y = fm_sin_turns(p1) * a + fm_sin_turns(p2) * b * s->a2;
            fe *= df, a *= da, b *= db_;
            pbl[j] += y * gl, pbr[j] += y * gr;
        }
        sk[i].a = a, sk[i].b = b, sk[i].fe = fe, sk[i].p1 = p1, sk[i].p2 = p2;
        if (a < 1e-3f && b < 1e-3f)
            sk[i].a = sk[i].b = 0.0f;
    }
    for (i = 0; i < D_NWOOD; i++) {
        float gl = 1.0f - WOOD[i].pan, gr = 1.0f + WOOD[i].pan;
        if (wd_left[i] <= 0)
            continue;
        for (k = 0; k < 3; k++) {
            float y1 = wd[i][k].y1, y2 = wd[i][k].y2, b1 = wd[i][k].b1, b2 = wd[i][k].b2;
            for (j = 0; j < n; j++) {
                float y = b1 * y1 - b2 * y2;
                y2 = y1, y1 = y;
                pbl[j] += y * gl;
                pbr[j] += y * gr;
            }
            wd[i][k].y1 = y1, wd[i][k].y2 = y2;
        }
        wd_left[i] -= (int)n;
        if (wd_left[i] <= 0)
            for (k = 0; k < 3; k++)
                wd[i][k].y1 = wd[i][k].y2 = 0.0f;
    }
    for (i = 0; i < NCL; i++) {                  /* the hands */
        float e = cl[i].e, t = cl[i].t, z1 = cl[i].z1, z2 = cl[i].z2, td;
        if (!cl[i].wait && e < 1e-3f && t < 1e-3f)
            continue;
        td = tau(0.030f);
        for (j = 0; j < n; j++) {
            float x, o;
            if (cl[i].wait && !--cl[i].wait)
                e = cl[i].v, t = cl[i].v * 0.16f;
            x = noise() * (e + t);
            o = cl[i].b0 * x + z1;               /* (b1 = 0, b2 = -b0) */
            z1 = -cl[i].a1 * o + z2;
            z2 = -cl[i].b0 * x - cl[i].a2 * o;
            e *= cl_f, t *= td;
            pbl[j] += o * cl[i].gl, pbr[j] += o * cl[i].gr;
        }
        cl[i].e = fm_flush(e), cl[i].t = fm_flush(t), cl[i].z1 = fm_flush(z1), cl[i].z2 = fm_flush(z2);
    }
    if (dr.sh_a > 0.0f) {                        /* the shaker: the beads thrown, then landing */
        float up = 1.0f - tau(0.007f), dn = tau(0.020f), f = 0.80f;
        for (j = 0; j < n; j++) {
            float x;
            dr.sh_e += (dr.sh_t - dr.sh_e) * up;
            dr.sh_t *= dn;
            x = noise() * dr.sh_e * dr.sh_a;
            dr.sh_lp += f * dr.sh_bp;
            dr.sh_bp += f * (x - dr.sh_lp - 0.9f * dr.sh_bp);
            pbl[j] += dr.sh_bp * 0.24f;
            pbr[j] += dr.sh_bp * 0.10f;
        }
        if (dr.sh_t < 1e-3f && dr.sh_e < 2e-3f)
            dr.sh_a = dr.sh_e = dr.sh_lp = dr.sh_bp = 0.0f;
    }
    if (dr.ha > 1e-3f) {                         /* the hat */
        float a1 = onepole(7200.0f);
        for (j = 0; j < n; j++) {
            float x = noise() * dr.ha;
            dr.h1 += (x - dr.h1) * a1;
            x -= dr.h1;
            dr.h2 += (x - dr.h2) * a1;
            x -= dr.h2;
            dr.ha *= dr.hd;
            pbl[j] += x * 0.34f;
            pbr[j] += x * 0.50f;
        }
    }
    if (dr.sl > 1e-3f) {                         /* fingers on a skin, a slap: a band of noise */
        float a1 = onepole(3600.0f), a2 = onepole(700.0f);
        for (j = 0; j < n; j++) {
            float x = noise() * dr.sl;
            dr.sl_lp += (x - dr.sl_lp) * a1;
            dr.sl_hp += (dr.sl_lp - dr.sl_hp) * a2;
            dr.sl *= dr.sl_d;
            x = (dr.sl_lp - dr.sl_hp) * 0.5f;
            pbl[j] += x * 0.8f, pbr[j] += x * 1.1f;
        }
    }
    if (dr.sn > 1e-3f) {                         /* the snare's wires */
        float a1 = onepole(7000.0f), a2 = onepole(1500.0f), d = tau(0.055f);
        for (j = 0; j < n; j++) {
            float x = noise() * dr.sn;
            dr.sn_lp += (x - dr.sn_lp) * a1;
            dr.sn_hp += (dr.sn_lp - dr.sn_hp) * a2;
            dr.sn *= d;
            x = (dr.sn_lp - dr.sn_hp) * 0.30f;
            pbl[j] += x, pbr[j] += x;
        }
    }
}

/* the fire: a low breath and a softer one above it, each swelling and sinking on its own; now and then the wood
 * shifts, a small rustle that comes and goes over a few hundredths of a second. No clicks */
static void render_fire(uint32_t n)
{
    uint32_t j;
    float v = par[P_FIRE] > 0 && en_playing ? pf(P_FIRE) : 0.0f, k = (float)n / EN_SR, l1, l2, m1, m2, c1, c2, a0, b0, da, db_, dc, g0, dg;
    v = v * v * 0.22f;
    g0 = fi.g;
    fi.g += (v - fi.g) * fm_minf(k / 0.25f, 1.0f);
    if (fi.g < 1e-5f && v == 0.0f) {
        fi.g = 0.0f;
        return;
    }
    if (frand() < k * 5.0f)
        fi.a_t = 0.55f + 0.45f * frand();
    if (frand() < k * 7.0f)
        fi.b_t = frand() * frand();
    if ((fi.next -= (int32_t)n) <= 0) {
        fi.next = (int32_t)(EN_SR * (0.25f + 1.6f * frand() * frand()));
        fi.crt = 0.25f + 0.75f * frand();
    }
    a0 = fi.a, b0 = fi.b;
    fi.a += (fi.a_t - fi.a) * fm_minf(k / 0.16f, 1.0f);
    fi.b += (fi.b_t - fi.b) * fm_minf(k / 0.10f, 1.0f);
    da = (fi.a - a0) / (float)n, db_ = (fi.b - b0) / (float)n, dg = (fi.g - g0) / (float)n;
    l1 = onepole(210.0f), l2 = onepole(60.0f), m1 = onepole(900.0f), m2 = onepole(320.0f), c1 = onepole(2100.0f), c2 = onepole(800.0f);
    dc = 1.0f - tau(0.012f);
    for (j = 0; j < n; j++) {
        float x = noise(), lo, mi, cr;
        fi.n1 += (x - fi.n1) * l1, fi.n2 += (fi.n1 - fi.n2) * l2;
        lo = (fi.n1 - fi.n2) * 2.6f * a0;
        fi.n3 += (x - fi.n3) * m1, fi.n4 += (fi.n3 - fi.n4) * m2;
        mi = (fi.n3 - fi.n4) * 0.55f * b0;
        fi.cr += (fi.crt - fi.cr) * dc;          /* (in over 12 ms, out over about 40) */
        fi.crt *= 0.99945f;
        fi.c1 += (x * fi.cr - fi.c1) * c1, fi.c2 += (fi.c1 - fi.c2) * c2;
        cr = (fi.c1 - fi.c2) * 0.28f;
        bufl[j] += (lo + mi * 0.9f + cr * 0.7f) * g0;
        bufr[j] += (lo * 0.94f + mi * 1.1f + cr) * g0;
        a0 += da, b0 += db_, g0 += dg;
    }
}

/* a part's buffer into the mix at its level, and on to the room and the spring; then cleared for the next */
static void part_in(int p, int knob, uint32_t n, float lv, float send, float spend, int more)
{
    uint32_t j;
    float tg = mix_g(knob), g0 = part_gs[p], g1 = g0 + (tg - g0) * fm_minf((float)n / (0.03f * EN_SR), 1.0f), g, dg, pk = 0.0f;
    if (tg == 0.0f && g1 < 1e-3f)
        g1 = 0.0f;
    g = g0 * lv;
    dg = (g1 - g0) * lv / (float)n;
    for (j = 0; j < n; j++) {
        float l = pbl[j] * g, r = pbr[j] * g, m = (l + r) * 0.5f;
        bufl[j] += l, bufr[j] += r;
        snd[j] += m * send;
        spr[j] += m * spend;
        pk = fm_maxf(pk, fm_fabsf(m));
        g += dg;
        pbl[j] = pbr[j] = 0.0f;
    }
    if (!more)                                   /* (more: another guitar of the same part follows) */
        part_gs[p] = g1;
    en_part_peak[p] = fm_maxf(en_part_peak[p] * (more ? 1.0f : 0.98f), pk);
}
static void pan_in(int i, uint32_t n, float pan)
{
    uint32_t j;
    float gl = 1.0f - pan, gr = 1.0f + pan, *b = gb[i];
    for (j = 0; j < n; j++) {
        pbl[j] = b[j] * gl, pbr[j] = b[j] * gr;
        b[j] = 0.0f;
    }
}

static void render_spring(uint32_t n)
{
    uint32_t j;
    int s, k;
    float wet = pf(P_ROOM) * (guitar_t ? 1.0f : 0.0f), g = 1.5f * wet, lp = 0.55f;
    for (j = 0; j < n; j++) {
        float u, l, r;
        sp.l1 += (spr[j] - sp.l1) * 0.36f;       /* (about 3.1 kHz, twice) */
        sp.l2 += (sp.l1 - sp.l2) * 0.36f;
        sp.acc += sp.l2;
        if (++sp.k >= 4) {
            float in = sp.acc * 0.25f;
            sp.k = 0, sp.acc = 0.0f;
            for (s = 0; s < NSP; s++) {
                float x = sp_b[s][(sp.w - SPN[s]) & 511], *z = sp_a[s];
                sp.lp[s] += (x - sp.lp[s]) * lp;
                sp.dc[s] += (sp.lp[s] - sp.dc[s]) * 0.06f;
                x = in * (s ? -0.8f : 0.8f) - 0.60f * (sp.lp[s] - sp.dc[s]);
                for (k = 0; k < NAP; k++) {      /* y = a x + x1 - a y1, one state each */
                    float y = 0.70f * x + z[k];
                    z[k] = x - 0.70f * y;
                    x = y;
                }
                sp_b[s][sp.w] = x + 1e-20f;
                sp.was[s] = sp.out[s];
                sp.out[s] = sp.lp[s] - sp.dc[s];
            }
            sp.w = (sp.w + 1) & 511;
        }
        u = (float)sp.k * 0.25f;
        l = (sp.was[0] + (sp.out[0] - sp.was[0]) * u) * g;
        r = (sp.was[1] + (sp.out[1] - sp.was[1]) * u) * g;
        bufl[j] += l * 0.8f + r * 0.35f;
        bufr[j] += r * 0.8f + l * 0.35f;
    }
}
static void render_room(uint32_t n)
{
    uint32_t j;
    float rs = pf(P_ROOM), g = 0.56f + 0.26f * rs, damp_ = 0.45f, wet = rs <= 0.0f ? 0.0f : 0.08f + 0.50f * rs;
    for (j = 0; j < n; j++) {
        float in = snd[j], x[4], sum;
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
            rv_lp[i] += (y - rv_lp[i]) * (1.0f - damp_);
            rv_d[i][rv_p[i]] = rv_lp[i] + in * (i & 1 ? 0.5f : -0.5f);
            if (++rv_p[i] >= RV_N[i])
                rv_p[i] = 0;
        }
        bufl[j] += (x[0] + x[2] * 0.6f) * wet;
        bufr[j] += (x[1] + x[3] * 0.6f) * wet;
    }
    for (j = 0; j < 4; j++)
        rv_lp[j] = fm_flush(rv_lp[j]);
}

static void render_bus(int32_t *out, uint32_t n, float gain)
{
    uint32_t j;
    float hp_a = onepole(30.0f), lv_rel = tau(0.35f);
    for (j = 0; j < n; j++) {
        float l = bufl[j] * fade, r = bufr[j] * fade, x, vol;
        fade = fade < fade_t ? fm_minf(fade + fade_rate, fade_t) : fm_maxf(fade - fade_rate, fade_t);
        hp_l += (l - hp_l) * hp_a;
        hp_r += (r - hp_r) * hp_a;
        l -= hp_l;
        r -= hp_r;
        vu_acc_l += l * l;
        vu_acc_r += r * r;
        x = fm_maxf(fm_fabsf(l), fm_fabsf(r)) * gain;   /* the leveller: above -4 dB only */
        lev = x > lev ? x : lev * lv_rel;        /* (at once: no plucked edge gets past it) */
        vol = lev > 0.62f ? 0.62f / lev : 1.0f;
        l *= gain * vol;
        r *= gain * vol;
        out[2 * j] = (int32_t)(fm_tanhf(l) * 8300000.0f);
        out[2 * j + 1] = (int32_t)(fm_tanhf(r) * 8300000.0f);
    }
}

static void fire(const ev_t *e)
{
    switch (e->type) {
    case E_STR: pluck(e->chan, e->note, e->vel, e->gate, e->tone, e->from, e->ms, 0); break;
    case E_SLUR: slur(e->chan, e->note, e->vel, e->gate); break;
    case E_BASS: bass_on(e->note, e->vel, e->gate); break;
    case E_DRUM: drum_hit(e->note, e->vel); break;
    default:                                     /* a bar begins: its harmony */
        en_chord_pcs = e->pcs;
        en_ch_root = e->note;
        en_ch_minor = e->x;
        return;
    }
    if (e->lane < L_N)
        log_note(e->lane, e->note, e->vel, e->lms, e->x);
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
        int i, seq = 0, voices, any = 0;
        if (en_playing) {
            if (en_phase == PH_GAP) {
                if (gap_left <= 0) {
                    fade = fade_t = 1.0f;
                    new_piece();
                    bar_left = EN_SR * 0.1f;
                } else if ((int)k > gap_left) {
                    k = (uint32_t)gap_left;
                }
            } else if (skipping && fade < 0.002f) {   /* skipped: faded out, a short quiet */
                quiet();
                skipping = 0;
                en_phase = PH_GAP;
                gap_left = (int)(EN_SR * 0.8f);
            } else if (pc.ended && ring_left > 0) {
                if (ring_left <= (int)k) {       /* the last note has rung */
                    hush(0.5f);
                    ring_left = 0;
                    en_phase = PH_GAP;
                    gap_left = (int)(EN_SR * 1.8f);
                } else {
                    ring_left -= (int)k;
                }
            } else {
                if (bar_left <= 0.0f) {
                    if (pc.ended) {              /* the last bar played: let it ring */
                        en_phase = PH_END;
                        ring_left = (int)(EN_SR * 1.6f);
                    } else
                        bar_left += compose();
                }
                if (!(pc.ended && ring_left > 0)) {
                    seq = 1;
                    if ((float)k > bar_left)
                        k = (uint32_t)bar_left + 1u;
                }
            }
        }
        for (i = 0; i < ev_n;) {                 /* events due now fire; the chunk ends at the next one */
            if (evq[i].wait <= 0) {
                ev_t e = evq[i];
                evq[i] = evq[--ev_n];
                fire(&e);
            } else {
                if ((uint32_t)evq[i].wait < k)
                    k = (uint32_t)evq[i].wait;
                i++;
            }
        }
        if (k > n)
            k = n;
        if (k == 0)
            k = 1;
        for (i = 0; i < ev_n; i++)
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
            bufl[j] = bufr[j] = snd[j] = spr[j] = pbl[j] = pbr[j] = gb[0][j] = gb[1][j] = gb[2][j] = 0.0f;
        voices = render_strings(k, &any);
        {
            static const float GT[4] = {0.085f, 0.125f, 0.13f, 0.12f};
            const float g = GT[guitar_t] * sty(pc.style)->trim, room = guitar_t ? 0.24f : 0.40f;
            for (i = 0; i < 3; i++) {            /* (an amp goes on a moment after its guitar) */
                am[i].idle = any >> i & 1 ? 0 : am[i].idle + (int)k;
                if (am[i].idle < 9000)
                    guitar_tone(i, k);
            }
            pan_in(GT_LEAD, k, pc.one ? 0.10f : 0.06f);
            part_in(0, P_LEAD, k, g * (pc.one ? 1.75f : 1.42f), room, 0.85f, 0);
            pan_in(GT_RIFF, k, pc.one ? -0.12f : -0.42f);
            part_in(1, P_RHY, k, g * (pc.one ? 1.05f : 0.80f), room, 0.55f, 1);
            pan_in(GT_SEC, k, 0.50f);
            part_in(1, P_RHY, k, g * 0.78f, room, 0.50f, 0);
            voices += render_bass(k);
            part_in(2, P_BASS, k, 0.135f * sty(pc.style)->trim, 0.04f, 0.0f, 0);
            render_drums(k);
            part_in(3, P_PERC, k, 0.66f * sty(pc.style)->trim, 0.32f, 0.0f, 0);
        }
        en_voices = (uint8_t)voices;
        render_spring(k);
        render_room(k);
        render_fire(k);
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
/* one sound alone, for the tests' ear: what 0..6 a string (TN_*); 10 a hammer-on, 11 a pull-off, 12 a bend, 13 a slide
 * on the lead guitar; 30.. a drum (D_*) */
void en_dbg_play(int what, int guitar, int note, float vel, float sec)
{
    int32_t g = (int32_t)(sec * EN_SR);
    guitar_t = guitar;
    en_playing = 0;
    if (what == TN_BASS)
        bass_on(note, vel, g);
    else if (what < TN_BASS)
        pluck(what == TN_LEAD ? 6 : what >= TN_MUTE ? 10 : 2, note, vel, g, what == TN_ACOU ? TN_LEAD : what, 0, 0.0f, 0);
    else if (what < 30) {
        int gr = what == 11 ? 2 : -2;
        if (what < 12) {
            ev_t *e;
            pluck(6, note + gr, vel, g, TN_LEAD, 0, 0.0f, 0);
            if ((e = sched(E_SLUR, 2900)))
                e->chan = 6, e->note = (uint8_t)note, e->vel = vel, e->gate = g, e->lane = L_N;
        } else
            pluck(6, note, vel, g, TN_LEAD, 2, what == 12 ? 130.0f : 75.0f, 0);
    } else
        drum_hit(what - 30, vel);
}
float en_dbg_level(void) { return lev; }
#endif
