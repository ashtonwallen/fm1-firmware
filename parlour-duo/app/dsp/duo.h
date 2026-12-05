/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * PARLOUR DUO: ashtonwallen, 2026 */
/* The instrument: a cello and a piano in a parlour, playing endless generated pieces. Each piece comes from a seed
 * and is played in one of five idioms, chosen by the style (preset):
 *
 *   ELEGY      slow 4/4 in minor: the piano's throbbing chords over a falling bass, the cello's long lament; a
 *              climax in the middle, the theme again, quieter
 *   ROMANCE    a major-key song: the piano's flowing arpeggios, the cello's sweet tune with its slides; a middle in
 *              the relative minor or the subdominant
 *   FOLK SONG  a strophic tune (one of a handful, all original) sung verse after verse, each verse set anew: over a
 *              drone, over chords, the piano singing to the cello's pizzicato, the cello an octave up
 *   SARABANDE  a slow 3/4 of rocking chord pairs (bass, then a chord): the cello's long notes floating above
 *   BERCEUSE   6/8: the piano rocking, a cradle song in four-bar pairs
 *
 * In every idiom the two trade: a verse may go to the piano while the cello plays a bowed bass line or pizzicato.
 * A piece ends on its tonic, slowing, the last chord left to ring; a few seconds of quiet; the next.
 *
 *   CELLO   a bowed string: a sawtooth's Helmholtz motion (its corners rounded by the bow's force, a second one for
 *           the bow's place on the string), bow noise tied to the stick and slip, a scratch at the attack, a swell
 *           through long notes, vibrato that fades in, slides on leaps, the string ringing after the bow lifts; and
 *           pizzicato (decaying partials). All of it through one body of ten tuned resonances, so vibrato moves the
 *           harmonics across them as a real body does
 *   PIANO   FELT PIANO's modal piano: decaying partials, a felt hammer, dampers, the sustain pedal, sympathetic
 *           strings
 *   ROOM    a four-line room, its size by Space, its level on the Mix page
 *
 * Threads: en_render() runs in the audio interrupt. Everything else posts commands, which the render drains at
 * the start of a block; the state below marked (UI) is written by the render and only read elsewhere. Float only,
 * no libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 13

/* parameters: ranges in en_param_info(). The first ten are a style's own (each style keeps them as left); Length
 * and the mix are the player's */
