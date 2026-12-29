/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * SLACK KEY PORCH: ashtonwallen, 2026 */
/* The instrument (slackkey.h). One compilation unit, -O2. The command queue, the render's shape and the room are
 * AMB-1's by way of FELT PIANO and NYLON GUITAR; the songs, the open tunings, the playing and the steel string are
 * SLACK KEY PORCH's own. */
#include "slackkey.h"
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
    {"Tempo", 40, 140, 72},  {"Fullness", 0, 100, 50}, {"Tone", 0, 100, 45},  {"Lilt", 0, 100, 40},
    {"Dynamics", 0, 100, 50}, {"Slides", 0, 100, 45}, {"Ring", 0, 100, 60}, {"Rubato", 0, 100, 40},
    {"Body", 0, 100, 40},    {"Outdoors", 0, 100, 0}, {"Length", 0, 4, 1},
    {"Melody", 0, 36, EN_MIX_0DB}, {"Bass", 0, 36, EN_MIX_0DB}, {"Chimes", 0, 36, EN_MIX_0DB},
    {"Porch", 0, 36, EN_MIX_0DB},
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
    else if (i >= P_MEL && i <= P_PORCH) {       /* a mix level: Off, or dB */
        if (v <= 0)
            put_s(buf, "Off");
        else if (v == EN_MIX_0DB)
            put_s(buf, "0 dB");
        else {
            char *e = buf;
            *e++ = v > EN_MIX_0DB ? '+' : '-';
            put_s(put_u(e, (uint32_t)(v > EN_MIX_0DB ? v - EN_MIX_0DB : EN_MIX_0DB - v)), " dB");
        }
    } else if (i == P_BODY)                      /* the top: koa (warm, close) .. spruce (open, bright) */
        put_s(buf, v < 34 ? "Koa" : v < 67 ? "Both" : "Spruce");
    else if (i == P_LILT && v <= 0)
        put_s(buf, "Even");
    else if ((i == P_ORN || i == P_OUT) && v <= 0)
        put_s(buf, "Off");
    else
        put_u(buf, (uint32_t)(v < 0 ? 0 : v));
}

/* ------------------------------------------------------------- tunings --- */
/* the open strings, low to high; the family (which bass grips it has: 0 the G tunings, the tonic on the fifth string;
 * 1 the C tunings, the tonic on the sixth); the tonic; the tune's "1"; the string whose open note is the major seventh
 * (the wahine tunings: hammered on to the tonic, pulled off again), 0xFF none; the last chord */
typedef struct {
    const char *name, *notes;
    int8_t open[6];
    uint8_t fam, key, one, wah;
    int8_t fin[6];
} tun_t;
static const tun_t TUN[TU_N] = {
    {"taro patch",   "D G D G B D",  {38, 43, 50, 55, 59, 62}, 0, 7, 67, 0xFF, {-1, 0, 0, 0, 0, 0}},
    {"G wahine",     "D G D F# B D", {38, 43, 50, 54, 59, 62}, 0, 7, 67, 3, {-1, 0, 0, 1, 0, 0}},
    {"C wahine",     "C G D G B D",  {36, 43, 50, 55, 59, 62}, 1, 0, 60, 4, {0, 0, 2, 0, 1, 2}},
    {"drop C",       "C G D G B E",  {36, 43, 50, 55, 59, 64}, 1, 0, 60, 4, {0, 0, 2, 0, 1, 0}},
    {"double slack", "C F C E A C",  {36, 41, 48, 52, 57, 60}, 0, 5, 65, 3, {-1, 0, 0, 1, 0, 0}},
};
const char *en_tuning_name(int t) { return TUN[(unsigned)t < TU_N ? t : 0].name; }
const char *en_tuning_notes(int t) { return TUN[(unsigned)t < TU_N ? t : 0].notes; }

/* -------------------------------------------------------------- chords --- */
/* the songs' chords: root over the key, notes over the root, the scale's note each one alters (in it, out of it) */
enum { C_I, C_I7, C_IM, C_IV, C_iv, C_V7, C_II7, C_ii, C_vi, C_III7, C_VI7, C_N };
static const struct {
    const char *tok, *sym;
    uint8_t root;
    uint16_t iv;
    int8_t in, out;
} CH[C_N] = {
    {"I", "", 0, 0x091, -1, -1},  {"I7", "7", 0, 0x491, 10, 11}, {"IM", "maj7", 0, 0x891, -1, -1},
    {"IV", "", 5, 0x091, -1, -1}, {"iv", "m", 5, 0x089, 8, 9},   {"V7", "7", 7, 0x491, -1, -1},
    {"II7", "7", 2, 0x491, 6, 5}, {"ii", "m", 2, 0x089, -1, -1}, {"vi", "m", 9, 0x089, -1, -1},
    {"III7", "7", 4, 0x491, 8, 7}, {"VI7", "7", 9, 0x491, 1, 0},
};
void en_chord_name(int root, int type, char *b)
{
    put_s(put_s(b, EN_NOTE_NAME[(root % 12 + 12) % 12]), CH[(unsigned)type < C_N ? type : 0].sym);
}

/* the thumb's grips, as (string, fret) for the four beats: the root, the string over it, the other bass, the string
 * over it. Several to a chord, the first the usual one, the others where the hand is when the tune climbs (a barre at
 * the fifth fret, up at the ninth or tenth), then an open string alone (a pedal; string 9: nothing on that beat) */
typedef struct {
    uint8_t ch;
    uint8_t b[4][2];
} grip_t;
static const grip_t GRIP_G[] = {
    {C_I, {{1, 0}, {2, 0}, {0, 0}, {2, 0}}},
    {C_IM, {{1, 0}, {2, 0}, {0, 0}, {2, 0}}},
    {C_I7, {{1, 0}, {2, 3}, {0, 0}, {2, 3}}},   {C_I7, {{1, 0}, {2, 0}, {0, 0}, {2, 0}}},
    {C_IV, {{1, 5}, {2, 5}, {0, 5}, {2, 5}}},   {C_IV, {{1, 5}, {2, 2}, {0, 5}, {2, 2}}},
    {C_IV, {{0, 10}, {1, 12}, {0, 10}, {1, 12}}}, {C_IV, {{1, 0}, {9, 0}, {1, 0}, {9, 0}}},
    {C_iv, {{1, 5}, {2, 5}, {0, 5}, {2, 5}}},   {C_iv, {{0, 10}, {1, 12}, {0, 10}, {1, 12}}},
    {C_iv, {{1, 0}, {9, 0}, {1, 0}, {9, 0}}},
    {C_V7, {{0, 0}, {2, 0}, {1, 2}, {2, 0}}},   {C_V7, {{0, 0}, {2, 0}, {0, 0}, {2, 0}}},
    {C_II7, {{1, 2}, {2, 2}, {0, 2}, {2, 2}}},  {C_II7, {{0, 7}, {1, 9}, {0, 7}, {1, 9}}},
    {C_II7, {{0, 7}, {2, 7}, {0, 7}, {2, 7}}},  {C_II7, {{1, 0}, {9, 0}, {1, 0}, {9, 0}}},
    {C_ii, {{1, 2}, {2, 2}, {0, 2}, {2, 2}}},   {C_ii, {{0, 7}, {1, 9}, {0, 7}, {1, 9}}},
    {C_vi, {{0, 2}, {2, 2}, {1, 4}, {2, 2}}},   {C_vi, {{0, 2}, {2, 2}, {0, 2}, {2, 2}}},
    {C_vi, {{1, 9}, {2, 9}, {0, 9}, {2, 9}}},   {C_vi, {{1, 0}, {9, 0}, {1, 0}, {9, 0}}},
    {C_III7, {{1, 4}, {2, 4}, {0, 4}, {2, 4}}}, {C_III7, {{0, 9}, {2, 9}, {0, 9}, {2, 9}}},
    {C_VI7, {{0, 2}, {2, 2}, {1, 4}, {2, 2}}},  {C_VI7, {{0, 2}, {2, 2}, {0, 2}, {2, 2}}},
    {C_VI7, {{1, 9}, {2, 9}, {0, 9}, {2, 9}}},
};
static const grip_t GRIP_C[] = {
    {C_I, {{0, 0}, {2, 2}, {1, 0}, {2, 2}}},    {C_I, {{0, 0}, {1, 0}, {0, 0}, {1, 0}}},
    {C_IM, {{0, 0}, {2, 2}, {1, 0}, {2, 2}}},   {C_IM, {{0, 0}, {1, 0}, {0, 0}, {1, 0}}},
    {C_I7, {{0, 0}, {2, 2}, {1, 3}, {2, 2}}},   {C_I7, {{0, 0}, {1, 0}, {0, 0}, {1, 0}}},
    {C_IV, {{0, 5}, {2, 3}, {1, 5}, {2, 3}}},   {C_IV, {{0, 5}, {1, 5}, {0, 5}, {1, 5}}},
    {C_IV, {{2, 3}, {1, 2}, {2, 3}, {1, 2}}},   {C_IV, {{0, 0}, {9, 0}, {0, 0}, {9, 0}}},
    {C_iv, {{0, 5}, {2, 3}, {1, 5}, {2, 3}}},   {C_iv, {{0, 5}, {1, 5}, {0, 5}, {1, 5}}},
    {C_iv, {{0, 0}, {9, 0}, {0, 0}, {9, 0}}},
    {C_V7, {{1, 0}, {2, 0}, {0, 2}, {2, 0}}},   {C_V7, {{1, 0}, {2, 0}, {1, 0}, {2, 0}}},
    {C_II7, {{0, 2}, {2, 0}, {1, 2}, {2, 0}}},  {C_II7, {{2, 0}, {1, 2}, {2, 0}, {1, 2}}},
    {C_II7, {{2, 0}, {9, 0}, {2, 0}, {9, 0}}},
    {C_ii, {{0, 2}, {2, 0}, {1, 2}, {2, 0}}},   {C_ii, {{2, 0}, {9, 0}, {2, 0}, {9, 0}}},
    {C_vi, {{1, 2}, {2, 2}, {0, 4}, {2, 2}}},   {C_vi, {{1, 2}, {2, 2}, {1, 2}, {2, 2}}},
    {C_vi, {{0, 9}, {1, 9}, {0, 9}, {1, 9}}},   {C_vi, {{0, 0}, {9, 0}, {0, 0}, {9, 0}}},
    {C_III7, {{0, 4}, {2, 2}, {1, 4}, {2, 2}}}, {C_III7, {{0, 4}, {1, 4}, {0, 4}, {1, 4}}},
    {C_VI7, {{1, 2}, {2, 2}, {0, 4}, {2, 2}}},  {C_VI7, {{1, 2}, {2, 2}, {1, 2}, {2, 2}}},
};

/* --------------------------------------------------------------- songs --- */
/* Original tunes, written out: the chords (a bar's share it), then the tune in degrees of the key ("," an octave down,
 * "'" up, "#" and "b" before the degree, "r" a rest) with lengths: h half, q quarter, e eighth, "." half as long
 * again. Verses close at home; the B parts (the hui) go somewhere else and lead back. */
