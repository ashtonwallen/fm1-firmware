/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * STAKEOUT RADIO: ashtonwallen, 2027 */
/* The instrument: a 1970s studio band playing funk for crime films, one tune after another. Every tune is written by
 * hand (stake_tunes.c): its groove, its bass line, a theme, a middle part, a riff, a solo, a string line, brass hits.
 * stake_band.c arranges each one from a plan: it starts with the guitar or the drums, builds, drops back to the groove,
 * and ends together.
 *
 *   GROOVE    a wah-wah rhythm guitar, a clavinet, the electric piano's chords
 *   LEAD      whoever has the tune: a flute, the electric piano, a guitar in octaves, the strings or the brass
 *   BAND      the strings and the brass behind the tune
 *   RHYTHM    the electric bass, the drums, congas, shaker and tambourine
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
    P_TEMPO, P_PLAYERS, P_WAH, P_SWING,               /* the tune page */
    P_TONE, P_PHASER, P_ECHO, P_ROOM,                 /* the sound page */
    P_WIDTH,                                          /* the setup page ... */
    P_LENGTH, P_KEYS,                                 /* ... how long a tune runs, the keys' sound */
    P_GROOVE, P_LEAD, P_BAND, P_RHYTHM,               /* the mix page: dB, MIX_OFF .. 6 */
    P_NPARAMS
};
#define P_NSTYLE P_LENGTH                      /* the ones a preset keeps */
enum { KEYS_PIANO, KEYS_CLAV, KEYS_FLUTE, KEYS_GUITAR };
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
void en_style(int i);                          /* a preset: from the next tune */
void en_play(int on);                          /* playing / resting */
void en_skip(void);                            /* a short fade, the next tune */
void en_on(void);                              /* on to the tune's next part, from the next bar */
void en_hold(int on);                          /* the part playing stays until let go */
void en_track(uint32_t no, uint32_t seed);     /* where the set is: the next tune starts from no + 1 */
void en_note(int note, int vel);               /* keys played along (vel 0: off) */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { PH_BODY, PH_END, PH_GAP };              /* a tune: its parts, its last chord, the break after it */
enum { S_INTRO, S_THEME, S_BRIDGE, S_RIFF, S_BREAK, S_SOLO, S_FULL, S_LAST, S_END, S_GAP, S_N };   /* its parts */
enum { HIT_KICK, HIT_SNARE, HIT_HAT, HIT_CONGA, HIT_CRASH, HIT_BASS, HIT_GTR, HIT_CLAV, HIT_KEYS, HIT_LEAD, HIT_BRASS, NHITS };
enum { W_NONE, W_FLUTE, W_KEYS, W_GTR, W_STRINGS, W_BRASS, W_N };      /* who has the tune */
enum { KD_SLOW, KD_STRUT, KD_CHASE, KD_LOVE, KD_WAIT, KD_N };          /* the kinds of tune */
#define EN_MAXSC 24
extern volatile uint8_t en_playing, en_phase, en_hold_on;
extern volatile uint32_t en_track_no;          /* the tune playing (1, 2, ...) */
extern volatile uint32_t en_seed_base;         /* the set's seed */
extern volatile uint32_t en_track_ms;          /* time into the tune */
extern volatile uint32_t en_track_len_ms;      /* about how long it will run */
extern volatile uint8_t en_song;               /* which written tune */
extern volatile uint8_t en_kind;               /* its kind (KD_*) */
extern volatile uint8_t en_key, en_minor;      /* its key (pitch class), whether it is minor */
extern volatile uint8_t en_bpm;                /* its tempo */
extern volatile uint8_t en_section;            /* S_*: where it is */
extern volatile uint8_t en_nsc, en_sc;         /* how many parts, which one now */
extern volatile uint8_t en_sckind[EN_MAXSC], en_sclen[EN_MAXSC], en_scforce[EN_MAXSC];   /* each one's kind (S_*), bars, how big (0..4) */
extern volatile uint16_t en_pos;               /* where in the tune, 0..65535 */
extern volatile uint32_t en_phrase;            /* counts the phrases of four bars */
extern volatile float en_phrase_pos;           /* where in the phrase, 0..1 */
extern volatile uint16_t en_chord_pcs;         /* the harmony now, as pitch classes (bit i) */
extern volatile uint8_t en_hits[NHITS];        /* counts, each part's strokes (the screen's animation) */
extern volatile uint8_t en_who;                /* who has the tune (W_*) */
extern volatile float en_lead_pitch, en_lead_amp;    /* the tune's note now (a MIDI note), how loud, 0..1 */
extern volatile float en_strings;              /* how loud the strings are, 0..1 */
extern volatile float en_pedal;                /* the wah pedal, 0..1 */
extern volatile uint32_t en_beats;             /* beats since the start */
extern volatile float en_beat_pos;             /* where in the beat, 0..1 */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock */
extern volatile uint32_t en_notes_played;      /* notes struck since the start (tests) */
extern volatile uint32_t en_tracks_played;     /* tunes begun since the start (tests) */

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a preset's own settings (P_NSTYLE of them) */
int en_style_look(int i);                      /* its colours on the screen */
const char *en_section_name(int s);
const char *en_who_name(int w);                /* "Flute", "Electric piano", ... */
int en_nsongs(void);
const char *en_title(int song);
uint32_t en_track_rand(uint32_t base, uint32_t no);  /* tune no's seed from the set's */

enum { R_LEAD, R_SECOND, R_GTR, R_CLAV, R_KEYS, R_BASS, R_STRINGS, R_BRASS, R_DRUM, R_PERC, R_N };   /* a note's part */
#ifdef EN_HOST
/* the tests' ear: every note as it is scheduled (bar, sixteenth, note, velocity 0..1, role, length in sixteenths; a
 * drum's note is its letter), every chord, the arrangement's marks */
extern void (*en_dbg_note)(int bar, int step, int note, float vel, int role, int len);
extern void (*en_dbg_chord)(int bar, int step, const char *name, int root, uint16_t pcs, uint16_t scale);
extern void (*en_dbg_mark)(int bar, int part, int section, int unit, const char *what);
extern int en_dbg_only, en_dbg_fast;
extern double en_dbg_gr, en_dbg_frames;        /* what the leveller takes off, summed; the peak it is given */
extern float en_dbg_pre;
extern int en_dbg_lost;                         /* events there was no room for */
void en_dbg_hit(int c, float v);               /* one drum, struck now */
void en_dbg_lead(int who, int note, float vel, float sec, int orn);   /* one lead note */
void en_dbg_pad(const int *notes, int n, float vel, float sec);       /* the strings */
void en_dbg_brass(const int *notes, int n, float vel, float sec, int how);
void en_dbg_gtr(const char *pat, const char *wah, const int *notes, float bpm);    /* a bar of the rhythm guitar */
void en_dbg_clav(int note, float vel, float sec);
void en_dbg_keys(const int *notes, int n, float vel, float sec);
void en_dbg_bass(int note, float vel, float sec, int how);
int en_check_songs(int verbose);               /* every written bar adds up, every note fits its chord: the faults */
void en_force(int song, int plan);             /* this tune, this plan, whatever the seed says (-1: as it comes) */
int en_nplans(void);
const char *en_plan_name(int p);
int en_plan_kind(int p);                       /* the kinds it suits, a bit each (KD_*) */
int en_song_kind(int s);
#endif
