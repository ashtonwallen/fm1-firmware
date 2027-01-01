/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * ROCKSTEADY RADIO: ashtonwallen, 2026 */
/* ROCKSTEADY RADIO's written music (part of steady.c): the chords, the songs, and the rhythm section's patterns. All of
 * it original.
 *
 * Lengths: s e q h w are a sixteenth, an eighth, a quarter, a half and a whole note, "." half as long again; t is an
 * eighth-note triplet (three to a beat) and T a quarter-note triplet (three to half a bar).
 *
 * Lines: degrees of the major key ("," an octave down, "'" up, "#" and "b" before the degree), "r" a rest. A song in a
 * minor key is written in its relative major, so its home note is 6. */

/* -------------------------------------------------------------- chords --- */
/* root over the key; notes over the root; the plain triad (voicings); the scale's note each alters (in it, out) */
enum { C_I, C_I6, C_I7, C_IV, C_iv, C_V, C_V7, C_ii, C_II7, C_iii, C_III7, C_vi, C_VI7, C_bVII, C_N };
static const struct {
    const char *tok, *sym;
    uint8_t root;
    uint16_t iv, tri;
    int8_t in, out;
} CH[C_N] = {
    {"I", "", 0, 0x091, 0x091, -1, -1},   {"I6", "6", 0, 0x291, 0x091, -1, -1},  {"I7", "7", 0, 0x491, 0x491, 10, 11},
    {"IV", "", 5, 0x091, 0x091, -1, -1},  {"iv", "m", 5, 0x089, 0x089, 8, 9},    {"V", "", 7, 0x091, 0x091, -1, -1},
    {"V7", "7", 7, 0x491, 0x491, -1, -1}, {"ii", "m", 2, 0x089, 0x089, -1, -1},  {"II7", "7", 2, 0x491, 0x491, 6, 5},
    {"iii", "m", 4, 0x089, 0x089, -1, -1}, {"III7", "7", 4, 0x491, 0x491, 8, 7}, {"vi", "m", 9, 0x089, 0x089, -1, -1},
    {"VI7", "7", 9, 0x491, 0x491, 1, 0},  {"bVII", "", 10, 0x091, 0x091, 10, 11},
};

/* --------------------------------------------------------------- songs --- */
typedef struct {
    const char *title;
    uint8_t home;                                /* the chord it comes home to */
    uint8_t key[3];                              /* major keys (pitch classes) that suit its bass line and its horns */
    const char *chi, *in, *bi;                   /* the intro, four bars: chords, the figure, the bass */
    const char *cha, *a, *a2, *ba, *ha;          /* the verse, eight: chords, the tune, its second way, the bass, the answers */
    const char *chb, *b, *bb, *pb;               /* the chorus, eight: chords, the tune, the bass, what goes on behind it */
    const char *s1, *s2;                         /* two solos over the verse */
} song_t;
enum { T_COAT, T_TUES, T_SEAT, T_POST, T_SUNDAY, T_TEN, T_COUNT, T_SALT, T_BENCH, T_GATE, T_LONG, T_REASONS, T_SWEET,
       T_MOTHER, T_BAKERY, T_CHAIRS, T_DOUBLE, T_DEAL, T_NSONGS, T_NONE = 255 };
