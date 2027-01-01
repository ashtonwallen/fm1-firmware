/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * SLOW JAM RADIO: ashtonwallen, 2027 */
/* The instrument: a small studio band playing one slow song after another. Each song is written out (jam_songs.c):
 * an opening, a verse, a build, a chorus, a bridge and a close, with their chords, the tune and the answers in its
 * gaps. A seed picks the song from the preset's list, its key and the order of its sections (jam_band.c).
 *
 *   LEAD     a gliding synth that sings the tune: a talkbox (a bright wave through a moving mouth), a soft saw or a
 *            round whistle; two more of it behind the chorus; a clean electric guitar or a nylon one
 *   KEYS     an electric piano (a glassy one, a warm tine, a dark one) through a chorus or a tremolo, and a pad
 *   BASS     a deep synth bass, one note at a time, that slides between tied notes
 *   DRUMS    a drum machine: a long kick, snaps, a rim or a clap, hats with the odd triplet roll, a shaker, congas,
 *            bar chimes before a chorus
 *   SPACE    a tempo echo from side to side, an eight-line room, a stereo chorus
 *
 * Everything but the drums runs at half the sample rate.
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
    P_TEMPO, P_BEAT, P_TONE, P_GLIDE,                 /* the play page */
    P_ECHO, P_ROOM, P_SWING, P_CHORUS,                /* the sound page */
    P_WIDTH,                                          /* the setup page ... */
    P_LENGTH, P_KEYS,                                 /* ... how long a song runs, the keys' sound */
    P_MLEAD, P_MKEYS, P_MBASS, P_MDRUMS,              /* the mix page: dB, MIX_OFF .. 6 */
    P_NPARAMS
};
#define P_NSTYLE P_LENGTH                        /* the ones a preset keeps */
typedef struct {
    const char *name;
    int16_t lo, hi, def;
} en_param_t;
const en_param_t *en_param_info(int i);
void en_param_text(int i, int v, char *buf);     /* the value as the screen shows it (12 bytes) */
float en_mix_gain(int v);                        /* a mix level's gain (0 at MIX_OFF) */

extern const char *const EN_NOTE_NAME[12];

/* commands (main loop -> render) */
void en_init(void);
void en_set(int param, int value);
void en_style(int i);                            /* a preset: from the next song */
void en_play(int on);                            /* playing / resting */
void en_skip(void);                              /* a short fade, the next song */
void en_repeat(int on);                          /* the song goes round again instead of ending */
void en_track(uint32_t no, uint32_t seed);       /* where the set is: the next song starts from no + 1 */
void en_note(int note, int vel);                 /* keys played along (vel 0: off) */
void en_panic(void);                             /* everything quiet, now */

/* the render (audio ISR): n stereo frames (even), 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { PH_BODY, PH_END, PH_GAP };                /* a song: its sections, its last chord, the break after it */
enum { S_INTRO, S_VERSE, S_BUILD, S_CHORUS, S_BRIDGE, S_OUT, S_END, S_GAP, S_N };   /* the sections */
enum { HIT_KICK, HIT_SNAP, HIT_HAT, HIT_PERC, HIT_LEAD, HIT_GTR, HIT_KEYS, HIT_BASS, HIT_PAD, NHITS };
#define EN_MAXSEC 24
extern volatile uint8_t en_playing, en_phase, en_repeat_on;
extern volatile uint32_t en_track_no;            /* the song playing (1, 2, ...) */
extern volatile uint32_t en_seed_base;           /* the set's seed (the songs to come) */
extern volatile uint32_t en_track_ms;            /* time into the song */
extern volatile uint32_t en_track_len_ms;        /* about how long it will run */
extern volatile uint8_t en_tune;                 /* which written song */
extern volatile uint8_t en_key, en_mode;         /* its key now (pitch class), its mode (MODE_*) */
extern volatile uint8_t en_bpm;                  /* its tempo */
extern volatile uint8_t en_section;              /* S_*: where it is */
extern volatile uint8_t en_nsec, en_sec;         /* how many sections, which one now */
extern volatile uint8_t en_form[EN_MAXSEC];      /* each section's kind (S_*) */
extern volatile uint8_t en_flen[EN_MAXSEC];      /* each section's bars */
extern volatile uint8_t en_bar, en_nbar;         /* the bar in the section, its length */
extern volatile uint8_t en_step, en_nstep;       /* the step in the bar, how many there are (16 or 12) */
extern volatile uint8_t en_heat;                 /* how full the arrangement is now, 0..100 */
extern volatile uint16_t en_chord_pcs;           /* the harmony now, as pitch classes (bit i) */
extern volatile uint8_t en_mel_note, en_bass_note;   /* the last notes */
extern volatile uint8_t en_mel_on;               /* ... the tune sounding */
extern volatile uint8_t en_hits[NHITS];          /* counts, each part's strokes (the screen's animation) */
extern volatile float en_part[4];                /* each part's level now, 0..1 (lead, keys, bass, drums) */
extern volatile float en_vu_l, en_vu_r;          /* the output, 0..1 */
extern volatile uint32_t en_now_ms;              /* the engine's clock */
extern volatile uint32_t en_notes_played;        /* notes struck since the start (tests) */
extern volatile uint32_t en_tracks_played;       /* songs begun since the start (tests) */
extern volatile uint8_t en_voices;               /* voices sounding (tests) */

/* the pure parts, for the screen and the tests */
enum { MODE_MAJ, MODE_MIN, MODE_DOR, MODE_N };
const char *en_mode_name(int m);
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);       /* a preset's own settings (P_NSTYLE of them) */
int en_style_look(int i);                        /* its light on the screen */
const char *en_section_name(int s);
int en_ntunes(void);
const char *en_title(int tune);
uint32_t en_track_rand(uint32_t base, uint32_t no);  /* song no's seed from the set's */

enum { R_LEAD, R_BACK, R_GTR, R_KEYS, R_PAD, R_BASS, R_DRUM, R_TUNEK, R_N };   /* a note's part (TUNEK: the tune on the keys) */
#ifdef EN_HOST
/* the tests' ear: every note as it is scheduled (bar, tick, note, velocity 0..1, role, length in ticks; a drum's note
 * is its letter; a tick is a sixth of a sixteenth, or of a 12/8 bar's eighth), every chord, the arrangement's marks */
extern void (*en_dbg_note)(int bar, int tick, int note, float vel, int role, int len);
extern void (*en_dbg_chord)(int bar, int tick, const char *name, const int *n, int k, int bass);
extern void (*en_dbg_mark)(int bar, int section, int secbar, const char *what);
extern int en_dbg_lost;                          /* events there was no room for */
int en_check_tunes(int verbose);                 /* every written bar adds up, every chord parses: the faults found */
void en_force_tune(int t);                       /* this song whatever the seed says (-1: none) */
void en_force_form(int f);                       /* this plan (-1: none) */
const char *en_plan_text(void);                  /* the song's sounds, beat and bass, as words */
int en_tune_pc(int semi);                        /* a note over the song's tonic now, as a pitch class */
#endif
