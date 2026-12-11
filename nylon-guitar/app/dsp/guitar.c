/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * NYLON GUITAR: ashtonwallen, 2026 */
/* The instrument (guitar.h). One compilation unit, -O2. The command queue, the render's shape and the room are
 * AMB-1's by way of FELT PIANO and TINE ROOM; the guitar, its fingering and the composer are NYLON GUITAR's own. */
#include "guitar.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")
#define NA(a) (int)(sizeof a / sizeof a[0])

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "G#", "A", "Bb", "B"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Tempo", 40, 140, 60},  {"Density", 0, 100, 50}, {"Tone", 0, 100, 45},  {"Rubato", 0, 100, 50},
    {"Dynamics", 0, 100, 55}, {"Vibrato", 0, 100, 45}, {"Ring", 0, 100, 55}, {"Squeak", 0, 100, 35},
    {"Body", 0, 100, 40},    {"Width", 0, 100, 50},   {"Length", 0, 4, 1},
    {"Melody", 0, 36, EN_MIX_0DB}, {"Arpeggio", 0, 36, EN_MIX_0DB}, {"Bass", 0, 36, EN_MIX_0DB},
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
    } else if (i == P_BODY)                      /* the top: cedar (warm) .. spruce (bright) */
        put_s(buf, v < 34 ? "Cedar" : v < 67 ? "Both" : "Spruce");
    else if ((i == P_VIB || i == P_SQUEAK) && v <= 0)
        put_s(buf, "Off");
    else
        put_u(buf, (uint32_t)(v < 0 ? 0 : v));
}

/* -------------------------------------------------------------- chords --- */
/* the chord types: their notes (semitones above the root, bit i) and their symbols */
enum { T_MAJ, T_MIN, T_7, T_M7, T_MAJ7, T_6, T_M6, T_DIM7, T_HDIM, T_SUS4, T_7SUS, T_ADD9, T_MADD9, T_N };
static const struct {
    const char *sym;
    uint16_t iv;
} CT[T_N] = {
    {"", 0x091},     {"m", 0x089},    {"7", 0x491},    {"m7", 0x489},  {"maj7", 0x891}, {"6", 0x291},
    {"m6", 0x289},   {"dim7", 0x249}, {"m7b5", 0x449}, {"sus4", 0x0A1}, {"7sus4", 0x4A1}, {"add9", 0x095},
    {"madd9", 0x08D},
};