static const song_t SONGS[T_NSONGS] = {
    {"Borrow My Coat", C_I, {0, 2, 3},
     "I|vi|IV|V",
     "3e 5e 6e 5e 3h|1e 3e 5e 3e 6,h|4e 6e 1'e 6e 4h|5e 4e 3e 2e 7,q rq",
     "1q re 1e 3q 5q|6,q re 6,e 1q 3q|4,q re 4,e 6,q 1q|5,q re 5,e 7,e 2e rq",
     "I|vi|IV|V|I|vi|ii V|I",
     "re 5e 6e 5e 3q. 1e|3h. rq|re 4e 5e 6e 4q. 1e|2h. rq|re 5e 6e 5e 1'q. 5e|6q. 5e 3q rq|4e 4e 6e 4e 5q 2e 7,e|1h. rq",
     "re 5e 6e 5e 3e 2e 1q|re 3e 5e 3e 6,q rq|re 4e 5e 6e 4e 3e 1q|2q. 3e 2q rq|re 5e 6e 5e 1'q. 2'e|1'e 7e 6e 5e 3q rq|"
     "4e 4e 6e 4e 5q 2e 7,e|1h. rq",
     "1q re 1e 3q 5q|6,q re 6,e 1q 3q|4,q re 4,e 6,q 1q|5,q re 5,e 7,e 2e rq|1q re 1e 3q 5q|6q re 5e 3q 1q|"
     "2q re 4e 5,q 7,q|1q re 3e 2e 1e rq",
     "rw|rh 1'e 1'e 6q|rw|rh 7e 7e 5q|rw|rh. 1'e 6e|rw|rh 5e 5e 6e 5e",
     "IV|V|I|vi|IV|V|I IV|I V",
     "6q 6e 5e 6q 1'q|7e 5q. 5h|5q 5e 6e 5q 3q|3q. 1e 1h|6q 6e 5e 6q 1'q|2'q. 1'e 7q 5q|1'e 1'e 7e 5e 6q 4q|3h 2q rq",
     "4,q re 4,e 6,q 1q|5,q re 5,e 7,q 2q|1q re 3e 5q 3q|6q re 5e 3q 1q|4q re 3e 1q 6,q|5,q re 6,e 7,q 2q|1q 3q 4q 6,q|1q re 1e 5,q rq",
     "1'w|7w|1'w|1'w|1'w|7w|5h 6h|5h 5h",
     "5q. 6e 5e 3e 1q|re 1e 3e 5e 6h|6e 5e 6e 1'e 6q. 4e|5T 4T 2T 7,h|re 1e 3e 5e 1'q 1'q|3'q. 2'e 1'e 7e 6q|"
     "4e 6e 1'e 6e 7e 5e 4e 2e|3q. 2e 1q rq",
     "5e 5e re 5e 5e 6e 5q|3e 3e re 3e 3e 5e 6q|1'e 1'e re 1'e 1'e 6e 4q|7e 7e re 6e 5h|1'e 5e re 5e 1'e 2'e 3'q|3'e 1'e re 6e 1'h|"
     "4e 6e 2'e 6e 7e 5e 2q|1e 3e 5e 3e 1q rq"},

    {"You Said Tuesday", C_I, {10, 0, 3},
     "I IV|I V|I IV|V7",
     "5T 3T 5T 6q. 5e|5T 3T 1T 2h|5T 3T 5T 6q. 1'e|7T 6T 5T 4T 2T 7,T",
     "1q. 3e 4q. 6,e|1q 3q 5,h|1q. 3e 4q. 6,e|5,q 7,q 2q rq",
     "I|I IV|I|V|I|I IV|I V|I",
     "3T 2T 3T 5q. 6e|5e 3q. 4q. 1e|3T 2T 3T 5q. 6e|5e 2q. rh|3T 2T 3T 5q. 1'e|7e 5q. 6q. 4e|5T 3T 1T 2T 3T 4T|3e 1q. rh",
     "3T 2T 3T 5e 6e 1'q|5e 3q. 4e 3e 1q|3T 2T 3T 5e 6e 5q|5e 2q. rh|3T 5T 6T 1'q. 1'e|7e 5q. 6e 1'e 6q|5T 3T 1T 2T 3T 4T|3e 1q. rh",
     "1q 1e 3e 5q rq|1q. 3e 4q. 6e|1q 1e 3e 5q rq|5,q 5,e 7,e 2q rq|1q 1e 3e 5q rq|1q. 3e 4q 6q|5q 3q 5,q 7,q|1q 5,e 6,e 1q rq",
     "rw|rw|rw|rh 4e 5e 4e 2e|rw|rw|rw|rh 1'e 6e 5e 3e",
     "vi|ii|V|I|vi|ii|IV V|I",
     "re 1'e 1'e 7e 6q 5q|re 6e 6e 5e 4h|re 5e 5e 4e 2q 4q|3q. 5e 5q rq|re 1'e 1'e 7e 6q 1'q|re 2'e 2'e 1'e 6h|"
     "1'T 6T 4T 5T 6T 7T|1'h rh",
     "6,q. 6,e 1q 3q|2q. 2e 4q 6q|5q. 5e 4q 2q|1q. 3e 5q rq|6,q. 6,e 1q 3q|2q. 2e 4q 2q|4q 4e 4e 5q 5,q|1q 5,e 6,e 1q rq",
     "3w|4w|2w|3w|3w|4w|4h 4h|3w",
     "re 5e 1'e 5e 5T 6T 5T|3q 1q 4e 6e 1'q|re 5e 1'e 5e 3'q. 1'e|2'e 7e 5q rh|1'e 7e 5e 3e 1q. 3e|5e 3e 5q 6q. 1'e|"
     "1'T 5T 3T 4T 2T 7,T|1q. 3e 1q rq",
     "1'q. 6e 5h|1'q 5q 6q. 4e|1'q. 6e 5q 3q|2e 4e 5e 7e 2'h|1'T 1'T 6T 5h|1'T 5T 3T 6T 6T 4T|5e 3e 1q 2e 4e 7q|1'q. rq. rq"},

    {"Keep My Seat", C_I, {9, 0, 2},
     "I|IV|I|V",
     "5e 5s 6e. 5e 3q 1q|4e 4s 6e. 4e 1'h|5e 5s 6e. 5e 3q 1q|2e 2s 3e. 4e 2h",
     "1e. 1s re 3e 5q 3q|4e. 4s re 6e 4q 1q|1e. 1s re 3e 5q 3q|5q re 4e 2q 7,q",
     "I|IV|I|IV|I|IV|ii V|I",
     "1e 3s 5e. 3e 5h|6e 6s 5e. 4e 6h|1e 3s 5e. 3e 5q 1'q|1'e 6s 5e. 4e 4q rq|1e 3s 5e. 3e 5h|6e 6s 5e. 6e 1'h|"
     "6e 4s 6e. 4e 5e 4s 2e. 7,e|1q. rq. rq",
     "1e 3s 5e. 6e 5q 3q|6e 6s 5e. 4e 6q 4q|1e 3s 5e. 6e 1'h|1'e 6s 5e. 4e 4q rq|1e 3s 5e. 6e 5q 3e 5e|6e 6s 1'e. 6e 1'q 2'e 1'e|"
     "6e 4s 6e. 4e 5e 4s 2e. 7,e|1q. rq. rq",
     "1e. 1s re 3e 5q 3q|4e. 4s re 6e 4q 1q|1e. 1s re 3e 5q 3q|4e. 4s re 6e 4q 3e 2e|1e. 1s re 3e 5q 3q|4e. 4s re 6e 4q 1q|"
     "2e. 2s re 4e 5q 7,q|1q re 3e 5,e 7,e rq",
     "rw|rh re 1'e 6e 4e|rw|rh. 1'e 6e|rw|rh re 6e 1'e 6e|rw|rh 5e 5s 6e. 5e",
     "IV|I|IV|I|IV|I|II7|V7",
     "1'e 1's 1'e. 6e 4q 6q|5h rh|1'e 1's 1'e. 6e 4q 6q|3h rh|1'e 1's 1'e. 6e 4q 6q|5q 1'q 3'q 1'q|2'e 2's 1'e. 6e #4q 6q|5h rh",
     "4e. 4s re 6e 4q 6,q|1e. 1s re 3e 5q 3q|4e. 4s re 6e 4q 6,q|1e. 1s re 5,e 1q rq|4e. 4s re 6e 4q 6,q|1e. 1s re 3e 5q 1q|"
     "2e. 2s re 3e #4q 6q|5e. 5s re 4e 2q 7,q",
     "rw|re 3e 3e 5e 3q rq|rw|re 5e 5e 6e 5q rq|rw|rw|rw|re 5e 5e 4e 2q 7,q",
     "5e 3s 5e. 6e 5h|re 1'e 1'e 6e 4q 6q|5e 6s 1'e. 3'e 1'q 5q|6e 5e 4e 1e 4h|3s 4s 5e 5e 6e 5q 3'q|2'e 1'e 6e 4e 1'h|"
     "4e 6s 2'e. 1'e 7e 5s 4e. 2e|3q 1q rh",
     "1'q 1's 6e. 5h|1'q 1's 6e. 4h|1'q 1's 6e. 5e 3e 5q|6e 4e 6e 1'e 1'h|3'q 3's 2'e. 1'h|1'q 1's 2'e. 1'e 6e 4q|"
     "4e 6s 2'e. 6e 7e 5s 4e. 2e|1q 3q 1q rq"},

    {"Nothing in the Post", C_I, {0, 5, 3},
     "IV|iv|I V|I",
     "re 6e 1'e 6e 1'h|re b6e 1'e b6e 1'h|5q. 3e 2q. 7,e|1h rh",
     "4h re 4e 6q|4h re 4e b6q|5q 3q 5,q 7,q|1q rq 5,q rq",
     "I|iii|IV|V|I|iii|ii V|I",
     "5h 3q. 5e|7h 5q rq|6h 4q. 6e|5h. rq|5h 3q. 5e|7q. 6e 7q 5q|6q 4q 5q. 4e|3h rh",
     "5h 3e 5e 3q|7h 5q rq|6h 4e 6e 1'q|7e 6e 5h rq|5h 3e 5e 1'q|7q. 1'e 7q 5q|6q 4q 5e 6e 5e 4e|3h rh",
     "1h re 1e 1q|7,h re 7,e 7,q|6,h re 4,e 6,q|5,h re 5,e 7,q|1h re 1e 3q|7,h re 7,e 5,q|2q 4q 5,q 7,q|1q 3q 5q rq",
     "rw|rh. 5e 3e|rw|rh 2e 4e 5e 4e|rw|rh. 7e 5e|rw|rh 5e 6e 5e 3e",
     "IV|iv|I|VI7|ii|V7|I|I",
     "re 6e 1'e 6e 1'h|re b6e 1'e b6e 1'h|re 5e 1'e 5e 3'q. 1'e|#1'h 3'q rq|2'q. 1'e 6h|7q. 6e 4q 2q|3q. 2e 1h|rw",
     "4q. 4e 6q 4q|4q. 4e b6q 4q|1q. 1e 3q 5q|6q. 6e 5q 3q|2q. 2e 4q 6q|5q. 4e 2q 7,q|1q 3q 5q 3q|1q rq 5,q rq",
     "6w|b6w|5w|5w|4w|4w|3w|3w",
     "re 3e 5e 6e 5h|re 5e 7e 2'e 7h|re 6e 1'e 2'e 1'q 6q|7e 1'e 7e 5e 2h|re 3e 5e 1'e 3'h|2'e 3'e 2'e 7e 5h|4T 6T 1'T 7T 5T 4T|3q. 2e 1q rq",
     "1'h 5h|7h 5h|6q 1'q 6q 4q|5h 7q 2'q|3'h 1'h|7q. 2'e 7q 5q|4q 6q 7q. 5e|1'h. rq"},

    {"Someone Else's Sunday", C_vi, {0, 10, 3},
     "vi|ii|III7|vi",
     "3e 6e 1'e 6e 3'h|2'e 1'e 6e 4e 2'h|7e 1'e 7e #5e 3h|6q rq rh",
     "6,e 6,e rq re 1e 3q|2e 2e rq re 4e 6q|3e 3e rq re 2e 7,q|6,q re 3e 6,q rq",
     "vi|ii|vi|III7|vi|ii|III7|vi",
     "re 3e 6e 3e 1'q. 7e|6q. 4e 2h|re 3e 6e 3e 1'q. 2'e|7h. rq|re 3e 6e 3e 3'q. 1'e|2'q. 1'e 6h|7e 7e 1'e 7e #5q 3q|6h. rq",
     "re 3e 6e 3e 1'e 2'e 1'q|6q. 4e 2h|re 3e 6e 1'e 3'q 1'q|7h. rq|re 3e 6e 1'e 3'q. 1'e|2'e 1'e 6e 4e 6h|7e 7e 1'e 7e #5q 3q|6h. rq",
     "6,e 6,e rq re 1e 3q|2e 2e rq re 4e 6q|6,e 6,e rq re 1e 3q|3e 3e rq re 2e 7,q|6,e 6,e rq re 1e 3q|2e 2e rq re 4e 6q|"
     "3e 3e rq #5,q 7,q|6,q 3q 1e 7,e 6,q",
     "rw|rh 6,e 2e 4e 6e|rw|rh 7e 1'e 7e #5e|rw|rh. 4e 6e|rw|rh 3e 6e 1'e 6e",
     "IV|I|ii|vi|IV|I|III7|vi",
     "1'q 1'e 1'e 6q 1'q|5h 3q rq|6q 6e 6e 4q 6q|3h. rq|1'q 1'e 1'e 6q 1'q|3'q 1'q 5q 1'q|7q. 1'e 7q #5q|6h. rq",
     "4q. 4e 6q 4q|1q. 1e 3q 5q|2q. 2e 4q 2q|6,q. 6,e 1q 3q|4q. 4e 6q 4q|1q. 1e 3q 1q|3q 3e 2e 7,q #5,q|6,q re 3e 6,q rq",
     "6w|5w|4w|3w|6w|5w|#5w|6w",
     "6q. 1'e 7e 6e 3q|re 2e 4e 6e 2'h|1'e 7e 6e 3e 6h|re 3e #5e 7e 2'q 7q|3'q. 2'e 1'e 7e 6q|re 6e 2'e 1'e 6q 4q|3T #5T 7T 2'T 1'T 7T|6h. rq",
     "6q re 6e 1'e 7e 6q|6q re 6e 4e 3e 2q|6q re 6e 1'e 2'e 3'q|7q re 7e 7e 6e #5q|3'q re 3'e 3'e 2'e 1'q|2'q re 2'e 2'e 1'e 6q|"
     "7e #5e 3e #5e 7q 2'q|1'e 7e 6q 6q rq"},

    {"Ten to Eight", C_I, {10, 0, 3},
     "I VI7|ii V7|I VI7|ii V7",
     "1'e 5e 3e 5e #1'q. 6e|6e 4e 2e 4e 7q. 5e|1'e 5e 3e 5e #1'q. 3'e|2'e 1'e 6e 4e 5q rq",
     "1q. 3e 6,q re #1e|2q. 4e 5,q re 7,e|1q. 3e 6,q re #1e|2q. 4e 5q re 4e",
     "I VI7|ii V7|I VI7|ii V7|I I7|IV iv|I V7|I",
     "5e 5e 3e 5e 6q 5q|4q. 2e 7,q rq|5e 5e 3e 5e 6q #1'q|2'q 6q 5q rq|1'q. 5e b7q. 5e|6q. 4e b6q. 4e|5q 3e 1e 2q 7,q|1h rh",
     "5e 5e 3e 5e 6e #1'e 6q|4q. 2e 7,q rq|5e 5e 3e 5e #1'q 3'q|2'e 1'e 6q 5q rq|1'q. 5e b7q. 5e|6q. 4e b6q. 4e|5e 3e 1e 3e 2q 7,q|1h rh",
     "1q. 3e 6,q re #1e|2q. 4e 5,q re 7,e|1q. 3e 6,q re #1e|2q. 4e 5q re 4e|3q. 1e b7,q re 1e|6,q. 1e b6,q re 1e|5,q. 1e 5,q re 7,e|1q 5,e 6,e 1q rq",
     "rw|rh. 2e 4e|rw|rh re 7e 6e 5e|rw|rw|rw|rh 3e 5e 6e 5e",
     "IV V|iii vi|IV V|I I7|IV V|iii vi|ii V|I",
     "re 6e 1'e 6e 7q. 5e|re 5e 7e 5e 6h|re 6e 1'e 6e 2'q. 1'e|1'h b7q rq|re 6e 1'e 6e 7q. 5e|re 5e 7e 2'e 1'h|2'e 1'e 6e 4e 5q 7q|1'h rh",
     "4q. 4e 5q re 4e|3q. 3e 6,q re 1e|4q. 4e 5q re 5e|1q. 3e b7,q re 3e|4q. 4e 5q re 4e|3q. 5e 6q re 3e|2q. 4e 5,q re 7,e|1q 5,e 6,e 1q rq",
     "6h 7h|7h 6h|6h 7h|5h 5h|6h 7h|7h 6h|6h 5h|5w",
     "5q. 1'e 3'e #1'e 6q|re 2'e 1'e 6e 7q 5q|re 3e 5e 1'e 3'q #1'q|2'e 1'e 6e 4e 5e 7e 2'q|3'e 1'e 5q 3'e 1'e b7q|6e 1'e 6e 4e b6e 1'e b6e 4e|"
     "5T 3T 1T 2T 4T 7T|1'q. 5e 1'q rq",
     "1'e 1'e re 1'e #1'e #1'e rq|2'e 2'e re 2'e 7e 7e rq|1'e 1'e re 1'e #1'e 3'e rq|2'e 1'e 6e 4e 7h|5e 1'e 5e 3e 5e b7e 5e 3e|"
     "4e 6e 1'e 6e 4e b6e 1'e b6e|1'q 5q 4e 2e 7,q|1q 3q 1q rq"},

    {"Count Me Present", C_I, {10, 0, 2},
     "I|IV|I|V",
     "re 3e 5e 6e 5q. 3e|re 4e 6e 1'e 6q. 4e|re 3e 5e 6e 5q 1'q|7e 6e 5e 4e 2q rq",
     "1e 1e rq 5,e 6,e 1q|4e 4e rq 1e 2e 4q|1e 1e re 3e 5e 3e rq|5e 5e re 4e 2e 7,e rq",
     "I|I|IV|I|I|I|V7|I",
     "1'e 1'e 6e 5e rh|rh. 5e 6e|1'e 1'e 6e 4e rh|rh. 5e 6e|1'e 1'e 6e 5e 3q rq|re 3e 5e 6e 5q rq|4e 4e 5e 4e 2q 7,q|1q. rq. rq",
     "1'e 2'e 1'e 5e rh|rh. 5e 6e|1'e 2'e 1'e 4e rh|rh. 5e 6e|1'e 1'e 6e 5e 3e 5e 1'q|re 3e 5e 6e 5q 3q|4e 4e 5e 4e 2e 4e 7,q|1q. rq. rq",
     "1e 1e rq 5,e 6,e 1q|1e 1e re 3e 5e 3e rq|4e 4e rq 1e 2e 4q|1e 1e rq 5,e 6,e 1q|1e 1e rq 5,e 6,e 1q|1e 1e re 3e 5e 3e 1q|"
     "5,e 5,e re 2e 4e 2e 7,q|1e 1e re 5,e 1q rq",
     "rh re 3e 5e 6e|5q. 3e rh|rh re 4e 6e 1'e|5q. 3e rh|rw|rw|rw|rh 5e 5e 6e 5e",
     "vi|vi|ii|ii|V7|V7|I|I V",
     "1'q. 1'e 1'q 7e 6e|3h. rq|6q. 6e 6q 5e 4e|2h. rq|5q. 5e 5q 6e 7e|2'h. rq|1'e 1'e 7e 5e 3q 5q|1'q rq rh",
     "6,q. 6,e 1q 3q|6q 5e 3e 1q rq|2q. 2e 4q 6q|2q 1e 6,e 2q rq|5,q. 5,e 7,q 2q|5q 4e 2e 7,q rq|1q. 1e 3q 5q|1q rq 5,e 6,e 7,q",
     "3w|3w|4w|4w|4w|4w|3w|3h 2h",
     "re 5e 5e 6e 1'q. 6e|5e 6e 5e 3e 1h|re 4e 6e 1'e 6q. 4e|5e 3e 1e 3e 5h|re 1'e 1'e 3'e 1'q 5q|re 1'e 1'e 3'e 1'e 6e 5q|7e 2'e 1'e 7e 5e 4e 2q|1q. 3e 1q rq",
     "1'q re 5e 1'e 5e 6q|5q re 3e 5e 3e 1q|1'q re 4e 1'e 6e 4q|5q re 3e 5h|3'q re 1'e 3'e 1'e 5q|1'q re 5e 1'e 5e 3q|2'e 7e 5e 4e 2e 4e 5e 7e|1'q rq rh"},

    {"Salt in the Sugar", C_I, {2, 9, 0},
     "I|bVII|IV|I",
     "1'e 1'e 5e 3e 5h|b7e b7e 4e 2e 4h|6e 6e 4e 1e 4q 6q|5q. 3e 1q rq",
     "1e. 3s 5e re 5e 3e 1q|b7,e. 2s 4e re 4e 2e b7,q|6,e. 1s 4e re 4e 1e 6,q|1e. 3s 5e re 5,e 6,e 1q",
     "I|bVII|IV|I|I|bVII|IV V|I",
     "5e 5e 6e 5e 3q 1q|4e 4e 5e 4e 2h|1e 1e 4e 6e 1'q 6q|5h. rq|5e 5e 6e 5e 1'q. 5e|b7e b7e 1'e b7e 4h|6q 4q 5e 4e 2e 7,e|1h. rq",
     "5e 5e 6e 5e 3e 5e 1'q|4e 4e 5e 4e 2h|1e 1e 4e 6e 1'e 2'e 1'q|5h. rq|5e 5e 6e 5e 1'q. 5e|b7e b7e 1'e b7e 4q 2q|6q 4q 5e 4e 2e 7,e|1h. rq",
     "1e. 3s 5e re 5e 3e 1q|b7,e. 2s 4e re 4e 2e b7,q|6,e. 1s 4e re 4e 1e 6,q|1e. 3s 5e re 5,e 6,e 1q|1e. 3s 5e re 5e 3e 1q|"
     "b7,e. 2s 4e re 4e 2e b7,q|4e. 4s 1e re 5,e 7,e 2q|1e. 3s 5e re 1q rq",
     "rw|rh re 2e 4e b7e|rw|rh 5e 6e 5e 3e|rw|rh re 4e b7e 2'e|rw|rh re 5e 6e 5e",
     "IV|IV|I|I|II7|II7|V|V7",
     "4q 6q 1'q. 1'e|1'e 6q. rh|3q 5q 1'q. 1'e|1'e 5q. rh|2q #4q 1'q. 1'e|1'e 6q. rh|7q 6q 5q 6q|5h. rq",
     "4q. 1e 4q 6q|4q. 1e 4q rq|1q. 5,e 1q 3q|1q. 5,e 1q rq|2q. 6,e 2q #4q|2q. 6,e 2q rq|5,q. 7,e 2q 4q|5q 4q 2q 7,q",
     "rw|rh re 1'e 6e 4e|rw|rh re 1'e 5e 3e|rw|rh re 1'e 6e #4e|2w|4w",
     "1'e 5e 6e 5e 3e 5e 1'q|re b7e 2'e b7e 4q b7q|1'q. 6e 4e 6e 1'q|3'e 1'e 5e 3e 5h|re 5e 1'e 3'e 1'q. 5e|2'q. b7e 4e b7e 2'q|1'e 6e 4e 6e 7e 5e 2'q|1'h. rq",
     "3'e 1'e 5q 3'e 1'e 5q|2'e b7e 4q 2'e b7e 4q|1'e 6e 4q 1'e 6e 4q|5e 6e 5e 3e 1h|3'e 1'e 5q 3'e 1'e 5q|2'e b7e 4q 2'e b7e 4q|"
     "1'e 6e 4e 6e 7e 5e 2e 5e|1'h. rq"},

    {"Half the Bench", C_I, {3, 10, 0},
     "IV V|I vi|ii V|I",
     "6q 6e 1'e 7q. 5e|5q 5e 1'e 6h|6e 5e 4e 2e 5q 7q|1'h rh",
     "4q. 4e 5q 5,q|1q. 3e 6,q 1q|2q. 4e 5q 5,q|1q. 5,e 1q rq",
     "I|vi|ii|V7|I|vi|ii V7|I",
     "1'q. 7e 5h|1'q. 7e 6h|6q. 5e 4h|re 2e 4e 6e 5h|1'q. 7e 5q 3q|6q. 5e 3q 1q|re 2e 3e 4e 5q 7,q|1h. rq",
     "1'q. 7e 5e 3e 5q|1'q. 7e 6h|6q. 5e 4e 2e 4q|re 2e 4e 6e 5h|1'q. 2'e 1'e 5e 3q|6q. 5e 3q 1q|re 2e 3e 4e 5q 7,q|1h. rq",
     "1q. 5,e 1e 3e rq|6,q. 3e 6,e 1e rq|2q. 6,e 2e 4e rq|5,q. 2e 5,e 7,e rq|1q. 5,e 1e 3e rq|6,q. 3e 6,e 1e rq|2q 4q 5q 5,q|1q. 5,e 1q rq",
     "rh. 3e 5e|rh. 1'e 6e|rh. 4e 6e|rw|rw|rw|rw|rh 5e 3e 5e 6e",
     "IV V|I vi|IV V|I|IV V|I vi|ii V|I",
     "6q 6e 1'e 7q. 5e|5q 5e 1'e 6h|6q 6e 1'e 7q 2'q|1'h. rq|6q 6e 1'e 7q. 5e|5q 5e 1'e 3'q 1'q|2'e 1'e 6q 7e 6e 5q|1'h. rq",
     "4q. 4e 5q 5,q|1q. 3e 6,q 1q|4q. 4e 5q 4q|3e 2e 1q 5,q rq|4q. 4e 5q 5,q|1q. 3e 6q 3q|2q. 4e 5q 5,q|1q. 5,e 1q rq",
     "4h 4h|3h 3h|4h 4h|3w|4h 4h|3h 3h|4h 4h|3w",
     "re 3e 5e 1'e 7e 5e 3q|re 6e 1'e 3'e 1'h|2'q. 1'e 6e 4e 2q|re 5e 7e 2'e 7h|1'T 7T 5T 3q 5q|6T 1'T 3'T 1'q 6q|4e 6e 2'e 1'e 7e 5e 2e 7,e|1q. 3e 1q rq",
     "5T 5T 6T 5h|3T 3T 5T 6h|4T 4T 6T 2'h|7T 6T 5T 4h|5T 5T 1'T 3'h|3'T 2'T 1'T 6h|4T 6T 2'T 7T 5T 2T|1h. rq"},

    {"Who Locked the Gate", C_vi, {0, 10, 2},
     "vi|vi|IV|III7",
     "6e 6s 6e. 5e 6q 3q|re 1'e 1'e 7e 6h|4e 4s 4e. 6e 1'q 6q|7e 1'e 7e #5e 3q rq",
     "6,e. 6,s re 3e 5e 3e rq|6,e. 6,s rq 1e 2e 3q|4e. 4s rq 6e 5e 4q|3e. 3s re 2e 7,e #5,e rq",
     "vi|vi|ii|vi|vi|vi|III7|vi",
     "6e 6s 6e. 5e 6q 3q|re 1'e 1'e 7e 6h|2'e 2's 2'e. 1'e 2'q 6q|re 1'e 1'e 7e 6h|6e 6s 6e. 5e 6q 3q|re 1'e 1'e 2'e 3'h|2'e 1'e 7e #5e 7q 3q|6q. rq. rq",
     "6e 6s 6e. 5e 6e 3e 6q|re 1'e 1'e 7e 6h|2'e 2's 2'e. 1'e 2'e 1'e 6q|re 1'e 1'e 7e 6h|6e 6s 6e. 5e 6q 3q|re 1'e 1'e 2'e 3'q 1'q|"
     "2'e 1'e 7e #5e 7q 3q|6q. rq. rq",
     "6,e. 6,s re 3e 5e 3e rq|6,e. 6,s rq 1e 2e 3q|2e. 2s rq 6e 5e 4q|6,e. 6,s rq 1e 2e 3q|6,e. 6,s re 3e 5e 3e rq|6,e. 6,s rq 1e 2e 3q|"
     "3e. 3s re 3e 2e 7,e #5,q|6,e. 6,s re 3e 6,q rq",
     "rw|rh re 6e 5e 3e|rw|rh re 6e 5e 3e|rw|rw|rw|rh re 6e 1'e 6e",
     "IV|V|vi|vi|IV|V|III7|III7",
     "1'h 6q 1'q|2'h 7q 2'q|3'q. 2'e 1'q 7e 6e|3h. rq|1'h 6q 1'q|2'h 7q 5q|7q. 1'e 7q #5q|3h. rq",
     "4q. 4e 1q 4q|5q. 5e 2q 5q|6q. 5e 3q 1q|6,q re 1e 3q 2e 3e|4q. 4e 1q 4q|5q. 5e 2q 7,q|3q. 3e 7,q 3q|3q 2q 7,q #5,q",
     "4w|5w|6w|3w|4w|5w|#5w|#5w",
     "re 3e 6e 1'e 6q. 3e|re 6e 1'e 2'e 3'q 1'q|2'e 2's 1'e. 6e 4q 6q|1'e 7e 6e 3e 6h|3'e 3's 2'e. 1'e 3'q 1'q|6e 1'e 6e 3e 1'h|7e 2'e 1'e 7e #5e 7e 3q|6q. 3e 6,q rq",
     "6q 6s 1'e. 6e 5e 3q|6q 6s 1'e. 3'e 2'e 1'q|2'q 2's 6e. 2'e 1'e 6q|6q 6s 5e. 3h|6q 6s 1'e. 6e 5e 3q|1'q 1's 2'e. 3'h|3'e 2'e 7e #5e 3e #5e 7q|6q. 3e 6q rq"},

    {"Long Way to Yours", C_I, {3, 10, 0},
     "IV|I|V|I",
     "6q 6e 5e 4q 6q|5q 5e 6e 5q 3q|2e 3e 4e 2e 7,q 2q|1h rh",
     "4q. 4e 6q 4q|1q. 3e 5q 3q|5,q. 7,e 2q 5,q|1q. 5,e 1q rq",
     "I|IV I|I|V|I|IV I|IV V|I",
     "re 1e 3e 5e 5q. 6e|6q 4q 5h|re 1'e 1'e 6e 5q. 3e|2h. rq|re 1e 3e 5e 5q. 6e|1'q 6q 5q 3q|4e 4e 6e 4e 2e 3e 2q|1h. rq",
     "re 1e 3e 5e 5e 6e 5q|6q 4q 5h|re 1'e 1'e 6e 5e 3e 5q|2h. rq|re 1e 3e 5e 1'q. 6e|1'e 2'e 1'e 6e 5q 3q|4e 4e 6e 4e 2e 3e 2q|1h. rq",
     "1q. 3e 5q rq|4q. 6e 1q 3q|1q. 3e 5q 3q|5,q. 7,e 2q rq|1q. 3e 5q rq|4q. 6e 3q 1q|4q. 4e 5q 5,q|1q. 5,e 1q rq",
     "rw|rh re 3e 5e 3e|rw|rh 7,e 2e 4e 2e|rw|rw|rw|rh re 5e 6e 5e",
     "vi|iii|IV|I|vi|iii|IV|V",
     "1'q 1'e 2'e 1'q 6q|7q 7e 1'e 7q 5q|6q 6e 5e 4q 6q|5h. rq|1'q 1'e 2'e 3'q 1'q|7q 7e 1'e 7e 5e 3q|1'e 1'e 6e 4e 6q 1'q|7h. rq",
     "6q. 5e 3q 1q|3q. 2e 7,q 5,q|4q. 3e 1q 6,q|1q. 5,e 1q rq|6q. 5e 3q 1q|3q. 2e 7,q rq|4q. 4e 6q 4q|5q 4q 2q 7,q",
     "3w|3w|4w|3w|3w|3w|4w|2w",
     "5q. 6e 5e 3e 5q|6e 1'e 6e 4e 5h|re 5e 1'e 2'e 3'q. 1'e|2'q 7q 5h|3'q. 2'e 1'e 5e 3q|4e 6e 1'e 6e 5e 3e 1q|re 4e 6e 1'e 7e 6e 5e 2e|3q. 2e 1q rq",
     "3q 3e 5e 5h|4q 4e 6e 5h|5q 5e 1'e 1'q 3'q|2'q 2'e 1'e 7h|3'q 3'e 1'e 5h|1'q 1'e 6e 5q 3q|4q 6q 7q 2'q|1'h. rq"},

    {"Pocket of Reasons", C_I, {10, 3, 0},
     "ii|V7|I|I",
     "re 6e 1'e 6e 4q 6q|7q. 6e 5q 4q|3e 5q. 1'q 5q|3q rq rh",
     "2e 2e 4q re 6e 4q|5,e 5,e 7,q re 2e 4q|3e 3e 1q re 5,e 1q|1q 5,q 1q rq",
     "ii|V7|I|vi|ii|V7|ii V7|I",
     "re 6e 6e 6e 6q 4q|5q. 4e 2h|re 5e 5e 5e 5q 3q|3q. 2e 1h|re 6e 6e 6e 2'q 6q|7q. 6e 5q 4q|4q. 6e 5q 2q|1q. rq. rq",
     "re 6e 6e 6e 6e 5e 4q|5q. 4e 2h|re 5e 5e 5e 5e 4e 3q|3q. 2e 1h|re 6e 6e 6e 2'e 1'e 6q|7q. 6e 5q 4q|4q. 6e 5e 4e 2q|1q. rq. rq",
     "2e 2e 4q re 6e 4q|5,e 5,e 7,q re 2e 4q|3e 3e 1q re 5,e 1q|6,e 6,e 1q re 3e 1q|2e 2e 4q re 6e 4q|5,e 5,e 7,q re 2e 4q|2e 2e 4q 5,q 7,q|1q 5,q 1q rq",
     "rw|rh. 4e 2e|rw|rh. 3e 6e|rw|rw|rw|rq 3e 5e 6e 5e 3e 1e",
     "I|I7|IV|II7|I|VI7|ii V7|I",
     "3e 5q. 5h|5e b7q. b7h|1'e 6q. 6q 5e 4e|#4e 6q. 6h|3e 5q. 5q 1'q|#1'e 3'q. 3'h|2'q 1'e 6e 5q 7q|1'h. rq",
     "1q 1e 3e 5q rq|b7,q b7,e 1e 3q rq|6,q 6,e 1e 4q rq|2q 2e #4e 6q rq|5,q 5,e 1e 3q rq|6,q 6,e #1e 3q 5q|2q 4q 5q 5,q|1q 5,e 6,e 1q rq",
     "3w|3w|4w|#4w|5w|5w|4h 4h|3w",
     "re 4e 6e 1'e 2'q. 1'e|7e 1'e 7e 5e 4h|re 3e 5e 7e 1'q. 7e|6e 1'e 6e 3e 1h|re 2'e 2'e 1'e 6q 4q|re 2'e 2'e 1'e 7q 5q|4T 6T 2'T 7T 5T 4T|3q. 2e 1q rq",
     "4e 4e 6e 4e 6q 2'q|4e 4e 5e 4e 7q 5q|3e 3e 5e 3e 5q 1'q|3e 3e 6e 3e 1'q 6q|4e 6e 2'e 6e 4q 6q|7e 5e 4e 5e 2q 7,q|2e 4e 6e 4e 5e 7e 2'q|1'q. 5e 1'q rq"},

    {"Sweet as You Started", C_I, {0, 9, 2},
     "I|IV|V7|I",
     "5e 3q. 5e 3q.|6e 4q. 6e 4q.|7e 5q. 7e 5q.|1'q 5q 1'q rq",
     "1q 3e 5e rq 6e 5e|4q 6,e 1e rq 2e 1e|5q 2e 4e rq 5e 4e|1q 5,e 6,e 1q rq",
     "I|I|IV|IV|V7|V7|I|I",
     "5e 3q. 5e 3q.|1e 3e 5e 6e 5h|6e 4q. 6e 4q.|1e 4e 6e 1'e 6h|7e 5q. 7e 5q.|2e 4e 5e 7e 2'h|1'e 5e 3e 5e 1'q 5q|3q 1q rh",
     "5e 3q. 5e 3e 1q|1e 3e 5e 6e 5h|6e 4q. 6e 4e 1q|1e 4e 6e 1'e 6h|7e 5q. 7e 5e 4q|2e 4e 5e 7e 2'h|1'e 5e 3e 5e 1'e 7e 5q|3q 1q rh",
     "1q 3e 5e rq 6e 5e|1q 3e 5e rq 3e 2e|4q 6,e 1e rq 2e 1e|4q 6,e 1e rq 4e #4e|5q 2e 4e rq 5e 4e|5,q 7,e 2e rq 4e 2e|1q 3e 5e rq 6e 5e|3e 2e 1q rq 5,q",
     "rw|rh re 3e 5e 3e|rw|rh re 4e 6e 4e|rw|rw|rw|rh 5e 3e 5e 3e",
     "I vi|ii V|I vi|ii V|I vi|ii V|I IV|I V",
     "3t 4t 5t 5q 6q. 5e|4t 5t 6t 6q 5h|3t 4t 5t 5q 1'q. 6e|6t 5t 4t 4q 2h|3t 4t 5t 5q 6q. 5e|4t 5t 6t 6q 7q 2'q|1'q 5q 6q 4q|3q 1q 2q rq",
     "1q. 3e 6,q 1q|2q. 4e 5,q 7,q|1q. 3e 6,q 1q|2q. 4e 5q 5,q|1q. 3e 6,q 1q|2q. 4e 5q 4q|3q 1q 4q 6,q|1q 3q 5,q rq",
     "3h 3h|4h 4h|3h 3h|4h 4h|3h 3h|4h 4h|3h 4h|3h 2h",
     "3t 4t 5t 5q 5t 6t 5t 3q|1'q. 5e 6e 5e 3q|4t 5t 6t 6q 6t 1't 6t 4q|1'q. 6e 1'e 6e 4q|5t 6t 7t 7q 7t 2't 7t 5q|2'q. 1'e 7e 5e 4q|3t 5t 1't 3'q 1'e 5e 3q|1q. 3e 1q rq",
     "1'q 5t 6t 5t 3q 1q|re 3e 5e 3e 5h|1'q 6t 5t 6t 4q 1q|re 4e 6e 4e 6h|2'q 7t 6t 7t 5q 2q|re 5e 7e 5e 7h|1't 7t 1't 3'q 1't 5t 3t 5q|1'q rq rh"},

    {"Talk to My Mother", C_vi, {0, 2, 3},
     "vi V|IV III7|ii III7|vi",
     "6q. 1'e 7q. 5e|6q. 4e #5h|6q. 4e #5e 7e 3q|6h rh",
     "6,q re 6,e 5,q re 7,e|4,q re 6,e 3,q re #5,e|2q re 6,e 3q re #5,e|6,q re 3e 6,q rq",
     "vi V|IV III7|vi V|IV III7|vi V|IV III7|ii III7|vi",
     "3'q. 1'e 2'q. 7e|1'q. 6e 7h|3'q. 1'e 2'q. 7e|1'q 6q #5h|re 6e 7e 1'e 2'q 7q|re 4e 6e 1'e 7q #5q|6e 6e 4e 2e 3q #5q|6h. rq",
     "3'q. 1'e 2'e 1'e 7q|1'q. 6e 7h|3'e 2'e 1'q 2'q. 7e|1'e 7e 6q #5h|re 6e 7e 1'e 2'e 1'e 7q|re 4e 6e 1'e 7q #5q|6e 6e 4e 2e 3q #5q|6h. rq",
     "6,q re 6,e 5,q re 7,e|4,q re 6,e 3,q re #5,e|6,q re 6,e 5,q re 7,e|4,q re 6,e 3,q re #5,e|6,q re 1e 5,q re 7,e|4,q re 6,e 3,q re #5,e|2q re 6,e 3q re #5,e|6,q re 3e 6,q rq",
     "rw|rh. #5e 3e|rw|rh 3e #5e 7e #5e|rw|rw|rw|rh 3e 6e 1'e 6e",
     "I|I|ii|ii|V|V|I|III7",
     "5q. 5e 1'q 5q|3h. rq|6q. 6e 2'q 6q|4h. rq|5q. 5e 7q 2'q|2'q. 1'e 7q 5q|1'h 5h|#5q 7q 3q rq",
     "1q. 5,e 1q 3q|1q. 5,e 1q rq|2q. 6,e 2q 4q|2q. 6,e 2q rq|5,q. 7,e 2q 5q|5q. 4e 2q 7,q|1q. 3e 5q 1q|3q. 2e 7,q #5,q",
     "3w|3w|4w|4w|2w|2w|3w|2w",
     "6e 1'e 3'e 1'e 2'e 7e 5q|4e 6e 1'e 6e 7e #5e 3q|re 6e 1'e 3'e 2'q. 7e|1'T 6T 4T 3T #5T 7T|3'q. 1'e 7e 2'e 5q|re 1'e 6e 4e #5q 7q|2'e 1'e 6e 4e #5e 7e 3q|6h. rq",
     "6q 3e 6e 5q 2e 5e|4q 1e 4e 3q 7,e 3e|1'q 6e 1'e 7q 5e 7e|6q 4e 6e #5q 3e #5e|3'q 1'e 3'e 2'q 7e 2'e|1'q 6e 1'e 7h|2'e 1'e 6e 4e 3e #5e 7q|6h. rq"},

    {"Wait by the Bakery", C_I, {10, 3, 2},
     "IV|iii|ii V|I",
     "6q. 6e 1'q 6q|5q. 5e 7q 5q|4e 6e 2'e 6e 7q 5q|1'h rh",
     "4q re 4s 4s 6q 4q|3q re 3s 3s 5q 3q|2q re 4s 4s 5q 5,q|1q re 5,s 6,s 1q rq",
     "IV|iii|ii|I|IV|iii|ii V|I",
     "6q. 6e 1'q 6q|5q. 5e 7q 5q|4q. 4e 6q 4q|3h. rq|6q. 6e 1'q 6q|5q. 5e 7q 2'q|2'e 1'e 6e 4e 5e 6e 7q|1'h. rq",
     "6q. 6e 1'e 2'e 1'q|5q. 5e 7e 1'e 7q|4q. 4e 6e 5e 4q|3h. rq|6q. 6e 1'e 2'e 1'q|5q. 5e 7q 2'q|2'e 1'e 6e 4e 5e 6e 7q|1'h. rq",
     "4q re 4s 4s 6q 4q|3q re 3s 3s 5q 3q|2q re 2s 2s 4q 2q|1q re 1s 1s 3q 5,q|4q re 4s 4s 6q 4q|3q re 3s 3s 5q 3q|2q re 4s 4s 5q 5,q|1q re 5,s 6,s 1q rq",
     "rw|rw|rw|rh re 3e 5e 6e|rw|rw|rw|rh 5e 3e 2e 1e",
     "I|IV|I|V|I|IV|V|I",
     "re 3e 3s 3e. 5q 3q|re 4e 4s 4e. 6h|re 5e 5s 5e. 1'q 5q|re 5e 5s 5e. 7h|re 3e 3s 3e. 5q 3q|re 4e 4s 4e. 6q 1'q|7e 6e 5e 4e 2q 7,q|1h. rq",
     "1q. 5,e 1q 3q|4q. 1e 4q 6q|1q. 5,e 1q 3q|5,q. 2e 5,q 7,q|1q. 5,e 1q 3q|4q. 1e 4q 6q|5q. 4e 2q 7,q|1q 5,e 6,e 1q rq",
     "5w|6w|5w|5w|5w|6w|5w|5w",
     "re 4e 6e 1'e 6q. 4e|re 3e 5e 7e 5q. 3e|re 2e 4e 6e 2'q. 1'e|1'e 7e 5e 3e 1'h|1'T 6T 4T 6T 1'T 2'T|7T 5T 3T 5T 7T 2'T|2'q 6q 7e 2'e 7e 5e|3e 2e 1q rh",
     "1'e 1's 6e. 4e 6h|7e 7s 5e. 3e 5h|6e 6s 4e. 2e 4h|5e 5s 3e. 1e 3h|1'e 1's 6e. 4e 6q 1'q|7e 7s 5e. 3e 7q 2'q|6e 6s 4e. 6e 5q 7q|1'q 5q 1'q rq"},

    {"Two Chairs, One Fan", C_I, {9, 2, 3},
     "I|ii|I|V",
     "re 5q 6e 5h|re 6q 1'e 6h|re 5q 1'e 5h|re 4q 2e 7,h",
     "1q rq 5,e 6,e 1e 3e|2q rq 6,e 1e 2e 4e|1q rq 5,e 6,e 1e 3e|5,q rq 5,e 7,e 2e 4e",
     "I|ii|I|ii|I|ii|IV V|I",
     "re 3q 5e 3h|re 4q 6e 4h|re 3q 5e 1'h|re 1'q 6e 4h|re 3q 5e 3h|re 4q 6e 2'h|re 1'q 6e 5q 7q|1'h. rq",
     "re 3q 5e 3e 2e 1q|re 4q 6e 4h|re 3q 5e 1'e 7e 5q|re 1'q 6e 4h|re 3q 5e 3e 2e 1q|re 4q 6e 2'h|re 1'q 6e 5q 7q|1'h. rq",
     "1q rq 5,e 6,e 1e 3e|2q rq 6,e 1e 2e 4e|1q rq 5,e 6,e 1e 3e|2q rq 6,e 1e 2e 4e|1q rq 5,e 6,e 1e 3e|2q rq 6,e 1e 2e 3e|4q re 4e 5q 5,q|1q rq 5,e 6,e 1q",
     "rw|rw|rw|rh. 6e 4e|rw|rw|rw|rh re 3e 5e 3e",
     "vi|IV|I|V|vi|IV|ii V|I",
     "1'e 6e 3e 6e 1'h|1'e 6e 4e 6e 1'h|1'e 5e 3e 5e 1'q 3'q|2'h. rq|1'e 6e 3e 6e 1'h|1'e 6e 4e 6e 1'q 6q|4e 6e 2'e 6e 7e 5e 2e 5e|1'h. rq",
     "6,q. 3e 6q 3q|4q. 1e 4q 6q|1q. 5,e 1q 3q|5q. 2e 5,q rq|6,q. 3e 6q 3q|4q. 1e 4q 4q|2q. 4e 5q 5,q|1q rq 5,e 6,e 1q",
     "3w|4w|3w|2w|3w|4w|4h 4h|3w",
     "re 5q 1'e 5e 6e 5q|re 6q 2'e 6e 1'e 6q|re 5q 1'e 3'q. 1'e|2'T 1'T 6T 4h|re 3q 5e 1'e 7e 5q|re 4q 6e 2'e 1'e 6q|1'e 6e 4e 6e 7q. 5e|1'h. rq",
     "5h re 3e 5e 6e|6h re 4e 6e 1'e|1'h re 5e 6e 1'e|2'h re 1'e 6e 4e|3'h re 1'e 6e 5e|4q 6q re 2e 4e 6e|4e 6e 1'q 7e 6e 5q|1'h. rq"},

    {"Double Six", C_I, {10, 0, 9},
     "I|I|IV|V7",
     "1'e 1'e 5s 5e. rh|1'e 1'e 5s 5e. rh|1'e 1'e 6s 4e. 6q 1'q|7e 6e 5s 4e. 2q rq",
     "1e 1e 3e 5e rh|1e 1e 3e 5e rh|4e 4e 1e 4e rq 6e 4e|5e 5e 2e 5e rq 5,q",
     "I|I|I|I|IV|IV|V7|I",
     "3e 5e 5s 6e. 5q 3q|re 3e 5s 3e. 1q rq|3e 5e 5s 6e. 5q 3q|re 5e 6s 5e. 1'q rq|1'e 1'e 6s 4e. 6q 1'q|re 1'e 6s 4e. 6h|7e 7e 5s 4e. 2q 4q|3e 1q. rh",
     "3e 5e 5s 6e. 5e 3e 5q|re 3e 5s 3e. 1q rq|3e 5e 5s 6e. 5e 3e 5q|re 5e 6s 5e. 1'q rq|1'e 1'e 6s 4e. 6e 1'e 2'q|re 1'e 6s 4e. 6h|7e 7e 5s 4e. 2e 4e 5q|3e 1q. rh",
     "1e 1e 3e 5e rq 5e 3e|1e 1e 3e 5e rq 5,q|1e 1e 3e 5e rq 5e 3e|1e 1e 3e 5e rq 3e 1e|4e 4e 1e 4e rq 6e 4e|4e 4e 1e 4e rq 4q|5e 5e 2e 5e rq 4e 2e|1e 1e 5,e 6,e 1q rq",
     "rw|rh. 5e 3e|rw|rh. 5e 3e|rw|rh re 1'e 6e 4e|rw|rh 5e 5e 6e 5e",
     "ii|V7|I|vi|ii|V7|I IV|I",
     "6h 4q 6q|7h 5q 4q|3h 5q 1'q|6h. rq|6h 2'q 1'q|7h 2'q 7q|1'e 1'e 5s 3e. 6q 4q|5e 3e 1q rh",
     "2q. 4e 6q 4q|5q. 4e 2q 7,q|1q. 3e 5q 3q|6,q. 1e 3q rq|2q. 4e 6q 4q|5q. 4e 2q 7,q|1e 1e 3q 4q 6,q|1q 5,q 1q rq",
     "4w|4w|3w|3w|4w|4w|3h 4h|3w",
     "5q 5s 6e. 1'q. 6e|5e 6e 5e 3e 1q rq|5q 5s 6e. 1'q 3'q|1'e 6e 5e 3e 5h|re 6e 1'e 6e 4q. 1e|4e 6e 1'e 2'e 1'h|2'e 7e 5e 7e 4q 2q|3e 1q. rh",
     "re 5s 5s 6e 5e 3e 5e 1'q|re 5s 5s 6e 5e 3h|re 1's 1's 2'e 1'e 5e 1'e 3'q|re 1's 1's 2'e 1'e 5h|re 6s 6s 1'e 6e 4e 6e 1'q|re 6s 6s 1'e 6e 4h|re 7s 7s 2'e 7e 5e 4e 2q|1q. rq. rq"},

    {"Deal Me Out", C_vi, {0, 2, 10},
     "vi|V|vi|III7",
     "3'q 1'e 6e 1'h|2'q 7e 5e 7h|3'q 1'e 6e 1'h|7q. 1'e 7q #5q",
     "6,q re 3e 6e 5e 3q|5,q re 2e 5e 4e 2q|6,q re 3e 6e 5e 3q|3q. 3e 7,q #5,q",
     "vi|V|vi|V|vi|V|III7|vi",
     "6q 1'e 6e 3h|5q 7e 5e 2h|6q 1'e 6e 3'h|2'q 7e 5e 7h|6q 1'e 6e 3h|5q 7e 5e 2'h|7e 7e 1'e 7e #5q 7q|6h. rq",
     "6q 1'e 6e 3q 6q|5q 7e 5e 2h|6q 1'e 6e 3'h|2'q 7e 5e 7h|6e 7e 1'e 6e 3h|5e 6e 7e 5e 2'h|7e 7e 1'e 7e #5q 7q|6h. rq",
     "6,q re 3e 6e 5e 3q|5,q re 2e 5e 4e 2q|6,q re 3e 6e 5e 3q|5,q re 2e 5e 4e 2q|6,q re 3e 6e 5e 3q|5,q re 2e 5e 4e 2q|3q. 3e 7,q #5,q|6,q. 3e 6,q rq",
     "rw|rh. 4e 2e|rw|rh. 2'e 7e|rw|rw|rw|rh 3e 6e 1'e 6e",
     "ii|ii|vi|vi|ii|ii|III7|III7",
     "2'q. 2'e 2'q 1'e 6e|4h. rq|1'q. 1'e 1'q 7e 6e|3h. rq|2'q. 2'e 2'q 1'e 6e|2'h. rq|3'q. 2'e 7q #5q|3h. rq",
     "2q. 6,e 2q 4q|2e 1e 6,q 2q rq|6,q. 3e 1q 3q|6,e 1e 3q 6,q rq|2q. 6,e 2q 4q|6q 4q 2q rq|3q. 7,e 3q 2q|3e 2e 7,q #5,q rq",
     "4w|4w|3w|3w|4w|4w|2w|2w",
     "re 6e 1'e 3'e 1'q. 6e|re 5e 7e 2'e 7q. 5e|re 6e 1'e 3'e 3'q 1'q|2'e 7e 5e 2e 5h|6T 1'T 6T 3T 6T 1'T|7T 5T 2T 5T 7T 2'T|3'e 2'e 7e #5e 3q #5q|6h. rq",
     "3'e 1'e 6q 3'e 1'e 6q|2'e 7e 5q 2'e 7e 5q|3'e 1'e 6q 1'e 6e 3q|7e 5e 2q 5h|6e 6e 1'e 6e 3'q 1'q|5e 5e 7e 5e 2'q 7q|7e 2'e 7e #5e 3q #5q|6h. rq"},
};

