/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * WARM CIRCUITS: ashtonwallen, 2026 */
/* The written material (included by warm.c): the tunes, the beats, the fills, the bass lines and the arpeggios.
 *
 * A tune's lines are written in scale degrees, a bar between each |. A note is its degree (1..7, with # or b before
 * it), ^ or v an octave up or down, and its length: s a sixteenth, e an eighth, i a dotted eighth, q a quarter, j a
 * dotted quarter, h a half, k a dotted half, w a whole; "-" is a rest. The second line is written an octave under the
 * melody. A chord is its bass degree, a colon, and the four degrees over it ("4:6135"). A tune has an A part and a
 * B part of eight bars each, and a two-bar close that ends it at home.
 *
 * Beats are bars of sixteen (or twelve) steps: kick X x o, snare X x and ghosts g G, c the clap or rim, r two
 * quick ghosts; hats X x -, o open, r two in a step, t three over two steps; the last row is the small percussion: a b
 * tuned blips, k a click, s a shaker. Bass: R the root, 5 8 the fifth and octave over it, a the step into the next
 * root, _ held, . silent. */

typedef struct {
    const char *name;
    uint8_t mode, beats;
    const char *chA, *mA, *cA, *chB, *mB, *cB, *chE, *mE;
} tune_t;

enum { T_HERON, T_GLOW, T_STAIR, T_DYNAMO, T_UNDER, T_HORSE, T_FERRY, T_SHEEP, T_LOCK, T_BATHS, T_PYLON, T_SCHOOL,
       T_BRIDGE, T_ATLAS, T_MINNOW, T_EXT, T_CURTAIN, T_BUTTON, T_LEVEL, T_ROBOT, T_BUNK, T_HOP, T_WET, T_MONEY,
       T_CEIL, T_TERM, T_N };

