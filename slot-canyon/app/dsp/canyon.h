/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * SLOT CANYON: ashtonwallen, 2026 */
/* The instrument: wind through a narrow desert canyon. Six bends, one behind another from the mouth to the deep end,
 * each a hollow in the rock with its own low note: breath noise through a tuned resonance, and a soft round tone that
 * speaks inside it once the air is strong enough.
 *
 *   GUSTS      a gust comes in at the mouth and travels down. Light air sounds only the first bends; a strong one
 *              wakes the deeper ones in turn, so the chord fills out from the top down and empties the same way. In the
 *              midday heat a slow draught rises from the deep end instead. After the strongest gusts the air comes back
 *              up once, softly.
 *   THE LIGHT  a shaft of sun (at night, of the moon) crosses eight places on the walls. Each is a chord written by
 *              hand: a drone, six bends, and two short lines for the small hollows at the mouth, a call and an answer.
 *              The light stays on a place for a gust or more, then moves on, and the chord with it. Bends that change
 *              their note fall silent first; the rest sound on.
 *   THE DAY    cool and sparse in the morning, warm and still at midday, the best wind in the evening, and at night one
 *              low note at a time and an owl far off. 90 minutes long unless set otherwise; the nights go by quicker.
 *              Each night brings a near key.
 *   KEYS       a hollow on the chord tone nearest the key, while it is held.
 *
 * Threads: en_render() runs in the audio interrupt and runs the world too. Everything else posts commands, which
 * the render drains at the start of a block. Float only, no libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 13
#define EN_NB 6                                    /* the bends: 0 the deepest and lowest, 5 nearest the mouth */
#define EN_NC 8                                    /* the places the light falls on: a chord each */

/* parameters: ranges in en_param_info(). The first ten are a preset's own (each keeps them as left); Touch (the keys'
 * level) and the mix are the player's */
