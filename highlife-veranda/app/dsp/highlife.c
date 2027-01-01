/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * HIGHLIFE VERANDA: ashtonwallen, 2026 */
/* The instrument (highlife.h). One compilation unit, -O2, with hl_tunes.c (the written music) and hl_band.c (the
 * players and the arrangement). The command queue, the render's shape and the room are AMB-1's by way of SLACK KEY
 * PORCH; the string began there too. The music, the grooves, the horns, organ and percussion are HIGHLIFE VERANDA's. */
#include "highlife.h"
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
    {"Tempo", 80, 140, 110}, {"Fullness", 0, 100, 60}, {"Tone", 0, 100, 50},   {"Sway", 0, 100, 25},
    {"Lead", 0, 100, 60},    {"Answers", 0, 100, 60},  {"Slides", 0, 100, 40}, {"Dynamics", 0, 100, 50},
    {"Room", 0, 100, 35},    {"Echo", 0, 100, 15},     {"Length", 0, 4, 1},
    {"Guitars", 0, 36, EN_MIX_0DB}, {"Bass", 0, 36, EN_MIX_0DB}, {"Drums", 0, 36, EN_MIX_0DB},
    {"Band", 0, 36, EN_MIX_0DB},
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
    if (i == P_LENGTH)
        put_s(put_u(buf, LEN_MIN[v < 0 ? 0 : v > 4 ? 4 : v]), " min");
    else if (i >= P_GTR && i <= P_BAND) {        /* a mix level: Off, or dB */
        if (v <= 0)
            put_s(buf, "Off");
        else if (v == EN_MIX_0DB)
            put_s(buf, "0 dB");
        else {
            char *e = buf;
            *e++ = v > EN_MIX_0DB ? '+' : '-';
            put_s(put_u(e, (uint32_t)(v > EN_MIX_0DB ? v - EN_MIX_0DB : EN_MIX_0DB - v)), " dB");
        }
    } else if (i == P_SWAY && v <= 0)
        put_s(buf, "Even");
    else if ((i == P_LEAD || i == P_ANS || i == P_SLIDE || i == P_ROOM || i == P_ECHO) && v <= 0)
        put_s(buf, "Off");
    else
        put_u(buf, (uint32_t)(v < 0 ? 0 : v));
}

#include "hl_tunes.c"

void en_chord_name(int root, int type, char *b)
{
    int r = (root % 12 + 12) % 12, flat = en_key == 5 || en_key == 10 || en_key == 3 || en_key == 8;
    put_s(put_s(b, r == 1 && flat ? "Db" : EN_NOTE_NAME[r]), CH[(unsigned)type < C_N ? type : 0].sym);
}
int en_ntunes(void) { return T_NTUNES; }
const char *en_tune_title(int t) { return TUNES[(unsigned)t < T_NTUNES ? t : 0].title; }

/* ------------------------------------------------------------- presets --- */
/* the user's ten (Tempo Fullness Tone Sway, Lead Answers Slides Dynamics, Room Echo) and the preset's own: the kind of
 * group, its tunes, keys and grooves, the guitars (0 steel-string, 1 electric, 2 an older, rounder electric), what
 * keeps the time (0 claves, 1 a bottle, 2 a bell), how many horns, the organ, the cloth on the screen, its level */
