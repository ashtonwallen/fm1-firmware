/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * WOODSTOVE: ashtonwallen, 2026 */
/* The place: a cabin on a winter evening while a snowstorm builds outside. Each preset (an evening) has its own
 * storm, wood, light and repertoire.
 *
 *   FIRE       the woodstove: a soft roar that breathes, crackles in clusters (many quiet, a few louder pops), sap
 *              hissing, the iron ticking as it heats and cools, logs settling. The fire burns down and someone feeds
 *              it (the latch, the door, a log set in, the door shut), and the new wood catches and crackles.
 *   MUSIC      in the next room someone plays slow, gentle solo piano or nylon guitar: short pieces from a small
 *              curated repertoire (waltzes, airs, hymns, lullabies, nocturnes, preludes), each a tune with its own
 *              chords in the form A A' B A' and a quiet close, then a pause. Heard through the doorway: the other
 *              room's reverb, the highs softened by the door.
 *   STORM      snow hissing against the window (a dense wash, very many tiny soft grains on the glass), the wind
 *              outside, and the chimney moaning in the gusts on the music's key. The storm builds and eases over an
 *              evening.
 *   ROOM       the cabin's own quiet, and the kettle on the stove now and then: it sings, rumbles, comes to the
 *              boil with a soft whistle on the music's key, and is lifted off.
 *   KEYS       play the instrument in the next room (the note snapped to the piece's scale), for as long as held.
 *
 * Threads: en_render() runs in the audio interrupt, and runs the world too. Everything else posts commands, which
 * the render drains at the start of a block. Float only, no libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 13

/* parameters: ranges in en_param_info(). The first ten are a preset's own (each preset keeps them as left); Touch
 * (the keys' level) and the mix are the player's */
enum {
    P_TEMPO, P_PAUSE, P_DOOR, P_PLAYER,               /* the music page */
    P_FIRE, P_STORM, P_KETTLE, P_WIDTH,               /* the cabin page */
    P_DRIFT, P_TONE,                                  /* the setup page */
    P_TOUCH,                                          /* the keys' level (global) */
    P_MFIRE, P_MMUSIC, P_MSTORM, P_MROOM,             /* the mix page (global): 80 is the designed level, 0 off */
    P_NPARAMS
};
#define P_NSTYLE P_TOUCH                       /* the ones a preset keeps */
#define EN_MIX0 80                             /* a mix level of 0 dB */
enum { PL_PIANO, PL_GUITAR, PL_BOTH };
typedef struct {
    const char *name;
    int16_t lo, hi, def;
} en_param_t;
const en_param_t *en_param_info(int i);
void en_param_text(int i, int v, char *buf);   /* the value as the screen shows it (12 bytes) */
float en_mix_gain(int v);                      /* a mix level as a gain: 0 off, EN_MIX0 1, 100 about +6 dB */

extern const char *const EN_NOTE_NAME[12];

/* ---- the world (saved: the storm, the fire, the kettle's turn) */
#define EN_WORLD_MAGIC 0x31535457u             /* "WTS1" */
typedef struct {
    uint32_t magic;                            /* EN_WORLD_MAGIC: a world; anything else: a fresh one */
    uint32_t minutes;                          /* the preset's own time */
    uint32_t rng;
    uint16_t storm;                            /* the storm now, 0..1000 */
    uint16_t arc_len, arc_at;                  /* this storm: minutes long, minutes in (arc_at > arc_len: calm) */
    uint16_t peak;                             /* this storm's height, 0..1000 */
    uint16_t calm_left;                        /* minutes of calm before the next storm */
    uint16_t fuel;                             /* the wood in the stove, 0..1000 */
    uint16_t heat;                             /* the stove's iron, 0..1000 */
    uint16_t kettle_left;                      /* minutes to the kettle */
    uint16_t pieces, storms, feeds, kettles;   /* how many so far */
    uint8_t style, last_tune, last_key, rsv;
} en_world_t;
typedef char en_world_small[sizeof(en_world_t) <= 64 ? 1 : -1];

/* commands (main loop -> render) */
void en_init(void);
void en_set(int param, int value);
void en_style(int i);                          /* a preset: a fresh world for it (en_world_put after, to restore one) */
void en_world_put(const en_world_t *w);        /* this world (if valid for the preset playing); w must stay as it is
                                                  until the next block has run */
