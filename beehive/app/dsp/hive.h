/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * BEEHIVE: ashtonwallen, 2026 */
/* The instrument: a beehive and its garden over a day and the seasons, played as music. Each hive (preset) has a key,
 * a ring of five curated chords (voiced by hand, common tones held), and five flowers, one to a chord, that bloom in
 * their own weeks of the hive's year.
 *
 *   HUM        the colony's hum is the drone: a chord of tuned buzzing voices (band-limited saws through a soft
 *              filter, a twin a few cents apart, the wings' flutter). How busy the hive is sets how many voices sound
 *              and how bright they are: warm mornings swell it, evening settles it, cold and rain drop it to a murmur.
 *              When the harmony moves, common tones hold, steps glide, leaps breathe out and in.
 *   FLIGHT     foragers fly out and back as gently gliding tones: curated little arpeggios of glides between notes of
 *              the chord's melody set, rising as they leave, falling as they land.
 *   DANCE      a scout comes home and dances: a short motif (curated shapes over the flower's notes) on a soft mallet
 *              with the waggle's fast tremolo, repeated with the return loops left and right. The flower it dances for
 *              brings its chord; then the foragers take the figure up, gliding, slower, and quote it after.
 *   GARDEN     birds, a breeze, rain, crickets on summer nights: the ambience, on its own level.
 *   SEASONS    what is in bloom decides which chords the dances lead to, so the harmony moves over hours. The colony
 *              grows in spring and shrinks in autumn; a strong colony may swarm (the hum rises an octave and lifts
 *              away; a smaller colony starts again); a young queen pipes (a high toot, lower answers); showers and
 *              cold spells keep everyone in.
 *   KEYS       plant a flower: its note (snapped to the chord's set) chimes, a forager visits it, and it leans the
 *              harmony toward a chord that holds it while it blooms.
 *
 * Threads: en_render() runs in the audio interrupt, and runs the world too. Everything else posts commands, which
 * the render drains at the start of a block. Float only, no libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 12
#define EN_NCH 5                               /* chords (and flowers) a hive */
#define EN_NHUM 6                              /* hum voices */
#define EN_NFLY 8                              /* flight voices (foragers, piping queens) */

/* parameters: ranges in en_param_info(). The first ten are a hive's own (each hive keeps them as left); Touch (the
 * keys' level) and the mix are the player's */
enum {
    P_COLONY, P_PACE, P_FORAGERS, P_BUZZ,              /* the hive page */
    P_ROOM, P_GLIDE, P_TONE, P_WIDTH,                  /* the air page */
    P_DAY, P_EVENTS,                                   /* the season page */
    P_TOUCH,                                           /* the keys' level (global) */
    P_MHUM, P_MFLIGHT, P_MDANCE, P_MGARDEN,            /* the mix page (global): 80 is the designed level, 0 off */
    P_NPARAMS
};
#define P_NSTYLE P_TOUCH                       /* the ones a hive keeps */
#define EN_MIX0 80                             /* a mix level of 0 dB */
typedef struct {
    const char *name;
    int16_t lo, hi, def;
} en_param_t;
const en_param_t *en_param_info(int i);
void en_param_text(int i, int v, char *buf);   /* the value as the screen shows it (12 bytes) */
float en_mix_gain(int v);                      /* a mix level as a gain: 0 off, EN_MIX0 1, 100 about +6 dB */
float en_day_minutes(int v);                   /* the Day knob: a hive day's length in real minutes */

extern const char *const EN_NOTE_NAME[12];

/* ---- the world (saved: the hive's time, the colony, the weather, the flowers planted) */
#define EN_NPLANT 6
#define EN_DAY_S 86400u                        /* a hive day, hive seconds */
#define EN_YEAR_DAYS 8u                        /* the hive's year, hive days (spring to winter) */
#define EN_WORLD_MAGIC 0x31564842u             /* "BHV1" */
typedef struct {
    uint8_t pc, kind, chord, x;                /* its note (pitch class); what it is (en_plant_name); the chord it
                                                  leans to; where it stands in the garden (0..255) */
    uint16_t life;                             /* real minutes of bloom left (0: none) */
    uint16_t rsv;
} en_plant_t;
typedef struct {
    uint32_t magic;                            /* EN_WORLD_MAGIC: a world; anything else: a fresh one */
    uint32_t minutes;                          /* the hive's real minutes played */
    uint32_t rng;
    uint32_t hsec;                             /* the hive's time: seconds into its year (EN_YEAR_DAYS days) */
    uint16_t pop, honey;                       /* the colony's strength, its stores: 0..1000 */
    uint16_t rain, rain_to, rain_left;         /* rain 0..1000, where it heads, minutes to a new heading */
    uint16_t cold, cold_left;                  /* a cold spell 0..1000, minutes it has left */
    uint16_t ev_left;                          /* to the next event's chance (minutes x 16) */
    uint16_t swarms, pipings, dances;          /* so far */
    uint16_t pipe_in;                          /* minutes to a young queen's piping (after a swarm; 0 none) */
    uint8_t style, chord, nplant, rsv;
    en_plant_t plant[EN_NPLANT];
} en_world_t;
typedef char en_world_small[sizeof(en_world_t) <= 140 ? 1 : -1];

