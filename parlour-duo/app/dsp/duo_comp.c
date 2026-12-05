/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * PARLOUR DUO: ashtonwallen, 2026 */
/* The composer (included by duo.c): the styles, the curated material (progressions in periods, accompaniment
 * figures, rhythms, the folk tunes), the melody picker (FELT PIANO's), the plan of a piece (verses, a middle, who
 * sings each), and a bar at a time into the event queue. */

/* chord types: semitones above the root */
enum { T_MAJ, T_MIN, T_MAJ7, T_M7, T_DOM7, T_ADD9, T_MADD9, T_MAJ9, T_M9, T_DOM9, T_SUS2, T_6, T_M7B5, T_DIM7, T_M6, T_DIM,
       T_7B9, T_MM7, T_SUS4, T_N };
static const uint8_t CT_N[T_N] = {3, 3, 4, 4, 4, 4, 4, 5, 5, 5, 3, 4, 4, 4, 4, 3, 5, 4, 3};
static const int8_t CT_IV[T_N][5] = {
    {0, 4, 7}, {0, 3, 7}, {0, 4, 7, 11}, {0, 3, 7, 10}, {0, 4, 7, 10}, {0, 4, 7, 14}, {0, 3, 7, 14},
    {0, 4, 7, 11, 14}, {0, 3, 7, 10, 14}, {0, 4, 7, 10, 14}, {0, 2, 7}, {0, 4, 7, 9}, {0, 3, 6, 10}, {0, 3, 6, 9}, {0, 3, 7, 9},
    {0, 3, 6}, {0, 4, 7, 10, 13}, {0, 3, 7, 11}, {0, 5, 7},
};
typedef struct {
    int8_t root;                                 /* semitones above the tonic (99: the bar's chord held) */
    uint8_t t;
    int8_t bs;                                   /* the bass: semitones above the root (0: the root) */
} ch_t;
#define C(r, t) {r, t, 0}
#define CB(r, t, b) {r, t, b}
#define NX {99, 0, 0}
#define NA(a) (int)(sizeof a / sizeof a[0])

/* ------------------------------------------------------------- styles --- */
/* the user's ten (Tempo Density Trade Space, Vibrato Bow Slides Swell, Rubato Tone) and the style's own: its idiom,
 * a variant (Elegy: 0 chords on the beats, 1 chords throbbing in eighths, 2 broken chords; Romance: 0 4/4 arpeggios,
 * 1 3/4, 2 12/8; Sarabande: 0 a chord on two, 1 on two and three; Berceuse: 0 a rocking arpeggio, 1 bass and
 * chord), the cello's register (0 middle, 1 high, 2 low), the sustain pedal (0..100), and a choice (Folk: which
 * tunes, bit i; Sarabande: which chord pairs, bit i) */
