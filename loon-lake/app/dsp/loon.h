/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * LOON LAKE: ashtonwallen, 2026 */
/* The place: a northern lake from dusk through the night into dawn. Each preset (a lake) has a tuning set a composer
 * would choose (pentatonics and their just-tuned cousins: no semitones), two curated chord paths in it (one for dusk
 * and dawn, one for the dark hours) and its own weather, frogs, echo and register.
 *
 *   WATER   lapping on the shore and the canoe's hull (the hull's knock tuned to the chord's root), a breeze over the
 *           water that rises and falls over minutes, a fish or a paddle's drip now and then, a beaver's slap rarely.
 *   LOONS   the melody. A near loon calls (wails, tremolos, yodels, hoots: curated shapes whose held notes are always
 *           tones of the chord) and a far loon answers across the water, darker, with the lake's echo.
 *   FROGS   spring peepers in chorus, each on its own steady period so they drift in and out of step, tuned to the
 *           chord's tones high up; bullfrogs' low calls in bouts, on the chord's root.
 *   DRONE   a soft, warm drone: a low root and a few voices above, crossfading to the next chord of the path every few
 *           minutes, common tones held.
 *   NIGHT   the light: dusk, the first stars, the moon rising (some nights), deep night, the hour before light, dawn,
 *           and round again. It shapes everything: how often the loons call and which calls, how loud the frogs are,
 *           how bright and how wide the drone is. Events: a beaver's slap (the frogs hush, then start again), a loon
 *           chorus (three loons trading tremolos and wails).
 *   KEYS    a loon wails on the set's note nearest the key, for as long as it is held; the far loon answers.
 *
 * Threads: en_render() runs in the audio interrupt, and runs the world too. Everything else posts commands, which
 * the render drains at the start of a block. Float only, no libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 12

/* parameters: ranges in en_param_info(). The first ten are a lake's own (each lake keeps them as left); Touch (the
 * keys' level) and the mix are the player's */
enum {
    P_CALLS, P_CHORUS, P_BREEZE, P_PACE,              /* the lake page */
    P_SPACE, P_ECHO, P_TONE, P_WIDTH,                 /* the air page */
    P_NIGHT, P_EVENTS,                                /* the setup page */
    P_TOUCH,                                          /* the keys' level (global) */
    P_MWATER, P_MLOONS, P_MFROGS, P_MDRONE,           /* the mix page (global): 80 is the designed level, 0 off */
    P_NPARAMS
};
#define P_NSTYLE P_TOUCH                       /* the ones a lake keeps */
#define EN_MIX0 80                             /* a mix level of 0 dB */
typedef struct {
    const char *name;
    int16_t lo, hi, def;
} en_param_t;
const en_param_t *en_param_info(int i);
void en_param_text(int i, int v, char *buf);   /* the value as the screen shows it (12 bytes) */
float en_mix_gain(int v);                      /* a mix level as a gain: 0 off, EN_MIX0 1, 100 about +6 dB */

extern const char *const EN_NOTE_NAME[12];

/* ---- the world (saved: the night's clock, the breeze, the chord, the events' timers) */
#define EN_CYCLE 60000u                        /* the night's clock: dusk at 0, dawn near the end */
#define EN_WORLD_MAGIC 0x314E4F4Cu             /* "LON1" */
typedef struct {
    uint32_t magic;                            /* EN_WORLD_MAGIC: a world; anything else: a fresh one */
    uint32_t minutes;                          /* the lake's own time */
    uint32_t rng;
    uint16_t clock;                            /* where the night is: 0 .. EN_CYCLE-1 */
    uint16_t moonrise;                         /* this night's moonrise on the clock (0: no moon tonight) */
    uint16_t breeze, breeze_to, breeze_left;   /* breeze 0..1000, where it heads, minutes to a new heading */
    uint16_t chord_left;                       /* seconds to the next chord */
    uint16_t beaver_left, chorus_left;         /* sixteenths of a minute to the next */
    uint16_t beavers, choruses;                /* how many so far */
    uint16_t calls;                            /* the loons' exchanges so far */
    uint16_t nights;                           /* times round the clock */
    uint8_t style, chord, path, rsv;           /* the lake; the chord in its path; which path */
} en_world_t;
typedef char en_world_small[sizeof(en_world_t) <= 64 ? 1 : -1];

