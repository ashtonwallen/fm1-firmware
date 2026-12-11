/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * TIN ROOF: ashtonwallen, 2026 */
/* The place: a cabin in a long summer storm, heard from the porch. Each preset is a place, a weather and a time of
 * day, with its own set of porch wind chimes.
 *
 *   STORM      storms build, peak and pass over tens of minutes, with lulls between. The world (saved) keeps where
 *              the storm is, how hard it rains, how much water is in the gutters.
 *   RAIN       rain on the tin roof: single drops ringing the metal (sparse impulses through the roof's few
 *              resonances), a wash under them; the density and the patter's pitch follow the storm. The gutters
 *              trickle, the downspout gurgles once they fill, drips keep falling off the eave after it eases.
 *   WIND       gusts in the trees and round the cabin (filtered noise); thunder rolling far off (low noise, slow
 *              swells: never a crack near the ear).
 *   CHIMES     porch wind chimes: tuned rods round a clapper that the wind swings. The clapper is a pendulum pushed by
 *              the gusts, so the chimes get busier in gusts and fall quiet in lulls. Every rod is a note of the
 *              preset's set (pentatonics, just and harmonic tunings, whole tone: no semitones), so whatever rings
 *              together fits. Under heavy rain only, a soft low bowed drone on a root the whole set fits over.
 *   CABIN      a fire crackling inside, a kettle now and then (its whistle on a note of the set), the room.
 *   KEYS       strike the rod nearest the key's note.
 *
 * Threads: en_render() runs in the audio interrupt, and runs the world too. Everything else posts commands, which
 * the render drains at the start of a block. Float only, no libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 13

/* parameters: ranges in en_param_info(). The first ten are a preset's own (each keeps them as left); Touch and the
 * mix are the player's */
enum {
    P_WIND, P_STORM, P_PACE, P_THUNDER,               /* the porch page */
    P_CLAPPER, P_RING, P_DRONE, P_ROOM,               /* the chimes page */
    P_WIDTH, P_KETTLE,                                /* the setup page */
    P_TOUCH,                                          /* the keys' level (global) */
    P_MRAIN, P_MCHIME, P_MSTORM, P_MCABIN,            /* the mix page (global): 80 is the designed level, 0 off */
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

/* ---- the world (saved: where the storm is, the rain, the gutters) */
#define EN_NROD 8
#define EN_WORLD_MAGIC 0x31464F52u             /* "ROF1" */
enum { PH_LULL, PH_BUILD, PH_PEAK, PH_PASS };
typedef struct {
    uint32_t magic;                            /* EN_WORLD_MAGIC: a world; anything else: a fresh one */
    uint32_t minutes;                          /* the preset's own time */
    uint32_t rng;
    uint16_t rain, wind;                       /* now, 0..1000 */
    uint16_t gutter;                           /* water in the gutters, 0..1000 */
    uint16_t peak;                             /* this storm's strength, 0..1000 */
    uint16_t ph_len, ph_left;                  /* the phase's length, minutes left in it */
    uint16_t kettle_left;                      /* minutes to the kettle */
    uint16_t storms, thunders, kettles, gusts; /* how many so far */
    uint8_t phase, style, droot, fire;         /* PH_*; the preset; the drone's root (index); the fire 0..100 */
} en_world_t;
typedef char en_world_small[sizeof(en_world_t) <= 64 ? 1 : -1];

/* commands (main loop -> render) */
void en_init(void);
void en_set(int param, int value);
void en_style(int i);                          /* a preset: a fresh world for it (en_world_put after, to restore one) */
void en_world_put(const en_world_t *w);        /* this world (if valid for the preset playing); w must stay as it is
                                                  until the next block has run */
void en_play(int on);                          /* playing / resting (what rings, rings on) */
void en_gust(void);                            /* a gust of wind, now */
void en_ff(int minutes);                       /* the world runs on this long, silently (tests) */
void en_event(int kind);                       /* an event now: EV_* (tests) */
void en_note(int note, int vel);               /* a key: strike the nearest rod (vel 0: nothing) */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { EV_NONE, EV_GUST, EV_THUNDER, EV_KETTLE, EV_STORM };
int en_world_get(en_world_t *w);               /* a consistent copy of the world playing (0 = copied) */
extern volatile uint8_t en_playing, en_style_i;
extern volatile float en_rain;                 /* the rain now, 0..1 */
extern volatile float en_wind;                 /* the wind now (gusts in it), 0..~1.3 */
extern volatile float en_gutter;               /* the gutters, 0..1 */
extern volatile float en_flash;                /* lightning far off: the sky's brightening now, 0..1 */
extern volatile float en_rumble;               /* thunder now, 0..1 */
extern volatile float en_kettle;               /* the kettle's whistle now, 0..1 */
extern volatile float en_fire;                 /* the fire's flicker now, 0..1 */
extern volatile float en_drone;                /* the drone's level now, 0..1 */
extern volatile float en_clap_x, en_clap_y;    /* the clapper, in units of the rods' circle */
extern volatile float en_ring[EN_NROD];        /* each rod's ring now, 0..1 */
extern volatile uint8_t en_nrod;
extern volatile uint8_t en_phase;              /* PH_* */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock */
extern volatile uint32_t en_last_note_ms;      /* the last strike (a quiet moment: the UI saves then) */
extern volatile uint32_t en_notes_played;      /* strikes since the start (tests) */
extern volatile uint32_t en_gusts;             /* gusts since the start (tests) */
extern volatile uint8_t en_voices;             /* voices sounding (tests) */

/* the strike log, for the screen: each rod struck, when, how hard. A ring: en_log_w counts them ever logged; entry
 * i is EN_LOG[i % EN_NLOG] */
#define EN_NLOG 32
typedef struct {
    uint32_t on;                               /* ms (en_now_ms) */
    uint8_t rod, vel;                          /* the rod; 0..127 */
    int8_t pc;                                 /* its pitch class */
    uint8_t rsv;
} en_logn_t;
extern volatile en_logn_t EN_LOG[EN_NLOG];
extern volatile uint32_t en_log_w;

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a preset's own settings (P_NSTYLE of them) */
const char *en_style_scale(int i);             /* "major pentatonic", "harmonic series", ... */
const char *en_style_time(int i);              /* "dusk", "afternoon", ... */
int en_style_tonic(int i);                     /* the set's degree 0, MIDI */
int en_style_nset(int i);                      /* notes an octave in its set */
int en_style_sky(int i);                       /* its sky (the screen's palette) */
int en_style_nrod(int i);
int en_rod_cents(int style, int rod);          /* a rod's pitch: cents above MIDI 0 */
int en_drone_cents(int style, int root);       /* a drone root's pitch (0 or 1): cents above MIDI 0 */
int en_cents_pc(int cents);                    /* the nearest pitch class */
void en_world_fresh(int style, en_world_t *w); /* a preset's world as it first is */
int en_world_valid(const en_world_t *w, int style);
uint32_t en_hash(uint32_t base, uint32_t no);

enum { R_CHIME, R_KEY, R_DRONE, R_KETTLE };    /* a note's role (the tests' ear) */
#ifdef EN_HOST
/* the tests' ear: every note as it begins (ms, cents above MIDI 0, level 0..1, R_*, the rod), every world event */
extern void (*en_dbg_note)(uint32_t ms, int cents, float vel, int role, int rod);
extern void (*en_dbg_event)(uint32_t ms, int kind, const char *what);
#endif
