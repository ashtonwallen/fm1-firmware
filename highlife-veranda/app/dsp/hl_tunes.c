/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * HIGHLIFE VERANDA: ashtonwallen, 2026 */
/* HIGHLIFE VERANDA's written music (part of highlife.c): the chords, the guitar's shapes, the tunes, the guitar
 * phrases, the answers, the horns' riffs and the grooves. All of it original.
 *
 * Lengths: s e q h w are a sixteenth, an eighth, a quarter, a half and a whole note, "." half as long again, in 4/4.
 * In 12/8 e is one of the bar's twelve eighths, q two, q. three (a beat), h. six, w. the bar.
 *
 * Tunes: degrees of the key ("," an octave down, "'" up, "#" and "b" before the degree), "r" a rest.
 * Guitar phrases, answers and riffs: steps of a ladder of the chord's own notes (0 the lowest), so a phrase moves with
 * the harmony by the smallest step; "+" and "-" after a step, the scale's note above or below it; R the home note. */

/* -------------------------------------------------------------- chords --- */
/* root over the key; notes over the root; the plain triad (the ladders); the scale's note each alters (in it, out) */
enum { C_I, C_I7, C_IV, C_iv, C_V, C_V7, C_ii, C_II7, C_vi, C_VI7, C_N };
static const struct {
    const char *tok, *sym;
    uint8_t root;
    uint16_t iv, tri;
    int8_t in, out;
} CH[C_N] = {
    {"I", "", 0, 0x091, 0x091, -1, -1},   {"I7", "7", 0, 0x491, 0x091, 10, 11}, {"IV", "", 5, 0x091, 0x091, -1, -1},
    {"iv", "m", 5, 0x089, 0x089, 8, 9},   {"V", "", 7, 0x091, 0x091, -1, -1},   {"V7", "7", 7, 0x491, 0x091, -1, -1},
    {"ii", "m", 2, 0x089, 0x089, -1, -1}, {"II7", "7", 2, 0x491, 0x091, 6, 5},  {"vi", "m", 9, 0x089, 0x089, -1, -1},
    {"VI7", "7", 9, 0x491, 0x091, 1, 0},
};

/* the picking hand's shapes: the thumb's two strings (the root, the one it alternates with), then the fingers' (the
 * last two share the first string). Open C shapes and open G shapes, as they lie on the guitar; a capo moves them */
static const uint8_t SHAPE[2][C_N][6] = {
    {{48, 52, 55, 60, 64, 67}, {48, 52, 58, 60, 64, 67}, {53, 48, 57, 60, 65, 69}, {53, 48, 56, 60, 65, 68},
     {43, 50, 55, 59, 62, 67}, {43, 50, 55, 59, 65, 67}, {50, 45, 57, 62, 65, 69}, {50, 45, 57, 60, 66, 69},
     {45, 52, 57, 60, 64, 69}, {45, 52, 57, 61, 64, 67}},
    {{43, 50, 55, 59, 62, 67}, {43, 50, 55, 59, 65, 67}, {48, 43, 55, 60, 64, 67}, {48, 43, 55, 60, 63, 67},
     {50, 45, 57, 62, 66, 69}, {50, 45, 57, 60, 66, 69}, {45, 52, 57, 60, 64, 69}, {45, 52, 57, 61, 64, 67},
     {40, 47, 55, 59, 64, 67}, {40, 47, 56, 59, 62, 64}},
};

/* --------------------------------------------------------------- tunes --- */
typedef struct {
    const char *title;
    uint8_t six, home;                           /* 12/8; the chord it comes home to */
    const char *cha, *a, *chb, *b;               /* eight bars each: the tune, the chorus */
} tune_t;
enum { T_HEN, T_LADDER, T_KENKEY, T_SHOES, T_TAILOR, T_FRIDAY, T_CHAIRS, T_PEPPER, T_MANGO, T_CANOE, T_UNCLE, T_GOAT,
       T_RIVER, T_LORRY, T_CHANGE, T_UMBRELLA, T_GUTTER, T_MINISTER, T_AGAIN, T_ROPE, T_HAT, T_DRIVER, T_FERRY, T_BELL,
       T_NTUNES, T_NONE = 255 };
