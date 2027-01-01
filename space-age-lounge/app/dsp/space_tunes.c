/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * SPACE-AGE LOUNGE: ashtonwallen, 2027 */
/* The written material (included by space.c): the tunes and the rhythms.
 *
 * Every tune is written in C (major or minor), a bar between each |. A note is its letter (b after it: flat, #: sharp),
 * ^ or v an octave up or down from the octave of middle C, and its length: s a sixteenth, e an eighth, i a dotted
 * eighth, q a quarter, j a dotted quarter, h a half, k a dotted half, w a whole, t an eighth in a triplet, r a quarter
 * in a triplet; "-" is a rest. Chords are written by name, a bar between spaces, two in a bar with a comma (in three
 * four the second comes on the third beat), @ another bass.
 *
 *   I   four bars of intro          A   the tune's first part, its first ending in bars 7 and 8
 *   Z   those two bars the second time   B   the middle part      V   a solo on A
 *   T   the tag: two bars, twice over    (m the tune, a the answers from the other side, ch the chords) */

/* the rhythms (RHY below) */
enum { G_BOLERO, G_BEGUINE, G_CHACHA, G_FOX, G_BOUNCE, G_LAGOON, G_WALTZ, G_BALLAD, G_N };

typedef struct {
    const char *name;
    uint8_t minor, rhythm, bpm;
    const char *chI, *mI, *chA, *mA, *aA, *chZ, *mZ, *aZ, *chB, *mB, *aB, *mV, *chT, *mT, *aT, *fin;
} tune_t;

enum { T_PHONE, T_TABLE, T_PARAKEET, T_GARDENIA, T_FORMICA, T_PINEAPPLE, T_GANTRY, T_ZODIAC, T_CANOE, T_APOGEE,
       T_COUNT, T_RADIO, T_TIETACK, T_CHAIR, T_VENUS, T_GYRO, T_STORIES, T_OLIVES, T_SWITCH, T_GLOVES, T_MONORAIL,
       T_FLAMINGO, T_BATH, T_ESCALATOR, T_N };