typedef struct {
    const char *name;
    int8_t v[P_NSTYLE];
    uint8_t idiom, var, reg, pedal, sel;
} style_t;
static const style_t STYLES[EN_NSTYLES] = {
    /*                   Tem Den Tra Spa  Vib Bow Sli Swe  Rub Ton   idiom     var reg ped sel */
    {"Mourning Brooch", {56, 45, 45, 50, 55, 45, 45, 60, 50, 40}, ID_ELEGY, 0, 0, 70, 0},
    {"Calling Card",    {74, 55, 55, 45, 60, 50, 55, 55, 45, 50}, ID_ROMANCE, 0, 0, 65, 0},
    {"Rosin Cake",      {66, 50, 60, 45, 50, 50, 35, 45, 40, 50}, ID_FOLK, 0, 0, 55, 0x0F},
    {"Antimacassar",    {62, 40, 40, 60, 50, 40, 40, 55, 50, 40}, ID_SARA, 0, 0, 70, 0x03},
    {"Mantel Clock",    {54, 45, 55, 55, 45, 40, 40, 50, 45, 40}, ID_BERC, 0, 1, 65, 0},
    {"Pressed Violets", {50, 40, 50, 60, 60, 35, 50, 65, 55, 35}, ID_ELEGY, 2, 2, 75, 0},
    {"Kid Gloves",      {84, 55, 60, 40, 55, 55, 50, 50, 40, 55}, ID_ROMANCE, 1, 0, 60, 0},
    {"Aspidistra",      {58, 35, 45, 70, 55, 40, 45, 55, 55, 35}, ID_SARA, 1, 1, 75, 0x1C},
    {"Horsehair Sofa",  {58, 45, 50, 55, 45, 45, 30, 50, 50, 40}, ID_FOLK, 0, 2, 60, 0x03},
    {"Lavender Water",  {52, 50, 50, 55, 65, 40, 60, 60, 55, 45}, ID_ROMANCE, 2, 1, 70, 0},
    {"Wax Flowers",     {60, 55, 40, 50, 60, 55, 40, 60, 45, 45}, ID_ELEGY, 1, 1, 65, 0},
    {"Chaise Longue",   {48, 35, 45, 65, 50, 35, 45, 55, 55, 35}, ID_BERC, 1, 2, 70, 0},
    {"Turned Down Bed", {76, 55, 65, 40, 45, 50, 35, 45, 35, 55}, ID_FOLK, 0, 1, 50, 0x0C},
};
static const style_t *sty(int i) { return &STYLES[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return sty(i)->name; }
int en_style_idiom(int i) { return sty(i)->idiom; }
void en_style_recipe(int i, int16_t *p)
{
    int k;
    for (k = 0; k < P_NSTYLE; k++)
        p[k] = sty(i)->v[k];
}

/* ---------------------------------------------------- curated material --- */
/* periods of four-bar phrases, a chord a bar (a second from the bar's half): the antecedent ends on V, the
 * consequent goes home, B is the middle (to V) */
typedef struct {
    ch_t c[4][2];
} nphr_t;
/* Elegy (minor): a falling line under i, the Neapolitan sixth, the half-diminished ii, the cadential six-four */
static const nphr_t E_ANT[] = {
    {{{C(0, T_MIN), NX}, {CB(0, T_MM7, 11), NX}, {CB(0, T_M7, 10), C(8, T_MAJ7)}, {C(7, T_DOM7), NX}}},
    {{{C(0, T_MIN), NX}, {C(5, T_MIN), NX}, {C(2, T_M7B5), NX}, {C(7, T_DOM7), NX}}},
    {{{C(0, T_MIN), NX}, {C(8, T_MAJ), NX}, {C(5, T_MIN), C(2, T_M7B5)}, {C(7, T_MAJ), NX}}},
    {{{C(0, T_MIN), NX}, {CB(5, T_MIN, 3), NX}, {CB(0, T_MIN, 7), NX}, {C(7, T_DOM7), NX}}},
};
static const nphr_t E_CON[] = {
    {{{C(0, T_MIN), NX}, {C(5, T_MIN), NX}, {C(7, T_DOM7), NX}, {C(0, T_MIN), NX}}},
    {{{C(8, T_MAJ), NX}, {C(5, T_MIN), C(2, T_M7B5)}, {CB(0, T_MIN, 7), C(7, T_DOM7)}, {C(0, T_MIN), NX}}},
    {{{C(5, T_MIN), NX}, {CB(1, T_MAJ, 4), NX}, {C(7, T_DOM7), NX}, {C(0, T_MIN), NX}}},
    {{{CB(0, T_M7, 10), NX}, {C(8, T_MAJ7), NX}, {C(5, T_MIN), C(7, T_DOM7)}, {C(0, T_MIN), NX}}},
};
static const nphr_t E_B[] = {
    {{{C(3, T_MAJ), NX}, {C(10, T_DOM7), NX}, {C(3, T_MAJ7), NX}, {C(7, T_DOM7), NX}}},
    {{{C(8, T_MAJ), NX}, {C(3, T_MAJ), NX}, {C(5, T_MIN), NX}, {C(7, T_DOM7), NX}}},
    {{{C(5, T_MIN), NX}, {C(10, T_DOM7), NX}, {C(3, T_MAJ7), C(8, T_MAJ7)}, {C(2, T_M7B5), C(7, T_DOM7)}}},
    {{{C(8, T_MAJ), NX}, {C(5, T_MIN), NX}, {CB(1, T_MAJ, 4), NX}, {C(7, T_DOM7), NX}}},
};
/* Romance (major): the line through I, V6, vi, iii; ii7-V7; the minor iv on the way home */
static const nphr_t R_ANT[] = {
    {{{C(0, T_MAJ), NX}, {C(9, T_MIN), NX}, {C(2, T_M7), NX}, {C(7, T_DOM7), NX}}},
    {{{C(0, T_MAJ), NX}, {CB(0, T_MAJ, 4), C(5, T_MAJ)}, {C(2, T_M7), NX}, {C(7, T_MAJ), NX}}},
    {{{C(0, T_MAJ7), NX}, {C(4, T_MIN), NX}, {C(5, T_MAJ), NX}, {C(7, T_DOM7), NX}}},
    {{{C(0, T_MAJ), CB(7, T_MAJ, 4)}, {C(9, T_MIN), C(4, T_MIN)}, {C(5, T_MAJ), CB(0, T_MAJ, 4)}, {C(2, T_M7), C(7, T_DOM7)}}},
};
static const nphr_t R_CON[] = {
    {{{C(0, T_MAJ), NX}, {C(9, T_MIN), NX}, {C(2, T_M7), C(7, T_DOM7)}, {C(0, T_MAJ), NX}}},
    {{{C(5, T_MAJ), NX}, {C(5, T_M6), NX}, {CB(0, T_MAJ, 7), C(7, T_DOM7)}, {C(0, T_MAJ), NX}}},
    {{{C(9, T_M7), NX}, {C(2, T_M7), NX}, {C(7, T_DOM7), NX}, {C(0, T_MAJ), NX}}},
    {{{C(0, T_MAJ), CB(7, T_MAJ, 4)}, {C(9, T_MIN), C(4, T_MIN)}, {C(5, T_MAJ), C(7, T_DOM7)}, {C(0, T_MAJ), NX}}},
};
static const nphr_t R_B[] = {
    {{{C(9, T_MIN), NX}, {C(4, T_MIN), NX}, {C(5, T_MAJ), NX}, {C(7, T_DOM7), NX}}},
    {{{C(4, T_DOM7), NX}, {C(9, T_MIN), NX}, {C(2, T_DOM7), NX}, {C(7, T_DOM7), NX}}},
    {{{C(5, T_MAJ7), NX}, {C(7, T_MAJ), NX}, {C(4, T_M7), C(9, T_MIN)}, {C(2, T_M7), C(7, T_DOM7)}}},
};
/* Berceuse (6/8, major) */
static const nphr_t L_ANT[] = {
    {{{C(0, T_MAJ), NX}, {C(5, T_MAJ), NX}, {C(0, T_MAJ), NX}, {C(7, T_MAJ), NX}}},
    {{{C(0, T_MAJ), NX}, {C(9, T_MIN), NX}, {C(5, T_MAJ), NX}, {C(7, T_MAJ), NX}}},
    {{{C(0, T_MAJ), NX}, {C(7, T_DOM7), NX}, {C(0, T_MAJ), NX}, {C(7, T_MAJ), NX}}},
    {{{C(0, T_MAJ), NX}, {C(5, T_MAJ), NX}, {C(2, T_MIN), NX}, {C(7, T_MAJ), NX}}},
};
static const nphr_t L_CON[] = {
    {{{C(0, T_MAJ), NX}, {C(5, T_MAJ), NX}, {C(7, T_DOM7), NX}, {C(0, T_MAJ), NX}}},
    {{{C(0, T_MAJ), NX}, {C(9, T_MIN), NX}, {C(2, T_MIN), C(7, T_DOM7)}, {C(0, T_MAJ), NX}}},
    {{{C(5, T_MAJ), NX}, {C(0, T_MAJ), NX}, {C(7, T_DOM7), NX}, {C(0, T_MAJ), NX}}},
    {{{C(0, T_MAJ), NX}, {C(5, T_MAJ), NX}, {C(0, T_MAJ), C(7, T_DOM7)}, {C(0, T_MAJ), NX}}},
};
static const nphr_t L_B[] = {
    {{{C(5, T_MAJ), NX}, {C(0, T_MAJ), NX}, {C(5, T_MAJ), NX}, {C(7, T_MAJ), NX}}},
    {{{C(9, T_MIN), NX}, {C(4, T_MIN), NX}, {C(5, T_MAJ), NX}, {C(7, T_MAJ), NX}}},
    {{{C(5, T_MAJ), NX}, {C(5, T_M6), NX}, {C(0, T_MAJ), NX}, {C(7, T_DOM7), NX}}},
};
/* Sarabande: two chords rocking a bar each (A, then B), two for the middle (C, D); the tonic to end on */
typedef struct {
    uint8_t mode;
    ch_t a, b, c, d, home;
} gpair_t;
static const gpair_t GPAIRS[] = {
    {M_ION, C(5, T_MAJ7), C(0, T_MAJ7), C(9, T_M7), C(2, T_M7), C(0, T_MAJ7)},     /* IVmaj7 Imaj7 */
    {M_ION, C(2, T_M7), C(0, T_MAJ7), C(5, T_MAJ7), C(9, T_M7), C(0, T_MAJ7)},     /* ii7 Imaj7 */
    {M_LYD, C(0, T_MAJ7), C(2, T_MAJ), C(4, T_M7), C(9, T_M7), C(0, T_MAJ7)},      /* Imaj7 II: Lydian's float */
    {M_DOR, C(0, T_M7), C(5, T_DOM7), C(3, T_MAJ7), C(10, T_MAJ), C(0, T_M9)},     /* i7 IV7 */
    {M_AEO, C(0, T_MADD9), C(8, T_MAJ7), C(5, T_M7), C(3, T_MAJ7), C(0, T_MADD9)}, /* i bVImaj7 */
};
#define NGPAIRS NA(GPAIRS)

/* the cello's (and the singer's) bars: notes as (onset, length) in ticks, 12 a beat; long notes first */
typedef struct {
    uint8_t n;
    uint8_t on[5], du[5];
} rhy_t;
static const rhy_t R44[] = {
    {1, {0}, {48}}, {2, {0, 24}, {24, 24}}, {2, {0, 36}, {36, 12}}, {3, {0, 24, 36}, {24, 12, 12}},
    {3, {0, 12, 24}, {12, 12, 24}}, {3, {0, 18, 24}, {18, 6, 24}}, {2, {0, 12}, {12, 36}},
    {4, {0, 12, 24, 36}, {12, 12, 12, 12}}, {4, {0, 24, 36, 42}, {24, 12, 6, 6}},
};
static const rhy_t R34[] = {
    {1, {0}, {36}}, {2, {0, 24}, {24, 12}}, {2, {0, 12}, {12, 24}}, {3, {0, 12, 24}, {12, 12, 12}},
    {3, {0, 18, 24}, {18, 6, 12}}, {3, {0, 24, 30}, {24, 6, 6}},
};
static const rhy_t R68[] = {
    {1, {0}, {24}}, {2, {0, 12}, {12, 12}}, {3, {0, 8, 12}, {8, 4, 12}}, {2, {0, 8}, {8, 16}},
    {3, {0, 12, 20}, {12, 8, 4}}, {4, {0, 8, 12, 20}, {8, 4, 8, 4}},
};
static const rhy_t R128[] = {
    {1, {0}, {48}}, {2, {0, 24}, {24, 24}}, {3, {0, 12, 24}, {12, 12, 24}}, {3, {0, 8, 12}, {8, 4, 36}},
    {4, {0, 8, 12, 24}, {8, 4, 12, 24}}, {3, {0, 24, 36}, {24, 12, 12}}, {4, {0, 12, 24, 32}, {12, 12, 8, 16}},
};

/* the left hand's figures: steps through a ladder (root, fifth, octave or seventh, tenth, twelfth) */
static const int8_t LH_44[8] = {0, 1, 2, 3, 4, 3, 2, 1};
static const int8_t LH_34[6] = {0, 1, 3, 4, 3, 1};
static const int8_t LH_128[12] = {0, 1, 3, 2, 3, 1, 0, 1, 3, 4, 3, 1};
static const int8_t LH_68[6] = {0, 1, 2, 3, 2, 1};

/* the piano's answers in a cello phrase's breath: (onset, length) in ticks from the breath, steps down the scale */
typedef struct {
    uint8_t n, at[4], du[4];
} fill_t;
static const fill_t FILL24[] = {
    {3, {0, 6, 12}, {6, 6, 12}}, {3, {6, 12, 18}, {6, 6, 6}}, {2, {0, 12}, {12, 12}}, {4, {0, 4, 8, 12}, {4, 4, 4, 12}},
};
static const fill_t FILL12[] = {{2, {0, 6}, {6, 6}}, {3, {0, 4, 8}, {4, 4, 4}}, {2, {0, 8}, {8, 4}}};

/* the folk tunes (all original): bars of notes (scale degrees of the tune's mode, 7 an octave up; lengths in
 * ticks) over a chord (a second from the bar's half); a verse runs through form */
typedef struct {
    uint8_t n;
    int8_t d[5];
    uint8_t du[5];
    ch_t c[2];
} tbar_t;
typedef struct {
    uint8_t mode, meter, compound, drone, nform;
    uint8_t form[24];
    tbar_t b[16];
} tune_t;
static const tune_t TUNES[] = {
    {M_DOR, 3, 0, 1, 16, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 4, 5, 6, 7},    /* a Dorian air, 3/4 */
     {{3, {0, 2, 4}, {18, 6, 12}, {C(0, T_MIN), NX}}, {2, {5, 4}, {24, 12}, {C(5, T_MAJ), NX}},
      {3, {3, 1, -1}, {12, 12, 12}, {C(10, T_MAJ), NX}}, {1, {1}, {36}, {C(7, T_MIN), NX}},
      {3, {0, 2, 4}, {12, 12, 12}, {C(0, T_MIN), NX}}, {2, {5, 4}, {24, 12}, {C(5, T_MAJ), NX}},
      {3, {3, 1, -1}, {12, 12, 12}, {C(10, T_MAJ), NX}}, {1, {0}, {36}, {C(0, T_MIN), NX}},
      {3, {4, 6, 7}, {18, 6, 12}, {C(3, T_MAJ), NX}}, {2, {8, 7}, {24, 12}, {C(10, T_MAJ), NX}},
      {3, {6, 4, 3}, {12, 12, 12}, {C(3, T_MAJ), NX}}, {1, {4}, {36}, {C(7, T_MIN), NX}}}},
    {M_AEO, 4, 0, 0, 24, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 0, 1, 2, 3, 4, 5, 6, 7},   /* a ballad */
     {{3, {0, 2, 4}, {24, 12, 12}, {C(0, T_MIN), NX}}, {2, {5, 4}, {36, 12}, {C(8, T_MAJ), NX}},
      {3, {3, 1, 3}, {24, 12, 12}, {C(10, T_MAJ), NX}}, {1, {4}, {48}, {C(7, T_MIN), NX}},
      {3, {0, 2, 4}, {24, 12, 12}, {C(0, T_MIN), NX}}, {2, {5, 7}, {36, 12}, {C(8, T_MAJ), NX}},
      {4, {6, 5, 3, 1}, {12, 12, 12, 12}, {C(10, T_DOM7), NX}}, {1, {0}, {48}, {C(0, T_MIN), NX}},
      {3, {4, 6, 4}, {24, 12, 12}, {C(3, T_MAJ), NX}}, {2, {3, 1}, {36, 12}, {C(10, T_MAJ), NX}},
      {3, {2, 1, 0}, {12, 12, 24}, {C(0, T_MIN), NX}}, {2, {1, 4}, {24, 24}, {C(7, T_MIN), NX}},
      {3, {7, 6, 5}, {12, 12, 24}, {C(8, T_MAJ), NX}}, {3, {4, 3, 2}, {12, 12, 24}, {C(3, T_MAJ), NX}},
      {3, {3, 5, 4}, {24, 12, 12}, {C(5, T_MIN), NX}}, {1, {4}, {48}, {C(7, T_MAJ), NX}}}},
    {M_ION, 2, 1, 1, 16, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 4, 5, 6, 7},    /* a 6/8 song */
     {{3, {2, 1, 0}, {8, 4, 12}, {C(0, T_MAJ), NX}}, {3, {5, 4, 3}, {8, 4, 12}, {C(5, T_MAJ), NX}},
      {4, {4, 5, 6, 8}, {8, 4, 8, 4}, {C(7, T_MAJ), NX}}, {1, {8}, {24}, {C(7, T_MAJ), NX}},
      {3, {2, 1, 0}, {8, 4, 12}, {C(0, T_MAJ), NX}}, {4, {5, 4, 3, 5}, {8, 4, 8, 4}, {C(5, T_MAJ), NX}},
      {4, {4, 3, 1, -1}, {8, 4, 8, 4}, {C(7, T_DOM7), NX}}, {1, {0}, {24}, {C(0, T_MAJ), NX}},
      {3, {0, 1, 2}, {8, 4, 12}, {C(9, T_MIN), NX}}, {3, {3, 2, 0}, {8, 4, 12}, {C(5, T_MAJ), NX}},
      {3, {2, 1, 0}, {8, 4, 12}, {C(0, T_MAJ), NX}}, {2, {-1, 1}, {12, 12}, {C(7, T_MAJ), NX}}}},
    {M_ION, 4, 0, 1, 16, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 4, 5, 6, 7},    /* a broad tune, 4/4 */
     {{3, {2, 3, 4}, {12, 12, 24}, {C(0, T_MAJ), NX}}, {2, {5, 4}, {36, 12}, {C(5, T_MAJ), NX}},
      {3, {2, 1, 0}, {12, 12, 24}, {C(0, T_MAJ), NX}}, {1, {1}, {48}, {C(7, T_MAJ), NX}},
      {3, {2, 3, 4}, {12, 12, 24}, {C(0, T_MAJ), NX}}, {3, {5, 4, 2}, {12, 12, 24}, {C(9, T_MIN), NX}},
      {3, {3, 1, -1}, {24, 12, 12}, {C(2, T_M7), C(7, T_DOM7)}}, {1, {0}, {48}, {C(0, T_MAJ), NX}},
      {2, {2, 5}, {24, 24}, {C(9, T_MIN), NX}}, {3, {5, 4, 3}, {12, 12, 24}, {C(5, T_MAJ), NX}},
      {3, {2, 4, 2}, {24, 12, 12}, {C(0, T_MAJ), NX}}, {2, {1, 4}, {36, 12}, {C(7, T_MAJ), NX}}}},
};
#define NTUNES NA(TUNES)

