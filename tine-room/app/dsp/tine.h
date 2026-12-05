/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * TINE ROOM: ashtonwallen, 2026 */
/* The instrument: a solo electric piano at two in the morning, playing ballads and neo-soul by itself. Each "piece"
 * comes from a seed and is played in one of four idioms, chosen by the style (preset):
 *
 *   BALLAD   a jazz ballad in AABA: ii9-V13-Imaj9, iv-minor turns, chromatic ii-V's, a bridge; rootless left-hand
 *            voicings led by step, a bass note under them, a sparse right-hand tune with fills (also as a 3/4 waltz,
 *            and played out of time)
 *   NEO      neo-soul loops: Dorian vamps, planed ninths and elevenths, syncopated sixteenth stabs swung lazily, a
 *            pentatonic right hand, gospel runs
 *   GOSPEL   a slow 12/8 (or 4/4) gospel ballad: passing chords, walking basses, block chords pulsing in triplets
 *            under the tune, plagal amens
 *   VAMP     a modal vamp: a pedal in the bass, quartal chords planed up and down the mode, a motif and its answer
 *
 * Every piece opens out of time (a few rolled chords), plays its choruses, tags its last turnaround and ends on a
 * held extended chord, the pedal down while it rings away; a few seconds of quiet; the next.
 *
 *   PIANO   a tine electric piano: two-operator FM (a modulator at the fundamental, its index the bark, high with the
 *           velocity), a bell partial on the attack, a bloom that settles, decay by register, felt dampers, pedal
 *   AMP     the suitcase: a stereo tremolo (autopan), a touch of drive, a speaker's top end, a little hum and hiss
 *   ROOM    a small four-line room
 *
 * Mix: the right hand, the left hand's chords, the bass notes and the room each have a level (off .. +6 dB).
 *
 * Threads: en_render() runs in the audio interrupt. Everything else posts commands, which the render drains at
 * the start of a block; the state below marked (UI) is written by the render and only read elsewhere. Float only,
 * no libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 13

/* parameters: ranges in en_param_info(). The first ten are a style's own (each style keeps them as left);
 * Length and the four mix levels are global */
enum {
    P_TEMPO, P_DENSITY, P_BARK, P_TREM,               /* the piece page */
    P_RUBATO, P_DYN, P_SWING, P_BELL,                 /* the touch page */
    P_RATE, P_DRIVE,                                  /* the setup page */
    P_LENGTH,                                         /* how long a piece runs */
    P_MEL, P_CHORD, P_BASS, P_ROOM,                   /* the mix page */
    P_NPARAMS
};
#define P_NSTYLE P_LENGTH                      /* the ones a style keeps */
#define EN_MIX_0DB 30                          /* a mix level: 0 off, else (v - 30) dB */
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
void en_note(int note, int vel);               /* keys played along (vel 0: off) */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { PH_INTRO, PH_BODY, PH_END, PH_GAP };    /* a piece: its opening, its body, its close, the quiet after */
enum { ID_BALLAD, ID_NEO, ID_GOSPEL, ID_VAMP, ID_N };
extern volatile uint8_t en_playing, en_phase, en_repeat_on;
extern volatile uint32_t en_track_no;          /* the piece playing (1, 2, ...) */
extern volatile uint32_t en_track_seed;        /* its seed: its title */
extern volatile uint32_t en_seed_base;         /* the player's seed (saved: the pieces to come) */
extern volatile uint32_t en_track_ms;          /* time into the piece */
extern volatile uint32_t en_track_len_ms;      /* about how long it will run */
extern volatile uint8_t en_key, en_minor;      /* its key: pitch class; minor or major */
extern volatile uint8_t en_idiom, en_meter;    /* ID_*; beats a bar (3, 4; 4 in 12/8 with en_compound) */
extern volatile uint8_t en_compound;           /* 12/8 */
extern volatile uint8_t en_bpm;                /* its tempo */
extern volatile uint8_t en_chorus, en_nchorus; /* the chorus playing (1..), of how many (0: the opening or close) */
extern volatile uint8_t en_section;            /* the section's letter: 'A', 'B', 'I' (in), 'T' (the tag), 'E' */
extern volatile uint16_t en_chord_pcs;         /* the harmony now, as pitch classes (bit i) */
extern volatile uint8_t en_pedal;              /* the sustain pedal down */
extern volatile float en_trem;                 /* the tremolo now: -1 (left) .. 1 (right), times its depth */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock (the logs' times) */
extern volatile uint32_t en_notes_played;      /* notes struck since the start (tests) */
extern volatile uint32_t en_tracks_played;     /* pieces begun since the start (tests) */
extern volatile uint8_t en_voices;             /* voices sounding (tests: the polyphony) */
extern volatile float en_part_peak[4];         /* each mix part's level as it renders (tests: the stems) */

/* the note log, for the screen: each note struck, when, how hard, how fast it fades, and when it was damped.
 * A ring: en_log_w counts the notes ever logged; entry i is EN_LOG[i % EN_NLOG] */
#define EN_NLOG 128
typedef struct {
    uint32_t on, off;                          /* ms (en_now_ms); off 0: still ringing */
    uint16_t tau;                              /* its natural fade: ms to 1/e */
    uint8_t note, vel;                         /* MIDI note, 0..127 */
    uint8_t part;                              /* 0 the right hand, 1 the chords, 2 the bass, 3 the keys */
} en_logn_t;
extern volatile en_logn_t EN_LOG[EN_NLOG];
extern volatile uint32_t en_log_w;
/* the chord log: each harmony as it sounds (a ring of EN_NCH; en_ch_w counts them) */
#define EN_NCH 8
typedef struct {
    uint32_t on;                               /* ms */
    uint8_t root, type, bass;                  /* pitch classes; bass 0xFF: the root's */
} en_chl_t;
extern volatile en_chl_t EN_CHL[EN_NCH];
extern volatile uint32_t en_ch_w;
void en_chord_name(int root, int type, int bass, char *buf);   /* "Dm9", "G13", "C6/9", "F/A" (16 bytes) */

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a style's own settings (P_NSTYLE of them) */
int en_style_idiom(int i);
const char *en_idiom_name(int id);             /* "Ballad", "Neo-soul", ... */
void en_title(uint32_t seed, int idiom, char *buf);   /* a piece's title (lower case, 28 bytes) */
uint32_t en_track_rand(uint32_t base, uint32_t no);   /* piece no's seed from the player's */

enum { R_BASS, R_CHORD, R_MEL, R_FILL, R_PLAYER };   /* a note's part in the piece */
#ifdef EN_HOST
/* the tests' ear: every note as it is scheduled (bar, tick of 12 a beat, note, velocity 0..1, role, length) and
 * every harmony as it begins (its chord scale too) */
extern void (*en_dbg_note)(int bar, int tick, int note, float vel, int role, int dur_ticks);
extern void (*en_dbg_chord)(int bar, int tick, int root_pc, int type, int bass_pc, uint16_t pcs, uint16_t scale);
#endif
