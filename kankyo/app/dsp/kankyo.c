/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * KANKYO: ashtonwallen, 2026 */
/* The instrument (kankyo.h). One compilation unit, -O2. The command queue and the render's shape are AMB-1's (by
 * way of FELT PIANO). */
#include "kankyo.h"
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
    {"Tempo", 40, 120, 64},   {"Density", 0, 100, 50}, {"Tone", 0, 100, 45},    {"Room", 0, 100, 55},
    {"Echo", 0, 100, 40},     {"Chorus", 0, 100, 40},  {"Change", 0, 100, 35},  {"Season", 0, 3, 0},
    {"Width", 0, 100, 60},    {"Length", 0, 4, 1},     {"Keys", 0, I_N - 1, 0},
    {"Motif", MIX_OFF, 6, 0}, {"Pad", MIX_OFF, 6, 0},  {"Bells", MIX_OFF, 6, 0}, {"Field", MIX_OFF, 6, 0},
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

static const char *const INST_NAME[I_N] = {"E.Piano", "Marimba", "Vibes", "Bell", "Glass", "Flute"};
static const char *const SEASON_NAME[4] = {"Spring", "Summer", "Autumn", "Winter"};
const char *en_inst_name(int i) { return INST_NAME[(unsigned)i < I_N ? i : 0]; }
const char *en_season_name(int s) { return SEASON_NAME[s & 3]; }

