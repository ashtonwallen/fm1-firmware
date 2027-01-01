/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * ROCKSTEADY RADIO: ashtonwallen, 2026 */
/* The instrument (steady.h). One compilation unit, -O2, with st_songs.c (the written music) and st_band.c (the
 * players and the arrangement). The command queue, the render's shape and the room are AMB-1's by way of SLACK KEY
 * PORCH and HIGHLIFE VERANDA, where the plucked string comes from too; the trombone and the spring tank began in DOUBLE
 * AGENT RADIO, the voices in HIGH NOON RADIO, the piano in FELT PIANO. The songs, the patterns, the saxophone, the organ
 * and the kit are ROCKSTEADY RADIO's. */
#include "steady.h"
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
    {"Tempo", 66, 104, 82}, {"Swing", 0, 100, 35}, {"Tone", 0, 100, 50},
    {"Lead", 0, 3, 0},      {"Answers", 0, 100, 70}, {"Bubble", 0, 100, 60}, {"Voices", 0, 100, 0},
    {"Spring", 0, 100, 30}, {"Room", 0, 100, 25}, {"Doubling", 0, 100, 55}, {"Dynamics", 0, 100, 50},
    {"Length", 0, 3, 1},
    {"Lead", 0, 36, EN_MIX_0DB}, {"Chops", 0, 36, EN_MIX_0DB}, {"Bass", 0, 36, EN_MIX_0DB}, {"Drums", 0, 36, EN_MIX_0DB},
};
const en_param_t *en_param_info(int i) { return (i >= 0 && i < P_NPARAMS) ? &PARAMS[i] : &PARAMS[0]; }
static const uint8_t LEN_MIN[4] = {2, 3, 4, 5};
static const char *const WHO_KNOB[4] = {"Mixed", "Organ", "Sax", "Trombone"};
const char *en_lead_name(int w)
{
    static const char *const N[LD_N] = {"Organ", "Tenor sax", "Trombone", "Both horns"};
    return N[(unsigned)w < LD_N ? w : 0];
}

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
        put_s(put_u(buf, LEN_MIN[v < 0 ? 0 : v > 3 ? 3 : v]), " min");
    else if (i == P_LEAD)
        put_s(buf, WHO_KNOB[v < 0 ? 0 : v > 3 ? 3 : v]);
    else if (i >= P_MLEAD && i <= P_MDRUM) {     /* a mix level: Off, or dB */
        if (v <= 0)
            put_s(buf, "Off");
        else if (v == EN_MIX_0DB)
            put_s(buf, "0 dB");
        else {
            char *e = buf;
            *e++ = v > EN_MIX_0DB ? '+' : '-';
            put_s(put_u(e, (uint32_t)(v > EN_MIX_0DB ? v - EN_MIX_0DB : EN_MIX_0DB - v)), " dB");
        }
    } else if (i == P_SWING && v <= 0)
        put_s(buf, "Even");
    else if ((i == P_ANS || i == P_BUB || i == P_VOX || i == P_SPRING || i == P_ROOM || i == P_DBL) && v <= 0)
        put_s(buf, "Off");
    else
        put_u(buf, (uint32_t)(v < 0 ? 0 : v));
}

#include "st_songs.c"

void en_chord_name(int root, int type, char *b)
{
    int r = (root % 12 + 12) % 12, k = en_minor ? en_key + 3 : en_key, flat = k % 12 == 5 || k % 12 == 10 || k % 12 == 3 || k % 12 == 8;
    put_s(put_s(b, r == 1 && flat ? "Db" : r == 6 && flat ? "Gb" : EN_NOTE_NAME[r]), CH[(unsigned)type < C_N ? type : 0].sym);
}
int en_nsongs(void) { return T_NSONGS; }
const char *en_song_title(int s) { return SONGS[(unsigned)s < T_NSONGS ? s : 0].title; }

/* ------------------------------------------------------------- presets --- */
/* the user's eleven (Tempo Swing Tone, Lead Answers Bubble Voices, Spring Room Doubling Dynamics) and the preset's own:
 * its songs; two of each for the piece to choose from: the drums, the chops' rhythm, the bubble, and who leads the
 * verse, the chorus and the solo; the organ's drawbars, who plays the chops (1 guitar, 2 piano, 3 both), the colours on the
 * screen, its level */
