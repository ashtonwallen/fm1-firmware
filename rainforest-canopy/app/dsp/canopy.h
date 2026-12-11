/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * RAINFOREST CANOPY: ashtonwallen, 2026 */
/* The place: a rainforest under heavy tropical showers, played as music. Each preset is a place, a time of day and a
 * climate, with a pentatonic (or slendro) set a composer would choose; every tuned sound comes from it, and the pad's
 * chords are voiced from it too, so every note fits every chord.
 *
 *   RAIN     showers come in waves on huge leaves: a dense wash of filtered noise carrying the energy, and hundreds of
 *            quiet drops a second on top (each a soft noise burst through a short leaf resonance), a few bigger ones.
 *            The weather runs in cycles: first drops, the downpour (waves sweeping across), easing, then steaming quiet.
 *   FROGS    tree frogs on a shared pulse, each with its own tuned call (peep, co-KEE, trill, tok, a low chuck) and its
 *            own rhythm, interlocking like a gamelan; patterns of different lengths phase against each other. They call
 *            in bouts, and how many call follows how wet the forest is.
 *   DRIPS    after the rain the canopy drips: each leaf has a tuned note (soft marimba) and its own slow period, so the
 *            drips make phasing figures that thin out as the leaves dry; now and then water runs down a stack of leaves.
 *            Under it a warm low pad whose chord moves very slowly.
 *   FOREST   distant birds (tuned whistles, answered), insects (cicadas swelling by day, crickets at night), a river
 *            below, a far howler now and then.
 *   KEYS     a drip on the set's note nearest the key.
 *
 * Threads: en_render() runs in the audio interrupt, and runs the world too. Everything else posts commands, which
 * the render drains at the start of a block. Float only, no libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 13
#define EN_NSET 5                              /* notes an octave in every set */

/* parameters: ranges in en_param_info(). The first ten are a preset's own (each keeps them as left); Touch (the keys'
 * level) and the mix are the player's */
