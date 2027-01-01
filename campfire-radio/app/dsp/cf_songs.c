/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * CAMPFIRE RADIO: ashtonwallen, 2026 */
/* CAMPFIRE RADIO's written music (part of campfire.c): eighteen songs, the solo phrases, the answers and the rhythms.
 * All of it original.
 *
 * A bar is four beats of three: twelve steps. e is one step, q two, q. three (a beat), h four, h. six, w. the bar; s is
 * half a step. Notes are degrees of the song's scale ("," an octave down, "'" up, "#" and "b" before the degree), "r"
 * a rest. Before a note, how the finger gets to it:
 *   ^  hammered on from the string's note below     v  pulled off from the one above
 *   _  not picked: the last note's finger moves     *  bent up into it     /  slid up into it
 * In a minor song 3 and 7 are the low ones (and 6 the high one, but where "low6" is set); in a major one 7 is low.
 *
 * Each song: the riff that goes round (two bars), its turn (every eighth bar), and the riff on the neighbour chord; the
 * thumb on the low string under it; the bass, its turn, and the bass on the neighbour; the second guitar's chops; then
 * the verse, the verse told again, and the answering tune, eight bars each: a question, a rest, an answer, a rest. */

typedef struct {
    const char *title;
    uint8_t maj, low6;
    uint8_t x[2];                                /* the neighbour's roots, a bar each: semitones over home */
    const char *th;                              /* the thumb: L low root, l softer, h the string an octave up */
    const char *ra, *ra2, *rx, *ba, *ba2, *bx;
    const char *ch;                              /* x a muted scratch, o a short chord */
    const char *ua, *ub;                         /* the verse's and the answer's chords, two bars each: 1 home, x */
    const char *a, *a2, *b;
} song_t;
enum { S_SUGAR, S_KNOT, S_ROAD, S_GOATS, S_RAIN, S_FIRE, S_STARS, S_EAST, S_TYRES, S_LOAD, S_MINT, S_WELL, S_RADIO, S_SAND,
       S_SHADE, S_LETTER, S_TEACH, S_TENT, S_N, S_NONE = 255 };