enum {
    P_WIND, P_GUSTS, P_LIGHT, P_DAY,              /* the canyon page */
    P_BREATH, P_TONE, P_LINES, P_ROOM,            /* the sound page */
    P_WIDTH, P_SAND,                              /* the setup page */
    P_TOUCH,                                      /* the keys' level (global) */
    P_MCANYON, P_MDEEP, P_MWIND, P_MECHO,         /* the mix page (global): 80 is 0 dB, 0 off */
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

/* ---- the world (saved: the hour, the wind, where the light and the music are) */
#define EN_WORLD_MAGIC 0x31544C53u                 /* "SLT1" */
typedef struct {
    uint32_t magic;                                /* EN_WORLD_MAGIC: a world; anything else: a fresh one */
    uint32_t minutes;                              /* minutes it has played */
    uint32_t rng;
    uint32_t gusts;                                /* gusts so far */
    uint32_t clock;                                /* the canyon's own time of day, seconds 0..86399 */
    uint32_t days;                                 /* nights gone by */
    uint16_t wind;                                 /* the wind 0..1000 */
    int16_t wander;                                /* how far the weather holds it off the hour's, -300..300 */
    uint16_t wx_left;                              /* minutes to the weather's next turn */
    uint16_t sands;                                /* falls of sand so far */
    uint8_t style, place, turn, form;              /* the place the light is on 0..7; gusts on it so far; the pass 0..3 */
    uint8_t key, key_to;                           /* the key (0 home..3), the one the night brings */
    uint8_t rsv[2];
} en_world_t;
typedef char en_world_small[sizeof(en_world_t) <= 64 ? 1 : -1];

/* commands (main loop -> render) */
void en_init(void);
void en_set(int param, int value);
void en_style(int i);                              /* a preset: a fresh world for it (en_world_put after, to restore one) */
void en_world_put(const en_world_t *w);            /* this world (if valid for the preset playing); w must stay as it
                                                      is until the next block has run */
void en_visit(uint32_t seed, int keep_hour);       /* a power-on: another hour, place, pass and key */
void en_play(int on);                              /* playing / resting (what sounds, dies away) */
void en_hold(int on);                              /* the hour held still (the music goes on) */
void en_ff(int minutes);                           /* the world runs on this long, silently (tests) */
void en_hour(int h);                               /* the clock to this hour (tests) */
void en_event(int kind);                           /* an event now: EV_* */
void en_note(int note, int vel);                   /* a key: the hollow nearest the note (vel 0: lifted) */
void en_panic(void);                               /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { EV_NONE, EV_GUST, EV_SAND, EV_OWL };
enum { G_AIR, G_DRAUGHT, G_NIGHT, G_BACK };        /* gusts: down the canyon, the midday draught, the night's one note,
                                                      the air coming back up */
#define EN_NV 10                                   /* voices for the small hollows, the keys and the owl */
#define EN_NG 4                                    /* gusts under way at once */
typedef struct {
    float t, travel, size, rise, hold, fall;       /* seconds in, seconds to the far end, 0..1.2 (0 none), its swell */
    uint8_t kind, mask;                            /* G_*, the bends it may sound */
} en_gust_t;
int en_world_get(en_world_t *w);                   /* a consistent copy of the world playing (0 = copied) */
extern volatile uint8_t en_playing, en_style_i, en_held;
extern volatile float en_wind;                     /* the wind now, 0..1 */
extern en_gust_t en_gusts[EN_NG];
float en_blow(float p);                            /* the air moving at p (0 the mouth .. 1 the deep end), 0..1.3: the
                                                      sound's own curve, for the sand on the screen */
extern volatile float en_b_amp[EN_NB];             /* each bend: how strongly it speaks now, 0..1 */
extern volatile uint8_t en_b_note[EN_NB];          /* its note, MIDI */
extern volatile float en_v_amp[EN_NV], en_v_x[EN_NV];   /* each small hollow's voice: its level 0..1, its side -1..1 */
extern volatile uint8_t en_v_note[EN_NV], en_v_role[EN_NV];
extern volatile float en_light;                    /* the light's place on the walls, 0..8 */
extern volatile uint8_t en_chord_pc, en_chord_q;   /* the chord: its root's pitch class, its kind (en_chord_kind) */
extern volatile uint16_t en_chord_pcs;             /* its pitch classes, bits */
extern volatile float en_sand, en_sand_x;          /* sand running down a wall now 0..1, and which (-1..1) */
extern volatile uint32_t en_owl_ms;                /* the last owl began (en_now_ms; 0 none) */
extern volatile float en_vu_l, en_vu_r;            /* the output, 0..1 */
extern volatile uint32_t en_now_ms;                /* the engine's clock */
extern volatile uint32_t en_quiet_ms;              /* the last time next to nothing was sounding (a quiet moment: saves) */
extern volatile uint32_t en_notes_played;          /* notes sounded since the start (tests) */
extern volatile uint32_t en_chords;                /* chord changes since the start (tests) */
extern volatile uint8_t en_voices;                 /* bends and voices sounding (tests) */

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);         /* a preset's own settings (P_NSTYLE of them) */
const char *en_style_scale(int i);                 /* "major", "Dorian", ... */
int en_style_tonic(int i);                         /* MIDI */
int en_style_rock(int i);                          /* its stone (the screen's palette and shape) */
const char *en_chord_kind(int q, int spoken);      /* "m7" or "minor 7" */
int en_key_off(int key);                           /* a key's distance from home, semitones */
int en_day_minutes(int v);                         /* the Day knob: a day's length, minutes */
float en_night(float hour);                        /* 0 day .. 1 night */
float en_noon(float hour);                         /* 0 .. 1 the still midday */
const char *en_part_word(float hour);              /* "cool morning", ... */
void en_world_fresh(int style, en_world_t *w);     /* a preset's world as it is first found */
int en_world_valid(const en_world_t *w, int style);
uint32_t en_hash(uint32_t base, uint32_t no);

enum { R_BEND, R_LINE, R_KEY, R_OWL };             /* a note's role (the tests' ear) */
#ifdef EN_HOST
/* the tests' ear: every note as it starts, every chord, every gust and event */
extern void (*en_dbg_note)(uint32_t ms, int note, float vel, int role, int which);
extern void (*en_dbg_chord)(uint32_t ms, int root_pc, int q, int bass, uint32_t pcs, int place);
extern void (*en_dbg_event)(uint32_t ms, int kind, const char *what, float v);
typedef struct {
    int root, bass, v[EN_NB], l[2][4], d[2][4];    /* semitones from the tonic (99 none), the line's lengths in beats */
} en_chord_t;
void en_style_chord(int i, int k, en_chord_t *c);
#endif
