/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * LONG ORBIT: ashtonwallen, 2027 */
/* The instrument: a comet on a long ellipse round its star. Where it is decides everything else. The orbit is a real
 * one (Kepler's equation, solved as it goes), so the comet lingers far out and hurries near the star; a lap is two
 * hours unless the Lap knob says otherwise.
 *
 * Each lap has one suite (score.h): chords for three distances, and a theme. By how near the comet is (en_near, 0 at
 * the far end, 1 at the closest point) there are five stages:
 *   FAR      two open notes at a time over a low hum, single notes with long gaps
 *   DRIFT    the chords fill, the theme's first notes are heard, a little dust after them
 *   FALL     four chords, the line that leads to the theme, slow broken chords
 *   BRIGHT   the chords move twice as fast, parts of the theme, the tail in eighths
 *   CLOSE    the whole theme over its eight chords, the tail in sixteenths; at the closest point the key goes up
 * On the way out the same in reverse, in the new key, with the tail turned to fall. At the far end a new lap begins:
 * another suite, in a key near the last.
 *
 * Six planets go round on orbits of their own. Each is met once a lap, where the comet crosses its orbit, and has one
 * short phrase: a little of it before, the whole as they pass, a trace after.
 *
 *   PAD     two detuned waves a note through a low-pass that opens with the distance; a slow second line near the star
 *   TAIL    broken chords: a plucked synth, a harp, glass or a tine
 *   MOTIF   the theme, the single notes, the planets
 *   DEEP    the bass, and a hum on the tonic that is strongest far out
 *
 * Mix: four part levels, off to +6 dB; off silences the part and its sends.
 *
 * Threads: en_render() runs in the audio interrupt. Everything else posts commands, which the render drains at the
 * start of a block; the state below marked (UI) is written by the render and only read elsewhere. Float only, no
 * libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 13

/* instruments (the Keys knob picks one for the keys) */
enum { I_GLASS, I_TINE, I_HARP, I_SEQ, I_LEAD, I_N };
/* the mix's parts */
enum { PT_PAD, PT_TAIL, PT_MOTIF, PT_DEEP, PT_KEYS, PT_N };
#define MIX_OFF (-30)                          /* a mix level at its bottom: off */

/* parameters: ranges in en_param_info(). The first nine are a preset's own (each keeps them as left); Lap, Keys and
 * the mix are the player's (global) */
enum {
    P_NOTES, P_TONE, P_SPACE,                         /* the orbit page (with Lap) */
    P_ECHO, P_CHORUS, P_RING, P_SWELL,                /* the sound page */
    P_SPEED, P_WIDTH,                                 /* the setup page (with Keys) */
    P_LAP, P_KEYS,                                    /* how long a lap takes; the keys' instrument */
    P_PAD, P_TAIL, P_MOTIF, P_DEEP,                   /* the mix page: dB, MIX_OFF .. 6 */
    P_NPARAMS
};
#define P_NSTYLE (P_WIDTH + 1)                 /* the ones a preset keeps */
typedef struct {
    const char *name;
    int16_t lo, hi, def;
} en_param_t;
const en_param_t *en_param_info(int i);
void en_param_text(int i, int v, char *buf);   /* the value as the screen shows it (12 bytes) */

extern const char *const EN_NOTE_NAME[12];

