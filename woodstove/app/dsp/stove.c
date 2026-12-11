/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * WOODSTOVE: ashtonwallen, 2026 */
/* The place (stove.h). One compilation unit, -O2. The command queue and the render's shape are AMB-1's (by way of
 * FELT PIANO and GLASS HARP); the piano voice is FELT PIANO's, trimmed. */
#include "stove.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Tempo", 0, 100, 50}, {"Pause", 0, 100, 50}, {"Door", 0, 100, 50},  {"Player", 0, 2, PL_PIANO},
    {"Fire", 0, 100, 60},  {"Storm", 0, 100, 50}, {"Kettle", 0, 100, 40}, {"Width", 0, 100, 60},
    {"Drift", 0, 100, 50}, {"Tone", 0, 100, 45},  {"Touch", 0, 100, 70},
    {"Fire", 0, 100, EN_MIX0}, {"Music", 0, 100, EN_MIX0}, {"Storm", 0, 100, EN_MIX0}, {"Room", 0, 100, EN_MIX0},
};
const en_param_t *en_param_info(int i) { return (i >= 0 && i < P_NPARAMS) ? &PARAMS[i] : &PARAMS[0]; }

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

/* a mix level: (v / 80)^3, so 80 is 0 dB, 100 about +5.8 dB, 40 -18 dB, 0 off */
float en_mix_gain(int v)
{
    float r = (float)(v < 0 ? 0 : v > 100 ? 100 : v) * (1.0f / (float)EN_MIX0);
    return v == EN_MIX0 ? 1.0f : r * r * r;
}
/* Drift: x0.25 .. x4 the evening's natural pace (a storm over two or three hours, a stove-load in an hour) */
static float drift_rate(int v) { return fm_exp2f((float)(v - 50) * (1.0f / 25.0f)); }
static const char *const PLAYER_NAME[3] = {"Piano", "Guitar", "Both"};
void en_param_text(int i, int v, char *buf)
{
    if (i == P_DRIFT) {                          /* the pace, in percent of nature's */
        uint32_t x = (uint32_t)(drift_rate(v) * 100.0f + 0.5f);
        put_s(put_u(buf, x > 100u ? (x + 5u) / 10u * 10u : x), "%");
    } else if (i == P_PLAYER) {
        put_s(buf, PLAYER_NAME[v < 0 ? 0 : v > 2 ? 2 : v]);
    } else if (i == P_KETTLE && v == 0) {
        put_s(buf, "Never");
    } else if (i == P_TOUCH && v == 0) {
        put_s(buf, "Off");
    } else if (i >= P_MFIRE && i <= P_MROOM) {   /* the mix: in dB */
        float db;
        int d;
        if (v <= 0) {
            put_s(buf, "Off");
            return;
        }
        db = 60.0f * 0.30103f * fm_log2f((float)v * (1.0f / (float)EN_MIX0));
        d = (int)(db < 0.0f ? db - 0.5f : db + 0.5f);
        if (d > 0)
            *buf++ = '+';
        else if (d < 0)
            *buf++ = '-';
        put_s(put_u(buf, (uint32_t)(d < 0 ? -d : d)), " dB");
    } else {
        put_u(buf, (uint32_t)(v < 0 ? 0 : v));
    }
}

/* ----------------------------------------------------------- the tunes --- */
/* The player's repertoire: fourteen short tunes, written out by hand. Each has three phrases: a (four bars, to a
 * half close), e (the two bars that end a' at home instead) and b (four bars of contrast, back to the dominant), and
 * is played a a' b a' (sometimes all twice), then the close echoed softly and a last chord.
 *   melody: degree of the tune's mode 1..7, b or # before it, ' an octave up and , down, then :length in eighths;
 *           * after: a leaning note on a strong beat (allowed off the chord); r:length a rest; | a bar line
 *   chords: roman numerals of the mode, case the third (minor numerals count the natural minor, V the major
 *           dominant), b before for a flattened root; after: o diminished, 7 (a dominant seventh on a capital, a
 *           minor seventh on a small one), M7, s4, s2, a9; /3 /5 the inversion; two in a bar split it (3/4: 4 + 2)
 * tests/host/stove_test.c checks every bar is full and every note on a strong beat or a chord's start is in its
 * chord. */
enum { MT_34, MT_44, MT_68 };
static const uint8_t BAR_E[3] = {6, 8, 6};       /* eighths in a bar */
enum { ID_WALTZ, ID_NOCT, ID_HYMN, ID_LULL, ID_AIR, ID_FOLK, ID_PRELUDE, ID_DANCE, ID_BALLAD, ID_CAROL, ID_SONG,
       ID_LAMENT, ID_N };
static const char *const IDIOM_NAME[ID_N] = {"waltz", "nocturne", "hymn", "lullaby", "air", "folk song", "prelude",
                                             "slow dance", "ballad", "carol", "song", "lament"};
const char *en_idiom_name(int i) { return IDIOM_NAME[(unsigned)i < ID_N ? i : 0]; }
/* the accompaniments (PT_*) a tune may take, by bit */
enum { PT_SATIE, PT_WALTZ, PT_ARP3, PT_HYMN, PT_ARP4, PT_SLOW, PT_ROCK, PT_LILT, PT_N };
#define PB(p) (1u << (p))
#define WHO_P 1u                                 /* suits the piano */
#define WHO_G 2u                                 /* suits the guitar */
typedef struct {
    const char *name;
    uint8_t minor, meter, bpm, idiom, who, pats;
    const char *ma, *ca, *me, *ce, *mb, *cb;
} tune_t;
static const tune_t TUNES[] = {
    {"waltz in the major", 0, MT_34, 76, ID_WALTZ, WHO_P | WHO_G, PB(PT_WALTZ) | PB(PT_ARP3) | PB(PT_SATIE),
     "3:3 4:1 5:2 | 6:4 5:2 | 5:2 3:2 1:2 | 2:6", "I | IV | I | V",
     "5:2 4:2 2:2 | 1:6", "V7 | I",
     "1':3 7:1 6:2 | 6:3 5:1 4:2 | 3:2 5:2 1':2 | 7,:2 1:2 2:2", "vi | ii | I | V"},
    {"nocturne in the minor", 1, MT_44, 60, ID_NOCT, WHO_P | WHO_G, PB(PT_ARP4) | PB(PT_SLOW),
     "5:3 4:1 3:2 2:2 | 3:4 1:2 3:2 | 4:3 3:1 4:2 6:2 | 5:4 2:4", "i | VI | iv | V",
     "6:2 4:2 2:2 #7,:2 | 1:8", "iv V7 | i",
     "5:2 7:2 3':4 | 2':3 1':1 7:4 | 1':3 7:1 6:4 | 5:6 r:2", "III | VII | VI | V"},
    {"hymn", 0, MT_44, 56, ID_HYMN, WHO_P, PB(PT_HYMN) | PB(PT_SLOW),
     "3:2 2:2 1:2 3:2 | 4:2 6:2 1':4 | 5:4 1':2 7:2 | 5:8", "I | IV | I vi | V",
     "6:2 4:2 2:2 7,:2 | 1:8", "IV V | I",
     "1':2 7:2 6:4 | 7:4 5:4 | 6:4 4:4 | 5:4 2:4", "vi | iii | IV ii | V"},
    {"lullaby", 0, MT_68, 50, ID_LULL, WHO_P | WHO_G, PB(PT_ROCK) | PB(PT_LILT),
     "3:2 4:1 5:3 | 6:2 5:1 4:3 | 3:2 1:1 3:2 5:1 | 2:6", "I | IV | I | V",
     "4:2 2:1 7,:3 | 1:6", "V7 | I",
     "1':3 6:3 | 5:3 3:3 | 4:2 6:1 4:2 2:1 | 5,:3 7,:3", "IV | I | ii | V"},
    {"air in the minor", 1, MT_34, 72, ID_AIR, WHO_P | WHO_G, PB(PT_ARP3) | PB(PT_WALTZ),
     "1:2 3:2 5:2 | 4:4 2:2 | 3:4 1:2 | 2:6", "i | VII | VI | V",
     "4:3 3:1 2:2 | 1:6", "iv V | i",
     "3':4 2':2 | 2':2 7:2 5:2 | 6:3 5:1 4:2 | 5:4 r:2", "III | VII | iv | V"},
    {"folk song", 0, MT_44, 72, ID_FOLK, WHO_P | WHO_G, PB(PT_ARP4) | PB(PT_HYMN),
     "1:2 3:2 5:3 6:1 | 6:2 1':2 6:2 4:2 | 5:3 3:1 1:2 3:2 | 2:6 r:2", "I | IV | I | V",
     "5:2 3:2 2:2 7,:2 | 1:6 r:2", "I V | I",
     "1':4 6:2 1':2 | 5:4 3:4 | 4:3 3:1 2:2 4:2 | 5:2 4:2 2:4", "IV | I | ii | V"},
    {"prelude", 1, MT_44, 58, ID_PRELUDE, WHO_G | WHO_P, PB(PT_ARP4) | PB(PT_SLOW),
     "5:6 4:2 | 6:6 5:2 | 5:4 3:4 | 2:8", "i | iv | i | V",
     "6:2 4:2 2:4 | 1:8", "iv V | i",
     "3:4 1:4 | 5:4 7:4 | 1':4 6:4 | 5:6 #7,:2", "VI | III | iv | V"},
    {"waltz in the minor", 1, MT_34, 76, ID_WALTZ, WHO_P | WHO_G, PB(PT_WALTZ) | PB(PT_ARP3),
     "5:3 4:1 3:2 | 3:4 1:2 | 6:3 5:1 4:2 | 5:4 #7,:2", "i | VI | iv | V",
     "6:2 4:2 #7,:2 | 1:6", "iv V | i",
     "3:2 5:2 7:2 | 2':3 1':1 7:2 | 1':4 6:2 | 5:6", "III | VII | VI | V"},
    {"slow dance", 0, MT_34, 66, ID_DANCE, WHO_P | WHO_G, PB(PT_SATIE) | PB(PT_ARP3),
     "r:2 1':2 3':2 | 7:4 5:2 | 6:6 | 7,:2 2:2 5:2", "IVM7 | IM7 | IVM7 | V",
     "6:3 5:1 3:2 | 1:6", "IVM7 | I",
     "4:4 6:2 | 5:4 7:2 | 1':4 3':2 | 2':6", "ii7 | iii7 | vi7 | V"},
    {"nocturne in the major", 0, MT_44, 62, ID_NOCT, WHO_P, PB(PT_ARP4) | PB(PT_SLOW),
     "3:3 4:1 5:4 | 6:3 5:1 3:4 | 4:3 3:1 2:4 | 2:2 7,:2 5,:4", "I | vi | ii | V",
     "4:2 6:2 5:2 4:2 | 3:8", "ii7 V7 | I",
     "1':4 6:4 | 7:4 5:4 | 6:3 5:1 4:4 | 2:4 4:4", "IV | iii | ii | V7"},
    {"ballad", 1, MT_68, 54, ID_BALLAD, WHO_G | WHO_P, PB(PT_ROCK) | PB(PT_LILT),
     "1:2 3:1 5:2 3:1 | 4:2 2:1 7,:3 | 3:2 1:1 6,:3 | 7,:3 2:3", "i | VII | VI | VII",
     "4:2 6:1 4:2 3:1 | 1:6", "iv | i",
     "5:2 7:1 5:2 3:1 | 4:3 2:3 | 3:2 5:1 6:3 | 5:3 #7,:3", "III | VII | VI | V"},
    {"carol", 0, MT_34, 70, ID_CAROL, WHO_P | WHO_G, PB(PT_WALTZ) | PB(PT_SATIE),
     "1:4 3:2 | 2:4 7,:2 | 1:2 3:2 6,:2 | 5,:6", "I | V | vi | V",
     "6:2 4:2 2:2 | 1:6", "IV V | I",
     "4:4 6:2 | 5:4 3:2 | 6:4 4:2 | 5:4 r:2", "IV | I | ii | V"},
    {"song", 0, MT_44, 68, ID_SONG, WHO_P | WHO_G, PB(PT_ARP4) | PB(PT_HYMN),
     "1:2 2:2 3:4 | 5:4 3:4 | 4:2 6:2 1':4 | 7:6 r:2", "I | iii | IV | V",
     "6:2 4:2 2:2 4:2 | 3:2 2:2 1:4", "IV V7 | I",
     "3':3 2':1 1':4 | 7:3 6:1 5:4 | 6:3 5:1 4:4 | 2:4 5:4", "vi | iii | IV | V"},
    {"lament", 1, MT_44, 54, ID_LAMENT, WHO_P | WHO_G, PB(PT_SLOW) | PB(PT_ARP4),
     "5:4 3:4 | 6:4 4:4 | 3:6 1:2 | 2:8", "i | iv | VI | V",
     "1:4 #7,:4 | 1:8", "iv V | i",
     "1':4 6:4 | 7:4 5:4 | 6:4 4:4 | 5:6 r:2", "VI | III | iv | V"},
};
#define NTUNES (int)(sizeof TUNES / sizeof TUNES[0])
int en_ntunes(void) { return NTUNES; }

static const int8_t MODE[2][7] = {{0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 8, 10}};
enum { T_MAJ, T_MIN, T_DIM, T_DOM7, T_MIN7, T_MAJ7, T_SUS4, T_SUS2, T_ADD9, T_NT };
static const int8_t CT_IV[T_NT][4] = {{0, 4, 7, -1}, {0, 3, 7, -1}, {0, 3, 6, -1}, {0, 4, 7, 10}, {0, 3, 7, 10},
                                      {0, 4, 7, 11}, {0, 5, 7, -1}, {0, 2, 7, -1}, {0, 4, 7, 14}};
static const uint8_t CT_Q[T_NT] = {0, 1, 3, 0, 1, 0, 2, 2, 0};   /* the screen's quality */
static const uint8_t CT_X[T_NT] = {0, 0, 0, 1, 1, 2, 0, 0, 3};   /* its extension */

typedef struct {
    int8_t p;                                    /* semitones above the tonic */
    uint8_t at, len, lean;                       /* eighths from the phrase's start; a leaning note */
} mn_t;
typedef struct {
    int8_t root;                                 /* semitones above the tonic */
    uint8_t t, at, inv;                          /* T_*; eighths from the phrase's start; 0 root, 1 third, 2 fifth below */
} cd_t;
#define PH_NN 24
#define PH_NC 8
typedef struct {
    mn_t n[PH_NN];
    cd_t c[PH_NC];
    uint8_t nn, nc, bars, err;
} phr_t;
enum { PH_A, PH_E, PH_B };
static phr_t PH[NTUNES][3];

