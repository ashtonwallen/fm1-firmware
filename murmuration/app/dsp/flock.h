/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * MURMURATION: ashtonwallen, 2026 */
/* The instrument: a flock of starlings whose shape is the chord.
 *
 * A light flock flies here, in the engine: EN_NBIRD birds, each steering to its own place along a moving line (the
 * flock's spine: a few attractor points bent, stretched, split or closed to a ring by a written figure), matching its
 * neighbours' speed and keeping off them. The birds are in ten sections along the spine, and each section carries one
 * voice. Several times a second the birds are measured: how long the flock is from section to section, where each
 * section is, how fast it goes, how many are in the air. The voices follow the measures, not the figures:
 *
 *   FLOCK  ten soft sustained voices. A chord is a hand-written ladder of 8 to 10 notes round a gathering note. Pulled
 *          tight, all ten are on the gathering note, or spread to the fifths next to it; as the flock stretches each
 *          voice climbs or steps down its chord's ladder, a note at a time, to the full wide chord, and its place left
 *          to right is its section's. A wave that runs through the birds is a shimmer that runs through the voices
 *   BASS   one soft low note, the chord's
 *   EDGE   a few glassy notes: a bird at the edge of the flock glints as each one sounds
 *   WINGS  a faint rush of noise, with the flock's speed and its turns
 *
 * The harmony moves when the flock turns: it has gathered, it swings round, and the chord changes under the gathered
 * voices. The gathering notes make a slow tune of their own.
 *
 * An evening comes from a seed: one of its preset's suites (three written chord passes and a last chord), in a key of
 * its own, in passes (A A B A H A...). The light goes, the flock settles into the reeds, there is a quiet spell, and
 * it rises again in another key.
 *
 * Mix: four part levels, off to +6 dB; off silences the part and its sends.
 *
 * Threads: en_render() runs in the audio interrupt. Everything else posts commands, which the render drains at the
 * start of a block; the state below marked (UI) is written by the render and only read elsewhere. Float only, no
 * libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 13

/* the glassy instruments (the Keys knob picks one for the keys) */
enum { I_GLASS, I_TINE, I_HARP, I_BELL, I_N };
/* the mix's parts */
enum { PT_FLOCK, PT_BASS, PT_EDGE, PT_WINGS, PT_KEYS, PT_N };
#define MIX_OFF (-30)                          /* a mix level at its bottom: off */

/* parameters: ranges in en_param_info(). The first nine are a preset's own (each keeps them as left); Length, Keys and
 * the mix are the player's (global) */
enum {
    P_PACE, P_STRETCH, P_NOTES, P_TONE,               /* the flock page */
    P_ECHO, P_SPACE, P_SHIMMER, P_GLIDE,              /* the sound page */
    P_WIDTH,                                          /* the setup page (with Length, Keys) */
    P_LENGTH, P_KEYS,                                 /* how long an evening is; the keys' instrument */
    P_FLOCK, P_BASS, P_EDGE, P_WINGS,                 /* the mix page: dB, MIX_OFF .. 6 */
    P_NPARAMS
};
#define P_NSTYLE (P_WIDTH + 1)                 /* the ones a preset keeps */
typedef struct {
    const char *name;
    int16_t lo, hi, def;
} en_param_t;
const en_param_t *en_param_info(int i);
void en_param_text(int i, int v, char *buf);   /* the value as the screen shows it (12 bytes) */

extern const char *const EN_NOTE_NAME[12];

