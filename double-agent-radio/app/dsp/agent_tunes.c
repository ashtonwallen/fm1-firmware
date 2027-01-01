/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * DOUBLE AGENT RADIO: ashtonwallen, 2027 */
/* The written music (included by agent.c): the grooves the band plays, the themes, and the plans a theme is arranged
 * by. Everything here is written by hand; agent_band.c only chooses, places and repeats. The tests read every line of
 * it (agent_test songs): each bar adds up, each note fits its chord.
 *
 * A bar is sixteen steps, twelve in a waltz, twenty in five. Tunes: "note:length" in steps, "x4" after it: four times,
 * "-" a rest, "=" the last note held on, "~" after a note: with a turn, "'" after a note: outside the scale, on its way
 * to the next one a semitone off, "|" a bar line. Figures: a character a step, going round. In a song that swings, the
 * third step of each beat comes late. */

/* ------------------------------------------------------------ grooves --- */
/* keys: 0..5 a note of the chord's shape (low to high), c its upper notes together and short, C the same and left to
 *   ring, d the top two, r all of them rolled upward, T the upper ones in a tremolo until the next mark
 * bass: 1 the chord's bass note, 3 5 6 7 8 its degrees (5 under the 1 if there is room, F always over it), a a semitone
 *   under the next chord's bass, A a semitone over it
 * brass: s a stab, S a hard one, a leaned on until the next mark, f leaned on and let fall, F the same, hard, - held
 *   softly until the next mark, < from nothing, growing, until the next mark, x stop
 * kick: X x o. snare: B a brush slapped down, b laid on, w drawn round; S s sticks, R r the rim. ride: D d, P its bell.
 * hat: h. bongos: H h the high one, L l the low one, S slapped, t a fingertip. small: q Q a shaker, T the low drum */
typedef struct {
    const char *keys[3][3];                      /* cimbalom, harpsichord, vibraphone: a little, more, most */
    const char *bass[2], *chug, *brass[3];
    const char *kick, *brush, *stick, *ride, *hat, *bongo, *small, *snap;
} groove_t;
enum { G_SNEAK, G_STAIRS, G_SWING, G_COLD, G_CHASE, G_BOLERO, G_WALTZ, G_FIVE, G_FIVECOLD, G_FIVECHASE, G_N };
static const groove_t GROOVE[G_N] = {
    {/* G_SNEAK: on tiptoe, swinging */
     {{"......4.......5.......3...4.....", "0...3.4...2.5...0...3.4.5.4.2...", "T.......0...4.2.T.......5.4.2..."},
      {"............c...............c...", "....c.......c.......c.......c.4.", "0...c.4.2...c...0...c.5.2...c.4."},
      {"C...............................", "C.............5.C.........4.....", "C.....d.....5...C.....d.5.4....."}},
     {"1.......5.......1.......5...a...", "1...5...8...7...6...5...3...a..."},
     "1.....8.........1.....8...5.....",
     {"................<.............x.", "......s...............s.s.......", "f.........s.s.........s.F......."},
     "x.......o.......x.......o.....o.", "w...b...w...b...w...b...w...b.b.", "....R.......R.......R.....r.R...", "d...d.d.d...d.d.", "....h.......h...",
     "H.t.h.t.H.t.L.l.H.t.h.t.H.h.L.l.", "................", "....n.......n..."},
    {/* G_STAIRS: slow, even, a step at a time */
     {{"0.......3.......0.......4...3...", "0...3...2.4...5.0...3...2.4...3.", "0.2.3.5.4.3.2.3.T.......0.2.3.4."},
      {"0.......4.......0.......5...4...", "0...4.2...5.3...0...4.2...3.5...", "0.2.4.2.5.2.4.2.0.2.4.2.5.4.3.2."},
      {"C...............................", "C.......5.......C.......4...5...", "C...5...4...3...C...5...4...5..."}},
     {"1...........5...1...........a...", "1...1...5...1...1...1...6.5.a..."},
     "1.......8...5...1.......8.......",
     {"................<.............x.", "..........s.............s.s.....", "a.....x...s.s...f.........s.s..."},
     "x.......x.......x.......x.x.....", "b...w...b...w...b...w...b...w.b.", "....R.......R.......R.....r.R...", "d.......d.......", "....h.......h...",
     "H.tth.t.L.tth.l.H.tth.t.L.L.h.l.", "..q...q...q...q.", "....n.......n..."},
    {/* G_SWING: a card room's band, walking */
     {{"......5...........4.............", "..3...4...5...4...3...4...2.....", "T...............T.......5.4.3..."},
      {"....c...........c...............", "....c.....c.........c.....c...c.", "..c...c.....c.....c...c...c.c..."},
      {"C...............................", "C.....d.........C.....d...5.....", "C.....d...d.....C.....d.5...d..."}},
     {"1.......5.......1.......5...a...", "1...3...5...6...7...6...5...a..."},
     "1.....1.......5.1.....1...5...a.",
     {"................<.............x.", "......s.............s.s.........", "F...........s.s.......s...s.F..."},
     "x...o...x...o...x...o...x...o...", "w...B...w...B...w...B...w...B.b.", "....S.....s.S.......S.s...s.S...", "D...D.d.D...D.d.", "....h.......h...",
     "H.t.h.t.H.t.L.l.", "................", "....n.......n..."},
    {/* G_COLD: almost nothing moves */
     {{"0.......3...............4.......", "0...2...3...4...5...4...3...2...", "T...............T..............."},
      {"0...2...3...4...5...4...3...2...", "0.2.3.4.5.4.3.2.", "0.2.3.5.4.3.2.3.0.2.3.5.4.5.3.2."},
      {"C...............................", "C...........5...C.......4.......", "C...5...4...5...C...5...4...3..."}},
     {"1...............", "1.........5.1..."},
     "1...............8...............",
     {"................<.............x.", "-...............<.............x.", "a.............x.a.......<.....x."},
     "x...............x.......o.......", "w.......b.......w.......b.......", "........R...............R.....r.", "d.......d.......", "........h.......",
     "........h.l.....H.......h.l.l...", "................", "................"},
    {/* G_CHASE: fast and even, out of the window and over the roofs */
     {{"3.....3.....4...3.....3.....5...", "0.3.4.3.5.3.4.3.0.3.4.3.5.4.3.2.", "0.3.5.3.4.3.5.3.T.......5.4.3.2."},
      {"c.....c.....c...", "c.....c...c...c.c.....c...c.c...", "0.c.c.c.2.c.c.c.0.c.c.c.2.c.5.4."},
      {"C...............................", "C...........d...C.........5.4...", "C.....d.....d...C.....d...d.5..."}},
     {"1...1...5...1...1...1...5...a...", "1.1.1.5.8.1.5.1.1.1.1.5.8.5.3.a."},
     "1.1.1.1.5.1.1.1.",
     {"................<.............x.", "..s...........s.......s.........", "F...........s.s.......s...F....."},
     "x.......x.......x.......x...x...", "b.b.B.b.b.b.B.b.", "..s.S..s.s..S.....s.S..s.s..S.s.", "D...D...D...D...", "....h.......h...",
     "H.t.h.L.H.t.L.l.H.t.h.L.H.h.L.L.", "q.q.Q.q.q.q.Q.q.", "................"},
    {/* G_BOLERO: a slow rumba on a hotel terrace */
     {{"0.....3.........0.....4.........", "0...2.3.4...3.2.0...2.3.5...4.3.", "0.2.3.4.5.4.3.2.T.......5.4.3.2."},
      {"0...c.......c...", "0...c...2...c.c.", "0...c...2...c.c.0...c.4.2...c.5."},
      {"C...............................", "C.......d.......C.......d...5...", "C.....d.C.......C.....d.C...5..."}},
     {"1.......5.......1.......5...F...", "1.....5.8...5...1.....5.8...a..."},
     "1.....1.5.......1.....1.5...8...",
     {"................<.............x.", "-.............x.<.............x.", "a...........s...<.......x...F..."},
     "x.......o.......x.......o...o...", "b.b.w...b.b.w...", "R.....R...R.....R...R.....R.....", "d.......d...d...", "....h.......h...",
     "H.t.h.t.H.t.L.l.H.t.h.t.H.h.L.l.", "q.q.Q.q.q.q.Q.q.", "................"},
    {/* G_WALTZ: under the chandeliers */
     {{"0...........4...3.......", "0.2.3.5.3.2.", "0.2.3.5.4.3.T..........."},
      {"0...c...c...", "0...c...c...2...c...c.4.", "0.c.4.c.5.c.2.c.4.c.3.c."},
      {"C...........", "C.......5...", "C...5...4..."}},
     {"1...........", "1.......5...1...5...a..."},
     "1...........8...5.......",
     {"............<.........x.", "............a.......s...", "a.........x.s...s...F..."},
     "x...........x.......o...", "w...b...b...w...b...b.b.", "....r...r.......r...r.r.", "d...d...d.d.", "....h...h...",
     "............", "............", "............"},
    {/* G_FIVE: five to the bar, on tiptoe: two and three */
     {{"........4...........3.............5.....", "0...3...4.....5.....0...3...4.5.4...2...", "T.......0...4.2.....T.......5.4.2...3..."},
      {"........c...............c...............", "....c.......c.......", "0...c...2...c...4...0...c...2...c.5.4..."},
      {"C.......................................", "C.......5...........C...........4.......", "C.......d...5.......C.......d.....4....."}},
     {"1.......5...........1.......5.......a...", "1...5...8...7...5...1...5...6...5...a..."},
     "1.......8...........1.......8.....5.....",
     {"....................<.................x.", "........s...................s.....s.....", "f...........s.......F.......s.....s....."},
     "x.......o...........x.......o.......o...", "w...b...w...b...b...", "....R.......R...........R.......R.r.....", "d...d.d.d...d.d.d...", "....h.......h.......",
     "H.t.h.t.H.t.L.l.h.t.", "....................", "....n.......n......."},
    {/* G_FIVECOLD */
     {{"0...........3.......................4...", "0...2...3...4...3...0...2...3...5...4...", "T...................T..................."},
      {"0...2...3...4...3...0...2...3...5...4...", "0.2.3.4.5.4.3.2.3.4.", "0.2.3.5.4.3.2.3.4.5."},
      {"C.......................................", "C...........5.......C...........4.......", "C...5.......4...5...C...5.......3...4..."}},
     {"1...................", "1...........5.......1...........5...1..."},
     "1...................8...................",
     {"....................<.................x.", "-...................<.................x.", "a.................x.a...........<.....x."},
     "x...................x...........o.......", "w...........b.......", "............R...............R.......r...", "d...........d.......", "............h.......",
     "............h...l...", "....................", "...................."},
    {/* G_FIVECHASE: five to the bar and running: two, one and a half, one and a half */
     {{"3.......3.....4.....3.......3.....5.....", "0.3.4.3.5.3.4.5.4.3.", "0.3.5.3.4.3.5.4.3.2.T.......5.3.4.5.4.2."},
      {"c.......c.....c.....", "c...c...c.....c...c.", "0.c.c...2.c...c.4...0.c.c...2.c...c.5.4."},
      {"C.......................................", "C.......d.....d.....", "C.......d.....d.....C.......d.....5.4..."}},
     {"1.......5.....1.....1.......5.....a.....", "1.1.5.1.8.1.5.8.5.1.1.1.5.1.8.1.5.8.5.a."},
     "1.1.1.1.5.1.1.5.1.1.",
     {"....................<.................x.", "........s.....s.....................s...", "F.......s.....s.....F.......s.....F....."},
     "x.......x.....x.....", "b.b.B.b.b.b.B.b.b.b.", "....S.....s.....S...", "D...D...D...D...D...", "....h.......h.......",
     "H.t.h.t.L.t.h.L.h.l.", "q.q.Q.q.q.q.Q.q.q.q.", "...................."},
};
/* fills, for the bar before something new: "-" the beat goes on; S s the snare, T the low drum, H L the bongos */
#define NFILL 6
static const char *const FILL[NFILL] = {
    "--------H.hhL.LL", "------------T.T.", "--------s.sSs.SS", "----------H.L.T.", "------------s.SS", "--------HhHhLlLl",
};
#define NFILL3 3
static const char *const FILL3[NFILL3] = {"--------s.ss", "--------T.T.", "------s.s.S."};
static const char *const FILL5[NFILL3] = {"------------H.hhL.LL", "----------------T.T.", "------------s.sSs.S."};