typedef struct {
    const char *ch, *mel;
} tune_t;
/* slow songs, 4/4 */
static const tune_t SONG_A[] = {
    {"I|I|IV|I|V7|V7|I V7|I",
     "5,q 1q 3q. 2e|1h 5,h|6,q 1q 4q. 3e|3h. rq|2q 4q 3q. 2e|7,q 2h 5,q|1q 3q 2q 7,q|1h. rq"},
    {"I|IV|I|I|V7|V7|I V7|I",
     "3h 2e 3e 5q|4h. 6,q|1h 3q. 2e|1h. rq|7,q 1q 2h|4q. 3e 2h|3q. 1e 2q 7,q|1h. rq"},
    {"I|I7|IV|iv|I VI7|II7 V7|I|I",
     "5h 3q 1q|3q. 4e 5h|6h 5q 4q|b6h 5q 4q|5q 3q 3q #1q|2h 4q 2q|1q. 2e 3q 5,q|1h. rq"},
    {"I|I|V7|V7|V7|V7|I|I",
     "1q. 2e 3h|3q 2q 1q 6,q|2h. rq|2q. 3e 4q 2q|7,h 2q 4q|4q 3q 2q 7,q|1h 3q 2q|1h. rq"},
    {"I|vi|IV|V7|I|vi|II7 V7|I",
     "3q. 2e 1q 5,q|6,h 1q. 3e|4q. 3e 1q 6,q|2h. rq|3q. 2e 1q 5,q|6,h 1h|2q 1q 7,h|1h. rq"},
    {"I|III7|vi|vi|IV|I V7|I|I",
     "1q 3q 5h|3q. 2e 7,h|1q 3q 6,h|1q. 2e 3h|4q. 3e 1q 6,q|3q. 1e 2q 7,q|1h 3q 1q|1h. rq"},
    {"IM|IM|IV|iv|IM|V7|IM|IM",
     "3q. 1e 7,h|1q. 7,e 5,h|6,q 1q 4q. 3e|b6,q 1q 4q. 2e|3h 7,q 1q|2q. 4e 2q 7,q|1q. 7,e 1h|1h. rq"},
    {"IV|I|V7|I|IV|I|II7 V7|I",
     "4e 4e 4e 3e 1q 6,q|3h 1h|2q 2e 3e 4q 2q|3h. rq|6q. 5e 4q 1q|5q 3q 1h|2q. 1e 7,q 2q|1h. rq"},
    {"I|I|I|V7|V7|V7|V7|I",
     "rq 1e 2e 3q 5q|3h. rq|rq 1e 2e 3q 1q|2h. rq|rq 7,e 1e 2q 4q|2h. rq|rq 2e 3e 4q 7,q|1h. rq"},
    {"I|IV I|V7|I|I7|IV|I V7|I",
     "1e 2e 3q 3q 5q|6q 4q 5h|4q. 3e 2q 7,q|3h. rq|5q. 3e b7,h|6,q 1q 4h|3q. 1e 2q 7,q|1h. rq"},
    {"I|I|IV|I|vi|II7|V7|I",
     "5,h 3h|2q. 1e 1h|6,h 4h|3h. rq|3h 1h|2h. 1q|7,h 4q 2q|1h. rq"},
    {"I|V7|V7|I|I|V7|V7|I",
     "5q. 4e 3q 1q|4h. 2q|4q. 3e 2q 7,q|3h. rq|5q. 4e 3q 1q|4q. 3e 2h|5,q 7,q 4q 2q|1h. rq"},
};
static const tune_t SONG_B[] = {
    {"IV|IV|I|I|II7|II7|V7|V7",
     "6q. 5e 4h|4q 5q 6h|5q. 3e 1h|3h. rq|2q 3q #4h|6q. 5e #4q 2q|5h 4h|2h. rq"},
    {"I7|IV|IV|I|I VI7|II7|V7|V7",
     "5q. 5e 5q 3q|4h 6h|6q. 5e 4q 1q|3h. rq|3q 5q 3q #1q|2q. 3e #4h|4h 2q 7,q|2h. rq"},
    {"vi|vi|III7|III7|vi|II7|V7|V7",
     "1q. 7,e 6,q 1q|3h. rq|2q. 3e 2q 7,q|3h. rq|6q. 5e 3q 1q|2q 3q #4h|5q. 4e 2h|2h. rq"},
    {"IV|iv|I|VI7|II7|V7|I|I",
     "6h 4q. 5e|b6h 4h|5q. 3e 1h|3q. 2e #1h|2q #4q 6h|5q. 4e 2q 7,q|1h 3q. 2e|1h. rq"},
    {"IV|I|V7|I|IV|I|II7|V7",
     "4q 6q 4h|3q 5q 3h|2q 4q 2q 7,q|1h. rq|4q 6q 4h|5q. 3e 1h|2q #4q 6q. 5e|5q 4q 2h"},
    {"IM|IV|IM|IV|vi|II7|V7|V7",
     "3h 5h|6h. 4q|3h 5h|4h. rq|1q 3q 6q 5q|#4h 2h|4h 2q 7,q|2h. rq"},
};
/* waltzes, 3/4 */
static const tune_t WALTZ_A[] = {
    {"I|I|IV|I|I|I|V7|V7|I|I|IV|I|V7|V7|I|I",
     "5,q 1q 3q|3h 2q|1q 4q 3q|3h.|5,q 1q 3q|5h 3q|2h.|2h rq|5,q 1q 3q|3h 2q|1q 4q 6q|5h 3q|4q. 3e 2q|7,h 2q|1h.|1h rq"},
    {"I|V7|V7|I|I|V7|V7|I|IV|IV|I|I|V7|V7|I|I",
     "3h 5q|4h 2q|7,q 2q 4q|3h.|3h 5q|4h 2q|5,q 7,q 2q|1h.|6h 4q|1q 4q 6q|5h 3q|1h 3q|2h 4q|3q 2q 7,q|1h.|1h rq"},
    {"I|vi|IV|V7|I|vi|II7|V7|I|vi|IV|iv|I|V7|I|I",
     "3q. 2e 1q|6,h 1q|4q. 3e 1q|2h.|3q. 2e 1q|3h 1q|2q 3q #4q|5h.|5q. 4e 3q|3h 1q|6q. 5e 4q|b6h 4q|3h 5q|4q 2q 7,q|1h.|1h rq"},
    {"I|I|V7|V7|V7|V7|I|I|I|I7|IV|IV|I|V7|I|I",
     "rq 3q 5q|3h 1q|rq 2q 4q|2h 7,q|rq 2q 4q|3h 2q|1h 3q|5h.|rq 3q 5q|5h 3q|rq 4q 6q|6h 4q|5q. 4e 3q|2q 4q 7,q|1h.|1h rq"},
    {"IM|IM|IV|IV|V7|V7|IM|IM|IM|VI7|ii|iv|IM|V7|I|I",
     "3h 7,q|1h 5,q|4h 1q|6,h.|2h 4q|7,h 2q|1h 7,q|1h.|3h 5q|3h #1q|2h 4q|4h b6q|5h 3q|2h 7,q|1h.|1h rq"},
    {"IV|IV|I|I|V7|V7|I|I7|IV|iv|I|VI7|II7|V7|I|I",
     "4q 5q 6q|6h 4q|3q 4q 5q|5h.|2q 3q 4q|4h 2q|3h.|5h 3q|4q 5q 6q|b6h 4q|5h 3q|3q. 2e #1q|2h #4q|4q 2q 7,q|1h.|1h rq"},
    {"I|IV|I|V7|I|IV|V7|I|vi|vi|IV|IV|I|V7|I|I",
     "1q 3q 5,q|6,h 1q|3h 1q|2h.|1q 3q 5q|4h 6,q|7,q 2q 4q|3h.|6h 3q|1h 3q|4h 5q|6h.|5q 3q 1q|2h 7,q|1h.|1h rq"},
};
static const tune_t WALTZ_B[] = {
    {"IV|IV|I|I|V7|V7|I|I|IV|IV|I|I|II7|II7|V7|V7",
     "6h.|5q 4q 1q|5h.|3h 1q|4h.|3q 2q 7,q|3h.|1h.|6h.|5q 4q 6q|5h 3q|1h 3q|2q 3q #4q|6h #4q|5h 4q|2h rq"},
    {"vi|vi|III7|III7|vi|vi|II7|V7|I|I7|IV|iv|I|V7|I|I",
     "3q 1q 6,q|3h.|2q 7,q 3q|3h.|6q 5q 3q|1h 3q|2h #4q|5h.|5h 3q|5q. 4e 3q|6h 4q|b6h 4q|3q 5q 3q|2q 4q 7,q|1h.|1h rq"},
    {"I7|I7|IV|IV|II7|II7|V7|V7|I7|I7|IV|iv|I|V7|I|I",
     "3q 4q 5q|5h.|4q 5q 6q|6h.|#4q 5q 6q|6h #4q|5q 4q 2q|2h rq|3q 4q 5q|5h 3q|4q 5q 6q|b6h.|5h 3q|4q 2q 7,q|1h.|1h rq"},
};
/* hymn-like airs, 4/4: chords moving under the tune */
static const tune_t HYMN_A[] = {
    {"I IV|I|I vi|V7|I IV|I|IV V7|I",
     "3q 3q 4q 6q|5h. 3q|3q 2q 1q 3q|2h. rq|3q 3q 4q 6q|5q 3q 1h|4q 1q 2q 7,q|1h. rq"},
    {"I|IV I|V7 I|II7 V7|I I7|IV iv|I V7|I",
     "5,q 1q 1q 3q|4h 3h|2q 4q 3q 1q|2q 1q 7,h|5,q 1q 3q 5q|6h b6h|5q 3q 2q 7,q|1h. rq"},
    {"vi|IV I|IV I|V7|vi III7|IV I|II7 V7|I",
     "6,h 1q 3q|4h 3h|1q 4q 3q 1q|2h. rq|3h 2q 7,q|1q 4q 3h|2q 3q 4q 7,q|1h. rq"},
    {"I|V7 I|IV I|V7|I|V7 I|IV V7|I",
     "1h 3q 5q|4q. 2e 3h|6q 4q 5q 3q|2h. rq|1h 3q 5q|4q 2q 3h|6,q 4q 2q 7,q|1h. rq"},
    {"IM|IV|IM|V7|ii|iv|IM V7|I",
     "5,h 3h|1h 4h|3h 1q 7,q|2h. rq|2h 4h|b6h 4h|3h 2q 7,q|1h. rq"},
    {"I|vi|ii V7|I|I|IV|I V7|I",
     "3h 5q. 3e|1h. 3q|4q 2q 4q 7,q|3h. rq|5,q 1q 3h|4q. 3e 1q 6,q|1q 3q 2q 7,q|1h. rq"},
};
static const tune_t HYMN_B[] = {
    {"IV|I|IV|I|vi|II7|V7|V7",
     "6h 4q 6q|5h 3h|4q. 3e 1q 4q|3h. rq|3h 1q 3q|2h #4h|5q 4q 2q 4q|2h. rq"},
    {"vi III7|vi|IV I|V7|vi III7|vi II7|V7|V7",
     "1q 3q 2q 7,q|1h. 3q|4q 6q 5h|2h. rq|6q 3q 2q 3q|3q 1q #4h|5h 4h|2h. rq"},
    {"I7|IV|V7|I|I7|IV iv|I VI7|II7 V7",
     "5h 3h|4q. 5e 6h|5q 4q 2h|3h. rq|5h 3h|6h b6h|5q 3q 3q #1q|2h 4q 2q"},
};
/* easy swinging ones, 4/4 */
static const tune_t SWING_A[] = {
    {"I|I7|IV|I|V7|V7|I V7|I",
     "1e 2e 3q 5e 3q.|5e 3e 5q 3e b7,q.|6,e 1e 4q 6e 4q.|3h. rq|2e 3e 4q 2e 7,q.|2e 4e 3q 2e 7,q.|1q 3e 1e 2q 7,q|1h. rq"},
    {"I|VI7|II7|V7|I|VI7|II7 V7|I",
     "rq 3e 5e 3q 1q|3e #1e 3h.|rq 2e #4e 6q #4q|5e 4e 2h.|rq 3e 5e 3q 1q|3q #1e 3q. rq|2q. 1e 7,q 2q|1h. rq"},
    {"I|IV|I|V7|I|IV|V7|I",
     "5,e 1e 3e 1e 3h|4e 3e 1e 6,e 1h|5,e 1e 3e 1e 3q 5q|2h. rq|5,e 1e 3e 1e 3h|4e 3e 1e 6,e 4h|2q 4e 2e 7,q 2q|1h. rq"},
    {"I|I|V7|V7|V7|V7|I|I",
     "3q. 5e 5h|3q. 1e 1h|2q. 4e 4h|2q. 7,e 7,q rq|2e 3e 4e 3e 2q 7,q|5,e 7,e 2e 4e 4q 2q|1e 3e 5e 3e 1h|1h. rq"},
    {"IV|I|IV|I|IV|I|II7 V7|I",
     "6q 4e 6e rq 4q|5q 3e 5q. rq|6q 4e 1e 4h|3h. rq|6q 4e 6e rq 4q|5q 3e 1q. rq|2e 3e #4q 4e 2e 7,q|1h. rq"},
    {"I|I|IV|iv|I|VI7|II7 V7|I",
     "5q 3e 1e 3h|5q 3e 1e 5,h|6q 4e 1e 4h|b6q 4e 1e 4h|5q 3e 1e 3q 5q|3q #1e 3q. rq|2q #4e 2e 4q 7,q|1h. rq"},
};
static const tune_t SWING_B[] = {
    {"I7|I7|IV|IV|II7|II7|V7|V7",
     "5e 5e 5q 3e 5q.|5h. rq|6e 6e 6q 4e 6q.|6h. rq|6e 6e #4q 2e #4q.|6q #4e 2q. rq|5q 4e 2e 4q 2q|5,q 7,q 2q rq"},
    {"III7|III7|VI7|VI7|II7|II7|V7|V7",
     "3e 2e 7,q 2e 3q.|3h. rq|3e 2e #1q 2e 3q.|3h. rq|#4e 3e 2q 3e #4q.|6h #4q 2q|5q 4e 3e 2q 4q|2h. rq"},
    {"IV|iv|I|VI7|II7|V7|I|I",
     "6q. 4e 4q 6q|b6q. 4e 4h|5q. 3e 3q 5q|3q #1e 3q. rq|2e 3e #4q 6q #4q|5e 4e 2q 4q 7,q|1q 3e 1q. rq|1h. rq"},
};
/* the vamps: the turnaround between the verses, II7 V7 home, in sixths */
static const tune_t VAMP4[] = {                  /* slow songs and airs take the first four, swinging ones the rest */
    {"II7 V7|I", "#4q 3e 2e 4q 3e 2e|1e 3e 5,q 1q rq"},
    {"II7 V7|I", "2q #4q 4q 2q|3h 1q rq"},
    {"II7 V7|I", "6,e 1e 2q 4e 2e 7,q|1q 5,e 3e 1q rq"},
    {"II7 V7|I", "#4h 4q 2q|3q 2q 1q rq"},
    {"II7 V7|I", "6q #4e 6e 5q 4e 2e|3e 1e 2e 7,e 1q rq"},
    {"II7 V7|I", "2e 3e #4q 4e 3e 2q|3q 1e 5,e 1q rq"},
    {"II7 V7|I", "#4q 3e 2e 4q 3e 2e|1e 3e 5,q 1q rq"},
};
static const tune_t VAMP3[] = {
    {"II7|V7|I|I", "2q 3q #4q|4q 3q 2q|1h 5,q|1h rq"},
    {"II7|V7|I|I", "#4h 3q|4h 2q|3q 1q 5,q|1h rq"},
    {"II7|V7|I|I", "6,q 1q 2q|4q 2q 7,q|1q 3q 5,q|1h rq"},
};

