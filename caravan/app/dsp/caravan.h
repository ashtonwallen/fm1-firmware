/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * CARAVAN: ashtonwallen, 2026 */
/* The instrument: an endless desert crossing, played by the caravan's musicians. Each route (preset) has a maqam
 * (and a related one for the evening), a tonic, a walking tempo, rhythms and a sky.
 *
 *   THE DAY    the caravan keeps its own clock (a whole day lasts Day minutes of real time). Before first light the
 *              oud warms up alone; through the morning and afternoon the caravan walks; at the hottest hours it
 *              slows; in the evening it makes camp and the band plays; at night one ney plays under the stars.
 *   THE ROAD   walking covers ground at the camels' pace; each leg ends at an oasis, where the whole ensemble plays
 *              tunes (oud and ney together, frame drums with jingles) until the caravan moves on. Now and then a
 *              sandstorm: the caravan kneels, the drums fall to a heartbeat, the drone and the wind swell.
 *   THE MUSIC  every pitch is a degree of the maqam playing, tuned as it is played (Bayati's second at 160 cents,
 *              Rast's third at 355, Saba's fourth low). The music is written out: tunes in a small text notation
 *              (a sama'i, a longa, songs in maqsum, wahda, baladi), walking figures, and taqasim gestures (an
 *              opening on the qarar, a climb jins by jins, a rest on the ghammaz, a qafla home). The player adds
 *              the ornaments (slides, grace turns, tremolo on long notes) and the heterophony between oud and ney.
 *              The rhythm is an iqa' played like a drummer: doum and tek with ka ghosts, a fill at phrase ends.
 *   SOUND      oud (a plucked double course: a quill's shaped push into a warm loop, a short wooden body),
 *              ney (breath through a bore, a soft attack that scoops into the note, late vibrato), bendir,
 *              darbuka and riq (struck membrane modes and noise, never a click), a quiet drone on the tonic, fifth
 *              and octave that comes and goes, the desert (wind as slow filtered noise, sand in a storm, camel
 *              bells, the fire at camp, water at an oasis) on its own level, an open room.
 *   KEYS       a key plays the oud on the nearest note of the maqam.
 *
 * Threads: en_render() runs in the audio interrupt, and runs the world too. Everything else posts commands, which
 * the render drains at the start of a block. Float only, no libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 12

/* parameters: ranges in en_param_info(). The first eight are a route's own (each route keeps them as left); the
 * rest are the player's */
enum {
    P_PACE, P_DAY, P_OASES, P_STORMS,                 /* the caravan page */
    P_SPACE, P_TONE, P_WIDTH, P_ORNAMENT,             /* the room page */
    P_DESERT, P_TOUCH,                                /* the setup page (and Hour, Lights: the UI's) */
    P_MOUD, P_MNEY, P_MDRUMS, P_MDRONE,               /* the mix page (global): 80 is the designed level, 0 off */
    P_NPARAMS
};
#define P_NSTYLE P_DESERT                      /* the ones a route keeps */
#define EN_MIX0 80                             /* a mix level of 0 dB */
typedef struct {
    const char *name;
    int16_t lo, hi, def;
} en_param_t;
const en_param_t *en_param_info(int i);
void en_param_text(int i, int v, char *buf);   /* the value as the screen shows it (12 bytes) */
float en_mix_gain(int v);                      /* a mix level as a gain: 0 off, EN_MIX0 1, 100 about +6 dB */

extern const char *const EN_NOTE_NAME[12];

/* ---- the world (saved: the clock, the road, the weather) */
#define EN_WORLD_MAGIC 0x31565243u             /* "CRV1" */
enum { ST_NIGHT, ST_DAWN, ST_WALK, ST_HEAT, ST_OASIS, ST_CAMP, ST_STORM, ST_NSTAGE };
typedef struct {
    uint32_t magic;
    uint32_t minutes;                          /* the journey's real minutes so far */
    uint32_t rng;
    uint16_t clock;                            /* the caravan's hour: minutes past midnight, 0..1439 */
    uint16_t day;                              /* days on the road */
    uint16_t leg;                              /* ground left to the next oasis (0..1000) */
    uint16_t oasis_left;                       /* caravan minutes left at the oasis (0: not at one) */
    uint16_t storm_left;                       /* caravan minutes to the next sandstorm */
    uint16_t storm_on;                         /* caravan minutes left in this one (0: none) */
    uint16_t oases, storms, tunes;             /* how many so far */
    uint8_t style, camels;                     /* the route; camels in the string (3..9) */
    uint8_t mode;                              /* which of the route's maqamat (0, 1) */
    uint8_t rsv[3];
} en_world_t;
typedef char en_world_small[sizeof(en_world_t) <= 64 ? 1 : -1];