volatile uint8_t en_spell;                       /* the key's way of naming notes: 0 as EN_NOTE_NAME, 1 sharps, 2 flats */
static const char *note_sp(int p)
{
    static const char *const SH[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"},
                             *const FL[12] = {"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"};
    p = (p % 12 + 12) % 12;
    return en_spell == 1 ? SH[p] : en_spell == 2 ? FL[p] : EN_NOTE_NAME[p];
}
void en_chord_name(int root, int type, int bass, char *b)
{
    char *e = put_s(b, note_sp(root));
    e = put_s(e, CT[(unsigned)type < T_N ? type : 0].sym);
    if (bass >= 0 && bass < 12 && bass != root % 12) {
        *e++ = '/';
        put_s(e, note_sp(bass));
    }
}

/* a chord as the left hand holds it: each string's fret (-1 not played), its root and type, its bass (the lowest
 * string's note); pitch classes on the guitar (the capo comes on top) */
typedef struct {
    int8_t f[6];
    uint8_t root, type, bass;
} ch_t;

/* --------------------------------------------------------- the guitar --- */
/* the open strings, low to high (guitar pitch: the capo adds to it); the sixth down to D in drop D */
static const int8_t STD[6] = {40, 45, 50, 55, 59, 64};

/* ------------------------------------------------- the shapes, by key --- */
/* Each key the guitar likes has its chords as a guitarist plays them there: a token (a roman numeral over the key,
 * its case the third: "i", "V7", "ii7b5", "viio7", "VImaj7", "iv6", "Iadd9", "V7sus"; a tag after "_" for a
 * voicing: _5 and _3 an inversion, _p over the tonic's pedal) and its shape, the sixth string first ("x" not
 * played, "a" the tenth fret). Chords a key's table lacks are barred where they lie (E, A or D shapes). */
typedef struct {
    const char *tok, *sh;
} ent_t;
static const ent_t K_EM[] = {
    {"i", "022000"},      {"i7", "022030"},     {"i_5", "x22000"},     {"iadd9", "024000"},  {"iv", "x02210"},
    {"iv6", "x02212"},    {"iv7", "x02010"},    {"iv_p", "002210"},    {"V", "x24442"},      {"V7", "x21202"},
    {"V7_3", "xx1202"},   {"V7_p", "021202"},   {"v", "x24432"},       {"III", "320003"},    {"VI", "x32010"},
    {"VImaj7", "x32000"}, {"VImaj7_p", "032000"}, {"VII", "xx0232"},   {"VII7", "xx0212"},   {"ii7b5", "2x221x"},
    {"viio7", "xx1212"},  {"#ivo7", "xx2323"},  {"I7", "020100"},      {"II7", "242322"},    {"bII", "xx3211"},
    {"I", "022100"},      {0, 0}};
static const ent_t K_AM[] = {
    {"i", "x02210"},      {"i7", "x02010"},     {"i_5", "002210"},     {"iadd9", "x02410"},  {"iv", "xx0231"},
    {"iv6", "xx0201"},    {"iv7", "xx0211"},    {"iv_p", "x00231"},    {"V", "022100"},      {"V7", "020100"},
    {"V7_3", "4x0100"},   {"V7_p", "x00100"},   {"v", "022000"},       {"III", "x32010"},    {"VI", "xx3211"},
    {"VImaj7", "xx3210"}, {"VImaj7_p", "x03210"}, {"VII", "320003"},   {"VII7", "320001"},   {"ii7b5", "x2323x"},
    {"viio7", "4x343x"},  {"#ivo7", "xx1212"},  {"I7", "x02020"},      {"II7", "x21202"},    {"bII", "x13331"},
    {"I", "x02220"},      {0, 0}};
static const ent_t K_DM[] = {                     /* drop D */
    {"i", "000231"},      {"i7", "000211"},     {"i_5", "x00231"},     {"iadd9", "003230"},  {"iv", "xx5333"},
    {"iv6", "xx2333"},    {"iv7", "xx3333"},    {"iv_p", "0x5333"},    {"V", "x02220"},      {"V7", "x02020"},
    {"V7_3", "x4x020"},   {"V7_p", "002020"},   {"v", "x02210"},       {"III", "xx3211"},    {"VI", "x13331"},
    {"VImaj7", "x13231"}, {"VImaj7_p", "010231"}, {"VII", "x32010"},   {"VII7", "x32310"},   {"ii7b5", "xx2333"},
    {"viio7", "xx2323"},  {"#ivo7", "xx0101"},  {"I7", "0x0212"},      {"II7", "xx2130"},    {"bII", "xx1343"},
    {"I", "000232"},      {0, 0}};
static const ent_t K_E[] = {
    {"I", "022100"},      {"Imaj7", "021100"},  {"I6", "022120"},      {"Iadd9", "024100"},  {"I_5", "x22100"},
    {"I_3", "4x2100"},    {"ii", "244222"},     {"ii7", "242222"},     {"iii", "466444"},    {"iii7", "464444"},
    {"IV", "x02220"},     {"IVmaj7", "x02120"}, {"IV6", "x02222"},     {"IV_p", "002220"},   {"iv", "x02210"},
    {"V", "x24442"},      {"V7", "x21202"},     {"V7sus", "x22200"},   {"V7_3", "xx1202"},   {"V7_p", "021202"},
    {"vi", "x46654"},     {"vi7", "x46454"},    {"II7", "242322"},     {"III7", "464544"},   {"VI7", "x4342x"},
    {"I7", "020100"},     {"viio7", "xx1212"},  {"#io7", "xx0101"},    {"#iio7", "xx2323"},  {"bVI", "x32010"},
    {"bVII", "xx0232"},   {0, 0}};
static const ent_t K_A[] = {
    {"I", "x02220"},      {"Imaj7", "x02120"},  {"I6", "x02222"},      {"Iadd9", "x02420"},  {"I_5", "002220"},
    {"I_3", "x4222x"},    {"ii", "x24432"},     {"ii7", "x20202"},     {"iii", "x46654"},    {"iii7", "x46454"},
    {"IV", "xx0232"},     {"IVmaj7", "xx0222"}, {"IV6", "xx0202"},     {"IV_p", "x00232"},   {"iv", "xx0231"},
    {"V", "022100"},      {"V7", "020100"},     {"V7sus", "020200"},   {"V7_3", "4x0100"},   {"V7_p", "x00100"},
    {"vi", "244222"},     {"vi7", "242222"},    {"II7", "x21202"},     {"III7", "x4342x"},   {"VI7", "242322"},
    {"I7", "x02020"},     {"viio7", "4x343x"},  {"#io7", "xx2323"},    {"#iio7", "xx1212"},  {"bVI", "xx3211"},
    {"bVII", "320003"},   {0, 0}};
static const ent_t K_D[] = {                      /* drop D */
    {"I", "000232"},      {"Imaj7", "000222"},  {"I6", "000202"},      {"Iadd9", "004230"},  {"I_5", "x00232"},
    {"I_3", "4x0232"},    {"ii", "xx2000"},     {"ii7", "xx2030"},     {"iii", "xx4222"},    {"iii7", "xx4220"},
    {"IV", "xx5433"},     {"IVmaj7", "xx5432"}, {"IV6", "xx5430"},     {"IV_p", "0x0003"},   {"iv", "xx5333"},
    {"V", "x02220"},      {"V7", "x02020"},     {"V7sus", "x02030"},   {"V7_3", "x4x020"},   {"V7_p", "002020"},
    {"vi", "x24432"},     {"vi7", "x20202"},    {"II7", "xx2130"},     {"III7", "xx4320"},   {"VI7", "x21202"},
    {"I7", "0x0212"},     {"viio7", "xx2323"},  {"#io7", "xx1212"},    {"#iio7", "xx0101"},  {"bVI", "x13331"},
    {"bVII", "x32010"},   {0, 0}};
static const ent_t K_G[] = {
    {"I", "320003"},      {"Imaj7", "320002"},  {"I6", "320000"},      {"Iadd9", "320203"},  {"I_5", "xx0003"},
    {"I_3", "x20003"},    {"ii", "x02210"},     {"ii7", "x02010"},     {"iii", "x24432"},    {"iii7", "x20202"},
    {"IV", "x32010"},     {"IVmaj7", "x32000"}, {"IV_p", "332010"},    {"iv", "x35543"},     {"V", "xx0232"},
    {"V7", "xx0212"},     {"V7sus", "xx0213"},  {"V7_3", "2x0212"},    {"V7_p", "3x0212"},   {"vi", "022000"},
    {"vi7", "022030"},    {"II7", "x02020"},    {"III7", "x21202"},    {"VI7", "020100"},    {"I7", "320001"},
    {"viio7", "2x121x"},  {"#io7", "4x343x"},   {"#iio7", "xx2323"},   {"bVI", "xx1343"},    {"bVII", "xx3211"},
    {0, 0}};
static const ent_t K_C[] = {
    {"I", "x32010"},      {"Imaj7", "x32000"},  {"Iadd9", "x32030"},   {"I_5", "332010"},    {"I_3", "032010"},
    {"ii", "xx0231"},     {"ii7", "xx0211"},    {"iii", "022000"},     {"iii7", "022030"},   {"IV", "xx3211"},
    {"IVmaj7", "xx3210"}, {"IV_p", "x33211"},   {"iv", "133111"},      {"V", "320003"},      {"V7", "320001"},
    {"V7sus", "330011"},  {"V7_3", "x20001"},   {"V7_p", "x3x001"},    {"vi", "x02210"},     {"vi7", "x02010"},
    {"II7", "xx0212"},    {"III7", "020100"},   {"VI7", "x02020"},     {"I7", "x32310"},     {"viio7", "xx0101"},
    {"#io7", "xx2323"},   {"#iio7", "xx1212"},  {"bVI", "466544"},     {"bVII", "x13331"},   {0, 0}};

/* the keys: the guitar's own, each with its parallel (minor and major on the same tonic, the same tuning) */
enum { KD_EM, KD_AM, KD_DM, KD_E, KD_A, KD_D, KD_G, KD_C, KD_N };
typedef struct {
    const ent_t *e;
    uint8_t key, minor, dropd;
    int8_t par;
} keyd_t;
static const keyd_t KEYS[KD_N] = {
    {K_EM, 4, 1, 0, KD_E}, {K_AM, 9, 1, 0, KD_A}, {K_DM, 2, 1, 1, KD_D},  {K_E, 4, 0, 0, KD_EM},
    {K_A, 9, 0, 0, KD_AM}, {K_D, 2, 0, 1, KD_DM}, {K_G, 7, 0, 0, -1},     {K_C, 0, 0, 0, -1},
};
#define KM(k) (1u << (k))

static int open_of(int s, int dropd) { return s == 0 && dropd ? 38 : STD[s]; }

/* a roman numeral: its semitones over the key (b and # before it), *lower set when it is small (minor) */
static int roman(const char **s, int *lower, int minor)
{
    static const int8_t DEG[2][7] = {{0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 8, 10}};   /* minor: its own degrees */
    int acc = 0, v = 0, prev = 0;
    const char *p = *s;
    if (*p == 'b')
        acc = -1, p++;
    else if (*p == '#')
        acc = 1, p++;
    *lower = *p == 'i' || *p == 'v';
    for (;; p++) {
        int d = (*p == 'I' || *p == 'i') ? 1 : (*p == 'V' || *p == 'v') ? 5 : 0;
        if (!d)
            break;
        v += d > prev && prev ? d - 2 * prev : d;
        prev = d;
    }
    *s = p;
    v = v < 1 ? 1 : v > 7 ? 7 : v;
    if (minor && *lower && v == 7)            /* vii in minor: the leading note */
        return (11 + acc + 12) % 12;
    return (DEG[minor != 0][v - 1] + acc + 12) % 12;
}
static int eq_n(const char *a, const char *b, int n)    /* the first n of a are b, all of it */
{
    int k;
    for (k = 0; k < n && a[k] == b[k]; k++)
        ;
    return k == n && !b[k];
}
/* a token's root (semitones over the key) and type */
static int tok_type(const char *t, int n, int *root, int minor)
{
    const char *p = t;
    int lower, m;
    *root = roman(&p, &lower, minor);
    m = (int)(t + n - p);
    {
        const char *u = p;
        int k = 0;
        while (k < m && u[k] != '_')
            k++;
        m = k;
    }
    if (m == 0)
        return lower ? T_MIN : T_MAJ;
    if (eq_n(p, "7", m))
        return lower ? T_M7 : T_7;
    if (eq_n(p, "maj7", m))
        return T_MAJ7;
    if (eq_n(p, "6", m))
        return lower ? T_M6 : T_6;
    if (eq_n(p, "o7", m))
        return T_DIM7;
    if (eq_n(p, "7b5", m))
        return T_HDIM;
    if (eq_n(p, "sus4", m))
        return T_SUS4;
    if (eq_n(p, "7sus", m))
        return T_7SUS;
    if (eq_n(p, "add9", m))
        return lower ? T_MADD9 : T_ADD9;
    return lower ? T_MIN : T_MAJ;
}
static void shape_parse(const char *s, int8_t *f)
{
    int i;
    for (i = 0; i < 6; i++)
        f[i] = (int8_t)(s[i] == 'x' ? -1 : s[i] >= 'a' ? 10 + s[i] - 'a' : s[i] - '0');
}
/* a movable shape, barred where the root lies: the E shape (root on the sixth), the A shape (the fifth) or the D
 * shape (the fourth); dim7 on the top four */
static int barre(int root, int type, int dropd, int8_t *f)
{
    static const int8_t E_SH[5][6] = {{0, 2, 2, 1, 0, 0}, {0, 2, 2, 0, 0, 0}, {0, 2, 0, 1, 0, 0}, {0, 2, 0, 0, 0, 0},
                                      {0, -1, 1, 1, 0, -1}};
    static const int8_t A_SH[6][6] = {{-1, 0, 2, 2, 2, 0}, {-1, 0, 2, 2, 1, 0}, {-1, 0, 2, 0, 2, 0},
                                      {-1, 0, 2, 0, 1, 0}, {-1, 0, 2, 1, 2, 0}, {-1, 0, 1, 0, 1, -1}};
    static const int8_t D_SH[3][6] = {{-1, -1, 0, 2, 3, 2}, {-1, -1, 0, 2, 3, 1}, {-1, -1, 0, 2, 1, 2}};
    int k = type == T_MAJ ? 0 : type == T_MIN ? 1 : type == T_7 ? 2 : type == T_M7 ? 3 : type == T_MAJ7 ? 4
            : type == T_HDIM ? 5 : -1, fe = (root - 4 + 12) % 12, fa = (root - 9 + 12) % 12, fd = (root - 2 + 12) % 12, i;
    if (type == T_DIM7) {                        /* x x f f+1 f f+1: one of three, the root among its notes */
        int fr = ((root - 2) % 3 + 3) % 3;
        f[0] = f[1] = -1;
        f[2] = (int8_t)fr, f[3] = (int8_t)(fr + 1), f[4] = (int8_t)fr, f[5] = (int8_t)(fr + 1);
        return 1;
    }
    if (k < 0)
        return 0;
    if (k <= 4 && !dropd && fe <= fa && fe <= 9) {
        for (i = 0; i < 6; i++)
            f[i] = (int8_t)(E_SH[k][i] < 0 ? -1 : E_SH[k][i] + fe);
        return 1;
    }
    if (fa <= 9) {
        for (i = 0; i < 6; i++)
            f[i] = (int8_t)(A_SH[k][i] < 0 ? -1 : A_SH[k][i] + fa);
        return 1;
    }
    if (k <= 2) {
        for (i = 0; i < 6; i++)
            f[i] = (int8_t)(D_SH[k][i] < 0 ? -1 : D_SH[k][i] + fd);
        return 1;
    }
    return 0;
}
/* a token (n chars of t) in key k: its shape. 0 if nothing fits */
static int resolve(int kd, const char *t, int n, ch_t *c)
{
    const keyd_t *K = &KEYS[kd];
    const ent_t *e;
    int r, ty = tok_type(t, n, &r, K->minor), i, lo = -1;
    c->root = (uint8_t)((K->key + r) % 12);
    c->type = (uint8_t)ty;
    for (e = K->e; e->tok; e++)
        if (eq_n(t, e->tok, n)) {
            shape_parse(e->sh, c->f);
            break;
        }
    if (!e->tok && !barre(c->root, ty, K->dropd, c->f))
        return 0;
    for (i = 0; i < 6 && lo < 0; i++)
        if (c->f[i] >= 0)
            lo = i;
    c->bass = (uint8_t)((open_of(lo, K->dropd) + c->f[lo]) % 12);
    return 1;
}

/* ------------------------------------------------- the curated pieces --- */
/* Progressions as a guitarist's lead sheet: bars split by "|", each bar's tokens sharing it equally ("." holds the
 * one before). Sections are eight bars: an A that opens (to the dominant), an A that closes, a B. */
typedef struct {
    const char *a1, *a2, *b;
    uint8_t bpar;                                /* B in the parallel key (minor <-> major) */
} form_t;
/* PRELUDE: arpeggios; the top voice comes from the shapes (pedals and open strings ringing) */
static const form_t PRE_MIN[] = {
    {"i | iadd9 | VImaj7_p | V7_p | iv_p | VImaj7 | ii7b5 V7 | i",
     "i | iv | VII7 | III | VI | ii7b5 | V7 | i", "III | VII7 | III | VI | iv | ii7b5 | V7 | V7", 0},
    {"i | V7_p | i | iv_p | VImaj7_p | ii7b5 | V7_p | i",
     "i | iadd9 | VImaj7_p | V7_p | iv_p | VImaj7 | ii7b5 V7 | i",
     "VI | VImaj7 | iv | iv6 | i_5 | II7 | V7 | V7", 0},
};
static const form_t PRE_MAJ[] = {
    {"I | Imaj7 | IV_p | V7_p | vi | IV | ii7 V7 | I", "I | vi | ii | V7 | iii | vi | ii7 V7 | I",
     "vi | iii | IV | I | ii7 | II7 | V7sus | V7", 0},
    {"I | V7_p | I | IV_p | Iadd9 | IV | V7_p | I", "I | Imaj7 | IV_p | V7_p | vi | IV | ii7 V7 | I",
     "IV | iv | I_5 | VI7 | ii | II7 | V7sus | V7", 0},
};
/* TREMOLO, 3/4 (or 4/4): a singing tune repeated a-m-i over the thumb */
static const form_t TRE_MIN[] = {
    {"i | iv | V7 | i | VI | iv | V7 | V7", "i | iv | V7 | i | VI | ii7b5 | V7 | i",
     "I | IV | V7 | I | vi | II7 | V7 | I", 1},
    {"i | i | iv | iv | V7 | V7 | i | V7", "i | i | iv | iv | VI | ii7b5 | V7 | i",
     "III | VII7 | III | VI | iv | ii7b5 | V7 | V7", 0},
};
static const form_t TRE_MAJ[] = {
    {"I | vi | IV | V7 | I | IV | ii7 | V7", "I | vi | ii | V7 | I | IV | V7 | I",
     "i | iv | V7 | i | VI | ii7b5 | V7 | V7", 1},
};
/* WALTZ, 3/4 */
static const form_t WAL_MIN[] = {
    {"i | V7 | V7 | i | iv | i_5 | II7 | V7", "i | V7 | V7 | i | I7 | iv | V7 | i",
     "III | III | VII7 | VII7 | III | VI | ii7b5 | V7", 0},
    {"i | iv | VII7 | III | VI | ii7b5 | V7 | V7", "i | iv | VII7 | III | VI | ii7b5 | V7 | i",
     "I | IV | V7 | I | vi | II7 | V7 | V7", 1},
};
static const form_t WAL_MAJ[] = {
    {"I | IV | V7 | I | vi | II7 | V7 | V7", "I | IV | V7 | I | I7 | IV | V7 | I",
     "vi | III7 | vi | vi | ii | V7 | I | V7", 0},
    {"I | I | V7 | V7 | V7 | V7 | I | I", "I | I7 | IV | iv | I_5 | II7 | V7 | I",
     "vi | III7 | vi | VI7 | ii | V7 | I | V7", 0},
};
/* HABANERA, 2/4 */
static const form_t HAB_MIN[] = {
    {"i | i | iv | iv | i | i | V7 | V7", "i | i | bII | bII | V7 | V7 | i | i", "I | I | V7 | V7 | IV | I | V7 | V7", 1},
    {"i | i | V7 | V7 | V7 | V7 | i | i", "i | i | iv | iv | V7 | V7 | i | i",
     "III | III | VII7 | VII7 | VI | VI | V7 | V7", 0},
};
/* MILONGA, 4/4 in 3-3-2 (the B with the tune in the bass) */
static const form_t MIL_MIN[] = {
    {"i | i | V7 | V7 | V7 | V7 | i | i", "i | I7 | iv | iv | VI | V7 | i | i", "iv | iv | i | i | V7 | V7 | i | V7", 0},
    {"i | i | iv | iv | V7 | V7 | i | i", "i | I7 | iv | iv | i_5 | V7 | i | i", "iv | iv | i | i | VI | V7 | i | V7", 0},
};
/* CHORO, 2/4 */
static const form_t CHO_MIN[] = {
    {"i | i | V7 | V7 | V7 | V7 | i | I7", "iv | #ivo7 | i_5 | II7 | V7 | V7 | i | i",
     "III | III | VII7 | VII7 | VII7 | VII7 | III | V7", 0},
};
static const form_t CHO_MAJ[] = {
    {"I | #io7 | ii | V7 | I | VI7 | ii | V7", "I | I7 | IV | iv | I_5 | VI7 | ii V7 | I",
     "vi | III7 | vi | vi | II7 | II7 | V | V7", 0},
};
/* ETUDE: classical periods (the B on the dominant, or the relative major) */
static const form_t ETU_MAJ[] = {
    {"I | V7 | I | V | I | IV | II7 | V", "I | V7 | I | IV | ii | I_5 V7 | I | I", "V | II7 | V | II7 | vi | II7 | V | V7", 0},
    {"I | IV | V7 | I | vi | ii | V7 | V", "I | IV | V7 | vi | ii | I_5 V7 | I | I", "V | II7 | V | V | vi | III7 | vi | V7", 0},
};
static const form_t ETU_MIN[] = {
    {"i | V7 | i | V | VI | iv | II7 | V", "i | V7 | i | iv | VI | i_5 V7 | i | i",
     "III | VII7 | III | VII7 | VI | iv | ii7b5 V7 | V7", 0},
};
/* the close: two bars to the cadence (the preludes a pedal), then the last chord */
static const char *const TAG_MIN = "iv | V7", *const TAG_MAJ = "IV | V7";
static const char *const TAG_PMIN = "i | iv_p | i | V7_p", *const TAG_PMAJ = "I | IV_p | I | V7_p";

/* ------------------------------------------------------------- styles --- */
/* the user's ten (Tempo Density Tone Rubato, Dynamics Vibrato Ring Squeak, Body Width) and the style's own: its
 * idiom, a variant (Prelude: 0 4/4 eighths, 1 3/4 campanella; Tremolo: 0 3/4, 1 4/4; Waltz: 0 Paraguayan, 1
 * Venezuelan (3/4 and 6/8); Habanera: 0 drop D, 1 brighter; Milonga: 0, 1 with the thumb busier; Choro: 0 minor, 1
 * major; Etude: 0 a tune over an arpeggio, 1 in sixths), the keys it likes (KM bits), the capo's top fret (a
 * piece takes 0 or up to it) and the room's size */
typedef struct {
    const char *name;
    int8_t v[P_NSTYLE];
    uint8_t idiom, var;
    uint16_t keys;
    uint8_t capo, room;
} style_t;
static const style_t STYLES[EN_NSTYLES] = {
    /*                   Tem Den Ton Rub  Dyn Vib Rng Sqk  Bdy Wid   idiom       var  keys                                 capo room */
    {"Fan Bracing",      {58, 50, 40, 55, 55, 40, 70, 35, 35, 50}, ID_PRELUDE, 0, KM(KD_EM) | KM(KD_AM) | KM(KD_DM), 0, 45},
    {"Bone Saddle",      {64, 55, 50, 45, 50, 35, 80, 30, 60, 55}, ID_PRELUDE, 1, KM(KD_E) | KM(KD_D) | KM(KD_EM), 2, 50},
    {"Fountain Ledge",   {56, 50, 45, 55, 60, 50, 55, 30, 45, 50}, ID_TREM, 0, KM(KD_AM) | KM(KD_EM), 0, 50},
    {"Courtyard Swifts", {50, 45, 50, 60, 55, 55, 55, 30, 55, 55}, ID_TREM, 1, KM(KD_A) | KM(KD_EM) | KM(KD_AM), 2, 55},
    {"Lace Mantilla",    {76, 45, 40, 60, 55, 55, 55, 35, 30, 50}, ID_WALTZ, 0, KM(KD_EM) | KM(KD_AM) | KM(KD_D) | KM(KD_E), 0, 45},
    {"Cuatro on a Nail", {96, 55, 55, 40, 60, 40, 45, 30, 60, 50}, ID_WALTZ, 1, KM(KD_EM) | KM(KD_AM) | KM(KD_A) | KM(KD_D), 2, 40},
    {"Shuttered Balcony",{62, 45, 40, 60, 55, 55, 50, 35, 35, 50}, ID_HAB, 0, KM(KD_DM), 0, 50},
    {"Cigar Box Lid",    {68, 55, 55, 45, 60, 45, 50, 30, 55, 55}, ID_HAB, 1, KM(KD_AM) | KM(KD_EM), 2, 45},
    {"Mate Gourd",       {64, 45, 35, 55, 55, 50, 55, 45, 25, 45}, ID_MIL, 0, KM(KD_EM) | KM(KD_AM), 0, 40},
    {"Wire Fence Posts", {70, 60, 45, 45, 55, 45, 50, 40, 40, 50}, ID_MIL, 1, KM(KD_AM) | KM(KD_EM), 2, 45},
    {"Seventh String",   {62, 50, 40, 55, 55, 55, 50, 40, 35, 50}, ID_CHORO, 0, KM(KD_AM) | KM(KD_DM) | KM(KD_EM), 0, 45},
    {"Corner Botequim",  {66, 55, 50, 50, 55, 50, 50, 35, 50, 55}, ID_CHORO, 1, KM(KD_G) | KM(KD_C), 2, 45},
    {"Nail File",        {84, 55, 55, 40, 55, 35, 45, 30, 55, 50}, ID_ETUDE, 0, KM(KD_C) | KM(KD_G) | KM(KD_A) | KM(KD_EM), 0, 40},
    {"Footstool",        {72, 50, 45, 45, 55, 40, 50, 30, 45, 50}, ID_ETUDE, 1, KM(KD_C) | KM(KD_AM) | KM(KD_G) | KM(KD_A), 0, 45},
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
static const char *const IDIOM_NAME[ID_N] = {"Prelude", "Tremolo", "Waltz", "Habanera", "Milonga", "Choro", "Study"};
const char *en_idiom_name(int id) { return IDIOM_NAME[(unsigned)id < ID_N ? id : 0]; }

/* the tune's bars: notes as (onset, length) in ticks, 12 a beat */
typedef struct {
    uint8_t n;
    uint8_t on[6], du[6];
} rhy_t;
static const rhy_t R34[] = {        /* 3/4 */
    {1, {0}, {36}}, {2, {0, 24}, {24, 12}}, {2, {0, 12}, {12, 24}}, {3, {0, 12, 24}, {12, 12, 12}},
    {3, {0, 18, 24}, {18, 6, 12}}, {4, {0, 12, 18, 24}, {12, 6, 6, 12}}, {2, {12, 24}, {12, 12}},
    {4, {0, 6, 12, 24}, {6, 6, 12, 12}}, {3, {0, 24, 30}, {24, 6, 6}},
};
static const rhy_t R68[] = {        /* a 3/4 bar felt as 6/8 (the Venezuelan waltz's other bar) */
    {2, {0, 18}, {18, 18}}, {3, {0, 12, 18}, {12, 6, 18}}, {4, {0, 6, 12, 18}, {6, 6, 6, 18}}, {3, {0, 6, 18}, {6, 12, 18}},
    {1, {0}, {36}},
};
static const rhy_t R24[] = {        /* 2/4: habanera and choro */
    {1, {0}, {24}}, {2, {0, 12}, {12, 12}}, {3, {0, 9, 12}, {9, 3, 12}}, {3, {0, 4, 8}, {4, 4, 16}},
    {3, {0, 8, 16}, {8, 8, 8}}, {4, {0, 6, 12, 18}, {6, 6, 6, 6}}, {3, {0, 6, 12}, {6, 6, 12}}, {2, {6, 12}, {6, 12}},
    {4, {0, 3, 6, 12}, {3, 3, 6, 12}}, {3, {0, 18, 21}, {18, 3, 3}},
};
static const uint16_t R24_HAB = 0x7Fu, R24_CHO = 0x3E7u;   /* which of them each idiom uses (bit i) */
static const rhy_t R44[] = {        /* 4/4 */
    {1, {0}, {48}}, {2, {0, 24}, {24, 24}}, {2, {0, 36}, {36, 12}}, {3, {0, 12, 24}, {12, 12, 24}},
    {3, {0, 18, 24}, {18, 6, 24}}, {4, {0, 12, 18, 24}, {12, 6, 6, 24}}, {2, {12, 24}, {12, 24}},
    {4, {0, 6, 12, 24}, {6, 6, 12, 24}}, {3, {0, 24, 36}, {24, 12, 12}},
};
static const rhy_t RMIL[] = {       /* milonga: 3-3-2 */
    {3, {0, 18, 36}, {18, 18, 12}}, {2, {0, 18}, {18, 30}}, {1, {0}, {48}}, {4, {0, 12, 18, 36}, {12, 6, 18, 12}},
    {3, {0, 24, 36}, {24, 12, 12}}, {4, {0, 6, 18, 36}, {6, 12, 18, 12}}, {2, {18, 36}, {18, 12}},
};

/* -------------------------------------------------------------- titles --- */
static const char *const T_ADJ[] = {
    "slow", "borrowed", "quiet", "small", "second", "patient", "distant", "little", "shaded", "open", "tender",
    "lonely", "early", "unsent", "whitewashed", "sleepy", "old", "simple", "low", "paper", "silver", "faded"};
static const char *const T_NOUN[] = {
    "courtyard", "balcony", "oranges", "well", "shutters", "tiles", "swallows", "fountain", "letter", "staircase",
    "lemon tree", "bell tower", "doorway", "ferry", "olive grove", "chapel", "hammock", "rooftop", "postcard",
    "window box", "cloister", "almond tree", "station", "plaza"};
static const char *const T_NAME[] = {"lucia", "ines", "teresa", "rosa", "elena", "amparo", "julia", "carmela",
                                     "dolores", "ana", "pilar", "graciela", "marisol", "consuelo"};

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
    const char *nm = T_NAME[(h >> 16) % (uint32_t)NA(T_NAME)];
    int f = (int)((h >> 24) % 3u);
    static const char *const ID[ID_N] = {"prelude", "memory", "waltz", "habanera", "milonga", "choro", "study"};
    const char *w = ID[(unsigned)idiom < ID_N ? idiom : 0];
    if (f == 0 && (idiom == ID_WALTZ || idiom == ID_CHORO))
        put_s(put_s(put_s(put_s(b, w), " for "), ""), nm);
    else if (f == 0 && idiom == ID_TREM)
        put_s(put_s(b, "memory of the "), n);
    else if (f == 0)
        put_s(put_s(put_s(put_s(b, w), " of the "), ""), n);
    else if (f == 1)
        put_s(put_s(put_s(put_s(b, a), " "), ""), idiom == ID_TREM ? "tremolo" : w);
    else
        put_s(put_s(put_s(put_s(b, "the "), n), " "), idiom == ID_TREM ? "tremolo" : w);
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
volatile uint8_t en_playing, en_phase, en_repeat_on, en_key, en_minor, en_idiom, en_meter = 4, en_bpm = 60;
volatile uint8_t en_capo, en_dropd, en_section = 'I', en_pass, en_npass;
volatile uint32_t en_track_no, en_track_seed, en_seed_base = 0x4E594C4Fu, en_track_ms, en_track_len_ms;
volatile uint16_t en_chord_pcs;
volatile uint8_t en_voices;
volatile float en_vu_l, en_vu_r;
volatile float en_part_peak[4];
volatile uint32_t en_now_ms, en_notes_played, en_tracks_played;
volatile en_logn_t EN_LOG[EN_NLOG];
volatile uint32_t en_log_w;
volatile en_chl_t EN_CHL[EN_NCH];
volatile uint32_t en_ch_w;
#ifdef EN_HOST
void (*en_dbg_note)(int bar, int tick, int note, float vel, int role, int dur_ticks, int str);
void (*en_dbg_chord)(int bar, int tick, int root_pc, int type, int bass_pc, uint16_t pcs, uint16_t scale,
                     const int8_t *fret);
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

static inline float mtof(float n) { return 440.0f * fm_exp2f((n - 69.0f) * (1.0f / 12.0f)); }
static inline float tau(float sec) { return fm_expf(-1.0f / (sec * EN_SR)); }
static inline float onepole(float fc) { return 1.0f - fm_expf(-FM_TWO_PI * fc / EN_SR); }

/* ------------------------------------------------------------ the strings --- */
/* A nylon string: a delay line a period long, read between samples (so its pitch can glide), through a one-pole
 * loss filter whose pole falls with the pitch (the treble strings mellow as fast, in time, as the basses), the loop's
 * gain setting the fundamental's ring. A pluck fills the line with the string's shape as the finger lets it go: a
 * triangle peaking where it was plucked, rounded by the flesh and edged by the nail. Each voice is a string
 * sounding; a new note on a string stops what it was ringing. */
#define NV 14
#define DL 1024
#define BLK 256
enum { F_REST = 1, F_HARM = 2, F_HELD = 4, F_SLIDE = 8, F_SLUR = 16, F_RASG = 32, F_THUMB = 64 };
typedef struct {
    float len, len_t, glide;                     /* the line's length, where it glides to, and how fast (per sample) */
    float c, g, lp;                              /* the loss filter (1 - pole), the loop's gain, its state */
    float gl, gr, amp;
    float vph, vinc, vdep, vamt, vk;             /* the vibrato: phase, rate, depth, how far in, its rise */
    float lvl;
    int32_t gate;                                /* samples the note is held; < 0 held by the player; 0 let go */
    uint32_t log, age;
    uint16_t w;
    uint8_t on, str, fret, note, part, player, damped, held, harm;
} gv_t;
static gv_t gv[NV];
static float gdl[NV][DL] EN_POOL;
static uint32_t gv_clock;
static int capo, dropd;                          /* the piece's capo and tuning */

static void log_off(gv_t *v)
{
    if (en_log_w - v->log <= EN_NLOG && EN_LOG[v->log % EN_NLOG].off == 0u)
        EN_LOG[v->log % EN_NLOG].off = en_now_ms ? en_now_ms : 1u;
}
/* a string stopped: the loop's gain down (tau s to 1/e), the tone darker */
static void damp(gv_t *v, float t)
{
    float k = fm_expf(-v->len / (t * EN_SR));
    if (k < v->g)
        v->g = k;
    v->c *= 0.75f;
    if (!v->damped)
        log_off(v);
    v->damped = 1;
    v->gate = 0;
    v->held = 0;
}

/* the loss filter's pole for a pitch (r: how fast the highs go), its gain and phase delay at the fundamental */
static void loss(float f0, float k, float *c_out, float *gain_out, float *pd_out)
{
    float r = k / f0, a = ((2.0f * r + 1.0f) - fm_sqrtf(4.0f * r + 1.0f)) / (2.0f * r), w = FM_TWO_PI * f0 / EN_SR;
    float cw = fm_cosf(w), sw = fm_sinf(w), den = 1.0f - a * cw, x;
    *c_out = 1.0f - a;
    *gain_out = (1.0f - a) / fm_sqrtf(1.0f - 2.0f * a * cw + a * a);
    x = a * sw / den;                            /* atan(x) / w: the filter's delay at f0 */
    *pd_out = (x - x * x * x * (1.0f / 3.0f) + x * x * x * x * x * 0.2f) / w;
}

static void voice_log(gv_t *v, float vel, float t60)
{
    volatile en_logn_t *l = &EN_LOG[en_log_w % EN_NLOG];
    l->on = en_now_ms ? en_now_ms : 1u;
    l->off = 0u;
    l->tau = (uint16_t)fm_minf(t60 * (1000.0f / 6.9078f), 60000.0f);
    l->note = v->note;
    l->vel = (uint8_t)(fm_clampf(vel, 0.0f, 1.0f) * 127.0f);
    l->str = v->str;
    l->fret = v->fret;
    l->part = v->part;
    l->harm = v->harm;
    v->log = en_log_w;
    BARRIER();
    en_log_w = en_log_w + 1u;
}

static float vib_depth(void) { return 0.0055f * pf(P_VIB); }

/* a note on string str (6: the keys), sounding pitch note */
static void pluck(int str, int note, int fret, float vel, int32_t gate, int part, int flags)
{
    gv_t *v = 0;
    int i, held = (flags & F_HELD) != 0, harm = (flags & F_HARM) != 0;
    float f0, t60, cc, hg, pd, len, kl, beta, fc, cs, nz, amp, lo = 1e9f;
    if (str < 6 && (flags & (F_SLIDE | F_SLUR))) {   /* the same string, the finger moving: no new pluck */
        gv_t *best = 0;
        for (i = 0; i < NV; i++)
            if (gv[i].on && !gv[i].player && gv[i].str == str && !gv[i].harm && (!best || gv[i].age > best->age))
                best = &gv[i];
        if (best && best->lvl > 0.004f) {
            float nl, nc, ng, npd;
            f0 = mtof((float)note);
            loss(f0, (str <= 2 ? 30.0f : 45.0f) * (1.25f - 0.6f * pf(P_TONE)), &nc, &ng, &npd);
            nl = EN_SR / f0 - npd;
            if (!best->damped)
                log_off(best);
            best->len_t = fm_clampf(nl, 4.0f, (float)(DL - 4));
            best->glide = (best->len_t - best->len) / ((flags & F_SLIDE ? 0.075f : 0.004f) * EN_SR);
            t60 = fm_clampf(9.0f * fm_exp2f(-((float)(note - capo) - 40.0f) * (1.0f / 20.0f)), 1.8f, 10.0f);
            best->g = fm_expf(-6.9078f / (t60 * f0)) / ng;
            best->c = nc;
            best->damped = 0;
            best->held = (uint8_t)held;
            best->gate = gate;
            best->note = (uint8_t)note;
            best->fret = (uint8_t)fret;
            best->part = (uint8_t)part;
            best->vamt = 0.0f;
            best->age = gv_clock++;
            if (flags & F_SLUR)                  /* a pull-off or hammer: a little new energy */
                best->amp *= 1.04f;
            voice_log(best, vel, t60);
            en_notes_played++;
            return;
        }
    }
    for (i = 0; i < NV; i++)                     /* the string plucked again: what it rang, stopped by the finger */
        if (gv[i].on && ((str < 6 && !gv[i].player && gv[i].str == str) || (str >= 6 && gv[i].player &&
                                                                              gv[i].note == note)) && !gv[i].damped)
            damp(&gv[i], 0.012f);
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
    if (v->on && !v->damped)
        log_off(v);
    vel = fm_clampf(vel, 0.02f, 1.0f);
    f0 = mtof((float)note);
    /* the string's loss: the wound basses keep more of their highs; Tone brightens all */
    kl = (str <= 2 ? 30.0f : 45.0f) * (1.25f - 0.6f * pf(P_TONE)) * (harm ? 0.35f : 1.0f) * (flags & F_THUMB ? 1.2f : 1.0f);
    loss(f0, kl, &cc, &hg, &pd);
    t60 = fm_clampf(9.0f * fm_exp2f(-((float)(note - capo) - 40.0f) * (1.0f / 20.0f)), 1.8f, 10.0f) * (harm ? 1.4f : 1.0f);
    len = fm_clampf(EN_SR / f0 - pd, 4.0f, (float)(DL - 4));
    v->len = v->len_t = len;
    v->glide = 0.0f;
    v->c = cc;
    v->g = fm_expf(-6.9078f / (t60 * f0)) / hg;
    v->lp = 0.0f;
    /* the pluck: where (near the bridge brighter), the flesh's rounding (fc) and the nail's edge (nz) */
    {
        float tone = pf(P_TONE);
        int n = (int)len + 2, k;
        uint16_t w = v->w;
        float *d = gdl[v - gv], s = 0.0f, mean = 0.0f, pk = 0.0f;
        beta = (flags & F_REST ? 0.2f : flags & F_THUMB ? 0.22f : 0.15f) - 0.06f * tone + 0.02f * frand();
        fc = (1500.0f + 5000.0f * tone + 3500.0f * vel) * (flags & F_THUMB ? 0.6f : 1.0f) * (flags & F_RASG ? 1.6f : 1.0f) *
             (flags & F_REST ? 0.85f : 1.0f);
        cs = onepole(fm_minf(fc, 16000.0f));
        nz = (0.04f + 0.18f * tone) * vel * (flags & F_THUMB ? 0.3f : 1.0f) * (flags & F_RASG ? 2.0f : 1.0f);
        if (n > DL - 2)
            n = DL - 2;
        for (k = 0; k < n; k++) {                /* the shape, rounded as it goes */
            float x = ((float)k + 0.5f) / (float)n, tri;
            if (harm)                            /* touched at a node: the string's one mode */
                tri = fm_sinf(FM_TWO_PI * x) + 0.08f * fm_sinf(2.0f * FM_TWO_PI * x);
            else {
                tri = x < beta ? x / beta : (1.0f - x) / (1.0f - beta);
                tri += nz * noise();
            }
            s += (tri - s) * (harm ? 1.0f : cs);
            d[(uint16_t)(w - n + k) & (DL - 1)] = s + (harm ? 0.0f : 0.3f * nz * noise());   /* (the nail's click unrounded) */
            mean += d[(uint16_t)(w - n + k) & (DL - 1)];
        }
        mean /= (float)n;
        for (k = 0; k < n; k++) {
            float *p = &d[(uint16_t)(w - n + k) & (DL - 1)];
            *p -= mean;
            pk = fm_maxf(pk, fm_fabsf(*p));
        }
        amp = (0.05f + 0.95f * fm_powf(vel, 1.5f)) / (pk > 1e-6f ? pk : 1.0f);
        amp *= harm ? 0.5f : flags & F_REST ? 1.12f : 1.0f;
        amp *= 1.0f - 0.25f * fm_clampf(((float)(note - capo) - 64.0f) / 24.0f, 0.0f, 1.0f);   /* the top a bit softer */
        v->amp = amp;
    }
    {                                            /* where it sits: the basses a little left, the trebles right */
        float p = fm_clampf(((float)(note - capo) - 55.0f) * (1.0f / 30.0f), -0.45f, 0.45f) * (0.3f + 1.4f * pf(P_WIDTH));
        v->gl = 0.62f * (1.0f - p);
        v->gr = 0.62f * (1.0f + p);
    }
    v->vph = frand();
    v->vinc = (4.6f + 1.6f * frand()) / EN_SR;
    v->vdep = (part == 0 && !harm) ? vib_depth() : 0.0f;
    v->vamt = 0.0f;
    v->vk = 1.0f / (0.35f * EN_SR);
    v->lvl = 1.0f;
    v->gate = gate;
    v->held = (uint8_t)held;
    v->note = (uint8_t)note;
    v->str = (uint8_t)(str < 6 ? str : 6);
    v->fret = (uint8_t)(fret < 0 ? 0 : fret);
    v->on = 1;
    v->player = (uint8_t)(str >= 6);
    v->part = (uint8_t)part;
    v->damped = 0;
    v->harm = (uint8_t)harm;
    v->age = gv_clock++;
    voice_log(v, vel, t60);
    en_notes_played++;
}
static void key_off_player(int note)
{
    int i;
    for (i = 0; i < NV; i++)
        if (gv[i].on && gv[i].player && gv[i].note == note && gv[i].gate < 0)
            damp(&gv[i], 0.15f);
}

/* the open strings ringing in sympathy: a line each, fed by the guitar while no finger is on that string */
static float sy_d[6][DL] EN_POOL;
static float sy_len[6], sy_g[6], sy_c[6], sy_lp[6], sy_in[6];
static uint16_t sy_w[6];
static void sym_tune(void)
{
    int s, k;
    for (s = 0; s < 6; s++) {
        float f0 = mtof((float)(open_of(s, dropd) + capo)), cc, hg, pd;
        loss(f0, s <= 2 ? 240.0f : 330.0f, &cc, &hg, &pd);
        sy_len[s] = fm_clampf(EN_SR / f0 - pd, 4.0f, (float)(DL - 4));
        sy_c[s] = cc;
        sy_g[s] = fm_expf(-6.9078f / (3.5f * f0)) / hg;
        sy_lp[s] = 0.0f;
        for (k = 0; k < DL; k++)
            sy_d[s][k] = 0.0f;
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
enum { E_NOTE, E_CHORD, E_SQUEAK };
typedef struct {
    int32_t wait, gate;
    float vel;
    uint16_t pcs;
    uint8_t type, note, used, role, str, fret, flags;
    int8_t f[6];
    uint8_t root, ctype, bass;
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
            e->flags = 0;
            ev_n++;
            return e;
        }
    return 0;
}

/* ------------------------------------------------------------ the piece --- */
/* a bar of the form: its slots (one to four, the bar shared equally), each a chord (or the one before held), its
 * section ('A', 'B') and place in it, the key its chords are in (0 the piece's, 1 the parallel) */
typedef struct {
    ch_t c[4];
    uint8_t ns, kind, bis, slen, ain, closed, kd;
    uint8_t same[4];
} bar_t;
#define FMAX 40
static bar_t form[FMAX], intro_b[2], tag_b[4];
static struct {
    int idiom, var, kd, pkd, minor, rsize;
    int meter, tbar;                             /* beats a bar, ticks a bar */
    float spt;                                   /* samples a tick (at the piece's tempo) */
    int bar, nbars, intro, coda, ended, flen, npass, body, ntag, nin;
    float drift;
    ch_t fin;                                    /* the last chord */
    int fin_kd;
    /* the bar now: its chords, where they start; the key they are in */
    ch_t ch[4];
    int at[5], nc, bkd, pass, sec;
    ch_t prev;
    int prev_ok;
    /* the tune */
    int mlo, mhi, mlo0, mhi0, mprev, mprev2, mleap, mres;
    int theme_r[4], theme_n[4][6], theme_ok;
    int shape;
    float centre;
    int last_on, last_du, mstr, hold_str, hold_to;
    int lbass;
    int six8, bord, rasg, pic, ptune;
} pc;

static int gopen(int s) { return open_of(s, dropd); }
static int sh_lo(const ch_t *c)                  /* the lowest string the shape sounds */
{
    int s;
    for (s = 0; s < 5; s++)
        if (c->f[s] >= 0)
            return s;
    return 5;
}
static uint16_t rot(uint16_t iv, int r)          /* a chord type's intervals on a root: pitch classes */
{
    uint32_t m = (uint32_t)iv << ((r % 12 + 12) % 12);
    return (uint16_t)((m | m >> 12) & 0xFFFu);
}
static uint16_t ch_pcs(const ch_t *c) { return rot(CT[c->type].iv, c->root); }
static uint16_t key_scale(int kd)
{
    static const uint16_t MAJ = 0xAB5u, MIN = 0x5ADu;   /* 0 2 4 5 7 9 11; 0 2 3 5 7 8 10 */
    return rot(KEYS[kd].minor ? MIN : MAJ, KEYS[kd].key);
}
/* the line's notes over a chord: the key's scale, the chord's own notes put in (each pushing out the scale's
 * neighbours a semitone off: the leading note over V7, the raised third of a borrowed major) */
static uint16_t ch_scale(const ch_t *c, int kd)
{
    uint16_t key = key_scale(kd), sc = key, m = ch_pcs(c);
    int p, root = c->root, rdia = key >> root & 1u;
    for (p = 0; p < 12; p++)
        if ((m >> p & 1u) && !(key >> p & 1u)) {
            int raised;                          /* the degree it alters: a sharp pushes out the note below */
            if (rdia) {
                int iv = (p - root + 12) % 12, k, q = root, j;
                k = iv <= 2 ? 1 : iv <= 4 ? 2 : iv == 5 ? 3 : iv <= 8 ? 4 : iv == 9 ? (c->type == T_DIM7 ? 6 : 5) : 6;
                for (j = 0; j < k; j++) {        /* k steps up the key's scale */
                    q = (q + 1) % 12;
                    while (!(key >> q & 1u))
                        q = (q + 1) % 12;
                }
                raised = q == (p + 11) % 12;
            } else
                raised = c->type == T_DIM7;      /* the borrowed flat chords; the diminished sevenths sharp */
            sc = (uint16_t)((sc & ~(1u << (raised ? (p + 11) % 12 : (p + 1) % 12))) | 1u << p);
        }
    return sc;
}
static uint16_t sounding(uint16_t m)             /* pitch classes as the capo makes them sound */
{
    return rot(m, capo);
}

/* the bar's time: samples from its start to a tick, the bar slowing through (rit) */
static float bar_spt, bar_rit;
static int32_t at_tick(float t) { return (int32_t)((t + bar_rit * t * t / (2.0f * (float)pc.tbar)) * bar_spt); }
static int32_t dur(float from, float len) { return at_tick(from + len) - at_tick(from); }
static int32_t hum(float ms) { return (int32_t)((frand() * 2.0f - 1.0f) * ms * 44.1f * (0.3f + pf(P_RUBATO))); }
static int32_t ms_s(float ms) { return (int32_t)(ms * 44.1f); }

/* loudness: lo .. hi by Dynamics, x 0..1 the music's level here */
static float loud(float x)
{
    float d = pf(P_DYN), lo = 0.25f + 0.1f * (1.0f - d), hi = lo + 0.15f + 0.5f * d;
    return fm_clampf(lo + (hi - lo) * x, 0.05f, 1.0f) * (0.94f + 0.12f * frand());
}

/* a note: string str, its fret (or where a harmonic is touched) and its pitch on the guitar (the capo added here) */
static void note_at(float tick, int str, int fret, int pitch, float vel, float len, int role, int32_t extra, int flags)
{
    int32_t a = at_tick(tick) + extra, g = dur(tick, len);
    ev_t *e;
    if (str < 0 || str > 5 || fret < 0 || fret > 14)
        return;
#ifdef EN_HOST
    if (en_dbg_note)
        en_dbg_note(cur_bar, (int)tick, pitch + capo, vel, role, (int)len, str);
#endif
    if (!(e = sched(E_NOTE, a)))
        return;
    e->note = (uint8_t)(pitch + capo);
    e->vel = vel;
    e->gate = (flags & F_HELD) ? 0 : (g < 600 ? 600 : g);
    e->role = (uint8_t)role;
    e->str = (uint8_t)str;
    e->fret = (uint8_t)fret;
    e->flags = (uint8_t)flags;
}
static void fret_note(float tick, int str, int fret, float vel, float len, int role, int32_t extra, int flags)
{
    note_at(tick, str, fret, gopen(str) + fret, vel, len, role, extra, flags);
}

/* the left hand takes a new shape (a moment before the right hand plays it): what no longer fits is stopped. A
 * slide along a wound string squeaks, now and then */
static void chord_at(float tick, const ch_t *c)
{
    ev_t *e;
    int32_t a = at_tick(tick) - ms_s(14.0f);
    int s;
#ifdef EN_HOST
    if (en_dbg_chord) {                          /* (a pedal under the shape counts as its scale) */
        uint16_t shp = 0;
        for (s = 0; s < 6; s++)
            if (c->f[s] >= 0)
                shp |= (uint16_t)(1u << ((gopen(s) + c->f[s]) % 12));
        en_dbg_chord(cur_bar, (int)tick, (c->root + capo) % 12, c->type, c->bass != c->root ? (c->bass + capo) % 12 : -1,
                     sounding(ch_pcs(c)), sounding(ch_scale(c, pc.bkd) | shp), c->f);
    }
#endif
    if (pc.prev_ok && trand() < pf(P_SQUEAK) * 0.8f) {   /* the hand moves along a wound string */
        int best = -1, mv = 2;
        for (s = 0; s < 3; s++) {
            int a0 = pc.prev.f[s], a1 = c->f[s];
            if (a0 > 0 && a1 > 0 && iabs(a1 - a0) > mv) {
                mv = iabs(a1 - a0);
                best = s;
            }
        }
        if (best >= 0 && (e = sched(E_SQUEAK, a - ms_s(30.0f)))) {
            e->str = (uint8_t)best;
            e->vel = fm_minf(0.3f + 0.12f * (float)mv, 1.0f) * (0.6f + 0.4f * frand());
            e->fret = (uint8_t)(pc.prev.f[best] < c->f[best]);   /* up the neck, or down */
        }
    }
    pc.prev = *c;
    pc.prev_ok = 1;
    if (!(e = sched(E_CHORD, a)))
        return;
    e->pcs = sounding(ch_pcs(c));
    e->root = (uint8_t)((c->root + capo) % 12);
    e->ctype = c->type;
    e->bass = (uint8_t)(c->bass != c->root ? (c->bass + capo) % 12 : 0xFF);
    for (s = 0; s < 6; s++)
        e->f[s] = c->f[s];
}

/* ------------------------------------------------------- the right hand --- */
/* the chord at a tick of the bar */
static const ch_t *ch_at(float tick)
{
    int k = 0;
    while (k + 1 < pc.nc && (float)pc.at[k + 1] <= tick)
        k++;
    return &pc.ch[k];
}
/* the strings the fingers find in the shape: above the bass, under the tune (top), at or above lo */
static int avail(const ch_t *c, int lo, int top, int *out)
{
    int s, n = 0, b = sh_lo(c);
    for (s = (b + 1 > lo ? b + 1 : lo); s <= top && s < 6; s++)
        if (c->f[s] >= 0)
            out[n++] = s;
    return n;
}
/* the thumb's other note: the fifth on the string below (open or low), else the next string up with the root or
 * fifth */
static int alt_bass(const ch_t *c, int top, int *fret)
{
    uint16_t iv = CT[c->type].iv;
    int b = sh_lo(c), fifth = (c->root + ((iv >> 7 & 1u) ? 7 : (iv >> 6 & 1u) ? 6 : 8)) % 12, s, fr;
    if (b > 0)
        for (fr = 0; fr <= 5; fr++)
            if ((gopen(b - 1) + fr) % 12 == fifth) {
                *fret = fr;
                return b - 1;
            }
    for (s = b + 1; s <= b + 2 && s <= top && s <= 3; s++)
        if (c->f[s] >= 0) {
            int p = (gopen(s) + c->f[s]) % 12;
            if (p == fifth || p == c->root) {
                *fret = c->f[s];
                return s;
            }
        }
    *fret = c->f[b];
    return b;
}

/* a pattern: what each finger plays when (ticks), its weight (x/100) */
enum { PR_P, PR_P2, PR_I, PR_M, PR_A, PR_CH };
typedef struct {
    uint8_t t, r, v;
} pe_t;
typedef struct {
    uint8_t n;
    pe_t e[12];
} pat_t;
static const pat_t PP44 = {8, {{0, PR_P, 85}, {6, PR_I, 50}, {12, PR_M, 52}, {18, PR_A, 60}, {24, PR_P2, 70},
                               {30, PR_I, 48}, {36, PR_M, 50}, {42, PR_A, 58}}};
static const pat_t PP44T = {12, {{0, PR_P, 85}, {4, PR_I, 46}, {8, PR_M, 48}, {12, PR_A, 58}, {16, PR_M, 46},
                                 {20, PR_I, 44}, {24, PR_P2, 70}, {28, PR_I, 46}, {32, PR_M, 48}, {36, PR_A, 56},
                                 {40, PR_M, 46}, {44, PR_I, 44}}};
static const pat_t PP44S = {5, {{0, PR_P, 85}, {12, PR_I, 48}, {18, PR_M, 50}, {24, PR_A, 58}, {36, PR_M, 48}}};
static const pat_t PP34 = {6, {{0, PR_P, 85}, {6, PR_I, 50}, {12, PR_M, 52}, {18, PR_A, 60}, {24, PR_M, 50},
                               {30, PR_I, 46}}};
static const pat_t PP34C = {9, {{0, PR_P, 85}, {4, PR_I, 46}, {8, PR_M, 48}, {12, PR_A, 58}, {16, PR_M, 46},
                                {20, PR_A, 52}, {24, PR_P2, 68}, {28, PR_M, 46}, {32, PR_A, 54}}};
static const pat_t PP34S = {4, {{0, PR_P, 85}, {12, PR_M, 50}, {18, PR_A, 58}, {24, PR_M, 48}}};
static const pat_t PW0 = {3, {{0, PR_P, 85}, {12, PR_CH, 50}, {24, PR_CH, 44}}};
static const pat_t PW0S = {2, {{0, PR_P, 85}, {12, PR_CH, 50}}};
static const pat_t PW0D = {5, {{0, PR_P, 85}, {12, PR_I, 46}, {18, PR_M, 48}, {24, PR_I, 44}, {30, PR_M, 46}}};
static const pat_t PW68 = {4, {{0, PR_P, 85}, {12, PR_CH, 48}, {18, PR_P2, 72}, {30, PR_CH, 46}}};
static const pat_t PW34V = {3, {{0, PR_P, 85}, {12, PR_CH, 50}, {24, PR_CH, 50}}};
static const pat_t PH = {4, {{0, PR_P, 85}, {9, PR_CH, 44}, {12, PR_P2, 70}, {18, PR_CH, 50}}};
static const pat_t PHS = {3, {{0, PR_P, 85}, {12, PR_P2, 70}, {18, PR_CH, 48}}};
static const pat_t PM = {6, {{0, PR_P, 85}, {12, PR_CH, 42}, {18, PR_P, 74}, {30, PR_CH, 42}, {36, PR_P2, 72},
                             {42, PR_CH, 38}}};
static const pat_t PMD = {8, {{0, PR_P, 85}, {6, PR_I, 40}, {12, PR_M, 42}, {18, PR_P, 74}, {24, PR_I, 40},
                              {30, PR_M, 42}, {36, PR_P2, 72}, {42, PR_CH, 40}}};
static const pat_t PMS = {4, {{0, PR_P, 85}, {12, PR_CH, 42}, {18, PR_P, 74}, {36, PR_P2, 72}}};
static const pat_t PMB = {3, {{12, PR_CH, 40}, {30, PR_CH, 40}, {42, PR_CH, 34}}};
static const pat_t PC = {4, {{0, PR_P, 82}, {6, PR_CH, 46}, {12, PR_P2, 70}, {18, PR_CH, 46}}};
static const pat_t PCD = {5, {{0, PR_P, 82}, {6, PR_CH, 46}, {9, PR_CH, 38}, {12, PR_P2, 70}, {18, PR_CH, 46}}};
static const pat_t PCR = {2, {{0, PR_P, 82}, {6, PR_CH, 44}}};
static const pat_t PE34 = {6, {{0, PR_P, 82}, {6, PR_I, 42}, {12, PR_M, 44}, {18, PR_I, 40}, {24, PR_M, 44},
                               {30, PR_I, 40}}};
static const pat_t PE34S = {4, {{0, PR_P, 82}, {12, PR_I, 42}, {18, PR_M, 42}, {24, PR_I, 40}}};
static const pat_t PE44 = {8, {{0, PR_P, 82}, {6, PR_I, 42}, {12, PR_M, 44}, {18, PR_I, 40}, {24, PR_P2, 68},
                               {30, PR_I, 42}, {36, PR_M, 44}, {42, PR_I, 40}}};
static const pat_t PE24S = {2, {{0, PR_P, 80}, {12, PR_P2, 62}}};
static const pat_t PE34X = {2, {{0, PR_P, 80}, {24, PR_P2, 60}}};

/* the accompaniment held under the shape, or let go after its length when Ring is low */
static int acc_flags(void) { return pf(P_RING) >= 0.35f ? F_HELD : 0; }
static float acc_len(float len) { return len * (1.0f + 4.0f * pf(P_RING)); }

/* the tune's bar as chosen: onsets, lengths, notes */
static struct {
    int n, on[6], du[6], note[6];
} tb;
static int mel_str(int n, int *fret);

/* a pattern over the bar's chords: lo the lowest string the fingers may use (the bass's tune above the thumb's) */
static void play_pat(const pat_t *p, float x, int lo, int top_mel)
{
    int i, has_a = 0;
    float base = loud(x);
    int32_t lag = ms_s(4.0f);
    for (i = 0; i < p->n; i++)
        has_a |= p->e[i].r == PR_A;
    for (i = 0; i < p->n; i++) {
        const pe_t *e = &p->e[i];
        float t = (float)e->t, vel = base * (float)e->v * 0.01f, len = (float)(i + 1 < p->n ? p->e[i + 1].t : pc.tbar) - t;
        const ch_t *c = ch_at(t);
        int top = (pc.hold_to > (int)t ? (pc.hold_str < top_mel ? pc.hold_str : top_mel) : top_mel) - 1, av[6], n, s, fr;
        int role = R_ARP, fl = acc_flags();
        if (top > 5)
            top = 5;
        switch (e->r) {
        case PR_P:
        case PR_P2:
            if (lo > 0)
                continue;
            if (e->r == PR_P)
                s = sh_lo(c), fr = c->f[s];
            else
                s = alt_bass(c, top, &fr);
            if (s > top)
                continue;
            fret_note(t, s, fr, vel, acc_len(len), R_BASS, lag + hum(3.0f), fl | F_THUMB);
            pc.lbass = gopen(s) + fr;
            break;
        case PR_CH:
            n = avail(c, lo, top, av);
            if (!n)
                continue;
            {
                int k0 = n > 3 ? n - 3 : 0, k;
                for (k = k0; k < n; k++)
                    fret_note(t, av[k], c->f[av[k]], vel * (k == n - 1 ? 1.0f : 0.88f), acc_len(len), R_ARP,
                              lag + ms_s(5.0f) + ms_s(3.0f * (float)(k - k0)) + hum(2.0f), fl);
            }
            break;
        default:
            if (e->r == PR_A && pc.ptune) {      /* the tune's note struck again by a, softer, over the arpeggio */
                int j, cur = -1, mf, ms;
                for (j = 0; j < tb.n; j++)
                    if ((float)tb.on[j] <= t && (float)(tb.on[j] + tb.du[j]) > t)
                        cur = j;
                if (cur < 0 || (float)tb.on[cur] == t)
                    continue;
                ms = mel_str(tb.note[cur], &mf);
                note_at(t, ms, mf, tb.note[cur], vel * 0.82f, len, R_MEL, lag + ms_s(6.0f) + hum(3.0f), 0);
                continue;
            }
            n = avail(c, lo, top, av);
            if (!n)
                continue;
            {
                int sh = pc.ptune || !has_a ? 1 : 0, k = e->r == PR_A ? n - 1 : e->r == PR_M ? n - 2 + sh : n - 3 + sh;
                if (k < 0)
                    continue;
                s = av[k];
                if (e->r == PR_A && pc.idiom == ID_PRELUDE)
                    role = R_MEL;
                fret_note(t, s, c->f[s], vel, acc_len(len), role, lag + ms_s(6.0f) + hum(3.0f), fl);
            }
            break;
        }
    }
}

/* --------------------------------------------------------- the tune --- */
/* a note for this moment: near the last (steps above all, a leap turned back), on the chord's notes where it leans
 * (strong beats, long notes, phrase ends), the chord's scale between, never a semitone above a chord note held long;
 * toward the phrase's contour. end: 1 a chord note, 2 home (a stable note: root, third, fifth) */
static int mel_pick(const ch_t *c, int strong, int longn, float target, int end)
{
    float w[40], tot = 0.0f, r;
    int n, k = 0, cand[40], root = c->root;
    uint16_t chord = ch_pcs(c), sc = ch_scale(c, pc.bkd) | chord;
    for (n = pc.mlo; n <= pc.mhi && k < 40; n++) {
        int pcl = n % 12, iv = n - pc.mprev, a = iv < 0 ? -iv : iv, in = chord >> pcl & 1u, rel = (pcl - root + 12) % 12;
        int above = !in && (chord >> ((pcl + 11) % 12) & 1u);   /* a semitone over a chord note */
        float xw;
        if (!(sc >> pcl & 1u))
            continue;
        xw = a == 0 ? 0.3f : a <= 2 ? 3.0f : a <= 4 ? 1.6f : a == 5 ? 0.8f : a == 7 ? 0.5f : a <= 9 && a != 6 ? 0.15f
             : a == 12 ? 0.1f : 0.0f;
        if (pc.mleap >= 5 || pc.mleap <= -5) {   /* after a leap: back by step */
            if (iv != 0 && (iv > 0) == (pc.mleap > 0))
                xw *= 0.08f;
            else if (a <= 2 && a > 0)
                xw *= 2.5f;
        }
        if (pc.mres && (a == 0 || a > 2))        /* a passing note goes on by step */
            xw *= 0.06f;
        if (in)
            xw *= strong ? 3.0f : 1.3f;
        else if (above)
            xw *= (strong || longn) ? 0.01f : 0.3f;
        else
            xw *= strong ? 0.07f : longn ? 0.2f : 1.0f;
        if (end == 1 && !in)
            xw = 0.0f;
        if (end == 2)
            xw *= rel == 0 ? 2.5f : (rel == 3 || rel == 4) ? 2.2f : rel == 7 ? 1.3f : 0.0f;
        if (n == pc.mprev && pc.mprev == pc.mprev2)
            xw *= 0.05f;
        else if (n == pc.mprev2 && n != pc.mprev)
            xw *= 0.4f;                          /* not back and forth: somewhere */
        {
            float d = ((float)n - target) * 0.25f;
            xw *= 1.0f / (1.0f + d * d);
        }
        if (xw <= 0.0f)
            continue;
        xw *= xw;
        cand[k] = n;
        w[k++] = xw;
        tot += xw;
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

/* a bar's rhythm, by Density: a few notes or more, an ending long. mask: the table's rows allowed */
static int pick_rhy(const rhy_t *R, int nr, uint32_t mask, int last, float dens)
{
    float w[16], tot = 0.0f, want = 0.9f + 2.4f * dens, r;
    int i;
    for (i = 0; i < nr; i++) {
        float d = (float)R[i].n - want;
        int ln = R[i].du[R[i].n - 1];
        w[i] = (mask >> i & 1u) ? fm_expf(-d * d * 0.5f) : 0.0f;
        if (last && (ln < 12 || R[i].n > 3 || R[i].on[R[i].n - 1] + ln < pc.tbar))
            w[i] = 0.0f;
        if (last && R[i].n <= 2 && (mask >> i & 1u) && R[i].on[R[i].n - 1] + ln >= pc.tbar)
            w[i] += 0.4f;
        tot += w[i];
    }
    if (tot <= 0.0f)
        return 0;
    r = trand() * tot;
    for (i = 0; i < nr; i++) {
        r -= w[i];
        if (r <= 0.0f && w[i] > 0.0f)
            return i;
    }
    return 0;
}

/* where a note of the tune is played: the highest string that reaches it (the bass's tune: the lowest) */
static int mel_str(int n, int *fret)
{
    int s;
    if (pc.bord) {
        for (s = 2; s > 0 && n < gopen(s); s--)
            ;
    } else {
        for (s = 5; s > 0 && n < gopen(s); s--)
            ;
    }
    *fret = n - gopen(s);
    return s;
}

/* one bar of tune: new (the theme kept in slot bip), or the theme again (refitted), or the theme with a new end.
 * mode 0 new (kept as the theme), 1 replay, 2 replay but a new cadence, 3 new (not kept); end 0, 1 half close,
 * 2 home */
static void melody_bar(const rhy_t *R, int nr, uint32_t mask, int bip, int plen, int mode, int end, float dens)
{
    int ri, i;
    const rhy_t *rh;
    int replay = (mode == 1 || (mode == 2 && bip < plen / 2)) && pc.theme_ok;
    ri = replay ? pc.theme_r[bip & 3] : pick_rhy(R, nr, mask, end != 0, dens);
    if (ri >= nr || !(mask >> ri & 1u))
        ri = pick_rhy(R, nr, mask, end != 0, dens), replay = 0;
    rh = &R[ri];
    if (!replay && mode == 0 && bip < 4)
        pc.theme_r[bip] = ri;
    tb.n = rh->n;
    for (i = 0; i < rh->n; i++) {
        int on = rh->on[i], du = rh->du[i], strong = on == 0 || (pc.meter == 4 && on == 24) || du >= 24;
        const ch_t *c = ch_at((float)on);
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
            } else if (!((ch_scale(c, pc.bkd) | ch_pcs(c)) >> (n % 12) & 1u) || n < pc.mlo || n > pc.mhi) {
                pc.mprev = n;
                pc.mleap = 0;
                pc.mres = 0;
                n = mel_pick(c, 0, 0, (float)n, 0);
            } else if (last && end == 2) {
                pc.mprev = n;
                pc.mleap = 0;
                pc.mres = 0;
                n = mel_pick(c, 1, 1, (float)n, 2);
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
        tb.on[i] = on;
        tb.du[i] = du;
        tb.note[i] = n;
    }
    if (mode == 0 && bip == plen - 1)
        pc.theme_ok = 1;
}

/* the tune's place in its section: the theme in the first A, again (a new end) in the next ones, new in the B */
static void tune_section(const bar_t *f, const rhy_t *R, int nr, uint32_t mask, float dens)
{
    int bip = f->bis % 4, ph = f->bis / 4, nph = f->slen / 4, end;
    if (bip == 0) {
        pc.shape = f->kind == 'B' ? 0 : ph & 1 ? 1 : tirand(3);
        pc.centre = (float)(pc.mlo + pc.mhi) * 0.5f + (f->kind == 'B' ? 2.0f : -1.0f);
    }
    end = bip == 3 ? (ph == nph - 1 && f->closed ? 2 : 1) : 0;
    if (f->kind == 'B') {
        int keep = pc.theme_ok;
        pc.theme_ok = 0;
        melody_bar(R, nr, mask, bip, 4, 3, end, dens);
        pc.theme_ok = keep;
    } else {
        int mode = ph & 1 ? 2 : 1;
        if (!pc.theme_ok)
            mode = 0;
        melody_bar(R, nr, mask, bip, 4, mode, end, dens);
    }
}

/* the tune played: rest strokes on the long and strong notes, a slide now and then up or down the string, a grace
 * note before a long one; the strings it takes kept from the accompaniment (pc.mstr) */
static int t_lstr = -1, t_lnote;
static void tune_play(float x, int32_t lag)
{
    int i;
    pc.mstr = 6;
    for (i = 0; i < tb.n; i++) {
        int on = tb.on[i], du = tb.du[i], n = tb.note[i], fr, s = mel_str(n, &fr), fl = 0;
        int strong = on == 0 || du >= 24;
        float acc = (on == 0 ? 1.06f : 1.0f) * (du >= 24 ? 1.04f : 0.95f) * (on % 12 == 6 ? 0.92f : 1.0f);
        float v = loud(x) * acc;
        int32_t h = lag + hum(10.0f);
        if (pc.bord)
            fl |= F_THUMB;
        else if (strong || du >= 18)
            fl |= F_REST;
        if (s == t_lstr && iabs(n - t_lnote) >= 2 && iabs(n - t_lnote) <= 7 && trand() < 0.1f + 0.3f * pf(P_VIB) &&
            !pc.bord && on > 0)
            fl |= F_SLIDE;                       /* the finger slides to it (no new pluck) */
        else if (strong && du >= 24 && !pc.bord && trand() < 0.08f + 0.15f * pf(P_DENSITY)) {
            uint16_t sc = ch_scale(ch_at((float)on), pc.bkd);
            int g = n + 1;
            while (!(sc >> (g % 12) & 1u))
                g++;
            if (fr + (g - n) <= 12) {            /* the upper note plucked, pulled off onto the tune's */
                note_at((float)on, s, fr + (g - n), g + 0, v * 0.8f, 1.0f, R_MEL, h - ms_s(70.0f), fl & ~F_SLIDE);
                fl |= F_SLUR;
            }
        }
        note_at((float)on, s, fr, n, v, (float)du * 1.04f, R_MEL, h, fl);
        if (s < pc.mstr)
            pc.mstr = s;
        if (on + du > pc.tbar) {                 /* tied into the next bar: its string kept */
            pc.hold_str = s;
            pc.hold_to = on + du - pc.tbar;
        }
        t_lstr = s;
        t_lnote = n;
    }
}

/* natural harmonics: the open strings touched at the twelfth fret, where they ring a note of the chord */
static void harmonics(float tick, const ch_t *c, int maxn, int below, float x)
{
    int s, k = 0;
    uint16_t m = ch_pcs(c);
    for (s = 5; s >= 2 && k < maxn; s--) {
        int p = gopen(s) + 12;
        if (s >= below || !(m >> (p % 12) & 1u))
            continue;
        note_at(tick + (float)k * 2.5f, s, 12, p, loud(x) * 0.9f, (float)pc.tbar * 2.0f, R_MEL, ms_s(30.0f) + hum(8.0f),
                F_HARM);
        k++;
    }
}

/* the last chord: rolled slowly from the bass, or a rasgueado (the fingers flicked out across the strings, one after
 * another, then the chord left to ring); then a harmonic or two */
static void last_chord(const ch_t *c)
{
    int s, lo = sh_lo(c), k;
    float roll = 45.0f + 50.0f * pf(P_RUBATO);
    chord_at(0.0f, c);
    if (pc.rasg) {
        static const float W[4] = {0.62f, 0.7f, 0.78f, 0.95f};
        for (k = 0; k < 4; k++)
            for (s = lo; s < 6; s++)
                if (c->f[s] >= 0)
                    fret_note(0.0f, s, c->f[s], loud(0.7f) * W[k], (float)pc.tbar * 2.0f,
                              s == lo ? R_BASS : s == 5 ? R_MEL : R_ARP,
                              ms_s(55.0f * (float)k + 5.0f * (float)(s - lo)), F_RASG | F_HELD);
        harmonics(18.0f, c, 2, 6, 0.4f);
        return;
    }
    for (s = lo; s < 6; s++)
        if (c->f[s] >= 0)
            fret_note(0.0f, s, c->f[s], loud(0.45f) * (s == lo ? 0.95f : 0.75f), (float)pc.tbar * 2.0f,
                      s == lo ? R_BASS : s == 5 ? R_MEL : R_ARP, ms_s(roll * (float)(s - lo)) + hum(6.0f),
                      F_HELD | (s == lo ? F_THUMB : 0));
    harmonics(16.0f, c, 2 + tirand(2), 6, 0.35f);
}

/* the phrase's push and pull: a bar's tempo (x the base), and the slowing through its last bar */
static float bar_tempo(int bip, int plen, float *rit)
{
    float r = pf(P_RUBATO), f;
    static const float PUSH[4] = {0.0f, 0.04f, 0.02f, -0.05f};
    f = 1.0f + r * PUSH[(bip * 4 / (plen > 0 ? plen : 4)) & 3] + pc.drift;
    *rit = bip == plen - 1 ? r * 0.12f : 0.0f;
    return f;
}

/* --------------------------------------------------- the form's bars --- */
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
static const ch_t *first_of(int b)               /* the first chord of bar b (what is coming) */
{
    int k;
    const bar_t *f;
    if (b >= pc.nbars)
        return &pc.fin;
    if (en_repeat_on && b >= pc.coda)
        b = pc.intro + (b - pc.coda) % pc.flen;
    f = bar_at(b, &k);
    return f ? &f->c[0] : &pc.fin;
}

/* the bass's run (a baixaria): the thumb walks to the next chord's bass through the key's scale, the last step a
 * semitone when it can be */
static void baixaria(float t0, float step, int notes, float x)
{
    const ch_t *nx = first_of(pc.bar + 1);
    int s = sh_lo(nx), tgt = gopen(s) + nx->f[s], cur = pc.lbass ? pc.lbass : tgt + 7, i, n[6], dir;
    uint16_t sc = ch_scale(ch_at(t0), pc.bkd);  /* the run in the chord it walks under */
    float vel = loud(x) * 0.62f;
    while (tgt < 43)
        tgt += 12;
    dir = cur > tgt ? -1 : 1;
    if (iabs(cur - tgt) < 4)
        dir = trand() < 0.5f ? -1 : 1;
    n[notes - 1] = tgt - dir * ((sc >> ((tgt - dir + 12) % 12) & 1u) ? 1 : 2);   /* the approach */
    for (i = notes - 2; i >= 0; i--) {
        int p = n[i + 1] - dir;
        while (!(sc >> ((p % 12 + 12) % 12) & 1u))
            p -= dir;
        n[i] = p;
    }
    for (i = 0; i < notes; i++) {
        int fr, str, p = n[i];
        while (p < 40)
            p += 12;
        while (p > 57)
            p -= 12;
        for (str = 2; str > 0 && p < gopen(str); str--)
            ;
        fr = p - gopen(str);
        if (fr > 7 && str < 2)
            str++, fr = p - gopen(str);
        if (fr < 0)
            continue;
        fret_note(t0 + step * (float)i, str, fr, vel * (i == 0 ? 1.05f : 0.95f), step * 1.05f, R_RUN, ms_s(6.0f) + hum(3.0f),
                  F_THUMB);
    }
}

/* the tremolo: the thumb on each beat (the bass, then inner strings), the tune's note repeated a-m-i between */
static void tremolo_bar(float x)
{
    int beat, nb = pc.meter, i, av[6], n, inner[2] = {-1, -1}, k = 0;
    const ch_t *c;
    float tv = loud(x);
    if (!tb.n) {                                 /* no tune here (the opening, the close): the shape's top note */
        int s = 5;
        while (s > 2 && pc.ch[0].f[s] < 0)
            s--;
        tb.n = 1, tb.on[0] = 0, tb.du[0] = pc.tbar, tb.note[0] = gopen(s) + pc.ch[0].f[s];
    }
    for (beat = 0; beat < nb; beat++) {
        float t = (float)(beat * TPB);
        int cur = -1, s, fr;
        c = ch_at(t);
        for (i = 0; i < tb.n; i++)
            if (tb.on[i] <= beat * TPB && tb.on[i] + tb.du[i] > beat * TPB)
                cur = i;
        if (beat == 0 || (nb == 4 && beat == 2)) {        /* the thumb: the bass (the other on three in 4/4) */
            int fr2;
            if (beat == 0)
                s = sh_lo(c), fr = c->f[s];
            else
                s = alt_bass(c, 4, &fr2), fr = fr2;
            fret_note(t, s, fr, tv * 0.8f, (float)TPB * 2.0f, R_BASS, ms_s(3.0f) + hum(2.0f), acc_flags() | F_THUMB);
        } else {                                 /* an inner string under the tune */
            int mtop = cur >= 0 ? mel_str(tb.note[cur], &fr) : 5;
            n = avail(c, 2, mtop - 1, av);
            k = 0;
            if (n >= 1)
                inner[0] = av[0], inner[1] = av[n > 1 ? 1 : 0];
            if (n >= 1) {
                s = inner[(beat - 1) & 1];
                fret_note(t, s, c->f[s], tv * 0.5f, (float)TPB, R_ARP, ms_s(3.0f) + hum(2.0f), acc_flags() | F_THUMB);
            }
        }
        if (cur >= 0) {                          /* a, m, i on the tune's note */
            static const float W[3] = {0.66f, 0.56f, 0.6f};
            int note = tb.note[cur], ms = mel_str(note, &fr), j;
            float v = loud(x + 0.1f) * (tb.on[cur] == beat * TPB ? 1.0f : 0.92f);
            for (j = 0; j < 3; j++)
                note_at(t + 3.0f * (float)(j + 1), ms, fr, note, v * W[j], 3.2f, R_MEL, ms_s(2.0f) + hum(1.5f), 0);
        }
    }
    (void)k;
}

/* the tune with a sixth (or a third) under it, on the next string down: the classical study's way */
static void sixths_play(float x, int32_t lag)
{
    int i;
    pc.mstr = 6;
    for (i = 0; i < tb.n; i++) {
        int on = tb.on[i], du = tb.du[i], n = tb.note[i], fr, s = mel_str(n, &fr), h = -1, hs, hf;
        const ch_t *c = ch_at((float)on);
        uint16_t sc = ch_scale(c, pc.bkd), m = ch_pcs(c);
        float v = loud(x) * (on == 0 ? 1.05f : 0.97f);
        int32_t hh = lag + hum(8.0f);
        {                                        /* a sixth below, else a third, in the scale; a chord note if one is */
            int cand[2], k, steps;
            for (k = 0; k < 2; k++) {
                int p = n - 1;
                steps = k == 0 ? 5 : 2;
                while (steps > 0) {
                    if (sc >> (p % 12) & 1u)
                        steps--;
                    if (steps > 0)
                        p--;
                }
                cand[k] = p;
            }
            h = (m >> (cand[0] % 12) & 1u) ? cand[0] : (m >> (cand[1] % 12) & 1u) ? cand[1] : cand[0];
            if (h < 52)
                h = cand[1];
        }
        note_at((float)on, s, fr, n, v, (float)du * 1.02f, R_MEL, hh, du >= 18 ? F_REST : 0);
        for (hs = s - 1; hs > 0 && h < gopen(hs); hs--)
            ;
        hf = h - gopen(hs);
        if (hs < s && hf >= 0 && hf <= 9) {
            note_at((float)on, hs, hf, h, v * 0.62f, (float)du * 1.02f, R_ARP, hh + ms_s(2.0f), 0);
            if (hs < pc.mstr)
                pc.mstr = hs;
        }
        if (s < pc.mstr)
            pc.mstr = s;
    }
}

/* ------------------------------------------------------------- a bar --- */
static void bar_chords(const bar_t *f)
{
    int j, k = 0;
    pc.bkd = f->kd ? pc.pkd : pc.kd;           /* (first: the chords read their scale in it) */
    for (j = 0; j < f->ns; j++)
        if (j == 0 || !f->same[j]) {
            pc.ch[k] = f->c[j];
            pc.at[k] = j * pc.tbar / f->ns;
            if (!f->same[j])
                chord_at((float)pc.at[k], &pc.ch[k]);
            k++;
        }
    pc.nc = k;
    pc.at[k] = pc.tbar;
}

static void play_bar(int b, const bar_t *f, int kind)
{
    float rit, tb_ = (float)pc.tbar, x, dens = pf(P_DENSITY);
    int32_t lag = ms_s(12.0f + 8.0f * pf(P_RUBATO));
    int bip = f ? f->bis % 4 : 0, tune = 0, nr = 0;
    uint32_t mask = 0xFFFFu;
    const rhy_t *R = R34;
    if (kind == BK_FINAL) {
        bar_spt = pc.spt * 1.3f;
        bar_rit = 0.0f;
        pc.bkd = pc.fin_kd;
        pc.nc = 1;
        pc.ch[0] = pc.fin;
        pc.at[0] = 0;
        pc.at[1] = pc.tbar;
        last_chord(&pc.fin);
        return;
    }
    bar_spt = pc.spt / bar_tempo(bip, 4, &rit);
    if (kind == BK_INTRO)
        rit = b == pc.intro - 1 ? 0.05f : 0.0f;
    else if (kind == BK_TAG) {
        int k = b - pc.coda;
        rit = 0.1f + 0.45f * pf(P_RUBATO) * (float)(k + 1) / (float)pc.ntag;
    } else if (f->closed && f->bis == f->slen - 1 && pc.sec == 3)
        rit += 0.08f * pf(P_RUBATO);
    bar_rit = rit;
    bar_chords(f);
    tb.n = 0;
    pc.bord = pc.idiom == ID_MIL && f->kind == 'B' && kind == BK_BODY;
    pc.mlo = pc.bord ? 45 : pc.mlo0;           /* the bordoneo: the tune down in the bass strings */
    pc.mhi = pc.bord ? 60 : pc.mhi0;
    x = kind == BK_INTRO ? 0.35f : kind == BK_TAG ? 0.42f
        : (f->kind == 'B' ? 0.68f : 0.55f) * (0.88f + 0.24f * fm_sinf(FM_PI * (float)bip * 0.33f)) + 0.04f * (float)pc.pass;
    if (pc.hold_to <= 0)
        pc.hold_str = 6;
    /* the tune's rhythms */
    switch (pc.idiom) {
    case ID_TREM: {
        static const rhy_t RT3[] = {{1, {0}, {36}}, {2, {0, 24}, {24, 12}}, {2, {0, 12}, {12, 24}}, {3, {0, 12, 24}, {12, 12, 12}}};
        static const rhy_t RT4[] = {{1, {0}, {48}}, {2, {0, 24}, {24, 24}}, {2, {0, 36}, {36, 12}}, {3, {0, 24, 36}, {24, 12, 12}},
                                    {3, {0, 12, 24}, {12, 12, 24}}, {4, {0, 12, 24, 36}, {12, 12, 12, 12}}};
        R = pc.meter == 4 ? RT4 : RT3;
        nr = pc.meter == 4 ? NA(RT4) : NA(RT3);
        dens = 0.35f + 0.65f * dens;
        break;
    }
    case ID_WALTZ:
        R = pc.six8 ? R68 : R34;
        nr = pc.six8 ? NA(R68) : NA(R34);
        break;
    case ID_HAB:
    case ID_CHORO:
        R = R24;
        nr = NA(R24);
        mask = pc.idiom == ID_HAB ? R24_HAB : R24_CHO;
        break;
    case ID_MIL:
        R = RMIL;
        nr = NA(RMIL);
        break;
    case ID_ETUDE:
        R = pc.meter == 2 ? R24 : pc.meter == 4 ? R44 : R34;
        nr = pc.meter == 2 ? NA(R24) : pc.meter == 4 ? NA(R44) : NA(R34);
        if (pc.meter == 2)
            mask = 0x63u;                        /* plain rows: quarters, eighths */
        break;
    case ID_PRELUDE: {                           /* the tune slow over the arpeggio: a note or two a bar */
        static const rhy_t RP3[] = {{1, {0}, {36}}, {2, {0, 24}, {24, 12}}, {2, {0, 12}, {12, 24}}};
        static const rhy_t RP4[] = {{1, {0}, {48}}, {2, {0, 24}, {24, 24}}, {2, {0, 36}, {36, 12}},
                                    {3, {0, 24, 36}, {24, 12, 12}}};
        R = pc.meter == 4 ? RP4 : RP3;
        nr = pc.meter == 4 ? NA(RP4) : NA(RP3);
        break;
    }
    default:
        break;
    }
    tune = kind == BK_BODY;
    pc.ptune = 0;
    if (pc.idiom == ID_ETUDE && pc.var == 1)
        dens *= 0.7f;
    /* the choro's phrase ends: a held note, the bass's run under it */
    if (tune && pc.idiom == ID_CHORO && bip == 3 && !(f->closed && f->bis == f->slen - 1 && pc.sec == 3) &&
        trand() < 0.35f + 0.5f * pf(P_DENSITY)) {
        static const rhy_t HOLD = {1, {0}, {12}};
        melody_bar(&HOLD, 1, 1u, bip, 4, 3, f->bis % 4 == 3 ? (f->closed ? 2 : 1) : 0, dens);
        tune_play(x, lag);
        play_pat(&PCR, x, 0, pc.mstr);
        baixaria(12.0f, 3.0f, 4, x);
        pc.hold_to -= pc.tbar;
        return;
    }
    if (tune) {
        tune_section(f, R, nr, mask, dens);
        if (pc.idiom == ID_TREM)
            pc.mstr = 4;
        else if (pc.idiom == ID_ETUDE && pc.var == 1)
            sixths_play(x, lag);
        else
            tune_play(x, lag);
    } else if (kind == BK_TAG && pc.idiom != ID_PRELUDE) {   /* the close: a few answering notes, home */
        int k = b - pc.coda, keep = pc.theme_ok;
        pc.theme_ok = 0;
        pc.shape = 1;
        pc.centre = (float)(pc.mlo + pc.mhi) * 0.5f - 1.0f;
        melody_bar(R, nr, mask, k % 4, 4, 3, k == pc.ntag - 1 ? 1 : 0, dens * 0.6f);
        pc.theme_ok = keep;
        if (pc.idiom == ID_TREM)
            pc.mstr = 4;
        else
            tune_play(x, lag);
        tune = 1;
    } else
        pc.mstr = 6;
    /* the accompaniment */
    switch (pc.idiom) {
    case ID_PRELUDE: {
        int busy = (pc.sec == 1 || (pc.pass > 0 && pc.sec != 2)) ? 1 : 0;
        pc.ptune = tune && kind == BK_BODY;
        if (pc.meter == 4)
            play_pat(dens < 0.3f ? &PP44S : busy && dens > 0.45f ? &PP44T : &PP44, x, 0, pc.mstr);
        else
            play_pat(dens < 0.3f ? &PP34S : busy || pc.var == 1 ? &PP34C : &PP34, x, 0, pc.mstr);
        if (kind == BK_BODY && f->closed && f->bis == f->slen - 1 && trand() < 0.4f)
            harmonics(tb_ - 12.0f, &pc.ch[pc.nc - 1], 1 + tirand(2), 6, 0.3f);
        break;
    }
    case ID_TREM:
        if (tune)
            tremolo_bar(x);
        else
            tremolo_bar(x), (void)0;
        break;
    case ID_WALTZ:
        if (pc.var == 1)
            play_pat(pc.six8 ? &PW68 : &PW34V, x, 0, pc.mstr);
        else
            play_pat(dens < 0.3f ? &PW0S : (pc.pass > 0 && f->kind == 'B' && dens > 0.45f) ? &PW0D : &PW0, x, 0, pc.mstr);
        break;
    case ID_HAB:
        play_pat(dens < 0.35f || kind == BK_INTRO ? &PHS : &PH, x, 0, pc.mstr);
        break;
    case ID_MIL:
        if (pc.bord)
            play_pat(&PMB, x, 3, 6);
        else
            play_pat(dens < 0.35f ? &PMS : (pc.var == 1 && dens > 0.45f) ? &PMD : &PM, x, 0, pc.mstr);
        break;
    case ID_CHORO:
        if (kind == BK_INTRO) {
            play_pat(&PCR, x, 0, 6);
            baixaria(12.0f, 3.0f, 4, x);
        } else
            play_pat(dens > 0.55f ? &PCD : &PC, x, 0, pc.mstr);
        break;
    default:                                     /* the study */
        if (pc.var == 1)
            play_pat(pc.meter == 2 ? &PE24S : &PE34X, x, 0, pc.mstr);
        else if (pc.meter == 4)
            play_pat(&PE44, x, 0, pc.mstr);
        else
            play_pat(dens < 0.3f ? &PE34S : &PE34, x, 0, pc.mstr);
        break;
    }
    /* a harmonic at a section's close, in the tune's pause */
    if (tune && kind == BK_BODY && f->closed && f->bis == f->slen - 1 && pc.idiom != ID_TREM && trand() < 0.3f &&
        pc.mstr > 3)
        harmonics(tb_ - 9.0f, &pc.ch[pc.nc - 1], 1, pc.mstr, 0.3f);
    pc.hold_to -= pc.tbar;
}

/* ----------------------------------------------------------- planning --- */
static int nform;                                /* bars parsed into form[] so far */
static int add_bars(bar_t *dst, int at, int max, const char *s, int kind, int ain, int closed, int ksel, ch_t *last)
{
    int n = 0, kd = ksel ? pc.pkd : pc.kd;
    if (kd < 0)
        kd = pc.kd, ksel = 0;
    while (*s && at + n < max) {
        bar_t *d = &dst[at + n];
        int k = 0;
        while (*s && *s != '|') {
            if (*s == ' ') {
                s++;
                continue;
            }
            if (k < 4) {
                if (*s == '.') {
                    d->c[k] = *last;
                    d->same[k] = 1;
                    s++;
                } else {
                    const char *t = s;
                    while (*s && *s != ' ' && *s != '|')
                        s++;
                    if (!resolve(kd, t, (int)(s - t), &d->c[k]))
                        d->c[k] = *last;
                    *last = d->c[k];
                    d->same[k] = 0;
                }
                k++;
            } else
                s++;
        }
        if (*s == '|')
            s++;
        if (!k)
            continue;
        d->ns = (uint8_t)k;
        d->kind = (uint8_t)kind, d->ain = (uint8_t)ain, d->closed = (uint8_t)closed, d->kd = (uint8_t)ksel;
        n++;
    }
    return n;
}
static ch_t last_ch;
static void section(const char *s, int kind, int ain, int closed, int ksel)
{
    int at = nform, n = add_bars(form, nform, FMAX, s, kind, ain, closed, ksel, &last_ch), i;
    for (i = 0; i < n; i++) {
        form[at + i].bis = (uint8_t)i;
        form[at + i].slen = (uint8_t)n;
    }
    nform += n;
}
static int small_form(bar_t *dst, const char *s, int max)   /* the intro's or the close's bars */
{
    int n = add_bars(dst, 0, max, s, 'T', 0, 0, 0, &last_ch), i;
    for (i = 0; i < n; i++) {
        dst[i].bis = (uint8_t)i;
        dst[i].slen = (uint8_t)n;
    }
    return n;
}

static void plan(void)
{
    float bar_s = pc.spt * (float)pc.tbar / EN_SR, want;
    int bars;
    want = (float)LEN_MIN[par[P_LENGTH] < 0 ? 0 : par[P_LENGTH] > 4 ? 4 : par[P_LENGTH]] * 60.0f * (0.88f + 0.24f * trand());
    bars = (int)(want / bar_s) - pc.nin - pc.ntag - 1;
    pc.npass = clampi((bars + pc.flen / 3) / pc.flen, 1, 6);
    pc.intro = pc.nin;
    pc.body = pc.npass * pc.flen;
    pc.coda = pc.intro + pc.body;
    pc.nbars = pc.coda + pc.ntag + 1;
    en_npass = (uint8_t)pc.npass;
    en_track_len_ms = (uint32_t)((float)pc.nbars * bar_s * 1000.0f + 9000.0f);
}

static void tempo_set(void)
{
    int bpm = par[P_TEMPO];
    en_bpm = (uint8_t)bpm;
    pc.spt = EN_SR * 60.0f / ((float)bpm * (float)TPB);
}

static int pick_key(uint16_t mask)
{
    int k, n = 0, i;
    for (k = 0; k < KD_N; k++)
        n += (int)(mask >> k & 1u);
    i = tirand(n);
    for (k = 0; k < KD_N; k++)
        if ((mask >> k & 1u) && i-- == 0)
            return k;
    return KD_EM;
}

/* the forms an idiom has in a key's mode */
static const form_t *forms_of(int idiom, int minor, int *n)
{
#define F(A, B) (*n = minor ? NA(A) : NA(B), minor ? A : B)
    switch (idiom) {
    case ID_PRELUDE: return F(PRE_MIN, PRE_MAJ);
    case ID_TREM: return F(TRE_MIN, TRE_MAJ);
    case ID_WALTZ: return F(WAL_MIN, WAL_MAJ);
    case ID_HAB: *n = NA(HAB_MIN); return HAB_MIN;
    case ID_MIL: *n = NA(MIL_MIN); return MIL_MIN;
    case ID_CHORO: return F(CHO_MIN, CHO_MAJ);
    default: return F(ETU_MIN, ETU_MAJ);
    }
#undef F
}

static void new_piece(void)
{
    uint32_t seed;
    const style_t *s = sty(style_i);
    const form_t *fm;
    int nf, k;
    en_track_no++;
    seed = en_track_rand(en_seed_base, en_track_no);
    en_track_seed = seed;
    trng = seed ^ ((uint32_t)style_i * 0x9E3779B1u) ^ 0x5bd1e995u;   /* each style its own piece from the same seed */
    if (!trng)
        trng = 1u;
    __builtin_memset(&pc, 0, sizeof pc);
    nform = 0;
    pc.idiom = s->idiom;
    pc.var = s->var;
    pc.rsize = s->room;
    pc.kd = pick_key(s->keys);
    if ((pc.idiom == ID_HAB || pc.idiom == ID_MIL) && !KEYS[pc.kd].minor)
        pc.kd = KD_EM;
    pc.pkd = KEYS[pc.kd].par;
    pc.minor = KEYS[pc.kd].minor;
    dropd = KEYS[pc.kd].dropd;
    capo = s->capo && trand() < 0.55f ? s->capo : 0;
    switch (pc.idiom) {
    case ID_PRELUDE: pc.meter = pc.var == 1 ? 3 : 4; break;
    case ID_TREM: pc.meter = pc.var == 1 ? 4 : 3; break;
    case ID_WALTZ: pc.meter = 3; break;
    case ID_HAB: case ID_CHORO: pc.meter = 2; break;
    case ID_MIL: pc.meter = 4; break;
    default: pc.meter = pc.var == 1 ? (trand() < 0.5f ? 2 : 3) : (trand() < 0.7f ? 3 : 4); break;
    }
    pc.tbar = pc.meter * TPB;
    fm = forms_of(pc.idiom, pc.minor, &nf);
    fm += tirand(nf);
    last_ch = (ch_t){{0, 2, 2, 0, 0, 0}, 4, T_MIN, 4};
    resolve(pc.kd, pc.minor ? "i" : "I", 1, &last_ch);
    k = fm->bpar && pc.pkd >= 0;
    if (pc.idiom == ID_PRELUDE) {                /* A, its second form, B, A */
        section(fm->a1, 'A', 0, 1, 0);
        section(fm->a2, 'A', 1, 1, 0);
        section(fm->b, 'B', 0, 0, k);
        section(fm->a1, 'A', 2, 1, 0);
    } else {
        section(fm->a1, 'A', 0, 0, 0);
        section(fm->a2, 'A', 1, 1, 0);
        section(fm->b, 'B', 0, 0, k);
        section(fm->a2, 'A', 2, 1, 0);
    }
    pc.flen = nform;
    /* the opening: the accompaniment alone on the tonic (the choro: the bass's run in on the dominant) */
    if (pc.idiom == ID_WALTZ || pc.idiom == ID_HAB || pc.idiom == ID_MIL)
        pc.nin = small_form(intro_b, pc.minor ? "i | i" : "I | I", 2);
    else if (pc.idiom == ID_TREM)
        pc.nin = small_form(intro_b, pc.minor ? "i" : "I", 1);
    else if (pc.idiom == ID_CHORO)
        pc.nin = small_form(intro_b, "V7", 1);
    else
        pc.nin = 0;
    if (pc.idiom == ID_PRELUDE)
        pc.ntag = small_form(tag_b, pc.minor ? TAG_PMIN : TAG_PMAJ, 4);
    else
        pc.ntag = small_form(tag_b, pc.minor ? TAG_MIN : TAG_MAJ, 4);
    pc.pic = pc.minor && (pc.idiom == ID_PRELUDE || pc.idiom == ID_TREM) && trand() < 0.35f;
    pc.fin_kd = pc.kd;
    resolve(pc.kd, pc.pic ? "I" : pc.minor ? "i" : "I", 1, &pc.fin);
    pc.rasg = (pc.idiom == ID_HAB || (pc.idiom == ID_WALTZ && pc.var == 1) || pc.idiom == ID_MIL) && trand() < 0.3f;
    en_minor = (uint8_t)pc.minor;
    en_key = (uint8_t)((KEYS[pc.kd].key + capo) % 12);
    {                                            /* the key signature: sharps, flats or none (C, A minor) */
        static const int8_t SIG[12] = {0, 7, 2, -3, 4, -1, 6, 1, -4, 3, -2, 5};
        int sg = SIG[(en_key + (pc.minor ? 3 : 0)) % 12];
        en_spell = (uint8_t)(sg > 0 ? 1 : sg < 0 ? 2 : 0);
    }
    en_capo = (uint8_t)capo;
    en_dropd = (uint8_t)dropd;
    en_idiom = (uint8_t)pc.idiom;
    en_meter = (uint8_t)pc.meter;
    pc.drift = 0.0f;
    tempo_set();
    plan();
    {                                            /* the tune's range (guitar pitch), by idiom: the treble strings */
        static const uint8_t LO[ID_N] = {64, 62, 64, 62, 59, 62, 60}, HI[ID_N] = {79, 79, 81, 79, 76, 79, 79};
        pc.mlo = pc.mlo0 = LO[pc.idiom];
        pc.mhi = pc.mhi0 = HI[pc.idiom];
    }
    pc.mprev = pc.mprev2 = (pc.mlo + pc.mhi) / 2;
    pc.centre = (float)pc.mprev;
    pc.hold_str = 6;
    pc.lbass = 0;
    pc.prev_ok = 0;
    t_lstr = -1;
    cur_bar = 0;
    en_track_ms = 0;
    pstart = en_now_ms;
    en_phase = PH_INTRO;
    en_section = 'I';
    en_pass = 0;
    en_tracks_played++;
    sym_tune();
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
        ring_left = (int)(EN_SR * (6.0f + 3.0f * (float)pc.rsize * 0.01f));
        pc.bar = b;
        return;
    }
    cur_bar = b;
    pc.bar = b;
    if (b % 8 == 0)                              /* the tempo wanders a little */
        pc.drift = pf(P_RUBATO) * 0.025f * (trand() * 2.0f - 1.0f);
    f = bar_at(b, &kind);
    en_phase = (uint8_t)(b < pc.intro ? PH_INTRO : b < pc.coda ? PH_BODY : PH_END);
    if (kind == BK_BODY) {
        int i = (b - pc.intro) % pc.flen;
        pc.pass = (b - pc.intro) / pc.flen;
        pc.sec = i / 8;
        en_pass = (uint8_t)(pc.pass + 1);
        en_section = f->kind;
        pc.six8 = pc.idiom == ID_WALTZ && pc.var == 1 && (f->bis & 1);
    } else {
        pc.six8 = 0;
        en_pass = 0;
        en_section = (uint8_t)(kind == BK_INTRO ? 'I' : 'E');
    }
    play_bar(b, f, kind);
    bar_left += (float)at_tick((float)pc.tbar);
    pc.bar = b + 1;
}

static void quiet(void)
{
    int i;
    for (i = 0; i < NV; i++)
        gv[i].on = 0;
    for (i = 0; i < NEV; i++)
        evq[i].used = 0;
    ev_n = 0;
}

static void play_on(int on)
{
    int i;
    if (on && !en_playing) {
        en_playing = 1;
    } else if (!on && en_playing) {              /* resting: nothing new; the strings stopped by the palm */
        en_playing = 0;
        for (i = 0; i < NEV; i++)
            evq[i].used = 0;
        ev_n = 0;
        for (i = 0; i < NV; i++)
            if (gv[i].on && !gv[i].player)
                damp(&gv[i], 0.25f);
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
                pluck(6, a, 0, (float)b * (1.0f / 127.0f), -1, 3, 0);
            else
                key_off_player(a);
            break;
        case C_PANIC: quiet(); break;
        }
    }
}

static float bufl[BLK], bufr[BLK], bufm[BLK];
static float hp_l, hp_r, lev;
static float part_gs[4] = {1.0f, 1.0f, 1.0f, 1.0f}, room_gs = 1.0f;
static float vu_acc_l, vu_acc_r;
static uint32_t vu_n;
static struct {                                  /* the body's resonances: band-pass biquads on the guitar's sum */
    float b0, a1, a2, g, z1, z2;
} bq[4];
static int body_v = -1;
static struct {                                  /* a squeak: noise through a ringing band sweeping along */
    int32_t t, n;
    float f0, f1, amp, y1, y2, pan;
} sq;

static float mix_g(int p) { return par[p] <= 0 ? 0.0f : fm_db2lin((float)(par[p] - EN_MIX_0DB)); }

static void body_set(void)
{
    static const float F[4] = {98.0f, 204.0f, 395.0f, 2600.0f}, Q[4] = {6.0f, 9.0f, 7.0f, 1.6f};
    float sp = pf(P_BODY), G[4];
    int i;
    G[0] = 1.0f - 0.45f * sp;                    /* cedar: the air and the low top; spruce: the higher modes */
    G[1] = 0.7f + 0.1f * sp;
    G[2] = 0.3f + 0.4f * sp;
    G[3] = 0.08f + 0.3f * sp;
    for (i = 0; i < 4; i++) {
        float w = FM_TWO_PI * F[i] / EN_SR, al = fm_sinf(w) / (2.0f * Q[i]), a0 = 1.0f + al;
        bq[i].b0 = al / a0;
        bq[i].a1 = -2.0f * fm_cosf(w) / a0;
        bq[i].a2 = (1.0f - al) / a0;
        bq[i].g = G[i];
    }
    body_v = par[P_BODY];
}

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
        bq[i].z1 = bq[i].z2 = 0.0f;
    }
    for (i = 0; i < NV; i++) {
        int k;
        gv[i].on = 0;
        gv[i].w = 0;
        for (k = 0; k < DL; k++)
            gdl[i][k] = 0.0f;
    }
    sq.n = 0;
    room_gs = 1.0f;
    hp_l = hp_r = lev = 0.0f;
    quiet();
    style_i = 0;
    skipping = 0;
    fade = fade_t = 1.0f;
    gap_left = ring_left = 0;
    en_track_no = 0;
    en_tracks_played = 0;
    en_notes_played = 0;
    en_ch_w = 0;
    body_set();
    new_piece();
    bar_left = EN_SR * 0.3f;
}

/* the strings: each voice's line, its part's level ramped across the block; the open strings in sympathy; the body */
static void render_strings(uint32_t n)
{
    int i, p, s;
    uint32_t j;
    static const float TRIM[ID_N] = {1.12f, 1.25f, 1.05f, 0.92f, 1.0f, 0.95f, 1.0f};   /* each idiom's level */
    const float lv = 0.34f, trim = TRIM[sty(style_i)->idiom % ID_N];
    float g1[4], tg[4], a = fm_minf((float)n / (0.03f * EN_SR), 1.0f), pk[4] = {0, 0, 0, 0};
    int voices = 0, busy[6] = {0, 0, 0, 0, 0, 0};
    float ring = pf(P_RING);
    tg[0] = mix_g(P_MEL), tg[1] = mix_g(P_ARP), tg[2] = mix_g(P_BASS), tg[3] = 1.0f;
    for (p = 0; p < 4; p++) {
        g1[p] = part_gs[p] + (tg[p] - part_gs[p]) * a;
        if (tg[p] == 0.0f && g1[p] < 1e-3f)
            g1[p] = 0.0f;
    }
    for (i = 0; i < NV; i++) {
        gv_t *v = &gv[i];
        float *d = gdl[i], L0, L1, dL, Lc, lp, c, g, am, gl, gr, dgl, dgr, m = 0.0f, ph;
        uint16_t w;
        if (!v->on)
            continue;
        voices++;
        if (!v->player && !v->damped)
            busy[v->str] = 1;
        /* the length: a glide (a slide), the vibrato's wave */
        L0 = v->len * (1.0f + v->vdep * v->vamt * fm_sin_turns(v->vph));
        if (v->glide != 0.0f) {
            float nl = v->len + v->glide * (float)n;
            if ((v->glide > 0.0f && nl >= v->len_t) || (v->glide < 0.0f && nl <= v->len_t)) {
                nl = v->len_t;
                v->glide = 0.0f;
            }
            v->len = nl;
        }
        ph = v->vph + v->vinc * (float)n;
        v->vph = ph - fm_floorf(ph);
        if (v->vdep > 0.0f && (v->gate > 0 || v->gate < 0) && v->age + 1u != 0u) {
            v->vamt = fm_minf(v->vamt + (float)n * v->vk, 1.0f);
        }
        L1 = v->len * (1.0f + v->vdep * v->vamt * fm_sin_turns(v->vph));
        dL = (L1 - L0) / (float)n;
        Lc = L0;
        w = v->w;
        lp = v->lp, c = v->c, g = v->g, am = v->amp * lv * (v->player ? 1.0f : trim);
        gl = v->gl * am * part_gs[v->part];
        gr = v->gr * am * part_gs[v->part];
        dgl = (v->gl * am * g1[v->part] - gl) / (float)n;
        dgr = (v->gr * am * g1[v->part] - gr) / (float)n;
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
            w = (uint16_t)((w + 1u) & (DL - 1u));
            bufl[j] += y * gl;
            bufr[j] += y * gr;
            m = fm_maxf(m, fm_fabsf(y));
            gl += dgl, gr += dgr;
            Lc += dL;
        }
        v->w = w;
        v->lp = fm_flush(lp);
        v->lvl = m * v->amp;
        {
            float l = m * v->amp * g1[v->part];
            if (l > pk[v->part])
                pk[v->part] = l;
        }
        if (v->gate > 0) {                       /* the note's time: let go, stopped by the finger (an open string
                                                  * rings a little longer) */
            v->gate -= (int32_t)n;
            if (v->gate <= 0)
                damp(v, v->fret > 0 || v->harm ? 0.05f + 0.15f * ring : 0.12f + 0.5f * ring);
        }
        if (v->lvl < 6e-5f) {                    /* (-84 dB: gone) */
            {
                v->on = 0;
                if (!v->damped)
                    log_off(v);
            }
        }
    }
    for (p = 0; p < 4; p++) {
        part_gs[p] = g1[p];
        en_part_peak[p] = fm_maxf(en_part_peak[p] * 0.98f, pk[p]);
    }
    en_voices = (uint8_t)voices;
    for (j = 0; j < n; j++)                      /* (the buffers are empty before the strings) */
        bufm[j] = bufl[j] + bufr[j];
    /* the open strings in sympathy, where no finger is (one stopped and quiet costs nothing) */
    for (s = 0; s < 6; s++) {
        if (busy[s] && sy_in[s] < 0.0f)
            continue;
        float *d = sy_d[s], L = sy_len[s], lp = sy_lp[s], c = sy_c[s], g = sy_g[s], k = busy[s] ? 0.0f : 0.0035f, acc = 0.0f;
        uint16_t w = sy_w[s];
        if (busy[s])                             /* fretted or plucked: its sympathy stopped */
            g *= 0.995f;
        for (j = 0; j < n; j++) {
            float rp = (float)w - L + (float)DL, fr, y;
            int32_t ip = (int32_t)rp;
            fr = rp - (float)ip;
            y = d[ip & (DL - 1)];
            y += (d[(ip + 1) & (DL - 1)] - y) * fr;
            lp += (y - lp) * c;
            d[w] = lp * g + bufm[j] * k;
            w = (uint16_t)((w + 1u) & (DL - 1u));
            acc = fm_maxf(acc, fm_fabsf(y));
            bufl[j] += y * 0.35f;
            bufr[j] += y * 0.35f;
        }
        sy_w[s] = w;
        sy_lp[s] = fm_flush(lp);
        sy_in[s] = busy[s] && acc < 1e-5f ? -1.0f : k;   /* (asleep till the string is free) */
    }
    /* the body: its resonances added, in the middle */
    if (body_v != par[P_BODY])
        body_set();
    for (j = 0; j < n; j++) {
        float x = bufm[j] * 0.5f, y = 0.0f;
        int b;
        for (b = 0; b < 4; b++) {
            float o = bq[b].b0 * x + bq[b].z1;   /* (b1 = 0, b2 = -b0) */
            bq[b].z1 = -bq[b].a1 * o + bq[b].z2;
            bq[b].z2 = -bq[b].b0 * x - bq[b].a2 * o;
            y += o * bq[b].g;
        }
        bufl[j] += y;
        bufr[j] += y;
    }
}