/* ------------------------------------------------------------- themes --- */
/* a chord: what follows its letter, its root and the bass's note, its scale (i major, l Lydian, m Mixolydian, u Lydian
 * with a flat seventh, d Dorian, a minor, j melodic minor, h harmonic minor, o half-diminished, x diminished, p the
 * fifth chord of a minor key), the keyboards' six notes from the lowest, and the four the strings and the brass hold,
 * written so that from chord to chord they move by a step, or not at all */
#define NCH 10
typedef struct {
    const char *suf, *root, *bass;
    char mode;
    const char *keys, *pad;
} schord_t;
/* a theme: its harmony for the theme, the middle part and the riff, two marks a bar ("." the same again); the tunes:
 * the theme, the middle part, a second line against the theme, the answers somebody gives where the theme holds a
 * note, the low guitar's riff (four bars), and the theme as it is told the second time; the chord it ends on */
enum { H_A, H_B, H_R, H_N };
enum { T_A, T_B, T_LINE, T_ANS, T_RIFF, T_AGAIN, T_N };
typedef struct {
    const char *name;
    uint8_t key, minor, kind, bpm, beats, swing, groove, last;
    schord_t ch[NCH];
    const char *harm[H_N];
    const char *tune[T_N];
} song_t;
static const song_t SONGS[] = {
    /* ---- sneaking */
    {"Soft Shoes", 2, 1, KD_SNEAK, 108, 4, 85, G_SNEAK, 0,
     {{"m", "d", "d", 'd', "d3 a3 e4 f4 a4 d5", "a3 d4 e4 f4"},
      {"m(maj7)", "d", "d", 'j', "d3 a3 d4 f4 a4 c#5", "a3 c#4 d4 f4"},
      {"m7", "d", "d", 'd', "d3 a3 d4 f4 a4 c5", "a3 c4 d4 f4"},
      {"m6", "d", "d", 'd', "d3 a3 d4 f4 a4 b4", "a3 b3 d4 f4"},
      {"maj7", "bb", "bb", 'l', "bb2 f3 d4 f4 a4 bb4", "bb3 d4 f4 a4"},
      {"m7b5", "e", "e", 'o', "e3 bb3 e4 g4 bb4 d5", "bb3 d4 e4 g4"},
      {"7b9", "a", "a", 'p', "a2 e3 e4 g4 bb4 c#5", "bb3 c#4 e4 g4"},
      {"m6", "g", "g", 'd', "g2 d3 e4 g4 bb4 d5", "bb3 d4 e4 g4"},
      {"maj7", "eb", "eb", 'l', "eb3 bb3 eb4 g4 bb4 d5", "bb3 d4 eb4 g4"}},
     {"0.1.2.3.4.5.6.0.", "7.2.7.1.8.8.5.6.", "0.0.0.6.0.0.0.6."},
     {"d4:2 f4:2 a4:4 -:2 g#4':2 a4:4|c#5:4 a4:2 f4:10|d4:2 f4:2 c5:4 -:2 b4:2 c5:4|b4:6 a4:2 f4:8|bb4:6 a4:2 f4:4 d4:4|e4:4 g4:4 bb4:4 d5:4|c#5:4 bb4:2 a4:2 g4:4 e4:4|d4:4 -:12",
      "g4:4 bb4:4 e5:6 d5:2|c5:4 a4:4 f4:8|g4:4 bb4:4 e5:6 f5:2|e5:4 c#5:4 a4:8|g4:4 bb4:4 d5:6 eb5:2|d5:4 bb4:4 g4:8|g4:4 bb4:4 d5:4 e5:4|g5:6 e5:2 c#5:4 bb4:4",
      "f5:16|e5:16|d5:16|=:16|=:16|=:16|e5:8 c#5:8|d5:16",
      "-:16|-:8 e5:2 c#5:2 a4:4|-:16|-:8 d5:2 b4:2 a4:4|-:16|-:16|-:16|-:4 a4:2 b4:2 a4:2 g#4':2 a4:4",
      "d3:6 a2:2 c3:2 c#3':2 d3:4|d3:4 f3:2 e3:2 d3:8|d3:6 a2:2 c3:2 c#3':2 d3:4|a2:6 g2:2 a2:2 c#3:2 e3:4",
      "d4:2 f4:2 a4:2 d5:2 -:2 g#4':2 a4:4|c#5:4 e5:2 c#5:2 a4:2 f4:6|d4:2 f4:2 a4:2 c5:2 -:2 b4:2 c5:4|b4:4 d5:2 b4:2 a4:2 f4:6|bb4:4 d5:2 bb4:2 a4:2 f4:2 d4:4|e4:2 g4:2 bb4:2 d5:2 e5:4 d5:4|c#5:2 bb4:2 a4:2 g4:2 bb4:4 e4:4|d4:2 a4:2 d5:12"}},

    {"Wet Paint", 7, 1, KD_SNEAK, 132, 5, 70, G_FIVE, 0,
     {{"m6", "g", "g", 'd', "g2 d3 e4 g4 bb4 d5", "bb3 d4 e4 g4"},
      {"maj7", "ab", "ab", 'l', "ab2 eb3 eb4 g4 ab4 c5", "ab3 c4 eb4 g4"},
      {"m9", "c", "c", 'd', "c3 g3 eb4 g4 bb4 d5", "bb3 d4 eb4 g4"},
      {"7b9", "d", "d", 'p', "d3 a3 eb4 f#4 a4 c5", "a3 c4 eb4 f#4"},
      {"m7", "c", "c", 'd', "c3 g3 eb4 g4 bb4 c5", "bb3 c4 eb4 g4"},
      {"7", "f", "f", 'm', "f3 c4 eb4 g4 a4 c5", "a3 c4 eb4 g4"},
      {"maj7", "bb", "bb", 'i', "bb2 f3 f4 a4 bb4 d5", "bb3 d4 f4 a4"},
      {"maj7", "eb", "eb", 'l', "eb3 bb3 eb4 g4 bb4 d5", "bb3 d4 eb4 g4"},
      {"m7b5", "a", "a", 'o', "a2 eb3 eb4 g4 a4 c5", "a3 c4 eb4 g4"},
      {"m", "g", "g", 'd', "g2 d3 d4 g4 a4 bb4", "a3 bb3 d4 g4"}},
     {"0.0.1.9.2.1.3.9.", "4.5.6.7.8.3.9.3.", "9.1.9.3.9.1.9.3."},
     {"g4:6 a4:2 bb4:4 d5:8|e5:4 d5:2 bb4:2 g4:12|g4:6 ab4:2 c5:4 eb5:8|d5:4 bb4:2 a4:2 g4:12|g4:6 a4:2 bb4:4 c5:4 d5:4|eb5:8 c5:4 ab4:8|a4:4 f#4:4 a4:4 c5:4 eb5:4|d5:12 -:8",
      "c5:4 bb4:4 g4:4 eb5:8|d5:4 c5:4 a4:4 f4:8|bb4:4 a4:4 f4:4 d5:8|c5:4 bb4:4 g4:12|a4:4 c5:4 eb5:4 g5:8|f#5:4 eb5:4 c5:4 a4:8|bb4:8 a4:4 g4:8|f#4:4 g4:4 a4:4 c5:4 eb5:4",
      "d5:20|=:12 e5:8|eb5:20|d5:20|eb5:20|=:20|f#5:8 eb5:12|d5:20",
      "-:20|-:12 d5:2 e5:2 g5:4|-:20|-:12 f#5':2 g5:2 d5:4|-:20|-:20|-:20|-:12 bb4:2 a4:2 g4:2 d4:2",
      "g2:4 d3:4 f3:2 f#3':2 g3:4 -:4|ab2:4 eb3:4 c3:4 eb3:4 -:4|g2:4 d3:4 f3:2 f#3':2 g3:8|d3:4 a2:4 c3:4 eb3:4 f#3:4",
      "g4:4 a4:2 bb4:2 d5:4 bb4:2 a4:2 g4:4|e5:4 d5:2 bb4:2 g4:4 a4:2 bb4:2 g4:4|ab4:4 c5:2 eb5:2 g5:4 eb5:2 c5:2 ab4:4|bb4:2 a4:2 g4:4 d4:12|g4:2 bb4:2 c5:2 d5:2 eb5:4 d5:4 c5:4|eb5:4 g5:2 eb5:2 c5:4 ab4:8|a4:2 c5:2 eb5:4 d5:2 c5:2 a4:4 f#4:4|g4:12 -:8"}},

    {"The Third Stair", 9, 1, KD_SNEAK, 92, 4, 20, G_STAIRS, 0,
     {{"m6", "a", "a", 'd', "a2 e3 e4 f#4 a4 c5", "a3 c4 e4 f#4"},
      {"maj7", "bb", "bb", 'l', "bb2 f3 d4 f4 a4 bb4", "a3 bb3 d4 f4"},
      {"m6", "d", "d", 'd', "d3 a3 d4 f4 a4 b4", "a3 b3 d4 f4"},
      {"m", "a", "a", 'a', "a2 e3 c4 e4 a4 b4", "a3 b3 c4 e4"},
      {"7", "f", "f", 'u', "f3 c4 eb4 f4 a4 c5", "a3 c4 eb4 f4"},
      {"7b9", "e", "e", 'p', "e3 b3 d4 f4 g#4 b4", "g#3 b3 d4 f4"},
      {"m6", "c", "c", 'd', "c3 g3 eb4 g4 a4 c5", "a3 c4 eb4 g4"},
      {"m(maj7)", "f", "f", 'j', "f3 c4 e4 f4 g#4 c5", "g#3 c4 e4 f4"},
      {"m6", "f", "f", 'd', "f3 c4 d4 f4 g#4 c5", "g#3 c4 d4 f4"}},
     {"0.0.1.0.2.3.4.5.", "6.0.6.0.7.8.5.5.", "0.0.1.5.0.0.1.5."},
     {"a4:2 -:2 c5:2 -:2 b4:2 a4:2 e5:4|d#5':2 e5:10 -:4|a4:2 -:2 d5:2 -:2 c5:2 bb4:2 e5:4|c5:4 a4:12|f4:2 -:2 a4:2 -:2 b4:2 d5:2 f5:4|e5:4 c5:4 a4:8|eb5:4 c5:2 a4:2 f4:4 a4:4|g#4:6 b4:2 e4:8",
      "g4:4 eb5:8 d5:4|c5:4 e4:12|g4:4 eb5:8 f5:4|e5:4 c5:4 a4:8|ab4:4 c5:4 e5:8|f5:4 d5:4 c5:4 ab4:4|g#4:4 b4:4 d5:4 f5:4|e5:8 -:8",
      "e5:16|=:16|f5:16|e5:16|d5:16|c5:16|=:8 eb5:8|d5:16",
      "-:16|-:8 c5:2 b4:2 a4:2 e4:2|-:16|-:8 g5:2 f#5:2 e5:4|-:16|-:16|-:16|-:8 d5:2 b4:2 g#4:2 e4:2",
      "a2:4 -:4 c3:2 b2:2 a2:4|a2:4 e3:4 d#3':2 e3:6|bb2:4 -:4 d3:2 c3:2 bb2:4|e3:4 d3:4 b2:4 g#2:4",
      "a4:2 c5:2 e5:2 c5:2 b4:2 a4:2 e5:4|d#5':2 e5:6 c5:2 b4:2 a4:4|bb4:2 d5:2 f5:2 d5:2 c5:2 bb4:2 e5:4|c5:2 b4:2 a4:4 e4:8|f4:2 a4:2 b4:2 d5:2 f5:4 d5:4|e5:2 c5:2 a4:4 b4:2 c5:2 a4:4|a4:2 c5:2 eb5:4 d5:2 c5:2 a4:4|g#4:4 f4:4 e4:8"}},

    /* ---- the casino */
    {"Table Nine", 0, 1, KD_CASINO, 138, 4, 100, G_SWING, 0,
     {{"m6", "c", "c", 'd', "c3 g3 eb4 g4 a4 c5", "a3 c4 eb4 g4"},
      {"m9", "f", "f", 'd', "f3 c4 eb4 g4 ab4 c5", "ab3 c4 eb4 g4"},
      {"7", "ab", "ab", 'u', "ab2 eb3 d4 eb4 gb4 c5", "gb3 c4 d4 eb4"},
      {"7b9", "g", "g", 'p', "g2 d3 d4 f4 ab4 b4", "ab3 b3 d4 f4"},
      {"maj7", "ab", "ab", 'l', "ab2 eb3 eb4 g4 bb4 c5", "bb3 c4 eb4 g4"},
      {"m6", "ab", "ab", 'j', "ab2 eb3 eb4 f4 ab4 b4", "ab3 b3 eb4 f4"},
      {"maj7", "eb", "eb", 'i', "eb3 bb3 d4 f4 g4 bb4", "g3 bb3 d4 f4"},
      {"7b9", "c", "c", 'p', "c3 g3 db4 e4 g4 bb4", "g3 bb3 db4 e4"},
      {"m7", "f", "f", 'd', "f3 c4 eb4 f4 ab4 c5", "ab3 c4 eb4 f4"}},
     {"0.0.1.1.2.3.0.03", "4.5.6.7.8.2.3.3.", "0.0.2.3.0.0.2.3."},
     {"-:4 g4:2 a4:2 c5:4 eb5:4|d5:2 c5:4 a4:2 g4:8|-:4 ab4:2 bb4:2 c5:4 f5:4|eb5:2 c5:4 ab4:2 f4:8|-:4 gb4:2 ab4:2 c5:4 eb5:4|d5:2 bb4':4 b4:2 g4:8|-:2 c5:2 eb5:2 g5:4 f5:2 eb5:4|c5:6 -:10",
      "c5:6 bb4:2 g4:8|b4:6 bb4:2 f4:8|bb4:6 g4:2 eb5:8|e5:4 db5:4 bb4:8|ab4:6 c5:2 eb5:4 f5:4|gb5:4 eb5:4 c5:8|d5:4 b4:4 ab4:4 f4:4|g4:4 -:2 b4:2 d5:4 f5:4",
      "c5:16|=:16|=:16|eb5:16|=:16|d5:8 f5:8|eb5:16|d5:8 b4:8",
      "-:16|-:8 g5:2 eb5:2 c5:4|-:16|-:8 f5:2 c5:2 ab4:4|-:16|-:16|-:16|-:6 g4:2 b4:2 d5:2 f5:2 g5:2",
      "c3:4 eb3:2 g3:4 f#3':2 g3:4|c3:4 eb3:2 a3:4 g3:2 eb3:4|ab2:4 c3:2 gb3:4 eb3:2 c3:4|g2:4 b2:2 f3:4 d3:2 b2:4",
      "-:2 g4:2 a4:2 c5:2 eb5:4 c5:4|d5:2 c5:2 a4:2 g4:6 -:4|-:2 ab4:2 bb4:2 c5:2 f5:4 c5:4|eb5:2 c5:2 ab4:2 f4:6 -:4|-:2 ab4:2 c5:2 eb5:2 gb5:4 eb5:4|f5:2 d5:2 b4:2 ab4:2 g4:8|c5:2 eb5:2 g5:4 a5:2 g5:2 eb5:4|c5:6 -:10"}},

    {"Somebody Is Bluffing", 5, 1, KD_CASINO, 118, 4, 90, G_SWING, 5,
     {{"m9", "f", "f", 'd', "f3 c4 eb4 g4 ab4 c5", "ab3 c4 eb4 g4"},
      {"maj7", "db", "db", 'l', "db3 ab3 db4 f4 ab4 c5", "ab3 c4 db4 f4"},
      {"7b9", "c", "c", 'p', "c3 g3 e4 g4 bb4 db5", "g3 bb3 db4 e4"},
      {"m9", "bb", "bb", 'd', "bb2 f3 db4 f4 ab4 c5", "ab3 c4 db4 f4"},
      {"7", "db", "db", 'u', "db3 ab3 eb4 f4 ab4 b4", "ab3 b3 eb4 f4"},
      {"m6", "f", "f", 'd', "f3 c4 d4 f4 ab4 c5", "ab3 c4 d4 f4"},
      {"maj7", "gb", "gb", 'l', "gb3 db4 f4 gb4 bb4 db5", "gb3 bb3 db4 f4"}},
     {"0.0.1.2.0.3.425.", "3.0.3.0.6.6.2.2.", "0.0.1.2.0.0.1.2."},
     {"c5:6 b4':2 c5:4 ab4:4|f4:12 -:4|c5:6 bb4:2 ab4:4 f4:4|e4:4 g4:4 bb4:8|c5:6 b4':2 c5:4 eb5:4|db5:6 c5:2 bb4:4 f5:4|eb5:4 b4:4 bb4:4 g4:4|f4:4 -:12",
      "f5:4 db5:4 c5:2 bb4:6|ab4:4 c5:4 g4:8|f5:4 db5:4 c5:2 db5:6|eb5:4 c5:4 ab4:8|bb4:4 db5:4 f5:8|gb5:4 f5:4 db5:4 bb4:4|g4:4 bb4:4 e5:8|db5:4 bb4:4 g4:4 e4:4",
      "g5:16|ab5:16|=:8 g5:8|=:8 e5:8|g5:16|f5:16|=:8 e5:8|d5:16",
      "-:16|-:4 ab4:2 c5:2 eb5:2 c5:2 ab4:4|-:16|-:8 bb4:2 g4:2 e4:4|-:16|-:16|-:16|-:4 c5:2 d5:2 f5:2 d5:2 c5:4",
      "f2:4 c3:2 eb3:4 c3:2 f3:4|f2:4 c3:2 eb3:4 d3:2 c3:4|db3:4 ab2:2 f3:4 ab2:2 db3:4|c3:4 g2:2 bb2:4 g2:2 e2:4",
      "c5:4 eb5:2 c5:4 ab4:2 g4:4|f4:4 ab4:2 c5:6 -:4|c5:4 f5:2 c5:4 ab4:2 g4:4|bb4:4 g4:2 e4:6 -:4|c5:2 eb5:2 g5:4 eb5:2 c5:2 ab4:4|bb4:2 db5:2 f5:4 ab5:4 f5:4|eb5:2 db5:2 b4:4 bb4:2 g4:2 e4:4|f4:4 -:12"}},

    {"A Borrowed Tuxedo", 7, 1, KD_CASINO, 150, 4, 100, G_SWING, 6,
     {{"m", "g", "g", 'd', "g2 d3 d4 g4 a4 bb4", "a3 bb3 d4 g4"},
      {"m(maj7)", "g", "g", 'j', "g2 d3 d4 f#4 a4 bb4", "bb3 d4 f#4 a4"},
      {"m7", "g", "g", 'd', "g2 d3 d4 f4 a4 bb4", "bb3 d4 f4 a4"},
      {"9", "c", "c", 'm', "c3 g3 e4 g4 bb4 d5", "bb3 d4 e4 g4"},
      {"7", "eb", "eb", 'u', "eb3 bb3 eb4 g4 bb4 db5", "bb3 db4 eb4 g4"},
      {"7b9", "d", "d", 'p', "d3 a3 eb4 f#4 a4 c5", "a3 c4 eb4 f#4"},
      {"m6", "g", "g", 'd', "g2 d3 e4 g4 bb4 d5", "bb3 d4 e4 g4"},
      {"9", "a", "a", 'u', "a2 e3 e4 g4 b4 c#5", "b3 c#4 e4 g4"},
      {"7", "ab", "ab", 'u', "ab2 eb3 eb4 gb4 ab4 c5", "ab3 c4 eb4 gb4"}},
     {"0.1.2.3.4.5.6.65", "4.4.6.6.7.7.8.5.", "0.0.4.5.0.0.4.5."},
     {"d5:4 -:2 d5:2 c#5':2 d5:6|f#5:4 d5:2 bb4:2 a4:8|f5:4 -:2 f5:2 e5:2 f5:6|e5:4 c5:2 bb4:2 g4:8|eb5:4 -:2 g4:2 bb4:2 db5:6|c5:4 a4:2 f#4:2 a4:8|g4:2 bb4:2 d5:4 e5:4 d5:4|g4:4 -:12",
      "bb4:2 db5:2 -:2 eb5:4 db5:2 bb4:4|g4:4 bb4:12|bb4:2 d5:2 -:2 e5:4 d5:2 bb4:4|a4:4 g4:12|c#5:2 e5:2 -:2 g5:4 e5:2 c#5:4|b4:4 a4:12|c5:2 eb5:2 -:2 gb5:4 eb5:2 c5:4|=:4 a4:4 f#4:8",
      "g5:16|f#5:16|f5:16|e5:16|eb5:16|=:8 d5:8|=:16|=:8 c5:8",
      "-:16|-:8 d5:2 bb4:2 a4:2 f#4:2|-:16|-:8 g5:2 e5:2 c5:4|-:16|-:16|-:16|-:4 d5:2 f5:2 f#5:2 a5:2 d5:4",
      "g2:2x2 bb2:2 d3:4 c3:2 bb2:4|g2:2x2 bb2:2 e3:4 d3:2 bb2:4|eb3:2x2 bb2:2 g3:4 eb3:2 db3:4|d3:2x2 a2:2 f#3:4 eb3:2 c3:4",
      "g4:2 bb4:2 d5:2 g5:4 f#5':2 g5:4|f#5:4 d5:2 a4:2 bb4:4 a4:4|g4:2 bb4:2 d5:2 f5:4 e5:2 f5:4|e5:4 c5:2 g4:2 bb4:4 g4:4|bb4:2 db5:2 eb5:2 g5:4 eb5:2 db5:4|c5:2 eb5:2 d5:2 c5:2 a4:4 f#4:4|g4:2 a4:2 bb4:2 d5:2 e5:2 d5:2 bb4:4|g4:4 -:12"}},

    /* ---- cold and slow */
    {"The Other Passport", 4, 1, KD_COLD, 66, 4, 0, G_COLD, 9,
     {{"m(add9)", "e", "e", 'a', "e3 b3 e4 f#4 g4 b4", "g3 b3 e4 f#4"},
      {"maj7", "c", "c", 'l', "c3 g3 c4 e4 g4 b4", "g3 b3 c4 e4"},
      {"m7", "e", "e", 'a', "e3 b3 d4 e4 g4 b4", "g3 b3 d4 e4"},
      {"m6", "a", "a", 'd', "a2 e3 e4 f#4 a4 c5", "a3 c4 e4 f#4"},
      {"m7b5", "f#", "f#", 'o', "f#3 c4 e4 f#4 a4 c5", "a3 c4 e4 f#4"},
      {"maj7", "f", "f", 'l', "f3 c4 e4 f4 a4 c5", "a3 c4 e4 f4"},
      {"7b9", "b", "b", 'p', "b2 f#3 d#4 f#4 a4 c5", "a3 c4 d#4 f#4"},
      {"m(maj7)", "c", "c", 'j', "c3 g3 eb4 g4 b4 c5", "b3 c4 eb4 g4"},
      {"m6", "c", "c", 'd', "c3 g3 eb4 g4 a4 c5", "a3 c4 eb4 g4"},
      {"m(maj7)", "e", "e", 'j', "e3 b3 d#4 f#4 g4 b4", "g3 b3 d#4 f#4"}},
     {"0.1.2.3.4.5.6.9.", "7.8.0.0.3.3.5.6.", "0.0.3.6.0.0.3.6."},
     {"b4:12 a4:2 g4:2|f#4:4 g4:4 e4:8|b4:12 d5:2 c5:2|b4:4 a4:12|c5:12 b4:2 a4:2|g4:4 a4:4 e5:8|d#5:8 c5:4 a4:4|b4:12 -:4",
      "g4:8 b4:4 d5:4|eb5:12 d5:2 c5:2|b4:8 g4:4 b4:4|e5:16|e5:4 c5:4 f#5:8|e5:4 c5:4 a4:8|a4:4 c5:4 e5:8|d#5:4 c5:4 b4:8",
      "e5:16|=:16|d5:16|c5:16|=:16|b4:16|c5:8 a4:8|g4:16",
      "-:16|-:8 b4:4 e5:4|-:16|-:8 e5:2 f#5:2 e5:4|-:16|-:16|-:16|-:8 g4:4 f#4:4",
      "e3:12 b2:4|e3:4 g3:4 f#3:4 d3:4|a2:12 e3:4|b2:8 a2:4 f#2:4",
      "b4:8 e5:4 b4:4|g4:4 f#4:4 e4:8|b4:6 c5:2 d5:4 b4:4|c5:4 b4:4 a4:8|a4:4 c5:4 e5:6 c5:2|b4:4 a4:4 e5:8|f#5:6 d#5:2 c5:4 a4:4|b4:4 g4:4 e4:8"}},

    {"Checkpoint, 4 A.M.", 11, 1, KD_COLD, 62, 4, 0, G_COLD, 0,
     {{"m", "b", "b", 'd', "b2 f#3 d4 f#4 b4 c#5", "b3 c#4 d4 f#4"},
      {"m(maj7)", "b", "a#", 'j', "a#2 f#3 d4 f#4 a#4 c#5", "a#3 c#4 d4 f#4"},
      {"m7", "b", "a", 'd', "a2 f#3 d4 f#4 a4 c#5", "a3 c#4 d4 f#4"},
      {"m7b5", "g#", "g#", 'o', "g#2 d3 d4 f#4 g#4 b4", "g#3 b3 d4 f#4"},
      {"maj7", "g", "g", 'l', "g2 d3 d4 f#4 g4 b4", "g3 b3 d4 f#4"},
      {"7", "c", "c", 'u', "c3 g3 e4 g4 bb4 d5", "bb3 d4 e4 g4"},
      {"7b9", "f#", "f#", 'p', "f#3 c#4 e4 g4 a#4 c#5", "a#3 c#4 e4 g4"},
      {"m9", "e", "e", 'd', "e3 b3 d4 f#4 g4 b4", "g3 b3 d4 f#4"},
      {"m6", "g", "g", 'd', "g2 d3 e4 g4 bb4 d5", "bb3 d4 e4 g4"},
      {"m7b5", "c#", "c#", 'o', "c#3 g3 e4 g4 b4 c#5", "b3 c#4 e4 g4"}},
     {"0.1.2.3.4.5.6.0.", "7.0.7.0.8.8.9.6.", "0.1.2.3.0.1.2.3."},
     {"f#4:8 b4:8|a#4:4 c#5:4 f#4:8|f#4:8 d5:8|c#5:4 b4:4 f#4:8|f#4:6 g4:2 b4:4 d5:4|e5:8 c5:4 bb4:4|a#4:4 c#5:4 e5:4 g5:4|f#5:12 -:4",
      "g4:6 f#4:2 e4:4 b4:4|d5:12 b4:4|g4:6 f#4:2 e4:4 c#5:4|b4:16|bb4:6 a4:2 g4:4 d5:4|e5:12 d5:4|g4:4 b4:4 e5:8|=:4 c#5:4 a#4:4 f#4:4",
      "b4:16|a#4:16|a4:16|g#4:16|g4:16|=:16|f#4:8 g4:8|f#4:16",
      "-:16|-:16|-:16|-:8 f#5:4 e5:4|-:16|-:16|-:16|-:8 d5:2 c#5:2 b4:4",
      "b2:12 f#3:4|a#2:12 f#3:4|a2:12 f#3:4|g#2:8 b2:4 d3:4",
      "f#4:4 b4:4 d5:4 c#5:4|=:6 a#4:2 f#4:8|f#4:4 b4:4 d5:4 e5:4|f#5:6 d5:2 b4:8|g4:4 b4:4 d5:4 f#5:4|e5:6 c5:2 bb4:4 g4:4|a#4:2 c#5:2 e5:4 g5:4 e5:4|d5:4 b4:12"}},

    {"Empty Platform", 6, 1, KD_COLD, 84, 5, 0, G_FIVECOLD, 6,
     {{"m9", "f#", "f#", 'd', "f#3 c#4 e4 g#4 a4 c#5", "a3 c#4 e4 g#4"},
      {"m6", "a", "a", 'd', "a2 e3 e4 f#4 a4 c5", "a3 c4 e4 f#4"},
      {"maj7", "d", "d", 'l', "d3 a3 e4 f#4 a4 c#5", "a3 c#4 e4 f#4"},
      {"maj7", "g", "g", 'l', "g2 d3 f#4 a4 b4 d5", "b3 d4 f#4 a4"},
      {"7b9", "c#", "c#", 'p', "c#3 g#3 f4 g#4 b4 d5", "b3 d4 f4 g#4"},
      {"m6", "b", "b", 'd', "b2 f#3 f#4 g#4 b4 d5", "b3 d4 f#4 g#4"},
      {"m", "f#", "f#", 'd', "f#3 c#4 f#4 g#4 a4 c#5", "a3 c#4 f#4 g#4"}},
     {"0.1.0.1.2.3.4.6.", "5.5.6.6.3.3.4.4.", "0.1.0.1.0.1.0.1."},
     {"c#5:12 b4:4 a4:4|c5:12 b4:4 a4:4|c#5:8 f#4:4 a4:4 c#5:4|e5:12 c5:8|c#5:8 a4:4 f#4:8|b4:8 d5:4 f#5:8|f5:8 d5:4 b4:8|a4:12 -:8",
      "d5:8 c#5:4 b4:8|g#4:8 b4:12|c#5:8 b4:4 a4:8|f#4:20|b4:8 a4:4 f#4:8|d5:8 c#5:4 b4:8|g#4:8 b4:4 d5:8|f5:12 c#5:8",
      "g#4:20|a4:20|g#4:20|a4:20|=:20|b4:20|=:12 g#4:8|a4:20",
      "-:20|-:12 e5:4 f#5:4|-:20|-:12 a4:4 b4:4|-:20|-:20|-:20|-:12 f#4:4 g#4:4",
      "f#2:12 c#3:8|a2:12 e3:8|f#2:8 c#3:4 e3:8|a2:8 e3:4 c3:8",
      "c#5:8 e5:4 c#5:4 a4:4|c5:8 e5:4 c5:4 a4:4|c#5:4 a4:4 f#4:4 a4:4 c#5:4|e5:8 f#5:4 e5:4 c5:4|c#5:6 b4:2 a4:4 f#4:8|b4:4 d5:4 f#5:12|f5:4 d5:4 b4:4 g#4:8|f#4:12 -:8"}},

    /* ---- escapes */
    {"Back Stairs", 4, 1, KD_ESCAPE, 168, 4, 0, G_CHASE, 0,
     {{"m", "e", "e", 'd', "e3 b3 e4 f#4 g4 b4", "g3 b3 e4 f#4"},
      {"m7", "e", "e", 'd', "e3 b3 d4 e4 g4 b4", "g3 b3 d4 e4"},
      {"m6", "a", "a", 'd', "a2 e3 e4 f#4 a4 c5", "a3 c4 e4 f#4"},
      {"7", "c", "c", 'u', "c3 g3 e4 g4 bb4 c5", "bb3 c4 e4 g4"},
      {"7b9", "b", "b", 'p', "b2 f#3 d#4 f#4 a4 c5", "a3 c4 d#4 f#4"},
      {"m6", "g", "g", 'd', "g2 d3 e4 g4 bb4 d5", "bb3 d4 e4 g4"},
      {"m6", "bb", "bb", 'd', "bb2 f3 f4 g4 bb4 db5", "bb3 db4 f4 g4"}},
     {"0.0.1.0.2.3.4.0.", "5.5.6.6.2.2.4.4.", "0.0.0.4.0.0.0.4."},
     {"e5:4 b4:4 g4:2 a4:2 bb4':2 b4:2|e5:12 -:4|e5:4 b4:4 g4:2 a4:2 bb4':2 b4:2|g5:6 f#5:2 e5:8|c5:4 f#4:4 a4:4 c5:4|bb4:4 g4:4 bb4:4 e5:4|d#5:4 c5:4 a4:4 f#4:4|e4:4 -:12",
      "d5:4 bb4:4 g4:8|a4:2 bb4:2 d5:4 e5:8|f5:4 db5:4 bb4:8|c5:2 db5:2 f5:4 g5:8|f#5:4 e5:4 c5:8|a4:4 c5:4 e5:4 f#5:4|a5:4 f#5:4 d#5:4 c5:4|b4:8 -:8",
      "g4:16|=:16|b4:16|=:16|c5:16|bb4:16|a4:16|g4:16",
      "-:16|-:4 g5:2 f#5:2 e5:2 d5:2 b4:4|-:16|-:16|-:16|-:16|-:16|-:4 b4:2 d5:2 e5:2 g5:2 e5:4",
      "e3:2 b2:2 d3:2 e3:4 g3:2 f#3:2 d3:2|e3:2 b2:2 d3:2 e3:6 -:4|e3:2 b2:2 d3:2 e3:4 g3:2 f#3:2 d3:2|b2:2 f#2:2 a2:2 b2:4 d#3:2 c3:2 a2:2",
      "e5:2 d5:2 b4:4 g4:2 a4:2 bb4':2 b4:2|e5:6 g5:2 e5:4 b4:4|e5:2 d5:2 b4:4 g4:2 a4:2 bb4':2 b4:2|g5:2 a5:2 g5:2 f#5:2 e5:8|c5:2 e5:2 f#5:4 e5:2 c5:2 a4:4|bb4:2 d5:2 e5:4 g5:4 e5:4|d#5:2 f#5:2 a5:4 f#5:2 d#5:2 c5:4|b4:4 -:12"}},

    {"Five Exits", 9, 1, KD_ESCAPE, 176, 5, 0, G_FIVECHASE, 0,
     {{"m", "a", "a", 'd', "a2 e3 c4 e4 a4 b4", "a3 b3 c4 e4"},
      {"7", "f", "f", 'u', "f3 c4 eb4 f4 a4 c5", "a3 c4 eb4 f4"},
      {"7b9", "e", "e", 'p', "e3 b3 d4 f4 g#4 b4", "g#3 b3 d4 f4"},
      {"m6", "c", "c", 'd', "c3 g3 eb4 g4 a4 c5", "a3 c4 eb4 g4"},
      {"7", "bb", "bb", 'u', "bb2 f3 d4 e4 ab4 bb4", "ab3 bb3 d4 e4"},
      {"m6", "d", "d", 'd', "d3 a3 d4 f4 a4 b4", "a3 b3 d4 f4"},
      {"m7b5", "b", "b", 'o', "b2 f3 d4 f4 a4 b4", "a3 b3 d4 f4"}},
     {"0.0.1.2.0.3.4.2.", "5.5.0.0.6.2.1.2.", "0.0.1.2.0.0.1.2."},
     {"a4:4 e5:4 d5:2 c5:2 a4:8|b4:4 c5:2 b4:2 a4:2 g4:2 e4:8|a4:4 eb5:4 d5:2 c5:2 a4:8|g#4:4 b4:4 d5:4 f5:8|e5:4 a5:4 g5:2 e5:2 c5:8|eb5:4 g5:4 f5:2 eb5:2 c5:8|d5:4 f5:4 e5:2 d5:2 bb4:8|b4:4 g#4:4 e4:4 -:8",
      "f5:8 d5:4 a4:4 b4:4|d5:12 -:8|e5:8 c5:4 a4:4 b4:4|c5:12 -:8|d5:8 b4:4 f4:4 a4:4|g#4:12 b4:8|c5:8 a4:4 c5:4 eb5:4|d5:8 b4:4 g#4:8",
      "c5:20|=:20|=:20|b4:20|c5:20|=:20|bb4:20|b4:12 g#4:8",
      "-:20|-:12 a5:2 g5:2 e5:4|-:20|-:20|-:20|-:20|-:20|-:12 e5:2 f5:2 g#5:4",
      "a2:4 e3:4 g3:6 e3:2 d3:2 c3:2|a2:4 e3:4 g3:6 d#3':2 e3:4|f2:4 c3:4 eb3:6 c3:2 d3:2 eb3:2|e2:4 b2:4 d3:6 b2:2 g#2:2 f2:2",
      "a4:2 c5:2 e5:4 d5:2 c5:2 a4:4 g4:4|a4:2 b4:2 c5:4 b4:2 a4:2 e4:8|a4:2 c5:2 eb5:4 f5:2 eb5:2 c5:8|b4:2 d5:2 f5:4 e5:2 d5:2 b4:8|e5:2 g5:2 a5:4 g5:2 e5:2 c5:8|eb5:2 f5:2 g5:4 f5:2 eb5:2 c5:8|d5:2 e5:2 f5:4 e5:2 d5:2 bb4:8|g#4:4 b4:4 e5:4 -:8"}},

    {"The Wrong Van", 2, 1, KD_ESCAPE, 158, 4, 0, G_CHASE, 0,
     {{"m", "d", "d", 'a', "d3 a3 e4 f4 a4 d5", "a3 d4 e4 f4"},
      {"maj7", "eb", "eb", 'l', "eb3 bb3 eb4 g4 bb4 d5", "bb3 d4 eb4 g4"},
      {"m6", "g", "g", 'd', "g2 d3 e4 g4 bb4 d5", "bb3 d4 e4 g4"},
      {"7b9", "a", "a", 'p', "a2 e3 e4 g4 bb4 c#5", "bb3 c#4 e4 g4"},
      {"m6", "bb", "bb", 'd', "bb2 f3 f4 g4 bb4 db5", "bb3 db4 f4 g4"},
      {"maj7", "f", "f", 'i', "f3 c4 e4 g4 a4 c5", "a3 c4 e4 g4"}},
     {"0.0.1.0.2.0.3.0.", "4.5.4.0.1.1.3.3.", "0.0.1.3.0.0.1.3."},
     {"d5:2x2 -:2 a4:2 d5:4 e5:4|f5:4 e5:2 d5:2 a4:8|g5:2x2 -:2 d5:2 g5:4 f5:4|e5:4 d5:2 c5:2 a4:8|bb4:2x2 -:2 g4:2 bb4:4 d5:4|f5:4 e5:2 d5:2 f5:8|e5:4 c#5:4 bb4:4 g4:4|a4:4 -:12",
      "db5:6 c5:2 bb4:8|a4:4 c5:4 e5:8|db5:6 c5:2 db5:4 g5:4|f5:4 e5:4 d5:8|g4:4 bb4:4 d5:8|eb5:4 f5:4 g5:8|e5:6 g5:2 e5:4 c#5:4|bb4:4 a4:12",
      "a4:16|=:16|bb4:16|a4:16|g4:16|a4:16|g4:8 bb4:8|a4:16",
      "-:16|-:8 d5:2 f5:2 a5:4|-:16|-:8 a5:2 f5:2 d5:4|-:16|-:16|-:16|-:4 d5:2 e5:2 f5:2 e5:2 d5:4",
      "d3:2x2 a2:2 d3:2 f3:2 e3:2 d3:2 c3:2|d3:2x2 a2:2 d3:6 -:4|eb3:2x2 bb2:2 eb3:2 g3:2 f3:2 eb3:2 bb2:2|a2:2x2 e3:2 c#3:2 bb2:2 g2:2 a2:4",
      "d5:2 e5:2 f5:2 e5:2 d5:4 a4:4|f5:2 g5:2 f5:2 e5:2 d5:8|g5:2 a5:2 g5:2 f5:2 eb5:4 bb4:4|a4:2 c5:2 e5:2 d5:2 a4:8|bb4:2 d5:2 g5:4 f5:2 d5:2 bb4:4|a4:2 d5:2 f5:4 e5:2 d5:2 a4:4|c#5:2 e5:2 g5:4 e5:2 c#5:2 bb4:4|a4:4 -:12"}},

    /* ---- boleros */
    {"Red Telephone", 0, 1, KD_BOLERO, 104, 4, 0, G_BOLERO, 0,
     {{"m9", "c", "c", 'a', "c3 g3 d4 eb4 g4 bb4", "g3 bb3 d4 eb4"},
      {"m9", "f", "f", 'd', "f3 c4 eb4 g4 ab4 c5", "ab3 c4 eb4 g4"},
      {"maj7", "db", "db", 'l', "db3 ab3 db4 f4 ab4 c5", "ab3 c4 db4 f4"},
      {"7b9", "g", "g", 'p', "g2 d3 d4 f4 ab4 b4", "ab3 b3 d4 f4"},
      {"maj7", "ab", "ab", 'l', "ab2 eb3 eb4 g4 ab4 c5", "ab3 c4 eb4 g4"},
      {"7", "bb", "bb", 'm', "bb2 f3 d4 f4 ab4 c5", "ab3 c4 d4 f4"},
      {"m7", "g", "g", 'a', "g2 d3 d4 f4 g4 bb4", "g3 bb3 d4 f4"},
      {"m7b5", "d", "d", 'o', "d3 ab3 d4 f4 ab4 c5", "ab3 c4 d4 f4"}},
     {"0.0.1.1.2.3.0.03", "4.5.6.0.1.7.3.3.", "0.0.1.3.0.0.1.3."},
     {"g4:8 eb5:6 d5:2|c5:4 d5:4 g4:8|ab4:8 g5:6 f5:2|eb5:4 f5:4 c5:8|f5:6 eb5:2 db5:4 c5:4|b4:6 c5:2 d5:4 f5:4|eb5:12 c5:4|g4:8 -:8",
      "c5:4 eb5:4 g5:8|f5:6 eb5:2 d5:8|bb4:4 d5:4 f5:8|eb5:6 d5:2 c5:8|ab4:4 c5:4 eb5:4 g5:4|f5:6 eb5:2 d5:4 c5:4|b4:4 d5:4 f5:4 ab5:4|g5:12 f5:4",
      "d5:16|=:16|c5:16|=:16|ab4:16|=:8 b4:8|bb4:16|=:8 b4:8",
      "-:16|-:8 c5:2 eb5:2 g5:4|-:16|-:8 ab5:2 g5:2 f5:4|-:16|-:16|-:16|-:8 b4:2 d5:2 f5:4",
      "c3:6 g2:2 eb3:4 d3:4|c3:6 g3:2 eb3:4 c3:4|f2:6 c3:2 ab3:4 g3:4|g2:6 b2:2 d3:4 f3:4",
      "g4:6 c5:2 eb5:4 g5:4|f5:2 eb5:2 d5:4 c5:4 g4:4|ab4:6 c5:2 eb5:4 g5:4|f5:2 eb5:2 c5:4 ab4:8|f5:4 ab5:4 g5:2 f5:2 db5:4|d5:4 f5:4 eb5:2 d5:2 b4:4|c5:4 eb5:4 g5:8|d5:4 c5:4 b4:4 -:4"}},

    {"Lipstick on the File", 9, 1, KD_BOLERO, 94, 4, 0, G_BOLERO, 5,
     {{"m9", "a", "a", 'a', "a2 e3 e4 g4 b4 c5", "g3 b3 c4 e4"},
      {"maj7", "f", "f", 'l', "f3 c4 e4 f4 a4 c5", "f3 a3 c4 e4"},
      {"m9", "d", "d", 'd', "d3 a3 e4 f4 a4 c5", "f3 a3 c4 e4"},
      {"maj7", "bb", "bb", 'l', "bb2 f3 f4 a4 bb4 d5", "a3 bb3 d4 f4"},
      {"7b9", "e", "e", 'p', "e3 b3 f4 g#4 b4 d5", "g#3 b3 d4 f4"},
      {"m6", "a", "a", 'd', "a2 e3 f#4 a4 b4 c5", "a3 b3 c4 f#4"},
      {"maj7", "c", "c", 'i', "c3 g3 e4 g4 b4 d5", "g3 b3 d4 e4"},
      {"maj7", "eb", "eb", 'l', "eb3 bb3 eb4 g4 bb4 d5", "g3 bb3 d4 eb4"},
      {"m6", "f", "f", 'd', "f3 c4 f4 ab4 c5 d5", "ab3 c4 d4 f4"}},
     {"0.1.0.1.2.3.4.5.", "6.7.0.0.2.8.4.4.", "0.1.0.4.0.1.0.4."},
     {"e5:6 d5:2 c5:4 b4:4|c5:4 a4:12|e5:6 d5:2 c5:4 e5:4|a5:4 g5:4 e5:8|f5:6 e5:2 d5:4 c5:4|d5:4 a4:12|b4:6 c5:2 d5:4 f5:4|e5:12 -:4",
      "g4:4 b4:4 e5:6 d5:2|=:4 bb4:4 g4:8|c5:4 e5:4 b4:8|a4:16|=:4 c5:4 f5:6 e5:2|d5:4 c5:4 ab4:8|g#4:4 b4:4 e5:8|f5:4 d5:4 b4:8",
      "c5:16|=:16|b4:16|c5:16|=:16|=:8 bb4:8|b4:8 g#4:8|a4:16",
      "-:16|-:8 e5:2 c5:2 a4:4|-:16|-:16|-:16|-:8 f5:2 d5:2 a4:4|-:16|-:12 c5:2 b4:2",
      "a2:6 e3:2 c3:4 b2:4|f2:6 c3:2 a3:8|a2:6 e3:2 g3:4 e3:4|e2:6 b2:2 d3:4 g#3:4",
      "e5:4 a5:4 g5:2 e5:2 c5:4|e5:2 c5:2 a4:4 e5:8|=:4 g5:2 e5:2 d5:2 c5:2 b4:4|c5:4 e5:4 a5:8|f5:4 a5:2 f5:2 e5:2 d5:2 c5:4|d5:2 f5:2 a5:4 g5:2 f5:2 d5:4|b4:4 d5:2 f5:2 e5:4 d5:4|c5:6 a4:6 -:4"}},

    /* ---- waltzes */
    {"Masks", 7, 1, KD_WALTZ, 144, 3, 0, G_WALTZ, 0,
     {{"m", "g", "g", 'd', "g2 d3 d4 g4 a4 bb4", "a3 bb3 d4 g4"},
      {"7b9", "d", "f#", 'p', "f#3 a3 eb4 f#4 a4 c5", "a3 c4 eb4 f#4"},
      {"m7", "g", "f", 'd', "f3 d4 f4 g4 bb4 d5", "bb3 d4 f4 g4"},
      {"9", "c", "e", 'm', "e3 g3 e4 g4 bb4 d5", "bb3 d4 e4 g4"},
      {"maj7", "eb", "eb", 'l', "eb3 bb3 eb4 g4 bb4 d5", "bb3 d4 eb4 g4"},
      {"m7b5", "a", "a", 'o', "a2 eb3 eb4 g4 a4 c5", "a3 c4 eb4 g4"},
      {"m6", "eb", "eb", 'd', "eb3 bb3 eb4 gb4 bb4 c5", "bb3 c4 eb4 gb4"},
      {"maj7", "bb", "d", 'i', "d3 f3 f4 a4 bb4 d5", "bb3 d4 f4 a4"},
      {"dim7", "c#", "c#", 'x', "c#3 g3 e4 g4 bb4 c#5", "bb3 c#4 e4 g4"},
      {"7", "ab", "ab", 'u', "ab2 eb3 eb4 gb4 ab4 c5", "ab3 c4 eb4 gb4"}},
     {"0.1.2.3.4.5.1.0.", "4.6.7.8.5.9.1.1.", "0.1.2.3.0.1.2.3."},
     {"d5:4 g4:4 d5:4|eb5:6 d5:2 c5:4|bb4:4 f4:4 bb4:4|c5:6 bb4:2 g4:4|g4:4 bb4:4 d5:4|g5:6 eb5:2 c5:4|a4:4 c5:4 f#5:4|g5:8 -:4",
      "bb4:4 g5:8|gb5:4 eb5:4 c5:4|f5:4 d5:8|e5:4 c#5:4 bb4:4|eb5:4 c5:4 g4:4|c5:4 eb5:4 gb5:4|f#5:4 eb5:4 c5:4|a4:8 -:4",
      "bb4:12|a4:12|bb4:12|=:12|=:12|c5:12|=:12|bb4:12",
      "-:12|-:8 f#4:2 a4:2|-:12|-:12|-:12|-:12|-:12|-:4 d5:2 bb4:2 a4:2 g4:2",
      "g2:4 d3:4 bb2:4|f#2:4 d3:4 a2:4|f2:4 d3:4 bb2:4|e2:4 c3:4 g2:4",
      "d5:2 eb5':2 d5:4 g4:4|eb5:4 c5:2 a4:2 f#4:4|bb4:2 c5:2 d5:4 f4:4|e5:4 c5:2 bb4:2 g4:4|g4:2 bb4:2 d5:4 g5:4|eb5:4 c5:2 a4:2 g4:4|f#4:2 a4:2 c5:4 eb5:4|d5:4 g4:4 -:4"}},

    {"The Ambassador Dances", 2, 1, KD_WALTZ, 126, 3, 0, G_WALTZ, 0,
     {{"m(maj7)", "d", "d", 'j', "d3 a3 e4 f4 a4 c#5", "a3 c#4 e4 f4"},
      {"m6", "d", "d", 'd', "d3 a3 f4 a4 b4 d5", "b3 d4 f4 a4"},
      {"maj7", "bb", "bb", 'l', "bb2 f3 f4 a4 bb4 d5", "bb3 d4 f4 a4"},
      {"m6", "bb", "bb", 'd', "bb2 f3 f4 g4 bb4 db5", "bb3 db4 f4 g4"},
      {"maj7", "f", "a", 'i', "a2 c3 e4 g4 a4 c5", "a3 c4 e4 g4"},
      {"7", "ab", "ab", 'u', "ab2 eb3 eb4 gb4 ab4 c5", "ab3 c4 eb4 gb4"},
      {"m7", "g", "g", 'd', "g2 d3 f4 a4 bb4 d5", "bb3 d4 f4 a4"},
      {"7b9", "a", "a", 'p', "a2 e3 e4 g4 bb4 c#5", "bb3 c#4 e4 g4"},
      {"9", "c", "c", 'm', "c3 g3 e4 g4 bb4 d5", "bb3 d4 e4 g4"},
      {"m7b5", "e", "e", 'o', "e3 bb3 e4 g4 bb4 d5", "bb3 d4 e4 g4"}},
     {"0.1.2.3.4.5.6.7.", "6.8.4.2.9.7.1.7.", "0.2.6.7.0.2.6.7."},
     {"a4:8 c#5:4|b4:8 a4:4|d5:8 f5:4|db5:8 bb4:4|c5:8 e5:4|eb5:4 c5:4 gb4:4|f4:4 bb4:4 d5:4|c#5:8 -:4",
      "bb4:4 d5:4 a5:4|g5:4 e5:4 bb4:4|a4:4 c5:4 g5:4|f5:4 d5:4 a4:4|g4:4 bb4:4 f5:4|e5:4 c#5:4 bb4:4|a4:4 f4:4 a4:4|c#5:4 e5:4 g5:4",
      "f5:12|=:12|=:12|=:12|e5:12|eb5:12|d5:12|e5:12",
      "-:12|-:12|-:12|-:12|-:12|-:12|-:12|-:4 bb4:2 a4:2 g4:2 e4:2",
      "d3:4 a2:4 f3:4|bb2:4 f3:4 d3:4|g2:4 d3:4 bb2:4|a2:4 e3:4 c#3:4",
      "a4:4 d5:4 c#5:4|b4:2 c5:2 b4:4 a4:4|d5:4 f5:2 d5:2 a4:4|db5:4 f5:2 db5:2 bb4:4|c5:4 e5:2 c5:2 a4:4|c5:2 eb5:2 gb5:4 eb5:4|d5:2 bb4:2 g4:4 bb4:4|c#5:4 e5:4 -:4"}},
};
#define SONG_N NA(SONGS)

