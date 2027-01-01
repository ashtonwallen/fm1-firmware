/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * MURMURATION: ashtonwallen, 2026 */
/* The instrument (flock.h). One compilation unit, -O2. The command queue and the render's shape are AMB-1's (by way
 * of NIGHT FLIGHT). */
#include "flock.h"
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
    {"Pace", 0, 100, 50},    {"Stretch", 0, 100, 50}, {"Notes", 0, 100, 50},  {"Tone", 0, 100, 45},
    {"Echo", 0, 100, 40},    {"Space", 0, 100, 60},   {"Shimmer", 0, 100, 50}, {"Glide", 0, 100, 40},
    {"Width", 0, 100, 70},   {"Length", 0, 4, 1},     {"Keys", 0, I_N - 1, 0},
    {"Flock", MIX_OFF, 6, 0}, {"Bass", MIX_OFF, 6, 0}, {"Edge", MIX_OFF, 6, 0}, {"Wings", MIX_OFF, 6, 0},
};
const en_param_t *en_param_info(int i) { return (i >= 0 && i < P_NPARAMS) ? &PARAMS[i] : &PARAMS[0]; }
static const uint8_t LEN_MIN[5] = {6, 10, 15, 20, 30};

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

static const char *const INST_NAME[I_N] = {"Glass", "Tine", "Harp", "Bell"};
const char *en_inst_name(int i) { return INST_NAME[(unsigned)i < I_N ? i : 0]; }