typedef struct {
    const char *name;
    uint8_t v[P_NSTYLE];
    uint8_t kind, tune[6], key[3], grv[2];
    uint8_t gt, time, nhorn, organ, cloth;
    float trim;
} style_t;
#define XX T_NONE
static const style_t STYLES[EN_NSTYLES] = {
    /*                    Tem  Ful Ton Swa  Lea Ans Sli Dyn  Roo Ech */
    {"Six Yards",       {112, 60, 55, 25, 60, 60, 40, 50, 32, 18}, KD_GUITAR,
     {T_MANGO, T_UMBRELLA, T_CANOE, T_HEN, T_BELL, T_DRIVER}, {0, 2, 3}, {G_STREET, G_QUICK}, 1, 2, 0, 0, 0, 1.0f},
    {"Bottle and Nail", {104, 55, 50, 30, 60, 60, 45, 50, 25, 0}, KD_PALM,
     {T_HEN, T_LADDER, T_SHOES, T_GUTTER, T_BELL, XX}, {0, 2, 5}, {G_ROLL, G_SKIP}, 0, 1, 0, 0, 1, 0.86f},
    {"Starched Collar", {110, 65, 50, 20, 60, 60, 35, 55, 42, 12}, KD_BAND,
     {T_TAILOR, T_CHAIRS, T_PEPPER, T_HAT, T_FRIDAY, XX}, {10, 0, 3}, {G_HALL, G_HALL}, 1, 2, 3, 1, 2, 1.0f},
    {"Tuesday No Nets", {102, 60, 50, 0, 60, 65, 45, 50, 40, 15}, KD_SIX,
     {T_UNCLE, T_GOAT, T_FERRY, T_AGAIN, XX, XX}, {0, 3, 9}, {G_CIRCLE, G_CIRCLE}, 1, 2, 0, 0, 3, 1.0f},
    {"Groundnut Paper", {96, 45, 42, 35, 60, 50, 50, 45, 30, 0}, KD_PALM,
     {T_KENKEY, T_GUTTER, T_LADDER, T_CANOE, XX, XX}, {2, 4, 0}, {G_SWEET, G_THREES}, 0, 0, 0, 0, 4, 0.86f},
    {"Brass Weights",   {95, 60, 40, 30, 60, 55, 40, 50, 50, 20}, KD_MODAL,
     {T_LORRY, T_ROPE, T_CHANGE, XX, XX, XX}, {0, 10, 2}, {G_SWAY, G_SWAY}, 2, 2, 2, 1, 5, 1.0f},
    {"Kola Change",     {122, 60, 65, 15, 60, 60, 35, 55, 28, 14}, KD_GUITAR,
     {T_UMBRELLA, T_MANGO, T_SHOES, T_BELL, T_DRIVER, XX}, {2, 4, 9}, {G_QUICK, G_STREET}, 1, 0, 0, 0, 6, 1.0f},
    {"Double Breasted", {104, 65, 40, 30, 60, 55, 35, 50, 50, 10}, KD_BAND,
     {T_FRIDAY, T_MINISTER, T_TAILOR, T_HAT, XX, XX}, {10, 3, 8}, {G_POLISH, G_HALL}, 2, 0, 3, 1, 7, 1.0f},
    {"Wawa Bench",      {95, 30, 35, 40, 60, 45, 55, 40, 38, 0}, KD_PALM,
     {T_KENKEY, T_HEN, T_SHOES, T_GUTTER, XX, XX}, {7, 9, 7}, {G_SWEET, G_ROLL}, 0, 0, 0, 0, 1, 0.86f},
    {"Lorry Slogan",    {125, 75, 60, 10, 60, 65, 35, 60, 25, 10}, KD_GUITAR,
     {T_DRIVER, T_PEPPER, T_UMBRELLA, T_CANOE, T_BELL, XX}, {7, 9, 2}, {G_QUICK, G_QUICK}, 1, 2, 0, 0, 2, 1.0f},
    {"Yellow Gallon",   {116, 70, 58, 0, 60, 60, 40, 55, 30, 12}, KD_SIX,
     {T_AGAIN, T_UNCLE, T_RIVER, T_FERRY, XX, XX}, {2, 7, 0}, {G_CIRCLE, G_CIRCLE}, 1, 1, 0, 0, 0, 1.0f},
    {"Radiogram Legs",  {98, 55, 30, 35, 60, 55, 45, 45, 55, 8}, KD_BAND,
     {T_MINISTER, T_CHAIRS, T_FRIDAY, T_TAILOR, XX, XX}, {8, 3, 5}, {G_POLISH, G_POLISH}, 2, 0, 2, 1, 4, 1.0f},
    {"Cocoa Receipt",   {102, 50, 45, 30, 60, 65, 50, 50, 45, 22}, KD_MODAL,
     {T_CHANGE, T_ROPE, T_LORRY, XX, XX, XX}, {2, 0, 3}, {G_SWAY, G_SWAY}, 1, 0, 0, 1, 3, 1.0f},
    {"White Kerchief",  {118, 75, 58, 15, 60, 65, 35, 60, 38, 12}, KD_BAND,
     {T_HAT, T_PEPPER, T_CHAIRS, T_TAILOR, XX, XX}, {0, 10, 5}, {G_HALL, G_HALL}, 1, 2, 3, 1, 6, 1.0f},
};
#undef XX
static const style_t *sty(int i) { return &STYLES[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return sty(i)->name; }
int en_style_kind(int i) { return sty(i)->kind; }
int en_style_horns(int i) { return sty(i)->nhorn; }
void en_style_recipe(int i, int16_t *par)
{
    int k;
    for (k = 0; k < P_NSTYLE; k++)
        par[k] = sty(i)->v[k];
}
const char *en_kind_name(int k)
{
    static const char *const N[KD_N] = {"Palm-wine", "Guitar band", "Dance band", "Slow highlife", "Twelve-eight"};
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
volatile uint8_t en_playing, en_phase, en_repeat_on, en_key, en_tune, en_six, en_bpm = 110, en_cloth;
volatile uint8_t en_section = 'I';
volatile uint32_t en_track_no, en_track_seed, en_seed_base = 0x484C5631u, en_track_ms, en_track_len_ms;
volatile uint16_t en_chord_pcs;
volatile uint8_t en_voices;
volatile float en_vu_l, en_vu_r;
volatile float en_part_peak[4];
volatile uint32_t en_now_ms, en_notes_played, en_tracks_played, en_bar_on, en_bar_ms = 2000u, en_bar_no;
volatile en_logn_t EN_LOG[EN_NLOG];
volatile uint32_t en_log_w;
volatile en_chl_t EN_CHL[EN_NCH];
volatile uint32_t en_ch_w;
#ifdef EN_HOST
void (*en_dbg_note)(int bar, int tick, int lane, int note, float vel, int dur, int x);
void (*en_dbg_chord)(int bar, int tick, int root_pc, int type, uint16_t pcs, uint16_t scale, int section, int ib);
int en_force_tune = -1;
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
static float bufl[BLK], bufr[BLK], snd[BLK], ech[BLK];   /* the mix, what goes to the room, to the echo */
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
 * sets its ring. A steel-string guitar has a second line, the string's other plane, a hair off in pitch, duller and
 * slower to fade. The pluck fills the line with the string's shape as the pick leaves it: where it was picked, how
 * hard, and, on an electric, where the pickup sits. A new note on a string stops what it was ringing. */
#define NV 15
#define NBV 2                                    /* the bass's own two lines, longer */
#define DL 1024
#define BDL 2048
enum { TN_STEEL, TN_PICK, TN_LEAD, TN_MUTE, TN_OPEN, TN_BASS };
typedef struct {
    float len, len_t, glide;                     /* the line's length, where it glides to, and how fast (per sample) */
    float r2, c2, g2, lp2;                       /* the second plane: its length over the first's, loss, gain, state */
    float c, g, lp;                              /* the loss filter (1 - pole), the loop's gain */
    float gl, gr, amp;
    float vph, vinc, vdep, vamt;                 /* a slight vibrato on the long notes */
    float lvl;
    int32_t gate;                                /* samples held; < 0 till told; 0 let go */
    uint32_t age;
    uint16_t w;
    uint8_t on, chan, note, steel, player, damped;
} gv_t;
static gv_t gv[NV], bv[NBV];
static float gdl[NV][DL] EN_POOL;
static float gd2[NV][DL] EN_POOL;
static float bdl[NBV][BDL] EN_POOL;
static float shp[BDL] EN_POOL;
static uint32_t gv_clock;
static int guitar_t;                             /* the piece's guitars: 0 steel-string, 1 and 2 electric */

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
    static const float KL[6] = {3.0f, 4.0f, 3.4f, 24.0f, 9.0f, 6.0f};
    float f0 = mtof(note), t60, kl = KL[tone] * (1.35f - 0.7f * pf(P_TONE)), pd, hg, len;
    int dl = tone == TN_BASS ? BDL : DL;
    t60 = fm_clampf(6.5f * fm_exp2f(-(note - 45.0f) * (1.0f / 24.0f)), 1.6f, 7.0f);
    if (tone == TN_MUTE)
        t60 = 0.17f;
    else if (tone == TN_OPEN)
        t60 = 0.5f;
    else if (tone == TN_BASS)
        t60 = 3.2f;
    loss(f0, kl, &v->c, &hg, &pd);
    len = fm_clampf(EN_SR / f0 - pd, 4.0f, (float)(dl - 4));
    v->g = fm_expf(-6.9078f / (t60 * f0)) / hg;
    if (v->steel) {
        float pd2, hg2;
        v->g = fm_expf(-6.9078f / (t60 * 0.75f * f0)) / hg;
        loss(f0, kl * 2.2f, &v->c2, &hg2, &pd2);
        v->g2 = fm_expf(-6.9078f / (t60 * 1.5f * f0)) / hg2;
        v->r2 = fm_clampf((EN_SR / f0 * 0.99945f - pd2) / len, 0.5f, 2.0f);
    }
    return len;
}
/* the shape let go by the pick: two slopes (which the bridge and a pickup hear as a pulse), rounded by the pick's width,
 * with what the pickup's place takes out; made into the line behind w, at a set loudness */
static float excite(float *d, float *d2, uint16_t w, int dl, float len, float vel, int tone)
{
    static const float BETA[6] = {0.17f, 0.15f, 0.11f, 0.12f, 0.12f, 0.20f};
    static const float FC[6] = {4600.0f, 2600.0f, 2900.0f, 2400.0f, 2800.0f, 1150.0f};
    float beta = BETA[tone] + 0.02f * frand(), tn = pf(P_TONE), e = 0.0f, mean = 0.0f, s1, s2;
    float cs = onepole(FC[tone] * (0.55f + 0.9f * tn) * (0.55f + 0.9f * vel));
    float nz = tone == TN_BASS ? 0.01f : tone == TN_STEEL ? 0.12f * vel : 0.07f * vel;
    int n = (int)len + 2, k, pk;
    if (n > dl - 2)
        n = dl - 2;
    s1 = s2 = -beta;
    for (k = 0; k < n; k++) {
        float x = ((float)k + 0.5f) / (float)n, y = x < beta ? 1.0f - beta : -beta;
        s1 += (y + nz * noise() - s1) * cs;
        s2 += (s1 - s2) * cs;
        shp[k] = s2;
    }
    pk = tone == TN_STEEL ? 0 : (int)((tone == TN_LEAD ? 0.16f : tone == TN_BASS ? 0.3f : 0.125f) * (float)n);
    for (k = 0; k < n; k++) {
        uint16_t i = (uint16_t)(w - n + k) & (dl - 1);
        float y = shp[k] - (pk ? 0.62f * shp[k >= pk ? k - pk : k - pk + n] : 0.0f);
        d[i] = y;
        mean += y;
        e += y * y;
    }
    mean /= (float)n;
    e = 1.0f / (fm_sqrtf(e / (float)n) + 1e-6f);
    for (k = 0; k < n; k++) {
        uint16_t i = (uint16_t)(w - n + k) & (dl - 1);
        d[i] = (d[i] - mean) * e;
        if (d2)
            d2[i] = d[i];
    }
    return 0.1f + 0.9f * fm_powf(vel, 1.4f);
}

/* a note on a guitar. chan: which string of which guitar (the keys: 32 and up); from: where it slides in from, in
 * semitones, over ms; pan -1..1 */
static void pluck(int chan, int note, float vel, int32_t gate, int tone, int from, float ms, float pan, int player)
{
    gv_t *v = 0;
    int i;
    float lo = 1e9f, len;
    for (i = 0; i < NV; i++)                     /* the string picked again: what it rang, stopped */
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
    vel = fm_clampf(vel, 0.02f, 1.0f);
    if (!guitar_t && tone != TN_MUTE)
        tone = TN_STEEL;
    v->steel = (uint8_t)(tone == TN_STEEL);
    v->note = (uint8_t)note;
    len = string_set(v, (float)note, tone);
    v->len = v->len_t = len;
    v->glide = 0.0f;
    if (from) {
        v->len = fm_clampf(len * fm_exp2f(-(float)from * (1.0f / 12.0f)), 4.0f, (float)(DL - 4));
        v->glide = (len - v->len) / (ms * 0.001f * EN_SR);
    }
    v->lp = v->lp2 = 0.0f;
    v->amp = excite(gdl[v - gv], v->steel ? gd2[v - gv] : 0, v->w, DL, v->len, vel, tone);
    v->amp *= 1.0f - 0.25f * fm_clampf(((float)note - 67.0f) / 24.0f, 0.0f, 1.0f);
    if (chan >= 6 && chan < 10)                  /* the tune, in front of the picking */
        v->amp *= guitar_t ? 1.32f : 1.5f;
    v->gl = 0.6f * (1.0f - pan);
    v->gr = 0.6f * (1.0f + pan);
    v->vph = frand();
    v->vinc = (4.8f + 0.8f * frand()) / EN_SR;
    v->vdep = tone == TN_LEAD && gate > (int32_t)(0.35f * EN_SR) ? 0.0016f : 0.0f;
    v->vamt = 0.0f;
    v->lvl = 1.0f;
    v->gate = gate;
    v->on = 1;
    v->chan = (uint8_t)chan;
    v->player = (uint8_t)player;
    v->damped = 0;
    v->age = gv_clock++;
}
static void key_off_player(int note)
{
    int i;
    for (i = 0; i < NV; i++)
        if (gv[i].on && gv[i].player && gv[i].note == note && gv[i].gate < 0)
            damp(&gv[i], 0.12f);
}
static void bass_on(int note, float vel, int32_t gate)
{
    gv_t *v = &bv[0];
    int i;
    for (i = 0; i < NBV; i++)
        if (bv[i].on && !bv[i].damped)
            damp(&bv[i], 0.02f);
    for (i = 1; i < NBV; i++)
        if (!bv[i].on || bv[i].lvl < v->lvl || !v->on)
            v = v->on ? &bv[i] : v;
    v->steel = 0;
    v->note = (uint8_t)note;
    v->len = string_set(v, (float)note, TN_BASS);
    v->lp = 0.0f;
    v->amp = excite(bdl[v - bv], 0, v->w, BDL, v->len, vel, TN_BASS);
    v->lvl = 1.0f;
    v->gate = gate;
    v->on = 1;
    v->damped = 0;
}

/* -------------------------------------------------------------- horns --- */
/* three players: a band-limited saw (the sax's hollowed by a square), a low-pass that opens with the breath a little
 * behind the loudness, two formants, a breath of noise, a scoop into the note and a vibrato that comes late */
typedef struct {
    float ph, inc, f0, env, peak, br, vph, age, scoop, g, s1, s2, nlp;
    float z[2][2];
    float lvl, pan;
    int32_t gate;
    uint8_t on, kind;
} hn_t;
#define NH 3
static hn_t hn[NH];
static struct { float b0, a1, a2, g; } hf[NH][2];
static void horn_set(void)
{
    static const float F[NH][2] = {{1250.0f, 2700.0f}, {720.0f, 1750.0f}, {520.0f, 1150.0f}};
    static const float Q[NH][2] = {{1.4f, 2.0f}, {1.7f, 2.2f}, {1.5f, 1.8f}}, G[NH][2] = {{1.9f, 1.0f}, {1.5f, 0.9f}, {1.3f, 0.8f}};
    int i, k;
    for (i = 0; i < NH; i++)
        for (k = 0; k < 2; k++) {
            float w = FM_TWO_PI * F[i][k] / EN_SR, al = fm_sinf(w) / (2.0f * Q[i][k]), a0 = 1.0f + al;
            hf[i][k].b0 = al / a0;
            hf[i][k].a1 = -2.0f * fm_cosf(w) / a0;
            hf[i][k].a2 = (1.0f - al) / a0;
            hf[i][k].g = G[i][k];
        }
}
static void horn_on(int i, int note, float vel, int32_t gate)
{
    hn_t *h = &hn[i % NH];
    int slur = h->on && h->gate > 0 && h->gate < (int32_t)(0.03f * EN_SR);
    h->f0 = mtof((float)note + (i == 1 ? 0.05f : i == 2 ? -0.04f : 0.0f));
    h->peak = 0.25f + 0.75f * vel;
    h->gate = gate;
    h->age = slur ? 0.05f : 0.0f;
    h->scoop = slur ? -0.004f : -0.012f - 0.012f * frand();
    h->kind = (uint8_t)(i % NH);
    h->pan = i == 0 ? 0.16f : i == 1 ? -0.34f : 0.42f;
    if (!h->on) {
        h->env = h->br = 0.0f;
        h->s1 = h->s2 = 0.0f;
    } else if (!slur)
        h->env *= 0.35f;                         /* (tongued) */
    h->on = 1;
}

/* -------------------------------------------------------------- organ --- */
#define NO 6
#define OT 512
typedef struct {
    float ph, inc, env, vel;
    int32_t gate;
    uint8_t on;
} og_t;
static og_t og[NO];
static float otab[OT + 1];
static float og_vib, og_lp, og_b[BLK];
static void organ_table(void)                    /* drawbars, over the sixteen-foot pitch */
{
    static const float H[9] = {0.0f, 0.42f, 0.80f, 0.40f, 0.42f, 0.0f, 0.14f, 0.0f, 0.14f};
    int i, k;
    for (i = 0; i <= OT; i++) {
        float y = 0.0f;
        for (k = 1; k <= 8; k++)
            if (H[k] > 0.0f)
                y += H[k] * fm_sin_turns((float)((i * k) % OT) * (1.0f / (float)OT));
        otab[i] = y * 0.5f;
    }
}
static void organ_on(int note, float vel, int32_t gate)
{
    int i, b = 0;
    float lo = 1e9f;
    for (i = 0; i < NO; i++) {
        float l = og[i].on ? og[i].env + (og[i].gate > 0 ? 10.0f : 0.0f) : -1.0f;
        if (l < lo)
            lo = l, b = i;
    }
    og[b].inc = mtof((float)note - 12.0f) / EN_SR;
    if (!og[b].on)
        og[b].env = 0.0f, og[b].ph = frand();
    og[b].vel = vel;
    og[b].gate = gate;
    og[b].on = 1;
}

/* --------------------------------------------------------- percussion --- */
enum { D_CLAVE, D_BOTTLE, D_BELL_H, D_BELL_L, D_CONGA_L, D_CONGA_H, D_SLAP, D_MUTE, D_STICK, D_NMODAL,
       D_KICK = D_NMODAL, D_SHAKER, D_HAT, D_OPEN, D_SNARE, D_N };
typedef struct { float f, t60, a; } mode_t_;
typedef struct { float b1, b2, y1, y2, a; } md_t;
static const struct {
    uint8_t n;
    float pan, lvl;
    mode_t_ m[4];
} DRM[D_NMODAL] = {                              /* struck things, as a few ringing modes */
    {2, 0.34f, 0.44f, {{2460.0f, 0.085f, 1.0f}, {3690.0f, 0.035f, 0.35f}}},
    {4, 0.34f, 0.25f, {{2870.0f, 0.20f, 1.0f}, {4610.0f, 0.13f, 0.55f}, {7240.0f, 0.07f, 0.3f}, {1390.0f, 0.05f, 0.3f}}},
    {3, 0.34f, 0.27f, {{868.0f, 0.30f, 0.85f}, {2215.0f, 0.20f, 0.5f}, {3540.0f, 0.12f, 0.25f}}},
    {3, 0.34f, 0.31f, {{584.0f, 0.36f, 0.9f}, {1502.0f, 0.24f, 0.5f}, {2690.0f, 0.13f, 0.22f}}},
    {2, -0.30f, 0.60f, {{186.0f, 0.34f, 1.0f}, {301.0f, 0.10f, 0.45f}}},
    {2, -0.14f, 0.48f, {{278.0f, 0.26f, 1.0f}, {447.0f, 0.08f, 0.45f}}},
    {2, -0.14f, 0.34f, {{352.0f, 0.06f, 0.8f}, {905.0f, 0.04f, 0.6f}}},
    {1, -0.22f, 0.30f, {{244.0f, 0.055f, 1.0f}}},
    {2, 0.06f, 0.26f, {{1690.0f, 0.040f, 0.8f}, {790.0f, 0.055f, 0.7f}}},
};
static md_t dm[D_NMODAL][4];
static int dm_left[D_NMODAL];
static struct {
    float kph, kf, ka;                           /* the kick */
    float sh_a, sh_e, sh_t, sh_lp, sh_bp;        /* the shaker */
    float ha, hd, h1, h2;                        /* the hat */
    float sl, sl_d, sn, sl_lp, sl_hp;            /* the slap's and the snare's noise */
} dr;
static void drums_init(void)
{
    int i, k;
    for (i = 0; i < D_NMODAL; i++)
        for (k = 0; k < DRM[i].n; k++) {
            float w = FM_TWO_PI * DRM[i].m[k].f / EN_SR, r = fm_expf(-6.9078f / (DRM[i].m[k].t60 * EN_SR));
            dm[i][k].b1 = 2.0f * r * fm_cosf(w);
            dm[i][k].b2 = r * r;
            dm[i][k].a = DRM[i].m[k].a * fm_sinf(w);
            dm[i][k].y1 = dm[i][k].y2 = 0.0f;
        }
    for (i = 0; i < D_NMODAL; i++)
        dm_left[i] = 0;
    __builtin_memset(&dr, 0, sizeof dr);
}
static void drum_hit(int d, float v)
{
    int k;
    if (d < D_NMODAL) {
        if (d == D_SLAP || d == D_MUTE)          /* the same skin, stopped */
            dm_left[D_CONGA_H] = dm_left[D_CONGA_H] > 600 ? 600 : dm_left[D_CONGA_H];
        for (k = 0; k < DRM[d].n; k++) {
            dm[d][k].y1 = dm[d][k].y1 * 0.4f + dm[d][k].a * v * DRM[d].lvl * (k ? 0.5f + 0.5f * v : 1.0f);
            dm[d][k].y2 *= 0.4f;
        }
        dm_left[d] = (int)(DRM[d].m[0].t60 * 1.15f * EN_SR);
        if (d == D_SLAP)
            dr.sl = fm_maxf(dr.sl, v * 0.5f), dr.sl_d = tau(0.016f);
        else if (d == D_MUTE || d == D_CONGA_H || d == D_CONGA_L)
            dr.sl = fm_maxf(dr.sl, v * 0.10f), dr.sl_d = tau(0.008f);
        return;
    }
    switch (d) {
    case D_KICK: dr.kph = 0.0f, dr.kf = 1.0f, dr.ka = v; break;
    case D_SHAKER: dr.sh_a = v, dr.sh_t = 1.0f; break;
    case D_HAT: dr.ha = v * 0.8f, dr.hd = tau(0.022f); break;
    case D_OPEN: dr.ha = v, dr.hd = tau(0.075f); break;
    case D_SNARE: dr.sl = fm_maxf(dr.sl, v * 0.42f), dr.sl_d = tau(0.045f), dm[D_MUTE][0].y1 += dm[D_MUTE][0].a * v * 0.16f,
                  dm_left[D_MUTE] = 2500; break;
    default: break;
    }
}

/* -------------------------------------------------------------- spaces --- */
/* the room: four delay lines, a Householder mix, damped; three diffusers before. The echo: one line, 0.14 s */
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
#define ECN 6174
static float ec_buf[ECN] EN_POOL;
static int ec_p;
static float ec_lp;

/* -------------------------------------------------------- the sequence --- */
#define NEV 288
enum { E_STR, E_BASS, E_HORN, E_ORGAN, E_DRUM, E_CHORD, E_BAR };
typedef struct {
    int32_t wait, gate;
    float vel, pan;
    uint16_t pcs, lms;
    uint8_t type, note, chan, tone, lane, x, root, ctype;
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

#include "hl_band.c"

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
    for (i = 0; i < NH; i++)
        hn[i].on = 0;
    for (i = 0; i < NO; i++)
        og[i].on = 0;
    for (i = 0; i < D_NMODAL; i++)
        dm_left[i] = 0;
    dr.ka = dr.sh_a = dr.ha = dr.sl = 0.0f;
    ev_n = 0;
}
static void hush(float t)                        /* everyone stops: the strings by the palm, the horns' breath, the keys */
{
    int i;
    ev_n = 0;
    for (i = 0; i < NV; i++)
        if (gv[i].on && !gv[i].player)
            damp(&gv[i], t);
    for (i = 0; i < NBV; i++)
        if (bv[i].on)
            damp(&bv[i], t * 0.6f);
    for (i = 0; i < NH; i++)
        hn[i].gate = 0;
    for (i = 0; i < NO; i++)
        og[i].gate = 0;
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
                pluck(32, a, v, -1, TN_LEAD, 0, 0.0f, 0.0f, 1);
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
static struct { float b0, a1, a2, g, z1, z2; } bq[4];   /* the steel-string's body: band-passes on the guitars' sum */
static struct { float b0, a1, a2, zl1, zl2, zr1, zr2; } pz;   /* the amp's presence */
static float pr_l, pr_r, am_hl, am_hr, am_ll, am_lr, ba_lp, ba_lp2, ba_hp;

static float mix_g(int p) { return par[p] <= 0 ? 0.0f : fm_db2lin((float)(par[p] - EN_MIX_0DB)); }

static void filters_set(void)
{
    static const float F[4] = {108.0f, 205.0f, 430.0f, 2900.0f}, Q[4] = {4.0f, 5.5f, 4.0f, 1.2f};
    static const float G[4] = {0.42f, 0.42f, 0.36f, 0.50f};
    int i;
    for (i = 0; i < 5; i++) {
        float w = FM_TWO_PI * (i < 4 ? F[i] : 3100.0f) / EN_SR, al = fm_sinf(w) / (2.0f * (i < 4 ? Q[i] : 0.9f)), a0 = 1.0f + al;
        float b0 = al / a0, a1 = -2.0f * fm_cosf(w) / a0, a2 = (1.0f - al) / a0;
        if (i < 4)
            bq[i].b0 = b0, bq[i].a1 = a1, bq[i].a2 = a2, bq[i].g = G[i], bq[i].z1 = bq[i].z2 = 0.0f;
        else
            pz.b0 = b0, pz.a1 = a1, pz.a2 = a2, pz.zl1 = pz.zl2 = pz.zr1 = pz.zr2 = 0.0f;
    }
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
    for (i = 0; i < ECN; i++)
        ec_buf[i] = 0.0f;
    ec_p = 0;
    ec_lp = 0.0f;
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
    __builtin_memset(hn, 0, sizeof hn);
    __builtin_memset(og, 0, sizeof og);
    horn_set();
    organ_table();
    drums_init();
    filters_set();
    pr_l = pr_r = am_hl = am_hr = am_ll = am_lr = ba_lp = ba_lp2 = ba_hp = 0.0f;
    og_vib = og_lp = 0.0f;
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
    en_ch_w = 0;
    band_init();
    new_piece();
    bar_left = EN_SR * 0.3f;
}

/* the guitars' strings into the part's buffer */
static int render_strings(uint32_t n)
{
    int i, voices = 0;
    uint32_t j;
    for (i = 0; i < NV; i++) {
        gv_t *v = &gv[i];
        float *d = gdl[i], *d2 = gd2[i], L0, L1, dL, Lc, lp, lp2, c, g, c2, g2, r2, gl, gr, m = 0.0f, ph;
        uint16_t w;
        if (!v->on)
            continue;
        voices++;
        L0 = v->len * (1.0f + v->vdep * v->vamt * fm_sin_turns(v->vph));
        if (v->glide != 0.0f) {                  /* a slide */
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
                v->vamt = fm_minf(v->vamt + (float)n * (1.0f / (0.4f * EN_SR)), 1.0f);
        }
        L1 = v->len * (1.0f + v->vdep * v->vamt * fm_sin_turns(v->vph));
        dL = (L1 - L0) / (float)n;
        Lc = L0;
        w = v->w;
        lp = v->lp, lp2 = v->lp2, c = v->c, g = v->g, c2 = v->c2, g2 = v->g2, r2 = v->r2;
        gl = v->gl * v->amp, gr = v->gr * v->amp;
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
            if (v->steel) {                      /* the other plane: linear, it is dull anyway */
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
            pbl[j] += y * gl;
            pbr[j] += y * gr;
            m = fm_maxf(m, fm_fabsf(y));
            Lc += dL;
        }
        v->w = w;
        v->lp = fm_flush(lp), v->lp2 = fm_flush(lp2);
        v->lvl = m * v->amp;
        if (v->gate > 0) {                       /* the note's time: let go, stopped by the finger */
            v->gate -= (int32_t)n;
            if (v->gate <= 0)
                damp(v, 0.06f);
        }
        if (v->lvl < 2e-4f)
            v->on = 0;
    }
    return voices;
}
/* what the guitars go through: a steel-string's body, or a small clean amp pushed a little */
static void guitar_tone(uint32_t n)
{
    uint32_t j;
    if (!guitar_t) {
        for (j = 0; j < n; j++) {
            float x = (pbl[j] + pbr[j]) * 0.5f, y = 0.0f;
            int b;
            for (b = 0; b < 4; b++) {
                float o = bq[b].b0 * x + bq[b].z1;   /* (b1 = 0, b2 = -b0) */
                bq[b].z1 = -bq[b].a1 * o + bq[b].z2;
                bq[b].z2 = -bq[b].b0 * x - bq[b].a2 * o;
                y += o * bq[b].g;
            }
            pr_l += (pbl[j] - pr_l) * 0.15f;     /* (about 1.1 kHz) */
            pr_r += (pbr[j] - pr_r) * 0.15f;
            pbl[j] = pbl[j] * 0.85f + y + (pbl[j] - pr_l) * 0.45f;
            pbr[j] = pbr[j] * 0.85f + y + (pbr[j] - pr_r) * 0.45f;
        }
        pr_l = fm_flush(pr_l), pr_r = fm_flush(pr_r);
    } else {
        float ah = onepole(guitar_t == 2 ? 90.0f : 130.0f);
        float al = onepole((guitar_t == 2 ? 2400.0f : 5200.0f) * (0.6f + 0.9f * pf(P_TONE))), pg = guitar_t == 2 ? 0.25f : 0.6f;
        for (j = 0; j < n; j++) {
            float l = pbl[j], r = pbr[j], o;
            am_hl += (l - am_hl) * ah, am_hr += (r - am_hr) * ah;
            l = fm_clampf((l - am_hl) * 1.25f, -1.5f, 1.5f), r = fm_clampf((r - am_hr) * 1.25f, -1.5f, 1.5f);
            l -= 0.148148f * l * l * l, r -= 0.148148f * r * r * r;
            o = pz.b0 * l + pz.zl1;
            pz.zl1 = -pz.a1 * o + pz.zl2, pz.zl2 = -pz.b0 * l - pz.a2 * o;
            l += o * pg;
            o = pz.b0 * r + pz.zr1;
            pz.zr1 = -pz.a1 * o + pz.zr2, pz.zr2 = -pz.b0 * r - pz.a2 * o;
            r += o * pg;
            am_ll += (l - am_ll) * al, am_lr += (r - am_lr) * al;
            pbl[j] = am_ll, pbr[j] = am_lr;
        }
        am_hl = fm_flush(am_hl), am_hr = fm_flush(am_hr), am_ll = fm_flush(am_ll), am_lr = fm_flush(am_lr);
    }
}
static int render_bass(uint32_t n)
{
    int i, voices = 0;
    uint32_t j;
    float a = onepole(1700.0f + 1400.0f * pf(P_TONE)), h = onepole(38.0f);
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
                damp(v, 0.035f);
        }
        if (v->lvl < 2e-4f)
            v->on = 0;
    }
    for (j = 0; j < n; j++) {
        float x = pbl[j] * 0.8f;
        ba_hp += (x - ba_hp) * h;
        x = fm_clampf(x - ba_hp, -1.5f, 1.5f);
        x -= 0.148148f * x * x * x;
        ba_lp += (x - ba_lp) * a;
        ba_lp2 += (ba_lp - ba_lp2) * a;
        pbl[j] = pbr[j] = ba_lp2;
    }
    ba_lp = fm_flush(ba_lp), ba_lp2 = fm_flush(ba_lp2), ba_hp = fm_flush(ba_hp);
    return voices;
}