/* ------------------------------------------------------------- plans --- */
/* a part: its name, its bars (a multiple of 4), its harmony, how big it is (0..4); who has the tune (L1, L2: the two
 * who share it, L3: who has it when everybody plays, NOB: nobody) and which tune; then how much of each of the others:
 *   ke  the keyboards: 1 a little, 2 more, 3 most
 *   rf  the low guitar: 1 its riff (over the riff's harmony), 2 a figure behind the tune
 *   bs  the bass: 1 little, 2 more, 3 the guitar's riff with it, an octave under
 *   dr  the kit: 1 the ride, or the brushes, 2 the kit softly, 3 all of it
 *   bo  the bongos: 1 softly, 2 full
 *   st  the strings: 1 held low, 2 held high, 3 the second line, 4 the tune with whoever has it
 *   br  the brass: 1 soft chords that swell, 2 short ones, 3 loud ones */
typedef struct {
    uint8_t sec, bars, harm, force, who, tune, ke, rf, bs, dr, bo, st, br;
    uint16_t fl;
} part_t;
enum { NOB, L1, L2, L3 };
#define X_ANS 1                                  /* the other one answers where the tune holds a note */
#define X_TWO 2                                  /* the tune in two parts */
#define X_STOP 4                                 /* the last bar stops dead after its first beat */
#define X_FILL 8                                 /* a fill in the last bar */
#define X_CRASH 16                               /* a cymbal on the first beat */
#define X_SWELL 32                               /* a cymbal rolled up through the last half bar */
#define X_UP 64                                  /* a semitone higher from here on */
#define X_SHIVER 128                             /* the strings with short fast bows */
#define X_SNAP 256                               /* fingers snapped on the second and fourth beats */
#define X_OPT 512                                /* only in a longer tune */
#define X_CUT 1024                               /* left out of a short one */
#define PARTS 14
typedef struct {
    const char *name;
    uint8_t kinds;                               /* the kinds it suits, a bit each */
    part_t p[PARTS];
} plan_t;
#define KB(k) (1 << (k))
enum { PL_WINDOW, PL_BONGOS, PL_ONE, PL_BAND, PL_STAKES, PL_FILE, PL_SMOKE, PL_WAIT, PL_TERRACE, PL_LIGHTS, PL_FLOOR, PL_ROOFS, PL_N };
static const plan_t PLANS[PL_N] = {
    /*                                        ke rf bs dr bo st br */
    {"in by the window", KB(KD_SNEAK) | KB(KD_ESCAPE), {
        {S_INTRO,  4, H_R, 0, NOB, 0,    0, 1, 0, 0, 0, 0, 0, X_SNAP},
        {S_INTRO,  4, H_R, 1, NOB, 0,    0, 1, 3, 1, 1, 0, 0, X_SNAP | X_CUT},
        {S_THEME,  8, H_A, 1, L1,  T_A,  1, 0, 1, 1, 1, 0, 0, 0},
        {S_THEME,  8, H_A, 2, L2,  T_A,  2, 0, 2, 2, 1, 1, 0, X_ANS},
        {S_BRIDGE, 8, H_B, 2, L1,  T_B,  1, 0, 2, 2, 0, 2, 1, X_FILL | X_SWELL},
        {S_RIFF,   4, H_R, 3, NOB, 0,    0, 1, 3, 3, 2, 1, 2, X_CRASH | X_OPT},
        {S_FULL,   8, H_A, 4, L3,  T_A,  3, 0, 2, 3, 2, 3, 2, X_CRASH | X_ANS},
        {S_SOLO,   8, H_A, 1, L2,  T_A,  1, 0, 2, 1, 1, 0, 0, X_SNAP | X_OPT},
        {S_BRIDGE, 8, H_B, 3, L3,  T_B,  2, 0, 2, 2, 1, 2, 2, X_STOP | X_OPT},
        {S_FULL,   8, H_A, 4, L3,  T_A,  3, 2, 2, 3, 2, 4, 3, X_UP | X_CRASH | X_OPT},
        {S_LAST,   8, H_A, 0, L1,  T_A,  1, 0, 1, 0, 0, 0, 0, X_SNAP},
    }},
    {"bongos down the hall", KB(KD_SNEAK) | KB(KD_ESCAPE), {
        {S_INTRO,  4, H_A, 0, NOB, 0,    0, 0, 0, 0, 2, 0, 0, 0},
        {S_INTRO,  4, H_R, 1, NOB, 0,    1, 1, 0, 0, 1, 0, 0, 0},
        {S_THEME,  8, H_A, 1, L2,  T_A,  1, 0, 1, 1, 1, 0, 0, 0},
        {S_BRIDGE, 8, H_B, 2, L1,  T_B,  2, 0, 1, 1, 1, 1, 0, X_SWELL},
        {S_THEME,  8, H_A, 2, L1,  T_A,  2, 0, 2, 2, 1, 1, 1, X_ANS},
        {S_RIFF,   4, H_R, 2, NOB, 0,    0, 1, 3, 2, 2, 0, 2, X_OPT},
        {S_SOLO,   8, H_A, 2, L2,  T_A,  1, 0, 2, 2, 1, 3, 0, X_FILL},
        {S_FULL,   8, H_A, 4, L3,  T_A,  3, 2, 2, 3, 2, 4, 3, X_CRASH},
        {S_BRIDGE, 8, H_B, 3, L2,  T_B,  2, 0, 2, 2, 1, 2, 1, X_OPT},
        {S_LAST,   8, H_A, 0, L2,  T_A,  0, 0, 1, 0, 1, 0, 0, 0},
    }},
    {"one at a time", KB(KD_SNEAK) | KB(KD_CASINO), {
        {S_INTRO,  4, H_A, 0, NOB, 0,    0, 0, 2, 0, 0, 0, 0, X_SNAP},
        {S_INTRO,  4, H_A, 1, NOB, 0,    1, 0, 2, 1, 0, 0, 0, X_SNAP | X_CUT},
        {S_THEME,  8, H_A, 1, L1,  T_A,  0, 0, 2, 1, 0, 0, 0, X_SNAP},
        {S_THEME,  8, H_A, 1, L2,  T_A,  1, 0, 2, 2, 0, 0, 0, X_ANS},
        {S_BRIDGE, 8, H_B, 2, L2,  T_B,  2, 0, 2, 2, 0, 1, 1, X_FILL},
        {S_SOLO,   8, H_A, 2, L1,  T_A,  2, 0, 2, 2, 1, 3, 0, 0},
        {S_RIFF,   4, H_R, 3, NOB, 0,    1, 1, 3, 3, 1, 0, 2, X_OPT | X_SWELL},
        {S_FULL,   8, H_A, 4, L3,  T_A,  3, 0, 2, 3, 1, 4, 3, X_CRASH},
        {S_BRIDGE, 8, H_B, 2, L1,  T_B,  1, 0, 2, 2, 0, 2, 1, X_STOP | X_OPT},
        {S_FULL,   8, H_A, 4, L3,  T_A,  2, 0, 2, 3, 1, 3, 2, X_UP | X_CRASH | X_OPT},
        {S_LAST,   8, H_A, 0, L1,  T_A,  0, 0, 2, 0, 0, 0, 0, X_SNAP},
    }},
    {"the band is in", KB(KD_CASINO) | KB(KD_ESCAPE), {
        {S_INTRO,  4, H_R, 2, NOB, 0,    0, 1, 3, 2, 0, 0, 2, 0},
        {S_THEME,  8, H_A, 2, L1,  T_A,  1, 0, 2, 2, 0, 0, 0, 0},
        {S_THEME,  8, H_A, 3, L1,  T_A,  2, 0, 2, 2, 1, 1, 2, X_FILL},
        {S_BRIDGE, 8, H_B, 2, L2,  T_B,  2, 0, 2, 2, 0, 2, 1, X_SWELL},
        {S_FULL,   8, H_A, 4, L3,  T_A,  2, 0, 2, 3, 1, 4, 3, X_CRASH},
        {S_SOLO,   8, H_A, 1, L2,  T_A,  0, 0, 2, 1, 0, 0, 0, X_SNAP},
        {S_SOLO,   8, H_A, 2, L1,  T_A,  2, 0, 2, 2, 0, 3, 0, X_OPT},
        {S_BRIDGE, 8, H_B, 3, L3,  T_B,  2, 0, 2, 3, 1, 2, 2, X_STOP | X_OPT},
        {S_FULL,   8, H_A, 4, L3,  T_A,  3, 2, 2, 3, 1, 4, 3, X_CRASH | X_UP | X_OPT},
        {S_RIFF,   4, H_R, 2, NOB, 0,    0, 1, 3, 2, 1, 0, 2, X_OPT},
        {S_LAST,   8, H_A, 1, L2,  T_A,  1, 0, 1, 1, 0, 1, 0, 0},
    }},
    {"a quiet table", KB(KD_CASINO), {
        {S_INTRO,  4, H_A, 0, NOB, 0,    1, 0, 1, 0, 0, 0, 0, 0},
        {S_THEME,  8, H_A, 1, L2,  T_A,  0, 0, 1, 1, 0, 0, 0, 0},
        {S_THEME,  8, H_A, 2, L1,  T_A,  1, 0, 2, 2, 0, 0, 1, X_ANS},
        {S_BRIDGE, 8, H_B, 2, L1,  T_B,  2, 0, 2, 2, 0, 2, 0, X_FILL},
        {S_SOLO,   8, H_A, 2, L2,  T_A,  1, 0, 2, 2, 0, 3, 2, X_OPT},
        {S_RIFF,   4, H_R, 2, NOB, 0,    1, 1, 3, 2, 1, 0, 1, X_SWELL},
        {S_FULL,   8, H_A, 4, L3,  T_A,  3, 0, 2, 3, 1, 3, 3, X_CRASH},
        {S_FULL,   8, H_B, 4, L3,  T_B,  2, 0, 2, 3, 0, 2, 2, X_STOP | X_OPT},
        {S_THEME,  8, H_A, 1, L1,  T_A,  1, 0, 2, 1, 0, 1, 0, X_SNAP},
        {S_LAST,   4, H_A, 0, L2,  T_A,  0, 0, 1, 0, 0, 0, 0, 0},
    }},
    {"a file is opened", KB(KD_COLD) | KB(KD_BOLERO), {
        {S_INTRO,  4, H_A, 0, NOB, 0,    0, 0, 0, 0, 0, 1, 0, X_SHIVER},
        {S_THEME,  8, H_A, 1, L1,  T_A,  1, 0, 1, 0, 0, 0, 0, 0},
        {S_BRIDGE, 8, H_B, 2, L2,  T_B,  1, 0, 1, 1, 0, 2, 0, X_SWELL},
        {S_RIFF,   4, H_R, 1, NOB, 0,    1, 1, 1, 1, 1, 1, 1, X_SHIVER},
        {S_THEME,  8, H_A, 2, L2,  T_A,  2, 0, 2, 2, 0, 3, 1, X_ANS},
        {S_FULL,   8, H_A, 4, L3,  T_A,  3, 0, 2, 3, 1, 2, 3, X_CRASH | X_TWO},
        {S_BRIDGE, 8, H_B, 2, L1,  T_B,  2, 0, 2, 1, 0, 2, 1, X_OPT},
        {S_LAST,   8, H_A, 0, L1,  T_A,  1, 0, 1, 0, 0, 1, 0, 0},
    }},
    {"two of them, smoking", KB(KD_COLD) | KB(KD_BOLERO) | KB(KD_SNEAK), {
        {S_INTRO,  4, H_R, 0, NOB, 0,    1, 1, 0, 0, 0, 0, 0, 0},
        {S_THEME,  8, H_A, 1, L1,  T_A,  0, 0, 1, 0, 0, 1, 0, 0},
        {S_THEME,  8, H_A, 1, L2,  T_A,  1, 0, 1, 1, 0, 0, 0, X_ANS | X_OPT},
        {S_BRIDGE, 8, H_B, 2, L2,  T_B,  2, 0, 1, 1, 0, 1, 1, X_SWELL},
        {S_SOLO,   8, H_A, 2, L1,  T_A,  1, 0, 2, 2, 1, 3, 0, X_OPT},
        {S_FULL,   8, H_A, 3, L3,  T_A,  2, 0, 2, 2, 1, 4, 2, X_CRASH},
        {S_RIFF,   4, H_R, 1, NOB, 0,    1, 1, 1, 1, 0, 0, 0, X_OPT},
        {S_LAST,   8, H_A, 0, L2,  T_A,  0, 0, 1, 0, 0, 1, 0, 0},
    }},
    {"waiting for the call", KB(KD_COLD), {
        {S_INTRO,  4, H_A, 0, NOB, 0,    1, 0, 0, 0, 0, 0, 0, 0},
        {S_THEME,  8, H_A, 1, L2,  T_A,  1, 0, 1, 0, 0, 1, 0, 0},
        {S_THEME,  8, H_A, 2, L1,  T_A,  2, 0, 1, 1, 0, 3, 0, X_OPT},
        {S_BRIDGE, 8, H_B, 2, L1,  T_B,  1, 0, 1, 1, 1, 2, 1, X_STOP},
        {S_FULL,   8, H_A, 4, L3,  T_A,  3, 0, 2, 2, 1, 4, 3, X_CRASH},
        {S_SOLO,   8, H_A, 1, L2,  T_A,  1, 0, 1, 1, 0, 1, 0, X_OPT},
        {S_LAST,   8, H_A, 0, L2,  T_A,  0, 0, 1, 0, 0, 1, 0, 0},
    }},
    {"on the terrace", KB(KD_BOLERO) | KB(KD_WALTZ), {
        {S_INTRO,  4, H_R, 1, NOB, 0,    1, 1, 0, 0, 1, 0, 0, 0},
        {S_THEME,  8, H_A, 1, L1,  T_A,  1, 0, 1, 1, 1, 0, 0, 0},
        {S_THEME,  8, H_A, 2, L1,  T_A,  2, 0, 2, 2, 1, 1, 0, X_ANS},
        {S_BRIDGE, 8, H_B, 2, L2,  T_B,  2, 0, 2, 2, 0, 2, 1, X_FILL},
        {S_THEME,  8, H_A, 2, L2,  T_A,  2, 0, 2, 2, 1, 3, 1, X_SWELL | X_OPT},
        {S_FULL,   8, H_A, 4, L3,  T_A,  3, 0, 2, 3, 2, 3, 2, X_CRASH},
        {S_BRIDGE, 8, H_B, 3, L3,  T_B,  2, 0, 2, 2, 1, 2, 2, X_OPT | X_STOP},
        {S_FULL,   8, H_A, 4, L3,  T_A,  3, 0, 2, 3, 2, 3, 3, X_UP | X_CRASH | X_OPT},
        {S_SOLO,   8, H_A, 1, L2,  T_A,  1, 0, 1, 1, 1, 1, 0, X_CUT},
        {S_LAST,   8, H_A, 0, L1,  T_A,  1, 0, 1, 0, 0, 0, 0, 0},
    }},
    {"the lights come up", KB(KD_BOLERO) | KB(KD_WALTZ) | KB(KD_COLD), {
        {S_INTRO,  4, H_A, 1, NOB, 0,    0, 0, 1, 0, 0, 2, 1, X_SWELL},
        {S_THEME,  8, H_A, 1, L2,  T_A,  2, 0, 1, 1, 0, 0, 0, 0},
        {S_THEME,  8, H_A, 2, L1,  T_A,  2, 0, 2, 2, 1, 1, 0, X_ANS | X_OPT},
        {S_BRIDGE, 8, H_B, 3, L1,  T_B,  2, 0, 2, 2, 1, 2, 1, X_SWELL},
        {S_FULL,   8, H_A, 4, L3,  T_A,  3, 0, 2, 3, 2, 3, 3, X_CRASH},
        {S_SOLO,   8, H_A, 1, L2,  T_A,  1, 0, 1, 1, 0, 1, 0, 0},
        {S_BRIDGE, 8, H_B, 2, L2,  T_B,  1, 0, 2, 1, 0, 2, 0, X_OPT | X_FILL},
        {S_FULL,   8, H_A, 4, L3,  T_A,  2, 0, 2, 3, 1, 3, 2, X_CRASH | X_TWO | X_OPT},
        {S_LAST,   8, H_A, 0, L1,  T_A,  0, 0, 1, 0, 0, 1, 0, 0},
    }},
    {"once round the floor", KB(KD_WALTZ), {
        {S_INTRO,  4, H_R, 0, NOB, 0,    2, 0, 0, 0, 0, 0, 0, 0},
        {S_INTRO,  4, H_R, 1, NOB, 0,    2, 1, 1, 1, 0, 0, 0, X_CUT},
        {S_THEME,  8, H_A, 1, L1,  T_A,  1, 0, 1, 1, 0, 0, 0, 0},
        {S_THEME,  8, H_A, 1, L2,  T_A,  2, 0, 2, 2, 0, 1, 0, 0},
        {S_BRIDGE, 8, H_B, 2, L1,  T_B,  2, 0, 2, 2, 0, 2, 0, X_FILL},
        {S_THEME,  8, H_A, 2, L2,  T_A,  2, 0, 2, 2, 0, 3, 1, X_ANS},
        {S_RIFF,   4, H_R, 2, NOB, 0,    2, 1, 1, 2, 0, 0, 2, X_OPT},
        {S_BRIDGE, 8, H_B, 3, L2,  T_B,  2, 0, 2, 2, 0, 2, 2, X_STOP},
        {S_FULL,   8, H_A, 4, L3,  T_A,  3, 0, 2, 3, 0, 3, 2, X_CRASH},
        {S_FULL,   8, H_B, 4, L3,  T_B,  3, 0, 2, 3, 0, 2, 3, X_OPT},
        {S_FULL,   8, H_A, 4, L3,  T_A,  3, 0, 2, 3, 0, 3, 3, X_UP | X_CRASH | X_OPT},
        {S_SOLO,   8, H_A, 1, L1,  T_A,  1, 0, 1, 1, 0, 0, 0, X_OPT},
        {S_LAST,   8, H_A, 0, L1,  T_A,  1, 0, 0, 0, 0, 0, 0, 0},
    }},
    {"over the roofs", KB(KD_ESCAPE), {
        {S_INTRO,  4, H_R, 1, NOB, 0,    0, 1, 0, 1, 2, 0, 0, 0},
        {S_INTRO,  4, H_R, 2, NOB, 0,    0, 1, 3, 2, 2, 0, 1, X_CUT},
        {S_THEME,  8, H_A, 2, L1,  T_A,  1, 0, 2, 2, 1, 0, 0, 0},
        {S_THEME,  8, H_A, 2, L2,  T_A,  2, 0, 2, 2, 2, 1, 0, X_ANS | X_FILL},
        {S_BRIDGE, 8, H_B, 3, L1,  T_B,  2, 0, 2, 3, 1, 2, 2, X_SWELL},
        {S_RIFF,   4, H_R, 1, NOB, 0,    0, 1, 0, 0, 2, 0, 0, 0},
        {S_FULL,   8, H_A, 4, L3,  T_A,  3, 0, 2, 3, 2, 3, 3, X_CRASH},
        {S_SOLO,   8, H_A, 2, L2,  T_A,  2, 0, 2, 2, 1, 0, 0, X_OPT},
        {S_BRIDGE, 8, H_B, 3, L3,  T_B,  2, 2, 2, 3, 1, 2, 2, X_STOP | X_OPT},
        {S_FULL,   8, H_A, 4, L3,  T_A,  3, 2, 2, 3, 2, 4, 3, X_UP | X_CRASH | X_OPT},
        {S_LAST,   8, H_A, 0, L1,  T_A,  0, 0, 1, 0, 1, 0, 0, 0},
    }},
};
