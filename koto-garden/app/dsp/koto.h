/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * KOTO GARDEN: ashtonwallen, 2026 */
/* The instrument: a solo koto of thirteen strings beside a garden, playing original pieces by itself. Each piece comes
 * from a seed: a season, a tuning that suits it, a hand-written tune (string numbers and presses, as koto notation has
 * them) and a form, chosen by the style (preset):
 *
 *   SONG   a quiet lyrical song: a short opening, a verse, the verse adorned, a middle part, the verse again
 *   DAN    a set of variations in the manner of the danmono: one theme, played plainly, then with octave pairs,
 *          syncopation, a pedal string and filled-in notes, the pace rising by a step at each dan, the last one slowing
 *   FLOW   a modern flowing piece: the left hand's arpeggios under a long singing tune
 *   FREE   an unmeasured prelude: gestures with silence between them
 *
 * The strings are tuned once a piece (hirajoshi, kumoi, in, yo, or a gentle major) and only ever sound their own
 * pitch, or a press of the left hand above it. Presses after the pluck, pulls, vibrato, falling kororin figures,
 * glissandi and octave pairs are placed where a player would put them; a string rings until it is plucked again or
 * stilled. Phrases end in ma: a rest in which the strings die away.
 *
 *   STRING  a delay line with a loss filter (Karplus-Strong), struck near the bridge by an ivory pick; bends in the
 *           string itself
 *   BODY    five resonances of a long paulownia box
 *   ROOM    an open room; beyond it the garden: a brook, birds, bell crickets or wind, by season
 *
 * Mix: the melody, the low strings, the flourishes and the garden (room and outdoors) each have a level (off .. +6 dB).
 *
 * Threads: en_render() runs in the audio interrupt. Everything else posts commands, which the render drains at the
 * start of a block; the state below marked (UI) is written by the render and only read elsewhere. Float only, no libm:
 * fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 14
#define EN_NSTR 13

/* parameters: ranges in en_param_info(). The first ten are a style's own (each style keeps them as left); Length and
 * the four mix levels are global */
enum {
    P_TEMPO, P_FULL, P_TONE, P_MA,                    /* the piece page */
    P_DYN, P_BEND, P_YURI, P_RING,                    /* the hands page */
    P_BODY, P_OUT,                                    /* the garden page */
    P_LENGTH,                                         /* how long a piece runs */
    P_MEL, P_LOW, P_FLO, P_GARDEN,                    /* the mix page */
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
enum { ID_SONG, ID_DAN, ID_FLOW, ID_FREE, ID_N };
enum { TU_HIRA, TU_KUMOI, TU_IN, TU_YO, TU_MAJ, TU_N };
extern volatile uint8_t en_playing, en_phase, en_repeat_on;
extern volatile uint32_t en_track_no;          /* the piece playing (1, 2, ...) */
extern volatile uint32_t en_track_seed;        /* its seed: its title */
extern volatile uint32_t en_seed_base;         /* the player's seed (saved: the pieces to come) */
extern volatile uint32_t en_track_ms;          /* time into the piece */
extern volatile uint32_t en_track_len_ms;      /* about how long it will run */
extern volatile uint8_t en_key;                /* the pitch class it comes to rest on */
extern volatile uint8_t en_tuning, en_season;  /* TU_*; 0 spring .. 3 winter */
extern volatile uint8_t en_idiom, en_meter;    /* ID_*; beats a bar (3, 4; 0 unmeasured) */
extern volatile uint8_t en_bpm;                /* the tempo now */
extern volatile uint8_t en_section;            /* 'A', 'B', 'D' (a dan), 'G' (a gesture), 'K' (a link), 'I', 'E' */
extern volatile uint8_t en_pass, en_npass;     /* the part (1..), of how many */
extern volatile uint8_t en_str_note[EN_NSTR];  /* the tuning: each string's MIDI note, string 1 first */
extern volatile int8_t en_str_bend[EN_NSTR];   /* how far each string is bent now: 1/32 semitones */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock (the log's times) */
extern volatile uint32_t en_notes_played;      /* notes plucked since the start (tests) */
extern volatile uint32_t en_tracks_played;     /* pieces begun since the start (tests) */
extern volatile uint8_t en_voices;             /* voices sounding (tests) */
extern volatile float en_part_peak[4];         /* each mix part's level as it renders (tests: the stems) */

/* the note log, for the screen: a ring; en_log_w counts the notes ever logged; entry i is EN_LOG[i % EN_NLOG] */
#define EN_NLOG 96
typedef struct {
    uint32_t on, off;                          /* ms (en_now_ms); off 0: still ringing */
    uint16_t tau;                              /* its natural fade: ms to 1/e */
    uint8_t note, vel;                         /* MIDI note, 0..127 */
    uint8_t str;                               /* string 0 (the first, low) .. 12; 13 the keys */
    uint8_t part;                              /* 0 the melody, 1 the low strings, 2 a flourish, 3 the keys */
} en_logn_t;
extern volatile en_logn_t EN_LOG[EN_NLOG];
extern volatile uint32_t en_log_w;

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a style's own settings (P_NSTYLE of them) */
int en_style_idiom(int i);
const char *en_idiom_name(int id);             /* "Song", "Variations", ... */
const char *en_tuning_name(int t);             /* "hirajoshi", ... */
const char *en_season_name(int s);
void en_title(uint32_t seed, int season, char *buf);   /* a piece's title (lower case, 28 bytes) */
uint32_t en_track_rand(uint32_t base, uint32_t no);    /* piece no's seed from the player's */

enum { R_MEL, R_LOW, R_FLO, R_PLAYER };        /* a note's part in the piece: the mix parts, in order */
#ifdef EN_HOST
/* the tests' ear: every note as it is scheduled (bar, tick of 12 a beat, note as pressed, velocity, role, length,
 * string 1..13) and every bar as it begins */
extern void (*en_dbg_note)(int bar, float tick, int note, float vel, int role, float dur, int str, int press);
extern void (*en_dbg_bar)(int bar, int sec, int pass, int mode, int ticks, float bpm, float pause_s);
int en_check_tunes(void);                      /* every written tune: its bars add up, its strings exist: problems */
#endif