/* commands (main loop -> render) */
void en_init(void);
void en_set(int param, int value);
void en_style(int i);                          /* a hive: a fresh world for it (en_world_put after, to restore one) */
void en_world_put(const en_world_t *w);        /* this world (if valid for the hive playing); w must stay as it is
                                                  until the next block has run */
void en_play(int on);                          /* playing / resting (what rings, rings on) */
void en_next(void);                            /* a scout comes home and dances, now */
void en_ff(int minutes);                       /* the world runs on this long, silently (tests) */
void en_event(int kind);                       /* an event now: EV_* (tests) */
void en_note(int note, int vel);               /* a key: plant a flower (vel 0: nothing) */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { EV_NONE, EV_SWARM, EV_PIPE, EV_RAIN, EV_COLD };
enum { M_INSIDE, M_FORAGE, M_DANCE, M_RECRUIT, M_SWARM };
int en_world_get(en_world_t *w);               /* a consistent copy of the world playing (0 = copied) */
extern volatile uint8_t en_playing, en_style_i;
extern volatile uint8_t en_mode;               /* M_*: what the colony is doing */
extern volatile uint8_t en_chord;              /* the chord (0..EN_NCH-1) */
extern volatile float en_light, en_tod, en_season;   /* daylight 0..1; the time of day, the year: 0..1 */
extern volatile float en_busy, en_forage;      /* how busy the hive is, how many forage: 0..1 */
extern volatile float en_rain, en_cold;        /* 0..1 */
extern volatile float en_swarm;                /* a swarm's progress 0..1 (0: none) */
extern volatile float en_hum[EN_NHUM];         /* each hum voice's level now, 0..1 */
extern volatile uint8_t en_hum_note[EN_NHUM];  /* each hum voice's note (MIDI) */
typedef struct {
    float lvl, prog;                           /* its level 0..1; how far along its path 0..1 */
    uint8_t on, dir, flower, note, glide;      /* sounding; 0 out, 1 home, 2 a queen; the flower (5+: planted);
                                                  its note now; gliding */
} en_fly_t;
extern volatile en_fly_t en_fly[EN_NFLY];
extern volatile uint8_t en_dance_on;           /* a dance under way */
extern volatile uint8_t en_dance_flower;       /* the flower it is for */
extern volatile float en_waggle;               /* the waggle now, 0..1 (the dancer shakes) */
extern volatile uint8_t en_dance_side;         /* its return loop: 0 left, 1 right */
extern volatile uint8_t en_dance_rep;          /* the run it is on */
extern volatile uint32_t en_dance_ms;          /* when the last dance note sounded */
extern volatile uint8_t en_dance_note;         /* its note (MIDI) */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock */
extern volatile uint32_t en_last_note_ms;      /* the last note begun (a quiet moment: the UI saves then) */
extern volatile uint32_t en_notes_played;      /* notes begun since the start (tests) */
extern volatile uint32_t en_flights;           /* flights flown since the start (tests) */
extern volatile uint8_t en_voices;             /* voices sounding (tests) */

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a hive's own settings (P_NSTYLE of them) */
const char *en_style_mode(int i);              /* "Ionian", "Dorian", ... */
int en_style_key(int i);                       /* its key's pitch class */
int en_style_sky(int i);                       /* its palette (the screen) */
const char *en_chord_name(int style, int c);   /* "Fadd9" */
const uint8_t *en_chord_voices(int style, int c);   /* the hum's six notes (MIDI), the bass first */
uint16_t en_chord_mel(int style, int c);       /* the melody set: a pitch-class mask */
int en_flower_kind(int style, int c);          /* the flower that brings chord c: a species */
float en_flower_bloom(int style, int c, float season);   /* its bloom at that time of year, 0..1 */
const char *en_species_name(int kind);         /* "Dandelion" (kinds 0..EN_NSPECIES-1, then the planted ones) */
#define EN_NSPECIES 22
#define EN_NPLANTK 6                           /* the kinds a key plants */
const char *en_season_name(float season);      /* "early spring" ... "winter" */
int en_tod_minutes(uint32_t hsec);             /* the hive's clock: minutes past midnight */
void en_world_fresh(int style, en_world_t *w); /* a hive as it is first set */
int en_world_valid(const en_world_t *w, int style);
uint32_t en_hash(uint32_t base, uint32_t no);

enum { R_HUM, R_FLY, R_HOME, R_DANCE, R_PIPE, R_CHIME, R_COMB };   /* a note's role (the tests' ear) */
#ifdef EN_HOST
/* the tests' ear: every note as it begins (ms, MIDI note, level 0..1, R_*), every chord (its index, the hum's
 * notes) and every world event */
extern void (*en_dbg_note)(uint32_t ms, int note, float vel, int role);
extern void (*en_dbg_chord)(uint32_t ms, int chord, const uint8_t *hum, int nhum);
extern void (*en_dbg_event)(uint32_t ms, int kind, const char *what);
#endif