static const song_t SONGS[S_N] = {
    {"Half the Sugar", 0, 0, {10, 10}, "L..L..L..L..L..L..L..L..",
     "re ^4e 5e  re 4e 3e  1q 7,e  1q.|re ^4e 5e  re 7e 5e  4q 3e  1q.",
     "re ^4e 5e  re 4e 3e  1q 7,e  1q.|5e 4e 3e  4e _3e 1e  3e _1e 7,e  1q.",
     "re ^2e 4e  re 2e 1e  7,q 5,e  7,q.|re ^2e 4e  re 5e 4e  2q 1e  7,q.",
     "1q.  re 1e 1e  5,q.  7,q.|1q.  re 1e 1e  4q 3e  1q.",
     "1q.  re 1e 1e  5,q.  7,q.|1q.  3q 4e  3q 1e  7,q 5,e",
     "7,q.  re 7,e 7,e  4,q.  5,q.|7,q.  re 7,e 7,e  2q 1e  7,q.",
     "..xo.x..xo.x..xo.x..xo.x", "1111", "xx11",
     "rq. 1'e 1'e 7e  1'q.  7e 5e 7e|5h. rh.|rq. 5e 5e 4e  5q 7e  5e 4e 3e|1h. rh.|"
     "re 1'e ^3'e  1'q 7e  1'q.  7e 5e 7e|5q 7e 5q. rh.|re 5e 5e  4q 3e  4q 3e  1q 7,e|1h. rh.",
     "re 1'e 1'e  1'q 7e  1'q ^3'e  1'e _7e 5e|7e _5e 4e  5q. rh.|re 5e 7e  5q 4e  5q 4e  3e _4e _3e|1h. rh.|"
     "re ^3'e 3'e  1'q 7e  1'q.  7e 5e 7e|5q 7e 5q. rh.|4e _5e _4e  3q 1e  7,q 1e  3q.|1h. rh.",
     "4q 4e  4q 5e  4q. rq.|4q 4e  5q 4e  2q. rq.|4q 4e  4q 5e  4q. rq.|2q 4e  5q 4e  4q. rq.|"
     "5q 5e  5q 7e  5q. rq.|5q 5e  7q 5e  4q. rq.|5e 5e 5e  4q 3e  1q.  3q.|1h. rh."},
    {"Who Tied This Knot", 0, 0, {10, 10}, "L..l..L..l..L..l..L..l..",
     "1'q.  7e 5e 7e  5q.  rq 4e|5q 4e  3e 4e 3e  1q. rq.",
     "1'q.  7e 5e 7e  5q.  rq 4e|5e 4e 3e  4e _3e 1e  3e _1e 7,e  1q.",
     "4q.  5e 4e 2e  4q.  rq 5e|4q 2e  1e 2e 1e  7,q. rq.",
     "1q.  rq 1e  1q.  7,q.|1q.  rq 5,e  5,q 7,e  1q.",
     "1q.  rq 1e  1q.  7,q.|1q.  3q.  4q 3e  1q 7,e",
     "7,q.  rq 7,e  7,q.  5,q.|7,q.  rq 4,e  4,q 5,e  7,q.",
     "...o.x...o.x...o.x...o.x", "1111", "x1x1",
     "5q.  5q 4e  5q 7e  5q.|4q 3e  4q. rh.|4q.  4q 3e  4q 5e  4q.|3q 1e  1q. rh.|"
     "5q.  5q 4e  5q 7e  *1'q.|7q 5e  7q. rh.|5q.  4q 3e  4q 5e  4e _3e 1e|1h. rh.",
     "5q.  5q 4e  5q 7e  5q.|4q 3e  4q. rh.|4q.  4e _5e _4e  3q 4e  3q.|1q 7,e  1q. rh.|"
     "5q.  5e _7e _5e  7q 1'e  1'q.|1'q 7e  7q. rh.|re 5e 4e  3q 4e  3q.  7,q.|1h. rh.",
     "4q 4e  5q 4e  2q.  4q.|4h. rh.|5q 5e  7q 5e  3q.  4q.|1h. rh.|"
     "4q 4e  5q 4e  2q.  4q.|7q.  5q. rh.|5q 5e  7q 5e  4q 5e  7q.|1'h. rh."},
    {"No Road Past Here", 0, 0, {5, 5}, "L.....L.....L.....L.....",
     "1,q 1e  7,q 1e  1,q 3e  1q 7,e|1,q 1e  7,q 1e  3e _4e _3e  1q.",
     "1,q 1e  7,q 1e  1,q 3e  1q 7,e|4e _3e 1e  3e _1e 7,e  1e 7,e 5,e  1q.",
     "4,q 4e  3q 4e  4,q 5e  4q 3e|4,q 4e  3q 4e  5e _4e 3e  1q.",
     "1q 1e  rq 1e  1q 1e  7,q 5,e|1q 1e  rq 1e  3q 3e  4q 3e",
     "1q 1e  rq 1e  1q 1e  7,q 5,e|1q 1e  3q 3e  4q 4e  3q 7,e",
     "4,q 4,e  rq 4,e  4,q 4,e  3q 1e|4,q 4,e  rq 4,e  5,q 7,e  1q 7,e",
     ".x.o...x.o...x.o...x.o..", "1111", "xx11",
     "re 3'e 3'e  3'q 1'e  3'q.  1'q.|7q.  1'q. rh.|re 1'e 1'e  1'q 7e  1'q.  7q.|5h. rh.|"
     "re 3'e 3'e  3'q 1'e  3'q.  *4'q.|3'q 1'e  7q. rh.|re 1'e 7e  5q 7e  5q 4e  3q 4e|1h. rh.",
     "re 3'e 3'e  3'e _1'e 3'e  3'q.  1'q.|7e _1'e _7e  1'q. rh.|re 1'e 1'e  1'e _7e 1'e  1'q.  7q.|5q 7e  5q. rh.|"
     "re 3'e *4'e  3'q 1'e  3'q.  *4'q.|*4'q 3'e  1'q. rh.|re 3'e 1'e  7q 1'e  7q 5e  4q 3e|1h. rh.",
     "4q 4e  4q 5e  1'q. rq.|1'q 7e  5q 4e  4q. rq.|4q 4e  4q 5e  1'q. rq.|3'q 1'e  1'q. rh.|"
     "5q 5e  5q 7e  1'q. rq.|1'q 7e  5q 7e  5q. rq.|4q 4e  4q 3e  1q 3e  4q.|5h. rh."},
    {"Count the Goats Again", 0, 0, {10, 10}, "L..L..L..L..L..L..L..L..",
     "1e 3e _4e  1e 3e _4e  1e 3e _1e  7,q.|1e 3e _4e  1e 3e _4e  5e _4e 3e  1q.",
     "1e 3e _4e  1e 3e _4e  1e 3e _1e  7,q.|7e _5e 4e  5e _4e 3e  4e _3e 1e  1q.",
     "7,e 1e _2e  7,e 1e _2e  7,e 1e _7,e  5,q.|7,e 1e _2e  7,e 1e _2e  4e _2e 1e  7,q.",
     "1q.  re 1e 3e  1q.  7,q.|1q.  re 1e 3e  4q 3e  1q.",
     "1q.  re 1e 3e  1q.  7,q.|1q.  3q.  4q 3e  1q 7,e",
     "7,q.  re 7,e 1e  7,q.  5,q.|7,q.  re 7,e 1e  2q 1e  7,q.",
     "..x...o...x...x...o...x.", "1111", "x1x1",
     "5q 5q 5q  4q 5q 7q|5h. rh.|5q 5q 5q  4q 3q 4q|1h. rh.|"
     "1'q 1'q 1'q  7q 1'q 3'q|1'q 7q 5q rh.|4q 4q 5q  4q 3q 4q|1h. rh.",
     "5q 5e 5e 5q  4q 5q 7q|1'q 7q 5q rh.|5q 5e 5e 5q  4q 3q 4q|1h. rh.|"
     "1'q 1'e 1'e 1'q  3'q 1'q 3'q|*4'q 3'q 1'q rh.|7q 5q 4q  5q 4q 3q|1h. rh.",
     "4q 4q 2q  4q 5q 4q|2h. rh.|5q 5q 3q  5q 7q 5q|4h. rh.|"
     "4q 4q 2q  4q 5q 7q|4h. rh.|5q 5q 7q  5q 4q 3q|1h. rh."},
    {"Water for One More", 0, 0, {3, 10}, "L.....h.....L.....h.....",
     "rq.  rq 5e  4e _5e _4e  3q.|rq.  rq 4e  3e _4e _3e  1q.",
     "rq.  rq 5e  7e _5e 4e  3q.|rq 1e  3e _4e _3e  1e 7,e 5,e  1q.",
     "rq.  rq 5e  5e _7e _5e  3q.|rq.  rq 4e  2e _4e _2e  7,q.",
     "1h. rq.  7,q.|1h. rh.", "1h. 5,q.  7,q.|1h. rh.", "3h. rq.  1q.|7,h. rh.",
     "......o...........o.....", "1111", "xx11",
     "rq.  3e _4e 5e  5h.|re 7e 5e  4q. rh.|rq.  3e _4e 3e  4q.  3q.|1h. rh.|"
     "rq.  5e _7e 1'e  1'h.|re ^3'e 1'e  7q. rh.|re 5e _7e  5q 4e  5q.  3q.|1h. rh.",
     "rq.  3e _4e 5e  5q.  7q 5e|4h. rh.|rq.  3e _4e _3e  4q.  3e _1e 7,e|1h. rh.|"
     "rq.  5e _7e 1'e  1'q.  *3'q 1'e|7h. rh.|re 1'e 7e  5q 4e  5e _4e 3e  1q 7,e|1h. rh.",
     "5h.  7q 5e  7q.|4h. rh.|5h.  7q 1'e  *7q.|7q 5e  4q. rh.|"
     "re 1'e 7e  1'q.  re 7e 5e  7q.|5h. rh.|re 5e 4e  5q 4e  3q.  4q.|5h. rh."},
    {"Leave the Fire Low", 0, 0, {5, 10}, "L.....L..l..L.....L..l..",
     "rq 1'e  7e _1'e _7e  5q. rq.|rq 7e  5e _7e _5e  4q 3e  1q.",
     "rq 1'e  7e _1'e _7e  5q. rq.|5e _4e 3e  4e _3e 1e  3e _1e 7,e  1q.",
     "rq 1'e  1'e _6e 1'e  4q. rq.|rq 7e  5e _7e _5e  4q 2e  7,q.",
     "1h.  5,q.  7,q.|1h.  rq.  7,q.", "1h.  5,q.  7,q.|1q.  3q.  4q 3e  1q.", "4,h.  1q.  4,q.|7,h.  rq.  7,q.",
     "...o.....o.....o.....o..", "1111", "x1x1",
     "1'h.  7q 5e  7q.|5h. rh.|4q.  5q 4e  3q 4e  3q 1e|1h. rh.|"
     "1'h.  ^3'q 1'e  3'q.|1'q 7e  5q. rh.|4q.  5q 7e  5e _4e 3e  4e _3e 1e|1h. rh.",
     "1'q.  re 7e _1'e  7q 5e  7q.|5h. rh.|re 4e _5e  4q 3e  4e _3e 1e  3q 1e|1h. rh.|"
     "1'q.  re 1'e _3'e  *4'q 3'e  1'q.|7q 1'e  5q. rh.|re 4e _5e  7q 5e  4q 3e  4q.|1h. rh.",
     "6q.  6q 5e  6q 1'e  1'q.|7q 5e  4q. rh.|5q.  5q 4e  5q 7e  5q.|4q 3e  1q. rh.|"
     "6q.  6q 5e  6q 1'e  3'q.|2'q 1'e  7q. rh.|1'q.  7q 5e  7q.  3'q.|1'h. rh."},
    {"Ask the Stars Which", 1, 0, {5, 5}, "L.....h.....L.....h.....",
     "rq 5e  6e _5e 3e  2q. rq.|rq 3e  5e _3e 2e  1q. rq.",
     "rq 5e  6e _5e 3e  2q. rq.|3e _2e 1e  2e _1e 6,e  1q. rq.",
     "rq 6e  1'e _6e 5e  4q. rq.|rq 5e  6e _5e 4e  1q. rq.",
     "1h.  5,q.  6,q.|1h. rh.", "1h.  5,q.  6,q.|1h.  2q.  3q.", "4,h.  1q.  6,q.|4,h. rh.",
     "...o.....o.....o.....o..", "1111", "x1x1",
     "3q.  5q 6e  5q.  3q.|2h. rh.|2q.  3q 5e  3q 2e  1q 6,e|1h. rh.|"
     "3q.  5q 6e  /1'q.  6q 5e|6h. rh.|5q.  3q 2e  3q 2e  1q 6,e|1h. rh.",
     "3q 2e  3e _5e 6e  5q.  3q.|2h. rh.|2q 1e  2e _3e 5e  3e _2e 1e  2q 6,e|1h. rh.|"
     "3q 5e  6q 1'e  1'q.  ^2'q 1'e|6q 1'e  6q. rh.|5q.  6e _5e 3e  5q.  2q.|1h. rh.",
     "6q.  6q 5e  6q 1'e  6q.|5q.  4q. rh.|5q.  5q 3e  5q 6e  5q.|3h. rh.|"
     "6q.  6q 5e  6q 1'e  2'q.|1'h. rh.|1'q 6e  5q 3e  5q.  6q.|1'h. rh."},
    {"Two Days East", 1, 0, {10, 10}, "L..L..L..L..L..L..L..L..",
     "1'e _6e 5e  re 5e _6e  5e _3e 2e  3q.|1'e _6e 5e  re 5e _6e  5e _3e 2e  1q.",
     "1'e _6e 5e  re 5e _6e  5e _3e 2e  3q.|5e _6e _5e  3e 2e _3e  2e _1e 6,e  1q.",
     "7e _5e 4e  re 4e _5e  4e _2e 1e  2q.|7e _5e 4e  re 4e _5e  4e _2e 1e  7,q.",
     "1q.  re 1e 1e  5,q.  6,q.|1q.  re 1e 1e  3q 2e  1q.",
     "1q.  re 1e 1e  5,q.  6,q.|1q.  2q.  3q 2e  1q 6,e",
     "7,q.  re 7,e 7,e  4,q.  5,q.|7,q.  re 7,e 7,e  2q 1e  7,q.",
     "...o..x..o.x...o..x..o.x", "1111", "xx11",
     "re 6e 6e  5q 3e  5q.  6q.|5h. rh.|re 5e 5e  3q 2e  3q 5e  3q.|1h. rh.|"
     "re 1'e 1'e  ^2'q 1'e  3'q.  2'q.|1'q 6e  5q. rh.|re 5e 6e  5q 3e  2q 1e  2q 3e|1h. rh.",
     "re 6e 6e  5e _3e 5e  6q 1'e  6q.|5q 6e  5q. rh.|re 5e 5e  3e _5e _3e  2e _3e _2e  3q.|1h. rh.|"
     "re 1'e 1'e  2'e _1'e 2'e  3'q.  2'q 1'e|6q 1'e  6q. rh.|re 5e _6e  5e _3e 2e  3e _2e 1e  2q 6,e|1h. rh.",
     "4q 4e  4q 2e  4q.  5q.|4q.  2q. rh.|4q 4e  4q 5e  7q.  5q.|4h. rh.|"
     "5q 5e  5q 3e  5q.  6q.|5q.  3q. rh.|5q 6e  5q 3e  2q.  3q.|5h. rh."},
    {"Old Friend, New Tyres", 0, 0, {3, 10}, "L..L..L..L..L..L..L..L..",
     "1q 1e  rq 3e  4q 3e  1q 7,e|1q 1e  rq 3e  4e _5e _4e  3q 1e",
     "1q 1e  rq 3e  4q 3e  1q 7,e|5e _4e 3e  4e _3e 1e  3e _1e 7,e  1q.",
     "3q 3e  rq 5e  7q 5e  3q 1e|7,q 7,e  rq 2e  4e _5e _4e  2q 7,e",
     "1q 1e  rq 1e  1q 3e  1q 7,e|1q 1e  rq 1e  4q 3e  1q 7,e",
     "1q 1e  rq 1e  1q 3e  1q 7,e|1q 1e  3q 3e  4q 4e  5q 7,e",
     "3q 3e  rq 3e  3q 5e  3q 1e|7,q 7,e  rq 7,e  7,q 1e  2q 1e",
     ".x.o.x.x.o.x.x.o.x.x.o.x", "1111", "x1x1",
     "rq 1'e  rq 1'e  1'q 7e  5q 7e|5h. rh.|rq 7e  rq 7e  5q 4e  3q 4e|1h. rh.|"
     "rq 3'e  rq 3'e  3'q 1'e  7q 1'e|1'h. rh.|rq 7e  5q 7e  5q 4e  3e _4e _3e|1h. rh.",
     "re 1'e 1'e  rq 1'e  1'e _7e 1'e  5q 7e|5h. rh.|re 7e 7e  rq 7e  5e _7e _5e  4q 3e|1h. rh.|"
     "re 3'e 3'e  rq 3'e  *4'q 3'e  1'q 3'e|1'q.  7q. rh.|re 7e _1'e  7q 5e  4e _5e _4e  3e _1e 7,e|1h. rh.",
     "5q.  7q 5e  7q. rq.|4q.  5q 4e  2q. rq.|3q 4e  5q 4e  5q. rq.|4q 3e  1q. rh.|"
     "5q.  7q 5e  1'q. rq.|7q.  5q 7e  4q. rq.|5q 7e  5q 4e  3q 1e  rq 7,e|1h. rh."},
    {"Sleep on the Load", 0, 0, {10, 10}, "L....lL....lL....lL....l",
     "1h 3e _4e  3h 1e 7,e|1h 3e _4e  5q.  4e _3e 1e",
     "1h 3e _4e  3h 1e 7,e|5e _4e 3e  4q 3e  1q. rq.",
     "7,h 1e _2e  1h 7,e 5,e|7,h 1e _2e  4q.  2e _1e 7,e",
     "1h 1q  5,h 7,q|1h 1q  3h 1q", "1h 1q  5,h 7,q|1h 3q  4h 3q", "7,h 7,q  4,h 5,q|7,h 7,q  1h 7,q",
     "....o.....o.....o.....o.", "1111", "xx11",
     "5h 4e _3e  4h 3e 1e|3q.  1q. rh.|5h 4e _3e  4h 5e _7e|5h. rh.|"
     "1'h 7e _5e  7h 5e _4e|5q.  4q. rh.|5h 4e _3e  4h 3e 7,e|1h. rh.",
     "5h 4e _3e  4e _5e _4e  3e _1e 3e|1q.  7,q. rh.|5h 4e _3e  4h 5e _7e|1'q.  5q. rh.|"
     "1'h 7e _5e  7e _1'e _7e  5e _4e 5e|7q.  5q. rh.|5e _7e _5e  4e _3e 4e  3h 1e 7,e|1h. rh.",
     "4h 5q  4h 2q|4h. rh.|4h 5q  7h 5q|4q.  2q. rh.|"
     "5h 7q  5h 4q|3q.  4q. rh.|1'h 7e _5e  4h 3q|1h. rh."},
    {"Mint Before Noon", 1, 0, {5, 5}, "L..L..L..L..L..L..L..L..",
     "5e 5e 3e  5q 6e  5e _3e 2e  3q.|2e 2e 1e  2q 3e  2e _1e 6,e  1q.",
     "5e 5e 3e  5q 6e  5e _3e 2e  3q.|5e _6e _5e  3q 2e  3e _2e 1e  1q.",
     "6e 6e 4e  6q 1'e  6e _4e 2e  4q.|6e 6e 4e  6q 1'e  6e _5e 4e  1q.",
     "1q 1e  1q.  5,q 6,e  1q.|1q 1e  1q.  2q 1e  6,q 5,e",
     "1q 1e  1q.  5,q 6,e  1q.|3q 3e  2q 2e  1q 6,e  5,q 6,e",
     "4,q 4,e  4,q.  1q 6,e  4,q.|4,q 4,e  4,q.  1q 2e  1q 6,e",
     "...o.x...o.x...o.x...o.x", "1111", "x1x1",
     "1'q 1'e  6q 1'e  2'q.  1'q.|6q 5e  5q. rh.|5q 5e  3q 5e  6q.  5q.|3q 2e  2q. rh.|"
     "1'q 1'e  6q 1'e  3'q.  2'q.|1'q 6e  1'q. rh.|6q 6e  5q 3e  2q 3e  5q 2e|1h. rh.",
     "1'e 1'e 1'e  6q 1'e  2'q 3'e  2'e _1'e 6e|5h. rh.|5e 5e 5e  3q 5e  6q 1'e  6e _5e 3e|2h. rh.|"
     "1'e 1'e 1'e  6q 1'e  3'q.  2'q 3'e|2'q 1'e  1'q. rh.|6e _1'e _6e  5e _6e _5e  3q 2e  3e _2e 6,e|1h. rh.",
     "4q.  6q 4e  6q.  1'q.|1'q 6e  6q. rh.|3q.  5q 3e  5q.  6q.|5q.  3q. rh.|"
     "4q.  6q 4e  6q.  1'q.|2'q 1'e  1'q. rh.|1'q 6e  5q 3e  5q 6e  6q.|5h. rh."},
    {"The Well Moved", 0, 0, {5, 5}, "L..L..L..L..L..L..L..L..",
     "re 5e _6e  5q 4e  3e _4e _3e  1q.|re 5e _6e  5q 4e  2e _3e _2e  1q.",
     "re 5e _6e  5q 4e  3e _4e _3e  1q.|7e _6e 5e  6e _5e 4e  3e _2e 1e  1q.",
     "re 1'e _6e  1'q 6e  4e _6e _4e  1q.|re 1'e _6e  1'q 6e  5e _6e _5e  4q.",
     "1q.  1q 5,e  6,q.  5,q.|1q.  1q 5,e  7,q.  5,q.",
     "1q.  1q 5,e  6,q.  5,q.|1q.  1q.  3q 2e  1q 5,e",
     "4,q.  4,q 1e  6,q.  1q.|4,q.  4,q 1e  3q.  1q.",
     ".x.o...x.o...x.o...x.o..", "1111", "x1x1",
     "re 1'e 7e  1'q.  re 6e 5e  6q.|5h. rh.|re 5e 4e  5q.  re 3e 2e  3q.|1h. rh.|"
     "re 1'e 7e  1'q.  re 1'e 2'e  3'q.|2'q 1'e  6q. rh.|re 7e 6e  5q 4e  3q 4e  3e _2e 1e|1h. rh.",
     "1'e 1'e 7e  1'q.  6e 6e 5e  6q.|5q 6e  5q. rh.|5e 5e 4e  5q.  3e 3e 2e  3q.|1q 2e  1q. rh.|"
     "1'e 1'e 7e  1'q.  2'e 2'e 1'e  3'q.|*4'q 3'e  1'q. rh.|re 7e _1'e  7e _6e 5e  4q 5e  3e _2e 1e|1h. rh.",
     "6q.  6q 1'e  6q.  4q.|6h. rh.|5q.  5q 6e  5q.  3q.|5h. rh.|"
     "6q.  6q 1'e  2'q.  1'q.|6q 5e  4q. rh.|5q.  5q 6e  5q 3e  2q 3e|1h. rh."},
    {"Nobody Sold the Radio", 0, 0, {10, 10}, "L..L..L..L..L..L..L..L..",
     "1'e re 1'e  7e 5e _7e  re 5e _4e  5q.|1'e re 1'e  7e 5e _7e  re 4e _3e  1q.",
     "1'e re 1'e  7e 5e _7e  re 5e _4e  5q.|5e _7e _5e  4e _5e _4e  3e _4e _3e  1q.",
     "7e re 7e  5e 4e _5e  re 4e _2e  4q.|7e re 7e  5e 4e _5e  re 2e _1e  7,q.",
     "1q.  1q 1e  rq 5,e  7,q.|1q.  1q 1e  rq 3e  4q 3e",
     "1q.  1q 1e  rq 5,e  7,q.|1q.  3q 3e  4q 3e  1q 7,e",
     "7,q.  7,q 7,e  rq 4,e  5,q.|7,q.  7,q 7,e  rq 1e  2q 1e",
     "...o.....o.x...o.....o.x", "1111", "xx11",
     "4e 4e 4e  5q 4e  5q.  7q.|5q. rq. rh.|4e 4e 4e  5q 4e  3q.  4q.|1q. rq. rh.|"
     "7e 7e 7e  1'q 7e  1'q.  3'q.|1'q. rq. rh.|7e 7e 7e  5q 4e  5q 4e  3q 7,e|1h. rh.",
     "4e 4e 4e  5e _4e 5e  7q.  1'q.|5q. rq. rh.|4e 4e 4e  5e _4e 3e  4q.  3q.|1q. rq. rh.|"
     "7e 7e 7e  1'e _7e 1'e  3'q.  *4'q.|3'q 1'e  1'q. rh.|re 7e _1'e  7e _5e 4e  5e _4e 3e  4e _3e 1e|1h. rh.",
     "2'q.  2'q 1'e  7q. rq.|1'q 7e  5q 7e  4q. rq.|2'q.  2'q 1'e  7q.  1'q.|7h. rh.|"
     "1'q.  1'q 7e  5q. rq.|7q 5e  4q 5e  3q. rq.|4e 4e 4e  5q 4e  7q.  5q.|1'h. rh."},
    {"Sand in the Tuner", 0, 0, {10, 10}, "........................",
     "1,q 5,e  rq 7,e  5,q 4,e  3,e _4,e _3,e|1,q 5,e  rq 7,e  1e _7,e 5,e  7,q.",
     "1,q 5,e  rq 7,e  5,q 4,e  3,e _4,e _3,e|1q 7,e  5,q 4,e  3,e _4,e _3,e  1,q.",
     "7,q. rq 1e  7,q 5,e  4,e _5,e _4,e|7,q. rq 1e  2e _1e 7,e  5,q.",
     "1q 1e  rq 7,e  5,q. rq 3e|1q 1e  rq 7,e  1q 7,e  5,q.",
     "1q 1e  rq 7,e  5,q. rq 3e|1q 7,e  5,q 7,e  3q 3e  1q.",
     "7,q.  rq 7,e  5,q.  4,q.|7,q.  rq 7,e  5,q 4,e  5,q.",
     "...o.x...o.x...o.x...o.x", "1111", "x1x1",
     "re 1'e 1'e  *1'q 7e  5q. rq.|re 5e 7e  5q. rh.|re 5e 5e  *5q 4e  3q. rq.|re 3e _4e  1q. rh.|"
     "re 1'e 1'e  *1'q 3'e  1'q. rq.|re 7e _1'e  7q. rh.|re 5e 7e  5q 4e  3e _4e _3e  1q.|rq 7,e  1q. rh.",
     "re 3'e 1'e  *1'q 7e  5q. rq.|re 5e _7e  1'q. rh.|re 7e 5e  *5q 4e  3q. rq.|re 3e _4e  1q. rh.|"
     "re 3'e 3'e  *4'q 3'e  1'q. rq.|re 1'e _3'e  1'q. rh.|re 7e _1'e  7q 5e  4e _5e _4e  3q 7,e|1h. rh.",
     "4h.  5q 4e  2q.|4q. rq. rh.|5h.  7q 5e  4q.|3q. rq. rh.|"
     "4h.  5q 7e  1'q.|7q. rq. rh.|1'q.  7q 5e  4q 5e  7q.|5h. rh."},
    {"Four Corners of Shade", 1, 0, {5, 5}, "L....lL....lL....lL....l",
     "5h 3e _2e  3h 2e 1e|2h 1e 6,e  1h.",
     "5h 3e _2e  3h 2e 1e|2e _3e _2e  1e 6,e 5,e  1h.",
     "6h 5e _4e  5h 4e 2e|4h 5e _6e  4h.",
     "1h 1q  5,h 6,q|1h 1q  2h 5,q", "1h 1q  5,h 6,q|1h 2q  3h 2q", "4,h 4,q  1h 6,q|4,h 4,q  5,h 4,q",
     "....o.....o.....o.....o.", "1111", "xx11",
     "3h 5q  6h 5e _3e|5h. rh.|2h 3q  5h 3e _2e|3q.  2q. rh.|"
     "3h 5q  6h 1'q|^2'q.  1'q. rh.|6h 5e _3e  2h 3e 6,e|1h. rh.",
     "3e _5e _3e  5q 6e  6h 5e _3e|5h. rh.|2e _3e _2e  3q 5e  5h 3e _2e|3q.  2q. rh.|"
     "3e _5e _3e  5q 6e  1'h 2'e _3'e|2'q.  1'q. rh.|6h 5e _3e  2e _3e _2e  1q 6,e|1h. rh.",
     "6h 6q  1'h 6q|4q.  6q. rh.|6h 6q  1'h 2'q|1'h. rh.|"
     "5h 5q  6h 5q|3q.  5q. rh.|3h 5e _6e  5h 2q|1h. rh."},
    {"Letter in a Boot", 0, 1, {8, 10}, "L..L..L..L..L..L..L..L..",
     "re 5e 1'e  re 5e 1'e  re 5e 7e  re 4e 7e|re 4e _5e  re 4e _5e  re 3e _4e  1q.",
     "re 5e 1'e  re 5e 1'e  re 5e 7e  re 4e 7e|5e _4e 3e  4e _3e 1e  3e _1e 7,e  1q.",
     "re 6e 1'e  re 6e 1'e  re 5e 1'e  re 6e 1'e|re 5e 7e  re 4e 7e  re 2e 4e  7,q.",
     "1h.  5,q.  7,q.|1h.  rq.  5,q.", "1h.  5,q.  7,q.|1q.  3q.  1q.  7,q.", "6,h.  1q. rq.|7,h.  rq.  7,q.",
     "......o...........o.....", "1111", "xx11",
     "rq. rq 5e  7q 1'e  1'q.|rq 7e  5q 4e  5q. rq.|rq. rq 4e  5q 7e  5q.|rq 4e  3q 1e  1q. rq.|"
     "rq. rq 5e  7q 1'e  /3'q.|rq 3'e  1'q 7e  1'q. rq.|rq. rq 7e  5q 4e  3q 4e|1h. rh.",
     "rq. rq 5e  7e _1'e _7e  1'q.|rq 7e  5e _7e _5e  4q. rq.|rq. rq 4e  5e _7e _5e  5q.|rq 4e  3q 1e  1q. rq.|"
     "rq. rq 1'e  3'q 4'e  3'q.|rq 3'e  1'q 7e  1'q. rq.|rq. rq 1'e  7e _5e 4e  5e _4e 3e|1h. rh.",
     "1'q.  1'q 7e  1'q. rq.|7q.  5q 4e  7q. rq.|1'q.  1'q 7e  3'q. rq.|2'q.  1'q 7e  2'q. rq.|"
     "1'q.  7q 5e  7q. rq.|5q.  4q 3e  4q. rq.|re 3e _4e  5q 4e  3q.  rq 4e|5h. rh."},
    {"Teach Me That One", 1, 0, {2, 2}, "L..L..L..L..L..L..L..L..",
     "1e 3e 5e  6e _5e 3e  re 3e _5e  3q.|1e 3e 5e  6e _5e 3e  re 2e _3e  1q.",
     "1e 3e 5e  6e _5e 3e  re 3e _5e  3q.|6e _5e 3e  5e _3e 2e  3e _2e 1e  1q.",
     "2e 4e 6e  1'e _6e 4e  re 4e _6e  4q.|2e 4e 6e  1'e _6e 4e  re 3e _4e  2q.",
     "1q.  rq 5,e  1q.  rq 3e|1q.  rq 5,e  6,q 5,e  1q.",
     "1q.  rq 5,e  1q.  rq 3e|1q.  3q.  2q 1e  6,q 5,e",
     "2q.  rq 6,e  2q.  rq 4e|2q.  rq 6,e  4q 3e  2q.",
     "......o...x.......o...x.", "1111", "x1x1",
     "3q 3e  3q 2e  3q 5e  3q.|2q. rq. rh.|3q 3e  3q 2e  1q 2e  6,q.|1q. rq. rh.|"
     "5q 5e  5q 3e  5q 6e  /1'q.|6q.  5q. rh.|3q 5e  3q 2e  3q.  2q.|1h. rh.",
     "3e 3e 3e  3q 2e  3e _5e 6e  5q.|3q 2e  2q. rh.|3e 3e 3e  3q 2e  1e _2e 3e  2q.|1q. rq. rh.|"
     "5e 5e 5e  5q 3e  5e _6e 1'e  2'q.|1'q 6e  5q. rh.|6e _5e 3e  5e _3e 2e  3e _2e 1e  2q 6,e|1h. rh.",
     "6q.  4q 6e  6q.  1'q.|6q 4e  2q. rh.|5q.  3q 5e  5q.  6q.|5q 3e  1q. rh.|"
     "6q.  4q 6e  1'q.  2'q.|1'q 6e  4q. rh.|5q 3e  5q 3e  2q 5e  3q 2e|1h. rh."},
    {"Tent Facing East", 0, 0, {3, 3}, "L.....L.....L.....L.....",
     "rq 1e  3e _1e 7,e  rq 1e  3q.|rq 1e  3e _4e _3e  1e _7,e 5,e  7,q.",
     "rq 1e  3e _1e 7,e  rq 1e  3q.|4e _5e _4e  3e _4e _3e  1e _7,e 5,e  1q.",
     "rq 3e  5e _3e 1e  rq 3e  5q.|rq 3e  5e _7e _5e  3e _1e 7,e  1q.",
     "1q.  1e re 1e  3q.  rq 1e|1q.  1e re 1e  7,q 5,e  7,q.",
     "1q.  1e re 1e  3q.  rq 1e|1q.  3e re 3e  4q 3e  1q 7,e",
     "3q.  3e re 3e  5q.  rq 3e|3q.  3e re 3e  1q 7,e  1q.",
     "x.....o...o.x.....o...o.", "1111", "xx11",
     "re 5e 5e  7e _5e 4e  5q. rq.|re 4e 4e  5e _4e 3e  4q. rq.|re 3e 3e  4e _3e 1e  3q. rq.|7,q 1e  1q. rh.|"
     "re 5e 5e  7e _5e 4e  1'q. rq.|re 7e 7e  1'e _7e 5e  7q. rq.|re 5e 5e  4e _5e _4e  3e _4e _3e  1q 7,e|1h. rh.",
     "re 5e _7e  5e _4e 5e  7q. rq.|re 4e _5e  4e _3e 4e  5q. rq.|re 3e _4e  3e _1e 3e  4q. rq.|3q 1e  1q. rh.|"
     "re 1'e _3'e  1'e _7e 1'e  3'q. rq.|re 7e _1'e  7e _5e 7e  1'q. rq.|re 5e _7e  5e _4e 3e  4q.  3q.|1h. rh.",
     "7q.  7q 5e  7q 1'e  7q.|5h. rh.|7q.  7q 5e  7q 1'e  *3'q.|1'q 7e  7q. rh.|"
     "1'q.  1'q 7e  5q 7e  5q.|4h. rh.|re 5e 5e  4q 3e  4q 5e  rq.|1h. rh."},
};

