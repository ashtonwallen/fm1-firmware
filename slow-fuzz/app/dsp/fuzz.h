/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * SLOW FUZZ: ashtonwallen, 2026 */
/* The instrument: a shoegaze and dream-pop band that never stops. Its songs are written by hand (fuzz_songs.c): the
 * chords as guitar shapes with open strings left ringing, the tunes, the bass lines, the beats. fuzz_band.c arranges
 * each one: a quiet verse, the wall of guitars for the chorus, a long instrumental outro.
 *
 *   WALL      two strummed guitars, left and right: every string a wave, bent together by the tremolo arm, pressed
 *             gently through two soft stages with the highs taken off before, between and after, a slow chorus, and a
 *             swell that grows backwards into the next beat
 *   CLEAN     a clean electric guitar through a chorus: picked shapes, and the tunes it takes
 *   VOICE     a breathy, wordless voice, and a second one in harmony
 *   SLIDE     a guitar with its volume swelled in: long notes for the outros
 *   BASS      an electric bass with a pick, which carries a tune of its own
 *   DRUMS     a big slow kit, a small soft one, and an early drum machine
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
    P_TEMPO, P_DRIVE, P_SWAY, P_MELODY,               /* the song page */
    P_TONE, P_BLOOM, P_HALL, P_CHORUS,                /* the sound page */
    P_WIDTH,                                          /* the setup page ... */
    P_LENGTH, P_KEYS,                                 /* ... how long a song runs, the keys' sound */
    P_FUZZ, P_LEAD, P_BASS, P_DRUMS,                  /* the mix page: dB, MIX_OFF .. 6 */
    P_NPARAMS
};
#define P_NSTYLE P_LENGTH                      /* the ones a preset keeps */
enum { KEYS_GUITAR, KEYS_FUZZ, KEYS_VOICE };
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
void en_style(int i);                          /* a preset: from the next song */
void en_play(int on);                          /* playing / resting */
void en_skip(void);                            /* a short fade, the next song */
void en_on(void);                              /* on to the song's next part, from the next bar */
void en_hold(int on);                          /* the part playing stays until let go */
void en_track(uint32_t no, uint32_t seed);     /* where the set is: the next song starts from no + 1 */
void en_note(int note, int vel);               /* keys played along (vel 0: off) */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { PH_BODY, PH_END, PH_GAP };              /* a song: its parts, its last chord, the break after it */
enum { S_INTRO, S_VERSE, S_CHORUS, S_HOOK, S_BREAK, S_OUTRO, S_END, S_GAP, S_N };   /* its parts */
enum { HIT_KICK, HIT_SNARE, HIT_CYM, HIT_WALL, HIT_CLEAN, HIT_BASS, HIT_LEAD, NHITS };
#define EN_MAXSC 24
extern volatile uint8_t en_playing, en_phase, en_hold_on;
extern volatile uint32_t en_track_no;          /* the song playing (1, 2, ...) */
extern volatile uint32_t en_seed_base;         /* the set's seed */
extern volatile uint32_t en_track_ms;          /* time into the song */
extern volatile uint32_t en_track_len_ms;      /* about how long it will run */
extern volatile uint8_t en_song;               /* which written song */
extern volatile uint8_t en_key, en_minor;      /* its key (pitch class), whether it is minor */
extern volatile uint8_t en_bpm;                /* its tempo */
extern volatile uint8_t en_section;            /* S_*: where it is */
extern volatile uint8_t en_nsc, en_sc;         /* how many parts, which one now */
extern volatile uint8_t en_sckind[EN_MAXSC], en_sclen[EN_MAXSC], en_scwall[EN_MAXSC];   /* each one's kind (S_*), bars, how much wall (0..3) */
extern volatile uint16_t en_pos;               /* where in the song, 0..65535 */
extern volatile uint16_t en_chord_pcs;         /* the harmony now, as pitch classes (bit i) */
extern volatile uint8_t en_chord, en_chord_tr; /* the chord now: its place in the song's list, the capo (+12) */
extern volatile uint8_t en_hits[NHITS];        /* counts, each part's strokes (the screen's animation) */
extern volatile float en_wall_l, en_wall_r;    /* how loud each side of the wall is, 0..1 */
extern volatile float en_sway;                 /* the tremolo arm now, in semitones */
extern volatile float en_vox_pitch, en_lead_pitch;    /* the pitch sounding now (a MIDI note) */
extern volatile float en_vox_amp, en_lead_amp;        /* ... and how loud, 0..1 */
extern volatile uint32_t en_beats;             /* beats since the start */
extern volatile float en_beat_pos;             /* where in the beat, 0..1 */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock */
extern volatile uint32_t en_notes_played;      /* notes struck since the start (tests) */
extern volatile uint32_t en_tracks_played;     /* songs begun since the start (tests) */

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a preset's own settings (P_NSTYLE of them) */
int en_style_look(int i);                      /* its colours on the screen */
const char *en_section_name(int s);
int en_nsongs(void);
int en_beats_bar(int song);                     /* 4, or 2 in 6/8 */
const char *en_title(int song);
void en_chord_name(int song, int chord, int tr, char *buf);   /* as played, the capo counted in (12 bytes) */
uint32_t en_track_rand(uint32_t base, uint32_t no);  /* song no's seed from the set's */

enum { R_WALL, R_CLEAN, R_LEAD, R_HARM, R_BASS, R_DRUM, R_PLAYER, R_N };   /* a note's part */
#ifdef EN_HOST
/* the tests' ear: every note as it is scheduled (bar, sixteenth, note, velocity 0..1, role, length in sixteenths; a
 * drum's note is its letter), every chord, the arrangement's marks */
extern void (*en_dbg_note)(int bar, int step, int note, float vel, int role, int len);
extern void (*en_dbg_chord)(int bar, int step, const char *name, int root, uint16_t pcs);
extern void (*en_dbg_mark)(int bar, int part, int section, int unit, const char *what);
extern int en_dbg_only, en_dbg_fast;
extern double en_dbg_gr, en_dbg_frames;        /* what the leveller takes off, summed; the peak it is given */
extern float en_dbg_pre;
void en_dbg_hit(int kit, int c, float v);      /* one drum, struck now */
int en_check_songs(int verbose);               /* every written bar adds up, every note fits its chord: the faults */
void en_force(int song, int plan);             /* this song, this plan, whatever the seed says (-1: as it comes) */
int en_nplans(void);
const char *en_plan_name(int p);
#endif