/* commands (main loop -> render) */
void en_init(void);
void en_set(int param, int value);
void en_style(int i);                          /* a preset: from the next lap */
void en_play(int on);                          /* playing / resting (what rings, rings on) */
void en_skip(void);                            /* a quick fade, then the next lap, joined on its way in */
void en_hold(int on);                          /* the comet stays at this distance; the music goes on */
void en_goto(uint32_t u);                      /* a quick fade, then this lap from place u (en_u's units) */
void en_visit(uint32_t seed);                  /* a power-on: its own laps, the first joined where there is music */
void en_start(uint32_t seed, uint32_t u);      /* (tests) a new start at a given place */
void en_note(int note, int vel);               /* keys played along (vel 0: off) */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { ST_FAR, ST_DRIFT, ST_FALL, ST_BRIGHT, ST_CLOSE, ST_N };
#define EN_TPB 480                             /* ticks a beat; a block is four bars of four */
#define EN_BLOCK (16 * EN_TPB)
extern volatile uint8_t en_playing, en_holding;
extern volatile uint8_t en_fading;             /* between places: fading out, not yet begun again */
extern volatile uint32_t en_lap_no;            /* laps since the start (1, 2, ...) */
extern volatile uint32_t en_seed_base;         /* the start's seed */
extern volatile uint32_t en_u;                 /* the place on the lap: a turn is 2^32; 0 the far end, half the closest */
extern volatile uint32_t en_lap_ms;            /* how long a lap takes */
extern volatile float en_ecc;                  /* the orbit's eccentricity (the preset's) */
extern volatile float en_near;                 /* 0 the far end .. 1 the closest point */
extern volatile uint8_t en_stage, en_out;      /* ST_*; on the way out */
extern volatile uint8_t en_key, en_mode;       /* the key: pitch class; its mode (en_mode_name) */
extern volatile uint8_t en_bpm;
extern volatile uint16_t en_chord_pcs;         /* the harmony now, as pitch classes (bit i) */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile float en_tail;                 /* how thick the tail is, 0..1, easing */
extern volatile uint32_t en_now_ms;            /* the engine's clock */
extern volatile uint32_t en_notes_played;      /* notes struck since the start (tests) */
extern volatile uint32_t en_met;               /* planets passed since the start (tests) */
extern volatile uint32_t en_lifts;             /* key changes at the closest point (tests) */
extern volatile uint8_t en_voices;             /* voices sounding (tests: the polyphony) */

/* the planets: radius (the orbit's half length is 1), where it is met (a place on the lap, and the direction from the
 * star there), its size and kind */
#define EN_NPLANET 6
typedef struct {
    float r, mx, my;
    uint32_t u;
    uint8_t size, kind;
} en_planet_t;
extern volatile en_planet_t EN_PLANET[EN_NPLANET];

/* every note as it sounds: for the screen. A ring: en_spark_w counts them */
#define EN_NSPARK 64
typedef struct {
    uint32_t ms;
    uint8_t note, vel, part, who;              /* who: a planet + 1, or 0 */
} en_spark_t;
extern volatile en_spark_t EN_SPARK[EN_NSPARK];
extern volatile uint32_t en_spark_w;

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a preset's own settings (P_NSTYLE of them) */
float en_style_ecc(int i);
const char *en_mode_name(int m);               /* "major", "Lydian", "minor", ... */
const char *en_inst_name(int i);
uint32_t en_rand(uint32_t base, uint32_t no);
float en_mix_gain(int v);                      /* a mix level's gain (0 at MIX_OFF) */
float en_kepler(uint32_t u, float e);          /* the eccentric anomaly (radians, -pi..pi) at place u */
float en_near_of(uint32_t u, float e);
uint32_t en_place(float near_, int out, float e);      /* the place where it is this near */
int en_lap_minutes(int v);                     /* the Lap knob's value in minutes */

#ifdef EN_HOST
/* the tests' ear: every note as it is written (block, tick in it, note, velocity, a source letter, its instrument,
 * length in ticks), every harmony, each block with its stage, what it is and how near */
extern void (*en_dbg_note)(int block, int tick, int note, float vel, int src, int inst, int dur);
extern void (*en_dbg_chord)(int block, int tick, uint16_t pcs, const int8_t *vc, int nvc, int bass);
extern void (*en_dbg_block)(int block, int stage, int out, const char *what, float near_, int key);
void en_dbg_run(int blocks);                   /* blocks written with no sound: for reading and checking a lap quickly */
int en_dbg_events(void);                       /* how full the event list is */
int en_dbg_key(void);                          /* the key as it is being written (a note) */
#endif
