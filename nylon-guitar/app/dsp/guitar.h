/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * NYLON GUITAR: ashtonwallen, 2026 */
/* The instrument: a solo classical guitar in a small, warm room, playing original pieces in the idioms of the Spanish
 * and Latin American repertoire by itself. Each "piece" comes from a seed and is played in one of seven idioms,
 * chosen by the style (preset):
 *
 *   PRELUDE   slow arpeggios (p-i-m-a) over open-string pedals, chord shapes moving under ringing open strings
 *   TREMOLO   a treble note repeated fast (a-m-i) as a slow singing tune, the thumb walking an arpeggio under it
 *   WALTZ     a slow 3/4 waltz: bass, then two soft chords; the Venezuelan kind trading 3/4 and 6/8 bars
 *   HABANERA  2/4: the habanera's long-short bass, a languid tune with triplets against it
 *   MILONGA   a slow milonga: the thumb in 3-3-2, a sighing tune; the bass takes the tune in the middle
 *   CHORO     a slow choro ballad: passing diminished chords, the bass's runs (baixarias) between phrases
 *   ETUDE     a classical study: periods to the dominant and home, a tune over an arpeggio, or in sixths
 *
 * The music is fingered as a guitarist would: real chord shapes from a table per key (open strings, barres, the
 * drop-D tuning for D, a capo now and then), one note at a time on each string, the right hand's p-i-m-a, rest
 * strokes on the tune, fretted notes stopped as the hand moves, open strings left ringing. Pieces open with the
 * accompaniment, play their sections, slow into a last chord rolled (now and then a rasgueado), and ring away with
 * a natural harmonic or two; a few seconds of quiet; the next.
 *
 *   STRING  a plucked nylon string: a delay line with a loss filter (Karplus-Strong), excited by a finger's
 *           flesh-and-nail pluck at a point along the string; vibrato on long notes; harmonics
 *   BODY    a cedar or spruce top's resonances, the open strings ringing in sympathy, finger squeaks on shifts
 *   ROOM    a small four-line room
 *
 * Mix: the tune, the inner arpeggio, the bass and the room each have a level (off .. +6 dB).
 *
 * Threads: en_render() runs in the audio interrupt. Everything else posts commands, which the render drains at
 * the start of a block; the state below marked (UI) is written by the render and only read elsewhere. Float only,
 * no libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 14

/* parameters: ranges in en_param_info(). The first ten are a style's own (each style keeps them as left);
 * Length and the four mix levels are global */
enum {
    P_TEMPO, P_DENSITY, P_TONE, P_RUBATO,             /* the piece page */
    P_DYN, P_VIB, P_RING, P_SQUEAK,                   /* the touch page */
    P_BODY, P_WIDTH,                                  /* the setup page */
    P_LENGTH,                                         /* how long a piece runs */
    P_MEL, P_ARP, P_BASS, P_ROOM,                     /* the mix page */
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
enum { ID_PRELUDE, ID_TREM, ID_WALTZ, ID_HAB, ID_MIL, ID_CHORO, ID_ETUDE, ID_N };
extern volatile uint8_t en_playing, en_phase, en_repeat_on;
extern volatile uint32_t en_track_no;          /* the piece playing (1, 2, ...) */
extern volatile uint32_t en_track_seed;        /* its seed: its title */
extern volatile uint32_t en_seed_base;         /* the player's seed (saved: the pieces to come) */
extern volatile uint32_t en_track_ms;          /* time into the piece */
extern volatile uint32_t en_track_len_ms;      /* about how long it will run */
extern volatile uint8_t en_key, en_minor;      /* its key as it sounds (capo included): pitch class; minor or major */
extern volatile uint8_t en_idiom, en_meter;    /* ID_*; beats a bar (2, 3, 4) */
extern volatile uint8_t en_bpm;                /* its tempo */
extern volatile uint8_t en_capo, en_dropd;     /* the capo's fret (0 none); the sixth string down to D */
extern volatile uint8_t en_section;            /* the section's letter: 'A', 'B', 'C', 'I' (in), 'E' (the close) */
extern volatile uint8_t en_pass, en_npass;     /* the time through the form (1..), of how many */
extern volatile uint16_t en_chord_pcs;         /* the harmony now, as pitch classes (bit i), as it sounds */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock (the logs' times) */
extern volatile uint32_t en_notes_played;      /* notes plucked since the start (tests) */
extern volatile uint32_t en_tracks_played;     /* pieces begun since the start (tests) */
extern volatile uint8_t en_voices;             /* voices sounding (tests: the polyphony) */
extern volatile float en_part_peak[4];         /* each mix part's level as it renders (tests: the stems) */

/* the note log, for the screen: each note plucked, where (string and fret), when, how hard, how fast it fades, and
 * when it was stopped. A ring: en_log_w counts the notes ever logged; entry i is EN_LOG[i % EN_NLOG] */
#define EN_NLOG 96
typedef struct {
    uint32_t on, off;                          /* ms (en_now_ms); off 0: still ringing */
    uint16_t tau;                              /* its natural fade: ms to 1/e */
    uint8_t note, vel;                         /* MIDI note, 0..127 */
    uint8_t str, fret;                         /* string 0 (the sixth, low) .. 5 (the first); 6 the keys. Fret from
                                                * the capo (0: open, or at the capo) */
    uint8_t part;                              /* 0 the tune, 1 the arpeggio, 2 the bass, 3 the keys */
    uint8_t harm;                              /* a natural harmonic (the fret is where it is touched) */
} en_logn_t;
extern volatile en_logn_t EN_LOG[EN_NLOG];
extern volatile uint32_t en_log_w;
/* the chord log: each harmony as it sounds (a ring of EN_NCH; en_ch_w counts them), with its shape */
#define EN_NCH 8
typedef struct {
    uint32_t on;                               /* ms */
    uint8_t root, type, bass;                  /* pitch classes as they sound; bass 0xFF: the root's */
    int8_t fret[6];                            /* the shape: each string's fret from the capo, -1 not played */
} en_chl_t;
extern volatile en_chl_t EN_CHL[EN_NCH];
extern volatile uint32_t en_ch_w;
void en_chord_name(int root, int type, int bass, char *buf);   /* "Em", "B7", "Cmaj7/E", "F#m7b5" (16 bytes) */
extern volatile uint8_t en_spell;              /* the piece's key names its notes with sharps (1), flats (2) or as
                                                * EN_NOTE_NAME (0) */

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a style's own settings (P_NSTYLE of them) */
int en_style_idiom(int i);
const char *en_idiom_name(int id);             /* "Prelude", "Tremolo", ... */
void en_title(uint32_t seed, int idiom, char *buf);   /* a piece's title (lower case, 28 bytes) */
uint32_t en_track_rand(uint32_t base, uint32_t no);   /* piece no's seed from the player's */

enum { R_BASS, R_ARP, R_MEL, R_RUN, R_PLAYER };   /* a note's part in the piece (R_RUN: the bass's runs) */
#ifdef EN_HOST
/* the tests' ear: every note as it is scheduled (bar, tick of 12 a beat, note, velocity 0..1, role, length, string)
 * and every harmony as it begins (its notes and its scale) */
extern void (*en_dbg_note)(int bar, int tick, int note, float vel, int role, int dur_ticks, int str);
extern void (*en_dbg_chord)(int bar, int tick, int root_pc, int type, int bass_pc, uint16_t pcs, uint16_t scale,
                            const int8_t *fret);
/* the shape tables: every chord every key's progressions ask for, checked (the tests): returns the number of
 * problems and prints them */
int en_check_tables(void);
#endif
