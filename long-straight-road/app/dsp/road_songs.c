/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * LONG STRAIGHT ROAD: ashtonwallen, 2026 */
/* The written music (included by road.c): the figures the parts play, the twenty-one pieces, and the plans a piece is
 * arranged by. Everything here is written by hand; road_band.c only chooses, places and repeats. The tests read every
 * line of it (road_test songs): each bar adds up, each note fits its chord.
 *
 * A bar is sixteen steps. Tunes: "note:length" in steps, "-" a rest, "=" the last note held on, "|" a bar line.
 * Figures and patterns: a character a step (16, 32 or 48 of them, going round).
 *   guitar    0..5 a string (low to high), A the top two together, B the next pair down, C the next, x all, softly
 *             strummed, "." let ring
 *   bass, sequencer   degrees of the chord's own scale: 1..7, 8 the octave, 9 a b c the second to the fifth above
 *             it, o the fifth below, u the seventh below; "-" held on, "." a rest */

/* ------------------------------------------------------------ figures --- */
enum { F_ROLL, F_THREES, F_WALK, F_DYADS, F_PULSE, F_BELLS, F_TOPS, F_STRUM, F_BOUNCE, F_SLOW, F_SPACED, F_TURN,
       F_HIGH3, F_ROCK, F_N };
static const char *const FIG[F_N] = {
    "0.2.3.4.5.4.3.2.",                                     /* F_ROLL: up the shape and down, in eighths */
    "1..3..4.1..3..5.",                                     /* F_THREES: three, three and two */
    "0.3.4.5.4.3.4.3.1.3.4.5.4.3.2.3.",                     /* F_WALK: two bars, the low string changing */
    "A..A..A...B..B..A..A..A...B...C.",                     /* F_DYADS: pairs pushed off the beat */
    "B.B.B.B.A.A.B.B.",                                     /* F_PULSE: pairs in straight eighths */
    "5.....4...3.....5.....4...2.....",                     /* F_BELLS: a few high notes, left ringing */
    "5.4.3.4.5.4.3.4.",                                     /* F_TOPS: the top strings rocking */
    "x...x.x...x.x...",                                     /* F_STRUM: a soft strum */
    "0..3..4...5.4...0..3..4...5.3...",                     /* F_BOUNCE */
    "0...2...3...4...5...4...3...2...",                     /* F_SLOW: the roll at half speed */
    "0.....3.4...5...........4...3...",                     /* F_SPACED */
    "2.4.5.2.4.5.2.4.5.2.4.5.2.4.5.2.4.5.2.4.5.2.4.5.",     /* F_TURN: threes across the bar, home every three bars */
    "4..5..4.3..4..5.4..5..4.3..4..3.",                     /* F_HIGH3: threes up high, for the lifts */
    "1.3.4.3.5.3.4.3.",                                     /* F_ROCK: round one ringing string */
};
enum { B_PULSE, B_TOP, B_OCT, B_WALK, B_LIFT, B_PUSH, B_LONG, B_FIFTH, B_HALF, B_UNDER, B_SONG, B_SPARE, B_N };
static const char *const BFIG[B_N] = {
    "1.1.1.1.1.1.1.1.",                                     /* B_PULSE: the eighths */
    "1.1.1.1.1.1.5.8.",                                     /* B_TOP: a climb at the end */
    "1.1.8.1.1.1.8.5.",                                     /* B_OCT */
    "1.1.1.1.1.1.1.1.1.1.1.1.5.6.5.1.",                     /* B_WALK: two bars, a small turn at the end */
    "1.8.1.8.1.8.1.8.",                                     /* B_LIFT: octaves, for the lifts */
    "1..1..1.1..15.8.",                                     /* B_PUSH */
    "1---------------",                                     /* B_LONG */
    "1-------5---6---",                                     /* B_FIFTH */
    "1-----..1-..5-8-",                                     /* B_HALF: half speed */
    "1.1.1.1.u.u.1.1.",                                     /* B_UNDER: the seventh below */
    "1---..1.5---6-5-",                                     /* B_SONG: half speed, more of a tune */
    "1...1.1...1.1.1.",                                     /* B_SPARE */
};
enum { Q_ROCK, Q_RUN, Q_SOFT, Q_FALL, Q_SIX, Q_SLOW, Q_TRIPS, Q_TURN, Q_PAIRS, Q_CLIMB, Q_N };
static const char *const QFIG[Q_N] = {
    "1.5.8.5.9.8.5.8.",                                     /* Q_ROCK: eighths */
    "1185158911851589",                                     /* Q_RUN: sixteenths */
    "1.5.9.5.8.5.9.5.",                                     /* Q_SOFT */
    "c.9.8.5.c.9.8.5.",                                     /* Q_FALL: down from the top */
    "1.5.8.9.8.5.",                                         /* Q_SIX: three beats going round against four */
    "1...5...8...9...",                                     /* Q_SLOW */
    "1581581581581589",                                     /* Q_TRIPS: threes, and a four to get home */
    "8.5.8.9.8.5.6.5.",                                     /* Q_TURN */
    "1.1.8.8.5.5.9.8.",                                     /* Q_PAIRS */
    "1.5.8.9.c.9.8.5.",                                     /* Q_CLIMB */
};
enum { O_HOLD, O_PULSE, O_OFF, O_N };
static const char *const OFIG[O_N] = {
    "................",                                     /* held (the chord is struck as it changes) */
    "x.x.x.x.x.x.x.x.",                                     /* the eighths, gently chopped */
    "..x...x...x...x.",                                     /* the off-beats */
};

/* ------------------------------------------------------------- pieces --- */
/* a chord: its name, its root and the bass's note (the same unless the bass stays put), its scale (i major, l Lydian,
 * m Mixolydian, d Dorian, a minor), the guitar's shape low to high, the organ low and high */
typedef struct {
    const char *name, *root, *bass;
    char mode;
    const char *gtr, *lo, *hi;
} schord_t;
/* a piece: its chords; its harmony as eight bars of chords at home, moving, and lifted; the two guitars' and the
 * tune's lines over each (the tune has none over the moving one); which figures its parts play */