static const tune_t TUNES[T_N] = {
    {"Wind-Up Heron", MODE_DOR, 4,
     "1:3572 1:3572 4:6135 4:6135 1:3572 1:3572 7:2461 4:6135",
     "5q 3e 4e 5q 1^q|7j 5e -h|6q 4e 5e 6q 1^q|5j 3e -h|5q 3e 4e 5q 3^q|2^j 1^e -h|7q 6e 7e 2^q 6q|1^k -q",
     "-w|-h 3q 4e 5e|4h 4q 3q|1h 2q 3q|1h 3h|-h 3q 4e 5e|4h 2h|3q 2q 1h",
     "3:5724 4:6135 1:3572 1:3572 3:5724 4:6135 2:4615 5:7241",
     "3^h 2^q 1^q|1^j 7e 6h|5h 3q 4q|5k -q|3^h 2^q 3^q|4^j 3^e 1^h|6q 7e 6e 4h|5k -q",
     "-h 5e 7e 5q|4h 1h|-h 1e 2e 3q|3q 2q 1h|-h 5e 7e 5q|1h 3h|2h 4q 6q|-q 4q 2q 7vq",
     "7:2461 1:3572", "7q 6e 7e 2^q 7q|1^w"},
    {"Glow Stars", MODE_LYD, 4,
     "1:3572 2:4613 1:3572 2:4613 6:1357 3:5724 1:3572 2:4613",
     "3q 5q 7h|6j 4e -h|3q 5q 2^h|1^j 6e -h|3^q 2^q 1^h|7j 5e 2h|3q 4q 5h|4k -q",
     "-h 3e 2e 3q|-h 1e 2e 4q|-h 5e 4e 5q|-h 4e 3e 1q|1h 3h|7vh 2h|-h 7ve 1e 2q|-q 1q 3q 4q",
     "6:1357 6:1357 3:5724 3:5724 5:7246 2:4613 6:1357 2:4613",
     "1^e 3^e 5^q 3^h|2^e 1^e 7q 5h|7e 2^e 4^q 2^h|2^e 7e 5q 3h|4^q 3^q 2^h|3^q 2^q 1^h|7q 1^q 3^h|2^k -q",
     "1h 3h|3h 1h|2h 4h|5h 2h|7vh 2h|1h 4h|3h 5h|4h 3q 1q",
     "2:4613 1:3572", "3q 4q 6h|5w"},
    {"Stairwell Echo", MODE_MIN, 4,
     "1:3572 1:3572 6:1357 6:1357 3:5724 3:5724 7:2415 7:2415",
     "5j 3j 1q|2j 3j -q|5j 3j 1q|1j 7vj -q|7vj 2j 5q|4j 3j -q|2j 4j 7q|5q 4q 2h",
     "-w|-h 5e 7e 1^q|7h 5h|-h 5e 3e 1q|5h 7h|-h 5e 7e 2^q|4h 2h|-h 4e 5e 7q",
     "4:6135 1:3572 4:6135 1:3572 4:6135 1:3572 6:1357 5:7241",
     "1^k 7q|5k -q|6k 5q|3k -q|1^k 7q|5h 2^h|3^h 1^h|2^k -q",
     "1e 3e 5e 3e 1e 3e 5q|1e 3e 5e 3e 7ve 3e 5q|1e 3e 5e 3e 1e 3e 5q|1e 3e 5e 3e 7ve 3e 5q|"
     "1e 3e 5e 3e 1e 3e 5q|1e 3e 5e 3e 7ve 3e 5q|1e 3e 5e 3e 1e 3e 5q|7ve 2e 4e 2e 7ve 2e 4q",
     "5:7241 1:3572", "2^j 1^j 7q|1^w"},
    {"Bicycle Dynamo", MODE_LYD, 4,
     "1:3572 1:3572 2:4613 2:4613 6:1357 6:1357 1:3572 1:2463",
     "3j 5e 2^h|7j 5e -h|3j 4e 1^h|6j 4e -h|3j 5e 3^h|2^j 1^e 7h|5j 6e 7h|4k -q",
     "-w|-h 3e 5e 7q|4h 3h|-h 1e 3e 4q|1h 5h|-h 3e 5e 3q|3h 2h|-q 1e 2e 4h",
     "6:1357 5:7246 6:1357 5:7246 3:5724 2:4613 1:3572 1:3572",
     "5^q 3^q 1^q 3^q|4^j 2^e 7h|5^q 3^q 1^q 6q|7k -q|2^q 7q 5q 7q|1^j 6e 4h|3q 4q 5q 7q|5k -q",
     "1h 3h|2h 4q 2q|1h 3h|5q 4q 2h|7vh 2h|1h 4h|3h 2h|-q 3q 2q 7vq",
     "2:4613 1:3572", "3j 4e 6h|5w"},
    {"Underpass", MODE_DOR, 4,
     "1:3572 1:3572 4:6135 4:6135 3:5724 3:5724 7:2461 7:2461",
     "-q 1e 2e 3q 5q|6h 5h|-q 1e 2e 3q 5q|4h 1h|-q 5e 6e 7q 2^q|3^h 2^h|-q 7e 6e 5q 4q|2k -q",
     "1w|-h 3e 2e 1q|3w|-h 1e 2e 3q|5w|-h 5e 4e 2q|4w|-h 4e 5e 7q",
     "5:7241 1:3572 5:7241 1:3572 3:5724 7:2461 2:4615 5:7241",
     "2^k 1^q|5k -q|2^k 3^q|1^k -q|1^q 7q 5h|7q 6q 4h|6q 4q 2h|5k -q",
     "7h 5h|3h 5h|7h 5h|5h 3h|3h 5h|2h 4h|4h 6h|7q 6q 5h",
     "7:2461 1:3572", "-q 7e 6e 5q 4q|1w"},
    {"Roundabout Horse", MODE_MAJ, 3,
     "1:3572 6:1357 4:6135 5:1246 1:3572 3:5726 4:6135 5:1246",
     "5q 3q 5q|1^h 7e 6e|6h 5q|4e 5e 2h|5q 3q 5q|2^h 1^e 7e|1^q 6q 4q|5k",
     "3k|-q 5q 3q|4k|-q 2q 1q|3k|-q 7q 5q|4q 5q 6q|2q 4q 2q",
     "6:1357 3:5726 4:6135 1:3572 6:1357 3:5726 2:4613 5:1246",
     "3^h 1^q|2^h 7q|1^h 6q|5k|3^h 5^q|2^h 5q|1^q 6q 4q|5h -q",
     "1e 3e 5e 3e 5e 3e|7ve 2e 5e 2e 5e 2e|1e 4e 6e 4e 6e 4e|1e 3e 5e 3e 5e 3e|1e 3e 5e 3e 5e 3e|"
     "7ve 2e 5e 2e 5e 2e|1e 4e 6e 4e 6e 4e|2e 4e 6e 4e 2q",
     "5:1246 1:3572", "4e 5e 2h|3k"},
    {"Tin Ferry", MODE_MIN, 3,
     "1:3572 7:2415 6:1357 7:2415 1:3572 7:2415 6:1357 5:7241",
     "5q 3e 2q 1e|2j -j|3q 2e 1q 7ve|4j -j|5q 3e 7q 5e|4j 2j|3q 1e 3q 5e|2k",
     "3j 5j|-j 4e 5e 7e|5j 3j|-j 2e 4e 5e|3j 5j|7j 4j|1j 3j|-j 7ve 2e 4e",
     "4:6135 1:3572 4:6135 1:3572 6:1357 3:5724 4:6135 5:7241",
     "1^q 7e 6q 5e|5j 3j|6q 5e 4q 3e|2j 3j|3q 5e 1^q 5e|7j 5j|6q 5e 4q 1e|2k",
     "4j 1j|3j 1j|1j 4j|5j 3j|1j 3j|2j 7vj|1j 4j|2e 4e 5e 7j",
     "7:2415 1:3572", "4q 5e 4q 2e|1k"},
    {"Counting Sheepdogs", MODE_MIX, 4,
     "1:3572 7:2461 4:6135 1:3572 1:3572 7:2461 4:6135 1:3572",
     "1e 2e 3q 5q 3q|4e 3e 2q -h|1e 2e 4q 6q 4q|5e 4e 3q -h|1e 2e 3q 5q 1^q|7e 6e 4q -q 2q|4e 5e 6q 1^q 6q|5k -q",
     "1h 7vh|-h 2e 4e 7q|1h 4h|-h 3e 5e 7q|3h 5h|-h 4e 2e 7vq|1h 4h|-q 5e 4e 3e 2e 1q",
     "6:1352 4:6135 7:2461 1:3572 6:1352 4:6135 5:7246 7:2461",
     "3^h 1^h|6h 1^q 6q|2^h 7h|5k -q|3^h 5^h|4^q 3^q 1^h|2^q 7q 5q 7q|6h 4h",
     "5e 3e 1e 3e 5q 3q|6e 4e 1e 4e 6q 4q|4e 2e 7ve 2e 4q 2q|5e 3e 1e 3e 5q 3q|5e 3e 1e 3e 5q 3q|6e 4e 1q 6q 4q|"
     "7e 5e 2e 5e 7q 5q|6e 4e 2e 4e 6q 4q",
     "7:2461 1:3572", "4e 3e 2q 4q 2q|1w"},
    {"Combination Lock", MODE_DOR, 4,
     "1:3572 4:6135 1:3572 4:6135 3:5724 4:6135 1:3572 1:3572",
     "1^i 7i 5e -h|6i 5i 4e -h|1^i 7i 5e 3q 4q|2k -q|1^i 2^i 3^e -h|2^i 1^i 6e -h|7i 5i 3e 4q 3q|1k -q",
     "-h 5q 3q|-h 4e 3e 1q|1h 7vh|-h 6ve 1e 3q|-h 5q 7q|-h 4e 5e 6q|5h 1h|-h 3e 2e 1q",
     "7:2461 7:2461 3:5724 3:5724 4:6135 4:6135 1:3572 1:3572",
     "2^k 1^q|6k 7q|5k -q|-q 5q 7q 2^q|1^k 7q|6k 5q|5h 3h|2k -q",
     "4e 2e 4e 6e 4e 2e 4q|4e 2e 4e 6e 4e 2e 4q|5e 3e 5e 7e 5e 3e 5q|5e 3e 5e 7e 5q -q|4e 1e 4e 6e 4e 1e 4q|"
     "4e 1e 4e 6e 4e 1e 4q|3e 1e 3e 5e 3e 1e 3q|1e 5e 1^e 5e 1q 7vq",
     "7:2461 1:3572", "7i 6i 4e 2q 7vq|1w"},
    {"Empty Swimming Baths", MODE_MIN, 4,
     "6:1357 7:2415 1:3572 1:3572 6:1357 7:2415 4:6135 5:7241",
     "3h 5h|4k 2q|3k -q|-h 1q 2q|3h 1^h|7k 5q|6k 4q|5k -q",
     "1h 3h|2h 4h|5q 4q 1h|5h -h|1h 3h|2h 4h|4h 1h|2q 4q 7h",
     "3:5724 7:2415 4:6135 1:3572 3:5724 7:2415 6:1357 7:2415",
     "5q 7q 3^h|2^k 7q|1^k 6q|5k -q|5q 7q 4^h|2^k 1^q|1^h 3^q 5^q|4^h 2^h",
     "3k 2q|4w|6vk 1q|3h 2q 1q|3k 2q|4h 2h|1h 3h|7vh 2h",
     "7:2415 1:3572", "4h 2h|3w"},
    {"Pylon Season", MODE_LYD, 4,
     "1:3572 1:3572 6:1357 6:1357 3:5724 3:5724 2:4613 2:4613",
     "5j 5e 6h|7k -q|5j 5e 6h|3k -q|2^j 2^e 7h|5k -q|6j 6e 1^h|7h 6h",
     "-w|-h 3e 5e 7e 5e|-w|-h 1e 3e 5e 3e|-w|-h 7ve 2e 4e 2e|-w|-h 1e 4e 6e 4e",
     "6:1357 2:4613 5:7246 1:3572 6:1357 2:4613 3:5724 3:5724",
     "3^q 1^e 3^e 5^h|4^j 3^e 1^h|2^q 7e 2^e 4^h|3^j 2^e 7h|1^q 6e 1^e 3^h|2^j 1^e 6h|7q 5q 7q 2^q|7k -q",
     "1h 3h|4h 1h|7vh 2h|3h 5h|1h 3h|4h 1h|2h 5h|5q 4q 2h",
     "2:4613 1:3572", "6j 6e 4h|5w"},
    {"Schools Programme", MODE_DOR, 4,
     "1:3572 3:5724 7:2461 4:6135 1:3572 3:5724 5:7241 1:3572",
     "1q 5h 4e 3e|5k 3q|4q 2h 4e 5e|6k -q|1q 5h 6e 7e|2^k 7q|7q 5q 4q 2q|1k -q",
     "-q 3q 2q 1q|-q 1q 7vq 1q|-q 2q 4q 2q|-q 1q 3q 1q|-q 3q 4q 5q|-q 5q 7q 5q|2h 7vh|-q 5q 3q 1q",
     "4:6135 4:6135 1:3572 1:3572 4:6135 4:6135 3:5724 7:2461",
     "6q 1^q 6q 4q|5h 6h|5q 1^q 5q 3q|4h 5h|6q 1^q 2^q 4^q|3^h 1^h|2^q 7q 5q 3q|4k -q",
     "4h 3h|1h 4h|3h 1h|2h 3h|4h 1h|1h 3h|5h 7vh|2q 4q 6h",
     "5:7241 1:3572", "7q 5q 4q 2q|1w"},
    {"Motorway Bridge", MODE_MIN, 4,
     "1:3572 6:1357 1:3572 6:1357 4:6135 5:7241 1:3572 1:3572",
     "1e 5e 1^q 7e 5e 3q|5h -h|1e 5e 1^q 2^e 7e 5q|3h -h|4e 6e 1^q 6e 5e 4q|2h 4q 2q|3e 2e 1k|-w",
     "-w|-h 3e 5e 7q|3h 2h|-h 1e 3e 5q|1h 4h|7vh 2h|-h 5e 4e 3q|5e 4e 3q 2e 3e 1q",
     "3:5724 7:2415 6:1357 1:3572 3:5724 7:2415 4:6135 5:7241",
     "7k 5q|4k 5q|3h 1h|2h 3h|7k 1^q|2^k 7q|1^h 6h|5k -q",
     "3e 5e 7e 5e 3e 5e 7q|2e 4e 7e 4e 2e 4e 7q|1e 3e 5e 3e 1e 3e 5q|1e 3e 5e 3e 1e 3e 5q|3e 5e 7e 5e 3e 5e 7q|"
     "2e 4e 7e 4e 2e 4e 7q|1e 4e 6e 4e 1e 4e 6q|7ve 2e 5e 2e 7ve 2e 5q",
     "6:1357 1:3572", "1e 5e 1^q 7e 5e 3q|1w"},
    {"Back Seat Atlas", MODE_MAJ, 4,
     "4:6135 3:5726 2:4613 1:3572 4:6135 3:5726 2:4613 5:1246",
     "1^j 7e 5h|7j 6e 5h|6j 5e 3h|5k -q|1^j 7e 3^h|2^j 7e 5h|6q 1^q 3^q 1^q|2^k -q",
     "-h 1e 3e 4q|-h 7ve 2e 5q|-h 6ve 1e 4q|-q 3q 2q 1q|-h 1e 4e 6q|-h 2e 5e 7q|4h 6h|-q 4q 2q 1q",
     "6:1357 3:5726 4:6135 1:3572 6:1357 3:5726 4:6135 5:1246",
     "3q 5q 1^h|7h 5q 2q|4q 6q 1^h|5k 3q|3q 5q 3^h|2^h 7q 5q|6q 1^q 4^q 3^q|2^k -q",
     "1h 3h|2h 7vh|6vh 1h|1h 3h|1h 3h|2h 7vh|1h 4h|4q 2q 1h",
     "5:1246 1:3572", "4q 6q 1^q 2^q|3^w"},
    {"Clockwork Minnow", MODE_DOR, 4,
     "1:3572 1:3572 7:2461 7:2461 4:6135 4:6135 1:3572 1:3572",
     "1e 3e 5e 3e 1^e 5e -q|1e 3e 5e 3e 6q 5q|7ve 2e 4e 2e 7e 4e -q|7ve 2e 4e 2e 6q 4q|6ve 1e 4e 1e 6e 4e -q|"
     "6ve 1e 4e 1e 5q 4q|1e 3e 5e 3e 4q 3q|5k -q",
     "1^k 7q|5k -q|7k 6q|4k -q|6k 5q|4h 6h|5w|-h 3q 5q",
     "3:5724 7:2461 4:6135 1:3572 3:5724 7:2461 5:7241 5:7241",
     "5q 3^q 2^q 1^q|7h 6q 4q|4q 2^q 1^q 6q|5k -q|5q 3^q 4^q 3^q|2^h 7q 4q|7q 5q 7q 2^q|2^k -q",
     "3h 5h|2h 4h|1h 6vh|3h 1h|3h 5h|4h 2h|5h 4h|2q 4q 5h",
     "7:2461 1:3572", "7ve 2e 4e 2e 6q 4q|5w"},
    {"Extension Lead", MODE_MIN, 4,
     "1:3572 3:5724 6:1357 7:2415 1:3572 3:5724 6:1357 7:2415",
     "5q 5q 7h|5q 5q 2h|5q 5q 3h|4k -q|5q 5q 1^h|7q 5q 2^h|1^q 7q 5h|4h 2h",
     "-h 3e 2e 1q|-h 7ve 2e 4q|-h 1e 7ve 1q|-h 2e 4e 5q|-h 3e 5e 3q|-h 5e 4e 2q|1h 3h|7vh 2h",
     "6:1357 1:3572 6:1357 1:3572 4:6135 3:5724 7:2415 7:2415",
     "1^h 3^h|2^q 1^q 5h|1^h 3^h|5^k -q|4^q 3^q 1^h|2^q 7q 5h|4h 7h|2^k -q",
     "5h 3h|5h 1h|5h 7h|3q 2q 1h|1h 4h|2h 3h|2h 4h|7q 5q 4h",
     "7:2415 1:3572", "5q 4q 2h|1w"},
    {"Curtains at Four", MODE_MAJ, 4,
     "1:3572 1:3572 4:6135 4:b6135 1:3572 6:1357 4:6135 4:b6135",
     "3q 5q 3^q 2^q|7h 5h|1^q 6q 3^q 1^q|1^h b6h|5q 1^q 3^q 5^q|3^h 1^h|6q 1^q 6q 5q|5h b6q 5q",
     "1h 3h|-q 5e 4e 3q 2q|4h 1h|4h 1h|3h 5h|-q 5q 3q 1q|4h 1h|1k -q",
     "6:1357 3:5726 4:6135 1:3572 2:4613 5:1246 4:b6135 1:3572",
     "1^j 7e 1^q 3^q|7k 5q|6j 5e 6q 1^q|5k -q|4q 6q 1^q 3^q|2^h 5h|1^h b6q 1^q|5k -q",
     "3h 5h|2h 7vh|1h 4h|3q 2q 1h|1h 6vh|4q 2q 1h|4w|3q 5q 3h",
     "4:b6135 1:3572", "1^h b6h|5w"},
    {"Spare Buttons", MODE_LYD, 3,
     "1:3572 2:4613 1:3572 2:4613 6:1357 5:7246 2:4613 2:4613",
     "7q 5q 3q|4h 6q|7q 5q 2^q|1^h 6q|1^q 7q 5q|2^h 7q|1^q 6q 4q|6h -q",
     "5e 3e 1e 3e 5e 3e|1e 4e 6e 4e 6e 4e|5e 3e 1e 3e 5e 3e|1e 4e 6e 4e 6e 4e|1e 3e 5e 3e 5e 3e|"
     "7ve 2e 5e 2e 5e 2e|1e 4e 6e 4e 6e 4e|1e 4e 6e 4e 3q",
     "3:5724 3:5724 6:1357 6:1357 3:5724 3:5724 2:4613 2:4613",
     "2^h 4^q|2^q 7h|1^h 3^q|1^q 6h|7h 2^q|7q 5h|6q 1^q 3^q|2^k",
     "7vk|2h 5q|1k|1h 3q|7vk|2h 5q|1h 4q|6h 4q",
     "2:4613 1:3572", "1^q 6q 4q|5k"},
    {"Level Crossing", MODE_MIN, 4,
     "1:3572 1:3572 1:3572 1:3572 6:1357 6:1357 7:2415 7:2415",
     "5k 7q|4k 3q|5k 7q|1^k -q|1^k 3^q|7k 5q|4k 5q|2k -q",
     "-q 1q 3h|-h 1e 2e 3q|-q 3q 5h|-h 5e 4e 3q|3h 5h|-h 3e 5e 3q|2h 4h|-h 4e 2e 7vq",
     "4:6135 4:6135 1:3572 1:3572 4:6135 4:6135 5:7241 5:7241",
     "6q 5q 6q 1^q|3^h 1^h|7q 5q 3h|-w|6q 5q 6q 1^q|4^h 3^h|2^q 1^q 7h|5k -q",
     "1w|4h 6h|1w|3q 5q 7q 5q|1w|6h 5h|4w|2q 4q 5h",
     "7:2415 1:3572", "4k 2q|1w"},
    {"Breakfast Robot", MODE_LYD, 4,
     "1:3572 2:4613 5:7246 3:5724 1:3572 2:4613 6:1357 2:4613",
     "-e 3e 5e 7e 5q 3q|4q 6h -q|-e 2e 5e 7e 6q 5q|4q 7h -q|-e 3e 5e 7e 2^q 7q|1^q 6h -q|-e 1e 3e 5e 7q 5q|6k -q",
     "1w|-q 4e 3e 1q 1q|7vw|-q 2e 4e 5h|1h 3h|-q 4e 3e 1q 4q|1h 7vh|-q 1q 3q 4q",
     "6:1357 6:1357 5:7246 5:7246 3:5724 3:5724 2:4613 2:4613",
     "3^q 1^q 3^q 5^q|3^h -h|2^q 7q 2^q 4^q|2^h -h|7q 5q 7q 2^q|7h -h|6q 4q 6q 1^q|2^h -h",
     "1h 3h|-h 5e 3e 1q|7vh 2h|-h 4e 2e 7vq|2h 4h|-h 2e 4e 5q|1h 4h|-h 6e 4e 1q",
     "2:4613 1:3572", "-e 4e 6e 1^e 6q 4q|5w"},
    {"Bunk Bed Radar", MODE_DOR, 4,
     "1:3572 7:2461 3:5724 4:6135 1:3572 7:2461 4:6135 4:6135",
     "5h 1^q 7q|4k -q|5h 7q 5q|6k -q|5h 1^q 3^q|2^k 7q|1^h 6h|5q 4q 1h",
     "3h 1h|2q 4q 6h|3h 5h|1q 3q 4h|3h 1h|2h 4h|3h 1h|-h 6ve 1e 3q",
     "5:7241 4:6135 5:7241 4:6135 3:5724 7:2461 4:6135 1:3572",
     "2^q 1^q 7q 5q|6h 4h|2^q 1^q 7q 2^q|4^h 1^h|3^q 2^q 1^q 7q|6h 4h|4q 6q 1^h|5k -q",
     "7vh 2h|1h 3h|5h 4h|6h 3h|5h 3h|2h 4h|3h 1h|3q 2q 1h",
     "7:2461 1:3572", "2^h 7h|1^w"},
    {"Hopscotch", MODE_MAJ, 4,
     "1:3572 4:6135 1:3572 4:6135 6:1357 4:6135 2:4613 5:1246",
     "5e 5e 3q 6e 5e 3q|1^h 6h|5e 5e 3q 6e 5e 3q|4q 5q 1h|5e 5e 3q 6e 5e 1^q|3^h 1^h|6e 6e 4q 1^e 7e 6q|5k -q",
     "1w|-q 4e 3e 1h|3h 2h|-q 6ve 1e 4h|3h 1h|-q 4e 3e 1h|4h 1h|-q 2e 4e 2h",
     "6:1357 3:5726 6:1357 3:5726 4:6135 3:5726 2:4613 5:1246",
     "3^k 2^q|7k -q|1^k 7q|5k -q|6q 1^q 3^h|2^q 7q 5h|4q 6q 1^h|2^k -q",
     "1e 3e 5e 3e 1e 3e 5q|7ve 2e 5e 2e 7ve 2e 5q|1e 3e 5e 3e 1e 3e 5q|7ve 2e 5e 2e 7ve 2e 5q|1e 4e 6e 4e 1e 4e 6q|"
     "7ve 2e 5e 2e 7ve 2e 5q|1e 4e 6e 4e 1e 4e 6q|2e 4e 6e 4e 2q 1q",
     "5:1246 1:3572", "6e 6e 4q 5q 2q|1w"},
    {"Wet Playtime", MODE_MIN, 4,
     "6:1357 5:7241 1:3572 1:3572 6:1357 5:7241 4:6135 7:2415",
     "3^k 2^q|2^h 7h|1^k 7q|5k -q|3^k 4^q|5^h 2^h|3^h 1^h|2^k -q",
     "-q 5e 3e 1h|-q 4e 2e 7vh|-q 5e 3e 2h|-h 1e 2e 3q|-q 5e 3e 1h|-q 4e 7e 5h|-q 6e 5e 3h|-q 4e 5e 7h",
     "3:5724 7:2415 1:3572 6:1357 3:5724 7:2415 4:6135 5:7241",
     "5q 7q 5h|4q 7q 4h|3q 5q 2h|1h 3h|5q 7q 3^h|2^q 7q 4h|6q 5q 4q 1q|2k -q",
     "3h 2h|2h 4h|1h 5h|5h 1h|3h 5h|4h 2h|1h 6h|7vq 2q 4h",
     "7:2415 1:3572", "2^h 7h|1^w"},
    {"Pocket Money", MODE_MIX, 4,
     "1:3572 1:3572 4:6135 7:2461 1:3572 1:3572 4:6135 7:2461",
     "3q 5e 3e 1q 2q|3j 5e -h|4q 6e 4e 1q 2q|4j 6e -h|3q 5e 3e 1q 2q|3q 5q 7h|6q 4e 6e 1^q 6q|2^k -q",
     "-w|-h 7ve 1e 2q|1h 4h|-h 2e 4e 6q|1h 7vh|-h 2e 3e 5q|1h 4h|-h 4e 2e 7vq",
     "5:7246 4:6135 5:7246 4:6135 5:7246 4:6135 7:2461 7:2461",
     "2^h 7q 5q|6h 4q 6q|2^h 4^q 2^q|1^k -q|2^q 7q 5q 7q|6q 4q 1h|2q 4q 6q 1^q|2^k -q",
     "7vh 2h|1h 4h|7vh 2h|-q 4e 3e 1h|2h 5h|4h 1h|-h 2e 4e 2q|-q 6e 4e 2h",
     "7:2461 1:3572", "4j 6e 4q 2q|1w"},
    {"Ceiling Planets", MODE_LYD, 4,
     "1:2463 1:3572 1:2463 1:3572 6:1357 3:5724 5:7246 2:4613",
     "4h 6h|5k 3q|4h 1^h|7k -q|3^h 1^h|2^k 7q|6h 4h|1^k -q",
     "1w|-h 7vq 2q|2w|-h 5q 4q|1h 3h|5h 4h|2w|1q 3q 4h",
     "6:1357 5:7246 6:1357 5:7246 1:3572 1:3572 2:4613 2:4613",
     "3^h 5^h|4^k 2^q|3^h 1^h|7k -q|5h 7h|3^k 2^q|1^h 6h|4k -q",
     "1w|7vh 2h|1h 3h|2h 4h|3w|-q 5q 3q 5q|4h 1h|-q 1q 3q 1q",
     "2:4613 1:3572", "1^h 6h|5w"},
    {"Last Day of Term", MODE_DOR, 4,
     "1:3572 5:7241 3:5724 7:2461 4:6135 1:3572 2:4615 5:7241",
     "1^q 5q 3q 5q|7h 5h|1^q 5q 3q 5q|6h 4h|6q 1^q 2^q 4^q|3^h 1^h|2^q 1^q 6q 4q|5k -q",
     "-w|-h 5e 4e 2q|5h 1h|-h 2e 4e 6q|4h 1h|-h 5e 3e 1q|2h 4h|-q 7vq 2q 4q",
     "3:5724 3:5724 4:6135 4:6135 1:3572 7:2461 2:4615 5:7241",
     "3^k 2^q|1^q 7q 5h|1^k 7q|6q 5q 4h|5q 1^q 3^h|2^h 7h|1^q 6q 4q 6q|5k -q",
     "1h 3h|5h 3h|4h 6h|1h 3h|3h 1h|4h 2h|4h 2h|2q 4q 5h",
     "7:2461 1:3572", "2^q 7q 2^h|1^w"},
};

