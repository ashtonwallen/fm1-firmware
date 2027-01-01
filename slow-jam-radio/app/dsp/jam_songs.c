/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * SLOW JAM RADIO: ashtonwallen, 2027 */
/* The written material (included by jam.c): the songs, the beats, the fills, the bass lines and the keys' hands.
 *
 * A song's lines are written in scale degrees, a bar between each |. A note is its degree (1..7 in the song's mode, with
 * # or b before it), ^ or v an octave up or down, and its length. "<" before a note slides up into it, ">" lets it fall
 * off at its end; "-" is a rest. Lengths, in ticks: a 4/4 bar has 96, a 12/8 bar 72 (six to an eighth).
 *   4/4    t a 32nd (3), x a sixteenth triplet (4), s a sixteenth (6), r an eighth triplet (8), e an eighth (12),
 *          i a dotted eighth (18), q a quarter (24), j a dotted quarter (36), h a half (48), k a dotted half (72), w (96)
 *   12/8   s a sixteenth (3), e an eighth (6), i a dotted eighth (9), q a quarter (12), j a beat (18), h (24),
 *          k two beats (36), w the bar (72)
 * Letters add up: "he" is a half and an eighth.
 *
 * A chord is its root (a degree of the major scale, whatever the mode), its kind and, after a slash, another bass:
 *   M9 M7 69 a9  m9 m11 m7 m6 h7  13 9 7b9 7#5  s13 s9  o7
 * Chords in a bar share it evenly.
 *
 * A song: the opening (4 bars: chords, its tune), the verse (8: chords, tune, the answers in its gaps), the build
 * (4: chords, tune), the chorus (8: chords, tune, answers), the bridge (8: chords, tune) and the close (2). lift: how
 * many semitones the last chorus may go up. */

typedef struct {
    const char *name;
    uint8_t mode, twelve, lift;
    const char *hI, *mI, *hV, *mV, *aV, *hB, *mB, *hC, *mC, *aC, *hD, *mD, *hE, *mE;
} song_t;

enum { T_LOW, T_RING, T_METER, T_LIFT, T_SLOWER, T_HURRY, T_BLOCK, T_REASON, T_READ, T_SALT,
       T_STAIRS, T_COAT, T_FLOOR, T_BLANKET, T_SWEATER, T_N };