/* commands (main loop -> render) */
void en_init(void);
void en_set(int param, int value);
void en_style(int i);                          /* a route: a fresh world for it (en_world_put after, to restore one) */
void en_world_put(const en_world_t *w);        /* this world (if valid for the route playing); w must stay as it is
                                                  until the next block has run */
void en_play(int on);                          /* walking / halted (what rings, rings on) */
void en_next(void);                            /* the musicians start their next tune or phrase */
void en_hour(int clock);                       /* the caravan's clock set (minutes past midnight) */
void en_ff(int minutes);                       /* the world runs on this many real minutes, silently (tests) */
void en_event(int kind);                       /* an event now: EV_* (tests) */
void en_note(int note, int vel);               /* a key: the oud on the nearest note of the maqam (vel 0: lifted) */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { EV_NONE, EV_STORM, EV_OASIS, EV_CAMP, EV_DAWN, EV_TUNE };
int en_world_get(en_world_t *w);               /* a consistent copy of the world playing (0 = copied) */
extern volatile uint8_t en_playing, en_style_i;
extern volatile uint8_t en_stage;              /* ST_* now */
extern volatile float en_pace;                 /* the camels' pace now, 0..1 (0: standing) */
extern volatile float en_walk;                 /* the gait's phase, turns (it steps with the beat) */
extern volatile float en_storm;                /* a sandstorm's strength now, 0..1 */
extern volatile float en_oud, en_ney, en_drum, en_dronev;   /* each part's sound now, 0..1 (the screen's glow) */
extern volatile uint8_t en_ney_on, en_oud_on;  /* playing a line now */
extern volatile uint8_t en_beat16;             /* the rhythm's sixteenth in the bar (0..15) */
extern volatile uint8_t en_iqa;                /* IQ_*: the rhythm playing (IQ_NONE: free time) */
extern volatile int16_t en_tempo;              /* beats a minute now */
extern volatile int16_t en_last_cents;         /* the last melody note: cents above the tonic */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock */
extern volatile uint32_t en_last_note_ms;      /* the last note begun (a quiet moment: the UI saves then) */
extern volatile uint32_t en_notes_played;      /* notes begun since the start (tests) */
extern volatile uint8_t en_voices;             /* voices sounding (tests) */
extern volatile uint8_t en_section;            /* SEC_*: where the tune is */
enum { SEC_REST, SEC_A, SEC_B, SEC_TAQSIM, SEC_WALK };
enum { IQ_NONE, IQ_AYYUB, IQ_WAHDA, IQ_MAQSUM, IQ_BALADI, IQ_SAIDI, IQ_MALFUF, IQ_HEART, IQ_SAMAI, IQ_N };
extern const char *const EN_IQA_NAME[IQ_N];
extern const char *const EN_STAGE_NAME[ST_NSTAGE];

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a route's own settings (P_NSTYLE of them) */
const char *en_style_maqam(int i, int mode);   /* "Hijaz", "Bayati", ... */
int en_style_tonic(int i, int mode);           /* the maqam's tonic, MIDI */
int en_style_sky(int i);                       /* its palette (the screen) */
int en_deg_cents(int style, int mode, int deg);    /* a degree's pitch: cents above MIDI 0 (deg may be negative) */
int en_in_mode(int style, int mode, int cents);    /* 1: these cents are a note of the maqam (any octave) */
int en_cents_pc(int cents);                    /* the nearest pitch class */
int en_stage_of(const en_world_t *w);          /* the stage the world is in (ST_*) */
void en_world_fresh(int style, en_world_t *w); /* a route as it is first set */
int en_world_valid(const en_world_t *w, int style);
uint32_t en_hash(uint32_t base, uint32_t no);

enum { R_OUD, R_NEY, R_DRUM, R_DRONE, R_BELL, R_KEY };   /* a note's role (the tests' ear) */
#ifdef EN_HOST
/* the tests' ear: every note as it begins (ms, cents above MIDI 0, level 0..1, R_*, what), and every world event */
extern void (*en_dbg_note)(uint32_t ms, int cents, float vel, int role, int what);
extern void (*en_dbg_event)(uint32_t ms, int kind, const char *what);
int en_check_material(void);                   /* every written bar, phrase ending and range checked: faults (printed) */
extern const char *const EN_HIT_NAME[];        /* the drum strokes, as the ear names them */
#endif
