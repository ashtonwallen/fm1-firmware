/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * FOG HARBOUR: ashtonwallen, 2026 */
/* The instrument: a harbour mouth in fog. Each preset is one of the seven-note modes with eight chords voiced by hand
 * in it, and bells tuned to the five notes of that mode which no chord of it can rub against.
 *
 *   BUOYS      six bell buoys, each its own bell and its own slow period, rocking on the swell: a stroke as one leans
 *              over, now and then a softer one as it leans back. They drift into step and out again. The swell comes
 *              in groups, so each falls quiet for a while.
 *   CHIMES     two chime buoys, near and far, play short written phrases in the horns' gaps: a call, then an answer.
 *   HORNS      the low one at the breakwater, the near one on the pier, the far one on the headland. They carry the
 *              harmony, one after another, each chord one of five written exchanges.
 *   FOG        a pad on the same chord, and the air. Thick fog: darker, wetter, more horn, two bells. Clear: nearer,
 *              brighter, all the bells, the chimes, gulls. It comes and goes over tens of minutes.
 *   FORM       A, A thinner, B, A: sixteen chords, then slack water with the horns silent; then a near key, or home.
 *   WATER      a wash, laps on the pilings, a halyard tapping, gulls, now and then a slow boat whose wake rocks the
 *              buoys after it has gone by.
 *   KEYS       ring the bell nearest the key.
 *
 * Threads: en_render() runs in the audio interrupt and runs the world too. Everything else posts commands, which
 * the render drains at the start of a block. Float only, no libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 13

/* parameters: ranges in en_param_info(). The first ten are a preset's own (each keeps them as left); Touch (the keys'
 * level) and the mix are the player's */
enum {
    P_FOG, P_SWELL, P_PACE, P_WEATHER,            /* the harbour page */
    P_HORN, P_BELL, P_RING, P_ROOM,               /* the sound page */
    P_WIDTH, P_PASSING,                           /* the setup page */
    P_TOUCH,                                      /* the keys' level (global) */
    P_MBELLS, P_MHORNS, P_MFOG, P_MWATER,         /* the mix page (global): 80 is 0 dB, 0 off */
    P_NPARAMS
};
#define P_NSTYLE P_TOUCH                           /* the ones a preset keeps */
#define EN_MIX0 80                                 /* a mix level of 0 dB */
typedef struct {
    const char *name;
    int16_t lo, hi, def;
} en_param_t;
const en_param_t *en_param_info(int i);
void en_param_text(int i, int v, char *buf);       /* the value as the screen shows it (12 bytes) */
float en_mix_gain(int v);                          /* a mix level as a gain: 0 off, EN_MIX0 1, 100 about +6 dB */

extern const char *const EN_NOTE_NAME[12];

/* ---- the world (saved: the fog, where the music is) */
#define EN_WORLD_MAGIC 0x31484746u                 /* "FGH1" */
#define EN_NFORM 16                                /* chords in a pass */
typedef struct {
    uint32_t magic;                                /* EN_WORLD_MAGIC: a world; anything else: a fresh one */
    uint32_t minutes;                              /* minutes it has played */
    uint32_t rng;
    uint32_t passes;                               /* passes of the form so far */
    uint16_t fog, fog_to;                          /* the fog 0 (clear) .. 1000 (thick), where it heads */
    uint16_t wx_left;                              /* minutes to its next turn */
    uint16_t boats;                                /* how many have gone by */
    uint8_t style, pos, key, side;                 /* the chord's place in the form; 0 home, 1 the near key; the last turn */
    uint8_t rsv[8];
} en_world_t;
typedef char en_world_small[sizeof(en_world_t) <= 64 ? 1 : -1];

/* commands (main loop -> render) */
void en_init(void);
void en_set(int param, int value);
void en_style(int i);                              /* a preset: a fresh world for it (en_world_put after, to restore one) */
void en_world_put(const en_world_t *w);            /* this world (if valid for the preset playing); w must stay as it
                                                      is until the next block has run */
