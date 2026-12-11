/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * CELTIC HARP: ashtonwallen, 2026 */
/* The instrument (harp.h). One compilation unit, -O2. The command queue, the render's shape and the room are AMB-1's
 * by way of FELT PIANO and TINE ROOM; the harp, the fire and the composer are CELTIC HARP's own. */
#include "harp.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Tempo", 30, 140, 56},  {"Density", 0, 100, 40}, {"Ornament", 0, 100, 50}, {"Ring", 0, 100, 55},
    {"Rubato", 0, 100, 50},  {"Dynamics", 0, 100, 50}, {"Bright", 0, 100, 50},  {"Roll", 0, 100, 40},
    {"Space", 0, 100, 45},   {"Fire", 0, 100, 35},    {"Length", 0, 4, 1},
    {"Tune", 0, 36, EN_MIX_0DB}, {"Chords", 0, 36, EN_MIX_0DB}, {"Bass", 0, 36, EN_MIX_0DB},
    {"Room", 0, 36, EN_MIX_0DB},
};
const en_param_t *en_param_info(int i) { return (i >= 0 && i < P_NPARAMS) ? &PARAMS[i] : &PARAMS[0]; }
static const uint8_t LEN_MIN[5] = {2, 3, 4, 6, 8};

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
    else if (i >= P_TUNE && i <= P_ROOM) {       /* a mix level: Off, or dB */
        if (v <= 0)
            put_s(buf, "Off");
        else if (v == EN_MIX_0DB)
            put_s(buf, "0 dB");
        else {
            char *e = buf;
            *e++ = v > EN_MIX_0DB ? '+' : '-';
            put_s(put_u(e, (uint32_t)(v > EN_MIX_0DB ? v - EN_MIX_0DB : EN_MIX_0DB - v)), " dB");
        }
    } else if ((i == P_FIRE || i == P_ORN || i == P_ROLL) && v <= 0)
        put_s(buf, "Off");
    else
        put_u(buf, (uint32_t)(v < 0 ? 0 : v));
}

/* -------------------------------------------------------------- chords --- */
enum { T_MAJ, T_MIN, T_5, T_SUS4, T_SUS2, T_ADD9, T_MADD9, T_N };
typedef struct {
    const char *id, *sym;
    uint8_t n;
    int8_t ct[4];
} ctype_t;
static const ctype_t CT[T_N] = {
    {"maj", "", 3, {0, 4, 7}},       {"m", "m", 3, {0, 3, 7}},         {"5", "5", 2, {0, 7}},
    {"sus4", "sus4", 3, {0, 5, 7}},  {"sus2", "sus2", 3, {0, 2, 7}},   {"add9", "add9", 4, {0, 4, 7, 14}},
    {"madd9", "madd9", 4, {0, 3, 7, 14}},
};

void en_chord_name(int root, int type, int bass, char *b)
{
    char *e = put_s(b, EN_NOTE_NAME[(root % 12 + 12) % 12]);
    e = put_s(e, CT[(unsigned)type < T_N ? type : 0].sym);
    if (bass >= 0 && bass < 12 && bass != root % 12) {
        *e++ = '/';
        put_s(e, EN_NOTE_NAME[bass]);
    }
}

/* the modes: their scales, the pentatonic inside each (the gapped scale the old tunes lean on) */
static const int8_t MODE_SC[M_N][7] = {
    {0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 9, 10}, {0, 2, 4, 5, 7, 9, 10}, {0, 2, 3, 5, 7, 8, 10}};
static const int8_t MODE_PENT[M_N][5] = {{0, 2, 4, 7, 9}, {0, 3, 5, 7, 10}, {0, 2, 4, 7, 9}, {0, 3, 5, 7, 10}};
static const char *const MODE_NAME[M_N] = {"major", "Dorian", "Mixolydian", "minor"};
const char *en_mode_name(int m) { return MODE_NAME[(unsigned)m < M_N ? m : 0]; }

/* a chord in the piece: its root (semitones above the tonic), its type (T_N: none, the chord before held) */
typedef struct {
    int8_t root, bass;
    uint8_t t;
} ch_t;
#define CH_NONE ((ch_t){0, -1, T_N})

/* the tables below are written as a harper reads them, in roman numerals over the tonic: upper case a major chord,
 * lower case a minor one, ":5" an open fifth, ":sus4"; "I V" a bar of two chords; bars split by "|" */
static int roman(const char **s, int *lower)
{
    static const int8_t DEG[7] = {0, 2, 4, 5, 7, 9, 11};
    int acc = 0, v = 0, prev = 0;
    const char *p = *s;
    *lower = 0;
    if (*p == 'b')
        acc = -1, p++;
    else if (*p == '#')
        acc = 1, p++;
    for (;; p++) {
        int d = (*p == 'I' || *p == 'i') ? 1 : (*p == 'V' || *p == 'v') ? 5 : 0;
        if (!d)
            break;
        if (*p == 'i' || *p == 'v')
            *lower = 1;
        v += d > prev && prev ? d - 2 * prev : d;
        prev = d;
    }
    *s = p;
    return (DEG[(v < 1 ? 1 : v > 7 ? 7 : v) - 1] + acc + 12) % 12;
}
static int ctype_by(const char *s, int n)
{
    int t, k;
    for (t = 0; t < T_N; t++) {
        const char *id = CT[t].id;
        for (k = 0; k < n && id[k] == s[k]; k++)
            ;
        if (k == n && !id[k])
            return t;
    }
    return T_MAJ;
}
/* one bar's chords from *s (two at most; "." holds); the pointer left after the bar's "|" */
static int parse_bar(const char **s, ch_t *c)
{
    const char *p = *s;
    int k = 0, low;
    c[0] = c[1] = CH_NONE;
    while (*p && *p != '|') {
        if (*p == ' ') {
            p++;
            continue;
        }
        if (*p == '.') {
            p++;
            k++;
            continue;
        }
        if (k < 2) {
            c[k].root = (int8_t)roman(&p, &low);
            c[k].bass = -1;
            c[k].t = low ? T_MIN : T_MAJ;
            if (*p == ':') {
                const char *q = ++p;
                while (*p && *p != ' ' && *p != '/' && *p != '|')
                    p++;
                c[k].t = (uint8_t)ctype_by(q, (int)(p - q));
            }
            if (*p == '/') {
                p++;
                c[k].bass = (int8_t)roman(&p, &low);
            }
        }
        while (*p && *p != ' ' && *p != '|')
            p++;
        k++;
    }
    if (*p == '|')
        p++;
    *s = p;
    return c[0].t != T_N;
}

/* ------------------------------------------------------------- styles --- */
/* the user's ten (Tempo Density Ornament Ring, Rubato Dynamics Bright Roll, Space Fire) and the style's own: its
 * idiom, a variant (Air: 0 4/4, 1 3/4; Planxty: 0 6/8, 1 3/4; Lament: 0 3/4, 1 4/4 over a drone; Lullaby: 0 6/8,
 * 1 3/4), the modes it may take (bit M_*), the tune kept to the pentatonic, the room's size */
