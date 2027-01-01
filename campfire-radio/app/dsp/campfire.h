/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * CAMPFIRE RADIO: ashtonwallen, 2026 */
/* The instrument: a few guitars playing Saharan desert blues by themselves, with a bass, a calabash, handclaps, a hand
 * drum and, in some presets, a light kit. Each piece takes one written song (cf_songs.c) of the preset's own list, in
 * one of its keys, over one of its rhythms.
 *
 *   STRING  plucked strings: a delay line with a loss filter. A finger hammered on or pulled off moves the line's
 *           length and taps it, so the note goes on without a new pluck; a bend moves it slowly
 *   AMP     one to each guitar: a small amp that starts to break up when it is played hard (Edge), its speaker; or, in
 *           the acoustic presets, a steel-string guitar's body
 *   SPRING  the amps' spring, and a small room round everyone
 *   SKINS   a sine or two falling to their note (calabash, hand drum, kick), struck wood, hands, filtered noise
 *   FIRE    low soft noise that swells and sinks. Off until it is turned up
 *
 * Mix: the lead guitar, the rhythm guitars, the bass and the drums each have a level (off .. +6 dB).
 *
 * Threads: en_render() runs in the audio interrupt. Everything else posts commands, which the render drains at
 * the start of a block; the state below marked (UI) is written by the render and only read elsewhere. Float only,
 * no libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 14

/* parameters: ranges in en_param_info(). The first nine are a preset's own (each keeps them as left); the fire, Length
 * and the four mix levels are global */
enum {
    P_TEMPO, P_FULL, P_LOPE, P_DYN,                   /* the song page */
    P_TONE, P_EDGE, P_ANS, P_BEND,                    /* the guitars page */
    P_ROOM, P_FIRE, P_LENGTH,                         /* the camp page */
    P_LEAD, P_RHY, P_BASS, P_PERC,                    /* the mix page */
    P_NPARAMS
};
#define P_NSTYLE P_FIRE                        /* the ones a preset keeps */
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
enum { KD_ONE, KD_BAND, KD_ACOUSTIC, KD_N };   /* one guitar; electric guitars and drums; acoustic guitars */
extern volatile uint8_t en_playing, en_phase, en_repeat_on;
extern volatile uint32_t en_track_no;          /* the piece playing (1, 2, ...) */
extern volatile uint32_t en_track_seed;        /* its seed */
extern volatile uint32_t en_seed_base;         /* the player's seed (the pieces to come) */
extern volatile uint32_t en_track_ms;          /* time into the piece */
extern volatile uint32_t en_track_len_ms;      /* about how long it will run */
extern volatile uint8_t en_key, en_major;      /* its key: a pitch class; major */
extern volatile uint8_t en_tune;               /* which written song */
extern volatile uint8_t en_bpm;                /* its tempo */
extern volatile uint8_t en_look;               /* the preset's sky (the piece playing) */
extern volatile uint8_t en_section;            /* 'I' intro, 'A' the verse, 'B' the answering tune, 'R' the riff alone,
                                                * 'G' a solo, 'H' a high one, 'K' the break, 'E' the close */
extern volatile uint16_t en_chord_pcs;         /* the harmony now, as pitch classes (bit i) */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock (the logs' times) */
extern volatile uint32_t en_notes_played;      /* notes since the start (tests) */
extern volatile uint32_t en_tracks_played;     /* pieces begun since the start (tests) */
extern volatile uint8_t en_voices;             /* voices sounding (tests: the polyphony) */
extern volatile float en_part_peak[4];         /* each mix part's level as it renders (tests: the stems; the screen) */

/* the note log, for the screen: every note as it sounds: who, when, how long. A ring: en_log_w counts the notes ever
 * logged; entry i is EN_LOG[i % EN_NLOG] */
enum { L_LEAD, L_ANS, L_RIFF, L_THUMB, L_CHOP, L_BASS, L_CALA, L_DRUM, L_CLAP, L_SHAK, L_KIT, L_KEYS, L_N };
#define EN_NLOG 128
typedef struct {
    uint32_t on;                               /* ms (en_now_ms) */
    uint16_t len;                              /* ms */
    uint8_t lane, note, vel, x;                /* L_*; MIDI note (or which drum); 0..127; 1: not picked */
} en_logn_t;
extern volatile en_logn_t EN_LOG[EN_NLOG];
extern volatile uint32_t en_log_w;
extern volatile uint8_t en_ch_root, en_ch_minor;   /* the chord now */
void en_chord_name(int root, int minor, char *buf);   /* "G", "Am" (12 bytes) */

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a preset's own settings (P_NSTYLE of them) */
int en_style_kind(int i);                      /* KD_* */
const char *en_kind_name(int kind);            /* "One guitar", ... */
int en_ntunes(void);
const char *en_tune_title(int t);
uint32_t en_track_rand(uint32_t base, uint32_t no);   /* piece no's seed from the player's */

#ifdef EN_HOST
/* the tests' ear: every note as it is scheduled (bar, tick of 48 a bar, lane, note, velocity 0..1, length in ticks,
 * how it is played: ORN_*) and every bar's harmony (its notes and the song's scale) */
enum { ORN_NONE, ORN_HAMMER, ORN_PULL, ORN_SLUR, ORN_BEND, ORN_SLIDE };
extern void (*en_dbg_note)(int bar, int tick, int lane, int note, float vel, int dur, int orn);
extern void (*en_dbg_bar)(int bar, int root_pc, int minor, uint16_t pcs, uint16_t scale, int section, int ib);
int en_check_tunes(void);                      /* every written thing read: the number of problems */
int en_tune_note(int t, int part, int n, int *on, int *du, int *semi, uint16_t *pcs);
void en_dbg_play(int what, int guitar, int note, float vel, float sec);   /* one sound alone */
float en_dbg_level(void);                      /* the leveller: it works above 0.62 */
extern int en_force_tune;                      /* >= 0: every piece takes this song */
#endif
