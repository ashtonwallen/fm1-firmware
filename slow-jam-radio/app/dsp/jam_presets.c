/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * SLOW JAM RADIO: ashtonwallen, 2027 */
/* The presets (included by jam.c): their knobs, their songs (the first is their own), the beats for the verse and the
 * chorus (in 4/4 and in 12/8), who plays. Each has its own light on the screen. */
enum { V_TALK, V_SAW, V_ROUND };                 /* who sings: LD_* in jam.c */
enum { Y_CLEAN, Y_WAH, Y_NYLON };                /* the guitar: GT_* */
enum { K_GLASS, K_TINE, K_DARK };                /* the keys: EP_* */
enum { A_WARM, A_STRINGS, A_OOH };               /* the pad: PD_* */
enum { B_SUB, B_SYNTH, B_ROUND };                /* the bass: BS_* */
enum { M_SNAP, M_LONG, M_CRISP, M_RIM, M_SOFT }; /* the drum machine: KT_* */
enum { I_GTR, I_KEYS, I_SOLO };                  /* who plays the opening's tune */
#define NSONG 5
#define XX 255
typedef struct {
    const char *name;
    uint8_t v[P_NSTYLE];                         /* Tempo Beat Tone Glide, Echo Room Swing Chorus, Width */
    uint8_t songs[NSONG];                        /* T_*; XX ends it */
    uint8_t beat[2], beat12[2];                  /* G_*: the verse's, the chorus's */
    uint8_t lead, solo;                          /* who sings; who takes the bridge */
    uint8_t gtr, ep, pad, bass, kit, intro;
    uint8_t look;                                /* the screen's light */
    int8_t trim;                                 /* tenths of a dB */
} style_t;
static const style_t STYLES[EN_NSTYLES] = {
    {"Dimmer Switch", {68, 60, 50, 50, 30, 40, 50, 55, 60}, {T_LOW, T_REASON, T_RING, T_BLANKET, T_SALT}, {G_SNAP, G_LEAN}, {G_TWO, G_TWO},
     V_TALK, V_ROUND, Y_CLEAN, K_GLASS, A_WARM, B_SUB, M_SNAP, I_KEYS, 0, 0},
    {"Cocoa Butter", {74, 60, 50, 45, 25, 35, 50, 40, 60}, {T_SALT, T_LIFT, T_LOW, T_FLOOR, T_BLOCK}, {G_RIM, G_RIM}, {G_HUSH, G_HUSH},
     V_SAW, V_ROUND, Y_CLEAN, K_TINE, A_OOH, B_ROUND, M_RIM, I_GTR, 1, 0},
    {"Pager Number", {67, 65, 48, 60, 40, 35, 50, 50, 65}, {T_RING, T_READ, T_HURRY, T_COAT, T_LIFT}, {G_BOOM, G_BOOM}, {G_ROLL, G_ROLL},
     V_ROUND, V_TALK, Y_WAH, K_GLASS, A_STRINGS, B_SUB, M_LONG, I_KEYS, 2, 0},
    {"Two Spoons", {60, 60, 52, 50, 25, 45, 50, 60, 60}, {T_BLANKET, T_FLOOR, T_STAIRS, T_SLOWER, T_LOW}, {G_SNAP, G_SNAP}, {G_TWO, G_TWO},
     V_TALK, V_SAW, Y_NYLON, K_GLASS, A_STRINGS, B_SUB, M_SNAP, I_KEYS, 3, 0},
    {"Waterbed", {60, 55, 42, 75, 45, 55, 50, 85, 80}, {T_SLOWER, T_HURRY, T_LOW, T_SWEATER, T_RING}, {G_SPARSE, G_SNAP}, {G_TWO, G_TWO},
     V_SAW, V_ROUND, Y_CLEAN, K_DARK, A_WARM, B_SUB, M_LONG, I_SOLO, 4, 0},
    {"Cuff Links", {80, 70, 56, 35, 25, 30, 50, 40, 60}, {T_BLOCK, T_METER, T_LIFT, T_REASON, T_READ}, {G_SWING, G_SWING}, {G_ROLL, G_ROLL},
     V_SAW, V_TALK, Y_WAH, K_GLASS, A_STRINGS, B_SYNTH, M_CRISP, I_KEYS, 5, 0},
    {"Linen Closet", {70, 55, 48, 40, 25, 45, 50, 35, 60}, {T_HURRY, T_SALT, T_COAT, T_REASON, T_FLOOR}, {G_RIM, G_SNAP}, {G_HUSH, G_TWO},
     V_ROUND, V_SAW, Y_NYLON, K_DARK, A_OOH, B_ROUND, M_RIM, I_GTR, 6, 0},
    {"Second Helping", {62, 65, 52, 45, 20, 45, 50, 35, 60}, {T_FLOOR, T_STAIRS, T_COAT, T_BLANKET, T_METER}, {G_LEAN, G_LEAN}, {G_ROLL, G_TWO},
     V_SAW, V_TALK, Y_CLEAN, K_TINE, A_OOH, B_ROUND, M_CRISP, I_KEYS, 7, 0},
    {"Pomade Tin", {78, 70, 54, 55, 30, 30, 50, 45, 65}, {T_LIFT, T_BLOCK, T_SALT, T_READ, T_RING}, {G_LEAN, G_SWING}, {G_ROLL, G_ROLL},
     V_TALK, V_SAW, Y_WAH, K_TINE, A_WARM, B_SYNTH, M_CRISP, I_GTR, 8, 0},
    {"Ironed Sheets", {62, 40, 50, 45, 35, 60, 50, 65, 75}, {T_STAIRS, T_SLOWER, T_REASON, T_BLANKET, T_SALT}, {G_SPARSE, G_SPARSE}, {G_HUSH, G_TWO},
     V_ROUND, V_SAW, Y_NYLON, K_GLASS, A_OOH, B_SUB, M_SOFT, I_KEYS, 9, 0},
    {"Passenger Seat", {76, 70, 50, 60, 40, 35, 50, 50, 70}, {T_METER, T_RING, T_LOW, T_READ, T_BLOCK}, {G_BOOM, G_LEAN}, {G_ROLL, G_ROLL},
     V_TALK, V_ROUND, Y_CLEAN, K_GLASS, A_WARM, B_SYNTH, M_LONG, I_SOLO, 10, 0},
    {"Slippers On", {72, 50, 45, 40, 20, 40, 50, 45, 55}, {T_REASON, T_HURRY, T_BLOCK, T_FLOOR, T_SLOWER}, {G_SNAP, G_RIM}, {G_TWO, G_HUSH},
     V_SAW, V_ROUND, Y_NYLON, K_TINE, A_WARM, B_ROUND, M_SOFT, I_GTR, 11, 0},
    {"Mood Ring", {64, 60, 46, 65, 45, 50, 50, 60, 75}, {T_SWEATER, T_COAT, T_LIFT, T_HURRY, T_READ}, {G_LEAN, G_SNAP}, {G_TWO, G_ROLL},
     V_ROUND, V_TALK, Y_WAH, K_DARK, A_STRINGS, B_SYNTH, M_LONG, I_SOLO, 12, 0},
};
static const style_t *sty(int i) { return &STYLES[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return sty(i)->name; }
int en_style_look(int i) { return sty(i)->look; }
void en_style_recipe(int i, int16_t *par)
{
    int k;
    for (k = 0; k < P_NSTYLE; k++)
        par[k] = sty(i)->v[k];
}
