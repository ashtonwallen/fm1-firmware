/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * WIND ORGAN: ashtonwallen, 2026 */
/* The instrument: a sea organ. A row of tuned pipes is set into stone steps at the water's edge; the waves push air
 * through them and the wind blows across their mouths. Each preset has a tuning set a composer would choose (a
 * pentatonic, just or harmonic set: no semitones in it) and two curated chord paths in it, one for calm water and
 * one for a big swell.
 *
 *   WAVES      the swell comes in every 7-15 s, in sets: a few small waves, then three bigger ones. Each wave's
 *              surge runs along the steps and sends a long, breathy exhalation through several pipes, one after
 *              another (a soft swell in, a sigh away). Calm water sounds one or two pipes; a big swell sounds full
 *              chords with the deep pipe under them. The top pipe of each wave walks through the chord, so the waves
 *              sing a slow line of their own.
 *   CHORDS     the pipes are tuned to the chord; the chord moves on once a set (about a minute), along the path the
 *              sea state picks. The tide moves the harmony to a near key at high water and home again at low.
 *   WIND       across the small pipes' mouths: in the lulls between waves a soft whistle plays short call and answer
 *              phrases from the set, more often as it blows.
 *   WEATHER    the sea state and the wind wander over tens of minutes: flat calms, building swells, now and then a
 *              blow. Waves wash up the stone and suck back through the slots, gulls call far off.
 *   KEYS       blow the pipe nearest the key's note, while the key is held.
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
    P_SWELL, P_BREEZE, P_PACE, P_WEATHER,         /* the sea page */
    P_BREATH, P_TONE, P_REACH, P_ROOM,            /* the pipes page */
    P_WIDTH, P_GULLS,                             /* the setup page */
    P_TOUCH,                                      /* the keys' level (global) */
    P_MPIPES, P_MWAVES, P_MWIND, P_MAIR,          /* the mix page (global): 80 is 0 dB, 0 off */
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

/* ---- the world (saved: the weather, the tide, where the harmony is) */
#define EN_WORLD_MAGIC 0x31475257u                 /* "WRG1" */
#define EN_TIDE_MIN 745u                           /* a tide: high water to high water, minutes */
typedef struct {
    uint32_t magic;                                /* EN_WORLD_MAGIC: a world; anything else: a fresh one */
    uint32_t minutes;                              /* the preset's own time */
    uint32_t rng;
    uint32_t waves;                                /* waves so far */
    uint16_t sea, sea_to;                          /* the sea state 0..1000, where it heads */
    uint16_t wind, wind_to;                        /* the wind 0..1000, where it heads */
    uint16_t wx_left;                              /* minutes to the weather's next turn */
    uint16_t tide;                                 /* minutes into the tide (0 high water) */
    uint16_t blows, calms;                         /* how many so far */
    uint8_t style, chord, path, key;               /* the chord (its place in the path), the path, the key (0 home) */
    uint8_t blow_left, calm_left;                  /* minutes left of a blow, a flat calm (0 none) */
    uint8_t rsv[2];
} en_world_t;
typedef char en_world_small[sizeof(en_world_t) <= 64 ? 1 : -1];

/* commands (main loop -> render) */
void en_init(void);
void en_set(int param, int value);
void en_style(int i);                              /* a preset: a fresh world for it (en_world_put after, to restore one) */
void en_world_put(const en_world_t *w);            /* this world (if valid for the preset playing); w must stay as it
                                                      is until the next block has run */
