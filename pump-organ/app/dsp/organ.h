/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * PUMP ORGAN: ashtonwallen, 2026 */
/* The instrument: a reed organ in an empty country church, played by someone who knows the hymnal. Each "piece"
 * comes from a seed and is played in one of five idioms, chosen by the style (preset):
 *
 *   HYMN       a hymn tune in four parts (soprano and bass as written, alto and tenor found as it plays): the
 *              organist gives out the last line, verses (the last one fuller, the octave coupler drawn), an amen
 *   SHAPE NOTE an old modal tune in open fifths and bare octaves, the singing-school way: verses, a bare close
 *   GOSPEL     a gospel hymn: the tune on top of block chords, a walking bass, passing chords and turnarounds
 *              while the tune holds
 *   VOLUNTARY  a free prelude: held chords over pedal points, a slow singing line above, sequences, a cadence
 *   AMENS      slow cadences one after another, each ringing into the room before the next
 *
 * A piece ends on its last chord held while the room rings; a few seconds of quiet; the next.
 *
 *   REEDS   free reeds: each note one or two ranks from band-limited tables (Diapason, Melodia, Dulciana), the
 *           octave coupler, the Sub-bass under the bass; slow speech, brighter with more wind
 *   WIND    the bellows: the player treads, a reservoir fills and sags as chords draw on it, the pressure swells
 *           with the music; the Vox Humana's fan; wind noise, the treadles and the keys' clatter
 *   ROOM    a long, plain church room (a four-line FDN after a pre-delay)
 *
 * Threads: en_render() runs in the audio interrupt. Everything else posts commands, which the render drains at the
 * start of a block; the state below marked (UI) is written by the render and only read elsewhere. Float only, no
 * libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 13

/* parameters: ranges in en_param_info(). The first ten are a style's own (each style keeps them as left); Length
 * and the mix are the player's */
enum {
    P_TEMPO, P_STOPS, P_BELLOWS, P_ROOM,              /* the piece page */
    P_TREM, P_SUB, P_COUPLER, P_RUBATO,               /* the wind page */
    P_AGE, P_WIDTH,                                   /* the setup page */
    P_LENGTH,                                         /* how long a piece runs (global) */
    P_TUNE, P_INNER, P_BASS, P_AIR,                   /* the mix (global): 0 off, 80 as designed, 100 +6 dB */
    P_NPARAMS
};
#define P_NSTYLE P_LENGTH                      /* the ones a style keeps */
#define MIX_DEF 80
typedef struct {
    const char *name;
    int16_t lo, hi, def;
} en_param_t;
const en_param_t *en_param_info(int i);
void en_param_text(int i, int v, char *buf);   /* the value as the screen shows it (12 bytes) */

extern const char *const EN_NOTE_NAME[12];

/* the registrations (P_STOPS): which stops each draws (bit S_*) and its name */
enum { S_DIA, S_MEL, S_DUL, S_VOX, S_SUB, S_CPL, S_N };
#define EN_NREG 7
uint8_t en_reg_stops(int reg);                 /* the stops a registration draws (S_DIA, S_MEL, S_DUL bits) */
extern const char *const EN_STOP_NAME[S_N];

