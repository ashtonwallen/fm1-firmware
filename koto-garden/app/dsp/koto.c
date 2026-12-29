/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * KOTO GARDEN: ashtonwallen, 2026 */
/* The instrument (koto.h). One compilation unit, -O2. The command queue, the render's shape and the room are AMB-1's
 * by way of FELT PIANO and NYLON GUITAR; the garden's sounds are KANKYO's; the koto, its tunes and the composer are
 * KOTO GARDEN's own. */
#include "koto.h"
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
    {"Tempo", 36, 120, 60},  {"Fullness", 0, 100, 50}, {"Tone", 0, 100, 45},   {"Ma", 0, 100, 50},
    {"Dynamics", 0, 100, 55}, {"Bends", 0, 100, 50},   {"Yuri", 0, 100, 45},   {"Ring", 0, 100, 55},
    {"Body", 0, 100, 40},    {"Outdoors", 0, 100, 30}, {"Length", 0, 4, 1},
    {"Melody", 0, 36, EN_MIX_0DB}, {"Low", 0, 36, EN_MIX_0DB}, {"Flourish", 0, 36, EN_MIX_0DB},
    {"Garden", 0, 36, EN_MIX_0DB},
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
    else if (i >= P_MEL && i <= P_GARDEN) {      /* a mix level: Off, or dB */
        if (v <= 0)
            put_s(buf, "Off");
        else if (v == EN_MIX_0DB)
            put_s(buf, "0 dB");
        else {
            char *e = buf;
            *e++ = v > EN_MIX_0DB ? '+' : '-';
            put_s(put_u(e, (uint32_t)(v > EN_MIX_0DB ? v - EN_MIX_0DB : EN_MIX_0DB - v)), " dB");
        }
    } else if ((i == P_YURI || i == P_OUT || i == P_BEND || i == P_MA) && v <= 0)
        put_s(buf, "Off");
    else
        put_u(buf, (uint32_t)(v < 0 ? 0 : v));
}

/* ------------------------------------------------------------- tunings --- */
/* the thirteen strings, string 1 (far from the player, low) first, on D; a piece moves them all by a few semitones */
static const uint8_t TUN[TU_N][EN_NSTR] = {
    {50, 55, 57, 58, 62, 63, 67, 69, 70, 74, 75, 79, 81},   /* hirajoshi: D  G A Bb D Eb .. */
    {48, 55, 56, 60, 62, 63, 67, 68, 72, 74, 75, 79, 80},   /* kumoi: C  G Ab C D Eb .. */
    {50, 52, 53, 57, 58, 62, 64, 65, 69, 70, 74, 76, 77},   /* in: D E F A Bb .. */
    {50, 55, 57, 60, 62, 64, 67, 69, 72, 74, 76, 79, 81},   /* yo (nogi): D  G A C D E .. */
    {50, 55, 57, 59, 62, 64, 66, 69, 71, 74, 76, 78, 81},   /* a gentle major: D  G A B D E F# .. */
};
static const char *const TUN_NAME[TU_N] = {"hirajoshi", "kumoi", "in", "yo", "major"};
const char *en_tuning_name(int t) { return TUN_NAME[(unsigned)t < TU_N ? t : 0]; }
static const char *const SEASON_NAME[4] = {"spring", "summer", "autumn", "winter"};
const char *en_season_name(int s) { return SEASON_NAME[s & 3]; }
/* which tunings each season leans to, first choice first: a style plays the first one it has */
static const uint8_t SEASON_TUN[4][TU_N] = {
    {TU_MAJ, TU_HIRA, TU_YO, TU_KUMOI, TU_IN},
    {TU_YO, TU_IN, TU_MAJ, TU_HIRA, TU_KUMOI},
    {TU_IN, TU_KUMOI, TU_HIRA, TU_YO, TU_MAJ},
    {TU_KUMOI, TU_HIRA, TU_IN, TU_MAJ, TU_YO},
};
static const uint8_t PEDAL[TU_N] = {5, 4, 6, 5, 5};  /* the string the left of the hand returns to under a busy dan */

/* --------------------------------------------------------------- tunes --- */
/* The tunes, by string as koto notation has them. A note: its string (1-9, a b c d for 10-13), a press before the
 * pluck (+ a semitone, # a tone), its length (w 4 beats, j 3, h 2, k 1 1/2, q 1, i 3/4, e 1/2, t 1/3, s 1/4), and
 * how it is played: ~ yuri, / pressed up to the next string's pitch after the pluck, n pressed and let go, v pulled
 * and let back, @ repeated, gathering pace. "-" rests. Bars between "|".
 * The low line under a song or a dan: two strings a bar (the first beat, the third; "." none); under a flowing piece,
 * the four strings each bar's arpeggio is made of. */