/* ------------------------------------------------------- the rhythm section --- */
/* two bars of sixteenths each. Drums: k the kick, s the cross-stick (o a light one), h the hats (X an accent, x light,
 * O open). Chops: x the chop, o a lighter one just after. Bubble: R the right hand's chord, l and L the left hand's */
enum { DR_DROP, DR_SHUFFLE, DR_EASY, DR_SKIP, DR_ROLL, DR_N };
static const struct { const char *ki, *st, *ha; } DRUMS[DR_N] = {
    {"....x.......x.......x.......x...", "....x.......x.......x.......x..o", "x.X.x.X.x.X.x.X.x.X.x.X.x.X.x.O."},
    {"....x.......x.......x.......x...", "....x.......x..o....x.....o.x...", "x.Xxx.Xxx.Xxx.Xxx.Xxx.Xxx.Xxx.Xx"},
    {"....x.......x.......x.......x...", "....x.......x.......x.......x...", "..X...X...X...X...X...X...X...Xx"},
    {"....x.......x.......x.....x.x...", "....x..o....x.......x..o....x...", "x.X.x.Xxx.X.x.Xxx.X.x.Xxx.X.x.O."},
    {"....x.......x..x....x.......x...", "....x.....o.x.......x.....o.x..o", "x.Xxx.X.x.Xxx.X.x.Xxx.X.x.Xxx.O."},
};
enum { CP_PLAIN, CP_DOUBLE, CP_SKANK, CP_HALF, CP_N };
static const char *const CHOPS[CP_N] = {
    "..x...x...x...x...x...x...x...x.", "..xo..x...xo..x...xo..x...xo..xo", "..x...xo..x...xo..x...xo..x...xo", "......x.......x.......x.......x.",
};
enum { BB_FULL, BB_LIGHT, BB_SWAY, BB_HOLD, BB_N };
static const char *const BUBS[BB_N] = {
    ".lRL.lRL.lRL.lRL.lRL.lRL.lRL.lRL", "..RL..RL..RL..RL..RL..RL..RL..RL", "..R...RL..R...RL..R...RL..R..lRL", "H...............H...............",
};
/* the corners: a fill over the last bar of a part (s snare, S harder, t and T the toms, x the stick) */
#define NFILL 7
static const char *const FILLS[NFILL] = {
    "....x.......s.sS", "....x.....ssS.T.", "....x...x.x.ttT.", "....x.......tsTs", "....x...s..s..S.", "....x......sssS.", "....x.....t.tT..",
};
static const char *const PICKUPS[3] = {"sssS", "s.sS", "ttTS"};   /* a beat of drums before the first bar */