typedef struct {
    const char *name;
    uint8_t key, minor;
    schord_t ch[5];
    const char *harm[3];
    const char *lead[3], *tune[2];
    uint8_t fa, fb, fh, ba, bb, qa, qb, of;
} song_t;
static const song_t SONGS[] = {
    {"Fields Both Sides", 4, 0,
     {{"E", "e", "e", 'i', "e2 b2 f#3 g#3 b3 e4", "e3 b3 e4 g#4", "g#3 b3 e4 b4"},
      {"A", "a", "a", 'l', "e2 a2 e3 b3 c#4 e4", "e3 c#4 e4 a4", "a3 c#4 e4 b4"},
      {"B", "b", "b", 'm', "f#2 b2 f#3 b3 d#4 f#4", "f#3 b3 d#4 f#4", "f#3 b3 d#4 b4"}},
     {"00000000", "00001111", "11112222"},
     {"b4:12 c#5:4|e5:16|f#5:4 e5:4 c#5:8|b4:16|b4:12 c#5:4|e5:8 g#5:8|f#5:12 e5:4|e5:16",
      "g#5:12 f#5:4|e5:12 b4:4|c#5:8 e5:8|b4:16|c#5:12 e5:4|a5:12 g#5:4|e5:8 c#5:8|e5:16",
      "a5:12 b5:4|c#6:12 b5:4|a5:8 e5:8|c#5:8 e5:8|f#5:12 g#5:4|b5:12 a5:4|f#5:8 d#5:8|f#5:16"},
     {"e5:4 f#5:4 g#5:8|b5:12 g#5:4|f#5:4 g#5:4 e5:8|b4:12 -:4|e5:4 f#5:4 g#5:8|b5:8 c#6:8|b5:4 g#5:4 f#5:8|e5:12 -:4",
      "c#6:8 b5:4 a5:4|e5:12 a5:4|c#6:8 b5:4 a5:4|b5:12 -:4|d#5:4 f#5:4 b5:8|a5:4 f#5:4 d#5:8|d#5:4 f#5:4 a5:4 g#5:4|f#5:12 -:4"},
     F_ROLL, F_THREES, F_HIGH3, B_PULSE, B_WALK, Q_SOFT, Q_ROCK, O_HOLD},

    {"White Posts", 2, 0,
     {{"D", "d", "d", 'm', "a2 d3 a3 d4 f#4 a4", "f#3 a3 d4 f#4", "a3 d4 f#4 a4"},
      {"C", "c", "c", 'l', "g2 c3 g3 d4 e4 g4", "e3 g3 d4 e4", "g3 c4 e4 g4"},
      {"G", "g", "g", 'i', "g2 d3 g3 b3 d4 g4", "g3 b3 d4 g4", "g3 d4 g4 b4"},
      {"A", "a", "a", 'm', "a2 e3 a3 c#4 e4 a4", "e3 a3 c#4 e4", "a3 c#4 e4 a4"}},
     {"00000000", "00110011", "22223333"},
     {"a4:4 d5:12|e5:4 f#5:12|e5:4 d5:4 a4:8|b4:16|a4:4 d5:12|f#5:4 a5:12|f#5:4 e5:4 d5:8|d5:16",
      "f#5:12 e5:4|d5:16|e5:12 d5:4|c5:8 g4:8|a4:4 d5:4 f#5:8|a5:12 f#5:4|g5:12 e5:4|d5:16",
      "b5:12 a5:4|g5:8 d5:8|b5:12 a5:4|g5:16|a5:12 b5:4|c#6:12 b5:4|a5:8 e5:8|a5:16"},
     {"f#5:2 e5:2 d5:4 a4:8|f#5:2 e5:2 d5:4 b4:8|a4:4 d5:4 e5:4 f#5:4|e5:12 -:4|f#5:2 e5:2 d5:4 a4:8|f#5:2 g5:2 a5:4 f#5:8|e5:4 f#5:4 e5:4 a4:4|d5:12 -:4",
      "d5:4 g5:4 b5:8|a5:4 g5:4 d5:8|d5:4 g5:4 b5:4 d6:4|b5:12 -:4|e5:4 a5:4 c#6:8|b5:4 a5:4 e5:8|c#6:4 b5:4 a5:4 g5:4|a5:12 -:4"},
     F_THREES, F_PULSE, F_TOPS, B_PULSE, B_UNDER, Q_ROCK, Q_CLIMB, O_HOLD},

    {"Kilometre 41", 9, 0,
     {{"A", "a", "a", 'i', "a2 e3 b3 c#4 e4 a4", "e3 a3 c#4 e4", "a3 c#4 e4 a4"},
      {"D/A", "d", "a", 'l', "a2 d3 f#3 a3 e4 a4", "f#3 a3 d4 e4", "a3 d4 f#4 a4"},
      {"F#m", "f#", "f#", 'a', "f#2 c#3 f#3 a3 e4 a4", "f#3 a3 c#4 e4", "a3 c#4 f#4 a4"},
      {"E", "e", "e", 'm', "e2 b2 e3 g#3 b3 e4", "e3 g#3 b3 e4", "g#3 b3 e4 g#4"}},
     {"00000000", "00001111", "22223311"},
     {"e5:12 f#5:4|e5:8 c#5:8|b4:4 c#5:4 a4:8|e4:16|a4:4 b4:4 c#5:8|e5:8 a5:8|f#5:4 e5:4 c#5:8|b4:4 a4:12",
      "c#5:4 e5:12|a5:12 g#5:4|e5:4 f#5:4 c#5:8|e5:16|f#5:4 a5:12|b5:4 a5:4 f#5:8|e5:4 f#5:4 a4:8|d5:8 e5:8",
      "a5:12 b5:4|c#6:16|b5:4 a5:4 f#5:8|a5:16|g#5:12 a5:4|b5:12 g#5:4|a5:12 f#5:4|e5:16"},
     {"c#5:6 e5:2 a5:8|g#5:6 f#5:2 e5:8|c#5:6 e5:2 f#5:8|e5:12 -:4|c#5:6 e5:2 a5:8|b5:6 a5:2 f#5:8|e5:6 c#5:2 b4:8|a4:12 -:4",
      "f#5:4 a5:4 c#6:8|b5:4 a5:4 f#5:8|f#5:4 a5:4 c#6:4 e6:4|c#6:12 -:4|b5:8 g#5:8|e5:8 g#5:8|a5:8 f#5:8|e5:12 -:4"},
     F_WALK, F_DYADS, F_PULSE, B_PULSE, B_TOP, Q_SIX, Q_ROCK, O_HOLD},

    {"Overtaking", 4, 1,
     {{"Em7", "e", "e", 'd', "e2 b2 d3 g3 b3 e4", "e3 g3 b3 d4", "g3 b3 d4 g4"},
      {"A", "a", "a", 'm', "e2 a2 e3 a3 c#4 e4", "e3 g3 a3 c#4", "a3 c#4 e4 g4"},
      {"Cmaj7", "c", "c", 'l', "g2 c3 e3 g3 b3 e4", "e3 g3 b3 e4", "g3 b3 e4 g4"},
      {"D", "d", "d", 'm', "a2 d3 f#3 a3 d4 e4", "f#3 a3 d4 f#4", "a3 d4 f#4 a4"},
      {"G", "g", "g", 'i', "g2 b2 d3 g3 b3 e4", "g3 b3 d4 g4", "b3 d4 g4 b4"}},
     {"00000000", "00110011", "22223344"},
     {"b4:6 d5:2 e5:8|g5:6 f#5:2 e5:8|d5:6 e5:2 b4:8|b4:16|b4:6 d5:2 e5:8|g5:6 a5:2 b5:8|a5:6 g5:2 f#5:8|e5:16",
      "g5:12 f#5:4|e5:8 b4:8|c#5:12 d5:4|e5:16|g5:12 a5:4|b5:8 g5:8|a5:12 e5:4|c#5:8 e5:8",
      "e5:4 g5:4 b5:8|b5:4 a5:4 g5:8|e5:4 g5:4 c6:8|b5:16|a5:4 b5:4 d6:8|a5:12 f#5:4|g5:4 a5:4 b5:8|d6:16"},
     {"e5:2 g5:2 a5:2 b5:10|a5:4 g5:4 e5:8|d5:2 e5:2 g5:2 a5:10|b5:12 -:4|e5:2 g5:2 a5:2 b5:10|d6:4 b5:4 a5:8|g5:4 a5:4 g5:4 f#5:4|e5:12 -:4",
      "g5:8 e5:8|b5:8 g5:8|c6:8 b5:4 g5:4|e5:12 -:4|f#5:8 a5:8|d6:8 a5:8|b5:8 g5:8|d5:12 -:4"},
     F_ROCK, F_DYADS, F_TOPS, B_UNDER, B_PUSH, Q_RUN, Q_PAIRS, O_PULSE},

    {"Slip Road", 0, 0,
     {{"Cmaj7", "c", "c", 'l', "g2 c3 g3 b3 e4 g4", "e3 g3 b3 e4", "g3 b3 e4 g4"},
      {"D/C", "d", "c", 'm', "a2 d3 f#3 a3 d4 f#4", "f#3 a3 d4 f#4", "a3 d4 f#4 a4"},
      {"Am7", "a", "a", 'd', "a2 e3 g3 c4 e4 g4", "e3 g3 c4 e4", "g3 c4 e4 a4"},
      {"Em", "e", "e", 'a', "b2 e3 g3 b3 e4 g4", "e3 g3 b3 e4", "g3 b3 e4 b4"},
      {"G", "g", "g", 'i', "g2 d3 g3 b3 d4 g4", "d3 g3 b3 d4", "g3 b3 d4 b4"}},
     {"00000000", "00001111", "22224433"},
     {"g5:16|f#5:12 e5:4|b4:16|-:16|g5:16|a5:8 f#5:8|e5:12 d5:4|e5:16",
      "e5:12 g5:4|b5:12 a5:4|g5:8 e5:8|g5:16|f#5:12 a5:4|d6:12 b5:4|a5:8 f#5:8|a5:16",
      "c6:12 b5:4|a5:8 e5:8|c6:12 d6:4|e6:16|d6:12 b5:4|g5:8 b5:8|b5:12 g5:4|e5:8 g5:8"},
     {"e5:4 g5:4 b5:4 g5:4|a5:4 g5:4 e5:8|d5:4 e5:4 g5:4 b5:4|g5:12 -:4|e5:4 g5:4 b5:4 d6:4|b5:4 a5:4 g5:8|f#5:4 e5:4 d5:4 b4:4|e5:12 -:4",
      "a5:4 c6:4 e6:8|d6:4 c6:4 a5:8|a5:4 b5:4 c6:4 e6:4|c6:12 -:4|b5:4 d6:4 b5:8|g5:4 b5:4 d5:8|e5:4 g5:4 b5:8|g5:12 -:4"},
     F_TURN, F_BELLS, F_TOPS, B_PULSE, B_OCT, Q_RUN, Q_CLIMB, O_HOLD},

    {"Window Down", 7, 0,
     {{"G", "g", "g", 'm', "g2 b2 d3 g3 d4 g4", "d3 g3 b3 d4", "g3 b3 d4 g4"},
      {"F", "f", "f", 'l', "f2 c3 f3 a3 c4 g4", "c3 f3 a3 c4", "f3 a3 c4 g4"},
      {"C", "c", "c", 'i', "g2 c3 e3 g3 d4 g4", "e3 g3 c4 e4", "g3 c4 e4 g4"},
      {"D", "d", "d", 'm', "a2 d3 a3 d4 f#4 a4", "f#3 a3 d4 f#4", "a3 d4 f#4 a4"}},
     {"00110011", "00000000", "22223333"},
     {"d5:4 g5:8 a5:4|b5:8 g5:8|a5:4 g5:4 f5:8|c5:16|d5:4 g5:8 a5:4|b5:4 d6:4 b5:8|a5:4 c6:4 a5:8|g5:16",
      "d6:12 b5:4|g5:16|b5:12 a5:4|d5:16|g5:4 a5:4 b5:8|d6:8 b5:8|a5:4 g5:4 d5:8|g5:16",
      "e5:4 g5:4 c6:8|b5:4 g5:4 e5:8|e5:4 g5:4 c6:4 d6:4|e6:16|d6:12 b5:4|a5:8 f#5:8|a5:4 b5:4 d6:8|a5:16"},
     {"g5:2 a5:2 b5:4 d5:8|g5:2 a5:2 b5:4 g5:8|a5:2 g5:2 f5:4 c5:8|f5:4 g5:4 a5:4 -:4|g5:2 a5:2 b5:4 d5:8|b5:2 c6:2 d6:4 b5:8|c6:4 a5:4 f5:4 a5:4|g5:12 -:4",
      "c6:6 b5:2 g5:8|e5:6 g5:2 c6:8|b5:4 g5:4 e5:8|d5:12 -:4|a5:6 f#5:2 d5:8|f#5:6 a5:2 d6:8|c6:4 a5:4 f#5:8|a5:12 -:4"},
     F_BOUNCE, F_STRUM, F_PULSE, B_TOP, B_PUSH, Q_PAIRS, Q_SOFT, O_OFF},

    {"Long Gradient", 9, 1,
     {{"Am", "a", "a", 'a', "a2 e3 g3 c4 e4 a4", "e3 a3 c4 e4", "a3 c4 e4 a4"},
      {"Fmaj7", "f", "f", 'l', "f2 c3 f3 a3 e4 a4", "f3 a3 c4 e4", "a3 c4 e4 a4"},
      {"G6", "g", "g", 'm', "g2 d3 g3 b3 e4 a4", "g3 b3 d4 e4", "b3 d4 e4 b4"},
      {"C", "c", "c", 'i', "g2 c3 g3 c4 e4 g4", "e3 g3 c4 e4", "g3 c4 e4 g4"}},
     {"00000000", "00001122", "33331122"},
     {"e5:12 d5:4|c5:8 a4:8|b4:4 c5:4 d5:8|e5:16|a5:12 g5:4|e5:8 c5:8|d5:4 e5:4 b4:8|a4:16",
      "c5:4 e5:4 a5:8|g5:4 e5:4 a5:8|b5:4 a5:4 e5:8|g5:16|a5:12 g5:4|c6:8 a5:8|b5:12 a5:4|g5:8 d5:8",
      "g5:4 c6:4 e6:8|d6:4 c6:4 g5:8|e5:4 g5:4 c6:8|e6:12 d6:4|c6:12 a5:4|f5:8 a5:8|b5:12 c6:4|d6:16"},
     {"a4:4 c5:4 e5:4 a5:4|g5:8 e5:8|d5:4 e5:4 g5:4 e5:4|c5:4 d5:4 e5:8|a4:4 c5:4 e5:4 a5:4|b5:4 c6:4 a5:8|g5:4 e5:4 d5:4 b4:4|a4:12 -:4",
      "e5:8 g5:8|c6:12 b5:4|g5:8 e5:8|g5:12 -:4|a5:8 c6:8|a5:4 g5:4 f5:8|g5:8 b5:8|d6:12 -:4"},
     F_ROLL, F_WALK, F_HIGH3, B_PULSE, B_OCT, Q_ROCK, Q_RUN, O_HOLD},

    {"Grain Silo", 11, 1,
     {{"Bm7", "b", "b", 'd', "f#2 b2 f#3 a3 d4 f#4", "f#3 a3 b3 d4", "a3 b3 d4 f#4"},
      {"E", "e", "e", 'm', "e2 b2 e3 g#3 b3 f#4", "e3 g#3 b3 d4", "g#3 b3 e4 g#4"},
      {"Gmaj7", "g", "g", 'l', "g2 d3 g3 b3 d4 f#4", "g3 b3 d4 f#4", "b3 d4 f#4 b4"},
      {"A", "a", "a", 'm', "a2 e3 a3 c#4 e4 f#4", "a3 c#4 e4 f#4", "a3 c#4 e4 a4"},
      {"D", "d", "d", 'i', "a2 d3 a3 d4 e4 f#4", "f#3 a3 d4 f#4", "a3 d4 f#4 a4"}},
     {"00000000", "00001111", "22223344"},
     {"f#5:8 e5:4 d5:4|b4:16|d5:4 e5:4 f#5:8|e5:16|f#5:8 e5:4 d5:4|b4:8 a4:8|b4:4 d5:4 e5:4 d5:4|b4:16",
      "b5:12 a5:4|f#5:16|d5:4 f#5:4 a5:8|f#5:16|g#5:12 f#5:4|e5:8 b4:8|e5:4 f#5:4 g#5:8|b5:16",
      "g5:4 b5:4 d6:8|c#6:4 b5:4 g5:8|g5:4 b5:4 d6:8|b5:16|c#6:12 b5:4|a5:8 e5:8|f#5:4 a5:4 d6:8|a5:16"},
     {"b4:2 d5:2 e5:4 f#5:8|a5:4 f#5:4 e5:8|b4:2 d5:2 e5:4 f#5:4 e5:4|d5:12 -:4|b4:2 d5:2 e5:4 f#5:8|b5:4 a5:4 f#5:8|e5:4 f#5:4 e5:4 d5:4|b4:12 -:4",
      "d6:6 b5:2 g5:8|f#5:6 g5:2 b5:8|d6:6 b5:2 g5:4 b5:4|a5:12 -:4|c#6:6 a5:2 e5:8|a5:6 b5:2 c#6:8|d6:6 a5:2 f#5:8|f#5:12 -:4"},
     F_THREES, F_ROCK, F_TOPS, B_PUSH, B_UNDER, Q_TRIPS, Q_PAIRS, O_PULSE},

    {"Skylarks", 5, 0,
     {{"F", "f", "f", 'i', "f2 c3 f3 a3 c4 g4", "f3 a3 c4 f4", "a3 c4 f4 a4"},
      {"Bb", "bb", "bb", 'l', "f2 bb2 f3 bb3 d4 g4", "f3 bb3 d4 f4", "bb3 d4 f4 bb4"},
      {"Dm7", "d", "d", 'a', "a2 d3 f3 a3 c4 g4", "f3 a3 c4 d4", "a3 c4 d4 a4"},
      {"C", "c", "c", 'm', "g2 c3 g3 c4 d4 g4", "e3 g3 c4 e4", "g3 c4 e4 g4"}},
     {"00001111", "00000000", "22221133"},
     {"c5:12 d5:4|f5:16|g5:4 f5:4 d5:8|c5:16|d5:12 f5:4|g5:8 f5:8|d5:4 c5:4 bb4:8|d5:16",
      "a5:12 g5:4|f5:8 c5:8|a5:12 bb5:4|c6:16|a5:12 g5:4|f5:8 d5:8|f5:4 g5:4 a5:4 g5:4|f5:16",
      "d5:4 f5:4 a5:8|c6:4 a5:4 f5:8|d5:4 f5:4 a5:8|c6:4 d6:12|bb5:12 a5:4|f5:8 d5:8|e5:4 g5:4 c6:8|g5:16"},
     {"a5:4 g5:2 f5:2 c5:8|a5:4 g5:2 a5:2 c6:8|a5:4 g5:2 f5:2 d5:8|c5:12 -:4|d5:4 f5:2 g5:2 bb5:8|a5:4 g5:2 f5:2 d5:8|f5:4 g5:4 f5:4 d5:4|f5:12 -:4",
      "f5:4 a5:4 d6:8|c6:4 a5:4 f5:8|f5:4 a5:4 d6:4 f6:4|d6:12 -:4|d6:4 c6:4 bb5:8|f5:4 bb5:4 d6:8|c6:4 g5:4 e5:8|g5:12 -:4"},
     F_WALK, F_BELLS, F_HIGH3, B_TOP, B_PULSE, Q_SOFT, Q_FALL, O_HOLD},

    {"Overhead Wires", 0, 0,
     {{"C", "c", "c", 'm', "g2 c3 g3 c4 d4 g4", "g3 c4 d4 g4", "g3 c4 e4 g4"},
      {"Bb/C", "bb", "c", 'l', "f2 bb2 f3 bb3 d4 g4", "f3 bb3 d4 f4", "g3 bb3 d4 f4"},
      {"F", "f", "f", 'i', "f2 c3 f3 a3 c4 g4", "f3 a3 c4 f4", "a3 c4 f4 a4"},
      {"Bb", "bb", "bb", 'l', "f2 bb2 f3 bb3 d4 g4", "f3 bb3 d4 f4", "bb3 d4 f4 bb4"}},
     {"00000000", "00000011", "33332222"},
     {"g5:16|=:8 e5:4 f5:4|g5:16|c5:16|g5:16|bb5:8 a5:4 g5:4|e5:8 d5:8|c5:16",
      "c6:12 bb5:4|g5:16|e5:4 g5:4 c6:8|bb5:8 g5:8|c6:12 d6:4|e6:12 d6:4|d6:8 bb5:8|f5:8 g5:8",
      "d6:12 c6:4|bb5:8 f5:8|d6:12 c6:4|d6:16|c6:12 bb5:4|a5:8 f5:8|g5:4 a5:4 c6:8|c6:16"},
     {"c5:4 d5:4 e5:4 g5:4|bb5:4 a5:4 g5:8|e5:4 d5:4 c5:8|g4:12 -:4|c5:4 d5:4 e5:4 g5:4|c6:4 bb5:4 g5:8|a5:4 g5:4 e5:4 d5:4|c5:12 -:4",
      "f5:4 bb5:4 d6:8|c6:4 bb5:4 f5:8|g5:4 bb5:4 d6:4 c6:4|bb5:12 -:4|c6:4 a5:4 f5:8|a5:4 c6:4 f5:8|g5:4 a5:4 g5:4 f5:4|c5:12 -:4"},
     F_PULSE, F_TURN, F_TOPS, B_PULSE, B_UNDER, Q_SIX, Q_RUN, O_PULSE},

    {"Flat Country", 2, 0,
     {{"D", "d", "d", 'l', "a2 d3 a3 e4 f#4 a4", "f#3 a3 d4 e4", "a3 d4 f#4 a4"},
      {"E/D", "e", "d", 'm', "b2 d3 g#3 b3 e4 g#4", "g#3 b3 d4 e4", "g#3 b3 e4 g#4"},
      {"Bm7", "b", "b", 'd', "f#2 b2 f#3 a3 d4 f#4", "f#3 a3 b3 d4", "a3 b3 d4 f#4"},
      {"A", "a", "a", 'i', "a2 e3 a3 c#4 e4 a4", "e3 a3 c#4 e4", "a3 c#4 e4 a4"},
      {"F#m7", "f#", "f#", 'a', "f#2 c#3 f#3 a3 e4 a4", "f#3 a3 c#4 e4", "a3 c#4 e4 f#4"}},
     {"00001111", "00110011", "22224433"},
     {"f#5:16|=:4 e5:4 f#5:4 a5:4|e5:16|=:4 d5:4 c#5:4 a4:4|b4:16|=:4 e5:4 g#5:4 b5:4|g#5:12 f#5:4|e5:16",
      "a5:12 f#5:4|d5:16|g#5:12 e5:4|b4:16|a5:12 c#6:4|d6:16|b5:12 g#5:4|e5:16",
      "d6:12 c#6:4|b5:16|f#5:4 a5:4 b5:8|d6:16|c#6:12 a5:4|f#5:16|e5:4 a5:4 c#6:8|a5:16"},
     {"a5:8 f#5:4 e5:4|d5:12 -:4|e5:8 f#5:4 a5:4|f#5:12 -:4|g#5:8 e5:4 d5:4|b4:12 -:4|e5:8 f#5:4 g#5:4|b5:12 -:4",
      "f#5:8 b5:8|d6:4 c#6:4 b5:8|a5:8 f#5:8|b5:12 -:4|a5:8 c#6:8|f#5:12 -:4|e5:8 a5:8|c#6:12 -:4"},
     F_SLOW, F_SPACED, F_ROLL, B_HALF, B_SONG, Q_SLOW, Q_SOFT, O_HOLD},

    {"Sugar Beet", 7, 0,
     {{"G", "g", "g", 'i', "g2 d3 g3 b3 d4 g4", "g3 b3 d4 g4", "b3 d4 g4 b4"},
      {"Em", "e", "e", 'a', "e2 b2 e3 g3 d4 g4", "g3 b3 e4 g4", "b3 e4 g4 b4"},
      {"C", "c", "c", 'l', "g2 c3 e3 g3 d4 g4", "g3 c4 e4 g4", "c4 e4 g4 c5"},
      {"D", "d", "d", 'm', "a2 d3 a3 d4 f#4 a4", "f#3 a3 d4 f#4", "a3 d4 f#4 a4"}},
     {"00001111", "22220000", "22223333"},
     {"d5:16|b4:8 d5:8|g5:16|=:8 f#5:4 e5:4|e5:16|b4:8 e5:8|g5:12 f#5:4|e5:16",
      "e5:12 g5:4|b5:16|a5:4 g5:4 e5:8|g5:16|d5:12 g5:4|b5:16|a5:4 g5:4 d5:8|g5:16",
      "g5:12 a5:4|c6:12 b5:4|g5:16|=:4 e5:4 g5:4 b5:4|a5:16|f#5:4 a5:4 d6:8|b5:4 a5:4 f#5:8|a5:16"},
     {"b5:4 a5:4 g5:8|d5:12 -:4|g5:4 a5:4 b5:8|d6:12 -:4|b5:4 a5:4 g5:8|e5:12 -:4|g5:4 f#5:4 e5:4 b4:4|e5:12 -:4",
      "e5:4 g5:4 c6:8|b5:4 g5:4 e5:8|g5:4 a5:4 b5:4 c6:4|g5:12 -:4|f#5:4 a5:4 d6:8|c6:4 a5:4 f#5:8|d5:4 f#5:4 a5:4 b5:4|a5:12 -:4"},
     F_SPACED, F_SLOW, F_ROLL, B_SONG, B_HALF, Q_SOFT, Q_SLOW, O_HOLD},

    {"Canal Bridge", 9, 0,
     {{"A", "a", "a", 'm', "a2 e3 a3 b3 e4 a4", "e3 a3 c#4 e4", "a3 c#4 e4 a4"},
      {"G/A", "g", "a", 'l', "a2 d3 g3 b3 d4 g4", "d3 g3 b3 d4", "g3 b3 d4 g4"},
      {"D", "d", "d", 'i', "a2 d3 a3 d4 e4 a4", "f#3 a3 d4 f#4", "a3 d4 f#4 a4"},
      {"E", "e", "e", 'm', "e2 b2 e3 g#3 b3 e4", "e3 g#3 b3 e4", "g#3 b3 e4 g#4"}},
     {"00001111", "00000000", "22223333"},
     {"e5:16|a5:8 g5:4 e5:4|c#5:4 e5:4 a4:8|b4:16|d5:16|g5:8 a5:4 b5:4|a5:4 g5:4 d5:8|d5:16",
      "a5:12 b5:4|c#6:16|b5:4 a5:4 e5:8|f#5:4 e5:12|a5:12 b5:4|c#6:8 e6:8|c#6:4 b5:4 a5:8|a5:16",
      "f#5:4 a5:12|d6:12 c#6:4|a5:4 f#5:4 d5:8|f#5:16|g#5:4 b5:12|e6:12 d6:4|b5:4 g#5:4 e5:8|b5:16"},
     {"a4:4 c#5:4 e5:8|f#5:4 e5:4 c#5:8|a4:4 c#5:4 e5:4 a5:4|e5:12 -:4|g5:4 d5:4 b4:8|d5:4 g5:4 a5:8|b5:4 a5:4 g5:4 d5:4|d5:12 -:4",
      "a5:4 d6:4 f#5:8|a5:4 b5:4 a5:8|f#5:4 e5:4 d5:8|a4:12 -:4|b4:4 e5:4 g#5:8|b5:4 a5:4 g#5:8|f#5:4 e5:4 b4:8|e5:12 -:4"},
     F_SLOW, F_BELLS, F_WALK, B_HALF, B_FIFTH, Q_SOFT, Q_TURN, O_HOLD},

    {"Wind Pump", 1, 1,
     {{"C#m7", "c#", "c#", 'a', "g#2 c#3 g#3 b3 e4 g#4", "e3 g#3 b3 c#4", "g#3 b3 c#4 e4"},
      {"Amaj7", "a", "a", 'l', "a2 e3 a3 b3 e4 g#4", "e3 a3 c#4 e4", "g#3 a3 c#4 e4"},
      {"E", "e", "e", 'i', "e2 b2 e3 g#3 b3 e4", "e3 g#3 b3 e4", "g#3 b3 e4 g#4"},
      {"B", "b", "b", 'm', "f#2 b2 f#3 b3 e4 f#4", "f#3 b3 d#4 f#4", "f#3 b3 d#4 b4"}},
     {"00001111", "22221111", "22223333"},
     {"g#5:16|e5:8 f#5:4 g#5:4|b5:16|g#5:8 e5:8|c#5:16|e5:8 f#5:4 g#5:4|e5:16|=:16",
      "b5:12 g#5:4|e5:16|f#5:4 g#5:4 b5:8|g#5:16|e5:4 a5:12|c#6:8 b5:4 a5:4|e5:4 c#5:4 b4:8|c#5:16",
      "g#5:4 b5:12|e6:12 d#6:4|b5:4 g#5:4 e5:8|g#5:16|f#5:4 b5:12|d#6:8 c#6:8|b5:4 f#5:4 d#5:4 f#5:4|f#5:16"},
     {"c#5:4 e5:4 g#5:8|b5:4 g#5:4 e5:8|c#5:4 e5:4 g#5:4 b5:4|g#5:12 -:4|a5:4 g#5:4 e5:8|c#5:4 e5:4 a5:8|b5:4 a5:4 e5:4 c#5:4|e5:12 -:4",
      "b5:6 g#5:2 e5:8|f#5:6 g#5:2 b5:8|e6:6 b5:2 g#5:8|e5:12 -:4|f#5:6 b5:2 f#5:8|d#5:6 f#5:2 b4:8|b5:6 a5:2 f#5:8|f#5:12 -:4"},
     F_BELLS, F_SLOW, F_TOPS, B_LONG, B_FIFTH, Q_ROCK, Q_CLIMB, O_HOLD},

    {"Second Flask", 2, 0,
     {{"D", "d", "d", 'i', "a2 d3 a3 d4 f#4 a4", "f#3 a3 d4 f#4", "a3 d4 f#4 a4"},
      {"G/D", "g", "d", 'l', "b2 d3 g3 b3 d4 g4", "g3 b3 d4 g4", "b3 d4 g4 b4"},
      {"Bm7", "b", "b", 'a', "f#2 b2 f#3 b3 d4 a4", "f#3 b3 d4 f#4", "a3 d4 f#4 a4"},
      {"A", "a", "a", 'm', "e2 a2 e3 a3 c#4 e4", "e3 a3 c#4 e4", "a3 c#4 e4 a4"},
      {"G", "g", "g", 'l', "g2 d3 g3 b3 d4 g4", "g3 b3 d4 g4", "b3 d4 g4 b4"}},
     {"00110011", "00001111", "22224433"},
     {"a5:12 f#5:4|d5:16|b5:12 a5:4|g5:16|a5:12 f#5:4|d5:8 e5:4 f#5:4|g5:8 d5:8|d5:16",
      "f#5:4 a5:12|d6:12 a5:4|f#5:4 e5:4 d5:8|a4:16|b4:4 d5:12|g5:12 a5:4|b5:4 a5:4 g5:8|d5:16",
      "b5:4 d6:12|c#6:4 b5:4 f#5:8|b5:4 d6:12|f#5:16|g5:4 b5:12|d6:12 b5:4|a5:4 c#6:12|e5:16"},
     {"f#5:4 e5:4 d5:8|a4:8 d5:4 e5:4|g5:4 f#5:4 d5:8|b4:12 -:4|f#5:4 e5:4 d5:8|a5:8 f#5:8|g5:4 a5:4 b5:4 g5:4|d5:12 -:4",
      "f#5:8 d5:4 f#5:4|b5:12 a5:4|f#5:8 d5:8|b4:12 -:4|b5:8 g5:4 b5:4|d6:12 b5:4|a5:8 e5:4 a5:4|a5:12 -:4"},
     F_ROLL, F_SPACED, F_WALK, B_LONG, B_FIFTH, Q_SOFT, Q_FALL, O_HOLD},

    {"Yellow Headlamps", 7, 1,
     {{"Gm7", "g", "g", 'd', "g2 d3 f3 bb3 d4 g4", "f3 g3 bb3 d4", "g3 bb3 d4 g4"},
      {"C", "c", "c", 'm', "g2 c3 g3 c4 e4 g4", "e3 g3 bb3 c4", "g3 bb3 c4 e4"},
      {"Ebmaj7", "eb", "eb", 'l', "g2 bb2 eb3 g3 d4 g4", "eb3 g3 bb3 d4", "g3 bb3 d4 g4"},
      {"F", "f", "f", 'm', "a2 c3 f3 a3 c4 g4", "f3 a3 c4 f4", "a3 c4 f4 a4"}},
     {"00000000", "00110011", "22332233"},
     {"d5:4 f5:4 g5:8|=:4 bb5:4 a5:4 g5:4|f5:4 d5:4 c5:8|d5:16|d5:4 f5:4 g5:8|=:4 bb5:4 c6:4 d6:4|c6:4 bb5:4 g5:4 f5:4|g5:16",
      "bb5:8 a5:4 g5:4|d5:16|e5:8 g5:8|c6:16|bb5:8 c6:4 d6:4|g5:16|e5:4 g5:4 c6:4 bb5:4|g5:16",
      "g5:4 bb5:12|d6:4 c6:4 bb5:8|a5:4 c6:12|f5:4 g5:4 a5:8|g5:4 bb5:12|d6:12 bb5:4|c6:12 a5:4|c6:16"},
     {"g5:6 f5:2 d5:8|c5:6 d5:2 f5:8|g5:6 a5:2 bb5:8|g5:12 -:4|d6:6 c6:2 bb5:8|g5:6 a5:2 bb5:8|a5:6 g5:2 f5:4 d5:4|g5:12 -:4",
      "bb5:8 g5:8|eb5:8 g5:8|a5:8 f5:8|c5:12 -:4|bb5:8 d6:8|c6:4 bb5:4 g5:8|a5:8 c6:8|f5:12 -:4"},
     F_ROCK, F_THREES, F_PULSE, B_PUSH, B_OCT, Q_TRIPS, Q_RUN, O_PULSE},

    {"Toll Money", 4, 0,
     {{"E", "e", "e", 'm', "e2 b2 e3 g#3 b3 e4", "e3 g#3 b3 e4", "g#3 b3 e4 g#4"},
      {"D", "d", "d", 'l', "a2 d3 a3 d4 e4 f#4", "f#3 a3 d4 f#4", "a3 d4 f#4 a4"},
      {"A", "a", "a", 'i', "e2 a2 e3 a3 c#4 e4", "e3 a3 c#4 e4", "a3 c#4 e4 a4"},
      {"C", "c", "c", 'l', "g2 c3 g3 c4 e4 g4", "e3 g3 c4 e4", "g3 c4 e4 g4"}},
     {"00001122", "00000000", "33331111"},
     {"b4:4 e5:12|f#5:4 g#5:12|b5:8 g#5:8|e5:16|d5:4 f#5:12|a5:8 f#5:8|e5:4 c#5:12|a4:8 b4:8",
      "g#5:8 b5:8|e5:16|f#5:8 g#5:4 f#5:4|e5:8 b4:8|g#5:8 b5:8|c#6:16|b5:8 g#5:4 f#5:4|e5:16",
      "g5:4 c6:12|e6:12 d6:4|b5:4 c6:4 g5:8|e5:16|f#5:4 a5:12|d6:12 c#6:4|b5:4 a5:4 f#5:8|a5:16"},
     {"e5:4 g#5:4 b5:4 e5:4|f#5:4 g#5:4 e5:8|b5:4 c#6:4 b5:4 g#5:4|e5:12 -:4|f#5:4 a5:4 d6:8|a5:4 f#5:4 d5:8|c#5:4 e5:4 a5:4 e5:4|c#5:12 -:4",
      "e5:8 g5:8|c6:8 b5:4 g5:4|e6:8 d6:4 c6:4|g5:12 -:4|f#5:8 a5:8|d6:8 c#6:4 a5:4|b5:4 a5:4 f#5:8|a5:12 -:4"},
     F_STRUM, F_ROLL, F_HIGH3, B_WALK, B_PULSE, Q_ROCK, Q_SIX, O_OFF},

    {"Gravel Pit", 6, 1,
     {{"F#m7", "f#", "f#", 'd', "f#2 c#3 f#3 a3 e4 f#4", "f#3 a3 c#4 e4", "a3 c#4 e4 f#4"},
      {"B", "b", "b", 'm', "f#2 b2 f#3 a3 d#4 f#4", "f#3 a3 b3 d#4", "a3 b3 d#4 f#4"},
      {"D", "d", "d", 'l', "a2 d3 f#3 a3 e4 f#4", "f#3 a3 d4 e4", "a3 d4 f#4 a4"},
      {"E", "e", "e", 'm', "e2 b2 e3 g#3 b3 f#4", "e3 g#3 b3 e4", "g#3 b3 e4 g#4"},
      {"A", "a", "a", 'i', "a2 e3 a3 c#4 e4 a4", "e3 a3 c#4 e4", "a3 c#4 e4 a4"}},
     {"00000000", "00110011", "22334433"},
     {"c#5:4 e5:4 f#5:8|e5:4 c#5:4 b4:8|a4:4 b4:4 c#5:8|c#5:16|c#5:4 e5:4 f#5:8|a5:4 f#5:4 e5:8|e5:4 c#5:4 b4:8|f#4:16",
      "f#5:12 a5:4|c#6:16|b5:12 a5:4|f#5:16|f#5:12 a5:4|c#6:8 e6:8|d#6:12 b5:4|f#5:16",
      "f#5:4 a5:4 d6:8|c#6:4 b5:4 a5:8|g#5:4 b5:4 e6:8|b5:16|c#6:12 b5:4|a5:8 e5:8|g#5:4 b5:12|b5:16"},
     {"f#5:6 e5:2 c#5:8|b4:6 c#5:2 e5:8|f#5:6 a5:2 b5:8|c#6:12 -:4|b5:6 a5:2 f#5:8|e5:6 f#5:2 a5:8|c#5:4 b4:4 c#5:4 e5:4|f#5:12 -:4",
      "a5:8 f#5:8|d6:8 c#6:4 a5:4|b5:8 g#5:8|e5:12 -:4|c#6:8 a5:8|e6:8 c#6:4 a5:4|b5:8 g#5:4 b5:4|b5:12 -:4"},
     F_DYADS, F_ROCK, F_TOPS, B_PULSE, B_UNDER, Q_SIX, Q_RUN, O_PULSE},

    {"Hay Bales", 10, 0,
     {{"Bb", "bb", "bb", 'i', "f2 bb2 f3 bb3 d4 f4", "f3 bb3 d4 f4", "bb3 d4 f4 bb4"},
      {"F/Bb", "f", "bb", 'm', "f2 c3 f3 a3 c4 f4", "f3 a3 c4 f4", "a3 c4 f4 a4"},
      {"Eb", "eb", "eb", 'l', "g2 bb2 eb3 g3 bb3 f4", "eb3 g3 bb3 eb4", "g3 bb3 eb4 g4"},
      {"F", "f", "f", 'm', "f2 c3 f3 a3 c4 g4", "f3 a3 c4 eb4", "a3 c4 f4 a4"},
      {"Gm", "g", "g", 'a', "g2 d3 g3 bb3 d4 g4", "g3 bb3 d4 f4", "bb3 d4 g4 bb4"}},
     {"00110010", "44442222", "22334433"},
     {"d5:8 f5:8|bb5:12 a5:4|c6:8 a5:8|f5:16|d5:8 f5:8|bb5:8 d6:8|c6:8 a5:4 c6:4|bb5:16",
      "bb5:12 a5:4|g5:16|d5:4 g5:4 bb5:8|d6:16|eb6:12 d6:4|bb5:16|g5:4 f5:4 g5:8|bb5:16",
      "g5:4 bb5:12|eb6:12 d6:4|c6:4 a5:4 f5:8|a5:16|bb5:4 d6:12|d6:8 bb5:8|c6:4 d6:4 c6:8|c6:16"},
     {"f5:2 g5:2 bb5:4 d6:8|c6:2 bb5:2 g5:4 f5:8|a5:2 bb5:2 c6:4 f5:8|c6:12 -:4|f5:2 g5:2 bb5:4 d6:8|f6:4 d6:4 bb5:8|c6:4 a5:4 f5:4 a5:4|bb5:12 -:4",
      "bb5:6 g5:2 eb5:8|g5:6 bb5:2 eb6:8|a5:6 f5:2 c5:8|f5:12 -:4|d6:6 bb5:2 g5:8|bb5:6 c6:2 d6:8|c6:4 a5:4 f5:8|c6:12 -:4"},
     F_BOUNCE, F_STRUM, F_HIGH3, B_TOP, B_WALK, Q_PAIRS, Q_SOFT, O_OFF},

    {"Water Tower", 3, 0,
     {{"Eb", "eb", "eb", 'i', "g2 bb2 eb3 g3 bb3 f4", "eb3 g3 bb3 eb4", "g3 bb3 eb4 bb4"},
      {"Ab/Eb", "ab", "eb", 'l', "ab2 c3 eb3 ab3 c4 g4", "eb3 ab3 c4 eb4", "ab3 c4 eb4 g4"},
      {"Cm7", "c", "c", 'a', "g2 c3 eb3 g3 bb3 eb4", "eb3 g3 bb3 c4", "g3 bb3 c4 g4"},
      {"Ab", "ab", "ab", 'l', "ab2 eb3 ab3 c4 eb4 g4", "eb3 ab3 c4 eb4", "ab3 c4 eb4 ab4"},
      {"Bb", "bb", "bb", 'm', "f2 bb2 f3 bb3 d4 f4", "f3 bb3 d4 f4", "bb3 d4 f4 bb4"}},
     {"00001111", "22220000", "33442244"},
     {"bb4:8 eb5:8|g5:16|f5:4 eb5:4 bb4:8|bb4:16|c5:8 eb5:8|ab5:16|g5:4 f5:4 c5:8|eb5:16",
      "g5:12 f5:4|eb5:16|c5:4 eb5:4 g5:8|bb5:16|bb5:12 ab5:4|g5:16|f5:4 g5:4 bb4:8|eb5:16",
      "c6:12 bb5:4|ab5:16|bb5:4 d6:12|f5:16|eb6:12 d6:4|c6:8 g5:8|bb5:4 c6:4 d6:8|bb5:16"},
     {"g5:6 f5:2 eb5:8|bb4:12 -:4|eb5:6 f5:2 g5:8|bb5:12 -:4|c6:6 bb5:2 ab5:8|eb5:12 -:4|ab5:4 g5:4 f5:4 c5:4|eb5:12 -:4",
      "eb5:4 ab5:4 c6:8|bb5:4 ab5:4 eb5:8|f5:4 bb5:4 d6:8|f5:12 -:4|g5:4 c6:4 eb6:8|d6:4 c6:4 g5:8|bb5:4 d6:4 c6:4 bb5:4|f5:12 -:4"},
     F_SPACED, F_SLOW, F_ROLL, B_HALF, B_SONG, Q_SLOW, Q_TURN, O_HOLD},

    {"Soft Verges", 0, 1,
     {{"Cm7", "c", "c", 'd', "g2 c3 eb3 bb3 d4 g4", "eb3 g3 bb3 c4", "g3 bb3 c4 eb4"},
      {"F/C", "f", "c", 'm', "f2 c3 f3 a3 c4 f4", "f3 a3 c4 eb4", "a3 c4 f4 a4"},
      {"Abmaj7", "ab", "ab", 'l', "ab2 eb3 g3 c4 eb4 g4", "eb3 ab3 c4 eb4", "ab3 c4 eb4 g4"},
      {"Bb", "bb", "bb", 'm', "f2 bb2 f3 bb3 d4 f4", "f3 bb3 d4 f4", "bb3 d4 f4 bb4"},
      {"Eb", "eb", "eb", 'i', "g2 bb2 eb3 g3 bb3 eb4", "eb3 g3 bb3 eb4", "g3 bb3 eb4 g4"}},
     {"00000000", "00110011", "44442233"},
     {"c5:6 g5:10|f5:6 eb5:2 c5:8|bb4:6 c5:2 d5:8|eb5:16|c5:6 g5:10|bb5:6 g5:2 f5:8|eb5:4 d5:4 bb4:8|c5:16",
      "eb5:8 g5:8|bb5:12 g5:4|a5:8 f5:8|c5:16|eb5:8 g5:8|bb5:8 c6:8|a5:12 g5:4|f5:16",
      "bb5:12 g5:4|eb6:16|d6:4 bb5:4 g5:8|bb5:16|c6:12 bb5:4|ab5:8 eb5:8|f5:4 bb5:4 d6:8|bb5:16"},
     {"g5:4 eb5:4 c5:8|-:4 c5:4 eb5:4 f5:4|g5:4 f5:4 eb5:4 d5:4|bb4:12 -:4|g5:4 eb5:4 c5:8|-:4 g5:4 bb5:4 c6:4|bb5:4 g5:4 f5:4 d5:4|c5:12 -:4",
      "g5:8 bb5:8|eb6:12 d6:4|bb5:8 g5:8|bb5:12 -:4|c6:8 eb6:8|c6:4 bb5:4 ab5:8|bb5:8 f5:8|d6:12 -:4"},
     F_TURN, F_THREES, F_TOPS, B_OCT, B_PULSE, Q_TURN, Q_RUN, O_HOLD},
};
#define SONG_N (int)(sizeof SONGS / sizeof SONGS[0])
enum { SG_FIELDS, SG_POSTS, SG_KM41, SG_OVERTAKE, SG_SLIP, SG_WINDOW, SG_GRADIENT, SG_SILO, SG_LARKS, SG_WIRES, SG_FLAT,
       SG_BEET, SG_CANAL, SG_PUMP, SG_FLASK, SG_LAMPS, SG_TOLL,
       SG_GRAVEL, SG_BALES, SG_WATER, SG_VERGES };

