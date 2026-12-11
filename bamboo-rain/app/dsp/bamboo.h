/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * BAMBOO RAIN: ashtonwallen, 2026 */
/* The place: a Japanese garden in steady rain, and the music that grows out of it. Each garden (preset) has its own
 * pentatonic tuning (yo, min'yo, major, just, suspended: no semitones), a slow curated chord path in it, a melody
 * instrument and its own weather and light.
 *
 *   RAIN       rain on the bamboo leaves (a patter of tiny ticks), on the stepping stones, plips on the pond, a soft
 *              wash. Showers come and go over tens of minutes; in the lulls it nearly stops.
 *   WATER      the shishi-odoshi: a bamboo spout fed by a pipe fills, tips, pours and knocks back on its stone (the
 *              knock tuned to the garden's key, the interval set by the rain); drips from the eaves falling into a
 *              buried jar (suikinkutsu) as soft tuned notes, each drip spot on its own slow beat, so they phase; a
 *              carp turning in the pond now and then.
 *   BELLS      a temple bell far away now and then, and a quiet melody: koto, a breathy bamboo flute or small bowl
 *              bells, a phrase now and then in call and answer over the chord, never busy.
 *   GARDEN     a bush warbler between showers (its long note tuned to the chord), tree frogs in the wet, the wind in
 *              the bamboo and its stalks knocking together in a gust.
 *   KEYS       pluck the garden's instrument on the scale note nearest the key.
 *
 * Every pitch is a note of the garden's set. The chord moves slowly along its path; drips, the melody's strong notes,
 * the warbler and the bell follow it.
 *
 * Threads: en_render() runs in the audio interrupt, and runs the world too. Everything else posts commands, which
 * the render drains at the start of a block. Float only, no libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 12

/* parameters: ranges in en_param_info(). The first ten are a garden's own (each keeps them as left); Touch (the
 * keys' level) and the mix are the player's */
enum {
    P_SHOWERS, P_SPOUT, P_DRIPS, P_MELODY,            /* the garden page */
    P_ROOM, P_TONE, P_WIDTH, P_BREEZE,                /* the space page */
    P_DRIFT, P_EVENTS,                                /* the setup page */
    P_TOUCH,                                          /* the keys' level (global) */
    P_MRAIN, P_MWATER, P_MBELLS, P_MGARDEN,           /* the mix page (global): 80 is 0 dB, 0 off */
    P_NPARAMS
};
#define P_NSTYLE P_TOUCH                       /* the ones a garden keeps */
#define EN_MIX0 80                             /* a mix level of 0 dB */
typedef struct {
    const char *name;
    int16_t lo, hi, def;
} en_param_t;
const en_param_t *en_param_info(int i);
void en_param_text(int i, int v, char *buf);   /* the value as the screen shows it (12 bytes) */
float en_mix_gain(int v);                      /* a mix level as a gain: 0 off, EN_MIX0 1, 100 about +6 dB */

extern const char *const EN_NOTE_NAME[12];

/* ---- the world (saved: the weather, the chord, the drips, the spout) */
#define EN_NDRIP 4
#define EN_WORLD_MAGIC 0x31424D42u             /* "BMB1" */
typedef struct {
    uint16_t period;                           /* ms between drops with the eaves fully wet */
    uint8_t tone, oct;                         /* which chord tone (0..2), an octave up or not */
} en_drip_t;
typedef struct {
    uint32_t magic;                            /* EN_WORLD_MAGIC: a world; anything else: a fresh one */
    uint32_t minutes;                          /* the garden's own time */
    uint32_t rng;
    uint32_t knocks;                           /* the spout's knocks so far */
    uint16_t rain, rain_to, rain_left;         /* rain 0..1000, where it heads, minutes to a new heading */
    uint16_t wet;                              /* the eaves and leaves, 0..1000 (they dry slowly) */
    uint16_t shower_left, lull_left, bell_left;   /* to the next (minutes x16) */
    uint16_t showers, lulls, bells;            /* how many so far */
    uint16_t phrases;                          /* melody phrases played */
    uint16_t fill;                             /* the spout's water, 0..1000 */
    uint8_t style, chord, path, rsv;           /* the chord on its path (and which path) */
    en_drip_t drip[EN_NDRIP];
} en_world_t;
typedef char en_world_small[sizeof(en_world_t) <= 140 ? 1 : -1];

/* commands (main loop -> render) */
void en_init(void);
void en_set(int param, int value);
void en_style(int i);                          /* a garden: a fresh world for it (en_world_put after, to restore one) */
void en_world_put(const en_world_t *w);        /* this world (if valid for the garden playing); w must stay as it is
                                                  until the next block has run */
