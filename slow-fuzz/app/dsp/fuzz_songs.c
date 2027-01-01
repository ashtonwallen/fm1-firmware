/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * SLOW FUZZ: ashtonwallen, 2026 */
/* The written music (included by fuzz.c): the figures the guitars play, the beats and fills, the songs, and the plans
 * a song is arranged by. Everything here is written by hand; fuzz_band.c only chooses, places and repeats. The tests
 * read every line of it (fuzz_test songs): each bar adds up, each note fits its chord.
 *
 * A bar is sixteen steps, or twelve in 6/8. Tunes and bass lines: "note:length" in steps, "x4" after it: four times,
 * "-" a rest, "=" the last note held on, "|" a bar line. Figures: a character a step, going round.
 *   clean     0..5 a string (low to high), A the top two together, B the next pair down, x all, softly strummed
 *   wall      D all six down, d the same softly, u the top four up, "." let ring
 *   beats     X loud, x plain, o soft; the cymbal line: x shut hat, O open */

/* ------------------------------------------------------------ figures --- */
enum { A_ROLL, A_FALL, A_THREES, A_BELL, A_HIGH, A_SLOW, A_RING, A_STRUM, A_JANGLE, A_WIDE, A_PAIRS,
       A6_ROLL, A6_SLOW, A6_BELL, A6_FALL, A_N };
static const char *const ARP[A_N] = {
    "0.2.3.4.5.4.3.2.",                                     /* A_ROLL: up the shape and down */
    "0.5.4.3.5.4.3.2.",                                     /* A_FALL: down from the top */
    "1..3..4.1..3..5.",                                     /* A_THREES: three, three and two */
    "0...4.5...3.4...",                                     /* A_BELL */
    "3.4.5.4.3.4.5.4.",                                     /* A_HIGH: the top strings rocking */
    "0...3...4...5...",                                     /* A_SLOW */
    "x.......4.5.3...",                                     /* A_RING: a soft chord, then a few notes out of it */
    "x.....x.x...x...",                                     /* A_STRUM */
    "x.3.4.5.x.4.5.3.",                                     /* A_JANGLE */
    "0..4..5.3..4..5.0..4..5.3..5..4.",                     /* A_WIDE: two bars */
    "B..A..B...A.....",                                     /* A_PAIRS */
    "0.3.4.5.4.3.",                                         /* A6_ROLL: 6/8 */
    "0..3..4..5..",                                         /* A6_SLOW */
    "0...4.5...3.",                                         /* A6_BELL */
    "0.5.4.3.4.5.",                                         /* A6_FALL */
};
enum { W_PULSE, W_SWAY, W_PUSH, W_RUN, W_LONG, W_TWO, W_ROCK, W6_PULSE, W6_SWAY, W6_LONG, W_N_ };
static const char *const STRUM[W_N_] = {
    "D.d.D.d.D.d.D.d.",                                     /* W_PULSE: eighths, down all the way */
    "D...d.u.D...d.u.",                                     /* W_SWAY */
    "D..d..u.D..d..u.",                                     /* W_PUSH */
    "DuduDuduDuduDudu",                                     /* W_RUN: sixteenths */
    "D...............",                                     /* W_LONG */
    "D.......d.......",                                     /* W_TWO */
    "D...D.u.d.u.D...",                                     /* W_ROCK */
    "D.d.d.D.d.d.",                                         /* W6_PULSE: 6/8 */
    "D...d.D...d.",                                         /* W6_SWAY */
    "D...........",                                         /* W6_LONG */
};
/* the beats: kick, snare, cymbals, toms (or 0); one bar or two */
typedef struct {
    const char *k, *s, *h, *t;
} beat_t;
enum { BT_HEAVY, BT_LAZY, BT_HALF, BT_DRIVE, BT_BAGGY, BT_TOMS, BT_BOX, BT_SPARE, BT6_SLOW, BT6_ROLL, BT_N };
static const beat_t BEAT[BT_N] = {
    {"X.......x.X.....X.....x.x.......", "....X.......X.......X.......X...", "X.x.X.x.X.x.X.x.", 0},   /* BT_HEAVY */
    {"X.....x.x.......X.....x...x.....", "....X.......X.......X.......X..o", "X.x.x.x.X.x.x.x.", 0},   /* BT_LAZY */
    {"X.........x.....X.....x...x.....", "........X...............X.......", "X...x...X...x...", 0},   /* BT_HALF */
    {"X...x...x.x.....X...x...x...x...", "....X.......X.......X.......X...", "X.x.X.x.X.x.X.x.", 0},   /* BT_DRIVE */
    {"X..x......x.....X..x..x...x.....", "....X..o.o..X.......X..o.o..X..o", "X.xxX.xxX.xxX.xx", 0},   /* BT_BAGGY */
    {"X.......X.......X.......X...x...", "............X...............X...", 0,                          /* BT_TOMS */
     "F..F..T.F..F..T.F..F..T.F.F.T.T."},
    {"X.....x.x.......", "....X.......X...", "x.x.x.x.x.x.x.xx", 0},                                   /* BT_BOX */
    {"X...............X.........x.....", "....x.......x.......x.......x...", "x...x...x...x...", 0},   /* BT_SPARE */
    {"X.........x.X...........", "......X...........X.....", "X.x.x.X.x.x.", 0},                       /* BT6_SLOW */
    {"X...x.....x.X...x.......", "......X...........X....o", "X.x.x.X.x.x.", 0},                       /* BT6_ROLL */
};
/* fills, for the bar before something new: "-" the beat goes on; S snare, s soft, T and F the toms, K kick */
#define NFILL 5
static const char *const FILL[NFILL] = {
    "--------S.s.T.F.", "------------SsTF", "--------S..S..F.", "----S...S.S.TTFF", "------------S.S.",
};
static const char *const FILL6[3] = {"------S.T.F.", "--------S.F.", "------S.s.S."};

/* -------------------------------------------------------------- songs --- */
/* a chord: what follows its letter, its root and the bass's note (the same unless the bass moves by itself), its scale
 * (i major, l Lydian, m Mixolydian, d Dorian, a minor, n melodic minor), the guitars' shape low to high */
#define NCH 6
typedef struct {
    const char *suf, *root, *bass;
    char mode;
    const char *gtr;
} schord_t;
/* a song: its harmony as eight bars of chords, a chord a bar, for the verse (and the hook), the chorus, the outro and
 * the break; the tunes: the verse's and the chorus's, two for the outro, the hook; the bass's own lines for the verse,
 * the chorus and the outro; which figures, strums and beats it has */