static int parse_mel(const char *s, int minor, int bar, phr_t *ph)
{
    int pos = 0;
    ph->nn = 0;
    while (*s) {
        int acc = 0, d, oct = 0, len = 0, rest = 0, lean = 0;
        if (*s == ' ') {
            s++;
            continue;
        }
        if (*s == '|') {
            if (pos % bar)
                ph->err |= 1;
            s++;
            continue;
        }
        if (*s == 'r')
            rest = 1, s++;
        else {
            if (*s == 'b')
                acc = -1, s++;
            else if (*s == '#')
                acc = 1, s++;
            d = *s++ - '1';
            if (d < 0 || d > 6)
                return ph->err |= 2;
            for (;; s++)
                if (*s == '\'')
                    oct++;
                else if (*s == ',')
                    oct--;
                else
                    break;
            acc += MODE[minor][d] + 12 * oct;
        }
        if (*s++ != ':')
            return ph->err |= 2;
        while (*s >= '0' && *s <= '9')
            len = len * 10 + (*s++ - '0');
        if (*s == '*')
            lean = 1, s++;
        if (!rest && ph->nn < PH_NN) {
            mn_t *m = &ph->n[ph->nn++];
            m->p = (int8_t)acc;
            m->at = (uint8_t)pos;
            m->len = (uint8_t)len;
            m->lean = (uint8_t)lean;
        }
        pos += len;
    }
    if (pos % bar)
        ph->err |= 1;
    return pos / bar;
}
static int parse_chords(const char *s, int minor, int bar, int split, phr_t *ph)
{
    int b = 0;
    ph->nc = 0;
    while (*s) {
        int k = 0, i;
        const char *e = s;
        while (*e && *e != '|')
            e++;
        while (s < e) {                          /* the bar's chords */
            int acc = 0, v = 0, up, deg, t, inv = 0;
            cd_t *c;
            while (s < e && *s == ' ')
                s++;
            if (s >= e)
                break;
            if (*s == 'b')
                acc = -1, s++;
            else if (*s == '#')
                acc = 1, s++;
            up = *s == 'I' || *s == 'V';
            {                                    /* the numeral */
                int last = 0;
                while (s < e && (*s == 'I' || *s == 'V' || *s == 'i' || *s == 'v')) {
                    int x = (*s == 'I' || *s == 'i') ? 1 : 5;
                    v += x;
                    if (last && last < x)
                        v -= 2 * last;
                    last = x;
                    s++;
                }
            }
            deg = v - 1;
            if (deg < 0 || deg > 6) {
                ph->err |= 4;
                return 0;
            }
            t = up ? T_MAJ : T_MIN;
            for (; s < e && *s != ' '; s++) {
                if (*s == 'o')
                    t = T_DIM;
                else if (*s == 'M' && s[1] == '7')
                    t = T_MAJ7, s++;
                else if (*s == '7')
                    t = up ? T_DOM7 : T_MIN7;
                else if (*s == 's' && s[1] == '4')
                    t = T_SUS4, s++;
                else if (*s == 's' && s[1] == '2')
                    t = T_SUS2, s++;
                else if (*s == 'a' && s[1] == '9')
                    t = T_ADD9, s++;
                else if (*s == '/' && (s[1] == '3' || s[1] == '5'))
                    inv = s[1] == '3' ? 1 : 2, s++;
                else
                    ph->err |= 4;
            }
            if (ph->nc >= PH_NC) {
                ph->err |= 4;
                return 0;
            }
            c = &ph->c[ph->nc++];
            c->root = (int8_t)(MODE[minor][deg] + acc);
            c->t = (uint8_t)t;
            c->inv = (uint8_t)inv;
            c->at = (uint8_t)b;                  /* (placed below, once the bar's count is known) */
            k++;
        }
        for (i = 0; i < k; i++) {                /* one: the bar; two: 4 + 2 in 3/4, halves otherwise */
            cd_t *c = &ph->c[ph->nc - k + i];
            c->at = (uint8_t)(b * bar + (i == 0 ? 0 : split));
        }
        if (!k)
            ph->err |= 4;
        b++;
        s = *e ? e + 1 : e;
    }
    return b;
}
static void tunes_parse(void)
{
    int t, k;
    for (t = 0; t < NTUNES; t++) {
        const tune_t *u = &TUNES[t];
        const char *m[3] = {u->ma, u->me, u->mb}, *c[3] = {u->ca, u->ce, u->cb};
        int bar = BAR_E[u->meter];
        for (k = 0; k < 3; k++) {
            phr_t *ph = &PH[t][k];
            int b1, b2;
            ph->err = 0;
            b1 = parse_mel(m[k], u->minor, bar, ph);
            b2 = parse_chords(c[k], u->minor, bar, u->meter == MT_34 ? 4 : bar / 2, ph);
            if (b1 != b2 || b1 != (k == PH_E ? 2 : 4))
                ph->err |= 8;
            ph->bars = (uint8_t)b2;
        }
    }
}
static __attribute__((unused)) uint16_t cd_pcs(const cd_t *c, int key)   /* its pitch classes, as bits */
{
    int i;
    uint16_t m = 0;
    for (i = 0; i < 4 && CT_IV[c->t][i] >= 0; i++)
        m |= (uint16_t)(1u << ((key + c->root + CT_IV[c->t][i]) % 12));
    return m;
}
static uint16_t mode_pcs(int minor, int key)
{
    int i;
    uint16_t m = 0;
    for (i = 0; i < 7; i++)
        m |= (uint16_t)(1u << ((key + MODE[minor][i]) % 12));
    return m;
}
static const cd_t *cd_at(const phr_t *ph, int pos)   /* the chord sounding at pos (eighths into the phrase) */
{
    int i;
    const cd_t *c = &ph->c[0];
    for (i = 0; i < ph->nc; i++)
        if (ph->c[i].at <= pos)
            c = &ph->c[i];
    return c;
}

/* ---------------------------------------------------------- the presets --- */
/* an evening each: its knobs, the tunes the player reaches for (bit i), the storm's usual height and where in it the
 * evening starts, the wood (how it crackles and hisses), the fire as it is found, the window's light */