enum {
    P_SHOWERS, P_CHORUS, P_LEAVES, P_PULSE,           /* the canopy page */
    P_ROOM, P_TONE, P_WIDTH, P_PAD,                   /* the air page */
    P_DRIFT, P_CALLS,                                 /* the setup page */
    P_TOUCH,                                          /* the keys' level (global) */
    P_MRAIN, P_MFROG, P_MDRIP, P_MFOREST,             /* the mix page (global): 80 is the designed level, 0 off */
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

/* ---- the world (saved: the weather, how wet the leaves are, the river, the chord, the leaves' notes) */
#define EN_NLEAF 8
#define EN_NFROG 6
#define EN_WORLD_MAGIC 0x31464E52u             /* "RNF1" */
enum { PH_STEAM, PH_GATHER, PH_POUR, PH_EASE };  /* the weather's phases: steaming quiet, first drops, the downpour,
                                                    easing */
typedef struct {
    uint32_t magic;                            /* EN_WORLD_MAGIC: a world; anything else: a fresh one */
    uint32_t minutes;                          /* the preset's own time */
    uint32_t rng;
    uint16_t rain, wet, river;                 /* 0..1000: the rain (smoothed), the leaves' wetness, the river */
    uint16_t ph_left, ph_len;                  /* minutes left in the phase, its length */
    uint16_t showers, howls;                   /* how many so far */
    uint8_t style, phase, chord, pour;         /* the phase (PH_*), the pad's chord, this shower's strength (%) */
    uint8_t leaf[EN_NLEAF];                    /* each leaf's note: a degree of the set */
} en_world_t;
typedef char en_world_small[sizeof(en_world_t) <= 60 ? 1 : -1];

/* commands (main loop -> render) */
void en_init(void);
void en_set(int param, int value);
void en_style(int i);                          /* a preset: a fresh world for it (en_world_put after, to restore one) */
void en_world_put(const en_world_t *w);        /* this world (if valid for the preset playing); w must stay as it is
                                                  until the next block has run */
void en_play(int on);                          /* playing / resting (what rings, rings on) */
void en_next(void);                            /* the weather moves on to its next phase */
void en_ff(int minutes);                       /* the world runs on this long, silently (tests) */
void en_event(int kind);                       /* an event now: EV_* (tests) */
void en_note(int note, int vel);               /* a key: a drip on the nearest note of the set (vel 0: nothing) */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { EV_NONE, EV_SHOWER, EV_CLEAR, EV_HOWL, EV_BIRD };
int en_world_get(en_world_t *w);               /* a consistent copy of the world playing (0 = copied) */
extern volatile uint8_t en_playing, en_style_i;
extern volatile uint8_t en_phase;              /* PH_* */
extern volatile float en_rain;                 /* the rain falling now, 0..1 (with its waves) */
extern volatile float en_wet;                  /* the leaves' wetness, 0..1 */
extern volatile float en_sheet;                /* where the rain's sheets sweep, -1 (left) .. 1 (right) */
extern volatile float en_howl, en_bird, en_cicada;   /* a far call, a bird, the cicadas now, 0..1 */
extern volatile float en_frog_glow[EN_NFROG];  /* each frog's call now, 0..1 */
extern volatile int8_t en_frog_pc[EN_NFROG];   /* its note's pitch class */
extern volatile uint8_t en_frogs_on;           /* the frogs about (bit a frog) */
extern volatile uint8_t en_chord_pc;           /* the pad chord's root as a pitch class */
extern volatile uint8_t en_chord_q;            /* its quality: 0 major, 1 minor, 2 open (no third) */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock */
extern volatile uint32_t en_last_note_ms;      /* the last tuned note begun (a quiet moment: the UI saves then) */
extern volatile uint32_t en_notes_played;      /* tuned notes begun since the start (tests) */
extern volatile uint32_t en_calls;             /* frog calls since the start (tests) */
extern volatile uint32_t en_drops;             /* raindrops since the start (tests) */
extern volatile uint8_t en_voices;             /* voices sounding (tests) */

/* the drip log, for the screen: each drip, when, from which leaf. A ring: en_log_w counts them ever logged; entry i is
 * EN_LOG[i % EN_NLOG] */
#define EN_NLOG 32
typedef struct {
    uint32_t on;                               /* ms (en_now_ms) */
    uint8_t leaf, vel;                         /* the leaf (255: a key); 0..127 */
    int8_t pc;                                 /* its pitch class */
    uint8_t rsv;
} en_logn_t;
extern volatile en_logn_t EN_LOG[EN_NLOG];
extern volatile uint32_t en_log_w;

/* the pure parts, for the screen and the tests */
enum { TOD_MORNING, TOD_MIDDAY, TOD_AFTERNOON, TOD_EVENING, TOD_NIGHT, TOD_PREDAWN };
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a preset's own settings (P_NSTYLE of them) */
const char *en_style_scale(int i);             /* "major pentatonic", "slendro", ... */
int en_style_tonic(int i);                     /* the set's degree 0, MIDI */
int en_style_tod(int i);                       /* its time of day: TOD_* */
const char *en_tod_name(int tod);
const char *en_phase_name(int ph);
int en_deg_cents(int style, int deg);          /* a degree's pitch: cents above MIDI 0 */
int en_cents_pc(int cents);                    /* the nearest pitch class */
int en_chord_tones(int style, int chord, int16_t *cents);   /* a chord of the preset's path: its tones (cents above
                                                  MIDI 0, the bass first); how many */
void en_world_fresh(int style, en_world_t *w); /* a preset as it is first found */
int en_world_valid(const en_world_t *w, int style);
uint32_t en_hash(uint32_t base, uint32_t no);

enum { R_PAD, R_DRIP, R_RUN, R_FROG, R_CRICKET, R_BIRD, R_KEY };   /* a note's role (the tests' ear) */
#ifdef EN_HOST
/* the tests' ear: every tuned note as it begins (ms, cents above MIDI 0, level 0..1, R_*, which leaf/frog/voice),
 * every pad chord (its tones, cents above MIDI 0, the bass first) and every world event */
extern void (*en_dbg_note)(uint32_t ms, int cents, float vel, int role, int idx);
extern void (*en_dbg_chord)(uint32_t ms, const int16_t *tones, int n);
extern void (*en_dbg_event)(uint32_t ms, int kind, const char *what);
#endif