static const tune_t TUNES[T_NTUNES] = {
    {"Mind the Hen", 0, C_I,
     "I|IV|V7|I|I|IV|V7|I",
     "re 5e 5s 5e 3s 5q. re|re 6e 6s 6e 4s 6q. re|re 5e 4s 4e 2s 4q 3e 2e|3q. 1e rh|"
     "re 5e 5s 5e 3s 5q. re|re 6e 6s 1'e 6s 6q 5e 4e|re 5e 4s 3e 2s 7,q 2q|1q. rq. rq",
     "IV|I|V7|I|IV|I|II7 V7|I",
     "4e 6e 1'q 6e. 4s 6q|5e 3e 5h re 3e|4e 4e 2e 4e 5e 4e 2q|3q. 5,e 1q rq|"
     "4e 6e 1'q 6e. 4s 6q|5e 3e 1'q. 5e 3q|2e 3e #4q 5e 4e 2e 7,e|1h rh"},
    {"Who Has the Ladder", 0, C_I,
     "I IV|V7 I|I IV|V7 I|I IV|V7 I|I IV|V7 I",
     "5e. 5e. 6e 6e. 4e. re|4e. 2e. 3e 3q. re|3e. 5e. 1'e 1'e. 6e. re|5e 4e 2e 7,e 1q rq|"
     "5e. 5e. 6e 6e. 4e. re|4e. 2e. 3e 3q. re|3e. 5e. 1'e 1'e 6e 4q|5e 4e 2e 7,e 1q rq",
     "IV|IV|I|I|V7|V7|I|I",
     "re 1'e 1'e 6e 1'q 6q|6e. 5s 4e 5e 6h|re 5e 5e 3e 5q 3q|3e. 2s 1e 2e 3h|"
     "re 4e 4e 2e 4q 2q|2e. 3s 4e 5e 4h|3e 5e 3e 1e 5,q 1q|1h rh"},
    {"Soft Kenkey", 0, C_I,
     "I|I|V7|V7|V7|V7|I|I",
     "3q. 4e 5q 3q|5e 5e 3e 1e 3q rq|2q. 3e 4q 2q|4e 4e 2e 7,e 2q rq|"
     "re 2e 4e 5e 4q. 2e|re 7,e 2e 4e 2q. 7,e|1q. 3e 5e 3e 1q|1q. rq. rq",
     "IV|I|V7|I|IV|I|V7|I",
     "6q. 6e 5e 4e 6q|5q. 3e 1h|4q. 4e 3e 2e 4q|3q. 1e 5,h|"
     "6q. 6e 5e 6e 1'q|5q. 3e 5h|4e 5e 4e 2e 7,q 2q|1h rh"},
    {"New Shoes, Old Road", 0, C_I,
     "I|IV I|I|V7|I|IV I|V7|I",
     "1e 1e 3e 5q 5e 3q|6e 6e 6e 5e 5e 3e rq|1e 1e 3e 5q 3e 1q|2q. 3e 2h|"
     "1e 1e 3e 5q 5e 3q|6e 6e 6e 5e 5e 3e rq|4e 4e 4e 2q 7,e 2q|1q. rq. rq",
     "I7|IV|V7|I|I7|IV|V7|I",
     "re 5e 5e 5e b7q 5q|6e. 5s 4q 6h|re 4e 4e 4e 5q 4q|3e. 2s 1q 3h|"
     "re 5e 5e 5e b7q 5q|6e. 5s 4q 1'h|re 7e 7e 6e 5q 4q|3q 2q 1q rq"},
    {"Tailor at the Gate", 0, C_I,
     "I|I|IV|IV|V7|V7|I|I",
     "re 1e 3e 5e 6e 5e 3q|5h re 3e 5e 3e|6q. 5e 4e 6e 1'q|6h rh|"
     "re 7,e 2e 4e 5e 4e 2q|4h re 2e 4e 2e|3q. 2e 1e 3e 5q|1h rh",
     "vi|vi|ii|ii|V7|V7|I|I",
     "1'e 1'e 1'e 7e 6q. 5e|6q 3q re 3e 5e 6e|6e 6e 6e 5e 4q. 3e|4q 2q re 2e 3e 4e|"
     "5e 5e 5e 4e 2q 4q|7q. 6e 5h|5e 3e 1q 3e 2e 1q|1h rh"},
    {"Pay Me Friday", 0, C_I,
     "I|VI7|ii|V7|I|VI7|ii V7|I",
     "3e 5q 5q. 3e 5e|5e. 3s #1q 3h|4e 6q 6q. 4e 6e|6e. 5s 4q 2h|"
     "3e 5q 5q. 3e 5e|6e. 5s 3q #1h|2e 4e 6e 5e 4e 2e 7,q|1q. rq. rq",
     "IV|iv|I|VI7|ii|V7|I|I",
     "6h 1'q 6q|b6h 1'q b6q|5q. 3e 5h|5q 3q #1h|"
     "re 2e 3e 4e 6q 4q|re 5e 4e 3e 2q 7,q|1q 3q 5q 3q|1h rh"},
    {"Eight Chairs Short", 0, C_I,
     "IV|I|V7|I|IV|I|V7|I",
     "re 4e 4e 5e 6q 6q|5e 6e 5e 3e rh|re 2e 2e 3e 4q 4q|3e 4e 3e 1e rh|"
     "re 4e 4e 5e 6q 1'q|5e 6e 5e 3e rh|re 4e 3e 2e 7,q 2q|1q. rq. rq",
     "I|I7|IV|II7|I|V7|I|I",
     "3e 3e 3e 5q 3e 1q|3e 3e 3e 5q b7e 5q|6q. 1'e 6h|6q. #4e 2h|"
     "3e 3e 3e 5q 3e 1q|2e 2e 2e 4q 2e 7,q|1q. 5,e 1h|rw"},
    {"Pepper for Sale", 0, C_I,
     "I IV|I V7|I IV|V7 I|I IV|I V7|I IV|V7 I",
     "1'e. 1'e. 6e 6e 4e 6q|5e. 3e. 5e 4e 2e rq|1'e. 1'e. 6e 6e 4e 6q|5e 4e 2e 4e 3q rq|"
     "3e. 3e. 4e 4e 6e 1'q|5e. 3e. 2e 2e 4e rq|1'e. 1'e. 6e 6e 4e 6q|5e 4e 2e 7,e 1q rq",
     "ii|V7|I|vi|ii|V7|I|I",
     "4h 6q. 4e|5h 4q. 2e|3h 5q. 3e|1h. rq|4h 6q. 1'e|7h 5q 4q|3q 5q 1'q. 5e|1'h rh"},
    {"Mango Arithmetic", 0, C_I,
     "I|I|IV|V7|I|I|IV V7|I",
     "5s 5s 5e 3e 5q 3e 1q|3e 5e 3e 2e 1q rq|6s 6s 6e 4e 6q 4e 1q|4e 5e 4e 3e 2q rq|"
     "5s 5s 5e 3e 5q 3e 1q|3e 5e 6e 5e 1'q rq|1'e 6e 4e 5q 4e 2e 7,e|1q. rq. rq",
     "IV|IV|I|I|IV|IV|V7|V7",
     "1'q 1'e 6e 4e 6e 1'q|6q 4q rh|5q 5e 3e 1e 3e 5q|3q 1q rh|"
     "1'q 1'e 6e 4e 6e 1'q|2'q 1'e 6e 1'q rq|7e 5e 7e 2'q 7e 5q|4e 3e 2e 7,e 2q rq"},
    {"Canoe Paint", 0, C_I,
     "I|V7|V7|I|I|V7|V7|I",
     "3e. 3s 3e 4e 5q 3q|4e. 4s 4e 3e 2h|2e. 2s 2e 3e 4q 2q|3e. 4s 5e 3e rh|"
     "3e. 3s 3e 4e 5q 1'q|7e. 7s 6e 5e 4h|5e. 4s 3e 2e 7,q 2q|1q. rq. rq",
     "IV|I|IV|I|IV|I|V7|I",
     "re 4e 6e 1'e 6e 1'e 6e 4e|5q 3q rh|re 4e 6e 1'e 6e 5e 4e 6e|5q. 3e rh|"
     "re 4e 6e 1'e 6e 1'e 6e 4e|5e 3e 1e 3e 5q 3q|4e 4e 3e 2e 7,e 2e 4q|3e 1q. rh"},
    {"Uncle Did Not Write", 1, C_I,
     "I|I|IV|I|V7|V7|I|I",
     "re 5e 5e 5q 3e 5q. rq.|re 5e 6e 5q 3e 1q. rq.|re 6e 6e 6q 4e 6q. rq.|5q 3e 1q 2e 3q. rq.|"
     "re 4e 4e 4q 2e 4q. rq.|re 4e 5e 4q 2e 7,q. rq.|1q 3e 5q 6e 5q 3e 2q 3e|1h. rh.",
     "IV|IV|I|I|V7|V7|I|I",
     "1'q 6e 1'q 6e 4q. 6q.|1'q. 6q. rh.|5q 3e 5q 3e 1q. 3q.|5q. 3q. rh.|"
     "4q 2e 4q 2e 7,q. 2q.|4q. 2q. rq. re 2e 4e|3q 5e 3q 2e 1q. rq.|rw."},
    {"Sleep, Small Goat", 1, C_I,
     "I|IV|I|V7|I|IV|V7|I",
     "3q 3e 3q 4e 5h.|6q 5e 4q 3e 4h.|3q 3e 3q 4e 5q. 1q.|2h. rh.|"
     "3q 3e 3q 4e 5h.|6q 5e 4q 6e 1'h.|7q 6e 5q 4e 2q. 7,q.|1h. rh.",
     "vi|IV|I|V7|vi|IV|V7|I",
     "1'q. 7e 6e 5e 6h.|6q. 5e 4e 5e 6h.|5q 3e 1q 3e 5q. 3q.|2h. rh.|"
     "1'q. 7e 6e 5e 6h.|6q. 5e 6e 7e 1'h.|2'q 1'e 7q 5e 4q 2e 7,q.|1h. rh."},
    {"River Has No Bench", 1, C_ii,
     "ii|I|ii|I|IV|I|V7|ii",
     "2q 4e 6q. 6q 5e 4q.|5q 3e 1q. 3q. rq.|2q 4e 6q. 1'q 6e 4q.|5q. 3q. rh.|"
     "1'q 1'e 6q 1'e 6q. 4q.|5q 5e 3q 5e 3q. 1q.|2q 3e 4q 3e 2q 7,e 2q.|2h. rh.",
     "vi|V|IV|V|vi|V|IV V|ii",
     "6q. 1'q. 6h.|5q. 7q. 5h.|4q 6e 1'q 6e 4q. 6q.|5h. rh.|"
     "6q. 1'q. 6q 5e 3q.|5q. 7q. 5q 4e 2q.|4q 3e 4q 6e 5q 4e 2q.|2h. rh."},
    {"Letter by Lorry", 0, C_ii,
     "ii|I|ii|I|ii|I|V7|ii",
     "2e 2e 4e 6q 5e 4q|3e 3e 5e 5q 3e 1q|2e 2e 4e 6q 1'e 6q|5q. 3e rh|"
     "6e 6e 6e 5q 4e 2q|5e 5e 5e 3q 2e 1q|4e 4e 3e 2q 7,e 2q|2q. rq. rq",
     "IV|I|IV|I|ii|I|V7|ii",
     "1'q. 6e 4q 6q|5q. 3e 5h|1'q. 6e 4q 6q|5q 3q 1h|"
     "2e 4e 6q. 4e 6q|5e 3e 1q. 3e 5q|4q 2q 7,q 2q|2h rh"},
    {"Count the Change", 0, C_vi,
     "vi|V|IV|V|vi|V|IV V|vi",
     "6,e 1e 3q. 2e 1q|2q. 7,e 5,q 7,q|1e 4e 4q. 3e 1q|2q. 3e 2q rq|"
     "6,e 1e 3q. 5e 3q|2q. 3e 2e 7,e 5,q|1e 1e 4e 3e 2e 2e 7,q|6,q. rq. rq",
     "vi|vi|ii|ii|V|V|vi|vi",
     "3e 3e 5e 6q. 5e 3e|6q 5e 3e rh|2e 2e 4e 6q. 5e 4e|6q 4e 2e rh|"
     "2e 2e 4e 5q. 4e 2e|5q 4e 2e 7,q rq|1e 1e 3e 2e 1e 7,e 6,q|6,h rh"},
    {"Green Umbrella", 0, C_I,
     "I|IV|I|V7|I|IV|V7|I",
     "re 3e re 3e 5e 3e 1q|re 4e re 4e 6e 4e 1q|re 3e re 3e 5e 6e 5q|4e 3e 2q rh|"
     "re 3e re 3e 5e 3e 1q|re 4e re 6e 1'e 6e 4q|5e 5e 4e 4e 2e 2e 7,q|1q. rq. rq",
     "vi|IV|V7|I|vi|IV|V7|V7",
     "6q 6e 1'e 6q 3q|4q 4e 6e 4h|5q 5e 7e 5q 2q|3q 3e 5e 3h|"
     "6q 6e 1'e 6q 3q|4q 4e 6e 1'h|7e 6e 5e 4q. 5q|4e 3e 2q rh"},
    {"Jump the Gutter", 0, C_I,
     "I V7|I|I V7|I|IV I|V7 I|I V7|I",
     "3e 3e 1e 2q 2e 7,q|1q. 5,e 1q rq|3e 3e 5e 4q 2e 7,q|1q. 3e 1q rq|"
     "6e 6e 4e 5q 3e 1q|2e 4e 2e 3q. rq|3e 3e 1e 2q 4e 2q|1q. rq. rq",
     "IV|I|V7|I|IV|I|V7|I",
     "4q. 5e 6q 4q|3q. 4e 5h|2q. 3e 4q 2q|1q. 2e 3h|"
     "4q. 5e 6q 1'q|5q 3q 1q 3q|2e 3e 4e 5e 4q 7,q|1h rh"},
    {"Minister of Dancing", 0, C_I,
     "I|vi|ii|V7|I|vi|ii V7|I",
     "5q. 5e 6q 5q|3h. rq|4q. 4e 5q 4q|2h. rq|"
     "5q. 5e 6q 1'q|1'q. 7e 6h|6e 5e 4q 4e 3e 2e 7,e|1h rh",
     "IV|IV|I|I|II7|II7|V7|V7",
     "1'q. 1'e 1'q 6q|4q. 5e 6h|5q. 5e 5q 3q|1q. 2e 3h|"
     "#4q. #4e #4q 6q|2'q. 1'e 6h|7q. 6e 5q 4q|2h rh"},
    {"You Again", 1, C_I,
     "I IV|V7 I|I IV|V7 I|I IV|V7 I|I IV|V7 I",
     "5q 5e 3q 5e 6q 6e 4q.|4q 4e 2q 4e 3q. rq.|5q 5e 3q 5e 6q 1'e 6q.|5q 4e 2q 7,e 1q. rq.|"
     "1'q 1'e 5q 1'e 1'q 6e 4q.|7q 5e 4q 2e 3q. rq.|5q 5e 3q 5e 6q 1'e 6q.|5q 4e 2q 7,e 1q. rq.",
     "IV|I|V7|I|IV|I|V7|I",
     "6q. 6q 5e 4h.|5q. 5q 3e 1h.|4q. 4q 3e 2h.|3q. 1q. rh.|"
     "6q. 6q 7e 1'h.|5q. 5q 3e 5h.|4q 3e 2q 7,e 5,q. 7,q.|1h. rh."},
    {"Well Rope", 0, C_ii,
     "ii|ii|I|I|ii|ii|V7|ii",
     "re 6e 6e 5e 6q 4q|2e 4e 2q rh|re 5e 5e 4e 5q 3q|1e 3e 1q rh|"
     "re 6e 6e 5e 6q 1'q|6e 4e 2q rh|4e 2e 4e 5q 4e 2q|2q. rq. rq",
     "vi|ii|vi|ii|IV|I|V7|ii",
     "3q. 5e 6h|6q. 5e 4h|3q. 5e 6q 1'q|6h rh|"
     "1'e 1'e 6e 4q. 6q|5e 5e 3e 1q. 3q|2e 3e 4e 5e 4q 2q|2h rh"},
    {"Hold My Hat", 0, C_I,
     "I|I|ii|V7|ii|V7|I V7|I",
     "5q 3e 5q 6e 5q|3e 5e 3e 1e 5,q rq|6q 4e 6q 1'e 6q|5e 4e 5e 2e 4q rq|"
     "re 4e 4e 6e 4q 2q|re 5e 5e 7e 5q 4q|3e. 3s 5e 3e 2e 4e 2q|1q. rq. rq",
     "IV|I|IV|I|II7|II7|V7|V7",
     "4q 6q 1'q. 6e|5q 3q 5h|4q 6q 1'q. 2'e|1'h rh|"
     "#4q 6q 2'q. 1'e|6q #4q 6h|5e 5e 4e 5q 4e 2q|7,q 2q rh"},
    {"Ask the Driver", 0, C_I,
     "I IV|I V7|I IV|V7 I|I IV|I V7|I IV|V7 I",
     "re 3s 3s 5e 3e 4q 6q|re 5s 5s 3e 5e 4q 2q|re 3s 3s 5e 1'e 6q 4q|5e 4e 2e 4e 3q rq|"
     "re 3s 3s 5e 3e 4q 6q|re 5s 5s 3e 5e 4q 2q|re 1's 1's 5e 1'e 6e 1'e 6q|5e 4e 2e 7,e 1q rq",
     "vi|V7|IV|I|vi|V7|IV V7|I",
     "6e 6e 5e 3q. 6q|5e 5e 4e 2q. 5q|4e 4e 3e 1q. 4q|3q. 5e 3q rq|"
     "6e 6e 7e 1'q. 6q|7e 7e 6e 5q. 7q|1'e 6e 4e 5q 4e 2q|1q. rq. rq"},
    {"Ferry at Four", 1, C_I,
     "IV|I|V7|I|IV|I|V7|I",
     "6q. 6q 5e 4q. 6q.|5q. 5q 3e 1q. rq.|4q. 4q 3e 2q. 4q.|3q. 3q 1e 5,q. rq.|"
     "6q. 6q 5e 4q. 1'q.|5q 6e 5q 3e 1q. 3q.|4q 3e 2q 3e 4q 2e 7,q.|1h. rh.",
     "I|I7|IV|iv|I|V7|I|I",
     "3q 5e 3q 5e 1'h.|3q 5e 3q 5e b7h.|4q 6e 4q 6e 1'h.|4q b6e 4q b6e 1'h.|"
     "5q. 3q. 5q 3e 1q.|2q. 4q. 2q 7,e 5,q.|1q 2e 3q 5e 1'h.|rw."},
    {"Bicycle Bell", 0, C_I,
     "I|I|IV|I|I|I|V7|I",
     "5e 5e re 3e 5q rq|5e 5e re 3e 1q rq|6e 6e re 4e 6q rq|5e 3e 2e 3e 1q rq|"
     "5e 5e re 3e 5q rq|5e 5e re 6e 1'q rq|7e 5e re 4e 2q 7,q|1q. rq. rq",
     "V7|I|V7|I|IV|I|V7|I",
     "2e 2e 4e 4e 5e 4e 2q|3e 3e 5e 5e 3h|2e 2e 4e 4e 2e 2e 7,q|1e 1e 3e 3e 1h|"
     "4e 4e 6e 6e 1'e 6e 4q|5e 5e 3e 3e 5h|4e 4e 2e 2e 5,e 7,e 2q|1h rh"},
};