/* a finger sliding on a wound string: noise through a narrow band gliding up (or down) the neck, at the bass's level */
static void render_squeak(uint32_t n)
{
    uint32_t j;
    float g = mix_g(P_BASS) * pf(P_SQUEAK);
    if (sq.n <= 0)
        return;
    for (j = 0; j < n && sq.t < sq.n; j++, sq.t++) {
        float u = (float)sq.t / (float)sq.n, f = sq.f0 + (sq.f1 - sq.f0) * u, w, r = 0.985f, y, e;
        w = FM_TWO_PI * f / EN_SR;
        e = u < 0.15f ? u / 0.15f : (1.0f - u) / 0.85f;
        e *= e;
        y = (1.0f - r) * noise() + 2.0f * r * (1.0f - 0.5f * w * w) * sq.y1 - r * r * sq.y2;   /* (cos w, near enough) */
        sq.y2 = sq.y1;
        sq.y1 = y;
        y *= sq.amp * e * g;
        bufl[j] += y * (1.0f - sq.pan);
        bufr[j] += y * (1.0f + sq.pan);
    }
    if (sq.t >= sq.n)
        sq.n = 0;
}

/* the room (its level the mix's Room) */
static void render_room(uint32_t n)
{
    uint32_t j;
    float rs = (float)pc.rsize * 0.01f, g = 0.6f + 0.3f * rs, damp_ = 0.42f, send = 0.38f;
    float tg = mix_g(P_ROOM), r1 = room_gs + (tg - room_gs) * fm_minf((float)n / (0.03f * EN_SR), 1.0f);
    float wet0 = (0.16f + 0.4f * rs) * room_gs, dw = ((0.16f + 0.4f * rs) * r1 - wet0) / (float)n, wet = wet0;
    if (tg == 0.0f && r1 < 1e-3f)
        r1 = 0.0f;
    for (j = 0; j < n; j++) {
        float in = (bufl[j] + bufr[j]) * 0.5f * send, x[4], sum, yl, yr;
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
        yl = x[0] + x[2] * 0.6f;
        yr = x[1] + x[3] * 0.6f;
        bufl[j] += yl * wet;
        bufr[j] += yr * wet;
        wet += dw;
    }
    for (j = 0; j < 4; j++)
        rv_lp[j] = fm_flush(rv_lp[j]);
    room_gs = r1;
}