/* -------------------------------------------------------------- titles --- */
static const char *const T_ADJ[] = {
    "faded", "quiet", "distant", "pale", "parting", "patient", "lilac", "folded", "small", "unsent", "gentle", "slow",
    "last", "dear", "borrowed", "willow", "silver", "tender", "old", "absent", "kept", "long", "far"};
static const char *const T_NOUN[] = {
    "letters", "violets", "gloves", "ribbons", "lockets", "swallows", "orchards", "ferns", "keepsakes", "willows",
    "hedgerows", "shawls", "carriages", "portraits", "sonnets", "promises", "lilacs", "staircases", "doorways", "fields",
    "windows", "hours", "rivers", "bells", "lamps", "gardeners", "sisters", "travellers"};
static const char *const T_FOLK[] = {
    "the wren at the gate", "the blackthorn stile", "the ferryman's bell", "the drover's lantern", "the orchard wall",
    "the hawthorn lane", "the miller's pond", "the low meadow", "the weaver's window", "the lark at evening",
    "the long field", "the green bough"};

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
    int f = (int)((h >> 20) % 4u);
    switch (idiom) {
    case ID_ELEGY:
        if (f == 0)
            put_s(put_s(b, "elegy for "), n);
        else if (f == 1)
            put_s(put_s(put_s(put_s(b, "elegy: "), a), " "), n);
        else if (f == 2)
            put_s(put_s(b, "in memory of "), n);
        else
            put_s(put_s(put_s(b, a), " "), "elegy");
        break;
    case ID_ROMANCE:
        if (f == 0)
            put_s(put_s(b, "romance for "), n);
        else if (f == 1)
            put_s(put_s(put_s(put_s(b, "song of "), a), " "), n);
        else if (f == 2)
            put_s(put_s(put_s(b, a), " "), "romance");
        else
            put_s(put_s(b, "salute to "), n);
        break;
    case ID_FOLK:
        put_s(b, T_FOLK[(h >> 8) % (uint32_t)NA(T_FOLK)]);
        break;
    case ID_SARA:
        if (f < 2)
            put_s(put_s(b, "sarabande for "), n);
        else
            put_s(put_s(put_s(put_s(b, "dance, "), a), " "), n);
        break;
    default:
        if (f == 0)
            put_s(put_s(b, "berceuse for "), n);
        else if (f == 1)
            put_s(put_s(b, "cradle song for "), n);
        else
            put_s(put_s(put_s(put_s(b, "hush, "), a), " "), n);
        break;
    }
}

/* ------------------------------------------------------------ the piece --- */
#define TPB 12                                   /* ticks a beat */
enum { H_ANT, H_CON, H_B, H_B2 };                /* a phrase's harmony */
enum { MN_NEW, MN_REPLAY, MN_VAR, MN_FREE };     /* its melody: a new theme, the theme, the theme to a new close, new */
enum { JOB_SING, JOB_BASS, JOB_PIZZ, JOB_REST }; /* the cello's job */
enum { VT_DRONE, VT_CHORDS, VT_ARP, VT_HIGH, VT_PPIZZ, VT_PBASS };   /* a folk verse's setting */
typedef struct {
    uint8_t har, lead, job, mel;
    int8_t lift;
    uint8_t x;                                   /* its loudness, 0..100 */
} phr_t;
#define NPH 48
static struct {
    int idiom, var, reg, mode, pedal, sel;
    uint16_t scale;
    int meter, tbar;                             /* beats a bar, ticks a bar */
    float spt;                                   /* samples a tick (at the piece's tempo) */
    int bar, nbars, intro, coda;                 /* bars: the coda starts at coda; the piece ends at nbars */
    float drift;                                 /* the tempo's slow wander */
    ch_t ch[2];                                  /* the harmony of this bar (the second from at2) */
    int at2;
    int lh[5], nlh;                              /* the left hand's last chord (voice leading) */
    /* the melody (whoever sings it), in the cello's register */
    int mlo, mhi, mprev, mprev2, mleap, mres;
    int theme_r[4], theme_n[4][5], theme_ok;
    int shape;
    float centre;
    /* the plan */
    int nph;
    phr_t ph[NPH];
    const nphr_t *ant, *con, *bph, *bph2;
    int gp;                                      /* the Sarabande's pair */
    /* the cello's state */
    int cfirst, slur, cprev, bprev;              /* a phrase's first note to come; notes in this slur; last notes */
    int fill;                                    /* this bar ends in the piano's answer */
    /* Folk */
    const tune_t *tune;
    int tbase, nverse, vt[12];
} pc;
static int cur_bar;                              /* (the tests' ear) */

static int clampi(int x, int lo, int hi) { return x < lo ? lo : x > hi ? hi : x; }
static int in_rng(int pcl, int lo) { return lo + ((pcl - lo) % 12 + 12) % 12; }   /* pitch class pcl in lo..lo+11 */
static uint16_t ch_pcs(ch_t c)
{
    uint16_t m = 0;
    int i;
    for (i = 0; i < CT_N[c.t]; i++)
        m |= (uint16_t)(1u << ((en_key + c.root + CT_IV[c.t][i]) % 12));
    return m;
}
static int ch_rootpc(ch_t c) { return (en_key + c.root) % 12; }
static int ch_basspc(ch_t c) { return (en_key + c.root + c.bs) % 12; }
/* the scale with the chord's own notes in it (V's raised seventh in minor, and so on) */
static uint16_t eff_scale(uint16_t chord)
{
    uint16_t s = pc.scale;
    int p;
    for (p = 0; p < 12; p++)
        if ((chord >> p & 1u) && !(s >> p & 1u)) {
            if (s >> ((p + 11) % 12) & 1u)       /* a raised note (V's leading note): its natural out */
                s &= (uint16_t)~(1u << ((p + 11) % 12));
            else
                s &= (uint16_t)~(1u << ((p + 1) % 12));
            s |= (uint16_t)(1u << p);
        }
    return s;
}

/* the bar's time: samples from its start to a tick, the bar slowing through (rit) */
static float bar_spt, bar_rit;
static int32_t at_tick(float t) { return (int32_t)((t + bar_rit * t * t / (2.0f * (float)pc.tbar)) * bar_spt); }
static int32_t dur(float from, float len) { return at_tick(from + len) - at_tick(from); }
static int32_t hum(float ms) { return (int32_t)((frand() * 2.0f - 1.0f) * ms * 44.1f * (0.3f + pf(P_RUBATO))); }

/* loudness: x 0..1 the music's level here; Swell widens the range */
static float loud(float x)
{
    float d = pf(P_SWELL), lo = 0.20f + 0.08f * (1.0f - d), hi = lo + 0.16f + 0.45f * d;
    return fm_clampf(lo + (hi - lo) * x, 0.05f, 1.0f) * (0.95f + 0.10f * frand());
}