typedef struct {
    const char *name, *line;
    uint8_t v[P_NSTYLE];
    uint8_t song[6], dr[2], cp[2], bb[2], vs[2], ch[2], so[2];
    uint8_t reg, comp, paint;
    float trim;
} style_t;
#define XX T_NONE
#define O LD_ORGAN
#define S LD_SAX
#define T LD_BONE
#define P LD_PAIR
static const style_t STYLES[EN_NSTYLES] = {
    /*                                                 Tem Swi Ton  Le An Bu Vo  Sp Ro Do Dy */
    {"Plywood Castle", "Organ and two horns",         {82, 35, 50,  0, 75, 60, 0, 30, 25, 55, 50},
     {T_COAT, T_TEN, T_COUNT, T_BAKERY, T_TUES, T_SALT}, {DR_DROP, DR_SHUFFLE}, {CP_PLAIN, CP_SKANK}, {BB_FULL, BB_LIGHT},
     {O, S}, {P, P}, {S, T}, 1, 3, 0, 1.0f},
    {"Talcum", "Tenor sax, voices behind",            {76, 40, 42,  0, 65, 45, 60, 34, 35, 45, 45},
     {T_BENCH, T_COAT, T_LONG, T_POST, T_CHAIRS, XX}, {DR_EASY, DR_DROP}, {CP_PLAIN, CP_PLAIN}, {BB_LIGHT, BB_SWAY},
     {S, S}, {O, S}, {O, S}, 0, 3, 1, 1.0f},
    {"Bicycle Clips", "Quick, organ in front",        {91, 25, 60,  0, 75, 65, 0, 24, 20, 60, 55},
     {T_SEAT, T_COUNT, T_SWEET, T_BAKERY, T_DOUBLE, XX}, {DR_SKIP, DR_SHUFFLE}, {CP_DOUBLE, CP_SKANK}, {BB_FULL, BB_FULL},
     {O, O}, {P, O}, {O, S}, 3, 1, 2, 1.0f},
    {"Uncle's Trilby", "Trombone has the tune",       {85, 45, 48,  0, 70, 55, 0, 28, 30, 55, 55},
     {T_SALT, T_TEN, T_BAKERY, T_REASONS, T_SWEET, XX}, {DR_SHUFFLE, DR_ROLL}, {CP_SKANK, CP_PLAIN}, {BB_LIGHT, BB_FULL},
     {T, T}, {P, T}, {T, O}, 1, 3, 3, 1.0f},
    {"Wedding Cake Tin", "Soft organ, three voices",  {79, 40, 45,  0, 60, 45, 75, 36, 38, 45, 45},
     {T_BENCH, T_TUES, T_REASONS, T_COAT, T_LONG, XX}, {DR_DROP, DR_EASY}, {CP_PLAIN, CP_PLAIN}, {BB_SWAY, BB_LIGHT},
     {O, O}, {S, O}, {S, O}, 0, 3, 4, 1.0f},
    {"Box of Fuses", "Minor key, heavy bass",         {77, 30, 40,  0, 70, 65, 0, 40, 28, 65, 55},
     {T_SUNDAY, T_DEAL, T_MOTHER, T_GATE, XX, XX}, {DR_DROP, DR_ROLL}, {CP_PLAIN, CP_SKANK}, {BB_FULL, BB_FULL},
     {O, T}, {P, O}, {T, O}, 2, 1, 5, 1.0f},
    {"Soursop", "Double chops, bright organ",         {87, 50, 62,  0, 75, 60, 0, 26, 22, 55, 55},
     {T_SALT, T_DOUBLE, T_SEAT, T_TEN, XX, XX}, {DR_ROLL, DR_SHUFFLE}, {CP_DOUBLE, CP_DOUBLE}, {BB_LIGHT, BB_FULL},
     {O, S}, {O, P}, {O, T}, 3, 3, 6, 1.0f},
    {"Matrix Number", "Sparse: bass and bubble",      {74, 35, 32,  0, 35, 75, 0, 45, 30, 70, 40},
     {T_CHAIRS, T_POST, T_LONG, T_BENCH, T_TUES, XX}, {DR_EASY, DR_DROP}, {CP_HALF, CP_PLAIN}, {BB_FULL, BB_FULL},
     {O, O}, {O, T}, {T, O}, 0, 1, 7, 1.0f},
    {"Borrowed Tie", "Slow sax, piano chops",         {73, 45, 42,  0, 60, 35, 30, 32, 42, 40, 50},
     {T_POST, T_LONG, T_BENCH, T_COAT, XX, XX}, {DR_EASY, DR_EASY}, {CP_PLAIN, CP_PLAIN}, {BB_HOLD, BB_SWAY},
     {S, S}, {S, P}, {S, S}, 0, 2, 1, 1.0f},
    {"Crown Cork", "Minor key, quick, both horns",      {90, 25, 55,  0, 75, 60, 0, 30, 24, 65, 60},
     {T_GATE, T_DEAL, T_SUNDAY, XX, XX, XX}, {DR_SKIP, DR_ROLL}, {CP_SKANK, CP_DOUBLE}, {BB_FULL, BB_LIGHT},
     {P, S}, {P, P}, {S, O}, 2, 3, 5, 1.0f},
    {"Guinep", "The quickest, horns riffing",         {95, 15, 65,  0, 80, 55, 0, 22, 20, 55, 60},
     {T_DOUBLE, T_SEAT, T_SWEET, T_COUNT, T_SALT, XX}, {DR_SKIP, DR_DROP}, {CP_DOUBLE, CP_PLAIN}, {BB_LIGHT, BB_LIGHT},
     {P, P}, {O, P}, {T, S}, 3, 3, 2, 1.0f},
    {"Lignum", "Low trombone, woody drums",           {78, 55, 36,  0, 60, 50, 0, 26, 45, 50, 45},
     {T_CHAIRS, T_REASONS, T_TEN, T_BAKERY, T_TUES, XX}, {DR_ROLL, DR_EASY}, {CP_PLAIN, CP_HALF}, {BB_SWAY, BB_HOLD},
     {T, T}, {T, P}, {T, S}, 1, 2, 3, 1.0f},
    {"Last Two Crates", "End of the dance, slow",     {72, 50, 38,  0, 55, 50, 55, 42, 48, 50, 40},
     {T_LONG, T_COAT, T_TUES, T_CHAIRS, T_SWEET, XX}, {DR_EASY, DR_DROP}, {CP_PLAIN, CP_HALF}, {BB_HOLD, BB_LIGHT},
     {O, T}, {O, S}, {T, O}, 1, 3, 7, 1.0f},
    {"Enamel Basin", "Sax and organ take turns",      {83, 40, 54,  0, 80, 55, 0, 26, 26, 55, 50},
     {T_REASONS, T_TUES, T_BAKERY, T_COUNT, T_TEN, XX}, {DR_SHUFFLE, DR_DROP}, {CP_SKANK, CP_PLAIN}, {BB_FULL, BB_SWAY},
     {S, O}, {O, S}, {O, S}, 2, 2, 6, 1.0f},
};
#undef XX
#undef O
#undef S
#undef T
#undef P
static const style_t *sty(int i) { return &STYLES[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return sty(i)->name; }
const char *en_style_line(int i) { return sty(i)->line; }
int en_style_paint(int i) { return sty(i)->paint; }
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
volatile uint8_t en_playing, en_phase, en_repeat_on, en_key, en_minor, en_song, en_who, en_bpm = 82, en_paint;
volatile uint8_t en_section = 'I';
volatile uint32_t en_track_no, en_track_seed, en_seed_base = 0x524B5331u, en_track_ms, en_track_len_ms;
volatile uint16_t en_chord_pcs;
volatile uint8_t en_voices;
volatile float en_vu_l, en_vu_r, en_bass_env;
volatile float en_part_peak[4];
volatile uint32_t en_now_ms, en_notes_played, en_tracks_played, en_bar_on, en_bar_ms = 2900u;
volatile en_logn_t EN_LOG[EN_NLOG];
volatile uint32_t en_log_w;
volatile en_chl_t EN_CHL[EN_NCH];
volatile uint32_t en_ch_w;
#ifdef EN_HOST
void (*en_dbg_note)(int bar, int tick, int lane, int note, float vel, int dur, int x);
void (*en_dbg_chord)(int bar, int tick, int root_pc, int type, uint16_t pcs, uint16_t scale, int section, int ib);
int en_force_song = -1;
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
static inline float wrap1(float p) { return p >= 1.0f ? p - 1.0f : p; }

#define BLK 256
#define SUB 32
static float bufl[BLK], bufr[BLK], snd[BLK], spr[BLK];   /* the mix, what goes to the room, to the spring */
static float pbl[BLK], pbr[BLK], tmp[BLK];       /* one part on its way in */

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

/* ---------------------------------------------------------- wavetables --- */
/* a cycle of each wave, with fewer harmonics for each higher octave: the saxophone's reed and the trombone's lips from
 * soft to loud, and a throat */
enum { WV_SX0, WV_SX1, WV_SX2, WV_SX3, WV_TB0, WV_TB1, WV_TB2, WV_TB3, WV_GLOT, WV_N };
#define SN 2048
#define WN 512
#define WB 4
#define PHK (4294967296.0f / EN_SR)
static float SINT[SN + 1] EN_POOL;
static float WT[WV_N][WB][WN + 1] EN_POOL;
static const uint8_t WB_H[WB] = {48, 30, 17, 9};
static inline uint32_t step32(float hz) { return (uint32_t)(int32_t)(hz * PHK); }
static inline float sn(float t) { return SINT[(int)(t * (float)SN) & (SN - 1)]; }
static float wave_amp(int w, int n, float f0)    /* harmonic n's level; f0: about where the table is played (Hz) */
{
    float x = (float)n, hz = x * f0, a, r;
    if (w == WV_GLOT)
        return fm_powf(x, -1.35f);               /* the throat, before the mouth shapes it */
    if (w >= WV_TB0) {                           /* brass: the bell lets the highs out, the lips' push decides how far up they go */
        static const float FC[4] = {330.0f, 720.0f, 1450.0f, 2700.0f};
        float lo = hz * (1.0f / 520.0f);
        a = lo < 1.0f ? fm_powf(lo, 0.55f) : 1.0f;
        r = hz / FC[w - WV_TB0];
        r *= r;
        return a / fm_sqrtf(1.0f + r * r * r);
    } else {                                     /* a tenor: below its tone holes' cutoff the low notes keep their warmth in; over it
                                                  * the sound falls away, later the harder it is blown */
        static const float FC[4] = {620.0f, 980.0f, 1550.0f, 2400.0f}, TL[4] = {0.06f, 0.10f, 0.15f, 0.22f};
        float lo = hz * (1.0f / 430.0f);
        a = lo < 1.0f ? fm_powf(lo, 0.80f) : 1.0f;
        r = hz / FC[w];
        r *= r;
        return a * (1.0f / (1.0f + r * r) + TL[w] / (1.0f + hz * hz * (1.0f / (4200.0f * 4200.0f))));
    }
}
static void waves_init(void)
{
    static float acc[WN];
    int w, b, n, i;
    for (i = 0; i <= SN; i++)
        SINT[i] = fm_sin_turns((float)(i & (SN - 1)) * (1.0f / (float)SN));
    for (w = 0; w < WV_N; w++)
        for (b = 0; b < WB; b++) {
            float e = 0.0f, k, f0 = (w == WV_GLOT ? 185.0f : w >= WV_TB0 ? 92.0f : 130.0f) * (float)(1 << b);
            for (i = 0; i < WN; i++)
                acc[i] = 0.0f;
            for (n = 1; n <= WB_H[b]; n++) {
                float a = wave_amp(w, n, f0) * (1.0f - 0.30f * (float)n / (float)WB_H[b]);   /* (a softer edge) */
                int ofs = w == WV_GLOT ? 0 : w >= WV_TB0 ? (n * n * 28) & (SN - 1) : (n * n * 17) & (SN - 1);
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
INL float wti(const float *t, uint32_t ph)
{
    uint32_t i = ph >> 23;
    float a = t[i];
    return a + (t[i + 1] - a) * ((float)(int32_t)(ph & 0x7FFFFFu) * (1.0f / 8388608.0f));
}

/* ------------------------------------------------------------ the strings --- */
/* A plucked string is a delay line a period long, read between samples, through a one-pole loss filter and a gain that
 * sets its ring. The pluck fills the line with the string's shape as the pick leaves it: where it was picked, how hard,
 * and where the pickup sits. The guitar's chops are stopped almost at once; the muted guitar's strings lie under the
 * palm; the bass has its own two longer lines, and its tone control is most of the way down */
#define NV 8
#define NBV 2
#define DL 512
#define BDL 2048
enum { TN_CHOP, TN_MUTE, TN_BASS };
typedef struct {
    float len, c, g, lp;                         /* the line's length; the loss filter (1 - pole), the loop's gain */
    float gl, gr, amp, lvl;
    int32_t gate;                                /* samples held; 0 let go */
    uint16_t w;
    uint8_t on, chan, note, damped;
} gv_t;
static gv_t gv[NV], bv[NBV];
static float gdl[NV][DL] EN_POOL;
static float bdl[NBV][BDL] EN_POOL;
static float shp[BDL] EN_POOL;

static void damp(gv_t *v, float t)               /* stopped: the loop's gain down (t s to 1/e), the tone darker */
{
    v->g = fm_minf(v->g, fm_expf(-v->len / (t * EN_SR)));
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
static float string_set(gv_t *v, float note, int tone)
{
    static const float KL[3] = {4.5f, 16.0f, 7.0f}, T60[3] = {0.9f, 0.24f, 3.0f};
    float f0 = mtof(note), kl = KL[tone] * (1.35f - 0.7f * pf(P_TONE)), pd, hg, len;
    loss(f0, kl, &v->c, &hg, &pd);
    len = fm_clampf(EN_SR / f0 - pd, 4.0f, (float)((tone == TN_BASS ? BDL : DL) - 4));
    v->g = fm_expf(-6.9078f / (T60[tone] * f0)) / hg;
    return len;
}
/* the shape let go by the pick: two slopes (which the bridge and a pickup hear as a pulse), rounded by the pick's width,
 * with what the pickup's place takes out; made into the line behind w, at a set loudness */
static float excite(float *d, uint16_t w, int dl, float len, float vel, int tone)
{
    static const float BETA[3] = {0.11f, 0.13f, 0.24f}, PK[3] = {0.10f, 0.20f, 0.33f};
    float beta = BETA[tone], tn = pf(P_TONE), e = 0.0f, mean = 0.0f, s1, s2, f0 = EN_SR / len;
    float fc = tone == TN_BASS ? f0 * (1.9f + 2.2f * vel) * (0.6f + 0.8f * tn) + 60.0f
                               : (tone == TN_CHOP ? 4200.0f : 1500.0f) * (0.55f + 0.9f * tn) * (0.55f + 0.9f * vel);
    float cs = onepole(fc), nz = tone == TN_BASS ? 0.0f : tone == TN_CHOP ? 0.10f * vel : 0.04f * vel;
    int n = (int)len + 2, k, pk, r;
    if (n > dl - 2)
        n = dl - 2;
    s1 = s2 = 0.0f;
    for (r = tone == TN_BASS ? 0 : 1; r < 2; r++)   /* (twice round for the bass: its filter settles) */
        for (k = 0; k < n; k++) {
            float x = ((float)k + 0.5f) / (float)n, y = x < beta ? 1.0f - beta : -beta;
            s1 += (y + nz * noise() - s1) * cs;
            s2 += (s1 - s2) * cs;
            shp[k] = s2;
        }
    pk = (int)(PK[tone] * (float)n);
    for (k = 0; k < n; k++) {
        uint16_t i = (uint16_t)(w - n + k) & (dl - 1);
        float y = shp[k] - 0.62f * shp[k >= pk ? k - pk : k - pk + n];
        d[i] = y;
        mean += y;
        e += y * y;
    }
    mean /= (float)n;
    e = 1.0f / (fm_sqrtf(e / (float)n) + 1e-6f);
    for (k = 0; k < n; k++) {
        uint16_t i = (uint16_t)(w - n + k) & (dl - 1);
        d[i] = (d[i] - mean) * e;
    }
    return 0.1f + 0.9f * fm_powf(vel, 1.4f);
}
static void pluck(int chan, int note, float vel, int32_t gate, int tone, float pan)
{
    gv_t *v = 0;
    int i;
    float lo = 1e9f;
    for (i = 0; i < NV; i++)                     /* the string picked again: what it rang, stopped */
        if (gv[i].on && gv[i].chan == chan && !gv[i].damped)
            damp(&gv[i], 0.006f);
    for (i = 0; i < NV; i++)
        if (!gv[i].on) {
            v = &gv[i];
            break;
        }
    if (!v)                                      /* else the quietest (stopped ones first) */
        for (i = 0; i < NV; i++) {
            float l = gv[i].lvl * (gv[i].damped ? 0.3f : 1.0f);
            if (l < lo) {
                lo = l;
                v = &gv[i];
            }
        }
    vel = fm_clampf(vel, 0.02f, 1.0f);
    v->note = (uint8_t)note;
    v->len = string_set(v, (float)note, tone);
    v->lp = 0.0f;
    v->amp = excite(gdl[v - gv], v->w, DL, v->len, vel, tone);
    v->gl = 0.6f * (1.0f - pan);
    v->gr = 0.6f * (1.0f + pan);
    v->lvl = 1.0f;
    v->gate = gate;
    v->on = 1;
    v->chan = (uint8_t)chan;
    v->damped = 0;
}
static void bass_on(int note, float vel, int32_t gate)
{
    gv_t *v = &bv[0];
    int i;
    for (i = 0; i < NBV; i++)
        if (bv[i].on && !bv[i].damped)
            damp(&bv[i], 0.016f);
    for (i = 1; i < NBV; i++)
        if (v->on && (!bv[i].on || bv[i].lvl < v->lvl))
            v = &bv[i];
    v->note = (uint8_t)note;
    v->len = string_set(v, (float)note, TN_BASS);
    v->lp = 0.0f;
    v->amp = excite(bdl[v - bv], v->w, BDL, v->len, vel, TN_BASS);
    v->lvl = 1.0f;
    v->gl = 0.0f;                                /* (gl: how far the note has risen) */
    v->gate = gate;
    v->on = 1;
    v->damped = 0;
}

/* -------------------------------------------------------------- piano --- */
/* FELT PIANO's by way of JUKE JOINT: a note is up to NM partials, each a two-pole resonator ringing down. The lowest two
 * are doubled, a hair apart: an old upright. Here it only chops, so it has few notes and quick dampers */
#define NPV 8
#define NM 8
typedef struct {
    float y1[NM], y2[NM], c[NM], r2[NM];
    float env, env_t, env_k, gl, gr;
    int32_t gate;
    uint8_t nm, on, note;
} pv_t;
static pv_t pv[NPV];
static void piano_on(int note, float vel, int32_t gate)
{
    static const uint8_t PN[NM] = {1, 1, 2, 2, 3, 4, 5, 7};
    pv_t *v = &pv[0];
    int i, m, nm = NM;
    float f0, b, t1, fc, a, lo = 1e9f, uni, p;
    for (i = 0; i < NPV; i++) {
        float l = pv[i].on ? pv[i].env * (pv[i].gate > 0 ? 2.0f : 1.0f) : -1.0f;
        if (l < lo)
            lo = l, v = &pv[i];
    }
    vel = fm_clampf(vel, 0.02f, 1.0f);
    uni = 0.035f + 0.02f * (float)(note * 7 % 5) * 0.25f;   /* (each note's own, always the same) */
    f0 = mtof((float)note + 0.015f * (float)(note * 5 % 7 - 3) * 0.5f);
    b = fm_clampf(2.5e-4f * fm_exp2f(((float)note - 60.0f) * (1.0f / 14.0f)), 6e-5f, 5e-3f);
    t1 = fm_clampf(13.0f * fm_exp2f(-((float)note - 33.0f) * (1.0f / 17.0f)), 0.8f, 14.0f) * 0.8f;
    fc = (2600.0f + 3200.0f * pf(P_TONE)) * (0.4f + 0.6f * vel);
    fc = fm_maxf(fc, f0 * 2.3f);
    a = 0.03f + 0.97f * fm_powf(vel, 1.6f);
    for (m = 0; m < nm; m++) {
        int n = PN[m], second = m == 1 || m == 3;
        float fn = (float)n * f0 * fm_sqrtf(1.0f + b * (float)(n * n)), amp, t60, r, w, s;
        if (second)
            fn *= fm_exp2f(uni * (1.0f / 12.0f));
        if (fn > 9000.0f) {
            nm = m;
            break;
        }
        amp = fm_powf((float)n, -0.55f) / (1.0f + (fn / fc) * (fn / fc));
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
    }
    v->nm = (uint8_t)nm;
    v->env = 0.0f;
    v->env_t = 1.0f;
    v->env_k = 1.0f - tau(0.0016f + 0.002f * (1.0f - vel));
    p = 0.30f + fm_clampf(((float)note - 66.0f) * (1.0f / 60.0f), -0.2f, 0.2f);
    v->gl = 0.72f * (1.0f - p);
    v->gr = 0.72f * (1.0f + p);
    v->gate = gate;
    v->note = (uint8_t)note;
    v->on = 1;
}

/* -------------------------------------------------------------- horns --- */
/* two players, a tenor saxophone and a trombone: a wave crossfaded from soft to loud as the breath pushes, a scoop into
 * the first note of a phrase, a slide between joined ones, and a vibrato that comes late. The saxophone goes on through
 * its body (three broad resonances) with breath in the sound; the trombone's bell is in its waves */
enum { H_SAX, H_BONE, NH };
typedef struct {
    uint32_t ph;
    float cur, tgt, gk, env, br, vel, held, len, dr, dr2, vph, a, chf;
    int32_t gate;
    uint8_t on;
} hn_t;
static hn_t hn[NH];
static float sx_z[9], sx_n[2], tb_z[2];
static void horn_on(int i, int note, float vel, int32_t gate)
{
    hn_t *h = &hn[i & 1];
    int leg = h->on && h->gate > -(int32_t)(0.045f * EN_SR) && h->env > 0.05f;
    float d = (float)note - h->cur;
    h->tgt = (float)note;
    if (!leg) {
        h->cur = (float)note - (i == H_SAX ? 0.75f : 0.45f);   /* (from a little under) */
        h->held = 0.0f;
        h->gk = 1.0f - fm_expf(-(float)SUB / ((i == H_SAX ? 0.030f : 0.022f) * EN_SR));
        h->chf = 1.0f;
    } else {                                     /* keys change at once; a slide has to travel */
        h->gk = 1.0f - fm_expf(-(float)SUB / ((i == H_SAX ? 0.007f : fm_fabsf(d) > 4.0f ? 0.016f : 0.026f) * EN_SR));
        h->held = 0.10f;
        h->chf = 0.35f;
    }
    h->len = (float)gate * (1.0f / EN_SR);
    h->vel = 0.30f + 0.70f * vel;
    h->gate = gate;
    h->on = 1;
}

/* -------------------------------------------------------------- voices --- */
/* three singers behind the chorus, each sung twice: a throat, and a mouth between "oo" and "ah" they share */
#define NVX 3
typedef struct {
    struct { uint32_t ph; float cur, vph, vr, dr, a; } o[2];
    float tgt, gk, env, vel, held, lv;
    int32_t gate;
    uint8_t on, band;
} vx_t;
static vx_t vx[NVX];
static float vx_z[2][6], vx_open, vx_open_t;
static const float VX_Q[3] = {0.24f, 0.18f, 0.13f}, VX_G[3] = {1.0f, 0.62f, 0.26f};
static float vox_f(int k, float open) { return k == 0 ? 370.0f + 330.0f * open : k == 1 ? 840.0f + 290.0f * open : 2650.0f; }
/* how loud a note comes out of that mouth: a harmonic on a resonance would jump out, so every note is brought level */
static float vox_level(int note, float open)
{
    float f0 = mtof((float)note), e = 0.0f;
    int h, k;
    for (h = 1; h <= 6; h++) {
        float a = fm_powf((float)h, -1.35f), r = 0.0f, f = f0 * (float)h;
        for (k = 0; k < 3; k++) {
            float fk = vox_f(k, open), d = (f / fk - fk / f), q = VX_Q[k], g = VX_G[k] * q / fm_sqrtf(d * d + q * q);
            r += g * g;
        }
        e += a * a * r;
    }
    return fm_clampf(0.62f / fm_sqrtf(e + 1e-4f), 0.5f, 3.5f);
}
static void vox_on(int i, int note, float vel, int32_t gate, int ah)
{
    vx_t *v = &vx[i % NVX];
    int k, leg = v->on && v->gate > -(int32_t)(0.06f * EN_SR) && v->env > 0.02f;
    for (k = 0; k < 2 && !leg; k++) {
        v->o[k].cur = (float)note - 0.30f - 0.15f * (float)k;
        v->o[k].vr = 5.0f + 0.35f * (float)(i % NVX) + 0.27f * (float)k;
        v->o[k].vph = 0.31f * (float)i + 0.47f * (float)k;
    }
    v->tgt = (float)note;
    v->lv = vox_level(note, (ah ? 1.0f : 0.12f) * 0.9f);
    v->gk = 1.0f - fm_expf(-(float)SUB / ((leg ? 0.045f : 0.055f) * EN_SR));
    if (!leg)
        v->held = 0.0f;
    v->vel = vel;
    v->gate = gate;
    v->band = (uint8_t)(note < 60 ? 0 : note < 72 ? 1 : 2);
    v->on = 1;
    vx_open_t = ah ? 1.0f : 0.12f;
}

/* -------------------------------------------------------------- organ --- */
/* drawbars, as one wavetable over the sixteen-foot pitch: one for the tune (the preset's), one for the bubble. A light
 * percussion on the tune's notes, a scanner's vibrato on all of it, then the amp */
#define NO 10
#define OT 1024
typedef struct {
    float ph, inc, env, vel, pa, pph;
    int32_t gate;                                /* < 0: held by the player */
    uint8_t on, man, note;                       /* man 0: the tune's manual, 1: the bubble's, 2: the player's */
} og_t;
static og_t og[NO];
static float otab[2][OT + 1] EN_POOL;
#define OVN 128
static float ov_b[OVN], ov_ph, og_lp, og_hp, rot_ph;
static int ov_w, reg_now = -1;
static void organ_table(int reg)
{
    static const uint8_t HM[9] = {1, 3, 2, 4, 6, 8, 10, 12, 16};
    static const float R[5][9] = {               /* 16' 5 1/3' 8' 4' 2 2/3' 2' 1 3/5' 1 1/3' 1' */
        {0.35f, 0.00f, 1.00f, 0.42f, 0.12f, 0.00f, 0.00f, 0.00f, 0.00f},   /* round */
        {0.75f, 0.60f, 1.00f, 0.30f, 0.16f, 0.00f, 0.00f, 0.00f, 0.04f},   /* full */
        {0.90f, 0.10f, 0.55f, 0.06f, 0.05f, 0.18f, 0.10f, 0.20f, 0.30f},   /* hollow, a whistle on top */
        {0.45f, 0.20f, 1.00f, 0.75f, 0.48f, 0.34f, 0.10f, 0.08f, 0.10f},   /* bright */
        {0.50f, 0.00f, 1.00f, 0.55f, 0.20f, 0.08f, 0.00f, 0.00f, 0.00f},   /* (the bubble) */
    };
    int i, k, m;
    if (reg == reg_now)
        return;
    for (m = reg_now < 0 ? 1 : 0; m >= 0; m--) {
        const float *r = R[m ? 4 : reg];
        float e = 0.0f;
        for (k = 0; k < 9; k++)
            e += r[k] * r[k];
        e = 0.62f / fm_sqrtf(e);
        for (i = 0; i <= OT; i++) {
            float y = 0.0f;
            for (k = 0; k < 9; k++)
                if (r[k] > 0.0f)
                    y += r[k] * SINT[(i * HM[k] * (SN / OT)) & (SN - 1)];
            otab[m][i] = y * e;
        }
    }
    reg_now = reg;
}
static void organ_on(int note, float vel, int32_t gate, int man)
{
    int i, b = 0;
    float lo = 1e9f;
    for (i = 0; i < NO; i++) {
        float l = og[i].on ? og[i].env + (og[i].gate ? 10.0f : 0.0f) + (og[i].man == 2 ? 20.0f : 0.0f) : -1.0f;
        if (l < lo)
            lo = l, b = i;
    }
    og[b].inc = mtof((float)note - 12.0f) / EN_SR * (float)OT;
    if (!og[b].on)
        og[b].env = 0.0f, og[b].ph = 0.0f;
    og[b].vel = vel;
    og[b].gate = gate;
    og[b].man = (uint8_t)man;
    og[b].note = (uint8_t)note;
    og[b].pa = man == 1 ? 0.0f : 0.42f * vel;
    og[b].pph = 0.0f;
    og[b].on = 1;
}
static void organ_off_player(int note)
{
    int i;
    for (i = 0; i < NO; i++)
        if (og[i].on && og[i].man == 2 && og[i].note == note)
            og[i].gate = 0;
}

/* ----------------------------------------------------------------- the kit --- */
enum { D_STICK, D_TOM_H, D_TOM_L, D_NMODAL, D_KICK = D_NMODAL, D_HAT, D_OPEN, D_SNARE, D_CRASH, D_N };
typedef struct { float f, t60, a; } mode_t_;
typedef struct { float b1, b2, y1, y2, a; } md_t;
static const struct {
    uint8_t n;
    float pan, lvl;
    mode_t_ m[4];
} DRM[D_NMODAL] = {                              /* struck things, as a few ringing modes */
    {4, 0.05f, 0.44f, {{472.0f, 0.062f, 0.62f}, {1085.0f, 0.052f, 0.80f}, {1710.0f, 0.046f, 0.85f}, {2890.0f, 0.030f, 0.60f}}},
    {3, -0.16f, 0.50f, {{172.0f, 0.26f, 1.0f}, {268.0f, 0.11f, 0.40f}, {402.0f, 0.06f, 0.2f}}},
    {3, 0.20f, 0.58f, {{112.0f, 0.34f, 1.0f}, {176.0f, 0.14f, 0.40f}, {262.0f, 0.07f, 0.2f}}},
};
static md_t dm[D_NMODAL][4];
static int dm_left[D_NMODAL];
static struct {
    float kph, kf, ka;                           /* the kick */
    float ha, hd, h1, h2, hl, hl2;               /* the hats and the cymbal */
    float ca, cd, c1, c2;
    float sa, sd, slp, shp_, sph, sb;            /* the snare */
    float na, nd, nlp, nhp;                      /* the stick's knock */
} dr;
static void drums_init(void)
{
    int i, k;
    for (i = 0; i < D_NMODAL; i++) {
        for (k = 0; k < DRM[i].n; k++) {
            float w = FM_TWO_PI * DRM[i].m[k].f / EN_SR, r = fm_expf(-6.9078f / (DRM[i].m[k].t60 * EN_SR));
            dm[i][k].b1 = 2.0f * r * fm_cosf(w);
            dm[i][k].b2 = r * r;
            dm[i][k].a = DRM[i].m[k].a * fm_sinf(w);
            dm[i][k].y1 = dm[i][k].y2 = 0.0f;
        }
        dm_left[i] = 0;
    }
    __builtin_memset(&dr, 0, sizeof dr);
}
static void drum_hit(int d, float v)
{
    int k;
    if (d < D_NMODAL) {
        for (k = 0; k < DRM[d].n; k++) {
            dm[d][k].y1 = dm[d][k].y1 * 0.4f + dm[d][k].a * v * DRM[d].lvl * (k ? 0.5f + 0.5f * v : 1.0f);
            dm[d][k].y2 *= 0.4f;
        }
        dm_left[d] = (int)(DRM[d].m[0].t60 * 1.15f * EN_SR);
        dr.na = fm_maxf(dr.na, v * (d == D_STICK ? 0.30f : 0.10f)), dr.nd = tau(d == D_STICK ? 0.0035f : 0.008f);
        return;
    }
    switch (d) {
    case D_KICK: dr.kph = 0.0f, dr.kf = 1.0f, dr.ka = v, dr.na = fm_maxf(dr.na, v * 0.16f), dr.nd = tau(0.006f); break;
    case D_HAT: dr.ha = v * 0.8f, dr.hd = tau(0.020f); break;
    case D_OPEN: dr.ha = v, dr.hd = tau(0.085f); break;
    case D_SNARE: dr.sa = v, dr.sd = tau(0.055f), dr.sph = 0.0f, dr.sb = v; break;
    default: dr.ca = v, dr.cd = tau(0.42f); break;
    }
}

/* -------------------------------------------------------------- spaces --- */
/* a small plain room: four delay lines, a Householder mix, damped; three diffusers before */
#define RV0 1049
#define RV1 1327
#define RV2 1621
#define RV3 1873
#define AP0 173
#define AP1 269
#define AP2 389
static float rv_buf[RV0 + RV1 + RV2 + RV3 + AP0 + AP1 + AP2] EN_POOL;
static float *rv_d[4], *ap_d[3];
static const int RV_N[4] = {RV0, RV1, RV2, RV3}, AP_N[3] = {AP0, AP1, AP2};
static int rv_p[4], ap_p[3];
static float rv_lp[4];
/* the spring tank: two springs. In a spring the high notes travel slower than the low ones, so each bounce is a short
 * chirp: a row of allpasses in a loop, at a quarter of the rate */
#define NSP 2
#define NAP 12
static const int16_t SPN[NSP] = {293, 379};
static float sp_b[NSP][512] EN_POOL, sp_a[NSP][NAP];
static int sp_w, sp_n;
static float sp_l1, sp_l2, sp_acc, sp_hp, sp_out[NSP], sp_was[NSP], sp_lp[NSP], sp_dc[NSP];

/* -------------------------------------------------------- the sequence --- */
#define NEV 256
enum { E_CHOP, E_MUTE, E_PIANO, E_BASS, E_HORN, E_ORGAN, E_VOX, E_DRUM, E_CHORD, E_BAR };
typedef struct {
    int32_t wait, gate;
    float vel, pan;
    uint16_t pcs, lms;
    uint8_t type, note, chan, lane, x, root, ctype;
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

#include "st_band.c"

/* -------------------------------------------------------------- render --- */
static float bar_left;                           /* samples to the next bar */
static int gap_left, ring_left;                  /* the ending's ringing, the quiet after: samples */
static float fade = 1.0f, fade_t = 1.0f, fade_rate;
static int skipping;

static void quiet(void)
{
    int i;
    for (i = 0; i < NV; i++)
        gv[i].on = 0;
    for (i = 0; i < NBV; i++)
        bv[i].on = 0;
    for (i = 0; i < NPV; i++)
        pv[i].on = 0;
    for (i = 0; i < NH; i++)
        hn[i].on = 0, hn[i].env = hn[i].a = 0.0f;
    for (i = 0; i < NVX; i++)
        vx[i].on = 0, vx[i].env = vx[i].o[0].a = vx[i].o[1].a = 0.0f;
    for (i = 0; i < NO; i++)
        og[i].on = 0;
    for (i = 0; i < D_NMODAL; i++)
        dm_left[i] = 0;
    dr.ka = dr.ha = dr.ca = dr.sa = dr.sb = dr.na = 0.0f;
    ev_n = 0;
}
static void hush(float t)                        /* everyone stops: the strings by the palm, the horns' breath, the keys */
{
    int i;
    ev_n = 0;
    for (i = 0; i < NV; i++)
        if (gv[i].on)
            damp(&gv[i], t);
    for (i = 0; i < NBV; i++)
        if (bv[i].on)
            damp(&bv[i], t * 0.6f);
    for (i = 0; i < NPV; i++)
        pv[i].gate = 0, pv[i].env_t = 0.0f, pv[i].env_k = 1.0f - tau(t);
    for (i = 0; i < NH; i++)
        hn[i].gate = hn[i].gate > 0 ? 0 : hn[i].gate;
    for (i = 0; i < NVX; i++)
        vx[i].gate = vx[i].gate > 0 ? 0 : vx[i].gate;
    for (i = 0; i < NO; i++)
        if (og[i].man != 2)
            og[i].gate = 0;
}

static void play_on(int on)
{
    if (on && !en_playing) {
        en_playing = 1;
    } else if (!on && en_playing) {              /* resting */
        en_playing = 0;
        hush(0.12f);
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
            if (en_track_ms < 3000u)             /* (the piece it replaces was hardly heard: back in the bag) */
                bag[pc.style] &= ~(1u << pc.bagk);
            new_piece();
            bar_left = EN_SR * 0.4f;
            break;
        case Q_NOTE:
            if (b > 0) {
                float v = (float)b * (1.0f / 127.0f);
                organ_on(a, 0.35f + 0.55f * v, -1, 2);
                log_note(L_KEYS, a, v, 400, 0);
            } else
                organ_off_player(a);
            break;
        case Q_PANIC: quiet(); break;
        }
    }
}

static float hp_l, hp_r, lev;
static float part_gs[4] = {1.0f, 1.0f, 1.0f, 1.0f};
static float vu_acc_l, vu_acc_r;
static uint32_t vu_n;
static struct { float b0, a1, a2, z1, z2; } pz[2];   /* the guitar amp's presence, left and right */
static float am_h[2], am_l[2], ba_lp, ba_lp2, ba_hp, ba_env;

static float mix_g(int p) { return par[p] <= 0 ? 0.0f : fm_db2lin((float)(par[p] - EN_MIX_0DB)); }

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
        sp_out[i] = sp_was[i] = sp_lp[i] = sp_dc[i] = 0.0f;
    }
    sp_w = sp_n = 0;
    sp_l1 = sp_l2 = sp_acc = sp_hp = 0.0f;
    for (i = 0; i < 4; i++) {
        part_gs[i] = 1.0f;
        en_part_peak[i] = 0.0f;
    }
    for (i = 0; i < NV; i++) {
        gv[i].w = 0;
        for (k = 0; k < DL; k++)
            gdl[i][k] = 0.0f;
    }
    for (i = 0; i < NBV; i++) {
        bv[i].w = 0;
        for (k = 0; k < BDL; k++)
            bdl[i][k] = 0.0f;
    }
    __builtin_memset(pv, 0, sizeof pv);
    __builtin_memset(hn, 0, sizeof hn);
    __builtin_memset(vx, 0, sizeof vx);
    __builtin_memset(og, 0, sizeof og);
    waves_init();
    reg_now = -1;
    organ_table(1);
    drums_init();
    {
        float w = FM_TWO_PI * 2700.0f / EN_SR, al = fm_sinf(w) / (2.0f * 0.9f), a0 = 1.0f + al;
        pz[0].b0 = al / a0, pz[0].a1 = -2.0f * fm_cosf(w) / a0, pz[0].a2 = (1.0f - al) / a0, pz[0].z1 = pz[0].z2 = 0.0f;
        pz[1] = pz[0];
    }
    am_h[0] = am_h[1] = am_l[0] = am_l[1] = ba_lp = ba_lp2 = ba_hp = ba_env = 0.0f;
    for (i = 0; i < OVN; i++)
        ov_b[i] = 0.0f;
    ov_ph = og_lp = og_hp = rot_ph = 0.0f;
    for (i = 0; i < 9; i++)
        sx_z[i] = 0.0f;
    sx_n[0] = sx_n[1] = tb_z[0] = tb_z[1] = 0.0f;
    __builtin_memset(vx_z, 0, sizeof vx_z);
    vx_open = vx_open_t = 0.1f;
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

/* the guitars' strings into the part's buffer, then a small clean amp pushed a little */
static int render_guitars(uint32_t n)
{
    int i, voices = 0, c;
    uint32_t j;
    for (i = 0; i < NV; i++) {
        gv_t *v = &gv[i];
        float *d = gdl[i], lp, cc, g, gl, gr, m = 0.0f, L;
        uint16_t w;
        if (!v->on)
            continue;
        voices++;
        L = v->len, w = v->w, lp = v->lp, cc = v->c, g = v->g;
        gl = v->gl * v->amp, gr = v->gr * v->amp;
        for (j = 0; j < n; j++) {
            float rp = (float)w - L + (float)DL, fr, y, xm, x0, x1, x2, t1, t2;
            int32_t ip = (int32_t)rp;
            fr = rp - (float)ip;                 /* (cubic Lagrange: linear would dull the highs at every pass) */
            xm = d[(ip - 1) & (DL - 1)], x0 = d[ip & (DL - 1)], x1 = d[(ip + 1) & (DL - 1)], x2 = d[(ip + 2) & (DL - 1)];
            t1 = fr - 1.0f, t2 = fr - 2.0f;
            y = (fr + 1.0f) * (t1 * t2 * 0.5f * x0 - fr * t2 * 0.5f * x1 + fr * t1 * (1.0f / 6.0f) * x2) -
                fr * t1 * t2 * (1.0f / 6.0f) * xm;
            lp += (y - lp) * cc;
            d[w] = lp * g;
            w = (uint16_t)((w + 1u) & (DL - 1u));
            pbl[j] += y * gl;
            pbr[j] += y * gr;
            m = fm_maxf(m, fm_fabsf(y));
        }
        v->w = w;
        v->lp = fm_flush(lp);
        v->lvl = m * v->amp;
        if (v->gate > 0) {
            v->gate -= (int32_t)n;
            if (v->gate <= 0)
                damp(v, 0.022f);
        }
        if (v->lvl < 3e-4f)
            v->on = 0;
    }
    if (voices || am_l[0] != 0.0f)
        for (c = 0; c < 2; c++) {
            float *b = c ? pbr : pbl, h = am_h[c], l = am_l[c], ah = onepole(190.0f), al = onepole(5200.0f * (0.6f + 0.9f * pf(P_TONE)));
            for (j = 0; j < n; j++) {
                float x = b[j], o;
                h += (x - h) * ah;
                x = fm_clampf((x - h) * 1.25f, -1.5f, 1.5f);
                x -= 0.148148f * x * x * x;
                o = pz[c].b0 * x + pz[c].z1;
                pz[c].z1 = -pz[c].a1 * o + pz[c].z2, pz[c].z2 = -pz[c].b0 * x - pz[c].a2 * o;
                x += o * 0.55f;
                l += (x - l) * al;
                b[j] = l;
            }
            am_h[c] = fm_flush(h), am_l[c] = fm_fabsf(l) < 1e-7f && !voices ? 0.0f : l;
        }
    return voices;
}
static int render_piano(uint32_t n)
{
    int i, m, voices = 0;
    uint32_t j;
    for (i = 0; i < NPV; i++) {
        pv_t *v = &pv[i];
        float env = v->env, et = v->env_t, ek = v->env_k, gl = v->gl * 0.75f, gr = v->gr * 0.75f;
        if (!v->on)
            continue;
        voices++;
        for (j = 0; j < n; j++)
            tmp[j] = 0.0f;
        for (m = 0; m + 1 < v->nm; m += 2) {     /* (two at a time: one pass of the buffer) */
            float a1 = v->y1[m], a2 = v->y2[m], ca = v->c[m], ra = v->r2[m];
            float b1 = v->y1[m + 1], b2 = v->y2[m + 1], cb = v->c[m + 1], rb = v->r2[m + 1];
            for (j = 0; j < n; j++) {
                float ya = ca * a1 - ra * a2, yb = cb * b1 - rb * b2;
                a2 = a1, a1 = ya;
                b2 = b1, b1 = yb;
                tmp[j] += ya + yb;
            }
            v->y1[m] = a1, v->y2[m] = a2;
            v->y1[m + 1] = b1, v->y2[m + 1] = b2;
        }
        for (; m < v->nm; m++) {
            float a1 = v->y1[m], a2 = v->y2[m], ca = v->c[m], ra = v->r2[m];
            for (j = 0; j < n; j++) {
                float ya = ca * a1 - ra * a2;
                a2 = a1;
                a1 = ya;
                tmp[j] += ya;
            }
            v->y1[m] = a1, v->y2[m] = a2;
        }
        for (j = 0; j < n; j++) {
            float s;
            env += (et - env) * ek;
            s = tmp[j] * env;
            pbl[j] += s * gl;
            pbr[j] += s * gr;
        }
        v->env = env;
        if (v->gate > 0) {
            v->gate -= (int32_t)n;
            if (v->gate <= 0)
                v->env_t = 0.0f, v->env_k = 1.0f - tau(0.024f);
        }
        if (v->env_t == 0.0f && env < 6e-4f)
            v->on = 0;
    }
    return voices;
}
static int render_bass(uint32_t n)
{
    int i, voices = 0;
    uint32_t j;
    float a = onepole(900.0f + 1100.0f * pf(P_TONE)), h = onepole(34.0f), up = 1.0f - tau(0.0035f), pk = 0.0f;
    for (i = 0; i < NBV; i++) {
        gv_t *v = &bv[i];
        float *d = bdl[i], lp, c, g, m = 0.0f, L, e;
        uint16_t w;
        if (!v->on)
            continue;
        voices++;
        w = v->w, lp = v->lp, c = v->c, g = v->g, L = v->len, e = v->gl;
        for (j = 0; j < n; j++) {
            float rp = (float)w - L + (float)BDL, fr, y;
            int32_t ip = (int32_t)rp;
            fr = rp - (float)ip;
            y = d[ip & (BDL - 1)];
            y += (d[(ip + 1) & (BDL - 1)] - y) * fr;
            lp += (y - lp) * c;
            d[w] = lp * g;
            w = (uint16_t)((w + 1u) & (BDL - 1u));
            e += (1.0f - e) * up;
            pbl[j] += y * v->amp * e;
            m = fm_maxf(m, fm_fabsf(y));
        }
        v->w = w;
        v->lp = fm_flush(lp);
        v->gl = e;
        v->lvl = m * v->amp;
        if (v->gate > 0) {
            v->gate -= (int32_t)n;
            if (v->gate <= 0)
                damp(v, 0.030f);
        }
        if (v->lvl < 2e-4f)
            v->on = 0;
    }
    if (!voices && fm_fabsf(ba_lp2) < 1e-6f) {
        en_bass_env = en_bass_env * 0.9f;
        return 0;
    }
    for (j = 0; j < n; j++) {
        float x = pbl[j] * 0.62f;
        ba_hp += (x - ba_hp) * h;
        x = fm_clampf(x - ba_hp, -1.5f, 1.5f);
        x -= 0.148148f * x * x * x;
        ba_lp += (x - ba_lp) * a;
        ba_lp2 += (ba_lp - ba_lp2) * a;
        pbl[j] = pbr[j] = ba_lp2;
        pk = fm_maxf(pk, fm_fabsf(ba_lp2));
    }
    ba_lp = fm_flush(ba_lp), ba_lp2 = fm_flush(ba_lp2), ba_hp = fm_flush(ba_hp);
    ba_env = pk > ba_env ? pk : ba_env + (pk - ba_env) * fm_minf((float)n * (1.0f / (0.05f * EN_SR)), 1.0f);
    en_bass_env = fm_minf(ba_env, 1.0f);
    return voices;
}

static int render_horns(uint32_t n)
{
    static const float ATT[NH] = {0.020f, 0.028f}, LV[NH] = {0.37f, 0.41f}, VR[NH] = {5.2f, 4.9f}, VD[NH] = {0.19f, 0.10f};
    static const float FF[3] = {540.0f, 1280.0f, 2650.0f}, FQ[3] = {0.95f, 0.60f, 0.42f}, FG[3] = {0.50f, 0.42f, 0.34f};
    int i, k, voices = 0;
    uint32_t j0, j;
    float tn = 0.75f + 0.5f * pf(P_TONE), ff[3];
    for (k = 0; k < 3; k++)
        ff[k] = 2.0f * fm_sinf(FM_PI * FF[k] / EN_SR);
    for (i = 0; i < NH; i++) {
        hn_t *h = &hn[i];
        float pan = i ? 0.16f : -0.10f, gl = LV[i] * (1.0f - pan), gr = LV[i] * (1.0f + pan);
        if (!h->on)
            continue;
        voices++;
        for (j0 = 0; j0 < n; j0 += SUB) {
            uint32_t m = n - j0 < SUB ? n - j0 : SUB, ph = h->ph, inc;
            float dt = (float)m * (1.0f / EN_SR), et = 0.0f, kk = i ? 0.060f : 0.045f, p, vb, b, mx, a = h->a, a1, da, vd;
            const float *t0, *t1;
            int q_, bd;
            h->held += dt;
            h->cur += (h->tgt - h->cur) * h->gk;
            h->dr += (noise() - h->dr) * 0.004f;
            h->dr2 += (noise() - h->dr2) * 0.020f;
            h->vph = wrap1(h->vph + VR[i] * dt);
            vb = sn(h->vph);
            vd = h->gate > 0 && h->len > 0.32f ? fm_clampf((h->held - 0.30f) * 2.8f, 0.0f, 1.0f) : 0.0f;
            p = h->cur + h->dr * 1.0f + VD[i] * vd * vb;
            if (h->gate > 0) {                   /* a tongued start, a little less, then a long note grows */
                float x = fm_minf(h->held / fm_maxf(h->len, 0.05f), 1.0f);
                et = h->held < 0.07f ? 1.0f : 0.80f + (h->len > 0.5f ? 0.22f * fm_sin_turns(0.5f * fm_minf(x * 1.1f, 1.0f)) : 0.05f);
                kk = ATT[i] * (h->held < 0.09f ? 1.0f : 3.0f);
                et *= 1.0f + 0.07f * vd * vb;    /* (the vibrato is in the breath as well) */
            }
            h->gate -= (int32_t)m;
            h->env += (et * h->vel - h->env) * (1.0f - fm_expf(-dt / kk));
            h->br += (h->env - h->br) * fm_minf(dt * (1.0f / 0.022f), 1.0f);   /* the colour follows the push */
            a1 = h->env * (1.0f + 0.5f * h->dr2);
            b = (i ? h->br * 2.7f - 0.10f : h->br * 2.8f) * tn;
            if (i)                               /* (down low a trombone is rounder than its table says) */
                b -= fm_clampf((58.0f - h->tgt) * 0.055f, 0.0f, 0.9f);
            b = fm_clampf(b, 0.0f, 2.98f);
            q_ = (int)b;
            mx = b - (float)q_;
            bd = i ? (h->tgt < 48.0f ? 0 : h->tgt < 60.0f ? 1 : h->tgt < 72.0f ? 2 : 3)
                   : (h->tgt < 54.0f ? 0 : h->tgt < 66.0f ? 1 : h->tgt < 78.0f ? 2 : 3);
            t0 = WT[(i ? WV_TB0 : WV_SX0) + q_][bd], t1 = WT[(i ? WV_TB0 : WV_SX0) + q_ + 1][bd];
            inc = step32(mtof(p));
            da = (a1 - a) / (float)m;
            h->a = a1;
            if (i == H_SAX) {
                float *z = sx_z, na = (0.016f + 0.05f * h->chf) * (0.5f + 0.5f * h->vel), n0 = sx_n[0], n1 = sx_n[1];
                h->chf *= fm_expf(-dt / 0.022f);
                for (j = j0; j < j0 + m; j++) {
                    float x, y, w, u;
                    ph += inc;
                    x = wti(t0, ph);
                    x += (wti(t1, ph) - x) * mx;
                    w = (float)(int32_t)(ph >> 1) * (1.0f / 2147483648.0f);   /* the breath comes in puffs with the reed */
                    n0 += (noise() - n0) * 0.42f;
                    n1 += (n0 - n1) * 0.13f;
                    x = x * a + (n0 - n1) * na * (1.3f - w) * fm_minf(a * 3.0f, 1.0f);
                    a += da;
                    y = x * 0.55f;
                    z[0] += ff[0] * z[1];
                    u = x - z[0] - FQ[0] * z[1];
                    z[1] += ff[0] * u;
                    y += z[1] * FG[0];
                    z[2] += ff[1] * z[3];
                    u = x - z[2] - FQ[1] * z[3];
                    z[3] += ff[1] * u;
                    y += z[3] * FG[1];
                    z[4] += ff[2] * z[5];
                    u = x - z[4] - FQ[2] * z[5];
                    z[5] += ff[2] * u;
                    y += z[5] * FG[2];
                    pbl[j] += y * gl;
                    pbr[j] += y * gr;
                }
                sx_n[0] = n0, sx_n[1] = n1;
                for (k = 0; k < 6; k++)
                    z[k] = fm_flush(z[k]);
            } else {
                float z0 = tb_z[0], nl = 0.010f * h->env + 0.03f * h->chf * h->env;
                h->chf *= fm_expf(-dt / 0.018f);
                for (j = j0; j < j0 + m; j++) {
                    float x;
                    ph += inc;
                    x = wti(t0, ph);
                    x += (wti(t1, ph) - x) * mx;
                    z0 += (noise() - z0) * 0.25f;
                    x = x * a + z0 * nl;
                    a += da;
                    pbl[j] += x * gl;
                    pbr[j] += x * gr;
                }
                tb_z[0] = z0;
            }
            h->ph = ph;
        }
        if (h->gate <= 0 && h->env < 3e-4f)
            h->on = 0, h->env = h->a = h->br = 0.0f;
    }
    return voices;
}
static int render_vox(uint32_t n)
{
    static const float *const Q = VX_Q, *const G = VX_G;
    static float bl[SUB], br[SUB];
    int i, k, s, voices = 0;
    uint32_t j0, j;
    for (i = 0; i < NVX; i++)
        voices += vx[i].on;
    if (!voices)
        return 0;
    for (j0 = 0; j0 < n; j0 += SUB) {
        uint32_t m = n - j0 < SUB ? n - j0 : SUB;
        float dt = (float)m * (1.0f / EN_SR), ff[3], es = 0.0f;
        for (j = 0; j < m; j++)
            bl[j] = br[j] = 0.0f;
        for (i = 0; i < NVX; i++) {
            vx_t *v = &vx[i];
            float et = v->gate > 0 ? v->vel : 0.0f, vd;
            const float *t = WT[WV_GLOT][v->band];
            if (!v->on)
                continue;
            v->held += dt;
            v->gate -= (int32_t)m;
            v->env += (et - v->env) * (1.0f - fm_expf(-dt / (et > v->env ? 0.085f : 0.11f)));
            vd = 0.16f * fm_clampf((v->held - 0.15f) * 1.5f, 0.0f, 1.0f);
            es += v->env;
            for (k = 0; k < 2; k++) {
                static const float PN[NVX][2] = {{-0.05f, 0.22f}, {-0.38f, -0.12f}, {0.40f, 0.10f}};
                float a = v->o[k].a, a1 = v->env * v->lv, da, pn = PN[i][k], gl = 1.0f - pn, gr = 1.0f + pn;
                uint32_t ph = v->o[k].ph, inc;
                v->o[k].cur += (v->tgt - v->o[k].cur) * v->gk * (k ? 0.8f : 1.0f);
                v->o[k].vph = wrap1(v->o[k].vph + v->o[k].vr * dt);
                v->o[k].dr += (noise() - v->o[k].dr) * 0.006f;
                inc = step32(mtof(v->o[k].cur + vd * sn(v->o[k].vph) + v->o[k].dr * 1.1f + (k ? 0.07f : -0.03f)));
                da = (a1 - a) / (float)m;
                for (j = 0; j < m; j++) {
                    float x = wti(t, ph) * a;
                    ph += inc;
                    a += da;
                    bl[j] += x * gl;
                    br[j] += x * gr;
                }
                v->o[k].ph = ph, v->o[k].a = a1;
            }
            if (v->gate < 0 && v->env < 3e-4f)
                v->on = 0, v->env = v->o[0].a = v->o[1].a = 0.0f;
        }
        vx_open += (vx_open_t * fm_minf(0.35f + 1.1f * es, 1.0f) - vx_open) * fm_minf(dt * 9.0f, 1.0f);
        for (k = 0; k < 3; k++)
            ff[k] = 2.0f * fm_sinf(FM_PI * vox_f(k, vx_open) / EN_SR);
        for (s = 0; s < 2; s++) {
            float *x = s ? br : bl, *z = vx_z[s], *o = (s ? pbr : pbl) + j0, bn = 0.010f * es;
            for (j = 0; j < m; j++) {
                float u = x[j] + noise() * bn, y;
                z[0] += ff[0] * z[1];
                z[1] += ff[0] * (u - z[0] - Q[0] * z[1]);
                z[2] += ff[1] * z[3];
                z[3] += ff[1] * (u - z[2] - Q[1] * z[3]);
                z[4] += ff[2] * z[5];
                z[5] += ff[2] * (u - z[4] - Q[2] * z[5]);
                y = (z[1] * (G[0] * Q[0]) + z[3] * (G[1] * Q[1]) + z[5] * (G[2] * Q[2])) * 0.62f + u * 0.03f;
                o[j] += y;
            }
            for (k = 0; k < 6; k++)
                z[k] = fm_flush(z[k]);
        }
    }
    return voices;
}
static int render_organ(uint32_t n)
{
    int i, voices = 0;
    uint32_t j;
    float al = onepole(3200.0f + 3000.0f * pf(P_TONE)), ah = onepole(95.0f), pd = tau(0.20f), g0, g1, vi = 6.7f / EN_SR, pn;
    for (i = 0; i < NO; i++)
        voices += og[i].on;
    if (!voices && og_lp == 0.0f)
        return 0;
    for (j = 0; j < n; j++)
        tmp[j] = 0.0f;
    for (i = 0; i < NO; i++) {
        og_t *o = &og[i];
        const float *t = otab[o->man == 1];
        float e = o->env, et = o->gate ? o->vel : 0.0f, a, ph = o->ph, inc = o->inc;
        if (!o->on)
            continue;
        a = et > e ? onepole(o->man == 1 ? 150.0f : 110.0f) : onepole(o->man == 1 ? 28.0f : 18.0f);
        for (j = 0; j < n; j++) {
            int k = (int)ph;
            float fr = ph - (float)k, y = t[k] + (t[k + 1] - t[k]) * fr;
            e += (et - e) * a;
            tmp[j] += y * e;
            ph += inc;
            ph -= ph >= (float)OT ? (float)OT : 0.0f;
        }
        if (o->pa > 1e-3f) {                     /* percussion: the third harmonic, gone in a fifth of a second */
            float pa = o->pa, pp = o->pph, pi = inc * (6.0f / (float)OT);
            for (j = 0; j < n; j++) {
                tmp[j] += sn(pp) * pa;
                pp = wrap1(pp + pi);
                pa *= pd;
            }
            o->pa = pa * (o->gate ? 1.0f : 0.5f), o->pph = pp;
        }
        o->ph = ph;
        o->env = e;
        if (o->gate > 0) {
            o->gate -= (int32_t)n;
            if (o->gate < 0)
                o->gate = 0;
        }
        if (!o->gate && e < 3e-4f)
            o->on = 0;
    }
    rot_ph = wrap1(rot_ph + 0.83f * (float)n / EN_SR);
    pn = 0.10f * sn(rot_ph);
    g0 = 0.37f * (1.0f - pn), g1 = 0.37f * (1.0f + pn);
    for (j = 0; j < n; j++) {                    /* the scanner: dry, and a copy whose delay swings */
        float d, x = tmp[j], y, fr;
        int k;
        ov_b[ov_w] = x;
        ov_ph = wrap1(ov_ph + vi);
        d = 24.0f + 15.0f * sn(ov_ph);
        k = (int)d;
        fr = d - (float)k;
        y = ov_b[(ov_w - k) & (OVN - 1)];
        y += (ov_b[(ov_w - k - 1) & (OVN - 1)] - y) * fr;
        ov_w = (ov_w + 1) & (OVN - 1);
        x = (x + y) * 0.62f;
        og_hp += (x - og_hp) * ah;
        x = fm_clampf(x - og_hp, -1.5f, 1.5f);
        x -= 0.148148f * x * x * x;              /* (the amp, warm) */
        og_lp += (x - og_lp) * al;
        pbl[j] += og_lp * g0;
        pbr[j] += og_lp * g1;
    }
    if (!voices && fm_fabsf(og_lp) < 1e-5f)
        og_lp = 0.0f;
    og_lp = fm_flush(og_lp), og_hp = fm_flush(og_hp);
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
        float d = tau(0.100f), fd = tau(0.016f);
        for (j = 0; j < n; j++) {
            float y;
            dr.kph = wrap1(dr.kph + (56.0f + 74.0f * dr.kf) / EN_SR);
            dr.kf *= fd;
            y = sn(dr.kph) * dr.ka * 0.62f;
            dr.ka *= d;
            pbl[j] += y, pbr[j] += y;
        }
    }
    if (dr.ha > 1e-3f) {                         /* the hats: noise with a band in it, up high */
        float a1 = onepole(3400.0f), a2 = onepole(6000.0f);
        for (j = 0; j < n; j++) {
            float x = noise() * dr.ha;
            dr.h1 += (x - dr.h1) * a1;
            x -= dr.h1;
            dr.h2 += (x - dr.h2) * a1;
            x -= dr.h2;
            dr.hl += (x - dr.hl) * a2;
            dr.hl2 += (dr.hl - dr.hl2) * a2;
            x = dr.hl2;
            dr.ha *= dr.hd;
            pbl[j] += x * 0.58f;
            pbr[j] += x * 0.80f;
        }
    }
    if (dr.ca > 1e-3f) {                         /* a cymbal, far back */
        float a1 = onepole(4200.0f), a2 = onepole(9000.0f);
        for (j = 0; j < n; j++) {
            float x = noise() * dr.ca;
            dr.c1 += (x - dr.c1) * a1;
            x -= dr.c1;
            dr.c2 += (x - dr.c2) * a2;
            dr.ca *= dr.cd;
            pbl[j] += dr.c2 * 0.20f;
            pbr[j] += dr.c2 * 0.13f;
        }
    }
    if (dr.sa > 1e-3f) {                         /* the snare, struck plainly: fills only */
        float a1 = onepole(5200.0f), a2 = onepole(1100.0f), bd = tau(0.050f);
        for (j = 0; j < n; j++) {
            float x = noise() * dr.sa;
            dr.slp += (x - dr.slp) * a1;
            dr.shp_ += (dr.slp - dr.shp_) * a2;
            dr.sa *= dr.sd;
            dr.sph = wrap1(dr.sph + 208.0f / EN_SR);
            x = (dr.slp - dr.shp_) * 0.42f + sn(dr.sph) * dr.sb * 0.22f;
            dr.sb *= bd;
            pbl[j] += x, pbr[j] += x * 0.9f;
        }
    }
    if (dr.na > 1e-3f) {                         /* wood on the rim: the knock at the front */
        float a1 = onepole(3600.0f), a2 = onepole(1200.0f);
        for (j = 0; j < n; j++) {
            float x = noise() * dr.na;
            dr.nlp += (x - dr.nlp) * a1;
            dr.nhp += (dr.nlp - dr.nhp) * a2;
            dr.na *= dr.nd;
            x = dr.nlp - dr.nhp;
            pbl[j] += x, pbr[j] += x;
        }
    }
}

/* a part's buffer into the mix at its level, and on to the room and the spring; then cleared for the next */
static void part_in(int p, int knob, uint32_t n, float lv, float send, float ssend)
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
        spr[j] += m * ssend;
        pk = fm_maxf(pk, fm_fabsf(m));
        g += dg;
        pbl[j] = pbr[j] = 0.0f;
    }
    part_gs[p] = g1;
    en_part_peak[p] = fm_maxf(en_part_peak[p] * 0.98f, pk);
}

static void render_spring(uint32_t n)
{
    uint32_t j;
    int s, k;
    float wet = pf(P_SPRING), g = 1.9f * wet * fm_sqrtf(wet) + 0.25f * wet, a1 = onepole(3600.0f), a2 = onepole(170.0f);
    for (j = 0; j < n; j++) {
        float l, r, f;
        sp_l1 += (spr[j] - sp_l1) * a1;
        sp_l2 += (sp_l1 - sp_l2) * a1;
        sp_acc += sp_l2;
        f = (float)sp_n * 0.25f;
        l = sp_was[0] + (sp_out[0] - sp_was[0]) * f, r = sp_was[1] + (sp_out[1] - sp_was[1]) * f;
        if (++sp_n == 4) {
            float in = sp_acc * 0.25f;
            sp_n = 0;
            sp_acc = 0.0f;
            sp_hp += (in - sp_hp) * a2 * 4.0f;
            in -= sp_hp;
            for (s = 0; s < NSP; s++) {
                float x = sp_b[s][(sp_w - SPN[s]) & 511], *z = sp_a[s];
                sp_lp[s] += (x - sp_lp[s]) * 0.62f;
                sp_dc[s] += (sp_lp[s] - sp_dc[s]) * 0.06f;
                x = in * (s ? -0.8f : 0.8f) - 0.60f * (sp_lp[s] - sp_dc[s]);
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
        bufl[j] += (l * 0.75f + r * 0.35f) * g;
        bufr[j] += (r * 0.75f + l * 0.35f) * g;
    }
    sp_l1 = fm_flush(sp_l1), sp_l2 = fm_flush(sp_l2), sp_hp = fm_flush(sp_hp);
}
static void render_room(uint32_t n)
{
    uint32_t j;
    float rs = pf(P_ROOM), g = 0.46f + 0.30f * rs, wet = rs <= 0.0f ? 0.0f : 0.08f + 0.60f * rs;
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
            rv_lp[i] += (y - rv_lp[i]) * 0.55f;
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
    case E_CHOP: pluck(e->chan, e->note, e->vel, e->gate, TN_CHOP, e->pan); break;
    case E_MUTE: pluck(e->chan, e->note, e->vel, e->gate, TN_MUTE, e->pan); break;
    case E_PIANO: piano_on(e->note, e->vel, e->gate); break;
    case E_BASS: bass_on(e->note, e->vel, e->gate); break;
    case E_HORN: horn_on(e->chan, e->note, e->vel, e->gate); break;
    case E_ORGAN: organ_on(e->note, e->vel, e->gate, e->chan); break;
    case E_VOX: vox_on(e->chan, e->note, e->vel, e->gate, e->root); break;
    case E_DRUM: drum_hit(e->note, e->vel); break;
    case E_BAR:
        en_bar_on = en_now_ms, en_bar_ms = e->lms;
        return;
    default: {
        volatile en_chl_t *c = &EN_CHL[en_ch_w % EN_NCH];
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

static int mix_parts(uint32_t k)                 /* everyone who sounds, part by part */
{
    float t = sty(pc.style)->trim;
    int voices = render_organ(k);
    voices += render_horns(k);
    voices += render_vox(k);
    part_in(0, P_MLEAD, k, 0.43f * t, 0.42f, 0.16f);
    voices += render_guitars(k);
    voices += render_piano(k);
    part_in(1, P_MCHOP, k, 0.27f * t, 0.36f, 0.62f);
    voices += render_bass(k);
    part_in(2, P_MBASS, k, 0.42f * t, 0.03f, 0.0f);
    render_drums(k);
    part_in(3, P_MDRUM, k, 0.55f * t, 0.30f, 0.14f);
    return voices;
}

void en_render(int32_t *out, uint32_t n, uint32_t gain_q12)
{
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 2.0f;
    drain();
    while (n) {
        uint32_t k = n > BLK ? BLK : n, j;
        int i, seq = 0;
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
                    hush(0.35f);
                    ring_left = 0;
                    en_phase = PH_GAP;
                    gap_left = (int)(EN_SR * 1.9f);
                } else {
                    ring_left -= (int)k;
                }
            } else {
                if (bar_left <= 0.0f) {
                    if (pc.ended) {              /* the last bar played: let it ring */
                        en_phase = PH_END;
                        ring_left = (int)(EN_SR * 0.8f);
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
            bufl[j] = bufr[j] = snd[j] = spr[j] = pbl[j] = pbr[j] = 0.0f;
        en_voices = (uint8_t)mix_parts(k);
        render_spring(k);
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
void en_dbg_play(int what, int note, float vel, float sec)   /* one sound alone, for the tests' ear */
{
    int32_t g = (int32_t)(sec * EN_SR);
    switch (what) {
    case DB_BASS: bass_on(note, vel, g); break;
    case DB_CHOP: pluck(0, note, vel, g, TN_CHOP, 0.0f); break;
    case DB_MUTE: pluck(0, note, vel, g, TN_MUTE, 0.0f); break;
    case DB_PIANO: piano_on(note, vel, g); break;
    case DB_ORGAN: organ_on(note, vel, g, 0); break;
    case DB_BUB: organ_on(note, vel, g, 1); break;
    case DB_SAX: horn_on(H_SAX, note, vel, g); break;
    case DB_BONE: horn_on(H_BONE, note, vel, g); break;
    case DB_OOH:
    case DB_AAH: vox_on(0, note, vel, g, what == DB_AAH); break;
    default: drum_hit(what - DB_DRUM, vel); break;
    }
}
float en_dbg_level(void) { return lev; }
#endif