/* commands (main loop -> render) */
void en_init(void);
void en_set(int param, int value);
void en_style(int i);                          /* a lake: a fresh world for it (en_world_put after, to restore one) */
void en_world_put(const en_world_t *w);        /* this world (if valid for the lake playing); w must stay as it is
                                                  until the next block has run */
void en_play(int on);                          /* playing / resting (what rings, rings on) */
void en_next(void);                            /* a loon calls now (and the far one answers) */
void en_ff(int minutes);                       /* the world runs on this long, silently (tests) */
void en_event(int kind);                       /* an event now: EV_* */
void en_note(int note, int vel);               /* a key: a loon's wail on the nearest note (vel 0: lifted) */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { EV_NONE, EV_BEAVER, EV_CHORUS, EV_CHORD };
enum { PH_DUSK, PH_STARS, PH_MOONRISE, PH_DEEP, PH_BEFORE, PH_DAWN };
#define EN_NPEEP 10
#define EN_NLOON 3                             /* the near loon, the far one, the keys' */
int en_world_get(en_world_t *w);               /* a consistent copy of the world playing (0 = copied) */
extern volatile uint8_t en_playing, en_style_i;
extern volatile float en_light;                /* the sky's light now, 0 (dark) .. 1 */
extern volatile float en_moon;                 /* the moon's height, 0 (down) .. 1 */
extern volatile float en_breeze;               /* the breeze now, 0..1 */
extern volatile float en_lap;                  /* the water's lapping now, 0..1 */
extern volatile float en_loon[EN_NLOON];       /* each loon's voice now, 0..1 */
extern volatile float en_peep[EN_NPEEP];       /* each peeper's peep now, 0..1 */
extern volatile float en_bull;                 /* the bullfrogs now, 0..1 */
extern volatile float en_hush;                 /* the frogs hushed (after a slap), 0..1 */
extern volatile uint32_t en_slap_ms;           /* the last beaver's slap (en_now_ms; 0 none) */
extern volatile int16_t en_chord_t[4];         /* the chord: cents above the tonic (mod 1200), root first */
extern volatile uint8_t en_chord_n;            /* its tones (3 or 4) */
extern volatile uint8_t en_chord_pc;           /* its root as a pitch class */
extern volatile uint8_t en_phase;              /* PH_*: where the night is */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock */
extern volatile uint32_t en_last_note_ms;      /* the last loon, drone or bullfrog note begun (a quiet moment) */
extern volatile uint32_t en_notes_played;      /* notes begun since the start (tests) */
extern volatile uint32_t en_chords;            /* chord changes since the start (tests) */
extern volatile uint8_t en_voices;             /* voices sounding (tests) */
extern volatile uint8_t en_calling;            /* a loon's call is going on */

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a lake's own settings (P_NSTYLE of them) */
const char *en_style_scale(int i);             /* "major pentatonic", ... */
int en_style_tonic(int i);                     /* the set's degree 0 as a pitch class */
int en_style_nset(int i);                      /* notes an octave in its set */
int en_style_set(int i, int k);                /* the set's note k: cents above the tonic */
int en_style_look(int i);                      /* what the screen shows at this lake: F_* */
enum { F_CANOE = 1, F_FLIES = 2, F_METEORS = 4, F_ICE = 8, F_CLIFF = 16, F_FIRE = 32, F_DIPPER = 64, F_DOCK = 128,
       F_ISLE = 256, F_WAVES = 512 };
int en_cents_pc(int cents);                    /* the nearest pitch class */
int en_phase_of(uint32_t clock);               /* PH_* at a point on the clock */
float en_light_at(uint32_t clock);             /* the light there, 0..1 */
void en_world_fresh(int style, en_world_t *w); /* a lake as it is first found */
int en_world_valid(const en_world_t *w, int style);
uint32_t en_hash(uint32_t base, uint32_t no);
const char *en_phase_name(int ph);             /* "dusk", "first stars", ... */

enum { R_DRONE, R_BASS, R_LOON, R_FAR, R_PEEP, R_BULL, R_KNOCK, R_KEY };   /* a note's role (the tests' ear) */
#ifdef EN_HOST
/* the tests' ear: every note as it begins (ms, cents above MIDI 0, level, R_*), every chord (its tones, cents above
 * the tonic mod 1200, root first) and every world event */
extern void (*en_dbg_note)(uint32_t ms, int cents, float vel, int role);
extern void (*en_dbg_chord)(uint32_t ms, const int16_t *tones, int n);
extern void (*en_dbg_event)(uint32_t ms, int kind, const char *what);
#endif