/* -------------------------------------------------------------- plans --- */
/* a part of a piece: its kind; its length in units of eight bars (stretched to fit Length); its harmony (HM_*); and
 * what each player does in it. Every part differs from the last by one thing, or two */
enum { HM_HOME, HM_MOVE, HM_LIFT, HM_TWO, HM_FOUR };   /* home; moving; lifted; home and moving in turn; 3 and 1 */
enum { D0, DH, DK, DB, DO, DR };                 /* drums: none, hats, kick and hats, the beat, open hats, the ride */
enum { B0, BL, BP, BV, BO };                     /* bass: none, long notes, its pulse, its other pattern, octaves */
enum { G0, GA, GB, GT, GH };                     /* the chiming guitar: none, a figure, the other, in turn, up high */
enum { O0, OL, OH, OR };                         /* the organ: none, low, high, in rhythm */
enum { Q0, Q1, Q2, Q3 };                         /* the sequencer: none, its filter shut, opening, open */
enum { L0, LN, LL, LH, LD };                     /* the lead: none, now and then, each time, in harmony, long notes */
enum { T0, TN, TL };                             /* the tune: none, now and then, each time */
enum { X_CRASH = 1, X_PREP = 2 };                /* a cymbal as it starts; the last bars drawn back before a lift */
typedef struct {
    uint8_t sec, u, hm, dr, bs, ch, og, sq, ld, tn, fl;
} part_t;
#define PARTS 30
typedef struct {
    const char *name;
    uint8_t lead;                                /* the layer it leans on when Layers is low: 0 guitar, 1 organ, 2 sequencer */
    part_t p[PARTS];
} plan_t;
enum { PL_GUITAR, PL_ORGAN, PL_SEQ, PL_BEAT, PL_CLIMB, PL_HALF, PL_HALF2, PL_STILL, PL_STILL2, PL_N };
static const plan_t PLANS[PL_N] = {
    {"guitar first", 0, {
        {S_START, 1, HM_HOME, D0, B0, GA, O0, Q0, L0, T0, 0},
        {S_START, 1, HM_HOME, DH, BL, GA, O0, Q0, L0, T0, 0},
        {S_ROAD,  2, HM_HOME, DB, BP, GA, O0, Q0, L0, T0, 0},
        {S_ROAD,  2, HM_HOME, DB, BP, GA, OL, Q0, L0, T0, 0},
        {S_TUNE,  2, HM_HOME, DB, BP, GA, OL, Q0, LN, T0, 0},
        {S_ROAD,  2, HM_TWO,  DB, BP, GT, OL, Q0, L0, T0, 0},
        {S_ROAD,  2, HM_HOME, DB, BP, GA, O0, Q1, L0, T0, 0},
        {S_TUNE,  2, HM_HOME, DB, BP, GA, O0, Q2, L0, TN, 0},
        {S_ROAD,  1, HM_HOME, DK, BP, G0, OL, Q2, L0, T0, X_PREP},
        {S_LIFT,  2, HM_LIFT, DR, BO, GH, OH, Q3, LH, T0, X_CRASH},
        {S_TUNE,  2, HM_TWO,  DB, BP, GA, OH, Q3, LL, T0, 0},
        {S_ROAD,  2, HM_HOME, DB, BP, GB, OL, Q0, L0, T0, 0},
        {S_ROAD,  2, HM_HOME, DO, BV, GB, O0, Q0, LD, T0, 0},
        {S_TUNE,  2, HM_TWO,  DO, BV, GA, OH, Q0, LN, TN, 0},
        {S_OPEN,  2, HM_HOME, DH, B0, GB, OH, Q1, L0, T0, 0},
        {S_OPEN,  1, HM_MOVE, DH, BL, GB, OH, Q2, L0, T0, X_PREP},
        {S_LIFT,  2, HM_LIFT, DR, BO, GH, OH, Q3, LH, T0, X_CRASH},
        {S_LIFT,  2, HM_TWO,  DR, BV, GT, OH, Q3, LL, TN, 0},
        {S_TUNE,  2, HM_HOME, DB, BP, GA, OL, Q2, LN, T0, 0},
        {S_ROAD,  2, HM_HOME, DB, BP, GA, O0, Q1, LD, T0, 0},
        {S_OUT,   2, HM_HOME, DB, BP, GA, O0, Q0, L0, T0, 0},
        {S_OUT,   1, HM_HOME, DH, BL, GA, O0, Q0, L0, T0, 0},
    }},
    {"organ first", 1, {
        {S_START, 1, HM_HOME, D0, B0, G0, OL, Q0, L0, T0, 0},
        {S_START, 1, HM_HOME, DH, BL, G0, OL, Q0, LD, T0, 0},
        {S_ROAD,  2, HM_HOME, DB, BP, G0, OL, Q0, LD, T0, 0},
        {S_ROAD,  2, HM_TWO,  DB, BP, GA, OL, Q0, L0, T0, 0},
        {S_TUNE,  2, HM_TWO,  DB, BP, GA, OL, Q0, LN, T0, 0},
        {S_ROAD,  2, HM_HOME, DB, BP, G0, OR, Q1, L0, T0, 0},
        {S_TUNE,  2, HM_HOME, DB, BP, GB, OR, Q1, L0, TN, 0},
        {S_ROAD,  1, HM_MOVE, DB, BL, GB, OH, Q0, L0, T0, X_PREP},
        {S_LIFT,  2, HM_LIFT, DR, BO, GH, OH, Q0, LH, T0, X_CRASH},
        {S_ROAD,  2, HM_HOME, DR, BP, GA, OH, Q0, LD, T0, 0},
        {S_ROAD,  2, HM_HOME, DB, BP, GA, O0, Q2, L0, T0, 0},
        {S_TUNE,  2, HM_TWO,  DO, BV, GA, OL, Q2, LN, T0, 0},
        {S_OPEN,  2, HM_HOME, D0, BL, G0, OH, Q2, L0, TN, 0},
        {S_OPEN,  1, HM_HOME, DK, BP, GB, OH, Q2, L0, T0, 0},
        {S_TUNE,  2, HM_TWO,  DB, BP, GT, OH, Q3, LL, T0, 0},
        {S_ROAD,  1, HM_HOME, DK, BL, GB, OR, Q3, L0, T0, X_PREP},
        {S_LIFT,  2, HM_LIFT, DR, BO, GH, OH, Q3, LH, T0, X_CRASH},
        {S_LIFT,  2, HM_LIFT, DR, BO, GH, OH, Q3, L0, TL, 0},
        {S_TUNE,  2, HM_TWO,  DB, BV, GA, OL, Q2, LN, T0, 0},
        {S_ROAD,  2, HM_HOME, DB, BP, G0, OL, Q1, LD, T0, 0},
        {S_OUT,   2, HM_HOME, DB, BP, G0, OL, Q0, L0, T0, 0},
        {S_OUT,   1, HM_HOME, DH, BL, G0, OL, Q0, L0, T0, 0},
    }},
    {"sequencer first", 2, {
        {S_START, 1, HM_HOME, D0, B0, G0, O0, Q1, L0, T0, 0},
        {S_START, 1, HM_HOME, DH, B0, G0, O0, Q1, L0, T0, 0},
        {S_ROAD,  1, HM_HOME, DK, BP, G0, O0, Q1, L0, T0, 0},
        {S_ROAD,  2, HM_HOME, DB, BP, G0, OL, Q1, L0, T0, 0},
        {S_TUNE,  2, HM_TWO,  DB, BP, G0, OL, Q2, L0, TN, 0},
        {S_ROAD,  2, HM_TWO,  DB, BP, GB, OL, Q2, L0, T0, 0},
        {S_ROAD,  2, HM_HOME, DO, BV, GB, O0, Q2, LD, T0, 0},
        {S_ROAD,  1, HM_MOVE, DK, BL, G0, OH, Q3, L0, T0, X_PREP},
        {S_LIFT,  2, HM_LIFT, DR, BO, G0, OH, Q3, L0, TL, X_CRASH},
        {S_TUNE,  2, HM_TWO,  DB, BP, GA, OH, Q3, LN, T0, 0},
        {S_ROAD,  2, HM_HOME, DB, BP, GA, O0, Q1, L0, T0, 0},
        {S_ROAD,  2, HM_HOME, DB, BV, GA, OL, Q1, L0, T0, 0},
        {S_OPEN,  2, HM_TWO,  D0, BL, G0, OH, Q2, L0, TN, 0},
        {S_OPEN,  1, HM_HOME, DH, B0, GB, OH, Q2, L0, T0, 0},
        {S_ROAD,  1, HM_MOVE, DK, BP, GB, OH, Q3, L0, T0, X_PREP},
        {S_LIFT,  2, HM_LIFT, DR, BO, GH, OH, Q3, LH, T0, X_CRASH},
        {S_LIFT,  2, HM_TWO,  DR, BO, GT, OH, Q3, LN, TN, 0},
        {S_TUNE,  2, HM_TWO,  DB, BP, G0, OL, Q3, L0, TN, 0},
        {S_ROAD,  2, HM_HOME, DB, BP, G0, O0, Q2, LD, T0, 0},
        {S_OUT,   2, HM_HOME, DB, BP, G0, O0, Q1, L0, T0, 0},
        {S_OUT,   1, HM_HOME, DH, B0, G0, O0, Q1, L0, T0, 0},
    }},
    {"beat first", 0, {
        {S_START, 1, HM_HOME, DB, B0, G0, O0, Q0, L0, T0, 0},
        {S_START, 1, HM_HOME, DB, BP, G0, O0, Q0, L0, T0, 0},
        {S_ROAD,  2, HM_HOME, DB, BP, G0, O0, Q0, LD, T0, 0},
        {S_ROAD,  2, HM_HOME, DB, BP, GB, O0, Q0, L0, T0, 0},
        {S_TUNE,  2, HM_HOME, DB, BP, GB, O0, Q0, LN, T0, 0},
        {S_ROAD,  2, HM_TWO,  DO, BP, GB, OL, Q0, L0, T0, 0},
        {S_TUNE,  2, HM_TWO,  DO, BV, GA, OL, Q0, LL, T0, 0},
        {S_ROAD,  1, HM_HOME, DB, BP, G0, O0, Q1, L0, T0, X_PREP},
        {S_LIFT,  2, HM_LIFT, DR, BO, GH, OH, Q2, LH, T0, X_CRASH},
        {S_ROAD,  2, HM_HOME, DR, BP, GA, O0, Q2, LD, T0, 0},
        {S_TUNE,  2, HM_TWO,  DB, BP, GA, OL, Q0, L0, TN, 0},
        {S_ROAD,  2, HM_HOME, DB, BP, G0, OL, Q0, L0, T0, 0},
        {S_OPEN,  2, HM_HOME, DK, BL, GB, O0, Q0, LD, T0, 0},
        {S_OPEN,  1, HM_MOVE, DH, B0, GB, OH, Q0, L0, T0, X_PREP},
        {S_LIFT,  2, HM_LIFT, DR, BO, GH, OH, Q0, LH, T0, X_CRASH},
        {S_TUNE,  2, HM_TWO,  DO, BV, GT, OH, Q3, LL, T0, 0},
        {S_ROAD,  2, HM_HOME, DB, BP, GB, OL, Q3, L0, T0, 0},
        {S_LIFT,  2, HM_LIFT, DR, BO, GH, OH, Q3, LN, TN, X_CRASH},
        {S_ROAD,  2, HM_HOME, DB, BP, GA, O0, Q0, LD, T0, 0},
        {S_OUT,   2, HM_HOME, DB, BP, GA, O0, Q0, L0, T0, 0},
        {S_OUT,   1, HM_HOME, DB, BP, G0, O0, Q0, L0, T0, 0},
    }},
    {"one long climb", 0, {
        {S_START, 1, HM_HOME, DH, BL, G0, O0, Q0, L0, T0, 0},
        {S_START, 1, HM_HOME, DK, BP, G0, O0, Q0, L0, T0, 0},
        {S_ROAD,  2, HM_HOME, DK, BP, GA, O0, Q0, L0, T0, 0},
        {S_ROAD,  2, HM_HOME, DB, BP, GA, O0, Q0, L0, T0, 0},
        {S_ROAD,  2, HM_HOME, DB, BP, GA, OL, Q0, L0, T0, 0},
        {S_TUNE,  2, HM_HOME, DB, BP, GA, OL, Q0, L0, TN, 0},
        {S_ROAD,  2, HM_TWO,  DB, BP, GA, OL, Q1, L0, T0, 0},
        {S_ROAD,  2, HM_HOME, DO, BP, GT, OL, Q1, LD, T0, 0},
        {S_TUNE,  2, HM_TWO,  DO, BV, GT, OL, Q2, LN, T0, 0},
        {S_TUNE,  2, HM_TWO,  DO, BV, GT, OH, Q2, LL, T0, 0},
        {S_ROAD,  1, HM_MOVE, DK, BL, GB, OH, Q3, L0, T0, X_PREP},
        {S_LIFT,  2, HM_LIFT, DR, BO, GH, OH, Q3, LH, T0, X_CRASH},
        {S_LIFT,  2, HM_TWO,  DR, BO, GH, OH, Q3, LL, TN, 0},
        {S_ROAD,  2, HM_HOME, DR, BV, GB, OH, Q3, LD, T0, 0},
        {S_OPEN,  2, HM_HOME, DH, BL, GB, OL, Q1, L0, TN, 0},
        {S_OPEN,  1, HM_MOVE, DK, BP, GB, OH, Q2, L0, T0, X_PREP},
        {S_LIFT,  3, HM_LIFT, DR, BO, GH, OH, Q3, LH, TN, X_CRASH},
        {S_TUNE,  2, HM_TWO,  DO, BP, GA, OL, Q2, LN, T0, 0},
        {S_ROAD,  2, HM_HOME, DB, BP, GA, OL, Q1, L0, T0, 0},
        {S_OUT,   2, HM_HOME, DB, BP, GA, O0, Q0, L0, T0, 0},
        {S_OUT,   1, HM_HOME, DK, BP, G0, O0, Q0, L0, T0, 0},
    }},
    {"half speed", 0, {
        {S_START, 1, HM_HOME, D0, B0, GA, O0, Q0, L0, T0, 0},
        {S_START, 1, HM_HOME, D0, BL, GA, OL, Q0, L0, T0, 0},
        {S_ROAD,  1, HM_HOME, DB, BP, GA, OL, Q0, L0, T0, 0},
        {S_TUNE,  2, HM_HOME, DB, BP, GA, OL, Q0, LL, T0, 0},
        {S_ROAD,  1, HM_MOVE, DB, BP, GB, OL, Q0, L0, T0, 0},
        {S_TUNE,  2, HM_TWO,  DB, BP, GB, O0, Q1, L0, TN, 0},
        {S_ROAD,  1, HM_HOME, DK, BL, GA, OH, Q1, L0, T0, X_PREP},
        {S_LIFT,  2, HM_LIFT, DR, BV, GH, OH, Q0, LH, T0, X_CRASH},
        {S_TUNE,  2, HM_TWO,  DB, BP, GA, OL, Q0, LN, T0, 0},
        {S_OPEN,  1, HM_HOME, D0, B0, GB, OH, Q1, L0, T0, 0},
        {S_OPEN,  2, HM_HOME, DH, BL, GB, OH, Q2, L0, TN, 0},
        {S_TUNE,  2, HM_TWO,  DB, BV, GA, OL, Q2, LL, T0, 0},
        {S_ROAD,  1, HM_MOVE, DK, BL, GB, OH, Q3, L0, T0, X_PREP},
        {S_LIFT,  2, HM_LIFT, DR, BV, GH, OH, Q3, LH, T0, X_CRASH},
        {S_LIFT,  1, HM_LIFT, DR, BV, GH, OH, Q3, L0, TL, 0},
        {S_TUNE,  2, HM_HOME, DB, BP, GA, OL, Q0, LN, T0, 0},
        {S_OUT,   1, HM_HOME, DB, BP, GA, OL, Q0, L0, T0, 0},
        {S_OUT,   1, HM_HOME, D0, BL, GA, OL, Q0, L0, T0, 0},
    }},
    {"half speed, sequencer", 2, {
        {S_START, 1, HM_HOME, D0, B0, G0, OL, Q1, L0, T0, 0},
        {S_START, 1, HM_HOME, DH, BL, G0, OL, Q1, L0, T0, 0},
        {S_ROAD,  1, HM_HOME, DB, BP, G0, OL, Q2, L0, T0, 0},
        {S_TUNE,  2, HM_TWO,  DB, BP, G0, OL, Q2, L0, TN, 0},
        {S_ROAD,  1, HM_HOME, DB, BP, GA, O0, Q2, L0, T0, 0},
        {S_TUNE,  2, HM_TWO,  DB, BP, GA, O0, Q1, LL, T0, 0},
        {S_ROAD,  1, HM_MOVE, DK, BL, GA, OH, Q0, L0, T0, X_PREP},
        {S_LIFT,  2, HM_LIFT, DR, BV, GH, OH, Q3, LH, T0, X_CRASH},
        {S_ROAD,  1, HM_HOME, DB, BP, GB, OL, Q3, LD, T0, 0},
        {S_OPEN,  2, HM_HOME, D0, BL, GB, OH, Q0, L0, TN, 0},
        {S_TUNE,  2, HM_TWO,  DB, BV, GA, OL, Q0, LL, T0, 0},
        {S_ROAD,  1, HM_HOME, DK, BL, G0, OH, Q2, L0, T0, X_PREP},
        {S_LIFT,  2, HM_LIFT, DR, BV, GH, OH, Q3, LN, TN, X_CRASH},
        {S_TUNE,  2, HM_TWO,  DB, BP, GA, OL, Q2, LN, T0, 0},
        {S_OUT,   1, HM_HOME, DB, BP, G0, OL, Q1, L0, T0, 0},
        {S_OUT,   1, HM_HOME, D0, BL, G0, OL, Q1, L0, T0, 0},
    }},
    {"no beat, guitars", 0, {
        {S_START, 1, HM_HOME, D0, B0, GA, O0, Q0, L0, T0, 0},
        {S_ROAD,  1, HM_HOME, D0, BL, GA, OL, Q0, L0, T0, 0},
        {S_TUNE,  2, HM_HOME, D0, BL, GA, OL, Q0, LL, T0, 0},
        {S_ROAD,  1, HM_MOVE, D0, BL, GB, OL, Q0, L0, T0, 0},
        {S_TUNE,  2, HM_TWO,  D0, BL, GB, O0, Q0, L0, TN, 0},
        {S_ROAD,  1, HM_HOME, D0, B0, GA, OH, Q1, LD, T0, 0},
        {S_LIFT,  2, HM_LIFT, D0, BV, GH, OH, Q2, LH, T0, 0},
        {S_TUNE,  2, HM_TWO,  D0, BL, GA, OL, Q2, LN, T0, 0},
        {S_OPEN,  2, HM_HOME, D0, B0, GB, OH, Q0, LD, T0, 0},
        {S_TUNE,  2, HM_TWO,  D0, BL, GA, OL, Q0, LN, TN, 0},
        {S_LIFT,  2, HM_LIFT, D0, BV, GH, OH, Q2, LH, T0, 0},
        {S_LIFT,  1, HM_LIFT, D0, BV, GH, OH, Q2, L0, TL, 0},
        {S_TUNE,  2, HM_HOME, D0, BL, GA, OL, Q0, LN, T0, 0},
        {S_OUT,   1, HM_HOME, D0, BL, GA, OL, Q0, L0, T0, 0},
        {S_OUT,   1, HM_HOME, D0, B0, GA, O0, Q0, L0, T0, 0},
    }},
    {"no beat, sequencer", 2, {
        {S_START, 1, HM_HOME, D0, B0, G0, O0, Q1, L0, T0, 0},
        {S_ROAD,  1, HM_HOME, D0, BL, G0, OL, Q1, L0, T0, 0},
        {S_TUNE,  2, HM_TWO,  D0, BL, G0, OL, Q2, L0, TN, 0},
        {S_ROAD,  2, HM_TWO,  D0, BL, GA, OL, Q2, L0, T0, 0},
        {S_TUNE,  2, HM_HOME, D0, BL, GA, O0, Q2, LL, T0, 0},
        {S_ROAD,  1, HM_MOVE, D0, BL, G0, OH, Q3, L0, T0, 0},
        {S_LIFT,  2, HM_LIFT, D0, BV, GH, OH, Q3, L0, TL, 0},
        {S_ROAD,  2, HM_TWO,  D0, BL, GB, OH, Q0, LD, T0, 0},
        {S_TUNE,  2, HM_TWO,  D0, BL, GB, OL, Q1, L0, TN, 0},
        {S_ROAD,  1, HM_HOME, D0, BL, GA, OH, Q2, L0, T0, 0},
        {S_LIFT,  2, HM_LIFT, D0, BV, GH, OH, Q3, LH, T0, 0},
        {S_LIFT,  1, HM_LIFT, D0, BV, GH, OH, Q3, LN, TN, 0},
        {S_TUNE,  2, HM_TWO,  D0, BL, G0, OL, Q2, L0, TN, 0},
        {S_OUT,   1, HM_HOME, D0, BL, G0, OL, Q1, L0, T0, 0},
        {S_OUT,   1, HM_HOME, D0, B0, G0, O0, Q1, L0, T0, 0},
    }},
};