void en_play(int on);                          /* playing / resting (what rings, rings on) */
void en_next(void);                            /* a melody phrase now */
void en_ff(int minutes);                       /* the world runs on this long, silently (tests) */
void en_event(int kind);                       /* an event now: EV_* (tests) */
void en_note(int note, int vel);               /* a key: the instrument plucked (vel 0: lifted) */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { EV_NONE, EV_SHOWER, EV_LULL, EV_BELL, EV_BIRD, EV_FROGS, EV_KNOCK };
enum { INST_KOTO, INST_FLUTE, INST_RIN };
int en_world_get(en_world_t *w);               /* a consistent copy of the world playing (0 = copied) */
extern volatile uint8_t en_playing, en_style_i;
extern volatile float en_rain;                 /* the rain now, 0..1 */
extern volatile float en_wet;                  /* the eaves' wetness, 0..1 (drips) */
extern volatile float en_shower, en_lull;      /* a shower's, a lull's strength now, 0..1 */
extern volatile float en_gust;                 /* the wind now, 0..1 */
extern volatile float en_fill;                 /* the spout's water, 0..1 */
extern volatile float en_tip;                  /* the spout tipped: 0 resting .. 1 pouring */
extern volatile float en_bell;                 /* the temple bell ringing, 0..1 */
extern volatile float en_bird, en_frog;        /* the warbler singing, the frogs calling, 0..1 */
extern volatile uint8_t en_chord_pc;           /* the chord's root as a pitch class */
extern volatile uint8_t en_chord_q;            /* its quality: 0 major, 1 minor, 2 sus/open */
extern volatile uint16_t en_chord_pcs;         /* its tones' pitch classes, a bit each */
extern volatile uint8_t en_section;            /* SEC_*: a melody phrase playing or not */
extern volatile uint8_t en_inst;               /* the instrument of the phrase (INST_*) */
extern volatile uint32_t en_drip_next[EN_NDRIP];   /* each drip spot's next drop landing (en_now_ms; 0 none) */
extern volatile uint32_t en_knock_next;        /* the spout's next knock (en_now_ms; 0 not soon) */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock */
extern volatile uint32_t en_last_note_ms;      /* the last melody note, bell or knock (a quiet moment: saves) */
extern volatile uint32_t en_notes_played;      /* tuned notes begun since the start (tests) */
extern volatile uint8_t en_voices;             /* voices sounding (tests) */
enum { SEC_GAP, SEC_PHRASE };
#define EN_FALL_MS 380u                        /* a drip's fall, eave to basin */

/* the note log, for the screen: each tuned sound as it begins. A ring: en_log_w counts them ever logged; entry i is
 * EN_LOG[i % EN_NLOG] */
#define EN_NLOG 32
enum { L_DRIP, L_MEL, L_BELL, L_KNOCK, L_CLACK, L_PLOP, L_KEY };
typedef struct {
    uint32_t on;                               /* ms (en_now_ms) */
    uint8_t kind, spot, vel;                   /* L_*; the drip spot (or 0); 0..127 */
    int8_t pc;                                 /* its pitch class */
} en_logn_t;
extern volatile en_logn_t EN_LOG[EN_NLOG];
extern volatile uint32_t en_log_w;

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a garden's own settings (P_NSTYLE of them) */
const char *en_style_scale(int i);             /* "yo", "min'yo", ... */
const char *en_style_when(int i);              /* "afternoon", "evening", ... */
int en_style_tonic(int i);                     /* the set's degree 0, MIDI */
int en_style_inst(int i);                      /* its melody instrument (INST_*) */
int en_style_sky(int i);                       /* its light (the screen's palette) */
int en_style_lamp(int i);                      /* its stone lantern lit */
int en_deg_cents(int style, int deg);          /* a degree's pitch: cents above MIDI 0 */
int en_in_set(int style, int cents);           /* a pitch of the garden's set (within 3 cents, any octave) */
int en_cents_pc(int cents);                    /* the nearest pitch class */
void en_world_fresh(int style, en_world_t *w); /* a garden as it is first found */
int en_world_valid(const en_world_t *w, int style);
uint32_t en_hash(uint32_t base, uint32_t no);

enum { R_DRIP, R_MEL, R_STRONG, R_BELL, R_KNOCK, R_BIRD, R_FROG, R_CLACK, R_KEY, R_GRACE };   /* a note's role */
#ifdef EN_HOST
/* the tests' ear: every tuned note as it begins (ms, cents above MIDI 0, level 0..1, R_*), every chord (its tones,
 * cents above the garden's tonic mod 1200, root first) and every world event */
extern void (*en_dbg_note)(uint32_t ms, int cents, float vel, int role);
extern void (*en_dbg_chord)(uint32_t ms, const int16_t *tones);
extern void (*en_dbg_event)(uint32_t ms, int kind, const char *what);
#endif