static void note_at(float tick, int note, float vel, float len_ticks, int role, int32_t extra)
{
    int32_t a = at_tick(tick) + extra, g = dur(tick, len_ticks);
#ifdef EN_HOST
    if (en_dbg_note)
        en_dbg_note(cur_bar, (int)tick, note, vel, role, (int)len_ticks);
#endif
    if (pc.pedal < 15)
        g += (int32_t)(0.06f * EN_SR);           /* no pedal: a fuller legato */
    sched(E_KEY, a, note, vel, g < 400 ? 400 : g, 0, 0, 0, role);
}
static void cel_at(float tick, int note, float vel, float len_ticks, int art, int role, int32_t extra)
{
    int32_t a = at_tick(tick) + extra, g = dur(tick, len_ticks);
#ifdef EN_HOST
    if (en_dbg_note)
        en_dbg_note(cur_bar, (int)tick, note, vel, role, (int)len_ticks);
#endif
    if (art & ART_GLIDE)                         /* a slide leaves a little early, to land on time */
        a -= (int32_t)((0.025f + 0.03f * pf(P_SLIDES)) * EN_SR);
    sched(E_CEL, a, note, vel, g < 600 ? 600 : g, 0, 0, art, role);
}
static void chord_at(float tick, ch_t c)
{
    uint16_t m = ch_pcs(c);
#ifdef EN_HOST
    if (en_dbg_chord)
        en_dbg_chord(cur_bar, (int)tick, ch_rootpc(c), m);
#endif
    sched(E_CHORD, at_tick(tick), 0, 0.0f, 0, m, ch_rootpc(c), 0, 0);
}
static void lead_at(float tick, int lead, int job)
{
    sched(E_LEAD, at_tick(tick), lead, 0.0f, 0, 0, 0, job, 0);
}
/* the pedal changed with the harmony: up as the new bass sounds, down again a moment later (legato pedalling) */
static int ped_skip;
static void ped_change(float tick, int force)
{
    int32_t a = at_tick(tick);
    if (pc.pedal < 15)
        return;
    if (!force && pc.pedal > 85 && (ped_skip++ & 1))   /* a heavy foot: every other change */
        return;
    sched(E_PEDUP, a + (int32_t)(0.012f * EN_SR), 0, 0.0f, 0, 0, 0, 0, 0);
    sched(E_PEDDN, a + (int32_t)((0.09f + 0.06f * frand()) * EN_SR), 0, 0.0f, 0, 0, 0, 0, 0);
}

/* voice leading: these pitch classes as a close chord in lo..hi, moving least from the last */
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
/* a chord's upper notes (its root last, if there's room), up to three */
static int upper(ch_t c, int *pcs)
{
    int i, n = 0;
    for (i = 1; i < CT_N[c.t] && n < 3; i++)
        pcs[n++] = (en_key + c.root + CT_IV[c.t][i]) % 12;
    if (n < 3)
        pcs[n++] = ch_rootpc(c);
    return n;
}

/* --------------------------------------------------------- the melody --- */
/* a note for this moment: near the last (steps above all, a leap turned back), on the chord's notes where it
 * leans (strong beats, long notes, phrase ends), passing notes between, never a semitone above a chord note held
 * long; toward the phrase's contour. end: 1 a chord note, 2 home (the root, else the third) */