enum { H_VERSE, H_CHORUS, H_OUTRO, H_BREAK };
enum { T_VERSE, T_CHORUS, T_OUT, T_OUT2, T_HOOK, T_N };
typedef struct {
    const char *name;
    uint8_t key, minor, six;
    schord_t ch[NCH];
    const char *harm[4];
    const char *tune[T_N];
    const char *bass[3];
    uint8_t aa, ab, wm, wf, bv, bc;
} song_t;
static const song_t SONGS[] = {
    {"Every Window Open", 4, 0, 0,
     {{"add9", "e", "e", 'i', "e2 b2 f#3 g#3 b3 e4"},
      {"maj9", "a", "a", 'l', "a2 e3 g#3 b3 c#4 e4"},
      {"m7", "c#", "c#", 'a', "g#2 c#3 g#3 b3 e4 g#4"},
      {"sus4", "b", "b", 'm', "f#2 b2 f#3 b3 e4 f#4"}},
     {"00110011", "11002233", "11332200", "22221133"},
     {"g#4:4 b4:8 a4:4|g#4:12 -:4|e4:4 a4:8 g#4:4|e4:12 -:4|g#4:4 b4:8 c#5:4|b4:12 -:4|a4:4 c#5:8 b4:4|e4:12 -:4",
      "c#5:16|b4:8 a4:8|b4:16|=:8 g#4:8|e5:16|d#5:8 b4:8|c#5:12 b4:4|b4:16",
      "e5:16|=:8 c#5:8|f#5:16|=:8 e5:4 f#5:4|g#5:16|=:8 f#5:4 e5:4|b4:16|=:16",
      "c#6:16|=:8 b5:8|b5:16|=:8 f#5:8|e5:4 g#5:12|b5:8 g#5:8|g#5:12 f#5:4|e5:16",
      "b5:4 g#5:4 f#5:4 e5:4|b4:16|c#5:4 e5:4 b4:8|=:16|b5:4 g#5:4 f#5:4 e5:4|g#5:16|e5:4 c#5:4 b4:8|=:16"},
     {"e2:6 e2:2 b2:4 g#2:4|e2:6 f#2:2 g#2:4 b2:4|a2:6 a2:2 e2:4 c#2:4|a1:6 b1:2 c#2:4 d#2:4",
      "a1:2x6 b1:2 c#2:2|a1:2x6 e2:2 d#2:2|e2:2x6 f#2:2 g#2:2|e2:2x4 b1:2x2 e2:2 d#2:2|c#2:2x6 b1:2 c#2:2|"
      "c#2:2x6 g#2:2 e2:2|b1:2x6 c#2:2 e2:2|b1:2x4 f#2:2x2 e2:2 b1:2",
      "a1:4 a1:2x2 e2:4 g#2:4|a2:6 g#2:2 e2:4 c#2:4|b1:4 b1:2x2 f#2:4 a2:4|b2:6 a2:2 f#2:4 e2:4|"
      "c#2:4 c#2:2x2 g#2:4 b2:4|c#3:6 b2:2 g#2:4 f#2:4|e2:4 e2:2x2 b2:4 g#2:4|e2:6 f#2:2 g#2:4 e2:4"},
     A_ROLL, A_RING, W_SWAY, W_PULSE, BT_LAZY, BT_HEAVY},

    {"Softer Than Wool", 9, 0, 0,
     {{"add9", "a", "a", 'm', "a2 e3 a3 b3 c#4 e4"},
      {"6", "g", "g", 'l', "g2 b2 d3 g3 b3 e4"},
      {"maj9", "d", "d", 'i', "a2 d3 f#3 a3 c#4 e4"},
      {"m7", "f#", "f#", 'a', "f#2 c#3 e3 a3 c#4 e4"},
      {"m7", "b", "b", 'd', "f#2 b2 f#3 a3 d4 e4"}},
     {"00112200", "22003311", "33112200", "44442222"},
     {"e4:4 a4:4 b4:8|c#5:8 a4:4 -:4|b4:4 d5:8 b4:4|g4:12 -:4|f#4:4 a4:8 c#5:4|b4:4 a4:8 -:4|c#5:4 b4:4 a4:8|a4:12 -:4",
      "a4:4 d5:12|c#5:8 a4:8|e5:12 c#5:4|b4:16|c#5:4 a4:12|b4:4 a4:4 e4:8|d5:12 b4:4|b4:16",
      "c#5:4 e5:12|a5:12 e5:4|b5:12 a5:4|g5:16|f#5:4 a5:12|d6:8 c#6:4 a5:4|b5:12 a5:4|e5:16",
      "e5:12 f#5:4|a5:16|b5:4 d6:12|b5:16|a5:12 b5:4|c#6:8 a5:8|c#6:4 b5:4 a5:8|a5:16",
      "e5:2 c#5:2 b4:4 a4:8|-:8 b4:4 c#5:4|d5:2 b4:2 a4:4 g4:8|=:16|a4:2 d5:2 e5:4 f#5:8|-:8 e5:4 d5:4|c#5:4 b4:4 a4:8|=:16"},
     {"a1:6 a1:2 e2:4 g2:4|a2:6 e2:2 c#2:4 b1:4|g1:6 g1:2 d2:4 e2:4|g2:6 d2:2 b1:4 c#2:4|d2:6 d2:2 a2:4 f#2:4|"
      "d2:6 e2:2 f#2:4 e2:4|a2:6 e2:2 c#2:4 e2:4|a1:8 b1:4 c#2:4",
      "d2:2x6 e2:2 f#2:2|d2:2x4 a1:2x2 b1:2 c#2:2|a1:2x6 b1:2 c#2:2|a1:2x4 e2:2x2 c#2:2 a1:2|f#1:2x6 a1:2 c#2:2|"
      "f#1:2x4 c#2:2x2 b1:2 a1:2|g1:2x6 a1:2 b1:2|g1:2x4 d2:2x2 b1:2 c#2:2",
      "f#1:4 f#1:2x2 c#2:4 e2:4|f#2:6 e2:2 c#2:4 a1:4|g1:4 g1:2x2 d2:4 e2:4|g2:6 e2:2 d2:4 b1:4|d2:4 d2:2x2 a2:4 b2:4|"
      "a2:6 f#2:2 e2:4 d2:4|a1:4 a1:2x2 e2:4 a2:4|c#3:6 b2:2 a2:4 e2:4"},
     A_THREES, A_STRUM, W_PUSH, W_PULSE, BT_LAZY, BT_HEAVY},

    {"Two Coats", 2, 0, 0,
     {{"add9", "d", "d", 'i', "a2 d3 a3 d4 e4 f#4"},
      {"maj7", "g", "g", 'l', "g2 d3 g3 b3 d4 f#4"},
      {"m7", "b", "b", 'a', "f#2 b2 f#3 a3 d4 f#4"},
      {"7sus4", "a", "a", 'm', "a2 e3 g3 d4 e4 a4"},
      {"m9", "e", "e", 'd', "e2 b2 e3 g3 d4 f#4"}},
     {"00110011", "22110033", "44110033", "22224433"},
     {"f#4:6 e4:2 d4:8|-:4 a4:4 b4:4 a4:4|f#4:8 d4:8|=:12 -:4|f#4:6 e4:2 d4:8|-:4 a4:4 d5:4 c#5:4|b4:8 a4:4 g4:4|f#4:12 -:4",
      "d5:12 c#5:4|b4:4 a4:4 f#4:8|b4:12 a4:4|g4:16|a4:12 f#4:4|a4:4 b4:4 d5:8|e5:12 d5:4|e5:16",
      "g5:16|=:4 f#5:4 e5:8|d5:16|=:4 b4:4 d5:8|f#5:16|=:4 e5:4 d5:8|e5:16|=:16",
      "b5:16|=:4 a5:4 g5:8|g5:4 b5:12|d6:8 b5:8|a5:16|=:4 f#5:4 a5:8|a5:12 g5:4|e5:16",
      "a5:4 f#5:4 e5:8|d5:16|b5:4 f#5:4 d5:8|=:16|a5:4 f#5:4 e5:8|f#5:16|d5:4 a4:4 b4:8|=:16"},
     {"d2:12 a1:4|d2:8 f#2:4 a2:4|g2:12 d2:4|g1:8 b1:4 c#2:4",
      "b1:4x2 f#2:4 a2:4|b1:4x2 a1:4 f#1:4|g1:4x2 d2:4 f#2:4|g1:4x2 b1:4 c#2:4|d2:4x2 a2:4 f#2:4|d2:4x2 c#2:4 b1:4|"
      "a1:4x2 e2:4 g2:4|a1:4x2 b1:4 a1:4",
      "e2:8 g2:4 b2:4|b2:4 a2:4 g2:4 e2:4|g2:8 b2:4 d3:4|d3:4 b2:4 a2:4 g2:4|f#2:8 a2:4 d3:4|a2:4 f#2:4 e2:4 d2:4|"
      "e2:8 g2:4 a2:4|a1:4 b1:4 c#2:4 d2:4"},
     A_SLOW, A_BELL, W_TWO, W_SWAY, BT_SPARE, BT_LAZY},

    {"Your Old Jumper", 7, 0, 0,
     {{"add9", "g", "g", 'i', "g2 b2 d3 a3 d4 g4"},
      {"m7", "e", "e", 'a', "e2 b2 e3 g3 d4 g4"},
      {"maj7", "c", "c", 'l', "g2 c3 e3 g3 b3 e4"},
      {"sus4", "d", "d", 'm', "a2 d3 a3 d4 g4 a4"},
      {"m7", "a", "a", 'd', "a2 e3 g3 c4 e4 g4"}},
     {"01220123", "20312033", "11220033", "44442233"},
     {"d5:4 b4:4 g4:8|-:4 g4:4 a4:4 b4:4|b4:4 g4:4 e4:8|=:12 -:4|d5:4 b4:4 g4:8|-:4 g4:4 b4:4 d5:4|e5:8 d5:4 b4:4|a4:12 -:4",
      "e5:8 d5:8|b4:12 a4:4|a4:8 g4:4 a4:4|b4:16|e5:8 d5:8|b4:12 d5:4|d5:12 a4:4|a4:16",
      "b5:8 g5:8|e5:16|g5:8 e5:8|c5:4 d5:4 e5:8|d5:8 g5:8|b5:12 a5:4|a5:16|g5:8 a5:8",
      "e5:4 g5:4 b5:8|d6:12 b5:4|c6:8 b5:8|g5:16|b5:4 a5:4 g5:8|d5:16|a5:4 d6:12|a5:16",
      "g5:2 a5:2 b5:4 d5:8|g5:2 a5:2 b5:4 g5:8|e5:4 g5:4 b4:8|=:16|g5:2 a5:2 b5:4 d5:8|g5:2 a5:2 b5:4 d6:8|c6:4 b5:4 g5:8|a5:16"},
     {"g1:2x4 b1:2x2 d2:2x2|e2:2x4 d2:2x2 b1:2x2|c2:2x4 e2:2x2 g2:2x2|c2:2x4 b1:2x2 a1:2x2|g1:2x4 b1:2x2 d2:2x2|"
      "e2:2x4 g2:2x2 e2:2x2|c2:2x4 e2:2x2 g2:2x2|d2:2x4 c2:2x2 a1:2x2",
      "c2:2x6 b1:2 a1:2|g1:2x6 a1:2 b1:2|d2:2x6 e2:2 f#2:2|e2:2x6 d2:2 b1:2|c2:2x6 b1:2 a1:2|g1:2x6 b1:2 c2:2|d2:2x8|"
      "d2:2x4 a2:2x2 g2:2 d2:2",
      "e2:2x4 g2:2x2 b2:2x2|e2:2x4 b1:2x2 d2:2x2|c2:2x4 e2:2x2 g2:2x2|c2:2x4 g2:2x2 e2:2x2|g1:2x4 d2:2x2 g2:2x2|"
      "b1:2x4 d2:2x2 g2:2x2|d2:2x4 a2:2x2 g2:2x2|d2:2x4 e2:2x2 f#2:2x2"},
     A_JANGLE, A_ROLL, W_ROCK, W_PULSE, BT_DRIVE, BT_DRIVE},

    {"Lean In", 11, 1, 0,
     {{"m7", "b", "b", 'a', "f#2 b2 f#3 a3 d4 f#4"},
      {"maj7", "g", "g", 'l', "g2 d3 f#3 b3 d4 f#4"},
      {"add9", "d", "d", 'i', "a2 d3 a3 d4 e4 f#4"},
      {"sus2", "a", "a", 'm', "a2 e3 a3 b3 e4 a4"},
      {"m7", "e", "e", 'd', "e2 b2 e3 g3 d4 e4"}},
     {"00004411", "11223300", "00112233", "44441111"},
     {"f#4:4 b4:8 a4:4|f#4:16|-:4 f#4:4 a4:4 b4:4|d5:8 b4:8|b4:4 a4:4 g4:8|e4:12 -:4|-:4 f#4:4 g4:4 a4:4|b4:12 -:4",
      "d5:16|b4:8 a4:8|a4:16|=:8 f#4:4 a4:4|e5:16|c#5:8 b4:8|d5:12 c#5:4|b4:16",
      "f#5:12 e5:4|d5:16|f#5:12 g5:4|b5:16|a5:12 f#5:4|e5:8 f#5:8|e5:12 c#5:4|b4:16",
      "b5:12 c#6:4|d6:16|b5:12 a5:4|f#5:16|a5:4 d6:12|c#6:8 a5:8|b5:12 a5:4|e5:16",
      "f#5:6 e5:2 d5:4 b4:4|=:16|f#5:6 e5:2 d5:4 a4:4|b4:16|g5:6 f#5:2 e5:4 b4:4|=:16|d5:4 b4:4 a4:4 g4:4|f#4:16"},
     {"b1:6 b1:2 d2:4 f#2:4|a2:6 f#2:2 d2:4 a1:4|b1:6 b1:2 d2:4 f#2:4|b2:6 a2:2 f#2:4 d2:4|e2:6 e2:2 g2:4 b2:4|"
      "e2:6 b1:2 d2:4 f#2:4|g2:6 g2:2 d2:4 b1:4|g1:6 a1:2 b1:4 c#2:4",
      "g1:2x8|g1:2x4 b1:2x2 c#2:2x2|d2:2x8|d2:2x4 f#2:2x2 e2:2x2|a1:2x8|a1:2x4 b1:2x2 e2:2x2|b1:2x8|b1:2x4 d2:2x2 a1:2x2",
      "b1:2x4 f#2:2x2 a2:2x2|b2:2x4 a2:2x2 f#2:2x2|g1:2x4 d2:2x2 f#2:2x2|g2:2x4 f#2:2x2 d2:2x2|d2:2x4 a2:2x2 d3:2x2|"
      "d3:2x4 a2:2x2 f#2:2x2|a1:2x4 e2:2x2 a2:2x2|a2:2x4 e2:2x2 a1:2x2"},
     A_WIDE, A_RING, W_TWO, W_PULSE, BT_TOMS, BT_HEAVY},

    {"Almost Said It", 0, 0, 0,
     {{"maj7", "c", "c", 'i', "g2 c3 e3 g3 b3 e4"},
      {"m7", "e", "e", 'a', "e2 b2 e3 g3 d4 e4"},
      {"maj9", "f", "f", 'l', "f2 c3 f3 a3 e4 g4"},
      {"m6", "f", "f", 'n', "f2 c3 f3 ab3 d4 g4"},
      {"6", "g", "g", 'm', "g2 d3 g3 b3 e4 g4"},
      {"m7", "a", "a", 'a', "a2 e3 g3 c4 e4 g4"}},
     {"00112233", "22005544", "22330000", "55552244"},
     {"e4:4 g4:8 b4:4|b4:12 -:4|g4:4 b4:8 d5:4|b4:12 -:4|a4:4 c5:8 b4:4|a4:12 -:4|ab4:4 c5:8 d5:4|c5:12 -:4",
      "c5:12 a4:4|g4:16|e5:12 d5:4|b4:4 g4:12|c5:12 b4:4|a4:8 e4:8|d5:12 b4:4|d5:16",
      "a5:16|=:8 g5:4 e5:4|ab5:16|=:8 g5:4 f5:4|g5:16|=:8 e5:4 d5:4|e5:16|=:16",
      "c6:12 b5:4|a5:16|c6:12 d6:4|ab5:16|b5:12 g5:4|e5:16|g5:4 e5:4 d5:8|e5:16",
      "g5:4 e5:4 b4:8|=:16|g5:4 e5:4 d5:8|b4:16|a5:4 e5:4 c5:8|=:16|ab5:4 f5:4 d5:8|c5:16"},
     {"c2:12 g1:4|c2:8 d2:4 e2:4|e2:12 b1:4|e2:8 g2:4 e2:4|f2:12 c2:4|f2:8 a2:4 g2:4|f2:12 c2:4|ab1:12 g1:4",
      "f1:4x2 c2:4 a1:4|f1:4x2 g1:4 a1:4|c2:4x2 g2:4 e2:4|c2:4x2 b1:4 g1:4|a1:4x2 e2:4 c2:4|a1:4x2 b1:4 a1:4|"
      "g1:4x2 d2:4 b1:4|g1:4x2 a1:4 g1:4",
      "f2:8 a2:4 c3:4|e3:4 c3:4 a2:4 g2:4|f2:8 ab2:4 c3:4|d3:4 c3:4 ab2:4 f2:4|e2:8 g2:4 b2:4|c3:4 b2:4 g2:4 e2:4|"
      "c2:8 g2:4 e2:4|c2:8 d2:4 e2:4"},
     A_BELL, A_SLOW, W_TWO, W_SWAY, BT_SPARE, BT_LAZY},

    {"Long Hair Days", 6, 1, 0,
     {{"m7", "f#", "f#", 'a', "f#2 c#3 f#3 a3 e4 f#4"},
      {"maj7", "d", "d", 'l', "a2 d3 f#3 a3 c#4 f#4"},
      {"add9", "a", "a", 'i', "a2 e3 a3 b3 c#4 e4"},
      {"sus4", "e", "e", 'm', "e2 b2 e3 a3 b3 e4"},
      {"m7", "b", "b", 'd', "f#2 b2 d3 a3 d4 f#4"}},
     {"00001133", "11220033", "01230123", "44441133"},
     {"c#5:6 a4:2 b4:8|a4:4 f#4:12|-:4 c#5:6 a4:2 b4:4|c#5:12 -:4|d5:6 c#5:2 a4:8|f#4:12 -:4|e4:4 a4:4 b4:8|b4:12 -:4",
      "f#4:4 a4:4 d5:8|c#5:8 a4:8|c#5:4 b4:4 a4:8|e5:16|c#5:4 b4:4 a4:8|f#4:16|b4:12 a4:4|b4:16",
      "c#6:8 a5:8|f#5:16|e5:4 a5:12|b5:16|c#6:8 a5:8|d6:12 c#6:4|c#6:4 b5:4 a5:8|b5:16",
      "f#5:12 a5:4|a5:4 f#5:4 d5:8|e5:12 c#5:4|b4:16|f#5:12 a5:4|f#5:4 a5:4 d6:8|e6:12 c#6:4|b5:16",
      "c#6:2 b5:2 a5:4 f#5:8|=:8 a5:4 b5:4|c#6:2 b5:2 a5:4 e5:8|f#5:16|c#6:2 b5:2 a5:4 f#5:8|=:8 e5:4 d5:4|e5:4 a5:4 b5:8|=:16"},
     {"f#2:2x4 a2:2x2 b2:2x2|c#3:2x4 b2:2x2 a2:2x2|f#2:2x4 a2:2x2 b2:2x2|a2:2x4 f#2:2x2 e2:2x2|d2:2x4 f#2:2x2 a2:2x2|"
      "d2:2x4 c#2:2x2 d2:2x2|e2:2x4 b2:2x2 a2:2x2|e2:2x4 b1:2x2 e2:2x2",
      "d2:2x6 e2:2 d2:2|d2:2x4 c#2:2x2 b1:2x2|a1:2x6 b1:2 c#2:2|a1:2x4 e2:2x2 c#2:2x2|f#1:2x6 a1:2 c#2:2|"
      "f#1:2x4 c#2:2x2 a1:2x2|e1:2x6 a1:2 b1:2|e2:2x4 b1:2x2 e2:2x2",
      "f#1:2x4 c#2:2x2 f#2:2x2|d2:2x4 a2:2x2 f#2:2x2|a1:2x4 e2:2x2 a2:2x2|e2:2x4 b2:2x2 a2:2x2"},
     A_HIGH, A_THREES, W_TWO, W_PULSE, BT_DRIVE, BT_DRIVE},

    {"Mouthful of Air", 4, 1, 0,
     {{"m9", "e", "e", 'a', "e2 b2 e3 g3 d4 f#4"},
      {"maj7", "c", "c", 'l', "g2 c3 e3 g3 b3 e4"},
      {"m9", "a", "a", 'd', "a2 e3 g3 b3 c4 e4"},
      {"6", "g", "g", 'i', "g2 d3 g3 b3 e4 g4"},
      {"sus2", "d", "d", 'm', "a2 d3 a3 d4 e4 a4"}},
     {"00001111", "11334400", "22113300", "22221144"},
     {"b4:12 a4:4|g4:8 f#4:8|e4:16|-:16|b4:12 a4:4|g4:8 e4:8|g4:16|-:16",
      "e5:12 d5:4|b4:8 g4:8|d5:12 b4:4|a4:4 b4:12|a4:12 g4:4|a4:8 d5:8|b4:12 a4:4|b4:16",
      "c6:12 b5:4|a5:8 e5:8|g5:12 f#5:4|e5:16|d5:4 g5:12|b5:8 a5:4 g5:4|f#5:12 g5:4|e5:16",
      "e5:4 a5:12|b5:8 c6:8|b5:12 g5:4|e5:16|d6:12 b5:4|g5:16|b5:12 a5:4|b5:16",
      "b5:4 f#5:4 g5:8|=:16|b5:4 f#5:4 e5:8|=:16|b5:4 f#5:4 g5:8|=:8 a5:4 b5:4|e5:16|=:16"},
     {"e1:6 e1:2 b1:4 d2:4|e2:12 d2:4|e1:6 e1:2 g1:4 b1:4|e2:12 d2:4|c2:6 c2:2 g2:4 e2:4|c2:12 b1:4|c2:6 c2:2 e2:4 g2:4|b2:8 g2:4 f#2:4",
      "c2:2x8|c2:2x4 b1:2x2 a1:2x2|g1:2x8|g1:2x4 b1:2x2 c2:2x2|d2:2x8|d2:2x4 a1:2x2 d2:2x2|e2:2x8|e2:2x4 d2:2x2 b1:2x2",
      "a1:4 a1:2x2 e2:4 g2:4|a2:6 g2:2 e2:4 b1:4|c2:4 c2:2x2 g2:4 b2:4|c3:6 b2:2 g2:4 e2:4|g1:4 g1:2x2 d2:4 g2:4|"
      "b2:6 a2:2 g2:4 d2:4|e2:4 e2:2x2 b2:4 d3:4|e3:6 d3:2 b2:4 g2:4"},
     A_RING, A_BELL, W_LONG, W_SWAY, BT_HALF, BT_HEAVY},

    {"Anyway, Stay", 2, 0, 1,
     {{"add9", "d", "d", 'i', "a2 d3 a3 d4 e4 f#4"},
      {"m7", "f#", "f#", 'a', "f#2 c#3 f#3 a3 e4 f#4"},
      {"maj7", "g", "g", 'l', "g2 d3 g3 b3 d4 f#4"},
      {"7sus4", "a", "a", 'm', "a2 e3 g3 d4 e4 a4"},
      {"m7", "b", "b", 'a', "f#2 b2 f#3 a3 d4 f#4"}},
     {"00112233", "22004433", "22330044", "44442233"},
     {"f#4:4 a4:2 d5:6|c#5:4 a4:8|a4:4 c#5:2 e5:6|c#5:8 -:4|b4:4 d5:2 b4:6|a4:4 g4:8|e4:4 g4:2 a4:6|a4:8 -:4",
      "b4:6 d5:6|d5:4 b4:2 a4:6|a4:6 f#4:6|a4:12|d5:6 c#5:6|b4:4 a4:2 f#4:6|e4:6 a4:6|a4:12",
      "d5:6 g5:6|f#5:4 d5:8|e5:6 a5:6|g5:4 e5:8|f#5:6 a5:6|d6:4 a5:8|b5:6 a5:6|f#5:12",
      "b5:12|a5:4 g5:2 f#5:6|a5:12|g5:4 e5:2 d5:6|f#5:12|e5:4 d5:2 a4:6|d5:12|=:12",
      "a5:2 f#5:2 e5:2 d5:6|=:12|a5:2 f#5:2 e5:2 c#5:6|=:12|b5:2 f#5:2 d5:2 b4:6|=:12|a4:2 d5:2 e5:2 g5:6|e5:12"},
     {"d2:6 a2:4 f#2:2|d2:6 c#2:6|f#2:6 c#3:4 a2:2|f#2:12|g2:6 d3:4 b2:2|g2:6 f#2:6|a1:6 e2:4 g2:2|a2:6 a1:4 c#2:2",
      "g1:4 g1:2 d2:4 b1:2|g1:4 g1:2 b1:4 c#2:2|d2:4 d2:2 a2:4 f#2:2|d2:4 d2:2 c#2:4 b1:2|b1:4 b1:2 f#2:4 d2:2|"
      "b1:4 b1:2 a1:4 b1:2|a1:4 a1:2 e2:4 g2:2|a1:4 a1:2 b1:4 a1:2",
      "g1:4 g1:2 d2:4 f#2:2|g2:6 f#2:4 d2:2|a1:4 a1:2 e2:4 g2:2|a2:6 g2:4 e2:2|d2:4 d2:2 a2:4 c#3:2|d3:6 a2:4 f#2:2|"
      "b1:4 b1:2 f#2:4 a2:2|b2:6 a2:4 f#2:2"},
     A6_ROLL, A6_BELL, W6_SWAY, W6_PULSE, BT6_SLOW, BT6_ROLL},

    {"Bleached Out", 9, 0, 0,
     {{"sus2", "a", "a", 'm', "a2 e3 a3 b3 e4 a4"},
      {"6", "g", "g", 'l', "g2 d3 g3 b3 e4 g4"},
      {"add9", "d", "d", 'i', "a2 d3 a3 d4 e4 f#4"},
      {"m7", "e", "e", 'd', "e2 b2 e3 g3 d4 e4"},
      {"m7", "f#", "f#", 'a', "f#2 c#3 f#3 a3 e4 f#4"}},
     {"00000012", "44221133", "00112200", "33331122"},
     {"c#5:2 e5:2 c#5:4 a4:8|-:16|c#5:2 e5:2 c#5:4 b4:8|-:8 a4:4 g4:4|a4:2 c#5:2 e5:8 c#5:4|b4:4 a4:12|g4:4 b4:4 d5:8|f#4:4 a4:12",
      "c#5:12 b4:4|a4:16|d5:12 c#5:4|a4:16|b4:12 a4:4|g4:8 b4:8|b4:12 g4:4|b4:16",
      "e5:2 g5:2 a5:12|=:8 g5:4 e5:4|d5:2 e5:2 g5:12|=:8 e5:4 d5:4|f#5:2 a5:2 d6:12|=:8 c#6:4 a5:4|b5:4 a5:12|=:16",
      "c#6:12 b5:4|a5:4 g5:4 e5:8|b5:12 a5:4|g5:4 e5:4 d5:8|a5:12 f#5:4|e5:4 d5:4 a4:8|c#5:4 e5:12|=:16",
      "a5:2 g5:2 e5:2 g5:2 a5:8|-:16|a5:2 g5:2 e5:2 d5:2 e5:8|-:16|a5:2 g5:2 e5:2 g5:2 a5:8|-:8 c#6:4 a5:4|b5:4 g5:4 d5:8|f#5:4 a5:12"},
     {"a1:4 -:2 a1:2 e2:2 g2:2 a2:2 g2:2|a1:4 -:2 a1:2 c#2:2 e2:2 d2:2 c#2:2|a1:4 -:2 a1:2 e2:2 g2:2 a2:2 g2:2|"
      "a1:4 -:2 a1:2 c#2:2 e2:2 d2:2 c#2:2|a1:4 -:2 a1:2 e2:2 g2:2 a2:2 g2:2|a1:4 -:2 a1:2 c#2:2 e2:2 d2:2 b1:2|"
      "g1:4 -:2 g1:2 d2:2 e2:2 g2:2 e2:2|d2:4 -:2 d2:2 a1:2 b1:2 c#2:2 b1:2",
      "f#1:4 -:2 f#1:2 c#2:2 e2:2 f#2:2 e2:2|f#1:4 -:2 f#1:2 a1:2 b1:2 c#2:2x2|d2:4 -:2 d2:2 a2:2 f#2:2 e2:2 f#2:2|"
      "d2:4 -:2 d2:2 c#2:2 b1:2 a1:2x2|g1:4 -:2 g1:2 d2:2 e2:2 g2:2 e2:2|g1:4 -:2 g1:2 b1:2 d2:2 e2:2 d2:2|"
      "e2:4 -:2 e2:2 b1:2 d2:2 e2:2 g2:2|e2:4 -:2 e2:2 d2:2 b1:2 g1:2x2",
      "a1:4 -:2 a1:2 e2:2 g2:2 a2:2 g2:2|a1:4 -:2 a1:2 c#2:2 e2:2 c#2:2 a1:2|g1:4 -:2 g1:2 d2:2 e2:2 g2:2 e2:2|"
      "g1:4 -:2 g1:2 b1:2 d2:2 b1:2 c#2:2|d2:4 -:2 d2:2 a2:2 b2:2 a2:2 f#2:2|d2:4 -:2 d2:2 f#2:2 e2:2 d2:2 b1:2|"
      "a1:4 -:2 a1:2 e2:2 g2:2 a2:2 g2:2|a1:4 -:2 a1:2 e2:2 c#2:2 b1:2 a1:2"},
     A_PAIRS, A_STRUM, W_ROCK, W_RUN, BT_BAGGY, BT_BAGGY},

    {"The Good Scissors", 4, 0, 0,
     {{"", "e", "e", 'i', "e2 b2 e3 g#3 b3 e4"},
      {"maj7", "e", "d#", 'i', "b2 e3 g#3 b3 d#4 g#4"},
      {"m7", "c#", "c#", 'a', "g#2 c#3 g#3 b3 e4 g#4"},
      {"maj7", "a", "a", 'l', "a2 e3 a3 c#4 e4 g#4"},
      {"m6", "a", "a", 'n', "a2 e3 a3 c4 e4 f#4"},
      {"7sus4", "b", "b", 'm', "f#2 b2 f#3 a3 e4 f#4"}},
     {"01230134", "34023405", "33440000", "22223355"},
     {"e4:4 g#4:4 b4:8|b4:4 a4:4 g#4:8|g#4:4 b4:4 e5:8|c#5:12 -:4|e4:4 g#4:4 b4:8|d#5:4 b4:4 g#4:8|a4:4 c#5:4 e5:8|c5:12 -:4",
      "c#5:8 e5:8|c5:8 a4:8|b4:12 a4:4|g#4:16|c#5:8 e5:8|c5:4 b4:4 a4:8|b4:8 g#4:8|f#4:16",
      "g#5:4 a5:12|e5:16|f#5:4 a5:12|c6:8 b5:4 a5:4|g#5:16|=:8 f#5:4 e5:4|b4:16|=:16",
      "c#6:12 b5:4|a5:8 c#6:8|c6:12 b5:4|a5:8 f#5:8|b5:16|=:8 g#5:8|e5:4 f#5:4 g#5:8|e5:16",
      "b5:4 g#5:4 e5:8|b5:4 g#5:4 d#5:8|b5:4 g#5:4 c#5:8|a5:4 e5:4 c#5:8|b5:4 g#5:4 e5:8|b5:4 g#5:4 d#5:8|a5:4 e5:4 c#5:8|a5:4 e5:4 c5:8"},
     {"e2:12 b1:4|d#2:12 b1:4|c#2:12 g#1:4|a1:12 b1:4|e2:12 b1:4|d#2:12 b1:4|a1:12 e2:4|a1:8 c2:4 d2:4",
      "a1:6 a1:2 e2:4 c#2:4|a1:6 a1:2 e2:4 c2:4|e2:6 e2:2 b2:4 g#2:4|c#2:6 c#2:2 g#2:4 e2:4|a1:6 a1:2 e2:4 c#2:4|"
      "a1:6 a1:2 c2:4 b1:4|e2:6 e2:2 g#2:4 e2:4|b1:6 b1:2 f#2:4 a1:4",
      "a1:8 e2:4 a2:4|c#3:8 b2:4 a2:4|a1:8 e2:4 a2:4|c3:8 b2:4 a2:4|g#2:8 b2:4 e3:4|b2:8 g#2:4 f#2:4|e2:8 b2:4 g#2:4|e2:8 f#2:4 g#2:4"},
     A_FALL, A_SLOW, W_TWO, W_SWAY, BT_BOX, BT_LAZY},

    {"Halfway Down the Pool", 1, 1, 0,
     {{"m9", "c#", "c#", 'a', "g#2 c#3 g#3 b3 d#4 e4"},
      {"maj7", "a", "a", 'l', "a2 e3 a3 c#4 e4 g#4"},
      {"m7", "f#", "f#", 'd', "f#2 c#3 f#3 a3 c#4 e4"},
      {"add9", "e", "e", 'i', "e2 b2 f#3 g#3 b3 e4"},
      {"sus4", "b", "b", 'm', "f#2 b2 f#3 b3 e4 f#4"}},
     {"00110022", "11334400", "00332211", "22221144"},
     {"g#4:12 e4:4|-:4 e4:4 f#4:4 g#4:4|e4:16|-:16|g#4:12 b4:4|-:4 b4:4 g#4:8|a4:12 f#4:4|f#4:12 -:4",
      "c#5:16|e5:8 c#5:8|b4:16|=:8 g#4:4 b4:4|f#4:4 b4:12|e5:8 c#5:4 b4:4|d#5:12 e5:4|c#5:16",
      "g#5:12 f#5:4|e5:16|g#5:12 b5:4|b5:8 g#5:8|a5:12 g#5:4|f#5:8 c#5:8|e5:12 f#5:4|e5:16",
      "e6:12 d#6:4|c#6:16|b5:12 g#5:4|e5:8 g#5:8|c#6:12 b5:4|a5:16|g#5:4 a5:4 c#6:8|e5:16",
      "e5:4 d#5:4 c#5:8|=:16|e5:4 d#5:4 c#5:4 a4:4|=:16|e5:4 d#5:4 c#5:8|=:8 e5:4 g#5:4|a5:4 g#5:4 f#5:8|=:16"},
     {"c#2:6 c#2:2 g#2:4 b2:4|c#3:8 b2:4 g#2:4|a1:6 a1:2 e2:4 g#2:4|a2:12 g#2:4|c#2:6 c#2:2 g#2:4 b2:4|c#3:8 b2:4 g#2:4|"
      "f#2:6 f#2:2 c#2:4 e2:4|f#1:8 a1:4 b1:4",
      "a1:2x8|a1:2x4 c#2:2x2 d#2:2x2|e2:2x8|e2:2x4 f#2:2x2 e2:2x2|b1:2x8|b1:2x4 f#2:2x2 b1:2x2|c#2:2x8|c#2:2x4 b1:2x2 g#1:2x2",
      "c#2:4 c#2:2x2 g#2:4 b2:4|c#3:6 b2:2 g#2:4 f#2:4|e2:4 e2:2x2 b2:4 e3:4|e3:6 b2:2 g#2:4 e2:4|f#2:4 f#2:2x2 c#3:4 e3:4|"
      "f#3:6 e3:2 c#3:4 a2:4|a1:4 a1:2x2 e2:4 a2:4|c#3:6 b2:2 a2:4 e2:4"},
     A_RING, A_THREES, W_LONG, W_PULSE, BT_HALF, BT_HEAVY},

    {"Pins in the Carpet", 11, 0, 0,
     {{"add9", "b", "b", 'i', "b2 f#3 b3 c#4 d#4 f#4"},
      {"maj7", "e", "e", 'l', "e2 b2 e3 g#3 b3 d#4"},
      {"m7", "g#", "g#", 'a', "g#2 d#3 g#3 b3 d#4 f#4"},
      {"sus4", "f#", "f#", 'm', "f#2 c#3 f#3 b3 c#4 f#4"},
      {"m7", "c#", "c#", 'd', "g#2 c#3 g#3 b3 e4 g#4"}},
     {"00112211", "10231033", "00110011", "44441133"},
     {"f#4:4 b4:4 d#5:4 c#5:4|b4:12 -:4|g#4:4 b4:4 d#5:4 c#5:4|b4:12 -:4|d#5:8 c#5:4 b4:4|g#4:12 -:4|b4:4 g#4:4 e4:8|g#4:12 -:4",
      "d#5:12 b4:4|c#5:4 d#5:12|b4:12 g#4:4|f#4:16|d#5:12 e5:4|d#5:4 c#5:4 b4:8|c#5:16|=:16",
      "f#5:16|=:4 d#5:4 f#5:8|g#5:16|=:4 f#5:4 e5:4 d#5:4|f#5:16|=:4 b5:12|g#5:16|=:16",
      "d#6:12 c#6:4|b5:16|b5:12 a#5:4|g#5:16|f#5:4 b5:12|d#6:8 b5:8|e6:12 d#6:4|b5:16",
      "d#6:2 b5:2 f#5:4 b5:8|-:8 c#6:4 b5:4|d#6:2 b5:2 g#5:4 b5:8|=:16|d#6:2 b5:2 f#5:4 b5:8|-:8 a#5:4 g#5:4|b5:4 f#5:4 e5:8|=:16"},
     {"b1:2x4 d#2:2x2 f#2:2x2|b1:2x4 f#2:2x2 d#2:2x2|e2:2x4 g#2:2x2 b2:2x2|e2:2x4 f#2:2x2 g#2:2x2|g#2:2x4 d#2:2x2 f#2:2x2|"
      "g#2:2x4 f#2:2x2 d#2:2x2|e2:2x4 g#2:2x2 b2:2x2|e2:2x4 d#2:2x2 c#2:2x2",
      "e2:2x6 d#2:2 c#2:2|b1:2x6 c#2:2 d#2:2|g#1:2x6 b1:2 d#2:2|f#1:2x6 c#2:2x2|e2:2x6 d#2:2 c#2:2|b1:2x6 d#2:2 e2:2|"
      "f#2:2x8|f#1:2x4 c#2:2x2 f#2:2x2",
      "b1:2x4 f#2:2x2 b2:2x2|d#3:2x4 b2:2x2 f#2:2x2|e2:2x4 b2:2x2 d#3:2x2|e3:2x4 d#3:2x2 b2:2x2"},
     A_ROLL, A_PAIRS, W_PUSH, W_PULSE, BT_DRIVE, BT_HEAVY},

    {"Nothing Rhymes", 2, 1, 0,
     {{"m9", "d", "d", 'a', "a2 d3 f3 a3 e4 f4"},
      {"maj7", "bb", "bb", 'l', "f2 bb2 f3 a3 d4 f4"},
      {"add9", "f", "f", 'i', "f2 c3 f3 a3 c4 g4"},
      {"6", "c", "c", 'm', "g2 c3 e3 a3 c4 g4"},
      {"m7", "g", "g", 'd', "g2 d3 f3 bb3 d4 g4"}},
     {"00001100", "11223300", "00441133", "44441111"},
     {"a4:4 f4:2 e4:2 f4:8|-:16|a4:4 f4:2 e4:2 d4:8|-:16|d5:4 c5:2 bb4:2 a4:8|f4:12 -:4|e4:4 f4:4 a4:8|a4:12 -:4",
      "d5:12 c5:4|a4:8 f4:8|c5:12 a4:4|g4:4 a4:12|g4:12 a4:4|c5:8 e5:8|d5:12 c5:4|a4:16",
      "a5:12 g5:4|f5:4 e5:4 d5:8|bb5:12 a5:4|g5:16|f5:4 d5:4 f5:8|a5:16|g5:12 e5:4|c5:4 d5:4 e5:8",
      "f5:12 e5:4|d5:16|d5:4 g5:12|f5:4 d5:4 bb4:8|d5:4 f5:4 a5:8|d6:16|c6:12 a5:4|g5:16",
      "d5:2 e5:2 f5:4 a5:8|=:16|d5:2 e5:2 f5:4 e5:8|=:16|d5:2 f5:2 a5:4 f5:8|d5:16|e5:4 f5:4 d5:8|=:16"},
     {"d3:2x2 a2:2x2 f2:2x2 a2:2x2|d3:2x2 a2:2x2 e3:2x2 d3:2x2|d3:2x2 a2:2x2 f2:2x2 a2:2x2|d3:2x2 c3:2x2 a2:2x2 c3:2x2|"
      "bb2:2x2 f2:2x2 d2:2x2 f2:2x2|bb2:2x2 a2:2x2 f2:2x2 a2:2x2|d3:2x2 a2:2x2 f2:2x2 a2:2x2|d2:2x4 e2:2x2 f2:2x2",
      "bb1:2x8|bb1:2x4 c2:2x2 d2:2x2|f2:2x8|f2:2x4 e2:2x2 d2:2x2|c2:2x8|c2:2x4 g2:2x2 e2:2x2|d2:2x8|d2:2x4 a2:2x2 c2:2x2",
      "d2:2x4 a2:2x2 c3:2x2|d3:2x4 c3:2x2 a2:2x2|g2:2x4 d3:2x2 f3:2x2|g2:2x4 f2:2x2 d2:2x2|bb1:2x4 f2:2x2 a2:2x2|"
      "bb2:2x4 a2:2x2 f2:2x2|c2:2x4 g2:2x2 a2:2x2|c3:2x4 a2:2x2 g2:2x2"},
     A_PAIRS, A_BELL, W_TWO, W_PUSH, BT_TOMS, BT_DRIVE},

    {"Balcony Sleep", 5, 0, 1,
     {{"maj9", "f", "f", 'i', "f2 c3 e3 a3 c4 g4"},
      {"maj7", "bb", "bb", 'l', "f2 bb2 f3 a3 d4 f4"},
      {"m7", "a", "a", 'a', "a2 e3 g3 c4 e4 g4"},
      {"m9", "g", "g", 'd', "g2 d3 f3 bb3 d4 a4"},
      {"7sus4", "c", "c", 'm', "g2 c3 f3 bb3 c4 g4"},
      {"m7", "d", "d", 'a', "a2 d3 f3 c4 d4 f4"}},
     {"00112244", "11005544", "33114400", "55553311"},
     {"c5:6 a4:6|g4:4 a4:8|f4:6 d5:6|c5:4 a4:8|e4:6 c5:6|a4:4 g4:8|g4:6 f4:2 g4:4|g4:8 -:4",
      "d5:12|c5:4 bb4:2 a4:6|c5:12|a4:4 g4:2 f4:6|a4:6 d5:6|c5:4 a4:8|g4:6 c5:6|c5:12",
      "bb5:6 a5:6|g5:4 d5:8|f5:6 a5:6|d5:12|c5:4 g5:2 f5:6|g5:12|a5:6 g5:6|c5:12",
      "d6:12|c6:4 bb5:2 a5:6|f5:12|a5:4 f5:2 d5:6|g5:12|f5:4 g5:2 c6:6|a5:12|=:12",
      "g5:2 e5:2 c5:2 a4:6|=:12|a5:2 f5:2 d5:2 a4:6|=:12|g5:2 e5:2 c5:2 a4:6|=:12|g5:2 f5:2 c5:2 bb4:6|c5:12"},
     {"f1:6 c2:4 a1:2|f1:12|bb1:6 f2:4 d2:2|bb1:12|a1:6 e2:4 c2:2|a1:12|c2:6 g2:4 f2:2|c2:6 g1:6",
      "bb1:4 bb1:2 f2:4 d2:2|bb1:4 bb1:2 a1:4 g1:2|f1:4 f1:2 c2:4 a1:2|f1:4 f1:2 a1:4 c2:2|d2:4 d2:2 a2:4 f2:2|"
      "d2:4 d2:2 c2:4 a1:2|c2:4 c2:2 g2:4 f2:2|c2:4 c2:2 bb1:4 c2:2",
      "g1:4 g1:2 d2:4 f2:2|g2:6 f2:4 d2:2|bb1:4 bb1:2 f2:4 a2:2|bb2:6 a2:4 f2:2|c2:4 c2:2 g2:4 bb2:2|c3:6 bb2:4 g2:2|"
      "f2:4 f2:2 c3:4 a2:2|f2:6 e2:4 f2:2"},
     A6_BELL, A6_SLOW, W6_LONG, W6_SWAY, BT6_SLOW, BT6_SLOW},

    {"Slow Car Home", 2, 0, 0,
     {{"maj9", "d", "d", 'l', "a2 d3 a3 c#4 e4 f#4"},
      {"", "e", "d", 'm', "b2 d3 g#3 b3 e4 g#4"},
      {"m7", "f#", "f#", 'a', "f#2 c#3 f#3 a3 e4 f#4"},
      {"6", "a", "a", 'i', "a2 e3 a3 c#4 e4 f#4"},
      {"m7", "b", "b", 'd', "f#2 b2 f#3 a3 d4 f#4"}},
     {"00110011", "44223300", "00112233", "44440000"},
     {"a4:8 f#4:8|e4:4 f#4:4 a4:8|g#4:8 e4:8|=:12 -:4|a4:8 c#5:8|b4:4 a4:4 f#4:8|g#4:8 b4:8|=:12 -:4",
      "d5:12 c#5:4|b4:16|c#5:12 b4:4|a4:16|c#5:4 e5:12|c#5:8 b4:8|a4:12 b4:4|f#4:16",
      "f#5:16|a5:8 f#5:8|g#5:16|b5:8 g#5:8|a5:16|c#6:8 a5:8|e5:4 a5:12|=:16",
      "c#6:12 b5:4|a5:4 f#5:4 e5:8|b5:12 a5:4|g#5:4 e5:4 b4:8|a5:12 g#5:4|f#5:4 e5:4 c#5:8|e5:4 f#5:4 a5:8|c#5:16",
      "c#6:4 a5:4 f#5:8|=:16|b5:4 g#5:4 e5:8|=:16|c#6:4 a5:4 f#5:8|=:8 a5:4 c#6:4|b5:16|=:16"},
     {"d2:6 d2:2 a2:4 f#2:4|d2:6 d2:2 e2:4 f#2:4|d2:6 d2:2 b2:4 g#2:4|d2:6 d2:2 e2:4 d2:4",
      "b1:2x8|b1:2x4 d2:2x2 e2:2x2|f#2:2x8|f#2:2x4 e2:2x2 c#2:2x2|a1:2x8|a1:2x4 c#2:2x2 e2:2x2|d2:2x8|d2:2x4 a1:2x2 c#2:2x2",
      "d2:4 d2:2x2 a2:4 c#3:4|d3:6 c#3:2 a2:4 f#2:4|d2:4 d2:2x2 b2:4 d3:4|d3:6 e3:2 b2:4 g#2:4|f#2:4 f#2:2x2 c#3:4 e3:4|"
      "f#3:6 e3:2 c#3:4 a2:4|a1:4 a1:2x2 e2:4 a2:4|c#3:6 b2:2 a2:4 e2:4"},
     A_WIDE, A_SLOW, W_LONG, W_PUSH, BT_HALF, BT_HEAVY},

    {"Pull the Blinds", 9, 1, 1,
     {{"m9", "a", "a", 'a', "a2 e3 g3 b3 c4 e4"},
      {"maj7", "f", "f", 'l', "f2 c3 f3 a3 e4 a4"},
      {"maj7", "c", "c", 'i', "g2 c3 e3 g3 b3 e4"},
      {"6", "g", "g", 'm', "g2 d3 g3 b3 e4 g4"},
      {"m9", "d", "d", 'd', "a2 d3 f3 a3 c4 e4"},
      {"m7", "e", "e", 'a', "e2 b2 e3 g3 d4 g4"}},
     {"00110055", "11223300", "44110033", "44445555"},
     {"e4:4 a4:2 c5:6|b4:4 a4:8|a4:4 c5:2 e5:6|c5:4 a4:8|e4:4 a4:2 c5:6|b4:4 c5:2 a4:6|g4:4 b4:2 g4:6|e4:12",
      "c5:6 e5:6|c5:4 b4:2 a4:6|g4:6 b4:6|e5:12|d5:6 b4:6|a4:4 g4:2 b4:6|c5:6 b4:6|a4:12",
      "f5:6 a5:6|g5:4 f5:2 e5:6|a5:6 c6:6|b5:4 a5:2 e5:6|e5:6 a5:6|c6:4 b5:2 a5:6|b5:6 g5:6|d5:12",
      "a5:12|f5:4 e5:2 d5:6|c6:12|a5:4 g5:2 e5:6|b5:12|c6:4 b5:2 a5:6|g5:12|b5:12",
      "e5:2 c5:2 b4:2 a4:6|=:12|e5:2 c5:2 b4:2 a4:6|=:12|e5:2 c5:2 b4:2 e5:6|=:12|g5:2 e5:2 d5:2 b4:6|=:12"},
     {"a1:6 e2:4 c2:2|a1:12|f1:6 c2:4 a1:2|f1:12|a1:6 e2:4 g2:2|a2:6 g2:6|e2:6 b1:4 d2:2|e2:6 g1:6",
      "f1:4 f1:2 c2:4 a1:2|f1:4 f1:2 g1:4 a1:2|c2:4 c2:2 g2:4 e2:2|c2:4 c2:2 b1:4 a1:2|g1:4 g1:2 d2:4 b1:2|"
      "g1:4 g1:2 a1:4 b1:2|a1:4 a1:2 e2:4 c2:2|a1:4 a1:2 g1:4 e1:2",
      "d2:4 d2:2 a2:4 c3:2|d3:6 c3:4 a2:2|f2:4 f2:2 c3:4 e3:2|e3:6 c3:4 a2:2|a1:4 a1:2 e2:4 g2:2|a2:6 g2:4 e2:2|"
      "g1:4 g1:2 d2:4 e2:2|g2:6 e2:4 d2:2"},
     A6_FALL, A6_ROLL, W6_SWAY, W6_PULSE, BT6_ROLL, BT6_ROLL},
};
enum { SG_WINDOW, SG_WOOL, SG_COATS, SG_JUMPER, SG_LEAN, SG_ALMOST, SG_HAIR, SG_AIR, SG_STAY, SG_BLEACH, SG_SCISSORS, SG_POOL,
       SG_PINS, SG_RHYMES, SG_BALCONY, SG_CAR, SG_BLINDS, SONG_N };