void en_param_text(int i, int v, char *buf)
{
    if (i == P_LENGTH)
        put_s(put_u(buf, LEN_MIN[v < 0 ? 0 : v > 4 ? 4 : v]), " min");
    else if (i == P_KEYS)
        put_s(buf, en_inst_name(v));
    else if (i >= P_FLOCK && i <= P_WINGS) {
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

enum { M_ION, M_LYD, M_AEO, M_MIX, M_DOR, M_NM };
static const char *const MODE_NAME[M_NM] = {"major", "Lydian", "minor", "Mixolydian", "Dorian"};
/* a pitch class's name as the evening's key spells it: Db and Gb in the flat ones, D#, G# and A# in
 * the sharpest */
const char *en_pc_name(int p)
{
    static const uint8_t REL[M_NM] = {0, 7, 3, 5, 10};   /* each mode's relative major */
    int r = (en_key + REL[en_mode % M_NM]) % 12;
    p = (p % 12 + 12) % 12;
    if (0x52Au >> r & 1u)                        /* F, Bb, Eb, Ab, Db */
        return p == 1 ? "Db" : p == 6 ? "Gb" : EN_NOTE_NAME[p];
    if (p == 3 && (r == 4 || r == 6 || r == 11))
        return "D#";
    if (p == 8 && (r == 4 || r == 6 || r == 9 || r == 11))
        return "G#";
    if (p == 10 && (r == 6 || r == 11))
        return "A#";
    return EN_NOTE_NAME[p];
}
const char *en_mode_name(int m) { return MODE_NAME[(unsigned)m < M_NM ? m : 0]; }

/* ------------------------------------------------------------- chords --- */
/* a chord: its name after the root, root and bass (pitch classes), the major pentatonic its glassy notes come from
 * (that pentatonic's root), and its ladder, low to high, with the gathering note (*) at place g. Next to the gathering
 * note are mostly fifths and fourths, so a flock that is nearly tight is on open fifths; then the thirds and sevenths
 * come in above. Written out by hand, each chord's ladder leading to the next one's by steps and common notes near the
 * gathering note; the tests check every note, gap and pentatonic */
typedef struct {
    const char *sfx;
    uint8_t root, bass, pent, n, g;
    int8_t v[10];
} chd_t;
static const chd_t CH[] = {
    /* 0A */
    {"maj9", 2, 2, 2, 10, 2, {45, 50, 57, 64, 66, 69, 73, 76, 78, 81}},      /* Dmaj9: A2 D3 *A3 E4 F#4 A4 C#5 E5 F#5 A5 */
    {"m11", 11, 11, 2, 10, 2, {47, 54, 59, 66, 69, 71, 74, 76, 78, 81}},      /* Bm11: B2 F#3 *B3 F#4 A4 B4 D5 E5 F#5 A5 */
    {"maj9", 7, 7, 2, 9, 3, {43, 50, 55, 62, 69, 71, 74, 78, 81}},          /* Gmaj9: G2 D3 G3 *D4 A4 B4 D5 F#5 A5 */
    {"m11", 4, 4, 7, 10, 2, {47, 52, 59, 64, 67, 69, 74, 76, 79, 81}},      /* Em11: B2 E3 *B3 E4 G4 A4 D5 E5 G5 A5 */
    {"9sus", 9, 9, 7, 10, 2, {45, 50, 57, 64, 67, 71, 74, 76, 79, 81}},      /* A9sus: A2 D3 *A3 E4 G4 B4 D5 E5 G5 A5 */
    /* 0B */
    {"maj9", 7, 7, 2, 9, 3, {43, 50, 55, 59, 66, 69, 74, 78, 81}},          /* Gmaj9: G2 D3 G3 *B3 F#4 A4 D5 F#5 A5 */
    {"add9", 2, 6, 2, 10, 2, {45, 50, 57, 64, 66, 69, 74, 76, 78, 81}},      /* Dadd9/F#: A2 D3 *A3 E4 F#4 A4 D5 E5 F#5 A5 */
    {"m9", 4, 4, 2, 9, 2, {47, 52, 55, 62, 66, 71, 74, 76, 79}},          /* Em9: B2 E3 *G3 D4 F#4 B4 D5 E5 G5 */
    {"maj9#11", 0, 0, 2, 10, 2, {43, 48, 55, 62, 64, 67, 71, 74, 76, 78}},      /* Cmaj9#11: G2 C3 *G3 D4 E4 G4 B4 D5 E5 F#5 */
    {"9sus", 9, 9, 7, 10, 2, {45, 50, 57, 64, 67, 71, 74, 76, 79, 81}},      /* A9sus: A2 D3 *A3 E4 G4 B4 D5 E5 G5 A5 */
    /* 0H */
    {"maj9", 10, 10, 5, 10, 2, {46, 53, 57, 62, 65, 69, 72, 74, 77, 81}},      /* Bbmaj9: Bb2 F3 *A3 D4 F4 A4 C5 D5 F5 A5 */
    {"m11", 7, 7, 10, 10, 2, {46, 53, 58, 65, 67, 70, 72, 74, 77, 79}},      /* Gm11: Bb2 F3 *Bb3 F4 G4 Bb4 C5 D5 F5 G5 */
    {"maj9", 5, 5, 5, 9, 2, {48, 53, 60, 67, 69, 72, 76, 79, 81}},          /* Fmaj9: C3 F3 *C4 G4 A4 C5 E5 G5 A5 */
    {"9sus", 0, 0, 10, 9, 2, {48, 53, 60, 65, 67, 70, 74, 77, 79}},          /* C9sus: C3 F3 *C4 F4 G4 Bb4 D5 F5 G5 */
    /* 0Z */
    {"5", 2, 2, 2, 6, 2, {45, 50, 57, 62, 64, 69}},                      /* D5add9: A2 D3 *A3 D4 E4 A4 */
    /* 1A */
    {"m7", 9, 9, 0, 9, 3, {45, 52, 57, 64, 69, 72, 76, 79, 81}},          /* Am7: A2 E3 A3 *E4 A4 C5 E5 G5 A5 */
    {"maj9", 5, 5, 0, 9, 3, {48, 53, 57, 64, 69, 72, 76, 79, 81}},          /* Fmaj9: C3 F3 A3 *E4 A4 C5 E5 G5 A5 */
    {"add9", 0, 4, 0, 9, 3, {43, 48, 55, 62, 67, 72, 74, 76, 79}},          /* Cadd9/E: G2 C3 G3 *D4 G4 C5 D5 E5 G5 */
    {"9sus", 7, 7, 5, 9, 3, {43, 50, 55, 62, 69, 72, 74, 77, 81}},          /* G9sus: G2 D3 G3 *D4 A4 C5 D5 F5 A5 */
    {"maj9", 5, 5, 0, 9, 2, {48, 53, 60, 67, 69, 72, 76, 79, 81}},          /* Fmaj9: C3 F3 *C4 G4 A4 C5 E5 G5 A5 */
    /* 1B */
    {"m11", 2, 2, 5, 10, 2, {45, 50, 57, 62, 65, 67, 72, 74, 77, 81}},      /* Dm11: A2 D3 *A3 D4 F4 G4 C5 D5 F5 A5 */
    {"maj9", 10, 10, 5, 10, 2, {46, 53, 57, 62, 65, 69, 72, 74, 77, 81}},      /* Bbmaj9: Bb2 F3 *A3 D4 F4 A4 C5 D5 F5 A5 */
    {"maj9", 5, 9, 5, 9, 2, {48, 53, 60, 67, 69, 72, 76, 79, 81}},          /* Fmaj9/A: C3 F3 *C4 G4 A4 C5 E5 G5 A5 */
    {"9sus", 0, 0, 10, 9, 2, {48, 53, 60, 65, 67, 70, 74, 77, 79}},          /* C9sus: C3 F3 *C4 F4 G4 Bb4 D5 F5 G5 */
    /* 1H */
    {"maj9", 8, 8, 8, 9, 3, {44, 51, 55, 60, 67, 70, 72, 75, 79}},          /* Abmaj9: Ab2 Eb3 G3 *C4 G4 Bb4 C5 Eb5 G5 */
    {"m9", 5, 5, 8, 9, 3, {48, 53, 56, 60, 67, 72, 75, 77, 80}},          /* Fm9: C3 F3 Ab3 *C4 G4 C5 Eb5 F5 Ab5 */
    {"maj9", 1, 1, 8, 9, 2, {49, 56, 60, 65, 68, 72, 75, 77, 80}},          /* Dbmaj9: C#3 Ab3 *C4 F4 Ab4 C5 Eb5 F5 Ab5 */
    {"add9", 0, 0, 0, 9, 2, {48, 55, 60, 64, 67, 72, 74, 76, 79}},          /* Cadd9: C3 G3 *C4 E4 G4 C5 D5 E5 G5 */
    /* 1Z */
    {"5", 9, 9, 7, 6, 2, {45, 52, 57, 64, 69, 71}},                      /* A5add9: A2 E3 *A3 E4 A4 B4 */
    /* 2A */
    {"maj9#11", 5, 5, 7, 9, 2, {48, 53, 60, 67, 69, 71, 76, 79, 81}},          /* Fmaj9#11: C3 F3 *C4 G4 A4 B4 E5 G5 A5 */
    {"6", 7, 5, 7, 9, 2, {50, 55, 59, 64, 67, 71, 74, 76, 79}},          /* G6/F: D3 G3 *B3 E4 G4 B4 D5 E5 G5 */
    {"m11", 4, 4, 7, 10, 2, {47, 52, 59, 64, 67, 69, 74, 76, 79, 81}},      /* Em11: B2 E3 *B3 E4 G4 A4 D5 E5 G5 A5 */
    {"m11", 9, 9, 0, 10, 2, {45, 52, 57, 64, 67, 69, 72, 74, 79, 81}},      /* Am11: A2 E3 *A3 E4 G4 A4 C5 D5 G5 A5 */
    /* 2B */
    {"m11", 2, 2, 5, 10, 2, {45, 50, 57, 62, 65, 67, 72, 74, 77, 81}},      /* Dm11: A2 D3 *A3 D4 F4 G4 C5 D5 F5 A5 */
    {"m11", 4, 4, 7, 10, 2, {47, 52, 59, 64, 67, 69, 74, 76, 79, 81}},      /* Em11: B2 E3 *B3 E4 G4 A4 D5 E5 G5 A5 */
    {"maj9", 5, 5, 0, 9, 2, {48, 53, 60, 67, 69, 72, 76, 79, 81}},          /* Fmaj9: C3 F3 *C4 G4 A4 C5 E5 G5 A5 */
    {"6/9", 7, 7, 7, 10, 3, {43, 50, 55, 62, 69, 71, 74, 76, 79, 81}},      /* G6/9: G2 D3 G3 *D4 A4 B4 D5 E5 G5 A5 */
    /* 2H */
    {"maj9#11", 1, 1, 3, 9, 2, {49, 56, 60, 65, 67, 72, 75, 77, 79}},          /* Dbmaj9#11: C#3 Ab3 *C4 F4 G4 C5 Eb5 F5 G5 */
    {"add9", 3, 3, 3, 9, 2, {46, 51, 58, 65, 67, 70, 75, 77, 79}},          /* Ebadd9: Bb2 Eb3 *Bb3 F4 G4 Bb4 Eb5 F5 G5 */
    {"m11", 0, 0, 3, 10, 2, {48, 55, 58, 65, 67, 70, 72, 75, 77, 79}},      /* Cm11: C3 G3 *Bb3 F4 G4 Bb4 C5 Eb5 F5 G5 */
    {"maj9", 8, 8, 3, 9, 3, {44, 51, 55, 60, 67, 70, 72, 75, 79}},          /* Abmaj9: Ab2 Eb3 G3 *C4 G4 Bb4 C5 Eb5 G5 */
    /* 2Z */
    {"5", 5, 5, 5, 6, 2, {48, 53, 60, 65, 67, 72}},                      /* F5add9: C3 F3 *C4 F4 G4 C5 */
    /* 3A */
    {"m9", 2, 2, 0, 9, 2, {45, 50, 57, 64, 69, 72, 74, 77, 81}},          /* Dm9: A2 D3 *A3 E4 A4 C5 D5 F5 A5 */
    {"6", 7, 2, 7, 9, 2, {50, 55, 59, 64, 67, 71, 74, 76, 79}},          /* G6/D: D3 G3 *B3 E4 G4 B4 D5 E5 G5 */
    {"6/9", 5, 2, 5, 9, 2, {48, 53, 60, 67, 69, 72, 74, 77, 79}},          /* F6/9/D: C3 F3 *C4 G4 A4 C5 D5 F5 G5 */
    {"m11", 9, 2, 0, 10, 2, {45, 52, 57, 64, 67, 69, 72, 74, 79, 81}},      /* Am11/D: A2 E3 *A3 E4 G4 A4 C5 D5 G5 A5 */
    /* 3B */
    {"maj9#11", 10, 10, 0, 9, 3, {46, 53, 57, 62, 69, 72, 74, 76, 81}},          /* Bbmaj9#11: Bb2 F3 A3 *D4 A4 C5 D5 E5 A5 */
    {"add9", 0, 0, 0, 9, 3, {43, 48, 55, 62, 67, 72, 74, 76, 79}},          /* Cadd9: G2 C3 G3 *D4 G4 C5 D5 E5 G5 */
    {"m11", 9, 9, 0, 10, 3, {45, 52, 57, 60, 67, 69, 72, 74, 76, 79}},      /* Am11: A2 E3 A3 *C4 G4 A4 C5 D5 E5 G5 */
    {"m9", 2, 2, 0, 9, 2, {45, 50, 57, 64, 69, 72, 74, 77, 81}},          /* Dm9: A2 D3 *A3 E4 A4 C5 D5 F5 A5 */
    /* 3H */
    {"m9", 7, 7, 5, 9, 3, {43, 50, 58, 62, 69, 74, 77, 79, 81}},          /* Gm9: G2 D3 Bb3 *D4 A4 D5 F5 G5 A5 */
    {"maj9#11", 3, 3, 5, 9, 2, {51, 58, 62, 67, 70, 74, 77, 79, 81}},          /* Ebmaj9#11: Eb3 Bb3 *D4 G4 Bb4 D5 F5 G5 A5 */
    {"maj9", 10, 10, 5, 9, 3, {46, 53, 57, 62, 69, 72, 74, 77, 81}},          /* Bbmaj9: Bb2 F3 A3 *D4 A4 C5 D5 F5 A5 */
    {"add9", 5, 9, 5, 9, 2, {48, 53, 60, 67, 69, 72, 77, 79, 81}},          /* Fadd9/A: C3 F3 *C4 G4 A4 C5 F5 G5 A5 */
    /* 3Z */
    {"5", 2, 2, 0, 6, 2, {45, 50, 57, 62, 64, 69}},                      /* D5add9: A2 D3 *A3 D4 E4 A4 */
    /* 4A */
    {"add9", 7, 7, 7, 9, 3, {43, 50, 55, 62, 69, 71, 74, 79, 81}},          /* Gadd9: G2 D3 G3 *D4 A4 B4 D5 G5 A5 */
    {"add9", 5, 7, 5, 9, 2, {48, 53, 60, 67, 69, 72, 77, 79, 81}},          /* Fadd9/G: C3 F3 *C4 G4 A4 C5 F5 G5 A5 */
    {"maj9", 0, 0, 7, 9, 2, {48, 55, 59, 64, 67, 71, 74, 76, 79}},          /* Cmaj9: C3 G3 *B3 E4 G4 B4 D5 E5 G5 */
    {"m11", 9, 9, 0, 10, 2, {45, 52, 57, 64, 67, 69, 72, 74, 76, 79}},      /* Am11: A2 E3 *A3 E4 G4 A4 C5 D5 E5 G5 */
    {"9sus", 2, 2, 0, 10, 2, {45, 50, 57, 64, 67, 69, 72, 74, 79, 81}},      /* D9sus: A2 D3 *A3 E4 G4 A4 C5 D5 G5 A5 */
    /* 4B */
    {"m9", 4, 4, 2, 9, 3, {47, 52, 55, 59, 66, 71, 74, 76, 79}},          /* Em9: B2 E3 G3 *B3 F#4 B4 D5 E5 G5 */
    {"maj9", 0, 0, 7, 10, 3, {48, 52, 55, 59, 64, 67, 71, 74, 76, 79}},      /* Cmaj9: C3 E3 G3 *B3 E4 G4 B4 D5 E5 G5 */
    {"m9", 9, 9, 7, 10, 3, {45, 52, 55, 59, 64, 67, 72, 76, 79, 81}},      /* Am9: A2 E3 G3 *B3 E4 G4 C5 E5 G5 A5 */
    {"m11", 11, 11, 2, 10, 2, {47, 54, 57, 62, 66, 69, 71, 74, 76, 81}},      /* Bm11: B2 F#3 *A3 D4 F#4 A4 B4 D5 E5 A5 */
    /* 4H */
    {"maj9", 3, 3, 10, 9, 3, {46, 51, 58, 62, 67, 70, 74, 77, 79}},          /* Ebmaj9: Bb2 Eb3 Bb3 *D4 G4 Bb4 D5 F5 G5 */
    {"add9", 10, 2, 10, 9, 3, {46, 53, 58, 62, 65, 70, 72, 74, 77}},          /* Bbadd9/D: Bb2 F3 Bb3 *D4 F4 Bb4 C5 D5 F5 */
    {"m9", 0, 0, 10, 9, 3, {48, 55, 58, 62, 67, 70, 72, 75, 79}},          /* Cm9: C3 G3 Bb3 *D4 G4 Bb4 C5 Eb5 G5 */
    {"9sus", 5, 5, 3, 9, 2, {48, 53, 60, 67, 70, 72, 75, 77, 79}},          /* F9sus: C3 F3 *C4 G4 Bb4 C5 Eb5 F5 G5 */
    /* 4Z */
    {"5", 7, 7, 7, 6, 3, {43, 50, 55, 62, 67, 69}},                      /* G5add9: G2 D3 G3 *D4 G4 A4 */
    /* 5A */
    {"add9", 4, 4, 4, 9, 2, {47, 52, 59, 66, 68, 71, 76, 78, 80}},          /* Eadd9: B2 E3 *B3 F#4 Ab4 B4 E5 F#5 Ab5 */
    {"maj9", 9, 9, 4, 9, 3, {45, 52, 56, 61, 68, 71, 73, 76, 80}},          /* Amaj9: A2 E3 Ab3 *C#4 Ab4 B4 C#5 E5 Ab5 */
    {"m11", 1, 1, 4, 9, 3, {49, 56, 59, 64, 71, 73, 76, 78, 80}},          /* C#m11: C#3 Ab3 B3 *E4 B4 C#5 E5 F#5 Ab5 */
    {"maj9", 9, 9, 4, 9, 3, {45, 52, 57, 64, 68, 71, 73, 76, 80}},          /* Amaj9: A2 E3 A3 *E4 Ab4 B4 C#5 E5 Ab5 */
    {"9sus", 11, 11, 9, 10, 2, {47, 54, 59, 64, 66, 69, 73, 76, 78, 81}},      /* B9sus: B2 F#3 *B3 E4 F#4 A4 C#5 E5 F#5 A5 */
    /* 5B */
    {"m9", 1, 1, 4, 9, 2, {44, 49, 56, 63, 68, 71, 73, 76, 80}},          /* C#m9: Ab2 C#3 *Ab3 Eb4 Ab4 B4 C#5 E5 Ab5 */
    {"maj9", 9, 9, 4, 10, 2, {45, 52, 56, 61, 64, 68, 71, 73, 76, 80}},      /* Amaj9: A2 E3 *Ab3 C#4 E4 Ab4 B4 C#5 E5 Ab5 */
    {"m11", 6, 6, 9, 10, 2, {49, 54, 57, 64, 66, 69, 71, 76, 78, 81}},      /* F#m11: C#3 F#3 *A3 E4 F#4 A4 B4 E5 F#5 A5 */
    {"9sus", 11, 11, 9, 10, 2, {47, 54, 59, 64, 66, 69, 73, 76, 78, 81}},      /* B9sus: B2 F#3 *B3 E4 F#4 A4 C#5 E5 F#5 A5 */
    /* 5H */
    {"maj9", 0, 0, 7, 9, 2, {48, 55, 59, 64, 67, 71, 74, 76, 79}},          /* Cmaj9: C3 G3 *B3 E4 G4 B4 D5 E5 G5 */
    {"m9", 9, 9, 7, 9, 3, {45, 52, 55, 60, 64, 67, 71, 76, 79}},          /* Am9: A2 E3 G3 *C4 E4 G4 B4 E5 G5 */
    {"maj9#11", 5, 5, 7, 9, 2, {48, 53, 60, 67, 69, 71, 76, 79, 81}},          /* Fmaj9#11: C3 F3 *C4 G4 A4 B4 E5 G5 A5 */
    {"6/9", 7, 7, 7, 10, 2, {50, 55, 59, 64, 67, 69, 74, 76, 79, 81}},      /* G6/9: D3 G3 *B3 E4 G4 A4 D5 E5 G5 A5 */
    /* 5Z */
    {"5", 4, 4, 4, 6, 2, {47, 52, 59, 64, 66, 71}},                      /* E5add9: B2 E3 *B3 E4 F#4 B4 */
    /* 6A */
    {"m9", 6, 6, 9, 9, 3, {49, 54, 57, 61, 68, 73, 76, 78, 81}},          /* F#m9: C#3 F#3 A3 *C#4 Ab4 C#5 E5 F#5 A5 */
    {"maj9", 2, 2, 9, 9, 2, {50, 57, 61, 66, 69, 73, 76, 78, 81}},          /* Dmaj9: D3 A3 *C#4 F#4 A4 C#5 E5 F#5 A5 */
    {"m11", 11, 11, 2, 9, 2, {47, 54, 59, 66, 69, 71, 74, 76, 81}},          /* Bm11: B2 F#3 *B3 F#4 A4 B4 D5 E5 A5 */
    {"add9", 9, 1, 9, 9, 2, {45, 52, 59, 64, 69, 71, 73, 76, 81}},          /* Aadd9/C#: A2 E3 *B3 E4 A4 B4 C#5 E5 A5 */
    {"9sus", 4, 4, 2, 10, 2, {47, 52, 57, 64, 66, 69, 71, 74, 76, 81}},      /* E9sus: B2 E3 *A3 E4 F#4 A4 B4 D5 E5 A5 */
    /* 6B */
    {"maj9", 2, 2, 9, 10, 2, {45, 50, 57, 64, 66, 69, 73, 76, 78, 81}},      /* Dmaj9: A2 D3 *A3 E4 F#4 A4 C#5 E5 F#5 A5 */
    {"6", 4, 2, 4, 10, 2, {47, 52, 56, 61, 64, 68, 71, 73, 76, 80}},      /* E6/D: B2 E3 *Ab3 C#4 E4 Ab4 B4 C#5 E5 Ab5 */
    {"m11", 1, 1, 4, 10, 2, {44, 49, 56, 61, 64, 66, 71, 73, 76, 80}},      /* C#m11: Ab2 C#3 *Ab3 C#4 E4 F#4 B4 C#5 E5 Ab5 */
    {"m9", 6, 6, 9, 9, 2, {49, 54, 57, 64, 68, 73, 76, 78, 81}},          /* F#m9: C#3 F#3 *A3 E4 Ab4 C#5 E5 F#5 A5 */
    /* 6H */
    {"m9", 2, 2, 5, 9, 2, {45, 50, 57, 64, 69, 72, 74, 77, 81}},          /* Dm9: A2 D3 *A3 E4 A4 C5 D5 F5 A5 */
    {"maj9", 10, 10, 5, 10, 2, {46, 53, 57, 62, 65, 69, 72, 74, 77, 81}},      /* Bbmaj9: Bb2 F3 *A3 D4 F4 A4 C5 D5 F5 A5 */
    {"maj9", 5, 5, 5, 10, 2, {48, 53, 57, 64, 67, 69, 72, 76, 79, 81}},      /* Fmaj9: C3 F3 *A3 E4 G4 A4 C5 E5 G5 A5 */
    {"9sus", 4, 4, 2, 10, 2, {47, 52, 57, 64, 66, 69, 71, 74, 76, 81}},      /* E9sus: B2 E3 *A3 E4 F#4 A4 B4 D5 E5 A5 */
    /* 6Z */
    {"5", 6, 6, 4, 6, 2, {49, 54, 61, 66, 68, 73}},                      /* F#5add9: C#3 F#3 *C#4 F#4 Ab4 C#5 */
    /* 7A */
    {"sus", 2, 2, 5, 9, 2, {45, 50, 57, 62, 67, 72, 77, 79, 81}},          /* Dq: A2 D3 *A3 D4 G4 C5 F5 G5 A5 */
    {"9sus", 0, 0, 10, 9, 2, {43, 48, 55, 62, 65, 70, 74, 77, 79}},          /* C9sus: G2 C3 *G3 D4 F4 Bb4 D5 F5 G5 */
    {"add9", 10, 10, 10, 9, 1, {46, 53, 60, 62, 65, 70, 72, 74, 77}},          /* Bbadd9: Bb2 *F3 C4 D4 F4 Bb4 C5 D5 F5 */
    {"9sus", 0, 0, 10, 9, 2, {43, 48, 55, 62, 65, 70, 74, 77, 79}},          /* C9sus: G2 C3 *G3 D4 F4 Bb4 D5 F5 G5 */
    /* 7B */
    {"m11", 7, 7, 10, 9, 3, {43, 50, 55, 62, 67, 70, 72, 77, 79}},          /* Gm11: G2 D3 G3 *D4 G4 Bb4 C5 F5 G5 */
    {"maj9", 3, 3, 10, 9, 3, {46, 51, 58, 62, 67, 70, 74, 77, 79}},          /* Ebmaj9: Bb2 Eb3 Bb3 *D4 G4 Bb4 D5 F5 G5 */
    {"9sus", 5, 5, 3, 9, 2, {48, 53, 60, 67, 70, 72, 75, 77, 79}},          /* F9sus: C3 F3 *C4 G4 Bb4 C5 Eb5 F5 G5 */
    {"m7", 2, 2, 5, 10, 2, {45, 50, 57, 62, 65, 69, 72, 74, 77, 81}},      /* Dm7: A2 D3 *A3 D4 F4 A4 C5 D5 F5 A5 */
    /* 7H */
    {"maj9", 8, 8, 3, 10, 2, {44, 51, 55, 60, 63, 67, 70, 72, 75, 79}},      /* Abmaj9: Ab2 Eb3 *G3 C4 Eb4 G4 Bb4 C5 Eb5 G5 */
    {"m11", 5, 5, 3, 9, 2, {48, 53, 56, 63, 67, 70, 72, 75, 77}},          /* Fm11: C3 F3 *Ab3 Eb4 G4 Bb4 C5 Eb5 F5 */
    {"maj9", 1, 1, 8, 9, 1, {49, 56, 63, 65, 68, 72, 75, 77, 80}},          /* Dbmaj9: C#3 *Ab3 Eb4 F4 Ab4 C5 Eb5 F5 Ab5 */
    {"9sus", 3, 3, 1, 9, 2, {46, 51, 58, 65, 68, 70, 73, 75, 77}},          /* Eb9sus: Bb2 Eb3 *Bb3 F4 Ab4 Bb4 C#5 Eb5 F5 */
    /* 7Z */
    {"sus", 2, 2, 5, 6, 2, {45, 50, 57, 62, 67, 69}},                      /* Dq: A2 D3 *A3 D4 G4 A4 */
    /* 8A */
    {"add9", 3, 3, 3, 9, 2, {46, 51, 58, 65, 67, 70, 75, 77, 79}},          /* Ebadd9: Bb2 Eb3 *Bb3 F4 G4 Bb4 Eb5 F5 G5 */
    {"add9", 10, 2, 10, 9, 2, {46, 53, 58, 62, 65, 70, 72, 74, 77}},          /* Bbadd9/D: Bb2 F3 *Bb3 D4 F4 Bb4 C5 D5 F5 */
    {"m7", 0, 0, 3, 9, 3, {43, 48, 55, 60, 67, 70, 72, 75, 79}},          /* Cm7: G2 C3 G3 *C4 G4 Bb4 C5 Eb5 G5 */
    {"maj9", 8, 8, 3, 9, 3, {44, 51, 55, 60, 67, 70, 72, 75, 79}},          /* Abmaj9: Ab2 Eb3 G3 *C4 G4 Bb4 C5 Eb5 G5 */
    {"9sus", 10, 10, 8, 9, 2, {46, 53, 58, 63, 65, 68, 72, 75, 77}},          /* Bb9sus: Bb2 F3 *Bb3 Eb4 F4 Ab4 C5 Eb5 F5 */
    /* 8B */
    {"add9", 8, 8, 8, 9, 2, {44, 51, 60, 63, 68, 70, 72, 75, 80}},          /* Abadd9: Ab2 Eb3 *C4 Eb4 Ab4 Bb4 C5 Eb5 Ab5 */
    {"add9", 3, 7, 3, 9, 2, {46, 51, 58, 65, 67, 70, 75, 77, 79}},          /* Ebadd9/G: Bb2 Eb3 *Bb3 F4 G4 Bb4 Eb5 F5 G5 */
    {"m9", 5, 5, 8, 9, 2, {48, 53, 56, 63, 67, 72, 75, 77, 80}},          /* Fm9: C3 F3 *Ab3 Eb4 G4 C5 Eb5 F5 Ab5 */
    {"9sus", 10, 10, 8, 9, 2, {46, 53, 58, 63, 65, 68, 72, 75, 77}},          /* Bb9sus: Bb2 F3 *Bb3 Eb4 F4 Ab4 C5 Eb5 F5 */
    /* 8H */
    {"maj9", 6, 6, 1, 9, 2, {49, 54, 58, 65, 68, 70, 73, 77, 80}},          /* Gbmaj9: C#3 F#3 *Bb3 F4 Ab4 Bb4 C#5 F5 Ab5 */
    {"m9", 3, 3, 1, 9, 2, {46, 51, 58, 63, 65, 70, 73, 75, 78}},          /* Ebm9: Bb2 Eb3 *Bb3 Eb4 F4 Bb4 C#5 Eb5 F#5 */
    {"maj9", 11, 11, 6, 9, 2, {47, 54, 58, 63, 66, 70, 73, 75, 78}},          /* Cbmaj9: B2 F#3 *Bb3 Eb4 F#4 Bb4 C#5 Eb5 F#5 */
    {"9sus", 1, 1, 11, 9, 2, {44, 49, 56, 63, 66, 71, 73, 75, 78}},          /* Db9sus: Ab2 C#3 *Ab3 Eb4 F#4 B4 C#5 Eb5 F#5 */
    /* 8Z */
    {"5", 3, 3, 3, 6, 2, {46, 51, 58, 63, 65, 70}},                      /* Eb5add9: Bb2 Eb3 *Bb3 Eb4 F4 Bb4 */
    /* 9A */
    {"m9", 0, 0, 3, 9, 2, {43, 48, 55, 62, 67, 70, 72, 75, 79}},          /* Cm9: G2 C3 *G3 D4 G4 Bb4 C5 Eb5 G5 */
    {"maj9", 8, 8, 3, 10, 2, {44, 51, 55, 60, 63, 67, 70, 72, 75, 79}},      /* Abmaj9: Ab2 Eb3 *G3 C4 Eb4 G4 Bb4 C5 Eb5 G5 */
    {"m9", 5, 5, 8, 9, 1, {48, 55, 60, 63, 68, 72, 75, 77, 80}},          /* Fm9: C3 *G3 C4 Eb4 Ab4 C5 Eb5 F5 Ab5 */
    {"maj9", 3, 7, 3, 9, 2, {46, 51, 58, 65, 67, 70, 74, 77, 79}},          /* Ebmaj9/G: Bb2 Eb3 *Bb3 F4 G4 Bb4 D5 F5 G5 */
    /* 9B */
    {"maj9", 3, 3, 3, 9, 2, {46, 51, 58, 65, 67, 70, 74, 77, 79}},          /* Ebmaj9: Bb2 Eb3 *Bb3 F4 G4 Bb4 D5 F5 G5 */
    {"add9", 10, 2, 10, 9, 2, {46, 53, 58, 62, 65, 70, 72, 74, 77}},          /* Bbadd9/D: Bb2 F3 *Bb3 D4 F4 Bb4 C5 D5 F5 */
    {"m11", 0, 0, 3, 9, 2, {48, 55, 58, 65, 67, 70, 72, 75, 77}},          /* Cm11: C3 G3 *Bb3 F4 G4 Bb4 C5 Eb5 F5 */
    {"maj9#11", 8, 8, 10, 10, 3, {44, 51, 55, 58, 62, 67, 70, 72, 75, 79}},      /* Abmaj9#11: Ab2 Eb3 G3 *Bb3 D4 G4 Bb4 C5 Eb5 G5 */
    /* 9H */
    {"maj9", 4, 4, 11, 9, 2, {47, 52, 59, 66, 68, 71, 75, 78, 80}},          /* Emaj9: B2 E3 *B3 F#4 Ab4 B4 Eb5 F#5 Ab5 */
    {"m9", 1, 1, 11, 9, 2, {44, 49, 56, 63, 68, 71, 73, 76, 80}},          /* C#m9: Ab2 C#3 *Ab3 Eb4 Ab4 B4 C#5 E5 Ab5 */
    {"maj9", 9, 9, 4, 10, 2, {45, 52, 56, 61, 64, 68, 71, 73, 76, 80}},      /* Amaj9: A2 E3 *Ab3 C#4 E4 Ab4 B4 C#5 E5 Ab5 */
    {"9sus", 11, 11, 9, 9, 1, {47, 54, 61, 64, 66, 69, 73, 76, 78}},          /* B9sus: B2 *F#3 C#4 E4 F#4 A4 C#5 E5 F#5 */
    /* 9Z */
    {"5", 0, 0, 10, 6, 2, {43, 48, 55, 60, 62, 67}},                      /* C5add9: G2 C3 *G3 C4 D4 G4 */
};
/* a suite: an evening's harmony, as written: its key and mode, three passes of chords (A home, B nearby, H the high one,
 * further off) and the chord the flock rises from and goes down on: for each, the first chord's place above and how
 * many */
typedef struct {
    uint8_t key, mode, p[8];
} suite_t;
enum { PA, PB, PH, PZ };
static const suite_t SUITES[] = {
    {2, M_ION, {0, 5, 5, 5, 10, 4, 14, 1}},   /* D (G2..A5) */
    {9, M_AEO, {15, 5, 20, 4, 24, 4, 28, 1}},   /* A (G2..A5) */
    {5, M_LYD, {29, 4, 33, 4, 37, 4, 41, 1}},   /* F (G2..A5) */
    {2, M_DOR, {42, 4, 46, 4, 50, 4, 54, 1}},   /* D (G2..A5) */
    {7, M_MIX, {55, 5, 60, 4, 64, 4, 68, 1}},   /* G (G2..A5) */
    {4, M_ION, {69, 5, 74, 4, 78, 4, 82, 1}},   /* E (Ab2..A5) */
    {6, M_AEO, {83, 5, 88, 4, 92, 4, 96, 1}},   /* F# (Ab2..A5) */
    {2, M_AEO, {97, 4, 101, 4, 105, 4, 109, 1}},   /* D (G2..A5) */
    {3, M_ION, {110, 5, 115, 4, 119, 4, 123, 1}},   /* Eb (G2..Ab5) */
    {0, M_AEO, {124, 4, 128, 4, 132, 4, 136, 1}},   /* C (G2..Ab5) */
};
#define NSUITE NA(SUITES)
#define SU(i) (1u << (i))

/* ------------------------------------------------------------ figures --- */
/* a figure: four shapes the flock passes through in a breath (from one gathering to the next), at a time in hundredths of
 * it. A shape is where the spine's middle is (x along the way it flies, y up, z away), its half length, its angle
 * (degrees), a bend (an arch), an S, how far it has closed to a ring, how far it has parted in two, and how thick the
 * flock is round it: in hundredths of a unit */
enum { S_X, S_Y, S_Z, S_LEN, S_ANG, S_BEND, S_ESS, S_RING, S_PART, S_TH, S_N };
typedef struct {
    uint8_t t;
    int8_t s[S_N];
} shp_t;
typedef struct {
    char id;
    uint8_t len;                                 /* how long it takes, in hundredths of the preset's breath */
    shp_t k[4];
} fig_t;
static const fig_t FIGS[] = {
    /* a ribbon across the sky */
    {'R', 100, {{28, {-25, 64, 0, 45, 10, 10, 0, 0, 0, 12}}, {56, {5, 66, -10, 100, 7, 14, 16, 0, 0, 8}},
           {80, {36, 58, 0, 50, -6, 4, 8, 0, 0, 12}}, {100, {50, 50, 0, 6, 0, 0, 0, 0, 0, 17}}}},
    /* an arch */
    {'A', 100, {{28, {-18, 56, 0, 45, 0, 22, 0, 0, 0, 12}}, {56, {0, 58, 0, 92, 0, 38, 0, 0, 0, 8}},
           {80, {20, 60, 0, 45, 12, 18, 0, 0, 0, 12}}, {100, {34, 72, 0, 6, 0, 0, 0, 0, 0, 17}}}},
    /* a column, leaning */
    {'C', 88, {{30, {-12, 62, 0, 34, 50, 0, 10, 0, 0, 11}}, {58, {4, 66, 0, 54, 74, 8, 16, 0, 0, 9}},
           {80, {14, 62, 0, 32, 58, 0, 10, 0, 0, 12}}, {100, {26, 48, 0, 7, 0, 0, 0, 0, 0, 18}}}},
    /* a ring, tilted away */
    {'O', 110, {{30, {-10, 62, 0, 34, 0, 0, 0, 55, 0, 11}}, {60, {2, 62, 0, 80, 12, 0, 0, 100, 0, 8}},
           {82, {16, 60, 0, 40, 10, 0, 0, 60, 0, 11}}, {100, {34, 56, 0, 7, 0, 0, 0, 0, 0, 17}}}},
    /* two flocks, and one again */
    {'P', 106, {{28, {-10, 60, 0, 50, 6, 0, 0, 0, 45, 12}}, {56, {0, 64, 0, 100, 9, 0, 0, 0, 100, 13}},
           {82, {12, 60, 0, 48, 2, 0, 0, 0, 45, 13}}, {100, {30, 52, 0, 7, 0, 0, 0, 0, 0, 17}}}},
    /* a ball, rolling */
    {'W', 76, {{30, {-12, 60, -10, 24, 20, 0, 6, 0, 0, 20}}, {60, {6, 64, -15, 36, 35, 6, 8, 0, 0, 21}},
           {82, {20, 60, -5, 22, 20, 0, 0, 0, 0, 19}}, {100, {32, 54, 0, 7, 0, 0, 0, 0, 0, 18}}}},
    /* an S */
    {'S', 100, {{28, {-22, 60, 0, 48, 14, 0, 20, 0, 0, 11}}, {56, {0, 62, 0, 96, 14, 0, 38, 0, 0, 8}},
           {80, {28, 58, 0, 46, 6, 0, 18, 0, 0, 12}}, {100, {46, 52, 0, 6, 0, 0, 0, 0, 0, 17}}}},
    /* near, over our heads */
    {'N', 104, {{28, {-16, 62, -25, 52, 10, 12, 0, 0, 0, 13}}, {56, {4, 64, -40, 92, 8, 20, 14, 0, 0, 10}},
           {82, {26, 60, -15, 46, 0, 6, 0, 0, 0, 13}}, {100, {40, 54, 0, 7, 0, 0, 0, 0, 0, 17}}}},
    /* far out over the marsh */
    {'F', 118, {{30, {-20, 48, 60, 46, 4, 6, 0, 0, 0, 11}}, {60, {6, 46, 95, 100, 3, 8, 10, 0, 0, 9}},
           {84, {26, 50, 50, 44, 0, 4, 0, 0, 0, 12}}, {100, {36, 52, 10, 7, 0, 0, 0, 0, 0, 17}}}},
    /* up from the reeds */
    {'U', 100, {{40, {-16, 42, 10, 24, 14, 0, 0, 0, 0, 15}}, {68, {-2, 60, 0, 40, 20, 6, 0, 0, 0, 13}},
           {85, {12, 62, 0, 24, 10, 0, 0, 0, 0, 15}}, {100, {24, 58, 0, 7, 0, 0, 0, 0, 0, 17}}}},
    /* and down into them: a funnel */
    {'D', 100, {{22, {6, 58, 0, 40, 10, 8, 0, 0, 0, 13}}, {48, {12, 50, 0, 42, 66, 0, 8, 0, 0, 10}},
           {74, {14, 30, 0, 26, 78, 0, 0, 0, 0, 9}}, {100, {14, 14, 0, 12, 60, 0, 0, 0, 0, 9}}}},
};
/* the figures of a pass, a letter a chord: by the preset's manner of flying; two ways for each pass, in turn */
static const char *const FLY[4][3][2] = {
    {{"RWASR", "SRPWA"}, {"CWRO", "FWSC"}, {"NPSN", "SNOP"}},      /* as they do */
    {{"WRNWR", "NWAWS"}, {"CWNW", "WFWC"}, {"NSNP", "PNWN"}},      /* grand and near */
    {{"SRPSO", "RSOPR"}, {"PSCR", "SOPC"}, {"SNPO", "NSRP"}},      /* quick, restless */
    {{"FWRAF", "WFAFW"}, {"FWRF", "AFWF"}, {"RNFS", "NARW"}},      /* far off and slow */
};

/* ---------------------------------------------------- the edge's notes --- */
/* phrases in steps of the chord's pentatonic (5 an octave, 0 the first note at or above the preset's edge register);
 * onsets in the preset's short beats. The last note moves to the nearest one in the chord */
typedef struct {
    uint8_t n;
    int8_t d[6];
    uint8_t at[6];
} mot_t;
typedef struct {
    mot_t call, ans;
    int8_t tail[2];
} theme_t;
static const theme_t THEMES[] = {
    {{3, {3, 5, 4}, {0, 6, 12}}, {4, {4, 3, 1, 2}, {0, 6, 12, 18}}, {5, 4}},
    {{3, {2, 3, 1}, {0, 8, 12}}, {4, {2, 3, 5, 4}, {0, 6, 12, 20}}, {3, 2}},
    {{4, {5, 4, 3, 4}, {0, 4, 8, 16}}, {3, {6, 5, 3}, {0, 8, 14}}, {3, 5}},
    {{3, {1, 2, 4}, {0, 4, 10}}, {4, {3, 2, 1, 0}, {0, 6, 12, 20}}, {1, 2}},
    {{4, {3, 3, 4, 2}, {0, 6, 10, 18}}, {4, {3, 3, 5, 4}, {0, 6, 10, 18}}, {2, 3}},
    {{3, {4, 2, 3}, {0, 6, 16}}, {3, {4, 6, 5}, {0, 8, 14}}, {5, 3}},
    {{3, {5, 6, 4}, {0, 4, 12}}, {4, {3, 4, 2, 3}, {0, 4, 10, 18}}, {6, 5}},
    {{2, {1, 3}, {0, 10}}, {3, {2, 4, 3}, {0, 8, 14}}, {4, 3}},
    {{4, {2, 1, 2, 3}, {0, 4, 8, 14}}, {4, {5, 4, 3, 2}, {0, 6, 12, 18}}, {1, 3}},
    {{3, {3, 6, 5}, {0, 8, 14}}, {4, {4, 3, 4, 2}, {0, 4, 8, 16}}, {5, 6}},
};
/* a run along the flock, bird after bird, slowing */
static const mot_t RUNS[] = {
    {6, {9, 8, 7, 5, 4, 3}, {0, 2, 4, 6, 9, 13}}, {6, {3, 4, 5, 7, 8, 9}, {0, 2, 4, 6, 9, 13}},
    {6, {8, 9, 7, 5, 6, 4}, {0, 2, 4, 7, 10, 14}}, {5, {5, 7, 8, 7, 9}, {0, 2, 4, 7, 11}},
    {5, {10, 8, 7, 5, 6}, {0, 2, 4, 7, 11}},
};
/* one or two high notes on their own */
static const mot_t LONES[] = {
    {1, {6}, {0}}, {2, {8, 7}, {0, 10}}, {2, {6, 8}, {0, 14}}, {1, {8}, {0}}, {2, {7, 5}, {0, 12}}, {1, {7}, {0}},
};
/* patterns: sixteen steps of two short beats; R a rest */
#define R (-9)
static const int8_t PULSES[][16] = {
    {3, 5, R, 4, R, 7, 5, R, 3, 5, R, 4, R, 6, 5, R},
    {5, R, 3, R, 4, R, 2, R, 5, R, 3, R, 4, R, 6, R},
    {2, 3, 5, R, 3, 5, R, 4, 2, 3, 5, R, 3, 7, R, 5},
    {7, R, 5, 4, R, 5, R, R, 7, R, 5, 3, R, 4, R, R},
};
#undef R
/* what the edge has in each chord of a pass: c the theme's call, n its answer, t a two-note tail, v lone high notes, k a
 * run, p the pattern, . nothing */
static const char *const EDGES[MN_N][3][2] = {
    {{"c.n.t", "cvn.k"}, {".v.k", "t.c."}, {"nkn.", "ck.n"}},
    {{"v.k.v", ".vt.v"}, {"k.v.", ".v.t"}, {"vkvk", "kv.k"}},
    {{"ppp.v", "pppp."}, {".c.t", "p.pv"}, {"ppkp", "pkp."}},
    {{"..t.v", "v...t"}, {"..v.", ".t.."}, {"t.v.", "v..t"}},
};

/* ------------------------------------------------------------ presets --- */
/* the user's nine (Pace Stretch Notes Tone, Echo Space Shimmer Glide, Width) and the preset's own: how it uses the glassy
 * notes, how it flies, its suites, the keys it may be in (semitones from as written), the two voices of the flock
 * (by turns along it), the glassy instruments (calls; answers and lone notes), the edge's register (MIDI), a short beat
 * in milliseconds, waves a breath, a trim in dB */
enum { W_STRING, W_HOLLOW, W_GLASS, W_REED, W_VOICE, W_NTYPE };
typedef struct {
    const char *name;
    int8_t v[P_NSTYLE];
    uint8_t manner, fly;
    uint16_t su;
    int8_t lo, hi;
    uint8_t wa, wb, ia, ib, reg;
    uint16_t beat;
    uint8_t waves;
    float trim;
} style_t;
static const style_t STYLES[EN_NSTYLES] = {
    /*                     Pac Str Nts Ton  Ech Spc Shm Gld  Wid */
    {"Seven Neighbours", {50, 55, 50, 45, 40, 60, 50, 40, 70}, MN_CALLS, 0, SU(0) | SU(4), -3, 3, W_STRING, W_HOLLOW,
     I_GLASS, I_TINE, 69, 225, 2, 0.0f},
    {"Ten Thousand",     {38, 65, 40, 50, 35, 70, 55, 50, 80}, MN_CALLS, 1, SU(1) | SU(9), -3, 2, W_STRING, W_STRING,
     I_BELL, I_GLASS, 67, 250, 2, 0.0f},
    {"Thumbprint",       {36, 45, 35, 40, 30, 75, 35, 45, 65}, MN_STILL, 3, SU(3) | SU(8), -4, 1, W_VOICE, W_HOLLOW,
     I_GLASS, I_GLASS, 69, 270, 1, 0.0f},
    {"Poplar Row",       {58, 55, 60, 55, 40, 50, 45, 30, 70}, MN_CALLS, 0, SU(4) | SU(5), -2, 3, W_HOLLOW, W_STRING,
     I_HARP, I_GLASS, 69, 200, 1, 0.0f},
    {"Iron Filings",     {54, 50, 55, 50, 50, 45, 40, 15, 75}, MN_PULSE, 2, SU(7) | SU(2), -2, 3, W_REED, W_GLASS,
     I_TINE, I_GLASS, 67, 150, 1, 0.0f},
    {"Liquorice Cloud",  {34, 40, 35, 25, 30, 65, 35, 55, 60}, MN_STILL, 1, SU(9) | SU(7), -5, -1, W_HOLLOW, W_VOICE,
     I_TINE, I_BELL, 62, 280, 1, 0.0f},
    {"Copper Underwing", {48, 55, 55, 50, 45, 55, 50, 45, 70}, MN_CALLS, 0, SU(6), -4, 3, W_STRING, W_REED, I_TINE,
     I_GLASS, 67, 215, 2, 0.0f},
    {"Selvedge",         {46, 60, 50, 60, 55, 70, 60, 25, 85}, MN_GLINTS, 3, SU(5) | SU(2), 0, 4, W_GLASS, W_GLASS,
     I_GLASS, I_BELL, 69, 230, 2, 0.0f},
    {"Barley Sugar",     {52, 50, 55, 45, 30, 50, 35, 35, 60}, MN_CALLS, 0, SU(8) | SU(0), -3, 3, W_REED, W_VOICE,
     I_HARP, I_HARP, 67, 210, 1, 0.0f},
    {"Long Exposure",    {12, 60, 35, 40, 60, 90, 45, 65, 85}, MN_STILL, 3, SU(2) | SU(3), -4, 2, W_STRING, W_GLASS,
     I_GLASS, I_BELL, 69, 300, 2, 0.0f},
    {"Spilt Pepper",     {78, 65, 65, 60, 50, 45, 75, 25, 85}, MN_GLINTS, 2, SU(7) | SU(5), -1, 4, W_HOLLOW, W_GLASS,
     I_HARP, I_BELL, 69, 165, 3, 0.0f},
    {"Sort Sol",         {44, 70, 45, 35, 40, 80, 65, 60, 80}, MN_CALLS, 1, SU(3) | SU(1), -5, 0, W_VOICE, W_STRING,
     I_GLASS, I_TINE, 65, 260, 3, 0.0f},
    {"Held Breath",      {28, 50, 30, 50, 35, 70, 30, 50, 70}, MN_STILL, 0, SU(8) | SU(6), -4, 2, W_VOICE, W_VOICE,
     I_BELL, I_HARP, 67, 260, 1, 0.0f},
};
static const style_t *sty(int i) { return &STYLES[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return sty(i)->name; }
int en_nchords(void) { return NA(CH); }
const char *en_chord_name(int i) { return CH[(unsigned)i < (unsigned)NA(CH) ? i : 0].sfx; }
int en_style_manner(int i) { return sty(i)->manner; }
void en_style_recipe(int i, int16_t *par)
{
    int k;
    for (k = 0; k < P_NSTYLE; k++)
        par[k] = sty(i)->v[k];
}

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

/* ------------------------------------------------------------ commands --- */
enum { C_SET, C_STYLE, C_PLAY, C_SKIP, C_REPEAT, C_TRACK_NO, C_SEED_HI, C_SEED_LO, C_VISIT, C_NOTE, C_PANIC };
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
static void post_seed(uint32_t seed)
{
    post(C_SEED_HI, 0, (int)(seed >> 16));
    post(C_SEED_LO, 0, (int)(seed & 0xFFFFu));
}
void en_track(uint32_t no, uint32_t seed)
{
    post_seed(seed);
    post(C_TRACK_NO, (int)(no >> 16 & 0xFFu), (int)(no & 0xFFFFu));
}
void en_visit(uint32_t seed)
{
    post_seed(seed);
    post(C_VISIT, 0, 0);
}

/* -------------------------------------------------------------- state --- */
volatile uint8_t en_playing, en_phase, en_repeat_on, en_key, en_mode, en_voices;
volatile uint32_t en_track_no, en_track_seed, en_seed_base = 0x4D55524Du, en_track_ms, en_track_len_ms;
volatile float en_light, en_vu_l, en_vu_r, en_len, en_mx, en_my = 0.6f, en_mz, en_spd, en_up;
volatile uint16_t en_chord_pcs;
volatile uint8_t en_chord_root, en_chord_bass;
const char *volatile en_chord_sfx = "";
volatile uint32_t en_turns, en_forced, en_turn_ms, en_now_ms, en_notes_played, en_tracks_played;
en_bird_t EN_BIRD[EN_NBIRD];
volatile uint8_t EN_UP[EN_NBIRD], EN_VNOTE[EN_NSEC];
volatile float EN_BANK[EN_NSEC];
volatile en_glint_t EN_GLINT[EN_NGLINT];
volatile uint32_t en_glint_w;
#ifdef EN_HOST
void (*en_dbg_turn)(const en_turn_t *t);
void (*en_dbg_note)(float at, int note, float vel, int src, int inst);
void (*en_dbg_voice)(int voice, int note, int pcs_ok);
int en_dbg_mute;
void en_dbg_chord(int i, int *root, int *bass, int *pent, int *n, int *g, const int8_t **ladder)
{
    *root = CH[i].root, *bass = CH[i].bass, *pent = CH[i].pent, *n = CH[i].n, *g = CH[i].g, *ladder = CH[i].v;
}
#endif

static int16_t par[P_NPARAMS];
static int style_i;
static uint32_t rng = 0x9E3779B9u, nrng = 0x2545F491u, trng = 1u;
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
static float trand(void) { return (float)(xs(&trng) >> 8) * (1.0f / 16777216.0f); }   /* the evening's own */
static int tirand(int n) { return n > 0 ? (int)((xs(&trng) >> 8) % (uint32_t)n) : 0; }
static inline float noise(void) { return (float)(int32_t)xs(&nrng) * (1.0f / 2147483648.0f); }
static float pf(int p) { return (float)par[p] * 0.01f; }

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
static inline float cs(float ph) { return sn(ph + 0.25f); }
/* the flock's waves: one cycle each, all equally loud. The sung one in four registers, its formants staying put */
#define WN 512
enum { T_STRING, T_HOLLOW, T_GLASS, T_REED, T_VOICE0, T_VOICE1, T_VOICE2, T_VOICE3, T_N };
static float WAVE[T_N][WN + 1];
static inline __attribute__((always_inline)) float wv(const float *T, float ph)   /* ph 0..1 */
{
    float x = ph * (float)WN;
    int32_t i = (int32_t)x;
    float f = x - (float)i;
    i &= WN - 1;
    return T[i] + (T[i + 1] - T[i]) * f;
}
static inline float wrap1(float p) { return p >= 1.0f ? p - 1.0f : p; }
static inline float mtof(float n) { return 440.0f * fm_exp2f((n - 69.0f) * (1.0f / 12.0f)); }
static inline float tau(float sec) { return fm_expf(-1.0f / (sec * EN_SR)); }
static inline float onepole(float fc) { return 1.0f - fm_expf(-FM_TWO_PI * fc / EN_SR); }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static float smooth(float x) { return x <= 0.0f ? 0.0f : x >= 1.0f ? 1.0f : x * x * (3.0f - 2.0f * x); }
static void ease(volatile float *v, float t, float k) { *v += (t - *v) * (k > 1.0f ? 1.0f : k); }

/* ------------------------------------------------------- glassy voices --- */
/* a struck note: up to NM modes, each a two-pole resonator ringing down from a sine's start (y = c y1 - r2 y2); the tine
 * has one FM pair as well, its index falling: bright, then round */
#define NV 14
#define NM 4
#define BLK 256
typedef struct {
    float y1[NM], y2[NM], c[NM], r2[NM], lvl[NM], rb[NM];
    float ph, inc, ix, ix_d, ix_f, amp, amp_d;
    float env, env_t, env_k, rel_k, gl, gr;
    int32_t gate;                                /* samples the note is held; < 0 held by the player; 0 let go */
    uint8_t on, nm, inst, part, note, damped, player;
} v_t;
static v_t vv[NV];
static float vb[BLK];
static const float IGAIN[I_N] = {0.105f, 0.150f, 0.130f, 0.095f};
static const uint8_t I_LO[I_N] = {55, 48, 48, 60}, I_HI[I_N] = {93, 91, 91, 98};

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
static void key_on(int note, float vel, int32_t gate, int inst, int part, float pan)
{
    v_t *v = 0;
    int i;
    float f0, tone = pf(P_TONE), a, tl, lowest = 1e9f;
    if ((unsigned)inst >= I_N)
        inst = I_GLASS;
    while (note < I_LO[inst])
        note += 12;
    while (note > I_HI[inst])
        note -= 12;
    vel = fm_clampf(vel, 0.02f, 1.0f);
    en_notes_played++;
    for (i = 0; i < NV; i++)                     /* the same note struck again: the old sound let go, quickly */
        if (vv[i].on && vv[i].note == note && vv[i].inst == inst && !vv[i].damped)
            damp(&vv[i], 1.0f - tau(0.04f));
    for (i = 0; i < NV; i++)
        if (!vv[i].on) {
            v = &vv[i];
            break;
        }
    if (!v)                                      /* else the quietest (let go ones first) */
        for (i = 0; i < NV; i++) {
            float l = fm_maxf(vv[i].nm ? vv[i].lvl[0] : 0.0f, vv[i].amp) * vv[i].env * (vv[i].gate == 0 ? 0.5f : 1.0f) *
                      (vv[i].player ? 4.0f : 1.0f);
            if (l < lowest) {
                lowest = l;
                v = &vv[i];
            }
        }
    f0 = mtof((float)note);
    a = 0.05f + 0.95f * fm_powf(vel, 1.4f);
    tl = fm_clampf(fm_exp2f(-((float)note - 72.0f) * (1.0f / 24.0f)), 0.5f, 1.7f);
    v->nm = 0;
    v->amp = 0.0f;
    v->amp_d = 1.0f;
    v->ix = v->ix_f = 0.0f;
    v->ix_d = 1.0f;
    v->env = 0.0f;
    v->env_t = 1.0f;
    v->env_k = 1.0f - tau(0.004f);
    v->rel_k = 0.0f;
    v->ph = 0.0f;
    v->inc = f0 / EN_SR;
    switch (inst) {
    case I_TINE:
        v->ix = (0.05f + 0.15f * tone) * (0.3f + 0.7f * vel);      /* (turns) */
        v->ix_f = 0.03f + 0.03f * tone;
        v->ix_d = tau(0.45f);
        v->amp = a;
        v->amp_d = fm_expf(-6.9078f / (5.5f * tl * EN_SR));
        add_mode(v, f0 * 4.0f, a * 0.09f * (0.4f + 0.6f * vel), 0.9f);
        add_mode(v, f0 * 7.01f, a * 0.05f * (0.3f + 0.7f * vel), 0.42f);
        v->rel_k = 1.0f - tau(0.45f);
        break;
    case I_HARP:                                 /* a soft pluck: harmonics, the high ones soon gone */
        add_mode(v, f0, a, 3.4f * tl);
        add_mode(v, f0 * 2.001f, a * 0.46f, 2.1f * tl);
        add_mode(v, f0 * 3.003f, a * (0.16f + 0.16f * tone), 1.2f * tl);
        add_mode(v, f0 * 4.008f, a * (0.06f + 0.14f * tone) * (0.4f + 0.6f * vel), 0.7f * tl);
        v->env_k = 1.0f - tau(0.0016f);
        break;
    case I_BELL:                                 /* a small round bell, far off */
        add_mode(v, f0, a, 5.0f * tl);
        add_mode(v, f0 * 2.0f, a * 0.20f, 3.4f * tl);
        add_mode(v, f0 * 3.01f, a * (0.10f + 0.12f * tone), 1.5f * tl);
        add_mode(v, f0 * 5.43f, a * (0.03f + 0.06f * tone), 0.5f * tl);
        v->env_k = 1.0f - tau(0.006f);
        break;
    default:
        add_mode(v, f0, a, 5.5f * tl);
        add_mode(v, f0 * 2.004f, a * 0.34f, 3.2f * tl);
        add_mode(v, f0 * 4.02f, a * (0.06f + 0.14f * tone), 1.3f * tl);
        add_mode(v, f0 * 6.71f, a * (0.02f + 0.06f * tone) * (0.4f + 0.6f * vel), 0.5f * tl);
        break;
    }
    pan = fm_clampf(pan, -1.0f, 1.0f) * pf(P_WIDTH);
    v->gl = IGAIN[inst] * (1.0f - 0.8f * pan);
    v->gr = IGAIN[inst] * (1.0f + 0.8f * pan);
    v->gate = gate;
    v->note = (uint8_t)note;
    v->inst = (uint8_t)inst;
    v->part = (uint8_t)part;
    v->on = 1;
    v->player = (uint8_t)(part == PT_KEYS);
    v->damped = 0;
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
static void glint(int bird, int note, float vel, int inst)
{
    volatile en_glint_t *g = &EN_GLINT[en_glint_w % EN_NGLINT];
    g->ms = 0;
    BARRIER();
    g->bird = (uint8_t)bird;
    g->note = (uint8_t)note;
    g->vel = (uint8_t)(fm_minf(vel, 1.0f) * 127.0f);
    g->inst = (uint8_t)inst;
    BARRIER();
    g->ms = en_now_ms ? en_now_ms : 1u;
    en_glint_w = en_glint_w + 1u;
}

/* ------------------------------------------------------- flock voices --- */
/* one to a section of the flock: two waves a few cents apart, two low-pass poles, a place left to right. Everything
 * moves in straight lines from step to step (a step: BLK samples) */
typedef struct {
    uint32_t p1, p2, i1, i2;
    int32_t d1, d2;
    float pit, pm, pt;                           /* its pitch (MIDI), on the way, and where it is going */
    float gl, gr, dl, dr, f1, f2, a;
    float lv, xg, det, hold, swap;               /* level; the crossfade's; detune; seconds till it may move, till the turn
                                                  * reaches it */
    int8_t k, xn;                                /* its step on the ladder from the gathering note; a note waiting */
    uint8_t note, cur, type, ch;                 /* its note; ch: the chord it is on (a breath's) */
} fv_t;
static fv_t fv[EN_NSEC];
static const float TGAIN[W_NTYPE] = {0.90f, 1.05f, 1.10f, 0.82f, 1.0f};

/* the bass: two notes at most, one going as the next comes */
static struct {
    float ph, inc, env, et, ek;
} bs[2];
static int bs_i, bs_note;
static float bs_lo;

/* -------------------------------------------------------------- spaces --- */
/* the space: six long delay lines, a Householder mix, damped; three diffusers before */
#define RVN 6
#define RV0 2411
#define RV1 2837
#define RV2 3301
#define RV3 3797
#define RV4 4337
#define RV5 4931
#define AP0 241
#define AP1 389
#define AP2 557
static float rv_buf[RV0 + RV1 + RV2 + RV3 + RV4 + RV5 + AP0 + AP1 + AP2] EN_POOL;
static float *rv_d[RVN], *ap_d[3];
static const int RV_N[RVN] = {RV0, RV1, RV2, RV3, RV4, RV5}, AP_N[3] = {AP0, AP1, AP2};
static int rv_p[RVN], ap_p[3];
static float rv_lp[RVN], rv_hp;
/* the flock's chorus: a short line, two taps swaying in quadrature */
#define CH_N 1024
static float ch_buf[CH_N] EN_POOL;
static int ch_w;
static float ch_ph;
/* the echo: ping-pong, 16-bit, at half the rate (it is dark anyway), up to 0.74 s */
#define EC_N 16384
static int16_t ec_bl[EC_N] EN_POOL, ec_br[EC_N] EN_POOL;
static int ec_w, ec_odd;
static float ec_in, ec_lpl, ec_lpr, ec_l0, ec_r0, ec_l1, ec_r1, ec_len = 12000.0f, ec_len_t = 12000.0f;

/* ---------------------------------------------------------- the evening --- */
#define STEP_S ((float)BLK / EN_SR)              /* a step: 5.8 ms */
#define MAXB 250                                 /* breaths in an evening at most */
typedef struct {
    uint8_t ch, first, np, th;                   /* its chord; its pass's first breath and how many; the theme */
    int8_t tr;
    char pass, fig, edge;
} br_t;
static struct {
    const style_t *s;
    const theme_t *th[2];
    br_t b[MAXB];
    int nb;
} pc;
static float len0;                              /* en_len a step ago */
static int bi, dirn = 1, turned, joined, last_key = -1;  /* the breath, the way the flock flies, whether its chord has come */
static float bt, bsec;                           /* how far through the breath (0..1), seconds into it */
static float quiet_s, quiet_len;
static uint32_t stepno;
static float fade = 1.0f, fade_t = 1.0f, fade_rate;
static int skipping;

/* the glassy notes to come */
#define NEV 72
typedef struct {
    uint32_t at;                                 /* the step */
    float vel, ang;                              /* ang: which side of the flock (turns); >= 2: along it (2 + 0..1) */
    uint8_t note, inst, used;
} ev_t;
static ev_t evq[NEV];

static const fig_t *fig_of(char id)
{
    int i;
    for (i = 0; i < NA(FIGS); i++)
        if (FIGS[i].id == id)
            return &FIGS[i];
    return &FIGS[0];
}
static float breath_s(void) { return 32.0f * fm_exp2f(-1.678f * pf(P_PACE)); }
static float breath_of(int i)                    /* the first and the last are never too long or short */
{
    float t = breath_s() * (float)fig_of(pc.b[i].fig)->len * 0.01f;
    return i == 0 ? fm_clampf(t * 0.75f, 9.0f, 16.0f) : i == pc.nb - 1 ? fm_clampf(t, 14.0f, 24.0f) : t;
}
static float beat_s(void)                        /* a short beat, leaning a little with the pace */
{
    float b = (float)pc.s->beat * 0.001f;
    return pc.s->manner == MN_PULSE ? b : b * fm_clampf(fm_sqrtf(breath_s() / 18.0f), 0.8f, 1.3f);
}
static const chd_t *chord_of(const br_t *b) { return &CH[b->ch]; }
static uint16_t chord_pcs(const br_t *b)
{
    const chd_t *c = chord_of(b);
    uint16_t m = (uint16_t)(1u << ((c->root + b->tr + 24) % 12) | 1u << ((c->bass + b->tr + 24) % 12));
    int i;
    for (i = 0; i < c->n; i++)
        m |= (uint16_t)(1u << ((c->v[i] + b->tr) % 12));
    return m;
}
static int pent_note(const br_t *b, int d)       /* a step of the chord's pentatonic, from the preset's edge register */
{
    static const uint8_t P[5] = {0, 2, 4, 7, 9};
    int pr = (chord_of(b)->pent + b->tr + 24) % 12, reg = pc.s->reg, k, lo = 0, best = 99;
    for (k = 0; k < 5; k++) {                    /* the first note at or above the register */
        int u = ((pr + P[k] - reg) % 12 + 12) % 12;
        if (u < best)
            best = u, lo = k;
    }
    d += lo;
    return reg + best - P[lo] + P[((d % 5) + 5) % 5] + 12 * ((d + 50) / 5 - 10);
}
static int near_chord(const br_t *b, int note)
{
    uint16_t m = chord_pcs(b);
    int k;
    for (k = 0; k < 7; k++) {
        if (m >> ((note - k) % 12) & 1u)
            return note - k;
        if (m >> ((note + k) % 12) & 1u)
            return note + k;
    }
    return note;
}
static void note_at(float sec, int note, float vel, float ang, int inst)
{
    int i;
    for (i = 0; i < NEV; i++)
        if (!evq[i].used) {
            ev_t *e = &evq[i];
            e->at = stepno + (uint32_t)(sec / STEP_S);
            e->note = (uint8_t)note, e->vel = vel, e->ang = ang, e->inst = (uint8_t)inst, e->used = 1;
            return;
        }
}
static float phrase(const br_t *b, float at, const mot_t *m, float vel, int inst, float a0, float a1)
{
    float bs_ = beat_s();
    int i, n = 0;
    for (i = 0; i < m->n; i++) {
        float u = m->n > 1 ? (float)i / (float)(m->n - 1) : 0.0f;
        n = pent_note(b, m->d[i]);
        if (i == m->n - 1)
            n = near_chord(b, n);
        note_at(at + (float)m->at[i] * bs_, n, vel * (1.0f - 0.22f * u + (i == 1 ? 0.06f : 0.0f)), a0 + (a1 - a0) * u,
                inst);
    }
    return at + (float)m->at[m->n - 1] * bs_;
}
static int lone_i, run_i, pulse_i;
static void edge_notes(const br_t *b)            /* the breath's glassy notes, written as the flock turns into it */
{
    const style_t *s = pc.s;
    float T = breath_of(bi), notes = pf(P_NOTES), side = trand() * 0.5f, at, r = trand();
    char c = b->edge;
    int i;
    if (par[P_NOTES] == 0)
        return;
    if (notes < 0.5f && r > 0.25f + 1.5f * notes && c != 'p')
        c = '.';
    if (notes > 0.5f && c == '.' && r < (notes - 0.5f) * 1.8f)
        c = r < (notes - 0.5f) * 0.9f ? 't' : 'v';
    at = fm_maxf(T * 0.24f, 1.6f);
    switch (c) {
    case 'c': phrase(b, at, &pc.th[b->th]->call, 0.62f, s->ia, side, side + 0.3f); break;
    case 'n': phrase(b, at, &pc.th[b->th]->ans, 0.58f, s->ia, side + 0.5f, side + 0.2f); break;
    case 't': {
        mot_t m = {2, {pc.th[b->th]->tail[0], pc.th[b->th]->tail[1]}, {0, 6}};
        phrase(b, T * 0.44f, &m, 0.50f, s->ia, side, side + 0.1f);
        break;
    }
    case 'v': phrase(b, T * 0.48f, &LONES[lone_i++ % NA(LONES)], 0.50f, s->ib, 0.08f, 0.42f); break;
    case 'k': phrase(b, T * 0.42f, &RUNS[run_i++ % NA(RUNS)], 0.52f, s->ib, 2.0f, 3.0f); break;
    case 'p': {
        float st = beat_s() * 2.0f, now = (float)stepno * STEP_S;
        int a = (int)((now + T * 0.16f) / st) + 1, z = (int)((now + T * 0.86f) / st);
        for (i = a; i < z; i++) {
            int d = PULSES[(pulse_i + b->first / 4) % NA(PULSES)][(i - a) % 16];
            float u = (float)(i - a) / (float)(z - a);
            if (d > -9 && (notes >= 0.4f || (i & 1) == 0))
                note_at((float)i * st - now, pent_note(b, d), 0.16f + 0.34f * sn(0.5f * u), (float)d * 0.07f, s->ia);
        }
        break;
    }
    }
    if (notes > 0.6f && (c == 'c' || c == 'n') && trand() < (notes - 0.6f) * 2.5f) {   /* a short reply, higher */
        mot_t m = {2, {pc.th[b->th]->tail[1], pc.th[b->th]->tail[0]}, {0, 8}};
        phrase(b, T * 0.66f, &m, 0.40f, s->ib, side + 0.5f, side + 0.6f);
    }
}

/* the breath's chord comes: the voices take it one after another from the leading end, the bass crosses over */
static void bass_to(int pcl, float att)
{
    int n = bs_note ? bs_note : 36, lo = 31 + ((pcl - 31) % 12 + 12) % 12;   /* G1 .. F#2, and A2 at most */
    if (lo + 12 <= 43 && n - lo > 6)
        lo += 12;
    if (lo == bs_note && bs[bs_i].et > 0.0f)
        return;
    bs[bs_i].et = 0.0f;
    bs[bs_i].ek = 1.0f - tau(0.9f);
    bs_i ^= 1;
    bs_note = lo;
    bs[bs_i].inc = mtof((float)lo) / EN_SR;
    bs[bs_i].et = 1.0f;
    bs[bs_i].ek = 1.0f - tau(att);
}
static void tell_chord(const br_t *b)            /* for the screen */
{
    const chd_t *c = chord_of(b);
    en_chord_pcs = chord_pcs(b);
    en_chord_root = (uint8_t)((c->root + b->tr + 24) % 12);
    en_chord_bass = (uint8_t)((c->bass + b->tr + 24) % 12);
    en_chord_sfx = c->sfx;
}
static void turn(int forced)
{
    const br_t *b = &pc.b[bi];
#ifdef EN_HOST
    const chd_t *c = chord_of(b);
#endif
    int i;
    turned = 1;
    for (i = 0; i < EN_NSEC; i++)
        fv[i].swap = (float)(EN_NSEC - i) * 0.085f;
    tell_chord(b);
    bass_to(en_chord_bass, 0.55f);
    for (i = 0; i < NEV; i++)                    /* (nothing left over from the last chord) */
        evq[i].used = 0;
    en_turn_ms = en_now_ms;
    en_turns = en_turns + 1u;
    en_forced = en_forced + (uint32_t)forced;
#ifdef EN_HOST
    if (en_dbg_turn) {
        en_turn_t t = {bi, pc.nb, b->ch, en_chord_root, en_chord_bass, b->tr, c->n, c->g, forced, b->pass, b->fig,
                       b->edge, en_len, breath_of(bi), c->v, c->sfx, en_chord_pcs, joined};
        en_dbg_turn(&t);
    }
#endif
    joined = 0;
    edge_notes(b);
}

/* ------------------------------------------------------------ the plan --- */
/* an evening's passes, by how many its length allows */
static const char *const PLAN[9] = {"A", "A", "AB", "ABA", "ABHA", "AABHA", "AABAHA", "AABBAHA", "AABABHBA"};
static int letter(char c) { return c == 'B' ? PB : c == 'H' ? PH : PA; }
static int common(uint16_t a, uint16_t b)
{
    int i, n = 0;
    for (i = 0, a &= b; i < 12; i++)
        n += a >> i & 1;
    return n;
}
static void put_breath(int ch, int tr, int first, int np, int th, char pass, char fig, char edge)
{
    br_t *b = &pc.b[pc.nb];
    if (pc.nb >= MAXB)
        return;
    b->ch = (uint8_t)ch, b->tr = (int8_t)tr, b->first = (uint8_t)first, b->np = (uint8_t)np, b->th = (uint8_t)th;
    b->pass = pass, b->fig = fig, b->edge = edge;
    pc.nb++;
}
static char nth(const char *s, int k)            /* its letter k, round again past its end */
{
    int n = 0;
    while (s[n])
        n++;
    return s[k % n];
}
static void plan(void)
{
    const style_t *s = pc.s;
    const suite_t *su[2];
    int set[4], n = 0, i, k, m, tr[2], np, nm, occ[2][3] = {{0}}, tries;
    float T = breath_s(), len = (float)LEN_MIN[clampi(par[P_LENGTH], 0, 4)] * 60.0f;
    for (i = 0; i < (int)NSUITE && n < 4; i++)
        if (s->su & SU(i))
            set[n++] = i;
    k = tirand(n);
    su[0] = &SUITES[set[k]];
    su[1] = &SUITES[set[(k + 1) % n]];
    for (tries = 0; tries < 12; tries++) {       /* a key some way from the last one, never the same or a semitone off */
        int d;
        tr[0] = s->lo + tirand(s->hi - s->lo + 1);
        d = ((su[0]->key + tr[0] - last_key) % 12 + 12) % 12;
        if (last_key < 0 || (d > 1 && d < 11 && d != 6))
            break;
    }
    last_key = (su[0]->key + tr[0] + 24) % 12;
    en_key = (uint8_t)last_key;
    en_mode = su[0]->mode;
    {                                            /* the second suite, where it has most in common with the first */
        br_t a = {0}, b = {0};
        int best = -1;
        a.ch = su[0]->p[0], a.tr = (int8_t)tr[0], b.ch = su[1]->p[0];
        tr[1] = tr[0];
        for (i = -5; i <= 4; i++) {
            int c;
            b.tr = (int8_t)i;
            c = common(chord_pcs(&a), chord_pcs(&b)) * 8 - (i < 0 ? -i : i);
            if (c > best)
                best = c, tr[1] = i;
        }
    }
    i = tirand(NA(THEMES));
    pc.th[0] = &THEMES[i];
    pc.th[1] = &THEMES[(i + 1 + tirand(NA(THEMES) - 1)) % NA(THEMES)];
    lone_i = tirand(NA(LONES)), run_i = tirand(NA(RUNS)), pulse_i = tirand(NA(PULSES));
    np = (int)((len - 30.0f - T * 1.5f) / (T * 4.5f) + 0.5f);
    np = clampi(np, 1, (MAXB - 4) / 5);
    nm = np <= 8 ? 1 : (np + 5) / 7;
    pc.nb = 0;
    put_breath(su[0]->p[2 * PZ], tr[0], 0, 1, 0, 'Z', 'U', '.');
    for (m = 0; m < nm; m++) {
        int w = m & 1, c = np * (m + 1) / nm - np * m / nm;
        const char *p = PLAN[clampi(c, 1, 8)];
        for (; *p; p++) {
            int l = letter(*p), v = occ[w][l]++ & 1, first = pc.nb, nc = su[w]->p[2 * l + 1];
            for (k = 0; k < nc; k++)
                put_breath(su[w]->p[2 * l] + k, tr[w], first, nc, l == PA ? w : w ^ 1, *p, nth(FLY[s->fly][l][v], k),
                           nth(EDGES[s->manner][l][v], k));
        }
    }
    m = (nm - 1) & 1;
    put_breath(su[m]->p[2 * PZ], tr[m], pc.nb, 1, 0, 'Z', 'D', 'z');
}

/* ----------------------------------------------------------- the birds --- */
static struct {
    float ox, oy, oz, ph, sp;                    /* its place in the flock, its own slow turning */
} bd[EN_NBIRD];
static float from[S_N], shp[S_N];                /* the shape the figure set off from; the shape now */
static float up_t, up_[EN_NSEC];                 /* in the air (wanted); each section's */
static struct {
    float x, y, z, vx, vy, vz, sx, sy, sz, svx, svy, svz;   /* a section's middle and speed; the sums */
} sec[EN_NSEC];
static float mvx, mvy, mturn, t_air;             /* the flock's speed, how hard it is turning */
static struct {
    float t, rate;
    int8_t dir;
} wave[2];
static int wv_left;                              /* waves still to come in this breath */
static float wv_next;

static void shape_now(void)                      /* the flock's shape, this far through the breath */
{
    const fig_t *f = fig_of(pc.b[bi].fig);
    float t = bt * 100.0f, t0 = 0.0f, u, size = 0.60f + 0.70f * pf(P_STRETCH);
    int k = 0, i;
    while (k < 3 && t >= (float)f->k[k].t) {
        t0 = (float)f->k[k].t;
        k++;
    }
    u = fm_clampf((t - t0) / ((float)f->k[k].t - t0), 0.0f, 1.0f);
    u = 0.35f * u + 0.65f * smooth(u);
    for (i = 0; i < S_N; i++) {
        float a = k ? (float)f->k[k - 1].s[i] * 0.01f : from[i], b = (float)f->k[k].s[i] * 0.01f;
        if (i == S_LEN) {
            a = k && f->k[k - 1].s[i] > 12 ? fm_minf(a * size, 1.12f) : a;
            b = f->k[k].s[i] > 12 ? fm_minf(b * size, 1.12f) : b;
        }
        shp[i] = a + (b - a) * u;
    }
}
static void new_dir(void)                        /* round it comes: what is there now, seen from the other way */
{
    int i;
    for (i = 0; i < S_N; i++)
        from[i] = shp[i];
    from[S_X] = -shp[S_X];
    from[S_ANG] = -shp[S_ANG];
    dirn = -dirn;
}
/* a place along the flock (u 0 .. 1, the leading end 1), as the shape has it */
static void place(float u, float *x, float *y, float *z)
{
    float v = 2.0f * u - 1.0f, L = shp[S_LEN], lx = L * v, ly, lz = 0.0f, c, s, t = t_air, side = u < 0.5f ? -1.0f : 1.0f;
    float pt = shp[S_PART], rg = shp[S_RING];
    ly = shp[S_BEND] * (0.45f - v * v) + shp[S_ESS] * sn(0.5f * v);
    ly += L * 0.10f * sn(u * 1.15f - t * 0.17f);                       /* it ripples, the more the longer it is */
    lx += L * 0.05f * sn(u * 0.8f + t * 0.11f);
    lz += L * 0.22f * sn(u * 0.9f - t * 0.13f + 0.3f);
    if (rg > 0.01f) {
        float a = (u - 0.25f) * 0.95f, r = L * 0.62f;
        lx += (r * 1.15f * sn(a) - lx) * rg;
        ly += (r * 0.62f * cs(a) - ly) * rg;
        lz += (r * 0.75f * cs(a) - lz) * rg;
    }
    if (pt > 0.01f) {                            /* two flocks: each half shorter, one higher */
        lx = lx * (1.0f - 0.35f * pt) + side * 0.17f * pt;
        ly = ly * (1.0f - 0.3f * pt) + side * 0.16f * pt;
        lz += side * 0.2f * pt;
    }
    c = cs(shp[S_ANG] * (100.0f / 360.0f));      /* (angles are in hundredths, like the rest) */
    s = sn(shp[S_ANG] * (100.0f / 360.0f));
    *x = (float)dirn * (shp[S_X] + lx * c - ly * s + 0.05f * sn(t * 0.071f));
    *y = shp[S_Y] + lx * s + ly * c + 0.04f * sn(t * 0.093f + 0.3f);
    *z = shp[S_Z] + lz;
}
static float bank_at(float u)
{
    int w;
    float b = 0.0f;
    for (w = 0; w < 2; w++)
        if (wave[w].rate > 0.0f) {
            float p = wave[w].t * 1.5f - 0.25f, d = (wave[w].dir > 0 ? u : 1.0f - u) - p;
            d = 1.0f - fm_fabsf(d) * (1.0f / 0.24f);
            b += smooth(d);
        }
    return fm_minf(b, 1.0f);
}
static void steer(int i, float dt)
{
    en_bird_t *b = &EN_BIRD[i];
    int sc = i / EN_PERSEC, j;
    float u = ((float)i + 0.5f) * (1.0f / EN_NBIRD), x, y, z, K, th = shp[S_TH], a, c, s, ax, ay, az, up = up_[sc];
    place(u, &x, &y, &z);
    bd[i].ph = wrap1(bd[i].ph + bd[i].sp * dt);  /* inside the flock they wheel round one another */
    a = bd[i].ph;
    c = cs(a), s = sn(a);
    x += th * (bd[i].ox * c - bd[i].oz * s) * (0.8f + 0.5f * shp[S_LEN]);
    z += th * (bd[i].ox * s + bd[i].oz * c);
    y += th * bd[i].oy * (0.9f + 0.1f * c);
    K = 4.6f + 4.4f * u;                         /* the leading end is quickest: a turn travels back from it */
    if (up < 0.5f) {                             /* down: over its own place in the reeds, then in */
        x = (float)dirn * 0.14f + 1.05f * (u - 0.5f) + 0.5f * bd[i].ox;
        y = -0.10f + 0.03f * bd[i].oy;
        z = 0.15f + 0.3f * bd[i].oz;
        K = 2.2f + 1.2f * bd[i].sp;
    }
    ax = K * (x - b->x) - 2.3f * b->vx + 1.1f * (sec[sc].vx - b->vx);
    ay = K * (y - b->y) - 2.3f * b->vy + 1.1f * (sec[sc].vy - b->vy);
    az = K * (z - b->z) - 2.6f * b->vz;
    for (j = 1; j <= 3; j++) {                   /* keeping off one another */
        int o = (i + j * 5) % EN_NBIRD;
        float dx = b->x - EN_BIRD[o].x, dy = b->y - EN_BIRD[o].y, dz = b->z - EN_BIRD[o].z;
        float d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < 0.0025f) {
            float f = (0.0025f - d2) * 900.0f;
            ax += dx * f, ay += dy * f, az += dz * f;
        }
    }
    b->vx += ax * dt, b->vy += ay * dt, b->vz += az * dt;
    {                                            /* seen, or down among the reeds */
        int v = EN_UP[i], want = b->y > 0.03f ? 16 : 0;
        if (want > v)
            EN_UP[i] = (uint8_t)(v + 2 > 16 ? 16 : v + 2);
        else if (want < v)
            EN_UP[i] = (uint8_t)(v - 1);
    }
}
static void fly(void)                            /* a step of the flock */
{
    int i, q4 = (int)(stepno & 3u), s;
    float dt = STEP_S;
    t_air += dt;
    shape_now();
    for (i = 0; i < EN_NSEC; i++) {              /* up or down, a section after another */
        float d = up_t - up_[i];
        if (i == EN_NSEC - 1 || (d > 0.0f ? up_[i + 1] > 0.25f : up_[i + 1] < 0.75f))
            up_[i] += fm_clampf(d, -dt * 0.9f, dt * 0.9f);
    }
    for (i = q4; i < EN_NBIRD; i += 4)
        steer(i, dt * 4.0f);
    for (i = 0; i < EN_NBIRD; i++) {
        en_bird_t *b = &EN_BIRD[i];
        b->x += b->vx * dt;
        b->y += b->vy * dt;
        b->z += b->vz * dt;
    }
    for (i = 0; i < 2; i++)
        if (wave[i].rate > 0.0f && (wave[i].t += wave[i].rate * dt) >= 1.0f)
            wave[i].rate = 0.0f;
    /* measured: a quarter of the sections a step */
    for (s = q4; s < EN_NSEC; s += 4) {
        float x = 0, y = 0, z = 0, vx = 0, vy = 0, vz = 0;
        int k, u = 0;
        for (k = s * EN_PERSEC; k < (s + 1) * EN_PERSEC; k++) {
            const en_bird_t *b = &EN_BIRD[k];
            x += b->x, y += b->y, z += b->z, vx += b->vx, vy += b->vy, vz += b->vz;
            u += EN_UP[k];
        }
#define AV (1.0f / EN_PERSEC)
        sec[s].x = x * AV, sec[s].y = y * AV, sec[s].z = z * AV;
        sec[s].vx = vx * AV, sec[s].vy = vy * AV, sec[s].vz = vz * AV;
        sec[s].sx = (float)u * AV * (1.0f / 16.0f);
#undef AV
        EN_BANK[s] = bank_at(((float)s + 0.5f) * (1.0f / EN_NSEC));
    }
}
static void birds_to(int up)                     /* all of them where the shape wants them, at once */
{
    int i;
    for (i = 0; i < EN_NSEC; i++)
        up_[i] = (float)up, sec[i].vx = sec[i].vy = sec[i].vz = 0.0f;
    up_t = (float)up;
    shape_now();
    for (i = 0; i < EN_NBIRD; i++) {
        en_bird_t *b = &EN_BIRD[i];
        float u = ((float)i + 0.5f) * (1.0f / EN_NBIRD), th = shp[S_TH];
        place(u, &b->x, &b->y, &b->z);
        b->x += th * bd[i].ox, b->y += th * bd[i].oy, b->z += th * bd[i].oz;
        if (!up)
            b->x = (float)dirn * 0.14f + 1.05f * (u - 0.5f) + 0.5f * bd[i].ox, b->y = -0.10f + 0.03f * bd[i].oy;
        b->vx = b->vy = b->vz = 0.0f;
        EN_UP[i] = up ? 16 : 0;
    }
}
/* the bird a glassy note belongs to: the outermost one on that side of the flock, or one along it */
static int edge_bird(float ang)
{
    int i, best = EN_NBIRD / 2;
    float m = -1e9f, c, s;
    if (ang >= 2.0f) {
        int k = clampi((int)((ang - 2.0f) * (float)(EN_NSEC - 1) + 0.5f), 0, EN_NSEC - 1);
        for (i = k * EN_PERSEC; i < (k + 1) * EN_PERSEC; i++)
            if (EN_UP[i] > 8 && EN_BIRD[i].y > m)
                m = EN_BIRD[i].y, best = i;
        return best;
    }
    c = cs(ang), s = sn(ang);
    for (i = 0; i < EN_NBIRD; i++) {
        float d = (EN_BIRD[i].x - en_mx) * c + (EN_BIRD[i].y - en_my) * s;
        if (EN_UP[i] > 8 && d > m)
            m = d, best = i;
    }
    return best;
}

/* ------------------------------------------------- the voices follow it --- */
static void voice_to(fv_t *v, int note)
{
    int d = note - v->note;
    if (note == v->note && !v->xn)
        return;
    if (v->lv < 0.015f || !v->note) {
        v->pit = v->pm = v->pt = (float)note;
        v->xn = 0;
    } else if (d > 7 || d < -7 || par[P_GLIDE] < 8)
        v->xn = (int8_t)note;                    /* too far to slide: out, and in again there */
    else if (v->xn)
        v->xn = (int8_t)note;
    else
        v->pt = (float)note;
    v->note = (uint8_t)note;
}
static float qz;                                 /* the quiet spell's low voices, 0..1 */
static void listen(void)                         /* a step: what the flock does, the voices do */
{
    const br_t *b = &pc.b[bi];
    const chd_t *c = chord_of(b);
    float at[EN_NSEC], tot, mx = 0, my = 0, mz = 0, vx = 0, vy = 0, sp = 0, up = 0, dt = STEP_S, ctr, K, fa, k4;
    float sh = pf(P_SHIMMER), tone = pf(P_TONE), wd = pf(P_WIDTH), gk, r;
    static float tph;
    int i;
    at[0] = 0.0f;
    for (i = 0; i < EN_NSEC; i++) {
        if (i) {
            float dx = sec[i].x - sec[i - 1].x, dy = 1.4f * (sec[i].y - sec[i - 1].y), dz = 0.6f * (sec[i].z - sec[i - 1].z);
            at[i] = at[i - 1] + fm_sqrtf(dx * dx + dy * dy + dz * dz);
        }
        mx += sec[i].x, my += sec[i].y, mz += sec[i].z, vx += sec[i].vx, vy += sec[i].vy, up += sec[i].sx;
    }
    tot = at[EN_NSEC - 1];
    fa = 2.0f - 0.5f * pf(P_STRETCH);            /* this long, the whole ladder */
    k4 = dt * 4.0f;
    ease(&en_len, tot / fa, k4);
    ease(&en_mx, mx * 0.1f, k4 * 2.0f);
    ease(&en_my, my * 0.1f, k4 * 2.0f);
    ease(&en_mz, mz * 0.1f, k4 * 2.0f);
    ease(&en_up, up * 0.1f, k4 * 2.0f);
    vx *= 0.1f, vy *= 0.1f;
    sp = fm_sqrtf(vx * vx + vy * vy);
    ease(&en_spd, sp, k4);
    r = fm_fabsf(vx - mvx) + fm_fabsf(vy - mvy);
    ease(&mturn, r / dt, dt * 3.0f);
    mvx = vx, mvy = vy;
    /* the ladder's gathering note is held by the section that far along */
    ctr = (float)c->g * (float)(EN_NSEC - 1) / (float)(c->n - 1);
    i = (int)ctr;
    r = at[i] + (i < EN_NSEC - 1 ? (at[i + 1] - at[i]) * (ctr - (float)i) : 0.0f);
    K = (float)(c->n - 1) / (fa - 0.25f) * (tot > 0.25f ? 1.0f - 0.25f / tot : 0.0f);   /* (its own thickness is no length) */
    gk = 0.02f + 0.55f * pf(P_GLIDE) * pf(P_GLIDE);
    gk = dt / (gk + dt);
    tph = wrap1(tph + dt * 2.7f);
    ease(&qz, (en_phase == PH_QUIET && quiet_s < quiet_len - 4.0f) || (en_phase == PH_ROOST && bt > 0.7f) ? 1.0f : 0.0f,
         dt / 1.6f);
    for (i = 0; i < EN_NSEC; i++) {
        fv_t *v = &fv[i];
        float x = (at[i] - r) * K, lv, nr, bk = EN_BANK[i] * sh, f, t, pan, g, fc, rg;
        int k, low = i < 4 && qz > 0.02f;
        if (v->swap > 0.0f && (v->swap -= dt) <= 0.0f) {       /* the turn reaches it: the new chord, where it is now */
            v->swap = 0.0f;
            v->ch = (uint8_t)bi;
            v->hold = 0.0f;
        }
        v->hold -= dt;
        {
            const br_t *vb_ = &pc.b[v->ch];
            const chd_t *vc = chord_of(vb_);
            int lo = -vc->g, hi = vc->n - 1 - vc->g, want = v->k;
            f = x - (float)v->k;
            if (f > 0.66f || f < -0.66f)
                want = (int)(x + 64.5f) - 64;
            if (low)
                want = i - vc->g;
            want = clampi(want, lo, hi);
            if (v->hold <= 0.0f) {
                k = vc->v[vc->g + want] + vb_->tr;
                v->k = (int8_t)want;
                if (k != v->note) {
                    voice_to(v, k);
                    v->hold = fm_clampf(breath_s() * 0.075f, 0.9f, 2.0f);
#ifdef EN_HOST
                    if (en_dbg_voice)
                        en_dbg_voice(i, k, chord_pcs(vb_) >> (k % 12) & 1);
#endif
                }
                EN_VNOTE[i] = v->note;
            }
        }
        /* a note too far to slide to */
        if (v->xn) {
            v->xg -= dt / 0.30f;
            if (v->xg <= 0.0f) {
                v->xg = 0.0f;
                v->pit = v->pm = v->pt = (float)v->xn;
                v->xn = 0;
            }
        } else
            v->xg = fm_minf(v->xg + dt / 0.55f, 1.0f);
        v->pm += (v->pt - v->pm) * gk;
        v->pit += (v->pm - v->pit) * gk;
        f = mtof(v->pit);
        t = f * (1.0f + v->det) * (4294967296.0f / EN_SR);
        v->d1 = ((int32_t)((uint32_t)t) - (int32_t)v->i1) / BLK;
        t = f * (1.0f - v->det) * (4294967296.0f / EN_SR);
        v->d2 = ((int32_t)((uint32_t)t) - (int32_t)v->i2) / BLK;
        /* how loud: how much of it is in the air, how near; the quiet spell keeps three low ones */
        nr = 1.0f / (1.0f + 0.55f * fm_maxf(sec[i].z, -0.5f));
        lv = sec[i].sx * nr;
        if (low && i < 3)
            lv = fm_maxf(lv, 0.30f * qz);
        v->lv += (lv - v->lv) * fm_minf(dt / 0.35f, 1.0f);
        rg = 1.0f - 0.010f * (v->pit - 62.0f);
        g = v->lv * v->xg * v->xg * rg * TGAIN[v->type] * (1.0f + 0.55f * bk) *
            (1.0f + 0.50f * bk * sn(tph + (float)i * 0.13f)) * 0.0235f;
        pan = fm_clampf(sec[i].x * 0.85f, -1.0f, 1.0f) * wd * smooth((v->pit - 40.0f) * (1.0f / 22.0f));
        v->dl = (g * (1.0f - 0.85f * pan) - v->gl) * (1.0f / BLK);
        v->dr = (g * (1.0f + 0.85f * pan) - v->gr) * (1.0f / BLK);
        fc = (320.0f + 2500.0f * tone * tone) * (0.55f + 0.75f * fm_clampf(sec[i].y, 0.0f, 1.2f)) * nr * (1.0f + 1.5f * bk) +
             f * (0.7f + 0.6f * tone);
        v->a = onepole(fm_minf(fc, 9000.0f));
    }
}

/* -------------------------------------------------------------- render --- */
static struct {
    float l1[2], l2[2], h[2], g, gt, fc, in;     /* in: coming in, where an evening is joined */
} wg;                                            /* the wings (render_wings) */
static void quiet(void)
{
    int i;
    for (i = 0; i < NV; i++)
        vv[i].on = 0;
    for (i = 0; i < NEV; i++)
        evq[i].used = 0;
    for (i = 0; i < EN_NSEC; i++)
        fv[i].lv = 0.0f;
    for (i = 0; i < 2; i++)
        bs[i].env = bs[i].et = 0.0f;
    bs_note = 0;
    qz = 0.0f;
}
/* a new evening. join 0: the flock rises from the reeds; 1: a power-on, somewhere along the way; 2: after a skip, with
 * the flock still up */
static void new_piece(int join)
{
    int i;
    en_track_no = en_track_no + 1u;
    en_track_seed = en_track_rand(en_seed_base, en_track_no);
    trng = en_track_seed;
    pc.s = sty(style_i);
    plan();
    bi = join == 0 ? 0 : join == 2 ? 1 : 1 + tirand(pc.nb / 2);
    en_phase = join ? PH_FLY : PH_RISE;
    bt = bsec = 0.0f;
    turned = 0;
    wv_left = 0;
    wave[0].rate = wave[1].rate = 0.0f;
    quiet_s = 0.0f;
    skipping = 0;
    joined = join != 0;
    wg.in = join ? 0.0f : 1.0f;
    ec_len_t = fm_clampf(beat_s() * (pc.s->manner == MN_PULSE ? 3.0f : 2.0f), 0.28f, 0.72f) * (EN_SR * 0.5f);
    for (i = 0; i < EN_NSEC; i++) {
        fv[i].type = i & 1 ? pc.s->wb : pc.s->wa;
        fv[i].ch = (uint8_t)bi;
        fv[i].hold = 0.0f;
    }
    tell_chord(&pc.b[bi]);
    if (join != 2) {
        const shp_t *g = &fig_of('R')->k[3];
        dirn = tirand(2) ? 1 : -1;
        for (i = 0; i < S_N; i++)
            from[i] = (float)g->s[i] * 0.01f;
        from[S_X] = -0.3f;
        if (!join)
            from[S_X] = 0.0f, from[S_Y] = 0.12f, from[S_LEN] = 0.20f;
        t_air = trand() * 50.0f;
        birds_to(join);
    } else
        new_dir();
    up_t = en_playing ? 1.0f : 0.0f;
    en_tracks_played++;
}
static void next_breath(void)
{
    const br_t *b = &pc.b[bi];
    if (en_repeat_on && en_phase == PH_FLY && bi == b->first + b->np - 1)
        bi = b->first;                           /* held: the same pass again */
    else if (bi + 1 < pc.nb)
        bi++;
    else {                                       /* they are down */
        en_phase = PH_QUIET;
        quiet_s = 0.0f;
        quiet_len = 18.0f + 10.0f * trand();
        up_t = 0.0f;
        note_at(5.0f + 2.0f * trand(), near_chord(&pc.b[bi], pent_note(&pc.b[bi], 5)), 0.42f, 0.0f, pc.s->ia);
        if (trand() < 0.6f)
            note_at(12.0f + 2.0f * trand(), near_chord(&pc.b[bi], pent_note(&pc.b[bi], 3)), 0.34f, 0.0f, pc.s->ia);
        return;
    }
    new_dir();
    bt = bsec = 0.0f;
    turned = 0;
    en_phase = bi == 0 ? PH_RISE : bi == pc.nb - 1 ? PH_ROOST : PH_FLY;
    wv_left = en_phase == PH_FLY ? pc.s->waves : en_phase == PH_RISE ? 0 : 1;
    wv_next = 0.38f;
}
static void start_wave(int dir)
{
    int w = wave[0].rate > 0.0f;
    wave[w].t = 0.0f;
    wave[w].rate = 1.0f / 2.6f;
    wave[w].dir = (int8_t)dir;
}
static void depart(int join)
{
    quiet();
    fade = 0.0f;
    fade_t = 1.0f;
    fade_rate = 1.0f / (1.6f * EN_SR);
    new_piece(join);
    birds_to(join != 0 && en_playing);
    up_t = en_playing ? 1.0f : 0.0f;
}
static void play_on(int on)
{
    int i;
    if (on && !en_playing) {
        en_playing = 1;
        up_t = en_phase == PH_QUIET || (en_phase == PH_ROOST && bt > 0.72f) ? 0.0f : 1.0f;
        if (bs_note && turned)
            bs[bs_i].et = 1.0f, bs[bs_i].ek = 1.0f - tau(0.8f);
    } else if (!on && en_playing) {              /* resting: the flock drops into the reeds, what rings is let go */
        en_playing = 0;
        up_t = 0.0f;
        for (i = 0; i < NV; i++)
            if (vv[i].on && !vv[i].player)
                damp(&vv[i], 1.0f - tau(0.5f));
        for (i = 0; i < 2; i++)
            bs[i].et = 0.0f, bs[i].ek = 1.0f - tau(0.6f);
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
            if (!skipping) {
                skipping = 1;
                fade_t = 0.0f;
                fade_rate = 1.0f / (1.2f * EN_SR);
            }
            break;
        case C_REPEAT: en_repeat_on = (uint8_t)(a != 0); break;
        case C_SEED_HI: en_seed_base = (en_seed_base & 0xFFFFu) | ub << 16; break;
        case C_SEED_LO: en_seed_base = (en_seed_base & 0xFFFF0000u) | ub; break;
        case C_TRACK_NO:
            en_track_no = (uint32_t)a << 16 | ub;
            depart(0);
            break;
        case C_VISIT:
            en_track_no = 0;
            depart(1);
            break;
        case C_NOTE:
            if (b > 0) {
                key_on(a, (float)b * (1.0f / 127.0f), -1, par[P_KEYS], PT_KEYS, 0.0f);
                glint(EN_KEYBIRD, a, (float)b * (1.0f / 127.0f), par[P_KEYS]);
            } else
                key_off_player(a);
            break;
        case C_PANIC: quiet(); break;
        }
    }
}

static void breathe(void)                        /* a step of the evening */
{
    const br_t *b;
    float T = breath_of(bi), v;
    int i;
    stepno++;
    if (en_phase == PH_QUIET) {
        quiet_s += STEP_S;
        if (quiet_s >= quiet_len) {              /* and up again, in another key */
            new_piece(0);
            return;
        }
    } else {
        bsec += STEP_S;
        bt += STEP_S / T;
        if (bt >= 1.0f)
            next_breath();
    }
    b = &pc.b[bi];
    if (!turned && en_phase != PH_QUIET) {       /* gathered, and coming round: the chord changes */
        v = mvx * (float)dirn;
        if (bi == 0 || joined || (en_len < 0.34f && v > 0.03f))      /* (joined: the voices have it already) */
            turn(0);
        else if ((bsec > 2.6f && en_len < 0.42f) || (en_len > 0.36f && en_len > len0 && bsec > 0.5f) || bsec > 6.0f)
            turn(1);                             /* (or as it begins to open, if it never quite came round) */
    }
    len0 = en_len;
    if (en_phase == PH_ROOST && bt > 0.72f)
        up_t = 0.0f;
    if (wv_left > 0 && bt > wv_next) {           /* the waves, while the flock is out */
        start_wave(wv_left & 1 ? 1 : -1);
        wv_left--;
        wv_next = bt + 0.26f / (float)pc.s->waves + 2.4f / T;
    }
    for (i = 0; i < NEV; i++)
        if (evq[i].used && (int32_t)(stepno - evq[i].at) >= 0) {
            int k = edge_bird(evq[i].ang);
            float pan = EN_BIRD[k].x * 0.9f;
            evq[i].used = 0;
            key_on(evq[i].note, evq[i].vel, 0, evq[i].inst, PT_EDGE, pan);
            glint(k, evq[i].note, evq[i].vel, evq[i].inst);
#ifdef EN_HOST
            if (en_dbg_note)
                en_dbg_note(bsec, evq[i].note, evq[i].vel, b->edge, evq[i].inst);
#endif
        }
    (void)b;
    /* where we are */
    v = en_phase == PH_QUIET ? 1.0f : ((float)bi + bt) / (float)pc.nb;
    en_light = v;
    T = breath_s() * 0.99f * (float)(pc.nb - 2) + breath_of(0) + breath_of(pc.nb - 1);
    en_track_len_ms = (uint32_t)(T * 1000.0f);
    en_track_ms = (uint32_t)(T * 1000.0f * v);
}
static void still(void)                          /* resting: the birds settle, nothing else moves */
{
    stepno++;
    {
        int i;
        for (i = 0; i < NEV; i++)                /* (notes to come wait) */
            evq[i].at++;
    }
}

void en_init(void)
{
    static const float FORM[4][2] = {{520.0f, 130.0f}, {880.0f, 170.0f}, {2500.0f, 260.0f}, {3300.0f, 320.0f}};
    static const float FG[4] = {1.0f, 0.55f, 0.10f, 0.05f};
    static const float FV[4] = {110.0f, 220.0f, 415.0f, 740.0f};
    int i, h, w, k;
    float *p = rv_buf;
    for (i = 0; i <= SN; i++)
        SINT[i] = fm_sinf(FM_TWO_PI * (float)i / (float)SN);
    for (w = 0; w < T_N; w++) {
        float amp[21], rms = 0.0f;
        for (h = 1; h <= 20; h++) {
            float a, fh = (float)h;
            switch (w) {
            case T_STRING: a = fm_powf(fh, -1.15f); break;
            case T_HOLLOW: a = h & 1 ? fm_powf(fh, -1.5f) : 0.16f * fm_powf(fh, -1.3f); break;
            case T_GLASS: a = h == 1 ? 1.0f : h == 2 ? 0.34f : h == 3 ? 0.07f : h == 4 ? 0.16f : h == 6 ? 0.06f : h == 8 ? 0.03f : 0.0f; break;
            case T_REED: a = fm_fabsf(fm_sinf(FM_PI * 0.30f * fh)) * fm_powf(fh, -0.95f); break;
            default: {                           /* sung: a falling source through four formants */
                float f = FV[w - T_VOICE0] * fh;
                a = 0.05f;
                for (k = 0; k < 4; k++) {
                    float d = (f - FORM[k][0]) / FORM[k][1];
                    a += FG[k] / (1.0f + d * d);
                }
                a *= fm_powf(fh, -0.75f);
                if (h == 1)
                    a = fm_maxf(a, 0.5f);
            }
            }
            amp[h] = a;
            rms += a * a * 0.5f;
        }
        rms = 0.45f / fm_sqrtf(rms);
        for (i = 0; i <= WN; i++) {
            float x = (float)i / (float)WN, s = 0.0f;
            for (h = 1; h <= 20; h++)
                if (amp[h] > 0.0f)
                    s += amp[h] * fm_sinf(FM_TWO_PI * (x * (float)h + 0.618f * (float)(h * h % 7)));
            WAVE[w][i] = s * rms;
        }
    }
    for (i = 0; i < P_NPARAMS; i++)
        par[i] = PARAMS[i].def;
    for (i = 0; i < RVN; i++) {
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
    for (i = 0; i < NA(rv_buf); i++)
        rv_buf[i] = 0.0f;
    for (i = 0; i < CH_N; i++)
        ch_buf[i] = 0.0f;
    for (i = 0; i < EC_N; i++)
        ec_bl[i] = ec_br[i] = 0;
    ec_w = ch_w = ec_odd = 0;
    rv_hp = ec_lpl = ec_lpr = ec_in = ec_l0 = ec_l1 = ec_r0 = ec_r1 = 0.0f;
    __builtin_memset(fv, 0, sizeof fv);
    __builtin_memset(bs, 0, sizeof bs);
    rng = 0x9E3779B9u;
    for (i = 0; i < EN_NSEC; i++) {
        fv[i].p1 = xs(&rng);
        fv[i].p2 = xs(&rng);
        fv[i].det = 0.0011f + 0.0006f * (float)(i * 7 % 5) * 0.5f;
        fv[i].xg = 1.0f;
    }
    for (i = 0; i < EN_NBIRD; i++) {             /* each bird's place: most towards the middle, a few well out */
        float a = frand() + frand() - 1.0f, c = frand() + frand() - 1.0f, d = frand() + frand() - 1.0f;
        float e = i % 9 == 4 ? 1.55f : 1.0f;
        bd[i].ox = a * e, bd[i].oy = c * e, bd[i].oz = d * e;
        bd[i].ph = frand();
        bd[i].sp = (i & 1 ? 1.0f : 1.35f) * (0.05f + 0.06f * frand());
    }
    style_i = 0;
    en_playing = 0;
    en_repeat_on = 0;
    en_track_no = 0;
    en_tracks_played = 0;
    en_notes_played = 0;
    en_turns = en_forced = 0;
    last_key = -1;
    depart(0);
    ec_len = ec_len_t;
}

/* the parts' buffers (left, right) */
static float pb[PT_N][2][BLK];
static float hp_l, hp_r, lev, gsm[PT_N];
static float vu_acc_l, vu_acc_r;
static uint32_t vu_n;

static void render_glass(uint32_t n)
{
    int i, m, voices = 0;
    uint32_t j;
    for (i = 0; i < NV; i++) {
        v_t *v = &vv[i];
        float env, et, ek, gl, gr, *ol, *or_, e;
        int alive;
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
        env = v->env, et = v->env_t, ek = v->env_k, gl = v->gl, gr = v->gr;
        ol = pb[v->part][0];
        or_ = pb[v->part][1];
        if (v->inst == I_TINE) {                 /* the FM pair: the index falls to its floor */
            float ph = v->ph, inc = v->inc, ix = v->ix, ixd = v->ix_d, ixf = v->ix_f, amp = v->amp, ad = v->amp_d;
            for (j = 0; j < n; j++) {
                float s = (vb[j] + sn(ph + (ixf + ix) * sn(ph)) * amp);
                ph = wrap1(ph + inc);
                ix *= ixd;
                amp *= ad;
                env += (et - env) * ek;
                s *= env;
                ol[j] += s * gl;
                or_[j] += s * gr;
            }
            v->ph = ph, v->ix = ix, v->amp = amp;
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
        if (n == BLK)
            for (m = 0; m < v->nm; m++)
                v->lvl[m] *= v->rb[m];
        e = fm_maxf(env, et);
        while (v->nm && v->lvl[v->nm - 1] * e < 5e-5f)
            v->nm--;
        alive = v->nm > 0;
        if (v->inst == I_TINE)
            alive |= v->amp * e > 5e-5f;
        if (!alive)
            v->on = 0;
    }
    en_voices = (uint8_t)voices;
}

static void render_flock(uint32_t n)
{
    int i;
    uint32_t j;
    float *ol = pb[PT_FLOCK][0], *or_ = pb[PT_FLOCK][1];
    for (i = 0; i < EN_NSEC; i++) {
        fv_t *v = &fv[i];
        uint32_t p1 = v->p1, p2 = v->p2, i1 = v->i1, i2 = v->i2, d1 = (uint32_t)v->d1, d2 = (uint32_t)v->d2;
        float gl = v->gl, gr = v->gr, dl = v->dl, dr = v->dr, f1 = v->f1, f2 = v->f2, a = v->a;
        const float *T;
        if (gl + gr < 1e-6f && dl + dr <= 0.0f) {
            v->i1 = i1 + d1 * n, v->i2 = i2 + d2 * n;
            continue;
        }
        T = v->type == W_VOICE ? WAVE[T_VOICE0 + clampi(((int)v->note - 48) / 9, 0, 3)] : WAVE[v->type];
        for (j = 0; j < n; j++) {
            uint32_t k1 = p1 >> 23, k2 = p2 >> 23;
            float e1 = (float)(int32_t)(p1 & 0x7FFFFFu) * (1.0f / 8388608.0f);
            float e2 = (float)(int32_t)(p2 & 0x7FFFFFu) * (1.0f / 8388608.0f);
            float s = T[k1] + (T[k1 + 1] - T[k1]) * e1 + T[k2] + (T[k2 + 1] - T[k2]) * e2;
            p1 += i1, p2 += i2;
            i1 += d1, i2 += d2;
            f1 += (s - f1) * a;
            f2 += (f1 - f2) * a;
            ol[j] += f2 * gl;
            or_[j] += f2 * gr;
            gl += dl;
            gr += dr;
        }
        v->p1 = p1, v->p2 = p2, v->i1 = i1, v->i2 = i2;
        v->gl = fm_maxf(gl, 0.0f), v->gr = fm_maxf(gr, 0.0f);
        v->f1 = fm_flush(f1), v->f2 = fm_flush(f2);
    }
}

static void render_bass(uint32_t n)
{
    int i;
    uint32_t j;
    float *ol = pb[PT_BASS][0], *or_ = pb[PT_BASS][1], a = onepole(170.0f + 330.0f * pf(P_TONE)), lo = bs_lo;
    float lv = 0.054f * (0.62f + 0.38f * en_up);
    for (j = 0; j < n; j++)
        vb[j] = 0.0f;
    for (i = 0; i < 2; i++) {
        float ph = bs[i].ph, inc = bs[i].inc, env = bs[i].env, et = bs[i].et, ek = bs[i].ek;
        if (et == 0.0f && env < 1e-4f) {
            bs[i].env = 0.0f;
            continue;
        }
        for (j = 0; j < n; j++) {
            env += (et - env) * ek;
            vb[j] += (wv(WAVE[T_STRING], ph) * 0.8f + sn(ph) * 1.1f) * env;
            ph = wrap1(ph + inc);
        }
        bs[i].ph = ph, bs[i].env = env;
    }
    for (j = 0; j < n; j++) {
        float s;
        lo += (vb[j] - lo) * a;
        s = lo * lv;
        ol[j] += s;
        or_[j] += s;
    }
    bs_lo = fm_flush(lo);
}

/* the wings: soft noise in one broad band, higher and louder the faster the flock goes and the harder it turns; a rustle
 * as it drops into the reeds. It swells and falls away over a second or so; nothing in it is ever short */
static void render_wings(uint32_t n)
{
    int c;
    uint32_t j;
    float kt = (float)n / EN_SR, a, hp, g, tg, pan = fm_clampf(en_mx, -1.0f, 1.0f) * 0.6f * pf(P_WIDTH), dg;
    static float upl;
    float du = fm_fabsf(en_up - upl) / (kt + 1e-6f);
    upl = en_up;
    tg = fm_minf(en_spd * 0.55f + mturn * 0.28f, 1.2f) * en_up * (1.0f / (1.0f + 0.9f * fm_maxf(en_mz, -0.4f))) + fm_minf(du, 1.0f) * 0.25f;
    wg.in = fm_minf(wg.in + kt * (1.0f / 7.0f), 1.0f);          /* (an evening joined: the birds finding their places) */
    tg = tg / (1.0f + 0.7f * tg * tg) * wg.in * wg.in;
    wg.gt += (tg - wg.gt) * fm_minf(kt / 0.5f, 1.0f);
    dg = (wg.gt - wg.g) * fm_minf(kt / 0.3f, 1.0f) / (float)n;
    wg.fc += (600.0f + 1500.0f * fm_minf(wg.gt, 1.2f) - wg.fc) * fm_minf(kt / 0.6f, 1.0f);
    if (wg.g < 1e-4f && wg.gt < 1e-4f)
        return;
    a = onepole(wg.fc), hp = onepole(380.0f);
    for (c = 0; c < 2; c++) {
        float l1 = wg.l1[c], l2 = wg.l2[c], h = wg.h[c], *o = pb[PT_WINGS][c], s = 0.60f * (c ? 1.0f + pan : 1.0f - pan);
        g = wg.g;
        for (j = 0; j < n; j++) {
            l1 += (noise() - l1) * a;
            l2 += (l1 - l2) * a;
            h += (l2 - h) * hp;
            o[j] += (l2 - h) * g * s;
            g += dg;
        }
        wg.l1[c] = fm_flush(l1), wg.l2[c] = fm_flush(l2), wg.h[c] = fm_flush(h);
    }
    wg.g = fm_maxf(wg.g + dg * (float)n, 0.0f);
}

/* the mix: the parts at their levels, the chorus on the flock, the echo, the space; the bus */
static void render_mix(int32_t *out, uint32_t n, float gain)
{
    static const float RS[PT_N] = {0.34f, 0.05f, 0.50f, 0.10f, 0.45f};   /* the space's sends */
    static const float ES[PT_N] = {0.05f, 0.0f, 0.60f, 0.0f, 0.40f};     /* the echo's */
    static const int MP[PT_N] = {P_FLOCK, P_BASS, P_EDGE, P_WINGS, -1};
    uint32_t j;
    int k;
    float g[PT_N], rs[PT_N], es[PT_N], room = pf(P_SPACE), echo = pf(P_ECHO), wd = pf(P_WIDTH);
    float rg = 0.76f + 0.18f * room, rdamp = 0.28f + 0.32f * (1.0f - pf(P_TONE)), wet = 0.18f + 0.50f * room;
    float send = 0.18f + 0.52f * room, fb = 0.25f + 0.37f * echo, ret = 0.75f * echo;
    float hp_a = onepole(28.0f), lv_rel = tau(0.5f), lv_att = 1.0f - tau(0.003f), ea = 1.0f - fm_expf(-FM_TWO_PI * 2700.0f / (EN_SR * 0.5f));
    float cho = 0.22f + 0.20f * wd, chinc = 0.23f / EN_SR, eck = 1.0f - tau(0.25f), rha = onepole(130.0f);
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
        float dl, dr, rin, ein, x, vol, l, r, el, er;
        float pl = pb[PT_FLOCK][0][j], pr = pb[PT_FLOCK][1][j], ml = pb[PT_EDGE][0][j], mr = pb[PT_EDGE][1][j];
        float bl = pb[PT_BASS][0][j], cl = pb[PT_WINGS][0][j], cr = pb[PT_WINGS][1][j];
        float yl_ = pb[PT_KEYS][0][j], yr_ = pb[PT_KEYS][1][j];
        float sm = ml + mr, sp = pl + pr, sk = yl_ + yr_;
        rin = sm * rs[PT_EDGE] + sp * rs[PT_FLOCK] + 2.0f * bl * rs[PT_BASS] + (cl + cr) * rs[PT_WINGS] + sk * rs[PT_KEYS];
        ein = sm * es[PT_EDGE] + sp * es[PT_FLOCK] + sk * es[PT_KEYS];
        dl = pl * g[PT_FLOCK], dr = pr * g[PT_FLOCK];
        {
            float rd, fr_, a, b, s1 = sn(ch_ph), s2 = sn(ch_ph + 0.33f);
            int ri;
            ch_buf[ch_w] = (dl + dr) * 0.5f;
            ch_ph = wrap1(ch_ph + chinc);
            rd = (float)ch_w - (360.0f + 170.0f * s1) + (float)CH_N;
            ri = (int)rd;
            fr_ = rd - (float)ri;
            a = ch_buf[ri & (CH_N - 1)] + (ch_buf[(ri + 1) & (CH_N - 1)] - ch_buf[ri & (CH_N - 1)]) * fr_;
            rd = (float)ch_w - (410.0f + 170.0f * s2) + (float)CH_N;
            ri = (int)rd;
            fr_ = rd - (float)ri;
            b = ch_buf[ri & (CH_N - 1)] + (ch_buf[(ri + 1) & (CH_N - 1)] - ch_buf[ri & (CH_N - 1)]) * fr_;
            ch_w = (ch_w + 1) & (CH_N - 1);
            dl += a * cho;
            dr += b * cho;
        }
        dl += ml * g[PT_EDGE] + yl_ + bl * g[PT_BASS] + cl * g[PT_WINGS];
        dr += mr * g[PT_EDGE] + yr_ + bl * g[PT_BASS] + cr * g[PT_WINGS];
        /* the echo: ping-pong, darker each time round; every other sample */
        ec_in += ein * 0.25f;
        if (ec_odd) {
            int ri = (ec_w - eci) & (EC_N - 1);
            ec_l0 = ec_l1, ec_r0 = ec_r1;
            ec_l1 = (float)ec_bl[ri] * (1.0f / 8192.0f), ec_r1 = (float)ec_br[ri] * (1.0f / 8192.0f);
            ec_lpl += (ec_l1 - ec_lpl) * ea;
            ec_lpr += (ec_r1 - ec_lpr) * ea;
            x = fm_clampf((ec_in + ec_lpr * fb) * 8192.0f, -32767.0f, 32767.0f);
            ec_bl[ec_w] = (int16_t)x;
            x = fm_clampf(ec_lpl * fb * 8192.0f, -32767.0f, 32767.0f);
            ec_br[ec_w] = (int16_t)x;
            ec_w = (ec_w + 1) & (EC_N - 1);
            ec_in = 0.0f;
            el = ec_l0, er = ec_r0;
        } else
            el = (ec_l0 + ec_l1) * 0.5f, er = (ec_r0 + ec_r1) * 0.5f;
        ec_odd ^= 1;
        dl += el * ret;
        dr += er * ret;
        rin += (el + er) * 0.22f * send;
        /* the space */
        {
            float in, y0, y1, y2, y3, y4, y5, sum;
            float *b0 = &rv_d[0][rv_p[0]], *b1 = &rv_d[1][rv_p[1]], *b2 = &rv_d[2][rv_p[2]], *b3 = &rv_d[3][rv_p[3]],
                  *b4 = &rv_d[4][rv_p[4]], *b5 = &rv_d[5][rv_p[5]];
            int i;
            rv_hp += (rin - rv_hp) * rha;        /* nothing low into it */
            in = rin - rv_hp;
            for (i = 0; i < 3; i++) {
                float *d = &ap_d[i][ap_p[i]], v = *d, w = in + 0.62f * v;
                *d = w;
                in = v - 0.62f * w;
                if (++ap_p[i] >= AP_N[i])
                    ap_p[i] = 0;
            }
            y0 = *b0, y1 = *b1, y2 = *b2, y3 = *b3, y4 = *b4, y5 = *b5;
            sum = (y0 + y1 + y2 + y3 + y4 + y5) * (1.0f / 3.0f);
#define LINE(b, y, i, s)                                                                                           \
    rv_lp[i] += ((y - sum) * rg - rv_lp[i]) * (1.0f - rdamp);                                                      \
    *b = rv_lp[i] s in * 0.42f;                                                                                    \
    if (++rv_p[i] >= RV_N[i])                                                                                      \
        rv_p[i] = 0
            LINE(b0, y0, 0, +);
            LINE(b1, y1, 1, -);
            LINE(b2, y2, 2, +);
            LINE(b3, y3, 3, +);
            LINE(b4, y4, 4, -);
            LINE(b5, y5, 5, -);
#undef LINE
            dl += (y0 + y2 * 0.8f - y4 * 0.8f) * wet;
            dr += (y1 + y3 * 0.8f - y5 * 0.8f) * wet;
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
    rv_hp = fm_flush(rv_hp);
    for (k = 0; k < RVN; k++)
        rv_lp[k] = fm_flush(rv_lp[k]);
}

static void clock_ms(uint32_t k)
{
    ms_rem += k * 1000u;
    en_now_ms += ms_rem / 44100u;
    ms_rem %= 44100u;
}

static uint32_t step_left;                       /* samples till the next step */
void en_render(int32_t *out, uint32_t n, uint32_t gain_q12)
{
    float gain;
    drain();
    while (n) {
        uint32_t k, j;
        int p;
        if (!step_left) {                        /* a step: the evening, the birds, the voices */
            step_left = BLK;
            if (skipping && fade < 0.002f) {
                quiet();
                fade_t = 1.0f;
                fade_rate = 1.0f / (1.4f * EN_SR);
                new_piece(2);
            }
            if (en_playing)
                breathe();
            else
                still();
            fly();
            listen();
        }
        k = n > step_left ? step_left : n;
        step_left -= k;
        clock_ms(k);
#ifdef EN_HOST
        if (en_dbg_mute) {
            n -= k;
            continue;
        }
#endif
        gain = (float)gain_q12 * (1.0f / 4096.0f) * 2.0f * fm_db2lin(pc.s->trim);
        for (p = 0; p < PT_N; p++)
            for (j = 0; j < k; j++)
                pb[p][0][j] = pb[p][1][j] = 0.0f;
        render_glass(k);
        render_flock(k);
        render_bass(k);
        render_wings(k);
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