static inline float blep(float p, float dt, float idt)   /* the saw's step, its edge softened */
{
    if (p < dt) {
        p = p * idt;
        return p + p - p * p - 1.0f;
    }
    if (p > 1.0f - dt) {
        p = (p - 1.0f) * idt;
        return p * p + p + p + 1.0f;
    }
    return 0.0f;
}
static int render_horns(uint32_t n)
{
    static const float ATT[NH] = {0.018f, 0.026f, 0.032f}, BRT[NH] = {11.0f, 12.0f, 12.0f}, LV[NH] = {0.17f, 0.19f, 0.20f};
    static const float NZ[NH] = {0.03f, 0.10f, 0.04f};
    int i, voices = 0;
    uint32_t j;
    float dt = (float)n / EN_SR;
    for (i = 0; i < NH; i++) {
        hn_t *h = &hn[i];
        float e0 = h->env, e1, de, tg, f, inc, idt, gc, g1, dg, ph = h->ph, gl, gr, s1 = h->s1, s2 = h->s2, k = 1.25f, nz, nl = h->nlp;
        if (!h->on)
            continue;
        voices++;
        h->age += dt;
        if (h->gate > 0) {
            h->gate -= (int32_t)n;
            tg = h->peak * (h->age < 0.09f ? 1.0f : 0.80f + 0.12f * fm_clampf((h->age - 0.3f) * 1.5f, 0.0f, 1.0f));
            e1 = e0 + (tg - e0) * fm_minf(dt / (ATT[i] * (h->age < 0.09f ? 1.0f : 3.0f)), 1.0f);
        } else
            e1 = e0 * fm_expf(-dt / 0.035f);
        h->env = e1;
        h->br += (e1 - h->br) * fm_minf(dt / 0.045f, 1.0f);
        h->scoop *= fm_expf(-dt / 0.035f);
        h->vph += 5.3f * dt;
        h->vph -= h->vph >= 1.0f ? 1.0f : 0.0f;
        f = h->f0 * (1.0f + h->scoop + 0.0045f * fm_clampf((h->age - 0.28f) * 3.0f, 0.0f, 1.0f) * fm_sin_turns(h->vph + 0.2f * (float)i));
        inc = f / EN_SR;
        idt = 1.0f / inc;
        {                                        /* the low-pass: how hard it blows, not how high it plays */
            float fc = fm_clampf(f * (1.3f + BRT[i] * h->br * h->br) + 350.0f, 200.0f, 9000.0f);
            g1 = fm_tanf(FM_PI * fc / EN_SR);
        }
        gc = h->g > 0.0f ? h->g : g1;
        dg = (g1 - gc) / (float)n;
        de = (e1 - e0) / (float)n;
        gl = LV[i] * (1.0f - h->pan), gr = LV[i] * (1.0f + h->pan);
        nz = NZ[i];
        for (j = 0; j < n; j++) {
            float x, v0, v1, v2, v3, a1, o, y;
            ph += inc;
            ph -= ph >= 1.0f ? 1.0f : 0.0f;
            x = 2.0f * ph - 1.0f - blep(ph, inc, idt);
            if (i == 1) {                        /* the reed: half of it a square */
                float p2 = ph + 0.5f;
                p2 -= p2 >= 1.0f ? 1.0f : 0.0f;
                x = x - 0.25f * (2.0f * p2 - 1.0f - blep(p2, inc, idt));
            }
            nl += (noise() - nl) * 0.35f;
            x += nl * nz;
            a1 = 1.0f / (1.0f + gc * (gc + k));
            v0 = x;
            v3 = v0 - s2;
            v1 = a1 * s1 + gc * a1 * v3;
            v2 = s2 + gc * v1;
            s1 = 2.0f * v1 - s1;
            s2 = 2.0f * v2 - s2;
            gc += dg;
            y = v2 * 0.42f;
            o = hf[i][0].b0 * v2 + h->z[0][0];
            h->z[0][0] = -hf[i][0].a1 * o + h->z[0][1];
            h->z[0][1] = -hf[i][0].b0 * v2 - hf[i][0].a2 * o;
            y += o * hf[i][0].g;
            o = hf[i][1].b0 * v2 + h->z[1][0];
            h->z[1][0] = -hf[i][1].a1 * o + h->z[1][1];
            h->z[1][1] = -hf[i][1].b0 * v2 - hf[i][1].a2 * o;
            y += o * hf[i][1].g;
            y *= e0;
            e0 += de;
            pbl[j] += y * gl;
            pbr[j] += y * gr;
        }
        h->ph = ph, h->s1 = fm_flush(s1), h->s2 = fm_flush(s2), h->g = g1, h->nlp = fm_flush(nl);
        for (j = 0; j < 2; j++)
            h->z[j][0] = fm_flush(h->z[j][0]), h->z[j][1] = fm_flush(h->z[j][1]);
        if (h->gate <= 0 && e1 < 3e-4f)
            h->on = 0;
    }
    return voices;
}
static int render_organ(uint32_t n)
{
    int i, voices = 0;
    uint32_t j;
    float dt = (float)n / EN_SR, vb, al = onepole(3400.0f);
    og_vib += 6.1f * dt;
    og_vib -= og_vib >= 1.0f ? 1.0f : 0.0f;
    vb = fm_sin_turns(og_vib);
    for (i = 0; i < NO; i++) {
        og_t *o = &og[i];
        float e, et, a, ph, inc, am = 1.0f + 0.06f * vb;
        if (!o->on)
            continue;
        voices++;
        et = o->gate > 0 ? o->vel : 0.0f;
        a = et > 0.0f ? onepole(70.0f) : onepole(22.0f);
        e = o->env, ph = o->ph, inc = o->inc * (float)OT * (1.0f + 0.0022f * vb);
        ph *= (float)OT;
        for (j = 0; j < n; j++) {
            int k = (int)ph;
            float fr = ph - (float)k, y = otab[k] + (otab[k + 1] - otab[k]) * fr;
            e += (et - e) * a;
            og_b[j] += y * e * am;
            ph += inc;
            ph -= ph >= (float)OT ? (float)OT : 0.0f;
        }
        o->ph = ph * (1.0f / (float)OT);
        o->env = e;
        if (o->gate > 0)
            o->gate -= (int32_t)n;
        if (o->gate <= 0 && e < 3e-4f)
            o->on = 0;
    }
    if (voices)
        for (j = 0; j < n; j++) {
            og_lp += (og_b[j] - og_lp) * al;
            pbl[j] += og_lp * 0.085f;
            pbr[j] += og_lp * 0.060f;
            og_b[j] = 0.0f;
        }
    og_lp = voices ? fm_flush(og_lp) : 0.0f;
    return voices;
}
static void render_drums(uint32_t n)
{
    int i, k;
    uint32_t j;
    for (i = 0; i < D_NMODAL; i++) {
        float gl = 1.0f - DRM[i].pan, gr = 1.0f + DRM[i].pan;
        if (dm_left[i] <= 0)
            continue;
        for (k = 0; k < DRM[i].n; k++) {
            float y1 = dm[i][k].y1, y2 = dm[i][k].y2, b1 = dm[i][k].b1, b2 = dm[i][k].b2;
            for (j = 0; j < n; j++) {
                float y = b1 * y1 - b2 * y2;
                y2 = y1, y1 = y;
                pbl[j] += y * gl;
                pbr[j] += y * gr;
            }
            dm[i][k].y1 = y1, dm[i][k].y2 = y2;
        }
        dm_left[i] -= (int)n;
        if (dm_left[i] <= 0)
            for (k = 0; k < DRM[i].n; k++)
                dm[i][k].y1 = dm[i][k].y2 = 0.0f;
    }
    if (dr.ka > 1e-3f) {                         /* the kick: a soft beater on a small drum */
        float d = tau(0.085f), fd = tau(0.018f);
        for (j = 0; j < n; j++) {
            float y;
            dr.kph += (54.0f + 62.0f * dr.kf) / EN_SR;
            dr.kph -= dr.kph >= 1.0f ? 1.0f : 0.0f;
            dr.kf *= fd;
            y = fm_sin_turns(dr.kph) * dr.ka * 0.50f;
            dr.ka *= d;
            pbl[j] += y, pbr[j] += y;
        }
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
            pbl[j] += dr.sh_bp * 0.20f;
            pbr[j] += dr.sh_bp * 0.44f;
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
            pbl[j] += x * 0.30f;
            pbr[j] += x * 0.20f;
        }
    }
    if (dr.sl > 1e-3f) {                         /* hands and the snare: a band of noise */
        float a1 = onepole(4200.0f), a2 = onepole(900.0f);
        for (j = 0; j < n; j++) {
            float x = noise() * dr.sl;
            dr.sl_lp += (x - dr.sl_lp) * a1;
            dr.sl_hp += (dr.sl_lp - dr.sl_hp) * a2;
            dr.sl *= dr.sl_d;
            x = (dr.sl_lp - dr.sl_hp) * 0.5f;
            pbl[j] += x * 1.1f, pbr[j] += x * 0.9f;
        }
    }
}

