/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * AQUA GLASS: ashtonwallen, 2026 (from KANKYO) */
/* The instrument (aquaglass.h). One compilation unit, -O2. The command queue and the render's shape are AMB-1's (by
 * way of FELT PIANO and KANKYO). */
#include "aquaglass.h"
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
    {"Tempo", 40, 120, 84},    {"Density", 0, 100, 50}, {"Tone", 0, 100, 55},     {"Room", 0, 100, 55},
    {"Echo", 0, 100, 40},      {"Chorus", 0, 100, 50},  {"Change", 0, 100, 35},   {"Scene", 0, SC_N - 1, 0},
    {"Width", 0, 100, 65},     {"Length", 0, 4, 1},     {"Keys", 0, I_N - 1, 0},
    {"Melody", MIX_OFF, 6, 0}, {"Pad", MIX_OFF, 6, 0},  {"Bubbles", MIX_OFF, 6, 0}, {"Water", MIX_OFF, 6, 0},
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

static const char *const INST_NAME[I_N] = {"E.Piano", "Mallet", "Bubble", "Bell", "Glass", "Flute"};
static const char *const SCENE_NAME[SC_N] = {"Pool", "Fountain", "Aquarium", "Drips"};
const char *en_inst_name(int i) { return INST_NAME[(unsigned)i < I_N ? i : 0]; }
const char *en_scene_name(int s) { return SCENE_NAME[(unsigned)s < SC_N ? s : 0]; }