enum {
    P_TEMPO, P_DENSITY, P_TRADE, P_SPACE,             /* the piece page */
    P_VIBRATO, P_BOW, P_SLIDES, P_SWELL,              /* the bow page */
    P_RUBATO, P_TONE,                                 /* the setup page */
    P_LENGTH,                                         /* how long a piece runs (global) */
    P_MCELLO, P_MPIANO, P_MBASS, P_MROOM,             /* the mix (global): 0 off, 70 as designed, 100 +6 dB */
    P_NPARAMS
};
#define P_NSTYLE P_LENGTH                      /* the ones a style keeps */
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
void en_style(int i);                          /* a style: from the next piece */
void en_play(int on);                          /* playing / resting (what rings, rings on) */
void en_skip(void);                            /* a quick close and on to the next piece */
void en_repeat(int on);                        /* the piece plays on, no next one */
void en_track(uint32_t no, uint32_t seed);     /* where the player is: the next piece starts from no + 1 */
void en_note(int note, int vel);               /* keys played along, on the cello (vel 0: off) */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { PH_INTRO, PH_BODY, PH_END, PH_GAP };    /* a piece: its opening, its body, its close, the quiet after */
enum { ID_ELEGY, ID_ROMANCE, ID_FOLK, ID_SARA, ID_BERC, ID_N };
enum { LEAD_CELLO, LEAD_PIANO };
extern volatile uint8_t en_playing, en_phase, en_repeat_on;
extern volatile uint32_t en_track_no;          /* the piece playing (1, 2, ...) */
extern volatile uint32_t en_track_seed;        /* its seed: its title */
extern volatile uint32_t en_seed_base;         /* the player's seed (saved: the pieces to come) */
extern volatile uint32_t en_track_ms;          /* time into the piece */
extern volatile uint32_t en_track_len_ms;      /* about how long it will run */
extern volatile uint8_t en_key, en_mode;       /* its key: pitch class; its mode (en_mode_name) */
extern volatile uint8_t en_idiom, en_meter;    /* ID_*; beats a bar (3, 4; 2 in 6/8 with en_compound) */
extern volatile uint8_t en_compound;           /* compound time (6/8) */
extern volatile uint8_t en_bpm;                /* its tempo */
extern volatile uint8_t en_lead;               /* who has the tune now: LEAD_CELLO, LEAD_PIANO */
extern volatile uint8_t en_cello_job;          /* what the cello does: 0 sings, 1 bass line, 2 pizzicato, 3 rests */
extern volatile uint16_t en_chord_pcs;         /* the harmony now, as pitch classes (bit i) */
extern volatile uint8_t en_chord_root;         /* its root (pitch class) */
extern volatile uint8_t en_pedal;              /* the sustain pedal down */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock (the logs' times) */
extern volatile uint32_t en_notes_played;      /* notes begun since the start, piano and cello (tests) */
extern volatile uint32_t en_cello_notes;       /* cello notes begun (tests) */
extern volatile uint32_t en_tracks_played;     /* pieces begun since the start (tests) */
extern volatile uint8_t en_voices;             /* voices sounding (tests: the polyphony) */
extern volatile float en_bow_x;                /* the bow's place along its stroke, -1..1 (the screen) */

/* the note log, for the screen: each note struck, when, how hard, how fast it fades, and when it was damped.
 * A ring: en_log_w counts the notes ever logged; entry i is EN_LOG[i % EN_NLOG]. who 0 piano, 1 piano bass, 2 cello
 * pizzicato */
#define EN_NLOG 128
typedef struct {
    uint32_t on, off;                          /* ms (en_now_ms); off 0: still ringing */
    uint16_t tau;                              /* its natural fade: ms to 1/e */
    uint8_t note, vel, who;                    /* MIDI note, 0..127 */
} en_logn_t;
extern volatile en_logn_t EN_LOG[EN_NLOG];
extern volatile uint32_t en_log_w;
/* the bowed cello's line: its pitch and loudness every EN_CLOG_MS (a ring; en_clog_w counts the entries) */
#define EN_NCLOG 512
#define EN_CLOG_MS 40u
typedef struct {
    uint16_t pitch;                            /* MIDI note x 64 (0: silent) */
    uint8_t amp, bass;                         /* 0..255; 1 while it plays the bass line */
} en_clog_t;
extern volatile en_clog_t EN_CLOG[EN_NCLOG];
extern volatile uint32_t en_clog_w;
/* the pedal's log: down and up, a ring of times (ms); entry i down if i even. en_ped_w counts the changes */
#define EN_NPED 32
extern volatile uint32_t EN_PED[EN_NPED];
extern volatile uint32_t en_ped_w;

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a style's own settings (P_NSTYLE of them) */
int en_style_idiom(int i);
const char *en_idiom_name(int id);             /* "Elegy", "Romance", ... */
const char *en_mode_name(int m);               /* "major", "minor", "Dorian", ... */
void en_title(uint32_t seed, int idiom, char *buf);   /* a piece's title (lower case, 28 bytes) */
uint32_t en_track_rand(uint32_t base, uint32_t no);   /* piece no's seed from the player's */
float en_mix_gain(int v);                      /* a mix knob's value as a gain (0 off, 1 at 70) */

enum { R_BASS, R_CHORD, R_ARP, R_MEL, R_FILL, R_CMEL, R_CBASS, R_PIZZ, R_PLAYER };   /* a note's part */
#ifdef EN_HOST
/* the tests' ear: every note as it is scheduled (bar, tick of 12 a beat, note, velocity 0..1, role, length) and
 * every harmony as it begins; each phrase's plan (lead, the cello's job) */
extern void (*en_dbg_note)(int bar, int tick, int note, float vel, int role, int dur_ticks);
extern void (*en_dbg_chord)(int bar, int tick, int root_pc, uint16_t pcs);
extern void (*en_dbg_phrase)(int bar, int lead, int job, int what);
#endif