/* commands (main loop -> render) */
void en_init(void);
void en_set(int param, int value);
void en_style(int i);                          /* a preset: from the next evening */
void en_play(int on);                          /* playing / resting (the birds go down; what rings, rings on) */
void en_skip(void);                            /* a quick fade and on to the next evening, the flock still up */
void en_repeat(int on);                        /* staying: this pass of chords goes round again */
void en_track(uint32_t no, uint32_t seed);     /* where the player is: the next evening is no + 1 */
void en_visit(uint32_t seed);                  /* a power-on: its own evenings, joined somewhere along the way */
void en_note(int note, int vel);               /* keys played along (vel 0: off) */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { PH_RISE, PH_FLY, PH_ROOST, PH_QUIET };  /* lifting off; flying; going down to the reeds; the quiet spell */
enum { MN_CALLS, MN_GLINTS, MN_PULSE, MN_STILL, MN_N };   /* how a preset uses its glassy notes */
extern volatile uint8_t en_playing, en_phase, en_repeat_on;
extern volatile uint32_t en_track_no;          /* the evening playing (1, 2, ...) */
extern volatile uint32_t en_track_seed;        /* its seed */
extern volatile uint32_t en_seed_base;         /* the player's seed */
extern volatile uint32_t en_track_ms;          /* time into the evening */
extern volatile uint32_t en_track_len_ms;      /* about how long it will take */
extern volatile float en_light;                /* the evening's light: 0 when it begins .. 1 as the flock goes down */
extern volatile uint8_t en_key, en_mode;       /* its key: pitch class; its mode (en_mode_name) */
extern volatile uint16_t en_chord_pcs;         /* the harmony now, as pitch classes (bit i) */
extern volatile uint8_t en_chord_root;         /* its root (pitch class) */
extern volatile uint8_t en_chord_bass;         /* its bass (pitch class) */
extern const char *volatile en_chord_sfx;      /* what follows the root in its name ("maj9") */
extern volatile uint32_t en_turns, en_forced;  /* turns so far; those the clock had to make (tests) */
extern volatile uint32_t en_turn_ms;           /* when the last one came */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock */
extern volatile uint32_t en_notes_played;      /* glassy notes struck since the start (tests) */
extern volatile uint32_t en_tracks_played;     /* evenings begun since the start (tests) */
extern volatile uint8_t en_voices;             /* glassy voices sounding (tests: the polyphony) */
/* the flock's measures, smoothed: its length (0 gathered .. 1 the whole sky), middle, nearness, speed, how many of it
 * are in the air (0..1) */
extern volatile float en_len, en_mx, en_my, en_mz, en_spd, en_up;

/* the birds. x across (-1.26 .. 1.26 is the screen's width), y up from the horizon, z away from us (-0.5 near .. 1
 * far), in units of 95 pixels; speeds a second. EN_UP: how much of it shows (0: down in the reeds) */
#define EN_NBIRD 140
#define EN_NSEC 10
#define EN_PERSEC (EN_NBIRD / EN_NSEC)
typedef struct {
    float x, y, z, vx, vy, vz;
} en_bird_t;
extern en_bird_t EN_BIRD[EN_NBIRD];
extern volatile uint8_t EN_UP[EN_NBIRD];       /* 0..16 */
extern volatile float EN_BANK[EN_NSEC];        /* the wave passing each section, 0..1 */
extern volatile uint8_t EN_VNOTE[EN_NSEC];     /* each section's note now (MIDI) */
/* the glints: every glassy note as it sounds. A ring: en_glint_w counts them */
#define EN_NGLINT 16
typedef struct {
    uint32_t ms;                               /* when (en_now_ms; 0: none) */
    uint8_t bird, note, vel, inst;
} en_glint_t;
extern volatile en_glint_t EN_GLINT[EN_NGLINT];
extern volatile uint32_t en_glint_w;
#define EN_KEYBIRD 255                         /* a key's note: no bird */

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a preset's own settings (P_NSTYLE of them) */
int en_style_manner(int i);
int en_nchords(void);                          /* the written chords, and what follows each one's root in its name */
const char *en_chord_name(int i);
const char *en_pc_name(int pc);                /* a pitch class, spelled for the evening's key */
const char *en_mode_name(int m);               /* "major", "Lydian", "minor", ... */
const char *en_inst_name(int i);
uint32_t en_track_rand(uint32_t base, uint32_t no);   /* evening no's seed from the player's */
float en_mix_gain(int v);                      /* a mix level's gain (0 at MIX_OFF) */

#ifdef EN_HOST
/* the tests' ear: every chord as the flock turns into it, every glassy note as it is written (seconds after the turn),
 * every note a voice moves to */
typedef struct {
    int breath, nbreath, chord, root, bass, tr, n, g, forced;
    char pass, fig, edge;
    float len, dur;                            /* the flock's length as it turned; the breath's seconds */
    const int8_t *ladder;
    const char *sfx;
    uint16_t pcs;
    int first;                                 /* not a change: an evening joined on this chord */
} en_turn_t;
extern void (*en_dbg_turn)(const en_turn_t *t);
extern void (*en_dbg_note)(float at, int note, float vel, int src, int inst);
extern void (*en_dbg_voice)(int voice, int note, int pcs_ok);
extern int en_dbg_mute;                        /* everything but the sound (for the checks that only read notes) */
void en_dbg_chord(int i, int *root, int *bass, int *pent, int *n, int *g, const int8_t **ladder);
#endif
