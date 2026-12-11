/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * POP AMBIENT: ashtonwallen, 2026 (from KANKYO's engine) */
/* The instrument (popamb.h). One compilation unit, -O2. The command queue and the render's shape are AMB-1's (by
 * way of FELT PIANO and KANKYO). */
#include "popamb.h"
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
    {"Tempo", 50, 130, 104},  {"Density", 0, 100, 50}, {"Tone", 0, 100, 45},     {"Room", 0, 100, 55},
    {"Blur", 0, 100, 50},     {"Wow", 0, 100, 40},     {"Echo", 0, 100, 35},     {"Change", 0, 100, 40},
    {"Width", 0, 100, 60},    {"Length", 0, 4, 2},     {"Keys", 0, I_N - 1, 0},
    {"Loops", MIX_OFF, 6, 0}, {"Chords", MIX_OFF, 6, 0}, {"Pulse", MIX_OFF, 6, 0}, {"Haze", MIX_OFF, 6, 0},
};
const en_param_t *en_param_info(int i) { return (i >= 0 && i < P_NPARAMS) ? &PARAMS[i] : &PARAMS[0]; }
static const uint8_t LEN_MIN[5] = {3, 4, 6, 8, 12};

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

static const char *const INST_NAME[I_N] = {"Strings", "Horns", "Guitar", "Choir", "Piano"};
const char *en_inst_name(int i) { return INST_NAME[(unsigned)i < I_N ? i : 0]; }
static const char *const SEC_NAME[SEC_N] = {"intro", "build", "rise", "full", "break", "return", "fade"};
const char *en_section_name(int s) { return SEC_NAME[(unsigned)s < SEC_N ? s : 0]; }

void en_param_text(int i, int v, char *buf)
{
    if (i == P_LENGTH)
        put_s(put_u(buf, LEN_MIN[v < 0 ? 0 : v > 4 ? 4 : v]), " min");
    else if (i == P_KEYS)
        put_s(buf, en_inst_name(v));
    else if (i >= P_LOOPS && i <= P_HAZE) {
        if (v <= MIX_OFF)
            put_s(buf, "Off");
        else if (v > 0)
            put_s(put_u(put_s(buf, "+"), (uint32_t)v), " dB");
        else if (v == 0)
            put_s(buf, "0 dB");
        else
            put_s(put_u(put_s(buf, "-"), (uint32_t)-v), " dB");
    } else
        put_u(buf, (uint32_t)(v < 0 ? 0 : v));
}
float en_mix_gain(int v) { return v <= MIX_OFF ? 0.0f : fm_db2lin((float)v); }

/* -------------------------------------------------------------- modes --- */
enum { M_ION, M_AEO, M_DOR, M_NM };
static const char *const MODE_NAME[M_NM] = {"major", "minor", "Dorian"};
const char *en_mode_name(int m) { return MODE_NAME[(unsigned)m < M_NM ? m : 0]; }

/* ------------------------------------------------------- progressions --- */
/* a piece's harmony: up to six chords, each some bars (times the style's pace), over a bass line that walks slowly
 * down or up, and one pentatonic that sits on all of them (no note of it a semitone above a chord's note or its
 * bass unless it is one: the tests check). Chords: root and bass (semitones above the tonic), their notes (root
 * first, then third, fifth, seventh, ninth) */
typedef struct {
    int8_t root, bass;
    uint8_t n;
    int8_t pc[5];
} chd_t;
typedef struct {
    uint8_t mode, n;
    chd_t ch[6];
    uint8_t bars[6];
    int8_t pent[5];
} fld_t;
enum { F_FALL, F_RISE, F_SUS, F_REL, F_MFALL, F_MRISE, F_DOR, F_HOLD, NFIELD };
#define FB(f) (1u << (f))
static const fld_t FIELDS[NFIELD] = {
    /* the falling line: Imaj9, I/7, vi7, vi7/5, IVmaj9, V sus4 */
    {M_ION, 6, {{0, 0, 5, {0, 4, 7, 11, 14}}, {0, 11, 4, {0, 4, 7, 11}}, {9, 9, 4, {9, 12, 16, 19}},
                {9, 7, 4, {9, 12, 16, 19}}, {5, 5, 5, {5, 9, 12, 16, 19}}, {7, 7, 3, {7, 12, 14}}},
     {2, 2, 2, 2, 4, 4}, {0, 2, 4, 7, 9}},
    /* the rising line: Iadd9, ii9, I/3, IVmaj7, V sus4, vi7 */
    {M_ION, 6, {{0, 0, 4, {0, 4, 7, 14}}, {2, 2, 5, {2, 5, 9, 12, 16}}, {0, 4, 3, {0, 4, 7}},
                {5, 5, 4, {5, 9, 12, 16}}, {7, 7, 3, {7, 12, 14}}, {9, 9, 4, {9, 12, 16, 19}}},
     {2, 2, 2, 2, 2, 2}, {0, 2, 4, 7, 9}},
    /* suspended, on a pedal: Iadd9, IVmaj9 over the tonic */
    {M_ION, 2, {{0, 0, 4, {0, 4, 7, 14}}, {5, 0, 5, {5, 9, 12, 16, 19}}}, {4, 4}, {0, 2, 4, 7, 9}},
    /* the sentimental four: vi7, IVmaj7, Iadd9, V sus4 */
    {M_ION, 4, {{9, 9, 4, {9, 12, 16, 19}}, {5, 5, 4, {5, 9, 12, 16}}, {0, 0, 4, {0, 4, 7, 14}},
                {7, 7, 3, {7, 12, 14}}}, {2, 2, 2, 2}, {0, 2, 4, 7, 9}},
    /* minor, falling: im9, bVII sus2, bVImaj7, ivm7, bIIImaj7 */
    {M_AEO, 5, {{0, 0, 5, {0, 3, 7, 10, 14}}, {10, 10, 3, {10, 12, 17}}, {8, 8, 4, {8, 12, 15, 19}},
                {5, 5, 4, {5, 8, 12, 15}}, {3, 3, 4, {3, 7, 10, 14}}}, {4, 2, 2, 4, 4}, {0, 3, 5, 7, 10}},
    /* minor, rising: im9, bIIImaj7, ivm9, bVImaj7, bVII sus2 */
    {M_AEO, 5, {{0, 0, 5, {0, 3, 7, 10, 14}}, {3, 3, 4, {3, 7, 10, 14}}, {5, 5, 5, {5, 8, 12, 15, 19}},
                {8, 8, 4, {8, 12, 15, 19}}, {10, 10, 3, {10, 12, 17}}}, {4, 2, 2, 4, 4}, {0, 3, 5, 7, 10}},
    /* Dorian: im9, im9 over its seventh, IV9 */
    {M_DOR, 3, {{0, 0, 5, {0, 3, 7, 10, 14}}, {0, 10, 5, {0, 3, 7, 10, 14}}, {5, 5, 5, {5, 9, 12, 15, 19}}},
     {2, 2, 4}, {0, 2, 3, 7, 9}},
    /* held: Imaj9, then the same over the sixth */
    {M_ION, 2, {{0, 0, 5, {0, 4, 7, 11, 14}}, {9, 9, 5, {0, 4, 7, 11, 14}}}, {4, 4}, {0, 2, 4, 7, 9}},
};

/* ------------------------------------------------------------- styles --- */
/* the user's nine (Tempo Density Tone Room, Blur Wow Echo Change, Width) and the style's own: its progressions (bit
 * F_*), the loops' instruments (A the main loop, B its counter, C the high one; I_N: none), the bed (1 warm, 2
 * hollow), the drums (0 none, 1 kick, 2 and hats, 3 and a shaker), the harmony's pace (1 as written, 2 slower), the
 * register (-1 low, 0, 1 high) */
