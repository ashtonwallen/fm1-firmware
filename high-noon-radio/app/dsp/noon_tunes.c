/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * HIGH NOON RADIO: ashtonwallen, 2026 */
/* The written music (included by noon.c): the figures the guitars, the bass and the drums play, the themes, and the
 * plans a theme is arranged by. Everything here is written by hand; noon_band.c only chooses, places and repeats. The
 * tests read every line of it (noon_test songs): each bar adds up, each note fits its chord.
 *
 * A bar is sixteen steps, or twelve in a waltz. Tunes: "note:length" in steps, "x4" after it: four times, "-" a rest,
 * "=" the last note held on, "~" after a note: with a turn, "|" a bar line. Figures: a character a step, going round. */

/* ------------------------------------------------------------ figures --- */
/* the nylon guitar: 0..5 a string (low to high), x all of them softly, b the chord's bass string, v the next one up,
 * c the upper strings, short; D all six down, d the same softly, u the upper ones up, R a quick roll of four strokes */
enum { NF_ROLL, NF_TICK, NF_FALL, NF_WIDE, NF_BARE, NF_TROT, NF_HOP, NF_LIGHT, NF_GALLOP, NF_RUN, NF_BOLERO, NF_ROLLS, NF_MARCH, NF_PULSE, NF_SLOW,
       NF3_PICK, NF3_WALTZ, NF3_SWAY, NF3_FULL, NF3_ROLL, NF_N };
static const char *const NFIG[NF_N] = {
    "0.2.3.4.5.4.3.2.",                                     /* NF_ROLL: up the shape and down */
    "5.4.3.4.5.4.3.4.",                                     /* NF_TICK: a clock */
    "b..5..4.b..5..3.",                                     /* NF_FALL: three, three and two */
    "b...3.4.5...4.3.",                                     /* NF_WIDE */
    "b.......5.4.3...",                                     /* NF_BARE */
    "b...c...v...c...",                                     /* NF_TROT: bass, chord, bass, chord */
    "b...c...v...c.c.",                                     /* NF_HOP */
    "D.....duD.....du",                                     /* NF_LIGHT: the gallop, only hinted */
    "D.duD.duD.duD.du",                                     /* NF_GALLOP */
    "D.duD.duD.duduDu",                                     /* NF_RUN */
    "D..du.d.D..du.du",                                     /* NF_BOLERO */
    "R.....duD...R...",                                     /* NF_ROLLS */
    "b.ccc.c.v.ccc.c.",                                     /* NF_MARCH */
    "d.d.D.d.d.d.D.du",                                     /* NF_PULSE */
    "D.......d.....du",                                     /* NF_SLOW */
    "b.3.4.5.4.3.",                                         /* NF3_PICK: a waltz */
    "b...c...c...",                                         /* NF3_WALTZ */
    "b...c...c.c.v...c...c...",                             /* NF3_SWAY: two bars */
    "D...d.u.d.u.",                                         /* NF3_FULL */
    "D...R...d.du",                                         /* NF3_ROLL */
};
/* the bass, and the low guitar's figures: 1 the chord's root, 5 its fifth (under it, if there is room), 8 the octave,
 * 3 its third, a on the way to the next chord */
enum { BF_LONG, BF_TWO, BF_RIDE, BF_RIDE2, BF_RUN, BF_MARCH, BF_WALK, BF_TOLL, BF_BOLERO, BF_LOW, BF3_ONE, BF3_TWO, BF3_WALK, BF_N };
static const char *const BFIG[BF_N] = {
    "1...............",                                     /* BF_LONG */
    "1.......5.......",                                     /* BF_TWO */
    "1.....1.5.....5.",                                     /* BF_RIDE */
    "1..11...5..55...1..11...5..5a...",                     /* BF_RIDE2 */
    "1.111.115.551.a.",                                     /* BF_RUN */
    "1...5...1...5...1...5...1...a...",                     /* BF_MARCH */
    "1...3...5...a...",                                     /* BF_WALK */
    "1.............1.1...............",                     /* BF_TOLL */
    "1.....1.5...1...",                                     /* BF_BOLERO */
    "1.....5.1.......",                                     /* BF_LOW */
    "1...........",                                         /* BF3_ONE: a waltz */
    "1...........5...........",                             /* BF3_TWO */
    "1...........5.......a...",                             /* BF3_WALK */
};
enum { PF_NONE, PF_GALLOP, PF_KNOCK, PF_STAB, PF_EIGHTS, PF_N };
static const char *const PFIG[PF_N] = {
    "................",
    "1.111.118.111.11",                                     /* PF_GALLOP: the low string, damped */
    "1..1..1.1..1..8.",                                     /* PF_KNOCK */
    "1.......8...5...",                                     /* PF_STAB */
    "1.1.8.1.1.1.5.1.",                                     /* PF_EIGHTS */
};
/* the beats: bass drum, snare, small things (h l the wood blocks, t tambourine, s shaker, c castanets, J jaw harp),
 * timpani (1 the root, 5 the fifth); X loud, x plain, o soft; a bar, two or four */
typedef struct {
    const char *k, *s, *w, *t;
    uint8_t brush;
} beat_t;
enum { BT_RIDE, BT_RIDE2, BT_CANTER, BT_MARCH, BT_MARCH2, BT_BOLERO, BT_TOLL, BT_HUSH, BT_TROT, BT_SLY, BT3_BRUSH, BT3_DANCE, BT_N };
static const beat_t BEAT[BT_N] = {
    {"X.......x.......X.......x.....x.", "x.ooX.oox.ooX.oox.ooX.oox.ooX.xx", "....t.......t...", "1...............1...........5.5.", 0},   /* BT_RIDE */
    {"X.......X.....x.", "xoo.xoo.xoo.XoooxoO.xoo.xoo.Xoxo", "..s...s...s...s.", "1.......5.......1.......1...5.5.", 0},             /* BT_RIDE2 */
    {"X.........x.....", "o.x.o.oxo.x.o.oo", "h.l.h.lhh.l.h.l.", "1...............", 1},                                          /* BT_CANTER */
    {"X.......X.......", "X.xxX.x.X.xxX.x.X.xxX.x.XxxxXxxx", "....t.......t...", "1.......5.......1.......5...1...", 0},            /* BT_MARCH */
    {"X.......X...X...", "X..xX.x.X..xX.xxX..xX.x.XxxxX.X.", "....t.......t.t.", "1...............1.......5.5.5...", 0},            /* BT_MARCH2 */
    {"X.......x.......", "X.ooX.oox.x.xoooX.ooX.ooxoooxooo", "c.ccc...c.ccc.c.", "1.............5.1...............", 0},            /* BT_BOLERO */
    {"X...............", "................................", "........c.c.....", "1...........1.1.1...............", 0},            /* BT_TOLL */
    {"x...............", "........o...............o.......", "....s.......s...", "1...............................", 1},            /* BT_HUSH */
    {"X.......x.......", "....x.......x...", "h.l.h.l.h.l.hlh.h.l.h.l.hhl.J...", "................", 1},                                         /* BT_TROT */
    {"X.......x.......", "....o.......x.o.", "h...l...h..hl...h...l...h.J.l...", "................", 1},                                         /* BT_SLY */
    {"X...........", "....x...x...", "....s...s...", "1...................5...", 1},                                                   /* BT3_BRUSH */
    {"X...........X.......x...", "....x...x.o.....x...xoo.", "....t...t...", "1...........5...........", 1},                          /* BT3_DANCE */
};
/* fills, for the bar before something new: "-" the beat goes on; S snare, s soft, 1 and 5 timpani, K bass drum */
#define NFILL 6
static const char *const FILL[NFILL] = {
    "--------S.ssSsss", "------------5.55", "--------1...5.55", "--------SsssSsss", "------------S.ss", "--------5.5.5555",
};
/* and a smaller turn, half way through a phrase */
#define NTURN 4
static const char *const TURN[NTURN] = {"------------s.ss", "------------1.5.", "--------------SS", "----------s.s.ss"};
static const char *const TURN3[NTURN] = {"--------s.ss", "--------5.5.", "----------ss", "--------s.s."};
#define NFILL3 3
static const char *const FILL3[NFILL3] = {"------s.ssss", "--------5.55", "----s.s.ssss"};

/* ------------------------------------------------------------- themes --- */
/* a chord: what follows its letter, its root and the bass's note, its scale (i major, l Lydian, m Mixolydian, d Dorian,
 * a minor, h harmonic minor, p the fifth chord of a minor key), the nylon guitar's shape from the low string (x: not
 * played) */
#define NCH 6
typedef struct {
    const char *suf, *root, *bass;
    char mode;
    const char *gtr;
} schord_t;
/* a theme: its harmony, a chord a bar, for the theme, the bridge and the figure; the tunes: the theme, the bridge, the
 * line the strings play against the theme, the answers somebody gives where the theme holds a note, the low
 * guitar's figure (four bars), and the theme as it is told the second time; what the guitars, the bass and the drums play */
