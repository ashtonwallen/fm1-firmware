/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * HIGHLIFE VERANDA: ashtonwallen, 2026 */
/* The instrument: a Ghanaian highlife group playing original tunes by itself. Each piece takes one written tune
 * (hl_tunes.c) of the preset's own list, in one of its keys, over one of its grooves.
 *
 *   PALM   palm-wine: a picked steel-string guitar, a second for the tune, bass, claves or a bottle, shaker
 *   GUITAR a guitar band: picked, lead and muted guitars, bass, bell, congas, shaker, a light kit
 *   BAND   a dance band: the guitars, two or three horns with the tune, organ, bass, percussion
 *   MODAL  slower, home on a minor chord, the organ holding
 *   SIX    twelve-eight against four beats
 *
 *   STRING  plucked strings: a delay line with a loss filter (two on a steel-string: the string's two planes), the
 *           pick's place and the pickup's in the pluck; a soft amp, or a guitar's body
 *   HORNS   trumpet, saxophone, trombone: a band-limited saw through a low-pass that opens with the breath, formants
 *   ORGAN   drawbars in a table, a slow vibrato
 *   DRUMS   struck modes (claves, bell, bottle, congas, stick, kick) and filtered noise (shaker, hat)
 *   ROOM    a small four-line room and one short echo
 *
 * Mix: the guitars, the bass, the percussion and the band (horns and organ) each have a level (off .. +6 dB).
 *
 * Threads: en_render() runs in the audio interrupt. Everything else posts commands, which the render drains at
 * the start of a block; the state below marked (UI) is written by the render and only read elsewhere. Float only,
 * no libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 14

/* parameters: ranges in en_param_info(). The first ten are a preset's own (each keeps them as left); Length and the
 * four mix levels are global */
enum {
    P_TEMPO, P_FULL, P_TONE, P_SWAY,                  /* the tune page */
    P_LEAD, P_ANS, P_SLIDE, P_DYN,                    /* the players page */
    P_ROOM, P_ECHO,                                   /* the veranda page */
    P_LENGTH,                                         /* how long a piece runs */
    P_GTR, P_BASS, P_PERC, P_BAND,                    /* the mix page */
    P_NPARAMS
};
#define P_NSTYLE P_LENGTH                      /* the ones a preset keeps */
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
void en_style(int i);                          /* a preset: from the next piece */
void en_play(int on);                          /* playing / resting */
void en_skip(void);                            /* a quick fade and on to the next piece */
void en_repeat(int on);                        /* the piece plays on, no next one */
void en_track(uint32_t no, uint32_t seed);     /* where the player is: the next piece starts from no + 1 */
void en_note(int note, int vel);               /* keys played along (vel 0: off) */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { PH_INTRO, PH_BODY, PH_END, PH_GAP };    /* a piece: its opening, its body, its close, the quiet after */
enum { KD_PALM, KD_GUITAR, KD_BAND, KD_MODAL, KD_SIX, KD_N };
extern volatile uint8_t en_playing, en_phase, en_repeat_on;
extern volatile uint32_t en_track_no;          /* the piece playing (1, 2, ...) */
extern volatile uint32_t en_track_seed;        /* its seed */
extern volatile uint32_t en_seed_base;         /* the player's seed (the pieces to come) */
extern volatile uint32_t en_track_ms;          /* time into the piece */
extern volatile uint32_t en_track_len_ms;      /* about how long it will run */
extern volatile uint8_t en_key;                /* its key: a pitch class (major) */
extern volatile uint8_t en_tune, en_six;       /* which written tune; 12/8 */
extern volatile uint8_t en_bpm;                /* its tempo */
extern volatile uint8_t en_cloth;              /* the preset's cloth (the piece playing) */
extern volatile uint8_t en_section;            /* 'I' intro, 'A' the tune, 'B' its chorus, 'G' a guitar chorus, 'K' the
                                                * break, 'H' the horns (or the guitars trading), 'E' the close */
extern volatile uint16_t en_chord_pcs;         /* the harmony now, as pitch classes (bit i) */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock (the logs' times) */
extern volatile uint32_t en_bar_on, en_bar_ms; /* the bar playing: when it began, how long it is */
extern volatile uint32_t en_bar_no;            /* bars since the start: the weaver's picks */
extern volatile uint32_t en_notes_played;      /* notes since the start (tests) */
extern volatile uint32_t en_tracks_played;     /* pieces begun since the start (tests) */
extern volatile uint8_t en_voices;             /* voices sounding (tests: the polyphony) */
extern volatile float en_part_peak[4];         /* each mix part's level as it renders (tests: the stems) */

/* the note log, for the screen: every note as it sounds: which thread, when, how long. A ring: en_log_w counts the
 * notes ever logged; entry i is EN_LOG[i % EN_NLOG] */
enum { L_BELL, L_PICK, L_BASS, L_LEAD, L_DRUM, L_MUTE, L_HORN, L_ORGAN, L_SHAKER, L_KEYS, L_N };
#define EN_NLOG 256
typedef struct {
    uint32_t on;                               /* ms (en_now_ms) */
    uint16_t len;                              /* ms */
    uint8_t lane, note, vel, x;                /* L_*; MIDI note, 0..127; its place in the lane (a string, a drum) */
} en_logn_t;
extern volatile en_logn_t EN_LOG[EN_NLOG];
extern volatile uint32_t en_log_w;
/* the chord log: each harmony as it sounds (a ring of EN_NCH; en_ch_w counts them); bar: it opens a bar */
#define EN_NCH 16
typedef struct {
    uint32_t on;                               /* ms */
    uint8_t root, type, bar;
} en_chl_t;
extern volatile en_chl_t EN_CHL[EN_NCH];
extern volatile uint32_t en_ch_w;
void en_chord_name(int root, int type, char *buf);   /* "G", "A7", "Cm" (12 bytes) */

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a preset's own settings (P_NSTYLE of them) */
int en_style_kind(int i);                      /* KD_* */
int en_style_horns(int i);                     /* how many horns it has, 0..3 */
const char *en_kind_name(int kind);            /* "Palm-wine", "Dance band", ... */
int en_ntunes(void);
const char *en_tune_title(int t);
uint32_t en_track_rand(uint32_t base, uint32_t no);   /* piece no's seed from the player's */

#ifdef EN_HOST
/* the tests' ear: every note as it is scheduled (bar, tick of 48 a bar, lane, note, velocity 0..1, length in ticks,
 * its place in the lane) and every harmony as it begins (its notes and its scale) */
extern void (*en_dbg_note)(int bar, int tick, int lane, int note, float vel, int dur, int x);
extern void (*en_dbg_chord)(int bar, int tick, int root_pc, int type, uint16_t pcs, uint16_t scale, int section, int ib);
int en_check_tunes(void);                      /* every written thing read: the number of problems */
int en_tune_note(int t, int part, int n, int *on, int *du, int *semi, uint16_t *pcs);
void en_dbg_play(int what, int guitar, int note, float vel, float sec);   /* one sound alone */
float en_dbg_level(void);                      /* the leveller: it works above 0.62 */
extern int en_force_tune;                      /* >= 0: every piece takes this tune */
#endif