/* ------------------------------------------------------ guitar phrases --- */
/* two bars each. h: 0 alone, 1 with the note under it (thirds), 2 with the one under that (sixths) */
typedef struct {
    const char *s;
    uint8_t h;
} phr_t;
static const phr_t MOT4[] = {
    {"3e 2s 3e 2s 1e 3e 2s 3e 2s 1e|3e 2s 3e 2s 1e 2h", 0},              /* rolling, three and three and two */
    {"re 3e 3e 4e 3q 2q|re 2e 2e 3e 2q re 1e", 1},
    {"4q. 3e 3q. 2e|2q. 3e 2h", 2},                                      /* slow sixths, stepping down */
    {"4s 4s 4e 3e 4e 4s 4s 4e 3e 2e|3s 3s 3e 2e 3e 3q rq", 1},
    {"3e 3+s 3s 2e 3e 4q 3q|2e 2+s 2s 1e 2e 3q rq", 0},
    {"1e. 2e. 3e 2e. 3e. 4e|4e. 3e. 2e 3h", 1},
    {"1e 2e 3e rs 4s 5q 4q|4e 3e 2q rh", 0},
    {"re 4e 3e 4e 2e 4e 3q|re 3e 2e 3e 1e 3e 2q", 0},
    {"4q. 4-e 3q 4e 4+e|5q. 4+e 4e 4-e 3q", 1},                          /* thirds and sixths walking up and down the scale */
    {"re 4e 4+e 4e 4-e 4e 3q|re 3e 4-e 3e 3-e 3e 2q", 1},
    {"5e 5e 4+e 4e 4e 4-e 3q|4e 4e 4-e 3e 3h", 1},
    {"4e. 4-e. 3e 4-e. 3e. 3-e|3e. 3-e. 2e 3h", 2},
};
static const phr_t TOP4[] = {                    /* a chorus's height */
    {"3s 2s 1s 2s 3s 2s 1s 2s 4s 3s 2s 3s 4s 3s 2s 3s|5e. 4s 3e 2e 3h", 0},
    {"5e 5s 5s 4e 5e re 5e 4q|4e 4s 4s 3e 4e re 4e 3q", 1},
    {"5q. 4e 5q 4q|4q. 3e 4h", 2},
    {"5q 5+e 5e 4+q 4q|5e 5e 4+e 4e 4+q 4q", 1},
};
static const phr_t CAD4[] = {
    {"4e 3e 2e 3e 2e 1e 2q|Rq. rq. rq", 1},
    {"3q 2e 3e 4q 3q|Rh rh", 2},
    {"5e. 4s 4e 3e 3e 2e 1q|Rq. rq. rq", 1},
    {"2e 3e 4e 5q 4e 3q|Rh rh", 0},
};
static const phr_t CADB4[] = {                   /* where the last bar holds the V7 and the home chord */
    {"3e 4e 5e 4e 4q 3q|4e 3e 2e 1e Rq rq", 1},
    {"re 3e 3e 4e 4q 3q|3e 2e 2e 1e Rq rq", 1},
    {"5q. 4e 4h|3q 2q Rq rq", 2},
};
static const phr_t MOT6[] = {
    {"3q 2e 3q 2e 1q. 2q.|3q 2e 1q 2e 3q. rq.", 1},
    {"3q 2q 1q 3q 2q 1q|4q 3q 2q 3q. rq.", 1},                           /* six even notes over the four beats */
    {"re 3e 4e 3q 2e 3q. 2q.|re 2e 3e 2q 1e 2h.", 0},
    {"4e 3e 4e 3q 2e 4e 3e 4e 3q 2e|3e 2e 3e 2q 1e 2q. rq.", 0},
    {"4q. 3q 3e 2q. 3q.|3q. 2q 2e 1q. rq.", 2},
    {"4q 4-e 3q 4e 4+q 4e 4-q.|4-q 3e 3-q 3e 3q. rq.", 1},
    {"5q 4+e 4q 4-e 4h.|4q 4-e 3q 3-e 3h.", 1},
};
static const phr_t TOP6[] = {
    {"5e 4e 3e 4e 3e 2e 5e 4e 3e 4e 3e 2e|4q 5e 4q 3e 4q. rq.", 0},
    {"5q 5e 4q 5e 4q. 3q.|4q 4e 3q 4e 3q. rq.", 1},
};
static const phr_t CAD6[] = {
    {"4q 3e 2q 3e 2q 1e 2q.|Rh. rh.", 1},
    {"3q. 4q. 3q 2e 1q.|Rh. rh.", 2},
    {"5q 4e 3q 4e 3q 2e 1q.|Rh. rh.", 1},
};
static const phr_t CADB6[] = {
    {"3q 4e 5q 4e 4q 3e 3q.|4q 3e 2q 1e Rq. rq.", 1},
    {"5q 4e 3q 4e 4q. 3q.|3q 2e 2q 1e Rq. rq.", 0},
};
/* how a chorus of eight bars is made: m the phrase, n another, t the height, c the close; then again with the other */
static const char *const CHORUS[] = {"mmtc", "mnmc", "mmnc", "mntc"};