enum { H_A, H_B, H_R, H_N };
enum { T_A, T_B, T_LINE, T_ANS, T_RIFF, T_AGAIN, T_N };
typedef struct {
    const char *name;
    uint8_t key, minor, kind, bpm;
    schord_t ch[NCH];
    const char *harm[H_N];
    const char *tune[T_N];
    uint8_t ny[3], ba[2], pf, bt;                /* picked, strummed lightly, strummed; the bass lightly, fully */
} song_t;
static const song_t SONGS[] = {
    /* ---- rides */
    {"Six Days to Water", 4, 1, KD_RIDE, 116,
     {{"m", "e", "e", 'a', "e2 b2 e3 g3 b3 e4"},
      {"", "d", "d", 'm', "x a2 d3 a3 d4 f#4"},
      {"", "c", "c", 'l', "x c3 e3 g3 c4 e4"},
      {"", "g", "g", 'i', "g2 b2 d3 g3 b3 g4"},
      {"7", "b", "b", 'p', "x b2 d#3 a3 b3 f#4"},
      {"m", "a", "a", 'a', "x a2 e3 a3 c4 e4"}},
     {"00112100", "33112544", "00210021"},
     {"e4:4 b4:8 a4:2 g4:2|a4:4 b4:12|d4:4 a4:8 g4:2 f#4:2|g4:4 a4:12|e5:4 d5:4 c5:4 b4:4|a4:8 f#4:4 a4:4|b4:4 g4:4 e4:8|=:16",
      "d5:12 b4:4|g4:4 b4:4 d5:8|f#5:12 e5:4|d5:4 a4:4 d5:8|e5:12 d5:4|c5:4 e5:4 a5:8|f#5:12 e5:4|d#5:8 b4:8",
      "g4:16|=:8 b4:8|a4:16|=:8 f#4:8|g4:16|f#4:8 a4:8|g4:16|=:8 b4:8",
      "-:16|-:8 e5:2 g5:2 f#5:2 e5:2|-:16|-:8 d5:2 f#5:2 e5:2 d5:2|-:16|-:16|-:16|-:4 b4:2 d5:2 e5:4 d5:2 b4:2",
      "e2:4 b2:4 e3:4 d3:2 b2:2|e3:12 b2:4|c3:4 g2:4 e3:4 d3:2 c3:2|d3:4 a2:4 f#2:4 a2:4",
      "e4:2 g4:2 b4:6 e5:2 d5:2 b4:2|a4:2 g4:2 b4:12|d4:2 f#4:2 a4:6 d5:2 a4:2 f#4:2|g4:2 f#4:2 a4:12|e5:2 g5:2 e5:4 d5:2 c5:2 b4:2 g4:2|a4:6 g4:2 f#4:4 a4:4|b4:4 g4:2 f#4:2 e4:8|b4:2 d5:2 b4:2 g4:2 e4:8"},
     {NF_ROLL, NF_LIGHT, NF_GALLOP}, {BF_RIDE, BF_RIDE2}, PF_GALLOP, BT_RIDE},

    {"Past the Last Fence", 9, 1, KD_RIDE, 122,
     {{"m", "a", "a", 'a', "x a2 e3 a3 c4 e4"},
      {"m", "d", "d", 'd', "x a2 d3 a3 d4 f4"},
      {"", "g", "g", 'm', "g2 b2 d3 g3 b3 g4"},
      {"", "c", "c", 'i', "x c3 e3 g3 c4 e4"},
      {"", "f", "f", 'l', "f2 c3 f3 a3 c4 f4"},
      {"7", "e", "e", 'p', "e2 b2 e3 g#3 d4 e4"}},
     {"00114200", "33224155", "00240024"},
     {"a4:2x3 c5:2 e5:8|d5:2 c5:2 a4:12|d5:2x3 e5:2 f5:8|e5:2 d5:2 a4:12|c5:4 a4:4 f4:4 a4:4|b4:4 d5:4 g5:8|e5:6 d5:2 c5:4 b4:4|a4:16",
      "g4:4 c5:4 e5:8|d5:2 c5:2 g4:12|g4:4 b4:4 d5:8|c5:2 b4:2 g4:12|a4:4 c5:4 f5:8|e5:4 d5:4 a5:8|g#5:8 e5:8|e5:4 d5:4 b4:4 g#4:4",
      "e5:16|=:16|f5:16|=:8 e5:4 d5:4|c5:16|d5:16|c5:8 b4:8|c5:16",
      "-:16|-:8 e5:2 c5:2 b4:2 a4:2|-:16|-:8 f5:2 d5:2 c5:2 a4:2|-:16|-:16|-:16|-:4 e5:4 a5:4 g5:2 e5:2",
      "a2:4 e3:4 a3:4 g3:2 e3:2|a3:12 e3:4|g2:4 d3:4 g3:4 f3:2 d3:2|f2:4 c3:4 f3:4 e3:4",
      "a4:2x2 b4:2 c5:2 e5:6 c5:2|d5:2 c5:2 a4:4 e4:2 g4:2 a4:4|d5:2x2 e5:2 f5:2 a5:6 f5:2|e5:2 d5:2 a4:12|c5:2 a4:2 c5:2 f5:2 a5:4 g5:2 f5:2|g5:2 f5:2 d5:4 b4:4 d5:4|e5:4 a5:4 e5:2 d5:2 c5:2 b4:2|a4:12 e4:4"},
     {NF_FALL, NF_LIGHT, NF_RUN}, {BF_RIDE, BF_RUN}, PF_EIGHTS, BT_RIDE2},

    {"Two Flags on the Hill", 2, 1, KD_RIDE, 110,
     {{"m", "d", "d", 'a', "x a2 d3 a3 d4 f4"},
      {"", "c", "c", 'm', "x c3 e3 g3 c4 e4"},
      {"", "bb", "bb", 'l', "x bb2 f3 bb3 d4 f4"},
      {"", "f", "f", 'i', "f2 c3 f3 a3 c4 f4"},
      {"m", "g", "g", 'd', "g2 d3 g3 bb3 d4 g4"},
      {"7", "a", "a", 'p', "x a2 e3 g3 c#4 e4"}},
     {"00112450", "33112245", "01210121"},
     {"d4:6 e4:2 f4:4 a4:4|d5:12 a4:4|c5:6 bb4:2 a4:4 g4:4|e5:12 c5:4|d5:6 c5:2 bb4:4 f4:4|g4:4 bb4:4 d5:8|c#5:8 e5:4 a4:4|d5:16",
      "a4:4 f5:12|e5:2 f5:2 c5:12|g4:4 e5:12|d5:2 e5:2 c5:12|f4:4 d5:12|c5:2 d5:2 bb4:8 a4:4|g4:4 bb4:4 d5:4 g5:4|a5:12 e5:4",
      "f5:16|=:16|e5:16|g5:16|f5:16|d5:16|e5:8 g5:8|f5:16",
      "-:16|-:4 f5:2 e5:2 d5:4 -:4|-:16|-:4 g5:2 f5:2 e5:4 -:4|-:16|-:16|-:16|-:4 a4:2 d5:2 f5:4 e5:2 d5:2",
      "d3:2 d3:1x2 f3:4 d3:4 a2:4|c3:2 c3:1x2 e3:4 c3:4 g2:4|bb2:2 bb2:1x2 d3:4 bb2:4 f2:4|c3:4 g2:4 c3:4 e3:4",
      "d4:4 f4:2 e4:2 f4:2 g4:2 a4:4|d5:6 f5:2 e5:2 d5:2 a4:4|c5:4 e5:2 d5:2 c5:2 bb4:2 g4:4|e5:6 g5:2 e5:4 c5:4|d5:4 f5:4 d5:2 c5:2 bb4:4|g4:2 a4:2 bb4:4 d5:4 g5:4|a5:6 g5:2 e5:4 c#5:4|d5:12 a4:4"},
     {NF_WIDE, NF_LIGHT, NF_GALLOP}, {BF_RIDE, BF_RIDE2}, PF_GALLOP, BT_MARCH2},

    {"Ride Before Breakfast", 7, 0, KD_RIDE, 124,
     {{"", "g", "g", 'm', "g2 b2 d3 g3 b3 g4"},
      {"", "f", "f", 'l', "f2 c3 f3 a3 c4 f4"},
      {"", "c", "c", 'i', "x c3 e3 g3 c4 e4"},
      {"m", "e", "e", 'a', "e2 b2 e3 g3 b3 e4"},
      {"", "d", "d", 'm', "x a2 d3 a3 d4 f#4"},
      {"m", "a", "a", 'd', "x a2 e3 a3 c4 e4"}},
     {"00120340", "33225544", "00120012"},
     {"g4:4 d5:4 b4:2 a4:2 g4:4|b4:4 d5:12|c5:4 a4:4 f4:4 a4:4|g4:4 c5:4 e5:8|d5:4 g5:4 d5:2 b4:2 g4:4|b4:4 e5:12|d5:2 c5:2 a4:4 f#4:4 a4:4|g4:16",
      "e5:6 d5:2 b4:8|g4:4 b4:4 e5:8|e5:6 d5:2 c5:8|g4:4 c5:4 g5:8|e5:6 d5:2 c5:4 a4:4|c5:4 e5:4 a5:8|f#5:12 e5:4|d5:4 c5:4 a4:4 f#4:4",
      "b4:16|=:8 g4:8|a4:16|g4:16|b4:16|=:16|a4:8 c5:8|b4:16",
      "-:16|-:8 g5:2 f5:2 d5:2 b4:2|-:16|-:12 e5:2 d5:2|-:16|-:8 b4:2 d5:2 e5:4|-:16|-:4 d5:2 f5:2 g5:4 d5:4",
      "g2:4 d3:4 g3:2 f3:2 d3:4|g3:8 d3:4 b2:4|f2:4 c3:4 f3:4 c3:4|c3:4 g2:4 e3:4 c3:4",
      "g4:2 b4:2 d5:4 e5:2 d5:2 b4:4|g4:2 a4:2 b4:4 d5:8|c5:2 f5:2 e5:2 c5:2 a4:4 f4:4|g4:2 a4:2 c5:4 e5:4 g5:4|d5:2 g5:6 f5:2 d5:2 b4:4|g5:4 e5:8 d5:2 b4:2|d5:2 c5:2 a4:2 c5:2 a4:4 f#4:4|g4:12 d4:4"},
     {NF_FALL, NF_LIGHT, NF_RUN}, {BF_RIDE, BF_RUN}, PF_KNOCK, BT_RIDE},

    {"The Dry Side of the River", 11, 1, KD_RIDE, 104,
     {{"m", "b", "b", 'a', "x b2 f#3 b3 d4 f#4"},
      {"", "a", "a", 'm', "x a2 e3 a3 c#4 e4"},
      {"", "g", "g", 'l', "g2 b2 d3 g3 b3 g4"},
      {"", "f#", "f#", 'p', "f#2 c#3 f#3 a#3 c#4 f#4"},
      {"", "d", "d", 'i', "x a2 d3 a3 d4 f#4"},
      {"m", "e", "e", 'd', "e2 b2 e3 g3 b3 e4"}},
     {"00112233", "44115533", "00230023"},
     {"f#5:8 e5:4 d5:4|c#5:4 b4:12|e5:8 d5:4 c#5:4|b4:4 a4:12|d5:8 c#5:4 b4:4|a4:4 g4:12|f#4:4 a#4:4 c#5:4 e5:4|f#5:12 -:4",
      "a4:4 d5:4 f#5:8|e5:4 d5:4 a4:8|c#5:4 e5:4 a5:8|g5:2 f#5:2 e5:12|g5:8 f#5:4 e5:4|b4:4 e5:4 g5:8|f#5:12 e5:4|c#5:8 a#4:8",
      "d5:16|=:16|c#5:16|=:8 e5:8|b4:16|d5:16|c#5:16|a#4:16",
      "-:16|-:8 f#5:2 e5:2 d5:2 b4:2|-:16|-:8 e5:2 d5:2 c#5:2 a4:2|-:16|-:8 d5:2 c#5:2 b4:2 g4:2|-:16|-:4 c#5:2 e5:2 f#5:4 e5:2 c#5:2",
      "b2:4 f#3:4 b3:4 a3:2 f#3:2|b3:12 f#3:4|g2:4 d3:4 g3:4 b2:4|f#2:4 c#3:4 f#3:4 a#3:4",
      "f#5:6 g5:2 f#5:2 e5:2 d5:4|c#5:2 d5:2 b4:12|e5:6 f#5:2 e5:2 d5:2 c#5:4|b4:2 c#5:2 a4:12|d5:6 e5:2 d5:2 c#5:2 b4:4|a4:2 b4:2 g4:8 b4:4|a#4:4 c#5:4 e5:4 g5:4|f#5:8 e5:2 c#5:2 a#4:4"},
     {NF_ROLL, NF_LIGHT, NF_GALLOP}, {BF_RIDE, BF_BOLERO}, PF_STAB, BT_CANTER},

    {"A Horse Called Tuesday", 4, 1, KD_RIDE, 108,
     {{"m", "e", "e", 'd', "e2 b2 e3 g3 b3 e4"},
      {"", "a", "a", 'm', "x a2 e3 a3 c#4 e4"},
      {"", "g", "g", 'i', "g2 b2 d3 g3 b3 g4"},
      {"", "d", "d", 'i', "x a2 d3 a3 d4 f#4"},
      {"", "c", "c", 'l', "x c3 e3 g3 c4 e4"},
      {"m", "b", "b", 'a', "x b2 f#3 b3 d4 f#4"}},
     {"01012310", "44223355", "01010101"},
     {"b4:4 e5:4 d5:2 b4:2 g4:4|a4:4 c#5:4 e5:8|b4:4 e5:4 g5:2 f#5:2 e5:4|c#5:4 a4:12|b4:4 d5:4 g5:8|f#5:2 e5:2 d5:4 a4:8|c#5:4 e5:4 c#5:4 a4:4|b4:4 e5:12",
      "e5:6 d5:2 c5:8|g4:4 c5:4 e5:8|d5:6 c5:2 b4:8|g4:4 b4:4 d5:8|f#5:6 e5:2 d5:8|a4:4 d5:4 f#5:8|f#5:4 d5:4 b4:8|b4:4 d5:4 f#5:8",
      "g4:16|=:16|=:16|a4:16|b4:16|a4:16|=:16|g4:16",
      "-:16|-:16|-:16|-:8 e5:2 g5:2 e5:2 c#5:2|-:16|-:8 f#5:2 e5:2 d5:4|-:16|-:8 g5:2 e5:2 d5:2 b4:2",
      "e2:4 b2:4 e3:2 d3:2 b2:4|a2:4 e3:4 c#3:2 b2:2 a2:4|e2:4 b2:4 e3:2 g3:2 e3:4|a2:4 c#3:4 e3:4 c#3:4",
      "b4:2 d5:2 e5:4 g5:2 e5:2 b4:4|a4:2 b4:2 c#5:4 e5:6 c#5:2|b4:2 d5:2 e5:2 f#5:2 g5:4 e5:4|c#5:2 e5:2 a5:8 e5:4|g5:4 d5:2 e5:2 d5:2 b4:2 g4:4|a4:4 d5:4 f#5:8|e5:2 c#5:2 a4:4 c#5:4 e5:4|b4:4 e5:12"},
     {NF_WIDE, NF_PULSE, NF_GALLOP}, {BF_TWO, BF_RIDE2}, PF_KNOCK, BT_CANTER},

    /* ---- marches */
    {"Nobody Salutes", 9, 1, KD_MARCH, 104,
     {{"m", "a", "a", 'a', "x a2 e3 a3 c4 e4"},
      {"7", "e", "e", 'p', "e2 b2 e3 g#3 d4 e4"},
      {"m", "d", "d", 'd', "x a2 d3 a3 d4 f4"},
      {"", "g", "g", 'm', "g2 b2 d3 g3 b3 g4"},
      {"", "c", "c", 'i', "x c3 e3 g3 c4 e4"},
      {"", "f", "f", 'l', "f2 c3 f3 a3 c4 f4"}},
     {"00205410", "44335011", "03510351"},
     {"e4:4 a4:6 b4:2 c5:4|b4:3 a4:1 e5:12|d5:4 f5:6 e5:2 d5:4|e5:3 c5:1 a4:12|a4:4 c5:6 d5:2 c5:4|g4:3 a4:1 c5:4 e5:8|d5:6 c5:2 b4:4 g#4:4|a4:12 -:4",
      "e5:4 g5:6 f5:2 e5:4|d5:3 e5:1 c5:12|d5:4 g5:6 e5:2 d5:4|c5:3 d5:1 b4:12|c5:4 f5:6 e5:2 c5:4|b4:3 c5:1 a4:12|b4:4 e5:4 g#5:8|e5:12 -:4",
      "c5:16|=:8 b4:8|a4:16|c5:16|a4:16|g4:16|g#4:16|a4:16",
      "-:16|-:8 a5:3 e5:1 c5:4|-:16|-:8 e5:3 d5:1 c5:4|-:16|-:16|-:16|-:4 a4:3 b4:1 c5:4 e5:4",
      "a2:4 e3:4 a2:4 e3:4|g2:4 d3:4 g2:4 b2:4|f2:4 c3:4 f2:4 a2:4|e2:4 b2:4 e3:4 g#2:4",
      "e4:3 a4:1 a4:4 b4:3 c5:1 d5:4|e5:3 d5:1 c5:4 e5:8|f5:3 e5:1 d5:4 f5:3 g5:1 a5:4|e5:3 d5:1 c5:4 a4:8|c5:3 a4:1 f4:4 a4:3 c5:1 f5:4|e5:3 d5:1 c5:4 g4:8|b4:3 d5:1 e5:4 d5:3 b4:1 g#4:4|a4:8 e4:4 -:4"},
     {NF_BARE, NF_TROT, NF_MARCH}, {BF_TWO, BF_MARCH}, PF_STAB, BT_MARCH},

    {"Gold in the Flour Sack", 5, 0, KD_MARCH, 108,
     {{"", "f", "f", 'i', "f2 c3 f3 a3 c4 f4"},
      {"7", "c", "c", 'm', "x c3 e3 bb3 c4 g4"},
      {"", "bb", "bb", 'l', "x bb2 f3 bb3 d4 f4"},
      {"m", "d", "d", 'a', "x a2 d3 a3 d4 f4"},
      {"m", "g", "g", 'd', "g2 d3 g3 bb3 d4 g4"},
      {"7", "a", "a", 'p', "x a2 e3 g3 c#4 e4"}},
     {"00203410", "33554411", "03210321"},
     {"c5:3 a4:1 f4:4 a4:4 c5:4|f5:8 e5:2 d5:2 c5:4|d5:3 bb4:1 f4:4 bb4:4 d5:4|c5:8 a4:8|d5:3 e5:1 f5:4 d5:4 a4:4|bb4:4 d5:4 g5:8|e5:3 d5:1 c5:4 bb4:4 g4:4|f4:12 -:4",
      "f5:6 e5:2 d5:8|a4:4 d5:4 f5:8|e5:6 d5:2 c#5:8|a4:4 c#5:4 e5:8|d5:6 c5:2 bb4:8|g4:4 bb4:4 d5:8|e5:4 g5:12|f5:2 e5:2 d5:4 c5:4 bb4:4",
      "a4:16|=:16|bb4:16|a4:16|f4:16|g4:16|=:8 e4:8|f4:16",
      "-:16|-:16|-:16|-:8 c5:3 d5:1 f5:4|-:16|-:12 bb4:2 d5:2|-:16|-:4 c5:3 a4:1 c5:4 f5:4",
      "f2:4 c3:4 a2:4 c3:4|d3:4 a2:4 f2:4 a2:4|bb2:4 f3:4 d3:4 bb2:4|c3:4 g2:4 e2:4 g2:4",
      "c5:3 d5:1 c5:2 a4:2 f4:4 c5:4|f5:3 g5:1 f5:2 e5:2 d5:4 c5:4|d5:3 f5:1 d5:2 bb4:2 f4:4 d5:4|c5:3 bb4:1 a4:4 c5:8|d5:3 f5:1 a5:4 f5:2 e5:2 d5:4|bb4:3 d5:1 g5:4 f5:2 d5:2 bb4:4|c5:3 e5:1 g5:4 e5:2 d5:2 c5:4|f5:4 c5:4 f4:4 -:4"},
     {NF_FALL, NF_TROT, NF_MARCH}, {BF_TWO, BF_MARCH}, PF_STAB, BT_MARCH2},

    /* ---- standoffs */
    {"Who Blinks", 2, 1, KD_STAND, 66,
     {{"m", "d", "d", 'a', "x a2 d3 a3 d4 f4"},
      {"m", "g", "g", 'd', "g2 d3 g3 bb3 d4 g4"},
      {"7", "a", "a", 'p', "x a2 e3 g3 c#4 e4"},
      {"", "bb", "bb", 'l', "x bb2 f3 bb3 d4 f4"},
      {"", "c", "c", 'm', "x c3 e3 g3 c4 e4"},
      {"", "f", "f", 'i', "f2 c3 f3 a3 c4 f4"}},
     {"00103420", "55441122", "00320032"},
     {"d4:4 a4:12|a4~:4 f4:4 e4:4 d4:4|g4:4 d5:12|d5~:4 c5:4 a4:8|bb4:4 d5:4 f5:8|e5~:4 d5:4 c5:4 g4:4|a4:4 c#5:4 e5:8|d5:16",
      "f5:12 e5:4|c5:12 f5:4|g5:12 f5~:4|e5:8 c5:8|bb4:4 d5:4 g5:8|f5~:4 d5:4 bb4:8|a4:4 c#5:4 e5:4 g5:4|a5:12 -:4",
      "f5:16|=:16|g5:16|f5:16|=:8 d5:8|e5:16|g5:8 e5:8|f5:16",
      "-:8 d5:2 f5:2 a5:4|-:16|-:8 bb4:2 d5:2 g5:4|-:8 f5:4 e5:4|-:16|-:16|-:16|-:4 a4:4 d5:4 f5:4",
      "d3:12 a2:4|d3:4 f3:4 e3:4 d3:4|bb2:12 f3:4|a2:8 c#3:4 e3:4",
      "d4:2 f4:2 a4:8 bb4:2 a4:2|a4~:4 g4:2 f4:2 e4:2 f4:2 d4:4|g4:2 bb4:2 d5:8 e5:2 d5:2|d5~:4 c5:2 bb4:2 a4:8|bb4:2 c5:2 d5:4 f5:6 d5:2|e5~:4 g5:4 e5:2 d5:2 c5:4|c#5:2 d5:2 e5:4 g5:8|f5:4 e5:2 d5:2 a4:8"},
     {NF_TICK, NF_SLOW, NF_ROLLS}, {BF_TOLL, BF_BOLERO}, PF_STAB, BT_BOLERO},

    {"The Clock Has One Hand", 4, 1, KD_STAND, 60,
     {{"m", "e", "e", 'a', "e2 b2 e3 g3 b3 e4"},
      {"", "f", "f", 'l', "f2 c3 f3 a3 c4 f4"},
      {"", "d", "d", 'm', "x a2 d3 a3 d4 f#4"},
      {"", "c", "c", 'l', "x c3 e3 g3 c4 e4"},
      {"7", "b", "b", 'p', "x b2 d#3 a3 b3 f#4"},
      {"m", "a", "a", 'd', "x a2 e3 a3 c4 e4"}},
     {"00103540", "33225544", "00140014"},
     {"b4:12 c5:2 b4:2|e4:4 g4:12|c5:12 d5:2 c5:2|b4:4 g4:12|e5:8 d5:4 c5:4|e5:4 a5:12|f#5:6 e5:2 d#5:4 b4:4|e5:16",
      "g5:12 e5:4|c5:4 e5:4 g5:8|f#5:12 e5:4|d5:4 f#5:4 a5:8|a5:6 g5:2 e5:8|c5:4 e5:4 a5:8|a5:4 f#5:4 d#5:8|b4:4 d#5:4 f#5:8",
      "g4:16|b4:16|a4:16|b4:16|g4:16|c5:16|a4:16|g4:16",
      "-:8 e5:4 b4:4|-:8 g5:4 e5:4|-:8 f5:4 c5:4|-:8 e5:4 b4:4|-:16|-:16|-:16|-:4 b4:4 g4:4 e4:4",
      "e3:6 b2:2 e2:8|e3:6 g3:2 f#3:4 e3:4|f2:6 c3:2 f3:8|b2:6 f#3:2 d#3:4 b2:4",
      "b4:8 e5:4 c5:2 b4:2|g4:4 e4:4 g4:4 b4:4|c5:8 f5:4 d5:2 c5:2|b4:4 g4:4 e4:8|e5:6 g5:2 e5:4 c5:4|a5:6 g5:2 e5:4 c5:4|b4:4 d#5:4 f#5:4 a5:4|g5:4 f#5:4 e5:8"},
     {NF_TICK, NF_BARE, NF_ROLLS}, {BF_TOLL, BF_LOW}, PF_STAB, BT_TOLL},

    {"Stand in the Road", 7, 1, KD_STAND, 76,
     {{"m", "g", "g", 'h', "g2 d3 g3 bb3 d4 g4"},
      {"", "eb", "eb", 'l', "x bb2 eb3 bb3 eb4 g4"},
      {"7", "d", "d", 'p', "x a2 d3 a3 c4 f#4"},
      {"m", "c", "c", 'd', "x c3 g3 c4 eb4 g4"},
      {"", "bb", "bb", 'i', "x bb2 f3 bb3 d4 f4"},
      {"", "f", "f", 'm', "f2 c3 f3 a3 c4 f4"}},
     {"00331520", "44553322", "00120012"},
     {"g4:6 a4:2 bb4:8|d5:12 bb4:4|c5:6 d5:2 eb5:8|g5:12 eb5:4|g5:6 f5:2 eb5:4 bb4:4|a4:4 c5:4 f5:8|f#5:8 eb5:4 d5:4|d5:4 g4:12",
      "f5:10 eb5:2 d5:4|bb4:4 d5:4 f5:8|f5:4 a5:12|g5:4 f5:4 c5:8|eb5:10 d5:2 c5:4|g4:4 c5:4 eb5:8|d5:4 f#5:4 a5:8|a5:4 g5:2 f#5:2 d5:8",
      "bb4:16|=:16|c5:16|=:16|bb4:16|c5:16|=:8 a4:8|bb4:16",
      "-:8 g5:2 f#5:2 d5:4|-:16|-:8 g5:2 f5:2 eb5:4|-:16|-:16|-:8 a5:2 g5:2 f5:4|-:16|-:8 d5:2 bb4:2 a4:2 g4:2",
      "g2:2 d3:2 g3:4 d3:4 bb2:4|g2:2 d3:2 g3:4 bb3:4 g3:4|eb3:2 bb2:2 eb3:4 g3:4 eb3:4|d3:2 a2:2 d3:4 f#3:4 a3:4",
      "g4:4 bb4:2 a4:2 g4:2 a4:2 bb4:4|d5:6 eb5:2 d5:4 bb4:4|c5:4 eb5:2 d5:2 c5:2 d5:2 eb5:4|g5:6 a5:2 g5:4 eb5:4|g5:4 bb4:4 eb5:4 g5:4|f5:6 eb5:2 c5:4 a4:4|d5:4 f#5:4 a5:4 eb5:2 d5:2|bb4:2 a4:2 g4:12"},
     {NF_ROLL, NF_BOLERO, NF_ROLLS}, {BF_LOW, BF_BOLERO}, PF_KNOCK, BT_BOLERO},

    {"Flies on the Window", 9, 1, KD_STAND, 62,
     {{"m", "a", "a", 'a', "x a2 e3 a3 c4 e4"},
      {"", "bb", "bb", 'l', "x bb2 f3 bb3 d4 f4"},
      {"m", "g", "g", 'd', "g2 d3 g3 bb3 d4 g4"},
      {"", "f", "f", 'l', "f2 c3 f3 a3 c4 f4"},
      {"7", "e", "e", 'p', "e2 b2 e3 g#3 d4 e4"},
      {"m", "d", "d", 'd', "x a2 d3 a3 d4 f4"}},
     {"00103540", "33225544", "00140014"},
     {"e5:12 f5:2 e5:2|c5:4 a4:12|d5:12 e5:2 d5:2|c5:4 a4:12|a4:4 c5:4 f5:8|a5:8 f5:4 d5:4|e5:6 d5:2 b4:4 g#4:4|a4:16",
      "a5:12 f5:4|c5:4 f5:4 a5:8|g5:12 d5:4|bb4:4 d5:4 g5:8|f5:12 e5:4|d5:4 f5:4 a5:8|g#5:12 e5:4|b4:4 d5:4 g#5:8",
      "c5:16|=:16|d5:16|c5:16|a4:16|=:16|g#4:16|a4:16",
      "-:4 a4:4 c5:8|-:8 e5:2 d5:2 c5:4|-:4 bb4:4 f5:8|-:8 e5:2 d5:2 c5:4|-:16|-:16|-:16|-:4 e5:4 c5:4 a4:4",
      "a2:4 a2:8 e3:4|a2:4 c3:4 b2:4 a2:4|bb2:4 bb2:8 f2:4|e2:4 g#2:4 b2:4 e3:4",
      "e5:6 a5:2 e5:4 f5:2 e5:2|c5:4 a4:6 b4:2 c5:4|d5:6 f5:2 d5:4 e5:2 d5:2|c5:4 a4:4 e4:8|a4:2 c5:2 f5:4 a5:8|f5:6 e5:2 d5:4 a4:4|b4:4 e5:4 g#5:4 e5:4|a5:4 e5:4 c5:2 b4:2 a4:4"},
     {NF_BARE, NF_SLOW, NF_ROLLS}, {BF_TOLL, BF_LOW}, PF_STAB, BT_TOLL},

    /* ---- laments */
    {"Her Shawl on the Gate", 9, 1, KD_LAMENT, 66,
     {{"m", "a", "a", 'a', "x a2 e3 a3 c4 e4"},
      {"m", "d", "d", 'd', "x a2 d3 a3 d4 f4"},
      {"", "g", "g", 'm', "g2 b2 d3 g3 b3 g4"},
      {"", "c", "c", 'i', "x c3 e3 g3 c4 e4"},
      {"", "f", "f", 'l', "f2 c3 f3 a3 c4 f4"},
      {"7", "e", "e", 'p', "e2 b2 e3 g#3 d4 e4"}},
     {"01234150", "33224155", "02450245"},
     {"e4:4 c5:8 b4:4|a4:12 f4:4|d4:4 b4:8 a4:4|g4:12 -:4|a4:4 f5:8 e5:4|d5:12 a4:4|b4:4 g#4:4 e5:4 d5:4|c5:8 a4:8",
      "g4:4 e5:12|d5:4 c5:4 g4:8|b4:4 d5:12|c5:4 b4:4 g4:8|a4:4 c5:4 f5:8|f5:4 e5:4 d5:4 a4:4|b4:4 e5:12|d5:4 b4:4 g#4:8",
      "c5:16|d5:16|b4:16|c5:16|=:16|a4:16|g#4:16|a4:16",
      "-:16|-:8 d5:2 f5:2 e5:4|-:16|-:8 e5:2 g5:2 e5:4|-:16|-:4 f5:4 e5:4 d5:4|-:16|-:8 e5:4 c5:4",
      "a2:8 e3:4 a3:4|g3:12 d3:4|f3:8 c3:4 f3:4|e3:12 b2:4",
      "e4:4 c5:6 d5:2 b4:4|a4:6 g4:2 f4:4 a4:4|d4:4 b4:6 c5:2 a4:4|g4:4 c5:4 e5:8|a4:4 f5:6 g5:2 e5:4|d5:6 e5:2 d5:4 a4:4|g#4:4 b4:4 e5:4 d5:4|c5:6 b4:2 a4:8"},
     {NF_WIDE, NF_SLOW, NF_SLOW}, {BF_LONG, BF_TWO}, PF_STAB, BT_HUSH},

    {"A Chair Left Empty", 11, 1, KD_LAMENT, 62,
     {{"m", "b", "b", 'a', "x b2 f#3 b3 d4 f#4"},
      {"", "g", "g", 'l', "g2 b2 d3 g3 b3 g4"},
      {"", "d", "d", 'i', "x a2 d3 a3 d4 f#4"},
      {"", "a", "a", 'm', "x a2 e3 a3 c#4 e4"},
      {"m", "e", "e", 'd', "e2 b2 e3 g3 b3 e4"},
      {"7", "f#", "f#", 'p', "f#2 c#3 e3 a#3 c#4 f#4"}},
     {"01234150", "22331155", "01230123"},
     {"f#4:6 b4:2 d5:8|c#5:2 b4:2 g4:12|f#4:6 a4:2 f#5:8|e5:2 c#5:2 a4:12|g4:6 b4:2 g5:8|f#5:2 d5:2 b4:12|c#5:6 e5:2 c#5:4 a#4:4|b4:16",
      "d5:8 a4:4 d5:4|f#5:12 e5:4|e5:8 c#5:4 a4:4|c#5:4 e5:4 a5:8|g5:8 f#5:4 d5:4|b4:4 d5:4 g5:8|f#5:12 e5:4|c#5:8 a#4:8",
      "d5:16|=:16|a4:16|c#5:16|b4:16|d5:16|c#5:8 a#4:8|b4:16",
      "-:16|-:8 d5:4 g5:4|-:16|-:8 c#5:4 e5:4|-:16|-:8 b4:4 d5:4|-:16|-:4 f#5:4 d5:4 b4:4",
      "b2:8 f#3:4 d3:4|g2:8 d3:4 g3:4|d3:8 a3:4 f#3:4|a2:8 e3:4 c#3:4",
      "f#4:4 b4:2 c#5:2 d5:4 f#5:4|d5:2 b4:2 g4:8 b4:4|a4:4 d5:2 e5:2 f#5:8|e5:2 c#5:2 a4:4 c#5:4 e5:4|g5:4 f#5:2 e5:2 b4:8|d5:2 b4:2 g4:4 b4:4 d5:4|e5:6 c#5:2 a#4:4 c#5:4|d5:4 c#5:4 b4:8"},
     {NF_ROLL, NF_SLOW, NF_SLOW}, {BF_LONG, BF_TWO}, PF_STAB, BT_HUSH},

    {"Nobody Rang the Bell", 2, 1, KD_LAMENT, 70,
     {{"m", "d", "d", 'd', "x a2 d3 a3 d4 f4"},
      {"", "g", "g", 'm', "g2 b2 d3 g3 b3 g4"},
      {"m", "a", "a", 'a', "x a2 e3 a3 c4 e4"},
      {"", "f", "f", 'l', "f2 c3 f3 a3 c4 f4"},
      {"", "c", "c", 'i', "x c3 e3 g3 c4 e4"}},
     {"01023410", "33441122", "01020102"},
     {"d5:10 c5:2 a4:4|b4:12 g4:4|a4:10 g4:2 f4:4|e4:12 -:4|f4:4 a4:4 c5:8|e5:10 d5:2 c5:4|b4:4 d5:4 g4:8|a4:16",
      "c5:4 f5:12|e5:4 c5:4 a4:8|g4:4 e5:12|d5:4 c5:4 g4:8|d5:4 g5:12|f5:4 d5:4 b4:8|c5:4 e5:4 a5:8|g5:4 e5:4 c5:8",
      "f5:16|d5:16|f5:16|e5:16|a4:16|g4:16|b4:16|d5:16",
      "-:16|-:8 d5:2 e5:2 g5:4|-:16|-:4 c5:2 d5:2 e5:4 c5:4|-:16|-:16|-:16|-:4 d5:4 f5:4 e5:4",
      "d3:8 a2:4 d3:4|g2:8 d3:4 b2:4|d3:8 f3:4 e3:4|a2:12 e3:4",
      "d5:6 e5:2 d5:2 c5:2 a4:4|b4:6 a4:2 b4:4 g4:4|a4:6 b4:2 a4:2 g4:2 f4:4|e4:8 a4:4 c5:4|f4:2 a4:2 c5:4 f5:8|e5:6 f5:2 e5:2 d5:2 c5:4|d5:4 b4:4 g4:4 b4:4|a4:12 -:4"},
     {NF_WIDE, NF_SLOW, NF_PULSE}, {BF_LONG, BF_TWO}, PF_STAB, BT_HUSH},

    /* ---- waltzes */
    {"Supper on the Long Table", 7, 0, KD_WALTZ, 104,
     {{"", "g", "g", 'i', "g2 b2 d3 g3 b3 g4"},
      {"", "c", "c", 'l', "x c3 e3 g3 c4 e4"},
      {"7", "d", "d", 'm', "x a2 d3 a3 c4 f#4"},
      {"m", "e", "e", 'a', "e2 b2 e3 g3 b3 e4"},
      {"m", "a", "a", 'd', "x a2 e3 a3 c4 e4"}},
     {"00114200", "33114422", "00420042"},
     {"d5:8 b4:4|g4:8 d4:4|e4:4 g4:4 c5:4|e5:12|c5:8 a4:4|f#4:4 a4:4 d5:4|b4:8 a4:4|g4:12",
      "e5:8 d5:4|b4:4 d5:4 e5:4|g5:8 e5:4|c5:4 d5:4 e5:4|a5:8 g5:4|e5:4 c5:4 a4:4|d5:4 f#5:4 e5:4|d5:4 c5:4 a4:4",
      "b4:12|=:12|c5:12|g4:12|a4:12|c5:12|b4:8 c5:4|b4:12",
      "-:12|-:12|-:12|-:4 g5:2 e5:2 c5:4|-:12|-:12|-:12|-:4 b4:2 d5:2 g5:4",
      "g2:4 d3:4 b2:4|g2:4 b2:4 d3:4|a2:4 e3:4 c3:4|d3:4 a2:4 f#2:4",
      "d5:6 e5:2 d5:2 b4:2|g4:4 a4:2 b4:2 d5:4|e5:4 d5:2 c5:2 g4:4|c5:2 d5:2 e5:8|c5:4 e5:4 a4:4|f#4:2 g4:2 a4:4 d5:4|b4:4 d5:2 c5:2 b4:2 a4:2|g4:12"},
     {NF3_PICK, NF3_WALTZ, NF3_SWAY}, {BF3_ONE, BF3_TWO}, PF_NONE, BT3_BRUSH},

    {"Lanterns for the Wedding", 0, 0, KD_WALTZ, 112,
     {{"", "c", "c", 'i', "x c3 e3 g3 c4 e4"},
      {"", "f", "f", 'l', "f2 c3 f3 a3 c4 f4"},
      {"7", "g", "g", 'm', "g2 b2 d3 g3 b3 f4"},
      {"m", "a", "a", 'a', "x a2 e3 a3 c4 e4"},
      {"m", "d", "d", 'd', "x a2 d3 a3 d4 f4"},
      {"7", "e", "e", 'p', "e2 b2 e3 g#3 d4 e4"}},
     {"00113420", "33551022", "03420342"},
     {"g4:4 e5:6 d5:2|c5:4 g4:8|a4:4 f5:6 e5:2|d5:4 c5:8|c5:4 e5:4 a5:4|g5:2 f5:2 d5:4 a4:4|b4:4 d5:6 b4:2|c5:12",
      "a4:4 c5:4 e5:4|=:8 c5:4|b4:4 d5:4 e5:4|g#5:8 e5:4|a5:4 f5:4 c5:4|g5:4 e5:4 c5:4|d5:4 f5:4 e5:4|d5:8 b4:4",
      "e5:12|=:12|f5:12|a4:12|c5:12|f5:12|d5:12|e5:12",
      "-:12|-:6 e5:2 g5:2 e5:2|-:12|-:6 a5:2 f5:2 c5:2|-:12|-:12|-:12|-:4 g5:2 e5:2 c5:4",
      "c3:4 g3:4 e3:4|a2:4 e3:4 c3:4|d3:4 a3:4 f3:4|g2:4 d3:4 b2:4",
      "g4:2 c5:2 e5:4 f5:2 d5:2|c5:2 d5:2 c5:2 a4:2 g4:4|a4:2 c5:2 f5:4 g5:2 e5:2|d5:2 e5:2 d5:2 b4:2 c5:4|e5:4 a5:4 e5:4|f5:2 e5:2 d5:2 f5:2 a5:4|g5:4 f5:2 d5:2 b4:4|c5:8 g4:4"},
     {NF3_PICK, NF3_WALTZ, NF3_FULL}, {BF3_ONE, BF3_WALK}, PF_NONE, BT3_DANCE},

    {"Half the Town Can Dance", 2, 1, KD_WALTZ, 120,
     {{"m", "d", "d", 'a', "x a2 d3 a3 d4 f4"},
      {"m", "g", "g", 'd', "g2 d3 g3 bb3 d4 g4"},
      {"7", "a", "a", 'p', "x a2 e3 g3 c#4 e4"},
      {"", "f", "f", 'i', "f2 c3 f3 a3 c4 f4"},
      {"", "c", "c", 'm', "x c3 e3 g3 c4 e4"},
      {"", "bb", "bb", 'l', "x bb2 f3 bb3 d4 f4"}},
     {"00115220", "33445522", "00520052"},
     {"a4:4 d5:4 f5:4|e5:2 d5:2 a4:8|g4:4 bb4:4 d5:4|c5:2 bb4:2 g4:8|f4:4 bb4:4 d5:4|e5:4 c#5:4 a4:4|bb4:2 a4:2 g4:4 e4:4|f4:4 d4:8",
      "c5:4 f5:4 a5:4|g5:2 f5:2 c5:8|c5:4 e5:4 g5:4|f5:2 e5:2 c5:8|bb4:4 d5:4 f5:4|e5:2 d5:2 bb4:8|a4:4 c#5:4 e5:4|g5:4 e5:4 c#5:4",
      "f5:12|=:12|d5:12|=:12|=:12|c#5:12|=:12|d5:12",
      "-:12|-:6 d5:2 f5:2 a5:2|-:12|-:6 g5:2 d5:2 bb4:2|-:12|-:12|-:12|-:4 a4:2 d5:2 f5:4",
      "d3:4 a3:4 f3:4|d3:4 a2:4 d3:4|bb2:4 f3:4 d3:4|a2:4 e3:4 c#3:4",
      "a4:2 d5:2 f5:4 e5:2 d5:2|a4:2 bb4:2 a4:4 f4:4|g4:2 bb4:2 d5:4 g5:4|f5:2 d5:2 bb4:4 g4:4|f4:2 bb4:2 d5:4 f5:4|e5:2 f5:2 e5:2 c#5:2 a4:4|bb4:2 a4:2 g4:2 e4:2 c#4:4|d4:4 f4:2 e4:2 d4:4"},
     {NF3_PICK, NF3_SWAY, NF3_ROLL}, {BF3_TWO, BF3_WALK}, PF_NONE, BT3_DANCE},

    /* ---- trots */
    {"The Mule Knows the Way", 0, 0, KD_TROT, 100,
     {{"", "c", "c", 'i', "x c3 e3 g3 c4 e4"},
      {"7", "g", "g", 'm', "g2 b2 d3 g3 b3 f4"},
      {"7", "a", "a", 'm', "x a2 e3 g3 c#4 e4"},
      {"7", "d", "d", 'm', "x a2 d3 a3 c4 f#4"},
      {"", "f", "f", 'l', "f2 c3 f3 a3 c4 f4"}},
     {"00223100", "44003311", "02310231"},
     {"e4:2 -:2 g4:2 -:2 c5:2 b4:2 c5:4|g4:2 -:2 e4:2 -:2 g4:4 -:4|c#5:2 -:2 e5:2 -:2 a4:2 g4:2 a4:4|e4:2 -:2 g4:2 -:2 a4:4 -:4|"
      "f#4:2 a4:2 c5:2 a4:2 d5:4 c5:4|b4:2 g4:2 d4:2 g4:2 f4:4 d4:4|e4:2 -:2 g4:2 -:2 c5:2 d5:2 e5:4|c5:4 -:12",
      "a4:2 c5:2 f5:4 e5:2 d5:2 c5:4|a4:4 -:4 c5:4 -:4|g4:2 c5:2 e5:4 d5:2 c5:2 g4:4|e4:4 -:4 g4:4 -:4|"
      "f#4:2 a4:2 d5:4 c5:2 a4:2 f#4:4|a4:4 -:4 d5:4 -:4|b4:2 d5:2 g5:4 f5:2 d5:2 b4:4|g4:4 -:4 g4:2 a4:2 b4:4",
      "g4:8 -:8|e4:8 -:8|g4:8 -:8|e4:8 -:8|f#4:8 -:8|f4:8 -:8|e4:8 -:8|=:4 -:12",
      "-:16|-:10 e5:2 g5:4|-:16|-:10 c#5:2 e5:4|-:16|-:16|-:16|-:6 g4:2 a4:2 b4:2 c5:4",
      "c3:4 g2:4 e2:4 g2:4|a2:4 e3:4 c#3:4 a2:4|d3:4 a2:4 f#2:4 a2:4|g2:4 d3:4 b2:4 g2:4",
      "e4:2 f4:2 g4:2 -:2 c5:2 d5:2 e5:4|c5:2 -:2 a4:2 -:2 g4:4 -:4|c#5:2 d5:2 e5:2 -:2 g5:2 e5:2 c#5:4|a4:2 -:2 g4:2 -:2 e4:4 -:4|f#4:2 a4:2 d5:2 c5:2 a4:2 c5:2 f#5:4|f5:2 d5:2 b4:2 g4:2 d5:4 b4:4|c5:2 -:2 e5:2 -:2 g5:2 f5:2 e5:4|c5:4 g4:4 c5:4 -:4"},
     {NF_BARE, NF_TROT, NF_HOP}, {BF_TWO, BF_WALK}, PF_NONE, BT_TROT},

    {"Beans Again", 9, 1, KD_TROT, 94,
     {{"m", "a", "a", 'h', "x a2 e3 a3 c4 e4"},
      {"7", "e", "e", 'p', "e2 b2 e3 g#3 d4 e4"},
      {"m", "d", "d", 'd', "x a2 d3 a3 d4 f4"},
      {"", "g", "g", 'm', "g2 b2 d3 g3 b3 g4"},
      {"", "c", "c", 'i', "x c3 e3 g3 c4 e4"}},
     {"00102010", "44332211", "02100210"},
     {"a4:2 c5:2 b4:2 g#4:2 a4:4 -:4|e4:4 -:4 e4:2 g#4:2 a4:4|b4:2 d5:2 c5:2 b4:2 g#4:4 -:4|a4:4 -:4 e4:4 -:4|"
      "f4:2 a4:2 d5:2 f5:2 e5:4 d5:4|c5:2 b4:2 c5:2 a4:2 e5:4 -:4|e5:2 d5:2 b4:2 g#4:2 e4:4 g#4:4|a4:4 -:12",
      "g4:2 -:2 c5:2 -:2 e5:4 d5:2 c5:2|g4:8 -:8|g4:2 -:2 b4:2 -:2 d5:4 c5:2 b4:2|g4:8 -:8|"
      "f5:4 e5:2 d5:2 a4:4 d5:4|f5:4 e5:2 d5:2 a4:8|g#4:4 b4:4 d5:4 e5:4|b4:4 g#4:4 e4:4 -:4",
      "c5:8 -:8|a4:8 -:8|g#4:8 -:8|a4:8 -:8|=:8 -:8|=:8 -:8|g#4:8 -:8|a4:4 -:12",
      "-:12 e5:4|-:16|-:12 b4:4|-:12 c5:4|-:16|-:16|-:16|-:6 e4:2 a4:2 b4:2 c5:4",
      "a2:4 e3:4 a2:4 e3:4|d3:4 a2:4 d3:4 a2:4|e2:4 b2:4 e3:4 g#2:4|a2:4 c3:4 b2:4 a2:4",
      "a4:2 b4:2 c5:2 a4:2 e5:4 -:4|c5:4 -:4 b4:2 g#4:2 a4:4|b4:2 g#4:2 b4:2 d5:2 e5:4 -:4|c5:4 -:4 a4:4 -:4|d5:2 f5:2 e5:2 d5:2 a4:4 f4:4|e4:2 a4:2 c5:2 b4:2 a4:4 -:4|g#4:2 b4:2 d5:2 e5:2 f5:4 e5:4|a4:4 -:2 e4:2 a4:4 -:4"},
     {NF_BARE, NF_TROT, NF_HOP}, {BF_TWO, BF_WALK}, PF_NONE, BT_SLY},
};
#define SONG_N NA(SONGS)
enum { SG_WATER, SG_FENCE, SG_FLAGS, SG_BREAKFAST, SG_RIVER, SG_TUESDAY, SG_SALUTE, SG_FLOUR, SG_BLINKS, SG_CLOCK, SG_ROAD, SG_FLIES,
       SG_SHAWL, SG_CHAIR, SG_BELL, SG_SUPPER, SG_LANTERNS, SG_TOWN, SG_MULE, SG_BEANS };

