/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * PINE SNOW: ashtonwallen, 2026 */
/* The place: a pine forest in falling snow, played as music. Each preset is a place, a weather and a time of day,
 * with its own key, a few curated chord paths (voiced by hand, voice-led) and a pentatonic set that the bells and
 * the low melody take their notes from.
 *
 *   PAD        a slow, glassy pad that drifts in for a passage (a chord path walked twice, ending on its first chord)
 *              and out again for a breath of forest; common tones held, the other voices crossfading.
 *   SONG       now and then, in a passage's second round, a slow low melody on a bowed or breathy voice: a call over
 *              two chords and an answer over two, chord tones on the chord changes, ending on a chord tone.
 *   FLAKES     very sparse high bell or glass tones, like falling flakes: from the set, never a minor ninth over a
 *              tone of the chord, mostly chord tones; more of them as the snow thickens, a few at once when a gust
 *              shakes a branch.
 *   FOREST     wind in the needles (gusts and lulls), a creek muffled under ice, a distant owl (dusk and dark) or
 *              raven (day), the creak of cold trees, now and then a deer's footsteps.
 *   SNOW       the hush of falling snow, and snow sliding off branches in soft whumps (the branches load up as it
 *              snows; gusts shake it down).
 *   WEATHER    the snowfall wanders over tens of minutes; flurries and clearings come and go. The light swings slowly
 *              around the preset's time of day; dusk and night darken and quieten everything.
 *   KEYS       a bell at the nearest note of the set.
 *
 * Threads: en_render() runs in the audio interrupt, and runs the world too. Everything else posts commands, which
 * the render drains at the start of a block. Float only, no libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 12

/* parameters: ranges in en_param_info(). The first ten are a preset's own (each keeps them as left); Touch (the
 * keys' level) and the mix are the player's */