/* the answers, half a bar each, in the tune's gaps */
static const char *const ANS4[] = {"re 3e 4e 3e", "3s 4s 3e 2e 3e", "re 2e 3q", "4e. 3s 2e 3e", "rs 3s 4e 3e 2e",
                                   "re 4s 3s 4e 2e"};
static const char *const ANS6[] = {"re 3e 4e 3q.", "3q 4e 3q 2e", "re 3e 2e 3q 4e", "4q 3e 2q."};

/* the horns behind a guitar chorus, and on their own: two bars */
static const char *const RIFF4[] = {"re 3e re 3e 4q 3q|re 3e re 3e 2h", "3s 3s 3e rq 4e 3e rq|3s 3s 3e rq 2e 3e rq",
                                    "3q. 4e 3h|2q. 3e 2h", "3e. 3e. 4e 3q rq|3e. 3e. 2e 3q rq"};
static const char *const RIFF6[] = {"3q 3e 4q 3e 2q. rq.|3q 3e 4q 3e 3q. rq.", "rq. re 3e 4e 3q. rq.|rq. re 3e 4e 2q. rq.",
                                    "3q. 4q. 3h.|2q. 3q. 2h."};

/* -------------------------------------------------------------- grooves --- */
/* Each written on one grid, so every part lies in the others' gaps. Two bars, sixteen steps a bar (twelve in 12/8).
 *   th fi  the picking guitar: the thumb (T the root, t the other string), the fingers (a b c d, low to high)
 *   mu     the muted guitar: x a chop, o a little longer
 *   bs     the bass: 1 3 5 6 8 of the chord, n a step into the next one's root, "-" held on. bt: each fourth bar
 *   be     the bell, clave or bottle: x, and for a bell h its high side and L its low
 *   sh     the shaker: x and, softer, o        co  the congas: O low, o high, s a slap, m muted
 *   ki ha st  the kit: kick; hat (x closed, o open); stick
 *   og     the organ: x short, h held */