/* ------------------------------------------------------------- presets --- */
/* the user's ten (Tempo Fullness Tone Lilt, Dynamics Slides Ring Rubato, Body Outdoors) and the preset's own: the
 * kind of song, the tuning, the capo's fret (a piece takes it about half the time), what is outside, the room */
typedef struct {
    const char *name;
    int8_t v[P_NSTYLE];
    uint8_t idiom, tun, capo, amb, room;
} style_t;
static const style_t STYLES[EN_NSTYLES] = {
    /*                    Tem Ful Ton Lil  Dyn Sli Rng Rub  Bdy Out */
    {"Loose Pegs",       {72, 50, 42, 45, 50, 45, 65, 40, 35, 30}, ID_SONG, TU_TARO, 2, AM_SURF, 45},
    {"Breadfruit",       {66, 45, 38, 35, 45, 50, 75, 45, 25, 0}, ID_SONG, TU_GWAH, 2, AM_CRICKET, 50},
    {"Shell Ginger",     {92, 50, 48, 20, 50, 45, 65, 40, 50, 24}, ID_WALTZ, TU_TARO, 2, AM_CRICKET, 45},
    {"Church Fan",       {60, 40, 35, 0, 45, 25, 70, 50, 40, 0}, ID_HYMN, TU_DROPC, 2, AM_SURF, 75},
    {"Stirrup Leather",  {104, 55, 55, 85, 60, 45, 50, 20, 55, 0}, ID_SWING, TU_TARO, 0, AM_CRICKET, 35},
    {"Corrugated Eave",  {62, 45, 40, 40, 45, 40, 70, 45, 30, 36}, ID_SONG, TU_CWAH, 2, AM_RAIN, 40},
    {"Kerosene Wick",    {54, 30, 25, 0, 40, 30, 80, 55, 15, 26}, ID_HYMN, TU_DSLACK, 0, AM_CRICKET, 55},
    {"Slippers by Door", {96, 50, 50, 75, 55, 50, 55, 25, 45, 0}, ID_SWING, TU_DROPC, 3, AM_SURF, 40},
    {"Koa Shavings",     {80, 45, 35, 15, 45, 45, 70, 50, 10, 0}, ID_WALTZ, TU_CWAH, 3, AM_RAIN, 50},
    {"Salted Plum",      {76, 65, 45, 55, 50, 55, 60, 35, 35, 28}, ID_SONG, TU_DSLACK, 0, AM_SURF, 45},
    {"Cane Haul Track",  {116, 65, 60, 70, 60, 40, 45, 15, 70, 0}, ID_SWING, TU_GWAH, 0, AM_CRICKET, 30},
    {"Reef Shoes",       {70, 60, 55, 50, 50, 50, 65, 40, 65, 42}, ID_SONG, TU_DROPC, 2, AM_SURF, 45},
    {"Papaya Seeds",     {104, 60, 55, 25, 55, 50, 55, 30, 60, 0}, ID_WALTZ, TU_DSLACK, 2, AM_CRICKET, 40},
    {"Ironwood Needles", {50, 30, 30, 25, 40, 40, 90, 60, 40, 24}, ID_SONG, TU_GWAH, 0, AM_SURF, 70},
};
static const style_t *sty(int i) { return &STYLES[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return sty(i)->name; }
int en_style_idiom(int i) { return sty(i)->idiom; }
int en_style_amb(int i) { return sty(i)->amb; }
void en_style_recipe(int i, int16_t *par)
{
    int k;
    for (k = 0; k < P_NSTYLE; k++)
        par[k] = sty(i)->v[k];
}
static const char *const IDIOM_NAME[ID_N] = {"Song", "Waltz", "Air", "Swing"};
const char *en_idiom_name(int id) { return IDIOM_NAME[(unsigned)id < ID_N ? id : 0]; }

/* -------------------------------------------------------------- titles --- */
static const char *const T_THING[] = {
    "porch step", "screen door", "washtub", "long driveway", "net shed", "water tank", "coffee can", "back road",
    "clothesline", "tin cup", "gate latch", "wooden spoon", "fishing pole", "tide pool", "kitchen chair", "straw hat",
    "ditch bridge", "bread oven", "sewing box", "stone wall", "boat ramp", "mango tree", "feed store", "letter box",
    "lamp shelf", "garden hose", "old jeep", "rope swing", "tackle box", "banana patch"};
static const char *const T_ADJ[] = {"slow", "easy", "barefoot", "unhurried", "quiet", "homeward", "second",
                                    "borrowed", "small", "folded", "warm", "sleepy", "crooked", "patient"};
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
    static const char *const ID[ID_N][2] = {{"song", "tune"}, {"waltz", "waltz"}, {"air", "hymn"}, {"rag", "stroll"}};
    uint32_t h = en_track_rand(seed, 77u);
    const char *n = T_THING[(h >> 8) % (uint32_t)NA(T_THING)], *a = T_ADJ[h % (uint32_t)NA(T_ADJ)];
    const char *w = ID[(unsigned)idiom < ID_N ? idiom : 0][h >> 20 & 1u];
    if ((h >> 24) % 3u == 0)                     /* "easy waltz", "the net shed waltz", "waltz for a tin cup" */
        put_s(put_s(put_s(b, a), " "), w);
    else if ((h >> 24) % 3u == 1)
        put_s(put_s(put_s(put_s(b, "the "), n), " "), w);
    else
        put_s(put_s(put_s(b, w), n[0] == 'o' ? " for an " : " for a "), n);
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
volatile uint8_t en_playing, en_phase, en_repeat_on, en_key, en_idiom, en_meter = 4, en_bpm = 60;
volatile uint8_t en_tuning, en_capo, en_section = 'I', en_verse, en_nverse;
volatile uint32_t en_track_no, en_track_seed, en_seed_base = 0x534C4B31u, en_track_ms, en_track_len_ms;
volatile uint16_t en_chord_pcs;
volatile uint8_t en_voices;
volatile float en_vu_l, en_vu_r, en_swell;
volatile float en_part_peak[4];
volatile uint32_t en_now_ms, en_notes_played, en_tracks_played;
volatile en_logn_t EN_LOG[EN_NLOG];
volatile uint32_t en_log_w;
volatile en_chl_t EN_CHL[EN_NCH];
volatile uint32_t en_ch_w;
#ifdef EN_HOST
void (*en_dbg_note)(int bar, int tick, int note, float vel, int role, int dur_ticks, int str, int fret);
void (*en_dbg_chord)(int bar, int tick, int root_pc, int type, uint16_t pcs, uint16_t scale, int section);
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
/* A steel string swings in two planes. Each is a delay line a period long, read between samples, through a one-pole
 * loss filter and a gain that sets its ring: the first loud and quicker to fade, with a little stiffness (an allpass:
 * the high partials run ahead), the second quieter, a hair off in pitch, duller and slower to fade. Together: the
 * quick bloom and the long, gently beating tail. A fingertip's pluck fills both with the string's shape as it is let
 * go. Each voice is a string sounding; a new note on a string stops what it was ringing. */
#define NV 14
#define DL 1024
#define BLK 256
#define STIFF (-0.28f)
#define STIFF_D ((1.0f - STIFF) / (1.0f + STIFF))   /* its delay at the bottom, taken off the line */
enum { F_HARM = 1, F_HELD = 2, F_SLIDE = 4, F_SLUR = 8, F_THUMB = 16, F_SOFT = 32 };
typedef struct {
    float len, len_t, glide;                     /* the line's length, where it glides to, and how fast (per sample) */
    float r2, c2, g2, lp2;                       /* the second plane: its length over the first's, loss, gain, state */
    float c, g, lp, ax, ay;                      /* the loss filter (1 - pole), the loop's gain; the allpass's state */
    float gl, gr, amp;
    float vph, vinc, vdep, vamt;                 /* a slight vibrato on the tune's long notes */
    float lvl;
    int32_t gate;                                /* samples the note is held; < 0 held by the player; 0 let go */
    uint32_t log, age;
    uint16_t w;
    uint8_t on, str, fret, note, part, player, damped, held, harm;
} gv_t;
static gv_t gv[NV];
static float gdl[NV][DL] EN_POOL;
static float gd2[NV][DL] EN_POOL;
static uint32_t gv_clock;
static int capo, tun;                            /* the piece's capo and tuning */

static int gopen(int s) { return TUN[tun].open[s]; }

static void log_off(gv_t *v)
{
    if (en_log_w - v->log <= EN_NLOG && EN_LOG[v->log % EN_NLOG].off == 0u)
        EN_LOG[v->log % EN_NLOG].off = en_now_ms ? en_now_ms : 1u;
}
/* a string stopped: the loops' gains down (t s to 1/e), the tone darker */
static void damp(gv_t *v, float t)
{
    float k = fm_expf(-v->len / (t * EN_SR));
    v->g = fm_minf(v->g, k);
    v->g2 = fm_minf(v->g2, k);
    v->c *= 0.75f;
    if (!v->damped)
        log_off(v);
    v->damped = 1;
    v->gate = 0;
    v->held = 0;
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
static float ring_s(int note)                    /* seconds to -60 dB */
{
    return fm_clampf(11.0f * fm_exp2f(-((float)(note - capo) - 40.0f) * (1.0f / 24.0f)), 2.6f, 12.0f);
}
/* a voice's lines for a pitch: lengths, losses, gains */
static float string_set(gv_t *v, int note, int str, int harm, int thumb)
{
    float f0 = mtof((float)note), t60 = ring_s(note) * (harm ? 1.3f : 1.0f), pd, hg, len;
    float kl = (str <= 2 ? 6.5f : 8.5f) * (1.5f - 0.9f * pf(P_TONE)) * (harm ? 0.4f : 1.0f) * (thumb ? 1.4f : 1.0f);
    float pd2, hg2;
    loss(f0, kl, &v->c, &hg, &pd);
    loss(f0, kl * 2.2f, &v->c2, &hg2, &pd2);
    len = fm_clampf(EN_SR / f0 - pd - STIFF_D, 4.0f, (float)(DL - 4));
    v->g = fm_expf(-6.9078f / (t60 * 0.8f * f0)) / hg;
    v->g2 = fm_expf(-6.9078f / (t60 * 1.6f * f0)) / hg2;
    v->r2 = fm_clampf((EN_SR / f0 * (1.0f - 0.00035f - 0.0002f * (float)(note % 3)) - pd2) / len, 0.5f, 2.0f);
    return len;
}
static void voice_log(gv_t *v, float vel)
{
    volatile en_logn_t *l = &EN_LOG[en_log_w % EN_NLOG];
    l->on = en_now_ms ? en_now_ms : 1u;
    l->off = 0u;
    l->tau = (uint16_t)fm_minf(ring_s(v->note) * (1000.0f / 6.9078f), 60000.0f);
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

/* a note on string str (6: the keys), sounding pitch note */
static void pluck(int str, int note, int fret, float vel, int32_t gate, int part, int flags)
{
    gv_t *v = 0;
    int i, held = (flags & F_HELD) != 0, harm = (flags & F_HARM) != 0;
    float len, lo = 1e9f;
    if (str < 6 && (flags & (F_SLIDE | F_SLUR))) {   /* the same string, the finger moving: no new pluck */
        gv_t *best = 0;
        for (i = 0; i < NV; i++)
            if (gv[i].on && !gv[i].player && gv[i].str == str && !gv[i].harm && (!best || gv[i].age > best->age))
                best = &gv[i];
        if (best && best->lvl > 0.01f) {
            if (!best->damped)
                log_off(best);
            best->len_t = string_set(best, note, str, 0, 0);
            best->glide = (best->len_t - best->len) / ((flags & F_SLIDE ? 0.07f : 0.004f) * EN_SR);
            best->damped = 0;
            best->held = (uint8_t)held;
            best->gate = gate;
            best->note = (uint8_t)note;
            best->fret = (uint8_t)fret;
            best->part = (uint8_t)part;
            best->vamt = 0.0f;
            best->age = gv_clock++;
            if (flags & F_SLUR)                  /* a hammer-on or pull-off: a little new energy */
                best->amp *= 1.06f;
            voice_log(best, vel);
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
    v->note = (uint8_t)note;
    len = string_set(v, note, str, harm, (flags & F_THUMB) != 0);
    v->len = v->len_t = len;
    v->glide = 0.0f;
    v->lp = v->lp2 = v->ax = v->ay = 0.0f;
    /* the pluck: where along the string, the fingertip's rounding, a touch of nail */
    {
        float tone = pf(P_TONE), beta, cs, nz, s = 0.0f, mean = 0.0f, pk = 0.0f, amp;
        int n = (int)(len + STIFF_D) + 2, k;
        uint16_t w = v->w;
        float *d = gdl[v - gv], *d2 = gd2[v - gv];
        beta = (flags & F_THUMB ? 0.2f : 0.17f) - 0.06f * tone + 0.02f * frand();
        cs = onepole((1900.0f + 5200.0f * tone + 4600.0f * vel) * (flags & F_THUMB ? 0.55f : flags & F_SOFT ? 0.8f : 1.0f));
        nz = (0.03f + 0.10f * tone) * vel * (flags & F_THUMB ? 0.35f : 1.0f);
        if (n > DL - 2)
            n = DL - 2;
        for (k = 0; k < n; k++) {
            float x = ((float)k + 0.5f) / (float)n, tri;
            if (harm)                            /* touched at a node: the string's one mode, a little of the next */
                tri = fm_sinf(FM_TWO_PI * x) + 0.14f * fm_sinf(2.0f * FM_TWO_PI * x) + 0.05f * fm_sinf(3.0f * FM_TWO_PI * x);
            else
                tri = (x < beta ? x / beta : (1.0f - x) / (1.0f - beta)) + nz * noise();
            s += (tri - s) * (harm ? 1.0f : cs);
            d[(uint16_t)(w - n + k) & (DL - 1)] = s;
            mean += s;
        }
        mean /= (float)n;
        for (k = 0; k < n; k++) {
            uint16_t q_ = (uint16_t)(w - n + k) & (DL - 1);
            d[q_] -= mean;
            d2[q_] = d[q_];
            pk = fm_maxf(pk, fm_fabsf(d[q_]));
        }
        amp = (0.05f + 0.95f * fm_powf(vel, 1.5f)) / (pk > 1e-6f ? pk : 1.0f);
        amp *= harm ? 0.55f : 1.0f;
        amp *= 1.0f - 0.2f * fm_clampf(((float)(note - capo) - 64.0f) / 24.0f, 0.0f, 1.0f);
        v->amp = amp;
    }
    {                                            /* where it sits: the basses a little left, the trebles right */
        float p = fm_clampf(((float)(note - capo) - 56.0f) * (1.0f / 32.0f), -0.4f, 0.4f) + (harm ? 0.15f : 0.0f);
        v->gl = 0.62f * (1.0f - p);
        v->gr = 0.62f * (1.0f + p);
    }
    v->vph = frand();
    v->vinc = (4.4f + 1.0f * frand()) / EN_SR;
    v->vdep = (part == 0 && !harm && fret > 0) ? 0.0011f : 0.0f;
    v->vamt = 0.0f;
    v->lvl = 1.0f;
    v->gate = gate;
    v->held = (uint8_t)held;
    v->str = (uint8_t)(str < 6 ? str : 6);
    v->fret = (uint8_t)(fret < 0 ? 0 : fret);
    v->on = 1;
    v->player = (uint8_t)(str >= 6);
    v->part = (uint8_t)part;
    v->damped = 0;
    v->harm = (uint8_t)harm;
    v->age = gv_clock++;
    voice_log(v, vel);
    en_notes_played++;
}
static void key_off_player(int note)
{
    int i;
    for (i = 0; i < NV; i++)
        if (gv[i].on && gv[i].player && gv[i].note == note && gv[i].gate < 0)
            damp(&gv[i], 0.2f);
}

/* the open strings ringing in sympathy: a line each, fed by the guitar while no finger is on that string */
static float sy_d[6][DL] EN_POOL;
static float sy_len[6], sy_g[6], sy_c[6], sy_lp[6], sy_in[6];
static uint16_t sy_w[6];
static void sym_tune(void)
{
    int s, k;
    for (s = 0; s < 6; s++) {
        float f0 = mtof((float)(gopen(s) + capo)), cc, hg, pd;
        loss(f0, s <= 2 ? 150.0f : 200.0f, &cc, &hg, &pd);
        sy_len[s] = fm_clampf(EN_SR / f0 - pd, 4.0f, (float)(DL - 4));
        sy_c[s] = cc;
        sy_g[s] = fm_expf(-6.9078f / (4.5f * f0)) / hg;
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
enum { E_NOTE, E_CHORD };
typedef struct {
    int32_t wait, gate;
    float vel;
    uint16_t pcs;
    uint8_t type, note, used, role, str, fret, flags, root, ctype;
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
/* a section: a tune read into bars and notes, and how it is played */
enum { TX_PLAIN, TX_SIXTHS, TX_THIRDS, TX_LOW, TX_ROLL };
#define MAXB 16
#define MAXN 96
#define MAXS 40
typedef struct {
    uint8_t bar, on, du;                         /* its bar, tick and length; note 0: a rest */
    int8_t note;
} mn_t;
static struct {
    int nb, nn, lo;                              /* bars, notes, the lowest note */
    uint8_t ch[MAXB][2];                         /* each bar's chords (two halves, the same if one) */
    mn_t n[MAXN];
} sec;
static struct {
    int idiom, rsize, meter, tbar;               /* beats a bar, ticks a bar */
    float spt;                                   /* samples a tick (at the piece's tempo) */
    const tune_t *a, *b, *vamp[2];
    uint8_t seq[MAXS], tx[MAXS];                 /* the sections: 'I' 'V' 'H' 'T' 'E', the texture of each */
    int nseq, is, ib, bar;                       /* the section and the bar in it; the bar of the piece */
    int verse, ended;
    int fillmask, waltz2;
    float drift;
    int hand;                                    /* about where the left hand is (a fret) */
    int icount;
} pc;

static uint16_t rot(uint16_t iv, int r)          /* intervals on a root: pitch classes */
{
    uint32_t m = (uint32_t)iv << ((r % 12 + 12) % 12);
    return (uint16_t)((m | m >> 12) & 0xFFFu);
}
static uint16_t ch_pcs(int c) { return rot(CH[c].iv, TUN[tun].key + CH[c].root); }
/* the tune's notes over a chord: the key's scale, with the chord's altered note in and the one it alters out */
static uint16_t ch_scale(int c)
{
    uint16_t sc = 0xAB5u;
    if (CH[c].in >= 0)
        sc = (uint16_t)((sc | 1u << CH[c].in) & ~(1u << CH[c].out));
    return rot(sc, TUN[tun].key);
}

static int parse_chord(const char **s)
{
    const char *p = *s;
    char t[6];
    int n = 0, i;
    while (*p == ' ')
        p++;
    while (*p && *p != ' ' && *p != '|') {
        if (n < 5)
            t[n++] = *p;
        p++;
    }
    t[n] = 0;
    *s = p;
    for (i = 0; i < C_N; i++) {
        int k = 0;
        while (CH[i].tok[k] && CH[i].tok[k] == t[k])
            k++;
        if (!CH[i].tok[k] && !t[k])
            return i;
    }
    return -1;
}
/* a tune read: 0 if it is well made (every bar full, every token known), else what is wrong */
static int read_tune(const tune_t *t, int tbar)
{
    static const int8_t DEG[7] = {0, 2, 4, 5, 7, 9, 11};
    const char *s = t->ch;
    int b = 0, tick = 0, bad = 0;
    sec.nn = 0;
    sec.lo = 127;
    while (*s && b < MAXB) {
        int c = parse_chord(&s), c2;
        bad |= c < 0;
        c2 = c;
        while (*s == ' ')
            s++;
        if (*s && *s != '|')
            c2 = parse_chord(&s), bad |= c2 < 0;
        sec.ch[b][0] = (uint8_t)(c < 0 ? 0 : c);
        sec.ch[b][1] = (uint8_t)(c2 < 0 ? 0 : c2);
        b++;
        while (*s == ' ')
            s++;
        if (*s == '|')
            s++;
        else if (*s)
            bad |= 2;
    }
    sec.nb = b;
    b = 0;
    for (s = t->mel; *s; s++) {
        int acc = 0, d, du, note = 0;
        if (*s == ' ')
            continue;
        if (*s == '|') {
            bad |= tick != tbar ? 4 : 0;
            tick = 0;
            b++;
            continue;
        }
        if (*s == '#' || *s == 'b')
            acc = *s++ == '#' ? 1 : -1;
        if (*s == 'r')
            s++;
        else {
            d = *s++ - '1';
            if (d < 0 || d > 6)
                return bad | 8;
            note = TUN[tun].one + DEG[d] + acc;
            if (*s == ',')
                note -= 12, s++;
            else if (*s == '\'')
                note += 12, s++;
        }
        du = *s == 'h' ? 24 : *s == 'q' ? 12 : *s == 'e' ? 6 : 0;
        if (!du)
            return bad | 16;
        if (s[1] == '.')
            du += du / 2, s++;
        if (sec.nn < MAXN && b < MAXB) {
            mn_t *m = &sec.n[sec.nn++];
            m->bar = (uint8_t)b, m->on = (uint8_t)tick, m->du = (uint8_t)du, m->note = (int8_t)note;
            if (note && note < sec.lo)
                sec.lo = note;
        } else
            bad |= 32;
        tick += du;
    }
    bad |= (tick != tbar || b + 1 != sec.nb) ? 64 : 0;
    return bad;
}

/* the bar's time: samples from its start to a tick, the eighths leaning (Lilt), the bar slowing through (rit) */
static float bar_spt, bar_rit;
static int32_t at_tick(float t)
{
    float b = fm_floorf(t * (1.0f / 12.0f)) * 12.0f, u = t - b, s = 2.0f * pf(P_LILT);
    t = b + (u < 6.0f ? u * (6.0f + s) * (1.0f / 6.0f) : 6.0f + s + (u - 6.0f) * (6.0f - s) * (1.0f / 6.0f));
    return (int32_t)((t + bar_rit * t * t / (2.0f * (float)pc.tbar)) * bar_spt);
}
static int32_t hum(float ms) { return (int32_t)((frand() * 2.0f - 1.0f) * ms * 44.1f); }
static int32_t ms_s(float ms) { return (int32_t)(ms * 44.1f); }

/* loudness: x 0..1 the music's level here, Dynamics how far it goes */
static float loud(float x)
{
    float d = pf(P_DYN), lo = 0.28f + 0.1f * (1.0f - d), hi = lo + 0.15f + 0.45f * d;
    return fm_clampf(lo + (hi - lo) * x, 0.05f, 1.0f) * (0.95f + 0.1f * frand());
}

/* the bar as planned: each note on its string and fret, from a tick to a tick, so nothing asks for the same string
 * twice or a stretch wider than a hand */
typedef struct {
    int16_t t0, t1;
    int8_t str, fret;
    uint8_t role, node;
} pn_t;
static pn_t pl[80];
static int npl;

static int fits(int t0, int t1, int str, int fret, int node)
{
    int i;
    for (i = 0; i < npl; i++) {
        const pn_t *q_ = &pl[i];
        if (q_->t1 <= t0 || q_->t0 >= t1)
            continue;
        if (q_->str == str)
            return 0;
        if (fret > 0 && q_->fret > 0 && !(node && q_->node)) {
            int hi = fret > q_->fret ? fret : q_->fret;
            if (iabs(fret - q_->fret) > (hi >= 7 ? 4 : 3))
                return 0;
        }
    }
    return 1;
}
/* a note played: planned, and sent to the string. len ticks; extra samples; node: a harmonic touched there */
static void put(int t, int len, int str, int fret, int pitch, int role, float vel, int32_t extra, int flags)
{
    int32_t a = at_tick((float)t), g = at_tick((float)(t + len)) - a;
    ev_t *e;
    if (npl < (int)NA(pl)) {
        pn_t *q_ = &pl[npl++];
        q_->t0 = (int16_t)t, q_->t1 = (int16_t)(t + len), q_->str = (int8_t)str, q_->fret = (int8_t)fret;
        q_->role = (uint8_t)role, q_->node = (flags & F_HARM) != 0;
    }
#ifdef EN_HOST
    if (en_dbg_note)
        en_dbg_note(cur_bar, t, pitch + capo, vel, role, len, str, fret);
#endif
    if (!(e = sched(E_NOTE, a + extra)))
        return;
    e->note = (uint8_t)(pitch + capo);
    e->vel = vel;
    e->gate = (flags & F_HELD) ? 0 : g < 900 ? 900 : g;
    e->role = (uint8_t)role;
    e->str = (uint8_t)str;
    e->fret = (uint8_t)fret;
    e->flags = (uint8_t)flags;
}
static int ring_f(int fret) { return fret == 0 && par[P_RING] >= 25 ? F_HELD : 0; }   /* open strings ring on */

static int half_of(int t) { return t >= 24 && pc.meter == 4; }
static int ch_of(int t) { return sec.ch[pc.ib][half_of(t)]; }

static int mel_str(int n)                        /* where the tune's note is played: the highest string that has it */
{
    int s;
    for (s = 5; s > 0 && n < gopen(s); s--)
        ;
    return s;
}
/* the tune at a tick: its note (0: none) */
static struct {
    int n, on[16], du[16], note[16], str[16];
} tb;
static int mel_now(int t, int *str)
{
    int i;
    for (i = 0; i < tb.n; i++)
        if (tb.note[i] && tb.on[i] <= t && tb.on[i] + tb.du[i] > t) {
            *str = tb.str[i];
            return tb.note[i];
        }
    *str = 6;
    return 0;
}

/* the note under the tune: a sixth or a third below (pref), on a lower string in the hand's reach; the chord's own
 * notes where the tune leans, the scale's in passing */
static int harmony(int t, int len, int n, int str, int pref, int lean, int *hs)
{
    static const uint8_t ORD[2][8] = {{9, 8, 4, 3, 5, 7, 12, 0}, {4, 3, 9, 8, 5, 7, 12, 0}};
    int c = ch_of(t), k, s;
    uint16_t m = ch_pcs(c), sc = ch_scale(c);
    if (!lean && !(m >> (n % 12) & 1u))
        m = sc;                                  /* a passing note: its partner passes too */
    for (k = 0; ORD[pref][k]; k++) {
        int p = n - ORD[pref][k];
        if (m == sc && k >= 4)
            break;
        if (p < 50 || !(m >> (p % 12) & 1u))
            continue;
        for (s = str - 1; s >= 2; s--) {
            int f = p - gopen(s);
            int mf = n - gopen(str), hi = f > mf ? f : mf;
            if (f > 0 && mf > 0 && iabs(f - mf) > (hi >= 7 ? 4 : 3))
                continue;
            if (f >= 0 && f <= 14 && fits(t, t + len, s, f, 0)) {
                *hs = s;
                return p;
            }
        }
    }
    return 0;
}

/* harmonics: the open strings touched at the twelfth, seventh or fifth fret, rolled upward. The strings that fit the
 * chord; 0 if this tuning has none for it */
static int chime_node(int c, int *mask)
{
    int fam = TUN[tun].fam;
    if (c == C_I || c == C_IM) {
        *mask = 0x38;
        return 12;
    }
    if (c == C_V7 && fam == 0 && tun == TU_TARO) {
        *mask = 0x38;
        return 7;
    }
    if (c == C_V7 && fam == 1) {
        *mask = tun == TU_CWAH ? 0x38 : 0x18;
        return 12;
    }
    return 0;
}
static int chimes(int t, int step, float x)
{
    int mask = 0, c = ch_of(t < pc.tbar ? t : pc.tbar - 1), node = chime_node(c, &mask), s, k = 0;
    if (!node)
        return 0;
    for (s = 0; s < 6; s++)
        if ((mask >> s & 1) && !fits(t + k * step, pc.tbar, s, node, 1))
            return 0;
        else
            k += mask >> s & 1;
    k = 0;
    for (s = 0; s < 6; s++)
        if (mask >> s & 1) {
            put(t + k * step, pc.tbar - t - k * step, s, node, gopen(s) + (node == 12 ? 12 : 19), R_CHIME,
                loud(x) * (0.85f + 0.08f * (float)k), ms_s(8.0f) + (step ? 0 : ms_s(38.0f * (float)k)) + hum(4.0f),
                F_HARM | F_HELD);
            k++;
        }
    return 1;
}

/* the tune's bar: the notes of the section's bar b, varied a little the second time round as a player would (a third
 * filled in by step) */
static void take_bar(int b, int tx, int vary)
{
    int i, low = tx == TX_LOW ? 12 : 0;
    tb.n = 0;
    for (i = 0; i < sec.nn && tb.n < 15; i++) {
        const mn_t *m = &sec.n[i];
        int note = m->note ? m->note - low : 0, du = m->du, on = m->on, nx, iv;
        if (m->bar != b)
            continue;
        tb.on[tb.n] = on, tb.du[tb.n] = du, tb.note[tb.n] = note;
        nx = i + 1 < sec.nn && sec.n[i + 1].note ? sec.n[i + 1].note - low : 0;
        iv = nx - note;
        if (vary && note && nx && (du == 12 || du == 18 || du == 24) && (iabs(iv) == 3 || iabs(iv) == 4) &&
            trand() < 0.4f) {
            uint16_t sc = ch_scale(sec.ch[b][on + du - 6 >= 24 && pc.meter == 4]);
            int p = note + (iv > 0 ? 1 : -1);
            while (p != nx && !(sc >> (p % 12) & 1u))
                p += iv > 0 ? 1 : -1;
            if (p != nx) {
                tb.du[tb.n++] = du - 6;
                tb.on[tb.n] = on + du - 6, tb.du[tb.n] = 6, tb.note[tb.n] = p;
            }
        }
        tb.n++;
    }
    for (i = 0; i < tb.n; i++)
        tb.str[i] = tb.note[i] ? mel_str(tb.note[i]) : 6;
}

/* the thumb: the grip that lies under what the fingers play. Only the beats in [from, to) */
static const grip_t *grip_pick(int t, int beats, int c)
{
    const grip_t *g = TUN[tun].fam ? GRIP_C : GRIP_G, *best = 0;
    int n = TUN[tun].fam ? NA(GRIP_C) : NA(GRIP_G), i, k, o = 0;
    float bs = -99.0f;
    for (i = 0; i < n; i++) {
        float s = -0.5f * (float)o;
        if (g[i].ch != c)
            continue;
        for (k = 0; k < beats; k++)
            if (g[i].b[k][0] < 6 && fits(t + k * TPB, t + k * TPB + TPB, g[i].b[k][0], g[i].b[k][1], 0))
                s += k == 0 ? 6.0f : 1.0f;
        if (g[i].b[1][0] > 5)                    /* (a pedal: when nothing else lies under the hand) */
            s -= 3.0f;
        if (g[i].b[0][1] > 0)
            s -= 0.06f * (float)iabs(g[i].b[0][1] - pc.hand);
        if (s > bs)
            bs = s, best = &g[i];
        o++;
    }
    return best;
}
static int thumb(int t, int len, const grip_t *g, int beat, float vel)
{
    const uint8_t *b = g->b[beat];
    int l = len, k, n = TUN[tun].fam ? NA(GRIP_C) : NA(GRIP_G);
    const grip_t *a = TUN[tun].fam ? GRIP_C : GRIP_G;
    if (b[0] > 5 || !fits(t, t + TPB, b[0], b[1], 0)) {   /* not under the hand: the chord's other grips, the nearest */
        int bd = 99;
        b = 0;
        for (k = 0; k < n; k++) {
            const uint8_t *q_ = a[k].b[beat];
            int d = q_[1] ? iabs(q_[1] - pc.hand) : 1;
            if (a[k].ch == g->ch && q_[0] < 6 && d < bd && fits(t, t + TPB, q_[0], q_[1], 0))
                bd = d, b = q_;
        }
        if (!b)
            return 0;
    }
    while (l > TPB && !fits(t, t + l, b[0], b[1], 0))
        l -= TPB;
    put(t, l, b[0], b[1], gopen(b[0]) + b[1], R_BASS, vel, hum(3.0f), F_THUMB | ring_f(b[1]));
    if (b[1] > 0)
        pc.hand = b[1];
    return 1;
}

/* an inner string, softly, between the tune and the bass: the chord's note in the hand's reach, the strings taking
 * turns */
static int inner(int t, int len, float vel, int hi)
{
    int ms, mel = mel_now(t, &ms), k, top = mel ? ms - 1 : 5, c = ch_of(t), best = -1, bf = 0, i;
    uint16_t m = ch_pcs(c);
    float bs = 1e9f;
    if (top > 4 && mel)
        top = 4;
    for (k = 2; k <= top; k++) {
        int f;
        for (f = 0; f <= 12; f++) {
            int p = gopen(k) + f, iv = mel ? mel - p : 5;
            float s;
            if (!(m >> (p % 12) & 1u) || p < 52 || iv < 3 || iv % 12 == 1 || iv % 12 == 11 ||
                !fits(t, t + len, k, f, 0))
                continue;
            s = (f ? 0.6f + 0.25f * (float)iabs(f - pc.hand) : 0.0f) + ((k + pc.icount + hi) % 2 ? 1.2f : 0.0f) +
                (k == 2 ? 1.0f : 0.0f);
            for (i = 0; i < npl; i++)            /* (not the note another string is giving) */
                if (pl[i].t0 == t && gopen(pl[i].str) + pl[i].fret == p)
                    s += 4.0f;
            if (s < bs)
                bs = s, best = k, bf = f;
        }
    }
    if (best < 0 || (hi && bs >= 4.0f))
        return 0;
    put(t, len, best, bf, gopen(best) + bf, R_INNER, vel, ms_s(6.0f) + hum(4.0f), F_SOFT | ring_f(bf));
    pc.icount++;
    return 1;
}

/* a verse's bar (or the vamp's), played */
static void play_bar(int kind, int tx, int last)
{
    int b = pc.ib, i, t, beat, waltz = pc.meter == 3, cht = -1, slow = pc.idiom == ID_HYMN, cs = 0;
    float full = pf(P_FULL), orn = pf(P_ORN), x, bv;
    int32_t lag = ms_s(9.0f);
    int c0 = sec.ch[b][0], c1 = sec.ch[b][1], pref = tx == TX_THIRDS;
    int wf = 0, wt = waltz ? 12 : 24;            /* the wahine figure, and when */
    int par2 = tx == TX_SIXTHS || tx == TX_THIRDS || slow || kind == 'T' || kind == 'I' || kind == 'E';
    const grip_t *g0, *g1 = 0;
    npl = 0;
    take_bar(b, tx, kind == 'V' && pc.verse > 1 && !slow);
    x = (kind == 'H' ? 0.68f : kind == 'V' ? 0.56f : kind == 'E' ? 0.4f : 0.48f) + 0.12f * fm_sinf(FM_PI * (float)(b % 4) / 3.0f) -
        (tx == TX_LOW ? 0.06f : 0.0f);
    /* the chimes: where a phrase ends on a rest, the tune let go for them */
    if (tb.n && kind != 'I') {
        int e = tb.n - 1, le;
        while (e > 0 && !tb.note[e])
            e--;
        le = tb.on[e] + tb.du[e];
        if (le < pc.tbar && tb.note[e] && (b == sec.nb - 1 || (kind != 'T' && (b & 3) == 3))) {
            float p = kind == 'T' ? 0.35f : kind == 'E' ? 0.0f : b == sec.nb - 1 ? 0.3f : 0.4f;
            if (trand() < p) {
                if (le >= 36 && tb.du[e] >= 24 && pc.meter == 4)   /* a held note: half of it, then the chimes */
                    tb.du[e] = 24 - tb.on[e] > 12 ? 24 - tb.on[e] : tb.du[e] - 12, le = tb.on[e] + tb.du[e];
                cht = le;
                cs = pc.tbar - le >= 24 ? 6 : 0;
            }
        }
    }
    if (cht >= 0 && !chimes(cht, cs, 0.35f))
        cht = -1;
    /* the wahine figure instead: the tonic pulled off to the open major seventh and hammered back, answering the tune
     * where it holds; the tune's note let go for it when the hand has to come down */
    if (TUN[tun].wah < 6 && cht < 0 && (c1 == C_I || c1 == C_IM) && kind != 'I' && tb.n) {
        for (wf = 1, i = 0; i < tb.n; i++)
            wf &= !(tb.note[i] && tb.on[i] >= wt);
        wf = wf && trand() < 0.12f + 0.7f * orn;
        for (i = 0; wf && i < tb.n; i++)
            if (tb.note[i] && tb.on[i] + tb.du[i] > wt && (tb.str[i] == TUN[tun].wah || tb.note[i] - gopen(tb.str[i]) > 4))
                tb.du[i] = wt - tb.on[i];
    }
    /* the tune */
    for (i = 0; i < tb.n; i++)
        if (tb.note[i]) {
            int n = tb.note[i], on = tb.on[i], du = tb.du[i], s = tb.str[i], f = n - gopen(s), fl = 0, hs = 0, h = 0;
            int lean = on % 12 == 0 && (on == 0 || du >= 12), adj, fp = 0;
            float v = loud(x) * (on == 0 ? 1.05f : on % 12 == 6 ? 0.88f : 0.97f);
            int32_t ex = lag + hum(5.0f);
            if (f > 14 || !fits(on, on + du, s, f, 0))
                continue;
            if (par2 && (du >= 12 || (full > 0.55f && !waltz)) && (kind != 'V' || slow || du >= 12))
                h = harmony(on, du, n, s, slow ? (i + b) & 1 : pref, lean || du >= 18, &hs);
            /* from the note before on the same string: hammered or pulled off (short steps) */
            if (i > 0 && tb.note[i - 1] && tb.str[i - 1] == s && tb.on[i - 1] + tb.du[i - 1] == on)
                fp = tb.note[i - 1] - gopen(s);
            else
                fp = -1;
            adj = fp >= 0 && iabs(f - fp) <= 2 && f != fp;
            if (adj && !h && on % 12 == 6 && trand() < 0.75f * orn) {
                put(on, du, s, f, n, R_MEL, v, ex, F_SLUR | ring_f(f));
                continue;
            }
            /* an ornament on the way in: a slide from two frets below (both strings of a pair), or a hammer-on from
             * the scale's note below */
            if (lean && du >= 12 && f >= 3 && trand() < (h ? 0.4f : 0.22f) * orn) {
                int hf = h ? h - gopen(hs) : 9;
                if (hf >= 3 || !h) {
                    int d = 2;
                    put(on, 1, s, f - d, n - d, R_GRACE, v * 0.95f, ex, 0), npl--;
                    if (h)
                        put(on, 1, hs, hf - d, h - d, R_GRACE, v * 0.66f, ex - ms_s(6.0f), 0), npl--;
                    fl = F_SLIDE;
                    ex += ms_s(28.0f);
                }
            } else if (lean && du >= 12 && f >= 1 && trand() < 0.35f * orn) {
                int d = f >= 2 && (ch_scale(ch_of(on)) >> ((n - 2) % 12) & 1u) ? 2 : 1;
                if (ch_scale(ch_of(on)) >> ((n - d) % 12) & 1u) {
                    put(on, 1, s, f - d, n - d, R_GRACE, v * 0.9f, ex - ms_s(10.0f), 0), npl--;
                    fl = F_SLUR;
                    ex += ms_s(62.0f);
                }
            }
            put(on, du, s, f, n, R_MEL, v, ex, fl | (du >= 12 ? ring_f(f) : 0));
            if (h)
                put(on, du, hs, h - gopen(hs), h, R_HARM, v * 0.68f,
                    fl & F_SLIDE ? ex - ms_s(6.0f) : ex - lag + hum(3.0f), (fl & F_SLIDE) | (du >= 12 ? ring_f(h - gopen(hs)) : 0));
            pc.hand = f > 0 ? f : pc.hand;
        }
    if (wf && fits(wt, pc.tbar, TUN[tun].wah, 1, 0)) {
        int w = TUN[tun].wah, nt = gopen(w) + 1;
        float v = loud(x) * 0.68f;
        put(wt, 6, w, 1, nt, R_INNER, v, ms_s(5.0f) + hum(3.0f), 0);
        put(wt + 6, 6, w, 0, nt - 1, R_INNER, v, ms_s(5.0f), F_SLUR);
        put(wt + 12, pc.tbar - wt - 12, w, 1, nt, R_INNER, v, ms_s(5.0f), F_SLUR);
    }
    /* the bass: steady, a little under the tune */
    bv = loud(x) * (tx == TX_LOW ? 0.72f : 0.82f);
    g0 = grip_pick(0, waltz ? 1 : c0 == c1 ? 4 : 2, c0);
    if (c1 != c0 && !waltz)
        g1 = grip_pick(24, 2, c1);
    if (waltz) {
        int alt = c0 == pc.waltz2 ? 2 : 0;       /* a chord held a second bar: its other bass */
        pc.waltz2 = alt ? -1 : c0;
        thumb(0, 36, g0, alt, bv);
    } else {
        thumb(0, slow ? 24 : 12, g0, 0, bv);
        thumb(24, slow ? 24 : 12, g1 ? g1 : g0, g1 ? 0 : 2, bv * 0.92f);
        /* the beats between: always in the moving ones; in the airs when there is room */
        if (!slow || full > 0.6f) {
            if (!thumb(12, 12, g0, 1, bv * 0.62f))
                inner(12, 12, bv * 0.55f, 0);
            if (!(cht >= 0 && cht <= 36) && !thumb(36, 12, g1 ? g1 : g0, g1 ? 1 : 3, bv * 0.6f))
                inner(36, 12, bv * 0.55f, 0);
        }
    }
    /* the inner strings: the waltz's two soft beats; else the eighths between, where the tune holds or rests */
    if (waltz) {
        for (beat = 1; beat < 3; beat++)
            if (full > 0.12f || beat == 1) {
                int k = inner(beat * TPB, 12, loud(x) * (beat == 1 ? 0.5f : 0.44f), 0);
                if (full > 0.35f)
                    k += inner(beat * TPB, 12, loud(x) * 0.42f, 1);
                if (!k)
                    thumb(beat * TPB, 12, g0, 1, bv * 0.5f);
            }
        if (tx == TX_ROLL && full > 0.3f)
            for (t = 18; t < 36; t += 12)
                inner(t, 6, loud(x) * 0.38f, 0);
    } else
        for (t = 6; t < pc.tbar; t += 12) {
            int near = 0, ms, bt = t / 12, held = mel_now(t, &ms);
            for (i = 0; i < tb.n; i++)
                near |= tb.note[i] && iabs(tb.on[i] - t) < 6;
            if (near || (cht >= 0 && t >= cht - 6) || (wf && t >= wt - 6))
                continue;
            if (tx == TX_ROLL ? full > 0.15f : ((pc.fillmask >> bt & 1) && full > 0.2f) || (!held && full > 0.35f))
                inner(t, slow ? 6 : 6, loud(x) * (tx == TX_ROLL ? 0.5f : 0.44f), 0);
        }
    (void)last;
}

/* the harmony as it changes, for the screen and the strings left ringing */
static void chord_ev(int t, int c)
{
    ev_t *e;
#ifdef EN_HOST
    if (en_dbg_chord)
        en_dbg_chord(cur_bar, t, (TUN[tun].key + CH[c].root + capo) % 12, c, rot(ch_pcs(c), capo), rot(ch_scale(c), capo),
                     pc.seq[pc.is]);
#endif
    if (!(e = sched(E_CHORD, at_tick((float)t) - ms_s(3.0f))))
        return;
    e->pcs = rot(ch_pcs(c), capo);
    e->root = (uint8_t)((TUN[tun].key + CH[c].root + capo) % 12);
    e->ctype = (uint8_t)c;
}

/* the last chord: rolled slowly up from the bass, then the harmonics over it */
static void last_chord(void)
{
    int s, k = 0, mask = 0x38;
    float roll = 55.0f + 40.0f * pf(P_RUBATO);
    npl = 0;
    chord_ev(0, C_I);
    for (s = 0; s < 6; s++) {
        int f = TUN[tun].fin[s];
        if (f < 0)
            continue;
        put(0, pc.tbar, s, f, gopen(s) + f, k ? s == 5 ? R_MEL : R_INNER : R_BASS, loud(0.42f) * (k ? 0.72f : 0.9f),
            ms_s(roll * (float)k) + hum(5.0f), F_HELD | (k ? 0 : F_THUMB));
        k++;
    }
    k = 0;
    for (s = 0; s < 6; s++)
        if (mask >> s & 1)
            put(pc.tbar, pc.tbar, s, 12, gopen(s) + 12, R_CHIME, loud(0.32f) * 0.9f, ms_s(230.0f * (float)k++), F_HARM | F_HELD);
}

/* ----------------------------------------------------------- planning --- */
static void tempo_set(void)
{
    int bpm = par[P_TEMPO];
    en_bpm = (uint8_t)bpm;
    pc.spt = EN_SR * 60.0f / ((float)bpm * (float)TPB);
}
static void sec_open(void)                       /* the section now read into sec */
{
    int k = pc.seq[pc.is], i, v = 0;
    read_tune(k == 'V' ? pc.a : k == 'H' ? pc.b : pc.vamp[k == 'T' && (pc.is & 2)], pc.tbar);
    for (i = 0; i <= pc.is; i++)
        v += pc.seq[i] == 'V';
    pc.verse = v;
    /* which off-beats the inner strings take, the section through */
    {
        static const uint8_t FM[4] = {0xA, 0x8, 0xC, 0xE};   /* 2& 4&; 4&; 3& 4&; 2& 3& 4& */
        pc.fillmask = FM[tirand(3) + (par[P_FULL] > 60)];
    }
    pc.waltz2 = -1;
}
static int tune_bars(const tune_t *t)
{
    const char *s;
    int n = 1;
    for (s = t->ch; *s; s++)
        n += *s == '|';
    return n;
}
static const tune_t *bank(int idiom, int b, int *n)
{
#define B(A) (*n = NA(A), A)
    switch (idiom) {
    case ID_SONG: return b ? B(SONG_B) : B(SONG_A);
    case ID_WALTZ: return b ? B(WALTZ_B) : B(WALTZ_A);
    case ID_HYMN: return b ? B(HYMN_B) : B(HYMN_A);
    default: return b ? B(SWING_B) : B(SWING_A);
    }
#undef B
}
static void plan(void)
{
    static const uint8_t TXV[6] = {TX_PLAIN, TX_SIXTHS, TX_ROLL, TX_LOW, TX_SIXTHS, TX_ROLL};
    float bar_s = pc.spt * (float)pc.tbar / EN_SR;
    int want = (int)((float)LEN_MIN[clampi(par[P_LENGTH], 0, 4)] * 60.0f * (0.9f + 0.2f * trand()) / bar_s), bars, v = 0, n = 0;
    int va = tune_bars(pc.a), vb = tune_bars(pc.b), vt = tune_bars(pc.vamp[0]), low;
    read_tune(pc.a, pc.tbar);
    low = TUN[tun].fam == 0 && sec.lo - 12 >= gopen(2) && pc.idiom != ID_HYMN;
    pc.seq[n] = 'I', pc.tx[n++] = TX_SIXTHS;
    bars = vt * 2;
    for (;;) {                                   /* verse, vamp, verse, hui, verse, vamp, ... ending on a verse */
        int t = TXV[v % 6];
        if (t == TX_LOW && !low)
            t = TX_PLAIN;
        pc.seq[n] = 'V', pc.tx[n++] = (uint8_t)t;
        v++;
        bars += va;
        if ((bars + (va + vt) / 2 >= want && v >= 2) || n >= MAXS - 5)
            break;
        if (v % 3 == 2) {
            pc.seq[n] = 'H', pc.tx[n++] = (uint8_t)(v % 2 ? TX_SIXTHS : TX_THIRDS);
            bars += vb;
        } else {
            pc.seq[n] = 'T', pc.tx[n++] = TX_SIXTHS;
            bars += vt;
        }
    }
    pc.seq[n] = 'T', pc.tx[n++] = TX_SIXTHS;     /* the close: the vamp twice, slowing, and the last chord */
    pc.seq[n] = 'E', pc.tx[n++] = TX_SIXTHS;
    bars += vt * 2 + 2;
    pc.nseq = n;
    en_nverse = (uint8_t)v;
    en_track_len_ms = (uint32_t)((float)bars * bar_s * 1000.0f + 6000.0f);
}

static void new_piece(void)
{
    uint32_t seed;
    const style_t *s = sty(style_i);
    int n;
    static uint8_t bag_a[ID_N], bag_b[ID_N];     /* the last tunes: not the same one twice running */
    en_track_no++;
    seed = en_track_rand(en_seed_base, en_track_no);
    en_track_seed = seed;
    trng = seed ^ ((uint32_t)style_i * 0x9E3779B1u) ^ 0x5bd1e995u;   /* each preset its own piece from the same seed */
    if (!trng)
        trng = 1u;
    __builtin_memset(&pc, 0, sizeof pc);
    pc.idiom = s->idiom;
    pc.rsize = s->room;
    tun = s->tun;
    capo = s->capo && trand() < 0.5f ? s->capo : 0;
    pc.meter = pc.idiom == ID_WALTZ ? 3 : 4;
    pc.tbar = pc.meter * TPB;
    {
        const tune_t *t = bank(pc.idiom, 0, &n);
        int k = tirand(n);
        if (k == bag_a[pc.idiom] - 1)
            k = (k + 1) % n;
        bag_a[pc.idiom] = (uint8_t)(k + 1);
        pc.a = &t[k];
        t = bank(pc.idiom, 1, &n);
        k = tirand(n);
        if (k == bag_b[pc.idiom] - 1)
            k = (k + 1) % n;
        bag_b[pc.idiom] = (uint8_t)(k + 1);
        pc.b = &t[k];
    }
    if (pc.meter == 3) {
        n = tirand(NA(VAMP3));
        pc.vamp[0] = &VAMP3[n];
        pc.vamp[1] = &VAMP3[(n + 1) % NA(VAMP3)];
    } else if (pc.idiom == ID_SWING) {
        n = tirand(3);
        pc.vamp[0] = &VAMP4[4 + n];
        pc.vamp[1] = &VAMP4[4 + (n + 1) % 3];
    } else {
        n = tirand(4);
        pc.vamp[0] = &VAMP4[n];
        pc.vamp[1] = &VAMP4[(n + 1) % 4];
    }
    tempo_set();
    plan();
    en_key = (uint8_t)((TUN[tun].key + capo) % 12);
    en_tuning = (uint8_t)tun;
    en_capo = (uint8_t)capo;
    en_idiom = (uint8_t)pc.idiom;
    en_meter = (uint8_t)pc.meter;
    pc.is = pc.ib = pc.bar = 0;
    sec_open();
    cur_bar = 0;
    en_track_ms = 0;
    pstart = en_now_ms;
    en_phase = PH_INTRO;
    en_section = 'I';
    en_verse = 0;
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
    static const float BREATH[4] = {0.0f, 0.02f, 0.01f, -0.03f};
    int k = pc.seq[pc.is], c;
    float r = pf(P_RUBATO);
    if (pc.ended) {                              /* the last chord played: let it ring */
        en_phase = PH_END;
        ring_left = (int)(EN_SR * (4.0f + 3.0f * (float)pc.rsize * 0.01f));
        return;
    }
    cur_bar = pc.bar;
    if (pc.bar % 8 == 0)                         /* the tempo wanders a little */
        pc.drift = r * 0.015f * (trand() * 2.0f - 1.0f);
    en_section = (uint8_t)k;
    en_verse = (uint8_t)pc.verse;
    en_phase = (uint8_t)(k == 'I' ? PH_INTRO : k == 'E' ? PH_END : PH_BODY);
    if (pc.ib >= sec.nb) {                       /* the last chord */
        bar_spt = pc.spt * 1.2f;
        bar_rit = 0.0f;
        last_chord();
        pc.ended = 1;
        bar_left += (float)at_tick((float)pc.tbar * 2.0f);
        pc.bar++;
        return;
    }
    bar_spt = pc.spt / (1.0f + r * BREATH[(pc.ib * (sec.nb >= 8 ? 1 : 2)) & 3] + pc.drift);
    bar_rit = pc.ib == sec.nb - 1 && k != 'I' ? 0.06f * r : 0.0f;
    if (k == 'E') {                              /* slowing home */
        bar_spt *= 1.0f + (0.04f + 0.1f * r) * (float)(pc.ib + 1) / (float)sec.nb;
        bar_rit = 0.05f + 0.25f * r * (float)(pc.ib + 1) / (float)sec.nb;
    }
    c = sec.ch[pc.ib][0];
    chord_ev(0, c);
    if (pc.meter == 4 && sec.ch[pc.ib][1] != c)
        chord_ev(24, sec.ch[pc.ib][1]);
    play_bar(k, pc.tx[pc.is], 0);
    bar_left += (float)at_tick((float)pc.tbar);
    pc.bar++;
    if (++pc.ib >= sec.nb && k != 'E') {
        pc.ib = 0;
        pc.is++;
        if (en_repeat_on && pc.is >= pc.nseq - 1)   /* repeat: back to the first verse, no close */
            pc.is = 1;
        sec_open();
    }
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
                fade_rate = 1.0f / (1.5f * EN_SR);
            }
            break;
        case Q_REPEAT: en_repeat_on = (uint8_t)(a != 0); break;
        case Q_TRACK_SEED_HI: en_seed_base = (en_seed_base & 0xFFFFu) | ub << 16; break;
        case Q_TRACK_SEED_LO: en_seed_base = (en_seed_base & 0xFFFF0000u) | ub; break;
        case Q_TRACK_NO:
            en_track_no = (uint32_t)a << 16 | ub;
            quiet();
            new_piece();
            bar_left = EN_SR * 0.5f;
            break;
        case Q_NOTE:
            if (b > 0)
                pluck(6, a, 0, (float)b * (1.0f / 127.0f), -1, 3, 0);
            else
                key_off_player(a);
            break;
        case Q_PANIC: quiet(); break;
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
static float pr_l, pr_r;                         /* the bridge's bite: the highs lifted */

static float mix_g(int p) { return par[p] <= 0 ? 0.0f : fm_db2lin((float)(par[p] - EN_MIX_0DB)); }

static void body_set(void)
{
    static const float F[4] = {104.0f, 196.0f, 415.0f, 3100.0f}, Q[4] = {5.0f, 7.0f, 5.0f, 1.2f};
    float sp = pf(P_BODY), G[4];
    int i;
    G[0] = 0.75f - 0.3f * sp;                    /* koa: the air and the low top; spruce: the higher modes */
    G[1] = 0.6f;
    G[2] = 0.4f + 0.2f * sp;
    G[3] = 0.4f + 0.6f * sp;
    for (i = 0; i < 4; i++) {
        float w = FM_TWO_PI * F[i] / EN_SR, al = fm_sinf(w) / (2.0f * Q[i]), a0 = 1.0f + al;
        bq[i].b0 = al / a0;
        bq[i].a1 = -2.0f * fm_cosf(w) / a0;
        bq[i].a2 = (1.0f - al) / a0;
        bq[i].g = G[i];
    }
    body_v = par[P_BODY];
}

/* what is outside: surf (noise under a slow swell), crickets (soft pulsed tones), light rain on leaves (a soft steady
 * hush, no drops) */
static struct {
    float g, lp1l, lp1r, lp2l, lp2r, hpl, hpr;   /* the level now; the noise's filters */
    float ph[2], per[2], amp[2], drift;          /* the waves: where in each, how long, how big */
    int kind;
} am;
static struct {
    float ph, inc, cyc, per, pan, env, on, on_t;
    int left;
} ck[3];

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
            gdl[i][k] = gd2[i][k] = 0.0f;
    }
    __builtin_memset(&am, 0, sizeof am);
    am.per[0] = 11.0f, am.per[1] = 14.0f, am.ph[1] = 0.45f, am.amp[0] = 0.8f, am.amp[1] = 0.6f;
    for (i = 0; i < 3; i++) {
        ck[i].ph = 0.0f;
        ck[i].inc = (3950.0f + 310.0f * (float)i) / EN_SR;
        ck[i].per = 0.62f + 0.13f * (float)i;
        ck[i].cyc = 0.3f * (float)i;
        ck[i].pan = i == 0 ? -0.6f : i == 1 ? 0.7f : 0.1f;
        ck[i].env = ck[i].on = 0.0f;
        ck[i].on_t = i == 0;
        ck[i].left = (int)(EN_SR * (6.0f + 4.0f * (float)i));
    }
    room_gs = 1.0f;
    pr_l = pr_r = 0.0f;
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

/* the strings: each voice's two lines, its part's level ramped across the block; the open strings in sympathy; the
 * body */
static void render_strings(uint32_t n)
{
    int i, p, s;
    uint32_t j;
    static const float TRIM[ID_N] = {1.03f, 0.96f, 1.08f, 0.88f};   /* each kind's level */
    const float lv = 0.30f, trim = TRIM[pc.idiom % ID_N];
    float g1[4], tg[4], a = fm_minf((float)n / (0.03f * EN_SR), 1.0f), pk[4] = {0, 0, 0, 0};
    int voices = 0, busy[6] = {0, 0, 0, 0, 0, 0};
    float ring = pf(P_RING);
    tg[0] = mix_g(P_MEL), tg[1] = mix_g(P_BASS), tg[2] = mix_g(P_CHIME), tg[3] = 1.0f;
    for (p = 0; p < 4; p++) {
        g1[p] = part_gs[p] + (tg[p] - part_gs[p]) * a;
        if (tg[p] == 0.0f && g1[p] < 1e-3f)
            g1[p] = 0.0f;
    }
    for (i = 0; i < NV; i++) {
        gv_t *v = &gv[i];
        float *d = gdl[i], *d2 = gd2[i], L0, L1, dL, Lc, lp, lp2, c, g, c2, g2, r2, am_, gl, gr, dgl, dgr, m = 0.0f, ph, ax, ay;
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
        if (v->vdep > 0.0f && v->gate != 0)
            v->vamt = fm_minf(v->vamt + (float)n * (1.0f / (0.5f * EN_SR)), 1.0f);
        L1 = v->len * (1.0f + v->vdep * v->vamt * fm_sin_turns(v->vph));
        dL = (L1 - L0) / (float)n;
        Lc = L0;
        w = v->w;
        lp = v->lp, lp2 = v->lp2, c = v->c, g = v->g, c2 = v->c2, g2 = v->g2, r2 = v->r2, ax = v->ax, ay = v->ay;
        am_ = v->amp * lv * (v->player ? 1.0f : trim);
        gl = v->gl * am_ * part_gs[v->part];
        gr = v->gr * am_ * part_gs[v->part];
        dgl = (v->gl * am_ * g1[v->part] - gl) / (float)n;
        dgr = (v->gr * am_ * g1[v->part] - gr) / (float)n;
        for (j = 0; j < n; j++) {
            float rp = (float)w - Lc + (float)DL, fr, y, y2, o;
            int32_t ip = (int32_t)rp;
            float xm, x0, x1, x2, t1, t2;
            fr = rp - (float)ip;                 /* (cubic Lagrange: linear would dull the highs at every pass) */
            xm = d[(ip - 1) & (DL - 1)], x0 = d[ip & (DL - 1)], x1 = d[(ip + 1) & (DL - 1)], x2 = d[(ip + 2) & (DL - 1)];
            t1 = fr - 1.0f, t2 = fr - 2.0f;
            y = (fr + 1.0f) * (t1 * t2 * 0.5f * x0 - fr * t2 * 0.5f * x1 + fr * t1 * (1.0f / 6.0f) * x2) -
                fr * t1 * t2 * (1.0f / 6.0f) * xm;
            o = STIFF * y + ax - STIFF * ay;     /* the stiffness */
            ax = y, ay = o;
            lp += (o - lp) * c;
            d[w] = lp * g;
            rp = (float)w - Lc * r2 + (float)DL; /* the other plane: linear, it is dull anyway */
            ip = (int32_t)rp;
            fr = rp - (float)ip;
            y2 = d2[ip & (DL - 1)];
            y2 += (d2[(ip + 1) & (DL - 1)] - y2) * fr;
            lp2 += (y2 - lp2) * c2;
            d2[w] = lp2 * g2;
            w = (uint16_t)((w + 1u) & (DL - 1u));
            y = y * 0.72f + y2 * 0.34f;
            bufl[j] += y * gl;
            bufr[j] += y * gr;
            m = fm_maxf(m, fm_fabsf(y));
            gl += dgl, gr += dgr;
            Lc += dL;
        }
        v->w = w;
        v->lp = fm_flush(lp), v->lp2 = fm_flush(lp2);
        v->ax = fm_flush(ax), v->ay = fm_flush(ay);
        v->lvl = m * v->amp;
        pk[v->part] = fm_maxf(pk[v->part], m * v->amp * g1[v->part]);
        if (v->gate > 0) {                       /* the note's time: let go, stopped by the finger */
            v->gate -= (int32_t)n;
            if (v->gate <= 0)
                damp(v, v->fret > 0 || v->harm ? 0.05f + 0.16f * ring : 0.12f + 0.5f * ring);
        }
        if (v->lvl < 6e-5f) {                    /* (-84 dB: gone) */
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
    for (j = 0; j < n; j++)                      /* (the buffers are empty before the strings) */
        bufm[j] = bufl[j] + bufr[j];
    /* the open strings in sympathy, where no finger is (one stopped and quiet costs nothing) */
    for (s = 0; s < 6; s++) {
        float *d = sy_d[s], L = sy_len[s], lp = sy_lp[s], c = sy_c[s], g = sy_g[s], k = busy[s] ? 0.0f : 0.0032f, acc = 0.0f;
        uint16_t w = sy_w[s];
        if (busy[s] && sy_in[s] < 0.0f)
            continue;
        if (busy[s])                             /* fretted or plucked: its sympathy stopped */
            g *= 0.995f;
        else if (!en_playing && voices == 0)     /* resting: the palm on all of them */
            g *= 0.95f;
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
            bufl[j] += y * (0.2f + 0.05f * (float)(5 - s));
            bufr[j] += y * (0.2f + 0.05f * (float)s);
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
        pr_l += (bufl[j] - pr_l) * 0.12f;        /* (about 900 Hz) */
        pr_r += (bufr[j] - pr_r) * 0.12f;
        bufl[j] += y + (bufl[j] - pr_l) * 0.8f;
        bufr[j] += y + (bufr[j] - pr_r) * 0.8f;
    }
    pr_l = fm_flush(pr_l);
    pr_r = fm_flush(pr_r);
}

/* the porch: the room round the guitar (its level the mix's Porch) */
static void render_room(uint32_t n)
{
    uint32_t j;
    float rs = (float)pc.rsize * 0.01f, g = 0.62f + 0.28f * rs, damp_ = 0.4f, send = 0.4f;
    float tg = mix_g(P_PORCH), r1 = room_gs + (tg - room_gs) * fm_minf((float)n / (0.03f * EN_SR), 1.0f);
    float wet0 = (0.16f + 0.4f * rs) * room_gs, dw, wet = wet0;
    if (tg == 0.0f && r1 < 1e-3f)
        r1 = 0.0f;
    dw = ((0.16f + 0.4f * rs) * r1 - wet0) / (float)n;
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

/* outside, past the rail: at Outdoors' level, under the mix's Porch; quiet when the player rests */
static void render_out(uint32_t n)
{
    uint32_t j;
    float o = pf(P_OUT), tg = en_playing ? o * (0.4f + 0.6f * o) * mix_g(P_PORCH) : 0.0f, dt = (float)n / EN_SR;
    float g0 = am.g, g1, dg, sw = 0.0f, cl, ch_, k;
    int i, kind = sty(style_i)->amb;
    if (kind != am.kind) {                       /* a new preset: the old sound fades first */
        tg = 0.0f;
        if (am.g < 1e-4f)
            am.kind = kind;
    }
    g1 = g0 + (tg - g0) * fm_minf(dt / (en_playing ? 0.6f : 0.35f), 1.0f);
    if (tg == 0.0f && g1 < 2e-5f)
        g1 = 0.0f;
    am.g = g1;
    if (g0 == 0.0f && g1 == 0.0f) {
        en_swell = 0.0f;
        return;
    }
    dg = (g1 - g0) / (float)n;
    if (am.kind == AM_CRICKET) {
        for (i = 0; i < 3; i++) {
            float e0 = ck[i].env, e1, cy, de, ph = ck[i].ph, inc = ck[i].inc, pan = ck[i].pan, g = g0;
            ck[i].left -= (int)n;
            if (ck[i].left <= 0) {               /* sings a while, then not */
                ck[i].on_t = ck[i].on_t > 0.0f ? 0.0f : 0.6f + 0.4f * frand();
                ck[i].left = (int)(EN_SR * (ck[i].on_t > 0.0f ? 9.0f + 14.0f * frand() : 5.0f + 9.0f * frand()));
            }
            ck[i].on += (ck[i].on_t - ck[i].on) * fm_minf(dt / 1.8f, 1.0f);
            ck[i].cyc += dt;
            if (ck[i].cyc >= ck[i].per)
                ck[i].cyc -= ck[i].per;
            cy = ck[i].cyc * (1.0f / 0.045f);    /* four soft pulses, 45 ms apart, then a rest */
            e1 = cy < 4.0f ? fm_sinf(FM_PI * (cy - fm_floorf(cy))) : 0.0f;
            e1 *= e1 * ck[i].on * 0.02f;
            de = (e1 - e0) / (float)n;
            for (j = 0; j < n; j++) {
                float y = fm_sin_turns(ph) * e0 * g;
                ph += inc;
                ph -= ph >= 1.0f ? 1.0f : 0.0f;
                bufl[j] += y * (1.0f - pan);
                bufr[j] += y * (1.0f + pan);
                e0 += de;
                g += dg;
            }
            ck[i].ph = ph;
            ck[i].env = e1;
        }
        en_swell = 0.0f;
        return;
    }
    if (am.kind == AM_SURF) {                    /* two waves always on their way: a slow rise, a longer fall */
        for (i = 0; i < 2; i++) {
            float u;
            am.ph[i] += dt / am.per[i];
            if (am.ph[i] >= 1.0f) {
                am.ph[i] -= 1.0f;
                am.per[i] = 9.0f + 7.0f * frand();
                am.amp[i] = 0.45f + 0.55f * frand();
            }
            u = am.ph[i];
            u = u < 0.36f ? fm_sinf(FM_PI * 0.5f * u / 0.36f) : fm_cosf(FM_PI * 0.5f * (u - 0.36f) / 0.64f);
            sw += u * u * am.amp[i] * 0.7f;
        }
        cl = onepole(260.0f + 1100.0f * sw);
        ch_ = onepole(110.0f);
        k = 0.05f + 0.22f * sw;
    } else {                                     /* light rain: steady, its weight drifting */
        am.drift += dt * 0.04f;
        am.drift -= am.drift >= 1.0f ? 1.0f : 0.0f;
        sw = 0.6f + 0.25f * fm_sin_turns(am.drift) + 0.15f * fm_sin_turns(am.drift * 3.0f);
        cl = onepole(1700.0f + 900.0f * sw);
        ch_ = onepole(420.0f);
        k = 0.05f + 0.045f * sw;
    }
    en_swell = fm_minf(sw, 1.0f);
    am.amp[0] = fm_maxf(am.amp[0], 0.1f);
    {
        static float ks;
        float kd, g = g0;
        kd = (k - ks) / (float)n;
        for (j = 0; j < n; j++) {
            float l = noise(), r = noise();
            am.lp1l += (l - am.lp1l) * cl, am.lp2l += (am.lp1l - am.lp2l) * cl;
            am.lp1r += (r - am.lp1r) * cl, am.lp2r += (am.lp1r - am.lp2r) * cl;
            am.hpl += (am.lp2l - am.hpl) * ch_;
            am.hpr += (am.lp2r - am.hpr) * ch_;
            bufl[j] += (am.lp2l - am.hpl) * ks * g;
            bufr[j] += (am.lp2r - am.hpr) * ks * g;
            ks += kd;
            g += dg;
        }
        ks = k;
    }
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

/* the harmony changes: open strings left ringing that do not belong to the new chord are stopped by the palm */
static void shape_change(const ev_t *e)
{
    int i;
    float ring = pf(P_RING);
    for (i = 0; i < NV; i++) {
        gv_t *v = &gv[i];
        if (!v->on || v->player || v->damped || v->str > 5 || v->gate > 0)
            continue;
        if (!(e->pcs >> (v->note % 12) & 1u))
            damp(v, 0.07f + 0.25f * ring);
    }
}
static void fire(ev_t *e)
{
    static const uint8_t PART[R_NROLE] = {0, 0, 1, 2, 2, 0};   /* R_MEL R_HARM R_BASS R_INNER R_CHIME R_GRACE */
    if (e->type == E_NOTE)
        pluck(e->str, e->note, e->fret, e->vel, e->gate, PART[e->role < R_NROLE ? e->role : 0], e->flags);
    else {
        volatile en_chl_t *c = &EN_CHL[en_ch_w % EN_NCH];
        shape_change(e);
        en_chord_pcs = e->pcs;
        c->on = en_now_ms ? en_now_ms : 1u;
        c->root = e->root;
        c->type = e->ctype;
        BARRIER();
        en_ch_w = en_ch_w + 1u;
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
            } else if (en_phase == PH_END && ring_left > 0 && pc.ended) {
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
        render_room(k);
        render_out(k);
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
/* every tune read in every tuning: the bars full, the tokens known, every note in its chord's scale and in the
 * strings' reach, long notes on the beat in the chord (or its sixth or ninth); every grip's notes in its chord (or the
 * tonic, a pedal) */
static int chk_bank(int idiom, const tune_t *t, int n, const char *name)
{
    int i, k, bad = 0, tb0 = idiom == ID_WALTZ ? 36 : 48;
    for (i = 0; i < n; i++) {
        int r = read_tune(&t[i], tb0);
        if (r) {
            printf("  %s %s %d: badly made (%d)\n", IDIOM_NAME[idiom], name, i + 1, r);
            bad++;
        }
        for (k = 0; k < sec.nn; k++) {
            const mn_t *m = &sec.n[k];
            int c = sec.ch[m->bar][m->on >= 24 && tb0 == 48], p = m->note, rel;
            if (!p)
                continue;
            rel = ((p - TUN[tun].key - CH[c].root) % 12 + 12) % 12;
            if (!(ch_scale(c) >> (p % 12) & 1u)) {
                printf("  %s %s %d bar %d tick %d: %s over %s is outside\n", IDIOM_NAME[idiom], name, i + 1, m->bar + 1,
                       m->on, EN_NOTE_NAME[p % 12], CH[c].tok);
                bad++;
            } else if (m->on % 24 == 0 && m->du >= 18 && !(CH[c].iv >> rel & 1u) && rel != 9 && rel != 2 && rel != 11) {
                printf("  %s %s %d bar %d tick %d: %s held over %s\n", IDIOM_NAME[idiom], name, i + 1, m->bar + 1, m->on,
                       EN_NOTE_NAME[p % 12], CH[c].tok);
                bad++;
            }
            if (p < gopen(3) || p - gopen(5) > 14) {
                printf("  %s %s %d bar %d: note %d out of reach (%s)\n", IDIOM_NAME[idiom], name, i + 1, m->bar + 1, p,
                       TUN[tun].name);
                bad++;
            }
        }
    }
    return bad;
}
int en_check_tunes(void)
{
    int bad = 0, i, k, n, id, b, keep = tun;
    for (tun = 0; tun < TU_N; tun++) {
        const grip_t *g = TUN[tun].fam ? GRIP_C : GRIP_G;
        n = TUN[tun].fam ? NA(GRIP_C) : NA(GRIP_G);
        for (i = 0; i < n; i++)
            for (k = 0; k < 4; k++) {
                int p;
                if (g[i].b[k][0] > 5)
                    continue;
                p = (gopen(g[i].b[k][0]) + g[i].b[k][1]) % 12;
                if (!(ch_pcs(g[i].ch) >> p & 1u) && p != TUN[tun].key) {
                    printf("  %s grip %d (%s) beat %d: %s\n", TUN[tun].name, i, CH[g[i].ch].tok, k, EN_NOTE_NAME[p]);
                    bad++;
                }
            }
        for (id = 0; id < ID_N; id++)
            for (b = 0; b < 2; b++) {
                const tune_t *t = bank(id, b, &n);
                bad += chk_bank(id, t, n, b ? "hui" : "verse");
            }
        bad += chk_bank(ID_SONG, VAMP4, NA(VAMP4), "vamp");
        bad += chk_bank(ID_WALTZ, VAMP3, NA(VAMP3), "vamp");
    }
    tun = keep;
    return bad;
}
#endif
