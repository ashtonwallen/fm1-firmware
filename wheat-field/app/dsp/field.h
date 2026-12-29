/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * WHEAT FIELD: ashtonwallen, 2026 */
/* The instrument: wind over a wide field of wheat. A gust is a front: it enters on one side and travels across, and
 * the stalks it bends sound as it reaches them, so a chord sweeps over the stereo field and opens and closes like a
 * breath. The screen bends the wheat with the same curve (en_bend) the sound uses.
 *
 *   GUSTS      each carries a chord written out by hand: up to five tones, and a two- or three-note line on top. Light
 *              air touches the line alone; a strong gust rolls the whole chord with a low swell under it. A chord
 *              takes two gusts, a call and an answer, then moves on by small steps. Never the old and the new rubbing.
 *   FORM       two paths of four chords a preset: A, A again with the calls left open, B, A; then a longer breath.
 *              The next form dwells on B; every third turns the lines round.
 *              The wind may turn at a new pass (the sweep runs the other way). Each night brings a near key.
 *   THE DAY    still morning, breezy afternoon, gold evening, starry night, 90 minutes long unless set otherwise. The
 *              hour moves the wind, the brightness, the birds and the crickets. A thunderhead rolls far off.
 *   KEYS       a stand of stalks on the chord tone nearest the key, while it is held.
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
    P_WIND, P_GUSTS, P_SWEEP, P_DAY,              /* the field page */
    P_BREATH, P_TONE, P_SWELL, P_ROOM,            /* the stalks page */
    P_WIDTH, P_STORMS,                            /* the setup page */
    P_TOUCH,                                      /* the keys' level (global) */
    P_MFIELD, P_MGROUND, P_MWIND, P_MNIGHT,       /* the mix page (global): 80 is 0 dB, 0 off */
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

/* ---- the world (saved: the hour, the wind, where the music is) */
#define EN_WORLD_MAGIC 0x31444C46u                 /* "FLD1" */
#define EN_NSTEP 32                                /* the form: 4 passes of 4 chords of 2 gusts */
typedef struct {
    uint32_t magic;                                /* EN_WORLD_MAGIC: a world; anything else: a fresh one */
    uint32_t minutes;                              /* minutes it has played */
    uint32_t rng;
    uint32_t gusts;                                /* gusts so far */
    uint32_t clock;                                /* the field's own time of day, seconds 0..86399 */
    uint32_t days;                                 /* nights gone by */
    uint16_t wind;                                 /* the wind 0..1000 */
    int16_t wander;                                /* how far the weather holds it off the hour's, -300..300 */
    uint16_t wx_left;                              /* minutes to the weather's next turn */
    uint16_t storms;                               /* rolls of thunder so far */
    uint8_t style, step, key, key_to;              /* the form's step; the key (0 home..3), the one the night brings */
    uint8_t dir;                                   /* the wind: 0 from the left, 1 from the right */
    uint8_t form;                                  /* forms so far, 0..5 round */
    uint8_t rsv[2];
} en_world_t;
typedef char en_world_small[sizeof(en_world_t) <= 64 ? 1 : -1];

/* commands (main loop -> render) */
void en_init(void);
void en_set(int param, int value);
void en_style(int i);                              /* a preset: a fresh world for it (en_world_put after, to restore one) */
void en_world_put(const en_world_t *w);            /* this world (if valid for the preset playing); w must stay as it
                                                      is until the next block has run */
void en_play(int on);                              /* playing / resting (what sounds, dies away) */
void en_hold(int on);                              /* the hour held still (the music goes on) */
void en_ff(int minutes);                           /* the world runs on this long, silently (tests) */
void en_hour(int h);                               /* the clock to this hour (tests) */
void en_event(int kind);                           /* an event now: EV_* */
void en_note(int note, int vel);                   /* a key: the stand nearest the note (vel 0: lifted) */
void en_panic(void);                               /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { EV_NONE, EV_GUST, EV_THUNDER, EV_BIRD };
#define EN_NV 16                                   /* voices: the stands that can sound at once */
#define EN_NG 3                                    /* gusts crossing at once */
typedef struct {
    float t, cross, size, dir;                     /* seconds in, seconds to cross, 0..1.2 (0 none), 1 to the right */
} en_gust_t;
int en_world_get(en_world_t *w);                   /* a consistent copy of the world playing (0 = copied) */
extern volatile uint8_t en_playing, en_style_i, en_held;
extern volatile float en_wind;                     /* the wind now, 0..1 */
extern volatile float en_gust;                     /* the bend at the field's middle now */
extern volatile en_gust_t en_front[EN_NG];
float en_bend(float x);                            /* how far the wheat at x (-1..1) bends now: signed by the way the
                                                      wind blows, about -1.2..1.2. The sound's own curve */
extern volatile float en_v_amp[EN_NV], en_v_x[EN_NV];   /* each voice: its level now 0..1, its place -1..1 */
extern volatile uint8_t en_v_note[EN_NV];          /* its note, MIDI */
extern volatile uint8_t en_chord_pc, en_chord_q;   /* the chord: its root's pitch class, its kind (en_chord_kind) */
extern volatile uint16_t en_chord_pcs;             /* its pitch classes, bits */
extern volatile uint32_t en_bird_ms;               /* the last bird began (en_now_ms; 0 none) */
extern volatile float en_flash;                    /* the far lightning now, 0..1 */
extern volatile float en_vu_l, en_vu_r;            /* the output, 0..1 */
extern volatile uint32_t en_now_ms;                /* the engine's clock */
extern volatile uint32_t en_quiet_ms;              /* the last time no stand was sounding (a quiet moment: saves) */
extern volatile uint32_t en_notes_played;          /* stands sounded since the start (tests) */
extern volatile uint32_t en_chords;                /* chord changes since the start (tests) */
extern volatile uint8_t en_voices;                 /* voices sounding (tests) */

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);         /* a preset's own settings (P_NSTYLE of them) */
const char *en_style_scale(int i);                 /* "major", "Dorian", ... */
int en_style_tonic(int i);                         /* MIDI */
int en_style_sky(int i);                           /* its light (the screen's palette) */
const char *en_chord_kind(int q, int spoken);      /* "m7" or "minor 7" */
int en_key_off(int key);                           /* a key's distance from home, semitones */
int en_day_minutes(int v);                         /* the Day knob: a day's length, minutes */
float en_night(float hour);                        /* 0 day .. 1 night */
const char *en_part_word(float hour);              /* "still morning", ... */
void en_world_fresh(int style, en_world_t *w);     /* a preset's world as it is first found */
int en_world_valid(const en_world_t *w, int style);
uint32_t en_hash(uint32_t base, uint32_t no);

enum { R_CHORD, R_LINE, R_KEY };                   /* a note's role (the tests' ear) */
#ifdef EN_HOST
/* the tests' ear: every stand as it sounds, every chord, every gust and event */
extern void (*en_dbg_note)(uint32_t ms, int note, float vel, int role, float x);
extern void (*en_dbg_chord)(uint32_t ms, int root_pc, int q, int bass, uint32_t pcs, int step);
extern void (*en_dbg_event)(uint32_t ms, int kind, const char *what, float v);
int en_style_chord(int i, int k, int *bass, int *v5, int *l6);   /* chord k (0..7): semitones from the tonic; 99 none */
#endif
