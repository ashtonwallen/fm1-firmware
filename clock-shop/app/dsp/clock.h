/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * CLOCK SHOP: ashtonwallen, 2026 */
/* The instrument: a clockmaker's shop at night, full of clocks, played as music. Each shop (preset) is in one key,
 * with its own clocks, chime, music boxes and weather.
 *
 *   TICKS      every clock ticks at its own rate: pendulum lengths in simple ratios (1, 3/2, 4/3, 2...), each tick
 *              and tock a soft tuned knock of wood or brass on the key's root, second, fifth or sixth (never the
 *              third, so they sit under any chord the boxes play). A hair of difference between the clocks (Phase)
 *              lets the patterns slide against each other, slowly, like a phase piece.
 *   CHIMES     the shop's time follows the device's uptime. At the quarters the chiming clock plays its chime on
 *              tuned rods or bells (curated tunes: Westminster changes, rows rung on five bells, ting-tang, a
 *              growing quarter tune); at the hour every clock that strikes counts the hour on its own bell, each a
 *              little out of step, so the strokes overlap into the key's chord. A cuckoo calls the half and the hour.
 *   BOXES      now and then a music box plays one of a few curated tunes (melody, bass and broken chords in the
 *              key), slowing a little as its spring runs down; some shops have a carillon clock instead or as well.
 *   WINDING    clocks run down over hours (tick slower, softer, stop) and are wound again later, so the texture
 *              thins and thickens through the night. The chiming clock never stops.
 *   ROOM       room tone, and rain on the window when the shop's weather brings it: the ambience, its own level.
 *   KEYS       pluck the music box's comb, on the nearest note of the key.
 *
 * Threads: en_render() runs in the audio interrupt, and runs the world too. Everything else posts commands, which
 * the render drains at the start of a block. Float only, no libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 12
#define EN_NCLOCK 8

/* parameters: ranges in en_param_info(). The first seven are a shop's own (each shop keeps them as left); Touch,
 * Start and the mix are the player's */
enum {
    P_CLOCKS, P_PHASE, P_CHIMES, P_BOXES,             /* the shop page */
    P_ROOM, P_TONE, P_WIND,                           /* the room page (with Touch) */
    P_TOUCH, P_START,                                 /* the keys' level; the time at power-on (global) */
    P_MTICK, P_MCHIME, P_MBOX, P_MROOM,               /* the mix page (global): 80 is the designed level, 0 off */
    P_NPARAMS
};
#define P_NSTYLE P_TOUCH                       /* the ones a shop keeps */
#define EN_MIX0 80                             /* a mix level of 0 dB */
#define EN_START_LEFT 0                        /* Start: the time as it was left */
typedef struct {
    const char *name;
    int16_t lo, hi, def;
} en_param_t;
const en_param_t *en_param_info(int i);
void en_param_text(int i, int v, char *buf);   /* the value as the screen shows it (12 bytes) */
float en_mix_gain(int v);                      /* a mix level as a gain: 0 off, EN_MIX0 1, 100 about +6 dB */
void en_time_text(int minutes, char *buf);     /* "9:41 pm" (12 bytes) */

extern const char *const EN_NOTE_NAME[12];

/* ---- the world (saved: each clock's winding, the weather) */
#define EN_WORLD_MAGIC 0x314B4C43u             /* "CLK1" */
typedef struct {
    uint16_t reserve;                          /* minutes it runs on before it runs down (0: stopped) */
    uint16_t wait;                             /* stopped: minutes until it is wound */
    uint16_t stopped;                          /* stopped: the time its hands show (minutes of the day) */
    uint16_t rsv;
} en_clk_t;
typedef struct {
    uint32_t magic;                            /* EN_WORLD_MAGIC: a world; anything else: a fresh one */
    uint32_t minutes;                          /* minutes the shop has played */
    uint32_t rng;
    uint16_t rain, rain_to, rain_left;         /* rain 0..1000, where it heads, minutes to a new heading */
    uint16_t box_left;                         /* minutes to the next music box */
    uint16_t boxes, hours, windings;           /* how many so far */
    uint8_t style, nclock;
    en_clk_t c[EN_NCLOCK];
} en_world_t;
typedef char en_world_small[sizeof(en_world_t) <= 112 ? 1 : -1];

/* commands (main loop -> render) */
void en_init(void);
void en_set(int param, int value);
void en_style(int i);                          /* a shop: a fresh world for it (en_world_put after, to restore one) */
void en_world_put(const en_world_t *w);        /* this world (if valid for the shop playing); w must stay as it is
                                                  until the next block has run */