/* commands (main loop -> render) */
void en_init(void);
void en_set(int param, int value);
void en_style(int i);                          /* a style: from the next piece */
void en_play(int on);                          /* playing / resting */
void en_skip(void);                            /* a quick close and on to the next piece */
void en_repeat(int on);                        /* the piece plays on, no next one */
void en_track(uint32_t no, uint32_t seed);     /* where the player is: the next piece starts from no + 1 */
void en_note(int note, int vel);               /* keys played along (vel 0: off) */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { PH_INTRO, PH_BODY, PH_END, PH_GAP };    /* a piece: its opening, its body, its close, the quiet after */
enum { ID_HYMN, ID_SHAPE, ID_GOSPEL, ID_VOLUNTARY, ID_AMEN, ID_N };
extern volatile uint8_t en_playing, en_phase, en_repeat_on;
extern volatile uint32_t en_track_no;          /* the piece playing (1, 2, ...) */
extern volatile uint32_t en_track_seed;        /* its seed: its title */
extern volatile uint32_t en_seed_base;         /* the player's seed (saved: the pieces to come) */
extern volatile uint32_t en_track_ms;          /* time into the piece */
extern volatile uint32_t en_track_len_ms;      /* about how long it will run */
extern volatile uint8_t en_key, en_mode;       /* its key: pitch class; its mode (en_mode_name) */
extern volatile uint8_t en_idiom, en_meter;    /* ID_*; beats a bar */
extern volatile uint8_t en_bpm;                /* its tempo */
extern volatile uint8_t en_verse;              /* the verse playing (1..), 0 in the giving out, the amen, a voluntary */
extern volatile uint16_t en_chord_pcs;         /* the harmony now, as pitch classes (bit i) */
extern volatile uint8_t en_chord_root;         /* its root (pitch class) */
extern volatile uint8_t en_stops;              /* the stops drawn now (bit S_*), the piece's own included */
extern volatile float en_wind;                 /* the wind's pressure, 0..1.2 (1: steady) */
extern volatile float en_reservoir;            /* the reservoir's fill, 0..1 */
extern volatile float en_treadle;              /* the treadles: -1 left down .. 1 right down */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock (the note log's times) */
extern volatile uint32_t en_notes_played;      /* notes struck since the start (tests) */
extern volatile uint32_t en_tracks_played;     /* pieces begun since the start (tests) */
extern volatile uint8_t en_voices;             /* voices sounding (tests: the polyphony) */

/* the note log, for the screen: each note struck, when, its part, and when it was let go. A ring: en_log_w counts
 * the notes ever logged; entry i is EN_LOG[i % EN_NLOG] */
#define EN_NLOG 96
typedef struct {
    uint32_t on, off;                          /* ms (en_now_ms); off 0: still held */
    uint8_t note, role;                        /* MIDI note; its part (R_*) */
    uint8_t key, mode;                         /* the key and mode it was played in (the staff's spelling) */
} en_logn_t;
extern volatile en_logn_t EN_LOG[EN_NLOG];
extern volatile uint32_t en_log_w;

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a style's own settings (P_NSTYLE of them) */
int en_style_idiom(int i);
const char *en_idiom_name(int id);             /* "Hymn", "Shape note", ... */
const char *en_mode_name(int m);               /* "major", "minor", "Dorian", ... */
const char *en_key_name(int key, int mode);    /* "Db" (major), "C#" (minor): the usual spelling */
int en_key_flats(int key, int mode);           /* its signature in flats (else sharps or none) */
void en_title(uint32_t seed, int idiom, char *buf);   /* a piece's title (28 bytes) */
uint32_t en_track_rand(uint32_t base, uint32_t no);   /* piece no's seed from the player's */
float en_mix_gain(int v);                      /* a mix level (0..100) as a gain */

enum { R_BASS, R_INNER, R_TUNE, R_PLAYER };   /* a note's part in the piece */
#ifdef EN_HOST
/* the tests' ear: every note as it is scheduled (bar, tick of 12 a beat, note, role, length in ticks) and every
 * harmony as it begins */
extern void (*en_dbg_note)(int bar, int tick, int note, int role, int dur_ticks);
extern void (*en_dbg_chord)(int bar, int tick, int root_pc, uint16_t pcs);
/* the four parts as they are chosen (soprano, alto, tenor, bass), a chord at a time; fl bit 0: the style's open
 * fifths (shape note); bit 1: a phrase's first chord (after a breath) */
extern void (*en_dbg_satb)(int bar, int tick, const int *satb, int fl);
/* the tunes' phrases as the player parses them: how many; phrase i's steps (-1 past the end, -2 unparsed, -3 out of
 * range), its kind (0 hymn, 1 shape note, 2 amen), metre, length in eighths and parallel fifths or octaves between
 * the outer parts */
int en_dbg_phrases(void);
int en_dbg_phrase(int i, int *kind, int *meter, int *eighths, int *outer_par);
#endif