typedef struct {
    uint8_t idiom, tun, meter;
    const char *a, *al, *b, *bl;
} tune_t;
static const tune_t TUNES[] = {
    /* songs */
    {ID_SONG, TU_HIRA, 4, "7q 8q 9h~ | 8q 7q 5h~ | 7q 8q ak 9e | 8j~ -q | 7q 8q 9h | ak 9e 8q 7q | 8k 9e 8q 5q | 7j~ -q",
     "2. 1. 2. 3. 2. 2. 3. 2.",
     "aq be ae ch~ | bq aq 9h~ | 8q 9e 8e 7q 5q | 8j~ -q | aq be ae cq bq | ah~ 9q 8q | 7q 5q 8k 9e | 7j~ -q",
     "1. 2. 2. 3. 2. 1. 2. 2."},
    {ID_SONG, TU_HIRA, 4, "-q aq 9q 8q | 9h~ 8h | -q 8q 7q 6q | 5j~ -q | -q 7q 8q 9q | ah~ 8h | 9q 8q 7k 6e | 5j~ -q",
     "1. 2. 2. 1. 2. 1. 2. 1.",
     "ch~ bq aq | bk ae 9h~ | aq 9q 8q 7q | 8j~ -q | ck be aq 9q | ah~ 8h | 7q 8e 7e 6h | 5j~ -q",
     "2. 2. 2. 3. 2. 1. 2. 1."},
    {ID_SONG, TU_KUMOI, 4, "7h 8q 7q | 9h~ 7h | 6q 7q 8k 7e | 7j~ -q | 9q aq bh~ | aq 9q 8h | 7q 6q 5q 6q | 4j~ -q",
     "1. 1. 3. 2. 1. 3. 2. 1.",
     "bh~ cq bq | ak be 9h~ | 8q 9q aq 9q | 7j~ -q | bq cq dk ce | bq aq 9h~ | 8q 7q 6q 5q | 4j~ -q",
     "1. 2. 3. 2. 3. 1. 2. 1."},
    {ID_SONG, TU_KUMOI, 4, "ch~ bq aq | bh 9h~ | aq 9q 8q 9q | 7j~ -q | 8q 7q 9h~ | aq 9e ae bh~ | aq 8q 9q 8q | 7j~ -q",
     "2. 1. 3. 2. 1. 1. 3. 2.",
     "5q 6q 7h~ | 8q 7q 6q 5q | 6q 7q 9k 8e | 7j~ -q | bq aq 9q 8q | 9h~ 7h | 6q 7q 9q 8q | 7j~ -q",
     "2. 2. 1. 2. 3. 1. 1. 2."},
    {ID_SONG, TU_IN, 4, "6q 7q 8h~ | 7q 8q 9h | aq 9q 8q 7q | 8j~ -q | 9q aq 9q 8q | bh~ 9h | 8q 7e 8e 7h | 6j~ -q",
     "1. 4. 4. 3. 1. 5. 4. 1.",
     "bk ce bq a#q | 9h~ bh | cq dq cq bq | 9j~ -q | aq bq ak 9e | 8q 9q 8q 7q | 6q 8q 7k 8e | 6j~ -q",
     "5. 1. 4. 1. 5. 3. 4. 1."},
    {ID_SONG, TU_IN, 3, "9h 8q | 7h~ 6q | 8q 9q aq | 9j~ | bh~ aq | 9h 8q | 7q 8q 7q | 6h~ -q",
     "1. 4. 3. 1. 5. 1. 4. 1.",
     "bq cq dq | ch~ bq | aq bq aq | 9j~ | dh~ cq | bh aq | 9q 8q 7q | 6h~ -q",
     "5. 4. 5. 1. 3. 5. 4. 1."},
    {ID_SONG, TU_YO, 4, "7q 8q ah~ | 9q 8q 7h | 8q 9e 8e 7q 6q | 8j~ -q | aq be ae 8h | 9q 8q 7q 6q | 5q 6q 8k 7e | 7j~ -q",
     "2. 4. 3. 3. 1. 4. 1. 2.",
     "ah~ bq aq | cq be ae bh~ | aq be ae 9q 8q | aj~ -q | cq be ae 8h | 9e ae 9e 8e 7h~ | 6q 7q 8q 6q | 7j~ -q",
     "2. 4. 1. 1. 2. 4. 3. 2."},
    {ID_SONG, TU_YO, 3, "7q 8q 9q | ah~ 8q | 9q 8q 7q | 8j~ | aq bq aq | 9h~ 8q | 7q 6q 8q | 7h~ -q",
     "2. 1. 4. 3. 1. 4. 1. 2.",
     "ch~ bq | ah 9q | bq aq 8q | ah~ -q | ch~ bq | aq 9q 8q | 6q 8q 6q | 7h~ -q",
     "4. 2. 3. 1. 4. 1. 3. 2."},
    {ID_SONG, TU_MAJ, 4, "7q 8q 9h~ | 8q 7q 6h | 7q 8q ak 9e | 8j~ -q | 9q aq bh~ | aq 9q 8h | 7q 8e 7e 6h | 5j~ -q",
     "1. 2. 4. 3. 2. 4. 3. 1.",
     "ch~ bq aq | bk ae 9h~ | aq 9q 8q 7q | 6j~ -q | 9q aq ck be | ah~ 8h | 9q 8q 7q 6q | 5j~ -q",
     "4. 2. 1. 3. 2. 1. 3. 1."},
    {ID_SONG, TU_MAJ, 3, "ah~ 9q | 8h 7q | 6q 7q 9q | 8j~ | ah~ bq | ch aq | 9q 8q 6q | 5h~ -q",
     "1. 4. 2. 3. 1. 4. 3. 1.",
     "bq cq bq | 9h~ aq | bq aq 9q | 8j~ | 9q aq bq | dh~ cq | bq aq 9q | ah~ -q",
     "2. 4. 2. 3. 2. 4. 3. 1."},
    {ID_SONG, TU_IN, 4, "7q 8q 7q 6q | 9h~ 8h | aq 9q 8q 7q | 9j~ -q | 7q 8q 7q 6q | 9q aq bh~ | aq 9q 8k 7e | 6j~ -q",
     "1. 3. 4. 1. 1. 5. 4. 1.",
     "dh~ cq bq | ck be ah~ | bq aq 9q 8q | 7j~ -q | 8q 9q aq 9q | bq cq dh~ | aq 9q 8q 7q | 6j~ -q",
     "5. 1. 3. 4. 3. 5. 4. 1."},
    {ID_SONG, TU_IN, 3, "6q 8q 9q | aq 9h~ | 8q 9q 8q | 7j~ | 6q 8q 9q | bh~ aq | 9q 8q 7q | 6h~ -q",
     "1. 5. 3. 4. 1. 5. 4. 1.",
     "bh cq | dq ch~ | bq aq bq | 9j~ | bh cq | dq cq bq | aq 9q 7q | 6h~ -q",
     "5. 4. 5. 1. 5. 3. 4. 1."},
    {ID_SONG, TU_YO, 4, "aq ae 9e 8h~ | 9q 8q 7q 6q | 7q 8q 9q 8q | aj~ -q | aq be ae 9q 8q | 9k 8e 7h~ | 6q 7q 8q 6q | 5j~ -q",
     "1. 4. 4. 1. 1. 2. 3. 1.",
     "cq ce be ah~ | be ae 9q ah | cq bq aq 9q | 8j~ -q | 8q 9q ah~ | bq aq 9q 8q | 7e 8e 7e 6e 5q 6q | 5j~ -q",
     "2. 1. 4. 3. 1. 4. 2. 1."},
    {ID_SONG, TU_HIRA, 4, "ak be ah~ | 9q 8q 9h | 8q 7q 8q 9q | 8j~ -q | ak be cq bq | aq 9q 8h~ | 7q 8q 7q 6q | 5j~ -q",
     "1. 2. 2. 3. 2. 3. 2. 1.",
     "5q 7q 8q 9q | ah~ 9q aq | bq aq 9q 8q | 9j~ -q | cq bq ah~ | 9q aq 9q 8q | 7q 6q 7q 8q | 5j~ -q",
     "1. 2. 2. 2. 2. 3. 2. 1."},
    {ID_SONG, TU_MAJ, 4, "5q 7q 8h~ | 9q 8q 7h | 6q 7q 8q 6q | 7j~ -q | 8q 9q ah~ | 9q aq bq 9q | 8q 7q 6k 7e | 5j~ -q",
     "1. 2. 3. 4. 1. 2. 3. 1.",
     "ak be ch~ | bq aq 9h | aq bq cq aq | bj~ -q | dh~ cq bq | ck be ah | 9q 8q 7q 6q | 5j~ -q",
     "1. 2. 4. 3. 1. 4. 3. 1."},
    {ID_SONG, TU_KUMOI, 4, "9k ae bh~ | aq 9q 7h | 8q 7q 6q 7q | 5j~ -q | 6q 7q 9h~ | aq bq aq 9q | 8k 7e 5q 6q | 4j~ -q",
     "1. 2. 3. 2. 1. 1. 3. 1.",
     "cq dq ch~ | bq cq bq aq | 9q aq bq 9q | aj~ -q | ch~ bq aq | bq 9q 8h~ | 7q 6q 5k 6e | 4j~ -q",
     "1. 3. 1. 2. 1. 3. 2. 1."},
    /* themes for variations (b: a companion theme for the middle dans, in the same tuning) */
    {ID_DAN, TU_HIRA, 4, "ah~ 9q 8q | 7k 8e ah | bq aq 9k ae | 8j~ -q | 8q 9q ak be | ah~ 8q 7q | 6k 7e 6q 5q | 5j~ -q",
     "1. 2. 2. 3. 3. 1. 2. 1.",
     "5q 5q 7h~ | 8i 9s 8q 7h | ai 9#s 8q 9k 8e | 7j~ -q | cq bi as ah~ | 9q 8i 7s 8h | 7q 6q 5k 6e | 5j~ -q",
     "1. 2. 3. 2. 2. 3. 2. 1."},
    {ID_DAN, TU_HIRA, 4, "7h~ 8q 9q | ah 8h~ | 9q 8q 7k 8e | 5j~ -q | 5q 7q 8k 9e | ak be 9q 8q | 9i 8s 7q 5q 8q | 7j~ -q",
     "2. 1. 2. 1. 2. 3. 1. 2.",
     "ch~ bi as 9q | ah~ -q 8q | 9k ae 9q 8q | 7j~ -q | 8q 9#q ah~ | bk ae 9q 8q | 7q 5q 8k 9e | 7j~ -q",
     "2. 1. 2. 2. 3. 2. 1. 2."},
    {ID_DAN, TU_KUMOI, 4, "7h~ 8q 7q | 9k 8e 7h~ | aq 9q 8q 9q | 7j~ -q | 9q aq bh~ | cq bi as 9h | 8q 7q 5q 6q | 7j~ -q",
     "2. 1. 3. 2. 1. 1. 2. 2.",
     "9h~ ai 9s 8q | 7h~ -q 6q | 7q 9q ai 9s 8q | 9j~ -q | bk ce bq aq | 9q 8i 7s 7h~ | 6q 8q 7k 6e | 7j~ -q",
     "1. 2. 3. 1. 1. 3. 1. 2."},
    {ID_DAN, TU_KUMOI, 4, "4q 6q 7h~ | 8i 7s 6q 7h | 9q 8q 7q 6q | 5j~ -q | 7q 9q ak be | aq 9q 8q 7q | 6q 7i 6s 5q 6q | 4j~ -q",
     "1. 1. 3. 2. 1. 2. 2. 1.",
     "ch~ dq cq | bk ae 9h | bq ai 9s 8q 9q | 7j~ -q | 8q 7q 9h~ | aq be ae 9q 8q | 7q 6i 5s 6h | 4j~ -q",
     "2. 1. 3. 2. 3. 2. 2. 1."},
    {ID_DAN, TU_IN, 4, "9h~ aq 9q | 8k 7e 6h~ | 7q 8q 9q 8q | 7j~ -q | bh~ aq 9q | cq bq 9h | 8i 9s 8q 7h | 6j~ -q",
     "1. 1. 3. 4. 1. 4. 4. 1.",
     "6q 6q 9h~ | 8i 7s 8q 6h | bi as 9q 8q 9q | 7j~ -q | dq ci bs bh~ | aq 9i 8s 9h | 8q 7q 5k 7e | 6j~ -q",
     "1. 5. 1. 4. 5. 1. 4. 1."},
    {ID_DAN, TU_IN, 4, "6q 8q 9h~ | ai 9s 8q 9h | bq cq dk ce | bq aq 9h~ | dq cq bq aq | 9q aq 9q 8q | 7q 9q 8q 7q | 6j~ -q",
     "1. 1. 5. 1. 5. 1. 4. 1.",
     "bh~ ci bs aq | 9h~ -q 8q | 9q bq cq bq | 9j~ -q | ak be aq 9q | 8q 7i 6s 7h~ | 8q 9q 8k 7e | 6j~ -q",
     "5. 1. 4. 1. 5. 4. 1. 1."},
    /* flowing pieces: the tune over arpeggios */
    {ID_FLOW, TU_MAJ, 4, "ch~ bq aq | bq aq 9h~ | aq bq ch~ | bj~ -q | ck be ah~ | dh cq bq | ah 9q bq | aj~ -q",
     "1357 2457 4578 3568 1357 4578 2457 1357",
     "9q aq bh~ | cq bq ah | 9q aq bq 9q | 8j~ -q | ah~ bq cq | dh~ cq bq | cq bq 9q bq | aj~ -q",
     "2467 1357 2457 3567 4578 2457 3567 1357"},
    {ID_FLOW, TU_MAJ, 3, "8h 9q | ah~ cq | bh aq | 9j~ | ah bq | ch~ aq | 9h bq | ah~ -q",
     "1357 4567 2457 2467 4578 1357 3567 1357",
     "dh~ cq | bh aq | cq bq aq | 9j~ | bh cq | ah~ 9q | 8q 9q bq | ah~ -q",
     "4578 2457 1357 2467 2467 4578 3567 1357"},
    {ID_FLOW, TU_YO, 4, "ah 9q 8q | 9h~ ah | bq aq 9q aq | 8j~ -q | ah bq cq | bh~ aq 9q | 8q 9q ak 9e | aj~ -q",
     "1357 4678 2467 3468 1357 4678 3467 1357",
     "ch~ bq aq | bk ae 9h~ | aq 9q 8q 9q | aj~ -q | ch dq cq | bh~ ch | aq bq aq 9q | 8j~ -q",
     "4678 3467 2457 1357 4678 3467 2457 3468"},
    {ID_FLOW, TU_YO, 3, "ah~ bq | ch~ bq | aq bq 8q | ah~ -q | 9h aq | bh~ aq | 9q 8q 6q | 7h~ -q",
     "2457 4678 3468 1357 4678 3467 1356 2356",
     "ch~ dq | bh aq | cq bq aq | bh~ -q | ah cq | bh~ 9q | aq 9q 8q | ah~ -q",
     "4678 3467 2457 3468 1357 4678 3467 1357"},
    {ID_FLOW, TU_IN, 4, "bh~ cq bq | ah 9h~ | bq cq dh~ | cj~ -q | dk ce bh | aq bq 9h~ | aq 9q ck be | bj~ -q",
     "1468 3568 5689 2467 5689 3568 2467 1468",
     "dh~ cq bq | ch 9h~ | bq aq 9q aq | 9j~ -q | dq cq bh~ | cq bq ah | 9h ck be | bj~ -q",
     "5689 4679 3568 1468 5689 3568 2467 1468"},
    {ID_FLOW, TU_HIRA, 4, "ah~ 9q aq | bh ah~ | cq bq aq 9q | aj~ -q | ah cq bq | ah~ 9h | 8q 9q 8k 9e | aj~ -q",
     "2457 4679 2467 1357 2457 2467 1357 2457",
     "ch~ dq cq | bh~ ah | 9q aq bq 9q | 8j~ -q | ch bq aq | bq aq 9h~ | aq 9q 8q 9q | aj~ -q",
     "2457 4679 2467 1357 2457 4679 1357 2457"},
    {ID_FLOW, TU_KUMOI, 4, "9h aq bq | ch~ bh | aq bq aq 9q | aj~ -q | bh~ cq dq | ch~ bq aq | bq aq 9q aq | 9j~ -q",
     "1467 3467 1467 2457 3467 1467 2457 1467",
     "ch~ bq aq | bh~ 9h | aq bq aq 9q | aj~ -q | dh~ cq bq | ch ah~ | bq aq 9q aq | 9j~ -q",
     "1467 3467 3467 2457 3467 1467 2457 1467"},
    {ID_FLOW, TU_MAJ, 4, "8q 9q ah~ | ch~ bq aq | 9h aq bq | aj~ -q | 8q 9q ah | dh~ cq bq | ch bq 9q | aj~ -q",
     "1357 4567 2457 1357 4567 2457 3567 1357",
     "bh~ cq bq | ah 9h~ | bq cq dq cq | bj~ -q | ch bq aq | bh~ ah | 9q aq bq 9q | aj~ -q",
     "3567 2457 4578 3568 4567 2467 3567 1357"},
    {ID_FLOW, TU_YO, 4, "8h 9q aq | bh~ aq 9q | ah cq bq | ah~ -h | 8h 9q aq | ch~ bq aq | bq aq 9q 8q | aj~ -q",
     "3467 4678 2457 1357 3467 2467 4678 1357",
     "dh~ cq bq | ch ah~ | bq aq bq cq | bj~ -q | dh~ cq bq | ah 9h~ | 8q 9q aq 9q | aj~ -q",
     "3468 2457 4678 3467 3468 4678 3467 1357"},
    {ID_FLOW, TU_IN, 4, "9h aq 9q | 8h 9h~ | bq aq 9q 8q | 9j~ -q | 9h bq cq | dh~ cq bq | aq bq ch | bj~ -q",
     "1468 3568 3568 1467 1468 3568 2467 1468",
     "ch~ dq cq | bh 9h~ | aq bq cq bq | aj~ -q | ch~ dq cq | bq cq bq aq | 9q bq ch | bj~ -q",
     "2467 1468 3568 3568 2467 1468 2467 1468"},
    {ID_FLOW, TU_HIRA, 4, "8h 9q aq | bh~ aq 9q | ah cq bq | ah~ -h | 8h 9q aq | ch~ dq cq | bq aq 9q 8q | aj~ -q",
     "1357 4679 2457 1357 1357 2467 4679 1357",
     "dh~ cq bq | ah bh~ | cq bq aq bq | aj~ -q | dh cq dq | ch~ bq aq | 9q aq 8q 9q | aj~ -q",
     "1357 2457 4679 2457 1357 2467 2457 1357"},
    {ID_FLOW, TU_KUMOI, 4, "ch aq bq | ch~ dq cq | bh aq 9q | aj~ -q | ch aq bq | 9h~ bh | ah bq aq | 9j~ -q",
     "1467 3467 1467 2457 1467 3467 2457 1467",
     "9q aq bh~ | cq bq ah~ | 9q aq bq cq | dj~ -q | ch~ dq cq | bq aq 9h~ | aq bq ah~ | 9j~ -q",
     "1467 2457 1467 3467 1467 3467 2457 1467"},
};

/* the free gestures, by tuning: 0 an opening, 1 its answer, 2 low, 3 a string struck faster and faster, 4 a high
 * call, 5 a lyrical phrase, 6 a close. Also the openings of the songs */
#define NGEST 7
static const char *const GEST[TU_N][NGEST] = {
    {"1h ah~ 9q 8j~", "8i 9s 8q 7q 5j~", "5q 3k 4e 3w~", "aw@ 9q 8j~", "ck be aw~", "7q 8q ak be aq 8j~", "8q 7k 6e 1e 5w~"},
    {"2h ch~ bq aj~", "9i as 9q 8q 7j~", "6q 5k 6e 7w~", "7w@ 8q 7j~", "dk ce bq aw~", "9q aq bk ae 9q 7j~", "8q 7q 5k 6e 2e 7w~"},
    {"1h 9h~ ai 9s 8j~", "8q 7i 8s 7q 6j~", "4q 5k 4e 6w~", "9w@ aq 9j~", "dk ce bq 9w~", "6q 8q 9k be aq 9j~", "9q 8k 7e 1e 6w~"},
    {"2h ah~ be ae 8j~", "9i 8s 7q 6q 5j~", "5q 7k 6e 5w~", "aw@ bq aj~", "ck be aq 8w~", "7q 8q ak ce bq aj~", "9q 8k 6e 2e 7w~"},
    {"1h 8h~ 9e 8e 7j~", "6q 7i 6s 5q 8j~", "4q 5k 6e 7w~", "8w@ 9q 8j~", "ck be 9q aw~", "7q 8q 9k ae bq 8j~", "9q 8k 6e 1e 5w~"},
};
/* the interludes between verses (two bars; in three they lose their last beat) */
static const char *const LINKS[TU_N][2] = {
    {"5e 7e 8e 9e ah | 9i 8s 7q 8h~", "2e 5e 7e 8e 9q 8q | 7e 8e 7e 5e 2h"},
    {"4e 5e 6e 7e 9h | 8i 7s 6q 7h~", "2e 4e 6e 7e 8q 7q | 6e 7e 6e 5e 1h"},
    {"6e 7e 8e 9e bh | ai 9s 8q 9h~", "1e 4e 6e 8e 9q 8q | 7e 8e 7e 6e 4h"},
    {"5e 7e 8e 9e bh | ai 9s 8q ah~", "2e 5e 7e 8e aq 8q | 7e 8e 7e 6e 5h"},
    {"5e 6e 7e 8e ah | 9i 8s 7q 8h~", "1e 3e 5e 7e 8q 7q | 6e 7e 6e 5e 3h"},
};

