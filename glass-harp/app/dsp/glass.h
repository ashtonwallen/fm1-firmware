/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * GLASS HARP: ashtonwallen, 2026 */
/* The instrument: a table of wine glasses by a window, played as music. Each table (preset) has a tuning set a
 * composer would choose (pentatonics, just intonation, slendro, a harmonic series, whole tone: no semitones) and a
 * few curated chord paths in it.
 *
 *   GLASSES    each glass holds some water; its note is a degree of the set, lower the fuller it is. Rain comes
 *              through a leak in the window frame and slowly fills the glasses under it, so their notes fall to the
 *              next degree down; in dry spells the water evaporates and they rise again. The chord drifts over
 *              hours, every note still in the set.
 *   FINGERS    unseen wet fingers circle the rims: long glass-harmonica tones that swell in and beat. They play
 *              passages: a chord path walked twice or three times (common tones held, new glasses entering one by
 *              one), a slow melody on the higher glasses in call and answer, a long home chord, a breath of quiet.
 *              Only the glasses on the table are played, so as they retune the voicings and melodies shift.
 *   DROPS      each leak drips at its own steady rate into a glass, plinking it (the RING part).
 *   SHIMMER    the rubbed glasses' high overtones, twinkling, deep in the room.
 *   RAIN       rain on the window: the ambience, with its own level. The weather wanders over hours; now and then a
 *              squall (the rain rushes, a cascade of drops, the leak moves) or a sunbreak (the shimmer swells).
 *   KEYS       run a finger round the glass nearest the key's note, for as long as the key is held.
 *
 * Threads: en_render() runs in the audio interrupt, and runs the world too. Everything else posts commands, which
 * the render drains at the start of a block. Float only, no libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 12

/* parameters: ranges in en_param_info(). The first ten are a table's own (each table keeps them as left); Touch
 * (the keys' level) and the mix are the player's */
enum {
    P_FINGERS, P_PACE, P_DROPS, P_BEAT,               /* the table page */
    P_ROOM, P_SWELL, P_TONE, P_WIDTH,                 /* the room page */
    P_DRIFT, P_EVENTS,                                /* the setup page */
    P_TOUCH,                                          /* the keys' level (global) */
    P_MGLASS, P_MRING, P_MSHIM, P_MRAIN,              /* the mix page (global): 80 is the designed level, 0 off */
    P_NPARAMS
};
#define P_NSTYLE P_TOUCH                       /* the ones a table keeps */
#define EN_MIX0 80                             /* a mix level of 0 dB */
typedef struct {
    const char *name;
    int16_t lo, hi, def;
} en_param_t;
const en_param_t *en_param_info(int i);
void en_param_text(int i, int v, char *buf);   /* the value as the screen shows it (12 bytes) */
float en_mix_gain(int v);                      /* a mix level as a gain: 0 off, EN_MIX0 1, 100 about +6 dB */

extern const char *const EN_NOTE_NAME[12];

/* ---- the world (saved: the glasses' water, the leaks, the weather) */
#define EN_NGLASS 12
#define EN_NLEAK 3
#define EN_WATER 30000u                        /* a full glass */
#define EN_WORLD_MAGIC 0x31534C47u             /* "GLS1" */
typedef struct {
    uint8_t x, lo, hi, size;                   /* place across the screen (px); its notes: degrees lo (full) .. hi
                                                  (empty); its size (0..15, the bowl) */
    uint16_t water;                            /* 0 .. EN_WATER */
} en_glass_t;
typedef struct {
    uint8_t target, thresh;                    /* the glass it drips into; the rain it needs (/250) */
    uint16_t period;                           /* ms between drops in steady rain */
} en_leak_t;
typedef struct {
    uint32_t magic;                            /* EN_WORLD_MAGIC: a world; anything else: a fresh one */
    uint32_t minutes;                          /* the table's own time */
    uint32_t rng;
    uint16_t rain, rain_to, rain_left;         /* rain 0..1000, where it heads, minutes to a new heading */
    uint16_t squall_left, sun_left;            /* minutes to the next */
    uint16_t squalls, suns;                    /* how many so far */
    uint16_t passages;                         /* passages played */
    uint8_t style, nglass, nleak, rsv;
    en_glass_t g[EN_NGLASS];
    en_leak_t leak[EN_NLEAK];
} en_world_t;
typedef char en_world_small[sizeof(en_world_t) <= 140 ? 1 : -1];

