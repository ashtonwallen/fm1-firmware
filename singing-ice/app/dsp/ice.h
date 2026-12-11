/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * SINGING ICE: ashtonwallen, 2026 */
/* The instrument: a frozen lake under a huge starry sky, played as music. Each preset (a place, a weather, an hour)
 * has a tuning set a composer would choose (pentatonics, just intonation, a harmonic series: no semitones) and two
 * curated chord paths in it, one for mild hours and one for the coldest.
 *
 *   ICE        the lake ice sings as it cracks and settles: "pews" (dispersive chirps falling fast from high onto a
 *              tuned note that rings on), deep booms that travel across the lake, slow groans, and in the hardest
 *              cold fine tinkles. They come in slow, sparse phrases (a call, often an answer from the far shore),
 *              every note in the set, the strong ones on the chord. Colder hours sing more.
 *   AIR        wind across open ice (its own level, the ambience), and now and then a skater far off.
 *   DRONE      a soft low drone on the chord, moving very slowly from chord to chord.
 *   SKY        a high shimmering pad on the chord, star glints, and the odd aurora swell.
 *   KEYS       a pew onto the set's note nearest the key.
 *
 * Threads: en_render() runs in the audio interrupt, and runs the world too. Everything else posts commands, which
 * the render drains at the start of a block. Float only, no libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 13

/* parameters: ranges in en_param_info(). The first ten are a preset's own (each keeps them as left); Touch (the
 * keys' level) and the mix are the player's */
enum {
    P_ICE, P_PACE, P_BOOMS, P_SWEEP,                  /* the ice page */
    P_LAKE, P_ECHO, P_TONE, P_WIDTH,                  /* the space page */
    P_DRIFT, P_EVENTS,                                /* the setup page */
    P_TOUCH,                                          /* the keys' level (global) */
    P_MICE, P_MAIR, P_MDRONE, P_MSKY,                 /* the mix page (global): 80 is the designed level, 0 off */
    P_NPARAMS
};
#define P_NSTYLE P_TOUCH                       /* the ones a preset keeps */
#define EN_MIX0 80                             /* a mix level of 0 dB */
typedef struct {
    const char *name;
    int16_t lo, hi, def;
} en_param_t;
const en_param_t *en_param_info(int i);
void en_param_text(int i, int v, char *buf);   /* the value as the screen shows it (12 bytes) */
float en_mix_gain(int v);                      /* a mix level as a gain: 0 off, EN_MIX0 1, 100 about +6 dB */

extern const char *const EN_NOTE_NAME[12];

/* ---- the world (saved: the cold, the wind, the chord, the events' clocks) */
#define EN_WORLD_MAGIC 0x31454349u             /* "ICE1" */
typedef struct {
    uint32_t magic;                            /* EN_WORLD_MAGIC: a world; anything else: a fresh one */
    uint32_t minutes;                          /* the preset's own time */
    uint32_t rng;
    uint16_t cold, cold_to, cold_left;         /* the cold 0..1000, where it heads, minutes to a new heading */
    uint16_t wind, wind_to, wind_left;         /* the wind, the same */
    uint16_t aurora_left, snap_left, skate_left;   /* to the next (minutes x 16) */
    uint16_t auroras, snaps, skaters;          /* how many so far */
    uint16_t phrases, booms;                   /* the ice's phrases and booms so far */
    uint8_t style, chord, path, rsv;           /* the chord: its place on the path, which path */
} en_world_t;
typedef char en_world_small[sizeof(en_world_t) <= 64 ? 1 : -1];

/* commands (main loop -> render) */
void en_init(void);
void en_set(int param, int value);
void en_style(int i);                          /* a preset: a fresh world for it (en_world_put after, to restore one) */
void en_world_put(const en_world_t *w);        /* this world (if valid for the preset playing); w must stay as it is
                                                  until the next block has run */
void en_play(int on);                          /* playing / resting (what rings, rings on) */
void en_next(void);                            /* the ice sings now: a phrase */
void en_ff(int minutes);                       /* the world runs on this long, silently (tests) */
void en_event(int kind);                       /* an event now: EV_* */
void en_note(int note, int vel);               /* a key: a pew onto the nearest note of the set (vel 0: nothing) */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { EV_NONE, EV_AURORA, EV_SNAP, EV_SKATER };
int en_world_get(en_world_t *w);               /* a consistent copy of the world playing (0 = copied) */
extern volatile uint8_t en_playing, en_style_i;
extern volatile float en_cold, en_wind;        /* now, 0..1 */
extern volatile float en_aurora, en_snap;      /* an aurora's, a cold snap's strength now, 0..1 */
extern volatile float en_skate, en_skate_x;    /* a skater's nearness (0 none .. 1), where across (-1..1) */
extern volatile float en_drone, en_sky;        /* the drone's and the pad's level now, 0..1 */
extern volatile uint8_t en_chord_pc;           /* the chord's root as a pitch class */
extern volatile uint8_t en_chord_q;            /* its quality: 0 major, 1 minor, 2 sus, 3 other */
extern volatile uint8_t en_singing;            /* a phrase is going */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock */
extern volatile uint32_t en_last_note_ms;      /* the last note begun (a quiet moment: the UI saves then) */
extern volatile uint32_t en_notes_played;      /* notes begun since the start (tests) */
extern volatile uint8_t en_voices;             /* voices sounding (tests) */

/* the ice log, for the screen: each sound of the ice as it begins. A ring: en_log_w counts them ever logged; entry
 * i is EN_LOG[i % EN_NLOG] */
enum { K_PEW, K_FAR, K_BOOM, K_GROAN, K_TINKLE, K_KEY, K_GLINT };
#define EN_NLOG 32
typedef struct {
    uint32_t on;                               /* ms (en_now_ms) */
    uint8_t kind, vel;                         /* K_*; 0..127 */
    int8_t pc;                                 /* its pitch class */
    int8_t pan;                                /* where across the lake, -100..100 */
} en_logn_t;
extern volatile en_logn_t EN_LOG[EN_NLOG];
extern volatile uint32_t en_log_w;

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a preset's own settings (P_NSTYLE of them) */
const char *en_style_scale(int i);             /* "major pentatonic", ... */
int en_style_tonic(int i);                     /* the set's degree 0, MIDI */
int en_style_nset(int i);                      /* notes an octave in its set */
int en_style_sky(int i);                       /* its sky (the screen's palette) */
int en_style_nchord(int i, int path);          /* chords on a path */
void en_style_chord(int i, int path, int k, int16_t *tones);   /* a chord's three tones, cents above the tonic */
int en_deg_cents(int style, int deg);          /* a degree's pitch: cents above MIDI 0 */
int en_cents_pc(int cents);                    /* the nearest pitch class */
void en_world_fresh(int style, en_world_t *w); /* a preset's world as it first is */
int en_world_valid(const en_world_t *w, int style);
uint32_t en_hash(uint32_t base, uint32_t no);

/* a note's role (the tests' ear): S the strong ones, on the chord */
enum { R_PEW, R_PEW_S, R_FAR, R_FAR_S, R_BOOM, R_GROAN, R_TINKLE, R_DRONE, R_SKY, R_GLINT, R_KEY, R_CASCADE };
#ifdef EN_HOST
/* the tests' ear: every note as it begins (ms, cents above MIDI 0, level, R_*), every chord (its tones, cents above
 * the tonic mod 1200, root first) and every world event */
extern void (*en_dbg_note)(uint32_t ms, int cents, float vel, int role);
extern void (*en_dbg_chord)(uint32_t ms, const int16_t *tones);
extern void (*en_dbg_event)(uint32_t ms, int kind, const char *what);
#endif