static const tune_t TUNES[T_N] = {
    {"Chartreuse Telephone", 0, G_BOLERO, 94,
     "CM7 DbM7@C CM7 Dm7,G7#5",
     "-e ge be ^ee ^dq be ge|-e abe ^ce ^fe ^ebq ^ce abe|-e ge be ^ee ^dh|-w",
     "CM7 EbM7 Dm7 Db7#11 CM7 EbM7 Dm7,G7b9 Em7,A7#5",
     "er gr br ^dh|^dj ^ce bbh|fr ar ^cr ^eh|^ebj ^dbe bh|gr br ^dr ^gh|^gj ^fe ^dh|^cq aq abq bq|gh -h",
     "-w|-h -e ^ge ^fe ^de|-w|-h -e ^ge ^fe ^dbe|-w|-h -e ^bbe ^ge ^fe|-w|-h ae be ^c#e ^ebe",
     "Dm7,G13 C6", "^cq aq bq ^dq|^cw", "-w|-q ge ae ^ce ^ee ^ge ^ae",
     "Fm7 Bb9 EbM7 EbM7 Ebm7 Ab9 DbM7 Dm7,G7#5",
     "^cj ^ce ^ebh|^dj ^ce abh|gq abq bbq ^dq|^ck -q|bbj bbe ^dbh|^cj bbe gbh|fq gbq abq ^cq|^dh ^ebh",
     "-w|-h -e ^ge ^fe ^de|-w|-h ge bbe ^de ^fe|-w|-h -e ^fe ^ebe ^ce|-w|-w",
     "-e ge be ^de ^eq ^de be|^dq bbe ge -e fe ge bbe|ae ^ce ^ee ^ce aq -q|^ebe ^dbe be abe gh|-e ^ge ^ee ^de bt ^ct ^dt bq|"
     "^dt ^ebt ^ft ^gq ^fe ^de bbq|^ce ae fe ee abe be ^de ^fe|^eq be ge ae ^c#e ^fq",
     "Em7,A7b9 Dm7,Db7#11", "gq eq gq bbq|aq fq abq bq", "-w|-w", "C6"},

    {"Boomerang Table", 0, G_BEGUINE, 112,
     "CM7 Bb9 CM7 Bb9,G7#5",
     "ge ^cq be ^dq ^cq|fe bbq abe ^cq bbq|ge ^cq be ^dq ^cq|-w",
     "CM7 C#dim Dm7 G9 Em7 Ebdim Dm7 G7#5",
     "gh ^eh|^ek ^c#q|^dq ^cq aq fq|ak gq|gh ^dh|^dk ^cq|aq ^cq ^eq ^dq|^ebh -h",
     "-w|-w|-w|-q be ^de ^fe ^eq -e|-w|-w|-w|-h ^ebe ^c#e be ae",
     "Dm7,G7b9 C6", "aq ^cq bq abq|gw", "-w|-q ge ae ^ce ^de ^eq",
     "FM7 Bb9 Em7 A7b9 Dm7 Fm6 Em7,A9 Dm7,G9",
     "^cj ae ^eh|^dk ^cq|bj ge ^dh|^c#k bbq|aj fe ^ch|^dh ^ch|bq gq ^c#q bq|aq ^dq bh",
     "-w|-h -e fe abe ^ce|-w|-h -e ge ee c#e|-w|-h -e fe abe ^ce|-w|-w",
     "-q ge ae be ^ee ^dq|^c#e ^ee ^ge ^ee ^c#e bbe gq|fe ae ^ce ^ee ^dh|-e ^fe ^de be ae be ^de fe|ge be ^de ^ge ^f#q ^de be|"
     "ae ^ce ^ebe ^f#e ^ebq ^cq|^dt ^et ^ft ^ee ^ce aq fq|ge be ^ebe ^ge ^fh",
     "Fm6 CM7", "^dh ^ch|bh gh", "-w|-h -e ge be ^ee", "C6"},

    {"Parakeet on the Hi-Fi", 0, G_CHACHA, 118,
     "C6 Bb9 Ab9 G9",
     "ce ee ge ^cq ge ee ge|bbve de fe bbq fe de fe|abve ce ebe abq ebe ce ebe|gve bve de gq -j",
     "C6 C6 Bb9 Bb9 Ab9 G9 C6,A7b9 Dm7,G9",
     "-q ge ge aq ge ee|gq -e ee ge ee cq|-q fe fe gq fe de|fq -e de fe de cq|-q ebe ebe fq ebe ce|dq fq aq bq|^ce ^cq ge -h|"
     "-h -e ge ge ge",
     "-w|-w|-w|-w|-w|-w|-h ^c#e ^ee ^gq|^fe ^dq ae -h",
     "C6 C6", "^ce ^cq ge ae ge ee ge|cq -k", "-w|-q ^ge ^ge ^gq -q",
     "FM7 Fm7,Bb9 Em7 A7#5 Dm7 G9 Em7,Ebdim Dm7,G7#5",
     "^ck aq|^ch ^dh|bk gq|bh ^c#h|ak fq|aq bq ^cq ^dq|^eh ^ebh|^dh bq aq",
     "-h ^ee ^ee ^eq|-w|-h ^de ^de ^dq|-w|-h ^ce ^ce ^cq|-w|-w|-w",
     "-e ce ee ge aq ge ee|^cq ae ge ee ge -q|-e bbe ^de ^fe ^gq ^fe ^de|^cq ^de ^ce abe fe -q|-e abe ^ce ^ebe ^fq ^ebe ^ce|"
     "be ^de ^fe ^ae ^gq ^fe ^de|^eq ^ce ae bbe ge ee c#e|de fe ae ^ce bq -q",
     "C6,Ebdim Dm7,Db7#11", "-q ge ge aq f#q|fq -e fe abe fe ebq", "-w|-w", "C6"},

    {"Kerosene Gardenia", 1, G_LAGOON, 88,
     "Cm7 DbM7@C Cm7 DbM7@C",
     "ce ge bbe ge ^ce ge bbe ge|ce abe ^ce abe ^fe abe ^ce abe|ce ge bbe ge ^ebe ge bbe ge|ce abe ^ce abe ^fe abe ^ce abe",
     "Cm7 DbM7@C Cm7 DbM7@C Fm7 Fm7 Ab7#11 G7b9",
     "-q ^ch bbe ge|abk fq|-q ^ebh ^ce bbe|^ck abq|-q ^ebh ^fe ^ebe|^ck gq|^dh ^ch|bh -h",
     "-w|-h ^fe ^ebe ^ce abe|-w|-h ^ge ^fe ^ebe ^ce|-w|-h -e ^fe ^ebe ^ce|-w|-h ^fe ^de be abe",
     "Ab7#11,G7#5 Cm6", "^dq ^cq bh|^cw", "-w|-h ge ae ^ce ^ebe",
     "AbM7 Bb9 EbM7 EbM7 Dm7b5 Dm7b5 DbM7 G7b9",
     "^ck ^dq|^ch ^dh|gw|-q ge bbe ^dh|^ck ^dq|^ch abh|fw|-q fe abe bh",
     "-w|-w|-h -e ^ge ^fe ^de|-w|-w|-w|-h ^ge ^fe ^ebe ^ce|-w",
     "-e ge bbe ^ce ^ebe ^ce bbq|abe ^ce ^fe ^ebe ^ch|-e ge ^ce ^ebe ^gq ^ebe ^ce|^ge ^fe ^ebe ^ce abq -q|"
     "-e ^ce ^ebe ^ge ^abq ^ge ^ebe|^ft ^gt ^ft ^ebe ^ce abq gq|^de ^ce abe gbe abq ^cq|be ^de ^fe ^abe ^gq -q",
     "Cm6 DbM7@C", "-q ^ch ae ge|abk fq", "-w|-h ^fe ^ebe ^ce abe", "Cm6"},

    {"Formica Heart", 0, G_FOX, 72,
     "CM7,Ebdim Dm7,Db7#11 CM7,Ebdim Dm7,G7#5",
     "gq ee ge f#q ebq|fq de fe ebq dbq|gq ee ge f#q ebq|fq ae ^ce bh",
     "CM7 Bm7b5,E7b9 Am7 Ab7#11 Dm7 Fm6 Em7,Ebdim Dm7,G7#5",
     "ek ge ae|bh abh|ak be ^ce|^dh ^ch|^ck ae fe|^dh abh|gq be ge f#q aq|fh ebh",
     "-w|-w|-w|-h ^gbe ^ebe ^de ^ce|-w|-h -e ^ce ^de ^fe|-w|-w",
     "CM7,D9 C6", "gq be ge eq dq|cw", "-w|-q ge be ^dh",
     "Gm7 C9 FM7 FM7 Fm7 Bb9 EbM7 Dm7,G7#5",
     "^dk bbe ge|ak bbq|^ck ae fe|gw|^ck abe fe|gk abq|bbk ge ebe|fh ebh",
     "-w|-h -e ee ge bbe|-w|-h -e ^ce ^ee ^ge|-w|-h -e de fe abe|-w|-w",
     "-e ge be ^de ^ct bt at gq|fe ae be ^de abe be ^de ^fe|^ee ^ce ae ge eq -q|-e ^de ^ce bbe abe gbe abq|"
     "^ft ^et ^dt ^ce ae fe ee dq|fe abe ^ce ^de ^ch|be ge ee ge ae f#e ebe f#e|fe ae ^ce ae be ^ebe ^gq",
     "CM7,A7b9 Dm7,Db7#11", "ek ge ae|fk abe be", "-w|-w", "C6"},

    {"Pineapple Satellite", 0, G_BOUNCE, 128,
     "CM7 EbM7 DM7 DbM7",
     "ee ge be ^eq -j|ge bbe ^de ^gq -j|f#e ae ^c#e ^f#q -j|fe abe ^ce ^fq -j",
     "CM7 EbM7 DM7 DbM7 CM7 Am7 Dm7 G13",
     "ge ge -q be ge -q|bbe bbe -q ^de bbe -q|ae ae -q ^c#e ae -q|abe abe -q ^ch|-e ge be ^de ^eq ^de be|^cq ae ge eq -q|"
     "-e fe ae ^ce ^eq ^de ^ce|bq aq -h",
     "-q ^ee ^ee -q ^ge ^ee|-q ^ge ^ge -q ^bbe ^ge|-q ^f#e ^f#e -q ^ae ^f#e|-q ^fe ^fe -h|-w|-k ^ee ^ge|-w|-h ^fe ^ee ^de be",
     "Dm7,G13 C6", "^ce ae fq be ^de ^ee ^de|^cq -k", "-w|-q ^ge ^gq -j",
     "Em7 A13 Ebm7 Ab13 Dm7 G13 CM7,EbM7 DM7,DbM7",
     "-e be ^de ^ee ^gq ^ee ^de|^c#q be ^c#q -j|-e bbe ^dbe ^ebe ^gbq ^ebe ^dbe|^cq bbe ^cq -j|-e ae ^ce ^de ^fq ^de ^ce|"
     "bq ae bq -j|ge ge -q bbe bbe -q|ae ae -q abe abe -q",
     "-w|-k ^ee ^ge|-w|-k ^ebe ^gbe|-w|-k ^de ^fe|-q ^ee ^ee -q ^ge ^ge|-q ^f#e ^f#e -q ^fe ^fe",
     "-e ee ge be ^dq be ge|bbe ^de ^fe ^de bbq -q|-e f#e ae ^c#e ^eq ^c#e ae|^ce ^ebe ^ce abe fq -q|^ee ^de be ge at bt ^ct bq|"
     "^ce ae ge ee gq -q|de fe ae ^ce ^ee ^ce ^dq|be ge ee fe ge be ^dq",
     "CM7,EbM7 DM7,DbM7", "ge ge -q bbe bbe -q|ae ae -q abe abe -q",
     "-q ^ee ^ee -q ^ge ^ge|-q ^f#e ^f#e -q ^fe ^fe", "C6"},

    {"Champagne Gantry", 0, G_WALTZ, 104,
     "CM7 DbM7@C CM7 Dm7,G7#5",
     "gq be ^de ^eq|abq ^ce ^ebe ^fq|gq be ^de ^gq|-k",
     "CM7 CM7 Ebdim Dm7 Dm7 Fm6 Em7,A7b9 Dm7,G9",
     "gq ^eh|^dq bh|aq ^f#h|^eq ^ch|fq ^dh|^cq abh|gq bq bbq|ah -q",
     "-k|-q ^be ^ge ^eq|-k|-q ^ae ^fe ^eq|-k|-q ^fe ^de ^cq|-k|-h ^de be",
     "Dm7,G9 C6", "aq ^dq bq|^ck", "-k|-q ge ae ^eq",
     "Am7 D9 GM7 GM7 Gm7 C9 FM7 Dm7,G7#5",
     "^ej ^ce ^eq|^dj ^ce ^eq|^dh bq|ak|^dj bbe ^dq|^cj bbe ^dq|^ch aq|fh ebq",
     "-k|-k|-k|-q ^de ^f#e ^aq|-k|-k|-q ^ee ^ce aq|-k",
     "-e ge be ^de ^ee ^ge|^eq be ge eq|f#e ae ^ce ^ebe ^f#q|^ee ^ce ae fe -q|-e ae ^de ^ee ^fq|^de ^ce abe fe gq|"
     "ge be ^de be bbe ^c#e|^dq ae fe bq",
     "Dm7 Db7#11", "fq ^dh|fq ^ebh", "-k|-q be ^ebe ^gq", "CM7"},

    {"Pewter Zodiac", 1, G_BOLERO, 90,
     "Cm6 DbM7@C Cm6 DbM7@C",
     "gq gt gt gt gq ^cq|abq abt abt abt abq fq|gq gt gt gt gq ^ebq|abq abt abt abt ^cq abq",
     "Cm6 CmM7 Cm7 Cm6 AbM7 Fm6 Dm7b5 G7b9",
     "gk ^ce ^de|^ebk ^de ^ce|^dk bbe ge|ak gq|gk ^ce ^de|^fk ^ebe ^de|^ck abq|bh -h",
     "-w|-w|-w|-h -e ^ce ^ebe ^ge|-w|-w|-w|-h ^fe ^de be abe",
     "Dm7b5,G7b9 Cm6", "^cq abq bq ^dq|^cw", "-w|-q ge ae ^ce ^de ^ebq",
     "CM7 Am7 Dm7 G9 Em7 A9 Fm6 G7b9",
     "^ek ^de ^ce|^ch ^eh|^dk ^ce ae|bh ^dh|^gk ^f#e ^ee|^eh ^c#h|^dk ^ce abe|gq abq bq -q",
     "-w|-w|-w|-h -e ^fe ^ee ^de|-w|-h -e ae ^c#e ^ee|-w|-w",
     "-e ge ^ce ^de ^ebq ^de ^ce|be ^de ^ge ^de bq -q|bbe ^ce ^ebe ^ge ^ft ^ebt ^dt ^cq|ae ^ce ^ebe ^ce aq -q|"
     "-e ^ce ^ebe ^ge ^gq ^ebe ^ce|^de ^fe ^abe ^fe ^dq ^cq|^ce abe fe de fe abe ^cq|be ^de ^fe ^de bq -q",
     "Fm6 C6", "^dk ^ce abe|gw", "-w|-h -e ge ae ^ee", "C6"},

    {"Glass-Bottom Canoe", 0, G_LAGOON, 84,
     "CM7 D9@C CM7 D9@C",
     "ce ge be ^de be ge be ge|ce f#e ae ^ee ae f#e ae f#e|ce ge be ^de be ge be ge|ce f#e ae ^ee ae f#e ae f#e",
     "CM7 D9@C CM7 D9@C EbM7 F9@Eb EbM7 G7#5",
     "-q ge ae ^dh|^ck aq|-q ge ae bh|ak f#q|-q bbe ^ce ^fh|^ebk ^cq|-q bbe ^ce ^dh|^c#h bh",
     "-w|-h -e ^ee ^f#e ^ae|-w|-h -e ^ee ^de ae|-w|-h -e ^ge ^fe ^ce|-w|-w",
     "EbM7,G7#5 C6", "^dq bbq bh|gw", "-w|-h ae ^ce ^de ^ge",
     "Am7 Bm7 Am7 Bm7 Gm7 Am7 FM7 G7#5",
     "^ek ^de ^ce|^dk ^f#q|^ek ^ge ^ee|^dw|^dk ^ce bbe|^ck ^eq|ah ^eh|^ebh bh",
     "-w|-w|-w|-h ^f#e ^ee ^de be|-w|-w|-w|-w",
     "-e ge ae be ^dq be ae|f#e ae ^ce ^ee ^dh|-e ^ge ^ee ^de bq ge ae|^ce ae f#e ee aq -q|-e bbe ^ce ^de ^fq ^de ^ce|"
     "ae ^ce ^ebe ^ge ^fh|^ge ^fe ^de bbe ^cq bbq|be ^c#e ^ebe ^c#e bq -q",
     "CM7 D9@C", "-q ge ae ^dh|^ck aq", "-w|-h -e ^ee ^f#e ^ae", "CM7"},

    {"Cha-Cha at Apogee", 1, G_CHACHA, 116,
     "Cm7 F9 Cm7 G7#5",
     "ce ge ^ce ge -e ge bbq|ce ae ^ce ae -e ae gq|ce ge ^ce ge -e ge bbq|gve bve ebe gq -j",
     "Cm7 F9 Cm7 F9 Ab13 G7#5 Cm7,F9 Cm7,G7#5",
     "ce ebe ge bbq ge -q|ae ae gq -h|ce ebe ge bbq ^ce -q|^ce ^ce aq -h|^ce ^ebe ^ce abq fe ebe gbe|fq ebq bvq -q|"
     "ce ebe ge bbq ge aq|ge gq -j -q",
     "-w|-h ^ce ^ce ^ebq|-w|-h ^ebe ^ebe ^gq|-w|-k be ^ebe|-w|-h be ^ebe ^gq",
     "Cm7,F9 Cm6", "ce ebe ge ^cq bbe aq|^cq -k", "-w|-q ^ge ^ge ^gq -q",
     "AbM7 Bb9 EbM7 C7b9 Fm7 Bb9 Dm7b5 G7b9",
     "^ck abe ^ce|^dk ^ce abe|bbk ge bbe|^dbk bbq|abk fe abe|^ck abq|fq abq ^cq fq|bh -h",
     "-w|-w|-w|-h ee ge bbq|-w|-w|-w|-h ^de ^fe ^abq",
     "-e ge ^ce ^ebe ^dq ^ce ge|ae ^ce ^ebe ^ce ^dq -q|^ge ^ebe ^ce ge bbq ^ce ^ebe|^ft ^ebt ^dt ^ce ae gq -q|"
     "-e ^ce ^ebe ^gbe ^fq ^ebe ^ce|be ^ebe ^ge ^ebe bq -q|^ce ge ebe ge ae ^ce ^ebe ^ge|^ebq ^cq bq -q",
     "Cm7 F9", "ce ebe ge bbq ge -q|ae ae gq -h", "-w|-h ^ce ^ce ^ebq", "Cm6"},

    {"Velvet Countdown", 0, G_BALLAD, 66,
     "CM7 Ab7#11 CM7 G7#5",
     "ct et gt bq ^eq ^dq|ct ebt gbt bbq ^dq ^cq|ct et gt bq ^eq ^dq|-w",
     "CM7 C7#5 FM7 Fm6 CM7 Ab7#11 Dm7 G7#5",
     "^ew|^ek ^dq|^cw|^ch ^dh|bk ^cq|^ck ^dq|^fk ^eq|^ebh -h",
     "-q ge be ^dq be ge|-q abe bbe ^dq bbe abe|-q ae ^ce ^eq ^ce ae|-q abe ^ce ^dq ^ce abe|-q ge be ^dq ge ee|"
     "-q gbe abe ^cq abe gbe|-q fe ae ^cq ae ^ce|-h ^ebe ^c#e be ae",
     "Dm7,G7#5 C6", "^fq ^eq ^ebq bq|^cw", "-w|-q ge ae ^dh",
     "Em7 Ebm7 Dm7 G9 Em7 A7b9 Dm7 G7#5",
     "^gk ^ee ^ge|^gbk ^ebe ^gbe|^fk ^de ^fe|^ek ^dq|^dk be ^de|^c#k bbq|ah ^ch|bh ^ebh",
     "-w|-w|-w|-h -e be ^de ^fe|-w|-h -e ge bbe ^c#e|-w|-w",
     "-e ^ee ^de be ge ae bq|^ce bbe abe bbe ^eq ^dq|^ct ^et ^gt ^fe ^ee ^ce ae gq|abe ^ce ^de ^fe ^dh|be ^de ^ge ^f#e ^eq ^de be|"
     "^ce ^de ^ebe ^gbe ^ebq ^cq|ae ^ce ^fe ^ee ^ce ae fq|ge ae be ^c#e ^ebe ^fe ^gq",
     "Fm6 CM7", "^dh ^ch|gw", "-w|-q ge be ^dq ^ge ^ee", "CM7"},

    {"Tortoiseshell Radio", 0, G_FOX, 76,
     "Dm7,Db7#11 C6 Dm7,Db7#11 C6,G7#5",
     "aq fe ae abq fe abe|gq -k|aq fe ae abq fe abe|gq -k",
     "C6,C#dim Dm7,Ebdim Em7,Eb7#11 Dm7,Db7#11 C6,A7b9 D9 Dm7,G9 C6,G7#5",
     "ge ae ge ee gq bbq|ae be ae fe aq ^cq|be ^ce be ge ^dbq bbq|aq fe ae abh|ge ae ge ee gq ^c#q|^ej ^de ^ch|aq ^ce ae bq aq|"
     "gq -k",
     "-w|-w|-w|-h -e ^ebe ^fe ^ee|-w|-h -e ae ^ce ^ee|-w|-q ^ee ^ge ^ebe ^c#e bq",
     "Dm7,G9 C6", "aq ^ce ae bq ^dq|^cw", "-w|-q ge ae ^ce ^ee ^dq",
     "FM7 F#dim CM7@G A7b9 Dm7 D9 Fm6 G9",
     "^ck ae ^ce|^ebk ^ce ^ebe|^ek ^de ^ce|bbk aq|ak fe ae|^ck ae ^ce|^dk ^ce abe|aq bq -h",
     "-w|-w|-w|-h -e ge ^c#e ^ee|-w|-w|-w|-h ^de be ae fe",
     "-e ee ge ^ce bbt ^c#t ^et ^gq|^fe ^de ae fe gbe ae ^ce ^ebe|^ee ^de be ge ^dbe bbe ge fe|ee fe ae ^ce bq abq|"
     "gt at ^ct ^eq ^c#e bbe ge ee|f#e ae ^ce ^ee ^f#q ^eq|^fe ^ee ^ce ae be ae ge fe|eq ge ^ce bq -q",
     "Em7,Ebdim Dm7,Db7#11", "ge ae ge ee f#q aq|ae be ae fe abq bq", "-w|-w", "C6"},

    {"Tie Tack Serenade", 0, G_BEGUINE, 108,
     "CM7 EbM7 CM7 Dm7,G7#5",
     "ge gq ge ^dq bq|bbe bbq bbe ^fq ^dq|ge gq ge ^dq bq|-w",
     "CM7 CM7 EbM7 EbM7 GbM7 GbM7 Dm7 G9",
     "-q gq bq ^dq|^dk bq|-q bbq ^dq ^fq|^fk ^dq|-q ^dbq ^fq ^abq|^abk ^fq|^ek ^ce ae|bh -h",
     "-w|-h ge be ^de ^ge|-w|-h bbe ^de ^fe ^ae|-w|-h ^fe ^dbe bbe abe|-w|-h ^fe ^ee ^de be",
     "Dm7,G7b9 C6", "^eq ^cq abq bq|^cw", "-w|-q ge ae ^ce ^ee ^gq",
     "Am7 Abm7 Gm7 C9 FM7 Fm6 Em7,A9 Dm7,G7#5",
     "^eh ^ch|^ebh bh|^dh bbh|^dk ^cq|^ch ah|^ch abh|bq gq bq ^c#q|^dh ^ebh",
     "-w|-w|-w|-h -e ^ge ^ee ^de|-w|-h -e ^fe ^de ^ce|-w|-w",
     "-e ge be ^de ^ge ^f#e ^de be|aq ge ee gh|-e bbe ^de ^fe ^bbe ^ae ^fe ^de|^cq bbe ge bbh|-e abe ^dbe ^fe ^abq ^fe ^dbe|"
     "bbe ^dbe ^ebe ^fe ^dbh|^ce ae fe ae ^ct ^dt ^ft ^eq|^de be ae fe gq -q",
     "CM7,EbM7 Dm7,Db7#11", "bh ^dh|^ch bh", "-w|-w", "C6"},

    {"Butterfly Chair", 0, G_BOLERO, 98,
     "C6 Bb9 C6 Bb9",
     "ce ge ee ge ae ge ee ge|bbve fe de fe ge fe de fe|ce ge ee ge ae ge ee ge|bbve fe de fe ge fe de fe",
     "C6 Bb9 C6 Bb9 Am7 Ab9 Dm7 G9",
     "ee ge ae ge ^cq aq|gj fe dh|ee ge ae ge ^eq ^cq|^dj ^ce abh|^ce be ae ge eq gq|gbj ebe ch|de fe ae ^ce ^eq ^dq|bh -h",
     "-w|-h -e ^fe ^de ^ce|-w|-h -e ^fe ^ee ^de|-w|-h -e ^ebe ^gbe ^ebe|-w|-h be ^de ^fe ^ee",
     "Dm7,G9 C6", "de fe ae ^ce bq ^dq|^cw", "-w|-h ge ae ^ce ^ee",
     "Em7 A7b9 Dm7 Dm7 Fm7 Bb9 EbM7 G7#5",
     "^gk ^ee be|^c#h bbh|^fk ^de ae|^cw|^abk ^fe ^ce|^dh ^ch|^dk bbe ge|ah bh",
     "-w|-w|-w|-h ae ^ce ^ee ^ge|-w|-h -e ^fe ^ge ^fe|-w|-w",
     "-e ge ^ce ^ee ^dt ^ct at gq|fe abe ^ce ^de ^cq -q|^ee ^ce ae ge ^cq ^ee ^ge|^fe ^de bbe abe fq -q|"
     "^ce ^ee ^ge ^ee be ^ce ae ge|gbe abe ^ce ^ebe ^fq ^ebq|^de ^ce ae fe ee fe ae ^ce|be ^de ^fe ^ae ^gq -q",
     "C6 Bb9", "ee ge ae ge ^cq aq|gj fe dh", "-w|-h -e ^fe ^de ^ce", "C6"},

    {"Bellhop on Venus", 1, G_BOUNCE, 124,
     "Cm6 Ab9 Cm6 Dm7b5,G7b9",
     "cq ebq gq aq|gbq ebq cq ebq|cq ebq gq aq|abq fq bq -q",
     "Cm6 Ab9 Cm6 Ab9 Fm7 Db9 Dm7b5,G7b9 Cm6,G7#5",
     "ce ebe gq -e ae gq|gbe ebe cq -h|ce ebe gq -e ^ce aq|gbe ebe cq -h|fe abe ^cq -e ^de ^cq|be abe fq -h|fe abe ^cq be abe fq|"
     "ebe cq -j -q",
     "-w|-h ^ebe ^gbe ^ebq|-w|-h ^ce ^ebe ^gbq|-w|-h ^fe ^abe ^fq|-w|-h be ^ebe ^gq",
     "Dm7b5,G7b9 Cm6", "fe abe ^cq be ^de ^fq|^ebe ^cq -j -q", "-w|-h ge ae ^cq",
     "EbM7 EbM7 Fm7 Bb9 EbM7 C7b9 Fm7 G7b9",
     "-e ge bbe ^ce ^dq bbq|gh -h|-e abe ^ce ^de ^ebq ^cq|^dh -h|-e bbe ^de ^ebe ^fq ^dq|^dbh bbh|^cq abe ^ce abq fq|"
     "gq be ^de ^fq -q",
     "-w|-h -e ^ge ^fe ^de|-w|-h -e ^fe ^de bbe|-w|-w|-w|-w",
     "-e ge ae ^ce ^ebq ^ce ae|^ce ^ebe ^gbe ^ebe ^cq -q|^dt ^ebt ^dt ^ce ae ge ebe cq|-e abe ^ce ^ebe ^de ^ebe ^cq|"
     "^fe ^ebe ^ce abe fe ge abq|-e fe abe be ^ebq ^dbq|^de ^ce abe fe be ^de ^fe ^abe|^gq ^ebe ^ce be ge ebq",
     "Cm6 Ab9", "ce ebe gq -e ae gq|gbe ebe cq -h", "-w|-h ^ebe ^gbe ^ebq", "Cm6"},

    {"Gyroscope Waltz", 1, G_WALTZ, 100,
     "Cm6 DbM7@C Cm6 G7b9",
     "cq ge ^ce ^ebq|cq abe ^ce ^fq|cq ge ^ce ^gq|-k",
     "Cm6 DbM7@C Cm6 DbM7@C Fm6 Cm6 Ab7#11 G7b9",
     "gh ^cq|^ch abq|gh ^ebq|^ebh ^cq|^dh ^fq|^ebh ^cq|^dh ^cq|bh -q",
     "-k|-q ^fe ^ebe ^cq|-k|-q ^ge ^fe ^ebq|-k|-k|-k|-q ^fe ^de bq",
     "Ab7#11,G7b9 Cm6", "^dq ^cq bq|^ck", "-k|-q ge ae ^ebq",
     "EbM7 Fm7,Bb9 Gm7 C7b9 Fm7 Bb9 EbM7 Dm7b5,G7b9",
     "^gh ^fe ^ebe|^ebh ^dq|^fh ^de bbe|^dbh bbq|^ebh ^ce abe|^dh ^cq|bbh gq|abq fq bq",
     "-k|-k|-k|-k|-k|-q fe abe ^dq|-k|-k",
     "-e ge ^ce ^ebe ^ge ^ebe|^fe ^ebe ^ce abe fq|^de ^ebe ^ce ae gq|-e abe ^ce ^fe ^ebq|^de ^ce abe fe ^cq|"
     "ge ^ce ^ebe ^de ^cq|^ce ^de ^ebe ^gbe ^ebq|^de be abe fe -q",
     "Cm6 DbM7@C", "gh ^ebq|^ch abq", "-k|-q ^fe ^ebe ^cq", "Cm6"},

    {"Twenty Stories Up", 0, G_FOX, 70,
     "Dm7 Db9 CM7 G7#5",
     "fe ae ^ce ^ee ^eh|fe abe be ^ebe ^ebh|ee ge be ^de ^dh|-w",
     "CM7 F9 CM7 Em7,A7#5 Dm7 Bb9 Em7,Eb9 Dm7,Db9",
     "-e ge be ^de bh|^ebq ^ce ae gh|-e ge be ^de ^eh|^dq be ge fh|-e fe ae ^ce ^eh|^dq ^ce abe fh|ge be gq ge bbe gq|fe ae fq ebh",
     "-w|-h -e ^ce ^ebe ^ge|-w|-h -e ^c#e ^ebe ^fe|-w|-h -e ^fe ^de ^ce|-w|-w",
     "Dm7,Db9 C6", "fe ae ^cq bq abq|gw", "-w|-q ge ae ^ce ^de ^eq",
     "Gm7 C9 Gm7 C9 FM7 Fm7,Bb9 Em7,A9 Dm7,G7#5",
     "^dq bbe ^de ^dh|^eq ^de bbe gh|^fq ^de ^fe ^fh|^eq ^de ^ce bbh|aq ^ce ^ee ^gh|^fq abe ^ce ^dq ^cq|bq ge be ^c#q bq|aq fe ae bh",
     "-w|-h -e ^ee ^ge ^ae|-w|-h -e ^ge ^ee ^de|-w|-w|-w|-w",
     "^et ^dt bt ge ae be ^de ^eq|^ebe ^ce ae ge aq -q|-e ee ge be ^dt ^ct bt gq|be ^de ^ge ^ee ^fe ^c#e ae fe|"
     "-e de fe ae ^ce ae ^eq|^de ^ce abe fe gq abq|be ge ee ge bbe ge ebe ge|fe ae ^ce ae abe be ^ebq",
     "Em7,A9 Dm7,Db9", "ge be gq ge be ^c#q|fe ae fq fe abe bq", "-w|-w", "C6"},

    {"Two Olives, Please", 0, G_CHACHA, 120,
     "C6 A9 D9 G9",
     "ce ee ge ee -q ge ge|c#e ee ge ee -q ae ae|de f#e ae f#e -q ae ae|de fe ae fe be -j",
     "C6 A9 D9 G9 C6 A9 Dm7,G9 C6,G9",
     "eq ge gq -e ge ge|gq ee c#q -e ee ee|f#q ae aq -e ae ae|aq fe dq -j|eq ge gq -e ge ae|^c#q ae gq -j|ae ae fq be be aq|gq -k",
     "-w|-w|-w|-k ^fe ^de|-w|-k ^c#e ^ee|-w|-q ^ee ^ge ^fe ^ee ^de be",
     "Dm7,G9 C6", "ae ae fq be be ^dq|^cq -k", "-w|-q ^ge ^ge ^gq -q",
     "Fm7 Bb9 EbM7 EbM7 Dm7 G9 CM7 Dm7,G9",
     "^cq abe ^cq -e abe ^ce|^dk -q|bbq ge bbq -e ge bbe|^ck -q|aq fe aq -e fe ae|bk -q|ge be ^ee ^dq be ge be|ae ^ce aq bh",
     "-w|-h -e ^fe ^de bbe|-w|-h -e ^ge ^fe ^de|-w|-h -e ^fe ^ee ^de|-w|-w",
     "-e ge ae ^ce ^eq ^ce ae|^c#e ^ee ^ge ^ee ^c#q -q|-e ae ^ce ^ee ^f#q ^ee ^ce|be ^de ^fe ^de bq -q|^ge ^ee ^ce ge ae ^ce ^eq|"
     "^c#e ae ge ee gq -q|fe ae ^ce ^ee ^de be ge fe|eq ge ^ce bq -q",
     "C6,A9 Dm7,G9", "eq ge ge gq eq|fq ae ae bq aq", "-w|-w", "C6"},

    {"Coral Switchboard", 1, G_LAGOON, 80,
     "Cm7 Bbm7 Cm7 Bbm7",
     "ce ge bbe ^ce bbe ge ebe ge|bbve fe abe bbe abe fe dbe fe|ce ge bbe ^ce bbe ge ebe ge|bbve fe abe bbe abe fe dbe fe",
     "Cm7 Cm7 Bbm7 Bbm7 AbM7 AbM7 G9sus G7b9",
     "gh bbe ge fe ge|^ck -q|fh abe fe ebe fe|bbk -q|ebh ge ebe ce ebe|gk -q|^ch ae ge fe ge|abh bh",
     "-w|-h ^ebe ^ge ^fe ^ebe|-w|-h ^dbe ^fe ^ebe ^dbe|-w|-h ^ce ^ebe ^de ^ce|-w|-w",
     "G9sus,G7b9 Cm6", "^cq aq abq bq|^cw", "-w|-h ge ae ^ce ^ebe",
     "EbM7 F9@Eb EbM7 F9@Eb DbM7 Eb9@Db DbM7 G7b9",
     "^dk ^ce bbe|^cw|^dk ^fe ^de|^ck aq|^ck bbe abe|bbw|^ck ^ebe ^ce|bh -h",
     "-w|-h -e ae ^ce ^ebe|-w|-w|-w|-h -e ge bbe ^dbe|-w|-h ^fe ^de be abe",
     "-e ^ce ^ebe ^ge ^fe ^ebe ^cq|ge bbe ^ce ^ebe ^ch|-e bbe ^dbe ^fe ^ebe ^dbe bbq|fe abe bbe ^dbe bbh|-e ^ce ^ebe ^ge ^ebq ^ce ^ebe|"
     "^dt ^ebt ^dt ^cq gh|fe ae ^ce ^de ^fq ^dq|^fe ^de be abe gq -q",
     "Cm7 Bbm7", "gh bbe ge fe ge|fh abe fe ebe fe", "-w|-h ^dbe ^fe ^ebe ^dbe", "Cm6"},

    {"Cellophane Gloves", 0, G_BOLERO, 92,
     "CM7 DbM7@C CM7 DbM7@C",
     "eq et et et gq eq|fq ft ft ft abq fq|eq et et et gq eq|fq ft ft ft abq bbq",
     "CM7 Bb9 AbM7 G7#5 CM7 Bb9 AbM7,Db7#11 CM7,G7#5",
     "^eh ^dr ^cr br|^ck gq|^ch bbr abr gr|ak bq|^eh ^dr ^er ^gr|^fh ^dh|^ebq ^cq bq abq|gh -h",
     "-w|-h -e ^fe ^de ^ce|-w|-h be ^c#e ^ebe ^fe|-w|-w|-w|-h ^ebe ^c#e be ae",
     "AbM7,Db7#11 C6", "^ebq ^cq bq ^dbq|^cw", "-w|-q ge ae ^ce ^ee ^gq",
     "Fm7 Bb9 EbM7 EbM7 Gm7 C7b9 FM7 Fm6,G7b9",
     "^cj ^fe ^ebh|^dk ^cq|bbj ^ebe ^dh|gw|^dj ^ge ^fh|^ek ^dbq|^cj ^fe ^eh|^dh bh",
     "-w|-h -e abe ^ce ^de|-w|-h ge bbe ^de ^fe|-w|-h -e ^ge ^ee ^dbe|-w|-w",
     "-e ^ee ^de be ^cr ar gr|abe ^ce ^de ^fe ^dh|^ge ^ebe ^ce ge bbr abr gr|fe ae be ^c#e ^ebh|^ee ^ge ^be ^ge ^er ^dr br|"
     "^ft ^gt ^ft ^de ^ce abe ^ce ^dq|^ce ^ebe ^ge ^ebe ^fe ^dbe be abe|ge be ^ee ^de ^ebq bq",
     "AbM7,Bb9 CM7", "^cq ^ebq ^dq ^fq|^ew", "-w|-h -e ge be ^de", "CM7"},

    {"Monorail Promenade", 0, G_BOUNCE, 132,
     "C6 C7#5 F6 Fm6",
     "ee ge ^cq -h|ee abe ^cq -h|fe ae ^cq -h|fe abe ^cq -h",
     "C6 C7#5 F6 Fm6 C6,Am7 D9 Ab9 G9",
     "ee ge ^ce ge ae ge eq|ee abe ^ce abe bbe abe eq|fe ae ^ce ae ^de ^ce aq|fe abe ^ce abe ^de ^ce abq|gq ^ee ^ce aq ge ae|"
     "^ej ^ce ah|^ce bbe abe gbe ebh|dq fe ae bq -q",
     "-w|-w|-w|-w|-w|-h -e ^f#e ^ee ^ce|-w|-k ^fe ^de",
     "Dm7,G9 C6", "^ce ae fe ae be ^de ^eq|^cq -k", "-w|-q ge ae ^cq -q",
     "Cm7 F9 BbM7 BbM7 Bbm7 Eb9 AbM7 G7#5",
     "^ebk ^de ^ce|ah ^ch|^dk ^ce bbe|fk -q|^dbk ^ce bbe|gh bbh|^ck bbe abe|ah bh",
     "-w|-h -e ^ge ^fe ^ebe|-w|-h -e ae ^ce ^fe|-w|-h -e ^fe ^ebe ^dbe|-w|-w",
     "^ce ge ae ^ce ^eq ^de ^ce|^de ^ce bbe abe gbe abe bbq|^ce ^de ^fe ^de ^ce ae fq|abe ^ce ^de ^fe ^de ^ce abq|"
     "ge ^ce ^ee ^ge ^ee ^ce ae ge|f#e ae ^ce ^ee ^dh|^ebe ^ce bbe abe gbe ebe cq|de fe ae ^ce bq -q",
     "C6,Ebdim Dm7,G9", "ee ge ^ce ge ae ^ce aq|fe ae ^ce ae be ae gq", "-w|-w", "C6"},

    {"Lacquer Flamingo", 0, G_WALTZ, 92,
     "CM7 DbM7@C CM7 DbM7@C",
     "gq ^dh|abq ^ebh|gq ^eh|abq ^fh",
     "CM7 EbM7 AbM7 DbM7 CM7 Am7 Dm7 G9",
     "bh ge be|^dh bbe ^de|^ch ge ^ce|^ck|bh ^ee ^de|^ch ae ^ce|^eh ^ce ae|bh -q",
     "-k|-k|-k|-q ^fe ^ebe ^cq|-k|-k|-k|-q ^fe ^de bq",
     "Dm7,G9 C6", "^eq ^cq bq|^ck", "-k|-q ge ae ^eq",
     "Fm7 Bb9 EbM7 Cm7 Dm7b5 G7b9 CM7 Dm7,G7#5",
     "^cq ^ebe ^ce abq|^dh ^cq|bbq ^de bbe gq|^ck|^cq ^fe ^de abq|bh abq|gq be ^de ^eq|^dh ^ebq",
     "-k|-k|-k|-q ^ebe ^de bbq|-k|-q ^fe ^de bq|-k|-k",
     "-e ge be ^de ^ee ^de|bbe ^de ^fe ^ge ^dq|^ebe ^ce ge abe ^cq|-e fe abe ^ce ^fq|^ee ^ge ^ee ^de bq|^ce ^ee ^ce ae gq|"
     "fe ae ^ce ^ee ^dq|be ae fe be -q",
     "CM7,EbM7 DM7,DbM7", "bh ^dq|^c#h ^cq", "-k|-k", "CM7"},

    {"Bath Salts in Stereo", 0, G_WALTZ, 96,
     "C6 Ebdim Dm7 G7#5",
     "gq ^ce ^ee ^gq|gbq ae ^ce ^gbq|fq ae ^ce ^fq|-k",
     "C6 A7b9 Dm7 G9 C6 Ebdim Dm7 G7#5",
     "^eq ^de ^ce gq|bbh aq|^dq ^ce ae fq|ah gq|^eq ^de ^ce ^eq|^gbh ^ebq|^fq ^ee ^de aq|^ebh bq",
     "-k|-q ^c#e ^ee ^gq|-k|-q be ^de ^fq|-k|-q ^ce ^ebe ^gbq|-k|-q be ^ebe ^gq",
     "Dm7,G9 C6", "^fq ^de ae bq|^ck", "-k|-q ge ae ^eq",
     "FM7 Fm6 CM7 CM7 F#m7b5 B7b9 Em7,A7b9 Dm7,G7#5",
     "ah ^ce ^ee|^dh ^cq|bh ge be|^ek|^ch ae ^ce|^ebh bq|bq gq ^c#q|^dq aq bq",
     "-k|-k|-k|-q be ^de ^gq|-k|-k|-k|-k",
     "-e ge ^ce ^de ^ee ^ge|^ge ^ee ^c#e bbe aq|-e fe ae ^ce ^ee ^de|be ae fe de -q|^ce ^ee ^ge ^ee ^de ^ce|ae ^ce ^ebe ^gbe ^ebq|"
     "^de ^ce ae fe ^eq|^ebe ^c#e be ae gq",
     "Dm7,G9 C6", "^dq ^ce ae bq|^eq ^de ^ce gq", "-k|-k", "C6"},

    {"Mezzanine Escalator", 0, G_WALTZ, 108,
     "CM7 C#dim Dm7 G9",
     "ge be ^de ^ge ^eq|ge bbe ^c#e ^ee ^bbq|ae ^ce ^fe ^ae ^gq|-k",
     "CM7 C#dim Dm7 Ebdim Em7 A7b9 Dm7 G9",
     "gq aq bq|bbk|aq bq ^cq|^ck|bq ^cq ^dq|^dbh bbq|^cq ae fe aq|^dh bq",
     "-k|-q ^ee ^ge ^bbq|-k|-q ^gbe ^ebe ^aq|-k|-k|-k|-q ^fe ^ae ^gq",
     "Dm7,G9 C6", "^cq ae fe bq|^ck", "-k|-q ge ae ^eq",
     "Am7 D9 Gm7 C9 FM7 Fm6 Em7,A9 Dm7,G7#5",
     "^ek|^dq ^cq aq|^dk|^cq bbq gq|^ck|^cq abq fq|gq bq ^c#q|^dq ^cq bq",
     "-q ae ^ce ^gq|-k|-q bbe ^de ^fq|-k|-q ae ^ce ^eq|-k|-k|-k",
     "-e ge be ^de ^ee ^ge|^bbe ^ge ^ee ^c#e bbq|-e ae ^ce ^ee ^fq|^gbe ^ebe ^ce ae gbq|be ^de ^ee ^ge ^f#e ^ee|^dbe ^ee ^ge ^ee bbq|"
     "ae ^ce ^fe ^ee ^de ^ce|be ae fe de gq",
     "Em7,A9 Dm7,G9", "gq aq bq|aq fe ae bq", "-k|-k", "CM7"},
};