/* ------------------------------------------------------------ the solos --- */
/* four bars each: a question and its answer. A chorus of a solo is two of them. They are played over the home riff */
static const char *const LOW_MIN[] = {
    "re 3e _4e  5q 4e  5q. rq.|re 7e 5e  4q 3e  4q. rq.|re 3e _4e  5q 4e  3e _4e _3e  1q 7,e|1h. rh.",
    "1'q 7e  5e _7e _5e  4q. rq.|re 4e _5e  4e _3e 1e  3q. rq.|1'q 7e  5e _7e _5e  4e _5e _4e  3e _1e 7,e|1h. rh.",
    "5e 5e 5e  *5q 4e  5e 5e 5e  *5q 4e|3e _4e _3e  1q. rh.|5e 5e 5e  *5q 7e  5e _4e 3e  4e _3e 1e|1h. rh.",
    "*5h.  4q 3e  4q.|3q.  1q. rh.|*5h.  7q 5e  4q 3e|1h. rh.",
    "1e 3e _4e  5e _4e 3e  1e 3e _4e  5q.|re 7e 5e  7q. rh.|1'e _7e 5e  7e _5e 4e  5e _4e 3e  4e _3e 1e|1h. rh.",
    "rq 5e  7e _1'e _7e  5q. rq.|rq 4e  5e _7e _5e  4q. rq.|rq 3e  4e _5e _4e  3q 1e  7,q 5,e|1h. rh.",
    "4q.  4q 3e  4q 5e  4q.|3q 1e  1q. rh.|4q.  4q 5e  7q 5e  4q 3e|1h. rh.",
    "re 1'e re  1'e re 7e  re 5e re  7q.|5q. rq. rh.|re 7e re  7e re 5e  re 4e re  3q 7,e|1h. rh.",
};
static const char *const HIGH_MIN[] = {
    "re 1'e _3'e  *4'q 3'e  4'q. rq.|re 5'e 4'e  3'q 1'e  3'q. rq.|re 1'e _3'e  4'q 3'e  1'e _3'e _1'e  7q 5e|1'h. rh.",
    "*5'q.  *5'q.  4'e _3'e 1'e  3'q.|1'q. rq. rh.|*5'q.  *5'q.  4'e _3'e 1'e  7e _1'e _7e|5h. rh.",
    "1'e 1'e 1'e  ^3'q 1'e  1'e 1'e 1'e  ^4'q 3'e|1'q.  7q. rh.|1'e 1'e 1'e  ^3'q 1'e  7e _1'e _7e  5e _4e 3e|1h. rh.",
    "*3'h.  1'q 3'e  4'q.|3'q 1'e  7q. rh.|*3'h.  1'q 7e  5q 7e|1'h. rh.",
    "3'e _1'e 7e  1'e _7e 5e  3'e _1'e 7e  1'q.|re 7e _1'e  3'q. rh.|4'e _3'e 1'e  3'e _1'e 7e  1'e _7e 5e  7e _5e 4e|5q.  1'q. rh.",
    "1'e _3'e _1'e  _3'e _1'e _3'e  1'q 7e  5q.|7q.  1'q. rh.|1'e _3'e _1'e  _3'e _1'e _3'e  *4'q 3'e  1'q 7e|1'h. rh.",
    "rq 3'e  1'e _7e 5e  7q. rq.|rq *4'e  3'e _1'e 7e  1'q. rq.|rq 3'e  1'e _7e 5e  4e _5e _4e  3q 5e|1'h. rh.",
};
static const char *const SLOW_MIN[] = {
    "*5h.  rq 4e  3e _4e _3e|1h. rh.|re 3e _4e  *5q.  7q 5e  4q 3e|1h. rh.",
    "1'q.  7e _1'e _7e  5h.|rq 4e  5e _4e 3e  4q. rq.|1'q.  7e _1'e _7e  5q 4e  3q 4e|1h. rh.",
    "rq.  1'e _3'e _1'e  7q.  5q.|7h. rh.|rq.  7e _1'e _7e  5q 4e  3e _1e 7,e|1h. rh.",
    "*3'h.  re 1'e _7e  1'q.|5h. rh.|re 5e _7e  1'q 7e  5q 7e  4e _3e 4e|1h. rh.",
    "re 5s _7s _5e  4q.  re 4s _5s _4e  3q.|1q.  7,q. rh.|re 5s _7s _5e  4q 3e  4e _3e 1e  3q 7,e|1h. rh.",
    "*1'h.  7q 5e  7q 1'e|/3'h. rh.|1'q.  7q 5e  4e _5e _4e  3q 7,e|1h. rh.",
};
static const char *const LOW_MAJ[] = {
    "re 3e _5e  6q 5e  6q. rq.|re 5e 3e  2q 3e  2q. rq.|re 3e _5e  6q 5e  3e _5e _3e  2q 6,e|1h. rh.",
    "5q 6e  1'q 6e  5q.  3q.|2q. rq. rh.|5q 6e  1'q 6e  5e _3e 2e  3e _2e 6,e|1h. rh.",
    "1e 2e _3e  5e _3e 2e  1e 2e _3e  5q.|re 6e 5e  6q. rh.|1'e _6e 5e  6e _5e 3e  5e _3e 2e  3e _2e 1e|1h. rh.",
    "3q.  3q 2e  3q 5e  3q.|2q 1e  1q. rh.|3q.  3q 5e  6q 5e  3q 2e|1h. rh.",
    "rq 5e  6e _1'e _6e  5q. rq.|rq 3e  5e _6e _5e  3q. rq.|rq 2e  3e _5e _3e  2q 1e  6,q 5,e|1h. rh.",
    "5e 5e 5e  ^6q 5e  5e 5e 5e  /1'q 6e|5q.  3q. rh.|5e 5e 5e  ^6q 5e  3e _5e _3e  2e _3e _2e|1h. rh.",
};
static const char *const HIGH_MAJ[] = {
    "re 1'e _2'e  3'q 2'e  3'q. rq.|re 5'e 3'e  2'q 1'e  2'q. rq.|re 1'e _2'e  3'q 2'e  1'e _2'e _1'e  6q 5e|1'h. rh.",
    "/3'h.  2'q 3'e  5'q.|3'q 2'e  1'q. rh.|/3'h.  2'q 1'e  6q 1'e|1'h. rh.",
    "1'e 1'e 1'e  ^2'q 1'e  1'e 1'e 1'e  ^3'q 2'e|1'q.  6q. rh.|1'e 1'e 1'e  ^2'q 1'e  6e _1'e _6e  5e _3e 2e|1h. rh.",
    "5'q.  5'q 3'e  2'q 3'e  1'q.|6q 1'e  1'q. rh.|5'q.  5'q 3'e  2'e _3'e _2'e  1'q 6e|1'h. rh.",
    "1'e _2'e _1'e  6q 1'e  3'q.  2'q 1'e|6q.  5q. rh.|1'e _2'e _1'e  6q 1'e  2'e _3'e _2'e  1'q 6e|1'h. rh.",
    "rq 3'e  2'e _1'e 6e  1'q. rq.|rq 2'e  1'e _6e 5e  6q. rq.|rq 3'e  2'e _1'e 6e  5e _6e _5e  3q 5e|1'h. rh.",
};