static const song_t SONGS[T_N] = {
    /* ---------------------------------------------------------------- 4/4 */
    {"Leave It on Low", MODE_MAJ, 0, 1,
     "4M9|3m7 6m9|2m9|5s13",
     "-h 5s 6s 1^e 6q|5j 3e -h|-h 1s 2s 3e 5q|2h -h",
     "4M9|3m7 6m9|2m9|5s13|4M9|3m7 6m9|2m9|5s13 #5o7",
     "-e 3s 5s 6e 5e 3q -q|-e 2s 3s 5e 3e 2e 1e -q|-e 1s 2s <4e 3e 1q 6ve 1e|2h -h|"
     "-e 3s 5s 6e 5e <1^q -e 6e|5q 3e 2e 3e 5e 3q|<4q 3e 1e 2j -e|1h -h",
     "-w|-w|-w|-h 5s 6s 1^e 2^e 1^e|-w|-w|-w|-h #5s 7s 2^s 4^s 2^e 7e",
     "6m9|3m7|4M9|5s13",
     "-e 6ve 1e 2e 3q 2e 1e|-e 7ve 1e 2e 3q 5q|6e 5e 6e 1^e <6h|-q 6e 1^e <2^h",
     "1M9|3m7 b3o7|2m9|5s13|1M9|3m7 b3o7|2m9 5s13|1M9",
     "<3^i 2^i 1^e 5q -q|2^i 7i 5e 6q -q|1^i 6i 4e 6q -e 5e|5e 6e 1^e 2^e <3^h|"
     "<3^i 2^i 1^e 5q -q|2^i 7i 5e 6q -e 5e|4e 6e 1^e 6e 2^s 3^s 2^s 1^s 6q|<1^h -h",
     "-k 5s 6s 1^e|-k 2^s 1^s 6e|-w|-w|-k 5s 6s 1^e|-w|-w|-h 3^s 2^s 1^s 6s 5q",
     "b6M7|b7s9|1M9|1M9|4m9|b713|3m7 67b9|2m9 5s13",
     "<1^j 5e b3^h|b3^e 1^e b7q 4h|5q 3e 5e <7h|-q 7e 1^e 2^q 5q|b6q 5e 4e <1^h|2^q 1^e b6e 5h|"
     "5q 7e 2^e <#1^q 3^q|4^q 3^e 1^e <2^q -q",
     "4M9 5s13|1M9", "6e 5e 3q 2h|1w"},
    {"Ring Twice", MODE_MIN, 0, 1,
     "1m9|b6M9|4m9|57#5",
     "-h 1^s 1^e 5s 7q|-h 1^s 1^e 5s 3q|-h 1^s 1^e 4s 6q|5h -h",
     "1m9|4m9|b7s13|b3M9 57#5|1m9|4m9|b7s13|b3M9 57#5",
     "5s 5e -s 3e 4e <5q -q|6s 5e -s 4e 3e 1q -q|4s 4e -s 3e 1e 3q 4e 3e|<5h -h|"
     "5s 5e -s 3e 4e 5e 7e <1^q|1^s 7e -s 6e 5e 4q -q|3e 4e 5e 4e 3e 1e 7vq|<2h -h",
     "-w|-w|-w|-h 5s 7s 1^e 7e 5e|-w|-w|-w|-h 7s 1^s 3^e 4^e 3^e",
     "b6M9|5m7 1m9|b6M9|b7s13 57#5",
     "-e 1s 1s 3e 4e 5q 3q|4q 2e 4e <5q 3q|-e 1s 1s 3e 5e <7q 5q|1^q 7e 6e <7h",
     "1m9|b6M9|b3M9|b7s13 57#5|1m9|b6M9|4m9 57#5|1m9",
     "1^s 1^e -s 7e 5e 7q -q|1^s 1^e -s 7e 5e 3q -q|5s 5e -s 7e 5e 4e 3e 2q|4e 3e 1e 3e <5h|"
     "1^s 1^e -s 7e 5e 7q -q|1^s 1^e -s 2^e 1^e <3^q -q|3^e 1^e 6e 1^e 7q 5q|<1^h -h",
     "-k 3^s 1^s 7e|-k 7s 5s 3e|-w|-w|-k 3^s 1^s 7e|-w|-w|-h 5s 7s 1^s 3^s 1^q",
     "4m9|b713|b3M9|b6M9|2h7|57b9|1m9|57#5",
     "6j 5e <1^h|7j 6e 5h|5j 4e <7h|3^j 2^e 1^h|<4^q 3^e 1^e 6h|6e 5e 4e #7e <2^h|1^k -q|-q 3e 4e 5q 7q",
     "4m9 57#5|1m9", "3^e 1^e 6q 5h|1^w"},
    {"Meter Still Running", MODE_MAJ, 0, 2,
     "4M9|3m7|2m9|1M9",
     "-s 5s 5s 6s 1^e 6e 3q -q|-s 5s 5s 6s 7e 5e 2q -q|-s 1s 2s 3s 4e 6e 1^q -q|2^e 1^j -h",
     "4M9|3m7|2m9|1M9|4M9|3m7|2m9|1M9",
     "-s 5s 5s 6s 5e 3e -h|-s 5s 5s 6s 5e 2e -h|-s 1s 2s 3s 4e 3e 1e 6ve 1q|2e <3j -h|"
     "-s 5s 5s 6s <1^e 6e -h|-s 5s 6s 7s <2^e 7e 5q -q|1^s 7s 6e 4e 6e 5e 4e 3q|3e 2e 1q -h",
     "-h 1^e 6e 5q|-h 7e 5e 3q|-w|-h 5s 6s 1^e 3^q|-h 3^e 1^e 6q|-w|-w|-h 1^s 2^s 3^e 5^q",
     "6m9|213|4M9|5s13",
     "6e 7e 1^q 7e 6e 3q|#4e 5e <6q #4e 3e 6q|6e 7e 1^q 3^e 1^e 6q|<2^k -q",
     "1a9 1a9/3|4M9 #4o7|5s13 #5o7|6m9 213|4M9|3m7 67b9|2m9 5s13|1M9",
     "5e <5q 3e 5q -q|6e <6q 5e 6q -q|1^e <1^q 6e 7q -q|1^e 7e 5e <6he|"
     "5e <5q 3e 6q -q|5e 5q 2e 3q <#1^q|1^q 6e 4e <3^q 2^q|1^h -h",
     "-k 6s 5s 3e|-k 1^s 6s #4e|-k 2^s 7s #5e|-w|-k 1^s 6s 5e|-w|-w|-h 5s 6s 1^s 2^s 3^q",
     "b3M9|b6M9|b3M9|b6M9|2m9|3m7 67b9|2m9|5s13",
     "5j 4e <b7h|5j b3e 1h|5j 4e <2^h|1^j b7e b3^h|1^q 6e 4e 3h|2^q 7e 5e b7q 5q|6e 1^e <4^q 3^e 1^e 6q|2^h -h",
     "2m9 5s13|169", "1^e 6e 4q 5e 6e 2^q|1^w"},
    {"Hold the Elevator", MODE_DOR, 0, 0,
     "1m11|413|1m11|413",
     "1s 3s -e 4s 3s 1e -h|-w|1s 3s -e 4s 5s 7e 5q -q|6q 5e 3e 1q -q",
     "1m11|413|1m11|413|1m11|413|b6M9|57#5",
     "1s 3s -e 4s 3s 1e -h|-q 3s 4s 5e 4s 3s 1e -q|1s 3s -e 4s 5s 7e <5q -q|6q 5e 3e 1q -q|"
     "1s 3s -e 4s 3s 1e -h|-q 5s 6s 7e <1^q 7e 5e|1^e 7e 5e 3e 5q -q|4e 3e -e 7ve <#7vh",
     "-h 7s 1^s 3^e 1^q|-w|-w|-k 1^s 3^s 4^e|-h 7s 1^s 3^e 4^q|-w|-k 5s 7s 1^e|-w",
     "b3M9|b79|b6M9|57#5",
     "5j 4e <7q 5q|4j 2e 7vq 4q|5j 3e <1^q 7q|<#7h -h",
     "1m9|413|b3M9 b6M9|57#5|1m9|413|b6M9 57#5|1m11",
     "1e 3e 5e 7e <1^q -q|1^e 7s 1^s 6e 5e 3q -q|2e 4e 5e 7e <3^q -q|3^e 2^e 7e 5e 7h|"
     "1e 3e 5e 7e <1^q -q|1^e 7s 1^s 2^e 1^e <3^q -q|3^e 1^e 7e 5e 4q 3q|1h -h",
     "-k 1^s 7s 5e|-k 5s 6s 7e|-w|-w|-k 1^s 7s 5e|-w|-w|-h 5s 7s 1^s 3^s 4^e 3^e",
     "4m9|4m9|b7s13|b713|b3M9|b3M9|2h7|57#5",
     "1^q b6e 5e 4h|-q 5e b6e 1^q <3^q|4^q 3^e 1^e 7h|2^q 1^e 7e 5h|7q 5e 4e 2h|-q 3e 5e 7q <2^q|"
     "1^q b6e 4e 2h|3e 4e 5e 7e <#7h",
     "b6M9 57#5|1m9", "3^e 1^e 7e 5e #7h|1^w"},
    {"Say It Slower", MODE_MAJ, 0, 1,
     "1M9|#1o7|2m9|5s13",
     "-q 5e 7e 2^q 1^e 7e|b7e 5e 3q -h|-q 4e 6e 1^q 6e 4e|3h -h",
     "1M9|#1o7|2m9|5s13|1M9|#1o7|2m9|4m6 5s13",
     "-q 5q <7j 5e|5q <b7j -j|-q 4e 6e <1^j 6e|5e 6e 3h -q|"
     "-q 5q 7e <2^j|3^e #1^e b7q 5q -q|-e 4e 6e 1^e <4^j 3^e|1^q b6q 5h",
     "-w|-h -e 5s b7s #1^e 3^e|-w|-k 6s 1^s 2^e|-w|-k 5s b7s #1^e|-w|-w",
     "6m9|3m7|4M9 4m9|5s13",
     "3e 5e 6q <1^h|7e 1^e 2^q 7h|6e 1^e <3^q b3^q 1^q|2^k -q",
     "1M9|37#5|6m9|5m9 19|4M9|3m7 67b9|2m9 5s13|1M9",
     "5e <3^q 1^e 2^q 5q|#5e <2^q 1^e #5h|6e <3^q 1^e 2^q 6q|b7e <2^q 1^e b7q 5q|"
     "6e <3^q 1^e 5h|5e <2^q 7e b7q 5q|4e 1^q 6e 3^q 2^q|<1^h -h",
     "-w|-w|-w|-w|-w|-w|-w|-h 5s 6s 1^s 3^s 2^q",
     "4M9|4m9|3m7|67b9|2m9|213|5s13|5s13",
     "<3^j 1^e 6h|b3^j 1^e b6h|2^j 7e 5h|#1^j 3^e 5h|4^j 3^e 1^h|#4^j 3^e 6h|<5^h 3^q 2^q|2^h -h",
     "4m9 5s13|1M9", "b6e 1^e b3^q 2^h|<3^w"},
    {"Nobody's Hurry", MODE_MIN, 0, 0,
     "1m9|4m9|b6M9|57b9",
     "5s 6s 5s 3s 1q -h|6s 1^s 6s 5s 4q -h|7s 1^s 7s 5s 3q -h|6e 4e 2e #7ve -h",
     "1m9|1m9|4m9|4m9|b6M9|b6M9|57b9|57b9",
     "-e 5s 6s 5e 3e 1q -q|-e 1s 2s 3e 5e 7q 5q|<6j 5e 4e 3e 1q|-e 1s 3s 5e 4e 3q -q|"
     "-e 3s 5s 7e 5e 3q -q|-e 3s 5s 1^e 7e 5h|6e 5e 4e 2e #7vq -q|2e 4e 6e 5e #7h",
     "-w|-w|-w|-k 5s 4s 3e|-w|-w|-k 2s 4s 6e|-w",
     "4m9|b713|b3M9|2h7 57b9",
     "1^j 6e 5q 4q|2^j 1^e 7q 5q|7j 5e <2^q 7q|1^q 6q #7h",
     "1m9 b7s13|b6M9 57b9|1m9 b7s13|b6M9 57b9|4m9 b713|b3M9 b6M9|2h7 57b9|1m9",
     "1^q 5e 1^e 7q 4q|1^q 5e 1^e #7q 2^q|3^q 2^e 1^e <4^q 3^q|3^q 1^e 3^e 2^h|"
     "1^q 6e 1^e 2^q 1^q|7q 5e 7e 1^q 5q|6e 4e 6e 1^e #7q 2^q|<1^h -h",
     "-w|-w|-w|-k 6s 4s 2e|-w|-w|-w|-h 5s 6s 5s 3s 1q",
     "b6M9|b6M9|b3M9|b3M9|4m9|4m9|57b9|57b9",
     "3q 5e 7e 1^e 7e 5q|-e 3^s 1^s 7e 5e 3h|2q 5e 7e 2^e 7e 5q|-e 3^s 2^s 7e 5e 4h|1q 6e 1^e 3^e 1^e 6q|"
     "-e 4^s 3^s 1^e 6e 5h|4e 6e #7e 2^e 4^q 2^q|6e 5e 4e 2e #7vq -q",
     "4m9 57b9|1m9", "4e 3e 2q #7vh|1w"},
    {"One More Block", MODE_MAJ, 0, 2,
     "2m9|5s13|1M9|6m9 67b9",
     "-e 1s 4s 6e 1^e 6q -q|-e 1s 4s 6e 1^e <2^q -q|-e 3s 5s 7e 2^e 7q -q|6r 5r 3r 1q -h",
     "2m9|5s13|1M9|6m9 67b9|2m9|5s13|1M9|6m9 67b9",
     "-e 1e 4e <6i 5s 4e -q|-e 1e 4e <6i 5s 3e -q|-e 3e 5e <7i 6s 5e -q|3r 5r 3r 1q -h|"
     "-e 1e 4e 6i 1^s 6e -q|-e 1e 4e 6i 1^s 2^e -q|<3^i 2^s 1^e 7e 5q -q|6r 5r 3r 5h -q",
     "-k 1^s 6s 4e|-w|-k 2^s 7s 5e|-h 3^s #1^s b7s 5s 3q|-w|-w|-w|-w",
     "4M9|3m7|2m9|5s13",
     "6q 5e 3e <5h|5q 3e 2e 3h|4q 3e 1e <6h|5e 6e 1^e 2^e 1^q -q",
     "1M9|4M9|1M9|4M9|6m9|29|2m9 5s13|1M9",
     "5i 6i 1^e <3^q -q|3^i 1^i 6e 5q -q|5i 6i 1^e <2^q -q|2^i 1^i 6e 5q -q|"
     "<3^j 3^e 2^e 1^e 6q|#4j 6e 1^e 6e #4q|4e 6e 1^e 3^e 2^q 1^q|1^h -h",
     "-k 5^s 3^s 1^e|-k 1^s 6s 3e|-k 5^s 3^s 1^e|-w|-w|-w|-w|-h 5s 6s 1^s 3^s 5^q",
     "b6M9|b7s13|b6M9|b7s13|b3M9|4m9|2m9|5s13",
     "<b3^j 2^e 1^h|4^j b3^e 1^h|b3^j 1^e 5h|4e 5e b7q 1^h|2^j b7e 5h|1^j b6e 5h|1^e 6e 4e 6e 1^e 3^e 4^q|3^h 2^q -q",
     "4M9 5s13|1M9", "6i 5i 3e 2h|5w"},
    {"Reason to Stay In", MODE_MAJ, 0, 1,
     "4M9|1M9|4M9|4m9 b713",
     "3e 3e 5i 3s -h|2e 2e 5i 2s -h|3e 3e 5i 6s 1^q -q|b6e 5e 4q -h",
     "4M9|1M9|4M9|1M9|4M9|3m7|2m9|5s13",
     "3e 3e <5i 3s -h|2e 2e <5i 2s -h|3e 3e 5i 6s <1^q -q|7q 5e 3e 2q -q|"
     "3e 3e <5i 3s -q 5e 6e|7e 7e 5e <2^j -q|1^e 6e 4e 1e 3q 4q|<3h -h",
     "-h 1^s 7s 6e 3q|-h 7s 6s 5e 2q|-w|-w|-w|-w|-w|-h 6s 1^s 3^e 2^q",
     "6m9|5m9 19|4M9|4m9 b713",
     "1^q 7e 6e 3h|b7q 6e 5e <3^q 2^q|1^q 3^e 1^e 6h|b6q 1^q <2^h",
     "1M9|5m9 19|4M9|4m9 b713|3m7 67b9|2m9 5s13|4M9 4m9|1M9",
     "5q 3e 5e <7j -e|b7q 5e b7e <2^j -e|1^q 6e 1^e <3^j -e|b3^q 1^e b6e 5q -q|"
     "2^q 7e 5e <#1^q 3^q|4^q 3^e 1^e 6q 2^q|1^q 6e 1^e b6q 1^q|2^e 1^j -h",
     "-w|-w|-w|-k 4s 5s b6e|-w|-w|-w|-h 5^s 3^s 2^s 1^s 5q",
     "2m9|3m7|4M9|3m7|2m9|3m7|4m9|5s13",
     "4q 6e 1^e <3^h|2^q 7e 5e 2h|6q 1^e 3^e <5^h|5^q 2^e 7e 5h|4q 6e 1^e <4^h|2^q 7e 5e 7h|1^q b6e 5e <b3^h|2^h -h",
     "4M9 4m9|1M9", "1^q 6e 1^e b6h|5w"},
    {"Your Exact Words", MODE_MIN, 0, 1,
     "1m9|b3M9|b6M9|57#5",
     "1^e 1^e 3^e 1^i 7s 5e -q|-w|5e 5e 1^e 7i 5s 3e -q|-w",
     "1m9|1m9|b6M9|57#5|1m9|1m9|b6M9|57#5",
     "-q 1^e 7e 5q 4e 3e|<5h -h|-q 1^e 7e 5q 3e 1e|3j 4e -h|"
     "-q 1^e 7e 5q 7e 1^e|<3^j 1^e -h|1^e 7e 5e 3e 5q 1q|7vh -h",
     "-w|-h 3^s 4^s 5^e 3^q|-w|-h 5s 7s 3^s 5^s 4^q|-w|-h 5s 4s 3e 1q|-w|-h 3s 4s 5s 7s 3^q",
     "4m9|b7s13|b3M9|57#5",
     "6e 6e 5e 4e <6q 1^q|5e 5e 4e 3e <5q 7q|7e 7e 5e 3e <7q 2^q|3^q 7q #7h",
     "1m9|b3M9|b6M9|57#5|1m9|b3M9|b6M9 57#5|1m9",
     "1^e 1^e <3^e 1^i 7s 5e -q|7e 7e <2^e 7i 5s 4e -q|5e 5e <1^e 7i 5s 3e -q|4e 3e 4e 5i 7s <3^q -e|"
     "1^e 1^e <3^e 1^i 7s 5e -q|7e 7e 2^e 4^i 3^s 2^e -q|1^e 3^e 1^e 5e 7q 3q|1q 5e 7e <1^q -q",
     "-k 5s 7s 1^e|-k 4^s 3^s 2^e|-k 3^s 1^s 5e|-w|-k 5s 7s 1^e|-w|-w|-w",
     "4m9|4m9|1m9|1m9|2h7|57b9|1m9 b7s13|b6M9 57#5",
     "1^k 6q|5h <3^h|2^k 1^q|7h 5h|6q 1^q <4^h|2^q #7q 6h|1^q 5q 7q 4q|3^q 1^q <#7h",
     "b6M9 57#5|1m9", "1^q 5q 3q #7vq|1w"},
    {"Salt and Cinnamon", MODE_MAJ, 0, 0,
     "4M9|b713|3m7|6m9",
     "3^s 3^e 1^s 6q -h|2^s 2^e 1^s b6q -h|2^s 2^e 7s 5q -h|1^s 1^e 7s 5q -h",
     "4M9|b713|3m7|6m9|2m9|3m7|4M9|5s13",
     "6s 6e 5s <3q -h|5s 5e 4s 2q -h|5s 5e 3s 2e 3e 5q -q|6s 5e 3s 1q -h|"
     "1s 1e 2s 4e 6e <1^q -q|2^s 7e 5s <2^q -h|1^s 6e 3s 5e 6e 1^q -q|<2^h -h",
     "-h 1^s 3^s 5^e 3^q|-h b6s 1^s 2^e 4^q|-w|-h 3s 5s 7e 1^q|-w|-w|-w|-h 5s 6s 2^s 3^s 1^q",
     "4m9|b713|1M9|67b9",
     "1^e b6e 5e b6e <1^h|2^e 1^e b6e 5e b7h|7q 5e 7e <2^h|b7e 5e 3e 5e <#1^h",
     "2m9|5s13|3m7|6m9|2m9|5s13|1M9 4M9|1M9",
     "4i 6i 1^e <3^j -e|1^i 6i 4e <3j -e|5i 7i 2^e <3^j -e|1^i 7i 5e <3j -e|"
     "4i 6i 1^e <4^j -e|3^i 1^i 6e <2^j -e|2^i 1^i 5e 6q 1^q|1^h -h",
     "-w|-w|-w|-w|-w|-w|-w|-h 3^s 1^s 6s 5s 3q",
     "4m9|3m7|b3o7|2m9|4m9|3m7|b3M9 b6M9|b2M9 5s13",
     "5q b6e 1^e <b3^h|2^q 7e 5e 7h|#4q 6e 1^e b3^h|3^q 1^e 6e 4h|5q b6e 1^e <b3^h|3^q 2^e 7e 5h|"
     "b7q 5q b3^q 1^q|4q b6q 5h",
     "4M9 b713|1M9", "6e 5e 3q b6q 5q|3w"},
    /* --------------------------------------------------------------- 12/8 */
    {"Eleven Stairs Up", MODE_MAJ, 1, 1,
     "1M9 #1o7|2m9 5s13|1M9 #1o7|2m9 5s13",
     "5e 7e 2^e 1^e 7e 5e b7e 5e 3e b7q 5e|1^e 6e 4e 6e 1^e 3^e 2^j -j|"
     "5e 7e 2^e 3^e 2^e 7e b7e 5e 3e #1^q 3^e|4^e 3^e 1^e 6j 5k",
     "1M9 #1o7|2m9 5s13|1M9 #1o7|2m9 5s13|4M9 #4o7|3m7 67b9|2m9|5s13",
     "3e 4e 5e <5j b7q 5e -j|4e 5e 6e <6j 5q 3e -j|3e 4e 5e <1^j b7q 5e -j|6q 5e 4j <2j -j|"
     "6e 7e 1^e <1^j b3^q 1^e 6j|2^q 7e 5j b7q 5e 3j|4e 6e 1^e <3^k 1^j|2^k -k",
     "-w|-w|-w|-kj 5e 6e 1^e|-w|-w|-w|-k 6s 1^s 2^s 1^s 6e 5j",
     "6m9 6m9/5|4M9 4m9|3m7 67b9|2m9 5s13",
     "1^q 7e 6j -e 3e 5e 6j|1^q 3^e 1^j b6q 1^e b3^j|2^q 7e 5j <3^j #1^j|4^j 3^q 1^e <2^k",
     "1M9 37#5|6m9 19|4M9 4m9|3m7 67b9|1M9 37#5|6m9 19|2m9 5s13|1M9",
     "<3^j 2^q 1^e 1^j #5j|6j 1^q 3^e <2^j b7j|6j 1^q 3^e <b3^j 1^j|2^j 7q 5e 5j -j|"
     "<3^j 2^q 1^e 1^j #5j|6j 1^q 3^e <5^j 3^j|4^j 3^q 1^e 2^j 6j|<1^k -k",
     "-w|-w|-w|-kj 3^e #1^e b7e|-w|-w|-w|-k 5e 6e 1^e 3^j",
     "b6M9 b7s13|1M9|b6M9 b7s13|1M9|4m9|3m7 67b9|29|5s13",
     "<b3^j 1^q b6e 1^j 4j|5j 3q 5e <7k|b3^j 1^q b6e <4^j b3^j|3^k 5j -j|1^j b6q 5e 4j <b3^j|"
     "2^j 7q 5e #1^j 3^j|#4j 6q 1^e <3^k|2^k -k",
     "4M9 4m9|1M9", "6q 1^e 3^j b3^q 1^e b6j|1^w"},
    {"Your Coat, My Chair", MODE_MIN, 1, 1,
     "1m9|b6M9|4m9|57#5",
     "1e 3e 5e 7e 5e 3e 2^j -j|1e 3e 5e 7e 5e 3e 1^j -j|1e 4e 6e 1^e 6e 4e 3^j -j|7ve 3e 4e 7e 4e 3e #7j -j",
     "1m9|4m9|b7s13 b713|b3M9|b6M9|2h7|57b9|57#5",
     "5j 5q 4e 3j 1j|1j 3q 4e <5k|4j 4q 3e 2j 1j|2q 3e <5k -j|"
     "5j 1^q 7e 5j 3j|1q 4e <6k -j|6q 5e 4j 2j #7vj|3k -k",
     "-w|-w|-w|-kj 7e 5e 4e|-w|-kj 4^e 1^e 6e|-w|-k 5e 7e 3^e 4^j",
     "4m9|b713|b3M9|57#5",
     "6q 1^e <3^k 1^j|2^q 1^e 7k 5j|7q 2^e <4^k 2^j|3^k <#7k",
     "1m9|b6M9|b3M9|57#5|4m9|1m9|2h7 57b9|1m9",
     "1^j 1^q 7e <5k|1^j 1^q 3^e 7k|2^j 2^q 7e 5k|3^j 3^q 4^e <#7k|"
     "1^j 1^q 3^e <5^k|3^j 2^q 1^e 5k|6j 1^q 4^e 2^j #7j|<1^k -k",
     "-w|-w|-w|-w|-w|-w|-w|-k 3^e 1^e 7e 5j",
     "b6M9|b7s13|b3M9|4m9|b6M9|b7s13|57b9|57b9",
     "<3^k 1^j 7j|1^k 5j 4j|5j 7q 2^e <4^k|3^j 1^q 6e 5k|3^k <5^j 3^j|4^k 3^j 1^j|2^j 4^q 2^e #7j 6j|5j 4q 2e #7vk",
     "4m9 57#5|1m9", "3^j 1^j 7j #7j|1^w"},
    {"Kitchen Floor", MODE_MAJ, 1, 2,
     "1M9 6m9|2m9 5s13|1M9 6m9|2m9 5s13",
     "3^q 2^e 5j 1^q 7e 3j|1^q 6e 4j 6q 5e 2j|3^q 2^e 5j 3^q 1^e 5j|4^q 3^e 1^j 2^k",
     "1M9 6m9|2m9 5s13|3m7 6m9|2m9 5s13|1M9 6m9|2m9 5s13|4M9 5s13|1M9 19",
     "-e 3e 5e <6j 5j -j|-e 2e 4e <6j 4j -j|-e 5e 6e <7j 6q 5e 3j|4q 6e 3j 2j -j|"
     "-e 3e 5e 6j <1^j -j|-e 6e 7e 1^j 6j -j|6q 1^e <3^j 2^q 1^e 6j|1^k -k",
     "-w|-kj 4^e 3^e 1^e|-w|-kj 3^e 1^e 6e|-w|-kj 2^e 1^e 6e|-w|-k 5e b7e 2^e 3^j",
     "4M9|3m7|2m9|5s13",
     "6j 6q 5e <3k|5j 5q 3e 2k|4j 4q 6e <1^k|2^k -e 5e 6e 2^j",
     "1M9 1M9/3|4M9 4m9|3m7 67b9|2m9 5s13|1M9 1M9/3|4M9 4m9|2m9 5s13|1M9",
     "5j <3^q 2^e 3^j 5j|1^j 3^q 1^e <b3^j 1^j|2^j 7q 5e b7j 5j|1^q 6e 4j 2k|"
     "5j <3^q 2^e 5^j 3^j|1^j 3^q 5^e <b3^j 1^j|4^j 3^q 1^e 6j 2^j|<1^k -k",
     "-w|-w|-w|-w|-w|-w|-w|-k 3^e 2^e 1^e 5j",
     "6m9|3m7|4M9|1M9|6m9|29|2m9|5s13",
     "1^q 7e 6j 3k|7q 6e 5j 2k|6q 5e 3j <1^k|3^q 2^e 1^j 5k|1^q 3^e 3^j 2^j 1^j|#4q 6e 1^j <3^k|4^q 3^e 1^j 6k|2^k -k",
     "2m9 5s13|1M9", "4q 6e 1^j 3^j 2^j|1^w"},
    {"Half the Blanket", MODE_MAJ, 1, 1,
     "1a9 19/3|4M9 #4o7|1a9/5 67b9|2m9 5s13",
     "5e 1^e 3^e 2^j b7e 3e 5e b7j|6e 1^e 3^e 3^j 1^e b3^e 6e 1^j|5e 1^e 3^e 5^j b7e 3^e 5e #1^j|4^e 1^e 6e 4j 2^k",
     "1a9 19/3|4M9 #4o7|1a9/5 67b9|2m9 5s13|1a9 19/3|4M9 #4o7|5s13|1M9",
     "3e 5e 6e <5j 5q 3e b7j|6j 5q 3e 1^q b3^e 1^j|5j 3q 5e b7q 5e 3j|4q 5e <6j 5q 3e 2j|"
     "3e 5e 6e <1^j 5q 3e b7j|6j 1^q 3^e <b3^q 1^e 6j|1^j 6q 1^e <2^k|1^k -k",
     "-w|-w|-w|-w|-w|-w|-w|-k 5e 6e 1^e 3^j",
     "6m9 5m9|4M9|2m9 3m7|4M9 5s13",
     "3^q 2^e 1^j b7q 1^e <2^j|1^q 6e 5j 3k|4q 6e 1^j 5q 7e <2^j|3^q 1^e 6j 2^k",
     "1M9|37#5|6m9|29|4M9 5s13|3m7 67b9|2m9 5s13|1M9",
     "5k <3^k|2^j 1^j #5k|6k <3^k|2^j 1^j #4k|6j 1^j 2^j 3^j|<5^j 2^j #1^j 3^j|4^j 3^q 1^e 2^k|<1^k -k",
     "-w|-w|-w|-w|-w|-w|-w|-k 1^e 3^e 5^e 3^j",
     "b3M9|b6M9|b3M9|b6M9|4m9|1M9/5|67b9|2m9 5s13",
     "b7j 5q 4e 2^k|1^j b7q 5e <b3^k|b7j 2^q 4^e <5^k|b3^j 1^q 5e 1^k|b6j 5q b6e 1^j <b3^j|3^j 2^q 1^e 5k|"
     "#1^j 3^q 5^e b7k|6q 1^e 4^j 2^k",
     "4M9 4m9|1a9", "6j 1^j b6j 1^j|1^w"},
    {"Borrowed Sweater", MODE_DOR, 1, 0,
     "1m9|413|1m9|413",
     "1e 5e 7e 2^j 3^e 2^e 7e 5j|3e 6e 1^e 2^j 1^k|1e 5e 7e 2^j 3^e 4^e 5^e 3^j|2^q 1^e 6j 5k",
     "1m9|413|1m9|413|b6M9|b3M9|2h7|57#5",
     "-j 5e 7e 1^e 7j 5j|-j 5e 3e 4e <6j 5j|-j 5e 7e 1^e <3^j 1^j|2^q 1^e 6k -j|"
     "1^j 7q 5e 3k|2^j 7q 5e 4k|4q b6e 1^j 2^q 3^e 1^j|7k -k",
     "-w|-w|-w|-kj 1^e 3^e 4^e|-w|-w|-w|-k 3e 5e 7e 3^j",
     "4m9|1m9|4m9|57#5",
     "1^j b6q 5e 4k|5j 3q 2e 1k|1^j b6q 1^e <3^k|4^j 3^j <#7k",
     "1m9 413|b3M9 57#5|1m9 413|b3M9 57#5|b6M9 b7s13|1m9 413|b6M9 57#5|1m9",
     "1^q 1^e <5j 6q 5e 3j|7q 7e <5j 3^j #7j|1^q 1^e 5j <2^q 1^e 6j|7q 2^e <4^j 3^k|"
     "3^q 1^e 5j 4^q 3^e 1^j|5q 7e <1^j 6q 5e 3j|1^q 7e 5j 7j #7j|<1^k -k",
     "-w|-w|-w|-w|-w|-w|-w|-k 1^e 7e 5e 3j",
     "b6M9|b6M9|b3M9|b3M9|4m9|4m9|2h7|57#5",
     "5q 3e 1j 3q 5e 7j|1^j 7q 5e <3k|7q 5e 2j 5q 7e 2^j|3^j 2^q 7e 5k|1^q b6e 4j b6q 1^e <3^j|5^j 3^q 1^e b6k|"
     "4^q 3^e 1^j b6j 4j|3j 4q 7e <#7k",
     "b6M9 57#5|1m9", "1^j 5j 7j #7j|1^w"},
};