/* ----------------------------------------------------------- rhythms --- */
/* each row: an instrument, when it plays (1 from the light level up, 2 in the full one only, l in the light one only),
 * and two bars of steps. b bongos: B high, b low, s slap, t a fingertip; c congas: H high, L low, s slap, h heel and
 * tip; s maracas: X x; g guiro: L a long scrape, x a short one; w claves and blocks: c the claves, W w a block high and
 * low; r brushes: S a slap, t a tap; k the bass drum's K k and the hi-hat's foot h; y a cymbal: r R; f the finger
 * cymbal; m a low tom: O o. Bass: R the root, 5 the fifth, 8 the octave, 3 the third, a a step into the next root.
 * Comp: C c a chord, 1-5 its notes one by one. */
typedef struct {
    const char *name;
    uint8_t bpm, beats, div, swing;              /* ticks a step; swung eighths */
    float sweep;                                 /* the brushes' circling */
    const char *row[12];
    const char *fill[2];                         /* the bongos' (or brushes') last bar of eight */
    const char *bass[2], *comp[3];               /* the light and the full; piano or guitar, guitar's own, notes one by one */
} rhythm_t;
static const rhythm_t RHY[G_N] = {
    {"Bolero", 92, 4, 3, 0, 0.0f,
     {"s1X.x.x.x.X.x.x.x.X.x.x.x.X.x.x.xx", "b1B.t.s.t.B.t.b.t.B.t.s.t.B.t.bbt.",
      "c1....s.......H.H.....s...h...H.H.", "w2c.....c.....c.......c...c.......", "m2o.......................o.......",
      "f1f...............................", 0},
     {"B.t.s.BBB.B.b.b.", "B.t.s.t.bbBBb.b."},
     {"R.......5...8...R.......5...R...", "R.....5.8...5...R.....5.8...a..."},
     {"C.......c...c...C.......c.c.....", "c.C...c.c...C...c.C...c.c...C...", "1.2.3.4.5.4.3.2.1.2.3.4.5.4.3.2."}},
    {"Beguine", 112, 4, 3, 0, 0.0f,
     {"s1x.x.X.x.x.x.X.x.x.x.X.x.x.x.X.x.", "c1L.H...H.L...H...L.H...H.L...H.H.",
      "b1t...t.B.t...B...t...t.B.t...B.b.", "w2c.....c.....c.......c...c.......", "f1f...............................", 0},
     {"t...t.B.B.BBb.b.", "B.B...B.b.b.BBb."},
     {"R.......5...R...R.......5...8...", "R.......8...5...R.......5...a..."},
     {"C.C...C.C...C...C.C...C.C...C...", "c.C...C.c...C...c.C...C.c...C.c.", "1.3.2.4.3.5.4.3.1.3.2.4.3.5.4.3."}},
    {"Cha-cha", 118, 4, 3, 0, 0.0f,
     {"g1L...x.x.L...x.x.L...x.x.L...x.x.", "c1h...s...h...H.H.h...s...h.h.H.H.", "s1x...x...x...x...x...x...x...x...",
      "b2t.t.B.t.t.t.b.b.t.t.B.t.t.tBb.b.", "w2w...w...w...w...w...w...w...w...", 0},
     {"B.B.b...B.B.b.b.", "t.BBB.b.B.b.B.b."},
     {"R.....5.8.......R.....5.8...5...", "R.....5.8...8...R.....5.8...a..."},
     {"..C...C...C...C...C...C...C.C...", "..C...c...C...c...C...c...C...C.", "1.3.5.3.2.4.5.4.1.3.5.3.2.4.5.4."}},
    {"Slow fox", 72, 4, 4, 1, 0.24f,
     {"r1...S.t...S.t...S.t...S.t", "k1k..h..k..h..k..h..k..h..", 0},
     {"...S.t.S.SSS", "...S.tS.tS.S"},
     {"R.....5.....R.....5.....", "R..3..5..a..R..5..3..a.."},
     {"C.....c.....C.......c...", "c..C..c..C..c..C..c..C..", "1.23.45.43.21.23.45.43.2"}},
    {"Bounce", 128, 4, 4, 1, 0.10f,
     {"y1r..r.rr..r.rr..r.rr..r.r", "k1k..h..k..h..k..h..k..h..", "r1...S.....S.....S.....S.t", "b2t..B.t...b.bt..B.t..bb.b", 0},
     {"S..S.S...SSS", "S.SS..S.SS.S"},
     {"R.....5.....R.....5..a..", "R..3..5..a..R..5..3..a.."},
     {"C....C......C....C.....C", "c..C..c..C..c..C..c..C..", "1..3..5..3..2..4..5..3.."}},
    {"Lagoon", 84, 4, 3, 0, 0.0f,
     {"m1o.....o.....O...o.....o.....o...", "s1x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.", "c1h...h...h...H.H.h...h.H.h...L.L.",
      "b2....t.t.B...t.......t.t.b.b.B...", "w1............w...............w...", "f1f...............................", 0},
     {"B...b.b.B.b.B.bb", "b.b.B...b.b.BBb."},
     {"R.....5.8.......R.....5.8...5...", "R.....5.8...5...R.....5.8...a..."},
     {"C...............C...............", "C.........c.....C.........c.....", "1.3.4.3.5.3.4.3.1.3.4.3.5.3.4.3."}},
    {"Waltz", 100, 3, 3, 0, 0.20f,
     {"r1....t...t.......S...t...", "k1k...h...h...k...h...h...", "f1f.......................", "w2........w...........w...", 0},
     {"....S...S.S.", "..S.S.S.SSS."},
     {"R...........R...........", "R.......5...R.......a..."},
     {"....C...C.......C...C...", "....C...C.......C...c...", "1.2.3.4.3.2.1.2.3.5.4.3."}},
    {"Slow ballad", 66, 4, 3, 0, 0.26f,
     {"k1k.......h.......k.......h.......", "r2....S.......S.......S.......S.t.", "f1f...............................", 0},
     {"....S.....S.S.S.", "....S.......S.SS"},
     {"R...............R.......5.......", "R.......5...8...R.......5...a..."},
     {"C.......c.......C.......c.......", "C.......c.......C.......c.......", "1.2.3.4.5.4.3.2.1.2.3.4.5.4.3.2."}},
};
