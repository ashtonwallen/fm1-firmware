/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * TINE ROOM: ashtonwallen, 2026 */
/* The instrument (tine.h). One compilation unit, -O2. The command queue, the render's shape and the room are AMB-1's
 * by way of FELT PIANO; the piano, the amp and the composer are TINE ROOM's own. */
#include "tine.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Tempo", 40, 120, 58},  {"Density", 0, 100, 40}, {"Bark", 0, 100, 40},  {"Tremolo", 0, 100, 35},
    {"Rubato", 0, 100, 50},  {"Dynamics", 0, 100, 50}, {"Swing", 0, 100, 45}, {"Bell", 0, 100, 45},
    {"Rate", 0, 100, 35},    {"Drive", 0, 100, 25},   {"Length", 0, 4, 1},
    {"Melody", 0, 36, EN_MIX_0DB}, {"Chords", 0, 36, EN_MIX_0DB}, {"Bass", 0, 36, EN_MIX_0DB},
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
static float rate_hz(int v) { return 1.5f + 5.5f * (float)v * 0.01f; }   /* the tremolo's speed */

void en_param_text(int i, int v, char *buf)
{
    if (i == P_LENGTH)
        put_s(put_u(buf, LEN_MIN[v < 0 ? 0 : v > 4 ? 4 : v]), " min");
    else if (i >= P_MEL && i <= P_ROOM) {        /* a mix level: Off, or dB */
        if (v <= 0)
            put_s(buf, "Off");
        else if (v == EN_MIX_0DB)
            put_s(buf, "0 dB");
        else {
            char *e = buf;
            *e++ = v > EN_MIX_0DB ? '+' : '-';
            put_s(put_u(e, (uint32_t)(v > EN_MIX_0DB ? v - EN_MIX_0DB : EN_MIX_0DB - v)), " dB");
        }
    } else if (i == P_RATE) {                    /* "3.4 Hz" */
        int d = (int)(rate_hz(v) * 10.0f + 0.5f);
        char *e = put_u(buf, (uint32_t)(d / 10));
        *e++ = '.';
        put_s(put_u(e, (uint32_t)(d % 10)), " Hz");
    } else if ((i == P_TREM || i == P_DRIVE || i == P_SWING) && v <= 0)
        put_s(buf, "Off");
    else
        put_u(buf, (uint32_t)(v < 0 ? 0 : v));
}

/* -------------------------------------------------------------- chords --- */
/* the chord types: their notes (with the tensions a player leans on), the scale a line over them uses, and two
 * rootless left-hand voicings (A and B, as the ballad players voice them; semitones above the root) */
enum { T_MAJ9, T_69, T_MAJ9S11, T_M9, T_M11, T_M69, T_MMAJ9, T_MADD9, T_DOM13, T_DOM9, T_ALT, T_SUS, T_HD, T_DIM7,
       T_MAJ, T_MIN, T_DOM7, T_N };
typedef struct {
    const char *id, *sym;
    uint8_t n, nsc, nv;
    int8_t ct[6], sc[8], va[4], vb[4];
} ctype_t;
static const ctype_t CT[T_N] = {
    {"maj9", "maj9", 5, 7, 4, {0, 4, 7, 11, 14}, {0, 2, 4, 5, 7, 9, 11}, {4, 7, 11, 14}, {11, 14, 16, 19}},
    {"69", "6/9", 5, 7, 4, {0, 4, 7, 9, 14}, {0, 2, 4, 5, 7, 9, 11}, {4, 9, 14, 19}, {9, 14, 16, 19}},
    {"maj9#11", "maj9#11", 6, 7, 4, {0, 4, 7, 11, 14, 18}, {0, 2, 4, 6, 7, 9, 11}, {4, 11, 14, 18}, {7, 11, 14, 18}},
    {"m9", "m9", 5, 7, 4, {0, 3, 7, 10, 14}, {0, 2, 3, 5, 7, 9, 10}, {3, 7, 10, 14}, {10, 14, 15, 19}},
    {"m11", "m11", 6, 7, 4, {0, 3, 7, 10, 14, 17}, {0, 2, 3, 5, 7, 9, 10}, {5, 10, 15, 19}, {3, 10, 14, 17}},
    {"m69", "m6/9", 5, 7, 4, {0, 3, 7, 9, 14}, {0, 2, 3, 5, 7, 9, 10}, {3, 7, 9, 14}, {9, 14, 15, 19}},
    {"mmaj9", "mmaj9", 5, 7, 4, {0, 3, 7, 11, 14}, {0, 2, 3, 5, 7, 9, 11}, {3, 7, 11, 14}, {11, 14, 15, 19}},
    {"madd9", "madd9", 4, 7, 4, {0, 3, 7, 14}, {0, 2, 3, 5, 7, 8, 10}, {3, 7, 12, 14}, {7, 12, 15, 19}},
    {"13", "13", 6, 7, 4, {0, 4, 7, 10, 14, 21}, {0, 2, 4, 5, 7, 9, 10}, {4, 9, 10, 14}, {10, 14, 16, 21}},
    {"9", "9", 5, 7, 4, {0, 4, 7, 10, 14}, {0, 2, 4, 5, 7, 9, 10}, {4, 7, 10, 14}, {10, 14, 16, 19}},
    {"7b9", "7b9", 5, 7, 4, {0, 4, 10, 13, 20}, {0, 1, 4, 5, 7, 8, 10}, {4, 8, 10, 13}, {10, 13, 16, 20}},
    {"9sus", "9sus", 5, 6, 4, {0, 5, 7, 10, 14}, {0, 2, 5, 7, 9, 10}, {5, 10, 14, 19}, {10, 14, 17, 19}},
    {"m7b5", "m7b5", 4, 7, 4, {0, 3, 6, 10}, {0, 1, 3, 5, 6, 8, 10}, {3, 6, 10, 12}, {6, 10, 12, 15}},
    {"dim7", "dim7", 4, 8, 4, {0, 3, 6, 9}, {0, 2, 3, 5, 6, 8, 9, 11}, {3, 6, 9, 12}, {6, 9, 12, 15}},
    {"maj", "", 3, 7, 3, {0, 4, 7}, {0, 2, 4, 5, 7, 9, 11}, {4, 7, 12}, {7, 12, 16}},
    {"m", "m", 3, 7, 3, {0, 3, 7}, {0, 2, 3, 5, 7, 8, 10}, {3, 7, 12}, {7, 12, 15}},
    {"7", "7", 4, 7, 3, {0, 4, 7, 10}, {0, 2, 4, 5, 7, 9, 10}, {4, 7, 10}, {10, 16, 19}},
};
static int is_minor_t(int t) { return t == T_M9 || t == T_M11 || t == T_M69 || t == T_MMAJ9 || t == T_MADD9 || t == T_MIN; }
static int is_dom_t(int t) { return t == T_DOM13 || t == T_DOM9 || t == T_ALT || t == T_SUS || t == T_DOM7; }

void en_chord_name(int root, int type, int bass, char *b)
{
    char *e = put_s(b, EN_NOTE_NAME[(root % 12 + 12) % 12]);
    e = put_s(e, CT[(unsigned)type < T_N ? type : 0].sym);
    if (bass >= 0 && bass < 12 && bass != root % 12) {
        *e++ = '/';
        put_s(e, EN_NOTE_NAME[bass]);
    }
}

/* a chord in the piece: its root and bass (semitones above the tonic; bass -1: the root), its type (T_N: none,
 * the chord before held) */
typedef struct {
    int8_t root, bass;
    uint8_t t;
} ch_t;
#define CH_NONE ((ch_t){0, -1, T_N})

/* the tables below are written as a player reads a lead sheet, in roman numerals over the key: "ii:m9 V:13" is a bar
 * of two chords, "IV:maj9 ." one held, "I:maj/V" a slash chord; bars split by "|" */
