/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * LUTE BOOK: ashtonwallen, 2026 */
/* The instrument: a solo Renaissance lute in a panelled room, playing original pieces by itself. Each piece comes from
 * a seed and is one of six kinds, chosen by the style (preset):
 *
 *   PAVANE    a slow dance in four, three strains, each repeated with divisions
 *   GALLIARD  a quick dance in three, a hemiola into every cadence
 *   ALMAIN    a walking dance in four, two strains and their repeats
 *   FANTASIA  points of imitation: one voice proposes, the others answer
 *   GROUND    a bass that comes round, each time under new divisions
 *   SONG      a plain tune over plucked voices, a few verses
 *
 * The strains are written by hand in up to four real voices (book.h, from tools/book_src.py) and checked against the
 * rules of the style. The player picks strains, a key, an instrument and how each repeat is divided; the divisions
 * come from a small table of figures, one for each interval, and each is tested against the other voices before it is
 * played. A left hand is found for every chord: one note to a course, within a hand's stretch.
 *
 *   COURSE  gut strings in pairs (the first single, the basses with an octave string), plucked with the fingertips
 *   BODY    a light ribbed bowl: a small, slightly nasal set of resonances; open basses ringing in sympathy
 *   ROOM    a small panelled room
 *
 * Mix: the treble, the inner voices, the bass and the room each have a level (off .. +6 dB).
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
    P_DYN, P_GRACE, P_RING, P_ROLL,                   /* the touch page */
    P_COURSE, P_WIDTH,                                  /* the setup page */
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
enum { ID_PAVANE, ID_GALLIARD, ID_ALMAIN, ID_FANTASIA, ID_GROUND, ID_SONG, ID_N };
extern volatile uint8_t en_playing, en_phase, en_repeat_on;
extern volatile uint32_t en_track_no;          /* the piece playing (1, 2, ...) */
extern volatile uint32_t en_track_seed;        /* its seed: its title */
extern volatile uint32_t en_seed_base;         /* the player's seed (saved: the pieces to come) */
extern volatile uint32_t en_track_ms;          /* time into the piece */
extern volatile uint32_t en_track_len_ms;      /* about how long it will run */
extern volatile uint8_t en_key, en_minor;      /* its key as it sounds: pitch class; minor or major */
extern volatile uint8_t en_idiom, en_meter;    /* ID_*; beats a bar (3, 4) */
extern volatile uint8_t en_bpm;                /* its tempo */
extern volatile int8_t en_pitch;               /* the lute: semitones its first course is tuned from G4 */
extern volatile uint8_t en_section;            /* the strain's letter: 'A' .. 'D', 'I' (a few chords to begin) */
extern volatile uint8_t en_pass, en_npass;     /* the strain now (1..), of how many */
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
    uint16_t bar;                              /* the piece's bar, and the sixteenth in it, as written */
    uint8_t tick;
    uint8_t str, fret;                         /* course 0 (the first) .. 5, 6 .. 8 the basses below; 9 the keys */
    uint8_t part;                              /* 0 the treble, 1 the inner voices, 2 the bass, 3 the keys */
} en_logn_t;
extern volatile en_logn_t EN_LOG[EN_NLOG];
extern volatile uint32_t en_log_w;
/* the chord log: each harmony as it sounds (a ring of EN_NCH; en_ch_w counts them) */
#define EN_NCH 8
typedef struct {
    uint32_t on;                               /* ms */
    uint8_t root, type, bass;                  /* pitch classes as they sound; bass 0xFF: the root's */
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
const char *en_idiom_name(int id);             /* "Pavane", "Galliard", ... */
void en_title(uint32_t seed, int idiom, char *buf);   /* a piece's title (lower case, 28 bytes) */
uint32_t en_track_rand(uint32_t base, uint32_t no);   /* piece no's seed from the player's */

extern volatile uint16_t en_bar;               /* the piece's bar now (the tablature) */

#ifdef EN_HOST
/* the tests' ear: every note as it is scheduled (the piece's bar, sixteenth, voice 0 .. 3 treble alto tenor bass, note
 * on the lute, length in sixteenths, velocity, course, fret, off the beat by a grace or a roll) and every harmony */
extern void (*en_dbg_note)(int bar, int tick, int voice, int note, int dur, float vel, int course, int fret);
extern void (*en_dbg_chord)(int bar, int tick, int root_pc, int type, uint16_t scale);
extern int en_dbg_cut, en_dbg_drop;            /* notes stopped before their time by the hand; notes not reachable */
extern int en_dbg_thin, en_dbg_wide;           /* doubled inner notes left out; stretches over four frets */
extern int en_dbg_fast;                        /* no sound rendered: the notes only */
extern int en_dbg_seg;                         /* the strain being played (book.h) */
const char *en_dbg_form(void);                 /* the piece's plan, in words */
#endif
