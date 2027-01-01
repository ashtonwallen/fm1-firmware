/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * WARM CIRCUITS: ashtonwallen, 2026 */
/* The instrument: a few small synths and a drum machine on a desk, playing one short piece after another. Each piece
 * is one of the written tunes (warm_tunes.c): an A part and a B part of eight bars, each with its chords, a melody and
 * a second line, and a two-bar close. A seed picks the tune from the preset's list, its key, its sounds, its beat and
 * the order of its sections.
 *
 *   MELODY   two lead synths (wavetables through a filter, or two-operator FM), sharing the melody and the second
 *            line, and a soft arpeggio on the chord
 *   PADS     a string machine (or soft saws, a sampled-sounding choir, an organ, hollow squares): one filter for all
 *            the keys, then a three-phase ensemble
 *   BASS     a round sub with a little edge, one note at a time
 *   DRUMS    a small drum machine: written two-bar beats with a variation and fills, four kits
 *   SPACE    a tempo echo from side to side, an eight-line room; each synth drifts a few cents by itself
 *
 * Threads: en_render() runs in the audio interrupt. Everything else posts commands, which the render drains at
 * the start of a block; the state below marked (UI) is written by the render and only read elsewhere. Float only,
 * no libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 13
#define MIX_OFF (-30)                            /* a mix level at its bottom: off */

/* parameters: ranges in en_param_info(). The first nine are a preset's own (each keeps them as left); the rest are
 * the player's, the same for every preset */
enum {
    P_TEMPO, P_BEAT, P_TONE, P_DRIFT,                 /* the play page */
    P_ECHO, P_ROOM, P_SWING, P_WARMTH,                /* the sound page */
    P_WIDTH,                                          /* the setup page ... */
    P_LENGTH, P_KEYS,                                 /* ... how long a piece runs, the keys' sound */
    P_MELODY, P_PADS, P_BASS, P_DRUMS,                /* the mix page: dB, MIX_OFF .. 6 */
    P_NPARAMS
};
#define P_NSTYLE P_LENGTH                      /* the ones a preset keeps */
typedef struct {
    const char *name;
    int16_t lo, hi, def;
} en_param_t;
const en_param_t *en_param_info(int i);
void en_param_text(int i, int v, char *buf);   /* the value as the screen shows it (12 bytes) */
float en_mix_gain(int v);                      /* a mix level's gain (0 at MIX_OFF) */

extern const char *const EN_NOTE_NAME[12];

/* commands (main loop -> render) */
void en_init(void);
void en_set(int param, int value);
void en_style(int i);                          /* a preset: from the next piece */
void en_play(int on);                          /* playing / resting */
void en_skip(void);                            /* a short fade, the next piece */
void en_repeat(int on);                        /* the piece goes round again instead of ending */
void en_track(uint32_t no, uint32_t seed);     /* where the set is: the next piece starts from no + 1 */
void en_note(int note, int vel);               /* keys played along (vel 0: off) */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { PH_BODY, PH_END, PH_GAP };              /* a piece: its sections, its last chord, the break after it */
enum { S_INTRO, S_TUNE, S_OTHER, S_GROOVE, S_BREAK, S_OUT, S_END, S_GAP, S_N };   /* the sections */
enum { HIT_KICK, HIT_SNARE, HIT_HAT, HIT_PERC, HIT_MEL, HIT_CTR, HIT_ARP, HIT_BASS, HIT_PAD, NHITS };
#define EN_MAXSEC 28
extern volatile uint8_t en_playing, en_phase, en_repeat_on;
extern volatile uint32_t en_track_no;          /* the piece playing (1, 2, ...) */
extern volatile uint32_t en_seed_base;         /* the set's seed (saved: the pieces to come) */
extern volatile uint32_t en_track_ms;          /* time into the piece */
extern volatile uint32_t en_track_len_ms;      /* about how long it will run */
extern volatile uint8_t en_tune;               /* which written tune */
extern volatile uint8_t en_key, en_mode;       /* its key (pitch class), its mode (MODE_*) */
extern volatile uint8_t en_bpm;                /* its tempo */
extern volatile uint8_t en_section;            /* S_*: where it is */
extern volatile uint8_t en_nsec, en_sec;       /* how many sections, which one now */
extern volatile uint8_t en_form[EN_MAXSEC];    /* each section's kind (S_*) */
extern volatile uint8_t en_bar, en_nbar;       /* the bar in the section, its length */
extern volatile uint8_t en_step, en_nstep;     /* the sixteenth in the bar, how many there are (16 or 12) */
extern volatile uint16_t en_pat[4];            /* the drum machine's bar: a bit a step (kick, snare, hat, perc) */
extern volatile uint16_t en_chord_pcs;         /* the harmony now, as pitch classes (bit i) */
extern volatile uint8_t en_mel_note, en_ctr_note, en_bass_note;   /* the last notes */
extern volatile uint8_t en_mel_on, en_ctr_on;  /* ... sounding */
extern volatile uint8_t en_pad_note[4], en_npad;   /* the pads' chord */
extern volatile uint8_t en_hits[NHITS];        /* counts, each part's strokes (the screen's animation) */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
#define EN_SCOPE 256
extern volatile int8_t en_scope[EN_SCOPE];     /* the sound as the little scope shows it (a sample in six) */
extern volatile uint8_t en_scope_w;
extern volatile uint32_t en_now_ms;            /* the engine's clock */
extern volatile uint32_t en_notes_played;      /* notes struck since the start (tests) */
extern volatile uint32_t en_tracks_played;     /* pieces begun since the start (tests) */
extern volatile uint8_t en_voices;             /* synth voices sounding (tests) */

/* the pure parts, for the screen and the tests */
enum { MODE_LYD, MODE_DOR, MODE_MIN, MODE_MAJ, MODE_MIX, MODE_N };
const char *en_mode_name(int m);
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a preset's own settings (P_NSTYLE of them) */
int en_style_look(int i);                      /* its light on the screen (0..3) */
const char *en_section_name(int s);
int en_ntunes(void);
const char *en_title(int tune);
uint32_t en_track_rand(uint32_t base, uint32_t no);  /* piece no's seed from the set's */

enum { R_MEL, R_CTR, R_ARP, R_PAD, R_BASS, R_DRUM, R_BOX, R_PLAYER };   /* a note's part */
#ifdef EN_HOST
/* the tests' ear: every note as it is scheduled (bar, sixteenth, note, velocity 0..1, role, length in sixteenths; a
 * drum's note is its letter), every chord, the arrangement's marks */
extern void (*en_dbg_note)(int bar, int step, int note, float vel, int role, int len);
extern void (*en_dbg_chord)(int bar, int bass, const int *n, int k);
extern void (*en_dbg_mark)(int bar, int section, int secbar, const char *what);
int en_check_tunes(int verbose);               /* every written bar adds up, every chord parses: the faults found */
void en_force_tune(int t);                     /* this tune whatever the seed says (-1: none) */
const char *en_plan_text(void);                /* the piece's sounds, beat and bass, as words */
#endif