/* ------------------------------------------------------------- styles --- */
/* the user's ten (Tempo Fullness Tone Ma, Dynamics Bends Yuri Ring, Body Outdoors) and the style's own: its idiom, the
 * tunings it plays (bits), the metre it keeps to (0 any), its pitch (semitones from D) and the room's size */
#define TM(t) (1u << (t))
typedef struct {
    const char *name;
    int8_t v[P_NSTYLE];
    uint8_t idiom, tuns, meter;
    int8_t shift;
    uint8_t room;
} style_t;
static const style_t STYLES[EN_NSTYLES] = {
    /*                   Tem Ful Ton Ma   Dyn Bnd Yur Rng  Bdy Out   idiom    tunings                               metre shift room */
    {"Inkstone Well",    {60, 45, 45, 50, 55, 50, 50, 55, 40, 35}, ID_SONG, TM(TU_HIRA) | TM(TU_IN) | TM(TU_YO) | TM(TU_KUMOI), 4, 0, 50},
    {"Ivory Thumb",      {58, 55, 50, 40, 60, 55, 45, 50, 45, 20}, ID_DAN, TM(TU_HIRA) | TM(TU_KUMOI), 4, 0, 45},
    {"Plum Vinegar",     {48, 25, 35, 80, 50, 65, 60, 65, 35, 0}, ID_SONG, TM(TU_KUMOI) | TM(TU_HIRA), 4, 0, 65},
    {"Long Sleeves",     {76, 55, 50, 25, 55, 30, 35, 65, 45, 30}, ID_FLOW, TM(TU_MAJ) | TM(TU_YO), 4, 0, 60},
    {"Moss Ledger",      {50, 40, 40, 70, 60, 65, 60, 70, 35, 45}, ID_FREE, TM(TU_HIRA) | TM(TU_IN) | TM(TU_KUMOI), 0, -2, 70},
    {"Carp Shadow",      {64, 50, 35, 35, 50, 35, 45, 70, 30, 45}, ID_FLOW, TM(TU_IN) | TM(TU_HIRA), 4, -3, 65},
    {"Thirteen Bridges", {70, 70, 60, 25, 65, 45, 35, 45, 55, 0}, ID_DAN, TM(TU_IN) | TM(TU_HIRA), 4, 2, 40},
    {"Paper Umbrella",   {80, 45, 45, 35, 50, 35, 40, 55, 45, 30}, ID_SONG, TM(TU_YO) | TM(TU_MAJ), 3, 2, 45},
    {"Silkworm Shelf",   {88, 40, 35, 25, 45, 25, 35, 70, 30, 0}, ID_FLOW, TM(TU_MAJ) | TM(TU_YO), 3, 0, 60},
    {"Heron's Elbow",    {54, 30, 45, 85, 55, 45, 50, 75, 50, 55}, ID_FREE, TM(TU_YO) | TM(TU_MAJ), 0, 0, 75},
    {"Lacquer Comb",     {64, 60, 70, 30, 60, 60, 40, 35, 65, 0}, ID_DAN, TM(TU_KUMOI) | TM(TU_IN), 4, 1, 30},
    {"Persimmon Step",   {72, 45, 40, 40, 50, 45, 50, 55, 35, 55}, ID_SONG, TM(TU_IN), 0, -1, 50},
    {"Kettle Lid",       {92, 65, 55, 20, 60, 30, 30, 55, 55, 0}, ID_FLOW, TM(TU_KUMOI) | TM(TU_HIRA), 4, 1, 45},
    {"Unlit Lantern",    {44, 20, 25, 65, 45, 50, 65, 80, 20, 25}, ID_SONG, TM(TU_IN) | TM(TU_KUMOI) | TM(TU_MAJ), 4, -4, 80},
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
static const char *const IDIOM_NAME[ID_N] = {"Song", "Variations", "Flowing piece", "Prelude"};
const char *en_idiom_name(int id) { return IDIOM_NAME[(unsigned)id < ID_N ? id : 0]; }

/* -------------------------------------------------------------- titles --- */
static const char *const T_NOUN[4][8] = {
    {"plum branch", "first swallow", "unfolding fern", "willow bank", "painted shell", "skylark", "stepping stone", "kite string"},
    {"dragonfly", "lotus pond", "bamboo blind", "firefly cage", "gourd vine", "iris bed", "cicada shell", "well bucket"},
    {"persimmon tree", "bell cricket", "maple bridge", "pampas grass", "wild goose", "chrysanthemum", "brushwood gate", "drying rack"},
    {"camellia", "charcoal box", "pine shelter", "frozen ladle", "straw coat", "crane at rest", "plover", "white fence"}};
static const char *const T_ADJ[] = {"old", "leaning", "neighbour's", "quiet", "small", "borrowed", "far", "second", "patient", "forgotten"};
static const char *const T_PRE[] = {"under the ", "by the ", "beyond the ", "letter to a ", "for the "};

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

void en_title(uint32_t seed, int season, char *b)
{
    uint32_t h = en_track_rand(seed, 77u);
    const char *n = T_NOUN[season & 3][(h >> 8) % 8u];
    int f = (int)((h >> 24) % 3u);
    if (f == 0)
        put_s(put_s(b, "the "), n);
    else if (f == 1)
        put_s(put_s(put_s(b, T_ADJ[(h >> 16) % (uint32_t)NA(T_ADJ)]), " "), n);
    else
        put_s(put_s(b, T_PRE[(h >> 16) % (uint32_t)NA(T_PRE)]), n);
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
volatile uint8_t en_playing, en_phase, en_repeat_on, en_key, en_tuning, en_season, en_idiom, en_meter = 4, en_bpm = 60;
volatile uint8_t en_section = 'I', en_pass, en_npass, en_str_note[EN_NSTR];
volatile int8_t en_str_bend[EN_NSTR];
volatile uint32_t en_track_no, en_track_seed, en_seed_base = 0x4B4F544Fu, en_track_ms, en_track_len_ms;
volatile uint8_t en_voices;
volatile float en_vu_l, en_vu_r;
volatile float en_part_peak[4];
volatile uint32_t en_now_ms, en_notes_played, en_tracks_played;
volatile en_logn_t EN_LOG[EN_NLOG];
volatile uint32_t en_log_w;
#ifdef EN_HOST
void (*en_dbg_note)(int bar, float tick, int note, float vel, int role, float dur, int str, int press);
void (*en_dbg_bar)(int bar, int sec, int pass, int mode, int ticks, float bpm, float pause_s);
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
static int iabs(int v) { return v < 0 ? -v : v; }

static inline float mtof(float n) { return 440.0f * fm_exp2f((n - 69.0f) * (1.0f / 12.0f)); }
static inline float tau(float sec) { return fm_expf(-1.0f / (sec * EN_SR)); }
static inline float onepole(float fc) { return 1.0f - fm_expf(-FM_TWO_PI * fc / EN_SR); }
static float mix_g(int p) { return par[p] <= 0 ? 0.0f : fm_db2lin((float)(par[p] - EN_MIX_0DB)); }

/* ------------------------------------------------------------ the strings --- */
/* A silk string: a delay line a period long, read between samples, through a one-pole loss filter, the loop's gain
 * setting the ring. The pick fills the line with a triangle peaking close to the bridge it strikes near, its edge hard
 * (ivory), with a little click beside it. A bend shortens the reading of the line: the left hand presses (up), pulls
 * (down) or shakes the string (yuri: always up from the note, as a press can only sharpen). A hard pluck starts a
 * hair sharp, as a slack string does. A new note on a string stops what it rang; a neighbour a semitone off is stilled
 * softly, so half steps do not pile up. */
#define NV 18
#define DL 1024
#define BLK 256
enum { F_YURI = 1, F_SHORT = 2, F_SOFT = 4, F_SCOOP = 8 };
typedef struct {
    float len, c, g, lp;                         /* the open string's line; the loss filter, the loop's gain */
    float bend, bt, bk;                          /* the bend now, where it goes (semitones), how fast (1/samples) */
    float tw;                                    /* the pluck's own sharpness, falling away */
    float vph, vinc, vdep, vamt;
    float gl, gr, amp, lvl, ck, cl;              /* ck: the pick's click; cl: its filter */
    int32_t gate;                                /* samples till the string is stilled; 0: rings on; < 0 a key held */
    uint32_t log, age;
    uint16_t w;
    uint8_t on, str, note, part, player, damped;
} gv_t;
static gv_t gv[NV];
static float gdl[NV][DL] EN_POOL;
static uint32_t gv_clock;
static uint8_t tune_n[EN_NSTR];                  /* the strings' notes this piece */

static void log_off(gv_t *v)
{
    if (en_log_w - v->log <= EN_NLOG && EN_LOG[v->log % EN_NLOG].off == 0u)
        EN_LOG[v->log % EN_NLOG].off = en_now_ms ? en_now_ms : 1u;
}
static void damp(gv_t *v, float t)               /* a string stilled: tau t s to 1/e, the tone darker */
{
    float k = fm_expf(-v->len / (t * EN_SR));
    if (k < v->g)
        v->g = k;
    if (!v->damped) {
        v->c *= 0.8f;
        log_off(v);
    }
    v->damped = 1;
    v->gate = 0;
}

static void loss(float f0, float k, float *c_out, float *gain_out, float *pd_out)
{
    float r = k / f0, a = ((2.0f * r + 1.0f) - fm_sqrtf(4.0f * r + 1.0f)) / (2.0f * r), w = FM_TWO_PI * f0 / EN_SR;
    float cw = fm_cosf(w), sw = fm_sinf(w), den = 1.0f - a * cw, x;
    *c_out = 1.0f - a;
    *gain_out = (1.0f - a) / fm_sqrtf(1.0f - 2.0f * a * cw + a * a);
    x = a * sw / den;                            /* atan(x) / w: the filter's delay at f0 */
    *pd_out = (x - x * x * x * (1.0f / 3.0f) + x * x * x * x * x * 0.2f) / w;
}

/* string str (0..12; 13 the keys) plucked at note, the left hand already pressing press semitones */
static void pluck(int str, int note, float press, float vel, int32_t gate, int part, int flags)
{
    gv_t *v = 0;
    int i, n, k;
    float f0, t60, hg, pd, beta, cs, nz, amp, lo = 1e9f, tone = pf(P_TONE), *d, s = 0.0f, mean = 0.0f, pk = 0.0f, hi;
    uint16_t w;
    for (i = 0; i < NV; i++)
        if (gv[i].on && !gv[i].damped) {
            if (str < EN_NSTR ? (!gv[i].player && gv[i].str == str) : (gv[i].player && gv[i].note == note))
                damp(&gv[i], 0.012f);            /* the pick stops what the string rang */
            else if (str < EN_NSTR && !gv[i].player && iabs((int)gv[i].note - note) == 1)
                damp(&gv[i], 0.22f);
        }
    for (i = 0; i < NV; i++)
        if (!gv[i].on) {
            v = &gv[i];
            break;
        }
    if (!v)                                      /* else the quietest (stilled ones first) */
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
    loss(f0, 17.0f * (1.35f - 0.7f * tone), &v->c, &hg, &pd);
    hi = ((float)note - 50.0f) * (1.0f / 12.0f);
    t60 = fm_clampf(9.5f * fm_exp2f(-hi * 0.42f), 2.2f, 11.0f) * (0.45f + 1.0f * pf(P_RING));
    v->len = fm_clampf(EN_SR / f0 - pd, 4.0f, (float)(DL - 4));
    v->g = fm_expf(-6.9078f / (t60 * f0)) / hg;
    if (v->g > 0.99995f)                         /* (nothing below the note may grow) */
        v->g = 0.99995f;
    v->lp = 0.0f;
    v->bt = press;
    v->bend = press;
    if (flags & F_SCOOP)                         /* pressed as it is struck: the pitch arrives from below */
        v->bend = press - 0.55f;
    v->bk = 1.0f / (0.030f * EN_SR);
    v->tw = 0.09f * vel * vel;
    /* the pick: near the bridge, brighter with Tone and force */
    n = (int)v->len + 2;
    if (n > DL - 2)
        n = DL - 2;
    w = v->w;
    d = gdl[v - gv];
    beta = 0.145f - 0.07f * tone + 0.015f * frand() + (part == R_LOW ? 0.03f : 0.0f);
    cs = onepole(fm_minf((2600.0f + 5200.0f * tone + 5000.0f * vel) * (flags & F_SOFT ? 0.6f : 1.0f), 16000.0f));
    nz = (0.03f + 0.10f * tone) * vel;
    for (k = 0; k < n; k++) {
        float x = ((float)k + 0.5f) / (float)n, tri = x < beta ? x / beta : (1.0f - x) / (1.0f - beta);
        s += (tri + nz * noise() - s) * cs;
        d[(uint16_t)(w - n + k) & (DL - 1)] = s;
        mean += s;
    }
    mean /= (float)n;
    for (k = 0; k < n; k++) {
        float *p = &d[(uint16_t)(w - n + k) & (DL - 1)];
        *p -= mean;
        pk = fm_maxf(pk, fm_fabsf(*p));
    }
    amp = (0.05f + 0.95f * fm_powf(vel, 1.4f)) / (pk > 1e-6f ? pk : 1.0f);
    v->amp = amp * (1.0f - 0.16f * fm_clampf((float)(note - 69) * (1.0f / 12.0f), 0.0f, 1.0f));
    v->ck = (0.05f + 0.16f * tone) * vel * vel * pk * (part == R_FLO ? 0.4f : 1.0f);
    v->cl = 0.0f;
    {                                            /* across the instrument: string 1 a little left, 13 right */
        float p = str < EN_NSTR ? ((float)str - 6.0f) * (1.0f / 6.0f) * 0.42f : 0.0f;
        v->gl = 0.62f * (1.0f - p);
        v->gr = 0.62f * (1.0f + p);
    }
    v->vph = 0.0f;
    v->vinc = (4.3f + 1.2f * frand()) / EN_SR;
    v->vdep = flags & F_YURI ? 0.42f * pf(P_YURI) : 0.0f;
    v->vamt = -0.35f;                            /* (the shake begins after the attack) */
    v->lvl = 1.0f;
    v->gate = gate;
    v->note = (uint8_t)note;
    v->str = (uint8_t)str;
    v->on = 1;
    v->player = (uint8_t)(str >= EN_NSTR);
    v->part = (uint8_t)part;
    v->damped = 0;
    v->age = gv_clock++;
    {
        volatile en_logn_t *l = &EN_LOG[en_log_w % EN_NLOG];
        l->on = en_now_ms ? en_now_ms : 1u;
        l->off = 0u;
        l->tau = (uint16_t)fm_minf(t60 * (1000.0f / 6.9078f), 60000.0f);
        l->note = (uint8_t)note;
        l->vel = (uint8_t)(vel * 127.0f);
        l->str = (uint8_t)str;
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
    for (i = 0; i < NV; i++)
        if (gv[i].on && gv[i].player && gv[i].note == note && gv[i].gate < 0)
            damp(&gv[i], 0.35f);
}
static void bend_to(int str, float to, float t)  /* the left hand moves on a ringing string: there in about 3 t s */
{
    int i;
    for (i = 0; i < NV; i++)
        if (gv[i].on && !gv[i].player && !gv[i].damped && gv[i].str == str) {
            gv[i].bt = to;
            gv[i].bk = 1.0f / (t * EN_SR);
        }
}

/* ------------------------------------------------------------- outdoors --- */
/* The garden beyond the room (KANKYO's field, made quieter): a brook, birds far off, bell crickets, the wind, by
 * season. No single clicks: every sound has a slow edge. */
enum { FC_BROOK, FC_BIRD, FC_CRICK, FC_WIND, FC_N };
static const float SEASON_LV[4][FC_N] = {
    {0.8f, 1.0f, 0.0f, 0.15f}, {1.0f, 0.6f, 0.0f, 0.0f}, {0.35f, 0.0f, 1.0f, 0.4f}, {0.3f, 0.0f, 0.0f, 0.9f}};
typedef struct {                                 /* a syllable: ms, from Hz, to Hz, level %, the gap after (10 ms) */
    uint16_t ms, f0, f1;
    uint8_t amp, gap;
} syl_t;
static const syl_t S_WARBLER[] = {{850, 1080, 1160, 80, 18}, {110, 1500, 2150, 70, 4}, {90, 2500, 2250, 70, 3},
                                  {420, 2950, 1850, 85, 0}};
static const syl_t S_WHITEEYE[] = {{45, 4300, 3700, 60, 3}, {50, 3600, 4400, 60, 3}, {40, 4500, 3900, 60, 3},
                                   {55, 3800, 4600, 65, 3}, {45, 4400, 3600, 60, 3}, {60, 3700, 4300, 60, 0}};
static const syl_t S_DOVE[] = {{380, 560, 520, 80, 12}, {300, 560, 500, 70, 30}, {380, 600, 540, 80, 12},
                               {320, 600, 520, 70, 0}};
static struct {
    float g, lv[FC_N];
    float b_lo[2], b_bd[2], b_f, b_ft, b_a, b_at;
    int32_t b_next, bub_next;
    struct {
        float ph, inc, rise, a, t, dt, pl, pr;
    } bub[4];
    const syl_t *song;
    int nsyl, si;
    int32_t st, slen, sgap, bird_next;
    float bph, bamp, bpl, bpr;
    struct {
        float ph, inc, aph, ainc, a, env, pl, pr;
        int32_t t, len, next;
    } cr[2];
    float w_lo[2], w_bd[2], gust, gust_t;
    int32_t w_next;
} fd;
static float rnd(void) { return (float)(xs(&nrng) >> 8) * (1.0f / 16777216.0f); }
static inline float wrap1(float x) { return x >= 1.0f ? x - 1.0f : x; }
static int32_t secs(float s) { return (int32_t)(s * EN_SR); }
static void fd_pan(float *pl, float *pr, float p)
{
    *pl = 0.5f - 0.5f * p;
    *pr = 0.5f + 0.5f * p;
}
static void fd_init(void)
{
    int i;
    __builtin_memset(&fd, 0, sizeof fd);
    fd.b_f = fd.b_ft = 1000.0f;
    fd.b_a = fd.b_at = 0.8f;
    fd.bird_next = secs(7.0f);
    for (i = 0; i < 2; i++)
        fd.cr[i].next = secs(1.5f + 0.7f * (float)i);
}
static void bird_start(int season)
{
    if (season == 1) {
        fd.song = S_DOVE;
        fd.nsyl = NA(S_DOVE);
        fd.bamp = 0.04f;
    } else if (rnd() < 0.5f) {
        fd.song = S_WARBLER;
        fd.nsyl = NA(S_WARBLER);
        fd.bamp = 0.025f + 0.012f * rnd();
    } else {
        fd.song = S_WHITEEYE;
        fd.nsyl = NA(S_WHITEEYE);
        fd.bamp = 0.010f + 0.006f * rnd();
    }
    fd.si = 0;
    fd.st = 0;
    fd.slen = secs((float)fd.song[0].ms * 0.001f);
    fd.sgap = 0;
    fd_pan(&fd.bpl, &fd.bpr, rnd() * 1.6f - 0.8f);
}

static float bufl[BLK], bufr[BLK], bufm[BLK], fl[BLK], fr[BLK];
static float room_gs = 1.0f;
static void render_field(uint32_t n)
{
    uint32_t j;
    int i, c, season = en_season & 3;
    float tg = (en_playing ? 1.0f : 0.0f) * pf(P_OUT) * 1.1f, g0 = fd.g, dg;
    fd.g += (tg - fd.g) * fm_minf((float)n / (EN_SR * 0.7f), 1.0f);
    if (fd.g < 1e-4f && tg == 0.0f) {
        fd.g = 0.0f;
        return;
    }
    dg = (fd.g - g0) / (float)n;
    for (c = 0; c < FC_N; c++)
        fd.lv[c] += (SEASON_LV[season][c] - fd.lv[c]) * fm_minf((float)n / (EN_SR * 3.0f), 1.0f);
    for (j = 0; j < n; j++)
        fl[j] = fr[j] = 0.0f;
    if (fd.lv[FC_BROOK] > 1e-3f) {
        float F, a;
        if ((fd.b_next -= (int32_t)n) <= 0) {
            fd.b_ft = 500.0f + 900.0f * rnd();
            fd.b_at = 0.55f + 0.45f * rnd();
            fd.b_next = secs(0.4f + 0.9f * rnd());
        }
        fd.b_f += (fd.b_ft - fd.b_f) * fm_minf((float)n / (EN_SR * 0.18f), 1.0f);
        fd.b_a += (fd.b_at - fd.b_a) * fm_minf((float)n / (EN_SR * 0.3f), 1.0f);
        F = 2.0f * fm_sinf(FM_PI * fd.b_f / EN_SR);
        a = fd.b_a * 0.045f * fd.lv[FC_BROOK];
        for (i = 0; i < 2; i++) {
            float lo = fd.b_lo[i], bd = fd.b_bd[i], *o = i ? fr : fl, F2 = F * (i ? 1.13f : 1.0f);
            for (j = 0; j < n; j++) {
                float hp = noise() - lo - 1.3f * bd;
                bd += F2 * hp;
                lo += F2 * bd;
                o[j] += bd * a;
            }
            fd.b_lo[i] = fm_flush(lo);
            fd.b_bd[i] = fm_flush(bd);
        }
        if ((fd.bub_next -= (int32_t)n) <= 0) {  /* a bubble: a short round tone, rising */
            for (i = 0; i < 4 && fd.bub[i].a > 0.0f; i++)
                ;
            if (i < 4) {
                float dur = 0.05f + 0.07f * rnd();
                fd.bub[i].ph = fd.bub[i].t = 0.0f;
                fd.bub[i].inc = 420.0f * fm_exp2f(1.6f * rnd()) / EN_SR;
                fd.bub[i].rise = fm_exp2f((0.3f + 0.5f * rnd()) / (dur * EN_SR));
                fd.bub[i].dt = 1.0f / (dur * EN_SR);
                fd.bub[i].a = 0.006f + 0.014f * rnd();
                fd_pan(&fd.bub[i].pl, &fd.bub[i].pr, rnd() * 1.4f - 0.7f);
            }
            fd.bub_next = secs(-fm_logf(rnd() + 1e-4f) * 0.2f);
        }
        for (i = 0; i < 4; i++) {
            float ph = fd.bub[i].ph, inc = fd.bub[i].inc, t = fd.bub[i].t, a2 = fd.bub[i].a * fd.lv[FC_BROOK];
            if (fd.bub[i].a <= 0.0f)
                continue;
            for (j = 0; j < n && t < 1.0f; j++) {
                float e = t * (1.0f - t) * 4.0f, o = fm_sin_turns(ph) * a2 * e * e;
                ph = wrap1(ph + inc);
                inc *= fd.bub[i].rise;
                t += fd.bub[i].dt;
                fl[j] += o * fd.bub[i].pl;
                fr[j] += o * fd.bub[i].pr;
            }
            fd.bub[i].ph = ph, fd.bub[i].inc = fm_minf(inc, 0.1f), fd.bub[i].t = t;
            if (t >= 1.0f)
                fd.bub[i].a = 0.0f;
        }
    }
    if (fd.lv[FC_BIRD] > 0.05f || fd.song) {
        if (!fd.song && (fd.bird_next -= (int32_t)n) <= 0)
            bird_start(season);
        for (j = 0; j < n && fd.song; j++) {
            const syl_t *s = &fd.song[fd.si];
            if (fd.sgap > 0) {
                if (--fd.sgap == 0) {
                    if (++fd.si >= fd.nsyl) {
                        fd.song = 0;
                        fd.bird_next = secs(16.0f + 34.0f * rnd());
                    } else {
                        fd.st = 0;
                        fd.slen = secs((float)fd.song[fd.si].ms * 0.001f);
                    }
                }
                continue;
            }
            {
                float x = (float)fd.st / (float)fd.slen, f = (float)s->f0 + (float)((int)s->f1 - (int)s->f0) * x, e, o;
                e = x < 0.2f ? x * 5.0f : x > 0.6f ? (1.0f - x) * 2.5f : 1.0f;
                o = fm_sin_turns(fd.bph) * fd.bamp * (float)s->amp * 0.01f * e * e;
                fd.bph = wrap1(fd.bph + f * (1.0f / EN_SR));
                fl[j] += o * fd.bpl;
                fr[j] += o * fd.bpr;
                if (++fd.st >= fd.slen)
                    fd.sgap = (int32_t)s->gap * 441 + 1;
            }
        }
    }
    if (fd.lv[FC_CRICK] > 1e-3f)                 /* bell crickets: a high ring, shimmering, on and off */
        for (i = 0; i < 2; i++) {
            float ph = fd.cr[i].ph, aph = fd.cr[i].aph, env = fd.cr[i].env, a, ek = 1.0f - tau(0.06f);
            if (fd.cr[i].len <= 0 && (fd.cr[i].next -= (int32_t)n) <= 0) {
                fd.cr[i].len = secs(0.6f + 0.7f * rnd());
                fd.cr[i].t = 0;
                fd.cr[i].inc = (3900.0f + 250.0f * rnd() + (float)i * 180.0f) / EN_SR;
                fd.cr[i].ainc = (24.0f + 10.0f * rnd()) / EN_SR;
                fd.cr[i].a = 0.0040f + 0.002f * rnd();
                fd_pan(&fd.cr[i].pl, &fd.cr[i].pr, i ? 0.6f : -0.45f);
                fd.cr[i].next = secs(1.0f + 3.0f * rnd());
            }
            if (fd.cr[i].len <= 0 && env < 1e-4f)
                continue;
            a = fd.cr[i].a * fd.lv[FC_CRICK];
            for (j = 0; j < n; j++) {
                float o;
                env += ((fd.cr[i].t < fd.cr[i].len ? 1.0f : 0.0f) - env) * ek;
                o = fm_sin_turns(ph) * (0.6f + 0.4f * fm_sin_turns(aph)) * env * a;
                ph = wrap1(ph + fd.cr[i].inc);
                aph = wrap1(aph + fd.cr[i].ainc);
                fd.cr[i].t++;
                fl[j] += o * fd.cr[i].pl;
                fr[j] += o * fd.cr[i].pr;
            }
            if (fd.cr[i].t >= fd.cr[i].len)
                fd.cr[i].len = 0;
            fd.cr[i].ph = ph, fd.cr[i].aph = aph, fd.cr[i].env = env;
        }
    if (fd.lv[FC_WIND] > 1e-3f) {
        float F, a;
        if ((fd.w_next -= (int32_t)n) <= 0) {
            fd.gust_t = 0.1f + 0.9f * rnd() * rnd();
            fd.w_next = secs(3.0f + 6.0f * rnd());
        }
        fd.gust += (fd.gust_t - fd.gust) * fm_minf((float)n / (EN_SR * 2.0f), 1.0f);
        F = 2.0f * fm_sinf(FM_PI * (190.0f + 480.0f * fd.gust) / EN_SR);
        a = fd.lv[FC_WIND] * 0.05f * (0.25f + 0.75f * fd.gust);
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
    }
    for (j = 0; j < n; j++) {                    /* (the Garden level: the room's smoothed one) */
        g0 += dg;
        bufl[j] += fl[j] * g0 * room_gs;
        bufr[j] += fr[j] * g0 * room_gs;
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
#define NEV 240
enum { E_PLUCK, E_BEND, E_HUSH, E_SCRAPE };
typedef struct {
    int32_t wait, gate;
    float vel, bend, t;                          /* a bend: to here (semitones), in about 3 t s */
    uint8_t type, note, used, role, str, flags;
} ev_t;
static ev_t evq[NEV];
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
            return e;
        }
    return 0;
}

/* ------------------------------------------------------------ the piece --- */
#define TPB 12                                   /* ticks a beat */
enum { O_NONE, O_YURI, O_PRESS, O_TSUKI, O_PULL, O_ACCEL };
enum { M_PLAIN, M_ORN, M_FILL, M_SYNC, M_PEDAL };  /* how a phrase is varied */
enum { S_TUNE, S_GEST, S_LINK, S_ARP, S_FIN };
typedef struct {
    uint8_t t, d, s, pr, orn;                    /* tick, length, string (1..13), press, O_* */
} nt_t;
typedef struct {
    const char *src, *low;
    uint8_t kind, nb, mode, lmode, sec, pass, last, len;   /* len: a gesture's ticks */
    float tempo, lev;
} seg_t;
#define NSEG 80
static seg_t seg[NSEG];
static int nseg, seg_body, seg_end;              /* the body: seg_body .. seg_end - 1 (Repeat goes round it) */
static struct {
    int idiom, tun, meter, tbar, rsize;
    const tune_t *tn;
    int swap;                                    /* a dan's companion theme leads */
    int si, bar, nbar;                           /* the segment, the bar in it, the bars so far */
    int apat, flo;                               /* the arpeggio's pattern; phrases since a flourish */
    float drift;
} pc;
static int last_tune = -1;

static int s_of(char c) { return c >= '1' && c <= '9' ? c - '0' : c >= 'a' && c <= 'd' ? c - 'a' + 10 : 0; }
static int d_of(char c)
{
    switch (c) {
    case 'w': return 48;
    case 'j': return 36;
    case 'h': return 24;
    case 'k': return 18;
    case 'q': return 12;
    case 'i': return 9;
    case 'e': return 6;
    case 't': return 4;
    case 's': return 3;
    default: return 0;
    }
}
/* bar b of a tune: its notes (up to max), its length in ticks; -1 if it cannot be read */
static int read_bar(const char *p, int b, nt_t *n, int max, int *len)
{
    int k = 0, t = 0;
    while (b > 0 && *p)
        if (*p++ == '|')
            b--;
    *len = 0;
    while (*p && *p != '|') {
        int s, pr = 0, d, orn = O_NONE;
        if (*p == ' ') {
            p++;
            continue;
        }
        s = s_of(*p);
        if (!s && *p != '-')
            return -1;
        p++;
        if (*p == '+' || *p == '#')
            pr = *p++ == '+' ? 1 : 2;
        if (!(d = d_of(*p)))
            return -1;
        p++;
        for (; *p && *p != ' ' && *p != '|'; p++)
            switch (*p) {
            case '~': orn = O_YURI; break;
            case '/': orn = O_PRESS; break;
            case 'n': orn = O_TSUKI; break;
            case 'v': orn = O_PULL; break;
            case '@': orn = O_ACCEL; break;
            default: return -1;
            }
        if (s && k < max) {
            n[k].t = (uint8_t)t, n[k].d = (uint8_t)d, n[k].s = (uint8_t)s, n[k].pr = (uint8_t)pr, n[k].orn = (uint8_t)orn;
            k++;
        }
        t += d;
    }
    *len = t;
    return k;
}

/* the bar's time: samples from its start to a tick, the bar slowing through (rit) */
static float bar_spt, bar_rit;
static int blen;
static int32_t pause_n;                          /* the ma after it: samples */
static int32_t at_tick(float t) { return (int32_t)((t + bar_rit * t * t / (2.0f * (float)blen)) * bar_spt); }
static int32_t ms_s(float ms) { return (int32_t)(ms * 44.1f); }
static int32_t hum(float ms) { return (int32_t)((frand() * 2.0f - 1.0f) * ms * 44.1f); }
static float loud(float x)                       /* lo .. hi by Dynamics, x 0..1 the music's level here */
{
    float d = pf(P_DYN), lo = 0.30f - 0.12f * d, hi = lo + 0.18f + 0.48f * d;
    return fm_clampf(lo + (hi - lo) * x, 0.05f, 1.0f) * (0.95f + 0.10f * frand());
}

static int press_iv(int s)                       /* the press that brings string s to the next one's pitch: 0 too far */
{
    int iv = s < EN_NSTR ? tune_n[s] - tune_n[s - 1] : 0;
    return iv >= 1 && iv <= 2 ? iv : 0;
}
static void bend_ev(int32_t at, int s, float to, float t)
{
    ev_t *e = sched(E_BEND, at);
    if (!e)
        return;
    e->str = (uint8_t)(s - 1);
    e->bend = to;
    e->t = t;
}
/* the notes this bar has already: nothing that accompanies may ask a string for a second note at the same moment, or
 * strike a semitone against one */
static struct {
    float t;
    uint8_t s, n;
} occ[64];
static int nocc;
/* a note of string s (1..13), pressed pr semitones, len ticks long to the music (it rings on) */
static void put(float tick, int s, int pr, float vel, float len, int role, int orn, int flags, int32_t extra)
{
    int32_t a = at_tick(tick) + extra, g = at_tick(tick + len) - at_tick(tick);
    ev_t *e;
    int iv;
    if (s < 1 || s > EN_NSTR)
        return;
    if (role != R_FLO) {
        int i, note = tune_n[s - 1] + pr;
        for (i = 0; i < nocc && role == R_LOW; i++) {
            int df = iabs((int)occ[i].n - note);
            if (fm_fabsf(occ[i].t - tick) < 2.5f && (occ[i].s == s || df == 1 || df == 13))
                return;
        }
        if (nocc < 64)
            occ[nocc].t = tick, occ[nocc].s = (uint8_t)s, occ[nocc++].n = (uint8_t)note;
    }
#ifdef EN_HOST
    if (en_dbg_note)
        en_dbg_note(pc.nbar, tick, tune_n[s - 1] + pr, vel, role, len, s, pr);
#endif
    if (!(e = sched(E_PLUCK, a)))
        return;
    a = a < 0 ? 0 : a;
    e->note = tune_n[s - 1];
    e->str = (uint8_t)(s - 1);
    e->vel = vel;
    e->bend = (float)pr;
    e->role = (uint8_t)role;
    e->gate = flags & F_SHORT ? ms_s(480.0f) : 0;
    if (orn == O_YURI)
        flags |= F_YURI;
    if (pr && frand() < pf(P_BEND))
        flags |= F_SCOOP;
    e->flags = (uint8_t)flags;
    if (pr)                                      /* the hand lets the string back as the note ends */
        bend_ev(a + g - ms_s(20.0f), s, 0.0f, 0.03f);
    else if (orn == O_PULL || ((orn == O_PRESS || orn == O_TSUKI) && !press_iv(s))) {
        bend_ev(a + (int32_t)(0.40f * (float)g), s, -0.65f, 0.045f);   /* pulled toward the bridge and let back */
        bend_ev(a + (int32_t)(0.40f * (float)g) + ms_s(210.0f), s, 0.0f, 0.05f);
    } else if (orn == O_PRESS) {
        iv = press_iv(s);
        bend_ev(a + (int32_t)(0.42f * (float)g), s, (float)iv, 0.045f);
        bend_ev(a + (int32_t)(0.90f * (float)g), s, 0.0f, 0.06f);
    } else if (orn == O_TSUKI) {
        iv = press_iv(s);
        bend_ev(a + (int32_t)(0.30f * (float)g), s, (float)iv, 0.02f);
        bend_ev(a + (int32_t)(0.30f * (float)g) + ms_s(150.0f), s, 0.0f, 0.03f);
    }
}
static int octave(int s) { return s > 5 && tune_n[s - 1] - tune_n[s - 6] == 12; }   /* five strings down */

static nt_t bn[16];                              /* the bar's tune */
static int bk;
/* may an accompanying note of string s sound at tick t: not on a string the tune holds, nor a semitone from it */
static int acc_ok(float t, int s)
{
    int i;
    if (s < 1 || s > EN_NSTR)
        return 0;
    for (i = 0; i < bk; i++)
        if (t >= (float)bn[i].t - 0.5f && t < (float)(bn[i].t + bn[i].d)) {
            int df = iabs(tune_n[bn[i].s - 1] + bn[i].pr - tune_n[s - 1]);
            if (bn[i].s == s || df == 1 || df == 13)
                return 0;
        }
    return 1;
}
static void acc(float t, int s, float vel, float len, int role, int flags)
{
    if (acc_ok(t, s))
        put(t, s, 0, vel, len, role, O_NONE, flags, hum(5.0f));
}

/* a flourish into the next phrase, ending as it begins (string to; at: samples from the bar's start) */
static void flourish(int to, int32_t at)
{
    int kind = tirand(pc.idiom == ID_FLOW ? 2 : pc.idiom == ID_DAN || pc.idiom == ID_FREE ? 5 : 4), k, n;
    float x = loud(0.15f);
    if (to < 1)
        to = 8;
    if (kind == 4) {                             /* sha-sha: the pick scraped along a string, twice */
        ev_t *e;
        for (k = 0; k < 2; k++)
            if ((e = sched(E_SCRAPE, at - ms_s(k ? 330.0f : 640.0f))) != 0) {
                e->vel = x;
                e->str = (uint8_t)k;
            }
        return;
    }
    if (kind == 1 && to > 5) {                   /* up, to the string below the note */
        int from = to - 7 < 2 ? 2 : to - 7;
        n = to - from;
        for (k = 0; k < n; k++)
            put((float)blen, from + k, 0, x * (0.55f + 0.45f * (float)k / (float)n), 4.0f, R_FLO, O_NONE,
                F_SHORT | F_SOFT, at - at_tick((float)blen) - ms_s(38.0f * (float)(n - k)));
        return;
    }
    n = 13 - to;                                 /* nagashi: down from the top; sararin: after a shake of two strings */
    if (n > 8)
        n = 8;
    if (n < 4)
        n = 4;
    for (k = 0; k < n; k++) {
        float u = (float)(n - k);
        put((float)blen, 13 - k, 0, x * (0.6f + 0.4f * (float)k / (float)n), 4.0f, R_FLO, O_NONE, F_SHORT | F_SOFT,
            at - at_tick((float)blen) - ms_s(34.0f * u + 1.6f * u * u));
    }
    if (kind == 2) {
        float t0 = 34.0f * (float)n + 1.6f * (float)(n * n);
        for (k = 1; k <= 6; k++)
            put((float)blen, k & 1 ? 12 : 13, 0, x * (0.75f - 0.07f * (float)k), 2.0f, R_FLO, O_NONE, F_SHORT | F_SOFT,
                at - at_tick((float)blen) - ms_s(t0 + 82.0f * (float)k));
    }
}

/* the low strings under a bar: c1 on the first beat, c2 on the third; lm how full */
static int under(float t, int s)                 /* string s lies under the tune at t */
{
    int i;
    for (i = 0; i < bk; i++)
        if (t >= (float)bn[i].t - 0.5f && t < (float)(bn[i].t + bn[i].d) && bn[i].s <= s + 1)
            return 0;
    return 1;
}
static void low_bar(const char *l, int lm, float lev)
{
    int a = s_of(l[0]), b = s_of(l[1]), h = 24;
    float v = loud(0.32f + 0.3f * lev);
    if (a)
        acc(0.0f, a, v, 36.0f, R_LOW, 0);
    if (b)
        acc((float)h, b, v * 0.85f, 24.0f, R_LOW, 0);
    if (!a || lm <= 0 || tune_n[a + 4] - tune_n[a - 1] != 12)
        return;
    if (lm == 1) {                               /* its octave, answering */
        if (!b && under((float)h, a + 5))
            acc((float)h, a + 5, v * 0.66f, 24.0f, R_LOW, F_SOFT);
    } else if (pc.meter == 3) {
        acc(12.0f, a + 5, v * 0.62f, 12.0f, R_LOW, F_SOFT);
        acc(24.0f, a + 5, v * 0.52f, 12.0f, R_LOW, F_SOFT);
    } else {
        acc(18.0f, a + 5, v * 0.62f, 18.0f, R_LOW, F_SOFT);
        acc(36.0f, a, v * 0.62f, 12.0f, R_LOW, F_SOFT);
    }
}

/* the left hand's arpeggio on four strings */
static void arp_bar(const char *l, int pat, int lm, int end, float lev)
{
    static const uint8_t P4[3][8] = {{0, 1, 2, 3, 2, 1, 2, 1}, {0, 1, 2, 3, 1, 2, 3, 2}, {0, 2, 1, 3, 2, 1, 3, 1}};
    static const uint8_t P3[3][6] = {{0, 1, 2, 3, 2, 1}, {0, 2, 1, 3, 2, 1}, {0, 1, 2, 1, 3, 2}};
    int i, n = blen / 6, four = blen >= 48;
    for (i = 0; i < n; i++) {
        int ix = four ? P4[pat % 3][i % 8] : P3[pat % 3][i % 6];
        float v = loud(i == 0 ? 0.34f + 0.25f * lev : (i % 2 ? 0.0f : 0.08f) + 0.16f * lev);
        if (lm <= 0 && (i & 1))                  /* sparse: a note a beat */
            continue;
        if (lm <= 0)
            ix = four ? i / 2 : (i / 2 == 0 ? 0 : i / 2 + 1);
        if (i > n - (end ? (four ? 4 : 3) : lm == 1 ? 1 : 0) - 1)   /* a breath before the bar, a longer one at a phrase's end */
            continue;
        acc((float)(i * 6), s_of(l[ix]), v, 6.0f, R_LOW, i ? F_SOFT : 0);
    }
}

static int first_string(const seg_t *g, int b)   /* the note the next bar starts on (0: a rest, or none) */
{
    nt_t n[16];
    int len, k;
    if (g->kind != S_TUNE && g->kind != S_LINK && g->kind != S_GEST)
        return 0;
    k = read_bar(g->src, b, n, 16, &len);
    return k > 0 && n[0].t == 0 ? n[0].s : 0;
}

/* a bar of a tune, varied by the segment's mode */
static void tune_bar(const seg_t *g, int b)
{
    float full = pf(P_FULL), arch = 0.14f * (1.0f - fm_fabsf((float)(b & 3) * (2.0f / 3.0f) - 1.0f));
    int len, i, k, ns, last_end, mode = g->mode, end = (b & 3) == 3;
    nt_t src[16];
    k = read_bar(g->src, b, src, 16, &len);
    for (i = 0; i < k; i++) {                    /* clipped to the bar (a link in three) */
        if (src[i].t >= blen) {
            k = i;
            break;
        }
        if (src[i].t + src[i].d > blen)
            src[i].d = (uint8_t)(blen - src[i].t);
    }
    ns = b + 1 < g->nb ? first_string(g, b + 1) : pc.si + 1 < nseg ? first_string(g + 1, 0) : 0;
    if (mode == M_SYNC)                          /* the second and fourth beats come early */
        for (i = 1; i < k; i++)
            if ((src[i].t == 12 || src[i].t == 36) && src[i].d >= 12 && src[i - 1].d >= 12 &&
                src[i - 1].t + src[i - 1].d == src[i].t) {
                src[i - 1].d = (uint8_t)(src[i - 1].d - 6);
                src[i].t = (uint8_t)(src[i].t - 6);
                src[i].d = (uint8_t)(src[i].d + 6);
            }
    for (i = 0; i < k; i++)                      /* the tune as the accompaniment must know it */
        bn[i] = src[i];
    bk = k;
    last_end = 0;
    for (i = 0; i < k; i++) {
        nt_t *q = &src[i];
        int nx = i + 1 < k ? src[i + 1].s : (end ? 0 : ns), orn = q->orn, flags = 0;
        float x = g->lev + arch + (q->t == 0 ? 0.12f : q->t % 24 == 0 ? 0.05f : q->t % 12 ? -0.08f : 0.0f) +
                  (q->d >= 24 ? 0.05f : 0.0f), v;
        int role = q->s <= 3 ? R_LOW : R_MEL;
        last_end = q->t + q->d;
        if (orn == O_NONE && q->d >= 12 && mode != M_PLAIN && trand() < 0.45f * pf(P_BEND)) {
            if (q->d >= 24)                      /* the left hand's colour, where a player has time for it */
                orn = trand() < 0.6f ? O_TSUKI : O_PULL;
            else if (nx == q->s - 1)
                orn = O_PULL;
            else if (nx == q->s + 1 && press_iv(q->s))
                orn = O_TSUKI;
        } else if (orn == O_YURI && q->d >= 24 && pf(P_BEND) > 0.0f && trand() < 0.30f * pf(P_BEND))
            orn = press_iv(q->s) && q->d >= 36 ? O_PRESS : O_PULL;
        v = loud(x);
        put((float)q->t, q->s, q->pr, v, (float)q->d, role, orn, flags, hum(4.0f));
        /* octave pairs (awase-zume): on the strong beats of an adorned phrase */
        if (mode != M_PLAIN && mode != M_PEDAL && !q->pr && q->t % 24 == 0 && q->d >= 12 && octave(q->s) &&
            trand() < (mode == M_ORN ? 0.45f + 0.4f * full : 0.25f * full))
            put((float)q->t, q->s - 5, 0, v * 0.72f, (float)q->d, R_LOW, O_NONE, 0, -ms_s(9.0f));
        /* filling in: a repeat or the string between, or a falling kororin into the next note */
        if (mode == M_FILL && !q->pr && q->t % 12 == 0 && trand() < 0.25f + 0.7f * full) {
            float fv = loud(x - 0.22f);
            if (q->d == 12 && nx) {
                int m = nx == q->s || iabs(nx - q->s) == 1 ? q->s : nx + (nx > q->s ? -1 : 1);
                put((float)q->t + 6.0f, m, 0, fv, 6.0f, R_MEL, O_NONE, m == q->s ? F_SOFT : 0, hum(4.0f));
            } else if (q->d >= 24 && nx && nx + 2 <= EN_NSTR && nx + 1 != q->s) {
                float t = (float)(q->t + q->d - 12);
                put(t, nx + 2, 0, fv, 9.0f, R_FLO, O_NONE, F_SHORT, hum(3.0f));
                put(t + 9.0f, nx + 1, 0, fv * 0.85f, 3.0f, R_FLO, O_NONE, F_SHORT, hum(3.0f));
            }
        }
        if (mode == M_PEDAL && q->t % 12 == 0 && q->d >= 12) {
            int j;
            for (j = 6; j < q->d && j < 24; j += 12)
                acc((float)(q->t + j), PEDAL[pc.tun], loud(g->lev - 0.3f), 6.0f, R_LOW, F_SOFT);
        }
    }
    if (g->low) {
        if (pc.idiom == ID_FLOW)
            arp_bar(g->low + b * 5, pc.apat + (g->sec == 'B'), g->lmode, end, g->lev);
        else
            low_bar(g->low + b * 3, g->lmode, g->lev);
    }
    if (end && blen - last_end >= 12 && !(g->last && b == g->nb - 1)) {   /* the rest at a phrase's end */
        float p = (0.08f + 0.42f * full) * (mode == M_PLAIN ? 0.5f : 1.0f) * (b == g->nb - 1 ? 1.4f : 0.8f);
        pc.flo++;
        if (pc.flo >= 2 && trand() < p) {
            flourish(ns, at_tick((float)blen) + pause_n);
            pc.flo = 0;
        }
    }
}

/* a free gesture: its own length, no beat to keep; again, with octaves and a flourish before it */
static void gest_bar(const seg_t *g)
{
    int len, i, k = read_bar(g->src, 0, bn, 16, &len);
    bk = k;
    for (i = 0; i < k; i++) {
        nt_t *q = &bn[i];
        float u = (float)i / (float)(k > 1 ? k - 1 : 1), v = loud(g->lev + 0.22f * (1.0f - fm_fabsf(2.0f * u - 0.8f)));
        int orn = q->orn, role = q->s <= 3 ? R_LOW : R_MEL;
        if (orn == O_ACCEL) {                    /* faster and faster, swelling, then dying away */
            float t = 0.0f, iv = 11.0f, d = (float)q->d - 5.0f;
            while (t < d) {
                float w = t / d, e = w < 0.6f ? 0.35f + 0.65f * w / 0.6f : 1.0f - 0.8f * (w - 0.6f) / 0.4f;
                put((float)q->t + t, q->s, 0, v * (0.35f + 0.6f * e), iv, role, O_NONE, 0, hum(2.0f));
                t += iv;
                iv = fm_maxf(iv * 0.82f, 2.0f);
            }
            continue;
        }
        if (orn == O_YURI && q->d >= 24 && trand() < 0.55f * pf(P_BEND))
            orn = press_iv(q->s) && trand() < 0.6f ? O_PRESS : O_PULL;
        else if (orn == O_NONE && q->d >= 12 && trand() < 0.4f * pf(P_BEND))
            orn = i + 1 < k && bn[i + 1].s == q->s - 1 ? O_PULL : O_TSUKI;
        put((float)q->t, q->s, q->pr, v, (float)q->d, role, orn, 0, hum(12.0f));
        if (g->mode != M_PLAIN && q->d >= 24 && octave(q->s) && trand() < 0.6f)
            put((float)q->t, q->s - 5, 0, v * 0.7f, (float)q->d, R_LOW, O_NONE, 0, -ms_s(14.0f));
    }
    if (++pc.flo >= 2 && !g->last && trand() < (pc.idiom == ID_SONG ? 0.45f : 0.22f) + 0.45f * pf(P_FULL)) {
        flourish(pc.si + 1 < nseg ? first_string(g + 1, 0) : 0, at_tick((float)blen) + pause_n);
        pc.flo = 0;
    }
}

/* the last chord: the low string, the final note, its octave; a flowing piece rolls its last arpeggio */
static int final_of(const char *src, int nb)
{
    nt_t n[16];
    int len, k = read_bar(src, nb - 1, n, 16, &len);
    return k > 0 ? n[k - 1].s : 5;
}
static void fin_bar(const seg_t *g)
{
    int f = final_of(g->src, 8), up = f + 5 <= EN_NSTR && octave(f + 5) ? f + 5 : 0;
    float v = loud(g->lev);
    bk = 0;
    if (pc.idiom == ID_FLOW) {
        int i;
        for (i = 0; i < 4; i++)
            put((float)i * 5.0f, s_of(g->low[35 + i]), 0, v * (0.9f - 0.08f * (float)i), 24.0f, R_LOW, O_NONE, 0, 0);
        put(22.0f, f, 0, v * 0.8f, 26.0f, R_MEL, O_YURI, 0, 0);
        return;
    }
    put(0.0f, s_of(g->low[21]), 0, v, 48.0f, R_LOW, O_NONE, 0, 0);
    put(12.0f, f, 0, v * 0.85f, 36.0f, f <= 3 ? R_LOW : R_MEL, O_NONE, 0, 0);
    if (up)
        put(24.0f, up, 0, v * 0.62f, 24.0f, R_MEL, O_YURI, 0, 0);
}

/* the plan: segments until the piece is long enough. Lengths are reckoned with the average ma */
static float plan_s;
static float ma_s(const seg_t *g, int b, float beat)   /* the rest after bar b: seconds */
{
    float m = pf(P_MA);
    int end = b == g->nb - 1;
    if (g->kind == S_GEST)
        return pc.idiom == ID_FREE ? 0.8f + 4.4f * m : (0.6f + 1.4f * m) * beat;
    if (g->kind == S_LINK || g->kind == S_ARP || g->kind == S_FIN || (b & 3) != 3)
        return 0.0f;
    switch (pc.idiom) {
    case ID_SONG: return (end ? 2.6f : 1.4f) * m * beat;
    case ID_DAN: return (end ? 2.2f : 0.6f) * m * beat;
    default: return (end ? 1.6f : 0.0f) * m * beat;
    }
}
static seg_t *add(int kind, const char *src, const char *low, int nb, int mode, int lmode, int sec, int pass, float tempo,
                  float lev)
{
    seg_t *g = &seg[nseg < NSEG ? nseg : NSEG - 1];
    nt_t n[16];
    int len = 48, b;
    float beat = 60.0f / ((float)par[P_TEMPO] * tempo);
    g->kind = (uint8_t)kind, g->src = src, g->low = low, g->nb = (uint8_t)nb, g->mode = (uint8_t)mode;
    g->lmode = (uint8_t)lmode, g->sec = (uint8_t)sec, g->pass = (uint8_t)pass, g->tempo = tempo, g->lev = lev, g->last = 0;
    if (kind == S_GEST)
        read_bar(src, 0, n, 16, &len);
    else if (kind != S_FIN)
        len = pc.tbar;
    g->len = (uint8_t)len;
    for (b = 0; b < nb; b++)
        plan_s += (float)len * beat * (1.0f / (float)TPB) + ma_s(g, b, beat);
    if (nseg < NSEG)
        nseg++;
    return g;
}
static int low_mode(int base)                    /* by Fullness */
{
    int m = base + (par[P_FULL] >= 75) - (par[P_FULL] < 30);
    return m < 0 ? 0 : m > 2 ? 2 : m;
}

static void plan(void)
{
    const tune_t *t = pc.tn;
    const char *const *G = GEST[pc.tun];
    float want = (float)LEN_MIN[par[P_LENGTH] < 0 ? 0 : par[P_LENGTH] > 4 ? 4 : par[P_LENGTH]] * 60.0f *
                 (0.9f + 0.2f * trand());
    float unit = 0.0f, open_s;
    int i, parts = 0;
    nseg = 0;
    plan_s = 0.0f;
    want -= 14.0f;                               /* (the close and its ringing) */
    if (pc.idiom == ID_SONG || pc.idiom == ID_FLOW) {
        static const uint8_t OP[4] = {0, 1, 5, 4};
        int flow = pc.idiom == ID_FLOW;
        i = tirand(flow ? 5 : 6);                /* the opening: a gesture, an interlude's bars, or the arpeggio alone */
        if (i < 4)
            add(S_GEST, G[OP[i]], 0, 1, M_PLAIN, 0, 'I', 0, flow ? 0.85f : 0.9f, 0.35f);
        else if (flow)
            add(S_ARP, t->a, t->al, 2, M_PLAIN, 1, 'I', 0, 1.0f, 0.3f);
        else
            add(S_LINK, LINKS[pc.tun][i - 4], 0, 2, M_PLAIN, 0, 'I', 0, 0.95f, 0.35f);
        seg_body = nseg;
        open_s = plan_s;
        for (i = 0;; i++) {
            /* A plain, A adorned, B, A; an interlude; B adorned, A filled in; an interlude; and round again */
            static const uint8_t SEC[9] = {'A', 'A', 'B', 'A', 'K', 'B', 'A', 'K', 'A'};
            static const uint8_t MO[9] = {M_PLAIN, M_ORN, M_PLAIN, M_ORN, 0, M_ORN, M_FILL, 0, M_PLAIN};
            static const float LV[9] = {0.42f, 0.50f, 0.62f, 0.52f, 0.38f, 0.68f, 0.56f, 0.36f, 0.40f};
            int k = i % 9, m = MO[k];
            if (SEC[k] == 'K') {
                if (flow)
                    add(S_ARP, t->a, t->al, 2, M_PLAIN, low_mode(1), 'K', 0, 1.0f, LV[k]);
                else
                    add(S_LINK, LINKS[pc.tun][tirand(2)], 0, 2, M_PLAIN, 0, 'K', 0, 1.0f, LV[k]);
                continue;
            }
            if (flow && m == M_FILL)             /* (the arpeggio already fills a flowing piece) */
                m = M_ORN;
            add(S_TUNE, SEC[k] == 'A' ? t->a : t->b, SEC[k] == 'A' ? t->al : t->bl, 8, m,
                flow ? low_mode(k == 0 ? 1 : 1 + (k == 5 || k == 6)) : low_mode(k == 0 ? 0 : k == 6 ? 2 : 1), SEC[k], ++parts,
                flow ? 1.0f : SEC[k] == 'B' ? 1.05f : 1.0f, LV[k]);
            if (i == 0) {                        /* a slow piece leaves out the first repeat if time is short */
                unit = plan_s - open_s;
                if (unit * 4.0f > want + 18.0f)
                    i++;
            }
            if (SEC[k] == 'A' && i >= 3 && (plan_s >= want - 0.5f * unit || nseg > NSEG - 6))
                break;
        }
    } else if (pc.idiom == ID_DAN) {
        static const uint8_t MO[4] = {M_ORN, M_SYNC, M_FILL, M_PEDAL};
        int n;
        for (n = 4; n < 16; n++) {               /* how many dans: the pace rises by even steps, then falls back */
            nseg = 0;
            plan_s = 0.0f;
            if (n == 4)
                parts = tirand(3);               /* (now and then a gesture before the first) */
            if (parts == 0)
                add(S_GEST, G[tirand(2)], 0, 1, M_PLAIN, 0, 'I', 0, 0.85f, 0.35f);
            seg_body = nseg;
            for (i = 0; i < n; i++) {
                int last = i == n - 1, other = i >= 2 && !last && (i & 2) != 0;
                float u = n > 2 ? (float)i / (float)(n - 2) : 0.0f, tp = last ? 1.08f : 1.0f + 0.62f * u;
                other ^= pc.swap;
                add(S_TUNE, other ? t->b : t->a, other ? t->bl : t->al, 8, i == 0 ? M_PLAIN : last ? M_ORN : MO[(i - 1) & 3],
                    low_mode(i == 0 ? 0 : 1), 'D', i + 1, tp, last ? 0.45f : 0.40f + 0.32f * u);
            }
            if (plan_s >= want - 12.0f)
                break;
        }
        parts = n < 16 ? n : 15;
    } else {
        static const uint8_t OPEN[4] = {0, 5, 4, 0}, OR[3][10] = {
            {1, 5, 2, 3, 4, 1, 5, 0, 2, 1}, {5, 1, 3, 2, 0, 4, 5, 2, 1, 5}, {2, 1, 4, 5, 3, 0, 1, 2, 5, 1}};
        const uint8_t *o = OR[tirand(3)];
        int g0 = OPEN[tirand(4)], g1 = -1, k = 0;   /* (no gesture twice within three) */
        seg_body = 0;
        add(S_GEST, G[g0], 0, 1, M_PLAIN, 0, 'G', ++parts, 1.0f, 0.45f);
        for (i = 0; i < NSEG - 6; i++) {
            float w = plan_s / want;
            while (o[k % 10] == g0 || o[k % 10] == g1)
                k++;
            g1 = g0;
            g0 = o[k++ % 10];
            add(S_GEST, G[g0], 0, 1, i >= 4 ? M_ORN : M_PLAIN, 0, 'G', ++parts, 1.0f + 0.12f * fm_minf(w, 1.0f),
                0.36f + 0.34f * (w < 0.65f ? w / 0.65f : fm_maxf(2.8f - 2.8f * w, 0.0f)));
            if (plan_s >= want)
                break;
        }
        add(S_GEST, G[6], 0, 1, M_PLAIN, 0, 'G', ++parts, 0.88f, 0.32f);
    }
    seg_end = nseg;
    seg[nseg - 1].last = 1;
    if (pc.idiom != ID_FREE)                     /* (nb 1: its last note is the tune's, eight bars in) */
        add(S_FIN, seg[nseg - 1].src, seg[nseg - 1].low, 1, 0, 0, 'E', 0, 0.8f, 0.34f);
    en_npass = (uint8_t)parts;
    en_track_len_ms = (uint32_t)((plan_s + 9.0f) * 1000.0f);
}

static void new_piece(void)
{
    uint32_t seed;
    const style_t *s = sty(style_i);
    int i, k, cand[8], sh;
    en_track_no++;
    seed = en_track_rand(en_seed_base, en_track_no);
    en_track_seed = seed;
    trng = seed ^ ((uint32_t)style_i * 0x9E3779B1u) ^ 0x5bd1e995u;   /* each style its own piece from the same seed */
    if (!trng)
        trng = 1u;
    __builtin_memset(&pc, 0, sizeof pc);
    /* the season turns every other piece, from where the player's seed set it; the tuning goes with it */
    en_season = (uint8_t)(((en_track_rand(en_seed_base, 0x5EA50u) >> 5) + en_track_no / 2u) & 3u);
    pc.idiom = s->idiom;
    pc.rsize = s->room;
    for (i = 0; i < TU_N; i++)
        if (s->tuns >> SEASON_TUN[en_season][i] & 1u)
            break;
    if (i < TU_N - 1 && trand() < 0.25f)         /* (now and then its second choice) */
        for (k = i + 1; k < TU_N; k++)
            if (s->tuns >> SEASON_TUN[en_season][k] & 1u) {
                i = k;
                break;
            }
    pc.tun = SEASON_TUN[en_season][i];
    k = 0;
    for (i = 0; i < NA(TUNES) && k < 8; i++)     /* the tunes that fit; not the one just played, if there is another */
        if (TUNES[i].idiom == pc.idiom && TUNES[i].tun == pc.tun && (!s->meter || TUNES[i].meter == s->meter))
            cand[k++] = i;
    if (!k && pc.idiom != ID_FREE)
        for (i = 0; i < NA(TUNES) && k < 8; i++)
            if (TUNES[i].idiom == pc.idiom && TUNES[i].tun == pc.tun)
                cand[k++] = i;
    if (k) {
        i = tirand(k);
        if (k > 1 && cand[i] == last_tune)
            i = (i + 1) % k;
        last_tune = cand[i];
        pc.tn = &TUNES[cand[i]];
    }
    pc.meter = pc.tn ? pc.tn->meter : 4;
    pc.tbar = pc.meter * TPB;
    pc.apat = tirand(3);
    pc.swap = pc.idiom == ID_DAN && trand() < 0.5f;
    sh = s->shift + tirand(5) - 2;
    for (i = 0; i < EN_NSTR; i++) {
        tune_n[i] = (uint8_t)(TUN[pc.tun][i] + sh);
        en_str_note[i] = tune_n[i];
    }
    plan();
    en_key = (uint8_t)(tune_n[(pc.tn ? final_of(pc.swap ? pc.tn->b : pc.tn->a, 8) : final_of(GEST[pc.tun][6], 1)) - 1] % 12);
    en_tuning = (uint8_t)pc.tun;
    en_idiom = (uint8_t)pc.idiom;
    en_meter = (uint8_t)(pc.idiom == ID_FREE ? 0 : pc.meter);
    en_bpm = (uint8_t)par[P_TEMPO];
    en_track_ms = 0;
    pstart = en_now_ms;
    en_phase = PH_INTRO;
    en_section = 'I';
    en_pass = 0;
    en_tracks_played++;
}

/* -------------------------------------------------------------- render --- */
static float bar_left;                           /* samples to the next bar */
static int gap_left, ring_left;                  /* the close's ringing, the quiet after: samples */
static float fade = 1.0f, fade_t = 1.0f, fade_rate;
static int skipping;

static void compose(void)
{
    seg_t *g;
    float bpm, w;
    if (en_repeat_on && pc.si >= seg_end)
        pc.si = seg_body, pc.bar = 0;            /* repeat: the body again, no close */
    if (pc.si >= nseg) {
        en_phase = PH_END;
        ring_left = (int)(EN_SR * (5.0f + 3.0f * (float)pc.rsize * 0.01f));
        return;
    }
    g = &seg[pc.si];
    if (pc.nbar % 8 == 0)
        pc.drift = 0.02f * (trand() * 2.0f - 1.0f);
    bpm = (float)par[P_TEMPO] * g->tempo * (1.0f + pc.drift);
    blen = g->len;
    bar_spt = EN_SR * 60.0f / (bpm * (float)TPB);
    bar_rit = g->kind == S_FIN ? 0.35f : g->last && pc.bar == g->nb - 1 ? 0.28f : g->last && pc.bar == g->nb - 2 ? 0.10f :
              g->kind == S_GEST ? 0.12f : (pc.bar & 7) == 7 ? 0.10f : (pc.bar & 3) == 3 ? 0.05f : 0.0f;
    if (pc.idiom == ID_FLOW && !g->last && g->kind != S_FIN)
        bar_rit *= 0.6f;
    w = ma_s(g, pc.bar, 60.0f / bpm) * (pc.idiom == ID_FREE ? 0.7f + 0.6f * trand() : 0.85f + 0.3f * trand());
    pause_n = (int32_t)(w * EN_SR);
    en_bpm = (uint8_t)(bpm + 0.5f);
    en_section = g->sec;
    en_pass = g->pass;
    en_phase = (uint8_t)(g->sec == 'I' ? PH_INTRO : g->kind == S_FIN ? PH_END : PH_BODY);
#ifdef EN_HOST
    if (en_dbg_bar)
        en_dbg_bar(pc.nbar, g->sec, g->pass, g->mode, blen, bpm, w);
#endif
    nocc = 0;
    switch (g->kind) {
    case S_GEST: gest_bar(g); break;
    case S_FIN: fin_bar(g); break;
    case S_ARP: bk = 0, arp_bar(g->low + 5 * pc.bar, pc.apat, g->lmode, 0, g->lev); break;
    default: tune_bar(g, pc.bar); break;
    }
    if (w > 1.0f) {                              /* ma: the hand laid on the strings, softly, and silence */
        ev_t *e = sched(E_HUSH, at_tick((float)blen) + (int32_t)(0.30f * w * EN_SR));
        if (e)
            e->t = 0.35f + 0.12f * w;
    }
    bar_left += (float)(at_tick((float)blen) + pause_n);
    pc.nbar++;
    if (++pc.bar >= g->nb) {
        pc.bar = 0;
        pc.si++;
    }
}

static void quiet(void)
{
    int i;
    for (i = 0; i < NV; i++)
        gv[i].on = 0;
    for (i = 0; i < NEV; i++)
        evq[i].used = 0;
}

static void play_on(int on)
{
    int i;
    if (on && !en_playing) {
        en_playing = 1;
    } else if (!on && en_playing) {              /* resting: nothing new; the strings stilled */
        en_playing = 0;
        for (i = 0; i < NEV; i++)
            evq[i].used = 0;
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
                pluck(EN_NSTR, a, 0.0f, (float)b * (1.0f / 127.0f), -1, 3, F_YURI);
            else
                key_off_player(a);
            break;
        case C_PANIC: quiet(); break;
        }
    }
}

static float hp_l, hp_r, lev;
static float part_gs[4] = {1.0f, 1.0f, 1.0f, 1.0f};
static float vu_acc_l, vu_acc_r;
static uint32_t vu_n;
#define NBQ 5
static struct {                                  /* the box's resonances: band-pass biquads on the strings' sum */
    float b0, a1, a2, g, z1, z2;
} bq[NBQ];
static int body_v = -1;
static struct {                                  /* a scrape: noise through a ringing band sweeping along */
    int32_t t, n;
    float f0, f1, amp, y1, y2, pan;
} sq;

static void body_set(void)
{
    static const float F[NBQ] = {132.0f, 236.0f, 415.0f, 880.0f, 2300.0f}, Q[NBQ] = {5.0f, 7.0f, 6.0f, 4.0f, 1.8f};
    float sp = pf(P_BODY), G[NBQ];
    int i;
    G[0] = 0.75f - 0.35f * sp;                   /* an old soft box .. a new hard one */
    G[1] = 0.85f - 0.25f * sp;
    G[2] = 0.60f;
    G[3] = 0.22f + 0.30f * sp;
    G[4] = 0.14f + 0.30f * sp;
    for (i = 0; i < NBQ; i++) {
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
        part_gs[i] = 1.0f;
        en_part_peak[i] = 0.0f;
    }
    for (i = 0; i < 3; i++) {
        ap_d[i] = p;
        p += AP_N[i];
        ap_p[i] = 0;
    }
    for (i = 0; i < (int)(sizeof rv_buf / sizeof rv_buf[0]); i++)
        rv_buf[i] = 0.0f;
    for (i = 0; i < NBQ; i++)
        bq[i].z1 = bq[i].z2 = 0.0f;
    __builtin_memset(gv, 0, sizeof gv);
    __builtin_memset(gdl, 0, sizeof gdl);
    sq.n = 0;
    room_gs = 1.0f;
    hp_l = hp_r = lev = 0.0f;
    fd_init();
    quiet();
    style_i = 0;
    skipping = 0;
    fade = fade_t = 1.0f;
    gap_left = ring_left = 0;
    en_repeat_on = 0;
    en_track_no = 0;
    en_tracks_played = 0;
    en_notes_played = 0;
    last_tune = -1;
    body_set();
    new_piece();
    bar_left = EN_SR * 0.3f;
}

/* the strings: each voice's line, its part's level ramped across the block; the box */
static void render_strings(uint32_t n)
{
    int i, p;
    uint32_t j;
    static const float TRIM[ID_N] = {1.0f, 1.0f, 0.82f, 1.30f};   /* each idiom's level */
    const float lv = 0.40f, trim = TRIM[sty(style_i)->idiom % ID_N];
    float g1[4], tg[4], a = fm_minf((float)n / (0.03f * EN_SR), 1.0f), pk[4] = {0, 0, 0, 0}, bnd[EN_NSTR];
    int voices = 0;
    for (i = 0; i < EN_NSTR; i++)
        bnd[i] = 0.0f;
    tg[0] = mix_g(P_MEL), tg[1] = mix_g(P_LOW), tg[2] = mix_g(P_FLO), tg[3] = 1.0f;
    for (p = 0; p < 4; p++) {
        g1[p] = part_gs[p] + (tg[p] - part_gs[p]) * a;
        if (tg[p] == 0.0f && g1[p] < 1e-3f)
            g1[p] = 0.0f;
    }
    for (i = 0; i < NV; i++) {
        gv_t *v = &gv[i];
        float *d = gdl[i], L0, L1, dL, Lc, lp, c, g, am, gl, gr, dgl, dgr, m = 0.0f, b, ck, cl;
        uint16_t w;
        if (!v->on)
            continue;
        voices++;
        /* the bend: the hand's, the shake's, the pluck's own */
        b = v->bend + v->tw + (v->vdep > 0.0f && v->vamt > 0.0f ? v->vdep * v->vamt * (0.5f - 0.5f * fm_sin_turns(wrap1(v->vph + 0.25f))) : 0.0f);
        L0 = b != 0.0f ? v->len * fm_exp2f(-b * (1.0f / 12.0f)) : v->len;
        v->bend += (v->bt - v->bend) * fm_minf((float)n * v->bk, 1.0f);
        if (fm_fabsf(v->bt - v->bend) < 0.002f)
            v->bend = v->bt;
        v->tw = v->tw < 1e-3f ? 0.0f : v->tw * (1.0f - (float)n / (0.07f * EN_SR));
        v->vph += v->vinc * (float)n;
        v->vph -= fm_floorf(v->vph);
        v->vamt = fm_minf(v->vamt + (float)n / (0.9f * EN_SR), 1.0f);
        b = v->bend + v->tw + (v->vdep > 0.0f && v->vamt > 0.0f ? v->vdep * v->vamt * (0.5f - 0.5f * fm_sin_turns(wrap1(v->vph + 0.25f))) : 0.0f);
        L1 = b != 0.0f ? v->len * fm_exp2f(-b * (1.0f / 12.0f)) : v->len;
        if (v->str < EN_NSTR && !v->damped)
            bnd[v->str] = b - v->tw;
        dL = (L1 - L0) / (float)n;
        Lc = L0;
        w = v->w;
        lp = v->lp, c = v->c, g = v->g, am = v->amp * lv * (v->player ? 1.0f : trim);
        gl = v->gl * am * part_gs[v->part];
        gr = v->gr * am * part_gs[v->part];
        dgl = (v->gl * am * g1[v->part] - gl) / (float)n;
        dgr = (v->gr * am * g1[v->part] - gr) / (float)n;
        ck = v->ck, cl = v->cl;
        for (j = 0; j < n; j++) {
            float rp = (float)w - Lc + (float)DL, fr_, y, xm, x0, x1, x2, t1, t2;
            int32_t ip = (int32_t)rp;
            fr_ = rp - (float)ip;                /* (cubic Lagrange: linear would dull the highs at every pass) */
            xm = d[(ip - 1) & (DL - 1)], x0 = d[ip & (DL - 1)], x1 = d[(ip + 1) & (DL - 1)], x2 = d[(ip + 2) & (DL - 1)];
            t1 = fr_ - 1.0f, t2 = fr_ - 2.0f;
            y = (fr_ + 1.0f) * (t1 * t2 * 0.5f * x0 - fr_ * t2 * 0.5f * x1 + fr_ * t1 * (1.0f / 6.0f) * x2) -
                fr_ * t1 * t2 * (1.0f / 6.0f) * xm;
            lp += (y - lp) * c;
            d[w] = lp * g;
            w = (uint16_t)((w + 1u) & (DL - 1u));
            m = fm_maxf(m, fm_fabsf(y));
            if (ck > 1e-4f) {                    /* the ivory's click, a few ms */
                float x = noise();
                cl += (x - cl) * 0.45f;
                y += (x - cl) * ck;
                ck *= 0.9935f;
            }
            bufl[j] += y * gl;
            bufr[j] += y * gr;
            gl += dgl, gr += dgr;
            Lc += dL;
        }
        v->ck = ck > 1e-4f ? ck : 0.0f, v->cl = cl;
        v->w = w;
        v->lp = fm_flush(lp);
        v->lvl = m * v->amp;
        pk[v->part] = fm_maxf(pk[v->part], v->lvl * g1[v->part]);
        if (v->gate > 0) {
            v->gate -= (int32_t)n;
            if (v->gate <= 0)
                damp(v, 0.30f);
        }
        if (v->lvl < 8e-5f) {
            v->on = 0;
            if (!v->damped)
                log_off(v);
        }
    }
    for (i = 0; i < EN_NSTR; i++)
        en_str_bend[i] = (int8_t)(bnd[i] * 32.0f);
    for (p = 0; p < 4; p++) {
        part_gs[p] = g1[p];
        en_part_peak[p] = fm_maxf(en_part_peak[p] * 0.98f, pk[p]);
    }
    en_voices = (uint8_t)voices;
    for (j = 0; j < n; j++)
        bufm[j] = bufl[j] + bufr[j];
    if (body_v != par[P_BODY])
        body_set();
    for (j = 0; j < n; j++) {
        float x = bufm[j] * 0.5f, y = 0.0f;
        int b;
        for (b = 0; b < NBQ; b++) {
            float o = bq[b].b0 * x + bq[b].z1;   /* (b1 = 0, b2 = -b0) */
            bq[b].z1 = -bq[b].a1 * o + bq[b].z2;
            bq[b].z2 = -bq[b].b0 * x - bq[b].a2 * o;
            y += o * bq[b].g;
        }
        bufl[j] = bufl[j] * 0.86f + y;
        bufr[j] = bufr[j] * 0.86f + y;
    }
}

/* sha-sha: the side of the pick drawn along a wound string, at the flourishes' level */
static void render_scrape(uint32_t n)
{
    uint32_t j;
    float g = mix_g(P_FLO);
    if (sq.n <= 0)
        return;
    for (j = 0; j < n && sq.t < sq.n; j++, sq.t++) {
        float u = (float)sq.t / (float)sq.n, f = sq.f0 + (sq.f1 - sq.f0) * u, w = FM_TWO_PI * f / EN_SR, r = 0.95f, y, e;
        e = u < 0.3f ? u / 0.3f : (1.0f - u) / 0.7f;
        y = (1.0f - r) * noise() + 2.0f * r * (1.0f - 0.5f * w * w) * sq.y1 - r * r * sq.y2;
        sq.y2 = sq.y1;
        sq.y1 = y;
        y *= sq.amp * e * e * g;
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
    float tg = mix_g(P_GARDEN), r1 = room_gs + (tg - room_gs) * fm_minf((float)n / (0.03f * EN_SR), 1.0f);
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

static void fire(ev_t *e)
{
    int i;
    switch (e->type) {
    case E_PLUCK: pluck(e->str, e->note, e->bend, e->vel, e->gate, e->role, e->flags); break;
    case E_BEND: bend_to(e->str, e->bend, e->t); break;
    case E_HUSH:
        for (i = 0; i < NV; i++)
            if (gv[i].on && !gv[i].player && !gv[i].damped)
                damp(&gv[i], e->t);
        break;
    default:
        sq.t = 0;
        sq.n = (int32_t)(EN_SR * 0.15f);
        sq.f0 = e->str ? 2500.0f : 1900.0f;
        sq.f1 = e->str ? 1700.0f : 2700.0f;
        sq.amp = 0.16f * e->vel;
        sq.pan = -0.2f;
        sq.y1 = sq.y2 = 0.0f;
        break;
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
                fade = fade_t = 1.0f;
                en_phase = PH_GAP;
                gap_left = (int)(EN_SR * 1.2f);
            } else if (en_phase == PH_END && ring_left > 0) {
                if (ring_left <= (int)k) {       /* the last note has rung: the hand on the strings, the quiet */
                    for (i = 0; i < NV; i++)
                        if (gv[i].on && !gv[i].player)
                            damp(&gv[i], 0.5f);
                    ring_left = 0;
                    en_phase = PH_GAP;
                    gap_left = (int)(EN_SR * 3.5f);
                } else {
                    ring_left -= (int)k;
                }
            } else {
                if (bar_left <= 0.0f)
                    compose();
                if (!(en_phase == PH_END && ring_left > 0)) {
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
        render_scrape(k);
        render_room(k);
        render_field(k);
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
static int chk(const char *what, int id, const char *s, int bars, int ticks)
{
    nt_t n[16];
    int b, len, k, bad = 0, i;
    for (b = 0; b < bars; b++) {
        k = read_bar(s, b, n, 16, &len);
        if (k < 0 || (ticks && len != ticks) || !len) {
            printf("  %s %d bar %d: %d notes, %d ticks\n", what, id, b + 1, k, len);
            bad++;
            continue;
        }
        for (i = 0; i + 1 < k; i++)
            if (n[i].orn == O_ACCEL && n[i].d < 36)
                bad++;
    }
    read_bar(s, bars, n, 16, &len);
    if (len)
        printf("  %s %d: more than %d bars\n", what, id, bars), bad++;
    return bad;
}
int en_check_tunes(void)
{
    int i, b, k, bad = 0;
    for (i = 0; i < NA(TUNES); i++) {
        const tune_t *t = &TUNES[i];
        int st = t->idiom == ID_FLOW ? 5 : 3, h;
        bad += chk("tune A", i, t->a, 8, t->meter * TPB) + chk("tune B", i, t->b, 8, t->meter * TPB);
        for (h = 0; h < 2; h++) {
            const char *l = h ? t->bl : t->al;
            for (k = 0; l[k]; k++)
                ;
            if (k != 8 * st - 1)
                printf("  low %d%c: length %d\n", i, 'A' + h, k), bad++;
            for (b = 0; b < 8 && k == 8 * st - 1; b++)
                if (!s_of(l[b * st]) || (b < 7 && l[b * st + st - 1] != ' '))
                    printf("  low %d%c bar %d\n", i, 'A' + h, b + 1), bad++;
        }
    }
    for (i = 0; i < TU_N; i++) {
        for (k = 0; k < NGEST; k++)
            bad += chk("gesture", i * 10 + k, GEST[i][k], 1, 0);
        for (k = 0; k < 2; k++)
            bad += chk("link", i * 10 + k, LINKS[i][k], 2, 48);
        for (k = 1; k < EN_NSTR; k++)
            if (TUN[i][k] <= TUN[i][k - 1])
                printf("  tuning %d string %d\n", i, k + 1), bad++;
    }
    return bad;
}
#endif