typedef struct {
    const char *name;
    int8_t v[P_NSTYLE];
    uint16_t fields;
    uint8_t ia, ib, ic, pad, pulse, hr;
    int8_t reg;
} style_t;
static const style_t STYLES[EN_NSTYLES] = {
    /*                   Tem Den Ton Roo  Blu Wow Ech Chg  Wid */
    {"Paternoster",    {104, 50, 45, 55, 50, 40, 35, 40, 60}, FB(F_FALL) | FB(F_REL) | FB(F_RISE), I_STR, I_GTR, I_CHOIR,
     1, 1, 1, 0},
    {"Lambswool",      {72, 45, 35, 75, 70, 45, 30, 35, 70}, FB(F_MRISE) | FB(F_MFALL), I_CHOIR, I_STR, I_N, 2, 0, 1,
     0},
    {"Brass Mittens",  {96, 55, 45, 55, 45, 35, 35, 40, 60}, FB(F_SUS) | FB(F_FALL) | FB(F_HOLD), I_HORN, I_STR, I_CHOIR,
     1, 2, 1, -1},
    {"Pantograph",     {118, 60, 55, 45, 30, 25, 45, 45, 65}, FB(F_DOR) | FB(F_MRISE) | FB(F_REL), I_GTR, I_HORN, I_STR,
     2, 3, 1, 0},
    {"Darkroom Red",   {64, 40, 30, 65, 65, 70, 40, 30, 60}, FB(F_MFALL) | FB(F_REL), I_PIANO, I_STR, I_N, 1, 0, 1, 0},
    {"Heated Tiles",   {108, 55, 50, 60, 55, 40, 35, 40, 65}, FB(F_REL) | FB(F_FALL), I_STR, I_CHOIR, I_PIANO, 1, 2,
     1, 0},
    {"Coin Locker",    {122, 55, 50, 45, 35, 30, 40, 45, 60}, FB(F_DOR) | FB(F_MFALL), I_HORN, I_GTR, I_N, 2, 2, 1, 0},
    {"Overexposed",    {56, 35, 40, 85, 80, 40, 25, 30, 75}, FB(F_HOLD) | FB(F_SUS), I_STR, I_CHOIR, I_STR, 1, 0, 2,
     0},
    {"Linden Pollen",  {92, 50, 55, 55, 50, 35, 40, 40, 60}, FB(F_RISE) | FB(F_SUS), I_PIANO, I_STR, I_CHOIR, 1, 1, 1,
     1},
    {"Storage Heater", {100, 50, 35, 60, 60, 65, 35, 35, 60}, FB(F_MFALL) | FB(F_MRISE), I_CHOIR, I_GTR, I_STR, 2, 2, 1,
     0},
    {"Lost Property",  {70, 45, 40, 70, 60, 45, 35, 35, 65}, FB(F_MRISE) | FB(F_DOR), I_HORN, I_STR, I_CHOIR, 2, 0, 1,
     -1},
    {"Kettle Steam",   {114, 60, 60, 50, 40, 30, 45, 45, 65}, FB(F_SUS) | FB(F_RISE) | FB(F_REL), I_GTR, I_PIANO,
     I_CHOIR, 1, 3, 1, 0},
    {"Slow Shutter",   {100, 70, 50, 65, 55, 45, 35, 40, 70}, FB(F_FALL) | FB(F_HOLD) | FB(F_MRISE), I_STR, I_HORN,
     I_CHOIR, 1, 1, 2, 0},
};
static const style_t *sty(int i) { return &STYLES[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return sty(i)->name; }
int en_style_pulse(int i) { return sty(i)->pulse; }
void en_style_recipe(int i, int16_t *par)
{
    int k;
    for (k = 0; k < P_NSTYLE; k++)
        par[k] = sty(i)->v[k];
}

/* ---------------------------------------------------- curated material --- */
/* a loop: one bar or two (L ticks, 12 a beat), notes as pentatonic steps (5 an octave above the loop's tonic),
 * onsets and lengths in ticks, and the order they join in (0 first: a loop gains its notes in this order and loses
 * them the other way round) */
typedef struct {
    uint8_t L, n;
    int8_t d[8];
    uint8_t at[8], len[8], ord[8];
} lpat_t;
/* plucked (guitar, piano): syncopated figures, rests between */
static const lpat_t PLK[] = {
    {48, 6, {2, 4, 5, 4, 2, 1}, {0, 9, 18, 24, 36, 42}, {10, 8, 6, 14, 9, 6}, {0, 3, 4, 1, 2, 5}},
    {96, 7, {4, 2, 4, 5, 4, 2, 1}, {0, 12, 24, 36, 48, 60, 72}, {14, 10, 10, 20, 14, 10, 22}, {0, 3, 5, 2, 1, 4, 6}},
    {48, 4, {4, 4, 5, 4}, {0, 18, 36, 42}, {12, 12, 6, 6}, {0, 2, 1, 3}},
    {96, 6, {0, 2, 4, 5, 4, 2}, {0, 6, 12, 24, 48, 54}, {12, 12, 12, 20, 12, 30}, {0, 4, 2, 1, 3, 5}},
    {48, 4, {4, 2, 4, 5}, {6, 18, 30, 42}, {8, 8, 8, 8}, {0, 1, 2, 3}},
    {96, 6, {5, 4, 2, 4, 5, 7}, {0, 12, 24, 60, 69, 78}, {12, 12, 24, 9, 9, 18}, {0, 2, 1, 3, 4, 5}},
    {96, 4, {2, 4, 3, 1}, {0, 24, 48, 84}, {24, 24, 36, 12}, {0, 2, 1, 3}},
    {48, 6, {4, 4, 2, 5, 4, 7}, {0, 3, 12, 24, 27, 36}, {5, 5, 10, 5, 5, 10}, {0, 4, 1, 2, 5, 3}},
};
/* swelled (strings, horns, choir): phrases of a sampled section in two voices: sighs over a line, a drone under a
 * rising line, stabs, offbeat swells, a held dyad under a falling line */
static const lpat_t SWL[] = {
    {96, 5, {4, 3, 7, 6, 5}, {0, 48, 0, 24, 48}, {44, 44, 22, 22, 44}, {0, 1, 2, 3, 4}},
    {96, 4, {0, 2, 3, 4}, {0, 0, 24, 48}, {90, 22, 22, 44}, {3, 0, 2, 1}},
    {48, 4, {4, 2, 5, 2}, {0, 0, 24, 24}, {20, 20, 20, 20}, {0, 2, 1, 3}},
    {48, 4, {2, 4, 2, 5}, {6, 6, 30, 30}, {14, 14, 14, 14}, {0, 2, 1, 3}},
    {96, 4, {5, 4, 2, 7}, {0, 24, 48, 48}, {22, 22, 46, 46}, {1, 2, 0, 3}},
    {96, 5, {4, 2, 7, 6, 5}, {0, 0, 24, 48, 72}, {90, 90, 20, 20, 20}, {0, 3, 1, 2, 4}},
    {96, 3, {2, 4, 3}, {0, 48, 72}, {40, 22, 20}, {0, 1, 2}},
    {96, 4, {0, 4, 1, 3}, {0, 0, 48, 48}, {44, 44, 44, 44}, {0, 1, 2, 3}},
};
/* the high loop (C): a note or two, long, two bars */
static const lpat_t HIGH[] = {
    {96, 1, {9}, {0}, {60}, {0}},
    {96, 2, {7, 9}, {0, 48}, {40, 44}, {0, 1}},
    {96, 1, {10}, {24}, {60}, {0}},
    {96, 2, {8, 7}, {0, 48}, {36, 44}, {0, 1}},
};
static int plucked(int inst) { return inst == I_GTR || inst == I_PIANO; }

/* -------------------------------------------------------------- titles --- */
static const char *const T_ADJ[] = {"warm", "slow", "small", "pale", "distant", "soft", "faint", "folded", "half",
                                    "sleepy", "borrowed", "heavy", "careful", "amber", "woollen", "patient",
                                    "second", "last", "quiet", "kind", "blurred", "gentle", "low", "rose"};
static const char *const T_NOUN[] = {"stairwells", "balconies", "tramlines", "sleeves", "postcards", "courtyards",
                                     "platforms", "letters", "curtains", "bridges", "kiosks", "windows", "scarves",
                                     "headlamps", "pavements", "tickets", "ferries", "parks", "lifts", "hallways",
                                     "overpasses", "allotments", "cinemas", "rooftops", "mornings", "photographs"};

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

void en_title(uint32_t seed, char *b)
{
    uint32_t h = en_track_rand(seed, 77u);
    const char *a = T_ADJ[h % (uint32_t)NA(T_ADJ)], *n = T_NOUN[(h >> 8) % (uint32_t)NA(T_NOUN)];
    const char *n2 = T_NOUN[(h >> 13) % (uint32_t)NA(T_NOUN)];
    if (n2 == n)
        n2 = T_NOUN[((h >> 13) + 5u) % (uint32_t)NA(T_NOUN)];
    uint32_t form = (h >> 20) % 6u, la = 0, ln = 0, ln2 = 0;
    while (a[la])
        la++;
    while (n[ln])
        ln++;
    while (n2[ln2])
        ln2++;
    if ((form == 2u && la + ln > 16u) || (form == 4u && la + ln > 18u) || (form == 1u && ln + ln2 > 22u))
        form = 5u;                               /* the long ones plainer: every title fits the screen (27 at most) */
    switch (form) {
    case 0: put_s(put_s(b, "for "), n); break;
    case 1: put_s(put_s(put_s(b, n), " and "), n2); break;
    case 2: put_s(put_s(put_s(put_s(b, a), " "), n), " (reprise)"); break;
    case 3: put_s(put_s(b, "the "), n); break;
    case 4: put_s(put_s(put_s(put_s(b, "all the "), a), " "), n); break;
    default: put_s(put_s(put_s(b, a), " "), n); break;
    }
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
volatile uint8_t en_playing, en_phase, en_repeat_on, en_key, en_mode, en_bpm = 104, en_section, en_pulse, en_has_pulse;
volatile uint32_t en_track_no, en_track_seed, en_seed_base = 0x504F5041u, en_track_ms, en_track_len_ms;
volatile uint16_t en_chord_pcs;
volatile uint8_t en_chord_root, en_bass_pc, en_voices;
volatile uint8_t en_src_inst[EN_NSRC], en_src_live, en_src_count[3];
volatile uint32_t en_kick_w, en_kick_ms;
volatile float en_bloom, en_vu_l, en_vu_r;
volatile uint32_t en_now_ms, en_notes_played, en_tracks_played;
volatile en_logn_t EN_LOG[EN_NLOG];
volatile uint32_t en_log_w;
#ifdef EN_HOST
void (*en_dbg_note)(int bar, int tick, int note, float vel, int role, int dur_ticks);
void (*en_dbg_chord)(int bar, int tick, int root_pc, uint16_t pcs);
void (*en_dbg_drum)(int bar, int tick, int kind, float vel);
void (*en_dbg_section)(int bar, int sec, int pulse);
int en_dbg_nfields(void) { return NFIELD; }
int en_dbg_field(int i, uint16_t *chords, int *nch, uint16_t *pent)
{
    const fld_t *f = &FIELDS[i % NFIELD];
    int k, j;
    *nch = f->n;
    for (k = 0; k < f->n; k++) {
        chords[k] = (uint16_t)(1u << (f->ch[k].bass % 12));
        for (j = 0; j < f->ch[k].n; j++)
            chords[k] |= (uint16_t)(1u << (f->ch[k].pc[j] % 12));
    }
    *pent = 0;
    for (j = 0; j < 5; j++)
        *pent |= (uint16_t)(1u << (f->pent[j] % 12));
    return f->mode;
}
#endif

static int16_t par[P_NPARAMS];
static int style_i;
static uint32_t rng = 0x9E3779B9u, nrng = 0x2545F491u, trng = 1u, frng = 0x6C8E9CF5u;
static uint32_t ms_rem, pstart;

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
static float rnd(void) { return (float)(xs(&frng) >> 8) * (1.0f / 16777216.0f); }      /* the space's own */
static inline float noise(void) { return (float)(int32_t)xs(&nrng) * (1.0f / 2147483648.0f); }
static float pf(int p) { return (float)par[p] * 0.01f; }

#define SN 1024
static float SINT[SN + 1];
static float WSAW[SN + 1] EN_POOL, WSAWH[SN + 1] EN_POOL, WHOL[SN + 1] EN_POOL;   /* a soft saw (and one with fewer
                                                                                   * partials, for high notes), a
                                                                                   * hollow (odd) one */
static inline __attribute__((always_inline)) float tbl(const float *T, float ph)
{
    float x = (ph + 8.0f) * (float)SN;
    int32_t i = (int32_t)x;
    float f = x - (float)i;
    i &= SN - 1;
    return T[i] + (T[i + 1] - T[i]) * f;
}
#define sn(ph) tbl(SINT, (ph))
static inline float wrap1(float p) { return p >= 1.0f ? p - 1.0f : p; }
static inline float mtof(float n) { return 440.0f * fm_exp2f((n - 69.0f) * (1.0f / 12.0f)); }
static inline float tau(float sec) { return fm_expf(-1.0f / (sec * EN_SR)); }
static inline float onepole(float fc) { return 1.0f - fm_expf(-FM_TWO_PI * fc / EN_SR); }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static int in_rng(int pcl, int lo) { return lo + ((pcl - lo) % 12 + 12) % 12; }   /* a pitch class in lo .. lo+11 */

/* ------------------------------------------------------------- voices --- */
/* a loop's note. Strings: three soft saws a few cents apart through a two-pole low-pass, swelling in (the envelope
 * squared: a slow start). Horns: two saws through a low-pass that opens with the swell, a small scoop up to the
 * pitch. Choir: two hollow waves with vibrato, into the formants (a bus per part). Guitar: four modes and a noise
 * pick. Piano: a soft FM tine with two modes. The envelope: one pole to its target (the attack, the release) */
#define NV 14
#define NM 4
#define BLK 256
typedef struct {
    float y1[NM], y2[NM], c[NM], r2[NM], lvl[NM], rb[NM];
    float ph[3], inc[3];
    float ix, ix_d, ix_f, amp, amp_d;
    float lp1, lp2, fk0, fk1, scoop, scoop_d;
    const float *T;                              /* its wave (strings, horns) */
    float vph, vdep, vtar;
    float blp, bhp, chiff;
    float env, env_t, env_k, rel_k, gl, gr;
    int32_t gate;                                /* samples the note is held; < 0 held by the player; 0 let go */
    uint32_t age, cnt;
    uint8_t on, nm, inst, part, note, damped, player;
} v_t;
static v_t vv[NV];
static uint32_t v_clock;
static float vb[BLK];
static const float IGAIN[I_N] = {0.085f, 0.09f, 0.3f, 0.2f, 0.2f};   /* the instruments' levels */
static const uint8_t I_LO[I_N] = {50, 46, 47, 52, 45}, I_HI[I_N] = {88, 77, 84, 81, 91};

static void damp(v_t *v, float k)
{
    v->env_t = 0.0f;
    v->env_k = k;
    v->damped = 1;
}
static void add_mode(v_t *v, float fn, float amp, float t60)
{
    float r, w, s;
    int m = v->nm;
    if (m >= NM || fn > 9500.0f || amp < 1e-5f)
        return;
    r = fm_expf(-6.9078f / (t60 * EN_SR));
    w = FM_TWO_PI * fn / EN_SR;
    s = fm_sinf(w * 0.5f);
    v->c[m] = 2.0f * r * (1.0f - 2.0f * s * s);
    v->r2[m] = r * r;
    v->y1[m] = amp * fm_sinf(w);
    v->y2[m] = 0.0f;
    v->lvl[m] = amp;
    v->rb[m] = fm_expf(-6.9078f * (float)BLK / (t60 * EN_SR));
    v->nm = (uint8_t)(m + 1);
}
static float lin_k(float fc) { return fm_minf(FM_TWO_PI * fc / EN_SR, 0.95f); }   /* a one-pole's step, roughly */

static void key_on(int note, float vel, int32_t gate, int inst, int part, int src, float pan)
{
    v_t *v = 0;
    int i;
    float f0, tone = pf(P_TONE), blur = pf(P_BLUR), h, a, life = 1.0f, lowest = 1e9f, w = pf(P_WIDTH);
    if ((unsigned)inst >= I_N)
        inst = I_STR;
    while (note < I_LO[inst])
        note += 12;
    while (note > I_HI[inst])
        note -= 12;
    vel = fm_clampf(vel, 0.02f, 1.0f);
    for (i = 0; i < NV; i++)                     /* the same note again: the old one let go, quickly */
        if (vv[i].on && vv[i].note == note && vv[i].inst == inst && !vv[i].damped)
            damp(&vv[i], 1.0f - tau(plucked(inst) ? 0.03f : 0.12f));
    for (i = 0; i < NV; i++)
        if (!vv[i].on) {
            v = &vv[i];
            break;
        }
    if (!v)                                      /* else the quietest (let go ones first) */
        for (i = 0; i < NV; i++) {
            float l = (vv[i].nm ? vv[i].lvl[0] : 1.0f) * vv[i].env * (vv[i].gate == 0 ? 0.4f : 1.0f) *
                      (vv[i].player ? 4.0f : 1.0f);
            if (l < lowest) {
                lowest = l;
                v = &vv[i];
            }
        }
    f0 = mtof((float)note);
    h = 0.3f + 0.7f * tone * (0.4f + 0.6f * vel);
    a = 0.1f + 0.9f * fm_powf(vel, 1.4f);
    v->nm = 0;
    v->amp = a;
    v->amp_d = 1.0f;
    v->ix = v->ix_f = 0.0f;
    v->ix_d = 1.0f;
    v->chiff = 0.0f;
    v->blp = v->bhp = 0.0f;
    v->lp1 = v->lp2 = 0.0f;
    v->scoop = 0.0f;
    v->scoop_d = 1.0f;
    v->vdep = 0.0f;
    v->vtar = 0.0f;
    v->vph = frand();
    v->T = f0 < 640.0f ? WSAW : WSAWH;
    v->env = 0.0f;
    v->env_t = 1.0f;
    v->rel_k = 0.0f;
    for (i = 0; i < 3; i++) {
        v->ph[i] = frand();
        v->inc[i] = f0 / EN_SR;
    }
    switch (inst) {
    case I_STR: {
        float fc = fm_clampf(f0 * (4.5f + 11.0f * tone * (0.6f + 0.4f * en_bloom)), 1100.0f, 10000.0f);
        v->inc[0] *= 0.9963f;                    /* -6.5 cents, +7 */
        v->inc[2] *= 1.0041f;
        v->fk0 = lin_k(fc);
        v->env_k = 1.0f - tau(0.22f + 0.55f * blur);
        v->rel_k = 1.0f - tau(0.7f + 0.6f * blur);
        v->vtar = 0.0022f;
        life = 2.0f;
        break;
    }
    case I_HORN:
        v->inc[0] *= 0.9977f;
        v->inc[1] *= 1.0023f;
        v->fk0 = lin_k(f0 * 1.1f);               /* closed; opening with the swell */
        v->fk1 = lin_k(f0 * (2.0f + 5.0f * tone * vel)) - v->fk0;
        v->scoop = -0.012f;                      /* a fifth of a semitone below, rising */
        v->scoop_d = fm_expf(-1.0f / (0.07f * EN_SR / (float)BLK));
        v->env_k = 1.0f - tau(0.1f + 0.3f * blur);
        v->rel_k = 1.0f - tau(0.35f + 0.3f * blur);
        v->vtar = 0.0016f;
        life = 1.5f;
        break;
    case I_CHOIR:
        v->inc[0] *= 0.9954f;
        v->inc[1] *= 1.0046f;
        v->env_k = 1.0f - tau(0.3f + 0.6f * blur);
        v->rel_k = 1.0f - tau(0.9f + 0.6f * blur);
        v->vtar = 0.0045f;
        life = 2.0f;
        break;
    case I_GTR: {
        float t1 = fm_clampf(2.6f * fm_exp2f(-((float)note - 52.0f) * (1.0f / 24.0f)), 0.8f, 3.2f);
        add_mode(v, f0, a, t1);
        add_mode(v, f0 * 2.001f, a * 0.6f * h, t1 * 0.6f);
        add_mode(v, f0 * 3.003f, a * 0.4f * h, t1 * 0.35f);
        add_mode(v, f0 * 4.008f, a * 0.3f * h, t1 * 0.2f);
        v->chiff = 0.35f * a * (0.4f + tone);
        v->env_k = 1.0f - tau(0.0015f);
        v->rel_k = 1.0f - tau(0.25f);
        life = t1;
        break;
    }
    default: {                                   /* the piano: a soft tine */
        float t1 = fm_clampf(6.0f * fm_exp2f(-((float)note - 57.0f) * (1.0f / 20.0f)), 1.4f, 8.0f);
        v->ix = (0.06f + 0.18f * tone) * (0.35f + 0.65f * vel);
        v->ix_f = 0.025f + 0.03f * tone;
        v->ix_d = tau(0.25f);
        v->amp_d = fm_expf(-6.9078f / (t1 * EN_SR));
        add_mode(v, f0 * 2.0f, a * (0.06f + 0.1f * tone) * vel, t1 * 0.3f);
        add_mode(v, f0 * 3.0f, a * (0.03f + 0.06f * tone) * vel, t1 * 0.15f);
        add_mode(v, f0 * 7.0f, a * (0.015f + 0.04f * tone) * vel, 0.09f);   /* the tine's ping */
        v->env_k = 1.0f - tau(0.003f);
        v->rel_k = 1.0f - tau(0.4f);
        life = t1;
        break;
    }
    }
    pan = fm_clampf(pan, -1.0f, 1.0f) * w;
    v->gl = IGAIN[inst] * (1.0f - 0.8f * pan);
    v->gr = IGAIN[inst] * (1.0f + 0.8f * pan);
    v->gate = gate;
    v->note = (uint8_t)note;
    v->inst = (uint8_t)inst;
    v->part = (uint8_t)part;
    v->on = 1;
    v->player = (uint8_t)(src == SRC_KEYS);
    v->damped = 0;
    v->age = v_clock++;
    v->cnt = 0;
    {                                            /* the note into the screen's log */
        volatile en_logn_t *l = &EN_LOG[en_log_w % EN_NLOG];
        float ms = plucked(inst) ? life * 400.0f : (gate > 0 ? (float)gate * (1000.0f / EN_SR) : 2000.0f) + 600.0f;
        l->on = en_now_ms ? en_now_ms : 1u;
        l->tau = (uint16_t)fm_minf(ms, 60000.0f);
        l->note = (uint8_t)note;
        l->vel = (uint8_t)(vel * 127.0f);
        l->inst = (uint8_t)inst;
        l->src = (uint8_t)src;
        BARRIER();
        en_log_w = en_log_w + 1u;
    }
    en_notes_played++;
}
static void key_up(v_t *v)
{
    v->gate = 0;
    if (v->rel_k > 0.0f && !v->damped)
        damp(v, v->rel_k);
}
static void key_off_player(int note)
{
    int i;
    for (i = 0; i < NV; i++)
        if (vv[i].on && vv[i].player && vv[i].gate < 0 && (vv[i].note % 12) == (note % 12))
            key_up(&vv[i]);
}

/* --------------------------------------------------------------- pads --- */
/* the bed: a pad note is two soft saws (or hollow waves) a few cents apart, one to each side, swelling in and out
 * (the envelope squared); the bass: a sine with a little of its octave. The pads go through a gentle low-pass that
 * breathes */
#define NPV 10
typedef struct {
    float p1, p2, i1, i2, env, env_t, env_k, lv;
    uint8_t on, note, bass;
} pd_t;
static pd_t pdv[NPV];
static int pad_type;                             /* the piece's: 1 warm, 2 hollow */
static float pf_l[2], pf_b[2], pf_ph;            /* the filter (left, right), its breathing */

static void pad_on(int note, int bass, float lv, float att)
{
    pd_t *p = 0;
    int i;
    float best = 1e9f, inc = mtof((float)note) / EN_SR;
    for (i = 0; i < NPV; i++)
        if (!pdv[i].on) {
            p = &pdv[i];
            break;
        }
    if (!p)
        for (i = 0; i < NPV; i++)
            if (pdv[i].env_t == 0.0f && pdv[i].env < best) {
                best = pdv[i].env;
                p = &pdv[i];
            }
    if (!p)
        return;
    p->on = 1;
    p->note = (uint8_t)note;
    p->bass = (uint8_t)bass;
    p->i1 = inc * (bass ? 1.0f : 1.0035f);
    p->i2 = inc * (bass ? 2.0f : 0.9965f);
    p->p1 = frand();
    p->p2 = frand();
    p->env = 0.0f;
    p->env_t = 1.0f;
    p->env_k = 1.0f - tau(att);
    p->lv = lv;
}
static void pad_off(pd_t *p, float rel)
{
    float k = 1.0f - tau(rel);
    if (!p->on || (p->env_t == 0.0f && p->env_k >= k))   /* (letting go already, as fast or faster) */
        return;
    p->env_t = 0.0f;
    p->env_k = k;
}
static void pads_release(float rel)
{
    int i;
    for (i = 0; i < NPV; i++)
        pad_off(&pdv[i], rel);
}
/* a new chord: notes kept that stay, the others let go, the new ones in; the bass the same way */
static void pad_chord(const int8_t *vc, int n, int bass)
{
    int i, k;
    float att = 1.4f + 1.4f * pf(P_BLUR);
    for (i = 0; i < NPV; i++) {
        pd_t *p = &pdv[i];
        int keep = 0;
        if (!p->on || p->env_t == 0.0f)
            continue;
        if (p->bass)
            keep = p->note == bass;
        else
            for (k = 0; k < n; k++)
                keep |= p->note == vc[k];
        if (!keep)
            pad_off(p, p->bass ? 0.6f : 1.6f);
    }
    for (k = -1; k < n; k++) {
        int note = k < 0 ? bass : vc[k], have = 0;
        if (note <= 0)
            continue;
        for (i = 0; i < NPV; i++)
            have |= pdv[i].on && pdv[i].env_t > 0.0f && pdv[i].note == note && pdv[i].bass == (k < 0);
        if (!have) {
            if (k < 0)
                pad_on(note, 1, 1.0f, 0.35f);
            else
                pad_on(note, 0, 1.0f, att);
        }
    }
}

/* -------------------------------------------------------------- spaces --- */
/* the room: four delay lines, a Householder mix, damped; three diffusers before (FELT PIANO's) */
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
/* the tape: a short line each side, read swaying (wow, flutter) */
#define TP_N 1024
static float tp_bl[TP_N] EN_POOL, tp_br[TP_N] EN_POOL;
static int tp_w;
static float tp_d, wow_ph, wow_rate = 0.45f, wow_rt = 0.45f, flut_ph;
/* the smear: the loops' last 0.74 s (16-bit), read by three overlapping grains */
#define GR_N 32768
#define NGR 3
static int16_t gr_buf[GR_N] EN_POOL;
static int gr_w;
static struct {
    float pos, rate, wph, winc, pl, pr;
} gr[NGR];
/* the echo: ping-pong, 16-bit, up to 0.74 s */
#define EC_N 32768
static int16_t ec_bl[EC_N] EN_POOL, ec_br[EC_N] EN_POOL;
static int ec_w;
static float ec_lpl, ec_lpr, ec_len = 20000.0f, ec_len_t = 20000.0f;

/* -------------------------------------------------------- the sequence --- */
#define NEV 128
enum { E_KEY, E_CHORD, E_DRUM };
typedef struct {
    int32_t wait, gate;
    float vel, pan;
    uint16_t pcs;
    uint8_t type, note, used, root, inst, part, src, nvc;
    int8_t vc[5];                                /* a chord's pad voicing (and its bass last) */
} ev_t;
static ev_t evq[NEV];
static int ev_n;

#define TPB 12                                   /* ticks a beat */
#define TBAR 48                                  /* ticks a bar (four beats) */
static int cur_bar;                              /* (the tests' ear) */
static ev_t *sched(int type, int32_t wait)
{
    int i;
    for (i = 0; i < NEV; i++)
        if (!evq[i].used) {
            evq[i].used = 1;
            evq[i].type = (uint8_t)type;
            evq[i].wait = wait < 0 ? 0 : wait;
            ev_n++;
            return &evq[i];
        }
    return 0;
}

/* ------------------------------------------------------------ the piece --- */
#define NLOOP 3
#define NSEC 10
typedef struct {
    int8_t d[8], d0[8];                          /* the steps now, and as first stated */
    uint8_t n, L, at[8], len[8], ord[8];
    uint8_t inst, src, k;                        /* how many of its notes sound now (those with ord < k) */
    int base;                                    /* its tonic (MIDI) */
    float vel, pan, amp;                         /* amp: swelling in when it enters */
    int reps;
} loop_t;
static struct {
    int fi, mode, hr, pulse;
    const fld_t *f;
    int pent[5];
    uint8_t stable;                              /* the pentatonic's steps in the tonic triad (bit) */
    float spt;                                   /* samples a tick */
    int bar, nbars, coda;
    int cyc;                                     /* bars of a turn through the chords */
    int chi;                                     /* the chord sounding (index) */
    int lh[5], nlh;                              /* the pads' last voicing (voice leading) */
    int8_t vc[4];
    int nvc, bass;
    int nsec, sec_at[NSEC];
    uint8_t sec_kind[NSEC], sec_pulse[NSEC], sec_k[NSEC][NLOOP];
    loop_t lp[NLOOP];
    int nloop;
    float hum_ms, kick_amp;
} pc;

static int scale_note(int d, int base)           /* a pentatonic step: the note */
{
    int o = d >= 0 ? d / 5 : -((-d + 4) / 5), i = d - 5 * o;
    return base + pc.pent[i] + 12 * o;
}
static int stable_near(int d)                    /* the nearest step in the tonic triad */
{
    int k;
    for (k = 0; k < 5; k++) {
        int a = d - k, b = d + k, ia = ((a % 5) + 5) % 5, ib = ((b % 5) + 5) % 5;
        if (pc.stable >> ia & 1u)
            return a;
        if (pc.stable >> ib & 1u)
            return b;
    }
    return d;
}

static int32_t at_tick(float t) { return (int32_t)(t * pc.spt); }
static int32_t hum(void) { return (int32_t)((frand() * 2.0f - 1.0f) * pc.hum_ms * 44.1f); }

static void note_at(float tick, int note, float vel, float len_ticks, int inst, int part, int src, float pan)
{
    ev_t *e;
    int32_t g = at_tick(len_ticks);
#ifdef EN_HOST
    if (en_dbg_note)
        en_dbg_note(cur_bar, (int)tick, note, vel, src * 16 + inst, (int)len_ticks);
#endif
    e = sched(E_KEY, at_tick(tick) + (tick > 0.5f ? hum() : 0));
    if (!e)
        return;
    e->note = (uint8_t)note;
    e->vel = vel;
    e->gate = g < 600 ? 600 : g;
    e->inst = (uint8_t)inst;
    e->part = (uint8_t)part;
    e->src = (uint8_t)src;
    e->pan = pan;
}
static void drum_at(float tick, int kind, float vel)
{
    ev_t *e;
#ifdef EN_HOST
    if (en_dbg_drum)
        en_dbg_drum(cur_bar, (int)tick, kind, vel);
#endif
    e = sched(E_DRUM, at_tick(tick));
    if (!e)
        return;
    e->note = (uint8_t)kind;
    e->vel = vel;
}

/* voice leading: these pitch classes as a close chord in lo..hi, moving least from the last (FELT PIANO's) */
static void voice_lead(const int *pcs, int n, int lo, int hi, int *out)
{
    int r, j, best = 1 << 30, prevm = 0, tmp[5];
    for (j = 0; j < pc.nlh; j++)
        prevm += pc.lh[j];
    prevm = pc.nlh ? prevm / pc.nlh : (lo + hi) / 2;
    for (r = 0; r < n; r++) {
        int base = lo + ((pcs[r] - lo) % 12 + 12) % 12, oct;
        for (oct = 0; oct < 2; oct++) {
            int d = 0, m = 0;
            tmp[0] = base + 12 * oct;
            for (j = 1; j < n; j++) {
                int x = tmp[j - 1] + ((pcs[(r + j) % n] - tmp[j - 1]) % 12 + 12) % 12;
                if (x == tmp[j - 1])
                    x += 12;
                tmp[j] = x;
            }
            for (j = 0; j < n; j++) {
                int k, e = 99;
                m += tmp[j];
                for (k = 0; k < pc.nlh; k++) {
                    int dd = tmp[j] - pc.lh[k];
                    dd = dd < 0 ? -dd : dd;
                    e = dd < e ? dd : e;
                }
                d += pc.nlh ? e : 0;
            }
            m /= n;
            d += 2 * (m > prevm ? m - prevm : prevm - m) / 3;
            if (tmp[n - 1] > hi)
                d += 30 + 4 * (tmp[n - 1] - hi);
            for (j = 1; j < n; j++)
                if (tmp[j] - tmp[j - 1] == 1)    /* no seconds rubbing in the middle */
                    d += 12;
            if (d < best) {
                best = d;
                for (j = 0; j < n; j++)
                    out[j] = tmp[j];
            }
        }
    }
    for (j = 0; j < n; j++)
        pc.lh[j] = out[j];
    pc.nlh = n;
}

/* the chord for a bar (index into the progression): the cycle from the start; the tonic at the close */
static int chord_for(int b)
{
    int t, k;
    if (b >= pc.coda)
        return 0;
    t = b % pc.cyc;
    for (k = 0; k < pc.f->n; k++) {
        t -= pc.f->bars[k] * pc.hr;
        if (t < 0)
            return k;
    }
    return 0;
}
static uint16_t chord_pcs(int k)
{
    const chd_t *c = &pc.f->ch[k];
    uint16_t m = (uint16_t)(1u << ((en_key + c->bass) % 12));
    int i;
    for (i = 0; i < c->n; i++)
        m |= (uint16_t)(1u << ((en_key + c->pc[i]) % 12));
    return m;
}
/* the chord voiced for the pads: its notes but the bass's (four at most: the fifth goes first); the bass walks to
 * the nearest octave of its next note (so a falling line falls), kept in 31 .. 50 */
static void chord_voice(int k)
{
    const chd_t *c = &pc.f->ch[k];
    int cand[6], rel[6], n = 0, i, out[5], bpc = (en_key + c->bass) % 12, b;
    for (i = 0; i < c->n; i++) {
        int p = (en_key + c->pc[i]) % 12;
        if (p != bpc || c->n < 4) {
            rel[n] = ((c->pc[i] - c->root) % 12 + 12) % 12;
            cand[n++] = p;
        }
    }
    if (n > 4)
        for (i = 0; i < n; i++)
            if (rel[i] == 7) {
                int j;
                for (j = i; j < n - 1; j++)
                    cand[j] = cand[j + 1], rel[j] = rel[j + 1];
                n--;
                break;
            }
    if (n > 4)
        n = 4;
    voice_lead(cand, n, 55, 76, out);
    for (i = 0; i < n; i++)
        pc.vc[i] = (int8_t)out[i];
    pc.nvc = n;
    b = in_rng(bpc, pc.bass ? pc.bass - 6 : 31);   /* (the first low: G1 .. F#2) */
    while (b > 50)
        b -= 12;
    while (b < 31)
        b += 12;
    pc.bass = b;
}
static void chord_event(int k)
{
    ev_t *e;
    int i;
    chord_voice(k);
#ifdef EN_HOST
    if (en_dbg_chord)
        en_dbg_chord(cur_bar, 0, (en_key + pc.f->ch[k].root) % 12, chord_pcs(k));
#endif
    e = sched(E_CHORD, 0);
    if (!e)
        return;
    e->pcs = chord_pcs(k);
    e->root = (uint8_t)((en_key + pc.f->ch[k].root) % 12);
    for (i = 0; i < pc.nvc; i++)
        e->vc[i] = pc.vc[i];
    e->nvc = (uint8_t)pc.nvc;
    e->vc[4] = (int8_t)pc.bass;
}

/* the section a bar is in */
static int sec_of(int b)
{
    int s = 0;
    while (s + 1 < pc.nsec && b >= pc.sec_at[s + 1])
        s++;
    return s;
}

/* ------------------------------------------------------------- loops --- */
static void loop_set(loop_t *l, const lpat_t *m, int inst, int src, int base, float vel, float pan)
{
    int k;
    l->n = m->n;
    l->L = m->L;
    for (k = 0; k < m->n; k++) {
        l->d[k] = l->d0[k] = m->d[k];
        l->at[k] = m->at[k];
        l->len[k] = m->len[k];
        l->ord[k] = m->ord[k];
    }
    l->inst = (uint8_t)inst;
    l->src = (uint8_t)src;
    l->base = base;
    l->vel = vel;
    l->pan = pan;
    l->amp = 0.0f;
    l->k = 0;
    l->reps = 0;
}
/* a repeat begins: now and then one note moves a step (and stays moved a while), now and then all go back */
static void loop_vary(loop_t *l)
{
    float ch = pf(P_CHANGE);
    int k;
    if (l->n < 3 || l->reps < 4)
        return;
    if (trand() < 0.02f + ch * 0.12f) {
        k = tirand(l->n);
        if (l->ord[k] == 0)                      /* (the loop's anchor stays) */
            return;
        l->d[k] = (int8_t)(l->d0[k] + (trand() < 0.5f ? -1 : 1));
    } else if (trand() < 0.1f) {
        for (k = 0; k < l->n; k++)
            l->d[k] = l->d0[k];
    }
}
/* the loops in bar b: each gains a note or loses one every few bars, toward its section's count */
static void loops_bar(int b)
{
    int i, k, s = sec_of(b), every = 4 - (int)(pf(P_CHANGE) * 2.5f);
    uint8_t live = 0;
    if (every < 2)
        every = 2;
    for (i = 0; i < pc.nloop; i++) {
        loop_t *l = &pc.lp[i];
        int tar = b < pc.coda ? pc.sec_k[s][i] : 0, off = (b * TBAR) % l->L;
        if (tar > l->n)
            tar = l->n;
        if (l->k == 0 && tar > 0) {              /* in: a note or two at once, swelling */
            l->k = (uint8_t)(tar < 2 ? tar : 2);
            l->amp = 0.55f;
        } else if (b % every == 0 && l->k != tar)
            l->k = (uint8_t)(l->k + (l->k < tar ? 1 : -1));
        l->amp += (1.0f - l->amp) * 0.12f;
        en_src_count[i] = l->k;
        if (!l->k)
            continue;
        live |= (uint8_t)(1u << l->src);
        if (off == 0) {
            loop_vary(l);
            l->reps++;
        }
        for (k = 0; k < l->n; k++) {
            int at = l->at[k];
            if (l->ord[k] >= l->k || at < off || at >= off + TBAR)
                continue;
            {
                int note = scale_note(l->d[k], l->base);
                float v = l->vel * l->amp * (l->ord[k] == 0 ? 1.0f : 0.88f) * (0.92f + 0.14f * frand());
                note_at((float)(at - off), note, v, (float)l->len[k], l->inst, PT_LOOPS, l->src,
                        l->pan + (plucked(l->inst) ? 0.12f * (float)((k & 1) * 2 - 1) : 0.0f));
            }
        }
    }
    en_src_live = live;
}

/* ------------------------------------------------------------- drums --- */
/* the kick on the beats (the last beats of a bar before the drums change left out: a breath), hats on the
 * offbeats, a shaker on the sixteenths between, a little late */
static void drums_bar(int b)
{
    int s = sec_of(b), p = b < pc.coda ? pc.sec_pulse[s] : 0, nxt, k, last;
    float acc[4] = {1.0f, 0.86f, 0.94f, 0.84f};
    en_pulse = (uint8_t)p;
    if (!p) {
        pc.kick_amp = 0.0f;
        return;
    }
    if (pc.kick_amp < 0.05f)
        pc.kick_amp = 0.5f;                      /* in: softly, then up over a few bars */
    else
        pc.kick_amp += (1.0f - pc.kick_amp) * 0.3f;
    nxt = s + 1 < pc.nsec ? pc.sec_at[s + 1] : pc.coda;
    last = b + 1 == nxt && (s + 1 >= pc.nsec || pc.sec_pulse[s + 1] != p);
    if (pc.sec_kind[s] == SEC_FADE && b >= (pc.sec_at[s] + nxt) / 2)
        p = p > 1 ? 1 : p;                       /* fading: the kick alone, then nothing */
    if (pc.sec_kind[s] == SEC_FADE && b >= nxt - 4)
        return;
    for (k = 0; k < 4; k++) {
        if (last && k >= 2)
            break;
        drum_at((float)(k * TPB), 0, pc.kick_amp * acc[k] * (0.95f + 0.05f * frand()));
    }
    if (p >= 2)
        for (k = 0; k < 4; k++)
            drum_at((float)(k * TPB + 6), 1, pc.kick_amp * (k & 1 ? 0.42f : 0.5f) * (0.9f + 0.2f * frand()));
    if (p >= 3)
        for (k = 0; k < 8; k++)
            drum_at((float)(k * 6 + 3) + 0.8f, 2, pc.kick_amp * (k & 1 ? 0.24f : 0.3f) * (0.85f + 0.3f * frand()));
}

/* ------------------------------------------------------------ the close --- */
/* the tonic chord (the chord logic); the main loop's anchor held on a stable note, the high loop's colour */
static void final_bar(int b)
{
    loop_t *a = &pc.lp[0];
    if (b != pc.coda)
        return;
    note_at(0.0f, scale_note(stable_near(a->d0[0]), a->base), 0.42f, 84.0f, plucked(a->inst) ? I_STR : a->inst,
            PT_LOOPS, SRC_END, -0.1f);
    note_at(12.0f, scale_note(stable_near(7), a->base), 0.3f, 72.0f, I_CHOIR, PT_LOOPS, SRC_END, 0.3f);
    if (plucked(a->inst))
        note_at(24.0f, scale_note(stable_near(a->d0[0]), a->base), 0.4f, 48.0f, a->inst, PT_LOOPS, SRC_END, 0.0f);
}

/* ----------------------------------------------------------- planning --- */
/* sections, in units of four bars: intro (the bed, the loop's first notes), build (the kick in, far off; the loop
 * gaining notes), rise (the counter loop, the hats), full (everything), break (the drums out, the loop thinned),
 * return, fade (the loops losing notes, the kick alone, then nothing). The close falls at a turn of the chords */
static void plan(void)
{
    static const uint8_t W[SEC_N] = {1, 2, 2, 4, 2, 3, 3};
    float bar_s = pc.spt * (float)TBAR / EN_SR, want, dens = pf(P_DENSITY);
    int units, k, at = 0, tot = 0, u[SEC_N], i, P = pc.pulse;
    want = (float)LEN_MIN[clampi(par[P_LENGTH], 0, 4)] * 60.0f * (0.9f + 0.2f * trand());
    units = (int)(want / bar_s / 4.0f);
    if (units < 14)
        units = 14;
    for (k = 0; k < SEC_N; k++)
        tot += W[k];
    for (k = 0, at = 0; k < SEC_N; k++) {
        u[k] = units * W[k] / tot;
        if (u[k] < 1)
            u[k] = 1;
        at += u[k];
    }
    for (k = 3; at < units; at++, k = k == 3 ? 5 : k == 5 ? 1 : 3)
        u[k]++;
    pc.nsec = 0;
    at = 0;
    for (k = 0; k < SEC_N; k++) {
        int nA = pc.lp[0].n, mA = dens < 0.2f ? nA - 2 : dens < 0.4f ? nA - 1 : nA, nB = pc.lp[1].n;
        int nC = pc.nloop > 2 ? pc.lp[2].n : 0, s = pc.nsec;
        mA = mA < 2 ? (nA < 2 ? nA : 2) : mA;
        pc.sec_at[s] = at;
        pc.sec_kind[s] = (uint8_t)k;
        switch (k) {
        case SEC_INTRO:
            pc.sec_k[s][0] = (uint8_t)(nA < 2 ? nA : 2), pc.sec_k[s][1] = 0, pc.sec_k[s][2] = 0;
            pc.sec_pulse[s] = 0;
            break;
        case SEC_BUILD:
            pc.sec_k[s][0] = (uint8_t)mA, pc.sec_k[s][1] = 0;
            pc.sec_k[s][2] = (uint8_t)(dens > 0.75f ? nC : 0);
            pc.sec_pulse[s] = (uint8_t)(P ? 1 : 0);
            break;
        case SEC_RISE:
            pc.sec_k[s][0] = (uint8_t)mA, pc.sec_k[s][1] = (uint8_t)(dens < 0.35f ? 0 : nB);
            pc.sec_k[s][2] = (uint8_t)(dens > 0.6f ? nC : 0);
            pc.sec_pulse[s] = (uint8_t)(P > 2 ? 2 : P);
            break;
        case SEC_FULL: case SEC_RETURN:
            pc.sec_k[s][0] = (uint8_t)mA, pc.sec_k[s][1] = (uint8_t)nB, pc.sec_k[s][2] = (uint8_t)(dens > 0.3f ? nC : 0);
            pc.sec_pulse[s] = (uint8_t)P;
            break;
        case SEC_BREAK:
            pc.sec_k[s][0] = (uint8_t)(nA < 2 ? nA : 2), pc.sec_k[s][1] = (uint8_t)nB, pc.sec_k[s][2] = (uint8_t)nC;
            pc.sec_pulse[s] = 0;
            break;
        default:                                 /* the fade */
            pc.sec_k[s][0] = 1, pc.sec_k[s][1] = 0, pc.sec_k[s][2] = 0;
            pc.sec_pulse[s] = (uint8_t)(P ? (P > 2 ? 2 : P) : 0);
            break;
        }
        for (i = 0; i < NLOOP; i++)
            if (i >= pc.nloop)
                pc.sec_k[s][i] = 0;
        pc.nsec++;
        at += u[k] * 4;
    }
    pc.coda = (at + pc.cyc - 1) / pc.cyc * pc.cyc;   /* (the fade runs on to the turn) */
    pc.nbars = pc.coda + 3;
    en_track_len_ms = (uint32_t)((float)pc.nbars * bar_s * 1000.0f + 10000.0f);
}

static void tempo_set(void)
{
    int bpm = par[P_TEMPO];
    float beat = 60.0f / (float)bpm, d = beat * 0.75f;  /* the echo: a dotted eighth (a quarter and a half slow) */
    en_bpm = (uint8_t)bpm;
    pc.spt = EN_SR * 60.0f / ((float)bpm * (float)TPB);
    if (d < 0.3f)
        d = beat * 1.5f;
    if (d > 0.72f)
        d = beat * 0.5f;
    ec_len_t = fm_minf(d, 0.72f) * EN_SR;
}

static void new_piece(void)
{
    uint32_t seed;
    const style_t *s = sty(style_i);
    int i, k, n, ok[NFIELD], base, used = -1;
    en_track_no++;
    seed = en_track_rand(en_seed_base ^ (uint32_t)style_i * 0x9E3779B9u, en_track_no);   /* (each style its own pieces) */
    en_track_seed = seed;
    trng = seed;
    __builtin_memset(&pc, 0, sizeof pc);
    pc.hr = s->hr;
    pc.pulse = s->pulse;
    pad_type = s->pad;
    en_has_pulse = (uint8_t)(s->pulse > 0);
    en_key = (uint8_t)tirand(12);
    for (k = 0, n = 0; k < NFIELD; k++)          /* the progression: one of the style's */
        if (s->fields >> k & 1u)
            ok[n++] = k;
    pc.fi = n ? ok[tirand(n)] : F_FALL;
    pc.f = &FIELDS[pc.fi];
    pc.mode = pc.f->mode;
    for (k = 0; k < 5; k++) {
        int r = ((pc.f->pent[k] % 12) + 12) % 12;
        pc.pent[k] = pc.f->pent[k];
        if (r == 0 || r == 7 || r == (pc.mode == M_ION ? 4 : 3))
            pc.stable |= (uint8_t)(1u << k);
    }
    pc.cyc = 0;
    for (k = 0; k < pc.f->n; k++)
        pc.cyc += pc.f->bars[k] * pc.hr;
    pc.hum_ms = 6.0f;
    en_mode = (uint8_t)pc.mode;
    tempo_set();
    for (i = 0; i < EN_NSRC; i++)
        en_src_inst[i] = 0xFF;
    /* the loops: A (plucked or swelled, by its instrument) in the middle, B its counter (a swelled one under a
     * plucked loop or a line over a swelled one), C high; each moved by octaves to sit in its instrument's range */
    base = in_rng(en_key, 53 + 12 * s->reg);
    pc.nloop = s->ic < I_N ? 3 : 2;
    {
        const lpat_t *m;
        int ia = s->ia, ib = s->ib, pa, pb;
        pa = tirand(plucked(ia) ? NA(PLK) : NA(SWL));
        m = plucked(ia) ? &PLK[pa] : &SWL[pa];
        loop_set(&pc.lp[0], m, ia, SRC_A, base, plucked(ia) ? 0.6f : 0.5f, -0.15f);
        if (plucked(ib)) {                       /* a plucked counter: a sparse figure, over the loop */
            static const uint8_t SPARSE[4] = {2, 4, 6, 2};
            pb = SPARSE[tirand(4)];
            if (plucked(ia) && pb == pa)
                pb = (pb + 2) % NA(PLK);
            loop_set(&pc.lp[1], &PLK[pb], ib, SRC_B, base + 12, 0.46f, 0.4f);
        } else {                                 /* a swelled counter: under a plucked loop, an octave under a
                                                  * swelled one */
            do
                pb = tirand(NA(SWL));
            while (!plucked(ia) && pb == pa);
            loop_set(&pc.lp[1], &SWL[pb], ib, SRC_B, base - 12, 0.42f, 0.35f);
            if (!plucked(ia))                    /* two swelled loops breathe in turn: the counter half a bar on */
                for (k = 0; k < pc.lp[1].n; k++)
                    pc.lp[1].at[k] = (uint8_t)((pc.lp[1].at[k] + TBAR / 2) % pc.lp[1].L);
        }
        if (pc.nloop > 2)
            loop_set(&pc.lp[2], &HIGH[tirand(NA(HIGH))], s->ic, SRC_C, base, 0.34f, -0.45f);
    }
    for (i = 0; i < pc.nloop; i++) {             /* into range: the whole loop by octaves */
        loop_t *l = &pc.lp[i];
        int lo = 999, hi = -999;
        for (k = 0; k < l->n; k++) {
            int nt = scale_note(l->d[k], l->base);
            lo = nt < lo ? nt : lo;
            hi = nt > hi ? nt : hi;
        }
        while (lo < I_LO[l->inst] && hi + 12 <= I_HI[l->inst] + 2)
            l->base += 12, lo += 12, hi += 12;
        while (hi > I_HI[l->inst] && lo - 12 >= I_LO[l->inst] - 2)
            l->base -= 12, lo -= 12, hi -= 12;
    }
    (void)used;
    for (i = 0; i < pc.nloop; i++) {
        en_src_inst[pc.lp[i].src] = pc.lp[i].inst;
        en_src_count[i] = 0;
    }
    plan();
    pc.chi = -1;
    pc.nlh = 0;
    pc.bass = 0;
    cur_bar = 0;
    en_track_ms = 0;
    pstart = en_now_ms;
    en_phase = PH_INTRO;
    en_section = SEC_INTRO;
    en_pulse = 0;
    en_src_live = 0;
    en_tracks_played++;
}

/* -------------------------------------------------------------- render --- */
static float bar_left;                           /* samples to the next bar */
static int gap_left, ring_left;                  /* the close's ringing, the quiet after: samples */
static float fade = 1.0f, fade_t = 1.0f, fade_rate, bloom_t = 0.3f;
static int skipping;

static void compose(void)
{
    static const float BLOOM[SEC_N] = {0.25f, 0.5f, 0.75f, 1.0f, 0.55f, 1.0f, 0.35f};
    int b = pc.bar, k, change, s;
    if (en_repeat_on && b < pc.coda) {          /* repeat: the section playing goes on (a turn more each time) */
        int si = sec_of(b), nxt = si + 1 < pc.nsec ? pc.sec_at[si + 1] : pc.coda, i;
        if (b + 1 >= nxt && si > 0) {
            for (i = si + 1; i < pc.nsec; i++)
                pc.sec_at[i] += pc.cyc;
            pc.coda += pc.cyc;
            pc.nbars += pc.cyc;
        }
    }
    if (b >= pc.nbars) {
        en_phase = PH_END;
        ring_left = (int)(EN_SR * (5.0f + 5.0f * pf(P_ROOM)));
        pc.bar = b;
        return;
    }
    cur_bar = b;
    s = sec_of(b);
    en_phase = (uint8_t)(b < pc.sec_at[1] ? PH_INTRO : b < pc.coda ? PH_BODY : PH_END);
    en_section = (uint8_t)(b < pc.coda ? pc.sec_kind[s] : SEC_FADE);
    bloom_t = b < pc.coda ? BLOOM[pc.sec_kind[s]] : 0.25f;
#ifdef EN_HOST
    if (en_dbg_section && (b == 0 || (b < pc.coda && pc.sec_at[s] == b)))
        en_dbg_section(b, pc.sec_kind[s], pc.sec_pulse[s]);
#endif
    k = chord_for(b);
    change = k != pc.chi;
    if (change) {
        pc.chi = k;
        chord_event(k);
    }
    loops_bar(b);
    drums_bar(b);
    final_bar(b);
    bar_left += (float)at_tick((float)TBAR);
    pc.bar = b + 1;
}

static void quiet(void)
{
    int i;
    for (i = 0; i < NV; i++)
        vv[i].on = 0;
    for (i = 0; i < NPV; i++)
        pdv[i].on = 0;
    for (i = 0; i < NEV; i++)
        evq[i].used = 0;
    ev_n = 0;
}

static void play_on(int on)
{
    int i;
    if (on && !en_playing) {
        en_playing = 1;
    } else if (!on && en_playing) {              /* resting: nothing new; everything let go */
        en_playing = 0;
        for (i = 0; i < NEV; i++)
            evq[i].used = 0;
        ev_n = 0;
        for (i = 0; i < NV; i++)
            if (vv[i].on && !vv[i].player)
                damp(&vv[i], 1.0f - tau(0.3f));
        pads_release(0.5f);
        bar_left = 0.0f;
        pc.chi = -1;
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
                key_on(a, (float)b * (1.0f / 127.0f), -1, par[P_KEYS], PT_KEYS, SRC_KEYS, 0.0f);
            else
                key_off_player(a);
            break;
        case C_PANIC: quiet(); break;
        }
    }
}

/* the drums: one kick at a time (a low sine swept down, muffled), hats and a shaker (noise, a high-pass, decays) */
static struct {
    float ph, fe, a, lp1, lp2;
    float h_a, h_d, s_a, h_lp, h_hp, h_lp2, s_lp, s_hp;
    float duck;                                  /* the loops' pump: the kick's envelope */
} dr;
static void drum_hit(int kind, float vel)
{
    if (kind == 0) {
        dr.ph = 0.0f;
        dr.fe = 1.0f;
        dr.a = vel;
        dr.duck = fm_maxf(dr.duck, vel);
        en_kick_ms = en_now_ms;
        BARRIER();
        en_kick_w = en_kick_w + 1u;
    } else if (kind == 1)
        dr.h_a = vel;
    else
        dr.s_a = vel;
}

void en_init(void)
{
    int i, h;
    float *p = rv_buf, mx = 0.0f, mh = 0.0f, ms = 0.0f;
    for (i = 0; i <= SN; i++) {
        float x = (float)i / (float)SN, s = 0.0f, o = 0.0f, sh10 = 0.0f;
        SINT[i] = fm_sinf(FM_TWO_PI * x);
        for (h = 1; h <= 28; h++) {              /* a soft saw (1/h^1.15), a hollow wave (odd, 1/h^1.4) */
            float sh = fm_sinf(FM_TWO_PI * x * (float)h);
            s += sh * fm_powf((float)h, -1.15f);
            if (h <= 10)
                sh10 += sh * fm_powf((float)h, -1.15f);
            if (h & 1)
                o += sh * fm_powf((float)h, -1.4f);
        }
        WSAW[i] = s;
        WSAWH[i] = sh10;
        WHOL[i] = o;
        mx = fm_maxf(mx, fm_fabsf(s));
        ms = fm_maxf(ms, fm_fabsf(sh10));
        mh = fm_maxf(mh, fm_fabsf(o));
    }
    for (i = 0; i <= SN; i++) {
        WSAW[i] /= mx;
        WSAWH[i] /= ms;
        WHOL[i] /= mh;
    }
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
    for (i = 0; i < TP_N; i++)
        tp_bl[i] = tp_br[i] = 0.0f;
    for (i = 0; i < GR_N; i++)
        gr_buf[i] = 0;
    for (i = 0; i < EC_N; i++)
        ec_bl[i] = ec_br[i] = 0;
    for (i = 0; i < NGR; i++) {                  /* the grains, staggered */
        gr[i].wph = (float)i / (float)NGR;
        gr[i].winc = 1.0f / (0.2f * EN_SR);
        gr[i].pos = 0.0f;
        gr[i].rate = 1.0f;
        gr[i].pl = gr[i].pr = 0.5f;
    }
    ec_w = tp_w = gr_w = 0;
    ec_lpl = ec_lpr = 0.0f;
    pf_l[0] = pf_l[1] = pf_b[0] = pf_b[1] = 0.0f;
    __builtin_memset(&dr, 0, sizeof dr);
    quiet();
    style_i = 0;
    skipping = 0;
    fade = fade_t = 1.0f;
    gap_left = ring_left = 0;
    en_track_no = 0;
    en_tracks_played = 0;
    en_notes_played = 0;
    en_kick_w = 0;
    en_bloom = 0.25f;
    new_piece();
    ec_len = ec_len_t;
    tp_d = 300.0f;
    bar_left = EN_SR * 0.3f;
}

/* the parts' buffers (left, right); the choir's, before its formants (the loops', the keys') */
static float pb[PT_N][2][BLK];
static float cb[2][2][BLK];
static float fo_l[2][2][2], fo_b[2][2][2], fo_ph;   /* formant filters: [bus][side][formant] */
static float hp_l, hp_r, lev, gsm[PT_N], mlp_l, mlp_r, rest_k = 1.0f;   /* rest_k: 0 resting (the tails cut short) */
static float vu_acc_l, vu_acc_r;
static uint32_t vu_n;

static void render_voices(uint32_t n)
{
    int i, m, voices = 0, choir = 0;
    uint32_t j;
    for (i = 0; i < NV; i++) {
        v_t *v = &vv[i];
        float env, et, ek, gl, gr_, *ol, *or_;
        if (!v->on)
            continue;
        voices++;
        for (j = 0; j < n; j++)
            vb[j] = 0.0f;
        for (m = 0; m + 1 < v->nm; m += 2) {     /* modes, two at a time */
            float a1 = v->y1[m], a2 = v->y2[m], b1 = v->y1[m + 1], b2 = v->y2[m + 1];
            float ca = v->c[m], ra = v->r2[m], cb_ = v->c[m + 1], rb = v->r2[m + 1];
            for (j = 0; j < n; j++) {
                float ya = ca * a1 - ra * a2, yb = cb_ * b1 - rb * b2;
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
        {                                        /* the vibrato (and the horn's scoop), a block at a time */
            float vib;
            v->vdep += (v->vtar - v->vdep) * fm_minf((float)n / (EN_SR * 0.9f), 1.0f);
            v->vph = wrap1(v->vph + (float)n * (5.1f / EN_SR));
            vib = 1.0f + v->vdep * sn(v->vph) + v->scoop;
            v->scoop *= v->scoop_d;
            switch (v->inst) {
            case I_STR: {
                float p0 = v->ph[0], p1 = v->ph[1], p2 = v->ph[2], i0 = v->inc[0] * vib, i1 = v->inc[1] * vib,
                      i2 = v->inc[2] * vib, l1 = v->lp1, l2 = v->lp2, k = v->fk0;
                const float *T = v->T;
                for (j = 0; j < n; j++) {
                    float s = tbl(T, p0) + tbl(T, p1) + tbl(T, p2);
                    p0 = wrap1(p0 + i0);
                    p1 = wrap1(p1 + i1);
                    p2 = wrap1(p2 + i2);
                    l1 += (s - l1) * k;
                    l2 += (l1 - l2) * k;
                    vb[j] = l2;
                }
                v->ph[0] = p0, v->ph[1] = p1, v->ph[2] = p2, v->lp1 = fm_flush(l1), v->lp2 = fm_flush(l2);
                break;
            }
            case I_HORN: {
                float p0 = v->ph[0], p1 = v->ph[1], i0 = v->inc[0] * vib, i1 = v->inc[1] * vib, l1 = v->lp1,
                      l2 = v->lp2, e = v->env, k = v->fk0 + v->fk1 * e * e;
                const float *T = v->T;
                for (j = 0; j < n; j++) {
                    float s = tbl(T, p0) + tbl(T, p1);
                    p0 = wrap1(p0 + i0);
                    p1 = wrap1(p1 + i1);
                    l1 += (s - l1) * k;
                    l2 += (l1 - l2) * k;
                    vb[j] = l2;
                }
                v->ph[0] = p0, v->ph[1] = p1, v->lp1 = fm_flush(l1), v->lp2 = fm_flush(l2);
                break;
            }
            case I_CHOIR: {
                float p0 = v->ph[0], p1 = v->ph[1], i0 = v->inc[0] * vib, i1 = v->inc[1] * (2.0f - vib);
                for (j = 0; j < n; j++) {
                    vb[j] = tbl(WHOL, p0) + tbl(WHOL, p1);
                    p0 = wrap1(p0 + i0);
                    p1 = wrap1(p1 + i1);
                }
                v->ph[0] = p0, v->ph[1] = p1;
                break;
            }
            case I_GTR: {                        /* the pick: a burst of noise, band-limited */
                float ch = v->chiff, blp = v->blp, bhp = v->bhp, chd = tau(0.007f), na = 0.75f;
                if (ch > 1e-5f) {
                    for (j = 0; j < n; j++) {
                        float nz = noise();
                        blp += (nz - blp) * na;
                        bhp += (blp - bhp) * 0.08f;
                        vb[j] += (blp - bhp) * ch;
                        ch *= chd;
                    }
                    v->chiff = fm_flush(ch), v->blp = blp, v->bhp = bhp;
                }
                break;
            }
            case I_PIANO: {                      /* the tine: the FM pair, the index falling to its floor */
                float ph = v->ph[0], inc = v->inc[0] * vib, ix = v->ix, ixd = v->ix_d, ixf = v->ix_f, amp = v->amp,
                      ad = v->amp_d;
                for (j = 0; j < n; j++) {
                    float mo = sn(ph), c = sn(ph + (ixf + ix) * mo);
                    ph = wrap1(ph + inc);
                    ix *= ixd;
                    vb[j] += c * amp;
                    amp *= ad;
                }
                v->ph[0] = ph, v->ix = ix, v->amp = amp;
                break;
            }
            default: break;
            }
        }
        env = v->env, et = v->env_t, ek = v->env_k, gl = v->gl, gr_ = v->gr;
        if (v->inst == I_CHOIR) {
            int bus = v->part == PT_KEYS ? 1 : 0;
            ol = cb[bus][0];
            or_ = cb[bus][1];
            choir |= 1 << bus;
        } else {
            ol = pb[v->part][0];
            or_ = pb[v->part][1];
        }
        if (v->inst == I_STR || v->inst == I_CHOIR) {   /* swelled: the envelope squared */
            for (j = 0; j < n; j++) {
                float s;
                env += (et - env) * ek;
                s = vb[j] * env * env;
                ol[j] += s * gl;
                or_[j] += s * gr_;
            }
        } else {
            for (j = 0; j < n; j++) {
                float s;
                env += (et - env) * ek;
                s = vb[j] * env;
                ol[j] += s * gl;
                or_[j] += s * gr_;
            }
        }
        v->env = env;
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
        {
            float e = fm_maxf(env, et);
            int alive;
            while (v->nm && v->lvl[v->nm - 1] * e < 5e-5f)
                v->nm--;
            if (v->inst == I_GTR)
                alive = v->nm > 0;
            else if (v->inst == I_PIANO)
                alive = v->nm > 0 || v->amp * e > 5e-5f;
            else
                alive = e > (v->inst == I_HORN ? 1e-3f : 0.01f);   /* (strings and choir: the envelope squared) */
            if (!alive)
                v->on = 0;
        }
    }
    en_voices = (uint8_t)voices;
    /* the choir's formants: two band-passes, an "ah" drifting toward an "oh" and back, some of the wave under them */
    fo_ph = wrap1(fo_ph + (float)n * (0.04f / EN_SR));
    if (choir) {
        float w = sn(fo_ph), F1 = 2.0f * fm_sinf(FM_PI * (680.0f - 120.0f * w) / EN_SR),
              F2 = 2.0f * fm_sinf(FM_PI * (1150.0f - 280.0f * w) / EN_SR);
        int bus, c;
        for (bus = 0; bus < 2; bus++) {
            float *ol = pb[bus ? PT_KEYS : PT_LOOPS][0], *or_ = pb[bus ? PT_KEYS : PT_LOOPS][1];
            if (!(choir >> bus & 1))
                continue;
            for (c = 0; c < 2; c++) {
                float l1 = fo_l[bus][c][0], b1 = fo_b[bus][c][0], l2 = fo_l[bus][c][1], b2 = fo_b[bus][c][1];
                float *in = cb[bus][c], *o = c ? or_ : ol;
                for (j = 0; j < n; j++) {
                    float x = in[j], h1 = x - l1 - 0.22f * b1, h2;
                    b1 += F1 * h1;
                    l1 += F1 * b1;
                    h2 = x - l2 - 0.18f * b2;
                    b2 += F2 * h2;
                    l2 += F2 * b2;
                    o[j] += 0.26f * b1 + 0.16f * b2 + 0.12f * l1 + 0.06f * h2;   /* (and some air) */
                    in[j] = 0.0f;
                }
                fo_l[bus][c][0] = fm_flush(l1), fo_b[bus][c][0] = fm_flush(b1);
                fo_l[bus][c][1] = fm_flush(l2), fo_b[bus][c][1] = fm_flush(b2);
            }
        }
    }
}

static void render_pads(uint32_t n)
{
    int i, c;
    uint32_t j;
    float *ol = pb[PT_CHORDS][0], *or_ = pb[PT_CHORDS][1], w = pf(P_WIDTH), tone = pf(P_TONE);
    float al = 0.5f + 0.35f * w, ar = 0.5f - 0.35f * w, plv = 0.025f, blv = 0.058f;
    const float *T = pad_type == 2 ? WHOL : WSAW;
    static float tl[BLK], tr[BLK];
    float fc, F;
    for (j = 0; j < n; j++)
        tl[j] = tr[j] = 0.0f;
    for (i = 0; i < NPV; i++) {
        pd_t *p = &pdv[i];
        float p1 = p->p1, p2 = p->p2, i1 = p->i1, i2 = p->i2, env = p->env, et = p->env_t, ek = p->env_k;
        if (!p->on)
            continue;
        if (p->bass) {
            float lv = blv * p->lv;
            for (j = 0; j < n; j++) {
                float s;
                env += (et - env) * ek;
                s = (sn(p1) + 0.3f * sn(p2)) * env * lv;   /* (the octave: heard on a small speaker) */
                p1 = wrap1(p1 + i1);
                p2 = wrap1(p2 + i2);
                ol[j] += s;
                or_[j] += s;
            }
        } else {
            float lv = plv * p->lv;
            for (j = 0; j < n; j++) {
                float e2, s1, s2;
                env += (et - env) * ek;
                e2 = env * env * lv;
                s1 = tbl(T, p1) * e2;
                s2 = tbl(T, p2) * e2;
                tl[j] += s1 * al + s2 * ar;
                tr[j] += s1 * ar + s2 * al;
                p1 = wrap1(p1 + i1);
                p2 = wrap1(p2 + i2);
            }
        }
        p->p1 = p1, p->p2 = p2, p->env = env;
        if (et == 0.0f && env < (p->bass ? 1e-3f : 0.02f))   /* (the pads sound the envelope squared) */
            p->on = 0;
    }
    /* the pads' filter, breathing slowly, opening with the piece */
    pf_ph = wrap1(pf_ph + (float)n * (0.05f / EN_SR));
    fc = (650.0f + 3200.0f * tone * tone) * (0.7f + 0.5f * en_bloom) * (1.0f + 0.25f * sn(pf_ph));
    F = 2.0f * fm_sinf(FM_PI * fc / EN_SR);
    for (c = 0; c < 2; c++) {
        float lo = pf_l[c], bd = pf_b[c], *in = c ? tr : tl, *o = c ? or_ : ol;
        for (j = 0; j < n; j++) {
            float hp = in[j] - lo - 1.15f * bd;
            bd += F * hp;
            lo += F * bd;
            o[j] += lo;
        }
        pf_l[c] = fm_flush(lo), pf_b[c] = fm_flush(bd);
    }
}

/* the drums into the pulse part; the duck's envelope falls with them */
static void render_drums(uint32_t n)
{
    uint32_t j;
    float *ol = pb[PT_PULSE][0], *or_ = pb[PT_PULSE][1];
    float pd = tau(0.045f), ad = tau(0.32f), k1 = onepole(170.0f), hd = tau(0.032f), sd = tau(0.016f);
    float hl = onepole(5200.0f), hk = onepole(9000.0f), sl = onepole(3600.0f), sk = onepole(7000.0f);
    if (dr.a > 1e-5f || fm_fabsf(dr.lp2) > 1e-6f) {
        float ph = dr.ph, fe = dr.fe, a = dr.a, l1 = dr.lp1, l2 = dr.lp2;
        for (j = 0; j < n; j++) {
            float k = sn(ph) * a;
            ph = wrap1(ph + (47.0f + 68.0f * fe) * (1.0f / EN_SR));
            fe *= pd;
            a *= ad;
            l1 += (k - l1) * k1;                 /* muffled: far away, through a wall */
            l2 += (l1 - l2) * k1;
            ol[j] += l2 * 0.17f;
            or_[j] += l2 * 0.17f;
        }
        dr.ph = ph, dr.fe = fe, dr.a = fm_flush(a), dr.lp1 = fm_flush(l1), dr.lp2 = fm_flush(l2);
    }
    if (dr.h_a > 1e-5f || dr.s_a > 1e-5f) {
        float ha = dr.h_a, sa = dr.s_a, hhp = dr.h_hp, hlp = dr.h_lp, shp = dr.s_hp, slp = dr.s_lp;
        for (j = 0; j < n; j++) {
            float x = noise(), h, s;
            hhp += (x - hhp) * hl;               /* the hat: above 5 kHz, under 9 */
            h = x - hhp;
            hlp += (h - hlp) * hk;
            h = hlp * ha;
            ha *= hd;
            shp += (x - shp) * sl;               /* the shaker: lower, shorter */
            s = x - shp;
            slp += (s - slp) * sk;
            s = slp * sa;
            sa *= sd;
            ol[j] += h * 0.05f + s * 0.06f;
            or_[j] += h * 0.07f + s * 0.04f;
        }
        dr.h_a = fm_flush(ha), dr.s_a = fm_flush(sa), dr.h_hp = fm_flush(hhp), dr.h_lp = fm_flush(hlp);
        dr.s_hp = fm_flush(shp), dr.s_lp = fm_flush(slp);
    }
}

/* the haze: hiss (high, soft), a room tone (low noise swelling slowly) */
static struct {
    float hl[2], hh[2], rl[2], rl2[2], ph, lv;
} hz;
static void render_haze(uint32_t n)
{
    uint32_t j;
    int c;
    float k_hh = onepole(1800.0f), k_hl = onepole(7500.0f), k_r = onepole(260.0f), sw, lv0 = hz.lv, dl;
    hz.ph = wrap1(hz.ph + (float)n * (0.06f / EN_SR));
    hz.lv += ((en_playing ? 1.0f : 0.0f) - hz.lv) * fm_minf((float)n * (1.0f / (0.8f * EN_SR)), 1.0f);   /* resting: gone */
    if (hz.lv < 1e-3f && !en_playing) {
        hz.lv = 0.0f;
        for (c = 0; c < 2; c++)
            for (j = 0; j < n; j++)
                pb[PT_HAZE][c][j] = 0.0f;
        return;
    }
    dl = (hz.lv - lv0) / (float)n;
    sw = 0.6f + 0.4f * sn(hz.ph);
    for (c = 0; c < 2; c++) {
        float *o = pb[PT_HAZE][c], hl = hz.hl[c], hh = hz.hh[c], rl = hz.rl[c], rl2 = hz.rl2[c], v = lv0;
        for (j = 0; j < n; j++) {
            float x = noise(), h;
            hh += (x - hh) * k_hh;
            h = x - hh;
            hl += (h - hl) * k_hl;
            rl += (x - rl) * k_r;
            rl2 += (rl - rl2) * k_r;
            v += dl;
            o[j] = (hl * 0.007f + rl2 * 0.05f * sw) * v;
        }
        hz.hl[c] = fm_flush(hl), hz.hh[c] = fm_flush(hh), hz.rl[c] = fm_flush(rl), hz.rl2[c] = fm_flush(rl2);
    }
}

/* the mix: the loops and the bed (ducking under the kick) through the tape; the loops smeared; the echo; the room
 * (its return the haze's); the drums dry and a little in the room; the bus */
static void render_mix(int32_t *out, uint32_t n, float gain)
{
    static const int MP[PT_N] = {P_LOOPS, P_CHORDS, P_PULSE, P_HAZE, -1};
    uint32_t j;
    int k, i;
    float g[PT_N], room = pf(P_ROOM), echo = pf(P_ECHO), blur = pf(P_BLUR), wow = pf(P_WOW), tone = pf(P_TONE);
    float rg, rdamp = 0.3f + 0.3f * (1.0f - tone), wet = 0.35f + 0.65f * room;
    float send = 0.2f + 0.6f * room, fb, ret = 0.7f * echo;
    float hp_a = onepole(28.0f), lv_rel = tau(0.5f), lv_att = 1.0f - tau(0.003f), ea = onepole(2600.0f);
    float dry = 1.0f - 0.55f * blur, sm = 0.26f + 0.92f * blur, dk, dd = tau(0.2f), duck = dr.duck;
    float d0 = tp_d, d1, mk = onepole((5000.0f + 16000.0f * tone * tone) * (0.6f + 0.4f * en_bloom));
    float es_l, es_c, rs_l, rs_c, rs_p, rs_s;
    int eci = (int)ec_len;
    rest_k += ((en_playing ? 1.0f : 0.0f) - rest_k) * fm_minf((float)n * (1.0f / (1.2f * EN_SR)), 1.0f);
    rg = (0.72f + 0.24f * room) * (0.5f + 0.5f * rest_k);
    fb = (0.3f + 0.35f * echo) * rest_k;
    for (k = 0; k < PT_N; k++) {
        float t = MP[k] < 0 ? 1.0f : en_mix_gain(par[MP[k]]);
        gsm[k] += (t - gsm[k]) * 0.25f;
        if (t == 0.0f && gsm[k] < 1e-4f)
            gsm[k] = 0.0f;
        g[k] = gsm[k];
    }
    dk = 0.26f * fm_minf(g[PT_PULSE], 1.0f);     /* the pump: as much as the kick is heard */
    es_l = 0.5f * echo, es_c = 0.06f * echo;
    rs_l = 0.45f * send, rs_c = 0.4f * send, rs_p = 0.35f * send, rs_s = 0.5f * send;
    /* the tape: wow (a slow sway, its rate wandering) and flutter, a block at a time, read smoothly across it */
    if ((xs(&frng) & 255u) == 0u)
        wow_rt = 0.3f + 0.35f * rnd();
    wow_rate += (wow_rt - wow_rate) * 0.01f;
    wow_ph = wrap1(wow_ph + (float)n * wow_rate / EN_SR);
    flut_ph = wrap1(flut_ph + (float)n * 5.7f / EN_SR);
    d1 = 300.0f + wow * (110.0f * sn(wow_ph) + 1.6f * sn(flut_ph));
    tp_d = d1;
    for (j = 0; j < n; j++) {
        float ml = pb[PT_LOOPS][0][j] * g[PT_LOOPS], mr = pb[PT_LOOPS][1][j] * g[PT_LOOPS];
        float cl = pb[PT_CHORDS][0][j] * g[PT_CHORDS], cr = pb[PT_CHORDS][1][j] * g[PT_CHORDS];
        float kl = pb[PT_KEYS][0][j], kr = pb[PT_KEYS][1][j];
        float ql = pb[PT_PULSE][0][j] * g[PT_PULSE], qr = pb[PT_PULSE][1][j] * g[PT_PULSE];
        float hl = pb[PT_HAZE][0][j], hr = pb[PT_HAZE][1][j];
        float du = 1.0f - dk * duck, dl, dr_, sl = 0.0f, sr = 0.0f, rin, ein, x, vol, l, r, tl, tr;
        duck *= dd;
        /* the smear: the loops and the keys into the grains' line; four grains read it back */
        gr_buf[gr_w] = (int16_t)fm_clampf((ml + mr + kl + kr) * 4096.0f, -32767.0f, 32767.0f);
        for (i = 0; i < NGR; i++) {
            float x = gr[i].wph, w = 4.0f * x * (1.0f - x), y, fr;   /* a parabola, squared: nearly a Hann window */
            int32_t pi = (int32_t)gr[i].pos;
            w *= w;
            fr = gr[i].pos - (float)pi;
            y = (float)gr_buf[pi & (GR_N - 1)] + ((float)gr_buf[(pi + 1) & (GR_N - 1)] - (float)gr_buf[pi & (GR_N - 1)]) * fr;
            y *= w * (1.0f / 8192.0f);
            sl += y * gr[i].pl;
            sr += y * gr[i].pr;
            gr[i].pos += gr[i].rate;
            gr[i].wph += gr[i].winc;
            if (gr[i].wph >= 1.0f) {             /* a new grain: somewhere in the last half second or so */
                float back = (0.03f + (0.06f + 0.42f * blur) * rnd()) * EN_SR, len = (0.08f + 0.22f * blur +
                                                                                     0.06f * rnd()) * EN_SR;
                float p = rnd() * 1.6f - 0.8f;
                gr[i].wph -= 1.0f;
                gr[i].winc = 1.0f / len;
                gr[i].pos = (float)gr_w - back - len * 0.02f + (float)GR_N;
                gr[i].rate = 1.0f + (rnd() - 0.5f) * 0.004f;
                gr[i].pl = 0.5f - 0.4f * p;
                gr[i].pr = 0.5f + 0.4f * p;
            }
        }
        gr_w = (gr_w + 1) & (GR_N - 1);
        sl *= sm;
        sr *= sm;
        /* the tape */
        {
            float dcur = d0 + (d1 - d0) * ((float)j / (float)n), rd, f;
            int ri;
            tp_bl[tp_w] = (ml * dry + cl) * du + kl * dry;
            tp_br[tp_w] = (mr * dry + cr) * du + kr * dry;
            rd = (float)tp_w - dcur + (float)TP_N;
            ri = (int)rd;
            f = rd - (float)ri;
            tl = tp_bl[ri & (TP_N - 1)] + (tp_bl[(ri + 1) & (TP_N - 1)] - tp_bl[ri & (TP_N - 1)]) * f;
            tr = tp_br[ri & (TP_N - 1)] + (tp_br[(ri + 1) & (TP_N - 1)] - tp_br[ri & (TP_N - 1)]) * f;
            tp_w = (tp_w + 1) & (TP_N - 1);
        }
        dl = tl + sl;
        dr_ = tr + sr;
        rin = (ml + mr + kl + kr) * rs_l + (cl + cr) * rs_c + (ql + qr) * rs_p + (sl + sr) * rs_s;
        ein = (ml + mr + kl + kr) * es_l + (cl + cr) * es_c + (sl + sr) * 0.3f * echo;
        /* the echo: ping-pong, darker each time round */
        {
            int ri = (ec_w - eci) & (EC_N - 1);
            float el = (float)ec_bl[ri] * (1.0f / 8192.0f), er = (float)ec_br[ri] * (1.0f / 8192.0f);
            ec_lpl += (el - ec_lpl) * ea;
            ec_lpr += (er - ec_lpr) * ea;
            x = fm_clampf((ein * 0.5f + ec_lpr * fb) * 8192.0f, -32767.0f, 32767.0f);
            ec_bl[ec_w] = (int16_t)x;
            x = fm_clampf(ec_lpl * fb * 8192.0f, -32767.0f, 32767.0f);
            ec_br[ec_w] = (int16_t)x;
            ec_w = (ec_w + 1) & (EC_N - 1);
            dl += el * ret;
            dr_ += er * ret;
            rin += (el + er) * 0.25f * send;
        }
        /* the room: its return is the haze's */
        {
            float in = rin, xs4[4], sum, yl, yr;
            for (i = 0; i < 3; i++) {
                float *d = ap_d[i], v = d[ap_p[i]], w = in + 0.62f * v;
                d[ap_p[i]] = w;
                in = v - 0.62f * w;
                if (++ap_p[i] >= AP_N[i])
                    ap_p[i] = 0;
            }
            for (i = 0; i < 4; i++)
                xs4[i] = rv_d[i][rv_p[i]];
            sum = (xs4[0] + xs4[1] + xs4[2] + xs4[3]) * 0.5f;
            for (i = 0; i < 4; i++) {
                float y = (xs4[i] - sum) * rg;
                rv_lp[i] += (y - rv_lp[i]) * (1.0f - rdamp);
                rv_d[i][rv_p[i]] = rv_lp[i] + in * (i & 1 ? 0.5f : -0.5f);
                if (++rv_p[i] >= RV_N[i])
                    rv_p[i] = 0;
            }
            yl = xs4[0] + xs4[2] * 0.6f;
            yr = xs4[1] + xs4[3] * 0.6f;
            dl += yl * wet * g[PT_HAZE];
            dr_ += yr * wet * g[PT_HAZE];
        }
        /* the highs filtered (the tone, the piece's bloom); the drums and the haze after */
        mlp_l += (dl - mlp_l) * mk;
        mlp_r += (dr_ - mlp_r) * mk;
        dl = mlp_l + ql + hl * g[PT_HAZE];
        dr_ = mlp_r + qr + hr * g[PT_HAZE];
        /* the bus */
        fade = fade < fade_t ? fm_minf(fade + fade_rate, fade_t) : fm_maxf(fade - fade_rate, fade_t);
        l = dl * fade;
        r = dr_ * fade;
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
        out[2 * j] = (int32_t)(fm_tanhf(l) * 8300000.0f);
        out[2 * j + 1] = (int32_t)(fm_tanhf(r) * 8300000.0f);
    }
    dr.duck = duck;
    ec_len += (ec_len_t - ec_len) * fm_minf((float)n * (1.0f - tau(0.25f)), 1.0f);
    ec_lpl = fm_flush(ec_lpl), ec_lpr = fm_flush(ec_lpr), mlp_l = fm_flush(mlp_l), mlp_r = fm_flush(mlp_r);
    for (k = 0; k < 4; k++)
        rv_lp[k] = fm_flush(rv_lp[k]);
}

static void fire(ev_t *e)
{
    switch (e->type) {
    case E_KEY: key_on(e->note, e->vel, e->gate, e->inst, e->part, e->src, e->pan); break;
    case E_CHORD:
        en_chord_pcs = e->pcs;
        en_chord_root = e->root;
        en_bass_pc = (uint8_t)(e->vc[4] % 12);
        pad_chord(e->vc, e->nvc, e->vc[4]);
        break;
    case E_DRUM: drum_hit(e->note, e->vel); break;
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
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 1.6f;
    drain();
    while (n) {
        uint32_t k = n > BLK ? BLK : n, j;
        int i, seq = 0, p;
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
                fade = fade_t = 1.0f;
                en_phase = PH_GAP;
                gap_left = (int)(EN_SR * 1.2f);
            } else if (en_phase == PH_END && ring_left > 0 && pc.bar >= pc.nbars) {
                if (ring_left <= (int)k) {       /* the last chord has rung: let go, the quiet */
                    for (i = 0; i < NV; i++)
                        if (vv[i].on && !vv[i].player)
                            damp(&vv[i], 1.0f - tau(0.8f));
                    pads_release(3.5f);
                    ring_left = 0;
                    en_phase = PH_GAP;
                    en_src_live = 0;
                    en_pulse = 0;
                    gap_left = (int)(EN_SR * 4.0f);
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
        en_bloom = en_bloom + (bloom_t - en_bloom) * fm_minf((float)k / (EN_SR * 7.0f), 1.0f);
        for (p = 0; p < PT_N; p++)
            for (j = 0; j < k; j++)
                pb[p][0][j] = pb[p][1][j] = 0.0f;
        render_voices(k);
        render_pads(k);
        render_drums(k);
        render_haze(k);
        render_mix(out, k, gain);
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