static int mel_pick(uint16_t chord, int root, int strong, int longn, float target, int end)
{
    float w[40], tot = 0.0f, r;
    int n, k = 0, cand[40];
    uint16_t sc = eff_scale(chord);
    for (n = pc.mlo; n <= pc.mhi && k < 40; n++) {
        int pcl = n % 12, iv = n - pc.mprev, a = iv < 0 ? -iv : iv, in = chord >> pcl & 1u;
        int above = !in && (chord >> ((pcl + 11) % 12) & 1u);   /* a semitone over a chord note */
        float x;
        if (!(sc >> pcl & 1u))
            continue;
        x = a == 0 ? 0.35f : a <= 2 ? 3.0f : a <= 4 ? 1.6f : a == 5 ? 0.9f : a == 7 ? 0.6f : a <= 9 && a != 6 ? 0.2f
            : a == 12 ? 0.12f : 0.0f;              /* (a cello sings wider leaps than a pianist's right hand) */
        if (pc.mleap >= 5 || pc.mleap <= -5) {   /* after a leap: back by step */
            if (iv != 0 && (iv > 0) == (pc.mleap > 0))
                x *= 0.08f;
            else if (a <= 2 && a > 0)
                x *= 2.5f;
        }
        if (pc.mres && (a == 0 || a > 2))        /* a passing note goes on by step */
            x *= 0.06f;
        if (in)
            x *= strong ? 3.0f : 1.3f;
        else if (pcl == (root + 2) % 12 && !above)
            x *= strong ? 0.8f : 1.1f;           /* the ninth: a colour */
        else if (above)
            x *= (strong || longn) ? 0.015f : 0.35f;
        else
            x *= strong ? (longn ? 0.02f : 0.08f) : longn ? 0.2f : 1.0f;
        if (end == 1 && !in)
            x = 0.0f;
        if (end == 2)
            x *= pcl == root ? 4.0f : in && (pcl == (root + 3) % 12 || pcl == (root + 4) % 12) ? 1.5f : in ? 0.4f : 0.0f;
        if (n == pc.mprev && pc.mprev == pc.mprev2)
            x *= 0.05f;
        else if (n == pc.mprev2 && n != pc.mprev)
            x *= 0.4f;                           /* not back and forth: somewhere */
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
            if ((chord >> (n % 12) & 1u) && (n - pc.mprev < 0 ? pc.mprev - n : n - pc.mprev) < bd) {
                bd = n - pc.mprev < 0 ? pc.mprev - n : n - pc.mprev;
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
    {
        int pcl = n % 12;
        pc.mres = !(chord >> pcl & 1u) && pcl != (root + 2) % 12;
    }
    return n;
}

static float contour(float pos)                  /* -1 .. 1 over a phrase */
{
    switch (pc.shape) {
    case 0: return -0.5f + 1.3f * fm_sinf(FM_PI * pos);      /* an arch */
    case 1: return 0.8f - 1.5f * pos;                        /* falling */
    default: return -0.6f + 1.4f * fm_sinf(FM_PI * fm_minf(pos * 1.3f, 1.0f)) - 0.3f * pos;   /* rising late */
    }
}

/* a bar's rhythm, by Density: a few notes or more, an ending long */
static int pick_rhy(const rhy_t *R, int nr, int last)
{
    float w[12], tot = 0.0f, want = 1.0f + 2.2f * pf(P_DENSITY), r;
    int i;
    for (i = 0; i < nr; i++) {
        float d = (float)R[i].n - want;
        int ln = R[i].du[R[i].n - 1];
        w[i] = fm_expf(-d * d * 0.5f);
        if (last && (ln < pc.tbar / 2 || R[i].n > 3))
            w[i] = 0.0f;
        if (last && R[i].n == 1)
            w[i] += 0.5f;
        tot += w[i];
    }
    r = trand() * tot;
    for (i = 0; i < nr; i++) {
        r -= w[i];
        if (r <= 0.0f)
            return i;
    }
    return 0;
}
static void bar_rhythms(const rhy_t **R, int *nr)
{
    if (pc.tbar == 24)
        *R = R68, *nr = NA(R68);
    else if (pc.tbar == 36)
        *R = R34, *nr = NA(R34);
    else if (pc.meter == 4 && en_compound)
        *R = R128, *nr = NA(R128);
    else
        *R = R44, *nr = NA(R44);
}
static ch_t bar_ch(int tick) { return (pc.at2 > 0 && tick >= pc.at2) ? pc.ch[1] : pc.ch[0]; }

/* a melody note out: to the cello (bowed, a slur or a new bow, a slide on a leap) or the piano's right hand (an
 * octave up). first: a phrase's first note; last: its last (a breath after) */
static int sing_lead;                            /* who sings the line now */
static void emit(float on, int n, float v, float du, int first, int last, int dim, int32_t lag)
{
    if (sing_lead == LEAD_PIANO) {
        note_at(on, n + 12, v * 1.05f, du * 1.02f, R_MEL, lag + hum(12.0f));
        return;
    }
    {
        int art, iv = n - pc.cprev;
        float sl = pf(P_SLIDES), len;
        iv = iv < 0 ? -iv : iv;
        if (first || pc.cfirst) {
            art = ART_NEW | (v < 0.34f ? ART_SOFT : 0);
            pc.slur = 0;
            pc.cfirst = 0;
        } else if (du >= (float)pc.tbar * 0.5f || pc.slur >= 3 || (on == 0.0f && pc.slur >= 1)) {
            art = ART_BOW;
            pc.slur = 0;
        } else {
            art = ART_SLUR;
            pc.slur++;
        }
        if ((art & ART_MASK) != ART_NEW && ((iv >= 5 && trand() < 0.85f * sl) || (iv >= 3 && iv < 5 && trand() < 0.3f * sl)))
            art |= ART_GLIDE;
        if (dim)
            art |= ART_DIM;
        len = last ? du * 0.86f : du + 3.0f;
        cel_at(on, n, v, len, art, R_CMEL, lag + hum(8.0f));
        pc.cprev = n;
    }
}

/* one bar of melody: new (theme kept in slot bip), or the theme again (refitted), or the theme with a new end.
 * mode MN_*; end 0, 1 half close, 2 home; first: the phrase starts here; half: one note, half a bar (the piano
 * answers) */
static void melody_bar(int bip, int plen, int mode, int end, float x, int32_t lag, int half, int dim)
{
    const rhy_t *R;
    rhy_t one;
    int nr, ri, i;
    const rhy_t *rh;
    int replay = (mode == MN_REPLAY || (mode == MN_VAR && bip < plen / 2)) && pc.theme_ok;
    bar_rhythms(&R, &nr);
    ri = replay ? pc.theme_r[bip] : pick_rhy(R, nr, end != 0);
    if (end == 2 && mode == MN_FREE && bip == plen - 1)   /* the piece's last word: one long note */
        for (i = 0; i < nr; i++)
            if (R[i].n == 1)
                ri = i;
    rh = &R[ri];
    if (half) {                                  /* the breath's bar: one note held through the bar's first half */
        one.n = 1;
        one.on[0] = 0;
        one.du[0] = (uint8_t)(pc.tbar / 2);
        rh = &one;
        replay = 0;
    }
    if (!replay && !half && mode == MN_NEW && bip < 4)
        pc.theme_r[bip] = ri;
    for (i = 0; i < rh->n; i++) {
        int on = rh->on[i], du = rh->du[i];
        int strong = on % (pc.tbar == 24 ? 12 : 24) == 0 || du >= 18;
        ch_t c = bar_ch(on);
        int last = end && i == rh->n - 1, n;
        float pos = ((float)(bip * pc.tbar + on)) / (float)(plen * pc.tbar);
        float target = pc.centre + 5.0f * contour(pos);
        if (replay) {
            n = pc.theme_n[bip][i];
            if ((strong || du >= 18) && !(ch_pcs(c) >> (n % 12) & 1u) && n % 12 != (ch_rootpc(c) + 2) % 12) {
                pc.mprev = n;                    /* refit: the nearest note that fits, near the old */
                pc.mleap = 0;
                pc.mres = 0;
                n = mel_pick(ch_pcs(c), ch_rootpc(c), 1, 1, (float)n, last ? end : 0);
            } else {
                pc.mleap = n - pc.mprev;
                pc.mprev2 = pc.mprev;
                pc.mprev = n;
                pc.mres = 0;
            }
        } else {
            n = mel_pick(ch_pcs(c), ch_rootpc(c), strong, du >= 18, target, last ? end : (half ? 1 : 0));
            if (mode == MN_NEW && bip < 4 && !half)
                pc.theme_n[bip][i] = n;
        }
        {
            float acc = (on == 0 ? 1.05f : 0.98f) * (du >= 24 ? 1.03f : 0.97f);
            emit((float)on, n, loud(x) * acc, (float)du, bip == 0 && i == 0, (end || half) && i == rh->n - 1,
                 dim && i == rh->n - 1, lag);
        }
    }
    if (mode == MN_NEW && bip == plen - 1)
        pc.theme_ok = 1;
}

/* the piano's answer in the cello's breath: from t0 to the bar's end, a few notes down the scale onto a chord note,
 * above the cello */
static void answer(float t0, float x)
{
    ch_t c = bar_ch((int)t0);
    uint16_t chord = ch_pcs(c), sc = eff_scale(chord);
    int span = pc.tbar - (int)t0, i, n, k = 0;
    const fill_t *F = span >= 24 ? &FILL24[tirand(NA(FILL24))] : &FILL12[tirand(NA(FILL12))];
    n = clampi(pc.cprev + 12 + 4 + tirand(5), 74, 86);
    while (!(chord >> (n % 12) & 1u) && k++ < 12)
        n++;
    for (i = 0; i < F->n; i++) {
        int m = n;
        if (i == F->n - 1)                       /* onto a chord note */
            while (!(chord >> (m % 12) & 1u) && m > 60)
                m--;
        note_at(t0 + (float)F->at[i], m, loud(x) * (0.72f - 0.05f * (float)i), (float)F->du[i] * 1.2f, R_FILL, hum(8.0f));
        k = 0;                                   /* a step down the scale */
        do
            n--;
        while (!(sc >> (n % 12) & 1u) && ++k < 3);
    }
}

/* the phrase's push and pull: a bar's tempo (x the base), and the slowing through its last bar */
static float bar_tempo(int bip, int plen, float *rit)
{
    float r = pf(P_RUBATO), f;
    static const float PUSH[4] = {0.01f, 0.04f, 0.02f, -0.06f};
    f = 1.0f + r * PUSH[(bip * 4 / (plen > 0 ? plen : 4)) & 3] + pc.drift;
    *rit = bip == plen - 1 ? r * 0.18f : 0.0f;
    return f;
}
static float phrase_x(int bip) { static const float X[4] = {0.8f, 0.95f, 1.08f, 0.88f}; return X[bip & 3]; }

/* ------------------------------------------------------ the cello's jobs --- */
/* a bowed bass line: the chord's bass, near the last, a new bow each; a passing note on the way to the next bar's
 * bass a third away. Pizzicato: the bass and its fifth on the strong beats */
static int near_in(int pcl, int prev, int lo, int hi)
{
    int n = in_rng(pcl, lo), best = n, bd = 99;
    for (; n <= hi; n += 12) {
        int d = n - prev < 0 ? prev - n : n - prev;
        if (d < bd)
            bd = d, best = n;
    }
    return best;
}
static void cello_bass(ch_t c0, ch_t c1, int at2, int next_bass_pc, float x, int first, int last)
{
    int seg, nseg = at2 > 0 ? 2 : 1;
    for (seg = 0; seg < nseg; seg++) {
        ch_t c = seg ? c1 : c0;
        float t0 = seg ? (float)at2 : 0.0f, t1 = nseg == 2 && !seg ? (float)at2 : (float)pc.tbar;
        int n = near_in(ch_basspc(c), pc.bprev ? pc.bprev : 43, 36, 55), art, iv;
        float len = t1 - t0, v = loud(x) * 0.82f;
        iv = n - pc.bprev < 0 ? pc.bprev - n : n - pc.bprev;
        art = (first && seg == 0) || !pc.bprev ? ART_NEW | ART_SOFT : ART_BOW;
        if (art == ART_BOW && iv >= 5 && iv <= 7 && trand() < 0.3f * pf(P_SLIDES))
            art |= ART_GLIDE;
        if (last && seg == nseg - 1) {
            cel_at(t0, n, v, len * 0.9f, art, R_CBASS, hum(6.0f));
        } else if (nseg == 1 && next_bass_pc >= 0 && pf(P_DENSITY) > 0.35f && pc.tbar >= 36) {
            int nb = near_in(next_bass_pc, n, 36, 55), d = nb - n, pass = -1;
            if (d == 3 || d == 4 || d == -3 || d == -4) {   /* a third away: the step between, on the last beat */
                uint16_t sc = eff_scale(ch_pcs(c));
                int s, dir = d > 0 ? 1 : -1;
                for (s = n + dir; s != nb; s += dir)
                    if (sc >> (s % 12) & 1u) {
                        pass = s;
                        break;
                    }
            }
            if (pass >= 0) {
                cel_at(t0, n, v, len - 12.0f + 2.0f, art, R_CBASS, hum(6.0f));
                cel_at(t0 + len - 12.0f, pass, v * 0.85f, 14.0f, ART_SLUR, R_CBASS, hum(6.0f));
                n = pass;
            } else {
                cel_at(t0, n, v, len + 3.0f, art, R_CBASS, hum(6.0f));
            }
        } else {
            cel_at(t0, n, v, len + 3.0f, art, R_CBASS, hum(6.0f));
        }
        pc.bprev = n;
    }
}
static void cello_pizz(ch_t c0, ch_t c1, int at2, float x)
{
    int beats = pc.tbar == 24 ? 2 : pc.meter, step = pc.tbar / beats, k;
    for (k = 0; k < beats; k++) {
        float t = (float)(k * step);
        ch_t c = at2 > 0 && t >= (float)at2 ? c1 : c0;
        int root = near_in(ch_basspc(c), pc.bprev ? pc.bprev : 43, 36, 52), n;
        int head = k == 0 || (at2 > 0 && (int)t == at2);
        if (head)
            n = root;
        else if (beats == 4 && k != 2)
            continue;                            /* 4/4: one and three */
        else if (beats == 3 && (k == 1 || pf(P_DENSITY) < 0.5f))
            continue;                            /* 3/4: one (and three) */
        else
            n = root + 7 <= 55 ? root + 7 : root - 5;
        cel_at(t, n, loud(x) * (k ? 0.78f : 0.92f), (float)step, ART_PIZZ, R_PIZZ, hum(5.0f));
        if (k == 0 || (at2 > 0 && (int)t == at2))
            pc.bprev = root;
    }
}

/* ------------------------------------------------- the piano's patterns --- */
/* the ladder over a chord: root, fifth, seventh (or octave), tenth, twelfth, from r0 */
static void ladder(ch_t c, int r0, int *lad)
{
    int has7 = CT_N[c.t] >= 4 && CT_IV[c.t][3] < 12, third = CT_IV[c.t][1] == 2 ? 2 : CT_IV[c.t][1];
    lad[0] = r0 + (c.bs > 7 ? c.bs - 12 : c.bs);   /* (a seventh in the bass: below) */
    lad[1] = r0 + CT_IV[c.t][2];
    lad[2] = has7 ? r0 + CT_IV[c.t][3] : r0 + 12;
    lad[3] = r0 + 12 + third;
    lad[4] = r0 + 12 + CT_IV[c.t][2];
}
/* the bass note: the chord's bass in 31..42 (a low octave under it where it's deep enough: Elegy) */
static void piano_bass(ch_t c, float t0, float len, float x, int octave)
{
    int n = in_rng(ch_basspc(c), 33);
    note_at(t0, n, loud(x) * 0.70f, len, R_BASS, hum(5.0f));
    if (octave && n - 12 >= 28)
        note_at(t0, n - 12, loud(x) * 0.45f, len, R_BASS, hum(5.0f) + 200);
}
/* a pattern over one chord, t0..t1: bass (the piano plays the bass), light (it sings too: lower, softer) */
static void pattern(ch_t c, float t0, float t1, float x, int bass, int light, int first_seg, int last)
{
    int pcs[5], up[5], n = upper(c, pcs), i;
    int lo = light ? 50 : 55, hi = light ? 64 : 71;
    float len = t1 - t0, vx = light ? 0.8f : 1.0f;
    chord_at(t0, c);
    ped_change(t0, last);
    (void)first_seg;
    if (last) {                                  /* the end: the bass, a chord rolled up and held */
        int lad[5];
        if (bass || light)
            piano_bass(c, t0, (float)pc.tbar * 1.5f, 0.45f, 1);
        ladder(c, in_rng(ch_rootpc(c), 45), lad);
        for (i = 1; i < 5; i++)
            note_at(t0 + (float)(i - 1) * 2.5f, lad[i], loud(0.35f) * 0.55f, (float)pc.tbar * 1.5f, R_CHORD, hum(4.0f));
        return;
    }
    switch (pc.idiom) {
    case ID_ELEGY:
        if (pc.var == 2)
            goto arpeggio;
        if (bass)
            piano_bass(c, t0, len, x * vx, 1);
        voice_lead(pcs, n, lo, hi, up);
        {                                        /* chords on the beats (or throbbing eighths), soft, the pedal on */
            int step = pc.var == 1 ? 6 : 12, t;
            for (t = (int)t0; t < (int)t1; t += step) {
                float v = loud(x * vx) * (pc.var == 1 ? (t % 12 ? 0.40f : 0.33f) : (t % 24 ? 0.40f : 0.36f));
                if (t == (int)t0 && bass && pc.var == 0)
                    v *= 0.8f;
                for (i = 0; i < n; i++)
                    note_at((float)t, up[i], v * (0.9f + 0.06f * (float)i), (float)step * 0.9f, R_CHORD,
                            hum(4.0f) + (int32_t)(i * 0.004f * EN_SR * pf(P_RUBATO)));
            }
        }
        return;
    case ID_SARA:                               /* the bass on one, the chord on two (and three) held */
        if (bass)
            piano_bass(c, t0, len, x * vx, 0);
        voice_lead(pcs, n, lo - 3, hi - 2, up);
        for (i = 0; i < n; i++) {
            note_at(t0 + 12.0f, up[i], loud(x * vx) * (0.46f + 0.04f * (float)i), len - 12.0f, R_CHORD,
                    hum(5.0f) + (int32_t)(i * 0.007f * EN_SR * pf(P_RUBATO)));
            if (pc.var == 1)
                note_at(t0 + 24.0f, up[i], loud(x * vx) * 0.36f, len - 24.0f, R_CHORD, hum(5.0f));
        }
        return;
    case ID_BERC:
        if (pc.var == 1) {                      /* the bass, then the chord on the second beat */
            if (bass)
                piano_bass(c, t0, len, x * vx, 0);
            voice_lead(pcs, n, lo, hi, up);
            for (i = 0; i < n; i++)
                note_at(t0 + 12.0f, up[i], loud(x * vx) * (0.42f + 0.04f * (float)i), 12.0f, R_CHORD, hum(5.0f));
            return;
        }
        goto arpeggio;
    case ID_FOLK:                               /* set per verse: folk_bar draws its own */
        return;
    default:
    arpeggio: {                                  /* the left hand's ladder */
        const int8_t *fig = pc.tbar == 24 ? LH_68 : pc.tbar == 36 ? LH_34 : en_compound ? LH_128 : LH_44;
        int nf = pc.tbar == 24 ? 6 : pc.tbar == 36 ? 6 : en_compound ? 12 : 8, lad[5], k;
        float step = (float)pc.tbar / (float)nf;
        int from = (int)(t0 / step + 0.5f), to = (int)(t1 / step + 0.5f);
        ladder(c, in_rng(ch_rootpc(c), light ? 36 : 38), lad);
        for (k = from; k < to; k++) {
            int s = fig[k % nf], note = lad[s];
            float v = loud(x * vx) * (k % (nf / (pc.tbar == 24 ? 2 : pc.meter)) == 0 ? 0.55f : 0.45f);
            if (s == 0 && !bass)
                note = lad[2], v *= 0.8f;        /* the cello has the bass: the octave instead */
            note_at((float)k * step, note, v * (s == 0 ? 1.1f : 1.0f), step * (s == 0 ? (float)(to - k) : 1.6f),
                    s == 0 && bass ? R_BASS : R_ARP, hum(5.0f));
        }
        return;
    }
    }
}

/* -------------------------------------------------------- the harmony --- */
/* the harmony of body bar b (no randomness: the bar after can be read ahead) */
static void harm(int b, ch_t *c, int *at2)
{
    *at2 = -1;
    c[1] = c[0] = (ch_t)C(0, (uint8_t)(pc.mode == M_AEO || pc.mode == M_DOR ? T_MIN : T_MAJ));
    if (pc.idiom == ID_SARA) {
        const gpair_t *g = &GPAIRS[pc.gp];
        if (b < pc.intro) {
            c[0] = (b & 1) ? g->b : g->a;
        } else if (b >= pc.coda) {
            int k = b - pc.coda;
            c[0] = k == 0 ? g->d : k == 1 ? (g->a.root == g->home.root ? g->b : g->a) : g->home;
        } else {
            int body = b - pc.intro, pi = clampi(body / 4, 0, pc.nph - 1), bip = body % 4;
            if (pc.ph[pi].har >= H_B)
                c[0] = bip == 0 ? g->c : bip == 1 ? g->d : bip == 2 ? g->a : g->b;
            else
                c[0] = (bip & 1) ? g->b : g->a;
        }
        return;
    }
    if (pc.idiom == ID_FOLK) {
        const tune_t *T = pc.tune;
        const tbar_t *tb;
        if (b < pc.intro) {
            c[0] = T->b[T->form[T->nform - 1]].c[0];
            return;
        }
        if (b >= pc.coda) {
            int k = b - pc.coda;
            tb = &T->b[T->form[T->nform - 2 + (k > 1 ? 1 : k)]];
        } else {
            tb = &T->b[T->form[(b - pc.intro) % T->nform]];
        }
        c[0] = tb->c[0];
        if (tb->c[1].root != 99) {
            c[1] = tb->c[1];
            *at2 = pc.meter == 3 && !en_compound ? 24 : pc.tbar / 2;
        }
        return;
    }
    if (b < pc.intro)
        return;
    if (b >= pc.coda) {                          /* the close: iv (or IV, iv in major), V7 (or the minor iv), home */
        int k = b - pc.coda, minor = pc.mode == M_AEO;
        static const ch_t CM[3] = {C(5, T_MAJ), C(5, T_M6), C(0, T_MAJ)}, Cm[3] = {C(5, T_MIN), C(7, T_DOM7), C(0, T_MIN)};
        c[0] = minor ? Cm[k > 2 ? 2 : k] : CM[k > 2 ? 2 : k];
        if (minor && k == 1) {                   /* the six-four before the dominant */
            c[0] = (ch_t)CB(0, T_MIN, 7);
            c[1] = (ch_t)C(7, T_DOM7);
            *at2 = pc.meter == 3 && !en_compound ? 24 : pc.tbar / 2;
        }
        return;
    }
    {
        int body = b - pc.intro, pi = clampi(body / 4, 0, pc.nph - 1), bip = body % 4;
        const nphr_t *ph = pc.ph[pi].har == H_ANT ? pc.ant : pc.ph[pi].har == H_CON ? pc.con
                          : pc.ph[pi].har == H_B ? pc.bph : pc.bph2;
        c[0] = ph->c[bip][0];
        if (ph->c[bip][1].root != 99) {
            c[1] = ph->c[bip][1];
            *at2 = pc.meter == 3 && !en_compound ? 24 : pc.tbar / 2;
        }
    }
}

/* -------------------------------------------------------------- a bar --- */
static void bar_time(int bip, int coda, int last)
{
    float rit;
    bar_spt = pc.spt / bar_tempo(bip, 4, &rit);
    if (coda)
        rit = last ? 0.25f + 0.3f * pf(P_RUBATO) : 0.08f + 0.1f * pf(P_RUBATO);
    bar_rit = rit;
}
static void accompany(float x, int bass, int light, int last)
{
    if (pc.at2 > 0) {
        pattern(pc.ch[0], 0.0f, (float)pc.at2, x, bass, light, 1, 0);
        pattern(pc.ch[1], (float)pc.at2, (float)pc.tbar, x, bass, light, 0, last);
    } else {
        pattern(pc.ch[0], 0.0f, (float)pc.tbar, x, bass, light, 1, last);
    }
}
static int next_bass(int b)                      /* the next bar's bass pitch class, if it's still the body */
{
    ch_t c[2];
    int at2;
    if (b + 1 >= pc.coda)
        return -1;
    harm(b + 1, c, &at2);
    return ch_basspc(c[0]);
}
static void set_lead(int lead, int job)
{
    sing_lead = lead;
    lead_at(0.0f, lead, job);
#ifdef EN_HOST
    if (en_dbg_phrase)
        en_dbg_phrase(cur_bar, lead, job, 0);
#endif
}

/* the phrase idioms (Elegy, Romance, Sarabande, Berceuse): a bar of the plan */
static void phrase_bar(int b)
{
    int coda = b >= pc.coda, last = b == pc.nbars - 1, body = b - pc.intro;
    harm(b, pc.ch, &pc.at2);
    if (b < pc.intro) {                          /* the opening: the piano alone */
        bar_time(0, 0, 0);
        if (b == 0)
            set_lead(LEAD_CELLO, JOB_REST);
        accompany(0.3f + 0.1f * (float)b, 1, 0, 0);
        return;
    }
    if (coda) {                                  /* the close: the cello falling home, a long last note */
        int k = b - pc.coda;
        bar_time(3, 1, last);
        if (k == 0) {
            int was = sing_lead;
            set_lead(LEAD_CELLO, JOB_SING);
            pc.shape = 1;
            pc.centre = (float)(pc.mlo + pc.mhi) * 0.5f - 2.0f;
            pc.cfirst = was != LEAD_CELLO;
        }
        accompany(0.35f, 1, 0, last);
        if (last) {
            int n;
            pc.mres = 0;
            pc.mleap = 0;
            n = mel_pick(ch_pcs(pc.ch[0]), ch_rootpc(pc.ch[0]), 1, 1, (float)pc.mprev - 1.0f, 2);
            emit(0.0f, n, loud(0.3f), (float)pc.tbar * 1.6f, 0, 1, 1, (int32_t)(0.02f * EN_SR));
        } else {
            melody_bar(k + 1 > 3 ? 3 : k + 1, 4, MN_FREE, k == 1 ? 1 : 0, 0.4f, (int32_t)(0.015f * EN_SR), 0, 0);
        }
        return;
    }
    {
        int pi = clampi(body / 4, 0, pc.nph - 1), bip = body % 4, end, half = 0;
        const phr_t *ph = &pc.ph[pi];
        float x = (float)ph->x * 0.01f * phrase_x(bip);
        int cello_sings = ph->lead == LEAD_CELLO;
        bar_time(bip, 0, 0);
        if (bip == 0) {
            set_lead(ph->lead, cello_sings ? JOB_SING : ph->job);
            pc.shape = ph->har >= H_B ? 0 : tirand(3);
            pc.centre = (float)(pc.mlo + pc.mhi) * 0.5f + (float)ph->lift;
            if (cello_sings)
                pc.cfirst = 1;
        }
        sing_lead = ph->lead;
        accompany(x, cello_sings || ph->job == JOB_REST, !cello_sings, 0);
        if (!cello_sings) {
            if (ph->job == JOB_BASS)
                cello_bass(pc.ch[0], pc.ch[1], pc.at2, next_bass(b), x, bip == 0, bip == 3 && pi + 1 < pc.nph &&
                           pc.ph[pi + 1].lead == LEAD_CELLO);
            else if (ph->job == JOB_PIZZ)
                cello_pizz(pc.ch[0], pc.ch[1], pc.at2, x);
        }
        end = bip == 3 ? (ph->har == H_CON ? 2 : 1) : 0;
        if (cello_sings && bip == 3 && pc.tbar >= 36 && pc.at2 < 0 && ph->har != H_B2 &&
            trand() < 0.2f + 0.5f * pf(P_DENSITY))
            half = 1;                            /* a breath, and the piano answers */
        if (ph->mel == MN_FREE) {
            int keep = pc.theme_ok;
            pc.theme_ok = 0;
            melody_bar(bip, 4, MN_FREE, end, x, (int32_t)(0.012f * EN_SR), half, 0);
            pc.theme_ok = keep;
        } else {
            int mode = ph->mel;
            if (!pc.theme_ok)
                mode = MN_NEW;
            melody_bar(bip, 4, mode, end, x, (int32_t)(0.012f * EN_SR), half, 0);
        }
        if (half)
            answer((float)(pc.tbar / 2), x);
    }
}

/* Folk: the tune, verse by verse, each set its own way */
static int deg_note(int d)
{
    int o = d >= 0 ? d / 7 : -((-d + 6) / 7);
    return pc.tbase + MODE_ST[pc.mode][d - 7 * o] + 12 * o;
}
static void folk_bar(int b)
{
    const tune_t *T = pc.tune;
    const tbar_t *tb;
    int coda = b >= pc.coda, last = b == pc.nbars - 1, body = b - pc.intro, vt, k, pos, first = 0;
    int bass = 1, light = 0, shift = 0, verse;
    float x;
    harm(b, pc.ch, &pc.at2);
    if (b < pc.intro) {
        bar_time(0, 0, 0);
        if (b == 0)
            set_lead(LEAD_CELLO, JOB_REST);
        vt = pc.vt[0];
        x = 0.3f;
        tb = 0;
        pos = 0;
        verse = 0;
    } else if (coda) {                           /* the tag: the tune's last two bars again, slower, softer */
        k = b - pc.coda;
        bar_time(3, 1, last);
        tb = &T->b[T->form[T->nform - 2 + (k > 1 ? 1 : k)]];
        vt = VT_CHORDS;
        x = 0.32f;
        pos = T->nform - 2 + k;
        verse = pc.nverse;
        if (k == 0) {
            set_lead(LEAD_CELLO, JOB_SING);
            first = 1;
        }
    } else {
        verse = body / T->nform;
        pos = body % T->nform;
        vt = pc.vt[verse];
        tb = &T->b[T->form[pos]];
        x = (verse == pc.nverse - 1 ? 0.42f : vt == VT_HIGH ? 0.72f : 0.58f) * phrase_x(pos % 4);
        bar_time(pos % 4, 0, 0);
        if (pos == 0) {
            first = 1;
            set_lead(vt == VT_PPIZZ || vt == VT_PBASS ? LEAD_PIANO : LEAD_CELLO,
                     vt == VT_PPIZZ ? JOB_PIZZ : vt == VT_PBASS ? JOB_BASS : JOB_SING);
        }
        if (pos % 4 == 0)
            pc.cfirst = 1;
    }
    sing_lead = vt == VT_PPIZZ || vt == VT_PBASS ? LEAD_PIANO : LEAD_CELLO;
    if (vt == VT_PPIZZ || vt == VT_PBASS)
        bass = 0, light = 1;
    if (vt == VT_HIGH)
        shift = 12;
    /* the piano's setting */
    for (k = 0; k < (pc.at2 > 0 ? 2 : 1); k++) {
        ch_t c = pc.ch[k];
        float t0 = k ? (float)pc.at2 : 0.0f, t1 = pc.at2 > 0 && !k ? (float)pc.at2 : (float)pc.tbar;
        int pcs[5], up[5], n = upper(c, pcs), i, lv = last && k == (pc.at2 > 0 ? 1 : 0);
        if (lv) {
            pattern(c, t0, t1, x, 1, 0, 0, 1);
            continue;
        }
        chord_at(t0, c);
        ped_change(t0, 0);
        switch (vt) {
        case VT_DRONE:                           /* the tonic and its fifth, every other bar; the chord's third */
            if (k == 0 && (b < pc.intro || pos % 2 == 0)) {
                int r = in_rng(en_key, 38);
                note_at(0.0f, r, loud(x) * 0.6f, (float)pc.tbar * 2.0f, R_BASS, hum(4.0f));
                note_at(2.0f, r + 7, loud(x) * 0.5f, (float)pc.tbar * 2.0f, R_BASS, hum(4.0f));
            }
            if (k == 0 && b >= pc.intro) {
                int third = in_rng((ch_rootpc(c) + CT_IV[c.t][1]) % 12, 55);
                note_at(t0 + (pc.tbar == 24 ? 12.0f : 12.0f), third, loud(x) * 0.36f, t1 - t0 - 12.0f, R_CHORD, hum(5.0f));
            }
            break;
        case VT_CHORDS:                          /* the bass, the chord held; again softly on the next strong beat */
            if (bass)
                piano_bass(c, t0, t1 - t0, x, 0);
            voice_lead(pcs, n, 53, 69, up);
            for (i = 0; i < n; i++) {
                float hb = pc.tbar == 36 ? 12.0f : (float)pc.tbar * 0.5f;
                if (pc.tbar == 36 && t1 - t0 >= 36.0f) {   /* 3/4: chords on two and three */
                    note_at(t0 + 12.0f, up[i], loud(x) * 0.40f, 11.0f, R_CHORD, hum(5.0f));
                    note_at(t0 + 24.0f, up[i], loud(x) * 0.34f, 11.0f, R_CHORD, hum(5.0f));
                } else {
                    note_at(t0, up[i], loud(x) * 0.40f, t1 - t0, R_CHORD, hum(5.0f) + (int32_t)(i * 0.006f * EN_SR));
                    if (t1 - t0 > hb + 1.0f)
                        note_at(t0 + hb, up[i], loud(x) * 0.30f, t1 - t0 - hb, R_CHORD, hum(5.0f));
                }
            }
            break;
        case VT_PPIZZ:                           /* the piano sings: its left hand light, the cello plucks */
            voice_lead(pcs, n, 50, 63, up);
            for (i = 0; i < n; i++)
                note_at(t0 + (pc.tbar == 24 ? 0.0f : 0.0f), up[i], loud(x) * 0.34f, t1 - t0, R_CHORD, hum(5.0f));
            break;
        default: {                               /* arpeggios (and under the piano's tune: lighter) */
            const int8_t *fig = pc.tbar == 24 ? LH_68 : pc.tbar == 36 ? LH_34 : LH_44;
            int nf = pc.tbar == 24 ? 6 : pc.tbar == 36 ? 6 : 8, lad[5], q;
            float step = (float)pc.tbar / (float)nf;
            ladder(c, in_rng(ch_rootpc(c), light ? 36 : 38), lad);
            for (q = (int)(t0 / step + 0.5f); q < (int)(t1 / step + 0.5f); q++) {
                int s = fig[q % nf], note = lad[s];
                float v = loud(x) * (q % 2 ? 0.42f : 0.5f) * (light ? 0.8f : 1.0f);
                if (s == 0 && !bass)
                    note = lad[2], v *= 0.8f;
                note_at((float)q * step, note, v, step * 1.6f, s == 0 && bass ? R_BASS : R_ARP, hum(5.0f));
            }
            break;
        }
        }
    }
    if (!tb)
        return;
    /* the cello's part when the piano sings */
    if (vt == VT_PPIZZ)
        cello_pizz(pc.ch[0], pc.ch[1], pc.at2, x);
    else if (vt == VT_PBASS)
        cello_bass(pc.ch[0], pc.ch[1], pc.at2, coda ? -1 : next_bass(b), x, pos == 0, pos == T->nform - 1);
    /* the tune */
    {
        int t = 0, endph = pos % 4 == 3 || last, lag = (int32_t)(0.012f * EN_SR);
        for (k = 0; k < tb->n; k++) {
            int n = deg_note(tb->d[k]) + shift;
            int lastn = k == tb->n - 1 && endph;
            float du = (float)tb->du[k];
            if (last && lastn)
                du = (float)pc.tbar * 1.6f;
            emit((float)t, n, loud(x) * (t == 0 ? 1.04f : 0.97f), du, first && k == 0, lastn, last && lastn, lag);
            t += tb->du[k];
        }
    }
}

static void play_bar(int b)
{
    if (pc.idiom == ID_FOLK)
        folk_bar(b);
    else
        phrase_bar(b);
}

/* ----------------------------------------------------------- planning --- */
/* the cello's job when the piano takes a verse, by idiom */
static int job_for(void)
{
    switch (pc.idiom) {
    case ID_ELEGY: return trand() < 0.7f ? JOB_BASS : JOB_PIZZ;
    case ID_ROMANCE: return trand() < 0.6f ? JOB_PIZZ : JOB_BASS;
    case ID_SARA: return JOB_BASS;
    default: return JOB_PIZZ;
    }
}
static void add_ph(int har, int lead, int job, int mel, int lift, int x)
{
    phr_t *p;
    if (pc.nph >= NPH)
        return;
    p = &pc.ph[pc.nph++];
    p->har = (uint8_t)har;
    p->lead = (uint8_t)lead;
    p->job = (uint8_t)job;
    p->mel = (uint8_t)mel;
    p->lift = (int8_t)lift;
    p->x = (uint8_t)x;
}
static void plan(void)
{
    float bar_s = pc.spt * (float)pc.tbar / EN_SR, want, trade = pf(P_TRADE);
    int body, given = 0, force = trade > 0.02f && trand() < trade * 1.6f;   /* a verse for the piano, most pieces */
    want = (float)LEN_MIN[par[P_LENGTH] < 0 ? 0 : par[P_LENGTH] > 4 ? 4 : par[P_LENGTH]] * 60.0f * (0.88f + 0.24f * trand());
    body = (int)(want / bar_s);
    pc.nph = 0;
    if (pc.idiom == ID_FOLK) {                   /* verses of the tune; the first and last the cello's */
        int v, prev_piano = 0;
        pc.intro = 1;
        pc.nverse = clampi((body - 3 + pc.tune->nform / 3) / pc.tune->nform, 2, 8);
        for (v = 0; v < pc.nverse; v++) {
            int t;
            if (v == 0)
                t = pc.tune->drone && trand() < 0.7f ? VT_DRONE : VT_CHORDS;
            else if (v == pc.nverse - 1 && (pc.nverse > 2 || given || !force))
                t = trand() < 0.5f ? VT_CHORDS : VT_ARP;
            else if (!prev_piano && (trand() < trade || (force && !given)))
                t = trand() < 0.55f ? VT_PPIZZ : VT_PBASS;
            else
                t = (v & 1) ? VT_ARP : VT_HIGH;
            prev_piano = t == VT_PPIZZ || t == VT_PBASS;
            given += prev_piano;
            pc.vt[v] = t;
        }
        pc.coda = pc.intro + pc.nverse * pc.tune->nform;
        pc.nbars = pc.coda + 2;
    } else {                                     /* units of eight bars: A, a (perhaps the piano's), B, ... A */
        int nu = clampi((body - 5) / 8, 2, NPH / 2), u;
        char seq[NPH / 2 + 1];
        static const char CYC[3] = {'B', 'a', 'A'};
        pc.intro = pc.idiom == ID_ELEGY ? 1 : 2;
        seq[0] = 'A';
        for (u = 1; u < nu; u++)
            seq[u] = nu == 2 ? 'B' : u == 1 && nu >= 4 ? 'a' : CYC[(u - (nu >= 4 ? 2 : 1)) % 3];
        if (nu > 2)
            seq[nu - 1] = 'A';
        if (nu > 3 && seq[nu - 2] == 'A')
            seq[nu - 2] = 'B';
        for (u = 0; u < nu; u++) {
            int lastu = u == nu - 1 && nu > 2;
            switch (seq[u]) {
            case 'A':
                add_ph(H_ANT, LEAD_CELLO, JOB_SING, u ? MN_REPLAY : MN_NEW, 0, lastu ? 50 : 56);
                add_ph(H_CON, LEAD_CELLO, JOB_SING, MN_VAR, 0, lastu ? 44 : 60);
                break;
            case 'a':
                if (trand() < trade || (force && !given)) {
                    int job = job_for();
                    given++;
                    add_ph(H_ANT, LEAD_PIANO, job, MN_REPLAY, 0, 56);
                    add_ph(H_CON, LEAD_PIANO, job, MN_VAR, 0, 62);
                } else {
                    add_ph(H_ANT, LEAD_CELLO, JOB_SING, MN_REPLAY, 1, 62);
                    add_ph(H_CON, LEAD_CELLO, JOB_SING, MN_VAR, 1, 66);
                }
                break;
            default:
                if (trand() < trade * 0.7f || (force && !given)) {
                    int job = job_for();
                    given++;
                    add_ph(H_B, LEAD_PIANO, job, MN_FREE, 2, 72);
                    add_ph(H_B2, LEAD_CELLO, JOB_SING, MN_FREE, 4, 84);
                } else {
                    add_ph(H_B, LEAD_CELLO, JOB_SING, MN_FREE, 3, 76);
                    add_ph(H_B2, LEAD_CELLO, JOB_SING, MN_FREE, 4, 86);
                }
                break;
            }
        }
        pc.coda = pc.intro + 4 * pc.nph;
        pc.nbars = pc.coda + 3;
    }
    en_track_len_ms = (uint32_t)((float)pc.nbars * bar_s * 1000.0f + 9000.0f);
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
    int i;
    en_track_no++;
    seed = en_track_rand(en_seed_base, en_track_no);
    en_track_seed = seed;
    trng = seed;
    __builtin_memset(&pc, 0, sizeof pc);
    pc.idiom = s->idiom;
    pc.var = s->var;
    pc.reg = s->reg;
    pc.pedal = s->pedal;
    pc.sel = s->sel;
    en_key = (uint8_t)tirand(12);
    en_compound = 0;
    switch (pc.idiom) {
    case ID_ELEGY: {
        int a = tirand(NA(E_ANT)), bb = tirand(NA(E_B));
        pc.mode = M_AEO;
        pc.meter = 4;
        pc.ant = &E_ANT[a];
        pc.con = &E_CON[tirand(NA(E_CON))];
        pc.bph = &E_B[bb];
        pc.bph2 = &E_B[(bb + 1 + tirand(NA(E_B) - 1)) % NA(E_B)];
        break;
    }
    case ID_ROMANCE: {
        int bb = tirand(NA(R_B));
        pc.mode = M_ION;
        pc.meter = pc.var == 1 ? 3 : 4;
        en_compound = (uint8_t)(pc.var == 2);
        pc.ant = &R_ANT[tirand(NA(R_ANT))];
        pc.con = &R_CON[tirand(NA(R_CON))];
        pc.bph = &R_B[bb];
        pc.bph2 = &R_B[(bb + 1 + tirand(NA(R_B) - 1)) % NA(R_B)];
        break;
    }
    case ID_BERC: {
        int bb = tirand(NA(L_B));
        pc.mode = M_ION;
        pc.meter = 2;
        en_compound = 1;
        pc.ant = &L_ANT[tirand(NA(L_ANT))];
        pc.con = &L_CON[tirand(NA(L_CON))];
        pc.bph = &L_B[bb];
        pc.bph2 = &L_B[(bb + 1 + tirand(NA(L_B) - 1)) % NA(L_B)];
        break;
    }
    case ID_SARA: {
        int k, n = 0, pick;
        for (k = 0; k < NGPAIRS; k++)
            n += (pc.sel >> k) & 1;
        pick = tirand(n ? n : 1);
        for (k = 0; k < NGPAIRS; k++)
            if ((pc.sel >> k) & 1)
                if (!pick--) {
                    pc.gp = k;
                    break;
                }
        pc.mode = GPAIRS[pc.gp].mode;
        pc.meter = 3;
        break;
    }
    default: {                                   /* Folk: a tune from the style's */
        int k, n = 0, pick;
        for (k = 0; k < NTUNES; k++)
            n += (pc.sel >> k) & 1;
        pick = tirand(n ? n : 1);
        pc.tune = &TUNES[0];
        for (k = 0; k < NTUNES; k++)
            if ((pc.sel >> k) & 1)
                if (!pick--) {
                    pc.tune = &TUNES[k];
                    break;
                }
        pc.mode = pc.tune->mode;
        pc.meter = pc.tune->meter;
        en_compound = pc.tune->compound;
        break;
    }
    }
    pc.scale = 0;
    for (i = 0; i < 7; i++)
        pc.scale |= (uint16_t)(1u << ((en_key + MODE_ST[pc.mode][i]) % 12));
    en_mode = (uint8_t)pc.mode;
    en_idiom = (uint8_t)pc.idiom;
    en_meter = (uint8_t)pc.meter;
    pc.tbar = en_compound ? pc.meter * TPB : pc.meter * TPB;
    pc.drift = 0.0f;
    tempo_set();
    plan();
    /* the cello's singing register: around the A below middle C to the A above (a higher, a lower style) */
    pc.mlo = 52 + (pc.reg == 1 ? 5 : pc.reg == 2 ? -4 : 0);
    pc.mhi = pc.mlo + 20;
    pc.mprev = pc.mprev2 = (pc.mlo + pc.mhi) / 2;
    pc.centre = (float)pc.mprev;
    pc.cprev = pc.mprev;
    pc.cfirst = 1;
    pc.nlh = 0;
    pc.tbase = in_rng(en_key, pc.reg == 2 ? 47 : pc.reg == 1 ? 53 : 50);   /* Folk: the tune's tonic */
    sing_lead = LEAD_CELLO;
    en_lead = LEAD_CELLO;
    en_cello_job = JOB_REST;
    cur_bar = 0;
    en_track_ms = 0;
    pstart = en_now_ms;
    en_phase = PH_INTRO;
    en_tracks_played++;
}