/* the second guitar's answers, half a bar, in the tune's rests */
static const char *const ANS_MIN[] = {"re 3e _4e  3q 1e", "re 5e _4e  3e _1e 7,e", "1'e _7e 5e  4q.", "re 4e _5e  _4e _3e 1e",
                                      "rq 7,e  1q 3e", "5e _7e _5e  4e _3e 1e", "re 7e _1'e  7q 5e", "5q 4e  3q 1e", "re 1e _3e  4q 3e"};
static const char *const ANS_MAJ[] = {"re 2e _3e  2q 1e", "re 5e _3e  2e _1e 6,e", "1'e _6e 5e  3q.", "re 3e _5e  _3e _2e 1e",
                                      "rq 6,e  1q 2e", "5e _6e _5e  3e _2e 1e", "re 6e _1'e  6q 5e", "5q 3e  2q 1e", "re 1e _2e  3q 2e"};

/* ---------------------------------------------------------- the rhythms --- */
/* two bars of twelve steps, all on one grid.
 *   ca  the calabash: O the fist, o softer; T and t the fingers, hard and light
 *   hd  the hand drum: D low, d high, s a slap
 *   cl  the hands clapping: X everyone, x a few
 *   sh  the shaker: x and, softer, o
 *   ki sn ha  the kit: kick; snare s, or the stick on its rim r; hat x, open o
 *   fl fh     the last bar of a part: the calabash's and the hand drum's fill */