/* a part's buffer into the mix at its level, and on to the room and the echo; then cleared for the next */
static void part_in(int p, int knob, uint32_t n, float lv, float send, float esend)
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
        ech[j] += m * esend;
        pk = fm_maxf(pk, fm_fabsf(m));
        g += dg;
        pbl[j] = pbr[j] = 0.0f;
    }
    part_gs[p] = g1;
    en_part_peak[p] = fm_maxf(en_part_peak[p] * 0.98f, pk);
}

static void render_room(uint32_t n)
{
    uint32_t j;
    float rs = pf(P_ROOM), g = 0.60f + 0.27f * rs, damp_ = 0.42f, wet = rs <= 0.0f ? 0.0f : 0.10f + 0.62f * rs, eg = pf(P_ECHO) * 0.9f;
    for (j = 0; j < n; j++) {
        float e = ec_buf[ec_p], in, x[4], sum;
        int i;
        ec_lp += (ech[j] + e * 0.32f - ec_lp) * 0.32f;   /* the echo, darker each time */
        ec_buf[ec_p] = ec_lp;
        if (++ec_p >= ECN)
            ec_p = 0;
        e *= eg;
        bufl[j] += e * 0.9f;
        bufr[j] += e * 0.5f;
        in = snd[j] + e * 0.25f;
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
    ec_lp = fm_flush(ec_lp);
}

static void render_bus(int32_t *out, uint32_t n, float gain)
{
    uint32_t j;
    float hp_a = onepole(32.0f), lv_rel = tau(0.35f);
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
    int i;
    switch (e->type) {
    case E_STR:
        pluck(e->chan, e->note, e->vel, e->gate, e->tone, e->from, 62.0f, e->pan, 0);
        break;
    case E_BASS: bass_on(e->note, e->vel, e->gate); break;
    case E_HORN: horn_on(e->chan, e->note, e->vel, e->gate); break;
    case E_ORGAN: organ_on(e->note, e->vel, e->gate); break;
    case E_DRUM: drum_hit(e->note, e->vel); break;
    case E_BAR:
        en_bar_on = en_now_ms, en_bar_ms = e->lms;
        en_bar_no++;
        return;
    default: {                                   /* the harmony changes: strings left ringing that are not in it stop */
        volatile en_chl_t *c = &EN_CHL[en_ch_w % EN_NCH];
        for (i = 0; i < NV; i++)
            if (gv[i].on && !gv[i].player && !gv[i].damped && (gv[i].gate < 0 || gv[i].chan < 6) && !(e->pcs >> (gv[i].note % 12) & 1u))
                damp(&gv[i], 0.05f);
        en_chord_pcs = e->pcs;
        c->on = en_now_ms ? en_now_ms : 1u;
        c->root = e->root;
        c->type = e->ctype;
        c->bar = e->x;
        BARRIER();
        en_ch_w = en_ch_w + 1u;
        return;
    }
    }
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
        int i, seq = 0, voices;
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
                if (ring_left <= (int)k) {       /* the last chord has rung */
                    hush(0.4f);
                    ring_left = 0;
                    en_phase = PH_GAP;
                    gap_left = (int)(EN_SR * 1.6f);
                } else {
                    ring_left -= (int)k;
                }
            } else {
                if (bar_left <= 0.0f) {
                    if (pc.ended) {              /* the last bar played: let it ring */
                        en_phase = PH_END;
                        ring_left = (int)(EN_SR * 1.5f);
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
            bufl[j] = bufr[j] = snd[j] = ech[j] = pbl[j] = pbr[j] = 0.0f;
        voices = render_strings(k);
        guitar_tone(k);
        {
            float t = sty(pc.style)->trim;
            static const float GT[3] = {0.215f, 0.155f, 0.175f};
            part_in(0, P_GTR, k, GT[guitar_t] * t * (pc.kind == KD_BAND ? 1.2f : 1.0f), 0.34f, 0.7f);
            voices += render_bass(k);
            part_in(1, P_BASS, k, 0.185f * t, 0.05f, 0.0f);
            render_drums(k);
            part_in(2, P_PERC, k, 0.50f * t, 0.30f, 0.0f);
            voices += render_organ(k);
            voices += render_horns(k);
            part_in(3, P_BAND, k, 0.55f * t, 0.5f, 0.25f);
        }
        en_voices = (uint8_t)voices;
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

#ifdef EN_HOST
/* one sound alone, for the tests' ear: what 0..5 a string (TN_*), 10..12 a horn, 20 the organ, 30.. a drum */
void en_dbg_play(int what, int guitar, int note, float vel, float sec)
{
    guitar_t = guitar;
    if (what == TN_BASS)
        bass_on(note, vel, (int32_t)(sec * EN_SR));
    else if (what < TN_BASS)
        pluck(0, note, vel, (int32_t)(sec * EN_SR), what, 0, 0.0f, 0.0f, 0);
    else if (what < 20)
        horn_on(what - 10, note, vel, (int32_t)(sec * EN_SR));
    else if (what < 30)
        organ_on(note, vel, (int32_t)(sec * EN_SR));
    else
        drum_hit(what - 30, vel);
}
float en_dbg_level(void) { return lev; }
#endif