static void render_bus(int32_t *out, uint32_t n, float gain)
{
    uint32_t j;
    float hp_a = onepole(35.0f), lv_rel = tau(0.5f);
    for (j = 0; j < n; j++) {
        float l = bufl[j] * fade, r = bufr[j] * fade, x, vol;
        fade = fade < fade_t ? fm_minf(fade + fade_rate, fade_t) : fm_maxf(fade - fade_rate, fade_t);
        hp_l += (l - hp_l) * hp_a;
        hp_r += (r - hp_r) * hp_a;
        l -= hp_l;
        r -= hp_r;
        vu_acc_l += l * l;
        vu_acc_r += r * r;
        x = fm_maxf(fm_fabsf(l), fm_fabsf(r)) * gain;   /* the leveller: above -3 dB only */
        lev = x > lev ? x : lev * lv_rel;        /* (at once: no plucked edge gets past it) */
        vol = lev > 0.7f ? 0.7f / lev : 1.0f;
        l *= gain * vol;
        r *= gain * vol;
        out[2 * j] = (int32_t)(fm_tanhf(l) * 8300000.0f);
        out[2 * j + 1] = (int32_t)(fm_tanhf(r) * 8300000.0f);
    }
}

/* the left hand's new shape: fretted notes it no longer holds stop (the finger lifts), open strings outside the
 * chord are stopped by the palm, the rest ring on */