typedef struct {
    const char *ca, *hd, *cl, *sh, *ki, *sn, *ha, *fl, *fh;
} groove_t;
enum { G_LOPE, G_RUN, G_SIX, G_GAIT, G_SLOW, G_STOMP, G_HANDS, G_N };
static const groove_t GROOVES[G_N] = {
    [G_LOPE] = {"O.t..tO.t..tO.t..tO.tT.t", "..d..s..dd....d..s..dd.d", "...X.....X.....X.....X.x",
                "x.ox.ox.ox.ox.ox.ox.ox.o", "x.....x.....x.....x..x..", "...r.....r.....r.....r..", "x.xx.xx.xx.xx.xx.xx.xx.x",
                "O.tO.tT.tTtT", "D..d.ds.dsds"},
    [G_RUN] = {"O..o.tO..o.tO..o.tO..oTt", "D.dd.sD.dd.sD.dd.sD.ddsd", "..x..x..x..x..x..x..x..x",
               "xoxxoxxoxxoxxoxxoxxoxxox", "x.....x.x...x.....x..x..", "...s.....s.....s.....s..", "x.xx.xx.xx.xx.xx.xx.xx.o",
               "O.tO.tTtTOOt", "D.dd.sD.dsds"},
    [G_SIX] = {"O.t.t.o.t.t.O.t.t.o.t.tt", "D..d..s..d..D..d..s..d.d", "..x...x...x...x...x...x.",
               "x.xx.xx.xx.xx.xx.xx.xx.x", "x.....x.....x.....x.....", "...r.....r.....r.....r..", "x.x.x.x.x.x.x.x.x.x.x.x.",
               "O.t.t.T.tTtT", "D..d.ds.dsdD"},
    [G_GAIT] = {"O...t.T...ttO.o.t.T...tt", "D.....d...d.D.....d..dd.", "....x.....x.....x.....x.",
                "x...o.x...o.x...o.x...oo", "x...........x.....x.....", "......r...........r.....", "x...x.x...x.x...x.x...x.",
                "O...t.TtTOt.", "D...d.s.ddsd"},
    [G_SLOW] = {"O.....t...t.O.....t.....", "D.....d.....D.....d..d..", "...x.....x.....x.....x..",
                "x..o..x..o..x..o..x..o..", "x...........x...........", "......r...........r.....", "x..x..x..x..x..x..x..x..",
                "O.....t..tT.", "D.....d..ddd"},
    [G_STOMP] = {"O..t..O..t..O..t.oO..t.t", "D..s.dD.ds..D..s.dD.ds.d", "...X.....X.....X.....X..",
                 "x.xx.xx.xx.xx.xx.xx.xx.x", "x....xx.....x....xx..x..", "...s.....s.....s.....s..", "x.xx.xx.xx.xx.xx.xx.xx.x",
                 "O..T..O.tTtT", "D..s..D.dsds"},
    [G_HANDS] = {"O.....O.....O.....O.....", "D.dsd.D.dsd.D.dsd.Dd.sdd", "...X.x...X.x...X.x...X.x",
                 "x.xx.xx.xx.xx.xx.xx.xx.x", "x.....x.....x.....x.....", "...r.....r.....r.....r..", "x.xx.xx.xx.xx.xx.xx.xx.x",
                 "O.....O..T.T", "D.ds.sD.sdsd"},
};