enum { WD_OAK, WD_BIRCH, WD_PINE, WD_APPLE };
typedef struct {
    const char *name;
    int8_t v[P_NSTYLE];
    uint16_t tunes;
    uint8_t climate, start, wood, fuel;          /* the storm's height %, where its arc is %, WD_*, the stove % full */
    uint8_t sky;
    const char *place;
} preset_t;
#define TU(i) (1u << (i))
#define TU_ALL 0x3FFFu
static const preset_t PRESETS[EN_NSTYLES] = {
    /*                    Tem Pau Dor Ply Fir Stm Ket Wid Dri Ton */
    {"Damper Down",      {50, 50, 50, PL_PIANO, 60, 50, 40, 60, 50, 45}, TU_ALL, 55, 30, WD_OAK, 70, 0,
     "evening, oak"},
    {"Birch Bark",       {55, 45, 55, PL_GUITAR, 65, 35, 35, 60, 50, 55},
     TU(0) | TU(3) | TU(4) | TU(5) | TU(6) | TU(8) | TU(10) | TU(11) | TU(12), 35, 15, WD_BIRCH, 80, 1,
     "early dark, birch"},
    {"Split Oak",        {45, 55, 45, PL_PIANO, 75, 70, 30, 55, 50, 40},
     TU(2) | TU(9) | TU(11) | TU(12) | TU(13) | TU(1) | TU(5), 75, 45, WD_OAK, 90, 2, "full storm, oak"},
    {"Frost Fern",       {40, 70, 40, PL_PIANO, 40, 30, 20, 65, 40, 35},
     TU(8) | TU(1) | TU(9) | TU(13) | TU(3) | TU(2), 30, 80, WD_OAK, 40, 3, "small hours, easing"},
    {"Tamarack",         {50, 50, 50, PL_GUITAR, 60, 75, 35, 60, 55, 50},
     TU(1) | TU(4) | TU(6) | TU(7) | TU(10) | TU(13), 80, 35, WD_PINE, 70, 4, "wind, larch"},
    {"Kindling Box",     {58, 40, 55, PL_BOTH, 70, 40, 45, 60, 55, 55},
     TU(0) | TU(3) | TU(5) | TU(8) | TU(10) | TU(11) | TU(12), 45, 10, WD_BIRCH, 30, 5, "fire just lit"},
    {"Ash Pan",          {38, 75, 35, PL_PIANO, 25, 25, 15, 60, 45, 35},
     TU(3) | TU(8) | TU(9) | TU(13) | TU(1) | TU(6), 30, 90, WD_OAK, 25, 6, "late, embers"},
    {"Stovepipe Elbow",  {52, 50, 45, PL_GUITAR, 65, 90, 30, 70, 55, 45},
     TU(0) | TU(4) | TU(7) | TU(10) | TU(6) | TU(11), 95, 50, WD_PINE, 75, 7, "blizzard"},
    {"Lamp Wick",        {52, 45, 75, PL_PIANO, 60, 40, 40, 55, 50, 55},
     TU(0) | TU(2) | TU(5) | TU(11) | TU(12) | TU(3) | TU(9), 40, 25, WD_APPLE, 70, 8, "lamplight, apple"},
    {"Woodbox Lid",      {55, 45, 55, PL_BOTH, 60, 55, 75, 60, 50, 50}, TU_ALL, 55, 35, WD_BIRCH, 60, 9,
     "tea time"},
    {"Larch Smoke",      {45, 55, 45, PL_PIANO, 70, 80, 30, 60, 55, 40},
     TU(1) | TU(4) | TU(6) | TU(7) | TU(13) | TU(10), 85, 50, WD_PINE, 80, 10, "storm at its height"},
    {"Mitten Rack",      {42, 60, 50, PL_GUITAR, 55, 30, 40, 55, 45, 45},
     TU(3) | TU(8) | TU(11) | TU(0) | TU(12) | TU(10), 30, 70, WD_APPLE, 55, 11, "bedtime, apple"},
    {"Draught Stopper",  {48, 65, 35, PL_PIANO, 70, 100, 25, 75, 60, 40},
     TU(1) | TU(2) | TU(9) | TU(13) | TU(6) | TU(8), 100, 55, WD_OAK, 85, 12, "whiteout"},
};
/* each evening's level, trimmed so they all sit near each other (dB; measured over 20 minutes by stove_test) */
static const float TRIM_DB[EN_NSTYLES] = {0.0f, 0.6f, -1.2f, 2.4f, -1.0f, 0.0f, 2.8f, -0.8f, 0.6f, 0.0f, -1.1f, 2.2f, -0.3f};
static float g_trim = 1.0f;
static const preset_t *tb(int i) { return &PRESETS[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return tb(i)->name; }
const char *en_style_place(int i) { return tb(i)->place; }
int en_style_sky(int i) { return tb(i)->sky; }
void en_style_recipe(int i, int16_t *par)
{
    int k;
    for (k = 0; k < P_NSTYLE; k++)
        par[k] = tb(i)->v[k];
}
/* the wood: crackle (clusters), pops, sap hiss, how fast it burns */
static const float WD_CRK[4] = {0.8f, 1.5f, 1.15f, 1.0f}, WD_POP[4] = {0.6f, 1.3f, 2.0f, 0.8f};
static const float WD_HISS[4] = {0.5f, 0.8f, 1.6f, 0.9f}, WD_BURN[4] = {0.8f, 1.25f, 1.1f, 0.9f};

uint32_t en_hash(uint32_t base, uint32_t no)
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
enum { C_SET, C_STYLE, C_WORLD, C_PLAY, C_NEXT, C_FF, C_EVENT, C_NOTE, C_PANIC };
#define QN 64u
static uint32_t q[QN];
static volatile uint32_t q_w, q_r;
static const en_world_t *volatile world_in;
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
void en_world_put(const en_world_t *w)
{
    world_in = w;
    BARRIER();
    post(C_WORLD, 0, 0);
}
void en_play(int on) { post(C_PLAY, on, 0); }
void en_next(void) { post(C_NEXT, 0, 0); }
void en_ff(int minutes) { post(C_FF, 0, minutes); }
void en_event(int kind) { post(C_EVENT, kind, 0); }
void en_note(int note, int vel) { post(C_NOTE, note, vel); }
void en_panic(void) { post(C_PANIC, 0, 0); }

/* -------------------------------------------------------------- state --- */
volatile uint8_t en_playing, en_style_i, en_instr, en_key_pc, en_minor, en_idiom, en_chord_pc, en_chord_q, en_chord_x;
volatile uint8_t en_section, en_voices;
volatile float en_fire, en_glow, en_door, en_storm, en_gust, en_kettle, en_music, en_vu_l, en_vu_r;
volatile uint32_t en_spark_ms, en_now_ms, en_last_note_ms, en_notes_played;
volatile en_logn_t EN_LOG[EN_NLOG];
volatile uint32_t en_log_w;
#ifdef EN_HOST
void (*en_dbg_note)(uint32_t ms, int note, float vel, int role, int instr);
void (*en_dbg_chord)(uint32_t ms, int root_pc, uint16_t pcs, uint16_t scale, int section);
void (*en_dbg_event)(uint32_t ms, int kind, const char *what);
#define DBG_EVENT(k, s)                                                                                           \
    do {                                                                                                           \
        if (en_dbg_event)                                                                                          \
            en_dbg_event(en_now_ms, (k), (s));                                                                     \
    } while (0)
static int force_tune = -1, force_instr = -1, force_key = -1;
void en_force_tune(int t, int instr, int key)
{
    force_tune = t;
    force_instr = instr;
    force_key = key;
}
const char *en_tune_name(int t) { return TUNES[(unsigned)t < (unsigned)NTUNES ? t : 0].name; }
#else
#define DBG_EVENT(k, s) ((void)0)
#endif

static int16_t par[P_NPARAMS];
static int style_i;
static en_world_t W;                             /* the world playing (the render's) */
static en_world_t WP;                            /* its copy for the UI */
static volatile uint32_t wp_seq;
static uint32_t rng = 0x9E3779B9u, nr1 = 0x2545F491u, nr2 = 0x1B873593u, nr3 = 0x68E31DA4u, nr4 = 0x3C6EF372u;
static uint32_t ms_rem;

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
static int irand(int n) { return n > 0 ? (int)((xs(&rng) >> 8) % (uint32_t)n) : 0; }
static int wrand(en_world_t *w, int n) { return n > 0 ? (int)((xs(&w->rng) >> 8) % (uint32_t)n) : 0; }
static inline float noise(uint32_t *s) { return (float)(int32_t)xs(s) * (1.0f / 2147483648.0f); }
static float pf(int p) { return (float)par[p] * 0.01f; }
static float exp_wait(float rate) { return -fm_logf(frand() * 0.9999f + 0.0001f) / rate; }

#define SN 1024
static float SINT[SN + 1];
static inline __attribute__((always_inline)) float sn(float ph)    /* ph in turns, 0..1 */
{
    float x = ph * (float)SN;
    int32_t i = (int32_t)x;
    float f = x - (float)i;
    i &= SN - 1;
    return SINT[i] + (SINT[i + 1] - SINT[i]) * f;
}
static inline float wrap1(float p) { return p >= 1.0f ? p - 1.0f : p; }
static inline float mtof(float n) { return 440.0f * fm_exp2f((n - 69.0f) * (1.0f / 12.0f)); }
static inline float tau(float sec) { return fm_expf(-1.0f / (sec * EN_SR)); }
static inline float onepole(float fc) { return 1.0f - fm_expf(-FM_TWO_PI * fc / EN_SR); }
static inline float svf_k(float fc) { return 2.0f * fm_sinf(FM_PI * fc / EN_SR); }

#define BLK 64
static float bufl[BLK], bufr[BLK];               /* the cabin, as heard */
static float mbl[BLK], mbr[BLK];                 /* the music, in its own room */
static float cbin[BLK];                          /* the cabin's reverb, in */
static float g_fire, g_music, g_storm, g_room;   /* the mix, as gains */

/* ---------------------------------------------------- the instrument --- */
/* A note: up to NM partials, each a two-pole resonator ringing down from a sine's start (y = c y1 - r2 y2), FELT
 * PIANO's way. The piano: the lowest two partials doubled a hair apart (the unison's beat and long aftersound), a
 * soft felt rise, a damper's fall. The guitar: six harmonics shaped by where the string is plucked and the finger's
 * flesh, a quick rise, a short pluck of nail noise, shorter rings. */
#define NV 12
#define NM 6
typedef struct {
    float y1[NM], y2[NM], c[NM], r2[NM], lvl[NM], rb[NM];
    float env, env_t, env_k, damp_k, gl, gr;
    int32_t gate;                                /* samples the key is held; < 0 held by a key; 0 up */
    uint32_t age;
    uint8_t nm, note, on, key, damped, instr;
} vc_t;
static vc_t vc[NV];
static uint32_t vc_clock;
static float vb[BLK];
static struct {
    float kamp, kph, kinc, kdec, namp, ndec, nlp, nlp2, na, nb;
} mech;                                          /* the hammer's knock, the nail's click */

static void damp(vc_t *v, float k)
{
    v->env_t = 0.0f;
    v->env_k = k;
    v->damped = 1;
}

static void note_log(int note, float vel, int role)
{
    volatile en_logn_t *l = &EN_LOG[en_log_w % EN_NLOG];
    l->on = en_now_ms ? en_now_ms : 1u;
    l->note = (uint8_t)note;
    l->vel = (uint8_t)fm_clampf(vel * 127.0f, 1.0f, 127.0f);
    l->role = (uint8_t)role;
    BARRIER();
    en_log_w = en_log_w + 1u;
}

static void play_note(int note, float vel, int32_t gate, int instr, int role)
{
    vc_t *v = 0;
    int i, m, nm;
    float f0, t1, fc, a, lowest = 1e9f, tone = pf(P_TONE);
    while (note < (instr == PL_GUITAR ? 40 : 24))
        note += 12;
    while (note > (instr == PL_GUITAR ? 86 : 100))
        note -= 12;
    vel = fm_clampf(vel, 0.02f, 1.0f);
    for (i = 0; i < NV; i++)                     /* the same string again: the old sound let go, quickly */
        if (vc[i].on && vc[i].note == note && !vc[i].damped)
            damp(&vc[i], 1.0f - tau(0.03f));
    for (i = 0; i < NV; i++)
        if (!vc[i].on) {
            v = &vc[i];
            break;
        }
    if (!v)                                      /* the quietest, the released first */
        for (i = 0; i < NV; i++) {
            float l = vc[i].lvl[0] * vc[i].env * (vc[i].gate == 0 ? 0.5f : 1.0f) * (vc[i].key ? 4.0f : 1.0f);
            if (l < lowest) {
                lowest = l;
                v = &vc[i];
            }
        }
    f0 = mtof((float)note);
    a = 0.03f + 0.97f * fm_powf(vel, 1.6f);
    if (instr == PL_PIANO) {
        static const uint8_t PN[NM] = {1, 1, 2, 2, 3, 4};
        float felt = 0.75f - 0.55f * tone, b = fm_clampf(2.5e-4f * fm_exp2f(((float)note - 60.0f) * (1.0f / 14.0f)), 6e-5f, 5e-3f);
        float uni = 0.008f + 0.01f * frand();
        t1 = fm_clampf(15.0f * fm_exp2f(-((float)note - 33.0f) * (1.0f / 17.0f)), 0.9f, 16.0f) * (1.0f - 0.2f * felt);
        fc = fm_maxf((850.0f + 3400.0f * (1.0f - felt)) * (0.4f + 0.6f * vel), f0 * 2.3f);
        nm = note < 60 ? 6 : note < 76 ? 5 : 4;
        for (m = 0; m < nm; m++) {
            int n = PN[m], second = (m == 1 || m == 3);
            float fn = (float)n * f0 * fm_sqrtf(1.0f + b * (float)(n * n)), amp, t60, r, w, s;
            if (second)
                fn *= fm_exp2f(uni * (1.0f / 12.0f));
            if (fn > 9000.0f) {
                nm = m;
                break;
            }
            amp = fm_powf((float)n, -0.7f) / (1.0f + (fn / fc) * (fn / fc));
            if (n == 1)
                amp *= fm_clampf(f0 * (1.0f / 120.0f), 0.35f, 1.0f);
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
            v->lvl[m] = a * amp;
            v->rb[m] = fm_expf(-6.9078f * (float)BLK / (t60 * EN_SR));
        }
        v->env_k = 1.0f - tau(0.0012f + 0.0055f * felt + 0.003f * (1.0f - vel));
        v->damp_k = 1.0f - tau(fm_clampf(0.06f + 0.3f * (72.0f - (float)note) / 36.0f, 0.06f, 0.4f));
        mech.kamp += vel * (0.10f + 0.3f * felt) * 0.4f;   /* the hammer's knock, the key's thud */
        mech.kinc = (70.0f + (float)(note - 21) * 0.6f) / EN_SR;
        mech.kdec = tau(0.035f);
        mech.namp += vel * (0.04f + 0.08f * felt) * 0.4f;
        mech.ndec = tau(0.007f);
        mech.na = onepole(900.0f + 1200.0f * (1.0f - felt));
        mech.nb = onepole(120.0f);
    } else {                                     /* the guitar */
        float beta = 0.11f + 0.08f * frand();    /* where along the string it is plucked */
        t1 = fm_clampf(6.0f * fm_exp2f(-((float)note - 40.0f) * (1.0f / 22.0f)), 1.3f, 6.0f);
        fc = (1300.0f + 2800.0f * tone) * (0.5f + 0.6f * vel);
        nm = note < 55 ? 6 : note < 67 ? 5 : 4;
        for (m = 0; m < nm; m++) {
            int n = m + 1;
            float fn = (float)n * f0 * (1.0f + 0.00012f * (float)(n * n)), amp, t60, r, w, s, sp;
            if (fn > 9000.0f) {
                nm = m;
                break;
            }
            sp = fm_sinf(FM_PI * (float)n * beta);
            amp = fm_fabsf(sp) * fm_powf((float)n, -0.75f) / (1.0f + (fn / fc) * (fn / fc));
            if (n == 1)
                amp *= fm_clampf(f0 * (1.0f / 110.0f), 0.45f, 1.0f) * 1.3f;
            t60 = t1 / (1.0f + 0.5f * (float)(n - 1));
            r = fm_expf(-6.9078f / (t60 * EN_SR));
            w = FM_TWO_PI * fn / EN_SR;
            s = fm_sinf(w * 0.5f);
            v->c[m] = 2.0f * r * (1.0f - 2.0f * s * s);
            v->r2[m] = r * r;
            v->y1[m] = a * amp * fm_sinf(w);
            v->y2[m] = 0.0f;
            v->lvl[m] = a * amp;
            v->rb[m] = fm_expf(-6.9078f * (float)BLK / (t60 * EN_SR));
        }
        v->env_k = 1.0f - tau(0.0006f);
        v->damp_k = 1.0f - tau(0.11f);
        mech.namp += vel * (0.035f + 0.05f * tone);   /* the nail on the string */
        mech.ndec = tau(0.004f);
        mech.na = onepole(2600.0f + 1500.0f * tone);
        mech.nb = onepole(700.0f);
        mech.kamp += vel * 0.02f;
        mech.kinc = 110.0f / EN_SR;
        mech.kdec = tau(0.02f);
    }
    v->nm = (uint8_t)nm;
    v->env = 0.0f;
    v->env_t = 1.0f;
    {
        float p = fm_clampf(((float)note - 62.0f) * (1.0f / 36.0f), -0.75f, 0.75f) * (0.15f + 0.5f * pf(P_WIDTH));
        v->gl = 0.72f * (1.0f - p);
        v->gr = 0.72f * (1.0f + p);
    }
    v->gate = gate;
    v->note = (uint8_t)note;
    v->on = 1;
    v->key = role == R_KEY;
    v->damped = 0;
    v->instr = (uint8_t)instr;
    v->age = vc_clock++;
    note_log(note, vel, role);
    en_notes_played++;
    en_last_note_ms = en_now_ms;
#ifdef EN_HOST
    if (en_dbg_note)
        en_dbg_note(en_now_ms, note, vel, role, instr);
#endif
}
static void key_up(vc_t *v)
{
    v->gate = 0;
    if (!v->damped)
        damp(v, v->damp_k);
}

/* ------------------------------------------------------------ the sequence --- */
#define NEV 64
typedef struct {
    int32_t wait, gate;
    float vel;
    uint8_t type, note, role, instr;             /* type 0 a note, 1 the chord shown changes (note: root pc, role:
                                                    quality, instr: extension) */
} ev_t;
static ev_t evq[NEV];
static int ev_n;
static void sched(int type, int32_t wait, int note, float vel, int32_t gate, int role, int instr)
{
    ev_t *e;
    if (ev_n >= NEV)
        return;
    e = &evq[ev_n++];
    e->type = (uint8_t)type;
    e->wait = wait < 0 ? 0 : wait;
    e->note = (uint8_t)note;
    e->vel = vel;
    e->gate = gate;
    e->role = (uint8_t)role;
    e->instr = (uint8_t)instr;
}

/* the accompaniments: per bar, notes at eighths: 0 the bass, 1..3 the upper voices low to high, 4 the upper voices
 * together (a little rolled), 5 the bass and the upper together; a length of 0 rings to the chord's end (the pedal,
 * the guitarist's fingers left down) */
typedef struct {
    uint8_t n, meter;
    uint8_t at[8];
    int8_t v[8];
    uint8_t len[8];
} pat_t;
static const pat_t PATS[PT_N] = {
    {2, MT_34, {0, 2}, {0, 4}, {0, 0}},                                       /* Satie's: the bass, the chord on two */
    {3, MT_34, {0, 2, 4}, {0, 4, 4}, {0, 2, 2}},                              /* the waltz */
    {6, MT_34, {0, 1, 2, 3, 4, 5}, {0, 1, 2, 3, 2, 1}, {0}},                  /* broken in eighths */
    {2, MT_44, {0, 4}, {5, 5}, {4, 4}},                                       /* the hymn's held chords */
    {8, MT_44, {0, 1, 2, 3, 4, 5, 6, 7}, {0, 1, 2, 3, 2, 1, 2, 1}, {0}},      /* broken in eighths */
    {4, MT_44, {0, 2, 3, 4}, {0, 1, 2, 3}, {0}},                              /* the bass, the chord unrolled slowly */
    {6, MT_68, {0, 1, 2, 3, 4, 5}, {0, 1, 2, 3, 2, 1}, {0}},                  /* rocking */
    {2, MT_68, {0, 3}, {0, 4}, {3, 3}},                                       /* the lilt: the bass, the chord on two */
};
static const uint8_t PAT_P = PB(PT_SATIE) | PB(PT_WALTZ) | PB(PT_ARP3) | PB(PT_HYMN) | PB(PT_ARP4) | PB(PT_SLOW) |
                             PB(PT_ROCK) | PB(PT_LILT);
static const uint8_t PAT_G = PB(PT_WALTZ) | PB(PT_ARP3) | PB(PT_HYMN) | PB(PT_ARP4) | PB(PT_ROCK);

/* ---- the piece: its tune, key, player, accompaniment, the bars in order */
enum { F_INTRO = 1, F_NOMEL = 2, F_SOFT = 4, F_RIT = 8, F_FINAL = 16, F_UP = 32, F_SECOND = 64 };
#define NBARS 48
static struct {
    int on;                                      /* a piece is playing */
    int tune, key, minor, instr, pat, meter, bar_e, tonic;
    float spe;                                   /* samples an eighth */
    int b, nb;
    uint8_t ph[NBARS], k[NBARS], fl[NBARS];
    int32_t left;                                /* samples to the next bar (or, between pieces, to the next) */
    int up[3], nup;                              /* the upper voices as they were left */
    int recent[3];                               /* the last tunes played */
    int since, stay;                             /* pieces on this instrument, how many it stays for (Both) */
    int cur_instr;
} pc;

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static int iabs(int v) { return v < 0 ? -v : v; }
static int in_rng(int pcl, int lo) { return lo + ((pcl - lo) % 12 + 12) % 12; }   /* a pitch class in lo .. lo+11 */

/* the upper voices for a chord: its tones (the root left to the bass in a seventh or add9), each in lo..hi, as near
 * the last voicing as they can be (common tones held, the rest by step), never two on one note */
static int voicing(const cd_t *c, int lo, int hi, int *out)
{
    int pcs[3], n = 0, i, cand[3][3], nc[3], best = 1 << 30, a, b, d;
    const int8_t *iv = CT_IV[c->t];
    int four = iv[3] >= 0;
    for (i = four ? 1 : 0; i < 4 && iv[i] >= 0 && n < 3; i++)
        pcs[n++] = (pc.key + c->root + iv[i]) % 12;
    for (i = 0; i < n; i++) {
        int x = in_rng(pcs[i], lo);
        nc[i] = 0;
        for (; x <= hi && nc[i] < 3; x += 12)
            cand[i][nc[i]++] = x;
        if (!nc[i])
            cand[i][nc[i]++] = x - 12;
    }
    for (a = 0; a < nc[0]; a++)
        for (b = 0; b < (n > 1 ? nc[1] : 1); b++)
            for (d = 0; d < (n > 2 ? nc[2] : 1); d++) {
                int v[3], s[3], k, j, cost = 0;
                v[0] = cand[0][a];
                v[1] = n > 1 ? cand[1][b] : -1;
                v[2] = n > 2 ? cand[2][d] : -1;
                for (k = 0; k < n; k++)
                    s[k] = v[k];
                for (k = 1; k < n; k++)              /* sorted */
                    for (j = k; j > 0 && s[j] < s[j - 1]; j--) {
                        int t = s[j];
                        s[j] = s[j - 1];
                        s[j - 1] = t;
                    }
                for (k = 1; k < n; k++)
                    if (s[k] - s[k - 1] < 2)
                        cost += 1000;
                if (pc.nup == n)
                    for (k = 0; k < n; k++)
                        cost += iabs(s[k] - pc.up[k]);
                else
                    for (k = 0; k < n; k++)
                        cost += iabs(s[k] - (lo + hi) / 2);
                cost += s[n - 1] - s[0];             /* (close rather than spread) */
                if (cost < best) {
                    best = cost;
                    for (k = 0; k < n; k++)
                        out[k] = s[k];
                }
            }
    for (i = 0; i < n; i++)
        pc.up[i] = out[i];
    pc.nup = n;
    return n;
}

static void show_chord(const cd_t *c)
{
    en_chord_pc = (uint8_t)((pc.key + c->root + 12) % 12);
    en_chord_q = CT_Q[c->t];
    en_chord_x = CT_X[c->t];
}

static float tempo_f(void) { return fm_exp2f((pf(P_TEMPO) - 0.5f) * 0.7f); }

static void piece_plan(void)
{
    const preset_t *p = tb(style_i);
    int cands[NTUNES], n = 0, i, t, instr, mode = par[P_PLAYER], ok, k, keys[8], nk = 0;
    const tune_t *u;
    float bpm;
    /* who plays: the piano, the guitar, or each for a few pieces in turn */
    if (mode == PL_BOTH) {
        if (pc.since >= pc.stay || (pc.cur_instr != PL_PIANO && pc.cur_instr != PL_GUITAR)) {
            pc.cur_instr = pc.cur_instr == PL_PIANO ? PL_GUITAR : pc.cur_instr == PL_GUITAR ? PL_PIANO : irand(2);
            pc.since = 0;
            pc.stay = 1 + irand(3);
        }
        instr = pc.cur_instr;
    } else
        instr = mode == PL_GUITAR ? PL_GUITAR : PL_PIANO;
    pc.since++;
    /* what: a tune of the evening's that suits the instrument, not one of the last three */
    for (i = 0; i < NTUNES; i++) {
        if (!(p->tunes >> i & 1u) || !(TUNES[i].who & (instr == PL_GUITAR ? WHO_G : WHO_P)))
            continue;
        ok = 1;
        for (k = 0; k < 3; k++)
            if (pc.recent[k] == i)
                ok = 0;
        if (ok)
            cands[n++] = i;
    }
    if (!n)
        for (i = 0; i < NTUNES; i++)
            if (TUNES[i].who & (instr == PL_GUITAR ? WHO_G : WHO_P) && i != pc.recent[0])
                cands[n++] = i;
    t = cands[irand(n)];
#ifdef EN_HOST
    if (force_tune >= 0) {
        t = force_tune;
        if (force_instr >= 0)
            instr = force_instr;
    }
#endif
    pc.recent[2] = pc.recent[1];
    pc.recent[1] = pc.recent[0];
    pc.recent[0] = t;
    u = &TUNES[t];
    /* the key: one that lies well on the instrument, not the last one */
    {
        static const int8_t KP[2][6] = {{0, 5, 7, 2, 3, 10}, {9, 2, 4, 0, 7, 11}};
        static const int8_t KG[2][6] = {{0, 7, 2, 9, 4, -1}, {4, 9, 2, 11, -1, -1}};
        const int8_t *ks = instr == PL_GUITAR ? KG[u->minor] : KP[u->minor];
        for (i = 0; i < 6; i++)
            if (ks[i] >= 0 && ks[i] != W.last_key)
                keys[nk++] = ks[i];
        pc.key = keys[irand(nk)];
    }
#ifdef EN_HOST
    if (force_key >= 0)
        pc.key = force_key;
#endif
    W.last_key = (uint8_t)pc.key;
    W.last_tune = (uint8_t)t;
    pc.tune = t;
    pc.minor = u->minor;
    pc.instr = instr;
    pc.meter = u->meter;
    pc.bar_e = BAR_E[u->meter];
    pc.tonic = instr == PL_GUITAR ? in_rng(pc.key, 55) : in_rng(pc.key, 59);
    {                                            /* the accompaniment: one the tune takes that the hands can play */
        int pats[PT_N], np = 0;
        uint8_t ok8 = (uint8_t)(u->pats & (instr == PL_GUITAR ? PAT_G : PAT_P));
        if (!ok8)
            ok8 = u->pats;
        for (i = 0; i < PT_N; i++)
            if (ok8 >> i & 1u)
                pats[np++] = i;
        pc.pat = pats[irand(np)];
    }
    bpm = (float)u->bpm * tempo_f() * (0.96f + 0.08f * frand());
    pc.spe = EN_SR * 60.0f / bpm / (u->meter == MT_68 ? 3.0f : 2.0f);
    /* the bars: an intro, a a' b a', sometimes all again (the last a' lifted on the piano), the close echoed, a
     * last chord */
    n = 0;
#define BAR(p_, k_, f_) (pc.ph[n] = (uint8_t)(p_), pc.k[n] = (uint8_t)(k_), pc.fl[n] = (uint8_t)(f_), n++)
    for (i = 0; i < (u->meter == MT_44 ? 1 : 2); i++)
        BAR(PH_A, 0, F_INTRO | F_NOMEL);
    {
        int twice = frand() < 0.35f, r;
        for (r = 0; r <= twice; r++) {
            int f = r ? F_SECOND : 0, lift = r && instr == PL_PIANO && pc.tonic + 12 + 16 <= 90;
            for (k = 0; k < 4; k++)
                BAR(PH_A, k, f);
            for (k = 0; k < 2; k++)
                BAR(PH_A, k, f);
            for (k = 0; k < 2; k++)
                BAR(PH_E, k, f);
            for (k = 0; k < 4; k++)
                BAR(PH_B, k, f);
            for (k = 0; k < 2; k++)
                BAR(PH_A, k, f | (lift ? F_UP : 0));
            for (k = 0; k < 2; k++)
                BAR(PH_E, k, f | (lift ? F_UP : 0));
        }
    }
    BAR(PH_E, 0, F_SOFT | F_RIT);
    BAR(PH_E, 1, F_SOFT | F_RIT);
    BAR(PH_E, 1, F_FINAL);
#undef BAR
    pc.nb = n;
    pc.b = 0;
    pc.nup = 0;
    pc.on = 1;
    pc.left = 0;
    en_instr = (uint8_t)instr;
    en_key_pc = (uint8_t)pc.key;
    en_minor = (uint8_t)u->minor;
    en_idiom = u->idiom;
    W.pieces++;
    DBG_EVENT(EV_PIECE, u->name);
}

static float hum(float ms) { return (frand() * 2.0f - 1.0f) * ms * 44.1f; }

/* a bar: its chords voiced, the accompaniment's notes and the tune's, onto the queue */
static void play_bar(void)
{
    int b = pc.b, f = pc.fl[b], k = pc.k[b], i, j, bar = pc.bar_e;
    const phr_t *ph = &PH[pc.tune][pc.ph[b]];
    const pat_t *pt = &PATS[pc.pat];
    float st = 1.0f, spe, dyn, arch;
    int32_t blen;
    int lo_u, hi_u, lo_b, guitar = pc.instr == PL_GUITAR;
    const cd_t *cs[2];
    int nch = 0, chat[2], up[2][3], nup[2], bass[2];
    int last_of_phrase = (pc.ph[b] == PH_E && k == 1) || (pc.ph[b] != PH_E && k == 3);
    if (f & F_RIT)
        st = (pc.ph[b] == PH_E && k == 1) ? 1.3f : 1.12f;
    else if (last_of_phrase)
        st = 1.06f;
    spe = pc.spe * st;
    blen = (int32_t)(spe * (float)bar);
    lo_u = guitar ? clampi(pc.tonic - 13, 45, 60) : pc.tonic - 14;
    hi_u = guitar ? lo_u + 12 : pc.tonic - 2;
    lo_b = guitar ? clampi(pc.tonic - 26, 40, 52) : pc.tonic - 24;
    en_section = (uint8_t)((f & F_INTRO) ? SEC_INTRO : (f & (F_RIT | F_FINAL)) ? SEC_END :
                           pc.ph[b] == PH_B ? SEC_B : SEC_A);
    dyn = (f & F_INTRO) ? 0.8f : (f & F_SOFT) ? 0.8f : (f & F_FINAL) ? 0.78f : pc.ph[b] == PH_B ? 1.06f : 1.0f;
    if ((f & F_SECOND) && pc.ph[b] == PH_B)
        dyn *= 1.05f;
    arch = pc.ph[b] == PH_E ? (k ? 0.9f : 1.0f) : (k == 0 ? 0.94f : k == 1 ? 1.0f : k == 2 ? 1.05f : 0.95f);
    /* the bar's chords */
    if (f & F_FINAL) {
        static cd_t home;
        home.root = 0;
        home.t = pc.minor ? T_MIN : T_MAJ;
        home.at = 0;
        home.inv = 0;
        cs[0] = &home;
        chat[0] = 0;
        nch = 1;
    } else if (f & F_INTRO) {
        cs[0] = &ph->c[0];
        chat[0] = 0;
        nch = 1;
    } else {
        for (i = 0; i < ph->nc && nch < 2; i++)
            if (ph->c[i].at >= k * bar && ph->c[i].at < (k + 1) * bar) {
                cs[nch] = &ph->c[i];
                chat[nch] = ph->c[i].at - k * bar;
                nch++;
            }
        if (!nch) {
            cs[0] = cd_at(ph, k * bar);
            chat[0] = 0;
            nch = 1;
        }
    }
    for (i = 0; i < nch; i++) {
        int bi = cs[i]->inv == 1 ? CT_IV[cs[i]->t][1] : cs[i]->inv == 2 ? CT_IV[cs[i]->t][2] : 0;
        nup[i] = voicing(cs[i], lo_u, hi_u, up[i]);
        bass[i] = in_rng(pc.key + cs[i]->root + bi, lo_b);
        if (i == 0)
            show_chord(cs[0]);
        else
            sched(1, (int32_t)((float)chat[i] * spe), (pc.key + cs[i]->root + 12) % 12, 0.0f, 0, CT_Q[cs[i]->t],
                  CT_X[cs[i]->t]);
#ifdef EN_HOST
        if (en_dbg_chord)
            en_dbg_chord(en_now_ms + (uint32_t)((float)chat[i] * spe / 44.1f), (pc.key + cs[i]->root + 12) % 12,
                         cd_pcs(cs[i], pc.key), mode_pcs(pc.minor, pc.key), en_section);
#endif
    }
    /* the last chord: rolled up from a low bass, the tune's last note on top, left to ring */
    if (f & F_FINAL) {
        float v = (guitar ? 0.4f : 0.34f) * dyn;
        int32_t g = (int32_t)(EN_SR * 4.5f), t = (int32_t)hum(6.0f) + (int32_t)(0.04f * EN_SR);
        int rollstep = (int)((guitar ? 0.05f : 0.035f) * EN_SR);
        sched(0, t, bass[0] - (guitar || bass[0] - 12 < 28 ? 0 : 12), v * 1.15f, g, R_BASS, pc.instr);
        t += rollstep;
        sched(0, t, bass[0], v, g, R_BASS, pc.instr);
        for (j = 0; j < nup[0]; j++) {
            t += rollstep;
            sched(0, t, up[0][j], v * (0.9f + 0.05f * (float)j), g, R_ACC, pc.instr);
        }
        t += rollstep * 2;
        sched(0, t, pc.tonic, 0.5f * dyn, g, R_MEL, pc.instr);
        pc.left = (int32_t)(EN_SR * 5.0f);
        return;
    }
    /* the accompaniment */
    {
        float vb_ = (guitar ? 0.44f : 0.40f) * dyn, vu = (guitar ? 0.34f : 0.29f) * dyn;
        int has_bass2 = 0;
        for (i = 0; i < pt->n; i++) {
            int at = pt->at[i], c = (nch > 1 && at >= chat[1]) ? 1 : 0, code = pt->v[i], end, nn = 0, notes[4];
            int32_t t0 = (int32_t)((float)at * spe + hum(5.0f)), g;
            float v, roll = guitar ? 0.018f : 0.011f;
            if (nch > 1 && c == 1 && at == chat[1] && (code == 0 || code == 5))
                has_bass2 = 1;
            end = (c == 0 && nch > 1) ? chat[1] : bar;
            g = pt->len[i] ? (int32_t)((float)pt->len[i] * spe * 0.96f) : (int32_t)((float)(end - at) * spe + 0.12f * EN_SR);
            if (code == 0 || code == 5)
                notes[nn++] = bass[c];
            if (code >= 1 && code <= 3 && code <= nup[c])
                notes[nn++] = up[c][code - 1];
            if (code >= 4)
                for (j = 0; j < nup[c]; j++)
                    notes[nn++] = up[c][j];
            for (j = 0; j < nn; j++) {
                int isb = (code == 0 || code == 5) && j == 0;
                v = (isb ? vb_ : vu) * (at == 0 ? 1.08f : 1.0f) * (0.93f + 0.1f * frand());
                if (code >= 4 && !isb)
                    v *= 0.85f;
                sched(0, t0 + (int32_t)((float)j * roll * EN_SR), notes[j], v, g, isb ? R_BASS : R_ACC, pc.instr);
            }
        }
        if (nch > 1 && !has_bass2)               /* a second chord: its bass */
            sched(0, (int32_t)((float)chat[1] * spe + hum(5.0f)), bass[1], vb_ * 0.9f,
                  (int32_t)((float)(bar - chat[1]) * spe + 0.1f * EN_SR), R_BASS, pc.instr);
    }
    /* the tune */
    if (!(f & F_NOMEL)) {
        float vm = (guitar ? 0.6f : 0.56f) * dyn * arch;
        int up_o = (f & F_UP) ? 12 : 0;
        for (i = 0; i < ph->nn; i++) {
            const mn_t *m = &ph->n[i];
            int at = m->at - k * bar, strong;
            float v, gl;
            if (at < 0 || at >= bar)
                continue;
            strong = at == 0 || (pc.meter == MT_44 && at == 4) || (pc.meter == MT_68 && at == 3);
            v = vm * (strong ? 1.06f : 0.95f) * (m->lean ? 1.05f : 1.0f) * (0.95f + 0.08f * frand());
            gl = m->len >= 3 ? 0.97f : 0.85f;
            sched(0, (int32_t)((float)at * spe + hum(6.0f) + 0.006f * EN_SR), pc.tonic + m->p + up_o, v,
                  (int32_t)((float)m->len * spe * gl), R_MEL, pc.instr);
        }
    }
    pc.left = blen;
}

static void piece_end(float gap)
{
    pc.on = 0;
    en_section = SEC_GAP;
    pc.left = (int32_t)(gap * EN_SR);
}
static float pause_s(void)
{
    float p = pf(P_PAUSE), g = (5.0f + 75.0f * p * fm_sqrtf(p)) * (0.6f + 0.9f * frand());
    if (frand() < 0.03f + 0.07f * p)             /* the player gets up a while */
        g += 60.0f + 150.0f * frand();
    return g;
}

static void music(int32_t k)
{
    int i;
    for (i = 0; i < ev_n;) {                     /* the queue */
        ev_t *e = &evq[i];
        e->wait -= k;
        if (e->wait <= 0) {
            if (e->type == 0)
                play_note(e->note, e->vel, e->gate > 0 ? e->gate : 1, e->instr, e->role);
            else {
                en_chord_pc = e->note;
                en_chord_q = e->role;
                en_chord_x = e->instr;
            }
            *e = evq[--ev_n];
            continue;
        }
        i++;
    }
    pc.left -= k;
    if (pc.left > 0)
        return;
    if (!pc.on) {
        piece_plan();
        play_bar();
        return;
    }
    if (++pc.b >= pc.nb) {
        piece_end(pause_s());
        return;
    }
    play_bar();
}

/* ------------------------------------------------------------- the world --- */
void en_world_fresh(int style, en_world_t *w)
{
    const preset_t *t = tb(style);
    int i;
    for (i = 0; i < (int)sizeof *w; i++)
        ((uint8_t *)w)[i] = 0;
    w->magic = EN_WORLD_MAGIC;
    w->style = (uint8_t)style;
    w->rng = en_hash(0x53544F56u, (uint32_t)style);
    w->arc_len = (uint16_t)(110 + wrand(w, 100));
    w->arc_at = (uint16_t)(w->arc_len * t->start / 100);
    w->peak = (uint16_t)(250 + t->climate * 6 + wrand(w, 150));
    if (w->peak > 1000)
        w->peak = 1000;
    w->calm_left = (uint16_t)(20 + wrand(w, 40));
    w->fuel = (uint16_t)(t->fuel * 10);
    w->heat = (uint16_t)(t->fuel * 8);
    w->kettle_left = (uint16_t)(4 + wrand(w, 16));
    w->last_key = 255;
    w->last_tune = 255;
    {                                            /* the storm where its arc is */
        float x = (float)w->arc_at / (float)w->arc_len, s = fm_sinf(FM_PI * x);
        w->storm = (uint16_t)(60.0f + ((float)w->peak - 60.0f) * s * s);
    }
}
int en_world_valid(const en_world_t *w, int style)
{
    if (w->magic != EN_WORLD_MAGIC || w->style != style || w->storm > 1000 || w->peak > 1000 || w->fuel > 1000 ||
        w->heat > 1000 || w->arc_len < 30 || w->arc_at > w->arc_len + 1)
        return 0;
    return 1;
}

static int ff_on;                                /* the world runs silently (en_ff) */
static float stormf, flame, heatf, catch_, arc_frac, burn_acc;
static int32_t sec_left;                         /* samples to the world's next second */
static int sec_n;
static float feed_t = -1.0f;                     /* seconds into someone feeding the fire (-1: no one) */
static float feed_amt;
static float settle_t = -1.0f;
static float kt_t = -1.0f, kt_hold, kt_f;        /* the kettle: seconds in, the whistle's hold, its pitch */

static float flame_target(void)
{
    float f = (float)W.fuel * 0.001f;
    return fm_minf(fm_powf(f, 0.55f) * (0.78f + 0.3f * catch_), 1.0f);
}
static void feed_go(void)
{
    feed_t = 0.0f;
    feed_amt = 330.0f + 520.0f * pf(P_FIRE) + 100.0f * frand();
    W.feeds++;
    DBG_EVENT(EV_FEED, "someone feeds the fire");
}
static void settle_go(void)
{
    settle_t = 0.0f;
    DBG_EVENT(EV_SETTLE, "a log settles");
}
static void kettle_go(void)
{
    int k = (pc.key + (frand() < 0.5f ? 0 : 7)) % 12, n = 79 + ((k - 79) % 12 + 12) % 12;   /* G5 .. F#6 */
    kt_t = 0.0f;
    kt_hold = 6.0f + 6.0f * frand();
    kt_f = mtof((float)n);
    W.kettles++;
    DBG_EVENT(EV_KETTLE, "the kettle");
}
static void new_storm(void)
{
    const preset_t *t = tb(style_i);
    W.arc_len = (uint16_t)(100 + wrand(&W, 120));
    W.arc_at = 0;
    W.peak = (uint16_t)(250 + t->climate * 6 + wrand(&W, 200));
    if (W.peak > 1000)
        W.peak = 1000;
    W.storms++;
    DBG_EVENT(EV_STORM, "a new storm comes in");
}

static void world_minute(void)
{
    float rate = drift_rate(par[P_DRIFT]), fk = pf(P_FIRE);
    W.minutes++;
    arc_frac += rate;
    while (arc_frac >= 1.0f) {                   /* the storm's arc, at the evening's pace */
        arc_frac -= 1.0f;
        if (W.arc_at <= W.arc_len) {
            if (++W.arc_at > W.arc_len)          /* it has passed: a calm before the next */
                W.calm_left = (uint16_t)(20 + wrand(&W, 70));
        } else if (W.calm_left)
            W.calm_left--;
        else
            new_storm();
    }
    /* the stove: the wood burns (faster the hotter), the iron follows the flames */
    burn_acc += (3.0f + 16.0f * flame) * WD_BURN[tb(style_i)->wood] * rate;
    while (burn_acc >= 1.0f && W.fuel) {
        burn_acc -= 1.0f;
        W.fuel--;
    }
    if (burn_acc >= 1.0f)
        burn_acc = 0.0f;
    W.heat = (uint16_t)fm_clampf((float)W.heat + (flame * 1000.0f - (float)W.heat) * fm_minf(0.08f * rate, 1.0f),
                                 0.0f, 1000.0f);
    if (feed_t < 0.0f && (float)W.fuel < 60.0f + 330.0f * fk) {
        if (ff_on) {
            W.fuel = (uint16_t)fm_minf((float)W.fuel + 330.0f + 520.0f * fk, 1000.0f);
            W.feeds++;
            catch_ = 1.0f;
        } else
            feed_go();
    }
    if (!ff_on && settle_t < 0.0f && feed_t < 0.0f &&
        frand() < 0.06f + 0.25f * (1.0f - (float)W.fuel * 0.001f) * flame)
        settle_go();
    if (W.kettle_left)
        W.kettle_left--;
    if (!W.kettle_left) {
        float kk = pf(P_KETTLE);
        W.kettle_left = (uint16_t)((25.0f + (float)wrand(&W, 40)) * fm_exp2f((0.5f - kk) * 2.6f) + 1.0f);
        if (par[P_KETTLE] && !ff_on && kt_t < 0.0f)
            kettle_go();
    }
}

static void world_second(void)
{
    float target, ft;
    if (W.arc_at <= W.arc_len) {                 /* the storm: up its arc and down, at its height near the middle */
        float x = ((float)W.arc_at + arc_frac) / (float)W.arc_len, s = fm_sinf(FM_PI * fm_clampf(x, 0.0f, 1.0f));
        float pk = fm_minf((float)W.peak * 0.001f * (0.35f + 1.3f * pf(P_STORM)), 1.0f);
        target = 0.05f + (pk - 0.05f) * s * s * (0.85f + 0.15f * s);
    } else
        target = 0.03f + 0.03f * pf(P_STORM);
    stormf += (target - stormf) * (1.0f / 90.0f);
    W.storm = (uint16_t)(stormf * 1000.0f);
    en_storm = stormf;
    catch_ *= 0.9979f;                           /* (a new load's crackle: about eight minutes) */
    ft = flame_target();
    flame += (ft - flame) * (ft > flame ? 1.0f / 70.0f : 1.0f / 260.0f);
    heatf += ((float)W.heat * 0.001f - heatf) * 0.05f;
    en_glow = heatf;
    if (++sec_n >= 60) {
        sec_n = 0;
        world_minute();
    }
}

static void world_publish(void)
{
    uint32_t s = wp_seq;
    wp_seq = s + 1u;
    BARRIER();
    WP = W;
    BARRIER();
    wp_seq = s + 2u;
}
int en_world_get(en_world_t *w)
{
    int tries;
    for (tries = 0; tries < 50; tries++) {
        uint32_t s = wp_seq;
        BARRIER();
        if (s & 1u)
            continue;
        *w = *(const en_world_t *)&WP;
        BARRIER();
        if (wp_seq == s)
            return 0;
    }
    return -1;
}

static void world_take(void)                     /* after a new world: its derived state */
{
    rng = en_hash(W.rng ^ 0x5EEDF00Du, W.minutes + 977u * W.pieces);   /* the player's choices: this evening's own */
    stormf = (float)W.storm * 0.001f;
    en_storm = stormf;
    catch_ = W.fuel < 400 ? 0.6f : 0.2f;
    flame = flame_target();
    heatf = (float)W.heat * 0.001f;
    en_glow = heatf;
    arc_frac = burn_acc = 0.0f;
    feed_t = settle_t = kt_t = -1.0f;
    world_publish();
}

/* ------------------------------------------------------------- the grains --- */
/* Tiny sounds by the hundred: each grain a soft envelope (a rise of a fraction of a ms, a fall of a ms or a few) on
 * noise, ringing one of a few resonances. The fire's crackle and the snow on the glass are made of them. Grains
 * blur together; a few louder ones stand out. */
#define NGR 12
#define NRS 3
typedef struct {
    struct {
        float a, up, pk, dec;
        int16_t wait;
        uint8_t k, on;
    } g[NGR];
    float c1[NRS], c2[NRS], ig[NRS], y1[NRS], y2[NRS];
    float ex[NRS][BLK];
} gbank_t;
static gbank_t gb_fire, gb_snow[2];
static void grain(gbank_t *b, float peak, int k, float att_s, float dec_s, int wait)
{
    int i, q = 0;
    float lo = 1e9f;
    for (i = 0; i < NGR; i++) {
        if (!b->g[i].on) {
            q = i;
            break;
        }
        if (b->g[i].pk < lo)
            lo = b->g[i].pk, q = i;
    }
    b->g[q].a = 0.0f;
    b->g[q].pk = peak;
    b->g[q].up = peak / (att_s * EN_SR);
    b->g[q].dec = tau(dec_s);
    b->g[q].k = (uint8_t)k;
    b->g[q].wait = (int16_t)(wait < 0 ? 0 : wait >= BLK ? BLK - 1 : wait);
    b->g[q].on = 1;
}
static void gbank_tune(gbank_t *b, int k, float f, float ring_s)
{
    float rad = tau(ring_s), w = FM_TWO_PI * f / EN_SR;
    b->c1[k] = 2.0f * rad * fm_cosf(w);
    b->c2[k] = rad * rad;
    b->ig[k] = (1.0f - rad) * 2.0f * fm_sinf(w);
}
static int gbank_env(gbank_t *b, int nres, uint32_t n)   /* the grains' envelopes into ex; 0: none sounding */
{
    int i, k, any = 0;
    uint32_t j;
    for (k = 0; k < nres; k++)
        for (j = 0; j < n; j++)
            b->ex[k][j] = 0.0f;
    for (i = 0; i < NGR; i++) {
        float a, pk, up, dc, *e;
        if (!b->g[i].on)
            continue;
        any = 1;
        a = b->g[i].a, pk = b->g[i].pk, up = b->g[i].up, dc = b->g[i].dec;
        e = b->ex[b->g[i].k];
        j = (uint32_t)b->g[i].wait;
        for (; up > 0.0f && j < n; j++) {
            a += up;
            if (a >= pk)
                a = pk, up = 0.0f;
            e[j] += a;
        }
        for (; j < n; j++) {
            a *= dc;
            e[j] += a;
        }
        b->g[i].wait = 0;
        b->g[i].a = a, b->g[i].up = up;
        if (up == 0.0f && a < pk * 0.02f)
            b->g[i].on = 0;
    }
    return any;
}

/* ---- small rung things: a tick of the iron, a log's thud, the latch: a few resonators struck (FELT's way) */
#define NTK 4
static struct {
    float y1[2], y2[2], c[2], r2[2], lvl;
    float gl, gr;
    uint8_t on, nm;
} tk[NTK];
static void ring(float f1, float f2, float amp, float t60, float pan)
{
    int i, m, q = 0;
    float lo = 1e9f;
    for (i = 0; i < NTK; i++) {
        if (!tk[i].on) {
            q = i;
            break;
        }
        if (tk[i].lvl < lo)
            lo = tk[i].lvl, q = i;
    }
    tk[q].nm = f2 > 0.0f ? 2 : 1;
    for (m = 0; m < tk[q].nm; m++) {
        float f = m ? f2 : f1, r = fm_expf(-6.9078f / ((m ? 0.6f : 1.0f) * t60 * EN_SR)), w = FM_TWO_PI * f / EN_SR;
        tk[q].c[m] = 2.0f * r * fm_cosf(w);
        tk[q].r2[m] = r * r;
        tk[q].y1[m] = amp * (m ? 0.5f : 1.0f) * fm_sinf(w);
        tk[q].y2[m] = 0.0f;
    }
    tk[q].lvl = amp;
    tk[q].gl = 1.0f - 0.5f * pan;
    tk[q].gr = 1.0f + 0.5f * pan;
    tk[q].on = 1;
}

/* ---------------------------------------------------------------- render --- */
static void quiet(void)
{
    int i;
    for (i = 0; i < NV; i++)
        vc[i].on = 0;
    for (i = 0; i < NTK; i++)
        tk[i].on = 0;
    ev_n = 0;
    mech.kamp = mech.namp = 0.0f;
}

static void play_on(int on)
{
    int i;
    if (on && !en_playing) {
        en_playing = 1;
        pc.on = 0;
        pc.left = (int32_t)((1.5f + 2.0f * frand()) * EN_SR);   /* a moment of the room first */
    } else if (!on && en_playing) {              /* resting: the player stops; what rings, rings on */
        en_playing = 0;
        ev_n = 0;
        for (i = 0; i < NV; i++)
            if (vc[i].on && !vc[i].key)
                key_up(&vc[i]);
        pc.on = 0;
        en_section = SEC_GAP;
        feed_t = settle_t = kt_t = -1.0f;
    }
}

static void ff(int minutes)
{
    int m, s;
    ff_on = 1;
    for (m = 0; m < minutes; m++)
        for (s = 0; s < 60; s++)
            world_second();
    ff_on = 0;
    rng = en_hash(rng ^ W.rng, W.minutes);
    world_publish();
}

static void gust_go(float s);
static uint8_t key_n[128];
static void key(int note, int vel)
{
    int i;
    note &= 127;
    if (!vel) {
        for (i = 0; i < NV; i++)
            if (vc[i].on && vc[i].key && vc[i].note == key_n[note])
                key_up(&vc[i]);
        return;
    }
    if (par[P_TOUCH] == 0)
        return;
    {                                            /* onto the piece's scale (a note off it: the one below) */
        uint16_t sc = mode_pcs(pc.minor, pc.key);
        int nn = note;
        if (!(sc >> (nn % 12) & 1u))
            nn--;
        key_n[note] = (uint8_t)nn;
        play_note(nn, (0.25f + 0.6f * pf(P_TOUCH)) * (0.5f + 0.5f * (float)vel / 127.0f), -1,
                  pc.instr == PL_GUITAR ? PL_GUITAR : PL_PIANO, R_KEY);
    }
}

static void drain(void)
{
    while (q_r != q_w) {
        uint32_t c = q[q_r % QN];
        int a = (int)(c >> 16 & 0xFFu), b = (int)(int16_t)(c & 0xFFFFu);
        BARRIER();
        q_r++;
        switch (c >> 24) {
        case C_SET:
            if (a < P_NPARAMS) {
                const en_param_t *p = &PARAMS[a];
                par[a] = (int16_t)(b < p->lo ? p->lo : b > p->hi ? p->hi : b);
            }
            break;
        case C_STYLE:
            style_i = a % EN_NSTYLES;
            en_style_i = (uint8_t)style_i;
            g_trim = fm_exp2f(TRIM_DB[style_i] * (1.0f / 6.0206f));
            quiet();
            en_world_fresh(style_i, &W);
            world_take();
            pc.on = 0;
            pc.left = (int32_t)(2.0f * EN_SR);
            pc.recent[0] = pc.recent[1] = pc.recent[2] = -1;
            pc.since = pc.stay = 0;
            pc.cur_instr = -1;
            en_section = SEC_GAP;
            break;
        case C_WORLD: {
            const en_world_t *w = world_in;
            if (w && en_world_valid(w, style_i)) {
                W = *w;
                world_take();
            }
            break;
        }
        case C_PLAY: play_on(a); break;
        case C_NEXT:
            if (en_playing) {
                int i;
                ev_n = 0;
                for (i = 0; i < NV; i++)
                    if (vc[i].on && !vc[i].key)
                        key_up(&vc[i]);
                piece_end(2.0f);
            }
            break;
        case C_FF: ff(b); break;
        case C_EVENT:
            if (a == EV_FEED && feed_t < 0.0f)
                feed_go();
            else if (a == EV_SETTLE && settle_t < 0.0f)
                settle_go();
            else if (a == EV_KETTLE && kt_t < 0.0f)
                kettle_go();
            else if (a == EV_GUST)
                gust_go(1.0f);
            else if (a == EV_STORM)
                new_storm();
            break;
        case C_NOTE: key(a, b); break;
        case C_PANIC: quiet(); break;
        }
    }
}

/* ---- the spaces: the next room (where the music is: four lines, three diffusers, wood-damped), the cabin (four
 * short lines) */
#define RV0 1913
#define RV1 2399
#define RV2 2851
#define RV3 3371
#define AP0 347
#define AP1 521
#define AP2 773
#define CB0 293
#define CB1 379
#define CB2 461
#define CB3 587
static float rv_buf[RV0 + RV1 + RV2 + RV3 + AP0 + AP1 + AP2 + CB0 + CB1 + CB2 + CB3] EN_POOL;
static float *rv_d[4], *ap_d[3], *cb_d[4];
static const int RV_N[4] = {RV0, RV1, RV2, RV3}, AP_N[3] = {AP0, AP1, AP2}, CB_N[4] = {CB0, CB1, CB2, CB3};
static int rv_p[4], ap_p[3], cb_p[4];
static float rv_lp[4], rv_g[4], cb_lp[4], cb_g[4];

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
        rv_g[i] = fm_exp2f(-9.966f * (float)RV_N[i] / (EN_SR * 1.5f));
    }
    for (i = 0; i < 3; i++) {
        ap_d[i] = p;
        p += AP_N[i];
        ap_p[i] = 0;
    }
    for (i = 0; i < 4; i++) {
        cb_d[i] = p;
        p += CB_N[i];
        cb_p[i] = 0;
        cb_lp[i] = 0.0f;
        cb_g[i] = fm_exp2f(-9.966f * (float)CB_N[i] / (EN_SR * 0.55f));
    }
    for (i = 0; i < (int)(sizeof rv_buf / sizeof rv_buf[0]); i++)
        rv_buf[i] = 0.0f;
    tunes_parse();
    gbank_tune(&gb_fire, 0, 900.0f, 0.006f);
    gbank_tune(&gb_fire, 1, 2000.0f, 0.0035f);
    gbank_tune(&gb_fire, 2, 3500.0f, 0.0022f);
    for (i = 0; i < 2; i++) {
        gbank_tune(&gb_snow[i], 0, i ? 3500.0f : 3250.0f, 0.0016f);
        gbank_tune(&gb_snow[i], 1, i ? 5600.0f : 6000.0f, 0.0011f);
    }
    quiet();
    style_i = 0;
    en_style_i = 0;
    en_playing = 0;
    en_notes_played = 0;
    sec_left = (int32_t)EN_SR;
    sec_n = 0;
    pc.on = 0;
    pc.key = 7;
    pc.minor = 0;
    pc.instr = PL_PIANO;
    pc.recent[0] = pc.recent[1] = pc.recent[2] = -1;
    pc.cur_instr = -1;
    en_world_fresh(0, &W);
    world_take();
}