/* the picking now and then, at the end of a four-bar line: the same gaps left open. The first set for the patterns that
 * start after the beat, the second for the threes, the third for 12/8 */
static const char *const TURN[3][3] = {
    {"..c..b.c.bc..b.a", ".bc..b.c..d..c.b", "..d..c.b..c..b.a"},
    {"c..b..c.bc..d.c.", "d..c..b..c..d.c.", "c..b..a..b..c.d."},
    {"c.b.a.b.c.d.", "d.c.b.a.b.c.", "c.d.c.b.a.b."},
};
typedef struct {
    const char *th, *fi, *mu, *bs, *bt, *be, *sh, *co, *ki, *ha, *st, *og;
} groove_t;
enum { G_ROLL, G_THREES, G_SWEET, G_SKIP, G_STREET, G_QUICK, G_HALL, G_POLISH, G_CIRCLE, G_RING, G_SWAY, G_N };
static const groove_t GROOVES[G_N] = {
    [G_ROLL] = {
        "T...t...T...t...T...t...T...t...",
        "..c..b.c..c..b.a..c..b.c..d.c.b.",
        "................................",
        "1--...5-1---..3-1--...5-8---5-3-",
        "1--...5-1-3-5-n-",
        "x..x..x...x.x...x..x..x...x.x...",
        "x.oxx.oxx.oxx.oxx.oxx.oxx.oxx.ox",
        "......o.......oo......o.......oo",
        0, 0, 0, 0},
    [G_THREES] = {
        "T...t...T...t...T...t...T...t...",
        "c..b..c..b..c.b.c..b..d..c..b.a.",
        "................................",
        "1---..1-..5---3-1---..1-..5-6-5-",
        "1---..1-..3-5-n-",
        "x..x..x...x.x...x..x..x...x.x...",
        "o.x.o.x.o.x.o.x.o.x.o.x.o.x.o.x.",
        "....m.o.....m.oo....m.o.....m.oo",
        0, 0, 0, 0},
    [G_SWEET] = {
        "T...t...T...t...T...t...T...t...",
        "..b.c.b...b.c.a...b.c.d.c.b...a.",
        "................................",
        "1-----5-1-----5-1-----5-8---5-3-",
        "1-----5-3---n---",
        "x..x..x...x.x...x..x..x...x.x...",
        "x.o.x.o.x.o.x.o.x.o.x.o.x.o.x.o.",
        "......o.......o.......o.......oo",
        0, 0, 0, 0},
    [G_SKIP] = {
        "T..T..t.T..T..t.T..T..t.T..T..t.",
        "..c..b.c..c..b.c..c..b.d..c..b.a",
        "................................",
        "1--...5-1--...5-1--...5-8---5-3-",
        "1---5---3---n---",
        "..x.x...x..x..x...x.x...x..x..x.",
        "o.x.o.x.o.x.o.x.o.x.o.x.o.x.o.x.",
        "......oo......o.......oo....m.oo",
        0, 0, 0, 0},
    [G_STREET] = {
        "T...t...T...t...T...t...T...t...",
        "..c..b.c..c..b.a..c..b.c..d.c.b.",
        "...x..x....x..x....x..x....x.xx.",
        "1--3--5---5-3-..1--3--5-6-5---..",
        "1--3--5---3-5-n-",
        "L..h..h...h.h...L..h..h...h.h...",
        "o.xoo.xoo.xoo.xoo.xoo.xoo.xoo.xo",
        "m.m.s.oom.m.s.oom.m.s.oom.mos.OO",
        "x.......x.......x.......x..x....",
        "..o...o...o...o...o...o...o...o.",
        "....x.......x.......x.......x..x", 0},
    [G_QUICK] = {
        "T...t...T...t...T...t...T...t...",
        "c..b..c..b..c.b.c..b..d..c..b.a.",
        "..x..x.x..x..x.x..x..x.x..x..x.x",
        "1-..1-3-5-..5-3-1-..1-3-5-8-5-..",
        "1-..1-3-5-3-n-..",
        "x..x..x...x.x...x..x..x...x.x...",
        "x.oxx.oxx.oxx.oxx.oxx.oxx.oxx.ox",
        "..s.m.oo..s.m.oo..s.m.oo..s.oOO.",
        "x...x...x...x...x...x...x...x...",
        "..o...o...o...o...o...o...o...o.",
        "....x.......x.......x.......x...", 0},
    [G_HALL] = {
        "................................",
        "c..b..c..b..c.b.c..b..d..c..b.a.",
        ".....x.x.....x.x.....x.x...x.x.x",
        "1-..3-5-..6-5-3-1-..3-5-8---5-..",
        "1-..3-5-..3-n-..",
        "x..x..x...x.x...x..x..x...x.x...",
        "o.xoo.xoo.xoo.xoo.xoo.xoo.xoo.xo",
        "m.m.s.oom.m.s.oom.m.s.oom.m.s.oo",
        "x.......x.......x.......x..x....",
        "..o...o...o...o...o...o...o...o.",
        "....x.......x.......x.......x...",
        "..x...x...x...x...x...x...x..xx."},
    [G_POLISH] = {
        "T.......t.......T.......t.......",
        "....c..b....c..b....c..b.c..d..b",
        "..x...x...x...x...x...x...x...x.",
        "1-----5-1---5-..1-----5-8---5-3-",
        "1-----5-3---n-..",
        "x..x..x...x.x...x..x..x...x.x...",
        "x.o.x.o.x.o.x.o.x.o.x.o.x.o.x.o.",
        "......oo......oo......oo....m.oo",
        "x.......x.......x.......x.......",
        "....x.......x.......x.......x...",
        0,
        "h...............h..............."},
    [G_CIRCLE] = {                               /* 12/8: six even notes over four beats, the long bell */
        "T..t..T..t..T..t..T..t..",
        "c.b.a.c.b.a.c.b.a.d.c.b.",
        ".....x.x...x.x...x.x...x",
        "1-..3-5-..3-1-..3-5-6-5-",
        "1-..3-5-3-n-",
        "x.x.xx.x.x.xx.x.xx.x.x.x",
        "x.ox.ox.ox.ox.ox.ox.ox.o",
        "..oo.s..oo.s..oo.s..oO.O",
        "x.....x.....x.....x.....",
        "...x.....x.....x.....x..",
        0, 0},
    [G_RING] = {
        "T.....t.....T.....t..T..",
        "..c.b.c..b.a..c.b.d..c.b",
        "........................",
        "1----.5--1..1----.5--3..",
        "1----.3--n..",
        "x.x..x.x..x.x.x..x.x..x.",
        "x..o..x..o..x..o..x..o..",
        ".....o..o.......o..o..oo",
        0, 0, 0, 0},
    [G_SWAY] = {
        "T.......T.......T.......T...t...",
        "..c.b.c...c.b.a...c.b.d...c.b.a.",
        ".....x.x.....x.x.....x.x.....x.x",
        "1---..1-..8-5---1---..1-3---5-..",
        "1---..1-..5-3-n-",
        "L..h..h...h.h...L..h..h...h.h...",
        "o.xoo.xoo.xoo.xoo.xoo.xoo.xoo.xo",
        "O..o..s.O.o.s.ooO..o..s.O.o.s.oo",
        "x.......x.......x.......x.......",
        0, 0,
        "h...............h..............."},
};