void en_param_text(int i, int v, char *buf)
{
    if (i == P_LENGTH)
        put_s(put_u(buf, LEN_MIN[v < 0 ? 0 : v > 4 ? 4 : v]), " min");
    else if (i == P_SCENE)
        put_s(buf, en_scene_name(v));
    else if (i == P_KEYS)
        put_s(buf, en_inst_name(v));
    else if (i >= P_MELODY && i <= P_WATER) {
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
static const char *const IDIOM_NAME[ID_N] = {"Theme", "Bubbles", "Drift", "Song"};
const char *en_idiom_name(int id) { return IDIOM_NAME[(unsigned)id < ID_N ? id : 0]; }

/* ---------------------------------------------------- harmonic fields --- */
/* a piece's harmony: a few chords, each some bars (times the idiom's pace), and one pentatonic that sits on all of
 * them (no note of it a semitone above a chord's note unless it is one: the tests check). Chords: root and bass
 * (semitones above the tonic), their notes stacked from the root (root, third, fifth, seventh, ninth...). ti: the
 * home chord (the opening's and the close's). The palette is bright: major sevenths and ninths, add9, open sus
 * chords in fifths, a Lydian II over the tonic */
typedef struct {
    int8_t root, bass;
    uint8_t n;
    int8_t pc[6];
} chd_t;
typedef struct {
    uint8_t mode, n, ti;
    chd_t ch[4];
    uint8_t bars[4];
    int8_t pent[5];
} fld_t;
enum { F_GLOSS, F_LYD, F_FOUR, F_GSCALE, F_MIXO, F_STILL, F_LSTILL, F_DOR, F_SUS, F_SOFT, NFIELD };
#define FB(f) (1u << (f))
static const fld_t FIELDS[NFIELD] = {
    /* Imaj9 rocking to IVmaj9 */
    {M_ION, 2, 0, {{0, 0, 5, {0, 4, 7, 11, 14}}, {5, 5, 5, {5, 9, 12, 16, 19}}}, {2, 2}, {0, 2, 4, 7, 9}},
    /* Lydian: Imaj9, II over the tonic in the bass */
    {M_LYD, 2, 0, {{0, 0, 5, {0, 4, 7, 11, 14}}, {2, 0, 4, {2, 6, 9, 12}}}, {2, 2}, {4, 6, 9, 11, 14}},
    /* Imaj9, vi9, IVmaj9, V9sus */
    {M_ION, 4, 0, {{0, 0, 5, {0, 4, 7, 11, 14}}, {9, 9, 5, {9, 12, 16, 19, 23}}, {5, 5, 5, {5, 9, 12, 16, 19}},
                   {7, 7, 4, {7, 12, 14, 21}}}, {2, 2, 2, 2}, {0, 2, 4, 7, 9}},
    /* Imaj9, iii7, vi9, IVmaj9 (the pentatonic on the fifth: no root to rub on the iii's) */
    {M_ION, 4, 0, {{0, 0, 5, {0, 4, 7, 11, 14}}, {4, 4, 4, {4, 7, 11, 14}}, {9, 9, 5, {9, 12, 16, 19, 23}},
                   {5, 5, 5, {5, 9, 12, 16, 19}}}, {2, 2, 2, 2}, {2, 4, 7, 9, 11}},
    /* Mixolydian lift: Iadd9, bVIIadd9 */
    {M_MIX, 2, 0, {{0, 0, 4, {0, 4, 7, 14}}, {10, 10, 4, {10, 14, 17, 24}}}, {2, 2}, {0, 2, 4, 7, 9}},
    /* still: Imaj9 held */
    {M_ION, 1, 0, {{0, 0, 5, {0, 4, 7, 11, 14}}}, {8}, {0, 2, 4, 7, 9}},
    /* still, Lydian: Imaj7#11 held */
    {M_LYD, 1, 0, {{0, 0, 5, {0, 4, 7, 11, 18}}}, {8}, {2, 4, 6, 9, 11}},
    /* Dorian, a little blue-green: im9, IV9 */
    {M_DOR, 2, 0, {{0, 0, 5, {0, 3, 7, 10, 14}}, {5, 5, 5, {5, 9, 12, 15, 19}}}, {2, 2}, {0, 2, 3, 7, 9}},
    /* open: I sus in fifths (1 5 9 13), IV the same */
    {M_ION, 2, 0, {{0, 0, 4, {0, 7, 14, 21}}, {5, 5, 4, {5, 12, 19, 26}}}, {2, 2}, {0, 2, 5, 7, 9}},
    /* from the relative minor: vi9, IVmaj9, Imaj9, V9sus (home is the third) */
    {M_ION, 4, 2, {{9, 9, 5, {9, 12, 16, 19, 23}}, {5, 5, 5, {5, 9, 12, 16, 19}}, {0, 0, 5, {0, 4, 7, 11, 14}},
                   {7, 7, 4, {7, 12, 14, 21}}}, {2, 2, 2, 2}, {0, 2, 4, 7, 9}},
};

/* ------------------------------------------------------------- styles --- */
/* the user's nine (Tempo Density Tone Room, Echo Chorus Change Scene, Width) and the style's own: its idiom, its
 * harmonic fields (bit F_*), its instruments (the lead's; the second voice's: answers, colour, the song's chords;
 * the arpeggio's; the bells'), its pad (1 digital, 2 glass, 3 vocal), register (0 middle, 1 high, 2 low) and
 * whether its pieces may lift to a new key */
typedef struct {
    const char *name;
    int8_t v[P_NSTYLE];
    uint8_t idiom;
    uint16_t fields;
    uint8_t ia, ib, iarp, ibell, pad, reg, lift;
} style_t;
static const style_t STYLES[EN_NSTYLES] = {
    /*                     Tem Den Ton Roo  Ech Cho Chg Sce          Wid */
    {"Clean Install",    {84, 50, 55, 55, 40, 50, 35, SC_POOL, 65}, ID_THEME, FB(F_GLOSS) | FB(F_FOUR) | FB(F_LYD),
     I_EP, I_BELL, I_BUB, I_GLASS, 1, 0, 1},
    {"Frosted Acrylic",  {52, 45, 50, 75, 50, 45, 35, SC_DRIPS, 70}, ID_DRIFT, FB(F_STILL) | FB(F_LSTILL) | FB(F_LYD),
     I_BELL, I_GLASS, I_BUB, I_GLASS, 2, 0, 0},
    {"Lobby Aquarium",   {96, 55, 50, 50, 30, 45, 40, SC_TANK, 65}, ID_BUBBLE, FB(F_GLOSS) | FB(F_FOUR) | FB(F_GSCALE),
     I_BELL, I_MAL, I_BUB, I_GLASS, 1, 0, 1},
    {"Spa Brochure",     {68, 45, 50, 60, 35, 50, 35, SC_FOUNTAIN, 60}, ID_SONG, FB(F_FOUR) | FB(F_SOFT), I_FLUTE,
     I_EP, I_MAL, I_BELL, 3, 0, 1},
    {"Kiosk Idle",       {76, 50, 60, 55, 45, 40, 35, SC_POOL, 65}, ID_THEME, FB(F_LYD) | FB(F_SUS), I_BELL, I_MAL,
     I_BUB, I_GLASS, 2, 1, 1},
    {"Defrag Lagoon",    {108, 60, 55, 45, 40, 50, 45, SC_FOUNTAIN, 70}, ID_BUBBLE,
     FB(F_MIXO) | FB(F_SUS) | FB(F_GLOSS), I_EP, I_BUB, I_MAL, I_GLASS, 1, 0, 1},
    {"Desktop Koi",      {60, 50, 45, 65, 45, 50, 35, SC_POOL, 65}, ID_DRIFT, FB(F_LYD) | FB(F_STILL) | FB(F_GLOSS),
     I_EP, I_MAL, I_BUB, I_BELL, 1, 0, 0},
    {"Mineral Ice",      {80, 55, 55, 50, 35, 45, 35, SC_FOUNTAIN, 60}, ID_SONG, FB(F_GSCALE) | FB(F_GLOSS), I_EP,
     I_MAL, I_BUB, I_GLASS, 2, 0, 1},
    {"Tiled Shallows",   {64, 45, 45, 60, 45, 55, 35, SC_TANK, 60}, ID_THEME, FB(F_DOR) | FB(F_SOFT), I_EP, I_GLASS,
     I_MAL, I_GLASS, 3, 2, 1},
    {"Pearl Cursor",     {80, 50, 60, 60, 40, 40, 40, SC_DRIPS, 65}, ID_BUBBLE, FB(F_LYD) | FB(F_LSTILL) | FB(F_SUS),
     I_EP, I_MAL, I_BELL, I_GLASS, 2, 0, 1},
    {"Jellyfish Dock",   {44, 40, 40, 80, 50, 55, 30, SC_TANK, 70}, ID_DRIFT, FB(F_LSTILL) | FB(F_DOR) | FB(F_STILL),
     I_FLUTE, I_BELL, I_BUB, I_GLASS, 3, 0, 0},
    {"Gel Pen",          {92, 55, 55, 50, 35, 45, 40, SC_POOL, 65}, ID_SONG, FB(F_SUS) | FB(F_MIXO) | FB(F_GLOSS),
     I_MAL, I_EP, I_BUB, I_BELL, 1, 0, 1},
    {"Ionized Air",      {72, 45, 50, 65, 50, 50, 35, SC_FOUNTAIN, 65}, ID_THEME, FB(F_MIXO) | FB(F_SUS) | FB(F_SOFT),
     I_FLUTE, I_BELL, I_BUB, I_GLASS, 3, 0, 1},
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
/* Theme: the motifs (a welcome-screen gesture: a quick rise into a held note, a fall that settles; within a bar and
 * a half), their answers (higher, shorter), the low figures */
static const mot_t TM[] = {
    {4, {0, 3, 5, 6}, {0, 6, 12, 24}, {6, 6, 12, 48}},
    {3, {3, 6, 5}, {0, 12, 24}, {12, 12, 60}},
    {4, {5, 4, 3, 4}, {0, 12, 18, 36}, {12, 6, 18, 48}},
    {4, {2, 3, 5, 7}, {0, 6, 12, 30}, {6, 6, 18, 54}},
    {3, {6, 5, 3}, {0, 18, 30}, {18, 12, 60}},
    {4, {3, 4, 6, 5}, {0, 12, 24, 36}, {12, 12, 12, 48}},
    {3, {7, 6, 4}, {0, 12, 30}, {12, 18, 54}},
    {5, {0, 2, 3, 5, 6}, {0, 3, 6, 9, 24}, {3, 3, 3, 15, 48}},
};
static const mot_t TA[] = {
    {2, {6, 5}, {0, 24}, {24, 48}},
    {3, {4, 5, 7}, {0, 6, 18}, {6, 12, 54}},
    {2, {8, 7}, {0, 30}, {30, 48}},
    {3, {5, 4, 2}, {0, 12, 24}, {12, 12, 48}},
    {2, {3, 4}, {0, 18}, {18, 60}},
    {3, {7, 8, 6}, {0, 6, 12}, {6, 6, 54}},
};
static const mot_t TL[] = {
    {2, {-5, -2}, {0, 12}, {84, 72}},
    {1, {-5}, {0}, {90}},
    {2, {-5, -3}, {0, 24}, {80, 60}},
    {3, {-5, -2, 0}, {0, 6, 12}, {90, 84, 78}},
};
/* Bubbles: the low ostinatos (in eighths: L long), the slow bell */
typedef struct {
    uint8_t L, n;
    int8_t d[6];
    uint8_t at[6];
} pat_t;
static const pat_t PB[] = {
    {16, 3, {-5, -2, -5}, {0, 6, 10}},
    {16, 4, {-5, -5, -2, -3}, {0, 3, 8, 12}},
    {8, 2, {-5, -2}, {0, 5}},
    {12, 3, {-5, -3, -2}, {0, 4, 8}},
};
/* the arpeggios: steps up a ladder of the chord's own notes (stacked from a floor; -1 a rest), in sixteenths (A)
 * or eighths (B); lengths that do not divide the bar, so the figure turns against it */
typedef struct {
    uint8_t L;
    int8_t d[10];
} arp_pat_t;
static const arp_pat_t ARP_A[] = {
    {6, {0, 1, 2, 3, -1, 1}},
    {9, {0, 2, 1, 3, -1, 4, 3, 1, -1}},
    {5, {0, 1, 2, 4, -1}},
    {7, {0, 2, 4, -1, 3, 5, 2}},
    {6, {1, -1, 2, 3, -1, 4}},
    {10, {0, 1, 2, 3, 4, -1, 3, 2, 1, -1}},
    {7, {4, 3, 1, 2, 0, -1, 2}},
};
static const arp_pat_t ARP_B[] = {
    {5, {0, 2, 1, 3, 2}},
    {7, {0, 1, 3, 2, 4, 3, 1}},
    {3, {0, 2, 4}},
    {6, {4, 3, 1, 2, 0, -1}},
    {4, {0, 3, 1, 4}},
};
/* Drift: single notes and short figures (the last two the low loop's) */
static const mot_t FMOT[] = {
    {3, {2, 3, 5}, {0, 18, 36}, {48, 48, 60}},
    {2, {4, 3}, {0, 15}, {48, 60}},
    {4, {5, 4, 2, 3}, {0, 15, 30, 54}, {40, 40, 40, 60}},
    {3, {5, 6, 8}, {0, 9, 24}, {40, 40, 60}},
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
/* Song: two-bar phrases (A, calm; B, reaching higher); the last note is moved to a stable one */
static const mot_t SA[] = {
    {4, {2, 3, 4, 3}, {0, 24, 36, 48}, {24, 12, 12, 36}},
    {3, {4, 3, 2}, {0, 18, 24}, {18, 6, 60}},
    {4, {0, 2, 3, 2}, {0, 12, 24, 48}, {12, 12, 24, 40}},
    {4, {3, 4, 5, 4}, {12, 24, 36, 48}, {12, 12, 12, 40}},
    {3, {5, 4, 2}, {0, 24, 36}, {24, 12, 48}},
    {5, {2, 3, 4, 5, 3}, {0, 6, 12, 24, 48}, {6, 6, 12, 24, 40}},
    {4, {3, 5, 4, 2}, {0, 12, 30, 48}, {12, 18, 18, 40}},
};
static const mot_t SB[] = {
    {4, {5, 6, 7, 6}, {0, 12, 24, 48}, {12, 12, 24, 40}},
    {3, {7, 6, 5}, {0, 24, 36}, {24, 12, 48}},
    {4, {4, 5, 7, 8}, {0, 12, 24, 36}, {12, 12, 12, 52}},
    {4, {8, 7, 5, 6}, {0, 18, 24, 48}, {18, 6, 24, 40}},
    {5, {5, 6, 7, 8, 7}, {0, 6, 12, 24, 48}, {6, 6, 12, 24, 40}},
};

/* -------------------------------------------------------------- titles --- */
static const char *const T_ADJ[] = {"clear", "blue", "glass", "frosted", "pearl", "aqua", "silver", "soft", "bright",
                                    "clean", "liquid", "open", "quiet", "polished", "mint", "sky", "fresh", "gentle",
                                    "crystal", "shallow", "cool", "white", "smooth", "new"};
static const char *const T_NOUN[] = {"lobbies", "atriums", "fountains", "lifts", "kiosks", "terminals", "panels",
                                     "bubbles", "currents", "pixels", "screens", "reflections", "pools", "escalators",
                                     "plazas", "dolphins", "lagoons", "icons", "menus", "cursors", "tiles", "prisms",
                                     "ripples", "skylights", "aquariums", "orbits", "showers", "balconies"};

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
    case ID_THEME:
        if (f == 0)
            put_s(put_s(b, "theme for "), n);
        else if (f == 1)
            put_s(put_s(b, "welcome, "), n);
        else if (f == 2)
            put_s(put_s(put_s(b, a), " "), n);
        else
            put_s(put_s(b, n), " (startup)");
        break;
    case ID_BUBBLE:
        if (f == 0)
            put_s(put_s(b, n), " loop");
        else if (f == 1)
            put_s(put_s(b, "bubbling "), n);
        else if (f == 2)
            put_s(put_s(put_s(b, n), " and "), n2);
        else
            put_s(put_s(put_s(b, a), " "), n);
        break;
    case ID_DRIFT:
        if (f == 0)
            put_s(put_s(b, "screensaver for "), n);
        else if (f == 1)
            put_s(put_s(b, "music for "), n);
        else if (f == 2)
            put_s(put_s(b, n), ", drifting");
        else
            put_s(put_s(put_s(b, a), " "), n);
        break;
    default:
        if (f == 0)
            put_s(put_s(b, "song for "), n);
        else if (f == 1)
            put_s(put_s(put_s(put_s(b, a), " "), n), " song");
        else if (f == 2)
            put_s(put_s(b, "waiting for "), n);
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
volatile uint8_t en_playing, en_phase, en_repeat_on, en_key, en_home, en_mode, en_idiom, en_meter = 4, en_bpm = 84;
volatile uint32_t en_track_no, en_track_seed, en_seed_base = 0x41515541u, en_track_ms, en_track_len_ms;
volatile uint16_t en_chord_pcs;
volatile uint8_t en_chord_root, en_voices, en_scene;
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
static float WSAW[SN + 1] EN_POOL, WGLS[SN + 1] EN_POOL, WHOL[SN + 1] EN_POOL;   /* the pads: soft saw, glass, hollow */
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
/* a struck or blown note. The mallet and the glass: up to NM modes, each a two-pole resonator ringing down from a
 * sine's start (y = c y1 - r2 y2). The FM voices (electric piano, bubble, bell): one carrier and its modulator at a
 * ratio (1 the piano, 2 the bubble, 3.5 the bell: glassy), the index falling fast (bright, then round), a mode or two
 * for the attack; the bubble starts a little flat and rises into tune. The flute: an oscillator with its second and
 * third harmonics, a vibrato that fades in, breath and a soft chiff. The envelope: the attack and the release */
#define NV 16
#define NM 4
#define BLK 256
typedef struct {
    float y1[NM], y2[NM], c[NM], r2[NM], lvl[NM], rb[NM];
    float ph, inc, mph, minc, ix, ix_d, ix_f, amp, amp_d, gl, gl_k;
    float vph, vinc, vdep, blp, bhp, chiff;
    float env, env_t, env_k, rel_k, gL, gR;
    int32_t gate;                                /* samples the note is held; < 0 held by the player; 0 let go */
    uint32_t age, cnt;
    uint8_t on, nm, inst, part, note, damped, player, fm;
} v_t;
static v_t vv[NV];
static uint32_t v_clock;
static float vb[BLK];
static const float IGAIN[I_N] = {0.40f, 0.42f, 0.36f, 0.30f, 0.26f, 0.32f};   /* the instruments' levels */
static const uint8_t I_LO[I_N] = {40, 48, 55, 60, 67, 60}, I_HI[I_N] = {91, 98, 96, 103, 100, 96};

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
    for (i = 0; i < NV; i++)                     /* the same note struck again: the old sound let go, quickly */
        if (vv[i].on && vv[i].note == note && vv[i].inst == inst && !vv[i].damped)
            damp(&vv[i], 1.0f - tau(0.03f));
    for (i = 0; i < NV; i++)
        if (!vv[i].on) {
            v = &vv[i];
            break;
        }
    if (!v)                                      /* else the quietest (let go ones first) */
        for (i = 0; i < NV; i++) {
            float l = (vv[i].nm ? vv[i].lvl[0] : 0.0f) + vv[i].amp;
            l *= vv[i].env * (vv[i].gate == 0 ? 0.5f : 1.0f) * (vv[i].player ? 4.0f : 1.0f);
            if (l < lowest) {
                lowest = l;
                v = &vv[i];
            }
        }
    f0 = mtof((float)note);
    h = 0.25f + 0.75f * tone * (0.4f + 0.6f * vel);   /* the mallet's hardness */
    a = 0.05f + 0.95f * fm_powf(vel, 1.5f);
    v->nm = 0;
    v->fm = 0;
    v->amp = 0.0f;
    v->amp_d = 1.0f;
    v->ix = v->ix_f = 0.0f;
    v->ix_d = 1.0f;
    v->gl = 0.0f;
    v->gl_k = 1.0f;
    v->chiff = 0.0f;
    v->env = 0.0f;
    v->env_t = 1.0f;
    v->rel_k = 0.0f;
    v->ph = v->mph = 0.0f;
    v->inc = f0 / EN_SR;
    switch (inst) {
    case I_EP:                                   /* clean and light: the index low, a glassy tine on top */
        v->fm = 1;
        v->minc = v->inc;
        v->ix = (0.04f + 0.15f * tone) * (0.35f + 0.65f * vel);   /* (turns) */
        v->ix_f = 0.018f + 0.025f * tone;
        v->ix_d = tau(0.28f);
        t1 = fm_clampf(7.0f * fm_exp2f(-((float)note - 57.0f) * (1.0f / 20.0f)), 1.6f, 9.0f);
        v->amp = a;
        v->amp_d = fm_expf(-6.9078f / (t1 * EN_SR));
        add_mode(v, f0 * 4.0f, a * (0.05f + 0.10f * tone) * vel, 0.35f);
        add_mode(v, f0 * 9.0f, a * 0.04f * tone * vel, 0.06f);
        v->env_k = 1.0f - tau(0.002f);
        v->rel_k = 1.0f - tau(0.25f);
        break;
    case I_MAL:                                  /* a glass mallet: a bright bar, the overtone a twelfth up */
        t1 = fm_clampf(2.2f * fm_exp2f(-((float)note - 60.0f) * (1.0f / 20.0f)), 0.5f, 2.8f);
        add_mode(v, f0, a, t1);
        add_mode(v, f0 * 3.0f, a * 0.20f * h, t1 * 0.35f);
        add_mode(v, f0 * 6.27f, a * 0.06f * h * h, t1 * 0.10f);
        v->env_k = 1.0f - tau(0.0015f + 0.003f * (1.0f - tone));
        break;
    case I_BUB: {                                /* the bubble: an octave FM pair, short, rising into tune */
        v->fm = 1;
        v->minc = v->inc * 2.0f;
        v->ix = (0.06f + 0.16f * tone) * (0.4f + 0.6f * vel);
        v->ix_f = 0.01f;
        v->ix_d = tau(0.045f);
        t1 = fm_clampf(1.1f * fm_exp2f(-((float)note - 72.0f) * (1.0f / 24.0f)), 0.35f, 1.6f);
        v->amp = a;
        v->amp_d = fm_expf(-6.9078f / (t1 * EN_SR));
        v->gl = -0.035f;
        v->gl_k = tau(0.018f);
        add_mode(v, f0 * 4.0f, a * 0.05f * h, 0.05f);
        v->env_k = 1.0f - tau(0.0012f);
        v->rel_k = 1.0f - tau(0.12f);
        break;
    }
    case I_BELL: {                               /* the glass bell: carrier and modulator at 1 : 3.5 */
        float tl = fm_clampf(fm_exp2f(-((float)note - 72.0f) * (1.0f / 24.0f)), 0.5f, 1.6f);
        v->fm = 1;
        v->minc = v->inc * 3.5f;
        v->ix = (0.10f + 0.22f * tone) * (0.4f + 0.6f * vel);
        v->ix_f = 0.025f + 0.02f * tone;
        v->ix_d = tau(0.5f);
        t1 = 5.5f * tl;
        v->amp = a;
        v->amp_d = fm_expf(-6.9078f / (t1 * EN_SR));
        add_mode(v, f0 * 2.0f, a * 0.18f, 2.2f * tl);
        add_mode(v, f0 * 5.4f, a * 0.05f * h, 0.3f * tl);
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
    default:                                     /* the flute: airy, soft-edged */
        v->amp = a * 0.8f;
        v->amp_d = tau(9.0f);
        v->vph = frand();
        v->vinc = (4.4f + 0.8f * frand()) / EN_SR;
        v->vdep = 0.0f;
        v->chiff = 0.14f * a * (0.5f + tone);
        v->blp = v->bhp = 0.0f;
        t1 = 3.0f;
        v->env_k = 1.0f - tau(0.06f + 0.09f * (1.0f - vel));
        v->rel_k = 1.0f - tau(0.15f);
        break;
    }
    pan = fm_clampf(pan, -1.0f, 1.0f) * w;
    v->gL = IGAIN[inst] * (1.0f - 0.8f * pan);
    v->gR = IGAIN[inst] * (1.0f + 0.8f * pan);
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
static int pad_type;                             /* the piece's: 0 none, 1 digital, 2 glass, 3 voices */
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

/* -------------------------------------------------------------- water --- */
/* the water around the music, by scene: components' levels (lapping, a fountain's stream, bubbles, drips, soft
 * interface clicks) */
enum { FC_LAP, FC_STREAM, FC_BUB, FC_DRIP, FC_CLICK, FC_N };
static const float SCENE_LV[SC_N][FC_N] = {
    {1.0f, 0.0f, 0.3f, 0.12f, 1.0f},             /* a pool, lapping at its edge */
    {0.15f, 1.0f, 0.5f, 0.0f, 1.0f},             /* a fountain */
    {0.0f, 0.3f, 1.0f, 0.0f, 1.0f},              /* an aquarium's bubbler */
    {0.35f, 0.0f, 0.0f, 1.0f, 1.0f},             /* drips in a cistern, tuned to the piece */
};
static const float BUB_GAP[SC_N] = {0.9f, 0.25f, 0.07f, 1.0f};   /* seconds between bubbles, on average */
static struct {
    float g, lv[FC_N];
    int scene;
    /* the fountain: two band-passed noises wandering */
    float b_lo[2], b_bd[2], b_f, b_ft, b_a, b_at;
    int32_t b_next, bub_next;
    struct {
        float ph, inc, rise, a, d, pl, pr;
    } bub[4];
    /* the lapping: low noise swelling with each wave, a little foam on the crest */
    float w_lo[2], w_bd[2], wave_ph, wave_inc, fo_lp, fo_hp;
    /* drips (and clicks): ringing resonators */
    struct {
        float y1[3], y2[3], c[3], r2[3], pl, pr;
        uint8_t on, nm;
    } dr[4];
    int32_t dr_next, ck_next, ck_again;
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

/* a ringing drop (or a click: short and high) in slot i (0..2 drips, 3 the click), tuned to the piece */
static void ring_start(int i, int click)
{
    int k, note, nm = click ? 2 : 3;
    float f, amp = click ? 0.010f + 0.004f * rnd() : 0.05f + 0.03f * rnd();
    static const float MR[3] = {1.0f, 2.71f, 5.36f}, MA[3] = {1.0f, 0.4f, 0.22f}, MT[3] = {1.5f, 0.7f, 0.3f};
    note = in_rng(fd.key + fd.pent[(int)(rnd() * 4.99f)], click ? 96 : 84);
    f = mtof((float)note);
    for (k = 0; k < nm; k++) {
        float t = click ? 0.018f * MT[k] : MT[k];
        float r = fm_expf(-6.9078f / (t * EN_SR)), w = FM_TWO_PI * f * (click ? 1.0f + 0.5f * (float)k : MR[k]) / EN_SR;
        float s = fm_sinf(w * 0.5f);
        fd.dr[i].c[k] = 2.0f * r * (1.0f - 2.0f * s * s);
        fd.dr[i].r2[k] = r * r;
        fd.dr[i].y1[k] = amp * MA[k] * fm_sinf(w);
        fd.dr[i].y2[k] = 0.0f;
    }
    fd.dr[i].nm = (uint8_t)nm;
    fd_pan(&fd.dr[i].pl, &fd.dr[i].pr, rnd() * 1.2f - 0.6f);
    fd.dr[i].on = 1;
    fd_event(click ? FK_CLICK : FK_DRIP);
}

static void fd_init(void)
{
    __builtin_memset(&fd, 0, sizeof fd);
    fd.b_f = fd.b_ft = 1200.0f;
    fd.b_a = fd.b_at = 0.8f;
    fd.wave_inc = 1.0f / (5.0f * EN_SR);
    fd.ck_next = secs(6.0f);
    fd.dr_next = secs(1.0f);
    fd.pent[0] = 0, fd.pent[1] = 2, fd.pent[2] = 4, fd.pent[3] = 7, fd.pent[4] = 9;
}

/* the water into fl/fr (n samples): each component only while it has a level */
static float fl[BLK], fr[BLK];
static void render_field(uint32_t n)
{
    uint32_t j;
    int i, c;
    float gk = fm_minf((float)n / (EN_SR * 1.5f), 1.0f);
    int scene = clampi(par[P_SCENE], 0, SC_N - 1);
    fd.scene = scene;
    en_scene = (uint8_t)scene;
    fd.g += ((en_playing ? 1.0f : 0.0f) - fd.g) * fm_minf((float)n / (EN_SR * 0.6f), 1.0f);
    for (c = 0; c < FC_N; c++)
        fd.lv[c] += (SCENE_LV[scene][c] - fd.lv[c]) * gk * 0.5f;
    for (j = 0; j < n; j++)
        fl[j] = fr[j] = 0.0f;
    if (fd.g < 1e-4f)
        return;
    /* the lapping: each wave a swell of low noise, a little foam at its crest */
    if (fd.lv[FC_LAP] > 1e-3f) {
        float e, F, a, ph = fd.wave_ph, s;
        ph += fd.wave_inc * (float)n;
        if (ph >= 1.0f) {                        /* the next wave: its own length */
            ph -= 1.0f;
            fd.wave_inc = 1.0f / ((3.8f + 3.4f * rnd()) * EN_SR);
        }
        if (fd.wave_ph < 0.42f && ph >= 0.42f)
            fd_event(FK_WAVE);
        fd.wave_ph = ph;
        s = 0.5f - 0.5f * sn(ph + 0.25f);         /* 0 .. 1 .. 0 over the wave */
        e = 0.2f + 0.8f * s * s;
        F = 2.0f * fm_sinf(FM_PI * (220.0f + 520.0f * e) / EN_SR);
        a = fd.lv[FC_LAP] * 0.07f * e;
        for (i = 0; i < 2; i++) {
            float lo = fd.w_lo[i], bd = fd.w_bd[i], *o = i ? fr : fl, F2 = F * (i ? 0.91f : 1.0f);
            for (j = 0; j < n; j++) {
                float hp = noise() - lo - 1.5f * bd;
                bd += F2 * hp;
                lo += F2 * bd;
                o[j] += lo * a;
            }
            fd.w_lo[i] = fm_flush(lo), fd.w_bd[i] = fm_flush(bd);
        }
        {                                        /* the foam: high noise, only near the crest */
            float fa = fd.lv[FC_LAP] * 0.022f * s * s * s * s;
            if (fa > 1e-5f)
                for (j = 0; j < n; j++) {
                    float x = noise();
                    fd.fo_lp += (x - fd.fo_lp) * 0.45f;
                    fd.fo_hp += (fd.fo_lp - fd.fo_hp) * 0.2f;
                    x = (fd.fo_lp - fd.fo_hp) * fa;
                    fl[j] += x * (j & 1 ? 0.7f : 1.0f);
                    fr[j] += x * (j & 1 ? 1.0f : 0.7f);
                }
        }
    }
    /* the fountain (or the bubbler's hiss) */
    if (fd.lv[FC_STREAM] > 1e-3f) {
        float F, a, q = 1.3f;
        if ((fd.b_next -= (int32_t)n) <= 0) {
            fd.b_ft = 900.0f + 1500.0f * rnd();
            fd.b_at = 0.6f + 0.4f * rnd();
            fd.b_next = secs(0.2f + 0.7f * rnd());
        }
        fd.b_f += (fd.b_ft - fd.b_f) * 0.04f;
        fd.b_a += (fd.b_at - fd.b_a) * 0.02f;
        F = 2.0f * fm_sinf(FM_PI * fd.b_f / EN_SR);
        a = fd.b_a * 0.07f * fd.lv[FC_STREAM];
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
    }
    /* bubbles: a sine blip rising as it shrinks */
    if (fd.lv[FC_BUB] > 1e-3f) {
        if ((fd.bub_next -= (int32_t)n) <= 0) {
            for (i = 0; i < 4 && fd.bub[i].a > 1e-4f; i++)
                ;
            if (i < 4) {
                float small = scene == SC_TANK ? 1.0f : 0.0f;
                float dur = 0.02f + 0.04f * rnd() - 0.008f * small, f0 = (500.0f + 500.0f * small) * fm_exp2f(1.8f * rnd());
                fd.bub[i].ph = 0.0f;
                fd.bub[i].inc = f0 / EN_SR;
                fd.bub[i].rise = fm_exp2f((0.4f + 0.6f * rnd()) / (dur * EN_SR));
                fd.bub[i].a = (0.010f + 0.022f * rnd()) * fd.lv[FC_BUB] * (1.0f - 0.35f * small);
                fd.bub[i].d = tau(dur * 0.5f);
                fd_pan(&fd.bub[i].pl, &fd.bub[i].pr, rnd() * 1.4f - 0.7f);
                if (scene != SC_TANK || rnd() < 0.25f)
                    fd_event(FK_BUBBLE);
            }
            fd.bub_next = secs(-fm_logf(rnd() + 1e-4f) * BUB_GAP[scene]);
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
    /* drips, now and then a pair close together; a soft click now and then (sometimes a double click) */
    if (fd.lv[FC_DRIP] > 1e-3f && (fd.dr_next -= (int32_t)n) <= 0) {
        for (i = 0; i < 3 && fd.dr[i].on; i++)
            ;
        ring_start(i < 3 ? i : (int)(rnd() * 2.99f), 0);
        fd.dr_next = rnd() < 0.15f ? secs(4.0f + 5.0f * rnd()) : secs(0.6f + 2.2f * rnd());
    }
    if (fd.lv[FC_CLICK] > 1e-3f) {
        if (fd.ck_again > 0 && (fd.ck_again -= (int32_t)n) <= 0)
            ring_start(3, 1);
        if ((fd.ck_next -= (int32_t)n) <= 0) {
            ring_start(3, 1);
            fd.ck_again = rnd() < 0.3f ? secs(0.11f + 0.04f * rnd()) : 0;
            fd.ck_next = secs(7.0f + 16.0f * rnd());
        }
    }
    for (i = 0; i < 4; i++) {
        int k;
        float lvd = fd.lv[i < 3 ? FC_DRIP : FC_CLICK];
        if (!fd.dr[i].on)
            continue;
        for (k = 0; k < fd.dr[i].nm; k++) {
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
/* an arpeggio: a pattern up the chord's ladder, a step every `rate` ticks, running on across bars and sections */
typedef struct {
    const arp_pat_t *p;
    uint8_t rate, lo, inst, part, src;
    float vel, pan;
    uint32_t pos;
} arp_t;
#define NARP 3
#define NSEC 20
static struct {
    int idiom, fi, reg, mode, lift;
    const fld_t *f;
    int pent[5];
    uint8_t stable;                              /* the pentatonic's steps in the tonic triad (bit) */
    int meter, tbar, hr;                         /* beats a bar, ticks a bar; the harmony's pace (bars x) */
    float spt;                                   /* samples a tick */
    int bar, nbars, intro, coda;
    int cyc;                                     /* bars of a turn through the chords */
    int chi, ckey;                               /* the chord sounding (index), in which key */
    int lh[5], nlh;                              /* the pads' last voicing (voice leading) */
    int8_t vc[4];
    int nvc, bass;
    int nsec, sec_at[NSEC];
    uint8_t sec_mask[NSEC], sec_bell[NSEC];
    int8_t sec_kofs[NSEC];                         /* each section's key: semitones from home (a lift) */
    int key0, base0, base;                       /* the home key; the loops' tonic at home, and now */
    loop_t lp[NLOOP];
    int nloop;
    arp_t ap[NARP];
    int nap;
    int ia, ib, iarp, ibell;
    /* Theme: the main motif (its final gesture) */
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


static void note_tm(float tick, int note, float vel, float len_ticks, int inst, int part, int src, float pan, float hm)
{
    ev_t *e;
    int32_t g = dur(tick, len_ticks);
#ifdef EN_HOST
    if (en_dbg_note)
        en_dbg_note(cur_bar, (int)tick, note, vel, src * 16 + inst, (int)len_ticks);
#endif
    e = sched(E_KEY, at_tick(tick) + (tick > 0.5f ? (int32_t)((float)hum() * hm) : 0));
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
static void note_at(float tick, int note, float vel, float len_ticks, int inst, int part, int src, float pan)
{
    note_tm(tick, note, vel, len_ticks, inst, part, src, pan, 1.0f);
}
static int part_of(int inst) { return inst == I_BELL || inst == I_GLASS ? PT_BUB : PT_MEL; }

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


/* the chord for a bar (index into the field): the cycle from the body's start, the home chord before it and after */
static int chord_for(int b)
{
    int t, k;
    if (b < pc.intro || b >= pc.coda)
        return pc.f->ti;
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
static void sec_add(int at, uint8_t mask, uint8_t bell, int kofs)
{
    if (pc.nsec >= NSEC)
        return;
    pc.sec_at[pc.nsec] = at;
    pc.sec_mask[pc.nsec] = mask;
    pc.sec_bell[pc.nsec] = bell;
    pc.sec_kofs[pc.nsec] = (int8_t)kofs;
    pc.nsec++;
}
/* a bar's key: home, or lifted in its section; the loops' tonic moves with it (by the same few semitones) */
static int kofs_at(int b) { return pc.sec_kofs[sec_of(b)]; }
static int base_at(int b) { return pc.base0 + kofs_at(b); }
static void bar_key(int b)
{
    int ko = kofs_at(b);
    en_key = (uint8_t)((pc.key0 + ko + 12) % 12);
    pc.base = pc.base0 + ko;
    fd.key = en_key;
}
/* a lift for this piece: up a fourth, a whole step, down to the relative's major, up a third (smooth: the pads keep
 * what they can and move by step) */
static int pick_lift(void)
{
    static const int8_t L[6] = {5, 2, -3, 5, 4, 2};
    return L[tirand(6)];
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
        if (k == l->n - 1 && pc.idiom != ID_BUBBLE)
            l->d[k] = (int8_t)stable_near(l->d[k]);
    } else if (trand() < 0.08f) {
        for (k = 0; k < l->n; k++)
            l->d[k] = l->d0[k];
    }
}
/* every loop's repeats beginning in bar b, if its section has it (each note in the key of the bar it starts in);
 * the sources that play (bit) */
static uint8_t loops_bar(int b)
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
            if (sb >= pc.coda || !(pc.sec_mask[s] >> l->src & 1u))
                continue;
            live |= (uint8_t)(1u << l->src);
            if (pc.idiom != ID_DRIFT || pc.sec_at[s] > 0)
                loop_vary(l);
            for (k = 0; k < l->n; k++) {
                float tick = (at - b0) * (float)TPB + (float)l->at[k];
                int ob = b + (int)(tick / (float)pc.tbar);
                int note = scale_note(l->d[k] + 5 * l->oct, base_at(ob));
                float v = l->vel * (k == 0 ? 1.0f : 0.86f) * (l->reps == 0 ? 0.8f : 1.0f) * (0.92f + 0.14f * frand());
                note_at(tick, note, v, (float)l->len[k], l->inst, l->part, l->src, l->pan);
            }
            l->reps++;
        }
        if (b < pc.coda && (pc.sec_mask[sec_of(b)] >> l->src & 1u))
            live |= (uint8_t)(1u << l->src);
    }
    return live;
}

/* ---------------------------------------------------------- arpeggios --- */
/* the chord's notes from lo up (eight at most), none a semitone above the one before: a ladder in thirds and
 * fourths for the arpeggios to climb */
static int ladder(uint16_t m, int lo, int *out)
{
    int n = 0, p, last = -99;
    for (p = lo; p < lo + 40 && n < 8; p++)
        if ((m >> (p % 12) & 1u) && p - last > 1) {
            out[n++] = p;
            last = p;
        }
    return n;
}
/* each arpeggio's steps in bar b, on the bar's chord, while its section has it (its count runs on regardless, so
 * the figure keeps turning against the bar) */
static uint8_t arps_bar(int b)
{
    int i, s, lad[8], nl;
    uint8_t live = 0;
    int sec = sec_of(b);
    nl = ladder(chord_pcs(pc.chi), 60, lad);
    for (i = 0; i < pc.nap; i++) {
        arp_t *a = &pc.ap[i];
        int steps = pc.tbar / a->rate, on = b >= pc.intro && b < pc.coda && (pc.sec_mask[sec] >> a->src & 1u);
        int lo = 0;
        if (!on) {
            a->pos += (uint32_t)steps;
            continue;
        }
        live |= (uint8_t)(1u << a->src);
        nl = ladder(chord_pcs(pc.chi), a->lo, lad);
        for (s = 0; s < steps; s++) {
            int d = a->p->d[a->pos % a->p->L], tick = s * a->rate;
            float v;
            if (a->pos % a->p->L == 0)
                lo = 1;
            a->pos++;
            if (d < 0 || nl == 0)
                continue;
            v = a->vel * (tick % TPB == 0 ? 1.0f : 0.8f) * (lo ? 1.06f : 1.0f) * (0.94f + 0.1f * frand());
            lo = 0;
            note_tm((float)tick, lad[d < nl ? d : nl - 1], v, (float)(a->rate * 2), a->inst, a->part, a->src, a->pan,
                    0.15f);
        }
    }
    return live;
}
static void arp_set(arp_t *a, const arp_pat_t *p, int rate, int lo, int inst, int src, float vel, float pan)
{
    a->p = p;
    a->rate = (uint8_t)rate;
    a->lo = (uint8_t)lo;
    a->inst = (uint8_t)inst;
    a->part = PT_BUB;
    a->src = (uint8_t)src;
    a->vel = vel;
    a->pan = pan;
    a->pos = 0;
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
    t = change ? 0.0f : (float)(6 * tirand(pc.meter * 2 - 3));   /* (the second within the bar too) */
    note_at(t, note, 0.30f + 0.14f * trand(), 48.0f, pc.ibell, PT_BUB, SRC_BELL, 0.45f);
    if (trand() < 0.35f) {                       /* a second, a chord tone a little below */
        int k, second = -1;
        for (k = 3; k <= 9 && second < 0; k++)
            if (m >> ((note - k) % 12) & 1u)
                second = note - k;
        if (second > 0)
            note_at(t + 18.0f, second, 0.24f + 0.1f * trand(), 48.0f, pc.ibell, PT_BUB, SRC_BELL, 0.3f);
    }
}

/* ------------------------------------------------------------ the idioms --- */
/* the close: the home chord (the chord logic), and a last gesture */
static void final_bar(int b)
{
    int k;
    if (b != pc.coda)
        return;
    switch (pc.idiom) {
    case ID_THEME: {                             /* the motif's first notes, the last held on a stable one */
        const mot_t *m = &TM[pc.mm];
        int n = m->n > 2 ? 2 : m->n;
        for (k = 0; k < n; k++) {
            int d = k == n - 1 ? stable_near(m->d[k]) : m->d[k];
            note_at((float)m->at[k], scale_note(d, pc.base), 0.45f, k == n - 1 ? 72.0f : (float)m->len[k], pc.ia,
                    PT_MEL, 0, -0.15f);
        }
        note_at(24.0f, scale_note(-5, pc.base), 0.35f, 72.0f, I_EP, PT_PAD, 2, -0.3f);
        note_at(36.0f, in_rng((en_key + pc.f->pent[1]) % 12, 84), 0.3f, 48.0f, pc.ibell, PT_BUB, SRC_BELL, 0.45f);
        break;
    }
    case ID_BUBBLE: {                            /* the low tonic, the home chord rolled up the ladder, a bell */
        int lad[8], nl = ladder(chord_pcs(pc.chi), 67, lad);
        note_at(0.0f, scale_note(-5, pc.base), 0.5f, 48.0f, I_EP, PT_PAD, 2, 0.0f);
        for (k = 0; k < 5 && k < nl; k++)
            note_at((float)(3 * k), lad[k], 0.40f - 0.03f * (float)k, 48.0f, pc.iarp, PT_BUB, 0,
                    -0.3f + 0.15f * (float)k);
        note_at(24.0f, in_rng((en_key + pc.f->pent[1]) % 12, 84), 0.3f, 48.0f, pc.ibell, PT_BUB, SRC_BELL, 0.45f);
        break;
    }
    case ID_DRIFT:                               /* one soft low tonic */
        note_at(12.0f, scale_note(stable_near(0) - 5, pc.base), 0.38f, 72.0f, pc.ia, PT_MEL, 0, -0.2f);
        break;
    default: {                                   /* the melody holds the tonic; the chord rolled */
        int last = pc.sp[0][(pc.spa->n) - 1];
        note_at(0.0f, scale_note(stable_near(last < 3 ? 0 : 5), pc.base), 0.48f, 84.0f, pc.ia, PT_MEL, 0, 0.1f);
        for (k = 0; k < pc.nvc; k++)
            note_at((float)(2 * k), pc.vc[k], 0.34f, 72.0f, pc.ib, PT_PAD, 2, -0.3f + 0.2f * (float)k);
        break;
    }
    }
}

/* Song: the melody's phrase k (0 A, 1 A', 2 B, 3 B') at bar b, and the answer two bars later: its last two notes
 * an octave up on the second voice */
static void song_phrase(int k, const mot_t *m, float t0)
{
    int i;
    for (i = 0; i < m->n; i++) {
        float v = (i == 0 ? 0.5f : 0.46f) + (pc.sp[k][i] >= 6 ? 0.08f : 0.0f);
        note_at(t0 + (float)m->at[i], scale_note(pc.sp[k][i], pc.base), v * (0.94f + 0.1f * frand()),
                (float)m->len[i], pc.ia, PT_MEL, 0, 0.1f);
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
static uint8_t song_bar(int b, int change)
{
    int pos, per, w, k;
    if (b < pc.coda)
        song_chords(b, change);
    if (b < pc.intro || b >= pc.coda)
        return b < pc.coda ? (uint8_t)(1u << 2) : 0u;
    pos = b - pc.intro;
    per = pos / 8;
    w = pos % 8;
    k = pc.sform[per % pc.nform];               /* 0 A, 1 B: the period's phrase pair */
    if (w == 0)
        song_phrase(k ? 2 : 0, k ? pc.spb : pc.spa, 0.0f);
    else if (w == 2)
        song_answer(k ? 2 : 0, k ? pc.spb : pc.spa, 0.0f);
    else if (w == 4)
        song_phrase(k ? 3 : 1, k ? pc.spb : pc.spa, 0.0f);
    else if (w == 6)
        song_answer(k ? 3 : 1, k ? pc.spb : pc.spa, 0.0f);
    return (uint8_t)((1u << 0) | (1u << 1) | (1u << 2));
}

/* ----------------------------------------------------------- planning --- */
static int round_up(int v, int u) { return u > 0 ? (v + u - 1) / u * u : v; }
/* sections, by idiom: which sources play (bit = source), whether bells may ring, the key (a lift) */
static void plan(void)
{
    float bar_s = pc.spt * (float)pc.tbar / EN_SR, want;
    int body, k, dens = par[P_DENSITY];
    want = (float)LEN_MIN[clampi(par[P_LENGTH], 0, 4)] * 60.0f * (0.88f + 0.24f * trand());
    body = (int)(want / bar_s);
    pc.nsec = 0;
    switch (pc.idiom) {
    case ID_THEME: {                             /* units of a chord turn: the arpeggio and the low figure; the
                                                  * motif comes in; with the answer and the arpeggio; lifted, the
                                                  * motif rests; home, all but the arpeggio; the motif and the
                                                  * arpeggio to close */
        static const uint8_t W[4] = {1, 2, 2, 2};
        uint8_t M[6] = {0x14, 0x05, 0x17, 0x1E, 0x0F, 0x11}, B[6] = {0, 0, 1, 1, 1, 0};
        int U = pc.cyc, nu, u[6], at, rest, lift = pc.lift && trand() < 0.8f ? pick_lift() : 0;
        if (dens < 35)
            M[2] = 0x15, M[3] = 0x1C, M[4] = 0x07;
        else if (dens > 70)
            M[1] = 0x15, M[2] = 0x1F, M[4] = 0x1F;
        pc.intro = 1;                            /* a bar of the chord, then the arpeggio */
        nu = clampi((body - 4) / U, 6, 40);
        u[0] = u[5] = U >= 8 ? 1 : 2;            /* the opening and the close: short */
        rest = nu - u[0] - u[5];
        for (k = 1; k < 5; k++)
            u[k] = rest * W[k - 1] / 7 > 0 ? rest * W[k - 1] / 7 : 1;
        for (at = 0, k = 1; k < 5; k++)
            at += u[k];
        for (k = 0; at < rest; at++, k++)
            u[2 + k % 3]++;
        sec_add(0, 0, 0, 0);
        at = pc.intro;
        for (k = 0; k < 6; k++) {
            sec_add(at, M[k], B[k], k == 3 ? lift : 0);
            at += u[k] * U;
        }
        pc.coda = at;
        pc.nbars = pc.coda + 2;
        break;
    }
    case ID_BUBBLE: {                            /* the layers enter one by one, a plateau (its second half lifted),
                                                  * they leave one by one, home */
        static const uint8_t IN[5] = {1, 2, 0, 3, 4}, OUT[5] = {3, 4, 0, 1, 2};
        int E = 4, n = pc.nap + 2, at = 0, plat, a1, lift = pc.lift && trand() < 0.7f ? pick_lift() : 0;
        uint8_t m = 0;
        pc.intro = 0;
        plat = round_up(body - 2 * n * E, pc.cyc);
        if (plat < 2 * pc.cyc)
            plat = 2 * pc.cyc;
        for (k = 0; k < n; k++) {
            m |= (uint8_t)(1u << IN[k]);
            sec_add(at, m, k >= 2, 0);
            at += E;
        }
        a1 = round_up(at + plat / 2, pc.cyc);
        if (lift && a1 > at && a1 < at + plat)
            sec_add(a1, m, 1, lift);
        at = round_up(at + plat, pc.cyc);
        for (k = 0; k < 5; k++)
            if (m >> OUT[k] & 1u && OUT[k] != 2) {
                m &= (uint8_t)~(1u << OUT[k]);
                sec_add(at, m, 0, 0);
                at += E;
            }
        pc.coda = at;
        pc.nbars = pc.coda + 2;
        break;
    }
    case ID_DRIFT: {                             /* all in from the start (their own entries); a plateau with new
                                                  * figures now and then; they leave */
        int n = pc.nloop, at, plat;
        uint8_t m = (uint8_t)((1u << n) - 1u);
        pc.intro = 0;
        plat = body - 3 * n;
        if (plat < 10)
            plat = 10;
        sec_add(0, m, 1, 0);
        at = plat / 2;
        sec_add(at, m, 1, 0);                    /* (a new section: room for a new figure) */
        at = plat;
        for (k = n - 1; k >= 1; k--) {
            m &= (uint8_t)~(1u << k);
            sec_add(at, m, 0, 0);
            at += 3;
        }
        pc.coda = at;
        pc.nbars = pc.coda + 2;
        break;
    }
    default: {                                   /* Song: periods of eight bars, A A B A ..., the arpeggio in the B
                                                  * periods; the last A lifted */
        int np = clampi((body - 4) / 8, 2, 14), lift;
        pc.intro = 2;
        pc.nform = np;
        for (k = 0; k < np && k < 16; k++)
            pc.sform[k] = (k % 4 == 2) || (k >= 6 && k % 3 == 1) ? 1 : 0;
        if (np >= 5)
            pc.sform[np - 2] = 1;                /* a B before the last A */
        pc.sform[np - 1] = 0;
        lift = pc.lift && np >= 3 && trand() < 0.75f ? pick_lift() : 0;
        sec_add(0, 0, 0, 0);
        for (k = 0; k < np; k++) {
            int last = k == np - 1;
            sec_add(pc.intro + 8 * k, (pc.sform[k] || (last && lift)) ? 0x10 : 0, 1, last ? lift : 0);
        }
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
        float beat = 60.0f / (float)bpm, d = pc.idiom == ID_DRIFT ? 0.55f : beat * 0.75f;
        if (d > 0.72f)
            d = pc.idiom == ID_DRIFT ? 0.72f : beat * 0.5f;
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
    pc.iarp = s->iarp;
    pc.ibell = s->ibell;
    pc.lift = s->lift;
    pad_type = s->pad;
    pc.key0 = tirand(12);
    en_key = en_home = (uint8_t)pc.key0;
    for (k = 0, n = 0; k < NFIELD; k++)          /* the harmonic field: one of the style's */
        if (s->fields >> k & 1u)
            ok[n++] = k;
    pc.fi = n ? ok[tirand(n)] : F_GLOSS;
    pc.f = &FIELDS[pc.fi];
    pc.mode = pc.f->mode;
    for (k = 0; k < 5; k++) {
        int r = ((pc.f->pent[k] % 12) + 12) % 12;
        pc.pent[k] = pc.f->pent[k];
        if (r == 0 || r == 7 || r == (pc.mode == M_AEO || pc.mode == M_DOR ? 3 : 4) || (pc.mode == M_LYD && r == 2))
            pc.stable |= (uint8_t)(1u << k);
        fd.pent[k] = pc.f->pent[k];
    }
    fd.key = en_key;
    pc.meter = 4;
    pc.tbar = pc.meter * TPB;
    pc.hr = pc.idiom == ID_DRIFT ? 4 : 1;
    pc.cyc = 0;
    for (k = 0; k < pc.f->n; k++)
        pc.cyc += pc.f->bars[k] * pc.hr;
    if (pc.idiom != ID_DRIFT && pc.f->n == 1)
        pc.cyc = 4;                              /* a held chord: units of four bars */
    pc.hum_ms = pc.idiom == ID_BUBBLE ? 2.0f : pc.idiom == ID_DRIFT ? 45.0f : 10.0f;
    /* the loops' tonic: the motif's middle register */
    pc.base0 = in_rng(pc.key0, pc.reg == 1 ? 62 : pc.reg == 2 ? 52 : 57);
    if (pc.idiom == ID_SONG)
        pc.base0 = in_rng(pc.key0, 62 + (pc.reg == 1 ? 5 : 0));
    pc.base = pc.base0;
    en_mode = (uint8_t)pc.mode;
    en_idiom = (uint8_t)pc.idiom;
    en_meter = (uint8_t)pc.meter;
    tempo_set();
    for (i = 0; i < EN_NSRC; i++)
        en_src_inst[i] = 0xFF;
    en_src_inst[SRC_BELL] = (uint8_t)pc.ibell;
    pc.intro = pc.idiom == ID_THEME ? 1 : pc.idiom == ID_SONG ? 2 : 0;   /* (as plan() has it) */
    switch (pc.idiom) {
    case ID_THEME: {
        int a = tirand(NA(TA)), l2 = tirand(NA(TL)), last = 0;
        const mot_t *m;
        float off, t0 = (float)(pc.intro * pc.meter);
        static const int8_t HI[4] = {5, 7, 8, 9};
        mot_t c;
        pc.mm = tirand(NA(TM));
        m = &TM[pc.mm];
        for (k = 0; k < m->n; k++)
            last = m->at[k] > last ? m->at[k] : last;
        off = (float)((last + 18 + 5) / 6) * 0.5f;   /* the answer: a beat and a half after the motif's last note */
        off = fm_clampf(off, 3.0f, 6.0f);
        pc.nloop = 4;
        loop_set(&pc.lp[0], m, pc.ia, 0, 0, 8.0f, t0, 0.55f, -0.15f);
        pc.lp[0].part = PT_MEL;
        loop_set(&pc.lp[1], &TA[a], pc.ia, 1, 0, 8.0f, t0 + off, 0.42f, 0.3f);
        pc.lp[1].part = PT_MEL;
        loop_set(&pc.lp[2], &TL[l2], I_EP, 2, 0, 8.0f, t0, 0.34f, -0.35f);
        pc.lp[2].part = PT_PAD;
        c.n = 1;
        c.d[0] = HI[tirand(4)];
        c.at[0] = 0;
        c.len[0] = 48;
        loop_set(&pc.lp[3], &c, pc.ib, 3, 0, tirand(2) ? 12.0f : 20.0f, t0 + 2.0f, 0.32f, 0.45f);
        pc.nap = 1;
        arp_set(&pc.ap[0], &ARP_B[tirand(NA(ARP_B))], 6, 67, pc.iarp, 4, 0.27f, 0.25f);   /* in eighths: a soft bubbling */
        break;
    }
    case ID_BUBBLE: {
        int pa = tirand(NA(ARP_A)), pa2, tries = 0;
        do
            pa2 = tirand(NA(ARP_A));
        while (ARP_A[pa2].L == ARP_A[pa].L && ++tries < 20);
        pc.nap = pf(P_DENSITY) > 0.8f ? 3 : 2;
        arp_set(&pc.ap[0], &ARP_A[pa], par[P_TEMPO] <= 88 ? 3 : 6, 69, pc.iarp, 0, 0.32f, -0.35f);
        arp_set(&pc.ap[1], &ARP_B[tirand(NA(ARP_B))], 6, 60, pc.ib, 1, 0.36f, 0.35f);
        arp_set(&pc.ap[2], &ARP_A[pa2], 6, 76, pc.iarp, 4, 0.22f, 0.55f);
        pc.ap[2].pos = 3;
        pc.nloop = 2;
        loop_pat(&pc.lp[0], &PB[tirand(NA(PB))], I_EP, 2, 0, 0.0f, 0.36f, 0.0f, 3);
        pc.lp[0].part = PT_PAD;
        loop_set(&pc.lp[1], &TM[tirand(NA(TM))], pc.ia, 3, 1, 16.0f, 0.0f, 0.40f, -0.1f);
        pc.lp[1].part = PT_MEL;
        break;
    }
    case ID_DRIFT: {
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
            pc.lp[i].part = (uint8_t)((i & 1) ? PT_BUB : PT_MEL);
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
        pc.nap = 1;
        arp_set(&pc.ap[0], &ARP_B[tirand(NA(ARP_B))], 6, 72, pc.iarp, 4, 0.22f, 0.4f);
        en_src_inst[0] = (uint8_t)pc.ia;
        en_src_inst[1] = (uint8_t)pc.ib;
        en_src_inst[2] = (uint8_t)pc.ib;
        break;
    }
    }
    for (i = 0; i < pc.nloop; i++)
        en_src_inst[pc.lp[i].src] = pc.lp[i].inst;
    for (i = 0; i < pc.nap; i++)
        en_src_inst[pc.ap[i].src] = pc.ap[i].inst;
    plan();
    pc.chi = -1;
    pc.ckey = -1;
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
    uint8_t live = 0;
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
    bar_rit = (b >= pc.coda && (pc.idiom == ID_THEME || pc.idiom == ID_SONG)) ? 0.3f : 0.0f;
    bar_key(b);
    k = chord_for(b);
    change = k != pc.chi || (int)en_key != pc.ckey;
    if (change) {
        pc.chi = k;
        pc.ckey = en_key;
        chord_event(k);
    }
    if (pc.idiom == ID_SONG)
        live |= song_bar(b, change);
    if (pc.nloop)
        live |= loops_bar(b);
    if (pc.nap)
        live |= arps_bar(b);
    if (pc.idiom != ID_DRIFT)
        bells_bar(b, change && pc.idiom == ID_THEME);
    else if (b % 4 == 2)
        bells_bar(b, 0);
    if (b < pc.coda && pc.sec_bell[sec_of(b)])
        live |= (uint8_t)(1u << SRC_BELL);
    en_src_live = live;
    if (pc.idiom == ID_DRIFT && b > 0 && sec_of(b) != sec_of(b - 1) && trand() < 0.3f + 0.6f * pf(P_CHANGE)) {
        int i = tirand(pc.nloop), mi = tirand(NFMOT_HI);   /* a new section: one figure changes */
        if (!(i == 0 && pc.lp[0].oct < 0)) {
            loop_t *l = &pc.lp[i];
            uint8_t part = l->part;
            loop_set(l, &FMOT[mi], l->inst, l->src, l->oct, l->per, l->next, l->vel, l->pan);
            l->part = part;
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
    static const float GLS[10] = {1.0f, 0.42f, 0.12f, 0.26f, 0.04f, 0.10f, 0.0f, 0.05f, 0.0f, 0.02f};
    int i, h;
    float *p = rv_buf, mx = 0.0f, mh = 0.0f, mg = 0.0f;
    for (i = 0; i <= SN; i++) {
        float x = (float)i / (float)SN, s = 0.0f, o = 0.0f, g = 0.0f;
        SINT[i] = fm_sinf(FM_TWO_PI * x);
        for (h = 1; h <= 10; h++) {              /* a soft saw (1/h^1.3), a hollow wave (odd, 1/h^1.6), the glass */
            float sh = fm_sinf(FM_TWO_PI * x * (float)h);
            s += sh * fm_powf((float)h, -1.3f);
            if (h & 1)
                o += sh * fm_powf((float)h, -1.6f);
            g += sh * GLS[h - 1];
        }
        WSAW[i] = s;
        WHOL[i] = o;
        WGLS[i] = g;
        mx = fm_maxf(mx, fm_fabsf(s));
        mh = fm_maxf(mh, fm_fabsf(o));
        mg = fm_maxf(mg, fm_fabsf(g));
    }
    for (i = 0; i <= SN; i++) {
        WSAW[i] /= mx;
        WHOL[i] /= mh;
        WGLS[i] /= mg;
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
static float hp_l, hp_r, lev, gsm[PT_N];
static float vu_acc_l, vu_acc_r;
static uint32_t vu_n;

static void render_voices(uint32_t n)
{
    int i, m, voices = 0;
    uint32_t j;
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
        if (v->fm) {                             /* the FM pair: the index falls to its floor; a rise into tune */
            float ph = v->ph, inc = v->inc, mph = v->mph, minc = v->minc, ix = v->ix, ixd = v->ix_d, ixf = v->ix_f;
            float amp = v->amp, ad = v->amp_d, g = v->gl, gk = v->gl_k;
            if (g != 0.0f) {
                for (j = 0; j < n; j++) {
                    float mo = sn(mph), c = sn(ph + (ixf + ix) * mo), r = 1.0f + g;
                    ph = wrap1(ph + inc * r);
                    mph = wrap1(mph + minc * r);
                    g *= gk;
                    ix *= ixd;
                    vb[j] += c * amp;
                    amp *= ad;
                }
                v->gl = fm_fabsf(g) < 1e-5f ? 0.0f : g;
            } else {
                for (j = 0; j < n; j++) {
                    float mo = sn(mph), c = sn(ph + (ixf + ix) * mo);
                    ph = wrap1(ph + inc);
                    mph = wrap1(mph + minc);
                    ix *= ixd;
                    vb[j] += c * amp;
                    amp *= ad;
                }
            }
            v->ph = ph, v->mph = mph, v->ix = fm_flush(ix), v->amp = amp;
        } else if (v->inst == I_FLUTE) {         /* the flute: harmonics, vibrato, breath, chiff */
            float ph = v->ph, inc = v->inc, amp = v->amp, ad = v->amp_d, vph = v->vph, vinc = v->vinc, vd = v->vdep;
            float vdk = 1.0f - tau(0.8f), blp = v->blp, bhp = v->bhp, ch = v->chiff, chd = tau(0.045f);
            float ba = 0.07f + 0.05f * pf(P_TONE), na = onepole(3000.0f);
            for (j = 0; j < n; j++) {
                float vib = vd * sn(vph), o, nz;
                vph = wrap1(vph + vinc);
                vd += (0.0032f - vd) * vdk;
                ph = wrap1(ph + inc * (1.0f + vib));
                o = sn(ph) + 0.12f * sn(wrap1(ph * 2.0f) + 0.1f) + 0.04f * sn(wrap1(ph * 3.0f));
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
        env = v->env, et = v->env_t, ek = v->env_k, gl = v->gL, gr = v->gR;
        ol = pb[v->part][0];
        or_ = pb[v->part][1];
        for (j = 0; j < n; j++) {
            float s;
            env += (et - env) * ek;
            s = vb[j] * env;
            ol[j] += s * gl;
            or_[j] += s * gr;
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
            if (v->fm)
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
    float al = 0.5f + 0.35f * w, ar = 0.5f - 0.35f * w, blv = 0.036f;
    float plv = pad_type == 3 ? 0.025f : pad_type == 2 ? 0.020f : 0.021f;
    const float *T = pad_type == 3 ? WHOL : pad_type == 2 ? WGLS : WSAW;
    static float tl[BLK], tr[BLK];
    float fc, F, q = 1.1f, lo_g = 1.0f, bd_g = 0.0f;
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
    /* the pads' filter, breathing slowly: a low-pass (the digital pad, the glass), or a vowel that drifts from
     * "ah" to "oo" and back (the voices) */
    pf_ph = wrap1(pf_ph + (float)n * (0.055f / EN_SR));
    if (pad_type == 3) {
        fc = (620.0f + 260.0f * sn(pf_ph)) * (0.85f + 0.3f * tone);
        q = 0.55f;
        lo_g = 0.45f;
        bd_g = 0.9f;
    } else if (pad_type == 2) {
        fc = (900.0f + 3200.0f * tone * tone) * (1.0f + 0.2f * sn(pf_ph));
    } else {
        fc = (500.0f + 2400.0f * tone * tone) * (1.0f + 0.28f * sn(pf_ph));
    }
    F = 2.0f * fm_sinf(FM_PI * fc / EN_SR);
    for (c = 0; c < 2; c++) {
        float lo = pf_l[c], bd = pf_b[c], *in = c ? tr : tl, *o = c ? or_ : ol;
        for (j = 0; j < n; j++) {
            float hp = in[j] - lo - q * bd;
            bd += F * hp;
            lo += F * bd;
            o[j] += lo * lo_g + bd * bd_g;
        }
        pf_l[c] = fm_flush(lo), pf_b[c] = fm_flush(bd);
    }
}

/* the mix: the parts at their levels, the chorus on the keys and pads, the echo, the room; the bus */
static void render_mix(int32_t *out, uint32_t n, float gain)
{
    static const float RS[PT_N] = {0.36f, 0.5f, 0.5f, 0.3f, 0.36f};   /* the room's sends */
    static const float ES[PT_N] = {0.5f, 0.12f, 0.65f, 0.05f, 0.35f};  /* the echo's */
    uint32_t j;
    int k;
    float g[PT_N], rs[PT_N], es[PT_N], room = pf(P_ROOM), echo = pf(P_ECHO), chd = pf(P_CHORUS);
    float rg = 0.70f + 0.25f * room, rdamp = 0.28f + 0.3f * (1.0f - pf(P_TONE)), wet = 0.3f + 0.6f * room;
    float send = 0.15f + 0.55f * room, fb = 0.28f + 0.37f * echo, ret = 0.75f * echo;
    float hp_a = onepole(28.0f), lv_rel = tau(0.5f), lv_att = 1.0f - tau(0.003f), ea = onepole(3200.0f);
    float chi = 1.0f - 0.25f * chd, cho = 0.55f * chd, chinc = 0.42f / EN_SR, eck = 1.0f - tau(0.25f);
    static const int MP[PT_N] = {P_MELODY, P_PAD, P_BUBBLES, P_WATER, -1};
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
        float ml = pb[PT_MEL][0][j], mr = pb[PT_MEL][1][j], pl = pb[PT_PAD][0][j], pr = pb[PT_PAD][1][j];
        float bl = pb[PT_BUB][0][j], br = pb[PT_BUB][1][j], fl_ = pb[PT_WATER][0][j], fr_r = pb[PT_WATER][1][j];
        float yl_ = pb[PT_KEYS][0][j], yr_ = pb[PT_KEYS][1][j];
        float sm = ml + mr, sp = pl + pr, sb = bl + br, sf = fl_ + fr_r, sk = yl_ + yr_;
        rin = sm * rs[PT_MEL] + sp * rs[PT_PAD] + sb * rs[PT_BUB] + sf * rs[PT_WATER] + sk * rs[PT_KEYS];
        ein = sm * es[PT_MEL] + sp * es[PT_PAD] + sb * es[PT_BUB] + sf * es[PT_WATER] + sk * es[PT_KEYS];
        /* the keys (motif, pads, the player's): the chorus */
        kl = ml * g[PT_MEL] + pl * g[PT_PAD] + yl_;
        kr = mr * g[PT_MEL] + pr * g[PT_PAD] + yr_;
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
        dl += bl * g[PT_BUB] + fl_ * g[PT_WATER];
        dr += br * g[PT_BUB] + fr_r * g[PT_WATER];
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
    int i;
    switch (e->type) {
    case E_KEY: key_on(e->note, e->vel, e->gate, e->inst, e->part, e->src, e->pan); break;
    case E_CHORD:
        en_chord_pcs = e->pcs;
        en_chord_root = e->root;
        for (i = 0; i < NV; i++) {               /* a note still ringing a semitone over the new chord: let go */
            v_t *v = &vv[i];
            int p = v->note % 12;
            if (v->on && !v->player && !v->damped && !(e->pcs >> p & 1u) && (e->pcs >> ((p + 11) % 12) & 1u))
                damp(v, 1.0f - tau(0.25f));
        }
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
    static const float IG[ID_N] = {0.86f, 0.68f, 0.94f, 0.95f};   /* sparse idioms a little up */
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
            pb[PT_WATER][0][j] = fl[j];
            pb[PT_WATER][1][j] = fr[j];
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