static float hp_l, hp_r, lev, vu_acc_l, vu_acc_r, mus_env, amb_g;
static uint32_t vu_n;

/* ---- the instrument next door */
static void render_music(uint32_t n)
{
    int i, m, voices = 0;
    uint32_t j;
    for (j = 0; j < n; j++)
        mbl[j] = mbr[j] = 0.0f;
    for (i = 0; i < NV; i++) {
        vc_t *v = &vc[i];
        float env, et, ek, gl, gr, lv = v->instr == PL_GUITAR ? 0.5f : 0.36f;
        if (!v->on)
            continue;
        voices++;
        for (j = 0; j < n; j++)
            vb[j] = 0.0f;
        for (m = 0; m + 1 < v->nm; m += 2) {     /* two partials at a time */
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
        env = v->env, et = v->env_t, ek = v->env_k, gl = v->gl * lv, gr = v->gr * lv;
        for (j = 0; j < n; j++) {
            float s;
            env += (et - env) * ek;
            s = vb[j] * env;
            mbl[j] += s * gl;
            mbr[j] += s * gr;
        }
        v->env = env;
        if (v->gate > 0) {
            v->gate -= (int32_t)n;
            if (v->gate <= 0)
                key_up(v);
        }
        for (m = 0; m < v->nm; m++)
            v->lvl[m] *= v->rb[m];
        while (v->nm && v->lvl[v->nm - 1] * fm_maxf(env, et) < 1.2e-4f)
            v->nm--;
        if (!v->nm || (et == 0.0f && env < 5e-5f))
            v->on = 0;
    }
    if (mech.kamp > 1e-5f || mech.namp > 1e-5f)  /* the hammer's knock, the nail's click */
        for (j = 0; j < n; j++) {
            float k = sn(mech.kph) * mech.kamp, z = noise(&nr4) * mech.namp;
            mech.kph = wrap1(mech.kph + mech.kinc);
            mech.kamp *= mech.kdec;
            mech.nlp += (z - mech.nlp) * mech.na;
            mech.nlp2 += (mech.nlp - mech.nlp2) * mech.nb;
            mech.namp *= mech.ndec;
            k = (k + (mech.nlp - mech.nlp2)) * 0.3f;
            mbl[j] += k;
            mbr[j] += k;
        }
    en_voices = (uint8_t)voices;
}

/* through the doorway: the next room's reverb, then the door (highs softened, the lows thinned), a little into the
 * cabin's own room. Everything here is the MUSIC part: off silences it and its rooms */
static float dr_l1, dr_l2, dr_r1, dr_r2, dr_hl, dr_hr;
static int32_t door_idle;
static void render_door(uint32_t n)
{
    uint32_t j;
    int i;
    float door = pf(P_DOOR), fc = 1500.0f + 4800.0f * door * door, a = onepole(fc), ha = onepole(85.0f);
    float direct = 0.28f + 0.5f * door, wet = 0.62f - 0.18f * door, g = g_music * 0.78f, e = 0.0f;
    float l1 = dr_l1, l2 = dr_l2, r1 = dr_r1, r2 = dr_r2, hl = dr_hl, hr = dr_hr;
    float *d0 = rv_d[0], *d1 = rv_d[1], *d2 = rv_d[2], *d3 = rv_d[3], *a0 = ap_d[0], *a1 = ap_d[1], *a2 = ap_d[2];
    int p0 = rv_p[0], p1 = rv_p[1], p2 = rv_p[2], p3 = rv_p[3], q0 = ap_p[0], q1 = ap_p[1], q2 = ap_p[2];
    float lp0 = rv_lp[0], lp1 = rv_lp[1], lp2 = rv_lp[2], lp3 = rv_lp[3];
    const float g0 = rv_g[0], g1 = rv_g[1], g2 = rv_g[2], g3 = rv_g[3];
    if (en_voices)
        door_idle = 0;
    else if (door_idle < 200000)
        door_idle += (int32_t)n;
    if (door_idle > (int32_t)(EN_SR * 6.0f)) {   /* nothing played for a while: the rooms are quiet, asleep */
        mus_env *= 0.95f;
        en_music = mus_env;
        return;
    }
    for (j = 0; j < n; j++) {
        float in = (mbl[j] + mbr[j]) * 0.5f, x0, x1, x2, x3, sum, y, v, w, l, r;
        v = a0[q0], w = in + 0.6f * v, a0[q0] = w, in = v - 0.6f * w;
        if (++q0 >= AP0)
            q0 = 0;
        v = a1[q1], w = in + 0.6f * v, a1[q1] = w, in = v - 0.6f * w;
        if (++q1 >= AP1)
            q1 = 0;
        v = a2[q2], w = in + 0.6f * v, a2[q2] = w, in = v - 0.6f * w;
        if (++q2 >= AP2)
            q2 = 0;
        x0 = d0[p0], x1 = d1[p1], x2 = d2[p2], x3 = d3[p3];
        sum = (x0 + x1 + x2 + x3) * 0.5f;
        y = (x0 - sum) * g0, lp0 += (y - lp0) * 0.55f, d0[p0] = lp0 - in * 0.5f;
        y = (x1 - sum) * g1, lp1 += (y - lp1) * 0.55f, d1[p1] = lp1 + in * 0.5f;
        y = (x2 - sum) * g2, lp2 += (y - lp2) * 0.55f, d2[p2] = lp2 - in * 0.5f;
        y = (x3 - sum) * g3, lp3 += (y - lp3) * 0.55f, d3[p3] = lp3 + in * 0.5f;
        if (++p0 >= RV0)
            p0 = 0;
        if (++p1 >= RV1)
            p1 = 0;
        if (++p2 >= RV2)
            p2 = 0;
        if (++p3 >= RV3)
            p3 = 0;
        l = mbl[j] * direct + (x0 + x2 * 0.6f) * wet;
        r = mbr[j] * direct + (x1 + x3 * 0.6f) * wet;
        l1 += (l - l1) * a;
        l2 += (l1 - l2) * a;
        r1 += (r - r1) * a;
        r2 += (r1 - r2) * a;
        hl += (l2 - hl) * ha;
        hr += (r2 - hr) * ha;
        l = (l2 - hl) * g;
        r = (r2 - hr) * g;
        bufl[j] += l * 1.1f;                     /* (the doorway is on the left) */
        bufr[j] += r * 0.85f;
        cbin[j] += (l + r) * 0.12f;
        e += fm_fabsf(l) + fm_fabsf(r);
    }
    dr_l1 = l1, dr_l2 = l2, dr_r1 = r1, dr_r2 = r2, dr_hl = hl, dr_hr = hr;
    rv_p[0] = p0, rv_p[1] = p1, rv_p[2] = p2, rv_p[3] = p3, ap_p[0] = q0, ap_p[1] = q1, ap_p[2] = q2;
    rv_lp[0] = lp0, rv_lp[1] = lp1, rv_lp[2] = lp2, rv_lp[3] = lp3;
    (void)i;
    mus_env += (e / (float)n * 12.0f - mus_env) * 0.05f;
    en_music = fm_minf(mus_env, 1.0f);
}

/* ---- the fire: the roar (low noise that breathes with the flames), crackle in clusters and the odd pop (grains),
 * sap hissing now and then, the iron ticking as it heats and cools, a log settling, someone feeding it (the latch,
 * the door open: the roar brighter; a log set in; the door shut) */
static float fr_fl, fr_fl2, fr_l1, fr_l2, fr_h, fr_b1, fr_b2, fr_lp, cl_next, cl_t, cl_amp, cl_gap, hiss_e, hiss_t;
static float hs_l, hs_b, pop_a, dooro, tick_next, ember_next;
static int cl_left;
static void render_fire(uint32_t n)
{
    uint32_t j;
    const preset_t *t = tb(style_i);
    float dt = (float)n / EN_SR, gf = g_fire, fl, rate, roar, breath, cg, ha, lpa, ra1, ra2, ba1, ba2, hk, hamp;
    int wood = t->wood, k;
    /* the flames flicker: a quick and a slow wander */
    fr_fl += (noise(&nr3) - fr_fl) * 0.08f;
    fr_fl2 += (fr_fl - fr_fl2) * 0.03f;
    fl = fm_clampf(flame * (0.82f + 0.5f * fr_fl2 + 0.25f * fr_fl) * (1.0f + 0.35f * dooro), 0.0f, 1.3f);
    en_fire = fm_minf(fl, 1.0f);
    /* someone feeding it: the latch, the door open, a log or two in, the door shut, the wood catching */
    if (feed_t >= 0.0f) {
        float a = feed_t, b = feed_t + dt;
        if (a <= 0.0f && b > 0.0f)
            ring(2100.0f, 3150.0f, 0.010f, 0.09f, -0.3f);   /* the latch */
        if (a < 2.6f && b >= 2.6f) {             /* a log set in: wood on wood, a breath of sparks */
            ring(190.0f, 410.0f, 0.05f, 0.12f, -0.2f);
            ember_next = 0.0f;
            catch_ = fm_maxf(catch_, 0.5f);
        }
        if (a < 4.4f && b >= 4.4f && feed_amt > 500.0f)
            ring(170.0f, 380.0f, 0.04f, 0.11f, -0.1f);
        if (a < 6.8f && b >= 6.8f) {             /* the door shut */
            ring(105.0f, 2250.0f, 0.03f, 0.14f, -0.2f);
            W.fuel = (uint16_t)fm_minf((float)W.fuel + feed_amt, 1000.0f);
            catch_ = 1.0f;
        }
        dooro += (((b > 0.5f && b < 6.8f) ? 1.0f : 0.0f) - dooro) * fm_minf(dt * 2.5f, 1.0f);
        feed_t = b;
        if (feed_t > 9.0f)
            feed_t = -1.0f;
    } else
        dooro *= 0.9f;
    en_door = dooro;
    if (settle_t >= 0.0f) {                      /* a log settles: a soft thud, a shower of embers */
        if (settle_t == 0.0f) {
            ring(88.0f + 30.0f * frand(), 260.0f, 0.045f, 0.22f, -0.15f);
            ember_next = 0.0f;
            cl_left = 6 + irand(10);
            cl_t = 0.05f;
            cl_gap = 0.03f;
            cl_amp = 0.5f;
        }
        settle_t += dt;
        if (settle_t > 2.0f)
            settle_t = -1.0f;
    }
    if (gf < 1e-6f || !en_playing) {
        if (!en_playing)
            for (k = 0; k < NGR; k++)
                gb_fire.g[k].on = 0;
        if (gf < 1e-6f)
            return;
    }
    /* crackle: clusters of grains at random, busier the hotter and the newer the wood */
    rate = (0.12f + 3.2f * fl * fl * fm_sqrtf(fl)) * (1.0f + 2.2f * catch_) * WD_CRK[wood];
    if (en_playing) {
        cl_next -= dt;
        while (cl_next <= 0.0f) {
            float u = frand();
            cl_left = 2 + irand(4 + (int)(8.0f * catch_));
            cl_t = 0.0f;
            cl_gap = 0.006f + 0.035f * frand();
            cl_amp = 0.12f + 0.8f * u * u * u;
            cl_next += exp_wait(rate);
            if (frand() < (0.02f + 0.1f * fl * (1.0f + catch_)) * WD_POP[wood] / (rate + 0.1f) * 1.5f) {
                pop_a = 0.6f + 0.5f * frand();   /* a pop: a knot of sap gives */
                grain(&gb_fire, 1.0f * pop_a, 0, 0.0003f, 0.004f + 0.003f * frand(), 0);
                en_spark_ms = en_now_ms ? en_now_ms : 1u;
            }
        }
        while (cl_left > 0 && cl_t < dt) {
            float v = frand(), x = cl_amp * (0.25f + 0.75f * frand());
            k = v < 0.22f ? 0 : v < 0.65f ? 1 : 2;
            grain(&gb_fire, x * (k == 0 ? 0.8f : 1.0f), k, 0.00015f + 0.0004f * frand(), 0.0004f + 0.0018f * frand(),
                  (int)(cl_t * EN_SR));
            cl_t += exp_wait(1.0f / cl_gap);
            cl_left--;
        }
        cl_t -= dt;
        if (cl_t < 0.0f)
            cl_t = 0.0f;
        /* embers: a fine tinkle after a log settles or goes in, and when the stove burns low */
        ember_next -= dt;
        while (ember_next <= 0.0f) {
            float er = 4.0f + 30.0f * (settle_t >= 0.0f ? 1.0f : 0.0f) + 25.0f * dooro +
                       8.0f * (1.0f - (float)W.fuel * 0.001f) * flame;
            grain(&gb_fire, 0.04f + 0.1f * frand() * frand(), 2, 0.0002f, 0.0006f + 0.001f * frand(),
                  (int)((ember_next + dt) * EN_SR));
            ember_next += exp_wait(er);
        }
        /* the iron: ticks while it heats or cools (a few notes of its own) */
        tick_next -= dt * (0.04f + 0.5f * fm_fabsf(flame - heatf) + 0.25f * catch_ * flame);
        if (tick_next <= 0.0f) {
            static const float TKF[3] = {1460.0f, 2210.0f, 3080.0f};
            float f = TKF[irand(3)] * (0.99f + 0.02f * frand());
            ring(f, f * 2.32f, 0.004f + 0.006f * frand(), 0.06f + 0.12f * frand(), -0.25f + 0.3f * frand());
            tick_next = exp_wait(1.0f);
        }
        /* sap: now and then it hisses for a few seconds */
        if (hiss_t <= 0.0f && frand() < dt * 0.025f * WD_HISS[wood] * (0.3f + catch_) * fl)
            hiss_t = 3.0f + 9.0f * frand();
        if (hiss_t > 0.0f)
            hiss_t -= dt;
    }
    hiss_e += (((hiss_t > 0.0f) ? 1.0f : 0.0f) - hiss_e) * fm_minf(dt * 0.8f, 1.0f);
    gbank_env(&gb_fire, NRS, n);
    roar = gf * fl * 0.30f;
    breath = gf * fl * fl * (0.035f + 0.05f * dooro);
    cg = gf * 0.55f;
    hamp = gf * hiss_e * 0.012f * (0.5f + 0.5f * fl);
    ra1 = onepole(240.0f + 260.0f * dooro + 80.0f * fr_fl2);
    ra2 = onepole(55.0f);
    ba1 = onepole(1400.0f);
    ba2 = onepole(380.0f);
    ha = onepole(500.0f);
    lpa = onepole(4600.0f + 2000.0f * dooro);
    hk = svf_k(2900.0f + 500.0f * fr_fl);
    {
        float a0 = gb_fire.y1[0], a1 = gb_fire.y1[1], a2 = gb_fire.y1[2];
        float p0 = gb_fire.y2[0], p1 = gb_fire.y2[1], p2 = gb_fire.y2[2];
        const float c0 = gb_fire.c1[0], c1 = gb_fire.c1[1], c2 = gb_fire.c1[2];
        const float r0 = gb_fire.c2[0], r1 = gb_fire.c2[1], r2 = gb_fire.c2[2];
        const float i0 = gb_fire.ig[0], i1 = gb_fire.ig[1], i2 = gb_fire.ig[2];
        const float *e0 = gb_fire.ex[0], *e1 = gb_fire.ex[1], *e2 = gb_fire.ex[2];
        float lp = fr_lp, h = fr_h, l1 = fr_l1, l2 = fr_l2, b1 = fr_b1, b2 = fr_b2, sl = hs_l, sb = hs_b;
        uint32_t ns = nr3;
        for (j = 0; j < n; j++) {
            float z = noise(&ns), y, c, ro, br, hs, l, r;
            y = z * e0[j] * i0 + c0 * a0 - r0 * p0, p0 = a0, a0 = y;
            y = z * e1[j] * i1 + c1 * a1 - r1 * p1, p1 = a1, a1 = y;
            y = z * e2[j] * i2 + c2 * a2 - r2 * p2, p2 = a2, a2 = y;
            c = a0 + a1 + a2;
            lp += (c - lp) * lpa;                /* (through the iron and the glass: no glare) */
            h += (lp - h) * ha;
            c = (lp - h * 0.7f) * cg;
            l1 += (z - l1) * ra1;                /* the roar */
            l2 += (l1 - l2) * ra2;
            ro = (l1 - l2) * roar;
            b1 += (z - b1) * ba1;                /* its breath */
            b2 += (b1 - b2) * ba2;
            br = (b1 - b2) * breath;
            sl += hk * sb;                       /* the sap's hiss */
            hs = z - sl - 0.5f * sb;
            sb += hk * hs;
            hs = sb * hamp;
            l = ro + br + c + hs;
            r = ro * 0.9f + br * 1.1f + c * 0.85f + hs * 0.9f;
            bufl[j] += l;
            bufr[j] += r;
            cbin[j] += (l + r) * 0.18f;
        }
        nr3 = ns;
        fr_lp = lp, fr_h = h, fr_l1 = l1, fr_l2 = l2, fr_b1 = b1, fr_b2 = b2, hs_l = sl, hs_b = sb;
        gb_fire.y1[0] = a0, gb_fire.y1[1] = a1, gb_fire.y1[2] = a2;
        gb_fire.y2[0] = p0, gb_fire.y2[1] = p1, gb_fire.y2[2] = p2;
    }
    pop_a *= 0.5f;
}

/* the iron's ticks, the thuds and the latch (FIRE's) */
static void render_rings(uint32_t n)
{
    int i, m;
    uint32_t j;
    float g = g_fire;
    for (i = 0; i < NTK; i++) {
        float gl, gr;
        if (!tk[i].on)
            continue;
        gl = tk[i].gl * g, gr = tk[i].gr * g;
        for (m = 0; m < tk[i].nm; m++) {
            float a1 = tk[i].y1[m], a2 = tk[i].y2[m], c = tk[i].c[m], r = tk[i].r2[m];
            for (j = 0; j < n; j++) {
                float y = c * a1 - r * a2;
                a2 = a1;
                a1 = y;
                bufl[j] += y * gl;
                bufr[j] += y * gr;
                cbin[j] += y * g * 0.4f;
            }
            tk[i].y1[m] = a1, tk[i].y2[m] = a2;
        }
        tk[i].lvl = fm_fabsf(tk[i].y1[0]) + fm_fabsf(tk[i].y2[0]);
        if (tk[i].lvl < 2e-6f)
            tk[i].on = 0;
    }
}

/* ---- the storm: the snow against the window (a dense wash of noise carrying most of it, very many tiny soft grains
 * on the glass on top), the wind outside, the chimney moaning in the gusts on the music's key */
static float gust_t = -1.0f, gust_a, gust_up, gust_hold, gust_dn, gust_e, sway[2], swayt[2], snow_next[2], mo_ph;
static float sw_l[2], sw_b[2], wh_a[2], wh_b[2], mo_l[2], mo_b[2], mo_f;
static void gust_go(float s)
{
    gust_t = 0.0f;
    gust_a = (0.35f + 0.65f * frand()) * (0.35f + 0.65f * stormf) * s;
    if (s >= 1.0f)
        gust_a = fm_maxf(gust_a, 0.7f);
    gust_up = 1.5f + 3.0f * frand();
    gust_hold = 0.5f + 3.0f * frand();
    gust_dn = 3.0f + 6.0f * frand();
}
static void render_storm(uint32_t n)
{
    uint32_t j;
    int c;
    float dt = (float)n / EN_SR, gs = g_storm, w[2], ge;
    /* gusts: at random, more and stronger in a big storm */
    if (en_playing) {
        if (gust_t < 0.0f && frand() < dt * (0.02f + 0.22f * stormf * stormf))
            gust_go(0.0f);
        if (gust_t >= 0.0f) {
            float t = gust_t, e = t < gust_up ? t / gust_up : t < gust_up + gust_hold ? 1.0f :
                                                                   1.0f - (t - gust_up - gust_hold) / gust_dn;
            e = fm_clampf(e, 0.0f, 1.0f);
            ge = gust_a * e * e * (3.0f - 2.0f * e);
            gust_t += dt;
            if (gust_t > gust_up + gust_hold + gust_dn)
                gust_t = -1.0f;
        } else
            ge = 0.0f;
    } else
        ge = 0.0f;
    gust_e += (ge - gust_e) * fm_minf(dt * 4.0f, 1.0f);
    en_gust = gust_e;
    for (c = 0; c < 2; c++) {                    /* each side sways on its own */
        if (frand() < dt * 0.3f)
            swayt[c] = frand();
        sway[c] += (swayt[c] - sway[c]) * dt * 0.4f;
        w[c] = fm_clampf(stormf * (0.72f + 0.35f * sway[c]) + 0.65f * gust_e, 0.0f, 1.4f);
    }
    if (gs < 1e-6f)
        return;
    /* the snow's grains on the glass: tens a second in a flurry, hundreds in a blizzard, nearly all very quiet */
    for (c = 0; c < 2; c++) {
        float rate = 25.0f + 520.0f * w[c] * w[c];
        if (en_playing) {
            snow_next[c] -= dt;
            while (snow_next[c] <= 0.0f) {
                float u = frand();
                grain(&gb_snow[c], 0.05f + 0.5f * u * u * u * u, frand() < 0.6f ? 0 : 1, 0.0002f + 0.0004f * frand(),
                      0.0005f + 0.0012f * frand(), (int)((snow_next[c] + dt) * EN_SR));
                snow_next[c] += exp_wait(rate);
            }
        }
        gbank_env(&gb_snow[c], 2, n);
    }
    {
        float base = 41.0f + (float)((pc.key + 12 - 5) % 12);   /* the chimney: on the key */
        float bed[2], gr[2], wsh[2], kw[2], ka = onepole(260.0f), kb = onepole(900.0f), moan, mk1, mk2;
        mo_ph = wrap1(mo_ph + dt * 0.07f);
        mo_f = mtof(base) * (1.0f + 0.025f * (gust_e - 0.3f) + 0.006f * sn(mo_ph));
        mk1 = svf_k(mo_f);
        mk2 = svf_k(mo_f * 1.5f);
        moan = gs * fm_maxf(gust_e - 0.12f, 0.0f) * fm_maxf(gust_e - 0.12f, 0.0f) * 0.09f * (0.4f + stormf);
        for (c = 0; c < 2; c++) {
            bed[c] = gs * (0.012f + 0.05f * w[c]) * fm_sqrtf(w[c]);
            gr[c] = gs * 0.65f * (0.5f + 0.5f * w[c]);
            wsh[c] = gs * w[c] * w[c] * 0.06f;
            kw[c] = svf_k(3600.0f + 1700.0f * w[c]);
        }
        {
            gbank_t *bl = &gb_snow[0], *br = &gb_snow[1];
            float sl0 = sw_l[0], sb0 = sw_b[0], sl1 = sw_l[1], sb1 = sw_b[1];
            float ya0 = bl->y1[0], yb0 = bl->y2[0], ya1 = bl->y1[1], yb1 = bl->y2[1];
            float za0 = br->y1[0], zb0 = br->y2[0], za1 = br->y1[1], zb1 = br->y2[1];
            const float lc0 = bl->c1[0], lr0 = bl->c2[0], li0 = bl->ig[0] * gr[0], lc1 = bl->c1[1], lr1 = bl->c2[1],
                        li1 = bl->ig[1] * gr[0];
            const float rc0 = br->c1[0], rr0 = br->c2[0], ri0 = br->ig[0] * gr[1], rc1 = br->c1[1], rr1 = br->c2[1],
                        ri1 = br->ig[1] * gr[1];
            const float *le0 = bl->ex[0], *le1 = bl->ex[1], *re0 = br->ex[0], *re1 = br->ex[1];
            float wa0 = wh_a[0], wb0 = wh_b[0], wa1 = wh_a[1], wb1 = wh_b[1];
            float ml0 = mo_l[0], mb0 = mo_b[0], ml1 = mo_l[1], mb1 = mo_b[1];
            const float k0 = kw[0], k1 = kw[1], bd0 = bed[0], bd1 = bed[1], ws0 = wsh[0], ws1 = wsh[1];
            uint32_t n1 = nr1, n2 = nr2;
            for (j = 0; j < n; j++) {
                float zl = noise(&n1), zr = noise(&n2), y, h, x, ol, orr;
                sl0 += k0 * sb0;                 /* the wash: a band of noise that brightens as the wind rises */
                h = zl - sl0 - 1.1f * sb0;
                sb0 += k0 * h;
                x = zl * le0[j] * li0 + lc0 * ya0 - lr0 * yb0, yb0 = ya0, ya0 = x;   /* the grains */
                y = zl * le1[j] * li1 + lc1 * ya1 - lr1 * yb1, yb1 = ya1, ya1 = y;
                wa0 += (zr - wa0) * kb;          /* the wind outside: a low whoosh */
                wb0 += (wa0 - wb0) * ka;
                ol = sb0 * bd0 + ya0 + ya1 + (wa0 - wb0) * ws0;
                sl1 += k1 * sb1;
                h = zr - sl1 - 1.1f * sb1;
                sb1 += k1 * h;
                x = zr * re0[j] * ri0 + rc0 * za0 - rr0 * zb0, zb0 = za0, za0 = x;
                y = zr * re1[j] * ri1 + rc1 * za1 - rr1 * zb1, zb1 = za1, za1 = y;
                wa1 += (zl - wa1) * kb;
                wb1 += (wa1 - wb1) * ka;
                orr = sb1 * bd1 + za0 + za1 + (wa1 - wb1) * ws1;
                ml0 += mk1 * mb0;                /* the chimney */
                h = zl - ml0 - 0.09f * mb0;
                mb0 += mk1 * h;
                ml1 += mk2 * mb1;
                h = zr - ml1 - 0.12f * mb1;
                mb1 += mk2 * h;
                x = (mb0 + 0.5f * mb1) * moan;
                bufl[j] += ol + x * 0.8f;
                bufr[j] += orr + x;
                cbin[j] += (ol + orr) * 0.05f + x * 0.3f;
            }
            nr1 = n1, nr2 = n2;
            sw_l[0] = sl0, sw_b[0] = sb0, sw_l[1] = sl1, sw_b[1] = sb1;
            bl->y1[0] = ya0, bl->y2[0] = yb0, bl->y1[1] = ya1, bl->y2[1] = yb1;
            br->y1[0] = za0, br->y2[0] = zb0, br->y1[1] = za1, br->y2[1] = zb1;
            wh_a[0] = wa0, wh_b[0] = wb0, wh_a[1] = wa1, wh_b[1] = wb1;
            mo_l[0] = ml0, mo_b[0] = mb0, mo_l[1] = ml1, mo_b[1] = mb1;
        }
    }
}

/* ---- the room: the cabin's own quiet; the kettle (it sings, rumbles, bubbles, whistles softly on the key, is lifted) */
#define NBUB 4
static struct {
    float ph, inc, chirp, a, a0, dec;
    uint8_t on;
} bub[NBUB];
static float rt_l1, rt_l2, kt_s1, kt_s2, kt_r1, kt_r2, kt_ph, kt_v, kt_n1, kt_n2, steam;
static void bubble(float f, float a, float dec_s)
{
    int i, k = 0;
    float lo = 1e9f;
    for (i = 0; i < NBUB; i++) {
        if (!bub[i].on) {
            k = i;
            break;
        }
        if (bub[i].a < lo)
            lo = bub[i].a, k = i;
    }
    bub[k].ph = 0.0f;
    bub[k].inc = f / EN_SR;
    bub[k].chirp = 1.0f + (0.2f + 0.3f * frand()) / (dec_s * EN_SR);
    bub[k].a = bub[k].a0 = a;
    bub[k].dec = tau(dec_s);
    bub[k].on = 1;
}
static void render_room(uint32_t n)
{
    uint32_t j;
    int i;
    float dt = (float)n / EN_SR, gr = g_room, sing = 0.0f, rum = 0.0f, wh = 0.0f, boil = 0.0f, tone;
    float a1 = onepole(420.0f), a2 = onepole(70.0f), sa, ra = onepole(160.0f), rb = onepole(40.0f), kinc = 0.0f, na, nb;
    if (kt_t >= 0.0f) {                          /* 0..90 s it sings, to 150 it rumbles and bubbles, then the whistle */
        float t = kt_t, wend = 150.0f + kt_hold;
        sing = t < 90.0f ? t / 90.0f : t < wend ? 1.0f : fm_maxf(0.0f, 1.0f - (t - wend) / 12.0f);
        rum = t < 50.0f ? 0.0f : t < 150.0f ? (t - 50.0f) / 100.0f : t < wend ? 1.0f : fm_maxf(0.0f, 1.0f - (t - wend) / 15.0f);
        boil = t < 95.0f ? 0.0f : t < 150.0f ? (t - 95.0f) / 55.0f : t < wend ? 1.0f : fm_maxf(0.0f, 1.0f - (t - wend) / 10.0f);
        wh = t < 146.0f ? 0.0f : t < 152.0f ? (t - 146.0f) / 6.0f : t < wend ? 1.0f : fm_maxf(0.0f, 1.0f - (t - wend) / 1.6f);
        wh = wh * wh;
        kt_t += dt;
        if (t > wend + 16.0f)
            kt_t = -1.0f;
        kt_v = wrap1(kt_v + dt * 4.7f);
        kinc = kt_f * (0.97f + 0.03f * fm_sqrtf(wh) + 0.0015f * sn(kt_v)) / EN_SR;
        if (en_playing && frand() < dt * (2.0f + 14.0f * boil) * boil)
            bubble(260.0f + 600.0f * frand(), 0.012f * (0.4f + frand()) * gr, 0.008f + 0.02f * frand());
    }
    steam += (fm_maxf(boil, wh) - steam) * fm_minf(dt * 0.6f, 1.0f);
    en_kettle = steam;
    if (gr < 1e-6f)
        return;
    tone = gr * 0.012f;
    sing *= gr * 0.006f;
    rum *= gr * 0.05f;
    wh *= gr * 0.016f;
    sa = onepole(1800.0f + 1600.0f * (kt_t > 0.0f ? fm_minf(kt_t / 120.0f, 1.0f) : 0.0f));
    na = onepole(kt_f > 0.0f ? kt_f * 1.3f : 1000.0f);
    nb = onepole(kt_f > 0.0f ? kt_f * 0.75f : 600.0f);
    {
        float r1 = rt_l1, r2 = rt_l2;
        uint32_t ns = nr4;
        int kettle = sing > 0.0f || rum > 0.0f || wh > 0.0f;
        for (j = 0; j < n; j++) {
            float z = noise(&ns), y;
            r1 += (z - r1) * a1;                 /* the room's own quiet */
            r2 += (r1 - r2) * a2;
            y = (r1 - r2) * tone;
            if (kettle) {
                kt_s1 += (z - kt_s1) * sa;       /* the singing: a high hiss */
                kt_s2 += (kt_s1 - kt_s2) * 0.25f;
                y += (kt_s1 - kt_s2) * sing;
                kt_r1 += (z - kt_r1) * ra;       /* the rumble */
                kt_r2 += (kt_r1 - kt_r2) * rb;
                y += (kt_r1 - kt_r2) * rum;
                if (wh > 0.0f) {                 /* the whistle: a breathy tone */
                    kt_ph = wrap1(kt_ph + kinc);
                    kt_n1 += (z - kt_n1) * na;
                    kt_n2 += (kt_n1 - kt_n2) * nb;
                    y += wh * (sn(kt_ph) * 0.8f + (kt_n1 - kt_n2) * 1.6f);
                }
            }
            bufl[j] += y * 0.9f;
            bufr[j] += y * 1.05f;
            cbin[j] += y * 0.35f;
        }
        rt_l1 = r1, rt_l2 = r2, nr4 = ns;
    }
    for (i = 0; i < NBUB; i++) {
        float ph, inc, ch, a, dc;
        if (!bub[i].on)
            continue;
        ph = bub[i].ph, inc = bub[i].inc, ch = bub[i].chirp, a = bub[i].a, dc = bub[i].dec;
        for (j = 0; j < n; j++) {
            float y;
            ph = wrap1(ph + inc);
            inc *= ch;
            y = sn(ph) * a;
            a *= dc;
            bufl[j] += y;
            bufr[j] += y;
            cbin[j] += y * 0.3f;
        }
        bub[i].ph = ph, bub[i].inc = inc, bub[i].a = a;
        if (a < bub[i].a0 * 0.01f || inc > 0.2f)
            bub[i].on = 0;
    }
}

/* the cabin's own small room: wood, close walls */
static void render_cabin(uint32_t n)
{
    uint32_t j;
    float *d0 = cb_d[0], *d1 = cb_d[1], *d2 = cb_d[2], *d3 = cb_d[3];
    int p0 = cb_p[0], p1 = cb_p[1], p2 = cb_p[2], p3 = cb_p[3];
    float l0 = cb_lp[0], l1 = cb_lp[1], l2 = cb_lp[2], l3 = cb_lp[3];
    const float g0 = cb_g[0], g1 = cb_g[1], g2 = cb_g[2], g3 = cb_g[3];
    for (j = 0; j < n; j++) {
        float in = cbin[j] * 0.5f, x0 = d0[p0], x1 = d1[p1], x2 = d2[p2], x3 = d3[p3], sum = (x0 + x1 + x2 + x3) * 0.5f;
        l0 += ((x0 - sum) * g0 - l0) * 0.5f, d0[p0] = l0 - in;
        l1 += ((x1 - sum) * g1 - l1) * 0.5f, d1[p1] = l1 + in;
        l2 += ((x2 - sum) * g2 - l2) * 0.5f, d2[p2] = l2 - in;
        l3 += ((x3 - sum) * g3 - l3) * 0.5f, d3[p3] = l3 + in;
        if (++p0 >= CB0)
            p0 = 0;
        if (++p1 >= CB1)
            p1 = 0;
        if (++p2 >= CB2)
            p2 = 0;
        if (++p3 >= CB3)
            p3 = 0;
        bufl[j] += (x0 + x2 * 0.6f) * 0.5f;
        bufr[j] += (x1 + x3 * 0.6f) * 0.5f;
    }
    cb_p[0] = p0, cb_p[1] = p1, cb_p[2] = p2, cb_p[3] = p3;
    cb_lp[0] = l0, cb_lp[1] = l1, cb_lp[2] = l2, cb_lp[3] = l3;
}

static void render_bus(int32_t *out, uint32_t n, float gain)
{
    uint32_t j;
    float hp_a = onepole(28.0f), lv_rel = tau(0.8f), lv_att = 1.0f - tau(0.003f);
    float hl = hp_l, hr = hp_r, lv = lev, al = vu_acc_l, ar = vu_acc_r;
    for (j = 0; j < n; j++) {
        float l = bufl[j], r = bufr[j], x, vol;
        hl += (l - hl) * hp_a;
        hr += (r - hr) * hp_a;
        l -= hl;
        r -= hr;
        al += l * l;
        ar += r * r;
        x = fm_maxf(fm_fabsf(l), fm_fabsf(r)) * gain;   /* the leveller: above -6 dB only */
        lv = x > lv ? lv + (x - lv) * lv_att : lv * lv_rel;
        vol = lv > 0.5f ? 0.5f / lv : 1.0f;
        l *= gain * vol;
        r *= gain * vol;
        out[2 * j] = (int32_t)(fm_tanhf(l) * 7600000.0f);   /* tanh: never past -0.8 dBFS */
        out[2 * j + 1] = (int32_t)(fm_tanhf(r) * 7600000.0f);
    }
    hp_l = hl, hp_r = hr, lev = lv, vu_acc_l = al, vu_acc_r = ar;
}

static void clock_ms(uint32_t k)
{
    ms_rem += k * 1000u;
    en_now_ms += ms_rem / 44100u;
    ms_rem %= 44100u;
}

void en_render(int32_t *out, uint32_t n, uint32_t gain_q12)
{
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 2.0f * g_trim;
    static uint32_t pub;
    drain();
    while (n) {
        uint32_t k = n > BLK ? BLK : n, j;
        amb_g += ((en_playing ? 1.0f : 0.0f) - amb_g) * fm_minf((float)k / (EN_SR * 3.0f), 1.0f);
        g_fire = en_mix_gain(par[P_MFIRE]) * amb_g;   /* (resting: the place fades out too) */
        g_music = en_mix_gain(par[P_MMUSIC]);
        g_storm = en_mix_gain(par[P_MSTORM]) * amb_g;
        g_room = en_mix_gain(par[P_MROOM]) * amb_g;
        if (en_playing) {
            sec_left -= (int32_t)k;
            while (sec_left <= 0) {
                sec_left += (int32_t)EN_SR;
                world_second();
            }
            music((int32_t)k);
        }
        clock_ms(k);
        for (j = 0; j < k; j++)
            bufl[j] = bufr[j] = cbin[j] = 0.0f;
        render_music(k);
        render_door(k);
        render_fire(k);
        render_rings(k);
        render_storm(k);
        render_room(k);
        render_cabin(k);
        render_bus(out, k, gain);
        if (++vu_n >= 256u) {
            float l = fm_sqrtf(vu_acc_l / (float)(k * 256u)), r = fm_sqrtf(vu_acc_r / (float)(k * 256u));
            en_vu_l = en_vu_l + (fm_minf(l * 4.0f, 1.2f) - en_vu_l) * 0.45f;
            en_vu_r = en_vu_r + (fm_minf(r * 4.0f, 1.2f) - en_vu_r) * 0.45f;
            vu_acc_l = vu_acc_r = 0.0f;
            vu_n = 0;
        }
        if (++pub >= 512u) {                     /* the world for the UI, every 0.75 s */
            pub = 0;
            world_publish();
        }
        out += 2 * k;
        n -= k;
    }
}

#ifdef EN_HOST
/* the tests: a tune holds together: every bar full, the phrases the right length, every note on a strong beat or
 * at a chord's start in that chord (or marked leaning), every note in the mode or its chord */
int en_tune_check(int t, char *why)
{
    int k, i;
    const tune_t *u = &TUNES[t];
    int bar = BAR_E[u->meter];
    for (k = 0; k < 3; k++) {
        const phr_t *ph = &PH[t][k];
        if (ph->err) {
            put_s(put_u(put_s(why, "parse error "), ph->err), k == 0 ? " in a" : k == 1 ? " in e" : " in b");
            return 1;
        }
        for (i = 0; i < ph->nn; i++) {
            const mn_t *m = &ph->n[i];
            const cd_t *c = cd_at(ph, m->at);
            int pos = m->at % bar, strong = pos == 0 || (u->meter == MT_44 && pos == 4) ||
                                                 (u->meter == MT_68 && pos == 3) || c->at == m->at;
            int pcl = (m->p % 12 + 12) % 12;
            uint16_t ch = cd_pcs(c, 0), sc = mode_pcs(u->minor, 0);
            if (strong && !m->lean && !(ch >> pcl & 1u)) {
                put_s(put_u(put_s(put_u(put_s(why, k == 0 ? "a" : k == 1 ? "e" : "b"), (uint32_t)(m->at / bar + 1)),
                                  ": off the chord at eighth "),
                            (uint32_t)pos),
                      "");
                return 1;
            }
            if (!((sc | ch) >> pcl & 1u)) {
                put_s(put_u(put_s(why, "out of the mode, bar "), (uint32_t)(m->at / bar + 1)), "");
                return 1;
            }
        }
    }
    why[0] = 0;
    return 0;
}
#endif
