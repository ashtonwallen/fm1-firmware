/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * LONG STRAIGHT ROAD: ashtonwallen, 2026 */
/* The instrument: a 1970s motorik group that never lets go of the beat. Seventeen written pieces (road_songs.c), each
 * with its own chords, guitar shapes and tunes. A piece lasts 12 to 20 minutes: its parts arrive one at a time, every
 * eight or sixteen bars one thing opens, moves or leaves, and two or three times the whole thing lifts (road_band.c).
 *
 *   CHIME     a clean electric guitar: six strings, picked figures on open shapes, a slow chorus
 *   LEAD      a second guitar: long notes, slides, from a clean bowed sound to fuzz, sometimes in harmony
 *   ORGAN     a transistor organ through a slow rotary speaker that speeds up when the music lifts
 *   SEQUENCER an analogue synth's ostinato, its filter opening over minutes
 *   TUNE      a flute-like voice or a soft synth, for the simple tunes that answer the guitar
 *   BASS      an electric bass with a pick, or a synth bass
 *   DRUMS     the one beat: kick, dry snare, straight hats, ride cymbal for the lifts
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
    P_TEMPO, P_TUNES, P_FUZZ, P_LAYERS,               /* the road page */
    P_TONE, P_ECHO, P_ROOM, P_WARMTH,                 /* the sound page */
    P_WIDTH,                                          /* the setup page ... */
    P_LENGTH, P_KEYS,                                 /* ... how long a piece runs, the keys' sound */
    P_GUITAR, P_ORGSEQ, P_BASS, P_DRUMS,              /* the mix page: dB, MIX_OFF .. 6 */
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
void en_on(void);                              /* on to the piece's next part, from the next bar */
void en_hold(int on);                          /* the part playing stays until let go */
void en_track(uint32_t no, uint32_t seed);     /* where the set is: the next piece starts from no + 1 */
void en_note(int note, int vel);               /* keys played along (vel 0: off) */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { PH_BODY, PH_END, PH_GAP };              /* a piece: its parts, its last chord, the break after it */
enum { S_START, S_ROAD, S_TUNE, S_LIFT, S_OPEN, S_OUT, S_END, S_GAP, S_N };   /* its parts */
enum { HIT_KICK, HIT_SNARE, HIT_HAT, HIT_CHIME, HIT_SEQ, HIT_BASS, HIT_LEAD, HIT_TUNE, NHITS };
enum { LY_DRUMS, LY_BASS, LY_CHIME, LY_ORGAN, LY_SEQ, LY_LEAD, LY_TUNE, LY_RIDE, NLY };
#define EN_MAXSC 40
extern volatile uint8_t en_playing, en_phase, en_hold_on;
extern volatile uint32_t en_track_no;          /* the piece playing (1, 2, ...) */
extern volatile uint32_t en_seed_base;         /* the set's seed (saved: the pieces to come) */
extern volatile uint32_t en_track_ms;          /* time into the piece */
extern volatile uint32_t en_track_len_ms;      /* about how long it will run */
extern volatile uint8_t en_song;               /* which written piece */
extern volatile uint8_t en_key, en_minor;      /* its key (pitch class), whether it is minor */
extern volatile uint8_t en_bpm;                /* its tempo */
extern volatile uint8_t en_half;               /* the beat: 0 motorik, 1 half speed, 2 none */
extern volatile uint8_t en_section;            /* S_*: where it is */
extern volatile uint8_t en_nsc, en_sc;         /* how many parts, which one now */
extern volatile uint8_t en_sckind[EN_MAXSC], en_sclen[EN_MAXSC];   /* each one's kind (S_*), length (8-bar units) */
extern volatile uint16_t en_pos;               /* where in the piece, 0..65535 */
extern volatile uint16_t en_chord_pcs;         /* the harmony now, as pitch classes (bit i) */
extern volatile uint8_t en_layer[NLY];         /* each layer: in (1) or out (0) */
extern volatile uint8_t en_hits[NHITS];        /* counts, each part's strokes (the screen's animation) */
extern volatile float en_lead_pitch, en_tune_pitch;   /* the pitch sounding now (a MIDI note), its slides and all */
extern volatile float en_lead_amp, en_tune_amp;       /* ... and how loud, 0..1 */
extern volatile uint32_t en_beats;             /* beats since the start (half notes' worth too: a count) */
extern volatile float en_beat_pos;             /* where in the beat, 0..1 */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock */
extern volatile uint32_t en_notes_played;      /* notes struck since the start (tests) */
extern volatile uint32_t en_tracks_played;     /* pieces begun since the start (tests) */

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a preset's own settings (P_NSTYLE of them) */
int en_style_look(int i);                      /* its light and land on the screen (0..5) */
const char *en_section_name(int s);
int en_nsongs(void);
const char *en_title(int song);
uint32_t en_track_rand(uint32_t base, uint32_t no);  /* piece no's seed from the set's */

enum { R_CHIME, R_LEAD, R_HARM, R_ORGAN, R_SEQ, R_TUNE, R_BASS, R_DRUM, R_PLAYER, R_N };   /* a note's part */
#ifdef EN_HOST
/* the tests' ear: every note as it is scheduled (bar, sixteenth, note, velocity 0..1, role, length in sixteenths; a
 * drum's note is its letter), every chord, the arrangement's marks */
extern void (*en_dbg_note)(int bar, int step, int note, float vel, int role, int len);
extern void (*en_dbg_chord)(int bar, const char *name, int root, uint16_t pcs);
extern void (*en_dbg_mark)(int bar, int part, int section, int unit, const char *what);
extern int en_dbg_only, en_dbg_fast;
int en_check_songs(int verbose);               /* every written bar adds up, every note fits its chord: the faults */
void en_force(int song, int map);              /* this piece, this plan, whatever the seed says (-1: as it comes) */
int en_nmaps(void);
const char *en_map_name(int m);
extern int en_map_now;
#endif