/* ------------------------------------------------------------ beats --- */
/* each: bars one and two, and the variation that takes every fourth bar's place */
typedef struct {
    uint8_t steps;
    float swing;                                 /* how late the off sixteenths come, as a part of one (a third: triplets) */
    float lag;                                   /* the snare behind the beat, ms */
    uint8_t perc;                                /* its small percussion is part of it, not an extra */
    const char *k[3], *s[3], *h[3], *p[3];
    uint8_t bass[3];
} beat_t;
enum { G_DESK, G_LAZY, G_HALF, G_ELEC, G_BROKE, G_FOUR, G_SWUNG, G_TOY, G_STEP, G_MARCH, G_DUB, G_SLOW, G_CLAVE,
       G_WALTZ, G_LILT, G_PULSE, G_N };
static const beat_t BEATS[G_N] = {
    /* a bedroom hip-hop beat */
    {16, 0.16f, 7.0f, 0,
     {"X......x..X.....", "X......x..X..x..", "X..x...x..X....."},
     {"....X..g.g..X..g", "....X..g....X.g.", "....X..g.g..X.gG"},
     {"x.-.x.-.x.-.x.--", "x.-.x.-.x.-rx.o.", "x.-.x.-.x.-.t.-r"},
     {"..........k.....", "...b......k...a.", "..........k..b.a"},
     {1, 8, 0}},
    /* slower, lazier */
    {16, 0.24f, 10.0f, 0,
     {"X.x.......x.....", "X.x....x..x.....", "X.x.......xx...."},
     {"....X.......X..g", "....X......gX...", "....X..g....X.gg"},
     {"x.x.x.x.x.x.x.x.", "x.x.x.x.x.x.x-o.", "x.x.x.x.x.x.x-r."},
     {"......s.......s.", "......s.......s.", "......s...b.a..."},
     {2, 7, 0}},
    /* half time, the hats skipping in threes */
    {16, 0.04f, 4.0f, 0,
     {"X.........x.....", "X..x......x...o.", "X.........x..x.."},
     {"........X.......", "........X.....g.", "......g.X..g..G."},
     {"x.-x.-x.x.-x.-x.", "x.-x.-x.x.-x.rx-", "x.-x.-x.t.-x.rr-"},
     {".....a......b...", ".....a.......ba.", "...b.a......b..a"},
     {3, 0, 3}},
    /* small electro */
    {16, 0.0f, 2.0f, 0,
     {"X.....x...X.....", "X.....x..xX.....", "X.....x...X..x.."},
     {"....X.......X...", "....X..g....X...", "....X..g....X.gg"},
     {"--x---x---x---x-", "--x---x---x---o.", "--x---x---x-r-o."},
     {"...b.......a....", "...b.......a.b..", "...b...b...a.ba."},
     {4, 9, 8}},
    /* broken: the second bar's snare steps late */
    {16, 0.08f, 3.0f, 0,
     {"X..x......X..x..", "X..x....x.X.....", "X..x......X.x..x"},
     {"....X..g.g..X...", "....X..g.g....X.", "....X..g.g.gX.g."},
     {"x-.-x-.-x-.-x-.-", "x-.-x-.-x-.rx-o.", "x-.-x-.-t.-rx-rr"},
     {".......k......b.", ".......k...a....", ".......k..a.b.a."},
     {8, 1, 4}},
    /* a soft four */
    {16, 0.04f, 0.0f, 0,
     {"X...X...X...X...", "X...X...X...X...", "X...X...X...X..o"},
     {"....c.......c...", "....c.......c..g", "....c.......c.gg"},
     {"--x---x---x---x-", "--x---x---x---o.", "--x---x---x-r-o."},
     {"...k......k.....", "...k......k..b.a", "...k..b...k.a..b"},
     {5, 9, 0}},
    /* swung sixteenths */
    {16, 0.30f, 5.0f, 0,
     {"X....x..X.x.....", "X....x..X.x..x..", "X....x..X.x....x"},
     {"....X.....g.X..g", "....X..g..g.X...", "....X.....g.X.gG"},
     {"x-x-x-x-x-x-x-x-", "x-x-x-x-x-x-x-o.", "x-x-x-x-t.x-x-r-"},
     {".......k........", ".......k.....a.b", ".......k...b.a.."},
     {2, 6, 1}},
    /* a toy box: clicks and blips, no snare */
    {16, 0.12f, 0.0f, 1,
     {"X.......o.......", "X.......o.....o.", "X.......o......."},
     {"................", "................", "..............g."},
     {"..-...-...-...-.", "..-...-...-...-.", "..-...-...-.-.-r"},
     {"..a.k..b..a.k...", "..a.k..b..a.k.b.", "..a.k..b.ab.k.ba"},
     {0, 6, 0}},
    /* two-step */
    {16, 0.14f, 2.0f, 0,
     {"X.........x.....", "X..x......x.....", "X.........x..x.."},
     {"....X.......X...", "....X..g....X..g", "....X..g.g..X.g."},
     {"..x-..x-..x-..x-", "..x-..xr..x-..o.", "..x-..x-..xr.-rr"},
     {"......k.........", "......k......a.b", "......k...b..a.."},
     {3, 8, 0}},
    /* a toy march, soft rolls on the snare */
    {16, 0.06f, 0.0f, 0,
     {"X.......X.......", "X.......X..x....", "X.......X...x..."},
     {"g.ggG.g.g.ggG.gg", "g.ggG.g.g.ggG.rr", "g.ggG.ggg.ggG.rr"},
     {"....x.......x...", "....x.......x.o.", "....x.......x.o."},
     {"................", ".........b...a..", ".........b.b.a.."},
     {6, 0, 6}},
    /* nearly nothing, in an echo */
    {16, 0.20f, 6.0f, 1,
     {"X...............", "X.........x.....", "X......x..x....."},
     {"........c.......", "........c.......", "........c.....g."},
     {"..x...x...x...x.", "..x...x...x...o.", "..x...x...x.t..."},
     {".............k..", "...k............", "...k.....b...a.."},
     {7, 0, 7}},
    /* slow half time */
    {16, 0.10f, 8.0f, 0,
     {"X......x........", "X......x.....x..", "X......x...x...."},
     {"........X.......", "........X......g", "........X...g.gG"},
     {"x.x.x.xrx.x.x.x-", "x.x.x.x.x.xrx.o.", "x.x.x.xrx.t.x.r-"},
     {"............b...", "....k.......b.a.", "....k......b.a.."},
     {3, 7, 0}},
    /* threes against the four */
    {16, 0.05f, 3.0f, 0,
     {"X..x..x...x..x..", "X..x..x...x.....", "X..x..x...x..x.x"},
     {"....X.......X...", "....X..g....X...", "....X..g....X.g."},
     {"x-x-x-x-x-x-x-x-", "x-x-x-x-x-x-x-o.", "x-x-x-x-x-r-x-o."},
     {"..........b..a..", "..........b.....", "..b..a....b..a.."},
     {8, 4, 8}},
    /* a waltz */
    {12, 0.10f, 3.0f, 0,
     {"X...........", "X.......o...", "X.......x..."},
     {"....c...c...", "....c...c..g", "....c...c.gg"},
     {"x.-.x.-.x.-.", "x.-.x.-.x.r.", "x.-.x.-.x.r-"},
     {"..b.......a.", "..b...b...a.", "..b...a.b.a."},
     {10, 11, 10}},
    /* six-eight */
    {12, 0.0f, 5.0f, 0,
     {"X.........o.", "X...o.....x.", "X...o...x..."},
     {"......X.....", "......X...g.", "......X.g.gG"},
     {"x.-.-.x.-.-.", "x.-.-.x.-.r.", "x.-.-.x.r.r."},
     {"....b.......", "....b.....a.", "....b...a.b."},
     {10, 11, 11}},
    /* a pulse under a quiet piece */
    {16, 0.06f, 0.0f, 1,
     {"x.......o.......", "x.......o.......", "x.......o.....o."},
     {"................", "................", "................"},
     {"..-...-...-...-.", "..-...-...-...-.", "..-...-...-...o."},
     {"s...s...s...s...", "s...s...s...s...", "s...s.b.s...s.a."},
     {0, 7, 0}},
};