enum {
    P_BELLS, P_SONG, P_PACE, P_GLOW,                  /* the pines page */
    P_ROOM, P_SWELL, P_WIND, P_WIDTH,                 /* the air page */
    P_WEATHER, P_EVENTS,                              /* the setup page */
    P_TOUCH,                                          /* the keys' level (global) */
    P_MPAD, P_MFLAKE, P_MFOREST, P_MSNOW,             /* the mix page (global): 80 is the designed level, 0 off */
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

/* ---- the world (saved: the weather, the snow on the branches, the light's swing) */
#define EN_WORLD_MAGIC 0x31534E50u             /* "PNS1" */
typedef struct {
    uint32_t magic;                            /* EN_WORLD_MAGIC: a world; anything else: a fresh one */
    uint32_t minutes;                          /* the preset's own time */
    uint32_t rng;
    uint16_t snow, snow_to, snow_left;         /* snowfall 0..1000, where it heads, minutes to a new heading */
    uint16_t load;                             /* snow on the branches, 0..1000 */
    uint16_t flurry_left, clear_left;          /* sixteenths of a minute to the next */
    uint16_t flurries, clears, slides, passages, calls;
    uint16_t phase;                            /* the light's swing round the preset's hour (65536 a cycle) */
    uint8_t style, rsv[3];
} en_world_t;
typedef char en_world_small[sizeof(en_world_t) <= 64 ? 1 : -1];

/* commands (main loop -> render) */
void en_init(void);
void en_set(int param, int value);
void en_style(int i);                          /* a preset: a fresh world for it (en_world_put after, to restore one) */
void en_world_put(const en_world_t *w);        /* this world (if valid for the preset playing); w must stay as it is
                                                  until the next block has run */
void en_play(int on);                          /* playing / resting (what rings, rings on) */
void en_next(void);                            /* the music moves on: the passage ends now, the next begins */
void en_ff(int minutes);                       /* the world runs on this long, silently (tests) */
void en_event(int kind);                       /* an event now: EV_* (tests) */
void en_note(int note, int vel);               /* a key: a bell at the nearest note of the set (vel 0: lifted) */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { EV_NONE, EV_FLURRY, EV_CLEAR, EV_OWL, EV_RAVEN, EV_DEER, EV_SLIDE, EV_CREAK };
int en_world_get(en_world_t *w);               /* a consistent copy of the world playing (0 = copied) */
extern volatile uint8_t en_playing, en_style_i;
extern volatile float en_snow;                 /* the snowfall now, 0..1 */
extern volatile float en_gust;                 /* the wind now, 0..1 */
extern volatile float en_light;                /* daylight, 0 (dark) .. 1 */
extern volatile float en_flurry, en_clear;     /* a flurry's, a clearing's strength now, 0..1 */
extern volatile uint16_t en_tod;               /* the time of day, minutes 0..1439 */
extern volatile float en_pad;                  /* the pad's level now, 0..1 */
extern volatile float en_mel;                  /* the low melody's level now, 0..1 */
extern volatile uint8_t en_mel_note;           /* its note (MIDI) */
extern volatile uint8_t en_chord_pc;           /* the chord's root as a pitch class */
extern volatile uint8_t en_chord_q;            /* its quality: 0 major, 1 minor, 2 sus, 3 other */
extern volatile uint8_t en_section;            /* SEC_*: where the passage is */
extern volatile uint32_t en_owl_ms, en_raven_ms, en_creak_ms;   /* each one's last call began (en_now_ms; 0 none) */
extern volatile uint32_t en_deer_ms;           /* a deer's walk began (0 none) */
extern volatile uint32_t en_deer_len;          /* its length, ms */
extern volatile int8_t en_deer_dir;            /* which way it walks: 1 left to right, -1 back */
extern volatile uint32_t en_slide_ms;          /* the last slide began */
extern volatile uint8_t en_slide_x;            /* where (0..255 across) */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock */
extern volatile uint32_t en_last_note_ms;      /* the last note begun (a quiet moment: the UI saves then) */
extern volatile uint32_t en_notes_played;      /* notes begun since the start (tests) */
extern volatile uint8_t en_voices;             /* voices sounding (tests) */
enum { SEC_GAP, SEC_INTRO, SEC_A, SEC_B, SEC_END };

/* the bell log, for the screen: each flake's bell, when, which note. A ring: en_log_w counts them ever logged;
 * entry i is EN_LOG[i % EN_NLOG] */
#define EN_NLOG 16
typedef struct {
    uint32_t on;                               /* ms (en_now_ms) */
    uint8_t note, vel;                         /* MIDI; 0..127 */
    uint8_t rsv[2];
} en_logn_t;
extern volatile en_logn_t EN_LOG[EN_NLOG];
extern volatile uint32_t en_log_w;

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a preset's own settings (P_NSTYLE of them) */
const char *en_style_scale(int i);             /* "D major", "E Dorian", ... */
int en_style_tonic(int i);                     /* the key's root, MIDI */
uint16_t en_style_mode(int i);                 /* its mode's pitch classes, a bit each */
uint16_t en_style_set(int i);                  /* the bells' and the melody's set */
int en_style_creek(int i);                     /* how much creek, % (0: none; the screen draws one) */
int en_style_npath(int i);                     /* chord paths (2) */
const uint8_t *en_style_chord(int i, int path, int k);   /* a chord: four MIDI notes, low to high (k 0..3) */
int en_tod_at(int style, uint16_t phase);      /* the time of day for a swing phase, minutes */
float en_light_at(int tod);                    /* daylight at that time, 0..1 */
void en_world_fresh(int style, en_world_t *w); /* a preset's world as it is first found */
int en_world_valid(const en_world_t *w, int style);
uint32_t en_hash(uint32_t base, uint32_t no);

enum { R_PAD, R_MEL, R_BELL, R_KEY, R_OWL };   /* a note's role (the tests' ear) */
#ifdef EN_HOST
/* the tests' ear: every note as it begins (ms, MIDI, level 0..1, R_*), every chord (its four notes, the section)
 * and every world event */
extern void (*en_dbg_note)(uint32_t ms, int note, float vel, int role);
extern void (*en_dbg_chord)(uint32_t ms, const uint8_t *notes, int section);
extern void (*en_dbg_event)(uint32_t ms, int kind, const char *what);
#endif