/* ------------------------------------------------------------ beats --- */
/* each: bars one and two, and the variation that takes every fourth bar's place. Kick X x o; the backbeat X x (a snap, a
 * clap or a snare: the kit's), g a ghost, c a rim; hats X x -, o open, r two in a step, t three over two steps; then the
 * small percussion: s a shaker, h l a conga high and low */
typedef struct {
    uint8_t steps;
    float swing;                                 /* how late the off sixteenths come, as a part of one (a third: triplets) */
    float lag;                                   /* the backbeat behind the beat, ms */
    const char *k[3], *s[3], *h[3], *p[3];
    uint8_t bass[3], comp[3];
} beat_t;
enum { G_SNAP, G_BOOM, G_RIM, G_SWING, G_SPARSE, G_LEAN, G_TWO, G_ROLL, G_HUSH, G_N };
static const beat_t BEATS[G_N] = {
    /* the plain slow jam: the kick's pickup into three, snaps behind the beat */
    {16, 0.20f, 9.0f,
     {"X......x..x.....", "X......x..x..x..", "X..x...x..x....."},
     {"....X.......X...", "....X.......X...", "....X.......X..g"},
     {"x.-.x.-.x.-.x.-.", "x.-.x.-rx.-.x.-.", "x.-.x.-.x.-.t.-."},
     {"..s...s...s...s.", "..s...s...s...s.", "..s...s...s...sh"},
     {1, 2, 3}, {1, 2, 1}},
    /* a long boom and busy hats */
    {16, 0.10f, 6.0f,
     {"X.........x.....", "X......x..x.....", "X.........x..x.."},
     {"....X.......X...", "....X.......X...", "....X.......X.g."},
     {"x-x-x-x-x-xrx-x-", "x-x-t.x-x-x-x-rr", "x-x-x-x-t.x-x-o."},
     {"................", "................", "..............h."},
     {4, 4, 3}, {0, 1, 2}},
    /* a rim, a shaker and two congas */
    {16, 0.14f, 4.0f,
     {"X.....x.X.....o.", "X.....x.X...x...", "X.....x.X..o..x."},
     {"....c.......c...", "....c..g....c...", "....c.......c.g."},
     {"................", "..............o.", "................"},
     {"s.shs.ssshs.s.ll", "s.shs.ssshs.h.ll", "s.shs.hlshs.lhll"},
     {3, 1, 2}, {1, 1, 2}},
    /* swung hard, the kick busy */
    {16, 0.31f, 5.0f,
     {"X..x..x...xx....", "X..x..x...x..x..", "X..x..x.x.xx...."},
     {"....X..g.g..X..g", "....X..g.g..X...", "....X..g.g..X.gg"},
     {"x-x-x-x-x-x-x-x-", "x-x-x-x-x-x-x-o.", "x-x-x-x-x-x-t.-r"},
     {"................", "..........h..l..", "..........h.hl.."},
     {5, 1, 5}, {3, 2, 3}},
    /* nearly nothing */
    {16, 0.16f, 10.0f,
     {"X...............", "X.........x.....", "X.............x."},
     {"....X.......X...", "....X.......X...", "....X.......X..."},
     {"....-.......-...", "....-.......-.-.", "....-.......-.r."},
     {"..s...s...s...s.", "..s...s...s...s.", "..s...s...s..sss"},
     {6, 2, 6}, {0, 1, 0}},
    /* leaning forward: the kick on the "and" of two */
    {16, 0.24f, 7.0f,
     {"X.....X...x.....", "X.....X...x..x..", "X.....X..xx....."},
     {"....X.......X...", "....X..g....X...", "....X.......X.g."},
     {"x-x-x-x-x-x-x-x-", "x-x-x-xrx-x-x-o.", "x-x-x-x-x-x-t.x-"},
     {"..s...s...s...s.", "..s...s..hs.l.s.", "..s...s...s...s."},
     {2, 5, 1}, {2, 1, 2}},
    /* 12/8: the ballad */
    {12, 0.0f, 9.0f,
     {"X....xX.....", "X....xX...x.", "X....xX....."},
     {"...X.....X..", "...X.....X..", "...X.....X.g"},
     {"x--x--x--x--", "x--x--x--x-r", "x--x--x--xr-"},
     {"............", "............", "............"},
     {1, 2, 0}, {1, 2, 1}},
    /* 12/8: rolling, a push into the third beat */
    {12, 0.0f, 7.0f,
     {"X.......x...", "X....x..x...", "X..x....x..x"},
     {"...X.....X..", "...X.....X.g", "...X..g..X.g"},
     {"x.-x.-x.-x.-", "x.-x.-x.-x-r", "x.-x.-xr-x.o"},
     {"s.ss.ss.ss.s", "s.ss.ss.ss.s", "s.ss.ss.ss.s"},
     {2, 1, 2}, {2, 1, 1}},
    /* 12/8: a rim and a shaker */
    {12, 0.0f, 5.0f,
     {"X.....x.....", "X.....x..o..", "X....ox....."},
     {"...c.....c..", "...c.....c..", "...c.....c.g"},
     {"............", "............", "...........o"},
     {"s.ss.ss.hs.l", "s.ss.ss.hs.l", "s.ss.ss.hshl"},
     {0, 1, 2}, {1, 1, 0}},
};