typedef char every_song_has_its_name[sizeof SONGS / sizeof SONGS[0] == SONG_N ? 1 : -1];

/* -------------------------------------------------------------- plans --- */
/* a part of a song: what it is, how many bars, which harmony, how much wall (0 none, 1 far off, 2 half, 3 all of it),
 * the clean guitar's figure (0, 1, 2), the bass (none, long roots, its line), the drums (none, light, the beat, the
 * beat with the cymbals open), whose tune (who, which), and marks */
enum { B0, BR, BL_ };
enum { D0_, DL, DB, DC };
enum { NO, GT, VO, SL };                         /* nobody, the clean guitar, the voice, the slide guitar */
enum { X_CRASH = 1, X_FILL = 2, X_HARM = 4, X_LOW = 8, X_FEED = 16, X_MORE = 32, X_OPT = 64 };
/* X_MORE: may run longer, X_OPT: left out of a short song */
#define PARTS 20
typedef struct {
    uint8_t sec, bars, harm, wall, cl, bs, dr, who, tune, fl;
} part_t;
typedef struct {
    const char *name;
    part_t p[PARTS];
} plan_t;
enum { PL_POP, PL_WALL, PL_DREAM, PL_BASS, PL_BUILD, PL_STILL, PL_BURN, PL_VOICE, PL_FALL, PL_BARE, PL_N };
static const plan_t PLANS[PL_N] = {
    {"verse and wall", {
        {S_INTRO,  4, H_VERSE,  0, 1, B0,  D0_, NO, 0, X_FILL},
        {S_HOOK,   8, H_VERSE,  1, 1, BR,  DB, GT, T_HOOK, X_CRASH},
        {S_VERSE,  8, H_VERSE,  0, 1, BL_, DB, VO, T_VERSE, 0},
        {S_VERSE,  8, H_VERSE,  1, 2, BL_, DB, VO, T_VERSE, X_HARM | X_FILL | X_OPT},
        {S_CHORUS, 8, H_CHORUS, 3, 0, BL_, DC, VO, T_CHORUS, X_CRASH},
        {S_HOOK,   8, H_VERSE,  2, 1, BL_, DB, GT, T_HOOK, X_OPT},
        {S_VERSE,  8, H_VERSE,  0, 1, BL_, DB, VO, T_VERSE, X_FILL},
        {S_CHORUS, 8, H_CHORUS, 3, 0, BL_, DC, VO, T_CHORUS, X_CRASH},
        {S_CHORUS, 8, H_CHORUS, 3, 0, BL_, DC, VO, T_CHORUS, X_HARM | X_OPT},
        {S_BREAK,  8, H_BREAK,  1, 2, BR,  DL, NO, 0, X_FILL},
        {S_OUTRO,  8, H_OUTRO,  3, 0, BL_, DC, NO, 0, X_CRASH | X_OPT},
        {S_OUTRO,  8, H_OUTRO,  3, 0, BL_, DC, SL, T_OUT, X_CRASH | X_MORE},
        {S_OUTRO,  8, H_OUTRO,  3, 0, BL_, DC, SL, T_OUT2, X_CRASH | X_HARM | X_MORE},
        {S_OUTRO,  8, H_OUTRO,  2, 1, BR,  DL, NO, 0, X_FEED},
    }},
    {"wall first", {
        {S_INTRO,  4, H_OUTRO,  2, 0, B0,  D0_, NO, 0, X_FILL},
        {S_HOOK,   8, H_OUTRO,  3, 0, BL_, DC, SL, T_OUT, X_CRASH},
        {S_VERSE,  8, H_VERSE,  1, 1, BL_, DB, VO, T_VERSE, 0},
        {S_VERSE,  8, H_VERSE,  2, 0, BL_, DB, VO, T_VERSE, X_HARM | X_FILL | X_OPT},
        {S_CHORUS, 8, H_CHORUS, 3, 0, BL_, DC, VO, T_CHORUS, X_CRASH},
        {S_HOOK,   8, H_OUTRO,  3, 0, BL_, DC, SL, T_OUT, X_OPT},
        {S_BREAK,  8, H_VERSE,  1, 2, BL_, DL, GT, T_HOOK, 0},
        {S_VERSE,  8, H_VERSE,  2, 1, BL_, DB, VO, T_VERSE, X_FILL | X_OPT},
        {S_CHORUS, 8, H_CHORUS, 3, 0, BL_, DC, VO, T_CHORUS, X_CRASH | X_HARM},
        {S_BREAK,  8, H_BREAK,  2, 0, BR,  DL, NO, 0, X_FEED | X_FILL | X_OPT},
        {S_OUTRO,  8, H_OUTRO,  3, 0, BL_, DC, SL, T_OUT, X_CRASH | X_HARM | X_MORE},
        {S_OUTRO,  8, H_OUTRO,  3, 0, BL_, DC, SL, T_OUT2, X_CRASH | X_MORE},
        {S_OUTRO,  8, H_OUTRO,  3, 0, BL_, DC, NO, 0, X_CRASH},
        {S_OUTRO,  8, H_OUTRO,  2, 0, BR,  D0_, NO, 0, X_FEED},
    }},
    {"quiet", {
        {S_INTRO,  4, H_VERSE,  0, 1, B0,  D0_, NO, 0, 0},
        {S_HOOK,   8, H_VERSE,  0, 1, BR,  DL, GT, T_HOOK, X_FILL},
        {S_VERSE,  8, H_VERSE,  0, 1, BL_, DB, VO, T_VERSE, 0},
        {S_VERSE,  8, H_VERSE,  1, 2, BL_, DB, VO, T_VERSE, X_OPT},
        {S_CHORUS, 8, H_CHORUS, 2, 1, BL_, DB, VO, T_CHORUS, X_HARM},
        {S_HOOK,   8, H_VERSE,  0, 1, BL_, DL, GT, T_HOOK, X_LOW | X_OPT},
        {S_VERSE,  8, H_VERSE,  1, 1, BL_, DB, VO, T_VERSE, X_FILL},
        {S_CHORUS, 8, H_CHORUS, 2, 2, BL_, DB, VO, T_CHORUS, X_HARM},
        {S_BREAK,  8, H_BREAK,  1, 2, BR,  D0_, NO, 0, X_FILL | X_OPT},
        {S_OUTRO,  8, H_OUTRO,  2, 1, BL_, DB, NO, 0, X_OPT},
        {S_OUTRO,  8, H_OUTRO,  2, 1, BL_, DB, SL, T_OUT, X_MORE},
        {S_OUTRO,  8, H_OUTRO,  2, 2, BL_, DC, SL, T_OUT2, X_HARM | X_MORE},
        {S_OUTRO,  8, H_OUTRO,  1, 1, BR,  DL, GT, T_OUT, X_LOW},
    }},
    {"bass first", {
        {S_INTRO,  4, H_VERSE,  0, 0, BL_, DL, NO, 0, X_FILL},
        {S_INTRO,  4, H_VERSE,  0, 0, BL_, DB, NO, 0, 0},
        {S_HOOK,   8, H_VERSE,  1, 1, BL_, DB, GT, T_HOOK, X_CRASH},
        {S_VERSE,  8, H_VERSE,  0, 1, BL_, DB, VO, T_VERSE, 0},
        {S_VERSE,  8, H_VERSE,  0, 2, BL_, DB, NO, 0, X_FILL | X_OPT},
        {S_CHORUS, 8, H_CHORUS, 3, 0, BL_, DC, VO, T_CHORUS, X_CRASH},
        {S_VERSE,  8, H_VERSE,  1, 1, BL_, DB, VO, T_VERSE, X_HARM | X_FILL},
        {S_CHORUS, 8, H_CHORUS, 3, 0, BL_, DC, VO, T_CHORUS, X_CRASH | X_HARM},
        {S_BREAK,  8, H_VERSE,  0, 0, BL_, DL, NO, 0, X_FILL},
        {S_HOOK,   8, H_VERSE,  2, 1, BL_, DB, GT, T_HOOK, X_CRASH | X_OPT},
        {S_OUTRO,  8, H_OUTRO,  3, 0, BL_, DC, NO, 0, X_CRASH | X_OPT},
        {S_OUTRO,  8, H_OUTRO,  3, 0, BL_, DC, SL, T_OUT2, X_MORE},
        {S_OUTRO,  8, H_OUTRO,  3, 0, BL_, DC, SL, T_OUT, X_CRASH | X_HARM | X_MORE},
        {S_OUTRO,  8, H_OUTRO,  1, 1, BL_, DL, NO, 0, 0},
    }},
    {"slow build, no voice", {
        {S_INTRO,  8, H_OUTRO,  0, 1, B0,  D0_, NO, 0, 0},
        {S_HOOK,   8, H_OUTRO,  0, 1, BR,  DL, GT, T_OUT, X_LOW},
        {S_VERSE,  8, H_VERSE,  1, 2, BL_, DB, GT, T_HOOK, X_FILL},
        {S_CHORUS, 8, H_CHORUS, 2, 1, BL_, DB, SL, T_CHORUS, X_CRASH},
        {S_VERSE,  8, H_VERSE,  1, 1, BL_, DB, NO, 0, X_OPT},
        {S_VERSE,  8, H_VERSE,  2, 1, BL_, DB, GT, T_HOOK, X_FILL | X_OPT},
        {S_CHORUS, 8, H_CHORUS, 3, 0, BL_, DC, SL, T_CHORUS, X_CRASH | X_HARM},
        {S_BREAK,  8, H_BREAK,  1, 2, BR,  D0_, NO, 0, X_FEED | X_FILL},
        {S_OUTRO,  8, H_OUTRO,  2, 1, BL_, DB, NO, 0, X_CRASH | X_OPT},
        {S_OUTRO,  8, H_OUTRO,  3, 0, BL_, DC, SL, T_OUT, X_CRASH | X_MORE},
        {S_OUTRO,  8, H_OUTRO,  3, 0, BL_, DC, SL, T_OUT2, X_CRASH | X_MORE},
        {S_OUTRO,  8, H_OUTRO,  3, 0, BL_, DC, SL, T_OUT, X_CRASH | X_HARM},
        {S_OUTRO,  8, H_OUTRO,  2, 0, BR,  D0_, NO, 0, X_FEED},
    }},
    {"no drums", {
        {S_INTRO,  8, H_VERSE,  0, 1, B0,  D0_, NO, 0, 0},
        {S_VERSE,  8, H_VERSE,  1, 1, BR,  D0_, VO, T_VERSE, 0},
        {S_CHORUS, 8, H_CHORUS, 1, 2, BL_, D0_, VO, T_CHORUS, 0},
        {S_HOOK,   8, H_VERSE,  1, 1, BR,  D0_, GT, T_HOOK, X_OPT},
        {S_VERSE,  8, H_VERSE,  1, 2, BL_, D0_, VO, T_VERSE, X_HARM},
        {S_CHORUS, 8, H_CHORUS, 2, 2, BL_, D0_, VO, T_CHORUS, X_HARM},
        {S_BREAK,  8, H_BREAK,  1, 1, B0,  D0_, NO, 0, X_FEED | X_OPT},
        {S_OUTRO,  8, H_OUTRO,  2, 1, BL_, D0_, SL, T_OUT, X_MORE},
        {S_OUTRO,  8, H_OUTRO,  2, 2, BL_, D0_, SL, T_OUT2, X_HARM | X_MORE},
        {S_OUTRO,  8, H_OUTRO,  1, 1, BR,  D0_, GT, T_OUT, X_LOW},
    }},
    {"quiet, then the wall for good", {
        {S_INTRO,  4, H_VERSE,  1, 0, B0,  D0_, NO, 0, 0},
        {S_VERSE,  8, H_VERSE,  1, 1, BR,  D0_, GT, T_HOOK, X_FILL},
        {S_VERSE,  8, H_VERSE,  1, 1, BL_, DB, VO, T_VERSE, 0},
        {S_CHORUS, 8, H_CHORUS, 1, 2, BL_, DB, VO, T_CHORUS, 0},
        {S_VERSE,  8, H_VERSE,  1, 1, BL_, DB, VO, T_VERSE, X_HARM | X_OPT},
        {S_BREAK,  8, H_BREAK,  1, 2, BR,  DL, NO, 0, X_FILL},
        {S_CHORUS, 8, H_CHORUS, 3, 0, BL_, DC, VO, T_CHORUS, X_CRASH},
        {S_CHORUS, 8, H_CHORUS, 3, 0, BL_, DC, VO, T_CHORUS, X_HARM},
        {S_OUTRO,  8, H_OUTRO,  3, 0, BL_, DC, NO, 0, X_CRASH | X_OPT},
        {S_OUTRO,  8, H_OUTRO,  3, 0, BL_, DC, SL, T_OUT, X_CRASH | X_MORE},
        {S_OUTRO,  8, H_OUTRO,  3, 0, BL_, DC, SL, T_OUT2, X_CRASH | X_HARM | X_MORE},
        {S_OUTRO,  8, H_OUTRO,  3, 0, BL_, DC, NO, 0, X_CRASH | X_OPT},
        {S_OUTRO,  8, H_OUTRO,  2, 0, BR,  D0_, NO, 0, X_FEED},
    }},
    {"voice first", {
        {S_INTRO,  4, H_VERSE,  1, 0, B0,  D0_, NO, 0, 0},
        {S_VERSE,  8, H_VERSE,  0, 1, B0,  D0_, VO, T_VERSE, 0},
        {S_VERSE,  8, H_VERSE,  1, 1, BL_, DL, VO, T_VERSE, X_HARM | X_FILL},
        {S_CHORUS, 8, H_CHORUS, 2, 1, BL_, DB, VO, T_CHORUS, 0},
        {S_HOOK,   8, H_VERSE,  1, 1, BL_, DB, GT, T_HOOK, X_OPT},
        {S_VERSE,  8, H_VERSE,  0, 2, BL_, DB, VO, T_VERSE, X_OPT},
        {S_BREAK,  8, H_BREAK,  1, 2, BR,  DL, NO, 0, X_FILL | X_OPT},
        {S_CHORUS, 8, H_CHORUS, 2, 1, BL_, DB, VO, T_CHORUS, X_HARM},
        {S_OUTRO,  8, H_OUTRO,  2, 1, BL_, DB, SL, T_OUT, X_MORE},
        {S_OUTRO,  8, H_OUTRO,  2, 2, BL_, DB, VO, T_OUT, X_LOW | X_HARM | X_MORE},
        {S_OUTRO,  8, H_OUTRO,  1, 1, BR,  D0_, GT, T_OUT2, X_LOW},
    }},
    {"loud, then quiet", {
        {S_INTRO,  4, H_CHORUS, 1, 1, B0,  D0_, NO, 0, X_FILL},
        {S_CHORUS, 8, H_CHORUS, 3, 0, BL_, DC, SL, T_CHORUS, X_CRASH},
        {S_HOOK,   8, H_VERSE,  3, 0, BL_, DC, GT, T_HOOK, 0},
        {S_VERSE,  8, H_VERSE,  1, 1, BL_, DB, VO, T_VERSE, 0},
        {S_VERSE,  8, H_VERSE,  2, 1, BL_, DB, VO, T_VERSE, X_HARM | X_FILL | X_OPT},
        {S_CHORUS, 8, H_CHORUS, 3, 0, BL_, DC, VO, T_CHORUS, X_CRASH},
        {S_CHORUS, 8, H_CHORUS, 3, 0, BL_, DC, SL, T_CHORUS, X_HARM | X_OPT},
        {S_OUTRO,  8, H_OUTRO,  3, 0, BL_, DC, SL, T_OUT, X_CRASH | X_MORE},
        {S_OUTRO,  8, H_OUTRO,  2, 1, BL_, DB, SL, T_OUT2, X_MORE},
        {S_BREAK,  8, H_BREAK,  1, 2, BR,  DL, NO, 0, X_FEED | X_OPT},
        {S_OUTRO,  8, H_OUTRO,  1, 1, BL_, DL, GT, T_OUT, X_LOW | X_MORE},
        {S_OUTRO,  8, H_OUTRO,  0, 1, BR,  D0_, GT, T_OUT2, X_LOW},
    }},
    {"no drums, voice first", {
        {S_INTRO,  4, H_BREAK,  1, 0, B0,  D0_, NO, 0, 0},
        {S_VERSE,  8, H_VERSE,  0, 1, B0,  D0_, VO, T_VERSE, 0},
        {S_HOOK,   8, H_VERSE,  1, 1, BR,  D0_, GT, T_HOOK, 0},
        {S_CHORUS, 8, H_CHORUS, 2, 1, BL_, D0_, VO, T_CHORUS, X_HARM},
        {S_BREAK,  8, H_BREAK,  1, 2, BR,  D0_, NO, 0, X_FEED | X_OPT},
        {S_VERSE,  8, H_VERSE,  1, 1, BL_, D0_, VO, T_VERSE, X_HARM | X_OPT},
        {S_CHORUS, 8, H_CHORUS, 2, 2, BL_, D0_, VO, T_CHORUS, X_OPT},
        {S_OUTRO,  8, H_OUTRO,  2, 2, BL_, D0_, SL, T_OUT, X_MORE},
        {S_OUTRO,  8, H_OUTRO,  1, 1, BL_, D0_, VO, T_OUT, X_LOW | X_HARM | X_MORE},
        {S_OUTRO,  8, H_OUTRO,  0, 1, BR,  D0_, GT, T_OUT2, X_LOW},
    }},
};