static int roman(const char **s)
{
    static const int8_t DEG[7] = {0, 2, 4, 5, 7, 9, 11};
    int acc = 0, v = 0, prev = 0;
    const char *p = *s;
    if (*p == 'b')
        acc = -1, p++;
    else if (*p == '#')
        acc = 1, p++;
    for (;; p++) {
        int d = (*p == 'I' || *p == 'i') ? 1 : (*p == 'V' || *p == 'v') ? 5 : 0;
        if (!d)
            break;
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
/* one bar's chords from *s (two at most; ". " holds); the pointer left after the bar's "|" */
static int parse_bar(const char **s, ch_t *c)
{
    const char *p = *s;
    int k = 0;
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
            const char *q;
            c[k].root = (int8_t)roman(&p);
            c[k].bass = -1;
            if (*p == ':')
                p++;
            q = p;
            while (*p && *p != ' ' && *p != '/' && *p != '|')
                p++;
            c[k].t = (uint8_t)ctype_by(q, (int)(p - q));
            if (*p == '/') {
                p++;
                c[k].bass = (int8_t)roman(&p);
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
/* the user's ten (Tempo Density Bark Tremolo, Rubato Dynamics Swing Bell, Rate Drive) and the style's own: its
 * idiom, a variant (Ballad: 0 4/4, 1 a 3/4 waltz, 2 out of time, 3 a two-feel bass and the chromatic forms; Neo-soul:
 * the loop; Gospel: 0 and 1 12/8 progressions, 2 a 4/4 ballad with walking basses; Vamp: the mode), major (0),
 * minor (1) or either (2), and the room's size */
typedef struct {
    const char *name;
    int8_t v[P_NSTYLE];
    uint8_t idiom, var, minor, room;
} style_t;
static const style_t STYLES[EN_NSTYLES] = {
    /*                   Tem Den Brk Trm  Rub Dyn Swg Bel  Rat Drv   idiom      var min room */
    {"Ninth Floor",      {58, 40, 40, 35, 50, 50, 45, 45, 35, 25}, ID_BALLAD, 0, 0, 45},
    {"Phone Off Hook",   {68, 50, 50, 40, 35, 55, 55, 40, 45, 35}, ID_BALLAD, 3, 0, 40},
    {"Lipstick Napkin",  {52, 35, 35, 45, 55, 50, 40, 50, 30, 20}, ID_BALLAD, 0, 1, 50},
    {"Unmade Bed",       {50, 30, 30, 55, 90, 45, 30, 55, 25, 15}, ID_BALLAD, 2, 2, 65},
    {"Shell Game",       {76, 45, 45, 35, 40, 50, 50, 40, 40, 30}, ID_BALLAD, 1, 2, 40},
    {"Corduroy Sofa",    {74, 50, 55, 50, 15, 55, 60, 35, 50, 40}, ID_NEO, 0, 1, 35},
    {"Eleventh Hour",    {68, 45, 45, 45, 20, 50, 55, 45, 40, 35}, ID_NEO, 1, 0, 45},
    {"Two Sugars",       {84, 55, 55, 40, 10, 55, 65, 40, 55, 45}, ID_NEO, 2, 0, 35},
    {"Usher's Glove",    {50, 45, 40, 30, 40, 55, 0, 40, 30, 30}, ID_GOSPEL, 0, 0, 55},
    {"Sweet Potato Pie", {60, 55, 45, 30, 30, 55, 0, 35, 35, 35}, ID_GOSPEL, 1, 0, 50},
    {"Collection Plate", {66, 45, 45, 40, 35, 55, 40, 40, 40, 30}, ID_GOSPEL, 2, 0, 50},
    {"Brownstone Stoop", {80, 45, 55, 50, 15, 50, 45, 35, 50, 45}, ID_VAMP, 0, 1, 35},
    {"Steam Pipes",      {60, 35, 35, 65, 30, 45, 30, 50, 20, 25}, ID_VAMP, 1, 1, 60},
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
static const char *const IDIOM_NAME[ID_N] = {"Ballad", "Neo-soul", "Gospel", "Vamp"};
const char *en_idiom_name(int id) { return IDIOM_NAME[(unsigned)id < ID_N ? id : 0]; }

/* ---------------------------------------------------- curated material --- */
/* Ballads in a major key (in C, AABA): an A's first six bars; the two that end it, open (to the dominant: the next
 * A follows) or closed (home: the bridge, or the end, follows); the bridges */
static const char *const BA_BODY[] = {
    "I:maj9 vi:m9 | ii:m9 V:13 | iii:m9 bIII:dim7 | ii:m9 V:13 | I:maj9 I:13 | IV:maj9 .",
    "I:maj9 . | vii:m7b5 III:7b9 | vi:m9 . | v:m9 I:13 | IV:maj9 . | iv:m9 .",
    "I:maj9 bVII:13 | vi:m9 II:13 | ii:m9 . | V:9sus V:7b9 | I:maj9 v:m9 | IV:maj9 .",
};
static const char *const BA_OPEN[] = {"iii:m9 VI:7b9 | ii:m9 V:13", "I:69 vi:m9 | ii:m9 V:7b9",
                                      "iii:m9 biii:m9 | ii:m9 bII:13"};
static const char *const BA_CLOSE[] = {"ii:m9 V:13 | I:maj9 .", "ii:m9 bII:13 | I:69 .", "iv:m9 bVII:13 | I:maj9 ."};
static const char *const BA_BRIDGE[] = {
    "v:m9 I:13 | IV:maj9 . | iv:m9 bVII:13 | iii:m9 VI:7b9 | ii:m9 . | II:13 . | ii:m9 . | V:9sus V:13",
    "vi:m9 . | II:13 . | ii:m9 . | V:13 . | #iv:m7b5 VII:7b9 | iii:m9 VI:7b9 | ii:m9 . | V:9sus V:7b9",
};
/* in a minor key (the minor line cliche in the second); which endings follow which body (bit i) */
static const char *const MA_BODY[] = {
    "i:m9 . | ii:m7b5 V:7b9 | i:m9 . | iv:m9 bVII:13 | bIII:maj9 . | bVI:maj9 .",
    "i:madd9 i:mmaj9 | i:m9 i:m69 | iv:m9 bVII:13 | bIII:maj9 . | bVI:maj9 . | ii:m7b5 V:7b9",
};
static const uint8_t MA_OPEN_OK[] = {7, 4}, MA_CLOSE_OK[] = {7, 8};
static const char *const MA_OPEN[] = {"ii:m7b5 . | V:7b9 .", "iv:m9 bVII:13 | bVI:13 V:7b9",
                                      "i:m9 bVI:maj9 | ii:m7b5 V:7b9"};
static const char *const MA_CLOSE[] = {"ii:m7b5 V:7b9 | i:m69 .", "iv:m9 V:7b9 | i:m9 .", "bVI:13 V:7b9 | i:madd9 .",
                                       "i:m9 V:7b9 | i:m69 ."};
static const char *const MA_BRIDGE[] = {
    "iv:m9 bVII:13 | bIII:maj9 . | bVI:maj9 bII:maj9 | ii:m7b5 V:7b9 | i:m9 . | iv:m9 . | bVI:13 . | V:7b9 .",
};
/* loops: neo-soul (four bars, an A and a B), gospel (12/8: four bars; the 4/4 one eight), vamps */
typedef struct {
    const char *a, *b;
    uint8_t minor;
} loop_t;
static const loop_t NEO[] = {
    {"i:m9 . | IV:9 . | i:m9 . | IV:9 .", "bIII:maj9 . | ii:m9 . | bIII:maj9 . | IV:9sus IV:9", 1},
    {"ii:m11 iii:m11 | IV:maj9 iii:m11 | ii:m11 . | V:9sus .",
     "vi:m11 . | v:m11 I:9 | IV:maj9 iv:m9 | iii:m11 bIII:13", 0},
    {"IV:maj9 . | iii:m9 VI:7b9 | ii:m9 . | V:9sus V:13", "I:maj9 . | vi:m9 . | ii:m9 . | iv:m9 bVII:13", 0},
};
static const loop_t GOS[] = {
    {"I:maj I:7/III | IV:maj #iv:dim7 | I:maj/V VI:7 | ii:m9 V:7",
     "IV:maj9 iv:m9 | iii:m9 VI:7b9 | ii:m9 V:9sus | I:maj V:9sus", 0},
    {"I:maj V:maj/VII | vi:m I:maj/V | IV:maj I:maj/III | ii:m9 V:9sus",
     "IV:maj iv:m9 | iii:m9 VI:7b9 | ii:m9 V:13 | I:maj V:9sus", 0},
    {"I:maj9 I:7/III | IV:maj9 #iv:dim7 | I:69/V VI:7b9 | ii:m9 V:9sus | iii:m9 VI:7b9 | ii:m9 V:13 | IV:maj9 iv:m9 | "
     "I:69 V:9sus",
     "IV:maj9 . | iii:m9 VI:7b9 | ii:m9 . | V:9sus V:13 | IV:maj9 #iv:dim7 | I:69/V VI:7b9 | ii:m9 V:13 | I:69 V:9sus",
     0},
};
static const loop_t VMP[] = {
    {"i:m11 . | i:m11 . | i:m11 . | i:m11 .", "IV:9 . | IV:9 . | bIII:maj9 . | IV:9sus .", 1},
    {"i:m11 . | bVI:maj9#11 . | i:m11 . | bVI:maj9#11 .",
     "iv:m11 . | bVII:9sus . | bIII:maj9 . | bVI:maj9#11 bVII:9sus", 1},
};
#define NA(a) (int)(sizeof a / sizeof a[0])

/* the melody's bars: notes as (onset, length) in ticks, 12 a beat (straight: the swing comes later) */
typedef struct {
    uint8_t n;
    uint8_t on[5], du[5];
} rhy_t;
static const rhy_t R_BAL[] = {      /* 4/4 ballad: long notes, a few anticipations */
    {1, {0}, {48}}, {2, {0, 24}, {24, 24}}, {2, {0, 36}, {36, 12}}, {3, {0, 12, 24}, {12, 12, 24}},
    {3, {6, 12, 24}, {6, 12, 24}}, {2, {6, 24}, {18, 24}}, {3, {0, 18, 24}, {18, 6, 24}},
    {4, {0, 12, 18, 24}, {12, 6, 6, 24}}, {3, {0, 30, 36}, {30, 6, 12}}, {2, {12, 24}, {12, 24}},
    {4, {0, 6, 12, 24}, {6, 6, 12, 24}}, {1, {12}, {36}}, {3, {0, 24, 42}, {24, 18, 6}},
};
static const rhy_t R34[] = {        /* 3/4 */
    {1, {0}, {36}}, {2, {0, 24}, {24, 12}}, {3, {0, 12, 24}, {12, 12, 12}}, {2, {12, 24}, {12, 12}},
    {1, {12}, {24}}, {2, {0, 12}, {12, 24}}, {3, {0, 18, 24}, {18, 6, 12}}, {4, {0, 12, 18, 24}, {12, 6, 6, 12}},
};
static const rhy_t R_NEO[] = {      /* neo-soul: sixteenths, behind the beat */
    {2, {0, 18}, {15, 24}}, {3, {6, 9, 12}, {3, 3, 30}}, {3, {0, 9, 21}, {9, 12, 24}}, {2, {9, 24}, {15, 24}},
    {4, {0, 6, 9, 24}, {6, 3, 15, 18}}, {1, {0}, {42}}, {3, {15, 21, 30}, {6, 9, 18}}, {2, {3, 12}, {9, 33}},
};
static const rhy_t R128[] = {       /* 12/8: four beats of three eighths (4 ticks) */
    {2, {0, 24}, {24, 24}}, {1, {0}, {48}}, {3, {0, 12, 24}, {12, 12, 24}}, {4, {0, 8, 12, 24}, {8, 4, 12, 24}},
    {5, {0, 12, 20, 24, 36}, {12, 8, 4, 12, 12}}, {3, {0, 20, 24}, {20, 4, 24}}, {2, {12, 24}, {12, 24}},
    {4, {0, 24, 32, 36}, {24, 8, 4, 12}},
};

/* -------------------------------------------------------------- titles --- */
static const char *const T_ADJ[] = {
    "slow", "borrowed", "unlit", "quiet", "blue", "second", "folded", "patient", "small", "warm", "empty", "spare",
    "last", "low", "sleepless", "faded", "humming", "half", "open", "tender", "lonely", "rented", "early", "soft"};
static const char *const T_NOUN[] = {
    "elevators", "stairwells", "phone booths", "streetlights", "ashtrays", "dressers", "kitchens", "stoops", "hallways",
    "taxis", "radiators", "lamps", "letters", "windows", "doorways", "rooftops", "coats", "pillows", "promises",
    "matchbooks", "hours", "glasses", "curtains", "neighbours", "fire escapes", "receipts"};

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
    case ID_BALLAD:
        if (f == 0)
            put_s(put_s(b, "ballad for "), n);
        else if (f == 1)
            put_s(put_s(put_s(put_s(b, "the "), a), " "), n);
        else if (f == 2)
            put_s(put_s(put_s(b, "you and the "), a), " hours");
        else
            put_s(put_s(put_s(put_s(b, a), " "), n), " song");
        break;
    case ID_NEO:
        if (f == 0)
            put_s(put_s(put_s(b, a), " "), n);
        else if (f == 1)
            put_s(put_s(b, n), " (interlude)");
        else if (f == 2)
            put_s(put_s(b, "dancing with "), n);
        else
            put_s(put_s(put_s(put_s(b, "your "), a), " "), n);
        break;
    case ID_GOSPEL:
        if (f == 0)
            put_s(put_s(b, "testimony for "), n);
        else if (f == 1)
            put_s(put_s(put_s(put_s(b, "the "), a), " "), "amen");
        else if (f == 2)
            put_s(put_s(b, n), " on sunday");
        else
            put_s(put_s(put_s(b, a), " "), "hallelujah");
        break;
    default:
        if (f == 0)
            put_s(put_s(b, n), " vamp");
        else if (f == 1)
            put_s(put_s(put_s(b, a), " "), "vamp");
        else if (f == 2)
            put_s(put_s(b, "circling "), n);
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
volatile uint8_t en_playing, en_phase, en_repeat_on, en_key, en_minor, en_idiom, en_meter = 4, en_compound, en_bpm = 58;
volatile uint8_t en_chorus, en_nchorus, en_section = 'I';
volatile uint32_t en_track_no, en_track_seed, en_seed_base = 0x54494E45u, en_track_ms, en_track_len_ms;
volatile uint16_t en_chord_pcs;
volatile uint8_t en_pedal, en_voices;
volatile float en_trem, en_vu_l, en_vu_r;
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

/* --------------------------------------------------------------- piano --- */
/* a tine: two-operator FM at 1:1 (the modulator is the tine's own motion through the pickup, its index the bark,
 * up with the velocity and falling to a floor), a bell partial for the strike, a bloom that settles (the note's first
 * moments louder), a decay by register, a felt damper. Each voice belongs to a mix part */
#define NV 16
#define BLK 256
typedef struct {
    float pc, pb, ic, ib;                        /* the carrier's (and modulator's) phase, the bell's */
    float amp, dec, ex, exd;                     /* amplitude and its decay; the bloom and its decay */
    float idx, ifl, idd;                         /* the bark: index, floor, decay */
    float bell, bd;
    float att, atti;
    float env, env_k;                            /* the damper: env falls by env_k once it is down */
    float gl, gr;
    int32_t gate;                                /* samples the key is held; < 0 held by the player; 0 up */
    uint32_t log, age;
    uint8_t note, on, player, part, damped;
} tv_t;
static tv_t tv[NV];
static uint32_t tv_clock;
static int ped;                                  /* the sustain pedal down */

static void log_off(tv_t *v)
{
    if (en_log_w - v->log <= EN_NLOG && EN_LOG[v->log % EN_NLOG].off == 0u)
        EN_LOG[v->log % EN_NLOG].off = en_now_ms ? en_now_ms : 1u;
}
static void damp(tv_t *v, float k)
{
    v->env_k = k;
    if (!v->damped)
        log_off(v);
    v->damped = 1;
}

static void key_on(int note, float vel, int32_t gate, int player, int part)
{
    tv_t *v = 0;
    int i;
    float f0, bark = pf(P_BARK), lowest = 1e9f, t60, a, lo;
    while (note < 28)
        note += 12;
    while (note > 100)
        note -= 12;
    vel = fm_clampf(vel, 0.02f, 1.0f);
    for (i = 0; i < NV; i++)                     /* the same tine struck again: the old sound let go, quickly */
        if (tv[i].on && tv[i].note == note && !tv[i].damped)
            damp(&tv[i], tau(0.03f));
    for (i = 0; i < NV; i++)                     /* a free voice, else the quietest (released ones first) */
        if (!tv[i].on) {
            v = &tv[i];
            break;
        }
    if (!v)
        for (i = 0; i < NV; i++) {
            float l = tv[i].amp * tv[i].env * (tv[i].gate == 0 ? 0.5f : 1.0f) * (tv[i].player ? 4.0f : 1.0f);
            if (l < lowest) {
                lowest = l;
                v = &tv[i];
            }
        }
    if (v->on && !v->damped)
        log_off(v);
    f0 = mtof((float)note);
    lo = fm_clampf((60.0f - (float)note) / 30.0f, -0.8f, 1.0f);   /* 1 low, 0 middle C, < 0 high */
    v->ic = f0 / EN_SR;
    v->pc = 0.0f;
    v->pb = 0.0f;
    t60 = fm_clampf(9.0f * fm_exp2f(-((float)note - 36.0f) * (1.0f / 18.0f)), 1.1f, 9.0f);
    v->dec = fm_expf(-6.9078f / (t60 * EN_SR));
    a = 0.06f + 0.94f * fm_powf(vel, 1.6f);
    v->amp = a * (1.0f - 0.25f * fm_maxf(-lo, 0.0f));   /* the top a little softer */
    v->ex = 0.35f + 0.5f * vel;                  /* the bloom: the first moments louder */
    v->exd = tau(0.09f + 0.08f * fm_maxf(lo, 0.0f));
    /* the bark: the index, up with velocity and Bark, more in the low register */
    v->idx = (0.025f + 0.07f * bark + vel * vel * (0.05f + 0.30f * bark)) * (1.0f + 0.5f * fm_maxf(lo, 0.0f)) *
             (1.0f - 0.35f * fm_maxf(-lo, 0.0f));
    v->ifl = 0.018f + 0.03f * bark * (0.5f + 0.5f * vel) + 0.03f * fm_maxf(lo, 0.0f);
    v->idd = tau(0.18f + 0.25f * (1.0f - vel));
    {                                            /* the bell: the strike, a few harmonics up */
        int r = note < 48 ? 9 : note < 60 ? 7 : note < 72 ? 5 : note < 84 ? 3 : 2;
        float fb = f0 * (float)r * 1.004f;
        if (fb > 6500.0f)
            fb = f0 * 2.0f;
        v->ib = fb / EN_SR;
        v->bell = pf(P_BELL) * (0.04f + 0.22f * vel) * a;
        v->bd = tau(0.035f + 0.05f * (1.0f - vel));
    }
    v->att = 0.0f;
    v->atti = 1.0f / ((0.0009f + 0.0035f * (1.0f - vel)) * EN_SR);
    v->env = 1.0f;
    v->env_k = 1.0f;
    {
        float p = fm_clampf(((float)note - 62.0f) * (1.0f / 48.0f), -0.3f, 0.3f);   /* low left, high right */
        v->gl = 0.62f * (1.0f - p);
        v->gr = 0.62f * (1.0f + p);
    }
    v->gate = gate;
    v->note = (uint8_t)note;
    v->on = 1;
    v->player = (uint8_t)player;
    v->part = (uint8_t)part;
    v->damped = 0;
    v->age = tv_clock++;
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
static float damp_k(int note) { return tau(fm_clampf(0.05f + 0.07f * (72.0f - (float)note) / 36.0f, 0.04f, 0.13f)); }
static void key_up(tv_t *v)
{
    v->gate = 0;
    if (!ped)
        damp(v, damp_k(v->note));
}
static void key_off_player(int note)
{
    int i;
    for (i = 0; i < NV; i++)
        if (tv[i].on && tv[i].player && tv[i].note == note && tv[i].gate < 0)
            key_up(&tv[i]);
}
static void pedal(int down)
{
    int i;
    if (down == ped)
        return;
    ped = down;
    en_pedal = (uint8_t)down;
    if (down) {
        for (i = 0; i < NV; i++)                 /* those still falling are caught */
            if (tv[i].on && tv[i].damped && tv[i].env > 0.05f)
                tv[i].env_k = 1.0f;
    } else {
        for (i = 0; i < NV; i++)
            if (tv[i].on && tv[i].gate == 0)
                damp(&tv[i], damp_k(tv[i].note));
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
#define NEV 128
enum { E_KEY, E_PEDDN, E_PEDUP, E_CHORD };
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
/* a bar of the form: its chords (the second from its half), its section ('A', 'B') and place in it */
typedef struct {
    ch_t c[2];
    uint8_t kind, bis, slen, ain, closed;
} bar_t;
#define FMAX 64
static bar_t form[FMAX], intro_b[4], tag_b[4];
static struct {
    int idiom, var, minor, rsize;
    int meter, tbar;                             /* beats a bar, ticks a bar */
    float spt;                                   /* samples a tick (at the piece's tempo) */
    int bar, nbars, intro, coda, ended;          /* bars: the coda starts at coda; the piece ends at nbars */
    int flen, nch, body, ntag, nin, waltz, free;
    float drift;
    ch_t fin;                                    /* the last chord */
    /* the bar now */
    ch_t ch[2], next;
    int at2, chorus, solo, bkdn;
    /* the left hand */
    int lh[5], nlh, lbass, antic, qdeg;
    /* the melody */
    int mlo, mhi, mprev, mprev2, mleap, mres;
    int theme_r[4], theme_n[4][5], theme_ok, pent, oct;
    int shape;
    float centre;
    int last_on, last_du, motif_ok, motif_r, motif_n[5];
    /* gospel: the block under the tune */
    int blockify, blk_top;
    uint32_t blk_on;                             /* the eighths where the tune struck (this bar) */
} pc;

static uint16_t ch_pcs(ch_t c)                   /* the chord's notes (tensions too), absolute */
{
    uint16_t m = 0;
    int i;
    for (i = 0; i < CT[c.t].n; i++)
        m |= (uint16_t)(1u << ((en_key + c.root + CT[c.t].ct[i]) % 12));
    return m;
}
static int ch_rootpc(ch_t c) { return (en_key + c.root) % 12; }
static int ch_basspc(ch_t c) { return (en_key + (c.bass >= 0 ? c.bass : c.root)) % 12; }
/* a chord's seven-note scale: its type's, but the tonic minor of an Aeolian vamp keeps the minor sixth */
static const int8_t *ch_sc7(ch_t c)
{
    static const int8_t AEO[8] = {0, 2, 3, 5, 7, 8, 10, 0};
    if (pc.idiom == ID_VAMP && pc.var == 1 && is_minor_t(c.t) && c.root == 0 && CT[c.t].nsc == 7)
        return AEO;
    return CT[c.t].sc;
}
static uint16_t ch_scale(ch_t c)                 /* the line's notes over it (the pentatonic in neo-soul) */
{
    uint16_t m = 0;
    int i, r = ch_rootpc(c);
    if (pc.pent && c.t != T_ALT && c.t != T_DIM7 && c.t != T_HD) {
        static const int8_t PMAJ[5] = {0, 2, 4, 7, 9}, PMIN[5] = {0, 3, 5, 7, 10}, PSUS[5] = {0, 2, 5, 7, 10};
        const int8_t *p = is_minor_t(c.t) ? PMIN : c.t == T_SUS ? PSUS : PMAJ;
        for (i = 0; i < 5; i++)
            m |= (uint16_t)(1u << ((r + p[i]) % 12));
        if (is_dom_t(c.t) && c.t != T_SUS)
            m |= (uint16_t)(1u << ((r + 10) % 12));
        return m;
    }
    for (i = 0; i < CT[c.t].nsc; i++)
        m |= (uint16_t)(1u << ((r + ch_sc7(c)[i]) % 12));
    return m;
}

/* the bar's time: samples from its start to a tick, the bar slowing through (rit) */
static float bar_spt, bar_rit;
static int32_t at_tick(float t) { return (int32_t)((t + bar_rit * t * t / (2.0f * (float)pc.tbar)) * bar_spt); }
static int32_t dur(float from, float len) { return at_tick(from + len) - at_tick(from); }
static int32_t hum(float ms) { return (int32_t)((frand() * 2.0f - 1.0f) * ms * 44.1f * (0.3f + pf(P_RUBATO))); }
static int32_t ms_s(float ms) { return (int32_t)(ms * 44.1f); }

/* the swing: a straight tick to where it is played (eighths in the ballads, sixteenths in neo-soul) */
static float sw(float t)
{
    float s = pf(P_SWING), b, f;
    if (en_compound || s <= 0.0f)
        return t;
    b = (float)((int)(t / 12.0f)) * 12.0f;
    f = t - b;
    if (pc.idiom == ID_NEO) {                    /* the second sixteenth of each eighth, late */
        float e = f >= 6.0f ? 6.0f : 0.0f, g = f - e;
        return g > 2.9f && g < 3.1f ? b + e + 3.0f + 1.4f * s : t;
    }
    if (f > 5.9f && f < 6.1f)
        return b + 6.0f + 2.2f * s;
    if (f > 8.9f && f < 9.1f)
        return b + 9.0f + 1.0f * s;
    if (f > 2.9f && f < 3.1f)
        return b + 3.0f + 0.5f * s;
    return t;
}

/* loudness: lo .. hi by Dynamics, x 0..1 the music's level here */
static float loud(float x)
{
    float d = pf(P_DYN), lo = 0.2f + 0.1f * (1.0f - d), hi = lo + 0.15f + 0.5f * d;
    return fm_clampf(lo + (hi - lo) * x, 0.04f, 1.0f) * (0.94f + 0.12f * frand());
}

static void note_at(float tick, int note, float vel, float len_ticks, int role, int32_t extra)
{
    int32_t a = at_tick(tick) + extra, g = dur(tick, len_ticks);
    ev_t *e;
#ifdef EN_HOST
    if (en_dbg_note)
        en_dbg_note(cur_bar, (int)tick, note, vel, role, (int)len_ticks);
#endif
    if (!(e = sched(E_KEY, a)))
        return;
    e->note = (uint8_t)note;
    e->vel = vel;
    e->gate = g < 600 ? 600 : g;
    e->role = (uint8_t)role;
}
/* swung: an onset and a length in straight ticks */
static void note_sw(float on, int note, float vel, float len, int role, int32_t extra)
{
    float a = sw(on), e = sw(on + len);
    note_at(a, note, vel, fm_maxf(e - a, 1.0f), role, extra);
}
static void chord_at(float tick, ch_t c)
{
    ev_t *e;
    uint16_t m = ch_pcs(c);
#ifdef EN_HOST
    if (en_dbg_chord)
        en_dbg_chord(cur_bar, (int)tick, ch_rootpc(c), c.t, c.bass >= 0 ? ch_basspc(c) : -1, m, ch_scale(c));
#endif
    if (!(e = sched(E_CHORD, at_tick(tick))))
        return;
    e->pcs = m;
    e->root = (int8_t)ch_rootpc(c);
    e->ctype = (int8_t)c.t;
    e->bass = (int8_t)(c.bass >= 0 ? ch_basspc(c) : -1);
}
/* the pedal changed with the harmony: up as the new bass sounds, down again a moment later (legato pedalling) */
static void ped_change(float tick)
{
    int32_t a = at_tick(tick);
    sched(E_PEDUP, a + ms_s(10.0f));
    sched(E_PEDDN, a + ms_s(80.0f + 50.0f * frand()));
}

/* ------------------------------------------------------- the left hand --- */
/* a rootless voicing (A or B, as the chord's type has them) placed to move least from the last; n notes into out */
static int voicing(ch_t c, int lo, int *out)
{
    const ctype_t *t = &CT[c.t];
    int f, o, j, best = 1 << 30, n = t->nv, r = ch_rootpc(c), prevm = 0;
    for (j = 0; j < pc.nlh; j++)
        prevm += pc.lh[j];
    prevm = pc.nlh ? prevm / pc.nlh : lo + 8;
    for (f = 0; f < 2; f++) {
        const int8_t *v = f ? t->vb : t->va;
        int base = r + v[0], d = in_rng(base % 12, lo) - base;
        for (o = 0; o < 2; o++) {
            int tmp[4] = {0, 0, 0, 0}, cost = 0, m = 0, dd = d - 12 * o;
            for (j = 0; j < n; j++)
                tmp[j] = r + v[j] + dd;
            if (tmp[0] < lo - 4)
                continue;
            for (j = 0; j < n; j++) {
                int k, e = 99;
                m += tmp[j];
                for (k = 0; k < pc.nlh; k++)
                    e = iabs(tmp[j] - pc.lh[k]) < e ? iabs(tmp[j] - pc.lh[k]) : e;
                cost += pc.nlh ? e : 0;
            }
            m /= n;
            cost += iabs(m - prevm) / 2 + iabs(m - (lo + 9)) / 2;
            if (tmp[n - 1] > lo + 24)
                cost += 6 * (tmp[n - 1] - lo - 24);
            if (cost < best) {
                best = cost;
                for (j = 0; j < n; j++)
                    out[j] = tmp[j];
            }
        }
    }
    for (j = 0; j < n; j++)
        pc.lh[j] = out[j];
    pc.nlh = n;
    return n;
}
/* the bass note: the root (or the slash's), near the last bass, E1 .. B2 */
static int bass_of(ch_t c)
{
    int b = in_rng(ch_basspc(c), 36), prev = pc.lbass ? pc.lbass : 40;
    if (b - 12 >= 31 && iabs(b - 12 - prev) < iabs(b - prev))
        b -= 12;
    if (b > 45 && b - 12 >= 31)
        b -= 12;
    pc.lbass = b;
    return b;
}
/* a voicing played: rolled up from the bottom (ms between notes) */
static void play_voicing(float tick, const int *v, int n, float vel, float len, int32_t extra, float roll_ms)
{
    int i;
    for (i = 0; i < n; i++)
        note_at(tick, v[i], vel * (0.9f + 0.05f * (float)i), len, R_CHORD,
                extra + ms_s(roll_ms * (float)i * (0.7f + 0.6f * frand())) + hum(4.0f));
}

/* --------------------------------------------------------- the melody --- */
/* a note for this moment: near the last (steps above all, a leap turned back), on the chord's notes where it leans
 * (strong beats, long notes, phrase ends), the chord's scale between, never a semitone above a chord note held long;
 * toward the phrase's contour. end: 1 a chord note, 2 home (a stable note: root, third, fifth, ninth) */
static int mel_pick(ch_t c, int strong, int longn, float target, int end)
{
    float w[40], tot = 0.0f, r;
    int n, k = 0, cand[40], root = ch_rootpc(c);
    uint16_t chord = ch_pcs(c), sc = ch_scale(c) | chord;
    for (n = pc.mlo; n <= pc.mhi && k < 40; n++) {
        int pcl = n % 12, iv = n - pc.mprev, a = iv < 0 ? -iv : iv, in = chord >> pcl & 1u, rel = (pcl - root + 12) % 12;
        int above = !in && (chord >> ((pcl + 11) % 12) & 1u);   /* a semitone over a chord note */
        float x;
        if (!(sc >> pcl & 1u))
            continue;
        x = a == 0 ? 0.3f : a <= 2 ? 3.0f : a <= 4 ? 1.6f : a == 5 ? 0.8f : a == 7 ? 0.5f : a <= 9 && a != 6 ? 0.15f
            : a == 12 ? 0.1f : 0.0f;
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
        else if (above)
            x *= (strong || longn) ? 0.01f : 0.3f;
        else
            x *= strong ? 0.07f : longn ? 0.2f : 1.0f;
        if (end == 1 && !in)
            x = 0.0f;
        if (end == 2)
            x *= rel == 0 ? 2.5f : (rel == 3 || rel == 4) ? 2.2f : rel == 7 ? 1.3f : rel == 2 && in ? 1.6f : in ? 0.3f : 0.0f;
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
    case 1: return 0.8f - 1.5f * pos;                        /* falling */
    default: return -0.6f + 1.4f * fm_sinf(FM_PI * fm_minf(pos * 1.3f, 1.0f)) - 0.3f * pos;   /* rising late */
    }
}

/* a bar's rhythm, by Density: a few notes or more, an ending long */
static int pick_rhy(const rhy_t *R, int nr, int last, float dens)
{
    float w[16], tot = 0.0f, want = 0.9f + 2.6f * dens, r;
    int i;
    for (i = 0; i < nr; i++) {
        float d = (float)R[i].n - want;
        int ln = R[i].du[R[i].n - 1];
        w[i] = fm_expf(-d * d * 0.5f);
        if (last && (ln < 18 || R[i].n > 3))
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
static ch_t bar_ch(float tick) { return (pc.at2 > 0 && tick >= (float)pc.at2) ? pc.ch[1] : pc.ch[0]; }

/* one bar of melody: new (the theme kept in slot bip), or the theme again (refitted), or the theme with a new end.
 * mode 0 new (kept as the theme), 1 replay, 2 replay but a new cadence, 3 new (not kept); end 0, 1 half close,
 * 2 home. The notes are played behind the beat by lag; the octave below doubles them when pc.oct */
static void block_under(int top, ch_t c, int *out);
static void melody_bar(const rhy_t *R, int nr, int bip, int plen, int mode, int end, float x, int32_t lag, float dens)
{
    int ri, i;
    const rhy_t *rh;
    int replay = (mode == 1 || (mode == 2 && bip < plen / 2)) && pc.theme_ok;
    ri = replay ? pc.theme_r[bip & 3] : pick_rhy(R, nr, end != 0, dens);
    if (ri >= nr)
        ri = 0;
    rh = &R[ri];
    if (!replay && mode == 0 && bip < 4)
        pc.theme_r[bip] = ri;
    pc.last_on = -1;
    for (i = 0; i < rh->n; i++) {
        int on = rh->on[i], du = rh->du[i], strong = (pc.tbar == 36 ? on % 36 == 0 : on % 24 == 0) || du >= 24;
        ch_t c = bar_ch((float)on);
        int last = end && i == rh->n - 1, n;
        float pos = ((float)((bip % plen) * pc.tbar + on)) / (float)(plen * pc.tbar);
        float target = pc.centre + 6.0f * contour(pos);
        if (replay) {
            n = pc.theme_n[bip & 3][i];
            if ((strong || du >= 18 || last) && !(ch_pcs(c) >> (n % 12) & 1u)) {
                pc.mprev = n;                    /* refit: the nearest note that fits, near the old */
                pc.mleap = 0;
                pc.mres = 0;
                n = mel_pick(c, 1, 1, (float)n, last ? end : 0);
            } else if (!(ch_scale(c) >> (n % 12) & 1u) && !(ch_pcs(c) >> (n % 12) & 1u)) {
                pc.mprev = n;
                pc.mleap = 0;
                pc.mres = 0;
                n = mel_pick(c, 0, 0, (float)n, 0);
            } else {
                pc.mleap = n - pc.mprev;
                pc.mprev2 = pc.mprev;
                pc.mprev = n;
                pc.mres = 0;
            }
        } else {
            n = mel_pick(c, strong, du >= 18, target, last ? end : 0);
            if (mode == 0 && bip < 4)
                pc.theme_n[bip][i] = n;
        }
        {
            float acc = (on == 0 ? 1.06f : 1.0f) * (du >= 24 ? 1.04f : 0.96f) * (on % 12 == 6 ? 0.92f : 1.0f);
            float v = loud(x) * acc;
            int32_t h = lag + hum(12.0f);
            note_sw((float)on, n, v, (float)du * 1.02f, R_MEL, h);
            if (pc.oct && n - 12 >= 55)
                note_sw((float)on, n - 12, v * 0.72f, (float)du * 1.02f, R_MEL, h + ms_s(4.0f));
            if (pc.blockify) {                   /* gospel: the chord's notes close under it */
                int un[2];
                block_under(n, c, un);
                note_at((float)on, un[0], v * 0.6f, (float)du, R_CHORD, h + ms_s(3.0f));
                note_at((float)on, un[1], v * 0.55f, (float)du, R_CHORD, h + ms_s(5.0f));
                pc.blk_on |= 1u << (on / 4);
                pc.blk_top = n;
            }
        }
        pc.last_on = on;
        pc.last_du = du;
    }
    if (mode == 0 && bip == plen - 1)
        pc.theme_ok = 1;
}

/* a fill: the right hand's little run in the gap at a phrase's end, from tick t0 to t1, toward the next phrase.
 * Curated shapes: an arpeggio up the chord, a scale run down onto a chord note, a turn, a pentatonic gospel run
 * (descending sextuplets) */
static void fill(float t0, float t1, float x, int kind)
{
    ch_t c = bar_ch(t0);
    uint16_t chord = ch_pcs(c), sc = ch_scale(c) | chord;
    int i, n = 0, top = pc.mprev, notes[8];
    float step, v = loud(x) * 0.62f;
    int32_t lag = ms_s(12.0f);
    if (t1 - t0 < 6.0f)
        return;
    switch (kind) {
    case 0: {                                    /* up the chord in triplets, to a chord note near the top */
        int s = top - 10;
        step = 4.0f;
        for (i = s; i <= top + 4 && n < 5; i++)
            if (chord >> (i % 12) & 1u && i >= pc.mlo - 3)
                notes[n++] = i;
        break;
    }
    case 1: {                                    /* down the scale in sixteenths, onto a chord note */
        int s = top + 5;
        step = 3.0f;
        while (!(chord >> (s % 12) & 1u))
            s++;
        for (i = s; i >= top - 7 && n < 6; i--)
            if (sc >> (i % 12) & 1u)
                notes[n++] = i;
        while (n > 2 && !(chord >> (notes[n - 1] % 12) & 1u))
            n--;
        break;
    }
    case 2: {                                    /* a turn round a chord note */
        int m = top;
        while (!(chord >> (m % 12) & 1u))
            m--;
        step = 3.0f;
        notes[n++] = m;
        for (i = m + 1; !(sc >> (i % 12) & 1u); i++)
            ;
        notes[n++] = i;
        notes[n++] = m;
        for (i = m - 1; !(sc >> (i % 12) & 1u); i--)
            ;
        notes[n++] = i;
        notes[n++] = m;
        break;
    }
    default: {                                   /* the gospel run: the pentatonic down in sextuplets */
        static const int8_t PMAJ[5] = {0, 2, 4, 7, 9}, PMIN[5] = {0, 3, 5, 7, 10};
        const int8_t *p = is_minor_t(c.t) ? PMIN : PMAJ;
        int r = ch_rootpc(c), s = top + 7, k;
        step = 2.0f;
        for (i = s; i >= top - 8 && n < 8; i--)
            for (k = 0; k < 5; k++)
                if ((i - r + 120) % 12 == p[k])
                    notes[n++] = i;
        while (n > 3 && !(chord >> (notes[n - 1] % 12) & 1u))
            n--;
        break;
    }
    }
    if (n < 2)
        return;
    while ((float)n * step > t1 - t0 && n > 2)   /* it fits the gap: its start trimmed */
        for (i = 0; i < n - 1; i++)
            notes[i] = notes[i + 1], n -= i == n - 2;
    {
        float t = t1 - (float)n * step;
        for (i = 0; i < n; i++) {
            float tt = t + (float)i * step;
            if (notes[i] < 50 || notes[i] > 96)
                continue;
            note_at(tt, notes[i], v * (i == n - 1 ? 1.1f : 0.85f + 0.1f * (float)(i & 1)), i == n - 1 ? step * 3.0f : step * 1.1f,
                    R_FILL, lag + hum(5.0f));
        }
        pc.mprev = notes[n - 1];
        pc.mprev2 = n > 1 ? notes[n - 2] : pc.mprev;
        pc.mleap = 0;
        pc.mres = 0;
    }
}

/* the phrase's push and pull: a bar's tempo (x the base), and the slowing through its last bar */
static float bar_tempo(int bip, int plen, float *rit)
{
    float r = pf(P_RUBATO), f;
    static const float PUSH[4] = {0.01f, 0.05f, 0.02f, -0.06f};
    f = 1.0f + r * PUSH[(bip * 4 / (plen > 0 ? plen : 4)) & 3] * (pc.free ? 2.5f : 1.0f) + pc.drift;
    *rit = bip == plen - 1 ? r * (pc.free ? 0.3f : 0.12f) : 0.0f;
    return f;
}

/* --------------------------------------------------- the form's bars --- */
/* a bar of the piece: the intro's, the body's (a chorus's bar), the tag's, or the last */
enum { BK_INTRO, BK_BODY, BK_TAG, BK_FINAL };
static const bar_t *bar_at(int b, int *kind)
{
    if (b < pc.intro) {
        *kind = BK_INTRO;
        return &intro_b[b % (pc.nin ? pc.nin : 1)];
    }
    if (b < pc.coda) {
        *kind = BK_BODY;
        return &form[(b - pc.intro) % pc.flen];
    }
    if (b < pc.nbars - 1) {
        *kind = BK_TAG;
        return &tag_b[(b - pc.coda) % pc.ntag];
    }
    *kind = BK_FINAL;
    return 0;
}
static ch_t first_of(int b)                      /* the first chord of bar b (the next one's: what is coming) */
{
    int k;
    const bar_t *f;
    if (b >= pc.nbars)
        return pc.fin;
    if (en_repeat_on && b >= pc.coda)
        b = pc.intro + (b - pc.coda) % pc.flen;
    f = bar_at(b, &k);
    return f ? f->c[0] : pc.fin;
}

/* the intro's and the tag's melody: a long chord note on top, now and then */
static void top_note(float tick, ch_t c, float x, float len)
{
    int n;
    float tgt = (float)(pc.mlo + 5);
    pc.mres = 0;
    pc.mleap = 0;
    n = mel_pick(c, 1, 1, tgt, 1);
    note_at(tick, n, loud(x) * 0.85f, len, R_MEL, ms_s(40.0f) + hum(20.0f));
}

static const rhy_t *rtab(int *nr)              /* the tune's bars: 3/4, 12/8 or 4/4 */
{
    *nr = pc.waltz ? NA(R34) : en_compound ? NA(R128) : NA(R_BAL);
    return pc.waltz ? R34 : en_compound ? R128 : R_BAL;
}

/* ---- the ballad (4/4, the 3/4 waltz, out of time; the gospel 4/4 too): the left hand per chord, the tune per
 * phrase */
static void ballad_lh(float t0, float len, ch_t c, ch_t nxt, float x, int first_in_bar, int kind)
{
    int v[4], n, bass = -1, two = pc.idiom == ID_BALLAD && pc.var == 3, walk = pc.idiom == ID_GOSPEL;
    float vel = loud(x), roll = pc.free || kind == BK_INTRO || kind == BK_FINAL ? 45.0f + 60.0f * pf(P_RUBATO) : 6.0f + 14.0f * pf(P_RUBATO);
    float dens = pf(P_DENSITY);
    int32_t lag = ms_s(6.0f);
    (void)first_in_bar;
    chord_at(t0, c);
    ped_change(t0);
    /* the bass: on the chord, but not always in the plain 4/4 (a rootless hand alone now and then) */
    if (kind != BK_BODY || pc.var != 0 || pc.idiom != ID_BALLAD || len >= 48.0f || trand() < 0.75f)
        bass = bass_of(c);
    if (bass >= 0)
        note_at(t0, bass, vel * 0.66f, len - 1.0f, R_BASS, lag + hum(3.0f));
    if (pc.antic && t0 == 0.0f) {                /* the voicing came early, last bar */
        pc.antic = 0;
    } else {
        n = voicing(c, 50, v);
        if (pc.waltz) {                          /* 3/4: the bass on one, the chord on two and three */
            play_voicing(12.0f, v, n, vel * 0.5f, 10.0f, lag, roll * 0.5f);
            if (dens > 0.35f)
                play_voicing(24.0f, v, n, vel * 0.42f, 10.0f, lag, roll * 0.3f);
        } else if (pc.free || kind != BK_BODY || len < 48.0f) {
            play_voicing(t0, v, n, vel * 0.52f, len - 2.0f, lag + (bass >= 0 ? ms_s(roll) : 0), roll);
        } else {                                 /* a bar's one chord: a comping figure */
            int f = tirand(4);
            if (two || f == 0) {                 /* on the and of one; a short one on the and of three */
                play_voicing(sw(6.0f), v, n, vel * 0.5f, 16.0f, lag, roll * 0.5f);
                if (two || dens > 0.45f)
                    play_voicing(sw(30.0f), v, n, vel * 0.4f, 10.0f, lag, roll * 0.4f);
            } else if (f == 1) {                 /* with the bass, held */
                play_voicing(t0, v, n, vel * 0.52f, 46.0f, lag + ms_s(roll), roll);
            } else if (f == 2) {                 /* on two, held */
                play_voicing(12.0f, v, n, vel * 0.48f, 34.0f, lag, roll);
            } else {                             /* with the bass; again softly on four */
                play_voicing(t0, v, n, vel * 0.52f, 30.0f, lag + ms_s(roll), roll);
                play_voicing(36.0f, v, n, vel * 0.36f, 10.0f, lag, roll * 0.4f);
            }
        }
    }
    /* the two-feel: the bass again on three (the fifth, or a step into the next chord) */
    if (two && len >= 48.0f && bass >= 0 && kind == BK_BODY) {
        int nb = in_rng(ch_basspc(nxt), 36), b3;
        if (nb > 45)
            nb -= 12;
        b3 = nxt.root != c.root && trand() < 0.6f ? (nb > bass ? nb - 1 : nb + 1) : bass + 7 <= 47 ? bass + 7 : bass - 5;
        note_at(24.0f, b3, vel * 0.56f, 22.0f, R_BASS, lag + hum(3.0f));
    }
    /* the gospel walk: into the next chord's bass, a step at a time on the last beat */
    if (walk && bass >= 0 && kind == BK_BODY && len >= 24.0f && dens > 0.3f) {
        int nb = in_rng(ch_basspc(nxt), 36), d;
        if (nb > 45)
            nb -= 12;
        d = nb - bass;
        if (d != 0 && iabs(d) <= 5 && trand() < 0.75f) {
            note_at(t0 + len - 6.0f, nb + (d > 0 ? -1 : 1), vel * 0.5f, 5.0f, R_BASS, lag + hum(3.0f));
            if (iabs(d) >= 3 && len >= 48.0f)
                note_at(t0 + len - 12.0f, nb + (d > 0 ? -2 : 2), vel * 0.5f, 5.0f, R_BASS, lag + hum(3.0f));
        }
    }
}

/* the tune: the phrase's place in its section; the theme in the first A, again (a new end) in the next ones, new
 * in the bridge and in the solo choruses */
static void rh_section(const bar_t *f, float x, const rhy_t *R, int nr, int32_t lag)
{
    int bip = f->bis % 4, ph = f->bis / 4, nph = f->slen / 4, mode, end;
    float dens = pf(P_DENSITY) + (pc.solo ? 0.25f : 0.0f);
    if (bip == 0) {
        pc.shape = f->kind == 'B' ? 0 : ph & 1 ? 1 : tirand(3);
        pc.centre = (float)(pc.mlo + pc.mhi) * 0.5f + (f->kind == 'B' ? 2.0f : -1.0f) + (pc.solo ? 2.0f : 0.0f);
    }
    end = bip == 3 ? (ph == nph - 1 && f->closed ? 2 : 1) : 0;
    if (pc.solo || f->kind == 'B') {
        int keep = pc.theme_ok;
        pc.theme_ok = 0;
        melody_bar(R, nr, bip, 4, 3, end, x, lag, dens);
        pc.theme_ok = keep;
    } else {
        mode = ph & 1 ? 2 : 1;
        if (!pc.theme_ok)
            mode = 0;
        melody_bar(R, nr, bip, 4, mode, end, x, lag, dens);
    }
}

static void ballad_bar(int b, const bar_t *f, int kind)
{
    int last = kind == BK_FINAL, i, nr;
    float x, rit, tb = (float)pc.tbar;
    int32_t lag = ms_s(14.0f + 10.0f * pf(P_RUBATO));
    if (last) {                                  /* the end: the last chord rolled, a high note over it */
        int v[5], n, bs;
        ch_t c = pc.fin;
        pc.ch[0] = c;
        pc.at2 = -1;
        bar_spt = pc.spt * 1.25f;
        bar_rit = 0.0f;
        chord_at(0.0f, c);
        ped_change(0.0f);
        bs = bass_of(c);
        note_at(0.0f, bs, loud(0.4f) * 0.7f, tb * 2.0f, R_BASS, hum(4.0f));
        if (bs - 12 >= 28 && pc.idiom != ID_NEO)
            note_at(0.0f, bs - 12, loud(0.3f) * 0.45f, tb * 2.0f, R_BASS, ms_s(30.0f));
        n = voicing(c, 50, v);
        play_voicing(0.0f, v, n, loud(0.4f) * 0.52f, tb * 2.0f, ms_s(70.0f), 70.0f + 60.0f * pf(P_RUBATO));
        {                                        /* on top: the ninth (or the sharp eleventh, or the fifth) */
            int r = ch_rootpc(c), t9 = in_rng((r + (c.t == T_MAJ9S11 ? 6 : c.t == T_M11 ? 2 : 2)) % 12, 74);
            note_at(4.0f, t9, loud(0.4f) * 0.6f, tb * 2.0f, R_MEL, ms_s(160.0f) + hum(10.0f));
            note_at(4.0f, in_rng((r + 7) % 12, t9 - 11), loud(0.35f) * 0.45f, tb * 2.0f, R_MEL, ms_s(120.0f));
        }
        return;
    }
    pc.ch[0] = f->c[0];
    pc.at2 = f->c[1].t != T_N ? pc.tbar / 2 : -1;
    if (pc.at2 > 0)
        pc.ch[1] = f->c[1];
    pc.next = first_of(b + 1);
    bar_spt = pc.spt / bar_tempo(f->bis % 4, 4, &rit);
    if (kind == BK_INTRO) {                      /* the opening, out of time: slower, the last chord held */
        bar_spt = pc.spt * (1.3f + 0.3f * pf(P_RUBATO));
        rit = b == pc.intro - 1 ? 0.5f + 0.4f * pf(P_RUBATO) : 0.1f;
    } else if (kind == BK_TAG) {
        int k = b - pc.coda;
        rit = k >= pc.ntag ? 0.12f + 0.35f * pf(P_RUBATO) * (float)(k - pc.ntag + 1) / (float)pc.ntag : 0.03f;
    }
    bar_rit = rit;
    x = kind == BK_INTRO ? 0.32f : kind == BK_TAG ? 0.4f : (f->kind == 'B' ? 0.7f : 0.55f) * (pc.solo ? 1.15f : 1.0f) *
                                                             (0.85f + 0.3f * fm_sinf(FM_PI * (float)(f->bis % 4) * 0.33f));
    /* the left hand: each chord; the next one anticipated on the and of four, now and then */
    for (i = 0; i < (pc.at2 > 0 ? 2 : 1); i++) {
        float t0 = i ? (float)pc.at2 : 0.0f, len = pc.at2 > 0 ? (float)pc.at2 : tb;
        ch_t nx = i == 0 && pc.at2 > 0 ? pc.ch[1] : pc.next;
        ballad_lh(t0, len, pc.ch[i], nx, x, i == 0, kind);
    }
    if (kind == BK_BODY && !pc.waltz && !pc.free && pc.next.t != T_N && trand() < 0.18f + 0.3f * pf(P_DENSITY) &&
        (pc.at2 < 0 || pf(P_DENSITY) > 0.5f)) {
        int v[4], n, sv[5], k;
        for (k = 0; k < pc.nlh; k++)
            sv[k] = pc.lh[k];
        n = voicing(pc.next, 50, v);
        play_voicing(sw(42.0f), v, n, loud(x) * 0.46f, 30.0f, ms_s(6.0f), 8.0f);
        pc.antic = 1;
        (void)sv;
    }
    /* the right hand */
    if (kind == BK_INTRO) {
        if (b == pc.intro - 1 || trand() < 0.5f)
            top_note(pc.at2 > 0 ? (float)pc.at2 : 2.0f, pc.at2 > 0 ? pc.ch[1] : pc.ch[0], 0.35f, tb * 0.9f);
        return;
    }
    if (kind == BK_TAG) {                        /* the tag: short answers, then the long last word */
        int k = b - pc.coda;
        pc.shape = 1;
        pc.centre = (float)(pc.mlo + pc.mhi) * 0.5f;
        if (k % 2 == 0 || k == pc.ntag * 2 - 1) {
            int keep = pc.theme_ok;
            pc.theme_ok = 0;
            const rhy_t *R = rtab(&nr);
            melody_bar(R, nr, k % 4, 4, 3, k % 2 ? 1 : 0, x, lag,
                       pf(P_DENSITY) * 0.6f);
            pc.theme_ok = keep;
        }
        return;
    }
    {
        const rhy_t *R = rtab(&nr);
        rh_section(f, x, R, nr, lag);
    }
    /* a fill in the gap at the phrase's end */
    if (f->bis % 4 == 3 && pc.last_on >= 0 && pc.last_on <= (pc.waltz ? 12 : 24) &&
        trand() < 0.3f + 0.5f * pf(P_DENSITY) + (pc.solo ? 0.2f : 0.0f)) {
        float t0 = fm_maxf((float)(pc.last_on + 18), tb - 12.0f);
        fill(t0, tb, x, pc.idiom == ID_GOSPEL ? (trand() < 0.6f ? 3 : 1) : tirand(3));
    }
}

/* ---- neo-soul: the left hand's stabs in sixteenths (a bass note, the voicing, slid into from a semitone above now
 * and then), the right hand's pentatonic phrases behind the beat, octaves later on, gospel runs */
typedef struct {
    uint8_t n, at[5], du[5], k[5];               /* sixteenths; k: 0 the voicing, 1 the bass, 2 the bass's octave */
} npat_t;
static const npat_t NPAT[] = {
    {4, {0, 0, 10, 14}, {6, 5, 2, 2}, {1, 0, 0, 0}},
    {4, {0, 3, 8, 14}, {8, 3, 4, 2}, {1, 0, 0, 2}},
    {3, {0, 0, 10}, {10, 7, 5}, {1, 0, 0}},
    {4, {0, 2, 6, 11}, {5, 4, 2, 5}, {1, 0, 1, 0}},
};
static void neo_stab(float t, ch_t c, const int *v, int n, float vel, float len, int slide)
{
    int i;
    if (slide) {                                 /* a thirty-second early, a semitone up: slid down into it */
        for (i = 0; i < n; i++)
            note_at(t, v[i] + 1, vel * 0.55f, 1.4f, R_CHORD, ms_s(8.0f) + hum(2.0f));
        t += 1.5f;
    }
    (void)c;
    play_voicing(t, v, n, vel, len, ms_s(8.0f), 4.0f);
}
static void neo_bar(int b, const bar_t *f, int kind)
{
    int i, j, nr = NA(R_NEO);
    float x, rit, dens = pf(P_DENSITY), tb = (float)pc.tbar;
    int32_t lag = ms_s(22.0f + 14.0f * pf(P_SWING));
    if (kind == BK_FINAL || kind == BK_INTRO) {
        ballad_bar(b, f, kind);
        return;
    }
    pc.ch[0] = f->c[0];
    pc.at2 = f->c[1].t != T_N ? pc.tbar / 2 : -1;
    if (pc.at2 > 0)
        pc.ch[1] = f->c[1];
    pc.next = first_of(b + 1);
    bar_spt = pc.spt / (1.0f + pc.drift);
    rit = 0.0f;
    if (kind == BK_TAG && b - pc.coda >= pc.ntag)
        rit = 0.1f + 0.3f * pf(P_RUBATO) * (float)(b - pc.coda - pc.ntag + 1) / (float)pc.ntag;
    bar_rit = rit;
    x = kind == BK_TAG ? 0.45f : (f->kind == 'B' ? 0.66f : 0.56f) * (pc.solo ? 1.12f : 1.0f);
    for (j = 0; j < (pc.at2 > 0 ? 2 : 1); j++) {
        ch_t c = pc.ch[j];
        int v[4], n, bs = bass_of(c);
        float t0 = j ? (float)pc.at2 : 0.0f;
        chord_at(t0, c);
        n = voicing(c, 52, v);
        if (pc.at2 > 0) {                        /* two chords: each its bass and a stab, a pickup if busy */
            note_sw(t0, bs, loud(x) * 0.7f, 12.0f, R_BASS, ms_s(4.0f));
            neo_stab(sw(t0), c, v, n, loud(x) * 0.5f, 9.0f, trand() < 0.25f * dens);
            if (dens > 0.45f && trand() < dens)
                neo_stab(sw(t0 + 15.0f), c, v, n, loud(x) * 0.38f, 4.0f, 0);
            continue;
        }
        {
            const npat_t *p = &NPAT[(f->bis + pc.qdeg) % NA(NPAT)];
            for (i = 0; i < p->n; i++) {
                float t = (float)p->at[i] * 3.0f, l = (float)p->du[i] * 3.0f;
                if (p->k[i] == 0)
                    neo_stab(sw(t), c, v, n, loud(x) * (p->at[i] % 4 == 0 ? 0.52f : 0.44f), sw(t + l) - sw(t), p->at[i] == 0 && trand() < 0.3f * dens);
                else if (p->k[i] == 1)
                    note_sw(t, bs, loud(x) * (p->at[i] == 0 ? 0.72f : 0.55f), l, R_BASS, ms_s(4.0f));
                else if (dens > 0.35f)
                    note_sw(t, bs + 12 <= 52 ? bs + 12 : bs, loud(x) * 0.4f, l, R_BASS, ms_s(4.0f));
            }
        }
    }
    if (f->bis % 4 == 3)                         /* the stab figure moves on each phrase */
        pc.qdeg = (pc.qdeg + 1 + tirand(2)) % NA(NPAT);
    /* the right hand */
    if (kind == BK_TAG) {
        int k = b - pc.coda;
        if (k % 2 == 0) {
            int keep = pc.theme_ok;
            pc.shape = 1;
            pc.theme_ok = 0;
            melody_bar(R_NEO, nr, 0, 2, 3, 1, x, lag, dens * 0.6f);
            pc.theme_ok = keep;
        }
        return;
    }
    if (pc.bkdn) {                               /* the breakdown: the left hand alone, a run now and then */
        if (f->bis % 4 == 3 && trand() < 0.5f + 0.4f * dens)
            fill(tb - 12.0f, tb, x, 3);
        return;
    }
    rh_section(f, x, R_NEO, nr, lag);
    if (f->bis % 4 == 3 && pc.last_on >= 0 && pc.last_on <= 24 && trand() < 0.35f + 0.5f * dens)
        fill(fm_maxf((float)(pc.last_on + 15), tb - 12.0f), tb, x, trand() < 0.6f ? 3 : 1);
}

/* ---- gospel in 12/8: the bass in octaves with a walk into the next chord; the tune harmonised as block chords
 * (chord notes under each note), pulsing in triplets */
static void block_under(int top, ch_t c, int *out)   /* two chord notes under the tune's note, close */
{
    uint16_t m = ch_pcs(c);
    int n = 0, i;
    for (i = top - 2; i >= top - 10 && n < 2; i--)
        if ((m >> (i % 12) & 1u) && (n == 0 || out[n - 1] - i >= 2))
            out[n++] = i;
    while (n < 2)
        out[n++] = top - 12;
}
static void gospel_bar(int b, const bar_t *f, int kind)
{
    int j, e, nr = NA(R128), top;
    float x, rit, dens = pf(P_DENSITY);
    uint32_t onm;
    if (kind != BK_BODY) {
        ballad_bar(b, f, kind);
        return;
    }
    pc.ch[0] = f->c[0];
    pc.at2 = f->c[1].t != T_N ? pc.tbar / 2 : -1;
    if (pc.at2 > 0)
        pc.ch[1] = f->c[1];
    pc.next = first_of(b + 1);
    bar_spt = pc.spt / bar_tempo(f->bis % 4, 4, &rit);
    bar_rit = rit;
    x = (f->kind == 'B' ? 0.68f : 0.56f) * (pc.solo ? 1.1f : 1.0f) * (0.9f + 0.2f * (float)(f->bis % 4 == 2));
    /* the left hand */
    for (j = 0; j < (pc.at2 > 0 ? 2 : 1); j++) {
        ch_t c = pc.ch[j], nx = j == 0 && pc.at2 > 0 ? pc.ch[1] : pc.next;
        float t0 = j ? 24.0f : 0.0f, len = pc.at2 > 0 ? 24.0f : 48.0f;
        int bs = bass_of(c), nb, d;
        chord_at(t0, c);
        ped_change(t0);
        note_at(t0, bs, loud(x) * 0.66f, len - 4.0f, R_BASS, hum(3.0f));
        if (bs + 12 <= 55)
            note_at(t0, bs + 12, loud(x) * 0.5f, len - 4.0f, R_BASS, hum(3.0f));
        if (len >= 48.0f && dens > 0.3f)
            note_at(24.0f, bs + 7 <= 47 ? bs + 7 : bs - 5, loud(x) * 0.5f, 20.0f, R_BASS, hum(3.0f));
        nb = in_rng(ch_basspc(nx), 36);
        if (nb > 45)
            nb -= 12;
        d = nb - bs;
        if (d != 0 && iabs(d) <= 4 && dens > 0.35f && trand() < 0.8f)   /* the walk: a step into the next bass */
            note_at(t0 + len - 4.0f, nb + (d > 0 ? -1 : 1), loud(x) * 0.5f, 3.5f, R_BASS, hum(3.0f));
    }
    /* the tune, harmonised: its notes' onsets (eighths) noted for the pulse */
    pc.blk_on = 0u;
    if (!pc.bkdn)
        rh_section(f, x, R128, nr, ms_s(10.0f));
    if (f->bis % 4 == 3 && pc.last_on >= 0 && pc.last_on <= 24 && trand() < 0.45f + 0.4f * dens)
        fill(fm_maxf((float)(pc.last_on + 16), 36.0f), 48.0f, x, 3);
    onm = pc.blk_on;
    /* the pulse: the block again on the eighths between the tune's notes */
    top = pc.blk_top ? pc.blk_top : in_rng((ch_rootpc(pc.ch[0]) + 7) % 12, 67);
    for (e = 0; e < 12; e++) {
        int beat = e % 3 == 0, hit = dens > 0.62f ? 1 : dens > 0.3f ? (e % 3 != 1) : beat, un[2];
        float t = (float)(e * 4);
        ch_t c = bar_ch(t);
        if (onm >> e & 1u || !hit)
            continue;
        if (!(ch_pcs(c) >> (top % 12) & 1u)) {   /* a new chord: the top to its nearest note */
            int d;
            for (d = 1; d < 4; d++)
                if (ch_pcs(c) >> ((top - d) % 12) & 1u) {
                    top -= d;
                    break;
                } else if (ch_pcs(c) >> ((top + d) % 12) & 1u) {
                    top += d;
                    break;
                }
        }
        block_under(top, c, un);
        {
            float v = loud(x) * (beat ? 0.4f : 0.3f);
            note_at(t, top, v, 3.6f, R_MEL, ms_s(10.0f) + hum(3.0f));
            note_at(t, un[0], v * 0.9f, 3.6f, R_CHORD, ms_s(10.0f) + hum(3.0f));
            note_at(t, un[1], v * 0.85f, 3.6f, R_CHORD, ms_s(10.0f) + hum(3.0f));
        }
    }
    pc.blk_top = top;
}

/* ---- the vamp: the bass held under it; quartal chords planed up and down the mode; a motif, its answer, a breath */
typedef struct {
    uint8_t n, at[4], du[4];
    int8_t d[4];
} vq_t;
static const vq_t VQ[] = {
    {3, {0, 18, 24}, {16, 6, 22}, {0, 1, 0}}, {3, {6, 30, 36}, {22, 6, 10}, {0, -1, 0}}, {1, {0}, {46}, {0}},
    {4, {0, 12, 24, 36}, {10, 10, 10, 10}, {0, 1, 2, 1}}, {2, {0, 30}, {28, 16}, {0, 1}},
};
static int quartal(ch_t c, int deg, int *out)    /* fourths up the chord's mode from step deg (and a third) */
{
    const int8_t *sc = CT[c.t].nsc == 7 ? ch_sc7(c) : CT[T_DOM9].sc;
    static const int8_t STK[4] = {0, 3, 6, 8};
    int k = (is_minor_t(c.t) ? 3 : 1) + deg, j, r = ch_rootpc(c), d;
    while (k < 0)
        k += 7;
    for (j = 0; j < 4; j++) {
        int idx = k + STK[j];
        out[j] = r + sc[idx % 7] + 12 * (idx / 7);
    }
    d = in_rng(out[0] % 12, 50) - out[0];
    for (j = 0; j < 4; j++)
        out[j] += d;
    return 4;
}
static void vamp_bar(int b, const bar_t *f, int kind)
{
    int i, j, nr = NA(R_BAL);
    float x, rit, dens = pf(P_DENSITY);
    int32_t lag = ms_s(12.0f);
    if (kind == BK_FINAL || kind == BK_INTRO) {
        if (kind == BK_INTRO) {                  /* the opening: the bass and the left hand alone, settling in */
            pc.ch[0] = f->c[0];
            pc.at2 = -1;
            bar_spt = pc.spt * 1.1f;
            bar_rit = b == pc.intro - 1 ? 0.2f : 0.0f;
            chord_at(0.0f, pc.ch[0]);
            if (b == 0)
                note_at(0.0f, bass_of(pc.ch[0]), loud(0.4f) * 0.7f, 96.0f, R_BASS, hum(3.0f));
            {
                int v[4], n = quartal(pc.ch[0], b & 1, v);
                play_voicing(0.0f, v, n, loud(0.35f) * 0.5f, 40.0f, ms_s(20.0f), 30.0f);
            }
            return;
        }
        ballad_bar(b, f, kind);
        return;
    }
    pc.ch[0] = f->c[0];
    pc.at2 = f->c[1].t != T_N ? pc.tbar / 2 : -1;
    if (pc.at2 > 0)
        pc.ch[1] = f->c[1];
    pc.next = first_of(b + 1);
    bar_spt = pc.spt / (1.0f + pc.drift + 0.02f * pf(P_RUBATO) * fm_sinf(FM_PI * (float)(f->bis % 4) * 0.5f));
    rit = 0.0f;
    if (kind == BK_TAG && b - pc.coda >= pc.ntag)
        rit = 0.1f + 0.3f * pf(P_RUBATO) * (float)(b - pc.coda - pc.ntag + 1) / (float)pc.ntag;
    bar_rit = rit;
    x = kind == BK_TAG ? 0.45f : (f->kind == 'B' ? 0.64f : 0.54f) * (pc.solo ? 1.1f : 1.0f);
    for (j = 0; j < (pc.at2 > 0 ? 2 : 1); j++) {
        ch_t c = pc.ch[j];
        float t0 = j ? 24.0f : 0.0f;
        int prev_same = b > 0 && j == 0 && f->bis % 2 == 1 && f->c[0].root == form[(b - pc.intro + pc.flen - 1) % pc.flen].c[0].root &&
                        form[(b - pc.intro + pc.flen - 1) % pc.flen].c[1].t == T_N && kind == BK_BODY;
        chord_at(t0, c);
        if (!prev_same) {                        /* the pedal tone: two bars where the chord stays */
            int bs = bass_of(c), hold = pc.at2 < 0 && pc.next.root == c.root && pc.next.t == c.t;
            note_at(t0, bs, loud(x) * 0.72f, hold ? 94.0f : (pc.at2 > 0 ? 22.0f : 46.0f), R_BASS, hum(3.0f));
        } else if (dens > 0.4f) {
            note_at(24.0f, pc.lbass + 7 <= 47 ? pc.lbass + 7 : pc.lbass - 5, loud(x) * 0.5f, 20.0f, R_BASS, hum(3.0f));
        }
        if (pc.at2 > 0) {
            int v[4], n = quartal(c, 0, v);
            play_voicing(t0 + (j ? sw(6.0f) - 6.0f : 0.0f), v, n, loud(x) * 0.46f, 20.0f, ms_s(6.0f), 5.0f);
            continue;
        }
        {
            const vq_t *p = &VQ[(f->bis / 2 + pc.qdeg) % NA(VQ)];
            for (i = 0; i < p->n; i++) {
                int v[4], n = quartal(c, p->d[i], v);
                play_voicing(sw((float)p->at[i]), v, n, loud(x) * (p->at[i] % 12 == 0 ? 0.48f : 0.4f),
                             sw((float)(p->at[i] + p->du[i])) - sw((float)p->at[i]), ms_s(6.0f), 5.0f);
            }
        }
    }
    if (f->bis % 4 == 3)
        pc.qdeg = (pc.qdeg + 1 + tirand(2)) % NA(VQ);
    /* the right hand: bars one and two the motif and its answer, three sometimes more, four a breath */
    if (kind == BK_TAG) {
        if ((b - pc.coda) % 2 == 0) {
            int keep = pc.theme_ok;
            pc.shape = 1;
            pc.theme_ok = 0;
            melody_bar(R_BAL, nr, 0, 2, 3, 1, x, lag, dens * 0.6f);
            pc.theme_ok = keep;
        }
        return;
    }
    if (pc.bkdn)
        return;
    if (f->bis % 4 < 3) {
        if (f->bis % 4 == 2 && trand() > 0.25f + 0.6f * dens)
            return;
        rh_section(f, x, R_BAL, nr, lag);
    } else if (trand() < 0.25f + 0.5f * dens) {
        fill(30.0f, 48.0f, x, tirand(3));
    }
}

/* ----------------------------------------------------------- planning --- */
static int nform;                                /* bars parsed into form[] so far */
static int add_bars(bar_t *dst, int at, int max, const char *s, int kind, int ain, int closed)
{
    ch_t c[2];
    int n = 0;
    while (*s && at + n < max) {
        if (!parse_bar(&s, c))
            continue;
        if (pc.waltz) {                          /* 3/4: a bar of the table is two, a chord each */
            bar_t *d = &dst[at + n];
            d->c[0] = c[0];
            d->c[1] = CH_NONE;
            d->kind = (uint8_t)kind, d->ain = (uint8_t)ain, d->closed = (uint8_t)closed;
            n++;
            if (at + n >= max)
                break;
            d = &dst[at + n];
            d->c[0] = c[1].t != T_N ? c[1] : c[0];
            d->c[1] = CH_NONE;
            d->kind = (uint8_t)kind, d->ain = (uint8_t)ain, d->closed = (uint8_t)closed;
            n++;
        } else {
            bar_t *d = &dst[at + n];
            d->c[0] = c[0];
            d->c[1] = c[1];
            d->kind = (uint8_t)kind, d->ain = (uint8_t)ain, d->closed = (uint8_t)closed;
            n++;
        }
    }
    return n;
}
static void section(const char *s1, const char *s2, int kind, int ain, int closed)
{
    int at = nform, n = add_bars(form, nform, FMAX, s1, kind, ain, closed), i;
    if (s2)
        n += add_bars(form, nform + n, FMAX, s2, kind, ain, closed);
    for (i = 0; i < n; i++) {
        form[at + i].bis = (uint8_t)i;
        form[at + i].slen = (uint8_t)n;
    }
    nform += n;
}
static int small_form(bar_t *dst, const char *s, int max)   /* the intro's or the tag's bars */
{
    int n = add_bars(dst, 0, max, s, 'T', 0, 0), i;
    for (i = 0; i < n; i++) {
        dst[i].bis = (uint8_t)i;
        dst[i].slen = (uint8_t)n;
    }
    return n;
}
static ch_t one_chord(const char *s)
{
    ch_t c[2];
    parse_bar(&s, c);
    return c[0];
}

static void plan(void)
{
    float bar_s = pc.spt * (float)pc.tbar / EN_SR, want;
    int bars, cut;
    want = (float)LEN_MIN[par[P_LENGTH] < 0 ? 0 : par[P_LENGTH] > 4 ? 4 : par[P_LENGTH]] * 60.0f * (0.88f + 0.24f * trand());
    bars = (int)(want / bar_s) - pc.nin - 2 * pc.ntag - 1;
    pc.nch = clampi((bars + pc.flen / 3) / pc.flen, 1, 5);
    cut = pc.idiom == ID_BALLAD || (pc.idiom == ID_GOSPEL && pc.var == 2) ? (pc.waltz ? 4 : 2) : 0;
    pc.intro = pc.nin;
    pc.body = pc.nch * pc.flen - cut;            /* (a ballad's last cadence: the tag's instead) */
    pc.coda = pc.intro + pc.body;
    pc.nbars = pc.coda + 2 * pc.ntag + 1;
    en_nchorus = (uint8_t)pc.nch;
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
    en_track_no++;
    seed = en_track_rand(en_seed_base, en_track_no);
    en_track_seed = seed;
    trng = seed ^ ((uint32_t)style_i * 0x9E3779B1u) ^ 0x5bd1e995u;   /* each style its own tune from the same seed */
    if (!trng)
        trng = 1u;
    __builtin_memset(&pc, 0, sizeof pc);
    nform = 0;
    pc.idiom = s->idiom;
    pc.var = s->var;
    pc.rsize = s->room;
    pc.minor = s->minor == 2 ? trand() < 0.45f : s->minor;
    pc.waltz = pc.idiom == ID_BALLAD && pc.var == 1;
    pc.free = pc.idiom == ID_BALLAD && pc.var == 2;
    pc.meter = pc.waltz ? 3 : 4;
    en_compound = (uint8_t)(pc.idiom == ID_GOSPEL && pc.var < 2);
    en_key = (uint8_t)tirand(12);
    switch (pc.idiom) {
    case ID_BALLAD:
    gospel44:
        if (pc.idiom == ID_GOSPEL) {             /* the gospel ballad in 4/4: its own two sections */
            pc.minor = 0;
            section(GOS[2].a, 0, 'A', 0, 0);
            section(GOS[2].a, 0, 'A', 1, 1);
            section(GOS[2].b, 0, 'B', 0, 0);
            section(GOS[2].a, 0, 'A', 2, 1);
            pc.nin = small_form(intro_b, "IV:maj9 iv:m9 | I:69/V V:9sus", 4);
            pc.ntag = small_form(tag_b, "IV:maj9 iv:m9 | ii:m9 V:9sus", 4);
            pc.fin = one_chord("I:69");
        } else if (!pc.minor) {
            int bo = tirand(NA(BA_BODY)), o = tirand(NA(BA_OPEN)), c1 = tirand(NA(BA_CLOSE)), c2 = tirand(NA(BA_CLOSE));
            if (pc.var == 3 && trand() < 0.6f)   /* the chromatic ones */
                bo = 2, o = 2;
            section(BA_BODY[bo], BA_OPEN[o], 'A', 0, 0);
            section(BA_BODY[bo], BA_CLOSE[c1], 'A', 1, 1);
            section(BA_BRIDGE[tirand(NA(BA_BRIDGE))], 0, 'B', 0, 0);
            section(BA_BODY[bo], BA_CLOSE[c2], 'A', 2, 1);
            pc.nin = small_form(intro_b, "ii:m9 . | V:9sus V:13", 4);
            pc.ntag = small_form(tag_b, BA_OPEN[tirand(2) ? 0 : 2], 4);
            pc.fin = one_chord(tirand(2) ? "I:maj9#11" : "I:69");
        } else {
            int bo = tirand(NA(MA_BODY)), o, c1, c2;
            do
                o = tirand(NA(MA_OPEN));
            while (!(MA_OPEN_OK[bo] >> o & 1u));
            do
                c1 = tirand(NA(MA_CLOSE));
            while (!(MA_CLOSE_OK[bo] >> c1 & 1u));
            do
                c2 = tirand(NA(MA_CLOSE));
            while (!(MA_CLOSE_OK[bo] >> c2 & 1u));
            section(MA_BODY[bo], MA_OPEN[o], 'A', 0, 0);
            section(MA_BODY[bo], MA_CLOSE[c1], 'A', 1, 1);
            section(MA_BRIDGE[0], 0, 'B', 0, 0);
            section(MA_BODY[bo], MA_CLOSE[c2], 'A', 2, 1);
            pc.nin = small_form(intro_b, "ii:m7b5 . | V:7b9 .", 4);
            pc.ntag = small_form(tag_b, "bVI:13 . | V:7b9 .", 4);
            pc.fin = one_chord(tirand(2) ? "i:m69" : "i:mmaj9");
        }
        break;
    case ID_GOSPEL:
        if (pc.var == 2)
            goto gospel44;
        pc.minor = 0;
        section(GOS[pc.var].a, 0, 'A', 0, 0);
        section(GOS[pc.var].a, 0, 'A', 1, 1);
        section(GOS[pc.var].b, 0, 'B', 0, 0);
        section(GOS[pc.var].a, 0, 'A', 2, 1);
        pc.nin = small_form(intro_b, "IV:maj iv:m9 | I:maj/V V:9sus", 4);
        pc.ntag = small_form(tag_b, "IV:maj iv:m9 | ii:m9 V:9sus", 4);
        pc.fin = one_chord("I:69");
        break;
    case ID_NEO: {
        const loop_t *l = &NEO[pc.var % NA(NEO)];
        const char *p = l->a;
        int k;
        pc.minor = l->minor;
        pc.pent = 1;
        section(l->a, 0, 'A', 0, 0);
        section(l->a, 0, 'A', 1, 1);
        section(l->b, 0, 'B', 0, 0);
        section(l->a, 0, 'A', 2, 1);
        for (k = 0; k < 2; k++)                  /* the intro and the tag: the loop's last two bars */
            while (*p && *p++ != '|')
                ;
        pc.nin = small_form(intro_b, p, 4);
        pc.ntag = small_form(tag_b, p, 4);
        pc.fin = one_chord(l->minor ? "i:m11" : "I:maj9");
        break;
    }
    default: {
        const loop_t *l = &VMP[pc.var % NA(VMP)];
        const char *p = l->b;
        int k;
        pc.minor = 1;
        section(l->a, 0, 'A', 0, 0);
        section(l->a, 0, 'A', 1, 1);
        section(l->b, 0, 'B', 0, 0);
        section(l->a, 0, 'A', 2, 1);
        pc.nin = small_form(intro_b, "i:m11 . | i:m11 .", 4);
        for (k = 0; k < 2; k++)
            while (*p && *p++ != '|')
                ;
        pc.ntag = small_form(tag_b, p, 4);
        pc.fin = one_chord(pc.var ? "i:madd9" : "i:m11");
        break;
    }
    }
    pc.flen = nform;
    pc.blockify = en_compound;
    en_minor = (uint8_t)pc.minor;
    en_idiom = (uint8_t)pc.idiom;
    en_meter = (uint8_t)pc.meter;
    pc.tbar = pc.meter * TPB;
    pc.drift = 0.0f;
    tempo_set();
    plan();
    /* the right hand's register */
    pc.mlo = pc.idiom == ID_GOSPEL ? 65 : pc.idiom == ID_NEO ? 63 : 64;
    pc.mhi = pc.mlo + 19;
    pc.mprev = pc.mprev2 = (pc.mlo + pc.mhi) / 2;
    pc.centre = (float)pc.mprev;
    pc.nlh = 0;
    pc.lbass = 0;
    pc.qdeg = tirand(4);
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
    int b = pc.bar, kind;
    const bar_t *f;
    if (en_repeat_on && b >= pc.coda && b < pc.nbars)
        b = pc.intro;                            /* repeat: the body again, no close */
    if (b >= pc.nbars) {
        en_phase = PH_END;
        ring_left = (int)(EN_SR * (5.0f + 3.0f * (float)pc.rsize * 0.01f));
        pc.bar = b;
        return;
    }
    cur_bar = b;
    if (b % 8 == 0)                              /* the tempo wanders a little */
        pc.drift = pf(P_RUBATO) * 0.03f * (trand() * 2.0f - 1.0f);
    f = bar_at(b, &kind);
    en_phase = (uint8_t)(b < pc.intro ? PH_INTRO : b < pc.coda ? PH_BODY : PH_END);
    if (kind == BK_BODY) {
        int last_sec = f->kind == 'A' && f->ain == 2;
        pc.chorus = (b - pc.intro) / pc.flen;
        pc.bkdn = (pc.idiom == ID_NEO || pc.idiom == ID_VAMP) && pc.nch >= 3 && pc.chorus == 1;
        pc.solo = !pc.bkdn && ((pc.chorus > 0 && pc.chorus < pc.nch - 1) || (pc.nch == 2 && pc.chorus == 1 && !last_sec));
        pc.oct = pc.idiom == ID_NEO && pc.nch >= 2 && pc.chorus == pc.nch - 1 && f->kind == 'A';
        en_chorus = (uint8_t)(pc.chorus + 1);
        en_section = f->kind;
    } else {
        pc.solo = pc.bkdn = pc.oct = 0;
        en_chorus = 0;
        en_section = (uint8_t)(kind == BK_INTRO ? 'I' : kind == BK_TAG ? 'T' : 'E');
    }
    switch (pc.idiom) {
    case ID_NEO: neo_bar(b, f, kind); break;
    case ID_GOSPEL:
        if (en_compound)
            gospel_bar(b, f, kind);
        else
            ballad_bar(b, f, kind);
        break;
    case ID_VAMP: vamp_bar(b, f, kind); break;
    default: ballad_bar(b, f, kind); break;
    }
    bar_left += (float)at_tick((float)pc.tbar);
    pc.bar = b + 1;
}

static void quiet(void)
{
    int i;
    for (i = 0; i < NV; i++)
        tv[i].on = 0;
    for (i = 0; i < NEV; i++)
        evq[i].used = 0;
    ev_n = 0;
    pedal(0);
}

static void play_on(int on)
{
    int i;
    if (on && !en_playing) {
        en_playing = 1;
    } else if (!on && en_playing) {              /* resting: nothing new; the keys up, the pedal up */
        en_playing = 0;
        for (i = 0; i < NEV; i++)
            evq[i].used = 0;
        ev_n = 0;
        for (i = 0; i < NV; i++)
            if (tv[i].on && !tv[i].player && tv[i].gate > 0)
                tv[i].gate = 0;
        pedal(0);
        for (i = 0; i < NV; i++)
            if (tv[i].on && !tv[i].player)
                damp(&tv[i], tau(0.2f));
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
                key_on(a, (float)b * (1.0f / 127.0f), -1, 1, 3);
            else
                key_off_player(a);
            break;
        case C_PANIC: quiet(); break;
        }
    }
}

static float bufl[BLK], bufr[BLK];
static float hp_l, hp_r, lev, sp_l, sp_r, hiss_lp, hiss_hp, trem_ph, hum_ph, airg;
static float part_gs[4] = {1.0f, 1.0f, 1.0f, 1.0f}, room_gs = 1.0f;
static float vu_acc_l, vu_acc_r;
static uint32_t vu_n;

static float mix_g(int p) { return par[p] <= 0 ? 0.0f : fm_db2lin((float)(par[p] - EN_MIX_0DB)); }

void en_init(void)
{
    int i;
    float *p = rv_buf;
    for (i = 0; i <= SN; i++)
        SINT[i] = fm_sinf(FM_TWO_PI * (float)i / (float)SN);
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
    }
    room_gs = 1.0f;
    hp_l = hp_r = lev = sp_l = sp_r = hiss_lp = hiss_hp = trem_ph = hum_ph = airg = 0.0f;
    ped = 0;
    en_pedal = 0;
    quiet();
    style_i = 0;
    skipping = 0;
    fade = fade_t = 1.0f;
    gap_left = ring_left = 0;
    en_track_no = 0;
    en_tracks_played = 0;
    en_notes_played = 0;
    en_ch_w = 0;
    new_piece();
    bar_left = EN_SR * 0.3f;
}

/* the piano: each voice into the bus at its part's level (ramped across the block) */
static void render_piano(uint32_t n)
{
    int i, p;
    uint32_t j;
    const float lv = 0.30f;
    float g1[4], tg[4], a = fm_minf((float)n / (0.03f * EN_SR), 1.0f), pk[4] = {0, 0, 0, 0};
    int voices = 0;
    tg[0] = mix_g(P_MEL), tg[1] = mix_g(P_CHORD), tg[2] = mix_g(P_BASS), tg[3] = 1.0f;
    for (p = 0; p < 4; p++) {
        g1[p] = part_gs[p] + (tg[p] - part_gs[p]) * a;
        if (tg[p] == 0.0f && g1[p] < 1e-3f)
            g1[p] = 0.0f;
    }
    for (i = 0; i < NV; i++) {
        tv_t *v = &tv[i];
        float pc0, pb, ic, ib, amp, dec, ex, exd, idx, ifl, idd, bell, bd, att, atti, env, ek, gl, gr, dgl, dgr;
        if (!v->on)
            continue;
        voices++;
        pc0 = v->pc, pb = v->pb, ic = v->ic, ib = v->ib, amp = v->amp, dec = v->dec, ex = v->ex, exd = v->exd;
        idx = v->idx, ifl = v->ifl, idd = v->idd, bell = v->bell, bd = v->bd, att = v->att, atti = v->atti;
        env = v->env, ek = v->env_k;
        gl = v->gl * lv * part_gs[v->part];
        gr = v->gr * lv * part_gs[v->part];
        dgl = (v->gl * lv * g1[v->part] - gl) / (float)n;
        dgr = (v->gr * lv * g1[v->part] - gr) / (float)n;
        if (bell > 1e-4f || att < 1.0f) {        /* the strike: the bell and the attack too */
            for (j = 0; j < n; j++) {
                float s = sn(pc0 + idx * sn(pc0)) * amp * (1.0f + ex) * att + bell * sn(pb);
                s *= env;
                bufl[j] += s * gl;
                bufr[j] += s * gr;
                gl += dgl, gr += dgr;
                pc0 = wrap1(pc0 + ic);
                pb = wrap1(pb + ib);
                amp *= dec;
                ex *= exd;
                idx = ifl + (idx - ifl) * idd;
                bell *= bd;
                att = fm_minf(att + atti, 1.0f);
                env *= ek;
            }
        } else {                                 /* then the tine alone */
            for (j = 0; j < n; j++) {
                float s = sn(pc0 + idx * sn(pc0)) * amp * (1.0f + ex) * env;
                bufl[j] += s * gl;
                bufr[j] += s * gr;
                gl += dgl, gr += dgr;
                pc0 = wrap1(pc0 + ic);
                amp *= dec;
                ex *= exd;
                idx = ifl + (idx - ifl) * idd;
                env *= ek;
            }
            bell = 0.0f;
        }
        v->pc = pc0, v->pb = pb, v->amp = amp, v->ex = ex, v->idx = idx, v->bell = bell, v->att = att, v->env = env;
        {
            float l = amp * (1.0f + ex) * env * g1[v->part];
            if (l > pk[v->part])
                pk[v->part] = l;
        }
        if (v->gate > 0) {                       /* the key's time */
            v->gate -= (int32_t)n;
            if (v->gate <= 0)
                key_up(v);
        }
        if (amp * (1.0f + ex) * env < 2e-4f || (v->damped && env < 1e-3f)) {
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

/* the suitcase: the tremolo (left and right in turn), the drive, the speaker's top end */
static void render_amp(uint32_t n)
{
    uint32_t j;
    float depth = 0.8f * pf(P_TREM), inc = rate_hz(par[P_RATE]) / EN_SR, drv = pf(P_DRIVE), dg = 1.0f + 5.0f * drv;
    float mk = (1.0f + 0.3f * drv) / dg, lpa = onepole(9500.0f - 4500.0f * drv), t = 0.0f;
    for (j = 0; j < n; j++) {
        float l, r;
        t = depth * sn(trem_ph);
        trem_ph = wrap1(trem_ph + inc);
        l = bufl[j] * (1.0f - t);
        r = bufr[j] * (1.0f + t);
        if (drv > 0.005f) {
            l = fm_tanhf(dg * (l + 0.15f * l * l)) * mk;
            r = fm_tanhf(dg * (r + 0.15f * r * r)) * mk;
        }
        sp_l += (l - sp_l) * lpa;
        sp_r += (r - sp_r) * lpa;
        bufl[j] = sp_l;
        bufr[j] = sp_r;
    }
    en_trem = t;
}

/* the room (its level the mix's Room), the amp's hum and hiss with it */
static void render_room(uint32_t n)
{
    uint32_t j;
    float rs = (float)pc.rsize * 0.01f, g = 0.6f + 0.33f * rs, damp = 0.35f, send = 0.4f;
    float tg = mix_g(P_ROOM), r1 = room_gs + (tg - room_gs) * fm_minf((float)n / (0.03f * EN_SR), 1.0f);
    float wet0 = (0.2f + 0.45f * rs) * room_gs, dw = ((0.2f + 0.45f * rs) * r1 - wet0) / (float)n, wet = wet0;
    float hiss = 0.0011f * room_gs * airg, hum = 0.0006f * room_gs * airg, hinc = 60.0f / EN_SR;
    if (tg == 0.0f && r1 < 1e-3f)
        r1 = 0.0f;
    airg += ((en_playing ? 1.0f : 0.0f) - airg) * fm_minf((float)n / (EN_SR * 0.8f), 1.0f);
    for (j = 0; j < n; j++) {
        float in = (bufl[j] + bufr[j]) * 0.5f * send, x[4], sum, yl, yr, nz, h;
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
            rv_lp[i] += (y - rv_lp[i]) * (1.0f - damp);
            rv_d[i][rv_p[i]] = rv_lp[i] + in * (i & 1 ? 0.5f : -0.5f);
            if (++rv_p[i] >= RV_N[i])
                rv_p[i] = 0;
        }
        yl = x[0] + x[2] * 0.6f;
        yr = x[1] + x[3] * 0.6f;
        nz = noise();                            /* the amp's breath: a soft hiss, a faint hum */
        hiss_lp += (nz - hiss_lp) * 0.35f;
        hiss_hp += (hiss_lp - hiss_hp) * 0.04f;
        h = sn(hum_ph);
        hum_ph = wrap1(hum_ph + hinc);
        h = (h + 0.4f * h * fm_fabsf(h)) * hum + (hiss_lp - hiss_hp) * hiss;
        bufl[j] += yl * wet + h;
        bufr[j] += yr * wet + h * 0.9f;
        wet += dw;
    }
    room_gs = r1;
}

static void render_bus(int32_t *out, uint32_t n, float gain)
{
    uint32_t j;
    float hp_a = onepole(30.0f), lv_rel = tau(0.5f), lv_att = 1.0f - tau(0.003f);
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

static void fire(ev_t *e)
{
    static const uint8_t PART[5] = {2, 1, 0, 0, 3};   /* R_BASS R_CHORD R_MEL R_FILL R_PLAYER */
    switch (e->type) {
    case E_KEY: key_on(e->note, e->vel, e->gate, 0, PART[e->role < 5 ? e->role : 0]); break;
    case E_PEDDN: pedal(1); break;
    case E_PEDUP: pedal(0); break;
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
    static const float IG[ID_N] = {1.0f, 1.0f, 1.0f, 1.0f};   /* MASTER, and each idiom's level */
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 2.0f * IG[(unsigned)pc.idiom < ID_N ? pc.idiom : 0];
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
                if (ring_left <= (int)k) {       /* the last chord has rung: the pedal up, the quiet */
                    for (i = 0; i < NV; i++)
                        if (tv[i].on && !tv[i].player) {
                            tv[i].gate = 0;
                            damp(&tv[i], tau(0.4f));
                        }
                    pedal(0);
                    ring_left = 0;
                    en_phase = PH_GAP;
                    gap_left = (int)(EN_SR * 3.0f);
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
        for (j = 0; j < k; j++)
            bufl[j] = bufr[j] = 0.0f;
        render_piano(k);
        render_amp(k);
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