void en_play(int on);                              /* playing / resting (what sounds, sighs away) */
void en_set_in(void);                              /* a big set rolls in now */
void en_ff(int minutes);                           /* the world runs on this long, silently (tests) */
void en_event(int kind);                           /* an event now: EV_* (tests) */
void en_note(int note, int vel);                   /* a key: blow the nearest pipe (vel 0: lifted) */
void en_panic(void);                               /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { EV_NONE, EV_BLOW, EV_CALM, EV_SET, EV_GULL };
#define EN_NMOUTH 10                               /* the pipes the waves blow, low (left) to high */
#define EN_NWHIS 7                                 /* the small pipes the wind blows */
int en_world_get(en_world_t *w);                   /* a consistent copy of the world playing (0 = copied) */
extern volatile uint8_t en_playing, en_style_i;
extern volatile float en_sea, en_wind, en_tide;    /* now, 0..1 (en_tide: 1 high water) */
extern volatile float en_gust;                     /* a gust now, 0..1 */
extern volatile float en_wave_ph;                  /* where the wave is: 0 it rises .. 0.35 its crest on the steps .. 1 */
extern volatile float en_wave_size;                /* this wave's size, 0..1.3 */
extern volatile float en_wave_T;                   /* its period, s */
extern volatile int8_t en_wave_dir;                /* the way it runs along the steps: 1 left to right, -1 back */
extern volatile uint8_t en_set_i, en_set_n;        /* the wave's place in its set, the set's length */
extern volatile float en_mouth_amp[EN_NMOUTH];     /* each pipe's breath now, 0..1 */
extern volatile int16_t en_mouth_cents[EN_NMOUTH]; /* each pipe's note: cents above the preset's tonic */
extern volatile float en_whis_amp[EN_NWHIS];       /* each small pipe's whistle now, 0..1 */
extern volatile int16_t en_whis_cents[EN_NWHIS];
extern volatile uint8_t en_chord_pc;               /* the chord's root as a pitch class */
extern volatile uint8_t en_chord_q;                /* its quality: 0 major, 1 minor, 2 sus, 3 other */
extern volatile uint8_t en_key;                    /* 0 home, 1 the near key */
extern volatile uint32_t en_gull_ms;               /* the last gull's call began (en_now_ms; 0 none) */
extern volatile float en_gull_x;                   /* where it was, -1 (left) .. 1 */
extern volatile float en_vu_l, en_vu_r;            /* the output, 0..1 */
extern volatile uint32_t en_now_ms;                /* the engine's clock */
extern volatile uint32_t en_quiet_ms;              /* the last time nothing was sounding (a quiet moment: saves) */
extern volatile uint32_t en_notes_played;          /* breaths begun since the start (tests) */
extern volatile uint32_t en_chords;                /* chord changes since the start (tests) */
extern volatile uint8_t en_voices;                 /* voices sounding (tests) */

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);         /* a preset's own settings (P_NSTYLE of them) */
const char *en_style_scale(int i);                 /* "major pentatonic", "just", ... */
int en_style_tonic(int i);                         /* the set's degree 0, MIDI */
int en_style_nset(int i);                          /* notes an octave in its set */
int en_style_set(int i, int k);                    /* the set's degree k: cents above the tonic (0..1199) */
int en_style_sky(int i);                           /* its light (the screen's palette) */
int en_cents_pc(int cents);                        /* the nearest pitch class of cents above MIDI 0 */
const char *en_sea_word(float sea);                /* "calm", "slight", "moderate", "rough", "very rough" */
void en_world_fresh(int style, en_world_t *w);     /* a preset's world as it is first found */
int en_world_valid(const en_world_t *w, int style);
uint32_t en_hash(uint32_t base, uint32_t no);

enum { R_PIPE, R_BASS, R_MEL, R_KEY };             /* a breath's role (the tests' ear) */
#ifdef EN_HOST
/* the tests' ear: every breath as it begins (ms, cents above MIDI 0, level 0..1, R_*, the pipe), every chord (its
 * tones, cents above the tonic mod 1200, root first; n of them; the key's offset), every wave and world event */
extern void (*en_dbg_note)(uint32_t ms, int cents, float vel, int role, int pipe);
extern void (*en_dbg_chord)(uint32_t ms, const int16_t *tones, int n, int key_cents);
extern void (*en_dbg_event)(uint32_t ms, int kind, const char *what);
#endif
