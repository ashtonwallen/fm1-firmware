/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * ONE LONG NOTE: ashtonwallen, 2026 */
/* The instrument: one deep note that never stops. Everything else is made of its overtones: the harmonics 2 to 16 or
 * so for the tunes, up to 48 for the shimmer, in just tuning, so nothing clashes.
 *
 *   GROUND     up to four strands (the note, its fifth, its octave, a twin), each a pair of waves a fraction of a hertz
 *              apart, through a filter that opens and closes as the strand swells; inside them single partials come and
 *              go in turn. Six kinds: bowed, buzzing string (plucked round and round), voice, reeds, pipes, wire
 *   OVERTONES  a place in the harmonic series that lights up. A light is a narrow window that slides along the series,
 *              so a tune goes from harmonic to harmonic the way overtone singing does; or reeds, pipes, glass and bow
 *              (a note hands over to the next); or touched harmonics that ring
 *   SHIMMER    harmonics 12 to 48: small touched cells, and a slow sweep along the top of the series
 *   ROOM       a long hall, the only effect
 *
 * The form. A ground lasts about ten to twenty minutes and is made of scenes, in the order of its preset's arc:
 *   g still     the ground alone            l lights   single overtones, one after another
 *   p pairs     two at a time               h half     a tune's first phrase, and its second
 *   s song      a whole tune, four phrases  S song for two   the tune with a second voice
 *   w wide      a chord of three, the sweep c cascade  touched harmonics along the series
 * Then the turn: one overtone that the old ground and the next one share is held, the ground thins and slides (or hands
 * over, strand by strand) under it, and the same tone comes out as another harmonic of the new ground.
 *
 * Every tune, pair and chord is written by hand, as harmonic numbers.
 *
 * Threads: en_render() runs in the audio interrupt. Everything else posts commands, which the render drains at the
 * start of a block; the state below marked (UI) is written by the render and only read elsewhere. Float only, no
 * libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 13
#define EN_NH 48                               /* harmonics */

/* the mix's parts; the keys' own */
enum { PT_GROUND, PT_OVER, PT_SHIM, PT_KEYS, PT_N };
#define MIX_OFF (-30)                          /* a mix level at its bottom: off */

/* parameters: ranges in en_param_info(). The first nine are a preset's own (each keeps them as left); Length, Pitch and
 * the mix are the player's (global) */
enum {
    P_PACE, P_TUNES, P_TONE, P_BREATH,                /* the note page */
    P_BEATS, P_BUZZ, P_FIFTH, P_AIR,                  /* the sound page */
    P_WIDTH,                                          /* the setup page (with Length, Pitch) */
    P_LENGTH, P_PITCH,                                /* how long a ground lasts; semitones up or down */
    P_GROUND, P_OVER, P_SHIM, P_ROOM,                 /* the mix page: dB, MIX_OFF .. 6 */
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
void en_style(int i);                          /* a preset: a dip, and its own ground comes in */
void en_play(int on);                          /* playing / resting */
void en_turn(void);                            /* on to the next ground now */
void en_hold(int on);                          /* this ground goes on */
void en_octave(int o);                         /* the whole thing an octave down / up: -1, 0, 1 */
void en_start(uint32_t seed, int visit);       /* a seed's own grounds: from the first scene, or (a power-on) joined
                                                * somewhere with music in it */
void en_key(int h, int vel);                   /* the keys: harmonic h held (vel 0: let go) */
void en_note(int note, int vel);               /* MIDI: the harmonic nearest to this note */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { SC_STILL, SC_LIGHTS, SC_PAIRS, SC_SONG, SC_WIDE, SC_CASCADE, SC_TURN, SC_N };
extern volatile uint8_t en_playing, en_hold_on;
extern volatile uint8_t en_scene;              /* what goes on: SC_* */
extern volatile uint32_t en_ground_no;         /* grounds since the start (1, 2, ...) */
extern volatile uint32_t en_seed;
extern volatile float en_f0;                   /* the ground now, Hz (sliding during a turn) */
extern volatile float en_fb;                   /* the ground the overtones belong to, Hz */
extern volatile float en_flow;                 /* the lowest ground of the preset's round, Hz: the longest string */
extern volatile float en_fnext;                /* during a turn: where it goes, Hz (else 0) */
extern volatile uint32_t en_left_s;            /* about how long this ground has left, seconds */
extern volatile float EN_AMP[EN_NH + 1];       /* each overtone now, 0 .. about 1 (1: the ground itself) */
extern volatile float EN_AMPK[EN_NH + 1];      /* of these, the keys' */
extern volatile float en_level;                /* how full the ground is, 0 .. about 1 */
extern volatile float en_vu;                   /* the output, 0 .. 1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock */
extern volatile uint32_t en_notes_played;      /* overtones sounded since the start (tests) */
extern volatile uint32_t en_turns;             /* turns since the start (tests) */
extern volatile uint8_t en_voices;             /* partials sounding (tests) */

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a preset's own settings (P_NSTYLE of them) */
const char *en_scene_name(int s);              /* "Still", "Lights", ... */
int en_note_of(float hz);                      /* the nearest MIDI note */
uint32_t en_rand(uint32_t base, uint32_t no);
float en_mix_gain(int v);                      /* a mix level's gain (0 at MIX_OFF) */

#ifdef EN_HOST
/* the tests' ear: every overtone as it is sounded (scene letter, a kind letter, harmonic, seconds into the ground, how
 * long, velocity), every scene and every turn */
extern void (*en_dbg_note)(char scene, char kind, int h, float t, float len, float vel);
extern void (*en_dbg_scene)(char scene, float t, const char *what);
extern void (*en_dbg_turn)(float f_old, float f_new, int h_old, int h_new);
extern char en_dbg_c;                          /* the scene's letter now */
int en_dbg_ntunes(void);
int en_dbg_tune(int i, int phrase, uint8_t *h, uint8_t *d, int *under);   /* a written phrase: its notes, its mode */
const char *en_dbg_arc(int style);
#endif