void en_visit(uint32_t seed);                      /* a power-on: how it opens this time (the fog stays about as it was) */
void en_play(int on);                              /* playing / resting (what sounds, rings away) */
void en_fog_turn(void);                            /* the fog rolls in, or lifts, now */
void en_ff(int minutes);                           /* the world runs on this long, silently (tests) */
void en_event(int kind);                           /* an event now: EV_* (tests) */
void en_note(int note, int vel);                   /* a key: ring the nearest bell (vel 0: lifted, nothing) */
void en_panic(void);                               /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { EV_NONE, EV_THICK, EV_CLEAR, EV_BOAT, EV_GULL, EV_SLACK };
enum { H_LOW, H_NEAR, H_FAR, EN_NHORN };
#define EN_NBUOY 6
int en_world_get(en_world_t *w);                   /* a consistent copy of the world playing (0 = copied) */
extern volatile uint8_t en_playing, en_style_i;
extern volatile float en_fog;                      /* now, 0 clear .. 1 thick */
extern volatile uint8_t en_fog_going;              /* where it heads: 0 clearer, 1 thicker, 2 staying */
extern volatile float en_buoy_ang[EN_NBUOY];       /* how far each buoy leans now, -1..1 */
extern volatile float en_buoy_amp[EN_NBUOY];       /* its bell ringing now, 0..1 */
extern volatile float en_buoy_on[EN_NBUOY];        /* 1 heard in this fog .. 0 lost in it */
extern volatile uint8_t en_buoy_pc[EN_NBUOY];      /* its note, a pitch class */
extern volatile float en_chime_amp[2];             /* the chime buoys, near and far */
extern volatile uint8_t en_chime_pc[2];
extern volatile float en_horn_amp[EN_NHORN];       /* each horn now, 0..1 */
extern volatile uint8_t en_horn_pc[EN_NHORN];
extern volatile float en_boat;                     /* the boat's way across, 0..1; -1 none */
extern volatile int8_t en_boat_dir;                /* 1 left to right, -1 back */
extern volatile float en_wake;                     /* the wake on the water, 0..1 */
extern volatile float en_lap;                      /* the water lapping now, 0..1 */
extern volatile uint8_t en_chord_pc;               /* the chord's root as a pitch class */
extern volatile uint8_t en_chord_q;                /* its quality: 0 major, 1 minor, 2 sus */
extern volatile uint8_t en_slack;                  /* 1 at slack water, between passes */
extern volatile uint32_t en_gull_ms;               /* the last gull's call began (en_now_ms; 0 none) */
extern volatile float en_gull_x;                   /* where it was, -1 (left) .. 1 */
extern volatile float en_vu_l, en_vu_r;            /* the output, 0..1 */
extern volatile uint32_t en_now_ms;                /* the engine's clock */
extern volatile uint32_t en_hush_ms;               /* the last time no horn sounded and no bell had just been struck */
extern volatile uint32_t en_notes_played;          /* strokes and calls since the start (tests) */
extern volatile uint32_t en_chords;                /* chord changes since the start (tests) */
extern volatile uint8_t en_voices;                 /* voices sounding (tests) */

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);         /* a preset's own settings (P_NSTYLE of them) */
const char *en_style_scale(int i);                 /* "Dorian", ... */
int en_style_tonic(int i);                         /* MIDI */
int en_style_near(int i);                          /* the near key: semitones from home */
int en_style_mode(int i, int k);                   /* the mode's degree k (0..6): semitones above the tonic */
int en_style_chord(int i, int c, int v);           /* chord c (0..7), voice v (0 the bass .. 3 the top): semitones */
int en_style_buoy(int i, int b);                   /* buoy b's bell: semitones above the tonic */
int en_style_light(int i);                         /* its light (the screen's palette) */
const char *en_fog_word(float fog);                /* "clear", "haze", "banks", "thick", "dense" */
void en_world_fresh(int style, en_world_t *w);     /* a preset's world as it is first found */
int en_world_valid(const en_world_t *w, int style);
uint32_t en_hash(uint32_t base, uint32_t no);

enum { R_BUOY, R_CHIME, R_HORN, R_KEY };           /* a note's role (the tests' ear) */
#ifdef EN_HOST
/* the tests' ear: every note as it begins (ms, MIDI, level 0..1, R_*, which buoy, chime or horn, seconds held), every
 * chord (its voices, MIDI; its place in the form), every world event */
extern void (*en_dbg_note)(uint32_t ms, int midi, float vel, int role, int who, float sec);
extern void (*en_dbg_chord)(uint32_t ms, const int *v, int pos, int key, float sec);
extern void (*en_dbg_event)(uint32_t ms, int kind, const char *what);
#endif