static void shape_change(const ev_t *e)
{
    int i;
    float ring = pf(P_RING);
    for (i = 0; i < NV; i++) {
        gv_t *v = &gv[i];
        int nf;
        if (!v->on || v->player || v->damped || v->str > 5)
            continue;
        if (v->gate > 0 && !v->held)             /* the tune's note, still held */
            continue;
        nf = e->f[v->str];
        if (v->harm) {
            if (!(e->pcs >> (v->note % 12) & 1u))
                damp(v, 0.25f);
            continue;
        }
        if (v->fret > 0) {
            if (!(nf == v->fret && v->held))
                damp(v, 0.035f + 0.08f * ring);
        } else if (!(e->pcs >> (v->note % 12) & 1u))
            damp(v, 0.07f + 0.2f * ring);
    }
}

static void fire(ev_t *e)
{
    static const uint8_t PART[5] = {2, 1, 0, 2, 3};   /* R_BASS R_ARP R_MEL R_RUN R_PLAYER */
    switch (e->type) {
    case E_NOTE:
        pluck(e->str, e->note, e->fret, e->vel, e->gate, PART[e->role < 5 ? e->role : 0], e->flags);
        break;
    case E_CHORD: {
        volatile en_chl_t *c = &EN_CHL[en_ch_w % EN_NCH];
        int s;
        shape_change(e);
        en_chord_pcs = e->pcs;
        c->on = en_now_ms ? en_now_ms : 1u;
        c->root = e->root;
        c->type = e->ctype;
        c->bass = e->bass;
        for (s = 0; s < 6; s++)
            c->fret[s] = e->f[s];
        BARRIER();
        en_ch_w = en_ch_w + 1u;
        break;
    }
    case E_SQUEAK: {
        float f = 1100.0f + 600.0f * frand();
        sq.t = 0;
        sq.n = (int32_t)(EN_SR * (0.06f + 0.05f * frand()));
        sq.f0 = e->fret ? f : f * 1.6f;
        sq.f1 = e->fret ? f * 1.6f : f;
        sq.amp = 0.05f * e->vel;
        sq.pan = -0.25f;
        sq.y1 = sq.y2 = 0.0f;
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
                if (ring_left <= (int)k) {       /* the last chord has rung: the palm on the strings, the quiet */
                    for (i = 0; i < NV; i++)
                        if (gv[i].on && !gv[i].player)
                            damp(&gv[i], 0.5f);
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
        render_strings(k);
        render_squeak(k);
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
#include <stdio.h>
/* every token of every progression in every key its idioms play: found (a tagged voicing must be in the table),
 * every note of the shape in the chord, the root and the third there (the seventh too in a seventh chord), three
 * strings at least, a hand's stretch */
static int chk_tok(int kd, const char *t, int n, const char *where)
{
    ch_t c;
    int bad = 0, s, lo = 99, hi = 0, cnt = 0, have = 0, r, ty, intab = 0;
    const ent_t *e;
    uint16_t m;
    for (e = KEYS[kd].e; e->tok; e++)
        if (eq_n(t, e->tok, n))
            intab = 1;
    if (!resolve(kd, t, n, &c)) {
        printf("  %s: key %d: '%.*s' has no shape\n", where, kd, n, t);
        return 1;
    }
    ty = tok_type(t, n, &r, KEYS[kd].minor);
    for (s = 0; s < n; s++)
        if (t[s] == '_' && !intab) {
            printf("  %s: key %d: '%.*s' (a voicing) not in the table\n", where, kd, n, t);
            bad++;
        }
    m = ch_pcs(&c);
    for (s = 0; s < 6; s++)
        if (c.f[s] >= 0) {
            int p = (open_of(s, KEYS[kd].dropd) + c.f[s]) % 12;
            cnt++;
            have |= 1 << p;
            if (!(m >> p & 1u) && !(t[n - 1] == 'p' && p == KEYS[kd].key)) {   /* (a pedal: the tonic) */
                printf("  %s: key %d: '%.*s' string %d fret %d (%s) not in the chord\n", where, kd, n, t, s, c.f[s],
                       EN_NOTE_NAME[p]);
                bad++;
            }
            if (c.f[s] > 0) {
                lo = c.f[s] < lo ? c.f[s] : lo;
                hi = c.f[s] > hi ? c.f[s] : hi;
            }
        }
    {
        int third = ty == T_SUS4 || ty == T_7SUS ? 5 : (CT[ty].iv >> 3 & 1u) ? 3 : 4, sev = -1;
        if (ty == T_7 || ty == T_M7 || ty == T_HDIM || ty == T_7SUS)
            sev = 10;
        else if (ty == T_MAJ7)
            sev = 11;
        else if (ty == T_DIM7)
            sev = 9;
        else if (ty == T_6 || ty == T_M6)
            sev = 9;
        if (!(have >> c.root & 1))
            printf("  %s: key %d: '%.*s' no root\n", where, kd, n, t), bad++;
        if (!(have >> ((c.root + third) % 12) & 1))
            printf("  %s: key %d: '%.*s' no third\n", where, kd, n, t), bad++;
        if (sev >= 0 && !(have >> ((c.root + sev) % 12) & 1))
            printf("  %s: key %d: '%.*s' no seventh (or sixth)\n", where, kd, n, t), bad++;
    }
    if (cnt < 3)
        printf("  %s: key %d: '%.*s' %d strings\n", where, kd, n, t, cnt), bad++;
    if (hi && hi - lo > 4)
        printf("  %s: key %d: '%.*s' a stretch of %d frets\n", where, kd, n, t, hi - lo), bad++;
    (void)r;
    return bad;
}
static int chk_prog(int kd, const char *s, const char *where)
{
    int bad = 0;
    while (*s) {
        const char *t;
        if (*s == ' ' || *s == '|' || *s == '.') {
            s++;
            continue;
        }
        t = s;
        while (*s && *s != ' ' && *s != '|')
            s++;
        bad += chk_tok(kd, t, (int)(s - t), where);
    }
    return bad;
}
int en_check_tables(void)
{
    int st, bad = 0, kd, i;
    for (st = 0; st < EN_NSTYLES; st++)
        for (kd = 0; kd < KD_N; kd++) {
            const style_t *s = &STYLES[st];
            const form_t *f;
            int nf, minor = KEYS[kd].minor;
            if (!(s->keys >> kd & 1u))
                continue;
            if ((s->idiom == ID_HAB || s->idiom == ID_MIL) && !minor)
                continue;
            f = forms_of(s->idiom, minor, &nf);
            for (i = 0; i < nf; i++) {
                bad += chk_prog(kd, f[i].a1, s->name);
                bad += chk_prog(kd, f[i].a2, s->name);
                if (f[i].bpar && KEYS[kd].par >= 0)
                    bad += chk_prog(KEYS[kd].par, f[i].b, s->name);
                else
                    bad += chk_prog(kd, f[i].b, s->name);
            }
            bad += chk_prog(kd, s->idiom == ID_PRELUDE ? (minor ? TAG_PMIN : TAG_PMAJ) : minor ? TAG_MIN : TAG_MAJ, s->name);
            bad += chk_prog(kd, minor ? "i | I | V7" : "I | V7", s->name);
        }
    return bad;
}
#endif