void en_play(int on);                          /* playing / resting (what rings, rings on) */
void en_next(void);                            /* the player moves on: the piece ends now, the next begins soon */
void en_ff(int minutes);                       /* the world runs on this long, silently (tests) */
void en_event(int kind);                       /* an event now: EV_* (tests) */
void en_note(int note, int vel);               /* a key: the instrument next door (vel 0: lifted) */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { EV_NONE, EV_FEED, EV_SETTLE, EV_KETTLE, EV_GUST, EV_STORM, EV_PIECE };
int en_world_get(en_world_t *w);               /* a consistent copy of the world playing (0 = copied) */
extern volatile uint8_t en_playing, en_style_i;
extern volatile float en_fire;                 /* the flames now, 0..1 (flickering) */
extern volatile float en_glow;                 /* the stove's heat, 0..1 (slow) */
extern volatile float en_door;                 /* the stove's door open, 0..1 */
extern volatile float en_storm, en_gust;       /* the storm now, a gust's strength now, 0..1 */
extern volatile float en_kettle;               /* the kettle's steam, 0..1 */
extern volatile float en_music;                /* the music's level now, 0..1 (the doorway's glow) */
extern volatile uint32_t en_spark_ms;          /* the last pop (en_now_ms) */
extern volatile uint8_t en_instr;              /* PL_PIANO or PL_GUITAR: who plays now */
extern volatile uint8_t en_key_pc, en_minor;   /* the piece's key */
extern volatile uint8_t en_idiom;              /* the piece's kind (en_idiom_name) */
extern volatile uint8_t en_chord_pc;           /* the chord's root as a pitch class */
extern volatile uint8_t en_chord_q;            /* its quality: 0 major, 1 minor, 2 sus, 3 diminished */
extern volatile uint8_t en_chord_x;            /* its extension: 0 none, 1 seventh, 2 major seventh, 3 add9 */
extern volatile uint8_t en_section;            /* SEC_*: where the piece is */
extern volatile uint8_t en_voices;             /* voices sounding (tests) */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock */
extern volatile uint32_t en_last_note_ms;      /* the last note begun (a quiet moment: the UI saves then) */
extern volatile uint32_t en_notes_played;      /* notes begun since the start (tests) */
enum { SEC_GAP, SEC_INTRO, SEC_A, SEC_B, SEC_END };

/* the note log, for the screen (notes drifting out of the doorway): a ring; en_log_w counts them ever logged;
 * entry i is EN_LOG[i % EN_NLOG] */
#define EN_NLOG 32
typedef struct {
    uint32_t on;                               /* ms (en_now_ms) */
    uint8_t note, vel;                         /* MIDI; 0..127 */
    uint8_t role, rsv;                         /* R_* */
} en_logn_t;
extern volatile en_logn_t EN_LOG[EN_NLOG];
extern volatile uint32_t en_log_w;

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a preset's own settings (P_NSTYLE of them) */
const char *en_style_place(int i);             /* a few words: "early dark, birch", ... */
int en_style_sky(int i);                       /* its window's light (the screen's palette) */
const char *en_idiom_name(int i);              /* "waltz", "hymn", ... */
int en_ntunes(void);
void en_world_fresh(int style, en_world_t *w); /* a preset as it is first set */
int en_world_valid(const en_world_t *w, int style);
uint32_t en_hash(uint32_t base, uint32_t no);

enum { R_MEL, R_BASS, R_ACC, R_KEY };          /* a note's role (the tests' ear) */
#ifdef EN_HOST
/* the tests' ear: every note as it begins (ms, MIDI, level 0..1, R_*, the instrument), every chord (its root's pitch
 * class, the pitch classes in it as bits, the scale as bits, the section), every world event, and the tunes */
extern void (*en_dbg_note)(uint32_t ms, int note, float vel, int role, int instr);
extern void (*en_dbg_chord)(uint32_t ms, int root_pc, uint16_t pcs, uint16_t scale, int section);
extern void (*en_dbg_event)(uint32_t ms, int kind, const char *what);
int en_tune_check(int t, char *why);           /* 0: the tune holds together (bars full, strong beats on the chord) */
const char *en_tune_name(int t);
void en_force_tune(int t, int instr, int key); /* the next piece: this tune (tests; -1 any) */
#endif