/* fills: the last bar of a section (a space keeps the beat's own step, "." stops it) */
typedef struct {
    const char *k, *s, *h, *p;
} fill_t;
static const fill_t FILLS[] = {
    {"                ", "              gg", "            t.r.", "                "},
    {"          x.....", "            X..X", "            ....", "                "},
    {"            ....", "            X...", "            ttt.", "                "},
    {"                ", "              X.", "        t.t.x.o.", "                "},
    {"            x.x.", "            X...", "            ..o.", "             hll"},
};
static const fill_t FILLS12[] = {
    {"            ", "          gg", "         trr", "            "},
    {"         ...", "         X.X", "         ...", "            "},
    {"         x.x", "         X..", "         .-o", "            "},
    {"            ", "         XgX", "      x-xrrr", "            "},
};
#define NFILL (int)(sizeof FILLS / sizeof FILLS[0])
#define NFILL12 (int)(sizeof FILLS12 / sizeof FILLS12[0])

/* bass, two bars each. R the root struck, r the root slid to from the note before, 5 8 7 the fifth, octave and seventh
 * struck, f o the fifth and octave slid to, a A the step into the next root (slid to, struck), _ held, . silent */
static const char *const BASS16[][2] = {
    {"R_______________", "R_______________"},
    {"R_____.R__R_____", "R_____.R__R___a_"},
    {"R_____..R____.R_", "R_____..R_f___a_"},
    {"R______R__R_____", "R______R__5___A_"},
    {"R_________R_____", "R_________R_o_a_"},   /* long ones */
    {"R_.R_.R___.RR_8_", "R_.R_.R___.R5_A_"},
    {"R_____________..", "R_________o_r_a_"},
};
static const char *const BASS12[][2] = {
    {"R___________", "R_________a_"},
    {"R____.R_____", "R____.R__f_a"},
    {"R__..RR__..R", "R__..RR__5_A"},
};

/* the keys' left and right hands together, two bars each. R the chord rolled, C struck, c short, t its top two notes,
 * P the next bar's chord, early */
static const char *const COMP16[][2] = {
    {"R...............", "R.........t....."},
    {"R.....C...t.....", "R.....C...t...P."},
    {"R..c......C...P.", "...c..t...C...P."},
    {"C..C..c...c.C...", "..c.C..c..c...P."},
};
static const char *const COMP12[][2] = {
    {"R...........", "R.....t....."},
    {"R..t.tC..t.t", "R..t.tC..t.P"},
    {"R..C.tC..C.t", "R..C.tC..C.P"},
};