void en_time(int minutes, int sec);            /* the shop's time of day: minutes 0..1439, seconds */
void en_play(int on);                          /* playing / resting (what rings, rings on) */
void en_box(void);                             /* a music box (or the carillon) plays now */
void en_ff(int minutes);                       /* the world runs on this long, silently (tests) */
void en_event(int kind);                       /* an event now: EV_* (tests) */
void en_note(int note, int vel);               /* a key: the comb, on the key's nearest note (vel 0: lifted) */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { EV_NONE, EV_QUARTER, EV_HOUR, EV_BOX, EV_RUNDOWN, EV_WIND, EV_RAIN };
int en_world_get(en_world_t *w);               /* a consistent copy of the world playing (0 = copied) */
extern volatile uint8_t en_playing, en_style_i;
extern volatile uint16_t en_tod;               /* the shop's time: minutes of the day */
extern volatile uint8_t en_tod_sec;            /* and seconds */
extern volatile float en_rain;                 /* the rain now, 0..1 */
extern volatile uint8_t en_going[EN_NCLOCK];   /* each clock (by its place on the wall): 0 still, 1 going */
extern volatile float en_swing[EN_NCLOCK];     /* its pendulum's swing now, 0..1 */
extern volatile uint32_t en_tick_ms[EN_NCLOCK];   /* its last tick (en_now_ms) */
extern volatile uint16_t en_tick_per[EN_NCLOCK];  /* ms a tick now */
extern volatile uint8_t en_tick_side[EN_NCLOCK];  /* 0 tick, 1 tock (the pendulum's side) */
extern volatile float en_ring[EN_NCLOCK];      /* its bell ringing now (striking, chiming), 0..1 */
extern volatile uint8_t en_cuckoo;             /* the cuckoo is out */
extern volatile float en_comb;                 /* the music box playing, 0..1 (its lid) */
extern volatile uint8_t en_carillon;           /* the carillon plays */
extern volatile int8_t en_bell_pc;             /* the last chime or box note's pitch class (-1 none) */
extern volatile uint8_t en_chiming;            /* EV_QUARTER / EV_HOUR while a chime or a strike runs, else 0 */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock */
extern volatile uint32_t en_last_note_ms;      /* the last chime or box note begun (a quiet moment: the UI saves then) */
extern volatile uint32_t en_notes_played;      /* chime, strike and box notes begun since the start (tests) */
extern volatile uint32_t en_ticks;             /* ticks since the start (tests) */
extern volatile uint32_t en_strikes;           /* hour strokes since the start (tests) */
extern volatile uint32_t en_quarters;          /* chimes begun since the start (tests) */
extern volatile uint32_t en_boxes_played;      /* music boxes begun since the start (tests) */
extern volatile uint8_t en_voices;             /* voices sounding (tests) */

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a shop's own settings (P_NSTYLE of them) */
const char *en_style_chime(int i);             /* "Westminster", "ting-tang", ... */
const char *en_style_mode(int i);              /* "major", "minor", "Dorian" */
int en_style_tonic(int i);                     /* the key's tonic, MIDI */
int en_style_wall(int i);                      /* its wallpaper (the screen's palette) */
int en_style_nclock(int i);                    /* clocks on its wall */
int en_style_slot(int i, int k);               /* clock k's place on the wall (EN_NCLOCK places); -1 none */
int en_style_cuckoo(int i);                    /* a cuckoo clock on the wall */
int en_style_carillon(int i);                  /* a carillon clock */
int en_style_carbox(int i);                    /* its boxes are the carillon's (no music box) */
int en_scale_has(int style, int pc);           /* the key has this pitch class */
void en_world_fresh(int style, en_world_t *w); /* a shop as it is first found */
int en_world_valid(const en_world_t *w, int style);
uint32_t en_hash(uint32_t base, uint32_t no);

enum { R_TICK, R_CHIME, R_STRIKE, R_CUCKOO, R_BOX_MEL, R_BOX_ACC, R_CARILLON, R_KEY, R_WIND };   /* a note's role */
#ifdef EN_HOST
/* the tests' ear: every note as it begins (ms, MIDI note x 100 + cents, level 0..1, R_*, the clock or -1), every
 * box chord (root pitch class, quality 0 major 1 minor 2 dominant) and every world event */
extern void (*en_dbg_note)(uint32_t ms, int cents, float vel, int role, int clock);
extern void (*en_dbg_chord)(uint32_t ms, int root_pc, int quality, int bar);
extern void (*en_dbg_event)(uint32_t ms, int kind, const char *what);
#endif