/* fills: the last bar of a section, from its second half (a space keeps the beat's own step, "." stops it) */
typedef struct {
    const char *k, *s, *h, *p;
} fill_t;
static const fill_t FILLS[] = {
    {"                ", "            G.gG", "            t.r.", "                "},
    {"        X..x....", "        ....xg.G", "          r.r.o.", "                "},
    {"            ....", "            ....", "            ....", "            abab"},
    {"            ....", "            ....", "        x.-.....", "                "},
    {"            X...", "            g.rr", "            ....", "            ..a."},
    {"          x..x..", "            X..r", "        x.r.x.o.", "              b."},
};
static const fill_t FILLS12[] = {
    {"            ", "        G.gG", "        t.r.", "            "},
    {"        ....", "        ....", "        ....", "        abab"},
    {"        x...", "        g.rr", "        x.o.", "            "},
};
#define NFILL (int)(sizeof FILLS / sizeof FILLS[0])
#define NFILL12 (int)(sizeof FILLS12 / sizeof FILLS12[0])

static const char *const BASSES[][2] = {
    {"R_______________", "R_______________"},   /* 0 held */
    {"R_____.R__R_____", "R_____.R__R__a__"},   /* 1 with the hip-hop kick */
    {"R_R_......R_5___", "R_R_....8_R___a_"},
    {"R_________R_____", "R_________5___a_"},   /* 3 half time */
    {"R_.R_.R_..R_.5_.", "R_.R_.R_..R_.a_."},   /* 4 electro */
    {"..R_..R_..R_..R_", "..R_..R_..5_..8_"},   /* 5 off the beat */
    {"R_..5_..8_..5_..", "R_..5_..8_..a_.."},   /* 6 in quarters */
    {"R___R_____8_R___", "R___R_______5_a_"},   /* 7 dub */
    {"R_____8_____5___", "R_____8_____a___"},   /* 8 threes */
    {"R.R.R.R.R.R.R.R.", "R.R.R.R.R.R.5.a."},   /* 9 a pulse */
    {"R_______5___", "R_______a___"},           /* 10 a waltz */
    {"R_____5_..8_", "R_____5___a_"},           /* 11 six-eight */
};

/* arpeggios: the chord's notes from the bottom, 4 and up the next octave's */
static const char *const ARPS[] = {
    "0.1.2.3.4.3.2.1.", "0..1..2..3..2.1.", "0.2.1.3.0.2.1.3.", "0.2.4.2.0.2.4.2.", "3..2..1..3..2.1.",
    "0...2...1...3...", "..2...3...2...1.", "0121012101210121",
};
static const char *const ARPS12[] = {"0.1.2.3.2.1.", "0.2.1.2.0.2.", "0.2.3.1.2.3."};
#define NARP (int)(sizeof ARPS / sizeof ARPS[0])
#define NARP12 (int)(sizeof ARPS12 / sizeof ARPS12[0])