/* -------------------------------------------------------------- plans --- */
/* a part: what it is, its bars, its harmony, how many are playing (0 one or two .. 4 everybody: what the Players knob
 * stops at), who has the tune (the preset's first, second or third player, or nobody) and which tune; the nylon guitar
 * (1 picked, 2 strummed lightly, 3 strummed), the electric's figure (1 the theme's own, 2 low notes), the bass (1, 2),
 * the drums (1 lightly, 2, 3 with timpani and cymbals), the strings (1 low and soft, 2 a chord, 3 their own line, 4
 * with the tune), the choir (1 softly, 2, 3 with the tune), the bells (1 a phrase's start, 2 more) */
enum { NOB, L1, L2, L3 };
enum {
    X_ANS = 1,                                   /* somebody answers the tune where it holds a note */
    X_TWO = 2,                                   /* the tune in two parts */
    X_CRASH = 4,                                 /* a cymbal on its first beat */
    X_FILL = 8,                                  /* a fill at its end */
    X_SWELL = 16,                                /* a cymbal rolled up into the next part */
    X_STOP = 32,                                 /* everybody stops for its last bar */
    X_UP = 64,                                   /* from here on, a whole tone higher */
    X_OPT = 128,                                 /* only in a long tune */
    X_SHIVER = 256,                              /* the strings bow fast */
    X_BELL = 512,                                /* the tune on the bells, slowly (its long notes) */
    X_CUT = 1024,                                /* the first to go in a short one */
};
#define PARTS 13
typedef struct {
    uint8_t sec, bars, harm, force, who, tune, ny, rf, bs, dr, st, ch, be;
    uint16_t fl;
} part_t;
typedef struct {
    const char *name;
    uint8_t kinds;                               /* the kinds of theme it suits, a bit each */
    part_t p[PARTS];
} plan_t;
#define KB(k) (1 << (k))
#define KFAST (KB(KD_RIDE) | KB(KD_MARCH))
#define KSLOW (KB(KD_STAND) | KB(KD_LAMENT))
enum { PL_RIDER, PL_CREST, PL_ROLLCALL, PL_TWOUP, PL_STARE, PL_TOLL, PL_LAMENT, PL_HYMN, PL_TABLE, PL_DANCE, PL_TROT, PL_LATE, PL_CAMP, PL_N };
static const plan_t PLANS[PL_N] = {
    /*                                   who tune ny rf bs dr st ch be */
    {"one rider, then all of them", KFAST, {
        {S_INTRO,  4, H_R, 0, NOB, 0,    0, 1, 0, 0, 0, 0, 0, 0},
        {S_INTRO,  4, H_R, 1, NOB, 0,    2, 1, 0, 1, 0, 0, 0, X_FILL},
        {S_THEME,  8, H_A, 1, L1,  T_A,  2, 0, 1, 1, 0, 0, 0, 0},
        {S_THEME,  8, H_A, 2, L1,  T_A,  2, 2, 2, 2, 1, 0, 0, X_ANS | X_FILL},
        {S_BRIDGE, 8, H_B, 2, L2,  T_B,  2, 2, 2, 2, 2, 1, 0, X_SWELL},
        {S_THEME,  8, H_A, 3, L2,  T_A,  3, 2, 2, 2, 3, 1, 1, X_CRASH | X_OPT},
        {S_RIFF,   4, H_R, 2, NOB, 0,    2, 1, 1, 1, 0, 0, 1, X_FILL | X_CUT},
        {S_BRIDGE, 8, H_B, 3, L3,  T_B,  3, 2, 2, 2, 2, 2, 1, X_SWELL | X_STOP},
        {S_FULL,   8, H_A, 4, L3,  T_A,  3, 2, 2, 3, 4, 3, 2, X_CRASH | X_FILL},
        {S_FULL,   8, H_B, 4, L3,  T_B,  3, 2, 2, 3, 2, 3, 1, X_CRASH | X_OPT | X_SWELL},
        {S_FULL,   8, H_A, 4, L3,  T_A,  3, 2, 2, 3, 4, 3, 2, X_CRASH | X_TWO | X_OPT},
        {S_LAST,   8, H_A, 0, L1,  T_A,  1, 0, 0, 0, 0, 0, 0, 0},
    }},
    {"over the crest, and up a tone", KFAST, {
        {S_INTRO,  4, H_R, 0, NOB, 0,    3, 0, 0, 0, 0, 0, 0, 0},
        {S_INTRO,  4, H_R, 1, NOB, 0,    3, 1, 1, 1, 0, 0, 0, 0},
        {S_THEME,  8, H_A, 1, L1,  T_A,  2, 0, 2, 1, 0, 0, 0, X_FILL},
        {S_BRIDGE, 8, H_B, 2, L1,  T_B,  2, 2, 2, 2, 1, 0, 0, 0},
        {S_THEME,  8, H_A, 2, L2,  T_A,  2, 2, 2, 2, 2, 0, 1, X_ANS | X_FILL | X_OPT},
        {S_SOLO,   8, H_A, 1, L3,  T_A,  1, 0, 1, 0, 1, 0, 0, X_SWELL},
        {S_BRIDGE, 8, H_B, 3, L2,  T_B,  3, 2, 2, 2, 2, 2, 0, X_CRASH | X_FILL | X_OPT},
        {S_RIFF,   4, H_R, 3, NOB, 0,    3, 1, 2, 2, 0, 2, 1, X_SWELL | X_CUT},
        {S_FULL,   8, H_A, 4, L2,  T_A,  3, 2, 2, 3, 3, 3, 1, X_CRASH | X_FILL},
        {S_FULL,   8, H_A, 4, L3,  T_A,  3, 2, 2, 3, 4, 3, 2, X_UP | X_CRASH | X_STOP},
        {S_LAST,   8, H_A, 0, L1,  T_A,  1, 0, 0, 0, 0, 0, 0, 0},
    }},
    {"each in turn", KFAST, {
        {S_INTRO,  4, H_A, 0, L1,  T_A,  0, 0, 0, 0, 0, 0, 0, 0},
        {S_THEME,  8, H_A, 1, L1,  T_A,  1, 0, 1, 1, 0, 0, 0, X_FILL},
        {S_THEME,  8, H_A, 2, L2,  T_A,  2, 0, 2, 2, 1, 0, 0, X_ANS},
        {S_BRIDGE, 8, H_B, 2, L1,  T_B,  2, 2, 2, 2, 2, 0, 0, X_FILL},
        {S_RIFF,   4, H_R, 1, NOB, 0,    2, 1, 1, 1, 0, 0, 1, X_OPT},
        {S_THEME,  8, H_A, 3, L3,  T_A,  2, 2, 2, 2, 3, 1, 0, X_SWELL},
        {S_BRIDGE, 8, H_B, 4, L2,  T_B,  3, 2, 2, 3, 2, 3, 1, X_CRASH | X_FILL | X_OPT},
        {S_FULL,   8, H_A, 4, L3,  T_A,  3, 2, 2, 3, 4, 3, 2, X_CRASH},
        {S_THEME,  8, H_A, 1, L2,  T_A,  1, 0, 1, 1, 1, 0, 0, X_OPT},
        {S_LAST,   8, H_A, 0, L1,  T_A,  0, 0, 0, 0, 0, 0, 1, 0},
    }},
    {"two voices and a long build", KFAST, {
        {S_INTRO,  4, H_R, 0, NOB, 0,    1, 0, 0, 0, 0, 0, 1, 0},
        {S_THEME,  8, H_A, 1, L2,  T_A,  1, 0, 1, 0, 0, 0, 0, 0},
        {S_THEME,  8, H_A, 1, L1,  T_A,  2, 0, 2, 1, 0, 1, 0, X_ANS | X_FILL},
        {S_RIFF,   4, H_R, 2, NOB, 0,    2, 1, 2, 2, 1, 0, 0, X_OPT},
        {S_BRIDGE, 8, H_B, 3, L2,  T_B,  2, 2, 2, 2, 2, 1, 0, X_SWELL | X_FILL},
        {S_THEME,  8, H_A, 3, L1,  T_A,  3, 2, 2, 2, 3, 2, 1, X_TWO | X_CRASH},
        {S_SOLO,   8, H_B, 1, L3,  T_B,  1, 0, 1, 0, 1, 1, 0, X_SWELL | X_OPT},
        {S_FULL,   8, H_A, 4, L3,  T_A,  3, 2, 2, 3, 4, 3, 2, X_CRASH | X_FILL},
        {S_FULL,   8, H_B, 4, L1,  T_B,  3, 2, 2, 3, 4, 2, 1, X_CRASH | X_STOP | X_OPT},
        {S_THEME,  8, H_A, 1, L1,  T_A,  2, 0, 1, 1, 0, 0, 0, X_CUT},
        {S_LAST,   4, H_A, 0, L2,  T_A,  0, 0, 0, 0, 0, 0, 0, 0},
    }},
    {"the long stare", KB(KD_STAND), {
        {S_INTRO,  4, H_R, 0, NOB, 0,    1, 0, 0, 0, 0, 0, 1, 0},
        {S_RIFF,   4, H_R, 1, NOB, 0,    1, 1, 1, 0, 1, 0, 1, X_SHIVER | X_CUT},
        {S_THEME,  8, H_A, 1, L1,  T_A,  1, 0, 1, 1, 1, 0, 0, 0},
        {S_BRIDGE, 8, H_B, 2, L2,  T_B,  2, 2, 1, 1, 2, 1, 1, X_SWELL | X_OPT},
        {S_THEME,  8, H_A, 3, L2,  T_A,  2, 2, 2, 2, 2, 1, 1, X_ANS | X_STOP | X_OPT},
        {S_FULL,   8, H_B, 4, L3,  T_B,  3, 2, 2, 3, 2, 2, 1, X_CRASH | X_SWELL},
        {S_FULL,   8, H_A, 4, L3,  T_A,  3, 2, 2, 3, 4, 3, 2, X_CRASH},
        {S_LAST,   8, H_A, 0, L1,  T_A,  1, 0, 0, 0, 0, 0, 1, 0},
    }},
    {"bells first", KB(KD_STAND) | KB(KD_LAMENT), {
        {S_INTRO,  4, H_A, 0, NOB, T_A,  0, 0, 0, 0, 0, 0, 0, X_BELL},
        {S_THEME,  8, H_A, 1, L2,  T_A,  1, 0, 1, 0, 1, 0, 1, 0},
        {S_RIFF,   4, H_R, 2, NOB, 0,    1, 1, 1, 1, 1, 1, 1, X_SHIVER | X_SWELL | X_OPT},
        {S_BRIDGE, 8, H_B, 3, L1,  T_B,  2, 0, 2, 2, 2, 2, 0, X_SWELL | X_STOP},
        {S_FULL,   8, H_A, 4, L3,  T_A,  3, 2, 2, 3, 3, 3, 2, X_CRASH},
        {S_SOLO,   8, H_B, 1, L2,  T_B,  1, 0, 1, 0, 1, 0, 0, X_OPT},
        {S_LAST,   8, H_A, 0, L1,  T_A,  0, 0, 0, 0, 0, 0, 1, 0},
    }},
    {"a voice at the window", KSLOW, {
        {S_INTRO,  4, H_R, 0, NOB, 0,    1, 0, 0, 0, 0, 0, 0, 0},
        {S_THEME,  8, H_A, 1, L1,  T_A,  1, 0, 1, 0, 0, 0, 0, 0},
        {S_BRIDGE, 8, H_B, 2, L1,  T_B,  1, 0, 1, 0, 2, 0, 0, X_SWELL},
        {S_THEME,  8, H_A, 2, L2,  T_A,  2, 0, 2, 1, 3, 1, 0, X_ANS | X_OPT},
        {S_BRIDGE, 8, H_B, 3, L3,  T_B,  2, 0, 2, 2, 2, 2, 1, X_SWELL | X_OPT},
        {S_FULL,   8, H_A, 4, L3,  T_A,  3, 0, 2, 2, 4, 3, 1, X_CRASH},
        {S_LAST,   8, H_A, 0, L1,  T_A,  1, 0, 0, 0, 0, 0, 0, 0},
    }},
    {"strings, then the choir", KSLOW, {
        {S_INTRO,  4, H_A, 0, NOB, 0,    0, 0, 0, 0, 2, 0, 1, 0},
        {S_THEME,  8, H_A, 1, L1,  T_A,  1, 0, 1, 0, 1, 0, 0, 0},
        {S_SOLO,   8, H_A, 2, L2,  T_A,  1, 0, 1, 1, 3, 0, 1, X_OPT},
        {S_BRIDGE, 8, H_B, 3, L2,  T_B,  2, 0, 2, 1, 2, 2, 0, X_TWO | X_SWELL},
        {S_FULL,   8, H_A, 4, L3,  T_A,  2, 0, 2, 2, 4, 3, 1, X_CRASH},
        {S_FULL,   8, H_A, 4, L3,  T_A,  3, 0, 2, 3, 4, 3, 2, X_UP | X_CRASH | X_OPT},
        {S_LAST,   8, H_A, 1, L1,  T_A,  1, 0, 0, 0, 1, 0, 0, 0},
    }},
    {"round the table", KB(KD_WALTZ), {
        {S_INTRO,  4, H_R, 0, NOB, 0,    2, 0, 0, 0, 0, 0, 0, 0},
        {S_THEME,  8, H_A, 1, L1,  T_A,  2, 0, 1, 0, 0, 0, 0, 0},
        {S_THEME,  8, H_A, 1, L1,  T_A,  2, 0, 1, 1, 1, 0, 0, X_ANS},
        {S_BRIDGE, 8, H_B, 2, L2,  T_B,  2, 0, 2, 2, 2, 0, 0, X_FILL},
        {S_THEME,  8, H_A, 2, L2,  T_A,  3, 0, 2, 2, 3, 0, 0, X_ANS},
        {S_BRIDGE, 8, H_B, 3, L1,  T_B,  3, 0, 2, 2, 2, 1, 0, X_TWO | X_OPT},
        {S_SOLO,   8, H_A, 1, L3,  T_A,  1, 0, 1, 0, 1, 0, 0, X_CUT | X_SWELL},
        {S_FULL,   8, H_A, 4, L3,  T_A,  3, 0, 2, 3, 4, 3, 1, X_CRASH},
        {S_FULL,   8, H_B, 4, L2,  T_B,  3, 0, 2, 3, 2, 3, 0, X_FILL | X_OPT},
        {S_FULL,   8, H_A, 4, L3,  T_A,  3, 0, 2, 3, 4, 3, 2, X_CRASH | X_OPT},
        {S_THEME,  8, H_A, 1, L2,  T_A,  2, 0, 1, 1, 1, 0, 0, 0},
        {S_LAST,   8, H_A, 0, L1,  T_A,  1, 0, 0, 0, 0, 0, 0, 0},
    }},
    {"the dance fills up", KB(KD_WALTZ), {
        {S_INTRO,  4, H_A, 0, L1,  T_A,  0, 0, 0, 0, 0, 0, 0, 0},
        {S_INTRO,  4, H_R, 1, NOB, 0,    2, 1, 1, 1, 0, 0, 0, 0},
        {S_THEME,  8, H_A, 1, L2,  T_A,  2, 0, 1, 1, 0, 0, 0, X_FILL},
        {S_BRIDGE, 8, H_B, 2, L1,  T_B,  2, 0, 2, 2, 1, 1, 0, 0},
        {S_THEME,  8, H_A, 2, L2,  T_A,  3, 0, 2, 2, 2, 1, 0, X_TWO},
        {S_RIFF,   4, H_R, 1, NOB, 0,    2, 1, 1, 1, 0, 0, 1, X_OPT},
        {S_SOLO,   8, H_A, 2, L3,  T_A,  2, 0, 1, 1, 3, 0, 0, X_SWELL},
        {S_FULL,   8, H_B, 4, L2,  T_B,  3, 0, 2, 3, 2, 3, 1, X_CRASH},
        {S_FULL,   8, H_A, 4, L3,  T_A,  3, 0, 2, 3, 4, 3, 1, X_UP | X_CRASH},
        {S_FULL,   8, H_A, 4, L2,  T_A,  3, 0, 2, 3, 4, 2, 2, X_TWO | X_OPT},
        {S_THEME,  8, H_A, 1, L1,  T_A,  2, 0, 1, 0, 1, 0, 0, X_ANS},
        {S_LAST,   8, H_A, 0, L1,  T_A,  0, 0, 0, 0, 0, 0, 0, 0},
    }},
    {"a mule at its own pace", KB(KD_TROT) | KB(KD_MARCH), {
        {S_INTRO,  4, H_R, 0, NOB, 0,    0, 1, 0, 0, 0, 0, 0, 0},
        {S_INTRO,  4, H_R, 1, NOB, 0,    2, 1, 0, 1, 0, 0, 0, X_CUT},
        {S_THEME,  8, H_A, 1, L1,  T_A,  2, 0, 1, 1, 0, 0, 0, 0},
        {S_THEME,  8, H_A, 2, L2,  T_A,  2, 0, 2, 2, 0, 0, 0, X_ANS},
        {S_BRIDGE, 8, H_B, 2, L1,  T_B,  3, 0, 2, 2, 1, 0, 0, X_FILL},
        {S_RIFF,   4, H_R, 1, NOB, 0,    0, 1, 0, 2, 0, 0, 0, 0},
        {S_SOLO,   8, H_A, 1, L3,  T_A,  2, 0, 1, 1, 0, 0, 0, X_OPT},
        {S_BRIDGE, 8, H_B, 3, L2,  T_B,  3, 0, 2, 2, 2, 1, 0, X_STOP | X_OPT},
        {S_FULL,   8, H_A, 4, L1,  T_A,  3, 0, 2, 3, 3, 3, 1, X_TWO | X_CRASH},
        {S_LAST,   8, H_A, 0, L2,  T_A,  2, 0, 0, 0, 0, 0, 0, 0},
    }},
    {"late to the party", KB(KD_TROT) | KB(KD_MARCH), {
        {S_INTRO,  4, H_A, 0, L2,  T_A,  0, 0, 0, 0, 0, 0, 0, 0},
        {S_THEME,  8, H_A, 1, L1,  T_A,  2, 0, 1, 1, 0, 0, 0, X_ANS},
        {S_BRIDGE, 8, H_B, 1, L2,  T_B,  2, 0, 1, 1, 0, 0, 0, X_FILL},
        {S_THEME,  8, H_A, 2, L3,  T_A,  3, 0, 2, 2, 1, 0, 0, X_ANS},
        {S_RIFF,   4, H_R, 1, NOB, 0,    2, 1, 1, 2, 0, 0, 0, X_OPT},
        {S_BRIDGE, 8, H_B, 3, L1,  T_B,  3, 0, 2, 2, 2, 0, 0, X_TWO | X_STOP},
        {S_FULL,   8, H_A, 4, L3,  T_A,  3, 0, 2, 3, 3, 3, 1, X_UP | X_CRASH},
        {S_THEME,  8, H_A, 1, L1,  T_A,  2, 0, 1, 1, 0, 0, 0, X_OPT},
        {S_LAST,   4, H_A, 0, L1,  T_A,  0, 0, 0, 0, 0, 0, 0, 0},
    }},
    {"small and slow", KSLOW | KFAST, {
        {S_INTRO,  4, H_R, 0, NOB, 0,    1, 0, 0, 0, 0, 0, 0, 0},
        {S_THEME,  8, H_A, 0, L1,  T_A,  1, 0, 0, 0, 0, 0, 0, 0},
        {S_BRIDGE, 8, H_B, 1, L2,  T_B,  1, 0, 1, 0, 1, 0, 0, 0},
        {S_RIFF,   4, H_R, 1, NOB, 0,    1, 1, 1, 0, 1, 0, 1, X_OPT},
        {S_THEME,  8, H_A, 1, L2,  T_A,  2, 0, 1, 1, 3, 0, 0, X_ANS | X_OPT},
        {S_FULL,   8, H_A, 2, L3,  T_A,  2, 0, 1, 1, 2, 1, 1, X_TWO},
        {S_SOLO,   8, H_B, 1, L3,  T_B,  1, 0, 1, 0, 1, 1, 0, X_OPT},
        {S_LAST,   8, H_A, 0, L1,  T_A,  1, 0, 0, 0, 0, 0, 0, 0},
    }},
};