typedef struct {
    const char *name;
    int8_t v[P_NSTYLE];
    uint8_t idiom, var, modes, pent, room;
} style_t;
#define B_ION (1u << M_ION)
#define B_DOR (1u << M_DOR)
#define B_MIX (1u << M_MIX)
#define B_AEO (1u << M_AEO)
static const style_t STYLES[EN_NSTYLES] = {
    /*                   Tem Den Orn Rng  Rub Dyn Brt Rol  Spc Fir   idiom        var modes               pent room */
    {"Turf Smoke",      {56, 40, 55, 55, 55, 50, 50, 40, 45, 35}, ID_AIR,      0, B_DOR | B_AEO | B_MIX, 0, 45},
    {"Half-Door",       {108, 45, 45, 45, 25, 50, 55, 35, 40, 30}, ID_PLANXTY, 1, B_ION | B_MIX,         0, 40},
    {"Rush Candle",     {46, 30, 45, 70, 60, 45, 40, 30, 55, 30}, ID_LAMENT,   0, B_AEO | B_DOR,         0, 55},
    {"Settle Bed",      {48, 35, 30, 60, 40, 40, 35, 35, 45, 40}, ID_LULLABY,  0, B_ION | B_MIX,         1, 45},
    {"Clay Pipe",       {66, 45, 55, 45, 30, 55, 55, 30, 40, 35}, ID_STRATH,   0, B_MIX | B_ION | B_DOR, 0, 40},
    {"Patron's Glass",  {72, 50, 50, 45, 25, 55, 60, 45, 40, 25}, ID_PLANXTY,  0, B_ION | B_MIX,         0, 40},
    {"Ogham Stone",     {50, 30, 60, 65, 75, 50, 45, 30, 75, 0},  ID_AIR,      1, B_AEO | B_DOR,         0, 75},
    {"Sugan Chair",     {84, 50, 45, 40, 20, 55, 60, 35, 35, 35}, ID_HORNPIPE, 0, B_ION | B_MIX,         0, 35},
    {"Shawl Pin",       {80, 35, 30, 60, 40, 40, 40, 30, 50, 40}, ID_LULLABY,  1, B_AEO | B_DOR,         0, 50},
    {"Kettle Crane",    {104, 50, 50, 45, 25, 55, 55, 35, 40, 30}, ID_PLANXTY, 1, B_DOR | B_AEO,         0, 40},
    {"Oatcake",         {62, 40, 60, 50, 35, 50, 50, 30, 45, 30}, ID_STRATH,   0, B_DOR | B_AEO,         0, 45},
    {"Holy Well",       {52, 30, 40, 75, 55, 45, 40, 25, 65, 15}, ID_LAMENT,   1, B_DOR | B_AEO,         0, 65},
    {"Bog Cotton",      {58, 35, 40, 65, 50, 45, 60, 70, 55, 25}, ID_AIR,      0, B_MIX | B_ION,         1, 55},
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
static const char *const IDIOM_NAME[ID_N] = {"Slow air", "Planxty", "Lament", "Lullaby", "Strathspey", "Hornpipe"};
const char *en_idiom_name(int id) { return IDIOM_NAME[(unsigned)id < ID_N ? id : 0]; }

/* ---------------------------------------------------- curated material --- */
/* each mode's strains: eight bars, one chord a bar (two at a cadence); A strains stay near home, B strains open
 * out (the upper chords, the relative), every strain ending on the tonic */
#define NA(a) (int)(sizeof a / sizeof a[0])
static const char *const ION_A[] = {
    "I | IV | I | V | I | IV | I V | I",
    "I | vi | IV | V | I | vi | ii V | I",
    "I | I | IV | I | vi | IV | V | I",
    "I | V | vi | IV | I | ii | V:sus4 V | I",
};
static const char *const ION_B[] = {
    "IV | I | IV | V | vi | iii | IV V | I",
    "vi | vi | IV | I | ii | V | IV V | I",
    "V | IV | I | vi | IV | I | ii V | I",
};
static const char *const MIX_A[] = {
    "I | I | bVII | bVII | I | I | bVII | I",
    "I | bVII | IV | I | I | bVII | IV bVII | I",
    "I | v | bVII | IV | I | v | bVII | I",
};
static const char *const MIX_B[] = {
    "bVII | bVII | I | I | bVII | IV | bVII | I",
    "IV | I | IV | bVII | IV | I | bVII | I",
    "bVII | IV | I | v | bVII | IV | bVII | I",
};
static const char *const DOR_A[] = {
    "i | i | bVII | bVII | i | i | bVII | i",
    "i | IV | i | bVII | i | IV | bVII | i",
    "i | bVII | bIII | IV | i | bVII | IV bVII | i",
};
static const char *const DOR_B[] = {
    "bIII | bVII | IV | i | bIII | bVII | IV bVII | i",
    "IV | IV | i | i | bVII | bIII | bVII | i",
    "bVII | bVII | i | i | bIII | IV | bVII | i",
};
static const char *const AEO_A[] = {
    "i | bVII | bVI | bVII | i | bIII | bVII | i",
    "i | iv | bVII | bIII | bVI | iv | v | i",
    "i | i | bVI | bVII | i | bVI | bVII | i",
};
static const char *const AEO_B[] = {
    "bIII | bVII | i | v | bVI | bIII | bVII | i",
    "bVI | bVII | bIII | bIII | iv | i | bVII | i",
    "bIII | bIII | bVII | bVII | bVI | iv | v | i",
};
/* the laments' and airs' drones: one chord a bar or two, mostly the tonic */
static const char *const DRONE_A[] = {
    "i | i | i | bVII | i | i | bVII | i",
    "i | i | bVII | i | i | bIII | bVII | i",
};
static const char *const DRONE_B[] = {
    "bIII | bIII | bVII | i | bIII | bVII | i | i",
    "bVII | bVII | i | i | bIII | bVII | bVII | i",
};

/* the tune's bars: notes as (onset, length) in ticks, 12 a beat (a dotted quarter in 6/8) */
typedef struct {
    uint8_t n;
    uint8_t on[8], du[8];
} rhy_t;
static const rhy_t R68[] = {        /* 6/8 (a bar 24): the jig's long-short lilt */
    {2, {0, 12}, {12, 12}},      {1, {0}, {24}},
    {4, {0, 8, 12, 20}, {8, 4, 8, 4}},     {6, {0, 4, 8, 12, 16, 20}, {4, 4, 4, 4, 4, 4}},
    {3, {0, 12, 20}, {12, 8, 4}},          {3, {0, 8, 12}, {8, 4, 12}},
    {4, {0, 4, 8, 12}, {4, 4, 4, 12}},     {5, {0, 8, 12, 16, 20}, {8, 4, 4, 4, 4}},
};
static const rhy_t R34[] = {        /* 3/4 (36) */
    {1, {0}, {36}},              {2, {0, 24}, {24, 12}},          {3, {0, 12, 24}, {12, 12, 12}},
    {2, {0, 12}, {12, 24}},      {3, {0, 18, 24}, {18, 6, 12}},   {4, {0, 12, 18, 24}, {12, 6, 6, 12}},
    {4, {0, 6, 12, 24}, {6, 6, 12, 12}},   {5, {0, 6, 12, 18, 24}, {6, 6, 6, 6, 12}},
};
static const rhy_t R_AIR[] = {      /* a slow air in 4/4 (48): long notes, dotted turns */
    {1, {0}, {48}},              {2, {0, 24}, {24, 24}},          {2, {0, 36}, {36, 12}},
    {3, {0, 18, 24}, {18, 6, 24}},         {3, {0, 12, 24}, {12, 12, 24}},
    {4, {0, 12, 24, 36}, {12, 12, 12, 12}}, {3, {0, 24, 36}, {24, 12, 12}},
    {4, {0, 18, 24, 36}, {18, 6, 12, 12}}, {5, {0, 12, 18, 24, 36}, {12, 6, 6, 12, 12}},
};
static const rhy_t R_STR[] = {      /* a strathspey (48): the Scotch snap (a sixteenth, a dotted eighth) and its mirror */
    {4, {0, 9, 12, 24}, {9, 3, 12, 24}},   {4, {0, 3, 12, 24}, {3, 9, 12, 24}},
    {6, {0, 9, 12, 15, 24, 36}, {9, 3, 3, 9, 12, 12}},   {5, {0, 3, 12, 21, 24}, {3, 9, 9, 3, 24}},
    {3, {0, 12, 24}, {12, 12, 24}},        {2, {0, 24}, {24, 24}},
    {6, {0, 9, 12, 21, 24, 36}, {9, 3, 9, 3, 12, 12}},   {5, {0, 9, 12, 24, 33}, {9, 3, 12, 9, 15}},
};
static const rhy_t R_HP[] = {       /* a hornpipe (48): dotted pairs, the three-note cadence */
    {6, {0, 8, 12, 24, 32, 36}, {8, 4, 12, 8, 4, 12}},   {4, {0, 8, 12, 24}, {8, 4, 12, 24}},
    {3, {0, 12, 24}, {12, 12, 24}},        {5, {0, 8, 12, 20, 24}, {8, 4, 8, 4, 24}},
    {7, {0, 8, 12, 20, 24, 32, 36}, {8, 4, 8, 4, 8, 4, 12}},   {2, {0, 24}, {24, 24}},
    {4, {0, 12, 24, 36}, {12, 12, 12, 12}},
};

/* -------------------------------------------------------------- titles --- */
static const char *const T_ADJ[] = {
    "grey", "crooked", "little", "bonny", "high", "far", "quiet", "long", "green", "wandering", "silver", "old",
    "hidden", "lonely", "brown", "white", "kind", "narrow", "windy", "gentle"};
static const char *const T_NOUN[] = {
    "turf cutter", "heron", "ferryman", "hazel wood", "blackthorn", "drover", "weaver", "lime kiln",
    "rowan tree", "oak door", "hill fort", "salmon weir", "candlemaker", "curlew", "otter", "miller", "thatcher",
    "bell tower", "shepherd", "boatwright", "cairn", "piper"};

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
    int f = (int)((h >> 20) % 3u);
    switch (idiom) {
    case ID_AIR:
        if (f == 0)
            put_s(put_s(b, "air for the "), n);
        else if (f == 1)
            put_s(put_s(put_s(put_s(b, "the "), a), " "), n);
        else
            put_s(put_s(b, "the "), n);
        break;
    case ID_PLANXTY:
        if (f == 0)
            put_s(put_s(b, "planxty for the "), n);
        else if (f == 1)
            put_s(put_s(put_s(b, "the "), n), "'s welcome");
        else
            put_s(put_s(put_s(b, "the "), n), "'s health");
        break;
    case ID_LAMENT:
        if (f == 2)
            put_s(put_s(put_s(put_s(b, "the "), a), " "), n);
        else
            put_s(put_s(b, "lament for the "), n);
        break;
    case ID_LULLABY:
        if (f == 0)
            put_s(put_s(b, "hush for the "), n);
        else if (f == 1)
            put_s(put_s(b, "cradle song, "), a);
        else
            put_s(put_s(put_s(b, "the "), n), "'s child");
        break;
    case ID_STRATH:
        if (f == 0)
            put_s(put_s(put_s(b, "the "), a), " road");
        else
            put_s(put_s(put_s(put_s(b, "the "), a), " "), n);
        break;
    default:
        if (f == 0)
            put_s(put_s(put_s(b, "the "), n), "'s hornpipe");
        else
            put_s(put_s(put_s(put_s(b, "the "), a), " "), n);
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
volatile uint8_t en_playing, en_phase, en_repeat_on, en_key, en_mode, en_idiom, en_meter = 4, en_compound, en_bpm = 56;
volatile uint8_t en_chorus, en_nchorus, en_section = 'I';
volatile uint32_t en_track_no, en_track_seed, en_seed_base = 0x48415250u, en_track_ms, en_track_len_ms;
volatile uint16_t en_chord_pcs, en_scale_pcs;
volatile uint8_t en_voices;
volatile uint32_t en_damp_ms;
volatile float en_fire, en_vu_l, en_vu_r;
volatile float en_part_peak[4];
volatile uint32_t en_now_ms, en_notes_played, en_tracks_played;
volatile en_logn_t EN_LOG[EN_NLOG];
volatile uint32_t en_log_w;
volatile en_chl_t EN_CHL[EN_NCH];
volatile uint32_t en_ch_w;
#ifdef EN_HOST
void (*en_dbg_note)(int bar, int tick, int note, float vel, int role, int dur_ticks);
void (*en_dbg_chord)(int bar, int tick, int root_pc, int type, int bass_pc, uint16_t pcs, uint16_t scale);
#endif

static int16_t par[P_NPARAMS];
static int style_i;
static uint32_t rng = 0x9E3779B9u, nrng = 0x2545F491u, trng = 1u;
static uint32_t ms_rem, pstart;                  /* pstart: the piece's start on the clock */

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
static inline float noise(void) { return (float)(int32_t)xs(&nrng) * (1.0f / 2147483648.0f); }
static float pf(int p) { return (float)par[p] * 0.01f; }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static int iabs(int v) { return v < 0 ? -v : v; }
static int in_rng(int pcl, int lo) { return lo + ((pcl - lo) % 12 + 12) % 12; }   /* a pitch class in lo .. lo+11 */

static inline float mtof(float n) { return 440.0f * fm_exp2f((n - 69.0f) * (1.0f / 12.0f)); }
static inline float tau(float sec) { return fm_expf(-1.0f / (sec * EN_SR)); }
static inline float onepole(float fc) { return 1.0f - fm_expf(-FM_TWO_PI * fc / EN_SR); }

/* ---------------------------------------------------------------- harp --- */
/* a string: a Karplus-Strong loop (a delay of one period, a one-zero low-pass that darkens it as it rings, a
 * first-order all-pass for the fraction of a sample, a loop gain for its ring by register). A pluck fills the loop
 * with the string's shape under the finger (a triangle, its peak where it is plucked), filtered by the fingertip:
 * softer for flesh, brighter for a firm pluck. A short snap of noise on top is the finger leaving the string. The
 * bass wires buzz a little. Damping: the loop's gain drops (the hand flat on the strings). One voice a string: a
 * string plucked again while it rings is caught and plucked anew */
#define NV 20
#define NBUF 704                                 /* the longest loop: C2 (a period of 674 samples) */
static float sbuf[NV][NBUF] EN_POOL;
typedef struct {
    float *b;
    int n, p;
    float b0, b1, c, x1, f1, a1, g, gd;          /* the loop: low-pass, all-pass, gain (gd damped) */
    float gl, gr;
    float est, lgs;                              /* the level, about; its log fall a sample */
    float snap, snapd, sh;                       /* the finger's snap */
    float att, atti;                             /* the first moment's fade-in */
    float buzz;
    int32_t gate;                                /* samples until it is damped (graces, glissandi); 0 rings on */
    uint32_t log, age;
    uint8_t note, on, player, part, damped;
} hv_t;
static hv_t hv[NV];
static uint32_t hv_clock;
static float shape[NBUF];                        /* a pluck's shape, as it is made */

static void log_off(hv_t *v)
{
    if (en_log_w - v->log <= EN_NLOG && EN_LOG[v->log % EN_NLOG].off == 0u)
        EN_LOG[v->log % EN_NLOG].off = en_now_ms ? en_now_ms : 1u;
}
/* damped: the loop loses 1/e in sec */
static void damp(hv_t *v, float sec)
{
    float gd = fm_expf(-(float)v->n / (sec * EN_SR));
    if (v->damped && v->gd <= gd * v->g)
        return;
    v->gd = v->g * gd;
    v->lgs = fm_logf(v->gd) / (float)v->n;
    if (!v->damped)
        log_off(v);
    v->damped = 1;
}
static float ring_x(void) { return 0.55f + 0.9f * pf(P_RING); }   /* the strings' ring, by Ring */
static float t60_of(int note)                    /* seconds to -60 dB: long in the bass */
{
    return fm_clampf(18.0f * fm_exp2f(-((float)note - 36.0f) * (1.0f / 18.0f)), 2.0f, 16.0f) * ring_x();
}

static void pluck(int note, float vel, int32_t gate, int player, int part)
{
    hv_t *v = 0;
    int i, n, k, z, re = 0;
    float f0, P, s, d, t60, h, amp, beta, lp, lp2, a, sum, keep, br = pf(P_BRIGHT), lowest = 1e9f, tri;
    while (note < 36)
        note += 12;
    while (note > 96)
        note -= 12;
    vel = fm_clampf(vel, 0.02f, 1.0f);
    for (i = 0; i < NV; i++)                     /* the same string again: caught and plucked anew */
        if (hv[i].on && hv[i].note == note) {
            v = &hv[i];
            re = 1;
            break;
        }
    if (!v)
        for (i = 0; i < NV; i++)
            if (!hv[i].on) {
                v = &hv[i];
                break;
            }
    if (!v)                                      /* the quietest (damped ones first) */
        for (i = 0; i < NV; i++) {
            float l = hv[i].est * (hv[i].damped ? 0.3f : 1.0f) * (hv[i].player ? 4.0f : 1.0f);
            if (l < lowest) {
                lowest = l;
                v = &hv[i];
            }
        }
    if (v->on && !v->damped)
        log_off(v);
    v->b = sbuf[v - hv];
    f0 = mtof((float)note);
    P = EN_SR / f0;
    /* the loop's darkening: more in the bass (a wound string), less at the top; Bright a touch less */
    s = fm_clampf((0.30f - 0.23f * ((float)note - 36.0f) / 56.0f) * (1.15f - 0.3f * br), 0.04f, 0.45f);
    n = (int)(P - s - 0.5f);
    d = P - s - (float)n;
    if (re && n != v->n)
        re = 0;
    v->n = n;
    v->b0 = 1.0f - s;
    v->b1 = s;
    v->c = (1.0f - d) / (1.0f + d);
    t60 = t60_of(note);
    {                                            /* the gain a period for the ring, the low-pass's loss allowed for */
        float w = FM_TWO_PI * f0 / EN_SR, hm = fm_sqrtf(v->b0 * v->b0 + v->b1 * v->b1 + 2.0f * v->b0 * v->b1 * fm_cosf(w));
        h = fm_powf(10.0f, -3.0f * P / (t60 * EN_SR)) / hm;
        v->g = fm_minf(h, 0.99995f);
    }
    v->gd = v->g;
    v->lgs = fm_logf(v->g) / (float)n;
    amp = 0.06f + 0.94f * fm_powf(vel, 1.5f);
    amp *= 1.0f - 0.3f * fm_clampf(((float)note - 72.0f) / 24.0f, 0.0f, 1.0f);   /* the top a little softer */
    /* the pluck: a triangle peaked where the finger takes the string, through the fingertip's low-pass */
    beta = 0.24f + 0.12f * frand();
    k = (int)(beta * (float)n);
    if (k < 1)
        k = 1;
    a = onepole(fm_clampf((1400.0f + 9000.0f * (0.35f * vel + 0.65f * br) * (0.5f + vel)) + 4.0f * f0, 500.0f, 18000.0f));
    keep = re ? 0.22f : 0.0f;                    /* caught: a little of the old ring left */
    lp = lp2 = 0.0f;
    sum = 0.0f;
    for (i = 0; i < n; i++) {
        float x;
        tri = i < k ? (float)i / (float)k : (float)(n - i) / (float)(n - k);
        x = tri + 0.025f * noise();
        lp += (x - lp) * a;
        lp2 += (lp - lp2) * a;              /* (two poles: a fingertip, not a pick) */
        shape[i] = lp2;
        sum += lp2;
    }
    sum /= (float)n;
    for (z = 1; z < n && !(shape[z - 1] < sum && shape[z] >= sum); z++)   /* where the shape crosses its middle */
        ;
    if (z >= n)
        z = 0;
    if (re) {                                    /* the new shape over what is left of the old, from its crossing */
        int j = v->p;
        for (i = 0; i < n; i++) {
            v->b[j] = v->b[j] * keep + (shape[(i + z) % n] - sum) * amp;
            if (++j >= n)
                j = 0;
        }
    } else {                                     /* read from the crossing: the string starts from its rest line */
        for (i = 0; i < n; i++)
            v->b[i] = (shape[i] - sum) * amp;
        v->p = z;
        v->x1 = v->f1 = v->a1 = 0.0f;
    }
    v->att = 0.0f;                               /* and the first moment faded in (no click) */
    v->atti = 1.0f / (EN_SR * (0.0006f + 0.0012f * (1.0f - vel)));
    v->est = amp * 0.5f;
    v->snap = (0.03f + 0.12f * br) * vel * amp;
    v->snapd = tau(0.0025f);
    v->sh = 0.0f;
    v->buzz = note < 46 ? (0.3f + 0.4f * br) * (46.0f - (float)note) / 10.0f : 0.0f;   /* brighter: the wires nearer */
    {
        float pn = fm_clampf(((float)note - 64.0f) * (1.0f / 56.0f), -0.35f, 0.35f);   /* the bass left, the top right */
        v->gl = 0.7f * (1.0f - pn);
        v->gr = 0.7f * (1.0f + pn);
    }
    v->gate = gate;
    v->note = (uint8_t)note;
    v->on = 1;
    v->player = (uint8_t)player;
    v->part = (uint8_t)part;
    v->damped = 0;
    v->age = hv_clock++;
    {                                            /* the note into the screen's log */
        volatile en_logn_t *l = &EN_LOG[en_log_w % EN_NLOG];
        l->on = en_now_ms ? en_now_ms : 1u;
        l->off = 0u;
        l->tau = (uint16_t)fm_minf(t60 * (1000.0f / 6.9078f), 60000.0f);
        l->note = (uint8_t)note;
        l->vel = (uint8_t)(vel * 127.0f);
        l->part = (uint8_t)part;
        v->log = en_log_w;
        BARRIER();
        en_log_w = en_log_w + 1u;
    }
    en_notes_played++;
}
static void key_off_player(int note)
{
    int i;
    while (note < 36)
        note += 12;
    while (note > 96)
        note -= 12;
    for (i = 0; i < NV; i++)
        if (hv[i].on && hv[i].player && hv[i].note == note)
            damp(&hv[i], 0.35f);
}
static float damp_s(void) { return 0.05f + 0.3f * pf(P_RING); }   /* the hand on the strings: how quickly */

/* the harmony changes: the left hand's strings that leave it are damped (and, with little Ring, the tune's that
 * clash with it) */
static void damp_change(uint16_t pcs)
{
    int i, any = 0;
    for (i = 0; i < NV; i++) {
        hv_t *v = &hv[i];
        if (!v->on || v->player || v->damped || (pcs >> (v->note % 12) & 1u))
            continue;
        if (v->part == 1 || v->part == 2) {
            damp(v, damp_s());
            any = 1;
        } else if (pf(P_RING) < 0.6f && v->est > 0.002f) {
            damp(v, damp_s() * 3.0f + 0.15f);
            any = 1;
        }
    }
    if (any)
        en_damp_ms = en_now_ms ? en_now_ms : 1u;
}
/* the tune: a new note stops the tune's strings a step or two away from it (the next finger placed on them) */
static void damp_near(int note)
{
    int i;
    for (i = 0; i < NV; i++) {
        hv_t *v = &hv[i];
        int d = (int)v->note - note;
        if (v->on && !v->player && !v->damped && v->part == 0 && d != 0 && d >= -2 && d <= 2)
            damp(v, 0.12f + 0.5f * pf(P_RING));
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

/* -------------------------------------------------------- the sequence --- */
#define NEV 160
enum { E_KEY, E_DAMP, E_CHORD };
typedef struct {
    int32_t wait, gate;
    float vel;
    uint16_t pcs;
    uint8_t type, note, used, role;
    int8_t root, ctype, bass;
} ev_t;
static ev_t evq[NEV];
static int ev_n;

#define TPB 12                                   /* ticks a beat */
#define LOOK 3000                                /* every event this many samples late: room for graces before the beat */
static int cur_bar;                              /* (the tests' ear) */
static ev_t *sched(int type, int32_t wait)
{
    int i;
    for (i = 0; i < NEV; i++)
        if (!evq[i].used) {
            ev_t *e = &evq[i];
            e->used = 1;
            e->type = (uint8_t)type;
            e->wait = wait < 0 ? 0 : wait;
            ev_n++;
            return e;
        }
    return 0;
}

/* ------------------------------------------------------------ the piece --- */
/* a bar of the form: its chords (the second from its half), its strain ('A', 'B'), its place in it and which time
 * through the strain it is */
typedef struct {
    ch_t c[2];
    uint8_t kind, bis, rep;
} bar_t;
#define FMAX 40
static bar_t form[FMAX];
/* the tune as first played: each strain's bars (rhythm, notes), so a repeat is the same tune */
typedef struct {
    uint8_t have, r[8];
    int8_t n[8][8];
} theme_t;
static theme_t th[2];
static struct {
    int idiom, var, mode, pent, rsize;
    int meter, tbar;                             /* beats a bar, ticks a bar */
    float spt;                                   /* samples a tick (at the piece's tempo) */
    int bar, nbars, intro, coda;                 /* bars: the close at coda; the piece ends at nbars */
    int flen, nch, pass;
    float drift;
    /* the bar now */
    ch_t ch[2], prev;
    int at2;
    /* the left hand */
    int lbass, dy[2];
    /* the tune */
    int tonic, mlo, mhi, mprev, mprev2, mleap, mres, shape, last_on;
    float centre;
    const rhy_t *R;
    int nr;
} pc;

static uint16_t ch_pcs(ch_t c)                   /* the chord's notes, absolute */
{
    uint16_t m = 0;
    int i;
    for (i = 0; i < CT[c.t].n; i++)
        m |= (uint16_t)(1u << ((en_key + c.root + CT[c.t].ct[i]) % 12));
    return m;
}
static int ch_rootpc(ch_t c) { return (en_key + c.root) % 12; }
static int ch_basspc(ch_t c) { return (en_key + (c.bass >= 0 ? c.bass : c.root)) % 12; }
static uint16_t mode_pcs(void)
{
    uint16_t m = 0;
    int i;
    for (i = 0; i < 7; i++)
        m |= (uint16_t)(1u << ((en_key + MODE_SC[pc.mode][i]) % 12));
    return m;
}
static uint16_t pent_pcs(void)
{
    uint16_t m = 0;
    int i;
    for (i = 0; i < 5; i++)
        m |= (uint16_t)(1u << ((en_key + MODE_PENT[pc.mode][i]) % 12));
    return m;
}
static int scale_step(int n, int dir)            /* the next note of the mode up (dir 1) or down (-1) */
{
    uint16_t sc = mode_pcs();
    do
        n += dir;
    while (!(sc >> (n % 12) & 1u));
    return n;
}

/* the bar's time: samples from its start to a tick, the bar slowing through (rit) */
static float bar_spt, bar_rit;
static int32_t at_tick(float t) { return (int32_t)((t + bar_rit * t * t / (2.0f * (float)pc.tbar)) * bar_spt); }
static int32_t hum(float ms) { return (int32_t)((frand() * 2.0f - 1.0f) * ms * 44.1f * (0.3f + pf(P_RUBATO))); }
static int32_t ms_s(float ms) { return (int32_t)(ms * 44.1f); }

/* loudness: lo .. hi by Dynamics, x 0..1 the music's level here */
static float loud(float x)
{
    float d = pf(P_DYN), lo = 0.22f + 0.1f * (1.0f - d), hi = lo + 0.15f + 0.5f * d;
    return fm_clampf(lo + (hi - lo) * x, 0.04f, 1.0f) * (0.94f + 0.12f * frand());
}

/* a note at a tick of the bar (extra: samples, may be early by up to LOOK); gate 0: it rings until damped */
static void note_at(float tick, int note, float vel, float len_ticks, int role, int32_t extra, int32_t gate)
{
    int32_t a = at_tick(tick) + extra + LOOK;
    ev_t *e;
#ifdef EN_HOST
    if (en_dbg_note)
        en_dbg_note(cur_bar, (int)tick, note, vel, role, (int)len_ticks);
#else
    (void)len_ticks;
#endif
    if (!(e = sched(E_KEY, a)))
        return;
    e->note = (uint8_t)note;
    e->vel = vel;
    e->gate = gate;
    e->role = (uint8_t)role;
}
static void chord_at(float tick, ch_t c)
{
    ev_t *e;
    uint16_t m = ch_pcs(c);
    int32_t a = at_tick(tick) + LOOK;
#ifdef EN_HOST
    if (en_dbg_chord)
        en_dbg_chord(cur_bar, (int)tick, ch_rootpc(c), c.t, c.bass >= 0 ? ch_basspc(c) : -1, m, mode_pcs());
#endif
    if ((e = sched(E_DAMP, a - ms_s(30.0f + 20.0f * frand()))))   /* the hand damps just before the new bass */
        e->pcs = m;
    if (!(e = sched(E_CHORD, a)))
        return;
    e->pcs = m;
    e->root = (int8_t)ch_rootpc(c);
    e->ctype = (int8_t)c.t;
    e->bass = (int8_t)(c.bass >= 0 ? ch_basspc(c) : -1);
}

/* ------------------------------------------------------- the left hand --- */
static int bass_of(ch_t c)                       /* the bass string: the root, C2 .. B2, near the last */
{
    int b = in_rng(ch_basspc(c), 36), prev = pc.lbass ? pc.lbass : 41;
    if (b + 12 <= 50 && iabs(b + 12 - prev) + 3 < iabs(b - prev))
        b += 12;
    pc.lbass = b;
    return b;
}
static int third_of(ch_t c)                      /* the chord's third (or its second, fourth: what it has) */
{
    return CT[c.t].n >= 3 ? CT[c.t].ct[1] : 7;
}
/* a dyad over the bass (two chord notes, a third or a sixth apart, near the last one: the hand moves least) */
static void dyad(ch_t c, int *o)
{
    uint16_t m = ch_pcs(c);
    int cand[8], k = 0, i, j, best = 1 << 30;
    for (i = 52; i <= 66 && k < 8; i++)
        if (m >> (i % 12) & 1u)
            cand[k++] = i;
    o[0] = cand[0], o[1] = k > 1 ? cand[1] : cand[0] + 12;
    for (i = 0; i < k; i++)
        for (j = i + 1; j < k; j++) {
            int d = cand[j] - cand[i], cost;
            if (d < 3 || d > 9)
                continue;
            cost = iabs(cand[i] - pc.dy[0]) + iabs(cand[j] - pc.dy[1]) + (d == 3 || d == 4 ? 0 : 1);
            if (cost < best)
                best = cost, o[0] = cand[i], o[1] = cand[j];
        }
    pc.dy[0] = o[0], pc.dy[1] = o[1];
}
/* a chord rolled from the bass up (ms between strings) */
static void roll(float tick, const int *v, int n, float vel, int role0, int32_t extra, float ms)
{
    int i;
    for (i = 0; i < n; i++)
        note_at(tick, v[i], vel * (0.92f + 0.06f * (float)i), 24.0f, i == 0 ? role0 : R_CHORD,
                extra + ms_s(ms * (float)i * (0.8f + 0.4f * frand())), 0);
}
static float roll_ms(void) { return 18.0f + 55.0f * pf(P_ROLL); }

/* the left hand for one chord: by the idiom. t0: its start, len its ticks, x the level, fresh: a new harmony */
static void left_hand(float t0, float len, ch_t c, float x, int fresh, int bis)
{
    int bs = bass_of(c), th3 = third_of(c), v[5];
    float dens = fm_clampf(pf(P_DENSITY) + (pc.pass > 0 ? 0.15f : -0.1f), 0.0f, 1.0f), vel = loud(x) * 0.62f;
    int open = CT[c.t].n < 3 || pc.idiom == ID_LAMENT || (pc.idiom == ID_AIR && (bis & 1));
    int32_t h = hum(3.0f);
    if (fresh)
        chord_at(t0, c);
    switch (pc.idiom) {
    case ID_AIR:                                 /* at a change: an open chord rolled; between, a quiet string */
        if (fresh) {
            v[0] = bs, v[1] = bs + 7, v[2] = bs + 12;
            v[3] = open ? bs + 19 : bs + 12 + th3;
            roll(t0, v, dens > 0.3f ? 4 : 3, vel, R_BASS, h, roll_ms() * 1.4f);
        } else if (dens > 0.45f && len >= 24.0f) {
            note_at(t0 + len * 0.5f, bs + 12, vel * 0.55f, 12.0f, R_CHORD, h, 0);
        }
        if (bis % 4 == 3 && dens > 0.55f && len >= 36.0f)   /* the phrase's end: a broken chord to turn it */
            for (int i = 0; i < 3; i++)
                note_at(t0 + len - 12.0f + (float)(i * 4), bs + (i == 0 ? 7 : i == 1 ? 12 : 12 + th3), vel * 0.5f, 4.0f,
                        R_CHORD, h, 0);
        break;
    case ID_LAMENT:                              /* the drone: the open fifth, struck at a change or every other bar */
        if (fresh || bis % 2 == 0) {
            v[0] = bs, v[1] = bs + 7;
            roll(t0, v, 2, vel * (fresh ? 1.0f : 0.8f), R_BASS, h, roll_ms());
            if (pc.var == 1 && dens > 0.35f)
                note_at(t0, bs + 12, vel * 0.5f, len, R_CHORD, h + ms_s(roll_ms() * 2.0f), 0);
        }
        if (dens > 0.3f && len >= 36.0f)
            note_at(t0 + (pc.meter == 3 ? 24.0f : 24.0f), bs + (bis & 1 ? 12 : 7), vel * 0.5f, 12.0f, R_CHORD, h, 0);
        break;
    case ID_PLANXTY:
        if (pc.meter == 3) {                     /* 3/4: the bass, a dyad on two and three; or broken eighths */
            if (dens > 0.6f && (bis & 1) && pc.pass > 0) {
                static const int8_t BR[6] = {0, 7, 12, 16, 12, 7};
                for (int i = 0; i < 6 && (float)(i * 6) < len; i++) {
                    int nn = bs + (BR[i] == 16 ? 12 + th3 : BR[i]);
                    note_at(t0 + (float)(i * 6), nn, vel * (i ? 0.5f : 0.85f), 6.0f, i ? R_CHORD : R_BASS, h, 0);
                }
            } else {
                dyad(c, v);
                note_at(t0, bs, vel * 0.9f, 12.0f, R_BASS, h, 0);
                if (len >= 24.0f) {
                    note_at(t0 + 12.0f, v[0], vel * 0.55f, 10.0f, R_CHORD, h, 0);
                    note_at(t0 + 12.0f, v[1], vel * 0.55f, 10.0f, R_CHORD, h + ms_s(8.0f), 0);
                }
                if (len >= 36.0f && dens > 0.3f) {
                    note_at(t0 + 24.0f, v[0], vel * 0.45f, 10.0f, R_CHORD, h, 0);
                    note_at(t0 + 24.0f, v[1], vel * 0.45f, 10.0f, R_CHORD, h + ms_s(8.0f), 0);
                }
            }
        } else {                                 /* 6/8: bass and chord, the fifth and chord: boom-chick, boom-chick */
            dyad(c, v);
            note_at(t0, bs, vel * 0.9f, 8.0f, R_BASS, h, 0);
            if (len >= 12.0f && dens > 0.25f) {
                note_at(t0 + 8.0f, v[0], vel * 0.45f, 4.0f, R_CHORD, h, 0);
                note_at(t0 + 8.0f, v[1], vel * 0.45f, 4.0f, R_CHORD, h + ms_s(6.0f), 0);
            }
            if (len >= 24.0f) {
                note_at(t0 + 12.0f, bs + 7, vel * 0.6f, 8.0f, R_BASS, h, 0);
                if (dens > 0.45f) {
                    note_at(t0 + 20.0f, v[0], vel * 0.4f, 4.0f, R_CHORD, h, 0);
                    note_at(t0 + 20.0f, v[1], vel * 0.4f, 4.0f, R_CHORD, h + ms_s(6.0f), 0);
                }
            }
        }
        break;
    case ID_LULLABY:                             /* a rocking broken chord */
        if (pc.meter == 2) {
            static const int8_t RK[6] = {0, 7, 12, 16, 12, 7};
            for (int i = 0; i < 6 && (float)(i * 4) < len; i++) {
                int nn = bs + (RK[i] == 16 ? 12 + th3 : RK[i]);
                if (i == 3 && dens < 0.3f)
                    continue;
                note_at(t0 + (float)(i * 4), nn, vel * (i == 0 ? 0.8f : i == 3 ? 0.5f : 0.42f), 4.0f,
                        i ? R_CHORD : R_BASS, h + ms_s(4.0f * (float)i), 0);
            }
        } else {
            note_at(t0, bs, vel * 0.8f, 12.0f, R_BASS, h, 0);
            if (len >= 24.0f)
                note_at(t0 + 12.0f, bs + 7, vel * 0.45f, 12.0f, R_CHORD, h, 0);
            if (len >= 36.0f)
                note_at(t0 + 24.0f, bs + 12 + (dens > 0.4f ? th3 : 0), vel * 0.42f, 12.0f, R_CHORD, h, 0);
        }
        break;
    case ID_STRATH:                              /* the bass in octaves, the fifth on three; the chord between */
        note_at(t0, bs, vel * 0.85f, 12.0f, R_BASS, h, 0);
        if (dens > 0.3f)
            note_at(t0, bs + 12, vel * 0.5f, 12.0f, R_CHORD, h + ms_s(10.0f), 0);
        dyad(c, v);
        if (len >= 24.0f && dens > 0.4f) {
            note_at(t0 + 12.0f, v[0], vel * 0.4f, 6.0f, R_CHORD, h, 0);
            note_at(t0 + 12.0f, v[1], vel * 0.4f, 6.0f, R_CHORD, h + ms_s(6.0f), 0);
        }
        if (len >= 48.0f) {
            note_at(t0 + 24.0f, bs + 7, vel * 0.65f, 12.0f, R_BASS, h, 0);
            if (dens > 0.55f) {
                note_at(t0 + 36.0f, v[0], vel * 0.4f, 6.0f, R_CHORD, h, 0);
                note_at(t0 + 36.0f, v[1], vel * 0.4f, 6.0f, R_CHORD, h + ms_s(6.0f), 0);
            }
        }
        break;
    default:                                     /* the hornpipe: oom-pah */
        dyad(c, v);
        note_at(t0, bs, vel * 0.85f, 12.0f, R_BASS, h, 0);
        if (len >= 24.0f) {
            note_at(t0 + 12.0f, v[0], vel * 0.45f, 8.0f, R_CHORD, h, 0);
            note_at(t0 + 12.0f, v[1], vel * 0.45f, 8.0f, R_CHORD, h + ms_s(6.0f), 0);
        }
        if (len >= 48.0f) {
            note_at(t0 + 24.0f, bs + 7 <= 50 ? bs + 7 : bs - 5, vel * 0.65f, 12.0f, R_BASS, h, 0);
            if (dens > 0.3f) {
                note_at(t0 + 36.0f, v[0], vel * 0.42f, 8.0f, R_CHORD, h, 0);
                note_at(t0 + 36.0f, v[1], vel * 0.42f, 8.0f, R_CHORD, h + ms_s(6.0f), 0);
            }
        }
        break;
    }
}

/* ------------------------------------------------------------ the tune --- */
/* a note for this moment: near the last (steps and thirds above all, the old tunes' leaps of a fourth and fifth now
 * and then, a leap turned back), the chord's notes on the strong beats and long notes, the mode's between, the
 * gapped scale's notes preferred (only them in a pentatonic style); toward the phrase's contour. end: 1 a chord
 * note, 2 home (the tonic above all, the fifth, the third) */
static int mel_pick(ch_t c, int strong, int longn, float target, int end)
{
    float w[40], tot = 0.0f, r;
    int n, k = 0, cand[40];
    uint16_t chord = ch_pcs(c), sc = mode_pcs(), pent = pent_pcs();
    for (n = pc.mlo; n <= pc.mhi && k < 40; n++) {
        int pcl = n % 12, iv = n - pc.mprev, a = iv < 0 ? -iv : iv, in = chord >> pcl & 1u;
        int rel = (pcl - en_key + 12) % 12;
        float x;
        if (!(sc >> pcl & 1u))
            continue;
        x = a == 0 ? 0.7f : a <= 2 ? 3.0f : a <= 4 ? 2.0f : a == 5 ? 1.0f : a == 7 ? 0.6f : a <= 9 ? 0.15f
            : a == 12 ? 0.2f : 0.0f;
        if (pc.mleap >= 5 || pc.mleap <= -5) {   /* after a leap: back by step */
            if (iv != 0 && (iv > 0) == (pc.mleap > 0))
                x *= 0.08f;
            else if (a <= 2 && a > 0)
                x *= 2.5f;
        }
        if (pc.mres && (a == 0 || a > 2))        /* a passing note goes on by step */
            x *= 0.1f;
        if (in)
            x *= strong ? 3.0f : 1.4f;
        else
            x *= strong ? 0.06f : longn ? 0.15f : 1.0f;
        if (!(pent >> pcl & 1u))                 /* outside the gapped scale */
            x *= pc.pent ? 0.0f : (strong || longn) ? 0.2f : 0.55f;
        if (end == 1 && !in)
            x = 0.0f;
        if (end == 2)
            x *= rel == 0 ? 4.0f : rel == 7 ? 1.2f : (rel == 3 || rel == 4) ? 0.9f : 0.0f;
        if (n == pc.mprev && pc.mprev == pc.mprev2)
            x *= 0.05f;
        else if (n == pc.mprev2 && n != pc.mprev)
            x *= 0.5f;
        {
            float d = ((float)n - target) * 0.25f;
            x *= 1.0f / (1.0f + d * d);
        }
        if (x <= 0.0f)
            continue;
        x *= x;
        cand[k] = n;
        w[k++] = x;
        tot += x;
    }
    if (!k || tot <= 0.0f) {                     /* nothing fits: the nearest chord note */
        int best = pc.mprev, bd = 99;
        for (n = pc.mlo; n <= pc.mhi; n++)
            if ((chord >> (n % 12) & 1u) && iabs(n - pc.mprev) < bd) {
                bd = iabs(n - pc.mprev);
                best = n;
            }
        n = best;
    } else {
        r = trand() * tot;
        n = cand[k - 1];
        for (k = 0; k < 40; k++) {
            r -= w[k];
            if (r <= 0.0f) {
                n = cand[k];
                break;
            }
        }
    }
    pc.mleap = n - pc.mprev;
    pc.mprev2 = pc.mprev;
    pc.mprev = n;
    pc.mres = !(chord >> (n % 12) & 1u);
    return n;
}

static float contour(float pos)                  /* -1 .. 1 over a phrase */
{
    switch (pc.shape) {
    case 0: return -0.5f + 1.3f * fm_sinf(FM_PI * pos);      /* an arch */
    case 1: return 0.8f - 1.5f * pos;                        /* falling (the laments) */
    default: return -0.6f + 1.4f * fm_sinf(FM_PI * fm_minf(pos * 1.3f, 1.0f)) - 0.3f * pos;   /* rising late */
    }
}

/* a bar's rhythm, by Density: a few notes or more; a cadence's long last note */
static int pick_rhy(int last, float dens)
{
    float w[16], tot = 0.0f, want = 1.2f + (pc.idiom == ID_AIR || pc.idiom == ID_LAMENT ? 2.2f : 3.6f) * dens, r;
    int i;
    for (i = 0; i < pc.nr; i++) {
        float d = (float)pc.R[i].n - want;
        int ln = pc.R[i].du[pc.R[i].n - 1];
        w[i] = fm_expf(-d * d * 0.35f);
        if (last && (ln < (pc.tbar >= 36 ? 18 : 12) || pc.R[i].n > 3))
            w[i] = 0.0f;
        if (last && pc.R[i].n <= 2)
            w[i] += 0.4f;
        tot += w[i];
    }
    if (tot <= 0.0f)
        return 0;
    r = trand() * tot;
    for (i = 0; i < pc.nr; i++) {
        r -= w[i];
        if (r <= 0.0f)
            return i;
    }
    return 0;
}
static ch_t bar_ch(float tick) { return (pc.at2 > 0 && tick >= (float)pc.at2) ? pc.ch[1] : pc.ch[0]; }

/* ---- the ornaments, a harper's: chosen afresh each time (a repeat is the same tune, ornamented anew) */
static float orn_x(void)
{
    static const float IX[ID_N] = {1.3f, 0.9f, 1.1f, 0.45f, 1.0f, 0.9f};
    return pf(P_ORN) * IX[(unsigned)pc.idiom < ID_N ? pc.idiom : 0];
}
/* a glissando: the strings swept up (or down) the mode into a note, ringing as they go */
static void gliss(float tick, int to, float vel, int up, int32_t lag)
{
    int n = to, k, steps = 7 + tirand(4);
    float span = 180.0f + 160.0f * trand();
    for (k = 0; k < steps; k++)
        n = scale_step(n, up ? -1 : 1);
    for (k = 0; k < steps; k++) {
        float t = (float)k / (float)steps;
        note_at(tick, n, vel * (0.3f + 0.4f * t), 1.0f, R_ORN, lag - ms_s(span * (1.0f - t)), ms_s(700.0f));
        n = scale_step(n, up ? 1 : -1);
    }
}
static int orn_step(int n, int dir)             /* a grace's string: the next of the mode (of the pentatonic in one) */
{
    uint16_t sc = pc.pent ? pent_pcs() : mode_pcs();
    do
        n += dir;
    while (!(sc >> (n % 12) & 1u));
    return n;
}
static void tune_note(float on, int n, float vel, float du, int strong, int last, int32_t lag)
{
    float o = orn_x(), r = trand();
    int up = orn_step(n, 1), dn = orn_step(n, -1);
    const float beat = 12.0f;
    int32_t g = ms_s(90.0f);
    if (last && pc.bar < pc.coda && trand() < pf(P_ROLL) * 0.35f && (pc.idiom == ID_AIR || pc.idiom == ID_LULLABY ||
                                                                       pc.idiom == ID_PLANXTY)) {
        gliss(on, n, vel, trand() < 0.75f, lag);  /* a glissando into the cadence */
    } else if (du >= beat * 1.5f && r < o * 0.22f && pc.idiom != ID_LULLABY) {   /* a triplet roll on a long note */
        note_at(on, n, vel, 2.0f, R_TUNE, lag, 0);
        note_at(on + 2.0f, up, vel * 0.6f, 2.0f, R_ORN, lag, g);
        note_at(on + 4.0f, n, vel * 0.85f, du - 4.0f, R_TUNE, lag, 0);
        return;
    } else if (r < o * (strong ? 0.5f : 0.25f) * (du >= 8.0f ? 1.0f : 0.4f)) {
        if ((pc.idiom == ID_AIR || pc.idiom == ID_LAMENT) && trand() < 0.4f) {   /* a slide from below */
            note_at(on, scale_step(dn, -1), vel * 0.45f, 1.0f, R_ORN, lag - ms_s(80.0f), g);
            note_at(on, dn, vel * 0.5f, 1.0f, R_ORN, lag - ms_s(40.0f), g);
        } else {                                 /* a grace note: the string above (a cut), now and then below */
            int gn = trand() < 0.8f ? up : dn;
            note_at(on, gn, vel * 0.55f, 1.0f, R_ORN, lag - ms_s(pc.idiom == ID_STRATH || pc.idiom == ID_HORNPIPE ?
                                                                    28.0f : 45.0f), g);
        }
    }
    note_at(on, n, vel, du, R_TUNE, lag, 0);
}

/* one bar of the tune: the strain's bar as first played, or new. plan: 0 new, 1 the theme's bar `src` again
 * (refitted to the chord), 2 new and like bar `src` (its rhythm, near its notes); end: 0, 1 a half close, 2 home */
static void tune_bar(int s, int bis, int plan, int src, int end, float x, int32_t lag)
{
    theme_t *t = &th[s];
    int replay = t->have >> bis & 1u, ri, i;
    const rhy_t *rh;
    float dens = pf(P_DENSITY);
    if (replay)
        ri = t->r[bis];
    else if (plan >= 1 && (t->have >> src & 1u))
        ri = t->r[src];
    else
        ri = pick_rhy(end != 0, dens);
    if (ri >= pc.nr)
        ri = 0;
    rh = &pc.R[ri];
    pc.last_on = -1;
    for (i = 0; i < rh->n && i < 8; i++) {
        int on = rh->on[i], du = rh->du[i], strong = on % (pc.meter == 3 ? 36 : 24) == 0 || du >= 18;
        ch_t c = bar_ch((float)on);
        int last = end && i == rh->n - 1, n;
        float pos = ((float)((bis % 4) * pc.tbar + on)) / (float)(4 * pc.tbar);
        float target = pc.centre + 5.0f * contour(pos);
        if (pc.meter == 2)
            strong = on % 12 == 0;
        if (replay) {
            n = t->n[bis][i];
            pc.mleap = n - pc.mprev;
            pc.mprev2 = pc.mprev;
            pc.mprev = n;
            pc.mres = 0;
        } else if (plan == 1 && (t->have >> src & 1u) && i < t->n[src][7]) {
            n = t->n[src][i];
            if ((strong || last) && !(ch_pcs(c) >> (n % 12) & 1u)) {   /* refit: the nearest note that fits */
                pc.mprev = n;
                pc.mleap = 0;
                pc.mres = 0;
                n = mel_pick(c, 1, 1, (float)n, last ? end : 1);
            } else {
                pc.mleap = n - pc.mprev;
                pc.mprev2 = pc.mprev;
                pc.mprev = n;
                pc.mres = 0;
            }
        } else if (plan == 2 && (t->have >> src & 1u) && i < 7) {
            n = mel_pick(c, strong, du >= 18, (float)t->n[src][i] + (s ? 2.0f : 0.0f), last ? end : 0);
        } else {
            n = mel_pick(c, strong, du >= 18, target, last ? end : 0);
        }
        if (!replay && i < 7)
            t->n[bis][i] = (int8_t)n;
        {
            float acc = (on == 0 ? 1.08f : strong ? 1.0f : 0.9f) * (du >= 12 ? 1.03f : 0.95f);
            tune_note((float)on, n, loud(x) * acc, (float)du, strong, last && bis == 7, lag + hum(10.0f));
        }
        pc.last_on = on;
    }
    if (!replay) {
        t->r[bis] = (uint8_t)ri;
        t->n[bis][7] = (int8_t)(rh->n < 7 ? rh->n : 7);
        t->have |= (uint8_t)(1u << bis);
    }
}

/* the tune's plan in a strain of eight: a phrase that opens (bars 0-3, a half close) and one that answers (its first
 * two bars the opening's again, a new climb, home) */
static void strain_tune(const bar_t *f, float x, int32_t lag)
{
    int s = f->kind == 'B', b = f->bis;
    if (b == 0 || b == 4) {
        pc.shape = pc.idiom == ID_LAMENT ? 1 : s ? 0 : (b == 0 ? tirand(3) : 0);
        pc.centre = (float)(pc.mlo + pc.mhi) * 0.5f + (s ? 3.0f : -1.0f) + (b == 4 ? 1.0f : 0.0f);
    }
    if (b == 6)
        pc.centre += 2.0f;
    switch (b) {
    case 0: tune_bar(s, 0, 0, 0, 0, x, lag); break;
    case 1: tune_bar(s, 1, 0, 0, 0, x, lag); break;
    case 2: tune_bar(s, 2, trand() < 0.5f ? 2 : 0, 0, 0, x, lag); break;
    case 3: tune_bar(s, 3, 0, 0, 1, x, lag); break;
    case 4: tune_bar(s, 4, 1, 0, 0, x, lag); break;
    case 5: tune_bar(s, 5, 1, 1, 0, x, lag); break;
    case 6: tune_bar(s, 6, 0, 0, 0, x, lag); break;
    default: tune_bar(s, 7, 0, 0, 2, x, lag); break;
    }
}

/* the phrase's push and pull: a bar's tempo (x the base), and the slowing through its last bar */
static float bar_tempo(int bis, float *rit)
{
    float r = pf(P_RUBATO), f, fr = pc.idiom == ID_AIR || pc.idiom == ID_LAMENT ? 2.2f : 1.0f;
    static const float PUSH[4] = {0.0f, 0.04f, 0.02f, -0.07f};
    f = 1.0f + r * PUSH[bis & 3] * fr + pc.drift;
    *rit = (bis & 3) == 3 ? r * (bis == 7 ? 0.32f : 0.16f) * fr : 0.0f;
    return f;
}

/* ---- the opening and the close: the tonic rolled across the harp, a glissando first now and then */
static void open_chord(float tick, float x, int full)
{
    ch_t c = {0, -1, (uint8_t)(pc.mode == M_DOR || pc.mode == M_AEO ? T_MIN : T_MAJ)};
    int bs = bass_of(c), th3 = third_of(c), v[8], n = 0;
    float ms = 70.0f + 80.0f * pf(P_ROLL);
    chord_at(tick, c);
    v[0] = bs;
    v[1] = bs + 7;
    v[2] = bs + 12;
    v[3] = bs + 12 + th3;
    n = 4;
    if (full) {                                  /* on up into the tune's strings: tonic, third, fifth, tonic */
        v[4] = in_rng(en_key, pc.tonic - 5);
        v[5] = in_rng((en_key + th3) % 12, v[4] + 1);
        v[6] = in_rng((en_key + 7) % 12, v[5] + 1);
        v[7] = v[4] + 12;
        n = 8;
    }
    roll(tick, v, n, loud(x) * 0.7f, R_BASS, 0, ms);
}

/* ----------------------------------------------------------- the bars --- */
enum { BK_INTRO, BK_BODY, BK_FINAL };
static void play_bar(int b)
{
    const bar_t *f;
    float x, rit, tb = (float)pc.tbar;
    int32_t lag = ms_s(8.0f + 6.0f * pf(P_RUBATO));
    int i;
    if (b < pc.intro) {                          /* the opening, out of time */
        bar_spt = pc.spt * (1.25f + 0.3f * pf(P_RUBATO));
        bar_rit = 0.3f;
        if (pf(P_ROLL) > 0.3f && trand() < pf(P_ROLL)) {
            gliss(2.0f, in_rng(en_key, pc.mlo + 7), loud(0.3f), 1, ms_s(400.0f));
            open_chord(2.0f, 0.4f, 1);
        } else {
            open_chord(0.0f, 0.4f, 1);
        }
        return;
    }
    if (b >= pc.coda) {                          /* the close: the tonic, rolled slowly from the bottom to the top */
        bar_spt = pc.spt * 1.3f;
        bar_rit = 0.0f;
        open_chord(0.0f, 0.42f, 1);
        return;
    }
    f = &form[(b - pc.intro) % pc.flen];
    pc.ch[0] = f->c[0];
    pc.at2 = f->c[1].t != T_N ? pc.tbar / 2 : -1;
    if (pc.at2 > 0)
        pc.ch[1] = f->c[1];
    bar_spt = pc.spt / bar_tempo(f->bis, &rit);
    if (pc.pass == pc.nch - 1 && f->bis == 7 && (b - pc.intro) % pc.flen == pc.flen - 1)
        rit = 0.35f + 0.4f * pf(P_RUBATO);       /* the last bar of all: a broad ritardando */
    bar_rit = rit;
    x = (f->kind == 'B' ? 0.66f : 0.56f) * (0.88f + 0.24f * fm_sinf(FM_PI * (float)f->bis * 0.125f)) *
        (pc.pass > 0 ? 1.06f : 1.0f);
    for (i = 0; i < (pc.at2 > 0 ? 2 : 1); i++) {
        float t0 = i ? (float)pc.at2 : 0.0f, len = pc.at2 > 0 ? (float)pc.at2 : tb;
        ch_t c = pc.ch[i];
        int fresh = c.root != pc.prev.root || c.t != pc.prev.t || f->bis == 0 || pc.prev.t == T_N;
        left_hand(t0, len, c, x, fresh, f->bis);
        pc.prev = c;
    }
    strain_tune(f, x, lag);
}

/* ----------------------------------------------------------- planning --- */
static int nform;
static void strain(const char *s, int kind, int rep)
{
    ch_t c[2];
    int n = 0;
    while (*s && nform < FMAX && n < 8) {
        bar_t *d;
        if (!parse_bar(&s, c))
            continue;
        d = &form[nform++];
        d->c[0] = c[0];
        d->c[1] = c[1];
        d->kind = (uint8_t)kind;
        d->bis = (uint8_t)n++;
        d->rep = (uint8_t)rep;
    }
}

static void plan(void)
{
    float bar_s = pc.spt * (float)pc.tbar / EN_SR, want;
    want = (float)LEN_MIN[par[P_LENGTH] < 0 ? 0 : par[P_LENGTH] > 4 ? 4 : par[P_LENGTH]] * 60.0f * (0.88f + 0.24f * trand());
    pc.nch = clampi((int)((want / bar_s - 2.0f) / (float)pc.flen + 0.5f), 1, 6);
    pc.intro = 1;
    pc.coda = pc.intro + pc.nch * pc.flen;
    pc.nbars = pc.coda + 1;
    en_nchorus = (uint8_t)pc.nch;
    en_track_len_ms = (uint32_t)((float)pc.nbars * bar_s * 1000.0f + 10000.0f);
}

static void tempo_set(void)
{
    int bpm = par[P_TEMPO];
    en_bpm = (uint8_t)bpm;
    pc.spt = EN_SR * 60.0f / ((float)bpm * (float)TPB);
}

static void new_piece(void)
{
    uint32_t seed;
    const style_t *s = sty(style_i);
    int k, m, tries = 0;
    en_track_no++;
    seed = en_track_rand(en_seed_base, en_track_no);
    en_track_seed = seed;
    trng = seed ^ ((uint32_t)style_i * 0x9E3779B1u) ^ 0x5bd1e995u;   /* each style its own tune from the same seed */
    if (!trng)
        trng = 1u;
    __builtin_memset(&pc, 0, sizeof pc);
    __builtin_memset(th, 0, sizeof th);
    nform = 0;
    pc.idiom = s->idiom;
    pc.var = s->var;
    pc.rsize = s->room;
    pc.pent = s->pent;
    do                                           /* the mode: one of the style's */
        m = tirand(M_N);
    while (!(s->modes >> m & 1u) && ++tries < 50);
    if (!(s->modes >> m & 1u))
        m = M_ION;
    pc.mode = m;
    {                                            /* the key: where a lever harp in E flat sits well for the mode */
        static const int8_t KEYS[M_N][5] = {{2, 7, 0, 5, 9}, {2, 9, 4, 7, 0}, {2, 9, 7, 0, 4}, {9, 4, 2, 7, 0}};
        en_key = (uint8_t)KEYS[m][tirand(5)];
    }
    switch (pc.idiom) {
    case ID_AIR: pc.meter = pc.var ? 3 : 4; break;
    case ID_PLANXTY: pc.meter = pc.var ? 3 : 2; break;
    case ID_LAMENT: pc.meter = pc.var ? 4 : 3; break;
    case ID_LULLABY: pc.meter = pc.var ? 3 : 2; break;
    default: pc.meter = 4; break;
    }
    en_compound = (uint8_t)(pc.meter == 2);
    pc.tbar = pc.meter * TPB;
    pc.R = pc.meter == 2 ? R68 : pc.meter == 3 ? R34 : pc.idiom == ID_STRATH ? R_STR : pc.idiom == ID_HORNPIPE ? R_HP
                                                                                                             : R_AIR;
    pc.nr = pc.meter == 2 ? NA(R68) : pc.meter == 3 ? NA(R34) : pc.idiom == ID_STRATH ? NA(R_STR)
                                                               : pc.idiom == ID_HORNPIPE ? NA(R_HP) : NA(R_AIR);
    {                                            /* the strains, from the mode's tables */
        const char *a, *b;
        if (pc.idiom == ID_LAMENT && (m == M_DOR || m == M_AEO) && trand() < 0.6f) {
            a = DRONE_A[tirand(NA(DRONE_A))];
            b = DRONE_B[tirand(NA(DRONE_B))];
        } else
            switch (m) {
            case M_ION: a = ION_A[tirand(NA(ION_A))], b = ION_B[tirand(NA(ION_B))]; break;
            case M_MIX: a = MIX_A[tirand(NA(MIX_A))], b = MIX_B[tirand(NA(MIX_B))]; break;
            case M_DOR: a = DOR_A[tirand(NA(DOR_A))], b = DOR_B[tirand(NA(DOR_B))]; break;
            default: a = AEO_A[tirand(NA(AEO_A))], b = AEO_B[tirand(NA(AEO_B))]; break;
            }
        if (pc.idiom == ID_PLANXTY || pc.idiom == ID_STRATH || pc.idiom == ID_HORNPIPE) {   /* AABB */
            strain(a, 'A', 0);
            strain(a, 'A', 1);
            strain(b, 'B', 0);
            strain(b, 'B', 1);
        } else if (pc.idiom == ID_LAMENT) {      /* ABA */
            strain(a, 'A', 0);
            strain(b, 'B', 0);
            strain(a, 'A', 1);
        } else {                                 /* AABA */
            strain(a, 'A', 0);
            strain(a, 'A', 1);
            strain(b, 'B', 0);
            strain(a, 'A', 2);
        }
    }
    pc.flen = nform;
    en_mode = (uint8_t)pc.mode;
    en_idiom = (uint8_t)pc.idiom;
    en_meter = (uint8_t)pc.meter;
    en_scale_pcs = mode_pcs();
    pc.drift = 0.0f;
    tempo_set();
    plan();
    /* the tune's register: the tonic between G4 and F#5, the tune a sixth below it to an octave and more above */
    k = in_rng(en_key, 67);
    pc.tonic = k;
    pc.mlo = k - (pc.idiom == ID_LAMENT ? 7 : 8);
    pc.mhi = k + (pc.idiom == ID_LAMENT ? 10 : pc.idiom == ID_LULLABY ? 9 : 12);
    pc.mprev = pc.mprev2 = k;
    pc.centre = (float)k;
    pc.lbass = 0;
    pc.dy[0] = 57, pc.dy[1] = 61;
    pc.prev = CH_NONE;
    cur_bar = 0;
    en_track_ms = 0;
    pstart = en_now_ms;
    en_phase = PH_INTRO;
    en_section = 'I';
    en_chorus = 0;
    en_tracks_played++;
}

/* -------------------------------------------------------------- render --- */
static float bar_left;                           /* samples to the next bar */
static int gap_left, ring_left;                  /* the close's ringing, the quiet after: samples */
static float fade = 1.0f, fade_t = 1.0f, fade_rate;
static int skipping;

static void compose(void)
{
    int b = pc.bar;
    if (en_repeat_on && b >= pc.coda && b < pc.nbars)
        b = pc.intro;                            /* repeat: the tune again, no close */
    if (b >= pc.nbars) {
        en_phase = PH_END;
        ring_left = (int)(EN_SR * (6.0f + 4.0f * pf(P_RING)));
        pc.bar = b;
        return;
    }
    cur_bar = b;
    if (b % 8 == 0)                              /* the tempo wanders a little */
        pc.drift = pf(P_RUBATO) * 0.025f * (trand() * 2.0f - 1.0f);
    en_phase = (uint8_t)(b < pc.intro ? PH_INTRO : b < pc.coda ? PH_BODY : PH_END);
    if (b >= pc.intro && b < pc.coda) {
        const bar_t *f = &form[(b - pc.intro) % pc.flen];
        pc.pass = (b - pc.intro) / pc.flen;
        en_chorus = (uint8_t)(pc.pass + 1);
        en_section = f->kind;
    } else {
        en_chorus = 0;
        en_section = (uint8_t)(b < pc.intro ? 'I' : 'E');
    }
    play_bar(b);
    if (b < pc.intro)                            /* the opening: two beats' ringing and a breath, then the tune */
        bar_left += (float)at_tick(fm_minf((float)pc.tbar, 24.0f)) + EN_SR * 0.3f;
    else
        bar_left += (float)at_tick((float)pc.tbar);
    pc.bar = b + 1;
}

static void quiet(void)
{
    int i;
    for (i = 0; i < NV; i++)
        hv[i].on = 0;
    for (i = 0; i < NEV; i++)
        evq[i].used = 0;
    ev_n = 0;
}

static void play_on(int on)
{
    int i;
    if (on && !en_playing) {
        en_playing = 1;
    } else if (!on && en_playing) {              /* resting: nothing new; the strings damped by the hands */
        en_playing = 0;
        for (i = 0; i < NEV; i++)
            evq[i].used = 0;
        ev_n = 0;
        for (i = 0; i < NV; i++)
            if (hv[i].on && !hv[i].player)
                damp(&hv[i], 0.15f);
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
                pluck(a, (float)b * (1.0f / 127.0f), 0, 1, 3);
            else
                key_off_player(a);
            break;
        case C_PANIC: quiet(); break;
        }
    }
}

#define BLK 256
static float bufl[BLK], bufr[BLK];
static float hp_l, hp_r, lev, airg;
static float bd1[4], bd2[4];                     /* the soundbox's two resonances (a biquad each: x1 x2 y1 y2) */
static float fire_env, fire_lp, fire_hp, fire_pan, fire_rum, fire_mod, fire_hiss, fire_hiss_e;
static float part_gs[4] = {1.0f, 1.0f, 1.0f, 1.0f}, room_gs = 1.0f;
static float vu_acc_l, vu_acc_r;
static uint32_t vu_n;

static float mix_g(int p) { return par[p] <= 0 ? 0.0f : fm_db2lin((float)(par[p] - EN_MIX_0DB)); }

void en_init(void)
{
    int i;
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
    for (i = 0; i < (int)(sizeof rv_buf / sizeof rv_buf[0]); i++)
        rv_buf[i] = 0.0f;
    for (i = 0; i < 4; i++) {
        part_gs[i] = 1.0f;
        en_part_peak[i] = 0.0f;
        bd1[i] = bd2[i] = 0.0f;
    }
    room_gs = 1.0f;
    hp_l = hp_r = lev = airg = 0.0f;
    fire_env = fire_lp = fire_hp = fire_pan = fire_rum = fire_mod = fire_hiss = fire_hiss_e = 0.0f;
    quiet();
    style_i = 0;
    skipping = 0;
    fade = fade_t = 1.0f;
    gap_left = ring_left = 0;
    en_track_no = 0;
    en_tracks_played = 0;
    en_notes_played = 0;
    en_ch_w = 0;
    en_damp_ms = 0;
    new_piece();
    bar_left = EN_SR * 0.3f;
}

/* the strings: each into the bus at its part's level (ramped across the block) */
#define BRIDGE 1.7f                              /* the bridge hears the string's slope too: its motion, brighter */
static void render_harp(uint32_t n)
{
    int i, p;
    uint32_t j;
    const float lv = 0.62f;
    float g1[4], tg[4], a = fm_minf((float)n / (0.03f * EN_SR), 1.0f), pk[4] = {0, 0, 0, 0};
    int voices = 0;
    tg[0] = mix_g(P_TUNE), tg[1] = mix_g(P_CHORD), tg[2] = mix_g(P_BASS), tg[3] = 1.0f;
    for (p = 0; p < 4; p++) {
        g1[p] = part_gs[p] + (tg[p] - part_gs[p]) * a;
        if (tg[p] == 0.0f && g1[p] < 1e-3f)
            g1[p] = 0.0f;
    }
    for (i = 0; i < NV; i++) {
        hv_t *v = &hv[i];
        float *b, b0, b1, c, x1, f1, a1, gd, gl, gr, dgl, dgr, snap, snapd, sh, bz, att = v->att, atti = v->atti;
        int pp, nn;
        if (!v->on)
            continue;
        voices++;
        b = v->b, pp = v->p, nn = v->n;
        b0 = v->b0, b1 = v->b1, c = v->c, x1 = v->x1, f1 = v->f1, a1 = v->a1, gd = v->gd;
        snap = v->snap, snapd = v->snapd, sh = v->sh, bz = v->buzz;
        gl = v->gl * lv * part_gs[v->part];
        gr = v->gr * lv * part_gs[v->part];
        dgl = (v->gl * lv * g1[v->part] - gl) / (float)n;
        dgr = (v->gr * lv * g1[v->part] - gr) / (float)n;
        if (snap > 1e-5f || att < 1.0f) {        /* the pluck's first moments */
            for (j = 0; j < n; j++) {
                float x = b[pp], f = b0 * x + b1 * x1, y, s, dx = x - x1;
                x1 = x;
                y = c * (f - a1) + f1;
                f1 = f;
                a1 = y;
                b[pp] = y * gd;
                if (++pp >= nn)
                    pp = 0;
                {
                    float z = noise();
                    sh += (z - sh) * 0.5f;          /* (the snap: noise, its top softened) */
                    s = (x + BRIDGE * dx + bz * x * fm_fabsf(x) + snap * sh) * att;
                    att = fm_minf(att + atti, 1.0f);
                }
                snap *= snapd;
                bufl[j] += s * gl;
                bufr[j] += s * gr;
                gl += dgl, gr += dgr;
            }
            if (snap < 1e-5f)
                snap = 0.0f;
        } else {                                 /* the ring: in runs up to the loop's end (no wrap test a sample) */
            j = 0;
            while (j < n) {
                uint32_t m = n - j, k;
                float *q = b + pp, *ol = bufl + j, *orr = bufr + j;
                if (m > (uint32_t)(nn - pp))
                    m = (uint32_t)(nn - pp);
                for (k = 0; k < m; k++) {
                    float x = q[k], f = b0 * x + b1 * x1, y, dx = x - x1;
                    x1 = x;
                    y = c * (f - a1) + f1;
                    f1 = f;
                    a1 = y;
                    q[k] = y * gd;
                    x += BRIDGE * dx + bz * x * fm_fabsf(x);   /* heard at the bridge; the bass wires buzz */
                    ol[k] += x * gl;
                    orr[k] += x * gr;
                    gl += dgl, gr += dgr;
                }
                pp += (int)m;
                if (pp >= nn)
                    pp = 0;
                j += m;
            }
        }
        v->p = pp, v->x1 = x1, v->f1 = f1, v->a1 = a1, v->snap = snap, v->sh = sh, v->att = att;
        v->est *= fm_expf(v->lgs * (float)n);
        {
            float l = v->est * g1[v->part];
            if (l > pk[v->part])
                pk[v->part] = l;
        }
        if (v->gate > 0) {                       /* a grace's or a glissando's time: then the finger stops it */
            v->gate -= (int32_t)n;
            if (v->gate <= 0) {
                v->gate = 0;
                damp(v, 0.08f + 0.3f * pf(P_RING));
            }
        }
        if (v->est < 2.5e-4f || (g1[v->part] == 0.0f && part_gs[v->part] == 0.0f)) {   /* rung out, or muted */
            v->on = 0;
            if (!v->damped)
                log_off(v);
        }
    }
    for (p = 0; p < 4; p++) {
        part_gs[p] = g1[p];
        en_part_peak[p] = fm_maxf(en_part_peak[p] * 0.98f, pk[p]);
    }
    en_voices = (uint8_t)voices;
}

/* the soundbox: two resonances (its air and its board) under the strings; a biquad band-pass each */
static void render_body(uint32_t n)
{
    static float c1[5], c2[5];
    static int ready;
    uint32_t j;
    if (!ready) {
        float f[2] = {190.0f, 460.0f}, Q[2] = {2.2f, 2.6f}, *cc[2] = {c1, c2};
        int k;
        for (k = 0; k < 2; k++) {
            float w = FM_TWO_PI * f[k] / EN_SR, al = fm_sinf(w) / (2.0f * Q[k]), a0 = 1.0f + al;
            cc[k][0] = al / a0, cc[k][1] = 0.0f, cc[k][2] = -al / a0;
            cc[k][3] = -2.0f * fm_cosf(w) / a0, cc[k][4] = (1.0f - al) / a0;
        }
        ready = 1;
    }
    for (j = 0; j < n; j++) {
        float m = (bufl[j] + bufr[j]) * 0.5f, y1, y2;
        y1 = c1[0] * m + c1[2] * bd1[1] - c1[3] * bd1[2] - c1[4] * bd1[3];
        bd1[1] = bd1[0], bd1[0] = m, bd1[3] = bd1[2], bd1[2] = y1;
        y2 = c2[0] * m + c2[2] * bd2[1] - c2[3] * bd2[2] - c2[4] * bd2[3];
        bd2[1] = bd2[0], bd2[0] = m, bd2[3] = bd2[2], bd2[2] = y2;
        m = 0.9f * y1 + 0.55f * y2;
        bufl[j] += m;
        bufr[j] += m;
    }
}

/* the room (its level the mix's Room) and the fire in it: a turf fire's crackle (pops of filtered noise, the odd
 * louder snap), its low breath, a hiss of damp sods now and then */
static void render_room(uint32_t n)
{
    uint32_t j;
    float rs = (float)pc.rsize * 0.01f * (0.5f + pf(P_SPACE)), g = fm_minf(0.6f + 0.3f * rs, 0.9f), damp = 0.38f,
          send = 0.42f;
    float tg = mix_g(P_ROOM), r1 = room_gs + (tg - room_gs) * fm_minf((float)n / (0.03f * EN_SR), 1.0f);
    float wl = 0.16f + 0.42f * fm_minf(rs, 1.2f), wet0 = wl * room_gs, dw = (wl * r1 - wet0) / (float)n, wet = wet0;
    float fx = pf(P_FIRE) * pf(P_FIRE), fg0 = fx * room_gs * airg, dfg = (fx * r1 * airg - fg0) / (float)n, fg = fg0;
    float rate = (3.0f + 9.0f * pf(P_FIRE)) / EN_SR, pk = 0.0f;
    if (tg == 0.0f && r1 < 1e-3f)
        r1 = 0.0f;
    airg += ((en_playing ? 1.0f : 0.0f) - airg) * fm_minf((float)n / (EN_SR * 0.4f), 1.0f);
    fire_mod += (frand() - fire_mod) * 0.02f;   /* the fire's mood, block to block */
    for (j = 0; j < n; j++) {
        float in = (bufl[j] + bufr[j]) * 0.5f * send, x[4], sum, yl, yr, z, cr, rum;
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
        z = noise();
        /* the fire: a pop now and then (a short burst, its size at random, a few big snaps) */
        if (fg > 1e-5f && (float)(xs(&nrng) >> 8) * (1.0f / 16777216.0f) < rate * (0.6f + 0.8f * fire_mod)) {
            float r = frand();
            fire_env = fm_maxf(fire_env, (0.05f + 0.25f * r * r) * (r > 0.94f ? 2.6f : 1.0f));
            fire_pan = frand() * 0.8f - 0.4f;
        }
        fire_lp += (z - fire_lp) * 0.45f;        /* the pop's colour: band-passed noise */
        fire_hp += (fire_lp - fire_hp) * 0.08f;
        cr = (fire_lp - fire_hp) * fire_env;
        fire_env *= 0.9965f;
        fire_rum += (z - fire_rum) * 0.004f;     /* its breath: low and slow */
        if (fire_hiss_e < 1e-4f && (xs(&nrng) & 0xFFFFFu) == 7u)
            fire_hiss = 0.0f, fire_hiss_e = 0.002f;
        fire_hiss += (fire_hiss_e - fire_hiss) * 0.0002f;   /* a hiss: swells, fades */
        if (fire_hiss > 0.6f * fire_hiss_e)
            fire_hiss_e *= 0.99997f;
        rum = fire_rum * (0.05f + 0.03f * fire_mod) + (z - fire_lp) * fire_hiss;
        pk = fm_maxf(pk, fire_env);
        for (i = 0; i < 4; i++) {
            float y = (x[i] - sum) * g;
            rv_lp[i] += (y - rv_lp[i]) * (1.0f - damp);
            rv_d[i][rv_p[i]] = rv_lp[i] + (in + cr * fg * 0.15f) * (i & 1 ? 0.5f : -0.5f);
            if (++rv_p[i] >= RV_N[i])
                rv_p[i] = 0;
        }
        yl = x[0] + x[2] * 0.6f;
        yr = x[1] + x[3] * 0.6f;
        bufl[j] += yl * wet + (cr * (1.0f - fire_pan) + rum) * fg * 0.18f;
        bufr[j] += yr * wet + (cr * (1.0f + fire_pan) + rum) * fg * 0.18f;
        wet += dw;
        fg += dfg;
    }
    room_gs = r1;
    en_fire = fm_minf(en_fire * 0.8f + pk * 2.0f * (pf(P_FIRE) > 0.0f ? 1.0f : 0.0f) * airg, 1.0f);
}

static void render_bus(int32_t *out, uint32_t n, float gain)
{
    uint32_t j;
    float hp_a = onepole(35.0f), lv_rel = tau(0.5f), lv_att = 1.0f - tau(0.003f);
    for (j = 0; j < n; j++) {
        float l = bufl[j] * fade, r = bufr[j] * fade, x, vol;
        fade = fade < fade_t ? fm_minf(fade + fade_rate, fade_t) : fm_maxf(fade - fade_rate, fade_t);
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
}

static void fire_ev(ev_t *e)
{
    static const uint8_t PART[5] = {2, 1, 0, 0, 3};   /* R_BASS R_CHORD R_TUNE R_ORN R_PLAYER */
    switch (e->type) {
    case E_KEY:
        if (e->role == R_TUNE)
            damp_near(e->note);
        pluck(e->note, e->vel, e->gate, 0, PART[e->role < 5 ? e->role : 0]);
        break;
    case E_DAMP: damp_change(e->pcs); break;
    case E_CHORD: {
        volatile en_chl_t *c = &EN_CHL[en_ch_w % EN_NCH];
        en_chord_pcs = e->pcs;
        c->on = en_now_ms ? en_now_ms : 1u;
        c->root = (uint8_t)e->root;
        c->type = (uint8_t)e->ctype;
        c->bass = (uint8_t)(e->bass < 0 ? 0xFF : e->bass);
        BARRIER();
        en_ch_w = en_ch_w + 1u;
        break;
    }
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
                    bar_left = EN_SR * 0.2f;
                } else if ((int)k > gap_left) {
                    k = (uint32_t)gap_left;
                }
            } else if (skipping && fade < 0.002f) {   /* skipped: faded out, a short quiet */
                quiet();
                skipping = 0;
                en_phase = PH_GAP;
                gap_left = (int)(EN_SR * 1.2f);
            } else if (en_phase == PH_END && ring_left > 0 && pc.bar >= pc.nbars) {
                if (ring_left <= (int)k) {       /* the last chord has rung: the hands on the strings, the quiet */
                    for (i = 0; i < NV; i++)
                        if (hv[i].on && !hv[i].player)
                            damp(&hv[i], 0.5f);
                    en_damp_ms = en_now_ms ? en_now_ms : 1u;
                    ring_left = 0;
                    en_phase = PH_GAP;
                    gap_left = (int)(EN_SR * 3.5f);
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
                    fire_ev(&evq[i]);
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
        for (j = 0; j < k; j++)
            bufl[j] = bufr[j] = 0.0f;
        render_harp(k);
        render_body(k);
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