void en_param_text(int i, int v, char *buf)
{
    if (i == P_LENGTH)
        put_s(put_u(buf, LEN_MIN[v < 0 ? 0 : v > 4 ? 4 : v]), " min");
    else if (i == P_SEASON)
        put_s(buf, en_season_name(v));
    else if (i == P_KEYS)
        put_s(buf, en_inst_name(v));
    else if (i >= P_MOTIF && i <= P_FIELD) {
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
enum { M_ION, M_LYD, M_AEO, M_MIX, M_DOR, M_NM };
static const char *const MODE_NAME[M_NM] = {"major", "Lydian", "minor", "Mixolydian", "Dorian"};
const char *en_mode_name(int m) { return MODE_NAME[(unsigned)m < M_NM ? m : 0]; }
static const char *const IDIOM_NAME[ID_N] = {"Postcard", "Phasing", "Floating", "Song"};
const char *en_idiom_name(int id) { return IDIOM_NAME[(unsigned)id < ID_N ? id : 0]; }

/* ---------------------------------------------------- harmonic fields --- */
/* a piece's harmony: a few chords, each some bars (times the idiom's pace), and one pentatonic that sits on all of
 * them (no note of it a semitone above a chord's note unless it is one: the tests check). Chords: root and bass
 * (semitones above the tonic), their notes (root first, then third, fifth, seventh, ninth, eleventh) */
typedef struct {
    int8_t root, bass;
    uint8_t n;
    int8_t pc[6];
} chd_t;
typedef struct {
    uint8_t mode, n;
    chd_t ch[4];
    uint8_t bars[4];
    int8_t pent[5];
} fld_t;
enum { F_ROCK, F_LYD, F_FOUR, F_MINOR, F_MIXO, F_STILL, F_DARK, F_DOR, NFIELD };
#define FB(f) (1u << (f))
static const fld_t FIELDS[NFIELD] = {
    /* Imaj7 rocking to IVmaj7 */
    {M_ION, 2, {{0, 0, 4, {0, 4, 7, 11}}, {5, 5, 4, {5, 9, 12, 16}}}, {2, 2}, {0, 2, 4, 7, 9}},
    /* Lydian: Imaj9, II over the tonic in the bass */
    {M_LYD, 2, {{0, 0, 5, {0, 4, 7, 11, 14}}, {2, 0, 4, {2, 6, 9, 12}}}, {2, 2}, {4, 6, 9, 11, 14}},
    /* Imaj9, vi9, IVmaj9, V suspended */
    {M_ION, 4, {{0, 0, 5, {0, 4, 7, 11, 14}}, {9, 9, 5, {9, 12, 16, 19, 23}}, {5, 5, 5, {5, 9, 12, 16, 19}},
                {7, 7, 4, {7, 12, 14, 21}}}, {2, 2, 2, 2}, {0, 2, 4, 7, 9}},
    /* minor: im9, bVImaj7, im9, ivm9 */
    {M_AEO, 4, {{0, 0, 5, {0, 3, 7, 10, 14}}, {8, 8, 4, {8, 12, 15, 19}}, {0, 0, 5, {0, 3, 7, 10, 14}},
                {5, 5, 5, {5, 8, 12, 15, 19}}}, {2, 2, 2, 2}, {0, 3, 5, 7, 10}},
    /* Mixolydian lift: Iadd9, bVIIadd9 */
    {M_MIX, 2, {{0, 0, 4, {0, 4, 7, 14}}, {10, 10, 4, {10, 14, 17, 24}}}, {2, 2}, {0, 2, 4, 7, 9}},
    /* still: Imaj9 held */
    {M_ION, 1, {{0, 0, 5, {0, 4, 7, 11, 14}}}, {8}, {0, 2, 4, 7, 9}},
    /* still, minor: im11 held */
    {M_AEO, 1, {{0, 0, 6, {0, 3, 7, 10, 14, 17}}}, {8}, {0, 3, 5, 7, 10}},
    /* Dorian: im9, IV9 */
    {M_DOR, 2, {{0, 0, 5, {0, 3, 7, 10, 14}}, {5, 5, 5, {5, 9, 12, 15, 19}}}, {2, 2}, {0, 2, 3, 7, 9}},
};

/* ------------------------------------------------------------- styles --- */
/* the user's nine (Tempo Density Tone Room, Echo Chorus Change Season, Width) and the style's own: its idiom, its
 * harmonic fields (bit F_*), its instruments (the motif's, the second voice's: answers, colour, the song's chords;
 * the bells'), its pad (0 none, 1 warm, 2 hollow) and register (0 middle, 1 high, 2 low) */
typedef struct {
    const char *name;
    int8_t v[P_NSTYLE];
    uint8_t idiom;
    uint16_t fields;
    uint8_t ia, ib, ibell, pad, reg;
} style_t;
static const style_t STYLES[EN_NSTYLES] = {
    /*                   Tem Den Ton Roo  Ech Cho Chg Sea  Wid */
    {"Shoji Light",    {64, 50, 45, 55, 45, 45, 35, 0, 60}, ID_POST, FB(F_ROCK) | FB(F_FOUR) | FB(F_LYD), I_EP, I_VIB,
     I_BELL, 1, 0},
    {"Raked Gravel",   {96, 60, 40, 40, 20, 10, 40, 1, 65}, ID_PHASE, FB(F_STILL) | FB(F_MIXO) | FB(F_ROCK), I_MAR,
     I_VIB, I_BELL, 2, 0},
    {"Tsukubai",       {48, 45, 35, 80, 50, 20, 30, 3, 70}, ID_FLOAT, FB(F_STILL) | FB(F_LYD) | FB(F_DARK), I_VIB,
     I_GLASS, I_GLASS, 2, 0},
    {"Moss Path",      {60, 45, 45, 60, 35, 25, 40, 0, 60}, ID_SONG, FB(F_DOR) | FB(F_MINOR), I_FLUTE, I_VIB, I_GLASS,
     1, 0},
    {"Model House",    {72, 55, 50, 50, 30, 35, 30, 1, 55}, ID_POST, FB(F_FOUR) | FB(F_MIXO), I_VIB, I_EP, I_BELL, 1,
     1},
    {"Atrium Ferns",   {56, 60, 55, 75, 60, 55, 40, 0, 75}, ID_FLOAT, FB(F_LYD) | FB(F_STILL), I_EP, I_BELL, I_BELL,
     1, 0},
    {"Paper Carp",     {84, 50, 35, 55, 35, 20, 35, 1, 65}, ID_PHASE, FB(F_LYD) | FB(F_DOR), I_VIB, I_BELL, I_BELL,
     2, 0},
    {"Ink Stone",      {54, 40, 35, 60, 40, 50, 30, 2, 55}, ID_POST, FB(F_MINOR) | FB(F_DARK), I_EP, I_GLASS,
     I_GLASS, 1, 2},
    {"Ginkgo Fan",     {66, 50, 45, 50, 25, 20, 35, 2, 60}, ID_SONG, FB(F_ROCK) | FB(F_FOUR), I_FLUTE, I_MAR, I_BELL,
     1, 0},
    {"Showroom Ivy",   {108, 60, 65, 45, 40, 50, 45, 0, 70}, ID_PHASE, FB(F_MIXO) | FB(F_FOUR), I_EP, I_BELL,
     I_BELL, 1, 0},
    {"Bamboo Ladle",   {46, 40, 30, 70, 45, 15, 30, 2, 60}, ID_FLOAT, FB(F_DARK) | FB(F_MINOR) | FB(F_DOR), I_MAR,
     I_FLUTE, I_GLASS, 2, 0},
    {"Cassette Liner", {76, 60, 55, 45, 65, 75, 40, 1, 70}, ID_POST, FB(F_MIXO) | FB(F_ROCK) | FB(F_LYD), I_EP,
     I_VIB, I_BELL, 1, 0},
    {"Hydrangea",      {56, 40, 40, 70, 45, 40, 30, 3, 65}, ID_SONG, FB(F_LYD) | FB(F_STILL), I_FLUTE, I_EP, I_BELL,
     2, 0},
};
static const style_t *sty(int i) { return &STYLES[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return sty(i)->name; }
int en_style_idiom(int i) { return sty(i)->idiom; }
void en_style_recipe(int i, int16_t *par)
{
    int k;
    for (k = 0; k < P_NSTYLE; k++)
        par[k] = sty(i)->v[k];
}

/* ---------------------------------------------------- curated material --- */
/* a motif: notes as pentatonic steps (5 an octave; negative below the loops' tonic), onsets and lengths in ticks
 * (12 a beat) */
typedef struct {
    uint8_t n;
    int8_t d[6];
    uint8_t at[6], len[6];
} mot_t;
/* Postcard: the main motifs (three or four notes, within a bar and a half), their answers, the low figures */
static const mot_t PM[] = {
    {3, {4, 3, 1}, {0, 18, 36}, {18, 18, 48}},
    {3, {2, 4, 5}, {0, 12, 30}, {12, 18, 60}},
    {4, {5, 4, 2, 3}, {0, 12, 24, 48}, {12, 12, 24, 40}},
    {3, {1, 2, 4}, {0, 6, 24}, {6, 18, 60}},
    {4, {4, 5, 4, 2}, {0, 6, 12, 36}, {6, 6, 24, 48}},
    {3, {7, 5, 4}, {0, 24, 36}, {24, 12, 48}},
    {3, {3, 4, 2}, {0, 30, 36}, {30, 6, 48}},
    {4, {2, 3, 4, 7}, {0, 12, 24, 36}, {12, 12, 12, 48}},
};
static const mot_t PA[] = {
    {2, {7, 6}, {0, 24}, {24, 48}},
    {2, {5, 7}, {0, 18}, {18, 54}},
    {3, {6, 5, 4}, {0, 12, 24}, {12, 12, 48}},
    {2, {9, 7}, {0, 30}, {30, 48}},
    {3, {5, 6, 7}, {0, 6, 18}, {6, 12, 54}},
    {2, {4, 2}, {0, 12}, {12, 60}},
};
static const mot_t PL[] = {
    {2, {-5, -2}, {0, 12}, {84, 72}},
    {1, {-5}, {0}, {90}},
    {2, {-2, 0}, {0, 18}, {80, 60}},
    {3, {-5, -2, 0}, {0, 4, 8}, {90, 86, 80}},
};
/* Phasing: patterns in eighths (L long, repeating at L eighths), the low ostinato, the slow colour */
typedef struct {
    uint8_t L, n;
    int8_t d[6];
    uint8_t at[6];
} pat_t;
static const pat_t PP[] = {
    {6, 4, {0, 2, 1, 3}, {0, 1, 3, 4}},
    {7, 4, {2, 4, 3, 5}, {0, 2, 3, 5}},
    {8, 5, {4, 3, 1, 2, 3}, {0, 1, 3, 4, 6}},
    {5, 3, {5, 4, 7}, {0, 2, 3}},
    {9, 5, {0, 3, 2, 4, 1}, {0, 2, 3, 5, 7}},
    {6, 3, {7, 5, 6}, {0, 2, 4}},
    {7, 3, {3, 2, 0}, {0, 3, 5}},
    {10, 5, {5, 4, 2, 4, 3}, {0, 2, 4, 6, 7}},
    {12, 6, {2, 3, 4, 2, 5, 4}, {0, 2, 3, 6, 8, 9}},
};
static const pat_t PB[] = {
    {16, 3, {-5, -2, -5}, {0, 6, 10}},
    {16, 4, {-5, -5, -2, -3}, {0, 3, 8, 12}},
    {8, 2, {-5, -2}, {0, 5}},
    {12, 3, {-5, -3, -2}, {0, 4, 8}},
};
static const pat_t PS[] = {
    {13, 2, {7, 5}, {0, 6}},
    {11, 2, {8, 6}, {0, 5}},
    {15, 2, {6, 9}, {0, 8}},
    {17, 1, {9}, {0}},
};
/* Floating: single notes and short figures (the last two the low loop's) */
static const mot_t FMOT[] = {
    {3, {2, 3, 5}, {0, 18, 36}, {48, 48, 60}},
    {2, {4, 3}, {0, 15}, {48, 60}},
    {4, {5, 4, 2, 3}, {0, 15, 30, 54}, {40, 40, 40, 60}},
    {3, {1, 2, 1}, {0, 9, 24}, {40, 40, 60}},
    {2, {3, 5}, {0, 12}, {48, 60}},
    {3, {6, 5, 4}, {0, 18, 27}, {48, 48, 60}},
    {1, {4}, {0}, {72}},
    {3, {4, 6, 7}, {0, 9, 18}, {40, 40, 60}},
    {2, {7, 6}, {0, 24}, {48, 72}},
    {3, {3, 2, 0}, {0, 21, 33}, {48, 48, 72}},
    {1, {0}, {0}, {96}},
    {2, {0, 3}, {0, 30}, {72, 72}},
};
#define NFMOT_HI (NA(FMOT) - 2)
static const uint8_t FPER[9] = {13, 15, 17, 19, 21, 23, 25, 27, 29};
/* Song: the flute's two-bar phrases (A, calm; B, reaching higher); the last note is moved to a stable one */
static const mot_t SA[] = {
    {4, {2, 3, 4, 3}, {0, 24, 36, 48}, {24, 12, 12, 36}},
    {3, {4, 3, 2}, {0, 18, 24}, {18, 6, 60}},
    {4, {0, 2, 3, 2}, {0, 12, 24, 48}, {12, 12, 24, 40}},
    {4, {3, 4, 5, 4}, {12, 24, 36, 48}, {12, 12, 12, 40}},
    {3, {5, 4, 2}, {0, 24, 36}, {24, 12, 48}},
    {5, {2, 3, 4, 5, 3}, {0, 6, 12, 24, 48}, {6, 6, 12, 24, 40}},
};
static const mot_t SB[] = {
    {4, {5, 6, 7, 6}, {0, 12, 24, 48}, {12, 12, 24, 40}},
    {3, {7, 6, 5}, {0, 24, 36}, {24, 12, 48}},
    {4, {4, 5, 7, 8}, {0, 12, 24, 36}, {12, 12, 12, 52}},
    {4, {8, 7, 5, 6}, {0, 18, 24, 48}, {18, 6, 24, 40}},
};

/* -------------------------------------------------------------- titles --- */
static const char *const T_ADJ[] = {"quiet", "slow", "small", "pale", "distant", "soft", "still", "green", "white",
                                    "paper", "open", "clear", "folded", "low", "faint", "light", "empty", "early",
                                    "warm", "wet", "bright", "long", "blue", "round"};
static const char *const T_NOUN[] = {"rooms", "stairs", "windows", "ferns", "stones", "screens", "corridors", "pools",
                                     "bridges", "lanterns", "leaves", "ponds", "lobbies", "galleries", "benches",
                                     "fountains", "skylights", "verandas", "pebbles", "clouds", "umbrellas", "ripples",
                                     "islands", "reeds", "hallways", "terraces"};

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

void en_title(uint32_t seed, int idiom, char *b)
{
    uint32_t h = en_track_rand(seed, 77u);
    const char *a = T_ADJ[h % (uint32_t)NA(T_ADJ)], *n = T_NOUN[(h >> 8) % (uint32_t)NA(T_NOUN)];
    const char *n2 = T_NOUN[(h >> 13) % (uint32_t)NA(T_NOUN)];
    int f = (int)((h >> 20) % 4u);
    if (n2 == n)
        n2 = T_NOUN[((h >> 13) + 5u) % (uint32_t)NA(T_NOUN)];
    switch (idiom) {
    case ID_POST:
        if (f == 0)
            put_s(put_s(put_s(put_s(b, "postcard: "), a), " "), n);
        else if (f == 1)
            put_s(put_s(b, "for "), n);
        else if (f == 2)
            put_s(put_s(put_s(put_s(b, a), " "), n), ", again");
        else
            put_s(put_s(put_s(b, a), " "), n);
        break;
    case ID_PHASE:
        if (f == 0)
            put_s(put_s(b, n), " in seven");
        else if (f == 1)
            put_s(put_s(b, "turning "), n);
        else if (f == 2)
            put_s(put_s(put_s(b, n), " and "), n2);
        else
            put_s(put_s(put_s(b, a), " "), n);
        break;
    case ID_FLOAT:
        if (f == 0)
            put_s(put_s(put_s(put_s(b, "music for "), a), " "), n);
        else if (f == 1)
            put_s(put_s(b, "air for "), n);
        else if (f == 2)
            put_s(put_s(b, n), ", floating");
        else
            put_s(put_s(put_s(b, a), " "), n);
        break;
    default:
        if (f == 0)
            put_s(put_s(b, "song for "), n);
        else if (f == 1)
            put_s(put_s(put_s(put_s(b, a), " "), n), " song");
        else if (f == 2)
            put_s(put_s(b, "walk to the "), n);
        else
            put_s(put_s(put_s(b, a), " "), n);
        break;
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
volatile uint8_t en_playing, en_phase, en_repeat_on, en_key, en_mode, en_idiom, en_meter = 4, en_bpm = 64;
volatile uint32_t en_track_no, en_track_seed, en_seed_base = 0x4B4E4B59u, en_track_ms, en_track_len_ms;
volatile uint16_t en_chord_pcs;
volatile uint8_t en_chord_root, en_voices, en_season;
volatile uint8_t en_src_inst[EN_NSRC], en_src_live;
volatile uint32_t en_field_w;
volatile uint8_t en_field_kind;
volatile float en_vu_l, en_vu_r;
volatile uint32_t en_now_ms, en_notes_played, en_tracks_played;
volatile en_logn_t EN_LOG[EN_NLOG];
volatile uint32_t en_log_w;
#ifdef EN_HOST
void (*en_dbg_note)(int bar, int tick, int note, float vel, int role, int dur_ticks);
void (*en_dbg_chord)(int bar, int tick, int root_pc, uint16_t pcs);
int en_dbg_nfields(void) { return NFIELD; }
int en_dbg_field(int i, uint16_t *chords, int *nch, uint16_t *pent)
{
    const fld_t *f = &FIELDS[i % NFIELD];
    int k, j;
    *nch = f->n;
    for (k = 0; k < f->n; k++) {
        chords[k] = 0;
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
static float rnd(void) { return (float)(xs(&frng) >> 8) * (1.0f / 16777216.0f); }      /* the field's own */
static inline float noise(void) { return (float)(int32_t)xs(&nrng) * (1.0f / 2147483648.0f); }
static float pf(int p) { return (float)par[p] * 0.01f; }

#define SN 1024
static float SINT[SN + 1];
static float WSAW[SN + 1] EN_POOL, WHOL[SN + 1] EN_POOL;   /* the pads' waves: a soft saw, a hollow (odd) one */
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
/* a struck or blown note. Bars and bells: up to NM modes, each a two-pole resonator ringing down from a sine's
 * start (y = c y1 - r2 y2). The electric piano: one FM pair (the index falling fast: bright, then round) and two
 * modes for its bell-like attack. The flute: an oscillator with its second and third harmonics, a vibrato that
 * fades in, breath and a chiff. The envelope: the attack (a mallet's, a breath's) and the damper or release */
#define NV 16
#define NM 4
#define BLK 256
typedef struct {
    float y1[NM], y2[NM], c[NM], r2[NM], lvl[NM], rb[NM];
    float ph, inc, ix, ix_d, ix_f, amp, amp_d;
    float vph, vinc, vdep, blp, bhp, chiff;
    float env, env_t, env_k, rel_k, gl, gr;
    int32_t gate;                                /* samples the note is held; < 0 held by the player; 0 let go */
    uint32_t age, cnt;
    uint8_t on, nm, inst, part, note, damped, player;
} v_t;
static v_t vv[NV];
static uint32_t v_clock;
static float vb[BLK];
static const float IGAIN[I_N] = {0.42f, 0.46f, 0.36f, 0.25f, 0.27f, 0.34f};   /* the instruments' levels */
static const uint8_t I_LO[I_N] = {40, 45, 53, 72, 67, 60}, I_HI[I_N] = {91, 96, 89, 100, 100, 96};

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

static void key_on(int note, float vel, int32_t gate, int inst, int part, int src, float pan)
{
    v_t *v = 0;
    int i;
    float f0, tone = pf(P_TONE), h, a, t1 = 1.0f, lowest = 1e9f, w = pf(P_WIDTH);
    if ((unsigned)inst >= I_N)
        inst = I_EP;
    while (note < I_LO[inst])
        note += 12;
    while (note > I_HI[inst])
        note -= 12;
    vel = fm_clampf(vel, 0.02f, 1.0f);
    for (i = 0; i < NV; i++)                     /* the same bar struck again: the old sound let go, quickly */
        if (vv[i].on && vv[i].note == note && vv[i].inst == inst && !vv[i].damped)
            damp(&vv[i], 1.0f - tau(0.03f));
    for (i = 0; i < NV; i++)
        if (!vv[i].on) {
            v = &vv[i];
            break;
        }
    if (!v)                                      /* else the quietest (let go ones first) */
        for (i = 0; i < NV; i++) {
            float l = (vv[i].nm ? vv[i].lvl[0] : vv[i].amp) * vv[i].env * (vv[i].gate == 0 ? 0.5f : 1.0f) *
                      (vv[i].player ? 4.0f : 1.0f);
            if (l < lowest) {
                lowest = l;
                v = &vv[i];
            }
        }
    f0 = mtof((float)note);
    h = 0.25f + 0.75f * tone * (0.4f + 0.6f * vel);   /* the mallet's hardness */
    a = 0.05f + 0.95f * fm_powf(vel, 1.5f);
    v->nm = 0;
    v->amp = 0.0f;
    v->amp_d = 1.0f;
    v->ix = v->ix_f = 0.0f;
    v->ix_d = 1.0f;
    v->chiff = 0.0f;
    v->env = 0.0f;
    v->env_t = 1.0f;
    v->rel_k = 0.0f;
    switch (inst) {
    case I_EP:
        v->inc = f0 / EN_SR;
        v->ph = 0.0f;
        v->ix = (0.05f + 0.19f * tone) * (0.35f + 0.65f * vel);   /* (turns) */
        v->ix_f = 0.025f + 0.03f * tone;
        v->ix_d = tau(0.32f);
        t1 = fm_clampf(7.5f * fm_exp2f(-((float)note - 57.0f) * (1.0f / 20.0f)), 1.6f, 10.0f);
        v->amp = a;
        v->amp_d = fm_expf(-6.9078f / (t1 * EN_SR));
        add_mode(v, f0 * 3.0f, a * (0.04f + 0.10f * tone) * vel, 0.45f);
        add_mode(v, f0 * 7.0f, a * 0.05f * tone * vel, 0.08f);
        v->env_k = 1.0f - tau(0.002f);
        v->rel_k = 1.0f - tau(0.22f);
        break;
    case I_MAR:
        t1 = fm_clampf(2.4f * fm_exp2f(-((float)note - 48.0f) * (1.0f / 20.0f)), 0.45f, 3.0f);
        add_mode(v, f0, a, t1);
        add_mode(v, f0 * 3.99f, a * 0.22f * h, t1 * 0.28f);
        add_mode(v, f0 * 9.95f, a * 0.07f * h * h, t1 * 0.09f);
        v->env_k = 1.0f - tau(0.0015f + 0.004f * (1.0f - tone));
        break;
    case I_VIB:
        t1 = fm_clampf(9.0f * fm_exp2f(-((float)note - 53.0f) * (1.0f / 18.0f)), 2.5f, 10.0f);
        add_mode(v, f0, a, t1);
        add_mode(v, f0 * 4.0f, a * 0.28f * h, t1 * 0.22f);
        add_mode(v, f0 * 10.0f, a * 0.06f * h, t1 * 0.06f);
        v->env_k = 1.0f - tau(0.0015f);
        v->rel_k = 1.0f - tau(0.16f);
        break;
    case I_BELL: {
        float tl = fm_clampf(fm_exp2f(-((float)note - 72.0f) * (1.0f / 24.0f)), 0.5f, 1.6f);
        t1 = 7.0f * tl;
        add_mode(v, f0, a, t1);
        add_mode(v, f0 * 2.003f, a * 0.42f, 4.5f * tl);
        add_mode(v, f0 * 3.0f, a * 0.16f * h, 2.0f * tl);
        add_mode(v, f0 * 4.19f, a * 0.10f * h, 1.1f * tl);
        v->env_k = 1.0f - tau(0.001f);
        break;
    }
    case I_GLASS: {
        float tl = fm_clampf(fm_exp2f(-((float)note - 72.0f) * (1.0f / 24.0f)), 0.5f, 1.6f);
        t1 = 5.0f * tl;
        add_mode(v, f0, a, t1);
        add_mode(v, f0 * 2.32f, a * 0.33f, 2.6f * tl);
        add_mode(v, f0 * 4.25f, a * 0.16f * h, 1.3f * tl);
        add_mode(v, f0 * 6.63f, a * 0.07f * h, 0.7f * tl);
        v->env_k = 1.0f - tau(0.004f);
        break;
    }
    default:                                     /* the flute */
        v->inc = f0 / EN_SR;
        v->ph = 0.0f;
        v->amp = a * 0.8f;
        v->amp_d = tau(9.0f);
        v->vph = frand();
        v->vinc = (4.6f + 0.8f * frand()) / EN_SR;
        v->vdep = 0.0f;
        v->chiff = 0.22f * a * (0.5f + tone);
        v->blp = v->bhp = 0.0f;
        t1 = 3.0f;
        v->env_k = 1.0f - tau(0.05f + 0.08f * (1.0f - vel));
        v->rel_k = 1.0f - tau(0.13f);
        break;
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
        l->on = en_now_ms ? en_now_ms : 1u;
        l->tau = (uint16_t)fm_minf(t1 * (1000.0f / 6.9078f), 60000.0f);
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
/* a pad note: two soft saws (or hollow waves) a few cents apart, one to each side, swelling in and out (the
 * envelope squared: a slow start); the bass: a sine with a little of its octave. The pads go through a gentle
 * low-pass that breathes */
#define NPV 10
typedef struct {
    float p1, p2, i1, i2, env, env_t, env_k, lv;
    uint8_t on, note, bass;
} pd_t;
static pd_t pdv[NPV];
static int pad_type;                             /* the piece's: 0 none, 1 warm, 2 hollow */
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
    float att = 1.6f + 1.2f * (1.0f - pf(P_DENSITY)), lv = pad_type ? 1.0f : 0.0f;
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
            pad_off(p, 2.5f);
    }
    for (k = -1; k < n; k++) {
        int note = k < 0 ? bass : vc[k], have = 0;
        if (note <= 0)
            continue;
        for (i = 0; i < NPV; i++)
            have |= pdv[i].on && pdv[i].env_t > 0.0f && pdv[i].note == note && pdv[i].bass == (k < 0);
        if (!have) {
            if (k < 0)
                pad_on(note, 1, 1.0f, 0.12f);
            else if (lv > 0.0f)
                pad_on(note, 0, lv, att);
        }
    }
}

/* -------------------------------------------------------------- field --- */
/* the garden around the music, by season: components' levels (brook, birds, frogs, crickets, wind, drips) */
enum { FC_BROOK, FC_BIRD, FC_FROG, FC_CRICK, FC_WIND, FC_DRIP, FC_N };
static const float SEASON_LV[4][FC_N] = {
    {1.0f, 1.0f, 0.0f, 0.0f, 0.15f, 0.0f},
    {0.55f, 0.6f, 1.0f, 0.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f},
    {0.0f, 0.0f, 0.0f, 0.0f, 0.55f, 1.0f},
};
/* birdsong: syllables (ms, from Hz, to Hz, level %, the gap after it in 10 ms) */
typedef struct {
    uint16_t ms, f0, f1;
    uint8_t amp, gap;
} syl_t;
static const syl_t S_WARBLER[] = {{850, 1080, 1160, 80, 18}, {110, 1500, 2150, 70, 4}, {90, 2500, 2250, 70, 3},
                                  {420, 2950, 1850, 85, 0}};
static const syl_t S_VALLEY[] = {{150, 2600, 2000, 70, 6}, {150, 2650, 1950, 72, 6}, {150, 2600, 2000, 74, 6},
                                 {150, 2650, 1950, 72, 6}, {180, 2600, 1900, 70, 0}};
static const syl_t S_SPARROW[] = {{65, 4100, 3100, 70, 14}, {60, 3900, 3000, 65, 16}, {70, 4200, 3200, 70, 0}};
static const syl_t S_WHITEEYE[] = {{45, 4300, 3700, 60, 3}, {50, 3600, 4400, 60, 3}, {40, 4500, 3900, 60, 3},
                                   {55, 3800, 4600, 65, 3}, {45, 4400, 3600, 60, 3}, {60, 3700, 4300, 60, 3},
                                   {50, 4600, 3800, 55, 0}};
static const syl_t S_DOVE[] = {{380, 560, 520, 80, 12}, {300, 560, 500, 70, 30}, {380, 600, 540, 80, 12},
                               {320, 600, 520, 70, 0}};
static struct {
    float g, lv[FC_N];
    int season;
    /* the brook: two band-passed noises wandering, bubbles rising */
    float b_lo[2], b_bd[2], b_f, b_ft, b_a, b_at;
    int32_t b_next, bub_next;
    struct {
        float ph, inc, rise, a, d, pl, pr;
    } bub[4];
    /* a bird */
    const syl_t *song;
    int nsyl, si;
    int32_t st, slen, sgap, bird_next;
    float bph, bamp, bpl, bpr;
    /* frogs */
    struct {
        float y1, y2, c, r2, pl, pr, a;
        int32_t t, clen, cgap, pp, ncroak, next;
    } frog[2];
    /* crickets */
    struct {
        float ph, inc, aph, ainc, a, env, pl, pr;
        int32_t t, len, next;
    } cr[2];
    /* the wind and the leaves */
    float w_lo[2], w_bd[2], gust, gust_t, lf_hp, lf_lp, lf_e;
    int32_t w_next;
    /* drips in a buried jar */
    struct {
        float y1[3], y2[3], c[3], r2[3], pl, pr;
        uint8_t on;
    } dr[3];
    int32_t dr_next;
    int key, pent[5];
} fd;

static void fd_event(int kind)
{
    en_field_kind = (uint8_t)kind;
    BARRIER();
    en_field_w = en_field_w + 1u;
}
static int32_t secs(float s) { return (int32_t)(s * EN_SR); }
static void fd_pan(float *pl, float *pr, float p)
{
    *pl = 0.5f - 0.5f * p;
    *pr = 0.5f + 0.5f * p;
}

static void bird_start(void)
{
    float u = rnd();
    if (fd.season == 1) {                        /* summer: a dove, far off */
        fd.song = S_DOVE;
        fd.nsyl = NA(S_DOVE);
        fd.bamp = 0.05f;
    } else if (u < 0.36f) {
        int valley = rnd() < 0.3f;
        fd.song = valley ? S_VALLEY : S_WARBLER;
        fd.nsyl = valley ? NA(S_VALLEY) : NA(S_WARBLER);
        fd.bamp = 0.035f + 0.02f * rnd();
    } else if (u < 0.68f) {
        fd.song = S_WHITEEYE;
        fd.nsyl = NA(S_WHITEEYE);
        fd.bamp = 0.018f + 0.01f * rnd();
    } else {
        fd.song = S_SPARROW;
        fd.nsyl = NA(S_SPARROW);
        fd.bamp = 0.02f + 0.012f * rnd();
    }
    fd.si = 0;
    fd.st = 0;
    fd.slen = secs((float)fd.song[0].ms * 0.001f * (0.92f + 0.16f * rnd()));
    fd.sgap = 0;
    fd_pan(&fd.bpl, &fd.bpr, rnd() * 1.6f - 0.8f);
    fd_event(FK_BIRD);
}

static void drip_start(void)
{
    int i, k, note;
    float f, amp = 0.05f + 0.03f * rnd();
    static const float MR[3] = {1.0f, 2.71f, 5.36f}, MA[3] = {1.0f, 0.4f, 0.22f}, MT[3] = {1.5f, 0.7f, 0.3f};
    for (i = 0; i < 3 && fd.dr[i].on; i++)
        ;
    if (i == 3)
        i = (int)(rnd() * 2.99f);
    note = in_rng(fd.key + fd.pent[(int)(rnd() * 4.99f)], 84);
    f = mtof((float)note);
    for (k = 0; k < 3; k++) {
        float r = fm_expf(-6.9078f / (MT[k] * EN_SR)), w = FM_TWO_PI * f * MR[k] / EN_SR, s = fm_sinf(w * 0.5f);
        fd.dr[i].c[k] = 2.0f * r * (1.0f - 2.0f * s * s);
        fd.dr[i].r2[k] = r * r;
        fd.dr[i].y1[k] = amp * MA[k] * fm_sinf(w);
        fd.dr[i].y2[k] = 0.0f;
    }
    fd_pan(&fd.dr[i].pl, &fd.dr[i].pr, rnd() * 1.2f - 0.6f);
    fd.dr[i].on = 1;
    fd_event(FK_DRIP);
}

static void fd_init(void)
{
    int i;
    __builtin_memset(&fd, 0, sizeof fd);
    fd.b_f = fd.b_ft = 1200.0f;
    fd.b_a = fd.b_at = 0.8f;
    fd.bird_next = secs(2.0f);
    for (i = 0; i < 2; i++) {
        fd.frog[i].next = secs(1.0f + 3.0f * (float)i);
        fd.cr[i].next = secs(0.5f + 0.7f * (float)i);
    }
    fd.pent[0] = 0, fd.pent[1] = 2, fd.pent[2] = 4, fd.pent[3] = 7, fd.pent[4] = 9;
}

/* the field into fl/fr (n samples): each component only while it has a level */
static float fl[BLK], fr[BLK];
static void render_field(uint32_t n)
{
    uint32_t j;
    int i, c;
    float gk = fm_minf((float)n / (EN_SR * 1.5f), 1.0f);
    int season = par[P_SEASON] & 3;
    fd.season = season;
    en_season = (uint8_t)season;
    fd.g += ((en_playing ? 1.0f : 0.0f) - fd.g) * fm_minf((float)n / (EN_SR * 0.6f), 1.0f);
    for (c = 0; c < FC_N; c++)
        fd.lv[c] += (SEASON_LV[season][c] - fd.lv[c]) * gk * 0.5f;
    for (j = 0; j < n; j++)
        fl[j] = fr[j] = 0.0f;
    if (fd.g < 1e-4f)
        return;
    /* the brook */
    if (fd.lv[FC_BROOK] > 1e-3f) {
        float F, a, q = 1.3f;
        if ((fd.b_next -= (int32_t)n) <= 0) {
            fd.b_ft = 700.0f + 1300.0f * rnd();
            fd.b_at = 0.55f + 0.45f * rnd();
            fd.b_next = secs(0.3f + 0.9f * rnd());
        }
        fd.b_f += (fd.b_ft - fd.b_f) * 0.04f;
        fd.b_a += (fd.b_at - fd.b_a) * 0.02f;
        F = 2.0f * fm_sinf(FM_PI * fd.b_f / EN_SR);
        a = fd.b_a * 0.075f * fd.lv[FC_BROOK];
        for (i = 0; i < 2; i++) {
            float lo = fd.b_lo[i], bd = fd.b_bd[i], *o = i ? fr : fl, F2 = F * (i ? 1.13f : 1.0f);
            for (j = 0; j < n; j++) {
                float hp = noise() - lo - q * bd;
                bd += F2 * hp;
                lo += F2 * bd;
                o[j] += bd * a;
            }
            fd.b_lo[i] = fm_flush(lo);
            fd.b_bd[i] = fm_flush(bd);
        }
        if ((fd.bub_next -= (int32_t)n) <= 0) {  /* a bubble */
            for (i = 0; i < 4 && fd.bub[i].a > 1e-4f; i++)
                ;
            if (i < 4) {
                float dur = 0.02f + 0.04f * rnd(), f0 = 600.0f * fm_exp2f(2.0f * rnd());
                fd.bub[i].ph = 0.0f;
                fd.bub[i].inc = f0 / EN_SR;
                fd.bub[i].rise = fm_exp2f((0.4f + 0.6f * rnd()) / (dur * EN_SR));
                fd.bub[i].a = (0.012f + 0.03f * rnd()) * fd.lv[FC_BROOK];
                fd.bub[i].d = tau(dur * 0.5f);
                fd_pan(&fd.bub[i].pl, &fd.bub[i].pr, rnd() * 1.4f - 0.7f);
            }
            fd.bub_next = secs(-fm_logf(rnd() + 1e-4f) * (season == 0 ? 0.11f : 0.2f));
        }
        for (i = 0; i < 4; i++) {
            float ph = fd.bub[i].ph, inc = fd.bub[i].inc, ri = fd.bub[i].rise, ba = fd.bub[i].a, d = fd.bub[i].d;
            float pl = fd.bub[i].pl, pr = fd.bub[i].pr;
            if (ba < 1e-4f)
                continue;
            for (j = 0; j < n; j++) {
                float o = sn(ph) * ba;
                ph = wrap1(ph + inc);
                inc *= ri;
                ba *= d;
                fl[j] += o * pl;
                fr[j] += o * pr;
            }
            fd.bub[i].ph = ph, fd.bub[i].inc = fm_minf(inc, 0.2f), fd.bub[i].a = ba;
        }
    }
    /* a bird */
    if (fd.lv[FC_BIRD] > 1e-3f) {
        if (!fd.song && (fd.bird_next -= (int32_t)n) <= 0)
            bird_start();
        if (fd.song) {
            const syl_t *s = &fd.song[fd.si];
            float a = fd.bamp * fd.lv[FC_BIRD] * (float)s->amp * 0.01f, ph = fd.bph;
            float il = 1.0f / (float)(fd.slen > 0 ? fd.slen : 1);
            for (j = 0; j < n; j++) {
                if (fd.sgap > 0) {
                    if (--fd.sgap == 0) {
                        if (++fd.si >= fd.nsyl) {
                            fd.song = 0;
                            fd.bird_next = secs((season == 1 ? 14.0f : 3.0f) + (season == 1 ? 22.0f : 10.0f) * rnd());
                            break;
                        }
                        s = &fd.song[fd.si];
                        fd.st = 0;
                        fd.slen = secs((float)s->ms * 0.001f * (0.92f + 0.16f * rnd()));
                        il = 1.0f / (float)(fd.slen > 0 ? fd.slen : 1);
                        a = fd.bamp * fd.lv[FC_BIRD] * (float)s->amp * 0.01f;
                    }
                    continue;
                }
                {
                    float x = (float)fd.st * il, f = (float)s->f0 + (float)((int)s->f1 - (int)s->f0) * x, e, o;
                    if (s->ms > 300 && s->f0 > 2000)
                        f *= 1.0f + 0.025f * sn((float)fd.st * (26.0f / EN_SR));   /* the call's warble */
                    e = x < 0.15f ? x * (1.0f / 0.15f) : x > 0.7f ? (1.0f - x) * (1.0f / 0.3f) : 1.0f;
                    o = (sn(ph) + 0.1f * sn(wrap1(ph * 2.0f))) * a * e;
                    ph = wrap1(ph + f * (1.0f / EN_SR));
                    fl[j] += o * fd.bpl;
                    fr[j] += o * fd.bpr;
                    if (++fd.st >= fd.slen) {
                        fd.sgap = (int32_t)s->gap * 441 + 1;
                        if (s->gap == 0)
                            fd.sgap = 1;
                    }
                }
            }
            fd.bph = ph;
        }
    }
    /* frogs: croaks, a pulse train through a resonator */
    if (fd.lv[FC_FROG] > 1e-3f)
        for (i = 0; i < 2; i++) {
            float y1 = fd.frog[i].y1, y2 = fd.frog[i].y2, cc = fd.frog[i].c, r2 = fd.frog[i].r2;
            float a = fd.frog[i].a * fd.lv[FC_FROG];
            if (fd.frog[i].ncroak <= 0) {
                if ((fd.frog[i].next -= (int32_t)n) <= 0) {
                    float f = 650.0f + 450.0f * rnd(), r = fm_expf(-6.9078f / (0.025f * EN_SR));
                    float w = FM_TWO_PI * f / EN_SR, s = fm_sinf(w * 0.5f);
                    fd.frog[i].c = 2.0f * r * (1.0f - 2.0f * s * s);
                    fd.frog[i].r2 = r * r;
                    fd.frog[i].ncroak = 3 + (int)(rnd() * 5.0f);
                    fd.frog[i].clen = secs(0.08f + 0.05f * rnd());
                    fd.frog[i].cgap = secs(0.17f + 0.12f * rnd());
                    fd.frog[i].pp = secs(1.0f / (55.0f + 25.0f * rnd()));
                    fd.frog[i].t = 0;
                    fd.frog[i].a = 0.0065f + 0.004f * rnd();
                    fd_pan(&fd.frog[i].pl, &fd.frog[i].pr, i ? 0.55f : -0.5f);
                    fd.frog[i].next = secs(2.0f + 6.0f * rnd());
                    fd_event(FK_FROG);
                }
                if (fd.frog[i].ncroak <= 0 && fm_fabsf(y1) < 1e-6f)
                    continue;
            }
            for (j = 0; j < n; j++) {
                float x = 0.0f, y;
                if (fd.frog[i].ncroak > 0) {
                    int32_t t = fd.frog[i].t++;
                    if (t < fd.frog[i].clen && t % fd.frog[i].pp == 0)
                        x = a;
                    if (t >= fd.frog[i].clen + fd.frog[i].cgap) {
                        fd.frog[i].t = 0;
                        fd.frog[i].ncroak--;
                    }
                }
                y = cc * y1 - r2 * y2 + x;
                y2 = y1;
                y1 = y;
                fl[j] += y * fd.frog[i].pl;
                fr[j] += y * fd.frog[i].pr;
            }
            fd.frog[i].y1 = fm_flush(y1), fd.frog[i].y2 = fm_flush(y2);
        }
    /* bell crickets: a high ring, shimmering, on and off */
    if (fd.lv[FC_CRICK] > 1e-3f)
        for (i = 0; i < 2; i++) {
            float ph = fd.cr[i].ph, inc = fd.cr[i].inc, aph = fd.cr[i].aph, ainc = fd.cr[i].ainc, env = fd.cr[i].env;
            float a = fd.cr[i].a * fd.lv[FC_CRICK], ek = 1.0f - tau(0.03f);
            if (fd.cr[i].len <= 0 && (fd.cr[i].next -= (int32_t)n) <= 0) {
                fd.cr[i].len = secs(0.35f + 0.5f * rnd());
                fd.cr[i].t = 0;
                fd.cr[i].inc = (4300.0f + 450.0f * rnd() + (float)i * 180.0f) / EN_SR;
                fd.cr[i].ainc = (30.0f + 14.0f * rnd()) / EN_SR;
                fd.cr[i].a = 0.008f + 0.004f * rnd();
                fd_pan(&fd.cr[i].pl, &fd.cr[i].pr, i ? 0.6f : -0.45f);
                fd.cr[i].next = secs(0.5f + 1.2f * rnd());
                inc = fd.cr[i].inc, ainc = fd.cr[i].ainc, a = fd.cr[i].a * fd.lv[FC_CRICK];
                if (i == 0)
                    fd_event(FK_CRICKET);
            }
            if (fd.cr[i].len <= 0 && env < 1e-4f)
                continue;
            for (j = 0; j < n; j++) {
                float am = 0.55f + 0.45f * sn(aph), o;
                env += ((fd.cr[i].t < fd.cr[i].len ? 1.0f : 0.0f) - env) * ek;
                o = sn(ph) * am * env * a;
                ph = wrap1(ph + inc);
                aph = wrap1(aph + ainc);
                fd.cr[i].t++;
                fl[j] += o * fd.cr[i].pl;
                fr[j] += o * fd.cr[i].pr;
            }
            if (fd.cr[i].t >= fd.cr[i].len)
                fd.cr[i].len = 0;
            fd.cr[i].ph = ph, fd.cr[i].aph = aph, fd.cr[i].env = env;
        }
    /* the wind (and in autumn, leaves) */
    if (fd.lv[FC_WIND] > 1e-3f) {
        float F, a, leaves = season == 2 ? 1.0f : 0.0f, la;
        if ((fd.w_next -= (int32_t)n) <= 0) {
            fd.gust_t = 0.1f + 0.9f * rnd() * rnd();
            fd.w_next = secs(2.0f + 5.0f * rnd());
            if (fd.gust_t > 0.55f)
                fd_event(FK_GUST);
        }
        fd.gust += (fd.gust_t - fd.gust) * fm_minf((float)n / (EN_SR * 1.6f), 1.0f);
        F = 2.0f * fm_sinf(FM_PI * (season == 3 ? 170.0f + 420.0f * fd.gust : 240.0f + 820.0f * fd.gust) / EN_SR);
        a = fd.lv[FC_WIND] * 0.075f * (0.25f + 0.75f * fd.gust);
        for (i = 0; i < 2; i++) {
            float lo = fd.w_lo[i], bd = fd.w_bd[i], *o = i ? fr : fl, F2 = F * (i ? 0.93f : 1.0f);
            for (j = 0; j < n; j++) {
                float hp = noise() - lo - 1.6f * bd;
                bd += F2 * hp;
                lo += F2 * bd;
                o[j] += lo * a;
            }
            fd.w_lo[i] = fm_flush(lo), fd.w_bd[i] = fm_flush(bd);
        }
        if (leaves > 0.0f) {                     /* a rustle: high noise, flickering with the gusts */
            fd.lf_e = fd.gust * fd.gust * (0.2f + 0.8f * rnd());
            la = fd.lf_e * 0.04f * fd.lv[FC_WIND];
            for (j = 0; j < n; j++) {
                float x = noise();
                fd.lf_lp += (x - fd.lf_lp) * 0.5f;
                fd.lf_hp += (fd.lf_lp - fd.lf_hp) * 0.25f;
                x = (fd.lf_lp - fd.lf_hp) * la;
                fl[j] += x * (j & 1 ? 0.7f : 1.0f);
                fr[j] += x * (j & 1 ? 1.0f : 0.7f);
            }
        }
    }
    /* drips in the jar: tuned to the piece, ringing */
    if (fd.lv[FC_DRIP] > 1e-3f) {
        if ((fd.dr_next -= (int32_t)n) <= 0) {
            drip_start();
            fd.dr_next = rnd() < 0.15f ? secs(4.0f + 5.0f * rnd()) : secs(0.5f + 1.9f * rnd());
        }
        for (i = 0; i < 3; i++) {
            int k;
            float lvd = fd.lv[FC_DRIP];
            if (!fd.dr[i].on)
                continue;
            for (k = 0; k < 3; k++) {
                float y1 = fd.dr[i].y1[k], y2 = fd.dr[i].y2[k], cc = fd.dr[i].c[k], r2 = fd.dr[i].r2[k];
                float pl = fd.dr[i].pl * lvd, pr = fd.dr[i].pr * lvd;
                for (j = 0; j < n; j++) {
                    float y = cc * y1 - r2 * y2;
                    y2 = y1;
                    y1 = y;
                    fl[j] += y * pl;
                    fr[j] += y * pr;
                }
                fd.dr[i].y1[k] = y1, fd.dr[i].y2[k] = y2;
            }
            if (fm_fabsf(fd.dr[i].y1[0]) + fm_fabsf(fd.dr[i].y2[0]) < 2e-6f)
                fd.dr[i].on = 0;
        }
    }
    for (j = 0; j < n; j++) {
        fl[j] *= fd.g;
        fr[j] *= fd.g;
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
/* the chorus: a short line, two taps swaying in quadrature */
#define CH_N 1024
static float ch_buf[CH_N] EN_POOL;
static int ch_w;
static float ch_ph;
/* the echo: ping-pong, 16-bit, up to 0.74 s */
#define EC_N 32768
static int16_t ec_bl[EC_N] EN_POOL, ec_br[EC_N] EN_POOL;
static int ec_w;
static float ec_lpl, ec_lpr, ec_len = 20000.0f, ec_len_t = 20000.0f;

/* -------------------------------------------------------- the sequence --- */
#define NEV 128
enum { E_KEY, E_CHORD };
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
#define NLOOP 5
typedef struct {
    int8_t d[6], d0[6];                          /* the steps now, and as first stated */
    uint8_t n, at[6], len[6];
    uint8_t inst, part, src;
    int8_t oct;
    float per, next, vel, pan;
    int reps;
} loop_t;
static struct {
    int idiom, fi, reg, mode;
    const fld_t *f;
    int pent[5];
    uint8_t stable;                              /* the pentatonic's steps in the tonic triad (bit) */
    int meter, tbar, hr;                         /* beats a bar, ticks a bar; the harmony's pace (bars x) */
    float spt;                                   /* samples a tick */
    int bar, nbars, intro, coda;
    int cyc;                                     /* bars of a turn through the chords */
    int chi;                                     /* the chord sounding (index) */
    int lh[5], nlh;                              /* the pads' last voicing (voice leading) */
    int8_t vc[4];
    int nvc, bass;
    int nsec, sec_at[12];
    uint8_t sec_mask[12], sec_bell[12];
    loop_t lp[NLOOP];
    int nloop, base;
    int ia, ib, ibell;
    /* Postcard: the main motif (its final gesture) */
    int mm;
    /* Song: the phrases (A, A', B, B'), the form, the chords' pattern */
    int8_t sp[4][6];
    const mot_t *spa, *spb;
    int sform[16], nform, acc;
    float hum_ms;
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

/* the bar's time: samples from its start to a tick, the bar slowing through (rit) */
static float bar_spt, bar_rit;
static int32_t at_tick(float t) { return (int32_t)((t + bar_rit * t * t / (2.0f * (float)pc.tbar)) * bar_spt); }
static int32_t dur(float from, float len) { return at_tick(from + len) - at_tick(from); }
static int32_t hum(void) { return (int32_t)((frand() * 2.0f - 1.0f) * pc.hum_ms * 44.1f); }

static void note_at(float tick, int note, float vel, float len_ticks, int inst, int part, int src, float pan)
{
    ev_t *e;
    int32_t g = dur(tick, len_ticks);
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
static int part_of(int inst) { return inst == I_BELL || inst == I_GLASS ? PT_BELL : PT_MOTIF; }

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

/* the chord for a bar (index into the field): the cycle from the body's start, the tonic before it and after */
static int chord_for(int b)
{
    int t, k;
    if (b < pc.intro || b >= pc.coda)
        return 0;
    t = (b - pc.intro) % pc.cyc;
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
    uint16_t m = 0;
    int i;
    for (i = 0; i < c->n; i++)
        m |= (uint16_t)(1u << ((en_key + c->pc[i]) % 12));
    return m;
}
/* the chord voiced for the pads: its notes but the bass's (four at most: the fifth goes first), the bass low */
static void chord_voice(int k)
{
    const chd_t *c = &pc.f->ch[k];
    int cand[6], rel[6], n = 0, i, out[5], bpc = (en_key + c->bass) % 12;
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
    voice_lead(cand, n, 55, 77, out);
    for (i = 0; i < n; i++)
        pc.vc[i] = (int8_t)out[i];
    pc.nvc = n;
    pc.bass = in_rng(bpc, 36);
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
static void sec_add(int at, uint8_t mask, uint8_t bell)
{
    if (pc.nsec >= 12)
        return;
    pc.sec_at[pc.nsec] = at;
    pc.sec_mask[pc.nsec] = mask;
    pc.sec_bell[pc.nsec] = bell;
    pc.nsec++;
}

/* ------------------------------------------------------------- loops --- */
static void loop_set(loop_t *l, const mot_t *m, int inst, int src, int oct, float per, float next, float vel,
                     float pan)
{
    int k;
    l->n = m->n;
    for (k = 0; k < m->n; k++) {
        l->d[k] = l->d0[k] = m->d[k];
        l->at[k] = m->at[k];
        l->len[k] = m->len[k];
    }
    l->inst = (uint8_t)inst;
    l->part = (uint8_t)part_of(inst);
    l->src = (uint8_t)src;
    l->oct = (int8_t)oct;
    l->per = per;
    l->next = next;
    l->vel = vel;
    l->pan = pan;
    l->reps = 0;
}
static void loop_pat(loop_t *l, const pat_t *p, int inst, int src, int oct, float next, float vel, float pan,
                     int len8)
{
    mot_t m;
    int k;
    m.n = p->n;
    for (k = 0; k < p->n; k++) {
        m.d[k] = p->d[k];
        m.at[k] = (uint8_t)(p->at[k] * 6);
        m.len[k] = (uint8_t)(len8 * 6);
    }
    loop_set(l, &m, inst, src, oct, (float)p->L * 0.5f, next, vel, pan);
}
/* a repeat begins: now and then one note moves a step (and stays moved a while), now and then all go back */
static void loop_vary(loop_t *l)
{
    float ch = pf(P_CHANGE);
    int k;
    if (l->n < 2 || l->reps < 3)
        return;
    if (trand() < 0.03f + ch * 0.2f) {
        k = 1 + tirand(l->n - 1);
        l->d[k] = (int8_t)(l->d0[k] + (trand() < 0.5f ? -1 : 1));
        if (k == l->n - 1 && pc.idiom != ID_PHASE)
            l->d[k] = (int8_t)stable_near(l->d[k]);
    } else if (trand() < 0.08f) {
        for (k = 0; k < l->n; k++)
            l->d[k] = l->d0[k];
    }
}
/* every loop's repeats beginning in bar b, if its section has it */
static void loops_bar(int b)
{
    int i, k;
    float b0 = (float)b * (float)pc.meter, b1 = b0 + (float)pc.meter;
    uint8_t live = 0;
    for (i = 0; i < pc.nloop; i++) {
        loop_t *l = &pc.lp[i];
        while (l->next < b1) {
            float at = l->next;
            int sb = (int)(at / (float)pc.meter), s = sec_of(sb);
            l->next += l->per;
            if (sb >= pc.coda || !(pc.sec_mask[s] >> i & 1u))
                continue;
            live |= (uint8_t)(1u << l->src);
            if (pc.idiom != ID_FLOAT || pc.sec_at[s] > 0)
                loop_vary(l);
            for (k = 0; k < l->n; k++) {
                int note = scale_note(l->d[k] + 5 * l->oct, pc.base);
                float tick = (at - b0) * (float)TPB + (float)l->at[k];
                float v = l->vel * (k == 0 ? 1.0f : 0.86f) * (l->reps == 0 ? 0.8f : 1.0f) * (0.92f + 0.14f * frand());
                note_at(tick, note, v, (float)l->len[k], l->inst, l->part, l->src, l->pan);
            }
            l->reps++;
        }
        if (b < pc.coda && (pc.sec_mask[sec_of(b)] >> i & 1u))
            live |= (uint8_t)(1u << l->src);
    }
    en_src_live = live | (pc.sec_bell[sec_of(b)] ? (uint8_t)(1u << SRC_BELL) : 0u);
}

/* --------------------------------------------------------------- bells --- */
/* now and then a bell on a colour tone of the chord (its ninth, seventh, third, fifth), high; sometimes a second */
static void bells_bar(int b, int change)
{
    static const int8_t PREF[6] = {2, 11, 10, 4, 3, 7};
    uint16_t m = chord_pcs(pc.chi);
    int rootpc = (en_key + pc.f->ch[pc.chi].root) % 12, cand[6], n = 0, i, note, lo;
    float p = 0.08f + 0.22f * pf(P_DENSITY) + (change ? 0.25f : 0.0f), t;
    if (b < pc.intro || b >= pc.coda || !pc.sec_bell[sec_of(b)] || trand() >= p)
        return;
    for (i = 0; i < 6; i++)
        if (m >> ((rootpc + PREF[i]) % 12) & 1u)
            cand[n++] = (rootpc + PREF[i]) % 12;
    if (!n)
        return;
    lo = pc.ibell == I_GLASS ? 79 : 84;
    note = in_rng(cand[tirand(n < 3 ? n : 3)], lo);
    t = change ? 0.0f : (float)(6 * tirand(pc.meter * 2));
    note_at(t, note, 0.30f + 0.14f * trand(), 48.0f, pc.ibell, PT_BELL, SRC_BELL, 0.45f);
    if (trand() < 0.35f) {                       /* a second, a chord tone a little below */
        int k, second = -1;
        for (k = 3; k <= 9 && second < 0; k++)
            if (m >> ((note - k) % 12) & 1u)
                second = note - k;
        if (second > 0)
            note_at(t + 18.0f, second, 0.24f + 0.1f * trand(), 48.0f, pc.ibell, PT_BELL, SRC_BELL, 0.3f);
    }
}

/* ------------------------------------------------------------ the idioms --- */
/* the close: the tonic chord (the chord logic), and a last gesture */
static void final_bar(int b)
{
    int k;
    if (b != pc.coda)
        return;
    switch (pc.idiom) {
    case ID_POST: {                              /* the motif's first notes, the last held on a stable one */
        const mot_t *m = &PM[pc.mm];
        int n = m->n > 2 ? 2 : m->n;
        for (k = 0; k < n; k++) {
            int d = k == n - 1 ? stable_near(m->d[k]) : m->d[k];
            note_at((float)m->at[k], scale_note(d, pc.base), 0.45f, k == n - 1 ? 72.0f : (float)m->len[k], pc.ia,
                    part_of(pc.ia), 0, -0.15f);
        }
        note_at(24.0f, scale_note(-5, pc.base), 0.35f, 72.0f, pc.ia, part_of(pc.ia), 2, -0.3f);
        note_at(36.0f, in_rng((en_key + pc.f->pent[1]) % 12, 84), 0.3f, 48.0f, pc.ibell, PT_BELL, SRC_BELL, 0.45f);
        break;
    }
    case ID_PHASE: {                             /* the low tonic, a rolled tonic chord above it, a bell */
        static const int8_t ROLL[4] = {0, 2, 3, 5};
        note_at(0.0f, scale_note(-5, pc.base), 0.5f, 48.0f, I_MAR, PT_PAD, 2, 0.0f);
        for (k = 0; k < 4; k++)
            if (pc.stable >> (ROLL[k] % 5) & 1u || k == 3)
                note_at((float)(3 * k), scale_note(stable_near(ROLL[k]), pc.base), 0.42f - 0.03f * (float)k, 48.0f,
                        pc.ia, part_of(pc.ia), 0, -0.2f + 0.15f * (float)k);
        note_at(24.0f, in_rng((en_key + pc.f->pent[1]) % 12, 84), 0.3f, 48.0f, pc.ibell, PT_BELL, SRC_BELL, 0.45f);
        break;
    }
    case ID_FLOAT:                               /* one soft low tonic */
        note_at(12.0f, scale_note(stable_near(0) - 5, pc.base), 0.38f, 72.0f, pc.ia, part_of(pc.ia), 0, -0.2f);
        break;
    default: {                                   /* the flute holds the tonic; the chord rolled */
        int last = pc.sp[0][(pc.spa->n) - 1];
        note_at(0.0f, scale_note(stable_near(last < 3 ? 0 : 5), pc.base), 0.48f, 84.0f, I_FLUTE, PT_MOTIF, 0, 0.1f);
        for (k = 0; k < pc.nvc; k++)
            note_at((float)(2 * k), pc.vc[k], 0.34f, 72.0f, pc.ib, PT_PAD, 2, -0.3f + 0.2f * (float)k);
        break;
    }
    }
}

/* Song: the flute's phrase k (0 A, 1 A', 2 B, 3 B') at bar b, and the answer two bars later: its last two notes an
 * octave up on the second voice */
static void song_phrase(int k, const mot_t *m, float t0)
{
    int i;
    for (i = 0; i < m->n; i++) {
        float v = (i == 0 ? 0.5f : 0.46f) + (pc.sp[k][i] >= 6 ? 0.08f : 0.0f);
        note_at(t0 + (float)m->at[i], scale_note(pc.sp[k][i], pc.base), v * (0.94f + 0.1f * frand()),
                (float)m->len[i], I_FLUTE, PT_MOTIF, 0, 0.1f);
    }
}
static void song_answer(int k, const mot_t *m, float t0)
{
    int i0 = m->n >= 2 ? m->n - 2 : 0, i;
    for (i = i0; i < m->n; i++)
        note_at(t0 + (i == i0 ? 12.0f : 36.0f), scale_note(pc.sp[k][i] + 5, pc.base), 0.32f, 48.0f, pc.ib,
                part_of(pc.ib), 1, -0.35f);
}
/* the chords on the second voice: rolled once a chord, broken, or sparse */
static void song_chords(int b, int change)
{
    int n = pc.nvc;
    float v = 0.25f;
    if (n < 3)
        return;
    switch (pc.acc) {
    case 0:                                      /* rolled, at each change */
        if (change) {
            int k;
            for (k = 0; k < n; k++)
                note_at((float)(3 * k), pc.vc[k], v - 0.02f * (float)k, 84.0f, pc.ib, PT_PAD, 2, -0.3f + 0.2f * (float)k);
        }
        break;
    case 1:                                      /* broken: low, then up, a bar */
        note_at(0.0f, pc.vc[0], v, 24.0f, pc.ib, PT_PAD, 2, -0.3f);
        note_at(18.0f, pc.vc[2], v * 0.85f, 18.0f, pc.ib, PT_PAD, 2, 0.1f);
        note_at(30.0f, pc.vc[n - 1], v * 0.8f, 18.0f, pc.ib, PT_PAD, 2, 0.3f);
        break;
    default:                                     /* sparse: two notes a bar, alternating */
        if (b & 1) {
            note_at(12.0f, pc.vc[1], v * 0.9f, 36.0f, pc.ib, PT_PAD, 2, 0.0f);
            note_at(36.0f, pc.vc[n - 1], v * 0.8f, 24.0f, pc.ib, PT_PAD, 2, 0.3f);
        } else {
            note_at(0.0f, pc.vc[0], v, 36.0f, pc.ib, PT_PAD, 2, -0.3f);
            note_at(24.0f, pc.vc[2], v * 0.85f, 36.0f, pc.ib, PT_PAD, 2, 0.1f);
        }
        break;
    }
}
static void song_bar(int b, int change)
{
    int pos, per, w, k;
    if (b < pc.coda)
        song_chords(b, change);
    if (b < pc.intro || b >= pc.coda)
        return;
    pos = b - pc.intro;
    per = pos / 8;
    w = pos % 8;
    k = pc.sform[per % pc.nform];               /* 0 A, 1 B: the period's phrase pair */
    en_src_live = (uint8_t)((1u << 0) | (1u << 1) | (1u << 2));
    if (w == 0)
        song_phrase(k ? 2 : 0, k ? pc.spb : pc.spa, 0.0f);
    else if (w == 2)
        song_answer(k ? 2 : 0, k ? pc.spb : pc.spa, 0.0f);
    else if (w == 4)
        song_phrase(k ? 3 : 1, k ? pc.spb : pc.spa, 0.0f);
    else if (w == 6)
        song_answer(k ? 3 : 1, k ? pc.spb : pc.spa, 0.0f);
}

/* ----------------------------------------------------------- planning --- */
/* sections, by idiom: which loops play (bit i) and whether bells may ring */
static void plan(void)
{
    float bar_s = pc.spt * (float)pc.tbar / EN_SR, want;
    int body, k, dens = par[P_DENSITY];
    want = (float)LEN_MIN[clampi(par[P_LENGTH], 0, 4)] * 60.0f * (0.88f + 0.24f * trand());
    body = (int)(want / bar_s);
    pc.nsec = 0;
    switch (pc.idiom) {
    case ID_POST: {                              /* units of a chord turn: L0; +answer; +colour; motif rests;
                                                  * back; the motif alone */
        static const uint8_t W[6] = {1, 2, 2, 1, 2, 1};
        uint8_t M[6] = {0x01, 0x03, 0x0B, 0x0E, 0x07, 0x09}, B[6] = {0, 0, 1, 1, 1, 0};
        int U = pc.cyc, nu, u[6], tot = 0, at;
        if (dens < 35)
            M[2] = 0x03, M[4] = 0x03, M[3] = 0x0A;
        else if (dens > 70)
            M[2] = 0x0F;
        pc.intro = 1;                            /* a bar of the chord, then the motif */
        nu = clampi((body - 4) / U, 5, 40);
        for (k = 0; k < 6; k++)
            tot += W[k];
        at = 0;
        for (k = 0; k < 6; k++) {
            u[k] = nu * W[k] / tot;
            if (u[k] < 1 && k < 5)
                u[k] = 1;
            at += u[k];
        }
        while (at < nu)
            u[(at++) % 5]++;
        sec_add(0, 0, 0);
        at = pc.intro;
        for (k = 0; k < 6; k++)
            if (u[k] > 0) {
                sec_add(at, M[k], B[k]);
                at += u[k] * U;
            }
        pc.coda = at;
        pc.nbars = pc.coda + 2;
        break;
    }
    case ID_PHASE: {                             /* loops enter one by one, a plateau, they leave one by one */
        int E = body >= 90 ? 4 : 2, n = pc.nloop, at = 0, plat;
        static const uint8_t IN[5] = {0, 1, 2, 3, 4}, OUT[5] = {4, 3, 1, 0, 2};
        uint8_t m = 0;
        pc.intro = 0;
        plat = body - 2 * n * E;
        if (plat < 8)
            plat = 8;
        for (k = 0; k < n; k++) {
            m |= (uint8_t)(1u << IN[k]);
            sec_add(at, m, k >= 2);
            at += E;
        }
        at += plat;
        for (k = 0; k < 5; k++)
            if (m >> OUT[k] & 1u && OUT[k] != 2) {
                m &= (uint8_t)~(1u << OUT[k]);
                sec_add(at, m, 0);
                at += E;
            }
        pc.coda = at;
        pc.nbars = pc.coda + 2;
        break;
    }
    case ID_FLOAT: {                             /* all in from the start (their own entries); a plateau with new
                                                  * figures now and then; they leave */
        int n = pc.nloop, at, plat;
        uint8_t m = (uint8_t)((1u << n) - 1u);
        pc.intro = 0;
        plat = body - 3 * n;
        if (plat < 10)
            plat = 10;
        sec_add(0, m, 1);
        at = plat / 2;
        sec_add(at, m, 1);                       /* (a new section: room for a new figure) */
        at = plat;
        for (k = n - 1; k >= 1; k--) {
            m &= (uint8_t)~(1u << k);
            sec_add(at, m, 0);
            at += 3;
        }
        pc.coda = at;
        pc.nbars = pc.coda + 2;
        break;
    }
    default: {                                   /* Song: periods of eight bars, A A B A ... */
        int np = clampi((body - 4) / 8, 2, 14);
        pc.intro = 2;
        pc.nform = np;
        for (k = 0; k < np && k < 16; k++)
            pc.sform[k] = (k % 4 == 2) || (k >= 6 && k % 3 == 1) ? 1 : 0;
        pc.sform[np - 1] = 0;
        sec_add(0, 0, 0);
        sec_add(pc.intro, 0, 1);
        pc.coda = pc.intro + 8 * np;
        pc.nbars = pc.coda + 2;
        break;
    }
    }
    en_track_len_ms = (uint32_t)((float)pc.nbars * bar_s * 1000.0f + 12000.0f);
}

static void tempo_set(void)
{
    int bpm = par[P_TEMPO];
    en_bpm = (uint8_t)bpm;
    pc.spt = EN_SR * 60.0f / ((float)bpm * (float)TPB);
    {                                            /* the echo: a dotted eighth (a quarter when slow); free time 0.55 s */
        float beat = 60.0f / (float)bpm, d = pc.idiom == ID_FLOAT ? 0.55f : beat * 0.75f;
        if (d > 0.72f)
            d = pc.idiom == ID_FLOAT ? 0.72f : beat * 0.5f;
        if (d > 0.72f)
            d = 0.72f;
        ec_len_t = d * EN_SR;
    }
}

static void new_piece(void)
{
    uint32_t seed;
    const style_t *s = sty(style_i);
    int i, k, n, ok[NFIELD];
    en_track_no++;
    seed = en_track_rand(en_seed_base, en_track_no);
    en_track_seed = seed;
    trng = seed;
    __builtin_memset(&pc, 0, sizeof pc);
    pc.idiom = s->idiom;
    pc.reg = s->reg;
    pc.ia = s->ia;
    pc.ib = s->ib;
    pc.ibell = s->ibell;
    pad_type = s->pad;
    en_key = (uint8_t)tirand(12);
    for (k = 0, n = 0; k < NFIELD; k++)          /* the harmonic field: one of the style's */
        if (s->fields >> k & 1u)
            ok[n++] = k;
    pc.fi = n ? ok[tirand(n)] : F_ROCK;
    pc.f = &FIELDS[pc.fi];
    pc.mode = pc.f->mode;
    for (k = 0; k < 5; k++) {
        int r = ((pc.f->pent[k] % 12) + 12) % 12;
        pc.pent[k] = pc.f->pent[k];
        if (r == 0 || r == 7 || r == (pc.mode == M_AEO || pc.mode == M_DOR ? 3 : 4))
            pc.stable |= (uint8_t)(1u << k);
        fd.pent[k] = pc.f->pent[k];
    }
    fd.key = en_key;
    pc.meter = 4;
    pc.tbar = pc.meter * TPB;
    pc.hr = pc.idiom == ID_PHASE ? 2 : pc.idiom == ID_FLOAT ? 4 : 1;
    pc.cyc = 0;
    for (k = 0; k < pc.f->n; k++)
        pc.cyc += pc.f->bars[k] * pc.hr;
    if (pc.idiom == ID_POST && pc.f->n == 1)
        pc.cyc = 4;                              /* a held chord: units of four bars */
    pc.hum_ms = pc.idiom == ID_PHASE ? 2.5f : pc.idiom == ID_FLOAT ? 45.0f : 12.0f;
    /* the loops' tonic: the motif's middle register */
    pc.base = in_rng(en_key, pc.reg == 1 ? 62 : pc.reg == 2 ? 52 : 57);
    if (pc.idiom == ID_SONG)
        pc.base = in_rng(en_key, 62 + (pc.reg == 1 ? 5 : 0));
    en_mode = (uint8_t)pc.mode;
    en_idiom = (uint8_t)pc.idiom;
    en_meter = (uint8_t)pc.meter;
    tempo_set();
    for (i = 0; i < EN_NSRC; i++)
        en_src_inst[i] = 0xFF;
    en_src_inst[SRC_BELL] = (uint8_t)pc.ibell;
    pc.intro = pc.idiom == ID_POST ? 1 : pc.idiom == ID_SONG ? 2 : 0;   /* (as plan() has it: the loops start there) */
    switch (pc.idiom) {
    case ID_POST: {
        int a = tirand(NA(PA)), l2 = tirand(NA(PL)), last = 0;
        const mot_t *m;
        float off;
        static const int8_t HI[4] = {5, 7, 8, 9};
        mot_t c;
        pc.mm = tirand(NA(PM));
        m = &PM[pc.mm];
        for (k = 0; k < m->n; k++)
            last = m->at[k] > last ? m->at[k] : last;
        off = (float)((last + 18 + 5) / 6) * 0.5f;   /* the answer: a beat and a half after the motif's last note */
        off = fm_clampf(off, 3.0f, 6.0f);
        pc.nloop = 4;
        loop_set(&pc.lp[0], m, pc.ia, 0, 0, 8.0f, (float)(pc.intro * pc.meter), 0.55f, -0.15f);
        loop_set(&pc.lp[1], &PA[a], pc.ia, 1, 0, 8.0f, (float)(pc.intro * pc.meter) + off, 0.44f, 0.3f);
        loop_set(&pc.lp[2], &PL[l2], pc.ia, 2, 0, 8.0f, (float)(pc.intro * pc.meter), 0.36f, -0.35f);
        c.n = 1;
        c.d[0] = HI[tirand(4)];
        c.at[0] = 0;
        c.len[0] = 48;
        loop_set(&pc.lp[3], &c, pc.ib, 3, 0, tirand(2) ? 12.0f : 20.0f, (float)(pc.intro * pc.meter) + 2.0f, 0.34f,
                 0.45f);
        break;
    }
    case ID_PHASE: {
        int used = 0, p[3];
        for (k = 0; k < 3; k++) {                /* three patterns of different lengths */
            int t, tries = 0;
            do {
                t = tirand(NA(PP));
                tries++;
            } while (((used >> PP[t].L) & 1) && tries < 40);
            used |= 1 << PP[t].L;
            p[k] = t;
        }
        pc.nloop = pf(P_DENSITY) > 0.7f ? 5 : 4;
        loop_pat(&pc.lp[0], &PP[p[0]], pc.ia, 0, 0, 0.0f, 0.5f, -0.3f, 2);
        loop_pat(&pc.lp[1], &PP[p[1]], pc.ia, 1, PP[p[1]].d[0] < 3 ? 1 : 0, 0.0f, 0.42f, 0.35f, 2);
        loop_pat(&pc.lp[2], &PB[tirand(NA(PB))], I_MAR, 2, 0, 0.0f, 0.36f, 0.0f, 3);
        pc.lp[2].part = PT_PAD;
        loop_pat(&pc.lp[3], &PS[tirand(NA(PS))], pc.ib, 3, 0, 0.0f, 0.34f, 0.5f, 10);
        if (pc.nloop > 4)
            loop_pat(&pc.lp[4], &PP[p[2]], pc.ia, 4, 0, 0.0f, 0.38f, -0.5f, 2);
        break;
    }
    case ID_FLOAT: {
        int usedp = 0, usedm = 0;
        pc.nloop = 3 + (int)(pf(P_DENSITY) * 2.4f);
        pc.nloop = pc.nloop > 5 ? 5 : pc.nloop;
        for (i = 0; i < pc.nloop; i++) {
            int pi, mi, inst = (i & 1) ? pc.ib : pc.ia, oct;
            do
                pi = tirand(9);
            while (usedp >> pi & 1);
            usedp |= 1 << pi;
            do
                mi = tirand(NFMOT_HI);
            while (usedm >> mi & 1);
            usedm |= 1 << mi;
            oct = trand() < 0.25f ? 1 : 0;
            if (i == 0 && inst != I_BELL && inst != I_GLASS) {   /* the low loop: the tonic, or tonic and fifth */
                mi = NFMOT_HI + tirand(2);
                oct = -1;
            }
            if (inst == I_FLUTE)
                oct = 0;
            loop_set(&pc.lp[i], &FMOT[mi], inst, i, oct, (float)FPER[pi] * (1.0f + 0.04f * trand()),
                     (float)i * (3.0f + 4.0f * trand()) + 0.5f, 0.42f + 0.18f * trand(),
                     (float)((i * 7) % 5) * 0.4f - 0.8f);
        }
        break;
    }
    default: {                                   /* Song: the phrases (the last note stable), A' and B' varied */
        int sa = tirand(NA(SA)), sb = tirand(NA(SB));
        pc.spa = &SA[sa];
        pc.spb = &SB[sb];
        for (k = 0; k < 6; k++) {
            pc.sp[0][k] = pc.sp[1][k] = SA[sa].d[k];
            pc.sp[2][k] = pc.sp[3][k] = SB[sb].d[k];
        }
        pc.sp[0][SA[sa].n - 1] = (int8_t)stable_near(pc.sp[0][SA[sa].n - 1]);
        pc.sp[2][SB[sb].n - 1] = (int8_t)stable_near(pc.sp[2][SB[sb].n - 1]);
        {                                        /* A': its ending another stable note; B': an inner note moved */
            int e = pc.sp[0][SA[sa].n - 1], alt = stable_near(e + (e >= 2 ? -2 : 2));
            pc.sp[1][SA[sa].n - 1] = (int8_t)(alt != e ? alt : stable_near(e + 3));
            pc.sp[3][SB[sb].n - 1] = pc.sp[2][SB[sb].n - 1];
            if (SB[sb].n > 2 && trand() < 0.4f + 0.5f * pf(P_CHANGE))
                pc.sp[3][1] = (int8_t)(pc.sp[3][1] + (trand() < 0.5f ? -1 : 1));
        }
        pc.acc = pf(P_DENSITY) < 0.42f ? (tirand(2) ? 0 : 2) : (tirand(3) ? 1 : 0);
        en_src_inst[0] = I_FLUTE;
        en_src_inst[1] = (uint8_t)pc.ib;
        en_src_inst[2] = (uint8_t)pc.ib;
        break;
    }
    }
    for (i = 0; i < pc.nloop; i++)
        en_src_inst[pc.lp[i].src] = pc.lp[i].inst;
    plan();
    pc.chi = -1;
    pc.nlh = 0;
    cur_bar = 0;
    en_track_ms = 0;
    pstart = en_now_ms;
    en_phase = PH_INTRO;
    en_src_live = 0;
    en_tracks_played++;
}

/* -------------------------------------------------------------- render --- */
static float bar_left;                           /* samples to the next bar */
static int gap_left, ring_left;                  /* the close's ringing, the quiet after: samples */
static float fade = 1.0f, fade_t = 1.0f, fade_rate;
static int skipping;

static void compose(void)
{
    int b = pc.bar, k, change;
    if (en_repeat_on && b < pc.coda) {          /* repeat: the section playing goes on (a turn more each time) */
        int s = sec_of(b), nxt = s + 1 < pc.nsec ? pc.sec_at[s + 1] : pc.coda, i;
        if (b + 1 >= nxt && !(s == 0 && pc.intro > 0)) {   /* (not the opening) */
            int U = pc.idiom == ID_SONG ? 8 : pc.cyc;
            for (i = s + 1; i < pc.nsec; i++)
                pc.sec_at[i] += U;
            pc.coda += U;
            pc.nbars += U;
        }
    }
    if (b >= pc.nbars) {
        en_phase = PH_END;
        ring_left = (int)(EN_SR * (6.0f + 6.0f * pf(P_ROOM)));
        pc.bar = b;
        return;
    }
    cur_bar = b;
    en_phase = (uint8_t)(b < pc.intro ? PH_INTRO : b < pc.coda ? PH_BODY : PH_END);
    bar_spt = pc.spt;
    bar_rit = (b >= pc.coda && (pc.idiom == ID_POST || pc.idiom == ID_SONG)) ? 0.3f : 0.0f;
    k = chord_for(b);
    change = k != pc.chi;
    if (change) {
        pc.chi = k;
        chord_event(k);
    }
    if (pc.idiom == ID_SONG)
        song_bar(b, change);
    else
        loops_bar(b);
    if (pc.idiom != ID_FLOAT)
        bells_bar(b, change && pc.idiom == ID_POST);
    else if (b % 4 == 2)
        bells_bar(b, 0);
    if (pc.idiom == ID_FLOAT && b > 0 && sec_of(b) != sec_of(b - 1) && trand() < 0.3f + 0.6f * pf(P_CHANGE)) {
        int i = tirand(pc.nloop), mi = tirand(NFMOT_HI);   /* a new section: one figure changes */
        if (!(i == 0 && pc.lp[0].oct < 0)) {
            loop_t *l = &pc.lp[i];
            loop_set(l, &FMOT[mi], l->inst, l->src, l->oct, l->per, l->next, l->vel, l->pan);
            l->reps = 3;
        }
    }
    final_bar(b);
    bar_left += (float)at_tick((float)pc.tbar);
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
                damp(&vv[i], 1.0f - tau(0.25f));
        pads_release(0.4f);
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

void en_init(void)
{
    int i, h;
    float *p = rv_buf, mx = 0.0f, mh = 0.0f;
    for (i = 0; i <= SN; i++) {
        float x = (float)i / (float)SN, s = 0.0f, o = 0.0f;
        SINT[i] = fm_sinf(FM_TWO_PI * x);
        for (h = 1; h <= 10; h++) {              /* a soft saw (1/h^1.3), a hollow wave (odd, 1/h^1.6) */
            float sh = fm_sinf(FM_TWO_PI * x * (float)h);
            s += sh * fm_powf((float)h, -1.3f);
            if (h & 1)
                o += sh * fm_powf((float)h, -1.6f);
        }
        WSAW[i] = s;
        WHOL[i] = o;
        mx = fm_maxf(mx, fm_fabsf(s));
        mh = fm_maxf(mh, fm_fabsf(o));
    }
    for (i = 0; i <= SN; i++) {
        WSAW[i] /= mx;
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
    for (i = 0; i < CH_N; i++)
        ch_buf[i] = 0.0f;
    for (i = 0; i < EC_N; i++)
        ec_bl[i] = ec_br[i] = 0;
    ec_w = ch_w = 0;
    ec_lpl = ec_lpr = 0.0f;
    pf_l[0] = pf_l[1] = pf_b[0] = pf_b[1] = 0.0f;
    fd_init();
    quiet();
    style_i = 0;
    skipping = 0;
    fade = fade_t = 1.0f;
    gap_left = ring_left = 0;
    en_track_no = 0;
    en_tracks_played = 0;
    en_notes_played = 0;
    en_field_w = 0;
    new_piece();
    ec_len = ec_len_t;
    bar_left = EN_SR * 0.3f;
}

/* the parts' buffers (left, right) */
static float pb[PT_N][2][BLK];
static float trem[BLK], trem_ph;
static float hp_l, hp_r, lev, gsm[PT_N];
static float vu_acc_l, vu_acc_r;
static uint32_t vu_n;

static void render_voices(uint32_t n)
{
    int i, m, voices = 0, vib = 0;
    uint32_t j;
    for (i = 0; i < NV; i++)
        vib |= vv[i].on && vv[i].inst == I_VIB;
    if (vib) {                                   /* the vibes' motor */
        float d = 0.18f + 0.12f * pf(P_CHORUS), inc = 4.4f / EN_SR, ph = trem_ph;
        for (j = 0; j < n; j++) {
            trem[j] = 1.0f - d * (0.5f + 0.5f * sn(ph));
            ph = wrap1(ph + inc);
        }
        trem_ph = ph;
    }
    for (i = 0; i < NV; i++) {
        v_t *v = &vv[i];
        float env, et, ek, gl, gr, *ol, *or_;
        if (!v->on)
            continue;
        voices++;
        for (j = 0; j < n; j++)
            vb[j] = 0.0f;
        for (m = 0; m + 1 < v->nm; m += 2) {     /* two modes at a time */
            float a1 = v->y1[m], a2 = v->y2[m], b1 = v->y1[m + 1], b2 = v->y2[m + 1];
            float ca = v->c[m], ra = v->r2[m], cb = v->c[m + 1], rb = v->r2[m + 1];
            for (j = 0; j < n; j++) {
                float ya = ca * a1 - ra * a2, yb = cb * b1 - rb * b2;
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
        if (v->inst == I_EP) {                   /* the FM pair: the index falls to its floor */
            float ph = v->ph, inc = v->inc, ix = v->ix, ixd = v->ix_d, ixf = v->ix_f, amp = v->amp, ad = v->amp_d;
            for (j = 0; j < n; j++) {
                float mo = sn(ph), c = sn(ph + (ixf + ix) * mo);
                ph = wrap1(ph + inc);
                ix *= ixd;
                vb[j] += c * amp;
                amp *= ad;
            }
            v->ph = ph, v->ix = ix, v->amp = amp;
        } else if (v->inst == I_FLUTE) {         /* the flute: harmonics, vibrato, breath, chiff */
            float ph = v->ph, inc = v->inc, amp = v->amp, ad = v->amp_d, vph = v->vph, vinc = v->vinc, vd = v->vdep;
            float vdk = 1.0f - tau(0.8f), blp = v->blp, bhp = v->bhp, ch = v->chiff, chd = tau(0.045f);
            float ba = 0.05f + 0.04f * pf(P_TONE), na = onepole(2600.0f);
            for (j = 0; j < n; j++) {
                float vib = vd * sn(vph), o, nz;
                vph = wrap1(vph + vinc);
                vd += (0.0036f - vd) * vdk;
                ph = wrap1(ph + inc * (1.0f + vib));
                o = sn(ph) + 0.16f * sn(wrap1(ph * 2.0f) + 0.1f) + 0.05f * sn(wrap1(ph * 3.0f));
                nz = noise();
                blp += (nz - blp) * na;
                bhp += (blp - bhp) * 0.06f;
                nz = blp - bhp;
                vb[j] += amp * (o + nz * (ba + ch) * (0.7f + 0.3f * o));
                amp *= ad;
                ch *= chd;
            }
            v->ph = ph, v->amp = amp, v->vph = vph, v->vdep = vd, v->blp = blp, v->bhp = bhp, v->chiff = ch;
        }
        env = v->env, et = v->env_t, ek = v->env_k, gl = v->gl, gr = v->gr;
        ol = pb[v->part][0];
        or_ = pb[v->part][1];
        if (v->inst == I_VIB) {
            for (j = 0; j < n; j++) {
                float s;
                env += (et - env) * ek;
                s = vb[j] * env * trem[j];
                ol[j] += s * gl;
                or_[j] += s * gr;
            }
        } else {
            for (j = 0; j < n; j++) {
                float s;
                env += (et - env) * ek;
                s = vb[j] * env;
                ol[j] += s * gl;
                or_[j] += s * gr;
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
            alive = v->nm > 0;
            if (v->inst == I_EP)
                alive |= v->amp * e > 5e-5f;
            if (v->inst == I_FLUTE)
                alive = e > 5e-5f;
            if (!alive)
                v->on = 0;
        }
    }
    en_voices = (uint8_t)voices;
}

static void render_pads(uint32_t n)
{
    int i, c;
    uint32_t j;
    float *ol = pb[PT_PAD][0], *or_ = pb[PT_PAD][1], w = pf(P_WIDTH), tone = pf(P_TONE);
    float al = 0.5f + 0.35f * w, ar = 0.5f - 0.35f * w, plv = pad_type == 2 ? 0.021f : 0.021f, blv = 0.036f;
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
                s = (sn(p1) + 0.22f * sn(p2)) * env * lv;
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
        if (et == 0.0f && env < 1e-4f)
            p->on = 0;
    }
    /* the pads' filter, breathing slowly */
    pf_ph = wrap1(pf_ph + (float)n * (0.055f / EN_SR));
    fc = (450.0f + 2300.0f * tone * tone) * (1.0f + 0.28f * sn(pf_ph));
    F = 2.0f * fm_sinf(FM_PI * fc / EN_SR);
    for (c = 0; c < 2; c++) {
        float lo = pf_l[c], bd = pf_b[c], *in = c ? tr : tl, *o = c ? or_ : ol;
        for (j = 0; j < n; j++) {
            float hp = in[j] - lo - 1.1f * bd;
            bd += F * hp;
            lo += F * bd;
            o[j] += lo;
        }
        pf_l[c] = fm_flush(lo), pf_b[c] = fm_flush(bd);
    }
}

/* the mix: the parts at their levels, the chorus on the keys and pads, the echo, the room; the bus */
static void render_mix(int32_t *out, uint32_t n, float gain)
{
    static const float RS[PT_N] = {0.36f, 0.5f, 0.6f, 0.32f, 0.36f};   /* the room's sends */
    static const float ES[PT_N] = {0.55f, 0.12f, 0.75f, 0.05f, 0.35f};  /* the echo's */
    uint32_t j;
    int k;
    float g[PT_N], rs[PT_N], es[PT_N], room = pf(P_ROOM), echo = pf(P_ECHO), chd = pf(P_CHORUS);
    float rg = 0.70f + 0.25f * room, rdamp = 0.28f + 0.3f * (1.0f - pf(P_TONE)), wet = 0.3f + 0.6f * room;
    float send = 0.15f + 0.55f * room, fb = 0.28f + 0.37f * echo, ret = 0.75f * echo;
    float hp_a = onepole(28.0f), lv_rel = tau(0.5f), lv_att = 1.0f - tau(0.003f), ea = onepole(3200.0f);
    float chi = 1.0f - 0.25f * chd, cho = 0.55f * chd, chinc = 0.42f / EN_SR, eck = 1.0f - tau(0.25f);
    static const int MP[PT_N] = {P_MOTIF, P_PAD, P_BELLS, P_FIELD, -1};
    int eci = (int)ec_len;
    for (k = 0; k < PT_N; k++) {
        float t = MP[k] < 0 ? 1.0f : en_mix_gain(par[MP[k]]);
        gsm[k] += (t - gsm[k]) * 0.25f;
        if (t == 0.0f && gsm[k] < 1e-4f)
            gsm[k] = 0.0f;
        g[k] = gsm[k];
        rs[k] = RS[k] * send * g[k];
        es[k] = ES[k] * echo * g[k];
    }
    for (j = 0; j < n; j++) {
        float dl, dr, rin, ein, kl, kr, x, vol, l, r;
        float ml = pb[PT_MOTIF][0][j], mr = pb[PT_MOTIF][1][j], pl = pb[PT_PAD][0][j], pr = pb[PT_PAD][1][j];
        float bl = pb[PT_BELL][0][j], br = pb[PT_BELL][1][j], fl_ = pb[PT_FIELD][0][j], fr_r = pb[PT_FIELD][1][j];
        float yl_ = pb[PT_KEYS][0][j], yr_ = pb[PT_KEYS][1][j];
        float sm = ml + mr, sp = pl + pr, sb = bl + br, sf = fl_ + fr_r, sk = yl_ + yr_;
        rin = sm * rs[PT_MOTIF] + sp * rs[PT_PAD] + sb * rs[PT_BELL] + sf * rs[PT_FIELD] + sk * rs[PT_KEYS];
        ein = sm * es[PT_MOTIF] + sp * es[PT_PAD] + sb * es[PT_BELL] + sf * es[PT_FIELD] + sk * es[PT_KEYS];
        /* the keys (motif, pads, the player's): the chorus */
        kl = ml * g[PT_MOTIF] + pl * g[PT_PAD] + yl_;
        kr = mr * g[PT_MOTIF] + pr * g[PT_PAD] + yr_;
        {
            float d1, d2, rd, fr_, a, b;
            int ri;
            ch_buf[ch_w] = (kl + kr) * 0.5f;
            d1 = 300.0f + 110.0f * sn(ch_ph);
            d2 = 300.0f + 110.0f * sn(wrap1(ch_ph + 0.25f));
            ch_ph = wrap1(ch_ph + chinc);
            rd = (float)ch_w - d1 + (float)CH_N;
            ri = (int)rd;
            fr_ = rd - (float)ri;
            a = ch_buf[ri & (CH_N - 1)] + (ch_buf[(ri + 1) & (CH_N - 1)] - ch_buf[ri & (CH_N - 1)]) * fr_;
            rd = (float)ch_w - d2 + (float)CH_N;
            ri = (int)rd;
            fr_ = rd - (float)ri;
            b = ch_buf[ri & (CH_N - 1)] + (ch_buf[(ri + 1) & (CH_N - 1)] - ch_buf[ri & (CH_N - 1)]) * fr_;
            ch_w = (ch_w + 1) & (CH_N - 1);
            dl = kl * chi + a * cho;
            dr = kr * chi + b * cho;
        }
        dl += bl * g[PT_BELL] + fl_ * g[PT_FIELD];
        dr += br * g[PT_BELL] + fr_r * g[PT_FIELD];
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
            dr += er * ret;
            rin += (el + er) * 0.2f * send;
        }
        /* the room */
        {
            float in = rin, xs4[4], sum, yl, yr;
            int i;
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
            dl += yl * wet;
            dr += yr * wet;
        }
        /* the bus */
        fade = fade < fade_t ? fm_minf(fade + fade_rate, fade_t) : fm_maxf(fade - fade_rate, fade_t);
        l = dl * fade;
        r = dr * fade;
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
    ec_len += (ec_len_t - ec_len) * fm_minf((float)n * eck, 1.0f);
    ec_lpl = fm_flush(ec_lpl), ec_lpr = fm_flush(ec_lpr);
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
        pad_chord(e->vc, e->nvc, e->vc[4]);
        break;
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
    static const float IG[ID_N] = {0.86f, 0.75f, 0.94f, 0.82f};   /* sparse idioms a little up */
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 2.0f * IG[(unsigned)pc.idiom < ID_N ? pc.idiom : 0];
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
                            damp(&vv[i], 1.0f - tau(0.6f));
                    pads_release(3.0f);
                    ring_left = 0;
                    en_phase = PH_GAP;
                    en_src_live = 0;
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
        for (p = 0; p < PT_N; p++)
            for (j = 0; j < k; j++)
                pb[p][0][j] = pb[p][1][j] = 0.0f;
        render_voices(k);
        render_pads(k);
        render_field(k);
        for (j = 0; j < k; j++) {
            pb[PT_FIELD][0][j] = fl[j];
            pb[PT_FIELD][1][j] = fr[j];
        }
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