/* commands (main loop -> render) */
void en_init(void);
void en_set(int param, int value);
void en_style(int i);                          /* a table: a fresh world for it (en_world_put after, to restore one) */
void en_world_put(const en_world_t *w);        /* this world (if valid for the table playing); w must stay as it is
                                                  until the next block has run */
void en_play(int on);                          /* playing / resting (what rings, rings on) */
void en_next(void);                            /* the fingers move on: the passage ends now, the next begins */
void en_ff(int minutes);                       /* the world runs on this long, silently (tests) */
void en_event(int kind);                       /* an event now: EV_* (tests) */
void en_note(int note, int vel);               /* a key: a finger round the nearest glass (vel 0: lifted) */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { EV_NONE, EV_SQUALL, EV_SUN, EV_LEAK };
int en_world_get(en_world_t *w);               /* a consistent copy of the world playing (0 = copied) */
extern volatile uint8_t en_playing, en_style_i;
extern volatile float en_rain;                 /* the rain now, 0..1 */
extern volatile float en_squall, en_sun;       /* a squall's, a sunbreak's strength now, 0..1 */
extern volatile float en_rub[EN_NGLASS];       /* each glass's rubbed tone now, 0..1 */
extern volatile int16_t en_cents[EN_NGLASS];   /* each glass's note sounding: cents above the table's tonic */
extern volatile uint8_t en_chord_pc;           /* the chord's root as a pitch class */
extern volatile uint8_t en_chord_q;            /* its quality: 0 major, 1 minor, 2 sus, 3 other */
extern volatile uint8_t en_section;            /* SEC_*: where the passage is */
extern volatile uint8_t en_mel_glass;          /* the glass the melody is on (255: none) */
extern volatile uint32_t en_leak_next[EN_NLEAK];   /* each leak's next drop landing (en_now_ms; 0 not dripping) */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock */
extern volatile uint32_t en_last_note_ms;      /* the last note begun (a quiet moment: the UI saves then) */
extern volatile uint32_t en_notes_played;      /* notes begun since the start (tests) */
extern volatile uint32_t en_retunes;           /* glasses retuned since the start (tests) */
extern volatile uint8_t en_voices;             /* voices sounding (tests) */
enum { SEC_GAP, SEC_INTRO, SEC_A, SEC_B, SEC_END };
#define EN_FALL_MS 420u                        /* a drop's fall, frame to glass */

/* the plink log, for the screen: each drop landing, when, in which glass. A ring: en_log_w counts them ever logged;
 * entry i is EN_LOG[i % EN_NLOG] */
#define EN_NLOG 32
typedef struct {
    uint32_t on;                               /* ms (en_now_ms) */
    uint8_t glass, vel;                        /* the glass (255: none); 0..127 */
    int8_t pc;                                 /* its pitch class */
    uint8_t rsv;
} en_logn_t;
extern volatile en_logn_t EN_LOG[EN_NLOG];
extern volatile uint32_t en_log_w;

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a table's own settings (P_NSTYLE of them) */
const char *en_style_scale(int i);             /* "major pentatonic", "slendro", ... */
int en_style_tonic(int i);                     /* the set's degree 0, MIDI */
int en_style_nset(int i);                      /* notes an octave in its set */
int en_style_sky(int i);                       /* its window's light (the screen's palette) */
int en_deg_cents(int style, int deg);          /* a degree's pitch: cents above MIDI 0 */
int en_cents_pc(int cents);                    /* the nearest pitch class */
int en_glass_deg(const en_glass_t *g);         /* a glass's degree now, from its water */
void en_world_fresh(int style, en_world_t *w); /* a table as it is first set */
int en_world_valid(const en_world_t *w, int style);
uint32_t en_hash(uint32_t base, uint32_t no);

enum { R_CHORD, R_BASS, R_MEL, R_DROP, R_CASCADE, R_KEY };   /* a note's role (the tests' ear) */
#ifdef EN_HOST
/* the tests' ear: every note as it begins (ms, cents above MIDI 0, level 0..1, R_*, the glass), every chord (its
 * tones, cents above the table's tonic mod 1200, root first) and every world event */
extern void (*en_dbg_note)(uint32_t ms, int cents, float vel, int role, int glass);
extern void (*en_dbg_chord)(uint32_t ms, const int16_t *tones, int section);
extern void (*en_dbg_event)(uint32_t ms, int kind, const char *what);
#endif
